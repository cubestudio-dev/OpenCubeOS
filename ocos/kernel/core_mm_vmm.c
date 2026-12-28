/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-03
 * File: kernel/mem/mem_vmm.c
 * Purpose: Virtual Memory Manager implementation.
 *
 * Manages 4-level page tables (PML4 -> PDPT -> PD -> PT). The kernel
 * address space is the boot-time identity mapping (first 4 GiB, set up
 * in boot.S). VMM can create new address spaces and manipulate pages
 * within them.
 */
#include "core_mm_vmm.h"
#include "core_mm_pmm.h"
#include "core_lib_string.h"
#include "arch_exceptions.h"
#include "arch_idt.h"
#include "core_lib_klog.h"   /* KI-42: fail-loud when destroy meets an untagged table */

/* Page table structure constants. */
#define PML4_INDEX(v) (((v) >> 39) & 0x1FF)
#define PDPT_INDEX(v) (((v) >> 30) & 0x1FF)
#define PD_INDEX(v)   (((v) >> 21) & 0x1FF)
#define PT_INDEX(v)   (((v) >> 12) & 0x1FF)

#define PTE_ADDR_MASK 0x000FFFFFFFFFF000ULL
/* WP-11b-fix2 (KI-WP11B-27): "same page-table frame" test for a
 * page-directory entry of an address space against the kernel's entry.
 * Only the frame address and the huge-page bit decide; the flag bits
 * (Present/Write/User and the hardware-managed Accessed bit) are not
 * part of ownership.  create_user_address_space() copies the kernel
 * PD0 entries verbatim (X|0x7); the CPU then sets Accessed on the
 * KERNEL's copy as soon as kernel code touches that 2 MiB region
 * (X|0x27), while a user AS whose CR3 never ran through that region
 * still holds X|0x7.  The old whole-value equality took that one-bit
 * difference for "this AS owns the table" and handed the kernel's live
 * page table back to the PMM (g6_oom run twice in one boot: the frame
 * came back as a page directory, was zeroed, and the next kernel-mode
 * access through it panicked).  A frame is owned by exactly one user,
 * so equal frame address == the same table == kernel-owned. */
#define PDE_SAME_FRAME(a, b) ((((a) ^ (b)) & (PTE_ADDR_MASK | 0x80)) == 0)
#define PTE_FLAGS_MASK 0xFFF0000000000FFFULL

/* Kernel virtual region: we map the kernel into every address space at
 * the same location (identity-mapped first 4 GiB from boot.S). For new
 * address spaces, we copy the kernel PML4 entries (entries 0-3 cover the
 * first 4 GiB).
 *
 * P4 fix: the old comment claimed "We also map entries 256-259 (the
 * higher-half aliases)" — but the kernel never sets PML4[256..259].
 * Only PML4[0..3] are populated (4 GiB identity mapping for the
 * low half). The kernel runs from the low-half identity mapping only. */

static mem_vmm_fault_stats_t g_fault_stats;
static mem_vmm_fault_handler_fn g_fault_handlers[4];
static int g_fault_handler_count = 0;

/* CR3 of the kernel address space (the boot-time PML4). */
static u64 g_kernel_pml4 = 0;

/* Heap virtual region: [0xC0000000, 0xC0400000) = 4 MiB.
 * Pages are allocated from PMM and mapped here on demand. */
#define HEAP_VSTART  0xC0000000ULL
#define HEAP_VEND    0xC0400000ULL
#define HEAP_SIZE    (HEAP_VEND - HEAP_VSTART)

/* Stack growth region: the kernel stack grows down from __boot_stack_top.
 * We allow growth within 64 KiB below the current stack. */

static inline void invlpg(u64 vaddr) {
    __asm__ volatile("invlpg (%0)" :: "r"(vaddr) : "memory");
}

static inline u64 read_cr3(void) {
    u64 v;
    __asm__ volatile("mov %%cr3, %0" : "=r"(v));
    return v;
}

static inline void write_cr3(u64 v) {
    __asm__ volatile("mov %0, %%cr3" :: "r"(v) : "memory");
}

static inline u64 read_cr2(void) {
    u64 v;
    __asm__ volatile("mov %%cr2, %0" : "=r"(v));
    return v;
}

void mem_vmm_init(void) {
    memset(&g_fault_stats, 0, sizeof(g_fault_stats));
    memset(g_fault_handlers, 0, sizeof(g_fault_handlers));
    g_fault_handler_count = 0;
    g_kernel_pml4 = read_cr3() & PTE_ADDR_MASK;
}

mem_vmm_as_t mem_vmm_kernel_as(void) {
    return g_kernel_pml4;
}

mem_vmm_as_t mem_vmm_current_as(void) {
    return read_cr3() & PTE_ADDR_MASK;
}

void mem_vmm_switch_as(mem_vmm_as_t as) {
    write_cr3(as & PTE_ADDR_MASK);
}

/* Get a pointer to a PML4 entry. The PML4 is always at a known physical
 * address (identity-mapped in the kernel space). */
static volatile u64 *pml4_entry_ptr(mem_vmm_as_t as, u64 vaddr) {
    u64 *pml4 = (u64*)(as & PTE_ADDR_MASK);
    return &pml4[PML4_INDEX(vaddr)];
}

/* ---- KI-42 (WP-11b-realtek-wired-nic-fix4): table ownership ------------- */
/* The kernel identity map starts as 2 MiB huge PDEs, and every page-granular
 * kernel operation (kthread guard pages, device windows) turns the PDE of its
 * region into a pointer to a 4 KiB page table.  A non-kernel address space
 * begins from copies of the kernel's entries, so each such entry names the
 * KERNEL's live table.  While the table is shared, a map, unmap or protect
 * the process makes inside that region lands in the kernel's own table.
 * Measured on a default boot (before-*.txt of WP-11b-fix4 KI-42, archived evidence): the
 * regions 0x600000-0x800000 and 0xA00000-0xC00000 hold kthread stacks and
 * are split before the first user process exists; brk growth to 0x700000
 * (the p0leak regression shape) then left the kernel table with 223 USER
 * leaves and unmapped kthread stack pages.
 *
 * Rule: a non-kernel address space never writes through a table the kernel
 * owns.
 *  - a creating walk that meets the kernel's table copies it into a frame
 *    of its own and tags the link VMM_FLAG_PT_OWNER (the kernel's entry is
 *    not touched);
 *  - a non-creating walk that meets an untagged 4 KiB table returns NULL:
 *    no leaf in it is a mapping of this address space;
 *  - every leaf mem_vmm_map_page() writes for a non-kernel address space is
 *    tagged VMM_FLAG_PAGE_OWNER, and unmap/protect/is_mapped act on tagged
 *    leaves only.
 * Kernel identity leaves stay visible in such address spaces (the copies keep
 * them, so kernel code on a user CR3 resolves identity addresses as before)
 * but for the owner they are a read-only snapshot. */
/* Full flush for the current address space: toggle CR4.PGE and reload
 * CR3 (TLB and paging-structure caches), used whenever a link of the
 * current address space points somewhere else than before. */
static void flush_current_as(mem_vmm_as_t as) {
    if (as != mem_vmm_current_as()) return;
    __asm__ volatile(
        "mov %%cr4, %%rax\n"
        "and $0xFFFFFFFFFFFFFF7F, %%rax\n"
        "mov %%rax, %%cr4\n"
        "or $0x80, %%rax\n"
        "mov %%rax, %%cr4\n"
        "mov %%cr3, %%rax\n"
        "mov %%rax, %%cr3\n"
        ::: "rax", "memory"
    );
}

static int links_kernel_table(volatile u64 *entry, u64 kern_entry) {
    if (!(*entry & VMM_FLAG_PRESENT) || (*entry & 0x80)) return 0;
    if (!(kern_entry & VMM_FLAG_PRESENT)) return 0;
    return PDE_SAME_FRAME(*entry, kern_entry);
}

/* Copy the table that *entry links into a frame private to this address
 * space and retag the link VMM_FLAG_PT_OWNER.  Returns 0, or -1 when no
 * frame is available (the linked table is left as it was).  When the
 * address space is current the CPU may still hold the old link in its
 * paging-structure caches, so they are flushed (the same flush the 2 MiB
 * split does); the translations themselves do not change. */
static int privatize_table(mem_vmm_as_t as, volatile u64 *entry) {
    u64 old = *entry;
    u64 phys = mem_pmm_alloc_frame();
    if (phys == 0) return -1;
    memcpy((void*)phys, (const void*)(old & PTE_ADDR_MASK), PMM_PAGE_SIZE);
    *entry = phys | (old & 0xFFF) | VMM_FLAG_PT_OWNER;
    flush_current_as(as);
    return 0;
}

/* Walk the page table hierarchy. If `create` is non-zero, allocate
 * intermediate tables as needed. Returns a pointer to the final PTE,
 * or NULL if the hierarchy doesn't exist and create is 0. */
/* P1-21: Note — if walk_pt fails partway through (mem_pmm_alloc_frame returns 0),
 * the page tables already allocated are linked into the address space hierarchy
 * and will be freed by mem_vmm_destroy_address_space. This is not a true leak. */
static volatile u64 *walk_pt(mem_vmm_as_t as, u64 vaddr, int create) {
    /* BUG-0136 FIX (A1-10): any PT allocated below is PRIVATE to this AS
     * when the AS is not the kernel AS; tag the linking PDE so destroy can
     * free tables by ownership instead of by position/shape convention.
     * KI-42: the same tag marks every table of a non-kernel AS (PDPT, PD
     * and PT level) and tells a walk that the table may be written. */
    const int own = (as != g_kernel_pml4);
    const u64 owner = own ? VMM_FLAG_PT_OWNER : 0;
    const u64 *kern_pml4 = (const u64*)g_kernel_pml4;
    const u64 *kern_pdpt = (kern_pml4[0] & VMM_FLAG_PRESENT)
                            ? (const u64*)(kern_pml4[0] & PTE_ADDR_MASK) : 0;

    volatile u64 *pml4e = pml4_entry_ptr(as, vaddr);
    if (!(*pml4e & VMM_FLAG_PRESENT)) {
        if (!create) return NULL;
        u64 pt_phys = mem_pmm_alloc_frame();
        if (pt_phys == 0) return NULL;
        /* Zero the new page table (identity-mapped, so we can write to it). */
        memset((void*)pt_phys, 0, PMM_PAGE_SIZE);
        *pml4e = pt_phys | VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER | owner;
    } else if (own && links_kernel_table(pml4e, kern_pml4[PML4_INDEX(vaddr)])) {
        /* KI-42: the PDPT the kernel links - copy it before any write. */
        if (create && privatize_table(as, pml4e) != 0) return NULL;
    }
    if (create) {
        /* Ensure U flag is set so user-mode can traverse. */
        *pml4e |= VMM_FLAG_USER;
    }

    u64 *pdpt = (u64*)(*pml4e & PTE_ADDR_MASK);
    volatile u64 *pdpte = &pdpt[PDPT_INDEX(vaddr)];
    if (!(*pdpte & VMM_FLAG_PRESENT)) {
        if (!create) return NULL;
        u64 pt_phys = mem_pmm_alloc_frame();
        if (pt_phys == 0) return NULL;
        memset((void*)pt_phys, 0, PMM_PAGE_SIZE);
        *pdpte = pt_phys | VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER | owner;
    } else if (own && links_kernel_table(pdpte, kern_pdpt ? kern_pdpt[PDPT_INDEX(vaddr)] : 0)) {
        /* KI-42: a PD the kernel links (the plain mem_vmm_create_address_space
         * shape shares them) - copy it before any write. */
        if (create && privatize_table(as, pdpte) != 0) return NULL;
    }
    if (create) {
        /* Ensure U flag is set so user-mode can traverse. */
        *pdpte |= VMM_FLAG_USER;
    }

    u64 *pd = (u64*)(*pdpte & PTE_ADDR_MASK);
    volatile u64 *pde = &pd[PD_INDEX(vaddr)];
    if (!(*pde & VMM_FLAG_PRESENT)) {
        if (!create) return NULL;
        /* Use 4KB pages (not 2MB huge pages) for fine-grained mapping. */
        u64 pt_phys = mem_pmm_alloc_frame();
        if (pt_phys == 0) return NULL;
        memset((void*)pt_phys, 0, PMM_PAGE_SIZE);
        *pde = pt_phys | VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER | owner;
    } else if (*pde & 0x80) {
        /* Huge page (2 MiB) — need to split it into 4K pages. */
        if (!create) return NULL;
        /* P0-9 FIX: 2 MiB huge-page physical base is bits 21..51, not 30..51.
         * The old mask 0x000FFFFFC0000000 only kept bits 30..51, so splitting
         * a huge page at a non-1GiB-aligned address remapped all 512 child
         * PTEs to the wrong physical memory. */
        u64 huge_phys = *pde & 0x000FFFFFFFE00000ULL;  /* 2 MiB aligned (bits 21..51) */
        u64 huge_flags = *pde & 0xFFF;  /* preserve low flags */
        u64 pt_phys = mem_pmm_alloc_frame();
        if (pt_phys == 0) return NULL;
        u64 *new_pt = (u64*)pt_phys;
        memset(new_pt, 0, PMM_PAGE_SIZE);
        for (int i = 0; i < 512; i++) {
            new_pt[i] = (huge_phys + (u64)i * PMM_PAGE_SIZE) | (huge_flags & ~0x80);
        }
        *pde = pt_phys | (huge_flags & ~0x80) | VMM_FLAG_USER | owner;
        /* Flush TLB for this address range. */
        flush_current_as(as);
    } else if (own && !(*pde & VMM_FLAG_PT_OWNER)) {
        /* KI-42: a 4 KiB table this address space did not create is the
         * kernel's (inherited through a copied entry).  No leaf in it is a
         * mapping of this address space: a read-only walk stops here, and a
         * creating walk copies the table first. */
        if (!create) return NULL;
        if (privatize_table(as, pde) != 0) return NULL;
    }

    u64 *pt = (u64*)(*pde & PTE_ADDR_MASK);
    return &pt[PT_INDEX(vaddr)];
}

int mem_vmm_map_page(mem_vmm_as_t as, u64 vaddr, u64 paddr, u64 flags) {
    if (vaddr & 0xFFF) return -1;  /* not page-aligned */
    if (paddr & 0xFFF) return -1;

    volatile u64 *pte = walk_pt(as, vaddr, 1);
    if (!pte) return -1;

    /* KI-42: a page mapped for a non-kernel address space is tagged as
     * owned by it; see VMM_FLAG_PAGE_OWNER. */
    *pte = (paddr & PTE_ADDR_MASK) | (flags & PTE_FLAGS_MASK)
           | ((as != g_kernel_pml4) ? VMM_FLAG_PAGE_OWNER : 0);
    if (as == mem_vmm_current_as()) invlpg(vaddr);
    return 0;
}

u64 mem_vmm_unmap_page(mem_vmm_as_t as, u64 vaddr) {
    volatile u64 *pte = walk_pt(as, vaddr, 0);
    if (!pte || !(*pte & VMM_FLAG_PRESENT)) return 0;
    /* KI-42: a kernel identity leaf is not this address space's to unmap. */
    if (as != g_kernel_pml4 && !(*pte & VMM_FLAG_PAGE_OWNER)) return 0;

    /* P3-3 FIX: Return the FULL old PTE (address + flags) so callers
     * can inspect the PRESENT bit (and any other flags) to decide
     * whether to free the physical frame. The old code did
     * `*pte & PTE_ADDR_MASK` which stripped all flag bits, so the
     * PRESENT bit was always 0 in the return value — callers
     * checking `ret & VMM_FLAG_PRESENT` always saw 0 and never
     * freed the physical page (silent leak on every munmap). */
    u64 old = *pte;
    *pte = 0;
    if (as == mem_vmm_current_as()) invlpg(vaddr);
    return old;
}

int mem_vmm_protect_page(mem_vmm_as_t as, u64 vaddr, u64 flags) {
    volatile u64 *pte = walk_pt(as, vaddr, 0);
    if (!pte || !(*pte & VMM_FLAG_PRESENT)) return -1;
    /* KI-42: re-protecting a kernel identity leaf would hand USER rights to
     * kernel memory; only a page this address space owns may change. */
    if (as != g_kernel_pml4 && !(*pte & VMM_FLAG_PAGE_OWNER)) return -1;

    u64 paddr = *pte & PTE_ADDR_MASK;
    *pte = paddr | (flags & PTE_FLAGS_MASK) | (*pte & VMM_FLAG_PAGE_OWNER);
    if (as == mem_vmm_current_as()) invlpg(vaddr);
    return 0;
}

int mem_vmm_is_mapped(mem_vmm_as_t as, u64 vaddr, u64 *paddr_out) {
    volatile u64 *pte = walk_pt(as, vaddr, 0);
    if (!pte || !(*pte & VMM_FLAG_PRESENT)) return 0;
    /* KI-42: in a non-kernel address space only an owned leaf is mapped;
     * kernel identity leaves are kernel state. */
    if (as != g_kernel_pml4 && !(*pte & VMM_FLAG_PAGE_OWNER)) return 0;
    if (paddr_out) *paddr_out = *pte & PTE_ADDR_MASK;
    return 1;
}

/* BUG-AUD-2a-001 FIX (P0, WP-fix-critical-security): user-pointer
 * validation variant.  The plain is_mapped only checks PRESENT -
 * but PRESENT-supervisor pages are exactly the kernel identity
 * window, and they BECOME walkable in a user AS whenever the
 * user brk/mmap splits one of the copied 2 MiB kernel huge PDEs
 * (walk_pt(create=1) fills 512 leaf PTEs; the pages the split
 * owner does not map stay PRESENT supervisor siblings pointing at
 * kernel heap frames).  Ring 0 can memcpy such pages just fine, so
 * a PRESENT-only access_ok happily leaked/wrote kernel memory
 * through sys_read/sys_write.  This variant requires the leaf PTE
 * to carry the USER flag (and WRITE when require_write is set) -
 * a supervisor leaf can never pass a user-pointer check again. */
int mem_vmm_is_mapped_user(mem_vmm_as_t as, u64 vaddr, int require_write,
                           u64 *paddr_out) {
    volatile u64 *pte = walk_pt(as, vaddr, 0);
    if (!pte || !(*pte & VMM_FLAG_PRESENT)) return 0;
    /* KI-42: a leaf of a non-kernel address space must also be owned by it. */
    if (as != g_kernel_pml4 && !(*pte & VMM_FLAG_PAGE_OWNER)) return 0;
    if (!(*pte & VMM_FLAG_USER)) return 0;
    if (require_write && !(*pte & VMM_FLAG_WRITE)) return 0;
    if (paddr_out) *paddr_out = *pte & PTE_ADDR_MASK;
    return 1;
}

/* BUG-AUD-2a-002/#4 FIX (P1, WP-fix-critical-security): the 0-4 GiB
 * kernel identity map is built from 2 MiB huge PDEs (boot.S .fill_pd),
 * and walk_pt(create=0) returns NULL on a huge PDE - so every
 * page-granular unmap on a not-yet-split region was a silent no-op.
 * The kthread guard-page creation (core_sched.c) relied on exactly
 * such an unmap, so stacks landing in fresh 2 MiB regions had NO
 * guard page and overflowed silently instead of raising a clean
 * #PF panic.  This helper walks with create=1, which splits the
 * containing huge PDE into 512 leaf PTEs (idempotent: an already
 * split region just returns its leaf). */
int mem_vmm_split_huge_page(mem_vmm_as_t as, u64 vaddr) {
    volatile u64 *pte = walk_pt(as, vaddr, 1);
    return pte ? 0 : -1;
}

mem_vmm_as_t mem_vmm_create_address_space(void) {
    /* Allocate a new PML4. */
    u64 pml4_phys = mem_pmm_alloc_frame();
    if (pml4_phys == 0) return 0;

    /* Zero it. */
    memset((void*)pml4_phys, 0, PMM_PAGE_SIZE);

    u64 *new_pml4 = (u64*)pml4_phys;
    u64 *mem_vmm_kern_pml4 = (u64*)g_kernel_pml4;

    /* PML4[1..3] stay shared with the kernel (supervisor-only regions
     * above 512 GiB — vmtest/cr3test never map there). */
    for (int i = 1; i < 4; i++) {
        new_pml4[i] = mem_vmm_kern_pml4[i];
    }

    /* WP-09-FIX BUG-003: PML4[0] now points at a PRIVATE copy of the
     * kernel PDPT instead of sharing mem_vmm_kern_pml4[0] directly. Previously
     * any mem_vmm_map_page() into the new AS (e.g. vmtest/cr3test mapping
     * 4 GiB) created fresh PD/PT pages UNDER the kernel's shared PDPT,
     * polluting the kernel page tables; the destroy path only freed the
     * PML4, leaving the kernel pointing at orphan tables. Running pftest
     * afterwards then triple-faulted. With a private PDPT every
     * walk_pt(create=1) write for 0-512 GiB stays inside this AS, and
     * the low 4 GiB identity view is preserved (all 512 PDPT entries
     * copied, PDs themselves remain shared and read-only by convention). */
    u64 pdpt_phys = mem_pmm_alloc_frame();
    if (pdpt_phys == 0) { mem_pmm_free_frame(pml4_phys); return 0; }
    memset((void*)pdpt_phys, 0, PMM_PAGE_SIZE);
    {
        u64 *pdpt = (u64*)pdpt_phys;
        u64 *mem_vmm_kern_pdpt = (u64*)(mem_vmm_kern_pml4[0] & PTE_ADDR_MASK);
        for (int i = 0; i < 512; i++) {
            pdpt[i] = mem_vmm_kern_pdpt[i];
        }
    }
    new_pml4[0] = pdpt_phys | VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER;

    return pml4_phys;
}

/* BUG-002 FIX (P0): Differentiate AS shapes in mem_vmm_destroy_address_space.
 *
 * WP-09-FIX BUG-003: three shapes now exist:
 *  a) plain AS — pml4[0] == mem_vmm_kern_pml4[0] (fully shared; legacy shape).
 *     Only the PML4 page itself may be freed.
 *  b) private-PDPT AS — created by mem_vmm_create_address_space():
 *     pml4[0] points to a private PDPT whose entries are COPIES of the
 *     kernel PDPT (pdpt[0] == mem_vmm_kern_pdpt[0] — the PD subtree is still
 *     shared). Free only the PDPT entries that DIVERGE from the kernel
 *     PDPT (plus their private PD/PT subtrees and USER pages), then the
 *     PDPT frame and the PML4 frame.
 *  c) user AS — created by create_user_address_space():
 *     pdpt[0] != mem_vmm_kern_pdpt[0] (per-process PD0). Full free path as before.
 *
 * Without this distinction, running vmtest followed by `run hello` would
 * free kernel-owned tables, causing a triple fault on the next context
 * switch. */
void mem_vmm_destroy_address_space(mem_vmm_as_t as) {
    if (as == g_kernel_pml4) return;  /* don't destroy kernel space */
    if (as == 0) return;

    u64 *pml4 = (u64*)as;
    u64 *mem_vmm_kern_pml4 = (u64*)g_kernel_pml4;

    /* If pml4[0] points to the kernel's PDPT (same physical address),
     * this is a plain AS — don't free the shared PDPT subtree. */
    /* KI-WP11B-27: frame comparison, not whole-value (Accessed bit). */
    int is_plain_as = PDE_SAME_FRAME(pml4[0], mem_vmm_kern_pml4[0]);

    if (!is_plain_as && (pml4[0] & VMM_FLAG_PRESENT)) {
        u64 pdpt_phys = pml4[0] & PTE_ADDR_MASK;
        u64 *pdpt = (u64*)pdpt_phys;
        u64 *mem_vmm_kern_pdpt = (mem_vmm_kern_pml4[0] & VMM_FLAG_PRESENT)
                             ? (u64*)(mem_vmm_kern_pml4[0] & PTE_ADDR_MASK)
                             : 0;

        /* WP-09-FIX BUG-003: shape (b) — private PDPT, shared PD subtree. */
        int is_priv_pdpt_as = (mem_vmm_kern_pdpt != 0 &&
                               PDE_SAME_FRAME(pdpt[0], mem_vmm_kern_pdpt[0]));

        if (is_priv_pdpt_as) {
            for (int k = 0; k < 512; k++) {
                if (!(pdpt[k] & VMM_FLAG_PRESENT)) continue;
                if (PDE_SAME_FRAME(pdpt[k], mem_vmm_kern_pdpt[k])) continue;  /* shared with kernel */
                if (pdpt[k] & 0x80) continue;           /* huge PDPT entry: not ours */
                u64 pd_phys = pdpt[k] & PTE_ADDR_MASK;
                u64 *pd = (u64*)pd_phys;
                for (int l = 0; l < 512; l++) {
                    if (!(pd[l] & VMM_FLAG_PRESENT)) continue;
                    if (pd[l] & 0x80) continue;         /* huge page: kernel-owned */
                    /* BUG-0136 FIX (A1-10): free only tables we own. */
                    if (!(pd[l] & VMM_FLAG_PT_OWNER)) continue;
                    u64 pt_phys = pd[l] & PTE_ADDR_MASK;
                    u64 *pt = (u64*)pt_phys;
                    for (int m = 0; m < 512; m++) {
                        if ((pt[m] & VMM_FLAG_PRESENT) && (pt[m] & VMM_FLAG_USER)) {
                            mem_pmm_free_frame(pt[m] & PTE_ADDR_MASK);
                        }
                    }
                    mem_pmm_free_frame(pt_phys);
                }
                mem_pmm_free_frame(pd_phys);
            }
            /* Free the private PDPT frame and the PML4 frame below. */
            mem_pmm_free_frame(pdpt_phys);
        } else if (pdpt[0] & VMM_FLAG_PRESENT) {
            /* Shape (c) — user AS: per-process PD0. */
            u64 pd0_phys = pdpt[0] & PTE_ADDR_MASK;
            u64 *pd0 = (u64*)pd0_phys;

            /* BUG-0136 FIX (A1-10): ownership criterion for the user PD0.
             * create_user_address_space() built PD0 as a VERBATIM copy of
             * the kernel PD0; afterwards only THIS address space ever
             * writes it (the private split PT at PD0[2], and walk_pt()
             * allocating owner-tagged PTs). So an entry still EQUAL to the
             * kernel's current value is shared kernel state that must
             * never be freed here, and a DIVERGED entry is provably
             * private to this AS. This replaces two earlier conventions,
             * both fragile:
             *  - "every present non-huge entry is a private PT" (HEAD):
             *    mis-freed kernel page tables once the kernel PD0 could
             *    contain split pages (the audit's triple-fault scenario).
             *  - "only VMM_FLAG_PT_OWNER entries are private": leaked the
             *    private PD0[2] PT and every user program page on each
             *    process exit, because that PT is created by
             *    create_user_address_space() outside walk_pt() and so
             *    carries no owner tag.
             * Alias-mapped frames (same physical page at two VAs) may be
             * handed to mem_pmm_free_frame twice; PMM's bitmap guard
             * absorbs the second free, so this stays memory-safe. */
            u64 *kern_pd0 = (mem_vmm_kern_pdpt &&
                             (mem_vmm_kern_pdpt[0] & VMM_FLAG_PRESENT))
                          ? (u64*)(mem_vmm_kern_pdpt[0] & PTE_ADDR_MASK) : 0;

            for (int k = 0; k < 512; k++) {
                if (!(pd0[k] & VMM_FLAG_PRESENT)) continue;
                /* KI-WP11B-27: "equal" = same TABLE FRAME, Accessed bit
                 * ignored.  The old whole-value test took the A bit the
                 * CPU sets on the kernel's entry (X|0x27 vs X|0x7) for
                 * "private to this AS" and freed the live kernel table. */
                if (kern_pd0 && PDE_SAME_FRAME(pd0[k], kern_pd0[k])) continue;  /* kernel-owned */

                if (pd0[k] & 0x80) {
                    /* Huge page (2 MiB = 512 × 4K pages).
                     * Only free if it has USER flag (user-owned).
                     * Kernel huge pages (no USER) are skipped. */
                    if (pd0[k] & VMM_FLAG_USER) {
                        u64 huge_phys = pd0[k] & 0x000FFFFFFFE00000ULL;
                        for (int hp = 0; hp < 512; hp++) {
                            mem_pmm_free_frame(huge_phys + (u64)hp * PMM_PAGE_SIZE);
                        }
                    }
                    continue;
                }

                /* KI-42 (WP-11b-realtek-wired-nic-fix4): a 4 KiB table that
                 * diverged from the kernel's entry is private to this AS only
                 * when it carries the owner tag (walk_pt, the fork copy and
                 * the PD0[2] table of create_user_address_space all set it).
                 * An untagged table is kernel state whatever its entry says
                 * - a stale copy of a kernel link, for instance - and is
                 * never walked or freed. */
                if (!(pd0[k] & VMM_FLAG_PT_OWNER)) {
                    klog_write(KLOG_WARN, "vmm",
                               "destroy: PD0[%u] is an untagged table (hi 0x%x lo 0x%x); left in place",
                               (unsigned)k, (unsigned)(pd0[k] >> 32),
                               (unsigned)pd0[k]);
                    continue;
                }

                /* Regular page table: per-user. Walk and free user pages. */
                u64 pt_phys = pd0[k] & PTE_ADDR_MASK;
                u64 *pt = (u64*)pt_phys;

                for (int l = 0; l < 512; l++) {
                    if (!(pt[l] & VMM_FLAG_PRESENT)) continue;
                    /* Only free pages with USER flag (kernel identity-mapped
                     * pages without USER belong to the kernel). */
                    if (pt[l] & VMM_FLAG_USER) {
                        u64 page = pt[l] & PTE_ADDR_MASK;
                        mem_pmm_free_frame(page);
                    }
                }
                /* Free the PT frame (per-process). */
                mem_pmm_free_frame(pt_phys);
            }
            /* Free PD0 frame (per-process copy of kernel PD0). */
            mem_pmm_free_frame(pd0_phys);

            /* BUG-AUD-2a-001 FIX (P0): create_user_address_space now
             * takes PRIVATE copies of PDPT[1..3] (1-4 GiB) instead of
             * sharing the kernel's PD pages.  Free those copies here.
             * Entries that still equal the kernel's current PD entry
             * are value-copies of kernel-owned huge PDEs - the frames
             * they map belong to the kernel identity window and must
             * NOT be freed.  A diverged non-huge entry is a PT this
             * AS created (only possible if something mapped >= 1 GiB
             * through this AS): free its USER leaves, then the PT. */
            for (int k = 1; k < 4; k++) {
                if (!(pdpt[k] & VMM_FLAG_PRESENT)) continue;
                /* KI-42: a PD page the kernel also links is kernel-owned (a
                 * plain address space that copied only its PD0 reaches this
                 * path with PDPT[1..3] still pointing at the kernel's PDs).
                 * It is neither walked nor freed. */
                if (mem_vmm_kern_pdpt && (mem_vmm_kern_pdpt[k] & VMM_FLAG_PRESENT) &&
                    PDE_SAME_FRAME(pdpt[k], mem_vmm_kern_pdpt[k])) continue;
                u64 pd_phys = pdpt[k] & PTE_ADDR_MASK;
                u64 *pd = (u64*)pd_phys;
                u64 *kern_pd = (mem_vmm_kern_pdpt &&
                                (mem_vmm_kern_pdpt[k] & VMM_FLAG_PRESENT))
                             ? (u64*)(mem_vmm_kern_pdpt[k] & PTE_ADDR_MASK) : 0;
                for (int l = 0; l < 512; l++) {
                    if (!(pd[l] & VMM_FLAG_PRESENT)) continue;
                    /* KI-WP11B-27: same frame, Accessed bit ignored */
                    if (kern_pd && PDE_SAME_FRAME(pd[l], kern_pd[l]))
                        continue;  /* verbatim kernel snapshot entry */
                    if (pd[l] & 0x80) continue;   /* huge: kernel-owned */
                    /* KI-42: only a tagged table is private to this AS. */
                    if (!(pd[l] & VMM_FLAG_PT_OWNER)) continue;
                    u64 pt_phys2 = pd[l] & PTE_ADDR_MASK;
                    u64 *pt2 = (u64*)pt_phys2;
                    for (int m = 0; m < 512; m++) {
                        if ((pt2[m] & VMM_FLAG_PRESENT) && (pt2[m] & VMM_FLAG_USER))
                            mem_pmm_free_frame(pt2[m] & PTE_ADDR_MASK);
                    }
                    mem_pmm_free_frame(pt_phys2);
                }
                mem_pmm_free_frame(pd_phys);
            }
        }
        /* Free PDPT frame (per-process). PDPT[1..3] entries point to
         * private copies (user AS) or shared kernel PDs (plain AS);
         * the PDPT page itself is always per-process. */
        if (!is_priv_pdpt_as) {
            mem_pmm_free_frame(pdpt_phys);
        }
    }

    /* Free the PML4 frame (per-process). PML4[1..3] are shared kernel
     * entries — we don't free the PDPTs they point to, just the PML4
     * page itself. This is safe for both plain and user AS. */
    mem_pmm_free_frame(as);
}

void mem_vmm_register_fault_handler(mem_vmm_fault_handler_fn fn) {
    if (!fn) return;
    if (g_fault_handler_count < 4) {
        g_fault_handlers[g_fault_handler_count++] = fn;
    }
}

void mem_vmm_get_fault_stats(mem_vmm_fault_stats_t *out) {
    if (!out) return;
    /* Disable interrupts to read atomically. */
    u64 flags;
    __asm__ volatile("pushfq; popq %0; cli" : "=r"(flags));
    *out = g_fault_stats;
    /* F6 (WP-04 G9): restore IF only when it was set (old form was
     * inverted - see core_sync.c sync_get_stats). */
    if (flags & 0x200) __asm__ volatile("sti");
}

/* Check if a virtual address is near the faulting stack pointer (stack growth).
 * P0-10 FIX: takes the faulting RSP (from the exception frame) instead of
 * reading the current RSP, which during a #PF points at the kernel exception
 * stack, not the user/kernel stack that actually faulted.
 * BUG-0044 (b) FIX: automatic growth is also bounded - the region never
 * extends below VMM_USER_STACK_TOP - VMM_STACK_LIMIT_BYTES, so a runaway
 * program cannot demand unbounded physical pages by walking RSP down. */
#define VMM_USER_STACK_TOP      0x40000000ULL   /* matches core_usermode.h */
#define VMM_STACK_LIMIT_BYTES   (8ULL * 1024ULL * 1024ULL)  /* 8 MiB cap */
static int in_stack_region(u64 vaddr, u64 faulting_rsp) {
    /* Allow growth within 64 KiB below the faulting RSP. */
    if (vaddr >= faulting_rsp || vaddr < (faulting_rsp - 0x10000)) return 0;
    /* BUG-0044 (b): hard floor - below this the stack never grows. */
    if (vaddr < VMM_USER_STACK_TOP - VMM_STACK_LIMIT_BYTES) return 0;
    return 1;
}

int mem_vmm_handle_page_fault(u64 vaddr, u64 error_code, u64 rip, u64 faulting_rsp) {
    /* BUG-0044 (A1-3) FIX: respect the CPU's own fault classification
     * (error_code was previously discarded entirely):
     *   bit0 P    : 0 = not-present, 1 = protection violation
     *   bit1 W/R  : 0 = read, 1 = write
     *   bit2 U/S  : 0 = kernel mode, 1 = user mode
     *   bit4 I/D  : 1 = instruction fetch
     * The four sub-defects fixed here:
     *  (a) A protection violation (P=1) must NEVER take the stack-growth
     *      path: the page is already mapped, so re-mapping it with a fresh
     *      zero page silently discarded the old page's data AND leaked its
     *      physical frame (the old unmap path was bypassed). Now rejected.
     *  (b) Stack growth is bounded (see in_stack_region floor).
     *  (c) Ring is classified by error_code.U/S (what the CPU itself
     *      decided), not by an address-range guess on RIP which could not
     *      distinguish kernel RIPs (this kernel is linked below 4 GiB).
     *  (d) A not-present fault raised in kernel mode (U/S=0) on a
     *      user-space address means the kernel dereferenced a bogus user
     *      pointer (e.g. a hostile buffer address). It must not be handed
     *      a fresh zero page (that swallowed EFAULT and let a corrupted
     *      "successful" copy return); the fault is reported instead. */
    g_fault_stats.total_faults++;
    (void)rip;  /* kept in the signature for L1 handlers; ring is now
                 * taken from error_code.U/S (BUG-0044 (c)) */

    /* Try L1 fault handlers first. */
    for (int i = 0; i < g_fault_handler_count; i++) {
        if (g_fault_handlers[i]) {
            if (g_fault_handlers[i](vaddr, error_code, rip)) {
                g_fault_stats.legal_faults++;
                return 1;  /* handled, resume */
            }
        }
    }

    /* Default handler: determine if this is a legal or illegal fault. */

    /* P2-17: heap region lazy allocation removed — heap uses identity-mapped
     * physical pages (heap.c allocates via mem_pmm_alloc_frame), not the
     * [0xC0000000, 0xC0400000) virtual region. This was dead code. */

    /* BUG-0044 (a): protection violation = page already present. There is
     * nothing to "grow": re-mapping would destroy data and leak a frame. */
    if (error_code & 0x1) {
        g_fault_stats.illegal_faults++;
        return 0;  /* let the exception dispatcher print + halt */
    }

    /* BUG-0044 (c)/(d): the CPU's own kernel/user classification. */
    int user_fault = (int)(error_code & 0x4);

    /* BUG-0044 (d): kernel-mode not-present fault on a user-space address.
     * The kernel was running on the user CR3 and dereferenced a bad user
     * pointer - report the fault instead of fabricating a zero page. */
    if (!user_fault && vaddr < 0x0000800000000000ULL) {
        g_fault_stats.illegal_faults++;
        return 0;
    }

    /* Stack growth: if the fault is just below the faulting RSP, grow it
     * (bounded by in_stack_region's floor, BUG-0044 (b)). Only user-mode
     * faults reach here now, so the mapping always gets USER rights
     * (BUG-0044 (c): no more kernel-RIP address guessing). */
    if (user_fault && in_stack_region(vaddr, faulting_rsp)) {
        u64 page = mem_pmm_alloc_frame();
        if (page != 0) {
            /* BUG-030 FIX: Use USER flags (not KERNEL) for stack growth.
             * Old code used VMM_FLAGS_KERNEL which maps supervisor-only.
             * If a ring-3 user program touches the stack guard zone,
             * the #PF maps a kernel-only page, the user retries, and
             * faults again → infinite loop leaking pages until OOM.
             * Now we check if the fault came from ring-3 (user mode)
             * and use USER flags accordingly. */
            u64 flags = VMM_FLAG_PRESENT | VMM_FLAG_WRITE;
            flags |= VMM_FLAG_USER;  /* user-mode fault: map user-accessible */
            if (mem_vmm_map_page(mem_vmm_current_as(), vaddr & ~0xFFF, page,
                             flags) == 0) {
                g_fault_stats.legal_faults++;
                g_fault_stats.stack_growth++;
                return 1;  /* resume */
            }
            mem_pmm_free_frame(page);
        }
    }

    /* Illegal fault. */
    g_fault_stats.illegal_faults++;
    return 0;  /* let the exception dispatcher print + halt */
}
