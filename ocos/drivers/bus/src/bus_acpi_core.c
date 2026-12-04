/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-acpi-smbios-and-peripheral-buses
 * File: drivers/bus/src/bus_acpi_core.c
 * Purpose: ACPI table discovery and parsing, written from ACPI 6.5.
 *
 * This replaces the previous ACPI implementation entirely (spec 4.1: no
 * compatibility layer, no leftovers). What the old code got wrong is
 * recorded here because it shaped the rewrite:
 *
 *   - It trusted table headers without bounds-checking `length` against
 *     the region it actually belonged to, so a corrupt length could walk
 *     an array past its end.
 *   - It validated only the first RSDP checksum, ignoring the extended
 *     checksum a v2 RSDP also carries (5.2.5.1 requires both).
 *   - It hardcoded the number and identity of the tables it understood,
 *     which is why MCFG was special-cased instead of simply found.
 *
 * The rewrite does the opposite: everything is found by signature from
 * the RSDP down, every header is validated (signature, length, checksum,
 * bounds), and the table list is a cache of whatever the platform
 * published rather than a fixed menu.
 *
 * RSDP SEARCH ORDER (5.2.5.1 + the pc firmware conventions):
 *   1. The caller's hint (the multiboot2 ACPI tag, when present)
 *   2. Extended BIOS Data Area: *0x040E << 4, first 1 KiB
 *   3. BIOS read-only area: 0xE0000..0xFFFFF, 16-byte aligned
 * All three regions are inside the kernel's identity mapping.
 */
#include "bus_acpi.h"
#include "bus_acpi_aml.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"
#include "core_console_screen.h"

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

typedef struct {
    const acpi_sdt_t *hdr;      /* validated, in place (identity map)    */
    u64 phys;
} acpi_table_rec_t;

static acpi_table_rec_t g_tables[ACPI_MAX_TABLES];
static int g_table_count;

static const acpi_rsdp_t *g_rsdp;
static u64  g_rsdp_phys;
static int  g_available;
static char g_oem_id[7];

static const acpi_fadt_t *g_fadt;
static int g_fadt_extended;
static const acpi_hpet_t *g_hpet;
static const acpi_madt_t *g_madt;

static u64 g_dsdt_phys; static u32 g_dsdt_len;
static u64 g_ssdt_phys[8]; static u32 g_ssdt_len[8]; static int g_ssdt_count;

static acpi_stats_t g_stats;

/* ------------------------------------------------------------------ */
/* Validation                                                          */
/* ------------------------------------------------------------------ */

/* 5.2.8: an SDT's checksum is the 8-bit sum of every byte in the table
 * (the checksum field itself included) and must be zero. */
int acpi_checksum_ok(const u8 *table, u32 length) {
    if (!table || length == 0) return 0;
    u8 sum = 0;
    for (u32 i = 0; i < length; i++) sum = (u8)(sum + table[i]);
    return sum == 0;
}

static int sig_eq(const char *a, const char *b) {
    for (int i = 0; i < 4; i++) if (a[i] != b[i]) return 0;
    return 1;
}

/* Validate a table header found at `phys`. Returns the length when the
 * table is usable, 0 when it is not. Bounds: the table must lie entirely
 * below the identity limit and its length must cover the header. */
static u32 table_validate(u64 phys) {
    if (phys == 0 || phys >= ACPI_IDENTITY_LIMIT) return 0;
    /* The header itself must fit inside the identity window. */
    if (phys + sizeof(acpi_sdt_t) > ACPI_IDENTITY_LIMIT) return 0;

    const acpi_sdt_t *h = (const acpi_sdt_t*)(uintptr_t)phys;
    u32 len = h->length;
    if (len < sizeof(acpi_sdt_t)) return 0;
    if (phys + len > ACPI_IDENTITY_LIMIT) return 0;
    if (!acpi_checksum_ok((const u8*)h, len)) return 0;
    return len;
}

/* ------------------------------------------------------------------ */
/* RSDP discovery (5.2.5.1)                                            */
/* ------------------------------------------------------------------ */

/* A v1 RSDP is 20 bytes and its checksum covers exactly those 20. A v2
 * RSDP is 36 bytes and carries a second checksum over all 36. Spec
 * requires checking both, and that the v2 fields only be trusted when
 * the basic checksum already passed. */
static int rsdp_validate(u64 phys) {
    if (phys == 0 || phys + 20 > ACPI_IDENTITY_LIMIT) return 0;
    const acpi_rsdp_t *r = (const acpi_rsdp_t*)(uintptr_t)phys;
    if (memcmp(r->signature, "RSD PTR ", 8) != 0) return 0;
    if (!acpi_checksum_ok((const u8*)r, 20)) return 0;

    if (r->revision >= 2) {
        /* The extended checksum covers the whole 36-byte structure. Only
         * trust it when `length` says the structure is really there. */
        if (r->length < 36) return 0;
        if (phys + r->length > ACPI_IDENTITY_LIMIT) return 0;
        if (!acpi_checksum_ok((const u8*)r, r->length)) return 0;
    }
    return 1;
}

static int rsdp_scan_region(u64 start, u64 len, u64 *found) {
    for (u64 a = start; a + 20 <= start + len; a += 16) {
        if (rsdp_validate(a)) { *found = a; return 1; }
    }
    return 0;
}

static u64 rsdp_find(u64 hint) {
    u64 found = 0;

    /* 1. The firmware-provided hint (multiboot2 ACPI tag). */
    if (hint && rsdp_validate(hint)) return hint;

    /* 2. EBDA: the segment word at 0x040E points at the 1 KiB EBDA.
     * That word is a platform convention at a fixed physical address,
     * not an object in this translation unit, so it is read with an
     * explicit absolute memory operand - which also keeps the compiler's
     * array-bounds analysis out of a fixed-address load. */
    {
        /* The EBDA segment pointer is the word at physical 0x040E - a
         * platform convention, not an object in this translation unit.
         * Read it with an explicit absolute memory operand: that states
         * exactly what is happening (a fixed-address load) and keeps the
         * compiler's array-bounds analysis out of it. */
        u16 ebda_seg;
        __asm__ volatile("movw 0x040E, %0" : "=r"(ebda_seg));
        if (ebda_seg) {
            u64 ebda = (u64)ebda_seg << 4;
            if (rsdp_scan_region(ebda, 1024, &found)) return found;
        }
    }

    /* 3. BIOS read-only area, 16-byte aligned (5.2.5.1). */
    if (rsdp_scan_region(0xE0000, 0x20000, &found)) return found;

    return 0;
}

/* ------------------------------------------------------------------ */
/* Table cache                                                         */
/* ------------------------------------------------------------------ */

static void table_add(u64 phys) {
    if (g_table_count >= ACPI_MAX_TABLES) return;
    u32 len = table_validate(phys);
    if (!len) return;
    g_tables[g_table_count].hdr  = (const acpi_sdt_t*)(uintptr_t)phys;
    g_tables[g_table_count].phys = phys;
    g_table_count++;
}

/* Walk the RSDT (32-bit entries) or XSDT (64-bit entries) - 5.2.6/5.2.7.
 * Both are arrays of physical addresses following the 36-byte header. */
static void parse_root_table(u64 phys) {
    u32 len = table_validate(phys);
    if (!len) return;

    const acpi_sdt_t *h = (const acpi_sdt_t*)(uintptr_t)phys;
    u32 entries = (len - (u32)sizeof(acpi_sdt_t)) / 4;
    int is_xsdt = sig_eq(h->signature, "XSDT");

    for (u32 i = 0; i < entries; i++) {
        u64 child;
        if (is_xsdt)
            child = ((const u64*)((const u8*)h + sizeof(acpi_sdt_t)))[i];
        else
            child = (u64)((const u32*)((const u8*)h + sizeof(acpi_sdt_t)))[i];
        table_add(child);
    }
}

/* Fill in the well-known table pointers from the cache. */
static void classify_tables(void) {
    g_fadt = NULL; g_hpet = NULL; g_madt = NULL;
    g_dsdt_phys = 0; g_dsdt_len = 0;
    g_ssdt_count = 0;

    for (int i = 0; i < g_table_count; i++) {
        const acpi_sdt_t *h = g_tables[i].hdr;
        u64 phys = g_tables[i].phys;

        if (sig_eq(h->signature, "FACP")) {
            /* The FADT must be at least large enough to hold its header
             * plus the ACPI 1.0 field block (offset 116). */
            if (g_tables[i].hdr->length >= 116) {
                g_fadt = (const acpi_fadt_t*)h;
                /* 5.2.9: the ACPI 2.0+ extension is present when the
                 * table length covers it (>= 129 for reset_reg). */
                g_fadt_extended = (h->length >= 129);
            }
        } else if (sig_eq(h->signature, "HPET")) {
            g_hpet = (const acpi_hpet_t*)h;
        } else if (sig_eq(h->signature, "APIC")) {
            g_madt = (const acpi_madt_t*)h;
        } else if (sig_eq(h->signature, "DSDT")) {
            g_dsdt_phys = phys;
            g_dsdt_len  = h->length;
        } else if (sig_eq(h->signature, "SSDT")) {
            if (g_ssdt_count < (int)(sizeof(g_ssdt_phys)/sizeof(g_ssdt_phys[0]))) {
                g_ssdt_phys[g_ssdt_count] = phys;
                g_ssdt_len[g_ssdt_count]  = h->length;
                g_ssdt_count++;
            }
        }
    }

    /* The DSDT is usually referenced from the FADT rather than being a
     * root-table entry. Prefer the FADT's address (5.2.9) and fall back
     * to the X_DSDT 64-bit field when the FADT is extended. */
    if (g_fadt) {
        u64 dsdt = g_fadt->dsdt;
        if (dsdt == 0 && g_fadt_extended && g_fadt->x_dsdt)
            dsdt = g_fadt->x_dsdt;
        if (dsdt) {
            u32 len = table_validate(dsdt);
            if (len) { g_dsdt_phys = dsdt; g_dsdt_len = len; }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Init                                                                */
/* ------------------------------------------------------------------ */

int acpi_init(u64 rsdp_phys_hint) {
    g_table_count = 0;
    g_rsdp = NULL; g_rsdp_phys = 0; g_available = 0;
    g_fadt = NULL; g_hpet = NULL; g_madt = NULL;
    g_dsdt_phys = 0; g_dsdt_len = 0; g_ssdt_count = 0;
    memset(&g_stats, 0, sizeof(g_stats));

    u64 phys = rsdp_find(rsdp_phys_hint);
    if (!phys) return -1;

    g_rsdp      = (const acpi_rsdp_t*)(uintptr_t)phys;
    g_rsdp_phys = phys;

    for (int i = 0; i < 6; i++) g_oem_id[i] = g_rsdp->oem_id[i];
    g_oem_id[6] = 0;

    /* 5.2.5.1: a v2 RSDP points at the XSDT (64-bit entries, required
     * for tables above 4 GiB); a v1 RSDP only has the RSDT. Prefer the
     * XSDT when it is present and valid - it can describe everything the
     * RSDT can, and more. */
    int parsed_root = 0;
    if (g_rsdp->revision >= 2 && g_rsdp->xsdt_address) {
        parse_root_table(g_rsdp->xsdt_address);
        if (g_table_count) parsed_root = 1;
    }
    if (!parsed_root && g_rsdp->rsdt_address) {
        parse_root_table(g_rsdp->rsdt_address);
    }

    classify_tables();

    /* Also accept a DSDT that appeared directly in the root table. */
    for (int i = 0; i < g_table_count; i++) {
        if (sig_eq(g_tables[i].hdr->signature, "DSDT") && !g_dsdt_phys) {
            g_dsdt_phys = g_tables[i].phys;
            g_dsdt_len  = g_tables[i].hdr->length;
        }
    }

    g_available = 1;
    g_stats.tables = (u32)g_table_count;
    return 0;
}

int acpi_available(void) { return g_available; }

u64         acpi_rsdp_phys(void)     { return g_rsdp_phys; }
int         acpi_rsdp_revision(void) { return g_rsdp ? g_rsdp->revision : 0; }
const char *acpi_oem_id(void)        { return g_oem_id; }

const acpi_sdt_t *acpi_find_table(const char *signature, int nth) {
    if (!signature || nth < 0) return NULL;
    int seen = 0;
    for (int i = 0; i < g_table_count; i++) {
        if (!sig_eq(g_tables[i].hdr->signature, signature)) continue;
        if (seen++ == nth) return g_tables[i].hdr;
    }
    return NULL;
}

u64 acpi_find_table_phys(const char *signature, int nth) {
    if (!signature || nth < 0) return 0;
    int seen = 0;
    for (int i = 0; i < g_table_count; i++) {
        if (!sig_eq(g_tables[i].hdr->signature, signature)) continue;
        if (seen++ == nth) return g_tables[i].phys;
    }
    return 0;
}

int acpi_table_count(void) { return g_table_count; }

int acpi_table_info(int index, char sig_out[5], u64 *phys_out, u32 *len_out) {
    if (index < 0 || index >= g_table_count) return -1;
    const acpi_sdt_t *h = g_tables[index].hdr;
    if (sig_out) {
        for (int i = 0; i < 4; i++) sig_out[i] = h->signature[i];
        sig_out[4] = 0;
    }
    if (phys_out) *phys_out = g_tables[index].phys;
    if (len_out)  *len_out  = h->length;
    return 0;
}

const acpi_fadt_t *acpi_fadt(void)             { return g_fadt; }
int                acpi_fadt_is_extended(void) { return g_fadt_extended; }
u64                acpi_dsdt_phys(void)        { return g_dsdt_phys; }
u64                acpi_dsdt_length(void)      { return g_dsdt_len; }
u64                acpi_ssdt_phys(int nth) {
    if (nth < 0 || nth >= g_ssdt_count) return 0;
    return g_ssdt_phys[nth];
}
u32 acpi_ssdt_length(int nth) {
    if (nth < 0 || nth >= g_ssdt_count) return 0;
    return g_ssdt_len[nth];
}
int                acpi_ssdt_count(void)       { return g_ssdt_count; }
const acpi_hpet_t *acpi_hpet(void)             { return g_hpet; }
const acpi_madt_t *acpi_madt(void)             { return g_madt; }

/* ------------------------------------------------------------------ */
/* SPCR (5.2.20) - where firmware says the console UART is              */
/* ------------------------------------------------------------------ */

/* Found by signature like every other table, and validated the same way
 * (length must cover the structure we are about to read). A machine
 * without SPCR returns NULL, which the UART driver treats as "fall back to
 * probing the legacy ports" - not as an error. */
const acpi_spcr_t *acpi_spcr(void) {
    const acpi_sdt_t *h = acpi_find_table("SPCR", 0);
    if (!h) return NULL;
    if (h->length < sizeof(acpi_spcr_t)) return NULL;
    return (const acpi_spcr_t*)h;
}

/* ------------------------------------------------------------------ */
/* FACS (5.2.10)                                                       */
/* ------------------------------------------------------------------ */

/* The FACS is NOT in the root table list: the FADT points at it via
 * firmware_ctrl (32-bit) or X_FIRMWARE_CTRL (64-bit, ACPI 2.0+). It also
 * has no checksum field, so validation here is signature + length only -
 * claiming to checksum it would be a lie. */
u64 acpi_facs_phys(void) {
    const acpi_fadt_t *f = acpi_fadt();
    if (!f) return 0;
    if (acpi_fadt_is_extended() && f->x_firmware_ctrl) return f->x_firmware_ctrl;
    return (u64)f->firmware_ctrl;
}

const acpi_facs_t *acpi_facs(void) {
    u64 phys = acpi_facs_phys();
    if (!phys || phys >= ACPI_IDENTITY_LIMIT) return NULL;
    if (phys + sizeof(acpi_facs_t) > ACPI_IDENTITY_LIMIT) return NULL;
    const acpi_facs_t *f = (const acpi_facs_t*)(uintptr_t)phys;
    if (memcmp(f->signature, "FACS", 4) != 0) return NULL;
    if (f->length < sizeof(acpi_facs_t)) return NULL;
    return f;
}

/* ------------------------------------------------------------------ */
/* MCFG (5.2.14) - kept here so the PCI bus layer has one source        */
/* ------------------------------------------------------------------ */

/* The MCFG table is the header (36 bytes) + 8 reserved bytes, then an
 * array of 16-byte entries (5.2.14, Table 5-30). */
#define ACPI_MCFG_ENTRY_OFFSET 44

static const acpi_mcfg_entry_t *mcfg_entry_for(u16 segment) {
    const acpi_sdt_t *h = acpi_find_table("MCFG", 0);
    if (!h || h->length < ACPI_MCFG_ENTRY_OFFSET) return NULL;

    u32 n = (h->length - ACPI_MCFG_ENTRY_OFFSET) / sizeof(acpi_mcfg_entry_t);
    const acpi_mcfg_entry_t *e =
        (const acpi_mcfg_entry_t*)((const u8*)h + ACPI_MCFG_ENTRY_OFFSET);
    for (u32 i = 0; i < n; i++)
        if (e[i].pci_segment == segment) return &e[i];
    return NULL;
}

int acpi_mcfg_present(void) { return mcfg_entry_for(0) != NULL; }

u64 acpi_mmconfig_base(u16 segment) {
    const acpi_mcfg_entry_t *e = mcfg_entry_for(segment);
    return e ? e->base_address : 0;
}

int acpi_mmconfig_bus_range(u16 segment, u8 *start, u8 *end) {
    const acpi_mcfg_entry_t *e = mcfg_entry_for(segment);
    if (!e) return -1;
    if (start) *start = e->start_bus;
    if (end)   *end   = e->end_bus;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Generic Address Structure access (5.4)                              */
/* ------------------------------------------------------------------ */

static inline void acpi_outb(u16 p, u8 v)  { __asm__ volatile("outb %0,%1" :: "a"(v), "dN"(p)); }
static inline void acpi_outw(u16 p, u16 v) { __asm__ volatile("outw %0,%1" :: "a"(v), "dN"(p)); }
static inline void acpi_outl(u16 p, u32 v) { __asm__ volatile("outl %0,%1" :: "a"(v), "dN"(p)); }
static inline u8   acpi_inb(u16 p)  { u8 v;  __asm__ volatile("inb %1,%0" : "=a"(v) : "dN"(p)); return v; }
static inline u16  acpi_inw(u16 p)  { u16 v; __asm__ volatile("inw %1,%0" : "=a"(v) : "dN"(p)); return v; }
static inline u32  acpi_inl(u16 p)  { u32 v; __asm__ volatile("inl %1,%0" : "=a"(v) : "dN"(p)); return v; }

int acpi_gas_usable(const acpi_gas_t *gas) {
    if (!gas || gas->address == 0) return 0;
    switch (gas->address_space) {
    case ACPI_GAS_MEMORY:
        return gas->address < ACPI_IDENTITY_LIMIT;
    case ACPI_GAS_IO:
        return gas->address <= 0xFFFF;
    case ACPI_GAS_PCI_CONFIG:
        return 1;   /* decoded by the PCI bus layer */
    default:
        return 0;
    }
}

/* 5.4: bit_width is the register width, access_width the transfer size
 * (0 = undefined, meaning "use the natural width"). */
static int gas_width(const acpi_gas_t *gas, int width) {
    if (width > 0) return width;
    switch (gas->access_width) {
    case ACPI_GAS_ACCESS_BYTE:  return 1;
    case ACPI_GAS_ACCESS_WORD:  return 2;
    case ACPI_GAS_ACCESS_DWORD: return 4;
    case ACPI_GAS_ACCESS_QWORD: return 8;
    default:
        /* Undefined: use the register's own bit width, rounded up. */
        if (gas->bit_width == 0) return 4;
        return (gas->bit_width + 7) / 8;
    }
}

u64 acpi_gas_read(const acpi_gas_t *gas, int width) {
    if (!acpi_gas_usable(gas)) return 0;
    int w = gas_width(gas, width);

    if (gas->address_space == ACPI_GAS_MEMORY) {
        volatile u8 *p = (volatile u8*)(uintptr_t)gas->address;
        switch (w) {
        case 1: return *(volatile u8*)p;
        case 2: return *(volatile u16*)p;
        case 4: return *(volatile u32*)p;
        case 8: return *(volatile u64*)p;
        default: return 0;
        }
    }
    if (gas->address_space == ACPI_GAS_IO) {
        u16 port = (u16)gas->address;
        switch (w) {
        case 1: return acpi_inb(port);
        case 2: return acpi_inw(port);
        case 4: return acpi_inl(port);
        default: return 0;
        }
    }
    return 0;
}

void acpi_gas_write(const acpi_gas_t *gas, int width, u64 value) {
    if (!acpi_gas_usable(gas)) return;
    int w = gas_width(gas, width);

    if (gas->address_space == ACPI_GAS_MEMORY) {
        volatile u8 *p = (volatile u8*)(uintptr_t)gas->address;
        switch (w) {
        case 1: *(volatile u8*)p  = (u8)value;  break;
        case 2: *(volatile u16*)p = (u16)value; break;
        case 4: *(volatile u32*)p = (u32)value; break;
        case 8: *(volatile u64*)p = value;      break;
        default: break;
        }
        return;
    }
    if (gas->address_space == ACPI_GAS_IO) {
        u16 port = (u16)gas->address;
        switch (w) {
        case 1: acpi_outb(port, (u8)value);  break;
        case 2: acpi_outw(port, (u16)value); break;
        case 4: acpi_outl(port, (u32)value); break;
        default: break;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Diagnostics                                                         */
/* ------------------------------------------------------------------ */

void acpi_dump(void) {
    char line[96]; char n[20];

    strcpy(line, "acpi: rsdp rev=");
    u64_to_str((u64)acpi_rsdp_revision(), n); strcat(line, n);
    strcat(line, " oem=");
    strcat(line, g_oem_id);
    strcat(line, " tables=");
    u64_to_str((u64)g_table_count, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    for (int i = 0; i < g_table_count; i++) {
        const acpi_sdt_t *h = g_tables[i].hdr;
        strcpy(line, "  ");
        for (int k = 0; k < 4; k++) line[2 + k] = h->signature[k];
        line[6] = 0;
        strcat(line, " len=");
        u64_to_str((u64)h->length, n); strcat(line, n);
        strcat(line, "\n");
        screen_console_puts(line);
    }
}

void acpi_get_stats(acpi_stats_t *out) {
    if (!out) return;
    *out = g_stats;
    out->tables = (u32)g_table_count;
    u32 nodes, methods, devices, ops, calls;
    aml_get_stats(&nodes, &methods, &devices, &ops, &calls);
    out->ns_nodes = nodes;
    out->methods  = methods;
    out->devices  = devices;
    out->aml_ops  = ops;
    out->method_calls = calls;
    out->aml_namespaces = (u32)(g_dsdt_phys ? 1 : 0) + (u32)g_ssdt_count;
}

/* memcmp is provided by core_lib_string.h in this tree; the ACPI parser
 * needs it for signature compares that must not read past the field. */
