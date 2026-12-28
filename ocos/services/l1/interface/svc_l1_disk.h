/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-vfs-real-root-and-l1-elf-loading 4.2
 * File: services/l1/interface/svc_l1_disk.h
 * Purpose: the on-disk L1 application registry and ELF loader.
 *
 * NAK's core promise is that L1 applications are independent and
 * replaceable.  Until this work package they were not: every program
 * was compiled into the kernel image as a gzip stream (439 KiB of
 * .rodata) and resolved through a generated table, so "adding a
 * command" meant recompiling the kernel and "deleting a command" was
 * impossible.  This service is the replacement mechanism.
 *
 * The program set now comes from the FILE SYSTEM, not from the kernel:
 * at boot (and again on every rescan) the loader lists the /l1apps
 * directories it can reach, and a program exists exactly when its ELF
 * file exists.  Delete the file and the command is gone; copy one in
 * and it runs - no rebuild, which is the acceptance test in 6.2.
 *
 * Search order (first hit wins):
 *   1. /l1apps              - the real root (a writable disk root)
 *   2. /bootmedia/l1apps    - the boot medium when the root is a
 *                             different device (disk root + ISO boot)
 *
 * The kernel keeps only DISPLAY METADATA for known names (help -w's
 * work-package tag and the bilingual hint).  That is not an executable
 * table: an unknown file on disk still runs, it just lists without a
 * tag or hint.
 */
#ifndef OC_SVC_L1_DISK_H
#define OC_SVC_L1_DISK_H

#include "types.h"

/* WP-vfs-real-root-and-l1-elf-loading: the table is deliberately
 * compact.  Storing a full 192-byte path per entry cost 176 KiB of
 * .bss - and .bss counts against the 0x400000 identity-window ceiling
 * exactly like .rodata does, so the "move the programs to disk to win
 * space" fix would have given the space straight back.  An entry keeps
 * only the name and WHICH candidate directory it came from; the path is
 * rebuilt on demand. */
#define L1_DISK_MAX_APPS   512
#define L1_DISK_NAME_LEN   64
#define L1_DISK_PATH_LEN   192
#define L1_DISK_MAX_DIRS   4

typedef struct {
    char  name[L1_DISK_NAME_LEN];   /* program name (file name, no .elf) */
    u8    dir;                      /* index into the scanned dir list   */
    u64   size;                     /* file size in bytes (0 = unread)   */
} l1_disk_app_t;

/* Probe the /l1apps directories and build the table.  Safe to call
 * again to pick up files added or removed at runtime (that is how the
 * "add a file, get a command" acceptance test is verified without a
 * reboot).  Returns the number of programs found, negative on error. */
int l1_disk_scan(void);

/* Number of programs the last scan found. */
int l1_disk_count(void);

/* Program entry by index (sorted A-Z), or NULL. */
const l1_disk_app_t *l1_disk_app_at(int index);

/* Full VFS path of entry `index` ("<dir>/<name>.elf").  Returns buf. */
const char *l1_disk_app_path(int index, char *buf, int cap);

/* Resolve a program name to its ELF bytes.  Reads the file through the
 * VFS into a heap buffer cached for the process lifetime; *size_out
 * receives the byte count.  Returns NULL when no /l1apps directory
 * carries that program - the caller's normal "command not found".
 *
 * Since WP-11b-realtek-wired-nic-fix5 (KI-WP10D-02) an absolute PATH
 * (no '..' component, no backslash) names a program file directly and
 * is loaded the same way - a program may live on any mounted volume.
 * The image still has to pass the kernel's ELF checks before anything
 * is mapped from it, so the loader never hands bytes to a caller. */
const u8 *l1_disk_load(const char *name, u64 *size_out);

/* 1 when at least one /l1apps directory was found. */
int l1_disk_available(void);

/* The directories actually found (for diagnostics / the boot log). */
int l1_disk_dir_count(void);
const char *l1_disk_dir_at(int index);

/* Drop the cached ELF images (a rescan does this: a replaced file must
 * never run from a stale cache). */
void l1_disk_cache_flush(void);

#endif /* OC_SVC_L1_DISK_H */
