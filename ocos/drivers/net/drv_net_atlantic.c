/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11c-wired-nics-other
 * File: drivers/net/drv_net_atlantic.c
 * Purpose: Aquantia / Marvell AQC1xx (atlantic): AQC100/107/108/109/111/112
 *          and their S variants, PCI 1D6A:0001 (B0), D100..D109 (B0),
 *          00B1..12B1 / 80B1..92B1 (B1) - chip revision B0/B1 with
 *          firmware 2.x/3.x/4.x, one TX and one RX ring of ring pair 0,
 *          MSI-X vector 0 (or MSI) through the WP-09a bus layer.
 *
 * Basis (B level - no official register manual is public; the A-level
 * search record is in the package verification record):
 *   Linux 6.12.124  drivers/net/ethernet/aquantia/atlantic/
 *     aq_pci_func.c (board table), hw_atl/hw_atl_llh_internal.h (register
 *     map, "r:"), hw_atl/hw_atl_b0.c (init/ring/interrupt sequences, "b:"),
 *     hw_atl/hw_atl_utils.c (reset, mailbox, FW 1.x, "u:"),
 *     hw_atl/hw_atl_utils_fw2x.c (FW 2.x, "f:"), aq_ring.c (RX refill).
 *   Only hardware facts were taken; the implementation is independent and
 *   Apache 2.0 (no GPL text copied).  No firmware file is needed: the
 *   firmware lives in the device flash and is booted by the boot ROM
 *   (hw_atl_utils.c:218-221).
 *
 * Honesty statement (真机待验): no QEMU model, no AQC hardware.  Every
 * hardware interaction is source-verified against the reference only.
 *
 * Capability facts and documented gaps:
 *   - A0 revision boards (revision 1) use a different register block
 *     (hw_atl_a0.c) and are refused; AQC113+ (hw_atl2) is not covered by
 *     the reference files read for this package and is refused too.
 *   - Firmware 1.x (register protocol RPC over MIF) is not implemented;
 *     boards whose flash still carries 1.x are refused with a log line.
 *   - Multi-queue RSS: with MSI-X the driver runs 4 ring pairs (8-TC mode,
 *     2 RSS index bits - HW_ATL_RSS_ENABLED_8TCS_2INDEX_BITS), programs
 *     the 40-byte hash key (Microsoft RSS verification key) and the 64-entry
 *     redirection table (hw_atl_b0_hw_rss_hash_set / hw_atl_b0_hw_rss_set),
 *     spreads TX round-robin over the rings and drains RX round-robin; all
 *     rings share one interrupt vector (the WP-11a pattern).  With MSI,
 *     INTx or polling one ring pair is used.  The RPC-negotiated features
 *     (EEE, PTP, flow control beyond the default) are not implemented.
 *     Registered as 真机待验 gaps in KNOWN_ISSUES.md.
 */
#include "drv_net_api.h"
#include "drv_net_dma.h"
#include "drv_net_wp11c.h"
#include "bus_pci.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_pmm.h"
#include "core_lib_i18n.h"
#include "drv_framework.h"

#define AQ_VENDOR                0x1D6A    /* aq_common.h:19 */
static const u16 aq_ids[] = {        /* aq_pci_func.c:58-94, B0/B1 boards */
    0x0001, 0xD100, 0xD107, 0xD108, 0xD109,
    0x00B1, 0x07B1, 0x08B1, 0x09B1, 0x11B1, 0x12B1,
    0x80B1, 0x87B1, 0x88B1, 0x89B1, 0x91B1, 0x92B1,
};

/* ---- BAR0 register map ("r:" = hw_atl_llh_internal.h, "u:" = hw_atl_utils.c, "f:" = fw2x.c) ---- */
#define AQ_R_GLB_SOFT_RESET      0x0000   /* r:2671 bit 15 */
#define  AQ_GLB_SOFT_RST         (1u << 15)
#define AQ_R_CHIP_REVISION       0x001C   /* r:96 (low nibble) */
#define AQ_R_MPI_FW_VERSION      0x0018   /* u:30 */
#define AQ_R_MIF_CMD             0x0200   /* u:22 */
#define AQ_R_MIF_ADDR            0x0208   /* u:23 */
#define AQ_R_MIF_VAL             0x020C   /* u:24 */
#define AQ_R_ISR                 0x2000   /* r:99 */
#define AQ_R_ISR_STATUS_CLEAR    0x2050   /* r:106 */
#define AQ_R_ISR_MASK_SET        0x2060   /* r:109 */
#define AQ_R_ISR_MASK_CLEAR      0x2070   /* r:112 */
#define AQ_R_ISR_AUTO_MASK       0x2090   /* r:115 */
#define AQ_R_RING_MAP(r)         (0x2100 + ((r) >> 1) * 4)  /* r:450 (llh.c:214-292) */
#define AQ_R_GEN_IRQ_MAP(i)      (0x2180 + (i) * 4)        /* r:450 */
#define AQ_R_ITR_GLOBAL_CTL      0x2300   /* r:463 */
#define AQ_R_SEM(i)              (0x03A0 + (i) * 4)        /* r:45-49; MDIO 0, RAM 2, RESET1 3, RESET2 4 (r:2873-2876) */
#define AQ_R_RPC_ADDR            0x0334   /* f:24 */
#define AQ_R_FW_MBOX             0x0360   /* f:24 */
#define AQ_R_FW_EFUSE            0x0364   /* f:24 */
#define AQ_R_FW_CONTROL          0x0368   /* f:25 */
#define AQ_R_FW_CONTROL2         0x036C   /* f:25 */
#define AQ_R_FW_STATE            0x0370   /* f:25 */
#define AQ_R_BOOT_EXIT_CODE      0x0388   /* u:95 (0x388) */
#define AQ_R_RX_RESET_DIS        0x5000   /* r:1524 */
#define AQ_R_TX_RESET_DIS        0x7000   /* r:2533 */
#define AQ_R_RX_DESC_CACHE_INV   0x5A00   /* r:340 */
#define AQ_R_RX_DESC_CACHE_STAT  0x5A10   /* r:358 */
#define AQ_R_RX_FILTER_L2_LSB(idx) (0x5110 + (idx) * 8)   /* b:536-559, r:866 */
#define AQ_R_RX_FILTER_L2_MSB(idx) (0x5114 + (idx) * 8)
#define AQ_R_RX_FILTER_BC        0x5100   /* r:742-784 */
#define AQ_R_RX_MCST_MASK        0x5270   /* r:515 */
#define AQ_R_RX_MCST_FLT(idx)    (0x5250 + (idx) * 4)    /* r:522 */
#define AQ_R_RX_VLAN_CTRL        0x5280   /* r:1065-1107 */
#define AQ_R_RX_VLAN_TPIDS       0x5284   /* r:1029-1047 */
#define AQ_R_RX_RSS_CTRL1        0x54C0   /* r:528 */
#define AQ_R_RX_RSS_KEY_CTL      0x54D0   /* r:903-930: ADDR bits 4:0, WR_EN bit 5 */
#define AQ_R_RX_RSS_KEY_DATA     0x54D4   /* r:921 */
#define AQ_R_RX_RSS_REDIR_CTL    0x54E0   /* r: RSS_REDIR_ADDR bits 3:0, WR_EN bit 4 */
#define AQ_R_RX_RSS_REDIR_DATA   0x54E4
#define AQ_RSS_ENABLED_8TCS      0xA2222222u   /* HW_ATL_RSS_ENABLED_8TCS_2INDEX_BITS (b0_i.h:155) */
#define AQ_RSS_REDIR_ENTRIES     64            /* HW_ATL_B0_RSS_REDIRECTION_MAX (b0_i.h:73), 3 bits each */
#define AQ_RSS_KEY_LEN           40            /* AQ_CFG_RSS_HASHKEY_SIZE: 10 dwords */
#define AQ_MAX_QUEUES            4             /* 2 RSS index bits -> 4 ring pairs (8-TC mode) */
#define AQ_R_RX_RING_BASE_LO(d)  (0x5B00 + (d) * 0x20)  /* r:477 */
#define AQ_R_RX_RING_BASE_HI(d)  (0x5B04 + (d) * 0x20)  /* r:485 */
#define AQ_R_RX_RING_CTL(d)      (0x5B08 + (d) * 0x20)  /* r:227-328: EN bit 31, LEN bits 12:3 */
#define AQ_R_RX_RING_HEAD(d)     (0x5B0C + (d) * 0x20)  /* r:286 */
#define AQ_R_RX_RING_TAIL(d)     (0x5B10 + (d) * 0x20)  /* r:501 */
#define AQ_R_RX_RING_BUFSZ(d)    (0x5B18 + (d) * 0x20)  /* r:188: data size bits 4:0 (x1024) */
#define AQ_R_RX_BUF_CTRL         0x5700   /* r:630 (EN bit 0), r:612 (TC mode bit 8), r:686 (FC mode bits 5:4) */
#define AQ_R_TX_RING_BASE_LO(d)  (0x7C00 + (d) * 0x40)  /* r:559 */
#define AQ_R_TX_RING_BASE_HI(d)  (0x7C04 + (d) * 0x40)  /* r:2705 */
#define AQ_R_TX_RING_CTL(d)      (0x7C08 + (d) * 0x40)  /* r:1635-1714: EN bit 31, LEN bits 12:3 */
#define AQ_R_TX_RING_HEAD(d)     (0x7C0C + (d) * 0x40)  /* r:1654 */
#define AQ_R_TX_RING_TAIL(d)     (0x7C10 + (d) * 0x40)  /* r:567 */
#define AQ_R_TX_BUF_CTRL         0x7900   /* r:2114 (EN bit 0), r:2078 (TC mode bit 8) */
#define AQ_R_TX_DMA_TOTAL_REQ    0x7B20   /* r:2709 */
#define AQ_R_TX_INT_DESC_WRB     0x7B40   /* r:1689 (bit 1) */
#define AQ_R_RX_INT_DESC_WRB     0x5A30   /* r:377 (bit 2) */
#define AQ_R_LSO_TCP_FIRST_MID   0x7820   /* r:1727, r:2060 */
#define AQ_R_LSO_TCP_LAST        0x7824   /* r:1745 */
#define AQ_R_TX_PATH_SCP_INS     0x7900   /* r:2225 */
#define AQ_R_PCI_REG_CONTROL6    0x1014   /* r:2738 */
#define AQ_R_MAC_PHY_CONTROL     0x4000   /* u:43-44 */
#define AQ_R_TX_REG_RESET_DIS    0x7000   /* r:2533 */
#define AQ_R_RX_REG_RESET_DIS    0x5000   /* r:1524 */
#define AQ_R_SPI_CTRL            0x053C   /* u:184-185 (bit 4) */
#define AQ_R_PCIE_REG_CTRL       0x0404   /* u:100 (MAC kickstart) */
#define AQ_R_PCIE_MSI_FIX        0x32A8   /* u:112 */
#define AQ_R_RX_TX_DMA_DBG       0x0520   /* u:113 */

/* firmware control values ("f:", "u:") */
#define AQ_FW_RATE_100M          0x020
#define AQ_FW_RATE_1G            0x100
#define AQ_FW_RATE_2G5           0x200
#define AQ_FW_RATE_5G            0x400
#define AQ_FW_RATE_10G           0x800
#define AQ_FW_RATE_ALL           (AQ_FW_RATE_100M | AQ_FW_RATE_1G | AQ_FW_RATE_2G5 | AQ_FW_RATE_5G | AQ_FW_RATE_10G)
#define AQ_FW_CTRL2_LINK_DROP    (1u << 22) /* f:221-245 */
#define AQ_FW_CTRL2_PAUSE        (1u << 3)  /* hw_atl_utils.h:473 */
#define AQ_FW_CTRL2_ASYM_PAUSE   (1u << 4)  /* hw_atl_utils.h:474 */
#define AQ_MIF_CMD_READ          0x00008000u /* u:330 */
#define AQ_MIF_BUSY              (1u << 8)   /* u:332-340 */

/* descriptors (hw_atl_utils.h:18-46) */
typedef struct { u64 buf_addr; u32 ctl; u32 ctl2; } aq_tx_desc_t;   /* TXD */
typedef struct { u64 buf_addr; u64 hdr_addr; } aq_rx_desc_t;        /* before completion */
typedef struct {                                              /* write-back (rxd_wb) */
    u32 type;
    u32 rss_hash;
    u32 status_len;              /* status 15:0, pkt_len 31:16 */
    u32 next_vlan;               /* next_desc_ptr 15:0, vlan 31:16 */
} aq_rx_wb_t;
#define AQ_TXD_TYPE_TXD           (1u << 0)   /* b0_i.h:44 */
#define AQ_TXD_DD                 (1u << 20)
#define AQ_TXD_EOP                (1u << 21)
#define AQ_TXD_WB                 (1u << 27)
#define AQ_TXD_LEN_MASK           0x000FFFF0u /* b0_i.h:46 */
#define AQ_CTL2_PAYLEN_SHIFT      14         /* b0_i.h:38-40 */
#define AQ_RXD_DD                 (1u << 0)   /* b:918 */
#define AQ_RXD_EOP                (1u << 1)   /* b:977 */
#define AQ_RXD_ERR_MAC            0x4        /* b0_i.h:127-131 rx_stat bit 2 */
#define AQ_RX_FRAME_MAX           2048       /* AQ_CFG_RX_FRAME_MAX (aq_cfg.h:34) */
#define AQ_RING_LEN               512        /* descriptor count (power of two; <= rxds_max 8184) */

/* =====================================================================
 * Device state
 * ===================================================================== */
typedef struct {
    volatile u8 *mmio;
    u8   bus, dev, func;
    int  up;
    u8   mac[6];
    u16 device_id;
    u32 fw_version;
    int  link_up, link_mbps;

    drv_net_dma_t dma;
    u8   nq;                                   /* ring pairs in use: 4 with MSI-X (RSS), else 1 */
    aq_tx_desc_t *tx_ring[AQ_MAX_QUEUES];
    aq_rx_desc_t *rx_ring[AQ_MAX_QUEUES];
    u8 **rx_buf[AQ_MAX_QUEUES];
    u8  *tx_bounce[AQ_MAX_QUEUES];             /* one bounce buffer per TX ring: send() waits for completion */
    u16 tx_tail[AQ_MAX_QUEUES], tx_head[AQ_MAX_QUEUES], rx_tail[AQ_MAX_QUEUES], rx_head[AQ_MAX_QUEUES];
    u64 q_tx[AQ_MAX_QUEUES], q_rx[AQ_MAX_QUEUES];
    u8  tx_next, rx_next;                     /* round-robin cursors */
    u8  rss_key[AQ_RSS_KEY_LEN];
    u8  reta[AQ_RSS_REDIR_ENTRIES];
    u8  rss_enabled;

    u8   irq_mode, irq_vector;
    u16  num_msix_vectors;
    u32  irq_rx, irq_tx, irq_other;
    u64  tx_packets, rx_packets, rx_dropped, tx_errors;
} aq_dev_t;

static aq_dev_t g_aq;

/* =====================================================================
 * MMIO + timing
 * ===================================================================== */
static inline u32 aq_r32(aq_dev_t *d, u32 off) { return *(volatile u32 *)(d->mmio + off); }
static inline void aq_w32(aq_dev_t *d, u32 off, u32 v) { *(volatile u32 *)(d->mmio + off) = v; }
static void aq_delay_us(int us) {
    for (volatile int i = 0; i < us * 100; i++) { }
}
static void aq_delay_ms(int ms) { aq_delay_us(ms * 1000); }

/* =====================================================================
 * Firmware mailbox (hw_atl_utils.c:306-350) and permanent MAC (fw2x.c:279-299)
 * ===================================================================== */
static int aq_mbox_read(aq_dev_t *d, u32 addr, u32 *out, int words) {
    /* RAM semaphore (index 2): free reads as 1, released by writing 1 */
    int ok = 0;
    for (int i = 0; i < 1000; i++) {
        if (aq_r32(d, AQ_R_SEM(2)) == 1) { ok = 1; break; }
        aq_delay_us(10);
    }
    if (!ok) return -1;
    aq_w32(d, AQ_R_MIF_ADDR, addr);
    for (int w = 0; w < words; w++) {
        aq_w32(d, AQ_R_MIF_CMD, AQ_MIF_CMD_READ);
        for (int i = 0; i < 1000; i++) {
            if (!(aq_r32(d, AQ_R_MIF_CMD) & AQ_MIF_BUSY)) break;
            aq_delay_us(10);
        }
        if (aq_r32(d, AQ_R_MIF_CMD) & AQ_MIF_BUSY) break;
        out[w] = aq_r32(d, AQ_R_MIF_VAL);
    }
    aq_w32(d, AQ_R_SEM(2), 1);
    return 0;
}
static int aq_read_mac(aq_dev_t *d) {
    u32 ptr = 0, w[2] = { 0, 0 };
    if (aq_mbox_read(d, AQ_R_FW_EFUSE, &ptr, 1) != 0 || ptr == 0) return -1;
    if (aq_mbox_read(d, ptr + 160, w, 2) != 0) return -1;
    /* two byte-swapped dwords */
    u32 hi = __builtin_bswap32(w[0]), lo = __builtin_bswap32(w[1]);
    d->mac[0] = (u8)(hi >> 24); d->mac[1] = (u8)(hi >> 16); d->mac[2] = (u8)(hi >> 8); d->mac[3] = (u8)hi;
    d->mac[4] = (u8)(lo >> 24); d->mac[5] = (u8)(lo >> 16);
    u32 o = (u32)d->mac[0] | d->mac[1] | d->mac[2] | d->mac[3] | d->mac[4] | d->mac[5];
    return (o != 0 && !(d->mac[0] & 1)) ? 0 : -1;
}

/* =====================================================================
 * Reset (hw_atl_utils.c:95-304): soft reset, RBL or FLB boot path
 * ===================================================================== */
static void aq_global_soft_reset(aq_dev_t *d) {
    /* GLB_SOFT_RES: bit 15 set, bit 14 clear (u:107-108, 193-195) */
    aq_w32(d, AQ_R_GLB_SOFT_RESET, (aq_r32(d, AQ_R_GLB_SOFT_RESET) & 0x0000BFFFu) | AQ_GLB_SOFT_RST);
}
static int aq_wait_fw_version(aq_dev_t *d) {
    u32 v = 0;
    for (int i = 0; i < 1000; i++) {
        v = aq_r32(d, AQ_R_MPI_FW_VERSION);
        if (v) break;
        aq_delay_ms(1);
    }
    d->fw_version = v;
    return v ? 0 : -1;
}
static int aq_reset_rbl(aq_dev_t *d) {
    /* hw_atl_utils_soft_reset_rbl (u:171-238) */
    u32 val;
    int i;
    aq_w32(d, AQ_R_PCIE_REG_CTRL, 0x40E1);
    aq_w32(d, AQ_R_SEM(0), 1);
    aq_w32(d, AQ_R_PCIE_MSI_FIX, 0);
    aq_w32(d, AQ_R_BOOT_EXIT_CODE, 0xDEAD);
    aq_w32(d, AQ_R_SPI_CTRL, aq_r32(d, AQ_R_SPI_CTRL) | 0x10);
    aq_w32(d, AQ_R_RX_RESET_DIS, aq_r32(d, AQ_R_RX_RESET_DIS) & ~0x1u);      /* u:188 */
    aq_w32(d, AQ_R_TX_RESET_DIS, aq_r32(d, AQ_R_TX_RESET_DIS) & ~0x1u);      /* u:189 */
    aq_w32(d, AQ_R_MAC_PHY_CONTROL, aq_r32(d, AQ_R_MAC_PHY_CONTROL) & ~(1u << 29));
    aq_global_soft_reset(d);
    aq_w32(d, AQ_R_PCIE_REG_CTRL, 0x40E0);
    val = 0;
    for (i = 0; i < 1000; i++) {
        val = aq_r32(d, AQ_R_BOOT_EXIT_CODE) & 0xFFFF;
        if (val != 0 && val != 0xDEAD) break;
        aq_delay_ms(1);
    }
    if (val == 0 || val == 0xDEAD) return -1;
    if (val == 0xF1A7) return -2;                  /* no firmware found (u:218-221) */
    if (aq_wait_fw_version(d) != 0) return -1;
    aq_delay_ms(15);                               /* u:235 */
    return 0;
}
static int aq_reset_flb(aq_dev_t *d) {
    /* hw_atl_utils_soft_reset_flb (u:95-169) */
    u32 val;
    int i;
    aq_w32(d, AQ_R_PCIE_REG_CTRL, 0x40E1);
    aq_delay_ms(50);                               /* u:101 */
    aq_w32(d, AQ_R_SPI_CTRL, aq_r32(d, AQ_R_SPI_CTRL) | 0x10);
    aq_global_soft_reset(d);
    aq_w32(d, AQ_R_PCIE_REG_CTRL, 0x80E0);         /* MAC kickstart */
    aq_w32(d, AQ_R_PCIE_MSI_FIX, 0);
    aq_w32(d, AQ_R_RX_TX_DMA_DBG, 1);
    val = aq_r32(d, AQ_R_SPI_CTRL);                /* SPI reset pulse (u:116-120) */
    aq_w32(d, AQ_R_SPI_CTRL, val | 0x10);
    aq_w32(d, AQ_R_SPI_CTRL, val & ~0x10);
    aq_w32(d, AQ_R_PCIE_REG_CTRL, 0x180E0);
    for (i = 0; i < 1000; i++) {                   /* wait for the flash-less boot status */
        if (aq_r32(d, 0x0704) & (1u << 4)) break;
        aq_delay_ms(1);
    }
    if (i == 1000) return -1;
    aq_w32(d, AQ_R_PCIE_REG_CTRL, 0x80E0);         /* FW reset */
    aq_delay_ms(50);
    aq_w32(d, AQ_R_SEM(0), 1);
    aq_w32(d, AQ_R_MAC_PHY_CONTROL, aq_r32(d, AQ_R_MAC_PHY_CONTROL) & ~(1u << 29));
    aq_global_soft_reset(d);
    return aq_wait_fw_version(d);
}
static int aq_soft_reset(aq_dev_t *d) {
    /* hw_atl_utils_soft_reset (u:240-304): RBL when the boot exit code is set */
    int rbl = (aq_r32(d, AQ_R_BOOT_EXIT_CODE) != 0);
    (void)aq_r32(d, 0x0704);
    return rbl ? aq_reset_rbl(d) : aq_reset_flb(d);
}

/* =====================================================================
 * Hardware init (hw_atl_b0.c:449-629, 749-818), single ring pair 0
 * ===================================================================== */
static void aq_hw_init(aq_dev_t *d) {
    /* tx path (b:449-472) */
    aq_w32(d, AQ_R_TX_BUF_CTRL, (aq_r32(d, AQ_R_TX_BUF_CTRL) & ~0x100u) | 0x04u);   /* 8-TC mode, SCP insert */
    aq_w32(d, AQ_R_LSO_TCP_FIRST_MID, 0x0FF6u | (0x0FF6u << 16));
    aq_w32(d, AQ_R_LSO_TCP_LAST, 0x0F7Fu);
    aq_w32(d, AQ_R_TX_INT_DESC_WRB, aq_r32(d, AQ_R_TX_INT_DESC_WRB) | 0x2u);
    aq_w32(d, 0x7040, 0x00010000u);                       /* TPO2 (b:464-465) */
    /* rx path (b:487-534) */
    aq_w32(d, AQ_R_RX_BUF_CTRL, (aq_r32(d, AQ_R_RX_BUF_CTRL) & ~0x100u) | (1u << 4)); /* 8-TC mode, FC mode 1 */
    aq_w32(d, AQ_R_RX_RSS_CTRL1, (d->nq > 1) ? AQ_RSS_ENABLED_8TCS : 0u);   /* hw_atl_b0_hw_init_rx_rss_ctrl1 (b:474-484) */
    aq_w32(d, AQ_R_RX_FILTER_BC, 1u << 12 | 0xFFFFu << 16); /* broadcast action 1, threshold (b:527-528) */
    for (int i = 0; i < 33; i++) {                        /* HW_ATL_B0_MAC_MAX = 33U (b0_i.h:28) unicast filters */
        u32 v = (i == 0) ? 0x80000000u : 0u;
        aq_w32(d, AQ_R_RX_FILTER_L2_MSB(i), v | (1u << 16));
    }
    aq_w32(d, AQ_R_RX_MCST_MASK, 0);
    aq_w32(d, AQ_R_RX_MCST_FLT(0), 0x00010FFFu);
    aq_w32(d, AQ_R_RX_VLAN_TPIDS, 0x8100u | (0x88A8u << 16));
    aq_w32(d, AQ_R_RX_VLAN_CTRL, 0x2u | 0x4u | (1u << 3)); /* promiscious VLAN, accept untagged, act 1 (b:513-519) */
    aq_w32(d, AQ_R_RX_INT_DESC_WRB, aq_r32(d, AQ_R_RX_INT_DESC_WRB) | 0x4u);
    aq_w32(d, 0x5040, 0x000F0000u);                       /* RPF2 (b:524-525) */
    /* station address: filter 0 (b:536-559) */
    u32 h = ((u32)d->mac[0] << 8) | d->mac[1];
    u32 l = ((u32)d->mac[2] << 24) | ((u32)d->mac[3] << 16) | ((u32)d->mac[4] << 8) | d->mac[5];
    aq_w32(d, AQ_R_RX_FILTER_L2_MSB(0), 0);
    aq_w32(d, AQ_R_RX_FILTER_L2_LSB(0), l);
    aq_w32(d, AQ_R_RX_FILTER_L2_MSB(0), h | 0x80000000u);
    /* firmware: all rates, INIT state with flow control (f:179-245) */
    aq_w32(d, AQ_R_FW_CONTROL, AQ_FW_RATE_ALL);
    aq_w32(d, AQ_R_FW_CONTROL2, (aq_r32(d, AQ_R_FW_CONTROL2) & ~AQ_FW_CTRL2_LINK_DROP) |
                                   AQ_FW_CTRL2_PAUSE | AQ_FW_CTRL2_ASYM_PAUSE);
    /* PCI control register 6 and the TX DMA request limit (b:587-595) */
    aq_w32(d, AQ_R_PCI_REG_CONTROL6, (aq_r32(d, AQ_R_PCI_REG_CONTROL6) & ~0x707u) | 0x404u);
    aq_w32(d, AQ_R_TX_DMA_TOTAL_REQ, 24);
    /* interrupts (b:606-623): one data vector (0), error vector 8 */
    aq_w32(d, AQ_R_ITR_GLOBAL_CTL, d->irq_mode == 3 ? 0x20000026u : (d->irq_mode == 2 ? 0x20000025u : 0x20000080u));
    aq_w32(d, AQ_R_ISR_AUTO_MASK, 0xFFFFFFFFu);
    aq_w32(d, AQ_R_GEN_IRQ_MAP(0), (8u << 24) | (1u << 31) | (8u << 16) | (1u << 23));
    /* every ring pair -> vector 0 (llh.c:132-300): register 0x2100 + 4*(ring/2);
     * even ring: RX vector bits 12:8 / en 15, TX vector bits 28:24 / en 31;
     * odd ring:  RX vector bits 4:0  / en 7,  TX vector bits 20:16 / en 23 */
    for (int r = 0; r < (d->nq + 1) / 2; r++) {         /* one register per two ring pairs */
        u32 v = 0;
        if (2 * r < d->nq)     v |= (1u << 15) | (1u << 31);
        if (2 * r + 1 < d->nq) v |= (1u << 7) | (1u << 23);
        aq_w32(d, AQ_R_RING_MAP(2 * r), v);
    }
}
/* RSS hash key and redirection table (hw_atl_b0_hw_rss_hash_set b:207-233,
 * hw_atl_b0_hw_rss_set b:237-270).  The key is the Microsoft RSS verification
 * key (the same 40 bytes the ixgbe driver of WP-11a programs); each dword is
 * written byte-swapped as the reference does. */
static const u8 aq_rss_key[AQ_RSS_KEY_LEN] = {
    0x6d, 0x5a, 0x56, 0xda, 0x25, 0x5b, 0x0e, 0xc2, 0x41, 0x67,
    0x25, 0x3d, 0x43, 0xa3, 0x8f, 0xb0, 0xd0, 0xca, 0x2b, 0xcb,
    0xae, 0x7b, 0x30, 0xb4, 0x77, 0xcb, 0x2d, 0xa3, 0x80, 0x30,
    0xf2, 0x0c, 0x6a, 0x42, 0xb7, 0x3b, 0xbe, 0xac, 0x01, 0xfa,
};
static void aq_rss_set(aq_dev_t *d) {
    memcpy(d->rss_key, aq_rss_key, AQ_RSS_KEY_LEN);
    for (int i = AQ_RSS_REDIR_ENTRIES; i--; ) d->reta[i] = (u8)(i % d->nq);   /* aq_nic_rss_init (aq_nic.c:58) */
    if (d->nq <= 1) return;
    for (int i = 0; i < 10; i++) {                        /* key: 10 dwords, big-endian words */
        u32 w = ((u32)d->rss_key[i * 4] << 24) | ((u32)d->rss_key[i * 4 + 1] << 16) |
                ((u32)d->rss_key[i * 4 + 2] << 8) | d->rss_key[i * 4 + 3];
        aq_w32(d, AQ_R_RX_RSS_KEY_DATA, w);
        aq_w32(d, AQ_R_RX_RSS_KEY_CTL, (u32)i | 0x20u);
        for (int s = 0; s < 1000 && (aq_r32(d, AQ_R_RX_RSS_KEY_CTL) & 0x20u); s++) aq_delay_us(10);
    }
    /* redirection table: 64 entries x 3 bits packed little-endian, written
     * as 13 half-words (b:243-247) */
    u8 packed[26];
    memset(packed, 0, sizeof(packed));
    for (int i = 0; i < AQ_RSS_REDIR_ENTRIES; i++) {
        u32 bit = (u32)i * 3u;
        packed[bit >> 3] |= (u8)(d->reta[i] << (bit & 7));
        if ((bit & 7) > 5) packed[(bit >> 3) + 1] |= (u8)(d->reta[i] >> (8 - (bit & 7)));
    }
    for (int i = 13; i--; ) {
        u16 hwv = (u16)(packed[i * 2] | ((u16)packed[i * 2 + 1] << 8));
        aq_w32(d, AQ_R_RX_RSS_REDIR_DATA, hwv);
        aq_w32(d, AQ_R_RX_RSS_REDIR_CTL, (u32)i | 0x10u);
        for (int s = 0; s < 1000 && (aq_r32(d, AQ_R_RX_RSS_REDIR_CTL) & 0x10u); s++) aq_delay_us(10);
    }
    d->rss_enabled = 1;
}
static void aq_ring_init(aq_dev_t *d) {
    /* tx (b:791-818), rx (b:749-789); every ring pair q of 0..nq-1 */
    for (int q = 0; q < d->nq; q++) {
        u64 t = (u64)(uintptr_t)d->tx_ring[q], r = (u64)(uintptr_t)d->rx_ring[q];
        aq_w32(d, AQ_R_TX_RING_BASE_LO(q), (u32)t);
        aq_w32(d, AQ_R_TX_RING_BASE_HI(q), (u32)(t >> 32));
        aq_w32(d, AQ_R_TX_RING_CTL(q), (AQ_RING_LEN / 8) << 3);            /* length, disabled, WB threshold 0 */
        aq_w32(d, AQ_R_TX_RING_TAIL(q), 0);
        aq_w32(d, AQ_R_RX_RING_BASE_LO(q), (u32)r);
        aq_w32(d, AQ_R_RX_RING_BASE_HI(q), (u32)(r >> 32));
        aq_w32(d, AQ_R_RX_RING_CTL(q), (AQ_RING_LEN / 8) << 3);            /* no header split, disabled */
        aq_w32(d, AQ_R_RX_RING_BUFSZ(q), AQ_RX_FRAME_MAX / 1024);          /* 2 KiB data buffers */
        d->tx_tail[q] = d->tx_head[q] = 0;
        d->rx_tail[q] = d->rx_head[q] = 0;
        for (int i = 0; i < AQ_RING_LEN; i++) {                             /* rx fill (b:820-838) */
            d->rx_ring[q][i].buf_addr = (u64)(uintptr_t)d->rx_buf[q][i];
            d->rx_ring[q][i].hdr_addr = 0;
        }
        d->rx_tail[q] = AQ_RING_LEN;
        aq_w32(d, AQ_R_RX_RING_TAIL(q), d->rx_tail[q]);
    }
    d->tx_next = d->rx_next = 0;
    aq_rss_set(d);
}
static void aq_start(aq_dev_t *d) {
    /* aq_vec_start + hw_atl_b0_hw_start (aq_vec.c:226-249, b:645-651) */
    for (int q = 0; q < d->nq; q++) {
        aq_w32(d, AQ_R_TX_RING_CTL(q), aq_r32(d, AQ_R_TX_RING_CTL(q)) | 0x80000000u);
        aq_w32(d, AQ_R_RX_RING_CTL(q), aq_r32(d, AQ_R_RX_RING_CTL(q)) | 0x80000000u);
    }
    aq_w32(d, AQ_R_TX_BUF_CTRL, aq_r32(d, AQ_R_TX_BUF_CTRL) | 0x1u);
    aq_w32(d, AQ_R_RX_BUF_CTRL, aq_r32(d, AQ_R_RX_BUF_CTRL) | 0x1u);
    /* interrupt moderation off: write-back interrupts on, timers 0 (b:1181-1194) */
    for (int q = 0; q < 32; q++) {
        aq_w32(d, 0x8980 + q * 4, 0);
        aq_w32(d, 0x5A40 + q * 4, 0);
    }
    aq_w32(d, AQ_R_ISR_MASK_SET, 0x3FF);                                /* AQ_CFG_IRQ_MASK (aq_cfg.h:28) */
}

/* =====================================================================
 * Interrupt routing (WP-09a bus layer); ack flow of hw_atl_b0.c:1013-1028
 * ===================================================================== */
static void aq_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    aq_dev_t *d = (aq_dev_t *)ctx;
    if (!d || !d->up) return;
    u32 st = aq_r32(d, AQ_R_ISR);
    if (st == 0) return;
    aq_w32(d, AQ_R_ISR_MASK_CLEAR, st);
    aq_w32(d, AQ_R_ISR_STATUS_CLEAR, st);
    if (st & 0x2u) d->irq_tx++;
    else if (st & 0x1u) d->irq_rx++;
    else d->irq_other++;
}

/* =====================================================================
 * Framework operations
 * ===================================================================== */
static int aq_ops_send(driver_nic_device_t *ndev, const void *buf, int len);
static int aq_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen);
static int aq_ops_link(driver_nic_device_t *ndev);
static int aq_ops_mac(driver_nic_device_t *ndev, u8 mac[6]);
static int aq_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]);

static const driver_nic_ops_t aq_nic_ops = {
    .send        = aq_ops_send,
    .recv        = aq_ops_recv,
    .link_status = aq_ops_link,
    .get_mac     = aq_ops_mac,
    .set_mac     = aq_ops_set_mac,
};
static int aq_get_queue_info(driver_nic_device_t *ndev, nic_queue_info_t *out) {
    (void)ndev;
    if (!out || !g_aq.up) return -1;
    out->num_tx_queues = g_aq.nq;
    out->num_rx_queues = g_aq.nq;
    out->num_msix_vectors = g_aq.num_msix_vectors;
    out->rss_enabled = g_aq.rss_enabled;                /* on with 4 ring pairs (MSI-X) */
    out->rss_table_size = g_aq.rss_enabled ? AQ_RSS_REDIR_ENTRIES : 0;
    out->rss_key_len = g_aq.rss_enabled ? AQ_RSS_KEY_LEN : 0;
    out->rss_type = g_aq.rss_enabled ? AQ_RSS_ENABLED_8TCS : 0;   /* the RX_FLT_RSS_CONTROL1 value in force */
    for (int q = 0; q < NIC_MAX_QUEUES; q++) {
        out->queue_rx[q] = (q < AQ_MAX_QUEUES) ? g_aq.q_rx[q] : 0;
        out->queue_tx[q] = (q < AQ_MAX_QUEUES) ? g_aq.q_tx[q] : 0;
    }
    return 0;
}
static int aq_get_irq_info(driver_nic_device_t *ndev, nic_irq_info_t *out) {
    (void)ndev;
    if (!out || !g_aq.up) return -1;
    wp11c_irq_info(g_aq.irq_mode, g_aq.irq_vector, out);
    return 0;
}
static const driver_nic_ops_ext_t g_aq_ext_ops = {
    .get_queue_info = aq_get_queue_info,
    .get_irq_info   = aq_get_irq_info,
};

static int aq_setup(aq_dev_t *d, u8 bus, u8 dev, u8 func) {
    memset(d, 0, sizeof(*d));
    d->bus = bus; d->dev = dev; d->func = func;
    d->mmio = wp11c_map_bar0(bus, dev, func);
    if (!d->mmio) return -1;
    wp11c_pci_enable(bus, dev, func);
    d->device_id = (u16)(driver_pci_read_config(bus, dev, func, 0x00) >> 16);
    u8 rev = (u8)(driver_pci_read_config(bus, dev, func, 0x08) & 0xFFu);
    if (rev != 2 && rev != 0xA) {                        /* B0 / B1 only (hw_atl_utils.c:830-857) */
        screen_console_puts(l0_tr_("net_atlantic_revision_unsupported"));
        return -2;
    }
    wp11c_irq_setup(bus, dev, func, aq_irq_handler, d, "atlantic", &d->irq_mode, &d->irq_vector, &d->num_msix_vectors);
    /* MSI-X: 4 ring pairs with RSS over them; MSI / INTx / polling: one ring pair */
    d->nq = (d->irq_mode == 3) ? AQ_MAX_QUEUES : 1;
    if (aq_soft_reset(d) != 0) return -3;
    if (d->fw_version < 0x02000000u) {                   /* firmware 2.x or later only (hw_atl_utils.c:67-93) */
        screen_console_puts(l0_tr_("net_atlantic_fw1_unsupported"));
        return -2;
    }
    if (aq_read_mac(d) != 0) {
        d->mac[0] = 0x30; d->mac[1] = 0x0E; d->mac[2] = 0x0E; d->mac[3] = 0x00;
        d->mac[4] = bus; d->mac[5] = func;
    }
    drv_net_dma_init(&d->dma);
    for (int q = 0; q < d->nq; q++) {
        d->tx_ring[q] = (aq_tx_desc_t *)drv_net_dma_pages(&d->dma, AQ_RING_LEN * 16 / 4096);
        d->rx_ring[q] = (aq_rx_desc_t *)drv_net_dma_pages(&d->dma, AQ_RING_LEN * 16 / 4096);
        d->rx_buf[q] = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * AQ_RING_LEN);
        d->tx_bounce[q] = (u8 *)drv_net_dma_alloc(&d->dma, AQ_RX_FRAME_MAX);
        if (!d->tx_ring[q] || !d->rx_ring[q] || !d->rx_buf[q] || !d->tx_bounce[q]) return -4;
        memset(d->tx_ring[q], 0, AQ_RING_LEN * 16);
        memset(d->rx_ring[q], 0, AQ_RING_LEN * 16);
        for (int i = 0; i < AQ_RING_LEN; i++) {
            d->rx_buf[q][i] = (u8 *)drv_net_dma_alloc(&d->dma, AQ_RX_FRAME_MAX);
            if (!d->rx_buf[q][i]) return -4;
        }
    }
    aq_hw_init(d);
    aq_ring_init(d);
    aq_start(d);
    d->up = 1;
    return 0;
}

int atlantic_init(driver_pci_dev_t *pdev) {
    if (g_aq.up) return 0;
    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 r = driver_pci_read_config(bus, dev, func, 0x00);
        int known = 0;
        for (unsigned i = 0; i < sizeof(aq_ids) / sizeof(aq_ids[0]); i++)
            if ((u16)(r & 0xFFFF) == AQ_VENDOR && (u16)(r >> 16) == aq_ids[i]) { known = 1; break; }
        if (!known) return -1;
    } else {
        if (wp11c_find(AQ_VENDOR, aq_ids, (int)(sizeof(aq_ids) / sizeof(aq_ids[0])), &bus, &dev, &func) != 0) return -1;
    }
    int rc = aq_setup(&g_aq, bus, dev, func);
    if (rc != 0) {
        if (rc == -4 && g_aq.dma.over4g) screen_console_puts(l0_tr_("net_atlantic_dma_memory_above_gib_refused"));
        else if (rc == -3) screen_console_puts(l0_tr_("net_atlantic_init_failed"));
        return -1;
    }
    return wp11c_register("atlantic", NIC_TYPE_ATLANTIC, g_aq.mac, bus, dev, func, AQ_VENDOR, g_aq.device_id,
                          &g_aq, &aq_nic_ops, &g_aq_ext_ops, "net_atlantic_at", g_aq.irq_mode) >= 0 ? 0 : -1;
}

static int aq_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    aq_dev_t *d = &g_aq;
    if (!d->up || !buf || len <= 0 || len > AQ_RX_FRAME_MAX) return -1;
    /* TX queue selection: round-robin over the ring pairs (one frame per ring) */
    int q = d->tx_next;
    d->tx_next = (u8)((d->tx_next + 1) % d->nq);
    u16 head = (u16)(aq_r32(d, AQ_R_TX_RING_HEAD(q)) & 0x1FFFu);
    d->tx_head[q] = head;
    if ((u16)((d->tx_tail[q] - d->tx_head[q]) & (AQ_RING_LEN - 1)) >= AQ_RING_LEN - 1) { d->tx_errors++; return -1; }
    u16 slot = (u16)(d->tx_tail[q] & (AQ_RING_LEN - 1));
    u8 *dma = d->tx_bounce[q];                           /* safe: completion is awaited below */
    memcpy(dma, buf, (usize)len);
    aq_tx_desc_t *t = &d->tx_ring[q][slot];
    t->buf_addr = (u64)(uintptr_t)dma;
    t->ctl = (((u32)len << 4) & AQ_TXD_LEN_MASK) | AQ_TXD_TYPE_TXD | AQ_TXD_EOP | AQ_TXD_WB;   /* b:706-740 */
    t->ctl2 = (u32)len << AQ_CTL2_PAYLEN_SHIFT;
    __asm__ volatile("sfence" ::: "memory");
    d->tx_tail[q] = (u16)((d->tx_tail[q] + 1) & 0x1FFFu);
    aq_w32(d, AQ_R_TX_RING_TAIL(q), d->tx_tail[q]);                     /* doorbell (b:744) */
    for (int spin = 0; spin < 20000; spin++) {
        if ((aq_r32(d, AQ_R_TX_RING_HEAD(q)) & 0x1FFFu) == d->tx_tail[q]) {
            d->tx_head[q] = d->tx_tail[q];
            d->tx_packets++;
            d->q_tx[q]++;
            return len;
        }
        aq_delay_us(10);
    }
    d->tx_errors++;
    return -1;
}
static int aq_rx_ring(aq_dev_t *d, int q, void *buf, int maxlen) {
    volatile aq_rx_wb_t *w = (volatile aq_rx_wb_t *)&d->rx_ring[q][d->rx_head[q] & (AQ_RING_LEN - 1)];
    u16 status = (u16)(w->status_len & 0xFFFFu);
    if (!(status & AQ_RXD_DD)) return 0;                               /* not completed (b:918) */
    u16 plen = (u16)(w->status_len >> 16);
    int len = 0;
    u16 rx_stat = (u16)((status >> 2) & 0xFu);                        /* b:927 */
    if (!(status & AQ_RXD_EOP) || (rx_stat & 1u) || (w->type & (1u << 12))) {   /* b:960-963 */
        d->rx_dropped++;
    } else {
        len = (plen % AQ_RX_FRAME_MAX) ? (plen % AQ_RX_FRAME_MAX) : AQ_RX_FRAME_MAX;   /* b:978-981 */
        if (len > maxlen) len = maxlen;
        memcpy(buf, d->rx_buf[q][d->rx_head[q] & (AQ_RING_LEN - 1)], (usize)len);
        d->rx_packets++;
        d->q_rx[q]++;
    }
    /* re-post the buffer and advance the tail (aq_ring.c:904-919) */
    aq_rx_desc_t *e = &d->rx_ring[q][d->rx_head[q] & (AQ_RING_LEN - 1)];
    e->buf_addr = (u64)(uintptr_t)d->rx_buf[q][d->rx_head[q] & (AQ_RING_LEN - 1)];
    e->hdr_addr = 0;
    d->rx_head[q] = (u16)((d->rx_head[q] + 1) & 0x1FFFu);
    d->rx_tail[q] = (u16)((d->rx_tail[q] + 1) & 0x1FFFu);
    aq_w32(d, AQ_R_RX_RING_TAIL(q), d->rx_tail[q]);
    if (d->irq_mode) aq_w32(d, AQ_R_ISR_MASK_SET, 0x3FF);             /* re-enable the data interrupts */
    return len;
}
static int aq_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    aq_dev_t *d = &g_aq;
    if (!d->up || !buf) return -1;
    /* drain fairly: start at the ring after the last one served */
    for (int i = 0; i < d->nq; i++) {
        int q = (d->rx_next + i) % d->nq;
        u16 before = d->rx_head[q];
        int len = aq_rx_ring(d, q, buf, maxlen);
        if (d->rx_head[q] != before) {                   /* a descriptor was consumed (frame or drop) */
            d->rx_next = (u8)((q + 1) % d->nq);
            return len;
        }
    }
    return 0;
}
static int aq_ops_link(driver_nic_device_t *ndev) {
    (void)ndev;
    aq_dev_t *d = &g_aq;
    if (!d->up) return -1;
    u32 st = aq_r32(d, AQ_R_FW_STATE) & 0xF20u;                        /* fw2x.c:247-277 */
    d->link_mbps = 0;
    if (st & AQ_FW_RATE_10G) d->link_mbps = 10000;
    else if (st & AQ_FW_RATE_5G) d->link_mbps = 5000;
    else if (st & AQ_FW_RATE_2G5) d->link_mbps = 2500;
    else if (st & AQ_FW_RATE_1G) d->link_mbps = 1000;
    else if (st & AQ_FW_RATE_100M) d->link_mbps = 100;
    d->link_up = d->link_mbps != 0;
    return d->link_up;
}
static int aq_ops_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    (void)ndev;
    if (!mac) return -1;
    for (int k = 0; k < 6; k++) mac[k] = g_aq.mac[k];
    return 0;
}
static int aq_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]) {
    (void)ndev;
    aq_dev_t *d = &g_aq;
    u32 o = (u32)mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5];
    if (!mac || !d->up || o == 0 || (mac[0] & 1)) return -1;
    u32 h = ((u32)mac[0] << 8) | mac[1];
    u32 l = ((u32)mac[2] << 24) | ((u32)mac[3] << 16) | ((u32)mac[4] << 8) | mac[5];
    aq_w32(d, AQ_R_RX_FILTER_L2_MSB(0), 0);
    aq_w32(d, AQ_R_RX_FILTER_L2_LSB(0), l);
    aq_w32(d, AQ_R_RX_FILTER_L2_MSB(0), h | 0x80000000u);
    if (aq_r32(d, AQ_R_RX_FILTER_L2_LSB(0)) != l || (aq_r32(d, AQ_R_RX_FILTER_L2_MSB(0)) & 0xFFFFu) != h) return -1;
    for (int k = 0; k < 6; k++) d->mac[k] = mac[k];
    return 0;
}

/* ---- file-local driver identity, collected by the framework ---- */
static int nic_probe_atlantic(void) { return atlantic_init(NULL); }
static const nic_drv_ops_t g_nic_probe_atlantic = { nic_probe_atlantic };
OC_DRIVER_DECL("nic", "atlantic", &g_nic_probe_atlantic, "Aquantia/Marvell AQC1xx 10G/5G/2.5G (atlantic)");
