/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: include/oc_fs_ntfs.h
 * Purpose: the SHARED NTFS on-disk vocabulary and the reachable core API.
 *
 *          One NTFS implementation, three kernels.  OCSE (the 1.0.0
 *          install kernel), OCOS (the 3.0.0 system) and OCIRE (the
 *          independent recovery kernel) all carry their own include
 *          trees and none of them may include another's headers.  The
 *          one directory all three see is this one:
 *
 *              OCOS   -I$(OC_ROOT)/include   (main Makefile KERNEL_CFLAGS)
 *              OCIRE  -I$(OC_ROOT)/include   (ocire.mk OCIRE_CFLAGS)
 *              OCSE   -I$(OC_ROOT)/include   (ocse.mk OCSE_CFLAGS, added
 *                                             by this work package)
 *
 *          So the on-disk structures and the filesystem logic live here
 *          once, and each kernel supplies the four environment callbacks
 *          (block read, block write, alloc, free) through oc_ntfs_env_t.
 *          No kernel re-implements NTFS, and a bug fixed here is fixed in
 *          all three - which is the whole point of a "filesystem
 *          contract" rather than three drifting copies.
 *
 *          On-disk layouts below follow the NTFS structures documented by
 *          the Linux-NTFS project (include/ntfs-3g/layout.h, the
 *          authoritative public description of the Microsoft on-disk
 *          format) and Microsoft's published NTFS documentation; every
 *          offset is cited against that source in the implementation
 *          file.  See the NTFS manual notes of the fs-unification rebase (archived evidence)
 *          for the verification record.
 *
 *          Scope, stated honestly:
 *            - NTFS 3.1 (Windows XP and later) volumes.
 *            - Read: boot sector, MFT, resident + non-resident
 *              attributes, mapping pairs (data runs), directory indexes
 *              ($I30 B+ tree: INDEX_ROOT + INDEX_ALLOCATION), file data.
 *            - Write: file data (resident <-> non-resident transition),
 *              create/unlink/rename/mkdir/rmdir, cluster allocation.
 *            - Sparse runs (lcn < 0) are read as zeros and refused for
 *              write allocation of the sparse region.
 *            - Compression and encryption are REFUSED at mount with an
 *              explicit error, never silently mis-read.
 *            - $LogFile replay: NOT implemented (see oc_ntfs_mount's
 *              dirty-volume policy and the manual verification record).
 */
#ifndef OC_FS_NTFS_H
#define OC_FS_NTFS_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Fixed-width aliases.  The three kernels spell their base types     */
/* differently (u8 vs uint8_t vs ocire's own), so the shared core     */
/* defines its own and never depends on a kernel "types.h".           */
/* ------------------------------------------------------------------ */
typedef uint8_t  oc_ntfs_u8;
typedef uint16_t oc_ntfs_u16;
typedef uint32_t oc_ntfs_u32;
typedef uint64_t oc_ntfs_u64;
typedef int8_t   oc_ntfs_s8;
typedef int16_t  oc_ntfs_s16;
typedef int32_t  oc_ntfs_s32;
typedef int64_t  oc_ntfs_s64;

/* ------------------------------------------------------------------ */
/* Return codes.  Negative = failure; the magnitudes are shared with   */
/* include/oc_errno.h where an equivalent exists, and are stable so a  */
/* caller can switch on them.                                          */
/* ------------------------------------------------------------------ */
#define OC_NTFS_OK              0
#define OC_NTFS_ERR_IO        (-5)   /* block layer reported a failure  */
#define OC_NTFS_ERR_NOMEM     (-12)  /* alloc callback exhausted        */
#define OC_NTFS_ERR_INVAL     (-22)  /* bad argument / corrupt field    */
#define OC_NTFS_ERR_NOTFOUND  (-2)   /* path or attribute absent        */
#define OC_NTFS_ERR_EXIST     (-17)  /* target already exists           */
#define OC_NTFS_ERR_NOSPC     (-28)  /* no free cluster                  */
#define OC_NTFS_ERR_ROFS      (-30)  /* write against a read-only mount */
#define OC_NTFS_ERR_CORRUPT   (-74)  /* structure failed validation      */
#define OC_NTFS_ERR_UNSUP     (-95)  /* valid on disk, not implemented   */
#define OC_NTFS_ERR_DIRTY     (-16)  /* volume needs $LogFile replay     */

/* On-disk magic values (little-endian u32 at record offset 0). */
#define OC_NTFS_MAGIC_FILE   0x454C4946u   /* "FILE" - MFT record      */
#define OC_NTFS_MAGIC_INDX   0x58444E49u   /* "INDX" - index buffer    */
#define OC_NTFS_MAGIC_BAAD   0x44414142u   /* "BAAD" - failed fixup    */
#define OC_NTFS_MAGIC_HOLE   0x454C4F48u   /* "HOLE" - sparse record   */
#define OC_NTFS_OEM_ID       0x202020205346544Eull  /* "NTFS    "       */

/* Attribute type codes (ATTR_TYPES).  Only the ones this core actually
 * walks are listed; the enum value IS the on-disk u32. */
#define OC_NTFS_AT_STANDARD_INFORMATION  0x10u
#define OC_NTFS_AT_ATTRIBUTE_LIST        0x20u
#define OC_NTFS_AT_FILE_NAME             0x30u
#define OC_NTFS_AT_OBJECT_ID             0x40u
#define OC_NTFS_AT_SECURITY_DESCRIPTOR   0x50u
#define OC_NTFS_AT_VOLUME_NAME           0x60u
#define OC_NTFS_AT_VOLUME_INFORMATION    0x70u
#define OC_NTFS_AT_DATA                  0x80u
#define OC_NTFS_AT_INDEX_ROOT            0x90u
#define OC_NTFS_AT_INDEX_ALLOCATION      0xA0u
#define OC_NTFS_AT_BITMAP                0xB0u
#define OC_NTFS_AT_REPARSE_POINT         0xC0u
#define OC_NTFS_AT_EA_INFORMATION        0xD0u
#define OC_NTFS_AT_EA                    0xE0u
#define OC_NTFS_AT_PROPERTY_SET          0xF0u
#define OC_NTFS_AT_LOGGED_UTILITY_STREAM 0x100u
#define OC_NTFS_AT_END                   0xFFFFFFFFu

/* Attribute flags (ATTR_FLAGS). */
#define OC_NTFS_ATTR_FLAG_COMPRESSED     0x0001u
#define OC_NTFS_ATTR_FLAG_ENCRYPTED      0x4000u
#define OC_NTFS_ATTR_FLAG_SPARSE         0x8000u

/* MFT record flags (MFT_RECORD_FLAGS). */
#define OC_NTFS_MFT_IN_USE               0x0001u
#define OC_NTFS_MFT_IS_DIRECTORY         0x0002u
/* The record owns named indexes rather than directory entries ($Secure,
 * $Extend's children).  ntfs-3g refuses to open such a file without it. */
#define OC_NTFS_MFT_IS_VIEW_INDEX        0x0008u

/* Well-known system MFT record numbers (NTFS_SYSTEM_FILES). */
#define OC_NTFS_FILE_MFT       0u
#define OC_NTFS_FILE_MFTMIRR   1u
#define OC_NTFS_FILE_LOGFILE   2u
#define OC_NTFS_FILE_VOLUME    3u
#define OC_NTFS_FILE_ATTRDEF   4u
#define OC_NTFS_FILE_ROOT      5u
#define OC_NTFS_FILE_BITMAP    6u
#define OC_NTFS_FILE_BOOT      7u
#define OC_NTFS_FILE_BADCLUS   8u
#define OC_NTFS_FILE_SECURE    9u
#define OC_NTFS_FILE_UPCASE   10u
#define OC_NTFS_FILE_EXTEND   11u
#define OC_NTFS_FILE_FIRST_USER 16u

/* $FILE_NAME attribute namespace bits (FILE_NAME_TYPE_FLAGS). */
#define OC_NTFS_FN_POSIX      0u
#define OC_NTFS_FN_WIN32      1u
#define OC_NTFS_FN_DOS        2u
#define OC_NTFS_FN_WIN32_DOS  3u

#define OC_NTFS_MAX_NAME     255u   /* NTFS path component, UTF-16 chars */
#define OC_NTFS_MAX_PATH     1024u  /* our own bound, in bytes           */
#define OC_NTFS_SECTOR       512u   /* NTFS_BLOCK_SIZE                   */

/* ------------------------------------------------------------------ */
/* Environment: the ONLY interface between this core and a kernel.    */
/*                                                                    */
/* Every callback takes `ctx` back verbatim, so one kernel may serve   */
/* several mounted volumes with distinct contexts.  Offsets and sizes  */
/* are in BYTES and need not be sector-aligned except where the NTFS   */
/* structure demands it (the core only ever issues sector-aligned      */
/* reads for on-disk headers, and arbitrary byte ranges for file data, */
/* which the core splits itself).                                     */
/* ------------------------------------------------------------------ */
typedef struct {
    void *ctx;

    /* Read exactly `len` bytes at absolute byte `off` from the volume.
     * Return 0 on success, negative on failure.  A NULL here makes the
     * mount read-ONLY incapable (mount fails). */
    int (*read)(void *ctx, oc_ntfs_u64 off, void *buf, oc_ntfs_u32 len);

    /* Write exactly `len` bytes.  A NULL here is legal and yields a
     * read-only mount - every mutating call then returns OC_NTFS_ERR_ROFS
     * instead of pretending. */
    int (*write)(void *ctx, oc_ntfs_u64 off, const void *buf, oc_ntfs_u32 len);

    /* Allocate `len` bytes, return NULL on failure.  Alignment is the
     * caller's problem (the core only needs byte alignment). */
    void *(*alloc)(void *ctx, oc_ntfs_u32 len);

    /* Release a pointer returned by alloc.  NULL is tolerated when alloc
     * is NULL (both must be NULL or both set). */
    void (*free)(void *ctx, void *ptr);
} oc_ntfs_env_t;

/* ------------------------------------------------------------------ */
/* Mounted volume.  Opaque to callers; they only pass the pointer.    */
/* ------------------------------------------------------------------ */
typedef struct oc_ntfs_vol oc_ntfs_vol_t;

/* A cursor over a directory, filled by oc_ntfs_readdir. */
typedef struct {
    char name[OC_NTFS_MAX_NAME + 1];  /* UTF-8 (best-effort from UTF-16) */
    oc_ntfs_u64 size;                 /* file size in bytes             */
    oc_ntfs_u32 is_dir;               /* 1 = directory, 0 = file        */
    oc_ntfs_u32 mft_ref;              /* MFT record number              */
} oc_ntfs_dirent_t;

/* A file stat result. */
typedef struct {
    oc_ntfs_u64 size;
    oc_ntfs_u32 is_dir;
    oc_ntfs_u32 mft_ref;
    oc_ntfs_u64 ctime;                /* NTFS FILETIME (100ns since 1601) */
    oc_ntfs_u64 mtime;
} oc_ntfs_stat_t;

/* ------------------------------------------------------------------ */
/* Volume lifecycle.                                                  */
/* ------------------------------------------------------------------ */

/* Geometry the core learned from the boot sector - useful to a caller
 * that wants to print what it mounted.  Never NULL-filled on failure. */
typedef struct {
    oc_ntfs_u32 bytes_per_sector;
    oc_ntfs_u32 sectors_per_cluster;
    oc_ntfs_u32 cluster_size;
    oc_ntfs_u64 total_sectors;
    oc_ntfs_u64 total_clusters;
    oc_ntfs_s64 mft_lcn;
    oc_ntfs_s64 mftmirr_lcn;
    oc_ntfs_u32 mft_record_size;      /* bytes */
    oc_ntfs_u32 index_record_size;    /* bytes */
    oc_ntfs_u64 volume_serial;
    oc_ntfs_u32 read_only;            /* 1 when env.write was NULL */
} oc_ntfs_geometry_t;

/* Mount the NTFS volume whose bytes are reachable through `env`.
 * Validates the boot sector, loads $MFT's own mapping pairs, and caches
 * the root directory record.
 *
 * A volume whose $Volume dirty flag says the log needs replay is refused
 * with OC_NTFS_ERR_DIRTY rather than mounted in an inconsistent state -
 * unless `allow_dirty` is non-zero, which a recovery tool may pass to
 * force a best-effort read-only mount.
 *
 * Returns OC_NTFS_OK and stores the volume in *out, or a negative code. */
int oc_ntfs_mount(const oc_ntfs_env_t *env, int allow_dirty,
                  oc_ntfs_vol_t **out);

/* Unmount and release everything the mount allocated. */
void oc_ntfs_umount(oc_ntfs_vol_t *v);

/* Copy the geometry out (for status printing). */
void oc_ntfs_geometry(const oc_ntfs_vol_t *v, oc_ntfs_geometry_t *g);

/* ------------------------------------------------------------------ */
/* Path operations.  Paths are '/'-separated, absolute from the volume */
/* root, case-insensitive the way NTFS is.  A leading '/' is optional. */
/* ------------------------------------------------------------------ */

/* stat a path.  Returns OC_NTFS_OK or a negative code. */
int oc_ntfs_stat(oc_ntfs_vol_t *v, const char *path, oc_ntfs_stat_t *st);

/* Read up to `len` bytes at byte `off` from a regular file.  Returns the
 * byte count read (>= 0, possibly short at EOF) or a negative code. */
oc_ntfs_s64 oc_ntfs_read_file(oc_ntfs_vol_t *v, const char *path,
                              oc_ntfs_u64 off, void *buf, oc_ntfs_u32 len);

/* Write `len` bytes at byte `off`, growing the file as needed.  A write
 * past EOF leaves a zero-filled gap (NTFS's initialized_size rule is
 * honoured).  Returns the byte count written or a negative code. */
oc_ntfs_s64 oc_ntfs_write_file(oc_ntfs_vol_t *v, const char *path,
                               oc_ntfs_u64 off, const void *buf,
                               oc_ntfs_u32 len);

/* Enumerate `dir` entry `index` (0-based).  Returns OC_NTFS_OK and fills
 * *out, 1 when `index` is one past the last entry, or a negative code. */
int oc_ntfs_readdir(oc_ntfs_vol_t *v, const char *dir, oc_ntfs_u32 index,
                    oc_ntfs_dirent_t *out);

/* Create a regular file (optionally with initial contents).  Existing
 * target returns OC_NTFS_ERR_EXIST. */
int oc_ntfs_create_file(oc_ntfs_vol_t *v, const char *path);

/* Create a directory.  Parent must exist. */
int oc_ntfs_mkdir(oc_ntfs_vol_t *v, const char *path);

/* Delete a regular file. */
int oc_ntfs_unlink(oc_ntfs_vol_t *v, const char *path);

/* Delete an empty directory. */
int oc_ntfs_rmdir(oc_ntfs_vol_t *v, const char *path);

/* Rename/move within the same volume. */
int oc_ntfs_rename(oc_ntfs_vol_t *v, const char *oldpath, const char *newpath);

/* Truncate a file to `size` bytes (grow = zero fill, shrink = free the
 * tail clusters). */
int oc_ntfs_truncate(oc_ntfs_vol_t *v, const char *path, oc_ntfs_u64 size);

/* ------------------------------------------------------------------ */
/* Diagnostics - what a test harness needs to prove real work.        */
/* ------------------------------------------------------------------ */
typedef struct {
    oc_ntfs_u64 sectors_read;
    oc_ntfs_u64 sectors_written;
    oc_ntfs_u64 mft_records_read;
    oc_ntfs_u64 mft_records_written;
    oc_ntfs_u64 clusters_allocated;
    oc_ntfs_u64 clusters_freed;
    oc_ntfs_u64 fixups_applied;       /* multi-sector-transfer repairs */
    oc_ntfs_u64 resident_reads;
    oc_ntfs_u64 nonresident_reads;
    oc_ntfs_u64 runs_walked;
} oc_ntfs_stats_t;

void oc_ntfs_get_stats(const oc_ntfs_vol_t *v, oc_ntfs_stats_t *out);
void oc_ntfs_reset_stats(oc_ntfs_vol_t *v);

/* ------------------------------------------------------------------ */
/* Formatting - the OCSE install path needs a real mkfs.ntfs.         */
/*                                                                    */
/* This writes an NTFS 3.1 volume layout: boot sector, $MFT plus the   */
/* metadata system files ($MFT, $MFTMirr, $LogFile, $Volume, $AttrDef, */
/* root, $Bitmap, $Boot, $BadClus, $Secure, $UpCase, $Extend), an      */
/* empty root directory, and a valid $Bitmap covering every cluster.   */
/* The result mounts on Windows and on this core.                     */
/* ------------------------------------------------------------------ */
typedef struct {
    oc_ntfs_u32 bytes_per_sector;    /* 512 or 4096                    */
    oc_ntfs_u32 sectors_per_cluster; /* power of two, 1..128           */
    oc_ntfs_u64 total_sectors;       /* volume size in sectors         */
    oc_ntfs_u64 volume_serial;       /* 0 = derive one                 */
    const char *volume_label;        /* NULL = "OpenCube"              */
} oc_ntfs_mkfs_params_t;

/* Recommended geometry for a volume of `total_sectors` 512-byte sectors.
 * Fills *p (leaving caller-set fields alone when they are non-zero). */
void oc_ntfs_mkfs_defaults(oc_ntfs_u64 total_sectors,
                           oc_ntfs_mkfs_params_t *p);

/* Write a fresh NTFS volume through `env`.  DESTROYS existing content.
 * Returns OC_NTFS_OK or a negative code. */
int oc_ntfs_mkfs(const oc_ntfs_env_t *env, const oc_ntfs_mkfs_params_t *p);

#ifdef __cplusplus
}
#endif

#endif /* OC_FS_NTFS_H */
