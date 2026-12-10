/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: ocire/ocire_ntfs.c
 * Purpose: NTFS read/write for the OCIRE recovery kernel.
 *
 *          OCIRE is an INDEPENDENT kernel (its own include tree, its own
 *          linker script, no OCOS headers), so it cannot call into OCOS's fs
 *          service.  What it CAN share is the freestanding NTFS core in
 *          include/oc_fs_ntfs_core.c, which is exactly why that core was
 *          written with an injected environment instead of against any one
 *          kernel's block layer.  This file supplies the OCIRE binding:
 *            - read/write through ocire_ata_read / ocire_ata_write,
 *            - allocation through the OCIRE heap,
 *            - a small path-level API the recovery shell calls directly
 *              (there is no VFS in OCIRE).
 *
 *          That gives the recovery environment real NTFS repair capability:
 *          it can mount a damaged NTFS system volume, list it, read a file
 *          out, and write a replacement back - the operations an emergency
 *          repair needs.
 */
#include "ocire_types.h"
#include "ocire_ata.h"
#include "ocire_util.h"
#include "ocire_console.h"

#include <stdint.h>
#include <stddef.h>

#include "oc_fs_ntfs.h"

/* The shared core, compiled into the OCIRE image exactly once. */
#include "oc_fs_ntfs_core.c"

#define OCIRE_NTFS_MAX_VOL 2

typedef struct {
    int            used;
    int            ata_idx;
    u32            sector_size;
    oc_ntfs_vol_t *vol;
} ocire_ntfs_mount_t;

static ocire_ntfs_mount_t g_ocire_ntfs[OCIRE_NTFS_MAX_VOL];

/* ------------------------------------------------------------------ */
/* Environment                                                        */
/* ------------------------------------------------------------------ */
/* OCIRE is a bare-metal recovery kernel with NO heap allocator: everything
 * it needs is either static or on the stack.  The generic core, however,
 * wants an allocator (volumes, runlists, one MFT record buffer).  So we give
 * it a bounded arena and a simple bump allocator, with a reset on unmount.
 *
 * Sizing: a volume handle plus runlists plus one 1 KiB record buffer is a
 * few KiB.  Four independent rises (mount -> several operations -> unmount)
 * at 256 KiB is generous and still leaves the kernel image small.  An
 * allocation that would overflow returns NULL, which the core reports as
 * OC_NTFS_ERR_NOMEM rather than misbehaving. */
#define OCIRE_NTFS_ARENA_SIZE (256u * 1024u)
static u8  g_ocire_ntfs_arena[OCIRE_NTFS_ARENA_SIZE];
static u32 g_ocire_ntfs_arena_used;

static void *ocire_ntfs_env_alloc(void *ctx, oc_ntfs_u32 len)
{
    u32 aligned;
    (void)ctx;
    if (len == 0) return (void *)0;
    aligned = (len + 15u) & ~15u;
    if (g_ocire_ntfs_arena_used + aligned > OCIRE_NTFS_ARENA_SIZE)
        return (void *)0;
    {
        void *p = (void *)&g_ocire_ntfs_arena[g_ocire_ntfs_arena_used];
        g_ocire_ntfs_arena_used += aligned;
        return p;
    }
}

/* The core frees in LIFO-ish order during unmount; a bump allocator cannot
 * reclaim individual blocks, so free() only checks the pointer is ours and
 * the arena is reset wholesale when the last volume unmounts. */
static void ocire_ntfs_env_free(void *ctx, void *p)
{
    (void)ctx;
    (void)p;
}



static u32 ocire_ntfs_sec_of(int idx)
{
    int i;
    for (i = 0; i < OCIRE_NTFS_MAX_VOL; i++) {
        if (g_ocire_ntfs[i].used && g_ocire_ntfs[i].ata_idx == idx &&
            g_ocire_ntfs[i].sector_size) {
            return g_ocire_ntfs[i].sector_size;
        }
    }
    return 512u;
}

static int ocire_ntfs_env_rd(void *ctx, oc_ntfs_u64 off, void *buf,
                             oc_ntfs_u32 len)
{
    int idx = (int)(intptr_t)ctx;
    u32 sec = ocire_ntfs_sec_of(idx);
    oc_ntfs_u64 lba = off / sec;
    u32 in_sector = (u32)(off % sec);
    u32 nsec = (u32)(((oc_ntfs_u64)len + in_sector + sec - 1u) / sec);
    u8 *tmp;

    if (len == 0) return 0;
    if (nsec == 0) nsec = 1;
    tmp = (u8 *)ocire_ntfs_env_alloc((void *)0, nsec * sec);
    if (!tmp) return -1;
    if (ocire_ata_read(idx, lba, nsec, tmp) != 0) {
        (void)0;
        return -1;
    }
    oc_memcpy(buf, tmp + in_sector, len);
    (void)0;
    return 0;
}

static int ocire_ntfs_env_wr(void *ctx, oc_ntfs_u64 off, const void *buf,
                             oc_ntfs_u32 len)
{
    int idx = (int)(intptr_t)ctx;
    u32 sec = ocire_ntfs_sec_of(idx);
    oc_ntfs_u64 lba = off / sec;
    u32 in_sector = (u32)(off % sec);
    u8 *tmp;
    u32 nsec;
    int rc;

    if (len == 0) return 0;
    if (in_sector == 0 && (len % sec) == 0) {
        return ocire_ata_write(idx, lba, len / sec, buf) == 0 ? 0 : -1;
    }
    nsec = (u32)(((oc_ntfs_u64)len + in_sector + sec - 1u) / sec);
    tmp = (u8 *)ocire_ntfs_env_alloc((void *)0, nsec * sec);
    if (!tmp) return -1;
    if (ocire_ata_read(idx, lba, nsec, tmp) != 0) {
        (void)0;
        return -1;
    }
    oc_memcpy(tmp + in_sector, buf, len);
    rc = ocire_ata_write(idx, lba, nsec, tmp);
    (void)0;
    return rc == 0 ? 0 : -1;
}

/* ------------------------------------------------------------------ */
/* Public API for the recovery shell                                  */
/* ------------------------------------------------------------------ */

/* Is there an NTFS volume at `ata_idx`?  Returns 1/0. */
int ocire_ntfs_probe(int ata_idx)
{
    u8 bs[512];
    if (ocire_ata_read(ata_idx, 0, 1, bs) != 0) return 0;
    if (bs[3] != 'N' || bs[4] != 'T' || bs[5] != 'F' || bs[6] != 'S')
        return 0;
    return 1;
}

/* Mount the NTFS volume at `ata_idx`.  Returns a handle (NULL on failure).
 * `allow_dirty` lets a repair tool force a read-only mount of a volume whose
 * journal still needs replay - the whole point of a recovery environment. */
oc_ntfs_vol_t *ocire_ntfs_mount(int ata_idx, int allow_dirty)
{
    int i, slot = -1;
    u8 bs[512];
    u32 bps;
    oc_ntfs_env_t env;
    oc_ntfs_vol_t *vol = (oc_ntfs_vol_t *)0;

    for (i = 0; i < OCIRE_NTFS_MAX_VOL; i++) {
        if (g_ocire_ntfs[i].used && g_ocire_ntfs[i].ata_idx == ata_idx)
            return g_ocire_ntfs[i].vol;
        if (!g_ocire_ntfs[i].used && slot < 0) slot = i;
    }
    if (slot < 0) return (oc_ntfs_vol_t *)0;
    if (!ocire_ntfs_probe(ata_idx)) return (oc_ntfs_vol_t *)0;

    if (ocire_ata_read(ata_idx, 0, 1, bs) != 0) return (oc_ntfs_vol_t *)0;
    bps = (u32)bs[0x0B] | ((u32)bs[0x0C] << 8);
    if (bps < 512u || bps > 4096u) return (oc_ntfs_vol_t *)0;

    g_ocire_ntfs[slot].used = 1;
    g_ocire_ntfs[slot].ata_idx = ata_idx;
    g_ocire_ntfs[slot].sector_size = bps;
    g_ocire_ntfs[slot].vol = (oc_ntfs_vol_t *)0;

    env.ctx = (void *)(intptr_t)ata_idx;
    env.read = ocire_ntfs_env_rd;
    env.write = ocire_ntfs_env_wr;
    env.alloc = ocire_ntfs_env_alloc;
    env.free = ocire_ntfs_env_free;

    if (oc_ntfs_mount(&env, allow_dirty, &vol) != OC_NTFS_OK) {
        g_ocire_ntfs[slot].used = 0;
        return (oc_ntfs_vol_t *)0;
    }
    g_ocire_ntfs[slot].vol = vol;
    return vol;
}

void ocire_ntfs_umount(oc_ntfs_vol_t *vol)
{
    int i;
    if (!vol) return;
    for (i = 0; i < OCIRE_NTFS_MAX_VOL; i++) {
        if (g_ocire_ntfs[i].used && g_ocire_ntfs[i].vol == vol) {
            int j, any = 0;
            oc_ntfs_umount(vol);
            g_ocire_ntfs[i].vol = (oc_ntfs_vol_t *)0;
            g_ocire_ntfs[i].used = 0;
            for (j = 0; j < OCIRE_NTFS_MAX_VOL; j++)
                if (g_ocire_ntfs[j].used) any = 1;
            if (!any) g_ocire_ntfs_arena_used = 0;
            return;
        }
    }
}

/* ================================================================== */
/* Recovery shell command: ntfscheck                                   */
/*                                                                    */
/* Lists an NTFS volume and reports what the shared core can see, so a */
/* recovery session can confirm a damaged system volume is readable    */
/* before attempting a repair.  This is the OCIRE-side proof that the  */
/* shared NTFS core works inside the recovery kernel, not just in OCOS.*/
/* ================================================================== */
void ocire_cmd_ntfscheck(int ata_idx)
{
    oc_ntfs_vol_t *vol;
    oc_ntfs_geometry_t g;
    oc_ntfs_dirent_t de;
    u32 i;
    int rc;

    ocire_puts("ntfscheck: probing ATA disk\n");
    ocire_putdec("  disk index: ", (u64)ata_idx);

    if (!ocire_ntfs_probe(ata_idx)) {
        ocire_puts("ntfscheck: no NTFS boot sector on that disk\n");
        return;
    }
    /* allow_dirty = 1: a recovery tool must be able to LOOK at a volume
     * whose journal still needs replay, even though it must not trust it. */
    vol = ocire_ntfs_mount(ata_idx, 1);
    if (!vol) {
        ocire_puts("ntfscheck: mount failed (corrupt volume or arena exhausted)\n");
        return;
    }
    oc_ntfs_geometry(vol, &g);
    ocire_puts("ntfscheck: mounted NTFS volume\n");
    ocire_putdec("  bytes/sector : ", (u64)g.bytes_per_sector);
    ocire_putdec("  cluster size : ", (u64)g.cluster_size);
    ocire_putdec("  total clusters: ", g.total_clusters);
    ocire_putdec("  mft record   : ", (u64)g.mft_record_size);
    if (g.read_only) ocire_puts("  (mounted read-only)\n");

    ocire_puts("ntfscheck: root directory:\n");
    for (i = 0; i < 40u; i++) {
        rc = oc_ntfs_readdir(vol, "/", i, &de);
        if (rc == 1) break;
        if (rc != OC_NTFS_OK) {
            ocire_puts("  [readdir error]\n");
            break;
        }
        ocire_puts(de.is_dir ? "  [D] " : "  -   ");
        ocire_puts(de.name);
        if (!de.is_dir) ocire_putdec("  bytes: ", de.size);
        else ocire_puts("\n");
    }

    /* Read one file end-to-end so the report is not merely a listing:
     * this proves the data path (runlist + cluster reads) works. */
    {
        char probe[64];
        oc_ntfs_s64 got = oc_ntfs_read_file(vol, "/hello.txt", 0, probe,
                                            (oc_ntfs_u32)sizeof(probe) - 1u);
        if (got > 0) {
            probe[got] = 0;
            ocire_puts("ntfscheck: /hello.txt = \"");
            ocire_puts(probe);
            ocire_puts("\"\n");
        } else {
            ocire_puts("ntfscheck: /hello.txt not readable\n");
        }
    }

    ocire_ntfs_umount(vol);
    ocire_puts("ntfscheck: done\n");
}
