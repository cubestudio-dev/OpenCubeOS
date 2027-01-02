/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11c-wired-nics-other
 * File: drivers/net/drv_net_atl1e.c
 * Purpose: Qualcomm Atheros L1E / L2E family (atl1e): AR8121 / AR8113
 *          (PCI 1969:1026, 1969:1066) - one TPD transmit queue, one RX
 *          FIFO page pair (queue 0) with the ping-pong page model of the
 *          reference, MSI through the WP-09a bus layer.
 *
 * Basis (B level - no official register manual is public; the A-level
 * search record is in the package verification record):
 *   Linux 6.12.124  drivers/net/ethernet/atheros/atl1e/
 *     atl1e.h      - TPD / RRS formats (cited per field)
 *     atl1e_hw.h   - register map (cited per define as "h:")
 *     atl1e_hw.c   - PHY reset/patches, MDIO access, MAC reset (cited per function)
 *     atl1e_main.c - ring setup, configuration, RX/TX, interrupt
 *   Only hardware facts were taken; the implementation is independent and
 *   Apache 2.0 (no GPL text copied).
 *
 * Honesty statement (真机待验): no QEMU model, no AR81xx hardware.  Every
 * hardware interaction is source-verified against the reference only.
 *
 * Capability facts:
 *   - Interrupts: the reference enables MSI (pci_enable_msi in
 *     atl1e_request_irq); this driver asks the bus layer for MSI (MSI-X
 *     when a future part advertises it), falling back to polling.
 *   - Queues / RSS: the silicon exposes RX queues 1-3 (RXQ_CTRL_Q1_EN ..
 *     Q3_EN, h:437-439), an indirection table (REG_IDT_TABLE0-7, h:405-408),
 *     RSS key registers (REG_RSS_KEY0-9, h:393-402) and per-queue page /
 *     mailbox / valid registers (h:382-388, 505-521, 593-613).  The
 *     reference runs ONE RX queue (num_rx_queues = 1, atl1c sw_init),
 *     leaves rrs_type disabled (atl1e_rrs_disable, main.c:605) and never
 *     writes the indirection table; no obtainable source documents the
 *     width of an indirection-table entry, so a multi-queue RSS setup
 *     could not be written without guessing.  This driver therefore runs
 *     the proven single-queue configuration and reports RSS as off; the
 *     gap is registered as a 真机待验 item in KNOWN_ISSUES.md.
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

/* =====================================================================
 * Register map (BAR0).  "h:" = atl1e_hw.h line, "m:" = atl1e_main.c line.
 * ===================================================================== */
#define L1E_VENDOR                  0x1969    /* pci_ids.h PCI_VENDOR_ID_ATTANSIC */
#define L1E_DEV_L1E                 0x1026    /* m:12 PCI_DEVICE_ID_ATTANSIC_L1E */
#define L1E_DEV_L2E                 0x1066    /* m:24 */

#define L1E_REG_DEVICE_CAP          0x005C
#define L1E_REG_DEVICE_CTRL         0x0060    /* h:49  */
#define  L1E_DEVICE_CTRL_MAX_PAYLOAD_SHIFT 5   /* h:51  */
#define  L1E_DEVICE_CTRL_MAX_PAYLOAD_MASK   7  /* h:50  */
#define  L1E_DEVICE_CTRL_MAX_RREQ_SZ_SHIFT  12 /* h:53  */
#define  L1E_DEVICE_CTRL_MAX_RREQ_SZ_MASK   7  /* h:52  */
#define L1E_REG_TWSI_CTRL           0x0218    /* h:112 */
#define  L1E_TWSI_CTRL_SW_LDSTART   0x800     /* h:117 */
#define L1E_REG_PCIE_FLOW_CTRL      0x1008    /* m:278 (pcie flow control mode) */
#define  L1E_PCIE_FLOW_CTRL_MODE    0x8000    /* m:279 */
#define L1E_REG_MASTER_CTRL         0x1400    /* h:147 */
#define  L1E_MASTER_CTRL_SOFT_RST   (1u << 0) /* h:148 */
#define  L1E_MASTER_CTRL_ITIMER_EN  (1u << 2) /* h:150 */
#define  L1E_MASTER_CTRL_MANUAL_INT (1u << 3) /* h:151 */
#define  L1E_MASTER_CTRL_ITIMER2_EN (1u << 5) /* h:153 */
#define  L1E_MASTER_CTRL_LED_MODE   (1u << 9) /* h:155 */
#define L1E_REG_IRQ_MODU_TIMER_INIT 0x1408    /* h:165 (16-bit write) */
#define L1E_REG_IRQ_MODU_TIMER2_INIT 0x140A   /* h:166 (16-bit write) */
#define L1E_REG_GPHY_CTRL           0x140C    /* h:169 */
#define  L1E_GPHY_CTRL_EXT_RESET    (1u << 0) /* h:170 */
#define  L1E_GPHY_CTRL_HIB_EN       (1u << 10) /* h:179 */
#define  L1E_GPHY_CTRL_HIB_PULSE    (1u << 11) /* h:178 */
#define  L1E_GPHY_CTRL_SEL_ANA_RST  (1u << 12) /* h:180 */
#define  L1E_GPHY_CTRL_PHY_PLL_ON   (1u << 13) /* h:181 */
#define  L1E_GPHY_CTRL_DEFAULT \
     (L1E_GPHY_CTRL_PHY_PLL_ON | L1E_GPHY_CTRL_SEL_ANA_RST | \
      L1E_GPHY_CTRL_HIB_PULSE | L1E_GPHY_CTRL_HIB_EN)      /* h:184-188 */
#define L1E_REG_CMBDISDMA_TIMER     0x140E    /* h:201 (16-bit write) */
#define L1E_REG_IDLE_STATUS         0x1410    /* h:204 */
#define L1E_REG_MDIO_CTRL           0x1414    /* h:215 */
#define  L1E_MDIO_DATA_MASK         0xFFFF    /* h:216 */
#define  L1E_MDIO_REG_ADDR_SHIFT    16        /* h:219 */
#define  L1E_MDIO_RW_READ           0x200000  /* h:221 */
#define  L1E_MDIO_SUP_PREAMBLE      0x400000  /* h:222 */
#define  L1E_MDIO_START             0x800000  /* h:223 */
#define  L1E_MDIO_CLK_SEL_SHIFT     24        /* h:224 */
#define  L1E_MDIO_CLK_25_4          0         /* h:225 */
#define  L1E_MDIO_BUSY              0x8000000 /* h:232 */
#define L1E_MDIO_WAIT_TIMES         10        /* h:234 */
#define L1E_REG_PHY_STATUS          0x1418    /* h:243 */
#define  L1E_PHY_STATUS_100M        0x20000   /* h:244 */
#define L1E_REG_MAC_CTRL            0x1480    /* h:262 */
#define  L1E_MAC_CTRL_TX_EN         (1u << 0) /* h:263 */
#define  L1E_MAC_CTRL_RX_EN         (1u << 1) /* h:264 */
#define  L1E_MAC_CTRL_TX_FLOW       (1u << 2) /* h:265 */
#define  L1E_MAC_CTRL_RX_FLOW       (1u << 3) /* h:266 */
#define  L1E_MAC_CTRL_DUPLX         (1u << 5) /* h:268 */
#define  L1E_MAC_CTRL_ADD_CRC       (1u << 6) /* h:269 */
#define  L1E_MAC_CTRL_PAD           (1u << 7) /* h:270 */
#define  L1E_MAC_CTRL_PRMLEN_SHIFT  10        /* h:273 */
#define  L1E_MAC_CTRL_PRMLEN_MASK   0xF       /* h:274 */
#define  L1E_MAC_CTRL_PROMIS_EN     (1u << 15) /* h:276 */
#define  L1E_MAC_CTRL_SPEED_SHIFT   20        /* h:283 */
#define  L1E_MAC_CTRL_SPEED_MASK    0x300000  /* h:284 */
#define  L1E_MAC_CTRL_SPEED_1000    2         /* h:285 */
#define  L1E_MAC_CTRL_SPEED_10_100  1         /* h:286 */
#define  L1E_MAC_CTRL_MC_ALL_EN     (1u << 25) /* h:288 */
#define  L1E_MAC_CTRL_BC_EN         (1u << 26) /* h:289 */
#define L1E_REG_MAC_STA_ADDR        0x1488    /* h:296 */
#define L1E_REG_RX_HASH_TABLE       0x1490    /* h:297 */
#define L1E_REG_MTU                 0x149C    /* h:311 */
#define L1E_REG_WOL_CTRL            0x14A0    /* h:313 */
#define L1E_REG_SRAM_RXF_LEN        0x1524    /* h:363 */
#define L1E_REG_LOAD_PTR            0x1534    /* h:370 */
#define L1E_REG_DESC_BASE_ADDR_HI   0x1540    /* h:382 */
#define L1E_REG_HOST_RXF0_PAGE0_LO  0x1544    /* h:384 */
#define L1E_REG_HOST_RXF0_PAGE1_LO  0x1548    /* h:385 */
#define L1E_REG_TPD_BASE_ADDR_LO    0x154C    /* h:386 */
#define L1E_REG_HOST_RXFPAGE_SIZE   0x1558    /* h:389 */
#define L1E_REG_TPD_RING_SIZE       0x155C    /* h:390 */
#define L1E_REG_IDT_TABLE           0x1560    /* h:405-409 */
#define L1E_REG_BASE_CPU_NUMBER     0x157C    /* h:412 */
#define L1E_REG_TXQ_CTRL            0x1580    /* h:416 */
#define  L1E_TXQ_CTRL_NUM_TPD_BURST_SHIFT 0   /* h:418 */
#define  L1E_TXQ_CTRL_NUM_TPD_BURST_MASK  0xF /* h:417 */
#define  L1E_TXQ_CTRL_EN            0x20      /* h:419 */
#define  L1E_TXQ_CTRL_ENH_MODE      0x40      /* h:420 */
#define L1E_REG_TX_EARLY_TH         0x1584    /* h:425 (16-bit write) */
#define L1E_REG_RXQ_CTRL            0x15A0    /* h:432 */
#define  L1E_RXQ_CTRL_IPV6_XSUM_VERIFY_EN 0x80 /* h:440 */
#define  L1E_RXQ_CTRL_PBA_ALIGN_32  0         /* h:433 */
#define  L1E_RXQ_CTRL_CUT_THRU_EN   0x40000000u /* h:453 */
#define  L1E_RXQ_CTRL_EN            0x80000000u /* h:454 */
#define L1E_REG_RXQ_JMBOSZ_RRDTIM   0x15A4    /* h:457 (16-bit write) */
#define  L1E_RXQ_JMBOSZ_TH_MASK     0x7FF     /* h:461 */
#define  L1E_RXQ_JMBO_LKAH_SHIFT    11        /* h:463 */
#define L1E_REG_RXQ_RXF_PAUSE_THRESH 0x15A8   /* h:469 */
#define  L1E_RXQ_RXF_PAUSE_TH_HI_MASK 0xFFF   /* h:471 */
#define  L1E_RXQ_RXF_PAUSE_TH_LO_SHIFT 16     /* h:472 */
#define L1E_REG_DMA_CTRL            0x15C0    /* h:477 */
#define  L1E_DMA_CTRL_DMAR_OUT_ORDER 0x4      /* h:480 */
#define  L1E_DMA_CTRL_DMAR_BURST_LEN_SHIFT 4  /* h:482 */
#define  L1E_DMA_CTRL_DMAW_BURST_LEN_SHIFT 7  /* h:484 */
#define  L1E_DMA_CTRL_DMAW_BURST_LEN_MASK 7   /* h:485 */
#define  L1E_DMA_CTRL_DMAR_REQ_PRI  0x400     /* h:486 */
#define  L1E_DMA_CTRL_DMAR_DLY_CNT_SHIFT 11   /* h:488 */
#define  L1E_DMA_CTRL_DMAW_DLY_CNT_SHIFT 16   /* h:490 */
#define  L1E_DMA_CTRL_RXCMB_EN      0x200000  /* h:493 */
#define L1E_REG_SMB_STAT_TIMER      0x15C4    /* h:496 */
#define L1E_REG_TRIG_TPD_THRESH     0x15C8    /* h:498 (16-bit write) */
#define L1E_REG_TRIG_RRD_THRESH     0x15CA    /* h:497 (16-bit write) */
#define L1E_REG_TRIG_TXTIMER        0x15CC    /* h:499 (16-bit write) */
#define L1E_REG_TRIG_RXTIMER        0x15CE    /* h:500 (16-bit write) */
#define L1E_REG_MB_TPD_PROD_IDX     0x15F0    /* h:516 */
#define L1E_REG_HOST_RXF0_PAGE0_VLD 0x15F4    /* h:520 (byte) */
#define L1E_REG_HOST_RXF0_PAGE1_VLD 0x15F5    /* h:521 (byte) */
#define L1E_REG_ISR                 0x1600    /* h:530 */
#define  L1E_ISR_SMB                (1u << 0) /* h:531 */
#define  L1E_ISR_MANUAL             (1u << 2) /* h:535 */
#define  L1E_ISR_HW_RXF_OV          (1u << 3) /* h:536 */
#define  L1E_ISR_HOST_RXF0_OV       (1u << 4) /* h:537 */
#define  L1E_ISR_TXF_UN             (1u << 8) /* h:541 */
#define  L1E_ISR_DMAR_TO_RST        (1u << 10) /* h:543 */
#define  L1E_ISR_DMAW_TO_RST        (1u << 11) /* h:544 */
#define  L1E_ISR_GPHY               (1u << 12) /* h:545 */
#define  L1E_ISR_GPHY_LPW           (1u << 14) /* h:547 */
#define  L1E_ISR_RX_PKT             (1u << 16) /* h:548 */
#define  L1E_ISR_TX_PKT             (1u << 17) /* h:549 */
#define  L1E_ISR_PHY_LINKDOWN       (1u << 28) /* h:561 */
#define  L1E_ISR_DIS_INT            0x80000000u /* h:562 */
#define L1E_REG_IMR                 0x1604    /* h:565 */
#define L1E_REG_HOST_RXF0_PAGEOFF   0x1800    /* h:593 */
#define L1E_REG_TPD_CONS_IDX        0x1804    /* h:594 (16-bit read) */
#define L1E_REG_HOST_RXF0_MB0_LO    0x1820    /* h:600 */
#define L1E_REG_HOST_RXF0_MB1_LO    0x1824    /* h:601 */
#define L1E_REG_HOST_TX_CMB_LO      0x1840    /* h:610 */

/* PHY (MII) registers - h:620-675 */
#define L1E_MII_BMCR                0x00
#define  L1E_BMCR_RESET             0x8000
#define  L1E_BMCR_ANENABLE          0x1000
#define  L1E_BMCR_ANRESTART         0x0200
#define L1E_MII_BMSR                0x01
#define  L1E_BMSR_LSTATUS           0x0004
#define L1E_MII_ADVERTISE           0x04
#define  L1E_ADVERTISE_10HALF       0x0020
#define  L1E_ADVERTISE_10FULL       0x0040
#define  L1E_ADVERTISE_100HALF      0x0080
#define  L1E_ADVERTISE_100FULL      0x0100
#define  L1E_ADVERTISE_PAUSE_CAP    0x0400
#define  L1E_ADVERTISE_PAUSE_ASYM   0x8000
#define L1E_MII_CTRL1000            0x09
#define  L1E_ADVERTISE_1000FULL     0x0200
#define L1E_MII_PSSR                0x11      /* h:620 */
#define  L1E_PSSR_SPD_DPLX_RESOLVED 0x0800   /* h:670 */
#define  L1E_PSSR_DPLX              0x2000   /* h:671 */
#define  L1E_PSSR_SPEED             0xC000   /* h:672 */
#define  L1E_PSSR_1000MBS           0x8000   /* h:675 */
#define L1E_MII_INT_CTRL            0x12      /* h:621 */
#define L1E_MII_INT_STATUS          0x13      /* h:622 */
#define L1E_MII_DBG_ADDR            0x1D      /* h:627 */
#define L1E_MII_DBG_DATA            0x1E      /* h:628 */

/* =====================================================================
 * Descriptor formats (atl1e.h)
 * ===================================================================== */
/* Transmit packet descriptor - 16 bytes (atl1e.h:165-169) */
typedef struct {
    u64 buffer_addr;       /* word 0/1: DMA address of the frame            */
    u32 word2;             /* BUFLEN 13:0 | DMAINT 14 | PKTINT 15 | VLAN 31:16 (h:105-114) */
    u32 word3;             /* EOP 0 | IP_VERSION 1 | INS_VL_TAG 2 | CSUM bits (h:115-157) */
} l1e_tpd_t;
#define L1E_TPD_BUFLEN_MASK    0x3FFF
#define L1E_TPD_EOP            (1u << 0)

/* Receive return status - 16 bytes ahead of every frame (atl1e.h:215-222) */
typedef struct {
    u16 seq_num;
    u16 hash_lo;
    u32 word1;             /* PKT_SIZE 29:16, RX_CSUM 15:0 (h:178-181) */
    u16 pkt_flag;          /* RRS_IS_* (h:186-200) */
    u16 err_flag;          /* RRS_ERR_* (h:202-211) */
    u16 hash_hi;
    u16 vtag;
} l1e_rrs_t;
#define L1E_RRS_PKT_SIZE_SHIFT 16
#define L1E_RRS_PKT_SIZE_MASK  0x3FFF
#define L1E_RRS_IS_ERR_FRAME   0x0200
#define L1E_RRS_IS_VLAN_TAG    0x0100
#define L1E_RRS_ERR_BAD_CRC    0x0001
#define L1E_RRS_ERR_CODE       0x0002
#define L1E_RRS_ERR_DRIBBLE    0x0004
#define L1E_RRS_ERR_TRUNC      0x0020
#define L1E_RRS_ERR_DES_ADDR   0x0200

/* =====================================================================
 * Device state
 * ===================================================================== */
typedef enum { l1e_l1e = 0, l1e_l2e_revA = 1, l1e_l2e_revB = 2 } l1e_kind_t;

#define L1E_TX_RING_SIZE   256
#define L1E_MAX_FRAME      1522          /* 1500 + 14 + 4 (VLAN) + 4 (FCS) */
#define L1E_RX_PAGE_SIZE   1536          /* real_page_size = roundup(1522, 32) (m:725-729) */
#define L1E_RRS_SIZE       16

typedef struct {
    u8  *addr;             /* FIFO page (identity mapped, < 4 GiB)          */
    u32 *woff;             /* mailbox the NIC writes its write offset into   */
    u32 roff;              /* software read offset                          */
} l1e_rx_page_t;

typedef struct {
    volatile u8 *mmio;
    u8   bus, dev, func;
    int  up;
    u8   mac[6];
    u8   revision;
    u16 device_id;
    l1e_kind_t kind;
    int  gigabit_capable;  /* athr_l1e advertises 1000BASE-T (hw.c:341-344) */
    u32 intr_mask;
    u8  tx_dmar_block;     /* PCIe read-request block (atl1e_configure_tx)   */
    u8  tx_dmaw_block;     /* PCIe max payload block                         */

    drv_net_dma_t dma;
    l1e_tpd_t *tpd_ring;
    u8  **tx_buf;              /* [L1E_TX_RING_SIZE] carved at setup */
    u16  tx_prod, tx_cons;

    l1e_rx_page_t rx_page[2];
    int  rx_using;
    u16  rx_nxseq;

    u8   irq_mode, irq_vector;
    u16  num_msix_vectors;
    u32  irq_rx, irq_tx, irq_other;

    u64  tx_packets, rx_packets, rx_dropped, tx_errors;
    int  link_up;
} l1e_dev_t;

static l1e_dev_t g_l1e;

static const struct { u16 did; l1e_kind_t kind; const char *name; } l1e_ids[] = {
    { L1E_DEV_L1E, l1e_l1e,     "AR8121/AR8113 L1E Gigabit" },
    { L1E_DEV_L2E, l1e_l2e_revA, "AR8113 L2E Fast"           },
};

/* =====================================================================
 * MMIO + timing
 * ===================================================================== */
static inline u32 l1e_r32(l1e_dev_t *d, u32 off) { return *(volatile u32 *)(d->mmio + off); }
static inline u16 l1e_r16(l1e_dev_t *d, u32 off) { return *(volatile u16 *)(d->mmio + off); }
static inline void l1e_w32(l1e_dev_t *d, u32 off, u32 v) { *(volatile u32 *)(d->mmio + off) = v; }
static inline void l1e_w16(l1e_dev_t *d, u32 off, u16 v) { *(volatile u16 *)(d->mmio + off) = v; }
static inline void l1e_w8(l1e_dev_t *d, u32 off, u8 v) { *(volatile u8 *)(d->mmio + off) = v; }
static inline void l1e_flush(l1e_dev_t *d) { (void)l1e_r32(d, L1E_REG_MASTER_CTRL); }
static void l1e_delay_us(int us) {
    for (volatile int i = 0; i < us * 100; i++) { }
}
static void l1e_delay_ms(int ms) { l1e_delay_us(ms * 1000); }

/* =====================================================================
 * MDIO (atl1e_hw.c:200-263): clause-22 through REG_MDIO_CTRL.
 * ===================================================================== */
static int l1e_phy_access(l1e_dev_t *d, int write, u8 reg, u16 *val) {
    u32 v = ((u32)(reg & 0x1F) << L1E_MDIO_REG_ADDR_SHIFT) | L1E_MDIO_SUP_PREAMBLE |
            (L1E_MDIO_CLK_25_4 << L1E_MDIO_CLK_SEL_SHIFT) | L1E_MDIO_START;
    if (write) v |= (u32)(*val) & L1E_MDIO_DATA_MASK;
    else       v |= L1E_MDIO_RW_READ;
    l1e_w32(d, L1E_REG_MDIO_CTRL, v);
    for (int i = 0; i < L1E_MDIO_WAIT_TIMES; i++) {
        l1e_delay_us(2);
        u32 c = l1e_r32(d, L1E_REG_MDIO_CTRL);
        if (!(c & (L1E_MDIO_START | L1E_MDIO_BUSY))) {
            if (!write) *val = (u16)(c & L1E_MDIO_DATA_MASK);
            return 0;
        }
    }
    return -1;
}
static int l1e_phy_read(l1e_dev_t *d, u8 reg, u16 *v)  { return l1e_phy_access(d, 0, reg, v); }
static int l1e_phy_write(l1e_dev_t *d, u8 reg, u16 v)  { return l1e_phy_access(d, 1, reg, &v); }
static int l1e_phy_dbg_write(l1e_dev_t *d, u8 reg, u16 v) {
    if (l1e_phy_write(d, L1E_MII_DBG_ADDR, reg) != 0) return -1;
    return l1e_phy_write(d, L1E_MII_DBG_DATA, v);
}

/* =====================================================================
 * Station address (atl1e_hw.c:32-95)
 * ===================================================================== */
static int l1e_mac_valid(const u8 *a) {
    u32 o = (u32)a[0] | a[1] | a[2] | a[3] | a[4] | a[5];
    return o != 0 && !(a[0] & 0x01);
}
/* EEPROM load (when present) then read the station address registers. */
static int l1e_read_mac(l1e_dev_t *d) {
    /* m:atl1e_get_permanent_address - EEPROM load start bit, poll clear */
    u32 twsi = l1e_r32(d, L1E_REG_TWSI_CTRL);
    twsi |= L1E_TWSI_CTRL_SW_LDSTART;
    l1e_w32(d, L1E_REG_TWSI_CTRL, twsi);
    for (int i = 0; i < 100; i++) {                 /* AT_TWSI_EEPROM_TIMEOUT x 10 ms */
        l1e_delay_ms(10);
        if ((l1e_r32(d, L1E_REG_TWSI_CTRL) & L1E_TWSI_CTRL_SW_LDSTART) == 0) break;
    }
    u32 lo = l1e_r32(d, L1E_REG_MAC_STA_ADDR);
    u32 hi = l1e_r32(d, L1E_REG_MAC_STA_ADDR + 4);
    d->mac[0] = (u8)(hi >> 8); d->mac[1] = (u8)hi;
    d->mac[2] = (u8)(lo >> 24); d->mac[3] = (u8)(lo >> 16);
    d->mac[4] = (u8)(lo >> 8); d->mac[5] = (u8)lo;
    return l1e_mac_valid(d->mac) ? 0 : -1;
}
static void l1e_set_mac(l1e_dev_t *d, const u8 *a) {
    /* atl1e_hw_set_mac_addr: low dword = bytes 2..5, high dword = bytes 0..1 */
    l1e_w32(d, L1E_REG_MAC_STA_ADDR,
            ((u32)a[2] << 24) | ((u32)a[3] << 16) | ((u32)a[4] << 8) | a[5]);
    l1e_w32(d, L1E_REG_MAC_STA_ADDR + 4, ((u32)a[0] << 8) | a[1]);
}

/* =====================================================================
 * Reset sequences
 * ===================================================================== */
/* PCIe flow-control mode (atl1e_hw.c:265-281). */
static void l1e_init_pcie(l1e_dev_t *d) {
    u32 v = l1e_r32(d, L1E_REG_PCIE_FLOW_CTRL);
    l1e_w32(d, L1E_REG_PCIE_FLOW_CTRL, v | L1E_PCIE_FLOW_CTRL_MODE);
}
/* MAC/DMA soft reset (atl1e_hw.c:502-547). */
static int l1e_reset_hw(l1e_dev_t *d) {
    u32 cmd = driver_pci_read_config(d->bus, d->dev, d->func, 0x04);
    driver_pci_write_config(d->bus, d->dev, d->func, 0x04, cmd | 0x0007u);  /* IO+MEM+BUS_MASTER */
    l1e_w32(d, L1E_REG_MASTER_CTRL, L1E_MASTER_CTRL_LED_MODE | L1E_MASTER_CTRL_SOFT_RST);
    l1e_flush(d);
    l1e_delay_ms(2);
    /* AT_HW_MAX_IDLE_DELAY (10 ms), widened for the spin-loop timer */
    for (int i = 0; i < 200; i++) {
        if (l1e_r32(d, L1E_REG_IDLE_STATUS) == 0) return 0;
        l1e_delay_ms(1);
    }
    return -1;
}
/* PHY core reset + the reference patches (atl1e_hw.c:407-501). */
static int l1e_phy_reset(l1e_dev_t *d) {
    l1e_w16(d, L1E_REG_GPHY_CTRL, (u16)L1E_GPHY_CTRL_DEFAULT);
    l1e_flush(d);
    l1e_delay_ms(2);
    l1e_w16(d, L1E_REG_GPHY_CTRL, (u16)(L1E_GPHY_CTRL_DEFAULT | L1E_GPHY_CTRL_EXT_RESET));
    l1e_flush(d);
    l1e_delay_ms(2);
    /* p1: enable hibernation mode */
    if (l1e_phy_dbg_write(d, 0x0B, 0xBC00) != 0) return -1;
    /* p2: Class A/B for all modes */
    if (l1e_phy_dbg_write(d, 0x00, 0x02EF) != 0) return -1;
    /* p3: 10B */
    if (l1e_phy_dbg_write(d, 0x12, 0x4C04) != 0) return -1;
    /* p4: 1000T power */
    if (l1e_phy_dbg_write(d, 0x04, 0x8BBB) != 0) return -1;
    if (l1e_phy_dbg_write(d, 0x05, 0x2C46) != 0) return -1;
    l1e_delay_ms(1);
    /* Enable PHY link-change interrupt */
    return l1e_phy_write(d, L1E_MII_INT_CTRL, 0x0C00);
}
/* Advertise everything, restart autonegotiation (atl1e_hw.c:283-406). */
static int l1e_phy_init(l1e_dev_t *d) {
    u16 adv = L1E_ADVERTISE_10HALF | L1E_ADVERTISE_10FULL | L1E_ADVERTISE_100HALF |
              L1E_ADVERTISE_100FULL | L1E_ADVERTISE_PAUSE_CAP | L1E_ADVERTISE_PAUSE_ASYM;
    u16 ctl1000 = d->gigabit_capable ? L1E_ADVERTISE_1000FULL : 0;
    if (l1e_phy_write(d, L1E_MII_ADVERTISE, adv) != 0) return -1;
    if (d->kind == l1e_l1e || d->kind == l1e_l2e_revA) {
        if (l1e_phy_write(d, L1E_MII_CTRL1000, ctl1000) != 0) return -1;
    }
    /* atl1e_phy_commit */
    int rc = l1e_phy_write(d, L1E_MII_BMCR, L1E_BMCR_RESET | L1E_BMCR_ANENABLE | L1E_BMCR_ANRESTART);
    if (rc != 0) {
        /* PCIe SerDes link may be down: bounded wait for the MDIO bus */
        for (int i = 0; i < 25; i++) {
            l1e_delay_ms(1);
            if (!(l1e_r32(d, L1E_REG_MDIO_CTRL) & (L1E_MDIO_START | L1E_MDIO_BUSY))) break;
        }
        return rc;
    }
    return 0;
}

/* =====================================================================
 * Ring + MAC configuration (atl1e_main.c:886-1137)
 * ===================================================================== */
static int l1e_alloc_rings(l1e_dev_t *d) {
    drv_net_dma_init(&d->dma);
    d->tx_buf = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * L1E_TX_RING_SIZE);
    if (!d->tx_buf) return -1;
    d->tpd_ring = (l1e_tpd_t *)drv_net_dma_pages(&d->dma, 1);
    if (!d->tpd_ring) return -1;
    memset(d->tpd_ring, 0, L1E_TX_RING_SIZE * sizeof(l1e_tpd_t));
    for (int i = 0; i < L1E_TX_RING_SIZE; i++) {
        u8 *b = (u8 *)drv_net_dma_alloc(&d->dma, L1E_MAX_FRAME);
        if (!b) return -1;
        d->tx_buf[i] = b;
    }
    /* Two FIFO pages (32-byte aligned) + one write-offset mailbox per page */
    for (int i = 0; i < 2; i++) {
        u8 *b = (u8 *)drv_net_dma_alloc(&d->dma, L1E_RX_PAGE_SIZE + 32);
        if (!b) return -1;
        d->rx_page[i].addr = (u8 *)(((uintptr_t)b + 31) & ~(uintptr_t)31);
        d->rx_page[i].woff = (u32 *)drv_net_dma_alloc(&d->dma, 4);
        if (!d->rx_page[i].woff) return -1;
        *d->rx_page[i].woff = 0;
        d->rx_page[i].roff = 0;
        memset(d->rx_page[i].addr, 0, L1E_RX_PAGE_SIZE);
    }
    d->rx_using = 0;
    d->rx_nxseq = 0;
    return 0;
}
static void l1e_configure_des_ring(l1e_dev_t *d) {
    /* atl1e_configure_des_ring (m:886-927): queue 0 only, two pages */
    l1e_w32(d, L1E_REG_DESC_BASE_ADDR_HI, 0);
    l1e_w32(d, L1E_REG_TPD_BASE_ADDR_LO, (u32)(uintptr_t)d->tpd_ring);
    l1e_w32(d, L1E_REG_TPD_RING_SIZE, L1E_TX_RING_SIZE);
    l1e_w32(d, L1E_REG_HOST_TX_CMB_LO, 0);            /* no TX CMB: completion via REG_TPD_CONS_IDX */
    for (int j = 0; j < 2; j++) {
        l1e_w32(d, j ? L1E_REG_HOST_RXF0_PAGE1_LO : L1E_REG_HOST_RXF0_PAGE0_LO,
                (u32)(uintptr_t)d->rx_page[j].addr);
        l1e_w32(d, j ? L1E_REG_HOST_RXF0_MB1_LO : L1E_REG_HOST_RXF0_MB0_LO,
                (u32)(uintptr_t)d->rx_page[j].woff);
        l1e_w8(d, j ? L1E_REG_HOST_RXF0_PAGE1_VLD : L1E_REG_HOST_RXF0_PAGE0_VLD, 1);
    }
    l1e_w32(d, L1E_REG_HOST_RXFPAGE_SIZE, 0);         /* page_size = 0 in the reference */
    l1e_w32(d, L1E_REG_LOAD_PTR, 1);
}
static void l1e_configure_tx(l1e_dev_t *d) {
    /* atl1e_configure_tx (m:929-971) */
    u32 jumbo_thresh = L1E_MAX_FRAME;
    u32 dev_ctrl = l1e_r32(d, L1E_REG_DEVICE_CTRL);
    u32 dmaw_block = (dev_ctrl >> L1E_DEVICE_CTRL_MAX_PAYLOAD_SHIFT) & L1E_DEVICE_CTRL_MAX_PAYLOAD_MASK;
    u32 dmar_block = (dev_ctrl >> L1E_DEVICE_CTRL_MAX_RREQ_SZ_SHIFT) & L1E_DEVICE_CTRL_MAX_RREQ_SZ_MASK;
    if (dmaw_block > 3) dmaw_block = 3;
    if (dmar_block > 3) dmar_block = 3;
    d->tx_dmaw_block = dmaw_block;
    d->tx_dmar_block = dmar_block;
    if (d->kind != l1e_l2e_revB) {
        l1e_w16(d, L1E_REG_TX_EARLY_TH, (u16)((jumbo_thresh + 7) >> 3));
    }
    static const u16 pay_load_size[6] = { 128, 256, 512, 1024, 2048, 4096 };
    if (d->kind != l1e_l2e_revB)
        l1e_w16(d, L1E_REG_TXQ_CTRL + 2, pay_load_size[dmar_block]);
    l1e_w16(d, L1E_REG_TXQ_CTRL,
            (u16)(((5 & L1E_TXQ_CTRL_NUM_TPD_BURST_MASK) << L1E_TXQ_CTRL_NUM_TPD_BURST_SHIFT) |
                  L1E_TXQ_CTRL_ENH_MODE | L1E_TXQ_CTRL_EN));
}
static void l1e_configure_rx(l1e_dev_t *d) {
    /* atl1e_configure_rx (m:973-1021) */
    if (d->kind != l1e_l2e_revB) {
        u32 rx_jumbo_th = (L1E_MAX_FRAME + 7) >> 3;   /* (mtu + 14 + 4 + 4 + 7) >> 3 (m:602-603) */
        l1e_w16(d, L1E_REG_RXQ_JMBOSZ_RRDTIM,
                (u16)(((rx_jumbo_th & L1E_RXQ_JMBOSZ_TH_MASK) << 0) | (1u << L1E_RXQ_JMBO_LKAH_SHIFT)));
        u32 rxf_len = l1e_r32(d, L1E_REG_SRAM_RXF_LEN);
        u32 hi = rxf_len * 4 / 5, lo = rxf_len / 5;
        l1e_w32(d, L1E_REG_RXQ_RXF_PAUSE_THRESH,
                ((hi & L1E_RXQ_RXF_PAUSE_TH_HI_MASK) << 0) | ((lo & 0xFFFu) << L1E_RXQ_RXF_PAUSE_TH_LO_SHIFT));
    }
    l1e_w32(d, L1E_REG_IDT_TABLE, 0);                 /* indirect_tab = 0 (m:1000) */
    l1e_w32(d, L1E_REG_BASE_CPU_NUMBER, 0);
    /* rrs_type = atl1e_rrs_disable: no HASH bits, no RSS mode (m:1003-1017) */
    l1e_w32(d, L1E_REG_RXQ_CTRL, L1E_RXQ_CTRL_IPV6_XSUM_VERIFY_EN | L1E_RXQ_CTRL_PBA_ALIGN_32 |
                                   L1E_RXQ_CTRL_CUT_THRU_EN | L1E_RXQ_CTRL_EN);
}
static void l1e_configure_dma(l1e_dev_t *d) {
    /* atl1e_configure_dma (m:1023-1043) */
    l1e_w32(d, L1E_REG_DMA_CTRL,
            L1E_DMA_CTRL_RXCMB_EN |
            ((u32)(d->tx_dmar_block & 7) << L1E_DMA_CTRL_DMAR_BURST_LEN_SHIFT) |
            ((u32)(d->tx_dmaw_block & L1E_DMA_CTRL_DMAW_BURST_LEN_MASK) << L1E_DMA_CTRL_DMAW_BURST_LEN_SHIFT) |
            L1E_DMA_CTRL_DMAR_REQ_PRI | L1E_DMA_CTRL_DMAR_OUT_ORDER |
            (15u << L1E_DMA_CTRL_DMAR_DLY_CNT_SHIFT) | (4u << L1E_DMA_CTRL_DMAW_DLY_CNT_SHIFT));
}
static int l1e_configure(l1e_dev_t *d) {
    /* atl1e_configure (m:1083-1141) */
    l1e_w32(d, L1E_REG_ISR, 0xFFFFFFFFu);             /* clear interrupt status */
    l1e_set_mac(d, d->mac);
    l1e_w32(d, L1E_REG_RX_HASH_TABLE, 0);             /* no multicast hash entries */
    l1e_w32(d, L1E_REG_RX_HASH_TABLE + 4, 0);
    l1e_w32(d, L1E_REG_WOL_CTRL, 0);
    l1e_configure_des_ring(d);
    /* interrupt moderation timer: imt = 0 in the reference (no moderation) */
    l1e_w16(d, L1E_REG_IRQ_MODU_TIMER_INIT, 0);
    l1e_w16(d, L1E_REG_IRQ_MODU_TIMER2_INIT, 0);
    l1e_w32(d, L1E_REG_MASTER_CTRL,
            L1E_MASTER_CTRL_LED_MODE | L1E_MASTER_CTRL_ITIMER_EN | L1E_MASTER_CTRL_ITIMER2_EN);
    /* rx/tx thresholds that trigger an interrupt (m:611-617) */
    l1e_w16(d, L1E_REG_TRIG_RRD_THRESH, 1);
    l1e_w16(d, L1E_REG_TRIG_TPD_THRESH, (u16)(L1E_TX_RING_SIZE / 2));
    l1e_w16(d, L1E_REG_TRIG_RXTIMER, 4);
    l1e_w16(d, L1E_REG_TRIG_TXTIMER, 0);
    l1e_w16(d, L1E_REG_CMBDISDMA_TIMER, 50000u & 0xFFFFu);   /* ict 100 ms */
    l1e_w32(d, L1E_REG_MTU, L1E_MAX_FRAME);
    l1e_configure_tx(d);
    l1e_configure_rx(d);
    l1e_configure_dma(d);
    l1e_w32(d, L1E_REG_SMB_STAT_TIMER, 200000);
    if (l1e_r32(d, L1E_REG_ISR) & L1E_ISR_PHY_LINKDOWN) return -1;
    return 0;
}
static void l1e_setup_mac_ctrl(l1e_dev_t *d) {
    /* atl1e_setup_mac_ctrl (m:1045-1071) + atl1e_get_speed_and_duplex (hw.c:583-616) */
    u16 pssr = 0;
    int have = (l1e_phy_read(d, L1E_MII_PSSR, &pssr) == 0) && (pssr & L1E_PSSR_SPD_DPLX_RESOLVED);
    u32 mac = L1E_MAC_CTRL_TX_EN | L1E_MAC_CTRL_RX_EN | L1E_MAC_CTRL_TX_FLOW | L1E_MAC_CTRL_RX_FLOW |
              L1E_MAC_CTRL_ADD_CRC | L1E_MAC_CTRL_PAD | (7u << L1E_MAC_CTRL_PRMLEN_SHIFT) |
              L1E_MAC_CTRL_BC_EN;
    if (!have || (pssr & L1E_PSSR_DPLX)) mac |= L1E_MAC_CTRL_DUPLX;
    u32 speed = (have && ((pssr & L1E_PSSR_SPEED) == L1E_PSSR_1000MBS)) ?
                L1E_MAC_CTRL_SPEED_1000 : L1E_MAC_CTRL_SPEED_10_100;
    mac = (mac & ~L1E_MAC_CTRL_SPEED_MASK) | (speed << L1E_MAC_CTRL_SPEED_SHIFT);
    l1e_w32(d, L1E_REG_MAC_CTRL, mac);
}

/* =====================================================================
 * Interrupt routing (WP-09a bus layer)
 * ===================================================================== */
static void l1e_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    l1e_dev_t *d = (l1e_dev_t *)ctx;
    if (!d || !d->up) return;
    for (int work = 0; work < 10; work++) {           /* AT_MAX_INT_WORK (atl1e.h:91) */
        u32 status = l1e_r32(d, L1E_REG_ISR) & d->intr_mask;
        if (status == 0 || (status & L1E_ISR_DIS_INT)) break;
        u16 dummy = 0;
        if (status & L1E_ISR_GPHY) (void)l1e_phy_read(d, L1E_MII_INT_STATUS, &dummy);  /* clear PHY int */
        l1e_w32(d, L1E_REG_ISR, status | L1E_ISR_DIS_INT);                            /* ack */
        if (status & L1E_ISR_RX_PKT) d->irq_rx++;
        else if (status & L1E_ISR_TX_PKT) d->irq_tx++;
        else d->irq_other++;
    }
    l1e_w32(d, L1E_REG_ISR, 0);                       /* re-arm */
    l1e_flush(d);
}
static void l1e_irq_setup(l1e_dev_t *d) {
    wp11c_irq_setup(d->bus, d->dev, d->func, l1e_irq_handler, d, "l1e",
                     &d->irq_mode, &d->irq_vector, &d->num_msix_vectors);
}
static void l1e_irq_enable(l1e_dev_t *d) {
    /* IMR_NORMAL_MASK (h:570-581) */
    d->intr_mask = L1E_ISR_SMB | L1E_ISR_TXF_UN | L1E_ISR_HW_RXF_OV | L1E_ISR_HOST_RXF0_OV |
                   L1E_ISR_MANUAL | L1E_ISR_GPHY | L1E_ISR_GPHY_LPW | L1E_ISR_DMAR_TO_RST |
                   L1E_ISR_DMAW_TO_RST | L1E_ISR_PHY_LINKDOWN | L1E_ISR_RX_PKT | L1E_ISR_TX_PKT;
    if (d->irq_mode == 0) { l1e_w32(d, L1E_REG_IMR, 0); return; }
    l1e_w32(d, L1E_REG_ISR, 0x7FFFFFFFu);
    l1e_w32(d, L1E_REG_IMR, d->intr_mask);
    l1e_flush(d);
}

/* =====================================================================
 * Framework operations
 * ===================================================================== */
static int l1e_ops_send(driver_nic_device_t *ndev, const void *buf, int len);
static int l1e_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen);
static int l1e_ops_link(driver_nic_device_t *ndev);
static int l1e_ops_mac(driver_nic_device_t *ndev, u8 mac[6]);
static int l1e_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]);

static const driver_nic_ops_t l1e_nic_ops = {
    .send        = l1e_ops_send,
    .recv        = l1e_ops_recv,
    .link_status = l1e_ops_link,
    .get_mac     = l1e_ops_mac,
    .set_mac     = l1e_ops_set_mac,
};
static int l1e_get_queue_info(driver_nic_device_t *ndev, nic_queue_info_t *out) {
    (void)ndev;
    if (!out || !g_l1e.up) return -1;
    out->num_tx_queues = 1;
    out->num_rx_queues = 1;
    out->num_msix_vectors = g_l1e.num_msix_vectors;
    out->rss_enabled = 0;                              /* see capability facts above */
    out->rss_table_size = 0;
    out->rss_key_len = 0;
    out->rss_type = 0;
    out->queue_rx[0] = g_l1e.rx_packets;
    out->queue_tx[0] = g_l1e.tx_packets;
    for (int q = 1; q < NIC_MAX_QUEUES; q++) { out->queue_rx[q] = 0; out->queue_tx[q] = 0; }
    return 0;
}
static int l1e_get_irq_info(driver_nic_device_t *ndev, nic_irq_info_t *out) {
    (void)ndev;
    if (!out || !g_l1e.up) return -1;
    wp11c_irq_info(g_l1e.irq_mode, g_l1e.irq_vector, out);
    return 0;
}
static const driver_nic_ops_ext_t g_l1e_ext_ops = {
    .get_queue_info = l1e_get_queue_info,
    .get_irq_info   = l1e_get_irq_info,
};

static int l1e_setup(l1e_dev_t *d, u8 bus, u8 dev, u8 func) {
    memset(d, 0, sizeof(*d));
    d->bus = bus; d->dev = dev; d->func = func;
    u32 raw = driver_pci_read_config(bus, dev, func, 0x10);
    if (!raw || (raw & 0x1)) return -1;
    u32 bar0 = driver_pci_read_bar(bus, dev, func, 0);
    if (!bar0) return -1;
    d->mmio = (volatile u8 *)(uintptr_t)(bar0 & 0xFFFFFFF0u);
    u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
    d->device_id = (u16)(ids >> 16);
    d->revision = (u8)(driver_pci_read_config(bus, dev, func, 0x08) & 0xFFu);
    d->kind = l1e_l1e;
    for (unsigned i = 0; i < sizeof(l1e_ids) / sizeof(l1e_ids[0]); i++)
        if (l1e_ids[i].did == d->device_id) { d->kind = l1e_ids[i].kind; break; }
    /* nic type detection (m:583-590): revision >= 0xF0 -> L2E revB */
    if (d->revision >= 0xF0) d->kind = l1e_l2e_revB;
    else if (!(l1e_r32(d, L1E_REG_PHY_STATUS) & L1E_PHY_STATUS_100M) && d->kind != l1e_l1e)
        d->kind = l1e_l2e_revA;
    /* gigabit parts advertise 1000BASE-T (hw.c:341-344) */
    d->gigabit_capable = (d->kind == l1e_l1e);
    u32 cs = driver_pci_read_config(bus, dev, func, 0x04);
    driver_pci_write_config(bus, dev, func, 0x04, cs | 0x0007u);

    /* Reference order (m:atl1e_up + atl1e_open): PCIe init, MAC reset,
     * PHY reset + autonegotiation, station address, rings, configure. */
    l1e_init_pcie(d);
    if (l1e_reset_hw(d) != 0) return -1;
    if (l1e_read_mac(d) != 0) {
        d->mac[0] = 0x02; d->mac[1] = 0x00; d->mac[2] = 0x5C;
        d->mac[3] = bus; d->mac[4] = dev; d->mac[5] = func;
    }
    if (l1e_phy_reset(d) != 0) return -1;
    if (l1e_phy_init(d) != 0) return -1;
    if (l1e_alloc_rings(d) != 0) {
        if (d->dma.over4g)
            screen_console_puts(l0_tr_("net_atl1e_dma_memory_above_gib_refused"));
        return -1;
    }
    d->tx_prod = d->tx_cons = 0;
    if (l1e_configure(d) != 0) return -1;
    l1e_irq_setup(d);
    l1e_setup_mac_ctrl(d);
    l1e_irq_enable(d);
    d->up = 1;
    /* trigger the first link check (m:atl1e_up: MASTER_CTRL_MANUAL_INT) */
    l1e_w32(d, L1E_REG_MASTER_CTRL,
            l1e_r32(d, L1E_REG_MASTER_CTRL) | L1E_MASTER_CTRL_MANUAL_INT);
    return 0;
}

int atl1e_init(driver_pci_dev_t *pdev) {
    if (g_l1e.up) return 0;
    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
        int known = 0;
        for (unsigned i = 0; i < sizeof(l1e_ids) / sizeof(l1e_ids[0]); i++)
            if ((u16)(ids & 0xFFFF) == L1E_VENDOR && (u16)(ids >> 16) == l1e_ids[i].did) { known = 1; break; }
        if (!known) return -1;
    } else {
        int found = 0;
        for (unsigned i = 0; i < sizeof(l1e_ids) / sizeof(l1e_ids[0]) && !found; i++)
            if (driver_pci_find_device(L1E_VENDOR, l1e_ids[i].did, &bus, &dev, &func) == 0)
                found = 1;
        if (!found) return -1;
    }
    if (l1e_setup(&g_l1e, bus, dev, func) != 0) {
        screen_console_puts(l0_tr_("net_atl1e_init_failed"));
        return -1;
    }
    return wp11c_register("atl1e", NIC_TYPE_ATL1E, g_l1e.mac, bus, dev, func, L1E_VENDOR, g_l1e.device_id, &g_l1e,
                          &l1e_nic_ops, &g_l1e_ext_ops, "net_atl1e_l_e_at", g_l1e.irq_mode) >= 0 ? 0 : -1;
}

static int l1e_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    l1e_dev_t *d = &g_l1e;
    if (!d->up || !buf || len <= 0 || len > L1E_MAX_FRAME) return -1;
    u16 hw_c = l1e_r16(d, L1E_REG_TPD_CONS_IDX);
    if (hw_c != d->tx_cons) d->tx_cons = hw_c;
    if ((u16)((d->tx_prod - d->tx_cons) % L1E_TX_RING_SIZE) >= L1E_TX_RING_SIZE - 1) {
        d->tx_errors++;
        return -1;
    }
    u16 slot = d->tx_prod;
    u8 *dma = d->tx_buf[slot];
    memcpy(dma, buf, (usize)len);
    l1e_tpd_t *t = &d->tpd_ring[slot];
    t->buffer_addr = (u64)(uintptr_t)dma;
    t->word2 = (u32)len & L1E_TPD_BUFLEN_MASK;
    t->word3 = L1E_TPD_EOP;                          /* single-TPD frame: EOP on the last TPD (m:1845) */
    __asm__ volatile("sfence" ::: "memory");
    d->tx_prod = (u16)((d->tx_prod + 1) % L1E_TX_RING_SIZE);
    l1e_w32(d, L1E_REG_MB_TPD_PROD_IDX, d->tx_prod);  /* doorbell (m:1860) */
    for (int spin = 0; spin < 20000; spin++) {
        if (l1e_r16(d, L1E_REG_TPD_CONS_IDX) == d->tx_prod) {
            d->tx_cons = d->tx_prod;
            d->tx_packets++;
            return len;
        }
        l1e_delay_us(10);
    }
    d->tx_errors++;
    return -1;
}
/* Recycle the FIFO page just drained (m:1478-1491). */
static void l1e_rx_page_release(l1e_dev_t *d) {
    l1e_rx_page_t *p = &d->rx_page[d->rx_using];
    p->roff = 0;
    *p->woff = 0;
    __asm__ volatile("sfence" ::: "memory");
    l1e_w8(d, d->rx_using ? L1E_REG_HOST_RXF0_PAGE1_VLD : L1E_REG_HOST_RXF0_PAGE0_VLD, 1);
    d->rx_using ^= 1;
}
static int l1e_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    l1e_dev_t *d = &g_l1e;
    if (!d->up || !buf) return -1;
    l1e_rx_page_t *p = &d->rx_page[d->rx_using];
    u32 wr = *(volatile u32 *)p->woff;
    if (p->roff >= wr) return 0;                       /* nothing in this page */
    l1e_rrs_t *rrs = (l1e_rrs_t *)(p->addr + p->roff);
    u32 size = (rrs->word1 >> L1E_RRS_PKT_SIZE_SHIFT) & L1E_RRS_PKT_SIZE_MASK;
    int len = 0;
    if (rrs->seq_num != d->rx_nxseq) {
        d->rx_dropped++;
    } else if ((rrs->pkt_flag & L1E_RRS_IS_ERR_FRAME) &&
               (rrs->err_flag & (L1E_RRS_ERR_BAD_CRC | L1E_RRS_ERR_DRIBBLE | L1E_RRS_ERR_CODE | L1E_RRS_ERR_TRUNC))) {
        d->rx_dropped++;
    } else if (size >= 14 + 4 && size <= L1E_RX_PAGE_SIZE - L1E_RRS_SIZE) {
        u32 payload = size - 4;                        /* strip FCS (m:1444-1445) */
        if ((int)payload > maxlen) payload = (u32)maxlen;
        memcpy(buf, p->addr + p->roff + L1E_RRS_SIZE, (usize)payload);
        len = (int)payload;
        d->rx_packets++;
    } else {
        d->rx_dropped++;
    }
    d->rx_nxseq++;
    /* page_size = 0 in the reference: the page is recycled after every frame */
    l1e_rx_page_release(d);
    return len;
}
static int l1e_ops_link(driver_nic_device_t *ndev) {
    (void)ndev;
    l1e_dev_t *d = &g_l1e;
    if (!d->up) return -1;
    u16 bmsr = 0;
    if (l1e_phy_read(d, L1E_MII_BMSR, &bmsr) != 0) return -1;
    if (l1e_phy_read(d, L1E_MII_BMSR, &bmsr) != 0) return -1;    /* BMSR is read twice (atl1e_check_link) */
    d->link_up = (bmsr & L1E_BMSR_LSTATUS) ? 1 : 0;
    if (d->link_up) l1e_setup_mac_ctrl(d);                       /* re-apply speed/duplex on link change */
    return d->link_up;
}
static int l1e_ops_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    (void)ndev;
    if (!mac) return -1;
    for (int k = 0; k < 6; k++) mac[k] = g_l1e.mac[k];
    return 0;
}
static int l1e_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]) {
    (void)ndev;
    l1e_dev_t *d = &g_l1e;
    if (!mac || !d->up || !l1e_mac_valid(mac)) return -1;
    l1e_set_mac(d, mac);
    u8 rd[6];
    u32 lo = l1e_r32(d, L1E_REG_MAC_STA_ADDR), hi = l1e_r32(d, L1E_REG_MAC_STA_ADDR + 4);
    rd[0] = (u8)(hi >> 8); rd[1] = (u8)hi; rd[2] = (u8)(lo >> 24);
    rd[3] = (u8)(lo >> 16); rd[4] = (u8)(lo >> 8); rd[5] = (u8)lo;
    for (int k = 0; k < 6; k++) if (rd[k] != mac[k]) return -1;
    for (int k = 0; k < 6; k++) d->mac[k] = mac[k];
    return 0;
}

/* ---- file-local driver identity, collected by the framework ---- */
static int nic_probe_atl1e(void) { return atl1e_init(NULL); }
static const nic_drv_ops_t g_nic_probe_atl1e = { nic_probe_atl1e };
OC_DRIVER_DECL("nic", "atl1e", &g_nic_probe_atl1e, "Atheros L1E/L2E AR8121/AR8113 (atl1e)");
