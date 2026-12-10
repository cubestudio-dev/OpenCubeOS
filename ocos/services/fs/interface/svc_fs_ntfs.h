/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: fs/interface/svc_fs_ntfs.h
 * Purpose: register NTFS (read/write) with the OCOS VFS.
 *
 * The filesystem lives in include/oc_fs_ntfs_core.c, shared verbatim with
 * OCSE and OCIRE; svc_fs_ntfs.c is only the VFS adapter.
 */
#ifndef OC_SVC_FS_NTFS_H
#define OC_SVC_FS_NTFS_H

/* Register the "ntfs" fs type with VFS. Does NOT mount anything. */
void fs_ntfs_init(void);

#endif /* OC_SVC_FS_NTFS_H */
