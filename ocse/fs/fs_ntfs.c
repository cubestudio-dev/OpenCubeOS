/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: ocse/fs/fs_ntfs.c
 * Purpose: NTFS read/write for the OCSE install kernel, as a VFS driver.
 *
 *          The filesystem itself is NOT implemented here.  It lives once in
 *          include/oc_fs_ntfs_core.c and is shared verbatim by OCSE, OCOS and
 *          OCIRE - the "one filesystem contract" this work package exists to
 *          establish.  This file is the thin adapter that
 *            - wires the core's environment callbacks to OCSE's block layer,
 *            - wraps the core's path API in fs_vfs_file_ops_t /
 *              fs_vfs_dir_ops_t so the existing VFS, the installer's tar
 *              extractor and the shell all work against NTFS unchanged.
 *
 *          This is what lets OCSE format a target as NTFS and write a full
 *          system tree into it: the extractor already speaks VFS, so once
 *          NTFS is registered as a VFS filesystem the installer needs no
 *          NTFS-specific code at all.
 */
#include "types.h"
#include "fs_vfs.h"
#include "driver_block_blk.h"
#include "mem_heap.h"
#include "lib_string.h"
#include "screen_console.h"
#include <stdint.h>

#include "oc_fs_ntfs.h"

/* The shared core, compiled into this kernel image exactly once. */
#include "oc_fs_ntfs_core.c"

#define FS_NTFS_MAX_VOL  4

/* One mounted volume: the core handle plus the block device it reads. */
typedef struct {
    int              used;
    int              dev_idx;
    u32              sector_size;
    oc_ntfs_vol_t   *vol;
} fs_ntfs_mount_t;

/* Per-node private data: which volume, and this node's absolute path. */
typedef struct {
    fs_ntfs_mount_t *m;
    char             path[VFS_PATH_LEN];
    int              is_dir;
} fs_ntfs_node_t;

static fs_ntfs_mount_t   g_ntfs_mounts[FS_NTFS_MAX_VOL];
static fs_vfs_fs_ops_t   g_ntfs_fs_ops;
static fs_vfs_file_ops_t g_ntfs_file_ops;
static fs_vfs_dir_ops_t  g_ntfs_dir_ops;
/* Every node must point at a filled-in fs type, because the VFS uses
 * node->fs_type to reach the file/dir ops.  Leaving it NULL made every
 * write fail inside fs_vfs_open before our code was even reached. */
static fs_vfs_fs_type_t  g_ntfs_fs_type;

/* ------------------------------------------------------------------ */
/* Environment callbacks                                              */
/*                                                                    */
/* ctx is the device index, passed as an integer.  The block layer is  */
/* sector-addressed, so byte ranges are split here; the core never has */
/* to know OCSE's sector size.                                        */
/* ------------------------------------------------------------------ */

static u32 fs_ntfs_sec_of(int dev)
{
    int i;
    for (i = 0; i < FS_NTFS_MAX_VOL; i++) {
        if (g_ntfs_mounts[i].used && g_ntfs_mounts[i].dev_idx == dev &&
            g_ntfs_mounts[i].sector_size) {
            return g_ntfs_mounts[i].sector_size;
        }
    }
    return 512u;
}

static int ocse_ntfs_env_rd(void *ctx, oc_ntfs_u64 off, void *buf,
                            oc_ntfs_u32 len)
{
    int dev = (int)(intptr_t)ctx;
    u32 sec = fs_ntfs_sec_of(dev);
    u64 lba = off / sec;
    u32 in_sector = (u32)(off % sec);
    u32 nsec = (u32)(((oc_ntfs_u64)len + in_sector + sec - 1u) / sec);
    u8 *tmp;

    if (len == 0) return 0;
    if (nsec == 0) nsec = 1;
    tmp = (u8 *)kmalloc(nsec * sec);
    if (!tmp) return -1;
    if (driver_block_read_sectors_raw(dev, lba, nsec, tmp) != 0) {
        kfree(tmp);
        return -1;
    }
    memcpy(buf, tmp + in_sector, len);
    kfree(tmp);
    return 0;
}

static int ocse_ntfs_env_wr(void *ctx, oc_ntfs_u64 off, const void *buf,
                            oc_ntfs_u32 len)
{
    int dev = (int)(intptr_t)ctx;
    u32 sec = fs_ntfs_sec_of(dev);
    u64 lba = off / sec;
    u32 in_sector = (u32)(off % sec);
    u8 *tmp;
    u32 nsec;
    int rc;

    if (len == 0) return 0;
    if (in_sector == 0 && (len % sec) == 0) {
        return driver_block_write_sectors_raw(dev, lba, len / sec, buf) == 0
               ? 0 : -1;
    }
    nsec = (u32)(((oc_ntfs_u64)len + in_sector + sec - 1u) / sec);
    tmp = (u8 *)kmalloc(nsec * sec);
    if (!tmp) return -1;
    /* read-modify-write: a partial sector must keep its neighbours */
    if (driver_block_read_sectors_raw(dev, lba, nsec, tmp) != 0) {
        kfree(tmp);
        return -1;
    }
    memcpy(tmp + in_sector, buf, len);
    rc = driver_block_write_sectors_raw(dev, lba, nsec, tmp);
    kfree(tmp);
    return rc == 0 ? 0 : -1;
}

static void *ocse_ntfs_env_alloc(void *ctx, oc_ntfs_u32 len)
{
    (void)ctx;
    return kmalloc(len);
}

static void ocse_ntfs_env_free(void *ctx, void *p)
{
    (void)ctx;
    if (p) kfree(p);
}

/* ------------------------------------------------------------------ */
/* Node helpers                                                       */
/* ------------------------------------------------------------------ */

static fs_ntfs_node_t *ntfs_nx(fs_vfs_node_t *n)
{
    return n ? (fs_ntfs_node_t *)n->private : (fs_ntfs_node_t *)0;
}

/* Build a VFS node for `path` inside mount `m`.  Returns NULL on failure. */
static fs_vfs_node_t *ntfs_make_node(fs_ntfs_mount_t *m, const char *path,
                                     int is_dir, u64 size)
{
    fs_vfs_node_t *n;
    fs_ntfs_node_t *nx;
    const char *leaf;

    n = fs_vfs_alloc_node("/", is_dir ? VFS_TYPE_DIR : VFS_TYPE_FILE,
                          &g_ntfs_fs_type);
    if (!n) return (fs_vfs_node_t *)0;
    nx = (fs_ntfs_node_t *)kmalloc(sizeof(*nx));
    if (!nx) return (fs_vfs_node_t *)0;
    memset(nx, 0, sizeof(*nx));
    nx->m = m;
    nx->is_dir = is_dir;
    strncpy(nx->path, path, VFS_PATH_LEN - 1);
    nx->path[VFS_PATH_LEN - 1] = 0;
    n->private = nx;
    n->type = is_dir ? VFS_TYPE_DIR : VFS_TYPE_FILE;
    n->size = size;
    /* The VFS permission gate (fs_vfs_node_grants) reads n->mode, NOT the
     * value stat() reports, so a node left at mode 0 refuses every write
     * with a bare -1 that surfaces as "short write".  Owner rwx, group/other
     * r-x for directories and rw-r--r-- for files, uid/gid 0 (root). */
    n->mode = is_dir ? (u32)(VFS_DEFAULT_DIR_MODE) : (u32)(VFS_DEFAULT_FILE_MODE);
    n->uid = 0;
    n->gid = 0;
    n->nlink = 1;
    /* show the last component as the node name, like every other driver */
    leaf = path;
    {
        const char *p = path;
        while (*p) { if (*p == '/') leaf = p + 1; p++; }
    }
    if (*leaf) {
        strncpy(n->name, leaf, VFS_NAME_LEN - 1);
        n->name[VFS_NAME_LEN - 1] = 0;
    }
    return n;
}

/* The volume a node belongs to. */
static oc_ntfs_vol_t *ntfs_vol_of(fs_vfs_node_t *n)
{
    fs_ntfs_node_t *nx = ntfs_nx(n);
    if (!nx || !nx->m || !nx->m->vol) return (oc_ntfs_vol_t *)0;
    return nx->m->vol;
}

/* Join a child name onto a node's path. */
static int ntfs_child_path(fs_vfs_node_t *parent, const char *name,
                           char *out, usize cap)
{
    fs_ntfs_node_t *nx = ntfs_nx(parent);
    usize pl, nl;
    if (!nx || !name || !out) return -1;
    pl = strlen(nx->path);
    nl = strlen(name);
    if (pl + nl + 2u > cap) return -1;
    memcpy(out, nx->path, pl);
    if (pl == 0 || out[pl - 1] != '/') { out[pl] = '/'; pl++; }
    memcpy(out + pl, name, nl);
    out[pl + nl] = 0;
    return 0;
}

/* ------------------------------------------------------------------ */
/* File operations                                                    */
/* ------------------------------------------------------------------ */

static int ntfs_open(fs_vfs_node_t *node, int flags)
{
    (void)flags;
    return ntfs_vol_of(node) ? 0 : -1;
}

static int ntfs_read(fs_vfs_node_t *node, u64 off, void *buf, int size)
{
    oc_ntfs_vol_t *v = ntfs_vol_of(node);
    fs_ntfs_node_t *nx = ntfs_nx(node);
    oc_ntfs_s64 got;
    if (!v || !nx || size <= 0) return -1;
    got = oc_ntfs_read_file(v, nx->path, (oc_ntfs_u64)off, buf,
                            (oc_ntfs_u32)size);
    return (got < 0) ? (int)got : (int)got;
}

static int ntfs_write(fs_vfs_node_t *node, u64 off, const void *buf, int size)
{
    oc_ntfs_vol_t *v = ntfs_vol_of(node);
    fs_ntfs_node_t *nx = ntfs_nx(node);
    oc_ntfs_s64 put;
    if (!v || !nx || size < 0) return -1;
    put = oc_ntfs_write_file(v, nx->path, (oc_ntfs_u64)off, buf,
                             (oc_ntfs_u32)size);
    screen_console_puts(nx->path);
    screen_console_puts(" off=");
    screen_console_puts(" size=");
    screen_console_puts(" -> ");
    return (put < 0) ? (int)put : (int)put;
}

static u64 ntfs_seek(fs_vfs_node_t *node, u64 off, int whence)
{
    if (!node) return 0;
    switch (whence) {
        case VFS_SEEK_SET: return off;
        case VFS_SEEK_CUR: return off;
        case VFS_SEEK_END: return (node->size > off) ? (node->size - off) : 0;
        default: return off;
    }
}

static int ntfs_close(fs_vfs_node_t *node)
{
    (void)node;
    return 0;
}

static int ntfs_stat(fs_vfs_node_t *node, fs_vfs_stat_t *st)
{
    oc_ntfs_vol_t *v = ntfs_vol_of(node);
    fs_ntfs_node_t *nx = ntfs_nx(node);
    oc_ntfs_stat_t s;
    if (!v || !nx || !st) return -1;
    if (oc_ntfs_stat(v, nx->path, &s) != OC_NTFS_OK) return -1;
    memset(st, 0, sizeof(*st));
    st->type = s.is_dir ? VFS_TYPE_DIR : VFS_TYPE_FILE;
    st->size = s.size;
    st->mode = s.is_dir ? 0755u : 0644u;
    st->nlink = 1;
    strncpy(st->name, node->name, VFS_NAME_LEN - 1);
    st->name[VFS_NAME_LEN - 1] = 0;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Directory operations                                               */
/* ------------------------------------------------------------------ */

static fs_vfs_node_t *ntfs_lookup(fs_vfs_node_t *parent, const char *name)
{
    oc_ntfs_vol_t *v = ntfs_vol_of(parent);
    fs_ntfs_node_t *nx = ntfs_nx(parent);
    char path[VFS_PATH_LEN];
    oc_ntfs_stat_t s;
    if (!v || !nx || !name) return (fs_vfs_node_t *)0;
    if (ntfs_child_path(parent, name, path, sizeof(path)) != 0)
        return (fs_vfs_node_t *)0;
    if (oc_ntfs_stat(v, path, &s) != OC_NTFS_OK)
        return (fs_vfs_node_t *)0;
    return ntfs_make_node(nx->m, path, s.is_dir, s.size);
}

static int ntfs_readdir(fs_vfs_node_t *dir, int index, fs_vfs_dirent_t *entry)
{
    oc_ntfs_vol_t *v = ntfs_vol_of(dir);
    fs_ntfs_node_t *nx = ntfs_nx(dir);
    oc_ntfs_dirent_t de;
    int rc;
    if (!v || !nx || !entry || index < 0) return -1;
    rc = oc_ntfs_readdir(v, nx->path, (oc_ntfs_u32)index, &de);
    if (rc == 1) return 1;              /* one past the last entry */
    if (rc != OC_NTFS_OK) return -1;
    memset(entry, 0, sizeof(*entry));
    strncpy(entry->name, de.name, VFS_NAME_LEN - 1);
    entry->name[VFS_NAME_LEN - 1] = 0;
    entry->type = de.is_dir ? VFS_TYPE_DIR : VFS_TYPE_FILE;
    entry->inode = de.mft_ref;
    return 0;
}

static int ntfs_create(fs_vfs_node_t *parent, const char *name)
{
    oc_ntfs_vol_t *v = ntfs_vol_of(parent);
    fs_ntfs_node_t *nx = ntfs_nx(parent);
    char path[VFS_PATH_LEN];
    if (!v || !nx || !name) return -1;
    if (ntfs_child_path(parent, name, path, sizeof(path)) != 0) return -1;
    screen_console_puts(path);
    {
        int rc = oc_ntfs_create_file(v, path);
            return rc == OC_NTFS_OK ? 0 : -1;
    }
}

static int ntfs_mkdir(fs_vfs_node_t *parent, const char *name)
{
    oc_ntfs_vol_t *v = ntfs_vol_of(parent);
    fs_ntfs_node_t *nx = ntfs_nx(parent);
    char path[VFS_PATH_LEN];
    if (!v || !nx || !name) return -1;
    if (ntfs_child_path(parent, name, path, sizeof(path)) != 0) return -1;
    return oc_ntfs_mkdir(v, path) == OC_NTFS_OK ? 0 : -1;
}

static int ntfs_rmdir(fs_vfs_node_t *parent, const char *name)
{
    oc_ntfs_vol_t *v = ntfs_vol_of(parent);
    fs_ntfs_node_t *nx = ntfs_nx(parent);
    char path[VFS_PATH_LEN];
    if (!v || !nx || !name) return -1;
    if (ntfs_child_path(parent, name, path, sizeof(path)) != 0) return -1;
    return oc_ntfs_rmdir(v, path) == OC_NTFS_OK ? 0 : -1;
}

static int ntfs_unlink(fs_vfs_node_t *parent, const char *name)
{
    oc_ntfs_vol_t *v = ntfs_vol_of(parent);
    fs_ntfs_node_t *nx = ntfs_nx(parent);
    char path[VFS_PATH_LEN];
    if (!v || !nx || !name) return -1;
    if (ntfs_child_path(parent, name, path, sizeof(path)) != 0) return -1;
    return oc_ntfs_unlink(v, path) == OC_NTFS_OK ? 0 : -1;
}

static int ntfs_rename(fs_vfs_node_t *parent, const char *oldname,
                       const char *newname)
{
    oc_ntfs_vol_t *v = ntfs_vol_of(parent);
    fs_ntfs_node_t *nx = ntfs_nx(parent);
    char from[VFS_PATH_LEN], to[VFS_PATH_LEN];
    if (!v || !nx || !oldname || !newname) return -1;
    if (ntfs_child_path(parent, oldname, from, sizeof(from)) != 0) return -1;
    if (ntfs_child_path(parent, newname, to, sizeof(to)) != 0) return -1;
    return oc_ntfs_rename(v, from, to) == OC_NTFS_OK ? 0 : -1;
}

/* ------------------------------------------------------------------ */
/* Mount / unmount                                                    */
/* ------------------------------------------------------------------ */

static int fs_ntfs_probe(int dev_idx)
{
    u8 bs[512];
    u32 bps;
    if (driver_block_read_sectors_raw(dev_idx, 0, 1, bs) != 0) return 0;
    if (bs[3] != 'N' || bs[4] != 'T' || bs[5] != 'F' || bs[6] != 'S')
        return 0;
    bps = (u32)bs[0x0B] | ((u32)bs[0x0C] << 8);
    if (bps < 512u || bps > 4096u) return 0;
    return (int)bps;
}

static fs_vfs_node_t *fs_ntfs_mount_fn(const char *device)
{
    int dev_idx, sec, i, slot = -1;
    oc_ntfs_env_t env;
    oc_ntfs_vol_t *vol = (oc_ntfs_vol_t *)0;
    fs_vfs_node_t *root;
    fs_ntfs_node_t *nx;

    dev_idx = driver_block_find_device(device);
    if (dev_idx < 0) {
        screen_console_puts("ntfs: no such block device\n");
        return (fs_vfs_node_t *)0;
    }
    sec = fs_ntfs_probe(dev_idx);
    if (sec == 0) {
        screen_console_puts("ntfs: not an NTFS volume\n");
        return (fs_vfs_node_t *)0;
    }
    for (i = 0; i < FS_NTFS_MAX_VOL; i++) {
        if (g_ntfs_mounts[i].used && g_ntfs_mounts[i].dev_idx == dev_idx) {
            screen_console_puts("ntfs: device already mounted\n");
            return (fs_vfs_node_t *)0;
        }
        if (!g_ntfs_mounts[i].used && slot < 0) slot = i;
    }
    if (slot < 0) {
        screen_console_puts("ntfs: too many mounted volumes\n");
        return (fs_vfs_node_t *)0;
    }

    g_ntfs_mounts[slot].used = 1;
    g_ntfs_mounts[slot].dev_idx = dev_idx;
    g_ntfs_mounts[slot].sector_size = (u32)sec;
    g_ntfs_mounts[slot].vol = (oc_ntfs_vol_t *)0;

    env.ctx = (void *)(intptr_t)dev_idx;
    env.read = ocse_ntfs_env_rd;
    env.write = ocse_ntfs_env_wr;
    env.alloc = ocse_ntfs_env_alloc;
    env.free = ocse_ntfs_env_free;

    /* allow_dirty = 0: refuse a volume whose journal needs replay rather
     * than mounting it in an inconsistent state. */
    if (oc_ntfs_mount(&env, 0, &vol) != OC_NTFS_OK) {
        g_ntfs_mounts[slot].used = 0;
        screen_console_puts("ntfs: mount failed (corrupt or dirty volume)\n");
        return (fs_vfs_node_t *)0;
    }
    g_ntfs_mounts[slot].vol = vol;

    root = ntfs_make_node(&g_ntfs_mounts[slot], "/", 1, 0);
    if (!root) {
        oc_ntfs_umount(vol);
        g_ntfs_mounts[slot].used = 0;
        return (fs_vfs_node_t *)0;
    }
    nx = ntfs_nx(root);
    if (nx) {
        nx->path[0] = '/';
        nx->path[1] = 0;
    }
    strcpy(root->name, "/");
    return root;
}

static int fs_ntfs_unmount_fn(fs_vfs_node_t *root)
{
    fs_ntfs_node_t *nx = ntfs_nx(root);
    if (!nx) return -1;
    if (nx->m && nx->m->vol) {
        oc_ntfs_umount(nx->m->vol);
        nx->m->vol = (oc_ntfs_vol_t *)0;
        nx->m->used = 0;
    }
    kfree(nx);
    root->private = (void *)0;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Registration                                                       */
/* ------------------------------------------------------------------ */

void fs_ntfs_init(void)
{
    memset(g_ntfs_mounts, 0, sizeof(g_ntfs_mounts));

    g_ntfs_fs_ops.mount   = fs_ntfs_mount_fn;
    g_ntfs_fs_ops.unmount = fs_ntfs_unmount_fn;

    g_ntfs_file_ops.open  = ntfs_open;
    g_ntfs_file_ops.read  = ntfs_read;
    g_ntfs_file_ops.write = ntfs_write;
    g_ntfs_file_ops.seek  = ntfs_seek;
    g_ntfs_file_ops.close = ntfs_close;
    g_ntfs_file_ops.stat  = ntfs_stat;

    g_ntfs_dir_ops.mkdir   = ntfs_mkdir;
    g_ntfs_dir_ops.rmdir   = ntfs_rmdir;
    g_ntfs_dir_ops.readdir = ntfs_readdir;
    g_ntfs_dir_ops.lookup  = ntfs_lookup;
    g_ntfs_dir_ops.unlink  = ntfs_unlink;
    g_ntfs_dir_ops.rename  = ntfs_rename;
    g_ntfs_dir_ops.create  = ntfs_create;
    g_ntfs_dir_ops.link    = (int (*)(fs_vfs_node_t *, const char *,
                                      fs_vfs_node_t *))0;
    g_ntfs_dir_ops.symlink = (int (*)(fs_vfs_node_t *, const char *,
                                      const char *))0;
    g_ntfs_dir_ops.readlink = (int (*)(fs_vfs_node_t *, char *, int))0;

    memset(&g_ntfs_fs_type, 0, sizeof(g_ntfs_fs_type));
    strncpy(g_ntfs_fs_type.name, "ntfs", sizeof(g_ntfs_fs_type.name) - 1);
    g_ntfs_fs_type.fs_ops   = &g_ntfs_fs_ops;
    g_ntfs_fs_type.file_ops = &g_ntfs_file_ops;
    g_ntfs_fs_type.dir_ops  = &g_ntfs_dir_ops;
    g_ntfs_fs_type.case_insensitive = 1;

    fs_vfs_register_fs("ntfs", &g_ntfs_fs_ops, &g_ntfs_file_ops,
                       &g_ntfs_dir_ops);
    /* NTFS name collation is case-insensitive, like FAT/exFAT. */
    fs_vfs_set_fs_case_insensitive("ntfs", 1);
}
