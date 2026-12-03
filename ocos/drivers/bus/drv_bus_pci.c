/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-09a-pci-pcie-bus
 * File: drivers/bus/drv_bus_pci.c
 * Purpose: the legacy-name adapter for the unified PCI bus.
 *
 * WHAT THIS FILE USED TO BE: a complete, independent PCI implementation -
 * its own 0xCF8/0xCFC port pair, its own bus walk, its own BAR decode and
 * its own device cache. Together with drv_bus_pcie.c (a second complete
 * implementation built on ECAM) it formed the exact shape this work
 * package exists to remove: two sets of PCI logic that drifted apart until
 * they disagreed about the same hardware (the MSI self-test reported
 * "0 MSI-capable devices of 6" from one cache while the other cache had
 * just enumerated the same devices WITH their MSI/MSI-X capabilities).
 *
 * WHAT IT IS NOW: nothing but name translation. Every entry point below
 * forwards to bus_pci_* in bus_pci_core.c, which is the single
 * implementation of configuration access, enumeration, BAR decode and
 * interrupt routing. There is no port I/O here, no bus walk, no cache.
 *
 * Keeping the old spellings as forwarders is deliberate: they are
 * published in drv_bus_pci.h and referenced by drivers that will be
 * migrated in follow-up commits. What matters architecturally - and what
 * this file now guarantees - is that there is exactly ONE implementation
 * underneath every spelling, so the two can never disagree again.
 */
#include "drv_bus_pci.h"
#include "bus_pci.h"
#include "core_lib_string.h"

/* ------------------------------------------------------------------ */
/* Configuration space                                                 */
/* ------------------------------------------------------------------ */

u32 driver_pci_read_config(u8 bus, u8 dev, u8 func, u8 offset) {
    u32 v = 0xFFFFFFFFu;
    (void)bus_pci_read_config(bus, dev, func, (u16)(offset & 0xFCu), &v);
    return v;
}

void driver_pci_write_config(u8 bus, u8 dev, u8 func, u8 offset, u32 value) {
    (void)bus_pci_write_config(bus, dev, func, (u16)(offset & 0xFCu), value);
}

/* ------------------------------------------------------------------ */
/* Device lookup                                                       */
/* ------------------------------------------------------------------ */

static void fill_addr(const bus_pci_dev_t *d, u8 *b, u8 *dv, u8 *f) {
    if (b)  *b  = d->bus;
    if (dv) *dv = d->dev;
    if (f)  *f  = d->func;
}

int driver_pci_find_device(u16 vendor, u16 device, u8 *bus_out, u8 *dev_out, u8 *func_out) {
    if (bus_pci_count() == 0) (void)bus_pci_enumerate();
    const bus_pci_dev_t *d = bus_pci_find_id(vendor, device, 0);
    if (!d) return -1;
    fill_addr(d, bus_out, dev_out, func_out);
    return 0;
}

int driver_pci_find_class(u32 class_code, u8 *bus_out, u8 *dev_out, u8 *func_out) {
    /* The historical contract compares only the BASE class (bits 23:16),
     * so the mask is 0xFF0000 - preserving the exact semantics callers
     * already rely on. */
    if (bus_pci_count() == 0) (void)bus_pci_enumerate();
    const bus_pci_dev_t *d = bus_pci_find_class(class_code, 0xFF0000u, 0);
    if (!d) return -1;
    fill_addr(d, bus_out, dev_out, func_out);
    return 0;
}

int driver_pci_find_class_exact(u32 class_code, int nth,
                                u8 *bus_out, u8 *dev_out, u8 *func_out) {
    return driver_pci_find_class_mask(class_code, 0xFFFFFFu, nth,
                                      bus_out, dev_out, func_out);
}

int driver_pci_find_class_mask(u32 class_code, u32 mask, int nth,
                               u8 *bus_out, u8 *dev_out, u8 *func_out) {
    if (bus_pci_count() == 0) (void)bus_pci_enumerate();
    const bus_pci_dev_t *d = bus_pci_find_class(class_code, mask, nth);
    if (!d) return -1;
    fill_addr(d, bus_out, dev_out, func_out);
    return 0;
}

/* ------------------------------------------------------------------ */
/* BARs                                                                */
/* ------------------------------------------------------------------ */

u32 driver_pci_read_bar(u8 bus, u8 dev, u8 func, int bar_index) {
    bus_pci_bar_t bar;
    if (bus_pci_probe_bar(bus, dev, func, bar_index, &bar) != 0) return 0;
    if (bar.kind == BUS_PCI_BAR_NONE) return 0;
    if (bar.kind == BUS_PCI_BAR_IO) return (u32)(bar.base & 0xFFFFFFFCu);
    /* 64-bit BARs above 4 GiB cannot be expressed by this u32 contract.
     * Report "absent" rather than truncating (the historical BUG-0121
     * behaviour, preserved deliberately). */
    if (bar.kind == BUS_PCI_BAR_MEM64 && (bar.base >> 32) != 0) return 0;
    return (u32)(bar.base & 0xFFFFFFFFu);
}

u32 driver_pci_bar_raw(u8 bus, u8 dev, u8 func, int bar_index) {
    if (bar_index < 0 || bar_index > 5) return 0;
    u32 v = 0;
    (void)bus_pci_read_config(bus, dev, func,
                              (u16)(BUS_PCI_CFG_BAR0 + bar_index * 4), &v);
    return v;
}

int driver_pci_bar_kind(u8 bus, u8 dev, u8 func, int bar_index) {
    if (bar_index < 0 || bar_index > 5) return -1;
    bus_pci_bar_t bar;
    if (bus_pci_probe_bar(bus, dev, func, bar_index, &bar) != 0) return -1;
    switch (bar.kind) {
    case BUS_PCI_BAR_IO:    return DRV_PCI_BAR_IO;
    case BUS_PCI_BAR_MEM64: return DRV_PCI_BAR_MEM64;
    case BUS_PCI_BAR_MEM32: return DRV_PCI_BAR_MEM32;
    default:                return -1;
    }
}

/* ------------------------------------------------------------------ */
/* Command register                                                    */
/* ------------------------------------------------------------------ */

void driver_pci_enable_device(u8 bus, u8 dev, u8 func) {
    const bus_pci_dev_t *d = bus_pci_find(bus, dev, func);
    if (d) { (void)bus_pci_enable_device(d); return; }

    /* Not in the table (a device created after enumeration): the command
     * bits are still programmable through the one config path. */
    u16 cmd = 0;
    if (bus_pci_read_config16(bus, dev, func, BUS_PCI_CFG_COMMAND, &cmd) != 0) return;
    cmd |= (u16)(BUS_PCI_CMD_IO | BUS_PCI_CMD_MEMORY | BUS_PCI_CMD_MASTER);
    (void)bus_pci_write_config16(bus, dev, func, BUS_PCI_CFG_COMMAND, cmd);
}

void driver_pci_restore_commands(void) {
    /* S3 resume re-enables IO+MEM+BUS_MASTER on every present device
     * (see the historical note: the platform reset clears the command
     * register and the resumed system comes up half-dead). The walk is
     * the shared enumerator's, and the command write is the shared
     * accessor's - no private scan here. */
    (void)bus_pci_enumerate();
    for (int i = 0; i < bus_pci_count(); i++) {
        const bus_pci_dev_t *d = bus_pci_device(i);
        if (d) (void)bus_pci_enable_device(d);
    }
}

/* ------------------------------------------------------------------ */
/* Banner / listing                                                    */
/* ------------------------------------------------------------------ */

void driver_pci_init(void) {
    /* The bus is initialised once, by bus_pci_init() in the boot path.
     * This entry exists for callers that used to "init" the legacy layer;
     * there is nothing left for it to do. */
}

void driver_pci_list_devices(void) {
    bus_pci_dump();
}
