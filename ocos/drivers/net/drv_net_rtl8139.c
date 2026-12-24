/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10b + WP-11b-realtek-wired-nic
 * File: drivers/net/drv_net_rtl8139.c
 * Purpose: Realtek RTL8139 family (8139 / 8139A / 8139B / 8139C / 8139D /
 *          8100 / 8101; PCI 10EC:8139 and 10EC:8138, plus the Accton clone
 *          1113:1211) 10/100 NIC driver for the WP-10b nic framework.
 *
 * Programming model (non-Plus mode; RTL8139C(L) Datasheet Rev. 1.6,
 * JATR-1076-21 - sections cited per definition below):
 *   - BAR0 (I/O space, 0x100 bytes) is the register window; the driver
 *     uses I/O ports (inb/outb/inw/outw/inl/outl).  [section 5 register map]
 *   - Four fixed TX descriptor slots (TSAD0-3 / TSD0-3).
 *   - One contiguous RX ring buffer (64 KiB + 16 wrap) with a read
 *     pointer (CAPR); each packet is prefixed with a 4-byte header
 *     (status 16b + length 16b).
 *   - WP-11b: interrupts.  The RTL8139 has NO MSI / MSI-X capability; it
 *     signals through the legacy INTx pin.  The handler is bound through
 *     the WP-09a bus interface (bus_pci_irq_alloc_intx).  It acknowledges
 *     (write-1-to-clear) the cause and masks ROK until the timer-context
 *     poller has drained the ring: the line is level-triggered, so leaving
 *     ROK armed with an unread frame in the buffer would re-enter forever.
 *     No frame is copied in interrupt context.
 *
 * C+ mode (WP-11b-fix1, KI-WP11B-13): the RTL8139C+ descriptor-ring mode
 * (datasheet 9.2) carries the hardware offloads - VLAN tag insertion and
 * de-tagging, IPv4/TCP/UDP checksum offload, TCP large send.  The driver
 * boots in non-Plus mode exactly as before and switches a chip that
 * reports PCI revision >= 0x20 (RTL8139C+, the 8139cp criterion) to C+
 * mode when offload is switched on (svc_net_offload.h).  QEMU's rtl8139
 * model emulates both modes, so the C+ path is verified there; on
 * RTL8139C(L) silicon without C+ mode the capability set is empty.
 */
#include "drv_net_api.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_pmm.h"
#include "bus_pci.h"        /* WP-11b: bus_pci_find() + bus_pci_irq_alloc_intx() */

#include <stdint.h>
#include "drv_framework.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

/* ---- x86 I/O port access ---- */
static inline void outb_p(u16 port, u8 v)  { __asm__ volatile("outb %0,%1" : : "a"(v), "Nd"(port)); }
static inline void outw_p(u16 port, u16 v) { __asm__ volatile("outw %0,%1" : : "a"(v), "Nd"(port)); }
static inline void outl_p(u16 port, u32 v) { __asm__ volatile("outl %0,%1" : : "a"(v), "Nd"(port)); }
static inline u8   inb_p(u16 port)         { u8 r; __asm__ volatile("inb %1,%0" : "=a"(r) : "Nd"(port)); return r; }
static inline u16  inw_p(u16 port)         { u16 r; __asm__ volatile("inw %1,%0" : "=a"(r) : "Nd"(port)); return r; }
static inline u32  inl_p(u16 port)         { u32 r; __asm__ volatile("inl %1,%0" : "=a"(r) : "Nd"(port)); return r; }

/* ---- Register offsets (I/O space) ----
 * RTL8139C(L) Datasheet Rev. 1.6, section 5 "Registers Description"
 * (6.x = the per-register section quoted next to each define). */
#define R8139_IDR0     0x00   /* 6.1/5: ID registers 0-5 (station address) */
#define R8139_MAR0     0x08   /* 5: multicast registers 0-7 (4-byte write only) */
#define R8139_TSD0     0x10   /* TX status desc 0..3 (4B each) */
#define R8139_TSAD0    0x20   /* TX start address desc 0..3 (4B each) */
#define R8139_RBSTART  0x30   /* RX buffer start (4B) */
#define R8139_CR       0x37   /* 6.4 command (1B) */
#define R8139_CAPR     0x38   /* 5: current address of packet read (2B) */
#define R8139_IMR      0x3C   /* 6.5 interrupt mask (2B) */
#define R8139_ISR      0x3E   /* 6.6 interrupt status (2B) */
#define R8139_TCR      0x40   /* 6.7 transmit config (4B) */
#define R8139_RCR      0x44   /* 6.8 receive config (4B) */
#define R8139_MPC      0x4C   /* 5: missed packet counter (24 bits, write clears) */
#define R8139_CFG9346  0x50   /* 6.9: 93C46 command (unlocks Config0-5 / BMCR / IDR writes) */
#define R8139_CONFIG1  0x52   /* 6.11 */
#define R8139_MSR      0x58   /* 6.12 media status (1B) */
#define R8139_BMCR     0x62   /* 6.18 basic mode control (2B) */
#define R8139_BMSR     0x64   /* 6.19 basic mode status (2B) */
#define R8139_ANAR     0x66   /* 6.20 auto-negotiation advertisement (2B) */
#define R8139_ANLPAR   0x68   /* 6.21 link partner ability (2B) */
#define R8139_TP_POLL  0xD9   /* 5: transmit poll (normal queue = bit 6) */

/* CR bits (6.4) */
#define R8139_CR_RST   0x10
#define R8139_CR_RE    0x08
#define R8139_CR_TE    0x04
#define R8139_CR_BUFE  0x01

/* TSD bits -- NOTE the OWN semantics (matches QEMU's model and Linux
 * 8139too): the chip SETS bit13 when the descriptor is handed back to
 * the host, and a plain size write (bit13 clear) triggers the send.
 * Writing the bit as a "go" flag stalls the transmitter. */
#define R8139_TSD_TOK  0x00008000u   /* bit 15: transmit OK */
#define R8139_TSD_OWN  0x00002000u   /* bit 13: handed back to host */
#define R8139_TSD_SIZE 0x00001FFFu   /* bits 0-12 */

/* ISR / IMR bits (6.5 / 6.6) */
#define R8139_ISR_SERR   0x8000
#define R8139_ISR_TIMOUT 0x4000
#define R8139_ISR_LENCHG 0x2000   /* cable length change */
#define R8139_ISR_FOVW   0x40     /* BUG-0330: RX FIFO overflow */
#define R8139_ISR_LINKCHG 0x20    /* packet underrun / link change */
#define R8139_ISR_RXOVW  0x10     /* BUG-0330: RX buffer overrun */
#define R8139_ISR_TERR   0x08
#define R8139_ISR_TOK    0x04
#define R8139_ISR_RERR   0x02
#define R8139_ISR_ROK    0x01
#define R8139_ISR_ALL    0xFFFF

/* RCR bits (6.8) */
#define R8139_RCR_AAP  0x00000001u   /* accept all physical */
#define R8139_RCR_APM  0x00000002u   /* accept physical match */
#define R8139_RCR_AM   0x00000004u   /* accept multicast */
#define R8139_RCR_AB   0x00000008u   /* accept broadcast */
/* RCR bits 12-11 RBLEN1,0 select the ring size the CHIP wraps at
 * (datasheet 6.8, text lines 1015-1019: 00 = 8k + 16, 01 = 16k + 16,
 * 10 = 32K + 16, 11 = 64K + 16 byte).  The driver owns a 64 KiB + 16 ring
 * and advances CAPR with 64 KiB arithmetic, so the chip must be told the
 * same size.  The WP-10b code never wrote these bits: the chip wrapped at
 * 8 KiB + 16 while the driver read linearly to 64 KiB, so every 8 KiB of
 * traffic desynchronised CAPR, hit a "bad header" and soft-reset the RX
 * path - harmless for ARP and pings, fatal for bulk TCP (live-caught by
 * the WP-11b throughput test: the transfer stalled after 8640 bytes). */
#define R8139_RCR_RBLEN_64K (0x3u << 11)
#define R8139_RCR_FTH  (0x7u << 13)  /* early Rx threshold 111: no threshold (6.8) */

/* The C+ mode receive filter: the same unicast/multicast/broadcast
 * acceptance without the non-Plus ring-size bits (the receive ring is the
 * descriptor ring in C+ mode). */
static inline u32 driver_nic_rtl8139_rcr_cplus(void) {
    return R8139_RCR_APM | R8139_RCR_AM | R8139_RCR_AB | R8139_RCR_FTH;
}

/* The receive configuration the driver programs at every (re)start: own
 * unicast, multicast (hash table) and broadcast, 64 KiB + 16 ring.  The
 * WRAP bit (7) stays 0 - "invalid when Rx buffer is selected to 64K bytes"
 * (6.8, text line 1043): at this size the chip wraps a packet that crosses
 * the ring end back to the ring start. */
static inline u32 driver_nic_rtl8139_rcr(void) {
    return R8139_RCR_APM | R8139_RCR_AM | R8139_RCR_AB |
           R8139_RCR_RBLEN_64K | R8139_RCR_FTH;
}

/* 9346CR (6.9) */
#define R8139_CFG9346_LOCK    0x00
#define R8139_CFG9346_UNLOCK  0xC0

/* ---- C+ mode registers (datasheet 9.2 and 6.33-6.35) ---------------- */
#define R8139_CPLUSCMD  0xE0   /* C+CR: 6.33, word access only */
#define R8139_RDSAR     0xE4   /* receive descriptor start address (64-bit, 0xE4-0xEB): 6.34 */
#define R8139_ETTHR     0xEC   /* early TX threshold: 6.35 (bits 7-6 = normal mode) */
/* C+CR bits (6.33) */
#define R8139_CP_MULRW  0x0008u  /* MulRW: PCI multiple read/write */
#define R8139_CP_RXCSUM 0x0020u  /* RxChkSum: receive checksum offload */
#define R8139_CP_RXVLAN 0x0040u  /* RxVLAN: receive VLAN de-tagging */
#define R8139_CP_RXEN   0x0002u  /* C+Rx */
#define R8139_CP_TXEN   0x0001u  /* C+Tx */

#define R8139_CP_DESCS  64      /* up to 64 consecutive descriptors per ring (9.2) */

/* Tx/Rx descriptor word 0 (9.2.1 / 9.2.2) */
#define R8139_DSC_OWN   0x80000000u  /* OWN */
#define R8139_DSC_EOR   0x40000000u  /* EOR */
#define R8139_DSC_FS    0x20000000u  /* FS */
#define R8139_DSC_LS    0x10000000u  /* LS */
#define R8139_TX_LGSEN  0x08000000u  /* LGSEN: large send (MSS in bits 26-16) */
#define R8139_TX_MSS_SHIFT 16
#define R8139_TX_MSS_MASK  0x07FFu
#define R8139_TX_IPCS   0x00040000u  /* IPCS: bit 18 */
#define R8139_TX_UDPCS  0x00020000u  /* UDPCS: bit 17 */
#define R8139_TX_TCPCS  0x00010000u  /* TCPCS: bit 16 */
#define R8139_TX_TAGC   0x00020000u  /* TAGC: word 1 bit 17 */
#define R8139_TX_STATUS_TES 0x00800000u  /* transmit error summary */
/* Rx status descriptor (OWN = 0) */
#define R8139_RX_LEN    0x00001FFFu  /* frame length incl. CRC */
#define R8139_RX_RES    0x00100000u  /* receive error summary */
#define R8139_RX_PID1   0x00020000u  /* protocol id 1 */
#define R8139_RX_PID0   0x00010000u  /* protocol id 0 */
#define R8139_RX_IPF    0x00008000u  /* IP checksum failure */
#define R8139_RX_UDPF   0x00004000u  /* UDP checksum failure */
#define R8139_RX_TCPF   0x00002000u  /* TCP checksum failure */
#define R8139_RX_TAVA   0x00010000u  /* word 1 bit 16: VLAN tag available */
#define R8139_RX_TAG_MASK 0x0000FFFFu
#define R8139_CP_RX_BUF (1536)     /* buffer size written into every Rx descriptor */
#define R8139_CP_TX_MAX 8300   /* largest large-send frame: 8 KiB payload + headers
                                * (14 + 20 + 20 + 8192 = 8246, the largest frame
                                * net_offload_tso_test builds) */

/* MSR bits (6.12) */
#define R8139_MSR_TXFCE  0x80   /* Tx flow control enable */
#define R8139_MSR_RXFCE  0x40   /* Rx flow control enable */
#define R8139_MSR_SPEED10 0x08   /* 1 = 10 Mbps, 0 = 100 Mbps */
#define R8139_MSR_LINKB  0x04   /* inverse of link: 0 = link OK */

/* BMCR bits (6.18) */
#define R8139_BMCR_RESET  0x8000
#define R8139_BMCR_SPD100 0x2000
#define R8139_BMCR_ANE    0x1000   /* auto-negotiation enable */
#define R8139_BMCR_RANEG  0x0200   /* restart auto-negotiation */
#define R8139_BMCR_DUPLEX 0x0100

/* BMSR bits (6.19) */
#define R8139_BMSR_ANEG_DONE 0x0020
#define R8139_BMSR_LINK     0x0004   /* 1 = valid link established */

/* ANLPAR / ANAR bits (6.20 / 6.21) */
#define R8139_AN_PAUSE 0x0400
#define R8139_AN_TXFD  0x0100
#define R8139_AN_TX    0x0080
#define R8139_AN_10FD  0x0040
#define R8139_AN_10    0x0020
#define R8139_AN_CSMA  0x0001

#define R8139_RX_RING 65536   /* datasheet: 64 KiB + 16 wrap */
#define R8139_RX_WRAP 16
#define R8139_TX_SLOTS 4

/* WP-11b: causes that are armed when the INTx line is bound.  TOK is
 * deliberately NOT armed: send() is synchronous (it waits for the slot's
 * TOK itself and acknowledges it), so a transmit interrupt would only add
 * a per-frame interrupt with nothing to do. */
#define R8139_IMR_ARMED \
    (R8139_ISR_ROK | R8139_ISR_RERR | R8139_ISR_RXOVW | R8139_ISR_FOVW | \
     R8139_ISR_LINKCHG | R8139_ISR_TERR | R8139_ISR_SERR | R8139_ISR_TIMOUT)

typedef struct {
    u16  io;
    u8   bus, dev, func;
    int  up;
    u8   mac[6];
    u8  *rx_ring;              /* 64 KiB + 16 wrap, identity-mapped */
    u32  rx_buf_phys;
    u16  capr;                 /* read offset into rx_ring */
    u8   tx_cur;               /* next TX slot */
    u8  *tx_bufs[R8139_TX_SLOTS];  /* identity-mapped DMA buffers */
    u64  tx_packets, rx_packets;
    /* ---- WP-11b ---- */
    int  irq_line;             /* legacy IRQ line bound, -1 = polling */
    volatile u8  rx_irq_masked; /* ROK masked until the poller drains */
    volatile u8  rx_ovw_pending;/* overflow seen by the handler */
    volatile u32 irq_rx_count, irq_err_count, irq_ovw_count, link_chg_count;
    u64  rx_missed;            /* MPC accumulator (read-clear) */
    /* ---- C+ mode (KI-WP11B-13) ---- */
    u8   revision;             /* PCI revision ID (>= 0x20: RTL8139C+) */
    u8   cp_mode;               /* 1: the C+ descriptor datapath is running */
    u32  cp_enabled;            /* offload bits in force */
    u8  *cp_tx_ring;            /* one descriptor in use, EOR set (1 page) */
    u8  *cp_rx_ring;            /* R8139_CP_DESCS descriptors (1 page) */
    u8  *cp_tx_buf;             /* frame buffer behind the Tx descriptor */
    u8  *cp_rx_buf[R8139_CP_DESCS];
    int  cp_rx_cur;             /* descriptor the poller reads next */
    u64  cp_tx_csum, cp_tx_tso, cp_tx_vlan;       /* Tx offload frames */
    u64  cp_rx_csum_checked, cp_rx_csum_bad, cp_rx_vlan;
    u64  cp_rx_res, cp_tx_err, cp_rx_underrun;
    /* last 8 C+ receive polls: descriptor index, both descriptor words
     * and what the poller did with them (diagnostics for the `rtl8139`
     * printout; OWN still set = the poller found nothing) */
    u32  cp_rx_tr[8][2];      /* [n][0] = descriptor word 0 as read,
                                 [n][1] = index | action << 8 | length << 16 */
    u8   cp_rx_tr_n;
} driver_nic_rtl8139_dev_t;

static driver_nic_rtl8139_dev_t g_rtl8139;

static const u16 driver_nic_rtl8139_ids[] = { 0x8139, 0x8138 };
static const u16 driver_nic_rtl8139_vendors[] = { 0x10EC, 0x1113 };

static int driver_nic_rtl8139_ops_send(driver_nic_device_t *dev, const void *buf, int len);
static int driver_nic_rtl8139_ops_recv(driver_nic_device_t *dev, void *buf, int maxlen);
static int driver_nic_rtl8139_ops_link(driver_nic_device_t *dev);
static int driver_nic_rtl8139_ops_mac(driver_nic_device_t *dev, u8 mac[6]);
static int driver_nic_rtl8139_ops_set_mac(driver_nic_device_t *dev, const u8 mac[6]);
static int driver_nic_rtl8139_write_mac(driver_nic_rtl8139_dev_t *d, const u8 mac[6]);
static int driver_nic_rtl8139_mac_valid(const u8 *m);
static int driver_nic_rtl8139_cp_send(driver_nic_rtl8139_dev_t *d, const void *buf, int len,
                                      const svc_net_offload_tx_t *req);
static int driver_nic_rtl8139_cp_recv(driver_nic_rtl8139_dev_t *d, void *buf, int maxlen,
                                      svc_net_offload_rx_t *rx);

static const driver_nic_ops_t driver_nic_rtl8139_nic_ops = {
    .send        = driver_nic_rtl8139_ops_send,
    .recv        = driver_nic_rtl8139_ops_recv,
    .link_status = driver_nic_rtl8139_ops_link,
    .get_mac     = driver_nic_rtl8139_ops_mac,
    .set_mac     = driver_nic_rtl8139_ops_set_mac,
};

static u32 driver_nic_rtl8139_ops_offload_caps(driver_nic_device_t *ndev);
static u32 driver_nic_rtl8139_ops_offload_get(driver_nic_device_t *ndev);
static u32 driver_nic_rtl8139_ops_offload_set(driver_nic_device_t *ndev, u32 enable);
static int driver_nic_rtl8139_ops_send_offload(driver_nic_device_t *ndev, const void *buf,
                                              int len, const svc_net_offload_tx_t *req);
static int driver_nic_rtl8139_ops_recv_offload(driver_nic_device_t *ndev, void *buf, int maxlen,
                                               svc_net_offload_rx_t *rx);
static int driver_nic_rtl8139_get_queue_info(driver_nic_device_t *dev, nic_queue_info_t *out);
static int driver_nic_rtl8139_get_irq_info(driver_nic_device_t *dev, nic_irq_info_t *out);

static const driver_nic_ops_ext_t g_rtl8139_ext_ops = {
    .get_queue_info = driver_nic_rtl8139_get_queue_info,
    .get_irq_info   = driver_nic_rtl8139_get_irq_info,
    .get_offload_caps = driver_nic_rtl8139_ops_offload_caps,
    .get_offload      = driver_nic_rtl8139_ops_offload_get,
    .set_offload      = driver_nic_rtl8139_ops_offload_set,
    .send_offload     = driver_nic_rtl8139_ops_send_offload,
    .recv_offload     = driver_nic_rtl8139_ops_recv_offload,
};

/* Ethernet CRC-32 (reflected polynomial 0xEDB88320, no final inversion):
 * the multicast hash index is the top 6 bits of this value over the
 * 6-byte address (8139too __set_rx_mode: bit_nr = ether_crc(addr) >> 26). */
static u32 driver_nic_rtl8139_eth_crc(const u8 *addr) {
    u32 crc = 0xFFFFFFFFu;
    for (int b = 0; b < 6; b++) {
        crc ^= addr[b];
        for (int i = 0; i < 8; i++) {
            u32 mask = (crc & 1u) ? 0xEDB88320u : 0u;
            crc = (crc >> 1) ^ mask;
        }
    }
    return crc;
}

/* Multicast hash filter (MAR0-7, 64-bit) + the AcceptMulticast bit.
 * An empty list writes an all-zero table and drops the accept bit, so the
 * chip never filters multicast through the power-on table contents.  The
 * MAR registers only accept 4-byte writes (datasheet section 5). */
static void driver_nic_rtl8139_set_multicast(driver_nic_rtl8139_dev_t *d,
                                             const u8 *addrs, int count) {
    u32 filter[2] = { 0, 0 };
    for (int i = 0; addrs && i < count; i++) {
        u32 bit_nr = driver_nic_rtl8139_eth_crc(addrs + i * 6) >> 26;
        filter[bit_nr >> 5] |= 1u << (bit_nr & 31u);
    }
    outl_p(d->io + R8139_MAR0 + 0, filter[0]);
    outl_p(d->io + R8139_MAR0 + 4, filter[1]);
    u32 rcr = inl_p(d->io + R8139_RCR);
    if (count > 0) rcr |= R8139_RCR_AM;
    else          rcr &= ~R8139_RCR_AM;
    outl_p(d->io + R8139_RCR, rcr);
}

static void driver_nic_rtl8139_pci_enable(driver_nic_rtl8139_dev_t *d) {
    const bus_pci_dev_t *bdev = bus_pci_find(d->bus, d->dev, d->func);
    if (bdev) { (void)bus_pci_enable_device(bdev); return; }
    /* Not in the bus table: the command register is still reachable
     * through the one bus accessor (IO + MEM + bus master). */
    u16 cmd = 0;
    if (bus_pci_read_config16(d->bus, d->dev, d->func, BUS_PCI_CFG_COMMAND, &cmd) != 0) return;
    cmd |= (u16)(BUS_PCI_CMD_IO | BUS_PCI_CMD_MEMORY | BUS_PCI_CMD_MASTER);
    (void)bus_pci_write_config16(d->bus, d->dev, d->func, BUS_PCI_CFG_COMMAND, cmd);
}

/* ---- WP-11b: hardware counters ------------------------------------------------ */
/* MPC is a 24-bit count of frames discarded on RX FIFO overflow; writing
 * any value clears it.  The driver accumulates it, the same read-clear
 * discipline Linux ethtool stats apply to RTL8139 counters. */
static void driver_nic_rtl8139_update_stats(driver_nic_rtl8139_dev_t *d) {
    if (!d->up) return;
    u32 missed = inl_p(d->io + R8139_MPC) & 0x00FFFFFFu;
    if (missed) {
        d->rx_missed += missed;
        outl_p(d->io + R8139_MPC, 0);
    }
}

/* ---- WP-11b: interrupt handling ---------------------------------------------------- */
/* Runs in interrupt context on the legacy INTx line (shared with whatever
 * else the firmware routed to it, so an empty cause is simply "not ours").
 * Acknowledge the cause (write-1-to-clear deasserts the level) and keep
 * ROK masked while a frame is still in the buffer; the actual frame copy
 * happens in recv() from the net poller. */
static void driver_nic_rtl8139_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    driver_nic_rtl8139_dev_t *d = (driver_nic_rtl8139_dev_t *)ctx;
    if (!d || !d->up) return;

    u16 imr = inw_p(d->io + R8139_IMR);
    u16 isr = (u16)(inw_p(d->io + R8139_ISR) & imr);
    if (!isr) return;

    if (isr & R8139_ISR_ROK) {
        d->rx_irq_masked = 1;            /* flag first: the poller may preempt */
        outw_p(d->io + R8139_IMR, (u16)(imr & ~(u16)R8139_ISR_ROK));
        d->irq_rx_count++;
    }
    if (isr & (R8139_ISR_RXOVW | R8139_ISR_FOVW)) {
        d->rx_ovw_pending = 1;           /* the soft reset runs in recv() */
        d->irq_ovw_count++;
    }
    if (isr & (R8139_ISR_RERR | R8139_ISR_TERR | R8139_ISR_SERR | R8139_ISR_TIMOUT))
        d->irq_err_count++;
    if (isr & R8139_ISR_LINKCHG)
        d->link_chg_count++;
    outw_p(d->io + R8139_ISR, isr);      /* W1C */
}

/* Re-arm ROK once the poller found the buffer empty.  A frame that arrived
 * while ROK was masked raises the line again right here (the ISR bit is
 * always set), so nothing waits on the next tick in that case. */
static void driver_nic_rtl8139_rx_irq_reenable(driver_nic_rtl8139_dev_t *d) {
    if (!d->rx_irq_masked) return;
    d->rx_irq_masked = 0;
    if (inw_p(d->io + R8139_ISR) & R8139_ISR_ROK) {
        /* still unread frames: leave ROK masked, let the caller drain first */
        d->rx_irq_masked = 1;
        return;
    }
    u16 imr = inw_p(d->io + R8139_IMR);
    outw_p(d->io + R8139_IMR, (u16)(imr | R8139_ISR_ROK));
}

/* Bind the INTx line through the WP-09a bus interface.  RTL8139 has no MSI
 * capability at all (no capability list on this generation of silicon), so
 * this is the only interrupt route the chip offers.  Failing to get a
 * line is reported as polling - never as a working interrupt. */
static void driver_nic_rtl8139_irq_setup(driver_nic_rtl8139_dev_t *d) {
    d->irq_line = -1;
    d->rx_irq_masked = 0;
    outw_p(d->io + R8139_IMR, 0);
    outw_p(d->io + R8139_ISR, R8139_ISR_ALL);

    const bus_pci_dev_t *bdev = bus_pci_find(d->bus, d->dev, d->func);
    if (!bdev) return;
    int line = bus_pci_irq_alloc_intx(bdev, driver_nic_rtl8139_irq_handler, d, "rtl8139");
    if (line < 0) return;
    d->irq_line = line;
    outw_p(d->io + R8139_IMR, (u16)R8139_IMR_ARMED);
}

/* ---- WP-11b: link partner / speed / duplex ---------------------------------- */
/* Speed comes from the chip's own MSR (the resolved media), duplex and the
 * flow-control state from the NWay registers: BMSR reports whether
 * negotiation completed, ANLPAR what the link partner can do (6.12, 6.19,
 * 6.21). */
static void driver_nic_rtl8139_link_info(driver_nic_rtl8139_dev_t *d,
                                         int *speed, int *full_duplex,
                                         int *aneg_done, u16 *lpa) {
    u8 msr = inb_p(d->io + R8139_MSR);
    u16 bmcr = inw_p(d->io + R8139_BMCR);
    u16 bmsr = inw_p(d->io + R8139_BMSR);
    u16 lp = inw_p(d->io + R8139_ANLPAR);
    if (speed) *speed = (msr & R8139_MSR_SPEED10) ? 10 : 100;
    if (aneg_done) *aneg_done = (bmsr & R8139_BMSR_ANEG_DONE) ? 1 : 0;
    if (full_duplex) {
        if (bmcr & R8139_BMCR_ANE)
            *full_duplex = ((lp & R8139_AN_TXFD) || ((lp & 0x01C0) == 0x0040)) ? 1 : 0;
        else
            *full_duplex = (bmcr & R8139_BMCR_DUPLEX) ? 1 : 0;
    }
    if (lpa) *lpa = lp;
}

/* Station-address validity: not the all-zero address and not a group
 * address (bit 0 of the first octet). */
static int driver_nic_rtl8139_mac_valid(const u8 *m) {
    if (m[0] & 0x01u) return 0;
    return (m[0] | m[1] | m[2] | m[3] | m[4] | m[5]) != 0;
}

/* Program IDR0-5 (6.1: "The ID registers 0-5 are only permitted to
 * read/write by 4-byte access"; writable behind the 9346CR unlock, 6.9).
 * The access shape is the one Linux 8139too uses (rtl8139_hw_start and
 * rtl8139_set_mac_address, 8139too.c:1397-1398 / 2247-2248): one 32-bit
 * write of the first four octets, then one 32-bit write whose low half is
 * IDR4-5 (the reserved bytes 6-7 are written as zero, as there).
 * WP-11b self-caught: an earlier comment claimed Linux writes the
 * registers byte by byte - that was memory, not the source; the source
 * was re-read before this comment was allowed to stand.
 * Succeeds only when the registers read back the value. */
static int driver_nic_rtl8139_write_mac(driver_nic_rtl8139_dev_t *d, const u8 mac[6]) {
    outb_p(d->io + R8139_CFG9346, R8139_CFG9346_UNLOCK);
    outl_p(d->io + R8139_IDR0,
           (u32)mac[0] | ((u32)mac[1] << 8) | ((u32)mac[2] << 16) | ((u32)mac[3] << 24));
    outl_p(d->io + R8139_IDR0 + 4, (u32)mac[4] | ((u32)mac[5] << 8));
    u8 rd[6];
    for (int i = 0; i < 6; i++) rd[i] = inb_p(d->io + R8139_IDR0 + i);
    outb_p(d->io + R8139_CFG9346, R8139_CFG9346_LOCK);
    for (int i = 0; i < 6; i++) {
        if (rd[i] != mac[i]) return -1;
    }
    return 0;
}

static int driver_nic_rtl8139_setup(driver_nic_rtl8139_dev_t *d, u8 bus, u8 dev, u8 func) {
    memset(d, 0, sizeof(*d));
    d->bus = bus; d->dev = dev; d->func = func;
    d->irq_line = -1;

    /* BAR0 must be I/O space for this driver. */
    u32 bar0_raw = driver_pci_read_config(bus, dev, func, 0x10);
    if (!(bar0_raw & 0x1)) {
        /* MMIO-only BAR layout: still usable via the same offsets only
         * with MMIO accessors; keep it simple and fail clearly. */
        return -1;
    }
    d->io = (u16)(bar0_raw & 0xFFFC);
    /* KI-WP11B-13: the revision tells RTL8139C+ (0x20 and later, C+ mode)
     * from RTL8139C(L) and older parts (non-Plus mode only). */
    /* offset 0x08: class(31:24) subclass(23:16) prog IF(15:8) revision(7:0) */
    d->revision = (u8)(driver_pci_read_config(bus, dev, func, 0x08) & 0xFFu);
    driver_nic_rtl8139_pci_enable(d);

    /* Software reset, then wait for it to clear (6.4: IDR0-5 and MAR0-7 are
     * not touched by the software reset). */
    outb_p(d->io + R8139_CR, R8139_CR_RST);
    for (int t = 0; t < 100000; t++) {
        if (!(inb_p(d->io + R8139_CR) & R8139_CR_RST)) break;
    }

    /* Station address from IDR0-5 (autoloaded from the EEPROM Ethernet-ID
     * field, 6.1).  Without a usable address - an unprogrammed EEPROM leaves
     * all zeroes - a locally administered one tied to the PCI position is
     * programmed into the chip (the rule Linux 8139too follows with a random
     * address); the probe fails when the chip does not keep it. */
    for (int i = 0; i < 6; i++)
        d->mac[i] = inb_p(d->io + R8139_IDR0 + i);
    if (!driver_nic_rtl8139_mac_valid(d->mac)) {
        const u8 gen[6] = { 0x02, 0x00, 0x5e, bus, dev, (u8)(func + 1u) };
        if (driver_nic_rtl8139_write_mac(d, gen) != 0) return -1;
        for (int i = 0; i < 6; i++) d->mac[i] = gen[i];
    }

    /* RX ring: one contiguous 64 KiB buffer (+16 wrap) from PMM.  The
     * chip wraps its internal RX pointer inside a 64 KiB window, so the
     * ring base must be 64 KiB aligned: allocate enough pages, carve
     * out the aligned block, and return the surplus frames. */
    {
        u32 ring_pages = (R8139_RX_RING + R8139_RX_WRAP) / PMM_PAGE_SIZE + 1;
        u64 raw = mem_pmm_alloc_contig(R8139_RX_RING / PMM_PAGE_SIZE + ring_pages);
        if (!raw) return -1;
        uintptr_t ring = (uintptr_t)raw;
        ring = (ring + R8139_RX_RING - 1) & ~((uintptr_t)R8139_RX_RING - 1);
        for (u64 pa = raw; pa < ring; pa += PMM_PAGE_SIZE)
            mem_pmm_free_frame(pa);
        u64 alloc_end = raw + (R8139_RX_RING / PMM_PAGE_SIZE + ring_pages)
                            * PMM_PAGE_SIZE;
        u64 ring_end = ring + (u64)ring_pages * PMM_PAGE_SIZE;
        for (u64 pa = ring_end; pa < alloc_end; pa += PMM_PAGE_SIZE)
            mem_pmm_free_frame(pa);
        d->rx_ring = (u8 *)ring;
    }
    memset(d->rx_ring, 0, R8139_RX_RING + R8139_RX_WRAP);
    d->rx_buf_phys = (u32)(uintptr_t)d->rx_ring;
    d->capr = 0;

    /* Unlock config registers then mask interrupts (polling). */
    outb_p(d->io + R8139_CONFIG1, inb_p(d->io + R8139_CONFIG1) & ~0x80);

    /* TX DMA buffers: identity-mapped PMM memory.  (Static .bss lives in
     * the -2 GiB kernel segment under -mcmodel=kernel; truncating those
     * addresses to the 32-bit DMA address produced garbage frames -- the
     * lesson is: every chip-visible buffer comes from PMM.) */
    for (int i = 0; i < R8139_TX_SLOTS; i++) {
        d->tx_bufs[i] = (u8 *)mem_pmm_alloc_frame();
        if (!d->tx_bufs[i]) return -1;
    }

    /* TX slots: clear all four. */
    for (int i = 0; i < R8139_TX_SLOTS; i++) {
        outl_p(d->io + R8139_TSAD0 + i * 4, 0);
        outl_p(d->io + R8139_TSD0 + i * 4, 0);
    }

    /* RX buffer + config. */
    outl_p(d->io + R8139_RBSTART, d->rx_buf_phys);
    /* BUG-0330 (A8-12): AAP (accept ALL physical = promiscuous) dropped -
     * the NIC now accepts its own unicast (APM), multicast (AM) and
     * broadcast (AB) frames, which cuts the RX pressure that fed the
     * never-handled overflow flags. */
    outl_p(d->io + R8139_RCR, driver_nic_rtl8139_rcr());

    /* Acceptable transmit config: IFG normal + DMA burst max. */
    outl_p(d->io + R8139_TCR, 0x03000800u);

    /* WP-11b: deterministic multicast table (empty list until the stack
     * joins a group), flow-control enable (MSR bits 7/6, valid in
     * full-duplex NWay operation) and auto-negotiation made sure to be on
     * (BMCR writes go behind the 9346CR unlock, 6.9). */
    driver_nic_rtl8139_set_multicast(d, NULL, 0);
    outb_p(d->io + R8139_MSR, (u8)(inb_p(d->io + R8139_MSR) | R8139_MSR_TXFCE | R8139_MSR_RXFCE));
    {
        u16 bmcr = inw_p(d->io + R8139_BMCR);
        if (!(bmcr & R8139_BMCR_ANE)) {
            outb_p(d->io + R8139_CFG9346, R8139_CFG9346_UNLOCK);
            outw_p(d->io + R8139_BMCR,
                   (u16)(R8139_BMCR_ANE | R8139_BMCR_RANEG |
                         R8139_BMCR_SPD100 | R8139_BMCR_DUPLEX));
            outb_p(d->io + R8139_CFG9346, R8139_CFG9346_LOCK);
        }
    }
    outl_p(d->io + R8139_MPC, 0);

    /* Enable TX + RX. */
    outb_p(d->io + R8139_CR, R8139_CR_TE | R8139_CR_RE);

    d->up = 1;
    return 0;
}

int driver_nic_rtl8139_init(driver_pci_dev_t *pdev) {
    if (g_rtl8139.up) return 0;

    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
        u16 vid = (u16)(ids & 0xFFFF);
        u16 did = (u16)(ids >> 16);
        int known = 0;
        for (unsigned i = 0; i < sizeof(driver_nic_rtl8139_ids) / sizeof(driver_nic_rtl8139_ids[0]); i++) {
            if (did == driver_nic_rtl8139_ids[i]) { known = 1; break; }
        }
        /* vendor check: Realtek or Accton */
        int vendor_ok = (vid == driver_nic_rtl8139_vendors[0]) || (vid == driver_nic_rtl8139_vendors[1]);
        if (!known || !vendor_ok) return -1;
    } else {
        int found = 0;
        for (unsigned i = 0; i < sizeof(driver_nic_rtl8139_ids) / sizeof(driver_nic_rtl8139_ids[0]) && !found; i++) {
            if (driver_pci_find_device(driver_nic_rtl8139_vendors[0], driver_nic_rtl8139_ids[i], &bus, &dev, &func) == 0)
                found = 1;
        }
        if (!found) {
            /* Accton-branded 8139 clone */
            if (driver_pci_find_device(0x1113, 0x1211, &bus, &dev, &func) == 0)
                found = 1;
        }
        if (!found) return -1;
    }

    if (driver_nic_rtl8139_setup(&g_rtl8139, bus, dev, func) != 0) {
        screen_console_puts(l0_tr_("net_rtl8139_rtl_init_failed"));
        return -1;
    }

    driver_nic_device_t nd;
    memset(&nd, 0, sizeof(nd));
    strcpy(nd.name, "rtl8139");
    nd.type = NIC_TYPE_RTL8139;
    for (int k = 0; k < 6; k++) nd.mac[k] = g_rtl8139.mac[k];
    nd.bus = bus; nd.dev = dev; nd.func = func;
    nd.vendor_id = 0x10EC;
    u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
    nd.device_id = (u16)(ids >> 16);
    nd.priv = &g_rtl8139;
    int idx = nic_dev_add(&nd, &driver_nic_rtl8139_nic_ops);
    if (idx >= 0) nic_dev_set_ext(idx, &g_rtl8139_ext_ops);

    /* WP-11b: arm the INTx route only after the device is registered, so
     * a cause raised immediately finds a live device. */
    driver_nic_rtl8139_irq_setup(&g_rtl8139);

    char line[96];
    char n[24];
    strcpy(line, l0_tr_("net_rtl8139_rtl_at"));
    u64_to_hex(bus, n, 2);  strcat(line, n); strcat(line, ":");
    u64_to_hex(dev, n, 2);  strcat(line, n); strcat(line, ".");
    u64_to_hex(func, n, 1); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8139_rtl_io"));
    u64_to_hex(g_rtl8139.io, n, 4); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8139_rtl_mac"));
    for (int k = 0; k < 6; k++) {
        u64_to_hex(g_rtl8139.mac[k], n, 2); strcat(line, n);
        if (k < 5) strcat(line, ":");
    }
    strcat(line, (idx >= 0) ? l0_tr_("net_rtl8139_rtl_registered") : l0_tr_("net_rtl8139_rtl_registry_full"));
    screen_console_puts(line);
    return idx >= 0 ? 0 : -1;
}

static int driver_nic_rtl8139_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    driver_nic_rtl8139_dev_t *d = &g_rtl8139;
    if (!d->up) return -1;
    if (d->cp_mode) return driver_nic_rtl8139_cp_send(d, buf, len, 0);
    if (len <= 0 || len > 1790) return -1;   /* datasheet max TX frame */

    int slot = d->tx_cur;
    /* BUG-0125 FIX (A8-4): the old wait was dead logic - the condition
     * `!((TOK&&OWN)) && !(TOK)` simplifies to `!(TOK)` and BOTH branches
     * broke on the first iteration, and it also wrote TSD=0 (a zero-size
     * send trigger) on the way out. That extra write fired the chip with
     * size 0 against the stale buffer, and the unconditional slot bump
     * let the next sends overwrite buffers the chip still owned.
     *
     * Correct hand-over: a slot is reusable when the chip set TOK (last
     * frame completed) or when it has never been armed (TOK and SIZE are
     * both 0). Poll for that; on timeout FAIL without arming anything
     * and without advancing the ring. */
    int ready = 0;
    for (int t = 0; t < 1000000; t++) {
        u32 tsd = inl_p(d->io + R8139_TSD0 + slot * 4);
        if (tsd & R8139_TSD_TOK) { ready = 1; break; }
        if (!(tsd & R8139_TSD_SIZE) && !(tsd & R8139_TSD_TOK)) { ready = 1; break; }
    }
    if (!ready) {
        /* chip still owns this slot: do NOT overwrite the buffer, do NOT
         * bump tx_cur (the slot keeps its armed descriptor and will be
         * reclaimed once TOK arrives) */
        return -1;
    }
    memcpy(d->tx_bufs[slot], buf, len);

    outl_p(d->io + R8139_TSAD0 + slot * 4,
           (u32)(uintptr_t)d->tx_bufs[slot]);
    /* Writing the size (with bit13 CLEAR) triggers the send; the chip
     * sets TOK when the frame is out. This is the ONLY TSD write for
     * this slot (Linux 8139too semantics). */
    outl_p(d->io + R8139_TSD0 + slot * 4,
           ((u32)len & R8139_TSD_SIZE));
    /* TP_POLL kick: harmless on hardware, required by some models. */
    outb_p(d->io + R8139_TP_POLL, 0x40);


    /* Wait for TOK (transmit OK). */
    int ok = 0;
    for (int t = 0; t < 1000000; t++) {
        u32 tsd = inl_p(d->io + R8139_TSD0 + slot * 4);
        if (tsd & R8139_TSD_TOK) { ok = 1; break; }
    }
    /* Acknowledge TX in ISR. */
    outw_p(d->io + R8139_ISR, R8139_ISR_TOK);
    /* The frame WAS armed (the send trigger was issued), so the slot is
     * in flight and its TOK will arrive: advance the ring. A late TOK is
     * handled by the reusable-slot wait at the top of this function. */
    d->tx_cur = (d->tx_cur + 1) % R8139_TX_SLOTS;
    if (ok) d->tx_packets++;
    return ok ? len : -1;
}

/* BUG-0329/0330 (A8-11/A8-12): full soft-reset recovery of the RX path.
 * A bad header used to be "handled" by forcing CAPR=0 while the CHIP's
 * internal write pointer stayed wherever it was - the driver then read
 * stale bytes forever and RX wedged permanently (and each pass ate the
 * ROK flag). After a real soft reset the chip's write pointer restarts
 * at the buffer origin, so CAPR=0 is correct again. Same routine recovers
 * from RXOVW/FOVW overflows, which were never even read before. */
static void driver_nic_rtl8139_rx_reset(driver_nic_rtl8139_dev_t *d) {
    outb_p(d->io + R8139_CR, R8139_CR_RST);
    for (int t = 0; t < 10000; t++) {
        if (!(inb_p(d->io + R8139_CR) & R8139_CR_RST)) break;
    }
    outl_p(d->io + R8139_RBSTART, d->rx_buf_phys);
    outl_p(d->io + R8139_RCR, driver_nic_rtl8139_rcr());
    outl_p(d->io + R8139_TCR, 0x03000800u);
    d->capr = 0;
    outw_p(d->io + R8139_CAPR, 0);
    outb_p(d->io + R8139_CR, R8139_CR_TE | R8139_CR_RE);
    outw_p(d->io + R8139_ISR, R8139_ISR_ALL);
    /* WP-11b: the reset also cleared IMR - re-arm if a line is bound. */
    if (d->irq_line >= 0) {
        d->rx_irq_masked = 0;
        outw_p(d->io + R8139_IMR, (u16)R8139_IMR_ARMED);
    }
    /* WP-11b: a soft reset restores the power-on multicast table and MSR. */
    driver_nic_rtl8139_set_multicast(d, NULL, 0);
    outb_p(d->io + R8139_MSR, (u8)(inb_p(d->io + R8139_MSR) | R8139_MSR_TXFCE | R8139_MSR_RXFCE));
}

/* Advance CAPR past a packet: 4-byte aligned, into the wrap area as the
 * datasheet requires (CAPR + length + 4, mod ring size), then acknowledge
 * the receive cause. */
static void driver_nic_rtl8139_rx_advance(driver_nic_rtl8139_dev_t *d, u16 plen) {
    u32 new_capr = ((u32)d->capr + plen + 4 + 3u) & ~3u;
    if (new_capr > R8139_RX_RING) new_capr -= R8139_RX_RING;
    d->capr = (u16)new_capr;
    outw_p(d->io + R8139_CAPR, (u16)(d->capr - R8139_RX_WRAP));
    outw_p(d->io + R8139_ISR, R8139_ISR_ROK);
}

static int driver_nic_rtl8139_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    driver_nic_rtl8139_dev_t *d = &g_rtl8139;
    if (!d->up) return -1;
    if (d->cp_mode) return driver_nic_rtl8139_cp_recv(d, buf, maxlen, 0);

    /* BUG-0330 (A8-12): detect + acknowledge the RX overflow flags. */
    u16 isr = inw_p(d->io + R8139_ISR);
    if (isr & (R8139_ISR_RXOVW | R8139_ISR_FOVW)) {
        outw_p(d->io + R8139_ISR, (u16)(isr & (R8139_ISR_RXOVW | R8139_ISR_FOVW)));
        driver_nic_rtl8139_rx_reset(d);
        return 0;
    }
    /* WP-11b: the same overflow reported by the handler (which already
     * acknowledged the bits, so the test above cannot see them). */
    if (d->rx_ovw_pending) {
        d->rx_ovw_pending = 0;
        driver_nic_rtl8139_rx_reset(d);
        return 0;
    }

    if (inb_p(d->io + R8139_CR) & R8139_CR_BUFE) {
        driver_nic_rtl8139_rx_irq_reenable(d);
        return 0;   /* no data */
    }

    u32 hdr = *(volatile u32 *)(d->rx_ring + d->capr);
    u16 status = (u16)(hdr & 0xFFFF);
    u16 plen = (u16)((hdr >> 16) & 0xFFFF);
    if (!(status & R8139_ISR_ROK) || plen == 0) {
        /* Bad header: real soft reset (see rx_reset above). */
        driver_nic_rtl8139_rx_reset(d);
        return 0;
    }

    /* The header counts the four CRC octets: the frame handed to the stack
     * omits them (8139too.c:1971-1975 "Omit the four octet CRC from the
     * length"; the RUNT definition of datasheet 6.1 also counts the CRC:
     * "media header + data + CRC < 64 bytes").  A full-size segment is
     * 1518 with and 1514 without them, which is exactly ETH_FRAME_MAX. */
    if (plen < 4) {
        driver_nic_rtl8139_rx_reset(d);      /* shorter than a frame + CRC */
        return 0;
    }
    u32 off = (u32)d->capr + 4;   /* skip the 4-byte header */
    int copy = (int)plen - 4;
    if (copy > maxlen) {
        /* larger than the caller's buffer: consume it, but never hand out a
         * truncated frame as if it were whole */
        driver_nic_rtl8139_rx_advance(d, plen);
        return 0;
    }
    for (int i = 0; i < copy; i++) {
        ((u8 *)buf)[i] = d->rx_ring[(off + i) & (R8139_RX_RING - 1)];
    }

    driver_nic_rtl8139_rx_advance(d, plen);
    d->rx_packets++;
    driver_nic_rtl8139_rx_irq_reenable(d);
    return copy;
}

/* ---- C+ mode: hardware offload datapath (WP-11b-fix1, KI-WP11B-13) -------
 *
 * Descriptor rings per datasheet 9.2.  One Tx descriptor is used at a
 * time (send is synchronous, as in non-Plus mode) and carries EOR so the
 * chip's ring pointer returns to it after every frame; the receive ring
 * has R8139_CP_DESCS one-page buffers, re-armed by the poller as it
 * drains them.
 *
 * Initialization order: C+CR first (enable the C+ functions, 6.33
 * "Recommendation to C+ mode programming"), then the descriptor start
 * addresses, then CR transmit/receive.  Linux 8139cp programs the ring
 * addresses after C+CR as well because TxAddr is reset on some silicon
 * when C+ mode Tx is enabled (B-grade, cp_start_hw).
 */
static u16 driver_nic_rtl8139_swap16(u16 v) {
    return (u16)((v >> 8) | (v << 8));
}

/* Everything this driver implements on C+ silicon.  No LRO: the
 * RTL8139C(L)+ datasheet has no receive coalescing feature (9.2.2 lists
 * the checksum verdict and the VLAN tag as the only receive offloads). */
#define R8139_CP_CAPS (SVC_NET_OFFLOAD_TX_VLAN_TAG | SVC_NET_OFFLOAD_RX_VLAN_STRIP | \
                      SVC_NET_OFFLOAD_TX_CSUM_IP | SVC_NET_OFFLOAD_TX_CSUM_TCP | \
                      SVC_NET_OFFLOAD_TX_CSUM_UDP | SVC_NET_OFFLOAD_RX_CSUM | \
                      SVC_NET_OFFLOAD_TSO)

static u32 driver_nic_rtl8139_cplus_caps(const driver_nic_rtl8139_dev_t *d) {
    /* PCI revision >= 0x20 is the RTL8139C+ (the 8139cp binding rule;
     * QEMU's model reports 0x20).  Earlier silicon has no C+ mode. */
    return (d->revision >= 0x20) ? R8139_CP_CAPS : 0;
}

/* Rings and buffers, allocated once and kept across mode switches.
 * Every pointer is allocated when still NULL, so a partial failure can be
 * retried.  Returns -1 while anything is missing. */
static int driver_nic_rtl8139_cplus_alloc(driver_nic_rtl8139_dev_t *d) {
    if (!d->cp_tx_ring) d->cp_tx_ring = (u8 *)mem_pmm_alloc_frame();
    if (!d->cp_rx_ring) d->cp_rx_ring = (u8 *)mem_pmm_alloc_frame();
    if (!d->cp_tx_buf)
        d->cp_tx_buf = (u8 *)mem_pmm_alloc_contig(
            (R8139_CP_TX_MAX + PMM_PAGE_SIZE - 1) / PMM_PAGE_SIZE);
    for (int i = 0; i < R8139_CP_DESCS; i++)
        if (!d->cp_rx_buf[i]) d->cp_rx_buf[i] = (u8 *)mem_pmm_alloc_frame();
    if (!d->cp_tx_ring || !d->cp_rx_ring || !d->cp_tx_buf) return -1;
    for (int i = 0; i < R8139_CP_DESCS; i++)
        if (!d->cp_rx_buf[i]) return -1;
    return 0;
}

/* (Re)arm one receive descriptor: buffer size in the low 13 bits, OWN
 * handed to the NIC, EOR on the last entry (9.2.2 "Rx Command Descriptor"). */
static void driver_nic_rtl8139_cp_arm_rx(driver_nic_rtl8139_dev_t *d, int i) {
    volatile u32 *desc = (volatile u32 *)d->cp_rx_ring + i * 4;
    desc[1] = 0;
    desc[2] = (u32)(uintptr_t)d->cp_rx_buf[i];
    desc[3] = 0;
    desc[0] = R8139_DSC_OWN |
              ((i == R8139_CP_DESCS - 1) ? R8139_DSC_EOR : 0) |
              R8139_CP_RX_BUF;
}

/* Bring the chip up in C+ mode.  `enable` is the offload set to switch on
 * (bits of svc_net_offload.h); it is masked against the silicon set. */
static int driver_nic_rtl8139_cplus_start(driver_nic_rtl8139_dev_t *d, u32 enable) {
    if (driver_nic_rtl8139_cplus_alloc(d) != 0) return -1;

    /* Stop: no interrupts, transmitter and receiver off, software reset. */
    outw_p(d->io + R8139_IMR, 0);
    outw_p(d->io + R8139_ISR, (u16)R8139_ISR_ALL);
    outb_p(d->io + R8139_CR, 0);
    outw_p(d->io + R8139_CPLUSCMD, 0);
    outb_p(d->io + R8139_CR, R8139_CR_RST);
    for (int t = 0; t < 100000; t++) {
        if (!(inb_p(d->io + R8139_CR) & R8139_CR_RST)) break;
    }
    outb_p(d->io + R8139_CONFIG1, inb_p(d->io + R8139_CONFIG1) & ~0x80);

    d->cp_enabled = enable & driver_nic_rtl8139_cplus_caps(d);
    d->cp_mode = 0;              /* only set once the chip is configured */
    d->cp_rx_cur = 0;
    d->rx_irq_masked = 0;
    d->rx_ovw_pending = 0;

    /* C+CR: C+ transmit/receive always; de-tagging and the receive
     * checksum verdict only when they were asked for.  MulRW as 8139cp. */
    u32 cpcmd = R8139_CP_TXEN | R8139_CP_RXEN | R8139_CP_MULRW;
    if (d->cp_enabled & SVC_NET_OFFLOAD_RX_VLAN_STRIP) cpcmd |= R8139_CP_RXVLAN;
    if (d->cp_enabled & SVC_NET_OFFLOAD_RX_CSUM) cpcmd |= R8139_CP_RXCSUM;
    outw_p(d->io + R8139_CPLUSCMD, (u16)cpcmd);

    /* Descriptor start addresses (normal priority ring only). */
    outl_p(d->io + R8139_TSAD0, (u32)(uintptr_t)d->cp_tx_ring);
    outl_p(d->io + R8139_TSAD0 + 4, 0);
    outl_p(d->io + R8139_TSAD0 + 8, 0);
    outl_p(d->io + R8139_TSAD0 + 12, 0);
    outl_p(d->io + R8139_RDSAR, (u32)(uintptr_t)d->cp_rx_ring);
    outl_p(d->io + R8139_RDSAR + 4, 0);

    /* Descriptors: Tx empty (the owner writes it per frame), Rx all armed. */
    memset(d->cp_tx_ring, 0, PMM_PAGE_SIZE);
    for (int i = 0; i < R8139_CP_DESCS; i++) driver_nic_rtl8139_cp_arm_rx(d, i);

    outl_p(d->io + R8139_TCR, 0x03000800u);
    outl_p(d->io + R8139_RCR, driver_nic_rtl8139_rcr_cplus());
    outl_p(d->io + R8139_MPC, 0);
    driver_nic_rtl8139_set_multicast(d, NULL, 0);
    outb_p(d->io + R8139_MSR, (u8)(inb_p(d->io + R8139_MSR) | R8139_MSR_TXFCE | R8139_MSR_RXFCE));

    outw_p(d->io + R8139_ISR, (u16)R8139_ISR_ALL);
    outb_p(d->io + R8139_CR, R8139_CR_TE | R8139_CR_RE);
    if (d->irq_line >= 0)
        outw_p(d->io + R8139_IMR, (u16)R8139_IMR_ARMED);

    d->cp_mode = 1;
    return 0;
}

/* Build the two descriptor words of a transmit offload request.  Pure
 * function of the request: also the unit the self-test compares against
 * the datasheet bit positions. */
static void driver_nic_rtl8139_cp_desc_words(const svc_net_offload_tx_t *req, u32 len,
                                              u32 *w0, u32 *w1) {
    u32 dw0 = R8139_DSC_OWN | R8139_DSC_EOR | R8139_DSC_FS | R8139_DSC_LS | (len & 0xFFFFu);
    u32 dw1 = 0;
    if (req) {
        if (req->tso) {
            /* Large-send descriptor format: LGSEN and the MSS in bits
             * 26-16 (no IPCS/TCPCS bits - that field is the MSS here). */
            dw0 |= R8139_TX_LGSEN |
                   (((u32)(req->mss) & R8139_TX_MSS_MASK) << R8139_TX_MSS_SHIFT);
        } else {
            if (req->csum_ip) dw0 |= R8139_TX_IPCS;
            if (req->csum_l4) dw0 |= (req->l4_proto == 17) ? R8139_TX_UDPCS : R8139_TX_TCPCS;
        }
        if (req->vlan_tag) {
            /* the VLAN_TAG field holds the TCI in wire byte order read as a
             * little-endian word: the swapped value (8139cp TxVlanTag,
             * QEMU's model agrees) */
            dw1 |= R8139_TX_TAGC | (u32)driver_nic_rtl8139_swap16(req->vlan_tci);
        }
    }
    *w0 = dw0;
    *w1 = dw1;
}

/* Transmit one frame through the single Tx descriptor.  Synchronous: the
 * descriptor must have returned (OWN cleared) before it is reused. */
static int driver_nic_rtl8139_cp_send(driver_nic_rtl8139_dev_t *d, const void *buf, int len,
                                     const svc_net_offload_tx_t *req) {
    if (len <= 0 || len > R8139_CP_TX_MAX) return -1;
    volatile u32 *desc = (volatile u32 *)d->cp_tx_ring;
    int free = 0;
    for (int t = 0; t < 1000000; t++) {
        if (!(desc[0] & R8139_DSC_OWN)) { free = 1; break; }
    }
    if (!free) return -1;          /* the chip still owns the descriptor */
    memcpy(d->cp_tx_buf, buf, (usize)len);
    u32 dw0, dw1;
    driver_nic_rtl8139_cp_desc_words(req, (u32)len, &dw0, &dw1);
    desc[1] = dw1;
    desc[2] = (u32)(uintptr_t)d->cp_tx_buf;
    desc[3] = 0;
    /* OWN last: it is the hand-over to the NIC */
    __asm__ volatile("" ::: "memory");
    desc[0] = dw0;
    /* Normal-priority poll (TP_POLL bit 6, datasheet section 5). */
    outb_p(d->io + R8139_TP_POLL, 0x40);
    int done = 0;
    for (int t = 0; t < 4000000; t++) {
        if (!(desc[0] & R8139_DSC_OWN)) { done = 1; break; }
    }
    if (!done) return -1;
    if (desc[0] & R8139_TX_STATUS_TES) d->cp_tx_err++;
    if (req) {
        if (req->tso) d->cp_tx_tso++;
        else if (req->csum_ip || req->csum_l4) d->cp_tx_csum++;
        if (req->vlan_tag) d->cp_tx_vlan++;
    }
    d->tx_packets++;
    return len;
}

/* Poll one receive descriptor.  A frame that arrived tagged was de-tagged
 * by the chip when RxVLAN is on; the TCI and the checksum verdict come
 * from the status descriptor (9.2.2 "Rx Status Descriptor"). */
static int driver_nic_rtl8139_cp_recv(driver_nic_rtl8139_dev_t *d, void *buf, int maxlen,
                                      svc_net_offload_rx_t *rx) {
    if (rx) memset(rx, 0, sizeof(*rx));
    /* The handler saw RxUnd / overflow: descriptors were exhausted.  The
     * chip resumes by itself once this poller re-arms the descriptors as
     * it drains them - no reset in C+ mode (a reset leaves C+ mode). */
    if (d->rx_ovw_pending) {
        d->rx_ovw_pending = 0;
        d->cp_rx_underrun++;
    }
    int i = d->cp_rx_cur;
    volatile u32 *desc = (volatile u32 *)d->cp_rx_ring + i * 4;
    u32 dw0 = desc[0];
    u32 dw1 = 0;
    int act = 0;                        /* 0 nothing, 1 frame, 2 error, 3 too long */
    u32 got = 0;
    int ret;
    if (dw0 & R8139_DSC_OWN) {
        ret = 0;
        goto traced;
    }
    /* The status word says the NIC has finished this descriptor.  The tag
     * word is read only NOW: a NIC that writes the status word first and
     * the tag word right after it (QEMU's model does, back to back) would
     * otherwise be caught between the two writes and a de-tagged frame
     * would be reported as untagged - live-caught by the two-guest VLAN
     * test as "one reply of four passed the VID filter". */
    dw1 = desc[1];
    u32 len = dw0 & R8139_RX_LEN;
    int copy = (int)len - 4;            /* the length counts the CRC */
    if ((dw0 & R8139_RX_RES) || copy <= 0) {
        act = 2;
        d->cp_rx_res++;
        driver_nic_rtl8139_cp_arm_rx(d, i);
        d->cp_rx_cur = (i + 1) % R8139_CP_DESCS;
        ret = 0;
        goto traced;
    }
    if (copy > maxlen) {
        /* larger than the caller's buffer: consume it, but never hand
         * out a truncated frame as if it were whole */
        act = 3;
        driver_nic_rtl8139_cp_arm_rx(d, i);
        d->cp_rx_cur = (i + 1) % R8139_CP_DESCS;
        ret = 0;
        goto traced;
    }
    memcpy(buf, d->cp_rx_buf[i], (usize)copy);
    if (rx) {
        /* PID1/PID0 (9.2.2): (0,1) TCP/IP and (1,0) UDP/IP carry a
         * transport verdict; (1,1) a bare IP frame and (0,0) a non-IP
         * frame carry none. */
        u32 pid = dw0 & (R8139_RX_PID1 | R8139_RX_PID0);
        if (pid == R8139_RX_PID0 || pid == R8139_RX_PID1) {
            rx->csum_valid = 1;
            rx->csum_ip_bad = (dw0 & R8139_RX_IPF) ? 1 : 0;
            rx->csum_l4_bad = (dw0 & (R8139_RX_TCPF | R8139_RX_UDPF)) ? 1 : 0;
            d->cp_rx_csum_checked++;
            if (rx->csum_ip_bad || rx->csum_l4_bad) d->cp_rx_csum_bad++;
        }
        if (dw1 & R8139_RX_TAVA) {
            rx->vlan_tagged = 1;
            rx->vlan_tci = driver_nic_rtl8139_swap16((u16)(dw1 & R8139_RX_TAG_MASK));
            d->cp_rx_vlan++;
        }
    }
    driver_nic_rtl8139_cp_arm_rx(d, i);
    d->cp_rx_cur = (i + 1) % R8139_CP_DESCS;
    d->rx_packets++;
    act = 1;
    got = (u32)copy;
    ret = copy;
traced:
    {
        int t = d->cp_rx_tr_n & 7;
        d->cp_rx_tr[t][0] = dw0;
        d->cp_rx_tr[t][1] = (u32)i | ((u32)act << 8) | (got << 16);
        d->cp_rx_tr_n++;
    }
    driver_nic_rtl8139_rx_irq_reenable(d);
    return ret;
}

/* Back to the non-Plus datapath against the buffers of the first bring-up
 * (no reallocation): software reset, then the same register replay the
 * S3 resume uses, plus the station address the reset reloaded from the
 * EEPROM and the auto-negotiation setting. */
static void driver_nic_rtl8139_nonplus_restart(driver_nic_rtl8139_dev_t *d) {
    outw_p(d->io + R8139_IMR, 0);
    outw_p(d->io + R8139_CPLUSCMD, 0);      /* leave C+ mode */
    d->cp_mode = 0;
    d->rx_irq_masked = 0;
    d->rx_ovw_pending = 0;
    outb_p(d->io + R8139_CR, R8139_CR_RST);
    for (int t = 0; t < 100000; t++) {
        if (!(inb_p(d->io + R8139_CR) & R8139_CR_RST)) break;
    }
    outb_p(d->io + R8139_CONFIG1, inb_p(d->io + R8139_CONFIG1) & ~0x80);
    u8 idr[6];
    for (int i = 0; i < 6; i++) idr[i] = inb_p(d->io + R8139_IDR0 + i);
    if (memcmp(idr, d->mac, 6) != 0) (void)driver_nic_rtl8139_write_mac(d, d->mac);
    /* RBSTART / RCR / TCR / CAPR / IMR / multicast / MSR, TX + RX on */
    driver_nic_rtl8139_rx_reset(d);
    d->tx_cur = 0;
    for (int i = 0; i < R8139_TX_SLOTS; i++) {
        outl_p(d->io + R8139_TSAD0 + i * 4, 0);
        outl_p(d->io + R8139_TSD0 + i * 4, 0);
    }
    outb_p(d->io + R8139_CFG9346, R8139_CFG9346_UNLOCK);
    if (!(inw_p(d->io + R8139_BMCR) & R8139_BMCR_ANE))
        outw_p(d->io + R8139_BMCR,
               (u16)(R8139_BMCR_ANE | R8139_BMCR_RANEG |
                     R8139_BMCR_SPD100 | R8139_BMCR_DUPLEX));
    outb_p(d->io + R8139_CFG9346, R8139_CFG9346_LOCK);
    outl_p(d->io + R8139_MPC, 0);
}

/* ---- KI-WP11B-13: the offload operations of the registry ---- */
static u32 driver_nic_rtl8139_ops_offload_caps(driver_nic_device_t *ndev) {
    (void)ndev;
    return driver_nic_rtl8139_cplus_caps(&g_rtl8139);
}

static u32 driver_nic_rtl8139_ops_offload_get(driver_nic_device_t *ndev) {
    (void)ndev;
    return g_rtl8139.cp_mode ? g_rtl8139.cp_enabled : 0;
}

static u32 driver_nic_rtl8139_ops_offload_set(driver_nic_device_t *ndev, u32 enable) {
    (void)ndev;
    driver_nic_rtl8139_dev_t *d = &g_rtl8139;
    if (!d->up) return 0;
    u32 want = enable & driver_nic_rtl8139_cplus_caps(d);
    if (want == 0) {
        if (d->cp_mode) driver_nic_rtl8139_nonplus_restart(d);
        d->cp_enabled = 0;
        return 0;
    }
    if (driver_nic_rtl8139_cplus_start(d, want) != 0) {
        /* could not bring the chip up in C+ mode: leave it usable in the
         * non-Plus mode */
        driver_nic_rtl8139_nonplus_restart(d);
        d->cp_enabled = 0;
        return 0;
    }
    /* Report what the chip really holds: every bit read back from C+CR. */
    u32 rd = inw_p(d->io + R8139_CPLUSCMD);
    u32 ok = 0;
    if ((rd & (R8139_CP_TXEN | R8139_CP_RXEN)) == (R8139_CP_TXEN | R8139_CP_RXEN))
        ok |= R8139_CP_CAPS & ~(SVC_NET_OFFLOAD_RX_VLAN_STRIP | SVC_NET_OFFLOAD_RX_CSUM);
    if (rd & R8139_CP_RXVLAN) ok |= SVC_NET_OFFLOAD_RX_VLAN_STRIP;
    if (rd & R8139_CP_RXCSUM) ok |= SVC_NET_OFFLOAD_RX_CSUM;
    d->cp_enabled = want & ok;
    return d->cp_enabled;
}

static int driver_nic_rtl8139_ops_send_offload(driver_nic_device_t *ndev, const void *buf,
                                               int len, const svc_net_offload_tx_t *req) {
    (void)ndev;
    driver_nic_rtl8139_dev_t *d = &g_rtl8139;
    if (!d->up || !d->cp_mode || !req) return -1;
    u32 need = 0;
    if (req->vlan_tag) need |= SVC_NET_OFFLOAD_TX_VLAN_TAG;
    if (req->csum_ip) need |= SVC_NET_OFFLOAD_TX_CSUM_IP;
    if (req->csum_l4) need |= (req->l4_proto == 17) ? SVC_NET_OFFLOAD_TX_CSUM_UDP
                                                    : SVC_NET_OFFLOAD_TX_CSUM_TCP;
    if (req->tso) need |= SVC_NET_OFFLOAD_TSO;
    if ((need & d->cp_enabled) != need) return -1;
    return driver_nic_rtl8139_cp_send(d, buf, len, req);
}

static int driver_nic_rtl8139_ops_recv_offload(driver_nic_device_t *ndev, void *buf, int maxlen,
                                               svc_net_offload_rx_t *rx) {
    (void)ndev;
    driver_nic_rtl8139_dev_t *d = &g_rtl8139;
    if (!d->up || !rx) return -1;
    if (d->cp_mode) return driver_nic_rtl8139_cp_recv(d, buf, maxlen, rx);
    memset(rx, 0, sizeof(*rx));       /* non-Plus: no tag or verdict */
    return driver_nic_rtl8139_ops_recv(ndev, buf, maxlen);
}

static int driver_nic_rtl8139_ops_link(driver_nic_device_t *ndev) {
    (void)ndev;
    driver_nic_rtl8139_dev_t *d = &g_rtl8139;
    if (!d->up) return -1;
    /* MSR bit2 = LinkB (0 = link up). */
    u8 msr = inb_p(d->io + R8139_MSR);
    return (msr & 0x04) ? 0 : 1;
}

static int driver_nic_rtl8139_ops_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    (void)ndev;
    driver_nic_rtl8139_dev_t *d = &g_rtl8139;
    if (!mac) return -1;
    for (int k = 0; k < 6; k++) mac[k] = d->mac[k];
    return 0;
}

/* WP-11b: station-address write (6.1 + 6.9: the ID registers are writable
 * behind the 9346CR unlock only).  The value is read back from the chip
 * before it is accepted. */
static int driver_nic_rtl8139_ops_set_mac(driver_nic_device_t *ndev, const u8 mac[6]) {
    (void)ndev;
    driver_nic_rtl8139_dev_t *d = &g_rtl8139;
    if (!d->up || !mac || !driver_nic_rtl8139_mac_valid(mac)) return -1;
    if (driver_nic_rtl8139_write_mac(d, mac) != 0) return -1;
    for (int i = 0; i < 6; i++) d->mac[i] = mac[i];
    return 0;
}

/* ---- WP-11b extension getters (spec 七) ---- */
static int driver_nic_rtl8139_get_queue_info(driver_nic_device_t *ndev, nic_queue_info_t *out) {
    (void)ndev;
    if (!out || !g_rtl8139.up) return -1;
    out->num_tx_queues = 1;        /* four TX slots, one transmit unit */
    out->num_rx_queues = 1;        /* one contiguous RX ring buffer */
    out->num_msix_vectors = 0;     /* no MSI-X capability on this silicon */
    out->rss_enabled = 0;
    out->rss_table_size = 0;
    out->rss_key_len = 0;
    out->rss_type = 0;
    for (int q = 0; q < NIC_MAX_QUEUES; q++) {
        out->queue_rx[q] = (q == 0) ? g_rtl8139.rx_packets : 0;
        out->queue_tx[q] = (q == 0) ? g_rtl8139.tx_packets : 0;
    }
    return 0;
}

static int driver_nic_rtl8139_get_irq_info(driver_nic_device_t *ndev, nic_irq_info_t *out) {
    (void)ndev;
    if (!out || !g_rtl8139.up) return -1;
    if (g_rtl8139.irq_line >= 0) {
        out->mode = BUS_PCI_IRQ_INTX;
        out->vector = (u8)g_rtl8139.irq_line;
        out->num_vectors = 1;
        strcpy(out->mode_name, "intx");
    } else {
        out->mode = BUS_PCI_IRQ_NONE;
        out->vector = 0;
        out->num_vectors = 0;
        strcpy(out->mode_name, "polling");
    }
    return 0;
}

void driver_nic_rtl8139_print_state(void) {
    driver_nic_rtl8139_dev_t *d = &g_rtl8139;
    char line[256];   /* the interrupt line carries six counters after six labels */
    char n[24];
    if (!d->up) {
        screen_console_puts(l0_tr_("net_rtl8139_rtl_not_present"));
        return;
    }
    strcpy(line, l0_tr_("net_rtl8139_rtl_pci"));
    u64_to_hex(d->bus, n, 2); strcat(line, n); strcat(line, ":");
    u64_to_hex(d->dev, n, 2); strcat(line, n); strcat(line, ".");
    u64_to_hex(d->func, n, 1); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8139_rtl_io"));
    u64_to_hex(d->io, n, 4); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8139_rtl_link"));
    strcat(line, (driver_nic_rtl8139_ops_link(NULL) == 1) ? "up" : "down");
    strcat(line, l0_tr_("net_rtl8139_rtl_tx"));
    u64_to_str(d->tx_packets, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8139_rtl_rx"));
    u64_to_str(d->rx_packets, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    /* WP-11b: the real interrupt state - mode, line and the causes the
     * handler actually took (all counted by the handler itself). */
    driver_nic_rtl8139_update_stats(d);
    strcpy(line, l0_tr_("net_rtl8139_rtl_irq_mode"));
    strcat(line, (d->irq_line >= 0) ? "intx" : "polling");
    strcat(line, l0_tr_("net_rtl8139_rtl_irq_line"));
    u64_to_str((u64)(d->irq_line >= 0 ? d->irq_line : 0), n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8139_rtl_irq_rx"));
    u64_to_str(d->irq_rx_count, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8139_rtl_irq_err"));
    u64_to_str(d->irq_err_count, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8139_rtl_irq_ovw"));
    u64_to_str(d->irq_ovw_count, n); strcat(line, n);
    strcat(line, l0_tr_("net_rtl8139_rtl_irq_lchg"));
    u64_to_str(d->link_chg_count, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    {
        int speed = 0, fd = 0, aneg = 0;
        u16 lpa = 0;
        u8 msr = inb_p(d->io + R8139_MSR);
        driver_nic_rtl8139_link_info(d, &speed, &fd, &aneg, &lpa);
        strcpy(line, l0_tr_("net_rtl8139_rtl_link_speed"));
        u64_to_str((u64)speed, n); strcat(line, n);
        strcat(line, l0_tr_("net_rtl8139_rtl_link_duplex"));
        strcat(line, fd ? "full" : "half");
        strcat(line, l0_tr_("net_rtl8139_rtl_link_aneg"));
        strcat(line, aneg ? "done" : "idle");
        strcat(line, l0_tr_("net_rtl8139_rtl_link_lpa"));
        u64_to_hex(lpa, n, 4); strcat(line, n);
        strcat(line, l0_tr_("net_rtl8139_rtl_pause"));
        strcat(line, (msr & R8139_MSR_TXFCE) ? "tx" : "-");
        strcat(line, "/");
        strcat(line, (msr & R8139_MSR_RXFCE) ? "rx" : "-");
        strcat(line, "/");
        strcat(line, (lpa & R8139_AN_PAUSE) ? "peer" : "-");
        strcat(line, "\n");
        screen_console_puts(line);
    }

    strcpy(line, l0_tr_("net_rtl8139_rtl_rx_missed"));
    u64_to_str(d->rx_missed, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    {
        nic_queue_info_t qi;
        nic_irq_info_t ii;
        if (driver_nic_rtl8139_get_queue_info(NULL, &qi) == 0) {
            strcpy(line, l0_tr_("net_rtl8139_rtl_queues"));
            u64_to_str(qi.num_rx_queues, n); strcat(line, n);
            strcat(line, l0_tr_("net_rtl8139_rtl_queues_tx"));
            u64_to_str(qi.num_tx_queues, n); strcat(line, n);
            strcat(line, l0_tr_("net_rtl8139_rtl_queues_msix"));
            u64_to_str(qi.num_msix_vectors, n); strcat(line, n);
            strcat(line, l0_tr_("net_rtl8139_rtl_queues_rss"));
            strcat(line, qi.rss_enabled ? "on" : "off");
            strcat(line, "\n");
            screen_console_puts(line);
        }
        if (driver_nic_rtl8139_get_irq_info(NULL, &ii) == 0) {
            strcpy(line, l0_tr_("net_rtl8139_rtl_irq_query"));
            strcat(line, ii.mode_name);
            strcat(line, l0_tr_("net_rtl8139_rtl_irq_vec"));
            u64_to_hex(ii.vector, n, 2); strcat(line, n);
            strcat(line, l0_tr_("net_rtl8139_rtl_irq_nvec"));
            u64_to_str(ii.num_vectors, n); strcat(line, n);
            strcat(line, "\n");
            screen_console_puts(line);
        }
    }
    /* KI-WP11B-13: the offload state - what the silicon offers, what is
     * switched on (register read-back through the driver) and the frames
     * the hardware path carried. */
    {
        char c[12];
        strcpy(line, l0_tr_("net_rtl8139_rtl_offload_mode"));
        strcat(line, d->cp_mode ? "c+ (descriptor rings)" : "non-plus (C+ off)");
        strcat(line, l0_tr_("net_rtl8139_rtl_offload_caps"));
        u64_to_hex(driver_nic_rtl8139_cplus_caps(d), c, 4); strcat(line, c);
        strcat(line, l0_tr_("net_rtl8139_rtl_offload_en"));
        u64_to_hex(d->cp_mode ? d->cp_enabled : 0, c, 4); strcat(line, c);
        strcat(line, l0_tr_("net_rtl8139_rtl_offload_counts"));
        u64_to_str(d->cp_tx_csum, c); strcat(line, c);
        strcat(line, l0_tr_("net_rtl8139_rtl_offload_slash"));
        u64_to_str(d->cp_tx_tso, c); strcat(line, c);
        strcat(line, l0_tr_("net_rtl8139_rtl_offload_slash"));
        u64_to_str(d->cp_tx_vlan, c); strcat(line, c);
        strcat(line, l0_tr_("net_rtl8139_rtl_offload_rx"));
        u64_to_str(d->cp_rx_csum_checked, c); strcat(line, c);
        strcat(line, l0_tr_("net_rtl8139_rtl_offload_dash"));
        u64_to_str(d->cp_rx_csum_bad, c); strcat(line, c);
        strcat(line, l0_tr_("net_rtl8139_rtl_offload_slash"));
        u64_to_str(d->cp_rx_vlan, c); strcat(line, c);
        strcat(line, l0_tr_("net_rtl8139_rtl_offload_res"));
        u64_to_str(d->cp_rx_res, c); strcat(line, c);
        strcat(line, "\n");
        screen_console_puts(line);
        /* The last 8 C+ receive polls, oldest first: descriptor index,
         * action (0 = nothing, 1 = frame delivered, 2 = error status,
         * 3 = longer than the caller's buffer), bytes delivered, and the
         * status word as it was read. */
        if (d->cp_rx_tr_n) {
            for (int r = 0; r < 2; r++) {
                char tr[200];
                int any = 0;
                strcpy(tr, l0_tr_("net_rtl8139_rtl_offload_trace"));
                for (int k = 0; k < 4; k++) {
                    int seq = (int)d->cp_rx_tr_n - 8 + r * 4 + k;
                    if (seq < 0) continue;
                    int t = seq & 7;
                    u32 e = d->cp_rx_tr[t][1];
                    if (any) strcat(tr, " ");
                    any = 1;
                    strcat(tr, "[i=");
                    u64_to_str(e & 0xFFu, c); strcat(tr, c);
                    strcat(tr, " act=");
                    u64_to_str((e >> 8) & 0xFu, c); strcat(tr, c);
                    strcat(tr, " len=");
                    u64_to_str(e >> 16, c); strcat(tr, c);
                    strcat(tr, " dw0=");
                    u64_to_hex(d->cp_rx_tr[t][0], c, 8); strcat(tr, c);
                    strcat(tr, "]");
                }
                if (!any) continue;
                strcat(tr, "\n");
                screen_console_puts(tr);
            }
        }
    }
    screen_console_puts(l0_tr_("net_rtl8139_rtl_hw_limits"));
}

/* ---- WP-11b: S3 resume replay ----
 * The platform reset wipes the device's register state; the RX ring and
 * the TX buffers live in RAM and survive.  Re-program the device against
 * the SAME buffers - no reallocation, no re-probe.  Frames that were in
 * the ring before the sleep are stale (the chip's write pointer is back
 * at the origin after reset), so the read cursor restarts at 0. */
void driver_nic_rtl8139_resume(void) {
    driver_nic_rtl8139_dev_t *d = &g_rtl8139;
    if (!d->up) return;
    const bus_pci_dev_t *bdev = bus_pci_find(d->bus, d->dev, d->func);
    if (bdev) d->io = (u16)(bdev->bar[0].base & 0xFFFCu);
    driver_nic_rtl8139_pci_enable(d);
    d->rx_irq_masked = 0;
    d->rx_ovw_pending = 0;
    if (d->cp_mode) {
        /* KI-WP11B-13: the reset left the chip in non-Plus mode; bring the
         * C+ datapath back with the same offload set. */
        if (driver_nic_rtl8139_cplus_start(d, d->cp_enabled) == 0) return;
    }
    /* driver_nic_rtl8139_rx_reset() redoes RBSTART / RCR / TCR / CAPR /
     * IMR / multicast / MSR; the hardware reset also clears the TX
     * slots, so the ring cursor starts over from slot 0. */
    driver_nic_rtl8139_rx_reset(d);
    d->tx_cur = 0;
    for (int i = 0; i < R8139_TX_SLOTS; i++) {
        outl_p(d->io + R8139_TSAD0 + i * 4, 0);
        outl_p(d->io + R8139_TSD0 + i * 4, 0);
    }
}

/* ---- v2.0.0 file-local driver identity (collected at boot) ---- */
static int nic_probe_rtl8139(void) { return driver_nic_rtl8139_init(NULL); }
static const nic_drv_ops_t g_nic_probe_rtl8139 = { nic_probe_rtl8139 };
OC_DRIVER_DECL("nic", "rtl8139", &g_nic_probe_rtl8139, "Realtek 8139");
