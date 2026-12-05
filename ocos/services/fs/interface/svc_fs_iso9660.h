/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-lapic-and-iso9660-fix
 * File: fs/interface/svc_fs_iso9660.h
 * Purpose: ISO9660 (ECMA-119) read-only filesystem driver via VFS.
 *
 * Brought in because the kernel could mount FAT32/exFAT/ext4 but not the one
 * filesystem an optical disk actually carries; on a machine with only a
 * CD/DVD drive the OS could not read a single file - not even its own release
 * ISO.
 */
#ifndef OC_FS_ISO9660_H
#define OC_FS_ISO9660_H

#include "types.h"

/* Register the ISO9660 driver with the VFS under the type name "iso9660". */
void fs_iso9660_init(void);

/* Autodetect helper: returns 1 when `dev_idx` carries an ISO9660 volume (a
 * valid Primary Volume Descriptor with the standard 2048-byte logical block
 * size), 0 otherwise. Read-only; safe on any device. */
int fs_iso9660_probe(int dev_idx);

#endif /* OC_FS_ISO9660_H */
