/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10b
 * File: drivers/nic/driver_nic_e1000e.c
 * Purpose: Intel 8254x/82574 family NIC driver (e1000e) for the WP-10b
 *          nic framework.
 *
 * Hardware covered:
 *   8086:100E  82540EM  (QEMU "-device e1000")
 *   8086:100F  82545GM
 *   8086:10D3  82574L   (QEMU "-device e1000e")
 *   8086:10EA  82577LM  (laptops)
 *   8086:15B8  82583V   (desktops)
 *
 * Programming model (per the Intel 8254x / 82574 datasheets):
 *   - BAR0 MMIO register block; the core registers used here (CTRL,
 *     STATUS, RCTL, TCTL, the descriptor ring registers and RA[0]) share
 *     the same offsets across the whole family.
 *   - Legacy 16-byte TX/RX descriptors (the 82574 keeps full legacy
 *     descriptor compatibility; RCTL.DTYP stays 00 for legacy RX).
 *   - Polling mode: interrupts are masked, net.c polls driver_nic_recv().
 *   - DMA buffers come from the identity-mapped PMM region.
 */
#include "core_mm_vmm.h"
#include "drv_net_api.h"
#include "drv_net_api.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_pmm.h"
#include "drv_time_tsc.h"   /* B-vmx1: paced + bounded EEPROM read wait */

#include <stdint.h>
#include "drv_framework.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

/* ---- MMIO accessors (file-local, same pattern as nvme.c) ---- */
static inline u32 mmio_read32(volatile void *p) {
    return *(volatile u32 *)p;
}
static inline void mmio_write32(volatile void *p, u32 v) {
    *(volatile u32 *)p = v;
}

/* ---- Register offsets (8254x/82574 common layout) ---- */
#define E1000E_CTRL    0x0000
#define E1000E_STATUS  0x0008
#define E1000E_EERD    0x0014
#define E1000E_IMC     0x00D8
#define E1000E_RCTL    0x0100
#define E1000E_TIPG    0x0410
#define E1000E_TCTL    0x0400
#define E1000E_RDBAL   0x2800
#define E1000E_RDBAH   0x2804
#define E1000E_RDLEN   0x2808
#define E1000E_RDH     0x2810
#define E1000E_RDT     0x2818
#define E1000E_TDBAL   0x3800
#define E1000E_TDBAH   0x3804
#define E1000E_TDLEN   0x3808
#define E1000E_TDH     0x3810
#define E1000E_TDT     0x3818
#define E1000E_RA      0x5400

/* CTRL bits */
#define E1000E_CTRL_FD      (1u << 0)
#define E1000E_CTRL_ASDE    (1u << 5)
#define E1000E_CTRL_SLU     (1u << 6)
/* STATUS bits: bit1 LU (link up), bits 8-9 speed (10=100M, 11=1G) */
#define E1000E_STATUS_LU    (1u << 1)

/* RCTL bits */
#define E1000E_RCTL_EN      0x00000002u
#define E1000E_RCTL_UPE     0x00000008u
#define E1000E_RCTL_MPE     0x00000010u
#define E1000E_RCTL_BAM     0x00008000u
#define E1000E_RCTL_SECRC   0x04000000u

/* TCTL bits */
#define E1000E_TCTL_EN      (1u << 1)
#define E1000E_TCTL_PSP     (1u << 3)

/* Legacy descriptor (identical 16-byte layout across the family). */
typedef struct {
    u64 addr;
    u16 length;
    union {
        u16 csum;
        struct {
            u8 cso;
            u8 cmd;
        };
    };
    u8  status;
    u8  errors;
    u16 special;
} __attribute__((packed)) driver_nic_e1000e_desc_t;

#define E1000E_NUM_DESC  32
#define E1000E_BUF_SIZE  2048

/* TX cmd bits: EOP=0x08 | IFCS=0x02 | RS=0x01 */
#define E1000E_TX_CMD    0x0B
/* RX status DD bit */
#define E1000E_RX_DD     0x01
/* TX status DD bit */
#define E1000E_TX_DD     0x01

typedef struct {
    volatile u32 *mmio;
    volatile driver_nic_e1000e_desc_t *rx_descs;
    volatile driver_nic_e1000e_desc_t *tx_descs;
    u8 *rx_bufs[E1000E_NUM_DESC];
    u8 *tx_bufs[E1000E_NUM_DESC];
    int rx_tail;
    int tx_tail;
    u8  bus, dev, func;
    int up;
    u64 tx_packets, rx_packets;
    u64 tx_errors;   /* BUG-0328: failed sends (timeout / EC / LC) */
} driver_nic_e1000e_dev_t;

static driver_nic_e1000e_dev_t g_e1000e;

/* Vendor/device IDs covered by this driver: the PCIe e1000e family
 * (82574L/82577LM/82583V) exactly as the WP-10b spec lists them.  The
 * older 82540EM (8086:100E) / 82545GM (8086:100F) parts stay with the
 * legacy built-in e1000 path in net.c (WP-06), which keeps QEMU's
 * default NIC and the 18/18 regression on the proven code path. */
static const u16 driver_nic_e1000e_ids[] = { 0x10D3, 0x10EA, 0x15B8 };

/* DMA allocation from the identity-mapped region (same pattern as
 * net.c: PMM pages, sub-allocated for small buffers). */
static u8 *driver_nic_e1000e_dma_page = NULL;
static int driver_nic_e1000e_dma_off = 0;

static void *driver_nic_e1000e_dma_alloc(int size) {
    if (size > (int)PMM_PAGE_SIZE) return (void *)mem_pmm_alloc_frame();
    if (driver_nic_e1000e_dma_page == NULL ||
        driver_nic_e1000e_dma_off + size > (int)PMM_PAGE_SIZE) {
        driver_nic_e1000e_dma_page = (u8 *)(uintptr_t)mem_pmm_alloc_frame();
        if (driver_nic_e1000e_dma_page == NULL) return NULL;
        driver_nic_e1000e_dma_off = 0;
    }
    driver_nic_e1000e_dma_off = (driver_nic_e1000e_dma_off + 15) & ~15;
    void *p = driver_nic_e1000e_dma_page + driver_nic_e1000e_dma_off;
    driver_nic_e1000e_dma_off += size;
    return p;
}

/* Read the station address: RA[0] first, EEPROM (EERD) as fallback. */
u8 g_e1000e_mac[6];

static void driver_nic_e1000e_read_mac(driver_nic_e1000e_dev_t *d) {
    u32 mac_low = mmio_read32((volatile void *)((u8 *)d->mmio + E1000E_RA));
    u32 mac_high = mmio_read32((volatile void *)((u8 *)d->mmio + E1000E_RA + 4));
    u8 mac[6];
    mac[0] = mac_low & 0xFF;
    mac[1] = (mac_low >> 8) & 0xFF;
    mac[2] = (mac_low >> 16) & 0xFF;
    mac[3] = (mac_low >> 24) & 0xFF;
    mac[4] = mac_high & 0xFF;
    mac[5] = (mac_high >> 8) & 0xFF;

    if (mac[0] == 0 && mac[1] == 0 && mac[2] == 0) {
        for (int word = 0; word < 3; word++) {
            mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_EERD),
                         1u | ((u32)word << 8) | (1u << 4));
            u32 val = 0;
            /* B-vmx1 (WP-severe-fix-and-closure): paced + wall-clock
             * bounded EEPROM read.  The raw 100000-iteration MMIO loop
             * is a VM-exit storm under VMware (MMIO exits like port
             * I/O); the e1000 family is the DEFAULT VMware NIC, so
             * this ran on every boot whenever RA[] read back zero.
             * 10 ms wall-clock is orders above a real EEPROM read. */
            u64 hz = 0;
            (void)driver_tsc_calibrated(&hz, (const char **)0);
            u64 budget = hz ? hz / 100ull : 0;          /* 10 ms */
            u64 t0 = driver_tsc_read();
            for (int t = 0; t < 100000; t++) {
                val = mmio_read32((volatile void *)((u8 *)d->mmio + E1000E_EERD));
                if (val & (1u << 9)) break;   /* DONE */
                driver_tsc_pause_us(50);
                if (budget && driver_tsc_read() - t0 > budget) break;
            }
            u16 data = (u16)((val >> 16) & 0xFFFF);
            if (word == 0)      { mac[0] = data & 0xFF; mac[1] = (data >> 8) & 0xFF; }
            else if (word == 1) { mac[2] = data & 0xFF; mac[3] = (data >> 8) & 0xFF; }
            else                { mac[4] = data & 0xFF; mac[5] = (data >> 8) & 0xFF; }
        }
    }
    for (int k = 0; k < 6; k++) g_e1000e_mac[k] = mac[k];
}

static int driver_nic_e1000e_ops_send(driver_nic_device_t *dev, const void *buf, int len);
static int driver_nic_e1000e_ops_recv(driver_nic_device_t *dev, void *buf, int maxlen);
static int driver_nic_e1000e_ops_link(driver_nic_device_t *dev);
static int driver_nic_e1000e_ops_mac(driver_nic_device_t *dev, u8 mac[6]);

static const driver_nic_ops_t driver_nic_e1000e_nic_ops = {
    .send        = driver_nic_e1000e_ops_send,
    .recv        = driver_nic_e1000e_ops_recv,
    .link_status = driver_nic_e1000e_ops_link,
    .get_mac     = driver_nic_e1000e_ops_mac,
};

static void driver_nic_e1000e_pci_enable(driver_nic_e1000e_dev_t *d) {
    u32 cs = driver_pci_read_config(d->bus, d->dev, d->func, 0x04);
    cs = (cs & 0xFFFF0000) | 0x0107;   /* IO | MEM | BM | SERR# */
    driver_pci_write_config(d->bus, d->dev, d->func, 0x04, cs);
}

static int driver_nic_e1000e_setup(driver_nic_e1000e_dev_t *d, u8 bus, u8 dev, u8 func) {
    memset(d, 0, sizeof(*d));
    d->bus = bus; d->dev = dev; d->func = func;

    u32 bar0 = driver_pci_read_bar(bus, dev, func, 0);
    if (bar0 == 0) return -1;
    /* BUG-0332 (A8-14): driver_pci_read_bar strips the space-type bits, so
     * the old bar0==0 check alone could not tell MMIO from an I/O BAR -
     * an I/O base would be mapped and used as MMIO. Read the raw config
     * dword and refuse I/O-space BAR0 outright. */
    if (driver_pci_read_config(bus, dev, func, 0x10) & 0x1) return -1;

    driver_nic_e1000e_pci_enable(d);

    /* K-11/lapic-and-iso9660-fix: the BAR is a physical MMIO window and is
     * NOT necessarily mapped. Measured failure without this check:
     *     #PF cr2=0xFEB85400 error_code=0x0  inside net_init
     * because the kernel dereferenced the e1000 register file through an
     * identity mapping that did not exist for that page - the same class of
     * latent assumption that produced K-11 on the LAPIC window. Map every
     * page the register file occupies before the first access. */
    {
        extern int mem_vmm_map_page(u64, u64, u64, u64);
        extern u64 mem_vmm_kernel_as(void);
        u64 base_page = (u64)bar0 & ~0xFFFULL;
        u64 end_page  = ((u64)bar0 + 0x20000ULL) & ~0xFFFULL;   /* e1000 MMIO is 128 KiB */
        u64 pg;
        for (pg = base_page; pg < end_page; pg += 0x1000ULL) {
            (void)mem_vmm_map_page(mem_vmm_kernel_as(), pg, pg,
                                   VMM_FLAG_PRESENT | VMM_FLAG_WRITE);
        }
    }
    d->mmio = (volatile u32 *)(uintptr_t)bar0;

    driver_nic_e1000e_read_mac(d);

    /* CTRL: full duplex + auto speed + set link up (no soft reset: it
     * would clear the PCI command register, same lesson as net.c). */
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_CTRL),
                 E1000E_CTRL_FD | E1000E_CTRL_ASDE | E1000E_CTRL_SLU);

    /* Polling driver: mask all interrupts. */
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_IMC), 0xFFFFFFFFu);

    /* ---- RX ring ---- */
    d->rx_descs = (volatile driver_nic_e1000e_desc_t *)(uintptr_t)mem_pmm_alloc_frame();
    if (!d->rx_descs) return -1;
    memset((void *)d->rx_descs, 0, PMM_PAGE_SIZE);
    for (int i = 0; i < E1000E_NUM_DESC; i++) {
        d->rx_bufs[i] = (u8 *)driver_nic_e1000e_dma_alloc(E1000E_BUF_SIZE);
        if (!d->rx_bufs[i]) return -1;
        d->rx_descs[i].addr = (u64)(uintptr_t)d->rx_bufs[i];
        d->rx_descs[i].status = 0;
    }
    d->rx_tail = 0;

    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RCTL), 0);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDBAL),
                 (u32)(uintptr_t)d->rx_descs);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDBAH), 0);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDLEN),
                 (u32)(sizeof(driver_nic_e1000e_desc_t) * E1000E_NUM_DESC));
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDH), 0);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDT),
                 E1000E_NUM_DESC - 1);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RCTL),
                 E1000E_RCTL_EN | E1000E_RCTL_UPE | E1000E_RCTL_MPE |
                 E1000E_RCTL_BAM | E1000E_RCTL_SECRC);

    /* ---- TX ring ---- */
    d->tx_descs = (volatile driver_nic_e1000e_desc_t *)(uintptr_t)mem_pmm_alloc_frame();
    if (!d->tx_descs) return -1;
    memset((void *)d->tx_descs, 0, PMM_PAGE_SIZE);
    for (int i = 0; i < E1000E_NUM_DESC; i++) {
        d->tx_bufs[i] = (u8 *)driver_nic_e1000e_dma_alloc(E1000E_BUF_SIZE);
        if (!d->tx_bufs[i]) return -1;
    }
    d->tx_tail = 0;

    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TCTL), 0);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TDBAL),
                 (u32)(uintptr_t)d->tx_descs);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TDBAH), 0);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TDLEN),
                 (u32)(sizeof(driver_nic_e1000e_desc_t) * E1000E_NUM_DESC));
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TDH), 0);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TDT), 0);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TIPG), 0x0060200Au);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TCTL),
                 E1000E_TCTL_EN | E1000E_TCTL_PSP |
                 (0x0Fu << 4) | (0x3Fu << 12));

    /* Bus master last (QEMU e1000/e1000e models cache the PCI command
     * register; same lesson as net.c). */
    driver_nic_e1000e_pci_enable(d);

    d->up = 1;
    return 0;
}

int driver_nic_e1000e_init(driver_pci_dev_t *pdev) {
    if (g_e1000e.up) return 0;   /* already initialised */

    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
        u16 vid = (u16)(ids & 0xFFFF);
        u16 did = (u16)(ids >> 16);
        int known = (vid == 0x8086);
        if (known) {
            known = 0;
            for (unsigned i = 0; i < sizeof(driver_nic_e1000e_ids) / sizeof(driver_nic_e1000e_ids[0]); i++)
                if (did == driver_nic_e1000e_ids[i]) { known = 1; break; }
        }
        if (!known) return -1;
    } else {
        int found = 0;
        for (unsigned i = 0; i < sizeof(driver_nic_e1000e_ids) / sizeof(driver_nic_e1000e_ids[0]) && !found; i++) {
            if (driver_pci_find_device(0x8086, driver_nic_e1000e_ids[i], &bus, &dev, &func) == 0)
                found = 1;
        }
        if (!found) return -1;
    }

    if (driver_nic_e1000e_setup(&g_e1000e, bus, dev, func) != 0) {
        screen_console_puts(l0_tr_("net_e1000e_ee_init_failed"));
        return -1;
    }

    driver_nic_device_t nd;
    memset(&nd, 0, sizeof(nd));
    strcpy(nd.name, "e1000e");
    nd.type = NIC_TYPE_E1000E;
    for (int k = 0; k < 6; k++) nd.mac[k] = g_e1000e_mac[k];
    nd.bus = bus; nd.dev = dev; nd.func = func;
    nd.vendor_id = 0x8086;
    /* Re-read the device id for the registry record. */
    u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
    nd.device_id = (u16)(ids >> 16);
    nd.priv = &g_e1000e;
    int idx = nic_dev_add(&nd, &driver_nic_e1000e_nic_ops);

    char line[96];
    char n[24];
    strcpy(line, "e1000e: 8254x/82574 at ");
    u64_to_hex(bus, n, 2);  strcat(line, n); strcat(line, ":");
    u64_to_hex(dev, n, 2);  strcat(line, n); strcat(line, ".");
    u64_to_hex(func, n, 1); strcat(line, n);
    strcat(line, " mac=");
    for (int k = 0; k < 6; k++) {
        u64_to_hex(g_e1000e_mac[k], n, 2); strcat(line, n);
        if (k < 5) strcat(line, ":");
    }
    if (idx >= 0) { strcat(line, " [registered]\n"); }
    else          { strcat(line, l0_tr_("net_e1000e_registry_full")); }
    screen_console_puts(line);
    return idx >= 0 ? 0 : -1;
}

static int driver_nic_e1000e_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    driver_nic_e1000e_dev_t *d = &g_e1000e;
    if (!d->up || len <= 0 || len > E1000E_BUF_SIZE) return -1;

    int slot = d->tx_tail;
    memcpy(d->tx_bufs[slot], buf, len);
    d->tx_descs[slot].addr   = (u64)(uintptr_t)d->tx_bufs[slot];
    d->tx_descs[slot].length = (u16)len;
    d->tx_descs[slot].cso    = 0;
    d->tx_descs[slot].cmd    = E1000E_TX_CMD;
    d->tx_descs[slot].status = 0;
    d->tx_descs[slot].errors = 0;
    d->tx_descs[slot].special = 0;

    d->tx_tail = (d->tx_tail + 1) % E1000E_NUM_DESC;
    __asm__ volatile("sfence" ::: "memory");
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TDT),
                 (u32)d->tx_tail);

    /* Wait for the DD status bit (bounded).
     * BUG-0328 (A8-10): the wait result used to be ignored - a timeout
     * (link down / device hung) still returned len and counted the frame,
     * and TX error bits (EC/LC) were never looked at. Both now fail the
     * send honestly. */
    int ok = 0;
    for (int t = 0; t < 1000000; t++) {
        if (d->tx_descs[slot].status & E1000E_TX_DD) { ok = 1; break; }
    }
    if (!ok || (d->tx_descs[slot].status & 0x06)) {
        /* 0x06 = EC (excess collisions) | LC (late collision) */
        d->tx_errors++;
        return -1;
    }
    d->tx_packets++;
    return len;
}

static int driver_nic_e1000e_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    driver_nic_e1000e_dev_t *d = &g_e1000e;
    if (!d->up) return -1;

    u8 st = d->rx_descs[d->rx_tail].status;
    if (!(st & E1000E_RX_DD)) return 0;
    /* BUG-0335 (A8-17): drop frames the device flagged as bad (CRC /
     * symbol / sequence / carrier errors - Linux's
     * E1000_RXD_ERR_FRAME_ERR_MASK = 0x17) instead of handing corrupt
     * data to the protocol stack. The descriptor is recycled exactly
     * like a good frame. */
    if (d->rx_descs[d->rx_tail].errors & 0x17) {
        d->rx_descs[d->rx_tail].status = 0;
        d->rx_descs[d->rx_tail].addr =
            (u64)(uintptr_t)d->rx_bufs[d->rx_tail];
        d->rx_descs[d->rx_tail].length = 0;
        d->rx_descs[d->rx_tail].errors = 0;
        d->rx_tail = (d->rx_tail + 1) % E1000E_NUM_DESC;
        u32 rdt = (u32)((d->rx_tail + E1000E_NUM_DESC - 1) % E1000E_NUM_DESC);
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDT), rdt);
        return 0;
    }

    int len = d->rx_descs[d->rx_tail].length;
    /* #30 (WP-fix-p2-p3-cleanup): defensive DMA-length clamp.  The
     * write-back length is a bare u16 (up to 65535) while the buffer
     * is E1000E_BUF_SIZE (2048); a misprogrammed RCTL or hostile
     * device model made the memcpy read past the DMA page.  Rehang the
     * descriptor and drop. */
    if (len > E1000E_BUF_SIZE) {
        d->rx_descs[d->rx_tail].status = 0;
        d->rx_descs[d->rx_tail].addr =
            (u64)(uintptr_t)d->rx_bufs[d->rx_tail];
        d->rx_descs[d->rx_tail].length = 0;
        d->rx_descs[d->rx_tail].errors = 0;
        d->rx_tail = (d->rx_tail + 1) % E1000E_NUM_DESC;
        u32 rdt = (u32)((d->rx_tail + E1000E_NUM_DESC - 1) % E1000E_NUM_DESC);
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDT), rdt);
        return 0;
    }
    if (len > maxlen) len = maxlen;
    if (len > 0) memcpy(buf, d->rx_bufs[d->rx_tail], len);

    d->rx_descs[d->rx_tail].status = 0;
    d->rx_descs[d->rx_tail].addr =
        (u64)(uintptr_t)d->rx_bufs[d->rx_tail];
    d->rx_descs[d->rx_tail].length = 0;
    d->rx_descs[d->rx_tail].errors = 0;
    d->rx_tail = (d->rx_tail + 1) % E1000E_NUM_DESC;
    /* RDT points at the last available descriptor (QEMU ring-full rule,
     * same as the legacy e1000 path in net.c). */
    u32 rdt = (u32)((d->rx_tail + E1000E_NUM_DESC - 1) % E1000E_NUM_DESC);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDT), rdt);
    d->rx_packets++;
    return len;
}

static int driver_nic_e1000e_ops_link(driver_nic_device_t *ndev) {
    (void)ndev;
    driver_nic_e1000e_dev_t *d = &g_e1000e;
    if (!d->up || !d->mmio) return -1;
    u32 st = mmio_read32((volatile void *)((u8 *)d->mmio + E1000E_STATUS));
    return (st & E1000E_STATUS_LU) ? 1 : 0;
}

static int driver_nic_e1000e_ops_mac(driver_nic_device_t *ndev, u8 mac[6]) {
    (void)ndev;
    if (!mac) return -1;
    for (int k = 0; k < 6; k++) mac[k] = g_e1000e_mac[k];
    return 0;
}

void driver_nic_e1000e_print_state(void) {
    driver_nic_e1000e_dev_t *d = &g_e1000e;
    char line[128];
    char n[24];
    if (!d->up) {
        screen_console_puts(l0_tr_("net_e1000e_ee_not_present"));
        return;
    }
    u32 st = mmio_read32((volatile void *)((u8 *)d->mmio + E1000E_STATUS));
    strcpy(line, "e1000e: pci=");
    u64_to_hex(d->bus, n, 2); strcat(line, n); strcat(line, ":");
    u64_to_hex(d->dev, n, 2); strcat(line, n); strcat(line, ".");
    u64_to_hex(d->func, n, 1); strcat(line, n);
    strcat(line, " status=0x");
    u64_to_hex(st, n, 8); strcat(line, n);
    strcat(line, " link=");
    strcat(line, (st & E1000E_STATUS_LU) ? "up" : "down");
    strcat(line, " tx=");
    u64_to_str(d->tx_packets, n); strcat(line, n);
    strcat(line, " rx=");
    u64_to_str(d->rx_packets, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);
}

/* WP-10-chinese_support-fix2: S3 resume replay. The platform reset
 * wiped the device's register state, but the descriptor rings and RX
 * buffers live in RAM and survived. Re-program the device registers
 * against the EXISTING rings (no re-allocation, no re-probe) so the
 * resumed system keeps the same NIC with the same MAC. */
void driver_nic_e1000e_resume(void) {
    if (!g_e1000e.up) return;   /* no NIC was up before the sleep */
    volatile u32 *mmio = g_e1000e.mmio;
    if (!mmio) return;

    /* The S3 platform reset can clear the device's config space
     * including BAR0 itself - rewrite the MMIO base from the value the
     * boot probe read (writing back the same value is harmless when
     * the firmware already restored it), then enable the command
     * register. */
    driver_pci_write_config(g_e1000e.bus, g_e1000e.dev, g_e1000e.func,
                            0x10, (u32)(uintptr_t)mmio);
    driver_nic_e1000e_pci_enable(&g_e1000e);

    /* CTRL: full duplex + auto speed + link up (no soft reset: it
     * would clear the PCI command register, same lesson as net.c). */
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_CTRL),
                 E1000E_CTRL_FD | E1000E_CTRL_ASDE | E1000E_CTRL_SLU);

    /* Polling driver: mask all interrupts. */
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_IMC), 0xFFFFFFFFu);

    /* RX ring: same descriptor array as before the sleep, but reset
     * BOTH sides to a clean state - the device restarts at RDH=0 while
     * the driver-side rx_tail kept its pre-sleep value, and stale
     * descriptor status bytes would make net_poll silently drop the
     * first packets. */
    memset((void *)g_e1000e.rx_descs, 0, PMM_PAGE_SIZE);
    for (int i = 0; i < E1000E_NUM_DESC; i++)
        g_e1000e.rx_descs[i].addr = (u64)(uintptr_t)g_e1000e.rx_bufs[i];
    g_e1000e.rx_tail = 0;
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_RCTL), 0);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_RDBAL),
                 (u32)(uintptr_t)g_e1000e.rx_descs);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_RDBAH), 0);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_RDLEN),
                 (u32)(sizeof(driver_nic_e1000e_desc_t) * E1000E_NUM_DESC));
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_RDH), 0);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_RDT),
                 E1000E_NUM_DESC - 1);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_RCTL),
                 E1000E_RCTL_EN | E1000E_RCTL_UPE | E1000E_RCTL_MPE |
                 E1000E_RCTL_BAM | E1000E_RCTL_SECRC);

    /* TX ring: same descriptor array as before the sleep. */
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_TCTL), 0);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_TDBAL),
                 (u32)(uintptr_t)g_e1000e.tx_descs);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_TDBAH), 0);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_TDLEN),
                 (u32)(sizeof(driver_nic_e1000e_desc_t) * E1000E_NUM_DESC));
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_TDH), 0);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_TDT),
                 (u32)(g_e1000e.tx_tail < 0 ? 0 : g_e1000e.tx_tail));
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_TIPG), 0x0060200Au);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_TCTL),
                 E1000E_TCTL_EN | E1000E_TCTL_PSP |
                 (0x0Fu << 4) | (0x3Fu << 12));

    /* Bus master last (QEMU e1000/e1000e models cache the PCI command
     * register; same lesson as net.c). */
    driver_nic_e1000e_pci_enable(&g_e1000e);

}

/* ---- v2.0.0 file-local driver identity (collected at boot) ---- */
static int nic_probe_e1000e(void) { return driver_nic_e1000e_init(NULL); }
static const nic_drv_ops_t g_nic_probe_e1000e = { nic_probe_e1000e };
OC_DRIVER_DECL("nic", "e1000e", &g_nic_probe_e1000e, "Intel 82574 E1000E");
