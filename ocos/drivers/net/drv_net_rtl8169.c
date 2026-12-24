/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10b + WP-11b-realtek-wired-nic
 * File: drivers/net/drv_net_rtl8169.c
 * Purpose: Realtek C+ descriptor-ring family driver.  One shared core
 *          serves four sub-families, each with its own probe / record:
 *
 *   rtl8168  RTL8169/8110 (PCI), RTL8168/8111 B ~ FP, RTL8117 (PCIe)
 *   rtl8125  RTL8125A/B/BP/D 2.5GbE
 *   rtl8126  RTL8126A 5GbE                                  (WP-11b)
 *   rtl810x  RTL810x Fast Ethernet (8100E/8101E/8102E/8103E/
 *            8105E/8106E/8107E/8401/8402/8411)
 *
 * PROGRAMMING MODEL (common to every member of the family)
 *   - Register window: the first mapped memory BAR; the I/O BAR is used only
 *     when no memory BAR is mapped.  RTL8125/8126 registers reach 0x4700
 *     (RSS table), so those two need the memory BAR.
 *   - Descriptor rings: 16-byte TX descriptors {opts1, opts2, addr64}.
 *     RX descriptors are 16 bytes, or 32 bytes on chips that write an RSS
 *     hash into the descriptor (8168H, 8125B).  The chip is told through
 *     CPlusCmd / RxConfig which layout to use.
 *   - Interrupts: INTx on the early revisions, MSI from RTL8168C on, MSI-X
 *     when the device advertises it.  Everything is requested through the
 *     WP-09a bus interface (bus_pci.h).
 *   - Multi-queue + RSS on RTL8168H and RTL8125B/BP/D, RTL8126A: four RX
 *     queues.  TX stays on one ring (see the note at driver_nic_rtl8169_send).
 *     Revisions with one RX ring in silicon report that honestly.
 *
 * BASIS.  Register offsets, bit encodings and init sequences come from the
 * sources recorded in
 * docs/reports/WP-11b-realtek-wired-nic-驱动官方手册与B级依据查证记录.md.
 * Short forms used in the comments:
 *   [8169 DS]   RTL8169 datasheet Rev. 1.21 (A grade, section numbers)
 *   [8111B DS]  RTL8111B/RTL8168B Registers Datasheet Rev. 1.0 (A grade)
 *   [r8169]     Linux v6.12 drivers/net/ethernet/realtek/r8169_main.c
 *               (B grade, line numbers of that file)
 *   [r8125]     Realtek vendor r8125 v9.015.00 (B grade, file:line)
 *   [r8126]     Realtek vendor r8126 v10.018.00 (B grade, file:line)
 *   [r8168]     Realtek vendor r8168 v8.055.00 (B grade, file:line)
 *
 * LICENSE ISOLATION.  No code was copied from the GPL sources above.  Only
 * the register-level facts (offsets, bit positions, programming order) were
 * taken from them; the implementation is written from those facts.  The
 * per-chip PHY tuning tables and PHY-MCU patch firmware carried by those
 * drivers are NOT used here (see KNOWN_ISSUES.md, WP-11b section).
 *
 * VERIFICATION.  QEMU has no model for any chip handled by this file, so
 * nothing below can be exercised in an emulator: it is source-reviewed
 * against the references and marked "真机待验" (pending real hardware).
 *
 * FRAME OFFLOADS (WP-11b-fix1, KI-WP11B-13; contract svc_net_offload.h).
 *   Descriptor commands, one frame per descriptor:
 *     - 802.1Q tag insertion:  opts2 bit 17 TAGC + VLAN_TAG 15:0 [8169 DS 9.1]
 *     - receive de-tagging:    C+CR bit 6 RxVLAN, reported by TAVA (opts2
 *                              bit 16) + VLAN_TAG in the receive status
 *                              descriptor [8169 DS 6.24, 9.2]
 *     - transmit checksum:     v0 (8169, 8110S..SC, 8168B, 810x before 8102E)
 *                              opts1 bits 18 IPCS / 17 UDPCS / 16 TCPCS
 *                              [8169 DS 9.1];
 *                              v2 (8102E, 8168C and later) opts2 bit 29
 *                              IPv4 CS / 30 TCP CS / 31 UDP CS + the transport
 *                              header offset at bits 18..27 [r8169:509-524,
 *                              4321-4343] (B grade: no A-grade manual covers
 *                              this layout)
 *     - segmentation (TSO):    v0: opts1 bit 27 LGSEN + MSS 26:16 [8169 DS
 *                              9.1]; v2: opts1 bit 26 "giant send IPv4" +
 *                              transport offset 18..24, MSS in opts2 18..28
 *                              [r8169:4298-4317] (B grade)
 *     - LRO: none - no chip of this family coalesces received segments in
 *       silicon (the references implement none; receive checksumming is the
 *       only receive offload).
 *     - VID filter: no register exists for it in the manuals; the filter is
 *       applied by the stack (svc_net_offload_vlan_filter_*).
 *   The transmit requests are gated by rtl_ops_set_offload; when a bit is
 *   not switched on the descriptor carries no command and the stack
 *   computes everything in software - the frame on the wire is identical.
 *   Receive de-tagging and the receive checksum verdict have no switch
 *   short of a chip reset: they are reported as in force exactly as the
 *   C+CR read-back shows them.
 */
#include "drv_net_api.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_pmm.h"
#include "bus_pci.h"        /* WP-09a contract: find/BAR/enable/MSI/MSI-X/INTx */

#include <stdint.h>
#include "drv_framework.h"
#include "core_lib_i18n.h"   /* l0_tr_() */

/* ================================================================== */
/* Chip versions.  The numbers are the ones the mainline r8169 driver  */
/* uses for the same silicon (RTL_GIGA_MAC_VER_* in r8169_main.c), so a  */
/* XID match means the same chip on both drivers.  71/72 are chips the   */
/* mainline driver does not handle; only the vendor r8125 driver does.  */
/* ================================================================== */
enum {
    RTLV_NONE = 0,
    /* PCI devices */
    RTLV_8169S = 2, RTLV_8110S, RTLV_8169SB, RTLV_8169SC_A, RTLV_8169SC_B,   /* 2..6 */
    /* PCI-e devices */
    RTLV_8102E_A, RTLV_8102E_B, RTLV_8102E_3103E, RTLV_8101E,               /* 7..10 */
    RTLV_8168B_A = 11, RTLV_8401 = 14, RTLV_8168B_B = 17,
    RTLV_8168CP_A = 18, RTLV_8168C_A, RTLV_8168C_B, RTLV_8168C_C, RTLV_8168C_D,
    RTLV_8168CP_B, RTLV_8168CP_C,                                           /* 18..24 */
    RTLV_8168D_A = 25, RTLV_8168D_B, RTLV_8168DP_A = 28, RTLV_8105E_A,
    RTLV_8105E_B, RTLV_8168DP_B,                                            /* 25..31 */
    RTLV_8168E_A = 32, RTLV_8168E_B, RTLV_8168EVL, RTLV_8168F_A, RTLV_8168F_B,
    RTLV_8402, RTLV_8411, RTLV_8106E,                                       /* 32..39 */
    RTLV_8168G = 40, RTLV_8168GU = 42, RTLV_8106EUS = 43, RTLV_8411B = 44,
    RTLV_8168H = 46, RTLV_8107E = 48, RTLV_8168EP = 51, RTLV_8168FP = 52,
    RTLV_8117 = 53,
    RTLV_8125A = 61, RTLV_8125B = 63, RTLV_8126A = 65, RTLV_8126A_B = 66,
    RTLV_8125BP = 71, RTLV_8125D = 72,      /* vendor r8125 only (no A-grade manual) */
};
typedef u8 rtl8169_ver_t;

/* XID match table [r8169:2231-2335].  First match wins, so the order is the
 * mainline order; entries the mainline driver deliberately left disabled
 * (revisions that never shipped) stay disabled here too.  The four vendor
 * r8125 XIDs and XID 0x640 are appended after the mainline ones, so every
 * mainline decision still wins. */
typedef struct {
    u16 mask, val;
    rtl8169_ver_t ver;
    const char *name;
} rtl8169_xid_t;

static const rtl8169_xid_t g_rtl8169_xid_tbl[] = {
    { 0x7cf, 0x64a, RTLV_8126A_B,  "RTL8126A" },
    { 0x7cf, 0x649, RTLV_8126A,    "RTL8126A" },
    { 0x7cf, 0x641, RTLV_8125B,    "RTL8125B" },
    { 0x7cf, 0x609, RTLV_8125A,    "RTL8125A" },
    { 0x7cf, 0x54b, RTLV_8117,     "RTL8168fp/RTL8117" },
    { 0x7cf, 0x54a, RTLV_8168FP,   "RTL8168fp/RTL8117" },
    { 0x7cf, 0x502, RTLV_8168EP,   "RTL8168ep/8111ep" },
    { 0x7cf, 0x541, RTLV_8168H,    "RTL8168h/8111h" },
    { 0x7cf, 0x6c0, RTLV_8168H,    "RTL8168h/8111h" },
    { 0x7cf, 0x5c8, RTLV_8411B,    "RTL8411b" },
    { 0x7cf, 0x509, RTLV_8168GU,  "RTL8168gu/8111gu" },
    { 0x7cf, 0x4c0, RTLV_8168G,    "RTL8168g/8111g" },
    { 0x7c8, 0x488, RTLV_8411,     "RTL8411" },
    { 0x7cf, 0x481, RTLV_8168F_B,  "RTL8168f/8111f" },
    { 0x7cf, 0x480, RTLV_8168F_A,  "RTL8168f/8111f" },
    { 0x7c8, 0x2c8, RTLV_8168EVL,  "RTL8168evl/8111evl" },
    { 0x7cf, 0x2c1, RTLV_8168E_A,  "RTL8168e/8111e" },
    { 0x7c8, 0x2c0, RTLV_8168E_B,  "RTL8168e/8111e" },
    { 0x7cf, 0x281, RTLV_8168D_A,  "RTL8168d/8111d" },
    { 0x7c8, 0x280, RTLV_8168D_B,  "RTL8168d/8111d" },
    { 0x7cf, 0x28a, RTLV_8168DP_A, "RTL8168dp/8111dp" },
    { 0x7cf, 0x28b, RTLV_8168DP_B, "RTL8168dp/8111dp" },
    /* 8168CP: the two later revisions were swapped against the mainline
     * table until WP-11b-fix1 (the compliance check compares every entry
     * with r8169_main.c): 0x3c9 is VER_23 = rtl_hw_start_8168cp_2, the
     * second 0x3c8 is VER_24 = rtl_hw_start_8168cp_3 [r8169:2299-2300,
     * 3838-3839]. */
    { 0x7cf, 0x3c9, RTLV_8168CP_B, "RTL8168cp/8111cp" },
    { 0x7cf, 0x3c8, RTLV_8168CP_A, "RTL8168cp/8111cp" },
    { 0x7c8, 0x3c8, RTLV_8168CP_C, "RTL8168cp/8111cp" },
    { 0x7cf, 0x3c0, RTLV_8168C_A,  "RTL8168c/8111c" },
    { 0x7cf, 0x3c2, RTLV_8168C_B,  "RTL8168c/8111c" },
    { 0x7cf, 0x3c3, RTLV_8168C_C,  "RTL8168c/8111c" },
    { 0x7c8, 0x3c0, RTLV_8168C_D,  "RTL8168c/8111c" },
    { 0x7c8, 0x380, RTLV_8168B_B,  "RTL8168b/8111b" },
    { 0x7c8, 0x448, RTLV_8106E,    "RTL8106e" },
    { 0x7c8, 0x440, RTLV_8402,     "RTL8402" },
    { 0x7cf, 0x409, RTLV_8105E_A,  "RTL8105e" },
    { 0x7c8, 0x408, RTLV_8105E_B,  "RTL8105e" },
    { 0x7cf, 0x349, RTLV_8102E_B,  "RTL8102e" },
    { 0x7cf, 0x249, RTLV_8102E_B,  "RTL8102e" },
    { 0x7cf, 0x348, RTLV_8102E_A,  "RTL8102e" },
    { 0x7cf, 0x248, RTLV_8102E_A,  "RTL8102e" },
    { 0x7cf, 0x240, RTLV_8401,     "RTL8401" },
    { 0x7c8, 0x348, RTLV_8102E_3103E, "RTL8102e/RTL8103e" },
    { 0x7c8, 0x248, RTLV_8102E_3103E, "RTL8102e/RTL8103e" },
    { 0x7c8, 0x340, RTLV_8101E,    "RTL8101e/RTL8100e" },
    { 0xfc8, 0x980, RTLV_8169SC_B, "RTL8169sc/8110sc" },
    { 0xfc8, 0x180, RTLV_8169SC_A, "RTL8169sc/8110sc" },
    { 0xfc8, 0x100, RTLV_8169SB,   "RTL8169sb/8110sb" },
    { 0xfc8, 0x040, RTLV_8110S,    "RTL8110s" },
    { 0xfc8, 0x008, RTLV_8169S,    "RTL8169s" },
    /* Vendor r8125 only [r8125 r8125_n.c:7524-7569].  XID 0x640 is the
     * first 8125B revision (CFG_METHOD_4); 0x680/0x681 is RTL8125BP and
     * 0x688/0x689 is RTL8125D. */
    { 0x7cf, 0x640, RTLV_8125B,    "RTL8125B" },
    { 0x7cf, 0x680, RTLV_8125BP,   "RTL8125BP" },
    { 0x7cf, 0x681, RTLV_8125BP,   "RTL8125BP" },
    { 0x7cf, 0x688, RTLV_8125D,    "RTL8125D" },
    { 0x7cf, 0x689, RTLV_8125D,    "RTL8125D" },
};

/* ================================================================== */
/* Register offsets.  [8169 DS] register map (text lines 736-806) and    */
/* [8111B DS] map (lines 308-372) for everything up to 0xEC; the later  */
/* blocks are B grade with the source given per block.                    */
/* ================================================================== */
#define R8169_LED_CTRL      0x18
#define R8169_MAC0          0x00   /* station address, 6 bytes [8169 DS register map 5.x, text lines 736-806] */
#define R8169_MAR0          0x08   /* multicast hash, 64 bits, 4-byte write only */
#define R8169_DTCCR         0x10   /* dump tally counters, 64-bit [8169 DS 6.1] */
#define R8169_CNT_ADDR_HI   0x14
#define R8169_TXADDR_LO     0x20   /* TxDescStartAddrLow, 64-bit, 256-byte aligned */
#define R8169_TXADDR_HI     0x24
#define R8169_TXHADDR_LO    0x28   /* TxHDescStartAddrLow (high-priority ring) [r8169:180] */
#define R8169_TXHADDR_HI    0x2C
#define R8169_INT_CFG0      0x34   /* 8125: INT_CFG0 [r8169:336] */
#define R8169_INT_CFG1      0x7A   /* 8125: INT_CFG1 [r8169:341] */
#define R8169_CHIPCMD       0x37   /* CR [8169 DS 6.4; 8111B DS 2.3] */
#define R8169_TXPOLL        0x38   /* TPPoll [8169 DS 6.5]; 8125: IntrMask_8125 (32-bit) [r8169:339] */
#define R8169_IMR           0x3C   /* IMR [8169 DS 6.6; 8111B DS 2.5]; 8125: IntrStatus_8125 (32-bit) [r8169:340] */
#define R8169_ISR           0x3E   /* ISR [8169 DS 6.7; 8111B DS 2.6] */
#define R8169_TXCONFIG      0x40   /* TCR [8169 DS 6.8; 8111B DS 2.7] */
#define R8169_RXCONFIG      0x44   /* RCR [8169 DS 6.9; 8111B DS 2.8] */
#define R8169_CFG9346       0x50   /* 9346CR [8169 DS 6.10; 8111B DS 2.9] */
#define R8169_CONFIG0       0x51
#define R8169_CONFIG1       0x52
#define R8169_CONFIG2       0x53
#define R8169_CONFIG3       0x54
#define R8169_CONFIG4       0x55
#define R8169_CONFIG5       0x56
#define R8169_TDFNR         0x57
#define R8169_PHYAR         0x60   /* PHYAR [8169 DS 6.18] */
#define R8169_CSIDR         0x64   /* 8168/8101 [r8169:250] */
#define R8169_CSIAR         0x68
#define R8169_PHYSTATUS      0x6C   /* PHYStatus [8169 DS 6.22] */
#define R8169_PMCH          0x6F
#define R8169_ERIDR         0x70   /* ERI [r8169:296] */
#define R8169_ERIAR         0x74
#define R8169_EPHYAR        0x80
#define R8169_OCPDR         0xB0   /* MAC OCP */
#define R8169_GPHY_OCP      0xB8   /* PHY OCP */
#define R8169_DLLPR         0xD0
#define R8169_DBG_REG       0xD1
#define R8169_MCU           0xD3
#define R8169_RXMAXSIZE     0xDA   /* RMS [8169 DS 6.23] */
#define R8169_CPLUSCMD      0xE0   /* C+CR, word access only [8169 DS 6.24] */
#define R8169_INTRMIT       0xE2
#define R8169_RXADDR_LO     0xE4   /* RDSAR, 256-byte aligned [8111B DS 2.20] */
#define R8169_RXADDR_HI     0xE8
#define R8169_MTPS          0xEC   /* MaxTxPacketSize [8111B DS 2.21]; EarlyTxThres on 8169 [r8169:230] */
#define R8169_FUNCEVENT     0xF0
#define R8169_MISC           0xF0   /* MISC, 8168e only [r8169:326] */
#define R8169_MISC_1        0xF2
#define R8169_IBCR0         0xF8
#define R8169_IBCR2         0xF9
#define R8169_IBISR0        0xFB

/* RTL8168H multi-queue + RSS [r8168 r8168.h:1311-1349, 5927-5947, 2535-2552] */
#define R8169H_RSS_INDIR   0x90    /* Rss_indir_tbl, 8 dwords = 128 x 2-bit entries */
#define R8169H_IMR1        0x84    /* IntrMask1 (8-bit) */
#define R8169H_IMR2        0x85
#define R8169H_ISR1        0x86    /* IntrStatus1 (8-bit) */
#define R8169H_ISR2        0x87
#define R8169H_IMR3        0xC0    /* IntrMask3 (8-bit) */
#define R8169H_ISR3        0xC1
#define R8169H_ERI_RSS_KEY     0x90
#define R8169H_ERI_RSS_CTRL    0xB8
#define R8169H_ERI_QNUM        0xC0

/* RTL8125/8126 [r8125 r8125.h:1461-1509] */
#define R8125_TXPOLL       0x90    /* 16-bit, bit n = doorbell of TX queue n [r8125 r8125_n.c:18918] */
#define R8125_MAC0_BKP     0x19E0  /* station address backup [r8169:346] */
#define R8125_IMR1         0x800   /* IMR1 (16-bit), +4 per queue */
#define R8125_ISR1         0x802   /* ISR1 (16-bit), +4 per queue */
#define R8125_TXQ1_LO     0x2100   /* TNPDS_Qn, +8 per queue from n=2 */
#define R8125_RXQ1_LO     0x4000   /* RDSAR_Qn, +8 per queue from n=2 */
#define R8125_RSS_CTRL    0x4500
#define R8125_RSS_KEY     0x4600
#define R8125_RSS_RETA    0x4700
#define R8125_QNUM        0x4800   /* Q_NUM_CTRL (16-bit) */

/* ---- Bits.  ISR/IMR: [8169 DS 6.6/6.7] (bits 0..8, 13..15), the rest is the
 * mainline enum rtl_register_content [r8169:358-480]. ---- */
#define R8169_ISR_SYSE     0x8000u
#define R8169_ISR_PCSTO    0x4000u
#define R8169_ISR_SWINT    0x0100u
#define R8169_ISR_TDU      0x0080u   /* TxDescUnavail */
#define R8169_ISR_RXFIFO   0x0040u   /* RxFIFOOver */
#define R8169_ISR_LINKCHG  0x0020u
#define R8169_ISR_RXOVF    0x0010u   /* RxOverflow (RxDescUnavail on 8125) */
#define R8169_ISR_TXERR    0x0008u
#define R8169_ISR_TXOK     0x0004u
#define R8169_ISR_RXERR    0x0002u
#define R8169_ISR_RXOK     0x0001u
#define R8169_ISR_RXBITS   (R8169_ISR_RXOK | R8169_ISR_RXERR)
/* Per-queue status of RX queue 1..3: RxDU1 / RxOK1 [r8125 r8125.h:1558-1559, r8168 r8168.h:1368-1369] */
#define R8169_ISR1_RXOK   0x0001u
#define R8169_ISR1_RXDU   0x0002u

#define R8169_CMD_STOPREQ  0x80u   /* StopReq [r8169:379] */
#define R8169_CMD_RESET    0x10u   /* Reset [8169 DS 6.6] */
#define R8169_CMD_RXEN     0x08u
#define R8169_CMD_TXEN     0x04u
#define R8169_CMD_RXEMPTY  0x01u
#define R8169_POLL_HPQ     0x80u   /* TPPoll bit 7 [8169 DS 6.5] */
#define R8169_POLL_NPQ     0x40u   /* TPPoll bit 6 */
#define R8169_UNLOCK_CFG   0xC0u   /* 9346CR unlock / lock */
#define R8169_LOCK_CFG     0x00u

#define R8169_RX_ACC_ERR   0x20u   /* RCR accept bits [8169 DS 6.9] */
#define R8169_RX_ACC_RUNT  0x10u
#define R8169_RX_ACC_BCAST 0x08u
#define R8169_RX_ACC_MCAST 0x04u
#define R8169_RX_ACC_ME    0x02u
#define R8169_RX_ACC_ALL   0x01u
#define R8169_RX128_INT_EN (1u << 15)  /* [r8169:194] */
#define R8169_RX_MULTI_EN  (1u << 14)
#define R8169_RX_FIFO_THRESH (7u << 13)
#define R8169_RX_EARLY_OFF (1u << 11)
#define R8169_RX_DMA_BURST (7u << 8)
#define R8169_RX_FETCH_DFLT (8u << 27) /* 8125 */
#define R8169_RX_VLAN_INNER (1u << 22) /* 8125 */
#define R8169_RX_VLAN_OUTER (1u << 23)
#define R8169_RX_DESC_V3    (1u << 24) /* 8125B: 32-byte RX descriptor [r8125 r8125.h:1610] */
#define R8169_TX_DMA_BURST (7u << 8)  /* TCR [8169 DS 6.8] */
#define R8169_TX_IFG       (3u << 24) /* inter-frame gap = shortest */
#define R8169_TX_AUTO_FIFO (1u << 7)
#define R8169_TX_EMPTY     (1u << 11)

#define R8169_CFG1_LEDS1    0x80u  /* Config1 [r8169:409-416] */
#define R8169_CFG1_LEDS0    0x40u
#define R8169_CFG1_SPDDOWN  0x10u
#define R8169_CFG1_MEMMAP   0x08u
#define R8169_CFG1_IOMAP    0x04u
#define R8169_CFG1_VPD      0x02u
#define R8169_CFG1_PMEN     0x01u
#define R8169_CFG2_CLKREQEN 0x80u  /* Config2 */
#define R8169_CFG2_MSIEN    0x20u  /* MSIEnable, 8169 only */
#define R8169_CFG2_CLK66    0x01u
#define R8169_CFG3_JUMBO0   0x04u  /* Config3 */
#define R8169_CFG3_RDYL23  0x02u  /* Rdy_to_L23 */
#define R8169_CFG3_BEACON   0x01u
#define R8169_CFG5_SPIEN    0x08u  /* Config5 */
#define R8169_CFG5_ASPMEN   0x01u
#define R8169_CP_FORCE_RXFLOW (1u << 11)  /* C+CR [r8169:443-460] */
#define R8169_CP_FORCE_TXFLOW (1u << 10)
#define R8169_CP_RXVLAN    0x0040u   /* Receive VLAN De-tagging Enable [8169 DS line 1598] */
#define R8169_CP_RXCSUM    0x0020u   /* RxChkSum */
#define R8169_CP_ENANAPLL  0x4000u   /* EnAnaPLL, 8169 */
#define R8169_CP_MULRW     0x0008u   /* PCIMulRW (bit 3; NOT the memory-map bit) */
#define R8169_CP_MASK      0x2063u   /* CPCMD_MASK: Normal_mode (bit 13) | RxVlan (6) | RxChkSum (5) | INTT_MASK (1:0) [r8169:459-460] */

#define R8169_PHY_TXFLOW   0x40u   /* PHYStatus [8169 DS 6.22] */
#define R8169_PHY_RXFLOW   0x20u
#define R8169_PHY_1000F    0x10u
#define R8169_PHY_100M     0x08u
#define R8169_PHY_10M      0x04u
#define R8169_PHY_LINK     0x02u   /* bit 1, 1 = link ok */
#define R8169_PHY_FULL     0x01u
#define R8125_PHY_1000L    0x80000u /* 32-bit read of PHYstatus on 8125 [r8125 r8125.h:1678, r8125_n.c:6434] */
#define R8125_PHY_5000F    0x1000u /* 8126A [r8126 r8126.h:1760] */
#define R8125_PHY_5000L    0x0800u
#define R8125_PHY_2500F    0x0400u
#define R8125_PHY_2500L    0x0200u

#define R8169_CNT_RESET    0x1u   /* DTCCR Cmd: counter reset [8169 DS 6.1] */
#define R8169_CNT_DUMP     0x8u   /* DTCCR Cmd: counter dump */

/* MCU register bits [r8169:273-280] */
#define R8169_MCU_NOW_OOB   0x80u
#define R8169_MCU_TX_EMPTY  0x20u
#define R8169_MCU_RX_EMPTY  0x10u
#define R8169_MCU_EN_NDP    0x08u
#define R8169_MCU_EN_OOB_RST 0x04u
#define R8169_MCU_LINK_LIST 0x02u
#define R8169_DLLPR_PFM_EN   0x40u
#define R8169_DLLPR_TX10M    0x80u
#define R8169_DBG_FIX_NAK_1  0x10u
#define R8169_DBG_FIX_NAK_2  0x08u
#define R8169_MISC_1_PFM_D3COLD 0x40u
#define R8169_MISC_TXPLA_RST (1u << 29)   /* MISC [r8169:327-331] */
#define R8169_MISC_DIS_LAN_EN (1u << 23)
#define R8169_MISC_PWM_EN     (1u << 22)
#define R8169_MISC_RXDV_GATE  (1u << 19)
#define R8169_MISC_EARLY_TALLY (1u << 16)
#define R8169_INT_CFG0_ENABLE 0x01u  /* INT_CFG0_ENABLE_8125 [r8169:337] */
#define R8169_INT_CFG0_CLKREQ 0x08u  /* INT_CFG0_CLKREQEN [r8169:338] */

/* Descriptor words [r8169:482-544].  The datasheet wording is in
 * [8169 DS 9.1/9.2] (transmit and receive operations); the names below are
 * the mainline ones so the register facts can be traced. */
#define R8169_D_OWN    0x80000000u
#define R8169_D_EOR    0x40000000u
#define R8169_D_FS     0x20000000u
#define R8169_D_LS     0x10000000u
#define R8169_D_SIZE   0x00003FFFu
#define R8169_RX_RWT   (1u << 22)
#define R8169_RX_RES   (1u << 21)
#define R8169_RX_RUNT  (1u << 20)
#define R8169_RX_CRC   (1u << 19)
/* opts2: VLAN tag / checksum status of a received frame */
#define R8169_RX_PID1  (1u << 18)
#define R8169_RX_PID0  (1u << 17)
#define R8169_RX_IPF   (1u << 16)   /* IP checksum failed */
#define R8169_RX_UDPF  (1u << 15)
#define R8169_RX_TCPF  (1u << 14)
#define R8169_RX_VLANTAG (1u << 16) /* VLAN tag available */
/* TX checksum offload fields, by descriptor generation [r8169:501-525] */
#define R8169_TX0_IP_CS  (1u << 18)
#define R8169_TX0_UDP_CS (1u << 17)
#define R8169_TX0_TCP_CS (1u << 16)
#define R8169_TX1_IPV6_CS (1u << 28)
#define R8169_TX1_IPV4_CS (1u << 29)
#define R8169_TX1_TCP_CS  (1u << 30)
#define R8169_TX1_UDP_CS  (1u << 31)
#define R8169_TX_VLANTAG  (1u << 17)
/* WP-11b-fix1 (KI-WP11B-13): names of the offload command bits above as
 * they are written by this driver (layout v0 = the datasheet's "Normal"
 * and "Large-Send" Tx descriptors [8169 DS 9.1], layout v2 = the mainline
 * names for 8102E / 8168C and later [r8169:4321-4343]). */
#define R8169_TX0_LGSEN   (1u << 27)   /* large send (TSO)            */
#define R8169_TX0_MSS_SHIFT 16        /* MSS, 11 bits                */
#define R8169_TX0_IP_CS   (1u << 18)   /* IPCS                        */
#define R8169_TX0_UDP_CS  (1u << 17)   /* UDPCS                       */
#define R8169_TX0_TCP_CS  (1u << 16)   /* TCPCS                       */
#define R8169_TX1_GTSENV4 (1u << 26)   /* giant send, IPv4 (TSO)      */
#define R8169_TX1_MSS_SHIFT 18        /* MSS, 11 bits, in opts2      */
#define R8169_TX1_TCPHO_SHIFT 18      /* transport header offset, opts2 */
#define R8169_TX1_IPV4_CS (1u << 29)   /* opts2                       */
#define R8169_TX1_TCP_CS  (1u << 30)
#define R8169_TX1_UDP_CS  (1u << 31)
#define R8169_TX_MSS_MAX  0x07FFu
/* One descriptor, so a large-send frame is bounded by what MaxTxPacketSize
 * admits (128-byte units: 0x3f = 8064 B, 0x27 = 4992 B from the 8111E-VL)
 * [8111B DS 2.21].  Bigger frames are refused and the stack sends them
 * unsegmented. */
#define R8169_OFFLOAD_TX_MAX 8064
#define R8169_OFFLOAD_CAPS (SVC_NET_OFFLOAD_TX_VLAN_TAG | SVC_NET_OFFLOAD_RX_VLAN_STRIP | \
                           SVC_NET_OFFLOAD_TX_CSUM_IP | SVC_NET_OFFLOAD_TX_CSUM_TCP | \
                           SVC_NET_OFFLOAD_TX_CSUM_UDP | SVC_NET_OFFLOAD_RX_CSUM | \
                           SVC_NET_OFFLOAD_TSO)
#define R8169_OFFLOAD_TX_BITS (SVC_NET_OFFLOAD_TX_VLAN_TAG | SVC_NET_OFFLOAD_TX_CSUM_IP | \
                               SVC_NET_OFFLOAD_TX_CSUM_TCP | SVC_NET_OFFLOAD_TX_CSUM_UDP | \
                               SVC_NET_OFFLOAD_TSO)

/* ---- Sizes ---- */
#define R8169_MAX_RXQ        4
#define R8169_TX_DESCS       32
#define R8169_RX_DESCS       64      /* single-queue chips */
#define R8169_RXQ_DESCS      32      /* per RX queue on multi-queue chips */
#define R8169_BUF_SIZE       2048
#define R8169_MAX_FRAME      (R8169_BUF_SIZE - 1)
#define R8169_RETA_ENTRIES    128
#define R8169_RSS_KEY_LEN    40

/* RX descriptor layouts */
#define R8169_RXD_LEGACY 1   /* 16 bytes: opts1, opts2, addr */
#define R8169_RXD_V2     2   /* 32 bytes, RTL8168H: RSSResult at +20 [r8168 r8168.h:1700-1708] */
#define R8169_RXD_V3     3   /* 32 bytes, RTL8125B: hash +8, addr +16, opts2 +24, opts1 +28 [r8125 r8125.h:1998-2050] */
#define R8169_RXD_V4     4   /* 16 bytes, RTL8125BP/D + RTL8126A: addr +0 (hash +4), opts2 +8, opts1 +12 [r8125 r8125.h:2051-2062] */

/* 40-byte RSS hash key.  Same key the I350 / Microsoft RSS documentation
 * uses for its published verification vectors, so a hash read back from a
 * descriptor can be checked against published values. */
static const u8 g_rtl8169_rss_key[R8169_RSS_KEY_LEN] = {
    0x6d, 0x5a, 0x56, 0xda, 0x25, 0x5b, 0x0e, 0xc2,
    0x41, 0x67, 0x25, 0x3d, 0x43, 0xa3, 0x8f, 0xb0,
    0xd0, 0xca, 0x2b, 0xcb, 0xae, 0x7b, 0x30, 0xb4,
    0x77, 0xcb, 0x2d, 0xa3, 0x80, 0x30, 0xf2, 0x0c,
    0x6a, 0x42, 0xb7, 0x3b, 0xbe, 0xac, 0x01, 0xfa,
};

/* ---- Device state ---- */
typedef struct {
    u8   bus, dev, func;
    u16  vendor_id, device_id;
    const char *name;                 /* registry name */
    u8   nic_type;                     /* driver_nic_type_t */
    rtl8169_ver_t ver;
    const char *chip_name;
    u16  xid;
    u8   up;
    u8   regs_mmio;                    /* register window kind: 1 MMIO, 0 port I/O */
    volatile u8 *mmio;
    u16  io;
    u8   mac[6];
    /* chip capabilities derived from the version */
    u8   is8125, evl_up, csum_v2, mq_capable;
    u16  cp_cmd;                       /* CPlusCmd value kept across re-inits */
    u8   num_rx_queues, num_tx_queues;
    u8   rx_desc_type;
    u16  rx_desc_size;
    u16  rx_descs_per_q;
    u16  rx_off_opts1, rx_off_opts2, rx_off_addr, rx_off_hash;
    volatile u8 *tx_descs;             /* TX_DESCS * 16 bytes */
    volatile u8 *rx_descs;             /* queues * rx_descs_per_q * rx_desc_size */
    u8 *tx_bufs[R8169_TX_DESCS];
    /* RX packet buffers, allocated lazily and never freed: 64 with one
     * queue, 128 (4 x 32) with four, so a later queue-layout change reuses
     * what exists instead of leaking it. */
    u8 *rx_bufs[R8169_MAX_RXQ * R8169_RXQ_DESCS];
    u32 rx_buf_count;
    u8 bar_idx, bar_is_io;            /* register-window BAR, for the S3 replay */
    u32 bar_val;
    u32 bar_size;                     /* length of that BAR (see rtl_mq_regs_reachable) */
    int tx_tail;
    int rx_head[R8169_MAX_RXQ];
    int rx_rr;
    u64 tx_packets, rx_packets, rx_dropped, rx_errors, tx_errors;
    u64 queue_rx[R8169_MAX_RXQ], queue_tx[R8169_MAX_RXQ];
    u32 last_hash;
    u8  last_hash_q;
    /* interrupt routing */
    u8  irq_mode, irq_vector, irq_line, irq_rx_masked;
    u16 msix_vectors;
    u32 irq_mask;
    volatile u8 need_recover;
    volatile u8 reinit_pending;       /* queue layout change requested: applied by the next polled recv/send */
    volatile u32 irq_rx_count, irq_tx_count, irq_link_count;
    volatile u32 irq_err_count, irq_other_count;
    /* RSS state (only claimed when the registers read back) */
    u8  rss_enabled, rss_table_size, rss_key_len;
    u8  rss_ro_ok;                    /* key / redirection table read back equal (diagnostic) */
    u32 rss_type;
    u8  reta_shadow[R8169_RETA_ENTRIES];
    /* feature / health counters */
    u64 csum_ok, csum_bad, vlan_rx, recoveries;
    /* WP-11b-fix1 (KI-WP11B-13): frame offloads (see the file header) */
    u32  offload_tx;                   /* SVC_NET_OFFLOAD_* transmit bits switched on */
    u32  offload_tx_max;               /* bytes one large-send descriptor may carry */
    u8  *offload_buf;                  /* DMA buffer for frames above R8169_MAX_FRAME */
    u64  offload_tx_csum, offload_tx_tso, offload_tx_vlan;
    u64 hw_tx_packets, hw_rx_packets, hw_tx_errors, hw_rx_errors, hw_rx_missed;
    void *counters;                    /* tally dump buffer */
    u8  mc_hash;                       /* 1 = explicit multicast list in MAR0-7 */
} driver_nic_rtl8169_dev_t;

/* One slot per sub-family, in the order of rtl_init_family(). */
static driver_nic_rtl8169_dev_t g_rtl8169[4];
static driver_nic_rtl8169_dev_t *rtl_dev_of(driver_nic_device_t *ndev) {
    return (driver_nic_rtl8169_dev_t *)ndev->priv;
}

/* ================================================================== */
/* Register access                                                    */
/* ================================================================== */
static inline void rtl_out8(u16 port, u8 v)   { __asm__ volatile("outb %0,%1" : : "a"(v), "Nd"(port)); }
static inline void rtl_out16(u16 port, u16 v) { __asm__ volatile("outw %0,%1" : : "a"(v), "Nd"(port)); }
static inline void rtl_out32(u16 port, u32 v) { __asm__ volatile("outl %0,%1" : : "a"(v), "Nd"(port)); }
static inline u8   rtl_in8(u16 port)   { u8 r;  __asm__ volatile("inb %1,%0" : "=a"(r) : "Nd"(port)); return r; }
static inline u16  rtl_in16(u16 port)  { u16 r; __asm__ volatile("inw %1,%0" : "=a"(r) : "Nd"(port)); return r; }
static inline u32  rtl_in32(u16 port)  { u32 r; __asm__ volatile("inl %1,%0" : "=a"(r) : "Nd"(port)); return r; }

static inline u8 rtl_rd8(const driver_nic_rtl8169_dev_t *d, u32 off) {
    if (d->regs_mmio) return *(volatile u8 *)(d->mmio + off);
    return rtl_in8((u16)(d->io + off));
}
static inline u16 rtl_rd16(const driver_nic_rtl8169_dev_t *d, u32 off) {
    if (d->regs_mmio) return *(volatile u16 *)(d->mmio + off);
    return rtl_in16((u16)(d->io + off));
}
static inline u32 rtl_rd32(const driver_nic_rtl8169_dev_t *d, u32 off) {
    if (d->regs_mmio) return *(volatile u32 *)(d->mmio + off);
    return rtl_in32((u16)(d->io + off));
}
static inline void rtl_wr8(const driver_nic_rtl8169_dev_t *d, u32 off, u8 v) {
    if (d->regs_mmio) *(volatile u8 *)(d->mmio + off) = v;
    else rtl_out8((u16)(d->io + off), v);
}
static inline void rtl_wr16(const driver_nic_rtl8169_dev_t *d, u32 off, u16 v) {
    if (d->regs_mmio) *(volatile u16 *)(d->mmio + off) = v;
    else rtl_out16((u16)(d->io + off), v);
}
static inline void rtl_wr32(const driver_nic_rtl8169_dev_t *d, u32 off, u32 v) {
    if (d->regs_mmio) *(volatile u32 *)(d->mmio + off) = v;
    else rtl_out32((u16)(d->io + off), v);
}
static inline void rtl_mod8(driver_nic_rtl8169_dev_t *d, u32 off, u8 set, u8 clr) {
    rtl_wr8(d, off, (u8)((rtl_rd8(d, off) & (u8)~clr) | set));
}
static inline void rtl_mod16(driver_nic_rtl8169_dev_t *d, u32 off, u16 set, u16 clr) {
    rtl_wr16(d, off, (u16)((rtl_rd16(d, off) & (u16)~clr) | set));
}
static inline void rtl_mod32(driver_nic_rtl8169_dev_t *d, u32 off, u32 set, u32 clr) {
    rtl_wr32(d, off, (rtl_rd32(d, off) & ~clr) | set);
}

/* Bounded busy-wait.  The kernel timer does not advance while interrupts are
 * masked (probe time), so every wait here is a pure spin with an iteration
 * cap - none can hang, and none depends on the tick. */
static void rtl_spin(u32 n) {
    for (volatile u32 i = 0; i < n; i++) { }
}
static void rtl_mdelay(u32 ms) {
    rtl_spin(ms * 60000u);      /* coarse: a few tens of thousands of iterations per ms */
}

/* Poll one register field until (value & mask) == want.  Returns 1 when the
 * condition was reached, 0 when `iters` polls were exhausted. */
static int rtl_wait_reg(const driver_nic_rtl8169_dev_t *d, u32 off, int width,
                        u32 mask, u32 want, u32 iters, u32 spin) {
    for (u32 i = 0; i < iters; i++) {
        u32 v = (width == 1) ? rtl_rd8(d, off) : (width == 2) ? rtl_rd16(d, off) : rtl_rd32(d, off);
        if ((v & mask) == want) return 1;
        rtl_spin(spin);
    }
    return 0;
}

/* ================================================================== */
/* DMA memory: frames from the identity-mapped region                   */
/* ================================================================== */
static u8 *g_rtl8169_dma_page;
static u32 g_rtl8169_dma_off;

/* 16-byte aligned allocations out of whole frames.  Descriptors and the
 * tally-counter buffer need stronger alignment and get their own frame. */
static void *rtl_dma_alloc(u32 size) {
    if (size > PMM_PAGE_SIZE) return (void *)(uintptr_t)mem_pmm_alloc_frame();
    if (g_rtl8169_dma_page == NULL || g_rtl8169_dma_off + size > (u32)PMM_PAGE_SIZE) {
        g_rtl8169_dma_page = (u8 *)(uintptr_t)mem_pmm_alloc_frame();
        if (g_rtl8169_dma_page == NULL) return NULL;
        g_rtl8169_dma_off = 0;
    }
    g_rtl8169_dma_off = (g_rtl8169_dma_off + 15u) & ~15u;
    void *p = g_rtl8169_dma_page + g_rtl8169_dma_off;
    g_rtl8169_dma_off += size;
    return p;
}

/* ================================================================== */
/* Indirect register interfaces (RTL8168E-VL and later)                  */
/* ================================================================== */
#define R8169_FLAG         0x80000000u   /* "command in progress" bit of ERIAR / CSIAR / *AR */
#define ERI_MASK_0001      (0x1u << 12)  /* byte-enable masks [r8169:307-312] */
#define ERI_MASK_0011      (0x3u << 12)
#define ERI_MASK_1111      (0xfu << 12)

/* ERI: extended MAC registers, 4-byte aligned addresses [r8169:954-989] */
static void rtl_eri_write(driver_nic_rtl8169_dev_t *d, u32 addr, u32 mask, u32 val) {
    if ((addr & 3u) || !mask) return;
    rtl_wr32(d, R8169_ERIDR, val);
    rtl_wr32(d, R8169_ERIAR, R8169_FLAG | mask | addr);   /* type = ExGMAC (0 << 16) */
    (void)rtl_wait_reg(d, R8169_ERIAR, 4, R8169_FLAG, 0, 400, 200);
}
static u32 rtl_eri_read(driver_nic_rtl8169_dev_t *d, u32 addr) {
    if (addr & 3u) return 0xffffffffu;
    rtl_wr32(d, R8169_ERIAR, ERI_MASK_1111 | addr);
    if (!rtl_wait_reg(d, R8169_ERIAR, 4, R8169_FLAG, R8169_FLAG, 400, 200)) return 0xffffffffu;
    return rtl_rd32(d, R8169_ERIDR);
}
static void rtl_eri_mod(driver_nic_rtl8169_dev_t *d, u32 addr, u32 set, u32 clr) {
    u32 v = rtl_eri_read(d, addr);
    rtl_eri_write(d, addr, ERI_MASK_1111, (v & ~clr) | set);
}

/* MAC OCP: one 16-bit register per even address [r8169:1039-1088] */
static u16 rtl_ocp_read(driver_nic_rtl8169_dev_t *d, u32 reg) {
    rtl_wr32(d, R8169_OCPDR, reg << 15);
    return (u16)(rtl_rd32(d, R8169_OCPDR) & 0xffffu);
}
static void rtl_ocp_write(driver_nic_rtl8169_dev_t *d, u32 reg, u16 val) {
    rtl_wr32(d, R8169_OCPDR, R8169_FLAG | (reg << 15) | (u32)val);
}
static void rtl_ocp_mod(driver_nic_rtl8169_dev_t *d, u32 reg, u16 mask, u16 set) {
    u16 v = rtl_ocp_read(d, reg);
    rtl_ocp_write(d, reg, (u16)((v & (u16)~mask) | set));
}

/* PHY OCP through GPHY_OCP, used from RTL8168G on [r8169:1018-1037] */
static u16 rtl_phy_ocp_read(driver_nic_rtl8169_dev_t *d, u32 reg) {
    rtl_wr32(d, R8169_GPHY_OCP, reg << 15);
    if (!rtl_wait_reg(d, R8169_GPHY_OCP, 4, R8169_FLAG, R8169_FLAG, 200, 40)) return 0xffffu;
    return (u16)(rtl_rd32(d, R8169_GPHY_OCP) & 0xffffu);
}
static void rtl_phy_ocp_write(driver_nic_rtl8169_dev_t *d, u32 reg, u16 val) {
    rtl_wr32(d, R8169_GPHY_OCP, R8169_FLAG | (reg << 15) | (u32)val);
    (void)rtl_wait_reg(d, R8169_GPHY_OCP, 4, R8169_FLAG, 0, 200, 40);
}

/* CSI: configuration-space mirror of the function, 4-byte words [r8169:2831-2851] */
static u32 rtl_csi_read(driver_nic_rtl8169_dev_t *d, u16 addr) {
    rtl_wr32(d, R8169_CSIAR, (u32)(addr & 0x0fffu) | ((u32)d->func << 16) | 0xf000u);
    if (!rtl_wait_reg(d, R8169_CSIAR, 4, R8169_FLAG, R8169_FLAG, 200, 100)) return 0xffffffffu;
    return rtl_rd32(d, R8169_CSIDR);
}
static void rtl_csi_write(driver_nic_rtl8169_dev_t *d, u16 addr, u32 val) {
    rtl_wr32(d, R8169_CSIDR, val);
    rtl_wr32(d, R8169_CSIAR, R8169_FLAG | (u32)(addr & 0x0fffu) | 0xf000u | ((u32)d->func << 16));
    (void)rtl_wait_reg(d, R8169_CSIAR, 4, R8169_FLAG, 0, 200, 100);
}

/* ================================================================== */
/* PHY access (IEEE 802.3 management registers; the BMCR / BMSR bit     */
/* meanings are the ones every MII PHY shares - see RTL8139C(L) DS       */
/* v1.6 sections 6.18 / 6.19 for an A-grade wording)                    */
/* ================================================================== */
#define PHY_BMCR          0
#define PHY_BMSR          1
#define BMCR_RESET        0x8000u
#define BMCR_ANENABLE     0x1000u
#define BMCR_ANRESTART    0x0200u
#define BMSR_ANEGCOMPLETE 0x0020u
#define BMSR_LINK         0x0004u
#define R8169_OCP_STD_PHY_BASE 0xa400u   /* [r8169:73] */

/* Returns 0xffff (impossible as a register value) when the access is not
 * supported on this revision: RTL8168DP needs a different access window. */
static u16 rtl_phy_read(driver_nic_rtl8169_dev_t *d, u8 reg) {
    if (d->ver == RTLV_8168DP_A || d->ver == RTLV_8168DP_B) return 0xffffu;
    if (d->ver >= RTLV_8168G)   /* G and later: PHY lives behind OCP [r8169:1107-1132] */
        return rtl_phy_ocp_read(d, R8169_OCP_STD_PHY_BASE + (u32)reg * 2u);
    /* earlier revisions: PHYAR [r8169:1154-1182] */
    rtl_wr32(d, R8169_PHYAR, (u32)(reg & 0x1fu) << 16);
    if (!rtl_wait_reg(d, R8169_PHYAR, 4, R8169_FLAG, R8169_FLAG, 200, 20)) return 0xffffu;
    return (u16)(rtl_rd32(d, R8169_PHYAR) & 0xffffu);
}
static void rtl_phy_write(driver_nic_rtl8169_dev_t *d, u8 reg, u16 val) {
    if (d->ver == RTLV_8168DP_A || d->ver == RTLV_8168DP_B) return;
    if (d->ver >= RTLV_8168G) {
        rtl_phy_ocp_write(d, R8169_OCP_STD_PHY_BASE + (u32)reg * 2u, val);
        return;
    }
    rtl_wr32(d, R8169_PHYAR, R8169_FLAG | ((u32)(reg & 0x1fu) << 16) | (u32)val);
    (void)rtl_wait_reg(d, R8169_PHYAR, 4, R8169_FLAG, 0, 200, 20);
}

/* Restart auto-negotiation when it is switched off in the PHY.  A PHY that
 * comes up with auto-negotiation disabled holds whatever speed BMCR forces;
 * the kernel has no ethtool to change that later, so make sure negotiation
 * runs (BMCR.ANENABLE | BMCR.ANRESTART, as every MII PHY defines). */
static void rtl_phy_start_nway(driver_nic_rtl8169_dev_t *d) {
    u16 bmcr = rtl_phy_read(d, PHY_BMCR);
    if (bmcr == 0xffffu || (bmcr & BMCR_ANENABLE)) return;
    rtl_phy_write(d, PHY_BMCR, (u16)(bmcr | BMCR_ANENABLE | BMCR_ANRESTART));
}

/* ================================================================== */
/* Station address                                                     */
/* ================================================================== */
/* Where the address lives depends on the revision [r8169:5156-5170]. */
static void rtl_get_mac(driver_nic_rtl8169_dev_t *d, u8 out[6]) {
    if (d->evl_up && d->ver != RTLV_8168EVL) {
        u32 lo = rtl_eri_read(d, 0xe0);
        u32 hi = rtl_eri_read(d, 0xe4);
        out[0] = (u8)lo; out[1] = (u8)(lo >> 8); out[2] = (u8)(lo >> 16); out[3] = (u8)(lo >> 24);
        out[4] = (u8)hi; out[5] = (u8)(hi >> 8);
    } else {
        u32 base = d->is8125 ? R8125_MAC0_BKP : R8169_MAC0;
        for (int i = 0; i < 6; i++) out[i] = rtl_rd8(d, base + (u32)i);
    }
}

static int rtl_mac_valid(const u8 m[6]) {
    int nonzero = 0, allff = 1;
    for (int i = 0; i < 6; i++) {
        if (m[i]) nonzero = 1;
        if (m[i] != 0xff) allff = 0;
    }
    return nonzero && !allff && !(m[0] & 0x01u);
}

/* Write the station address: MAC4 first, commit, then MAC0, commit
 * [r8169:2455-2469; 8111B DS 2.1].  Config registers must be unlocked. */
static void rtl_set_mac_regs(driver_nic_rtl8169_dev_t *d, const u8 m[6]) {
    rtl_wr8(d, R8169_CFG9346, R8169_UNLOCK_CFG);
    rtl_wr32(d, R8169_MAC0 + 4, (u32)m[4] | ((u32)m[5] << 8));
    (void)rtl_rd8(d, R8169_CHIPCMD);
    rtl_wr32(d, R8169_MAC0, (u32)m[0] | ((u32)m[1] << 8) | ((u32)m[2] << 16) | ((u32)m[3] << 24));
    (void)rtl_rd8(d, R8169_CHIPCMD);
    if (d->ver == RTLV_8168EVL) {       /* 8168E-VL keeps a second copy [r8169:2400-2406] */
        rtl_eri_write(d, 0xe0, ERI_MASK_1111, (u32)m[0] | ((u32)m[1] << 8) | ((u32)m[2] << 16) | ((u32)m[3] << 24));
        rtl_eri_write(d, 0xe4, ERI_MASK_1111, (u32)m[4] | ((u32)m[5] << 8));
        rtl_eri_write(d, 0xf0, ERI_MASK_1111, ((u32)m[0] | ((u32)m[1] << 8)) << 16);
        rtl_eri_write(d, 0xf4, ERI_MASK_1111, (u32)m[2] | ((u32)m[3] << 8) | ((u32)m[4] << 16) | ((u32)m[5] << 24));
    }
    rtl_wr8(d, R8169_CFG9346, R8169_LOCK_CFG);
}

/* ================================================================== */
/* Multicast filter                                                    */
/* ================================================================== */
/* Ethernet CRC-32 (IEEE 802.3, reflected polynomial, no final xor) */
static u32 rtl_eth_crc(const u8 *addr) {
    u32 crc = 0xffffffffu;
    for (int b = 0; b < 6; b++) {
        crc ^= addr[b];
        for (int i = 0; i < 8; i++) {
            u32 mask = (crc & 1u) ? 0xedb88320u : 0u;
            crc = (crc >> 1) ^ mask;
        }
    }
    return crc;
}
static u32 rtl_bitrev32(u32 v) {
    u32 r = 0;
    for (int i = 0; i < 32; i++) { r = (r << 1) | (v & 1u); v >>= 1; }
    return r;
}

/* MAR0-7 hash + RCR accept bits [r8169:2786-2824].  addrs == NULL or
 * count == 0 means "no list known": the table is opened to all multicast
 * (the state the mainline driver keeps with an empty list), which is what
 * IPv6 neighbour discovery needs.  Revisions after RTL8169 store the two
 * hash words byte-swapped.  MAR0 only takes 4-byte writes [8169 DS reg. map]. */
static void rtl_set_rx_mode(driver_nic_rtl8169_dev_t *d, const u8 *addrs, int count) {
    u32 filter[2] = { 0xffffffffu, 0xffffffffu };
    u32 rx_mode = R8169_RX_ACC_BCAST | R8169_RX_ACC_ME | R8169_RX_ACC_MCAST;
    if (addrs && count > 0) {
        filter[0] = 0;
        filter[1] = 0;
        for (int i = 0; i < count; i++) {
            u32 bit = rtl_bitrev32(rtl_eth_crc(addrs + (u32)i * 6u)) >> 26;
            filter[bit >> 5] |= 1u << (bit & 31u);
        }
    }
    if (d->ver > RTLV_8169SC_B) {
        u32 t = filter[0];
        filter[0] = ((filter[1] & 0xffu) << 24) | ((filter[1] & 0xff00u) << 8) |
                   ((filter[1] >> 8) & 0xff00u) | ((filter[1] >> 24) & 0xffu);
        filter[1] = ((t & 0xffu) << 24) | ((t & 0xff00u) << 8) | ((t >> 8) & 0xff00u) | ((t >> 24) & 0xffu);
    }
    rtl_wr32(d, R8169_MAR0 + 4, filter[1]);
    rtl_wr32(d, R8169_MAR0 + 0, filter[0]);
    u32 rcr = rtl_rd32(d, R8169_RXCONFIG);
    rtl_wr32(d, R8169_RXCONFIG, (rcr & ~0x0fu) | rx_mode);
    d->mc_hash = (addrs && count > 0) ? 1 : 0;
}

/* ================================================================== */
/* Link state from PHYStatus [8169 DS 6.22; 8111B DS 2.17]              */
/* ================================================================== */
static u32 rtl_phy_status(driver_nic_rtl8169_dev_t *d) {
    /* 8125 and later report their extra speed bits above bit 15 [r8125 r8125_n.c:6434] */
    return d->is8125 ? rtl_rd32(d, R8169_PHYSTATUS) : (u32)rtl_rd16(d, R8169_PHYSTATUS);
}
static int rtl_link_ok(driver_nic_rtl8169_dev_t *d) {
    return (rtl_phy_status(d) & R8169_PHY_LINK) ? 1 : 0;
}
/* Negotiated speed in Mb/s; 0 when the link is down or the encoding is
 * not one this driver knows. */
static u32 rtl_link_speed(driver_nic_rtl8169_dev_t *d, u32 st) {
    if (!(st & R8169_PHY_LINK)) return 0;
    if (d->is8125) {
        if (st & (R8125_PHY_5000F | R8125_PHY_5000L)) return 5000;
        if (st & (R8125_PHY_2500F | R8125_PHY_2500L)) return 2500;
        if (st & (R8169_PHY_1000F | R8125_PHY_1000L)) return 1000;
    } else if (st & R8169_PHY_1000F) {
        return 1000;
    }
    if (st & R8169_PHY_100M) return 100;
    if (st & R8169_PHY_10M) return 10;
    return 0;
}

/* ================================================================== */
/* Hardware statistics: tally counters [8169 DS 6.1; 8111B DS 2.2]      */
/* ================================================================== */
/* Counter block the chip writes on a DTCCR dump [r8169:568-609]. */
typedef struct {
    u64 tx_packets, rx_packets, tx_errors;
    u32 rx_errors;
    u16 rx_missed, align_errors;
    u32 tx_one_collision, tx_multi_collision;
    u64 rx_unicast, rx_broadcast;
    u32 rx_multicast;
    u16 tx_aborted, tx_underrun;
} rtl8169_counters_t;

static void rtl_counters_cmd(driver_nic_rtl8169_dev_t *d, u32 cmd) {
    u32 addr = (u32)(uintptr_t)d->counters;
    rtl_wr32(d, R8169_CNT_ADDR_HI, 0);
    (void)rtl_rd8(d, R8169_CHIPCMD);
    rtl_wr32(d, R8169_DTCCR, addr);
    rtl_wr32(d, R8169_DTCCR, addr | cmd);
    (void)rtl_wait_reg(d, R8169_DTCCR, 4, R8169_CNT_RESET | R8169_CNT_DUMP, 0, 2000, 200);
}

static void rtl_update_stats(driver_nic_rtl8169_dev_t *d) {
    u8 cmd = rtl_rd8(d, R8169_CHIPCMD);
    /* Chips before RTL8168C cannot dump while the receiver is off; 0xff
     * means the function is in a PCI power-save state [r8169:1806-1816]. */
    if (!(cmd & R8169_CMD_RXEN) || cmd == 0xff) return;
    rtl_counters_cmd(d, R8169_CNT_DUMP);
    volatile rtl8169_counters_t *c = (volatile rtl8169_counters_t *)d->counters;
    d->hw_tx_packets = c->tx_packets;
    d->hw_rx_packets = c->rx_packets;
    d->hw_tx_errors = c->tx_errors;
    d->hw_rx_errors = c->rx_errors;
    d->hw_rx_missed = c->rx_missed;
}

/* ================================================================== */
/* Chip capabilities (all derived from the version number)              */
/* ================================================================== */
/* [r8169:766-776] */
static void rtl_chip_caps(driver_nic_rtl8169_dev_t *d) {
    d->is8125 = (d->ver >= RTLV_8125A) ? 1 : 0;
    d->evl_up = (d->ver >= RTLV_8168EVL && d->ver != RTLV_8106E && d->ver <= RTLV_8117) ? 1 : 0;
    /* TX checksum offload layout: v2 from 8102e and 8168c on [r8169:4360-4369] */
    d->csum_v2 = !(d->ver >= RTLV_8169S && d->ver <= RTLV_8169SC_B) &&
                 !(d->ver >= RTLV_8102E_A && d->ver <= RTLV_8168B_B);
    d->offload_tx_max = R8169_OFFLOAD_TX_MAX;   /* lowered where MTPS says so */
    /* Four RX queues + RSS in silicon: RTL8168H incl. the 8168M revision
     * [r8168 r8168_n.c:26751-26776], RTL8125B [r8125 r8125_n.c:14476-14491],
     * RTL8126A [r8126 r8126_n.c:11256-11289].  RTL8125BP/D are taken from the
     * same vendor table (CFG_METHOD_8..11); those two have no A-grade manual. */
    switch (d->ver) {
    case RTLV_8168H:
    case RTLV_8125B:
    case RTLV_8125BP:
    case RTLV_8125D:
    case RTLV_8126A:
    case RTLV_8126A_B:
        d->mq_capable = 1;
        break;
    default:
        d->mq_capable = 0;
        break;
    }
}

/* XID -> version [r8169:5418-5430, 2226-2337].  The Fast-Ethernet device
 * (PCI 10EC:8136) reports the same XID 0x509 as 8111GU but has no GMII, so
 * it is the 8106EUS instead [r8169:5386, 2269-2276]. */
static int rtl_identify(driver_nic_rtl8169_dev_t *d, u32 txconfig, int supports_gmii) {
    u16 xid = (u16)((txconfig >> 20) & 0xfcfu);
    d->xid = xid;
    for (unsigned i = 0; i < sizeof(g_rtl8169_xid_tbl) / sizeof(g_rtl8169_xid_tbl[0]); i++) {
        const rtl8169_xid_t *e = &g_rtl8169_xid_tbl[i];
        if ((xid & e->mask) != e->val) continue;
        d->ver = e->ver;
        d->chip_name = e->name;
        if (d->ver == RTLV_8168GU && !supports_gmii) {
            d->ver = RTLV_8106EUS;
            d->chip_name = "RTL8106eus";
        }
        rtl_chip_caps(d);
        return 1;
    }
    return 0;
}

/* ================================================================== */
/* Configuration helpers                                                */
/* ================================================================== */
static void rtl_cfg_unlock(driver_nic_rtl8169_dev_t *d) { rtl_wr8(d, R8169_CFG9346, R8169_UNLOCK_CFG); }
static void rtl_cfg_lock(driver_nic_rtl8169_dev_t *d)   { rtl_wr8(d, R8169_CFG9346, R8169_LOCK_CFG); }
static void rtl_pci_commit(driver_nic_rtl8169_dev_t *d) { (void)rtl_rd8(d, R8169_CHIPCMD); }

#define RTL_PCIE_LNKCTL_OFF   0x10    /* Link Control register of the PCIe capability (PCIe Base Spec 7.8.5) */
#define RTL_PCIE_CLKREQ_EN    0x0008u /* Clock Request Enable */

/* Clock request off in the device's PCIe link control [r8169:2900-2904] */
static void rtl_clkreq_disable(driver_nic_rtl8169_dev_t *d) {
    const bus_pci_dev_t *bdev = bus_pci_find(d->bus, d->dev, d->func);
    if (!bdev || !bdev->cap_pcie) return;
    u16 v = 0;
    if (bus_pci_read_config16(d->bus, d->dev, d->func, (u16)(bdev->cap_pcie + RTL_PCIE_LNKCTL_OFF), &v) != 0) return;
    (void)bus_pci_write_config16(d->bus, d->dev, d->func, (u16)(bdev->cap_pcie + RTL_PCIE_LNKCTL_OFF),
                                 (u16)(v & ~RTL_PCIE_CLKREQ_EN));
}

/* L0s/L1 entrance latency: config byte 0x070f (L0 7us / L1 16us), reached
 * through ECAM or, when that is not available, through the CSI mirror
 * of config space [r8169:2853-2878]. */
static void rtl_aspm_latency(driver_nic_rtl8169_dev_t *d, u8 val) {
    if (bus_pci_write_config8(d->bus, d->dev, d->func, 0x070f, val) == 0) return;
    u32 csi = rtl_csi_read(d, 0x070c) & 0x00ffffffu;
    rtl_csi_write(d, 0x070c, csi | ((u32)val << 24));
}

/* "Ready to L2/L3" off: a PCI reset taken during an L2/L3 state breaks the
 * chip [r8169:2912-2916]. */
static void rtl_l2l3_disable(driver_nic_rtl8169_dev_t *d) {
    rtl_mod8(d, R8169_CONFIG3, 0, R8169_CFG3_RDYL23);
}

/* ASPM and clock request are switched OFF inside the device and stay off
 * [r8169:2957-3018, the "enable == false" arm].  This kernel does not
 * manage PCIe link state, so the device is never left free to put the link
 * to sleep on its own; the mainline driver re-enables it later, this one
 * deliberately does not (KNOWN_ISSUES, WP-11b). */
static void rtl_aspm_clkreq_off(driver_nic_rtl8169_dev_t *d) {
    if (d->ver < RTLV_8168EVL) return;
    if ((d->ver >= RTLV_8168H && d->ver <= RTLV_8107E) || d->is8125)
        rtl_ocp_mod(d, 0xe092, 0x00ff, 0);
    if (d->ver >= RTLV_8126A) rtl_mod8(d, R8169_INT_CFG0, 0, R8169_INT_CFG0_CLKREQ);
    else rtl_mod8(d, R8169_CONFIG2, 0, R8169_CFG2_CLKREQEN);
    rtl_mod8(d, R8169_CONFIG5, 0, R8169_CFG5_ASPMEN);
}

static void rtl_reset_packet_filter(driver_nic_rtl8169_dev_t *d) {   /* [r8169:1469-1473] */
    rtl_eri_mod(d, 0xdc, 0, 1u);
    rtl_eri_mod(d, 0xdc, 1u, 0);
}
static void rtl_fifo_size(driver_nic_rtl8169_dev_t *d, u16 rx_stat, u16 tx_stat, u16 rx_dyn, u16 tx_dyn) {  /* [r8169:3020-3028] */
    rtl_eri_write(d, 0xc8, ERI_MASK_1111, ((u32)rx_stat << 16) | rx_dyn);
    rtl_eri_write(d, 0xe8, ERI_MASK_1111, ((u32)tx_stat << 16) | tx_dyn);
}
static void rtl_pause_thresholds(driver_nic_rtl8169_dev_t *d, u8 low, u8 high) {  /* [r8169:3030-3036] */
    rtl_eri_write(d, 0xcc, ERI_MASK_0001, low);
    rtl_eri_write(d, 0xd0, ERI_MASK_0001, high);
}
/* Which events may trigger an ASPM L1 exit [r8169:2918-2941] */
static void rtl_exit_l1_enable(driver_nic_rtl8169_dev_t *d) {
    if (d->ver >= RTLV_8168EVL && d->ver <= RTLV_8168F_B) rtl_eri_mod(d, 0xd4, 0x1f00u, 0);
    else if (d->ver == RTLV_8402 || d->ver == RTLV_8411) rtl_eri_mod(d, 0xd4, 0x0c00u, 0);
    else if (d->ver >= RTLV_8168G) rtl_ocp_mod(d, 0xc0ac, 0, 0x1f80);
}

/* Wait until TX and RX went idle [r8169:2682-2700] */
static void rtl_wait_txrx_empty(driver_nic_rtl8169_dev_t *d) {
    if (d->ver >= RTLV_8168G && d->ver <= RTLV_8117) {
        (void)rtl_wait_reg(d, R8169_TXCONFIG, 4, R8169_TX_EMPTY, R8169_TX_EMPTY, 100, 800);
    } else if (d->ver >= RTLV_8126A) {
        rtl_mod8(d, R8169_CHIPCMD, R8169_CMD_STOPREQ, 0);
    }
    if ((d->ver >= RTLV_8168G && d->ver <= RTLV_8117) || d->is8125) {
        (void)rtl_wait_reg(d, R8169_MCU, 1, R8169_MCU_TX_EMPTY | R8169_MCU_RX_EMPTY,
                           R8169_MCU_TX_EMPTY | R8169_MCU_RX_EMPTY, 100, 800);
    }
    if (d->ver >= RTLV_8126A) {   /* IntrMitigate has a new meaning on 8125 [r8169:2676-2680] */
        (void)rtl_wait_reg(d, R8169_INTRMIT, 2, 0x0103u, 0x0103u, 100, 800);
    }
}
/* RX DV gate: must be raised before register access that needs a quiet RX
 * path, and lowered before receive is enabled [r8169:2702-2712]. */
static void rtl_rxdv_gate(driver_nic_rtl8169_dev_t *d, int gate) {
    u32 misc = rtl_rd32(d, R8169_MISC);
    if (gate) {
        rtl_wr32(d, R8169_MISC, misc | R8169_MISC_RXDV_GATE);
        rtl_mdelay(2);
        rtl_wait_txrx_empty(d);
    } else {
        rtl_wr32(d, R8169_MISC, misc & ~R8169_MISC_RXDV_GATE);
    }
}

/* Stop the CMAC block (8168EP/FP, 8117) before touching the chip
 * [r8169:1341-1347]. */
static void rtl_stop_cmac(driver_nic_rtl8169_dev_t *d) {
    rtl_mod8(d, R8169_IBCR2, 0, 0x01);
    (void)rtl_wait_reg(d, R8169_IBISR0, 1, 0x20u, 0x20u, 2000, 2000);
    rtl_mod8(d, R8169_IBISR0, 0x20, 0);
    rtl_mod8(d, R8169_IBCR0, 0, 0x01);
}
static int rtl_ll_share_fifo_ready(driver_nic_rtl8169_dev_t *d) {   /* [r8169:5172-5180] */
    return rtl_wait_reg(d, R8169_MCU, 1, R8169_MCU_LINK_LIST, R8169_MCU_LINK_LIST, 200, 600);
}

/* Bring the internal MCU (PHY / link management microcontroller) out of its
 * out-of-band state.  Without this the MCU of 8168G and later never finishes
 * its own reset [r8169:5261-5308]. */
static void rtl_mcu_init(driver_nic_rtl8169_dev_t *d) {
    int g_or_later = (d->ver >= RTLV_8168G && d->ver <= RTLV_8107E) || (d->ver >= RTLV_8168EP && d->ver <= RTLV_8117);
    if (d->ver >= RTLV_8168EP && d->ver <= RTLV_8117) rtl_stop_cmac(d);
    if (g_or_later || d->is8125) {
        rtl_rxdv_gate(d, 1);
        rtl_mod8(d, R8169_CHIPCMD, 0, R8169_CMD_TXEN | R8169_CMD_RXEN);
        rtl_mdelay(1);
        rtl_mod8(d, R8169_MCU, 0, R8169_MCU_NOW_OOB);
        rtl_ocp_mod(d, 0xe8de, (u16)(1u << 14), 0);
        (void)rtl_ll_share_fifo_ready(d);
        if (g_or_later) {
            rtl_ocp_mod(d, 0xe8de, 0, (u16)(1u << 15));
            (void)rtl_ll_share_fifo_ready(d);
        } else {
            rtl_ocp_write(d, 0xc0aa, 0x07d0);
            rtl_ocp_write(d, 0xc0a6, 0x0150);
            rtl_ocp_write(d, 0xc01e, 0x5555);
            (void)rtl_ll_share_fifo_ready(d);
        }
    }
}

/* Per-generation MAC-side configuration.  Sequences and values follow the
 * mainline rtl_hw_start_* table [r8169:3823-3871]; the EPHY tuning tables
 * and PHY-MCU patches those functions also apply are not ported (see the
 * file header) - only the register writes that stand on their own. */
static void rtl_cfg_8169(driver_nic_rtl8169_dev_t *d) {            /* [r8169:3912-3928] */
    rtl_wr8(d, R8169_MTPS, 0x3f);             /* EarlyTxThres: no early transmit */
    d->cp_cmd = (u16)(d->cp_cmd | R8169_CP_MULRW);
    if (d->ver == RTLV_8169S || d->ver == RTLV_8110S) d->cp_cmd = (u16)(d->cp_cmd | R8169_CP_ENANAPLL);
    rtl_wr16(d, R8169_CPLUSCMD, d->cp_cmd);
    u32 magic = 0;
    if (d->ver == RTLV_8169SC_A) magic = 0x000fff00u;
    else if (d->ver == RTLV_8169SC_B) magic = 0x00ffff00u;
    if (magic) {                               /* undocumented register 0x7C [r8169:2769-2784] */
        if (rtl_rd8(d, R8169_CONFIG2) & R8169_CFG2_CLK66) magic |= 0xffu;
        rtl_wr32(d, 0x7c, magic);
    }
    rtl_wr16(d, R8169_INTRMIT, 0);             /* no interrupt coalescing */
}

static void rtl_cfg_8168cp(driver_nic_rtl8169_dev_t *d) {          /* [r8169:3043-3050] */
    rtl_mod8(d, R8169_CONFIG1, R8169_CFG1_SPDDOWN, 0);
    rtl_mod8(d, R8169_CONFIG3, 0, R8169_CFG3_BEACON);
    rtl_clkreq_disable(d);
}
static void rtl_cfg_8168f(driver_nic_rtl8169_dev_t *d) {           /* [r8169:3211-3232] */
    rtl_eri_write(d, 0xc0, ERI_MASK_0011, 0);
    rtl_eri_write(d, 0xb8, ERI_MASK_1111, 0);
    rtl_fifo_size(d, 0x10, 0x10, 0x02, 0x06);
    rtl_reset_packet_filter(d);
    rtl_eri_mod(d, 0x1b0, 1u << 4, 0);
    rtl_eri_mod(d, 0x1d0, (1u << 4) | (1u << 1), 0);
    rtl_eri_write(d, 0xcc, ERI_MASK_1111, 0x50);
    rtl_eri_write(d, 0xd0, ERI_MASK_1111, 0x60);
    rtl_clkreq_disable(d);
    rtl_mod8(d, R8169_MCU, 0, R8169_MCU_NOW_OOB);
    rtl_mod8(d, R8169_DLLPR, R8169_DLLPR_PFM_EN, 0);
    rtl_mod32(d, R8169_MISC, R8169_MISC_PWM_EN, 0);
    rtl_mod8(d, R8169_CONFIG5, 0, R8169_CFG5_SPIEN);
}
static void rtl_cfg_8168g(driver_nic_rtl8169_dev_t *d) {          /* [r8169:3266-3287] */
    rtl_fifo_size(d, 0x08, 0x10, 0x02, 0x06);
    rtl_pause_thresholds(d, 0x38, 0x48);
    rtl_aspm_latency(d, 0x27);
    rtl_reset_packet_filter(d);
    rtl_eri_write(d, 0x2f8, ERI_MASK_0011, 0x1d8f);
    rtl_rxdv_gate(d, 0);
    rtl_eri_write(d, 0xc0, ERI_MASK_0011, 0);
    rtl_eri_write(d, 0xb8, ERI_MASK_0011, 0);
    rtl_eri_mod(d, 0x2fc, 0x01, 0x06);       /* w0w1(0x2fc, 0x01, 0x06) [r8169:991-996] */
    rtl_eri_mod(d, 0x1b0, 0, 1u << 12);
    rtl_l2l3_disable(d);
}
static void rtl_cfg_8168h(driver_nic_rtl8169_dev_t *d) {          /* [r8169:3393-3452] */
    rtl_fifo_size(d, 0x08, 0x10, 0x02, 0x06);
    rtl_pause_thresholds(d, 0x38, 0x48);
    rtl_aspm_latency(d, 0x27);
    rtl_reset_packet_filter(d);
    rtl_eri_mod(d, 0xdc, 0x001c, 0);
    rtl_eri_write(d, 0x5f0, ERI_MASK_0011, 0x4f87);
    rtl_rxdv_gate(d, 0);
    rtl_eri_write(d, 0xc0, ERI_MASK_0011, 0);
    rtl_eri_write(d, 0xb8, ERI_MASK_0011, 0);
    rtl_mod8(d, R8169_DLLPR, 0, R8169_DLLPR_PFM_EN);
    rtl_mod8(d, R8169_MISC_1, 0, R8169_MISC_1_PFM_D3COLD);
    rtl_mod8(d, R8169_DLLPR, 0, R8169_DLLPR_TX10M);
    rtl_eri_mod(d, 0x1b0, 0, 1u << 12);
    rtl_l2l3_disable(d);
    /* rg_saw_cnt step needs a paged PHY read of register 0x13 and is skipped;
     * the remaining MAC OCP writes do not depend on it [r8169:3443-3451]. */
    rtl_ocp_mod(d, 0xe056, 0x00f0, 0x0070);
    rtl_ocp_mod(d, 0xe052, 0x6000, 0x8008);
    rtl_ocp_mod(d, 0xe0d6, 0x01ff, 0x017f);
    rtl_ocp_mod(d, 0xd420, 0x0fff, 0x047f);
    rtl_ocp_write(d, 0xe63e, 0x0001);
    rtl_ocp_write(d, 0xe63e, 0x0000);
    rtl_ocp_write(d, 0xc094, 0x0000);
    rtl_ocp_write(d, 0xc09e, 0x0000);
}
static void rtl_cfg_8168ep(driver_nic_rtl8169_dev_t *d) {          /* [r8169:3454-3479] */
    rtl_fifo_size(d, 0x08, 0x10, 0x02, 0x06);
    rtl_pause_thresholds(d, 0x2f, 0x5f);
    rtl_aspm_latency(d, 0x27);
    rtl_reset_packet_filter(d);
    rtl_eri_write(d, 0x5f0, ERI_MASK_0011, 0x4f87);
    rtl_rxdv_gate(d, 0);
    rtl_eri_write(d, 0xc0, ERI_MASK_0011, 0);
    rtl_eri_write(d, 0xb8, ERI_MASK_0011, 0);
    rtl_eri_mod(d, 0x2fc, 0x01, 0x06);
    rtl_mod8(d, R8169_DLLPR, 0, R8169_DLLPR_TX10M);
    rtl_l2l3_disable(d);
}

static void rtl_cfg_8168ep_x(driver_nic_rtl8169_dev_t *d) {         /* [r8169:3481-3500] */
    rtl_cfg_8168ep(d);
    rtl_mod8(d, R8169_DLLPR, 0, R8169_DLLPR_PFM_EN);
    rtl_mod8(d, R8169_MISC_1, 0, R8169_MISC_1_PFM_D3COLD);
    rtl_ocp_mod(d, 0xd3e2, 0x0fff, 0x0271);
    rtl_ocp_mod(d, 0xd3e4, 0x00ff, 0);
    rtl_ocp_mod(d, 0xe860, 0, 0x0080);
}
static void rtl_cfg_8117(driver_nic_rtl8169_dev_t *d) {              /* [r8169:3502-3560] */
    rtl_fifo_size(d, 0x08, 0x10, 0x02, 0x06);
    rtl_pause_thresholds(d, 0x2f, 0x5f);
    rtl_aspm_latency(d, 0x27);
    rtl_reset_packet_filter(d);
    rtl_eri_mod(d, 0xd4, 0x0010, 0);
    rtl_eri_write(d, 0x5f0, ERI_MASK_0011, 0x4f87);
    rtl_rxdv_gate(d, 0);
    rtl_eri_write(d, 0xc0, ERI_MASK_0011, 0);
    rtl_eri_write(d, 0xb8, ERI_MASK_0011, 0);
    rtl_mod8(d, R8169_DLLPR, 0, R8169_DLLPR_PFM_EN);
    rtl_mod8(d, R8169_MISC_1, 0, R8169_MISC_1_PFM_D3COLD);
    rtl_mod8(d, R8169_DLLPR, 0, R8169_DLLPR_TX10M);
    rtl_eri_mod(d, 0x1b0, 0, 1u << 12);
    rtl_l2l3_disable(d);
    rtl_ocp_mod(d, 0xe056, 0x00f0, 0x0070);
    rtl_ocp_write(d, 0xea80, 0x0003);
    rtl_ocp_mod(d, 0xe052, 0, 0x0009);
    rtl_ocp_mod(d, 0xd420, 0x0fff, 0x047f);
    rtl_ocp_write(d, 0xe63e, 0x0001);
    rtl_ocp_write(d, 0xe63e, 0x0000);
    rtl_ocp_write(d, 0xc094, 0x0000);
    rtl_ocp_write(d, 0xc09e, 0x0000);
    /* The 8117 is the one revision whose PHY-MCU firmware is applied by the
     * mainline driver at this point; it is not ported here (file header). */
}

/* RTL8168 / 810x: MaxTxPacketSize, then the per-revision MAC setup, then
 * interrupt coalescing off [r8169:3899-3910, 3823-3871]. */
static void rtl_cfg_8168(driver_nic_rtl8169_dev_t *d) {
    /* MTPS counts 128-byte units and 000000 is reserved (its power-on
     * value): "the driver must set to a value other than 0 for correct
     * operation" [8111B DS 2.21].  0x3f = 8064 >> 7 on the earlier
     * revisions; 0x27 caps early transmit from the 8111E-VL on [r8169:230-237]. */
    rtl_wr8(d, R8169_MTPS, d->evl_up ? 0x27 : 0x3f);
    d->offload_tx_max = (u32)(d->evl_up ? 0x27 : 0x3f) * 128u;
    switch (d->ver) {
    case RTLV_8102E_A:                                           /* [r8169:3562-3589] */
        rtl_aspm_latency(d, 0x27);
        rtl_wr8(d, R8169_DBG_REG, R8169_DBG_FIX_NAK_1);
        rtl_wr8(d, R8169_CONFIG1, R8169_CFG1_LEDS1 | R8169_CFG1_LEDS0 | R8169_CFG1_SPDDOWN |
                                R8169_CFG1_MEMMAP | R8169_CFG1_IOMAP | R8169_CFG1_VPD | R8169_CFG1_PMEN);
        rtl_mod8(d, R8169_CONFIG3, 0, R8169_CFG3_BEACON);
        if ((rtl_rd8(d, R8169_CONFIG1) & R8169_CFG1_LEDS0) &&
            (rtl_rd8(d, R8169_CONFIG1) & R8169_CFG1_LEDS1))
            rtl_mod8(d, R8169_CONFIG1, 0, R8169_CFG1_LEDS0);
        break;
    case RTLV_8102E_B:                                           /* [r8169:3591-3604] */
    case RTLV_8102E_3103E:
        rtl_aspm_latency(d, 0x27);
        rtl_wr8(d, R8169_CONFIG1, R8169_CFG1_MEMMAP | R8169_CFG1_IOMAP | R8169_CFG1_VPD | R8169_CFG1_PMEN);
        rtl_mod8(d, R8169_CONFIG3, 0, R8169_CFG3_BEACON);
        break;
    case RTLV_8168B_A:                                           /* [r8169:3038-3041] */
    case RTLV_8168B_B:
    case RTLV_8401:                                              /* [r8169:3606-3617] */
        rtl_mod8(d, R8169_CONFIG3, 0, R8169_CFG3_BEACON);
        break;
    case RTLV_8168CP_A:                                          /* [r8169:3052-3067] */
    case RTLV_8168C_A:                                           /* [r8169:3086-3101] */
        rtl_aspm_latency(d, 0x27);
        rtl_wr8(d, R8169_DBG_REG, 0x06 | R8169_DBG_FIX_NAK_1 | R8169_DBG_FIX_NAK_2);
        rtl_cfg_8168cp(d);
        break;
    case RTLV_8168C_B:                                           /* [r8169:3103-3115] */
    case RTLV_8168C_C:
    case RTLV_8168C_D:                                           /* [r8169:3117-3122] */
        rtl_aspm_latency(d, 0x27);
        rtl_cfg_8168cp(d);
        break;
    case RTLV_8168CP_B:                                          /* [r8169:3069-3074] */
        rtl_aspm_latency(d, 0x27);
        rtl_mod8(d, R8169_CONFIG3, 0, R8169_CFG3_BEACON);
        break;
    case RTLV_8168CP_C:                                          /* [r8169:3076-3084] */
        rtl_aspm_latency(d, 0x27);
        rtl_mod8(d, R8169_CONFIG3, 0, R8169_CFG3_BEACON);
        rtl_wr8(d, R8169_DBG_REG, 0x20);      /* undocumented value, comment "Magic." [r8169:3082-3083] */
        break;
    case RTLV_8168D_A:                                           /* [r8169:3124-3145] */
    case RTLV_8168D_B:
    case RTLV_8168DP_B:
        rtl_aspm_latency(d, 0x27);
        rtl_clkreq_disable(d);
        break;
    case RTLV_8168DP_A:
        /* 8168DP revision 4 asks for clock request ENABLED [r8169:3144];
         * kept disabled here like on every other revision (see rtl_aspm_clkreq_off). */
        rtl_aspm_latency(d, 0x27);
        break;
    case RTLV_8105E_A:                                          /* [r8169:3619-3650] */
    case RTLV_8105E_B:
        /* force LAN out of ASPM when RX / TX are not idle */
        rtl_mod32(d, R8169_FUNCEVENT, 0x002800u, 0);
        /* disable the early tally counter */
        rtl_mod32(d, R8169_FUNCEVENT, 0, 0x010000u);
        rtl_mod8(d, R8169_MCU, R8169_MCU_EN_NDP | R8169_MCU_EN_OOB_RST, 0);
        rtl_mod8(d, R8169_DLLPR, R8169_DLLPR_PFM_EN, 0);
        rtl_l2l3_disable(d);
        break;
    case RTLV_8168E_A:                                           /* [r8169:3147-3176] */
    case RTLV_8168E_B:
        rtl_aspm_latency(d, 0x27);
        rtl_clkreq_disable(d);
        rtl_mod32(d, R8169_MISC, R8169_MISC_TXPLA_RST, 0);     /* reset TX FIFO pointer */
        rtl_mod32(d, R8169_MISC, 0, R8169_MISC_TXPLA_RST);
        rtl_mod8(d, R8169_CONFIG5, 0, R8169_CFG5_SPIEN);
        break;
    case RTLV_8168EVL:                                           /* [r8169:3178-3209] */
        rtl_aspm_latency(d, 0x27);
        rtl_eri_write(d, 0xc0, ERI_MASK_0011, 0);
        rtl_eri_write(d, 0xb8, ERI_MASK_1111, 0);
        rtl_fifo_size(d, 0x10, 0x10, 0x02, 0x06);
        rtl_eri_mod(d, 0x1d0, 1u << 1, 0);
        rtl_reset_packet_filter(d);
        rtl_eri_mod(d, 0x1b0, 1u << 4, 0);
        rtl_eri_write(d, 0xcc, ERI_MASK_1111, 0x50);
        rtl_eri_write(d, 0xd0, ERI_MASK_1111, 0x07ff0060);
        rtl_clkreq_disable(d);
        rtl_mod8(d, R8169_MCU, 0, R8169_MCU_NOW_OOB);
        rtl_mod8(d, R8169_DLLPR, R8169_DLLPR_PFM_EN, 0);
        rtl_mod32(d, R8169_MISC, R8169_MISC_PWM_EN, 0);
        rtl_mod8(d, R8169_CONFIG5, 0, R8169_CFG5_SPIEN);
        break;
    case RTLV_8168F_A:                                           /* [r8169:3211-3248] */
    case RTLV_8168F_B:
        rtl_aspm_latency(d, 0x27);
        rtl_cfg_8168f(d);
        break;
    case RTLV_8411:                                              /* [r8169:3250-3264] */
        rtl_aspm_latency(d, 0x27);
        rtl_cfg_8168f(d);
        rtl_l2l3_disable(d);
        break;
    case RTLV_8402:                                              /* [r8169:3652-3678] */
        rtl_aspm_latency(d, 0x27);
        rtl_mod32(d, R8169_FUNCEVENT, 0x002800u, 0);
        rtl_mod8(d, R8169_MCU, 0, R8169_MCU_NOW_OOB);
        rtl_fifo_size(d, 0x00, 0x00, 0x02, 0x06);
        rtl_reset_packet_filter(d);
        rtl_eri_write(d, 0xc0, ERI_MASK_0011, 0);
        rtl_eri_write(d, 0xb8, ERI_MASK_0011, 0);
        rtl_eri_mod(d, 0x0d4, 0x0e00u, 0xff00u);
        rtl_eri_write(d, 0x1b0, ERI_MASK_0011, 0);        /* EEE off */
        rtl_l2l3_disable(d);
        break;
    case RTLV_8106E:                                             /* [r8169:3680-3698] */
        rtl_mod32(d, R8169_FUNCEVENT, 0x002800u, 0);
        rtl_mod32(d, R8169_MISC, R8169_MISC_DIS_LAN_EN, R8169_MISC_EARLY_TALLY);
        rtl_mod8(d, R8169_MCU, R8169_MCU_EN_NDP | R8169_MCU_EN_OOB_RST, 0);
        rtl_mod8(d, R8169_DLLPR, 0, R8169_DLLPR_PFM_EN);
        rtl_aspm_latency(d, 0x2f);        /* L0 7us, L1 32us: needed for link-up detection */
        rtl_eri_write(d, 0x1d0, ERI_MASK_0011, 0);
        rtl_eri_write(d, 0x1b0, ERI_MASK_0011, 0);        /* EEE off */
        rtl_l2l3_disable(d);
        break;
    case RTLV_8168G:                                             /* [r8169:3289-3318] */
    case RTLV_8168GU:
    case RTLV_8106EUS:
    case RTLV_8411B:
        /* 8411B additionally needs a Realtek-provided PHY / MAC OCP fix
         * after a PHY power-down [r8169:3366-3390]; not ported. */
        rtl_cfg_8168g(d);
        break;
    case RTLV_8168H:                                             /* [r8169:3929-3963]: 8168H and 8107E */
    case RTLV_8107E:
        rtl_cfg_8168h(d);
        break;
    case RTLV_8168EP:
        rtl_cfg_8168ep_x(d);
        break;
    case RTLV_8168FP:
    case RTLV_8117:
        rtl_cfg_8117(d);
        break;
    default:
        break;
    }
    rtl_wr16(d, R8169_INTRMIT, 0);            /* no interrupt coalescing */
}

/* RTL8125 family: common block [r8169:3705-3776], then the per-revision
 * front [r8169:3778-3897]. */
static void rtl_cfg_8125_common(driver_nic_rtl8169_dev_t *d) {
    int v8126 = (d->ver >= RTLV_8126A);
    rtl_l2l3_disable(d);
    rtl_wr16(d, 0x382, 0x221b);
    /* 0x4500 (RSS control) and 0x4800 (RX queue count) are written by the
     * multi-queue setup, which runs right after this function. */
    rtl_ocp_mod(d, 0xd40a, 0x0010, 0);                 /* disable UPS */
    rtl_mod8(d, R8169_CONFIG1, 0, 0x10);
    rtl_ocp_write(d, 0xc140, 0xffff);
    rtl_ocp_write(d, 0xc142, 0xffff);
    rtl_ocp_mod(d, 0xd3e2, 0x0fff, 0x03a9);
    rtl_ocp_mod(d, 0xd3e4, 0x00ff, 0);
    rtl_ocp_mod(d, 0xe860, 0, 0x0080);
    rtl_ocp_mod(d, 0xeb58, 0x0001, 0);                 /* legacy TX descriptor format */
    if (v8126) rtl_mod8(d, 0xD8, 0, 0x02);
    if (v8126) rtl_ocp_mod(d, 0xe614, 0x0700, 0x0400);
    else if (d->ver == RTLV_8125B) rtl_ocp_mod(d, 0xe614, 0x0700, 0x0200);
    else rtl_ocp_mod(d, 0xe614, 0x0700, 0x0300);
    if (d->ver == RTLV_8125B) rtl_ocp_mod(d, 0xe63e, 0x0c30, 0);
    else rtl_ocp_mod(d, 0xe63e, 0x0c30, 0x0020);
    rtl_ocp_mod(d, 0xc0b4, 0, 0x000c);
    rtl_ocp_mod(d, 0xeb6a, 0x00ff, 0x0033);
    rtl_ocp_mod(d, 0xeb50, 0x03e0, 0x0040);
    rtl_ocp_mod(d, 0xe056, 0x00f0, 0x0030);
    rtl_ocp_mod(d, 0xe040, 0x1000, 0);
    rtl_ocp_mod(d, 0xea1c, 0x0003, 0x0001);
    if (v8126) rtl_ocp_mod(d, 0xea1c, 0x0300, 0);
    else rtl_ocp_mod(d, 0xea1c, 0x0004, 0);
    rtl_ocp_mod(d, 0xe0c0, 0x4f0f, 0x4403);
    rtl_ocp_mod(d, 0xe052, 0x0080, 0x0068);
    rtl_ocp_mod(d, 0xd430, 0x0fff, 0x047f);
    rtl_ocp_mod(d, 0xea1c, 0x0004, 0);
    rtl_ocp_mod(d, 0xeb54, 0, 0x0001);
    rtl_spin(2000);
    rtl_ocp_mod(d, 0xeb54, 0x0001, 0);
    rtl_mod16(d, 0x1880, 0, 0x0030);
    rtl_ocp_write(d, 0xe098, 0xc302);
    for (u32 i = 0; i < 1000; i++) {                   /* wait PHY-perf update done [r8169:3700-3703, 3768] */
        if (!(rtl_ocp_read(d, 0xe00e) & 0x2000u)) break;
        rtl_spin(50);
    }
    /* EEE (802.3az) MAC setup and the EEE TX-idle timer are left out: EEE
     * needs a matching PHY advertisement, which this driver does not program. */
    rtl_rxdv_gate(d, 0);
}
static void rtl_cfg_8125(driver_nic_rtl8169_dev_t *d) {
    /* INT_CFG0 = 0 keeps the single-vector interrupt model [r8169:3877]. */
    rtl_wr8(d, R8169_INT_CFG0, 0);
    /* interrupt coalescing off [r8169:3879-3894]; for 8125BP/D the range of
     * their coalescing generation [r8125 r8125_n.c:4649-4664]. */
    if (d->ver == RTLV_8125A || d->ver == RTLV_8125BP || d->ver == RTLV_8125D) {
        for (u32 a = 0xA00; a < 0xB00; a += 4) rtl_wr32(d, a, 0);
    } else {
        for (u32 a = 0xA00; a < 0xA80; a += 4) rtl_wr32(d, a, 0);
        rtl_wr16(d, R8169_INT_CFG1, 0);
    }
    if (d->ver >= RTLV_8126A) rtl_aspm_latency(d, 0x27);
    rtl_cfg_8125_common(d);
}

/* ---- Receive configuration ---------------------------------------- */
/* Base RxConfig per generation [r8169:2485-2513]. */
static u32 rtl_rxcfg_base(const driver_nic_rtl8169_dev_t *d) {
    u16 v = d->ver;
    if (v <= RTLV_8169SC_B || (v >= RTLV_8101E && v <= RTLV_8168B_B))
        return R8169_RX_FIFO_THRESH | R8169_RX_DMA_BURST;
    if ((v >= RTLV_8168CP_A && v <= RTLV_8168CP_C) ||
        (v >= RTLV_8168EVL && v <= RTLV_8168F_B) || v == RTLV_8411)
        return R8169_RX128_INT_EN | R8169_RX_MULTI_EN | R8169_RX_DMA_BURST;
    if (v >= RTLV_8168G && v <= RTLV_8117)
        return R8169_RX128_INT_EN | R8169_RX_MULTI_EN | R8169_RX_DMA_BURST | R8169_RX_EARLY_OFF;
    if (v >= RTLV_8125A)
        return R8169_RX_FETCH_DFLT | R8169_RX_DMA_BURST |
               ((v == RTLV_8125A) ? 0u : (u32)R8169_RX_EARLY_OFF /* RX_PAUSE_SLOT_ON on 8125B+ [r8169:200] */);
    return R8169_RX128_INT_EN | R8169_RX_DMA_BURST;
}

/* Descriptor layout in use, and where the RSS hash is written back. */
static void rtl_rx_layout(driver_nic_rtl8169_dev_t *d) {
    switch (d->rx_desc_type) {
    default:
    case R8169_RXD_LEGACY: d->rx_desc_size = 16; d->rx_off_opts1 = 0;  d->rx_off_opts2 = 4;  d->rx_off_addr = 8;  d->rx_off_hash = 0;  break;
    case R8169_RXD_V2:     d->rx_desc_size = 32; d->rx_off_opts1 = 0;  d->rx_off_opts2 = 4;  d->rx_off_addr = 8;  d->rx_off_hash = 20; break;
    case R8169_RXD_V3:     d->rx_desc_size = 32; d->rx_off_opts1 = 28; d->rx_off_opts2 = 24; d->rx_off_addr = 16; d->rx_off_hash = 8;  break;
    case R8169_RXD_V4:     d->rx_desc_size = 16; d->rx_off_opts1 = 12; d->rx_off_opts2 = 8;  d->rx_off_addr = 0;  d->rx_off_hash = 4;  break;
    }
    d->rx_descs_per_q = (u16)((d->num_rx_queues > 1) ? R8169_RXQ_DESCS : R8169_RX_DESCS);
}

/* Full RxConfig: generation base, descriptor-format bits for multi-queue,
 * error / runt frames not accepted, and the accept bits from rtl_set_rx_mode
 * [r8169:1692-1710, 2786-2824]. */
static void rtl_apply_rxcfg(driver_nic_rtl8169_dev_t *d) {
    u32 rcr = rtl_rxcfg_base(d);
    if (d->num_rx_queues > 1) {
        if (d->rx_desc_type == R8169_RXD_V3) rcr |= R8169_RX_DESC_V3;                       /* 8125B */
        else if (d->rx_desc_type == R8169_RXD_V4) rcr &= ~R8169_RX_DESC_V3;                  /* 8125BP/D, 8126A */
        else rcr = (rcr & ~(1u << 14) /* Rx_Single_fetch_V2 */) | R8169_RX_DESC_V3 /* RxCfg_rx_desc_v2_en */;
    }
    /* Error and runt frames are not accepted; the accept bits and the
     * multicast table come from rtl_set_rx_mode. */
    rtl_wr32(d, R8169_RXCONFIG, rcr & ~(R8169_RX_ACC_ERR | R8169_RX_ACC_RUNT | 0x0fu));
    rtl_set_rx_mode(d, NULL, 0);
}

/* Multi-queue + RSS are brought up by default on the chips that have them;
 * rtl8169_set_multiqueue() switches the layout off, for hardware bring-up on
 * a machine where the unverified multi-queue path misbehaves. */
static u8 g_rtl8169_multiqueue = 1;

static int rtl_rx_bufs_ensure(driver_nic_rtl8169_dev_t *d, u32 need);

static u32 rtl_log2(u32 v) {        /* v is 1, 2 or 4 here */
    return (v >= 4) ? 2u : (v == 2) ? 1u : 0u;
}

/* ---- Multi-queue + RSS ---------------------------------------------- */
/* RSS control layout, identical on both families that have it
 * [r8168 r8168_rss.c:38-49, 111-129; r8125 r8125_rss.c:38-52, 121-150] */
#define R8169_RSS_TCP4     (1u << 0)
#define R8169_RSS_IP4      (1u << 1)
#define R8169_RSS_TCP6     (1u << 2)
#define R8169_RSS_IP6      (1u << 3)
#define R8169_RSS_IP6E     (1u << 4)
#define R8169_RSS_TCP6E    (1u << 5)
#define R8169_RSS_QUAD_CPU (1u << 16)    /* 8168H: four-queue CPU enable */
#define R8169_RSS_TYPES    (R8169_RSS_TCP4 | R8169_RSS_IP4 | R8169_RSS_TCP6 | R8169_RSS_IP6 | R8169_RSS_IP6E | R8169_RSS_TCP6E)
#define R8169_QNUM_MASK    0x1cu        /* bits 2..4 of the RX queue-count field: log2(queues) << 2 */

/* TCP over IPv4 / IPv6 plus the IPv4 / IPv6 header hash: the input set both
 * vendor drivers program by default (UDP hashing stays off - the vendor
 * r8125 driver makes it optional, the 8168 driver has no UDP bits at all). */
static u32 rtl_rss_ctrl_value(u32 nq, int is8125) {
    u32 c = R8169_RSS_TYPES | (7u << 8);            /* log2(128 entries) */
    if (is8125) c |= (u32)(rtl_log2(nq) & 7) << 16;
    else if (nq > 3) c |= R8169_RSS_QUAD_CPU;
    return c;
}
static u32 rtl_rss_ctrl_read(driver_nic_rtl8169_dev_t *d) {
    return d->is8125 ? rtl_rd32(d, R8125_RSS_CTRL) : rtl_eri_read(d, R8169H_ERI_RSS_CTRL);
}
static void rtl_rss_ctrl_write(driver_nic_rtl8169_dev_t *d, u32 v) {
    if (d->is8125) rtl_wr32(d, R8125_RSS_CTRL, v);
    else rtl_eri_write(d, R8169H_ERI_RSS_CTRL, ERI_MASK_1111, v);
}
static u32 rtl_key_word(int i) {
    return (u32)g_rtl8169_rss_key[i * 4] | ((u32)g_rtl8169_rss_key[i * 4 + 1] << 8) |
           ((u32)g_rtl8169_rss_key[i * 4 + 2] << 16) | ((u32)g_rtl8169_rss_key[i * 4 + 3] << 24);
}
static u32 rtl_key_read(driver_nic_rtl8169_dev_t *d, int i) {
    return d->is8125 ? rtl_rd32(d, R8125_RSS_KEY + (u32)i * 4u)
                     : rtl_eri_read(d, R8169H_ERI_RSS_KEY + (u32)i * 4u);
}
/* RX queue count: Q_NUM_CTRL on 8125 [r8125 r8125_n.c:17227-17241], the
 * ERI word at 0xC0 on 8168H [r8168 r8168_n.c:5927-5947]. */
static void rtl_qnum_write(driver_nic_rtl8169_dev_t *d, u32 nq) {
    u32 f = (u32)(rtl_log2(nq) & 7) << 2;
    if (d->is8125) {
        u16 q = rtl_rd16(d, R8125_QNUM);
        rtl_wr16(d, R8125_QNUM, (u16)((q & ~(u16)R8169_QNUM_MASK) | (u16)f));
    } else {
        u32 q = rtl_eri_read(d, R8169H_ERI_QNUM);
        rtl_eri_write(d, R8169H_ERI_QNUM, ERI_MASK_0011, (q & ~R8169_QNUM_MASK) | f);
    }
}
static u32 rtl_qnum_read(driver_nic_rtl8169_dev_t *d) {
    u32 v = d->is8125 ? (u32)rtl_rd16(d, R8125_QNUM) : rtl_eri_read(d, R8169H_ERI_QNUM);
    return v & R8169_QNUM_MASK;
}
/* Redirection table: 8125 stores one 8-bit queue index per entry, four per
 * dword at 0x4700 [r8125 r8125_rss.c:322-343]; 8168H keeps it as a 256-bit
 * bitmap in eight dwords at 0x90, queue bit 0 of entry i in dword i/32 and
 * queue bit 1 in dword i/32 + 4 [r8168 r8168_rss.c:254-282, r8168.h:1316]. */
static void rtl_reta_build(driver_nic_rtl8169_dev_t *d, u32 nq, u32 w[32]) {
    for (u32 i = 0; i < 32; i++) w[i] = 0;
    if (d->is8125) {
        for (u32 i = 0; i < R8169_RETA_ENTRIES; i++) {
            u8 q = (u8)(i % nq);
            d->reta_shadow[i] = q;
            w[i / 4] |= (u32)q << (8 * (i % 4));
        }
    } else {
        for (u32 i = 0; i < R8169_RETA_ENTRIES; i++) {
            u8 q = (u8)(i % nq);
            d->reta_shadow[i] = q;
            u32 bit = 1u << (i % 32);
            if (q & 1) w[i / 32] |= bit;
            if ((q & 2) && nq > 3) w[i / 32 + 4] |= bit;
        }
    }
}
static u32 rtl_reta_read(driver_nic_rtl8169_dev_t *d, u32 i) {
    return d->is8125 ? rtl_rd32(d, R8125_RSS_RETA + i * 4u) : rtl_rd32(d, R8169H_RSS_INDIR + i * 4u);
}
static u32 rtl_reta_count(driver_nic_rtl8169_dev_t *d) { return d->is8125 ? 32u : 8u; }

/* Program key, redirection table, hash input set and queue count.
 *
 * Multi-queue is only claimed when the two registers that the reference
 * drivers do READ back - the RSS control register [r8125 r8125_rss.c:230,
 * r8168 r8168_rss.c:176] and the RX queue-count register [r8125
 * r8125_n.c:17235, r8168 r8168_n.c:5943] - return exactly what was
 * written.  The hash key and the redirection table are also read back,
 * but only as a diagnostic (rss_ro_ok): no reference driver ever reads
 * those two, so their readability is not a fact this driver can assume
 * and a mismatch there must not switch a working chip to one queue.
 * Enable order follows the vendor drivers: RSS first, queue count after
 * [r8125 r8125_n.c:17361-17363; r8168 r8168_n.c:30237-30246]. */
static int rtl_mq_program(driver_nic_rtl8169_dev_t *d, u32 nq) {
    u32 w[32];
    int ok = 1;
    for (int i = 0; i < R8169_RSS_KEY_LEN / 4; i++) {
        u32 v = rtl_key_word(i);
        if (d->is8125) rtl_wr32(d, R8125_RSS_KEY + (u32)i * 4u, v);
        else rtl_eri_write(d, R8169H_ERI_RSS_KEY + (u32)i * 4u, ERI_MASK_1111, v);
    }
    rtl_reta_build(d, nq, w);
    for (u32 i = 0; i < rtl_reta_count(d); i++) {
        if (d->is8125) rtl_wr32(d, R8125_RSS_RETA + i * 4u, w[i]);
        else rtl_wr32(d, R8169H_RSS_INDIR + i * 4u, w[i]);
    }
    u32 ctrl = rtl_rss_ctrl_value(nq, d->is8125);
    rtl_rss_ctrl_write(d, ctrl);
    rtl_qnum_write(d, nq);

    if ((rtl_rss_ctrl_read(d) & ctrl) != ctrl) ok = 0;
    if (rtl_qnum_read(d) != (u32)((rtl_log2(nq) & 7) << 2)) ok = 0;

    int ro = 1;                       /* diagnostic only, see above */
    for (int i = 0; i < R8169_RSS_KEY_LEN / 4; i++)
        if (rtl_key_read(d, i) != rtl_key_word(i)) ro = 0;
    for (u32 i = 0; i < rtl_reta_count(d); i++)
        if (rtl_reta_read(d, i) != w[i]) ro = 0;
    d->rss_ro_ok = (u8)ro;
    return ok;
}
static void rtl_mq_off(driver_nic_rtl8169_dev_t *d) {
    rtl_rss_ctrl_write(d, 0);
    rtl_qnum_write(d, 1);
}

/* The 8125 queue-count and RSS registers live at 0x4500..0x4801 of BAR0
 * [r8125 r8125.h:1525-1573].  They are touched only when the BAR is long
 * enough to contain them - an access past the BAR would reach whatever
 * device is mapped next, not this chip.  On 8168H the same registers sit
 * at 0xB8 / 0xC0, inside every window [r8168 r8168.h:1700-1720]. */
static int rtl_mq_regs_reachable(const driver_nic_rtl8169_dev_t *d) {
    if (!d->is8125) return 1;
    return d->regs_mmio && d->bar_size >= 0x4900u;
}

/* Decide the queue layout for this bring-up and record it. */
static void rtl_mq_apply(driver_nic_rtl8169_dev_t *d) {
    int reach = rtl_mq_regs_reachable(d);
    int mq = (d->mq_capable && reach && g_rtl8169_multiqueue) ? rtl_mq_program(d, R8169_MAX_RXQ) : 0;
    u32 ctrl = rtl_rss_ctrl_value(R8169_MAX_RXQ, d->is8125);
    if (mq && rtl_rx_bufs_ensure(d, (u32)R8169_MAX_RXQ * R8169_RXQ_DESCS) != 0) mq = 0;
    if (!mq) {
        if (reach) rtl_mq_off(d);      /* unreachable: the reset above left them at default */
        ctrl = 0;
    }
    d->num_rx_queues = (u8)(mq ? R8169_MAX_RXQ : 1);
    d->num_tx_queues = 1;
    d->rss_enabled = (u8)mq;
    d->rss_table_size = (u8)(mq ? R8169_RETA_ENTRIES : 0);
    d->rss_key_len = (u8)(mq ? R8169_RSS_KEY_LEN : 0);
    d->rss_type = ctrl;
    if (!mq) d->rx_desc_type = R8169_RXD_LEGACY;
    else if (d->ver == RTLV_8168H) d->rx_desc_type = R8169_RXD_V2;
    else if (d->ver == RTLV_8125B) d->rx_desc_type = R8169_RXD_V3;
    else d->rx_desc_type = R8169_RXD_V4;
    /* The 16-byte V4 descriptor also needs EnableRxDescV4_0 at register 0xD8
     * [r8125 r8125_n.c:17474-17480]. */
    if (d->rx_desc_type == R8169_RXD_V4) rtl_mod8(d, 0xD8, 0x01, 0);
    else if (d->is8125) rtl_mod8(d, 0xD8, 0, 0x01);
    rtl_rx_layout(d);
    d->last_hash = 0;
    d->last_hash_q = 0;
}

/* ================================================================== */
/* Descriptor rings                                                    */
/* ================================================================== */
#define R8169_TX_RING_BYTES  ((u32)R8169_TX_DESCS * 16u)
#define R8169_RX_RING_BYTES  ((u32)R8169_MAX_RXQ * R8169_RXQ_DESCS * 32u)   /* largest layout: 4 x 32 x 32 bytes = one page */

/* Address of RX descriptor `idx` of queue `q`.  8168H keeps all four queues
 * in ONE array with the queues interleaved [r8168 r8168.h:2535-2552]; 8125
 * gives every queue its own ring behind its own base register [r8125
 * r8125_n.c:14169-14173, 17997-17999]. */
static volatile u8 *rtl_rx_desc(const driver_nic_rtl8169_dev_t *d, u32 q, u32 idx) {
    u32 n = (d->num_rx_queues > 1 && !d->is8125) ? idx * d->num_rx_queues + q
                                                : q * d->rx_descs_per_q + idx;
    return d->rx_descs + (u64)n * d->rx_desc_size;
}
static u8 *rtl_rx_buf(const driver_nic_rtl8169_dev_t *d, u32 q, u32 idx) {
    u32 n = (d->num_rx_queues > 1) ? q * R8169_RXQ_DESCS + idx : idx;
    return d->rx_bufs[n];
}

/* Hand a descriptor back to the chip: buffer address, barrier, then OWN +
 * buffer size (+ RingEnd on the last one of the ring) [r8169:3977-3985;
 * r8125 r8125_n.c:17949-17983]. */
static void rtl_rx_give(driver_nic_rtl8169_dev_t *d, u32 q, u32 idx) {
    volatile u8 *desc = rtl_rx_desc(d, q, idx);
    if (d->rx_desc_type <= R8169_RXD_V2) *(volatile u32 *)(desc + d->rx_off_opts2) = 0;
    *(volatile u64 *)(desc + d->rx_off_addr) = (u64)(uintptr_t)rtl_rx_buf(d, q, idx);
    __asm__ volatile("mfence" ::: "memory");
    *(volatile u32 *)(desc + d->rx_off_opts1) =
        R8169_D_OWN | ((idx == (u32)(d->rx_descs_per_q - 1)) ? R8169_D_EOR : 0u) | R8169_BUF_SIZE;
}
static int rtl_rx_bufs_ensure(driver_nic_rtl8169_dev_t *d, u32 need) {
    while (d->rx_buf_count < need) {
        void *p = rtl_dma_alloc(R8169_BUF_SIZE);
        if (!p) return -1;
        d->rx_bufs[d->rx_buf_count++] = (u8 *)p;
    }
    return 0;
}
static void rtl_rings_reset(driver_nic_rtl8169_dev_t *d) {
    memset((void *)d->tx_descs, 0, R8169_TX_RING_BYTES);
    memset((void *)d->rx_descs, 0, R8169_RX_RING_BYTES);
    d->tx_tail = 0;
    d->rx_rr = 0;
    for (u32 q = 0; q < d->num_rx_queues; q++) {
        d->rx_head[q] = 0;
        for (u32 i = 0; i < d->rx_descs_per_q; i++) rtl_rx_give(d, q, i);
    }
}

static int rtl_rings_alloc(driver_nic_rtl8169_dev_t *d) {
    /* Descriptor rings must be 256-byte aligned and the tally buffer
     * 64-byte aligned: whole frames satisfy both. */
    if (!d->tx_descs) d->tx_descs = (volatile u8 *)(uintptr_t)mem_pmm_alloc_frame();
    if (!d->rx_descs) d->rx_descs = (volatile u8 *)(uintptr_t)mem_pmm_alloc_frame();
    if (!d->counters) d->counters = (void *)(uintptr_t)mem_pmm_alloc_frame();
    if (!d->tx_descs || !d->rx_descs || !d->counters) return -1;
    /* Every DMA address is written as 64 bits, but the packet buffers are
     * reached through the same identity-mapped low memory as everywhere in
     * this kernel: a ring above 4 GiB means the low-memory assumption broke,
     * and the chip would DMA to nowhere. */
    if (((uintptr_t)d->tx_descs | (uintptr_t)d->rx_descs | (uintptr_t)d->counters) >> 32) return -1;
    memset(d->counters, 0, PMM_PAGE_SIZE);
    for (int i = 0; i < R8169_TX_DESCS; i++) {
        if (!d->tx_bufs[i]) d->tx_bufs[i] = (u8 *)rtl_dma_alloc(R8169_BUF_SIZE);
        if (!d->tx_bufs[i]) return -1;
    }
    return rtl_rx_bufs_ensure(d, (u32)((d->mq_capable && g_rtl8169_multiqueue) ? R8169_MAX_RXQ * R8169_RXQ_DESCS
                                                                               : R8169_RX_DESCS));
}

/* Ring base registers: high word first, then low [r8169:2756-2767].  8125
 * queues 2..4 have their own pair at 0x2100 + 8*(q-1) (TX) and
 * 0x4000 + 8*(q-1) (RX) [r8125 r8125_n.c:14141-14143, 14169-14173]. */
static void rtl_write_addr(driver_nic_rtl8169_dev_t *d, u32 lo_reg, u64 a) {
    rtl_wr32(d, lo_reg + 4, (u32)(a >> 32));
    rtl_wr32(d, lo_reg, (u32)a);
}
static void rtl_desc_addr_fill(driver_nic_rtl8169_dev_t *d) {
    rtl_write_addr(d, R8169_TXADDR_LO, (u64)(uintptr_t)d->tx_descs);
    if (d->num_rx_queues > 1 && d->is8125) {
        for (u32 q = 0; q < d->num_rx_queues; q++) {
            u32 reg = (q == 0) ? R8169_RXADDR_LO : R8125_RXQ1_LO + (u32)(q - 1) * 8u;
            rtl_write_addr(d, reg, (u64)(uintptr_t)(d->rx_descs + (u64)q * d->rx_descs_per_q * d->rx_desc_size));
        }
    } else {
        rtl_write_addr(d, R8169_RXADDR_LO, (u64)(uintptr_t)d->rx_descs);
    }
}

/* ================================================================== */
/* Interrupts                                                          */
/* ================================================================== */
/* Causes that may interrupt [r8169:5124-5133]. */
static u32 rtl_irq_mask_value(const driver_nic_rtl8169_dev_t *d) {
    u32 m = R8169_ISR_RXOK | R8169_ISR_RXERR | R8169_ISR_TXOK | R8169_ISR_TXERR | R8169_ISR_LINKCHG;
    if (d->ver <= RTLV_8169SC_B) m |= R8169_ISR_SYSE | R8169_ISR_RXFIFO;
    else if (d->ver == RTLV_8168B_A) m |= R8169_ISR_RXFIFO;      /* special workaround needed */
    return m;
}
static u32 rtl_events(driver_nic_rtl8169_dev_t *d) {    /* [r8169:1488-1494] */
    return d->is8125 ? rtl_rd32(d, R8169_ISR) : (u32)rtl_rd16(d, R8169_ISR);
}
/* RX queue 1..3 carry their own status / mask pair: 8168H 8-bit at
 * 0x86/0x87/0xC1 and 0x84/0x85/0xC0 [r8168 r8168.h:1311-1324, r8168_n.c:4570-4596],
 * 8125 16-bit at 0x802/0x800 + 4*(q-1) [r8125 r8125.h:1461-1469]. */
static const u8 g_rtl8169h_isr_reg[3] = { R8169H_ISR1, R8169H_ISR2, R8169H_ISR3 };
static const u8 g_rtl8169h_imr_reg[3] = { R8169H_IMR1, R8169H_IMR2, R8169H_IMR3 };
#define R8169_ISR1_BITS  (R8169_ISR1_RXOK | R8169_ISR1_RXDU)

static u32 rtl_qisr_read(driver_nic_rtl8169_dev_t *d, u32 q) {
    if (q == 0) return rtl_events(d);
    if (d->is8125) return rtl_rd16(d, R8125_ISR1 + (u32)(q - 1) * 4u);
    return rtl_rd8(d, g_rtl8169h_isr_reg[q - 1]);
}
static void rtl_qisr_ack(driver_nic_rtl8169_dev_t *d, u32 q, u32 v) {   /* write-1-to-clear */
    if (q == 0) {
        if (d->is8125) rtl_wr32(d, R8169_ISR, v);
        else rtl_wr16(d, R8169_ISR, (u16)v);
    } else if (d->is8125) {
        rtl_wr16(d, R8125_ISR1 + (u32)(q - 1) * 4u, (u16)v);
    } else {
        rtl_wr8(d, g_rtl8169h_isr_reg[q - 1], (u8)v);
    }
}
static void rtl_qimr_write(driver_nic_rtl8169_dev_t *d, u32 q, u32 v) {
    if (q == 0) {
        if (d->is8125) rtl_wr32(d, R8169_TXPOLL /* IntrMask_8125 */, v);
        else rtl_wr16(d, R8169_IMR, (u16)v);
    } else if (d->is8125) {
        rtl_wr16(d, R8125_IMR1 + (u32)(q - 1) * 4u, (u16)v);
    } else {
        rtl_wr8(d, g_rtl8169h_imr_reg[q - 1], (u8)v);
    }
}
static void rtl_irq_disable(driver_nic_rtl8169_dev_t *d) {
    for (u32 q = 0; q < R8169_MAX_RXQ && (q == 0 || d->num_rx_queues > 1); q++) rtl_qimr_write(d, q, 0);
}
/* Unmask according to the current routing.  While the poller has not yet
 * drained the rings (irq_rx_masked) the RX causes stay masked so a shared,
 * level-triggered INTx line is not held asserted by frames nobody copied
 * yet; the queues 1..3 masks follow the same rule. */
static void rtl_irq_apply(driver_nic_rtl8169_dev_t *d) {
    if (!d->irq_mode) {
        rtl_irq_disable(d);
        return;
    }
    u32 m0 = d->irq_mask & ~(d->irq_rx_masked ? (u32)R8169_ISR_RXBITS : 0u);
    rtl_qimr_write(d, 0, m0);
    u32 mq = (d->num_rx_queues > 1 && !d->irq_rx_masked) ? (u32)R8169_ISR1_BITS : 0u;
    for (u32 q = 1; q < d->num_rx_queues; q++) rtl_qimr_write(d, q, mq);
}
static void rtl_irq_ack_all(driver_nic_rtl8169_dev_t *d) {   /* [r8169:1520-1525] */
    rtl_irq_disable(d);
    rtl_qisr_ack(d, 0, 0xffffffffu);
    for (u32 q = 1; q < d->num_rx_queues; q++) rtl_qisr_ack(d, q, 0xffffu);
    rtl_pci_commit(d);
}

/* Interrupt handler (IRQ context).  It counts the causes, acknowledges them
 * at the device (the status registers are write-1-to-clear) and keeps RX
 * from re-asserting until the polled path has drained the rings.  No frame
 * is copied here: that work runs with interrupts enabled in net_poll(). */
static void rtl_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    driver_nic_rtl8169_dev_t *d = (driver_nic_rtl8169_dev_t *)ctx;
    if (!d || !d->up || !d->irq_mode) return;
    u32 status = rtl_events(d);
    if ((status & 0xffffu) == 0xffffu) return;        /* no device behind this window [r8169:4682] */
    /* Count only what is actually unmasked: while the poller has not yet
     * drained the rings the RX causes are masked, and the bits still set in
     * the status register must not be counted again when another device
     * sharing the line triggers this handler. */
    u32 rxen = d->irq_rx_masked ? 0u : (u32)R8169_ISR_RXBITS;
    u32 en = d->irq_mask & ~((u32)R8169_ISR_RXBITS & ~rxen);
    u32 act = status & en;
    u32 qstatus = 0;
    if (rxen) for (u32 q = 1; q < d->num_rx_queues; q++) qstatus |= rtl_qisr_read(d, q) & R8169_ISR1_BITS;
    if (!act && !qstatus) return;                    /* another device shares the line */
    if (act & R8169_ISR_RXBITS) d->irq_rx_count++;
    if (qstatus) { d->irq_rx_count++; d->irq_rx_masked = 1; }
    if (act & R8169_ISR_TXOK) d->irq_tx_count++;
    if (act & R8169_ISR_LINKCHG) d->irq_link_count++;
    if (act & (R8169_ISR_SYSE | R8169_ISR_PCSTO | R8169_ISR_RXFIFO | R8169_ISR_RXOVF |
               R8169_ISR_TDU | R8169_ISR_TXERR | R8169_ISR_RXERR))
        d->irq_err_count++;
    if (act & (R8169_ISR_SYSE | R8169_ISR_PCSTO | R8169_ISR_RXFIFO | R8169_ISR_RXOVF | R8169_ISR_TDU))
        d->irq_other_count++;
    /* System error / PCI timeout: the mainline driver takes the chip through a
     * reset for SYSErr [r8169:4685-4690].  The reset itself runs in the
     * polled path, never with interrupts off. */
    if (act & (R8169_ISR_SYSE | R8169_ISR_PCSTO)) d->need_recover = 1;
    if (act & R8169_ISR_RXBITS) d->irq_rx_masked = 1;
    rtl_qisr_ack(d, 0, status);
    for (u32 q = 1; q < d->num_rx_queues; q++) rtl_qisr_ack(d, q, qstatus);
    if (d->irq_rx_masked) rtl_irq_apply(d);
}

/* Called by the polled path when every ring was found empty: re-enable the
 * RX causes unless a frame slipped in meanwhile (then the next poll drains
 * it first). */
static void rtl_irq_rx_reenable(driver_nic_rtl8169_dev_t *d) {
    if (!d->irq_rx_masked || !d->irq_mode) return;
    u32 pend = rtl_events(d) & R8169_ISR_RXBITS;
    for (u32 q = 1; q < d->num_rx_queues; q++) pend |= rtl_qisr_read(d, q) & R8169_ISR1_BITS;
    if (pend) return;
    d->irq_rx_masked = 0;
    rtl_irq_apply(d);
}

static int rtl_bind_irq(const driver_nic_rtl8169_dev_t *d, bus_pci_irq_fn_t handler, void *ctx) {
    const bus_pci_dev_t *bdev = bus_pci_find(d->bus, d->dev, d->func);
    if (!bdev) return -1;
    if (bdev->cap_msix || bdev->cap_msi) {
        /* MSI-X entry 0 when the device has a table, plain MSI otherwise;
         * one vector for the whole device (every RX queue reports through
         * it - see the note in KNOWN_ISSUES about per-queue vectors). */
        int vec = bus_pci_irq_alloc(bdev, bdev->cap_msix ? 0 : -1, handler, ctx, "rtl8169");
        if (vec >= 0x30) return vec;
        /* A failed MSI / MSI-X setup must not leave the enable bit set:
         * while it is set the device does not signal INTx at all. */
        (void)bus_pci_irq_free(bdev);
    }
    return bus_pci_irq_alloc_intx(bdev, handler, ctx, "rtl8169");   /* line 1..15, negative on failure */
}

/* Route the interrupt through the WP-09a bus interface.  The early revisions
 * (RTL8169, 810x, 8168B) get INTx only - on them MSI is not usable, and the
 * 8169 MSI bit is explicitly cleared [r8169:5139-5147]; 8168C and later
 * take MSI-X / MSI and fall back to INTx, then to polling.  The driver never
 * assumes a mode: it asks the bus what the device advertises. */
static void rtl_irq_setup(driver_nic_rtl8169_dev_t *d) {
    const bus_pci_dev_t *bdev = bus_pci_find(d->bus, d->dev, d->func);
    d->irq_mode = 0;
    d->irq_vector = 0;
    d->irq_line = 0;
    d->msix_vectors = 0;
    d->irq_mask = rtl_irq_mask_value(d);
    if (!bdev) return;
    d->msix_vectors = (u16)(bdev->cap_msix ? bdev->msix_count : 0);
    if (d->ver <= RTLV_8168B_B) {
        if (d->ver <= RTLV_8169SC_B) {
            rtl_cfg_unlock(d);
            rtl_mod8(d, R8169_CONFIG2, 0, R8169_CFG2_MSIEN);
            rtl_cfg_lock(d);
        }
        int line = bus_pci_irq_alloc_intx(bdev, rtl_irq_handler, d, "rtl8169");
        if (line >= 1) { d->irq_mode = BUS_PCI_IRQ_INTX; d->irq_line = (u8)line; }
        return;
    }
    int r = rtl_bind_irq(d, rtl_irq_handler, d);
    if (r >= 0x30) {
        d->irq_mode = bdev->cap_msix ? BUS_PCI_IRQ_MSIX : BUS_PCI_IRQ_MSI;
        d->irq_vector = (u8)r;
    } else if (r >= 1) {
        d->irq_mode = BUS_PCI_IRQ_INTX;
        d->irq_line = (u8)r;
    }
}

/* ================================================================== */
/* Reset, start, bring-up                                              */
/* ================================================================== */
static void rtl_hw_reset(driver_nic_rtl8169_dev_t *d) {        /* [r8169:2624-2629; 8111B DS 2.3] */
    rtl_wr8(d, R8169_CHIPCMD, R8169_CMD_RESET);
    (void)rtl_wait_reg(d, R8169_CHIPCMD, 1, R8169_CMD_RESET, 0, 2000, 500);
}

/* Per-revision configuration, queue / RSS layout, rings and enable, in the
 * mainline order [r8169:3930-3963]. */
static void rtl_hw_start(driver_nic_rtl8169_dev_t *d) {
    rtl_cfg_unlock(d);
    rtl_aspm_clkreq_off(d);
    rtl_wr16(d, R8169_CPLUSCMD, d->cp_cmd);
    if (d->ver <= RTLV_8169SC_B) rtl_cfg_8169(d);
    else if (d->is8125) rtl_cfg_8125(d);
    else rtl_cfg_8168(d);
    rtl_exit_l1_enable(d);
    /* RxMaxSize: the mainline driver opens it fully ("low hurts"); here it is
     * tied to the 2 KiB packet buffers so the chip can never start a frame
     * that does not fit in one [8169 DS 6.23; 8111B DS 2.18]. */
    rtl_wr16(d, R8169_RXMAXSIZE, (u16)(R8169_MAX_FRAME + 1));
    /* queue count + RSS have to be live before receive is enabled */
    rtl_mq_apply(d);
    rtl_rings_reset(d);
    rtl_desc_addr_fill(d);
    rtl_cfg_lock(d);
    rtl_pci_commit(d);
    rtl_apply_rxcfg(d);
    rtl_wr8(d, R8169_CHIPCMD, R8169_CMD_TXEN | R8169_CMD_RXEN);
    rtl_apply_rxcfg(d);          /* RxConfig is written again after the enable */
    rtl_wr32(d, R8169_TXCONFIG, R8169_TX_DMA_BURST | R8169_TX_IFG |
                               ((d->evl_up) ? (u32)R8169_TX_AUTO_FIFO : 0u));   /* [r8169:2739-2748] */
    rtl_irq_apply(d);
}

/* Chip reset and restart against the existing rings.  Runs in the polled
 * path (under the NIC data lock), after a system-error interrupt, after an
 * S3 resume, or after a queue-layout change was requested. */
static void rtl_reinit(driver_nic_rtl8169_dev_t *d) {
    d->need_recover = 0;
    d->reinit_pending = 0;
    d->irq_rx_masked = 0;
    d->recoveries++;
    rtl_irq_ack_all(d);
    if ((d->ver >= RTLV_8168G && d->ver <= RTLV_8117) || d->is8125) rtl_rxdv_gate(d, 1);
    rtl_hw_reset(d);
    rtl_hw_start(d);
}

/* Station address: taken from the silicon (or its backup copy); when the
 * EEPROM left no usable address a locally administered one tied to the PCI
 * position is programmed back, so the silicon filter matches what the
 * registry reports.  After a resume the registered address is restored. */
static void rtl_mac_init(driver_nic_rtl8169_dev_t *d) {
    u8 cur[6];
    rtl_get_mac(d, cur);
    if (!rtl_mac_valid(cur) && !rtl_mac_valid(d->mac)) {
        /* first bring-up without a usable address from the EEPROM */
        d->mac[0] = 0x02;
        d->mac[1] = 0x00;
        d->mac[2] = 0x5e;
        d->mac[3] = d->bus;
        d->mac[4] = d->dev;
        d->mac[5] = (u8)(d->func + 1u);
        rtl_set_mac_regs(d, d->mac);
    } else if (!rtl_mac_valid(d->mac)) {
        for (int i = 0; i < 6; i++) d->mac[i] = cur[i];
    } else if (memcmp(cur, d->mac, 6) != 0) {
        rtl_set_mac_regs(d, d->mac);          /* platform reset wiped the register: replay the registered address */
    }
}

/* "D3 PLL down" allowed on every revision that documents it [r8169:1452-1467,
 * called with enable at 5515-5520]. */
static void rtl_d3_pll_down(driver_nic_rtl8169_dev_t *d) {
    u16 v = d->ver;
    if ((v >= RTLV_8168D_A && v <= RTLV_8168D_B) || (v >= RTLV_8105E_A && v <= RTLV_8105E_B) ||
        (v >= RTLV_8168E_A && v <= RTLV_8411) || v >= RTLV_8106E)
        rtl_mod8(d, R8169_PMCH, 0, 0xc0 /* D3COLD_NO_PLL_DOWN | D3HOT_NO_PLL_DOWN */);
}

/* Register window: memory BAR preferred (that is what both reference drivers
 * use), the I/O BAR when no memory BAR is mapped. */
static int rtl_map_regs(driver_nic_rtl8169_dev_t *d, const bus_pci_dev_t *bdev) {
    (void)bus_pci_enable_device(bdev);
    for (int i = 0; i < bdev->nbar; i++) {
        const bus_pci_bar_t *b = &bdev->bar[i];
        if ((b->kind == BUS_PCI_BAR_MEM32 || b->kind == BUS_PCI_BAR_MEM64) && b->virt) {
            d->regs_mmio = 1;
            d->mmio = (volatile u8 *)(uintptr_t)b->virt;
            d->bar_idx = (u8)i;
            d->bar_is_io = 0;
            d->bar_val = (u32)b->base;
            d->bar_size = (u32)b->size;
            return 0;
        }
    }
    for (int i = 0; i < bdev->nbar; i++) {
        const bus_pci_bar_t *b = &bdev->bar[i];
        if (b->kind == BUS_PCI_BAR_IO && b->size >= 0x100 && b->base <= 0xffffULL) {
            d->regs_mmio = 0;
            d->io = (u16)b->base;
            d->bar_idx = (u8)i;
            d->bar_is_io = 1;
            d->bar_val = (u32)b->base;
            d->bar_size = (u32)b->size;
            return 0;
        }
    }
    return -1;
}

/* Full bring-up.  `full` is set on the first probe and after an S3 resume:
 * the MCU handshake, the station address, the interrupt binding and the
 * power-management bits are redone then; a recovery only resets and restarts.
 * Order: CPlusCmd, RxConfig, mask + ack, MCU, reset [r8169:5444-5458]. */
static int rtl_bring_up(driver_nic_rtl8169_dev_t *d, int full) {
    u16 cp = rtl_rd16(d, R8169_CPLUSCMD) & (u16)R8169_CP_MASK;    /* [r8169:5444] */
    /* Have the chip report its checksum verdict in every RX descriptor
     * (C+CR bit 5).  The verdict is counted by the driver; the protocol
     * stack still verifies every checksum in software. */
    d->cp_cmd = (u16)(cp | R8169_CP_RXCSUM);
    d->num_rx_queues = 1;
    d->rx_desc_type = R8169_RXD_LEGACY;
    rtl_rx_layout(d);
    rtl_apply_rxcfg(d);
    rtl_irq_ack_all(d);                                        /* [r8169:1520-1525] */
    if (full) rtl_mcu_init(d);
    rtl_hw_reset(d);
    if (rtl_rings_alloc(d) != 0) return -1;
    rtl_rings_reset(d);
    if (full) {
        rtl_mac_init(d);
        rtl_d3_pll_down(d);
        const bus_pci_dev_t *bdev = bus_pci_find(d->bus, d->dev, d->func);
        if (bdev) {
            (void)bus_pci_enable_device(bdev);
            /* drop a stale MSI/MSI-X/INTx binding (after an S3 resume), then bind fresh */
            (void)bus_pci_irq_free(bdev);
        }
        rtl_irq_setup(d);
    }
    rtl_hw_start(d);
    if (full) rtl_phy_start_nway(d);     /* make sure auto-negotiation runs (mainline genphy_soft_reset [r8169:2433-2453]) */
    if (full && d->ver >= RTLV_8168C_A) {
        /* From RTL8168C on the tally counters can be reset by command and
         * dumped while the receiver is on; earlier ones keep their values
         * until power cycle [r8169:1794-1851]. */
        rtl_counters_cmd(d, R8169_CNT_RESET);
    }
    return 0;
}

/* ================================================================== */
/* Frame I/O                                                           */
/* ================================================================== */
#define R8169_TX_POLL_ITERS  2000000u   /* bounded wait for one TX descriptor to come back */

/* One frame per TX descriptor on the single normal-priority ring.  A
 * frame handed to rtl_ops_send() is complete, so its descriptor carries
 * no command bit; the offload path (rtl_ops_send_offload) hands the
 * descriptor the commands of the frame's request.  TX uses one queue
 * although 8168H and 8125 have a second ring: without a classification
 * policy a second ring would only reorder frames of one flow. */

/* Copy `len` bytes into the DMA buffer `tb` and hand them to the chip on
 * descriptor `tx_tail`: `opts1` are command bits OR-ed over OWN/FS/LS/EOR,
 * `opts2` is the second descriptor word (tag, checksum and segmentation
 * fields).  Returns `len`, or -1 when the descriptor never came back
 * (the chip is then marked for recovery; the frame is not re-sent here). */
static int rtl_tx_submit(driver_nic_rtl8169_dev_t *d, const u8 *data, int len, u8 *tb,
                        u32 opts1, u32 opts2) {
    u32 slot = (u32)d->tx_tail;
    volatile u8 *desc = d->tx_descs + slot * 16u;
    volatile u32 *o1 = (volatile u32 *)desc;
    for (u32 t = 0; t < R8169_TX_POLL_ITERS; t++) {
        if (!(*o1 & R8169_D_OWN)) break;
    }
    if (*o1 & R8169_D_OWN) {                 /* transmitter stuck */
        d->tx_errors++;
        d->need_recover = 1;
        return -1;
    }
    u32 n = (u32)len;
    memcpy(tb, data, n);
    if (n < 60) {                            /* runt frames are padded to 60 bytes (the 8125 family needs it [r8169:4258-4275]) */
        memset(tb + n, 0, 60 - n);
        n = 60;
    }
    __asm__ volatile("mfence" ::: "memory");
    *(volatile u32 *)(desc + 4) = opts2;
    *(volatile u64 *)(desc + 8) = (u64)(uintptr_t)tb;
    *(volatile u32 *)(desc + 0) = R8169_D_OWN | R8169_D_FS | R8169_D_LS |
                                  ((slot == R8169_TX_DESCS - 1) ? R8169_D_EOR : 0u) |
                                  opts1 | (n & 0xFFFFu);
    if (d->is8125) rtl_wr16(d, R8125_TXPOLL, 1u);             /* doorbell of TX queue 0 [r8169:4371-4377] */
    else rtl_wr8(d, R8169_TXPOLL, R8169_POLL_NPQ);            /* [8169 DS 6.5] */

    int done = 0;
    for (u32 t = 0; t < R8169_TX_POLL_ITERS; t++) {
        if (!(*o1 & R8169_D_OWN)) { done = 1; break; }
    }
    d->tx_tail = (int)((slot + 1u) % R8169_TX_DESCS);
    if (!done) {
        d->tx_errors++;
        return -1;
    }
    d->tx_packets++;
    d->queue_tx[0]++;
    return len;
}

static int rtl_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    driver_nic_rtl8169_dev_t *d = rtl_dev_of(ndev);
    if (!d || !d->up || !buf || len <= 0 || len > R8169_MAX_FRAME) return -1;
    if (d->need_recover || d->reinit_pending) rtl_reinit(d);
    u8 *tb = d->tx_bufs[d->tx_tail];
    if (!tb) return -1;
    return rtl_tx_submit(d, (const u8 *)buf, len, tb, 0, 0);
}

/* ---- WP-11b-fix1 (KI-WP11B-13): frame offload operations ---------- */
static u32 rtl_offload_rx_bits(driver_nic_rtl8169_dev_t *d) {
    u16 cp = rtl_rd16(d, R8169_CPLUSCMD);            /* register read-back */
    u32 b = 0;
    if (cp & R8169_CP_RXVLAN) b |= SVC_NET_OFFLOAD_RX_VLAN_STRIP;
    if (cp & R8169_CP_RXCSUM) b |= SVC_NET_OFFLOAD_RX_CSUM;
    return b;
}

static u32 rtl_ops_offload_caps(driver_nic_device_t *ndev) {
    driver_nic_rtl8169_dev_t *d = rtl_dev_of(ndev);
    if (!d || !d->up) return 0;
    return R8169_OFFLOAD_CAPS;
}

static u32 rtl_ops_offload_get(driver_nic_device_t *ndev) {
    driver_nic_rtl8169_dev_t *d = rtl_dev_of(ndev);
    if (!d || !d->up) return 0;
    return d->offload_tx | rtl_offload_rx_bits(d);
}

/* Transmit requests are gated here (they are per-descriptor commands).
 * Receive de-tagging and the receive checksum verdict are reported as the
 * C+CR read-back shows them - this driver brings the chip up with RxChkSum
 * on and never changes the two bits afterwards (switching them means a
 * chip reset); the stack copes with both states of each. */
static u32 rtl_ops_offload_set(driver_nic_device_t *ndev, u32 enable) {
    driver_nic_rtl8169_dev_t *d = rtl_dev_of(ndev);
    if (!d || !d->up) return 0;
    d->offload_tx = enable & R8169_OFFLOAD_TX_BITS;
    return d->offload_tx | rtl_offload_rx_bits(d);
}

static u16 rtl_swap16(u16 v) { return (u16)((v >> 8) | (v << 8)); }

static int rtl_ops_send_offload(driver_nic_device_t *ndev, const void *buf, int len,
                                const svc_net_offload_tx_t *req) {
    driver_nic_rtl8169_dev_t *d = rtl_dev_of(ndev);
    if (!d || !d->up || !buf || len <= 0 || !req) return -1;
    u32 need = 0;
    if (req->vlan_tag) need |= SVC_NET_OFFLOAD_TX_VLAN_TAG;
    if (req->csum_ip) need |= SVC_NET_OFFLOAD_TX_CSUM_IP;
    if (req->csum_l4) need |= (req->l4_proto == 17) ? SVC_NET_OFFLOAD_TX_CSUM_UDP
                                                    : SVC_NET_OFFLOAD_TX_CSUM_TCP;
    if (req->tso) need |= SVC_NET_OFFLOAD_TSO;
    if (need & ~d->offload_tx) return -1;   /* not switched on: software completes it */

    const u8 *f = (const u8 *)buf;
    u32 opts1 = 0, opts2 = 0;
    int th = 0;                              /* transport header offset in the frame */
    if (req->tso || req->csum_ip || req->csum_l4) {
        int l2 = 14;
        if (((f[12] << 8) | f[13]) == SVC_NET_VLAN_TPID) l2 = 18;   /* a tag the stack built */
        if (len < l2 + 20 || (f[l2] >> 4) != 4) return -1;         /* IPv4 only */
        int ihl = (f[l2] & 0x0Fu) * 4;
        if (ihl < 20 || len < l2 + ihl) return -1;
        th = l2 + ihl;
        if (th > 0x3F) return -1;                                 /* GTTCPHO width */
    }
    u16 mss = req->mss;
    if (req->tso) {
        if (mss == 0 || mss > R8169_TX_MSS_MAX) return -1;
        if (d->csum_v2) {                   /* giant send, IPv4 [r8169:4298-4317] */
            opts1 = R8169_TX1_GTSENV4 | ((u32)th << 18);
            opts2 = (u32)mss << R8169_TX1_MSS_SHIFT;
        } else {                            /* large send [8169 DS 9.1] */
            opts1 = R8169_TX0_LGSEN | ((u32)mss << R8169_TX0_MSS_SHIFT);
        }
    } else if (req->csum_ip || req->csum_l4) {
        if (d->csum_v2) {
            if (req->csum_ip) opts2 |= R8169_TX1_IPV4_CS;
            if (req->csum_l4) opts2 |= (req->l4_proto == 17) ? R8169_TX1_UDP_CS
                                                              : R8169_TX1_TCP_CS;
            opts2 |= (u32)th << R8169_TX1_TCPHO_SHIFT;
        } else {                            /* [8169 DS 9.1, normal Tx descriptor] */
            if (req->csum_ip) opts1 |= R8169_TX0_IP_CS;
            if (req->csum_l4) opts1 |= (req->l4_proto == 17) ? R8169_TX0_UDP_CS
                                                              : R8169_TX0_TCP_CS;
        }
    }
    if (req->vlan_tag) opts2 |= R8169_TX_VLANTAG | (u32)rtl_swap16(req->vlan_tci);

    u8 *tb = d->tx_bufs[d->tx_tail];
    if (len > R8169_MAX_FRAME) {            /* a large-send frame */
        if (!req->tso || len > (int)d->offload_tx_max) return -1;
        if (!d->offload_buf) d->offload_buf = (u8 *)(uintptr_t)mem_pmm_alloc_contig(
            (R8169_OFFLOAD_TX_MAX + PMM_PAGE_SIZE - 1) / PMM_PAGE_SIZE);
        if (!d->offload_buf) return -1;
        if ((uintptr_t)d->offload_buf >> 32) return -1;    /* low memory only, see rtl_rings_alloc */
        tb = d->offload_buf;
    }
    if (!tb) return -1;
    if (d->need_recover || d->reinit_pending) rtl_reinit(d);
    int rc = rtl_tx_submit(d, f, len, tb, opts1, opts2);
    if (rc > 0) {
        if (req->tso) d->offload_tx_tso++;
        else if (req->csum_ip || req->csum_l4) d->offload_tx_csum++;
        if (req->vlan_tag) d->offload_tx_vlan++;
    }
    return rc;
}

/* Service one RX queue.  Returns the frame length, 0 when the queue is
 * empty, -1 when a frame was taken off the ring but dropped (so the caller
 * keeps draining). */
static int rtl_rx_one(driver_nic_rtl8169_dev_t *d, u32 q, void *buf, int maxlen,
                      svc_net_offload_rx_t *rx) {
    u32 idx = (u32)d->rx_head[q];
    volatile u8 *desc = rtl_rx_desc(d, q, idx);
    u32 status = *(volatile u32 *)(desc + d->rx_off_opts1);
    if (status & R8169_D_OWN) return 0;              /* nothing written back yet */
    if (rx) memset(rx, 0, sizeof(*rx));             /* filled for a delivered frame only */
    __asm__ volatile("mfence" ::: "memory");         /* status first, payload after */
    int out = -1;
    if (status & R8169_RX_RES) {
        d->rx_errors++;                              /* error summary bit [r8169:4614-4628] */
    } else if ((status & (R8169_D_FS | R8169_D_LS)) != (R8169_D_FS | R8169_D_LS)) {
        d->rx_dropped++;                             /* fragmented frame, not supported [r8169:4634-4641] */
    } else {
        u32 len = status & R8169_D_SIZE;
        if (len >= 4) len -= 4;                      /* the buffer carries the FCS [r8169:4630-4632] */
        u32 n = len;
        /* Defensive: never trust a DMA length past the buffer, and never
         * hand out a frame truncated to the caller's buffer. */
        if (n > R8169_BUF_SIZE || (int)n > maxlen) { d->rx_dropped++; n = 0; }
        if (n) memcpy(buf, rtl_rx_buf(d, q, idx), n);
        /* Hardware checksum verdict: PID1/PID0 and IPF/UDPF/TCPF are bits
         * 14..18 of the STATUS word [8111B DS descriptor table, text lines
         * 3142-3152; r8169:4581-4589]; the VLAN tag flag is in opts2.
         * PID1/PID0 = (1,0) UDP, (0,1) TCP, (1,1) IP: a TCP or UDP frame
         * carries a transport verdict, a bare IP frame none. */
        u32 opts2 = *(volatile u32 *)(desc + d->rx_off_opts2);
        if (status & (R8169_RX_PID0 | R8169_RX_PID1)) {
            if (status & (R8169_RX_IPF | R8169_RX_UDPF | R8169_RX_TCPF)) d->csum_bad++;
            else d->csum_ok++;
        }
        if (opts2 & R8169_RX_VLANTAG) d->vlan_rx++;
        if (rx) {
            /* WP-11b-fix1 (KI-WP11B-13): what the chip reported.  A frame
             * that arrived 802.1Q tagged was de-tagged by the MAC when
             * C+CR RxVLAN is on [8169 DS 6.24, 9.2]: the buffer holds the
             * untagged frame, the tag (big endian in the descriptor, as
             * on the wire) comes from opts2. */
            u32 pid = status & (R8169_RX_PID0 | R8169_RX_PID1);
            if (pid == R8169_RX_PID0 || pid == R8169_RX_PID1) {   /* TCP/IP, UDP/IP */
                rx->csum_valid = 1;
                rx->csum_ip_bad = (status & R8169_RX_IPF) ? 1 : 0;
                rx->csum_l4_bad = (status & (R8169_RX_UDPF | R8169_RX_TCPF)) ? 1 : 0;
            }
            if (opts2 & R8169_RX_VLANTAG) {
                rx->vlan_tagged = 1;
                rx->vlan_tci = rtl_swap16((u16)(opts2 & 0xFFFFu));
            }
        }
        if (d->num_rx_queues > 1) {
            u32 h = *(volatile u32 *)(desc + d->rx_off_hash);
            if (!h) { rtl_spin(400); h = *(volatile u32 *)(desc + d->rx_off_hash); }   /* written just after the status [r8168 r8168_rss.c:440-446] */
            d->last_hash = h;
            d->last_hash_q = (u8)q;
        }
        d->rx_packets++;
        d->queue_rx[q]++;
        out = (int)n;
    }
    rtl_rx_give(d, q, idx);
    d->rx_head[q] = (int)((idx + 1u) % d->rx_descs_per_q);
    return out;
}

static int rtl_recv(driver_nic_device_t *ndev, void *buf, int maxlen, svc_net_offload_rx_t *rx) {
    driver_nic_rtl8169_dev_t *d = rtl_dev_of(ndev);
    if (!d || !d->up || !buf || maxlen <= 0) return -1;
    if (d->need_recover || d->reinit_pending) rtl_reinit(d);
    u32 nq = d->num_rx_queues;
    for (int round = 0;; round++) {
        int drained_drop = 0;
        for (u32 k = 0; k < nq; k++) {              /* round-robin over the RX queues */
            u32 q = ((u32)d->rx_rr + k) % nq;
            int r = rtl_rx_one(d, q, buf, maxlen, rx);
            if (r > 0) {
                d->rx_rr = (int)((q + 1u) % nq);
                return r;
            }
            if (r < 0) drained_drop = 1;
        }
        if (!drained_drop) break;
        if (round >= 255) return 0;         /* a storm of bad frames: the next tick goes on */
    }
    rtl_irq_rx_reenable(d);
    return 0;
}

static int rtl_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    return rtl_recv(ndev, buf, maxlen, 0);
}

/* WP-11b-fix1 (KI-WP11B-13): poll one frame and report the tag and the
 * checksum verdict the chip wrote into its descriptor.  When the frame is
 * still tagged (C+CR RxVLAN off) the stack removes the tag itself. */
static int rtl_ops_recv_offload(driver_nic_device_t *ndev, void *buf, int maxlen,
                                svc_net_offload_rx_t *rx) {
    if (!rx) return rtl_recv(ndev, buf, maxlen, 0);
    memset(rx, 0, sizeof(*rx));
    return rtl_recv(ndev, buf, maxlen, rx);
}

static int rtl_ops_link(driver_nic_device_t *ndev) {
    driver_nic_rtl8169_dev_t *d = rtl_dev_of(ndev);
    if (!d || !d->up) return -1;
    return rtl_link_ok(d);
}
static int rtl_ops_get_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    driver_nic_rtl8169_dev_t *d = rtl_dev_of(ndev);
    if (!d || !d->up || !mac) return -1;
    rtl_get_mac(d, mac);
    return 0;
}
/* Station-address write; succeeds only when the silicon reads back the new
 * address (so the framework can trust its registry copy). */
static int rtl_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]) {
    driver_nic_rtl8169_dev_t *d = rtl_dev_of(ndev);
    if (!d || !d->up || !mac) return -1;
    u8 back[6];
    rtl_set_mac_regs(d, mac);
    rtl_pci_commit(d);
    rtl_get_mac(d, back);
    if (memcmp(back, mac, 6) != 0) {
        rtl_set_mac_regs(d, d->mac);            /* put the previous address back */
        return -1;
    }
    for (int i = 0; i < 6; i++) d->mac[i] = mac[i];
    return 0;
}

/* ================================================================== */
/* WP-11a extension getters (queue / RSS and interrupt state)          */
/* ================================================================== */
static int rtl_get_queue_info(driver_nic_device_t *ndev, nic_queue_info_t *out) {
    (void)ndev;
    driver_nic_rtl8169_dev_t *d = rtl_dev_of(ndev);
    if (!out || !d || !d->up) return -1;
    out->num_tx_queues = d->num_tx_queues;
    out->num_rx_queues = d->num_rx_queues;
    out->num_msix_vectors = d->msix_vectors;
    out->rss_enabled = d->rss_enabled;
    out->rss_table_size = d->rss_table_size;
    out->rss_key_len = d->rss_key_len;
    out->rss_type = d->rss_type;
    for (int q = 0; q < NIC_MAX_QUEUES; q++) {
        out->queue_rx[q] = (q < R8169_MAX_RXQ) ? d->queue_rx[q] : 0;
        out->queue_tx[q] = (q < R8169_MAX_RXQ) ? d->queue_tx[q] : 0;
    }
    return 0;
}
static int rtl_get_irq_info(driver_nic_device_t *ndev, nic_irq_info_t *out) {
    (void)ndev;
    driver_nic_rtl8169_dev_t *d = rtl_dev_of(ndev);
    if (!out || !d || !d->up) return -1;
    out->mode = d->irq_mode;
    out->vector = d->irq_vector;
    out->num_vectors = (d->irq_mode == BUS_PCI_IRQ_MSIX) ? 1 : 0;
    switch (d->irq_mode) {
    case BUS_PCI_IRQ_MSIX: strcpy(out->mode_name, "msix"); break;
    case BUS_PCI_IRQ_MSI:  strcpy(out->mode_name, "msi");  break;
    case BUS_PCI_IRQ_INTX: strcpy(out->mode_name, "intx"); break;
    default:               strcpy(out->mode_name, "polling"); break;
    }
    return 0;
}
static const driver_nic_ops_t g_rtl8169_nic_ops = {
    .send        = rtl_ops_send,
    .recv        = rtl_ops_recv,
    .link_status = rtl_ops_link,
    .get_mac     = rtl_ops_get_mac,
    .set_mac     = rtl_ops_set_mac,
};
static const driver_nic_ops_ext_t g_rtl8169_ext_ops = {
    .get_queue_info   = rtl_get_queue_info,
    .get_irq_info     = rtl_get_irq_info,
    /* WP-11b-fix1 (KI-WP11B-13) */
    .get_offload_caps = rtl_ops_offload_caps,
    .get_offload      = rtl_ops_offload_get,
    .set_offload      = rtl_ops_offload_set,
    .send_offload     = rtl_ops_send_offload,
    .recv_offload     = rtl_ops_recv_offload,
};

/* ================================================================== */
/* Status output                                                       */
/* ================================================================== */
static void rtl_print_state(driver_nic_rtl8169_dev_t *d, const char *family) {
    char line[512];   /* the queue line carries four per-queue counters after eight labels */
    char n[24];
    if (!d->up) {
        /* never brought up: the slot carries no name yet, the family does */
        screen_console_puts(d->name ? d->name : family);
        screen_console_puts(l0_tr_("net_rtl8169_not_present"));
        return;
    }
    rtl_update_stats(d);
    u32 st = rtl_phy_status(d);

    strcpy(line, d->name);
    strcat(line, l0_tr_("net_rtl8169_pci"));
    u64_to_hex(d->bus, n, 2); strcat(line, n); strcat(line, ":");
    u64_to_hex(d->dev, n, 2); strcat(line, n); strcat(line, ".");
    u64_to_hex(d->func, n, 1); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_chip")); strcat(line, d->chip_name);
    strcat(line, l0_tr_("net_rtl8169_xid")); u64_to_hex(d->xid, n, 3); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_regs")); strcat(line, d->regs_mmio ? "mmio" : "io");
    strcat(line, l0_tr_("net_rtl8169_link")); strcat(line, (st & R8169_PHY_LINK) ? "up" : "down");
    strcat(line, l0_tr_("net_rtl8169_speed")); u64_to_str(rtl_link_speed(d, st), n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_duplex")); strcat(line, (st & R8169_PHY_FULL) ? "full" : "half");
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, d->name);
    strcat(line, l0_tr_("net_rtl8169_irq"));
    switch (d->irq_mode) {
    case BUS_PCI_IRQ_MSIX: strcat(line, "msix"); break;
    case BUS_PCI_IRQ_MSI:  strcat(line, "msi");  break;
    case BUS_PCI_IRQ_INTX: strcat(line, "intx"); break;
    default:               strcat(line, "polling"); break;
    }
    if (d->irq_mode == BUS_PCI_IRQ_MSIX || d->irq_mode == BUS_PCI_IRQ_MSI) {
        strcat(line, l0_tr_("net_rtl8169_vec")); u64_to_hex(d->irq_vector, n, 2); strcat(line, n);
    }
    if (d->irq_mode == BUS_PCI_IRQ_INTX) {
        strcat(line, l0_tr_("net_rtl8169_line")); u64_to_str(d->irq_line, n); strcat(line, n);
    }
    strcat(line, l0_tr_("net_rtl8169_msix")); u64_to_str(d->msix_vectors, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_irq_rx")); u64_to_str(d->irq_rx_count, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_irq_tx")); u64_to_str(d->irq_tx_count, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_irq_err")); u64_to_str(d->irq_err_count, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_irq_link")); u64_to_str(d->irq_link_count, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_irq_other")); u64_to_str(d->irq_other_count, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, d->name);
    strcat(line, l0_tr_("net_rtl8169_queues")); u64_to_str(d->num_rx_queues, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_qtx")); u64_to_str(d->num_tx_queues, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_rss")); strcat(line, d->rss_enabled ? "on" : "off");
    strcat(line, l0_tr_("net_rtl8169_reta")); u64_to_str(d->rss_table_size, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_key")); u64_to_str(d->rss_key_len, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_rsstype")); u64_to_hex(d->rss_type, n, 1); strcat(line, n);
    if (d->num_rx_queues > 1) {
        strcat(line, l0_tr_("net_rtl8169_roback"));
        strcat(line, d->rss_ro_ok ? "ok" : "mismatch");
        strcat(line, l0_tr_("net_rtl8169_hash")); u64_to_hex(d->last_hash, n, 1); strcat(line, n);
        u64_to_str(d->last_hash_q, n); strcat(line, n);
    }
    for (u32 q = 0; q < d->num_rx_queues; q++) {
        strcat(line, l0_tr_("net_rtl8169_qrx")); u64_to_str(q, n); strcat(line, n); strcat(line, "=");
        u64_to_str(d->queue_rx[q], n); strcat(line, n);
    }
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, d->name);
    strcat(line, l0_tr_("net_rtl8169_stats")); u64_to_str(d->tx_packets, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_rx")); u64_to_str(d->rx_packets, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_rxdrop")); u64_to_str(d->rx_dropped, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_rxerr")); u64_to_str(d->rx_errors, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_txerr")); u64_to_str(d->tx_errors, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_csumok")); u64_to_str(d->csum_ok, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_csumbad")); u64_to_str(d->csum_bad, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_recover")); u64_to_str(d->recoveries, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, d->name);
    strcat(line, l0_tr_("net_rtl8169_hw")); u64_to_str(d->hw_tx_packets, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_hw_rx")); u64_to_str(d->hw_rx_packets, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_hw_txerr")); u64_to_str(d->hw_tx_errors, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_hw_rxerr")); u64_to_str(d->hw_rx_errors, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_hw_missed")); u64_to_str(d->hw_rx_missed, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    /* WP-11b-fix1 (KI-WP11B-13): offload state - what the silicon offers,
     * which transmit requests are switched on (per-descriptor commands) and
     * what the C+CR read-back reports for the receive side. */
    strcpy(line, d->name);
    strcat(line, l0_tr_("net_rtl8169_offload"));
    strcat(line, l0_tr_("net_rtl8169_offload_caps"));
    u64_to_hex((u64)R8169_OFFLOAD_CAPS, n, 4); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_offload_txen"));
    u64_to_hex(d->offload_tx, n, 4); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_offload_rxen"));
    u64_to_hex(rtl_offload_rx_bits(d), n, 4); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_offload_layout"));
    strcat(line, d->csum_v2 ? "v2" : "v1");
    strcat(line, l0_tr_("net_rtl8169_offload_counts"));
    u64_to_str(d->offload_tx_csum, n); strcat(line, n);
    strcat(line, "/"); u64_to_str(d->offload_tx_tso, n); strcat(line, n);
    strcat(line, "/"); u64_to_str(d->offload_tx_vlan, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_offload_max"));
    u64_to_str(d->offload_tx_max, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);
}

/* ================================================================== */
/* S3 resume replay (spec 4.4)                                         */
/* ================================================================== */
/* The platform reset wiped the device registers while the rings and
 * buffers in RAM survived.  Re-map the register window and run the full
 * bring-up against the existing rings: MCU handshake, station address,
 * interrupt binding and the register programming all come back. */
static void rtl_resume_dev(driver_nic_rtl8169_dev_t *d) {
    if (!d->up) return;
    if (!d->bar_is_io)
        (void)bus_pci_write_config(d->bus, d->dev, d->func,
                                   (u16)(BUS_PCI_CFG_BAR0 + (u16)d->bar_idx * 4u), d->bar_val);
    if (rtl_bring_up(d, 1) != 0) {
        d->up = 0;
        screen_console_puts(d->name);
        screen_console_puts(l0_tr_("net_rtl8169_resume_failed"));
    }
}

/* ================================================================== */
/* Probes                                                              */
/* ================================================================== */
typedef struct {
    u16 vid, did;
    u16 svid, sdid;       /* 0 = any */
    u8  no_gbit;          /* Fast-Ethernet device: same XID but no GMII */
} rtl8169_pci_id_t;

/* The mainline r8169 PCI id table [r8169:145-168].  Vendor numbers of the
 * non-Realtek entries read from linux v6.12 include/linux/pci_ids.h
 * (D-LINK 0x1186, AT 0x1259, USR 0x16ec, LINKSYS 0x1737, NCUBE 0x10ff). */
static const rtl8169_pci_id_t g_rtl8168_ids[] = {
    { 0x10ec, 0x8168, 0, 0, 0 }, { 0x10ec, 0x8161, 0, 0, 0 },
    { 0x10ec, 0x8167, 0, 0, 0 }, { 0x10ec, 0x8162, 0, 0, 0 },      /* 8162 = RTL8168KB [r8125 r8125_n.c:7563-7568] */
    { 0x10ec, 0x8169, 0, 0, 0 }, { 0x10ec, 0x8129, 0, 0, 0 },
    { 0x10ec, 0x2502, 0, 0, 0 }, { 0x10ec, 0x2600, 0, 0, 0 },      /* listed by mainline without a chip name */
    { 0x10ff, 0x8168, 0, 0, 0 },                                   /* NCUBE */
    { 0x1186, 0x4300, 0, 0, 0 }, { 0x1186, 0x4300, 0x1186, 0x4b10, 0 },
    { 0x1186, 0x4302, 0, 0, 0 },
    { 0x1259, 0xc107, 0, 0, 0 }, { 0x16ec, 0x0116, 0, 0, 0 },
    { 0x1737, 0x1032, 0, 0x0024, 0 }, { 0x0001, 0x8168, 0, 0x2410, 0 },
};
static const rtl8169_pci_id_t g_rtl8125_ids[] = { { 0x10ec, 0x8125, 0, 0, 0 }, { 0x10ec, 0x3000, 0, 0, 0 } };
static const rtl8169_pci_id_t g_rtl8126_ids[] = { { 0x10ec, 0x8126, 0, 0, 0 } };
/* 8136 (no GMII) is the mainline entry; 8137 was already in the v2.0.0 table. */
static const rtl8169_pci_id_t g_rtl810x_ids[] = { { 0x10ec, 0x8136, 0, 0, 1 }, { 0x10ec, 0x8137, 0, 0, 0 } };

static int rtl_id_match(const bus_pci_dev_t *b, const rtl8169_pci_id_t *e) {
    if (b->vendor_id != e->vid || b->device_id != e->did) return 0;
    if (e->svid && b->subsystem_vendor != e->svid) return 0;
    if (e->sdid && b->subsystem_id != e->sdid) return 0;
    return 1;
}

static int rtl_init_family(int slot, const char *name, driver_nic_type_t type,
                           const rtl8169_pci_id_t *ids, unsigned nids,
                           driver_pci_dev_t *pdev) {
    driver_nic_rtl8169_dev_t *d = &g_rtl8169[slot];
    if (d->up) return 0;

    const bus_pci_dev_t *bdev = NULL;
    int no_gbit = 0;
    if (pdev) {                    /* BUG-0336 (A8-8): match vendor AND device */
        bdev = bus_pci_find(pdev->bus, pdev->dev, pdev->func);
        if (!bdev) return -1;
        unsigned i;
        for (i = 0; i < nids; i++)
            if (rtl_id_match(bdev, &ids[i])) break;
        if (i == nids) return -1;
        no_gbit = ids[i].no_gbit;
    } else {
        for (unsigned i = 0; i < nids && !bdev; i++) {
            for (int nth = 0; ; nth++) {
                const bus_pci_dev_t *b = bus_pci_find_id(ids[i].vid, ids[i].did, nth);
                if (!b) break;
                if (!rtl_id_match(b, &ids[i])) continue;
                bdev = b;
                no_gbit = ids[i].no_gbit;
                break;
            }
        }
        if (!bdev) return -1;
    }

    d->name = name;
    d->nic_type = (u8)type;
    d->bus = bdev->bus;
    d->dev = bdev->dev;
    d->func = bdev->func;
    d->vendor_id = bdev->vendor_id;
    d->device_id = bdev->device_id;

    if (rtl_map_regs(d, bdev) != 0) return -1;
    u32 txconfig = rtl_rd32(d, R8169_TXCONFIG);
    if (txconfig == 0xffffffffu) return -1;         /* PCI read failed [r8169:5418-5420] */
    if (!rtl_identify(d, txconfig, !no_gbit)) return -1;   /* unknown XID: nothing has been written to the chip */
    if (d->is8125 && !d->regs_mmio) return -1;   /* the 8125 family is driven through MMIO only */
    if (rtl_bring_up(d, 1) != 0) {
        screen_console_puts(name);
        screen_console_puts(l0_tr_("net_rtl8169_init_failed"));
        return -1;
    }
    d->up = 1;

    driver_nic_device_t nd;
    memset(&nd, 0, sizeof(nd));
    strncpy(nd.name, name, NIC_NAME_LEN - 1);
    nd.type = type;
    for (int k = 0; k < 6; k++) nd.mac[k] = d->mac[k];
    nd.bus = d->bus; nd.dev = d->dev; nd.func = d->func;
    nd.vendor_id = d->vendor_id;
    nd.device_id = d->device_id;
    nd.priv = d;
    int idx = nic_dev_add(&nd, &g_rtl8169_nic_ops);
    if (idx >= 0) nic_dev_set_ext(idx, &g_rtl8169_ext_ops);

    char line[96];
    char n[24];
    strcpy(line, name);
    strcat(line, l0_tr_("net_rtl8169_pci"));
    u64_to_hex(d->bus, n, 2);  strcat(line, n); strcat(line, ":");
    u64_to_hex(d->dev, n, 2);  strcat(line, n); strcat(line, ".");
    u64_to_hex(d->func, n, 1); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8169_mac"));
    for (int k = 0; k < 6; k++) {
        u64_to_hex(d->mac[k], n, 2); strcat(line, n);
        if (k < 5) strcat(line, ":");
    }
    strcat(line, (idx >= 0) ? l0_tr_("net_rtl8169_registered") : l0_tr_("net_rtl8169_registry_full"));
    screen_console_puts(line);
    return idx >= 0 ? 0 : -1;
}

int rtl8168_init(driver_pci_dev_t *pdev) {
    return rtl_init_family(0, "rtl8168", NIC_TYPE_RTL8168, g_rtl8168_ids,
                           (unsigned)(sizeof(g_rtl8168_ids) / sizeof(g_rtl8168_ids[0])), pdev);
}
int rtl8125_init(driver_pci_dev_t *pdev) {
    return rtl_init_family(1, "rtl8125", NIC_TYPE_RTL8125, g_rtl8125_ids,
                           (unsigned)(sizeof(g_rtl8125_ids) / sizeof(g_rtl8125_ids[0])), pdev);
}
int rtl8126_init(driver_pci_dev_t *pdev) {
    return rtl_init_family(2, "rtl8126", NIC_TYPE_RTL8126, g_rtl8126_ids,
                           (unsigned)(sizeof(g_rtl8126_ids) / sizeof(g_rtl8126_ids[0])), pdev);
}
int rtl810x_init(driver_pci_dev_t *pdev) {
    return rtl_init_family(3, "rtl810x", NIC_TYPE_RTL810X, g_rtl810x_ids,
                           (unsigned)(sizeof(g_rtl810x_ids) / sizeof(g_rtl810x_ids[0])), pdev);
}

void rtl8168_print_state(void) { rtl_print_state(&g_rtl8169[0], "rtl8168"); }
void rtl8125_print_state(void) { rtl_print_state(&g_rtl8169[1], "rtl8125"); }
void rtl8126_print_state(void) { rtl_print_state(&g_rtl8169[2], "rtl8126"); }
void rtl810x_print_state(void) { rtl_print_state(&g_rtl8169[3], "rtl810x"); }

void driver_nic_rtl8168_resume(void) { rtl_resume_dev(&g_rtl8169[0]); }
void driver_nic_rtl8125_resume(void) { rtl_resume_dev(&g_rtl8169[1]); }
void driver_nic_rtl8126_resume(void) { rtl_resume_dev(&g_rtl8169[2]); }
void driver_nic_rtl810x_resume(void) { rtl_resume_dev(&g_rtl8169[3]); }

/* Switch the queue layout of every chip of this family that is up.  The
 * re-initialisation itself runs in the polled path, under the NIC data
 * lock, so it never races net_poll() or a concurrent send.  Returns how
 * many devices will switch. */
int rtl8169_set_multiqueue(int enable) {
    g_rtl8169_multiqueue = enable ? 1 : 0;
    int count = 0;
    for (int i = 0; i < 4; i++) {
        if (!g_rtl8169[i].up) continue;
        g_rtl8169[i].reinit_pending = 1;
        count++;
    }
    return count;
}

/* ---- driver identity, collected by the WP-08 framework ---- */
static int nic_probe_rtl8168(void) { return rtl8168_init(NULL); }
static const nic_drv_ops_t g_nic_probe_rtl8168 = { nic_probe_rtl8168 };
OC_DRIVER_DECL("nic", "rtl8168", &g_nic_probe_rtl8168, "Realtek 8168/8111");

static int nic_probe_rtl8125(void) { return rtl8125_init(NULL); }
static const nic_drv_ops_t g_nic_probe_rtl8125 = { nic_probe_rtl8125 };
OC_DRIVER_DECL("nic", "rtl8125", &g_nic_probe_rtl8125, "Realtek 8125 2.5GbE");

static int nic_probe_rtl8126(void) { return rtl8126_init(NULL); }
static const nic_drv_ops_t g_nic_probe_rtl8126 = { nic_probe_rtl8126 };
OC_DRIVER_DECL("nic", "rtl8126", &g_nic_probe_rtl8126, "Realtek 8126 5GbE");

static int nic_probe_rtl810x(void) { return rtl810x_init(NULL); }
static const nic_drv_ops_t g_nic_probe_rtl810x = { nic_probe_rtl810x };
OC_DRIVER_DECL("nic", "rtl810x", &g_nic_probe_rtl810x, "Realtek 810x Fast");
