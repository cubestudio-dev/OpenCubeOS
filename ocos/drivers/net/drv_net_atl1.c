/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11c-wired-nics-other
 * File: drivers/net/drv_net_atl1.c
 * Purpose: Qualcomm Atheros L1 (atl1): AR8151 Gigabit (PCI 1969:1048) -
 *          one TPD transmit queue, one RFD/RRD receive queue pair, the
 *          coalescing message block (CMB) completion model of the reference,
 *          MSI through the WP-09a bus layer.
 *
 * Basis (B level - no official register manual is public; the A-level
 * search record is in the package verification record):
 *   Linux 6.12.124  drivers/net/ethernet/atheros/atlx/
 *     atl1.h   - L1 descriptors, queue registers, defaults (cited as "h:")
 *     atlx.h   - shared register map (cited as "x:")
 *     atl1.c   - reset, PHY, ring setup, configuration, RX/TX, interrupt
 *     atlx.c   - interrupt mask helpers, PHY interrupt clear
 *   Only hardware facts were taken; the implementation is independent and
 *   Apache 2.0 (no GPL text copied).
 *
 * Honesty statement (真机待验): no QEMU model, no L1 hardware.  Every
 * hardware interaction is source-verified against the reference only.
 *
 * Capability facts:
 *   - Queues / RSS: the L1 has a single TPD ring, a single RFD/RRD ring
 *     pair (h:122-134, 232-238) and no indirection-table or RSS-key
 *     registers; the reference runs one TX and one RX queue.  Multi-queue
 *     and RSS are therefore NOT APPLICABLE to this silicon.
 *   - Interrupts: the reference enables MSI (pci_enable_msi in atl1_up);
 *     this driver asks the bus layer for MSI (MSI-X if a part advertises
 *     it), falling back to polling.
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
 * Register map (BAR0).  "x:" = atlx.h line, "h:" = atl1.h line, "c:" = atl1.c line.
 * ===================================================================== */
#define ATL1_VENDOR             0x1969     /* pci_ids.h PCI_VENDOR_ID_ATTANSIC */
#define ATL1_DEV_L1             0x1048     /* pci_ids.h PCI_DEVICE_ID_ATTANSIC_L1 */

#define ATL1_REG_SPI_FLASH_CTRL 0x0200     /* x:48  */
#define  ATL1_SPI_CTRL_START    0x800      /* x:56  */
#define  ATL1_SPI_CTRL_LDSTART  0x8000     /* x:58  */
#define  ATL1_SPI_CTRL_WAIT_READY 0x10000000u /* x:71 */
#define  ATL1_SPI_CTRL_INS_SHIFT 8         /* x:55  */
#define  ATL1_SPI_CTRL_INS_MASK 0x7        /* x:54  */
#define  ATL1_SPI_CTRL_CS_SETUP_SHIFT 24   /* x:68  */
#define  ATL1_SPI_CTRL_CLK_LO_SHIFT 20     /* x:63  */
#define  ATL1_SPI_CTRL_CLK_HI_SHIFT 22     /* x:66  */
#define  ATL1_SPI_CTRL_CS_HOLD_SHIFT 18    /* x:62  */
#define  ATL1_SPI_CTRL_CS_HI_SHIFT 16      /* x:60  */
#define ATL1_REG_SPI_ADDR       0x0204     /* x:73  */
#define ATL1_REG_SPI_DATA       0x0208     /* x:75  */
#define ATL1_REG_SPI_FLASH_OP_PROGRAM 0x210 /* x:84 */
#define ATL1_REG_SPI_FLASH_OP_SC_ERASE 0x211 /* x:85 */
#define ATL1_REG_SPI_FLASH_OP_CHIP_ERASE 0x212 /* x:86 */
#define ATL1_REG_SPI_FLASH_OP_RDID 0x213   /* x:87  */
#define ATL1_REG_SPI_FLASH_OP_WREN 0x214   /* x:88  */
#define ATL1_REG_SPI_FLASH_OP_RDSR 0x215   /* x:89  */
#define ATL1_REG_SPI_FLASH_OP_WRSR 0x216   /* x:90  */
#define ATL1_REG_SPI_FLASH_OP_READ 0x217   /* x:91  */
#define ATL1_REG_PCIE_CAP_LIST  0x0058     /* x:35  */
#define ATL1_REG_PCIE_FLOW_CTRL 0x1008     /* c:1639 (pcie flow control mode) */
#define  ATL1_PCIE_FLOW_MODE    0x8000     /* c:1640 */
#define ATL1_REG_LTSSM_TEST_MODE 0x12FC    /* x:127 */
#define ATL1_REG_MASTER_CTRL    0x1400     /* x:131 */
#define  ATL1_MASTER_CTRL_SOFT_RST (1u << 0) /* x:132 */
#define  ATL1_MASTER_CTRL_ITIMER_EN (1u << 2) /* x:134 */
#define  ATL1_MASTER_CTRL_MANUAL_INT (1u << 3) /* x:135 */
#define ATL1_REG_IRQ_MODU_TIMER_INIT 0x1408 /* x:145 (16-bit write) */
#define ATL1_REG_PHY_ENABLE     0x140C     /* x:147 (16-bit) */
#define ATL1_REG_CMBDISDMA_TIMER 0x140E    /* x:150 (16-bit write) */
#define ATL1_REG_IDLE_STATUS    0x1410     /* x:153 */
#define ATL1_REG_MDIO_CTRL      0x1414     /* x:156 */
#define  ATL1_MDIO_DATA_MASK    0xFFFF     /* x:157 */
#define  ATL1_MDIO_REG_ADDR_SHIFT 16       /* x:160 */
#define  ATL1_MDIO_RW_READ      0x200000   /* x:161 */
#define  ATL1_MDIO_SUP_PREAMBLE 0x400000   /* x:162 */
#define  ATL1_MDIO_START        0x800000   /* x:163 */
#define  ATL1_MDIO_CLK_SEL_SHIFT 24        /* x:164 */
#define  ATL1_MDIO_BUSY         0x8000000  /* x:172 */
#define ATL1_MDIO_WAIT_TIMES    30         /* h:66  */
#define ATL1_REG_MAC_CTRL       0x1480     /* x:193 */
#define  ATL1_MAC_CTRL_TX_EN    (1u << 0)  /* x:194 */
#define  ATL1_MAC_CTRL_RX_EN    (1u << 1)  /* x:195 */
#define  ATL1_MAC_CTRL_TX_FLOW  (1u << 2)  /* x:196 */
#define  ATL1_MAC_CTRL_RX_FLOW  (1u << 3)  /* x:197 */
#define  ATL1_MAC_CTRL_DUPLX    (1u << 5)  /* x:199 */
#define  ATL1_MAC_CTRL_ADD_CRC  (1u << 6)  /* x:200 */
#define  ATL1_MAC_CTRL_PAD      (1u << 7)  /* x:201 */
#define  ATL1_MAC_CTRL_PRMLEN_SHIFT 10     /* x:204 */
#define  ATL1_MAC_CTRL_PROMIS_EN (1u << 15) /* x:207 */
#define  ATL1_MAC_CTRL_SPEED_SHIFT 20      /* h:73  */
#define  ATL1_MAC_CTRL_SPEED_MASK 0x300000 /* h:74  */
#define  ATL1_MAC_CTRL_SPEED_1000 2        /* h:75  */
#define  ATL1_MAC_CTRL_SPEED_10_100 1      /* h:76  */
#define  ATL1_MAC_CTRL_MC_ALL_EN (1u << 25) /* x:208 */
#define  ATL1_MAC_CTRL_BC_EN    (1u << 26) /* x:209 */
#define ATL1_REG_MAC_IPG_IFG    0x1484     /* x:212 */
#define ATL1_REG_MAC_STA_ADDR   0x1488     /* x:223 */
#define ATL1_REG_RX_HASH_TABLE  0x1490     /* x:226 */
#define ATL1_REG_MAC_HALF_DUPLX_CTRL 0x1498 /* x:229 */
#define ATL1_REG_MTU            0x149C     /* x:244 */
#define ATL1_REG_SRAM_RFD_LEN   0x1504     /* h:101 */
#define ATL1_REG_SRAM_RRD_LEN   0x150C     /* h:103 */
#define ATL1_REG_SRAM_RXF_LEN   0x1524     /* h:109 */
#define ATL1_REG_LOAD_PTR       0x1534     /* h:119 */
#define ATL1_REG_DESC_BASE_ADDR_HI 0x1540  /* x:270 */
#define ATL1_REG_DESC_RFD_ADDR_LO 0x1544   /* h:122 */
#define ATL1_REG_DESC_RRD_ADDR_LO 0x1548   /* h:123 */
#define ATL1_REG_DESC_TPD_ADDR_LO 0x154C   /* h:124 */
#define ATL1_REG_DESC_CMB_ADDR_LO 0x1550   /* h:125 */
#define ATL1_REG_DESC_SMB_ADDR_LO 0x1554   /* h:126 */
#define ATL1_REG_DESC_RFD_RRD_RING_SIZE 0x1558 /* h:127 */
#define ATL1_REG_DESC_TPD_RING_SIZE 0x155C /* h:132 */
#define ATL1_REG_TXQ_CTRL       0x1580     /* h:137 */
#define  ATL1_TXQ_CTRL_EN       0x20       /* h:140 */
#define  ATL1_TXQ_CTRL_ENH_MODE 0x40       /* h:141 */
#define  ATL1_TXQ_CTRL_TPD_FETCH_TH_SHIFT 8 /* h:142 */
#define  ATL1_TXQ_CTRL_TXF_BURST_NUM_SHIFT 16 /* h:144 */
#define ATL1_REG_TX_JUMBO_TASK_TH_TPD_IPG 0x1584 /* h:148 */
#define ATL1_REG_RXQ_CTRL       0x15A0     /* h:155 */
#define  ATL1_RXQ_CTRL_RRD_BURST_THRESH_SHIFT 8 /* h:158 */
#define  ATL1_RXQ_CTRL_RFD_PREF_MIN_IPG_SHIFT 16 /* h:160 */
#define  ATL1_RXQ_CTRL_CUT_THRU_EN 0x40000000u /* h:162 */
#define  ATL1_RXQ_CTRL_EN       0x80000000u /* h:163 */
#define ATL1_REG_RXQ_JMBOSZ_RRDTIM 0x15A4  /* h:166 */
#define  ATL1_RXQ_JMBO_LKAH_SHIFT 11        /* h:170 */
#define  ATL1_RXQ_RRD_TIMER_SHIFT 16        /* h:172 */
#define ATL1_REG_RXQ_RXF_PAUSE_THRESH 0x15A8 /* h:175 */
#define  ATL1_RXF_PAUSE_TH_HI_SHIFT 16      /* h:176 */
#define  ATL1_RXF_PAUSE_TH_LO_SHIFT 0       /* h:178 */
#define ATL1_REG_RXQ_RRD_PAUSE_THRESH 0x15AC /* h:182 */
#define  ATL1_RRD_PAUSE_TH_HI_SHIFT 0       /* h:183 */
#define  ATL1_RRD_PAUSE_TH_LO_SHIFT 16      /* h:185 */
#define ATL1_REG_DMA_CTRL       0x15C0     /* h:189 */
#define  ATL1_DMA_CTRL_DMAR_BURST_LEN_SHIFT 4 /* h:194 */
#define  ATL1_DMA_CTRL_DMAW_BURST_LEN_SHIFT 7 /* h:196 */
#define  ATL1_DMA_CTRL_DMAR_EN  0x400      /* h:198 */
#define  ATL1_DMA_CTRL_DMAW_EN  0x800      /* h:199 */
#define ATL1_REG_CSMB_CTRL      0x15D0     /* h:202 */
#define  ATL1_CSMB_CTRL_CMB_EN  4          /* h:205 */
#define  ATL1_CSMB_CTRL_SMB_EN  8          /* h:206 */
#define ATL1_REG_CMB_WRITE_TH   0x15D4     /* h:209 */
#define ATL1_REG_CMB_WRITE_TIMER 0x15D8    /* h:216 */
#define ATL1_REG_SMB_TIMER      0x15E4     /* h:229 */
#define ATL1_REG_MAILBOX        0x15F0     /* h:232 */
#define  ATL1_MB_RFD_PROD_INDX_SHIFT 0      /* h:233 */
#define  ATL1_MB_RFD_PROD_INDX_MASK  0x7FF  /* h:234 */
#define  ATL1_MB_RRD_CONS_INDX_SHIFT 11     /* h:235 */
#define  ATL1_MB_RRD_CONS_INDX_MASK  0x7FF  /* h:236 */
#define  ATL1_MB_TPD_PROD_INDX_SHIFT 22     /* h:237 */
#define  ATL1_MB_TPD_PROD_INDX_MASK  0x3FF  /* h:238 */
#define ATL1_REG_ISR            0x1600     /* x:275 */
#define  ATL1_ISR_SMB           (1u << 0)  /* h:241 */
#define  ATL1_ISR_GPHY          (1u << 12) /* h:253 */
#define  ATL1_ISR_CMB_RX        (1u << 20) /* h:258 */
#define  ATL1_ISR_CMB_TX        (1u << 21) /* h:259 */
#define  ATL1_ISR_PHY_LINKDOWN  (1u << 28) /* x:280 */
#define  ATL1_ISR_DMAR_TO_RST   (1u << 10) /* h:251 */
#define  ATL1_ISR_DMAW_TO_RST   (1u << 11) /* h:252 */
#define  ATL1_ISR_DIS_INT       0x80000000u /* x:281 */
#define  ATL1_ISR_DIS_SMB       0x20000000u /* h:262 */
#define  ATL1_ISR_DIS_DMA       0x40000000u /* h:263 */
#define ATL1_REG_IMR            0x1604     /* x:284 */

/* PHY (MII) registers - x:292-442 */
#define ATL1_MII_BMCR           0x00
#define  ATL1_BMCR_RESET        0x8000     /* x:312 */
#define  ATL1_BMCR_ANENABLE     0x1000     /* x:307 */
#define ATL1_MII_BMSR           0x01
#define  ATL1_BMSR_LSTATUS      0x0004
#define ATL1_MII_ADVERTISE      0x04
#define  ATL1_ADVERTISE_10HALF  0x0020     /* x:350 */
#define  ATL1_ADVERTISE_10FULL  0x0040     /* x:351 */
#define  ATL1_ADVERTISE_100HALF 0x0080     /* x:352 */
#define  ATL1_ADVERTISE_100FULL 0x0100     /* x:353 */
#define  ATL1_ADVERTISE_PAUSE   0x0400     /* x:355 */
#define  ATL1_ADVERTISE_PAUSE_ASYM 0x0800  /* x:356 */
#define ATL1_MII_CTRL1000       0x09       /* x:292 MII_ATLX_CR */
#define  ATL1_CTRL1000_1000FULL 0x0200     /* x:364 */
#define ATL1_MII_PSSR           0x11       /* x:296 */
#define  ATL1_PSSR_SPD_DPLX_RESOLVED 0x0800 /* x:437 */
#define  ATL1_PSSR_DPLX         0x2000     /* x:438 */
#define  ATL1_PSSR_SPEED        0xC000     /* x:439 */
#define  ATL1_PSSR_1000MBS      0x8000     /* x:442 */
#define ATL1_MII_INT_STATUS     0x13       /* atlx.c:180 (PHY reg 19) */

/* =====================================================================
 * Descriptor formats (atl1.h)
 * ===================================================================== */
/* Transmit packet descriptor - 16 bytes (h:535-539) */
typedef struct {
    u64 buffer_addr;
    u32 word2;                 /* BUFLEN 13:0 | DMAINT 14 | PKTINT 15 | VLAN 31:16 (h:488-495) */
    u32 word3;                 /* EOP 0 | COALESCE 1 | INS_VL_TAG 2 | CSUM/TSO bits (h:498-533) */
} atl1_tpd_t;
#define ATL1_TPD_BUFLEN_MASK    0x3FFF
#define ATL1_TPD_EOP            (1u << 0)

/* Receive free descriptor - 12 bytes, packed (h:422-428) */
typedef struct {
    u64 buffer_addr;
    u16 buf_len;
    u16 coalesce;
} __attribute__((packed)) atl1_rfd_t;

/* Receive return descriptor - 16 bytes (h:382-398) */
typedef struct {
    u8  num_buf;
    u8  resved;
    u16 buf_indx;
    u16 rx_chksum;
    u16 pkt_size;              /* valid when non-zero (xsz.valid) */
    u16 pkt_flg;
    u16 err_flg;
    u16 resved2;
    u16 vlan_tag;
} atl1_rrd_t;
#define ATL1_RRD_PKT_FLAG_ERR   0x0200     /* h:402 */
#define ATL1_RRD_PKT_FLAG_VLAN  0x0100     /* h:401 */
#define ATL1_RRD_ERR_CRC        0x0001     /* h:410 */
#define ATL1_RRD_ERR_CODE       0x0002     /* h:411 */
#define ATL1_RRD_ERR_DRIBBLE    0x0004     /* h:412 */
#define ATL1_RRD_ERR_TRUNC      0x0020     /* h:415 */

/* Coalescing message block - 12 bytes (h:371-379) */
typedef struct {
    u32 int_stats;
    u16 rrd_prod_idx;
    u16 rfd_cons_idx;
    u16 update;
    u16 tpd_cons_idx;
} atl1_cmb_t;

/* =====================================================================
 * Device state
 * ===================================================================== */
#define ATL1_TX_RING_SIZE   256          /* ATL1_DEFAULT_TPD (h:565) */
#define ATL1_RX_RING_SIZE   512          /* ATL1_DEFAULT_RFD (h:568) */
#define ATL1_MAX_FRAME      1522         /* mtu + ETH_HLEN + FCS + VLAN (c:936) */
#define ATL1_RX_BUF_LEN     1528         /* (max_frame_size + 7) & ~7 (c:938) */
#define ATL1_TPD_FETCH_TH   16

typedef struct {
    volatile u8 *mmio;
    u8   bus, dev, func;
    int  up;
    u8   mac[6];
    u16 dev_rev;
    u32 intr_mask;
    int  link_up;

    drv_net_dma_t dma;
    atl1_tpd_t  *tpd_ring;
    atl1_rfd_t  *rfd_ring;
    atl1_rrd_t  *rrd_ring;
    atl1_cmb_t  *cmb;
    u8          *smb;
    /* index arrays are carved from the PMM at setup: the kernel image
     * must stay below the 0x400000 identity-window boundary (linker.ld) */
    u8  **rx_buf;              /* [ATL1_RX_RING_SIZE] buffers handed to the NIC */
    u8  **rx_free;             /* [ATL1_RX_RING_SIZE] recycled buffers            */
    int   rx_free_cnt;
    u8  **tx_buf;              /* [ATL1_TX_RING_SIZE] frame buffers               */
    u16  tx_prod, tx_cons, rx_prod, rx_cons, rrd_clean;

    u8   irq_mode, irq_vector;
    u16  num_msix_vectors;
    u32  irq_rx, irq_tx, irq_other;

    u64  tx_packets, rx_packets, rx_dropped, tx_errors;
} atl1_dev_t;

static atl1_dev_t g_atl1;

/* =====================================================================
 * MMIO + timing
 * ===================================================================== */
static inline u32 atl1_r32(atl1_dev_t *d, u32 off) { return *(volatile u32 *)(d->mmio + off); }
static inline u16 atl1_r16(atl1_dev_t *d, u32 off) { return *(volatile u16 *)(d->mmio + off); }
static inline void atl1_w32(atl1_dev_t *d, u32 off, u32 v) { *(volatile u32 *)(d->mmio + off) = v; }
static inline void atl1_w16(atl1_dev_t *d, u32 off, u16 v) { *(volatile u16 *)(d->mmio + off) = v; }
static inline void atl1_w8(atl1_dev_t *d, u32 off, u8 v) { *(volatile u8 *)(d->mmio + off) = v; }
static inline void atl1_flush(atl1_dev_t *d) { (void)atl1_r32(d, ATL1_REG_MASTER_CTRL); }
static void atl1_delay_us(int us) {
    for (volatile int i = 0; i < us * 100; i++) { }
}
static void atl1_delay_ms(int ms) { atl1_delay_us(ms * 1000); }

/* =====================================================================
 * MDIO (atl1.c:340-368, 587-616): clause-22 through REG_MDIO_CTRL.
 * ===================================================================== */
static int atl1_phy_access(atl1_dev_t *d, int write, u8 reg, u16 *val) {
    u32 v = ((u32)(reg & 0x1F) << ATL1_MDIO_REG_ADDR_SHIFT) | ATL1_MDIO_SUP_PREAMBLE |
            (0 << ATL1_MDIO_CLK_SEL_SHIFT) | ATL1_MDIO_START;
    if (write) v |= (u32)(*val) & ATL1_MDIO_DATA_MASK;
    else       v |= ATL1_MDIO_RW_READ;
    atl1_w32(d, ATL1_REG_MDIO_CTRL, v);
    atl1_flush(d);
    for (int i = 0; i < ATL1_MDIO_WAIT_TIMES; i++) {
        atl1_delay_us(2);
        u32 c = atl1_r32(d, ATL1_REG_MDIO_CTRL);
        if (!(c & (ATL1_MDIO_START | ATL1_MDIO_BUSY))) {
            if (!write) *val = (u16)(c & ATL1_MDIO_DATA_MASK);
            return 0;
        }
    }
    return -1;
}
static int atl1_phy_read(atl1_dev_t *d, u8 reg, u16 *v)  { return atl1_phy_access(d, 0, reg, v); }
static int atl1_phy_write(atl1_dev_t *d, u8 reg, u16 v)  { return atl1_phy_access(d, 1, reg, &v); }

/* =====================================================================
 * Station address (atl1.c:416-541): registers, then SPI flash at 0x1F000.
 * ===================================================================== */
static int atl1_mac_valid(const u8 *a) {
    u32 o = (u32)a[0] | a[1] | a[2] | a[3] | a[4] | a[5];
    return o != 0 && !(a[0] & 0x01);
}
static void atl1_mac_from_words(const u32 addr[2], u8 *out) {
    out[0] = (u8)(addr[1] >> 8); out[1] = (u8)addr[1];
    out[2] = (u8)(addr[0] >> 24); out[3] = (u8)(addr[0] >> 16);
    out[4] = (u8)(addr[0] >> 8);  out[5] = (u8)addr[0];
}
static int atl1_spi_read(atl1_dev_t *d, u32 addr, u32 *buf) {
    /* atl1_spi_read (c:370-398) with the CUSTOM_SPI_* timings (c:364-368) */
    atl1_w32(d, ATL1_REG_SPI_DATA, 0);
    atl1_w32(d, ATL1_REG_SPI_ADDR, addr);
    u32 v = ATL1_SPI_CTRL_WAIT_READY | (2u << ATL1_SPI_CTRL_CS_SETUP_SHIFT) | (2u << ATL1_SPI_CTRL_CLK_HI_SHIFT) |
            (2u << ATL1_SPI_CTRL_CLK_LO_SHIFT) | (2u << ATL1_SPI_CTRL_CS_HOLD_SHIFT) | (3u << ATL1_SPI_CTRL_CS_HI_SHIFT) |
            ((1u & ATL1_SPI_CTRL_INS_MASK) << ATL1_SPI_CTRL_INS_SHIFT);
    atl1_w32(d, ATL1_REG_SPI_FLASH_CTRL, v);
    atl1_w32(d, ATL1_REG_SPI_FLASH_CTRL, v | ATL1_SPI_CTRL_START);
    atl1_flush(d);
    for (int i = 0; i < 200; i++) {
        atl1_delay_ms(1);
        v = atl1_r32(d, ATL1_REG_SPI_FLASH_CTRL);
        if (!(v & ATL1_SPI_CTRL_START)) break;
    }
    if (v & ATL1_SPI_CTRL_START) return -1;
    *buf = atl1_r32(d, ATL1_REG_SPI_DATA);
    return 0;
}
static int atl1_read_mac(atl1_dev_t *d) {
    u32 addr[2] = { 0, 0 };
    atl1_mac_from_words((u32[]){ atl1_r32(d, ATL1_REG_MAC_STA_ADDR), atl1_r16(d, ATL1_REG_MAC_STA_ADDR + 4) }, d->mac);
    if (atl1_mac_valid(d->mac)) return 0;
    /* SPI flash: key/value records from 0x1F000, key 0x5A (c:487-511) */
    atl1_w8(d, ATL1_REG_SPI_FLASH_OP_PROGRAM, 0x02);   /* Atmel opcode table (atlx.c:35-41) */
    atl1_w8(d, ATL1_REG_SPI_FLASH_OP_SC_ERASE, 0x52);
    atl1_w8(d, ATL1_REG_SPI_FLASH_OP_CHIP_ERASE, 0x62);
    atl1_w8(d, ATL1_REG_SPI_FLASH_OP_RDID, 0x15);
    atl1_w8(d, ATL1_REG_SPI_FLASH_OP_WREN, 0x06);
    atl1_w8(d, ATL1_REG_SPI_FLASH_OP_RDSR, 0x05);
    atl1_w8(d, ATL1_REG_SPI_FLASH_OP_WRSR, 0x00);
    atl1_w8(d, ATL1_REG_SPI_FLASH_OP_READ, 0x03);
    u16 reg = 0;
    int key_valid = 0;
    for (u32 i = 0; i < 0x1000; i += 4) {
        u32 control;
        if (atl1_spi_read(d, i + 0x1F000, &control) != 0) break;
        if (key_valid) {
            if (reg == ATL1_REG_MAC_STA_ADDR) addr[0] = control;
            else if (reg == ATL1_REG_MAC_STA_ADDR + 4) addr[1] = control;
            key_valid = 0;
        } else if ((control & 0xFF) == 0x5A) {
            key_valid = 1;
            reg = (u16)(control >> 16);
        } else {
            break;
        }
    }
    atl1_mac_from_words(addr, d->mac);
    return atl1_mac_valid(d->mac) ? 0 : -1;
}
static void atl1_set_mac(atl1_dev_t *d, const u8 *a) {
    atl1_w32(d, ATL1_REG_MAC_STA_ADDR,
             ((u32)a[2] << 24) | ((u32)a[3] << 16) | ((u32)a[4] << 8) | a[5]);
    atl1_w32(d, ATL1_REG_MAC_STA_ADDR + 4, ((u32)a[0] << 8) | a[1]);
}

/* =====================================================================
 * Reset sequences (atl1.c)
 * ===================================================================== */
/* PCIe patch (c:1625-1642) */
static void atl1_pcie_patch(atl1_dev_t *d) {
    atl1_w32(d, ATL1_REG_LTSSM_TEST_MODE, 0x6500);
    atl1_w32(d, ATL1_REG_PCIE_FLOW_CTRL, atl1_r32(d, ATL1_REG_PCIE_FLOW_CTRL) | ATL1_PCIE_FLOW_MODE);
}
/* MAC/DMA soft reset (c:238-292) */
static int atl1_reset_hw(atl1_dev_t *d) {
    atl1_w32(d, ATL1_REG_MASTER_CTRL, ATL1_MASTER_CTRL_SOFT_RST);
    atl1_flush(d);
    atl1_w16(d, ATL1_REG_PHY_ENABLE, 1);
    (void)atl1_r16(d, ATL1_REG_PHY_ENABLE);
    atl1_delay_ms(2);
    for (int i = 0; i < 200; i++) {
        if (atl1_r32(d, ATL1_REG_IDLE_STATUS) == 0) return 0;
        atl1_delay_ms(1);
    }
    return -1;
}
/* PHY: link-change interrupt, leave power saving, advertise, reset (c:833-864, 618-631, 693-798) */
static int atl1_phy_init(atl1_dev_t *d) {
    if (atl1_phy_write(d, 18, 0x0C00) != 0) return -1;      /* enable GPHY link-change interrupt */
    if (atl1_phy_write(d, 29, 0x0029) != 0) return -1;      /* leave power-saving state */
    if (atl1_phy_write(d, 30, 0) != 0) return -1;
    u16 adv = ATL1_ADVERTISE_10HALF | ATL1_ADVERTISE_10FULL | ATL1_ADVERTISE_100HALF |
              ATL1_ADVERTISE_100FULL | ATL1_ADVERTISE_PAUSE | ATL1_ADVERTISE_PAUSE_ASYM;
    if (atl1_phy_write(d, ATL1_MII_ADVERTISE, adv) != 0) return -1;
    if (atl1_phy_write(d, ATL1_MII_CTRL1000, ATL1_CTRL1000_1000FULL) != 0) return -1;
    /* atl1_phy_reset: auto-sense -> RESET | ANENABLE */
    int rc = atl1_phy_write(d, ATL1_MII_BMCR, ATL1_BMCR_RESET | ATL1_BMCR_ANENABLE);
    if (rc != 0) {
        for (int i = 0; i < 25; i++) {
            atl1_delay_ms(1);
            if (!(atl1_r32(d, ATL1_REG_MDIO_CTRL) & (ATL1_MDIO_START | ATL1_MDIO_BUSY))) break;
        }
    }
    return rc;
}

/* =====================================================================
 * Ring + MAC configuration (atl1.c:1019-1105, 1451-1623)
 * ===================================================================== */
static int atl1_alloc_rings(atl1_dev_t *d) {
    drv_net_dma_init(&d->dma);
    d->rx_buf  = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * ATL1_RX_RING_SIZE);
    d->rx_free = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * ATL1_RX_RING_SIZE);
    d->tx_buf  = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * ATL1_TX_RING_SIZE);
    if (!d->rx_buf || !d->rx_free || !d->tx_buf) return -1;
    d->tpd_ring = (atl1_tpd_t *)drv_net_dma_pages(&d->dma, 1);             /* 256 x 16 */
    d->rrd_ring = (atl1_rrd_t *)drv_net_dma_pages(&d->dma, 2);             /* 512 x 16 */
    d->rfd_ring = (atl1_rfd_t *)drv_net_dma_pages(&d->dma, 2);             /* 512 x 12  */
    if (!d->tpd_ring || !d->rrd_ring || !d->rfd_ring) return -1;
    memset(d->tpd_ring, 0, ATL1_TX_RING_SIZE * sizeof(atl1_tpd_t));
    memset(d->rrd_ring, 0, ATL1_RX_RING_SIZE * sizeof(atl1_rrd_t));
    memset(d->rfd_ring, 0, ATL1_RX_RING_SIZE * sizeof(atl1_rfd_t));
    d->cmb = (atl1_cmb_t *)drv_net_dma_alloc(&d->dma, 64);
    d->smb = (u8 *)drv_net_dma_alloc(&d->dma, 256);                         /* stats_msg_block: 56 x u32 */
    if (!d->cmb || !d->smb) return -1;
    memset(d->cmb, 0, sizeof(*d->cmb));
    memset(d->smb, 0, 256);
    d->rx_free_cnt = 0;
    for (int i = 0; i < ATL1_RX_RING_SIZE; i++) {
        u8 *b = (u8 *)drv_net_dma_alloc(&d->dma, ATL1_RX_BUF_LEN);
        if (!b) return -1;
        d->rx_free[d->rx_free_cnt++] = b;
    }
    for (int i = 0; i < ATL1_TX_RING_SIZE; i++) {
        u8 *b = (u8 *)drv_net_dma_alloc(&d->dma, ATL1_RX_BUF_LEN);
        if (!b) return -1;
        d->tx_buf[i] = b;
    }
    for (int i = 0; i < ATL1_RX_RING_SIZE; i++) d->rx_buf[i] = NULL;
    return 0;
}
static void atl1_update_mailbox(atl1_dev_t *d) {
    /* atl1_update_mailbox (c:1733-1756) */
    atl1_w32(d, ATL1_REG_MAILBOX,
             ((u32)(d->rx_prod & ATL1_MB_RFD_PROD_INDX_MASK) << ATL1_MB_RFD_PROD_INDX_SHIFT) |
             ((u32)(d->rrd_clean & ATL1_MB_RRD_CONS_INDX_MASK) << ATL1_MB_RRD_CONS_INDX_SHIFT) |
             ((u32)(d->tx_prod & ATL1_MB_TPD_PROD_INDX_MASK) << ATL1_MB_TPD_PROD_INDX_SHIFT));
}
/* Hand free buffers to the NIC (atl1_alloc_rx_buffers c:1830-904): fill from
 * rx_prod while the following slot is not in use, then ring the mailbox. */
static void atl1_refill(atl1_dev_t *d) {
    u16 next = d->rx_prod;
    int n = 0;
    while (d->rx_free_cnt > 0) {
        u16 nn = (u16)((next + 1) % ATL1_RX_RING_SIZE);
        if (nn == d->rx_cons || d->rx_buf[next] != NULL) break;
        u8 *b = d->rx_free[--d->rx_free_cnt];
        d->rx_buf[next] = b;
        d->rfd_ring[next].buffer_addr = (u64)(uintptr_t)b;
        d->rfd_ring[next].buf_len = ATL1_RX_BUF_LEN;
        d->rfd_ring[next].coalesce = 0;
        next = nn;
        n++;
    }
    if (n) {
        __asm__ volatile("sfence" ::: "memory");
        d->rx_prod = next;
        atl1_update_mailbox(d);
    }
}
static void atl1_configure(atl1_dev_t *d) {
    /* atl1_configure (c:1451-1623) with the sw_init defaults (c:928-976) */
    atl1_w32(d, ATL1_REG_ISR, 0xFFFFFFFFu);
    atl1_set_mac(d, d->mac);
    atl1_w32(d, ATL1_REG_DESC_BASE_ADDR_HI, 0);
    atl1_w32(d, ATL1_REG_DESC_RFD_ADDR_LO, (u32)(uintptr_t)d->rfd_ring);
    atl1_w32(d, ATL1_REG_DESC_RRD_ADDR_LO, (u32)(uintptr_t)d->rrd_ring);
    atl1_w32(d, ATL1_REG_DESC_TPD_ADDR_LO, (u32)(uintptr_t)d->tpd_ring);
    atl1_w32(d, ATL1_REG_DESC_CMB_ADDR_LO, (u32)(uintptr_t)d->cmb);
    atl1_w32(d, ATL1_REG_DESC_SMB_ADDR_LO, (u32)(uintptr_t)d->smb);
    atl1_w32(d, ATL1_REG_DESC_RFD_RRD_RING_SIZE, (u32)ATL1_RX_RING_SIZE << 16 | ATL1_RX_RING_SIZE);
    atl1_w32(d, ATL1_REG_DESC_TPD_RING_SIZE, ATL1_TX_RING_SIZE);
    atl1_w32(d, ATL1_REG_LOAD_PTR, 1);
    atl1_update_mailbox(d);
    /* IPG/IFG: ipgt 0x60, min_ifg 0x50, ipgr1 0x40, ipgr2 0x60 (c:952-955) */
    atl1_w32(d, ATL1_REG_MAC_IPG_IFG, (0x60u << 0) | (0x50u << 8) | (0x40u << 16) | (0x60u << 24));
    /* half-duplex: lcol 0x37, max_retry 0xF, EXC_DEF_EN, ABEBT 0xA, jam_ipg 7 (c:956-959) */
    atl1_w32(d, ATL1_REG_MAC_HALF_DUPLX_CTRL,
             0x37u | (0xFu << 12) | 0x10000u | (0xAu << 20) | (7u << 24));
    /* imt = 0 (no moderation): only the ITIMER enable, ict = 50000 */
    atl1_w16(d, ATL1_REG_IRQ_MODU_TIMER_INIT, 0);
    atl1_w32(d, ATL1_REG_MASTER_CTRL, ATL1_MASTER_CTRL_ITIMER_EN);
    atl1_w16(d, ATL1_REG_CMBDISDMA_TIMER, 50000u & 0xFFFFu);
    atl1_w32(d, ATL1_REG_MTU, ATL1_MAX_FRAME);
    /* rx_jumbo_th = rx_buffer_len / 8, rx_jumbo_lkah = 1, rrd_ret_timer = 16 (c:955-958) */
    atl1_w32(d, ATL1_REG_RXQ_JMBOSZ_RRDTIM,
             ((ATL1_RX_BUF_LEN / 8) & 0x7FFu) | (1u << ATL1_RXQ_JMBO_LKAH_SHIFT) | (16u << ATL1_RXQ_RRD_TIMER_SHIFT));
    /* flow control by device revision (c:1546-1556) */
    if (d->dev_rev == 0x8001 || (d->dev_rev >= 0x9001 && d->dev_rev <= 0x9003)) {
        /* set_flow_ctrl_old (c:1390-1414): thresholds from the ring counts */
        u32 hi = ATL1_RX_RING_SIZE / 16, lo = ATL1_RX_RING_SIZE * 7 / 8;
        if (hi < 2) hi = 2;
        atl1_w32(d, ATL1_REG_RXQ_RXF_PAUSE_THRESH, (hi << ATL1_RXF_PAUSE_TH_HI_SHIFT) | (lo << ATL1_RXF_PAUSE_TH_LO_SHIFT));
        lo = ATL1_RX_RING_SIZE / 16; hi = ATL1_RX_RING_SIZE * 7 / 8;
        if (lo < 2) lo = 2;
        atl1_w32(d, ATL1_REG_RXQ_RRD_PAUSE_THRESH, (hi << ATL1_RRD_PAUSE_TH_HI_SHIFT) | (lo << ATL1_RRD_PAUSE_TH_LO_SHIFT));
    } else {
        /* set_flow_ctrl_new (c:1416-1449): thresholds from the SRAM sizes */
        u32 v = atl1_r32(d, ATL1_REG_SRAM_RXF_LEN);
        u32 lo = v / 16, hi = v * 7 / 8;
        if (lo < 192) lo = 192;
        if (hi < lo) hi = lo + 16;
        atl1_w32(d, ATL1_REG_RXQ_RXF_PAUSE_THRESH, (hi << ATL1_RXF_PAUSE_TH_HI_SHIFT) | (lo << ATL1_RXF_PAUSE_TH_LO_SHIFT));
        v = atl1_r32(d, ATL1_REG_SRAM_RRD_LEN);
        lo = v / 8; hi = v * 7 / 8;
        if (lo < 2) lo = 2;
        if (hi < lo) hi = lo + 3;
        atl1_w32(d, ATL1_REG_RXQ_RRD_PAUSE_THRESH, (hi << ATL1_RRD_PAUSE_TH_HI_SHIFT) | (lo << ATL1_RRD_PAUSE_TH_LO_SHIFT));
    }
    /* TXQ: tpd_burst 4, txf_burst 0x100, tpd_fetch_th 16, ENH_MODE, EN (c:960-964) */
    atl1_w32(d, ATL1_REG_TXQ_CTRL,
             (4u << 0) | (0x100u << ATL1_TXQ_CTRL_TXF_BURST_NUM_SHIFT) |
             (ATL1_TPD_FETCH_TH << ATL1_TXQ_CTRL_TPD_FETCH_TH_SHIFT) | ATL1_TXQ_CTRL_ENH_MODE | ATL1_TXQ_CTRL_EN);
    /* tx_jumbo_task_th = (max_frame + 7) >> 3, tpd_fetch_gap 1 (c:963-965) */
    atl1_w32(d, ATL1_REG_TX_JUMBO_TASK_TH_TPD_IPG, ((ATL1_MAX_FRAME + 7) >> 3) | (1u << 16));
    /* RXQ: rfd_burst 8, rrd_burst 8, rfd_fetch_gap 1, CUT_THRU, EN (c:954-957) */
    atl1_w32(d, ATL1_REG_RXQ_CTRL,
             (8u << 0) | (8u << ATL1_RXQ_CTRL_RRD_BURST_THRESH_SHIFT) |
             (1u << ATL1_RXQ_CTRL_RFD_PREF_MIN_IPG_SHIFT) | ATL1_RXQ_CTRL_CUT_THRU_EN | ATL1_RXQ_CTRL_EN);
    /* DMA: 256-byte request blocks, DMAR_EN | DMAW_EN, enhanced order (c:966-969) */
    atl1_w32(d, ATL1_REG_DMA_CTRL,
             ((u32)1 << ATL1_DMA_CTRL_DMAR_BURST_LEN_SHIFT) | ((u32)1 << ATL1_DMA_CTRL_DMAW_BURST_LEN_SHIFT) |
             ATL1_DMA_CTRL_DMAR_EN | ATL1_DMA_CTRL_DMAW_EN | 2u);
    /* CMB/SMB: cmb_tpd 4 -> max(count), cmb_rrd 4, timers 1, smb_timer 100000 (c:970-975) */
    atl1_w32(d, ATL1_REG_CMB_WRITE_TH, ((u32)ATL1_TX_RING_SIZE << 16) | 4u);
    atl1_w32(d, ATL1_REG_CMB_WRITE_TIMER, 1u | (1u << 16));
    atl1_w32(d, ATL1_REG_SMB_TIMER, 100000);
    atl1_w32(d, ATL1_REG_CSMB_CTRL, ATL1_CSMB_CTRL_CMB_EN | ATL1_CSMB_CTRL_SMB_EN);
    atl1_w32(d, ATL1_REG_ISR, 0x3FFFFFFFu);
    atl1_w32(d, ATL1_REG_ISR, 0);
}
static void atl1_setup_mac_ctrl(atl1_dev_t *d) {
    /* atl1_setup_mac_ctrl (c:1241-1276) + atl1_get_speed_and_duplex (c:865-901) */
    u16 pssr = 0;
    int have = (atl1_phy_read(d, ATL1_MII_PSSR, &pssr) == 0) && (pssr & ATL1_PSSR_SPD_DPLX_RESOLVED);
    u32 mac = ATL1_MAC_CTRL_TX_EN | ATL1_MAC_CTRL_RX_EN | ATL1_MAC_CTRL_TX_FLOW | ATL1_MAC_CTRL_RX_FLOW |
              ATL1_MAC_CTRL_ADD_CRC | ATL1_MAC_CTRL_PAD | (7u << ATL1_MAC_CTRL_PRMLEN_SHIFT) | ATL1_MAC_CTRL_BC_EN;
    if (!have || (pssr & ATL1_PSSR_DPLX)) mac |= ATL1_MAC_CTRL_DUPLX;
    u32 speed = (have && ((pssr & ATL1_PSSR_SPEED) == ATL1_PSSR_1000MBS)) ? ATL1_MAC_CTRL_SPEED_1000 : ATL1_MAC_CTRL_SPEED_10_100;
    mac = (mac & ~ATL1_MAC_CTRL_SPEED_MASK) | (speed << ATL1_MAC_CTRL_SPEED_SHIFT);
    atl1_w32(d, ATL1_REG_MAC_CTRL, mac);
}

/* =====================================================================
 * Interrupt routing (WP-09a bus layer)
 * ===================================================================== */
static void atl1_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    atl1_dev_t *d = (atl1_dev_t *)ctx;
    if (!d || !d->up) return;
    u32 status = *(volatile u32 *)&d->cmb->int_stats;
    if (status == 0) return;
    if (status & ATL1_ISR_GPHY) { u16 dummy = 0; (void)atl1_phy_read(d, ATL1_MII_INT_STATUS, &dummy); }
    /* ack + disable, then re-enable CMB DMA (atl1_intr c:2512-2593) */
    atl1_w32(d, ATL1_REG_ISR, status | ATL1_ISR_DIS_INT);
    d->cmb->int_stats = 0;
    if (status & ATL1_ISR_CMB_RX) d->irq_rx++;
    else if (status & ATL1_ISR_CMB_TX) d->irq_tx++;
    else d->irq_other++;
    atl1_w32(d, ATL1_REG_ISR, ATL1_ISR_DIS_SMB | ATL1_ISR_DIS_DMA);
    atl1_flush(d);
}
static void atl1_irq_setup(atl1_dev_t *d) {
    wp11c_irq_setup(d->bus, d->dev, d->func, atl1_irq_handler, d, "atl1",
                     &d->irq_mode, &d->irq_vector, &d->num_msix_vectors);
}
static void atl1_irq_enable(atl1_dev_t *d) {
    /* IMR_NORMAL_MASK (h:274-277) */
    d->intr_mask = ATL1_ISR_SMB | ATL1_ISR_GPHY | ATL1_ISR_PHY_LINKDOWN | ATL1_ISR_DMAR_TO_RST |
                   ATL1_ISR_DMAW_TO_RST | ATL1_ISR_CMB_TX | ATL1_ISR_CMB_RX;
    atl1_w32(d, ATL1_REG_IMR, d->irq_mode ? d->intr_mask : 0);
    atl1_flush(d);
}

/* =====================================================================
 * Framework operations
 * ===================================================================== */
static int atl1_ops_send(driver_nic_device_t *ndev, const void *buf, int len);
static int atl1_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen);
static int atl1_ops_link(driver_nic_device_t *ndev);
static int atl1_ops_mac(driver_nic_device_t *ndev, u8 mac[6]);
static int atl1_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]);

static const driver_nic_ops_t atl1_nic_ops = {
    .send        = atl1_ops_send,
    .recv        = atl1_ops_recv,
    .link_status = atl1_ops_link,
    .get_mac     = atl1_ops_mac,
    .set_mac     = atl1_ops_set_mac,
};
static int atl1_get_queue_info(driver_nic_device_t *ndev, nic_queue_info_t *out) {
    (void)ndev;
    if (!out || !g_atl1.up) return -1;
    out->num_tx_queues = 1;
    out->num_rx_queues = 1;
    out->num_msix_vectors = g_atl1.num_msix_vectors;
    out->rss_enabled = 0;                              /* no RSS registers on the L1 */
    out->rss_table_size = 0;
    out->rss_key_len = 0;
    out->rss_type = 0;
    out->queue_rx[0] = g_atl1.rx_packets;
    out->queue_tx[0] = g_atl1.tx_packets;
    for (int q = 1; q < NIC_MAX_QUEUES; q++) { out->queue_rx[q] = 0; out->queue_tx[q] = 0; }
    return 0;
}
static int atl1_get_irq_info(driver_nic_device_t *ndev, nic_irq_info_t *out) {
    (void)ndev;
    if (!out || !g_atl1.up) return -1;
    wp11c_irq_info(g_atl1.irq_mode, g_atl1.irq_vector, out);
    return 0;
}
static const driver_nic_ops_ext_t g_atl1_ext_ops = {
    .get_queue_info = atl1_get_queue_info,
    .get_irq_info   = atl1_get_irq_info,
};

static int atl1_setup(atl1_dev_t *d, u8 bus, u8 dev, u8 func) {
    memset(d, 0, sizeof(*d));
    d->bus = bus; d->dev = dev; d->func = func;
    u32 raw = driver_pci_read_config(bus, dev, func, 0x10);
    if (!raw || (raw & 0x1)) return -1;
    u32 bar0 = driver_pci_read_bar(bus, dev, func, 0);
    if (!bar0) return -1;
    d->mmio = (volatile u8 *)(uintptr_t)(bar0 & 0xFFFFFFF0u);
    d->dev_rev = atl1_r16(d, ATL1_REG_MASTER_CTRL + 2);
    u32 cs = driver_pci_read_config(bus, dev, func, 0x04);
    driver_pci_write_config(bus, dev, func, 0x04, cs | 0x0007u);

    /* Reference order (atl1_probe + atl1_up): PCIe patch, MAC address, MAC
     * reset, PHY setup, ring configuration. */
    atl1_pcie_patch(d);
    if (atl1_read_mac(d) != 0) {
        d->mac[0] = 0x02; d->mac[1] = 0x00; d->mac[2] = 0x5C;
        d->mac[3] = bus; d->mac[4] = dev; d->mac[5] = func;
    }
    if (atl1_reset_hw(d) != 0) return -1;
    atl1_w32(d, ATL1_REG_RX_HASH_TABLE, 0);
    atl1_w32(d, ATL1_REG_RX_HASH_TABLE + 4, 0);
    if (atl1_phy_init(d) != 0) return -1;
    if (atl1_alloc_rings(d) != 0) {
        if (d->dma.over4g)
            screen_console_puts(l0_tr_("net_atl1_dma_memory_above_gib_refused"));
        return -1;
    }
    d->tx_prod = d->tx_cons = 0;
    d->rx_prod = d->rx_cons = d->rrd_clean = 0;
    atl1_configure(d);
    atl1_refill(d);
    atl1_irq_setup(d);
    atl1_setup_mac_ctrl(d);
    atl1_irq_enable(d);
    d->up = 1;
    return 0;
}

int atl1_init(driver_pci_dev_t *pdev) {
    if (g_atl1.up) return 0;
    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
        if ((u16)(ids & 0xFFFF) != ATL1_VENDOR || (u16)(ids >> 16) != ATL1_DEV_L1) return -1;
    } else {
        if (driver_pci_find_device(ATL1_VENDOR, ATL1_DEV_L1, &bus, &dev, &func) != 0) return -1;
    }
    if (atl1_setup(&g_atl1, bus, dev, func) != 0) {
        screen_console_puts(l0_tr_("net_atl1_init_failed"));
        return -1;
    }
    return wp11c_register("atl1", NIC_TYPE_ATL1, g_atl1.mac, bus, dev, func, ATL1_VENDOR, ATL1_DEV_L1, &g_atl1,
                          &atl1_nic_ops, &g_atl1_ext_ops, "net_atl1_l_at", g_atl1.irq_mode) >= 0 ? 0 : -1;
}

static int atl1_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    atl1_dev_t *d = &g_atl1;
    if (!d->up || !buf || len <= 0 || len > ATL1_MAX_FRAME) return -1;
    u16 hw_c = *(volatile u16 *)&d->cmb->tpd_cons_idx;    /* completion through the CMB (atl1_intr_tx) */
    if (hw_c < ATL1_TX_RING_SIZE && hw_c != d->tx_cons) d->tx_cons = hw_c;
    if ((u16)((d->tx_prod - d->tx_cons) % ATL1_TX_RING_SIZE) >= ATL1_TX_RING_SIZE - 1) {
        d->tx_errors++;
        return -1;
    }
    u16 slot = d->tx_prod;
    u8 *dma = d->tx_buf[slot];
    memcpy(dma, buf, (usize)len);
    atl1_tpd_t *t = &d->tpd_ring[slot];
    t->buffer_addr = (u64)(uintptr_t)dma;
    t->word2 = (u32)len & ATL1_TPD_BUFLEN_MASK;
    t->word3 = ATL1_TPD_EOP;                              /* single-TPD frame: EOP on the last TPD (c:2360) */
    __asm__ volatile("sfence" ::: "memory");
    d->tx_prod = (u16)((d->tx_prod + 1) % ATL1_TX_RING_SIZE);
    atl1_update_mailbox(d);                               /* doorbell (atl1_tx_queue + atl1_update_mailbox) */
    for (int spin = 0; spin < 20000; spin++) {
        u16 c = *(volatile u16 *)&d->cmb->tpd_cons_idx;
        if (c == d->tx_prod) {
            d->tx_cons = d->tx_prod;
            d->tx_packets++;
            return len;
        }
        atl1_delay_us(10);
    }
    d->tx_errors++;
    return -1;
}
static int atl1_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    atl1_dev_t *d = &g_atl1;
    if (!d->up || !buf) return -1;
    atl1_rrd_t *rrd = &d->rrd_ring[d->rrd_clean];
    u16 size = rrd->pkt_size;
    if (size == 0) return 0;                              /* not yet written (xsz.valid) */
    int len = 0;
    u16 idx = rrd->buf_indx;
    if (rrd->num_buf == 1 && idx < ATL1_RX_RING_SIZE && d->rx_buf[idx] != NULL &&
        !(rrd->pkt_flg & ATL1_RRD_PKT_FLAG_ERR) &&
        size >= 14 + 4 && size <= ATL1_RX_BUF_LEN) {
        len = size - 4;                                   /* strip FCS */
        if (len > maxlen) len = maxlen;
        memcpy(buf, d->rx_buf[idx], (usize)len);
        d->rx_packets++;
    } else {
        d->rx_dropped++;
    }
    rrd->pkt_size = 0;                                    /* clear xsz.valid */
    d->rrd_clean = (u16)((d->rrd_clean + 1) % ATL1_RX_RING_SIZE);
    /* the buffer(s) named by the RRD return to the free list */
    int nb = (rrd->num_buf > 0) ? rrd->num_buf : 1;
    for (int i = 0; i < nb && idx < ATL1_RX_RING_SIZE; i++) {
        if (d->rx_buf[idx] != NULL && d->rx_free_cnt < ATL1_RX_RING_SIZE)
            d->rx_free[d->rx_free_cnt++] = d->rx_buf[idx];
        d->rx_buf[idx] = NULL;
        idx = (u16)((idx + 1) % ATL1_RX_RING_SIZE);
    }
    d->rx_cons = idx;
    atl1_refill(d);
    atl1_update_mailbox(d);                               /* publish RRD consumer index */
    return len;
}
static int atl1_ops_link(driver_nic_device_t *ndev) {
    (void)ndev;
    atl1_dev_t *d = &g_atl1;
    if (!d->up) return -1;
    u16 bmsr = 0;
    if (atl1_phy_read(d, ATL1_MII_BMSR, &bmsr) != 0) return -1;
    if (atl1_phy_read(d, ATL1_MII_BMSR, &bmsr) != 0) return -1;    /* BMSR is read twice (atl1_check_link) */
    d->link_up = (bmsr & ATL1_BMSR_LSTATUS) ? 1 : 0;
    if (d->link_up) atl1_setup_mac_ctrl(d);
    return d->link_up;
}
static int atl1_ops_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    (void)ndev;
    if (!mac) return -1;
    for (int k = 0; k < 6; k++) mac[k] = g_atl1.mac[k];
    return 0;
}
static int atl1_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]) {
    (void)ndev;
    atl1_dev_t *d = &g_atl1;
    if (!mac || !d->up || !atl1_mac_valid(mac)) return -1;
    atl1_set_mac(d, mac);
    u8 rd[6];
    atl1_mac_from_words((u32[]){ atl1_r32(d, ATL1_REG_MAC_STA_ADDR), atl1_r16(d, ATL1_REG_MAC_STA_ADDR + 4) }, rd);
    for (int k = 0; k < 6; k++) if (rd[k] != mac[k]) return -1;
    for (int k = 0; k < 6; k++) d->mac[k] = mac[k];
    return 0;
}

/* ---- file-local driver identity, collected by the framework ---- */
static int nic_probe_atl1(void) { return atl1_init(NULL); }
static const nic_drv_ops_t g_nic_probe_atl1 = { nic_probe_atl1 };
OC_DRIVER_DECL("nic", "atl1", &g_nic_probe_atl1, "Atheros L1 AR8151 (atl1)");
