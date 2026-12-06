/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10-input_chipset
 * File: kernel/arch/x86_64/arch_lapic.c
 * Purpose: Local APIC (xAPIC) enable/EOI/self-IPI + MSI vector
 *          dispatch. See arch_lapic.h for the vector layout.
 */
#include "arch_lapic.h"
#include "core_lib_string.h"
#include "core_mm_vmm.h"

#include <stdint.h>

/* ---- xAPIC MMIO window (identity-mapped, first 4 GiB) ---- */
#define LAPIC_BASE_DEFAULT  0xFEE00000ull
#define LAPIC_MSR           0x1B

/* register offsets (xAPIC) */
#define LAPIC_REG_ID        0x020
#define LAPIC_REG_EOI       0x0B0
#define LAPIC_REG_SPURIOUS  0x0F0
#define LAPIC_REG_ESR       0x280
#define LAPIC_REG_ICR_LOW   0x300
#define LAPIC_REG_ICR_HIGH  0x310
#define LAPIC_REG_LVT_TIMER 0x320
#define LAPIC_REG_LVT_THERM 0x330
#define LAPIC_REG_LVT_PERF  0x340
#define LAPIC_REG_LVT_LINT0 0x350
#define LAPIC_REG_LVT_LINT1 0x360
#define LAPIC_REG_LVT_ERROR 0x370

static volatile u32 *g_lapic;
static int g_present;

/* K-11: the LAPIC window is an ordinary page-table mapping and can be lost
 * while the boot is still bringing drivers up (measured: the PDE for
 * 0xFEE00000 comes back not-present with error_code 0x0, i.e. zeroed, on
 * roughly 1 boot in 10). Rather than assume it once at init time, verify it
 * before every register access and rebuild it when missing. The rebuild uses
 * mem_vmm_map_page on the LAPIC's own 4 KiB page; the page-table walk splits
 * the enclosing 2 MiB PDE but fills all 512 entries with the same physical
 * pages, so the surrounding identity map is unchanged. */
static int g_lapic_mapped_ok;      /* set once the window is confirmed */
static u64 g_lapic_base_ea;

static void lapic_ensure_mapped(void) {
    u64 cr3v, i4, i3, i2;
    volatile u64 *pm, *pp, *pd;
    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3v));
    pm = (volatile u64*)(uintptr_t)(cr3v & 0x000FFFFFFFFFF000ULL);
    i4 = (g_lapic_base_ea >> 39) & 0x1FF;
    i3 = (g_lapic_base_ea >> 30) & 0x1FF;
    i2 = (g_lapic_base_ea >> 21) & 0x1FF;
    if (!(pm[i4] & 1)) goto remap;
    pp = (volatile u64*)(uintptr_t)(pm[i4] & 0x000FFFFFFFFFF000ULL);
    if (!(pp[i3] & 1)) goto remap;
    if (pp[i3] & 0x80) return;                    /* 1 GiB page: mapped */
    pd = (volatile u64*)(uintptr_t)(pp[i3] & 0x000FFFFFFFFFF000ULL);
    /* A present PDE is NOT sufficient. A 2 MiB (PS=1) entry must actually
     * cover the LAPIC's physical address; anything else - a zeroed entry, a
     * bogus base, or a 4 KiB table whose leaf does not map our page - would
     * fault with error_code 0x0/0x8 exactly as observed. Verify the whole
     * chain down to the leaf. */
    if (pd[i2] & 1) {
        if (pd[i2] & 0x80) {
            u64 base2m = pd[i2] & 0x000FFFFFFFE00000ULL;
            if (base2m <= g_lapic_base_ea &&
                g_lapic_base_ea < base2m + 0x200000ULL) return;   /* good */
        } else {
            volatile u64 *pt = (volatile u64*)(uintptr_t)(pd[i2] & 0x000FFFFFFFFFF000ULL);
            u64 i1 = (g_lapic_base_ea >> 12) & 0x1FF;
            if ((pt[i1] & 1) &&
                (pt[i1] & 0x000FFFFFFFFFF000ULL) == (g_lapic_base_ea & 0x000FFFFFFFFFF000ULL))
                return;                                            /* good */
        }
    }
remap:
    {
        extern int mem_vmm_map_page(u64, u64, u64, u64);
        extern u64 mem_vmm_kernel_as(void);
        (void)mem_vmm_map_page(mem_vmm_kernel_as(), g_lapic_base_ea,
                               g_lapic_base_ea,
                               VMM_FLAG_PRESENT | VMM_FLAG_WRITE);
    }
}

static inline u32 lapic_read(u32 reg) {
    if (g_lapic_mapped_ok) lapic_ensure_mapped();
    return g_lapic[reg / 4];
}

static inline void lapic_write(u32 reg, u32 val) {
    if (g_lapic_mapped_ok) lapic_ensure_mapped();
    g_lapic[reg / 4] = val;
}

int arch_lapic_init(void) {
    /* CPUID leaf 1, EDX bit 9 = APIC present. */
    u32 a, b, c, d;
    __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(1));
    if (!(d & (1u << 9))) return -1;

    /* IA32_APIC_BASE: base address (bits 12..35) + global enable (11).
     * The base mask must strip bits 0..11 - they are reserved plus the
     * BSP flag (bit 8) and the enable bit (bit 11); keeping them made
     * every LAPIC register land 0x900 bytes off (g_lapic = 0xFEE00900),
     * so reads silently returned 0 (a fake "APIC id 0") and writes hit
     * illegal offsets (ESR bit7 = illegal-register-address, the exact
     * 0x80 QEMU reported) while the self-IPI never went out. */
    u32 lo, hi;
    __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(LAPIC_MSR));
    u64 base = ((u64)(hi & 0xFu) << 32) | (lo & 0xFFFFF000ull);
    if (!base) base = LAPIC_BASE_DEFAULT;
    if (base >= 0x100000000ull) return -1;   /* x2APIC range not supported */

    /* K-11 DIAGNOSTIC: report the PDE backing the LAPIC window right before
     * the first register access. Prints only when the mapping is wrong, so a
     * healthy boot stays quiet. */
    {
        u64 cr3v; __asm__ volatile("mov %%cr3, %0" : "=r"(cr3v));
        volatile u64 *pm = (volatile u64*)(uintptr_t)(cr3v & 0x000FFFFFFFFFF000ULL);
        u64 i4 = (base >> 39) & 0x1FF, i3 = (base >> 30) & 0x1FF;
        u64 i2 = (base >> 21) & 0x1FF;
        if ((pm[i4] & 1)) {
            volatile u64 *pp = (volatile u64*)(uintptr_t)(pm[i4] & 0x000FFFFFFFFFF000ULL);
            if ((pp[i3] & 1) && !(pp[i3] & 0x80)) {
                volatile u64 *pd = (volatile u64*)(uintptr_t)(pp[i3] & 0x000FFFFFFFFFF000ULL);
                if (!(pd[i2] & 1)) {
                    /* K-11: the mapping was lost. Recreate it instead of
                     * faulting. mem_vmm_map_page() splits this 2 MiB PDE into
                     * a 4 KiB page table and fills all 512 entries with the
                     * same physical pages, so the surrounding identity
                     * mapping is preserved exactly - only the granularity
                     * changes. */
                    extern int mem_vmm_map_page(u64, u64, u64, u64);
                    extern u64 mem_vmm_kernel_as(void);
                    if (mem_vmm_map_page(mem_vmm_kernel_as(), base, base,
                                         VMM_FLAG_PRESENT | VMM_FLAG_WRITE) != 0)
                        return -1;
                }
            }
        }
    }

    g_lapic = (volatile u32*)(uintptr_t)base;
    g_lapic_base_ea = base;
    /* Enable the self-check BEFORE the first register touch: init itself
     * reads SPURIOUS/LVT right below, and the mapping can already be gone
     * by then (measured: error_code 0x0 = entry zeroed). */
    g_lapic_mapped_ok = 1;
    if (!(lo & (1u << 11))) {
        /* globally disabled: enable via MSR */
        lo |= (1u << 11);
        __asm__ volatile("wrmsr" :: "a"(lo), "d"(hi), "c"(LAPIC_MSR));
    }

    /* Spurious-interrupt vector 0xFF + APIC software enable (bit 8). */
    lapic_write(LAPIC_REG_SPURIOUS, lapic_read(LAPIC_REG_SPURIOUS) | 0xFFu | (1u << 8));

    /* Mask the local sources the kernel does not use. LINT0/LINT1 are
     * deliberately LEFT AS THE FIRMWARE SET THEM: on the pc platform
     * the 8259 PIC delivers every legacy line (PIT, keyboard, serial,
     * ...) through LINT0 as ExtINT, so masking it here would silently
     * kill all PIC interrupts the moment the LAPIC comes up (observed
     * live: serial console input went dead right after init). */
    lapic_write(LAPIC_REG_LVT_TIMER,  lapic_read(LAPIC_REG_LVT_TIMER)  | (1u << 16));
    lapic_write(LAPIC_REG_LVT_THERM, lapic_read(LAPIC_REG_LVT_THERM) | (1u << 16));
    lapic_write(LAPIC_REG_LVT_PERF,  lapic_read(LAPIC_REG_LVT_PERF)  | (1u << 16));
    lapic_write(LAPIC_REG_LVT_ERROR, lapic_read(LAPIC_REG_LVT_ERROR) | (1u << 16));

    g_present = 1;
    return 0;
}

int arch_lapic_present(void) { return g_present; }

u32 arch_lapic_id(void) {
    if (!g_present) return 0;
    return (lapic_read(LAPIC_REG_ID) >> 24) & 0xFF;
}

/* xAPIC MSI message address: LAPIC MMIO base | (dest id << 12).
 * Single source of truth for the PCI/MSI layer (see the header note).
 * Uses LAPIC_BASE_DEFAULT because the xAPIC MSI address format is
 * defined against the LAPIC page; when the base is overridden from the
 * MSR the architectural message address stays this page, which is why
 * the constant is correct here even though the ACCESS path may move. */
u32 arch_lapic_msi_addr(void) {
    u32 dest = g_present ? (arch_lapic_id() & 0xFFu) : 0u;
    return (u32)(LAPIC_BASE_DEFAULT & 0xFFFFF000ULL) | (dest << 12);
}

void arch_lapic_eoi(void) {
    if (!g_present) return;
    lapic_write(LAPIC_REG_EOI, 0);
}

int arch_lapic_send_self_ipi(u8 vector) {
    if (!g_present) return -1;
    /* Self ICI: Delivery Mode 000 (fixed), Level 1 (assert), Trigger
     * edge, Destination Shorthand 01 = SELF ONLY. (The xAPIC shorthand
     * field is 00=none, 01=self, 10=all-incl-self, 11=all-EXCL-self -
     * the old 11 sent the message to every APIC *except* this one, so
     * on the single-BSP platform nobody ever received it and the
     * interrupt evaporated.) The ICR is written low-dword-only per the
     * xAPIC spec for the self shorthand. */
    u32 icr = (u32)vector | (1u << 14) | (1u << 18);
    lapic_write(LAPIC_REG_ICR_LOW, icr);
    return 0;
}

/* ---- MSI dispatch table (vectors 0x30..0x6F) ---- */

#define MSI_VEC_BASE   0x30
#define MSI_VEC_COUNT  0x40
#define MSI_CHAIN_LEN  4

typedef struct {
    arch_irq_handler_fn fn;
    void *ctx;
} msi_slot_t;

static msi_slot_t g_msi_slots[MSI_VEC_COUNT][MSI_CHAIN_LEN];
static u64 g_msi_counts[MSI_VEC_COUNT];

int arch_lapic_register_vector(int vector, arch_irq_handler_fn handler, void *ctx) {
    if (!g_present || !handler) return -1;
    if (vector < MSI_VEC_BASE || vector >= MSI_VEC_BASE + MSI_VEC_COUNT) return -1;
    int i = vector - MSI_VEC_BASE;
    for (int k = 0; k < MSI_CHAIN_LEN; k++) {
        if (g_msi_slots[i][k].fn == NULL) {
            g_msi_slots[i][k].fn  = handler;
            g_msi_slots[i][k].ctx = ctx;
            return 0;
        }
    }
    return -2;
}

int arch_lapic_unregister_vector(int vector, arch_irq_handler_fn handler, void *ctx) {
    if (vector < MSI_VEC_BASE || vector >= MSI_VEC_BASE + MSI_VEC_COUNT) return -1;
    int i = vector - MSI_VEC_BASE;
    for (int k = 0; k < MSI_CHAIN_LEN; k++) {
        if (g_msi_slots[i][k].fn == handler && g_msi_slots[i][k].ctx == ctx) {
            for (int j = k; j + 1 < MSI_CHAIN_LEN; j++) g_msi_slots[i][j] = g_msi_slots[i][j + 1];
            g_msi_slots[i][MSI_CHAIN_LEN - 1].fn  = NULL;
            g_msi_slots[i][MSI_CHAIN_LEN - 1].ctx = NULL;
            return 0;
        }
    }
    return -2;
}

u64 arch_lapic_vector_count(int vector) {
    if (vector < MSI_VEC_BASE || vector >= MSI_VEC_BASE + MSI_VEC_COUNT) return 0;
    return g_msi_counts[vector - MSI_VEC_BASE];
}

void arch_msi_dispatch(arch_irq_frame_t *f) {
    u64 v = f->int_no;
    if (v < MSI_VEC_BASE || v >= MSI_VEC_BASE + MSI_VEC_COUNT) return;
    int i = (int)(v - MSI_VEC_BASE);
    /* Early EOI (same policy as arch_irq_dispatch, BUG-002): the LAPIC
     * may deliver the next message as soon as handlers run. */
    arch_lapic_eoi();
    g_msi_counts[i]++;
    for (int k = 0; k < MSI_CHAIN_LEN; k++) {
        if (g_msi_slots[i][k].fn) {
            g_msi_slots[i][k].fn(g_msi_slots[i][k].ctx, f);
        }
    }
}
