/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-acpi-smbios-and-peripheral-buses
 * File: drivers/bus/interface/bus_peripheral.h
 * Purpose: THE low-speed peripheral bus contract - I2C, SMBus, SPI,
 *          GPIO and UART behind one mechanism-neutral API.
 *
 * WHY A SEPARATE HEADER FROM THE CONTROLLER HEADERS: before this file,
 * each bus lived in its own drv_bus_<x>.h with the controller's own
 * shapes leaking into the call sites. A driver that wanted "read a
 * register over whichever bus this device sits on" had to know three
 * different header sets. The interface here is the only thing a device
 * driver includes; the controller implementations (PIIX4/i801 SMBus,
 * ICH GPIO, DesignWare I2C, ...) live in src/ and register themselves
 * through the ops tables below. That is the decoupling the work package
 * asks for: adding a controller must not touch a single driver.
 *
 * SPECIFICATION BASIS:
 *   I2C     - NXP I2C-bus Specification (UM10204): START/STOP, 7-bit and
 *             10-bit addressing, repeated START, ACK/NACK.
 *   SMBus   - System Management Bus Specification 3.2: the 11 protocol
 *             types (Quick, Byte, Byte Data, Word Data, Block, Process
 *             Call, Block Process Call), PEC, and the reserved address
 *             map (0x00-0x07, 0x78-0x7F).
 *   SPI     - no single vendor spec; the mode model below (CPOL/CPHA ->
 *             modes 0..3) is the de-facto standard every controller
 *             implements.
 *   GPIO    - controller-defined banks/pins; the interface models them as
 *             (bank, pin) pairs with the four standard directions plus
 *             pull configuration.
 *   UART    - 16550-compatible register model for the programming
 *             interface (baud divisor, 5..8 data bits, parity, stop bits);
 *             the controller may be any UART, only the configuration
 *             vocabulary is shared.
 *
 * CONCURRENCY: every transfer entry is callable from task context. The
 * controller ops own any locking they need; a bus must not be driven
 * concurrently from an IRQ handler and a task (the SMBus protocol is a
 * state machine over a single hardware register set - serialising it is
 * the controller's job, and the PIIX4 controller in src/ does it with a
 * spinlock).
 */
#ifndef OC_BUS_PERIPHERAL_H
#define OC_BUS_PERIPHERAL_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Common                                                             */
/* ------------------------------------------------------------------ */

#define BUS_MAX_CONTROLLERS   8
#define BUS_NAME_MAX         24

typedef enum {
    BUS_OK            = 0,
    BUS_ERR_ARG       = -1,   /* bad argument                        */
    BUS_ERR_NACK      = -2,   /* device did not acknowledge          */
    BUS_ERR_TIMEOUT   = -3,   /* controller did not finish           */
    BUS_ERR_BUSY      = -4,   /* bus busy / arbitration lost         */
    BUS_ERR_UNSUPPORTED = -5, /* controller cannot do this protocol  */
    BUS_ERR_IO        = -6,   /* hardware reported an error          */
} bus_err_t;

/* Which kind of controller a handle refers to. */
typedef enum {
    BUS_KIND_NONE = 0,
    BUS_KIND_I2C,
    BUS_KIND_SMBUS,
    BUS_KIND_SPI,
    BUS_KIND_GPIO,
    BUS_KIND_UART,
} bus_kind_t;

/* A registered controller. `id` is the handle every call takes; it is
 * assigned at registration and is stable for the life of the system. */
typedef struct {
    bus_kind_t kind;
    int        id;
    char       name[BUS_NAME_MAX];
    void      *priv;          /* controller-private state               */
} bus_handle_t;

/* Enumerate every registered controller. Returns the count (<= cap). */
int bus_enumerate(bus_handle_t *out, int cap);
/* How many controllers of one kind are registered. */
int bus_count_kind(bus_kind_t kind);
/* Name of a kind ("i2c", "smbus", ...) for logs. */
const char *bus_kind_name(bus_kind_t kind);

/* ------------------------------------------------------------------ */
/* I2C (UM10204)                                                      */
/* ------------------------------------------------------------------ */

/* One controller's I2C operations. A controller fills this in and calls
 * bus_i2c_register(). */
typedef struct {
    /* Issue one transfer. `addr` is the 7- or 10-bit device address
     * (10-bit when ten_bit is non-zero, in which case the controller
     * emits the 11110xx prefix). `wbuf/wlen` is written first, then a
     * repeated START, then `rlen` bytes are read into `rbuf`. A zero
     * length on both sides is a valid "probe" (address-only) transfer. */
    int (*transfer)(void *priv, u16 addr, int ten_bit,
                    const u8 *wbuf, int wlen, u8 *rbuf, int rlen);
    /* SCL frequency in Hz (0 = controller default). Advisory. */
    int (*set_speed)(void *priv, u32 hz);
    void *priv;
} bus_i2c_ops_t;

int bus_i2c_register(const char *name, const bus_i2c_ops_t *ops);
int bus_i2c_count(void);
int bus_i2c_transfer(int ctrl, u16 addr, int ten_bit,
                     const u8 *wbuf, int wlen, u8 *rbuf, int rlen);
/* Probe: an address-only transfer. Returns BUS_OK when the device ACKs. */
int bus_i2c_probe(int ctrl, u16 addr);
/* Scan the standard 7-bit range, filling `found` with acknowledged
 * addresses. Returns how many were found. Reserved addresses
 * (0x00-0x07, 0x78-0x7F) are skipped per UM10204/SMBus 3.2. */
int bus_i2c_scan(int ctrl, u8 *found, int cap);

/* ------------------------------------------------------------------ */
/* SMBus (Spec 3.2)                                                   */
/* ------------------------------------------------------------------ */

/* The protocol types (SMBus 3.2 ch.5). */
typedef enum {
    SMBUS_QUICK        = 0,
    SMBUS_BYTE         = 1,
    SMBUS_BYTE_DATA    = 2,
    SMBUS_WORD_DATA    = 3,
    SMBUS_PROCESS_CALL = 4,
    SMBUS_BLOCK_DATA   = 5,
    SMBUS_I2C_BLOCK    = 6,
    SMBUS_BLOCK_PROCESS = 7,
} smbus_proto_t;

typedef struct {
    int  proto;              /* smbus_proto_t                        */
    int  read;               /* 1 = read from device, 0 = write      */
    u8   addr;               /* 7-bit slave address                  */
    u8   command;            /* command/register byte (0xFF = none)  */
    u8  *data;               /* payload (in or out)                  */
    int  len;                /* payload length; block max is 32      */
    int  pec;                /* 1 = require/verify PEC               */
} smbus_xfer_t;

typedef struct {
    int (*xfer)(void *priv, const smbus_xfer_t *x);
    void *priv;
} bus_smbus_ops_t;

int bus_smbus_register(const char *name, const bus_smbus_ops_t *ops);
int bus_smbus_count(void);
/* One generic transfer - every typed helper below funnels here. */
int bus_smbus_transfer(int ctrl, const smbus_xfer_t *x);

/* Typed helpers (SMBus 3.2 ch.5); they return BUS_OK / bus_err_t. */
int bus_smbus_quick(int ctrl, u8 addr);
int bus_smbus_read_byte(int ctrl, u8 addr, u8 *out);
int bus_smbus_write_byte(int ctrl, u8 addr, u8 value);
int bus_smbus_read_byte_data(int ctrl, u8 addr, u8 cmd, u8 *out);
int bus_smbus_write_byte_data(int ctrl, u8 addr, u8 cmd, u8 value);
int bus_smbus_read_word_data(int ctrl, u8 addr, u8 cmd, u16 *out);
int bus_smbus_write_word_data(int ctrl, u8 addr, u8 cmd, u16 value);
int bus_smbus_block_read(int ctrl, u8 addr, u8 cmd, u8 *buf, int cap, int *len);
int bus_smbus_block_write(int ctrl, u8 addr, u8 cmd, const u8 *buf, int len);

/* Scan 0x08..0x77 for acknowledging devices (SMBus 3.2 5.1 reserved
 * addresses). Fills `found`, returns the count. */
int bus_smbus_scan(int ctrl, u8 *found, int cap);

/* ------------------------------------------------------------------ */
/* SPI                                                                */
/* ------------------------------------------------------------------ */

/* Mode = (CPOL << 1) | CPHA, the de-facto 0..3 encoding. */
typedef enum {
    SPI_MODE_0 = 0,   /* CPOL=0 CPHA=0 */
    SPI_MODE_1 = 1,
    SPI_MODE_2 = 2,
    SPI_MODE_3 = 3,
} spi_mode_t;

typedef struct {
    int (*transfer)(void *priv, int cs, const u8 *tx, u8 *rx, int len);
    int (*set_mode)(void *priv, int cs, spi_mode_t mode, u32 hz);
    void *priv;
} bus_spi_ops_t;

int bus_spi_register(const char *name, const bus_spi_ops_t *ops);
int bus_spi_count(void);
/* Full-duplex transfer on chip-select `cs`; tx/rx are `len` bytes
 * (either may be NULL: NULL tx sends 0xFF, NULL rx discards). */
int bus_spi_transfer(int ctrl, int cs, const u8 *tx, u8 *rx, int len);
int bus_spi_configure(int ctrl, int cs, spi_mode_t mode, u32 hz);

/* ------------------------------------------------------------------ */
/* GPIO                                                               */
/* ------------------------------------------------------------------ */

typedef enum {
    GPIO_DIR_IN  = 0,
    GPIO_DIR_OUT = 1,
} gpio_dir_t;

typedef enum {
    GPIO_PULL_NONE = 0,
    GPIO_PULL_UP,
    GPIO_PULL_DOWN,
} gpio_pull_t;

/* A pin is (bank, pin) - controllers with one bank use bank 0. */
typedef struct {
    int (*set_dir)(void *priv, int bank, int pin, gpio_dir_t dir);
    int (*set)(void *priv, int bank, int pin, int value);
    int (*get)(void *priv, int bank, int pin);
    int (*set_pull)(void *priv, int bank, int pin, gpio_pull_t pull);
    void *priv;
} bus_gpio_ops_t;

int bus_gpio_register(const char *name, const bus_gpio_ops_t *ops);
int bus_gpio_count(void);
int bus_gpio_set_dir(int ctrl, int bank, int pin, gpio_dir_t dir);
int bus_gpio_set(int ctrl, int bank, int pin, int value);
int bus_gpio_get(int ctrl, int bank, int pin);           /* 0/1 or bus_err_t */
int bus_gpio_set_pull(int ctrl, int bank, int pin, gpio_pull_t pull);
/* Convenience: configure as output and drive one level. */
int bus_gpio_output(int ctrl, int bank, int pin, int value);

/* ------------------------------------------------------------------ */
/* UART                                                               */
/* ------------------------------------------------------------------ */

/* 16550-compatible configuration vocabulary. The controller may be any
 * UART; only these knobs are shared. */
typedef struct {
    u32 baud;
    u8  data_bits;    /* 5..8 */
    u8  parity;       /* 0=none 1=odd 2=even */
    u8  stop_bits;    /* 1 or 2 */
} uart_config_t;

typedef struct {
    int (*configure)(void *priv, const uart_config_t *cfg);
    int (*putc)(void *priv, u8 c);
    int (*getc)(void *priv, u8 *out);      /* BUS_ERR_TIMEOUT when empty */
    int (*poll)(void *priv);               /* 1 when a byte is ready    */
    void *priv;
} bus_uart_ops_t;

int bus_uart_register(const char *name, const bus_uart_ops_t *ops);
int bus_uart_count(void);
int bus_uart_configure(int ctrl, const uart_config_t *cfg);
int bus_uart_putc(int ctrl, u8 c);
int bus_uart_getc(int ctrl, u8 *out);
int bus_uart_write(int ctrl, const u8 *buf, int len);
int bus_uart_poll(int ctrl);

/* ------------------------------------------------------------------ */
/* Diagnostics                                                        */
/* ------------------------------------------------------------------ */

/* Print every registered controller with its kind and transfer counts. */
void bus_peripheral_dump(void);

#ifdef __cplusplus
}
#endif

#endif /* OC_BUS_PERIPHERAL_H */
