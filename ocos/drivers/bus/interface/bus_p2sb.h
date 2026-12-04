/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/interface/bus_p2sb.h
 * Purpose: the Primary-to-Sideband bridge - the key to every modern PCH
 *          peripheral.
 *
 * WHY THIS EXISTS
 *   On a modern Intel PCH the GPIO and SPI-flash controllers have no
 *   ordinary PCI BAR. Their registers live in a private configuration
 *   space reached through the P2SB bridge: you take the bridge's BAR0
 *   (SBREG), then address a register as (port_id << 16) | offset.
 *
 *   The bridge is normally HIDDEN by firmware - its function is not in
 *   the PCI device list at all. Reading its BAR therefore requires
 *   temporarily clearing the hide bit in its config space, reading BAR0,
 *   and restoring the hide bit. That dance is the reason this interface
 *   exists as its own thing rather than as a helper inside the GPIO or
 *   SPI driver: both of them need it, and neither should re-implement
 *   the unhide/read/rehide sequence.
 *
 *   Everything downstream (GPIO/SPI base addresses) is derived from what
 *   this returns. There is no hardcoded peripheral base anywhere in the
 *   tree - that is the point of the bridge.
 *
 * Register facts and their sources: docs/manuals/wp-09b-peripheral-controllers-register-reference.md
 */
#ifndef OC_BUS_P2SB_H
#define OC_BUS_P2SB_H

#include "types.h"

/* ------------------------------------------------------------------ */
/* Register facts (see the register reference for sources)             */
/* ------------------------------------------------------------------ */

/* P2SBC: the hide-control dword in the bridge's PCI configuration space.
 * Writing 0 unhides the function; P2SBC_HIDE puts it back. */
#define P2SB_P2SBC              0xE0u
#define P2SB_P2SBC_HIDE         (1u << 8)

/* The bridge sits at 00:1f.1 on mainstream PCH and at 00:0d.0 on the
 * Goldmont-derived parts. Both are tried. */
#define P2SB_DEVFN_MAINSTREAM   0x1Fu   /* device 31, function 1 */
#define P2SB_DEVFN_GOLDMONT     0x0Du   /* device 13, function 0 */

/* ------------------------------------------------------------------ */
/* Contract                                                            */
/* ------------------------------------------------------------------ */

/* Locate the bridge, unhide it long enough to learn SBREG_BAR, restore
 * its hide state, and map the window into the kernel's identity map.
 * Returns 0 on success, a negative bus error otherwise (BUS_ERR_*). */
int p2sb_init(void);

/* 1 when the bridge was found and its window is usable. */
int p2sb_available(void);

/* The physical SBREG base (0 when unavailable). */
u64 p2sb_sbreg_base(void);

/* The PCI location the bridge was found at, for diagnostics. */
int p2sb_bus(void);
int p2sb_dev(void);
int p2sb_func(void);

/* Read/write one PCR register: (port_id << 16) | offset.
 * These are the only accessors a controller should use - a controller
 * never computes the address itself, so a future PCH that moves the
 * window only changes this file.
 *
 * Returns the value; the write form returns the value written. Writes are
 * read-modify-write safe only for naturally-aligned dwords, which is what
 * every register in the reference document is. */
u32 p2sb_read(u16 port_id, u16 offset);
void p2sb_write(u16 port_id, u16 offset, u32 value);

/* Read-modify-write helper: clear `mask` then or in `value & mask`. */
void p2sb_update(u16 port_id, u16 offset, u32 mask, u32 value);

void p2sb_dump(void);

#endif /* OC_BUS_P2SB_H */
