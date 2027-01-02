/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11c-wired-nics-other
 * File: drivers/net/drv_net_alx.c
 * Purpose: Qualcomm Atheros AR816x / AR817x / Killer E22xx-E25xx GbE
 *          (the "alx" family: L1F / L1H silicon), one TX priority queue
 *          and one RX ring pair, MSI / MSI-X through the WP-09a bus layer.
 *
 * Basis (B level - no official register manual is public; the A-level
 * search record is in the package verification record):
 *   Linux 6.12.124  drivers/net/ethernet/atheros/alx/
 *     reg.h   - register map (every define below cites its line)
 *     hw.c    - reset / configuration sequences (cited per function)
 *     main.c  - ring setup, refill, TX/RX descriptor handling, interrupt
 *               routing (cited per function)
 *   Only the hardware facts (offsets, bit fields, ordering, timing) were
 *   taken from that source; the code below is an independent
 *   implementation under Apache 2.0 and copies no GPL text.
 *
 * Honesty statement (真机待验): QEMU has no model for this family and no
 * AR81xx card was available.  Every hardware interaction here is
 * source-verified against the reference above only; nothing has run on
 * real silicon.  The driver compiles and links, PCI-probes (finding
 * nothing under QEMU) and fails cleanly when no card answers.
 *
 * Capability facts this driver is built on:
 *   - RX: ONE free-descriptor (RFD) ring and ONE return-descriptor (RRD)
 *     ring exist in the register map (ALX_RFD_ADDR_LO 0x1550 and
 *     ALX_RRD_ADDR_LO 0x1568 are the only ring base registers,
 *     reg.h:296-301).  The RSS engine (key registers 0x14B0.., the
 *     indirection table at 0x1B00, RXQ0.RSS_MODE) can hash a frame and
 *     tag a queue number into the RRD, but it cannot steer into several
 *     rings.  The reference driver therefore runs one RX queue with RSS
 *     switched off (main.c alx_configure -> alx_disable_rss), and so does
 *     this one: multi-queue RX steering is NOT APPLICABLE to this silicon.
 *   - TX: four priority queues exist (TPD_PRI0..3, reg.h:303-319).  The
 *     reference binds one vector per TX queue only when MSI-X is granted
 *     (main.c alx_enable_msix / alx_config_vector_mapping); with a single
 *     MSI/INTx vector it uses queue 0 alone.  This driver binds ONE vector
 *     (MSI-X entry 0 when present, else MSI) and therefore uses TPD
 *     priority queue 0, exactly the single-vector configuration of the
 *     reference.
 *   - Interrupts: MSI and MSI-X are both supported by the silicon
 *     (reg.h:60 ALX_MSIX_MASK, reg.h:673-690 the MSI map tables,
 *     reg.h:739 the MSI-X table at 0x2000).  The bus layer picks MSI-X
 *     when the capability exists and MSI otherwise (drv_net_alx_irq_setup).
 */
#include "drv_net_api.h"
#include "drv_net_dma.h"
#include "drv_net_wp11c.h"
#include "bus_pci.h"        /* WP-09a: bus_pci_find / bus_pci_irq_alloc MSI-MSI-X */
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_pmm.h"
#include "core_lib_i18n.h"
#include "drv_framework.h"

/* =====================================================================
 * Register map (BAR0, 32-bit).  "r:" cites reg.h of the reference.
 * ===================================================================== */
#define ALX_MSIX_MASK           0x0090   /* r:60  (written all-ones at reset) */
#define ALX_EFLD                0x0204   /* r:67  flash/eeprom load            */
#define  ALX_EFLD_F_EXIST        (1u << 10) /* r:68 */
#define  ALX_EFLD_E_EXIST        (1u << 9)  /* r:69 */
#define  ALX_EFLD_STAT           (1u << 5)  /* r:70 */
#define  ALX_EFLD_START          (1u << 0)  /* r:71 */
#define ALX_SLD                 0x0218   /* r:74  eFuse load                   */
#define  ALX_SLD_STAT            (1u << 12) /* r:75 */
#define  ALX_SLD_START           (1u << 11) /* r:76 */
#define ALX_UE_SVRT             0x010C   /* r:62 */
#define  ALX_UE_SVRT_FCPROTERR   (1u << 13) /* r:63 */
#define  ALX_UE_SVRT_DLPROTERR   (1u << 4)  /* r:64 */
#define ALX_PDLL_TRNS1          0x1104   /* r:79 */
#define  ALX_PDLL_TRNS1_D3PLLOFF_EN (1u << 11) /* r:80 */
#define ALX_MASTER              0x1400   /* r:114 */
#define  ALX_MASTER_PCLKSEL_SRDS (1u << 12) /* r:116 */
#define  ALX_MASTER_IRQMOD2_EN   (1u << 11) /* r:118 */
#define  ALX_MASTER_IRQMOD1_EN   (1u << 10) /* r:120 */
#define  ALX_MASTER_SYSALVTIMER_EN (1u << 7) /* r:121 */
#define  ALX_MASTER_OOB_DIS      (1u << 6)  /* r:122 */
#define  ALX_MASTER_WAKEN_25M    (1u << 5)  /* r:124 */
#define  ALX_MASTER_DMA_MAC_RST  (1u << 0)  /* r:126 */
#define ALX_IRQ_MODU_TIMER       0x1408   /* r:129 */
#define ALX_PHY_CTRL            0x140C   /* r:133 */
#define  ALX_PHY_CTRL_100AB_EN   (1u << 17) /* r:134 */
#define  ALX_PHY_CTRL_POWER_DOWN (1u << 14) /* r:136 */
#define  ALX_PHY_CTRL_PLL_ON     (1u << 13) /* r:138 */
#define  ALX_PHY_CTRL_RST_ANALOG (1u << 12) /* r:139 */
#define  ALX_PHY_CTRL_HIB_PULSE  (1u << 11) /* r:140 */
#define  ALX_PHY_CTRL_HIB_EN     (1u << 10) /* r:141 */
#define  ALX_PHY_CTRL_IDDQ       (1u << 7)  /* r:142 */
#define  ALX_PHY_CTRL_GATE_25M   (1u << 5)  /* r:143 */
#define  ALX_PHY_CTRL_LED_MODE   (1u << 2)  /* r:144 */
#define  ALX_PHY_CTRL_DSPRST_OUT (1u << 0)  /* r:146 */
#define ALX_MAC_STS             0x1410   /* r:152 */
#define  ALX_MAC_STS_IDLE        0x000Fu    /* r:157-160: TXQ|RXQ|TXMAC|RXMAC busy */
#define ALX_MDIO                0x1414   /* r:162 */
#define  ALX_MDIO_MODE_EXT       (1u << 30) /* r:163 */
#define  ALX_MDIO_BUSY           (1u << 27) /* r:164 */
#define  ALX_MDIO_CLK_SEL_25MD4  0          /* r:167 */
#define  ALX_MDIO_CLK_SEL_25MD128 7         /* r:168 */
#define  ALX_MDIO_CLK_SEL_SHIFT  24         /* r:166 */
#define  ALX_MDIO_START          (1u << 23) /* r:169 */
#define  ALX_MDIO_SPRES_PRMBL    (1u << 22) /* r:170 */
#define  ALX_MDIO_OP_READ        (1u << 21) /* r:172 */
#define  ALX_MDIO_REG_SHIFT      16         /* r:174 */
#define  ALX_MDIO_DATA_MASK      0xFFFFu    /* r:175 */
#define ALX_SERDES              0x1424   /* r:185 */
#define  ALX_SERDES_PHYCLK_SLWDWN (1u << 18) /* r:186 */
#define  ALX_SERDES_MACCLK_SLWDWN (1u << 17) /* r:187 */
#define ALX_LPI_CTRL            0x1440   /* r:189 */
#define  ALX_LPI_CTRL_EN         (1u << 0)  /* r:190 */
#define ALX_MDIO_EXTN           0x1448   /* r:179 */
#define  ALX_MDIO_EXTN_DEVAD_SHIFT 16      /* r:181 */
#define  ALX_MDIO_EXTN_REG_SHIFT 0         /* r:183 */
#define ALX_IDLE_DECISN_TIMER   0x1474   /* r:247 (B0+) */
#define  ALX_IDLE_DECISN_TIMER_DEF 0x400   /* r:249 */
#define ALX_MAC_CTRL            0x1480   /* r:251 */
#define  ALX_MAC_CTRL_WOLSPED_SWEN (1u << 30) /* r:253 */
#define  ALX_MAC_CTRL_MHASH_ALG_HI5B (1u << 29) /* r:255 */
#define  ALX_MAC_CTRL_BRD_EN    (1u << 26) /* r:256 */
#define  ALX_MAC_CTRL_SPEED_10_100 1       /* r:260 */
#define  ALX_MAC_CTRL_SPEED_1000 2         /* r:261 */
#define  ALX_MAC_CTRL_SPEED_SHIFT 20       /* r:259 */
#define  ALX_MAC_CTRL_PRMBLEN_SHIFT 10     /* r:265 */
#define  ALX_MAC_CTRL_PCRCE     (1u << 7)  /* r:266 */
#define  ALX_MAC_CTRL_CRCE      (1u << 6)  /* r:267 */
#define  ALX_MAC_CTRL_FULLD     (1u << 5)  /* r:268 */
#define  ALX_MAC_CTRL_RXFC_EN   (1u << 3)  /* r:269 */
#define  ALX_MAC_CTRL_TXFC_EN   (1u << 2)  /* r:270 */
#define  ALX_MAC_CTRL_RX_EN     (1u << 1)  /* r:271 */
#define  ALX_MAC_CTRL_TX_EN     (1u << 0)  /* r:272 */
#define ALX_STAD0               0x1488   /* r:274 station address, low 4 bytes (BE) */
#define ALX_STAD1               0x148C   /* r:275 station address, high 2 bytes (BE) */
#define ALX_HASH_TBL0           0x1490   /* r:277 */
#define ALX_HASH_TBL1           0x1494   /* r:278 */
#define ALX_MTU                 0x149C   /* r:280 */
#define ALX_WOL0                0x14A0   /* r:397 */
#define ALX_SRAM5               0x1524   /* r:284 */
#define  ALX_SRAM_RXF_LEN_MASK  0xFFFu     /* r:285 */
#define ALX_SRAM9               0x1534   /* r:289 */
#define  ALX_SRAM_LOAD_PTR      (1u << 0)  /* r:290 */
#define ALX_RX_BASE_ADDR_HI     0x1540   /* r:292 */
#define ALX_TX_BASE_ADDR_HI     0x1544   /* r:294 */
#define ALX_RFD_ADDR_LO         0x1550   /* r:296 */
#define ALX_RFD_RING_SZ         0x1560   /* r:297 */
#define ALX_RFD_BUF_SZ          0x1564   /* r:298 */
#define ALX_RRD_ADDR_LO         0x1568   /* r:300 */
#define ALX_RRD_RING_SZ         0x1578   /* r:301 */
#define ALX_TPD_PRI0_ADDR_LO    0x1580   /* r:307 */
#define ALX_TPD_RING_SZ         0x1584   /* r:321 */
#define ALX_TPD_PRI0_PIDX       0x15F2   /* r:313 (16-bit producer index) */
#define ALX_TPD_PRI0_CIDX       0x15F6   /* r:319 (16-bit consumer index) */
#define ALX_TXQ0                0x1590   /* r:323 */
#define  ALX_TXQ0_TXF_BURST_PREF_DEF 0x200 /* r:326 */
#define  ALX_TXQ0_TXF_BURST_PREF_SHIFT 16  /* r:325 */
#define  ALX_TXQ0_LSO_8023_EN   (1u << 7)  /* r:327 */
#define  ALX_TXQ0_MODE_ENHANCE  (1u << 6)  /* r:328 */
#define  ALX_TXQ0_EN            (1u << 5)  /* r:329 */
#define  ALX_TXQ0_SUPT_IPOPT    (1u << 4)  /* r:330 */
#define  ALX_TXQ_TPD_BURSTPREF_DEF 5        /* r:333 */
#define ALX_TXQ1                0x1594   /* r:335 */
#define  ALX_TXQ1_ERRLGPKT_DROP_EN (1u << 11) /* r:337 */
#define ALX_RXQ0                0x15A0   /* r:340 */
#define  ALX_RXQ0_EN            (1u << 31) /* r:341 */
#define  ALX_RXQ0_RSS_HASH_EN   (1u << 29) /* r:342 */
#define  ALX_RXQ0_RSS_MODE_DIS  0          /* r:345 */
#define  ALX_RXQ0_RSS_MODE_SHIFT 26        /* r:344 */
#define  ALX_RXQ0_NUM_RFD_PREF_DEF 8       /* r:349 */
#define  ALX_RXQ0_NUM_RFD_PREF_SHIFT 20   /* r:348 */
#define  ALX_RXQ0_IDT_TBL_SIZE_DEF 0x100   /* r:352 */
#define  ALX_RXQ0_IDT_TBL_SIZE_SHIFT 8    /* r:351 */
#define  ALX_RXQ0_IPV6_PARSE_EN (1u << 7)  /* r:354 */
#define  ALX_RXQ0_RSS_HSTYP_ALL 0x3Cu      /* r:361-364 */
#define  ALX_RXQ0_ASPM_THRESH_100M 3       /* r:367 */
#define ALX_RXQ2                0x15A8   /* r:369 */
#define  ALX_RXQ2_RXF_XOFF_THRESH_SHIFT 16 /* r:371 */
#define  ALX_RXQ2_RXF_XON_THRESH_SHIFT 0  /* r:373 */
#define  ALX_RXQ2_RXF_FLOW_CTRL_RSVD 3212 /* r:378 */
#define ALX_DMA                 0x15C0   /* r:380 */
#define  ALX_DMA_RCHNL_SEL_SHIFT 26       /* r:382 */
#define  ALX_DMA_WDLY_CNT_DEF  4          /* r:385 */
#define  ALX_DMA_WDLY_CNT_SHIFT 16        /* r:384 */
#define  ALX_DMA_RDLY_CNT_DEF  15         /* r:388 */
#define  ALX_DMA_RDLY_CNT_SHIFT 11        /* r:387 */
#define  ALX_DMA_RREQ_PRI_DATA (1u << 10) /* r:390 */
#define  ALX_DMA_RREQ_BLEN_SHIFT 4        /* r:392 */
#define  ALX_DMA_RORDER_MODE_OUT 4        /* r:395 */
#define ALX_SMB_TIMER           0x15C4   /* r:495 */
#define ALX_TINT_TPD_THRSHLD    0x15C8   /* r:497 */
#define ALX_TINT_TIMER          0x15CC   /* r:499 */
#define ALX_MSI_MAP_TBL1        0x15D0   /* r:673 */
#define ALX_MSI_ID_MAP          0x15D4   /* r:689 */
#define ALX_MSI_MAP_TBL2        0x15D8   /* r:681 */
#define ALX_RFD_PIDX            0x15E0   /* r:403 (16-bit producer index) */
#define ALX_RFD_CIDX            0x15F8   /* r:405 (16-bit consumer index) */
#define ALX_ISR                 0x1600   /* r:463 */
#define  ALX_ISR_DIS            (1u << 31) /* r:464 */
#define  ALX_ISR_PCIE_LNKDOWN   (1u << 26) /* r:469 */
#define  ALX_ISR_RX_Q0          (1u << 16) /* r:473 */
#define  ALX_ISR_TX_Q0          (1u << 15) /* r:474 */
#define  ALX_ISR_PHY            (1u << 12) /* r:475 */
#define  ALX_ISR_DMAW           (1u << 10) /* r:476 */
#define  ALX_ISR_DMAR           (1u << 9)  /* r:477 */
#define  ALX_ISR_TXF_UR         (1u << 8)  /* r:478 */
#define  ALX_ISR_RFD_UR         (1u << 4)  /* r:482 */
#define  ALX_ISR_RXF_OV         (1u << 3)  /* r:483 */
#define  ALX_ISR_MANU           (1u << 2)  /* r:484 */
#define  ALX_ISR_TIMER          (1u << 1)  /* r:485 */
#define  ALX_ISR_SMB            (1u << 0)  /* r:486 */
#define ALX_IMR                 0x1604   /* r:488 */
#define ALX_INT_RETRIG          0x1608   /* r:491 */
#define  ALX_INT_RETRIG_TO      20000     /* r:493 (40 ms) */
#define ALX_MIB_BASE            0x1700   /* r:408 */
#define  ALX_MIB_RX_OK          (ALX_MIB_BASE + 0)   /* r:410 */
#define  ALX_MIB_RX_FCS_ERR     (ALX_MIB_BASE + 20)  /* r:415 */
#define  ALX_MIB_TX_OK          (ALX_MIB_BASE + 96)  /* r:435 */
#define ALX_CLK_GATE            0x1814   /* r:501 */
#define  ALX_CLK_GATE_ALL       0x3Fu     /* r:508-513 */
#define ALX_DRV                 0x1804   /* r:516 */
#define  ALX_DRV_PHY_AUTO       (1u << 28) /* r:517 */
#define  ALX_DRV_PHY_1000       (1u << 27) /* r:518 */
#define  ALX_DRV_PHY_100        (1u << 26) /* r:519 */
#define  ALX_DRV_PHY_10         (1u << 25) /* r:520 */
#define  ALX_DRV_PHY_DUPLEX     (1u << 24) /* r:521 */
#define  ALX_DRV_PHY_PAUSE      (1u << 23) /* r:523 */
#define  ALX_DRV_PHY_SHIFT      21         /* r:526 */
#define  ALX_DRV_PHY_UNKNOWN    0          /* r:527 */
#define ALX_WRR                 0x1938   /* r:700 */
#define  ALX_WRR_PRI_RESTRICT_NONE 3       /* r:703 */
#define  ALX_WRR_PRI_SHIFT      29         /* r:702 */
#define ALX_HQTPD               0x193C   /* r:713 */
#define  ALX_HQTPD_BURST_EN     (1u << 31) /* r:714 */
#define ALX_MISC                0x19C0   /* r:722 */
#define  ALX_MISC_PSW_OCP_DEF   0x7        /* r:725 */
#define  ALX_MISC_PSW_OCP_SHIFT 21         /* r:724 */
#define  ALX_MISC_ISO_EN        (1u << 12) /* r:726 */
#define  ALX_MISC_INTNLOSC_OPEN (1u << 3)  /* r:727 */
#define ALX_MSIC2               0x19C8   /* r:729 */
#define  ALX_MSIC2_CALB_START   (1u << 0)  /* r:730 */
#define ALX_MISC3               0x19CC   /* r:732 */
#define  ALX_MISC3_25M_BY_SW    (1u << 1)  /* r:734 */
#define  ALX_MISC3_25M_NOTO_INTNL (1u << 0) /* r:736 */
#define ALX_MSIX_ENTRY_BASE     0x2000   /* r:739 (MSI-X table in BAR0) */
#define  ALX_MSIX_ENTRY_SIZE    16u        /* PCI MSIX entry size */
#define  ALX_MSIX_ENTRY_CTRL_OFF 12u       /* Vector Control offset in entry */
#define  ALX_MSIX_ENTRY_MASKED  0x1u       /* Vector Control bit 0 */

/* PHY (MII) registers - reg.h:741-761 and IEEE 802.3 clause 22 */
#define ALX_MII_BMCR            0x00
#define  ALX_BMCR_RESET         0x8000u
#define  ALX_BMCR_ANENABLE      0x1000u
#define  ALX_BMCR_ANRESTART     0x0200u
#define ALX_MII_BMSR            0x01     /* reg.h: (BMSR) link status bit 2 */
#define  ALX_BMSR_LSTATUS       0x0004u
#define ALX_MII_ADVERTISE       0x04
#define ALX_MII_CTRL1000        0x09
#define ALX_MII_GIGA_PSSR       0x11     /* reg.h:744 */
#define  ALX_GIGA_PSSR_SPD_DPLX_RESOLVED 0x0800u /* reg.h:745 */
#define  ALX_GIGA_PSSR_DPLX     0x2000u  /* reg.h:746 */
#define  ALX_GIGA_PSSR_10MBS    0x0000u  /* reg.h:748 */
#define  ALX_GIGA_PSSR_100MBS   0x4000u  /* reg.h:749 */
#define  ALX_GIGA_PSSR_1000MBS  0x8000u  /* reg.h:750 */
#define ALX_MII_IER             0x12     /* reg.h:753 */
#define  ALX_IER_LINK_UP        0x0400u  /* reg.h:754 */
#define  ALX_IER_LINK_DOWN      0x0800u  /* reg.h:755 */
#define ALX_MII_ISR             0x13     /* reg.h:758 */
#define ALX_MII_DBG_ADDR        0x1D     /* reg.h:760 */
#define ALX_MII_DBG_DATA        0x1E     /* reg.h:761 */
#define ALX_PHY_INITED          0x003F   /* reg.h:530 */

/* PHY debug / extension defaults written by the reset (reg.h:763-855) */
#define ALX_MIIDBG_ANACTRL      0x00
#define  ALX_ANACTRL_DEF        0x02EF   /* reg.h:766 */
#define ALX_MIIDBG_SYSMODCTRL   0x04
#define  ALX_SYSMODCTRL_IECHOADJ_DEF 0xBB8B /* reg.h:770 */
#define ALX_MIIDBG_SRDSYSMOD    0x05
#define  ALX_SRDSYSMOD_DEF      0x2C46   /* reg.h:774 */
#define ALX_MIIDBG_HIBNEG       0x0B
#define  ALX_HIBNEG_DEF         0xBC40   /* reg.h:779 */
#define ALX_MIIDBG_TST10BTCFG   0x12
#define  ALX_TST10BTCFG_DEF     0x4C04   /* reg.h:784 */
#define ALX_MIIDBG_AZ_ANADECT   0x15
#define  ALX_AZ_ANADECT_DEF     0x3220   /* reg.h:787 */
#define ALX_MIIDBG_LEGCYPS      0x29
#define  ALX_LEGCYPS_DEF        0x129D   /* reg.h:808 */
#define ALX_MIIDBG_TST100BTCFG  0x36
#define  ALX_TST100BTCFG_DEF    0xE12C   /* reg.h:811 */
#define ALX_MIIDBG_GREENCFG2    0x3D
#define  ALX_GREENCFG2_GATE_DFSE_EN 0x0080u /* reg.h:818 */
#define ALX_MIIEXT_PCS          3        /* reg.h:821 */
#define ALX_MIIEXT_VDRVBIAS     0x8062   /* reg.h:835 */
#define  ALX_VDRVBIAS_DEF       0x3      /* reg.h:836 */
#define ALX_MIIEXT_ANEG         7        /* reg.h:839 */
#define ALX_MIIEXT_LOCAL_EEEADV 0x3C     /* reg.h:841 */
#define ALX_MIIEXT_NLP78        0x8027   /* reg.h:853 */
#define  ALX_MIIEXT_NLP78_120M_DEF 0x8A05 /* reg.h:854 */
#define ALX_MIIEXT_S3DIG10      0x8023   /* reg.h:848 */
#define  ALX_MIIEXT_S3DIG10_DEF 0        /* reg.h:851 */

/* Revision encoding of the PCI revision byte (reg.h:46-55, hw.h:501-508) */
#define ALX_PCI_REVID_SHIFT     3
#define ALX_REV_A0              0
#define ALX_REV_B0              2

/* =====================================================================
 * Descriptors (hw.h:101-112 TPD, 149-154 RFD, 239-244 RRD) - little-endian
 * ===================================================================== */
typedef struct {            /* Transmit Packet Descriptor, 16 bytes */
    volatile u16 len;       /* frame length                              */
    volatile u16 vlan_tag;  /* 802.1Q TCI when INS_VLTAG is set          */
    volatile u32 word1;     /* checksum/TSO/VLAN control, EOP at bit 31  */
    volatile u32 addr_lo;   /* 64-bit DMA address of the frame           */
    volatile u32 addr_hi;
} __attribute__((packed)) alx_tpd_t;
#define ALX_TPD_EOP            (1u << 31) /* hw.h:143-144 */
#define ALX_TPD_INS_VLTAG      (1u << 15) /* hw.h:133-134 */
#define ALX_TPD_VLTAGGED       (1u << 14) /* hw.h:131-132 */

typedef struct {            /* Receive Free Descriptor, 8 bytes: the buffer address */
    volatile u32 addr_lo;
    volatile u32 addr_hi;
} __attribute__((packed)) alx_rfd_t;

typedef struct {            /* Receive Return Descriptor, 16 bytes */
    volatile u32 word0;     /* xsum 15:0 | #RFDs 19:16 | RFD start index 31:20 */
    volatile u32 rss_hash;
    volatile u32 word2;     /* VLAN tag 15:0 | protocol id 23:16            */
    volatile u32 word3;     /* length 13:0 | error bits | UPDATED at 31    */
} __attribute__((packed)) alx_rrd_t;
#define ALX_RRD_NOR_MASK       0x000Fu   /* hw.h:249 */
#define ALX_RRD_NOR_SHIFT      16        /* hw.h:250 */
#define ALX_RRD_SI_MASK        0x0FFFu   /* hw.h:251 */
#define ALX_RRD_SI_SHIFT       20        /* hw.h:252 */
#define ALX_RRD_VLTAG_MASK     0xFFFFu   /* hw.h:255 */
#define ALX_RRD_VLTAGGED       (1u << 16) /* hw.h:222 */
#define ALX_RRD_PKTLEN_MASK    0x3FFFu   /* hw.h:213-215 (13:0) */
#define ALX_RRD_ERR_L4         (1u << 14) /* hw.h:220 */
#define ALX_RRD_ERR_IPV4       (1u << 15) /* hw.h:221 */
#define ALX_RRD_ERR_RES        (1u << 20) /* hw.h:226 */
#define ALX_RRD_ERR_FCS        (1u << 21) /* hw.h:227 */
#define ALX_RRD_ERR_LEN        (1u << 30) /* hw.h:236 */
#define ALX_RRD_UPDATED        (1u << 31) /* hw.h:237 */

/* Ring geometry: the reference defaults (main.c:1069-1071) scaled to the
 * fixed memory budget of this kernel: TX 256 (same), RX 256 (512 in the
 * reference), one 1544-byte buffer per RFD (ALX_MAX_FRAME_LEN(1500),
 * hw.h:347-350). */
#define ALX_TX_RING_SIZE       256
#define ALX_RX_RING_SIZE       256
#define ALX_RAW_MTU_1500       1522     /* ALX_RAW_MTU(1500) hw.h:348 */
#define ALX_RX_BUF_SIZE        1544     /* ALX_MAX_FRAME_LEN(1500): ALIGN(1522+16, 8) */
#define ALX_MTU_STD_ALGN       1536     /* reg.h:282 */
#define ALX_SRAM_RXF_LEN_8K    (8 * 1024) /* reg.h:287 */

/* =====================================================================
 * Device state
 * ===================================================================== */
typedef struct {
    volatile u8 *mmio;
    u8   bus, dev, func;
    int  up;
    u8   mac[6];
    u8   rev;                /* PCI revision >> 3 (ALX_REV_*) */
    u8   with_cr;            /* card-reader function present (revision & 1) */
    u8   giga;               /* gigabit part (device id & 1) */
    u32  rx_ctrl;            /* MAC_CTRL shadow, as the reference keeps it */
    int  link_up;
    u32  dma_chnl;

    drv_net_dma_t dma;
    alx_tpd_t    *tpd_ring;
    alx_rfd_t    *rfd_ring;
    alx_rrd_t    *rrd_ring;
    u8  **rx_buf;              /* [ALX_RX_RING_SIZE] carved at setup (kernel image size guard) */
    u8  **rx_buf_free;       /* [ALX_RX_RING_SIZE] recycled buffers */
    int           rx_free_cnt;
    u8  **tx_buf;              /* [ALX_TX_RING_SIZE] frame buffers */
    u16 tx_prod, tx_cons;    /* 16-bit indices, as the silicon indexes    */
    u16 rx_prod, rx_cons;    /* RFD producer (host) / consumer (RRD read) */
    u16 rrd_read;

    u8   irq_mode;           /* bus_pci_irq_mode_t */
    u8   irq_vector;
    u16 num_msix_vectors;
    u32 irq_rx_count, irq_tx_count, irq_other_count;
    u32 int_mask;

    u64 tx_packets, rx_packets, rx_dropped, tx_errors;
} alx_dev_t;

static alx_dev_t g_alx;

static const struct { u16 did; const char *name; } alx_ids[] = {
    { 0x1091, "AR8161" }, { 0xE091, "E2200" }, { 0xE0A1, "E2400" }, { 0xE0B1, "E2500" },
    { 0x1090, "AR8162" }, { 0x10A1, "AR8171" }, { 0x10A0, "AR8172" },  /* reg.h:38-44 */
};
#define ALX_VENDOR 0x1969

/* =====================================================================
 * MMIO + timing helpers
 * ===================================================================== */
static inline u32 alx_r32(alx_dev_t *d, u32 off) { return *(volatile u32 *)(d->mmio + off); }
static inline u16 alx_r16(alx_dev_t *d, u32 off) { return *(volatile u16 *)(d->mmio + off); }
static inline void alx_w32(alx_dev_t *d, u32 off, u32 v) { *(volatile u32 *)(d->mmio + off) = v; }
static inline void alx_w16(alx_dev_t *d, u32 off, u16 v) { *(volatile u16 *)(d->mmio + off) = v; }
/* Posted-write flush (alx_post_write): read the ISR back. */
static inline void alx_post(alx_dev_t *d) { (void)alx_r32(d, ALX_ISR); }

/* Microsecond-scale busy wait.  The kernel has no calibrated udelay; the
 * same volatile spin the sibling drivers use (bcm57xx, igb) is applied and
 * the reference's intended delay is cited at each call site. */
static void alx_delay(int us) {
    for (volatile int i = 0; i < us * 100; i++) { }
}
static int alx_wait_clear(alx_dev_t *d, u32 reg, u32 mask, int tries) {
    for (int i = 0; i < tries; i++) {
        if ((alx_r32(d, reg) & mask) == 0) return 0;
        alx_delay(10);    /* reference: udelay(10) per iteration */
    }
    return -1;
}

/* =====================================================================
 * MDIO (hw.c:61-127): clause-22 frame through ALX_MDIO; clause-45
 * extension through ALX_MDIO_EXTN + ALX_MDIO.MODE_EXT; debug registers
 * are clause-22 registers 0x1D/0x1E (hw.c:149-158).
 * ===================================================================== */
static int alx_mdio_wait(alx_dev_t *d) {
    for (int i = 0; i < 120; i++) {            /* ALX_MDIO_MAX_AC_TO */
        if (!(alx_r32(d, ALX_MDIO) & ALX_MDIO_BUSY)) return 0;
        alx_delay(10);
    }
    return -1;
}
static int alx_mdio_clause22(alx_dev_t *d, int write, u16 reg, u16 *val) {
    u32 clk = d->link_up ? ALX_MDIO_CLK_SEL_25MD4 : ALX_MDIO_CLK_SEL_25MD128;
    u32 v = ALX_MDIO_SPRES_PRMBL | (clk << ALX_MDIO_CLK_SEL_SHIFT) |
            ((u32)(reg & 0x1F) << ALX_MDIO_REG_SHIFT) | ALX_MDIO_START |
            (write ? ((u32)(*val) & ALX_MDIO_DATA_MASK) : ALX_MDIO_OP_READ);
    alx_w32(d, ALX_MDIO, v);
    if (alx_mdio_wait(d) != 0) return -1;
    if (!write) *val = (u16)(alx_r32(d, ALX_MDIO) & ALX_MDIO_DATA_MASK);
    return 0;
}
static int alx_mdio_ext(alx_dev_t *d, int write, u8 devad, u16 reg, u16 *val) {
    u32 clk = d->link_up ? ALX_MDIO_CLK_SEL_25MD4 : ALX_MDIO_CLK_SEL_25MD128;
    alx_w32(d, ALX_MDIO_EXTN, ((u32)devad << ALX_MDIO_EXTN_DEVAD_SHIFT) | reg);
    u32 v = ALX_MDIO_SPRES_PRMBL | (clk << ALX_MDIO_CLK_SEL_SHIFT) |
            ALX_MDIO_MODE_EXT | ALX_MDIO_START |
            (write ? ((u32)(*val) & ALX_MDIO_DATA_MASK) : ALX_MDIO_OP_READ);
    alx_w32(d, ALX_MDIO, v);
    if (alx_mdio_wait(d) != 0) return -1;
    if (!write) *val = (u16)(alx_r32(d, ALX_MDIO) & ALX_MDIO_DATA_MASK);
    return 0;
}
static int alx_phy_read(alx_dev_t *d, u16 reg, u16 *v)  { return alx_mdio_clause22(d, 0, reg, v); }
static int alx_phy_write(alx_dev_t *d, u16 reg, u16 v)  { return alx_mdio_clause22(d, 1, reg, &v); }
static int alx_phy_dbg_write(alx_dev_t *d, u16 reg, u16 v) {
    u16 a = reg;
    if (alx_mdio_clause22(d, 1, ALX_MII_DBG_ADDR, &a) != 0) return -1;
    return alx_mdio_clause22(d, 1, ALX_MII_DBG_DATA, &v);
}
static int alx_phy_dbg_read(alx_dev_t *d, u16 reg, u16 *v) {
    u16 a = reg;
    if (alx_mdio_clause22(d, 1, ALX_MII_DBG_ADDR, &a) != 0) return -1;
    return alx_mdio_clause22(d, 0, ALX_MII_DBG_DATA, v);
}
static int alx_phy_ext_write(alx_dev_t *d, u8 devad, u16 reg, u16 v) {
    return alx_mdio_ext(d, 1, devad, reg, &v);
}

/* =====================================================================
 * Station address (hw.c:277-322): STAD0/STAD1 are big-endian; when they
 * hold nothing valid the eFuse and then the flash/eeprom copy is loaded.
 * ===================================================================== */
static int alx_mac_valid(const u8 *a) {
    u32 o = (u32)a[0] | a[1] | a[2] | a[3] | a[4] | a[5];
    return o != 0 && !(a[0] & 0x01);        /* non-zero, not multicast */
}
static int alx_read_mac(alx_dev_t *d) {
    u32 mac0 = alx_r32(d, ALX_STAD0), mac1 = alx_r32(d, ALX_STAD1);
    d->mac[0] = (u8)(mac1 >> 8);
    d->mac[1] = (u8)mac1;
    d->mac[2] = (u8)(mac0 >> 24);
    d->mac[3] = (u8)(mac0 >> 16);
    d->mac[4] = (u8)(mac0 >> 8);
    d->mac[5] = (u8)mac0;
    return alx_mac_valid(d->mac) ? 0 : -1;
}
static int alx_get_perm_mac(alx_dev_t *d) {
    if (alx_read_mac(d) == 0) return 0;
    /* eFuse load (hw.c:299-306) */
    u32 v = alx_r32(d, ALX_SLD);
    if ((v & (ALX_SLD_STAT | ALX_SLD_START)) == 0) {
        alx_w32(d, ALX_SLD, v | ALX_SLD_START);
        if (alx_wait_clear(d, ALX_SLD, ALX_SLD_START, 100) == 0 && alx_read_mac(d) == 0)
            return 0;
    }
    /* flash / eeprom load (hw.c:308-319) */
    v = alx_r32(d, ALX_EFLD);
    if (v & (ALX_EFLD_F_EXIST | ALX_EFLD_E_EXIST)) {
        if ((v & (ALX_EFLD_STAT | ALX_EFLD_START)) == 0) {
            alx_w32(d, ALX_EFLD, v | ALX_EFLD_START);
            if (alx_wait_clear(d, ALX_EFLD, ALX_EFLD_START, 100) == 0 && alx_read_mac(d) == 0)
                return 0;
        }
    }
    return -1;
}
static void alx_set_mac(alx_dev_t *d, const u8 *a) {
    /* hw.c:324-333: STAD0 = bytes 2..5 (BE), STAD1 = bytes 0..1 (BE) */
    alx_w32(d, ALX_STAD0, ((u32)a[2] << 24) | ((u32)a[3] << 16) | ((u32)a[4] << 8) | a[5]);
    alx_w32(d, ALX_STAD1, ((u32)a[0] << 8) | a[1]);
}

/* =====================================================================
 * Reset sequences
 * ===================================================================== */
/* Stop RXQ/TXQ and wait until MAC/DMA are idle (hw.c:376-399). */
static int alx_stop_mac(alx_dev_t *d) {
    alx_w32(d, ALX_RXQ0, alx_r32(d, ALX_RXQ0) & ~ALX_RXQ0_EN);
    alx_w32(d, ALX_TXQ0, alx_r32(d, ALX_TXQ0) & ~ALX_TXQ0_EN);
    alx_delay(40);
    d->rx_ctrl &= ~(ALX_MAC_CTRL_RX_EN | ALX_MAC_CTRL_TX_EN);
    alx_w32(d, ALX_MAC_CTRL, d->rx_ctrl);
    return alx_wait_clear(d, ALX_MAC_STS, ALX_MAC_STS_IDLE, 50); /* ALX_DMA_MAC_RST_TO */
}
/* Whole-MAC reset (hw.c:401-488). */
static int alx_reset_mac(alx_dev_t *d) {
    int a_cr = (d->rev == ALX_REV_A0) && d->with_cr;
    /* disable all interrupts, RXQ/TXQ */
    alx_w32(d, ALX_MSIX_MASK, 0xFFFFFFFFu);
    alx_w32(d, ALX_IMR, 0);
    alx_w32(d, ALX_ISR, ALX_ISR_DIS);
    if (alx_stop_mac(d) != 0) return -1;
    /* mac reset workaroud */
    alx_w32(d, ALX_RFD_PIDX, 1);
    u32 pmctrl = 0;
    if (a_cr) {
        /* L0s/L1 disabled before the reset (PMCTRL bits 3 and 12) */
        pmctrl = alx_r32(d, 0x12F8 /* ALX_PMCTRL r:82 */);
        if (pmctrl & ((1u << 3) | (1u << 12)))
            alx_w32(d, 0x12F8, pmctrl & ~((1u << 3) | (1u << 12)));
    }
    /* reset whole mac safely */
    u32 val = alx_r32(d, ALX_MASTER);
    alx_w32(d, ALX_MASTER, val | ALX_MASTER_DMA_MAC_RST | ALX_MASTER_OOB_DIS);
    alx_delay(10);
    int i;
    for (i = 0; i < 50; i++) {
        if (alx_r32(d, ALX_RFD_PIDX) == 0) break;
        alx_delay(10);
    }
    for (; i < 50; i++) {
        val = alx_r32(d, ALX_MASTER);
        if ((val & ALX_MASTER_DMA_MAC_RST) == 0) break;
        alx_delay(10);
    }
    if (i == 50) return -1;
    alx_delay(10);
    if (a_cr) {
        alx_w32(d, ALX_MASTER, val | ALX_MASTER_PCLKSEL_SRDS);
        if (pmctrl & ((1u << 3) | (1u << 12))) alx_w32(d, 0x12F8, pmctrl);
    }
    /* oscillator handling (hw.c:463-477 + alx_reset_osc 335-374) */
    val = alx_r32(d, ALX_MISC3);
    alx_w32(d, ALX_MISC3, (val & ~ALX_MISC3_25M_BY_SW) | ALX_MISC3_25M_NOTO_INTNL);
    val = alx_r32(d, ALX_MISC);
    if (d->rev >= ALX_REV_B0) {
        val = (val & ~(ALX_MISC_PSW_OCP_DEF << ALX_MISC_PSW_OCP_SHIFT)) |
              (ALX_MISC_PSW_OCP_DEF << ALX_MISC_PSW_OCP_SHIFT);
        val &= ~ALX_MISC_INTNLOSC_OPEN;
        alx_w32(d, ALX_MISC, val);
        alx_w32(d, ALX_MISC, val | ALX_MISC_INTNLOSC_OPEN);
        u32 v2 = alx_r32(d, ALX_MSIC2) & ~ALX_MSIC2_CALB_START;
        alx_w32(d, ALX_MSIC2, v2);
        alx_w32(d, ALX_MSIC2, v2 | ALX_MSIC2_CALB_START);
    } else {
        val &= ~ALX_MISC_INTNLOSC_OPEN;
        if (d->rev == ALX_REV_A0) val &= ~ALX_MISC_ISO_EN;
        alx_w32(d, ALX_MISC, val | ALX_MISC_INTNLOSC_OPEN);
        alx_w32(d, ALX_MISC, val);
    }
    alx_delay(20);
    val = alx_r32(d, ALX_MISC3);
    alx_w32(d, ALX_MISC3, (val & ~ALX_MISC3_25M_BY_SW) | ALX_MISC3_25M_NOTO_INTNL);
    val = alx_r32(d, ALX_MISC);
    val &= ~ALX_MISC_INTNLOSC_OPEN;
    if (d->rev == ALX_REV_A0) val &= ~ALX_MISC_ISO_EN;
    alx_w32(d, ALX_MISC, val);
    alx_delay(20);
    /* driver controls speed/duplex and hash algorithm */
    alx_w32(d, ALX_MAC_CTRL, d->rx_ctrl);
    val = alx_r32(d, ALX_SERDES);
    alx_w32(d, ALX_SERDES, val | ALX_SERDES_MACCLK_SLWDWN | ALX_SERDES_PHYCLK_SLWDWN);
    return 0;
}
/* PHY core reset + the documented default writes (hw.c:490-556). */
static void alx_reset_phy(alx_dev_t *d) {
    u32 val = alx_r32(d, ALX_PHY_CTRL);
    val &= ~(ALX_PHY_CTRL_DSPRST_OUT | ALX_PHY_CTRL_IDDQ | ALX_PHY_CTRL_GATE_25M |
             ALX_PHY_CTRL_POWER_DOWN | ALX_PHY_CTRL_100AB_EN | ALX_PHY_CTRL_PLL_ON |
             ALX_PHY_CTRL_LED_MODE);
    val |= ALX_PHY_CTRL_RST_ANALOG | ALX_PHY_CTRL_HIB_PULSE | ALX_PHY_CTRL_HIB_EN;
    alx_w32(d, ALX_PHY_CTRL, val);
    alx_delay(10);
    alx_w32(d, ALX_PHY_CTRL, val | ALX_PHY_CTRL_DSPRST_OUT);
    alx_delay(800);                                  /* DSPRST_TO: 80 x 10 us */
    /* phy power saving & hib */
    (void)alx_phy_dbg_write(d, ALX_MIIDBG_LEGCYPS, ALX_LEGCYPS_DEF);
    (void)alx_phy_dbg_write(d, ALX_MIIDBG_SYSMODCTRL, ALX_SYSMODCTRL_IECHOADJ_DEF);
    (void)alx_phy_ext_write(d, ALX_MIIEXT_PCS, ALX_MIIEXT_VDRVBIAS, ALX_VDRVBIAS_DEF);
    /* EEE advertisement off */
    val = alx_r32(d, ALX_LPI_CTRL);
    alx_w32(d, ALX_LPI_CTRL, val & ~ALX_LPI_CTRL_EN);
    (void)alx_phy_ext_write(d, ALX_MIIEXT_ANEG, ALX_MIIEXT_LOCAL_EEEADV, 0);
    (void)alx_phy_dbg_write(d, ALX_MIIDBG_TST10BTCFG, ALX_TST10BTCFG_DEF);
    (void)alx_phy_dbg_write(d, ALX_MIIDBG_SRDSYSMOD, ALX_SRDSYSMOD_DEF);
    (void)alx_phy_dbg_write(d, ALX_MIIDBG_TST100BTCFG, ALX_TST100BTCFG_DEF);
    (void)alx_phy_dbg_write(d, ALX_MIIDBG_ANACTRL, ALX_ANACTRL_DEF);
    u16 g = 0;
    if (alx_phy_dbg_read(d, ALX_MIIDBG_GREENCFG2, &g) == 0)
        (void)alx_phy_dbg_write(d, ALX_MIIDBG_GREENCFG2, (u16)(g & ~ALX_GREENCFG2_GATE_DFSE_EN));
    (void)alx_phy_ext_write(d, ALX_MIIEXT_ANEG, ALX_MIIEXT_NLP78, ALX_MIIEXT_NLP78_120M_DEF);
    (void)alx_phy_ext_write(d, ALX_MIIEXT_ANEG, ALX_MIIEXT_S3DIG10, ALX_MIIEXT_S3DIG10_DEF);
    /* phy interrupt mask */
    (void)alx_phy_write(d, ALX_MII_IER, ALX_IER_LINK_UP | ALX_IER_LINK_DOWN);
}
/* PCIe-level reset (hw.c:560-605).  The ASPM enable of the reference
 * (alx_enable_aspm, a power-saving step) is deliberately not applied:
 * it writes the device's PCIe link control registers for L0s/L1 latency,
 * has no part in the datapath and is left at the firmware's setting. */
static void alx_reset_pcie(alx_dev_t *d) {
    u32 cs = driver_pci_read_config(d->bus, d->dev, d->func, 0x04);
    /* PCI command: bus master + memory + I/O decode, INTx# not disabled */
    cs = (cs & 0xFFFF0000u) | 0x0007u;
    driver_pci_write_config(d->bus, d->dev, d->func, 0x04, cs);
    alx_w32(d, ALX_WOL0, 0);                           /* clear WoL setting/status */
    u32 val = alx_r32(d, ALX_PDLL_TRNS1);
    alx_w32(d, ALX_PDLL_TRNS1, val & ~ALX_PDLL_TRNS1_D3PLLOFF_EN);
    val = alx_r32(d, ALX_UE_SVRT);                     /* mask some pcie error bits */
    alx_w32(d, ALX_UE_SVRT, val & ~(ALX_UE_SVRT_DLPROTERR | ALX_UE_SVRT_FCPROTERR));
    /* wol 25M & pclk (hw.c:585-599) */
    val = alx_r32(d, ALX_MASTER);
    if (d->rev == ALX_REV_A0 && d->with_cr) {
        if (!(val & ALX_MASTER_WAKEN_25M) || !(val & ALX_MASTER_PCLKSEL_SRDS))
            alx_w32(d, ALX_MASTER, val | ALX_MASTER_PCLKSEL_SRDS | ALX_MASTER_WAKEN_25M);
    } else {
        if (!(val & ALX_MASTER_WAKEN_25M) || (val & ALX_MASTER_PCLKSEL_SRDS))
            alx_w32(d, ALX_MASTER, (val & ~ALX_MASTER_PCLKSEL_SRDS) | ALX_MASTER_WAKEN_25M);
    }
    alx_delay(10);
}
/* Was the PHY already brought up by the firmware? (hw.c:237-257) */
static int alx_phy_configured(alx_dev_t *d) {
    u32 val = alx_r32(d, ALX_PHY_CTRL);
    if ((val & ALX_PHY_CTRL_DSPRST_OUT) == 0) return 0;      /* PHY in reset */
    val = alx_r32(d, ALX_DRV);
    if (((val >> ALX_DRV_PHY_SHIFT) & 0xFFu) == ALX_DRV_PHY_UNKNOWN) return 0;
    u16 v = 0;
    if (alx_phy_read(d, ALX_MII_DBG_ADDR, &v) != 0) return 0; /* hw.c:252: register 0x1D */
    return v == ALX_PHY_INITED;
}
/* Advertise everything and restart autonegotiation (hw.c:722-776). */
static int alx_setup_speed(alx_dev_t *d) {
    u16 a = 0;
    if (alx_mdio_clause22(d, 1, ALX_MII_DBG_ADDR, &a) != 0) return -1;
    u32 val = alx_r32(d, ALX_DRV);
    val &= ~(0xFFu << ALX_DRV_PHY_SHIFT);
    /* ADVERTISE_CSMA | 10/100 all modes | Pause; 1000BASE-T full; AN restart */
    u16 adv = 0x0001u | 0x0020u | 0x0040u | 0x0080u | 0x0100u | 0x0400u;
    u16 giga = d->giga ? 0x0200u : 0;
    u16 cr = ALX_BMCR_RESET | ALX_BMCR_ANENABLE | ALX_BMCR_ANRESTART;
    int err = alx_phy_write(d, ALX_MII_ADVERTISE, adv) |
              alx_phy_write(d, ALX_MII_CTRL1000, giga) |
              alx_phy_write(d, ALX_MII_BMCR, cr);
    if (err == 0) {
        u16 inited = ALX_PHY_INITED;
        (void)alx_mdio_clause22(d, 1, ALX_MII_DBG_ADDR, &inited);
        val |= ALX_DRV_PHY_AUTO | ALX_DRV_PHY_DUPLEX | ALX_DRV_PHY_PAUSE;
        if (d->giga) val |= ALX_DRV_PHY_1000;
        val |= ALX_DRV_PHY_100 | ALX_DRV_PHY_10;
    }
    alx_w32(d, ALX_DRV, val);
    return err;
}

/* =====================================================================
 * Rings + basic configuration (main.c:450-486, hw.c:931-1032)
 * ===================================================================== */
static int alx_alloc_rings(alx_dev_t *d) {
    drv_net_dma_init(&d->dma);

    d->rx_buf = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * ALX_RX_RING_SIZE);
    d->rx_buf_free = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * ALX_RX_RING_SIZE);
    d->tx_buf = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * ALX_TX_RING_SIZE);
    if (!d->rx_buf || !d->rx_buf_free || !d->tx_buf) return -1;
    d->tpd_ring = (alx_tpd_t *)drv_net_dma_pages(&d->dma, 1);   /* 256*16 = 4 KiB */
    d->rfd_ring = (alx_rfd_t *)drv_net_dma_pages(&d->dma, 1);   /* 256*8  = 2 KiB */
    d->rrd_ring = (alx_rrd_t *)drv_net_dma_pages(&d->dma, 1);   /* 256*16 = 4 KiB */
    if (!d->tpd_ring || !d->rfd_ring || !d->rrd_ring) return -1;
    memset(d->tpd_ring, 0, ALX_TX_RING_SIZE * sizeof(alx_tpd_t));
    memset(d->rfd_ring, 0, ALX_RX_RING_SIZE * sizeof(alx_rfd_t));
    memset(d->rrd_ring, 0, ALX_RX_RING_SIZE * sizeof(alx_rrd_t));
    d->rx_free_cnt = 0;
    for (int i = 0; i < ALX_RX_RING_SIZE; i++) {
        u8 *b = (u8 *)drv_net_dma_alloc(&d->dma, ALX_RX_BUF_SIZE);
        if (!b) return -1;
        d->rx_buf_free[d->rx_free_cnt++] = b;
    }
    for (int i = 0; i < ALX_TX_RING_SIZE; i++) {
        u8 *b = (u8 *)drv_net_dma_alloc(&d->dma, ALX_RX_BUF_SIZE);
        if (!b) return -1;
        d->tx_buf[i] = b;
    }
    return 0;
}
/* Hand free buffers to the RX ring (main.c:71-139): the RFD carries the
 * buffer address; the producer index register is the doorbell. */
static void alx_refill(alx_dev_t *d) {
    u16 cur = d->rx_prod;
    while (d->rx_free_cnt > 0 && d->rx_buf[cur] == NULL) {
        u16 next = (u16)((cur + 1) % ALX_RX_RING_SIZE);
        if (next == d->rx_cons) break;
        u8 *b = d->rx_buf_free[--d->rx_free_cnt];
        d->rx_buf[cur] = b;
        d->rfd_ring[cur].addr_lo = (u32)(uintptr_t)b;
        d->rfd_ring[cur].addr_hi = 0;
        cur = next;
    }
    __asm__ volatile("sfence" ::: "memory");
    d->rx_prod = cur;
    alx_w16(d, ALX_RFD_PIDX, cur);
}
static void alx_init_ring_ptrs(alx_dev_t *d) {
    /* main.c:450-486 */
    d->tx_prod = d->tx_cons = 0;
    d->rx_cons = d->rrd_read = 0;
    alx_w32(d, ALX_TPD_PRI0_ADDR_LO, (u32)(uintptr_t)d->tpd_ring);
    alx_w32(d, ALX_RRD_ADDR_LO, (u32)(uintptr_t)d->rrd_ring);
    alx_w32(d, ALX_RFD_ADDR_LO, (u32)(uintptr_t)d->rfd_ring);
    alx_w32(d, ALX_TX_BASE_ADDR_HI, 0);
    alx_w32(d, ALX_TPD_RING_SZ, ALX_TX_RING_SIZE);
    alx_w32(d, ALX_RX_BASE_ADDR_HI, 0);
    alx_w32(d, ALX_RRD_RING_SZ, ALX_RX_RING_SIZE);
    alx_w32(d, ALX_RFD_RING_SZ, ALX_RX_RING_SIZE);
    alx_w32(d, ALX_RFD_BUF_SZ, ALX_RX_BUF_SIZE);
    alx_w32(d, ALX_SRAM9, ALX_SRAM_LOAD_PTR);     /* load the pointers into the chip */
    /* every buffer still posted from an earlier run returns to the free list */
    for (int i = 0; i < ALX_RX_RING_SIZE; i++) {
        if (d->rx_buf[i] != NULL && d->rx_free_cnt < ALX_RX_RING_SIZE)
            d->rx_buf_free[d->rx_free_cnt++] = d->rx_buf[i];
        d->rx_buf[i] = NULL;
    }
    d->rx_prod = 0;
}
static void alx_configure_basic(alx_dev_t *d) {
    /* hw.c:931-1032 */
    alx_set_mac(d, d->mac);
    alx_w32(d, ALX_CLK_GATE, ALX_CLK_GATE_ALL);
    if (d->rev >= ALX_REV_B0)
        alx_w32(d, ALX_IDLE_DECISN_TIMER, ALX_IDLE_DECISN_TIMER_DEF);
    alx_w32(d, ALX_SMB_TIMER, 400u * 500u);                 /* smb_timer 400 (main.c:1063) */
    u32 val = alx_r32(d, ALX_MASTER);
    alx_w32(d, ALX_MASTER, val | ALX_MASTER_IRQMOD2_EN | ALX_MASTER_IRQMOD1_EN |
                               ALX_MASTER_SYSALVTIMER_EN);
    alx_w32(d, ALX_IRQ_MODU_TIMER, (200u >> 1));            /* imt 200 (main.c:1071) */
    alx_w32(d, ALX_INT_RETRIG, ALX_INT_RETRIG_TO);
    alx_w32(d, ALX_TINT_TPD_THRSHLD, ALX_TX_RING_SIZE / 3);  /* ith_tpd = tx_ringsz / 3 */
    alx_w32(d, ALX_TINT_TIMER, 200);
    alx_w32(d, ALX_MTU, ALX_RAW_MTU_1500);
    u32 val1 = (ALX_RAW_MTU_1500 + 7) >> 3;
    alx_w32(d, ALX_TXQ1, val1 | ALX_TXQ1_ERRLGPKT_DROP_EN);
    alx_w32(d, ALX_TXQ0,
            ((u32)ALX_TXQ_TPD_BURSTPREF_DEF << 0) | ALX_TXQ0_MODE_ENHANCE |
            ALX_TXQ0_LSO_8023_EN | ALX_TXQ0_SUPT_IPOPT |
            ((u32)ALX_TXQ0_TXF_BURST_PREF_DEF << ALX_TXQ0_TXF_BURST_PREF_SHIFT));
    alx_w32(d, ALX_HQTPD,
            ((u32)ALX_TXQ_TPD_BURSTPREF_DEF << 0) | ((u32)ALX_TXQ_TPD_BURSTPREF_DEF << 4) |
            ((u32)ALX_TXQ_TPD_BURSTPREF_DEF << 8) | ALX_HQTPD_BURST_EN);
    /* rx flow-control thresholds from the SRAM FIFO size */
    val = alx_r32(d, ALX_SRAM5) & ALX_SRAM_RXF_LEN_MASK;
    val <<= 3;
    u32 xon;
    if (val > ALX_SRAM_RXF_LEN_8K)
        xon = (val - ALX_RXQ2_RXF_FLOW_CTRL_RSVD) >> 3;
    else
        xon = (val - ALX_MTU_STD_ALGN) >> 3;
    alx_w32(d, ALX_RXQ2, ((u32)(ALX_MTU_STD_ALGN >> 3) << ALX_RXQ2_RXF_XOFF_THRESH_SHIFT) |
                            (xon << ALX_RXQ2_RXF_XON_THRESH_SHIFT));
    val = ((u32)ALX_RXQ0_NUM_RFD_PREF_DEF << ALX_RXQ0_NUM_RFD_PREF_SHIFT) |
          ((u32)ALX_RXQ0_RSS_MODE_DIS << ALX_RXQ0_RSS_MODE_SHIFT) |
          ((u32)ALX_RXQ0_IDT_TBL_SIZE_DEF << ALX_RXQ0_IDT_TBL_SIZE_SHIFT) |
          ALX_RXQ0_RSS_HSTYP_ALL | ALX_RXQ0_RSS_HASH_EN | ALX_RXQ0_IPV6_PARSE_EN;
    if (d->giga) val |= ALX_RXQ0_ASPM_THRESH_100M;
    alx_w32(d, ALX_RXQ0, val);
    /* DMA: ordered reads, read-request priority to data, 512-byte read
     * bursts (ALX_DEV_CTRL_MAXRRS_MIN = 2, reg.h:58) */
    alx_w32(d, ALX_DMA,
            ((u32)ALX_DMA_RORDER_MODE_OUT << 0) | ALX_DMA_RREQ_PRI_DATA |
            ((u32)2 << ALX_DMA_RREQ_BLEN_SHIFT) |
            ((u32)ALX_DMA_WDLY_CNT_DEF << ALX_DMA_WDLY_CNT_SHIFT) |
            ((u32)ALX_DMA_RDLY_CNT_DEF << ALX_DMA_RDLY_CNT_SHIFT) |
            ((u32)(d->dma_chnl - 1) << ALX_DMA_RCHNL_SEL_SHIFT));
    alx_w32(d, ALX_WRR,
            ((u32)ALX_WRR_PRI_RESTRICT_NONE << ALX_WRR_PRI_SHIFT) |
            (4u << 0) | (4u << 8) | (4u << 16) | (4u << 24));
    /* the reference disables RSS right after this (main.c:1144) */
    alx_w32(d, ALX_RXQ0, alx_r32(d, ALX_RXQ0) & ~ALX_RXQ0_RSS_HASH_EN);
}
static void alx_start_mac(alx_dev_t *d) {
    /* hw.c:607-627 */
    alx_w32(d, ALX_RXQ0, alx_r32(d, ALX_RXQ0) | ALX_RXQ0_EN);
    alx_w32(d, ALX_TXQ0, alx_r32(d, ALX_TXQ0) | ALX_TXQ0_EN);
    u32 mac = d->rx_ctrl;
    u16 pssr = 0;
    if (alx_phy_read(d, ALX_MII_GIGA_PSSR, &pssr) == 0 && (pssr & ALX_GIGA_PSSR_SPD_DPLX_RESOLVED)) {
        if (pssr & ALX_GIGA_PSSR_DPLX) mac |= ALX_MAC_CTRL_FULLD; else mac &= ~ALX_MAC_CTRL_FULLD;
        u32 speed = ((pssr >> 14) & 0x3u);   /* ALX_GIGA_PSSR_SPEED = 0xC000 */
        mac &= ~(0x3u << ALX_MAC_CTRL_SPEED_SHIFT);
        mac |= (speed == 2 ? ALX_MAC_CTRL_SPEED_1000 : ALX_MAC_CTRL_SPEED_10_100) << ALX_MAC_CTRL_SPEED_SHIFT;
    }
    mac |= ALX_MAC_CTRL_TX_EN | ALX_MAC_CTRL_RX_EN;
    d->rx_ctrl = mac;
    alx_w32(d, ALX_MAC_CTRL, mac);
}

/* =====================================================================
 * Interrupt routing through WP-09a (bus_pci_irq_alloc): MSI-X entry 0
 * when the capability exists, else MSI, else polling.  The handler only
 * acknowledges the device and counts; net_poll() drains the rings.
 * ===================================================================== */
static void alx_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    alx_dev_t *d = (alx_dev_t *)ctx;
    if (!d || !d->up) return;
    u32 intr = alx_r32(d, ALX_ISR);
    if (intr & ALX_ISR_DIS) return;              /* not ours / already disabled */
    /* acknowledge + disable, then re-enable (main.c:357-380) */
    alx_w32(d, ALX_ISR, intr | ALX_ISR_DIS);
    if (intr & ALX_ISR_RX_Q0) d->irq_rx_count++;
    else if (intr & ALX_ISR_TX_Q0) d->irq_tx_count++;
    else d->irq_other_count++;
    u16 isr = 0;
    (void)alx_phy_read(d, ALX_MII_ISR, &isr);    /* clear the PHY interrupt (hw.c:915-921) */
    alx_w32(d, ALX_ISR, 0);
    alx_post(d);
}
static void alx_irq_setup(alx_dev_t *d) {
    /* every queue -> vector 0 (main.c:806-827, the single-vector mapping) */
    alx_w32(d, ALX_MSI_MAP_TBL1, 0);
    alx_w32(d, ALX_MSI_MAP_TBL2, 0);
    alx_w32(d, ALX_MSI_ID_MAP, 0);
    wp11c_irq_setup(d->bus, d->dev, d->func, alx_irq_handler, d, "alx",
                    &d->irq_mode, &d->irq_vector, &d->num_msix_vectors);
    if (d->irq_mode == 3) {
        /* un-mask MSI-X entry 0 (hw.c:1034-1045) */
        alx_w32(d, ALX_MSIX_ENTRY_BASE + 0 * ALX_MSIX_ENTRY_SIZE + ALX_MSIX_ENTRY_CTRL_OFF, 0);
        alx_post(d);
    }
}
static void alx_irq_enable(alx_dev_t *d) {
    /* main.c:915-929 */
    alx_w32(d, ALX_ISR, 0);
    d->int_mask = ALX_ISR_PCIE_LNKDOWN | ALX_ISR_DMAW | ALX_ISR_DMAR |    /* FATAL */
                  ALX_ISR_RXF_OV | ALX_ISR_TXF_UR | ALX_ISR_RFD_UR |      /* ALERT */
                  ALX_ISR_PHY | ALX_ISR_TX_Q0 | ALX_ISR_RX_Q0;
    if (d->irq_mode == 0) {
        /* polling: keep the summary bit disabled so no line is held */
        alx_w32(d, ALX_IMR, 0);
        return;
    }
    alx_w32(d, ALX_IMR, d->int_mask);
    alx_post(d);
}

/* =====================================================================
 * Framework operations
 * ===================================================================== */
static int alx_ops_send(driver_nic_device_t *ndev, const void *buf, int len);
static int alx_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen);
static int alx_ops_link(driver_nic_device_t *ndev);
static int alx_ops_mac(driver_nic_device_t *ndev, u8 mac[6]);
static int alx_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]);

static const driver_nic_ops_t alx_nic_ops = {
    .send        = alx_ops_send,
    .recv        = alx_ops_recv,
    .link_status = alx_ops_link,
    .get_mac     = alx_ops_mac,
    .set_mac     = alx_ops_set_mac,
};

static int alx_get_queue_info(driver_nic_device_t *ndev, nic_queue_info_t *out) {
    (void)ndev;
    alx_dev_t *d = &g_alx;
    if (!out || !d->up) return -1;
    out->num_tx_queues = 1;                 /* TPD priority queue 0 */
    out->num_rx_queues = 1;                 /* the single RFD/RRD ring pair */
    out->num_msix_vectors = d->num_msix_vectors;
    out->rss_enabled = 0;                   /* RSS off, as the reference runs it */
    out->rss_table_size = 0;
    out->rss_key_len = 0;
    out->rss_type = 0;
    out->queue_rx[0] = d->rx_packets;
    out->queue_tx[0] = d->tx_packets;
    for (int q = 1; q < NIC_MAX_QUEUES; q++) { out->queue_rx[q] = 0; out->queue_tx[q] = 0; }
    return 0;
}
static int alx_get_irq_info(driver_nic_device_t *ndev, nic_irq_info_t *out) {
    (void)ndev;
    alx_dev_t *d = &g_alx;
    if (!out || !d->up) return -1;
    wp11c_irq_info(d->irq_mode, d->irq_vector, out);
    return 0;
}
static const driver_nic_ops_ext_t g_alx_ext_ops = {
    .get_queue_info = alx_get_queue_info,
    .get_irq_info   = alx_get_irq_info,
};

static int alx_setup(alx_dev_t *d, u8 bus, u8 dev, u8 func) {
    memset(d, 0, sizeof(*d));
    d->bus = bus; d->dev = dev; d->func = func;
    /* PCI Local Bus Spec 3.0, 6.2.5.1: BAR0 must be the memory BAR. */
    u32 raw = driver_pci_read_config(bus, dev, func, 0x10);
    if (!raw || (raw & 0x1)) return -1;
    u32 bar0 = driver_pci_read_bar(bus, dev, func, 0);
    if (!bar0) return -1;
    u32 cs = driver_pci_read_config(bus, dev, func, 0x04);
    driver_pci_write_config(bus, dev, func, 0x04, cs | 0x0007u);
    d->mmio = (volatile u8 *)(uintptr_t)(bar0 & 0xFFFFFFF0u);

    u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
    u16 did = (u16)(ids >> 16);
    u8  revision = (u8)(driver_pci_read_config(bus, dev, func, 0x08) & 0xFFu);
    d->rev = (u8)(revision >> ALX_PCI_REVID_SHIFT);
    d->with_cr = (u8)(revision & 0x1u);
    d->giga = (u8)(did & 0x1u);
    d->dma_chnl = (u8)(d->rev >= ALX_REV_B0 ? 4 : 2);   /* main.c:1040 */
    if (d->rev > 3 /* ALX_REV_C0 */) return -1;
    /* MAC_CTRL shadow as the reference initialises it (main.c:1085-1092) */
    d->rx_ctrl = ALX_MAC_CTRL_WOLSPED_SWEN | ALX_MAC_CTRL_MHASH_ALG_HI5B |
                 ALX_MAC_CTRL_BRD_EN | ALX_MAC_CTRL_PCRCE | ALX_MAC_CTRL_CRCE |
                 ALX_MAC_CTRL_RXFC_EN | ALX_MAC_CTRL_TXFC_EN |
                 (7u << ALX_MAC_CTRL_PRMBLEN_SHIFT);
    d->int_mask = ALX_ISR_PCIE_LNKDOWN | ALX_ISR_DMAW | ALX_ISR_DMAR | ALX_ISR_SMB |
                  ALX_ISR_MANU | ALX_ISR_TIMER;          /* ALX_ISR_MISC hw.h:359 */

    /* Reference order (main.c:1798-1820): PCIe reset, PHY reset when the
     * firmware did not bring the PHY up, MAC reset, speed/duplex. */
    alx_reset_pcie(d);
    int phy_ok = alx_phy_configured(d);
    if (!phy_ok) alx_reset_phy(d);
    if (alx_reset_mac(d) != 0) return -1;
    if (!phy_ok && alx_setup_speed(d) != 0) return -1;
    if (alx_get_perm_mac(d) != 0) {
        /* No valid address anywhere: a locally administered one derived
         * from the PCI coordinates, as the sibling drivers do. */
        d->mac[0] = 0x02; d->mac[1] = 0x00; d->mac[2] = 0x5A;   /* "Z" */
        d->mac[3] = bus; d->mac[4] = dev; d->mac[5] = func;
    }
    if (alx_alloc_rings(d) != 0) {
        if (d->dma.over4g)
            screen_console_puts(l0_tr_("net_alx_dma_memory_above_gib_refused"));
        return -1;
    }
    alx_init_ring_ptrs(d);
    alx_configure_basic(d);
    alx_w32(d, ALX_HASH_TBL0, 0);                /* no multicast hash entries */
    alx_w32(d, ALX_HASH_TBL1, 0);
    alx_w32(d, ALX_MAC_CTRL, d->rx_ctrl);        /* main.c:1147 */
    alx_refill(d);
    alx_irq_setup(d);
    /* clear old interrupts, then enable (main.c:1158-1160) */
    alx_w32(d, ALX_ISR, ~ALX_ISR_DIS);
    alx_start_mac(d);
    alx_irq_enable(d);
    d->up = 1;
    return 0;
}

int alx_init(driver_pci_dev_t *pdev) {
    if (g_alx.up) return 0;
    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
        int known = 0;
        for (unsigned i = 0; i < sizeof(alx_ids) / sizeof(alx_ids[0]); i++)
            if ((u16)(ids & 0xFFFF) == ALX_VENDOR && (u16)(ids >> 16) == alx_ids[i].did) { known = 1; break; }
        if (!known) return -1;
    } else {
        int found = 0;
        for (unsigned i = 0; i < sizeof(alx_ids) / sizeof(alx_ids[0]) && !found; i++)
            if (driver_pci_find_device(ALX_VENDOR, alx_ids[i].did, &bus, &dev, &func) == 0)
                found = 1;
        if (!found) return -1;
    }
    if (alx_setup(&g_alx, bus, dev, func) != 0) {
        screen_console_puts(l0_tr_("net_alx_init_failed"));
        return -1;
    }
    return wp11c_register("alx", NIC_TYPE_ALX, g_alx.mac, bus, dev, func, ALX_VENDOR,
                          (u16)(driver_pci_read_config(bus, dev, func, 0x00) >> 16), &g_alx,
                          &alx_nic_ops, &g_alx_ext_ops, "net_alx_arxx_at", g_alx.irq_mode) >= 0 ? 0 : -1;
}

/* Reap completed TX descriptors by the consumer index (main.c:164-204). */
static void alx_tx_reap(alx_dev_t *d) {
    u16 hw = alx_r16(d, ALX_TPD_PRI0_CIDX);
    while (d->tx_cons != hw) {
        d->tx_cons = (u16)((d->tx_cons + 1) % ALX_TX_RING_SIZE);
    }
}
static int alx_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    alx_dev_t *d = &g_alx;
    if (!d->up || !buf || len <= 0 || len > ALX_RX_BUF_SIZE) return -1;
    alx_tx_reap(d);
    u16 inflight = (u16)((d->tx_prod - d->tx_cons) % ALX_TX_RING_SIZE);
    if (inflight >= ALX_TX_RING_SIZE - 1) { d->tx_errors++; return -1; }
    u16 slot = d->tx_prod;
    u8 *dma = d->tx_buf[slot];
    memcpy(dma, buf, (usize)len);
    alx_tpd_t *t = &d->tpd_ring[slot];
    t->addr_lo = (u32)(uintptr_t)dma;
    t->addr_hi = 0;
    t->vlan_tag = 0;
    t->len = (u16)len;
    t->word1 = ALX_TPD_EOP;
    __asm__ volatile("sfence" ::: "memory");
    d->tx_prod = (u16)((d->tx_prod + 1) % ALX_TX_RING_SIZE);
    alx_w16(d, ALX_TPD_PRI0_PIDX, d->tx_prod);      /* doorbell (main.c:1561) */
    /* Honest completion: wait (bounded) for the consumer index to pass
     * the descriptor, as the bcm57xx driver does; a timeout is reported,
     * never counted as sent. */
    for (int t2 = 0; t2 < 20000; t2++) {
        if (alx_r16(d, ALX_TPD_PRI0_CIDX) == d->tx_prod) { d->tx_cons = d->tx_prod; d->tx_packets++; return len; }
        alx_delay(10);
    }
    d->tx_errors++;
    return -1;
}
static int alx_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    alx_dev_t *d = &g_alx;
    if (!d->up || !buf) return -1;
    alx_rrd_t *rrd = &d->rrd_ring[d->rrd_read];
    if (!(rrd->word3 & ALX_RRD_UPDATED)) return 0;  /* nothing refreshed */
    rrd->word3 &= ~ALX_RRD_UPDATED;
    u32 w0 = rrd->word0;
    if (((w0 >> ALX_RRD_SI_SHIFT) & ALX_RRD_SI_MASK) != d->rx_cons ||
        ((w0 >> ALX_RRD_NOR_SHIFT) & ALX_RRD_NOR_MASK) != 1) {
        /* descriptor ring out of sync (main.c:233-239): drop and resync */
        d->rx_dropped++;
        d->rx_cons = (u16)((d->rx_cons + 1) % ALX_RX_RING_SIZE);
        d->rrd_read = (u16)((d->rrd_read + 1) % ALX_RX_RING_SIZE);
        return 0;
    }
    u8 *data = d->rx_buf[d->rx_cons];
    d->rx_buf[d->rx_cons] = NULL;
    u8 *freed = data;
    int len = 0;
    u32 w3 = rrd->word3;
    rrd->word3 = 0;
    if (w3 & (ALX_RRD_ERR_RES | ALX_RRD_ERR_LEN)) {
        d->rx_dropped++;
    } else {
        len = (int)(w3 & ALX_RRD_PKTLEN_MASK) - 4;       /* strip FCS (main.c:257-258) */
        if (len < 14 || len > ALX_RX_BUF_SIZE) { len = 0; d->rx_dropped++; }
    }
    if (len > maxlen) len = maxlen;
    if (len > 0) {
        memcpy(buf, data, (usize)len);
        d->rx_packets++;
    }
    d->rx_cons = (u16)((d->rx_cons + 1) % ALX_RX_RING_SIZE);
    d->rrd_read = (u16)((d->rrd_read + 1) % ALX_RX_RING_SIZE);
    if (d->rx_free_cnt < ALX_RX_RING_SIZE) d->rx_buf_free[d->rx_free_cnt++] = freed;
    alx_refill(d);
    return len;
}
static int alx_ops_link(driver_nic_device_t *ndev) {
    (void)ndev;
    alx_dev_t *d = &g_alx;
    if (!d->up) return -1;
    u16 bmsr = 0;
    if (alx_phy_read(d, ALX_MII_BMSR, &bmsr) != 0) return -1;
    if (alx_phy_read(d, ALX_MII_BMSR, &bmsr) != 0) return -1;   /* latched-low: read twice */
    d->link_up = (bmsr & ALX_BMSR_LSTATUS) ? 1 : 0;
    return d->link_up;
}
static int alx_ops_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    (void)ndev;
    if (!mac) return -1;
    for (int k = 0; k < 6; k++) mac[k] = g_alx.mac[k];
    return 0;
}
static int alx_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]) {
    (void)ndev;
    alx_dev_t *d = &g_alx;
    if (!mac || !d->up || alx_mac_valid(mac) == 0) return -1;
    alx_set_mac(d, mac);
    /* read back and only then accept */
    u8 rd[6];
    u32 m0 = alx_r32(d, ALX_STAD0), m1 = alx_r32(d, ALX_STAD1);
    rd[0] = (u8)(m1 >> 8); rd[1] = (u8)m1; rd[2] = (u8)(m0 >> 24);
    rd[3] = (u8)(m0 >> 16); rd[4] = (u8)(m0 >> 8); rd[5] = (u8)m0;
    for (int k = 0; k < 6; k++) if (rd[k] != mac[k]) return -1;
    for (int k = 0; k < 6; k++) d->mac[k] = mac[k];
    return 0;
}

/* ---- file-local driver identity, collected by the framework ---- */
static int nic_probe_alx(void) { return alx_init(NULL); }
static const nic_drv_ops_t g_nic_probe_alx = { nic_probe_alx };
OC_DRIVER_DECL("nic", "alx", &g_nic_probe_alx, "Atheros AR816x/AR817x (alx)");
