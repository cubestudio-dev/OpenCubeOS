/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11c-wired-nics-other
 * File: drivers/net/drv_net_asix.c
 * Purpose: ASIX USB 2.0 / 3.0 Ethernet families, source level:
 *          AX88772 / AX88772A / AX88772B (USB 0B95:7720/772A/772B/172A and
 *          vendor variants) and AX88179 / AX88178A (USB 0B95:1790/178A).
 *          The device logic (vendor-request framing, PHY access, receive
 *          header decoding, transmit header building) is implemented against
 *          a small transfer interface that the USB stack of WP-14 will
 *          provide; without that stack the probe reports "USB stack pending"
 *          and no card is registered.
 *
 * Basis (B level - no public register-level programming guide was
 * obtainable for the control-request protocol; the A-level search record is
 * in the package verification record):
 *   Linux 6.12.124  drivers/net/usb/asix.h, asix_common.c, asix_devices.c,
 *   ax88179_178a.c (command codes, header formats and device ids cited as
 *   "a:" = asix.h, "c:" = asix_common.c, "x:" = ax88179_178a.c).
 *   Only hardware facts were taken; the implementation is independent and
 *   Apache 2.0 (no GPL text copied).
 *
 * Honesty statement (真机待验): no QEMU model, no USB stack in this OS yet
 * (WP-14), no ASIX hardware.  This file is source-verified against the
 * reference and compile-verified only; it registers NO card until a USB
 * transport is attached through asix_usb_attach().
 *
 * Capability facts:
 *   - One TX and one RX endpoint, no queues in the device, no interrupts:
 *     multi-queue / RSS / MSI / MSI-X are NOT APPLICABLE (USB bulk
 *     transfers, URB completion is the "interrupt").  Reported as polling.
 */
#include "drv_net_api.h"
#include "drv_net_wp11c.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"
#include "core_mm_heap.h"
#include "drv_framework.h"

/* ---- USB device ids (x:1887-1930, asix_devices.c:1486-1640) ---- */
static const struct { u16 vid, did; u8 family; } asix_ids[] = {
    { 0x0B95, 0x7720, 0 }, { 0x0B95, 0x772A, 0 }, { 0x0B95, 0x772B, 0 }, { 0x0B95, 0x172A, 0 },
    { 0x14EA, 0xAB11, 0 }, { 0x0DB0, 0xA877, 0 }, { 0x066B, 0x20F9, 0 }, { 0x1D2A, 0x0801, 0 },
    { 0x0B95, 0x1790, 1 }, { 0x0B95, 0x178A, 1 },                    /* AX88179 / AX88178A */
};

/* ---- AX88772 command codes (a:37-65) ---- */
#define ASIX_CMD_SET_SW_MII         0x06
#define ASIX_CMD_READ_MII_REG       0x07
#define ASIX_CMD_WRITE_MII_REG      0x08
#define ASIX_CMD_SET_HW_MII         0x0A
#define ASIX_CMD_READ_NODE_ID       0x13
#define ASIX_CMD_WRITE_NODE_ID      0x14
#define ASIX_CMD_READ_RX_CTL        0x0F
#define ASIX_CMD_WRITE_RX_CTL       0x10
#define ASIX_CMD_WRITE_MEDIUM_MODE  0x1B
#define ASIX_CMD_SW_RESET           0x20
#define ASIX_CMD_SW_PHY_SELECT      0x22
/* ---- AX88179 register access opcodes (x:30-33) and PHY address (x:17) ---- */
#define AX1_ACCESS_MAC              0x01
#define AX1_ACCESS_PHY              0x02
#define AX1_PHY_ID                  0x03
#define AX1_PHYPWR_RSTCTL           0x26
#define AX1_RXHDR_CRC_ERR           (1u << 29)   /* x:28 */
#define AX1_RXHDR_DROP_ERR          (1u << 31)   /* x:29 */

#define ASIX_USB_DIR_OUT            0x00
#define ASIX_USB_DIR_IN             0x80
#define ASIX_USB_REQ_VENDOR         0x01        /* vendor-specific request type 0x40 / 0xC0 */
#define ASIX_USB_TYPE_VENDOR        0x40

/* =====================================================================
 * WP-14 transfer interface (to be supplied by the USB stack)
 * ===================================================================== */
typedef struct asix_usb_ops {
    /* control transfer: returns the transferred byte count or -1 */
    int (*ctrl)(void *dev, u8 request_type, u8 request, u16 value, u16 index, void *data, u16 size);
    /* submit / collect one bulk transfer on an endpoint (timeout in ms) */
    int (*bulk)(void *dev, u8 endpoint, void *data, int len, int timeout_ms);
    void (*log)(void *dev, const char *msg);
} asix_usb_ops_t;

typedef struct {
    const asix_usb_ops_t *ops;
    void *dev;                  /* USB device handle of the USB stack */
    int  family;                /* 0 = AX88772, 1 = AX88179 */
    u8   mac[6];
    u8   ep_in, ep_out;         /* bulk endpoints from the USB descriptors */
    u8  *scratch;               /* 4 KiB transfer scratch (kmalloc) */
    int  up, link_up;
    u32  phy_id;
    u64  tx_packets, rx_packets, rx_dropped, tx_errors;
} asix_dev_t;

static asix_dev_t g_asix;

static int asix_read_cmd(asix_dev_t *d, u8 cmd, u16 value, u16 index, void *data, u16 size) {
    return d->ops->ctrl(d->dev, ASIX_USB_TYPE_VENDOR | ASIX_USB_DIR_IN, cmd, value, index, data, size);
}
static int asix_write_cmd(asix_dev_t *d, u8 cmd, u16 value, u16 index, const void *data, u16 size) {
    return d->ops->ctrl(d->dev, ASIX_USB_TYPE_VENDOR | ASIX_USB_DIR_OUT, cmd, value, index, (void *)data, size);
}

/* =====================================================================
 * PHY access (c: asix_mdio_read/write: AX_CMD_SET_SW_MII first; x:339)
 * ===================================================================== */
static int asix_phy_read(asix_dev_t *d, u8 phy, u8 reg, u16 *val) {
    u16 v = 0;                                       /* little-endian MII data on the wire (c:495, 519) */
    int rc = (d->family == 0) ? asix_read_cmd(d, ASIX_CMD_READ_MII_REG, phy, reg, &v, 2)
                              : asix_read_cmd(d, AX1_ACCESS_PHY, phy, reg, &v, 2);
    *val = v;
    return (rc == 2) ? 0 : -1;
}
static int asix_phy_write(asix_dev_t *d, u8 phy, u8 reg, u16 val) {
    u16 v = val;
    if (d->family == 0) return (asix_write_cmd(d, ASIX_CMD_WRITE_MII_REG, phy, reg, &v, 2) == 2) ? 0 : -1;
    return (asix_write_cmd(d, AX1_ACCESS_PHY, phy, reg, &v, 2) == 2) ? 0 : -1;
}

/* =====================================================================
 * Receive header decoding (c:139-200 for AX88772; x:1380-1470 for AX88179)
 * ===================================================================== */
/* AX88772: every frame is prefixed by a 4-byte little-endian header:
 * bits 15:0 = frame length, bits 26:16 = one's complement of the length
 * (11 bits), the payload follows at a 2-byte aligned offset. */
int asix_88772_rx_decode(const u8 *urb, int urb_len, int *offset, u8 *frame, int frame_max) {
    if (*offset + 4 > urb_len) return -1;
    u32 hdr = (u32)urb[*offset] | ((u32)urb[*offset + 1] << 8) | ((u32)urb[*offset + 2] << 16) | ((u32)urb[*offset + 3] << 24);
    u16 len = (u16)(hdr & 0xFFFF);
    if (len == 0 || len > frame_max) return -1;
    if ((u16)(~hdr >> 16) != len) { *offset += (len + 1) & ~1; return -2; }   /* length complement mismatch: skip */
    int pos = *offset + ((len & 1) ? 3 : 2);                                  /* 2-byte alignment */
    if (pos + len > urb_len) return -1;
    memcpy(frame, urb + pos, (usize)len);
    *offset = pos + len;
    return len;
}
/* AX88179: a 4-byte trailer (little endian) names the packet count and the
 * header offset; `pkt_cnt` 32-bit headers follow at that offset, each with
 * the packet length in bits 28:16; the padded frames come after the headers. */
int asix_88179_rx_decode(const u8 *urb, int urb_len, int *offset, u8 *frame, int frame_max) {
    if (urb_len < 4) return -1;
    u32 rx_hdr = (u32)urb[urb_len - 4] | ((u32)urb[urb_len - 3] << 8) |
                 ((u32)urb[urb_len - 2] << 16) | ((u32)urb[urb_len - 1] << 24);
    u16 pkt_cnt = (u16)(rx_hdr & 0xFFFF), hdr_off = (u16)(rx_hdr >> 16);
    int hdr_index = *offset;
    if (pkt_cnt == 0 || pkt_cnt * 4 + hdr_off > urb_len - 4) return -1;
    if (hdr_index >= pkt_cnt) return -1;
    u32 h = (u32)urb[hdr_off + hdr_index * 4] | ((u32)urb[hdr_off + hdr_index * 4 + 1] << 8) |
            ((u32)urb[hdr_off + hdr_index * 4 + 2] << 16) | ((u32)urb[hdr_off + hdr_index * 4 + 3] << 24);
    u16 pkt_len = (u16)((h >> 16) & 0x1FFF);
    /* the frames start after the header block; each frame is preceded by 2 padding bytes */
    int pos = hdr_off + pkt_cnt * 4 + 2;
    for (int i = 0; i < hdr_index; i++) {
        u32 hp = (u32)urb[hdr_off + i * 4 + 2] | ((u32)urb[hdr_off + i * 4 + 3] << 8);
        pos += (u16)((((hp & 0x1FFF) + 7) & 0xFFF8));
    }
    *offset = hdr_index + 1;
    if (pkt_len == 0 || (h & (AX1_RXHDR_CRC_ERR | AX1_RXHDR_DROP_ERR)) || pkt_len < 16) return -2;
    if (pkt_len - 2 > frame_max || pos + pkt_len - 2 > urb_len - 4) return -1;
    memcpy(frame, urb + pos, (usize)(pkt_len - 2));
    return pkt_len - 2;
}
/* Transmit: AX88772 needs a 4-byte header (length + complement), AX88179 an
 * 8-byte header (length + padded length) ahead of the frame (x:ax88179_tx_fixup). */
int asix_tx_frame(asix_dev_t *d, const u8 *frame, int len, u8 *out, int out_max) {
    int hdr = d->family ? 8 : 4;
    if (len <= 0 || len + hdr > out_max) return -1;
    if (d->family) {
        u32 p = (u32)((len + 7) & ~7u);
        memset(out, 0, 8);
        out[1] = (u8)len; out[0] = (u8)(len >> 8);        /* little-endian packet length */
        out[3] = (u8)p;   out[2] = (u8)(p >> 8);          /* padded length */
    } else {
        u32 hdrv = (u32)len | ((u32)(~len & 0x7FF) << 16);
        out[0] = (u8)len; out[1] = (u8)(len >> 8); out[2] = (u8)(hdrv >> 16); out[3] = (u8)(hdrv >> 24);
    }
    memcpy(out + hdr, frame, (usize)len);
    return len + hdr;
}

/* =====================================================================
 * Initialisation over the transfer interface (c:asix_init_88772, x:ax88179_bind)
 * ===================================================================== */
static int asix_hw_init(asix_dev_t *d) {
    u8 buf[8];
    if (d->family == 0) {
        /* software reset with the PHY selected, then software MII mode */
        if (asix_write_cmd(d, ASIX_CMD_SW_PHY_SELECT, 1, 0, NULL, 0) < 0) return -1;
        if (asix_write_cmd(d, ASIX_CMD_SW_RESET, 0x20 /* AX_SWRESET_IPRL */, 0, NULL, 0) < 0) return -1;
        if (asix_write_cmd(d, ASIX_CMD_SET_SW_MII, 0, 0, NULL, 0) < 0) return -1;
        if (asix_read_cmd(d, ASIX_CMD_READ_NODE_ID, 0, 0, buf, 6) != 6) return -1;
        for (int i = 0; i < 6; i++) d->mac[i] = buf[i];
        d->phy_id = 0x10;
        /* advertise everything and restart autonegotiation (standard MII) */
        if (asix_phy_write(d, 0x10, 0x04, 0x01E1) != 0) return -1;
        if (asix_phy_write(d, 0x10, 0x00, 0x1200) != 0) return -1;     /* ANENABLE | ANRESTART */
        if (asix_write_cmd(d, ASIX_CMD_SET_HW_MII, 0, 0, NULL, 0) < 0) return -1;
        if (asix_write_cmd(d, ASIX_CMD_WRITE_MEDIUM_MODE, 0x0306 /* AX88772_MEDIUM_DEFAULT (a:129-131) */, 0, NULL, 0) < 0) return -1;
        if (asix_write_cmd(d, ASIX_CMD_WRITE_RX_CTL, 0x0088 /* AX_DEFAULT_RX_CTL (a:146) */, 0, NULL, 0) < 0) return -1;
    } else {
        /* AX88179: power / reset through the MAC register file, then the PHY */
        if (asix_write_cmd(d, AX1_ACCESS_MAC, AX1_PHYPWR_RSTCTL, 0, buf, 0) < 0) return -1;
        buf[0] = 0x12; buf[1] = 0x00;                                    /* AX_PHYPWR_RSTCTL_IPRL | BZ */
        if (asix_write_cmd(d, AX1_ACCESS_MAC, AX1_PHYPWR_RSTCTL, 0, buf, 2) < 0) return -1;
        if (asix_read_cmd(d, AX1_ACCESS_MAC, 0x00, 0, buf, 8) != 8) return -1;   /* node id at MAC offset 0 */
        for (int i = 0; i < 6; i++) d->mac[i] = buf[i];
        if (asix_phy_write(d, AX1_PHY_ID, 0x00, 0x1200) != 0) return -1;
    }
    return 0;
}

/* =====================================================================
 * Framework operations (bound once a USB transport is attached)
 * ===================================================================== */
static int asix_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    asix_dev_t *d = &g_asix;
    if (!d->up || !buf || len <= 0) return -1;
    u8 *out = d->scratch;
    int n = asix_tx_frame(d, (const u8 *)buf, len, out, 2048);
    if (n < 0 || d->ops->bulk(d->dev, d->ep_out, out, n, 1000) != n) {
        d->tx_errors++;
        return -1;
    }
    d->tx_packets++;
    return len;
}
static int asix_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    asix_dev_t *d = &g_asix;
    if (!d->up || !buf) return -1;
    u8 *urb = d->scratch;
    int n = d->ops->bulk(d->dev, d->ep_in, urb, 4096, 10);
    if (n <= 0) return 0;
    int off = 0;
    int len = d->family ? asix_88179_rx_decode(urb, n, &off, (u8 *)buf, maxlen)
                        : asix_88772_rx_decode(urb, n, &off, (u8 *)buf, maxlen);
    if (len < 0) { d->rx_dropped++; return 0; }
    d->rx_packets++;
    return len;
}
static int asix_ops_link(driver_nic_device_t *ndev) {
    (void)ndev;
    asix_dev_t *d = &g_asix;
    u16 v = 0;
    if (!d->up || asix_phy_read(d, d->family ? AX1_PHY_ID : 0x10, 0x01, &v) != 0) return -1;
    d->link_up = (v & 0x0004) ? 1 : 0;
    return d->link_up;
}
static int asix_ops_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    (void)ndev;
    if (!mac) return -1;
    for (int k = 0; k < 6; k++) mac[k] = g_asix.mac[k];
    return 0;
}
static const driver_nic_ops_t asix_nic_ops = {
    .send = asix_ops_send, .recv = asix_ops_recv, .link_status = asix_ops_link, .get_mac = asix_ops_mac,
};
static int asix_get_queue_info(driver_nic_device_t *ndev, nic_queue_info_t *out) {
    (void)ndev;
    if (!out || !g_asix.up) return -1;
    out->num_tx_queues = 1;
    out->num_rx_queues = 1;
    out->num_msix_vectors = 0;
    out->rss_enabled = 0;                                 /* no queues in the device: N/A */
    out->queue_rx[0] = g_asix.rx_packets;
    out->queue_tx[0] = g_asix.tx_packets;
    return 0;
}
static int asix_get_irq_info(driver_nic_device_t *ndev, nic_irq_info_t *out) {
    (void)ndev;
    if (!out) return -1;
    wp11c_irq_info(0, 0, out);                            /* URB completion, reported as polling */
    return 0;
}
static const driver_nic_ops_ext_t g_asix_ext_ops = {
    .get_queue_info = asix_get_queue_info, .get_irq_info = asix_get_irq_info,
};

/* The USB stack (WP-14) calls this with its transfer interface and a device
 * handle once an ASIX device has been enumerated.  0 = card registered. */
int asix_usb_attach(const asix_usb_ops_t *ops, void *dev, u16 vendor_id, u16 device_id, u8 ep_in, u8 ep_out) {
    if (!ops || !ops->ctrl || !ops->bulk || g_asix.up) return -1;
    int family = -1;
    for (unsigned i = 0; i < sizeof(asix_ids) / sizeof(asix_ids[0]); i++)
        if (asix_ids[i].vid == vendor_id && asix_ids[i].did == device_id) family = asix_ids[i].family;
    if (family < 0) return -1;
    memset(&g_asix, 0, sizeof(g_asix));
    g_asix.ops = ops;
    g_asix.dev = dev;
    g_asix.family = family;
    g_asix.ep_in = ep_in;
    g_asix.ep_out = ep_out;
    g_asix.scratch = (u8 *)kmalloc(4096);
    if (!g_asix.scratch) return -1;
    if (asix_hw_init(&g_asix) != 0) {
        screen_console_puts(l0_tr_("net_asix_init_failed"));
        return -1;
    }
    g_asix.up = 1;
    return wp11c_register("asix", NIC_TYPE_ASIX, g_asix.mac, 0, 0, 0, vendor_id, device_id, &g_asix,
                          &asix_nic_ops, &g_asix_ext_ops, "net_asix_at", 0) >= 0 ? 0 : -1;
}

/* ---- file-local driver identity, collected by the framework ---- */
static int nic_probe_asix(void) {
    /* no USB transport exists before WP-14: report and stay down */
    if (!g_asix.up) screen_console_puts(l0_tr_("net_asix_usb_stack_pending"));
    return -1;
}
static const nic_drv_ops_t g_nic_probe_asix = { nic_probe_asix };
OC_DRIVER_DECL("nic", "asix", &g_nic_probe_asix, "ASIX AX88772/AX88179 USB (USB stack pending: WP-14)");
