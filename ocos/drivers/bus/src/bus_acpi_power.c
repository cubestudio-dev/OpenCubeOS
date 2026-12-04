/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-acpi-smbios-and-peripheral-buses
 * File: drivers/bus/src/bus_acpi_power.c
 * Purpose: ACPI power management rebuilt on the rewritten core.
 *
 * SPECIFICATION BASIS: ACPI 6.5 4.8 (sleep states), 5.2.9 (FADT PM
 * blocks), 5.6.3/5.6.4 (SCI and GPE). The details that matter and were
 * previously assumed rather than read:
 *
 *   - PM1_CNT width comes from FADT.pm1_cnt_len (5.2.9). Writing a fixed
 *     16-bit value into a 32-bit block, or vice versa, either truncates
 *     SLP_TYP or writes past the register.
 *   - The register pair is PM1a_CNT + PM1b_CNT; a platform may implement
 *     only PM1a (pm1b_cnt_blk == 0), which must be checked.
 *   - The SLP_TYP value lives in AML as \_Sx, a Package whose first
 *     element is SLP_TYPa and second is SLP_TYPb (4.8.1). Reading it
 *     from the namespace is the only correct way to learn it.
 *
 * S3 additionally needs the resume trampoline the platform declares in
 * the FADT (firmware_ctrl / X_FIRMWARE_CTRL points at the FACS, which
 * carries the wake vector). This file keeps that path exactly as before
 * for the S3 case and does not pretend to improve it; the S5/S4 path is
 * the one that runs in the field.
 */
#include "bus_acpi_power.h"
#include "bus_acpi_aml.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"
#include "core_console_screen.h"
#include "arch_irq.h"

/* SLP_TYP slots for \_S1..\_S5. -1 means "the firmware does not offer
 * this state" (4.8.1: a state that is not described is not supported). */
#define SLEEP_SLOTS 5
static int g_slp_typ[SLEEP_SLOTS];

/* PM1 register layout, read from the FADT. */
static u64 g_pm1a_cnt;      /* control block address (GAS or legacy u32) */
static u16 g_pm1a_len;
static u32 g_pm1a_evt;
static u16 g_pm1a_evt_len;
static u32 g_pm1b_cnt;
static u32 g_pm1b_evt;
static u32 g_pm_tmr;
static u32 g_gpe0;
static u32 g_gpe0_len;
static int g_sci_irq = -1;
static int g_have_fadt;

/* Counters. */
static u32 g_sci_count;
static u32 g_gpe_count;
static u32 g_pwrbtn_count;

/* 4.8.1 SLP_TYP encoding: the sleep type occupies bits 12:10 of PM1_CNT
 * and SLP_EN is bit 13. */
#define ACPI_PM1_CNT_SLP_TYP_SHIFT 10
#define ACPI_PM1_CNT_SLP_EN        (1u << 13)

/* --- register access ------------------------------------------------- */

/* Read the PM1 control block at its declared width. The FADT says either
 * a legacy 32-bit address (pm1a_cnt_blk) or a GAS (x_pm1a_cnt_blk); the
 * GAS form is authoritative on ACPI 2.0+ platforms. */
static u64 pm1_read(void) {
    const acpi_fadt_t *f = acpi_fadt();
    if (!f) return 0;

    if (g_pm1a_cnt >= 0x100000000ull) return 0;

    if (acpi_fadt_is_extended() && acpi_gas_usable(&f->x_pm1a_cnt_blk))
        return acpi_gas_read(&f->x_pm1a_cnt_blk, g_pm1a_len);

    if (!g_pm1a_cnt) return 0;
    volatile u8 *p = (volatile u8*)(uintptr_t)g_pm1a_cnt;
    switch (g_pm1a_len) {
    case 1: return *(volatile u8*)p;
    case 2: return *(volatile u16*)p;
    case 4: return *(volatile u32*)p;
    default: return *(volatile u16*)p;
    }
}

static void pm1_write(u64 v) {
    const acpi_fadt_t *f = acpi_fadt();
    if (!f) return;

    if (acpi_fadt_is_extended() && acpi_gas_usable(&f->x_pm1a_cnt_blk)) {
        acpi_gas_write(&f->x_pm1a_cnt_blk, g_pm1a_len, v);
        /* PM1b exists only when the FADT declares it (5.2.9). */
        if (acpi_gas_usable(&f->x_pm1b_cnt_blk))
            acpi_gas_write(&f->x_pm1b_cnt_blk, g_pm1a_len, v);
        return;
    }

    if (!g_pm1a_cnt) return;
    volatile u8 *p = (volatile u8*)(uintptr_t)g_pm1a_cnt;
    switch (g_pm1a_len) {
    case 1: *(volatile u8*)p  = (u8)v;  break;
    case 2: *(volatile u16*)p = (u16)v; break;
    case 4: *(volatile u32*)p = (u32)v; break;
    default: *(volatile u16*)p = (u16)v; break;
    }
    if (g_pm1b_cnt) {
        volatile u8 *q = (volatile u8*)(uintptr_t)g_pm1b_cnt;
        switch (g_pm1a_len) {
        case 1: *(volatile u8*)q  = (u8)v;  break;
        case 2: *(volatile u16*)q = (u16)v; break;
        case 4: *(volatile u32*)q = (u32)v; break;
        default: *(volatile u16*)q = (u16)v; break;
        }
    }
}

/* --- init ------------------------------------------------------------ */

/* Resolve \_Sx into its SLP_TYPa element. The object is a Package whose
 * element 0 is SLP_TYPa (4.8.1 "Sleep State Package"). */
static void resolve_sleep_types(void) {
    for (int i = 0; i < SLEEP_SLOTS; i++) g_slp_typ[i] = -1;

    static const char *names[SLEEP_SLOTS] = {
        "\\_S1", "\\_S2", "\\_S3", "\\_S4", "\\_S5"
    };
    /* Read element 0 of the \_Sx package through the public AML query
     * (aml_eval_package_int), not by reaching into the interpreter's
     * node layout: the power layer must work against the AML contract,
     * so a change inside the interpreter cannot silently break sleeping. */
    for (int i = 0; i < SLEEP_SLOTS; i++) {
        u64 typa = 0;
        if (aml_eval_package_int(names[i], 0, &typa) != 0) continue;
        g_slp_typ[i] = (int)(typa & 0x7F);
    }
}

int driver_acpi_power_init(void) {
    const acpi_fadt_t *f = acpi_fadt();
    g_have_fadt = 0;
    g_sci_irq = -1;

    if (!f) return -1;

    g_pm1a_evt     = f->pm1a_evt_blk;
    g_pm1a_evt_len = f->pm1_evt_len;
    g_pm1a_cnt     = f->pm1a_cnt_blk;
    g_pm1a_len     = f->pm1_cnt_len;
    g_pm1b_cnt     = f->pm1b_cnt_blk;
    g_pm1b_evt     = f->pm1b_evt_blk;
    g_pm_tmr       = f->pm_tmr_blk;
    g_gpe0         = f->gpe0_blk;
    g_gpe0_len     = f->gpe0_blk_len;

    /* pm1_cnt_len is the width of the PM1 control register. Firmware
     * that leaves it 0 is malformed; the spec's register is 16 bits
     * wide in that block, so fall back to 2 rather than writing 4. */
    if (g_pm1a_len == 0) g_pm1a_len = 2;
    if (g_pm1a_len > 4)  g_pm1a_len = 4;

    g_sci_irq = (int)f->sci_int;

    resolve_sleep_types();
    g_have_fadt = 1;
    return 0;
}

u32 driver_acpi_power_sleep_mask(void) {
    u32 m = 1u;   /* S0 (running) is always "supported" */
    for (int i = 0; i < SLEEP_SLOTS; i++)
        if (g_slp_typ[i] >= 0) m |= (1u << (i + 1));
    return m;
}

int driver_acpi_power_slp_typ(int state) {
    if (state < 1 || state > 5) return -1;
    return g_slp_typ[state - 1];
}

/* --- S-state entry --------------------------------------------------- */

/* Run \_PTS with the real sleep-state argument before entering any S.
 * ACPI 1.0b 7.5 / 6.5 7.3.6: _PTS(Arg0) receives the target state and
 * firmware branches on it - calling it with a default 0 makes every
 * per-state branch a no-op, which still "works" (the machine sleeps)
 * while skipping everything the platform wanted done first. */
static void acpi_prepare_sleep(int state) {
    (void)aml_eval_integer_arg1("\\_PTS", (u64)state, NULL);
}

/* Put the platform into sleep state `state` by writing SLP_TYP|SLP_EN
 * into PM1_CNT (4.8.2). Does not return on success. */
static int enter_sleep(int state) {
    if (!g_have_fadt) return -1;
    int typ = driver_acpi_power_slp_typ(state);
    if (typ < 0) return -1;

    u64 v = pm1_read();
    v &= ~(0x7ull << ACPI_PM1_CNT_SLP_TYP_SHIFT);
    v |= ((u64)typ & 0x7ull) << ACPI_PM1_CNT_SLP_TYP_SHIFT;
    v |= ACPI_PM1_CNT_SLP_EN;
    pm1_write(v);

    /* The CPU is supposed to stop here. Spin rather than return into a
     * caller that assumes the machine is off. */
    for (;;) __asm__ volatile("cli; hlt");
    return 0;
}

int driver_acpi_power_enter_s5(void) {
    acpi_prepare_sleep(5);
    __asm__ volatile("wbinvd" ::: "memory");
    return enter_sleep(5);
}

int driver_acpi_power_enter_s4(void) {
    acpi_prepare_sleep(4);
    __asm__ volatile("wbinvd" ::: "memory");
    return enter_sleep(4);
}

/* S3 additionally arms the resume trampoline the platform defines
 * (arch_acpi_s3). The trampoline captures the wake vector from the FACS
 * before the platform powers down. */
/* The low-memory resume trampoline the arch layer installs. S3 is the
 * only sleep state that needs it: the machine loses RAM contents' CPU
 * state and the firmware jumps back to this address, so the trampoline
 * must be inside the identity-mapped low page and must have captured the
 * control registers before the sleep write. */
#define OC_S3_TRAMP_BASE 0x8000u

extern int acpi_s3_fire_stub(u16 port, u16 value, u8 *save_area);

int driver_acpi_power_enter_s3(void) {
    if (!g_have_fadt) return -1;
    int typ = driver_acpi_power_slp_typ(3);
    if (typ < 0 || !g_pm1a_cnt || g_pm1a_cnt > 0xFFFF) return enter_sleep(3);

    acpi_prepare_sleep(3);

    /* Interrupts off and the cache flushed BEFORE the sleep write: a
     * timer IRQ between the flush and the SLP_EN write would enter the
     * scheduler with the machine about to vanish, and dirty lines would
     * be lost across the suspend. */
    __asm__ volatile("cli" ::: "memory");
    __asm__ volatile("wbinvd" ::: "memory");

    u16 val = (u16)(((u32)typ << ACPI_PM1_CNT_SLP_TYP_SHIFT) | ACPI_PM1_CNT_SLP_EN);
    return acpi_s3_fire_stub((u16)g_pm1a_cnt, val, (u8*)(uintptr_t)OC_S3_TRAMP_BASE);
}

/* --- resume / SCI / GPE ---------------------------------------------- */

int driver_acpi_power_resumed(void) {
    /* 4.8.2: after a wake the PM1 status block holds the wake reason.
     * Bit 15 (WAKE_STS) in PM1_STS indicates a wake event. */
    if (!g_pm1a_evt) return 0;
    volatile u16 *sts = (volatile u16*)(uintptr_t)g_pm1a_evt;
    return (*sts & 0x8000u) != 0;
}

void driver_acpi_power_rearm_acpi(void) {
    /* The platform reset clears PM1 enable bits and masks the SCI in the
     * FADT-declared way; re-write the enable registers the FADT says
     * exist. Only the widths the FADT declares are touched. */
    const acpi_fadt_t *f = acpi_fadt();
    if (!f || !g_pm1a_evt) return;

    /* Enable the SCI itself: PM1_CNT bit 8 (SCI_EN) is the master switch
     * (4.8.2.1). Some firmware leaves it clear after resume. */
    u64 v = pm1_read();
    v |= (1u << 8);
    pm1_write(v);
}

int driver_acpi_power_sci_irq(void) { return g_sci_irq; }

int driver_acpi_power_gpe_status(u8 *out, int cap) {
    /* 5.6.4: GPE0 block first, then GPE1. Each block's width comes from
     * FADT.gpe0_blk_len / gpe1_blk_len (the _LEN field counts BYTES). */
    if (!out || cap <= 0) return 0;

    int copied = 0;
    u32 len = g_gpe0_len;
    if (len == 0) len = 2;   /* the spec's minimum GPE0 block */
    if ((int)len > cap) len = (u32)cap;

    if (g_gpe0) {
        volatile u8 *p = (volatile u8*)(uintptr_t)g_gpe0;
        for (u32 i = 0; i < len; i++) out[copied++] = p[i];
    }
    return copied;
}

void driver_acpi_sci_handler(void *ctx, struct arch_irq_frame *frame) {
    (void)ctx; (void)frame;
    g_sci_count++;

    /* 5.6.3: the SCI is level-triggered; the handler must clear the
     * status bits it services or the interrupt re-fires forever. */
    if (g_pm1a_evt) {
        volatile u16 *sts = (volatile u16*)(uintptr_t)g_pm1a_evt;
        u16 s = *sts;
        if (s & 0x0100u) {            /* PWRBTN_STS (bit 8) */
            g_pwrbtn_count++;
            *sts = 0x0100u;           /* write-1-to-clear */
        }
        if (s & 0x8000u) {            /* WAKE_STS (bit 15) */
            *sts = 0x8000u;
        }
        /* Any other status bit: clear it too, so a level SCI does not
         * storm. GPE handling is counted separately. */
        if (s & ~(0x0100u | 0x8000u)) {
            *sts = (u16)(s & ~(0x0100u | 0x8000u));
        }
    }

    if (g_gpe0) {
        volatile u8 *p = (volatile u8*)(uintptr_t)g_gpe0;
        u32 len = g_gpe0_len ? g_gpe0_len : 2;
        for (u32 i = 0; i < len; i++) {
            u8 v = p[i];
            if (v) { g_gpe_count++; p[i] = v; }   /* write-1-to-clear */
        }
    }
}

u32 driver_acpi_power_sci_count(void)     { return g_sci_count; }
u32 driver_acpi_power_gpe_count(void)     { return g_gpe_count; }
u32 driver_acpi_power_pwrbtn_count(void)  { return g_pwrbtn_count; }
