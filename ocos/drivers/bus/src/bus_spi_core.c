/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/src/bus_spi_core.c
 * Purpose: SPI-flash registry and dispatch.
 */
#include "bus_spi.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "core_sync.h"

#define SPI_MAX_CTRL 4

typedef struct {
    int used;
    char name[SPI_NAME_MAX];
    bus_spi_ops_t ops;
    u32 cycles, errors;
} spi_ctrl_t;

static spi_ctrl_t g_ctrl[SPI_MAX_CTRL];
static spinlock_t g_lock;

int bus_spi_register(const char *name, const bus_spi_ops_t *ops) {
    if (!name || !name[0] || !ops || !ops->cycle) return SPI_ERR_ARG;

    spin_lock(&g_lock);
    int slot = -1;
    for (int i = 0; i < SPI_MAX_CTRL; i++) if (!g_ctrl[i].used) { slot = i; break; }
    if (slot < 0) { spin_unlock(&g_lock); return SPI_ERR_IO; }

    g_ctrl[slot].used = 1;
    g_ctrl[slot].ops = *ops;
    g_ctrl[slot].cycles = 0;
    g_ctrl[slot].errors = 0;
    usize n = 0;
    for (; name[n] && n < SPI_NAME_MAX - 1; n++) g_ctrl[slot].name[n] = name[n];
    g_ctrl[slot].name[n] = 0;
    spin_unlock(&g_lock);
    return slot;
}

/* Withdraw a controller. A probe that registers and then discovers the
 * hardware cannot actually work must be able to back out, or the bus
 * advertises a capability the machine does not have. */
int bus_spi_unregister(int ctrl) {
    if (ctrl < 0 || ctrl >= SPI_MAX_CTRL) return SPI_ERR_ARG;
    spin_lock(&g_lock);
    if (!g_ctrl[ctrl].used) { spin_unlock(&g_lock); return SPI_ERR_ARG; }
    memset(&g_ctrl[ctrl], 0, sizeof(g_ctrl[ctrl]));
    spin_unlock(&g_lock);
    return SPI_OK;
}

int bus_spi_count(void) {
    int n = 0;
    for (int i = 0; i < SPI_MAX_CTRL; i++) if (g_ctrl[i].used) n++;
    return n;
}

static spi_ctrl_t *lookup(int ctrl) {
    if (ctrl < 0 || ctrl >= SPI_MAX_CTRL) return NULL;
    return g_ctrl[ctrl].used ? &g_ctrl[ctrl] : NULL;
}

int bus_spi_cycle(int ctrl, spi_cycle_t cycle, u32 addr, u8 *buf, u32 len) {
    spi_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.cycle) return SPI_ERR_ARG;
    int rc = c->ops.cycle(c->ops.priv, cycle, addr, buf, len);
    c->cycles++;
    if (rc != SPI_OK) c->errors++;
    return rc;
}

int bus_spi_read(int ctrl, u32 addr, u8 *buf, u32 len) {
    return bus_spi_cycle(ctrl, SPI_CYCLE_READ, addr, buf, len);
}

int bus_spi_rdid(int ctrl, u8 id[3]) {
    if (!id) return SPI_ERR_ARG;
    /* RDID returns exactly three bytes: manufacturer, memory type,
     * capacity. Any other length is a hardware/library mismatch. */
    return bus_spi_cycle(ctrl, SPI_CYCLE_RDID, 0, id, 3);
}

int bus_spi_rdsr(int ctrl, u8 *status) {
    if (!status) return SPI_ERR_ARG;
    return bus_spi_cycle(ctrl, SPI_CYCLE_RDSR, 0, status, 1);
}

int bus_spi_region(int ctrl, int index, u32 *base, u32 *limit) {
    spi_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.region) return SPI_ERR_ARG;
    return c->ops.region(c->ops.priv, index, base, limit);
}

int bus_spi_has_descriptor(int ctrl) {
    spi_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.has_descriptor) return 0;
    return c->ops.has_descriptor(c->ops.priv);
}

const char *bus_spi_name(int ctrl) {
    spi_ctrl_t *c = lookup(ctrl);
    return c ? c->name : "";
}

void bus_spi_dump(void) {
    char line[96]; char n[20];
    for (int i = 0; i < SPI_MAX_CTRL; i++) {
        if (!g_ctrl[i].used) continue;
        strcpy(line, "  spi[");
        u64_to_str((u64)i, n); strcat(line, n);
        strcat(line, "] ");
        strcat(line, g_ctrl[i].name);
        strcat(line, " cycles=");
        u64_to_str((u64)g_ctrl[i].cycles, n); strcat(line, n);
        strcat(line, " errors=");
        u64_to_str((u64)g_ctrl[i].errors, n); strcat(line, n);
        strcat(line, "\n");
        screen_console_puts(line);
    }
}
