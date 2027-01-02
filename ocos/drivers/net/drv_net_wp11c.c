/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11c-wired-nics-other
 * File: drivers/net/drv_net_wp11c.c
 * Purpose: see drv_net_wp11c.h - the shared bus-layer helpers of the WP-11c
 *          wired NIC drivers, compiled once.  Interface: WP-09a PCI/MSI bus
 *          layer (bus_pci.h), WP-08 driver framework (OC_DRIVER_DECL in the
 *          individual drivers).
 * NAK: drv_<net>_<wp11c> - a driver-side helper, not a driver (no
 *      OC_DRIVER_DECL; nothing here registers with the framework).
 */
#include "drv_net_wp11c.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"

volatile u8 *wp11c_map_bar0(u8 bus, u8 dev, u8 func) {
    u32 raw = driver_pci_read_config(bus, dev, func, 0x10);
    if (!raw || (raw & 0x1)) return NULL;             /* I/O BAR or absent */
    if ((raw & 0x6) == 0x4) return NULL;              /* 64-bit BAR: not used by these parts */
    u32 bar0 = driver_pci_read_bar(bus, dev, func, 0);
    if (!bar0) return NULL;
    return (volatile u8 *)(uintptr_t)(bar0 & 0xFFFFFFF0u);
}

void wp11c_pci_enable(u8 bus, u8 dev, u8 func) {
    u32 cs = driver_pci_read_config(bus, dev, func, 0x04);
    driver_pci_write_config(bus, dev, func, 0x04, cs | 0x0007u);
}

int wp11c_find(u16 vendor, const u16 *ids, int n_ids, u8 *bus, u8 *dev, u8 *func) {
    for (int i = 0; i < n_ids; i++)
        if (driver_pci_find_device(vendor, ids[i], bus, dev, func) == 0) return 0;
    return -1;
}

void wp11c_irq_setup(u8 bus, u8 dev, u8 func,
                     void (*handler)(void *ctx, struct arch_irq_frame *frame),
                     void *ctx, const char *owner,
                     u8 *mode, u8 *vector, u16 *num_msix) {
    *mode = 0;
    *vector = 0;
    *num_msix = 0;
    const bus_pci_dev_t *bdev = bus_pci_find(bus, dev, func);
    if (!bdev) return;
    *num_msix = (u16)(bdev->cap_msix ? bdev->msix_count : 0);
    if (bdev->cap_msix || bdev->cap_msi) {
        int vec = bus_pci_irq_alloc(bdev, bdev->cap_msix ? 0 : -1, handler, ctx, owner);
        if (vec >= 0) {                          /* MSI-X preferred, then MSI */
            *vector = (u8)vec;
            *mode = (u8)bus_pci_irq_mode(bdev);
            return;
        }
    }
    /* Legacy line (WP-09b routing): silicon without MSI, or a message
     * interrupt the platform refused.  `vector` then carries the IRQ line
     * (1..15) and the handler must confirm the interrupt is ours before it
     * acknowledges - a legacy line may be shared. */
    int line = bus_pci_irq_alloc_intx(bdev, handler, ctx, owner);
    if (line >= 0) {
        *vector = (u8)line;
        *mode = 1;
    }
}

void wp11c_irq_info(u8 mode, u8 vector, nic_irq_info_t *out) {
    if (!out) return;
    out->mode = mode;
    out->vector = vector;
    out->num_vectors = (u8)(mode ? 1 : 0);
    switch (mode) {
    case 3: strcpy(out->mode_name, "msix"); break;
    case 2: strcpy(out->mode_name, "msi"); break;
    case 1: strcpy(out->mode_name, "intx"); break;
    default: strcpy(out->mode_name, "polling"); break;
    }
}

int wp11c_register(const char *name, driver_nic_type_t type, const u8 *mac,
                   u8 bus, u8 dev, u8 func, u16 vendor_id, u16 device_id,
                   void *priv, const driver_nic_ops_t *ops,
                   const driver_nic_ops_ext_t *ext, const char *i18n_prefix,
                   u8 irq_mode) {
    driver_nic_device_t nd;
    memset(&nd, 0, sizeof(nd));
    strncpy(nd.name, name, NIC_NAME_LEN - 1);
    nd.type = type;
    for (int k = 0; k < 6; k++) nd.mac[k] = mac[k];
    nd.bus = bus; nd.dev = dev; nd.func = func;
    nd.vendor_id = vendor_id;
    nd.device_id = device_id;
    nd.priv = priv;
    int idx = nic_dev_add(&nd, ops);
    if (idx >= 0 && ext) nic_dev_set_ext(idx, ext);

    char line[96];
    char n[24];
    strncpy(line, l0_tr_(i18n_prefix), 40);
    line[40] = 0;
    u64_to_hex(bus, n, 2);  strcat(line, n); strcat(line, ":");
    u64_to_hex(dev, n, 2);  strcat(line, n); strcat(line, ".");
    u64_to_hex(func, n, 1); strcat(line, n);
    strcat(line, " mac=");
    for (int k = 0; k < 6; k++) {
        u64_to_hex(mac[k], n, 2); strcat(line, n);
        if (k < 5) strcat(line, ":");
    }
    strcat(line, " irq=");
    nic_irq_info_t ii;
    wp11c_irq_info(irq_mode, 0, &ii);
    strcat(line, ii.mode_name);
    strcat(line, (idx >= 0) ? " [registered]\n" : " [registry full]\n");
    screen_console_puts(line);
    return idx;
}
