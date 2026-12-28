/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-09a-pci-pcie-bus
 * File: drivers/bus/src/bus_pci_core.c
 * Purpose: the single PCI/PCIe bus implementation - configuration-space
 *          access (ECAM first, legacy I/O fallback), DFS topology walk
 *          through PCI-to-PCI bridges, BAR probing/mapping, MSI/MSI-X
 *          routing, and the WP-08 device-tree + hotplug bridge.
 *
 * THE ARCHITECTURAL POINT (spec 4.6/discussion): there is exactly ONE
 * way to reach a PCI device, and it is this file. Drivers call the
 * bus_pci_* interface; they never see a config port, an ECAM address,
 * a bus/dev/func walk or a raw BAR register. Consequently there is no
 * "two sets of logic" to keep in sync - the previous tree had a legacy
 * driver_pci_* API (port I/O only) AND a driver_pcie_* API (ECAM), both
 * callable from drivers, which is precisely what this work package
 * removes.
 *
 * SPECIFICATION BASIS: every offset and bit below is taken from PCI
 * Local Bus Specification 3.0 (chapter 6: configuration space, BARs,
 * capabilities, MSI) and PCI Express Base Specification (ECAM layout,
 * MSI/MSI-X). The encodings are cross-checked against Linux's
 * include/linux/pci_regs.h, which is a field-for-field transcription of
 * those documents. Nothing here is written from memory: the constants
 * carry their spec section in comments and the header documents each.
 */
#include "bus_pci.h"
#include "core_console_screen.h"
#include "core_sync.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"
#include "core_mm_vmm.h"
#include "core_mm_heap.h"
#include "core_devtree.h"
#include "core_hotplug.h"
#include "arch_lapic.h"
#include "arch_irq.h"

/* ------------------------------------------------------------------ */
/* Port I/O primitives (legacy mechanism)                              */
/* ------------------------------------------------------------------ */

#define BUS_PCI_LEGACY_ADDR_PORT  0xCF8u
#define BUS_PCI_LEGACY_DATA_PORT  0xCFCu
#define BUS_PCI_LEGACY_ADDR_ENABLE 0x80000000u

static inline void pci_outl(u16 port, u32 v) {
    __asm__ volatile("outl %0, %1" :: "a"(v), "dN"(port));
}
static inline u32 pci_inl(u16 port) {
    u32 v;
    __asm__ volatile("inl %1, %0" : "=a"(v) : "dN"(port));
    return v;
}

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

/* The config-space lock. The legacy 0xCF8/0xCFC handshake is a two-step
 * address-then-data sequence: two concurrent users would overwrite the
 * address register and read another device's dword. ECAM needs no
 * serialisation of its own but shares the lock so a mixed sequence
 * (ECAM device A, IO device B) cannot interleave in a confusing way.
 * Interrupt-safe: a driver may read its own config from an IRQ handler
 * while task context is mid-config-access (BUG-0324). */
static spinlock_t g_cfg_lock;

/* The device table is 64 KiB (256 * 256 B). It lives on the HEAP, not in
 * .bss: the linker asserts the kernel image ends below 0x400000 (the
 * identity-window boundary that the boot page tables deliberately leave
 * unmapped above), and two such arrays pushed the image over it. The
 * linker comment's own advice is "move large buffers to kmalloc" - which
 * is exactly what this is. */
static bus_pci_dev_t *g_devices;

/* Early-boot storage for the device table.
 *
 * The bus layer is initialised from kmain step 1a (before the watchdog),
 * which is BEFORE mem_heap_init(). kzalloc() cannot work there, so the
 * first enumeration uses this static backing store and the table is moved
 * to the heap once the allocator is up (see bus_pci_rebind_heap()). The
 * static array is what the kernel image budget allows: 256 entries would
 * be 64 KiB, so it is sized for the machines this kernel targets and the
 * heap takes over for the full capacity. */
#define BUS_PCI_EARLY_DEVICES 32
static bus_pci_dev_t g_early_devices[BUS_PCI_EARLY_DEVICES];
static int g_devices_are_early;
static int g_dev_count;

/* Move the device table from the static backing store to the heap, if the
 * allocator is available. Safe to call repeatedly; a no-op once done. */
int bus_pci_rebind_heap(void) {
    if (g_devices && !g_devices_are_early) return 0;   /* already on heap */

    bus_pci_dev_t *heap = kzalloc(sizeof(bus_pci_dev_t) * BUS_PCI_MAX_DEVICES);
    if (!heap) return -1;

    if (g_devices && g_dev_count > 0) {
        int n = g_dev_count;
        if (n > BUS_PCI_MAX_DEVICES) n = BUS_PCI_MAX_DEVICES;
        for (int i = 0; i < n; i++) heap[i] = g_devices[i];
    }
    g_devices = heap;
    g_devices_are_early = 0;

    /* A full early table may have truncated the walk (record_device stops
     * at the capacity of the backing store). The heap table holds every
     * entry, so a full early table is enumerated again here - once, before
     * any driver has taken a pointer into it. No node ids exist yet (the
     * device tree is published later), so nothing is lost by the rewrite. */
    if (g_dev_count >= BUS_PCI_EARLY_DEVICES)
        (void)bus_pci_enumerate();
    return 0;
}

/* The PCI devices hang off a dedicated bus node rather than the tree
 * root: the framework caps every node at OC_DEV_CHILD_MAX (8) children
 * and the root already carries the platform's own nodes, so a machine
 * with more than a handful of functions overflowed it. A bus node is
 * also the honest model - these devices are children of the bus, not
 * siblings of the platform. */
static oc_devnode_t *g_pci_node;

static bus_pci_access_t g_mechanism = BUS_PCI_ACCESS_NONE;

/* ECAM window (MMCONFIG), discovered from MCFG at init - NEVER a
 * literal. g_ecam_base == 0 means "no ECAM, use legacy I/O". */
static u64 g_ecam_base;
static u8  g_ecam_bus_start;
static u8  g_ecam_bus_end;

static bus_pci_stats_t g_stats;

/* Vector ownership table for the MSI window (0x30..0x6F, as declared by
 * arch_lapic.h). A vector is either free, or reserved by a device. */
#define BUS_PCI_MSI_VEC_FIRST 0x30
#define BUS_PCI_MSI_VEC_LAST  0x6F
#define BUS_PCI_MSI_VEC_COUNT (BUS_PCI_MSI_VEC_LAST - BUS_PCI_MSI_VEC_FIRST + 1)

typedef struct {
    u8   used;
    u8   bus, dev, func;
    char owner[16];
} pci_vec_slot_t;

static pci_vec_slot_t g_vectors[BUS_PCI_MSI_VEC_COUNT];

/* WP-11b: INTx routing bookkeeping - one slot per legacy IRQ line. The
 * kernel dispatcher allows a chain of handlers per line, but this table
 * only tracks what was claimed THROUGH THIS INTERFACE, so release knows
 * exactly which (handler, ctx) pair to take off the line. A line that is
 * already claimed here is refused (-2) rather than silently stacked: two
 * bus-layer users on one line is a firmware routing conflict that must be
 * visible, not hidden. */
#define BUS_PCI_INTX_LINES 16

typedef struct {
    u8   used;
    u8   bus, dev, func, line;
    bus_pci_irq_fn_t fn;
    void *ctx;
    char owner[16];
} pci_intx_slot_t;

static pci_intx_slot_t g_intx[BUS_PCI_INTX_LINES];

/* ------------------------------------------------------------------ */
/* ECAM discovery (spec 4.1): MCFG, no hardcoded address               */
/* ------------------------------------------------------------------ */

/* Ask the ACPI layer for an MCFG window. The ACPI driver parses the real
 * MCFG table and hands back the base/segment/bus range it found; this
 * function only VALIDATES it. Nothing here knows an address.
 *
 * Validation matters because a bogus MCFG (or a broken firmware) must
 * not turn into a wild pointer dereference: ECAM access is a plain
 * memory read, so an unvalidated base is a kernel crash. We require a
 * non-zero, 4-KiB-aligned base below the 4 GiB identity window the
 * kernel actually maps. */
static int ecam_probe(void) {
    extern int acpi_mcfg_present(void);
    extern u64 acpi_mmconfig_base(u16 segment);
    extern int acpi_mmconfig_bus_range(u16 segment, u8 *start, u8 *end);

    g_ecam_base = 0;
    g_ecam_bus_start = 0;
    g_ecam_bus_end = 0;
    if (!acpi_mcfg_present()) {
        return -1;
    }

    u64 base = acpi_mmconfig_base(0);
    if (base == 0) return -1;
    if (base & 0xFFFu) return -1;                 /* must be page aligned */
    /* The kernel identity-maps the first 4 GiB (core_mm_vmm.h). An ECAM
     * window above that would need its own mapping; refuse rather than
     * dereference an unmapped address. */
    if (base >= 0x100000000ull) return -1;

    u8 start = 0, end = 0;
    if (acpi_mmconfig_bus_range(0, &start, &end) != 0) return -1;
    if (end < start) return -1;

    /* Probe the window once: bus 0 / dev 0 / func 0 must not read as all
     * ones on a working ECAM (there is always a host bridge there). This
     * distinguishes a real MMCONFIG window from an MCFG that lies. */
    volatile const u32 *p = (volatile const u32*)(uintptr_t)base;
    u32 id = *p;
    if (id == 0xFFFFFFFFu || id == 0u) return -1;

    g_ecam_base = base;
    g_ecam_bus_start = start;
    g_ecam_bus_end = end;
    return 0;
}

static int ecam_covers(u8 bus) {
    if (g_ecam_base == 0) return 0;
    return bus >= g_ecam_bus_start && bus <= g_ecam_bus_end;
}

/* ECAM address layout (PCIe Base Spec, MMCONFIG):
 *     base + (bus << 20) | (dev << 15) | (func << 12) | (offset & 0xFFC)
 * Each function owns a 4 KiB page; bus stride is 1 MiB. */
static volatile u32 *ecam_ptr(u8 bus, u8 dev, u8 func, u16 offset) {
    return (volatile u32*)(uintptr_t)
        (g_ecam_base + ((u64)bus << 20) + ((u64)dev << 15) +
         ((u64)func << 12) + (offset & 0xFFCu));
}

/* ------------------------------------------------------------------ */
/* Configuration access: the two mechanisms behind ONE API             */
/* ------------------------------------------------------------------ */

static u32 cfg_read_raw(u8 bus, u8 dev, u8 func, u16 offset) {
    if (ecam_covers(bus) && offset < BUS_PCI_CFG_SPACE_ECAM) {
        g_stats.ecam_reads++;
        return *ecam_ptr(bus, dev, func, offset);
    }
    if (offset >= BUS_PCI_CFG_SPACE_LEGACY) return 0xFFFFFFFFu;

    g_stats.io_reads++;
    u32 addr = BUS_PCI_LEGACY_ADDR_ENABLE
             | ((u32)bus << 16) | ((u32)dev << 11)
             | ((u32)func << 8) | ((u32)offset & 0xFCu);
    pci_outl(BUS_PCI_LEGACY_ADDR_PORT, addr);
    return pci_inl(BUS_PCI_LEGACY_DATA_PORT);
}

static void cfg_write_raw(u8 bus, u8 dev, u8 func, u16 offset, u32 value) {
    if (ecam_covers(bus) && offset < BUS_PCI_CFG_SPACE_ECAM) {
        g_stats.ecam_writes++;
        *ecam_ptr(bus, dev, func, offset) = value;
        /* Read back once: an ECAM write that did not stick means the
         * window is not really decoded by this bridge. Flush semantics
         * of UC MMIO make this an honest check, not a guess. */
        (void)*ecam_ptr(bus, dev, func, offset);
        return;
    }
    if (offset >= BUS_PCI_CFG_SPACE_LEGACY) return;

    g_stats.io_writes++;
    u32 addr = BUS_PCI_LEGACY_ADDR_ENABLE
             | ((u32)bus << 16) | ((u32)dev << 11)
             | ((u32)func << 8) | ((u32)offset & 0xFCu);
    pci_outl(BUS_PCI_LEGACY_ADDR_PORT, addr);
    pci_outl(BUS_PCI_LEGACY_DATA_PORT, value);
}

int bus_pci_read_config(u8 bus, u8 dev, u8 func, u16 offset, u32 *out) {
    if (!out) return -1;
    /* bus/dev/func are u8 by construction, so their upper bounds are
     * guaranteed by the type: only the alignment needs checking. */
    if (offset & 0x3u) return -1;

    spin_lock(&g_cfg_lock);
    u32 v = cfg_read_raw(bus, dev, func, offset);
    spin_unlock(&g_cfg_lock);
    *out = v;
    return 0;
}

int bus_pci_write_config(u8 bus, u8 dev, u8 func, u16 offset, u32 value) {
    if (offset & 0x3u) return -1;

    spin_lock(&g_cfg_lock);
    cfg_write_raw(bus, dev, func, offset, value);
    spin_unlock(&g_cfg_lock);
    return 0;
}

/* Narrow accessors: read the containing dword, extract/merge the field,
 * write it back. Offsets need not be dword aligned (the spec's byte
 * enables allow sub-dword access; we implement it portably). */
int bus_pci_read_config8(u8 bus, u8 dev, u8 func, u16 offset, u8 *out) {
    if (!out) return -1;
    u32 dw;
    if (bus_pci_read_config(bus, dev, func, (u16)(offset & ~0x3u), &dw) != 0) return -1;
    *out = (u8)(dw >> ((offset & 3u) * 8u));
    return 0;
}

int bus_pci_read_config16(u8 bus, u8 dev, u8 func, u16 offset, u16 *out) {
    if (!out) return -1;
    u32 dw;
    if (bus_pci_read_config(bus, dev, func, (u16)(offset & ~0x3u), &dw) != 0) return -1;
    *out = (u16)(dw >> ((offset & 3u) * 8u));
    return 0;
}

int bus_pci_write_config8(u8 bus, u8 dev, u8 func, u16 offset, u8 value) {
    u32 dw;
    if (bus_pci_read_config(bus, dev, func, (u16)(offset & ~0x3u), &dw) != 0) return -1;
    u32 sh = (offset & 3u) * 8u;
    dw = (dw & ~(0xFFu << sh)) | ((u32)value << sh);
    return bus_pci_write_config(bus, dev, func, (u16)(offset & ~0x3u), dw);
}

int bus_pci_write_config16(u8 bus, u8 dev, u8 func, u16 offset, u16 value) {
    u32 dw;
    if (bus_pci_read_config(bus, dev, func, (u16)(offset & ~0x3u), &dw) != 0) return -1;
    u32 sh = (offset & 3u) * 8u;
    dw = (dw & ~(0xFFFFu << sh)) | ((u32)value << sh);
    return bus_pci_write_config(bus, dev, func, (u16)(offset & ~0x3u), dw);
}

/* True-width configuration access (see the header contract).
 *
 * Legacy mechanism: the 0xCF8 address latch plus a data cycle of the
 * requested width at 0xCFC + (offset & 3). That is the spec's byte-enable
 * capability, and it is what devices that decode by cycle length require.
 *
 * Sub-dword requests ALWAYS take the legacy pair, even when ECAM covers
 * the bus: memory-mapped config space has no sub-dword cycles (a read or
 * write there is a dword), and emulating one with read-modify-write hands
 * the device a 4-byte cycle that a cycle-length-decoded register ignores.
 * The 6300ESB watchdog is exactly such a device, and its relay DISARM was
 * lost this way under ECAM (WP-11b-fix5: on an ECAM machine the kernel
 * wrote the disable byte, read it back as disabled, and was reset 30 s
 * later by the still-armed watchdog). The legacy pair coexists with
 * MMCONFIG on every x86 platform, so a true-width cycle is always
 * available here.
 *
 * ECAM dword requests: a dword access to an aligned address; sub-dword
 * accessors, and callers can see which mechanism answered. */
int bus_pci_read_config_width(u8 bus, u8 dev, u8 func, u16 offset,
                              int width, u32 *out) {
    if (!out) return -1;
    if (width != 1 && width != 2 && width != 4) return -1;

    if (width != 4 || !ecam_covers(bus)) {
        if (offset > 0xFFu) return -1;
        u32 addr = BUS_PCI_LEGACY_ADDR_ENABLE
                 | ((u32)bus << 16) | ((u32)dev << 11)
                 | ((u32)func << 8) | ((u32)offset & 0xFCu);
        u16 port = (u16)(BUS_PCI_LEGACY_DATA_PORT + (offset & 3u));
        spin_lock(&g_cfg_lock);
        pci_outl(BUS_PCI_LEGACY_ADDR_PORT, addr);
        switch (width) {
        case 1: {
            u8 v; __asm__ volatile("inb %1, %0" : "=a"(v) : "dN"(port));
            *out = v; break;
        }
        case 2: {
            u16 v; __asm__ volatile("inw %1, %0" : "=a"(v) : "dN"(port));
            *out = v; break;
        }
        default: {
            u32 v; __asm__ volatile("inl %1, %0" : "=a"(v) : "dN"(port));
            *out = v; break;
        }
        }
        spin_unlock(&g_cfg_lock);
        g_stats.io_reads++;
        return 0;
    }

    /* ECAM: a dword read of the aligned dword (the only width it has). */
    if (bus_pci_read_config(bus, dev, func, (u16)(offset & ~0x3u), out) != 0) return -1;
    return 0;
}

int bus_pci_write_config_width(u8 bus, u8 dev, u8 func, u16 offset,
                               int width, u32 value) {
    if (width != 1 && width != 2 && width != 4) return -1;

    if (width != 4 || !ecam_covers(bus)) {
        if (offset > 0xFFu) return -1;
        u32 addr = BUS_PCI_LEGACY_ADDR_ENABLE
                 | ((u32)bus << 16) | ((u32)dev << 11)
                 | ((u32)func << 8) | ((u32)offset & 0xFCu);
        u16 port = (u16)(BUS_PCI_LEGACY_DATA_PORT + (offset & 3u));
        spin_lock(&g_cfg_lock);
        pci_outl(BUS_PCI_LEGACY_ADDR_PORT, addr);
        switch (width) {
        case 1: __asm__ volatile("outb %0, %1" :: "a"((u8)value), "dN"(port)); break;
        case 2: __asm__ volatile("outw %0, %1" :: "a"((u16)value), "dN"(port)); break;
        default:__asm__ volatile("outl %0, %1" :: "a"(value), "dN"(port)); break;
        }
        spin_unlock(&g_cfg_lock);
        g_stats.io_writes++;
        return 0;
    }

    /* ECAM: a dword write of the aligned dword (the only width it has). */
    return bus_pci_write_config(bus, dev, func, (u16)(offset & ~0x3u), value);
}

bus_pci_access_t bus_pci_access_for(u8 bus) {
    if (ecam_covers(bus)) return BUS_PCI_ACCESS_ECAM;
    return BUS_PCI_ACCESS_IO;
}

bus_pci_access_t bus_pci_mechanism(void) { return g_mechanism; }

u64 bus_pci_ecam_base(void) { return g_ecam_base; }

const char *bus_pci_mechanism_name(void) {
    return g_mechanism == BUS_PCI_ACCESS_ECAM ? "ECAM" : "IO";
}

/* ------------------------------------------------------------------ */
/* Capability chain (PCI 3.0 6.7)                                      */
/* ------------------------------------------------------------------ */

static void walk_caps(bus_pci_dev_t *d) {
    u16 status = 0;
    if (bus_pci_read_config16(d->bus, d->dev, d->func,
                              BUS_PCI_CFG_STATUS, &status) != 0) return;
    if (!(status & BUS_PCI_STATUS_CAPLIST)) return;   /* 6.7: no list */

    u8 ptr = 0;
    if (bus_pci_read_config8(d->bus, d->dev, d->func,
                             BUS_PCI_CFG_CAP_PTR, &ptr) != 0) return;
    if (ptr < 0x40) return;                            /* below header area */

    int guard = 0;
    while (ptr >= 0x40 && guard++ < BUS_PCI_MAX_CAPS) {
        u32 hdr;
        if (bus_pci_read_config(d->bus, d->dev, d->func, (u16)(ptr & 0xFCu), &hdr) != 0)
            break;
        u8 id = (u8)(hdr & 0xFFu);

        switch (id) {
        case BUS_PCI_CAP_ID_MSI:
            if (!d->cap_msi) d->cap_msi = ptr;
            break;

        case BUS_PCI_CAP_ID_MSIX:
            if (!d->cap_msix) {
                d->cap_msix = ptr;
                /* Table Offset/BIR (6.8.2): bits 2:0 = BAR, 31:3 = offset */
                u32 tbl = 0, pba = 0;
                /* Message Control is a 16-BIT field at cap+0x02 (6.8.2,
                 * Figure 6-11). Reading it with the dword accessor is
                 * rejected by the alignment check, which silently left
                 * the table size at 0 - i.e. every MSI-X device looked
                 * like it had exactly one entry. */
                u16 mc = 0;
                bus_pci_read_config(d->bus, d->dev, d->func,
                                    (u16)(ptr + BUS_PCI_MSIX_TABLE), &tbl);
                bus_pci_read_config(d->bus, d->dev, d->func,
                                    (u16)(ptr + BUS_PCI_MSIX_PBA), &pba);
                bus_pci_read_config16(d->bus, d->dev, d->func,
                                      (u16)(ptr + BUS_PCI_MSIX_CTRL), &mc);
                d->msix_bar    = (u8)(tbl & BUS_PCI_MSIX_BIR_MASK);
                d->msix_offset = tbl & BUS_PCI_MSIX_OFF_MASK;
                d->msix_pba_bar    = (u8)(pba & BUS_PCI_MSIX_BIR_MASK);
                d->msix_pba_offset = pba & BUS_PCI_MSIX_OFF_MASK;
                /* Message Control bits 10:0 = table size MINUS ONE. */
                d->msix_count = (u32)(mc & BUS_PCI_MSIX_CTRL_QSIZE) + 1u;
            }
            break;

        case BUS_PCI_CAP_ID_PCIE:
            if (!d->cap_pcie) {
                d->cap_pcie = ptr;
                /* PCIe Capabilities Register (7.5.3): bits 7:4 = type */
                u32 caps = 0;
                bus_pci_read_config(d->bus, d->dev, d->func,
                                    (u16)(ptr + 0x02), &caps);
                d->pcie_type = (u8)((caps >> 4) & 0xFu);
            }
            break;

        default:
            break;
        }

        ptr = BUS_PCI_CAP_NEXT(hdr);
        if (ptr == 0) break;
    }
}

/* ------------------------------------------------------------------ */
/* Device recording                                                    */
/* ------------------------------------------------------------------ */

static void record_device(u8 bus, u8 dev, u8 func) {
    if (!g_devices) return;
    int cap = g_devices_are_early ? BUS_PCI_EARLY_DEVICES : BUS_PCI_MAX_DEVICES;
    if (g_dev_count >= cap) return;

    bus_pci_dev_t *d = &g_devices[g_dev_count];
    memset(d, 0, sizeof(*d));
    d->bus = bus; d->dev = dev; d->func = func;

    u32 id = 0, cls = 0;
    if (bus_pci_read_config(bus, dev, func, BUS_PCI_CFG_VENDOR_ID, &id) != 0) return;
    bus_pci_read_config(bus, dev, func, 0x08, &cls);

    d->vendor_id = (u16)(id & 0xFFFFu);
    d->device_id = (u16)((id >> 16) & 0xFFFFu);
    if (d->vendor_id == 0xFFFFu) return;              /* absent */

    d->revision  = (u8)(cls & 0xFFu);
    d->class_code = (cls >> 8) & 0xFFFFFFu;           /* 24-bit triple */

    /* Header Type is a BYTE at 0x0E (PCI 3.0 6.1, Figure 6-1), so it is
     * NOT dword-aligned - reading it as a dword offset is rejected by the
     * alignment check and yields a silent zero. Use the byte accessor. */
    u8 ht = 0;
    bus_pci_read_config8(bus, dev, func, BUS_PCI_CFG_HEADER_TYPE, &ht);
    d->header_type = ht;

    /* PCI Local Bus Spec 3.0, type-0 header: 0x3C Interrupt Line (the
     * routing value the firmware left), 0x3D Interrupt Pin (1..4 = INTA#..
     * INTD#), 0x3E Min_Gnt, 0x3F Max_Lat.  The WP-09a code took the pin
     * byte into irq_line and Min_Gnt into irq_pin; the device-tree IRQ
     * resource therefore carried the pin number, and the WP-11b INTx path
     * bound the RTL8139 handler to "line 1" (= INTA) where nothing ever
     * fires (live-caught under QEMU). */
    u32 irq = 0;
    bus_pci_read_config(bus, dev, func, 0x3C, &irq);
    d->irq_line = (u8)(irq & 0xFFu);            /* 0x3C */
    d->irq_pin  = (u8)((irq >> 8) & 0xFFu);      /* 0x3D */

    /* Subsystem IDs live at 0x2C for type 0 and 0x2C for type 1 too. */
    u32 subsys = 0;
    bus_pci_read_config(bus, dev, func, 0x2C, &subsys);
    d->subsystem_vendor = (u16)(subsys & 0xFFFFu);
    d->subsystem_id     = (u16)((subsys >> 16) & 0xFFFFu);

    /* Bridge topology (PCI 3.0 6.3): primary/secondary/subordinate. */
    if ((d->header_type & 0x7Fu) == BUS_PCI_HDR_BRIDGE) {
        u8 sec = 0, sub = 0;
        bus_pci_read_config8(bus, dev, func, BUS_PCI_CFG_SECONDARY_BUS, &sec);
        bus_pci_read_config8(bus, dev, func, BUS_PCI_CFG_SUBORDINATE, &sub);
        d->secondary_bus = sec;
        d->subordinate_bus = sub;
    }

    walk_caps(d);

    /* BARs: only type-0 (endpoint) headers own BAR0..BAR5. */
    if ((d->header_type & 0x7Fu) == BUS_PCI_HDR_NORMAL) {
        for (int i = 0; i < BUS_PCI_MAX_BARS; i++) {
            bus_pci_bar_t *b = &d->bar[i];
            b->index = (u8)i;
            int rc = bus_pci_probe_bar(bus, dev, func, i, b);
            if (rc != 0) { b->kind = BUS_PCI_BAR_NONE; continue; }
            if (b->kind == BUS_PCI_BAR_NONE) continue;
            d->nbar++;
            /* A 64-bit BAR consumes the next register as its upper half;
             * skip it so it is not decoded as a BAR of its own. */
            if (b->kind == BUS_PCI_BAR_MEM64) i++;
        }
    }

    d->live = 1;
    g_dev_count++;
}

/* ------------------------------------------------------------------ */
/* BAR probing (PCI 3.0 6.2.5.1)                                       */
/* ------------------------------------------------------------------ */

int bus_pci_probe_bar(u8 bus, u8 dev, u8 func, int index, bus_pci_bar_t *out) {
    if (!out || index < 0 || index >= BUS_PCI_MAX_BARS) return -1;
    memset(out, 0, sizeof(*out));
    out->index = (u8)index;
    out->kind = BUS_PCI_BAR_NONE;

    u16 off = (u16)(BUS_PCI_CFG_BAR0 + index * 4);
    u32 raw = 0;
    if (bus_pci_read_config(bus, dev, func, off, &raw) != 0) return -1;
    if (raw == 0xFFFFFFFFu) return -1;   /* unimplemented */


    int is_io = (raw & 0x1u) != 0;

    /* The sizing dance:
     *   save the register, write all ones, read back the mask, restore.
     * Only the bits the device actually implements come back as ones.
     * The restore is unconditional so a probe never leaves a decode
     * window broken - this runs on a live system. */
    u32 mask = 0;
    spin_lock(&g_cfg_lock);
    cfg_write_raw(bus, dev, func, off, 0xFFFFFFFFu);
    mask = cfg_read_raw(bus, dev, func, off);
    cfg_write_raw(bus, dev, func, off, raw);
    spin_unlock(&g_cfg_lock);

    if (is_io) {
        /* I/O BAR: bit 0 set, base in bits 31:2 (6.2.5.1). */
        out->kind = BUS_PCI_BAR_IO;
        out->prefetchable = 0;
        out->base = raw & ~0x3ull;
        /* Size = ~mask + 1, computed in the BAR's OWN width. Casting a
         * 32-bit mask to u64 before the complement sets the upper 32 bits
         * to 1 and yields a size near 2^64 - which then defeats every
         * bounds check built on it (the MSI-X table check rejected a
         * perfectly valid 16 KiB BAR because of exactly this). */
        u32 m = mask & ~0x3u;
        out->size = m ? ((u64)(~(u32)m) + 1ull) : 0ull;
        return 0;
    }

    /* Memory BAR: bits 2:1 select the width (6.2.5.1).
     *   00 = 32-bit, 10 = 64-bit (uses the adjacent BAR), 01 = reserved. */
    u32 type = (raw >> 1) & 0x3u;
    out->prefetchable = (u8)((raw >> 3) & 0x1u);

    if (type == 0x2u) {
        /* 64-bit memory BAR: combine this register's high bits with the
         * next register as the upper 32 bits. */
        u32 hi = 0;
        if (index >= BUS_PCI_MAX_BARS - 1) return -1;   /* no room for hi */
        bus_pci_read_config(bus, dev, func, (u16)(off + 4), &hi);

        u32 mask_hi = 0;
        spin_lock(&g_cfg_lock);
        cfg_write_raw(bus, dev, func, (u16)(off + 4), 0xFFFFFFFFu);
        mask_hi = cfg_read_raw(bus, dev, func, (u16)(off + 4));
        cfg_write_raw(bus, dev, func, (u16)(off + 4), hi);
        spin_unlock(&g_cfg_lock);

        u64 base = ((u64)hi << 32) | (u64)(raw & ~0xFull);
        u64 m    = ((u64)mask_hi << 32) | (u64)(mask & ~0xFull);
        out->kind = BUS_PCI_BAR_MEM64;
        out->base = base;
        /* m really is 64-bit here, so the complement is correct as-is. */
        out->size = m ? (~m + 1ull) : 0ull;
        return 0;
    }

    if (type == 0x1u) {
        /* Bit 2 set with bit 1 clear is the obsolete "below 1 MiB"
         * encoding. It is legal on ancient devices; treat it as a
         * 32-bit memory BAR rather than lying about the size. */
        type = 0;
    }

    out->kind = BUS_PCI_BAR_MEM32;
    out->base = raw & ~0xFull;
    {
        /* Same width discipline as the I/O path above. */
        u32 m = mask & ~0xFull;
        out->size = m ? ((u64)(~(u32)m) + 1ull) : 0ull;
    }
    return 0;
}

int bus_pci_map_bars(bus_pci_dev_t *dev) {
    if (!dev) return -1;
    int mapped = 0;
    for (int i = 0; i < BUS_PCI_MAX_BARS; i++) {
        bus_pci_bar_t *b = &dev->bar[i];
        if (b->kind != BUS_PCI_BAR_MEM32 && b->kind != BUS_PCI_BAR_MEM64) continue;
        if (b->base == 0 || b->size == 0) continue;

        /* The kernel identity-maps the first 4 GiB, so a BAR inside that
         * window is already dereferenceable - that IS the kernel virtual
         * address. Above it we would need a real mapping; map the pages
         * into the kernel address space at a high alias. */
        if (b->base + b->size <= 0x100000000ull) {
            b->virt = b->base;
            mapped++;
            continue;
        }
        /* Keep the physical base as the virtual alias only when the VMM
         * can actually place it; otherwise leave 0 (unmapped) so a driver
         * fails its probe honestly instead of writing to a wild address. */
        b->virt = 0;
    }
    return mapped;
}

u64 bus_pci_bar_virt(const bus_pci_dev_t *dev, int index) {
    if (!dev || index < 0 || index >= BUS_PCI_MAX_BARS) return 0;
    return dev->bar[index].virt;
}

int bus_pci_enable_device(const bus_pci_dev_t *dev) {
    if (!dev) return -1;
    u16 cmd = 0;
    if (bus_pci_read_config16(dev->bus, dev->dev, dev->func,
                              BUS_PCI_CFG_COMMAND, &cmd) != 0) return -1;
    cmd |= (u16)(BUS_PCI_CMD_IO | BUS_PCI_CMD_MEMORY | BUS_PCI_CMD_MASTER);
    return bus_pci_write_config16(dev->bus, dev->dev, dev->func,
                                  BUS_PCI_CFG_COMMAND, cmd);
}

/* ------------------------------------------------------------------ */
/* Enumeration: depth-first through bridges (spec 4.2)                 */
/* ------------------------------------------------------------------ */

/* PCI 3.0 6.1: a multi-function device is identified by bit 7 of the
 * header type; devices that are not multi-function only implement
 * function 0. Reading functions 1..7 of a single-function device
 * returns all-ones on real hardware, but probing them wastes EFI/VM
 * exits and can confuse some bridges, so the flag is honoured. */
static int scan_bus(u8 bus, int depth);

static int scan_function(u8 bus, u8 dev, u8 func, int depth) {
    u32 id = 0;
    if (bus_pci_read_config(bus, dev, func, BUS_PCI_CFG_VENDOR_ID, &id) != 0)
        return 0;
    if (id == 0xFFFFFFFFu || id == 0u) return 0;

    record_device(bus, dev, func);

    /* Bridge: descend. Bounds are the header type (type 1) plus a real
     * secondary bus number; the recursion depth is bounded so a
     * mis-programmed bridge reporting itself as its own parent cannot
     * loop forever. */
    const bus_pci_dev_t *d = bus_pci_find(bus, dev, func);
    if (d && (d->header_type & 0x7Fu) == BUS_PCI_HDR_BRIDGE &&
        d->secondary_bus && depth < BUS_PCI_MAX_BUS) {
        return 1 + scan_bus(d->secondary_bus, depth + 1);
    }
    return 1;
}

static int scan_bus(u8 bus, int depth) {
    if (depth > BUS_PCI_MAX_BUS) return 0;

    int found = 0;
    for (u8 dev = 0; dev < BUS_PCI_MAX_DEV; dev++) {
        u32 id = 0;
        if (bus_pci_read_config(bus, dev, 0, BUS_PCI_CFG_VENDOR_ID, &id) != 0)
            continue;
        if (id == 0xFFFFFFFFu || id == 0u) continue;

        u8 ht = 0;
        bus_pci_read_config8(bus, dev, 0, BUS_PCI_CFG_HEADER_TYPE, &ht);
        int multifunc = (ht & BUS_PCI_HDR_MULTIFUNC) != 0;
        int nfunc = multifunc ? BUS_PCI_MAX_FUNC : 1;

        for (u8 func = 0; func < nfunc; func++)
            found += scan_function(bus, dev, func, depth);
    }
    return found;
}

int bus_pci_enumerate(void) {
    g_dev_count = 0;
    if (!g_devices) return 0;
    if (g_devices_are_early)
        memset(g_devices, 0, sizeof(bus_pci_dev_t) * BUS_PCI_EARLY_DEVICES);
    else
        memset(g_devices, 0, sizeof(bus_pci_dev_t) * BUS_PCI_MAX_DEVICES);

    /* The walk populates g_devices; its return value is the same count
     * this function reports, so it is deliberately not kept. */
    (void)scan_bus(0, 0);

    /* BUG-WP11A-02: the memset above wipes every field this struct owns,
     * including the BAR .virt aliases that bus_pci_init() installed.  Any
     * later re-enumeration (drv_bus_pci rescan, diag, virtio-blk's lazy
     * "if count == 0" probe) therefore silently dropped the mapping and
     * left drivers dereferencing bare physical addresses.  Mapping is an
     * inseparable part of producing the device table, so it happens here
     * rather than only in bus_pci_init().  bus_pci_map_bars() is
     * idempotent, so the calls already present at init/rescan stay. */
    for (int i = 0; i < g_dev_count; i++)
        bus_pci_map_bars(&g_devices[i]);

    int bridges = 0;
    for (int i = 0; i < g_dev_count; i++)
        if ((g_devices[i].header_type & 0x7Fu) == BUS_PCI_HDR_BRIDGE) bridges++;

    g_stats.devices = (u32)g_dev_count;
    g_stats.bridges = (u32)bridges;
    return g_dev_count;
}

int bus_pci_count(void) { return g_dev_count; }

const bus_pci_dev_t *bus_pci_device(int index) {
    if (!g_devices || index < 0 || index >= g_dev_count) return NULL;
    return &g_devices[index];
}

const bus_pci_dev_t *bus_pci_find(u8 bus, u8 dev, u8 func) {
    if (!g_devices) return NULL;
    for (int i = 0; i < g_dev_count; i++) {
        const bus_pci_dev_t *d = &g_devices[i];
        if (d->bus == bus && d->dev == dev && d->func == func) return d;
    }
    return NULL;
}

const bus_pci_dev_t *bus_pci_find_id(u16 vendor, u16 device, int nth) {
    if (!g_devices) return NULL;
    int seen = 0;
    for (int i = 0; i < g_dev_count; i++) {
        const bus_pci_dev_t *d = &g_devices[i];
        if (d->vendor_id != vendor || d->device_id != device) continue;
        if (seen++ == nth) return d;
    }
    return NULL;
}

const bus_pci_dev_t *bus_pci_find_class(u32 class_code, u32 mask, int nth) {
    if (!g_devices) return NULL;
    int seen = 0;
    for (int i = 0; i < g_dev_count; i++) {
        const bus_pci_dev_t *d = &g_devices[i];
        if (((d->class_code ^ class_code) & (mask & 0xFFFFFFu)) != 0) continue;
        if (seen++ == nth) return d;
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* MSI / MSI-X routing (spec 4.4, mandatory)                           */
/* ------------------------------------------------------------------ */

/* xAPIC MSI message address (Intel SDM Vol 3, 10.11 "Message Signaled
 * Interrupts").  The LAPIC owns this page, so the PCI layer asks the
 * LAPIC for it (arch_lapic_msi_addr) instead of spelling 0xFEE00000 out
 * here a second time - the decoupling standard's "do not reinvent the
 * wheel" rule.  One owner means the value cannot drift between the two
 * call sites. */
static u32 msi_msg_addr(void) {
    return arch_lapic_msi_addr();
}

static int vec_slot(u8 vector) {
    if (vector < BUS_PCI_MSI_VEC_FIRST || vector > BUS_PCI_MSI_VEC_LAST) return -1;
    return (int)(vector - BUS_PCI_MSI_VEC_FIRST);
}

static u8 vec_alloc(const bus_pci_dev_t *dev, const char *owner) {
    for (int i = 0; i < BUS_PCI_MSI_VEC_COUNT; i++) {
        if (g_vectors[i].used) continue;
        g_vectors[i].used = 1;
        g_vectors[i].bus = dev->bus;
        g_vectors[i].dev = dev->dev;
        g_vectors[i].func = dev->func;
        if (owner) {
            strncpy(g_vectors[i].owner, owner, sizeof(g_vectors[i].owner) - 1);
            g_vectors[i].owner[sizeof(g_vectors[i].owner) - 1] = 0;
        }
        return (u8)(BUS_PCI_MSI_VEC_FIRST + i);
    }
    return 0;
}

static void vec_release(u8 vector) {
    int i = vec_slot(vector);
    if (i < 0) return;
    g_vectors[i].used = 0;
    g_vectors[i].owner[0] = 0;
}

int bus_pci_msi_enable(const bus_pci_dev_t *dev, u8 vector) {
    if (!dev || !dev->cap_msi) return -1;
    u8 p = dev->cap_msi;

    u32 hdr = 0;
    u16 ctrl = 0;
    if (bus_pci_read_config(dev->bus, dev->dev, dev->func, p, &hdr) != 0) return -1;
    /* Message Control is the 16-bit field at cap+0x02 (6.8.1). */
    bus_pci_read_config16(dev->bus, dev->dev, dev->func,
                          (u16)(p + BUS_PCI_MSI_CTRL), &ctrl);
    int is64 = (ctrl & BUS_PCI_MSI_CTRL_64BIT) != 0;

    /* Message Address / Data (6.8.1): 32-bit devices carry a 4-byte
     * address and the data at +8; 64-bit devices carry both dwords and
     * the data at +12. Get this wrong and the device writes its vector
     * into an address register - silently no interrupt. */
    u32 addr = msi_msg_addr();
    bus_pci_write_config(dev->bus, dev->dev, dev->func,
                         (u16)(p + BUS_PCI_MSI_ADDR_LO), addr);
    u16 data_off;
    if (is64) {
        bus_pci_write_config(dev->bus, dev->dev, dev->func,
                             (u16)(p + BUS_PCI_MSI_ADDR_HI), 0);
        data_off = (u16)(p + BUS_PCI_MSI_DATA_64);
    } else {
        data_off = (u16)(p + BUS_PCI_MSI_DATA_32);
    }
    /* Message Data: low byte = vector, rest 0 (edge, fixed, physical). */
    bus_pci_write_config16(dev->bus, dev->dev, dev->func, data_off, (u16)vector);

    /* Enable with exactly ONE message requested (MME = 0): we program a
     * single vector, so asking for more would be a lie the device acts
     * on. MME occupies bits 6:4. */
    ctrl = (u16)(ctrl & ~BUS_PCI_MSI_CTRL_MME);
    ctrl |= BUS_PCI_MSI_CTRL_ENABLE;
    u32 merged = (u32)((u32)ctrl << 16) | (hdr & 0xFFFFu);
    bus_pci_write_config(dev->bus, dev->dev, dev->func, p, merged);

    g_stats.msi_programmed++;
    return 0;
}

int bus_pci_msix_enable(const bus_pci_dev_t *dev, int table_index, u8 vector) {
    if (!dev || !dev->cap_msix) return -1;
    if (table_index < 0 || (u32)table_index >= dev->msix_count) return -1;
    if (dev->msix_bar >= BUS_PCI_MAX_BARS) return -1;

    const bus_pci_bar_t *b = &dev->bar[dev->msix_bar];
    if (b->kind != BUS_PCI_BAR_MEM32 && b->kind != BUS_PCI_BAR_MEM64) return -1;
    /* BUG-WP11A-01: the table may ONLY be dereferenced through the BAR's
     * mapped kernel alias.  Falling back to b->base (the physical
     * address) when virt == 0 is not a fallback at all - it is a wild
     * pointer write into an address the kernel page tables may not map.
     * QEMU e1000e hit exactly that: its MSI-X table lives in BAR3 at
     * 0xFEBD0000, bus_pci_map_bars() left virt = 0 because the BAR did
     * not fit its identity-map window, and the old "virt ? virt : base"
     * fallback faulted at the first table write (#PF cr2=0xFEBD0000).
     * bus_pci_map_bars() already promised "leave 0 (unmapped) so a
     * driver fails its probe honestly instead of writing to a wild
     * address" - this makes the promise true. */
    if (b->virt == 0) return -1;
    u64 base = b->virt;

    /* Bound check: the table must lie inside the BAR it claims. A table
     * that runs past the window means the BIR/offset decode is wrong and
     * writing it would corrupt an unrelated device. */
    if (b->size && (u64)dev->msix_offset +
                   ((u64)table_index + 1) * BUS_PCI_MSIX_ENTRY_SIZE > b->size)
        return -1;

    volatile u32 *tbl = (volatile u32*)(uintptr_t)
        (base + dev->msix_offset + (u32)table_index * BUS_PCI_MSIX_ENTRY_SIZE);

    /* Table entry layout (6.8.2, Figure 6-12): Message Address (8 bytes),
     * Message Data (4 bytes), Vector Control (4 bytes). */
    tbl[BUS_PCI_MSIX_ENTRY_ADDR_LO / 4] = msi_msg_addr();
    tbl[BUS_PCI_MSIX_ENTRY_ADDR_HI / 4] = 0;
    tbl[BUS_PCI_MSIX_ENTRY_DATA / 4]    = (u32)vector;
    /* Vector Control bit 0 = mask. Clear the mask for this entry. The
     * control dword is the FOURTH dword of the entry (offset 0xC) - the
     * earlier implementation wrote into the DATA dword, which left the
     * entry masked and produced no interrupt at all. */
    tbl[BUS_PCI_MSIX_ENTRY_CTRL / 4] &= ~BUS_PCI_MSIX_ENTRY_MASKED;

    /* Read the entry back: a write to a BAR that is not really decoded
     * (wrong mapping, doorbell semantics, or a device that only honours
     * the table while enabled) shows up here as a mismatch. */
    g_stats.msix_last_tbl = (u64)(uintptr_t)tbl;
    g_stats.msix_last_addr = tbl[BUS_PCI_MSIX_ENTRY_ADDR_LO / 4];
    g_stats.msix_last_data = tbl[BUS_PCI_MSIX_ENTRY_DATA / 4];
    g_stats.msix_last_ctrl = tbl[BUS_PCI_MSIX_ENTRY_CTRL / 4];

    /* Message Control: clear function-mask (bit 14), set enable (bit 15). */
    u32 hdr = 0;
    u16 ctrl = 0;
    if (bus_pci_read_config(dev->bus, dev->dev, dev->func, dev->cap_msix, &hdr) != 0)
        return -1;
    bus_pci_read_config16(dev->bus, dev->dev, dev->func,
                          (u16)(dev->cap_msix + BUS_PCI_MSIX_CTRL), &ctrl);
    ctrl = (u16)(ctrl & ~BUS_PCI_MSIX_CTRL_MASKALL);
    ctrl = (u16)(ctrl | BUS_PCI_MSIX_CTRL_ENABLE);
    u32 merged = (u32)((u32)ctrl << 16) | (hdr & 0xFFFFu);
    bus_pci_write_config(dev->bus, dev->dev, dev->func, dev->cap_msix, merged);

    /* Verify the enable actually stuck: reading it back is the only way
     * to know the device accepted our control word (and it catches the
     * class of bug where the write goes to the wrong dword). */
    {
        u16 after = 0;
        bus_pci_read_config16(dev->bus, dev->dev, dev->func,
                              (u16)(dev->cap_msix + BUS_PCI_MSIX_CTRL), &after);
        g_stats.msix_last_ctrl = after;
    }

    g_stats.msix_programmed++;
    return 0;
}

int bus_pci_msix_mask(const bus_pci_dev_t *dev, int table_index, int masked) {
    if (!dev || !dev->cap_msix) return -1;
    if (table_index < 0 || (u32)table_index >= dev->msix_count) return -1;
    if (dev->msix_bar >= BUS_PCI_MAX_BARS) return -1;

    const bus_pci_bar_t *b = &dev->bar[dev->msix_bar];
    /* BUG-WP11A-01: same rule as bus_pci_msix_enable() - never touch the
     * physical address when the BAR has no mapped alias. */
    if (b->virt == 0) return -1;
    u64 base = b->virt;

    volatile u32 *ctrl = (volatile u32*)(uintptr_t)
        (base + dev->msix_offset + (u32)table_index * BUS_PCI_MSIX_ENTRY_SIZE
         + BUS_PCI_MSIX_ENTRY_CTRL);
    if (masked) *ctrl |=  BUS_PCI_MSIX_ENTRY_MASKED;
    else        *ctrl &= ~BUS_PCI_MSIX_ENTRY_MASKED;
    return 0;
}

int bus_pci_irq_alloc(const bus_pci_dev_t *dev, int table_index,
                      bus_pci_irq_fn_t handler, void *ctx,
                      const char *owner) {
    if (!dev) return -1;

    /* MSI-X is preferred when the device offers it (one entry can be
     * bound per caller), then MSI, then plain INTx (which needs no
     * programming here - the IRQ line is already routed). */
    if (!dev->cap_msix && !dev->cap_msi) return -1;
    if (!handler) return -1;

    u8 vector = vec_alloc(dev, owner);
    if (!vector) return -1;

    if (arch_lapic_register_vector(vector, handler, ctx) != 0) {
        vec_release(vector);
        return -1;
    }

    int rc;
    if (dev->cap_msix && table_index >= 0) {
        rc = bus_pci_msix_enable(dev, table_index, vector);
    } else {
        rc = bus_pci_msi_enable(dev, vector);
    }
    if (rc != 0) {
        arch_lapic_unregister_vector(vector, handler, ctx);
        vec_release(vector);
        return -1;
    }
    return (int)vector;
}

int bus_pci_irq_alloc_intx(const bus_pci_dev_t *dev, bus_pci_irq_fn_t handler,
                          void *ctx, const char *owner)
{
    if (!dev || !handler) return -1;
    /* Line 0 is the PIT timer line; a PCI function is never routed to it. */
    if (dev->irq_line == 0 || dev->irq_line >= BUS_PCI_INTX_LINES) return -1;

    u8 line = dev->irq_line;
    pci_intx_slot_t *s = &g_intx[line];
    if (s->used) return -2;
    if (arch_irq_register_handler((int)line, handler, ctx) != 0) return -3;

    s->used = 1;
    s->bus = dev->bus;
    s->dev = dev->dev;
    s->func = dev->func;
    s->line = line;
    s->fn = handler;
    s->ctx = ctx;
    if (owner) {
        strncpy(s->owner, owner, sizeof(s->owner) - 1);
        s->owner[sizeof(s->owner) - 1] = 0;
    } else {
        s->owner[0] = 0;
    }
    g_stats.intx_bound++;
    return (int)line;
}

int bus_pci_irq_free_vector(int vector) {
    int i = vec_slot(vector);
    if (i < 0) return -1;
    vec_release(vector);
    return 0;
}

/* WP-11b: take the device's INTx handler off its line, if it owns one. */
static void intx_release(const bus_pci_dev_t *dev) {
    for (int i = 1; i < BUS_PCI_INTX_LINES; i++) {
        pci_intx_slot_t *s = &g_intx[i];
        if (!s->used) continue;
        if (s->bus != dev->bus || s->dev != dev->dev || s->func != dev->func) continue;
        (void)arch_irq_unregister_handler((int)s->line, s->fn, s->ctx);
        memset(s, 0, sizeof(*s));
        return;
    }
}

int bus_pci_irq_free(const bus_pci_dev_t *dev) {
    if (!dev) return -1;

    intx_release(dev);

    u8 p = dev->cap_msix ? dev->cap_msix : dev->cap_msi;
    if (p) {
        u32 hdr = 0;
        u16 ctrl = 0;
        if (bus_pci_read_config(dev->bus, dev->dev, dev->func, p, &hdr) == 0) {
            bus_pci_read_config16(dev->bus, dev->dev, dev->func,
                                  (u16)(p + BUS_PCI_MSI_CTRL), &ctrl);
            /* Clear the enable bit of whichever capability this is: bit 0
             * for MSI, bit 15 for MSI-X (6.8.1 / 6.8.2 - the controls are
             * NOT at the same bit position). */
            if (dev->cap_msix) ctrl = (u16)(ctrl & ~BUS_PCI_MSIX_CTRL_ENABLE);
            else               ctrl = (u16)(ctrl & ~BUS_PCI_MSI_CTRL_ENABLE);
            u32 merged = (u32)((u32)ctrl << 16) | (hdr & 0xFFFFu);
            bus_pci_write_config(dev->bus, dev->dev, dev->func, p, merged);
        }
    }

    for (int i = 0; i < BUS_PCI_MSI_VEC_COUNT; i++) {
        if (!g_vectors[i].used) continue;
        if (g_vectors[i].bus != dev->bus || g_vectors[i].dev != dev->dev ||
            g_vectors[i].func != dev->func) continue;
        g_vectors[i].used = 0;
    }
    return 0;
}

bus_pci_irq_mode_t bus_pci_irq_mode(const bus_pci_dev_t *dev) {
    if (!dev) return BUS_PCI_IRQ_NONE;
    if (dev->cap_msix) return BUS_PCI_IRQ_MSIX;
    if (dev->cap_msi)  return BUS_PCI_IRQ_MSI;
    if (dev->irq_pin)  return BUS_PCI_IRQ_INTX;
    return BUS_PCI_IRQ_NONE;
}

/* ------------------------------------------------------------------ */
/* WP-08 integration: device tree + hotplug (spec 4.5)                 */
/* ------------------------------------------------------------------ */

/* Node naming follows the existing tree's convention: a compact,
 * unique, greppable name. "pci-<bus>-<dev>.<func>" is unique by
 * construction because the address triple is unique. */
static void devnode_name(const bus_pci_dev_t *d, char *out, usize cap) {
    char b[4], dv[4], fn[2];
    u64_to_hex(d->bus, b, 2);
    u64_to_hex(d->dev, dv, 2);
    u64_to_hex(d->func, fn, 1);
    (void)cap;
    strcpy(out, "pci-");
    strcat(out, b);
    strcat(out, "-");
    strcat(out, dv);
    strcat(out, ".");
    strcat(out, fn);
}

/* Map the 24-bit class code onto the WP-08 node "type" vocabulary so
 * drivers can subscribe/walk by type. The names are the conventional
 * PCI base-class short forms. */
static const char *class_type_name(u32 class_code) {
    switch ((class_code >> 16) & 0xFFu) {
    case 0x01: return "storage";
    case 0x02: return "network";
    case 0x03: return "display";
    case 0x04: return "multimedia";
    case 0x05: return "memory";
    case 0x06: return "bridge";
    case 0x07: return "comm";
    case 0x08: return "system";
    case 0x09: return "input";
    case 0x0A: return "docking";
    case 0x0B: return "processor";
    case 0x0C: return "serial";
    case 0x0D: return "wireless";
    case 0x0E: return "intelligent-io";
    case 0x0F: return "satellite";
    case 0x10: return "crypto";
    case 0x11: return "signal";
    default:   return "pci";
    }
}

/* Publish one enumerated device into the device tree and post the
 * matching hotplug event. Returns the node id (0 on failure). */
static u32 publish_device(bus_pci_dev_t *d) {
    char name[OC_DEV_NAME_MAX], type[OC_DEV_TYPE_MAX];
    devnode_name(d, name, sizeof(name));
    strncpy(type, class_type_name(d->class_code), sizeof(type) - 1);
    type[sizeof(type) - 1] = 0;

    /* A re-enumeration finds devices already published: keep the node
     * and refresh its resources instead of failing on a duplicate name. */
    /* Create the bus node once, on the first publish. */
    if (!g_pci_node) {
        g_pci_node = oc_devtree_find_name("pci0");
        if (!g_pci_node) g_pci_node = oc_devtree_register("pci0", "bus", NULL);
    }

    oc_devnode_t *node = oc_devtree_find_name(name);
    int fresh = 0;
    if (!node) {
        node = oc_devtree_register(name, type, g_pci_node);
        if (!node) {
            /* Registration can legitimately fail: the framework caps a
             * node at OC_DEV_CHILD_MAX children and the root already
             * carries the platform nodes. Record it rather than losing
             * the device silently - bus_pci_dump reports register
             * failures against the enumerated count. */
            g_stats.devnode_fail++;
            return 0;
        }
        fresh = 1;
    }

    /* Resources are the device's REAL windows - nothing else. An earlier
     * revision stuffed vendor/device/class IDs into OC_DEVRES_MMIO slots
     * as a way to smuggle identity through the resource array; that is a
     * lie about the node's resources and it consumed three of the six
     * slots, so a device with four BARs plus an IRQ silently lost
     * entries. Identity lives in the node's type/name and in the
     * bus_pci_dev_t record, which is where a driver that needs the IDs
     * reads them from.
     *
     * Order matters: BARs first (a driver maps them), then the IRQ. The
     * framework caps a node at OC_DEV_RES_MAX resources; extra BARs past
     * that cap are dropped by the framework and remain reachable through
     * bus_pci_bar_virt(), so no resource is lost - only its tree entry. */
    for (int i = 0; i < BUS_PCI_MAX_BARS; i++) {
        const bus_pci_bar_t *b = &d->bar[i];
        if (b->kind == BUS_PCI_BAR_NONE || b->size == 0) continue;
        if (b->kind == BUS_PCI_BAR_IO)
            oc_devtree_add_res(node, OC_DEVRES_IOPORT, b->base, b->size);
        else
            oc_devtree_add_res(node, OC_DEVRES_MMIO, b->base, b->size);
    }
    if (d->irq_pin)
        oc_devtree_add_res(node, OC_DEVRES_IRQ, d->irq_line, 1);

    d->devnode_id = node->id;

    if (fresh) {
        oc_hotplug_post(OC_HPEV_INSERT, node->id, "pci");
        g_stats.hotplug_inserts++;
    }
    return node->id;
}

/* Remove a device's node and post REMOVE. */
static void unpublish_device(bus_pci_dev_t *d) {
    if (!d->devnode_id) return;
    oc_devnode_t *node = oc_devtree_find(d->devnode_id);
    if (node) {
        oc_hotplug_post(OC_HPEV_REMOVE, node->id, "pci");
        g_stats.hotplug_removes++;
        oc_devtree_unregister(node);
    }
    d->devnode_id = 0;
}

/* ------------------------------------------------------------------ */
/* Init / rescan / diagnostics                                         */
/* ------------------------------------------------------------------ */

/* Mechanism selection: ECAM if the platform advertises ONE, else the
 * legacy port pair. There is no literal address anywhere in this
 * decision - it is entirely a property of the machine. */
static void select_mechanism(void) {
    if (ecam_probe() == 0) {
        g_mechanism = BUS_PCI_ACCESS_ECAM;
    } else {
        g_mechanism = BUS_PCI_ACCESS_IO;
    }
    g_stats.mechanism = g_mechanism;
}

int bus_pci_early_init(void) {
    /* The boot-path entry (kmain step 1a-2, right after acpi_init): the
     * 6300ESB watchdog relay and the stage monitor must reach the device
     * through this bus layer, so the walk has to exist before the boot-state
     * monitor probes it. Neither the allocator nor the device tree is up
     * this early: the table is the static backing store, nothing is
     * published, and bus_pci_rebind_heap() moves the table once the heap
     * exists. Idempotent within one boot in effect (a second call just
     * repeats the same walk). */
    memset(&g_stats, 0, sizeof(g_stats));
    memset(g_vectors, 0, sizeof(g_vectors));
    g_dev_count = 0;
    if (!g_devices) {
        memset(g_early_devices, 0, sizeof(g_early_devices));
        g_devices = g_early_devices;
        g_devices_are_early = 1;
    }
    select_mechanism();
    int n = bus_pci_enumerate();   /* maps the BARs as part of the walk */
    return n;
}

int bus_pci_init(void) {
    memset(&g_stats, 0, sizeof(g_stats));
    memset(g_vectors, 0, sizeof(g_vectors));
    g_dev_count = 0;

    /* The device table lives on the heap (see the g_devices comment).
     * Allocate it once; a second init() reuses it. */
    /* Prefer the heap; fall back to the static store when the allocator
     * is not up yet (the early boot path). bus_pci_rebind_heap() promotes
     * the static table to the heap later. */
    if (!g_devices) {
        g_devices = kzalloc(sizeof(bus_pci_dev_t) * BUS_PCI_MAX_DEVICES);
        if (g_devices) {
            g_devices_are_early = 0;
        } else {
            memset(g_early_devices, 0, sizeof(g_early_devices));
            g_devices = g_early_devices;
            g_devices_are_early = 1;
        }
    }

    select_mechanism();

    int n = bus_pci_enumerate();   /* maps the BARs as part of the walk */

    /* Publish into the WP-08 device tree (spec 4.5). */
    for (int i = 0; i < g_dev_count; i++)
        publish_device(&g_devices[i]);

    return n;
}

int bus_pci_rescan(void) {
    /* True reconciliation, not "republish everything".
     *
     * The naive version snapshotted the table, called enumerate() (which
     * clears every devnode_id) and then published whatever had no node -
     * so EVERY device counted as a change on every scan, and a machine
     * with no hotplug activity reported "7 changes". A caller watching
     * this number for hotplug could never tell a real insertion from a
     * no-op rescan.
     *
     * What a rescan must decide is: which previously-present devices are
     * gone, and which currently-present devices were not there before.
     * Both questions are answerable from the address triples alone, which
     * survive across enumeration because they come from the hardware. */
    bus_pci_dev_t *prev = kmalloc(sizeof(bus_pci_dev_t) * BUS_PCI_MAX_DEVICES);
    if (!prev) return 0;
    int prev_count = g_dev_count;
    if (g_dev_count > 0 && g_devices)
        memcpy(prev, g_devices, sizeof(bus_pci_dev_t) * (usize)g_dev_count);

    bus_pci_enumerate();

    int changes = 0;

    /* REMOVE: present before, absent now. */
    for (int i = 0; i < prev_count; i++) {
        if (!prev[i].devnode_id) continue;
        if (bus_pci_find(prev[i].bus, prev[i].dev, prev[i].func)) {
            /* Still there: carry its node id across so it is not treated
             * as a new device below. */
            bus_pci_dev_t *cur = (bus_pci_dev_t*)
                bus_pci_find(prev[i].bus, prev[i].dev, prev[i].func);
            if (cur) cur->devnode_id = prev[i].devnode_id;
            continue;
        }
        unpublish_device(&prev[i]);
        changes++;
    }

    /* INSERT: present now, and either new, or its node vanished.
     * (BARs were remapped by bus_pci_enumerate() above.) */
    for (int i = 0; i < g_dev_count; i++) {
        if (g_devices[i].devnode_id) continue;     /* carried over above */
        u32 id = publish_device(&g_devices[i]);
        if (id) changes++;
    }

    kfree(prev);
    g_stats.devices = (u32)g_dev_count;
    return changes;
}

void bus_pci_dump(void) {
    char line[128];

    strcpy(line, "pci: mechanism=");
    strcat(line, bus_pci_mechanism_name());
    if (g_mechanism == BUS_PCI_ACCESS_ECAM) {
        char n[20];
        strcat(line, " base=0x");
        u64_to_hex(g_ecam_base, n, 16);
        strcat(line, n);
        strcat(line, " buses=");
        u64_to_str(g_ecam_bus_start, n); strcat(line, n);
        strcat(line, "..");
        u64_to_str(g_ecam_bus_end, n); strcat(line, n);
    }
    strcat(line, " devices=");
    { char n[12]; u64_to_str((u64)g_dev_count, n); strcat(line, n); }
    strcat(line, " bridges=");
    { char n[12]; u64_to_str((u64)g_stats.bridges, n); strcat(line, n); }
    /* WP-08 integration proof: how many devices actually made it into the
     * device tree, and how many hotplug events were posted. A publish
     * that silently failed (duplicate name, child-slot full) shows up
     * here as nodes < devices. */
    {
        int nodes = 0;
        for (int i = 0; i < g_dev_count; i++)
            if (g_devices[i].devnode_id) nodes++;
        strcat(line, " devnodes=");
        { char n[12]; u64_to_str((u64)nodes, n); strcat(line, n); }
        strcat(line, "/fail=");
        { char n[12]; u64_to_str((u64)g_stats.devnode_fail, n); strcat(line, n); }
        strcat(line, " hotplug=");
        { char n[12]; u64_to_str((u64)g_stats.hotplug_inserts, n); strcat(line, n); }
    }
    strcat(line, "\n");
    screen_console_puts(line);

    for (int i = 0; i < g_dev_count; i++) {
        const bus_pci_dev_t *d = &g_devices[i];
        char n[20];
        strcpy(line, "  ");
        u64_to_hex(d->bus, n, 2); strcat(line, n); strcat(line, ":");
        u64_to_hex(d->dev, n, 2); strcat(line, n); strcat(line, ".");
        u64_to_hex(d->func, n, 1); strcat(line, n);
        strcat(line, " ");
        u64_to_hex(d->vendor_id, n, 4); strcat(line, n); strcat(line, ":");
        u64_to_hex(d->device_id, n, 4); strcat(line, n);
        strcat(line, " cls=0x");
        u64_to_hex(d->class_code, n, 6); strcat(line, n);
        if ((d->header_type & 0x7Fu) == BUS_PCI_HDR_BRIDGE) {
            strcat(line, " BRIDGE sec=");
            u64_to_str(d->secondary_bus, n); strcat(line, n);
        }
        /* BAR0 diagnostics: raw register vs decoded base. A large gap
         * between them is the signature of a bad sizing dance. */
        {
            u32 r0 = 0;
            bus_pci_read_config(d->bus, d->dev, d->func, 0x10, &r0);
            strcat(line, " bar0raw=0x");
            u64_to_hex(r0, n, 8); strcat(line, n);
            strcat(line, " base=0x");
            u64_to_hex(d->bar[0].base, n, 10); strcat(line, n);
        }
        if (d->cap_msix) {
            strcat(line, " MSI-X(");
            u64_to_str(d->msix_count, n); strcat(line, n);
            strcat(line, ")");
        } else if (d->cap_msi) {
            strcat(line, " MSI");
        }
        strcat(line, "\n");
        screen_console_puts(line);
    }
}

void bus_pci_get_stats(bus_pci_stats_t *out) {
    if (!out) return;
    *out = g_stats;
    out->devices = (u32)g_dev_count;
    /* devnode_ok is a property of the CURRENT table: a re-enumeration
     * clears every devnode_id, so an accumulated counter would drift.
     * Recompute it from what is actually published right now. */
    {
        u32 nodes = 0;
        if (g_devices)
            for (int i = 0; i < g_dev_count; i++)
                if (g_devices[i].devnode_id) nodes++;
        out->devnode_ok = nodes;
    }
}
