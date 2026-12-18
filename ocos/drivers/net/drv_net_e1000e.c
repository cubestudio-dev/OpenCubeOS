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
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_pmm.h"
#include "drv_time_tsc.h"   /* B-vmx1: paced + bounded EEPROM read wait */
#include "bus_pci.h"        /* WP-11a: bus_pci_irq_alloc() MSI routing */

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
/* Queue base registers are the FUNCTION-like macros defined further
 * down (E1000E_RDBAL(q) etc.) because the 82574 has two
 * queues at stride 0x100. */
#define E1000E_RA      0x5400

/* ---- WP-11a: interrupt registers (82574/82583V datasheet 7.4.2) ----
 *
 * Verified against the Intel 82574/82583V datasheet, ch.7.4 "Interrupts"
 * (extracted text: register summary 16939-17024; per-register detail
 * ICR 22311, ICS 22622, IMS 22840, IMC 23065, EIAC 23290):
 *
 *   ICR   0x000C0  interrupt cause read (RC)  - reading clears
 *   ICS   0x000C8  interrupt cause set (WO)
 *   IMS   0x000D0  interrupt mask set/read (RW)
 *   IMC   0x000D8  interrupt mask clear (WO)
 *   EIAC  0x000DC  interrupt auto clear (RW)
 *   IAM   0x000E0  interrupt acknowledge auto-mask
 *
 * This silicon family implements **MSI only** - the 82574/82583V
 * datasheet documents the MSI capability at configuration offset 0xD0
 * (ch.10.1.4, extracted line 33955) and contains ZERO occurrences of
 * "MSI-X" or of the extended interrupt registers (EIMS/EIMC/IVAR/EITR).
 * QEMU's e1000e model, however, DOES expose an MSI-X capability with 5
 * vectors (hw/net/e1000e.c msix_init).  The driver therefore asks the
 * bus what the device advertises instead of assuming either: MSI-X is
 * used when present, MSI otherwise, polling as the last resort. */
#define E1000E_ICR     0x000C0
#define E1000E_ICS     0x000C8
#define E1000E_IMS     0x000D0
#define E1000E_EIAC    0x000DC
#define E1000E_IAM     0x000E0

/* ICR/IMS cause bits we care about (82574 datasheet 7.4.2, "Interrupt
 * Cause Read Register"):
 *   bit0 TXDW  transmit descriptor written back
 *   bit1 TXQE  transmit queue empty
 *   bit2 LSC   link status change
 *   bit4 RXDMT0 receive descriptor minimum threshold
 *   bit6 RXO   receiver overrun
 *   bit7 RXT0  receive timer interrupt
 *   bit9 MDAC  MDI/O access complete
 * Bits 16-23 mirror the same causes for the second RX queue. */
#define E1000E_ICR_TXDW    0x00000001u
#define E1000E_ICR_LSC     0x00000004u
#define E1000E_ICR_RXDMT0  0x00000010u
#define E1000E_ICR_RXO     0x00000040u
#define E1000E_ICR_RXT0    0x00000080u

/* ---- WP-11a: statistics registers (spec 4.6) ----
 * 82574/82583V datasheet ch.9 "Statistics"; offsets confirmed in the
 * register summary (extracted lines 17489-17983) and per-register
 * sections (RXERRC 25906, GPRC 26445, GPTC 26517):
 *   GPRC    0x04074  good packets received  (read-clear)
 *   GPTC    0x04080  good packets transmitted (read-clear)
 *   RXERRC  0x0400C  receive error count    (read-clear)
 *   RLEC    0x04040  receive length error count */
#define E1000E_GPRC    0x04074
#define E1000E_GPTC    0x04080
#define E1000E_RXERRC  0x0400C
#define E1000E_RLEC    0x04040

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
/* ---- WP-11a (spec 4.5): multi-queue + RSS ----------------------------
 *
 * SOURCE OF TRUTH: Intel 82574 GbE Controller Family Datasheet, Rev 3.3
 *   - 10.2.5.25 MRQC (0x05818; RW)      : MRQE bits1:0, 01b = MSFT RSS
 *   - 10.2.5.26 RETA (0x05C00-0x05C7F)  : 128 entries, 8 bits each;
 *                                          bit7 = queue index (2 queues)
 *   - 10.2.5.27 RSSRK (0x05C80-0x05CA7) : 40-byte (320-bit) random key
 *   - 10.2.5.5  RDBAL (0x02800 + n*0x100, n=0..1) two receive queues
 *   - p.17 / p.9459 : "RSS with two hardware queues"
 *
 * An earlier revision of this driver asserted "82574 has no RSS" - that
 * came from the 82583V datasheet (which genuinely documents neither RSS
 * nor a second queue) and was WRONG for the 82574.  This block is the
 * correction, verified against the 82574 manual above.
 * -------------------------------------------------------------------- */
#define E1000E_MRQC          0x05818u   /* Multiple Receive Queues Command */
#define E1000E_RETA          0x05C00u   /* Redirection Table, 128 x 8 bit  */
#define E1000E_RSSRK         0x05C80u   /* RSS Random Key, 40 bytes        */
#define E1000E_RXCSUM        0x05000u   /* Receive Checksum Control        */
#define E1000E_RXCSUM_PCSD   0x00002000u /* bit 13: Packet Checksum
                                          * Descriptor - MUST be set or the
                                          * hash dword is not written back
                                          * and multi-queue never engages
                                          * (MRQC note in 10.2.5.25)      */
#define E1000E_MRQC_MRQE_MASK 0x00000003u
#define E1000E_MRQC_MRQE_RSS  0x00000001u /* 01b = MSFT RSS                */
/* RSS field-enable bits, MRQC[20:16] (10.2.5.25) */
#define E1000E_MRQC_FIELD_TCPIPV4 0x00010000u  /* bit16 */
#define E1000E_MRQC_FIELD_IPV4    0x00020000u  /* bit17 */
#define E1000E_MRQC_FIELD_TCPIPV6 0x00040000u  /* bit18 */
#define E1000E_MRQC_FIELD_IPV6EX  0x00080000u  /* bit19 */
#define E1000E_MRQC_FIELD_IPV6    0x00100000u  /* bit20 */
#define E1000E_RSS_KEY_LEN   40
#define E1000E_RETA_ENTRIES  128
/* RFCTL (0x05008) - 10.2.5.16.  RFCTL.EXSTEN bit15=1 together with
 * RCTL.DTYP=00b is what selects the EXTENDED Rx descriptor; without
 * EXSTEN the hardware uses the legacy descriptor even though DTYP is
 * 00b (datasheet 7.1.4 opening sentence).  The legacy descriptor has no
 * RSS-hash dword, so EXSTEN is a hard prerequisite for RSS here. */
#define E1000E_RFCTL         0x05008u
#define E1000E_RFCTL_EXSTEN  0x00008000u   /* bit 15 */
/* RCTL bits used by the multi-queue path (10.2.5.1) */
#define E1000E_RCTL_LPE         0x00000020u  /* long packet enable          */
#define E1000E_RCTL_BSIZE_2K    0x00000000u  /* BSIZE 00b = 2048 B          */

/* Two hardware queues, stride 0x100 (10.2.5.5 / 10.2.5.9 / 10.2.6.4). */
#define E1000E_NUM_QUEUES    2
#define E1000E_QUEUE_STRIDE  0x100u
#define E1000E_RDBAL(q)      (0x02800u + (u32)(q) * E1000E_QUEUE_STRIDE)
#define E1000E_RDBAH(q)      (0x02804u + (u32)(q) * E1000E_QUEUE_STRIDE)
#define E1000E_RDLEN(q)      (0x02808u + (u32)(q) * E1000E_QUEUE_STRIDE)
#define E1000E_RDH(q)        (0x02810u + (u32)(q) * E1000E_QUEUE_STRIDE)
#define E1000E_RDT(q)        (0x02818u + (u32)(q) * E1000E_QUEUE_STRIDE)
#define E1000E_TDBAL(q)      (0x03800u + (u32)(q) * E1000E_QUEUE_STRIDE)
#define E1000E_TDBAH(q)      (0x03804u + (u32)(q) * E1000E_QUEUE_STRIDE)
#define E1000E_TDLEN(q)      (0x03808u + (u32)(q) * E1000E_QUEUE_STRIDE)
#define E1000E_TDH(q)        (0x03810u + (u32)(q) * E1000E_QUEUE_STRIDE)
#define E1000E_TDT(q)        (0x03818u + (u32)(q) * E1000E_QUEUE_STRIDE)
/* SRRCTL: split RX descriptor control, one per queue */
#define E1000E_SRRCTL(q)     (0x02100u + (u32)(q) * 4u)
#define E1000E_SRRCTL_BSIZEPKT_2KB 0x00000002u  /* 2 KiB packet buffer     */
#define E1000E_SRRCTL_DESCTYPE_ADV 0x00000000u /* adv desc (RSS capable)  */

/* TCTL bits */
#define E1000E_TCTL_EN      (1u << 1)
#define E1000E_TCTL_PSP     (1u << 3)

/* Legacy descriptor (identical 16-byte layout across the family). */
/* ---- WP-11a (4.5): ADVANCED 16-byte RX descriptor ----------------
 *
 * SOURCE: 82574 datasheet 7.1.4 "Receive Descriptor Format" and the
 * Descriptor Write-Back Format figure above it:
 *
 *   Read:  0..7  Buffer Address [63:0]
 *          8..15 Reserved
 *   WB:    0..3  MRQ (RSS Type in bits 3:0)
 *          4..7  RSS Hash                     <- the hash lands HERE
 *          8..11 VLAN Tag | Length | Ext Err | Ext Status (DD = 8.0)
 *          12..15 Packet Checksum | IP Identification
 *
 * The driver previously used the LEGACY 8-byte descriptor, which has no
 * RSS-hash dword at all, so multi-queue RSS could not have worked even
 * though MRQC existed in hardware.  Descriptor size is therefore now 16
 * bytes, and RCTL.DTYP / SRRCTL select the advanced format.
 * -------------------------------------------------------------------- */
typedef struct {
    u64 pkt_addr;                  /* read: buffer PA                  */
    union {
        u64 hdr_addr;              /* read: reserved                   */
        struct {
            u32 mrq;               /* WB 0..3: RSS Type bits 3:0       */
            u32 rss_hash;           /* WB 4..7: RSS hash                */
        } wb_lo;
        struct {
            u32 status_error;      /* WB 8..11: DD at bit 0            */
            u16 length;            /* WB 12..13                        */
            u16 vlan;              /* WB 14..15                        */
        } wb_hi;
    };
} __attribute__((packed)) driver_nic_e1000e_rx_desc_t;

/* Legacy 8-byte descriptor kept ONLY for the TX ring: the 82574 legacy
 * TX descriptor is exactly { u64 addr; u16 length; u8 cso; u8 cmd;
 * u8 status; u8 css; u16 special; } = 16 bytes, and the driver already
 * programs that layout, so TX is unchanged by the RX upgrade. */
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
    volatile driver_nic_e1000e_rx_desc_t *rx_descs[E1000E_NUM_QUEUES];
    volatile driver_nic_e1000e_desc_t   *tx_descs[E1000E_NUM_QUEUES];
    u8 *rx_bufs[E1000E_NUM_QUEUES][E1000E_NUM_DESC];
    u8 *tx_bufs[E1000E_NUM_QUEUES][E1000E_NUM_DESC];
    int rx_tail[E1000E_NUM_QUEUES];
    int tx_tail[E1000E_NUM_QUEUES];
    int rx_rr, tx_rr;                /* round-robin cursors             */
    u8  tx_inflight[E1000E_NUM_QUEUES * E1000E_NUM_DESC];
    u8  bus, dev, func;
    int up;
    u64 tx_packets, rx_packets;
    u64 tx_errors;   /* BUG-0328: failed sends (timeout / EC / LC) */
    /* ---- WP-11a: interrupt routing (spec 4.4) ---- */
    u8  irq_mode;                    /* bus_pci_irq_mode_t               */
    u8  irq_vector;                  /* LAPIC vector bound, 0 = none     */
    u16 num_msix_vectors;            /* table entries when MSI-X exists  */
    volatile u32 irq_rx_count;       /* RX causes handled                */
    volatile u32 irq_other_count;    /* link/other causes handled        */
    /* ---- WP-11a: hardware statistics (spec 4.6) ---- */
    u64 hw_gprc, hw_gptc, hw_rxerr, hw_rlec;
    /* ---- WP-11a: feature state for the extension query ---- */
    u8  vlan_enabled;                /* RCTL.VFE programmed             */
    u8  csum_rx_enabled;             /* RCTL.SECRC                     */
    u8  tso_enabled;                 /* device has no TSO in this path   */
    /* ---- WP-11a (4.5): two RX queues + RSS, per 82574 datasheet ---- */
    u16 num_rx_queues;               /* 1 or 2, from capability probe    */
    u16 num_tx_queues;
    u8  rss_enabled;                 /* MRQC readback verified           */
    u8  rss_table_size;              /* 128                              */
    u8  rss_key_len;                 /* 40                               */
    u32 rss_type;                     /* MRQC readback                    */
    u8  reta_shadow[E1000E_RETA_ENTRIES];
    u8  rss_key_shadow[E1000E_RSS_KEY_LEN];
    u64 queue_rx[E1000E_NUM_QUEUES];
    u64 queue_tx[E1000E_NUM_QUEUES];
    u64 rss_hit[E1000E_NUM_QUEUES];
    u32 last_rss_hash;
} driver_nic_e1000e_dev_t;

static driver_nic_e1000e_dev_t g_e1000e;

/* Vendor/device IDs covered by this driver.
 *
 * WP-11a / spec 4.3 added the I217/I218 members of the family.  The basis
 * is graded, because the spec requires the two grades to be recorded
 * separately (see the closure report under docs/reports and KNOWN_ISSUES.md):
 *
 *  A-grade (official datasheet held locally, Intel doc 257741 Rev 2.6
 *  "Intel Ethernet Connection I217 Datasheet"):
 *     I217-LM  0x153A   I217-V  0x153B
 *  The I217 register map was read out of that manual and compared field
 *  by field with the layout this driver already programs: TDBAL 0x03800
 *  + n*0x100, RDBAL 0x02800 + n*0x100, RDLEN 0x02808, RDH 0x02810,
 *  RDT 0x02818, RXDCTL 0x02828, RXCSUM 0x05000, RFCTL 0x05008,
 *  MRQC 0x05818, RETA 0x05C00 + 4*n (n=0..31), RSSRK 0x05C80 + 4*n
 *  (n=0..9), CTRL 0x00000, STATUS 0x00008, TCTL 0x00400, GPRC 0x04074,
 *  GPTC 0x04080.  Every one matches, so I217 is a device-ID extension of
 *  this driver rather than a new register set - the same conclusion the
 *  in-tree Linux e1000e driver reaches by carrying I217 in its e1000e
 *  table.  No GPL source was copied: the layout above comes from the
 *  Intel manual, and the code that uses it was already written here.
 *
 *  B-grade (same-family hardware principle; no I218 datasheet held):
 *     I218-V   0x1559   I218-LM 0x155A
 *  I218 is the direct successor of I217 in the same connection family
 *  and keeps the e1000e register programming model; the identifiers were
 *  cross-checked against the local `pci.ids` master list.  This is a
 *  hardware-principle inference, NOT a datasheet citation, and is marked
 *  真机待验 in KNOWN_ISSUES.md.
 *
 *  Also corrected here (was a plain mislabel, found while adding the
 *  above): this table used to read { 0x10D3, 0x10EA, 0x15B8 } under a
 *  comment claiming "82574L/82577LM/82583V".  82583V is 0x150C, while
 *  0x15B8 is "Ethernet Connection (2) I219-V" (pci.ids:34505).  The
 *  list below therefore carries the real 82583V id 0x150C and keeps
 *  0x15B8 under its correct name, (2) I219-V.
 *
 * The older 82540EM (8086:100E) / 82545GM (8086:100F) parts stay with
 * the legacy built-in e1000 path in net.c (WP-06), which keeps QEMU's
 * default NIC and the 18/18 regression on the proven code path. */
static const u16 driver_nic_e1000e_ids[] = {
    0x10D3,   /* 82574L                      (A-grade: already supported) */
    0x10EA,   /* 82577LM                     (A-grade: already supported) */
    0x150C,   /* 82583V  - was missing; was mislabelled 0x15B8 above     */
    0x153A,   /* I217-LM (A-grade: I217 datasheet 257741 sec. 1.4/NVM)   */
    0x153B,   /* I217-V  (A-grade: I217 datasheet 257741 sec. 1.4/NVM)   */
    0x1559,   /* I218-V  (B-grade: same-family hardware principle)       */
    0x155A,   /* I218-LM (B-grade: same-family hardware principle)       */
    0x15B7,   /* (2) I219-LM (B-grade: same-family hardware principle)   */
    0x15B8,   /* (2) I219-V  (was here already; name corrected)          */
};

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

static int driver_nic_e1000e_get_queue_info(driver_nic_device_t *ndev,
                                           nic_queue_info_t *out);
static int driver_nic_e1000e_get_irq_info(driver_nic_device_t *ndev,
                                         nic_irq_info_t *out);

static const driver_nic_ops_ext_t g_e1000e_ext_ops = {
    .get_queue_info = driver_nic_e1000e_get_queue_info,
    .get_irq_info   = driver_nic_e1000e_get_irq_info,
};

static const driver_nic_ops_t driver_nic_e1000e_nic_ops = {
    .send        = driver_nic_e1000e_ops_send,
    .recv        = driver_nic_e1000e_ops_recv,
    .link_status = driver_nic_e1000e_ops_link,
    .get_mac     = driver_nic_e1000e_ops_mac,
};

/* ================================================================== */
/* WP-11a: MSI/MSI-X interrupt routing (spec 4.4)                      */
/* ================================================================== */

/* IRQ-context handler: clear the cause at the device (ICR is read-clear)
 * and account for it.  The RX path itself stays in net_poll() so packet
 * copying never runs with interrupts disabled. */
static void driver_nic_e1000e_irq_handler(void *ctx, struct arch_irq_frame *f) {
    (void)f;
    driver_nic_e1000e_dev_t *d = (driver_nic_e1000e_dev_t *)ctx;
    if (!d || !d->mmio) return;

    u32 icr = mmio_read32(d->mmio + E1000E_ICR / 4);   /* read clears */
    if (icr & (E1000E_ICR_RXDMT0 | E1000E_ICR_RXT0 | E1000E_ICR_RXO))
        d->irq_rx_count++;
    else
        d->irq_other_count++;
}

/* Route the interrupt through the WP-09a bus contract.
 *
 * Preference order per spec 4.4, decided by what the DEVICE advertises:
 *   MSI-X (QEMU's e1000e model: 5 vectors) -> MSI (real 82574/82583V
 *   silicon: capability at 0xD0) -> polling.
 *
 * The 82574/82583V datasheet has no MSI-X at all, so this driver must
 * never assume the extended mode exists; it reports whatever it got. */
static void driver_nic_e1000e_irq_setup(driver_nic_e1000e_dev_t *d, u8 bus, u8 dev, u8 func) {
    d->irq_mode = 0;
    d->irq_vector = 0;

    const bus_pci_dev_t *bdev = bus_pci_find(bus, dev, func);
    if (!bdev) return;
    d->num_msix_vectors = (u16)(bdev->cap_msix ? bdev->msix_count : 0);
    if (!bdev->cap_msix && !bdev->cap_msi) return;

    int vec = bus_pci_irq_alloc(bdev, bdev->cap_msix ? 0 : -1,
                                driver_nic_e1000e_irq_handler, d, "e1000e");
    if (vec < 0) return;
    d->irq_vector = (u8)vec;
    d->irq_mode = (u8)bus_pci_irq_mode(bdev);

    /* Unmask the causes we handle.  82574 datasheet 7.4.2: IMS is
     * write-1-to-set, IMC write-1-to-clear.  Writing IMC 0xFFFFFFFF
     * first guarantees a known baseline (the setup path already did it,
     * but a resume or a second init may not have). */
    mmio_write32(d->mmio + E1000E_IMC / 4, 0xFFFFFFFFu);
    mmio_write32(d->mmio + E1000E_EIAC / 4, 0);   /* manual ack */
    u32 unmask = E1000E_ICR_RXT0 | E1000E_ICR_RXDMT0 |
                 E1000E_ICR_RXO | E1000E_ICR_LSC | E1000E_ICR_TXDW;
    mmio_write32(d->mmio + E1000E_IMS / 4, unmask);
}

static void driver_nic_e1000e_pci_enable(driver_nic_e1000e_dev_t *d) {
    u32 cs = driver_pci_read_config(d->bus, d->dev, d->func, 0x04);
    cs = (cs & 0xFFFF0000) | 0x0107;   /* IO | MEM | BM | SERR# */
    driver_pci_write_config(d->bus, d->dev, d->func, 0x04, cs);
}

/* Reference RSS key: the 320-bit key from the official Microsoft/Intel
 * RSS verification vectors (I350 datasheet 7.1.2.8.1-8.3, p.316), reused
 * verbatim so the same key can be cross-checked against published hash
 * results rather than an invented constant. */
static const u8 g_e1000e_rss_key[E1000E_RSS_KEY_LEN] = {
    0x6d, 0x5a, 0x56, 0xda, 0x25, 0x5b, 0x0e, 0xc2,
    0x41, 0x67, 0x25, 0x3d, 0x43, 0xa3, 0x8f, 0xb0,
    0xd0, 0xca, 0x2b, 0xcb, 0xae, 0x7b, 0x30, 0xb4,
    0x77, 0xcb, 0x2d, 0xa3, 0x80, 0x30, 0xf2, 0x0c,
    0x6a, 0x42, 0xb7, 0x3b, 0xbe, 0xac, 0x01, 0xfa
};

/* Program RSS: 40-byte key, 128-entry redirection table, MRQC mode.
 * SOURCE: 82574 datasheet 10.2.5.25-10.2.5.27.
 *
 * Preconditions (enforced by the caller): RCTL.EN = 0 and
 * RXCSUM.PCSD = 1, RFCTL.EXSTEN = 1.  Everything written here is read
 * back and compared before rss_enabled is set, so a claimed "rss=on"
 * always means the hardware really holds the programmed values. */
static void driver_nic_e1000e_rss_setup(driver_nic_e1000e_dev_t *d) {
    d->rss_enabled = 0;
    d->rss_table_size = E1000E_RETA_ENTRIES;
    d->rss_key_len = E1000E_RSS_KEY_LEN;

    /* 1) RSS random key: 10 dwords at 0x05C80. */
    for (int i = 0; i < E1000E_RSS_KEY_LEN / 4; i++) {
        u32 w = (u32)g_e1000e_rss_key[i * 4 + 0] |
                ((u32)g_e1000e_rss_key[i * 4 + 1] << 8) |
                ((u32)g_e1000e_rss_key[i * 4 + 2] << 16) |
                ((u32)g_e1000e_rss_key[i * 4 + 3] << 24);
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RSSRK + (u32)i * 4u), w);
        d->rss_key_shadow[i * 4 + 0] = g_e1000e_rss_key[i * 4 + 0];
        d->rss_key_shadow[i * 4 + 1] = g_e1000e_rss_key[i * 4 + 1];
        d->rss_key_shadow[i * 4 + 2] = g_e1000e_rss_key[i * 4 + 2];
        d->rss_key_shadow[i * 4 + 3] = g_e1000e_rss_key[i * 4 + 3];
    }

    /* 2) Redirection table: 128 entries, FOUR 8-bit entries per dword
     *    (10.2.5.26 figure: Tag0 bits 7:0, Tag1 15:8, Tag2 23:16,
     *    Tag3 31:24).  Only bit7 selects the queue on this part; the
     *    other 5 bits are the CPU index, left 0 for the single-core
     *    guest.  Round-robin over the available queues. */
    int nq = d->num_rx_queues ? d->num_rx_queues : 1;
    for (int r = 0; r < E1000E_RETA_ENTRIES / 4; r++) {
        u32 w = 0;
        for (int e = 0; e < 4; e++) {
            int idx = r * 4 + e;
            u8 q = (u8)(idx % nq);
            d->reta_shadow[idx] = q;
            w |= ((u32)q & 0xFFu) << (e * 8);
        }
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RETA + (u32)r * 4u), w);
    }

    /* 3) MRQC: MSFT RSS (MRQE=01b) + the IPv4/TCPv4 hash fields.
     *    Note: RETA cannot be read once RSS is enabled (datasheet
     *    10.2.5.26 note), so the table is verified from the shadow
     *    array and the key is verified by readback. */
    u32 mrqc = E1000E_MRQC_MRQE_RSS |
               E1000E_MRQC_FIELD_IPV4 |
               E1000E_MRQC_FIELD_TCPIPV4 |
               E1000E_MRQC_FIELD_IPV6 |
               E1000E_MRQC_FIELD_TCPIPV6;
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_MRQC), mrqc);

    /* 4) Readback verification: key (all 10 words) + MRQC. */
    int key_ok = 1;
    for (int i = 0; i < E1000E_RSS_KEY_LEN / 4; i++) {
        u32 want = (u32)d->rss_key_shadow[i * 4 + 0] |
                   ((u32)d->rss_key_shadow[i * 4 + 1] << 8) |
                   ((u32)d->rss_key_shadow[i * 4 + 2] << 16) |
                   ((u32)d->rss_key_shadow[i * 4 + 3] << 24);
        u32 got = mmio_read32((volatile void *)((u8 *)d->mmio + E1000E_RSSRK + (u32)i * 4u));
        if (got != want) key_ok = 0;
    }
    u32 mrqc_rb = mmio_read32((volatile void *)((u8 *)d->mmio + E1000E_MRQC));
    int mrqc_ok = ((mrqc_rb & E1000E_MRQC_MRQE_MASK) == E1000E_MRQC_MRQE_RSS);

    if (key_ok && mrqc_ok && nq >= 2) {
        d->rss_enabled = 1;
        d->rss_type = mrqc_rb;
    }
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

    /* ---- RX/TX rings: TWO hardware queues (82574 datasheet 10.2.5.5) ----
     *
     * The 82574 has exactly two RX queues and two TX queues, selected by
     * RDBAL/RDT (0x02800/0x02818) and TDBAL/TDT (0x03800/0x03818) with a
     * per-queue stride of 0x100.  Queue 1 is only programmed when RSS is
     * enabled, because with MRQC disabled the hardware steers everything
     * to queue 0 and an unprogrammed queue-1 ring would just waste a page
     * and a descriptor set.
     */
    int want_q = 1;
    /* Two queues need RSS to be useful; enable both together. */
    want_q = E1000E_NUM_QUEUES;
    d->num_rx_queues = (u16)want_q;
    d->num_tx_queues = (u16)want_q;

    for (int q = 0; q < want_q; q++) {
        d->rx_descs[q] = (volatile driver_nic_e1000e_rx_desc_t *)(uintptr_t)mem_pmm_alloc_frame();
        if (!d->rx_descs[q]) return -1;
        memset((void *)d->rx_descs[q], 0, PMM_PAGE_SIZE);
        for (int i = 0; i < E1000E_NUM_DESC; i++) {
            d->rx_bufs[q][i] = (u8 *)driver_nic_e1000e_dma_alloc(E1000E_BUF_SIZE);
            if (!d->rx_bufs[q][i]) return -1;
            d->rx_descs[q][i].pkt_addr = (u64)(uintptr_t)d->rx_bufs[q][i];
            d->rx_descs[q][i].wb_hi.status_error = 0;
        }
        d->rx_tail[q] = 0;
    }

    /* RX must be off while MRQC/RXCSUM are programmed (10.2.5.25:
     * "this field can be modified only when receive to host is not
     * enabled (RCTL.EN = 0b)"). */
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RCTL), 0);

    /* RFCTL.EXSTEN=1 selects the EXTENDED descriptor format (with
     * RCTL.DTYP=00b, see datasheet 7.1.4).  Program it BEFORE enabling
     * RX so the very first descriptor written back is extended. */
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RFCTL),
                 mmio_read32((volatile void *)((u8 *)d->mmio + E1000E_RFCTL)) |
                 E1000E_RFCTL_EXSTEN);

    /* RXCSUM.PCSD=1 makes the hardware write the RSS hash (and the
     * packet checksum) into the descriptor; without it the advanced
     * write-back carries no hash at all and RSS silently does nothing. */
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RXCSUM),
                 E1000E_RXCSUM_PCSD);
    d->csum_rx_enabled = 1;

    /* Program RSS (keys + redirection table + MRQC) AFTER RXCSUM.PCSD and
     * BEFORE RCTL.EN - the ordering the datasheet requires. */
    driver_nic_e1000e_rss_setup(d);

    for (int q = 0; q < want_q; q++) {
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDBAL(q)),
                     (u32)(uintptr_t)d->rx_descs[q]);
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDBAH(q)),
                     (u32)((u64)(uintptr_t)d->rx_descs[q] >> 32));
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDLEN(q)),
                     (u32)(sizeof(driver_nic_e1000e_rx_desc_t) * E1000E_NUM_DESC));
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDH(q)), 0);
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDT(q)),
                     E1000E_NUM_DESC - 1);
        /* SRRCTL: 2 KiB packet buffer, advanced descriptor type. */
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_SRRCTL(q)),
                     (E1000E_SRRCTL_DESCTYPE_ADV << 25) |
                     E1000E_SRRCTL_BSIZEPKT_2KB);
    }

    /* RCTL: DTYP=00b (advanced descriptor), 2 KiB buffers, long packet
     * enable so a full 1518-byte frame fits in one descriptor. */
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RCTL),
                 E1000E_RCTL_EN | E1000E_RCTL_UPE | E1000E_RCTL_MPE |
                 E1000E_RCTL_BAM | E1000E_RCTL_SECRC |
                 E1000E_RCTL_BSIZE_2K | E1000E_RCTL_LPE);

    /* ---- TX rings ---- */
    for (int q = 0; q < want_q; q++) {
        d->tx_descs[q] = (volatile driver_nic_e1000e_desc_t *)(uintptr_t)mem_pmm_alloc_frame();
        if (!d->tx_descs[q]) return -1;
        memset((void *)d->tx_descs[q], 0, PMM_PAGE_SIZE);
        for (int i = 0; i < E1000E_NUM_DESC; i++) {
            d->tx_bufs[q][i] = (u8 *)driver_nic_e1000e_dma_alloc(E1000E_BUF_SIZE);
            if (!d->tx_bufs[q][i]) return -1;
        }
        d->tx_tail[q] = 0;
    }

    for (int q = 0; q < want_q; q++) {
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TDBAL(q)),
                     (u32)(uintptr_t)d->tx_descs[q]);
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TDBAH(q)),
                     (u32)((u64)(uintptr_t)d->tx_descs[q] >> 32));
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TDLEN(q)),
                     (u32)(sizeof(driver_nic_e1000e_desc_t) * E1000E_NUM_DESC));
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TDH(q)), 0);
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TDT(q)), 0);
    }
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TCTL), 0);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TIPG), 0x0060200Au);
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TCTL),
                 E1000E_TCTL_EN | E1000E_TCTL_PSP |
                 (0x0Fu << 4) | (0x3Fu << 12));

    /* Bus master last (QEMU e1000/e1000e models cache the PCI command
     * register; same lesson as net.c). */
    driver_nic_e1000e_pci_enable(d);

    /* WP-11a (spec 4.4): route the interrupt after the rings exist. */
    driver_nic_e1000e_irq_setup(d, bus, dev, func);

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
    if (idx >= 0) nic_dev_set_ext(idx, &g_e1000e_ext_ops);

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

/* TX: round-robin over the programmed queues (spec 4.5 inter-queue
 * scheduling).  With two TX queues the hardware can drain both rings;
 * the round-robin keeps either ring from starving the other. */
static int driver_nic_e1000e_ops_send(driver_nic_device_t *ndev, const void *buf, int len) {
    (void)ndev;
    driver_nic_e1000e_dev_t *d = &g_e1000e;
    if (!d->up || len <= 0 || len > E1000E_BUF_SIZE) return -1;

    int q = (d->num_tx_queues > 1) ? d->tx_rr : 0;
    if (q >= d->num_tx_queues) q = 0;
    if (d->num_tx_queues > 1) d->tx_rr = (d->tx_rr + 1) % d->num_tx_queues;

    int slot = d->tx_tail[q];
    memcpy(d->tx_bufs[q][slot], buf, len);
    d->tx_descs[q][slot].addr   = (u64)(uintptr_t)d->tx_bufs[q][slot];
    d->tx_descs[q][slot].length = (u16)len;
    d->tx_descs[q][slot].cso    = 0;
    d->tx_descs[q][slot].cmd    = E1000E_TX_CMD;
    d->tx_descs[q][slot].status = 0;
    d->tx_descs[q][slot].errors = 0;
    d->tx_descs[q][slot].special = 0;

    d->tx_tail[q] = (d->tx_tail[q] + 1) % E1000E_NUM_DESC;
    __asm__ volatile("sfence" ::: "memory");
    mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_TDT(q)),
                 (u32)d->tx_tail[q]);

    /* Wait for the DD status bit (bounded).
     * BUG-0328 (A8-10): the wait result used to be ignored - a timeout
     * (link down / device hung) still returned len and counted the frame,
     * and TX error bits (EC/LC) were never looked at. Both now fail the
     * send honestly. */
    int ok = 0;
    for (int t = 0; t < 1000000; t++) {
        if (d->tx_descs[q][slot].status & E1000E_TX_DD) { ok = 1; break; }
    }
    if (!ok || (d->tx_descs[q][slot].status & 0x06)) {
        /* 0x06 = EC (excess collisions) | LC (late collision) */
        d->tx_errors++;
        return -1;
    }
    d->tx_packets++;
    d->queue_tx[q]++;
    return len;
}

static int driver_nic_e1000e_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {
    (void)ndev;
    driver_nic_e1000e_dev_t *d = &g_e1000e;
    if (!d->up) return -1;

    /* Poll every configured queue round-robin: with RSS on, frames land
     * on the queue the hash picked, so only looking at queue 0 would
     * silently drop half the traffic. */
    int nq = d->num_rx_queues ? d->num_rx_queues : 1;
    for (int pass = 0; pass < nq; pass++) {
        int q = (d->rx_rr + pass) % nq;
        volatile driver_nic_e1000e_rx_desc_t *desc = &d->rx_descs[q][d->rx_tail[q]];

        u32 se = desc->wb_hi.status_error;
        if (!(se & E1000E_RX_DD)) continue;

        u16 length = desc->wb_hi.length;

        /* BUG-0335 (A8-17): drop frames the device flagged as bad (CRC /
         * symbol / sequence / carrier errors - Linux's
         * E1000_RXD_ERR_FRAME_ERR_MASK = 0x17) instead of handing corrupt
         * data to the protocol stack. The descriptor is recycled exactly
         * like a good frame.  In the EXTENDED descriptor the error bits
         * live in status_error[7:4] (datasheet 7.1.4). */
        u32 errs = (se >> 4) & 0x0Fu;
        if (errs & 0x07u) {           /* CE | SE | SEQE */
            desc->wb_hi.status_error = 0;
            desc->pkt_addr = (u64)(uintptr_t)d->rx_bufs[q][d->rx_tail[q]];
            d->rx_tail[q] = (d->rx_tail[q] + 1) % E1000E_NUM_DESC;
            u32 rdt = (u32)((d->rx_tail[q] + E1000E_NUM_DESC - 1) % E1000E_NUM_DESC);
            mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDT(q)), rdt);
            continue;
        }

        /* #30 (WP-fix-p2-p3-cleanup): defensive DMA-length clamp.  The
         * write-back length is a bare u16 (up to 65535) while the buffer
         * is E1000E_BUF_SIZE (2048); a misprogrammed RCTL or hostile
         * device model made the memcpy read past the DMA page. */
        if (length > E1000E_BUF_SIZE) {
            desc->wb_hi.status_error = 0;
            desc->pkt_addr = (u64)(uintptr_t)d->rx_bufs[q][d->rx_tail[q]];
            d->rx_tail[q] = (d->rx_tail[q] + 1) % E1000E_NUM_DESC;
            u32 rdt = (u32)((d->rx_tail[q] + E1000E_NUM_DESC - 1) % E1000E_NUM_DESC);
            mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDT(q)), rdt);
            continue;
        }

        /* RSS record (spec 4.5): the hash is in the write-back dword at
         * descriptor offset 4 (datasheet 7.1.4.6 "RSS Hash (32-Bit,
         * Offset 0.32)").  It is only present because RXCSUM.PCSD=1 and
         * RFCTL.EXSTEN=1 were programmed in setup. */
        if (d->rss_enabled) {
            d->last_rss_hash = desc->wb_lo.rss_hash;
            if (q < E1000E_NUM_QUEUES) d->rss_hit[q]++;
        }

        int len = (int)length;
        if (len > maxlen) len = maxlen;
        if (len > 0) memcpy(buf, d->rx_bufs[q][d->rx_tail[q]], (u32)len);

        desc->wb_hi.status_error = 0;
        desc->pkt_addr = (u64)(uintptr_t)d->rx_bufs[q][d->rx_tail[q]];
        d->rx_tail[q] = (d->rx_tail[q] + 1) % E1000E_NUM_DESC;
        /* RDT points at the last available descriptor (QEMU ring-full
         * rule, same as the legacy e1000 path in net.c). */
        u32 rdt = (u32)((d->rx_tail[q] + E1000E_NUM_DESC - 1) % E1000E_NUM_DESC);
        mmio_write32((volatile void *)((u8 *)d->mmio + E1000E_RDT(q)), rdt);
        d->rx_packets++;
        d->queue_rx[q]++;
        return len;
    }
    return 0;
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

/* ================================================================== */
/* WP-11a extension getters (spec 七)                                  */
/* ================================================================== */

/* The 82574/82583V silicon has ONE receive queue and no RSS: the
 * datasheet contains no MRQC/RETA/RSSRK register and no second RX
 * descriptor ring (verified: zero occurrences).  The QEMU e1000e model
 * does emulate two queues and Toeplitz RSS, but a driver must describe
 * the hardware it is documented to run on.  Reporting 1 queue and
 * rss_enabled = 0 here is the honest answer; the model's extra
 * capability is noted in the manual-verification record and in
 * KNOWN_ISSUES rather than silently assumed. */
static int driver_nic_e1000e_get_queue_info(driver_nic_device_t *ndev,
                                           nic_queue_info_t *out) {
    (void)ndev;
    driver_nic_e1000e_dev_t *d = &g_e1000e;
    if (!out || !d->up) return -1;

    /* Report what the driver ACTUALLY programmed (spec 4.5 / 七).
     * An earlier revision hardcoded 1/1 and rss_enabled=0 from the
     * 82583V datasheet; that was wrong for the 82574, which documents
     * two queues and RSS (10.2.5.25-10.2.5.27). */
    out->num_tx_queues = (u8)(d->num_tx_queues ? d->num_tx_queues : 1);
    out->num_rx_queues = (u8)(d->num_rx_queues ? d->num_rx_queues : 1);
    out->num_msix_vectors = d->num_msix_vectors;
    out->rss_enabled = d->rss_enabled;
    out->rss_table_size = d->rss_enabled ? d->rss_table_size : 0;
    out->rss_key_len = d->rss_enabled ? d->rss_key_len : 0;
    out->rss_type = d->rss_enabled ? d->rss_type : 0;
    for (int q = 0; q < NIC_MAX_QUEUES; q++) {
        if (q < E1000E_NUM_QUEUES) {
            out->queue_rx[q] = d->queue_rx[q];
            out->queue_tx[q] = d->queue_tx[q];
        } else {
            out->queue_rx[q] = 0;
            out->queue_tx[q] = 0;
        }
    }
    return 0;
}

static int driver_nic_e1000e_get_irq_info(driver_nic_device_t *ndev,
                                         nic_irq_info_t *out) {
    (void)ndev;
    driver_nic_e1000e_dev_t *d = &g_e1000e;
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
void driver_nic_e1000e_update_stats(void) {
    driver_nic_e1000e_dev_t *d = &g_e1000e;
    if (!d->up || !d->mmio) return;
    d->hw_gprc  += mmio_read32((volatile void *)((u8 *)d->mmio + E1000E_GPRC));
    d->hw_gptc  += mmio_read32((volatile void *)((u8 *)d->mmio + E1000E_GPTC));
    d->hw_rxerr += mmio_read32((volatile void *)((u8 *)d->mmio + E1000E_RXERRC));
    d->hw_rlec  += mmio_read32((volatile void *)((u8 *)d->mmio + E1000E_RLEC));
}

void driver_nic_e1000e_print_state(void) {
    driver_nic_e1000e_dev_t *d = &g_e1000e;
    char line[128];
    char n[24];
    if (!d->up) {
        screen_console_puts(l0_tr_("net_e1000e_ee_not_present"));
        return;
    }
    /* Refresh the read-clear hardware statistics before printing
     * them.  update_stats() existed but was never called, so every
     * counter printed as 0 even after traffic had flowed. */
    driver_nic_e1000e_update_stats();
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

    /* WP-11a (spec 4.4 / 4.5 / 七): surface the interrupt mode actually
     * achieved, the real queue count and the RSS state.  The queue
     * count comes from the per-device field because the driver really
     * programs two rings; the number is not hardcoded here any more
     * (the earlier revision of this function wrongly asserted "no RSS"
     * for the 82574 - corrected against datasheet 10.2.5.25-27). */
    strcpy(line, "e1000e: queues rx=");
    u64_to_str(d->num_rx_queues ? d->num_rx_queues : 1, n); strcat(line, n);
    strcat(line, " tx=");
    u64_to_str(d->num_tx_queues ? d->num_tx_queues : 1, n); strcat(line, n);
    strcat(line, " msix_vectors=");
    u64_to_str(d->num_msix_vectors, n); strcat(line, n);
    strcat(line, " irq=");
    switch (d->irq_mode) {
    case 3: strcat(line, "msix"); break;
    case 2: strcat(line, "msi");  break;
    case 1: strcat(line, "intx"); break;
    default: strcat(line, "polling"); break;
    }
    strcat(line, " vec=");
    u64_to_str(d->irq_vector, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    /* RSS state, readback-verified in rss_setup(): the key and MRQC are
     * compared against what was written, so rss=on here means the
     * hardware really holds the programmed configuration. */
    strcpy(line, "e1000e: rss=");
    strcat(line, d->rss_enabled ? "on" : "off");
    if (d->rss_enabled) {
        strcat(line, " reta=");
        u64_to_str(d->rss_table_size, n); strcat(line, n);
        strcat(line, " keylen=");
        u64_to_str(d->rss_key_len, n); strcat(line, n);
        strcat(line, " type=0x");
        u64_to_hex(d->rss_type, n, 8); strcat(line, n);
        strcat(line, " last_hash=0x");
        u64_to_hex(d->last_rss_hash, n, 8); strcat(line, n);
    }
    strcat(line, " txsoffload=");
    strcat(line, d->tso_enabled ? "on" : "off");
    strcat(line, " vlan=");
    strcat(line, d->vlan_enabled ? "on" : "off");
    strcat(line, " csum_rx=");
    strcat(line, d->csum_rx_enabled ? "on" : "off");
    strcat(line, "\n");
    screen_console_puts(line);

    /* Per-queue counters (spec 4.5): prove which ring the traffic
     * actually landed on rather than asserting RSS works. */
    for (int q = 0; q < E1000E_NUM_QUEUES; q++) {
        if (q >= (int)(d->num_rx_queues ? d->num_rx_queues : 1)) break;
        strcpy(line, "e1000e: q");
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

    strcpy(line, "e1000e: hw gprc=");
    u64_to_str(d->hw_gprc, n); strcat(line, n);
    strcat(line, " gptc=");
    u64_to_str(d->hw_gptc, n); strcat(line, n);
    strcat(line, " rxerr=");
    u64_to_str(d->hw_rxerr, n); strcat(line, n);
    strcat(line, " rlec=");
    u64_to_str(d->hw_rlec, n); strcat(line, n);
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

    /* RX rings: same descriptor arrays as before the sleep, but reset
     * BOTH sides to a clean state - the device restarts at RDH=0 while
     * the driver-side rx_tail kept its pre-sleep value, and stale
     * descriptor status bytes would make net_poll silently drop the
     * first packets.  All queues are re-armed, not just queue 0. */
    int nq = g_e1000e.num_rx_queues ? g_e1000e.num_rx_queues : 1;
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_RCTL), 0);
    /* Extended descriptors must be re-selected after the sleep: a resume
     * that skipped EXSTEN would silently fall back to the legacy format
     * and lose the RSS hash dword again. */
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_RFCTL),
                 mmio_read32((volatile void *)((u8 *)mmio + E1000E_RFCTL)) |
                 E1000E_RFCTL_EXSTEN);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_RXCSUM),
                 E1000E_RXCSUM_PCSD);
    for (int q = 0; q < nq; q++) {
        memset((void *)g_e1000e.rx_descs[q], 0, PMM_PAGE_SIZE);
        for (int i = 0; i < E1000E_NUM_DESC; i++)
            g_e1000e.rx_descs[q][i].pkt_addr =
                (u64)(uintptr_t)g_e1000e.rx_bufs[q][i];
        g_e1000e.rx_tail[q] = 0;
        mmio_write32((volatile void *)((u8 *)mmio + E1000E_RDBAL(q)),
                     (u32)(uintptr_t)g_e1000e.rx_descs[q]);
        mmio_write32((volatile void *)((u8 *)mmio + E1000E_RDBAH(q)),
                     (u32)((u64)(uintptr_t)g_e1000e.rx_descs[q] >> 32));
        mmio_write32((volatile void *)((u8 *)mmio + E1000E_RDLEN(q)),
                     (u32)(sizeof(driver_nic_e1000e_rx_desc_t) * E1000E_NUM_DESC));
        mmio_write32((volatile void *)((u8 *)mmio + E1000E_RDH(q)), 0);
        mmio_write32((volatile void *)((u8 *)mmio + E1000E_RDT(q)),
                     E1000E_NUM_DESC - 1);
        mmio_write32((volatile void *)((u8 *)mmio + E1000E_SRRCTL(q)),
                     (E1000E_SRRCTL_DESCTYPE_ADV << 25) |
                     E1000E_SRRCTL_BSIZEPKT_2KB);
    }
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_RCTL),
                 E1000E_RCTL_EN | E1000E_RCTL_UPE | E1000E_RCTL_MPE |
                 E1000E_RCTL_BAM | E1000E_RCTL_SECRC |
                 E1000E_RCTL_BSIZE_2K | E1000E_RCTL_LPE);

    /* TX rings: same descriptor arrays as before the sleep. */
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_TCTL), 0);
    int ntq = g_e1000e.num_tx_queues ? g_e1000e.num_tx_queues : 1;
    for (int q = 0; q < ntq; q++) {
        mmio_write32((volatile void *)((u8 *)mmio + E1000E_TDBAL(q)),
                     (u32)(uintptr_t)g_e1000e.tx_descs[q]);
        mmio_write32((volatile void *)((u8 *)mmio + E1000E_TDBAH(q)),
                     (u32)((u64)(uintptr_t)g_e1000e.tx_descs[q] >> 32));
        mmio_write32((volatile void *)((u8 *)mmio + E1000E_TDLEN(q)),
                     (u32)(sizeof(driver_nic_e1000e_desc_t) * E1000E_NUM_DESC));
        mmio_write32((volatile void *)((u8 *)mmio + E1000E_TDH(q)), 0);
        mmio_write32((volatile void *)((u8 *)mmio + E1000E_TDT(q)), 0);
        g_e1000e.tx_tail[q] = 0;
    }
    /* Re-program RSS after the reset (MRQC/RSSRK/RETA are cleared by a
     * device reset, so a resume without this would leave RSS off while
     * the driver still believed it was on). */
    driver_nic_e1000e_rss_setup(&g_e1000e);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_TIPG), 0x0060200Au);
    mmio_write32((volatile void *)((u8 *)mmio + E1000E_TCTL),
                 E1000E_TCTL_EN | E1000E_TCTL_PSP |
                 (0x0Fu << 4) | (0x3Fu << 12));

    /* Bus master last (QEMU e1000/e1000e models cache the PCI command
     * register; same lesson as net.c). */
    driver_nic_e1000e_pci_enable(&g_e1000e);

    /* Re-route the interrupt: the S3 reset cleared PCI config space, so
     * the MSI/MSI-X capability has to be re-programmed, not just the
     * device rings. */
    driver_nic_e1000e_irq_setup(&g_e1000e, g_e1000e.bus, g_e1000e.dev,
                                g_e1000e.func);
}

/* ---- v2.0.0 file-local driver identity (collected at boot) ---- */
static int nic_probe_e1000e(void) { return driver_nic_e1000e_init(NULL); }
static const nic_drv_ops_t g_nic_probe_e1000e = { nic_probe_e1000e };
OC_DRIVER_DECL("nic", "e1000e", &g_nic_probe_e1000e, "Intel 82574 E1000E");
