/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-acpi-smbios-and-peripheral-buses
 * File: drivers/bus/interface/bus_acpi_power.h
 * Purpose: ACPI power-management contract (S-states, SCI, GPE), rebuilt
 *          on top of the rewritten ACPI core.
 *
 * SPECIFICATION BASIS: ACPI 6.5
 *   4.8.1  Sleep State Definitions (S0..S5)
 *   4.8.2  System Power State Transitions
 *   5.2.9  FADT: PM1a_EVT_BLK / PM1a_CNT_BLK / PM_TMR_BLK and the
 *          _LEN fields that say how wide each block is
 *   5.6.3  SCI interrupt handling
 *   5.6.4  General Purpose Events (GPE0/GPE1 blocks, _Lxx/_Exx)
 *
 * The previous implementation hardcoded the PM1 control register width
 * and the sleep-type encoding. Both are platform facts: the widths come
 * from FADT.pm1_cnt_len, and the SLP_TYP value comes from the AML methods
 * \_S3 / \_S4 / \_S5. This rewrite reads them instead of assuming.
 */
#ifndef OC_BUS_ACPI_POWER_H
#define OC_BUS_ACPI_POWER_H

#include "types.h"
#include "bus_acpi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Initialise power management from the parsed FADT. Returns 0 on success.
 * Safe to call before the SCI is routed: it only caches the register
 * layout and reads the _Sx sleep types out of the AML namespace. */
int driver_acpi_power_init(void);

/* Bitmask of supported sleep states: bit N set = SN supported. Built from
 * the presence of \_S0..\_S5 in the namespace (4.8.1). */
u32 driver_acpi_power_sleep_mask(void);

/* The SLP_TYP value for a sleep state, or -1 when the state is not
 * described by the firmware. Read from \_Sx (4.8.1). */
int driver_acpi_power_slp_typ(int state);

/* Enter S5 (soft off), S4 (hibernate) or S3 (suspend to RAM). These do
 * not return on success. Return -1 when the platform cannot do it. */
int driver_acpi_power_enter_s5(void);
int driver_acpi_power_enter_s4(void);
int driver_acpi_power_enter_s3(void);

/* 1 when the firmware says this boot is a resume from S3 (the wake
 * status bits in PM1_STS are set). */
int driver_acpi_power_resumed(void);

/* Re-arm the SCI after an S3 resume: the platform reset left the enable
 * bits cleared. */
void driver_acpi_power_rearm_acpi(void);

/* The SCI interrupt the FADT declares (5.2.9 sci_int), or -1. */
int driver_acpi_power_sci_irq(void);

/* Copy the GPE status registers into `out` (up to `cap` bytes), GPE0
 * block first (5.6.4). Returns the number of bytes copied. */
int driver_acpi_power_gpe_status(u8 *out, int cap);

/* The SCI handler, registered on the SCI interrupt vector. */
struct arch_irq_frame;
void driver_acpi_sci_handler(void *ctx, struct arch_irq_frame *frame);

/* Counters for the diagnostics surface. */
u32 driver_acpi_power_sci_count(void);
u32 driver_acpi_power_gpe_count(void);
u32 driver_acpi_power_pwrbtn_count(void);

#ifdef __cplusplus
}
#endif

#endif /* OC_BUS_ACPI_POWER_H */
