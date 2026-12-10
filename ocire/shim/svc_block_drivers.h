/* SPDX-License-Identifier: Apache-2.0 */
/* Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: ocire/shim/svc_block_drivers.h
 * Purpose: map the OCOS block-device API onto OCIRE's ATA layer.  One
 *          "device" exists per ATA index, exactly like the NTFS binding.
 */
#ifndef OCIRE_SHIM_BLOCK_H
#define OCIRE_SHIM_BLOCK_H

#include "types.h"

typedef struct driver_block_device {
    char     name[16];
    int      type;
    u64      sectors;
    u32      sector_size;
    u8       present;
    u8       bus, dev, func;
    const void *ops;
    void    *priv;
    int      index;
} driver_block_device_t;

driver_block_device_t *ocire_fs_get_device(int index);
int ocire_fs_find_device(const char *name);
int driver_block_read_sectors_raw(int dev_idx, u64 lba, u32 count, void *buf);
int driver_block_write_sectors_raw(int dev_idx, u64 lba, u32 count, const void *buf);
int driver_block_num_devices(void);
driver_block_device_t *driver_block_get_device(int index);
int driver_block_find_device(const char *name);

#endif /* OCIRE_SHIM_BLOCK_H */
