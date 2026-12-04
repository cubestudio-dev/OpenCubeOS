/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/src/bus_lpc_core.c
 * Purpose: LPC registry and dispatch.
 */
#include "bus_lpc.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "core_sync.h"

#define LPC_MAX_CTRL 4

typedef struct {
    int used;
    char name[LPC_NAME_MAX];
    bus_lpc_ops_t ops;
    u32 io_cycles, errors;
} lpc_ctrl_t;

static lpc_ctrl_t g_ctrl[LPC_MAX_CTRL];
static spinlock_t g_lock;

int bus_lpc_register(const char *name, const bus_lpc_ops_t *ops) {
    if (!name || !name[0] || !ops) return LPC_ERR_ARG;
    /* A controller must offer at least the Super I/O access path or raw
     * I/O; one that offers neither cannot be used by anyone. */
    if (!ops->sio_read && !ops->io_read8) return LPC_ERR_ARG;

    spin_lock(&g_lock);
    int slot = -1;
    for (int i = 0; i < LPC_MAX_CTRL; i++) if (!g_ctrl[i].used) { slot = i; break; }
    if (slot < 0) { spin_unlock(&g_lock); return LPC_ERR_IO; }

    g_ctrl[slot].used = 1;
    g_ctrl[slot].ops = *ops;
    g_ctrl[slot].io_cycles = 0;
    g_ctrl[slot].errors = 0;
    usize n = 0;
    for (; name[n] && n < LPC_NAME_MAX - 1; n++) g_ctrl[slot].name[n] = name[n];
    g_ctrl[slot].name[n] = 0;
    spin_unlock(&g_lock);
    return slot;
}

int bus_lpc_unregister(int ctrl) {
    if (ctrl < 0 || ctrl >= LPC_MAX_CTRL) return LPC_ERR_ARG;
    spin_lock(&g_lock);
    if (!g_ctrl[ctrl].used) { spin_unlock(&g_lock); return LPC_ERR_ARG; }
    memset(&g_ctrl[ctrl], 0, sizeof(g_ctrl[ctrl]));
    spin_unlock(&g_lock);
    return LPC_OK;
}

int bus_lpc_count(void) {
    int n = 0;
    for (int i = 0; i < LPC_MAX_CTRL; i++) if (g_ctrl[i].used) n++;
    return n;
}

static lpc_ctrl_t *lookup(int ctrl) {
    if (ctrl < 0 || ctrl >= LPC_MAX_CTRL) return NULL;
    return g_ctrl[ctrl].used ? &g_ctrl[ctrl] : NULL;
}

int bus_lpc_sio_enter(int ctrl, u16 index_port) {
    lpc_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.sio_enter) return LPC_ERR_UNSUPPORTED;
    return c->ops.sio_enter(c->ops.priv, index_port);
}

int bus_lpc_sio_exit(int ctrl, u16 index_port) {
    lpc_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.sio_exit) return LPC_ERR_UNSUPPORTED;
    return c->ops.sio_exit(c->ops.priv, index_port);
}

int bus_lpc_sio_read(int ctrl, u16 index_port, u8 reg, u8 *out) {
    lpc_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.sio_read || !out) return LPC_ERR_ARG;
    int rc = c->ops.sio_read(c->ops.priv, index_port, reg, out);
    c->io_cycles++;
    if (rc != LPC_OK) c->errors++;
    return rc;
}

int bus_lpc_sio_write(int ctrl, u16 index_port, u8 reg, u8 value) {
    lpc_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.sio_write) return LPC_ERR_ARG;
    int rc = c->ops.sio_write(c->ops.priv, index_port, reg, value);
    c->io_cycles++;
    if (rc != LPC_OK) c->errors++;
    return rc;
}

int bus_lpc_sio_identify(int ctrl, u16 index_port, u16 *chip_id, u8 *rev) {
    lpc_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.sio_read) return LPC_ERR_ARG;

    if (c->ops.sio_enter) (void)c->ops.sio_enter(c->ops.priv, index_port);
    u8 hi = 0xFF, lo = 0xFF, rv = 0xFF;
    (void)c->ops.sio_read(c->ops.priv, index_port, LPC_SIO_REG_CHIPID, &hi);
    (void)c->ops.sio_read(c->ops.priv, index_port, LPC_SIO_REG_CHIPID, &lo);
    (void)c->ops.sio_read(c->ops.priv, index_port, LPC_SIO_REG_CHIPREV, &rv);
    if (c->ops.sio_exit) (void)c->ops.sio_exit(c->ops.priv, index_port);

    /* 0xFF on both bytes means the bus floated: nothing answered, which is
     * a timeout rather than a chip with a strange ID. */
    if (hi == 0xFF && lo == 0xFF) {
        c->errors++;
        return LPC_ERR_TIMEOUT;
    }
    if (chip_id) *chip_id = (u16)(((u16)hi << 8) | lo);
    if (rev) *rev = rv;
    return LPC_OK;
}

int bus_lpc_io_read8(int ctrl, u16 port, u8 *out) {
    lpc_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.io_read8 || !out) return LPC_ERR_ARG;
    int rc = c->ops.io_read8(c->ops.priv, port, out);
    c->io_cycles++;
    if (rc != LPC_OK) c->errors++;
    return rc;
}

int bus_lpc_io_write8(int ctrl, u16 port, u8 value) {
    lpc_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.io_write8) return LPC_ERR_ARG;
    int rc = c->ops.io_write8(c->ops.priv, port, value);
    c->io_cycles++;
    if (rc != LPC_OK) c->errors++;
    return rc;
}

u64 bus_lpc_rcba(int ctrl) {
    lpc_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.rcba) return 0;
    return c->ops.rcba(c->ops.priv);
}

const char *bus_lpc_name(int ctrl) {
    lpc_ctrl_t *c = lookup(ctrl);
    return c ? c->name : "";
}

void bus_lpc_dump(void) {
    char line[96]; char n[20];
    for (int i = 0; i < LPC_MAX_CTRL; i++) {
        if (!g_ctrl[i].used) continue;
        strcpy(line, "  lpc[");
        u64_to_str((u64)i, n); strcat(line, n);
        strcat(line, "] ");
        strcat(line, g_ctrl[i].name);
        strcat(line, " io=");
        u64_to_str((u64)g_ctrl[i].io_cycles, n); strcat(line, n);
        strcat(line, " errors=");
        u64_to_str((u64)g_ctrl[i].errors, n); strcat(line, n);
        strcat(line, "\n");
        screen_console_puts(line);
    }
}
