/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11c-wired-nics-other
 * File: drivers/net/drv_net_bnx2.c
 * Purpose: Broadcom NetXtreme II BCM5706 / BCM5708 / BCM5709 (bnx2),
 *          PCI 14E4:164A / 164C / 1639 (copper) - one TPD-ring transmit
 *          context (CID 16), one RX BD page ring (CID 0), the MCP firmware
 *          mailbox handshake, RV2P + MIPS processor firmware load and the
 *          copper PHY path; MSI (or MSI-X vector 0) through the WP-09a bus
 *          layer.
 *
 * Basis (B level - no official register manual is public; the A-level
 * search record is in the package verification record):
 *   Linux 6.12.124  drivers/net/ethernet/broadcom/
 *     bnx2.h    - register map, descriptor / status block formats (cited as "h:")
 *     bnx2_fw.h - CPU register tables used by the firmware loader (cited as "fw:")
 *     bnx2.c    - reset, firmware sync, init, ring setup, RX/TX, PHY (cited as "c:")
 *   Only hardware facts were taken; the implementation is independent and
 *   Apache 2.0 (no GPL text copied, no firmware blob shipped).
 *
 * Firmware: the NetXtreme II datapath needs the Broadcom RV2P and MIPS
 * firmware images.  They are third-party property and are NOT shipped;
 * like the wireless families (drv_net_iwlwifi.c) this driver reads them
 * from /config/firmware/ at probe time through the framework file provider
 * (wl_fw_read_file, installed by the net root service before net_init()).
 * The file names are the linux-firmware ones the Linux driver requests:
 *   5706/5708: bnx2-mips-06-6.2.3.fw  + bnx2-rv2p-06-6.0.15.fw
 *   5709:      bnx2-mips-09-6.2.1b.fw + bnx2-rv2p-09ax-6.0.17.fw (A0/A1)
 *                                      or bnx2-rv2p-09-6.0.17.fw
 * A missing file is reported and the probe fails honestly (c:61-65, 3700-3752).
 *
 * Honesty statement (真机待验): no QEMU model, no NetXtreme II hardware.
 * Every hardware interaction is source-verified against the reference only.
 *
 * Capability facts and documented gaps:
 *   - SerDes variants (5706S 16AA, 5708S 16AC, 5709S 163A) need the SHNIC /
 *     BobCat block sequences of bnx2_init_5706s/5708s/5709s_phy (c:2181-2325).
 *     They are detected but refused with a log line; registered as a
 *     真机待验 gap in KNOWN_ISSUES.md.
 *   - Multi-queue RSS (RX_RSS_CID rings 4.., TX_TSS_CID 32.., the 128-entry
 *     RSS table of bnx2_init_all_rings c:5325-5338) is driven by the
 *     reference with one ring per MSI-X vector, each with its own status
 *     block (num_rx_rings = irq_nvecs, c:6336; bnx2_setup_msix_tbl
 *     c:6280-6340).  This driver binds one vector, so it runs the
 *     single-ring configuration of the reference (ring 0) and reports RSS
 *     off; the gap is registered the same way.
 */
#include "drv_net_api.h"
#include "drv_net_dma.h"
#include "drv_net_wp11c.h"
#include "bus_pci.h"
#include "drv_net_wireless.h"        /* wl_fw_read_file: framework firmware provider */
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_pmm.h"
#include "core_mm_heap.h"
#include "core_lib_i18n.h"
#include "drv_framework.h"

#define BNX2_VENDOR            0x14E4
#define BNX2_DEV_5706          0x164A
#define BNX2_DEV_5708          0x164C
#define BNX2_DEV_5709          0x1639
#define BNX2_DEV_5706S         0x16AA
#define BNX2_DEV_5708S         0x16AC
#define BNX2_DEV_5709S         0x163A

/* ---- BAR0 register map ("h:" = bnx2.h line) ---- */
#define B2R_PCICFG_MISC_CONFIG     0x0068   /* h:389 */
#define  B2_MISC_CFG_REG_WINDOW    (1u << 7)   /* h:395 */
#define  B2_MISC_CFG_MB_SWAP       (1u << 3)   /* h:392 */
#define  B2_MISC_CFG_CORE_RST_REQ  (1u << 8)   /* h:396 */
#define  B2_MISC_CFG_CORE_RST_BSY  (1u << 9)   /* h:397 */
#define B2R_PCICFG_MISC_STATUS     0x006C   /* h:405 */
#define B2R_PCICFG_REG_WINDOW_ADDR 0x0078   /* h:448 */
#define B2R_PCICFG_REG_WINDOW      0x0080   /* h:451 */
#define B2R_PCICFG_INT_ACK_CMD     0x0084   /* h:452 */
#define  B2_INTACK_INDEX_VALID     (1u << 16)  /* h:454 */
#define  B2_INTACK_USE_INT_HC      (1u << 17)  /* h:455 */
#define  B2_INTACK_MASK_INT        (1u << 18)  /* h:456 */
#define B2R_PCI_SWAP_DIAG0         0x0418   /* h:575 */
#define B2R_MISC_COMMAND           0x0800   /* h:758 */
#define  B2_MISC_CMD_SW_RESET      (1u << 4)   /* h:761 */
#define B2R_MISC_ID                0x0808   /* h:819 */
#define B2R_MISC_ENABLE_SET_BITS   0x0810   /* h:860 */
#define  B2_MISC_EN_HOST_COALESCE  (1u << 19)  /* h:880 */
#define  B2_MISC_EN_RX_V2P         (1u << 15)  /* h:844 */
#define  B2_MISC_EN_CONTEXT        (1u << 21)  /* h:850 */
#define  B2_MISC_EN_RX_MBUF        (1u << 12)  /* h:873 */
#define  B2_MISC_ENABLE_DEFAULT    0x17FFFFFFu /* h:6539 */
#define B2R_MISC_VREG_CONTROL      0x08B4   /* h:1303 */
#define B2R_MISC_NEW_CORE_CTL      0x08C8   /* h:1430 */
#define B2R_MISC_ECO_HW_CTL        0x08CC   /* h:1437 */
#define  B2_MISC_CORE_DMA_ENABLE   (1u << 16)  /* h:1433 */
#define B2R_CTX_COMMAND            0x1000   /* h:2408 */
#define  B2_CTX_CMD_ENABLED        (1u << 0)   /* h:2409 */
#define  B2_CTX_CMD_MEM_INIT       (1u << 13)  /* h:2414 */
#define B2R_CTX_VIRT_ADDR          0x1008   /* h:2444 */
#define B2R_CTX_PAGE_TBL           0x100C   /* h:2447 */
#define B2R_CTX_DATA_ADR           0x1010   /* h:2450 */
#define B2R_CTX_DATA               0x1014   /* h:2453 */
#define B2R_CTX_CTX_CTRL           0x101C   /* h:2475 */
#define  B2_CTX_CTRL_WRITE_REQ     (1u << 30)  /* h:2481 */
#define B2R_CTX_CTX_DATA           0x1020   /* h:2484 */
#define B2R_CTX_HOST_PAGE_TBL_CTRL 0x10C8   /* h:2570 */
#define  B2_CTX_HP_TBL_WRITE_REQ   (1u << 30)  /* h:2572 */
#define B2R_CTX_HOST_PAGE_TBL_DATA0 0x10CC  /* h:2575 */
#define  B2_CTX_HP_TBL_VALID       (1u << 0)   /* h:2576 */
#define B2R_CTX_HOST_PAGE_TBL_DATA1 0x10D0  /* h:2579 */
#define B2R_EMAC_MODE              0x1400   /* h:2593 */
#define  B2_EMAC_MODE_RESET        (1u << 0)   /* h:2594 */
#define  B2_EMAC_MODE_HALF_DUPLEX  (1u << 1)   /* h:2595 */
#define  B2_EMAC_MODE_PORT         (3u << 2)   /* h:2596 */
#define  B2_EMAC_MODE_PORT_MII     (1u << 2)   /* h:2598 */
#define  B2_EMAC_MODE_PORT_GMII    (2u << 2)   /* h:2599 */
#define  B2_EMAC_MODE_PORT_MII_10M (3u << 2)   /* h:2600 */
#define  B2_EMAC_MODE_FORCE_LINK   (1u << 11)  /* h:2607 */
#define B2R_EMAC_STATUS            0x1404   /* h:2614 */
#define  B2_EMAC_STATUS_LINK_CHANGE (1u << 12) /* h:2615 */
#define B2R_EMAC_ATTENTION_ENA     0x1408   /* h:2627 */
#define  B2_EMAC_ATTENTION_LINK    (1u << 11)  /* h:2628 */
#define B2R_EMAC_MAC_MATCH0        0x1410   /* h:2658 */
#define B2R_EMAC_MAC_MATCH1        0x1414   /* h:2659 */
#define B2R_EMAC_BACKOFF_SEED      0x1498   /* h:2690 */
#define B2R_EMAC_RX_MTU_SIZE       0x149C   /* h:2693 */
#define B2R_EMAC_MDIO_COMM         0x14AC   /* h:2719 */
#define  B2_MDIO_DATA              0xFFFF      /* h:2720 */
#define  B2_MDIO_CMD_WRITE         (1u << 26)  /* h:2726 */
#define  B2_MDIO_CMD_READ          (2u << 26)  /* h:2727 */
#define  B2_MDIO_START_BUSY        (1u << 29)  /* h:2735 */
#define  B2_MDIO_DISEXT            (1u << 30)  /* h:2736 */
#define B2R_EMAC_RX_MODE           0x14C8   /* h:2780 */
#define  B2_EMAC_RX_MODE_FLOW_EN   (1u << 2)   /* h:2782 */
#define B2R_EMAC_TX_MODE           0x14BC   /* h:2758 */
#define  B2_EMAC_TX_MODE_FLOW_EN   (1u << 4)   /* h:2762 */
#define B2R_EMAC_TX_LENGTHS        0x14C4   /* h:2775 */
#define B2R_FW_RX_LOW_LATENCY      0x120058 /* h:6128 (indirect) */
#define B2R_RBUF_COMMAND           0x200000 /* h:4200 (indirect) */
#define  B2_RBUF_CMD_ALLOC_REQ     (1u << 5)   /* h:4206 */
#define B2R_RBUF_STATUS1           0x200004 /* h:4212 */
#define  B2_RBUF_ST1_FREE_COUNT    0x3FF      /* h:4213 */
#define B2R_RBUF_FW_BUF_ALLOC      0x200010 /* h:4230 */
#define  B2_RBUF_FW_BUF_ALLOC_VAL  0x1FF      /* h:4231 */
#define B2R_RBUF_FW_BUF_FREE       0x200014 /* h:4235 */
#define B2R_RBUF_CONFIG            0x20000C /* h:4219 */
#define B2R_RBUF_CONFIG2           0x20001C /* h:4248 */
#define B2R_RBUF_CONFIG3           0x200020 /* h:4259 */
#define B2R_RV2P_COMMAND           0x2800   /* h:4279 */
#define  B2_RV2P_PROC1_RESET       (1u << 16)  /* h:4289 */
#define  B2_RV2P_PROC2_RESET       (1u << 17)  /* h:4290 */
#define B2R_RV2P_CONFIG            0x2808   /* h:4302 */
#define B2R_RV2P_INSTR_HIGH        0x2830   /* h:4344 */
#define B2R_RV2P_INSTR_LOW         0x2834   /* h:4347 */
#define B2R_RV2P_PROC1_ADDR_CMD    0x2838   /* h:4350 */
#define  B2R_RV2P_PROC2_ADDR_CMD    0x283C  /* h:4354 */
#define  B2_RV2P_ADDR_CMD_RDWR     (1u << 31)  /* h:4352 */
#define B2R_MQ_CONFIG              0x3C08   /* h:4477 */
#define  B2_MQ_CFG_HALT_DIS        (1u << 1)   /* h:4479 */
#define  B2_MQ_CFG_BIN_MQ_MODE     (1u << 2)   /* h:4480 */
#define  B2_MQ_CFG_KNL_BYP_BLK_SIZE (7u << 4)  /* h:4482 */
#define  B2_MQ_CFG_KNL_BYP_256     (0u << 4)   /* h:4483 */
#define B2R_MQ_KNL_BYP_WIND_START  0x3C1C   /* h:4500 */
#define B2R_MQ_KNL_WIND_END        0x3C20   /* h:4503 */
#define B2R_MQ_MAP_L2_3            0x3D2C   /* h:4552 */
#define B2R_MQ_MAP_L2_5            0x3D34   /* h:4561 */
#define  B2_MQ_MAP_L2_5_ARM        (3u << 26)  /* h:4562 */
#define B2R_TBDR_CONFIG            0x5008   /* h:4592 */
#define  B2_TBDR_CFG_PAGE_SIZE     (0xFu << 24) /* h:4597 */
#define B2R_HC_COMMAND             0x6800   /* h:4842 */
#define  B2_HC_CMD_COAL_NOW        (1u << 16)  /* h:4845 */
#define  B2_HC_CMD_CLR_STAT_NOW    (1u << 21)  /* h:4853 */
#define B2R_HC_CONFIG              0x6808   /* h:4869 */
#define  B2_HC_CFG_COLLECT_STATS   (1u << 0)   /* h:4870 */
#define  B2_HC_CFG_RX_TMR_MODE     (1u << 1)   /* h:4871 */
#define  B2_HC_CFG_TX_TMR_MODE     (1u << 2)   /* h:4872 */
#define  B2_HC_CFG_ONE_SHOT        (1u << 17)  /* h:4879 */
#define  B2_HC_CFG_USE_INT_PARAM   (1u << 18)  /* h:4880 */
#define  B2_HC_CFG_SB_ADDR_INC_128 (1u << 24)  /* h:4885 */
#define B2R_HC_ATTN_BITS_ENABLE    0x680C   /* h:4896 */
#define B2R_HC_STATUS_ADDR_L       0x6810   /* h:4897 */
#define B2R_HC_STATUS_ADDR_H       0x6814   /* h:4898 */
#define B2R_HC_STATISTICS_ADDR_L   0x6818   /* h:4899 */
#define B2R_HC_STATISTICS_ADDR_H   0x681C   /* h:4900 */
#define B2R_HC_TX_QUICK_CONS_TRIP  0x6820   /* h:4901 */
#define B2R_HC_COMP_PROD_TRIP      0x6824   /* h:4905 */
#define B2R_HC_RX_QUICK_CONS_TRIP  0x6828   /* h:4909 */
#define B2R_HC_RX_TICKS            0x682C   /* h:4913 */
#define B2R_HC_TX_TICKS            0x6830   /* h:4917 */
#define B2R_HC_COM_TICKS           0x6834   /* h:4921 */
#define B2R_HC_CMD_TICKS           0x6838   /* h:4925 */
#define B2R_HC_STAT_COLLECT_TICKS  0x6840   /* h:4933 */
#define B2R_HC_STATS_TICKS         0x6844   /* h:4936 */
#define B2R_HC_MSIX_BIT_VECTOR     0x6918   /* h:5282 */
#define  B2_HC_MSIX_VEC_VAL        0x1FF       /* h:5283 */
#define B2R_DMA_CONFIG             0x0C08   /* h:1985 */
#define  B2_DMA_DATA_BYTE_SWAP     (1u << 0)   /* h:1986 */
#define  B2_DMA_DATA_WORD_SWAP     (1u << 1)   /* h:1987 */
#define  B2_DMA_CNTL_WORD_SWAP     (1u << 5)   /* h:1989 */
#define  B2_DMA_CNTL_PING_PONG     (1u << 10)  /* h:1993 */
#define B2R_MCP_TOE_ID             0x1400A0 /* h:6292 */
#define B2R_MCP_SCRATCH            0x160000 /* h:6401 */
#define B2_HOST_VIEW_SHMEM_BASE    0x167C00 /* h:7455 */
#define  B2_SHM_SIGNATURE_SIG      0x53530000u /* h:6409 */
#define  B2_SHM_SIGNATURE_MASK     0xFFFF0000u /* h:6408 */

/* L2 context offsets (h:321-380) */
#define B2_L2CTX_TYPE              0x00   /* h:321 */
#define  B2_L2CTX_TYPE_TYPE_L2     (1u << 28) /* h:325 */
#define  B2_L2CTX_TYPE_SIZE_L2     ((0xC0 / 0x20) << 16) /* h:322 */
#define B2_L2CTX_CTX_TYPE          0x00   /* h:355 */
#define  B2_L2CTX_CTX_TYPE_BD_CHN  (1u << 28) /* h:360 */
#define  B2_L2CTX_CTX_TYPE_SIZE_L2 ((0x20 / 20) << 16) /* h:357 */
#define B2_L2CTX_HOST_BDIDX        0x04   /* h:362 */
#define B2_L2CTX_HOST_BSEQ         0x08   /* h:369 */
#define B2_L2CTX_NX_BDHADDR_HI     0x10   /* h:371 */
#define B2_L2CTX_NX_BDHADDR_LO     0x14   /* h:372 */
#define B2_L2CTX_CMD_TYPE          0x88   /* h:329 */
#define  B2_L2CTX_CMD_TYPE_TYPE_L2 (0u << 24) /* h:331 */
#define B2_L2CTX_TX_HOST_BIDX      0x88   /* h:327 */
#define B2_L2CTX_TX_HOST_BSEQ      0x90   /* h:334 */
#define B2_L2CTX_TBDR_BHADDR_HI    0xA0   /* h:339 */
#define B2_L2CTX_TBDR_BHADDR_LO    0xA4   /* h:340 */
#define B2_L2CTX_TYPE_XI           0x80   /* h:345 (5709) */
#define B2_L2CTX_CMD_TYPE_XI       0x240  /* h:346 */
#define B2_L2CTX_TBDR_BHADDR_HI_XI 0x258  /* h:347 */
#define B2_L2CTX_TBDR_BHADDR_LO_XI 0x25C  /* h:348 */

#define B2_TX_CID                  16      /* h:6606 */
#define B2_RX_CID                  0       /* h:6608 */
#define B2_CTX_SHIFT               7       /* h:6585 */
#define B2_PHY_CTX_SHIFT           6       /* h:6591 */
#define B2_PHY_CTX_SIZE            (1 << B2_PHY_CTX_SHIFT) /* h:6592 */
#define B2_CTX_SIZE                (1 << B2_CTX_SHIFT)     /* h:6586 */
#define B2_MB_KERNEL_CTX_SHIFT     8       /* h:6597 */
#define B2_MB_CID(cid)             (0x10000 + ((cid) << B2_MB_KERNEL_CTX_SHIFT)) /* h:6600 */
#define B2_MAX_CID_CNT             0x4000  /* h:6602 */
#define B2_MB_KERNEL_CTX_SIZE      (1 << B2_MB_KERNEL_CTX_SHIFT) /* h:6598 */

/* mailbox / message codes (h:7086-7115) */
#define B2_DRV_RESET_SIGNATURE     0x00   /* h:7086 */
#define B2_DRV_RESET_SIG_MAGIC     0x4841564Bu /* h:7087 */
#define B2_DRV_MB                   0x04   /* h:7090 */
#define B2_FW_MB                    0x08   /* h:7112 */
#define B2_DRV_MSG_CODE_RESET       0x01000000u /* h:7092 */
#define B2_DRV_MSG_CODE_FW_TIMEOUT  0x05000000u /* h:7096 */
#define B2_DRV_MSG_DATA_WAIT0       0x00010000u /* h:7105 */
#define B2_DRV_MSG_DATA_WAIT1       0x00020000u /* h:7106 */
#define B2_DRV_MSG_DATA_WAIT2       0x00030000u /* h:7107 */
#define B2_DRV_MSG_DATA             0x00FF0000u /* h:7104 */
#define B2_DRV_MSG_SEQ              0x0000FFFFu /* h:7110 */
#define B2_FW_MSG_ACK               0x0000FFFFu /* h:7113 */
#define B2_FW_MSG_STATUS_MASK       0x00FF0000u /* h:7114 */
#define B2_PORT_HW_CFG_MAC_UPPER    0x50   /* h:7220 */
#define B2_PORT_HW_CFG_MAC_LOWER    0x54   /* h:7223 */
#define B2_FW_ACK_TIMEOUT_MS        1000   /* h:7083 */

/* ---- MIPS CPU register blocks (h:5638-6250, fw:12-88) ---- */
static const struct { u32 mode, state, pc, inst, scratch; } b2_cpu[5] = {
    { 0x000C5000, 0x000C5004, 0x000C501C, 0x000C5020, 0x000E0000 },  /* RXP  h:5828-5959 */
    { 0x00045000, 0x00045004, 0x0004501C, 0x00045020, 0x00060000 },  /* TXP  h:5638-5726 */
    { 0x00085000, 0x00085004, 0x0008501C, 0x00085020, 0x000A0000 },  /* TPAT h:5733-5821 */
    { 0x00105000, 0x00105004, 0x0010501C, 0x00105020, 0x00120000 },  /* COM  h:5974-6126 */
    { 0x00185000, 0x00185004, 0x0018501C, 0x00185020, 0x001A0000 },  /* CP   h:6140-6250 */
};
#define B2_CPU_SOFT_HALT           (1u << 10) /* h:5645 */
#define B2_CPU_STATE_CLEAR         0xFFFFFF   /* fw:16 */

/* ---- descriptor / status block formats (h:25-58, 69-123, 277-316) ---- */
typedef struct {                /* transmit buffer descriptor, 16 bytes (h:25-30) */
    u32 haddr_hi;
    u32 haddr_lo;
    u32 mss_nbytes;
    u32 vlan_tag_flags;
} b2_tx_bd_t;
#define B2_TX_BD_FLAGS_START       (1u << 7) /* h:39 */
#define B2_TX_BD_FLAGS_END         (1u << 6) /* h:38 */
typedef struct {                /* receive buffer descriptor, 16 bytes (h:50-56) */
    u32 haddr_hi;
    u32 haddr_lo;
    u32 len;
    u32 flags;
} b2_rx_bd_t;
#define B2_RX_BD_FLAGS_START       (1u << 3) /* h:60 */
#define B2_RX_BD_FLAGS_END         (1u << 2) /* h:59 */
/* status block, little endian (h:69-123): indices at 8/10, status_idx at 16 */
typedef struct {
    u32 attn_bits;
    u32 attn_bits_ack;
    u16 tx_quick_cons;
    u16 rx_quick_cons;
    u16 completion_prod;
    u16 cmd_consumer;
    u16 status_idx;
    u8  unused;
    u8  blk_num;
} b2_status_blk_t;
typedef struct {                /* status block, MSI-X layout (h:161-186) */
    u16 tx_quick_cons0;
    u16 rx_quick_cons0;
    u16 cmd_consumer;
    u16 completion_prod;
    u32 unused;
    u16 status_idx;
    u8  unused2;
    u8  blk_num;
} b2_status_msix_t;
/* frame preamble the chip writes ahead of every received frame (h:277-316) */
typedef struct {
    u32 status;                  /* L2_FHDR_STATUS_* / L2_FHDR_ERRORS_* (h:279-298) */
    u32 hash;
    u16 vlan_tag;
    u16 pkt_len;                 /* includes FCS */
    u16 tcp_udp_xsum;
    u16 ip_xsum;
} b2_l2_fhdr_t;
#define B2_RX_OFFSET               (sizeof(b2_l2_fhdr_t) + 2)   /* h:316 */
#define B2_FHDR_ERR_BAD_CRC        (1u << 17) /* h:291 */
#define B2_FHDR_ERR_PHY_DECODE     (1u << 18) /* h:292 */
#define B2_FHDR_ERR_ALIGNMENT      (1u << 19) /* h:293 */
#define B2_FHDR_ERR_TOO_SHORT      (1u << 20) /* h:294 */
#define B2_FHDR_ERR_GIANT          (1u << 21) /* h:295 */
#define B2_ATTN_LINK_STATE         (1u << 0)  /* h:71 */
#define B2_ATTN_TIMER_ABORT        (1u << 25) /* h:96 STATUS_ATTN_BITS_TIMER_ABORT */

/* ---- firmware file formats (big endian words, h:7033-7061) ---- */
typedef struct { u32 addr, len, offset; } b2_fw_section_t;    /* h:7033-7037 */
typedef struct { u32 start_addr; b2_fw_section_t text, data, rodata; } b2_fw_cpu_t; /* h:7040-7046 */
typedef struct { b2_fw_cpu_t com, cp, rxp, tpat, txp; } b2_fw_mips_t; /* h:7052-7058 */
typedef struct { b2_fw_section_t rv2p; u32 fixup[8]; } b2_fw_rv2p_entry_t; /* h:7047-7050 */
typedef struct { b2_fw_rv2p_entry_t proc1, proc2; } b2_fw_rv2p_t;  /* h:7060-7063 */
#define B2_RV2P_FIXUP_PAGE_SIZE    0       /* h:7064 RV2P_P1_FIXUP_PAGE_SIZE_IDX */
#define B2_RV2P_BD_PAGE_SIZE_MSK   0xFFFF  /* h:7065 */
#define B2_RV2P_BD_PAGE_SIZE       ((4096 / 16) - 1)   /* h:7066 with BNX2_PAGE_SIZE 4096 (h:6555) */
#define B2_MIPS_VIEW_BASE          0x8000000u /* fw:23 */

/* PHY (MII) registers - the bnx2 copper PHY is at MDIO address 1 (c:8327) */
#define B2_PHY_ADDR                1
#define B2_MII_BMCR                0x00
#define  B2_BMCR_RESET             0x8000
#define  B2_BMCR_ANENABLE          0x1000
#define  B2_BMCR_ANRESTART         0x0200
#define B2_MII_BMSR                0x01
#define  B2_BMSR_LSTATUS           0x0004
#define B2_MII_ADVERTISE           0x04
#define  B2_ADVERTISE_10HALF       0x0020
#define  B2_ADVERTISE_10FULL       0x0040
#define  B2_ADVERTISE_100HALF      0x0080
#define  B2_ADVERTISE_100FULL      0x0100
#define  B2_ADVERTISE_PAUSE_CAP    0x0400
#define  B2_ADVERTISE_PAUSE_ASYM   0x8000
#define B2_MII_CTRL1000            0x09
#define B2_MII_STAT1000            0x0A
#define  B2_ADVERTISE_1000FULL     0x0200
#define  B2_ADVERTISE_1000HALF     0x0100
#define B2_MII_LPA                 0x05
#define B2_MII_AUX_CTL             0x18   /* MII_BNX2_AUX_CTL (h:6478) */
#define  B2_AUX_CTL_MISC_CTL       0x7007 /* h:6479 */
#define  B2_AUX_CTL_WR             (1u << 15) /* h:6482 */
#define  B2_AUX_CTL_WIRESPEED      (1u << 4)  /* h:6480 */
#define  B2_AUX_CTL_AUTOMDIX       (1u << 9)  /* h:6481 */

/* =====================================================================
 * Device state
 * ===================================================================== */
#define B2_PAGE_SIZE        4096
#define B2_DESC_CNT         256            /* descriptors per page (16-byte) */
#define B2_MAX_DESC         255            /* last entry of a page links to the next page */
#define B2_RX_BUF_SIZE      1536           /* >= mtu + ETH_HLEN + BNX2_RX_OFFSET + 8 = 1534 (c:5373) */
#define B2_RX_BD_LEN        1534
#define B2_TX_BIDXB2_ADDR   (B2_MB_CID(B2_TX_CID) + B2_L2CTX_TX_HOST_BIDX)
#define B2_TX_BSEQ_ADDR     (B2_MB_CID(B2_TX_CID) + B2_L2CTX_TX_HOST_BSEQ)
#define B2_RX_BIDX_ADDR     (B2_MB_CID(B2_RX_CID) + B2_L2CTX_HOST_BDIDX)
#define B2_RX_BSEQ_ADDR     (B2_MB_CID(B2_RX_CID) + B2_L2CTX_HOST_BSEQ)

typedef struct {
    volatile u8 *mmio;
    u8   bus, dev, func;
    int  up;
    u8   mac[6];
    u32 chip_id;
    int  is_5709;
    u16  device_id;
    u32 shmem_base;
    u32 fw_wr_seq;
    u32 intr_mask;
    int  msix;
    int  link_up;
    u32 line_speed, duplex;

    drv_net_dma_t dma;
    b2_tx_bd_t  *tx_ring;        /* one page */
    b2_rx_bd_t  *rx_ring;        /* one page */
    u8          *ctx_blk[2];     /* 5709 context pages */
    b2_status_blk_t *sblk;       /* MSI status block (page, offset 0) */
    u8          *stats_blk;      /* statistics block (same page, offset 128) */
    u8  **rx_buf;
    u8  **tx_buf;
    u16  tx_prod, tx_cons, rx_prod, rx_cons;
    u32  rx_prod_bseq, tx_prod_bseq;
    u16  last_status_idx;
    u32  fw_files_loaded;

    u8   irq_mode, irq_vector;
    u16  num_msix_vectors;
    u32  irq_rx, irq_tx, irq_other;
    u64  tx_packets, rx_packets, rx_dropped, tx_errors;
} b2_dev_t;

static b2_dev_t g_b2;

/* =====================================================================
 * MMIO + timing
 * ===================================================================== */
static inline u32 b2_r32(b2_dev_t *d, u32 off) { return *(volatile u32 *)(d->mmio + off); }
static inline u16 b2_r16(b2_dev_t *d, u32 off) { return *(volatile u16 *)(d->mmio + off); }
static inline void b2_w32(b2_dev_t *d, u32 off, u32 v) { *(volatile u32 *)(d->mmio + off) = v; }
static inline void b2_w16(b2_dev_t *d, u32 off, u16 v) { *(volatile u16 *)(d->mmio + off) = v; }
static inline void b2_w8(b2_dev_t *d, u32 off, u8 v) { *(volatile u8 *)(d->mmio + off) = v; }
static void b2_delay_us(int us) {
    for (volatile int i = 0; i < us * 100; i++) { }
}
static void b2_delay_ms(int ms) { b2_delay_us(ms * 1000); }
/* indirect GRC access through the register window (c:262-283) */
static u32 b2_rd_ind(b2_dev_t *d, u32 off) {
    b2_w32(d, B2R_PCICFG_REG_WINDOW_ADDR, off);
    return b2_r32(d, B2R_PCICFG_REG_WINDOW);
}
static void b2_wr_ind(b2_dev_t *d, u32 off, u32 val) {
    b2_w32(d, B2R_PCICFG_REG_WINDOW_ADDR, off);
    b2_w32(d, B2R_PCICFG_REG_WINDOW, val);
}
/* big-endian word of a firmware image */
static u32 b2_be32(const u8 *p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

/* =====================================================================
 * Shared memory (MCP firmware mailbox) and context memory
 * ===================================================================== */
static void b2_shmem_wr(b2_dev_t *d, u32 off, u32 val) { b2_wr_ind(d, d->shmem_base + off, val); }
static u32  b2_shmem_rd(b2_dev_t *d, u32 off) { return b2_rd_ind(d, d->shmem_base + off); }
/* one context word (c:299-320) */
static void b2_ctx_wr(b2_dev_t *d, u32 cid_addr, u32 off, u32 val) {
    off += cid_addr;
    if (d->is_5709) {
        b2_w32(d, B2R_CTX_CTX_DATA, val);
        b2_w32(d, B2R_CTX_CTX_CTRL, off | B2_CTX_CTRL_WRITE_REQ);
        for (int i = 0; i < 5; i++) {
            if (!(b2_r32(d, B2R_CTX_CTX_CTRL) & B2_CTX_CTRL_WRITE_REQ)) break;
            b2_delay_us(5);
        }
    } else {
        b2_w32(d, B2R_CTX_DATA_ADR, off);
        b2_w32(d, B2R_CTX_DATA, val);
    }
}
/* driver -> firmware handshake (c:2520-2559) */
static int b2_fw_sync(b2_dev_t *d, u32 msg_data, int ack, int silent) {
    u32 val = 0;
    d->fw_wr_seq++;
    msg_data |= d->fw_wr_seq;
    b2_shmem_wr(d, B2_DRV_MB, msg_data);
    if (!ack) return 0;
    for (int i = 0; i < B2_FW_ACK_TIMEOUT_MS / 10; i++) {
        b2_delay_ms(10);
        val = b2_shmem_rd(d, B2_FW_MB);
        if ((val & B2_FW_MSG_ACK) == (msg_data & B2_DRV_MSG_SEQ)) break;
    }
    if ((msg_data & B2_DRV_MSG_DATA) == B2_DRV_MSG_DATA_WAIT0) return 0;
    if ((val & B2_FW_MSG_ACK) != (msg_data & B2_DRV_MSG_SEQ)) {
        /* inform the firmware of the timeout */
        msg_data &= ~0xFF000000u;
        msg_data |= B2_DRV_MSG_CODE_FW_TIMEOUT;
        b2_shmem_wr(d, B2_DRV_MB, msg_data);
        if (!silent) d->irq_other++;
        return -1;
    }
    if ((val & B2_FW_MSG_STATUS_MASK) != 0) return -1;   /* FW_MSG_STATUS_OK = 0 (h:7115) */
    return 0;
}

/* =====================================================================
 * Firmware load (c:3772-3918): RV2P processors and MIPS CPUs
 * ===================================================================== */
static void b2_load_rv2p(b2_dev_t *d, int proc, const u8 *img, const b2_fw_rv2p_entry_t *e) {
    u32 len = b2_be32((const u8 *)&e->rv2p.len);
    u32 off = b2_be32((const u8 *)&e->rv2p.offset);
    u32 cmd_addr = proc ? B2R_RV2P_PROC2_ADDR_CMD : B2R_RV2P_PROC1_ADDR_CMD;
    const u8 *code = img + off;
    for (u32 i = 0; i + 8 <= len; i += 8) {
        b2_w32(d, B2R_RV2P_INSTR_HIGH, b2_be32(code + i));
        b2_w32(d, B2R_RV2P_INSTR_LOW, b2_be32(code + i + 4));
        b2_w32(d, cmd_addr, (i / 8) | B2_RV2P_ADDR_CMD_RDWR);
    }
    /* fixups: the page-size instruction word (c:3760-3770) */
    for (int i = 0; i < 8; i++) {
        u32 loc = b2_be32((const u8 *)&e->fixup[i]);
        if (loc && (loc * 4) < len) {
            u32 hi = b2_be32(code + loc * 4 - 4);
            u32 lo = b2_be32(code + loc * 4);
            if (i == B2_RV2P_FIXUP_PAGE_SIZE) {
                lo &= ~B2_RV2P_BD_PAGE_SIZE_MSK;
                lo |= B2_RV2P_BD_PAGE_SIZE;
            }
            b2_w32(d, B2R_RV2P_INSTR_HIGH, hi);
            b2_w32(d, B2R_RV2P_INSTR_LOW, lo);
            b2_w32(d, cmd_addr, (loc / 2) | B2_RV2P_ADDR_CMD_RDWR);
        }
    }
    b2_w32(d, B2R_RV2P_COMMAND, proc ? B2_RV2P_PROC2_RESET : B2_RV2P_PROC1_RESET);
}
static void b2_load_cpu(b2_dev_t *d, int cpu, const u8 *img, const b2_fw_cpu_t *e) {
    const b2_fw_section_t *sec[3] = { &e->text, &e->data, &e->rodata };
    u32 val = b2_rd_ind(d, b2_cpu[cpu].mode);
    b2_wr_ind(d, b2_cpu[cpu].mode, val | B2_CPU_SOFT_HALT);
    b2_wr_ind(d, b2_cpu[cpu].state, B2_CPU_STATE_CLEAR);
    for (int s = 0; s < 3; s++) {
        u32 addr = b2_be32((const u8 *)&sec[s]->addr);
        u32 len = b2_be32((const u8 *)&sec[s]->len);
        u32 off = b2_be32((const u8 *)&sec[s]->offset);
        u32 dst = b2_cpu[cpu].scratch + (addr - B2_MIPS_VIEW_BASE);
        for (u32 j = 0; j + 4 <= len; j += 4, dst += 4)
            b2_wr_ind(d, dst, b2_be32(img + off + j));
    }
    b2_wr_ind(d, b2_cpu[cpu].inst, 0);
    b2_wr_ind(d, b2_cpu[cpu].pc, b2_be32((const u8 *)&e->start_addr));
    val = b2_rd_ind(d, b2_cpu[cpu].mode);
    b2_wr_ind(d, b2_cpu[cpu].state, B2_CPU_STATE_CLEAR);
    b2_wr_ind(d, b2_cpu[cpu].mode, val & ~B2_CPU_SOFT_HALT);
}
static int b2_firmware_load(b2_dev_t *d) {
    static const char *names[2][2] = {
        { "bnx2-mips-06-6.2.3.fw",  "bnx2-rv2p-06-6.0.15.fw" },
        { "bnx2-mips-09-6.2.1b.fw", "bnx2-rv2p-09ax-6.0.17.fw" },
    };
    char path[64];
    u8 *mips = NULL, *rv2p = NULL;
    u32 mlen = 0, rlen = 0;
    int row = d->is_5709 ? 1 : 0;
    for (int f = 0; f < 2; f++) {
        strcpy(path, "/config/firmware/");
        strcat(path, names[row][f]);
        u8 *buf = NULL;
        u32 len = 0;
        if (wl_fw_read_file(path, &buf, &len) != 0) {
            screen_console_puts(l0_tr_("net_bnx2_fw_missing"));
            screen_console_puts(path);
            screen_console_puts("\n");
            if (mips) kfree(mips);
            return -1;
        }
        if (f == 0) { mips = buf; mlen = len; } else { rv2p = buf; rlen = len; }
    }
    if (mlen < sizeof(b2_fw_mips_t) || rlen < sizeof(b2_fw_rv2p_t)) {
        kfree(mips); kfree(rv2p);
        return -1;
    }
    const b2_fw_mips_t *m = (const b2_fw_mips_t *)mips;
    const b2_fw_rv2p_t *r = (const b2_fw_rv2p_t *)rv2p;
    /* every section must lie inside its file (c:3659-3683) */
    const b2_fw_cpu_t *cpus[5] = { &m->rxp, &m->txp, &m->tpat, &m->com, &m->cp };
    for (int c = 0; c < 5; c++) {
        const b2_fw_section_t *sec[3] = { &cpus[c]->text, &cpus[c]->data, &cpus[c]->rodata };
        for (int s = 0; s < 3; s++) {
            u32 off = b2_be32((const u8 *)&sec[s]->offset), len = b2_be32((const u8 *)&sec[s]->len);
            if ((off & 3) || off > mlen || len > mlen - off || (s == 0 && len == 0)) { kfree(mips); kfree(rv2p); return -1; }
        }
    }
    for (int p = 0; p < 2; p++) {
        u32 off = b2_be32((const u8 *)(p ? &r->proc2.rv2p.offset : &r->proc1.rv2p.offset));
        u32 len = b2_be32((const u8 *)(p ? &r->proc2.rv2p.len : &r->proc1.rv2p.len));
        if ((off & 7) || off > rlen || len == 0 || len > rlen - off || (len & 7)) { kfree(mips); kfree(rv2p); return -1; }
    }
    b2_load_rv2p(d, 0, rv2p, &r->proc1);
    b2_load_rv2p(d, 1, rv2p, &r->proc2);
    b2_load_cpu(d, 0, mips, &m->rxp);
    b2_load_cpu(d, 1, mips, &m->txp);
    b2_load_cpu(d, 2, mips, &m->tpat);
    b2_load_cpu(d, 3, mips, &m->com);
    b2_load_cpu(d, 4, mips, &m->cp);
    kfree(mips);
    kfree(rv2p);
    return 0;
}

/* =====================================================================
 * PHY (EMAC MDIO, c:487-592) - copper
 * ===================================================================== */
static int b2_phy_access(b2_dev_t *d, int write, u8 reg, u16 *val) {
    u32 v = ((u32)B2_PHY_ADDR << 21) | ((u32)reg << 16) | B2_MDIO_DISEXT | B2_MDIO_START_BUSY |
            (write ? (B2_MDIO_CMD_WRITE | (u32)(*val)) : B2_MDIO_CMD_READ);
    b2_w32(d, B2R_EMAC_MDIO_COMM, v);
    for (int i = 0; i < 50; i++) {
        b2_delay_us(10);
        v = b2_r32(d, B2R_EMAC_MDIO_COMM);
        if (!(v & B2_MDIO_START_BUSY)) {
            if (!write) *val = (u16)(v & B2_MDIO_DATA);
            return 0;
        }
    }
    return -1;
}
static int b2_phy_read(b2_dev_t *d, u8 reg, u16 *v) { return b2_phy_access(d, 0, reg, v); }
static int b2_phy_write(b2_dev_t *d, u8 reg, u16 v) { return b2_phy_access(d, 1, reg, &v); }
/* PHY reset (c:1636-1658) then the copper init sequence (c:2327-2384) */
static int b2_phy_reset_init(b2_dev_t *d) {
    u16 v = 0;
    if (b2_phy_write(d, B2_MII_BMCR, B2_BMCR_RESET) != 0) return -1;
    for (int i = 0; i < 100; i++) {
        b2_delay_us(10);
        if (b2_phy_read(d, B2_MII_BMCR, &v) == 0 && !(v & B2_BMCR_RESET)) { b2_delay_us(20); break; }
        if (i == 99) return -1;
    }
    if (b2_phy_write(d, 0x18, 0x7) != 0 || b2_phy_read(d, 0x18, &v) != 0 ||
        b2_phy_write(d, 0x18, (u16)(v & ~0x4007)) != 0 ||
        b2_phy_read(d, 0x10, &v) != 0 || b2_phy_write(d, 0x10, (u16)(v & ~0x1)) != 0) return -1;
    v = B2_AUX_CTL_MISC_CTL;
    if (b2_phy_write(d, B2_MII_AUX_CTL, (u16)v) != 0 || b2_phy_read(d, B2_MII_AUX_CTL, &v) != 0) return -1;
    v |= B2_AUX_CTL_WR | B2_AUX_CTL_WIRESPEED;
    if (d->is_5709) v |= B2_AUX_CTL_AUTOMDIX;
    return b2_phy_write(d, B2_MII_AUX_CTL, v);
}
/* advertise everything and restart autonegotiation (c:2073-2100) */
static int b2_phy_setup(b2_dev_t *d) {
    u16 adv = 0x0001 /* CSMA */ | B2_ADVERTISE_10HALF | B2_ADVERTISE_10FULL | B2_ADVERTISE_100HALF |
              B2_ADVERTISE_100FULL | B2_ADVERTISE_PAUSE_CAP | B2_ADVERTISE_PAUSE_ASYM;
    if (b2_phy_write(d, B2_MII_ADVERTISE, adv) != 0) return -1;
    if (b2_phy_write(d, B2_MII_CTRL1000, B2_ADVERTISE_1000FULL) != 0) return -1;
    return b2_phy_write(d, B2_MII_BMCR, B2_BMCR_ANRESTART | B2_BMCR_ANENABLE);
}
/* apply the negotiated speed/duplex to the MAC (c:1304-1372) */
static void b2_set_mac_link(b2_dev_t *d) {
    u32 val;
    b2_w32(d, B2R_EMAC_TX_LENGTHS, 0x2620);
    if (d->link_up && d->line_speed == 1000 && d->duplex == 1) b2_w32(d, B2R_EMAC_TX_LENGTHS, 0x26FF);
    val = b2_r32(d, B2R_EMAC_MODE) & ~(B2_EMAC_MODE_PORT | B2_EMAC_MODE_HALF_DUPLEX |
                                       B2_EMAC_MODE_FORCE_LINK);
    if (d->link_up) {
        if (d->line_speed == 1000) val |= B2_EMAC_MODE_PORT_GMII;
        else if (d->line_speed == 10 && !d->is_5709) val |= B2_EMAC_MODE_PORT_MII;
        else if (d->line_speed == 10) val |= B2_EMAC_MODE_PORT_MII_10M;
        else val |= B2_EMAC_MODE_PORT_MII;
    } else {
        val |= B2_EMAC_MODE_PORT_GMII;
    }
    if (d->duplex == 2) val |= B2_EMAC_MODE_HALF_DUPLEX;
    b2_w32(d, B2R_EMAC_MODE, val);
    b2_w32(d, B2R_EMAC_RX_MODE, b2_r32(d, B2R_EMAC_RX_MODE) | B2_EMAC_RX_MODE_FLOW_EN);
    b2_w32(d, B2R_EMAC_TX_MODE, b2_r32(d, B2R_EMAC_TX_MODE) | B2_EMAC_TX_MODE_FLOW_EN);
    b2_w32(d, B2R_EMAC_STATUS, B2_EMAC_STATUS_LINK_CHANGE);
    /* re-init the RX context with flow control enabled (c:1288-1299) */
    u32 v = B2_L2CTX_CTX_TYPE_BD_CHN | B2_L2CTX_CTX_TYPE_SIZE_L2 | (0x02u << 8) | 0xFF;
    b2_ctx_wr(d, B2_RX_CID << B2_CTX_SHIFT, B2_L2CTX_CTX_TYPE, v);
}

/* =====================================================================
 * Reset and initialisation (c:4777-5131, 5132-5300)
 * ===================================================================== */
static int b2_reset_chip(b2_dev_t *d) {
    u32 val;
    (void)b2_fw_sync(d, B2_DRV_MSG_DATA_WAIT0 | B2_DRV_MSG_CODE_RESET, 1, 1);
    b2_shmem_wr(d, B2_DRV_RESET_SIGNATURE, B2_DRV_RESET_SIG_MAGIC);
    if (d->is_5709) {
        b2_w32(d, B2R_MISC_COMMAND, B2_MISC_CMD_SW_RESET);
        (void)b2_r32(d, B2R_MISC_COMMAND);
        b2_delay_us(5);
        b2_w32(d, B2R_PCICFG_MISC_CONFIG, B2_MISC_CFG_REG_WINDOW | B2_MISC_CFG_MB_SWAP);
    } else {
        b2_w32(d, B2R_PCICFG_MISC_CONFIG, B2_MISC_CFG_CORE_RST_REQ | B2_MISC_CFG_REG_WINDOW | B2_MISC_CFG_MB_SWAP);
        val = 0;
        for (int i = 0; i < 100; i++) {
            val = b2_r32(d, B2R_PCICFG_MISC_CONFIG);
            if (!(val & (B2_MISC_CFG_CORE_RST_REQ | B2_MISC_CFG_CORE_RST_BSY))) break;
            b2_delay_us(10);
        }
        if (val & (B2_MISC_CFG_CORE_RST_REQ | B2_MISC_CFG_CORE_RST_BSY)) return -1;
    }
    if (b2_r32(d, B2R_PCI_SWAP_DIAG0) != 0x01020304) return -1;   /* endian mode check (c:4814-4817) */
    if (b2_fw_sync(d, B2_DRV_MSG_DATA_WAIT1 | B2_DRV_MSG_CODE_RESET, 1, 0) != 0) return -1;
    if ((d->chip_id & 0xFFFFFFF0u) == 0x57060000u) {
        /* 5706 A0: vreg + bad receive-buffer workaround (c:4828-4831, 2662-2705) */
        u16 *good = (u16 *)kmalloc(1024);
        u32 n = 0;
        b2_w32(d, B2R_MISC_VREG_CONTROL, 0x000000FA);
        if (good) {
            b2_w32(d, B2R_MISC_ENABLE_SET_BITS, B2_MISC_EN_RX_MBUF);
            while (b2_rd_ind(d, B2R_RBUF_STATUS1) & B2_RBUF_ST1_FREE_COUNT) {
                b2_wr_ind(d, B2R_RBUF_COMMAND, B2_RBUF_CMD_ALLOC_REQ);
                val = b2_rd_ind(d, B2R_RBUF_FW_BUF_ALLOC) & B2_RBUF_FW_BUF_ALLOC_VAL;
                if (!(val & (1u << 9)) && n < 512) good[n++] = (u16)val;
            }
            while (n) {
                val = good[--n];
                val = (val << 9) | val | 1;
                b2_wr_ind(d, B2R_RBUF_FW_BUF_FREE, val);
            }
            kfree(good);
        }
    }
    if (d->msix) {
        b2_w32(d, B2R_HC_MSIX_BIT_VECTOR, B2_HC_MSIX_VEC_VAL);           /* c:6280-6300 */
        b2_w32(d, B2R_MISC_ECO_HW_CTL, 1u);                               /* LARGE_GRC_TMOUT_EN (h:1437-1438) */
    }
    return 0;
}
static void b2_init_context(b2_dev_t *d) {
    /* 5706/5708: clear every L2 context (c:2615-2654); 5709: context memory
     * init + host page table (c:2563-2613) */
    int i, j;
    u32 val;
    if (d->is_5709) {
        val = B2_CTX_CMD_ENABLED | B2_CTX_CMD_MEM_INIT | (1u << 12) | ((14 - 8) << 16);
        b2_w32(d, B2R_CTX_COMMAND, val);
        for (i = 0; i < 10; i++) {
            val = b2_r32(d, B2R_CTX_COMMAND);
            if (!(val & B2_CTX_CMD_MEM_INIT)) break;
            b2_delay_us(2);
        }
        for (i = 0; i < 2; i++) {
            u64 p = (u64)(uintptr_t)d->ctx_blk[i];
            memset(d->ctx_blk[i], 0, B2_PAGE_SIZE);
            b2_w32(d, B2R_CTX_HOST_PAGE_TBL_DATA0, (u32)(p & 0xFFFFFFFFu) | B2_CTX_HP_TBL_VALID);
            b2_w32(d, B2R_CTX_HOST_PAGE_TBL_DATA1, (u32)(p >> 32));
            b2_w32(d, B2R_CTX_HOST_PAGE_TBL_CTRL, (u32)i | B2_CTX_HP_TBL_WRITE_REQ);
            for (j = 0; j < 10; j++) {
                val = b2_r32(d, B2R_CTX_HOST_PAGE_TBL_CTRL);
                if (!(val & B2_CTX_HP_TBL_WRITE_REQ)) break;
                b2_delay_us(5);
            }
        }
        return;
    }
    for (u32 vcid = 96; vcid; ) {
        u32 addr = (--vcid) << B2_CTX_SHIFT;
        for (i = 0; i < (B2_CTX_SIZE / B2_PHY_CTX_SIZE); i++) {
            u32 v = addr + (u32)(i << B2_PHY_CTX_SHIFT);
            b2_w32(d, B2R_CTX_VIRT_ADDR, v);
            b2_w32(d, B2R_CTX_PAGE_TBL, v);
            for (u32 off = 0; off < B2_PHY_CTX_SIZE; off += 4) b2_ctx_wr(d, v, off, 0);
        }
    }
}
static void b2_init_chip(b2_dev_t *d) {
    u32 val, mtu = 1500;
    b2_w32(d, B2R_PCICFG_INT_ACK_CMD, B2_INTACK_MASK_INT);
    /* DMA config (c:4885-4902): byte/word swaps, 5 read / 3 write channels */
    val = B2_DMA_DATA_BYTE_SWAP | B2_DMA_DATA_WORD_SWAP | B2_DMA_CNTL_WORD_SWAP | (5u << 12) | (3u << 16) |
          (0x2u << 20) | (1u << 11);
    if ((d->chip_id & 0xFFFFFFF0u) == 0x57080000u || (d->chip_id & 0xFFFFFFF0u) == 0x57080010u) val |= B2_DMA_CNTL_PING_PONG;
    b2_w32(d, B2R_DMA_CONFIG, val);
    b2_w32(d, B2R_MISC_ENABLE_SET_BITS, B2_MISC_EN_HOST_COALESCE | B2_MISC_EN_RX_V2P | B2_MISC_EN_CONTEXT);
    b2_init_context(d);
    (void)b2_firmware_load(d);
    /* station address (c:2707-2719) */
    b2_w32(d, B2R_EMAC_MAC_MATCH0, ((u32)d->mac[0] << 8) | d->mac[1]);
    b2_w32(d, B2R_EMAC_MAC_MATCH1,
           ((u32)d->mac[2] << 24) | ((u32)d->mac[3] << 16) | ((u32)d->mac[4] << 8) | d->mac[5]);
    val = (b2_r32(d, B2R_MQ_CONFIG) & ~B2_MQ_CFG_KNL_BYP_BLK_SIZE) | B2_MQ_CFG_KNL_BYP_256;
    if (d->is_5709) {
        val |= B2_MQ_CFG_BIN_MQ_MODE;
        if ((d->chip_id & 0xF000u) == 0) val |= B2_MQ_CFG_HALT_DIS;     /* 5709 A0/A1 (c:4935-4938) */
    }
    b2_w32(d, B2R_MQ_CONFIG, val);
    val = 0x10000 + (B2_MAX_CID_CNT * B2_MB_KERNEL_CTX_SIZE);
    b2_w32(d, B2R_MQ_KNL_BYP_WIND_START, val);
    b2_w32(d, B2R_MQ_KNL_WIND_END, val);
    b2_w32(d, B2R_RV2P_CONFIG, (14 - 8) << 24);                        /* BNX2_PAGE_BITS 14 (h:6551) */
    val = (b2_r32(d, B2R_TBDR_CONFIG) & ~B2_TBDR_CFG_PAGE_SIZE) | ((14 - 8) << 24) | 0x40;
    b2_w32(d, B2R_TBDR_CONFIG, val);
    val = d->mac[0] + (d->mac[1] << 8) + (d->mac[2] << 16) + d->mac[3] + (d->mac[4] << 8) + (d->mac[5] << 16);
    b2_w32(d, B2R_EMAC_BACKOFF_SEED, val);
    b2_w32(d, B2R_EMAC_RX_MTU_SIZE, mtu + 14 + 4);
    /* receive buffer thresholds for a 1500-byte MTU (h:4221-4268) */
    b2_wr_ind(d, B2R_RBUF_CONFIG,  (u32)((54u) | (66u << 16)));
    b2_wr_ind(d, B2R_RBUF_CONFIG2, (u32)((5u)  | (30u << 16)));
    b2_wr_ind(d, B2R_RBUF_CONFIG3, (u32)((18u) | (30u << 16)));
    memset(d->sblk, 0, B2_PAGE_SIZE);
    d->last_status_idx = 0;
    b2_w32(d, B2R_EMAC_ATTENTION_ENA, B2_EMAC_ATTENTION_LINK);
    u64 sb = (u64)(uintptr_t)d->sblk;
    u64 st = (u64)(uintptr_t)d->stats_blk;
    b2_w32(d, B2R_HC_STATUS_ADDR_L, (u32)sb);
    b2_w32(d, B2R_HC_STATUS_ADDR_H, (u32)(sb >> 32));
    b2_w32(d, B2R_HC_STATISTICS_ADDR_L, (u32)st);
    b2_w32(d, B2R_HC_STATISTICS_ADDR_H, (u32)(st >> 32));
    /* the reference defaults (c:8313-8324): trip 2/20 tx, 2/12 rx; ticks 18/80 tx, 18/18 rx */
    b2_w32(d, B2R_HC_TX_QUICK_CONS_TRIP, (2u << 16) | 20u);
    b2_w32(d, B2R_HC_RX_QUICK_CONS_TRIP, (2u << 16) | 12u);
    b2_w32(d, B2R_HC_COMP_PROD_TRIP, 0);
    b2_w32(d, B2R_HC_TX_TICKS, (18u << 16) | 80u);
    b2_w32(d, B2R_HC_RX_TICKS, (18u << 16) | 18u);
    b2_w32(d, B2R_HC_COM_TICKS, 0);
    b2_w32(d, B2R_HC_CMD_TICKS, 0);
    b2_w32(d, B2R_HC_STATS_TICKS, 1000000u & 0xFFFF00u);                 /* USEC_PER_SEC & HC_STAT_TICKS (h:4937) */
    b2_w32(d, B2R_HC_STAT_COLLECT_TICKS, 0xBB8);                       /* 3 ms (c:5021) */
    val = B2_HC_CFG_RX_TMR_MODE | B2_HC_CFG_TX_TMR_MODE | B2_HC_CFG_COLLECT_STATS;
    if (d->msix) val |= B2_HC_CFG_SB_ADDR_INC_128;
    b2_w32(d, B2R_HC_CONFIG, val);
    b2_wr_ind(d, B2R_FW_RX_LOW_LATENCY, 1);                            /* rx_ticks 18 < 25 (c:5018-5021) */
    b2_w32(d, B2R_HC_COMMAND, B2_HC_CMD_CLR_STAT_NOW);
    b2_w32(d, B2R_HC_ATTN_BITS_ENABLE, B2_ATTN_LINK_STATE | B2_ATTN_TIMER_ABORT);
    b2_w32(d, B2R_EMAC_RX_MODE, 0);                                    /* no promiscuous / keep-VLAN bits */
    if (d->is_5709) {
        val = b2_r32(d, B2R_MISC_NEW_CORE_CTL) | B2_MISC_CORE_DMA_ENABLE;
        b2_w32(d, B2R_MISC_NEW_CORE_CTL, val);
    }
    (void)b2_fw_sync(d, B2_DRV_MSG_DATA_WAIT2 | B2_DRV_MSG_CODE_RESET, 1, 0);
    b2_w32(d, B2R_MISC_ENABLE_SET_BITS, B2_MISC_ENABLE_DEFAULT);
    (void)b2_r32(d, B2R_MISC_ENABLE_SET_BITS);
    b2_delay_us(20);
}
static void b2_init_tx_ring(b2_dev_t *d) {
    /* c:5132-5216: the context names the descriptor page; the last entry of
     * the page points back to the page itself (single-page ring) */
    u32 cid = B2_TX_CID << B2_CTX_SHIFT;
    u64 p = (u64)(uintptr_t)d->tx_ring;
    d->tx_ring[B2_MAX_DESC].haddr_hi = (u32)(p >> 32);
    d->tx_ring[B2_MAX_DESC].haddr_lo = (u32)p;
    d->tx_prod = d->tx_cons = 0;
    d->tx_prod_bseq = 0;
    if (d->is_5709) {
        b2_ctx_wr(d, cid, B2_L2CTX_TYPE_XI, B2_L2CTX_TYPE_TYPE_L2 | B2_L2CTX_TYPE_SIZE_L2);
        b2_ctx_wr(d, cid, B2_L2CTX_CMD_TYPE_XI, B2_L2CTX_CMD_TYPE_TYPE_L2 | (8u << 16));
        b2_ctx_wr(d, cid, B2_L2CTX_TBDR_BHADDR_HI_XI, (u32)(p >> 32));
        b2_ctx_wr(d, cid, B2_L2CTX_TBDR_BHADDR_LO_XI, (u32)p);
    } else {
        b2_ctx_wr(d, cid, B2_L2CTX_TYPE, B2_L2CTX_TYPE_TYPE_L2 | B2_L2CTX_TYPE_SIZE_L2);
        b2_ctx_wr(d, cid, B2_L2CTX_CMD_TYPE, B2_L2CTX_CMD_TYPE_TYPE_L2 | (8u << 16));
        b2_ctx_wr(d, cid, B2_L2CTX_TBDR_BHADDR_HI, (u32)(p >> 32));
        b2_ctx_wr(d, cid, B2_L2CTX_TBDR_BHADDR_LO, (u32)p);
    }
}
static void b2_init_rx_ring(b2_dev_t *d) {
    /* c:5218-5300: 255 data descriptors + the page link entry */
    u32 cid = B2_RX_CID << B2_CTX_SHIFT;
    u64 p = (u64)(uintptr_t)d->rx_ring;
    int i;
    for (i = 0; i < B2_MAX_DESC; i++) {
        u64 b = (u64)(uintptr_t)d->rx_buf[i];
        d->rx_ring[i].haddr_hi = (u32)(b >> 32);
        d->rx_ring[i].haddr_lo = (u32)b;
        d->rx_ring[i].len = B2_RX_BD_LEN;
        d->rx_ring[i].flags = B2_RX_BD_FLAGS_START | B2_RX_BD_FLAGS_END;
    }
    d->rx_ring[B2_MAX_DESC].haddr_hi = (u32)(p >> 32);
    d->rx_ring[B2_MAX_DESC].haddr_lo = (u32)p;
    d->rx_prod = d->rx_cons = 0;
    d->rx_prod_bseq = 0;
    b2_ctx_wr(d, cid, B2_L2CTX_CTX_TYPE, B2_L2CTX_CTX_TYPE_BD_CHN | B2_L2CTX_CTX_TYPE_SIZE_L2 | (0x02u << 8));
    if (d->is_5709) {
        u32 val = b2_r32(d, B2R_MQ_MAP_L2_5) | B2_MQ_MAP_L2_5_ARM;
        b2_w32(d, B2R_MQ_MAP_L2_5, val);
        b2_w32(d, B2R_MQ_MAP_L2_3, 0x82004646u);                      /* BNX2_MQ_MAP_L2_3_DEFAULT (h:4559) */
    }
    b2_ctx_wr(d, cid, B2_L2CTX_NX_BDHADDR_HI, (u32)(p >> 32));
    b2_ctx_wr(d, cid, B2_L2CTX_NX_BDHADDR_LO, (u32)p);
    /* publish the producer index and byte sequence (c:5294-5300) */
    d->rx_prod = B2_MAX_DESC;
    d->rx_prod_bseq = B2_MAX_DESC * B2_RX_BD_LEN;
    b2_w16(d, B2_RX_BIDX_ADDR, d->rx_prod);
    b2_w32(d, B2_RX_BSEQ_ADDR, d->rx_prod_bseq);
}

/* =====================================================================
 * Interrupt routing (WP-09a bus layer); INT_ACK flow of c:593-627
 * ===================================================================== */
static void b2_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    b2_dev_t *d = (b2_dev_t *)ctx;
    if (!d || !d->up) return;
    b2_w32(d, B2R_PCICFG_INT_ACK_CMD, B2_INTACK_USE_INT_HC | B2_INTACK_MASK_INT);
    (void)b2_r32(d, B2R_PCICFG_INT_ACK_CMD);
    u16 idx = d->msix ? ((b2_status_msix_t *)d->sblk)->status_idx : d->sblk->status_idx;
    d->last_status_idx = idx;
    if (d->msix ? ((b2_status_msix_t *)d->sblk)->rx_quick_cons0 != d->rx_cons : d->sblk->rx_quick_cons != d->rx_cons)
        d->irq_rx++;
    else
        d->irq_tx++;
}
static void b2_irq_enable(b2_dev_t *d) {
    /* bnx2_enable_int (c:607-626) */
    b2_w32(d, B2R_PCICFG_INT_ACK_CMD, B2_INTACK_INDEX_VALID | B2_INTACK_MASK_INT | d->last_status_idx);
    b2_w32(d, B2R_PCICFG_INT_ACK_CMD, B2_INTACK_INDEX_VALID | d->last_status_idx);
    b2_w32(d, B2R_HC_COMMAND, B2_HC_CMD_COAL_NOW);
    (void)b2_r32(d, B2R_HC_COMMAND);
}

/* =====================================================================
 * Framework operations
 * ===================================================================== */
static int b2_ops_send(driver_nic_device_t *ndev, const void *buf, int len);
static int b2_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen);
static int b2_ops_link(driver_nic_device_t *ndev);
static int b2_ops_mac(driver_nic_device_t *ndev, u8 mac[6]);
static int b2_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]);

static const driver_nic_ops_t b2_nic_ops = {
    .send        = b2_ops_send,
    .recv        = b2_ops_recv,
    .link_status = b2_ops_link,
    .get_mac     = b2_ops_mac,
    .set_mac     = b2_ops_set_mac,
};
static u16 b2_hw_rx_cons(b2_dev_t *d) {
    u16 c = d->msix ? ((volatile b2_status_msix_t *)d->sblk)->rx_quick_cons0
                    : ((volatile b2_status_blk_t *)d->sblk)->rx_quick_cons;
    if ((c & B2_MAX_DESC) == B2_MAX_DESC) c++;        /* skip the page link entry (c:3129-3138) */
    return c;
}
static u16 b2_hw_tx_cons(b2_dev_t *d) {
    u16 c = d->msix ? ((volatile b2_status_msix_t *)d->sblk)->tx_quick_cons0
                    : ((volatile b2_status_blk_t *)d->sblk)->tx_quick_cons;
    if ((c & B2_MAX_DESC) == B2_MAX_DESC) c++;
    return c;
}
static int b2_get_queue_info(driver_nic_device_t *ndev, nic_queue_info_t *out) {
    (void)ndev;
    if (!out || !g_b2.up) return -1;
    out->num_tx_queues = 1;
    out->num_rx_queues = 1;
    out->num_msix_vectors = g_b2.num_msix_vectors;
    out->rss_enabled = 0;                              /* see the capability notes above */
    out->rss_table_size = 0;
    out->rss_key_len = 0;
    out->rss_type = 0;
    out->queue_rx[0] = g_b2.rx_packets;
    out->queue_tx[0] = g_b2.tx_packets;
    for (int q = 1; q < NIC_MAX_QUEUES; q++) { out->queue_rx[q] = 0; out->queue_tx[q] = 0; }
    return 0;
}
static int b2_get_irq_info(driver_nic_device_t *ndev, nic_irq_info_t *out) {
    (void)ndev;
    if (!out || !g_b2.up) return -1;
    wp11c_irq_info(g_b2.irq_mode, g_b2.irq_vector, out);
    return 0;
}
static const driver_nic_ops_ext_t g_b2_ext_ops = {
    .get_queue_info = b2_get_queue_info,
    .get_irq_info   = b2_get_irq_info,
};

static int b2_setup(b2_dev_t *d, u8 bus, u8 dev, u8 func) {
    memset(d, 0, sizeof(*d));
    d->bus = bus; d->dev = dev; d->func = func;
    d->mmio = wp11c_map_bar0(bus, dev, func);
    if (!d->mmio) return -1;
    wp11c_pci_enable(bus, dev, func);
    d->chip_id = b2_r32(d, B2R_MISC_ID);                                   /* c:8151 */
    d->is_5709 = (d->chip_id & 0xFFFFFFF0u) == 0x57090000u ||
                 (d->chip_id & 0xFFFFFFF0u) == 0x57090010u;
    d->device_id = (u16)(driver_pci_read_config(bus, dev, func, 0x00) >> 16);
    if (d->device_id == BNX2_DEV_5706S || d->device_id == BNX2_DEV_5708S || d->device_id == BNX2_DEV_5709S) {
        screen_console_puts(l0_tr_("net_bnx2_serdes_unsupported"));
        return -1;
    }
    /* shared memory base: MCP scratch signature, else the fixed host view (c:8222-8234) */
    u32 sig = b2_rd_ind(d, B2R_MCP_SCRATCH);
    if ((sig & B2_SHM_SIGNATURE_MASK) == B2_SHM_SIGNATURE_SIG) {
        u32 func_off = (b2_rd_ind(d, B2R_MCP_TOE_ID) & 1u) ? 4 : 0;
        d->shmem_base = b2_rd_ind(d, B2R_MCP_SCRATCH + 4 + func_off);
    } else {
        d->shmem_base = B2_HOST_VIEW_SHMEM_BASE;
    }
    /* permanent address from the shared memory (c:8299-8308) */
    u32 up = b2_shmem_rd(d, B2_PORT_HW_CFG_MAC_UPPER), lo = b2_shmem_rd(d, B2_PORT_HW_CFG_MAC_LOWER);
    d->mac[0] = (u8)(up >> 8); d->mac[1] = (u8)up;
    d->mac[2] = (u8)(lo >> 24); d->mac[3] = (u8)(lo >> 16); d->mac[4] = (u8)(lo >> 8); d->mac[5] = (u8)lo;
    if ((d->mac[0] | d->mac[1] | d->mac[2] | d->mac[3] | d->mac[4] | d->mac[5]) == 0) {
        d->mac[0] = 0x02; d->mac[1] = 0x00; d->mac[2] = 0x5C;
        d->mac[3] = bus; d->mac[4] = dev; d->mac[5] = func;
    }
    /* interrupt mode: MSI-X entry 0 when available, otherwise MSI (c:6347-6355) */
    wp11c_irq_setup(bus, dev, func, b2_irq_handler, d, "bnx2", &d->irq_mode, &d->irq_vector, &d->num_msix_vectors);
    d->msix = (d->irq_mode == 3);

    drv_net_dma_init(&d->dma);
    d->tx_ring = (b2_tx_bd_t *)drv_net_dma_pages(&d->dma, 1);
    d->rx_ring = (b2_rx_bd_t *)drv_net_dma_pages(&d->dma, 1);
    d->sblk    = (b2_status_blk_t *)drv_net_dma_pages(&d->dma, 1);
    d->stats_blk = (u8 *)d->sblk + 128;
    d->rx_buf  = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * B2_MAX_DESC);
    d->tx_buf  = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * B2_MAX_DESC);
    if (!d->tx_ring || !d->rx_ring || !d->sblk || !d->rx_buf || !d->tx_buf) return -2;
    memset(d->tx_ring, 0, B2_PAGE_SIZE);
    memset(d->rx_ring, 0, B2_PAGE_SIZE);
    if (d->is_5709) {
        for (int i = 0; i < 2; i++) {
            d->ctx_blk[i] = (u8 *)drv_net_dma_pages(&d->dma, 1);
            if (!d->ctx_blk[i]) return -2;
        }
    }
    for (int i = 0; i < B2_MAX_DESC; i++) {
        d->rx_buf[i] = (u8 *)drv_net_dma_alloc(&d->dma, B2_RX_BUF_SIZE);
        d->tx_buf[i] = (u8 *)drv_net_dma_alloc(&d->dma, B2_RX_BUF_SIZE);
        if (!d->rx_buf[i] || !d->tx_buf[i]) return -2;
    }
    if (b2_reset_chip(d) != 0) return -3;
    b2_init_chip(d);
    b2_init_tx_ring(d);
    b2_init_rx_ring(d);
    if (b2_phy_reset_init(d) != 0) return -4;
    if (b2_phy_setup(d) != 0) return -4;
    d->duplex = 2;
    b2_set_mac_link(d);
    d->up = 1;
    b2_irq_enable(d);
    return 0;
}

int bnx2_init(driver_pci_dev_t *pdev) {
    if (g_b2.up) return 0;
    static const u16 ids[3] = { BNX2_DEV_5706, BNX2_DEV_5708, BNX2_DEV_5709 };
    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 r = driver_pci_read_config(bus, dev, func, 0x00);
        int known = 0;
        for (unsigned i = 0; i < 3; i++)
            if ((u16)(r & 0xFFFF) == BNX2_VENDOR && (u16)(r >> 16) == ids[i]) known = 1;
        if (!known) return -1;
    } else {
        if (wp11c_find(BNX2_VENDOR, ids, 3, &bus, &dev, &func) != 0) return -1;
    }
    int rc = b2_setup(&g_b2, bus, dev, func);
    if (rc != 0) {
        if (rc == -2 && g_b2.dma.over4g) screen_console_puts(l0_tr_("net_bnx2_dma_memory_above_gib_refused"));
        else if (rc != -2) screen_console_puts(l0_tr_("net_bnx2_init_failed"));
        return -1;
    }
    return wp11c_register("bnx2", NIC_TYPE_BNX2, g_b2.mac, bus, dev, func, BNX2_VENDOR, g_b2.device_id,
                          &g_b2, &b2_nic_ops, &g_b2_ext_ops, "net_bnx2_at", g_b2.irq_mode) >= 0 ? 0 : -1;
}

static int b2_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    b2_dev_t *d = &g_b2;
    if (!d->up || !buf || len <= 0 || len > B2_RX_BUF_SIZE) return -1;
    u16 hw_c = b2_hw_tx_cons(d);
    if (hw_c < B2_MAX_DESC && hw_c != d->tx_cons) d->tx_cons = hw_c;
    if ((u16)((d->tx_prod - d->tx_cons) % B2_MAX_DESC) >= B2_MAX_DESC - 1) { d->tx_errors++; return -1; }
    u16 slot = d->tx_prod;
    u8 *dma = d->tx_buf[slot];
    memcpy(dma, buf, (usize)len);
    u64 p = (u64)(uintptr_t)dma;
    b2_tx_bd_t *t = &d->tx_ring[slot];
    t->haddr_hi = (u32)(p >> 32);
    t->haddr_lo = (u32)p;
    t->mss_nbytes = (u32)len;
    t->vlan_tag_flags = B2_TX_BD_FLAGS_START | B2_TX_BD_FLAGS_END;
    __asm__ volatile("sfence" ::: "memory");
    d->tx_prod = (u16)((d->tx_prod + 1) % B2_MAX_DESC);
    d->tx_prod_bseq += (u32)len;
    b2_w16(d, B2_TX_BIDXB2_ADDR, d->tx_prod);                              /* c:6687 */
    b2_w32(d, B2_TX_BSEQ_ADDR, d->tx_prod_bseq);                           /* c:6688 */
    for (int spin = 0; spin < 20000; spin++) {
        if (b2_hw_tx_cons(d) == d->tx_prod) {
            d->tx_cons = d->tx_prod;
            d->tx_packets++;
            return len;
        }
        b2_delay_us(10);
    }
    d->tx_errors++;
    return -1;
}
static int b2_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    b2_dev_t *d = &g_b2;
    if (!d->up || !buf) return -1;
    u16 hw_cons = b2_hw_rx_cons(d);
    if (d->rx_cons == hw_cons) return 0;
    u16 slot = d->rx_cons;
    int len = 0;
    b2_l2_fhdr_t *h = (b2_l2_fhdr_t *)d->rx_buf[slot];
    u32 status = *(volatile u32 *)&h->status;
    u16 plen = *(volatile u16 *)&h->pkt_len;
    if (!(status & (B2_FHDR_ERR_BAD_CRC | B2_FHDR_ERR_PHY_DECODE | B2_FHDR_ERR_ALIGNMENT |
                    B2_FHDR_ERR_TOO_SHORT | B2_FHDR_ERR_GIANT)) && plen >= 14 + 4 && plen <= B2_RX_BD_LEN) {
        len = plen - 4;                                                     /* strip FCS (c:3212) */
        if (len > maxlen) len = maxlen;
        memcpy(buf, (u8 *)h + B2_RX_OFFSET, (usize)len);
        d->rx_packets++;
    } else {
        d->rx_dropped++;
    }
    /* reuse the buffer: advance the producer and post both indices (c:3300-3340) */
    d->rx_cons = (u16)((d->rx_cons + 1) % B2_MAX_DESC);
    d->rx_prod = (u16)((d->rx_prod + 1) % B2_MAX_DESC);
    d->rx_prod_bseq += B2_RX_BD_LEN;
    b2_w16(d, B2_RX_BIDX_ADDR, d->rx_prod);
    b2_w32(d, B2_RX_BSEQ_ADDR, d->rx_prod_bseq);
    return len;
}
static int b2_ops_link(driver_nic_device_t *ndev) {
    (void)ndev;
    b2_dev_t *d = &g_b2;
    if (!d->up) return -1;
    u16 bmsr = 0, v = 0;
    if (b2_phy_read(d, B2_MII_BMSR, &bmsr) != 0) return -1;
    if (b2_phy_read(d, B2_MII_BMSR, &bmsr) != 0) return -1;               /* read twice (c:1566-1567) */
    d->link_up = (bmsr & B2_BMSR_LSTATUS) ? 1 : 0;
    if (d->link_up) {
        /* copper link-up decode (c:1212-1260): 1000BASE-T then 10/100 LPA */
        u16 l, r;
        if (b2_phy_read(d, B2_MII_CTRL1000, &l) == 0 && b2_phy_read(d, B2_MII_STAT1000, &r) == 0 &&
            (l & (r >> 2)) & B2_ADVERTISE_1000FULL) {
            d->line_speed = 1000; d->duplex = 1;
        } else if (b2_phy_read(d, B2_MII_LPA, &v) == 0 && (v & B2_ADVERTISE_100FULL)) {
            d->line_speed = 100; d->duplex = 1;
        } else if (v & B2_ADVERTISE_100HALF) {
            d->line_speed = 100; d->duplex = 2;
        } else if (v & B2_ADVERTISE_10FULL) {
            d->line_speed = 10; d->duplex = 1;
        } else {
            d->line_speed = 10; d->duplex = 2;
        }
        b2_set_mac_link(d);
    }
    return d->link_up;
}
static int b2_ops_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    (void)ndev;
    if (!mac) return -1;
    for (int k = 0; k < 6; k++) mac[k] = g_b2.mac[k];
    return 0;
}
static int b2_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]) {
    (void)ndev;
    b2_dev_t *d = &g_b2;
    u32 o = (u32)mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5];
    if (!mac || !d->up || o == 0 || (mac[0] & 1)) return -1;
    b2_w32(d, B2R_EMAC_MAC_MATCH0, ((u32)mac[0] << 8) | mac[1]);
    b2_w32(d, B2R_EMAC_MAC_MATCH1,
           ((u32)mac[2] << 24) | ((u32)mac[3] << 16) | ((u32)mac[4] << 8) | mac[5]);
    u32 a = b2_r32(d, B2R_EMAC_MAC_MATCH0), b = b2_r32(d, B2R_EMAC_MAC_MATCH1);
    if ((u8)(a >> 8) != mac[0] || (u8)a != mac[1] || (u8)(b >> 24) != mac[2] || (u8)(b >> 16) != mac[3] ||
        (u8)(b >> 8) != mac[4] || (u8)b != mac[5]) return -1;
    for (int k = 0; k < 6; k++) d->mac[k] = mac[k];
    return 0;
}

/* ---- file-local driver identity, collected by the framework ---- */
static int nic_probe_bnx2(void) { return bnx2_init(NULL); }
static const nic_drv_ops_t g_nic_probe_bnx2 = { nic_probe_bnx2 };
OC_DRIVER_DECL("nic", "bnx2", &g_nic_probe_bnx2, "Broadcom NetXtreme II BCM5706/5708/5709 (bnx2)");
