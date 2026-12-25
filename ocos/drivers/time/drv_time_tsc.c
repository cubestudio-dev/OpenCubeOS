/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10-timer_rtc / WP-compat-and-security-hardening B3
 * File: drivers/time/driver_tsc.c
 * Purpose: TSC reads + calibration against PIT / HPET / PM timer / RTC.
 */
#include "drv_time_tsc.h"
#include "drv_time_hpet.h"
#include "drv_time_pmtimer.h"
#include "drv_time_cmos_rtc.h"
#include "core_timer.h"
#include "core_sched.h"

#include <stdint.h>

static u64         g_hz = 0;
static const char *g_source = "none";

u64 driver_tsc_read(void) {
    u32 lo, hi;
    /* cpuid serializes the pipeline so rdtsc is not reordered ahead of
     * the code that means to bracket it. */
    __asm__ volatile("cpuid" : : : "rax", "rbx", "rcx", "rdx");
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((u64)hi << 32) | (u64)lo;
}

int driver_tsc_invariant(void) {
    u32 a, b, c, d;
    __asm__ volatile("cpuid"
                     : "=a"(a), "=b"(b), "=c"(c), "=d"(d)
                     : "a"(0x80000007u));
    return (d >> 8) & 1;
}

/* ---- PIT reference ------------------------------------------------------ */

int driver_tsc_calibrate_pit(u64 *hz_out) {
    u64 ms0 = core_timer_now_ms();
    u64 t0 = driver_tsc_read();
    u64 ms;
    do {
        /* v2.0.0: sti;hlt park - runs on the SYS_L1SVC dispatch frame;
         * core_sched_yield from there deadlocks (see cmos_rtc note). */
        __asm__ volatile("sti; hlt");
        ms = core_timer_now_ms();
    } while (ms - ms0 < 1100);
    u64 t1 = driver_tsc_read();
    if (t1 <= t0 || ms <= ms0) return -1;
    u64 hz = (t1 - t0) * 1000ull / (ms - ms0);
    if (hz == 0) return -1;
    if (hz_out) *hz_out = hz;
    return 0;
}

/* ---- HPET reference ------------------------------------------------------ */

int driver_tsc_calibrate_hpet(u64 *hz_out) {
    if (!driver_hpet_available()) return -1;
    u64 hpet_hz = driver_hpet_freq_hz();
    if (hpet_hz == 0) return -1;
    /* The main counter is frozen while GEN ENABLE_CNF is clear (the
     * boot default); measuring against a frozen counter would spin
     * forever, so enable it for the window and restore. */
    int was_enabled = driver_hpet_ensure_enabled();
    u64 c0 = driver_hpet_counter_read();
    u64 t0 = driver_tsc_read();
    u64 need = hpet_hz / 10;                 /* 0.1 s of HPET ticks */
    u64 c1 = c0;
    while (c1 - c0 < need) {
        c1 = driver_hpet_counter_read();
        __asm__ volatile("pause");
    }
    u64 t1 = driver_tsc_read();
    driver_hpet_restore_enabled(was_enabled);
    u64 dticks = c1 - c0;
    if (t1 <= t0 || dticks == 0) return -1;
    u64 hz = (t1 - t0) * hpet_hz / dticks;
    if (hz == 0) return -1;
    if (hz_out) *hz_out = hz;
    return 0;
}

/* ---- ACPI PM timer reference --------------------------------------------- */

int driver_tsc_calibrate_pmtimer(u64 *hz_out) {
    if (!driver_pmtimer_available()) return -1;
    u64 pmt_hz = driver_pmtimer_hz_measured();
    if (pmt_hz == 0) return -1;              /* needs a PIT calibration */
    u32 p0 = driver_pmtimer_read();
    u64 t0 = driver_tsc_read();
    u32 need = (u32)(pmt_hz / 2);            /* 0.5 s < one 24-bit wrap */
    u32 p1 = p0;
    while (driver_pmtimer_delta32(p0, p1) < need) {
        p1 = driver_pmtimer_read();
        __asm__ volatile("pause");
    }
    u64 t1 = driver_tsc_read();
    u32 dticks = driver_pmtimer_delta32(p0, p1);
    if (t1 <= t0 || dticks == 0) return -1;
    u64 hz = (t1 - t0) * pmt_hz / dticks;
    if (hz == 0) return -1;
    if (hz_out) *hz_out = hz;
    return 0;
}

/* ---- RTC 1024 Hz system-tick reference (B3) ------------------------------ */

int driver_tsc_calibrate_rtc(u64 *hz_out) {
    if (!driver_cmos_rtc_pie_system_active()) return -1;
    u64 c0 = driver_cmos_rtc_irq_periodic();
    /* Park (sti;hlt - same frame discipline as the PIT path) until a
     * fresh tick edge, so the window starts on a boundary. */
    while (driver_cmos_rtc_irq_periodic() == c0)
        __asm__ volatile("sti; hlt");
    u64 t0 = driver_tsc_read();
    u64 want = c0 + 32;                       /* 32 ticks = 31.25 ms */
    while (driver_cmos_rtc_irq_periodic() < want)
        __asm__ volatile("sti; hlt");
    u64 t1 = driver_tsc_read();
    if (t1 <= t0) return -1;
    u64 hz = (t1 - t0) * 1024ull / 32ull;
    if (hz == 0) return -1;
    if (hz_out) *hz_out = hz;
    return 0;
}

/* ---- cached calibration --------------------------------------------------- */

static void cache_calibration(u64 hz, const char *source) {
    g_hz = hz;
    g_source = source;
}

int driver_tsc_calibrated(u64 *hz_out, const char **source_out) {
    if (g_hz == 0) return -1;
    if (hz_out) *hz_out = g_hz;
    if (source_out) *source_out = g_source;
    return 0;
}

const char* driver_tsc_source(void) { return g_source; }

/* KI-WP11B-24 (WP-11b-fix3): a wall-clock deadline for a bounded wait.
 * A syscall runs with IF=0, so the timer tick does not advance inside one,
 * and a wait bounded by core_timer_ticks() alone never times out there (it
 * ends only when the event happens).  The TSC keeps counting with the
 * interrupts masked: a wait that is ALSO bounded by this deadline ends on
 * time.  Returns 0 while the time is not up, 1 when it is, and 0 for good
 * when no calibration is cached (the caller's tick bound then governs,
 * exactly as before). */
int driver_tsc_deadline_ms(u64 tsc_start, u64 ms) {
    u64 hz = 0;
    if (driver_tsc_calibrated(&hz, (const char **)0) != 0 || !hz) return 0;
    return (driver_tsc_read() - tsc_start) >= (hz / 1000u) * ms;
}

/* Cache the best available calibration: HPET first (most precise),
 * then the PM timer, then the RTC 1024 Hz system tick (B3: the early
 * kmain window - fast, ~31 ms, available before HPET/PM timer come
 * up), then the PIT (slowest, always there). */
void driver_tsc_autocalibrate(void) {
    u64 hz;
    if (driver_tsc_calibrate_hpet(&hz) == 0) {
        cache_calibration(hz, "hpet");
        return;
    }
    if (driver_tsc_calibrate_pmtimer(&hz) == 0) {
        cache_calibration(hz, "pmtimer");
        return;
    }
    if (driver_tsc_calibrate_rtc(&hz) == 0) {
        cache_calibration(hz, "rtc");
        return;
    }
    if (driver_tsc_calibrate_pit(&hz) == 0) {
        cache_calibration(hz, "pit");
    }
}

/* ---- TSC-driven delay ------------------------------------------------------ */

int driver_tsc_delay_ms(u64 ms, u64 *actual_ms) {
    if (g_hz == 0) driver_tsc_autocalibrate();
    if (g_hz == 0) return -1;
    if (ms == 0) ms = 1;
    u64 t0 = driver_tsc_read();
    u64 ms0 = core_timer_now_ms();
    u64 need = ms * g_hz / 1000ull;
    while (driver_tsc_read() - t0 < need) {
        __asm__ volatile("pause");
    }
    u64 ms1 = core_timer_now_ms();
    if (actual_ms) *actual_ms = ms1 - ms0;
    return 0;
}

void driver_tsc_pause_us(u64 us) {
    if (us == 0) {
        __asm__ volatile("pause");
        return;
    }
    if (g_hz != 0) {
        /* Calibrated path: exact wall-clock microsecond spin.  The raw
         * rdtsc (not the cpuid-serialized driver_tsc_read) keeps the
         * spin cheap; the cpuid fence matters for bracketing real
         * events, not for a paced idle. */
        u32 lo, hi;
        __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
        u64 t0 = ((u64)hi << 32) | (u64)lo;
        u64 need = us * g_hz / 1000000ull;
        if (need == 0) need = 1;
        for (;;) {
            __asm__ volatile("pause");
            __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
            if (((u64)hi << 32 | (u64)lo) - t0 >= need) return;
        }
    }
    /* Uncalibrated fallback: bounded pure-CPU spin, ~us at any post-2005
     * x86_64 clock (>= 1 GHz -> >= 1 cycle per ns).  Approximate time,
     * ZERO port I/O - the property that matters on a hypervisor. */
    u64 spins = us * 400ull;
    for (u64 i = 0; i < spins; i++)
        __asm__ volatile("pause");
}
