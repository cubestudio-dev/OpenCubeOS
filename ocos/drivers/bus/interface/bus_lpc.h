/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/interface/bus_lpc.h
 * Purpose: LPC (Low Pin Count) bus contract - the board-level bus a
 *          Super I/O and other legacy devices hang off.
 *
 * WHY A SEPARATE HEADER
 *   LPC is not a data-transfer bus in the I2C/SMBus sense, and it is not a
 *   pin controller. It is the modern replacement for ISA: it carries
 *   I/O-cycle and memory-cycle traffic to a Super I/O chip and to the
 *   firmware hub. What a driver needs from it is a way to reach a
 *   Super I/O's configuration space (the index/data port pair), not a
 *   block-transfer API. Putting it beside SMBus - as the previous package
 *   did - forced an interface that fits neither.
 *
 * WHAT THIS EXPOSES
 *   1. Controller discovery: the PCI-to-LPC bridge (class 0x060100), its
 *      RCBA window and the LPC I/O enable register.
 *   2. Super I/O access: the standard 0x2E/0x4E index-data pairs, with
 *      device identification (chip id / revision) so a driver can decide
 *      whether a device it knows is present.
 *   3. Raw LPC I/O cycles for a driver that knows a fixed port.
 *
 * Register facts and their sources:
 * docs/manuals/wp-09b-peripheral-controllers-register-reference.md
 */
#ifndef OC_BUS_LPC_H
#define OC_BUS_LPC_H

#include "types.h"

#define LPC_NAME_MAX 32

#define LPC_OK              0
#define LPC_ERR_ARG        (-1)
#define LPC_ERR_TIMEOUT    (-3)
#define LPC_ERR_IO         (-6)
#define LPC_ERR_UNSUPPORTED (-5)

/* The standard Super I/O configuration index ports. A Super I/O listens on
 * one of them; the pair is (index, index+1) for data. */
#define LPC_SIO_INDEX_2E    0x2Eu
#define LPC_SIO_INDEX_4E    0x4Eu

/* Super I/O configuration registers used for identification. These are the
 * de-facto standard registers every Super I/O implements (the "device ID"
 * and "device revision" of the chip's own configuration space). */
#define LPC_SIO_REG_CHIPID   0x20u
#define LPC_SIO_REG_CHIPREV  0x21u
#define LPC_SIO_REG_LDN      0x07u   /* logical device number select     */
#define LPC_SIO_REG_ACTIVATE 0x30u   /* logical device activate          */

/* PCI-to-LPC bridge identity and registers (see the reference doc). */
#define LPC_PCI_CLASS_ISA    0x060100u
#define LPC_PCI_RCBA         0xF0u   /* Root Complex Base Address        */
#define LPC_PCI_GPIOBASE     0x48u   /* GPIO I/O base (ICH6 and later)   */
#define LPC_RCBA_ENABLE      (1u << 0)
#define LPC_RCBA_GCS         0x3410u /* general control/status in RCBA   */

/* Controller operations. A controller is one PCI-to-LPC bridge. */
typedef struct {
    void *priv;

    /* Enter/leave the Super I/O configuration state (the "config key"
     * sequence). Some chips need an unlock pattern first; the controller
     * performs it. Returns 0 on success. */
    int (*sio_enter)(void *priv, u16 index_port);
    int (*sio_exit)(void *priv, u16 index_port);

    /* Read one Super I/O configuration register. */
    int (*sio_read)(void *priv, u16 index_port, u8 reg, u8 *out);
    int (*sio_write)(void *priv, u16 index_port, u8 reg, u8 value);

    /* Issue a raw LPC I/O cycle (byte / word / dword), for a driver that
     * addresses a device the Super I/O config space does not cover. */
    int (*io_read8)(void *priv, u16 port, u8 *out);
    int (*io_write8)(void *priv, u16 port, u8 value);

    /* The RCBA physical base the controller found (0 when absent). */
    u64 (*rcba)(void *priv);
} bus_lpc_ops_t;

/* ------------------------------------------------------------------ */
/* Registration and driver API                                         */
/* ------------------------------------------------------------------ */
int bus_lpc_register(const char *name, const bus_lpc_ops_t *ops);
int bus_lpc_count(void);
/* Withdraw a registration (a probe that discovers the part is not usable
 * after all must not leave a false capability advertised). */
int bus_lpc_unregister(int ctrl);

/* Super I/O configuration access through controller `ctrl`. */
int bus_lpc_sio_enter(int ctrl, u16 index_port);
int bus_lpc_sio_exit(int ctrl, u16 index_port);
int bus_lpc_sio_read(int ctrl, u16 index_port, u8 reg, u8 *out);
int bus_lpc_sio_write(int ctrl, u16 index_port, u8 reg, u8 value);

/* Identify a Super I/O: reads chip id + revision. Returns 0 when a device
 * answered, LPC_ERR_TIMEOUT when nothing is at that index port. */
int bus_lpc_sio_identify(int ctrl, u16 index_port, u16 *chip_id, u8 *rev);

/* Raw LPC I/O cycles. */
int bus_lpc_io_read8(int ctrl, u16 port, u8 *out);
int bus_lpc_io_write8(int ctrl, u16 port, u8 value);

u64 bus_lpc_rcba(int ctrl);

const char *bus_lpc_name(int ctrl);
void bus_lpc_dump(void);

/* ------------------------------------------------------------------ */
/* The Intel PCH LPC controller (bus_lpc_pch.c).                       */
/* ------------------------------------------------------------------ */
int bus_lpc_pch_init(void);
void bus_lpc_pch_dump(void);
int bus_lpc_pch_present(void);
u64 bus_lpc_pch_rcba(void);
u32 bus_lpc_pch_gcs(void);
/* Probe the standard Super I/O index ports. Returns LPC_OK and fills the
 * outputs when a device answers, LPC_ERR_TIMEOUT when none does. */
int bus_lpc_pch_sio_probe(u16 *index_port, u16 *chip_id, u8 *rev);

#endif /* OC_BUS_LPC_H */
