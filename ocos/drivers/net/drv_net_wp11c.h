/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11c-wired-nics-other
 * File: drivers/net/drv_net_wp11c.h
 * Purpose: shared bus-layer helpers of the WP-11c wired NIC drivers
 *          (PCI discovery, BAR0 mapping, MSI/MSI-X allocation, framework
 *          registration and the registration banner).  One compiled copy
 *          keeps the kernel image inside its 0x400000 identity-window
 *          budget (linker.ld) while nine drivers share the same code paths.
 * NAK: drv_<net>_<wp11c> - a driver-side helper, not a driver (no
 *      OC_DRIVER_DECL; nothing here registers with the framework).
 */
#ifndef OC_DRV_NET_WP11C_H
#define OC_DRV_NET_WP11C_H

#include "drv_net_api.h"
#include "bus_pci.h"

/* Map BAR0 as a 32-bit memory BAR.  Returns NULL when the BAR is absent,
 * I/O-only or 64-bit (every WP-11c part exposes a 32-bit BAR0). */
volatile u8 *wp11c_map_bar0(u8 bus, u8 dev, u8 func);

/* PCI command: I/O + memory + bus master (the reference drivers set the
 * same bits). */
void wp11c_pci_enable(u8 bus, u8 dev, u8 func);

/* Scan the PCI bus for the first device with `vendor` and one of `n_ids`
 * device ids.  0 on success (bus/dev/func filled), -1 when none exists. */
int wp11c_find(u16 vendor, const u16 *ids, int n_ids, u8 *bus, u8 *dev, u8 *func);

/* Allocate the device interrupt through the WP-09a bus layer: MSI-X entry 0
 * when the part has an MSI-X capability, otherwise MSI, otherwise leave the
 * device in polling mode.  Fills mode (bus_pci_irq_mode_t value), vector
 * and the number of MSI-X table entries the device exposes. */
void wp11c_irq_setup(u8 bus, u8 dev, u8 func,
                     void (*handler)(void *ctx, struct arch_irq_frame *frame),
                     void *ctx, const char *owner,
                     u8 *mode, u8 *vector, u16 *num_msix);

/* Fill a nic_irq_info_t from the mode/vector pair. */
void wp11c_irq_info(u8 mode, u8 vector, nic_irq_info_t *out);

/* Register a probed card (nic_dev_add + nic_dev_set_ext) and print the
 * registration banner: "<i18n prefix><bus:dev.func> mac=.. irq=<mode>
 * [registered]".  Returns the registry index or -1. */
int wp11c_register(const char *name, driver_nic_type_t type, const u8 *mac,
                   u8 bus, u8 dev, u8 func, u16 vendor_id, u16 device_id,
                   void *priv, const driver_nic_ops_t *ops,
                   const driver_nic_ops_ext_t *ext, const char *i18n_prefix,
                   u8 irq_mode);

#endif /* OC_DRV_NET_WP11C_H */
