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
#include "drv_net_api.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_pmm.h"

#include <stdint.h>
#include "drv_framework.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

static inline u32 mmio_read32(volatile void *p) { return *(volatile u32 *)p; }
static inline void mmio_write32(volatile void *p, u32 v) { *(volatile u32 *)p = v; }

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
#define IXGBE_EIMC     0x00888  /* interrupt mask clear (was IMC 0x00898) */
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
    volatile driver_nic_ixgbe_desc_t *rx_descs;
    volatile driver_nic_ixgbe_desc_t *tx_descs;
    u8 *rx_bufs[IXGBE_NUM_DESC];
    u8 *tx_bufs[IXGBE_NUM_DESC];
    int rx_tail;
    int tx_tail;
    u8  bus, dev, func;
    int up;
    u8  mac[6];
    u64 tx_packets, rx_packets;
    u64 tx_errors;        /* BUG-0126: TX completion timeouts */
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

    /* Polling mode. */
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

    /* Descriptor rings + buffers (queue 0). */
    d->rx_descs = (volatile driver_nic_ixgbe_desc_t *)(uintptr_t)mem_pmm_alloc_frame();
    if (!d->rx_descs) return -1;
    memset((void *)d->rx_descs, 0, PMM_PAGE_SIZE);
    d->tx_descs = (volatile driver_nic_ixgbe_desc_t *)(uintptr_t)mem_pmm_alloc_frame();
    if (!d->tx_descs) return -1;
    memset((void *)d->tx_descs, 0, PMM_PAGE_SIZE);
    for (int i = 0; i < IXGBE_NUM_DESC; i++) {
        d->rx_bufs[i] = (u8 *)driver_nic_ixgbe_dma_alloc(IXGBE_BUF_SIZE);
        d->tx_bufs[i] = (u8 *)driver_nic_ixgbe_dma_alloc(IXGBE_BUF_SIZE);
        if (!d->rx_bufs[i] || !d->tx_bufs[i]) return -1;
        d->rx_descs[i].addr = (u64)(uintptr_t)d->rx_bufs[i];
    }
    d->rx_tail = 0;
    d->tx_tail = 0;

    /* RX queue 0. */
    {
        u32 base = IXGBE_RXQ_BASE(0);
        ix_wreg(d, base + IXGBE_Q_DBAL, (u32)(uintptr_t)d->rx_descs);
        ix_wreg(d, base + IXGBE_Q_DBAH, 0);
        ix_wreg(d, base + IXGBE_Q_DLEN,
                (u32)(sizeof(driver_nic_ixgbe_desc_t) * IXGBE_NUM_DESC));
        ix_wreg(d, base + IXGBE_Q_DH, 0);
        ix_wreg(d, base + IXGBE_Q_DT, 0);
        /* RXDCTL: enable (bit25), WTHRESH 1 (bits 16-24 = 1). */
        ix_wreg(d, base + IXGBE_Q_DCTL, (1u << 25) | (1u << 16));
    }
    /* TX queue 0. */
    {
        u32 base = IXGBE_TXQ_BASE(0);
        ix_wreg(d, base + IXGBE_Q_DBAL, (u32)(uintptr_t)d->tx_descs);
        ix_wreg(d, base + IXGBE_Q_DBAH, 0);
        ix_wreg(d, base + IXGBE_Q_DLEN,
                (u32)(sizeof(driver_nic_ixgbe_desc_t) * IXGBE_NUM_DESC));
        ix_wreg(d, base + IXGBE_Q_DH, 0);
        ix_wreg(d, base + IXGBE_Q_DT, 0);
        /* TXDCTL: enable + HWTHRESH 0. */
        ix_wreg(d, base + IXGBE_Q_DCTL, (1u << 25));
    }

    /* Global datapath enables (BUG-0331 encodings). */
    ix_wreg(d, IXGBE_HLREG0,
            (1u << 0) |          /* TXCRCEN  (HLREG0 bit 0) */
            (1u << 1));          /* RXCRCSTRP (HLREG0 bit 1, was bit 15) */
    /* FCTRL was never programmed: accept multicast + broadcast (ARP/DHCP
     * replies) instead of relying on the reset default. */
    ix_wreg(d, IXGBE_FCTRL, IXGBE_FCTRL_MPE | IXGBE_FCTRL_BAM);
    /* SRRCTL queue 0: advanced one-buffer descriptors, 2 KiB packet
     * buffers (was never programmed - the RX buffer size stayed at the
     * reset default). */
    ix_wreg(d, IXGBE_SRRCTL(0),
            IXGBE_SRRCTL_DESCTYPE_ADV_ONEBUF | IXGBE_SRRCTL_BSIZEPKT_2KB);
    ix_wreg(d, IXGBE_RXCTRL, 1u);   /* RXEN */

    driver_nic_ixgbe_pci_enable(d);
    d->up = 1;
    return 0;
}

static int driver_nic_ixgbe_ops_send(driver_nic_device_t *ndev, const void *buf, int len);
static int driver_nic_ixgbe_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen);
static int driver_nic_ixgbe_ops_link(driver_nic_device_t *ndev);
static int driver_nic_ixgbe_ops_mac(driver_nic_device_t *ndev, u8 mac[6]);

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

    int slot = d->tx_tail;
    memcpy(d->tx_bufs[slot], buf, len);
    d->tx_descs[slot].addr = (u64)(uintptr_t)d->tx_bufs[slot];
    /* BUG-0126 FIX (A8-5): flags + length belong in cmd_type_len (offset
     * 8); olinfo_status carries PAYLEN (bits 31:14) = the frame length
     * for a non-LSO frame. The old code wrote the flag bits into
     * PAYLEN's field, telling the chip to DMA ~232 KB from a 4 KB
     * buffer (out-of-bounds read + garbage frames). */
    d->tx_descs[slot].cmd_type_len = (u32)len | IXGBE_TXD_EOP | IXGBE_TXD_IFCS |
                                     IXGBE_TXD_RS | IXGBE_TXD_DEXT;
    d->tx_descs[slot].olinfo_status = ((u32)len << 14);
    __asm__ volatile("sfence" ::: "memory");
    d->tx_tail = (d->tx_tail + 1) % IXGBE_NUM_DESC;
    ix_wreg(d, IXGBE_TXQ_BASE(0) + IXGBE_Q_DT, (u32)d->tx_tail);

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
        if (d->tx_descs[slot].olinfo_status & IXGBE_TXD_STAT_DD) { ok = 1; break; }
    }
    if (!ok) {
        d->tx_errors++;
        return -1;
    }
    d->tx_packets++;
    return len;
}

static int driver_nic_ixgbe_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    driver_nic_ixgbe_dev_t *d = &g_ixgbe;
    if (!d->up) return -1;

    /* BUG-0126 FIX (A8-5): RX write-back layout is
     * status_error(u32)@8 with DD in bit 0 and length(u16)@12. The old
     * code probed byte 15 (vlan high byte - always 0, so recv NEVER
     * returned data) and read the length from offset 8. */
    if (!(d->rx_descs[d->rx_tail].cmd_type_len & IXGBE_RX_DD)) return 0;

    int len = (int)(d->rx_descs[d->rx_tail].olinfo_status & 0xFFFFu);
    /* #30 (WP-fix-p2-p3-cleanup): defensive DMA-length clamp.  The
     * write-back length is 16 bits (up to 65535) while the buffer is
     * IXGBE_BUF_SIZE (4096; SRRCTL is even programmed for 2 KB); a
     * hostile device model made the memcpy walk past the DMA page into
     * neighboring ring data.  Clear DD, rehang the buffer, drop. */
    if (len > IXGBE_BUF_SIZE) {
        d->rx_descs[d->rx_tail].cmd_type_len = 0;   /* clear DD */
        d->rx_descs[d->rx_tail].olinfo_status = 0;
        d->rx_descs[d->rx_tail].addr = (u64)(uintptr_t)d->rx_bufs[d->rx_tail];
        __asm__ volatile("sfence" ::: "memory");
        d->rx_tail = (d->rx_tail + 1) % IXGBE_NUM_DESC;
        u32 rdt = (u32)((d->rx_tail + IXGBE_NUM_DESC - 1) % IXGBE_NUM_DESC);
        ix_wreg(d, IXGBE_RXQ_BASE(0) + IXGBE_Q_DT, rdt);
        return 0;
    }
    if (len > maxlen) len = maxlen;
    if (len > 0) memcpy(buf, d->rx_bufs[d->rx_tail], len);

    d->rx_descs[d->rx_tail].cmd_type_len = 0;   /* clear DD */
    d->rx_descs[d->rx_tail].olinfo_status = 0;
    d->rx_descs[d->rx_tail].addr = (u64)(uintptr_t)d->rx_bufs[d->rx_tail];
    __asm__ volatile("sfence" ::: "memory");
    d->rx_tail = (d->rx_tail + 1) % IXGBE_NUM_DESC;
    u32 rdt = (u32)((d->rx_tail + IXGBE_NUM_DESC - 1) % IXGBE_NUM_DESC);
    ix_wreg(d, IXGBE_RXQ_BASE(0) + IXGBE_Q_DT, rdt);
    d->rx_packets++;
    return len;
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

void driver_nic_ixgbe_print_state(void) {
    driver_nic_ixgbe_dev_t *d = &g_ixgbe;
    char line[128];
    char n[24];
    if (!d->up) {
        screen_console_puts(l0_tr_("net_ixgbe_ixgbe_not_present"));
        return;
    }
    strcpy(line, l0_tr_("net_ixgbe_ixgbe_pci"));
    u64_to_hex(d->bus, n, 2); strcat(line, n); strcat(line, ":");
    u64_to_hex(d->dev, n, 2); strcat(line, n); strcat(line, ".");
    u64_to_hex(d->func, n, 1); strcat(line, n);
    strcat(line, " link=");
    strcat(line, (ix_reg(d, IXGBE_LINKS) & IXGBE_LINKS_UP) ? "up" : "down");
    strcat(line, " tx=");
    u64_to_str(d->tx_packets, n); strcat(line, n);
    strcat(line, " txerr=");
    u64_to_str(d->tx_errors, n); strcat(line, n);
    strcat(line, " rx=");
    u64_to_str(d->rx_packets, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);
}

/* ---- v2.0.0 file-local driver identity (collected at boot) ---- */
static int nic_probe_ixgbe(void) { return driver_nic_ixgbe_init(NULL); }
static const nic_drv_ops_t g_nic_probe_ixgbe = { nic_probe_ixgbe };
OC_DRIVER_DECL("nic", "ixgbe", &g_nic_probe_ixgbe, "Intel 82599 (ixgbe)");
