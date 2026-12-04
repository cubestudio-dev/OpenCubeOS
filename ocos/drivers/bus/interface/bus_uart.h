/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/interface/bus_uart.h
 * Purpose: 16550-compatible UART contract (baud, framing, flow, IRQ).
 *
 * WHY A SEPARATE HEADER
 *   A UART is a character device with line settings and an interrupt
 *   state machine. It is not a controller that moves blocks on a shared
 *   bus, and it is not a pin. Its contract - configure framing, set a
 *   divisor, enable interrupts, read a status register - has nothing in
 *   common with the I2C/SMBus transfer shape it used to sit beside.
 *
 * The implementation targets the National Semiconductor PC16550D and its
 * register-compatible descendants (which includes every 16550/16550A/16C550
 * part in a PC). Register map and bit fields:
 * docs/manuals/wp-09b-peripheral-controllers-register-reference.md
 * (extracted from the PC16550D datasheet itself, §8).
 */
#ifndef OC_BUS_UART_H
#define OC_BUS_UART_H

#include "types.h"

#define UART_NAME_MAX 32

#define UART_OK              0
#define UART_ERR_ARG        (-1)
#define UART_ERR_TIMEOUT    (-3)
#define UART_ERR_IO         (-6)
#define UART_ERR_UNSUPPORTED (-5)

/* Parity selection. The 16550 has PEN (enable) + EPS (even/odd) + Stick
 * Parity, which together express these; the controller encodes them. */
typedef enum {
    UART_PARITY_NONE = 0,
    UART_PARITY_EVEN,
    UART_PARITY_ODD,
} uart_parity_t;

typedef enum {
    UART_STOP_1 = 0,
    UART_STOP_2 = 1,
} uart_stop_t;

/* Line configuration. `baud` is the actual line rate; the controller
 * derives the divisor from its own reference clock, which it knows. */
typedef struct {
    u32          baud;
    u8           data_bits;     /* 5..8 */
    uart_parity_t parity;
    uart_stop_t  stop;
} uart_config_t;

/* Line status decoded from LSR, so a driver does not re-implement the bit
 * numbers the datasheet gave us. */
typedef struct {
    int data_ready;             /* LSR[0] DR  */
    int overrun;                /* LSR[1] OE  */
    int thre;                   /* LSR[5] THRE */
    int transmitter_empty;      /* LSR[6] TEMT */
} uart_status_t;

typedef struct {
    void *priv;

    /* Apply framing + baud. The controller computes the divisor from the
     * reference clock it was built with; returns UART_ERR_ARG when the
     * requested rate cannot be produced within tolerance rather than
     * silently running at the wrong speed. */
    int (*configure)(void *priv, const uart_config_t *cfg);

    /* Transmit one byte, waiting for THRE. */
    int (*putc)(void *priv, u8 c);

    /* Receive one byte without blocking if none is ready: returns
     * UART_ERR_TIMEOUT when the receive buffer is empty. */
    int (*getc)(void *priv, u8 *out);

    /* Raw line status. */
    int (*status)(void *priv, uart_status_t *out);

    /* Interrupt control. `enable` masks/unmasks the receive-data-available
     * and THRE interrupts; `rx`/`tx` select which. */
    int (*set_irq)(void *priv, int rx, int tx);

    /* The interrupt identification register, so an IRQ handler can tell
     * what fired without a second interface. Returns the IIR value. */
    int (*iir)(void *priv);

    /* Reference clock in Hz (what the divisor is computed from). */
    u32 (*clock)(void *priv);
} bus_uart_ops_t;

/* ------------------------------------------------------------------ */
/* Registration and driver API                                         */
/* ------------------------------------------------------------------ */
int bus_uart_register(const char *name, const bus_uart_ops_t *ops);
int bus_uart_count(void);
/* Withdraw a registration (a probe that discovers the part is not usable
 * after all must not leave a false capability advertised). */
int bus_uart_unregister(int ctrl);

int bus_uart_configure(int ctrl, const uart_config_t *cfg);
int bus_uart_putc(int ctrl, u8 c);
int bus_uart_getc(int ctrl, u8 *out);
int bus_uart_write(int ctrl, const u8 *buf, int len);
int bus_uart_status(int ctrl, uart_status_t *out);
int bus_uart_set_irq(int ctrl, int rx, int tx);
int bus_uart_iir(int ctrl);
u32 bus_uart_clock(int ctrl);

const char *bus_uart_name(int ctrl);
void bus_uart_dump(void);

/* ------------------------------------------------------------------ */
/* The 16550-compatible controller (bus_uart_16550.c).                 */
/* ------------------------------------------------------------------ */
/* Locate the UART (ACPI SPCR first, legacy COM probe second), register
 * it, and report UART_OK / UART_ERR_UNSUPPORTED. */
int bus_uart_16550_init(void);
void bus_uart_16550_dump(void);
int bus_uart_16550_present(void);
u16 bus_uart_16550_port(void);
u32 bus_uart_16550_clock_hz(void);
u32 bus_uart_16550_tx(void);
u32 bus_uart_16550_rx(void);
u32 bus_uart_16550_timeouts(void);

#endif /* OC_BUS_UART_H */
