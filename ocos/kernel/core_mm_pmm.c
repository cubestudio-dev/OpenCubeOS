/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-03
 * File: kernel/mem/mem_pmm.c
 * Purpose: Physical Memory Manager implementation.
 *
 * Bitmap allocator: 1 bit per 4KB page. The bitmap covers all of physical
 * RAM up to 4 GiB (the identity-mapped region). Pages are allocated by
 * scanning the bitmap for the first clear bit.
 */
#include "core_mm_pmm.h"
#include "core_lib_string.h"
#include "arch_multiboot2.h"

/* Bitmap: 1 bit per page.
 *
 * WP-lapic-and-iso9660-fix: the ceiling is 3 GiB (768K pages, 96 KiB of
 * bitmap) instead of 4 GiB (1M pages, 128 KiB). The static bitmap is the
 * single largest object in .bss, and .bss sits directly under the 0x400000
 * kernel-image ceiling the linker enforces - 32 KiB of it was the difference
 * between shipping a filesystem driver and not. 3 GiB is far above every
 * machine in the supported matrix (the QEMU gates use 512 MiB); the PMM
 * already caps the map at this value when firmware reports more. */
#define PMM_MAX_PAGES (768 * 1024)   /* 3 GiB / 4 KiB */
#define PMM_BITMAP_SIZE (PMM_MAX_PAGES / 8)  /* 96 KiB */

static u8  g_bitmap[PMM_BITMAP_SIZE] __attribute__((aligned(4096)));
static u64 g_total_pages = 0;
static u64 g_used_pages  = 0;
static u64 g_free_pages  = 0;
static u64 g_last_scan   = 0;  /* hint: start scanning from here */
/* P4 fix: cumulative alloc/free/fail counters for diagnostics. */
static u64 g_total_allocs = 0;
static u64 g_total_frees = 0;
static u64 g_alloc_failures = 0;

/* Emergency callbacks (up to 4). */
#define PMM_MAX_EMERGENCY_CBS 4
static mem_pmm_emergency_cb_fn g_emergency_cbs[PMM_MAX_EMERGENCY_CBS];

static inline void bitmap_set(u64 page_idx) {
    g_bitmap[page_idx >> 3] |= (1 << (page_idx & 7));
}

static inline void bitmap_clear(u64 page_idx) {
    g_bitmap[page_idx >> 3] &= ~(1 << (page_idx & 7));
}

static inline int bitmap_test(u64 page_idx) {
    return (g_bitmap[page_idx >> 3] >> (page_idx & 7)) & 1;
}

/* Test support (BUG-0136 regression): read-only bitmap query. */
int mem_pmm_frame_is_free(u64 paddr) {
    u64 idx = paddr >> PMM_PAGE_SHIFT;
    if (idx >= g_total_pages) return 0;
    return bitmap_test(idx) ? 0 : 1;
}

/* BUG-0043 FIX: single-CPU atomicity helpers for the PMM bitmap.
 * pmm_irq_save() returns the previous RFLAGS with IF cleared;
 * pmm_irq_restore() re-enables interrupts only if they were enabled
 * before, so calls nested inside IRQ context are safe. */
static inline u64 pmm_irq_save(void) {
    u64 flags;
    __asm__ volatile("pushfq; pop %0; cli" : "=r"(flags) :: "memory");
    return flags;
}
static inline void pmm_irq_restore(u64 flags) {
    if (flags & 0x200) __asm__ volatile("sti" ::: "memory");
}

void mem_pmm_reserve_region(u64 start, u64 size) {
    /* WP-11b-fix5 (K-04): this was the one bitmap writer without the IRQ
     * guard. It runs from mem_pmm_init() (interrupts still disabled) and
     * has no runtime caller, so nothing was ever lost to it - but the
     * atomicity of the allocator must not hang on the call order. With
     * this guard the invariant is complete: every mutation of the bitmap
     * and of the page counters happens with IF cleared (single-CPU
     * kernel; the heap uses the same discipline). */
    u64 flags = pmm_irq_save();
    u64 first_page = start >> PMM_PAGE_SHIFT;
    u64 last_page  = (start + size - 1) >> PMM_PAGE_SHIFT;
    for (u64 i = first_page; i <= last_page && i < g_total_pages; i++) {
        if (!bitmap_test(i)) {
            bitmap_set(i);
            g_used_pages++;
            g_free_pages--;
        }
    }
    pmm_irq_restore(flags);
}

void mem_pmm_init(const arch_multiboot2_info_t *mbi) {
    /* Clear the bitmap: initially everything is reserved (1 = used). */
    memset(g_bitmap, 0xFF, sizeof(g_bitmap));
    g_total_pages = 0;
    g_used_pages  = 0;
    g_free_pages  = 0;
    g_last_scan   = 0;

    if (!mbi || !mbi->mmap) return;

    /* Walk the mmap entries. For each AVAILABLE region, mark pages as free. */
    const arch_multiboot2_mmap_tag_t *mmap = mbi->mmap;
    u32 entry_size = mmap->entry_size;
    /* BUG-0142 FIX (A1-9b): the mmap tag is bootloader-supplied. entry_size
     * below the 24-byte multiboot2 memory-map entry minimum (spec 3.6.8 -
     * baseaddr 8 + length 8 + type 4 + reserved 4) used to divide by zero
     * right here (entries = (size - sizeof) / 0 -> #DE, instant boot
     * panic on a malformed/corrupted mbi). Ignore a malformed map and stay
     * fully-reserved: a clean, diagnosable no-memory state, not a fault. */
    if (entry_size < sizeof(arch_multiboot2_mmap_entry_t)) return;
    u32 tag_payload = (mmap->size >= sizeof(*mmap)) ? (mmap->size - sizeof(*mmap)) : 0;
    u32 entries = tag_payload / entry_size;

    u64 max_page = 0;

    for (u32 i = 0; i < entries; i++) {
        const arch_multiboot2_mmap_entry_t *e =
            (const arch_multiboot2_mmap_entry_t*)((const u8*)mmap + sizeof(*mmap) + i * entry_size);
        if (e->type == 1) {  /* Available RAM */
            u64 start_page = e->addr >> PMM_PAGE_SHIFT;
            u64 end_page   = (e->addr + e->len) >> PMM_PAGE_SHIFT;
            if (end_page > PMM_MAX_PAGES) end_page = PMM_MAX_PAGES;
            for (u64 p = start_page; p < end_page; p++) {
                bitmap_clear(p);
                g_free_pages++;
            }
            if (end_page > max_page) max_page = end_page;
        }
    }

    g_total_pages = max_page;

    /* Reserve the first 1 MiB (BIOS area, low memory). */
    mem_pmm_reserve_region(0, 0x100000);

    /* Reserve the kernel image. The kernel is loaded at 1 MiB. We reserve
     * from 1 MiB to the end of BSS. We use the linker symbols to find the
     * end. */
    extern u8 __end_of_kernel[];
    u64 mem_vmm_kern_end = (u64)(uintptr_t)__end_of_kernel;
    /* Round up to page boundary. */
    mem_vmm_kern_end = (mem_vmm_kern_end + 0xFFF) & ~0xFFF;
    mem_pmm_reserve_region(0x100000, mem_vmm_kern_end - 0x100000);

    /* Reserve the framebuffer. */
    if (mbi->fb) {
        u64 fb_addr = mbi->fb->framebuffer_addr;
        u64 fb_size = (u64)mbi->fb->framebuffer_pitch * mbi->fb->framebuffer_height;
        fb_size = (fb_size + 0xFFF) & ~0xFFF;
        mem_pmm_reserve_region(fb_addr, fb_size);
    }

    /* Reserve the multiboot2 info structure. */
    if (mbi->header) {
        u64 mbi_size = mbi->header->total_size;
        mbi_size = (mbi_size + 0xFFF) & ~0xFFF;
        /* The mbi is at a physical address; we reserve from there. */
        mem_pmm_reserve_region((u64)(uintptr_t)mbi->header, mbi_size);
    }

    /* WP-10d-pre: reserve the bootloader modules (the "self" kernel
     * image lives there until install/abdisk copy it to a disk). */
    {
        uintptr_t p = (uintptr_t)mbi->header + 8;
        uintptr_t end = (uintptr_t)mbi->header + mbi->header->total_size;
        while (p + 8 <= end) {
            const arch_multiboot2_tag_t* tag = (const arch_multiboot2_tag_t*)p;
            if (tag->type == 0 /* END */) break;
            u32 sz = tag->size;
            if (sz < 8) break;
            /* BUG-0142 FIX (A1-9a): same trust domain as the parser - a
             * tag whose declared size runs past the mbi end must stop the
             * walk, and a module tag shorter than its 16-byte header
             * (type+size+mod_start+mod_end) must not have its frame
             * addresses read. arch_multiboot2_parse() already rejected a
             * badly-formed mbi wrapper; this re-walk must not be more
             * trusting than the parser it mirrors. */
            if (p + sz > end) break;
            if (tag->type == 3 /* MODULE */) {
                if (sz < sizeof(arch_multiboot2_module_tag_t)) break;
                const arch_multiboot2_module_tag_t* m = (const arch_multiboot2_module_tag_t*)tag;
                if (m->mod_end > m->mod_start)
                    mem_pmm_reserve_region(m->mod_start,
                                       m->mod_end - m->mod_start);
            }
            uintptr_t next = (p + sz + 7) & ~(uintptr_t)7;
            p = next;
        }
    }

    /* Reserve the bitmap itself. */
    mem_pmm_reserve_region((u64)(uintptr_t)g_bitmap, sizeof(g_bitmap));

    /* WP-10a FIX: reserve the 0x400000-0x600000 physical window.
     *
     * create_user_address_space() splits the 2 MiB entry at PD0[2]
     * (virtual 0x400000-0x600000) of every USER address space into a
     * separate page table that is initially empty (P3-1 security fix:
     * the old pre-populated PT exposed kernel physical pages to future
     * USER-bit bugs).  In a user address space this virtual window does
     * NOT identity-map its own physical frames.
     *
     * The kernel, however, dereferences raw physical addresses through
     * the identity map everywhere: page-table frames returned by
     * mem_pmm_alloc_frame() are used both as CR3 values and as pointers,
     * fork's copy_user_address_space() memcpy's to/from physical frames,
     * walk_pt() memsets page tables, map_user_pages() copies program
     * images.  If pmm ever handed out a frame inside 0x400000-0x600000
     * while running on a user address space, those accesses resolved
     * through the REMAPPED user window instead of the identity map —
     * reading garbage or faulting.  WP-10a's extra early allocations
     * (AHCI/NVMe/ATA-DMA buffers) shifted the allocation layout far
     * enough that page-table frames started landing at 0x400000, which
     * turned this latent assumption violation into a deterministic fork
     * crash (WP-09 regression 18/18 broke: fork_test #PF err=0x2).
     *
     * Reserving these 512 frames restores the identity assumption
     * globally at the cost of 2 MiB of RAM. */
    mem_pmm_reserve_region(0x400000, 0x200000);

    /* WP-10c rule-9 fix: also keep page tables, kernel stacks and DMA
     * buffers out of the sliver between the kernel image end and the
     * reserved window (0x3BC000-0x400000).  Frames from that area sat
     * right below the window and next to the boot stack; when they were
     * handed out as CR3/page-table pages (child address spaces at
     * 0x3FC000...) the scheduler's CR3 switch raced with a corrupted
     * load and the machine triple-faulted in core_sched_switch_to
     * (mmap_multi/fork_first-use crash).  Reserving the whole span up
     * to 0x600000 gives page tables a clean, high-identity-map region
     * and costs at most 272 KiB. */
    {
        extern u8 __end_of_kernel[];
        u64 tail = ((u64)(uintptr_t)__end_of_kernel + 0xFFF) & ~0xFFFULL;
        if (tail < 0x400000ULL) {
            mem_pmm_reserve_region(tail, 0x400000ULL - tail);
        }
    }
}

u64 mem_pmm_alloc_frame(void) {
    /* BUG-0043 FIX: the bitmap test-then-set below must be atomic with
     * respect to IRQ-context allocators (the mem_heap soft-timer
     * callback grows pools via kmalloc -> mem_pmm_alloc_contig from the
     * timer IRQ). A torn window could hand the same physical frame to
     * both the preempted thread and the IRQ. Save IF, disable
     * interrupts for the whole critical section, restore the previous
     * state on exit (nested IRQ-context callers see IF already clear,
     * so the restore is a no-op for them). */
    u64 flags = pmm_irq_save();
    u64 result = 0;

    do {
        /* P1-1 FIX: guard against g_total_pages == 0 (div by zero). */
        if (g_total_pages == 0) break;

        /* Scan from g_last_scan for a free page. */
        for (u64 i = 0; i < g_total_pages; i++) {
            u64 idx = (g_last_scan + i) % g_total_pages;
            if (!bitmap_test(idx)) {
                bitmap_set(idx);
                g_used_pages++;
                g_free_pages--;
                g_last_scan = idx + 1;
                g_total_allocs++;  /* P4: counter */
                result = idx << PMM_PAGE_SHIFT;
                break;
            }
        }
        if (result) break;

        /* Out of memory. Call emergency callbacks. */
        for (int i = 0; i < PMM_MAX_EMERGENCY_CBS && !result; i++) {
            if (g_emergency_cbs[i]) {
                g_emergency_cbs[i]();
                /* Retry after emergency free. */
                for (u64 j = 0; j < g_total_pages; j++) {
                    if (!bitmap_test(j)) {
                        bitmap_set(j);
                        g_used_pages++;
                        g_free_pages--;
                        g_last_scan = j + 1;
                        g_total_allocs++;  /* P4: counter */
                        result = j << PMM_PAGE_SHIFT;
                        break;
                    }
                }
            }
        }

        if (!result) g_alloc_failures++;  /* P4: counter */
    } while (0);

    pmm_irq_restore(flags);
    return result;
}

/* WP-07: Allocate `count` physically-contiguous pages. Scans the bitmap for
 * a run of `count` free pages. Returns physical address or 0 on failure. */
u64 mem_pmm_alloc_contig(u64 count) {
    if (count == 0) return 0;
    /* BUG-0043 FIX: atomic scan-and-mark (see mem_pmm_alloc_frame). */
    u64 flags = pmm_irq_save();
    u64 result = 0;
    for (u64 i = 0; i + count <= g_total_pages; i++) {
        /* Check if pages i..i+count-1 are all free. */
        int ok = 1;
        for (u64 j = 0; j < count; j++) {
            if (bitmap_test(i + j)) { ok = 0; break; }
        }
        if (ok) {
            for (u64 j = 0; j < count; j++) {
                bitmap_set(i + j);
            }
            g_used_pages += count;
            g_free_pages -= count;
            g_last_scan = i + count;
            g_total_allocs += count;  /* P4: counter (one per page) */
            result = i << PMM_PAGE_SHIFT;
            break;
        }
    }
    if (!result) g_alloc_failures++;  /* P4: counter */
    pmm_irq_restore(flags);
    return result;
}

void mem_pmm_free_frame(u64 paddr) {
    if (paddr == 0) return;
    u64 idx = paddr >> PMM_PAGE_SHIFT;
    if (idx >= g_total_pages) return;
    /* BUG-0043 FIX: bitmap update must not interleave with an IRQ-context
     * allocator either (free could re-mark a frame the IRQ just handed
     * out from its own scan of the same bit). */
    u64 flags = pmm_irq_save();
    if (bitmap_test(idx)) {
        bitmap_clear(idx);
        g_used_pages--;
        g_free_pages++;
        if (idx < g_last_scan) g_last_scan = idx;
        g_total_frees++;  /* P4: counter */
    }
    pmm_irq_restore(flags);
}

void mem_pmm_get_stats(mem_pmm_stats_t *out) {
    if (!out) return;
    /* WP-04 fix: compute used = total - free to ensure consistency.
     * The g_used_pages counter can drift from the actual bitmap state
     * because pages that were never marked available (memory holes)
     * are neither counted as used nor free. */
    out->total_pages = g_total_pages;
    out->free_pages  = g_free_pages;
    out->used_pages  = g_total_pages - g_free_pages;
    out->total_bytes = g_total_pages << PMM_PAGE_SHIFT;
    out->used_bytes  = out->used_pages << PMM_PAGE_SHIFT;
    out->free_bytes  = g_free_pages << PMM_PAGE_SHIFT;

    /* Count free fragments (contiguous free runs). */
    out->free_fragments = 0;
    int in_run = 0;
    for (u64 i = 0; i < g_total_pages; i++) {
        if (!bitmap_test(i)) {
            if (!in_run) {
                out->free_fragments++;
                in_run = 1;
            }
        } else {
            in_run = 0;
        }
    }

    /* P4 fix: cumulative counters for diagnostics + leak detection. */
    out->total_allocs   = g_total_allocs;
    out->total_frees    = g_total_frees;
    out->alloc_failures = g_alloc_failures;
}

void mem_pmm_register_emergency_callback(mem_pmm_emergency_cb_fn fn) {
    if (!fn) return;
    for (int i = 0; i < PMM_MAX_EMERGENCY_CBS; i++) {
        if (g_emergency_cbs[i] == NULL) {
            g_emergency_cbs[i] = fn;
            return;
        }
    }
}
