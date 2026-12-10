/* userspace stub of the OCSE block-device API */
#ifndef STUB_DRIVER_BLOCK_BLK_H
#define STUB_DRIVER_BLOCK_BLK_H
#include "types.h"
typedef struct driver_block_device driver_block_device_t;
typedef struct driver_block_ops {
    int (*read)(driver_block_device_t *dev, u64 lba, u32 count, void *buf);
    int (*write)(driver_block_device_t *dev, u64 lba, u32 count, const void *buf);
    int (*flush)(driver_block_device_t *dev);
} driver_block_ops_t;
struct driver_block_device {
    char     name[16];
    int      type;
    u64      sectors;
    u32      sector_size;
    u8       present;
    u8       bus, dev, func;
    const driver_block_ops_t *ops;
    void    *priv;
    int      index;
};
int driver_block_find_device(const char *name);
driver_block_device_t *driver_block_get_device(int index);
int driver_block_read_sectors_raw(int dev_idx, u64 lba, u32 count, void *buf);
int driver_block_write_sectors_raw(int dev_idx, u64 lba, u32 count, const void *buf);
#endif
