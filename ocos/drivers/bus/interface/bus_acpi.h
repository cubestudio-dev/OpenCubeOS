/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-acpi-smbios-and-peripheral-buses
 * File: drivers/bus/interface/bus_acpi.h
 * Purpose: the ACPI subsystem contract - table discovery/parsing, the AML
 *          interpreter, and the resource queries other drivers need.
 *
 * SPECIFICATION BASIS (this file was written from the documents, not from
 * memory; every structure below names the section it comes from):
 *
 *   ACPI Specification 6.5 (UEFI Forum):
 *     5.2.5.1  RSDP structure (v1 20 bytes, v2 36 bytes, dual checksum)
 *     5.2.6    RSDT / 5.2.7 XSDT (header + array of 32/64-bit addresses)
 *     5.2.8    Common table header (signature/length/revision/checksum)
 *     5.2.9    FADT (Fixed ACPI Description Table)
 *     5.2.12   MADT (Multiple APIC Description Table)
 *     5.2.14   MCFG / MMCONFIG
 *     5.2.11   HPET
 *     5.4      Generic Address Structure (GAS)
 *     19       AML: the byte-code encoding, opcode grammar and namespace
 *   6.x (2)    AML opcode encoding: opcode byte(s), PkgLength, operands
 *
 *   The AML opcode constants in bus_acpi_aml.h are transcribed from
 *   Intel's ACPICA (source/include/amlcode.h), which is the reference
 *   implementation of chapter 19 and the document every other AML
 *   implementation is checked against.
 *
 * ARCHITECTURAL RULES FOR THIS SUBSYSTEM:
 *   - Tables are validated (signature, length, checksum, bounds) before
 *     anything is cached; an unvalidated table is never interpreted.
 *   - Nothing here hardcodes a platform address. The RSDP is found by
 *     scanning the regions the spec defines; every other table address is
 *     read out of the RSDP/RSDT/XSDT.
 *   - Every table access goes through the identity mapping (< 4 GiB) and
 *     is bounds-checked against the table's own length before a field is
 *     read, so a corrupt length cannot walk off the table.
 */
#ifndef OC_BUS_ACPI_H
#define OC_BUS_ACPI_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Limits                                                              */
/* ------------------------------------------------------------------ */

#define ACPI_MAX_TABLES        64   /* cached SDTs (RSDT/XSDT entries)    */
#define ACPI_SIG_LEN            4

/* ACPI 6.5 5.2.x: tables live below 4 GiB in practice and the kernel
 * identity-maps the first 4 GiB, so a physical address IS a valid
 * pointer for any table we accept. */
#define ACPI_IDENTITY_LIMIT   0x100000000ull

/* ------------------------------------------------------------------ */
/* Structures (ACPI 6.5, exact layouts)                                */
/* ------------------------------------------------------------------ */

/* 5.2.5.1 RSDP. The v1 part is 20 bytes; v2 adds length/xsdt/checksum. */
typedef struct {
    char     signature[8];   /* "RSD PTR " (includes trailing space)     */
    u8       checksum;       /* sum of bytes 0..19 == 0                  */
    char     oem_id[6];
    u8       revision;       /* 0 = ACPI 1.0, 2 = ACPI 2.0+              */
    u32      rsdt_address;   /* 32-bit physical RSDT address             */
    /* --- fields below exist ONLY when revision >= 2 (length >= 36) --- */
    u32      length;         /* 36                                       */
    u64      xsdt_address;   /* 64-bit physical XSDT address             */
    u8       extended_checksum; /* sum of bytes 0..35 == 0               */
    u8       reserved[3];
} __attribute__((packed)) acpi_rsdp_t;

/* 5.2.8 Common table header - every SDT starts with this. */
typedef struct {
    char     signature[4];   /* e.g. "FACP", "APIC", "DSDT"              */
    u32      length;         /* total table length, header included      */
    u8       revision;
    u8       checksum;       /* sum of all `length` bytes == 0           */
    char     oem_id[6];
    char     oem_table_id[8];
    u32      oem_revision;
    u32      creator_id;
    u32      creator_revision;
} __attribute__((packed)) acpi_sdt_t;

/* 5.4 Generic Address Structure. */
typedef struct {
    u8       address_space;  /* 0=SystemMemory 1=SystemIO 2=PCI_Config ... */
    u8       bit_width;
    u8       bit_offset;
    u8       access_width;   /* 0=undefined 1=byte 2=word 3=dword 4=qword */
    u64      address;
} __attribute__((packed)) acpi_gas_t;

/* Address-space identifiers (5.4, Table 5-1). */
#define ACPI_GAS_MEMORY       0
#define ACPI_GAS_IO           1
#define ACPI_GAS_PCI_CONFIG   2
#define ACPI_GAS_ECAM         3
#define ACPI_GAS_SMBUS        4

/* Access width encoding (5.4, Table 5-2). */
#define ACPI_GAS_ACCESS_UNDEF 0
#define ACPI_GAS_ACCESS_BYTE  1
#define ACPI_GAS_ACCESS_WORD  2
#define ACPI_GAS_ACCESS_DWORD 3
#define ACPI_GAS_ACCESS_QWORD 4

/* 5.2.9 FADT. The offsets are load-bearing: AML and the power paths read
 * this table field by field, so the packing is spelled out rather than
 * left to the compiler. Fields beyond the ACPI 1.0 portion exist only
 * when the table length says so (fadt_is_extended()). */
typedef struct {
    acpi_sdt_t hdr;
    u32      firmware_ctrl;      /* 36: physical FACS address          */
    u32      dsdt;               /* 40: physical DSDT address          */
    u8       reserved0;          /* 44: was INT_MODEL in ACPI 1.0      */
    u8       preferred_pm_profile; /* 45                               */
    u16      sci_int;            /* 46: SCI interrupt                  */
    u32      smi_cmd;            /* 48: SMI command port               */
    u8       acpi_enable;        /* 52                                 */
    u8       acpi_disable;       /* 53                                 */
    u8       s4bios_req;         /* 54                                 */
    u8       pstate_cnt;         /* 55                                 */
    u32      pm1a_evt_blk;       /* 56                                 */
    u32      pm1b_evt_blk;       /* 60                                 */
    u32      pm1a_cnt_blk;       /* 64                                 */
    u32      pm1b_cnt_blk;       /* 68                                 */
    u32      pm2_cnt_blk;        /* 72                                 */
    u32      pm_tmr_blk;         /* 76                                 */
    u32      gpe0_blk;           /* 80                                 */
    u32      gpe1_blk;           /* 84                                 */
    u8       pm1_evt_len;        /* 88                                 */
    u8       pm1_cnt_len;        /* 89                                 */
    u8       pm2_cnt_len;        /* 90                                 */
    u8       pm_tmr_len;         /* 91                                 */
    u8       gpe0_blk_len;       /* 92                                 */
    u8       gpe1_blk_len;       /* 93                                 */
    u8       gpe1_base;          /* 94                                 */
    u8       cst_cnt;            /* 95                                 */
    u16      p_lvl2_lat;         /* 96                                 */
    u16      p_lvl3_lat;         /* 98                                 */
    u16      flush_size;         /* 100                                */
    u16      duty_offset;        /* 102                                */
    u16      duty_width;         /* 104                                */
    u8       day_alrm;           /* 106                                */
    u8       mon_alrm;           /* 107                                */
    u8       century;            /* 108                                */
    u16      iapc_boot_arch;     /* 109                                */
    u8       reserved1;          /* 111                                */
    u32      flags;              /* 112                                */
    /* --- ACPI 2.0+ extension (present when hdr.length >= 129) --- */
    acpi_gas_t reset_reg;        /* 116                                */
    u8       reset_value;        /* 128                                */
    u8       reserved2[3];       /* 129..131                           */
    u64      x_firmware_ctrl;    /* 132                                */
    u64      x_dsdt;             /* 140                                */
    acpi_gas_t x_pm1a_evt_blk;   /* 148                                */
    acpi_gas_t x_pm1b_evt_blk;
    acpi_gas_t x_pm1a_cnt_blk;
    acpi_gas_t x_pm1b_cnt_blk;
    acpi_gas_t x_pm2_cnt_blk;
    acpi_gas_t x_pm_tmr_blk;
    acpi_gas_t x_gpe0_blk;
    acpi_gas_t x_gpe1_blk;
} __attribute__((packed)) acpi_fadt_t;

/* 5.2.11 HPET. */
typedef struct {
    acpi_sdt_t hdr;
    u32      event_timer_block_id;
    acpi_gas_t base_address;
    u8       hpet_number;
    u16      min_tick;
    u8       page_protection;
} __attribute__((packed)) acpi_hpet_t;

/* 5.2.12 MADT - the header plus any number of variable-length entries. */
typedef struct {
    acpi_sdt_t hdr;
    u32      local_apic_address;  /* physical base of the APIC MMIO     */
    u32      flags;               /* bit0 = PC-AT dual 8259 present     */
} __attribute__((packed)) acpi_madt_t;

/* HPET Event Timer Block ID bit layout (ACPI 6.5 5.2.11, "Event Timer
 * Block ID"): the dword packs the hardware revision, the number of
 * comparators MINUS ONE, the counter width, the legacy-replacement
 * capability and the PCI vendor id. These accessors exist so callers do
 * not re-derive the shifts (and get them wrong). */
#define ACPI_HPET_HW_REV(id)        ((int)((id) & 0xFFu))
#define ACPI_HPET_COMPARATORS(id)   ((int)(((id) >> 8) & 0xFFu) + 1)
#define ACPI_HPET_COUNTER_64(id)    ((int)(((id) >> 16) & 1u))
#define ACPI_HPET_LEGACY(id)        ((int)(((id) >> 17) & 1u))

/* MADT entry types (5.2.12, Table 5-19). */
#define ACPI_MADT_TYPE_LAPIC        0
#define ACPI_MADT_TYPE_IOAPIC       1
#define ACPI_MADT_TYPE_INT_OVERRIDE 2
#define ACPI_MADT_TYPE_NMI_SOURCE   3
#define ACPI_MADT_TYPE_LAPIC_NMI    4
#define ACPI_MADT_TYPE_LAPIC_ADDR   5
#define ACPI_MADT_TYPE_IOSAPIC      6
#define ACPI_MADT_TYPE_LSAPIC       7
#define ACPI_MADT_TYPE_PLATFORM_INT 8
#define ACPI_MADT_TYPE_LX2APIC      9
#define ACPI_MADT_TYPE_LX2APIC_NMI  10

/* One MADT entry header (5.2.12). */
typedef struct {
    u8       type;
    u8       length;
} __attribute__((packed)) acpi_madt_entry_t;

/* IOAPIC entry (type 1). */
typedef struct {
    acpi_madt_entry_t hdr;       /* type=1, length=12                   */
    u8       io_apic_id;
    u8       reserved;
    u32      io_apic_address;
    u32      global_int_base;
} __attribute__((packed)) acpi_madt_ioapic_t;

/* 5.2.14 MCFG entry (after the 8-byte reserved field in the header). */
typedef struct {
    u64      base_address;       /* physical ECAM base                  */
    u16      pci_segment;
    u8       start_bus;
    u8       end_bus;
    u32      reserved;
} __attribute__((packed)) acpi_mcfg_entry_t;

/* ------------------------------------------------------------------ */
/* Table access (all validated before use)                             */
/* ------------------------------------------------------------------ */

/* Find and parse the root tables. Returns 0 on success. Idempotent.
 * This is the ONLY entry that scans for the RSDP; calling it early (the
 * boot path does, before the watchdog handoff) makes every later query
 * cheap. A second call re-scans and replaces the cache. */
int  acpi_init(u64 rsdp_phys_hint);

/* 1 when acpi_init() succeeded; every other accessor is safe to call
 * regardless (they return 0/NULL when the subsystem is not up). */
int  acpi_available(void);

u64         acpi_rsdp_phys(void);
int         acpi_rsdp_revision(void);
const char *acpi_oem_id(void);

/* Look a table up by 4-character signature (e.g. "FACP", "APIC").
 * `nth` selects among duplicates (0 = first). Returns the cached record
 * or NULL. The returned pointer is a validated in-place table. */
const acpi_sdt_t *acpi_find_table(const char *signature, int nth);
u64               acpi_find_table_phys(const char *signature, int nth);
int               acpi_table_count(void);
int               acpi_table_info(int index, char sig_out[5], u64 *phys_out,
                                  u32 *len_out);

const acpi_fadt_t *acpi_fadt(void);
int                acpi_fadt_is_extended(void);

/* DSDT / SSDT addresses (the AML interpreter loads these). */
u64  acpi_dsdt_phys(void);
u64  acpi_dsdt_length(void);
u64  acpi_ssdt_phys(int nth);
u32  acpi_ssdt_length(int nth);
int  acpi_ssdt_count(void);

const acpi_hpet_t *acpi_hpet(void);
const acpi_madt_t *acpi_madt(void);

/* SPCR - Serial Port Console Redirection (ACPI 6.5 5.2.20).
 *
 * This is the firmware's own statement of where the console UART lives.
 * It is the correct source for a UART base address: a machine may put its
 * console anywhere, so an OS that assumes the legacy 0x3F8 is guessing.
 * The table's base is a GAS; for a UART it is normally system I/O space
 * with a 1-byte register width.
 *
 * Layout (5.2.20, Table 5-45): header(36), interface_type(1),
 * reserved(3), base_address GAS(12), interrupt_type(1), irq(1),
 * global_system_interrupt(4), baud_rate(1), parity(1), stop_bits(1),
 * flow_control(1), terminal_type(1), language(1), pci_device_id(2),
 * pci_vendor_id(2), pci_bus(1), pci_device(1), pci_function(1),
 * pci_flags(1), pci_segment(1), uart_clk(4), precise_baud_rate(4). */
typedef struct {
    acpi_sdt_t hdr;                  /* 36                                */
    u8  interface_type;              /* 36  0=16550 1=16450 2=...         */
    u8  reserved[3];                 /* 37                                */
    acpi_gas_t base;                 /* 40  base address GAS              */
    u8  interrupt_type;              /* 52                                */
    u8  irq;                         /* 53                                */
    u32 global_system_interrupt;     /* 54                                */
    u8  baud_rate;                   /* 58                                */
    u8  parity;                      /* 59                                */
    u8  stop_bits;                   /* 60                                */
    u8  flow_control;                /* 61                                */
    u8  terminal_type;               /* 62                                */
    u8  language;                    /* 63                                */
    u16 pci_device_id;               /* 64                                */
    u16 pci_vendor_id;               /* 66                                */
    u8  pci_bus;                     /* 68                                */
    u8  pci_device;                  /* 69                                */
    u8  pci_function;                /* 70                                */
    u8  pci_flags;                   /* 71                                */
    u8  pci_segment;                 /* 72                                */
    u32 uart_clk;                    /* 73  reference clock, Hz           */
    u32 precise_baud_rate;           /* 77                                */
} __attribute__((packed)) acpi_spcr_t;

/* The SPCR table, or NULL when firmware did not publish one. */
const acpi_spcr_t *acpi_spcr(void);

/* FACS (5.2.10): reached through FADT.firmware_ctrl / X_FIRMWARE_CTRL,
 * not through the root table list. Returns 0 when absent. */
u64 acpi_facs_phys(void);
/* FACS layout (5.2.10) - the fields the S3 path reads. */
typedef struct {
    char signature[4];       /* "FACS"                                  */
    u32  length;
    u32  hardware_signature;
    u32  firmware_waking_vector;   /* 32-bit real-mode wake address    */
    u32  global_lock;
    u32  flags;
    u64  x_firmware_waking_vector; /* 64-bit wake address (rev 1+)     */
    u8   version;
    u8   reserved[31];
} __attribute__((packed)) acpi_facs_t;
const acpi_facs_t *acpi_facs(void);

/* MCFG (kept for the PCI bus layer, which owns ECAM selection). */
int  acpi_mcfg_present(void);
u64  acpi_mmconfig_base(u16 segment);
int  acpi_mmconfig_bus_range(u16 segment, u8 *start, u8 *end);

/* Generic Address Structure access (5.4). `width` is the access width in
 * bytes (1/2/4/8). Returns the value read (0 when unusable). */
u64  acpi_gas_read(const acpi_gas_t *gas, int width);
void acpi_gas_write(const acpi_gas_t *gas, int width, u64 value);
int  acpi_gas_usable(const acpi_gas_t *gas);

/* Sum-of-bytes checksum (every SDT and the RSDP use one, 5.2.8). */
int  acpi_checksum_ok(const u8 *table, u32 length);

/* ------------------------------------------------------------------ */
/* Diagnostics                                                         */
/* ------------------------------------------------------------------ */

/* Print the parsed table inventory and the AML namespace summary. */
void acpi_dump(void);

typedef struct {
    u32 tables;          /* cached SDTs                              */
    u32 aml_namespaces;  /* DSDT + SSDTs loaded into the namespace    */
    u32 ns_nodes;        /* named objects in the namespace             */
    u32 methods;         /* Method objects                             */
    u32 devices;         /* Device objects                             */
    u32 aml_ops;         /* AML opcodes executed so far                */
    u32 method_calls;
} acpi_stats_t;
void acpi_get_stats(acpi_stats_t *out);

#ifdef __cplusplus
}
#endif

#endif /* OC_BUS_ACPI_H */
