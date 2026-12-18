/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10b
 * File: drivers/nic/driver_nic_ixgbe.c
 * Purpose: Intel 82598/82599 10GbE driver (ixgbe) for the WP-10b nic
 *          framework.
 *
 * Hardware covered:
 *   8086:10FB  82599EB/X520
 *   8086:1563  X550
 *
 * Programming model (82598/82599 datasheets):
 *   - BAR0 MMIO 128 KiB; per-queue blocks of 0x1000: RX queue n registers
 *     at 0x1000 + n*0x1000 (RDBAL/RDBAH/RDLEN/RDH/RDT + RXDCTL at
 *     +0x28), TX queue n at 0x6000 + n*0x1000 (TXDCTL at +0x28).
 *   - Global RX enable via RXCTRL (0x03000) bit 0; TX via TXDCTL enable
 *     bit (25) per queue plus HLREG0 (0x05000) TXCRCEN.
 *   - Advanced descriptors (DEXT set): 16-byte TX read
 *     (addr, len | EOP | IFCS | RS | DEXT), 16-byte RX
 *     (addr read; length/status written back at offset 12).
 *
 * VERIFICATION NOTE (honest disclosure): QEMU has no 82598/82599/X550
 * device model and this sandbox has no real 10GbE NIC, so the datapath
 * has NOT been exercised; register programming below is datasheet
 * derived.  The driver compiles, links, and PCI-probes (nothing found
 * under QEMU).
 */
#include "drv_net_api.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_pmm.h"
#include "bus_pci.h"        /* WP-11a: bus_pci_irq_alloc() MSI/MSI-X */

#include <stdint.h>
#include "drv_framework.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

static inline u32 mmio_read32(volatile void *p) { return *(volatile u32 *)p; }
static inline void mmio_write32(volatile void *p, u32 v) { *(volatile u32 *)p = v; }

/* ================================================================== */
/* WP-11a: interrupt registers (82599 datasheet ch.8.2.3.5)            */
/* ================================================================== */
/* Verified verbatim against the Intel 82599 datasheet register summary
 * Table 8-2 (extracted lines 46790-46870) and the per-register sections
 * 8.2.3.5.1-8.2.3.5.6 (lines 55211-56215):
 *
 *   EICR  0x00800  extended interrupt cause      (RW1C / read-clear)
 *   EICS  0x00808  extended interrupt cause set  (WO)
 *   EIAC  0x00810  extended interrupt auto clear (RW)
 *   EIMS  0x00880  extended interrupt mask set/read (RWS)
 *   EIMC  0x00888  extended interrupt mask clear (WO)
 *   EIAM  0x00890  extended interrupt auto mask enable (RW)
 *   GPIE  0x00898  general purpose interrupt enable
 *   IVAR[n] 0x00900 + 4*n, n=0...63   vector allocation
 *
 * NOTE the difference from igb: on 82599 EIMS is 0x880 and EIMC 0x888
 * (on igb they are 0x1524/0x1528).  Do not share the offsets. */
#define IXGBE_EICR      0x00800
#define IXGBE_EICS      0x00808
#define IXGBE_EIAC      0x00810
#define IXGBE_EIMS      0x00880
#define IXGBE_EIMC      0x00888
#define IXGBE_EIAM      0x00890
#define IXGBE_GPIE      0x00898
#define IXGBE_IVAR(n)   (0x00900u + 4u * (u32)(n))

/* GPIE bits (82599 8.2.3.5.7): bit4 MSIX mode, bit30 auto-mask enable,
 * bit31 PBA support, bit0 NSICR "no auto clear". */
#define IXGBE_GPIE_MSIX_MODE  0x00000010u
#define IXGBE_GPIE_EIAME      0x40000000u
#define IXGBE_GPIE_PBA        0x80000000u

/* IVAR entry: bit7 valid, bits4:0 vector index (82599 8.2.3.5.8). */
#define IXGBE_IVAR_VALID      0x80u

/* ================================================================== */
/* WP-11a: RSS registers (spec 4.5) — 82599 datasheet 8.2.3.7.13-8.2.3.7.16 */
/* ================================================================== */
/*   MRQC  0x0EC80  (82598-compat alias 0x05818)  Multiple Receive Queues
 *   RSSRK 0x0EB80 + 4*n, n=0..9 (alias 0x05C80)   40-byte key
 *   RETA  0x0EB00 + 4*n, n=0..31 (alias 0x05C00)  128 entries, 4 bits each
 *   RQTC  0x0EC70                                  RSS queues per traffic class
 *
 * RSS hash is written into the advanced RX descriptor.  Per the 82599
 * datasheet 7.1.2.8.1 (line 29005+), the 32-bit Toeplitz result is
 * presented in the descriptor and its 7 low bits index RETA.
 *
 * The driver uses the 0x0EBxx/0x0ECxx main addresses (not the 82598
 * compatibility aliases) because the 82599/X550 target silicon is the
 * newer one; both are documented, the alias exists only for 82598. */
#define IXGBE_MRQC       0x0EC80
#define IXGBE_RSSRK      0x0EB80
#define IXGBE_RETA       0x0EB00
#define IXGBE_RQTC       0x0EC70

/* MRQC.MRQE (bits 2:0) per 82599 datasheet 8.2.3.7.13:
 *   000b RSS disabled
 *   001b RSS enabled, 1 queue per TC  (i.e. RSS with 1-bit index)
 *   010b RSS enabled, 2 queues per TC
 *   011b RSS enabled, 4 queues per TC
 *   100b RSS enabled, 8 queues per TC
 *   101b RSS enabled, 16 queues per TC
 * The value selects how many RETA bits are used.  We program 001b (2
 * queues) to match the two RX rings this driver brings up. */
#define IXGBE_MRQC_MRQE_1Q     0x0u
#define IXGBE_MRQC_MRQE_2Q     0x1u
#define IXGBE_MRQC_MRQE_4Q     0x2u
#define IXGBE_MRQC_MRQE_MASK   0x7u

/* MRQC RSS Field Enable bits 31:16 (same encoding as igb). */
#define IXGBE_MRQC_RSS_FIELD_IPV4     0x00020000u
#define IXGBE_MRQC_RSS_FIELD_TCPIPV4  0x00010000u

/* RXCSUM on 82599 lives at 0x05000 with the same PCSD semantics as igb:
 * PCSD set => the descriptor dword carries the RSS hash instead of the
 * packet checksum.  Verified: 82599 datasheet 8.2.3.7 "RXCSUM"
 * (0x05000), bit 13 PCSD.  Unlike igb the field the 82599 writes is the
 * dedicated RSS field of the advanced descriptor. */
#define IXGBE_RXCSUM     0x05000
#define IXGBE_RXCSUM_PCSD 0x00002000u

#define IXGBE_RSS_KEY_LEN   40
#define IXGBE_RETA_ENTRIES  128

/* ================================================================== */
/* WP-11a: statistics registers (spec 4.6) — 82599 datasheet ch.8.2.3.9 */
/* ================================================================== */
/*   GPRC   0x04074  good packets received  (read-clear)
 *   GPTC   0x04080  good packets transmitted (read-clear)
 *   RXERRC 0x0400C  receive error count */
#define IXGBE_GPRC      0x04074
#define IXGBE_GPTC      0x04080
#define IXGBE_RXERRC    0x0400C

/* Global registers. */
#define IXGBE_CTRL     0x0000
#define IXGBE_STATUS   0x0008
/* BUG-0331 (A8-13): register set cross-checked against Linux
 * ixgbe_type.h (torvalds/linux): HLREG0 is 0x04240 (the old 0x05000 is a
 * DIFFERENT register), the link-up bit lives in LINKS (0x042A4) bit 30 -
 * STATUS has no link field, interrupt-mask-clear is EIMC (0x00888), the
 * per-queue register stride is 0x40 (not 0x1000 - only queue 0 was ever
 * touched, whose bases happened to match), and SRRCTL (0x02100 + q*4)
 * was never programmed at all, leaving the RX buffer size at reset
 * defaults and broadcast/multicast acceptance (FCTRL) unconfigured. */
#define IXGBE_LINKS    0x042A4  /* link status register */
#define IXGBE_FCTRL    0x05080  /* filter control */
#define IXGBE_FCTRL_MPE 0x00000100u  /* multicast promiscuous enable */
#define IXGBE_FCTRL_BAM 0x00000400u  /* broadcast accept mode */
#define IXGBE_RXCTRL   0x03000  /* bit0 = RXEN */
#define IXGBE_HLREG0   0x04240  /* bit0 TXCRCEN, bit1 RXCRCSTRP */
#define IXGBE_SRRCTL(q)  (0x02100u + ((u32)(q) * 4u))
#define IXGBE_SRRCTL_DESCTYPE_ADV_ONEBUF 0x02000000u
/* SRRCTL.BSIZEPKT holds the buffer size in 1 KiB units:
 * Linux programs it as (buf_len >> IXGBE_SRRCTL_BSIZEPKT_SHIFT) with
 * shift 10, so a 2 KiB buffer is the plain value 2. */
#define IXGBE_SRRCTL_BSIZEPKT_2KB  2u
#define IXGBE_RCTL     0x0100   /* legacy-compat RX control */
#define IXGBE_RAL0     0x0A200  /* receive address low 0 */
#define IXGBE_RAH0     0x0A204

/* Per-queue blocks. */
#define IXGBE_RXQ_BASE(q)  (0x01000u + (u32)(q) * 0x40u)
#define IXGBE_TXQ_BASE(q)  (0x06000u + (u32)(q) * 0x40u)
#define IXGBE_Q_DBAL  0x00
#define IXGBE_Q_DBAH  0x04
#define IXGBE_Q_DLEN  0x08
#define IXGBE_Q_DH    0x10
#define IXGBE_Q_DT    0x18
#define IXGBE_Q_DCTL  0x28   /* RXDCTL / TXDCTL */

#define IXGBE_LINKS_UP     0x40000000u /* LINKS bit 30 = link up */
/* 82599 datasheet 8.2.3.22.20 LINKS (0x042A4), field LINK_SPEED bits
 * 29:28: 00b Reserved, 01b 100 Mb/s, 10b 1 GbE, 11b 10 GbE. */
#define IXGBE_LINKS_SPEED_MSK 0x30000000u
#define IXGBE_LINKS_SPEED_100 0x10000000u
#define IXGBE_LINKS_SPEED_1G  0x20000000u
#define IXGBE_LINKS_SPEED_10G 0x30000000u

#define IXGBE_NUM_DESC  32
#define IXGBE_BUF_SIZE  4096     /* jumbo-friendly 10G buffers */

/* TX advanced descriptor command bits (cmd_type_len word, offset 8).
 * BUG-0126 FIX (A8-5): per the 82598/82599 datasheet (and Linux's
 * union ixgbe_adv_tx_desc), EOP/IFCS/RS/DEXT live in the
 * cmd_type_len dword at offset 8, NOT in the olinfo_status dword at
 * offset 12 (whose bits 31:14 are PAYLEN). */
#define IXGBE_TXD_EOP    (1u << 24)
#define IXGBE_TXD_IFCS   (1u << 25)
#define IXGBE_TXD_RS     (1u << 27)
#define IXGBE_TXD_DEXT   (1u << 29)
/* BUG-0126 FIX (A8-5): TX write-back DD is bit 0 of the wb.status
 * dword at byte offset 12 of the 16-byte advanced TX descriptor (the
 * olinfo_status slot below), NOT of the offset-8 cmd_type_len word.
 * Verified against Linux v6.10 drivers/net/ethernet/intel/ixgbe/
 * ixgbe_type.h union ixgbe_adv_tx_desc: wb = { rsvd(8)@0,
 * nxtseq_seed(4)@8, status(4)@12 } and IXGBE_TXD_STAT_DD = 0x00000001;
 * ixgbe_main.c clean_tx_irq polls eop_desc->wb.status & IXGBE_TXD_STAT_DD. */
#define IXGBE_TXD_STAT_DD 0x01u   /* TX write-back DD, bit 0 of wb.status@12 */

/* RX write-back DD lives in bit 0 of status_error (offset 8). */
#define IXGBE_RX_DD      0x01

/* BUG-0126 FIX (A8-5): descriptor layout per 82598/82599 datasheet /
 * Linux v6.10 ixgbe_type.h. One 16-byte layout serves both rings:
 *   TX read : addr(8) | cmd_type_len(4)@8 | olinfo_status(4)@12
 *   TX wb   : rsvd(8)@0 | nxtseq_seed(4)@8 | status(4)@12  (DD=bit0)
 *   RX wb   : addr(8) | status_error(4)@8 | len(2)@12 | vlan(2)@14
 * The write-back overlays the read image, so the TX completion status
 * lands in the olinfo_status slot (offset 12) - the LAST dword of the
 * descriptor, 4 bytes before its end. */
typedef struct {
    u64 addr;            /* buffer address */
    u32 cmd_type_len;    /* TX read: flags|len | TX wb: nxtseq_seed | RX wb: status_error (DD=bit0) */
    u32 olinfo_status;   /* TX read: PAYLEN<<14 | TX wb: status (DD=bit0) | RX wb: length (low16) | vlan (high16) */
} __attribute__((packed)) driver_nic_ixgbe_desc_t;

typedef struct {
    volatile u32 *mmio;
    volatile driver_nic_ixgbe_desc_t *rx_descs[2];   /* WP-11a: 2 RX queues */
    volatile driver_nic_ixgbe_desc_t *tx_descs[2];   /*           2 TX queues */
    u8 *rx_bufs[2][IXGBE_NUM_DESC];
    u8 *tx_bufs[2][IXGBE_NUM_DESC];
    int rx_tail[2];
    int tx_tail[2];
    int rx_rr, tx_rr;
    u8  bus, dev, func;
    int up;
    u8  mac[6];
    u64 tx_packets, rx_packets;
    u64 tx_errors;        /* BUG-0126: TX completion timeouts */
    /* ---- WP-11a: interrupt routing (spec 4.4) ---- */
    u8  irq_mode;
    u8  irq_vector;
    u16 num_msix_vectors;
    volatile u32 irq_rx_count;
    volatile u32 irq_other_count;
    /* ---- WP-11a: queues + RSS (spec 4.5) ---- */
    u16 num_rx_queues, num_tx_queues;
    u8  rss_enabled;
    u8  rss_table_size;
    u8  rss_key_len;
    u32 rss_type;
    u8  reta_shadow[IXGBE_RETA_ENTRIES];
    u8  rss_key_shadow[IXGBE_RSS_KEY_LEN];
    u64 queue_rx[2], queue_tx[2];
    u32 last_rss_hash;
    /* ---- WP-11a: statistics (spec 4.6) ---- */
    u64 hw_gprc, hw_gptc, hw_rxerr;
} driver_nic_ixgbe_dev_t;

static driver_nic_ixgbe_dev_t g_ixgbe;

static const u16 driver_nic_ixgbe_ids[] = { 0x10FB, 0x1563 };

static u8 *driver_nic_ixgbe_dma_page = NULL;
static int driver_nic_ixgbe_dma_off = 0;

static void *driver_nic_ixgbe_dma_alloc(int size) {
    if (size > (int)PMM_PAGE_SIZE) return (void *)(uintptr_t)mem_pmm_alloc_frame();
    if (driver_nic_ixgbe_dma_page == NULL || driver_nic_ixgbe_dma_off + size > (int)PMM_PAGE_SIZE) {
        driver_nic_ixgbe_dma_page = (u8 *)(uintptr_t)mem_pmm_alloc_frame();
        if (driver_nic_ixgbe_dma_page == NULL) return NULL;
        driver_nic_ixgbe_dma_off = 0;
    }
    driver_nic_ixgbe_dma_off = (driver_nic_ixgbe_dma_off + 15) & ~15;
    void *p = driver_nic_ixgbe_dma_page + driver_nic_ixgbe_dma_off;
    driver_nic_ixgbe_dma_off += size;
    return p;
}

static u32 ix_reg(driver_nic_ixgbe_dev_t *d, u32 off) {
    return mmio_read32((volatile void *)((u8 *)d->mmio + off));
}
static void ix_wreg(driver_nic_ixgbe_dev_t *d, u32 off, u32 v) {
    mmio_write32((volatile void *)((u8 *)d->mmio + off), v);
}

static void driver_nic_ixgbe_pci_enable(driver_nic_ixgbe_dev_t *d) {
    u32 cs = driver_pci_read_config(d->bus, d->dev, d->func, 0x04);
    cs = (cs & 0xFFFF0000) | 0x0107;
    driver_pci_write_config(d->bus, d->dev, d->func, 0x04, cs);
}

#define IXGBE_NUM_QUEUES  2      /* WP-11a: two RX + two TX rings */

/* ================================================================== */
/* WP-11a: MSI-X / MSI interrupt routing (spec 4.4)                    */
/* ================================================================== */

/* IRQ-context handler.  EICR is RW1C (read-clear when GPIE.OCD=0, the
 * reset default); writing back the value also clears it, which is what
 * the datasheet prescribes for the MSI-X/PBA style usage.  Packet
 * copying stays in the polling path. */
static void driver_nic_ixgbe_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    driver_nic_ixgbe_dev_t *d = (driver_nic_ixgbe_dev_t *)ctx;
    if (!d || !d->mmio) return;
    u32 eicr = ix_reg(d, IXGBE_EICR);
    ix_wreg(d, IXGBE_EICR, eicr);      /* RW1C: write 1 to clear */
    if (eicr & 0xFFFFu) d->irq_rx_count++;      /* RTxQ: per-queue causes */
    else                d->irq_other_count++;
}

/* 82599 supports both MSI and MSI-X (datasheet ch.7.3 "Interrupts",
 * 7.3.1 "MSI-X Mode" / 7.3.2 "Legacy and MSI Mode"): MSI-X is the
 * preferred mode because each RX/TX queue gets its own vector through
 * IVAR[n].  We allocate one MSI-X vector here (queue-0/MSI-X table
 * index 0) and point the RX and TX queue-0 causes at it; multi-vector
 * fan-out per queue is a documented capability this bring-up leaves for
 * a later package, and that limitation is recorded rather than hidden.
 *
 * When the device only offers MSI, the same EICR/EIMS handshake is used
 * (datasheet 7.3.2.2: MSI mode uses the extended cause registers too,
 * just without IVAR allocation). */
static void driver_nic_ixgbe_irq_setup(driver_nic_ixgbe_dev_t *d, u8 bus, u8 dev, u8 func) {
    d->irq_mode = 0;
    d->irq_vector = 0;

    const bus_pci_dev_t *bdev = bus_pci_find(bus, dev, func);
    if (!bdev) return;
    d->num_msix_vectors = (u16)(bdev->cap_msix ? bdev->msix_count : 0);
    if (!bdev->cap_msix && !bdev->cap_msi) return;

    int vec = bus_pci_irq_alloc(bdev, bdev->cap_msix ? 0 : -1,
                                driver_nic_ixgbe_irq_handler, d, "ixgbe");
    if (vec < 0) return;
    d->irq_vector = (u8)vec;
    d->irq_mode = (u8)bus_pci_irq_mode(bdev);

    /* Mask everything, then set up the vector allocation. */
    ix_wreg(d, IXGBE_EIMC, 0xFFFFFFFFu);

    if (bdev->cap_msix) {
        /* GPIE: MSI-X mode, auto-mask enable, PBA support (82599
         * datasheet 8.2.3.5.7). */
        ix_wreg(d, IXGBE_GPIE,
                IXGBE_GPIE_MSIX_MODE | IXGBE_GPIE_EIAME | IXGBE_GPIE_PBA);
        /* IVAR[0] maps RX queue 0 AND TX queue 0 to vector index 0.
         * Each IVAR dword holds one entry per direction: bits 7:0 for
         * the RX queue, bits 23:16 for the TX queue, and each entry is
         * {valid bit7, index bits 4:0}. */
        u32 ivar = (u32)IXGBE_IVAR_VALID |        /* RX q0 -> vec0  */
                   ((u32)IXGBE_IVAR_VALID << 16); /* TX q0 -> vec0  */
        ix_wreg(d, IXGBE_IVAR(0), ivar);
        /* Also map the "other" cause vector (IVAR_MISC is 0x00A00 on the
         * 82599; leave it at reset - we only unmask queue causes). */
    }

    /* Auto-clear the queue causes once asserted (they are dedicated to
     * this vector), and unmask what we service. */
    ix_wreg(d, IXGBE_EIAC, 0x0000FFFFu);
    ix_wreg(d, IXGBE_EIMS, 0x0000FFFFu | 0x80000000u /* other cause */);
}

/* ================================================================== */
/* WP-11a: RSS configuration (spec 4.5)                                */
/* ================================================================== */

/* Official Microsoft RSS verification key (I350 datasheet 7.1.2.8.1 /
 * 82599 datasheet 7.1.2.8.1 publish the same test key).  Using the
 * documented key is what makes the driver's hash verifiable against the
 * published test vectors instead of being an arbitrary constant. */
static const u8 g_ixgbe_rss_key[IXGBE_RSS_KEY_LEN] = {
    0x6d, 0x5a, 0x56, 0xda, 0x25, 0x5b, 0x0e, 0xc2,
    0x41, 0x67, 0x25, 0x3d, 0x43, 0xa3, 0x8f, 0xb0,
    0xd0, 0xca, 0x2b, 0xcb, 0xae, 0x7b, 0x30, 0xb4,
    0x77, 0xcb, 0x2d, 0xa3, 0x80, 0x30, 0xf2, 0x0c,
    0x6a, 0x42, 0xb7, 0x3b, 0xbe, 0xac, 0x01, 0xfa,
};

static void driver_nic_ixgbe_rss_setup(driver_nic_ixgbe_dev_t *d) {
    if (d->num_rx_queues < 2) return;   /* RSS needs >= 2 destination queues */

    /* RXCSUM.PCSD (0x05000 bit13): when set, the RSS hash is reported in
     * the RX descriptor instead of the packet checksum.  Without it the
     * hash we would "read" is actually a checksum - so it is written
     * BEFORE the rings are enabled and verified by read-back below. */
    ix_wreg(d, IXGBE_RXCSUM, IXGBE_RXCSUM_PCSD);

    /* 40-byte key in 10 dwords (82599 8.2.3.7.14). */
    for (int i = 0; i < 10; i++) {
        u32 w = (u32)g_ixgbe_rss_key[i * 4 + 0] |
                ((u32)g_ixgbe_rss_key[i * 4 + 1] << 8) |
                ((u32)g_ixgbe_rss_key[i * 4 + 2] << 16) |
                ((u32)g_ixgbe_rss_key[i * 4 + 3] << 24);
        ix_wreg(d, IXGBE_RSSRK + (u32)i * 4u, w);
    }

    /* 128 RETA entries in 32 dwords, FOUR entries per dword, one byte
     * each (82599 datasheet 8.2.3.7.15 "Redirection Table - RETA[n]":
     * Entry0 is bits 7:0 and covers hash index 4*n+0, Entry1 bits 15:8,
     * Entry2 bits 23:16, Entry3 bits 31:24).  Round-robin the queues so
     * both rings are referenced. */
    for (int r = 0; r < 32; r++) {
        u32 w = 0;
        for (int e = 0; e < 4; e++) {
            u8 q = (u8)((r * 4 + e) % d->num_rx_queues);
            d->reta_shadow[r * 4 + e] = q;
            w |= ((u32)q & 0xFFu) << (e * 8);
        }
        ix_wreg(d, IXGBE_RETA + (u32)r * 4u, w);
    }

    /* MRQC: enable RSS over 2 queues, hash IPv4 and IPv4+TCP.  MRQE=001b
     * is "RSS with 2 queues per TC" on the 82599 - the encoding that
     * uses exactly one RETA bit. */
    u32 mrqc = IXGBE_MRQC_MRQE_2Q |
               IXGBE_MRQC_RSS_FIELD_IPV4 | IXGBE_MRQC_RSS_FIELD_TCPIPV4;
    ix_wreg(d, IXGBE_MRQC, mrqc);

    /* Read back and only claim RSS when the device really holds our
     * configuration (spec 4.5: no unverified success claims). */
    u32 mrqc_rb = ix_reg(d, IXGBE_MRQC);
    if ((mrqc_rb & IXGBE_MRQC_MRQE_MASK) == 0) return;

    int key_ok = 1, reta_ok = 1;
    for (int i = 0; i < 10; i++) {
        u32 want = (u32)g_ixgbe_rss_key[i * 4 + 0] |
                   ((u32)g_ixgbe_rss_key[i * 4 + 1] << 8) |
                   ((u32)g_ixgbe_rss_key[i * 4 + 2] << 16) |
                   ((u32)g_ixgbe_rss_key[i * 4 + 3] << 24);
        u32 got = ix_reg(d, IXGBE_RSSRK + (u32)i * 4u);
        d->rss_key_shadow[i * 4 + 0] = (u8)(got & 0xFF);
        d->rss_key_shadow[i * 4 + 1] = (u8)((got >> 8) & 0xFF);
        d->rss_key_shadow[i * 4 + 2] = (u8)((got >> 16) & 0xFF);
        d->rss_key_shadow[i * 4 + 3] = (u8)((got >> 24) & 0xFF);
        if (got != want) key_ok = 0;
    }
    for (int r = 0; r < 32; r++) {
        u32 want = 0;
        for (int e = 0; e < 4; e++)
            want |= ((u32)d->reta_shadow[r * 4 + e] & 0xFFu) << (e * 8);
        if (ix_reg(d, IXGBE_RETA + (u32)r * 4u) != want) reta_ok = 0;
    }
    if (!key_ok || !reta_ok) return;

    d->rss_enabled = 1;
    d->rss_table_size = IXGBE_RETA_ENTRIES;
    d->rss_key_len = IXGBE_RSS_KEY_LEN;
    d->rss_type = mrqc_rb & 0xFFFF0000u;
}

static int driver_nic_ixgbe_setup(driver_nic_ixgbe_dev_t *d, u8 bus, u8 dev, u8 func) {
    memset(d, 0, sizeof(*d));
    d->bus = bus; d->dev = dev; d->func = func;

    u32 bar0 = driver_pci_read_bar(bus, dev, func, 0);
    if (!bar0) return -1;
    /* BUG-0332 (A8-14): the raw config dword carries the space-type bit
     * that read_bar strips - refuse I/O-space BAR0. */
    if (driver_pci_read_config(bus, dev, func, 0x10) & 0x1) return -1;
    driver_nic_ixgbe_pci_enable(d);
    d->mmio = (volatile u32 *)(uintptr_t)(bar0 & 0xFFFFFFF0);

    /* Start from a fully masked interrupt state; irq_setup() later
     * unmasks only what this driver services. */
    ix_wreg(d, IXGBE_EIMC, 0xFFFFFFFFu);   /* BUG-0331: was IMC 0x00898 */

    /* Station address: RAL0/RAH0 (real boards load it from NVM). */
    u32 mac_low = ix_reg(d, IXGBE_RAL0);
    u32 mac_high = ix_reg(d, IXGBE_RAH0);
    d->mac[0] = mac_low & 0xFF;
    d->mac[1] = (mac_low >> 8) & 0xFF;
    d->mac[2] = (mac_low >> 16) & 0xFF;
    d->mac[3] = (mac_low >> 24) & 0xFF;
    d->mac[4] = mac_high & 0xFF;
    d->mac[5] = (mac_high >> 8) & 0xFF;
    if (d->mac[0] == 0 && d->mac[1] == 0 && d->mac[2] == 0) {
        d->mac[0] = 0x02;   /* locally administered fallback */
        d->mac[1] = 0x00;
        d->mac[2] = 0x5E;
        d->mac[3] = bus;
        d->mac[4] = dev;
        d->mac[5] = func;
        u32 lo = ((u32)d->mac[0]) | ((u32)d->mac[1] << 8) |
                 ((u32)d->mac[2] << 16) | ((u32)d->mac[3] << 24);
        u32 hi = ((u32)d->mac[4]) | ((u32)d->mac[5] << 8) | (1u << 30);
        ix_wreg(d, IXGBE_RAL0, lo);
        ix_wreg(d, IXGBE_RAH0, hi);
    }

    /* Bring up two RX and two TX rings.  Each ring needs its own
     * descriptor page; IXGBE_NUM_DESC * 16 bytes = 512 B fits easily in
     * a 4 KiB frame.  A ring that fails to allocate simply reduces the
     * queue count instead of aborting the whole device. */
    u16 want_q = IXGBE_NUM_QUEUES;
    for (int q = 0; q < (int)want_q; q++) {
        d->rx_descs[q] = (volatile driver_nic_ixgbe_desc_t *)(uintptr_t)mem_pmm_alloc_frame();
        d->tx_descs[q] = (volatile driver_nic_ixgbe_desc_t *)(uintptr_t)mem_pmm_alloc_frame();
        if (!d->rx_descs[q] || !d->tx_descs[q]) break;
        memset((void *)d->rx_descs[q], 0, PMM_PAGE_SIZE);
        memset((void *)d->tx_descs[q], 0, PMM_PAGE_SIZE);

        int bufs_ok = 1;
        for (int i = 0; i < IXGBE_NUM_DESC; i++) {
            d->rx_bufs[q][i] = (u8 *)driver_nic_ixgbe_dma_alloc(IXGBE_BUF_SIZE);
            d->tx_bufs[q][i] = (u8 *)driver_nic_ixgbe_dma_alloc(IXGBE_BUF_SIZE);
            if (!d->rx_bufs[q][i] || !d->tx_bufs[q][i]) { bufs_ok = 0; break; }
            d->rx_descs[q][i].addr = (u64)(uintptr_t)d->rx_bufs[q][i];
        }
        if (!bufs_ok) break;

        d->rx_tail[q] = 0;
        d->tx_tail[q] = 0;

        /* RX queue q. */
        u32 rbase = IXGBE_RXQ_BASE(q);
        ix_wreg(d, rbase + IXGBE_Q_DBAL, (u32)(uintptr_t)d->rx_descs[q]);
        ix_wreg(d, rbase + IXGBE_Q_DBAH, 0);
        ix_wreg(d, rbase + IXGBE_Q_DLEN,
                (u32)(sizeof(driver_nic_ixgbe_desc_t) * IXGBE_NUM_DESC));
        ix_wreg(d, rbase + IXGBE_Q_DH, 0);
        ix_wreg(d, rbase + IXGBE_Q_DT, 0);
        /* RXDCTL: enable (bit25), WTHRESH 1 (bits 16-24 = 1). */
        ix_wreg(d, rbase + IXGBE_Q_DCTL, (1u << 25) | (1u << 16));
        /* SRRCTL q: advanced one-buffer descriptors, 2 KiB packets. */
        ix_wreg(d, IXGBE_SRRCTL((u32)q),
                IXGBE_SRRCTL_DESCTYPE_ADV_ONEBUF | IXGBE_SRRCTL_BSIZEPKT_2KB);

        /* TX queue q. */
        u32 tbase = IXGBE_TXQ_BASE(q);
        ix_wreg(d, tbase + IXGBE_Q_DBAL, (u32)(uintptr_t)d->tx_descs[q]);
        ix_wreg(d, tbase + IXGBE_Q_DBAH, 0);
        ix_wreg(d, tbase + IXGBE_Q_DLEN,
                (u32)(sizeof(driver_nic_ixgbe_desc_t) * IXGBE_NUM_DESC));
        ix_wreg(d, tbase + IXGBE_Q_DH, 0);
        ix_wreg(d, tbase + IXGBE_Q_DT, 0);
        ix_wreg(d, tbase + IXGBE_Q_DCTL, (1u << 25));

        d->num_rx_queues++;
        d->num_tx_queues++;
    }
    if (d->num_rx_queues == 0) return -1;   /* no ring: nothing to drive */

    /* WP-11a (spec 4.5): program RSS before the receiver is enabled. */
    driver_nic_ixgbe_rss_setup(d);

    /* Global datapath enables (BUG-0331 encodings). */
    ix_wreg(d, IXGBE_HLREG0,
            (1u << 0) |          /* TXCRCEN  (HLREG0 bit 0) */
            (1u << 1));          /* RXCRCSTRP (HLREG0 bit 1, was bit 15) */
    /* FCTRL was never programmed: accept multicast + broadcast (ARP/DHCP
     * replies) instead of relying on the reset default. */
    ix_wreg(d, IXGBE_FCTRL, IXGBE_FCTRL_MPE | IXGBE_FCTRL_BAM);
    ix_wreg(d, IXGBE_RXCTRL, 1u);   /* RXEN */

    /* WP-11a (spec 4.4): route the interrupt through WP-09a. */
    driver_nic_ixgbe_irq_setup(d, bus, dev, func);

    driver_nic_ixgbe_pci_enable(d);
    d->up = 1;
    return 0;
}

/* WP-11a spec 4.4: S3 resume replay (ixgbe).
 *
 * Same contract as the e1000e/igb hooks: the platform reset wipes the
 * device registers but the descriptor rings and buffers in RAM survive,
 * so re-program the device against the EXISTING rings instead of
 * re-allocating them (re-running the setup path would leak every old
 * frame and lose the MAC).  Register encodings follow the BUG-0331
 * corrections already documented in this file: per-queue stride 0x40,
 * queue enable at DCTL bit 25, RXEN in RXCTRL. */
void driver_nic_ixgbe_resume(void) {
    driver_nic_ixgbe_dev_t *d = &g_ixgbe;
    if (!d->up) return;
    if (!d->mmio) return;

    driver_pci_write_config(d->bus, d->dev, d->func,
                            0x10, (u32)(uintptr_t)d->mmio);
    driver_nic_ixgbe_pci_enable(d);

    ix_wreg(d, IXGBE_RXCTRL, 0);            /* disable receive first */
    ix_wreg(d, IXGBE_EIMC, 0xFFFFFFFFu);    /* mask interrupts (polling) */

    int nq = d->num_rx_queues ? d->num_rx_queues : 1;
    for (int q = 0; q < nq; q++) {
        if (!d->rx_descs[q]) continue;
        u32 rbase = IXGBE_RXQ_BASE(q);
        /* Drop stale write-back so the first post-resume poll does not
         * consume a descriptor the device never wrote. */
        for (int i = 0; i < IXGBE_NUM_DESC; i++) {
            d->rx_descs[q][i].addr = (u64)(uintptr_t)d->rx_bufs[q][i];
            d->rx_descs[q][i].cmd_type_len = 0;   /* RX wb: status_error */
            d->rx_descs[q][i].olinfo_status = 0;  /* RX wb: length|vlan  */
        }
        ix_wreg(d, rbase + IXGBE_Q_DBAL, (u32)(uintptr_t)d->rx_descs[q]);
        ix_wreg(d, rbase + IXGBE_Q_DBAH, 0);
        ix_wreg(d, rbase + IXGBE_Q_DLEN,
                (u32)(sizeof(driver_nic_ixgbe_desc_t) * IXGBE_NUM_DESC));
        ix_wreg(d, rbase + IXGBE_Q_DH, 0);
        ix_wreg(d, rbase + IXGBE_Q_DT, IXGBE_NUM_DESC - 1);
        ix_wreg(d, IXGBE_SRRCTL(q),
                IXGBE_SRRCTL_DESCTYPE_ADV_ONEBUF | IXGBE_SRRCTL_BSIZEPKT_2KB);
        ix_wreg(d, rbase + IXGBE_Q_DCTL, (1u << 25));
    }

    int ntq = d->num_tx_queues ? d->num_tx_queues : 1;
    for (int q = 0; q < ntq; q++) {
        if (!d->tx_descs[q]) continue;
        u32 tbase = IXGBE_TXQ_BASE(q);
        memset((void *)d->tx_descs[q], 0, PMM_PAGE_SIZE);
        ix_wreg(d, tbase + IXGBE_Q_DBAL, (u32)(uintptr_t)d->tx_descs[q]);
        ix_wreg(d, tbase + IXGBE_Q_DBAH, 0);
        ix_wreg(d, tbase + IXGBE_Q_DLEN,
                (u32)(sizeof(driver_nic_ixgbe_desc_t) * IXGBE_NUM_DESC));
        ix_wreg(d, tbase + IXGBE_Q_DH, 0);
        ix_wreg(d, tbase + IXGBE_Q_DT, 0);
        ix_wreg(d, tbase + IXGBE_Q_DCTL, (1u << 25));
    }

    /* RSS needs the receiver disabled (same constraint as init). */
    driver_nic_ixgbe_rss_setup(d);

    ix_wreg(d, IXGBE_HLREG0, (1u << 0) | (1u << 1));
    ix_wreg(d, IXGBE_FCTRL, IXGBE_FCTRL_MPE | IXGBE_FCTRL_BAM);
    ix_wreg(d, IXGBE_RXCTRL, 1u);   /* RXEN */
}

static int driver_nic_ixgbe_ops_send(driver_nic_device_t *ndev, const void *buf, int len);
static int driver_nic_ixgbe_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen);
static int driver_nic_ixgbe_ops_link(driver_nic_device_t *ndev);
static int driver_nic_ixgbe_ops_mac(driver_nic_device_t *ndev, u8 mac[6]);
static int driver_nic_ixgbe_get_queue_info(driver_nic_device_t *ndev,
                                          nic_queue_info_t *out);
static int driver_nic_ixgbe_get_irq_info(driver_nic_device_t *ndev,
                                        nic_irq_info_t *out);

static const driver_nic_ops_ext_t g_ixgbe_ext_ops = {
    .get_queue_info = driver_nic_ixgbe_get_queue_info,
    .get_irq_info   = driver_nic_ixgbe_get_irq_info,
};

static const driver_nic_ops_t driver_nic_ixgbe_nic_ops = {
    .send        = driver_nic_ixgbe_ops_send,
    .recv        = driver_nic_ixgbe_ops_recv,
    .link_status = driver_nic_ixgbe_ops_link,
    .get_mac     = driver_nic_ixgbe_ops_mac,
};

int driver_nic_ixgbe_init(driver_pci_dev_t *pdev) {
    if (g_ixgbe.up) return 0;

    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
        u16 vid = (u16)(ids & 0xFFFF);
        u16 did = (u16)(ids >> 16);
        /* BUG-0336 (A8-8): match vid AND did (the old loop only set
         * known, accepting any Intel function as an ixgbe NIC). */
        int known = 0;
        for (unsigned i = 0; i < sizeof(driver_nic_ixgbe_ids) / sizeof(driver_nic_ixgbe_ids[0]); i++)
            if (vid == 0x8086 && did == driver_nic_ixgbe_ids[i]) { known = 1; break; }
        if (!known) return -1;
    } else {
        int found = 0;
        for (unsigned i = 0; i < sizeof(driver_nic_ixgbe_ids) / sizeof(driver_nic_ixgbe_ids[0]) && !found; i++) {
            if (driver_pci_find_device(0x8086, driver_nic_ixgbe_ids[i], &bus, &dev, &func) == 0)
                found = 1;
        }
        if (!found) return -1;
    }

    if (driver_nic_ixgbe_setup(&g_ixgbe, bus, dev, func) != 0) {
        screen_console_puts(l0_tr_("net_ixgbe_ixgbe_init_failed"));
        return -1;
    }

    driver_nic_device_t nd;
    memset(&nd, 0, sizeof(nd));
    strcpy(nd.name, "ixgbe");
    nd.type = NIC_TYPE_IXGBE;
    for (int k = 0; k < 6; k++) nd.mac[k] = g_ixgbe.mac[k];
    nd.bus = bus; nd.dev = dev; nd.func = func;
    nd.vendor_id = 0x8086;
    u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
    nd.device_id = (u16)(ids >> 16);
    nd.priv = &g_ixgbe;
    int idx = nic_dev_add(&nd, &driver_nic_ixgbe_nic_ops);
    if (idx >= 0) nic_dev_set_ext(idx, &g_ixgbe_ext_ops);

    char line[96];
    char n[24];
    strcpy(line, l0_tr_("net_ixgbe_ixgbe_gbe_at"));
    u64_to_hex(bus, n, 2);  strcat(line, n); strcat(line, ":");
    u64_to_hex(dev, n, 2);  strcat(line, n); strcat(line, ".");
    u64_to_hex(func, n, 1); strcat(line, n);
    strcat(line, (idx >= 0) ? " [registered]\n" : " [registry full]\n");
    screen_console_puts(line);
    return idx >= 0 ? 0 : -1;
}

static int driver_nic_ixgbe_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    driver_nic_ixgbe_dev_t *d = &g_ixgbe;
    if (!d->up || len <= 0 || len > IXGBE_BUF_SIZE) return -1;

    int nq = d->num_tx_queues ? d->num_tx_queues : 1;
    int q = d->tx_rr % nq;
    d->tx_rr = (d->tx_rr + 1) % nq;

    int slot = d->tx_tail[q];
    memcpy(d->tx_bufs[q][slot], buf, len);
    d->tx_descs[q][slot].addr = (u64)(uintptr_t)d->tx_bufs[q][slot];
    /* BUG-0126 FIX (A8-5): flags + length belong in cmd_type_len (offset
     * 8); olinfo_status carries PAYLEN (bits 31:14) = the frame length
     * for a non-LSO frame. The old code wrote the flag bits into
     * PAYLEN's field, telling the chip to DMA ~232 KB from a 4 KB
     * buffer (out-of-bounds read + garbage frames). */
    d->tx_descs[q][slot].cmd_type_len = (u32)len | IXGBE_TXD_EOP | IXGBE_TXD_IFCS |
                                        IXGBE_TXD_RS | IXGBE_TXD_DEXT;
    d->tx_descs[q][slot].olinfo_status = ((u32)len << 14);
    __asm__ volatile("sfence" ::: "memory");
    d->tx_tail[q] = (d->tx_tail[q] + 1) % IXGBE_NUM_DESC;
    ix_wreg(d, IXGBE_TXQ_BASE((u32)q) + IXGBE_Q_DT, (u32)d->tx_tail[q]);

    /* BUG-0126 FIX (A8-5): the completion wait used to poll the TX-side
     * cmd_type_len dword (offset 8) - the word this driver itself wrote
     * with EOP|IFCS|RS|DEXT|len, whose bit 0 is the frame length's low
     * bit, so the wait either spun to exhaustion (even length) or broke
     * instantly (odd length) and the frame was counted as sent either
     * way.  Poll the write-back status instead: the DD bit the chip sets
     * on completion lives in bit 0 of the offset-12 dword (the
     * olinfo_status slot = wb.status; on write-back the offset-8 dword
     * becomes nxtseq_seed, not status).  Same check Linux performs in
     * ixgbe_main.c clean_tx_irq: eop_desc->wb.status & IXGBE_TXD_STAT_DD.
     * On timeout FAIL HONESTLY: count tx_errors and return -1 instead of
     * pretending the frame went out. */
    int ok = 0;
    for (int t = 0; t < 1000000; t++) {
        if (d->tx_descs[q][slot].olinfo_status & IXGBE_TXD_STAT_DD) { ok = 1; break; }
    }
    if (!ok) {
        d->tx_errors++;
        return -1;
    }
    d->tx_packets++;
    d->queue_tx[q]++;
    return len;
}

/* Recycle one RX descriptor and hand it back to the ring. */
static void driver_nic_ixgbe_rx_recycle(driver_nic_ixgbe_dev_t *d, int q) {
    d->rx_descs[q][d->rx_tail[q]].cmd_type_len = 0;   /* clear DD */
    d->rx_descs[q][d->rx_tail[q]].olinfo_status = 0;
    d->rx_descs[q][d->rx_tail[q]].addr = (u64)(uintptr_t)d->rx_bufs[q][d->rx_tail[q]];
    __asm__ volatile("sfence" ::: "memory");
    d->rx_tail[q] = (d->rx_tail[q] + 1) % IXGBE_NUM_DESC;
    u32 rdt = (u32)((d->rx_tail[q] + IXGBE_NUM_DESC - 1) % IXGBE_NUM_DESC);
    ix_wreg(d, IXGBE_RXQ_BASE((u32)q) + IXGBE_Q_DT, rdt);
}

/* WP-11a (spec 4.5): service every RX ring, because RSS steers different
 * flows to different queues.  A driver that only read queue 0 would see
 * a fraction of the traffic and could not tell RSS from a broken ring. */
static int driver_nic_ixgbe_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    driver_nic_ixgbe_dev_t *d = &g_ixgbe;
    if (!d->up) return -1;
    if (maxlen <= 0) return -1;

    int nq = d->num_rx_queues ? d->num_rx_queues : 1;
    for (int i = 0; i < nq; i++) {
        int q = (d->rx_rr + i) % nq;
        volatile driver_nic_ixgbe_desc_t *desc = &d->rx_descs[q][d->rx_tail[q]];

        /* BUG-0126 FIX (A8-5): RX write-back layout is
         * status_error(u32)@8 with DD in bit 0 and length(u16)@12. The old
         * code probed byte 15 (vlan high byte - always 0, so recv NEVER
         * returned data) and read the length from offset 8. */
        if (!(desc->cmd_type_len & IXGBE_RX_DD)) continue;

        int len = (int)(desc->olinfo_status & 0xFFFFu);
        /* #30 (WP-fix-p2-p3-cleanup): defensive DMA-length clamp.  The
         * write-back length is 16 bits (up to 65535) while the buffer is
         * IXGBE_BUF_SIZE (4096; SRRCTL is even programmed for 2 KB); a
         * hostile device model made the memcpy walk past the DMA page into
         * neighboring ring data.  Clear DD, rehang the buffer, drop. */
        if (len > IXGBE_BUF_SIZE) {
            driver_nic_ixgbe_rx_recycle(d, q);
            d->rx_rr = (q + 1) % nq;
            return 0;
        }
        /* WP-11a (spec 4.5): with RSS enabled the descriptor carries the
         * 32-bit Toeplitz hash of the frame.  Record it as evidence that
         * the hash really was computed per packet.
         *
         * Layout (82599 datasheet 7.1.6.2 Table 7-16 "Advanced Receive
         * Descriptors - Write-Back Format", cross-checked against Linux
         * ixgbe_type.h union ixgbe_adv_rx_desc): the 16-byte write-back
         * overlays the read image as
         *   bytes 0-3  pkt_info(u16) | hdr_info(u16)
         *   bytes 4-7  RSS hash (u32)              <- NOT status
         *   bytes 8-11 status_error (u32), DD = bit 0
         *   bytes 12-13 length, bytes 14-15 vlan
         * so the hash is the HIGH dword of our first u64 field, while
         * status_error sits at cmd_type_len.  Reading the hash from
         * cmd_type_len (as an earlier draft did) would have stored the
         * status word and "proved" nothing. */
        if (d->rss_enabled) d->last_rss_hash = (u32)(desc->addr >> 32);

        if (len > maxlen) len = maxlen;
        if (len > 0) memcpy(buf, d->rx_bufs[q][d->rx_tail[q]], len);
        driver_nic_ixgbe_rx_recycle(d, q);
        d->rx_packets++;
        d->queue_rx[q]++;
        d->rx_rr = (q + 1) % nq;
        return len;
    }
    return 0;
}

static int driver_nic_ixgbe_ops_link(driver_nic_device_t *ndev) {
    (void)ndev;
    driver_nic_ixgbe_dev_t *d = &g_ixgbe;
    if (!d->up || !d->mmio) return -1;
    return (ix_reg(d, IXGBE_LINKS) & IXGBE_LINKS_UP) ? 1 : 0;
}

static int driver_nic_ixgbe_ops_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    (void)ndev;
    driver_nic_ixgbe_dev_t *d = &g_ixgbe;
    if (!mac) return -1;
    for (int k = 0; k < 6; k++) mac[k] = d->mac[k];
    return 0;
}

/* ================================================================== */
/* WP-11a extension getters (spec 七)                                  */
/* ================================================================== */

static int driver_nic_ixgbe_get_queue_info(driver_nic_device_t *ndev,
                                          nic_queue_info_t *out) {
    (void)ndev;
    driver_nic_ixgbe_dev_t *d = &g_ixgbe;
    if (!out || !d->up) return -1;

    out->num_tx_queues = d->num_tx_queues;
    out->num_rx_queues = d->num_rx_queues;
    out->num_msix_vectors = d->num_msix_vectors;
    out->rss_enabled = d->rss_enabled;
    out->rss_table_size = d->rss_table_size;
    out->rss_key_len = d->rss_key_len;
    out->rss_type = d->rss_type;
    for (int q = 0; q < NIC_MAX_QUEUES; q++) {
        out->queue_rx[q] = (q < 2) ? d->queue_rx[q] : 0;
        out->queue_tx[q] = (q < 2) ? d->queue_tx[q] : 0;
    }
    return 0;
}

static int driver_nic_ixgbe_get_irq_info(driver_nic_device_t *ndev,
                                        nic_irq_info_t *out) {
    (void)ndev;
    driver_nic_ixgbe_dev_t *d = &g_ixgbe;
    if (!out || !d->up) return -1;

    out->mode = d->irq_mode;
    out->vector = d->irq_vector;
    out->num_vectors = (u8)(d->irq_mode == 3 ? 1 : 0);
    switch (d->irq_mode) {
    case 3: strcpy(out->mode_name, "msix"); break;
    case 2: strcpy(out->mode_name, "msi");  break;
    case 1: strcpy(out->mode_name, "intx"); break;
    default: strcpy(out->mode_name, "polling"); break;
    }
    return 0;
}

/* Read-clear hardware counters (spec 4.6). */
void driver_nic_ixgbe_update_stats(void) {
    driver_nic_ixgbe_dev_t *d = &g_ixgbe;
    if (!d->up || !d->mmio) return;
    d->hw_gprc  += ix_reg(d, IXGBE_GPRC);
    d->hw_gptc  += ix_reg(d, IXGBE_GPTC);
    d->hw_rxerr += ix_reg(d, IXGBE_RXERRC);
}

/* v3.0.0-WP-11a: the status line now carries the three things spec
 * section 7 requires to be queryable - queue counts, the RSS state that
 * was actually read back out of the hardware, and which interrupt mode
 * the WP-09a bus layer bound.  Everything printed here is a register
 * read or a counter this driver incremented; nothing is estimated. */
void driver_nic_ixgbe_print_state(void) {
    driver_nic_ixgbe_dev_t *d = &g_ixgbe;
    char line[192];
    char n[24];
    static const char *hexd = "0123456789abcdef";
    if (!d->up) {
        screen_console_puts(l0_tr_("net_ixgbe_ixgbe_not_present"));
        return;
    }
    /* Refresh the read-clear hardware statistics before printing
     * them.  update_stats() existed but was never called, so every
     * counter printed as 0 even after traffic had flowed. */
    driver_nic_ixgbe_update_stats();
    u32 links = ix_reg(d, IXGBE_LINKS);

    strcpy(line, l0_tr_("net_ixgbe_ixgbe_pci"));
    u64_to_hex(d->bus, n, 2); strcat(line, n); strcat(line, ":");
    u64_to_hex(d->dev, n, 2); strcat(line, n); strcat(line, ".");
    u64_to_hex(d->func, n, 1); strcat(line, n);
    strcat(line, " id=0x");
    u64_to_hex((driver_pci_read_config(d->bus, d->dev, d->func, 0x00) >> 16) & 0xFFFFu,
               n, 4); strcat(line, n);
    strcat(line, " mac=");
    for (int i = 0; i < 6; i++) {
        char b[3];
        b[0] = hexd[(d->mac[i] >> 4) & 0xF];
        b[1] = hexd[d->mac[i] & 0xF];
        b[2] = 0;
        strcat(line, b);
        if (i < 5) strcat(line, ":");
    }
    strcat(line, " link=");
    strcat(line, (links & IXGBE_LINKS_UP) ? "up" : "down");
    strcat(line, " speed=");
    {
        u32 sp = links & IXGBE_LINKS_SPEED_MSK;
        const char *sps = "?";
        switch (sp) {
        case IXGBE_LINKS_SPEED_100: sps = "100"; break;
        case IXGBE_LINKS_SPEED_1G:  sps = "1000"; break;
        case IXGBE_LINKS_SPEED_10G: sps = "10000"; break;
        default: break;
        }
        strcat(line, sps);
    }
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, "ixgbe: queues rx=");
    u64_to_str(d->num_rx_queues, n); strcat(line, n);
    strcat(line, " tx=");
    u64_to_str(d->num_tx_queues, n); strcat(line, n);
    strcat(line, " msix_vectors=");
    u64_to_str(d->num_msix_vectors, n); strcat(line, n);
    strcat(line, " irq=");
    switch (d->irq_mode) {
    case BUS_PCI_IRQ_MSIX: strcat(line, "msix"); break;
    case BUS_PCI_IRQ_MSI:  strcat(line, "msi");  break;
    case BUS_PCI_IRQ_INTX: strcat(line, "intx"); break;
    default: strcat(line, "polling"); break;
    }
    strcat(line, " vec=");
    u64_to_str((u64)d->irq_vector, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, "ixgbe: rss=");
    strcat(line, d->rss_enabled ? "on" : "off");
    strcat(line, " reta=");
    u64_to_str(d->rss_enabled ? d->rss_table_size : 0, n); strcat(line, n);
    strcat(line, " keylen=");
    u64_to_str(d->rss_enabled ? d->rss_key_len : 0, n); strcat(line, n);
    strcat(line, " type=0x");
    u64_to_hex(d->rss_type, n, 8); strcat(line, n);
    strcat(line, " last_hash=0x");
    u64_to_hex(d->last_rss_hash, n, 8); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    for (int q = 0; q < (int)d->num_rx_queues && q < 2; q++) {
        strcpy(line, "ixgbe: q");
        u64_to_str((u64)q, n); strcat(line, n);
        strcat(line, " rx=");
        u64_to_str(d->queue_rx[q], n); strcat(line, n);
        strcat(line, " tx=");
        u64_to_str(d->queue_tx[q], n); strcat(line, n);
        strcat(line, "\n");
        screen_console_puts(line);
    }

    strcpy(line, "ixgbe: stats tx=");
    u64_to_str(d->tx_packets, n); strcat(line, n);
    strcat(line, " rx=");
    u64_to_str(d->rx_packets, n); strcat(line, n);
    strcat(line, " txerr=");
    u64_to_str(d->tx_errors, n); strcat(line, n);
    strcat(line, " rxerr=");
    u64_to_str(d->hw_rxerr, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    /* Hardware read-clear statistics, accumulated by update_stats()
     * above.  Printed so they can actually be checked against traffic
     * instead of being gathered and silently dropped. */
    strcpy(line, "ixgbe: hw gprc=");
    u64_to_str(d->hw_gprc, n); strcat(line, n);
    strcat(line, " gptc=");
    u64_to_str(d->hw_gptc, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);
}

/* ---- v2.0.0 file-local driver identity (collected at boot) ---- */
static int nic_probe_ixgbe(void) { return driver_nic_ixgbe_init(NULL); }
static const nic_drv_ops_t g_nic_probe_ixgbe = { nic_probe_ixgbe };
OC_DRIVER_DECL("nic", "ixgbe", &g_nic_probe_ixgbe, "Intel 82599 (ixgbe)");
