/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-11b-realtek-wired-nic-fix5 (K-07)
 * File: ocbl/efi/ocbl_ide.h
 * Purpose: the RAW flavor's native ATA disk backend over the legacy IDE
 *          task files (programmed I/O), seen by ocbl_disk.h as drives
 *          after the RAM ISO. */
#ifndef OCBL_IDE_H
#define OCBL_IDE_H

#include "../common/ocbl_types.h"

/* Probe the four legacy IDE slots (primary/secondary, master/slave),
 * IDENTIFY each disk found and remember its capacity.  Prints one
 * serial line per disk.  Must run before the first ocbl_disk_* call. */
void ocbl_ide_init(void);

/* Number of ATA disks found. */
u32 ocbl_ide_count(void);

/* Sectors of disk `idx` (0 .. ocbl_ide_count()-1); 512 bytes each. */
u64 ocbl_ide_sectors(u32 idx);

/* Read `nsec` sectors (up to 255 at a time internally) from LBA `lba`. */
bool ocbl_ide_read(u32 idx, u64 lba, u16 nsec, void* buf);

/* Write `nsec` sectors at LBA `lba` and flush the cache.  The A/B flags
 * sector is the only writer in the loader; it is called with one sector. */
bool ocbl_ide_write(u32 idx, u64 lba, u16 nsec, const void* buf);

#endif /* OCBL_IDE_H */
