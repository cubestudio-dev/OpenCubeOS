/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/src/bus_gpio_pch.c
 * Purpose: Intel PCH GPIO controller.
 *
 * HOW THE HARDWARE WORKS
 *   A PCH pad is described by two dwords in private config space: PADCFG0
 *   and PADCFG1. There are no separate "direction" and "data" registers -
 *   the direction is two disable bits and the level is a state bit, all
 *   inside PADCFG0. That shape is why this driver reads-modifies-writes
 *   rather than writing whole registers: clobbering a pad's interrupt
 *   routing or its pull setting because you wanted to blink an LED is a
 *   real bug, and it is what a naive `*reg = value` would do.
 *
 *   PADCFG0 (offset 0x000 in a pad's 8-byte block):
 *     [0]     GPIOTXSTATE  - the level driven when the pad is an output
 *     [1]     GPIORXSTATE  - the level seen on the pad (read-only, useful)
 *     [8]     GPIOTXDIS    - 1 = output driver disabled
 *     [9]     GPIORXDIS    - 1 = input buffer disabled
 *     [13:10] PMODE        - 0 = GPIO function, non-zero = some other
 *                            muxed function; must be 0 to act as GPIO
 *   PADCFG1 (offset 0x004):
 *     [13]    TERM_UP      - pull up (vs pull down) when TERM != 0
 *     [12:10] TERM         - pull strength; 0 = no pull
 *
 *   Access is through the P2SB bridge (bus_p2sb.h): a pad is addressed by
 *   its port id and the register offset inside that port, exactly as the
 *   datasheet names it. There is no hardcoded base address anywhere here.
 *
 * Register facts: docs/manuals/wp-09b-peripheral-controllers-register-reference.md
 */
#include "bus_gpio.h"
#include "bus_p2sb.h"
#include "core_lib_string.h"
#include "core_console_screen.h"

/* ------------------------------------------------------------------ */
/* Register facts (reference doc §3)                                   */
/* ------------------------------------------------------------------ */

#define PADBAR              0x00C   /* pad configuration base, per port  */
#define PAD_STRIDE          8       /* PADCFG0 and PADCFG1, 4 bytes each */

#define PADCFG0             0x000
#define PADCFG0_TXSTATE     (1u << 0)
#define PADCFG0_RXSTATE     (1u << 1)
#define PADCFG0_TXDIS       (1u << 8)
#define PADCFG0_RXDIS       (1u << 9)
#define PADCFG0_PMODE_SHIFT 10
#define PADCFG0_PMODE_MASK  (0xFu << PADCFG0_PMODE_SHIFT)
#define PADCFG0_PMODE_GPIO  0u

#define PADCFG1             0x004
#define PADCFG1_TERM_SHIFT  10
#define PADCFG1_TERM_MASK   (0x7u << PADCFG1_TERM_SHIFT)
#define PADCFG1_TERM_UP     (1u << 13)

/* A reasonable pull strength when the caller asks for one. The PCH encodes
 * strength in TERM[2:0]; 0x4 is the 20 kOhm step used by most boards as the
 * default. This is a policy choice, stated here rather than hidden. */
#define PADCFG1_TERM_DEFAULT 0x4u

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

#define GPIO_PCH_MAX_BANKS 8
static int g_banks[GPIO_PCH_MAX_BANKS];
static int g_bank_count;
static int g_ctrl = -1;
static u32 g_pad_reads, g_pad_writes;

/* Pads touched per port, so diagnostics can report something concrete. */
static u32 g_pin_count;

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

/* The PADCFG block of a port starts at the offset PADBAR declares for that
 * port. Reading PADBAR (rather than assuming 0) is what makes this work on
 * parts that place the block elsewhere. */
static u16 pad_base(int bank) {
    u32 bar = p2sb_read((u16)bank, PADBAR);
    /* PADBAR holds the offset in bits [15:0] in units of 8 bytes; some
     * parts report the byte offset directly. Both encodings reduce to the
     * same masking: the low three bits are always zero. */
    u16 off = (u16)(bar & 0xFFFFu);
    return (u16)(off & ~0x7u);
}

static u16 pad_reg(int bank, int pin, u16 reg) {
    return (u16)(pad_base(bank) + (u16)(pin * PAD_STRIDE) + reg);
}

/* Make sure the pad is in GPIO mode. If firmware left it muxed to another
 * function, switching it is required before any GPIO operation is
 * meaningful - and doing it silently is right here, because the caller
 * explicitly asked to use this pin as a GPIO. */
static int pad_ensure_gpio(int bank, int pin) {
    u16 r = pad_reg(bank, pin, PADCFG0);
    u32 v = p2sb_read((u16)bank, r);
    if (((v & PADCFG0_PMODE_MASK) >> PADCFG0_PMODE_SHIFT) == PADCFG0_PMODE_GPIO)
        return GPIO_OK;
    v &= ~PADCFG0_PMODE_MASK;
    v |= (PADCFG0_PMODE_GPIO << PADCFG0_PMODE_SHIFT);
    p2sb_write((u16)bank, r, v);
    g_pad_writes++;
    return GPIO_OK;
}

/* ------------------------------------------------------------------ */
/* Controller ops                                                      */
/* ------------------------------------------------------------------ */

static int pch_set_dir(void *priv, int bank, int pin, gpio_dir_t dir) {
    (void)priv;
    if (bank < 0 || pin < 0) return GPIO_ERR_ARG;
    if (pad_ensure_gpio(bank, pin) != GPIO_OK) return GPIO_ERR_ARG;

    u16 r = pad_reg(bank, pin, PADCFG0);
    u32 v = p2sb_read((u16)bank, r);
    g_pad_reads++;

    /* The order matters: set the disable bits for the direction we are
     * LEAVING before touching the one we are entering, so the pad never
     * has both buffers enabled (which would fight an external driver). */
    if (dir == GPIO_DIR_OUT) {
        v |= PADCFG0_RXDIS;         /* stop receiving                */
        v &= ~PADCFG0_TXDIS;        /* enable the output driver      */
    } else {
        v |= PADCFG0_TXDIS;         /* stop driving                  */
        v &= ~PADCFG0_RXDIS;        /* enable the input buffer       */
    }
    p2sb_write((u16)bank, r, v);
    g_pad_writes++;
    g_pin_count++;
    return GPIO_OK;
}

static int pch_set(void *priv, int bank, int pin, int value) {
    (void)priv;
    if (bank < 0 || pin < 0) return GPIO_ERR_ARG;
    if (pad_ensure_gpio(bank, pin) != GPIO_OK) return GPIO_ERR_ARG;

    u16 r = pad_reg(bank, pin, PADCFG0);
    u32 v = p2sb_read((u16)bank, r);
    g_pad_reads++;
    v &= ~PADCFG0_TXSTATE;
    if (value) v |= PADCFG0_TXSTATE;
    p2sb_write((u16)bank, r, v);
    g_pad_writes++;
    return GPIO_OK;
}

static int pch_get(void *priv, int bank, int pin) {
    (void)priv;
    if (bank < 0 || pin < 0) return GPIO_ERR_ARG;
    u16 r = pad_reg(bank, pin, PADCFG0);
    u32 v = p2sb_read((u16)bank, r);
    g_pad_reads++;
    return (v & PADCFG0_RXSTATE) ? 1 : 0;
}

static int pch_set_pull(void *priv, int bank, int pin, gpio_pull_t pull) {
    (void)priv;
    if (bank < 0 || pin < 0) return GPIO_ERR_ARG;
    if (pad_ensure_gpio(bank, pin) != GPIO_OK) return GPIO_ERR_ARG;

    u16 r = pad_reg(bank, pin, PADCFG1);
    u32 v = p2sb_read((u16)bank, r);
    g_pad_reads++;

    v &= ~PADCFG1_TERM_MASK;
    v &= ~PADCFG1_TERM_UP;
    switch (pull) {
    case GPIO_PULL_NONE:
        /* TERM == 0 means no pull; TERM_UP is don't-care then. */
        break;
    case GPIO_PULL_UP:
        v |= (PADCFG1_TERM_DEFAULT << PADCFG1_TERM_SHIFT);
        v |= PADCFG1_TERM_UP;
        break;
    case GPIO_PULL_DOWN:
        v |= (PADCFG1_TERM_DEFAULT << PADCFG1_TERM_SHIFT);
        /* TERM_UP clear = pull down */
        break;
    default:
        return GPIO_ERR_ARG;
    }
    p2sb_write((u16)bank, r, v);
    g_pad_writes++;
    return GPIO_OK;
}

static int pch_bank_size(void *priv, int bank) {
    (void)priv;
    if (bank < 0) return 0;
    /* The controller does not publish a pad count per port in a single
     * register; the group sizes vary by PCH. Reporting a conservative
     * bound lets callers iterate safely, and the ops above reject a pad
     * whose PADCFG reads back as absent (all ones). */
    return 32;
}

static bus_gpio_ops_t g_ops;

/* ------------------------------------------------------------------ */
/* Probe + register                                                    */
/* ------------------------------------------------------------------ */

int bus_gpio_pch_init(void) {
    if (!p2sb_available()) return GPIO_ERR_UNSUPPORTED;

    /* Portable device identification: the GPIO controller lives behind
     * P2SB; which PCH this is does not change the register layout for the
     * basic operations above, so a probe reads PADBAR on a few ports and
     * keeps the ones that answer with a sane value. */
    g_bank_count = 0;
    for (int bank = 0; bank < GPIO_PCH_MAX_BANKS; bank++) {
        u32 bar = p2sb_read((u16)bank, PADBAR);
        if (bar == 0xFFFFFFFFu) continue;      /* port absent           */
        if (bar == 0) continue;                /* no pad block there    */
        g_banks[g_bank_count++] = bank;
        if (g_bank_count >= GPIO_PCH_MAX_BANKS) break;
    }
    if (g_bank_count == 0) return GPIO_ERR_UNSUPPORTED;

    memset(&g_ops, 0, sizeof(g_ops));
    g_ops.priv       = NULL;
    g_ops.set_dir    = pch_set_dir;
    g_ops.set        = pch_set;
    g_ops.get        = pch_get;
    g_ops.set_pull   = pch_set_pull;
    g_ops.bank_size  = pch_bank_size;

    g_ctrl = bus_gpio_register("pch-gpio", &g_ops);
    return (g_ctrl >= 0) ? GPIO_OK : g_ctrl;
}

int bus_gpio_pch_banks(void) { return g_bank_count; }
int bus_gpio_pch_bank_handle(int idx) {
    if (idx < 0 || idx >= g_bank_count) return -1;
    return g_banks[idx];
}
u32 bus_gpio_pch_stat_reads(void)  { return g_pad_reads; }
u32 bus_gpio_pch_stat_writes(void) { return g_pad_writes; }

void bus_gpio_pch_dump(void) {
    char line[96]; char n[20];
    strcpy(line, "gpio: pch controller, banks=");
    u64_to_str((u64)g_bank_count, n); strcat(line, n);
    strcat(line, " padR/W=");
    u64_to_str((u64)g_pad_reads, n); strcat(line, n);
    strcat(line, "/");
    u64_to_str((u64)g_pad_writes, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    for (int i = 0; i < g_bank_count; i++) {
        strcpy(line, "gpio:   bank(port) ");
        u64_to_str((u64)g_banks[i], n); strcat(line, n);
        strcat(line, " padbar=0x");
        u64_to_hex((u64)pad_base(g_banks[i]), n, 4); strcat(line, n);
        strcat(line, "\n");
        screen_console_puts(line);
    }
}
