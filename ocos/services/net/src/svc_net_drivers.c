/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10b
 * File: drivers/nic/driver_nic.c
 * Purpose: NIC driver framework - registry + probe scheduling.
 *
 * The registry is a static array (like the WP-10a blk layer).  Drivers
 * register through driver_nic_register(); driver_nic_probe_all() walks the supported
 * families in priority order and stops at the first device that
 * initialises.  net.c routes frames through driver_nic_active().
 */
#include "svc_net_drivers.h"
#include "drv_net_api.h"
#include "core_registry.h"
#include "drv_framework.h"
#include "core_console_screen.h"
#include "core_sync.h"
#include "core_lib_string.h"
#include "core_mm_heap.h"

#include <stdint.h>
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

static driver_nic_device_t g_nic_devs[NIC_MAX_DEVICES];
static int g_nic_count = 0;

/* WP-11a extension getters, parallel to g_nic_devs. */
static const driver_nic_ops_ext_t *g_nic_ext[NIC_MAX_DEVICES];

void nic_svc_init(void) {
    memset(g_nic_devs, 0, sizeof(g_nic_devs));
    memset((void *)g_nic_ext, 0, sizeof(g_nic_ext));
    g_nic_count = 0;
}

int nic_dev_add(driver_nic_device_t *dev, const driver_nic_ops_t *ops) {
    if (!dev || !ops || !ops->send || !ops->recv) return -1;
    if (!dev->name[0]) return -1;
    /* WP-11a: the old bound was the last enum value (NIC_TYPE_OTHER), so
     * every family added after it would have been rejected here.
     * WP-11b: the WP-11a replacement compared against NIC_TYPE_ICE, but
     * NIC_TYPE_E835 (13) sorts after NIC_TYPE_ICE (12) - so the e835
     * driver could never register a card.  The bound is now the
     * NIC_TYPE_LAST sentinel, i.e. the real last enumerator, and stays
     * right whatever gets appended. */
    if (dev->type < NIC_TYPE_E1000E || dev->type > NIC_TYPE_LAST) return -1;

    for (int i = 0; i < NIC_MAX_DEVICES; i++) {
        if (g_nic_devs[i].present) continue;

        driver_nic_device_t *d = &g_nic_devs[i];
        u8 save_index = dev->index;      /* preserve caller scratch */
        (void)save_index;
        memset(d, 0, sizeof(*d));
        strncpy(d->name, dev->name, NIC_NAME_LEN - 1);
        d->name[NIC_NAME_LEN - 1] = 0;
        d->type = dev->type;
        for (int k = 0; k < 6; k++) d->mac[k] = dev->mac[k];
        d->present = 1;
        d->bus = dev->bus;
        d->dev = dev->dev;
        d->func = dev->func;
        d->vendor_id = dev->vendor_id;
        d->device_id = dev->device_id;
        d->ops = ops;
        d->priv = dev->priv;
        d->index = i;
        dev->index = i;                  /* hand the index back to caller */
        if (i >= g_nic_count) g_nic_count = i + 1;
        return i;
    }
    return -1;
}

/* WP-11a (spec 七): attach the optional queue/RSS and MSI/MSI-X getters
 * to a registered device.  Kept separate from nic_dev_add() so that the
 * v2.0.0 registration contract is untouched. */
int nic_dev_set_ext(int index, const driver_nic_ops_ext_t *ext) {
    if (index < 0 || index >= NIC_MAX_DEVICES) return -1;
    if (!g_nic_devs[index].present) return -1;
    g_nic_ext[index] = ext;
    g_nic_devs[index].ext = ext;
    return 0;
}

/* Resolve the device a generic accessor should read.  index < 0 means
 * "the active NIC", which is what the diagnostics commands use. */
static driver_nic_device_t *nic_ext_resolve(int index) {
    if (index < 0) return driver_nic_active();
    if (index >= NIC_MAX_DEVICES) return NULL;
    return g_nic_devs[index].present ? &g_nic_devs[index] : NULL;
}

int nic_get_queue_info(int index, nic_queue_info_t *out) {
    if (!out) return -1;
    memset(out, 0, sizeof(*out));
    driver_nic_device_t *d = nic_ext_resolve(index);
    if (!d) return -1;
    if (!g_nic_ext[d->index] || !g_nic_ext[d->index]->get_queue_info) return -1;
    return g_nic_ext[d->index]->get_queue_info(d, out);
}

/* WP-11b-fix1 (KI-WP11B-13): the offload hooks of one device (NULL when
 * the device has none). */
const driver_nic_ops_ext_t *driver_nic_ext(driver_nic_device_t *dev) {
    if (!dev || !dev->present || dev->index < 0 || dev->index >= NIC_MAX_DEVICES) return 0;
    return g_nic_ext[dev->index];
}

u32 nic_get_offload_caps(int index) {
    driver_nic_device_t *d = nic_ext_resolve(index);
    if (!d || !driver_nic_ext(d) || !driver_nic_ext(d)->get_offload_caps) return 0;
    return driver_nic_ext(d)->get_offload_caps(d);
}

u32 nic_get_offload(int index) {
    driver_nic_device_t *d = nic_ext_resolve(index);
    if (!d || !driver_nic_ext(d) || !driver_nic_ext(d)->get_offload) return 0;
    return driver_nic_ext(d)->get_offload(d);
}

u32 nic_set_offload(int index, u32 enable) {
    driver_nic_device_t *d = nic_ext_resolve(index);
    return driver_nic_set_offload(d, enable);
}

int nic_get_irq_info(int index, nic_irq_info_t *out) {
    if (!out) return -1;
    memset(out, 0, sizeof(*out));
    strcpy(out->mode_name, "unknown");
    driver_nic_device_t *d = nic_ext_resolve(index);
    if (!d) return -1;
    if (!g_nic_ext[d->index] || !g_nic_ext[d->index]->get_irq_info) return -1;
    return g_nic_ext[d->index]->get_irq_info(d, out);
}

/* BUG-0334 (A8-16): driver send/recv paths are single-instance globals
 * with cursor state (tx_tail/rx_tail/capr/...) and NO internal locking,
 * while both the shell (nic_rw_test) and the timer-IRQ net_poll call
 * straight into driver_nic_send/recv. Every dispatch now runs under one
 * irqsave spinlock (BUG-0285 semantics), so a task-context sender can no
 * longer race the IRQ poller on the same descriptor ring. The critical
 * section covers the whole driver op: drivers poll their own completion
 * registers inside (bounded waits) and never re-enter this lock, and a
 * spinning IRQ waiter only defers ticks until the holder finishes. */
static spinlock_t g_nic_data_lock;

int driver_nic_send(driver_nic_device_t *dev, const void *buf, int len) {
    if (!dev || !dev->present || !dev->ops || !dev->ops->send) return -1;
    if (!buf || len <= 0) return -1;
    spin_lock(&g_nic_data_lock);
    int rc = dev->ops->send(dev, buf, len);
    spin_unlock(&g_nic_data_lock);
    /* KI-WP11B-15: count after the lock, exactly where the drivers do. */
    if (rc > 0) net_stats_count_tx(rc);
    else if (rc < 0) net_stats_count_tx_error();
    return rc;
}

int driver_nic_recv(driver_nic_device_t *dev, void *buf, int maxlen) {
    if (!dev || !dev->present || !dev->ops || !dev->ops->recv) return -1;
    if (!buf || maxlen <= 0) return -1;
    spin_lock(&g_nic_data_lock);
    int rc = dev->ops->recv(dev, buf, maxlen);
    spin_unlock(&g_nic_data_lock);
    /* KI-WP11B-15: count after the lock, exactly where the drivers do. */
    if (rc > 0) net_stats_count_rx(rc);
    return rc;
}

/* WP-11b-fix1 (KI-WP11B-13): offload variants of send/recv.  Same
 * single irqsave lock and the same accounting as the plain calls. */
/* WP-11b-fix1 (KI-WP11B-13): switch offload bits on a device under the
 * same data lock as send/recv: a driver may stop, reset and restart its
 * chip here (the RTL8139 changes its datapath), and the interrupt-context
 * poller must not touch the device half-way through that. */
u32 driver_nic_set_offload(driver_nic_device_t *dev, u32 enable) {
    if (!dev || !dev->present) return 0;
    const driver_nic_ops_ext_t *ext = driver_nic_ext(dev);
    if (!ext || !ext->set_offload) return 0;
    spin_lock(&g_nic_data_lock);
    u32 got = ext->set_offload(dev, enable);
    spin_unlock(&g_nic_data_lock);
    return got;
}

int driver_nic_send_offload(driver_nic_device_t *dev, const void *buf, int len,
                            const svc_net_offload_tx_t *req) {
    if (!dev || !dev->present || !dev->ops || !dev->ops->send) return -1;
    if (!buf || len <= 0 || !req) return -1;
    const driver_nic_ops_ext_t *ext = driver_nic_ext(dev);
    if (!ext || !ext->send_offload) return -1;
    spin_lock(&g_nic_data_lock);
    int rc = ext->send_offload(dev, buf, len, req);
    spin_unlock(&g_nic_data_lock);
    if (rc > 0) net_stats_count_tx(rc);
    return rc;
}

int driver_nic_recv_offload(driver_nic_device_t *dev, void *buf, int maxlen,
                            svc_net_offload_rx_t *rx) {
    if (!dev || !dev->present || !dev->ops || !dev->ops->recv) return -1;
    if (!buf || maxlen <= 0 || !rx) return -1;
    memset(rx, 0, sizeof(*rx));
    const driver_nic_ops_ext_t *ext = driver_nic_ext(dev);
    if (!ext || !ext->recv_offload) return driver_nic_recv(dev, buf, maxlen);
    spin_lock(&g_nic_data_lock);
    int rc = ext->recv_offload(dev, buf, maxlen, rx);
    spin_unlock(&g_nic_data_lock);
    if (rc > 0) net_stats_count_rx(rc);
    return rc;
}

int driver_nic_link_status(driver_nic_device_t *dev) {
    if (!dev || !dev->present || !dev->ops) return -1;
    if (!dev->ops->link_status) return -1;
    return dev->ops->link_status(dev);
}

int driver_nic_get_mac(driver_nic_device_t *dev, u8 mac[6]) {
    if (!dev || !dev->present || !mac) return -1;
    if (dev->ops && dev->ops->get_mac) return dev->ops->get_mac(dev, mac);
    for (int k = 0; k < 6; k++) mac[k] = dev->mac[k];
    return 0;
}

/* WP-11b (spec 4.7): station-address write.  A multicast/broadcast
 * address (bit 0 of the first octet) and the all-zero address are not
 * station addresses and are refused before the driver is involved.  The
 * registry copy is the source for the framework get_mac fallback, so it
 * is refreshed only when the silicon accepted the value. */
int driver_nic_set_mac(driver_nic_device_t *dev, const u8 mac[6]) {
    if (!dev || !dev->present || !mac) return -1;
    if (!dev->ops || !dev->ops->set_mac) return -1;
    if (mac[0] & 0x01) return -1;                 /* group bit set */
    if (!(mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5])) return -1;
    spin_lock(&g_nic_data_lock);
    int rc = dev->ops->set_mac(dev, mac);
    spin_unlock(&g_nic_data_lock);
    if (rc != 0) return -1;
    for (int k = 0; k < 6; k++) dev->mac[k] = mac[k];
    return 0;
}

int driver_nic_num_devices(void) {
    int n = 0;
    for (int i = 0; i < NIC_MAX_DEVICES; i++)
        if (g_nic_devs[i].present) n++;
    return n;
}

driver_nic_device_t *driver_nic_get_device(int idx) {
    if (idx < 0 || idx >= NIC_MAX_DEVICES) return NULL;
    return g_nic_devs[idx].present ? &g_nic_devs[idx] : NULL;
}

int driver_nic_find_by_type(driver_nic_type_t type) {
    for (int i = 0; i < NIC_MAX_DEVICES; i++)
        if (g_nic_devs[i].present && g_nic_devs[i].type == type) return i;
    return -1;
}

int driver_nic_find_first_present(void) {
    for (int i = 0; i < NIC_MAX_DEVICES; i++)
        if (g_nic_devs[i].present) return i;
    return -1;
}

void driver_nic_list_devices(void) {
    char line[96];
    char n[24];
    int any = 0;
    for (int i = 0; i < NIC_MAX_DEVICES; i++) {
        driver_nic_device_t *d = &g_nic_devs[i];
        if (!d->present) continue;
        any = 1;
        strcpy(line, "nic");
        u64_to_str((u64)i, n); strcat(line, n);
        strcat(line, "  ");
        strcat(line, d->name);
        for (int pad = (int)strlen(d->name); pad < 10; pad++) strcat(line, " ");
        strcat(line, " mac=");
        for (int k = 0; k < 6; k++) {
            u64_to_hex(d->mac[k], n, 2);
            strcat(line, n);
            if (k < 5) strcat(line, ":");
        }
        strcat(line, " pci=");
        u64_to_hex(d->bus, n, 2); strcat(line, n);
        strcat(line, ":");
        u64_to_hex(d->dev, n, 2); strcat(line, n);
        strcat(line, ".");
        u64_to_hex(d->func, n, 1); strcat(line, n);
        strcat(line, l0_tr_("net_drivers_vid_did"));
        u64_to_hex(d->vendor_id, n, 4); strcat(line, n);
        strcat(line, ":");
        u64_to_hex(d->device_id, n, 4); strcat(line, n);
        strcat(line, "\n");
        screen_console_puts(line);
    }
    if (!any) screen_console_puts(l0_tr_("net_drivers_no_nic_devices_registered"));
}

driver_nic_device_t *driver_nic_active(void) {
    int idx = driver_nic_find_first_present();
    if (idx < 0) return NULL;
    return &g_nic_devs[idx];
}

/* Probe every family in priority order.  The first success wins (the
 * kernel currently routes through a single NIC).  Probe order puts the
 * QEMU-verifiable PCIe families first and best-effort legacy last. */
int nic_svc_probe_all(void) {
    /* v2.0.0: probe list COLLECTED from the OC_DRIVER_DECL("nic", ...)
     * declarations (was a hardcoded function-pointer table).  Order
     * below is the historical mainstream-first priority. */
    static const char *const order[] = {
        "e1000e", "igb", "rtl8168", "rtl8125", "rtl8126", "rtl810x",
        "rtl8139", "bcm57xx", "ixgbe", "i40e", "ice", "e835", "other",
    };
    for (unsigned k = 0; k < sizeof(order) / sizeof(order[0]); k++) {
        for (int i = 0; i < drv_framework_count(); i++) {
            const oc_driver_decl_t *c = drv_framework_at(i);
            if (!c || strcmp(c->family, "nic") != 0) continue;
            if (strcmp(c->name, order[k]) != 0) continue;
            const nic_drv_ops_t *ops = (const nic_drv_ops_t *)c->ops;
            if (ops && ops->probe && ops->probe() == 0) return 0;
        }
    }
    return -1;
}

/* WP-10-chinese_support-fix2 + WP-11a spec 4.4: S3 resume hook.
 *
 * The kernel routes through a single NIC (driver_nic_probe_all picks the
 * first family that probes), but which family that is depends on the
 * machine - so the replay has to cover EVERY family this build ships,
 * not just e1000e. Each hook is a no-op unless its own device was up
 * before the sleep (they all test their `up` flag first), which makes
 * calling them all unconditionally safe and keeps the dispatcher free of
 * a second copy of the probe-priority logic.
 *
 * Families without a hook (bcm57xx) only get the generic PCI command
 * restore from driver_pci_restore_commands(); that limitation is
 * recorded in KNOWN_ISSUES rather than silently ignored.
 *
 * WP-11b: the four Realtek wired families got their hooks (the RTL8139
 * one had been the remaining half of KI-WP11A-11). */
void driver_nic_resume(void) {
    driver_nic_e1000e_resume();
    driver_nic_igb_resume();
    driver_nic_ixgbe_resume();
    driver_nic_i40e_resume();
    driver_nic_ice_resume();
    driver_nic_rtl8139_resume();
    driver_nic_rtl8168_resume();
    driver_nic_rtl8125_resume();
    driver_nic_rtl8126_resume();
    driver_nic_rtl810x_resume();
}

/* ---- v2.0.0 file-local service identity ---- */
/* v2.0.0: the service identity (with its ring-3 surface) is declared
 * in services/nic/nic_l1.c; the bring-up callbacks stay here. */
