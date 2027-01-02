/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11c-wired-nics-other
 * File: drivers/net/drv_net_sky2.c
 * Purpose: Marvell Yukon-2 family (sky2): 88E8021/8022/8035/8036/8038/8039/
 *          8040/8042/8048/8052/8053/8055/8056/8057/8058/8059/8070/8071/8072/
 *          8075/8079 and the EC 88EC032/033/034/036/042 - one port per
 *          function (the dual-port cards expose two functions), one RX list
 *          element ring + RAM buffer, one TX asynchronous queue, one status
 *          list; MSI through the WP-09a bus layer.
 *
 * Basis (B level - no official register manual is public; the A-level
 * search record is in the package verification record):
 *   Linux 6.12.124  drivers/net/ethernet/marvell/sky2.c, sky2.h
 *   (register names, offsets and bit values cited per define as "h:" and
 *   per sequence as "c:").
 *   Only hardware facts were taken; the implementation is independent and
 *   Apache 2.0 (no GPL text copied).
 *
 * Honesty statement (真机待验): no QEMU model, no Yukon-2 hardware.  Every
 * hardware interaction is source-verified against the reference only.
 *
 * Capability facts:
 *   - Queues / RSS: every port has ONE receive queue (Q_R1/Q_R2) and ONE
 *     asynchronous transmit queue (Q_XA1/Q_XA2); the "receive hash" unit
 *     only writes a hash value into the status list element
 *     (BMU_ENA_RX_RSS_HASH, OP_RSS_HASH) - it cannot steer frames to
 *     several queues.  Multi-queue / RSS steering is therefore NOT
 *     APPLICABLE to this silicon; the driver reports one RX and one TX
 *     queue with RSS off (the reference also leaves the hash off on every
 *     chip except Yukon-EX / Supreme, sky2.c:1282-1312).
 *   - Interrupts: the reference enables MSI (pci_enable_msi, sky2.c:4932);
 *     this driver asks the bus layer for MSI, falling back to polling.
 *   - Per-chip LED / analogue front-end workarounds of sky2_phy_init
 *     (sky2.c:491-684) are not programmed: they tune LEDs and the AFE for
 *     specific board revisions and are not needed for link and data;
 *     registered as a 真机待验 note.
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

/* ---- PCI IDs (sky2.c:93-138) ---- */
static const struct { u16 vid, did; } sky2_ids[] = {
    { 0x1148, 0x9000 }, { 0x1148, 0x9E00 }, { 0x1148, 0x9E01 },
    { 0x1186, 0x4B00 }, { 0x1186, 0x4001 }, { 0x1186, 0x4B02 }, { 0x1186, 0x4B03 },
    { 0x11AB, 0x4340 }, { 0x11AB, 0x4341 }, { 0x11AB, 0x4342 }, { 0x11AB, 0x4343 },
    { 0x11AB, 0x4344 }, { 0x11AB, 0x4345 }, { 0x11AB, 0x4346 }, { 0x11AB, 0x4347 },
    { 0x11AB, 0x4350 }, { 0x11AB, 0x4351 }, { 0x11AB, 0x4352 }, { 0x11AB, 0x4353 },
    { 0x11AB, 0x4354 }, { 0x11AB, 0x4355 }, { 0x11AB, 0x4356 }, { 0x11AB, 0x4357 },
    { 0x11AB, 0x435A }, { 0x11AB, 0x4360 }, { 0x11AB, 0x4361 }, { 0x11AB, 0x4362 },
    { 0x11AB, 0x4363 }, { 0x11AB, 0x4364 }, { 0x11AB, 0x4365 }, { 0x11AB, 0x4366 },
    { 0x11AB, 0x4367 }, { 0x11AB, 0x4368 }, { 0x11AB, 0x4369 }, { 0x11AB, 0x436A },
    { 0x11AB, 0x436B }, { 0x11AB, 0x436C }, { 0x11AB, 0x436D }, { 0x11AB, 0x4370 },
    { 0x11AB, 0x4373 }, { 0x11AB, 0x4380 }, { 0x11AB, 0x4381 }, { 0x11AB, 0x4382 },
};

/* ---- BAR0 register map ("h:" = sky2.h line) ---- */
#define SK_R(reg)                (reg)                       /* per-port bank: SK_REG(port, reg) = (port << 7) + reg (h:665) */
#define SK_PORT(port, reg)       (((port) << 7) + (reg))
#define SK_GMAC(port, reg)       (0x2800 + (port) * 0x1000 + (reg))  /* h:2346 */
#define SK_QADDR(q, offs)        (0x0400 + (q) + (offs))     /* h:751 */
#define SK_RBADDR(q, offs)       (0x0800 + (q) + (offs))     /* h:818 */
#define SK_PREF(q, reg)          (0x0450 + (q) + (reg))      /* h:782 */
#define SK_CFG(reg)              (0x1C00 + (reg))            /* Y2_CFG_SPC (h:362) */
#define SK_AER(reg)              (0x1D00 + (reg))            /* Y2_CFG_AER (h:363) */

#define SK_B0_CTST               0x0004   /* h:255 */
#define  SK_CS_RST_SET           (1u << 0)  /* h:387 */
#define  SK_CS_RST_CLR           (1u << 1)  /* h:386 */
#define  SK_CS_MRST_CLR          (1u << 3)  /* h:385 */
#define  SK_Y2_ASF_DISABLE       (1u << 12) /* h:376 */
#define  SK_Y2_HW_WOL_ON         (1u << 15) /* h:373 */
#define  SK_Y2_LED_STAT_ON       (1u << 9)  /* h:371 */
#define SK_B0_POWER_CTRL         0x0007   /* h:369 */
#define  SK_PC_VAUX_ENA          (1u << 7)  /* h:392 */
#define  SK_PC_VCC_ENA           (1u << 5)  /* h:394 */
#define  SK_PC_VAUX_OFF          (1u << 2)  /* h:398 */
#define  SK_PC_VCC_ON            (1u << 1)  /* h:399 */
#define SK_B0_ISRC               0x0008   /* h:355 */
#define SK_B0_IMSK               0x000C   /* h:358 */
#define SK_B0_HWE_ISRC           0x0010   /* h:361 */
#define SK_B0_HWE_IMSK           0x0014   /* h:364 */
#define SK_B0_Y2_SP_ISRC2        0x001C   /* h:352 */
#define SK_B0_Y2_SP_EISR         0x0024   /* h:346 */
#define SK_B0_Y2_SP_LISR         0x0028   /* h:343 */
#define SK_B0_Y2_SP_ICR          0x002C   /* h:340 */
#define SK_B2_MAC_1(port)        (0x0100 + (port) * 8) /* h:275 */
#define SK_B2_PMD_TYP            0x0119   /* h:282 */
#define SK_B2_MAC_CFG            0x011A   /* h:283 */
#define  SK_CFG_CHIP_R_MSK       0xF0     /* h:529 */
#define SK_B2_CHIP_ID            0x011B   /* h:284 */
#define SK_B2_E_0                0x011C   /* h:285 */
#define SK_B2_Y2_CLK_GATE        0x011D   /* h:286 */
#define SK_B2_Y2_HW_RES          0x011E   /* h:287 */
#define  SK_CFG_DUAL_MAC_MSK     0x03     /* h:605 */
#define  SK_Y2_STATUS_LNK2_INAC  0x80     /* h:591 */
#define SK_B2_Y2_CLK_CTRL        0x0120   /* h:289 */
#define  SK_Y2_CLK_DIV_DIS       (1u << 0)  /* h:622 */
#define SK_B2_TI_CTRL            0x0138   /* h:295 */
#define SK_B2_TST_CTRL1          0x0158   /* h:301 */
#define  SK_TST_CFG_WRITE_ON     (1u << 1)  /* h:503 */
#define  SK_TST_CFG_WRITE_OFF    (1u << 0)  /* h:504 */
#define SK_B2_GP_IO              0x015C   /* h:302 */
#define  SK_GLB_GPIO_STAT_RACE_DIS (1u << 13) /* h:517 */
#define SK_B2_I2C_IRQ            0x0168   /* h:304 */
#define SK_B3_RI_CTRL            0x01A0   /* h:348 */
#define  SK_RI_RST_CLR           (1u << 1)  /* h:657 */
#define SK_B3_RI_WTO_R1          0x0190   /* h:338 (12 timeout registers, 0x190..0x19b) */
#define  SK_SK_RI_TO_53          36        /* h:661 */
#define SK_PCI_DEV_REG1          0x40     /* h:11 */
#define  SK_PCI_Y2_PHY1_POWD     (1u << 26) /* h:37 */
#define  SK_PCI_Y2_PHY2_POWD     (1u << 27) /* h:38 */
#define  SK_PCI_Y2_PHY1_COMA     (1u << 28) /* h:36 */
#define  SK_PCI_Y2_PHY2_COMA     (1u << 29) /* h:35 */
#define SK_PCI_DEV_REG3          0x80     /* h:14 */
#define SK_PCI_DEV_REG4          0x84     /* h:15 */
#define  SK_P_ASPM_CONTROL_MSK   ((1u << 15) | (1u << 14) | (1u << 12) | (1u << 13)) /* h:100-104 */
#define SK_PCI_DEV_REG5          0x88     /* h:16 */
#define  SK_P_CTL_TIM_VMAIN_MSK  (3u << 27) /* h:115 */
#define SK_PCI_CFG_REG_1         0x94     /* h:17 */
#define SK_PCI_STATUS            0x06
#define SK_PCI_ERR_UNCOR_STATUS  0x04     /* AER offset */
#define SK_LNK_LED_REG           0x0C3C   /* h:827 */
#define  SK_LINKLED_ON           0x02      /* h:1090 */
#define  SK_LINKLED_OFF          0x01      /* h:1089 */
#define  SK_LINKLED_BLINK_OFF    0x04      /* h:1091 LINKSYNC_OFF */
#define  SK_LINKLED_LINKSYNC_OFF 0x08      /* h:1092 */
#define SK_RX_GMF_CTRL_T         0x0C48   /* h:835 */
#define  SK_RX_TRUNC_ON          (1u << 27) /* h:1869 */
#define  SK_RX_VLAN_STRIP_ON     (1u << 25) /* h:1867 */
#define  SK_RX_STFW_ENA          (1u << 28) /* h:1868 */
#define  SK_GMF_RX_OVER_ON       (1u << 19) /* h:1877 */
#define  SK_GMF_RX_F_FL_ON       (1u << 7)  /* h:1885 */
#define  SK_GMF_OPER_ON          (1u << 3)  /* h:1889 */
#define  SK_GMF_RST_CLR          (1u << 1)  /* h:1891 */
#define SK_RX_GMF_FL_MSK         0x0C4C   /* h:838 */
#define SK_RX_GMF_FL_THR         0x0C50   /* h:840 */
#define SK_RX_GMF_TR_THR         0x0C54   /* h:842 */
#define SK_RX_GMF_UP_THR         0x0C58   /* h:844 */
#define SK_RX_GMF_LP_THR         0x0C5A   /* h:845 */
#define SK_TX_GMF_CTRL_T         0x0D48   /* h:977 */
#define  SK_TX_STFW_ENA          (1u << 30) /* h:1928 */
#define SK_TX_GMF_AE_THR         0x0D44   /* h:976 */
#define SK_B28_DPT_CTRL          0x0E08   /* h:997 */
#define  SK_DPT_STOP             (1u << 0)  /* h:499 */
#define SK_GMAC_TI_ST_CTRL       0x0E18   /* h:1006 */
#define  SK_GMT_ST_STOP          (1u << 1)  /* h:1950 */
#define  SK_GMT_ST_CLR_IRQ       (1u << 0)  /* h:1951 */
#define SK_B28_Y2_ASF_STAT_CMD   0x0E68   /* h:1045 */
#define  SK_Y2_ASF_RESET         (1u << 3)  /* h:1958 */
#define SK_STAT_CTRL             0x0E80   /* h:1055 */
#define  SK_SC_STAT_RST_SET      (1u << 0)  /* h:2011 */
#define  SK_SC_STAT_RST_CLR      (1u << 1)  /* h:2010 */
#define  SK_SC_STAT_OP_ON        (1u << 3)  /* h:2008 */
#define  SK_SC_STAT_CLR_IRQ      (1u << 4)  /* h:2007 */
#define SK_STAT_LAST_IDX         0x0E84   /* h:1056 */
#define SK_STAT_LIST_ADDR_LO     0x0E88   /* h:1057 */
#define SK_STAT_LIST_ADDR_HI     0x0E8C   /* h:1058 */
#define SK_STAT_PUT_IDX          0x0E9C   /* h:1065 */
#define SK_STAT_TX_IDX_TH        0x0E98   /* h:1064 */
#define SK_STAT_FIFO_WM          0x0EAC   /* h:1073 */
#define SK_STAT_FIFO_ISR_WM      0x0EAD   /* h:1074 */
#define SK_STAT_LEV_TIMER_INI    0x0EB0   /* h:1075 */
#define SK_STAT_TX_TIMER_INI     0x0EC0   /* h:1080 */
#define SK_STAT_ISR_TIMER_INI    0x0ED0   /* h:1085 */
#define SK_STAT_LEV_TIMER_CTRL   0x0EB8   /* h:1078 */
#define SK_STAT_TX_TIMER_CTRL    0x0EC8   /* h:1083 */
#define SK_STAT_ISR_TIMER_CTRL   0x0ED8   /* h:1088 */
#define  SK_TIM_START            (1u << 2)  /* h:626 */
#define  SK_TIM_STOP             (1u << 1)  /* h:627 */
#define  SK_TIM_CLR_IRQ          (1u << 0)  /* h:628 */
#define SK_GMAC_CTRL             0x0F00   /* h:1099 */
#define  SK_GMC_RST_CLR          (1u << 1)  /* h:2031 */
#define  SK_GMC_PAUSE_ON         (1u << 3)  /* h:2029 */
#define SK_GPHY_CTRL             0x0F04   /* h:1100 */
#define  SK_GPC_RST_SET          (1u << 0)  /* h:2059 */
#define  SK_GPC_RST_CLR          (1u << 1)  /* h:2058 */
#define  SK_GPC_INTPOL           (1u << 13) /* h:2048 */
#define SK_GMAC_IRQ_SRC          0x0F08   /* h:1102 */
#define SK_GMAC_IRQ_MSK          0x0F0C   /* h:1103 */
#define  SK_GMAC_DEF_MSK         ((1u << 3) | (1u << 1)) /* TX_FF_UR | RX_FF_OR (h:2073) */
#define SK_GMAC_LINK_CTRL        0x0F10   /* h:1106 */
#define  SK_GMLC_RST_SET         (1u << 0)  /* h:2079 */
#define  SK_GMLC_RST_CLR         (1u << 1)  /* h:2078 */
#define SK_TXA_CTRL              0x0210   /* h:698 */
#define  SK_TXA_ENA_ARB          (1u << 1)  /* h:683 */
#define SK_Q_R1                  0x0000   /* h:804 */
#define SK_Q_XA1                 0x0280   /* h:806 */
#define SK_Q_CSR                 0x34     /* h:743 */
#define SK_Q_TEST                0x38     /* h:745 */
#define SK_Q_WM                  0x40     /* h:747 */
#define SK_Q_AL                  0x42     /* h:748 */
#define  SK_BMU_CLR_RESET        ((1u << 4) | (1u << 2) | (1u << 1)) /* h:886 */
#define  SK_BMU_OPER_INIT        ((1u << 11) | (1u << 10) | (1u << 8) | (1u << 5) | (1u << 3)) /* h:887-888 */
#define  SK_BMU_FIFO_OP_ON       (1u << 7)  /* h:872 */
#define  SK_BMU_WM_DEFAULT       0x600     /* h:890 */
#define  SK_BMU_WM_PEX           0x80      /* h:891 */
#define  SK_F_M_RX_RAM_DIS       (1u << 24) /* h:760 */
#define SK_PREF_UNIT_CTRL        0x00     /* h:768 */
#define  SK_PREF_RST_SET         (1u << 0)  /* h:944 */
#define  SK_PREF_RST_CLR         (1u << 1)  /* h:943 */
#define  SK_PREF_OP_ON           (1u << 3)  /* h:941 */
#define SK_PREF_UNIT_LAST_IDX    0x04     /* h:769 */
#define SK_PREF_UNIT_ADDR_LO     0x08     /* h:770 */
#define SK_PREF_UNIT_ADDR_HI     0x0C     /* h:771 */
#define SK_PREF_UNIT_PUT_IDX     0x14     /* h:774 */
#define SK_RB_START              0x00     /* h:787 */
#define SK_RB_END                0x04     /* h:788 */
#define SK_RB_WP                 0x08     /* h:789 */
#define SK_RB_RP                 0x0C     /* h:790 */
#define SK_RB_RX_UTPP            0x10     /* h:791 */
#define SK_RB_RX_LTPP            0x14     /* h:792 */
#define SK_RB_RX_UTHP            0x18     /* h:793 */
#define SK_RB_RX_LTHP            0x1C     /* h:794 */
#define SK_RB_CTRL               0x28     /* h:798 */
#define  SK_RB_RST_CLR           (1u << 1)  /* h:970 */
#define  SK_RB_RST_SET           (1u << 0)  /* h:971 */
#define  SK_RB_ENA_STFWD         (1u << 5)  /* h:966 */
#define  SK_RB_ENA_OP_MD         (1u << 3)  /* h:968 */
#define  SK_RB_DIS_OP_MD         (1u << 2)  /* h:969 */
/* GMAC port registers, 16-bit (h:1631-1670) */
#define SK_GM_GP_CTRL            0x0004   /* h:1633 */
#define  SK_GMR_RX_ENA           (1u << 11) /* h:1752 */
#define  SK_GMR_TX_ENA           (1u << 12) /* h:1751 */
#define  SK_GMR_GIGS_ENA         (1u << 7)  /* h:1756 */
#define  SK_GMR_SPEED_100        (1u << 3)  /* h:1760 */
#define  SK_GMR_DUP_FULL         (1u << 5)  /* h:1758 */
#define  SK_GMR_FL_PASS          (1u << 6)  /* h:1757 */
#define  SK_GMR_AU_DUP_DIS       (1u << 2)  /* h:1761 */
#define  SK_GMR_AU_FCT_DIS       (1u << 1)  /* h:1762 */
#define  SK_GMR_AU_SPD_DIS       (1u << 0)  /* h:1763 */
#define SK_GM_TX_CTRL            0x0008   /* h:1634 */
#define  SK_TX_COL_THR            0x04      /* h:1772, c:944 */
#define SK_GM_RX_CTRL            0x000C   /* h:1635 */
#define  SK_GMRX_UCF_ENA         (1u << 15) /* h:1776 */
#define  SK_GMRX_MCF_ENA         (1u << 14) /* h:1777 */
#define  SK_GMRX_CRC_DIS         (1u << 13) /* h:1778 */
#define SK_GM_TX_FLOW_CTRL       0x0010   /* h:1636 */
#define SK_GM_TX_PARAM           0x0014   /* h:1637 */
#define SK_GM_SERIAL_MODE        0x0018   /* h:1638 */
#define  SK_SMOD_DATABL_MSK      0x1F     /* h:1804 (shifted 11) */
#define  SK_SMOD_VLAN_ENA        (1u << 9)  /* h:1808 */
#define  SK_SMOD_IPG_MSK         0x1F      /* h:1818 */
#define SK_GM_SRC_ADDR_1L        0x001C   /* h:1639 */
#define SK_GM_SRC_ADDR_2L        0x0028   /* h:1642 */
#define SK_GM_MC_ADDR_H1         0x0034   /* h:1646 */
#define SK_GM_TX_IRQ_MSK         0x0050   /* h:1652 */
#define SK_GM_RX_IRQ_MSK         0x0054   /* h:1653 */
#define SK_GM_TR_IRQ_MSK         0x0058   /* h:1654 */
#define SK_GM_SMI_CTRL           0x0080   /* h:1658 */
#define SK_GM_SMI_DATA           0x0084   /* h:1659 */
#define  SK_SMI_PHY_A_MSK        0x1F      /* h:1822 (shifted 11) */
#define  SK_SMI_REG_A_MSK        0x1F      /* h:1823 (shifted 6) */
#define  SK_SMI_OP_RD            (1u << 5)  /* h:1825 */
#define  SK_SMI_RD_VAL           (1u << 4)  /* h:1826 */
#define  SK_SMI_BUSY             (1u << 3)  /* h:1827 */
/* interrupt status bits (h:407-441, 464-492) */
#define SK_Y2_IS_HW_ERR          (1u << 31) /* h:407 */
#define SK_Y2_IS_STAT_BMU        (1u << 30) /* h:408 */
#define SK_Y2_IS_IRQ_PHY1        (1u << 4)  /* h:435 */
#define SK_Y2_IS_IRQ_MAC1        (1u << 3)  /* h:436 */
#define SK_Y2_IS_CHK_RX1         (1u << 2)  /* h:437 */
#define SK_Y2_IS_CHK_TXA1        (1u << 0)  /* h:439 */
#define SK_Y2_IS_PHY_QLNK        (1u << 5)  /* h:434 */
#define SK_Y2_HWE_ALL_MASK       ((1u << 29) | (1u << 27) | (1u << 26) | 0x3Fu | (0x3Fu << 8)) /* h:486-492 */
#define SK_Y2_IS_PCI_EXP         (1u << 25) /* h:471 */
/* PHY (MDIO) registers and bits (h:1137-1173, 1175-1403) */
#define SK_PHY_ADDR_MARV         0        /* h:815 */
#define SK_PHY_MARV_CTRL         0x00
#define  SK_PHY_CT_RESET         (1u << 15) /* h:1177 */
#define  SK_PHY_CT_ANE           (1u << 12) /* h:1180 */
#define  SK_PHY_CT_RE_CFG        (1u << 9)  /* h:1183 */
#define  SK_PHY_CT_SP1000        (1u << 6)  /* h:1186 */
#define  SK_PHY_CT_SP100         (1u << 13) /* h:1179 */
#define SK_PHY_MARV_STAT         0x01
#define SK_PHY_MARV_AUNE_ADV     0x04
#define SK_PHY_MARV_AUNE_LP      0x05
#define SK_PHY_MARV_1000T_CTRL   0x09
#define SK_PHY_MARV_1000T_STAT   0x0A
#define SK_PHY_MARV_PHY_CTRL     0x10
#define SK_PHY_MARV_PHY_STAT     0x11
#define  SK_PHY_M_PS_SPEED_1000  (1u << 15) /* h:1358 */
#define  SK_PHY_M_PS_SPEED_100   (1u << 14) /* h:1359 */
#define  SK_PHY_M_PS_FULL_DUP    (1u << 13) /* h:1360 */
#define  SK_PHY_M_PS_SPDUP_RES   (1u << 11) /* h:1362 */
#define  SK_PHY_M_PS_LINK_UP     (1u << 10) /* h:1363 */
#define SK_PHY_MARV_INT_MASK     0x12
#define SK_PHY_MARV_INT_STAT     0x13
#define  SK_PHY_M_IS_AN_COMPL    (1u << 11) /* h:1392 */
#define  SK_PHY_M_IS_LST_CHANGE  (1u << 10) /* h:1393 */
#define  SK_PHY_M_IS_LSP_CHANGE  (1u << 14) /* h:1389 */
#define  SK_PHY_M_IS_DUP_CHANGE  (1u << 13) /* h:1390 */
#define  SK_PHY_M_DEF_MSK        (SK_PHY_M_IS_LSP_CHANGE | SK_PHY_M_IS_LST_CHANGE | SK_PHY_M_IS_DUP_CHANGE) /* h:1401 */
#define  SK_PHY_M_AN_ASP         (1u << 11) /* h:1264 */
#define  SK_PHY_M_AN_PC          (1u << 10) /* h:1265 */
#define  SK_PHY_M_AN_100_FD      (1u << 8)  /* h:1266 */
#define  SK_PHY_M_AN_100_HD      (1u << 7)  /* h:1267 */
#define  SK_PHY_M_AN_10_FD       (1u << 6)  /* h:1268 */
#define  SK_PHY_M_AN_10_HD       (1u << 5)  /* h:1269 */
#define  SK_PHY_AN_CSMA          (1u << 0)  /* h:1242 */
#define  SK_PHY_M_1000C_AFD      (1u << 9)  /* h:1300 */
#define  SK_PHY_MDI_XMODE_AUTO   0x30      /* PHY_M_PC_MDI_XMODE(PHY_M_PC_ENA_AUTO=3) >> 1 (h:1325,1330; c:354) */
/* list element opcodes and flags (h:2104-2161) */
#define SK_HW_OWNER              0x80
#define SK_CTRL_EOP              0x80     /* ctrl byte bit 7 */
#define SK_CTRL_INS_VLAN         0x20
#define SK_OP_ADDR64             0x21
#define SK_OP_PACKET             0x41
#define SK_OP_BUFFER             0x40
#define SK_OP_RXSTAT             0x60
#define SK_OP_RXVLAN             0x62
#define SK_OP_RXCHKS             0x64
#define SK_OP_RSS_HASH           0x65
#define SK_OP_TXINDEXLE          0x68
#define SK_OP_PUTIDX             0x70
#define SK_CSS_LINK_BIT          0x01
#define SK_GMR_FS_LEN            0x7FFF0000u /* h:1840 */
#define SK_GMR_FS_RX_OK          (1u << 8)  /* h:1848 */
#define SK_GMR_FS_ANY_ERR        ((1u << 0) | (1u << 1) | (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 11) | (1u << 12)) /* h:1860 */
#define SK_GMR_FS_VLAN           (1u << 13) /* h:1842 */
#define SK_GMR_FS_BC             (1u << 9)  /* h:1846 */
#define SK_GMR_FS_MC             (1u << 10) /* h:1845 */

/* list elements, 8 bytes each, little endian (h:2164-2183) */
typedef struct { u32 addr; u16 length; u8 ctrl; u8 opcode; } __attribute__((packed)) sk_le_t;
typedef struct { u32 status; u16 length; u8 css; u8 opcode; } __attribute__((packed)) sk_st_le_t;

#define SK_RX_LE_SIZE      1024      /* RX_LE_SIZE (c:52) */
#define SK_TX_RING_SIZE    64        /* default tx ring (c:4146-4149, 4631: 64) */
#define SK_ST_LE_SIZE      2048      /* one port: roundup_pow2(3*168+1024) (c:4909) */
#define SK_RX_DATA_SIZE    1520      /* roundup(mtu 1500 + ETH_HLEN + VLAN_HLEN, 8) (c:1159) */
#define SK_RX_MAX_PENDING  168       /* RX_MAX_PENDING (c:54) */

/* chip ids (h:536-548) */
#define SK_CHIP_XL         0xB3
#define SK_CHIP_EC_U       0xB4
#define SK_CHIP_EX         0xB5
#define SK_CHIP_EC         0xB6
#define SK_CHIP_FE         0xB7
#define SK_CHIP_FE_P       0xB8
#define SK_CHIP_SUPR       0xB9
#define SK_CHIP_UL_2       0xBA
#define SK_CHIP_OPT        0xBC
#define SK_CHIP_PRM        0xBD
#define SK_CHIP_OP_2       0xBE

/* hw flags (h:2279-2290) */
#define SK_F_GIGABIT       0x004
#define SK_F_NEWER_PHY     0x008
#define SK_F_RAM_BUFFER    0x010
#define SK_F_NEW_LE        0x020
#define SK_F_AUTO_TX_SUM   0x040
#define SK_F_ADV_POWER_CTL 0x080
#define SK_F_RSS_BROKEN    0x100
#define SK_F_VLAN_BROKEN   0x200
#define SK_F_RSS_CHKSUM    0x400
#define SK_F_FIBRE_PHY     0x002

/* =====================================================================
 * Device state
 * ===================================================================== */
typedef struct {
    volatile u8 *mmio;
    u8   bus, dev, func;
    int  up;
    u8   mac[6];
    u8   chip_id, chip_rev;
    u32 flags;
    u32 hw_mhz;                 /* core clock for the status timers (c:3084-3114) */
    int  pcie;
    int  ram_size;              /* bytes (c:1674) */
    int  link_up;
    u32 intr_mask;

    drv_net_dma_t dma;
    sk_le_t    *rx_le;          /* SK_RX_LE_SIZE elements, 2 pages */
    sk_le_t    *tx_le;          /* SK_TX_RING_SIZE elements, 1 page */
    sk_st_le_t *st_le;          /* SK_ST_LE_SIZE elements, 4 pages */
    u8        **rx_buf;         /* [SK_RX_LE_SIZE] */
    u8        **tx_buf;         /* [SK_TX_RING_SIZE] */
    u16  rx_put, rx_next, tx_prod, tx_cons, st_idx;
    volatile u16 st_tx_done;     /* TX done index reported through OP_TXINDEXLE */

    u8   irq_mode, irq_vector;
    u16  num_msix_vectors;
    u32  irq_rx, irq_tx, irq_other;
    u64  tx_packets, rx_packets, rx_dropped, tx_errors;
} sk_dev_t;

static sk_dev_t g_sk;

/* =====================================================================
 * MMIO + timing
 * ===================================================================== */
static inline u32 sk_r32(sk_dev_t *d, u32 off) { return *(volatile u32 *)(d->mmio + off); }
static inline u16 sk_r16(sk_dev_t *d, u32 off) { return *(volatile u16 *)(d->mmio + off); }
static inline u8  sk_r8(sk_dev_t *d, u32 off) { return *(volatile u8 *)(d->mmio + off); }
static inline void sk_w32(sk_dev_t *d, u32 off, u32 v) { *(volatile u32 *)(d->mmio + off) = v; }
static inline void sk_w16(sk_dev_t *d, u32 off, u16 v) { *(volatile u16 *)(d->mmio + off) = v; }
static inline void sk_w8(sk_dev_t *d, u32 off, u8 v) { *(volatile u8 *)(d->mmio + off) = v; }
static void sk_delay_us(int us) {
    for (volatile int i = 0; i < us * 100; i++) { }
}

/* =====================================================================
 * PHY access over the SMI interface (c:151-210)
 * ===================================================================== */
static int sk_phy_read(sk_dev_t *d, int reg, u16 *val) {
    u32 ctrl = SK_GM_SMI_CTRL, data = SK_GM_SMI_DATA;
    sk_w16(d, ctrl, (u16)((SK_PHY_ADDR_MARV << 11) | ((reg & SK_SMI_REG_A_MSK) << 6) | SK_SMI_OP_RD));
    for (int i = 0; i < 1000; i++) {
        sk_delay_us(10);
        if (sk_r16(d, ctrl) & SK_SMI_RD_VAL) break;
    }
    *val = sk_r16(d, data);
    if (*val == 0xFFFF) return -1;
    return 0;
}
static int sk_phy_write(sk_dev_t *d, int reg, u16 val) {
    u32 ctrl = SK_GM_SMI_CTRL;
    sk_w16(d, SK_GM_SMI_DATA, val);
    sk_w16(d, ctrl, (u16)((SK_PHY_ADDR_MARV << 11) | ((reg & SK_SMI_REG_A_MSK) << 6)));
    for (int i = 0; i < 1000; i++) {
        sk_delay_us(10);
        if (!(sk_r16(d, ctrl) & SK_SMI_BUSY)) return 0;
    }
    return -1;
}
/* =====================================================================
 * Reset and initialisation (c:3230-3423, 213-260, 898-1034, 1648-1710)
 * ===================================================================== */
static void sk_power_on(sk_dev_t *d) {
    /* sky2_power_on (c:213-260) */
    sk_w8(d, SK_B0_POWER_CTRL, SK_PC_VAUX_ENA | SK_PC_VCC_ENA | SK_PC_VAUX_OFF | SK_PC_VCC_ON);
    sk_w32(d, SK_B2_Y2_CLK_CTRL, SK_Y2_CLK_DIV_DIS);
    sk_w8(d, SK_B2_Y2_CLK_GATE, (d->chip_id == SK_CHIP_XL && d->chip_rev > 1) ? 0x57 : 0);  /* c:222-229 */
    if (d->flags & SK_F_ADV_POWER_CTL) {
        sk_w32(d, SK_CFG(SK_PCI_DEV_REG3), 0);
        sk_w32(d, SK_CFG(SK_PCI_DEV_REG4), sk_r32(d, SK_CFG(SK_PCI_DEV_REG4)) & SK_P_ASPM_CONTROL_MSK);
        sk_w32(d, SK_CFG(SK_PCI_DEV_REG5), sk_r32(d, SK_CFG(SK_PCI_DEV_REG5)) & SK_P_CTL_TIM_VMAIN_MSK);
        sk_w32(d, SK_CFG(SK_PCI_CFG_REG_1), 0);
        sk_w16(d, SK_B0_CTST, SK_Y2_HW_WOL_ON);
        sk_w32(d, SK_B2_GP_IO, sk_r32(d, SK_B2_GP_IO) | SK_GLB_GPIO_STAT_RACE_DIS);
        (void)sk_r32(d, SK_B2_GP_IO);
    }
    sk_w16(d, SK_B0_CTST, SK_Y2_LED_STAT_ON);
}
static void sk_gmac_reset(sk_dev_t *d) {
    /* sky2_gmac_reset (c:284-299) */
    sk_w8(d, SK_GMAC_IRQ_MSK, 0);
    for (int i = 0; i < 4; i++) sk_w16(d, SK_GMAC(0, SK_GM_MC_ADDR_H1) + i * 4, 0);
    sk_w16(d, SK_GMAC(0, SK_GM_RX_CTRL), (u16)(sk_r16(d, SK_GMAC(0, SK_GM_RX_CTRL)) | SK_GMRX_UCF_ENA | SK_GMRX_MCF_ENA));
}
static void sk_reset(sk_dev_t *d) {
    /* sky2_reset (c:3230-3423), single port */
    u32 hwe = SK_Y2_HWE_ALL_MASK;
    sk_w8(d, SK_B28_Y2_ASF_STAT_CMD, SK_Y2_ASF_RESET);                        /* c:3253 */
    sk_w16(d, SK_B0_CTST, SK_Y2_ASF_DISABLE);                                 /* c:3254 */
    sk_w8(d, SK_B0_CTST, SK_CS_RST_SET);                                      /* c:3257 */
    sk_w8(d, SK_B0_CTST, SK_CS_RST_CLR);                                      /* c:3258 */
    sk_w8(d, SK_B2_TST_CTRL1, SK_TST_CFG_WRITE_ON);                           /* c:3261 */
    sk_w16(d, SK_CFG(SK_PCI_STATUS), (u16)(sk_r16(d, SK_CFG(SK_PCI_STATUS)) | 0xF)); /* clear PCI error bits (c:3264-3266) */
    sk_w8(d, SK_B0_CTST, SK_CS_MRST_CLR);                                     /* c:3268 */
    if (d->pcie) {
        sk_w32(d, SK_AER(SK_PCI_ERR_UNCOR_STATUS), 0xFFFFFFFF);               /* c:3271-3272 */
        if (!(sk_r32(d, SK_B0_HWE_ISRC) & SK_Y2_IS_PCI_EXP)) hwe |= SK_Y2_IS_PCI_EXP; /* c:3275-3278 */
    }
    sk_power_on(d);
    sk_w8(d, SK_B2_TST_CTRL1, SK_TST_CFG_WRITE_OFF);                          /* c:3282 */
    sk_w8(d, SK_GMAC_LINK_CTRL, SK_GMLC_RST_SET);                             /* c:3285 */
    sk_w8(d, SK_GMAC_LINK_CTRL, SK_GMLC_RST_CLR);                             /* c:3286 */
    sk_w32(d, SK_B2_I2C_IRQ, 1);                                              /* c:3352 */
    sk_w8(d, SK_B2_TI_CTRL, SK_TIM_STOP);                                     /* c:3355 */
    sk_w8(d, SK_B2_TI_CTRL, SK_TIM_CLR_IRQ);                                  /* c:3356 */
    sk_w32(d, SK_B28_DPT_CTRL, SK_DPT_STOP);                                  /* c:3359 */
    sk_w8(d, SK_GMAC_TI_ST_CTRL, SK_GMT_ST_STOP);                             /* c:3362 */
    sk_w8(d, SK_GMAC_TI_ST_CTRL, SK_GMT_ST_CLR_IRQ);                          /* c:3363 */
    sk_w8(d, SK_TXA_CTRL, SK_TXA_ENA_ARB);                                    /* c:3367 */
    sk_w16(d, SK_B3_RI_CTRL, SK_RI_RST_CLR);                                  /* c:3371 */
    for (int i = 0; i < 12; i++) sk_w8(d, SK_B3_RI_WTO_R1 + i, SK_SK_RI_TO_53); /* c:3373-3384 */
    sk_w32(d, SK_B0_HWE_IMSK, hwe);                                           /* c:3387 */
    sk_gmac_reset(d);
    memset(d->st_le, 0, SK_ST_LE_SIZE * sizeof(sk_st_le_t));
    d->st_idx = 0;
    sk_w32(d, SK_STAT_CTRL, SK_SC_STAT_RST_SET);                              /* c:3395 */
    sk_w32(d, SK_STAT_CTRL, SK_SC_STAT_RST_CLR);                              /* c:3396 */
    sk_w32(d, SK_STAT_LIST_ADDR_LO, (u32)(uintptr_t)d->st_le);               /* c:3398 */
    sk_w32(d, SK_STAT_LIST_ADDR_HI, 0);                                       /* c:3399 */
    sk_w16(d, SK_STAT_LAST_IDX, SK_ST_LE_SIZE - 1);                           /* c:3402 */
    sk_w16(d, SK_STAT_TX_IDX_TH, 10);                                         /* c:3404 */
    sk_w8(d, SK_STAT_FIFO_WM, 16);                                            /* c:3405 */
    sk_w8(d, SK_STAT_FIFO_ISR_WM, (d->chip_id == SK_CHIP_XL && d->chip_rev == 0) ? 4 : 16); /* c:3408-3411 */
    sk_w32(d, SK_STAT_TX_TIMER_INI, d->hw_mhz * 1000);                        /* c:3413 */
    sk_w32(d, SK_STAT_ISR_TIMER_INI, d->hw_mhz * 20);                         /* c:3414 */
    sk_w32(d, SK_STAT_LEV_TIMER_INI, d->hw_mhz * 100);                        /* c:3415 */
    sk_w32(d, SK_STAT_CTRL, SK_SC_STAT_OP_ON);                                /* c:3418 */
    sk_w8(d, SK_STAT_TX_TIMER_CTRL, SK_TIM_START);                            /* c:3420 */
    sk_w8(d, SK_STAT_LEV_TIMER_CTRL, SK_TIM_START);                           /* c:3421 */
    sk_w8(d, SK_STAT_ISR_TIMER_CTRL, SK_TIM_START);                           /* c:3422 */
}

static void sk_set_addr(sk_dev_t *d, u32 reg, const u8 *addr) {
    /* gma_set_addr (h:2396-2406): three 16-bit words */
    sk_w16(d, reg, (u16)((addr[0] << 8) | addr[1]));
    sk_w16(d, reg + 4, (u16)((addr[2] << 8) | addr[3]));
    sk_w16(d, reg + 8, (u16)((addr[4] << 8) | addr[5]));
}
/* PHY power up + autonegotiation (c:696-715, 326-690: the common copper path) */
static int sk_phy_init(sk_dev_t *d) {
    u16 ctrl;
    sk_w8(d, SK_B2_TST_CTRL1, SK_TST_CFG_WRITE_ON);
    u32 r1 = sk_r32(d, SK_CFG(SK_PCI_DEV_REG1)) & ~SK_PCI_Y2_PHY1_POWD;
    if (d->chip_id == SK_CHIP_XL && d->chip_rev > 1) r1 |= SK_PCI_Y2_PHY1_COMA;
    sk_w32(d, SK_CFG(SK_PCI_DEV_REG1), r1);
    sk_w8(d, SK_B2_TST_CTRL1, SK_TST_CFG_WRITE_OFF);
    (void)sk_r32(d, SK_CFG(SK_PCI_DEV_REG1));
    if (d->chip_id == SK_CHIP_FE) {
        if (sk_phy_write(d, SK_PHY_MARV_CTRL, SK_PHY_CT_ANE) != 0) return -1;
    } else if (d->flags & SK_F_ADV_POWER_CTL) {
        sk_w8(d, SK_GPHY_CTRL, SK_GPC_RST_CLR);
    }
    /* PHY_MARV_PHY_CTRL (c:350-387) */
    if (sk_phy_read(d, SK_PHY_MARV_PHY_CTRL, &ctrl) != 0) return -1;
    if (!(d->flags & SK_F_FIBRE_PHY)) {
        if (!(d->flags & SK_F_GIGABIT)) {
            ctrl |= SK_PHY_MDI_XMODE_AUTO;
        } else {
            ctrl &= ~0x300u;                       /* PHY_M_PC_EN_DET_MSK (h:1310) */
            ctrl |= 0x60;                          /* PHY_M_PC_MDI_XMODE(PHY_M_PC_ENA_AUTO) (h:1325) */
            if (d->flags & SK_F_NEWER_PHY) {
                ctrl &= ~(7u << 12);
                ctrl |= (2u << 12) | (1u << 11);   /* DSC(2) | DOWN_S_ENA (h:1441-1446) */
            }
        }
    }
    if (sk_phy_write(d, SK_PHY_MARV_PHY_CTRL, ctrl) != 0) return -1;
    /* advertise everything, restart autonegotiation (c:413-489) */
    ctrl = SK_PHY_CT_RESET | SK_PHY_CT_ANE | SK_PHY_CT_RE_CFG;
    u16 adv = SK_PHY_AN_CSMA | SK_PHY_M_AN_100_FD | SK_PHY_M_AN_100_HD | SK_PHY_M_AN_10_FD | SK_PHY_M_AN_10_HD |
              SK_PHY_M_AN_ASP | SK_PHY_M_AN_PC;
    sk_w16(d, SK_GMAC(0, SK_GM_GP_CTRL), 0);      /* auto speed / duplex / flow (c:483) */
    if (d->flags & SK_F_GIGABIT && sk_phy_write(d, SK_PHY_MARV_1000T_CTRL, SK_PHY_M_1000C_AFD) != 0) return -1;
    if (sk_phy_write(d, SK_PHY_MARV_AUNE_ADV, adv) != 0) return -1;
    if (sk_phy_write(d, SK_PHY_MARV_CTRL, ctrl) != 0) return -1;
    return sk_phy_write(d, SK_PHY_MARV_INT_MASK, SK_PHY_M_IS_AN_COMPL);
}
static int sk_mac_init(sk_dev_t *d) {
    /* sky2_mac_init (c:898-1034) */
    sk_w8(d, SK_GPHY_CTRL, SK_GPC_RST_SET);
    sk_w8(d, SK_GPHY_CTRL, SK_GPC_RST_CLR);
    sk_w8(d, SK_GMAC_CTRL, SK_GMC_RST_CLR);
    (void)sk_r8(d, SK_GMAC_IRQ_SRC);
    sk_w8(d, SK_GMAC_IRQ_MSK, SK_GMAC_DEF_MSK);
    if (sk_phy_init(d) != 0) return -1;
    sk_w16(d, SK_GMAC(0, SK_GM_TX_CTRL), SK_TX_COL_THR);                                   /* c:944 */
    sk_w16(d, SK_GMAC(0, SK_GM_RX_CTRL), SK_GMRX_UCF_ENA | SK_GMRX_CRC_DIS | SK_GMRX_MCF_ENA); /* c:947-948 */
    sk_w16(d, SK_GMAC(0, SK_GM_TX_FLOW_CTRL), 0xFFFF);                                     /* c:951 */
    sk_w16(d, SK_GMAC(0, SK_GM_TX_PARAM), (3u << 14) | (0xBu << 9) | (0x1Cu << 4) | 4u);     /* c:954-958 */
    sk_w16(d, SK_GMAC(0, SK_GM_SERIAL_MODE), (4u << 11) | SK_SMOD_VLAN_ENA | 0x1E);          /* c:961-971 */
    sk_set_addr(d, SK_GMAC(0, SK_GM_SRC_ADDR_2L), d->mac);
    sk_set_addr(d, SK_GMAC(0, SK_GM_SRC_ADDR_1L), d->mac);
    sk_w16(d, SK_GMAC(0, SK_GM_TX_IRQ_MSK), 0);
    sk_w16(d, SK_GMAC(0, SK_GM_RX_IRQ_MSK), 0);
    sk_w16(d, SK_GMAC(0, SK_GM_TR_IRQ_MSK), 0);
    sk_w32(d, SK_RX_GMF_CTRL_T, SK_GMF_RST_CLR);                                           /* c:985 */
    sk_w32(d, SK_RX_GMF_CTRL_T, SK_GMF_OPER_ON | SK_GMF_RX_F_FL_ON);                        /* c:986-991 */
    sk_w16(d, SK_RX_GMF_FL_MSK, (u16)SK_GMR_FS_ANY_ERR);                                   /* c:993-999 */
    sk_w16(d, SK_RX_GMF_FL_THR, 0xA + 1);                                                  /* c:1002-1007 */
    sk_w8(d, SK_TX_GMF_CTRL_T, (u8)SK_GMF_RST_CLR);                                        /* c:1010 */
    sk_w16(d, SK_TX_GMF_CTRL_T, SK_GMF_OPER_ON);                                           /* c:1011 */
    if (!(d->flags & SK_F_RAM_BUFFER)) {                                                   /* c:1014-1025 */
        sk_w16(d, SK_RX_GMF_UP_THR, 1024 / 8);
        sk_w16(d, SK_RX_GMF_LP_THR, 768 / 8);
    }
    sk_w32(d, SK_TX_GMF_CTRL_T, SK_TX_STFW_ENA);                                           /* sky2_set_tx_stfwd (c:879-896) */
    return 0;
}
static void sk_ramset(sk_dev_t *d, u32 q, u32 start, int space) {
    /* sky2_ramset (c:1037-1074); sizes in qwords */
    sk_w8(d, SK_RBADDR(q, SK_RB_CTRL), SK_RB_RST_CLR);
    sk_w32(d, SK_RBADDR(q, SK_RB_START), start);
    sk_w32(d, SK_RBADDR(q, SK_RB_END), start + (u32)space - 1);
    sk_w32(d, SK_RBADDR(q, SK_RB_WP), start);
    sk_w32(d, SK_RBADDR(q, SK_RB_RP), start);
    if (q == SK_Q_R1) {
        sk_w32(d, SK_RBADDR(q, SK_RB_RX_UTHP), (u32)(space - space / 4));
        sk_w32(d, SK_RBADDR(q, SK_RB_RX_LTHP), (u32)(space / 2));
        sk_w32(d, SK_RBADDR(q, SK_RB_RX_UTPP), (u32)(space - 1024));
        sk_w32(d, SK_RBADDR(q, SK_RB_RX_LTPP), (u32)(space / 4));
    } else {
        sk_w8(d, SK_RBADDR(q, SK_RB_CTRL), SK_RB_ENA_STFWD);
    }
    sk_w8(d, SK_RBADDR(q, SK_RB_CTRL), SK_RB_ENA_OP_MD);
}
static void sk_qset(sk_dev_t *d, u32 q) {
    /* sky2_qset (c:1079-1082) */
    sk_w32(d, SK_QADDR(q, SK_Q_CSR), SK_BMU_CLR_RESET);
    sk_w32(d, SK_QADDR(q, SK_Q_CSR), SK_BMU_OPER_INIT);
    sk_w32(d, SK_QADDR(q, SK_Q_CSR), SK_BMU_FIFO_OP_ON);
    sk_w16(d, SK_QADDR(q, SK_Q_WM), d->pcie ? SK_BMU_WM_PEX : SK_BMU_WM_DEFAULT);
}
static void sk_prefetch_init(sk_dev_t *d, u32 q, void *le, u16 last) {
    /* sky2_prefetch_init (c:1091-1098) */
    sk_w32(d, SK_PREF(q, SK_PREF_UNIT_CTRL), SK_PREF_RST_SET);
    sk_w32(d, SK_PREF(q, SK_PREF_UNIT_CTRL), SK_PREF_RST_CLR);
    sk_w32(d, SK_PREF(q, SK_PREF_UNIT_ADDR_HI), 0);
    sk_w32(d, SK_PREF(q, SK_PREF_UNIT_ADDR_LO), (u32)(uintptr_t)le);
    sk_w16(d, SK_PREF(q, SK_PREF_UNIT_LAST_IDX), last);
    sk_w32(d, SK_PREF(q, SK_PREF_UNIT_CTRL), SK_PREF_OP_ON);
    (void)sk_r32(d, SK_PREF(q, SK_PREF_UNIT_CTRL));
}
static void sk_put_idx(sk_dev_t *d, u32 q, u16 put) {
    /* sky2_put_idx (c:1126-1131) */
    __asm__ volatile("sfence" ::: "memory");
    sk_w16(d, SK_PREF(q, SK_PREF_UNIT_PUT_IDX), put);
}
static sk_le_t *sk_rx_next(sk_dev_t *d) {
    sk_le_t *le = &d->rx_le[d->rx_put];
    d->rx_put = (u16)((d->rx_put + 1) & (SK_RX_LE_SIZE - 1));
    le->ctrl = 0;
    return le;
}
/* one linear buffer for a frame: address LE + packet LE (c:1177-1204) */
static void sk_rx_submit(sk_dev_t *d, u8 *buf) {
    sk_le_t *le = sk_rx_next(d);
    le->addr = 0;
    le->length = 0;
    le->opcode = SK_OP_ADDR64 | SK_HW_OWNER;
    le = sk_rx_next(d);
    le->addr = (u32)(uintptr_t)buf;
    le->length = SK_RX_DATA_SIZE;
    le->opcode = SK_OP_PACKET | SK_HW_OWNER;
}
static int sk_rx_start(sk_dev_t *d) {
    /* sky2_rx_start (c:1518-1591) */
    d->rx_put = d->rx_next = 0;
    sk_qset(d, SK_Q_R1);
    sk_prefetch_init(d, SK_Q_R1, d->rx_le, SK_RX_LE_SIZE - 1);
    for (int i = 0; i < SK_RX_MAX_PENDING / 2; i++) sk_rx_submit(d, d->rx_buf[i]);
    /* truncation threshold just above the frame size (c:1142-1151) */
    sk_w16(d, SK_RX_GMF_TR_THR, (u16)((1528 - 8) / 4));
    sk_w32(d, SK_RX_GMF_CTRL_T, sk_r32(d, SK_RX_GMF_CTRL_T) | SK_RX_TRUNC_ON);
    sk_put_idx(d, SK_Q_R1, d->rx_put);                                     /* c:1568 */
    return 0;
}

/* =====================================================================
 * Interrupt routing (WP-09a bus layer); ISR of c:3055-3072
 * ===================================================================== */
static void sk_link_event(sk_dev_t *d);
static void sk_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    sk_dev_t *d = (sk_dev_t *)ctx;
    if (!d || !d->up) return;
    u32 status = sk_r32(d, SK_B0_Y2_SP_ISRC2);      /* reading masks the interrupts */
    if (status == 0 || status == 0xFFFFFFFFu) {
        sk_w32(d, SK_B0_Y2_SP_ICR, 2);
        return;
    }
    if (status & SK_Y2_IS_IRQ_PHY1) { sk_link_event(d); d->irq_other++; }
    else if (status & SK_Y2_IS_STAT_BMU) d->irq_rx++;
    else d->irq_other++;
    if (!(status & SK_Y2_IS_STAT_BMU)) (void)sk_r32(d, SK_B0_Y2_SP_LISR);   /* re-enable; STAT_BMU is re-enabled by recv() */
}
static void sk_irq_enable(sk_dev_t *d) {
    /* sky2_hw_up: Y2_IS_BASE | Y2_IS_PORT_1 (c:1727-1730, 1764-1766) */
    d->intr_mask = SK_Y2_IS_HW_ERR | SK_Y2_IS_STAT_BMU | SK_Y2_IS_IRQ_PHY1 | SK_Y2_IS_IRQ_MAC1 |
                   SK_Y2_IS_CHK_TXA1 | SK_Y2_IS_CHK_RX1;
    sk_w32(d, SK_B0_IMSK, d->irq_mode ? d->intr_mask : 0);
    (void)sk_r32(d, SK_B0_IMSK);
}
/* link state from the PHY (sky2_phy_intr c:2298-2336, sky2_link_up/down c:2173-2225) */
static void sk_link_event(sk_dev_t *d) {
    u16 istat = 0, pst = 0;
    if (sk_phy_read(d, SK_PHY_MARV_INT_STAT, &istat) != 0) return;
    if (sk_phy_read(d, SK_PHY_MARV_PHY_STAT, &pst) != 0) return;
    int up = (istat & SK_PHY_M_IS_LST_CHANGE) ? ((pst & SK_PHY_M_PS_LINK_UP) ? 1 : 0) : d->link_up;
    if (up && !d->link_up) {
        /* sky2_link_up: IPG, RX/TX enable, PHY interrupts, LED */
        u32 sm = SK_GMAC(0, SK_GM_SERIAL_MODE);
        sk_w16(d, sm, (u16)((sk_r16(d, sm) & ~SK_SMOD_IPG_MSK) | ((pst & SK_PHY_M_PS_SPEED_100) ? 0x18 : 0x1E)));
        sk_w16(d, SK_GMAC(0, SK_GM_GP_CTRL), (u16)(sk_r16(d, SK_GMAC(0, SK_GM_GP_CTRL)) | SK_GMR_RX_ENA | SK_GMR_TX_ENA));
        sk_phy_write(d, SK_PHY_MARV_INT_MASK, SK_PHY_M_DEF_MSK);
        sk_w8(d, SK_LNK_LED_REG, SK_LINKLED_ON | SK_LINKLED_BLINK_OFF | SK_LINKLED_LINKSYNC_OFF);
        d->link_up = 1;
    } else if (!up && d->link_up) {
        sk_phy_write(d, SK_PHY_MARV_INT_MASK, 0);
        sk_w16(d, SK_GMAC(0, SK_GM_GP_CTRL), (u16)(sk_r16(d, SK_GMAC(0, SK_GM_GP_CTRL)) & ~(SK_GMR_RX_ENA | SK_GMR_TX_ENA)));
        sk_w8(d, SK_LNK_LED_REG, SK_LINKLED_OFF);
        d->link_up = 0;
    }
}

/* =====================================================================
 * Framework operations
 * ===================================================================== */
static int sk_ops_send(driver_nic_device_t *ndev, const void *buf, int len);
static int sk_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen);
static int sk_ops_link(driver_nic_device_t *ndev);
static int sk_ops_mac(driver_nic_device_t *ndev, u8 mac[6]);
static int sk_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]);

static const driver_nic_ops_t sk_nic_ops = {
    .send        = sk_ops_send,
    .recv        = sk_ops_recv,
    .link_status = sk_ops_link,
    .get_mac     = sk_ops_mac,
    .set_mac     = sk_ops_set_mac,
};
static int sk_get_queue_info(driver_nic_device_t *ndev, nic_queue_info_t *out) {
    (void)ndev;
    if (!out || !g_sk.up) return -1;
    out->num_tx_queues = 1;
    out->num_rx_queues = 1;
    out->num_msix_vectors = g_sk.num_msix_vectors;
    out->rss_enabled = 0;                              /* single RX queue per port: see the capability notes */
    out->rss_table_size = 0;
    out->rss_key_len = 0;
    out->rss_type = 0;
    out->queue_rx[0] = g_sk.rx_packets;
    out->queue_tx[0] = g_sk.tx_packets;
    for (int q = 1; q < NIC_MAX_QUEUES; q++) { out->queue_rx[q] = 0; out->queue_tx[q] = 0; }
    return 0;
}
static int sk_get_irq_info(driver_nic_device_t *ndev, nic_irq_info_t *out) {
    (void)ndev;
    if (!out || !g_sk.up) return -1;
    wp11c_irq_info(g_sk.irq_mode, g_sk.irq_vector, out);
    return 0;
}
static const driver_nic_ops_ext_t g_sk_ext_ops = {
    .get_queue_info = sk_get_queue_info,
    .get_irq_info   = sk_get_irq_info,
};

static int sk_setup(sk_dev_t *d, u8 bus, u8 dev, u8 func) {
    memset(d, 0, sizeof(*d));
    d->bus = bus; d->dev = dev; d->func = func;
    d->mmio = wp11c_map_bar0(bus, dev, func);
    if (!d->mmio) return -1;
    wp11c_pci_enable(bus, dev, func);
    /* sky2_init (c:3122-3228): clocks, chip id/rev, per-chip flags */
    sk_w32(d, SK_CFG(SK_PCI_DEV_REG3), 0);
    sk_w8(d, SK_B0_CTST, SK_CS_RST_CLR);
    d->chip_id = sk_r8(d, SK_B2_CHIP_ID);
    d->chip_rev = (u8)((sk_r8(d, SK_B2_MAC_CFG) & SK_CFG_CHIP_R_MSK) >> 4);
    switch (d->chip_id) {
    case SK_CHIP_XL:
        d->flags = SK_F_GIGABIT | SK_F_NEWER_PHY;
        if (d->chip_rev < 2) d->flags |= SK_F_RSS_BROKEN;
        d->hw_mhz = 156; break;
    case SK_CHIP_EC_U:
        d->flags = SK_F_GIGABIT | SK_F_NEWER_PHY | SK_F_ADV_POWER_CTL; d->hw_mhz = 125; break;
    case SK_CHIP_EX:
        d->flags = SK_F_GIGABIT | SK_F_NEWER_PHY | SK_F_NEW_LE | SK_F_ADV_POWER_CTL | SK_F_RSS_CHKSUM;
        if (d->chip_rev != 2) d->flags |= SK_F_AUTO_TX_SUM;
        d->hw_mhz = 125; break;
    case SK_CHIP_EC:
        if (d->chip_rev == 0) return -2;                   /* EC A1: unsupported (c:3161-3164) */
        d->flags = SK_F_GIGABIT | SK_F_RSS_BROKEN;
        d->hw_mhz = 125; break;
    case SK_CHIP_FE:
        d->flags = SK_F_RSS_BROKEN; d->hw_mhz = 100; break;
    case SK_CHIP_FE_P:
        d->flags = SK_F_NEWER_PHY | SK_F_NEW_LE | SK_F_AUTO_TX_SUM | SK_F_ADV_POWER_CTL;
        if (d->chip_rev == 0) d->flags |= SK_F_VLAN_BROKEN | SK_F_RSS_CHKSUM;
        d->hw_mhz = 50; break;
    case SK_CHIP_SUPR:
        d->flags = SK_F_GIGABIT | SK_F_NEWER_PHY | SK_F_NEW_LE | SK_F_AUTO_TX_SUM | SK_F_ADV_POWER_CTL;
        if (d->chip_rev == 0) d->flags |= SK_F_RSS_CHKSUM;
        d->hw_mhz = 125; break;
    case SK_CHIP_UL_2:
        d->flags = SK_F_GIGABIT | SK_F_ADV_POWER_CTL; d->hw_mhz = 125; break;
    case SK_CHIP_OPT: case SK_CHIP_PRM: case SK_CHIP_OP_2:
        d->flags = SK_F_GIGABIT | SK_F_NEW_LE | SK_F_ADV_POWER_CTL; d->hw_mhz = 125; break;
    default: return -2;
    }
    u8 pmd = sk_r8(d, SK_B2_PMD_TYP);
    if (pmd == 'L' || pmd == 'S' || pmd == 'P') d->flags |= SK_F_FIBRE_PHY;
    if (sk_r8(d, SK_B2_E_0) != 0) d->flags |= SK_F_RAM_BUFFER;
    d->ram_size = sk_r8(d, SK_B2_E_0) * 4096;
    /* PCIe: a PCI-Express capability (id 0x10) in the config capability list (c:4856-4871) */
    d->pcie = 0;
    for (u32 cap = driver_pci_read_config(bus, dev, func, 0x34) & 0xFF; cap && cap < 0x100 && !d->pcie; cap = (u32)((driver_pci_read_config(bus, dev, func, cap & ~3u) >> 8) & 0xFF)) {
        u32 hdr = driver_pci_read_config(bus, dev, func, cap & ~3u);
        if ((hdr & 0xFF) == 0x10) d->pcie = 1;
    }
    /* station address from the BIOS/init block (c:4671-4680, sky2_phy_init etc.) */
    for (int i = 0; i < 6; i++) d->mac[i] = sk_r8(d, SK_B2_MAC_1(0) + i);
    if ((d->mac[0] | d->mac[1] | d->mac[2] | d->mac[3] | d->mac[4] | d->mac[5]) == 0) {
        d->mac[0] = 0x02; d->mac[1] = 0x00; d->mac[2] = 0x5C; d->mac[3] = bus; d->mac[4] = dev; d->mac[5] = func;
    }
    wp11c_irq_setup(bus, dev, func, sk_irq_handler, d, "sky2", &d->irq_mode, &d->irq_vector, &d->num_msix_vectors);

    drv_net_dma_init(&d->dma);
    d->rx_le = (sk_le_t *)drv_net_dma_pages(&d->dma, SK_RX_LE_SIZE * 8 / 4096);      /* 2 pages */
    d->tx_le = (sk_le_t *)drv_net_dma_pages(&d->dma, 1);
    d->st_le = (sk_st_le_t *)drv_net_dma_pages(&d->dma, SK_ST_LE_SIZE * 8 / 4096);   /* 4 pages */
    d->rx_buf = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * SK_RX_LE_SIZE);
    d->tx_buf = (u8 **)drv_net_dma_alloc(&d->dma, sizeof(u8 *) * SK_TX_RING_SIZE);
    if (!d->rx_le || !d->tx_le || !d->st_le || !d->rx_buf || !d->tx_buf) return -3;
    for (int i = 0; i < SK_RX_LE_SIZE; i++) d->rx_buf[i] = NULL;
    for (int i = 0; i < SK_RX_MAX_PENDING / 2; i++) {
        d->rx_buf[i] = (u8 *)drv_net_dma_alloc(&d->dma, SK_RX_DATA_SIZE + 8);
        if (!d->rx_buf[i]) return -3;
    }
    for (int i = 0; i < SK_TX_RING_SIZE; i++) {
        d->tx_buf[i] = (u8 *)drv_net_dma_alloc(&d->dma, SK_RX_DATA_SIZE + 8);
        if (!d->tx_buf[i]) return -3;
    }
    memset(d->rx_le, 0, SK_RX_LE_SIZE * 8);
    memset(d->tx_le, 0, SK_TX_RING_SIZE * 8);
    memset(d->st_le, 0, SK_ST_LE_SIZE * 8);
    sk_reset(d);
    /* sky2_hw_up (c:1648-1710): transmit setup, MAC, RAM split, queues, RX */
    d->tx_prod = d->tx_cons = 0;
    d->tx_le[0].addr = 0;
    d->tx_le[0].opcode = SK_OP_ADDR64 | SK_HW_OWNER;
    if (sk_mac_init(d) != 0) return -4;
    int rx_space = (d->ram_size < 16384) ? d->ram_size / 2 : (8192 + (2 * (d->ram_size - 16384)) / 3);
    sk_ramset(d, SK_Q_R1, 0, rx_space / 8);
    sk_ramset(d, SK_Q_XA1, (u32)(rx_space / 8), (d->ram_size - rx_space) / 8);
    sk_qset(d, SK_Q_XA1);
    sk_prefetch_init(d, SK_Q_XA1, d->tx_le, SK_TX_RING_SIZE - 1);
    if (sk_rx_start(d) != 0) return -4;
    d->up = 1;
    sk_irq_enable(d);
    return 0;
}

int sky2_init(driver_pci_dev_t *pdev) {
    if (g_sk.up) return 0;
    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 r = driver_pci_read_config(bus, dev, func, 0x00);
        int known = 0;
        for (unsigned i = 0; i < sizeof(sky2_ids) / sizeof(sky2_ids[0]); i++)
            if ((u16)(r & 0xFFFF) == sky2_ids[i].vid && (u16)(r >> 16) == sky2_ids[i].did) { known = 1; break; }
        if (!known) return -1;
    } else {
        /* several vendors share the table: scan each vendor/device pair */
        int found = 0;
        for (unsigned i = 0; i < sizeof(sky2_ids) / sizeof(sky2_ids[0]) && !found; i++) {
            u16 one = sky2_ids[i].did;
            if (wp11c_find(sky2_ids[i].vid, &one, 1, &bus, &dev, &func) == 0) found = 1;
        }
        if (!found) return -1;
    }
    int rc = sk_setup(&g_sk, bus, dev, func);
    if (rc != 0) {
        if (rc == -3 && g_sk.dma.over4g) screen_console_puts(l0_tr_("net_sky2_dma_memory_above_gib_refused"));
        else screen_console_puts(l0_tr_("net_sky2_init_failed"));
        return -1;
    }
    return wp11c_register("sky2", NIC_TYPE_SKY2, g_sk.mac, bus, dev, func,
                          driver_pci_read_config(bus, dev, func, 0x00) & 0xFFFF,
                          (u16)(driver_pci_read_config(bus, dev, func, 0x00) >> 16),
                          &g_sk, &sk_nic_ops, &g_sk_ext_ops, "net_sky2_at", g_sk.irq_mode) >= 0 ? 0 : -1;
}

static int sk_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    sk_dev_t *d = &g_sk;
    if (!d->up || !buf || len <= 0 || len > SK_RX_DATA_SIZE) return -1;
    u16 done = (u16)(d->st_tx_done);
    if (done < SK_TX_RING_SIZE) d->tx_cons = done;
    u16 slot = (u16)((d->tx_prod + 1) & (SK_TX_RING_SIZE - 1));       /* one LE for the frame (c:1928-1932) */
    if (slot == d->tx_cons) { d->tx_errors++; return -1; }
    u8 *dma = d->tx_buf[slot];
    memcpy(dma, buf, (usize)len);
    sk_le_t *le = &d->tx_le[slot];
    le->addr = (u32)(uintptr_t)dma;
    le->length = (u16)len;
    le->ctrl = SK_CTRL_EOP;
    le->opcode = SK_OP_PACKET | SK_HW_OWNER;
    d->tx_prod = slot;
    sk_put_idx(d, SK_Q_XA1, d->tx_prod);                             /* doorbell (c:1973) */
    for (int spin = 0; spin < 20000; spin++) {
        if (d->st_tx_done == d->tx_prod || (d->st_tx_done & (SK_TX_RING_SIZE - 1)) == d->tx_prod) {
            d->tx_cons = d->tx_prod;
            d->tx_packets++;
            return len;
        }
        sk_delay_us(10);
    }
    d->tx_errors++;
    return -1;
}
static int sk_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    sk_dev_t *d = &g_sk;
    if (!d->up || !buf) return -1;
    int len = 0;
    for (int work = 0; work < 64 && len == 0; work++) {
        volatile sk_st_le_t *le = (volatile sk_st_le_t *)&d->st_le[d->st_idx];
        if (!(le->opcode & SK_HW_OWNER)) break;
        u32 status = le->status;
        u8 opcode = le->opcode;
        le->opcode = 0;
        d->st_idx = (u16)((d->st_idx + 1) & (SK_ST_LE_SIZE - 1));
        if (opcode == (SK_OP_RXSTAT | SK_HW_OWNER)) {
            u16 wire = (u16)((status & SK_GMR_FS_LEN) >> 16);
            u8 *data = d->rx_buf[d->rx_next];
            if ((status & SK_GMR_FS_ANY_ERR) || !(status & SK_GMR_FS_RX_OK) || wire > SK_RX_DATA_SIZE || data == NULL) {
                d->rx_dropped++;
            } else {
                len = wire;
                if (len > maxlen) len = maxlen;
                memcpy(buf, data, (usize)len);
                d->rx_packets++;
            }
            /* the buffer goes back to the NIC (c:2603) */
            sk_rx_submit(d, data);
            d->rx_next = (u16)((d->rx_next + 1) & (SK_RX_LE_SIZE - 1));
        } else if (opcode == (SK_OP_TXINDEXLE | SK_HW_OWNER)) {
            d->st_tx_done = (u16)(status & 0xFFF);                   /* single port: done index (c:2779-2786) */
        }
    }
    /* ack the status BMU and post the RX producer (c:2795-2799) */
    sk_w32(d, SK_STAT_CTRL, SK_SC_STAT_CLR_IRQ);
    sk_put_idx(d, SK_Q_R1, d->rx_put);
    if (d->irq_mode) (void)sk_r32(d, SK_B0_Y2_SP_LISR);
    return len;
}
static int sk_ops_link(driver_nic_device_t *ndev) {
    (void)ndev;
    sk_dev_t *d = &g_sk;
    if (!d->up) return -1;
    u16 pst = 0;
    if (sk_phy_read(d, SK_PHY_MARV_PHY_STAT, &pst) != 0) return -1;
    d->link_up = (pst & SK_PHY_M_PS_LINK_UP) ? 1 : 0;
    if (d->link_up && !(sk_r16(d, SK_GMAC(0, SK_GM_GP_CTRL)) & SK_GMR_RX_ENA)) sk_link_event(d);
    return d->link_up;
}
static int sk_ops_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    (void)ndev;
    if (!mac) return -1;
    for (int k = 0; k < 6; k++) mac[k] = g_sk.mac[k];
    return 0;
}
static int sk_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]) {
    (void)ndev;
    sk_dev_t *d = &g_sk;
    u32 o = (u32)mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5];
    if (!mac || !d->up || o == 0 || (mac[0] & 1)) return -1;
    for (int i = 0; i < 6; i++) sk_w8(d, SK_B2_MAC_1(0) + i, mac[i]);          /* c:3821-3824 */
    sk_set_addr(d, SK_GMAC(0, SK_GM_SRC_ADDR_2L), mac);
    sk_set_addr(d, SK_GMAC(0, SK_GM_SRC_ADDR_1L), mac);
    for (int i = 0; i < 6; i++) if (sk_r8(d, SK_B2_MAC_1(0) + i) != mac[i]) return -1;
    for (int i = 0; i < 6; i++) d->mac[i] = mac[i];
    return 0;
}

/* ---- file-local driver identity, collected by the framework ---- */
static int nic_probe_sky2(void) { return sky2_init(NULL); }
static const nic_drv_ops_t g_nic_probe_sky2 = { nic_probe_sky2 };
OC_DRIVER_DECL("nic", "sky2", &g_nic_probe_sky2, "Marvell Yukon-2 88E80xx/88EC0xx (sky2)");
