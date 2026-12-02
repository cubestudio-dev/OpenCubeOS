/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10d-fix2
 * File: kernel/core/core_power.c
 * Purpose: power management - shutdown / suspend / halt / reboot.
 *
 * Real hardware paths only - no stubs:
 *   - QEMU/PIIX4 ACPI power-off: PM1a_CNT at port 0x604, write 0x2000
 *     (SLP_EN bit 13).  This is the port the i440fx machine exposes when
 *     ACPI is enabled (the default under SeaBIOS).
 *   - Bochs and old QEMU builds: port 0xB004, value 0x2000.
 *   - Legacy APM: word write of 0x0000 to port 0xF000.
 *   - Reboot: 8042 keyboard-controller pulse (port 0x64, cmd 0xFE) with
 *     the ACPI RESET_REG (port 0xCF9, "hard reset" sequence 0x02 then
 *     0x06) as fallback - the same path the WP-10u reboot used.
 *   - Halt: flush every block device first (same guarantee shutdown/
 *     reboot give - BUG-0288), then cli + hlt loop (interrupts stay
 *     disabled so nothing wakes us).
 *
 * Every shutdown/reboot/halt path first flushes every present block
 * device: the FAT32 /etc volume, the A/B flag partition and any mounted
 * fs must survive the power transition (same guarantee the WP-10u
 * reboot gave).
 */
#include "svc_power_core.h"
#include "svc_block_drivers.h"
#include "drv_bus_acpi.h"
#include "drv_bus_acpi_power.h"
#include "core_console_screen.h"
#include "core_timer.h"
#include "core_sched.h"
#include "core_boot_state.h"   /* 3.0.0-WP07a: the clean-reboot marker */

#include <stdint.h>
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

/* ------------------------------------------------------------------ */
/* port I/O (self-contained; ota_ab_update.c keeps its own copies)         */
/* ------------------------------------------------------------------ */

static inline void pwr_outb(u16 port, u8 val) {
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline void pwr_outw(u16 port, u16 val) {
    __asm__ volatile("outw %0, %1" : : "a"(val), "Nd"(port));
}

static inline u8 pwr_inb(u16 port) {
    u8 v;
    __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static void pwr_io_wait(void) {
    for (int i = 0; i < 100000; i++) {
        u8 st = pwr_inb(0x64);
        if (!(st & 2)) break;
    }
}

/* ------------------------------------------------------------------ */
/* block-device flush (before every power transition)                  */
/* ------------------------------------------------------------------ */

void core_power_flush_blk(void) {
    int n = driver_block_num_devices();
    for (int i = 0; i < n; i++) {
        driver_block_device_t *dev = driver_block_get_device(i);
        if (dev && dev->present) driver_block_flush(dev);
    }
}

/* ------------------------------------------------------------------ */
/* halt                                                                */
/* ------------------------------------------------------------------ */

void core_power_halt(void) {
    /* BUG-0288 FIX (A3-11): halt previously stopped the CPU WITHOUT
     * flushing the block write-back cache, while shutdown/reboot both
     * flush first.  Dirty cache contents (driver_block_write_sectors
     * callers) were silently lost at the next power transition, and the
     * shutdown-failure fallback below halts too - one fix covers both.
     * Same ordering as the other two paths: flush BEFORE any output or
     * state change so a flush error is still visible. */
    core_power_flush_blk();
    screen_console_puts(l0_tr_("power_core_system_halted"));
    screen_console_show_cursor(0);
    __asm__ volatile("cli");
    for (;;) __asm__ volatile("hlt");
}

/* ------------------------------------------------------------------ */
/* reboot (moved from kernel/ota_ab_update.c, WP-10u path preserved)        */
/* ------------------------------------------------------------------ */

void core_power_reboot(void) {
    /* flush every block device so the update survives the reset */
    core_power_flush_blk();
    screen_console_puts("Rebooting...\n");
    /* 3.0.0-WP07a: mark the boot CLEAN so OCBL's next-boot diagnosis
     * does not judge this deliberate reboot a failure, and disarm the
     * watchdog relay before the pulse. */
    boot_state_clean_reboot();
    /* 8042 keyboard controller reset (mainstream PC method) */
    pwr_io_wait();
    pwr_outb(0x64, 0xFE);
    /* fallback: ACPI RESET_REG port 0xCF9 (works on QEMU/edk2) */
    pwr_io_wait();
    pwr_outb(0xCF9, 0x02);
    pwr_outb(0xCF9, 0x06);
    for (;;) {
        __asm__ volatile("hlt");
    }
}

/* ------------------------------------------------------------------ */
/* shutdown                                                            */
/* ------------------------------------------------------------------ */

int core_power_shutdown(void) {
    core_power_flush_blk();
    screen_console_puts(l0_tr_("power_core_powering_off"));

    /* WP-10-input_chipset: real ACPI S5 through the FADT + \_S5 package
     * when the platform provides it (the mainstream path); the legacy
     * ports below remain as fallback for ACPI-less platforms. */
    if (driver_acpi_available() && driver_acpi_power_slp_typ(5) >= 0) {
        if (driver_acpi_power_enter_s5() == 0) return 0;   /* unreachable */
    }

    /* 1. QEMU / PIIX4 ACPI PM1a_CNT (SLP_EN, SLP_TYP = 0) */
    pwr_outw(0x604, 0x2000);
    /* 2. Bochs-compatible shutdown port */
    pwr_outw(0xB004, 0x2000);
    /* 3. legacy APM shutdown word */
    pwr_outw(0xF000, 0x0000);

    /* give the ports a moment; if we are still here the machine
     * does not support any known power-off path */
    for (volatile int i = 0; i < 2000000; i++) { /* spin briefly */ }
    return OC_POWER_E_UNSUPPORTED;
}

/* ------------------------------------------------------------------ */
/* suspend                                                             */
/* ------------------------------------------------------------------ */

int core_power_suspend(void) {
    /* WP-10-input_chipset: real ACPI S3 (suspend to RAM) through the
     * FADT PM1a_CNT + \_S3 package + the FACS waking vector. The
     * machine stops in the sleep-write asm stub and resumes through
     * the 32-bit trampoline (see driver_acpi_power.c).
     *
     * WP-07: SLEEP_ARMED brackets the whole sleep window - set
     * BEFORE the SLP_EN write, cleared the moment the resume path
     * returns.  A reboot that still sees the flag = the wake vector
     * died; OCBL records WAKE_FAILED and OCIRE offers the rollback
     * menu. */
    if (driver_acpi_available() && driver_acpi_power_slp_typ(3) >= 0) {
        extern void boot_state_sleep_arm(void);
        extern void boot_state_sleep_disarm(void);
        screen_console_puts(l0_tr_("power_core_entering_s_suspend_to_ram"));
        boot_state_sleep_arm();
        int rc = driver_acpi_power_enter_s3();
        if (rc == 0) {
            /* we are BACK: clear the wake-failure flag before any
             * re-arm work can take the machine down */
            boot_state_sleep_disarm();
            /* 3.0.0-WP03 G2: re-arm runs here (was inline in the ACPI
             * driver's resume path): platform state first, ACPI side
             * second, interrupts last - the original ordering. */
            pwr_s3_rearm();
            driver_acpi_power_rearm_acpi();
            __asm__ volatile("sti");
            screen_console_puts(l0_tr_("power_core_resumed_from_s"));
            return 0;
        }
        /* the sleep write itself failed - never slept: unarm */
        boot_state_sleep_disarm();
        screen_console_puts(l0_tr_("power_core_s_resume_failed"));
        return rc;
    }
    /* ACPI-less platform: be honest instead of pretending. */
    return OC_POWER_E_UNSUPPORTED;
}

/* ------------------------------------------------------------------ */
/* shell command handlers                                              */
/* ------------------------------------------------------------------ */

int pwr_cmd_shutdown(const char *args) {
    (void)args;
    screen_console_puts(l0_tr_("power_core_shutting_down"));
    if (core_power_shutdown() != 0) {
        screen_console_puts(l0_tr_("power_core_power_off_not_supported_system_halted"));
        core_power_halt();
    }
    return 0; /* unreachable on success */
}

int pwr_cmd_suspend(const char *args) {
    (void)args;
    screen_console_puts("Suspending...\n");
    if (core_power_suspend() != 0) {
        screen_console_puts(l0_tr_("power_cmds_test_suspend_not_supported_acpi_required"));
        return 1;
    }
    return 0; /* unreachable until S3 exists */
}

/* BUG-0346 (RUNTIME): 'sleep' now means DELAY - the universal meaning
 * of the command.  It used to be a literal alias of suspend, so
 * 'sleep 2' printed "Suspending... Suspend not supported (ACPI
 * required)" instead of waiting 2 seconds.  Suspending to RAM keeps
 * its own command ('suspend'); this handler parses <seconds> with up
 * to 3 fractional digits (milliseconds) and yields until the wall
 * clock passes the deadline. */
/* 3.0.0-WP03 G4: one-shot wake callback for pwr_cmd_sleep (timer IRQ
 * context): re-queue the sleeper. */
static void pwr_sleep_wake(void *ctx) {
    core_kthread_wake((tid_t)(uintptr_t)ctx);
}

int pwr_cmd_sleep(const char *args) {
    if (!args || !args[0]) {
        screen_console_puts(l0_tr_("power_core_usage_sleep_e_g_sleep_sleep"));
        return 1;
    }
    u64 whole = 0;
    u64 frac_ms = 0;
    int i = 0;
    while (args[i] >= '0' && args[i] <= '9') {
        if (whole < 1000000ull) whole = whole * 10u + (u64)(args[i] - '0');
        i++;
    }
    if (args[i] == '.') {
        i++;
        int digits = 0;
        while (args[i] >= '0' && args[i] <= '9') {
            if (digits < 3) frac_ms = frac_ms * 10u + (u64)(args[i] - '0');
            i++;
            digits++;
        }
        while (digits < 3) { frac_ms *= 10u; digits++; }  /* scale to ms */
    }
    while (args[i] == ' ') i++;
    if (args[i] != 0) {
        screen_console_puts(l0_tr_("power_core_sleep_invalid_time"));
        return 1;
    }
    u64 ms = whole * 1000ull + frac_ms;
    /* 3.0.0-WP03 G4: the v2.0.0 sti;hlt park is UNSAFE when the parked
     * task is preempted mid-halt: the scheduler saves the switch-point
     * flags (IF=0), so the resumed task can drop back onto the hlt
     * with interrupts disabled and freeze forever - the failure mode
     * the v2.0.0 launcher fix documented (l1_launcher.c).  The OCIRE
     * log agent (a ring-3 process calling SYS_L1SVC power sleep every
     * 5 s alongside other running tasks) hit it live: its first sleep
     * froze mid-park in the supervised battery.  Proper fix: BLOCK on
     * the scheduler with a one-shot timer callback as the waker - the
     * same primitive the pipe reads use from their syscall frames
     * (proven since WP-08a).  No halt, no CPU burn; the timer IRQ
     * wakes the task, the syscall then returns to ring 3 normally.
     * core_timer_register_oneshot failing (table full) falls back to
     * the preemptible sti+pause spin - correct, just warmer. */
    {
        tid_t me = core_kthread_current_tid();
        int tid_timer = core_timer_register_oneshot(pwr_sleep_wake,
                                                    (void *)(uintptr_t)me,
                                                    ms);
        if (tid_timer >= 0) {
            core_kthread_block();
            return 0;
        }
        u64 deadline = core_timer_now_ms() + ms;
        while (core_timer_now_ms() < deadline) {
            __asm__ volatile("sti");
            __asm__ volatile("pause");
        }
    }
    return 0;
}


int pwr_cmd_reboot(const char *args) {
    (void)args;
    /* moved from ota_ab_update.c (WP-10u): flush + 8042 + 0xCF9 fallback */
    core_power_reboot();
    return 0; /* unreachable */
}

/* ------------------------------------------------------------------ */
/* L1 extension surface (kernel/ext.h, WP-10d-fix2)                    */
/* ------------------------------------------------------------------ */

int l1_ext_power_shutdown(void) {
    return core_power_shutdown();
}

int l1_ext_power_suspend(void) {
    return core_power_suspend();
}

void l1_ext_power_halt(void) {
    core_power_halt();
}

void l1_ext_power_reboot(void) {
    core_power_reboot();
}
