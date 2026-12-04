/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/interface/bus_gpio.h
 * Purpose: GPIO controller contract (direction, pull, level).
 *
 * WHY A SEPARATE HEADER
 *   A GPIO controller is not a data bus. An I2C or SMBus transfer moves a
 *   byte stream between two parties on a shared wire; a GPIO operation
 *   changes the electrical configuration of ONE pin. Cramming both into
 *   one interface forced every controller to implement operations it has
 *   no concept of, and forced drivers to depend on pins they never touch.
 *   The two now live apart: bus_peripheral.h keeps I2C/SMBus, this header
 *   owns pins.
 *
 * The implementation targets the Intel PCH GPIO controller, whose pads
 * live in P2SB-reached private config space (see bus_p2sb.h). Nothing in
 * THIS header knows that - a controller on a different chipset implements
 * the same ops against its own registers.
 *
 * Register facts: docs/manuals/wp-09b-peripheral-controllers-register-reference.md
 */
#ifndef OC_BUS_GPIO_H
#define OC_BUS_GPIO_H

#include "types.h"

#define GPIO_NAME_MAX 32

/* Result codes shared with the rest of the bus layer (same numeric
 * contract so a caller can test for err == BUS_OK regardless of which bus
 * answered). */
#define GPIO_OK              0
#define GPIO_ERR_ARG        (-1)
#define GPIO_ERR_UNSUPPORTED (-5)
#define GPIO_ERR_IO         (-6)

typedef enum {
    GPIO_DIR_IN  = 0,
    GPIO_DIR_OUT = 1,
} gpio_dir_t;

/* Pull configuration. The controller maps these onto whatever resistance
 * steps it has; a controller that cannot express a request returns
 * GPIO_ERR_UNSUPPORTED rather than silently substituting a different one. */
typedef enum {
    GPIO_PULL_NONE = 0,
    GPIO_PULL_UP,
    GPIO_PULL_DOWN,
} gpio_pull_t;

/* Controller operations. `priv` is the controller's own state.
 *
 * Addressing is (bank, pin): `bank` selects a register group and `pin`
 * indexes inside it. The PCH controller uses the port id as the bank, so
 * a pad is named exactly the way the datasheet names it. */
typedef struct {
    void *priv;

    /* Configure a pin as input or output. On success the pin is ready to
     * use; the direction change must not glitch an output that is already
     * driving (the PCH requires the value be set before the pad is
     * enabled, which the controller handles). */
    int (*set_dir)(void *priv, int bank, int pin, gpio_dir_t dir);

    /* Drive an output. Returns GPIO_OK even if the pin is an input (the
     * value is latched for when it becomes an output) - a driver that
     * wants strictness checks the direction itself. */
    int (*set)(void *priv, int bank, int pin, int value);

    /* Read the pin level: 1, 0, or a negative error. */
    int (*get)(void *priv, int bank, int pin);

    /* Configure the internal pull resistor. */
    int (*set_pull)(void *priv, int bank, int pin, gpio_pull_t pull);

    /* Number of pins in a bank (0 when the bank does not exist). */
    int (*bank_size)(void *priv, int bank);
} bus_gpio_ops_t;

/* ------------------------------------------------------------------ */
/* Controller registration                                             */
/* ------------------------------------------------------------------ */
int bus_gpio_register(const char *name, const bus_gpio_ops_t *ops);
int bus_gpio_count(void);
/* Withdraw a registration (a probe that discovers the part is not usable
 * after all must not leave a false capability advertised). */
int bus_gpio_unregister(int ctrl);

/* ------------------------------------------------------------------ */
/* Driver API - these are what a driver calls. They validate the handle
 * against the registered kind and dispatch to the controller's ops.      */
/* ------------------------------------------------------------------ */
int bus_gpio_set_dir(int ctrl, int bank, int pin, gpio_dir_t dir);
int bus_gpio_set(int ctrl, int bank, int pin, int value);
int bus_gpio_get(int ctrl, int bank, int pin);              /* 0/1 or <0  */
int bus_gpio_set_pull(int ctrl, int bank, int pin, gpio_pull_t pull);
int bus_gpio_bank_size(int ctrl, int bank);

/* Convenience: set direction to output then drive a level. */
int bus_gpio_output(int ctrl, int bank, int pin, int value);

/* Diagnostics. */
const char *bus_gpio_name(int ctrl);
void bus_gpio_dump(void);

/* ------------------------------------------------------------------ */
/* The Intel PCH GPIO controller (bus_gpio_pch.c).                     */
/* ------------------------------------------------------------------ */
/* Probe and register the controller. Requires p2sb_init() to have run:
 * the pads live in P2SB-reached private config space. Returns GPIO_OK or
 * GPIO_ERR_UNSUPPORTED when no PCH GPIO is present. */
int bus_gpio_pch_init(void);
void bus_gpio_pch_dump(void);
int bus_gpio_pch_banks(void);
/* The port id of bank `idx`, so a caller can address a pad the way the
 * datasheet names it. */
int bus_gpio_pch_bank_handle(int idx);
u32 bus_gpio_pch_stat_reads(void);
u32 bus_gpio_pch_stat_writes(void);

#endif /* OC_BUS_GPIO_H */
