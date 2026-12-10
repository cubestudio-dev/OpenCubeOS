/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: ocire/ocire_ntfs.h
 * Purpose: NTFS access for the OCIRE recovery kernel.
 *
 * OCIRE is an independent kernel with no heap and no VFS, so this is a
 * direct path-level API over the SHARED NTFS core
 * (include/oc_fs_ntfs_core.c) rather than a VFS driver.  It exists so a
 * recovery session can mount a damaged NTFS system volume, read a file out
 * of it, and write a replacement back.
 */
#ifndef OCIRE_NTFS_H
#define OCIRE_NTFS_H

#include "ocire_types.h"
#include "oc_fs_ntfs.h"

/* Mount the NTFS volume on ATA disk `ata_idx`.  Returns a handle or NULL.
 * `allow_dirty` forces a best-effort read-only mount of a volume whose
 * journal still needs replay - the recovery-environment escape hatch. */
oc_ntfs_vol_t *ocire_ntfs_mount(int ata_idx, int allow_dirty);

/* Release a handle from ocire_ntfs_mount. */
void ocire_ntfs_umount(oc_ntfs_vol_t *vol);

/* 1 when ATA disk `ata_idx` carries an NTFS boot sector. */
int ocire_ntfs_probe(int ata_idx);

/* Recovery shell command: report what the shared NTFS core sees on a disk. */
void ocire_cmd_ntfscheck(int ata_idx);

#endif /* OCIRE_NTFS_H */
