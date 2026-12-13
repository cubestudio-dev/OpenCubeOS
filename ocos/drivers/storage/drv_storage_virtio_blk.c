/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-10c
 * File: ocos/drivers/storage/drv_storage_virtio_blk.c
 * Purpose: virtio-blk PCI driver - BOTH transports (VIRTIO 1.2 Modern
 *          MMIO/capability transport AND the v0.9.x Legacy I/O-port
 *          transport), runtime-selected.
 *
 * References (cited by section, never from memory - WP-10c rule 11):
 *   - OASIS VIRTIO 1.2 (virtio-v1.2-cs01, 01 July 2022), local copy
 *     /root/ocwork/manuals/virtio-1.2.pdf (+ .txt line numbers below)
 *       sec 2.1   device status bits           virtio-1.2.txt:1100+
 *       sec 2.2.3 transitional driver / Legacy Device detection (:1200)
 *       sec 2.4   device reset                 virtio-1.2.txt:1171-1184
 *       sec 2.5   device config space (LE, config_generation) :1185-1230
 *       sec 2.7   split virtqueues, part alignment/size :1311-1360
 *       sec 2.7.2 legacy virtqueue layout      :1345-1395
 *       sec 2.7.4.2 device-writable desc last  :1400+
 *       sec 3.1.1 8-step init                  virtio-1.2.txt:2397-2418
 *       sec 3.1.2 legacy omits steps 5 and 6
 *       sec 3.3   device cleanup / reset       virtio-1.2.txt:2446-2452
 *       sec 4.1.2 PCI device discovery (IDs)   virtio-1.2.txt:2466-2490
 *       sec 4.1.2.2 driver matching rules      virtio-1.2.txt:2491-2497
 *       sec 4.1.3.1 access widths              virtio-1.2.txt:2527-2531
 *       sec 4.1.4.1 virtio_pci_cap layout
 *       sec 4.1.4.3 virtio_pci_common_cfg      virtio-1.2.txt:2645-2690
 *       sec 4.1.4.3 driver reqs (queue_enable) virtio-1.2.txt:2741-2766
 *       sec 4.1.4.4 virtio_pci_notify_cap, notify address formula
 *       sec 4.1.5.2 notify = 16-bit queue index
 *       sec 4.1.4.10 / 4.1.5.1.3.1 legacy PCI layout + Queue Align 4096
 *       sec 5.2   virtio block device (ID 2), feature bits
 *       sec 5.2.4 virtio_blk_config (capacity ...)
 *       sec 5.2.6 virtio_blk_req (type/reserved/sector/data/status)
 *   - PCI Local Bus Specification 3.0 sec 6.7 (capability list)
 *
 * Transport selection
 * -------------------
 * Per sec 4.1.2.2 a driver MUST match vendor 0x1AF4 with a Device ID in
 * 0x1040..0x107F (non-transitional/transitional modern) and MUST also
 * match the Transitional PCI Device ID (block = 0x1001).  This driver
 * therefore scans that whole range and derives the virtio device type
 * from the ID (type = id - 0x1040, block = 2), exactly as sec 4.1.2
 * prescribes, instead of matching two hardcoded IDs.
 *
 * For each candidate:
 *   - if the device exposes the modern capability set (COMMON + NOTIFY +
 *     DEVICE cfg, sec 4.1.4.1) it is driven over the Modern transport;
 *   - otherwise, if BAR0 decodes as I/O space, it is driven over the
 *     Legacy transport (sec 4.1.4.10, Queue Align 4096 per 4.1.5.1.3.1).
 * Both paths stay in the binary: QEMU with disable-modern=on (ID 0x1001,
 * legacy only) and a default virtio-blk-pci both probe successfully.
 *
 * Legacy register offsets (BAR0 I/O window) are the v0.9.x layout:
 *   0x00 host features (32)      0x04 guest features (32)
 *   0x08 queue PFN (32)          0x0C queue size (32 read)
 *   0x0E queue select (16)       0x10 queue notify (16)
 *   0x12 status (8)              0x13 ISR (8)
 *   0x14 device-specific config (capacity lives here, native endian,
 *        sec 2.5.3 - x86_64 native is little-endian so no swap needed)
 * WP-10a fixed an earlier draft that used 0x10/0x14/0x18/0x1C/0x64.
 *
 * Compliance notes for this rewrite (WP-10c audit findings):
 *   - C1: the legacy status register is 8 bits wide (sec 4.1.3.1); the
 *     previous `outl(io_base+0x12, 0x07)` was a 32-bit cycle that also
 *     wrote 0x13/0x14/0x15 (ISR + the first two capacity bytes).  Status
 *     is now always written with an 8-bit store.
 *   - C2: the Modern path performs a real FEATURES_OK write followed by
 *     a read-back (sec 3.1.1 step 6); a device that clears FEATURES_OK is
 *     declared unusable and FAILED is set.
 *   - C3: queue_enable is never written 0 (sec 4.1.4.3).
 *   - C4: device-specific config in the Modern transport is read with a
 *     config_generation bracket (sec 2.5.1); 64-bit capacity is read as
 *     two independent 32-bit halves (sec 4.1.3.1).
 *   - C5: teardown resets the device and waits for status to read 0
 *     before releasing the rings (sec 2.4.1/2.4.2, sec 3.3).
 *   - C6: feature bits are only accepted when the device offered them
 *     (sec 2.2.1), and VIRTIO_F_VERSION_1 (bit 32) is accepted whenever
 *     offered (sec 2.2.3 / :12031).
 */

#include "drv_storage_virtio_blk.h"
#include "types.h"
#include "core_mm_heap.h"
#include "core_mm_vmm.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "drv_bus_pci.h"      /* legacy-named wrapper (driver_pci_*)       */
#include "bus_pci.h"          /* modern bus contract: bus_pci_dev_t etc.  */
#include "drv_storage_api.h"
#include "core_timer.h"
#include "drv_framework.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */
#include "core_sync.h"       /* WP-10c: request serialisation      */
#include "core_sched.h"      /* WP-10c: concurrency workers        */
#include "svc_block_drivers.h" /* WP-10c: driver_block_{read,write}_sectors_raw
                                * for the byte-exact GB stress path       */

/* ---- I/O port accessors (static inline, file-local; Legacy transport) ---- */
static inline void outb(u16 p, u8 v)  { __asm__ volatile("outb %0, %1" :: "a"(v),  "Nd"(p)); }
static inline void outl(u16 p, u32 v) { __asm__ volatile("outl %0, %1" :: "a"(v),  "Nd"(p)); }
static inline u8   inb(u16 p)         { u8 v;  __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline u32  inl(u16 p)         { u32 v; __asm__ volatile("inl %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline void outw(u16 p, u16 v) { __asm__ volatile("outw %0, %1" :: "a"(v), "Nd"(p)); }

/* ---- legacy virtio register offsets within BAR0 I/O space ---- */
#define VIRTIO_REG_HOST_FEATURES   0x00u
#define VIRTIO_REG_GUEST_FEATURES  0x04u
#define VIRTIO_REG_QUEUE_PFN       0x08u
#define VIRTIO_REG_QUEUE_SIZE      0x0Cu
#define VIRTIO_REG_QUEUE_SELECT    0x0Eu
#define VIRTIO_REG_QUEUE_NOTIFY    0x10u
#define VIRTIO_REG_STATUS          0x12u
#define VIRTIO_REG_ISR             0x13u
#define VIRTIO_REG_DEV_CFG         0x14u

/* ---- Modern transport: virtio_pci_cap (VIRTIO 1.2 sec 4.1.4.1) ----
 * struct virtio_pci_cap {
 *     u8  cap_vndr;   u8 cap_next;  u8 cap_len;  u8 cfg_type;
 *     u8  bar;        u8 id;        u8 padding[2];
 *     le32 offset;    le32 length;
 * };
 * Offsets below are the byte offsets inside that structure. */
#define VPCI_CAP_ID_VNDR       0x09u
#define VPCI_CAP_VNDR_OFF      0x00u
#define VPCI_CAP_NEXT_OFF      0x01u
#define VPCI_CAP_LEN_OFF       0x02u
#define VPCI_CAP_TYPE_OFF      0x03u
#define VPCI_CAP_BAR_OFF       0x04u
#define VPCI_CAP_OFFSET_OFF    0x08u
#define VPCI_CAP_LENGTH_OFF    0x0Cu
#define VPCI_CAP_MIN_LEN       16u

/* cfg_type values (sec 4.1.4.1). */
#define VPCI_CFG_COMMON        1u
#define VPCI_CFG_NOTIFY        2u
#define VPCI_CFG_ISR           3u
#define VPCI_CFG_DEVICE        4u

/* ---- Modern transport: struct virtio_pci_common_cfg ----
 * VERBATIM field order from VIRTIO 1.2 sec 4.1.4.3
 * (virtio-1.2.txt:2645-2690):
 *   le32 device_feature_select;  le32 device_feature;
 *   le32 driver_feature_select;  le32 driver_feature;
 *   le16 config_msix_vector;     le16 num_queues;
 *   u8   device_status;          u8   config_generation;
 *   le16 queue_select;           le16 queue_size;
 *   le16 queue_msix_vector;      le16 queue_enable;
 *   le16 queue_notify_off;       le64 queue_desc;
 *   le64 queue_driver;           le64 queue_device;
 *   le16 queue_notify_data;      le16 queue_reset;
 * Offsets are byte offsets into that structure. */
#define VCFG_DEVICE_FEATURE_SELECT 0x00u
#define VCFG_DEVICE_FEATURE        0x04u
#define VCFG_DRIVER_FEATURE_SELECT 0x08u
#define VCFG_DRIVER_FEATURE        0x0Cu
#define VCFG_CONFIG_MSIX_VECTOR    0x10u
#define VCFG_NUM_QUEUES            0x12u
#define VCFG_DEVICE_STATUS         0x14u
#define VCFG_CONFIG_GENERATION     0x15u
#define VCFG_QUEUE_SELECT          0x16u
#define VCFG_QUEUE_SIZE            0x18u
#define VCFG_QUEUE_MSIX_VECTOR     0x1Au
#define VCFG_QUEUE_ENABLE          0x1Cu
#define VCFG_QUEUE_NOTIFY_OFF      0x1Eu
#define VCFG_QUEUE_DESC            0x20u
#define VCFG_QUEUE_DRIVER          0x28u
#define VCFG_QUEUE_DEVICE          0x30u
#define VCFG_QUEUE_NOTIFY_DATA     0x38u
#define VCFG_QUEUE_RESET           0x3Au

/* struct virtio_pci_notify_cap extends virtio_pci_cap (sec 4.1.4.4). */
#define VPCI_NOTIFY_OFF_MULT_OFF   0x10u
#define VPCI_NOTIFY_CAP_MIN_LEN    20u

/* Device status bits (sec 2.1). */
#define VIRTIO_STATUS_ACK          0x01u
#define VIRTIO_STATUS_DRIVER       0x02u
#define VIRTIO_STATUS_DRIVER_OK    0x04u
#define VIRTIO_STATUS_FEATURES_OK  0x08u
#define VIRTIO_STATUS_NEEDS_RESET  0x40u
#define VIRTIO_STATUS_FAILED       0x80u

/* Descriptor flags (sec 2.7.4). */
#define VRING_DESC_F_NEXT          0x01u
#define VRING_DESC_F_WRITE         0x02u

/* virtio-blk request types (sec 5.2.6). */
#define VIRTIO_BLK_T_IN            0u   /* read  */
#define VIRTIO_BLK_T_OUT           1u   /* write */
#define VIRTIO_BLK_T_FLUSH         4u   /* flush */

#define VIRTIO_BLK_SECTOR_SIZE     512u
#define VIRTIO_BLK_QUEUE_SIZE_MAX  32768u   /* sec 2.7: max Queue Size */

/* Feature bits (sec 5.2). */
#define VIRTIO_BLK_F_RO            (1u << 5)
#define VIRTIO_BLK_F_FLUSH         (1u << 9)

/* VIRTIO_F_VERSION_1 is feature bit 32 (virtio-1.2.txt:11981); it lives
 * in the high 32-bit word, i.e. bit 0 of device_feature_select == 1. */
#define VIRTIO_F_VERSION_1_LO      (0u)
#define VIRTIO_F_VERSION_1_HI      (1u << 0)

/* BUG-0306 (A6-10): bounded used-ring poll - ~30 s at the 100 Hz PIT,
 * same budget class as the AHCI/NVMe/ATA timeout recovery paths. */
#define VIRTIO_BLK_TIMEOUT_TICKS   3000u
#define VIRTIO_PAGE_SIZE           4096u

/* Transport selector. */
#define VIRTIO_TRANSPORT_NONE      0u
#define VIRTIO_TRANSPORT_LEGACY    1u
#define VIRTIO_TRANSPORT_MODERN    2u

/* ---- on-wire structures (packed) ---- */

/* virtio-blk device config prefix (sec 5.2.4).  capacity is always
 * present; the following fields are feature-gated and unused here. */
typedef struct __attribute__((packed)) {
    u64 capacity;   /* total sectors (read-only) */
    u32 size_max;
    u32 seg_max;
} driver_block_virtio_blk_cfg_t;

/* Virtqueue descriptor (16 bytes, sec 2.7.3). */
typedef struct __attribute__((packed)) {
    u64 addr;
    u32 len;
    u16 flags;
    u16 next;
} net_virtq_desc_t;

/* Available ring header.  Followed by qsz u16 ring entries. */
typedef struct __attribute__((packed)) {
    u16 flags;
    u16 idx;
    u16 ring[1];   /* flexible placeholder; index with ring[idx % qsz] */
} net_virtq_avail_t;

/* Used ring element (8 bytes). */
typedef struct __attribute__((packed)) {
    u32 id;
    u32 len;
} net_virtq_used_elem_t;

/* Used ring header.  Followed by qsz used_elem entries. */
typedef struct __attribute__((packed)) {
    u16 flags;
    u16 idx;
    net_virtq_used_elem_t ring[1];  /* flexible placeholder */
} net_virtq_used_t;

/* Block request header (16 bytes, sec 5.2.6). */
typedef struct __attribute__((packed)) {
    u32 type;
    u32 reserved;
    u64 sector;
} driver_block_virtio_blk_outhdr_t;

/* ---- per-device state ---- */
typedef struct {
    u8   transport;        /* VIRTIO_TRANSPORT_*                        */
    u8   ready;            /* rings live + DRIVER_OK accepted           */
    /* ---- Legacy transport ---- */
    u32  io_base;          /* BAR0 I/O base (0 when Modern)             */
    /* ---- Modern transport (identity-mapped kernel VAs) ---- */
    u64  common;           /* COMMON_CFG window base                    */
    u64  notify;           /* NOTIFY_CFG window base                    */
    u64  isr;              /* ISR_CFG window base                       */
    u64  device;           /* DEVICE_CFG window base                    */
    u32  notify_off_multiplier;  /* sec 4.1.4.4                        */
    u16  queue_notify_off;       /* sec 4.1.4.3 (not a byte offset)    */
    u8   bus, dev, func;   /* PCI address (for logs / re-probe)         */
    /* ---- virtqueue ---- */
    u16  qsz;              /* negotiated queue size                     */
    void *vq_desc_raw;     /* original kmalloc pointers (for teardown)  */
    void *vq_avail_raw;
    void *vq_used_raw;
    volatile net_virtq_desc_t  *desc;
    volatile net_virtq_avail_t *avail;
    volatile net_virtq_used_t  *used;
    u16  avail_idx;        /* monotonic next slot in avail ring */
    u16  last_used_idx;    /* last seen used->idx */
    /* Per-request scratch (single-threaded; addresses must persist). */
    volatile driver_block_virtio_blk_outhdr_t hdr;
    volatile u8  status;
    /* BUG-0307 (A6-11): negotiated feature state. */
    u8  has_flush;         /* VIRTIO_BLK_F_FLUSH negotiated */
    u8  readonly;          /* VIRTIO_BLK_F_RO advertised by the device */
    u64 capacity;          /* total 512-byte sectors (sec 5.2.4) */
} driver_block_virtio_blk_dev_t;

static driver_block_virtio_blk_dev_t g_dev;

/* WP-10c audit fix: there is exactly ONE request slot (one descriptor
 * chain, one header, one status byte), so two concurrent callers would
 * overwrite each other's request and both could observe the other's
 * status byte - silent corruption under load.  The block service itself
 * takes no lock, so serialisation has to live here.  spin_lock() is
 * irqsave (core_sync.h BUG-0285) which is what a polled completion path
 * needs; the critical section never sleeps (the poll is a bounded spin),
 * so the spinlock contract holds. */
static spinlock_t g_xfer_lock;
static int g_xfer_lock_ready;

/* Forward declarations for driver_block_ops. */
static int driver_block_virtio_blk_read (driver_block_device_t *dev, u64 lba, u32 count, void *buf);
static int driver_block_virtio_blk_write(driver_block_device_t *dev, u64 lba, u32 count, const void *buf);
static int driver_block_virtio_blk_flush(driver_block_device_t *dev);
static const driver_block_ops_t driver_block_virtio_blk_ops = {
    .read  = driver_block_virtio_blk_read,
    .write = driver_block_virtio_blk_write,
    .flush = driver_block_virtio_blk_flush,
};

/* ---- helpers ---- */

/* Over-allocate then page-align, and hand the ORIGINAL pointer back to
 * the caller so teardown can kfree() it.  kmalloc returns 16-byte
 * aligned memory (heap.c, HEAP_ALIGN=16) but a virtqueue part must be
 * 16/2/4-byte aligned at minimum (sec 2.7 table) and the legacy layout
 * must start on a Queue Align boundary (4096, sec 4.1.5.1.3.1) - a page
 * aligned allocation satisfies every one of those. */
static void *kmalloc_page_aligned_tracked(u64 size, void **raw_out) {
    u8 *raw = (u8 *)kmalloc(size + VIRTIO_PAGE_SIZE);
    if (!raw) return NULL;
    uintptr_t a = (uintptr_t)raw;
    a = (a + (VIRTIO_PAGE_SIZE - 1)) & ~(uintptr_t)(VIRTIO_PAGE_SIZE - 1);
    if (raw_out) *raw_out = raw;
    return (void *)a;
}

static void driver_block_virtio_blk_log(const char *s) { screen_console_puts(s); }

static void driver_block_virtio_blk_log_pci(const char *prefix, u8 bus, u8 dev, u8 func) {
    char buf[64]; char n[20];
    strcpy(buf, prefix);
    u64_to_hex((u64)bus, n, 2); strcpy(buf + strlen(buf), n);
    strcpy(buf + strlen(buf), ":");
    u64_to_hex((u64)dev, n, 2); strcpy(buf + strlen(buf), n);
    strcpy(buf + strlen(buf), ".");
    u64_to_hex((u64)func, n, 1); strcpy(buf + strlen(buf), n);
    strcpy(buf + strlen(buf), "\n");
    driver_block_virtio_blk_log(buf);
}

/* ---- Modern MMIO accessors (sec 4.1.3.1: exact field widths) ---- */
static inline u8  vmmio_r8 (u64 base, u32 off) { return *(volatile u8  *)(uintptr_t)(base + off); }
static inline u16 vmmio_r16(u64 base, u32 off) { return *(volatile u16 *)(uintptr_t)(base + off); }
static inline u32 vmmio_r32(u64 base, u32 off) { return *(volatile u32 *)(uintptr_t)(base + off); }
/* sec 4.1.3.1: a 64-bit field is read as two 32-bit aligned accesses,
 * low half first.  There is deliberately no single-shot 64-bit reader. */
static inline u64 vmmio_r64(u64 base, u32 off) {
    u64 lo = (u64)vmmio_r32(base, off);
    u64 hi = (u64)vmmio_r32(base, off + 4);
    return lo | (hi << 32);
}
static inline void vmmio_w8 (u64 base, u32 off, u8  v) { *(volatile u8  *)(uintptr_t)(base + off) = v; }
static inline void vmmio_w16(u64 base, u32 off, u16 v) { *(volatile u16 *)(uintptr_t)(base + off) = v; }
static inline void vmmio_w32(u64 base, u32 off, u32 v) { *(volatile u32 *)(uintptr_t)(base + off) = v; }

/* sec 4.1.3.1: a 64-bit field is written as two 32-bit aligned accesses,
 * low half first.  There is deliberately no single-shot 64-bit writer. */
static inline void vmmio_w64(u64 base, u32 off, u64 v) {
    vmmio_w32(base, off,     (u32)(v & 0xFFFFFFFFu));
    vmmio_w32(base, off + 4, (u32)(v >> 32));
}

/* ---- device status (both transports) ---- */
static void virtio_blk_status_set(driver_block_virtio_blk_dev_t *d, u8 v) {
    if (d->transport == VIRTIO_TRANSPORT_MODERN)
        vmmio_w8(d->common, VCFG_DEVICE_STATUS, v);
    else
        outb((u16)(d->io_base + VIRTIO_REG_STATUS), v);
}

static u8 virtio_blk_status_get(driver_block_virtio_blk_dev_t *d) {
    if (d->transport == VIRTIO_TRANSPORT_MODERN)
        return vmmio_r8(d->common, VCFG_DEVICE_STATUS);
    return inb((u16)(d->io_base + VIRTIO_REG_STATUS));
}

/* Notify queue `qidx`.
 *  - Legacy: 16-bit write of the queue index to the notify register
 *    (v0.9.x legacy layout, sec 4.1.4.10).
 *  - Modern: 16-bit write of the queue index at
 *      notify_base + queue_notify_off * notify_off_multiplier
 *    (sec 4.1.4.4 address formula + sec 4.1.5.2 transfer size).  A
 *    multiplier of 0 means every queue shares one address. */
static void virtio_blk_notify(driver_block_virtio_blk_dev_t *d, u16 qidx) {
    if (d->transport == VIRTIO_TRANSPORT_MODERN) {
        u64 addr = d->notify +
                   (u64)d->queue_notify_off * (u64)d->notify_off_multiplier;
        *(volatile u16 *)(uintptr_t)addr = qidx;
        return;
    }
    outw((u16)(d->io_base + VIRTIO_REG_QUEUE_NOTIFY), qidx);
}

static void virtio_blk_ack_irq(driver_block_virtio_blk_dev_t *d) {
    if (d->transport == VIRTIO_TRANSPORT_MODERN) {
        /* Reading the ISR window deasserts the interrupt (sec 4.1.4.5). */
        (void)vmmio_r8(d->isr, 0);
        return;
    }
    (void)inb((u16)(d->io_base + VIRTIO_REG_ISR));
}

/* ---- Modern transport: PCI capability walk (sec 4.1.4.1) ---- */

typedef struct {
    u64 common, notify, isr, device;
    u32 notify_off_multiplier;
    u8  bus, dev, func;
    u8  have_common, have_notify, have_device;
} virtio_blk_caps_t;

/* Read `len` bytes of a BAR and make sure the CPU can dereference the
 * window.  The kernel identity-maps the first 4 GiB (core_mm_vmm.h), so
 * a BAR entirely below 4 GiB needs no mapping; anything above gets
 * explicit kernel mappings.  bus_pci_map_bars() deliberately reports
 * such BARs as unmapped (virt==0) instead of guessing. */
static int virtio_blk_map_mmio(u64 base, u64 len) {
    if (base == 0 || len == 0) return -1;
    if (base + len < 0x100000000ULL) return 0;
    {
        mem_vmm_as_t as = mem_vmm_kernel_as();
        u64 start = base & ~(u64)(VIRTIO_PAGE_SIZE - 1);
        u64 end   = (base + len + VIRTIO_PAGE_SIZE - 1) & ~(u64)(VIRTIO_PAGE_SIZE - 1);
        u64 p;
        for (p = start; p < end; p += VIRTIO_PAGE_SIZE) {
            if (mem_vmm_map_page(as, p, p, VMM_FLAG_PRESENT | VMM_FLAG_WRITE) != 0)
                return -1;
        }
    }
    return 0;
}

/* Resolve one virtio_pci_cap structure at `cap` into an MMIO window. */
static int virtio_blk_resolve_cap(u8 bus, u8 dev, u8 func, u16 cap, u64 *out_base,
                                  u32 *out_len, u8 *out_type) {
    u8  cap_len = 0, cfg_type = 0, bar = 0;
    u32 offset = 0, length = 0;

    if (bus_pci_read_config8(bus, dev, func, (u16)(cap + VPCI_CAP_LEN_OFF), &cap_len) != 0)
        return -1;
    if (bus_pci_read_config8(bus, dev, func, (u16)(cap + VPCI_CAP_TYPE_OFF), &cfg_type) != 0)
        return -1;
    if (bus_pci_read_config8(bus, dev, func, (u16)(cap + VPCI_CAP_BAR_OFF), &bar) != 0)
        return -1;
    if (cap_len < VPCI_CAP_MIN_LEN) return -1;
    if (bar > 5u) return -1;
    if (bus_pci_read_config(bus, dev, func, (u16)(cap + VPCI_CAP_OFFSET_OFF), &offset) != 0)
        return -1;
    if (bus_pci_read_config(bus, dev, func, (u16)(cap + VPCI_CAP_LENGTH_OFF), &length) != 0)
        return -1;
    if (length == 0) return -1;

    {
        const bus_pci_dev_t *pd = bus_pci_find(bus, dev, func);
        u64 bar_base;
        if (!pd) return -1;
        if (pd->bar[bar].kind != BUS_PCI_BAR_MEM32 &&
            pd->bar[bar].kind != BUS_PCI_BAR_MEM64) return -1;
        bar_base = pd->bar[bar].base;
        if (bar_base == 0) return -1;
        if (virtio_blk_map_mmio(bar_base + offset, (u64)length) != 0) return -1;
        *out_base = bar_base + offset;
        *out_len  = length;
        *out_type = cfg_type;
    }
    return 0;
}

/* Walk the PCI capability list and collect the four virtio windows the
 * Modern transport needs (sec 4.1.4.1: capability-list order is the
 * driver's preference order, so the first match of each type wins). */
static int virtio_blk_scan_caps(u8 bus, u8 dev, u8 func, virtio_blk_caps_t *out) {
    u16 status = 0;
    u8  ptr = 0;
    int hops = 0;

    memset(out, 0, sizeof(*out));
    out->bus = bus; out->dev = dev; out->func = func;

    if (bus_pci_read_config16(bus, dev, func, 0x06, &status) != 0) return -1;
    /* PCI 3.0 sec 6.7: bit 4 of the Status register advertises a
     * capability list; the list head lives in Configuration Space 0x34
     * (dword aligned, low two bits reserved). */
    if ((status & 0x0010u) == 0) return -1;
    if (bus_pci_read_config8(bus, dev, func, 0x34, &ptr) != 0) return -1;
    ptr &= 0xFCu;

    while (ptr != 0 && hops++ < 48) {
        u8 id = 0, next = 0;
        if (bus_pci_read_config8(bus, dev, func, (u16)ptr, &id) != 0) break;
        if (bus_pci_read_config8(bus, dev, func, (u16)(ptr + VPCI_CAP_NEXT_OFF), &next) != 0)
            break;
        if (id == VPCI_CAP_ID_VNDR) {
            u64 base = 0; u32 len = 0; u8 type = 0;
            if (virtio_blk_resolve_cap(bus, dev, func, (u16)ptr, &base, &len, &type) == 0) {
                switch (type) {
                case VPCI_CFG_COMMON:
                    if (!out->have_common) { out->common = base; out->have_common = 1; }
                    break;
                case VPCI_CFG_NOTIFY:
                    if (!out->have_notify) {
                        u32 mult = 0;
                        /* sec 4.1.4.4: notify_off_multiplier follows the
                         * 16-byte virtio_pci_cap structure.  Must read it
                         * before committing the window. */
                        if (len >= VPCI_NOTIFY_CAP_MIN_LEN &&
                            bus_pci_read_config(bus, dev, func,
                                (u16)(ptr + VPCI_NOTIFY_OFF_MULT_OFF), &mult) == 0) {
                            out->notify = base;
                            out->notify_off_multiplier = mult;
                            out->have_notify = 1;
                        }
                    }
                    break;
                case VPCI_CFG_ISR:
                    if (!out->isr) out->isr = base;
                    break;
                case VPCI_CFG_DEVICE:
                    if (!out->have_device) { out->device = base; out->have_device = 1; }
                    break;
                default:
                    break;
                }
            }
        }
        ptr = (u8)(next & 0xFCu);
    }

    if (out->have_common && out->have_notify && out->have_device) return 0;
    return -1;
}

/* ---- Modern transport: virtqueue allocation (sec 2.7) ----
 * Descriptor Table : 16-byte aligned, 16 * qsz
 * Available Ring   : 2-byte  aligned, 6 + 2 * qsz
 * Used Ring        : 4-byte  aligned, 6 + 8 * qsz
 * Each part is allocated page-aligned, which satisfies the table above;
 * three separate allocations keep the alignment trivial and let
 * teardown kfree each one. */
static int virtio_blk_queue_alloc_modern(driver_block_virtio_blk_dev_t *d) {
    u64 desc_bytes  = (u64)d->qsz * 16u;
    u64 avail_bytes = 6u + (u64)d->qsz * 2u;
    u64 used_bytes  = 6u + (u64)d->qsz * 8u;

    d->desc = (volatile net_virtq_desc_t *)kmalloc_page_aligned_tracked(
                  desc_bytes, &d->vq_desc_raw);
    d->avail = (volatile net_virtq_avail_t *)kmalloc_page_aligned_tracked(
                  avail_bytes, &d->vq_avail_raw);
    d->used = (volatile net_virtq_used_t *)kmalloc_page_aligned_tracked(
                  used_bytes, &d->vq_used_raw);
    if (!d->desc || !d->avail || !d->used) return -1;

    memset((void *)d->desc, 0, desc_bytes);
    memset((void *)d->avail, 0, avail_bytes);
    memset((void *)d->used, 0, used_bytes);
    return 0;
}

/* ---- Modern transport: reset and wait for the device to acknowledge.
 * sec 2.4.1: the device MUST reinitialize device status to 0 after a
 * reset; sec 2.4.2: the driver SHOULD consider a driver-initiated reset
 * complete when it reads device status as 0. */
static int virtio_blk_reset_modern(driver_block_virtio_blk_dev_t *d) {
    u64 t0;
    vmmio_w8(d->common, VCFG_DEVICE_STATUS, 0);
    t0 = core_timer_ticks();
    while (vmmio_r8(d->common, VCFG_DEVICE_STATUS) != 0) {
        if (core_timer_ticks() - t0 > VIRTIO_BLK_TIMEOUT_TICKS) return -1;
    }
    return 0;
}

/* ---- Modern transport: 8-step init (sec 3.1.1) ---- */
static int virtio_blk_init_modern(driver_block_virtio_blk_dev_t *d,
                                  const virtio_blk_caps_t *caps) {
    u64 feat_lo, feat_hi;
    u8  status;
    u16 num_queues = 0;

    d->transport = VIRTIO_TRANSPORT_MODERN;
    d->common    = caps->common;
    d->notify    = caps->notify;
    d->isr       = caps->isr;
    d->device    = caps->device;
    d->notify_off_multiplier = caps->notify_off_multiplier;

    /* Step 1: reset the device (sec 3.1.1). */
    if (virtio_blk_reset_modern(d) != 0) {
        driver_block_virtio_blk_log("virtio-blk: modern reset timeout\n");
        return -1;
    }
    /* Steps 2-3: ACKNOWLEDGE then DRIVER.  A driver MUST NOT clear a
     * status bit it has set (sec 2.1), so these accumulate. */
    virtio_blk_status_set(d, (u8)(VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER));

    /* Step 4: read the offered features (both 32-bit words) and write
     * back only the subset understood here (sec 3.1.1.1, sec 2.2.1). */
    vmmio_w32(d->common, VCFG_DEVICE_FEATURE_SELECT, 0);
    feat_lo = (u64)vmmio_r32(d->common, VCFG_DEVICE_FEATURE);
    vmmio_w32(d->common, VCFG_DEVICE_FEATURE_SELECT, 1);
    feat_hi = (u64)vmmio_r32(d->common, VCFG_DEVICE_FEATURE);

    {
        u32 want_lo = 0, want_hi = 0;
        if (feat_lo & VIRTIO_BLK_F_FLUSH) { want_lo |= VIRTIO_BLK_F_FLUSH; d->has_flush = 1; }
        if (feat_lo & VIRTIO_BLK_F_RO)    { d->readonly = 1; }
        /* sec 2.2.3: absence of VIRTIO_F_VERSION_1 is how a driver tells
         * a Legacy Device apart.  Since the capability set identified a
         * modern transport, VIRTIO_F_VERSION_1 MUST have been offered -
         * if it was not, this is not a usable modern device. */
        if ((feat_hi & VIRTIO_F_VERSION_1_HI) == 0) {
            driver_block_virtio_blk_log("virtio-blk: modern transport without VIRTIO_F_VERSION_1\n");
            virtio_blk_status_set(d, (u8)(VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_FAILED));
            return -1;
        }
        want_hi |= VIRTIO_F_VERSION_1_HI;   /* MUST accept if offered (:12031) */

        vmmio_w32(d->common, VCFG_DRIVER_FEATURE_SELECT, 0);
        vmmio_w32(d->common, VCFG_DRIVER_FEATURE, want_lo);
        vmmio_w32(d->common, VCFG_DRIVER_FEATURE_SELECT, 1);
        vmmio_w32(d->common, VCFG_DRIVER_FEATURE, want_hi);
    }

    /* Step 5: FEATURES_OK.  No feature bits may be written after this. */
    status = virtio_blk_status_get(d);
    virtio_blk_status_set(d, (u8)(status | VIRTIO_STATUS_FEATURES_OK));

    /* Step 6: re-read the status.  If the device cleared FEATURES_OK the
     * driver MUST assume the device is unusable (sec 3.1.1.1).  This is
     * the check the previous driver skipped entirely. */
    status = virtio_blk_status_get(d);
    if ((status & VIRTIO_STATUS_FEATURES_OK) == 0) {
        driver_block_virtio_blk_log("virtio-blk: device rejected FEATURES_OK\n");
        virtio_blk_status_set(d, (u8)(status | VIRTIO_STATUS_FAILED));
        return -1;
    }
    if (d->readonly)
        driver_block_virtio_blk_log("virtio-blk: device is read-only\n");

    /* Step 7: device-specific setup - queue 0. */
    num_queues = vmmio_r16(d->common, VCFG_NUM_QUEUES);
    if (num_queues == 0) {
        driver_block_virtio_blk_log("virtio-blk: device exposes no virtqueue\n");
        virtio_blk_status_set(d, (u8)(status | VIRTIO_STATUS_FAILED));
        return -1;
    }
    vmmio_w16(d->common, VCFG_QUEUE_SELECT, 0);
    d->qsz = vmmio_r16(d->common, VCFG_QUEUE_SIZE);
    if (d->qsz == 0) {
        driver_block_virtio_blk_log("virtio-blk: queue 0 unavailable\n");
        virtio_blk_status_set(d, (u8)(status | VIRTIO_STATUS_FAILED));
        return -1;
    }
    /* A driver MAY reduce the queue size; never increase it.  QEMU
     * reports 256 here - 1024 keeps the request rings comfortably long
     * without exceeding the reported size. */
    if (d->qsz > VIRTIO_BLK_QUEUE_SIZE_MAX)
        d->qsz = VIRTIO_BLK_QUEUE_SIZE_MAX;
    /* sec 2.7: Queue Size is a power of 2. */
    {
        u16 p = 1;
        while ((u16)(p << 1) != 0 && (u16)(p << 1) <= d->qsz) p = (u16)(p << 1);
        d->qsz = p;
    }
    vmmio_w16(d->common, VCFG_QUEUE_SIZE, d->qsz);

    if (virtio_blk_queue_alloc_modern(d) != 0) {
        driver_block_virtio_blk_log("virtio-blk: out of memory\n");
        virtio_blk_status_set(d, (u8)(status | VIRTIO_STATUS_FAILED));
        return -1;
    }
    d->avail_idx = 0;
    d->last_used_idx = 0;
    d->hdr.type = 0;
    d->hdr.reserved = 0;
    d->hdr.sector = 0;
    d->status = 0xFFu;

    /* sec 4.1.4.3: configure every queue field BEFORE enabling it. */
    /* sec 4.1.3.1: 64-bit fields MUST be accessed as 32-bit aligned
     * accesses; the MAY-clause only permits touching the high and low
     * halves independently, never a single 64-bit access.  Write the
     * low half first, then the high half. */
    vmmio_w64(d->common, VCFG_QUEUE_DESC,   (u64)(uintptr_t)d->desc);
    vmmio_w64(d->common, VCFG_QUEUE_DRIVER, (u64)(uintptr_t)d->avail);
    vmmio_w64(d->common, VCFG_QUEUE_DEVICE, (u64)(uintptr_t)d->used);
    d->queue_notify_off = vmmio_r16(d->common, VCFG_QUEUE_NOTIFY_OFF);
    /* sec 4.1.4.3: "The driver MUST NOT write a 0 to queue_enable." */
    vmmio_w16(d->common, VCFG_QUEUE_ENABLE, 1);

    /* Step 8: DRIVER_OK - the queue is live from here on. */
    status = virtio_blk_status_get(d);
    virtio_blk_status_set(d, (u8)(status | VIRTIO_STATUS_DRIVER_OK));
    if ((virtio_blk_status_get(d) & VIRTIO_STATUS_DRIVER_OK) == 0) {
        driver_block_virtio_blk_log("virtio-blk: device refused DRIVER_OK\n");
        virtio_blk_status_set(d, (u8)(VIRTIO_STATUS_FAILED));
        return -1;
    }
    d->ready = 1;
    return 0;
}

/* ---- Modern transport: capacity read (sec 5.2.4, sec 2.5.1) ----
 * The 64-bit capacity field MUST NOT be assumed atomic; bracket the read
 * with the config_generation count.  Both 32-bit halves are read
 * independently (sec 4.1.3.1 allows this for 64-bit fields). */
static u64 virtio_blk_capacity_modern(driver_block_virtio_blk_dev_t *d) {
    u64 lo = 0, hi = 0;
    int guard = 0;

    do {
        u8 gen_before = vmmio_r8(d->common, VCFG_CONFIG_GENERATION);
        lo = (u64)vmmio_r32(d->device, 0);
        hi = (u64)vmmio_r32(d->device, 4);
        if (gen_before == vmmio_r8(d->common, VCFG_CONFIG_GENERATION))
            return lo | (hi << 32);
    } while (++guard < 16);

    /* Generation kept moving: report the last consistent-looking pair
     * rather than looping forever during boot. */
    return lo | (hi << 32);
}

/* ---- Modern transport: teardown (sec 2.4 / sec 3.3) ----
 * A driver MUST NOT alter entries of a live virtqueue, so the device is
 * reset first and the reset is confirmed before the rings are freed. */
static void virtio_blk_teardown_modern(driver_block_virtio_blk_dev_t *d) {
    if (d->common)
        (void)virtio_blk_reset_modern(d);
    d->ready = 0;
    if (d->vq_desc_raw)  { kfree(d->vq_desc_raw);  d->vq_desc_raw = NULL; }
    if (d->vq_avail_raw) { kfree(d->vq_avail_raw); d->vq_avail_raw = NULL; }
    if (d->vq_used_raw)  { kfree(d->vq_used_raw);  d->vq_used_raw = NULL; }
    d->desc = NULL; d->avail = NULL; d->used = NULL;
}

/* ---- Legacy transport: teardown ----
 * The legacy interface has no queue-reset register; sec 2.4 device reset
 * is the only way to stop the queue, and it is what the register set
 * offers (write 0 to the status byte).  The rings are a single
 * page-aligned allocation held in vq_desc_raw. */
static void virtio_blk_teardown_legacy(driver_block_virtio_blk_dev_t *d) {
    if (d->io_base)
        virtio_blk_status_set(d, 0);
    d->ready = 0;
    if (d->vq_desc_raw) { kfree(d->vq_desc_raw); d->vq_desc_raw = NULL; }
    d->desc = NULL; d->avail = NULL; d->used = NULL;
}

/* ---- teardown dispatcher ----
 * Used on the paths where a probe succeeded but the device cannot be
 * handed to the block layer (registration failure, modern init failed
 * and we fall back).  Each transport resets the device first, per
 * sec 2.4 / sec 3.3. */
static void virtio_blk_teardown(driver_block_virtio_blk_dev_t *d) {
    if (d->transport == VIRTIO_TRANSPORT_MODERN)
        virtio_blk_teardown_modern(d);
    else if (d->transport == VIRTIO_TRANSPORT_LEGACY)
        virtio_blk_teardown_legacy(d);
    d->transport = VIRTIO_TRANSPORT_NONE;
}

/* ---- log the negotiated geometry and hand the device to the block layer ---- */
static void virtio_blk_report_and_register(u64 capacity) {
    int rc;
    {
        char buf[96]; char n[24];
        strcpy(buf, l0_tr_("storage_virtio_blk_virtio_blk_capacity"));
        u64_to_str(capacity, n); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), " sectors, transport=");
        strcpy(buf + strlen(buf),
               (g_dev.transport == VIRTIO_TRANSPORT_MODERN) ? "modern" : "legacy");
        strcpy(buf + strlen(buf), " qsz=");
        u64_to_str((u64)g_dev.qsz, n); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), "\n");
        driver_block_virtio_blk_log(buf);
    }
    g_dev.capacity = capacity;
    rc = blk_dev_add("vda", BLK_TYPE_VIRTIO, capacity,
                     VIRTIO_BLK_SECTOR_SIZE, &driver_block_virtio_blk_ops, &g_dev);
    if (rc < 0) {
        driver_block_virtio_blk_log("virtio-blk: block layer refused the device\n");
        virtio_blk_teardown(&g_dev);
    }
}

/* ---- Legacy transport: queue allocation (sec 2.7.2 layout) ----
 *   [desc table]  qsz*16   [avail] 6+qsz*2   (pad to page)   [used] 6+qsz*8
 * The whole region is one page-aligned allocation whose base goes into
 * Queue PFN as phys >> 12 (sec 4.1.5.1.3.1: Queue Align is 4096). */
static int virtio_blk_queue_alloc_legacy(driver_block_virtio_blk_dev_t *d) {
    u32 desc_size  = (u32)d->qsz * 16u;
    u32 avail_size = 6u + (u32)d->qsz * 2u;
    u32 used_off   = (desc_size + avail_size + (VIRTIO_PAGE_SIZE - 1)) &
                     ~(VIRTIO_PAGE_SIZE - 1);
    u32 used_size  = 6u + (u32)d->qsz * 8u;
    u32 total      = used_off + used_size;
    u8 *vq = (u8 *)kmalloc_page_aligned_tracked(total, &d->vq_desc_raw);
    if (!vq) return -1;
    memset(vq, 0, total);
    d->vq_avail_raw = NULL;
    d->vq_used_raw  = NULL;
    d->desc  = (volatile net_virtq_desc_t *)vq;
    d->avail = (volatile net_virtq_avail_t *)(vq + desc_size);
    d->used  = (volatile net_virtq_used_t *)(vq + used_off);
    return 0;
}

/* ---- Legacy transport: init (sec 4.1.4.10 + sec 4.1.5.1.3.1) ----
 * Verbatim behaviour of the previously verified WP-10a path, with the
 * audit fixes C1 (8-bit status write) and the shared feature logic. */
static int virtio_blk_init_legacy(driver_block_virtio_blk_dev_t *d) {
    u32 io_base = d->io_base;

    /* 1. Reset. */
    virtio_blk_status_set(d, 0);
    /* 2-3. ACK | DRIVER. */
    virtio_blk_status_set(d, (u8)(VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER));

    /* 4. Feature negotiation.  BUG-0307 (A6-11): we previously accepted
     * NO optional features yet still issued T_FLUSH requests - a
     * spec-conformant device answers those with VIRTIO_BLK_S_UNSUPP, so
     * driver_block_flush() failed on every conformant device, and a
     * read-only disk went undetected.  Read HOST_FEATURES and accept
     * exactly the two bits we act on.  (An explicit 0 write to
     * GUEST_FEATURES clears the device status on QEMU 10, so the write
     * only happens when at least one bit is accepted.)  sec 3.1.2: the
     * legacy interface has no FEATURES_OK step - the bits are simply
     * written and the device is bound by them. */
    {
        u32 host = inl((u16)(io_base + VIRTIO_REG_HOST_FEATURES));
        u32 want = 0;
        if (host & VIRTIO_BLK_F_FLUSH) { want |= VIRTIO_BLK_F_FLUSH; d->has_flush = 1; }
        if (host & VIRTIO_BLK_F_RO)    { d->readonly = 1; }
        if (want)
            outl((u16)(io_base + VIRTIO_REG_GUEST_FEATURES), want);
        if (d->readonly)
            driver_block_virtio_blk_log("virtio-blk: device is read-only\n");
    }

    /* 5. Select queue 0, read size.  (WP-10a: DRIVER_OK is set only
     * AFTER the queue is live -- setting it before the queue is active
     * makes QEMU refuse to process requests.) */
    outw((u16)(io_base + VIRTIO_REG_QUEUE_SELECT), 0);
    {
        u32 qsz = inl((u16)(io_base + VIRTIO_REG_QUEUE_SIZE));
        if (qsz == 0 || qsz > VIRTIO_BLK_QUEUE_SIZE_MAX) {
            driver_block_virtio_blk_log("virtio-blk: invalid queue size\n");
            virtio_blk_status_set(d, VIRTIO_STATUS_FAILED);
            return -1;
        }
        d->qsz = (u16)qsz;
    }

    /* 6. Allocate the legacy page-aligned layout. */
    if (virtio_blk_queue_alloc_legacy(d) != 0) {
        driver_block_virtio_blk_log("virtio-blk: out of memory\n");
        virtio_blk_status_set(d, VIRTIO_STATUS_FAILED);
        return -1;
    }
    d->avail_idx = 0;
    d->last_used_idx = 0;
    d->hdr.type = 0;
    d->hdr.reserved = 0;
    d->hdr.sector = 0;
    d->status = 0xFFu;

    /* 7. Write PFN to activate the queue (sec 4.1.5.1.3.1). */
    outl((u16)(io_base + VIRTIO_REG_QUEUE_PFN), (u32)((u64)(uintptr_t)d->desc >> 12));

    /* 8. Queue live -> DRIVER_OK.
     * C1 AUDIT FIX: this used to be outl(io_base + 0x12, 0x07), a 32-bit
     * cycle against an 8-bit field (sec 4.1.3.1) that also stomped the
     * ISR byte at 0x13 and the first two bytes of the native-endian
     * capacity field at 0x14.  Status is 8 bits wide - always outb(). */
    virtio_blk_status_set(d, (u8)(VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
                                 VIRTIO_STATUS_DRIVER_OK));
    d->ready = 1;
    return 0;
}

/* ---- Legacy transport: capacity read (sec 2.5.3, sec 5.2.4) ----
 * The legacy device-specific config lives at I/O offset 0x14 when MSI-X
 * is off (verified empirically: 0x14 returns the low 32 bits of
 * capacity).  Legacy config is the guest's native endian (sec 2.5.3);
 * x86_64 native is little-endian, which is what these port reads give.
 * WP-10a: was 0x64, which read past the config area and returned 0. */
static u64 virtio_blk_capacity_legacy(driver_block_virtio_blk_dev_t *d) {
    u32 cap_lo = inl((u16)(d->io_base + VIRTIO_REG_DEV_CFG + 0));
    u32 cap_hi = inl((u16)(d->io_base + VIRTIO_REG_DEV_CFG + 4));
    return (u64)cap_lo | ((u64)cap_hi << 32);
}

/* ---- request submission (transport-independent) ----
 * type      : VIRTIO_BLK_T_IN (read) / T_OUT (write) / T_FLUSH.
 * sector    : starting LBA.
 * data_buf  : identity-mapped buffer of `data_len` bytes (512*count).
 *             May be NULL for T_FLUSH (data_len 0, no data descriptor).
 * data_len  : number of bytes to transfer.
 * Returns 0 on success, -1 on device error.
 *
 * Descriptor order per sec 2.7.4.2: the device-readable header comes
 * first, the device-writable status last; for a read the data buffer is
 * device-writable and sits between them, for a write it is
 * device-readable and also sits between them. */
static int driver_block_virtio_blk_xfer_locked(driver_block_virtio_blk_dev_t *d, u32 type, u64 sector,
                           void *data_buf, u32 data_len) {
    /* Build the request header (sec 5.2.6). */
    d->hdr.type     = type;
    d->hdr.reserved = 0;
    d->hdr.sector   = sector;
    d->status       = 0xFFu;

    u64 hdr_phys    = (u64)(uintptr_t)(void *)&d->hdr;
    u64 status_phys = (u64)(uintptr_t)(void *)&d->status;

    if (type == VIRTIO_BLK_T_FLUSH) {
        /* Flush: header + status only (no data descriptor). */
        d->desc[0].addr  = hdr_phys;
        d->desc[0].len   = (u32)sizeof(driver_block_virtio_blk_outhdr_t);
        d->desc[0].flags = VRING_DESC_F_NEXT;
        d->desc[0].next  = 1;

        d->desc[1].addr  = status_phys;
        d->desc[1].len   = 1;
        d->desc[1].flags = VRING_DESC_F_WRITE;
        d->desc[1].next  = 0;
    } else {
        u64 data_phys   = (u64)(uintptr_t)data_buf;

        /* Descriptor 0: header (device reads from memory). */
        d->desc[0].addr  = hdr_phys;
        d->desc[0].len   = (u32)sizeof(driver_block_virtio_blk_outhdr_t);
        d->desc[0].flags = VRING_DESC_F_NEXT;
        d->desc[0].next  = 1;

        /* Descriptor 1: data buffer.
         *  - read  (T_IN):  device writes to memory -> set WRITE flag.
         *  - write (T_OUT): device reads from memory -> no WRITE flag. */
        d->desc[1].addr  = data_phys;
        d->desc[1].len   = data_len;
        d->desc[1].flags = (u16)(VRING_DESC_F_NEXT |
                                 (type == VIRTIO_BLK_T_IN ? VRING_DESC_F_WRITE : 0));
        d->desc[1].next  = 2;

        /* Descriptor 2: 1-byte status (device always writes to memory). */
        d->desc[2].addr  = status_phys;
        d->desc[2].len   = 1;
        d->desc[2].flags = VRING_DESC_F_WRITE;
        d->desc[2].next  = 0;
    }

    /* Publish the chain head (descriptor 0) to the avail ring. */
    {
        u16 idx = d->avail_idx;
        u16 *ring_base = (u16 *)((u8 *)d->avail + 4);
        ring_base[idx % d->qsz] = 0;

        /* sec 2.7: the driver MUST perform a suitable memory barrier
         * before the idx update so the device sees the descriptor and
         * ring entry writes above.  A volatile asm barrier prevents the
         * compiler from reordering and outl/serialising MMIO writes give
         * the store ordering on x86. */
        __asm__ volatile("" ::: "memory");
        d->avail->idx = (u16)(idx + 1);
        d->avail_idx  = (u16)(idx + 1);
    }

    /* Notify the queue (transport-specific address + 16-bit index). */
    virtio_blk_notify(d, 0);

    /* Poll the used ring until the device advances its idx.
     * BUG-0306 (A6-10): bounded wait - the open-ended spin hung the whole
     * machine whenever the device stopped completing requests. */
    {
        u64 t0 = core_timer_ticks();
        while (d->last_used_idx == d->used->idx) {
            if (core_timer_ticks() - t0 > VIRTIO_BLK_TIMEOUT_TICKS) {
                driver_block_virtio_blk_log("virtio-blk: used-ring poll timeout\n");
                virtio_blk_ack_irq(d);
                return -1;
            }
        }
    }
    /* sec 2.7: reading used->idx requires a barrier before consuming the
     * device-written entries. */
    __asm__ volatile("" ::: "memory");
    d->last_used_idx = d->used->idx;

    virtio_blk_ack_irq(d);

    /* status byte == 0 means success per virtio-blk spec (sec 5.2.6). */
    return (d->status == 0) ? 0 : -1;
}

/* Serialise every request: the driver owns exactly one descriptor chain
 * and one status byte (see g_xfer_lock).  spin_lock() is irqsave, and the
 * body below never sleeps - it polls the used ring with a bounded
 * deadline - so this satisfies core_sync.h's spinlock contract. */
static int driver_block_virtio_blk_xfer(driver_block_virtio_blk_dev_t *d, u32 type, u64 sector,
                           void *data_buf, u32 data_len) {
    int rc;
    if (!g_xfer_lock_ready) return -1;
    spin_lock(&g_xfer_lock);
    rc = driver_block_virtio_blk_xfer_locked(d, type, sector, data_buf, data_len);
    spin_unlock(&g_xfer_lock);
    return rc;
}

/* ---- driver_block_ops ---- */

static int driver_block_virtio_blk_read(driver_block_device_t *dev, u64 lba, u32 count, void *buf) {
    driver_block_virtio_blk_dev_t *d = (driver_block_virtio_blk_dev_t *)dev->priv;
    if (!d || !d->ready) return -1;
    if (count == 0) return 0;
    /* BUG-0308 (A6-12): count * 512 must be computed in 64 bits - a u32
     * product wrapped for count >= 2^23 and the truncated request completed
     * with status 0 while transferring far less data. Refuse instead of
     * silently short-changing the caller. */
    u64 bytes = (u64)count * VIRTIO_BLK_SECTOR_SIZE;
    if (bytes > 0xFFFFFFFFull) return -1;
    /* Refuse I/O beyond the medium: a wrapped or over-long request would
     * otherwise be handed to the device and surface as a protocol error
     * far away from the caller that made the mistake.  Overflow-safe
     * form of lba + count <= capacity. */
    if (d->capacity && (lba >= d->capacity || count > d->capacity - lba))
        return -1;
    return driver_block_virtio_blk_xfer(d, VIRTIO_BLK_T_IN, lba, buf, (u32)bytes);
}

static int driver_block_virtio_blk_write(driver_block_device_t *dev, u64 lba, u32 count, const void *buf) {
    driver_block_virtio_blk_dev_t *d = (driver_block_virtio_blk_dev_t *)dev->priv;
    if (!d || !d->ready) return -1;
    if (count == 0) return 0;
    if (d->readonly) {
        driver_block_virtio_blk_log("virtio-blk: write rejected (device is read-only)\n");
        return -1;
    }
    /* Cast away const: the device reads from this memory during a write
     * request, so we never mutate it. */
    u64 bytes = (u64)count * VIRTIO_BLK_SECTOR_SIZE;   /* BUG-0308 */
    if (bytes > 0xFFFFFFFFull) return -1;
    /* Same capacity gate as the read path (see above). */
    if (d->capacity && (lba >= d->capacity || count > d->capacity - lba))
        return -1;
    return driver_block_virtio_blk_xfer(d, VIRTIO_BLK_T_OUT, lba, (void *)buf, (u32)bytes);
}

/* WP-10a: flush hook - issue VIRTIO_BLK_T_FLUSH. */
static int driver_block_virtio_blk_flush(driver_block_device_t *dev) {
    driver_block_virtio_blk_dev_t *d = (driver_block_virtio_blk_dev_t *)dev->priv;
    if (!d || !d->ready) return -1;
    /* BUG-0307 (A6-11): FLUSH is only issued when VIRTIO_BLK_F_FLUSH was
     * actually negotiated; without it a conformant device answers
     * VIRTIO_BLK_S_UNSUPP and every flush failed. No negotiated flush
     * means the device has no flush barrier to honour - a no-op. */
    if (!d->has_flush) return 0;
    return driver_block_virtio_blk_xfer(d, VIRTIO_BLK_T_FLUSH, 0, NULL, 0);
}

/* ---- PCI probe (VIRTIO 1.2 sec 4.1.2 / 4.1.2.2) ----
 * sec 4.1.2: "Any PCI device with PCI Vendor ID 0x1AF4, and PCI Device ID
 * 0x1000 through 0x107F inclusive is a virtio device"; for the
 * 0x1040..0x107F range the device type is (Device ID - 0x1040), so
 * virtio-blk (type 2) is 0x1042.  sec 4.1.2.2: "Drivers for device types
 * listed in section 4.1.2 MUST match devices with the PCI Vendor ID
 * 0x1AF4 and the Transitional PCI Device ID" - for block that is
 * 0x1001 - "Drivers MUST match any PCI Revision ID value."
 *
 * driver_pci_find_device() only does an exact (vendor,device) match, so
 * this walk enumerates the bus once and filters by hand.  Returns 0 and
 * fills `*out_type` (1 = modern transport, 0 = legacy/transitional) on
 * success, -1 when no virtio-blk function is present. */
static int virtio_blk_pci_find(u8 *bus, u8 *dev, u8 *func, u8 *out_modern) {
    int n, i;

    if (bus_pci_count() == 0) (void)bus_pci_enumerate();
    n = bus_pci_count();
    for (i = 0; i < n; i++) {
        const bus_pci_dev_t *pd = bus_pci_device(i);
        u16 did;
        if (!pd) continue;
        if (pd->vendor_id != 0x1AF4u) continue;
        did = pd->device_id;
        /* Non-transitional / modern form: 0x1040..0x107F, type in low
         * bits (sec 4.1.2).  Any Revision ID accepted (4.1.2.2). */
        if (did >= 0x1040u && did <= 0x107Fu) {
            if ((u16)(did - 0x1040u) != 2u) continue;   /* block = type 2 */
            *bus = pd->bus; *dev = pd->dev; *func = pd->func;
            *out_modern = 1;
            return 0;
        }
        /* Transitional form: 0x1001 is virtio-blk (sec 4.1.2.2). */
        if (did == 0x1001u) {
            *bus = pd->bus; *dev = pd->dev; *func = pd->func;
            *out_modern = 0;
            return 0;
        }
    }
    return -1;
}

/* ---- init ---- */

void driver_block_virtio_blk_init(void) {
    u8 bus = 0, dev = 0, func = 0, id_is_modern = 0;

    /* The request slot is serialised from the first possible use onwards
     * (see g_xfer_lock).  spin_init() is idempotent-safe here: it is
     * called before any device is registered, so no caller can race it. */
    spin_init(&g_xfer_lock);
    g_xfer_lock_ready = 1;

    if (virtio_blk_pci_find(&bus, &dev, &func, &id_is_modern) != 0) {
        driver_block_virtio_blk_log("virtio-blk: no virtio-blk PCI function found "
                                    "(vendor 0x1AF4, device 0x1040-0x107F / 0x1001)\n");
        return;
    }
    driver_block_virtio_blk_log_pci("virtio-blk: found at ", bus, dev, func);

    /* Enable bus mastering + I/O + MEM decode (PCI 3.0 sec 6.2.4). */
    driver_pci_enable_device(bus, dev, func);

    memset(&g_dev, 0, sizeof(g_dev));
    g_dev.transport = VIRTIO_TRANSPORT_NONE;
    g_dev.bus = bus; g_dev.dev = dev; g_dev.func = func;

    /* ---- Try the Modern transport first when the capability set is
     * present.  A transitional device (ID 0x1001) can expose both the
     * legacy I/O window and the modern capabilities; the modern
     * transport is preferred because it is the specified one. ---- */
    {
        virtio_blk_caps_t caps;
        if (virtio_blk_scan_caps(bus, dev, func, &caps) == 0) {
            driver_block_virtio_blk_log("virtio-blk: modern transport (PCI capabilities)\n");
            if (virtio_blk_init_modern(&g_dev, &caps) == 0) {
                u64 capacity = virtio_blk_capacity_modern(&g_dev);
                if (capacity == 0xFFFFFFFFFFFFFFFFULL) {
                    driver_block_virtio_blk_log("virtio-blk: WARNING: capacity read failed\n");
                    capacity = 0;
                }
                virtio_blk_report_and_register(capacity);
                return;
            }
            /* Modern init failed; fall through to the legacy path so a
             * transitional device still works. */
            driver_block_virtio_blk_log("virtio-blk: modern init failed, trying legacy\n");
            virtio_blk_teardown_modern(&g_dev);
            memset(&g_dev, 0, sizeof(g_dev));
            g_dev.transport = VIRTIO_TRANSPORT_NONE;
            g_dev.bus = bus; g_dev.dev = dev; g_dev.func = func;
        } else if (id_is_modern) {
            /* Non-transitional ID but no usable capability set: this is
             * a modern-only device we cannot drive.  Probe honestly
             * instead of writing to a legacy window that does not
             * exist. */
            driver_block_virtio_blk_log("virtio-blk: modern-only device without usable "
                                        "PCI capabilities, not supported\n");
            return;
        }
    }

    /* ---- Legacy transport (sec 4.1.4.10). ---- */
    /* BAR0 = I/O base.  Legacy virtio exposes its register window as I/O
     * space (virtio 1.0 legacy interface, 4.1.2.1: BAR0 for the legacy
     * layout).  A memory BAR0 here means there is no legacy window. */
    if ((driver_pci_read_config(bus, dev, func, 0x10) & 0x1) == 0) {
        screen_console_puts(l0_tr_("storage_virtio_blk_virtio_blk_bar_is_not_i_o_space"));
        return;
    }
    {
        u32 io_base = driver_pci_read_bar(bus, dev, func, 0);
        if (io_base == 0) {
            driver_block_virtio_blk_log("virtio-blk: BAR0 invalid\n");
            return;
        }
        g_dev.io_base = io_base;
    }
    g_dev.transport = VIRTIO_TRANSPORT_LEGACY;
    driver_block_virtio_blk_log("virtio-blk: legacy transport (I/O BAR0)\n");

    if (virtio_blk_init_legacy(&g_dev) != 0)
        return;

    {
        u64 capacity = virtio_blk_capacity_legacy(&g_dev);
        /* P1-26 FIX: if capacity reads as all-ones, the device config is
         * not accessible via legacy I/O. Fall back to 0 (unknown). */
        if (capacity == 0xFFFFFFFFFFFFFFFFULL) {
            driver_block_virtio_blk_log("virtio-blk: WARNING: capacity read failed "
                                        "(legacy config not available?)\n");
            capacity = 0;
        }
        virtio_blk_report_and_register(capacity);
    }
}


/* ---- WP-10c: GB-level stress with byte-exact verification ----
 *
 * Rationale: "read 1 MiB and it passed" is not compatibility.  This walks
 * the whole requested range in `chunk_kb` pieces through the device's OWN
 * path (driver_block_write_sectors_raw / read_sectors_raw, i.e. the
 * virtio-blk driver ops, no cache), then re-reads every byte and compares.
 * The same routine serves both transports, so the Modern and the Legacy
 * code paths are held to the same evidence standard.
 *
 * The pattern uses the absolute LBA, not the in-chunk offset, so a driver
 * that silently re-writes the same chunk address - or drops part of a
 * multi-sector request - produces a mismatch instead of a clean pass.
 */
static void virtio_blk_stress_rate(const char *label, u64 bytes, u64 ticks) {
    char b[128]; char n[24];
    strcpy(b, label);
    if (ticks == 0) {
        strcpy(b + strlen(b), " (too fast to time)\n");
        screen_console_puts(b);
        return;
    }
    /* ticks are 100 Hz; KiB/s = bytes * 100 / 1024 / ticks */
    {
        u64 kibs = (bytes * 100u) / (1024u * ticks);
        u64 tenths = (kibs * 10u) / 1024u;
        u64_to_str(ticks, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " ticks  ");
        u64_to_str(kibs, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " KiB/s  ");
        u64_to_str(tenths / 10u, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), ".");
        u64_to_str(tenths % 10u, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " MiB/s\n");
        screen_console_puts(b);
    }
}

int driver_block_virtio_blk_stress(int dev_index, u64 total_bytes, u32 chunk_kb) {
    driver_block_device_t *d = driver_block_get_device(dev_index);
    u8 *buf;
    u64 chunk_bytes, sectors_per_chunk, total_sectors, lba;
    u64 t0, t1;
    int fails = 0, verify_bad = 0;

    if (!d) {
        screen_console_puts("virtio_blk_stress: no such device\n");
        return 1;
    }
    if (d->type != BLK_TYPE_VIRTIO) {
        screen_console_puts("virtio_blk_stress: device is not virtio-blk\n");
        return 1;
    }
    if (!g_dev.ready) {
        screen_console_puts("virtio_blk_stress: driver not ready\n");
        return 1;
    }
    if (chunk_kb == 0u) chunk_kb = 64u;
    chunk_bytes = (u64)chunk_kb * 1024u;
    sectors_per_chunk = chunk_bytes / VIRTIO_BLK_SECTOR_SIZE;
    if (sectors_per_chunk == 0u) {
        screen_console_puts("virtio_blk_stress: chunk too small\n");
        return 1;
    }
    total_sectors = total_bytes / VIRTIO_BLK_SECTOR_SIZE;
    if (total_sectors == 0u || total_sectors > d->sectors) {
        /* Refuse rather than silently truncate: a throughput figure for a
         * transfer that did not happen is worse than no figure. */
        char b[128]; char n[24];
        strcpy(b, "virtio_blk_stress: requested ");
        u64_to_str(total_sectors, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " sectors, device has ");
        u64_to_str(d->sectors, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "\n");
        screen_console_puts(b);
        return 1;
    }

    buf = (u8 *)kmalloc(chunk_bytes);
    if (!buf) {
        screen_console_puts("virtio_blk_stress: out of memory\n");
        return 1;
    }

    {
        char b[160]; char n[24];
        strcpy(b, "virtio_blk_stress: dev=");
        strcpy(b + strlen(b), d->name);
        strcpy(b + strlen(b), " bytes=");
        u64_to_str(total_bytes, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " chunk=");
        u64_to_str((u64)chunk_kb, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "K transport=");
        strcpy(b + strlen(b),
               (g_dev.transport == VIRTIO_TRANSPORT_MODERN) ? "modern" : "legacy");
        strcpy(b + strlen(b), " qsz=");
        u64_to_str((u64)g_dev.qsz, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "\n");
        screen_console_puts(b);
    }

    /* ---- write pass: pattern is a function of the ABSOLUTE LBA ---- */
    lba = 0;
    t0 = core_timer_ticks();
    while (lba < total_sectors) {
        u32 n = (u32)((total_sectors - lba > sectors_per_chunk)
                      ? sectors_per_chunk : (total_sectors - lba));
        u64 i;
        for (i = 0; i < (u64)n * VIRTIO_BLK_SECTOR_SIZE; i++)
            buf[i] = (u8)(((lba + i / VIRTIO_BLK_SECTOR_SIZE) * 7u + i) ^ 0xA5u);
        if (driver_block_write_sectors_raw(dev_index, lba, n, buf) != 0) {
            char b[96]; char nn[24];
            strcpy(b, "virtio_blk_stress: write FAILED at lba=");
            u64_to_str(lba, nn); strcpy(b + strlen(b), nn);
            strcpy(b + strlen(b), "\n");
            screen_console_puts(b);
            fails++;
            break;
        }
        lba += n;
    }
    t1 = core_timer_ticks();
    if (fails == 0) virtio_blk_stress_rate("virtio_blk_stress: write ", total_bytes, t1 - t0);

    /* ---- read pass + FULL byte-exact verify ---- */
    if (fails == 0) {
        u64 t2 = core_timer_ticks();
        lba = 0;
        while (lba < total_sectors) {
            u32 n = (u32)((total_sectors - lba > sectors_per_chunk)
                          ? sectors_per_chunk : (total_sectors - lba));
            u64 i;
            memset(buf, 0, chunk_bytes);
            if (driver_block_read_sectors_raw(dev_index, lba, n, buf) != 0) {
                char b[96]; char nn[24];
                strcpy(b, "virtio_blk_stress: read FAILED at lba=");
                u64_to_str(lba, nn); strcpy(b + strlen(b), nn);
                strcpy(b + strlen(b), "\n");
                screen_console_puts(b);
                fails++;
                break;
            }
            for (i = 0; i < (u64)n * VIRTIO_BLK_SECTOR_SIZE; i++) {
                if (buf[i] != (u8)(((lba + i / VIRTIO_BLK_SECTOR_SIZE) * 7u + i) ^ 0xA5u)) {
                    char b[128]; char nn[24];
                    strcpy(b, "virtio_blk_stress: MISMATCH lba=");
                    u64_to_str(lba + i / VIRTIO_BLK_SECTOR_SIZE, nn);
                    strcpy(b + strlen(b), nn);
                    strcpy(b + strlen(b), " offset=");
                    u64_to_str(i % VIRTIO_BLK_SECTOR_SIZE, nn);
                    strcpy(b + strlen(b), nn);
                    strcpy(b + strlen(b), " got=");
                    u64_to_hex((u64)buf[i], nn, 2); strcpy(b + strlen(b), nn);
                    strcpy(b + strlen(b), " want=");
                    u64_to_hex((u64)(u8)(((lba + i / VIRTIO_BLK_SECTOR_SIZE) * 7u + i) ^ 0xA5u), nn, 2);
                    strcpy(b + strlen(b), nn);
                    strcpy(b + strlen(b), "\n");
                    screen_console_puts(b);
                    verify_bad = 1;
                    break;
                }
            }
            if (verify_bad) break;
            lba += n;
        }
        {
            u64 t3 = core_timer_ticks();
            if (!verify_bad)
                virtio_blk_stress_rate("virtio_blk_stress: read  ", total_bytes, t3 - t2);
        }
    }

    screen_console_puts(verify_bad ? "virtio_blk_stress: verify FAIL\n"
                                   : "virtio_blk_stress: verify OK\n");
    if (verify_bad) fails++;

    /* ---- boundary probes: a driver that only ever sees legal requests
     * has not proven it rejects illegal ones.  None of these may panic. */
    if (d->sectors > 0) {
        u8 *probe = (u8 *)kmalloc(VIRTIO_BLK_SECTOR_SIZE);
        if (probe) {
            int rc;
            rc = driver_block_read_sectors_raw(dev_index, d->sectors, 1, probe);
            if (rc == 0) {
                screen_console_puts("virtio_blk_stress: bounds read past end ACCEPTED (bad)\n");
                fails++;
            } else {
                screen_console_puts("virtio_blk_stress: bounds read past end rejected\n");
            }
            rc = driver_block_write_sectors_raw(dev_index, d->sectors, 1, probe);
            if (rc == 0) {
                screen_console_puts("virtio_blk_stress: bounds write past end ACCEPTED (bad)\n");
                fails++;
            } else {
                screen_console_puts("virtio_blk_stress: bounds write past end rejected\n");
            }
            kfree(probe);
        }
    }

    /* ---- flush closure ---- */
    if (g_dev.has_flush) {
        if (driver_block_virtio_blk_flush(d) == 0)
            screen_console_puts("virtio_blk_stress: flush OK\n");
        else {
            screen_console_puts("virtio_blk_stress: flush FAILED\n");
            fails++;
        }
    } else {
        screen_console_puts("virtio_blk_stress: no FLUSH negotiated (skipped)\n");
    }

    kfree(buf);
    if (fails == 0)
        screen_console_puts("virtio_blk_stress: PASS\n");
    else
        screen_console_puts("virtio_blk_stress: FAIL\n");
    return fails == 0 ? 0 : 1;
}


/* ---- WP-10c: sustained CONCURRENT stress ----
 *
 * The single-request slot is serialised by g_xfer_lock, but "serialised by
 * a lock" is a claim that has to be demonstrated, not asserted.  This runs
 * `nthreads` real kernel threads against disjoint LBA ranges at the same
 * time; each thread writes its own pattern, reads it back and compares
 * every byte.  Any interleaving that clobbered a neighbour's request
 * would show up as a mismatch (or as a status byte stolen from another
 * request), so a clean pass is direct evidence of zero corruption.
 *
 * Ranges are disjoint by construction, so a mismatch can only come from
 * the driver, never from two threads writing the same sector. */

#define VIRTIO_CONC_MAX_THREADS 8

typedef struct {
    int      dev_index;
    u64      base_lba;
    u32      sectors;
    u32      rounds;
    u8       seed;
    volatile int done;      /* set to 1 by the worker when finished */
    volatile int fails;     /* per-worker failure count              */
} virtio_conc_worker_t;

static virtio_conc_worker_t g_conc_workers[VIRTIO_CONC_MAX_THREADS];
static volatile int g_conc_finished;

static void virtio_conc_worker(void *arg) {
    virtio_conc_worker_t *w = (virtio_conc_worker_t *)arg;
    u64 bytes = (u64)w->sectors * VIRTIO_BLK_SECTOR_SIZE;
    u8 *buf = (u8 *)kmalloc(bytes);
    u32 r;

    if (!buf) {
        w->fails = 1;
        w->done = 1;
        g_conc_finished++;
        return;
    }
    for (r = 0; r < w->rounds; r++) {
        u64 lba = w->base_lba + (u64)r * w->sectors;
        u64 i;
        for (i = 0; i < bytes; i++)
            buf[i] = (u8)(((lba + i / VIRTIO_BLK_SECTOR_SIZE) * 13u + i) ^ w->seed);
        if (driver_block_write_sectors_raw(w->dev_index, lba, w->sectors, buf) != 0) {
            w->fails++;
            break;
        }
        memset(buf, 0, bytes);
        if (driver_block_read_sectors_raw(w->dev_index, lba, w->sectors, buf) != 0) {
            w->fails++;
            break;
        }
        for (i = 0; i < bytes; i++) {
            if (buf[i] != (u8)(((lba + i / VIRTIO_BLK_SECTOR_SIZE) * 13u + i) ^ w->seed)) {
                w->fails++;
                break;
            }
        }
        if (w->fails) break;
    }
    kfree(buf);
    w->done = 1;
    g_conc_finished++;
}

int driver_block_virtio_blk_concurrency_test(int dev_index, u32 chunk_kb,
                                             u32 megabytes, u32 nthreads) {
    driver_block_device_t *d = driver_block_get_device(dev_index);
    u64 chunk_bytes, sectors_per_chunk, total_sectors, usable, per_thread;
    u32 rounds;
    u64 t0, t1, bytes_moved = 0;
    int fails = 0;
    u32 i;

    if (!d) {
        screen_console_puts("virtio_blk_conc: no such device\n");
        return 1;
    }
    if (d->type != BLK_TYPE_VIRTIO) {
        screen_console_puts("virtio_blk_conc: device is not virtio-blk\n");
        return 1;
    }
    if (!g_dev.ready) {
        screen_console_puts("virtio_blk_conc: driver not ready\n");
        return 1;
    }
    if (chunk_kb == 0u) chunk_kb = 64u;
    if (nthreads == 0u) nthreads = 4u;
    if (nthreads > VIRTIO_CONC_MAX_THREADS) nthreads = VIRTIO_CONC_MAX_THREADS;

    chunk_bytes = (u64)chunk_kb * 1024u;
    sectors_per_chunk = chunk_bytes / VIRTIO_BLK_SECTOR_SIZE;
    if (sectors_per_chunk == 0u) sectors_per_chunk = 1u;
    chunk_bytes = sectors_per_chunk * VIRTIO_BLK_SECTOR_SIZE;

    /* Reserve the first 1 MiB (4000-odd sectors) for the boot image and
     * partition table; the stress region starts after it. */
    total_sectors = d->sectors;
    if (total_sectors < 4096u + (u64)nthreads * sectors_per_chunk) {
        screen_console_puts("virtio_blk_conc: device too small for the requested layout\n");
        return 1;
    }
    usable = total_sectors - 4096u;
    rounds = (u32)(((u64)megabytes * 1024u * 1024u) / (chunk_bytes * nthreads));
    if (rounds == 0u) rounds = 1u;
    per_thread = (u64)rounds * sectors_per_chunk;
    if (per_thread * nthreads > usable) {
        /* Shrink the round count rather than writing over another
         * thread's range or past the end of the device. */
        rounds = (u32)(usable / ((u64)sectors_per_chunk * nthreads));
        if (rounds == 0u) {
            screen_console_puts("virtio_blk_conc: not enough space for a concurrent run\n");
            return 1;
        }
        per_thread = (u64)rounds * sectors_per_chunk;
    }

    {
        char b[170]; char n[24];
        strcpy(b, "virtio_blk_conc: dev=");
        strcpy(b + strlen(b), d->name);
        strcpy(b + strlen(b), " threads=");
        u64_to_str((u64)nthreads, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " chunk=");
        u64_to_str((u64)chunk_kb, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "K rounds=");
        u64_to_str((u64)rounds, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " transport=");
        strcpy(b + strlen(b),
               (g_dev.transport == VIRTIO_TRANSPORT_MODERN) ? "modern" : "legacy");
        strcpy(b + strlen(b), "\n");
        screen_console_puts(b);
    }

    /* Lay the workers out over disjoint LBA ranges. */
    g_conc_finished = 0;
    memset(g_conc_workers, 0, sizeof(g_conc_workers));
    for (i = 0; i < nthreads; i++) {
        g_conc_workers[i].dev_index = dev_index;
        g_conc_workers[i].base_lba  = 4096u + (u64)i * per_thread;
        g_conc_workers[i].sectors   = (u32)sectors_per_chunk;
        g_conc_workers[i].rounds    = rounds;
        g_conc_workers[i].seed     = (u8)(0x11u + i * 0x37u);
        g_conc_workers[i].fails     = 0;
        g_conc_workers[i].done      = 0;
    }

    t0 = core_timer_ticks();
    /* Start every worker BEFORE waiting on any of them: that is what makes
     * the run concurrent instead of round-robin. */
    for (i = 0; i < nthreads; i++) {
        char name[16];
        strcpy(name, "vblk-conc");
        if (core_kthread_create(virtio_conc_worker, &g_conc_workers[i],
                                name, TASK_PRIO_DEFAULT) < 0) {
            char b[96]; char n[24];
            strcpy(b, "virtio_blk_conc: could not create worker ");
            u64_to_str((u64)i, n); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), "\n");
            screen_console_puts(b);
            fails++;
            nthreads = i;   /* only wait on the ones that started */
            break;
        }
    }

    /* Wait for completion.  A bounded wait keeps a stuck device from
     * hanging the shell: the deadline is 16x the single-request budget. */
    {
        u64 deadline = core_timer_ticks() + (u64)VIRTIO_BLK_TIMEOUT_TICKS * 16u;
        while (g_conc_finished < (int)nthreads) {
            if (core_timer_ticks() > deadline) {
                screen_console_puts("virtio_blk_conc: worker timeout\n");
                fails++;
                break;
            }
            core_sched_yield();
        }
    }
    t1 = core_timer_ticks();

    for (i = 0; i < nthreads; i++) {
        char b[112]; char n[24];
        if (g_conc_workers[i].fails == 0) continue;
        strcpy(b, "virtio_blk_conc: worker ");
        u64_to_str((u64)i, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " FAILED (lba base=");
        u64_to_str(g_conc_workers[i].base_lba, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), ")\n");
        screen_console_puts(b);
        fails++;
    }

    /* Every worker wrote AND read back its range: two transfers. */
    bytes_moved = (u64)nthreads * per_thread * VIRTIO_BLK_SECTOR_SIZE * 2u;
    if (fails == 0)
        virtio_blk_stress_rate("virtio_blk_conc: io ", bytes_moved, t1 - t0);

    {
        char b[140]; char n[24];
        strcpy(b, "virtio_blk_conc: threads=");
        u64_to_str((u64)nthreads, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " completed=");
        u64_to_str((u64)g_conc_finished, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " bytes_verified=");
        u64_to_str((u64)nthreads * per_thread * VIRTIO_BLK_SECTOR_SIZE, n);
        strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "\n");
        screen_console_puts(b);
    }

    if (fails == 0)
        screen_console_puts("virtio_blk_conc: PASS (zero corruption under concurrency)\n");
    else
        screen_console_puts("virtio_blk_conc: FAIL\n");
    return fails == 0 ? 0 : 1;
}

/* ---- v2.0.0 file-local driver identity (collected at boot) ---- */
static int blk_probe_virtio_blk(void) { driver_block_virtio_blk_init(); return 0; }
static const blk_drv_ops_t g_blk_probe_virtio_blk = { blk_probe_virtio_blk };
OC_DRIVER_DECL("block", "virtio_blk", &g_blk_probe_virtio_blk, "virtio-blk storage");
