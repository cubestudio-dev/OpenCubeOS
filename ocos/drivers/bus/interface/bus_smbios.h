/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-acpi-smbios-and-peripheral-buses
 * File: drivers/bus/interface/bus_smbios.h
 * Purpose: SMBIOS (DMI) contract - entry point discovery and the basic
 *          information types.
 *
 * SPECIFICATION BASIS: SMBIOS Reference Specification 3.7.0
 *   5.2.1   SMBIOS 2.x Entry Point structure ("_SM_" + "_DMI_")
 *   5.2.2   SMBIOS 3.x Entry Point structure ("_SM3_")
 *   6.1.2   Structure header (type, length, handle) and the string-set
 *           encoding (NUL-separated strings, double-NUL terminator)
 *   7.1     Type 0  BIOS Information
 *   7.2     Type 1  System Information
 *   7.3     Type 2  Baseboard Information
 *   7.4     Type 3  System Enclosure
 *   7.17    Type 17 Memory Device
 *
 * The entry point is searched in the region 0xF0000..0xFFFFF on a
 * 16-byte boundary, which is where the spec requires firmware to place
 * it (5.2.1: "the entry point structure is located on a 16-byte
 * boundary between 0xF0000 and 0xFFFFF").
 *
 * Both entry point formats are supported: a 3.x-capable machine may
 * publish only "_SM3_" (the 3.x structure has a 64-bit table address),
 * while older firmware publishes "_SM_". The parser prefers "_SM3_" when
 * both are valid because the 64-bit table address is the one that can
 * describe tables above 4 GiB.
 */
#ifndef OC_BUS_SMBIOS_H
#define OC_BUS_SMBIOS_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SMBIOS_MAX_STRINGS   16
#define SMBIOS_STR_LEN       64

/* Parsed identity of the machine (Type 0/1/2/3). */
typedef struct {
    /* Type 0 - BIOS Information (7.1) */
    char bios_vendor[SMBIOS_STR_LEN];
    char bios_version[SMBIOS_STR_LEN];
    char bios_release_date[SMBIOS_STR_LEN];
    u8   bios_major, bios_minor;

    /* Type 1 - System Information (7.2) */
    char sys_manufacturer[SMBIOS_STR_LEN];
    char sys_product[SMBIOS_STR_LEN];
    char sys_version[SMBIOS_STR_LEN];
    char sys_serial[SMBIOS_STR_LEN];
    u8   sys_uuid[16];

    /* Type 2 - Baseboard Information (7.3) */
    char board_manufacturer[SMBIOS_STR_LEN];
    char board_product[SMBIOS_STR_LEN];
    char board_version[SMBIOS_STR_LEN];
    char board_serial[SMBIOS_STR_LEN];

    /* Type 3 - System Enclosure (7.4) */
    char chassis_manufacturer[SMBIOS_STR_LEN];
    u8   chassis_type;

    /* Totals. */
    u32  structures;         /* structures walked                     */
    u8   major, minor;       /* SMBIOS version from the entry point   */
    int  valid;
} smbios_info_t;

/* Locate the entry point and parse the basic types. Returns 0 when
 * SMBIOS is present and parsed, -1 otherwise. Idempotent. */
int  smbios_init(void);
int  smbios_available(void);

/* The parsed identity. NULL when not available. */
const smbios_info_t *smbios_info(void);

/* Walk every structure and call `fn` for each. `fn` receives the raw
 * structure (type/length/handle header included) and its string table.
 * Returning non-zero stops the walk. Returns the number visited. */
typedef int (*smbios_walk_fn)(u8 type, u8 length, const u8 *data,
                              const u8 *strings, void *ctx);
int smbios_walk(smbios_walk_fn fn, void *ctx);

/* Count the structures of one type. */
int smbios_count_type(u8 type);

/* Print the hardware identity (BIOS / system / board / chassis). */
void smbios_dump(void);

#ifdef __cplusplus
}
#endif

#endif /* OC_BUS_SMBIOS_H */
