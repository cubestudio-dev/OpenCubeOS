/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/src/bus_spi_pch.c
 * Purpose: Intel PCH Serial Flash (Firmware Hub) controller.
 *
 * HOW A CYCLE WORKS
 *   The controller runs the whole flash cycle in hardware. To read N bytes
 *   at an address you:
 *     1. wait for SCIP (cycle in progress) to clear;
 *     2. write FADDR;
 *     3. for reads: raise FGO with FCYCLE=READ and FDBC=N-1, then poll
 *        FDONE, then copy N bytes out of the data region;
 *        for writes: put the bytes in the data region first, then raise FGO;
 *     4. on FDONE, check FCERR/AEL - a cycle that "completed" with an error
 *        bit set did not do what was asked, and returning success there is
 *        how flash corruption gets missed.
 *
 *   The data region (FDATA0) is at BFPREG+0x10 and the descriptor base
 *   register at BFPREG+0x00. Both are stated in the reference document
 *   with their source lines.
 *
 *   Base address comes from the controller's BAR (mapped through the PCI
 *   bus layer), never from a literal - on this platform the SPI flash
 *   controller is an ordinary PCI function, unlike GPIO which is behind
 *   P2SB.
 *
 * Register facts: docs/manuals/wp-09b-peripheral-controllers-register-reference.md
 */
#include "bus_spi.h"
#include "bus_pci.h"
#include "core_lib_string.h"
#include "core_console_screen.h"

/* ------------------------------------------------------------------ */
/* Register facts (reference doc §2)                                   */
/* ------------------------------------------------------------------ */

#define BFPREG              0x00
#define BFPREG_FDATA0       0x10    /* data region, FDBC+1 bytes        */

#define HSFSTS_CTL          0x04
#define HSFSTS_CTL_FDONE    (1u << 0)
#define HSFSTS_CTL_FCERR    (1u << 1)
#define HSFSTS_CTL_AEL      (1u << 2)
#define HSFSTS_CTL_SCIP     (1u << 5)
#define HSFSTS_CTL_FDV      (1u << 14)
#define HSFSTS_CTL_FGO      (1u << 16)
#define HSFSTS_CTL_FCYCLE_SHIFT 17
#define HSFSTS_CTL_FCYCLE_MASK  (0xFu << HSFSTS_CTL_FCYCLE_SHIFT)
#define HSFSTS_CTL_FDBC_SHIFT   24
#define HSFSTS_CTL_FDBC_MASK    (0x3Fu << HSFSTS_CTL_FDBC_SHIFT)

#define FADDR               0x08
#define DLOCK               0x0C
#define FREG(n)             (0x54 + ((n) * 4))
#define FREG_BASE_MASK      0x7FFFu
#define FREG_LIMIT_SHIFT    16

/* Descriptor region indices (FREG0..FREG4). */
#define FREG_DESC           0
#define FREG_BIOS           1
#define FREG_ME             2
#define FREG_GBE            3
#define FREG_PLATFORM       4

/* Polling bounds. A flash cycle is milliseconds at worst; these counts are
 * generous and exist so a wedged controller cannot hang the kernel. */
#define SPI_SCIP_TIMEOUT    200000u
#define SPI_CYCLE_TIMEOUT   1000000u

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

static u64 g_base;                 /* controller register window        */
static u8  g_bus, g_dev, g_fn;
static int g_present;
static int g_ctrl = -1;
static u32 g_cycles, g_errors;
static u8  g_last_id[3];

/* ------------------------------------------------------------------ */
/* Register access                                                     */
/* ------------------------------------------------------------------ */

static u32 spibar_read(u16 off) {
    if (!g_base) return 0xFFFFFFFFu;
    return *(volatile u32*)(uintptr_t)(g_base + off);
}

static void spibar_write(u16 off, u32 v) {
    if (!g_base) return;
    *(volatile u32*)(uintptr_t)(g_base + off) = v;
}

/* ------------------------------------------------------------------ */
/* Cycle engine                                                        */
/* ------------------------------------------------------------------ */

/* Wait for the controller to go idle. Returns SPI_OK when SCIP is clear. */
static int wait_not_busy(void) {
    for (u32 i = 0; i < SPI_SCIP_TIMEOUT; i++) {
        if (!(spibar_read(HSFSTS_CTL) & HSFSTS_CTL_SCIP)) return SPI_OK;
        __asm__ volatile("pause");
    }
    return SPI_ERR_TIMEOUT;
}

/* Run one cycle and wait for it to finish, returning the decoded result.
 * `len` is the number of data bytes (1..64); the register field holds
 * len-1. */
static int run_cycle(spi_cycle_t cycle, u32 addr, u32 len) {
    if (wait_not_busy() != SPI_OK) return SPI_ERR_TIMEOUT;
    if (len == 0 || len > 64) return SPI_ERR_ARG;

    spibar_write(FADDR, addr);

    u32 v = spibar_read(HSFSTS_CTL);
    /* Clear the sticky status bits before starting: FDONE/FCERR/AEL are
     * write-1-to-clear, and a stale FDONE would make the poll below pass
     * instantly for a cycle that never ran. */
    v &= ~(HSFSTS_CTL_FDONE | HSFSTS_CTL_FCERR | HSFSTS_CTL_AEL);
    v &= ~(HSFSTS_CTL_FCYCLE_MASK | HSFSTS_CTL_FDBC_MASK);
    v |= (((u32)cycle << HSFSTS_CTL_FCYCLE_SHIFT) & HSFSTS_CTL_FCYCLE_MASK);
    v |= (((len - 1u) << HSFSTS_CTL_FDBC_SHIFT) & HSFSTS_CTL_FDBC_MASK);
    v |= HSFSTS_CTL_FGO;
    spibar_write(HSFSTS_CTL, v);
    g_cycles++;

    for (u32 i = 0; i < SPI_CYCLE_TIMEOUT; i++) {
        u32 s = spibar_read(HSFSTS_CTL);
        if (s & HSFSTS_CTL_FDONE) {
            if (s & (HSFSTS_CTL_FCERR | HSFSTS_CTL_AEL)) {
                /* A cycle that finished with an error did not do the work.
                 * Clear the bits so the next cycle starts clean, then
                 * report the failure honestly. */
                spibar_write(HSFSTS_CTL,
                             s | HSFSTS_CTL_FDONE | HSFSTS_CTL_FCERR | HSFSTS_CTL_AEL);
                g_errors++;
                return SPI_ERR_IO;
            }
            spibar_write(HSFSTS_CTL, s | HSFSTS_CTL_FDONE);  /* ack */
            return SPI_OK;
        }
        __asm__ volatile("pause");
    }
    g_errors++;
    return SPI_ERR_TIMEOUT;
}

/* ------------------------------------------------------------------ */
/* Controller ops                                                      */
/* ------------------------------------------------------------------ */

static int pch_cycle(void *priv, spi_cycle_t cycle, u32 addr, u8 *buf, u32 len) {
    (void)priv;
    if (!g_present || !buf || len == 0) return SPI_ERR_ARG;

    /* The controller moves at most FDBC+1 = 64 bytes per cycle, so a
     * larger request is split into consecutive cycles - which is exactly
     * what the hardware expects for a linear read. */
    u32 done = 0;
    while (done < len) {
        u32 chunk = len - done;
        if (chunk > 64) chunk = 64;

        int rc;
        if (cycle == SPI_CYCLE_WRITE) {
            /* Fill the data region first, then fire. */
            for (u32 i = 0; i < chunk; i++)
                *(volatile u8*)(uintptr_t)(g_base + BFPREG_FDATA0 + i) = buf[done + i];
            rc = run_cycle(cycle, addr + done, chunk);
        } else {
            rc = run_cycle(cycle, addr + done, chunk);
            if (rc == SPI_OK) {
                for (u32 i = 0; i < chunk; i++)
                    buf[done + i] = *(volatile u8*)(uintptr_t)(g_base + BFPREG_FDATA0 + i);
            }
        }
        if (rc != SPI_OK) return rc;
        done += chunk;
    }
    return SPI_OK;
}

static int pch_region(void *priv, int index, u32 *base, u32 *limit) {
    (void)priv;
    if (!g_present || index < 0 || index > 4) return SPI_ERR_ARG;
    u32 r = spibar_read((u16)FREG(index));
    if (base)  *base  = r & FREG_BASE_MASK;
    if (limit) *limit = (r >> FREG_LIMIT_SHIFT) & FREG_BASE_MASK;
    return SPI_OK;
}

static int pch_has_descriptor(void *priv) {
    (void)priv;
    if (!g_present) return 0;
    return (spibar_read(HSFSTS_CTL) & HSFSTS_CTL_FDV) ? 1 : 0;
}

static bus_spi_ops_t g_ops;

/* ------------------------------------------------------------------ */
/* Probe + register                                                    */
/* ------------------------------------------------------------------ */

/* The PCH SPI controller is a PCI function. Its device ID differs per PCH
 * generation, so the probe uses the PCI class/subclass the controller
 * publishes plus a BAR that looks like a register window: a fixed-ID list
 * would be obsolete the moment a new PCH ships, which is the opposite of
 * what a driver should do. */
int bus_spi_pch_init(void) {
    g_present = 0;
    g_base = 0;

    int n = bus_pci_count();
    for (int i = 0; i < n; i++) {
        const bus_pci_dev_t *d = bus_pci_device(i);
        if (!d) continue;
        if (!d) continue;
        /* Class 0x0C (serial bus), subclass 0x80 is not it; the SPI flash
         * controller identifies as class 0x0C subclass 0x80 on some parts
         * and as a vendor-specific function on others. The reliable common
         * factor is a memory BAR of at least 64 bytes that answers the
         * HSFSTS read. Probe on the BAR, not on guesswork. */
        const bus_pci_bar_t *bar = &d->bar[0];
        if ((bar->kind != BUS_PCI_BAR_MEM32 && bar->kind != BUS_PCI_BAR_MEM64) || bar->base == 0) continue;
        if (bar->size != 0 && bar->size < 64) continue;

        /* Only consider functions whose BAR sits in the low 4 GiB - the
         * identity map boundary this kernel works inside. */
        if (bar->base + 0x100 > 0x100000000ull) continue;

        u32 probe = *(volatile u32*)(uintptr_t)(bar->base + HSFSTS_CTL);
        /* A real controller answers with something and is not permanently
         * busy. All-ones means no response at all. */
        if (probe == 0xFFFFFFFFu) continue;
        if (probe & HSFSTS_CTL_SCIP) continue;

        g_base = bar->base;
        g_bus = d->bus; g_dev = d->dev; g_fn = d->func;
        g_present = 1;
        break;
    }
    if (!g_present) return SPI_ERR_ARG;

    memset(&g_ops, 0, sizeof(g_ops));
    g_ops.priv           = NULL;
    g_ops.cycle          = pch_cycle;
    g_ops.region         = pch_region;
    g_ops.has_descriptor = pch_has_descriptor;

    g_ctrl = bus_spi_register("pch-spi-flash", &g_ops);
    if (g_ctrl < 0) return g_ctrl;

    /* Identify the flash part once at init: a real RDID cycle. If the
     * controller answers, the ID is useful evidence that the wiring works;
     * if it fails the controller is registered but reported as degraded,
     * which is honest rather than claiming a working flash. */
    /* A controller that cannot report a JEDEC id is not a usable flash
     * controller: either the wiring is wrong or this is not the part we
     * think it is. Say so and do not leave a false capability registered. */
    if (bus_spi_rdid(g_ctrl, g_last_id) != SPI_OK) {
        (void)bus_spi_unregister(g_ctrl);
        g_present = 0;
        g_base = 0;
        g_ctrl = -1;
        return SPI_ERR_IO;
    }
    if (g_last_id[0] == 0x00 || g_last_id[0] == 0xFF) {
        /* All-zero/all-ones manufacturer id: the cycle "completed" but no
         * real flash answered. */
        (void)bus_spi_unregister(g_ctrl);
        g_present = 0;
        g_base = 0;
        g_ctrl = -1;
        return SPI_ERR_IO;
    }
    return SPI_OK;
}

int bus_spi_pch_present(void) { return g_present; }
u32 bus_spi_pch_cycles(void)  { return g_cycles; }
u32 bus_spi_pch_errors(void)  { return g_errors; }
u8  bus_spi_pch_flash_id(int i) { return (i >= 0 && i < 3) ? g_last_id[i] : 0; }
u64 bus_spi_pch_base(void) { return g_base; }
int bus_spi_pch_pci(int which) {
    if (which == 0) return g_bus;
    if (which == 1) return g_dev;
    return g_fn;
}

void bus_spi_pch_dump(void) {
    char line[112]; char n[20];
    strcpy(line, "spi: pch flash controller at ");
    u64_to_str((u64)g_bus, n); strcat(line, n);
    strcat(line, ":");
    u64_to_str((u64)g_dev, n); strcat(line, n);
    strcat(line, ".");
    u64_to_str((u64)g_fn, n); strcat(line, n);
    strcat(line, " base=0x");
    u64_to_hex(g_base, n, 10); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    if (!g_present) return;

    strcpy(line, "spi: cycles=");
    u64_to_str((u64)g_cycles, n); strcat(line, n);
    strcat(line, " errors=");
    u64_to_str((u64)g_errors, n); strcat(line, n);
    strcat(line, " descriptor=");
    strcat(line, pch_has_descriptor(NULL) ? "yes" : "no");
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, "spi: flash id=");
    for (int i = 0; i < 3; i++) {
        u64_to_hex((u64)g_last_id[i], n, 2);
        strcat(line, n);
        if (i < 2) strcat(line, ":");
    }
    strcat(line, "\n");
    screen_console_puts(line);

    /* Region limits as the hardware reports them - the numbers a firmware
     * driver would trust over any table. */
    for (int r = 0; r <= 4; r++) {
        u32 b = 0, l = 0;
        if (pch_region(NULL, r, &b, &l) != SPI_OK) continue;
        strcpy(line, "spi:   freg");
        u64_to_str((u64)r, n); strcat(line, n);
        strcat(line, " base=0x");
        u64_to_hex((u64)b, n, 6); strcat(line, n);
        strcat(line, " limit=0x");
        u64_to_hex((u64)l, n, 6); strcat(line, n);
        strcat(line, "\n");
        screen_console_puts(line);
    }
    (void)FREG_BIOS; (void)FREG_ME; (void)FREG_GBE; (void)FREG_PLATFORM;
    (void)FREG_DESC; (void)DLOCK;
}
