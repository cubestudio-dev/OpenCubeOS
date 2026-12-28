/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-vfs-real-root-and-l1-elf-loading 4.1
 * File: fs/interface/svc_fs_root.h
 * Purpose: the REAL root mount - the boot-time interface that puts a
 *          physical medium at "/".
 *
 * The VFS root used to be a ramfs the kernel created in memory and
 * seeded with /etc /tmp /dev /bin, so `ls /` showed a tree that had no
 * relation to the disk the machine booted from.  This service is the
 * replacement owner of that decision: it walks the block devices the
 * driver layer discovered, mounts the first one that carries a
 * recognised file system at "/", and reports honestly when the machine
 * carries no usable medium.
 *
 * Ordering: mount at "/" happens through the ordinary
 * fs_vfs_mount("fat32"|"exfat"|"ext4"|"iso9660", "/", dev) path, so the
 * VFS mount table, node cache and case-sensitivity rules are the same
 * ones every other mount uses - there is no second, privileged mount
 * mechanism to keep in sync.
 */
#ifndef OC_FS_ROOT_H
#define OC_FS_ROOT_H

#include "types.h"

/* File systems the root probe tries, in order, and the VFS type name
 * each maps to.  Read/write media win over read-only ones: a FAT32 or
 * ext4 disk can hold /l1apps and let the user add or delete a program,
 * which an optical ISO cannot.  ISO9660 stays last because the release
 * medium is frequently the only thing attached, and a read-only real
 * root still beats an in-memory lie. */
#define FS_ROOT_PROBE_MAX 6

/* Where the boot medium is mounted when it is NOT the root.  The L1
 * loader searches <root>/l1apps first and <this>/l1apps second, so this
 * path must actually be mounted for the second search to find anything
 * (see root_mount_bootmedia in svc_fs_root.c). */
#define BOOT_MEDIA_DIR "/bootmedia"

/* WP-11b-realtek-wired-nic-fix2 4.2: the system's temporary directory.  A
 * read-only root (the release ISO) cannot hold it, so the boot flow calls
 * fs_root_mount_tmp() right after fs_root_mount() and /tmp is writable on
 * every boot - through the ordinary mount path, never a fabricated tree.
 * Where /tmp came from is reported by fs_root_tmp_kind(). */
#define FS_TMP_DIR "/tmp"
#define FS_TMP_NONE      0   /* not set up (fs_root_mount_tmp not run, or failed) */
#define FS_TMP_REAL_DIR  1   /* a directory of the root file system (created if absent) */
#define FS_TMP_RAMFS     2   /* an empty ramfs mounted at /tmp */

typedef struct {
    int  mounted;                       /* 1 = "/" is a physical medium */
    char fs_type[16];                   /* "fat32" / "iso9660" / ...   */
    char device[32];                    /* block device the root came from */
    char fallback_reason[128];          /* why no medium could be used (i18n text) */
} fs_root_status_t;

/* Tell the probe which block device the boot loader wants as "/" (the
 * "ocos.root=<device>" kernel argument).  Must be called before
 * fs_root_mount().  Passing NULL clears the hint and restores plain
 * device-order probing. */
void fs_root_set_hint(const char *device);

/* Mount the real root.  Called once by the boot path after the block
 * drivers and the file system drivers are up.  Returns 0 when "/" is a
 * physical file system, 1 when it had to fall back to ramfs (a
 * machine with no readable medium), negative on a hard error.
 *
 * Idempotent: a second call reports the state without remounting. */
int fs_root_mount(void);

/* The status of the root decision (never NULL). */
const fs_root_status_t *fs_root_get_status(void);

/* 1 when "/" is a physical medium rather than the no-medium fallback. */
int fs_root_is_real(void);

/* Make /tmp writable (WP-11b-realtek-wired-nic-fix2 4.2).  Must be called
 * after fs_root_mount(); the boot flow does.  Policy:
 *   - a writable root keeps its own /tmp, or gets the directory created;
 *   - a read-only root (iso9660) gets an empty ramfs mounted at /tmp (a
 *     /tmp the medium ships is shadowed for the session, Linux-style).
 * Returns 0 when /tmp is writable, negative when neither was possible
 * (the log line says which).  Idempotent. */
int fs_root_mount_tmp(void);

/* WP-11b-fix5 (KI-WP10D-05): provide /var/log the same way - a ramfs at
 * /var on a read-only root (the log lives in memory for the session),
 * the real directory on a writable one.  Call right after
 * fs_root_mount_tmp().  Returns 0 when /var/log is writable. */
#define FS_VARLOG_DIR "/var/log"
int fs_root_mount_varlog(void);

/* FS_TMP_NONE / FS_TMP_REAL_DIR / FS_TMP_RAMFS - where /tmp came from. */
int fs_root_tmp_kind(void);

#endif /* OC_FS_ROOT_H */
