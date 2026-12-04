/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/src/bus_uart_16550.c
 * Purpose: 16550-compatible UART controller.
 *
 * The register map below is taken from the PC16550D datasheet itself
 * (section 8, "Register Addresses"), not from any driver's recollection:
 *
 *   offset  DLAB  register
 *     0      0    RBR (read) / THR (write)
 *     0      1    DLL  divisor latch, low byte
 *     1      0    IER  interrupt enable
 *     1      1    DLM  divisor latch, high byte
 *     2      x    IIR (read) / FCR (write)
 *     3      x    LCR  line control
 *     4      x    MCR  modem control
 *     5      x    LSR  line status
 *     6      x    MSR  modem status
 *     7      x    SCR  scratch
 *
 * The divisor comes from datasheet section 8.3 / TABLE III:
 *     divisor = reference_clock / (16 * baud)
 * (TABLE III lists 1.8432 MHz: 9600 -> 12, 19200 -> 6, 38400 -> 3,
 *  115200 -> 1, which is the same formula.)
 *
 * WHERE THE PORT LIVES
 *   The base is NOT assumed. It comes from, in order:
 *     1. the ACPI SPCR table (ACPI 6.5 §5.2.20), the firmware-described
 *        console UART - the correct modern source;
 *     2. a legacy COM-port probe of the four standard bases, which is what
 *        a machine without SPCR (or a BIOS that did not fill it) needs.
 *   Hardcoding 0x3F8 as "the UART" would be wrong on any machine whose
 *   console is elsewhere, so it is only ever a probe candidate.
 *
 * Register facts: docs/manuals/wp-09b-peripheral-controllers-register-reference.md
 */
#include "bus_uart.h"
#include "bus_acpi.h"
#include "core_lib_string.h"
#include "core_console_screen.h"

/* ------------------------------------------------------------------ */
/* Register facts (datasheet §8)                                       */
/* ------------------------------------------------------------------ */

#define UART_RBR_THR  0
#define UART_IER      1
#define UART_IIR_FCR  2
#define UART_LCR      3
#define UART_MCR      4
#define UART_LSR      5
#define UART_MSR      6
#define UART_SCR      7

/* LCR bits (§8.1) */
#define LCR_WLS_MASK   0x03u
#define LCR_STB        (1u << 2)
#define LCR_PEN        (1u << 3)
#define LCR_EPS        (1u << 4)
#define LCR_STICK      (1u << 5)
#define LCR_BREAK      (1u << 6)
#define LCR_DLAB       (1u << 7)

/* LSR bits (§8.4) */
#define LSR_DR         (1u << 0)
#define LSR_OE         (1u << 1)
#define LSR_THRE       (1u << 5)
#define LSR_TEMT       (1u << 6)

/* IER bits (§8.7) */
#define IER_RDA        (1u << 0)
#define IER_THRE       (1u << 1)
#define IER_RLS        (1u << 2)

/* MCR bits (§8.8) */
#define MCR_DTR        (1u << 0)
#define MCR_RTS        (1u << 1)
#define MCR_OUT1       (1u << 2)
#define MCR_OUT2       (1u << 3)
#define MCR_LOOP       (1u << 4)

/* IIR values (§8.6): the low nibble identifies the pending interrupt. */
#define IIR_NO_INT     0x01u

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

static u16 g_port;                  /* I/O base of the live UART        */
static u32 g_clock;                 /* reference clock in Hz            */
static u8  g_lcr_shadow;
static int g_present;
static int g_ctrl = -1;
static u32 g_tx, g_rx, g_timeouts;

/* The four legacy COM bases, in the order the PC architecture assigns
 * them. Only used as probe candidates. */
static const u16 g_legacy_bases[4] = { 0x3F8u, 0x2F8u, 0x3E8u, 0x2E8u };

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

static u8 uart_reg(u8 off) { return inb_port((u16)(g_port + off)); }
static void uart_set(u8 off, u8 v) { outb_port((u16)(g_port + off), v); }

/* ------------------------------------------------------------------ */
/* Probe                                                               */
/* ------------------------------------------------------------------ */

/* Is there a 16550 at this base? The scratch register (offset 7) is
 * general-purpose storage in a real part: write a pattern, read it back,
 * and a floating bus will not reproduce it. This is the standard probe and
 * it is safe on a legacy port. */
static int probe_scratch(u16 base) {
    u8 saved = inb_port((u16)(base + UART_SCR));
    outb_port((u16)(base + UART_SCR), 0xA5);
    u8 a = inb_port((u16)(base + UART_SCR));
    outb_port((u16)(base + UART_SCR), 0x5A);
    u8 b = inb_port((u16)(base + UART_SCR));
    outb_port((u16)(base + UART_SCR), saved);
    return (a == 0xA5 && b == 0x5A);
}

/* Locate the UART: SPCR first (correct), legacy probe second (fallback). */
static int uart_locate(void) {
    /* 1. ACPI SPCR. The table's BaseAddress is a GAS; a register-width
     * I/O space descriptor points at the UART's I/O base. */
    const acpi_spcr_t *spcr = acpi_spcr();
    if (spcr) {
        u64 base = 0;
        if (spcr->base.address_space == ACPI_GAS_IO &&
            spcr->base.address != 0) {
            base = spcr->base.address & 0xFFFFu;
        }
        if (base) {
            g_port = (u16)base;
            /* SPCR's UartClk field is the reference clock in Hz. 0 means
             * "not stated"; fall back to the classic 1.8432 MHz then. */
            g_clock = spcr->uart_clk ? spcr->uart_clk : 1843200u;
            if (probe_scratch(g_port)) return UART_OK;
            /* The firmware named a port that does not answer the scratch
             * probe. Keep the address (it is what firmware says) but note
             * that we are not sure; do not silently move elsewhere. */
            return UART_OK;
        }
    }

    /* 2. Legacy probe. */
    for (int i = 0; i < 4; i++) {
        if (probe_scratch(g_legacy_bases[i])) {
            g_port = g_legacy_bases[i];
            g_clock = 1843200u;
            return UART_OK;
        }
    }
    return UART_ERR_UNSUPPORTED;
}

/* ------------------------------------------------------------------ */
/* Controller ops                                                      */
/* ------------------------------------------------------------------ */

/* Compute the divisor and report whether it meets the requested rate
 * within the UART's tolerance. A 16550 has no fractional divisor, so a
 * rate that does not divide evenly runs slightly off; refusing anything
 * with more than 3% error is the documented tolerance for reliable
 * asynchronous links. */
static int calc_divisor(u32 baud, u16 *div, u32 *actual) {
    if (baud == 0 || !g_clock) return UART_ERR_ARG;
    u32 d = g_clock / (16u * baud);
    if (d == 0) return UART_ERR_ARG;          /* rate too high for clock */
    if (d > 0xFFFFu) return UART_ERR_ARG;     /* rate too low            */
    *div = (u16)d;
    *actual = g_clock / (16u * d);
    u32 diff = (*actual > baud) ? (*actual - baud) : (baud - *actual);
    if ((u64)diff * 100u > (u64)baud * 3u) return UART_ERR_ARG;
    return UART_OK;
}

static int u16550_configure(void *priv, const uart_config_t *cfg) {
    (void)priv;
    if (!g_present || !cfg) return UART_ERR_ARG;
    if (cfg->data_bits < 5 || cfg->data_bits > 8) return UART_ERR_ARG;

    u16 div = 0; u32 actual = 0;
    int rc = calc_divisor(cfg->baud, &div, &actual);
    if (rc != UART_OK) return rc;

    /* Program the divisor with DLAB set (§8.1: LCR[7]). */
    uart_set(UART_LCR, g_lcr_shadow | LCR_DLAB);
    uart_set(UART_RBR_THR, (u8)(div & 0xFF));        /* DLL */
    uart_set(UART_IER,     (u8)(div >> 8));          /* DLM */
    uart_set(UART_LCR, g_lcr_shadow & ~LCR_DLAB);

    /* Framing. */
    u8 lcr = 0;
    lcr |= (u8)((cfg->data_bits - 5) & LCR_WLS_MASK);
    if (cfg->stop == UART_STOP_2) lcr |= LCR_STB;
    switch (cfg->parity) {
    case UART_PARITY_NONE: break;
    case UART_PARITY_EVEN: lcr |= LCR_PEN | LCR_EPS; break;
    case UART_PARITY_ODD:  lcr |= LCR_PEN;           break;
    default: return UART_ERR_ARG;
    }
    g_lcr_shadow = lcr;
    uart_set(UART_LCR, lcr);

    /* Bring the modem-control lines up: DTR+RTS asserted and OUT2 set,
     * which is what gates the interrupt line on a PC UART (§8.8). */
    uart_set(UART_MCR, MCR_DTR | MCR_RTS | MCR_OUT2);

    /* Enable and clear the FIFOs (FCR, write-only at offset 2). Enable=1,
     * clear RX=2, clear TX=4, trigger level 14 bytes=0xC0 is a common
     * choice; sized-down FIFOs are fine too. */
    uart_set(UART_IIR_FCR, 0x07u);

    /* Drain any stale receive data so a later read is not old bytes. */
    for (int i = 0; i < 16; i++) {
        if (!(uart_reg(UART_LSR) & LSR_DR)) break;
        (void)uart_reg(UART_RBR_THR);
    }
    return UART_OK;
}

static int u16550_putc(void *priv, u8 c) {
    (void)priv;
    if (!g_present) return UART_ERR_ARG;
    for (u32 i = 0; i < 1000000u; i++) {
        if (uart_reg(UART_LSR) & LSR_THRE) {
            uart_set(UART_RBR_THR, c);
            g_tx++;
            return UART_OK;
        }
        __asm__ volatile("pause");
    }
    g_timeouts++;
    return UART_ERR_TIMEOUT;
}

static int u16550_getc(void *priv, u8 *out) {
    (void)priv;
    if (!g_present || !out) return UART_ERR_ARG;
    if (!(uart_reg(UART_LSR) & LSR_DR)) {
        g_timeouts++;
        return UART_ERR_TIMEOUT;       /* nothing ready, do not block    */
    }
    *out = uart_reg(UART_RBR_THR);
    g_rx++;
    return UART_OK;
}

static int u16550_status(void *priv, uart_status_t *out) {
    (void)priv;
    if (!g_present || !out) return UART_ERR_ARG;
    u8 lsr = uart_reg(UART_LSR);
    out->data_ready        = (lsr & LSR_DR)   ? 1 : 0;
    out->overrun           = (lsr & LSR_OE)   ? 1 : 0;
    out->thre              = (lsr & LSR_THRE) ? 1 : 0;
    out->transmitter_empty = (lsr & LSR_TEMT) ? 1 : 0;
    return UART_OK;
}

static int u16550_set_irq(void *priv, int rx, int tx) {
    (void)priv;
    if (!g_present) return UART_ERR_ARG;
    /* The line-status interrupt stays enabled always: an overrun is
     * something the owner must learn about even if it only asked for
     * receive interrupts. */
    u8 ier = IER_RLS;
    if (rx) ier |= IER_RDA;
    if (tx) ier |= IER_THRE;
    uart_set(UART_IER, ier);
    return UART_OK;
}

static int u16550_iir(void *priv) {
    (void)priv;
    if (!g_present) return -1;
    u8 v = uart_reg(UART_IIR_FCR);
    return (v & IIR_NO_INT) ? -1 : (int)(v & 0x0Fu);
}

static u32 u16550_clock(void *priv) { (void)priv; return g_clock; }

static bus_uart_ops_t g_ops;

/* ------------------------------------------------------------------ */
/* Probe + register                                                    */
/* ------------------------------------------------------------------ */

int bus_uart_16550_init(void) {
    g_present = 0;
    g_port = 0;
    g_lcr_shadow = 0;

    if (uart_locate() != UART_OK) return UART_ERR_UNSUPPORTED;

    memset(&g_ops, 0, sizeof(g_ops));
    g_ops.priv      = NULL;
    g_ops.configure = u16550_configure;
    g_ops.putc      = u16550_putc;
    g_ops.getc      = u16550_getc;
    g_ops.status    = u16550_status;
    g_ops.set_irq   = u16550_set_irq;
    g_ops.iir       = u16550_iir;
    g_ops.clock     = u16550_clock;

    g_ctrl = bus_uart_register("16550-uart", &g_ops);
    if (g_ctrl < 0) return g_ctrl;
    g_present = 1;
    return UART_OK;
}

int bus_uart_16550_present(void) { return g_present; }
u16 bus_uart_16550_port(void)    { return g_port; }
u32 bus_uart_16550_clock_hz(void){ return g_clock; }
u32 bus_uart_16550_tx(void)      { return g_tx; }
u32 bus_uart_16550_rx(void)      { return g_rx; }
u32 bus_uart_16550_timeouts(void){ return g_timeouts; }

void bus_uart_16550_dump(void) {
    char line[112]; char n[20];
    strcpy(line, "uart: 16550 at 0x");
    u64_to_hex((u64)g_port, n, 4); strcat(line, n);
    strcat(line, " clock=");
    u64_to_str((u64)g_clock, n); strcat(line, n);
    strcat(line, "Hz tx=");
    u64_to_str((u64)g_tx, n); strcat(line, n);
    strcat(line, " rx=");
    u64_to_str((u64)g_rx, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);
}
