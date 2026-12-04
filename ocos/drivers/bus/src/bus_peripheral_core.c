/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-acpi-smbios-and-peripheral-buses
 * File: drivers/bus/src/bus_peripheral_core.c
 * Purpose: the peripheral-bus registry and dispatch - the single place
 *          that knows a controller exists.
 *
 * Design point (spec 4.4 "高度解耦"): controllers do not call each other
 * and drivers do not include controller headers. A controller registers
 * an ops table; a driver calls a generic entry with a handle. The
 * registry below is the only link, so adding a controller is one
 * registration call and adding a driver is one include.
 *
 * Every entry point validates its handle against the registered KIND, so
 * an I2C handle passed to an SMBus call is rejected rather than
 * misinterpreted (the two share a wire protocol but not their transfer
 * shapes, and silently accepting the wrong one is how bus layers get
 * subtly wrong).
 */
#include "bus_peripheral.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "core_sync.h"

/* ------------------------------------------------------------------ */
/* Registry                                                            */
/* ------------------------------------------------------------------ */

typedef struct {
    int      used;
    bus_kind_t kind;
    char     name[BUS_NAME_MAX];
    void    *priv;
    union {
        bus_i2c_ops_t  i2c;
        bus_smbus_ops_t smbus;
        bus_spi_ops_t  spi;
        bus_gpio_ops_t gpio;
        bus_uart_ops_t uart;
    } ops;
    u32 transfers;
    u32 errors;
} bus_ctrl_t;

/* One table per kind keeps handle lookup O(1) and makes "wrong kind"
 * checks trivial. Sized by the per-kind maximum. */
#define BUS_MAX_PER_KIND 4
static bus_ctrl_t g_i2c[BUS_MAX_PER_KIND];
static bus_ctrl_t g_smbus[BUS_MAX_PER_KIND];
static bus_ctrl_t g_spi[BUS_MAX_PER_KIND];
static bus_ctrl_t g_gpio[BUS_MAX_PER_KIND];
static bus_ctrl_t g_uart[BUS_MAX_PER_KIND];

static spinlock_t g_bus_lock;

static bus_ctrl_t *table_for(bus_kind_t kind) {
    switch (kind) {
    case BUS_KIND_I2C:   return g_i2c;
    case BUS_KIND_SMBUS: return g_smbus;
    case BUS_KIND_SPI:   return g_spi;
    case BUS_KIND_GPIO:  return g_gpio;
    case BUS_KIND_UART:  return g_uart;
    default: return NULL;
    }
}

/* Register one controller. Returns its handle (index within its kind) or
 * a negative bus_err_t. Handles are per-kind, and every entry point
 * checks the kind, so (I2C,0) and (SMBUS,0) are different buses. */
static int registry_add(bus_kind_t kind, const char *name, void *priv) {
    bus_ctrl_t *t = table_for(kind);
    if (!t) return BUS_ERR_ARG;
    if (!name || !name[0]) return BUS_ERR_ARG;

    spin_lock(&g_bus_lock);
    int slot = -1;
    for (int i = 0; i < BUS_MAX_PER_KIND; i++) {
        if (!t[i].used) { slot = i; break; }
    }
    if (slot < 0) { spin_unlock(&g_bus_lock); return BUS_ERR_BUSY; }

    t[slot].used = 1;
    t[slot].kind = kind;
    t[slot].priv = priv;
    usize n = 0;
    for (; name[n] && n < BUS_NAME_MAX - 1; n++) t[slot].name[n] = name[n];
    t[slot].name[n] = 0;
    t[slot].transfers = 0;
    t[slot].errors = 0;
    spin_unlock(&g_bus_lock);
    return slot;
}

static bus_ctrl_t *lookup(bus_kind_t kind, int id) {
    bus_ctrl_t *t = table_for(kind);
    if (!t || id < 0 || id >= BUS_MAX_PER_KIND) return NULL;
    if (!t[id].used) return NULL;
    return &t[id];
}

const char *bus_kind_name(bus_kind_t kind) {
    switch (kind) {
    case BUS_KIND_I2C:   return "i2c";
    case BUS_KIND_SMBUS: return "smbus";
    case BUS_KIND_SPI:   return "spi";
    case BUS_KIND_GPIO:  return "gpio";
    case BUS_KIND_UART:  return "uart";
    default: return "none";
    }
}

int bus_count_kind(bus_kind_t kind) {
    bus_ctrl_t *t = table_for(kind);
    if (!t) return 0;
    int n = 0;
    for (int i = 0; i < BUS_MAX_PER_KIND; i++) if (t[i].used) n++;
    return n;
}

int bus_enumerate(bus_handle_t *out, int cap) {
    if (!out || cap <= 0) return 0;
    int n = 0;
    static const bus_kind_t kinds[] = {
        BUS_KIND_I2C, BUS_KIND_SMBUS, BUS_KIND_SPI, BUS_KIND_GPIO, BUS_KIND_UART
    };
    for (u32 k = 0; k < sizeof(kinds)/sizeof(kinds[0]) && n < cap; k++) {
        bus_ctrl_t *t = table_for(kinds[k]);
        if (!t) continue;
        for (int i = 0; i < BUS_MAX_PER_KIND && n < cap; i++) {
            if (!t[i].used) continue;
            out[n].kind = kinds[k];
            out[n].id = i;
            for (int c = 0; c < BUS_NAME_MAX; c++) out[n].name[c] = t[i].name[c];
            out[n].priv = t[i].priv;
            n++;
        }
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* I2C                                                                */
/* ------------------------------------------------------------------ */

int bus_i2c_register(const char *name, const bus_i2c_ops_t *ops) {
    if (!ops || !ops->transfer) return BUS_ERR_ARG;
    int id = registry_add(BUS_KIND_I2C, name, ops->priv);
    if (id < 0) return id;
    g_i2c[id].ops.i2c = *ops;
    return id;
}

int bus_i2c_count(void) { return bus_count_kind(BUS_KIND_I2C); }

int bus_i2c_transfer(int ctrl, u16 addr, int ten_bit,
                     const u8 *wbuf, int wlen, u8 *rbuf, int rlen) {
    bus_ctrl_t *t = lookup(BUS_KIND_I2C, ctrl);
    if (!t || !t->ops.i2c.transfer) return BUS_ERR_ARG;
    if (addr > (ten_bit ? 0x3FFu : 0x7Fu)) return BUS_ERR_ARG;
    if ((wlen && !wbuf) || (rlen && !rbuf)) return BUS_ERR_ARG;

    /* UM10204: a zero-length write followed by a read is a valid
     * write/read with a repeated START - the controller decides how to
     * emit it. A fully empty transfer is an address probe. */
    int rc = t->ops.i2c.transfer(t->priv, addr, ten_bit, wbuf, wlen, rbuf, rlen);
    t->transfers++;
    /* See the SMBus note: a NACK from an empty address is a scan result,
     * not a fault. */
    if (rc != BUS_OK && rc != BUS_ERR_NACK) t->errors++;
    return rc;
}

int bus_i2c_probe(int ctrl, u16 addr) {
    /* An address-only transfer: START, address+WRITE, STOP. A device
     * that exists ACKs. */
    return bus_i2c_transfer(ctrl, addr, 0, NULL, 0, NULL, 0);
}

int bus_i2c_scan(int ctrl, u8 *found, int cap) {
    if (!found || cap <= 0) return 0;
    int n = 0;
    /* UM10204/SMBus 3.2 reserved ranges: 0x00-0x07 and 0x78-0x7F. */
    for (int a = 0x08; a <= 0x77 && n < cap; a++) {
        if (bus_i2c_probe(ctrl, (u16)a) == BUS_OK) found[n++] = (u8)a;
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* SMBus                                                              */
/* ------------------------------------------------------------------ */

int bus_smbus_register(const char *name, const bus_smbus_ops_t *ops) {
    if (!ops || !ops->xfer) return BUS_ERR_ARG;
    int id = registry_add(BUS_KIND_SMBUS, name, ops->priv);
    if (id < 0) return id;
    g_smbus[id].ops.smbus = *ops;
    return id;
}

int bus_smbus_count(void) { return bus_count_kind(BUS_KIND_SMBUS); }

int bus_smbus_transfer(int ctrl, const smbus_xfer_t *x) {
    bus_ctrl_t *t = lookup(BUS_KIND_SMBUS, ctrl);
    if (!t || !t->ops.smbus.xfer || !x) return BUS_ERR_ARG;
    if (x->addr > 0x7Fu) return BUS_ERR_ARG;
    /* SMBus 3.2 5.2: a block transfer carries at most 32 data bytes. */
    if ((x->proto == SMBUS_BLOCK_DATA || x->proto == SMBUS_BLOCK_PROCESS)
        && (x->len < 0 || x->len > 32)) return BUS_ERR_ARG;
    if (x->len && !x->data) return BUS_ERR_ARG;

    int rc = t->ops.smbus.xfer(t->priv, x);
    t->transfers++;
    /* A NACK is the device saying "not me" - the documented, expected
     * answer to an address probe on a bus where most addresses are empty.
     * Counting it as an error made a healthy bus report 104 errors per
     * scan (112 probe addresses, 8 devices), which would trip any health
     * check that watches this counter. Only real failures count. */
    if (rc != BUS_OK && rc != BUS_ERR_NACK) t->errors++;
    return rc;
}

int bus_smbus_quick(int ctrl, u8 addr) {
    smbus_xfer_t x; memset(&x, 0, sizeof(x));
    x.proto = SMBUS_QUICK; x.addr = addr;
    return bus_smbus_transfer(ctrl, &x);
}

int bus_smbus_read_byte(int ctrl, u8 addr, u8 *out) {
    if (!out) return BUS_ERR_ARG;
    smbus_xfer_t x; memset(&x, 0, sizeof(x));
    x.proto = SMBUS_BYTE; x.read = 1; x.addr = addr; x.data = out; x.len = 1;
    return bus_smbus_transfer(ctrl, &x);
}

int bus_smbus_write_byte(int ctrl, u8 addr, u8 value) {
    u8 d = value;
    smbus_xfer_t x; memset(&x, 0, sizeof(x));
    x.proto = SMBUS_BYTE; x.addr = addr; x.data = &d; x.len = 1;
    return bus_smbus_transfer(ctrl, &x);
}

int bus_smbus_read_byte_data(int ctrl, u8 addr, u8 cmd, u8 *out) {
    if (!out) return BUS_ERR_ARG;
    smbus_xfer_t x; memset(&x, 0, sizeof(x));
    x.proto = SMBUS_BYTE_DATA; x.read = 1; x.addr = addr;
    x.command = cmd; x.data = out; x.len = 1;
    return bus_smbus_transfer(ctrl, &x);
}

int bus_smbus_write_byte_data(int ctrl, u8 addr, u8 cmd, u8 value) {
    u8 d = value;
    smbus_xfer_t x; memset(&x, 0, sizeof(x));
    x.proto = SMBUS_BYTE_DATA; x.addr = addr; x.command = cmd;
    x.data = &d; x.len = 1;
    return bus_smbus_transfer(ctrl, &x);
}

int bus_smbus_read_word_data(int ctrl, u8 addr, u8 cmd, u16 *out) {
    if (!out) return BUS_ERR_ARG;
    u8 buf[2];
    smbus_xfer_t x; memset(&x, 0, sizeof(x));
    x.proto = SMBUS_WORD_DATA; x.read = 1; x.addr = addr;
    x.command = cmd; x.data = buf; x.len = 2;
    int rc = bus_smbus_transfer(ctrl, &x);
    if (rc == BUS_OK) {
        /* SMBus 3.2: word data is little-endian on the wire. */
        *out = (u16)(buf[0] | ((u16)buf[1] << 8));
    }
    return rc;
}

int bus_smbus_write_word_data(int ctrl, u8 addr, u8 cmd, u16 value) {
    u8 buf[2];
    buf[0] = (u8)(value & 0xFF);
    buf[1] = (u8)(value >> 8);
    smbus_xfer_t x; memset(&x, 0, sizeof(x));
    x.proto = SMBUS_WORD_DATA; x.addr = addr; x.command = cmd;
    x.data = buf; x.len = 2;
    return bus_smbus_transfer(ctrl, &x);
}

int bus_smbus_block_read(int ctrl, u8 addr, u8 cmd, u8 *buf, int cap, int *len) {
    if (!buf || cap <= 0) return BUS_ERR_ARG;
    smbus_xfer_t x; memset(&x, 0, sizeof(x));
    x.proto = SMBUS_BLOCK_DATA; x.read = 1; x.addr = addr;
    x.command = cmd; x.data = buf; x.len = cap;
    int rc = bus_smbus_transfer(ctrl, &x);
    if (rc == BUS_OK && len) *len = x.len;
    return rc;
}

int bus_smbus_block_write(int ctrl, u8 addr, u8 cmd, const u8 *buf, int len) {
    if (!buf || len < 0 || len > 32) return BUS_ERR_ARG;
    smbus_xfer_t x; memset(&x, 0, sizeof(x));
    x.proto = SMBUS_BLOCK_DATA; x.addr = addr; x.command = cmd;
    x.data = (u8*)buf; x.len = len;
    return bus_smbus_transfer(ctrl, &x);
}

int bus_smbus_scan(int ctrl, u8 *found, int cap) {
    if (!found || cap <= 0) return 0;
    int n = 0;
    /* SMBus 3.2 5.1: 0x08..0x77 are the assignable addresses. */
    for (int a = 0x08; a <= 0x77 && n < cap; a++) {
        if (bus_smbus_quick(ctrl, (u8)a) == BUS_OK) found[n++] = (u8)a;
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* SPI                                                                */
/* ------------------------------------------------------------------ */

int bus_spi_register(const char *name, const bus_spi_ops_t *ops) {
    if (!ops || !ops->transfer) return BUS_ERR_ARG;
    int id = registry_add(BUS_KIND_SPI, name, ops->priv);
    if (id < 0) return id;
    g_spi[id].ops.spi = *ops;
    return id;
}

int bus_spi_count(void) { return bus_count_kind(BUS_KIND_SPI); }

int bus_spi_transfer(int ctrl, int cs, const u8 *tx, u8 *rx, int len) {
    bus_ctrl_t *t = lookup(BUS_KIND_SPI, ctrl);
    if (!t || !t->ops.spi.transfer) return BUS_ERR_ARG;
    if (len < 0) return BUS_ERR_ARG;
    int rc = t->ops.spi.transfer(t->priv, cs, tx, rx, len);
    t->transfers++;
    if (rc != BUS_OK) t->errors++;
    return rc;
}

int bus_spi_configure(int ctrl, int cs, spi_mode_t mode, u32 hz) {
    bus_ctrl_t *t = lookup(BUS_KIND_SPI, ctrl);
    if (!t || !t->ops.spi.set_mode) return BUS_ERR_UNSUPPORTED;
    return t->ops.spi.set_mode(t->priv, cs, mode, hz);
}

/* ------------------------------------------------------------------ */
/* GPIO                                                               */
/* ------------------------------------------------------------------ */

int bus_gpio_register(const char *name, const bus_gpio_ops_t *ops) {
    if (!ops || !ops->set || !ops->get) return BUS_ERR_ARG;
    int id = registry_add(BUS_KIND_GPIO, name, ops->priv);
    if (id < 0) return id;
    g_gpio[id].ops.gpio = *ops;
    return id;
}

int bus_gpio_count(void) { return bus_count_kind(BUS_KIND_GPIO); }

int bus_gpio_set_dir(int ctrl, int bank, int pin, gpio_dir_t dir) {
    bus_ctrl_t *t = lookup(BUS_KIND_GPIO, ctrl);
    if (!t || !t->ops.gpio.set_dir) return BUS_ERR_UNSUPPORTED;
    int rc = t->ops.gpio.set_dir(t->priv, bank, pin, dir);
    if (rc != BUS_OK) t->errors++;
    return rc;
}

int bus_gpio_set(int ctrl, int bank, int pin, int value) {
    bus_ctrl_t *t = lookup(BUS_KIND_GPIO, ctrl);
    if (!t || !t->ops.gpio.set) return BUS_ERR_ARG;
    int rc = t->ops.gpio.set(t->priv, bank, pin, value);
    t->transfers++;
    if (rc != BUS_OK) t->errors++;
    return rc;
}

int bus_gpio_get(int ctrl, int bank, int pin) {
    bus_ctrl_t *t = lookup(BUS_KIND_GPIO, ctrl);
    if (!t || !t->ops.gpio.get) return BUS_ERR_ARG;
    int rc = t->ops.gpio.get(t->priv, bank, pin);
    t->transfers++;
    if (rc < 0) t->errors++;
    return rc;
}

int bus_gpio_set_pull(int ctrl, int bank, int pin, gpio_pull_t pull) {
    bus_ctrl_t *t = lookup(BUS_KIND_GPIO, ctrl);
    if (!t || !t->ops.gpio.set_pull) return BUS_ERR_UNSUPPORTED;
    return t->ops.gpio.set_pull(t->priv, bank, pin, pull);
}

int bus_gpio_output(int ctrl, int bank, int pin, int value) {
    int rc = bus_gpio_set_dir(ctrl, bank, pin, GPIO_DIR_OUT);
    if (rc != BUS_OK) return rc;
    return bus_gpio_set(ctrl, bank, pin, value);
}

/* ------------------------------------------------------------------ */
/* UART                                                               */
/* ------------------------------------------------------------------ */

int bus_uart_register(const char *name, const bus_uart_ops_t *ops) {
    if (!ops || !ops->putc) return BUS_ERR_ARG;
    int id = registry_add(BUS_KIND_UART, name, ops->priv);
    if (id < 0) return id;
    g_uart[id].ops.uart = *ops;
    return id;
}

int bus_uart_count(void) { return bus_count_kind(BUS_KIND_UART); }

int bus_uart_configure(int ctrl, const uart_config_t *cfg) {
    bus_ctrl_t *t = lookup(BUS_KIND_UART, ctrl);
    if (!t || !t->ops.uart.configure) return BUS_ERR_UNSUPPORTED;
    if (!cfg) return BUS_ERR_ARG;
    if (cfg->data_bits < 5 || cfg->data_bits > 8) return BUS_ERR_ARG;
    if (cfg->stop_bits < 1 || cfg->stop_bits > 2) return BUS_ERR_ARG;
    return t->ops.uart.configure(t->priv, cfg);
}

int bus_uart_putc(int ctrl, u8 c) {
    bus_ctrl_t *t = lookup(BUS_KIND_UART, ctrl);
    if (!t || !t->ops.uart.putc) return BUS_ERR_ARG;
    int rc = t->ops.uart.putc(t->priv, c);
    t->transfers++;
    if (rc != BUS_OK) t->errors++;
    return rc;
}

int bus_uart_getc(int ctrl, u8 *out) {
    bus_ctrl_t *t = lookup(BUS_KIND_UART, ctrl);
    if (!t || !t->ops.uart.getc || !out) return BUS_ERR_ARG;
    int rc = t->ops.uart.getc(t->priv, out);
    t->transfers++;
    if (rc != BUS_OK) t->errors++;
    return rc;
}

int bus_uart_write(int ctrl, const u8 *buf, int len) {
    if (!buf || len < 0) return BUS_ERR_ARG;
    for (int i = 0; i < len; i++) {
        int rc = bus_uart_putc(ctrl, buf[i]);
        if (rc != BUS_OK) return rc;
    }
    return BUS_OK;
}

int bus_uart_poll(int ctrl) {
    bus_ctrl_t *t = lookup(BUS_KIND_UART, ctrl);
    if (!t || !t->ops.uart.poll) return 0;
    return t->ops.uart.poll(t->priv);
}

/* ------------------------------------------------------------------ */
/* Diagnostics                                                        */
/* ------------------------------------------------------------------ */

void bus_peripheral_dump(void) {
    char line[96]; char n[20];
    static const bus_kind_t kinds[] = {
        BUS_KIND_I2C, BUS_KIND_SMBUS, BUS_KIND_SPI, BUS_KIND_GPIO, BUS_KIND_UART
    };

    strcpy(line, "peripheral buses:");
    for (u32 k = 0; k < sizeof(kinds)/sizeof(kinds[0]); k++) {
        strcat(line, " ");
        strcat(line, bus_kind_name(kinds[k]));
        strcat(line, "=");
        u64_to_str((u64)bus_count_kind(kinds[k]), n);
        strcat(line, n);
    }
    strcat(line, "\n");
    screen_console_puts(line);

    for (u32 k = 0; k < sizeof(kinds)/sizeof(kinds[0]); k++) {
        bus_ctrl_t *t = table_for(kinds[k]);
        if (!t) continue;
        for (int i = 0; i < BUS_MAX_PER_KIND; i++) {
            if (!t[i].used) continue;
            strcpy(line, "  ");
            strcat(line, bus_kind_name(kinds[k]));
            strcat(line, "[");
            u64_to_str((u64)i, n); strcat(line, n);
            strcat(line, "] ");
            strcat(line, t[i].name);
            strcat(line, " transfers=");
            u64_to_str((u64)t[i].transfers, n); strcat(line, n);
            strcat(line, " errors=");
            u64_to_str((u64)t[i].errors, n); strcat(line, n);
            strcat(line, "\n");
            screen_console_puts(line);
        }
    }
}
