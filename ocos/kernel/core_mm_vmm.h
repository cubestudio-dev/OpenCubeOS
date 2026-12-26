/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-03
 * File: kernel/mem/mem_vmm.h
 * Purpose: Virtual Memory Manager - 4-level page table manipulation.
 *
 * The kernel runs with an identity mapping of the first 4 GiB (set up by
 * boot.S). VMM provides APIs to create additional address spaces and
 * manipulate page tables within them.
 *
 * Page protection flags:
 *   VMM_FLAG_PRESENT  - page is mapped
 *   VMM_FLAG_WRITE    - writable
 *   VMM_FLAG_USER     - user-accessible (ring 3)
 *   VMM_FLAG_EXEC     - executable (NX bit clear)
 *   VMM_FLAG_COW      - copy-on-write (software flag)
 */
#ifndef OC_VMM_H
#define OC_VMM_H

#include "types.h"

/* Page table entry flags. */
#define VMM_FLAG_PRESENT  0x001
#define VMM_FLAG_WRITE    0x002
#define VMM_FLAG_USER     0x004
#define VMM_FLAG_EXEC     0x000  /* exec is default (NX=0); use VMM_FLAG_NOEXEC to disable */
#define VMM_FLAG_NOEXEC   0x8000000000000000ULL  /* NX bit (bit 63) */
#define VMM_FLAG_COW      0x200  /* software flag (reserved bit) */
#define VMM_FLAG_DIRTY    0x040
#define VMM_FLAG_ACCESSED 0x020
/* BUG-0136 FIX (A1-10): explicit OWNERSHIP tag on page-table frames.
 * Set (in a PDE) by walk_pt() when it allocates a PT inside a NON-kernel
 * address space; consumed by mem_vmm_destroy_address_space()'s
 * private-PDPT path, which frees only tables it can prove are private to
 * the dying AS. For the user-AS (per-process PD0) path destroy instead
 * proves ownership by DIVERGENCE from the kernel PD0 template, which
 * also covers the private PD0[2] split PT that create_user_address_space()
 * builds outside walk_pt(). Both replace the old fragile convention
 * ("every present non-huge entry in the user PD0 copy is a private PT"),
 * which silently relied on the kernel PD0 never containing split 2 MiB
 * pages. Bits 9-11 are PTE/PDE "available to software" per the x86-64
 * paging spec - the CPU ignores them. */
#define VMM_FLAG_PT_OWNER 0x400
/* KI-42 (WP-11b-realtek-wired-nic-fix4): explicit OWNERSHIP tag on a leaf
 * PTE.  mem_vmm_map_page() sets it on every page it maps for a NON-kernel
 * address space, whatever the access rights are (a PROT_NONE page is
 * still a page of that process).  mem_vmm_unmap_page() and
 * mem_vmm_protect_page() act on tagged leaves only, and mem_vmm_is_mapped()
 * counts them as mapped.  Kernel identity leaves - the ones a non-kernel
 * address space inherits from the kernel's tables - never carry the tag:
 * they are kernel state and stay read-only for that address space. */
#define VMM_FLAG_PAGE_OWNER 0x800

/* Default kernel page flags: present + writable. */
#define VMM_FLAGS_KERNEL (VMM_FLAG_PRESENT | VMM_FLAG_WRITE)
/* Default user page flags: present + writable + user. */
#define VMM_FLAGS_USER   (VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER)

/* Address space handle. 0 = kernel address space (identity-mapped). */
typedef u64 mem_vmm_as_t;

/* Page fault stats. */
typedef struct mem_vmm_fault_stats {
    u64 total_faults;
    u64 legal_faults;     /* handled successfully (stack growth, etc.) */
    u64 illegal_faults;   /* unhandled (bad access) */
    u64 stack_growth;     /* stack pages grown */
    u64 mem_heap_growth;      /* heap pages grown */
    u64 cow_faults;       /* copy-on-write faults */
} mem_vmm_fault_stats_t;

/* Initialize VMM (called after PMM). Sets up the kernel address space. */
void mem_vmm_init(void);

/* Get the kernel address space handle (the boot-time identity mapping). */
mem_vmm_as_t mem_vmm_kernel_as(void);

/* Create a new address space. Returns a PML4 physical address, or 0 on failure.
 * The new space has the kernel region mapped (so kernel code is accessible)
 * but user space is empty.
 * KI-42: the new space starts from copies of the kernel's entries, so some
 * of them link the KERNEL's own page tables.  Such tables are never written
 * through: the first map that needs one copies it into a frame of this
 * address space (walk_pt), and the kernel's table stays untouched. */
mem_vmm_as_t mem_vmm_create_address_space(void);

/* Destroy an address space and free all its page tables.
 * Do NOT call this on the kernel address space.
 * KI-42: only tables and pages that address space owns are freed.  A table
 * frame the kernel also links (same frame as the kernel's entry for that
 * slot) is kernel-owned and is skipped; a leaf is freed only when it is
 * tagged VMM_FLAG_PAGE_OWNER. */
void mem_vmm_destroy_address_space(mem_vmm_as_t as);

/* Map a virtual page to a physical page in the given address space.
 * flags is a bitmask of VMM_FLAG_*.
 * Returns 0 on success, -1 on failure. */
int mem_vmm_map_page(mem_vmm_as_t as, u64 vaddr, u64 paddr, u64 flags);

/* Unmap a virtual page. Returns the physical address that was mapped, or 0.
 * KI-42: in a non-kernel address space only a leaf tagged
 * VMM_FLAG_PAGE_OWNER can be unmapped; a kernel identity leaf (shared
 * table or snapshot copy) makes this a no-op that returns 0. */
u64 mem_vmm_unmap_page(mem_vmm_as_t as, u64 vaddr);

/* Change protection flags of a mapped page.
 * Returns 0 on success, -1 if the page wasn't mapped.
 * KI-42: in a non-kernel address space only a leaf tagged
 * VMM_FLAG_PAGE_OWNER can be re-protected (a kernel identity leaf never
 * gains USER rights this way). */
int mem_vmm_protect_page(mem_vmm_as_t as, u64 vaddr, u64 flags);

/* Query whether a virtual address is mapped. Returns 1 if mapped, 0 if not.
 * If paddr_out is non-NULL, stores the physical address.
 * KI-42: for the kernel address space every PRESENT leaf counts.  For any
 * other address space only a leaf tagged VMM_FLAG_PAGE_OWNER counts: the
 * kernel identity leaves it inherited are kernel state, not a mapping of
 * that address space. */
int mem_vmm_is_mapped(mem_vmm_as_t as, u64 vaddr, u64 *paddr_out);

/* BUG-AUD-2a-001 FIX (P0): user-pointer validation variant - the leaf
 * PTE must carry USER (and WRITE when require_write).  Used by the
 * syscall access_ok fence so supervisor (kernel) pages can never pass
 * a user-buffer check even when they are PRESENT-walkable. */
int mem_vmm_is_mapped_user(mem_vmm_as_t as, u64 vaddr, int require_write,
                           u64 *paddr_out);

/* BUG-AUD-2a-002/#4 FIX (P1): force 4 KiB granularity for the 2 MiB
 * region containing vaddr (splits the kernel huge PDE so page-granular
 * map/unmap operations stop being silent no-ops). Returns 0 on
 * success, -1 if the split could not be performed. */
int mem_vmm_split_huge_page(mem_vmm_as_t as, u64 vaddr);

/* Switch to the given address space (loads CR3). */
void mem_vmm_switch_as(mem_vmm_as_t as);

/* Get the current address space (reads CR3). */
mem_vmm_as_t mem_vmm_current_as(void);

/* Register a page fault handler. Called BEFORE the default handler.
 * Return 1 = handled (resume), 0 = let L0 handle. */
typedef int (*mem_vmm_fault_handler_fn)(u64 vaddr, u64 error_code, u64 rip);
void mem_vmm_register_fault_handler(mem_vmm_fault_handler_fn fn);

/* Get fault statistics. */
void mem_vmm_get_fault_stats(mem_vmm_fault_stats_t *out);

/* Called by the exception dispatcher when a #PF occurs.
 * Returns 1 if the fault was handled (resume), 0 if illegal (halt). */
int mem_vmm_handle_page_fault(u64 vaddr, u64 error_code, u64 rip, u64 faulting_rsp);

#endif /* OC_VMM_H */
