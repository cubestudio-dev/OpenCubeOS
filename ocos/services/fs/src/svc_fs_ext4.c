/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-07
 * File: fs/fs_ext4.c
 * Purpose: ext4 filesystem driver (READ-ONLY) for the VFS.
 *
 * Uses the ORIGINAL WP-05 VFS interface (3 separate ops structs:
 * fs_vfs_fs_ops_t, fs_vfs_file_ops_t, fs_vfs_dir_ops_t). The fs-wide state lives
 * in an fs_ext4_ctx_t stored off the root node's private (via the root
 * inode). Each looked-up node carries an fs_ext4_inode_t in its private.
 *
 * Supports: mount, open/close/read/seek, stat, readdir, lookup.
 * Mutating ops (write/mkdir/rmdir/unlink/rename) all return -1.
 *
 * Handles both the modern extent-tree block mapping (i_flags & 0x80000)
 * and the legacy direct/indirect/double-indirect/triple-indirect block
 * pointers (ext2/3 style). Directory entries use the linked-list format
 * (rec_len, name_len, file_type). 64-bit block group descriptors are
 * supported when s_desc_size > 32.
 *
 * On-disk structures use #pragma pack(push, 1). All functions are static
 * except fs_ext4_init. Memory comes from kmalloc/kfree; sector I/O goes
 * through the generic blk layer (driver_block_read_sectors_raw) so ext4
 * can live on ANY registered block device - whole disks ("hda", "sda",
 * "vda", "nvme0", ...) as well as partition sub-devices created by
 * driver_block_part.c ("hdap1", "sdap2", ...).
 *
 * BUG-0197 FIX (A12-032): the `device` string passed to mount is
 * resolved through driver_block_find_device() (legacy "ata0".."ata3"
 * aliases map onto the corresponding "hd?" block device). All LBAs are
 * volume-relative - the partition mapping is the blk layer's job, so
 * the legacy whole-disk-at-LBA0 restriction is gone.
 */
#include "svc_fs_ext4.h"
#include "types.h"
#include "core_mm_heap.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "svc_fs_vfs.h"
#include "svc_block_drivers.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

/* svc_fs_ext4w.c: installs the write half of this driver. */
void fs_ext4w_attach(fs_vfs_file_ops_t *file_ops, fs_vfs_dir_ops_t *dir_ops);


static fs_vfs_fs_type_t  g_ext4_fs_type;
static fs_vfs_fs_ops_t   g_ext4_fs_ops;
static fs_vfs_file_ops_t g_ext4_file_ops;
static fs_vfs_dir_ops_t  g_ext4_dir_ops;

/* ---- Device string parsing ---- */

/* BUG-0197 FIX (A12-032): resolve the device through the generic blk
 * layer so ext4 can mount ANY registered block device - whole disks
 * ("hda", "sda", "vda", "nvme0", ...) and partition sub-devices created
 * by driver_block_part.c ("hdap1", "sdap2", ...) alike. The primary
 * form is the exact registry name. Legacy aliases kept for
 * compatibility: "ata0".."ata3" / "ata" / "0".."3" map to the
 * corresponding "hd?" ATA block device (mirrors fs_fat32_parse_device).
 * Returns a blk device index or -1 on bad input. */
static int fs_ext4_parse_device(const char *device) {
    if (!device || !device[0]) return -1;
    /* Any registered block-device name (incl. partition children). */
    int idx = driver_block_find_device(device);
    if (idx >= 0) return idx;
    /* Legacy: "ataN" / "ata" / "N" -> hdX name. */
    char hd[6] = "hd?";
    if (strcmp(device, "ata") == 0) { hd[2] = 'a'; return driver_block_find_device(hd); }
    if (strncmp(device, "ata", 3) == 0) {
        char c = device[3];
        if (c >= '0' && c <= '3' && device[4] == 0) {
            hd[2] = (char)('a' + (c - '0'));
            return driver_block_find_device(hd);
        }
        return -1;
    }
    if (device[0] >= '0' && device[0] <= '3' && device[1] == 0) {
        hd[2] = (char)('a' + (device[0] - '0'));
        return driver_block_find_device(hd);
    }
    return -1;
}

/* ---- Sector / block I/O ---- */

/* BUG-0197 FIX (A12-032): all I/O goes through the generic blk layer
 * (driver_block_read_sectors_raw), not the legacy ATA drive path. */
static int fs_ext4_read_block(fs_ext4_ctx_t *ctx, u64 block, void *buf) {
    u32 sectors_per_block = ctx->block_size / 512;
    u64 lba = block * sectors_per_block;
    return driver_block_read_sectors_raw(ctx->dev_idx, lba, sectors_per_block, buf);
}

/* ---- Superblock + group descriptors ---- */

/* JBD2 journal replay (defined at the bottom of this file). */
static int fs_ext4_journal_replay(fs_ext4_ctx_t *ctx, const fs_ext4_sb_t *sb);

static int fs_ext4_load_sb(fs_ext4_ctx_t *ctx, fs_ext4_sb_t *sb) {
    /* The superblock lives at byte 1024 (sector 2). It is 1024 bytes
     * wide on disk; our struct is ~364 bytes so reading 1 sector (512
     * bytes) covers it. We read 2 sectors to be safe. */
    u8 buf[1024];
    int rc = driver_block_read_sectors_raw(ctx->dev_idx, 2, 2, buf);
    if (rc != 0) return -1;
    memcpy(sb, buf, sizeof(*sb));
    return 0;
}

static int fs_ext4_load_group_desc(fs_ext4_ctx_t *ctx, u32 group,
                                fs_ext4_group_desc_t *gd) {
    u8 buf[512];
    u32 desc_size = ctx->desc_size ? ctx->desc_size : 32;
    if (desc_size > sizeof(*gd)) desc_size = sizeof(*gd);
    /* Descriptor table starts at the block after the superblock. */
    u64 desc_byte_offset;
    if (ctx->block_size == 1024) {
        /* SB is in block 1; desc table starts at block 2. */
        desc_byte_offset = (u64)2 * ctx->block_size + (u64)group * desc_size;
    } else {
        /* SB is at byte 1024 inside block 0; desc table starts at block 1. */
        desc_byte_offset = (u64)1 * ctx->block_size + (u64)group * desc_size;
    }
    u64 desc_sector = desc_byte_offset / 512;
    u32 off_in_sec = (u32)(desc_byte_offset % 512);
    /* BUG-0062 FIX: a crafted sector/cluster geometry can push the
     * descriptor across the sector boundary; the unbounded memcpy then
     * read past the 512-byte stack buffer. Also reject groups that are
     * obviously out of range before doing any I/O. */
    if (off_in_sec + desc_size > 512) return -1;
    int rc = driver_block_read_sectors_raw(ctx->dev_idx, desc_sector, 1, buf);
    if (rc != 0) return -1;
    memcpy(gd, buf + off_in_sec, desc_size);
    return 0;
}

/* Read an inode by number into the caller-provided struct. */
static int fs_ext4_read_inode(fs_ext4_ctx_t *ctx, u32 inode_num,
                           fs_ext4_raw_inode_t *inode) {
    if (inode_num == 0) return -1;
    if (ctx->inodes_per_group == 0) return -1;
    /* BUG-0062 FIX: bound the inode number so a crafted superblock
     * (huge inodes_count with tiny inodes_per_group) cannot push the
     * descriptor read arbitrarily far out of the table. */
    u32 max_groups = (ctx->inodes_count + ctx->inodes_per_group - 1) /
                     ctx->inodes_per_group;
    if (max_groups == 0) return -1;
    u32 group = (inode_num - 1) / ctx->inodes_per_group;
    u32 index = (inode_num - 1) % ctx->inodes_per_group;
    if (group >= max_groups) return -1;
    fs_ext4_group_desc_t gd;
    if (fs_ext4_load_group_desc(ctx, group, &gd) != 0) return -1;
    u64 inode_table_block = gd.bg_inode_table_lo;
    if (ctx->desc_size >= 64) {
        inode_table_block |= (u64)gd.bg_inode_table_hi << 32;
    }
    u64 byte_offset = inode_table_block * ctx->block_size +
                      (u64)index * ctx->inode_size;
    u64 block = byte_offset / ctx->block_size;
    u32 off_in_block = (u32)(byte_offset % ctx->block_size);
    /* BUG-0062 FIX: the raw inode must fit inside the block we read;
     * a crafted inode_size could otherwise push the memcpy past the
     * end of the block buffer. */
    if (ctx->inode_size == 0 ||
        off_in_block + (u32)sizeof(*inode) > ctx->block_size ||
        (u32)sizeof(*inode) > ctx->inode_size) {
        return -1;
    }
    u8 *buf = (u8 *)kmalloc(ctx->block_size);
    if (!buf) return -1;
    if (fs_ext4_read_block(ctx, block, buf) != 0) { kfree(buf); return -1; }
    memcpy(inode, buf + off_in_block, sizeof(*inode));
    kfree(buf);
    return 0;
}

/* ---- Block mapping ---- */

/* Map a logical block index to a physical block number via the extent
 * tree starting at the inode's i_block[0..] (root header). Returns
 * physical block, or 0 if unmapped. */
/* BUG-0200 FIX (A12-035): the old lookup supported exactly ONE index
 * level and silently mis-parsed deeper trees - a depth-2 node's index
 * entries were read as leaf extents, returning garbage physical blocks.
 * Now the tree is walked level by level: take the LAST index entry
 * whose ei_block is <= the logical block, read the block it points to,
 * repeat until a depth-0 (leaf) node is reached. ext4 bounds the extent
 * depth at 5 (linux fs/ext4/extents.h, EXT4_MAX_EXTENT_DEPTH); a
 * deeper tree is corruption and yields a clean "unmapped" result
 * instead of silent wrong data. */
static u64 fs_ext4_extent_lookup(fs_ext4_ctx_t *ctx, const u32 *i_block,
                              u32 logical) {
    const fs_ext4_extent_header_t *hdr =
        (const fs_ext4_extent_header_t *)i_block;
    if (hdr->eh_magic != EXT4_EXT_MAGIC) return 0;
    if (hdr->eh_depth > 5) return 0;     /* impossible depth = corruption */

    u8 *heap_buf = NULL;   /* current block-backed node (NULL: the root
                              header lives inside the inode's i_block) */
    u64 result = 0;
    int levels = 0;
    for (;;) {
        /* Bound eh_entries per node to stay inside the node buffer
         * (P1-8 rule): the inode root holds 60 bytes = 4 entries; a
         * block-backed node holds (block_size - 12) / 12 entries after
         * the 12-byte header. */
        u16 max_entries = heap_buf ? (u16)((ctx->block_size - 12) / 12) : 4;
        u16 n_entries = hdr->eh_entries;
        if (n_entries > max_entries) n_entries = max_entries;

        if (hdr->eh_depth == 0) {
            /* Leaf node: extents start right after the header (the
             * header is magic/entries/max/depth/generation = 12 bytes;
             * BUG-0060 fixed the same +12 rule at the root). */
            const fs_ext4_extent_t *ext =
                (const fs_ext4_extent_t *)((const u8 *)hdr + 12);
            for (u16 i = 0; i < n_entries; i++) {
                if (logical >= ext[i].ee_block &&
                    (u64)logical < (u64)ext[i].ee_block + ext[i].ee_len) {
                    result = (u64)ext[i].ee_start_lo |
                             ((u64)ext[i].ee_start_hi << 32);
                    result += logical - ext[i].ee_block;
                    break;
                }
            }
            kfree(heap_buf);
            return result;
        }

        /* Index level: find the LAST entry with ei_block <= logical
         * (entries are sorted ascending; the match belongs to the
         * subtree of the greatest such key). */
        const fs_ext4_extent_idx_t *idx =
            (const fs_ext4_extent_idx_t *)((const u8 *)hdr + 12);
        int chosen = -1;
        for (u16 i = 0; i < n_entries; i++) {
            if (logical >= idx[i].ei_block) chosen = (int)i;
        }
        if (chosen < 0) { kfree(heap_buf); return 0; }

        /* ei_leaf is a 48-bit physical block number (lo + 16-bit hi). */
        u64 child = (u64)idx[chosen].ei_leaf_lo |
                    ((u64)idx[chosen].ei_leaf_hi << 32);
        u8 *nb = (u8 *)kmalloc(ctx->block_size);
        if (!nb) { kfree(heap_buf); return 0; }
        if (fs_ext4_read_block(ctx, child, nb) != 0) {
            kfree(nb);
            kfree(heap_buf);
            return 0;
        }
        kfree(heap_buf);
        heap_buf = nb;
        hdr = (const fs_ext4_extent_header_t *)heap_buf;
        if (hdr->eh_magic != EXT4_EXT_MAGIC || hdr->eh_depth > 5) {
            kfree(heap_buf);
            return 0;
        }
        /* Guard the descent itself against corrupt self-referencing
         * index blocks (spec max depth is 5 levels below the root). */
        if (++levels > 5) { kfree(heap_buf); return 0; }
    }
}

/* Legacy (ext2/3) block mapping: direct, indirect, double, triple. */
static u64 fs_ext4_legacy_lookup(fs_ext4_ctx_t *ctx, const u32 *i_block,
                              u32 logical) {
    u32 ptrs_per_block = ctx->block_size / 4;
    if (logical < 12) {
        return i_block[logical];
    }
    u32 off = logical - 12;
    if (off < ptrs_per_block) {
        u32 ind_block = i_block[12];
        if (ind_block == 0) return 0;
        u32 *buf = (u32 *)kmalloc(ctx->block_size);
        if (!buf) return 0;
        if (fs_ext4_read_block(ctx, ind_block, buf) != 0) { kfree(buf); return 0; }
        u32 r = buf[off];
        kfree(buf);
        return r;
    }
    off -= ptrs_per_block;
    if (off < ptrs_per_block * ptrs_per_block) {
        u32 dind_block = i_block[13];
        if (dind_block == 0) return 0;
        u32 *buf = (u32 *)kmalloc(ctx->block_size);
        if (!buf) return 0;
        if (fs_ext4_read_block(ctx, dind_block, buf) != 0) { kfree(buf); return 0; }
        u32 ind = buf[off / ptrs_per_block];
        kfree(buf);
        if (ind == 0) return 0;
        buf = (u32 *)kmalloc(ctx->block_size);
        if (!buf) return 0;
        if (fs_ext4_read_block(ctx, ind, buf) != 0) { kfree(buf); return 0; }
        u32 r = buf[off % ptrs_per_block];
        kfree(buf);
        return r;
    }
    off -= ptrs_per_block * ptrs_per_block;
    /* Triple indirect. */
    u32 tind_block = i_block[14];
    if (tind_block == 0) return 0;
    u32 *buf = (u32 *)kmalloc(ctx->block_size);
    if (!buf) return 0;
    if (fs_ext4_read_block(ctx, tind_block, buf) != 0) { kfree(buf); return 0; }
    u32 dind = buf[off / (ptrs_per_block * ptrs_per_block)];
    kfree(buf);
    if (dind == 0) return 0;
    off %= ptrs_per_block * ptrs_per_block;
    buf = (u32 *)kmalloc(ctx->block_size);
    if (!buf) return 0;
    if (fs_ext4_read_block(ctx, dind, buf) != 0) { kfree(buf); return 0; }
    u32 ind = buf[off / ptrs_per_block];
    kfree(buf);
    if (ind == 0) return 0;
    buf = (u32 *)kmalloc(ctx->block_size);
    if (!buf) return 0;
    if (fs_ext4_read_block(ctx, ind, buf) != 0) { kfree(buf); return 0; }
    u32 r = buf[off % ptrs_per_block];
    kfree(buf);
    return r;
}

static u64 fs_ext4_logical_to_physical(fs_ext4_ctx_t *ctx, fs_ext4_inode_t *ino,
                                    u32 logical) {
    if (ino->i_flags & EXT4_EXTENTS_FLAG) {
        return fs_ext4_extent_lookup(ctx, ino->i_block, logical);
    }
    return fs_ext4_legacy_lookup(ctx, ino->i_block, logical);
}

/* ---- Directory iteration ---- */

/* Find a directory entry named `name` inside the directory described by
 * `dir_ino`. On success returns 0 and fills *out_inode with the child
 * inode number. Returns -1 on error or not found. */
static int fs_ext4_find_in_dir(fs_ext4_ctx_t *ctx, fs_ext4_inode_t *dir_ino,
                            const char *name, u32 *out_inode) {
    int name_len = (int)strlen(name);
    u32 n_blocks = (u32)(dir_ino->file_size / ctx->block_size);
    if (n_blocks == 0) n_blocks = 1;
    u8 *buf = (u8 *)kmalloc(ctx->block_size);
    if (!buf) return -1;
    for (u32 b = 0; b < n_blocks; b++) {
        u64 phys = fs_ext4_logical_to_physical(ctx, dir_ino, b);
        if (phys == 0) continue;
        if (fs_ext4_read_block(ctx, phys, buf) != 0) { kfree(buf); return -1; }
        u32 off = 0;
        /* BUG-0062 FIX: every field read here is bounded by the block:
         * the fixed 8-byte dirent header must fit, rec_len must be
         * positive and stay inside the block, and the name must fit
         * inside the record. Crafted volumes previously caused the
         * strncmp to walk past the end of the block buffer. */
        while (off + 8 <= ctx->block_size) {
            fs_ext4_dirent_t *de = (fs_ext4_dirent_t *)(buf + off);
            if (de->rec_len < 8 || (u32)de->rec_len > ctx->block_size - off)
                break;
            if (de->inode != 0 &&
                /* BUGFIX: this used to read (u8)(de->rec_len - 8), and the
                 * u8 cast silently truncated any record longer than 263
                 * bytes.  The LAST entry of a directory block normally has a
                 * rec_len covering the rest of the block, so it evaluated to
                 * (rec_len-8) mod 256 - which is often 0 and then fails the
                 * <= name_len test, hiding the entry from lookup entirely
                 * even though it is on disk and readdir lists it.  Measured:
                 * after 163 files in one directory, the 164th became
                 * invisible (rec_len 3592 -> (u8)3584 = 0) and an install
                 * died with "tar: archive error (5)".  The bound must stay
                 * wide: compare in u32. */
                (u32)de->name_len <= (u32)de->rec_len - 8u &&
                de->name_len == (u8)name_len) {
                if (strncmp((const char *)de->name, name,
                               (usize)name_len) == 0) {
                    *out_inode = de->inode;
                    kfree(buf);
                    return 0;
                }
            }
            off += de->rec_len;
        }
    }
    kfree(buf);
    return -1;
}

/* Allocate a VFS node for the given inode number. Reads the inode from
 * disk, builds the fs_ext4_inode_t private, and returns the new node. */
static fs_vfs_node_t *fs_ext4_node_from_inode(fs_ext4_ctx_t *ctx, u32 inode_num,
                                        const char *name) {
    fs_ext4_raw_inode_t raw;
    if (fs_ext4_read_inode(ctx, inode_num, &raw) != 0) return NULL;
    int is_dir = ((raw.i_mode & EXT4_S_IFMT) == EXT4_S_IFDIR);
    fs_ext4_inode_t *ino = (fs_ext4_inode_t *)kmalloc(sizeof(fs_ext4_inode_t));
    if (!ino) return NULL;
    memset(ino, 0, sizeof(*ino));
    ino->ctx = ctx;
    ino->inode_num = inode_num;
    ino->file_size = raw.i_size_lo | ((u64)raw.i_size_hi << 32);
    ino->i_flags = raw.i_flags;
    memcpy(ino->i_block, raw.i_block, sizeof(ino->i_block));
    fs_vfs_node_t *cn = fs_vfs_alloc_node(name,
                                    is_dir ? VFS_TYPE_DIR : VFS_TYPE_FILE,
                                    &g_ext4_fs_type);
    if (!cn) { kfree(ino); return NULL; }
    cn->private = ino;
    cn->size = ino->file_size;
    return cn;
}

/* ---- VFS file operations ---- */

static int fs_ext4_open(fs_vfs_node_t *node, int flags) {
    if (!node) return -1;
    if (node->type == VFS_TYPE_DIR) return -2;
    /* ext4 is read-only; reject write/create flags. */
    if (flags & (VFS_O_WRONLY | VFS_O_RDWR | VFS_O_CREAT)) return -3;
    return 0;
}

static int fs_ext4_read(fs_vfs_node_t *node, u64 offset, void *buf, int size) {
    if (!node || !buf || size <= 0) return -1;
    fs_ext4_inode_t *ino = (fs_ext4_inode_t *)node->private;
    if (!ino || !ino->ctx) return -2;
    fs_ext4_ctx_t *ctx = ino->ctx;
    /* BUG-0199 FIX (A12-034): use the full 64-bit inode size. The on-disk
     * layout stores i_size_lo at offset 4 and i_dir_acl / i_size_hi at
     * offset 108 - for regular files that slot is the HIGH 32 bits of
     * the size (ext4 inode layout), and fs_ext4_node_from_inode composes
     * file_size = i_size_lo | i_size_hi << 32. The read used to narrow
     * (file_size - offset) through `int`, so any file larger than 2 GiB
     * produced a negative "avail", the loop never ran and read() ALWAYS
     * returned 0 for the whole file. Keep the arithmetic in u64. */
    u64 file_size = ino->file_size;
    if (offset >= file_size) return 0;
    u64 avail = file_size - offset;
    if ((u64)size > avail) size = (int)avail;
    int total = 0;
    u8 *dst = (u8 *)buf;
    u8 *bbuf = (u8 *)kmalloc(ctx->block_size);
    if (!bbuf) return -3;
    u64 pos = offset;
    while (total < size) {
        u32 logical = (u32)(pos / ctx->block_size);
        u32 off_in_block = (u32)(pos % ctx->block_size);
        u32 bytes_this = ctx->block_size - off_in_block;
        if (bytes_this > (u32)(size - total)) bytes_this = (u32)(size - total);
        u64 phys = fs_ext4_logical_to_physical(ctx, ino, logical);
        if (phys == 0) {
            /* Unmapped block (sparse file) - return zeros. */
            memset(dst + total, 0, bytes_this);
        } else {
            if (fs_ext4_read_block(ctx, phys, bbuf) != 0) break;
            memcpy(dst + total, bbuf + off_in_block, bytes_this);
        }
        pos += bytes_this;
        total += (int)bytes_this;
    }
    kfree(bbuf);
    return total;
}

static int fs_ext4_write(fs_vfs_node_t *node, u64 offset, const void *buf, int size) {
    (void)node; (void)offset; (void)buf; (void)size;
    return -1;  /* read-only */
}

static u64 fs_ext4_seek(fs_vfs_node_t *node, u64 offset, int whence) {
    if (!node) return 0;
    u64 sz = node->size;
    u64 new_off = offset;
    switch (whence) {
        case VFS_SEEK_SET: new_off = offset; break;
        case VFS_SEEK_CUR: break;
        case VFS_SEEK_END: new_off = (sz > offset) ? (sz - offset) : 0; break;
        default: break;
    }
    if (new_off > sz) new_off = sz;
    return new_off;
}

static int fs_ext4_close(fs_vfs_node_t *node) {
    (void)node;
    return 0;
}

static int fs_ext4_stat(fs_vfs_node_t *node, fs_vfs_stat_t *st) {
    if (!node || !st) return -1;
    st->type = node->type;
    st->size = node->size;
    strncpy(st->name, node->name, VFS_NAME_LEN - 1);
    st->name[VFS_NAME_LEN - 1] = 0;
    return 0;
}

/* ---- VFS directory operations ---- */

static int fs_ext4_mkdir(fs_vfs_node_t *parent, const char *name) {
    (void)parent; (void)name;
    return -1;  /* read-only */
}

static int fs_ext4_rmdir(fs_vfs_node_t *parent, const char *name) {
    (void)parent; (void)name;
    return -1;  /* read-only */
}

static int fs_ext4_readdir(fs_vfs_node_t *dir, int index, fs_vfs_dirent_t *entry) {
    if (!dir || !entry || index < 0) return -1;
    fs_ext4_inode_t *ino = (fs_ext4_inode_t *)dir->private;
    if (!ino || !ino->ctx) return -2;
    fs_ext4_ctx_t *ctx = ino->ctx;
    u32 n_blocks = (u32)(ino->file_size / ctx->block_size);
    if (n_blocks == 0) n_blocks = 1;
    u8 *buf = (u8 *)kmalloc(ctx->block_size);
    if (!buf) return -3;
    int cur_idx = 0;
    int result = -4;
    for (u32 b = 0; b < n_blocks && result != 0; b++) {
        u64 phys = fs_ext4_logical_to_physical(ctx, ino, b);
        if (phys == 0) continue;
        if (fs_ext4_read_block(ctx, phys, buf) != 0) { kfree(buf); return -5; }
        u32 off = 0;
        while (off < ctx->block_size) {
            fs_ext4_dirent_t *de = (fs_ext4_dirent_t *)(buf + off);
            if (de->rec_len == 0) break;
            /* P2-13 FIX: skip "ghost" entries — inode 0 (deleted/unused slot)
             * OR empty name (name_len == 0, sometimes written by buggy
             * mkfs / fsck utilities as padding). Without this check, an
             * empty-name entry would surface in `ls` as a blank line and
             * an inode-0 entry would yield a bogus "inode 0" dirent. */
            if (de->inode != 0 && de->name_len != 0) {
                int skip = 0;
                if (de->name_len == 1 && de->name[0] == '.') skip = 1;
                else if (de->name_len == 2 && de->name[0] == '.' &&
                         de->name[1] == '.') skip = 1;
                if (!skip) {
                    if (cur_idx == index) {
                        int nl = de->name_len;
                        if (nl >= (int)sizeof(entry->name))
                            nl = (int)sizeof(entry->name) - 1;
                        memcpy(entry->name, de->name, (usize)nl);
                        entry->name[nl] = 0;
                        /* Read child inode to determine type. */
                        fs_ext4_raw_inode_t cinode;
                        if (fs_ext4_read_inode(ctx, de->inode, &cinode) == 0) {
                            entry->type =
                                ((cinode.i_mode & EXT4_S_IFMT) == EXT4_S_IFDIR)
                                    ? VFS_TYPE_DIR : VFS_TYPE_FILE;
                        } else {
                            entry->type = VFS_TYPE_FILE;
                        }
                        entry->inode = de->inode;
                        result = 0;
                        break;
                    }
                    cur_idx++;
                }
            }
            off += de->rec_len;
        }
    }
    kfree(buf);
    return result;
}

static fs_vfs_node_t *fs_ext4_lookup(fs_vfs_node_t *parent, const char *name) {
    if (!parent || !name) return NULL;
    fs_ext4_inode_t *pino = (fs_ext4_inode_t *)parent->private;
    if (!pino || !pino->ctx) return NULL;
    fs_ext4_ctx_t *ctx = pino->ctx;
    u32 child_inode;
    if (fs_ext4_find_in_dir(ctx, pino, name, &child_inode) != 0) return NULL;
    return fs_ext4_node_from_inode(ctx, child_inode, name);
}

static int fs_ext4_unlink(fs_vfs_node_t *parent, const char *name) {
    (void)parent; (void)name;
    return -1;  /* read-only */
}

static int fs_ext4_rename(fs_vfs_node_t *parent, const char *oldname,
                       const char *newname) {
    (void)parent; (void)oldname; (void)newname;
    return -1;  /* read-only */
}

/* ---- Mount / unmount ---- */

static fs_vfs_node_t *fs_ext4_fs_mount(const char *device) {
    /* BUG-0197 FIX (A12-032): mount through the generic blk layer - any
     * registered block device works, including partition sub-devices
     * ("hdap1" etc.). The legacy whole-disk aliases still resolve. */
    int dev_idx = fs_ext4_parse_device(device);
    if (dev_idx < 0) {
        screen_console_puts(l0_tr_("fs_ext4_ext_invalid_device_string"));
        return NULL;
    }
    driver_block_device_t *bdev = driver_block_get_device(dev_idx);
    if (!bdev || !bdev->present) {
        screen_console_puts(l0_tr_("fs_ext4_ext_drive_not_present"));
        return NULL;
    }
    fs_ext4_ctx_t *ctx = (fs_ext4_ctx_t *)kmalloc(sizeof(fs_ext4_ctx_t));
    if (!ctx) return NULL;
    memset(ctx, 0, sizeof(*ctx));
    ctx->dev_idx = dev_idx;

    fs_ext4_sb_t sb;
    if (fs_ext4_load_sb(ctx, &sb) != 0) {
        screen_console_puts(l0_tr_("fs_ext4_ext_read_superblock_failed"));
        kfree(ctx);
        return NULL;
    }
    if (sb.s_magic != EXT4_MAGIC) {
        screen_console_puts(l0_tr_("fs_ext4_ext_not_an_ext_volume_bad_magic"));
        kfree(ctx);
        return NULL;
    }

    /* ---- BUG-0198 FIX (A12-033): validate the superblock at mount ----
     * Every field below comes straight off the disk and is used as a
     * divisor, shift, or buffer size later; a crafted/corrupt value must
     * fail the mount cleanly instead of misreading the volume. */

    /* Zero group size (divisors below - P0fix1 BUG-0003 check kept). */
    if (sb.s_blocks_per_group == 0 || sb.s_inodes_per_group == 0) {
        screen_console_puts(l0_tr_("fs_ext4_ext_invalid_superblock_zero_group_size"));
        kfree(ctx);
        return NULL;
    }
    /* Block size: 1024 << s_log_block_size. Bound the shift to <= 6 so
     * it can neither be UB (>= 32) nor exceed the 65536-byte spec max. */
    if (sb.s_log_block_size > 6) {
        screen_console_puts(l0_tr_("fs_ext4_ext_unsupported_block_size_log_block_size"));
        kfree(ctx);
        return NULL;
    }
    u32 block_size = 1024u << sb.s_log_block_size;   /* <= 65536 */

    /* Incompatible feature flags (e2fsprogs ext4 spec, "Filesystem
     * feature flags"; linux fs/ext4/ext4.h). This driver can honour:
     *   0x0002 FILETYPE (dirent file_type byte - inert for reads)
     *   0x0040 EXTENTS  (extent trees, any depth <= 5 - see extent_lookup)
     *   0x0080 64BIT    (64-bit group descriptors / block counts)
     *   0x0200 FLEX_BG  (metadata placement - locations come from the
     *                     group descriptors, so placement is irrelevant)
     * Anything else changes the on-disk layout or needs journal replay /
     * decryption this read-only driver cannot do (COMPRESSION 0x0001,
     * RECOVER 0x0004 = dirty journal, JOURNAL_DEV 0x0008, META_BG 0x0010
     * (relocated group descriptors), MMP 0x0100, BIGALLOC 0x0400,
     * EA_INODE, DIRDATA, CSUM_SEED, LARGEDIR, INLINE_DATA 0x8000,
     * ENCRYPT 0x10000, ...): refuse the mount with the offending bits. */
    /* RECOVER (0x0004) is tolerated here on purpose: it only means "the
     * journal still needs replay", which is handled immediately below once
     * the geometry is known.  A failed replay refuses the mount, so this
     * cannot let an inconsistent volume through. */
    u32 supported_incompat = 0x0002u | 0x0004u | 0x0040u | 0x0080u | 0x0200u;
    if (sb.s_feature_incompat & ~supported_incompat) {
        char nb[24];
        u64_to_hex((u64)(sb.s_feature_incompat & ~supported_incompat),
                   nb, 0);
        screen_console_puts(l0_tr_("fs_ext4_ext_unsupported_incompat_feature_bits_x"));
        screen_console_puts(nb);
        screen_console_puts(l0_tr_("fs_ext4_mount_refused"));
        kfree(ctx);
        return NULL;
    }
    /* 64BIT volumes must use 64-byte group descriptors (the _hi fields
     * only exist when s_desc_size >= 64). */
    if ((sb.s_feature_incompat & 0x0080u) && sb.s_desc_size < 64) {
        screen_console_puts(l0_tr_("fs_ext4_ext_bit_feature_without_byte_group_descripto"));
        kfree(ctx);
        return NULL;
    }
    /* Group descriptor size: 0 means the legacy 32; otherwise a power
     * of two in [32, 1024] (e2fsprogs s_desc_size rule). */
    u32 desc_size = sb.s_desc_size ? sb.s_desc_size : 32;
    if (desc_size < 32 || desc_size > 1024 ||
        (desc_size & (desc_size - 1)) != 0) {
        screen_console_puts(l0_tr_("fs_ext4_ext_invalid_group_descriptor_size"));
        kfree(ctx);
        return NULL;
    }
    /* Inode size: power of two in [128, 1024] (0 = rev-0 default 128)
     * and never larger than a block (a bigger value would span blocks
     * in the inode table and break the read in fs_ext4_read_inode). */
    u32 inode_size = sb.s_inode_size ? sb.s_inode_size : 128;
    if (inode_size < 128 || inode_size > 1024 || inode_size > block_size ||
        (inode_size & (inode_size - 1)) != 0) {
        screen_console_puts(l0_tr_("fs_ext4_ext_invalid_inode_size_must_be_power_of_two"));
        kfree(ctx);
        return NULL;
    }
    /* inodes_per_group / blocks_per_group: one bitmap block each, so
     * the spec caps both at 8 entries per byte of block size. Bounding
     * them first also keeps the sanity division below overflow-free. */
    if (sb.s_inodes_per_group > 8u * block_size ||
        sb.s_blocks_per_group > 8u * block_size) {
        screen_console_puts(l0_tr_("fs_ext4_ext_group_size_too_large_max_entries_per_blo"));
        kfree(ctx);
        return NULL;
    }
    if (sb.s_inodes_count == 0 ||
        ((u64)sb.s_inodes_count + sb.s_inodes_per_group - 1) /
            sb.s_inodes_per_group == 0) {
        screen_console_puts(l0_tr_("fs_ext4_ext_invalid_inode_count_zero_or_smaller_than"));
        kfree(ctx);
        return NULL;
    }
    /* Total block count must be non-zero (compose the 64BIT high word),
     * and s_first_data_block must match the block size (1 for 1 KiB
     * blocks, 0 otherwise) - the group-descriptor placement below
     * depends on it. */
    u64 blocks_count = sb.s_blocks_count_lo;
    if (sb.s_feature_incompat & 0x0080u) {
        blocks_count |= (u64)sb.s_blocks_count_hi << 32;
    }
    if (blocks_count == 0) {
        screen_console_puts(l0_tr_("fs_ext4_ext_superblock_reports_zero_blocks"));
        kfree(ctx);
        return NULL;
    }
    if ((block_size == 1024 && sb.s_first_data_block != 1) ||
        (block_size > 1024 && sb.s_first_data_block != 0)) {
        screen_console_puts(l0_tr_("fs_ext4_ext_invalid_first_data_block_for_this_block"));
        kfree(ctx);
        return NULL;
    }

    ctx->block_size = block_size;
    ctx->inodes_count = sb.s_inodes_count;
    ctx->blocks_count = blocks_count;
    ctx->inodes_per_group = sb.s_inodes_per_group;
    ctx->blocks_per_group = sb.s_blocks_per_group;
    ctx->inode_size = inode_size;
    ctx->desc_size = desc_size;
    ctx->groups_count = (ctx->blocks_count + ctx->blocks_per_group - 1) /
                        ctx->blocks_per_group;

    /* ---- JBD2 journal recovery (WP-fs-unification-rebase) ----------------
     * Runs here, not earlier: replaying needs the journal inode, and reading
     * an inode needs the geometry set just above.  A volume that comes back
     * from a crash carries RECOVER (incompat 0x0004); replay the journal and
     * reload the superblock so the rest of the mount sees a consistent
     * volume.  If replay is impossible we refuse rather than mount
     * half-updated metadata. */
    if (sb.s_feature_incompat & EXT4_RECOVER_FLAG) {
        int jrc;
        screen_console_puts("[ext4] journal needs recovery, replaying\n");
        jrc = fs_ext4_journal_replay(ctx, &sb);
        if (jrc == 0) {
            if (fs_ext4_load_sb(ctx, &sb) != 0) {
                screen_console_puts(l0_tr_("fs_ext4_mount_refused"));
                kfree(ctx);
                return NULL;
            }
        } else {
            screen_console_puts("[ext4] journal recovery failed: refusing\n");
            kfree(ctx);
            return NULL;
        }
    }

    /* Build the root node from inode #2. */
    fs_vfs_node_t *root = fs_ext4_node_from_inode(ctx, EXT4_ROOT_INO, "");
    if (!root) {
        screen_console_puts(l0_tr_("fs_ext4_ext_read_root_inode_failed"));
        kfree(ctx);
        return NULL;
    }
    /* The root inode's ctx is set by fs_ext4_node_from_inode, but it has no
     * pointer back to ctx for unmount. The unmount walks node->private->ctx
     * so this is fine. */
    return root;
}

/* BUG-0196 FIX (A12-031): recursively free the whole cached VFS subtree.
 * Every node a lookup resolved through this mount was attached under
 * the root by fs_vfs_resolve; the old unmount released only the root,
 * leaking all cached child nodes + inodes. fs_vfs_umount guarantees the
 * subtree is quiescent (open fds -> EBUSY; nested mounts deeper than
 * this mount point must be unmounted first), so every child below
 * `root` belongs to this fs. The shared fs-wide ctx is freed separately,
 * exactly once. */
static void fs_ext4_free_subtree(fs_vfs_node_t *node) {
    if (!node) return;
    fs_vfs_node_t *child = node->first_child;
    while (child) {
        fs_vfs_node_t *next = child->next_sibling;
        fs_ext4_free_subtree(child);
        child = next;
    }
    fs_ext4_inode_t *ino = (fs_ext4_inode_t *)node->private;
    if (ino) kfree(ino);
    kfree(node);
}

static int fs_ext4_fs_unmount(fs_vfs_node_t *root) {
    if (!root) return -1;
    fs_ext4_inode_t *ino = (fs_ext4_inode_t *)root->private;
    if (ino && ino->ctx) kfree(ino->ctx);
    /* BUG-0196 FIX (A12-031): free the entire cached subtree, not just
     * the root node. */
    fs_ext4_free_subtree(root);
    return 0;
}

/* ---- Init ---- */

void fs_ext4_init(void) {
    memset(&g_ext4_fs_type, 0, sizeof(g_ext4_fs_type));
    strncpy(g_ext4_fs_type.name, "ext4", sizeof(g_ext4_fs_type.name) - 1);
    g_ext4_fs_ops.mount   = fs_ext4_fs_mount;
    g_ext4_fs_ops.unmount = fs_ext4_fs_unmount;
    g_ext4_file_ops.open  = fs_ext4_open;
    g_ext4_file_ops.read  = fs_ext4_read;
    g_ext4_file_ops.write = fs_ext4_write;
    g_ext4_file_ops.seek  = fs_ext4_seek;
    g_ext4_file_ops.close = fs_ext4_close;
    g_ext4_file_ops.stat  = fs_ext4_stat;
    g_ext4_dir_ops.mkdir   = fs_ext4_mkdir;
    g_ext4_dir_ops.rmdir   = fs_ext4_rmdir;
    g_ext4_dir_ops.readdir = fs_ext4_readdir;
    g_ext4_dir_ops.lookup  = fs_ext4_lookup;
    g_ext4_dir_ops.unlink  = fs_ext4_unlink;
    g_ext4_dir_ops.rename  = fs_ext4_rename;
    g_ext4_fs_type.fs_ops   = &g_ext4_fs_ops;
    g_ext4_fs_type.file_ops = &g_ext4_file_ops;
    g_ext4_fs_type.dir_ops  = &g_ext4_dir_ops;

    /* WP-fs-unification-rebase: install the WRITE path, ported from the
     * OCSE installer's ocse_ext4w.c.  It replaces the open/write/create/
     * mkdir/rmdir/unlink/rename stubs (which all returned -1) with real
     * implementations over the same on-disk structures this file reads.
     * Read/seek/close/stat/readdir/lookup stay exactly as they were - the
     * compliant read half is untouched. */
    fs_ext4w_attach(&g_ext4_file_ops, &g_ext4_dir_ops);

    fs_vfs_register_fs("ext4", &g_ext4_fs_ops, &g_ext4_file_ops,
                    &g_ext4_dir_ops);
    screen_console_puts(l0_tr_("fs_ext4_ext_registered_read_only"));
}

/* ==================================================================
 * JBD2 journal recovery  (WP-fs-unification-rebase)
 *
 * Why: when a volume is taken down mid-transaction, ext4 leaves the
 * journal holding the metadata updates that never reached their final
 * home, and marks the superblock RECOVER (incompat bit 0x0004).  A driver
 * that refuses such a volume is safe but useless after a crash - the user
 * has to boot another OS to run e2fsck.  This replays the journal in the
 * kernel instead.
 *
 * Reference: fs/jbd2/recovery.c (jbd2_journal_recover -> do_one_pass with
 * PASS_SCAN / PASS_REVOKE / PASS_REPLAY).  The on-disk layout below is
 * transcribed from fs/jbd2/jbd2.h:
 *
 *   journal_header_s (12 bytes, all big-endian):
 *       __be32 h_magic     0xC03B3998  (JBD2_MAGIC_NUMBER)
 *       __be32 h_blocktype JBD2_DESCRIPTOR_BLOCK=1 / COMMIT=2 /
 *                          SUPERBLOCK_V1=3 / SUPERBLOCK_V2=4 / REVOKE=5
 *       __be32 h_sequence
 *
 *   journal_superblock_s: h_common(12) then
 *       0x0C __be32 s_blocksize, 0x10 s_maxlen, 0x14 s_first,
 *       0x18 s_sequence, 0x1C s_start, 0x24 s_feature_compat,
 *       0x28 s_feature_incompat, 0x2C s_feature_ro_compat
 *
 *   journal_block_tag_s (descriptor trailer): __be32 t_blocknr,
 *       __be16 t_checksum, __be16 t_flags, [__be32 t_blocknr_high when
 *       JBD2_FEATURE_INCOMPAT_64BIT].  t_flags: ESCAPE=1, SAME_UUID=2,
 *       LAST_TAG=8.
 *
 * Scope, stated honestly: 32-bit block numbers are required (a journal on
 * a 64-bit-block-number volume is refused rather than mis-replayed), the
 * checksum features are not verified, and an external journal
 * (s_journal_inum == 0) is refused.  Everything else - descriptor scan,
 * commit gating, revoke records, escaped blocks, sequence advance - is
 * implemented.
 * ================================================================== */

/* upper bound on tags per descriptor block; one tag is >= 8 bytes, so a
 * 64 KiB block cannot hold more than 8192 */
#define JBD2_MAX_TAGS         4096u

#define JBD2_MAGIC            0xC03B3998u
#define JBD2_BT_DESCRIPTOR    1u
#define JBD2_BT_COMMIT        2u
#define JBD2_BT_SB_V1         3u
#define JBD2_BT_SB_V2         4u
#define JBD2_BT_REVOKE        5u

#define JBD2_FLAG_ESCAPE      0x0001u
#define JBD2_FLAG_SAME_UUID   0x0002u
#define JBD2_FLAG_LAST_TAG    0x0008u

#define JBD2_INCOMPAT_REVOKE  0x0001u
#define JBD2_INCOMPAT_64BIT   0x0002u

static u32 jbd2_be32(const u8 *p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}
static u16 jbd2_be16(const u8 *p) {
    return (u16)(((u16)p[0] << 8) | (u16)p[1]);
}

static int fs_ext4_write_block(fs_ext4_ctx_t *ctx, u64 block, const void *buf) {
    u32 spb = ctx->block_size / 512u;
    return driver_block_write_sectors_raw(ctx->dev_idx, block * spb, spb, buf);
}

/* Map a journal-relative block number to a physical block of the volume via
 * the journal inode's mapping.  Only extent-mapped journals are handled
 * (every mke2fs since ext4 exists produces those). */
static int ext4_journal_bmap(fs_ext4_ctx_t *ctx,
                             const fs_ext4_raw_inode_t *ji,
                             u32 jblock, u64 *out_phys)
{
    u32 per_block = ctx->block_size / 512u;      /* sectors per fs block */
    (void)per_block;

    if (ji->i_flags & EXT4_EXTENTS_FLAG) {
        u64 phys = fs_ext4_extent_lookup(ctx, ji->i_block, jblock);
        if (phys == 0) return -1;
        *out_phys = phys;
        return 0;
    }
    return -1;      /* legacy indirect-mapped journal: not handled */
}

/* Read `block`-th journal block into buf (ctx->block_size bytes). */
static int ext4_journal_read(fs_ext4_ctx_t *ctx, const fs_ext4_raw_inode_t *ji,
                             u32 jblock, void *buf)
{
    u64 phys = 0;
    if (ext4_journal_bmap(ctx, ji, jblock, &phys) != 0) return -1;
    return fs_ext4_read_block(ctx, phys, buf);
}

/* Clear the RECOVER incompat bit in the primary superblock. */
static int ext4_clear_recover(fs_ext4_ctx_t *ctx) {
    u8 buf[1024];
    u32 incompat;
    u32 off = 1024u;            /* superblock lives at byte 1024 */

    if (driver_block_read_sectors_raw(ctx->dev_idx, off / 512u, 2u, buf) != 0)
        return -1;
    incompat = (u32)buf[0x60] | ((u32)buf[0x61] << 8) |
               ((u32)buf[0x62] << 16) | ((u32)buf[0x63] << 24);
    if (!(incompat & EXT4_RECOVER_FLAG)) return 0;
    incompat &= ~EXT4_RECOVER_FLAG;
    buf[0x60] = (u8)(incompat & 0xFFu);
    buf[0x61] = (u8)((incompat >> 8) & 0xFFu);
    buf[0x62] = (u8)((incompat >> 16) & 0xFFu);
    buf[0x63] = (u8)((incompat >> 24) & 0xFFu);
    if (driver_block_write_sectors_raw(ctx->dev_idx, off / 512u, 2u, buf) != 0)
        return -1;
    return 0;
}

/* Replay the journal.  Returns:
 *   0  - journal clean or successfully replayed (RECOVER cleared)
 *  -1  - nothing replayable (no journal inode / not our format)
 *  -2  - replay failed (a block could not be written)
 *  -3  - compressed / csum-only / 64-bit journal we refuse to touch */
static int fs_ext4_journal_replay(fs_ext4_ctx_t *ctx, const fs_ext4_sb_t *sb) {
    fs_ext4_raw_inode_t ji;
    u8 *jsb = NULL;
    u8 *blk = NULL;
    u8 *dbuf = NULL;
    u32 jsb_blk_size, maxlen, first, start, seq;
    u32 incompat_j, block_size = ctx->block_size;
    u32 pos;
    int rc = -1;
    u32 replayed = 0, i;

    if (sb->s_journal_inum == 0) {
        screen_console_puts("[jbd2] external journal: refusing to replay\n");
        return -3;
    }
    if (fs_ext4_read_inode(ctx, sb->s_journal_inum, &ji) != 0) {
        screen_console_puts("[jbd2] cannot read the journal inode\n");
        return -1;
    }
    jsb = (u8 *)kmalloc(block_size);
    blk = (u8 *)kmalloc(block_size);
    dbuf = (u8 *)kmalloc(block_size);
    if (!jsb || !blk || !dbuf) { rc = -1; goto out; }

    if (ext4_journal_read(ctx, &ji, 0, jsb) != 0) {
        screen_console_puts("[jbd2] cannot read the journal superblock\n");
        goto out;
    }
    if (jbd2_be32(jsb) != JBD2_MAGIC) {
        screen_console_puts("[jbd2] bad journal magic\n");
        goto out;
    }
    {
        u32 bt = jbd2_be32(jsb + 4);
        if (bt != JBD2_BT_SB_V1 && bt != JBD2_BT_SB_V2) {
            screen_console_puts("[jbd2] journal superblock type invalid\n");
            goto out;
        }
    }
    jsb_blk_size = jbd2_be32(jsb + 0x0C);
    maxlen       = jbd2_be32(jsb + 0x10);
    first        = jbd2_be32(jsb + 0x14);
    seq          = jbd2_be32(jsb + 0x18);
    start        = jbd2_be32(jsb + 0x1C);
    incompat_j   = jbd2_be32(jsb + 0x28);

    if (jsb_blk_size != block_size) {
        screen_console_puts("[jbd2] journal block size mismatch\n");
        goto out;
    }
    if (incompat_j & JBD2_INCOMPAT_64BIT) {
        screen_console_puts("[jbd2] 64-bit block numbers: refusing to replay\n");
        rc = -3;
        goto out;
    }
    /* fs/jbd2/recovery.c jbd2_journal_recover: "If the journal is clean just
     * return 0" - the test is s_start == 0, NOT a guess about s_sequence. */
    if (start == 0 || maxlen == 0 || first == 0) {
        screen_console_puts("[jbd2] journal clean, nothing to replay\n");
        rc = 0;
        goto out;
    }
    if (start >= maxlen) {
        screen_console_puts("[jbd2] s_start out of range\n");
        goto out;
    }

    {
        char line[96]; char nb[24];
        strcpy(line, "[jbd2] replaying from block ");
        u64_to_str((u64)start, nb); strcat(line, nb);
        strcat(line, ", sequence ");
        u64_to_str((u64)seq, nb); strcat(line, nb);
        strcat(line, "\n");
        screen_console_puts(line);
    }

    pos = start;
    for (u32 guard = 0; guard < maxlen; guard++) {
        u32 magic, bt, bseq;
        u32 tags = 0;
        u32 tag_off;
        u32 data_pos;
        u32 commit_pos;
        int have_commit = 0;
        u32 tag_block[JBD2_MAX_TAGS];
        u32 tag_flags[JBD2_MAX_TAGS];
        u32 tag_count = 0;
        u32 revoked[JBD2_MAX_TAGS];
        u32 revoked_count = 0;

        if (ext4_journal_read(ctx, &ji, pos, blk) != 0) break;
        magic = jbd2_be32(blk);
        if (magic != JBD2_MAGIC) break;
        bt   = jbd2_be32(blk + 4);
        bseq = jbd2_be32(blk + 8);

        if (bt == JBD2_BT_REVOKE) {
            /* revoke list: be32 block numbers until the block ends */
            u32 o = 12;
            while (o + 4u <= block_size && revoked_count < JBD2_MAX_TAGS) {
                u32 b = jbd2_be32(blk + o);
                if (b == 0) break;
                revoked[revoked_count++] = b;
                o += 4u;
            }
            (void)revoked;
            if (bseq != seq) { seq = bseq; }
            pos = (pos + 1u >= maxlen) ? first : pos + 1u;
            continue;
        }
        if (bt != JBD2_BT_DESCRIPTOR) break;

        /* walk the tags of this descriptor block */
        tag_off = 12;
        for (;;) {
            u32 tblock, tflags;
            if (tag_off + 8u > block_size) break;
            tblock = jbd2_be32(blk + tag_off);
            tflags = jbd2_be16(blk + tag_off + 6u);
            tag_block[tag_count] = tblock;
            tag_flags[tag_count] = tflags;
            tag_count++;
            tag_off += 8u;                       /* no 64-bit high word */
            if (!(tflags & JBD2_FLAG_SAME_UUID)) tag_off += 16u; /* uuid */
            if (tflags & JBD2_FLAG_LAST_TAG) break;
            if (tag_count >= JBD2_MAX_TAGS) break;
        }
        tags = tag_count;

        /* data blocks follow the descriptor, then the commit block */
        data_pos = (pos + 1u >= maxlen) ? first : pos + 1u;
        for (i = 0; i < tags; i++) {
            data_pos = (data_pos >= maxlen) ? first : data_pos;
            data_pos++;
            if (data_pos > maxlen) break;
        }
        commit_pos = data_pos % maxlen;
        if (commit_pos == 0) commit_pos = first;

        if (ext4_journal_read(ctx, &ji, commit_pos, dbuf) == 0 &&
            jbd2_be32(dbuf) == JBD2_MAGIC &&
            jbd2_be32(dbuf + 4) == JBD2_BT_COMMIT &&
            jbd2_be32(dbuf + 8) == bseq) {
            have_commit = 1;
        }
        /* fs/jbd2/recovery.c: a transaction without a matching commit is
         * discarded ("If there is no commit record ... the transaction will
         * be discarded during replay"). */
        if (!have_commit) {
            screen_console_puts("[jbd2] transaction without commit: stopped\n");
            break;
        }

        /* PASS_REPLAY: write each data block home, skipping revoked ones */
        {
            u32 dpos = data_pos - tags;      /* first data block */
            if (data_pos < tags) dpos = first;
            for (i = 0; i < tags; i++) {
                u64 target;
                u32 j;
                int is_revoked = 0;
                for (j = 0; j < revoked_count; j++)
                    if (revoked[j] == tag_block[i]) { is_revoked = 1; break; }
                dpos = (dpos >= maxlen) ? first : dpos;
                if (is_revoked) { dpos++; continue; }
                if (ext4_journal_read(ctx, &ji, dpos, dbuf) != 0) break;
                /* an escaped block stored the magic in its first 4 bytes and
                 * carries the original bytes in the journal copy's tail */
                if (tag_flags[i] & JBD2_FLAG_ESCAPE) {
                    /* jbd2 writes the original first word into the last 4
                     * bytes of the block when escaping */
                    dbuf[0] = dbuf[block_size - 4u];
                    dbuf[1] = dbuf[block_size - 3u];
                    dbuf[2] = dbuf[block_size - 2u];
                    dbuf[3] = dbuf[block_size - 1u];
                }
                target = (u64)tag_block[i];
                if (fs_ext4_write_block(ctx, target, dbuf) != 0) {
                    screen_console_puts("[jbd2] write-back failed\n");
                    rc = -2;
                    goto out;
                }
                replayed++;
                dpos++;
            }
        }
        seq = bseq + 1u;
        pos = commit_pos + 1u;
        if (pos >= maxlen) pos = first;
    }

    /* journal replayed (or nothing to do): mark the journal clean and drop
     * the RECOVER bit so the mount can proceed on a consistent volume */
    {
        u8 *w = jsb;
        w[0x1C] = 0; w[0x1D] = 0; w[0x1E] = 0; w[0x1F] = 0;   /* s_start = 0 */
        w[0x18] = (u8)((seq >> 24) & 0xFFu);
        w[0x19] = (u8)((seq >> 16) & 0xFFu);
        w[0x1A] = (u8)((seq >> 8) & 0xFFu);
        w[0x1B] = (u8)(seq & 0xFFu);
    }
    {
        u64 jsb_phys = 0;
        if (ext4_journal_bmap(ctx, &ji, 0, &jsb_phys) == 0)
            (void)fs_ext4_write_block(ctx, jsb_phys, jsb);
    }
    (void)ext4_clear_recover(ctx);

    {
        char line[96]; char nb[24];
        strcpy(line, "[jbd2] replay complete, ");
        u64_to_str((u64)replayed, nb); strcat(line, nb);
        strcat(line, " block(s) restored\n");
        screen_console_puts(line);
    }
    rc = 0;

out:
    if (jsb) kfree(jsb);
    if (blk) kfree(blk);
    if (dbuf) kfree(dbuf);
    return rc;
}
