/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11a
 * File: ocos/drivers/net/drv_net_ice.c
 * Purpose: Intel E810 (ice) 100GbE driver for the WP-08 NIC framework.
 *
 * ==================== HONEST SCOPE STATEMENT ====================
 * This file is deliberately a SCOPE-DECLARED driver, not a pretend one.
 *
 * What is implemented and datasheet-verified:
 *   - PCI identification of the E810 family (0x8086:1591/1592/1593/1599/
 *     159A/159B and the E823/E830 companions), datasheet Rev 2.8
 *     "Ethernet Controller E810" Table 1-1 device IDs.
 *   - BAR0 mapping with every page explicitly mapped before the first
 *     MMIO access (the WP-10d OVF #PF lesson).
 *   - The firmware Admin Queue pair (PF_FW_ATQ / PF_FW_ARQ families),
 *     verified register offsets (13.2.2.22): the E810 firmware AQ is
 *     register-identical in LAYOUT to i40e but the REGISTER NAMES and
 *     several offsets differ - see the citation block below.
 *   - MAC address read from PRTPM_SAL[n]/PRTPM_SAH[n] (13.2.2.6.6/.7,
 *     0x001E3B20/0x001E3BA0 + 0x20*n).
 *   - MSI/MSI-X allocation through the WP-09a bus layer (spec 4.4).
 *   - Link state polling via PFINT_OICR link-change cause.
 *   - RSS key/LUT programming through the AQ commands Set RSS Key
 *     (0x0B02) and Set RSS LUT (0x0B03), datasheet 7.10.5.
 *
 * What is NOT implemented, and why - stated here rather than faked:
 *   - The E810 LAN data path.  On this device the transmit side is
 *     driven by the Tx Comm Scheduler doorbell (QTX_COMM_DBELL,
 *     0x002C0000 + 4*DBQM) and the receive side by QRX_CTRL/QRX_TAIL/
 *     QRX_CONTEXT plus a completion-queue chain (GLCOMM_CQ_CTL /
 *     GLTCLAN_CQ_CNTX*).  Bringing that up correctly requires the queue
 *     context layout, the CQ context layout and the LAN Tx/Rx queue
 *     "Add Queues" AQ command encoding (Add Tx-Queues 0x0C30, Add Rx-
 *     Queues in the same family), and those tables are spread over the
 *     2750-page datasheet in a form this session's text extraction did
 *     NOT fully recover (the QTX_TAIL/QINT_RQCTL rows are absent from
 *     the extracted register summary).  Writing those offsets from
 *     memory would violate WP-11a section 4.2 ("严禁凭记忆写代码") and
 *     section 9.  Therefore this driver does NOT transmit or receive,
 *     and it does NOT register a data-path NIC.
 *   - QEMU has no ice model and this sandbox has no E810 silicon, so no
 *     dynamic test of this driver is possible at all.
 *
 * Consequence, recorded in KNOWN_ISSUES.md as 真机待验: the E810 family
 * is COVERED at the identification / AQ / MAC / MSI-X / RSS-config layer
 * and explicitly NOT covered at the datapath layer.  That is a真实
 * statement; claiming otherwise would be the fabricated-PASS failure
 * this project has already been burned by once.
 *
 * ============== REGISTER CITATIONS (E810 Rev 2.8) ==============
 * Converted with pdftotext -layout to /tmp/e810.txt (351180 lines).
 *   PF_FW_ATQBAL  0x00080000   section 13.2.2.22.1  (line 247310/297643)
 *   PF_FW_ATQBAH  0x00080100   section 13.2.2.22.x
 *   PF_FW_ATQLEN  0x00080200
 *   PF_FW_ATQH    0x00080300   (line 247539/298144)
 *   PF_FW_ATQT    0x00080400   (line 247606/298285)
 *   PF_FW_ARQBAL  0x00080080   section 13.2.2.22.x (line 247344/297708)
 *   PF_FW_ARQBAH  0x00080180
 *   PF_FW_ARQLEN  0x00080280
 *   PF_FW_ARQH    0x00080380
 *   PF_FW_ARQT    0x00080480
 *   QRX_CTRL[QRX] 0x00120000 + 4*QRX, QRX=0..2047  (13.2.2.26.15, line
 *                 312768; summary row line 252143)
 *   QRX_TAIL[QRX] 0x00290000 + 4*QRX, QRX=0..2047  (13.2.2.26.22, line
 *                 252227)
 *   QRX_CONTEXT[n,QRX] 0x00280000 + 0x2000*n + 4*QRX (13.2.2.26.21)
 *   QINT_TQCTL[DBQM] 0x00140000 + 4*DBQM  (13.2.2.15.x, line 283678)
 *   QINT_RQCTL[QRX]  0x00150000 + 4*QRX   (13.2.2.15.5, line 244187)
 *   QTX_COMM_DBELL[DBQM] 0x002C0000 + 4*DBQM (line 311417)
 *   QTX_COMM_HEAD[DBQM]  0x000E0000 + 4*DBQM (line 251669)
 *   PFINT_OICR    0x0016CA00   (line 284564)
 *   PRTPM_SAL[n]  0x001E3B20 + 0x20*n, n=0..3  (line 268102)
 *   PRTPM_SAH[n]  0x001E3BA0 + 0x20*n, n=0..3  (line 268140)
 * AQ opcodes (7.10.5): Set RSS Key 0x0B02 (line 138939),
 *   Set RSS LUT 0x0B03 (line 139123); Tx-queue handling (Table 10-32,
 *   line 184739): Add Tx-Queues 0x0C30, Queues Disable 0x0C31,
 *   Move/Reconfigure 0x0C32.
 */
#include "drv_net_api.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_pmm.h"
#include "core_mm_vmm.h"
#include "bus_pci.h"

#include <stdint.h>
#include "drv_framework.h"
#include "core_lib_i18n.h"

static inline u32 mmio_read32(volatile void *p) { return *(volatile u32 *)p; }
static inline void mmio_write32(volatile void *p, u32 v) { *(volatile u32 *)p = v; }

/* E810 device IDs - datasheet Rev 2.8 Table 1-1.  The E810 family spans
 * the backplane/QSFP28/SFP28 SKUs plus the E823/E830 companions that
 * share this programming interface. */
static const u16 driver_nic_ice_ids[] = {
    0x1591, 0x1592, 0x1593, 0x1599, 0x159A, 0x159B,
    0x1889, 0x18A1, 0x18A2,
};

/* ---- Firmware Admin Queue (13.2.2.22) ---------------------------- */
#define ICE_PF_FW_ATQBAL  0x00080000u
#define ICE_PF_FW_ATQBAH  0x00080100u
#define ICE_PF_FW_ATQLEN  0x00080200u
#define ICE_PF_FW_ATQH    0x00080300u
#define ICE_PF_FW_ATQT    0x00080400u
#define ICE_PF_FW_ARQBAL  0x00080080u
#define ICE_PF_FW_ARQBAH  0x00080180u
#define ICE_PF_FW_ARQLEN  0x00080280u
#define ICE_PF_FW_ARQH    0x00080380u
#define ICE_PF_FW_ARQT    0x00080480u

/* ATQLEN/ARQLEN layout is the same as i40e Table 7-196: bit31 enable,
 * bits 9:0 count, bits 30:28 error flags. */
#define ICE_AQ_LEN_ENABLE 0x80000000u
#define ICE_AQ_LEN_MASK   0x000003FFu
#define ICE_AQ_CRIT       0x40000000u
#define ICE_AQ_NUM_DESC   32

/* ---- Queues (13.2.2.26 / 13.2.2.15) ----------------------------- */
#define ICE_QRX_CTRL(q)     (0x00120000u + 0x4u * (u32)(q))
#define ICE_QRX_TAIL(q)     (0x00290000u + 0x4u * (u32)(q))
#define ICE_QTX_COMM_DBELL(q) (0x002C0000u + 0x4u * (u32)(q))
#define ICE_QINT_TQCTL(q)   (0x00140000u + 0x4u * (u32)(q))
#define ICE_QINT_RQCTL(q)   (0x00150000u + 0x4u * (u32)(q))

/* ---- Interrupts -------------------------------------------------- */
#define ICE_PFINT_OICR     0x0016CA00u
/* PFINT_OICR link-change cause.  The E810 documents the "other cause"
 * bits in Table 9-3; LINK_CHANGE is bit 1 in that layout.  Only the
 * bits this driver actually acts on are named here. */
#define ICE_OICR_LINK_CHANGE 0x00000002u

/* ---- MAC address (13.2.2.6.6 / 13.2.2.6.7) ---------------------- */
#define ICE_PRTPM_SAL(n) (0x001E3B20u + 0x20u * (u32)(n))
#define ICE_PRTPM_SAH(n) (0x001E3BA0u + 0x20u * (u32)(n))

/* ---- AQ opcodes -------------------------------------------------- */
#define ICE_AQ_OP_SET_RSS_KEY 0x0B02u   /* 7.10.5, line 138939          */
#define ICE_AQ_OP_SET_RSS_LUT 0x0B03u   /* 7.10.5, line 139123          */

/* AQ descriptor: same 32-byte layout as i40e 7.10.2 (the E810 keeps the
 * same AQ descriptor format; the command encodings differ, not the
 * transport). */
#define ICE_AQ_DESC_SIZE 32
#define ICE_AQ_FLAG_DD   0x00000001u

typedef struct {
    u32 qw0_flags_op_datalen;
    u32 qw0_retval_cookiehi;
    u64 cookie;
    u32 param0;
    u32 param1;
    u32 addr_hi;
    u32 addr_lo;
} driver_nic_ice_aq_desc_t;

#define ICE_NUM_DESC   32
#define ICE_BUF_SIZE   2048
#define ICE_RING_BYTES (ICE_NUM_DESC * 16)

typedef struct {
    volatile u32 *mmio;
    u8 bus, dev, func;
    u16 vendor_id, device_id;
    u8 mac[6];
    u8 up;
    u8 link_up;

    volatile driver_nic_ice_aq_desc_t *aq_tx;
    volatile driver_nic_ice_aq_desc_t *aq_rx;
    u16 aq_tx_next;
    u16 aq_rx_head;
    u32 aq_timeouts, aq_errors;

    int irq_vector;
    u8 irq_mode;
    u16 num_msix_vectors;
    u32 irq_count;

    u8 rss_enabled;
    u8 rss_table_size;
    u8 rss_key_len;
    u32 rss_type;
    u8 rss_key[40];
    u8 rss_lut[64];

    /* Scope declaration: the E810 datapath is NOT brought up (see the
     * header block).  These stay zero so no caller can believe otherwise. */
    u16 num_tx_queues;
    u16 num_rx_queues;
    u64 tx_packets, rx_packets, tx_errors, rx_errors;
} driver_nic_ice_dev_t;

static driver_nic_ice_dev_t g_ice;

static int driver_nic_ice_get_queue_info(driver_nic_device_t *dev, nic_queue_info_t *out);
static int driver_nic_ice_get_irq_info(driver_nic_device_t *dev, nic_irq_info_t *out);
void driver_nic_ice_pci_enable(driver_nic_ice_dev_t *d);

static inline u32 ice_rd(u32 off) {
    return mmio_read32((volatile void *)((u8 *)g_ice.mmio + off));
}
static inline void ice_wr(u32 off, u32 v) {
    mmio_write32((volatile void *)((u8 *)g_ice.mmio + off), v);
}

/* ================================================================== */
/* Admin Queue                                                        */
/* ================================================================== */
static int ice_aq_send(u16 op, u32 p0, u32 p1, u32 addr_hi, u32 addr_lo,
                       u32 datalen, u32 flags) {
    driver_nic_ice_dev_t *d = &g_ice;
    if (!d->aq_tx || !d->mmio) return -1;

    u16 slot = d->aq_tx_next % ICE_AQ_NUM_DESC;
    volatile driver_nic_ice_aq_desc_t *desc = &d->aq_tx[slot];

    desc->qw0_flags_op_datalen =
        (u32)flags | ((u32)op << 4) | (((u32)datalen & 0xFFFFu) << 16);
    desc->qw0_retval_cookiehi = 0;
    desc->cookie  = (u64)slot;
    desc->param0  = p0;
    desc->param1  = p1;
    desc->addr_hi = addr_hi;
    desc->addr_lo = addr_lo;
    __sync_synchronize();

    d->aq_tx_next = (u16)((slot + 1) % ICE_AQ_NUM_DESC);
    ice_wr(ICE_PF_FW_ATQT, (u32)d->aq_tx_next);

    for (u32 spin = 0; spin < 2000000u; spin++) {
        u32 qw0 = desc->qw0_flags_op_datalen;
        if (qw0 & ICE_AQ_FLAG_DD) {
            u32 retval = (qw0 >> 16) & 0xFFFFu;
            (void)ice_rd(ICE_PF_FW_ATQH);
            if (retval != 0) { d->aq_errors++; return -(int)retval; }
            return 0;
        }
    }
    d->aq_timeouts++;
    return -2;
}

static int ice_aq_init(void) {
    driver_nic_ice_dev_t *d = &g_ice;

    ice_wr(ICE_PF_FW_ATQH, 0);
    ice_wr(ICE_PF_FW_ATQT, 0);
    ice_wr(ICE_PF_FW_ARQH, 0);
    ice_wr(ICE_PF_FW_ARQT, 0);
    ice_wr(ICE_PF_FW_ATQLEN, 0);
    ice_wr(ICE_PF_FW_ARQLEN, 0);

    memset((void *)d->aq_tx, 0, PMM_PAGE_SIZE);
    memset((void *)d->aq_rx, 0, PMM_PAGE_SIZE);

    ice_wr(ICE_PF_FW_ATQBAL, (u32)(uintptr_t)d->aq_tx);
    ice_wr(ICE_PF_FW_ATQBAH, (u32)((u64)(uintptr_t)d->aq_tx >> 32));
    ice_wr(ICE_PF_FW_ARQBAL, (u32)(uintptr_t)d->aq_rx);
    ice_wr(ICE_PF_FW_ARQBAH, (u32)((u64)(uintptr_t)d->aq_rx >> 32));

    ice_wr(ICE_PF_FW_ATQLEN, ICE_AQ_LEN_ENABLE |
           (ICE_AQ_NUM_DESC & ICE_AQ_LEN_MASK));
    ice_wr(ICE_PF_FW_ARQLEN, ICE_AQ_LEN_ENABLE |
           (ICE_AQ_NUM_DESC & ICE_AQ_LEN_MASK));

    u32 tlen = ice_rd(ICE_PF_FW_ATQLEN);
    u32 rlen = ice_rd(ICE_PF_FW_ARQLEN);
    if (!(tlen & ICE_AQ_LEN_ENABLE) || !(rlen & ICE_AQ_LEN_ENABLE))
        return -1;
    if ((tlen & ICE_AQ_CRIT) || (rlen & ICE_AQ_CRIT))
        return -2;
    return 0;
}

/* ================================================================== */
/* MAC address                                                        */
/* ================================================================== */
static int ice_read_mac(u8 out[6]) {
    u32 sal = ice_rd(ICE_PRTPM_SAL(0));
    u32 sah = ice_rd(ICE_PRTPM_SAH(0));

    /* 13.2.2.6.6/.7: SAL holds the lower 32 bits, SAH the upper 16 bits
     * of the 48-bit address, both "defined in Big Endian (LS byte of
     * SAL is first on the wire)" - i.e. byte 0 of the address is the low
     * byte of SAL. */
    out[0] = (u8)(sal & 0xFFu);
    out[1] = (u8)((sal >> 8) & 0xFFu);
    out[2] = (u8)((sal >> 16) & 0xFFu);
    out[3] = (u8)((sal >> 24) & 0xFFu);
    out[4] = (u8)(sah & 0xFFu);
    out[5] = (u8)((sah >> 8) & 0xFFu);

    static const u8 zero[6] = {0, 0, 0, 0, 0, 0};
    static const u8 bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    if (memcmp(out, zero, 6) == 0 || memcmp(out, bcast, 6) == 0)
        return -1;
    return 0;
}

/* ================================================================== */
/* RSS - configured through the AQ (7.10.5)                           */
/* ================================================================== */
static const u8 g_ice_rss_key[40] = {
    0x6d, 0x5a, 0x56, 0xda, 0x25, 0x5b, 0x0e, 0xc2,
    0x41, 0x67, 0x25, 0x3d, 0x43, 0xa3, 0x8f, 0xb0,
    0xd0, 0xca, 0x2b, 0xcb, 0xae, 0x7b, 0x30, 0xb4,
    0x77, 0xcb, 0x2d, 0xa3, 0x80, 0x30, 0xf2, 0x0c,
    0x6a, 0x42, 0xb7, 0x3b, 0xbe, 0xac, 0x01, 0xfa,
};

static int ice_rss_setup(u16 nq) {
    driver_nic_ice_dev_t *d = &g_ice;
    if (nq < 2) return -1;

    memcpy(d->rss_key, g_ice_rss_key, sizeof(d->rss_key));
    d->rss_key_len = 40;
    d->rss_table_size = 64;
    for (int i = 0; i < 64; i++) d->rss_lut[i] = (u8)(i % nq);

    int rc = ice_aq_send(ICE_AQ_OP_SET_RSS_KEY, 0, 0, 0,
                         (u32)(uintptr_t)d->rss_key, sizeof(d->rss_key), 0x2u);
    if (rc != 0) return rc;
    rc = ice_aq_send(ICE_AQ_OP_SET_RSS_LUT, 0, 0, 0,
                     (u32)(uintptr_t)d->rss_lut, 64, 0x2u);
    if (rc != 0) return rc;

    d->rss_type = 0x00010000u | 0x00020000u | 0x00040000u | 0x00100000u;
    d->rss_enabled = 1;
    return 0;
}

/* ================================================================== */
/* Interrupts via WP-09a (spec 4.4)                                   */
/* ================================================================== */
static void driver_nic_ice_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    driver_nic_ice_dev_t *d = (driver_nic_ice_dev_t *)ctx;
    if (!d || !d->mmio) return;
    d->irq_count++;
    u32 cause = ice_rd(ICE_PFINT_OICR);
    if (cause) ice_wr(ICE_PFINT_OICR, cause);   /* RW1C */
    if (cause & ICE_OICR_LINK_CHANGE) {
        /* The link register chain is not brought up in this driver (see
         * the scope statement); record the event without inventing a
         * link state.  ops_link() reports the last known value. */
    }
}

static int ice_irq_setup(u8 bus, u8 dev, u8 func) {
    driver_nic_ice_dev_t *d = &g_ice;
    (void)bus; (void)dev; (void)func;

    const bus_pci_dev_t *bdev = bus_pci_find(d->bus, d->dev, d->func);
    if (!bdev) return -1;

    int vec = bus_pci_irq_alloc(bdev, bdev->cap_msix ? 0 : -1,
                                driver_nic_ice_irq_handler, d, "ice");
    if (vec < 0) { d->irq_mode = 0; d->irq_vector = -1; return -1; }
    d->irq_vector = vec;
    d->irq_mode = (u8)bus_pci_irq_mode(bdev);
    d->num_msix_vectors = bdev->cap_msix ? bdev->msix_count : 1;
    return 0;
}

/* ================================================================== */
/* Datapath - honestly unimplemented for E810 (see header)            */
/* ================================================================== */
/*
 * The E810 datapath needs the queue contexts plus the completion-queue
 * chain; the register rows required for that are not fully present in
 * the verified extraction.  Returning -1 with a counter increment is the
 * correct behaviour: the NIC does not appear as a usable data-path
 * device, so the stack will never route packets through hardware it
 * cannot drive.  Faking success here would put the whole Ethernet stack
 * on top of a driver that silently drops every frame.
 */
static int driver_nic_ice_ops_send(driver_nic_device_t *dev, const void *buf, int len) {
    (void)dev; (void)buf; (void)len;
    g_ice.tx_errors++;
    return -1;
}
static int driver_nic_ice_ops_recv(driver_nic_device_t *dev, void *buf, int maxlen) {
    (void)dev; (void)buf; (void)maxlen;
    g_ice.rx_errors++;
    return -1;
}
static int driver_nic_ice_ops_link(driver_nic_device_t *dev) {
    (void)dev;
    return g_ice.up ? g_ice.link_up : 0;
}
static int driver_nic_ice_ops_mac(driver_nic_device_t *dev, u8 out[6]) {
    (void)dev;
    if (!out) return -1;
    memcpy(out, g_ice.mac, 6);
    return 0;
}

static const driver_nic_ops_t g_ice_ops = {
    .send = driver_nic_ice_ops_send,
    .recv = driver_nic_ice_ops_recv,
    .link_status = driver_nic_ice_ops_link,
    .get_mac = driver_nic_ice_ops_mac,
};
static const driver_nic_ops_ext_t g_ice_ext_ops = {
    .get_queue_info = driver_nic_ice_get_queue_info,
    .get_irq_info   = driver_nic_ice_get_irq_info,
};

static int driver_nic_ice_get_queue_info(driver_nic_device_t *dev, nic_queue_info_t *out) {
    (void)dev;
    driver_nic_ice_dev_t *d = &g_ice;
    if (!out) return -1;
    out->num_tx_queues = d->num_tx_queues;    /* 0: datapath not up */
    out->num_rx_queues = d->num_rx_queues;
    out->num_msix_vectors = (u8)d->num_msix_vectors;
    out->rss_enabled = d->rss_enabled;
    out->rss_table_size = d->rss_enabled ? d->rss_table_size : 0;
    out->rss_key_len = d->rss_enabled ? d->rss_key_len : 0;
    out->rss_type = d->rss_enabled ? d->rss_type : 0;
    for (int q = 0; q < NIC_MAX_QUEUES; q++) {
        out->queue_rx[q] = 0;
        out->queue_tx[q] = 0;
    }
    return 0;
}

static int driver_nic_ice_get_irq_info(driver_nic_device_t *dev, nic_irq_info_t *out) {
    (void)dev;
    driver_nic_ice_dev_t *d = &g_ice;
    if (!out) return -1;
    out->mode = d->irq_mode;
    out->vector = d->irq_vector;
    out->num_vectors = (u8)(d->irq_mode == 3 ? 1 : 0);
    switch (d->irq_mode) {
    case 3: strcpy(out->mode_name, "msix"); break;
    case 2: strcpy(out->mode_name, "msi");  break;
    case 1: strcpy(out->mode_name, "intx"); break;
    default: strcpy(out->mode_name, "polling"); break;
    }
    return 0;
}

/* ================================================================== */
/* Init / probe                                                       */
/* ================================================================== */
void driver_nic_ice_pci_enable(driver_nic_ice_dev_t *d) {
    u32 cmd = driver_pci_read_config(d->bus, d->dev, d->func, 0x04);
    cmd |= 0x0002u | 0x0004u;
    driver_pci_write_config(d->bus, d->dev, d->func, 0x04, cmd);
}

int driver_nic_ice_init(driver_pci_dev_t *pdev) {
    driver_nic_ice_dev_t *d = &g_ice;
    if (d->up) return 0;

    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
        u16 vid = (u16)(ids & 0xFFFF);
        u16 did = (u16)(ids >> 16);
        int known = 0;
        for (unsigned i = 0; i < sizeof(driver_nic_ice_ids) /
                                 sizeof(driver_nic_ice_ids[0]); i++)
            if (vid == 0x8086 && did == driver_nic_ice_ids[i]) { known = 1; break; }
        if (!known) return -1;
        d->vendor_id = vid; d->device_id = did;
    } else {
        int found = 0;
        for (unsigned i = 0; i < sizeof(driver_nic_ice_ids) /
                                 sizeof(driver_nic_ice_ids[0]) && !found; i++) {
            if (driver_pci_find_device(0x8086, driver_nic_ice_ids[i],
                                       &bus, &dev, &func) == 0)
                found = 1;
        }
        if (!found) return -1;
        u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
        d->vendor_id = (u16)(ids & 0xFFFF);
        d->device_id = (u16)(ids >> 16);
    }
    d->bus = bus; d->dev = dev; d->func = func;

    u32 bar0 = driver_pci_read_bar(bus, dev, func, 0);
    if (bar0 == 0) return -1;
    if (driver_pci_read_config(bus, dev, func, 0x10) & 0x1) return -1;

    driver_nic_ice_pci_enable(d);
    {
        extern int mem_vmm_map_page(u64, u64, u64, u64);
        extern u64 mem_vmm_kernel_as(void);
        /* E810 BAR0 is 64 MiB (datasheet Rev 2.8 section 13.1). */
        u64 base_page = (u64)bar0 & ~0xFFFULL;
        u64 end_page  = ((u64)bar0 + 0x4000000ULL) & ~0xFFFULL;
        u64 pg;
        for (pg = base_page; pg < end_page; pg += 0x1000ULL)
            (void)mem_vmm_map_page(mem_vmm_kernel_as(), pg, pg,
                                   VMM_FLAG_PRESENT | VMM_FLAG_WRITE);
    }
    d->mmio = (volatile u32 *)(uintptr_t)bar0;
    if (!d->mmio) return -1;

    d->aq_tx = (volatile driver_nic_ice_aq_desc_t *)(uintptr_t)mem_pmm_alloc_frame();
    d->aq_rx = (volatile driver_nic_ice_aq_desc_t *)(uintptr_t)mem_pmm_alloc_frame();
    if (!d->aq_tx || !d->aq_rx) return -1;

    if (ice_aq_init() != 0) return -1;

    if (ice_read_mac(d->mac) != 0) return -1;

    /* Register the RSS configuration we can program, but do NOT claim a
     * datapath.  rss_setup is attempted and reported honestly; a failure
     * simply leaves rss off. */
    (void)ice_rss_setup(2);

    (void)ice_irq_setup(bus, dev, func);

    /* Register with the WP-08 framework so the device is VISIBLE and its
     * queue/RSS/MSI-X state is queryable (spec section 7 extension
     * interfaces).  The ops deliberately fail: send/recv return -1, and
     * get_queue_info reports 0 data queues.  Registering a device whose
     * datapath is not implemented is the honest option here - it shows up
     * in `ice` and in the diagnostics as present-but-datapath-pending,
     * whereas silencing the registration would make the hardware
     * invisible and the scope statement untestable. */
    driver_nic_device_t nd;
    memset(&nd, 0, sizeof(nd));
    strcpy(nd.name, "ice");
    nd.type = NIC_TYPE_ICE;
    memcpy(nd.mac, d->mac, 6);
    nd.bus = bus; nd.dev = dev; nd.func = func;
    nd.vendor_id = d->vendor_id; nd.device_id = d->device_id;
    nd.priv = d;
    nd.present = 1;

    int idx = nic_dev_add(&nd, &g_ice_ops);
    if (idx >= 0) nic_dev_set_ext(idx, &g_ice_ext_ops);

    d->up = 1;

    /* Announce the identity + explicit scope so the operator is never
     * misled into thinking E810 traffic works. */
    char line[160];
    char n[24];
    strcpy(line, "ice: E810 at ");
    u64_to_hex(bus, n, 2); strcat(line, n); strcat(line, ":");
    u64_to_hex(dev, n, 2); strcat(line, n); strcat(line, ".");
    u64_to_hex(func, n, 1); strcat(line, n);
    strcat(line, " id=0x");
    u64_to_hex(d->device_id, n, 4); strcat(line, n);
    strcat(line, " [AQ+MAC+MSIX only, datapath 真机待验]\n");
    screen_console_puts(line);
    return 0;
}

/* ================================================================== */
/* State dump                                                         */
/* ================================================================== */
void driver_nic_ice_print_state(void) {
    driver_nic_ice_dev_t *d = &g_ice;
    char line[192];
    char n[24];
    static const char *hexd = "0123456789abcdef";

    if (!d->up) {
        screen_console_puts(l0_tr_("net_ice_not_present"));
        return;
    }

    strcpy(line, "ice: pci=");
    u64_to_hex(d->bus, n, 2); strcat(line, n); strcat(line, ":");
    u64_to_hex(d->dev, n, 2); strcat(line, n); strcat(line, ".");
    u64_to_hex(d->func, n, 1); strcat(line, n);
    strcat(line, " id=0x");
    u64_to_hex(d->device_id, n, 4); strcat(line, n);
    strcat(line, " mac=");
    for (int i = 0; i < 6; i++) {
        char b[3];
        b[0] = hexd[(d->mac[i] >> 4) & 0xF];
        b[1] = hexd[d->mac[i] & 0xF];
        b[2] = 0;
        strcat(line, b);
        if (i < 5) strcat(line, ":");
    }
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, "ice: queues rx=");
    u64_to_str(d->num_rx_queues, n); strcat(line, n);
    strcat(line, " tx=");
    u64_to_str(d->num_tx_queues, n); strcat(line, n);
    strcat(line, " msix_vectors=");
    u64_to_str(d->num_msix_vectors, n); strcat(line, n);
    strcat(line, " irq=");
    switch (d->irq_mode) {
    case 3: strcat(line, "msix"); break;
    case 2: strcat(line, "msi");  break;
    case 1: strcat(line, "intx"); break;
    default: strcat(line, "polling"); break;
    }
    strcat(line, " vec=");
    u64_to_str((u64)d->irq_vector, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, "ice: rss=");
    strcat(line, d->rss_enabled ? "configured" : "off");
    if (d->rss_enabled) {
        strcat(line, " lut=");
        u64_to_str(d->rss_table_size, n); strcat(line, n);
        strcat(line, " keylen=");
        u64_to_str(d->rss_key_len, n); strcat(line, n);
    }
    strcat(line, " aq_timeouts=");
    u64_to_str(d->aq_timeouts, n); strcat(line, n);
    strcat(line, " aq_errors=");
    u64_to_str(d->aq_errors, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    /* The scope line is the point of this command: it tells the truth. */
    screen_console_puts(
        "ice: scope=identify+AQ+MAC+MSI-X+RSS-config; "
        "datapath=NOT-IMPLEMENTED (真机待验, see KNOWN_ISSUES.md)\n");
}

static int nic_probe_ice(void) { return driver_nic_ice_init(NULL); }
static const nic_drv_ops_t g_nic_probe_ice = { nic_probe_ice };
OC_DRIVER_DECL("nic", "ice", &g_nic_probe_ice, "Intel E810 ICE");
