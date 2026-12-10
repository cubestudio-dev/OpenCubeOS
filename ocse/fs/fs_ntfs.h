/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: fs/fs_ntfs.h
 * Purpose: register NTFS (read/write) with the OCSE VFS.
 *
 * The implementation lives in include/oc_fs_ntfs_core.c, shared with OCOS
 * and OCIRE; fs_ntfs.c is only the VFS adapter.
 */
#ifndef OC_FS_NTFS_OCSE_H
#define OC_FS_NTFS_OCSE_H

/* Register the "ntfs" fs type with VFS. Does NOT mount anything. */
void fs_ntfs_init(void);

#endif /* OC_FS_NTFS_OCSE_H */
