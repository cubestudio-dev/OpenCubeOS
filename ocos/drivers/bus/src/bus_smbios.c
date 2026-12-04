/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-acpi-smbios-and-peripheral-buses
 * File: drivers/bus/src/bus_smbios.c
 * Purpose: SMBIOS (DMI) parsing, written from the SMBIOS 3.7.0 spec.
 *
 * ENTRY POINT (5.2.1 / 5.2.2). Two formats exist:
 *
 *   "_SM_"  (2.x)  0x1F bytes, 16-bit table length at 0x16, 32-bit table
 *                  address at 0x18, structure count at 0x1C, and an
 *                  INTERMEDIATE anchor "_DMI_" at 0x10 with its own
 *                  checksum over bytes 0x10..0x1E.
 *   "_SM3_" (3.x)  0x18 bytes, 32-bit table length at 0x0C, 64-bit table
 *                  address at 0x10, only the basic checksum.
 *
 * Both carry a basic checksum over their declared length; the 2.x form
 * carries a second one over the DMI anchor, and both are checked.
 *
 * STRUCTURE WALK (6.1.2). Each structure is:
 *      offset 0  u8  type
 *      offset 1  u8  length          (of the formatted area)
 *      offset 2  u16 handle
 *      ...       `length` - 4 bytes of formatted data
 *      then a STRING SET: NUL-separated strings, terminated by an extra
 *      NUL. A structure with no strings has two consecutive NULs.
 * The next structure starts right after that double NUL.
 *
 * The string reference fields are 1-based indexes into the string set
 * (0 = "not specified"); the reference implementation's lookup walks the
 * set counting NULs, which is what string_at() below does.
 */
#include "bus_smbios.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"
#include "core_console_screen.h"

/* 5.2.1: the entry point lives in this window, on a 16-byte boundary. */
#define SMBIOS_SCAN_START  0xF0000u
#define SMBIOS_SCAN_END    0x100000u
#define SMBIOS_SCAN_STEP   16u
#define SMBIOS_IDENTITY_LIMIT 0x100000000ull

/* Type numbers (ch.7). */
#define SMB_TYPE_BIOS       0
#define SMB_TYPE_SYSTEM     1
#define SMB_TYPE_BASEBOARD  2
#define SMB_TYPE_CHASSIS    3

static smbios_info_t g_info;
static const u8 *g_table;      /* start of the structure table          */
static u32 g_table_len;
static int g_available;

/* ------------------------------------------------------------------ */
/* Validation                                                          */
/* ------------------------------------------------------------------ */

static u8 checksum8(const u8 *p, u32 n) {
    u8 s = 0;
    for (u32 i = 0; i < n; i++) s = (u8)(s + p[i]);
    return s;
}

/* Small copy that always NUL-terminates and never over-reads. */
static void copy_field(char *dst, usize cap, const char *src) {
    if (!dst || cap == 0) return;
    usize i = 0;
    if (src) {
        for (; src[i] && i < cap - 1; i++) dst[i] = src[i];
    }
    dst[i] = 0;
}

/* ------------------------------------------------------------------ */
/* Entry point discovery                                               */
/* ------------------------------------------------------------------ */

/* Parse a "_SM3_" entry point at `p`. Returns the table length on
 * success (and sets g_table/g_table_len), 0 otherwise. */
static u32 try_smbios3(const u8 *p, u32 avail) {
    if (avail < 0x18) return 0;
    if (memcmp(p, "_SM3_", 5) != 0) return 0;

    u8 len = p[0x06];
    if (len < 0x18 || len > avail) return 0;
    if (checksum8(p, len) != 0) return 0;

    u64 table = 0;
    for (int i = 0; i < 8; i++) table |= ((u64)p[0x10 + i]) << (i * 8);
    u32 tlen = 0;
    for (int i = 0; i < 4; i++) tlen |= ((u32)p[0x0C + i]) << (i * 8);

    /* `table` is a 32-bit field, so it is below 4 GiB by construction;
     * only the zero check is meaningful here. */
    if (!tlen || table == 0) return 0;

    g_table = (const u8*)(uintptr_t)table;
    g_table_len = tlen;
    g_info.major = p[0x07];
    g_info.minor = p[0x08];
    return tlen;
}

/* Parse a "_SM_" 2.x entry point. */
static u32 try_smbios2(const u8 *p, u32 avail) {
    if (avail < 0x1F) return 0;
    if (memcmp(p, "_SM_", 4) != 0) return 0;

    u8 len = p[0x05];
    /* The spec says 0x1F, but 2.1 firmware shipped 0x1E; both are
     * accepted (this is the same quirk every OS implements). */
    if (len < 0x1E || len > avail) return 0;
    if (checksum8(p, len) != 0) return 0;

    /* The intermediate anchor must be present and self-consistent. */
    if (memcmp(p + 0x10, "_DMI_", 5) != 0) return 0;
    if (checksum8(p + 0x10, 0x0F) != 0) return 0;

    u8 maj = p[0x06], min = p[0x07];
    u32 tlen = (u32)p[0x16] | ((u32)p[0x17] << 8);
    u32 table = (u32)p[0x18] | ((u32)p[0x19] << 8)
              | ((u32)p[0x1A] << 16) | ((u32)p[0x1B] << 24);

    /* `table` is a 32-bit field, so it is below 4 GiB by construction;
     * only the zero check is meaningful here. */
    if (!tlen || table == 0) return 0;

    g_table = (const u8*)(uintptr_t)table;
    g_table_len = tlen;
    g_info.major = maj;
    g_info.minor = min;
    return tlen;
}

static int find_entry(void) {
    g_table = NULL;
    g_table_len = 0;

    const u8 *base = (const u8*)(uintptr_t)SMBIOS_SCAN_START;

    /* Prefer 3.x: its 64-bit table address can describe more. */
    for (u32 off = 0; off < SMBIOS_SCAN_END - SMBIOS_SCAN_START; off += SMBIOS_SCAN_STEP) {
        const u8 *p = base + off;
        if (memcmp(p, "_SM3_", 5) == 0) {
            if (try_smbios3(p, SMBIOS_SCAN_END - SMBIOS_SCAN_START - off))
                return 1;
        }
    }

    /* Fall back to 2.x. */
    for (u32 off = 0; off < SMBIOS_SCAN_END - SMBIOS_SCAN_START; off += SMBIOS_SCAN_STEP) {
        const u8 *p = base + off;
        if (memcmp(p, "_SM_", 4) == 0) {
            if (try_smbios2(p, SMBIOS_SCAN_END - SMBIOS_SCAN_START - off))
                return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Structure walking                                                   */
/* ------------------------------------------------------------------ */

/* Return the `index`-th string of a structure's string set (1-based, as
 * the spec references them). NULL when the index is out of range. */
static const char *string_at(const u8 *strings, u32 maxlen, u32 index) {
    if (index == 0) return NULL;
    const char *p = (const char*)strings;
    const char *end = (const char*)strings + maxlen;

    u32 found = 1;
    while (p < end && *p) {
        if (found == index) return p;
        while (p < end && *p) p++;
        p++;                      /* step over the NUL */
        found++;
    }
    return NULL;
}

/* Advance past one structure (formatted area + string set). Returns the
 * next structure pointer, or NULL at the end. */
static const u8 *next_structure(const u8 *cur, const u8 *limit) {
    if (cur + 4 > limit) return NULL;
    u32 flen = cur[1];
    if (flen < 4) return NULL;
    const u8 *p = cur + flen;
    if (p > limit) return NULL;

    /* Skip the string set: NUL-terminated strings, ended by an extra NUL. */
    while (p < limit) {
        if (*p == 0) {
            p++;
            if (p >= limit || *p == 0) { p++; break; }
        } else {
            while (p < limit && *p) p++;
        }
    }
    if (p > limit) return NULL;
    return p;
}

/* ------------------------------------------------------------------ */
/* Parsing the basic types                                             */
/* ------------------------------------------------------------------ */

static void parse_bios(const u8 *d, u8 len, const u8 *strs, u32 slen) {
    /* 7.1: vendor at 0x04, version at 0x05, release date at 0x08,
     * BIOS major/minor at 0x14/0x15 (SMBIOS 2.4+). */
    if (len > 0x05) copy_field(g_info.bios_vendor,  SMBIOS_STR_LEN, string_at(strs, slen, d[0x04]));
    if (len > 0x06) copy_field(g_info.bios_version, SMBIOS_STR_LEN, string_at(strs, slen, d[0x05]));
    if (len > 0x09) copy_field(g_info.bios_release_date, SMBIOS_STR_LEN, string_at(strs, slen, d[0x08]));
    if (len > 0x15) { g_info.bios_major = d[0x14]; g_info.bios_minor = d[0x15]; }
}

static void parse_system(const u8 *d, u8 len, const u8 *strs, u32 slen) {
    /* 7.2: manufacturer 0x04, product 0x05, version 0x06, serial 0x07,
     * UUID at 0x08 (16 bytes). */
    if (len > 0x05) copy_field(g_info.sys_manufacturer, SMBIOS_STR_LEN, string_at(strs, slen, d[0x04]));
    if (len > 0x06) copy_field(g_info.sys_product,      SMBIOS_STR_LEN, string_at(strs, slen, d[0x05]));
    if (len > 0x07) copy_field(g_info.sys_version,      SMBIOS_STR_LEN, string_at(strs, slen, d[0x06]));
    if (len > 0x08) copy_field(g_info.sys_serial,       SMBIOS_STR_LEN, string_at(strs, slen, d[0x07]));
    if (len >= 0x18) for (int i = 0; i < 16; i++) g_info.sys_uuid[i] = d[0x08 + i];
}

static void parse_baseboard(const u8 *d, u8 len, const u8 *strs, u32 slen) {
    /* 7.3: manufacturer 0x04, product 0x05, version 0x06, serial 0x07. */
    if (len > 0x05) copy_field(g_info.board_manufacturer, SMBIOS_STR_LEN, string_at(strs, slen, d[0x04]));
    if (len > 0x06) copy_field(g_info.board_product,      SMBIOS_STR_LEN, string_at(strs, slen, d[0x05]));
    if (len > 0x07) copy_field(g_info.board_version,      SMBIOS_STR_LEN, string_at(strs, slen, d[0x06]));
    if (len > 0x08) copy_field(g_info.board_serial,       SMBIOS_STR_LEN, string_at(strs, slen, d[0x07]));
}

static void parse_chassis(const u8 *d, u8 len, const u8 *strs, u32 slen) {
    /* 7.4: manufacturer 0x04, chassis type 0x05 (bit 7 = lock present). */
    if (len > 0x05) copy_field(g_info.chassis_manufacturer, SMBIOS_STR_LEN, string_at(strs, slen, d[0x04]));
    if (len > 0x06) g_info.chassis_type = (u8)(d[0x05] & 0x7F);
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */

int smbios_init(void) {
    memset(&g_info, 0, sizeof(g_info));
    g_available = 0;

    if (!find_entry()) return -1;

    const u8 *cur = g_table;
    const u8 *limit = g_table + g_table_len;
    u32 count = 0;

    while (cur && cur + 4 <= limit) {
        u8 type = cur[0];
        u8 len  = cur[1];

        /* Type 127 marks the end of the table (6.1.2). */
        if (type == 127) break;

        const u8 *strs = cur + len;
        u32 slen = (u32)(limit - strs);
        switch (type) {
        case SMB_TYPE_BIOS:      parse_bios(cur, len, strs, slen); break;
        case SMB_TYPE_SYSTEM:    parse_system(cur, len, strs, slen); break;
        case SMB_TYPE_BASEBOARD: parse_baseboard(cur, len, strs, slen); break;
        case SMB_TYPE_CHASSIS:   parse_chassis(cur, len, strs, slen); break;
        default: break;
        }

        count++;
        const u8 *nxt = next_structure(cur, limit);
        if (!nxt || nxt <= cur) break;   /* malformed: stop, do not loop */
        cur = nxt;
    }

    g_info.structures = count;
    g_info.valid = 1;
    g_available = 1;
    return 0;
}

int smbios_available(void) { return g_available; }

const smbios_info_t *smbios_info(void) {
    return g_available ? &g_info : NULL;
}

int smbios_walk(smbios_walk_fn fn, void *ctx) {
    if (!fn || !g_available || !g_table) return 0;

    const u8 *cur = g_table;
    const u8 *limit = g_table + g_table_len;
    int visited = 0;

    while (cur && cur + 4 <= limit) {
        u8 type = cur[0];
        u8 len  = cur[1];
        if (type == 127) break;

        const u8 *strs = cur + len;

        visited++;
        if (fn(type, len, cur, strs, ctx) != 0) break;

        const u8 *nxt = next_structure(cur, limit);
        if (!nxt || nxt <= cur) break;
        cur = nxt;
    }
    return visited;
}

int smbios_count_type(u8 type) {
    if (!g_available || !g_table) return 0;

    const u8 *cur = g_table;
    const u8 *limit = g_table + g_table_len;
    int n = 0;

    while (cur && cur + 4 <= limit) {
        if (cur[0] == 127) break;
        if (cur[0] == type) n++;
        const u8 *nxt = next_structure(cur, limit);
        if (!nxt || nxt <= cur) break;
        cur = nxt;
    }
    return n;
}

void smbios_dump(void) {
    char line[160]; char n[20];

    if (!g_available) {
        screen_console_puts("smbios: not present\n");
        return;
    }

    strcpy(line, "smbios: version ");
    u64_to_str((u64)g_info.major, n); strcat(line, n);
    strcat(line, ".");
    u64_to_str((u64)g_info.minor, n); strcat(line, n);
    strcat(line, " structures=");
    u64_to_str((u64)g_info.structures, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    if (g_info.bios_vendor[0] || g_info.bios_version[0]) {
        strcpy(line, "  BIOS    : ");
        strcat(line, g_info.bios_vendor[0] ? g_info.bios_vendor : "?");
        strcat(line, " ");
        strcat(line, g_info.bios_version[0] ? g_info.bios_version : "?");
        if (g_info.bios_release_date[0]) {
            strcat(line, " (");
            strcat(line, g_info.bios_release_date);
            strcat(line, ")");
        }
        strcat(line, "\n");
        screen_console_puts(line);
    }
    if (g_info.sys_manufacturer[0] || g_info.sys_product[0]) {
        strcpy(line, "  System  : ");
        strcat(line, g_info.sys_manufacturer[0] ? g_info.sys_manufacturer : "?");
        strcat(line, " ");
        strcat(line, g_info.sys_product[0] ? g_info.sys_product : "?");
        if (g_info.sys_version[0]) {
            strcat(line, " (");
            strcat(line, g_info.sys_version);
            strcat(line, ")");
        }
        strcat(line, "\n");
        screen_console_puts(line);
    }
    if (g_info.board_manufacturer[0] || g_info.board_product[0]) {
        strcpy(line, "  Board   : ");
        strcat(line, g_info.board_manufacturer[0] ? g_info.board_manufacturer : "?");
        strcat(line, " ");
        strcat(line, g_info.board_product[0] ? g_info.board_product : "?");
        strcat(line, "\n");
        screen_console_puts(line);
    }
    if (g_info.chassis_manufacturer[0]) {
        strcpy(line, "  Chassis : ");
        strcat(line, g_info.chassis_manufacturer);
        strcat(line, "\n");
        screen_console_puts(line);
    }
}
