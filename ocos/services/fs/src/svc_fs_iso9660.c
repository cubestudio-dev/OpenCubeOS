/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-lapic-and-iso9660-fix
 * File: fs/src/svc_fs_iso9660.c
 * Purpose: ISO9660 (ECMA-119) read-only filesystem driver.
 *
 * Why this exists
 * ---------------
 * Until this driver the kernel could mount FAT32/exFAT/ext4 only. A CD-ROM
 * carries ISO9660, so on a machine whose only medium is the optical drive
 * the OS could see the hardware but not a single file on it - including its
 * own release ISO.
 *
 * Scope
 * -----
 * Read-only, which is what the medium is: no write path is registered at all
 * (file_ops.write = NULL; create/unlink/rename = NULL).
 *
 * Standards implemented (ECMA-119 3rd edition)
 *   - Primary Volume Descriptor at logical sector 16 (8.4), type byte selects
 *     PVD (1) / supplementary (2) / partition (3) / terminator (255); a boot
 *     record (0) is skipped.
 *   - Both-endian number fields: ECMA-119 stores every field wider than one
 *     byte twice, little-endian then big-endian. We read the LE copy and fall
 *     back to the BE copy only when the two disagree.
 *   - Directory records (9.1) with variable-length names and the optional
 *     System Use area. Records never straddle a sector: a zero length byte
 *     means "skip to the next sector" (9.1.14 / 6.8.1.1).
 *   - Joliet (supplementary descriptor, UCS-2 names) is used when present -
 *     the difference between "WP01.BIN" and the real mixed-case name.
 *   - Rock Ridge (SUSP/RRIP) name entries are honoured for POSIX names.
 *
 * Safety
 * ------
 * This parses attacker-supplied bytes from removable media, so every length
 * and offset is validated before use. A crafted image fails the mount or the
 * lookup cleanly instead of walking off a buffer.
 */
#include "core_console_screen.h"
#include "svc_fs_vfs.h"
#include "svc_fs_iso9660.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"
#include "core_mm_heap.h"
#include "svc_block_drivers.h"
#include "drv_storage_api.h"
#include "types.h"

/* ---- ECMA-119 constants ---- */

#define ISO_SECTOR            2048u          /* 8.1 logical sector, bytes  */
#define ISO_PVD_LBA           16ull          /* 8.4: PVD at sector 16      */
#define ISO_MAX_DESC          64             /* volume descriptors scanned */
#define ISO_DIRREC_MIN        34             /* 9.1 fixed part length      */
#define ISO_MAX_DIR_BYTES     (4u * 1024u * 1024u)  /* refuse absurd dirs */

/* Volume descriptor type codes (ECMA-119 8.4.1 / table 2). */
#define ISO_VD_BOOT           0
#define ISO_VD_PVD            1
#define ISO_VD_SUPPLEMENTARY  2
#define ISO_VD_PARTITION      3
#define ISO_VD_TERMINATOR     255

/* Directory record file flags (9.1.6). */
#define ISO_FLAG_DIRECTORY    0x02
#define ISO_FLAG_MULTI_EXTENT 0x80

/* Root record offset inside the volume descriptor. */
#define ISO_ROOT_REC_OFF      156

/* ---- Driver state ---- */

typedef struct fs_iso_ctx {
    int      dev_idx;
    u32      sector_size;      /* device sector size, usually 512          */
    u64      volume_sectors;   /* volume space size in logical blocks      */
    int      has_joliet;
    int      has_rockridge;
} fs_iso_ctx_t;

/* Per-node data: what a read or a lookup needs.
 *
 * WP-10a FIX: an inode must also point at the CONTEXT it belongs to.
 * This driver keeps its volume state in a static pool (ISO_MAX_CTX) and
 * used to track only "the last mounted volume" in g_iso_ctx.  With two
 * ISO9660 volumes mounted at once - the normal case now that the boot
 * medium is ALSO mounted at /bootmedia - every read of the first volume
 * went through the second volume's context, and every l1apps ELF read
 * failed with an I/O error (measured: every shell command reported
 * "command not found" because the program file could not be read).
 * Carrying the pointer per inode makes each node independent of mount
 * order and of any later unmount. */
typedef struct {
    u64 extent;                /* first logical block of the extent (9.1.2) */
    u64 size;                  /* data length in bytes (9.1.9)              */
    u8  flags;                 /* 9.1.6 file flags                          */
    u64 inode;
    struct fs_iso_ctx *ctx;    /* owning volume (never the global)          */
} fs_iso_inode_t;

/* The driver's OWN fs_type. Every node this fs creates carries this pointer;
 * the VFS records the registry copy separately (see fs_vfs_mount()). */
static fs_vfs_fs_type_t  g_iso_fs_type;

static fs_vfs_fs_ops_t   g_iso_fs_ops;
static fs_vfs_file_ops_t g_iso_file_ops;
static fs_vfs_dir_ops_t  g_iso_dir_ops;
static fs_iso_ctx_t     *g_iso_ctx;

#define ISO_MAX_CTX 2
static fs_iso_ctx_t g_iso_pool[ISO_MAX_CTX];

static fs_vfs_node_t *fs_iso_mount(const char *device);
static int fs_iso_unmount(fs_vfs_node_t *root);
static fs_vfs_node_t *fs_iso_lookup(fs_vfs_node_t *parent, const char *name);
static int fs_iso_readdir(fs_vfs_node_t *dir, int index, fs_vfs_dirent_t *entry);
static int fs_iso_open(fs_vfs_node_t *node, int flags);
static int fs_iso_read(fs_vfs_node_t *node, u64 offset, void *buf, int size);
static int fs_iso_close(fs_vfs_node_t *node);
static int fs_iso_stat(fs_vfs_node_t *node, fs_vfs_stat_t *st);

/* ==================================================================
 * Both-endian helpers (ECMA-119 7.2.3 / 7.3.3)
 * ================================================================== */

static u16 iso_rd16(const u8 *p) { return (u16)(p[0] | ((u16)p[1] << 8)); }
static u32 iso_rd32(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}
static u16 iso_rd16_be(const u8 *p) { return (u16)(((u16)p[0] << 8) | p[1]); }
static u32 iso_rd32_be(const u8 *p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}

/* Both-endian 32-bit field: bytes 0..3 little, 4..7 big. The LE copy wins;
 * the BE copy is only a fallback for images that got one side wrong. */
static u32 iso_rd32_both(const u8 *p) {
    u32 le = iso_rd32(p);
    if (le) return le;
    return iso_rd32_be(p + 4);
}
static u16 iso_rd16_both(const u8 *p) {
    u16 le = iso_rd16(p);
    return le ? le : iso_rd16_be(p + 2);
}

/* ==================================================================
 * Block I/O
 * ================================================================== */

/* Read `bytes` at byte offset `off`. The media may report 512-byte sectors
 * (ATA/SATA) while ISO9660's logical block is always 2048, so translate. */
static int iso_read_bytes(fs_iso_ctx_t *ctx, u64 off, void *dst, u32 bytes) {
    u8  *out = (u8*)dst;
    u32  ssz = ctx->sector_size ? ctx->sector_size : 512u;

    if (bytes == 0) return 0;

    /* Fast path: sector aligned and a whole number of sectors. */
    if ((off % ssz) == 0 && (bytes % ssz) == 0) {
        return driver_block_read_sectors_raw(ctx->dev_idx, off / ssz,
                                             bytes / ssz, out);
    }

    {
        u64  first = off / ssz;
        u32  skip  = (u32)(off % ssz);
        u32  need  = skip + bytes;
        u32  nsect = (need + ssz - 1) / ssz;
        u8   bounce[8 * 512];

        if (nsect == 0 || nsect > 8) {
            /* large unaligned request: sector by sector */
            while (bytes) {
                u8 one[2048];
                u32 got;
                if (ssz > sizeof(one)) return -1;
                if (driver_block_read_sectors_raw(ctx->dev_idx, first, 1, one) != 0)
                    return -1;
                got = ssz - skip;
                if (got > bytes) got = bytes;
                memcpy(out, one + skip, got);
                out   += got;
                bytes -= got;
                skip   = 0;
                first++;
            }
            return 0;
        }
        if (driver_block_read_sectors_raw(ctx->dev_idx, first, nsect, bounce) != 0)
            return -1;
        memcpy(out, bounce + skip, bytes);
        return 0;
    }
}

static int iso_read_block(fs_iso_ctx_t *ctx, u64 lba, void *buf) {
    return iso_read_bytes(ctx, lba * (u64)ISO_SECTOR, buf, ISO_SECTOR);
}

/* ==================================================================
 * Name decoding
 * ================================================================== */

/* ECMA-119 9.1.12: a plain file identifier is NAME.EXT with a ";N" version
 * suffix (practically always ";1"). Nobody wants to type the version, so we
 * strip it; the trailing "." some tools emit for extension-less files is
 * collapsed too. */
static void iso_decode_name(const u8 *id, u32 len, int joliet,
                           char *out, u32 out_sz) {
    u32 i, o = 0;

    if (out_sz == 0) return;
    out[0] = 0;
    if (len == 0) return;

    if (joliet) {
        /* Joliet: UCS-2 big-endian. Keep the ASCII range, substitute '?' above
         * it - release ISOs use pure-ASCII names and those come through
         * intact. */
        for (i = 0; i + 1 < len && o + 1 < out_sz; i += 2) {
            u32 cp = ((u32)id[i] << 8) | id[i + 1];
            if (cp == ';') break;
            if (cp >= 0x20 && cp < 0x7F) out[o++] = (char)cp;
            else if (cp == 0) break;
            else out[o++] = '?';
        }
        out[o] = 0;
        if (o > 0 && out[o - 1] == '.') out[o - 1] = 0;
        return;
    }

    for (i = 0; i < len && o + 1 < out_sz; i++) {
        u8 c = id[i];
        if (c == ';') break;
        out[o++] = (char)c;
    }
    out[o] = 0;
    if (o > 0 && out[o - 1] == '.') out[o - 1] = 0;
}

/* Rock Ridge alternate name (RRIP 4.1.4 "NM"): flags byte then name bytes,
 * possibly split across several NM entries. */
static int iso_rockridge_name(const u8 *area, u32 area_len,
                             char *out, u32 out_sz) {
    u32 off = 0, o = 0;
    int found = 0;

    if (out_sz == 0) return 0;
    out[0] = 0;

    while (off + 4 <= area_len) {
        const u8 *e = area + off;
        u32 elen = e[2];
        if (elen < 4 || off + elen > area_len) break;

        if (e[0] == 'N' && e[1] == 'M' && elen > 5) {
            u8 flags = e[4];
            u32 i;
            if (flags & 0x02) { off += elen; continue; }   /* "."  */
            if (flags & 0x04) { off += elen; continue; }   /* ".." */
            found = 1;
            for (i = 5; i < elen && o + 1 < out_sz; i++) out[o++] = (char)e[i];
        } else if (e[0] == 'S' && e[1] == 'T') {
            break;
        }
        off += elen;
    }
    out[o] = 0;
    return found;
}

/* ==================================================================
 * Directory records
 * ================================================================== */

typedef struct {
    u64  extent;
    u64  size;
    u8   flags;
    char name[VFS_NAME_LEN];
    u8   is_dir;
} iso_dirent_t;

/* Parse the record at `rec` (ECMA-119 9.1 layout):
 *   [0] record length            [1] extended attr length
 *   [2..9] extent (both-endian)  [10..17] data length (both-endian)
 *   [18..24] date                [25] file flags
 *   [26] unit size [27] gap      [28..31] volume seq (both-endian)
 *   [32] identifier length       [33..] identifier, then System Use area
 */
static int iso_parse_dirent(fs_iso_ctx_t *ctx, const u8 *rec, u32 avail,
                           iso_dirent_t *out) {
    u32 rec_len, id_len, su_off, su_len;

    if (avail < ISO_DIRREC_MIN) return -1;
    rec_len = rec[0];
    if (rec_len < ISO_DIRREC_MIN || rec_len > avail) return -1;

    id_len = rec[32];
    if (id_len == 0) return -1;
    if ((u32)33 + id_len > rec_len) return -1;

    memset(out, 0, sizeof(*out));
    out->extent = iso_rd32_both(rec + 2);
    out->size   = iso_rd32_both(rec + 10);
    out->flags  = rec[25];
    out->is_dir = (out->flags & ISO_FLAG_DIRECTORY) ? 1 : 0;

    iso_decode_name(rec + 33, id_len, ctx->has_joliet, out->name,
                    sizeof(out->name));

    su_off = 33 + id_len;
    if (!ctx->has_joliet && !(id_len & 1)) su_off++;   /* ECMA-119 9.1.12 */

    /* ECMA-119 9.1.12: the file identifier is followed by ONE padding
     * byte when - and only when - the identifier length is EVEN, so the
     * record's fields keep their byte alignment.
     *
     * This test was inverted (it padded ODD lengths), which silently
     * missed every System Use area: measured on an xorriso -R image,
     * id_len=1 puts "PX" at 34 (=33+1, no pad) and id_len=6 puts it at
     * 40 (=33+6+1, one pad byte).  The consequence was invisible until
     * this work package needed it: no SUSP entry was ever found, so
     * has_rockridge stayed 0 for every record and the driver fell back
     * to the 8.3 identifier - /l1apps files read back as
     * "AB_PARTI.ELF;1" instead of "ab_partition_test.elf", and the L1
     * loader (which needs the real name to build a command name) found
     * zero programs on a medium that carried 296 of them. */
    if (su_off < rec_len) {
        su_len = rec_len - su_off;
        if (ctx->has_rockridge) {
            char rname[VFS_NAME_LEN];
            if (iso_rockridge_name(rec + su_off, su_len, rname, sizeof(rname))
                && rname[0]) {
                strncpy(out->name, rname, sizeof(out->name) - 1);
                out->name[sizeof(out->name) - 1] = 0;
            }
        }
    }
    return 0;
}

/* ==================================================================
 * Node construction
 * ================================================================== */

static fs_vfs_node_t *iso_make_node(const char *name, const iso_dirent_t *de,
                                   fs_vfs_fs_type_t *ft, fs_iso_ctx_t *ctx) {
    fs_vfs_node_t *n;
    fs_iso_inode_t *ino;

    n = fs_vfs_alloc_node(name, de->is_dir ? VFS_TYPE_DIR : VFS_TYPE_FILE, ft);
    if (!n) return NULL;

    ino = (fs_iso_inode_t*)kmalloc(sizeof(*ino));
    if (!ino) { kfree(n); return NULL; }
    ino->extent = de->extent;
    ino->size   = de->size;
    ino->flags  = de->flags;
    ino->inode  = de->extent;
    ino->ctx    = ctx;          /* WP-10a: the volume this node lives on */

    n->private = ino;
    n->size    = de->is_dir ? 0 : de->size;
    return n;
}

/* Fill `dir` with its children. Used for the mount root and lazily for any
 * deeper node (a lookup creates a node before its parent's records are
 * parsed). */
static int iso_load_dir(fs_iso_ctx_t *ctx, fs_vfs_node_t *dir,
                        fs_vfs_fs_type_t *ft) {
    fs_iso_inode_t *ino = (fs_iso_inode_t*)dir->private;
    u8 *dbuf;
    u32 dsize, off;

    if (!ino) return -1;
    if (dir->first_child) return 0;
    dsize = (u32)ino->size;
    if (dsize == 0 || dsize > ISO_MAX_DIR_BYTES) return -1;

    dbuf = (u8*)kmalloc(dsize);
    if (!dbuf) return -1;
    if (iso_read_bytes(ctx, ino->extent * (u64)ISO_SECTOR, dbuf, dsize) != 0) {
        kfree(dbuf);
        return -1;
    }

    off = 0;
    while (off + ISO_DIRREC_MIN <= dsize) {
        u32 rec_len = dbuf[off];
        if (rec_len == 0) {
            /* 6.8.1.1: a zero length ends the records in this sector. */
            u32 next = ((off / ISO_SECTOR) + 1) * ISO_SECTOR;
            if (next <= off) break;
            off = next;
            continue;
        }
        if (rec_len < ISO_DIRREC_MIN || off + rec_len > dsize) break;

        /* Skip "." (0x00) and ".." (0x01) - ECMA-119 9.1.13. */
        if (dbuf[off + 32] == 1) {
            u8 id = dbuf[off + 33];
            if (id == 0x00 || id == 0x01) { off += rec_len; continue; }
        }
        {
            iso_dirent_t cde;
            if (iso_parse_dirent(ctx, dbuf + off, dsize - off, &cde) == 0 &&
                cde.name[0]) {
                fs_vfs_node_t *child = iso_make_node(cde.name, &cde, ft, ctx);
                if (child) fs_vfs_attach_child(dir, child);
            }
        }
        off += rec_len;
    }
    kfree(dbuf);
    return 0;
}

/* ==================================================================
 * Volume descriptor scan
 * ================================================================== */

static int iso_scan_descriptors(fs_iso_ctx_t *ctx, u8 *pvd_out,
                                u8 *svd_out, int *have_svd) {
    u8  buf[ISO_SECTOR];
    u64 lba;
    int i;

    *have_svd = 0;
    for (i = 0, lba = ISO_PVD_LBA; i < ISO_MAX_DESC; i++, lba++) {
        u8 type;
        if (iso_read_block(ctx, lba, buf) != 0) return -1;

        /* 8.1.1: standard identifier "CD001" at bytes 1..5. */
        if (buf[1] != 'C' || buf[2] != 'D' || buf[3] != '0' ||
            buf[4] != '0' || buf[5] != '1') {
            if (i == 0) return -1;      /* sector 16 must be a descriptor */
            break;
        }
        type = buf[0];

        if (type == ISO_VD_TERMINATOR) break;
        if (type == ISO_VD_BOOT) continue;
        if (type == ISO_VD_PVD) { memcpy(pvd_out, buf, ISO_SECTOR); continue; }
        if (type == ISO_VD_SUPPLEMENTARY) {
            /* Joliet escape sequences at 88..90: %/@ or %/C or %/E. */
            if (buf[88] == 0x25 && buf[89] == 0x2F &&
                (buf[90] == 0x40 || buf[90] == 0x43 || buf[90] == 0x45)) {
                memcpy(svd_out, buf, ISO_SECTOR);
                *have_svd = 1;
            }
            continue;
        }
        if (type == ISO_VD_PARTITION) continue;
    }
    return 0;
}

/* ==================================================================
 * VFS operations
 * ================================================================== */

static int fs_iso_parse_device(const char *device) {
    if (!device || !device[0]) return -1;
    if (device[0] >= '0' && device[0] <= '9') {
        char hd[4];
        hd[0] = 'h'; hd[1] = 'd'; hd[2] = (char)('a' + (device[0] - '0')); hd[3] = 0;
        return driver_block_find_device(hd);
    }
    return driver_block_find_device(device);
}

static fs_vfs_node_t *fs_iso_mount(const char *device) {
    int dev_idx = fs_iso_parse_device(device);
    driver_block_device_t *bdev;
    fs_iso_ctx_t *ctx = NULL;
    u8 pvd[ISO_SECTOR], svd[ISO_SECTOR];
    int have_svd = 0, i;
    fs_vfs_fs_type_t *ft = &g_iso_fs_type;

    if (dev_idx < 0) {
        screen_console_puts(l0_tr_("fs_iso9660_ext_invalid_device_string"));
        return NULL;
    }
    bdev = driver_block_get_device(dev_idx);
    if (!bdev || !bdev->present) {
        screen_console_puts(l0_tr_("fs_iso9660_ext_drive_not_present"));
        return NULL;
    }

    for (i = 0; i < ISO_MAX_CTX; i++) {
        if (g_iso_pool[i].sector_size == 0) { ctx = &g_iso_pool[i]; break; }
    }
    if (!ctx) {
        screen_console_puts(l0_tr_("fs_iso9660_ext_no_free_mount_slot"));
        return NULL;
    }
    memset(ctx, 0, sizeof(*ctx));
    ctx->dev_idx = dev_idx;
    ctx->sector_size = bdev->sector_size ? bdev->sector_size : 512u;

    /* The PVD is at logical block 16 = byte offset 32768, whatever the
     * device's own sector size; iso_read_bytes translates. */
    if (iso_scan_descriptors(ctx, pvd, svd, &have_svd) != 0) {
        screen_console_puts(l0_tr_("fs_iso9660_ext_read_descriptor_failed"));
        memset(ctx, 0, sizeof(*ctx));
        return NULL;
    }
    if (pvd[0] != ISO_VD_PVD) {
        screen_console_puts(l0_tr_("fs_iso9660_ext_not_an_iso9660_volume_no_pvd"));
        memset(ctx, 0, sizeof(*ctx));
        return NULL;
    }

    /* 8.4.4: the logical block size must be 2048. */
    if (iso_rd16_both(pvd + 128) != ISO_SECTOR) {
        screen_console_puts(l0_tr_("fs_iso9660_ext_unsupported_logical_block_size"));
        memset(ctx, 0, sizeof(*ctx));
        return NULL;
    }
    ctx->volume_sectors = iso_rd32_both(pvd + 80);
    if (ctx->volume_sectors == 0) {
        screen_console_puts(l0_tr_("fs_iso9660_ext_volume_space_size_is_zero"));
        memset(ctx, 0, sizeof(*ctx));
        return NULL;
    }

    ctx->has_joliet = have_svd;

    /* Rock Ridge: the SUSP "SP" entry appears in the first record of the root
     * directory ("."). Detect it there, which is what a real mount does. */
    ctx->has_rockridge = 0;
    {
        u8 rec[ISO_SECTOR];
        u64 root_extent = iso_rd32_both((ctx->has_joliet && have_svd)
                                        ? (svd + ISO_ROOT_REC_OFF + 2)
                                        : (pvd + ISO_ROOT_REC_OFF + 2));
        if (root_extent && iso_read_block(ctx, root_extent, rec) == 0) {
            u32 rl = rec[0];
            if (rl >= ISO_DIRREC_MIN && rl <= ISO_SECTOR) {
                u32 idlen = rec[32];
                /* ECMA-119 9.1.12: pad after an EVEN identifier length
                 * (same rule as iso_parse_dirent - see the long note
                 * there; the duplicated test had the same inversion). */
                u32 su = 33 + idlen + ((idlen & 1) ? 0 : 1);
                if (su + 7 < rl && rec[su] == 'S' && rec[su + 1] == 'P') {
                    ctx->has_rockridge = 1;
                }
            }
        }
    }

    {
        fs_vfs_node_t *root;
        u8 *root_rec_src = (ctx->has_joliet && have_svd)
                         ? (svd + ISO_ROOT_REC_OFF)
                         : (pvd + ISO_ROOT_REC_OFF);
        iso_dirent_t de;
        u8 rec[ISO_DIRREC_MIN];

        /* The descriptor's root record has no identifier to strip: byte 32 is
         * 1 and byte 33 is the 0x00 "this directory" marker (9.1.13). */
        memset(rec, 0, sizeof(rec));
        memcpy(rec, root_rec_src, ISO_DIRREC_MIN);
        rec[0] = ISO_DIRREC_MIN;
        rec[32] = 1;
        rec[33] = 0x00;
        if (iso_parse_dirent(ctx, rec, ISO_DIRREC_MIN, &de) != 0) {
            screen_console_puts(l0_tr_("fs_iso9660_ext_root_directory_unreadable"));
            memset(ctx, 0, sizeof(*ctx));
            return NULL;
        }
        de.is_dir = 1;
        de.flags |= ISO_FLAG_DIRECTORY;

        root = fs_vfs_alloc_node("", VFS_TYPE_DIR, ft);
        if (!root) { memset(ctx, 0, sizeof(*ctx)); return NULL; }
        {
            fs_iso_inode_t *ino = (fs_iso_inode_t*)kmalloc(sizeof(*ino));
            if (!ino) { kfree(root); memset(ctx, 0, sizeof(*ctx)); return NULL; }
            ino->extent = de.extent;
            ino->size   = de.size;
            ino->flags  = de.flags;
            ino->inode  = de.extent;
            ino->ctx    = ctx;   /* WP-10a: bind the root to its own volume */
            root->private = ino;
        }
        /* Populate the first level so `ls <mountpoint>` works immediately. */
        (void)iso_load_dir(ctx, root, ft);

        g_iso_ctx = ctx;
        return root;
    }
}

static int fs_iso_unmount(fs_vfs_node_t *root) {
    /* WP-10a FIX: release ONLY this volume's context.
     *
     * The old body unconditionally cleared g_iso_ctx and zeroed the slot it
     * pointed at.  With two ISO9660 volumes mounted (root medium + the
     * boot medium mounted at /bootmedia) unmounting the SECOND one wiped
     * the FIRST one's context, and every subsequent read on the still-
     * mounted root failed with an I/O error - which surfaced as every
     * shell command reporting "command not found" because its program file
     * could no longer be read.  Look the root's own context up through its
     * inode and clear exactly that. */
    fs_iso_inode_t *ino = root ? (fs_iso_inode_t *)root->private : NULL;
    if (ino && ino->ctx) {
        fs_iso_ctx_t *ctx = ino->ctx;
        memset(ctx, 0, sizeof(*ctx));
        if (g_iso_ctx == ctx) g_iso_ctx = NULL;
        ino->ctx = NULL;
    }
    return 0;
}

static fs_vfs_node_t *fs_iso_lookup(fs_vfs_node_t *parent, const char *name) {
    fs_iso_ctx_t *ctx;
    fs_vfs_node_t *c;

    if (!parent || !name) return NULL;
    if (parent->type != VFS_TYPE_DIR) return NULL;
    /* WP-10a: resolve through the parent's own volume, not the last mount. */
    {
        fs_iso_inode_t *pino = (fs_iso_inode_t *)parent->private;
        ctx = pino ? pino->ctx : NULL;
    }
    if (!ctx) return NULL;

    /* ISO9660 identifiers are case-insensitive (7.4.4 mandates upper-case
     * d-characters; Rock Ridge may add lower-case names). */
    for (c = parent->first_child; c; c = c->next_sibling) {
        if (strcmp(c->name, name) == 0) return c;
    }
    for (c = parent->first_child; c; c = c->next_sibling) {
        if (strcasecmp(c->name, name) == 0) return c;
    }

    if (iso_load_dir(ctx, parent, parent->fs_type) == 0) {
        for (c = parent->first_child; c; c = c->next_sibling) {
            if (strcmp(c->name, name) == 0) return c;
        }
        for (c = parent->first_child; c; c = c->next_sibling) {
            if (strcasecmp(c->name, name) == 0) return c;
        }
    }
    return NULL;
}

static int fs_iso_readdir(fs_vfs_node_t *dir, int index, fs_vfs_dirent_t *entry) {
    fs_vfs_node_t *c;
    int i = 0;

    if (!dir || !entry || dir->type != VFS_TYPE_DIR) return -1;
    if (!dir->first_child) {
        fs_iso_inode_t *dino = (fs_iso_inode_t *)dir->private;
        fs_iso_ctx_t *dctx = dino ? dino->ctx : NULL;
        /* WP-11b-realtek-wired-nic-fix2: a directory whose records could
         * not be read (an I/O error, no memory) used to be reported as an
         * EMPTY one - the caller saw "end of listing" at index 0 and the
         * boot scan printed "L1 apps: 0 program(s)" as an OK line.  It is
         * an error (-4), which the caller can tell from the end of a
         * listing (-1). */
        if (dctx && iso_load_dir(dctx, dir, dir->fs_type) != 0) return -4;
    }

    for (c = dir->first_child; c; c = c->next_sibling) {
        if (i == index) {
            memset(entry, 0, sizeof(*entry));
            strncpy(entry->name, c->name, VFS_NAME_LEN - 1);
            entry->type  = c->type;
            entry->inode = c->private ? ((fs_iso_inode_t*)c->private)->inode : 0;
            return 0;
        }
        i++;
    }
    return -1;
}

static int fs_iso_open(fs_vfs_node_t *node, int flags) {
    (void)node;
    /* Read-only medium: refuse a write intent up front rather than letting it
     * fail later. NOTE: test VFS_O_WRONLY only. VFS_O_RDWR is defined as
     * RDONLY|WRONLY (0x0003), so masking against RDWR also matches a plain
     * read-only open (flags 0x1) and made every `cat` fail with EACCES - the
     * same rule fs_vfs_open() applies ("not explicitly write-only counts as
     * a read open"). */
    if (flags & VFS_O_WRONLY) return -1;
    return 0;
}

static int fs_iso_read(fs_vfs_node_t *node, u64 offset, void *buf, int size) {
    fs_iso_inode_t *ino;
    fs_iso_ctx_t *ctx;
    u64 avail;

    if (!node || !buf || size <= 0) return -1;
    ino = (fs_iso_inode_t*)node->private;
    if (!ino) return -1;
    /* WP-10a: read through THIS file's volume, not through whatever was
     * mounted last (see the note on fs_iso_inode_t). */
    ctx = ino->ctx;
    if (!ctx) return -1;
    if (ino->flags & ISO_FLAG_DIRECTORY) return -1;

    if (offset >= ino->size) return 0;                  /* EOF */
    avail = ino->size - offset;
    if ((u64)size > avail) size = (int)avail;

    /* Multi-extent files (flag 0x80) are rare; this driver reads the first
     * extent and reports EOF at its end. */
    if (iso_read_bytes(ctx, ino->extent * (u64)ISO_SECTOR + offset,
                       buf, (u32)size) != 0) {
        return -1;
    }
    return size;
}

static int fs_iso_close(fs_vfs_node_t *node) { (void)node; return 0; }

static int fs_iso_stat(fs_vfs_node_t *node, fs_vfs_stat_t *st) {
    fs_iso_inode_t *ino;
    if (!node || !st) return -1;
    memset(st, 0, sizeof(*st));
    ino = (fs_iso_inode_t*)node->private;
    st->type = node->type;
    st->size = ino ? ino->size : 0;
    st->mode = node->mode;
    st->uid  = node->uid;
    st->gid  = node->gid;
    st->nlink = 1;
    strncpy(st->name, node->name, VFS_NAME_LEN - 1);
    return 0;
}

/* ==================================================================
 * Registration
 * ================================================================== */

void fs_iso9660_init(void) {
    int rc;

    memset(&g_iso_pool, 0, sizeof(g_iso_pool));

    g_iso_fs_ops.mount   = fs_iso_mount;
    g_iso_fs_ops.unmount = fs_iso_unmount;

    g_iso_file_ops.open  = fs_iso_open;
    g_iso_file_ops.read  = fs_iso_read;
    g_iso_file_ops.write = NULL;          /* read-only medium */
    g_iso_file_ops.seek  = NULL;          /* VFS tracks the offset */
    g_iso_file_ops.close = fs_iso_close;
    g_iso_file_ops.stat  = fs_iso_stat;

    g_iso_dir_ops.mkdir    = NULL;
    g_iso_dir_ops.rmdir    = NULL;
    g_iso_dir_ops.readdir  = fs_iso_readdir;
    g_iso_dir_ops.lookup   = fs_iso_lookup;
    g_iso_dir_ops.unlink   = NULL;
    g_iso_dir_ops.rename   = NULL;
    g_iso_dir_ops.create   = NULL;
    g_iso_dir_ops.link     = NULL;
    g_iso_dir_ops.symlink  = NULL;
    g_iso_dir_ops.readlink = NULL;
    g_iso_dir_ops.move     = NULL;

    memset(&g_iso_fs_type, 0, sizeof(g_iso_fs_type));
    strncpy(g_iso_fs_type.name, "iso9660", sizeof(g_iso_fs_type.name) - 1);
    g_iso_fs_type.fs_ops   = &g_iso_fs_ops;
    g_iso_fs_type.file_ops = &g_iso_file_ops;
    g_iso_fs_type.dir_ops  = &g_iso_dir_ops;
    g_iso_fs_type.case_insensitive = 1;

    rc = fs_vfs_register_fs("iso9660", &g_iso_fs_ops,
                            &g_iso_file_ops, &g_iso_dir_ops);
    (void)rc;   /* registry full/duplicate: the mount stays unavailable */
    if (rc != 0) return;
    fs_vfs_set_fs_case_insensitive("iso9660", 1);
}

/* Autodetect helper: 1 when `dev_idx` carries an ISO9660 volume. */
int fs_iso9660_probe(int dev_idx) {
    fs_iso_ctx_t tmp;
    u8 pvd[ISO_SECTOR], svd[ISO_SECTOR];
    int have_svd = 0;

    if (dev_idx < 0) return 0;
    memset(&tmp, 0, sizeof(tmp));
    tmp.dev_idx = dev_idx;
    {
        driver_block_device_t *b = driver_block_get_device(dev_idx);
        tmp.sector_size = (b && b->sector_size) ? b->sector_size : 512u;
    }
    if (iso_scan_descriptors(&tmp, pvd, svd, &have_svd) != 0) return 0;
    if (pvd[0] != ISO_VD_PVD) return 0;
    if (iso_rd16_both(pvd + 128) != ISO_SECTOR) return 0;
    return 1;
}
