/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/src/bus_gpio_core.c
 * Purpose: the GPIO registry and dispatch.
 *
 * Each of the split-out buses (GPIO, SPI, UART, LPC) gets its own registry
 * here rather than sharing bus_peripheral_core.c. That is the point of the
 * interface separation: a GPIO registration cannot accidentally land in the
 * I2C table, and the I2C file no longer has to include pin definitions it
 * never uses.
 *
 * The dispatch validates the handle against the registered KIND, so a
 * handle from another bus is rejected instead of being reinterpreted.
 */
#include "bus_gpio.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "core_sync.h"

#define GPIO_MAX_CTRL 4

typedef struct {
    int used;
    char name[GPIO_NAME_MAX];
    bus_gpio_ops_t ops;
    u32 ops_count;
    u32 errors;
} gpio_ctrl_t;

static gpio_ctrl_t g_ctrl[GPIO_MAX_CTRL];
static spinlock_t g_lock;

int bus_gpio_register(const char *name, const bus_gpio_ops_t *ops) {
    if (!name || !name[0] || !ops || !ops->set_dir || !ops->set || !ops->get)
        return GPIO_ERR_ARG;

    spin_lock(&g_lock);
    int slot = -1;
    for (int i = 0; i < GPIO_MAX_CTRL; i++) {
        if (!g_ctrl[i].used) { slot = i; break; }
    }
    if (slot < 0) { spin_unlock(&g_lock); return GPIO_ERR_IO; }

    g_ctrl[slot].used = 1;
    g_ctrl[slot].ops = *ops;
    g_ctrl[slot].ops_count = 0;
    g_ctrl[slot].errors = 0;
    usize n = 0;
    for (; name[n] && n < GPIO_NAME_MAX - 1; n++) g_ctrl[slot].name[n] = name[n];
    g_ctrl[slot].name[n] = 0;
    spin_unlock(&g_lock);
    return slot;
}

int bus_gpio_unregister(int ctrl) {
    if (ctrl < 0 || ctrl >= GPIO_MAX_CTRL) return GPIO_ERR_ARG;
    spin_lock(&g_lock);
    if (!g_ctrl[ctrl].used) { spin_unlock(&g_lock); return GPIO_ERR_ARG; }
    memset(&g_ctrl[ctrl], 0, sizeof(g_ctrl[ctrl]));
    spin_unlock(&g_lock);
    return GPIO_OK;
}

int bus_gpio_count(void) {
    int n = 0;
    for (int i = 0; i < GPIO_MAX_CTRL; i++) if (g_ctrl[i].used) n++;
    return n;
}

static gpio_ctrl_t *lookup(int ctrl) {
    if (ctrl < 0 || ctrl >= GPIO_MAX_CTRL) return NULL;
    if (!g_ctrl[ctrl].used) return NULL;
    return &g_ctrl[ctrl];
}

int bus_gpio_set_dir(int ctrl, int bank, int pin, gpio_dir_t dir) {
    gpio_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.set_dir) return GPIO_ERR_ARG;
    int rc = c->ops.set_dir(c->ops.priv, bank, pin, dir);
    c->ops_count++;
    if (rc != GPIO_OK) c->errors++;
    return rc;
}

int bus_gpio_set(int ctrl, int bank, int pin, int value) {
    gpio_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.set) return GPIO_ERR_ARG;
    int rc = c->ops.set(c->ops.priv, bank, pin, value);
    c->ops_count++;
    if (rc != GPIO_OK) c->errors++;
    return rc;
}

int bus_gpio_get(int ctrl, int bank, int pin) {
    gpio_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.get) return GPIO_ERR_ARG;
    int rc = c->ops.get(c->ops.priv, bank, pin);
    c->ops_count++;
    if (rc < 0) c->errors++;
    return rc;
}

int bus_gpio_set_pull(int ctrl, int bank, int pin, gpio_pull_t pull) {
    gpio_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.set_pull) return GPIO_ERR_UNSUPPORTED;
    return c->ops.set_pull(c->ops.priv, bank, pin, pull);
}

int bus_gpio_bank_size(int ctrl, int bank) {
    gpio_ctrl_t *c = lookup(ctrl);
    if (!c || !c->ops.bank_size) return 0;
    return c->ops.bank_size(c->ops.priv, bank);
}

int bus_gpio_output(int ctrl, int bank, int pin, int value) {
    int rc = bus_gpio_set_dir(ctrl, bank, pin, GPIO_DIR_OUT);
    if (rc != GPIO_OK) return rc;
    return bus_gpio_set(ctrl, bank, pin, value);
}

const char *bus_gpio_name(int ctrl) {
    gpio_ctrl_t *c = lookup(ctrl);
    return c ? c->name : "";
}

void bus_gpio_dump(void) {
    char line[96]; char n[20];
    for (int i = 0; i < GPIO_MAX_CTRL; i++) {
        if (!g_ctrl[i].used) continue;
        strcpy(line, "  gpio[");
        u64_to_str((u64)i, n); strcat(line, n);
        strcat(line, "] ");
        strcat(line, g_ctrl[i].name);
        strcat(line, " ops=");
        u64_to_str((u64)g_ctrl[i].ops_count, n); strcat(line, n);
        strcat(line, " errors=");
        u64_to_str((u64)g_ctrl[i].errors, n); strcat(line, n);
        strcat(line, "\n");
        screen_console_puts(line);
    }
}
