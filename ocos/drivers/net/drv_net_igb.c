/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10b
 * File: drivers/nic/driver_nic_igb.c
 * Purpose: Intel 82575/82576 server GbE driver (igb) for the WP-10b
 *          nic framework.
 *
 * Hardware covered:
 *   8086:10C9  82575EB/82576
 *   8086:1521  82576-4 (server adapters, QEMU "-device igb")
 *
 * Programming model (82575/82576 datasheet; cross-checked against the
 * QEMU igb model so the QEMU bring-up is authoritative):
 *   - BAR0 MMIO 128 KiB.
 *   - Queue register blocks (legacy window): TX queue n at 0xE000 +
 *     n*0x40 (TDBAL/TDBAH/TDLEN/TDH/TDT/TXDCTL), RX queue n at 0xC000 +
 *     n*0x40 (RDBAL/.../RDT/SRRCTL/RXDCTL).  The driver programs TWO RX
 *     and TWO TX queues; queue 0 carries the data path, queue 1 is
 *     fully programmed and parked.
 *   - RXDCTL/TXDCTL.QUEUE_ENABLE (bit 25) is REQUIRED for the queue to
 *     move data; SRRCTL.DESCTYPE = 010b (advanced single-buffer).
 *   - Advanced descriptors on both directions:
 *       TX 16B: buffer_addr(8) | cmd_type_len(4) | olinfo_status(4);
 *               cmd = len | DTYP_DATA | DEXT | EOP | IFCS | RS;
 *               write-back DD (bit0) lands in olinfo_status (offset 12,
 *               the wb.status dword; offset 8 becomes nxtseq_seed).
 *       RX 16B: pkt_addr(8) | hdr_addr(8, unused); write-back overlays
 *               hdr area: status_error(4, DD=bit0), length(2), vlan(2).
 *   - Polling mode: interrupts masked via IMC.
 */
#include "drv_net_api.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_pmm.h"
#include "core_timer.h"
#include "bus_pci.h"        /* WP-11a: bus_pci_irq_alloc() MSI/MSI-X */

#include <stdint.h>
#include "drv_framework.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

static inline u32 mmio_read32(volatile void *p) { return *(volatile u32 *)p; }
static inline void mmio_write32(volatile void *p, u32 v) { *(volatile u32 *)p = v; }

/* ---- Global registers ---- */
#define IGB_CTRL      0x0000
#define IGB_STATUS    0x0008
#define IGB_IMC       0x00D8
#define IGB_RCTL      0x0100
#define IGB_TCTL      0x0400
#define IGB_TIPG      0x0410
#define IGB_RAL0      0x5400

#define IGB_CTRL_SLU    (1u << 6)
#define IGB_CTRL_ASDE   (1u << 5)
#define IGB_CTRL_FD     (1u << 0)
#define IGB_STATUS_LU   (1u << 1)
#define IGB_RCTL_EN     0x00000002u
#define IGB_RCTL_UPE    0x00000008u
#define IGB_RCTL_MPE    0x00000010u
#define IGB_RCTL_BAM    0x00008000u
#define IGB_RCTL_SECRC  0x04000000u
#define IGB_TCTL_EN     (1u << 1)
#define IGB_TCTL_PSP    (1u << 3)

/* ---- Queue register blocks ---- */
#define IGB_TXQ_BASE(q)  (0xE000u + (u32)(q) * 0x40u)
#define IGB_RXQ_BASE(q)  (0xC000u + (u32)(q) * 0x40u)
#define IGB_Q_DBAL  0x00
#define IGB_Q_DBAH  0x04
#define IGB_Q_DLEN  0x08
#define IGB_Q_DH    0x10
#define IGB_Q_DT    0x18
#define IGB_Q_DCTL  0x28   /* RXDCTL / TXDCTL (queue enable, bit 25) */

#define IGB_SRRCTL_DESCTYPE_ADV_ONEBUF  0x02000000u
/* BUG-0333 (A8-15): resolved against Linux e1000_82575.h -
 * E1000_SRRCTL_BSIZEPKT_SHIFT is 10 and Linux programs the field as
 * `buf_size >> E1000_SRRCTL_BSIZEPKT_SHIFT`, i.e. the field holds the
 * buffer size in 1 KiB units IN PLACE (a 2 KiB buffer is the plain
 * value 2). The old (2u << 10) landed the 2 in the BSIZEHDR field. */
#define IGB_SRRCTL_BSIZEPKT_2KB         2u

#define IGB_Q_ENABLE    0x02000000u  /* RXDCTL/TXDCTL queue-enable bit 25 */

/* ---- WP-11a: interrupt cause/mask registers (extended mode) ----
 *
 * Verified against the Intel I350 datasheet (Order 332991, Rev 3.7)
 * Table 8-6 "Register Summary", lines 49895-50110 of the extracted
 * text, AND the Intel 82576EB datasheet ch.8.10, AND the QEMU 10.2.1
 * model (hw/net/ihw_igb_regs.h:386-394).  All three agree:
 *
 *   EICR  0x01580  extended interrupt cause read (RC/W1C)
 *   EICS  0x01520  extended interrupt cause set (WO)
 *   EIMS  0x01524  extended interrupt mask set/read (RW)
 *   EIMC  0x01528  extended interrupt mask clear (WO)
 *   EIAC  0x0152C  extended interrupt auto clear (RW)
 *   EIAM  0x01530  extended interrupt auto mask (RW)
 *   GPIE  0x01514  general purpose interrupt enable
 *   IVAR  0x01700  MSI-X vector allocation (n per 4 queues, 8 bits each)
 *   EITR  0x01680  interrupt throttling, one 32-bit reg per vector
 *
 * The stock driver masked everything through the LEGACY IMC (0x00D8)
 * and polled; that is a legitimate fallback but it is not the MSI/MSI-X
 * path the specification (4.4) requires, and it cannot support the
 * per-queue vectors that multi-queue + RSS (4.5) needs. */
#define IGB_EICR        0x01580
#define IGB_EICS        0x01520
#define IGB_EIMS        0x01524
#define IGB_EIMC        0x01528
#define IGB_EIAC        0x0152C
#define IGB_EIAM        0x01530
#define IGB_GPIE        0x01514
#define IGB_IVAR0       0x01700
#define IGB_IVAR_MISC   0x01740
#define IGB_EITR(n)     (0x01680u + 4u * (u32)(n))

/* EICR/EIMS cause bits (82576 ch.8.10.3 "Extended Interrupt Cause"):
 * Rx queue n is bit n, Tx queue n is bit (8 + n); bit 15 is "other".
 * With 2 programmed queues we use RXQ0=bit0, RXQ1=bit1, TXQ0=bit8. */
#define IGB_EICR_RXQ(q) (1u << (u32)(q))
#define IGB_EICR_TXQ(q) (1u << (8u + (u32)(q)))
#define IGB_EICR_OTHER  0x00008000u

/* GPIE: bit 4 selects MSI-X mode, bit 30 auto-mask enable, bit 31
 * "PBA support".  Writing MSIX_MODE makes the device take its cause
 * and mask bits from the EXTENDED registers above instead of ICR/IMS. */
#define IGB_GPIE_MSIX_MODE  0x00000010u
#define IGB_GPIE_EIAME      0x40000000u
#define IGB_GPIE_PBA        0x80000000u

/* IVAR entry: bits 7:0 per allocation slot, bit 7 = valid,
 * bits 4:0 = vector index (auto-mask).  From QEMU
 * hw_net_igb_core.c:686-698 (E1000_IVAR_VALID) and the I350 datasheet
 * "Interrupt Vector Allocation Registers" ch.8.10.35. */
#define IGB_IVAR_VALID  0x80u

/* ---- WP-11a: RSS registers (mandatory per spec 4.5) ----
 *
 * Verified against the Intel I350 datasheet 7.1.2.8 / 8.10.20-8.10.22
 * and the Intel 82576EB datasheet 8.10.20-8.10.22:
 *
 *   MRQC   0x05818  Multiple Receive Queues Command
 *                   Multiple Receive Queues Enable (2:0):
 *                     000b off, 010b RSS for sixteen queues,
 *                     110b RSS (VT absent).  011b/100b/101b are the
 *                     VMDq modes.
 *                   RSS Field Enable (31:16): one bit per hash input
 *                     (bit16 TcpIPv4, bit17 IPv4, bit18 TcpIPv6Ex,
 *                      bit19 IPv6Ex, bit20 IPv6, bit21 TcpIPv6,
 *                      bit22 UdpIPv4, bit23 UdpIPv6...).
 *   RSSRK  0x05C80  40-byte random key, 10 dwords
 *   RETA   0x05C00  128-entry redirection table, 32 dwords,
 *                   4 one-byte entries per dword; each entry holds the
 *                   queue index (low 4 bits).
 *   RXCSUM 0x05000  bit 13 PCSD: set = report RSS hash in the
 *                   descriptor, clear = report the packet checksum.
 *                   RSS and fragment checksum are mutually exclusive
 *                   (I350 7.1.2.8, "RSS Status field ... is enabled
 *                   when the RXCSUM.PCSD bit is set").
 *
 * RETA is indexed by the low 7 bits of the 32-bit Toeplitz hash. */
#define IGB_MRQC        0x05818
#define IGB_RSSRK       0x05C80
#define IGB_RETA        0x05C00
#define IGB_RXCSUM      0x05000

/* MRQC.Multiple Receive Queues Enable values. */
#define IGB_MRQC_MRQE_OFF      0x0u
#define IGB_MRQC_MRQE_RSS_16Q  0x2u   /* 010b: RSS for sixteen queues */
#define IGB_MRQC_MRQE_RSS      0x6u   /* 110b: RSS (no VT)            */
#define IGB_MRQC_MRQE_MASK     0x7u

/* MRQC RSS Field Enable bits (31:16).  We enable the IPv4 and TCP/IPv4
 * inputs, which is what the datasheet's verification suite exercises
 * and what QEMU's igb model actually hashes. */
#define IGB_MRQC_RSS_FIELD_IPV4      0x00020000u
#define IGB_MRQC_RSS_FIELD_TCPIPV4   0x00010000u
#define IGB_MRQC_RSS_FIELD_IPV6      0x00100000u
#define IGB_MRQC_RSS_FIELD_TCPIPV6   0x00200000u

#define IGB_RXCSUM_PCSD  0x00002000u   /* bit 13: packet checksum disable */

#define IGB_RSS_KEY_LEN   40
#define IGB_RETA_ENTRIES  128

/* ---- WP-11a: statistics registers (spec 4.6) ----
 * I350 datasheet register summary (lines 51805-51860) and 82576EB
 * ch.8.11: GPRC 0x04074 good packets received, GPTC 0x04080 good
 * packets transmitted, both read-clear.  Reading them gives the driver
 * REAL hardware counters instead of only its own software tallies. */
#define IGB_GPRC        0x04074
#define IGB_GPTC        0x04080
#define IGB_RXERRC      0x0400C

/* ---- Advanced descriptor command/status bits ---- */
#define IGB_ADVTXD_DTYP_DATA  0x00300000u
#define IGB_ADVTXD_DEXT       0x20000000u
#define IGB_TXD_CMD_EOP       0x01000000u
#define IGB_TXD_CMD_IFCS      0x02000000u
#define IGB_TXD_CMD_RS        0x08000000u
#define IGB_STAT_DD           0x00000001u

/* BUG-0335 FIX (A8-17): advanced RX write-back status/error bits.
 *
 * The 32-bit wb.status_error word (offset 8 of the 16-byte advanced RX
 * descriptor) is SPLIT by field, per the 82576/I210 datasheet and Linux
 * v6.10 drivers/net/ethernet/intel/igb/e1000_defines.h /
 * e1000_82575.h union e1000_adv_rx_desc:
 *
 *   bits 15:0  status half (ring bookkeeping, NOT errors):
 *     DD   = 0x0001  descriptor done (buffer consumed by software)
 *     EOP  = 0x0002  end of packet (last buffer of the frame)
 *     IXSM = 0x0004  ignore checksum indication
 *     VP   = 0x0008  VLAN packet
 *   bits 23:16 extended status (RSS type, timestamps) - not errors
 *   bits 31:24 packet-error byte:
 *     CE   = 0x01000000  CRC / alignment error
 *     SE   = 0x02000000  symbol / coding error
 *     SEQ  = 0x04000000  sequence error (out-of-order fragments)
 *     CXE  = 0x10000000  carrier extension error
 *     TCPE = 0x20000000  TCP/UDP checksum error (hint, NOT fatal)
 *     IPE  = 0x40000000  IP checksum error (hint, NOT fatal)
 *     RXE  = 0x80000000  receive error (generic frame error)
 *
 * The previous "fix" transplanted the e1000e LEGACY RX descriptor's
 * one-byte errors mask (0x17 = CE|SE|SEQ|CXE as bits 4:0 of a SEPARATE
 * errors byte in the 20/16-byte legacy layout) onto this word.  Here
 * bit 0 is DD and bit 1 is EOP - both set on every completed frame - so
 * `status_error & 0x17` matched 100% of packets and every frame was
 * dropped: RX was completely dead.
 *
 * Linux semantics (igb_main.c): a frame with any of CE|SE|SEQ|CXE|RXE
 * is dropped but the ring keeps running (igb_cleanup_headers applies
 * exactly E1000_RXDEXT_ERR_FRAME_ERR_MASK = CE|SE|SEQ|CXE|RXE);
 * checksum errors are recorded, never dropped; a non-EOP descriptor is
 * consumed and its buffer chained to the frame (igb_is_non_eop). */
#define IGB_RXD_STAT_EOP              0x00000002u  /* status: end of packet */
#define IGB_RXDEXT_STATERR_CE         0x01000000u  /* error: CRC error */
#define IGB_RXDEXT_STATERR_SE         0x02000000u  /* error: symbol error */
#define IGB_RXDEXT_STATERR_SEQ        0x04000000u  /* error: sequence error */
#define IGB_RXDEXT_STATERR_CXE        0x10000000u  /* error: carrier extension */
#define IGB_RXDEXT_STATERR_RXE        0x80000000u  /* error: receive error */
#define IGB_RXDEXT_ERR_FRAME_ERR_MASK (IGB_RXDEXT_STATERR_CE  | \
                                       IGB_RXDEXT_STATERR_SE  | \
                                       IGB_RXDEXT_STATERR_SEQ | \
                                       IGB_RXDEXT_STATERR_CXE | \
                                       IGB_RXDEXT_STATERR_RXE)

/* WP-11a (spec 4.5): queue count is now a RUNTIME value.  The 82576
 * datasheet and the QEMU igb model both provide 16 RX/TX queue blocks
 * (I350 Table 8-6: RDBAL[n] at 0xC000 + 0x40*n for n=0..7, with the
 * legacy aliases 0x2800/0x2900/0x2A00/0x2B00; TX at 0xE000 + 0x40*n).
 * Every queue is programmed and ENABLED, and RX is steered across them
 * by RSS.  IGB_NUM_QUEUES is the compile-time ceiling/buffer dimension;
 * d->num_rx_queues / d->num_tx_queues carry what was actually brought
 * up so a smaller-MSI-X machine still works. */
#define IGB_NUM_QUEUES  4     /* WP-11a: programmed queues (was 2) */
#define IGB_MAX_QUEUES  16    /* hardware ceiling (I350/82576)     */
#define IGB_NUM_DESC    32
#define IGB_BUF_SIZE    2048

/* Advanced TX descriptor. */
typedef struct {
    u64 addr;
    u32 cmd_type_len;
    u32 olinfo_status;    /* WB: status (DD bit0) */
} __attribute__((packed)) driver_nic_igb_tx_desc_t;

/* Advanced RX descriptor -- 16 bytes TOTAL.  Write-back layout per the
 * QEMU igb model (which matches e1000e): status_error is a 32-bit word
 * at offset 8 (DD = bit0), packet length at offset 12, vlan at 14.
 * The write-back overlays the header-address half (offset 8-15). */
typedef struct {
    u64 pkt_addr;         /* read: data buffer */
    union {
        u64 hdr_addr;     /* read: header buffer (0 = none) */
        struct {
            u32 status_error;   /* WB offset 8:  DD = bit0 */
            u16 length;         /* WB offset 12: packet length */
            u16 vlan;           /* WB offset 14 */
        } wb;
    };
} __attribute__((packed)) driver_nic_igb_rx_desc_t;

typedef struct {
    volatile u32 *mmio;
    volatile driver_nic_igb_tx_desc_t *tx_descs[IGB_NUM_QUEUES];
    volatile driver_nic_igb_rx_desc_t *rx_descs[IGB_NUM_QUEUES];
    u8 *tx_bufs[IGB_NUM_QUEUES][IGB_NUM_DESC];
    u8 *rx_bufs[IGB_NUM_QUEUES][IGB_NUM_DESC];
    /* ---- WP-11a: per-queue cursors (were single tx_tail/rx_tail) ---- */
    int rx_tail[IGB_NUM_QUEUES];
    int tx_tail[IGB_NUM_QUEUES];
    int rx_rr;                       /* round-robin RX service cursor */
    int tx_rr;                       /* round-robin TX queue cursor   */
    u16 num_rx_queues;               /* queues actually enabled         */
    u16 num_tx_queues;
    u8  tx_inflight[IGB_NUM_QUEUES * IGB_NUM_DESC];  /* per-queue slots  */
    u8  rx_frag;                     /* BUG-0335: inside a multi-buffer frame */
    u8  bus, dev, func;
    int up;
    u8  mac[6];
    u64 tx_packets, rx_packets;
    u64 rx_dropped;                  /* BUG-0335: error/fragment frames dropped */
    u64 queue_rx[IGB_NUM_QUEUES];    /* per-queue RX frame counters      */
    u64 queue_tx[IGB_NUM_QUEUES];    /* per-queue TX frame counters      */
    u64 rss_hit[IGB_NUM_QUEUES];     /* frames whose RSS hash chose queue q */
    u32 last_rss_hash;               /* last hash read from a descriptor */
    /* ---- WP-11a: interrupt routing (MSI-X preferred, MSI, then poll) ---- */
    u8  irq_mode;                    /* bus_pci_irq_mode_t               */
    u8  irq_vector;                  /* LAPIC vector bound, 0 = none     */
    u16 num_msix_vectors;            /* table entries the device has     */
    volatile u32 irq_rx_count;       /* RX causes taken in the handler   */
    volatile u32 irq_other_count;
    /* ---- WP-11a: RSS state (spec 4.5) ---- */
    u8  rss_enabled;
    u8  rss_table_size;
    u8  rss_key_len;
    u32 rss_type;                    /* MRQC RSS Field Enable bits       */
    u8  reta_shadow[IGB_RETA_ENTRIES];   /* what we programmed (readback)  */
    u8  rss_key_shadow[IGB_RSS_KEY_LEN];
    /* ---- WP-11a: hardware statistics (spec 4.6) ---- */
    u64 hw_gprc, hw_gptc, hw_rxerr;
} driver_nic_igb_dev_t;

static driver_nic_igb_dev_t g_igb;

static const u16 driver_nic_igb_ids[] = { 0x10C9, 0x1521 };

static u8 *driver_nic_igb_dma_page = NULL;
static int driver_nic_igb_dma_off = 0;

static void *driver_nic_igb_dma_alloc(int size) {
    if (size > (int)PMM_PAGE_SIZE) return (void *)(uintptr_t)mem_pmm_alloc_frame();
    if (driver_nic_igb_dma_page == NULL || driver_nic_igb_dma_off + size > (int)PMM_PAGE_SIZE) {
        driver_nic_igb_dma_page = (u8 *)(uintptr_t)mem_pmm_alloc_frame();
        if (driver_nic_igb_dma_page == NULL) return NULL;
        driver_nic_igb_dma_off = 0;
    }
    driver_nic_igb_dma_off = (driver_nic_igb_dma_off + 15) & ~15;
    void *p = driver_nic_igb_dma_page + driver_nic_igb_dma_off;
    driver_nic_igb_dma_off += size;
    return p;
}

static void driver_nic_igb_pci_enable(driver_nic_igb_dev_t *d) {
    u32 cs = driver_pci_read_config(d->bus, d->dev, d->func, 0x04);
    cs = (cs & 0xFFFF0000) | 0x0107;
    driver_pci_write_config(d->bus, d->dev, d->func, 0x04, cs);
}

static u32 driver_nic_igb_reg(driver_nic_igb_dev_t *d, u32 off) {
    return mmio_read32((volatile void *)((u8 *)d->mmio + off));
}
static void driver_nic_igb_wreg(driver_nic_igb_dev_t *d, u32 off, u32 v) {
    mmio_write32((volatile void *)((u8 *)d->mmio + off), v);
}

static int driver_nic_igb_setup_txq(driver_nic_igb_dev_t *d, int q) {
    d->tx_descs[q] =
        (volatile driver_nic_igb_tx_desc_t *)(uintptr_t)mem_pmm_alloc_frame();
    if (!d->tx_descs[q]) return -1;
    memset((void *)d->tx_descs[q], 0, PMM_PAGE_SIZE);
    u32 base = IGB_TXQ_BASE(q);
    for (int i = 0; i < IGB_NUM_DESC; i++) {
        d->tx_bufs[q][i] = (u8 *)driver_nic_igb_dma_alloc(IGB_BUF_SIZE);
        if (!d->tx_bufs[q][i]) return -1;
    }
    driver_nic_igb_wreg(d, base + IGB_Q_DBAL, (u32)(uintptr_t)d->tx_descs[q]);
    driver_nic_igb_wreg(d, base + IGB_Q_DBAH, 0);
    driver_nic_igb_wreg(d, base + IGB_Q_DLEN,
             (u32)(sizeof(driver_nic_igb_tx_desc_t) * IGB_NUM_DESC));
    driver_nic_igb_wreg(d, base + IGB_Q_DH, 0);
    driver_nic_igb_wreg(d, base + IGB_Q_DT, 0);
    driver_nic_igb_wreg(d, base + IGB_Q_DCTL, IGB_Q_ENABLE);
    return 0;
}

static int driver_nic_igb_setup_rxq(driver_nic_igb_dev_t *d, int q) {
    d->rx_descs[q] =
        (volatile driver_nic_igb_rx_desc_t *)(uintptr_t)mem_pmm_alloc_frame();
    if (!d->rx_descs[q]) return -1;
    memset((void *)d->rx_descs[q], 0, PMM_PAGE_SIZE);
    u32 base = IGB_RXQ_BASE(q);
    for (int i = 0; i < IGB_NUM_DESC; i++) {
        d->rx_bufs[q][i] = (u8 *)driver_nic_igb_dma_alloc(IGB_BUF_SIZE);
        if (!d->rx_bufs[q][i]) return -1;
        d->rx_descs[q][i].pkt_addr = (u64)(uintptr_t)d->rx_bufs[q][i];
        d->rx_descs[q][i].hdr_addr = 0;
        d->rx_descs[q][i].wb.status_error = 0;
        d->rx_descs[q][i].wb.length = 0;
    }
    driver_nic_igb_wreg(d, base + IGB_Q_DBAL, (u32)(uintptr_t)d->rx_descs[q]);
    driver_nic_igb_wreg(d, base + IGB_Q_DBAH, 0);
    driver_nic_igb_wreg(d, base + IGB_Q_DLEN,
             (u32)(sizeof(driver_nic_igb_rx_desc_t) * IGB_NUM_DESC));
    driver_nic_igb_wreg(d, base + IGB_Q_DH, 0);
    driver_nic_igb_wreg(d, base + IGB_Q_DT, IGB_NUM_DESC - 1);
    /* SRRCTL: advanced single-buffer descriptors, 2 KiB buffers. */
    driver_nic_igb_wreg(d, base + 0x0C,
             IGB_SRRCTL_DESCTYPE_ADV_ONEBUF | IGB_SRRCTL_BSIZEPKT_2KB);
    driver_nic_igb_wreg(d, base + IGB_Q_DCTL, IGB_Q_ENABLE);
    return 0;
}

/* ================================================================== */
/* WP-11a: MSI/MSI-X interrupt routing (spec 4.4)                      */
/* ================================================================== */

/* The interrupt handler runs in IRQ context.  It must clear the cause
 * at the DEVICE (EICR is read-clear: reading it deasserts the level)
 * and record what happened; it must NOT run the whole RX path, because
 * that would copy packet data with interrupts disabled.  net_poll()
 * still drains the rings from timer/task context - the interrupt's job
 * here is to prove the MSI/MSI-X route is live and to keep the device
 * from holding the line asserted. */
static void driver_nic_igb_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    driver_nic_igb_dev_t *d = (driver_nic_igb_dev_t *)ctx;
    if (!d || !d->mmio) return;

    u32 cause = driver_nic_igb_reg(d, IGB_EICR);   /* read clears */
    if (cause & (IGB_EICR_RXQ(0) | IGB_EICR_RXQ(1) |
                 IGB_EICR_RXQ(2) | IGB_EICR_RXQ(3)))
        d->irq_rx_count++;
    else
        d->irq_other_count++;
    /* Re-arm: nothing to mask in MSI-X mode - EICR read-clear plus the
     * unmasked EIMS bits are enough for the device to raise again. */
}

/* Route the NIC interrupt through the WP-09a bus interface.  Order of
 * preference, exactly as spec 4.4 requires:
 *
 *   1. MSI-X when the PCI capability exists (the 82576/I350 target
 *      silicon provides 10 table entries; QEMU's igb model does too);
 *   2. MSI when only that capability exists (the real 82574/82583V
 *      datasheet documents MSI at 0xD0 and no MSI-X at all);
 *   3. otherwise leave irq_mode = NONE and keep polling.
 *
 * The driver NEVER assumes a mode: it asks the bus what the device
 * actually advertises. */
static void driver_nic_igb_irq_setup(driver_nic_igb_dev_t *d, u8 bus, u8 dev, u8 func) {
    d->irq_mode = 0;      /* BUS_PCI_IRQ_NONE */
    d->irq_vector = 0;

    const bus_pci_dev_t *bdev = bus_pci_find(bus, dev, func);
    if (!bdev) return;
    d->num_msix_vectors = (u16)(bdev->cap_msix ? bdev->msix_count : 0);
    if (!bdev->cap_msix && !bdev->cap_msi) return;

    int vec = bus_pci_irq_alloc(bdev, bdev->cap_msix ? 0 : -1,
                                driver_nic_igb_irq_handler, d, "igb");
    if (vec < 0) return;      /* degrades to polling, reported honestly */
    d->irq_vector = (u8)vec;
    d->irq_mode = (u8)bus_pci_irq_mode(bdev);

    /* Program the extended interrupt registers so that the DEVICE
     * actually raises the vector we bound.
     *
     * In MSI-X mode (GPIE.MSIX_MODE=1) the cause/mask registers are the
     * extended ones and IVAR assigns queues to vectors.  With one vector
     * for the whole device we point every queue slot at vector 0 and
     * unmask all the RX queue causes plus "other". */
    driver_nic_igb_wreg(d, IGB_EIMC, 0xFFFFFFFFu);   /* mask everything   */
    driver_nic_igb_wreg(d, IGB_EIAC, 0xFFFFFFFFu);   /* auto-clear all    */
    if (bdev->cap_msix) {
        u32 gpie = IGB_GPIE_MSIX_MODE | IGB_GPIE_EIAME | IGB_GPIE_PBA;
        driver_nic_igb_wreg(d, IGB_GPIE, gpie);
        /* IVAR0 covers queues 0..3 (8 bits each).  Set the VALID bit and
         * vector index 0 for each: 0x80 = valid | vector 0. */
        driver_nic_igb_wreg(d, IGB_IVAR0,
                           0x80808080u | 0x80808080u);
        driver_nic_igb_wreg(d, IGB_IVAR_MISC, 0x00008080u);
    } else {
        driver_nic_igb_wreg(d, IGB_GPIE, 0);
    }
    /* Unmask: RX queue 0..3 causes + TX queue 0 + other. */
    u32 unmask = IGB_EICR_RXQ(0) | IGB_EICR_RXQ(1) |
                 IGB_EICR_RXQ(2) | IGB_EICR_RXQ(3) |
                 IGB_EICR_TXQ(0) | IGB_EICR_OTHER;
    driver_nic_igb_wreg(d, IGB_EIMS, unmask);
    /* Throttle: EITR value 0 disables moderation (fastest response).
     * QEMU igb honours this register per vector. */
    driver_nic_igb_wreg(d, IGB_EITR(0), 0);
}

/* ================================================================== */
/* WP-11a: RSS (spec 4.5)                                             */
/* ================================================================== */

/* Default 40-byte RSS key.  The datasheet's verification suite (I350
 * 7.1.2.8.3, "RSS Verification Suite", extracted text lines 37715+)
 * publishes exactly this key together with expected hash values, which
 * is why it is used here: programming the documented key means the
 * hardware hash can be checked against Intel's own published vectors
 * instead of against our own implementation. */
static const u8 g_igb_rss_key[IGB_RSS_KEY_LEN] = {
    0x6d, 0x5a, 0x56, 0xda, 0x25, 0x5b, 0x0e, 0xc2,
    0x41, 0x67, 0x25, 0x3d, 0x43, 0xa3, 0x8f, 0xb0,
    0xd0, 0xca, 0x2b, 0xcb, 0xae, 0x7b, 0x30, 0xb4,
    0x77, 0xcb, 0x2d, 0xa3, 0x80, 0x30, 0xf2, 0x0c,
    0x6a, 0x42, 0xb7, 0x3b, 0xbe, 0xac, 0x01, 0xfa,
};

/* Program RSSRK, RETA and MRQC, then read everything back.
 *
 * The readback is the point: RSS is only claimed "enabled" when the
 * registers come back with the values we wrote.  A device (or model)
 * that silently ignores MRQC leaves rss_enabled = 0 and the queue
 * report says so - no fabricated "RSS works". */
static void driver_nic_igb_rss_setup(driver_nic_igb_dev_t *d) {
    d->rss_enabled = 0;
    d->rss_table_size = 0;
    d->rss_key_len = 0;
    d->rss_type = 0;

    u16 rxq = d->num_rx_queues;
    if (rxq < 1) return;

    /* RXCSUM.PCSD must be SET for the RSS hash to be reported in the
     * advanced descriptor (I350 8.10.12 PCSD bit 13: "1b (checksum
     * disable) - RSS Hash value is reported").  RXCSUM may only be
     * written while RCTL.RXEN is clear, so this runs before RX enable. */
    driver_nic_igb_wreg(d, IGB_RXCSUM, IGB_RXCSUM_PCSD);

    /* RSSRK: 10 dwords */
    for (int i = 0; i < IGB_RSS_KEY_LEN / 4; i++) {
        u32 w = (u32)g_igb_rss_key[i * 4 + 0] |
                ((u32)g_igb_rss_key[i * 4 + 1] << 8) |
                ((u32)g_igb_rss_key[i * 4 + 2] << 16) |
                ((u32)g_igb_rss_key[i * 4 + 3] << 24);
        driver_nic_igb_wreg(d, IGB_RSSRK + 4 * i, w);
    }
    for (int i = 0; i < IGB_RSS_KEY_LEN; i++)
        d->rss_key_shadow[i] = g_igb_rss_key[i];

    /* RETA: 128 entries, 4 per dword.  Spread round-robin over the
     * queues we actually enabled so every queue receives traffic. */
    for (int i = 0; i < IGB_RETA_ENTRIES / 4; i++) {
        u32 w = 0;
        for (int k = 0; k < 4; k++) {
            u8 q = (u8)((i * 4 + k) % rxq);
            d->reta_shadow[i * 4 + k] = q;
            w |= (u32)q << (8 * k);
        }
        driver_nic_igb_wreg(d, IGB_RETA + 4 * i, w);
    }

    /* MRQC: RSS over 16 queues (010b) plus the IPv4 / TCP-IPv4 hash
     * inputs.  Values from the 82576EB datasheet 8.10.20 (extracted
     * lines 57000-57080). */
    u32 mrqc = IGB_MRQC_MRQE_RSS_16Q |
               IGB_MRQC_RSS_FIELD_IPV4 |
               IGB_MRQC_RSS_FIELD_TCPIPV4 |
               IGB_MRQC_RSS_FIELD_IPV6 |
               IGB_MRQC_RSS_FIELD_TCPIPV6;
    driver_nic_igb_wreg(d, IGB_MRQC, mrqc);

    /* ---- readback verification ---- */
    u32 mrqc_rb = driver_nic_igb_reg(d, IGB_MRQC);
    if ((mrqc_rb & IGB_MRQC_MRQE_MASK) == IGB_MRQC_MRQE_OFF) return;

    int key_ok = 1;
    for (int i = 0; i < IGB_RSS_KEY_LEN / 4; i++) {
        u32 w = (u32)g_igb_rss_key[i * 4 + 0] |
                ((u32)g_igb_rss_key[i * 4 + 1] << 8) |
                ((u32)g_igb_rss_key[i * 4 + 2] << 16) |
                ((u32)g_igb_rss_key[i * 4 + 3] << 24);
        if (driver_nic_igb_reg(d, IGB_RSSRK + 4 * i) != w) { key_ok = 0; break; }
    }
    if (!key_ok) return;

    int table_ok = 1;
    for (int i = 0; i < IGB_RETA_ENTRIES / 4; i++) {
        u32 want = 0;
        for (int k = 0; k < 4; k++)
            want |= (u32)d->reta_shadow[i * 4 + k] << (8 * k);
        if (driver_nic_igb_reg(d, IGB_RETA + 4 * i) != want) { table_ok = 0; break; }
    }
    if (!table_ok) return;

    d->rss_enabled = 1;
    d->rss_table_size = IGB_RETA_ENTRIES;
    d->rss_key_len = IGB_RSS_KEY_LEN;
    d->rss_type = mrqc_rb & 0xFFFF0000u;
}

static int driver_nic_igb_setup(driver_nic_igb_dev_t *d, u8 bus, u8 dev, u8 func) {
    memset(d, 0, sizeof(*d));
    d->bus = bus; d->dev = dev; d->func = func;

    u32 bar0 = driver_pci_read_bar(bus, dev, func, 0);
    if (!bar0) return -1;   /* needs MMIO */
    /* BUG-0332 (A8-14): read_bar strips the space-type bits, so the old
     * (bar0 & 0x1) test could never fire. Check the raw config dword. */
    if (driver_pci_read_config(bus, dev, func, 0x10) & 0x1) return -1;
    driver_nic_igb_pci_enable(d);
    d->mmio = (volatile u32 *)(uintptr_t)(bar0 & 0xFFFFFFF0);

    /* MAC: RAL0/RAH0. */
    u32 mac_low = driver_nic_igb_reg(d, IGB_RAL0);
    u32 mac_high = driver_nic_igb_reg(d, IGB_RAL0 + 4);
    d->mac[0] = mac_low & 0xFF;
    d->mac[1] = (mac_low >> 8) & 0xFF;
    d->mac[2] = (mac_low >> 16) & 0xFF;
    d->mac[3] = (mac_low >> 24) & 0xFF;
    d->mac[4] = mac_high & 0xFF;
    d->mac[5] = (mac_high >> 8) & 0xFF;
    if (d->mac[0] == 0 && d->mac[1] == 0 && d->mac[2] == 0) {
        /* No NVM address visible: synthesise a locally administered one
         * derived from the PCI address (never all-zero) and program it
         * back so hardware filtering matches. */
        d->mac[0] = 0x02;
        d->mac[1] = 0x00;
        d->mac[2] = 0x5E;
        d->mac[3] = bus;
        d->mac[4] = dev;
        d->mac[5] = func;
        u32 lo = d->mac[0] | ((u32)d->mac[1] << 8) |
                 ((u32)d->mac[2] << 16) | ((u32)d->mac[3] << 24);
        u32 hi = d->mac[4] | ((u32)d->mac[5] << 8) | (1u << 31);
        driver_nic_igb_wreg(d, IGB_RAL0, lo);
        driver_nic_igb_wreg(d, IGB_RAL0 + 4, hi);
    }

    driver_nic_igb_wreg(d, IGB_CTRL, IGB_CTRL_FD | IGB_CTRL_ASDE | IGB_CTRL_SLU);
    driver_nic_igb_wreg(d, IGB_IMC, 0xFFFFFFFFu);

    /* Start PHY auto-negotiation via MDIC (PHY 1, register 0 = BMCR).
     * Without it STATUS.LU stays clear: the 82576 only delivers inbound
     * frames when the link is up (e1000x_rx_ready checks LU), so DHCP
     * offers would never reach the RX ring.  BMCR = 100M | full duplex
     * | AN enable | AN restart.  The negotiation completes after a
     * short delay, so poll STATUS.LU for up to ~2 s. */
    {
        const u32 MDIC   = 0x00020u;
        const u32 OP_WR  = 0x04000000u;
        const u32 READY  = 0x10000000u;
        u32 mdic = 0x1340u | (1u << 21) | OP_WR;   /* data | PHY1 | write */
        driver_nic_igb_wreg(d, MDIC, mdic);
        for (int t = 0; t < 1000000; t++) {
            if (driver_nic_igb_reg(d, MDIC) & READY) break;
        }
        u64 t0 = core_timer_ticks();
        while (core_timer_ticks() - t0 < 200) {          /* 200 ticks = 2 s */
            if (driver_nic_igb_reg(d, IGB_STATUS) & IGB_STATUS_LU) break;
            for (volatile int spin = 0; spin < 1000; spin++) { }
        }
    }

    /* WP-11a: bring up as many queues as we allocated ring memory for.
     * RSS needs >= 2 RX queues to demonstrate distribution; with one
     * queue RSS is pointless and we report it as disabled rather than
     * pretending. */
    u16 want_q = IGB_NUM_QUEUES;
    for (int q = 0; q < (int)want_q; q++) {
        if (driver_nic_igb_setup_txq(d, q) != 0) return -1;
        if (driver_nic_igb_setup_rxq(d, q) != 0) return -1;
        d->num_tx_queues = (u16)(q + 1);
        d->num_rx_queues = (u16)(q + 1);
    }
    if (d->num_rx_queues == 0) return -1;

    /* WP-11a (spec 4.5): RSS must be programmed BEFORE RCTL.EN - RXCSUM
     * is only writable while receive is disabled. */
    driver_nic_igb_rss_setup(d);

    driver_nic_igb_wreg(d, IGB_RCTL, 0);
    driver_nic_igb_wreg(d, IGB_RCTL,
             IGB_RCTL_EN | IGB_RCTL_UPE | IGB_RCTL_MPE |
             IGB_RCTL_BAM | IGB_RCTL_SECRC);
    driver_nic_igb_wreg(d, IGB_TIPG, 0x0060200Au);
    driver_nic_igb_wreg(d, IGB_TCTL,
             IGB_TCTL_EN | IGB_TCTL_PSP | (0x0Fu << 4) | (0x3Fu << 12));

    driver_nic_igb_pci_enable(d);

    /* WP-11a (spec 4.4): route the interrupt through WP-09a MSI/MSI-X.
     * Done after the rings exist so a cause raised immediately is safe. */
    driver_nic_igb_irq_setup(d, bus, dev, func);

    d->up = 1;

    return 0;
}

/* WP-11a spec 4.4: S3 resume replay (igb).
 *
 * Same shape as the e1000e hook: the platform reset wipes the device
 * registers, while the descriptor rings and packet buffers in RAM
 * survive.  Re-program the device against the EXISTING rings - no
 * re-allocation, no re-probe - so the resumed system keeps the same NIC
 * and MAC.
 *
 * The ring bases/head/tail are recovered from the driver's own ring
 * pointers, which is what makes this a replay rather than a re-init:
 * re-running setup_rxq() would allocate NEW frames and leak the old
 * ones.  Order follows the documented flow: disable RCTL, re-arm every
 * queue, then re-enable RCTL/TCTL. */
void driver_nic_igb_resume(void) {
    driver_nic_igb_dev_t *d = &g_igb;
    if (!d->up) return;
    if (!d->mmio) return;

    driver_pci_write_config(d->bus, d->dev, d->func,
                            0x10, (u32)(uintptr_t)d->mmio);
    driver_nic_igb_pci_enable(d);

    driver_nic_igb_wreg(d, IGB_RCTL, 0);
    driver_nic_igb_wreg(d, IGB_TCTL, 0);
    driver_nic_igb_wreg(d, IGB_IMC, 0xFFFFFFFFu);

    int nq = d->num_rx_queues ? d->num_rx_queues : 1;
    for (int q = 0; q < nq; q++) {
        if (!d->rx_descs[q]) continue;
        u32 rbase = IGB_RXQ_BASE(q);
        /* Clear the write-back state: a stale DD bit would make the
         * first post-resume poll consume a descriptor the device never
         * wrote, reading garbage as a frame. */
        for (int i = 0; i < IGB_NUM_DESC; i++) {
            d->rx_descs[q][i].pkt_addr = (u64)(uintptr_t)d->rx_bufs[q][i];
            d->rx_descs[q][i].hdr_addr = 0;
            d->rx_descs[q][i].wb.status_error = 0;
            d->rx_descs[q][i].wb.length = 0;
        }
        driver_nic_igb_wreg(d, rbase + IGB_Q_DBAL, (u32)(uintptr_t)d->rx_descs[q]);
        driver_nic_igb_wreg(d, rbase + IGB_Q_DBAH, 0);
        driver_nic_igb_wreg(d, rbase + IGB_Q_DLEN,
                 (u32)(sizeof(driver_nic_igb_rx_desc_t) * IGB_NUM_DESC));
        driver_nic_igb_wreg(d, rbase + IGB_Q_DH, 0);
        driver_nic_igb_wreg(d, rbase + IGB_Q_DT, IGB_NUM_DESC - 1);
        driver_nic_igb_wreg(d, rbase + 0x0C,
                 IGB_SRRCTL_DESCTYPE_ADV_ONEBUF | IGB_SRRCTL_BSIZEPKT_2KB);
        driver_nic_igb_wreg(d, rbase + IGB_Q_DCTL, IGB_Q_ENABLE);
    }

    int ntq = d->num_tx_queues ? d->num_tx_queues : 1;
    for (int q = 0; q < ntq; q++) {
        if (!d->tx_descs[q]) continue;
        u32 tbase = IGB_TXQ_BASE(q);
        memset((void *)d->tx_descs[q], 0, PMM_PAGE_SIZE);
        driver_nic_igb_wreg(d, tbase + IGB_Q_DBAL, (u32)(uintptr_t)d->tx_descs[q]);
        driver_nic_igb_wreg(d, tbase + IGB_Q_DBAH, 0);
        driver_nic_igb_wreg(d, tbase + IGB_Q_DLEN,
                 (u32)(sizeof(driver_nic_igb_tx_desc_t) * IGB_NUM_DESC));
        driver_nic_igb_wreg(d, tbase + IGB_Q_DH, 0);
        driver_nic_igb_wreg(d, tbase + IGB_Q_DT, 0);
        driver_nic_igb_wreg(d, tbase + IGB_Q_DCTL, IGB_Q_ENABLE);
    }

    /* RSS depends on RXCSUM, which is only writable with RCTL disabled
     * (the init path makes the same point) - so replay it here, before
     * re-enabling receive. */
    driver_nic_igb_rss_setup(d);

    driver_nic_igb_wreg(d, IGB_RCTL,
             IGB_RCTL_EN | IGB_RCTL_UPE | IGB_RCTL_MPE |
             IGB_RCTL_BAM | IGB_RCTL_SECRC);
    driver_nic_igb_wreg(d, IGB_TIPG, 0x0060200Au);
    driver_nic_igb_wreg(d, IGB_TCTL,
             IGB_TCTL_EN | IGB_TCTL_PSP | (0x0Fu << 4) | (0x3Fu << 12));
}

static int driver_nic_igb_ops_send(driver_nic_device_t *ndev, const void *buf, int len);
static int driver_nic_igb_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen);
static int driver_nic_igb_ops_link(driver_nic_device_t *ndev);
static int driver_nic_igb_ops_mac(driver_nic_device_t *ndev, u8 mac[6]);

static int driver_nic_igb_get_queue_info(driver_nic_device_t *ndev,
                                         nic_queue_info_t *out);
static int driver_nic_igb_get_irq_info(driver_nic_device_t *ndev,
                                       nic_irq_info_t *out);

static const driver_nic_ops_ext_t g_igb_ext_ops = {
    .get_queue_info = driver_nic_igb_get_queue_info,
    .get_irq_info   = driver_nic_igb_get_irq_info,
};

static const driver_nic_ops_t driver_nic_igb_nic_ops = {
    .send        = driver_nic_igb_ops_send,
    .recv        = driver_nic_igb_ops_recv,
    .link_status = driver_nic_igb_ops_link,
    .get_mac     = driver_nic_igb_ops_mac,
};

int driver_nic_igb_init(driver_pci_dev_t *pdev) {
    if (g_igb.up) return 0;

    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
        u16 vid = (u16)(ids & 0xFFFF);
        u16 did = (u16)(ids >> 16);
        /* BUG-0336 (A8-8): the loop only ever SET known, never cleared
         * it - the whitelist degraded to "any Intel device" and probed
         * AHCI/VGA BARs as NIC registers. Match vid AND did properly. */
        int known = 0;
        for (unsigned i = 0; i < sizeof(driver_nic_igb_ids) / sizeof(driver_nic_igb_ids[0]); i++)
            if (vid == 0x8086 && did == driver_nic_igb_ids[i]) { known = 1; break; }
        if (!known) return -1;
    } else {
        int found = 0;
        for (unsigned i = 0; i < sizeof(driver_nic_igb_ids) / sizeof(driver_nic_igb_ids[0]) && !found; i++) {
            if (driver_pci_find_device(0x8086, driver_nic_igb_ids[i], &bus, &dev, &func) == 0)
                found = 1;
        }
        if (!found) return -1;
    }

    if (driver_nic_igb_setup(&g_igb, bus, dev, func) != 0) {
        screen_console_puts(l0_tr_("net_igb_igb_init_failed"));
        return -1;
    }

    driver_nic_device_t nd;
    memset(&nd, 0, sizeof(nd));
    strcpy(nd.name, "igb");
    nd.type = NIC_TYPE_IGB;
    for (int k = 0; k < 6; k++) nd.mac[k] = g_igb.mac[k];
    nd.bus = bus; nd.dev = dev; nd.func = func;
    nd.vendor_id = 0x8086;
    u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
    nd.device_id = (u16)(ids >> 16);
    nd.priv = &g_igb;
    int idx = nic_dev_add(&nd, &driver_nic_igb_nic_ops);
    if (idx >= 0) nic_dev_set_ext(idx, &g_igb_ext_ops);

    char line[96];
    char n[24];
    strcpy(line, l0_tr_("net_igb_igb_at"));
    u64_to_hex(bus, n, 2);  strcat(line, n); strcat(line, ":");
    u64_to_hex(dev, n, 2);  strcat(line, n); strcat(line, ".");
    u64_to_hex(func, n, 1); strcat(line, n);
    strcat(line, " mac=");
    for (int k = 0; k < 6; k++) {
        u64_to_hex(g_igb.mac[k], n, 2); strcat(line, n);
        if (k < 5) strcat(line, ":");
    }
    strcat(line, (idx >= 0) ? " [registered]\n" : " [registry full]\n");
    screen_console_puts(line);
    return idx >= 0 ? 0 : -1;
}

/* WP-11a: per-queue TX.  The upper layer still hands us one frame at a
 * time, so the driver picks the queue itself.  Round-robin over the
 * enabled TX queues keeps every ring exercised and is the honest way to
 * demonstrate multi-queue TX without lying about parallel senders. */
static int driver_nic_igb_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    driver_nic_igb_dev_t *d = &g_igb;
    if (!d->up || len <= 0 || len > IGB_BUF_SIZE) return -1;

    int q = d->tx_rr % (d->num_tx_queues ? d->num_tx_queues : 1);
    d->tx_rr = (d->tx_rr + 1) % (d->num_tx_queues ? d->num_tx_queues : 1);

    int slot = d->tx_tail[q];
    /* BUG-0337 (A8-9): the pre-wait spun a million volatile reads for
     * EVERY slot's first use (descriptors start zeroed, DD can never be
     * set) and again after every TX timeout. Skip the wait for slots
     * with no descriptor in flight; the post-wait below is the real
     * completion check. */
    if (d->tx_inflight[q * IGB_NUM_DESC + slot])
        for (int t = 0; t < 1000000; t++) {
            if (d->tx_descs[q][slot].olinfo_status & IGB_STAT_DD) break;
        }
    memcpy(d->tx_bufs[q][slot], buf, len);
    d->tx_descs[q][slot].addr = (u64)(uintptr_t)d->tx_bufs[q][slot];
    d->tx_descs[q][slot].olinfo_status = 0;
    __asm__ volatile("sfence" ::: "memory");
    d->tx_descs[q][slot].cmd_type_len =
        ((u32)len & 0xFFFFu) |
        IGB_ADVTXD_DTYP_DATA | IGB_ADVTXD_DEXT |
        IGB_TXD_CMD_EOP | IGB_TXD_CMD_IFCS | IGB_TXD_CMD_RS;

    d->tx_tail[q] = (d->tx_tail[q] + 1) % IGB_NUM_DESC;
    d->tx_inflight[q * IGB_NUM_DESC + slot] = 1;
    driver_nic_igb_wreg(d, IGB_TXQ_BASE(q) + IGB_Q_DT, (u32)d->tx_tail[q]);

    /* Wait for the write-back DD bit (RS was set).
     * BUG-0328-style honest failure: a timeout returns -1 instead of
     * reporting success (the old code path counted the frame as sent). */
    int ok = 0;
    for (int t = 0; t < 1000000; t++) {
        if (d->tx_descs[q][slot].olinfo_status & IGB_STAT_DD) { ok = 1; break; }
    }
    d->tx_inflight[q * IGB_NUM_DESC + slot] = 0;
    if (ok) { d->tx_packets++; d->queue_tx[q]++; }
    return ok ? len : -1;
}

/* WP-11a (spec 4.5): service ALL enabled RX queues, not just queue 0.
 *
 * RSS steers frames to different queues by their Toeplitz hash, so a
 * driver that only ever reads queue 0 receives just the fraction of
 * traffic whose hash lands on queue 0 - and would then "prove" RSS is
 * broken.  We scan the queues round-robin and remember which queue each
 * delivered frame came from.
 *
 * The RSS hash itself is read from the descriptor write-back.  Layout
 * (Intel 82576EB datasheet 7.1.4.2 "Advanced Receive Descriptor" and
 * the QEMU model's union e1000_adv_rx_desc in hw/net/ihw_igb_regs.h):
 *
 *   offset 0: pkt_info  (u16)
 *   offset 2: hdr_info  (u16)
 *   offset 4: RSS hash  (u32)  <- ONLY when RXCSUM.PCSD = 1
 *   offset 8: status/error (u32), 12: length (u16), 14: vlan (u16)
 *
 * The device overwrites the read-side packet address, so the hash shows
 * up as the high 32 bits of our `pkt_addr` field. */
static int driver_nic_igb_ops_recv_one(driver_nic_igb_dev_t *d, int q,
                                       void *buf, int maxlen, int *got_rss,
                                       u32 *rss_hash) {
    volatile driver_nic_igb_rx_desc_t *desc = &d->rx_descs[q][d->rx_tail[q]];
    if (!(desc->wb.status_error & IGB_STAT_DD)) return 0;

    u32 staterr = desc->wb.status_error;

    /* WP-11a: capture the RSS hash before the descriptor is recycled.
     * Reading it unconditionally is safe: with PCSD=0 the same dword
     * holds IP-ID/checksum instead, and rss_enabled is what decides
     * whether the caller trusts it. */
    if (d->rss_enabled) {
        *rss_hash = (u32)(desc->pkt_addr >> 32);
        *got_rss = 1;
    } else {
        *got_rss = 0;
    }

    int eop = (staterr & IGB_RXD_STAT_EOP) != 0;
    /* BUG-0335 FIX (A8-17): drop a frame on a real receive error - CRC,
     * symbol, sequence, carrier-extension or generic receive error
     * (IGB_RXDEXT_ERR_FRAME_ERR_MASK: the packet-error byte in bits
     * 31:24 of the write-back word) - but keep the ring running, the
     * same drop-the-packet-not-the-ring semantics as Linux igb's
     * igb_cleanup_headers.  Checksum-error bits (TCPE/IPE) are hints,
     * not fatal - the stack does not offload checksums here anyway.
     * The old code tested `status_error & 0x17`, an e1000e
     * legacy-descriptor errors-byte mask that on this word covers
     * DD|EOP|IXSM|VP - i.e. bits set on every completed frame - so RX
     * dropped 100% of traffic.
     * Non-EOP descriptors (frame spanning multiple 2 KiB buffers)
     * cannot be reassembled by this driver; Linux chains them into one
     * skb (igb_is_non_eop) while we must drop the whole frame honestly:
     * remember the fragmented state and discard buffers until the EOP
     * descriptor arrives. */
    int drop = d->rx_frag || !eop ||
               ((staterr & IGB_RXDEXT_ERR_FRAME_ERR_MASK) != 0);
    /* #30 (WP-fix-p2-p3-cleanup): defensive DMA-length clamp.  The
     * write-back length is a bare u16 (up to 65535) while the buffer
     * is IGB_BUF_SIZE (2048); a hostile device model or misprogrammed
     * SRRCTL made the memcpy read past the DMA page.  Oversized frames
     * take the drop path (buffer recycled, rx_dropped counted). */
    if (desc->wb.length > IGB_BUF_SIZE) drop = 1;
    d->rx_frag = eop ? 0 : 1;

    int len = 0;
    if (!drop) {
        len = desc->wb.length;
        if (len > maxlen) len = maxlen;
        if (len > 0) memcpy(buf, d->rx_bufs[q][d->rx_tail[q]], len);
        d->rx_packets++;
        d->queue_rx[q]++;
    } else {
        d->rx_dropped++;
    }

    /* Recycle: clear the write-back and re-present the buffer (shared
     * by the deliver and drop paths - a dropped frame must still give
     * its buffer back to the ring, otherwise the RX queue stalls). */
    desc->wb.status_error = 0;
    desc->wb.length = 0;
    desc->wb.vlan = 0;
    desc->hdr_addr = 0;
    desc->pkt_addr = (u64)(uintptr_t)d->rx_bufs[q][d->rx_tail[q]];
    __asm__ volatile("sfence" ::: "memory");
    d->rx_tail[q] = (d->rx_tail[q] + 1) % IGB_NUM_DESC;
    u32 rdt = (u32)((d->rx_tail[q] + IGB_NUM_DESC - 1) % IGB_NUM_DESC);
    driver_nic_igb_wreg(d, IGB_RXQ_BASE(q) + IGB_Q_DT, rdt);
    return len;
}

/* Scan every enabled RX queue; deliver from whichever has a frame. */
static int driver_nic_igb_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    driver_nic_igb_dev_t *d = &g_igb;
    if (!d->up) return -1;
    if (maxlen <= 0) return -1;

    int nq = d->num_rx_queues ? d->num_rx_queues : 1;
    for (int i = 0; i < nq; i++) {
        int q = (d->rx_rr + i) % nq;
        int got_rss = 0;
        u32 hash = 0;
        int rc = driver_nic_igb_ops_recv_one(d, q, buf, maxlen, &got_rss, &hash);
        if (rc != 0) {
            if (got_rss) {
                d->last_rss_hash = hash;
                /* Which queue did the device's hash actually pick?
                 * RETA entry = low 7 bits of the hash. */
                u8 idx = (u8)(hash & 0x7F);
                u8 pick = d->reta_shadow[idx] % (u8)nq;
                if (pick < IGB_NUM_QUEUES) d->rss_hit[pick]++;
            }
            d->rx_rr = (q + 1) % nq;
            return rc;
        }
    }
    return 0;
}

static int driver_nic_igb_ops_link(driver_nic_device_t *ndev) {
    (void)ndev;
    driver_nic_igb_dev_t *d = &g_igb;
    if (!d->up || !d->mmio) return -1;
    return (driver_nic_igb_reg(d, IGB_STATUS) & IGB_STATUS_LU) ? 1 : 0;
}

static int driver_nic_igb_ops_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    (void)ndev;
    driver_nic_igb_dev_t *d = &g_igb;
    if (!mac) return -1;
    for (int k = 0; k < 6; k++) mac[k] = d->mac[k];
    return 0;
}

/* ================================================================== */
/* WP-11a extension getters (spec 七)                                  */
/* ================================================================== */

/* Queue / RSS state.  Everything reported here was either programmed by
 * us and read back, or counted by us; nothing is assumed. */
static int driver_nic_igb_get_queue_info(driver_nic_device_t *ndev,
                                         nic_queue_info_t *out) {
    (void)ndev;
    driver_nic_igb_dev_t *d = &g_igb;
    if (!out || !d->up) return -1;

    out->num_tx_queues = d->num_tx_queues;
    out->num_rx_queues = d->num_rx_queues;
    out->num_msix_vectors = d->num_msix_vectors;
    out->rss_enabled = d->rss_enabled;
    out->rss_table_size = d->rss_table_size;
    out->rss_key_len = d->rss_key_len;
    out->rss_type = d->rss_type;
    for (int q = 0; q < NIC_MAX_QUEUES; q++) {
        out->queue_rx[q] = (q < IGB_NUM_QUEUES) ? d->queue_rx[q] : 0;
        out->queue_tx[q] = (q < IGB_NUM_QUEUES) ? d->queue_tx[q] : 0;
    }
    return 0;
}

static int driver_nic_igb_get_irq_info(driver_nic_device_t *ndev,
                                       nic_irq_info_t *out) {
    (void)ndev;
    driver_nic_igb_dev_t *d = &g_igb;
    if (!out || !d->up) return -1;

    out->mode = d->irq_mode;
    out->vector = d->irq_vector;
    out->num_vectors = (u8)(d->irq_mode == 3 /* BUS_PCI_IRQ_MSIX */ ? 1 : 0);
    switch (d->irq_mode) {
    case 3: strcpy(out->mode_name, "msix"); break;
    case 2: strcpy(out->mode_name, "msi");  break;
    case 1: strcpy(out->mode_name, "intx"); break;
    default: strcpy(out->mode_name, "polling"); break;
    }
    return 0;
}

/* Read the hardware statistics registers (spec 4.6).  GPRC/GPTC are
 * read-clear, so we accumulate them in the driver. */
void driver_nic_igb_update_stats(void) {
    driver_nic_igb_dev_t *d = &g_igb;
    if (!d->up || !d->mmio) return;
    d->hw_gprc += driver_nic_igb_reg(d, IGB_GPRC);
    d->hw_gptc += driver_nic_igb_reg(d, IGB_GPTC);
    d->hw_rxerr += driver_nic_igb_reg(d, IGB_RXERRC);
}

void driver_nic_igb_print_state(void) {
    driver_nic_igb_dev_t *d = &g_igb;
    char line[192];
    char n[24];
    if (!d->up) {
        screen_console_puts(l0_tr_("net_igb_igb_not_present"));
        return;
    }
    /* Refresh the read-clear hardware statistics before printing
     * them.  update_stats() existed but was never called, so every
     * counter printed as 0 even after traffic had flowed. */
    driver_nic_igb_update_stats();
    strcpy(line, l0_tr_("net_igb_igb_pci"));
    u64_to_hex(d->bus, n, 2); strcat(line, n); strcat(line, ":");
    u64_to_hex(d->dev, n, 2); strcat(line, n); strcat(line, ".");
    u64_to_hex(d->func, n, 1); strcat(line, n);
    strcat(line, " link=");
    strcat(line, (driver_nic_igb_reg(d, IGB_STATUS) & IGB_STATUS_LU) ? "up" : "down");
    strcat(line, " tx=");
    u64_to_str(d->tx_packets, n); strcat(line, n);
    strcat(line, " rx=");
    u64_to_str(d->rx_packets, n); strcat(line, n);
    strcat(line, " rxdrop=");
    u64_to_str(d->rx_dropped, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    /* WP-11a (spec 4.4 / 4.5): report the REAL queue, RSS and interrupt
     * state instead of the compile-time constants the old line printed. */
    strcpy(line, "igb: queues rx=");
    u64_to_str(d->num_rx_queues, n); strcat(line, n);
    strcat(line, " tx=");
    u64_to_str(d->num_tx_queues, n); strcat(line, n);
    strcat(line, " msix_vectors=");
    u64_to_str(d->num_msix_vectors, n); strcat(line, n);
    strcat(line, " irq=");
    switch (d->irq_mode) {
    case 3: strcat(line, "msix"); break;
    case 2: strcat(line, "msi"); break;
    case 1: strcat(line, "intx"); break;
    default: strcat(line, "polling"); break;
    }
    strcat(line, " vec=");
    u64_to_hex(d->irq_vector, n, 2); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, "igb: rss=");
    strcat(line, d->rss_enabled ? "on" : "off");
    strcat(line, " reta=");
    u64_to_str(d->rss_table_size, n); strcat(line, n);
    strcat(line, " keylen=");
    u64_to_str(d->rss_key_len, n); strcat(line, n);
    strcat(line, " type=0x");
    u64_to_hex(d->rss_type, n, 8); strcat(line, n);
    strcat(line, " last_hash=0x");
    u64_to_hex(d->last_rss_hash, n, 8); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    /* Per-queue distribution: the honest evidence that RSS is spreading
     * frames rather than everything landing on queue 0. */
    for (int q = 0; q < (int)d->num_rx_queues; q++) {
        strcpy(line, "igb: q");
        u64_to_str((u64)q, n); strcat(line, n);
        strcat(line, " rx=");
        u64_to_str(d->queue_rx[q], n); strcat(line, n);
        strcat(line, " tx=");
        u64_to_str(d->queue_tx[q], n); strcat(line, n);
        strcat(line, " rss_hits=");
        u64_to_str(d->rss_hit[q], n); strcat(line, n);
        strcat(line, "\n");
        screen_console_puts(line);
    }

    /* Hardware statistics (spec 4.6).  GPRC/GPTC/RXERRC are read-clear
     * registers, accumulated by driver_nic_igb_update_stats() which now
     * runs above; without this line the values were collected and then
     * never shown, which made them impossible to verify. */
    strcpy(line, "igb: hw gprc=");
    u64_to_str(d->hw_gprc, n); strcat(line, n);
    strcat(line, " gptc=");
    u64_to_str(d->hw_gptc, n); strcat(line, n);
    strcat(line, " rxerr=");
    u64_to_str(d->hw_rxerr, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);
}

/* ---- v2.0.0 file-local driver identity (collected at boot) ---- */
static int nic_probe_igb(void) { return driver_nic_igb_init(NULL); }
static const nic_drv_ops_t g_nic_probe_igb = { nic_probe_igb };
OC_DRIVER_DECL("nic", "igb", &g_nic_probe_igb, "Intel I210/I350 (igb)");
