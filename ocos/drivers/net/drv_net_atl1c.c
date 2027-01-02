/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11c-wired-nics-other
 * File: drivers/net/drv_net_atl1c.c
 * Purpose: Qualcomm Atheros L1C / L2C / L1D family (atl1c): AR8131,
 *          AR8132, AR8151 v1/v2, AR8152 v1/v2 - one TX queue (TPD
 *          priority 0), one RX queue (RFD/RRD pair 0), MSI through the
 *          WP-09a bus layer.
 *
 * Basis (B level - no official register manual is public; the A-level
 * search record is in the package verification record):
 *   Linux 6.12.124  drivers/net/ethernet/atheros/atl1c/
 *     atl1c.h      - descriptor formats (cited per field)
 *     atl1c_hw.h   - register map (cited per define as "h:")
 *     atl1c_hw.c   - PHY reset, MDIO access, link status (cited per function)
 *     atl1c_main.c - reset, ring setup, configuration, RX/TX, interrupt
 *   Only hardware facts were taken; the implementation is independent and
 *   Apache 2.0 (no GPL text copied).
 *
 * Honesty statement (真机待验): no QEMU model, no AR81xx hardware.  Every
 * hardware interaction is source-verified against the reference only.
 *
 * Capability facts:
 *   - The silicon exposes up to four RFD/RRD queue pairs (h:530-541) and
 *     four TPD priority queues (h:544-547); the reference driver runs ONE
 *     RX queue and ONE TX queue (AT_DEF_RECEIVE_QUEUE 1, atl1c.h:65,
 *     adapter->tx_queue_count = 1 in atl1c_sw_init) with RSS disabled
 *     (RXQ.RSS_MODE_DIS) and the indirection table register untouched.
 *     Multi-queue / RSS steering is therefore NOT APPLICABLE to the
 *     configuration implemented here, exactly as in the reference; this
 *     driver reports one RX and one TX queue.
 *   - Interrupts: the reference enables MSI (pci_enable_msi in
 *     atl1c_request_irq); this driver asks the bus layer for MSI (MSI-X
 *     when a future part advertises it), falling back to polling.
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
 * Register map (BAR0).  "h:" = atl1c_hw.h line.
 * ===================================================================== */
#define L1C_REG_DEVICE_CAP          0x005C   /* h:69  */
#define L1C_REG_LINK_CTRL           0x0068   /* h:75  */
#define L1C_REG_PCIE_IND_ACC_ADDR   0x0080   /* h:80  */
#define L1C_REG_PCIE_IND_ACC_DATA   0x0084   /* h:81  */
#define L1C_REG_PCIE_DEV_MISC_CTRL  0x021C   /* h:102 */
#define L1C_REG_TWSI_CTRL           0x0218   /* h:89  */
#define L1C_REG_PCIE_PHYMISC        0x1000   /* h:109 */
#define L1C_REG_PCIE_PHYMISC2       0x1004   /* h:114 */
#define L1C_REG_DMA_DBG             0x1114   /* h:125 */
#define  L1C_DMA_DBG_VENDOR_MSG     (1u << 0) /* main.c atl1c_pcie_patch */
#define L1C_REG_LTSSM_ID_CTRL       0x12FC   /* h:187 */
#define  L1C_LTSSM_ID_EN_WRO        0x1000u   /* h:188 */
#define L1C_REG_PM_CTRL             0x12F8   /* h:141 */
#define  L1C_PM_CTRL_L0S_BUFSRX_EN  (1u << 28) /* h:145 */
#define  L1C_PM_CTRL_ASPM_L0S_EN    (1u << 12) /* h:161 */
#define  L1C_PM_CTRL_ASPM_L1_EN     (1u << 3)  /* h:168 */
#define L1C_REG_MASTER_CTRL         0x1400   /* h:192 */
#define  L1C_MASTER_CTRL_INT_RDCLR  (1u << 14) /* h:198 */
#define  L1C_MASTER_CTRL_CLK_SEL_DIS (1u << 12) /* h:199 */
#define  L1C_MASTER_CTRL_RX_ITIMER_EN (1u << 11) /* h:201 */
#define  L1C_MASTER_CTRL_TX_ITIMER_EN (1u << 10) /* h:202 */
#define  L1C_MASTER_CTRL_SA_TIMER_EN (1u << 7) /* h:205 */
#define  L1C_MASTER_CTRL_OOB_DIS    (1u << 6)  /* h:206 */
#define  L1C_MASTER_CTRL_WAKEN_25M  (1u << 5)  /* h:207 */
#define  L1C_MASTER_CTRL_SOFT_RST   (1u << 0)  /* h:213 */
#define L1C_REG_IRQ_MODRT_TIMER_INIT 0x1408   /* h:219 */
#define L1C_REG_GPHY_CTRL           0x140C   /* h:224 */
#define  L1C_GPHY_CTRL_100AB_EN     (1u << 17) /* h:227 */
#define  L1C_GPHY_CTRL_PWDOWN_HW    (1u << 14) /* h:229 */
#define  L1C_GPHY_CTRL_PHY_PLL_ON   (1u << 13) /* h:230 */
#define  L1C_GPHY_CTRL_SEL_ANA_RST  (1u << 12) /* h:231 */
#define  L1C_GPHY_CTRL_HIB_PULSE    (1u << 11) /* h:232 */
#define  L1C_GPHY_CTRL_HIB_EN       (1u << 10) /* h:233 */
#define  L1C_GPHY_CTRL_PHY_IDDQ     (1u << 7)  /* h:235 */
#define  L1C_GPHY_CTRL_GATE_25M_EN  (1u << 5)  /* h:237 */
#define  L1C_GPHY_CTRL_LED_MODE     (1u << 2)  /* h:240 */
#define  L1C_GPHY_CTRL_EXT_RESET    (1u << 0)  /* h:242 */
#define  L1C_GPHY_CTRL_EXT_RST_TO   80         /* h:243 (800 us) */
#define L1C_REG_IDLE_STATUS         0x1410   /* h:253 */
#define  L1C_IDLE_STATUS_TXQ_BUSY   (1u << 3)  /* h:262 */
#define  L1C_IDLE_STATUS_RXQ_BUSY   (1u << 2)  /* h:263 */
#define  L1C_IDLE_STATUS_TXMAC_BUSY (1u << 1)  /* h:264 */
#define  L1C_IDLE_STATUS_RXMAC_BUSY (1u << 0)  /* h:265 */
#define L1C_REG_MDIO_CTRL           0x1414   /* h:272 */
#define  L1C_MDIO_CTRL_MODE_EXT     (1u << 30) /* h:273 */
#define  L1C_MDIO_CTRL_BUSY         (1u << 27) /* h:276 */
#define  L1C_MDIO_CTRL_CLK_SEL_SHIFT 24        /* h:278 */
#define  L1C_MDIO_CTRL_CLK_25_4     0          /* h:279 */
#define  L1C_MDIO_CTRL_START        (1u << 23) /* h:286 */
#define  L1C_MDIO_CTRL_SPRES_PRMBL  (1u << 22) /* h:287 */
#define  L1C_MDIO_CTRL_OP_READ      (1u << 21) /* h:288 */
#define  L1C_MDIO_CTRL_REG_SHIFT    16         /* h:290 */
#define  L1C_MDIO_CTRL_DATA_MASK    0xFFFFu    /* h:291 */
#define L1C_REG_MDIO_EXTN           0x1448   /* h:296 */
#define  L1C_MDIO_EXTN_DEVAD_SHIFT  16         /* h:300 */
#define L1C_REG_SERDES              0x1424   /* h:321 */
#define  L1C_SERDES_PHY_CLK_SLOWDOWN  (1u << 18) /* h:322-323 (bit map as atl1c) */
#define  L1C_SERDES_MAC_CLK_SLOWDOWN  (1u << 17)
#define L1C_REG_LPI_CTRL            0x1440   /* h:347 */
#define L1C_REG_MAC_CTRL            0x1480   /* h:365 */
#define  L1C_MAC_CTRL_SPEED_MODE_SW (1u << 30) /* h:366 */
#define  L1C_MAC_CTRL_HASH_ALG_CRC32 (1u << 29) /* h:367 */
#define  L1C_MAC_CTRL_SINGLE_PAUSE_EN (1u << 28) /* h:368 */
#define  L1C_MAC_CTRL_BC_EN         (1u << 26) /* h:370 */
#define  L1C_MAC_CTRL_RX_CHKSUM_EN  (1u << 24) /* h:372 */
#define  L1C_MAC_CTRL_SPEED_10_100  1          /* h:376 */
#define  L1C_MAC_CTRL_SPEED_1000    2          /* h:377 */
#define  L1C_MAC_CTRL_SPEED_SHIFT   20         /* h:375 */
#define  L1C_MAC_CTRL_TX_PAUSE      (1u << 16) /* h:381 */
#define  L1C_MAC_CTRL_PROMIS_EN     (1u << 15) /* h:382 */
#define  L1C_MAC_CTRL_RMV_VLAN      (1u << 14) /* h:383 */
#define  L1C_MAC_CTRL_PRMLEN_SHIFT  10         /* h:385 */
#define  L1C_MAC_CTRL_LENCHK        (1u << 8)  /* h:388 */
#define  L1C_MAC_CTRL_PAD           (1u << 7)  /* h:389 */
#define  L1C_MAC_CTRL_ADD_CRC       (1u << 6)  /* h:390 */
#define  L1C_MAC_CTRL_DUPLX         (1u << 5)  /* h:391 */
#define  L1C_MAC_CTRL_RX_FLOW       (1u << 3)  /* h:393 */
#define  L1C_MAC_CTRL_TX_FLOW       (1u << 2)  /* h:394 */
#define  L1C_MAC_CTRL_RX_EN         (1u << 1)  /* h:395 */
#define  L1C_MAC_CTRL_TX_EN         (1u << 0)  /* h:396 */
#define L1C_REG_MAC_STA_ADDR        0x1488   /* h:412 (two dwords) */
#define L1C_REG_RX_HASH_TABLE       0x1490   /* h:415 */
#define L1C_REG_MTU                 0x149C   /* h:435 */
#define L1C_REG_WOL_CTRL            0x14A0   /* h:438 */
#define L1C_REG_SRAM_RXF_LEN        0x1524   /* h:511 */
#define L1C_REG_SRAM_TXF_LEN        0x152C   /* h:513 */
#define L1C_REG_SRAM_RXF_ADDR       0x1520   /* h:510 */
#define L1C_REG_SRAM_RFD0_INFO      0x1500   /* h:493 */
#define L1C_REG_SRAM_TXF_ADDR       0x1528   /* h:512 */
#define L1C_REG_SRAM_TRD_ADDR       0x1518   /* h:501 */
#define L1C_REG_TXF_WATER_MARK      0x1598   /* h:590 region (atl1c_configure_des_ring) */
#define L1C_REG_LOAD_PTR            0x1534   /* h:520 */
#define L1C_REG_RX_BASE_ADDR_HI     0x1540   /* h:528 */
#define L1C_REG_TX_BASE_ADDR_HI     0x1544   /* h:529 */
#define L1C_REG_RFD0_HEAD_ADDR_LO   0x1550   /* h:530 */
#define L1C_REG_RFD_RING_SIZE       0x1560   /* h:534 */
#define L1C_REG_RX_BUF_SIZE         0x1564   /* h:536 */
#define L1C_REG_RRD0_HEAD_ADDR_LO   0x1568   /* h:538 */
#define L1C_REG_RRD_RING_SIZE       0x1578   /* h:542 */
#define L1C_REG_TPD_PRI0_ADDR_LO    0x1580   /* h:545 */
#define L1C_REG_TPD_RING_SIZE       0x1584   /* h:549 */
#define L1C_REG_TXQ_CTRL            0x1590   /* h:553 */
#define  L1C_TXQ_TXF_BURST_NUM_SHIFT 16       /* h:555 */
#define  L1C_L1C_TXQ_TXF_BURST_PREF  0x200    /* h:556 */
#define  L1C_L2CB_TXQ_TXF_BURST_PREF 0x40     /* h:557 */
#define  L1C_TXQ_CTRL_LS_8023_EN    (1u << 7) /* h:559 */
#define  L1C_TXQ_CTRL_ENH_MODE      (1u << 6) /* h:560 */
#define  L1C_TXQ_CTRL_EN            (1u << 5) /* h:561 */
#define  L1C_TXQ_CTRL_IP_OPTION_EN  (1u << 4) /* h:562 */
#define  L1C_TXQ_NUM_TPD_BURST_DEF  5         /* h:565 */
#define L1C_REG_TX_TSO_OFFLOAD_THRESH 0x1594 /* h:580 */
#define  L1C_MAX_TSO_FRAME_SIZE     (7 * 1024) /* h:582 */
#define L1C_REG_RXQ_CTRL            0x15A0   /* h:596 */
#define  L1C_ASPM_THRUPUT_LIMIT_100M 3        /* h:600 */
#define  L1C_RXQ_RFD_BURST_NUM_SHIFT 20       /* h:605 */
#define  L1C_RXQ_CTRL_EN            (1u << 31) /* h:615 */
#define L1C_REG_RXD_DMA_CTRL        0x15AC   /* h:630 */
#define L1C_REG_DMA_CTRL            0x15C0   /* h:637 */
#define  L1C_DMA_CTRL_WDLY_CNT_DEF  4          /* h:643 */
#define  L1C_DMA_CTRL_WDLY_CNT_SHIFT 16       /* h:642 */
#define  L1C_DMA_CTRL_RDLY_CNT_DEF  15         /* h:646 */
#define  L1C_DMA_CTRL_RDLY_CNT_SHIFT 11       /* h:645 */
#define  L1C_DMA_CTRL_RREQ_PRI_DATA (1u << 10) /* h:647 */
#define  L1C_DMA_CTRL_RREQ_BLEN_SHIFT 4       /* h:651 */
#define  L1C_DMA_CTRL_RORDER_MODE_OUT 4       /* h:655 */
#define L1C_REG_SMB_STAT_TIMER      0x15C4   /* h:660 */
#define L1C_REG_MB_RFD0_PROD_IDX    0x15E0   /* h:666 */
#define L1C_REG_TPD_PRI0_PIDX       0x15F2   /* h:672 (16-bit) */
#define L1C_REG_TPD_PRI0_CIDX       0x15F6   /* h:674 (16-bit) */
#define L1C_REG_MB_RFD01_CONS_IDX   0x15F8   /* h:681 */
#define L1C_REG_ISR                 0x1600   /* h:689 */
#define  L1C_ISR_HW_RXF_OV          0x00000008u /* h:707 */
#define  L1C_ISR_RFD0_UR            0x00000010u /* h:708 */
#define  L1C_ISR_TXF_UR             0x00000100u /* h:712 */
#define  L1C_ISR_DMAR_TO_RST        0x00000200u /* h:713 */
#define  L1C_ISR_DMAW_TO_RST        0x00000400u /* h:714 */
#define  L1C_ISR_GPHY               0x00001000u /* h:717 */
#define  L1C_ISR_GPHY_LPW           0x00002000u /* h:718 */
#define  L1C_ISR_TXQ_TO_RST         0x00004000u /* h:719 */
#define  L1C_ISR_TX_PKT_0           0x00008000u /* h:710 */
#define  L1C_ISR_RX_PKT_0           0x00010000u /* h:711 */
#define  L1C_ISR_PHY_LINKDOWN       0x04000000u /* h:733 */
#define  L1C_ISR_DIS_INT            0x80000000u /* h:735 */
#define L1C_REG_IMR                 0x1604   /* h:728 */
#define L1C_REG_INT_RETRIG_TIMER    0x1608   /* h:768 */
#define L1C_REG_CLK_GATING_CTRL     0x1814   /* h:776 */
#define L1C_REG_MT_MAGIC            0x1F00   /* h:795 */

/* PHY debug ports and defaults (atl1c_hw.h:865-1045) */
#define L1C_MIIDBG_CFGLPSPD         0x0A
#define  L1C_CFGLPSPD_RSTCNT_CLK125SW 0x2000u /* h:936 */
#define L1C_MIIDBG_CABLE1TH_DET     0x3E
#define  L1C_CABLE1TH_DET_EN        0x8000u /* h:1015 */
#define L1C_MIIDBG_VOLT_CTRL        0x3B
#define  L1C_VOLT_CTRL_SWLOWEST     0x0008u /* h:1010 */
#define L1C_MIIDBG_LEGCYPS          0x29
#define  L1C_L1D_LEGCYPS_DEF        0x129D  /* h:990 */
#define  L1C_L1C_LEGCYPS_DEF        0x36DD  /* h:991 */
#define  L1C_LEGCYPS_EN             0x8000u /* h:979 */
#define L1C_MIIDBG_SYSMODCTRL       0x04
#define  L1C_SYSMODCTRL_IECHOADJ_DEF 0x88BB /* h:903 */
#define L1C_MIIDBG_HIBNEG           0x0B
#define  L1C_HIBNEG_PSHIB_EN        0x8000u /* h:939 */
#define L1C_MIIDBG_ANACTRL          0x00
#define  L1C_ANACTRL_DEF            0x02EF  /* h:885 */
#define L1C_MIIDBG_SRDSYSMOD        0x05
#define  L1C_SRDSYSMOD_DEF          0x2C46  /* h:931 */
#define L1C_MIIDBG_TST10BTCFG       0x12
#define  L1C_TST10BTCFG_DEF         0x4C04  /* h:960 */
#define L1C_MIIDBG_TST100BTCFG      0x36
#define  L1C_TST100BTCFG_DEF        0xE12C  /* h:1002 */
#define  L1C_TST100BTCFG_LITCH_EN   0x0080u /* h:998 */
#define L1C_MIIEXT_PCS              3       /* h:1019 */
#define L1C_MIIEXT_CLDCTRL3         0x8003  /* h:1021 */
#define  L1C_L2CB_CLDCTRL3          0x4D19  /* h:1024 */
#define L1C_MIIEXT_ANEG             7       /* h:1033 */
#define L1C_MIIEXT_LOCAL_EEEADV     0x3C    /* h:1035 */
#define L1C_LPI_CTRL_EN             (1u << 0) /* h:347-360 (LPI_CTRL.EN) */

/* PHY interrupt registers (atl1c_hw.h MII_IER / MII_ISR, IEEE 802.3) */
#define L1C_MII_IER                 0x12
#define L1C_MII_ISR                 0x13
#define  L1C_IER_LINK_UP            0x0400u
#define  L1C_IER_LINK_DOWN          0x0800u
#define L1C_MII_BMCR                0x00
#define L1C_MII_BMSR                0x01
#define L1C_MII_ADVERTISE           0x04
#define L1C_MII_CTRL1000            0x09
#define  L1C_BMCR_RESET             0x8000u
#define  L1C_BMCR_ANENABLE          0x1000u
#define  L1C_BMCR_ANRESTART         0x0200u
#define  L1C_BMSR_LSTATUS           0x0004u
#define L1C_MII_DBG_ADDR            0x1D
#define L1C_MII_DBG_DATA            0x1E
#define L1C_MII_PSSR                0x11     /* PHY specific status (speed/duplex) */
#define  L1C_PSSR_SPD_DPLX_RESOLVED 0x0800u
#define  L1C_PSSR_DPLX              0x2000u
#define  L1C_PSSR_SPEED_MASK        0xC000u
#define  L1C_PSSR_1000MBS           0x8000u
#define  L1C_PSSR_100MBS            0x4000u

/* =====================================================================
 * Descriptors (atl1c.h:142-147 TPD, 246-252 RRS, 255-257 RFD)
 * ===================================================================== */
typedef struct {
    volatile u16 buffer_len;   /* frame length including the 4-byte CRC   */
    volatile u16 vlan_tag;
    volatile u32 word1;        /* offload control; EOP at bit 31          */
    volatile u32 addr_lo;
    volatile u32 addr_hi;
} __attribute__((packed)) l1c_tpd_t;
#define L1C_TPD_EOP            (1u << 31)   /* atl1c.h:139-140 */
#define L1C_TPD_INS_VTAG      (1u << 15)   /* atl1c.h:122-123 */
#define L1C_TPD_CON_VTAG      (1u << 14)   /* atl1c.h:121 */
#define L1C_TPD_IP_CSUM       (1u << 9)    /* atl1c.h:110-111 */
#define L1C_TPD_TCP_CSUM      (1u << 10)   /* atl1c.h:112-113 */
#define L1C_TPD_UDP_CSUM      (1u << 11)   /* atl1c.h:114-115 */
#define L1C_TPD_CCSUM_EN      (1u << 8)    /* atl1c.h:108-109 */

typedef struct {                /* Receive Return Status, 16 bytes */
    volatile u32 word0;         /* csum 15:0 | RFD count 19:16 | RFD index 31:20 */
    volatile u32 rss_hash;
    volatile u16 vlan_tag;
    volatile u16 flag;
    volatile u32 word3;         /* size 13:0 | errors | UPDATED at 31    */
} __attribute__((packed)) l1c_rrs_t;
#define L1C_RRS_RFD_CNT_MASK   0x000Fu      /* atl1c.h:158 */
#define L1C_RRS_RFD_CNT_SHIFT  16           /* atl1c.h:159 */
#define L1C_RRS_RFD_INDEX_MASK 0x0FFFu      /* atl1c.h:160 */
#define L1C_RRS_RFD_INDEX_SHIFT 20          /* atl1c.h:161 */
#define L1C_RRS_PKT_SIZE_MASK  0x3FFFu      /* atl1c.h:188 */
#define L1C_RRS_RX_ERR_SUM     (1u << 20)   /* atl1c.h:198-199, 226 */
#define L1C_RRS_802_3_LEN_ERR  (1u << 30)   /* atl1c.h:218-219, 228 */
#define L1C_RRS_RXD_UPDATED    (1u << 31)   /* atl1c.h:220-221, 229 */
#define L1C_RRS_VLAN_INS       (1u << 16)   /* atl1c.h:194-195, 225 */

typedef struct {                /* Receive Free Descriptor: the buffer address */
    volatile u32 addr_lo;
    volatile u32 addr_hi;
} __attribute__((packed)) l1c_rfd_t;

/* Ring geometry (atl1c_sw_init main.c: defaults 1024 TX / 512 RX scaled
 * to this kernel's fixed memory budget). */
#define L1C_TX_RING_SIZE   256
#define L1C_RX_RING_SIZE   256
#define L1C_RX_BUF_SIZE    1518     /* AT_RX_BUF_SIZE atl1c.h:61: 1514+4 */

/* =====================================================================
 * Device state
 * ===================================================================== */
typedef enum { l1c_l2c = 0, l1c_l1c, l1c_l2c_b, l1c_l2c_b2, l1c_l1d, l1c_l1d_2 } l1c_kind_t;

typedef struct {
    volatile u8 *mmio;
    u8   bus, dev, func;
    int  up;
    u8   mac[6];
    u8   revision;
    u16 device_id;
    l1c_kind_t kind;
    int  link_cap_1000m;
    u8   preamble_len;
    u32 intr_mask;
    int  link_up;

    drv_net_dma_t dma;
    l1c_tpd_t *tpd_ring;
    l1c_rfd_t *rfd_ring;
    l1c_rrs_t *rrd_ring;
    u8  **rx_buf;              /* [L1C_RX_RING_SIZE] carved at setup (kernel image size guard) */
    u8  **rx_free;       /* [L1C_RX_RING_SIZE] recycled buffers */
    int   rx_free_cnt;
    u8  **tx_buf;              /* [L1C_TX_RING_SIZE] frame buffers */
    u16  tx_prod, tx_cons, rx_prod, rx_cons, rrd_clean;

    u8   irq_mode, irq_vector;
    u16  num_msix_vectors;
    u32  irq_rx, irq_tx, irq_other;

    u64  tx_packets, rx_packets, rx_dropped, tx_errors;
} l1c_dev_t;

static l1c_dev_t g_l1c;

static const struct { u16 did; l1c_kind_t kind; const char *name; } l1c_ids[] = {
    { 0x1062, l1c_l2c,    "AR8152 v1.0 Fast" },   /* h:57 */
    { 0x1063, l1c_l1c,    "AR8131/AR8132" },      /* h:58 */
    { 0x2060, l1c_l2c_b,  "AR8152 v1.1 Fast" },   /* h:59 */
    { 0x2062, l1c_l2c_b2, "AR8152 v2.0 Fast" },   /* h:60 */
    { 0x1073, l1c_l1d,    "AR8151 v1.0 Gigabit" },/* h:61 */
    { 0x1083, l1c_l1d_2,  "AR8151 v2.0 Gigabit" },/* h:62 */
};
#define L1C_VENDOR 0x1969
#define L1C_L2CB_V10 0xC0
#define L1C_L2CB_V11 0xC1

/* =====================================================================
 * MMIO + timing
 * ===================================================================== */
static inline u32 l1c_r32(l1c_dev_t *d, u32 off) { return *(volatile u32 *)(d->mmio + off); }
static inline u16 l1c_r16(l1c_dev_t *d, u32 off) { return *(volatile u16 *)(d->mmio + off); }
static inline void l1c_w32(l1c_dev_t *d, u32 off, u32 v) { *(volatile u32 *)(d->mmio + off) = v; }
static inline void l1c_w16(l1c_dev_t *d, u32 off, u16 v) { *(volatile u16 *)(d->mmio + off) = v; }
static inline void l1c_flush(l1c_dev_t *d) { (void)l1c_r32(d, L1C_REG_MASTER_CTRL); }
static void l1c_delay_us(int us) {
    for (volatile int i = 0; i < us * 100; i++) { }
}
static void l1c_delay_ms(int ms) { l1c_delay_us(ms * 1000); }
/* Wait (bounded) until the idle bits of `mask` clear (main.c atl1c_wait_until_idle). */
static int l1c_wait_idle(l1c_dev_t *d, u32 mask) {
    for (int i = 0; i < 10 * 20; i++) {            /* AT_HW_MAX_IDLE_DELAY x ms, widened */
        if ((l1c_r32(d, L1C_REG_IDLE_STATUS) & mask) == 0) return 0;
        l1c_delay_ms(1);
    }
    return -1;
}

/* =====================================================================
 * MDIO (atl1c_hw.c:302-392): clause-22 through REG_MDIO_CTRL, clause-45
 * through REG_MDIO_EXTN; debug ports are clause-22 0x1D/0x1E.
 * ===================================================================== */
static int l1c_mdio_wait(l1c_dev_t *d) {
    for (int i = 0; i < 120; i++) {                /* MDIO_MAX_AC_TO */
        if (!(l1c_r32(d, L1C_REG_MDIO_CTRL) & (L1C_MDIO_CTRL_BUSY | L1C_MDIO_CTRL_START)))
            return 0;
        l1c_delay_us(10);
    }
    return -1;
}
static int l1c_mdio(l1c_dev_t *d, int write, int ext, u8 devad, u16 reg, u16 *val) {
    u32 v;
    if (ext) {
        l1c_w32(d, L1C_REG_MDIO_EXTN, ((u32)devad << L1C_MDIO_EXTN_DEVAD_SHIFT) | reg);
        v = L1C_MDIO_CTRL_SPRES_PRMBL | (L1C_MDIO_CTRL_CLK_25_4 << L1C_MDIO_CTRL_CLK_SEL_SHIFT) |
            (write ? ((u32)(*val) & L1C_MDIO_CTRL_DATA_MASK) : L1C_MDIO_CTRL_OP_READ) |
            L1C_MDIO_CTRL_START | L1C_MDIO_CTRL_MODE_EXT;
    } else {
        v = L1C_MDIO_CTRL_SPRES_PRMBL | (L1C_MDIO_CTRL_CLK_25_4 << L1C_MDIO_CTRL_CLK_SEL_SHIFT) |
            (write ? (((u32)(*val) & L1C_MDIO_CTRL_DATA_MASK) | ((u32)(reg & 0x1F) << L1C_MDIO_CTRL_REG_SHIFT))
                   : (L1C_MDIO_CTRL_OP_READ | ((u32)(reg & 0x1F) << L1C_MDIO_CTRL_REG_SHIFT))) |
            L1C_MDIO_CTRL_START;
    }
    l1c_w32(d, L1C_REG_MDIO_CTRL, v);
    if (l1c_mdio_wait(d) != 0) return -1;
    if (!write) *val = (u16)(l1c_r32(d, L1C_REG_MDIO_CTRL) & L1C_MDIO_CTRL_DATA_MASK);
    return 0;
}
static int l1c_phy_read(l1c_dev_t *d, u16 reg, u16 *v)  { return l1c_mdio(d, 0, 0, 0, reg, v); }
static int l1c_phy_write(l1c_dev_t *d, u16 reg, u16 v)  { return l1c_mdio(d, 1, 0, 0, reg, &v); }
static int l1c_phy_dbg_write(l1c_dev_t *d, u16 reg, u16 v) {
    if (l1c_phy_write(d, L1C_MII_DBG_ADDR, reg) != 0) return -1;
    return l1c_phy_write(d, L1C_MII_DBG_DATA, v);
}
static int l1c_phy_dbg_read(l1c_dev_t *d, u16 reg, u16 *v) {
    if (l1c_phy_write(d, L1C_MII_DBG_ADDR, reg) != 0) return -1;
    return l1c_phy_read(d, L1C_MII_DBG_DATA, v);
}
static int l1c_phy_ext_write(l1c_dev_t *d, u8 devad, u16 reg, u16 v) {
    return l1c_mdio(d, 1, 1, devad, reg, &v);
}

/* =====================================================================
 * Station address (atl1c_hw.c:33-68): STA_ADDR low dword = bytes 2..5,
 * high dword = bytes 0..1 (big-endian words).
 * ===================================================================== */
static int l1c_mac_valid(const u8 *a) {
    u32 o = (u32)a[0] | a[1] | a[2] | a[3] | a[4] | a[5];
    return o != 0 && !(a[0] & 0x01);
}
static int l1c_read_mac(l1c_dev_t *d) {
    u32 lo = l1c_r32(d, L1C_REG_MAC_STA_ADDR);
    u32 hi = l1c_r32(d, L1C_REG_MAC_STA_ADDR + 4);
    d->mac[0] = (u8)(hi >> 8); d->mac[1] = (u8)hi;
    d->mac[2] = (u8)(lo >> 24); d->mac[3] = (u8)(lo >> 16);
    d->mac[4] = (u8)(lo >> 8); d->mac[5] = (u8)lo;
    return l1c_mac_valid(d->mac) ? 0 : -1;
}
static void l1c_set_mac(l1c_dev_t *d, const u8 *a) {
    l1c_w32(d, L1C_REG_MAC_STA_ADDR,
            ((u32)a[2] << 24) | ((u32)a[3] << 16) | ((u32)a[4] << 8) | a[5]);
    l1c_w32(d, L1C_REG_MAC_STA_ADDR + 4, ((u32)a[0] << 8) | a[1]);
}

/* =====================================================================
 * Reset sequences (atl1c_main.c)
 * ===================================================================== */
/* Stop RXQ/TXQ and the MAC, wait for idle (main.c:1203-1223). */
static int l1c_stop_mac(l1c_dev_t *d) {
    l1c_w32(d, L1C_REG_RXQ_CTRL, l1c_r32(d, L1C_REG_RXQ_CTRL) & ~L1C_RXQ_CTRL_EN);
    l1c_w32(d, L1C_REG_TXQ_CTRL, l1c_r32(d, L1C_REG_TXQ_CTRL) & ~L1C_TXQ_CTRL_EN);
    (void)l1c_wait_idle(d, L1C_IDLE_STATUS_RXQ_BUSY | L1C_IDLE_STATUS_TXQ_BUSY);
    l1c_w32(d, L1C_REG_MAC_CTRL, l1c_r32(d, L1C_REG_MAC_CTRL) & ~(L1C_MAC_CTRL_TX_EN | L1C_MAC_CTRL_RX_EN));
    return l1c_wait_idle(d, L1C_IDLE_STATUS_TXMAC_BUSY | L1C_IDLE_STATUS_RXMAC_BUSY);
}
/* PCIe module init (main.c:88-212). */
static void l1c_reset_pcie(l1c_dev_t *d) {
    u32 cmd = l1c_r32(d, 0x04);                    /* PCI command mirror in BAR0 */
    cmd = (cmd & ~(1u << 10)) | 0x0007u;           /* INTx# not disabled, MEM+MASTER+IO */
    l1c_w32(d, 0x04, cmd);
    l1c_w32(d, L1C_REG_WOL_CTRL, 0);               /* WoL status clear */
    u32 v = l1c_r32(d, L1C_REG_LTSSM_ID_CTRL);
    l1c_w32(d, L1C_REG_LTSSM_ID_CTRL, v & ~L1C_LTSSM_ID_EN_WRO);
    /* pcie_patch (main.c:88-134) */
    u32 mst = l1c_r32(d, L1C_REG_MASTER_CTRL);
    mst &= ~L1C_MASTER_CTRL_CLK_SEL_DIS;
    l1c_w32(d, L1C_REG_MASTER_CTRL, mst);
    if (d->kind == l1c_l1c || d->kind == l1c_l2c) {
        u32 p = l1c_r32(d, L1C_REG_PCIE_PHYMISC);
        p |= (1u << 0);                            /* PCIE_PHYMISC_FORCE_RCV_DET */
        l1c_w32(d, L1C_REG_PCIE_PHYMISC, p);
    } else if (!(mst & L1C_MASTER_CTRL_WAKEN_25M)) {
        l1c_w32(d, L1C_REG_MASTER_CTRL, mst | L1C_MASTER_CTRL_WAKEN_25M);
    }
    if (d->kind == l1c_l2c_b && d->revision == L1C_L2CB_V10) {
        u32 p2 = l1c_r32(d, L1C_REG_PCIE_PHYMISC2);
        p2 |= (1u << 0);                           /* CDR_BW / L0S_TH patch values of the reference */
        l1c_w32(d, L1C_REG_PCIE_PHYMISC2, p2);
        u32 lc = l1c_r32(d, L1C_REG_LINK_CTRL);
        lc |= (1u << 15);                          /* LINK_CTRL_EXT_SYNC */
        l1c_w32(d, L1C_REG_LINK_CTRL, lc);
    }
    if (d->kind == l1c_l2c_b || d->kind == l1c_l1d) {
        u32 pm = l1c_r32(d, L1C_REG_PM_CTRL);
        l1c_w32(d, L1C_REG_PM_CTRL, pm | L1C_PM_CTRL_L0S_BUFSRX_EN);
        u32 dbg = l1c_r32(d, L1C_REG_DMA_DBG);
        l1c_w32(d, L1C_REG_DMA_DBG, dbg & ~L1C_DMA_DBG_VENDOR_MSG);
    }
    /* L0s/L1 disabled (atl1c_disable_l0s_l1): the datapath needs no ASPM */
    u32 pm = l1c_r32(d, L1C_REG_PM_CTRL);
    l1c_w32(d, L1C_REG_PM_CTRL, pm & ~(L1C_PM_CTRL_ASPM_L0S_EN | L1C_PM_CTRL_ASPM_L1_EN));
    l1c_delay_ms(5);
}
/* PHY core reset + the documented debug-port defaults (atl1c_hw.c:497-590) */
static int l1c_phy_reset(l1c_dev_t *d) {
    u32 ctrl = l1c_r32(d, L1C_REG_GPHY_CTRL);
    ctrl &= ~(L1C_GPHY_CTRL_EXT_RESET | L1C_GPHY_CTRL_PHY_IDDQ |
              L1C_GPHY_CTRL_GATE_25M_EN | L1C_GPHY_CTRL_PWDOWN_HW |
              L1C_GPHY_CTRL_100AB_EN | L1C_GPHY_CTRL_PHY_PLL_ON | L1C_GPHY_CTRL_LED_MODE);
    ctrl |= L1C_GPHY_CTRL_SEL_ANA_RST | L1C_GPHY_CTRL_HIB_EN | L1C_GPHY_CTRL_HIB_PULSE;
    l1c_w32(d, L1C_REG_GPHY_CTRL, ctrl);
    l1c_flush(d);
    l1c_delay_us(10);
    l1c_w32(d, L1C_REG_GPHY_CTRL, ctrl | L1C_GPHY_CTRL_EXT_RESET);
    l1c_flush(d);
    l1c_delay_us(10 * L1C_GPHY_CTRL_EXT_RST_TO);
    u16 phy = 0;
    if (d->kind == l1c_l2c_b) {
        if (l1c_phy_dbg_read(d, L1C_MIIDBG_CFGLPSPD, &phy) == 0)
            (void)l1c_phy_dbg_write(d, L1C_MIIDBG_CFGLPSPD, (u16)(phy & ~L1C_CFGLPSPD_RSTCNT_CLK125SW));
    }
    if (d->kind == l1c_l2c_b || d->kind == l1c_l2c_b2) {
        if (l1c_phy_dbg_read(d, L1C_MIIDBG_CABLE1TH_DET, &phy) == 0)
            (void)l1c_phy_dbg_write(d, L1C_MIIDBG_CABLE1TH_DET, phy | L1C_CABLE1TH_DET_EN);
    }
    /* power saving config (ATL1C_HIB_DISABLE not set: the default path) */
    if (d->kind == l1c_l2c_b || d->kind == l1c_l2c_b2) {
        if (l1c_phy_dbg_read(d, L1C_MIIDBG_VOLT_CTRL, &phy) == 0)
            (void)l1c_phy_dbg_write(d, L1C_MIIDBG_VOLT_CTRL, (u16)(phy & ~L1C_VOLT_CTRL_SWLOWEST));
    }
    (void)l1c_phy_dbg_write(d, L1C_MIIDBG_LEGCYPS,
                            (d->kind == l1c_l1d || d->kind == l1c_l1d_2) ? L1C_L1D_LEGCYPS_DEF : L1C_L1C_LEGCYPS_DEF);
    (void)l1c_phy_dbg_write(d, L1C_MIIDBG_SYSMODCTRL, L1C_SYSMODCTRL_IECHOADJ_DEF);
    /* disable AZ (EEE) */
    if (d->kind == l1c_l1d || d->kind == l1c_l1d_2 || d->kind == l1c_l2c_b2) {
        l1c_w32(d, L1C_REG_LPI_CTRL, l1c_r32(d, L1C_REG_LPI_CTRL) & ~L1C_LPI_CTRL_EN);
        (void)l1c_phy_ext_write(d, L1C_MIIEXT_ANEG, L1C_MIIEXT_LOCAL_EEEADV, 0);
        (void)l1c_phy_ext_write(d, L1C_MIIEXT_PCS, L1C_MIIEXT_CLDCTRL3, L1C_L2CB_CLDCTRL3);
    }
    (void)l1c_phy_dbg_write(d, L1C_MIIDBG_ANACTRL, L1C_ANACTRL_DEF);
    (void)l1c_phy_dbg_write(d, L1C_MIIDBG_SRDSYSMOD, L1C_SRDSYSMOD_DEF);
    (void)l1c_phy_dbg_write(d, L1C_MIIDBG_TST10BTCFG, L1C_TST10BTCFG_DEF);
    (void)l1c_phy_dbg_write(d, L1C_MIIDBG_TST100BTCFG, L1C_TST100BTCFG_DEF | L1C_TST100BTCFG_LITCH_EN);
    return l1c_phy_write(d, L1C_MII_IER, L1C_IER_LINK_UP | L1C_IER_LINK_DOWN);
}
/* Whole MAC/DMA soft reset (main.c:1262-1313). */
static int l1c_reset_mac(l1c_dev_t *d) {
    (void)l1c_stop_mac(d);
    u32 ctrl = l1c_r32(d, L1C_REG_MASTER_CTRL) | L1C_MASTER_CTRL_OOB_DIS;
    l1c_w32(d, L1C_REG_MASTER_CTRL, ctrl | L1C_MASTER_CTRL_SOFT_RST);
    l1c_flush(d);
    l1c_delay_ms(10);
    if (l1c_wait_idle(d, L1C_IDLE_STATUS_TXQ_BUSY | L1C_IDLE_STATUS_RXQ_BUSY |
                            L1C_IDLE_STATUS_TXMAC_BUSY | L1C_IDLE_STATUS_RXMAC_BUSY) != 0)
        return -1;
    l1c_w32(d, L1C_REG_MASTER_CTRL, ctrl);
    /* driver controls speed/duplex */
    l1c_w32(d, L1C_REG_MAC_CTRL, l1c_r32(d, L1C_REG_MAC_CTRL) | L1C_MAC_CTRL_SPEED_MODE_SW);
    /* clock switch setting */
    u32 serdes = l1c_r32(d, L1C_REG_SERDES);
    if (d->kind == l1c_l2c_b)
        l1c_w32(d, L1C_REG_SERDES, serdes & ~(L1C_SERDES_PHY_CLK_SLOWDOWN | L1C_SERDES_MAC_CLK_SLOWDOWN));
    else if (d->kind == l1c_l2c_b2 || d->kind == l1c_l1d_2)
        l1c_w32(d, L1C_REG_SERDES, serdes | L1C_SERDES_PHY_CLK_SLOWDOWN | L1C_SERDES_MAC_CLK_SLOWDOWN);
    return 0;
}
/* Advertise everything, restart autonegotiation (atl1c_hw.c:456-491, 590-644) */
static int l1c_phy_init(l1c_dev_t *d) {
    u16 id1 = 0, id2 = 0;
    if (l1c_phy_read(d, 0x02, &id1) != 0 || l1c_phy_read(d, 0x03, &id2) != 0) return -1;
    u16 adv = 0x0001u | 0x0020u | 0x0040u | 0x0080u | 0x0100u;   /* CSMA + 10/100 all modes */
    u16 giga = d->link_cap_1000m ? (0x0200u | 0x0100u) : 0;        /* 1000T full + half */
    if (l1c_phy_write(d, L1C_MII_ADVERTISE, adv) != 0 ||
        l1c_phy_write(d, L1C_MII_CTRL1000, giga) != 0) return -1;
    return l1c_phy_write(d, L1C_MII_BMCR, L1C_BMCR_RESET | L1C_BMCR_ANENABLE | L1C_BMCR_ANRESTART);
}

/* =====================================================================
 * Ring + MAC configuration (main.c:1079-1201, 1406-1468)
 * ===================================================================== */
static int l1c_alloc_rings(l1c_dev_t *d) {
    drv_net_dma_init(&d->dma);

    d->rx_buf = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * L1C_RX_RING_SIZE);
    d->rx_free = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * L1C_RX_RING_SIZE);
    d->tx_buf = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * L1C_TX_RING_SIZE);
    if (!d->rx_buf || !d->rx_free || !d->tx_buf) return -1;
    d->tpd_ring = (l1c_tpd_t *)drv_net_dma_pages(&d->dma, 1);
    d->rfd_ring = (l1c_rfd_t *)drv_net_dma_pages(&d->dma, 1);
    d->rrd_ring = (l1c_rrs_t *)drv_net_dma_pages(&d->dma, 1);
    if (!d->tpd_ring || !d->rfd_ring || !d->rrd_ring) return -1;
    memset(d->tpd_ring, 0, L1C_TX_RING_SIZE * sizeof(l1c_tpd_t));
    memset(d->rfd_ring, 0, L1C_RX_RING_SIZE * sizeof(l1c_rfd_t));
    memset(d->rrd_ring, 0, L1C_RX_RING_SIZE * sizeof(l1c_rrs_t));
    d->rx_free_cnt = 0;
    for (int i = 0; i < L1C_RX_RING_SIZE; i++) {
        u8 *b = (u8 *)drv_net_dma_alloc(&d->dma, L1C_RX_BUF_SIZE);
        if (!b) return -1;
        d->rx_free[d->rx_free_cnt++] = b;
    }
    for (int i = 0; i < L1C_TX_RING_SIZE; i++) {
        u8 *b = (u8 *)drv_net_dma_alloc(&d->dma, L1C_RX_BUF_SIZE);
        if (!b) return -1;
        d->tx_buf[i] = b;
    }
    return 0;
}
/* Hand free buffers to the NIC (main.c:1749-1835): RFD address + producer mailbox. */
static void l1c_refill(l1c_dev_t *d) {
    u16 next = d->rx_prod;
    int n = 0;
    while (d->rx_free_cnt > 0) {
        u16 nn = (u16)((next + 1) % L1C_RX_RING_SIZE);
        if (nn == d->rx_cons || n >= L1C_RX_RING_SIZE) break;
        if (d->rx_buf[next] != NULL) break;
        u8 *b = d->rx_free[--d->rx_free_cnt];
        d->rx_buf[next] = b;
        d->rfd_ring[next].addr_lo = (u32)(uintptr_t)b;
        d->rfd_ring[next].addr_hi = 0;
        next = nn;
        n++;
    }
    if (n) {
        __asm__ volatile("sfence" ::: "memory");
        d->rx_prod = next;
        l1c_w32(d, L1C_REG_MB_RFD0_PROD_IDX, d->rx_prod);
    }
}
static void l1c_configure_des_ring(l1c_dev_t *d) {
    /* main.c:1079-1137 - one TX queue (priority 0), one RX queue */
    l1c_w32(d, L1C_REG_TX_BASE_ADDR_HI, 0);
    l1c_w32(d, L1C_REG_TPD_PRI0_ADDR_LO, (u32)(uintptr_t)d->tpd_ring);
    l1c_w32(d, L1C_REG_TPD_RING_SIZE, L1C_TX_RING_SIZE);
    l1c_w32(d, L1C_REG_RX_BASE_ADDR_HI, 0);
    l1c_w32(d, L1C_REG_RFD0_HEAD_ADDR_LO, (u32)(uintptr_t)d->rfd_ring);
    l1c_w32(d, L1C_REG_RFD_RING_SIZE, L1C_RX_RING_SIZE);
    l1c_w32(d, L1C_REG_RX_BUF_SIZE, L1C_RX_BUF_SIZE);
    l1c_w32(d, L1C_REG_RRD0_HEAD_ADDR_LO, (u32)(uintptr_t)d->rrd_ring);
    l1c_w32(d, L1C_REG_RRD_RING_SIZE, L1C_RX_RING_SIZE);
    if (d->kind == l1c_l2c_b) {
        /* SRAM layout of the AR8152 v1.1 (main.c:1108-1118) */
        l1c_w32(d, L1C_REG_SRAM_RXF_LEN, 0x02A0u);
        l1c_w32(d, L1C_REG_SRAM_TXF_LEN, 0x0100u);
        l1c_w32(d, L1C_REG_SRAM_RXF_ADDR, 0x029F0000u);
        l1c_w32(d, L1C_REG_SRAM_RFD0_INFO, 0x02BF02A0u);
        l1c_w32(d, L1C_REG_SRAM_TXF_ADDR, 0x03BF02C0u);
        l1c_w32(d, L1C_REG_SRAM_TRD_ADDR, 0x03DF03C0u);
        l1c_w32(d, L1C_REG_TXF_WATER_MARK, 0);
        l1c_w32(d, L1C_REG_RXD_DMA_CTRL, 0);
    }
    l1c_w32(d, L1C_REG_LOAD_PTR, 1);              /* load the base addresses */
}
static void l1c_configure_mac(l1c_dev_t *d) {
    /* main.c:1406-1468 */
    u32 master = l1c_r32(d, L1C_REG_MASTER_CTRL) &
                 ~(L1C_MASTER_CTRL_TX_ITIMER_EN | L1C_MASTER_CTRL_RX_ITIMER_EN | L1C_MASTER_CTRL_INT_RDCLR);
    l1c_w32(d, L1C_REG_ISR, 0xFFFFFFFFu);         /* clear interrupt status */
    l1c_w32(d, L1C_REG_WOL_CTRL, 0);              /* clear any WOL status */
    l1c_w32(d, L1C_REG_INT_RETRIG_TIMER, 50000u & 0xFFFFu);  /* ict 100 ms (main.c:822) */
    l1c_configure_des_ring(d);
    /* interrupt moderation: tx_imt 1000, rx_imt 200 (main.c:821-822) */
    l1c_w32(d, L1C_REG_IRQ_MODRT_TIMER_INIT, (1000u & 0xFFFFu) | ((200u & 0xFFFFu) << 16));
    master |= L1C_MASTER_CTRL_TX_ITIMER_EN | L1C_MASTER_CTRL_RX_ITIMER_EN |
              L1C_MASTER_CTRL_SA_TIMER_EN;
    l1c_w32(d, L1C_REG_MASTER_CTRL, master);
    l1c_w32(d, L1C_REG_SMB_STAT_TIMER, 200000u);  /* smb_timer 400 ms (main.c:821) */
    l1c_w32(d, L1C_REG_MTU, 1500 + 14 + 4 + 4);   /* mtu + ETH_HLEN + VLAN_HLEN + FCS */
    /* configure_tx (main.c:1138-1163) */
    l1c_w32(d, L1C_REG_TX_TSO_OFFLOAD_THRESH, (L1C_MAX_TSO_FRAME_SIZE >> 3) & 0x07FFu);
    u32 txq = (L1C_TXQ_NUM_TPD_BURST_DEF << 0) | L1C_TXQ_CTRL_ENH_MODE |
              L1C_TXQ_CTRL_LS_8023_EN | L1C_TXQ_CTRL_IP_OPTION_EN;
    txq |= (u32)((d->kind == l1c_l2c_b || d->kind == l1c_l2c_b2) ? L1C_L2CB_TXQ_TXF_BURST_PREF
                                                                 : L1C_L1C_TXQ_TXF_BURST_PREF)
           << L1C_TXQ_TXF_BURST_NUM_SHIFT;
    l1c_w32(d, L1C_REG_TXQ_CTRL, txq);
    /* configure_rx (main.c:1165-1182) */
    u32 rxq = (u32)8 /* rfd_burst */ << L1C_RXQ_RFD_BURST_NUM_SHIFT;
    if (d->kind != l1c_l1d_2 && (d->device_id & 1u)) rxq |= L1C_ASPM_THRUPUT_LIMIT_100M;
    l1c_w32(d, L1C_REG_RXQ_CTRL, rxq);
    /* configure_dma (main.c:1184-1201): 1024-byte read blocks (dmar_block) */
    l1c_w32(d, L1C_REG_DMA_CTRL,
            (L1C_DMA_CTRL_RORDER_MODE_OUT << 0) | L1C_DMA_CTRL_RREQ_PRI_DATA |
            ((u32)3 << L1C_DMA_CTRL_RREQ_BLEN_SHIFT) |
            ((u32)L1C_DMA_CTRL_WDLY_CNT_DEF << L1C_DMA_CTRL_WDLY_CNT_SHIFT) |
            ((u32)L1C_DMA_CTRL_RDLY_CNT_DEF << L1C_DMA_CTRL_RDLY_CNT_SHIFT));
}
static void l1c_start_mac(l1c_dev_t *d) {
    /* main.c:1225-1260 */
    u16 pssr = 0;
    int have_link = (l1c_phy_read(d, L1C_MII_PSSR, &pssr) == 0) && (pssr & L1C_PSSR_SPD_DPLX_RESOLVED);
    u32 txq = l1c_r32(d, L1C_REG_TXQ_CTRL) | L1C_TXQ_CTRL_EN;
    u32 rxq = l1c_r32(d, L1C_REG_RXQ_CTRL) | L1C_RXQ_CTRL_EN;
    u32 mac = l1c_r32(d, L1C_REG_MAC_CTRL);
    mac |= L1C_MAC_CTRL_TX_EN | L1C_MAC_CTRL_TX_FLOW | L1C_MAC_CTRL_RX_EN | L1C_MAC_CTRL_RX_FLOW |
           L1C_MAC_CTRL_ADD_CRC | L1C_MAC_CTRL_PAD | L1C_MAC_CTRL_BC_EN |
           L1C_MAC_CTRL_SINGLE_PAUSE_EN | L1C_MAC_CTRL_HASH_ALG_CRC32;
    if (!have_link || (pssr & L1C_PSSR_DPLX)) mac |= L1C_MAC_CTRL_DUPLX; else mac &= ~L1C_MAC_CTRL_DUPLX;
    u32 speed = (have_link && ((pssr & L1C_PSSR_SPEED_MASK) == L1C_PSSR_1000MBS)) ?
                L1C_MAC_CTRL_SPEED_1000 : L1C_MAC_CTRL_SPEED_10_100;
    mac = (mac & ~(0x3u << L1C_MAC_CTRL_SPEED_SHIFT)) | (speed << L1C_MAC_CTRL_SPEED_SHIFT);
    mac = (mac & ~(0xFu << L1C_MAC_CTRL_PRMLEN_SHIFT)) | ((u32)d->preamble_len << L1C_MAC_CTRL_PRMLEN_SHIFT);
    l1c_w32(d, L1C_REG_TXQ_CTRL, txq);
    l1c_w32(d, L1C_REG_RXQ_CTRL, rxq);
    l1c_w32(d, L1C_REG_MAC_CTRL, mac);
}

/* =====================================================================
 * Interrupt routing (WP-09a bus layer)
 * ===================================================================== */
static void l1c_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    l1c_dev_t *d = (l1c_dev_t *)ctx;
    if (!d || !d->up) return;
    for (int work = 0; work < 5; work++) {           /* AT_MAX_INT_WORK (atl1c.h:72) */
        u32 status = l1c_r32(d, L1C_REG_ISR) & d->intr_mask;
        if (status == 0 || (status & L1C_ISR_DIS_INT)) break;
        u16 isr = 0;
        if (status & L1C_ISR_GPHY) (void)l1c_phy_read(d, L1C_MII_ISR, &isr);   /* clear PHY int */
        l1c_w32(d, L1C_REG_ISR, status | L1C_ISR_DIS_INT);                      /* ack */
        if (status & L1C_ISR_RX_PKT_0) d->irq_rx++;
        else if (status & L1C_ISR_TX_PKT_0) d->irq_tx++;
        else d->irq_other++;
    }
    l1c_w32(d, L1C_REG_ISR, 0);                      /* re-arm (main.c:1636-1700 + irq_enable) */
    l1c_flush(d);
}
static void l1c_irq_setup(l1c_dev_t *d) {
    wp11c_irq_setup(d->bus, d->dev, d->func, l1c_irq_handler, d, "l1c",
                     &d->irq_mode, &d->irq_vector, &d->num_msix_vectors);
}
static void l1c_irq_enable(l1c_dev_t *d) {
    /* main.c: atl1c_irq_enable + hw->intr_mask (IMR_NORMAL_MASK + queue 0 bits) */
    d->intr_mask = L1C_ISR_HW_RXF_OV | L1C_ISR_RFD0_UR | L1C_ISR_TXF_UR |
                   L1C_ISR_DMAR_TO_RST | L1C_ISR_TXQ_TO_RST | L1C_ISR_DMAW_TO_RST |
                   L1C_ISR_GPHY | L1C_ISR_GPHY_LPW | L1C_ISR_PHY_LINKDOWN |
                   L1C_ISR_TX_PKT_0 | L1C_ISR_RX_PKT_0;
    if (d->irq_mode == 0) { l1c_w32(d, L1C_REG_IMR, 0); return; }
    l1c_w32(d, L1C_REG_ISR, 0x7FFFFFFFu);
    l1c_w32(d, L1C_REG_IMR, d->intr_mask);
    l1c_flush(d);
}

/* =====================================================================
 * Framework operations
 * ===================================================================== */
static int l1c_ops_send(driver_nic_device_t *ndev, const void *buf, int len);
static int l1c_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen);
static int l1c_ops_link(driver_nic_device_t *ndev);
static int l1c_ops_mac(driver_nic_device_t *ndev, u8 mac[6]);
static int l1c_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]);

static const driver_nic_ops_t l1c_nic_ops = {
    .send        = l1c_ops_send,
    .recv        = l1c_ops_recv,
    .link_status = l1c_ops_link,
    .get_mac     = l1c_ops_mac,
    .set_mac     = l1c_ops_set_mac,
};
static int l1c_get_queue_info(driver_nic_device_t *ndev, nic_queue_info_t *out) {
    (void)ndev;
    if (!out || !g_l1c.up) return -1;
    out->num_tx_queues = 1;
    out->num_rx_queues = 1;
    out->num_msix_vectors = g_l1c.num_msix_vectors;
    out->rss_enabled = 0;
    out->rss_table_size = 0;
    out->rss_key_len = 0;
    out->rss_type = 0;
    out->queue_rx[0] = g_l1c.rx_packets;
    out->queue_tx[0] = g_l1c.tx_packets;
    for (int q = 1; q < NIC_MAX_QUEUES; q++) { out->queue_rx[q] = 0; out->queue_tx[q] = 0; }
    return 0;
}
static int l1c_get_irq_info(driver_nic_device_t *ndev, nic_irq_info_t *out) {
    (void)ndev;
    if (!out || !g_l1c.up) return -1;
    wp11c_irq_info(g_l1c.irq_mode, g_l1c.irq_vector, out);
    return 0;
}
static const driver_nic_ops_ext_t g_l1c_ext_ops = {
    .get_queue_info = l1c_get_queue_info,
    .get_irq_info   = l1c_get_irq_info,
};

static int l1c_setup(l1c_dev_t *d, u8 bus, u8 dev, u8 func) {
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
    for (unsigned i = 0; i < sizeof(l1c_ids) / sizeof(l1c_ids[0]); i++)
        if (l1c_ids[i].did == d->device_id) { d->kind = l1c_ids[i].kind; break; }
    /* gigabit parts advertise 1000BASE-T (main.c:702-705) */
    d->link_cap_1000m = (d->kind == l1c_l1c || d->kind == l1c_l1d || d->kind == l1c_l1d_2);
    d->preamble_len = 7;                                 /* main.c:813 */
    u32 cs = driver_pci_read_config(bus, dev, func, 0x04);
    driver_pci_write_config(bus, dev, func, 0x04, cs | 0x0007u);

    /* Reference order (main.c:2745-2765): PCIe init, PHY reset, MAC reset,
     * PHY autonegotiation, station address. */
    l1c_reset_pcie(d);
    if (l1c_phy_reset(d) != 0) return -1;
    if (l1c_reset_mac(d) != 0) return -1;
    if (l1c_phy_init(d) != 0) return -1;
    if (l1c_read_mac(d) != 0) {
        d->mac[0] = 0x02; d->mac[1] = 0x00; d->mac[2] = 0x5C;
        d->mac[3] = bus; d->mac[4] = dev; d->mac[5] = func;
    }
    l1c_set_mac(d, d->mac);
    if (l1c_alloc_rings(d) != 0) {
        if (d->dma.over4g)
            screen_console_puts(l0_tr_("net_atl1c_dma_memory_above_gib_refused"));
        return -1;
    }
    /* atl1c_configure (main.c:1469-1500): ring pointers, RX buffers, MAC */
    d->tx_prod = d->tx_cons = 0;
    d->rx_prod = d->rx_cons = d->rrd_clean = 0;
    for (int i = 0; i < L1C_RX_RING_SIZE; i++) d->rx_buf[i] = NULL;
    l1c_w32(d, L1C_REG_RX_HASH_TABLE, 0);           /* no multicast hash entries */
    l1c_w32(d, L1C_REG_RX_HASH_TABLE + 4, 0);
    l1c_refill(d);
    l1c_configure_mac(d);
    l1c_irq_setup(d);
    l1c_start_mac(d);
    l1c_irq_enable(d);
    d->up = 1;
    return 0;
}

int atl1c_init(driver_pci_dev_t *pdev) {
    if (g_l1c.up) return 0;
    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
        int known = 0;
        for (unsigned i = 0; i < sizeof(l1c_ids) / sizeof(l1c_ids[0]); i++)
            if ((u16)(ids & 0xFFFF) == L1C_VENDOR && (u16)(ids >> 16) == l1c_ids[i].did) { known = 1; break; }
        if (!known) return -1;
    } else {
        int found = 0;
        for (unsigned i = 0; i < sizeof(l1c_ids) / sizeof(l1c_ids[0]) && !found; i++)
            if (driver_pci_find_device(L1C_VENDOR, l1c_ids[i].did, &bus, &dev, &func) == 0)
                found = 1;
        if (!found) return -1;
    }
    if (l1c_setup(&g_l1c, bus, dev, func) != 0) {
        screen_console_puts(l0_tr_("net_atl1c_init_failed"));
        return -1;
    }
    return wp11c_register("atl1c", NIC_TYPE_ATL1C, g_l1c.mac, bus, dev, func, L1C_VENDOR, g_l1c.device_id, &g_l1c,
                          &l1c_nic_ops, &g_l1c_ext_ops, "net_atl1c_l_c_l_d_at", g_l1c.irq_mode) >= 0 ? 0 : -1;
}

static int l1c_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    l1c_dev_t *d = &g_l1c;
    if (!d->up || !buf || len <= 0 || len > L1C_RX_BUF_SIZE) return -1;
    u16 hw_c = l1c_r16(d, L1C_REG_TPD_PRI0_CIDX);
    if (hw_c != d->tx_cons) d->tx_cons = hw_c;
    if ((u16)((d->tx_prod - d->tx_cons) % L1C_TX_RING_SIZE) >= L1C_TX_RING_SIZE - 1) {
        d->tx_errors++;
        return -1;
    }
    u16 slot = d->tx_prod;
    u8 *dma = d->tx_buf[slot];
    memcpy(dma, buf, (usize)len);
    l1c_tpd_t *t = &d->tpd_ring[slot];
    t->buffer_len = (u16)len;
    t->vlan_tag = 0;
    t->word1 = L1C_TPD_EOP;                       /* single-TPD frame, EOP set last (atl1c_tx_map) */
    t->addr_lo = (u32)(uintptr_t)dma;
    t->addr_hi = 0;
    __asm__ volatile("sfence" ::: "memory");
    d->tx_prod = (u16)((d->tx_prod + 1) % L1C_TX_RING_SIZE);
    l1c_w16(d, L1C_REG_TPD_PRI0_PIDX, d->tx_prod);   /* doorbell (atl1c_tx_queue) */
    for (int spin = 0; spin < 20000; spin++) {
        if (l1c_r16(d, L1C_REG_TPD_PRI0_CIDX) == d->tx_prod) {
            d->tx_cons = d->tx_prod;
            d->tx_packets++;
            return len;
        }
        l1c_delay_us(10);
    }
    d->tx_errors++;
    return -1;
}
static int l1c_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    l1c_dev_t *d = &g_l1c;
    if (!d->up || !buf) return -1;
    l1c_rrs_t *rrs = &d->rrd_ring[d->rrd_clean];
    if (!(rrs->word3 & L1C_RRS_RXD_UPDATED)) return 0;
    u16 rfd_num = (u16)((rrs->word0 >> L1C_RRS_RFD_CNT_SHIFT) & L1C_RRS_RFD_CNT_MASK);
    u16 rfd_index = (u16)((rrs->word0 >> L1C_RRS_RFD_INDEX_SHIFT) & L1C_RRS_RFD_INDEX_MASK);
    u32 w3 = rrs->word3;
    rrs->word3 &= ~L1C_RRS_RXD_UPDATED;             /* atl1c_clean_rrd */
    d->rrd_clean = (u16)((d->rrd_clean + 1) % L1C_RX_RING_SIZE);
    int len = 0;
    if (rfd_num == 1 && !(w3 & (L1C_RRS_RX_ERR_SUM | L1C_RRS_802_3_LEN_ERR))) {
        u16 length = (u16)(w3 & L1C_RRS_PKT_SIZE_MASK);
        if (rfd_index < L1C_RX_RING_SIZE && d->rx_buf[rfd_index] != NULL &&
            length >= 14 + 4 && length <= L1C_RX_BUF_SIZE) {
            len = length - 4;                        /* strip FCS */
            if (len > maxlen) len = maxlen;
            memcpy(buf, d->rx_buf[rfd_index], (usize)len);
            d->rx_packets++;
        } else {
            d->rx_dropped++;
        }
    } else {
        d->rx_dropped++;
    }
    /* atl1c_clean_rfd: the RFD(s) named by the RRS return to the free list */
    for (u16 i = 0; i < (rfd_num ? rfd_num : 1) && rfd_index < L1C_RX_RING_SIZE; i++) {
        if (d->rx_buf[rfd_index] != NULL && d->rx_free_cnt < L1C_RX_RING_SIZE)
            d->rx_free[d->rx_free_cnt++] = d->rx_buf[rfd_index];
        d->rx_buf[rfd_index] = NULL;
        rfd_index = (u16)((rfd_index + 1) % L1C_RX_RING_SIZE);
    }
    d->rx_cons = rfd_index;
    l1c_refill(d);
    return len;
}
static int l1c_ops_link(driver_nic_device_t *ndev) {
    (void)ndev;
    l1c_dev_t *d = &g_l1c;
    if (!d->up) return -1;
    u16 bmsr = 0;
    if (l1c_phy_read(d, L1C_MII_BMSR, &bmsr) != 0) return -1;
    if (l1c_phy_read(d, L1C_MII_BMSR, &bmsr) != 0) return -1;    /* read twice (hw.c:655-657) */
    d->link_up = (bmsr & L1C_BMSR_LSTATUS) ? 1 : 0;
    return d->link_up;
}
static int l1c_ops_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    (void)ndev;
    if (!mac) return -1;
    for (int k = 0; k < 6; k++) mac[k] = g_l1c.mac[k];
    return 0;
}
static int l1c_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]) {
    (void)ndev;
    l1c_dev_t *d = &g_l1c;
    if (!mac || !d->up || !l1c_mac_valid(mac)) return -1;
    l1c_set_mac(d, mac);
    u8 rd[6];
    u32 lo = l1c_r32(d, L1C_REG_MAC_STA_ADDR), hi = l1c_r32(d, L1C_REG_MAC_STA_ADDR + 4);
    rd[0] = (u8)(hi >> 8); rd[1] = (u8)hi; rd[2] = (u8)(lo >> 24);
    rd[3] = (u8)(lo >> 16); rd[4] = (u8)(lo >> 8); rd[5] = (u8)lo;
    for (int k = 0; k < 6; k++) if (rd[k] != mac[k]) return -1;
    for (int k = 0; k < 6; k++) d->mac[k] = mac[k];
    return 0;
}

/* ---- file-local driver identity, collected by the framework ---- */
static int nic_probe_atl1c(void) { return atl1c_init(NULL); }
static const nic_drv_ops_t g_nic_probe_atl1c = { nic_probe_atl1c };
OC_DRIVER_DECL("nic", "atl1c", &g_nic_probe_atl1c, "Atheros L1C/L1D AR813x/AR815x (atl1c)");
