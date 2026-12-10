/* SPDX-License-Identifier: Apache-2.0 */
/* Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: ocire/ocire_fs_ext.h
 * Purpose: ext4 / exFAT access from the OCIRE recovery shell.
 */
#ifndef OCIRE_FS_EXT_H
#define OCIRE_FS_EXT_H

#include "ocire_types.h"
#include "svc_fs_vfs.h"

int  ocire_ext4_mount(int ata_idx);
int  ocire_exfat_mount(int ata_idx);
fs_vfs_node_t     *ocire_fs_root(int which);      /* 0=ext4 1=exfat */
fs_vfs_dir_ops_t  *ocire_fs_dir_ops(int which);
fs_vfs_file_ops_t *ocire_fs_file_ops(int which);

#endif /* OCIRE_FS_EXT_H */
