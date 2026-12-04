/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-peripheral-controllers-implementation
 * File: drivers/bus/interface/bus_spi.h
 * Purpose: SPI-flash (firmware hub) controller contract.
 *
 * SCOPE - this is deliberately NOT a general-purpose SPI bus
 *   What a driver needs from the platform's firmware flash is not "clock
 *   bytes onto a bus": it is "read the flash descriptor", "identify the
 *   part", "read status", "read N bytes at an address". Those are the
 *   hardware's own operations - the PCH SPI controller performs the whole
 *   cycle itself when you set FCYCLE + FADDR + FDBC and raise FGO. It does
 *   not give you a byte-shifting engine.
 *
 *   Modelling that as a generic SPI transfer would mean pretending the
 *   controller works a way it does not, so the contract is written in the
 *   terms the hardware actually offers. A generic SPI host controller
 *   would get its own header; this one is for flash.
 *
 * The implementation targets the Intel PCH Serial Flash controller reached
 * through P2SB (bus_p2sb.h). Register facts and their sources:
 * docs/manuals/wp-09b-peripheral-controllers-register-reference.md
 */
#ifndef OC_BUS_SPI_H
#define OC_BUS_SPI_H

#include "types.h"

#define SPI_NAME_MAX 32

#define SPI_OK              0
#define SPI_ERR_ARG        (-1)
#define SPI_ERR_TIMEOUT    (-3)
#define SPI_ERR_IO         (-6)

/* The controller's own cycles (the FCYCLE field). Keeping the names close
 * to the hardware's makes it obvious which register field is being used. */
typedef enum {
    SPI_CYCLE_READ   = 0,
    SPI_CYCLE_WRITE  = 2,
    SPI_CYCLE_ERASE  = 3,
    SPI_CYCLE_RDID   = 6,
    SPI_CYCLE_RDSR   = 8,
} spi_cycle_t;

typedef struct {
    void *priv;

    /* Issue one cycle at `addr`, moving `len` bytes through `buf`.
     * For SPI_CYCLE_READ the controller fills buf; for WRITE it consumes
     * it; for RDID/RDSR `len` is the number of bytes to read back.
     * Returns SPI_OK or a negative error (timeout / controller error). */
    int (*cycle)(void *priv, spi_cycle_t cycle, u32 addr,
                 u8 *buf, u32 len);

    /* Read the flash descriptor's region limits (FREG0..FREG4): the base
     * and limit of a named region, so a caller can bound itself instead of
     * trusting a size from string. Returns 0 on success. */
    int (*region)(void *priv, int index, u32 *base, u32 *limit);

    /* 1 when the controller reports the flash descriptor is present
     * (FDV), 0 when not. */
    int (*has_descriptor)(void *priv);
} bus_spi_ops_t;

/* ------------------------------------------------------------------ */
/* Registration and driver API                                         */
/* ------------------------------------------------------------------ */
int bus_spi_register(const char *name, const bus_spi_ops_t *ops);
int bus_spi_count(void);
/* Withdraw a registration (used when a probe discovers the part is not
 * usable after all). */
int bus_spi_unregister(int ctrl);

/* One flash cycle. Validates nothing about the flash part itself - that is
 * the caller's job; this only drives the controller. */
int bus_spi_cycle(int ctrl, spi_cycle_t cycle, u32 addr, u8 *buf, u32 len);

/* Convenience wrappers for the operations a flash driver actually needs. */
int bus_spi_read(int ctrl, u32 addr, u8 *buf, u32 len);
int bus_spi_rdid(int ctrl, u8 id[3]);           /* JEDEC manufacturer+type+cap */
int bus_spi_rdsr(int ctrl, u8 *status);
int bus_spi_region(int ctrl, int index, u32 *base, u32 *limit);
int bus_spi_has_descriptor(int ctrl);

const char *bus_spi_name(int ctrl);
void bus_spi_dump(void);

/* ------------------------------------------------------------------ */
/* The Intel PCH Serial Flash controller (bus_spi_pch.c).              */
/* ------------------------------------------------------------------ */
int bus_spi_pch_init(void);
void bus_spi_pch_dump(void);
int bus_spi_pch_present(void);
u64 bus_spi_pch_base(void);
int bus_spi_pch_pci(int which);      /* 0=bus 1=dev 2=fn */
u32 bus_spi_pch_cycles(void);
u32 bus_spi_pch_errors(void);
u8  bus_spi_pch_flash_id(int i);     /* RDID byte i (0..2) */

#endif /* OC_BUS_SPI_H */
