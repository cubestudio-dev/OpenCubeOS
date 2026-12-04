/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-09a-pci-pcie-bus
 * File: drivers/bus/drv_bus_pcie.c
 * Purpose: the legacy PCIe-name adapter for the unified PCI bus.
 *
 * WHAT THIS FILE USED TO BE: a complete second PCI implementation - its
 * own ECAM pointer arithmetic, its own DFS scan and device cache, its own
 * BAR sizing, its own capability walk and its own MSI/MSI-X programming.
 * That is exactly the "bus layer has one set, drivers have another" shape
 * the work package forbids, and it had already caused real damage: this
 * module's cache and the legacy module's cache disagreed, so the MSI
 * self-test reported "0 MSI-capable devices of 6" while the devices
 * plainly carried MSI/MSI-X capabilities.
 *
 * WHAT IT IS NOW: name translation onto bus_pci_*. One ECAM
 * implementation, one enumerator, one BAR decoder, one MSI/MSI-X
 * programmer. The struct below keeps its old public shape only so
 * existing callers compile; it is filled from the unified device record.
 */
#include "drv_bus_pcie.h"
#include "bus_pci.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"

/* Snapshot of the unified table in the old struct's layout. */
/* WP-09b-peripheral-controllers-implementation.
 *
 * This used to keep a private copy of the whole PCI device table (64
 * entries, ~5.8 KiB of .bss). The bus layer already owns that table, so
 * the copy was pure duplication - and duplication is what pushed the
 * kernel image past the identity-window boundary when the PCH controllers
 * were added. A single decoded entry is kept instead: driver_pcie_get()
 * fills it from the authoritative bus table on demand, so callers see the
 * same data with no second copy and no risk of the two drifting apart. */
static driver_pcie_dev_t g_one;
static int g_snap_count;

static void snap_one(driver_pcie_dev_t *o, const bus_pci_dev_t *d) {
    memset(o, 0, sizeof(*o));
    o->bus = d->bus;
    o->dev = d->dev;
    o->fn  = d->func;
    o->valid = 1;
    o->vendor = d->vendor_id;
    o->device = d->device_id;
    o->revision  = d->revision;
    o->base_class = (u8)((d->class_code >> 16) & 0xFFu);
    o->sub_class  = (u8)((d->class_code >> 8) & 0xFFu);
    o->prog_if    = (u8)(d->class_code & 0xFFu);
    o->header_type = d->header_type;
    o->irq_pin  = d->irq_pin;
    o->irq_line = d->irq_line;
    o->cap_msi  = d->cap_msi;
    o->cap_msix = d->cap_msix;
    o->cap_pcie = d->cap_pcie;
    o->pcie_type = d->pcie_type;
    o->msix_bar = d->msix_bar;
    o->msix_offset = d->msix_offset;
    o->msix_count = d->msix_count;
    for (int i = 0; i < 6 && i < BUS_PCI_MAX_BARS; i++) {
        const bus_pci_bar_t *b = &d->bar[i];
        o->bar_raw[i] = (u32)(b->base & 0xFFFFFFFFu);
        o->bar_size[i] = (u32)b->size;
        o->bar_flags[i] = 0;
        if (b->kind == BUS_PCI_BAR_IO)    o->bar_flags[i] |= 1;
        if (b->kind == BUS_PCI_BAR_MEM64) o->bar_flags[i] |= 2;
        if (b->prefetchable)              o->bar_flags[i] |= 4;
    }
}

int driver_pcie_scan(void) {
    (void)bus_pci_enumerate();
    g_snap_count = bus_pci_count();
    if (g_snap_count > PCIE_MAX_DEVICES) g_snap_count = PCIE_MAX_DEVICES;
    return g_snap_count;
}

const driver_pcie_dev_t* driver_pcie_get(int index) {
    if (index < 0 || index >= g_snap_count) return NULL;
    const bus_pci_dev_t *d = bus_pci_device(index);
    if (!d) return NULL;
    memset(&g_one, 0, sizeof(g_one));
    snap_one(&g_one, d);
    return &g_one;
}

int driver_pcie_count(void) { return g_snap_count; }

u32 driver_pcie_read_config(u8 bus, u8 dev, u8 func, u16 offset) {
    u32 v = 0xFFFFFFFFu;
    (void)bus_pci_read_config(bus, dev, func, (u16)(offset & ~0x3u), &v);
    return v;
}

void driver_pcie_write_config(u8 bus, u8 dev, u8 func, u16 offset, u32 value) {
    (void)bus_pci_write_config(bus, dev, func, (u16)(offset & ~0x3u), value);
}

int driver_pcie_mmconfig_active(void) {
    return bus_pci_mechanism() == BUS_PCI_ACCESS_ECAM;
}

u64 driver_pcie_mmconfig_base(void) {
    /* The base is a property of the platform, discovered from MCFG at
     * init - this forwards to the one place that stores it. */
    return bus_pci_ecam_base();
}

int driver_pcie_assign_bars(void) {
    /* BAR assignment for unprogrammed windows is part of enumeration in
     * the unified layer (bus_pci_init sizes every BAR through the
     * spec's all-ones dance). Nothing left to do here. */
    return 0;
}

/* MSI/MSI-X: the old contract took a driver_pcie_dev_t; resolve it back
 * to the unified record (by address triple) and use the one programmer. */
static const bus_pci_dev_t *resolve(const driver_pcie_dev_t *d) {
    if (!d || !d->valid) return NULL;
    return bus_pci_find(d->bus, d->dev, d->fn);
}

int driver_pcie_msi_enable(const driver_pcie_dev_t *dev, u8 vector) {
    const bus_pci_dev_t *d = resolve(dev);
    if (!d) return -1;
    return bus_pci_msi_enable(d, vector);
}

int driver_pcie_msix_enable(const driver_pcie_dev_t *dev, int entry, u8 vector) {
    const bus_pci_dev_t *d = resolve(dev);
    if (!d) return -1;
    return bus_pci_msix_enable(d, entry, vector);
}

int driver_pcie_msi_disable(const driver_pcie_dev_t *dev) {
    const bus_pci_dev_t *d = resolve(dev);
    if (!d) return -1;
    return bus_pci_irq_free(d);
}

void driver_pcie_print_caps(const driver_pcie_dev_t *d) {
    if (!d) return;
    char buf[96]; char n[20];
    strcpy(buf, "  ");
    u64_to_hex(d->bus, n, 2); strcat(buf, n); strcat(buf, ":");
    u64_to_hex(d->dev, n, 2); strcat(buf, n); strcat(buf, ".");
    u64_to_hex(d->fn, n, 1);  strcat(buf, n);
    strcat(buf, l0_tr_("bus_pcie_caps"));
    if (d->cap_msi)  strcat(buf, " MSI");
    if (d->cap_msix) {
        strcat(buf, " MSI-X(x");
        u64_to_str(d->msix_count, n); strcat(buf, n);
        strcat(buf, ")");
    }
    if (d->cap_pcie) {
        strcat(buf, l0_tr_("bus_pcie_pcie_type"));
        u64_to_str(d->pcie_type, n); strcat(buf, n);
        strcat(buf, ")");
    }
    if (!d->cap_msi && !d->cap_msix && !d->cap_pcie) strcat(buf, " (legacy)");
    strcat(buf, "\n");
    screen_console_puts(buf);
}
