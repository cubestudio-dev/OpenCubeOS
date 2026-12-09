/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-10a
 * File: drivers/block/driver_block_ahci.h
 * Purpose: AHCI (SATA) host controller driver interface.
 *
 * WP-10a adds an AHCI driver so Open Cube OS can read/write mainstream
 * SATA disks and SSDs (class code 0x010601).  The driver:
 *   - enumerates AHCI PCI controllers (driver_pci_find_class_exact),
 *   - programs the controller (GHC.AE) and every implemented port,
 *   - builds command lists / command tables / H2D FIS in host memory,
 *   - performs polled 48-bit LBA DMA reads/writes (READ/WRITE DMA EXT)
 *     through a per-port bounce buffer,
 *   - registers every detected ATA drive with the blk layer ("sda"...),
 *   - exposes a FLUSH (FLUSH CACHE EXT) hook for driver_block_flush().
 *
 * Interrupt model (WP-10a): completion is signalled by a hardware
 * interrupt, not by polling.
 *   - The controller is routed through MSI-X (falling back to MSI, then to
 *     INTx) via bus_pci_irq_alloc(), so the HBA raises a real CPU interrupt
 *     when a command completes.
 *   - GHC.IE is set, each active port has PxIE.DHRS (PxIS bit 0) unmasked,
 *     and every PRDT entry carries the I bit so the device interrupts on
 *     that transfer's completion.
 *   - The per-port handler acknowledges PxIS (write-1-to-clear), records
 *     the completed slot in PxCI, and wakes the waiting command.
 *   - When no interrupt can be routed (no MSI/MSI-X capability, or the LAPIC
 *     is unusable) the driver degrades to the legacy bounded poll and says
 *     so on the console; it never silently pretends to be interrupt-driven.
 *
 * ATAPI: optical drives (PxSIG 0xEB140101) are supported through the ATA
 * PACKET command plus SCSI/MMC CDBs, which is what makes ISO9660 volumes
 * reachable.
 *
 * Hot-plug notification is intentionally not implemented (PxIE is per
 * command completion, not per hot-plug event); presence is detected at
 * init time via PxSSTS.DET, and a surprise removal is reported as an I/O
 * error by the command wait, never as a kernel panic.
 */
#ifndef OC_AHCI_H
#define OC_AHCI_H

#include "types.h"
#include "drv_bus_pci.h"

/* Maximum SATA drives we register with the blk layer. */
#define AHCI_MAX_DRIVES 4

/* WP-10a L1 extension interface: initialize an AHCI controller.
 *
 * pdev != NULL : bring up exactly that PCI function (class 0x010601),
 *                program its ports and register attached SATA drives.
 * pdev == NULL : enumerate the PCI bus and initialize every AHCI
 *                controller found (the kmain boot path).
 *
 * Returns the number of controllers initialized (>= 0), or -1 when an
 * explicit pdev was requested but is not an AHCI controller. */
int driver_block_ahci_init(driver_pci_dev_t *pdev);

/* Number of SATA drives registered by the driver (0 if none). */
int driver_block_ahci_num_drives(void);

/* Index of the blk-layer device for SATA drive `n`, or -1.
 * (Convenience for the driver_block_ahci_test command.) */
int driver_block_ahci_blk_index(int n);

/* Human-readable controller state, printed by the `ahci` shell command:
 * PCI BDF, BAR5, CAP, GHC, PI (implemented-port mask), per-port SSTS/TFD.
 * Includes the interrupt mode, vector and per-port handled-interrupt
 * counters added by WP-10a. */
void driver_block_ahci_print_state(void);

/* ---- WP-10a AHCI status query interface (spec section 7) -----------
 *
 * Machine-readable form of the same state print_state() renders.  Used by
 * the `ahci_status` shell command and by the stress/regression scripts, so
 * a failing port can be diagnosed without parsing a formatted log line.
 *
 * All functions are safe to call before/without a controller: they return
 * 0 / -1 rather than dereferencing NULL. */
typedef struct {
    u8  bus, dev, func;      /* PCI location of the controller          */
    u64 mmio_base;           /* ABAR (BAR5) virtual address             */
    u32 cap, pi;             /* raw CAP and PI                          */
    u32 ports_implemented;   /* CAP.NP + 1                              */
    int irq_vector;          /* -1 when interrupt routing is unavailable */
    u8  irq_mode;            /* 0 none, 1 MSI-X, 2 MSI, 3 INTx          */
    u32 irq_count;           /* interrupts taken by the controller hdlr */
    u32 drives_registered;
} ahci_ctrl_status_t;

/* One port's state. */
typedef struct {
    u32 ssts;                /* PxSSTS (DET in bits 3:0, IPM 11:8, SPD 7:4) */
    u32 tfd;                 /* PxTFD  (STS in 7:0, ERR in 15:8)           */
    u32 serr;                /* PxSERR                                     */
    u32 cmd;                 /* PxCMD                                      */
    u64 sectors;
    u32 block_size;          /* 512 for ATA, 2048 for an optical drive     */
    u8  present;
    u8  is_atapi;
    u8  irq_mode;
    u32 irq_count;           /* interrupts handled on this port           */
} ahci_port_status_t;

/* Fill `out` with controller `idx` (0-based).  Returns 0 on success, -1
 * when idx is out of range or no controller was initialized. */
int driver_block_ahci_get_ctrl_status(int idx, ahci_ctrl_status_t *out);

/* Fill `out` with port `port` of controller `idx`.  Returns 0 on success,
 * -1 when either index is invalid or the port is not implemented. */
int driver_block_ahci_get_port_status(int idx, int port, ahci_port_status_t *out);

/* Number of AHCI controllers that initialized successfully. */
int driver_block_ahci_num_ctrls(void);

/* Total interrupts the driver's handlers have serviced, across all
 * controllers.  The stress test samples this before/after a transfer to
 * prove the completion really came from an interrupt and not from the
 * polling fallback. */
u64 driver_block_ahci_total_interrupts(void);

/* ---- WP-10a throughput / interrupt-closure stress test --------------
 *
 * Reads and writes `total_bytes` through the blk layer in `chunk_kb`
 * chunks, timing each direction with core_timer_ticks(), and proves the
 * completions were interrupt-driven by sampling
 * driver_block_ahci_total_interrupts() before and after.
 *
 * Results are printed to the console (and therefore the serial log) in a
 * fixed, parseable shape:
 *
 *   ahci_stress: dev=sda bytes=104857600 chunk=64K
 *   ahci_stress: write  <ms> ms  <KiB/s> KiB/s  <MiB/s> MiB/s
 *   ahci_stress: read   <ms> ms  <KiB/s> KiB/s  <MiB/s> MiB/s
 *   ahci_stress: verify OK|FAIL
 *   ahci_stress: interrupts +<n> (interrupt-driven completion PROVEN)
 *   ahci_stress: PASS|FAIL
 *
 * Returns 0 when the whole run passed, nonzero otherwise.  `dev_index` is
 * a blk-layer index (as returned by driver_block_ahci_blk_index).
 *
 * A write test destroys the tail of the device, so the driver restores
 * nothing: callers must point it at a scratch disk or accept data loss in
 * the region it writes (it writes from LBA 0 upward). */
int driver_block_ahci_stress(int dev_index, u64 total_bytes, u32 chunk_kb);

#endif /* OC_AHCI_H */
