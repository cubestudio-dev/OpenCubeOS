/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10b
 * File: drivers/nic/driver_nic.h
 * Purpose: NIC (network interface card) driver framework.
 *
 * WP-10b introduces a small device-driver layer for Ethernet NICs, in the
 * same shape as the WP-10a block layer (blk.h): a static registry of
 * devices plus per-driver operations.  The protocol stack (net.c) sends
 * and receives Ethernet frames through this layer; the legacy built-in
 * e1000/virtio-net paths in net.c stay as a fallback.
 *
 * Supported driver families (WP-10b):
 *
 *   e1000e   Intel 82574/82540-family PCIe/PCI GbE   (8086:10D3, 100E, 100F, 10EA, 15B8)
 *   igb      Intel 82575/82576 server GbE            (8086:10C9, 1521)
 *   ixgbe    Intel 82598/82599 10GbE                 (8086:10FB, 1563)
 *   rtl8139  Realtek RTL8139/8139D/8100 100M (10EC:8139, 8138; 1113:1211)
 *   rtl8168  Realtek RTL8169/8110 + RTL8168/8111 B~FP + RTL8117
 *            (10EC:8168 and every revision ID in the r8169 PCI table)
 *   rtl8125  Realtek RTL8125A/B/BP/D 2.5G   (10EC:8125, 3000)
 *   rtl8126  Realtek RTL8126A 5G            (10EC:8126)   WP-11b
 *   rtl810x  Realtek RTL810x 100M           (10EC:8136)
 *   bcm57xx  Broadcom BCM57xx/BCM440x GbE            (14E4:16xx, 17xx, 440x)
 *   other    3c59x / nForce / Atheros AR81xx / Marvell (best-effort detect)
 *
 * All operations return 0 (or a positive byte count) on success and a
 * negative value on error, mirroring the blk layer convention.
 *
 * L1 extension surface (this header is the documented interface):
 *
 *    *       Register a NIC with the framework.  dev->name and dev->type must
 *       be filled in; ops->send and ops->recv are mandatory.  Returns the
 *       device index (>= 0) or -1 when the table is full / arguments are
 *       invalid.  On success dev->index is filled in.
 *
 *   int driver_nic_send(driver_nic_device_t *dev, const void *buf, int len);
 *       Hand one Ethernet frame (<= 1514 bytes payload path) to the
 *       driver.  Returns the number of bytes queued (>= 0) or -1.
 *
 *   int driver_nic_recv(driver_nic_device_t *dev, void *buf, int maxlen);
 *       Poll for one received frame.  Returns frame length (> 0), 0 when
 *       no frame is pending, or -1 on error.
 *
 *   int driver_nic_link_status(driver_nic_device_t *dev);
 *       1 = link up, 0 = link down, -1 = driver cannot tell.
 *
 *   int driver_nic_get_mac(driver_nic_device_t *dev, u8 mac[6]);
 *       Copy the 6-byte station address.  0 on success, -1 on error.
 *
 *   int xxx_init(driver_pci_dev_t *pdev);   -- per-driver init entry points
 *       pdev == NULL: scan the PCI bus for the family's vendor/device IDs
 *       and initialise the first match.  pdev != NULL: initialise exactly
 *       that PCI function.  Returns 0 on success, -1 when no device is
 *       present or init fails.  Drivers that initialise successfully
 *       register themselves with driver_nic_register().
 */
/* v2.0.0: the register-class entry point (driver_nic_register) was
 * REMOVED from the L1 surface - drivers declare their identity with
 * OC_DRIVER_DECL("nic", ...) and add probed cards through
 * nic_dev_add() (services/nic/drv_internal.h, kernel-internal). */
#ifndef OC_NIC_H
#define OC_NIC_H

#include "drv_net_api.h"   /* carries svc_net_offload.h (KI-WP11B-13) */


/* ---- Framework API (L1 extension surface) ---- */
void nic_svc_init(void);

/* Register a NIC (see file-header documentation). */

/* Send / receive one Ethernet frame through a driver. */
int  driver_nic_send(driver_nic_device_t *dev, const void *buf, int len);
int  driver_nic_recv(driver_nic_device_t *dev, void *buf, int maxlen);

/* WP-11b-fix1 (KI-WP11B-15): packet accounting of the registered-driver
 * path.  driver_nic_send()/driver_nic_recv() report every frame here;
 * the counters live in the network core (svc_net_core.c, the struct
 * net_get_stats() hands out) so ifconfig/netstat agree with the
 * drivers' own counters.  Counted: a positive send/recv result as one
 * packet of that length, a negative send as one tx error. */
void net_stats_count_tx(int len);
void net_stats_count_rx(int len);
void net_stats_count_tx_error(void);

/* WP-11b-fix1 (KI-WP11B-13): hardware offload path (contract:
 * svc_net_offload.h).  driver_nic_send_offload() returns -1 when the
 * device cannot take the request; driver_nic_recv_offload() fills `rx`
 * and falls back to the plain recv for a device without the hook. */
const driver_nic_ops_ext_t *driver_nic_ext(driver_nic_device_t *dev);
int  driver_nic_send_offload(driver_nic_device_t *dev, const void *buf, int len,
                             const svc_net_offload_tx_t *req);
int  driver_nic_recv_offload(driver_nic_device_t *dev, void *buf, int maxlen,
                             svc_net_offload_rx_t *rx);
u32  nic_get_offload_caps(int index);
u32  nic_get_offload(int index);
/* Same as nic_set_offload() for a resolved device, taken under the NIC
 * data lock (a driver may reset its chip inside the hook). */
u32  driver_nic_set_offload(driver_nic_device_t *dev, u32 enable);
u32  nic_set_offload(int index, u32 enable);

/* Link state: 1 up, 0 down, -1 unknown. */
int  driver_nic_link_status(driver_nic_device_t *dev);

/* Station address: 0 on success, -1 on error. */
int  driver_nic_get_mac(driver_nic_device_t *dev, u8 mac[6]);

/* WP-11b (spec 4.7 "MAC 读写"): write the station address of a
 * registered NIC through its driver.  Returns 0 only when the driver
 * confirmed the new address on the device; -1 when the driver has no
 * set_mac operation or the device refused the value.  The registry's
 * MAC copy is updated on success, so later get_mac calls agree with the
 * silicon. */
int  driver_nic_set_mac(driver_nic_device_t *dev, const u8 mac[6]);

/* ---- Registry helpers ---- */
int  driver_nic_num_devices(void);
driver_nic_device_t *driver_nic_get_device(int idx);
int  driver_nic_find_by_type(driver_nic_type_t type);       /* index / -1 */
int  driver_nic_find_first_present(void);            /* index / -1 */
void driver_nic_list_devices(void);

/* Probe every WP-10b driver family in priority order (e1000e, igb,
 * rtl8168/8125/810x, rtl8139, bcm57xx, ixgbe, other).  Returns 0 when at
 * least one NIC initialised and registered, -1 when none did.  Called
 * once from net_init() before the legacy fallbacks. */
int  nic_svc_probe_all(void);

/* The device net.c routes frames to (first registered NIC), or NULL. */
driver_nic_device_t *driver_nic_active(void);


/* 3.0.0-WP03: the shell test-command registration prototype was stale
 * since G1 (the L0 command surface is gone; nic_cmds.c self-registers
 * its L1SVC ops through the service declaration). */

/* Status printers for the shell commands (one per family). */
void driver_nic_e1000e_print_state(void);
void driver_nic_igb_print_state(void);
void driver_nic_ixgbe_print_state(void);
void driver_nic_i40e_print_state(void);
void driver_nic_ice_print_state(void);
void driver_nic_rtl8139_print_state(void);
void rtl8168_print_state(void);
void rtl8125_print_state(void);
void rtl8126_print_state(void);   /* WP-11b */
/* WP-11b: switch the RX layout of every up chip of the C+ descriptor-ring
 * family (rtl8168/rtl8125/rtl8126/rtl810x): 1 = four RX queues + RSS on
 * the chips that have them, 0 = one queue.  The re-initialisation runs in
 * the polled path at the next tick.  Returns how many devices will
 * switch. */
int rtl8169_set_multiqueue(int enable);
void rtl810x_print_state(void);
void bcm57xx_print_state(void);

#endif /* OC_NIC_H */

