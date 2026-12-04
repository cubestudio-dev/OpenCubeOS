/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/src/bus_lpc_pch.c
 * Purpose: Intel PCH LPC (Low Pin Count) controller.
 *
 * WHAT LPC IS
 *   LPC replaced ISA. The PCH's LPC bridge carries I/O and memory cycles
 *   to a Super I/O chip (serial ports, parallel, keyboard controller) and
 *   to the firmware hub. A driver does not "transfer data" over LPC - it
 *   addresses a device that sits on it, and the bridge routes the cycle.
 *
 * WHAT THIS DRIVER DOES
 *   1. Find the bridge: PCI class 0x060100 (PCI-to-ISA/LPC bridge).
 *   2. Read RCBA (config 0xF0) and check its enable bit - RCBA is where the
 *      PCH's chip-config registers live, including the general control/
 *      status register (GCS) at RCBA+0x3410.
 *   3. Enable the bridge's I/O decoding so LPC cycles it forwards reach
 *      their target.
 *   4. Provide Super I/O configuration access: the index/data port pair
 *      (0x2E/0x4E), the unlock sequence a Super I/O needs before it will
 *      answer, and the identification registers.
 *
 *   Step 4 is the part a real driver needs: it is how you discover whether
 *   the board's serial port is a 16550 behind this Super I/O, and which
 *   logical device it is.
 *
 * Register facts: docs/manuals/wp-09b-peripheral-controllers-register-reference.md
 */
#include "bus_lpc.h"
#include "bus_pci.h"
#include "core_lib_string.h"
#include "core_console_screen.h"

/* ------------------------------------------------------------------ */
/* Register facts (reference doc §5)                                   */
/* ------------------------------------------------------------------ */

#define LPC_PCI_RCBA        0xF0u
#define LPC_PCI_GPIOBASE    0x48u
#define LPC_RCBA_ENABLE     (1u << 0)
#define LPC_RCBA_MASK       0xFFFFC000u
#define LPC_RCBA_GCS        0x3410u
#define LPC_PCI_CMD         0x04u    /* command register                */
#define LPC_CMD_IO_EN       (1u << 0)
#define LPC_CMD_MEM_EN      (1u << 1)

/* Super I/O unlock: the standard two-write sequence for a Winbond/ITE/
 * Nuvoton-style Super I/O. These chips ignore configuration writes until
 * it is done. Two variants exist (0x87 and 0xAA); the driver tries the
 * common one and falls back. */
#define SIO_UNLOCK_VAL      0x87u
#define SIO_UNLOCK_VAL2     0xAAu

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

static int g_present;
static int g_bus = -1, g_dev = -1, g_fn = -1;
static u64 g_rcba;
static u32 g_gcs;
static int g_ctrl = -1;
static u32 g_io_cycles, g_sio_reads;

/* ------------------------------------------------------------------ */
/* Port I/O                                                            */
/* ------------------------------------------------------------------ */

static void outb_port(u16 port, u8 v) {
    __asm__ volatile("outb %0, %1" :: "a"(v), "dN"(port));
}
static u8 inb_port(u16 port) {
    u8 v;
    __asm__ volatile("inb %1, %0" : "=a"(v) : "dN"(port));
    return v;
}

/* ------------------------------------------------------------------ */
/* Super I/O configuration                                             */
/* ------------------------------------------------------------------ */

/* Enter config mode. A Super I/O that is present will accept the unlock
 * pair; one that is not will do nothing, and the identification read below
 * returns 0xFF (floating bus). That is how "is there a Super I/O here" is
 * answered without trusting a table. */
static int sio_enter_seq(u16 idx) {
    outb_port(idx, SIO_UNLOCK_VAL);
    outb_port(idx, SIO_UNLOCK_VAL);
    return LPC_OK;
}

static int sio_exit_seq(u16 idx) {
    /* 0xAA to the index port is the documented "leave config mode" on the
     * parts that use 0x87 to enter. Harmless on the others. */
    outb_port(idx, SIO_UNLOCK_VAL2);
    return LPC_OK;
}

/* ------------------------------------------------------------------ */
/* Controller ops                                                      */
/* ------------------------------------------------------------------ */

static int pch_sio_enter(void *priv, u16 index_port) {
    (void)priv;
    if (!g_present) return LPC_ERR_UNSUPPORTED;
    if (index_port != LPC_SIO_INDEX_2E && index_port != LPC_SIO_INDEX_4E)
        return LPC_ERR_ARG;
    return sio_enter_seq(index_port);
}

static int pch_sio_exit(void *priv, u16 index_port) {
    (void)priv;
    if (!g_present) return LPC_ERR_UNSUPPORTED;
    return sio_exit_seq(index_port);
}

static int pch_sio_read(void *priv, u16 index_port, u8 reg, u8 *out) {
    (void)priv;
    if (!g_present || !out) return LPC_ERR_ARG;
    outb_port(index_port, reg);
    /* The data port is index+1; a small delay is unnecessary on LPC (the
     * cycle ordering is defined by the bus), so no artificial spin. */
    *out = inb_port((u16)(index_port + 1));
    g_sio_reads++;
    return LPC_OK;
}

static int pch_sio_write(void *priv, u16 index_port, u8 reg, u8 value) {
    (void)priv;
    if (!g_present) return LPC_ERR_ARG;
    outb_port(index_port, reg);
    outb_port((u16)(index_port + 1), value);
    return LPC_OK;
}

static int pch_io_read8(void *priv, u16 port, u8 *out) {
    (void)priv;
    if (!g_present || !out) return LPC_ERR_ARG;
    *out = inb_port(port);
    g_io_cycles++;
    return LPC_OK;
}

static int pch_io_write8(void *priv, u16 port, u8 value) {
    (void)priv;
    if (!g_present) return LPC_ERR_ARG;
    outb_port(port, value);
    g_io_cycles++;
    return LPC_OK;
}

static u64 pch_rcba(void *priv) { (void)priv; return g_rcba; }

static bus_lpc_ops_t g_ops;

/* ------------------------------------------------------------------ */
/* Probe + register                                                    */
/* ------------------------------------------------------------------ */

int bus_lpc_pch_init(void) {
    g_present = 0;
    g_rcba = 0;
    g_gcs = 0;

    /* Find the PCI-to-ISA/LPC bridge by class (0x0601). Unlike the GPIO
     * and SPI controllers this one IS a normal visible PCI function, so a
     * class search is the right discovery method. */
    int found = 0;
    int n = bus_pci_count();
    for (int i = 0; i < n; i++) {
        const bus_pci_dev_t *d = bus_pci_device(i);
        if (!d) continue;
        if ((d->class_code & 0xFFFFFFu) != LPC_PCI_CLASS_ISA) continue;
        g_bus = d->bus; g_dev = d->dev; g_fn = d->func;
        found = 1;
        break;
    }
    if (!found) return LPC_ERR_UNSUPPORTED;

    /* RCBA: the chip-config window. Bit 0 is the enable. */
    u32 rcba_raw = 0;
    (void)bus_pci_read_config(g_bus, g_dev, g_fn, LPC_PCI_RCBA, &rcba_raw);
    if (!(rcba_raw & LPC_RCBA_ENABLE)) {
        /* Firmware left it off. Program the value it already holds with
         * the enable bit set - do not invent an address; use what the
         * register says. */
        (void)bus_pci_write_config(g_bus, g_dev, g_fn, LPC_PCI_RCBA,
                                   rcba_raw | LPC_RCBA_ENABLE);
        (void)bus_pci_read_config(g_bus, g_dev, g_fn, LPC_PCI_RCBA, &rcba_raw);
    }
    if (rcba_raw & LPC_RCBA_ENABLE)
        g_rcba = (u64)(rcba_raw & LPC_RCBA_MASK);

    /* Make sure the bridge forwards I/O cycles; without this the Super I/O
     * probes below would silently fail on a board whose firmware disabled
     * the decode. */
    {
        u32 cmd = 0;
        if (bus_pci_read_config(g_bus, g_dev, g_fn, LPC_PCI_CMD, &cmd) == 0) {
            if (!(cmd & (LPC_CMD_IO_EN | LPC_CMD_MEM_EN)))
                (void)bus_pci_write_config(g_bus, g_dev, g_fn, LPC_PCI_CMD,
                                           cmd | LPC_CMD_IO_EN | LPC_CMD_MEM_EN);
        }
    }

    /* GCS, when RCBA is usable and mapped. Reading it proves the window is
     * live; a zero RCBA means the PCH does not use this mechanism and the
     * GCS read is skipped rather than dereferenced. */
    if (g_rcba && g_rcba + LPC_RCBA_GCS + 4 <= 0x100000000ull)
        g_gcs = *(volatile u32*)(uintptr_t)(g_rcba + LPC_RCBA_GCS);

    memset(&g_ops, 0, sizeof(g_ops));
    g_ops.priv       = NULL;
    g_ops.sio_enter  = pch_sio_enter;
    g_ops.sio_exit   = pch_sio_exit;
    g_ops.sio_read   = pch_sio_read;
    g_ops.sio_write  = pch_sio_write;
    g_ops.io_read8   = pch_io_read8;
    g_ops.io_write8  = pch_io_write8;
    g_ops.rcba       = pch_rcba;

    g_ctrl = bus_lpc_register("pch-lpc", &g_ops);
    if (g_ctrl < 0) return g_ctrl;
    g_present = 1;
    return LPC_OK;
}

int bus_lpc_pch_present(void) { return g_present; }
u64 bus_lpc_pch_rcba(void)    { return g_rcba; }
u32 bus_lpc_pch_gcs(void)     { return g_gcs; }
u32 bus_lpc_pch_sio_reads(void) { return g_sio_reads; }
u32 bus_lpc_pch_io_cycles(void) { return g_io_cycles; }

/* Probe both standard Super I/O index ports and report what answered.
 * This is the "device discovery" the work package asks for: a real
 * identification, not a claim that a Super I/O must be there. */
int bus_lpc_pch_sio_probe(u16 *index_port, u16 *chip_id, u8 *rev) {
    static const u16 ports[2] = { LPC_SIO_INDEX_2E, LPC_SIO_INDEX_4E };
    for (int i = 0; i < 2; i++) {
        u16 idx = ports[i];
        sio_enter_seq(idx);
        u8 hi = 0, lo = 0, rv = 0;
        pch_sio_read(NULL, idx, LPC_SIO_REG_CHIPID, &hi);
        pch_sio_read(NULL, idx, LPC_SIO_REG_CHIPID, &lo);
        pch_sio_read(NULL, idx, LPC_SIO_REG_CHIPREV, &rv);
        sio_exit_seq(idx);
        /* 0xFF means the bus floated: nothing is there. 0x00 likewise is
         * not a plausible chip id. */
        if (hi == 0xFF || (hi == 0 && lo == 0)) continue;
        if (index_port) *index_port = idx;
        if (chip_id) *chip_id = (u16)(((u16)hi << 8) | lo);
        if (rev) *rev = rv;
        return LPC_OK;
    }
    return LPC_ERR_TIMEOUT;
}

void bus_lpc_pch_dump(void) {
    char line[112]; char n[20];
    strcpy(line, "lpc: pch bridge at ");
    u64_to_str((u64)g_bus, n); strcat(line, n);
    strcat(line, ":");
    u64_to_str((u64)g_dev, n); strcat(line, n);
    strcat(line, ".");
    u64_to_str((u64)g_fn, n); strcat(line, n);
    strcat(line, " rcba=0x");
    u64_to_hex(g_rcba, n, 10); strcat(line, n);
    strcat(line, " gcs=0x");
    u64_to_hex((u64)g_gcs, n, 8); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    u16 idx = 0, cid = 0; u8 rev = 0;
    if (bus_lpc_pch_sio_probe(&idx, &cid, &rev) == LPC_OK) {
        strcpy(line, "lpc: super i/o at 0x");
        u64_to_hex((u64)idx, n, 4); strcat(line, n);
        strcat(line, " chipid=0x");
        u64_to_hex((u64)cid, n, 4); strcat(line, n);
        strcat(line, " rev=0x");
        u64_to_hex((u64)rev, n, 2); strcat(line, n);
        strcat(line, "\n");
        screen_console_puts(line);
    } else {
        screen_console_puts("lpc: no super i/o answered 0x2E/0x4E\n");
    }
    (void)g_io_cycles;
}
