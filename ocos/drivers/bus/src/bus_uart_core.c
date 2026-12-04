/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/src/bus_uart_core.c
 * Purpose: UART registry and dispatch.
 */
#include "bus_uart.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "core_sync.h"

#define UART_MAX_CTRL 4

typedef struct {
    int used;
    char name[UART_NAME_MAX];
    bus_uart_ops_t ops;
    u32 tx, rx, errors;
} uart_ctrl_t;

static uart_ctrl_t g_ctrl[UART_MAX_CTRL];
static spinlock_t g_lock;

int bus_uart_register(const char *name, const bus_uart_ops_t *ops) {
    if (!name || !name[0] || !ops || !ops->putc) return UART_ERR_ARG;

    spin_lock(&g_lock);
    int slot = -1;
    for (int i = 0; i < UART_MAX_CTRL; i++) if (!g_ctrl[i].used) { slot = i; break; }
    if (slot < 0) { spin_unlock(&g_lock); return UART_ERR_IO; }

    g_ctrl[slot].used = 1;
    g_ctrl[slot].ops = *ops;
    g_ctrl[slot].tx = g_ctrl[slot].rx = g_ctrl[slot].errors = 0;
    usize n = 0;
    for (; name[n] && n < UART_NAME_MAX - 1; n++) g_ctrl[slot].name[n] = name[n];
    g_ctrl[slot].name[n] = 0;
    spin_unlock(&g_lock);
    return slot;
}

int bus_uart_unregister(int ctrl) {
    if (ctrl < 0 || ctrl >= UART_MAX_CTRL) return UART_ERR_ARG;
    spin_lock(&g_lock);
    if (!g_ctrl[ctrl].used) { spin_unlock(&g_lock); return UART_ERR_ARG; }
    memset(&g_ctrl[ctrl], 0, sizeof(g_ctrl[ctrl]));
    spin_unlock(&g_lock);
    return UART_OK;
}

int bus_uart_count(void) {
    int n = 0;
    for (int i = 0; i < UART_MAX_CTRL; i++) if (g_ctrl[i].used) n++;
    return n;
}

static uart_ctrl_t *lookup(int ctrl) {
    if (ctrl < 0 || ctrl >= UART_MAX_CTRL) return NULL;
    return g_ctrl[ctrl].used ? &g_ctrl[ctrl] : NULL;
}

int bus_uart_configure(int ctrl, const uart_config_t *cfg) {
    uart_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.configure || !cfg) return UART_ERR_ARG;
    if (cfg->data_bits < 5 || cfg->data_bits > 8) return UART_ERR_ARG;
    int rc = c->ops.configure(c->ops.priv, cfg);
    if (rc != UART_OK) c->errors++;
    return rc;
}

int bus_uart_putc(int ctrl, u8 ch) {
    uart_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.putc) return UART_ERR_ARG;
    int rc = c->ops.putc(c->ops.priv, ch);
    if (rc == UART_OK) c->tx++; else c->errors++;
    return rc;
}

int bus_uart_getc(int ctrl, u8 *out) {
    uart_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.getc || !out) return UART_ERR_ARG;
    int rc = c->ops.getc(c->ops.priv, out);
    if (rc == UART_OK) c->rx++;
    return rc;
}

int bus_uart_write(int ctrl, const u8 *buf, int len) {
    if (!buf || len < 0) return UART_ERR_ARG;
    for (int i = 0; i < len; i++) {
        int rc = bus_uart_putc(ctrl, buf[i]);
        if (rc != UART_OK) return rc;
    }
    return UART_OK;
}

int bus_uart_status(int ctrl, uart_status_t *out) {
    uart_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.status || !out) return UART_ERR_ARG;
    return c->ops.status(c->ops.priv, out);
}

int bus_uart_set_irq(int ctrl, int rx, int tx) {
    uart_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.set_irq) return UART_ERR_UNSUPPORTED;
    return c->ops.set_irq(c->ops.priv, rx, tx);
}

int bus_uart_iir(int ctrl) {
    uart_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.iir) return -1;
    return c->ops.iir(c->ops.priv);
}

u32 bus_uart_clock(int ctrl) {
    uart_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.clock) return 0;
    return c->ops.clock(c->ops.priv);
}

const char *bus_uart_name(int ctrl) {
    uart_ctrl_t *c = lookup(ctrl);
    return c ? c->name : "";
}

void bus_uart_dump(void) {
    char line[96]; char n[20];
    for (int i = 0; i < UART_MAX_CTRL; i++) {
        if (!g_ctrl[i].used) continue;
        strcpy(line, "  uart[");
        u64_to_str((u64)i, n); strcat(line, n);
        strcat(line, "] ");
        strcat(line, g_ctrl[i].name);
        strcat(line, " tx=");
        u64_to_str((u64)g_ctrl[i].tx, n); strcat(line, n);
        strcat(line, " rx=");
        u64_to_str((u64)g_ctrl[i].rx, n); strcat(line, n);
        strcat(line, " errors=");
        u64_to_str((u64)g_ctrl[i].errors, n); strcat(line, n);
        strcat(line, "\n");
        screen_console_puts(line);
    }
}
