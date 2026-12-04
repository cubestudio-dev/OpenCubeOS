/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/src/bus_p2sb.c
 * Purpose: the Primary-to-Sideband bridge.
 *
 * The sequence below is the whole point of this file. Firmware hides the
 * P2SB function so the OS cannot see it, which means a plain PCI scan
 * finds nothing and there is no BAR to read. The documented way through is:
 *
 *   1. write 0 to P2SBC (config 0xE0), which reveals the function;
 *   2. read BAR0 - that is SBREG, the window over private config space;
 *   3. write P2SBC_HIDE back, restoring what firmware set.
 *
 * Skipping step 3 leaves the machine in a state firmware did not choose,
 * so the restore is not optional. If the bridge was not hidden to begin
 * with, the value read back tells us that and we leave it alone.
 *
 * Register facts: docs/manuals/wp-09b-peripheral-controllers-register-reference.md
 * (sources: drivers/platform/x86/p2sb.c, and the PCR access convention
 *  shared by the Intel PMC/PMT drivers).
 */
#include "bus_p2sb.h"
#include "bus_pci.h"
#include "core_lib_string.h"
#include "core_console_screen.h"

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

static u64 g_sbreg;                 /* SBREG physical base (0 = absent)  */
static int g_bus = -1, g_dev = -1, g_func = -1;
static int g_hidden_by_bios;        /* remembered so diagnostics can say so */
static u32 g_pcr_reads, g_pcr_writes;

/* ------------------------------------------------------------------ */
/* PCI helpers                                                         */
/* ------------------------------------------------------------------ */

/* Read BAR0 as a 64-bit value when the BAR declares memory type with the
 * 64-bit flag (BAR bit 2), else as one dword. The P2SB window is normally
 * 64-bit on modern parts; reading only 32 bits there would truncate a
 * window above 4 GiB and silently address nothing. */
static u64 p2sb_read_bar0(int bus, int dev, int fn) {
    u32 lo = 0;
    if (bus_pci_read_config(bus, dev, fn, 0x10, &lo) != 0) return 0;
    if (lo == 0xFFFFFFFFu || lo == 0) return 0;
    if (lo & 0x1u) {
        /* I/O space BAR - SBREG must be memory. Refuse rather than
         * dereference something that is not what we expect. */
        return 0;
    }
    u64 base = (u64)(lo & 0xFFFFFFF0u);
    if (lo & 0x4u) {                /* 64-bit memory BAR */
        u32 hi = 0;
        if (bus_pci_read_config(bus, dev, fn, 0x14, &hi) == 0)
            base |= ((u64)hi) << 32;
    }
    return base;
}

/* The PCI class of an ISA/LPC bridge is 0x060100 (PCI spec). The P2SB
 * function carries class 0x060000 (host bridge-ish) on most parts, so the
 * location (00:1f.1 / 00:0d.0) is the reliable identifier and the class is
 * only used as a sanity check in diagnostics. */
static int p2sb_hide_write(int bus, int dev, int fn, u32 value) {
    bus_pci_write_config_width(bus, dev, fn, P2SB_P2SBC, 4, value);
    /* Read back: if the write did not stick, the function is not the
     * bridge we think it is and the caller must not trust the BAR. */
    u32 back = 0;
    if (bus_pci_read_config(bus, dev, fn, P2SB_P2SBC, &back) != 0) return -1;
    return (back == value) ? 0 : -1;
}

/* ------------------------------------------------------------------ */
/* Init                                                                */
/* ------------------------------------------------------------------ */

int p2sb_init(void) {
    g_sbreg = 0;
    g_bus = g_dev = g_func = -1;
    g_hidden_by_bios = 0;

    /* Try the two documented locations. A plain config read is enough to
     * tell "present and visible" from "hidden": a hidden function reads
     * all ones, exactly like an absent one. So when neither location
     * answers, we unhide each in turn and look again. */
    static const struct { int dev, fn; } locs[] = {
        { P2SB_DEVFN_MAINSTREAM, 1 },
        { P2SB_DEVFN_GOLDMONT,   0 },
    };

    for (u32 i = 0; i < sizeof(locs)/sizeof(locs[0]); i++) {
        int dev = locs[i].dev, fn = locs[i].fn;

        u32 id = 0;
        if (bus_pci_read_config(0, dev, fn, 0x00, &id) != 0) id = 0xFFFFFFFFu;
        int visible = (id != 0xFFFFFFFFu && id != 0);

        if (!visible) {
            /* Hidden by firmware. Clear the hide bit, then check whether a
             * device appeared - if not, this location simply has nothing
             * and we must put the register back the way it was. */
            u32 orig = 0;
            if (bus_pci_read_config(0, dev, fn, P2SB_P2SBC, &orig) != 0) orig = 0;
            if (p2sb_hide_write(dev, fn, 0, 0) != 0) {
                (void)p2sb_hide_write(0, dev, fn, orig);
                continue;
            }
            id = 0;
            if (bus_pci_read_config(0, dev, fn, 0x00, &id) != 0) id = 0xFFFFFFFFu;
            if (id == 0xFFFFFFFFu || id == 0) {
                (void)p2sb_hide_write(0, dev, fn, orig);
                continue;
            }
            visible = 1;
            g_hidden_by_bios = 1;
        }

        u64 bar = p2sb_read_bar0(0, dev, fn);
        if (!bar) {
            if (g_hidden_by_bios) (void)p2sb_hide_write(0, dev, fn, P2SB_P2SBC_HIDE);
            g_hidden_by_bios = 0;
            continue;
        }

        /* Restore the hide state before doing anything else, so a failure
         * later cannot leave the bridge exposed. */
        if (g_hidden_by_bios)
            (void)p2sb_hide_write(0, dev, fn, P2SB_P2SBC_HIDE);

        /* The window must be inside the kernel's identity map (first
         * 4 GiB). Above that it would need its own page tables, which this
         * early-boot path does not have; refusing is honest. */
        if (bar + 0x1000000ull > 0x100000000ull) {
            g_hidden_by_bios = 0;
            continue;
        }

        g_sbreg = bar;
        g_bus = 0; g_dev = dev; g_func = fn;
        return 0;
    }

    return -1;
}

int   p2sb_available(void)  { return g_sbreg != 0; }
u64   p2sb_sbreg_base(void) { return g_sbreg; }
int   p2sb_bus(void)  { return g_bus; }
int   p2sb_dev(void)  { return g_dev; }
int   p2sb_func(void) { return g_func; }

/* ------------------------------------------------------------------ */
/* PCR access                                                          */
/* ------------------------------------------------------------------ */

/* PCR address = SBREG + (port_id << 16) + offset.
 *
 * This is the convention the PCH documents for private configuration
 * space: the upper 16 bits select the "port" (which functional block) and
 * the lower 16 bits index a register inside it. */
static volatile u32 *pcr_ptr(u16 port_id, u16 offset) {
    if (!g_sbreg) return 0;
    u64 addr = g_sbreg + ((u64)port_id << 16) + offset;
    if (addr + 4 > 0x100000000ull) return 0;
    return (volatile u32*)(uintptr_t)addr;
}

u32 p2sb_read(u16 port_id, u16 offset) {
    volatile u32 *p = pcr_ptr(port_id, offset);
    if (!p) return 0xFFFFFFFFu;
    g_pcr_reads++;
    return *p;
}

void p2sb_write(u16 port_id, u16 offset, u32 value) {
    volatile u32 *p = pcr_ptr(port_id, offset);
    if (!p) return;
    *p = value;
    g_pcr_writes++;
}

void p2sb_update(u16 port_id, u16 offset, u32 mask, u32 value) {
    u32 v = p2sb_read(port_id, offset);
    v = (v & ~mask) | (value & mask);
    p2sb_write(port_id, offset, v);
}

void p2sb_dump(void) {
    char line[96]; char n[20];

    strcpy(line, "p2sb: ");
    if (!g_sbreg) {
        strcat(line, "not present\n");
        screen_console_puts(line);
        return;
    }
    strcat(line, "sbreg=0x");
    u64_to_hex(g_sbreg, n, 12); strcat(line, n);
    strcat(line, " at ");
    u64_to_str((u64)g_dev, n); strcat(line, n);
    strcat(line, ":");
    u64_to_str((u64)g_func, n); strcat(line, n);
    strcat(line, g_hidden_by_bios ? " (was hidden by firmware)" : " (visible)");
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, "p2sb: pcr reads=");
    u64_to_str((u64)g_pcr_reads, n); strcat(line, n);
    strcat(line, " writes=");
    u64_to_str((u64)g_pcr_writes, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);
}
