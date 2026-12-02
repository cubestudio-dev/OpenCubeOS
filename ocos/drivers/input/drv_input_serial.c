/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-02
 * File: drivers/display/screen_serial_in.c
 * Purpose: COM1 serial RX -> keyboard queue bridge.
 *
 * 3.0.0-WP04-fix1 (bug 3): a real ANSI CSI decoder. A terminal sends
 * the arrow / Home / End / Delete navigation keys as multi-byte
 * sequences (ESC [ A, ESC [ 3 ~, ...). The old bridge pushed the ESC,
 * the '[' and the final byte as three unrelated keys, so every ring-3
 * line editor received "[A"-style garbage instead of OC_KEY_UP and
 * the navigation keys looked dead. The bridge now pre-decodes the
 * common sequences into the OC_KEY_* space BEFORE injection:
 *   ESC [ A/B/C/D   -> Up / Down / Right / Left
 *   ESC [ H / F     -> Home / End        (xterm)
 *   ESC [ 1~/7~ ... -> Home, 2~ Ins, 3~ Del, 4~/8~ End, 5~ PgUp, 6~ PgDn
 *   ESC O A/B/C/D   -> arrows in application-cursor mode (SS3)
 *   ESC [ < ... M/m -> xterm SGR mouse report: passed through RAW so
 *                      the TUI mouse decoder still sees the full
 *                      sequence byte-for-byte (its own CSI parser).
 *   lone ESC        -> OC_KEY_ESC_KEY (0x9C), the same code the PS/2
 *                      path produces for the physical key, followed by
 *                      reprocessing the next byte in idle state.
 * Sequences the decoder does not know are swallowed whole so a
 * terminal's stray escape burst can never poison the command line.
 */
#include "drv_input_serial.h"
#include "drv_input_keyboard.h"
#include "arch_irq.h"
#include "arch_idt.h"
#include "core_timer.h"   /* K-09: the tick-bailout poll registration */

static inline u8 inb(u16 p) { u8 v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline void outb(u16 p, u8 v) { __asm__ volatile("outb %0, %1" :: "a"(v), "Nd"(p)); }

#define COM1 0x3F8

/* CSI decoder state (persists across IRQs: a sequence may straddle
 * FIFO bursts). States:
 *   0 idle | 1 saw ESC | 2 in CSI | 3 CSI param | 4 SS3 (ESC O) | 5 raw passthrough */
static u8  g_csi_state;
static u8  g_csi_buf[16];
static u8  g_csi_len;

/* forward: the per-byte decoder (defined below the drain) */
static void serial_in_feed(u8 b);

/* WP-vmware-hardware-compat-and-boot-closure-Supplement 4.1: is there a
 * 16550-compatible UART at COM1 at all?
 *
 * The field report is unambiguous about the symptom - with no serial port
 * attached, ush> fills with solid blocks and the shell spams
 * "command not found:" - and equally unambiguous about the trigger: with
 * the port present, nothing happens. The only thing that changes between
 * those two runs is whether the I/O port window answers.
 *
 * On an ISA/PCI machine with no UART decoded at 0x3F8, reads from that
 * window return all-ones (the classic floating-bus value). The receive
 * path below used to trust LSR bit 0 alone, so a floating 0xFF read as
 * "data ready" and every 10 ms tick pushed up to 32 garbage bytes into the
 * keyboard ring. Those bytes become characters; the VGA glyph for 0xFF is
 * a solid block; the line editor submits them and the shell reports the
 * command as not found. That is the whole phenomenon - it needs no clearing
 * of the screen and no dropping of input to explain.
 *
 * The probe follows the NS16550D data sheet: the Scratch register (offset
 * 7) is read/write and holds whatever is written. Two distinct patterns are
 * used, because a single pattern can coincide with a floating bus value or
 * with a leftover. A device that fails both is not a UART and its receive
 * path must never be armed. This is a real detection, not a heuristic:
 * the register is part of the chip, not of the surrounding chipset.
 *
 * Note the probe deliberately does NOT rely on the LSR error bits: a
 * floating bus reports FE/PE/BI set as well, so "ignore bytes with errors"
 * would silently swallow a genuine UART's break condition. Presence is a
 * property of the device, so it is tested against the device. */
static int g_serial_present = -1;   /* -1 = not probed yet */

#define UART_SCR 0x07               /* NS16550D: Scratch register */
#define UART_LSR 0x05               /* Line Status register */
#define UART_LSR_DR   0x01          /* data ready */
#define UART_LSR_OE   0x02          /* overrun error */
#define UART_LSR_PE   0x04          /* parity error */
#define UART_LSR_FE   0x08          /* framing error */
#define UART_LSR_BI   0x10          /* break interrupt */
#define UART_LSR_ERR  0x1E          /* OR of the four error bits above */

int screen_serial_present(void) {
    if (g_serial_present >= 0)
        return g_serial_present;

    u8 save = inb(COM1 + UART_SCR);

    outb(COM1 + UART_SCR, 0x5A);
    u8 r1 = inb(COM1 + UART_SCR);
    outb(COM1 + UART_SCR, 0xA5);
    u8 r2 = inb(COM1 + UART_SCR);

    /* Put back whatever was there so a real chip is left as we found it. */
    outb(COM1 + UART_SCR, save);

    /* A 16550 must echo both patterns. 0xFF/0x00 are what a floating bus
     * and a stuck-low window give back, so they are rejected by the
     * pattern comparison itself rather than by a special case. */
    g_serial_present = (r1 == 0x5A && r2 == 0xA5) ? 1 : 0;
    return g_serial_present;
}

void screen_serial_in_init(void) {
    g_csi_state = 0;
    g_csi_len = 0;

    /* No UART: leave IRQ4 and the tick hook unarmed. The console and the
     * PS/2 keyboard are initialised independently (see core_boot_main.c),
     * so the machine keeps a working interactive shell - the serial line
     * was only ever one of two input sources. */
    if (!screen_serial_present())
        return;                     /* caller reports it; see the header */

    /* Enable FIFO + trigger at 1 byte. */
    outb(COM1 + 2, 0xC7);
    /* Enable received-data-available IRQ (bit 0 of IER). */
    outb(COM1 + 1, 0x01);
    /* IRQ4 will now fire on each byte received. */
    arch_irq_register_handler(4, screen_serial_in_irq_handler, NULL);
    /* K-09 (WP-severe-fix-and-closure): the 10 ms tick backstop for the
     * edge-loss window (see screen_serial_in_poll below) - whatever a
     * lost INTR edge strands in the RBR, the tick collects within
     * 10 ms, paste bursts included. */
    core_timer_register_periodic(screen_serial_in_poll, NULL, 10);
}

/* Map a finished CSI/SS3 body to an OC_KEY_* code. Returns 0 when the
 * sequence is recognized-but-unmapped (swallow) and -1 when unknown
 * (also swallow; the line must never see sequence fragments). */
static int csi_finalize(const u8 *b, u8 n) {
    if (n == 0) return -1;
    u8 fin = b[n - 1];
    /* No-param finals: arrows + Home/End. */
    if (n == 1) {
        switch (fin) {
            case 'A': return OC_KEY_UP;
            case 'B': return OC_KEY_DOWN;
            case 'C': return OC_KEY_RIGHT;
            case 'D': return OC_KEY_LEFT;
            case 'H': return OC_KEY_HOME;
            case 'F': return OC_KEY_END;
            default:  return -1;
        }
    }
    /* Tilde finals with a numeric parameter. */
    if (fin == '~' && n >= 2) {
        /* 3.0.0-WP06g2: TWO-digit finals first - ESC[11~ is F1 while
         * ESC[1~ is Home, so the first byte alone cannot decide (the
         * one-digit switch below would shadow every 1x/2x code).
         * The xterm F-key sequences make F2 (the editors' IME
         * toggle) reachable from REAL serial terminals - the raw
         * 0x90..0x9B codes can never arrive over serial (bytes
         * >= 0x80 are UTF-8 paste, biased +0x100), so the CSI table
         * is the only road. */
        if (n >= 3 && b[0] >= '1' && b[0] <= '2' && b[1] >= '0' && b[1] <= '9') {
            int num = (b[0] - '0') * 10 + (b[1] - '0');
            switch (num) {
                case 11: return OC_KEY_F1;
                case 12: return OC_KEY_F2;
                case 13: return OC_KEY_F3;
                case 14: return OC_KEY_F4;
                case 15: return OC_KEY_F5;
                case 17: return OC_KEY_F6;
                case 18: return OC_KEY_F7;
                case 19: return OC_KEY_F8;
                case 20: return OC_KEY_F9;
                case 21: return OC_KEY_F10;
                case 23: return OC_KEY_F11;
                case 24: return OC_KEY_F12;
                default: return -1;
            }
        }
        u8 p = b[0];
        switch (p) {
            case '1': case '7': return OC_KEY_HOME;
            case '2':           return OC_KEY_INS;
            case '3':           return OC_KEY_DEL;
            case '4': case '8': return OC_KEY_END;
            case '5':           return OC_KEY_PGUP;
            case '6':           return OC_KEY_PGDN;
            default:            return -1;
        }
    }
    /* SS3 finals P/Q/R/S: F1..F4 in application mode (xterm sends
     * ESC O P for F1, ESC O Q for F2, ...). */
    if (fin == 'P') return OC_KEY_F1;
    if (fin == 'Q') return OC_KEY_F2;
    if (fin == 'R') return OC_KEY_F3;
    if (fin == 'S') return OC_KEY_F4;
    return -1;
}

/* The shared drain: run the CSI/SS3 decode + queue injection over every
 * byte the RBR currently holds. Called from the IRQ4 handler (the fast
 * lane) and from the K-09 tick poll (the edge-loss backstop below).
 *
 * BUG-0323 (A7-18): the drain is bounded (a stuck or absent UART whose
 * LSR data-ready bit reads 1 forever - 0xFF from a nonexistent port -
 * used to spin this loop for eternity and hang the whole machine).
 * Whatever a bound leaves behind waits for the next IRQ (the FIFO
 * trigger re-arms) or the tick poll. */
static void serial_in_drain(void) {
    /* Check IIR: bit 0 = 0 means interrupt pending. An IIR with no
     * interrupt pending can still be called with LSR DR=1 (the tick
     * poll's precondition) - exactly the level-held state an edge loss
     * strands - so the drain walks the DR bit, not the IIR.
     *
     * Supplement 4.1: the presence probe above stops the no-UART case,
     * but the drain still must not trust a single status bit - a UART can
     * sit on a shared/floating window during early bring-up, and the PS/2
     * side already learned this the hard way (driver_input_keyboard.c
     * drops the i8042's 0xFF "no data" byte and re-drains on a run of
     * spurious interrupts). The same two guards apply here:
     *
     *   1. Only consume when DR is set AND the four line-error bits are
     *      clear. A read that reports FE/PE/BI/OE is not a character.
     *   2. Drop 0xFF explicitly. With the LSR read back as all-ones it is
     *      indistinguishable from a floating window, and it is never a
     *      legitimate character in a text console, so it can only ever
     *      become the solid-block glyph the field report shows.
     *
     * A guard that is never needed on real hardware costs one compare;
     * a guard that is missing costs the console. */
    u8 lsr = inb(COM1 + UART_LSR);
    if ((lsr & UART_LSR_DR) == 0)
        return;

    int drained = 0;
    while (drained < 32) {
        lsr = inb(COM1 + UART_LSR);
        if ((lsr & UART_LSR_DR) == 0)
            break;
        drained++;
        /* A window that answers 0xFF everywhere reports every error bit
         * at once; skip the data read entirely in that case. */
        if (lsr & UART_LSR_ERR) {
            (void)inb(COM1);        /* consume the flagged byte */
            continue;
        }
        u8 b = inb(COM1);
        if (b == 0xFF)
            continue;               /* never a console character */
        serial_in_feed(b);
    }
}

void screen_serial_in_irq_handler(void *ctx, arch_irq_frame_t *f) {
    (void)ctx; (void)f;
    serial_in_drain();
}

/* K-09 (WP-severe-fix-and-closure): the tick-bailout serial RX poll.
 *
 * The COM1 RX interrupt path is a LEVEL source (the 16550 holds INTR
 * high while the RBR holds data) behind an EDGE-triggered 8259 input.
 * When a burst lands while line service is in flight the new bytes
 * raise no new edge, and after the EOI the whole remainder can sit in
 * the FIFO uncollected - the live-caught face of this: a long command
 * line fired back-to-back after a previous one (a paste, or a test
 * harness matching a stale prompt) lost EVERY byte of the second line
 * (keyboard queue empty, no echo, the shell waiting forever - the
 * HTTPS E2E's 'hung' wget). The tick poll is the belt-and-braces
 * backstop: every 10 ms the LSR data-ready bit is checked and the
 * same drain runs - whatever an edge loss strands, the tick collects
 * within 10 ms. The IRQ path stays the fast lane; the poll only ever
 * sees what the IRQ path failed to collect. */
void screen_serial_in_poll(void *ctx) {
    (void)ctx;
    if (!screen_serial_present())
        return;
    /* Same guard as the IRQ path: DR set and no line error. */
    u8 lsr = inb(COM1 + UART_LSR);
    if ((lsr & UART_LSR_DR) && !(lsr & UART_LSR_ERR))
        serial_in_drain();
}
/* The per-byte decoder (CSI/SS3 pre-decode + legacy mapping).
 * Shared by the IRQ4 fast lane and the K-09 tick backstop: every
 * byte the RBR hands over goes through this exactly once.
 * A `return` ends THIS byte; the caller moves to the next one. */
static void serial_in_feed(u8 b) {
    /* ---- 3.0.0-WP04-fix1: CSI/SS3 pre-decode ---- */
    if (g_csi_state == 5) {
        /* raw passthrough (xterm SGR mouse): forward until the
         * final M/m byte, then back to idle. */
        u16 key = (b >= 0x80) ? (u16)b + 0x100 : (u16)b;
        driver_input_keyboard_inject(key);
        if (b == 'M' || b == 'm') g_csi_state = 0;
        return;
    }
    if (g_csi_state == 1) {           /* saw ESC */
        if (b == '[') { g_csi_state = 2; g_csi_len = 0; return; }
        if (b == 'O') { g_csi_state = 4; g_csi_len = 0; return; }
        /* Not a sequence opener: deliver the physical Esc code and
         * reprocess this byte from idle. */
        driver_input_keyboard_inject(OC_KEY_ESC_KEY);
        g_csi_state = 0;
        /* fall through to the idle handling of b below */
    } else if (g_csi_state == 2 || g_csi_state == 3) {
        /* in CSI: first param byte decides mouse passthrough. */
        if (g_csi_state == 2 && b == '<') {
            /* SGR mouse: replay the consumed prefix raw (the TUI
             * mouse decoder wants the full original sequence),
             * then forward everything up to the final byte. */
            driver_input_keyboard_inject(0x1B);
            driver_input_keyboard_inject((u16)'[');
            driver_input_keyboard_inject((u16)'<');
            g_csi_state = 5;
            return;
        }
        if ((b >= '0' && b <= '9') || b == ';' || b == '?') {
            if (g_csi_len < sizeof(g_csi_buf)) g_csi_buf[g_csi_len++] = b;
            if (g_csi_len >= sizeof(g_csi_buf)) g_csi_state = 0; /* overflow: drop */
            else g_csi_state = 3;
            return;
        }
        /* final byte */
        if (b >= 0x40 && b <= 0x7E) {
            if (g_csi_len < sizeof(g_csi_buf)) g_csi_buf[g_csi_len] = b;
            else { g_csi_state = 0; return; }   /* overflow: drop */
            int key = csi_finalize(g_csi_buf, g_csi_len + 1);
            g_csi_state = 0;
            if (key > 0) driver_input_keyboard_inject((u16)key);
            /* <= 0: swallowed (unknown or intentionally unbound) */
            return;
        }
        /* garbage inside a sequence: drop the whole thing */
        g_csi_state = 0;
        return;
    } else if (g_csi_state == 4) {    /* SS3: one final byte */
        g_csi_state = 0;
        if (b >= 'A' && b <= 'D') {
            static const u16 ss3_arrows[4] = {
                OC_KEY_UP, OC_KEY_DOWN, OC_KEY_RIGHT, OC_KEY_LEFT
            };
            driver_input_keyboard_inject(ss3_arrows[b - 'A']);
        } else if (b == 'P' || b == 'Q' || b == 'R' || b == 'S') {
            /* WP06g2: xterm application-mode F1..F4 */
            static const u16 ss3_fkeys[4] = {
                OC_KEY_F1, OC_KEY_F2, OC_KEY_F3, OC_KEY_F4
            };
            driver_input_keyboard_inject(ss3_fkeys[b - 'P']);
        }
        return;  /* unknown SS3 pair swallowed */
    }

    /* ---- idle: legacy single-byte mapping (unchanged) ---- */
    u16 key;
    switch (b) {
        case '\r': case '\n':
            key = OC_KEY_ENTER;
            break;
        case 0x7F: case 0x08:
            key = OC_KEY_BACKSPACE;
            break;
        case 0x03: /* Ctrl+C */
            key = OC_KEY_CTRL_C;
            break;
        case 0x04: /* Ctrl+D */
            key = OC_KEY_CTRL_D;
            break;
        case 0x1B:
            g_csi_state = 1;   /* arm the sequence detector */
            return;
        case '\t':
            key = OC_KEY_TAB;
            break;
        default:
            if (b >= 0x20 && b < 0x7F) {
                key = (u16)b;
            } else if (b >= 0x01 && b < 0x20) {
                /* WP-10-wp08fix1: pass the remaining Ctrl+letter codes
                 * (0x01=A ... 0x1A=Z) straight through - the kernel
                 * line editor and the editors bind them (Ctrl+A/E/U/
                 * K/W, Ctrl+O save, Ctrl+X exit, Ctrl+K del line...).
                 * A real terminal sends exactly these bytes. */
                key = (u16)b;
            } else if (b >= 0x80) {
                /* WP-10-chinese_support: 8-bit bytes are UTF-8
                 * continuation/lead bytes (pasted CJK text). They
                 * must not collide with the OC_KEY_* special range
                 * (0x80..0x9B), so inject them biased by +0x100;
                 * the line editor strips the bias before storing. */
                key = (u16)b + 0x100;
            } else {
                return;
            }
    }
    /* Push directly into the keyboard queue via the internal API.
     * We mark the modifiers as 0 since serial doesn't carry mods. */
    /* Reuse the keyboard IRQ handler's queue by calling a helper. */
    driver_input_keyboard_inject(key);

}
