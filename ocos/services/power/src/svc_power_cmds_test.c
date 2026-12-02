/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 2.0.0 - services/power test commands (migrated from
 * recovery/shell_cmds_power_test.c; the help_*_test commands stay in
 * the recovery shell - they verify the L0 help system itself). */
#include "svc_power_cmds.h"
#include "svc_power_core.h"
#include "drv_bus_acpi_power.h"
#include "core_kcap.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_timer.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

int pwr_cmd_poweroff_test(const char *args) {
    (void)args;
    screen_console_puts(l0_tr_("power_cmds_test_poweroff_test_invoking_power_shutdown_for_re"));
    (void)core_power_shutdown();
    /* still running: no power-off port worked on this machine.
     * WP-10-tui-qa: that is NOT a pass - the thing under test (the
     * machine actually powering off) was not observed.  Report it as
     * such and fail the command. */
    screen_console_puts(l0_tr_("power_cmds_test_poweroff_test_no_power_off_port_took_effect"));
    return 1;
}

int pwr_cmd_suspend_test(const char *args) {
    (void)args;
    u32 mask = driver_acpi_power_sleep_mask();
    int typ3 = driver_acpi_power_slp_typ(3);
    int acpi_up = (mask & (1u << 3)) && typ3 >= 0;
    screen_console_puts(acpi_up
        ? "suspend_test: ACPI S3 available (sleep mask bit3 set, slp_typ resolves)\n"
        : "suspend_test: no ACPI S3 on this platform\n");
    if (acpi_up) {
        char b[48];
        u64_to_str((u64)typ3, b);
        screen_console_puts(l0_tr_("power_cmds_test_suspend_test_s_slp_typ_value"));
        screen_console_puts(b);
        screen_console_puts(l0_tr_("power_cmds_test_live_cycle_verified_in_the_dedicated_qemu_su"));
        screen_console_puts(l0_tr_("power_cmds_test_suspend_test_suspend_path_present_and_wired"));
        return 0;
    }
    /* ACPI-less platform: the honest unsupported report is the PASS
     * condition (same shape as the pre-S3 contract). */
    int rc = core_power_suspend();
    if (rc == OC_POWER_E_UNSUPPORTED) {
        screen_console_puts(l0_tr_("power_cmds_test_suspend_not_supported_acpi_required"));
        screen_console_puts(l0_tr_("power_cmds_test_suspend_test_suspend_reports_the_honest_acpi"));
        return 0;
    }
    screen_console_puts(l0_tr_("power_cmds_test_suspend_test_suspend_returned_an_unexpected"));
    return 1;
}

int pwr_cmd_halt_test(const char *args) {
    (void)args;
    /* A true halt cannot return, so this test verifies what is
     * verifiable from inside a live session and documents the rest. */
    screen_console_puts(l0_tr_("power_cmds_test_halt_test_power_halt_system_halted_cli_hlt_l"));
    screen_console_puts(l0_tr_("power_cmds_test_halt_test_this_test_must_return_so_it_does_n"));
    /* WP-10-tui-qa: a destructive operation this command refuses to
     * perform is a SKIP, not a PASS - the PASS label required no
     * evidence and the release notes cited it as coverage it was not. */
    screen_console_puts(l0_tr_("power_cmds_test_halt_test_live_halt_not_observed_destructive"));
    return 0;
}

int pwr_cmd_reboot_test(const char *args) {
    (void)args;
    core_power_flush_blk();
    screen_console_puts(l0_tr_("power_cmds_test_reboot_test_block_device_flush_reboot_pre_st"));
    screen_console_puts(l0_tr_("power_cmds_test_reboot_test_reset_path_controller_x_xfe_acpi"));
    screen_console_puts(l0_tr_("power_cmds_test_reboot_test_this_test_must_return_so_it_does"));
    /* WP-10-tui-qa: the flush above DID run (that part is a real
     * PASS); the reset itself is destructive and stays unobserved -
     * report SKIP for it instead of an evidence-free PASS. */
    screen_console_puts(l0_tr_("power_cmds_test_reboot_test_pre_step_flush_executed_pass"));
    screen_console_puts(l0_tr_("power_cmds_test_reboot_test_live_reset_not_observed_destruct"));
    return 0;
}
