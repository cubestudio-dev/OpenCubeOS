/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11c-wired-nics-other
 * File: drivers/net/drv_net_dma.h
 * Purpose: header-only DMA memory carver shared by the WP-11c wired NIC
 *          drivers (bnx2, bnx2x, atl1, atl1c, atl1e, alx, sky2, atlantic).
 *          Pages come from the identity-mapped PMM exactly as every
 *          sibling NIC driver does (bcm57xx: drv_net_bcm57xx.c).  Every
 *          address is checked against the 32-bit DMA window these parts
 *          use: a frame at or above 4 GiB is released again and counted
 *          in `over4g`, never handed out, so a descriptor can never point
 *          outside what the silicon can address.
 * NAK: drv_<net>_<dma> - a driver-side helper, not a driver (no
 *      OC_DRIVER_DECL; nothing here registers with the framework).
 */
#ifndef OC_DRV_NET_DMA_H
#define OC_DRV_NET_DMA_H

#include "types.h"
#include "core_mm_pmm.h"
#include "core_lib_string.h"

typedef struct {
    u8  *page;     /* current carve page (one identity-mapped PMM frame) */
    int  off;      /* next free byte inside that page                    */
    int  over4g;   /* 1 once an allocation was refused above 4 GiB        */
} drv_net_dma_t;

static inline void drv_net_dma_init(drv_net_dma_t *d) {
    d->page = NULL;
    d->off = 0;
    d->over4g = 0;
}

/* Carve `size` bytes (<= PMM_PAGE_SIZE), 16-byte aligned.  NULL when the
 * PMM is exhausted or the frame sits above the 4 GiB window. */
static inline void *drv_net_dma_alloc(drv_net_dma_t *d, int size) {
    if (size <= 0 || size > (int)PMM_PAGE_SIZE) return NULL;
    if (d->page == NULL || d->off + size > (int)PMM_PAGE_SIZE) {
        u64 p = mem_pmm_alloc_frame();
        if (p == 0) return NULL;
        if (p + PMM_PAGE_SIZE > 0x100000000ull) {
            mem_pmm_free_frame(p);
            d->over4g = 1;
            return NULL;
        }
        d->page = (u8 *)(uintptr_t)p;
        d->off = 0;
    }
    d->off = (d->off + 15) & ~15;
    void *ret = d->page + d->off;
    d->off += size;
    return ret;
}

/* `count` contiguous pages (descriptor rings); same tripwire. */
static inline void *drv_net_dma_pages(drv_net_dma_t *d, u64 count) {
    u64 p = mem_pmm_alloc_contig(count);
    if (p == 0) return NULL;
    if (p + count * PMM_PAGE_SIZE > 0x100000000ull) {
        for (u64 i = 0; i < count; i++)
            mem_pmm_free_frame(p + i * PMM_PAGE_SIZE);
        d->over4g = 1;
        return NULL;
    }
    return (void *)(uintptr_t)p;
}

#endif /* OC_DRV_NET_DMA_H */
