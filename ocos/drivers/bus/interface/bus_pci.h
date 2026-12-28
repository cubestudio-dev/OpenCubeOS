/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-09a-pci-pcie-bus
 * File: drivers/bus/interface/bus_pci.h
 * Purpose: THE public PCI/PCIe bus contract. This is the ONLY header a
 *          driver may include to reach PCI configuration space, device
 *          resources or interrupt routing. It is the interface half of
 *          the NAK split (interface/ vs src/): the implementation lives
 *          in drivers/bus/src/ and nothing in this header depends on it.
 *
 * ARCHITECTURAL RULE (WP-09a, spec 4.6): a driver must never touch the
 * 0xCF8/0xCFC port pair, never walk a bus itself, and never decode a
 * BAR by hand. It asks this layer. The bus layer owns both access
 * mechanisms and chooses between them per access; the driver neither
 * knows nor cares which one answered.
 *
 * SPECIFICATION BASIS (verified against PCI Local Bus Specification 3.0
 * and PCI Express Base Specification; the field-level encodings below
 * are cross-checked against the canonical register definitions in
 * Linux's include/linux/pci_regs.h, which mirror those documents):
 *
 *   6.1  Configuration Space Organization
 *   6.2.5.1 Base Address Registers (type encoding in bits 2:1)
 *   6.2.4  Command Register (I/O, MEM, BUS_MASTER enables)
 *   6.7  Capabilities List (status bit 4, first pointer at 0x34)
 *   6.8.1 MSI Capability (ID 0x05)
 *   6.8.2 MSI-X Capability (ID 0x11), Table/PBA in a BAR (BIR + offset)
 *   PCIe 6.x: 7.5.1 MSI/MSI-X, 7.7.5 MMCONFIG/ECAM (memory-mapped
 *             configuration space, layout: bus<<20 | dev<<15 | fn<<12)
 */
#ifndef OC_BUS_PCI_H
#define OC_BUS_PCI_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Limits                                                              */
/* ------------------------------------------------------------------ */

#define BUS_PCI_MAX_BUS        256   /* 8-bit bus numbers, full range    */
#define BUS_PCI_MAX_DEV         32   /* 5-bit device numbers             */
#define BUS_PCI_MAX_FUNC         8   /* 3-bit function numbers           */
#define BUS_PCI_MAX_DEVICES    256   /* enumeration result capacity      */
#define BUS_PCI_MAX_BARS         6   /* BAR0..BAR5, PCI 3.0 6.2.5.1      */
#define BUS_PCI_MAX_CAPS        32   /* capability-chain walk bound      */

/* Configuration space sizes (PCI 3.0 6.1: 64-byte header, 256-byte
 * space for PCI; PCIe extends it to 4096 bytes, reachable only via
 * ECAM/MMCONFIG). */
#define BUS_PCI_CFG_SPACE_LEGACY  256u
#define BUS_PCI_CFG_SPACE_ECAM   4096u

/* ------------------------------------------------------------------ */
/* Standard config-space registers (offsets, PCI 3.0 chapter 6)        */
/* ------------------------------------------------------------------ */

#define BUS_PCI_CFG_VENDOR_ID       0x00   /* 16 bits                   */
#define BUS_PCI_CFG_DEVICE_ID       0x02   /* 16 bits                   */
#define BUS_PCI_CFG_COMMAND         0x04   /* 16 bits, 6.2.4            */
#define BUS_PCI_CFG_STATUS          0x06   /* 16 bits                   */
#define BUS_PCI_CFG_REVISION        0x08   /* 8 bits                    */
#define BUS_PCI_CFG_PROG_IF         0x09   /* 8 bits                    */
#define BUS_PCI_CFG_SUBCLASS        0x0A   /* 8 bits                    */
#define BUS_PCI_CFG_CLASS           0x0B   /* 8 bits (base class)       */
#define BUS_PCI_CFG_CACHE_LINE      0x0C
#define BUS_PCI_CFG_LATENCY         0x0D
#define BUS_PCI_CFG_HEADER_TYPE     0x0E   /* 8 bits                    */
#define BUS_PCI_CFG_BIST            0x0F
#define BUS_PCI_CFG_BAR0            0x10   /* 6.2.5.1: BAR0..BAR5       */
#define BUS_PCI_CFG_CAP_PTR         0x34   /* 6.7: first capability     */

/* Command register bits (6.2.4). */
#define BUS_PCI_CMD_IO          0x0001u  /* respond to I/O space        */
#define BUS_PCI_CMD_MEMORY      0x0002u  /* respond to memory space     */
#define BUS_PCI_CMD_MASTER      0x0004u  /* bus master (DMA)            */
#define BUS_PCI_CMD_INTX_DIS    0x0400u  /* INTx emulation disable      */

/* Status register bits. */
#define BUS_PCI_STATUS_CAPLIST  0x0010u  /* 6.7: capability list exists */

/* Header type (0x0E), 6.1. */
#define BUS_PCI_HDR_NORMAL      0x00     /* type 0: endpoint            */
#define BUS_PCI_HDR_BRIDGE      0x01     /* type 1: PCI-to-PCI bridge   */
#define BUS_PCI_HDR_CARDBUS     0x02
#define BUS_PCI_HDR_MULTIFUNC   0x80     /* bit 7: multi-function device*/

/* Type-1 (bridge) registers, PCI 3.0 6.3. */
#define BUS_PCI_CFG_PRIMARY_BUS   0x18
#define BUS_PCI_CFG_SECONDARY_BUS 0x19
#define BUS_PCI_CFG_SUBORDINATE   0x1A
#define BUS_PCI_CFG_IO_BASE       0x1C
#define BUS_PCI_CFG_MEM_BASE      0x20
#define BUS_PCI_CFG_MEM_LIMIT     0x22
#define BUS_PCI_CFG_PREF_BASE     0x24

/* ------------------------------------------------------------------ */
/* Capability IDs (PCI 3.0 6.7 / PCIe 7.5)                             */
/* ------------------------------------------------------------------ */

#define BUS_PCI_CAP_ID_PM        0x01   /* Power Management               */
#define BUS_PCI_CAP_ID_MSI       0x05   /* PCI 3.0 6.8.1                  */
#define BUS_PCI_CAP_ID_VENDOR    0x09
#define BUS_PCI_CAP_ID_PCIE      0x10   /* PCIe 7.5.3                     */
#define BUS_PCI_CAP_ID_MSIX      0x11   /* PCI 3.0 6.8.2                  */

/* Deviation from the mainline kernel's naming: the capability-chain
 * offset field is spelled out because a bare `next` reads like a bus
 * number at every call site. */
#define BUS_PCI_CAP_NEXT(hdr)    ((u8)(((hdr) >> 8) & 0xFFu))

/* MSI capability layout (PCI 3.0 6.8.1, Figure 6-9). All offsets are
 * relative to the capability's own config-space offset. */
#define BUS_PCI_MSI_CTRL         0x02   /* Message Control (16 bits)      */
#define BUS_PCI_MSI_ADDR_LO      0x04   /* Message Address low dword      */
#define BUS_PCI_MSI_ADDR_HI      0x08   /* Message Address high (64-bit)  */
#define BUS_PCI_MSI_DATA_32      0x08   /* Message Data (32-bit capable)  */
#define BUS_PCI_MSI_DATA_64      0x0C   /* Message Data (64-bit capable)  */
#define BUS_PCI_MSI_MASK_32      0x0C   /* per-vector mask (32-bit)       */
#define BUS_PCI_MSI_MASK_64      0x10   /* per-vector mask (64-bit)       */

#define BUS_PCI_MSI_CTRL_ENABLE  0x0001u /* bit 0: MSI enable             */
#define BUS_PCI_MSI_CTRL_MMC     0x000Eu /* bits 3:1: multi-message capab */
#define BUS_PCI_MSI_CTRL_MME     0x0070u /* bits 6:4: multi-message enab  */
#define BUS_PCI_MSI_CTRL_64BIT   0x0080u /* bit 7: 64-bit address capable */
#define BUS_PCI_MSI_CTRL_MASKABLE 0x0100u /* bit 8: per-vector masking    */
#define BUS_PCI_MSI_CTRL_MASK    0x0001u /* bit 0 of mask reg: vector 0   */

/* MSI-X capability layout (PCI 3.0 6.8.2, Figure 6-11). */
#define BUS_PCI_MSIX_CTRL        0x02   /* Message Control (16 bits)      */
#define BUS_PCI_MSIX_TABLE       0x04   /* Table Offset/BIR dword         */
#define BUS_PCI_MSIX_PBA         0x08   /* PBA Offset/BIR dword           */

#define BUS_PCI_MSIX_CTRL_QSIZE  0x07FFu /* bits 10:0: table size - 1     */
#define BUS_PCI_MSIX_CTRL_MASKALL 0x4000u /* bit 14: function mask        */
#define BUS_PCI_MSIX_CTRL_ENABLE 0x8000u /* bit 15: MSI-X enable          */

/* Table Offset/BIR: bits 2:0 select the BAR (BIR), bits 31:3 give the
 * byte offset inside that BAR (spec: the field is dword-aligned, so the
 * low three bits are the BAR index, NOT part of the offset). */
#define BUS_PCI_MSIX_BIR_MASK    0x00000007u
#define BUS_PCI_MSIX_OFF_MASK    0xFFFFFFF8u

/* One MSI-X table entry is 16 bytes: Address(8) | Data(4) | Vector
 * Control(4). The vector control register is the LAST dword - masking
 * entry N means setting bit 0 of entry N's fourth dword. */
#define BUS_PCI_MSIX_ENTRY_SIZE  16u
#define BUS_PCI_MSIX_ENTRY_ADDR_LO 0x0u
#define BUS_PCI_MSIX_ENTRY_ADDR_HI 0x4u
#define BUS_PCI_MSIX_ENTRY_DATA    0x8u
#define BUS_PCI_MSIX_ENTRY_CTRL    0xCu
#define BUS_PCI_MSIX_ENTRY_MASKED  0x00000001u

/* ------------------------------------------------------------------ */
/* BAR encoding (PCI 3.0 6.2.5.1)                                      */
/* ------------------------------------------------------------------ */

typedef enum {
    BUS_PCI_BAR_NONE  = 0,
    BUS_PCI_BAR_IO    = 1,   /* I/O space: use port I/O (in/out)        */
    BUS_PCI_BAR_MEM32 = 2,   /* 32-bit memory window                    */
    BUS_PCI_BAR_MEM64 = 3,   /* 64-bit memory window: BAR pair          */
} bus_pci_bar_kind_t;

typedef struct {
    u8   index;          /* 0..5                                   */
    u8   kind;           /* bus_pci_bar_kind_t                     */
    u8   prefetchable;   /* memory BARs: bit 3 of the raw register */
    u8   _pad;
    u64  base;           /* decoded base address (physical)        */
    u64  size;           /* size in bytes, 0 when unknown/unset    */
    u64  virt;           /* kernel virtual alias (0 = unmapped)    */
} bus_pci_bar_t;

/* ------------------------------------------------------------------ */
/* Device descriptor                                                   */
/* ------------------------------------------------------------------ */

typedef struct {
    u8   bus;
    u8   dev;
    u8   func;
    u8   header_type;    /* BUS_PCI_HDR_*; bit 7 = multi-function  */
    u16  vendor_id;
    u16  device_id;
    u16  subsystem_vendor;
    u16  subsystem_id;
    u32  class_code;     /* 24-bit: base<<16 | sub<<8 | prog-if    */
    u8   revision;
    u8   irq_pin;        /* 0 = none, 1..4 = INTA#..INTD#          */
    u8   irq_line;
    u8   _pad;

    /* Bus topology (bridges). */
    u8   secondary_bus;
    u8   subordinate_bus;

    /* Capabilities (config-space offsets, 0 = absent). */
    u8   cap_msi;
    u8   cap_msix;
    u8   cap_pcie;
    u8   pcie_type;

    /* MSI-X table geometry (valid when cap_msix != 0). */
    u8   msix_bar;       /* BAR index holding the table            */
    u32  msix_offset;    /* byte offset inside that BAR            */
    u32  msix_count;     /* number of table entries                */
    u32  msix_pba_offset;
    u8   msix_pba_bar;

    /* Resources. */
    bus_pci_bar_t bar[BUS_PCI_MAX_BARS];
    int  nbar;

    /* WP-08 integration. */
    u32  devnode_id;     /* oc_devnode id, 0 = not registered      */
    int  live;
} bus_pci_dev_t;

/* ------------------------------------------------------------------ */
/* Configuration space access - THE ONLY legal path                    */
/* ------------------------------------------------------------------ */

/* Which mechanism answered the last/next config access. Introspection
 * only; a driver must never branch on this. */
typedef enum {
    BUS_PCI_ACCESS_NONE = 0,
    BUS_PCI_ACCESS_ECAM = 1,   /* memory-mapped (MMCONFIG)          */
    BUS_PCI_ACCESS_IO   = 2,   /* legacy 0xCF8/0xCFC port pair      */
} bus_pci_access_t;

/* Read/write one dword of configuration space. offset must be
 * dword-aligned. Returns 0 on success, -EINVAL on a bad argument, -ENOENT
 * when no mechanism can reach the address (e.g. offset > 255 with no
 * ECAM). 0xFFFFFFFF/0 is a legal VALUE (device absent), not an error. */
int bus_pci_read_config(u8 bus, u8 dev, u8 func, u16 offset, u32 *out);
int bus_pci_write_config(u8 bus, u8 dev, u8 func, u16 offset, u32 value);

/* Narrower accessors built on the dword primitive. */
int bus_pci_read_config8(u8 bus, u8 dev, u8 func, u16 offset, u8 *out);
int bus_pci_read_config16(u8 bus, u8 dev, u8 func, u16 offset, u16 *out);
int bus_pci_write_config8(u8 bus, u8 dev, u8 func, u16 offset, u8 value);
int bus_pci_write_config16(u8 bus, u8 dev, u8 func, u16 offset, u16 value);

/* Byte-granular configuration access with an EXPLICIT transfer width.
 *
 * The narrow accessors above implement sub-dword access by
 * read-modify-write of the containing dword, which is the portable way
 * and is what almost every device needs. A few devices - the i6300ESB
 * watchdog being the one in this tree - decode configuration writes by
 * the CYCLE LENGTH: its LOCK register at 0x68 only takes effect on a
 * genuine 1-byte write, and a 4-byte write that merely carries the right
 * value in the low byte is ignored by the hardware. For those, the bus
 * layer must emit a true 8-bit cycle.
 *
 * These two entry points do that. Sub-dword requests (1 or 2 bytes) are
 * issued through the legacy port pair - the PCI spec's byte-enable
 * capability - whether or not ECAM covers the bus: memory-mapped config
 * space has no sub-dword cycles, and its read-modify-write emulation
 * hands such a device a 4-byte cycle that the register ignores (the
 * 6300ESB relay disarm was lost exactly this way on an ECAM machine).
 * The legacy pair coexists with MMCONFIG on every x86 platform. Dword
 * requests use whichever mechanism covers the bus; bus_pci_access_for()
 * tells the caller which. */
int bus_pci_read_config_width(u8 bus, u8 dev, u8 func, u16 offset,
                              int width, u32 *out);
int bus_pci_write_config_width(u8 bus, u8 dev, u8 func, u16 offset,
                               int width, u32 value);

/* The mechanism in force for (bus). */
bus_pci_access_t bus_pci_access_for(u8 bus);
/* Which mechanism the layer INITIALISED.  BUS_PCI_ACCESS_ECAM only when
 * an MCFG/ECAM window was found and validated; otherwise IO. Never a
 * hardcoded address - read it from bus_pci_info(). */
bus_pci_access_t bus_pci_mechanism(void);

/* The ECAM window the layer discovered (0 when none). This is a read of
 * the platform's MCFG-derived base, never a literal. */
u64 bus_pci_ecam_base(void);

/* Human-readable mechanism name ("ECAM" / "IO") for logs and probes. */
const char *bus_pci_mechanism_name(void);

/* ------------------------------------------------------------------ */
/* Enumeration                                                         */
/* ------------------------------------------------------------------ */

/* Depth-first walk from bus 0, descending through every PCI-to-PCI
 * bridge found (recursive: a bridge's secondary bus is scanned, and
 * bridges on that bus are scanned in turn). Populates the internal
 * device table. Returns the number of functions found, or a negative
 * error. Idempotent: a second call re-enumerates from scratch. */
int bus_pci_enumerate(void);

/* Number of enumerated functions. */
int bus_pci_count(void);
/* Device by index [0, count). NULL when out of range. */
const bus_pci_dev_t *bus_pci_device(int index);
/* Look a device up by address. NULL when unknown. */
const bus_pci_dev_t *bus_pci_find(u8 bus, u8 dev, u8 func);
/* Find by vendor+device. nth = 0 is the first match. */
const bus_pci_dev_t *bus_pci_find_id(u16 vendor, u16 device, int nth);
/* Find by class: `mask` selects which of the 24 class bits to compare;
 * pass 0xFFFFFF for an exact triple, 0xFF0000 for any device in the
 * base class. */
const bus_pci_dev_t *bus_pci_find_class(u32 class_code, u32 mask, int nth);

/* ------------------------------------------------------------------ */
/* BAR handling                                                        */
/* ------------------------------------------------------------------ */

/* Probe one BAR: sizes it with the all-ones mask dance (PCI 3.0
 * 6.2.5.1) - save, write 0xFFFFFFFF, read back the mask, restore the
 * saved value, so no live decode window is left disturbed. Handles I/O,
 * 32-bit memory and 64-bit memory BARs (the latter consuming the
 * adjacent BAR). Returns 0 on success, -ENOENT for an unimplemented
 * BAR. */
int bus_pci_probe_bar(u8 bus, u8 dev, u8 func, int index, bus_pci_bar_t *out);

/* Map a device's memory BARs into kernel virtual address space through
 * the VMM so a driver can dereference them. I/O BARs are reported (they
 * need no mapping) but not mapped. Returns the number of BARs mapped. */
int bus_pci_map_bars(bus_pci_dev_t *dev);

/* Virtual alias for a BAR index, 0 when not mapped / not a memory BAR. */
u64 bus_pci_bar_virt(const bus_pci_dev_t *dev, int index);

/* Enable I/O decode + memory decode + bus mastering (PCI 3.0 6.2.4). */
int bus_pci_enable_device(const bus_pci_dev_t *dev);

/* ------------------------------------------------------------------ */
/* Interrupt routing: MSI / MSI-X (spec 4.4, mandatory)               */
/* ------------------------------------------------------------------ */

/* An interrupt handler as the architecture layer expects it. The frame
 * pointer is the CPU-pushed interrupt frame; a MSI handler that does not
 * inspect it simply ignores the argument. Declared here (rather than
 * pulling arch headers into every driver) so the bus contract is
 * self-contained; the layout is fixed by arch_idt.h. */
struct arch_irq_frame;
typedef void (*bus_pci_irq_fn_t)(void *ctx, struct arch_irq_frame *f);

/* Pick a free vector from the MSI window (0x30..0x6F), bind `handler`
 * to it through the LAPIC, and program the DEVICE to deliver MSI or
 * MSI-X to that vector on this CPU. MSI-X is preferred when present.
 * Returns the vector (>= 0x30) on success, negative on failure.
 * `table_index` selects the MSI-X table entry (ignored for MSI). */
int bus_pci_irq_alloc(const bus_pci_dev_t *dev, int table_index,
                      bus_pci_irq_fn_t handler, void *ctx,
                      const char *owner);

/* Program an explicit vector instead of allocating one (the caller
 * already registered it via the LAPIC). */
int bus_pci_msi_enable(const bus_pci_dev_t *dev, u8 vector);
int bus_pci_msix_enable(const bus_pci_dev_t *dev, int table_index, u8 vector);

/* Mask/unmask one MSI-X table entry (Vector Control bit 0). */
int bus_pci_msix_mask(const bus_pci_dev_t *dev, int table_index, int masked);

/* WP-11b: legacy INTx routing for a device with neither MSI nor MSI-X
 * (PCI Local Bus Spec 3.0 2.2.6 "INTx# Signalling"; the pin is read from
 * configuration offset 0x3D, the line from 0x3C - both published by the
 * firmware before the kernel boots, see bus_pci_dev_t).
 *
 * Binds `handler` on the legacy IRQ line named in the device's Interrupt
 * Line register; the kernel IRQ dispatcher owns the line (it unmasks the
 * controller and calls every handler on the line, so a handler must check
 * its device and return when nothing is pending).
 *
 * Returns the IRQ line number (1..15) on success; -1 when the device has
 * no usable line, -2 when the line is already claimed through this
 * interface, -3 when the kernel refused the registration.  Line 0 counts
 * as "not assigned": it is the PIT timer line on every PC and no PCI
 * function is routed to it.
 *
 * This is an explicit call, deliberately NOT folded into
 * bus_pci_irq_alloc(): a driver asks for it when (and only when) its
 * silicon has no MSI capability, so the MSI/MSI-X callers keep exactly
 * the behaviour they have today. */
int bus_pci_irq_alloc_intx(const bus_pci_dev_t *dev, bus_pci_irq_fn_t handler,
                           void *ctx, const char *owner);

/* Release: disable MSI/MSI-X on the device and free the vector; for a
 * device routed through bus_pci_irq_alloc_intx() the handler is removed
 * from the legacy IRQ line instead. */
int bus_pci_irq_free(const bus_pci_dev_t *dev);
int bus_pci_irq_free_vector(int vector);

/* Which routing the device ended up with. */
typedef enum {
    BUS_PCI_IRQ_NONE = 0,
    BUS_PCI_IRQ_INTX = 1,
    BUS_PCI_IRQ_MSI  = 2,
    BUS_PCI_IRQ_MSIX = 3,
} bus_pci_irq_mode_t;
bus_pci_irq_mode_t bus_pci_irq_mode(const bus_pci_dev_t *dev);

/* ------------------------------------------------------------------ */
/* Initialisation + WP-08 integration                                  */
/* ------------------------------------------------------------------ */

/* The boot-path scan (kmain step 1a-2, right after acpi_init and before
 * the boot-state monitor): picks the access mechanism, walks the bus into
 * the static early table and sizes/maps the BARs. Publishes nothing (the
 * device tree and the allocator do not exist yet; bus_pci_rebind_heap()
 * moves the table once they do). Returns the device count. This is the
 * scan the 6300ESB watchdog relay is found by - without it the watchdog
 * is reported absent and an armed relay resets the machine unattended. */
int bus_pci_early_init(void);

/* Initialise the bus layer: pick the access mechanism (ECAM when an
 * MCFG window exists and validates, else legacy I/O), enumerate the
 * topology, size the BARs, map the memory windows, publish a node per
 * device into the WP-08 device tree and post an INSERT hotplug event
 * for each. Safe to call once at boot; returns the device count. */
int bus_pci_init(void);

/* Promote the device table from the early static store to the heap. Call
 * once the kernel allocator is available (the bus is initialised before
 * mem_heap_init so the watchdog can be reached through it). Returns 0 when
 * the table is on the heap, -1 when the allocation failed. */
int bus_pci_rebind_heap(void);

/* Re-scan and reconcile against the WP-08 device tree + hotplug queue:
 * posts INSERT for new devices and REMOVE for vanished ones. This is
 * the entry a hotplug path (or a test) calls. Returns the number of
 * topology changes applied. */
int bus_pci_rescan(void);

/* Diagnostic dump (one line per device, plus the access mechanism). */
void bus_pci_dump(void);

/* Counters for the diagnostics surface. */
typedef struct {
    bus_pci_access_t mechanism;
    u32 devices;
    u32 bridges;
    u32 ecam_reads;
    u32 ecam_writes;
    u32 io_reads;
    u32 io_writes;
    u32 msi_programmed;
    u32 msix_programmed;
    u32 hotplug_inserts;
    u32 hotplug_removes;
    u32 intx_bound;       /* WP-11b: INTx handlers bound through bus_pci_irq_alloc_intx() */
    u32 devnode_ok;      /* devices published into the WP-08 tree */
    u32 devnode_fail;    /* registration refused (tree full, dup name) */
    /* MSI-MSIX introspection (diagnostics only): the last programmed
     * table entry as read back from the BAR. */
    u64 msix_last_tbl;
    u32 msix_last_addr;
    u32 msix_last_data;
    u32 msix_last_ctrl;
} bus_pci_stats_t;
void bus_pci_get_stats(bus_pci_stats_t *out);

#ifdef __cplusplus
}
#endif

#endif /* OC_BUS_PCI_H */
