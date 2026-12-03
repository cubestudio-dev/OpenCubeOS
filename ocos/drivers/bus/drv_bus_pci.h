/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-06
 * File: drivers/pci/driver_pci.h
 * Purpose: PCI bus driver - scan bus, read/write config space.
 */
#ifndef OC_PCI_H
#define OC_PCI_H

#include "types.h"

/* WP-09a: the 0xCF8/0xCFC port pair is NO LONGER published here.
 *
 * These two constants used to be the driver-visible definition of PCI
 * configuration space, which is how drivers ended up with their own copy
 * of the config protocol. Configuration access belongs to the bus layer
 * (bus_pci_read_config / bus_pci_write_config in drivers/bus/interface/
 * bus_pci.h), and that header deliberately exposes a MECHANISM-NEUTRAL
 * API so a driver cannot even tell whether ECAM or port I/O answered.
 *
 * Anything that still needs the raw width semantics of a config cycle
 * (the i6300ESB watchdog lock register) uses
 * bus_pci_write_config_width(), which the bus layer implements against
 * whichever mechanism the platform provides. */

/* WP-10a: minimal PCI device handle passed to driver init entry points
 * (driver_block_ahci_init / driver_block_nvme_init / driver_block_ata_dma_init).  It identifies one function of
 * one device on one bus; drivers read config space / BARs from it. */
typedef struct driver_pci_dev {
    u8 bus;
    u8 dev;
    u8 func;
} driver_pci_dev_t;

/* Read a 32-bit value from PCI config space. */
u32 driver_pci_read_config(u8 bus, u8 dev, u8 func, u8 offset);

/* Write a 32-bit value to PCI config space. */
void driver_pci_write_config(u8 bus, u8 dev, u8 func, u8 offset, u32 value);

/* Find a device by vendor+device ID. Returns 0 on success. */
int driver_pci_find_device(u16 vendor, u16 device, u8 *bus_out, u8 *dev_out, u8 *func_out);

/* Find a device by class code. Returns 0 on success. */
int driver_pci_find_class(u32 class_code, u8 *bus_out, u8 *dev_out, u8 *func_out);

/* WP-10a: find a device by EXACT 24-bit class code (base class bits 23:16,
 * subclass bits 15:8, programming interface bits 7:0).  Unlike
 * driver_pci_find_class() (which only compares the base class), this matches the
 * full triple — required to distinguish AHCI (0x010601) from other mass
 * storage controllers (e.g. IDE 0x010100). Returns 0 on success.
 * `nth` selects the n-th match (0 = first) so multi-controller systems
 * can enumerate every AHCI / IDE controller. */
int driver_pci_find_class_exact(u32 class_code, int nth,
                         u8 *bus_out, u8 *dev_out, u8 *func_out);

/* WP-10a: like driver_pci_find_class_exact, but only the bits set in `mask`
 * (of the 24-bit class triple) are compared.  Use e.g. mask 0xFFFF00 to
 * match any IDE controller regardless of its programming interface
 * (QEMU's PIIX3 reports prog-if 0x80, real chips 0x00/0x8A/...). */
int driver_pci_find_class_mask(u32 class_code, u32 mask, int nth,
                        u8 *bus_out, u8 *dev_out, u8 *func_out);

/* Read a BAR (base address register) and return the base address. */
u32 driver_pci_read_bar(u8 bus, u8 dev, u8 func, int bar_index);

/* BAR space kind, from the RAW register value (PCI Local Bus Spec 3.0,
 * 6.2.5.1 "Base Address Registers": bit 0 selects I/O vs memory).
 *
 * driver_pci_read_bar() returns an ADDRESS - it has already masked the
 * type bits off, so a caller cannot tell from that value whether it must
 * use port I/O or memory-mapped access. Drivers that guessed "memory"
 * unconditionally wrote MMIO into what the device had decoded as an I/O
 * window; QEMU maps most of these windows as memory regardless, so the
 * bug only shows on stricter firmware/hypervisors.
 *
 * These two entry points expose the raw register so the decision can be
 * made from the hardware's own encoding instead of an assumption. */
#define DRV_PCI_BAR_IO       0   /* I/O space (port I/O, in/out) */
#define DRV_PCI_BAR_MEM32    1   /* 32-bit memory mapped */
#define DRV_PCI_BAR_MEM64    2   /* 64-bit memory mapped (uses two BARs) */
/* Returns one of the DRV_PCI_BAR_* values, or -1 when the index is invalid. */
int driver_pci_bar_kind(u8 bus, u8 dev, u8 func, int bar_index);

/* Raw (unmasked) BAR register contents, useful for size probing and for
 * 64-bit high halves. Returns 0 for an invalid index. */
u32 driver_pci_bar_raw(u8 bus, u8 dev, u8 func, int bar_index);

/* Initialize PCI subsystem (just prints a banner). */
void driver_pci_init(void);

/* List all PCI devices (for `lspci` command). */
void driver_pci_list_devices(void);

/* Enable bus mastering and I/O/MEM access for a PCI device. */
void driver_pci_enable_device(u8 bus, u8 dev, u8 func);

#endif /* OC_PCI_H */

/* WP-10-chinese_support-fix2: re-enable IO+MEM+BUS_MASTER on every PCI
 * device after an ACPI S3 resume (the platform reset cleared the
 * command registers; without this the NIC/disk/USB stay dead while the
 * shell looks alive). */
void driver_pci_restore_commands(void);
