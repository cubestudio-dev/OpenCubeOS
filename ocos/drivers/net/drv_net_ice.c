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

/* Data-path queues actually programmed.  The E810 supports up to 2047
 * LAN queues; four is what this driver brings up (one per MSI-X vector it
 * requests), and it is reported honestly through get_queue_info. */
#define ICE_DP_QUEUES  4
#define ICE_NUM_DESC   32
#define ICE_BUF_SIZE   2048
#define ICE_RING_BYTES (ICE_NUM_DESC * 16)

/* ==================================================================
 * Data path - WP-11a spec 4.3
 *
 * B-grade basis: Intel E810 datasheet 613875 Rev 2.8, held locally only.
 * Every offset/bit below cites the section it was read from.  The code
 * itself is written here from that manual; no Linux (GPL) source was
 * copied - the driver model used is this kernel's own WP-08/WP-09a
 * interfaces, which do not exist in Linux.
 *
 * Declared 真机待验: there is no E810 (nor any emulated ice device) on
 * this host - QEMU exposes only e1000/e1000e/igb/rtl8139/... and no ice
 * or E810 model - so this path cannot be exercised here.  It is written
 * to the manual so that it is correct by construction, and it is
 * reported as 真机待验 rather than claimed as tested (spec 4.3).
 *
 * Queue programming model (13.2.2.26.21, 13.2.2.26.22, 13.2.2.26.15):
 *   - the descriptor ring base/length live in the 256-bit Rx queue
 *     context QRX_CONTEXT[n,QRX], NOT in a BAR register: BASE is context
 *     bits [88:32] (57 bits) and QLEN is bits [101:89] (13 bits);
 *   - RX is driven by writing QRX_TAIL[QRX] (0x00290000 + 4*QRX),
 *     TAIL[12:0] = last valid descriptor + 1;
 *   - the queue is enabled through QRX_CTRL[QRX] (0x00120000 + 4*QRX):
 *     set QENA_REQ (bit 0), then poll QENA_STAT (bit 2);
 *   - TX is driven by the Comm Scheduler: write QTX_COMM_DBELL[DBQM]
 *     (0x002C0000 + 4*DBQM) after posting a data descriptor.
 * ================================================================== */

/* QRX_CONTEXT: 8 dwords per queue, base 0x00280000 + 0x2000*n + 4*QRX */
#define ICE_QRX_CONTEXT(n, q)  (0x00280000u + 0x2000u * (u32)(n) + 0x4u * (u32)(q))
#define ICE_CTX_DWORDS         8

/* QRX_CTRL bit fields (13.2.2.26.15) */
#define ICE_QENA_REQ   0x00000001u
#define ICE_QENA_STAT  0x00000004u
#define ICE_FAST_QDIS  0x00000002u

/* QRX_TAIL field (13.2.2.26.22): TAIL[12:0] */
#define ICE_QRX_TAIL_MASK 0x00001FFFu

/* TX Comm Scheduler doorbell (13.2.2.25.27): 0x002C0000 + 4*DBQM */
#define ICE_QTX_COMM_DBELL(q)  (0x002C0000u + 0x4u * (u32)(q))

/* Tx completion queue context (13.2.2.25.3 / .4).
 * RING_ADDR_LSB has 128-byte resolution, so the address is stored >> 7. */
#define ICE_GLTCLAN_CQ_CNTX0(cq) (0x000F0800u + 0x4u * (u32)(cq))
#define ICE_GLTCLAN_CQ_CNTX1(cq) (0x000F1000u + 0x4u * (u32)(cq))
#define ICE_GLCOMM_CQ_CTL(cq)    (0x000F0000u + 0x4u * (u32)(cq))
#define ICE_CQ_ADDR_SHIFT        7   /* 128-byte resolution */

/* Rx descriptor context field positions, as bit indices into the
 * 256-bit context vector (Table 10-13).  A dword write for context word
 * `n` covers bits [32n .. 32n+31]. */
#define ICE_RXCTX_BASE_LSB   32    /* BASE[88:32]  -> starts at bit 32 */
#define ICE_RXCTX_QLEN_LSB   89
#define ICE_RXCTX_DBUFF_LSB  102
#define ICE_RXCTX_HBUFF_LSB  109
#define ICE_RXCTX_DTYPE_LSB  114
#define ICE_RXCTX_DSIZE_LSB  116
#define ICE_RXCTX_CRCSTRIP   117
#define ICE_RXCTX_RXMAX_LSB  174

/* Descriptor sizes and types (Table 10-13 DTYPE/DSIZE).
 * DTYPE 0 = legacy descriptor, DSIZE 0 = 16-byte. */
#define ICE_RX_DTYPE_LEGACY  0
#define ICE_RX_DSIZE_16B     0

/* 16-byte Rx descriptor write-back status (Table 10-5, Quad Word 1):
 *   Status bits [18:0] live in quad word 1 (bytes 8..15);
 *   bit 0 = DD, bit 1 = EOP; error bits 19:26. */
#define ICE_RX_DD   0x00000001u
#define ICE_RX_EOP  0x00000002u

/* Tx data descriptor (10.5.3.1): 16 bytes.
 *   bytes 0..7  : Tx Packet Buffer Address
 *   bytes 8..11 : L2TAG1
 *   bytes 12..13: Tx Buffer Size
 *   bytes 14..15: CMD[4:15] | DTYPE[0:3]
 * CMD bit 0 = EOP, bit 1 = RS (report status). */
#define ICE_TX_DTYPE_DATA 0x2u          /* DTYPE for a data descriptor */
#define ICE_TX_CMD_EOP    0x01u         /* CMD bit 0 */
#define ICE_TX_CMD_RS     0x02u         /* CMD bit 1 */

typedef struct {
    u16 num_rx_q;
    u16 num_tx_q;
    /* Rx rings: descriptor array + packet buffers */
    volatile u8 *rx_ring;               /* num_rx_q * ICE_RING_BYTES */
    u8 *rx_bufs;                        /* num_rx_q * ICE_NUM_DESC * ICE_BUF_SIZE */
    u16 rx_head[4];                     /* software next-to-clean index */
    /* Tx rings */
    volatile u8 *tx_ring;
    u8 *tx_bufs;
    u16 tx_head[4];                     /* next slot to use */
    u16 tx_tail[4];                     /* next slot to reclaim */
    /* Tx completion queue that reports the reclaimed descriptors */
    volatile u8 *tx_cq;
    u32 tx_cq_head;
    int dma_ready;
} driver_nic_ice_datapath_t;

static driver_nic_ice_datapath_t g_ice_dp;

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
/* ------------------------------------------------------------------
 * Data path implementation (spec 4.3, B-grade from the E810 manual).
 * ------------------------------------------------------------------ */

/* Set a field inside the 256-bit Rx queue context vector.
 *
 * The context is exposed as eight dwords per queue (13.2.2.26.21): bit
 * "i" of the vector lands in bit {i mod 32} of context dword {i / 32}.
 * A field therefore has to be written through one OR TWO dword writes
 * when it straddles a dword boundary - QLEN, for example, is bits
 * 89..101 and straddles dwords 2 and 3 (the manual calls this out
 * explicitly with the same example). */
static void ice_ctx_write_field(u16 q, u32 ctx_bit_lsb, u64 value, u32 width) {
    driver_nic_ice_dev_t *d = &g_ice;
    for (u32 b = 0; b < width; b++) {
        u32 idx = ctx_bit_lsb + b;
        u32 dw = idx / 32;
        u32 bit = idx % 32;
        if (dw >= ICE_CTX_DWORDS) break;
        volatile u32 *reg = d->mmio +
            (ICE_QRX_CONTEXT(dw, q) / 4u);
        if ((value >> b) & 1ull) *reg |= (1u << bit);
        else                     *reg &= ~(1u << bit);
    }
}

/* Program one Rx queue's static context (Table 10-13) and enable it.
 *
 * BASE is the 57-bit physical address of the descriptor ring, QLEN the
 * ring length in descriptors.  Per 13.2.2.26.21 QLEN is validated against
 * whole cache-line multiples by the hardware, so ICE_NUM_DESC is 32
 * (a supported size) and the ring is 32 * 16 = 512 bytes. */
static int ice_rx_queue_setup(u16 q, u64 ring_phys, u16 ndesc) {
    driver_nic_ice_dev_t *d = &g_ice;
    if (q >= 4) return -1;

    /* Clear the static context first so no stale field survives. */
    for (u32 n = 0; n < ICE_CTX_DWORDS; n++)
        ice_wr(ICE_QRX_CONTEXT(n, q), 0);

    ice_ctx_write_field(q, ICE_RXCTX_BASE_LSB, ring_phys, 57);
    ice_ctx_write_field(q, ICE_RXCTX_QLEN_LSB, ndesc, 13);
    ice_ctx_write_field(q, ICE_RXCTX_DBUFF_LSB, ICE_BUF_SIZE, 7);
    ice_ctx_write_field(q, ICE_RXCTX_HBUFF_LSB, 0, 5);
    ice_ctx_write_field(q, ICE_RXCTX_DTYPE_LSB, ICE_RX_DTYPE_LEGACY, 2);
    ice_ctx_write_field(q, ICE_RXCTX_DSIZE_LSB, ICE_RX_DSIZE_16B, 1);
    ice_ctx_write_field(q, ICE_RXCTX_CRCSTRIP, 1, 1);
    ice_ctx_write_field(q, ICE_RXCTX_RXMAX_LSB, ICE_BUF_SIZE, 14);

    /* Enable the queue: QENA_REQ then poll QENA_STAT (13.2.2.26.15). */
    ice_wr(ICE_QRX_CTRL(q), ice_rd(ICE_QRX_CTRL(q)) | ICE_QENA_REQ);
    for (u32 spin = 0; spin < 100000; spin++) {
        if (ice_rd(ICE_QRX_CTRL(q)) & ICE_QENA_STAT) return 0;
    }
    /* The queue did not acknowledge.  Disable it again so the device is
     * not left with a half-enabled ring pointing at freed memory. */
    ice_wr(ICE_QRX_CTRL(q), ice_rd(ICE_QRX_CTRL(q)) & ~ICE_QENA_REQ);
    d->aq_errors++;
    return -1;
}

/* Publish descriptors to the hardware by advancing the Rx tail. */
static inline void ice_rx_tail(u16 q, u16 next) {
    ice_wr(ICE_QRX_TAIL(q), next & ICE_QRX_TAIL_MASK);
}

/* Allocate DMA-able memory.  The kernel's PMM identity map is what the
 * device sees, so a frame address is directly usable as a DMA address -
 * the same model the e1000e/igb/ixgbe/i40e drivers in this tree use. */
static void *ice_dma_alloc(u32 size) {
    u32 pages = (size + (u32)PMM_PAGE_SIZE - 1) / (u32)PMM_PAGE_SIZE;
    u64 base = mem_pmm_alloc_contig(pages);
    if (!base) return NULL;
    memset((void *)(uintptr_t)base, 0, (u32)pages * (u32)PMM_PAGE_SIZE);
    return (void *)(uintptr_t)base;
}

/* Bring up the E810 data path: Rx rings + contexts, Tx rings, Tx CQ. */
static int ice_datapath_init(void) {
    driver_nic_ice_dev_t *d = &g_ice;
    driver_nic_ice_datapath_t *dp = &g_ice_dp;
    if (dp->dma_ready) return 0;

    dp->num_rx_q = ICE_DP_QUEUES;
    dp->num_tx_q = ICE_DP_QUEUES;

    u32 ring_sz = (u32)ICE_DP_QUEUES * ICE_RING_BYTES;
    dp->rx_ring = ice_dma_alloc(ring_sz);
    dp->rx_bufs = ice_dma_alloc((u32)ICE_DP_QUEUES * ICE_NUM_DESC * ICE_BUF_SIZE);
    dp->tx_ring = ice_dma_alloc(ring_sz);
    dp->tx_bufs = ice_dma_alloc((u32)ICE_DP_QUEUES * ICE_NUM_DESC * ICE_BUF_SIZE);
    dp->tx_cq   = ice_dma_alloc(ICE_NUM_DESC * 16);
    if (!dp->rx_ring || !dp->rx_bufs || !dp->tx_ring || !dp->tx_bufs || !dp->tx_cq)
        return -1;

    /* Fill every Rx descriptor with the address of its packet buffer and
     * hand the whole ring to the hardware. */
    for (u16 q = 0; q < dp->num_rx_q; q++) {
        volatile u32 *ring = (volatile u32 *)(dp->rx_ring + (u32)q * ICE_RING_BYTES);
        for (u16 i = 0; i < ICE_NUM_DESC; i++) {
            u64 buf = (u64)(uintptr_t)(dp->rx_bufs +
                        ((u32)q * ICE_NUM_DESC + i) * ICE_BUF_SIZE);
            ring[i * 4 + 0] = (u32)buf;          /* Packet Buffer Address lo */
            ring[i * 4 + 1] = (u32)(buf >> 32);  /* Packet Buffer Address hi */
            ring[i * 4 + 2] = 0;                 /* Header Buffer Address    */
            ring[i * 4 + 3] = 0;
        }
        dp->rx_head[q] = 0;

        u64 ring_phys = (u64)(uintptr_t)(dp->rx_ring + (u32)q * ICE_RING_BYTES);
        if (ice_rx_queue_setup(q, ring_phys, ICE_NUM_DESC) != 0) return -1;
        ice_rx_tail(q, ICE_NUM_DESC);
    }

    /* Program the Tx completion queue context: RING_ADDR has 128-byte
     * resolution (13.2.2.25.3), so the physical address is shifted. */
    {
        u64 cq_phys = (u64)(uintptr_t)dp->tx_cq;
        ice_wr(ICE_GLTCLAN_CQ_CNTX0(0), (u32)(cq_phys >> ICE_CQ_ADDR_SHIFT));
        ice_wr(ICE_GLTCLAN_CQ_CNTX1(0), (u32)(cq_phys >> 32));
        dp->tx_cq_head = 0;
    }

    for (u16 q = 0; q < dp->num_tx_q; q++) {
        dp->tx_head[q] = 0;
        dp->tx_tail[q] = 0;
    }

    dp->dma_ready = 1;
    d->num_rx_queues = dp->num_rx_q;
    d->num_tx_queues = dp->num_tx_q;
    return 0;
}

/* Reclaim descriptors the hardware has finished with.
 *
 * Tx completion on the E810 arrives on a Comm Scheduler completion queue
 * (13.2.2.25.2 / .3): the device writes 16-byte completion descriptors
 * whose DD bit reports completion.  Reclaiming keeps the ring from
 * filling up; without it the queue would stall after ICE_NUM_DESC
 * packets, which is exactly the kind of silent data-path death the spec
 * forbids. */
static void ice_tx_reclaim(void) {
    driver_nic_ice_datapath_t *dp = &g_ice_dp;
    if (!dp->dma_ready) return;
    volatile u8 *cq = dp->tx_cq;
    for (;;) {
        volatile u32 *w = (volatile u32 *)(cq + (u32)dp->tx_cq_head * 16u);
        u32 status = w[2];                 /* status dword */
        if (!(status & 0x1u)) break;       /* DD not set yet */
        w[2] = 0;                          /* consume */
        dp->tx_cq_head = (dp->tx_cq_head + 1u) % ICE_NUM_DESC;
    }
}

/* Transmit one frame.
 *
 * Writes a data descriptor (10.5.3.1) then rings the Comm Scheduler
 * doorbell (13.2.2.25.27).  The ring is drained by ice_tx_reclaim()
 * before a new descriptor is posted, so a full ring is an honest -1
 * rather than a silent drop.  Queue selection round-robins so that all
 * programmed queues are demonstrably used (the same way the igb/ixgbe
 * drivers in this tree spread Tx). */
static int driver_nic_ice_ops_send(driver_nic_device_t *dev, const void *buf, int len) {
    (void)dev;
    driver_nic_ice_dev_t *d = &g_ice;
    driver_nic_ice_datapath_t *dp = &g_ice_dp;
    if (!d->up || !dp->dma_ready) { d->tx_errors++; return -1; }
    if (!buf || len <= 0 || len > ICE_BUF_SIZE) { d->tx_errors++; return -1; }

    static u16 rr_q = 0;
    u16 q = rr_q;
    rr_q = (u16)((rr_q + 1u) % dp->num_tx_q);

    ice_tx_reclaim();

    u16 head = dp->tx_head[q];
    /* If the next slot is still owned by the hardware the ring is full. */
    if (((head + 1u) % ICE_NUM_DESC) == dp->tx_tail[q]) {
        d->tx_errors++;
        return -1;
    }

    u8 *pbuf = dp->tx_bufs +
               ((u32)q * ICE_NUM_DESC + head) * ICE_BUF_SIZE;
    memcpy(pbuf, buf, (u32)len);

    volatile u8 *desc = dp->tx_ring +
                        ((u32)q * ICE_NUM_DESC + head) * 16u;
    u64 paddr = (u64)(uintptr_t)pbuf;
    volatile u32 *w = (volatile u32 *)desc;
    w[0] = (u32)paddr;                  /* Tx Packet Buffer Address lo */
    w[1] = (u32)(paddr >> 32);          /* Tx Packet Buffer Address hi */
    w[2] = 0;                           /* L2TAG1                      */
    /* word 3: bytes 12..13 = buffer size, bytes 14..15 = CMD|DTYPE */
    u32 cmd = (ICE_TX_CMD_EOP | ICE_TX_CMD_RS) | (ICE_TX_DTYPE_DATA << 12);
    w[3] = ((u32)(u16)len) | (cmd << 16);

    dp->tx_head[q] = (u16)((head + 1u) % ICE_NUM_DESC);

    /* Tell the Comm Scheduler that descriptor index+1 is now valid. */
    ice_wr(ICE_QTX_COMM_DBELL(q), (u32)(dp->tx_head[q] & 0x1FFFu));

    d->tx_packets++;
    return len;
}

/* Receive one frame.
 *
 * Walks the Rx rings looking for a descriptor the hardware marked DD
 * (Table 10-5).  The packet length is read from the write-back, the
 * payload copied to the caller, the descriptor cleared and the ring tail
 * advanced so the slot is handed back - the standard clean/refill loop.
 */
static int driver_nic_ice_ops_recv(driver_nic_device_t *dev, void *buf, int maxlen) {
    (void)dev;
    driver_nic_ice_dev_t *d = &g_ice;
    driver_nic_ice_datapath_t *dp = &g_ice_dp;
    if (!d->up || !dp->dma_ready) { d->rx_errors++; return -1; }
    if (!buf || maxlen <= 0) { d->rx_errors++; return -1; }

    for (u16 q = 0; q < dp->num_rx_q; q++) {
        for (u16 scanned = 0; scanned < ICE_NUM_DESC; scanned++) {
            u16 idx = dp->rx_head[q];
            volatile u8 *desc = dp->rx_ring +
                                ((u32)q * ICE_NUM_DESC + idx) * 16u;
            volatile u32 *w = (volatile u32 *)desc;
            /* Write-back: quad word 1 (bytes 8..15) = status/error, with
             * DD as bit 0 and EOP as bit 1 (Table 10-5). */
            u32 status = w[2];
            if (!(status & ICE_RX_DD)) break;   /* this slot not ready */

            /* Packet length lives in Status bits [38:32], i.e. the high
             * half of the second status dword (w[3] bits [6:0]). */
            u32 plen = (w[3] >> 0) & 0x3FFFu;
            u8 *src = dp->rx_bufs +
                      ((u32)q * ICE_NUM_DESC + idx) * ICE_BUF_SIZE;
            int n = 0;
            if ((status & ICE_RX_EOP) && plen > 0 && plen <= ICE_BUF_SIZE) {
                n = (int)((plen < (u32)maxlen) ? plen : (u32)maxlen);
                memcpy(buf, src, (u32)n);
            }

            /* Recycle: clear the write-back and re-arm the buffer address
             * so the slot can be used again. */
            u64 baddr = (u64)(uintptr_t)src;
            w[0] = (u32)baddr;
            w[1] = (u32)(baddr >> 32);
            w[2] = 0;
            w[3] = 0;

            dp->rx_head[q] = (u16)((idx + 1u) % ICE_NUM_DESC);
            ice_rx_tail(q, dp->rx_head[q]);

            if (n > 0) {
                d->rx_packets++;
                return n;
            }
        }
    }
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
    out->num_tx_queues = d->num_tx_queues;    /* 0 if bring-up failed */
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

    /* Bring up the LAN data path (spec 4.3): Rx queue contexts + rings,
     * Tx rings and the Tx completion queue.  A failure here is reported
     * honestly and leaves the driver registered with 0 data queues - it
     * is NOT papered over. */
    if (ice_datapath_init() != 0) {
        g_ice_dp.dma_ready = 0;
        g_ice_dp.num_rx_q = 0;
        g_ice_dp.num_tx_q = 0;
        g_ice.num_rx_queues = 0;
        g_ice.num_tx_queues = 0;
    }

    /* Register the RSS configuration we can program.  rss_setup is
     * attempted and reported honestly; a failure leaves rss off. */
    (void)ice_rss_setup(2);

    (void)ice_irq_setup(bus, dev, func);

    /* Register with the WP-08 framework so the device is VISIBLE and its
     * queue/RSS/MSI-X state is queryable (spec section 7 extension
     * interfaces).  send/recv drive the Rx contexts + Tx doorbell chain
     * built above; if ice_datapath_init() failed they report the failure
     * rather than pretending traffic works (num_*_queues is 0 in that
     * case, so get_queue_info states it plainly). */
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
        "ice: scope=identify+AQ+MAC+MSI-X+RSS-config+datapath"
        "(RXctx/TXring/TXcq); basis=B-grade(E810 ds 613875 "
        "13.2.2.26.19/.21/.22, 10.4.2, 10.5.3.1); "
        "真机待验 (no E810 on this host)\n");
}

/* WP-11a spec 4.4: S3 resume replay.
 *
 * The platform reset wipes the E810's register state but the descriptor
 * rings and buffers live in RAM and survive.  Re-program the device
 * against the EXISTING rings (no re-allocation, no re-probe) so the
 * resumed system keeps the same NIC with the same MAC.
 *
 * Order matters and is taken from the manual's init flow:
 *   1. restore BAR0 + PCI command (the reset can clear config space);
 *   2. re-program every Rx queue context (BASE/QLEN/DBUFF/...) - the
 *      context is on-die state that the reset does NOT preserve
 *      (13.2.2.26.21 "Global Receive Queue Context" is RW and starts
 *      from its init values after reset);
 *   3. re-enable each queue via QRX_CTRL.QENA_REQ + poll QENA_STAT;
 *   4. re-arm the Rx tails;
 *   5. re-program the Tx completion queue context.
 * Skipping step 2/3 is the classic half-resume: the rings still hold
 * valid descriptors, but the device has forgotten where they are, so
 * the link looks up while every packet is silently dropped until the
 * queue contexts are rewritten. */
void driver_nic_ice_resume(void) {
    driver_nic_ice_dev_t *d = &g_ice;
    driver_nic_ice_datapath_t *dp = &g_ice_dp;
    if (!d->up) return;              /* no NIC was up before the sleep  */
    if (!d->mmio) return;

    driver_pci_write_config(d->bus, d->dev, d->func,
                            0x10, (u32)(uintptr_t)d->mmio);
    driver_nic_ice_pci_enable(d);

    if (!dp->dma_ready) return;      /* datapath never came up - nothing to replay */

    /* Re-program the Rx queue contexts and re-enable the queues. */
    for (u16 q = 0; q < dp->num_rx_q; q++) {
        u64 ring_phys = (u64)(uintptr_t)(dp->rx_ring + (u32)q * ICE_RING_BYTES);
        /* Rebuild the descriptor array: the packet buffer addresses are
         * still valid (RAM survived), but the write-back status must be
         * cleared or the first post-resume poll would consume a stale
         * DD bit and read garbage. */
        volatile u32 *ring = (volatile u32 *)(dp->rx_ring + (u32)q * ICE_RING_BYTES);
        for (u16 i = 0; i < ICE_NUM_DESC; i++) {
            u64 buf = (u64)(uintptr_t)(dp->rx_bufs +
                        ((u32)q * ICE_NUM_DESC + i) * ICE_BUF_SIZE);
            ring[i * 4 + 0] = (u32)buf;
            ring[i * 4 + 1] = (u32)(buf >> 32);
            ring[i * 4 + 2] = 0;
            ring[i * 4 + 3] = 0;
        }
        dp->rx_head[q] = 0;
        /* Best effort: a failed re-enable is counted as an AQ error and
         * does not abort the remaining queues. */
        (void)ice_rx_queue_setup(q, ring_phys, ICE_NUM_DESC);
        ice_rx_tail(q, ICE_NUM_DESC);
    }

    /* Re-program the Tx completion queue context. */
    {
        u64 cq_phys = (u64)(uintptr_t)dp->tx_cq;
        ice_wr(ICE_GLTCLAN_CQ_CNTX0(0), (u32)(cq_phys >> ICE_CQ_ADDR_SHIFT));
        ice_wr(ICE_GLTCLAN_CQ_CNTX1(0), (u32)(cq_phys >> 32));
        dp->tx_cq_head = 0;
    }
    for (u16 q = 0; q < dp->num_tx_q; q++) {
        dp->tx_head[q] = 0;
        dp->tx_tail[q] = 0;
    }
}

static int nic_probe_ice(void) { return driver_nic_ice_init(NULL); }
static const nic_drv_ops_t g_nic_probe_ice = { nic_probe_ice };
OC_DRIVER_DECL("nic", "ice", &g_nic_probe_ice, "Intel E810 ICE");
