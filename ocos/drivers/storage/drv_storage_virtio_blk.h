/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-10c
 * File: ocos/drivers/storage/drv_storage_virtio_blk.h
 * Purpose: virtio-blk PCI driver - public entry points.
 *
 * Registers a single virtio-blk device ("vda") with the block layer if a
 * supported PCI function is found.  The driver supports BOTH transports
 * required by WP-10c: the VIRTIO 1.2 Modern transport (PCI capability
 * set: COMMON/NOTIFY/ISR/DEVICE cfg) and the v0.9.x Legacy transport
 * (I/O-port BAR0 register window).  Selection is automatic at probe time.
 */
#ifndef OC_VIRTIO_BLK_H
#define OC_VIRTIO_BLK_H

#include "types.h"

void driver_block_virtio_blk_init(void);

/* WP-10c: GB-level stress with byte-exact verification over BOTH
 * transports.  `total_bytes` must fit the device; `chunk_kb` may be 0 for
 * the 64 KiB default.  Returns 0 when every byte verified. */
int driver_block_virtio_blk_stress(int dev_index, u64 total_bytes, u32 chunk_kb);

/* WP-10c: sustained concurrent stress.  Runs `nthreads` kernel threads
 * against disjoint LBA ranges, each verifying every byte it wrote.
 * Returns 0 on zero-corruption completion. */
int driver_block_virtio_blk_concurrency_test(int dev_index, u32 chunk_kb,
                                             u32 megabytes, u32 nthreads);

#endif /* OC_VIRTIO_BLK_H */
