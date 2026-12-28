/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP05-ocbl
 * File: ocbl/common/ocbl_part.c
 * Purpose: MBR + GPT partition table decode (see ocbl_part.h).
 */
#include "ocbl_part.h"
#include "ocbl_disk.h"
#include "ocbl_fs.h"

/* ocbl_fs.h is still included for the ocbl_fs_pbuf() scratch window that
 * the FS layer shares; this file no longer decodes sectors itself - the
 * unified decoder keeps its own windows. */


/* --------------------------------------------------------------------
 * WP-10d: unified partition-table decoder.
 *
 * Everything below delegates to include/oc_part_core.c - the ONE decoder
 * all four kernels (OCBL, OCOS, OCSE, OCIRE) now share.  Before this, the
 * four components each carried their own MBR/GPT walker and they had
 * drifted apart: this file had no GPT header CRC32, no partition-entry
 * array CRC32, no backup-header fallback and no extended/logical MBR
 * partitions, while OCOS/OCSE had the CRCs but still no logical
 * partitions, and OCIRE had a private ESP-only walker.
 *
 * The shared core is `#include`d, not linked (same pattern as
 * include/oc_fs_ntfs_core.c): every kernel image gets exactly one copy of
 * the symbols because exactly one translation unit pulls it in.
 *
 * What is deliberately KEPT here, because it is OCBL-specific and correct:
 *   - the OCBL_PT_SHADOW semantic (a 0xEE protective entry with no GPT
 *     header behind it is the OCIRE recovery FAT12 volume, NOT damage);
 *   - the "signature present but all slots empty" case (a whole-disk FAT
 *     volume can carry stray 0x55AA bytes) mapping to OCBL_PT_NONE;
 *   - the public ocbl_part_scan() signature and ocbl_partition_t layout,
 *     so ocbl_scan.c / ocbl_raw.c need no change.
 * -------------------------------------------------------------------- */
#include "oc_part_core.h"
#include "oc_part_core.c"   /* single implementation, one TU (see above) */

/* Bridge the shared decoder's environment to ocbl_disk_read().  The
 * decoder issues offset-based reads; OCBL only speaks LBA, so the sector
 * size is applied here in one place instead of everywhere.
 *
 * WP-10d live-caught defect (must not regress): the bounce buffer MUST be
 * sized from the DEVICE sector size, not from the decoder's 512-byte
 * logical view.  This machine's El Torito CD reports `2048 B` sectors and
 * ocbl_scan_all() passes that straight in; an earlier revision read into a
 * fixed 512-byte stack buffer, so int 13h wrote 2048 bytes over 1536 bytes
 * of live stack, clobbered the caller's return address and the kernel died
 * with "#UD invalid-opcode at rip=0x3" (garbage return address) right after
 * the first partition-table read.  The buffer is therefore statically sized
 * to the largest sector the BIOS DAP can address and sized down at runtime;
 * it is static because OCBL boots on a 46 KiB stack (OCBL_STACK_TOP). */
#define OCBL_PART_SEC_MAX  2048u

typedef struct {
    u8  drive;
    u32 ssz;
} _ocbl_part_ctx_t;

static oc_part_u8 _ocbl_part_sec[OCBL_PART_SEC_MAX];

static int _ocbl_part_read(void* ctx, oc_part_u64 off, void* buf,
                           oc_part_u32 len)
{
    _ocbl_part_ctx_t* c = (_ocbl_part_ctx_t*)ctx;
    oc_part_u8* p = (oc_part_u8*)buf;
    oc_part_u32 done = 0;
    u64 addr;

    if (!c || !p || c->ssz < 512)
        return -1;
    if (c->ssz > OCBL_PART_SEC_MAX)
        return -1;              /* wider than the BIOS transfer window */
    if ((c->ssz & (c->ssz - 1)) != 0)
        return -1;              /* DAP needs a power-of-two sector */
    /* ocbl_disk_read() refuses any buffer at or above 1 MiB (real-mode
     * DAP limit) - reject up front instead of failing per sector.  The
     * RAW flavor has no such limit (it is a 64-bit image loaded high and
     * its disks are read by memcpy and programmed I/O); with the check
     * applied there, the partition decoder never read one sector and no
     * disk but the RAM ISO could ever be judged (K-07). */
#ifndef OCBL_FLAVOR_UEFI
    addr = (u64)(u32)(u64)(void*)p;
    if (addr + len >= 0x100000ull)
        return -1;
#else
    (void)addr;
#endif

    while (done < len) {
        oc_part_u32 cur = (oc_part_u32)((off + done) % c->ssz);
        oc_part_u64 lba = (off + done) / c->ssz;
        oc_part_u32 n = c->ssz - cur;

        if (n > len - done)
            n = len - done;
        /* One device sector at a time through the bounce window: the
         * decoder may ask for a partial sector or for a window that spans
         * sectors, and BIOS int 13h moves whole sectors only. */
        if (!ocbl_disk_read(c->drive, lba, 1, _ocbl_part_sec))
            return -1;
        for (oc_part_u32 i = 0; i < n; i++)
            p[done + i] = _ocbl_part_sec[cur + i];
        done += n;
    }
    return 0;
}

/* The decoder is read-only here: OCBL must never rewrite a table. */
static int _ocbl_part_write(void* ctx, oc_part_u64 off, const void* buf,
                            oc_part_u32 len)
{
    (void)ctx; (void)off; (void)buf; (void)len;
    return -1;
}

/* Map one decoded entry onto OCBL's public partition record.  The
 * OCBL-specific fields (is_esp, 1-based slot index, name) are derived here
 * so ocbl_scan.c keeps seeing exactly the layout it always had. */
static void _ocbl_part_copy(ocbl_part_table_t* out, const oc_part_entry_t* e)
{
    ocbl_partition_t* d;
    u32 n;

    if (out->count >= OCBL_PART_MAX)
        return;
    d = &out->parts[out->count];
    for (u32 i = 0; i < sizeof(*d); i++)
        ((u8*)d)[i] = 0;

    d->first_lba = e->start_lba;
    d->num_sectors = e->num_sectors;
    d->mbr_type = e->mbr_type;
    d->index = e->index;
    d->is_esp = (e->flags & OC_PART_FLAG_ESP) ? true : false;
    for (u32 i = 0; i < 16u; i++)
        d->gpt_type[i] = e->gpt_type[i];
    n = 0;
    while (n + 1u < OCBL_PART_NAME_MAX && e->name[n] != 0) {
        d->name[n] = e->name[n];
        n++;
    }
    d->name[n] = 0;
    out->count++;
}

bool ocbl_part_scan(u8 drive, u32 ssz, ocbl_part_table_t* out)
{
    _ocbl_part_ctx_t ctx;
    oc_part_env_t env;
    oc_part_table_t tbl;
    int rc;

    out->drive = drive;
    out->kind = OCBL_PT_NONE;
    out->count = 0;
    if (ssz < 512)
        return false;

    ctx.drive = drive;
    ctx.ssz = ssz;
    env.read = _ocbl_part_read;
    env.write = _ocbl_part_write;
    env.base_offset = 0;
    env.sector_size = ssz;
    env.ctx = &ctx;

    /* capacity 0: OCBL does not know the media size here, so the decoder
     * skips its range checks and accepts whatever geometry the table
     * declares (the FS mount below is the real validator). */
    rc = oc_part_scan(&env, 0, &tbl);
    if (rc != OC_PART_OK && rc != OC_PART_ERR_NOSIG)
        return false;

    switch (tbl.kind) {
    case OC_PART_KIND_MBR:
        out->kind = OCBL_PT_MBR;
        break;
    case OC_PART_KIND_GPT:
        out->kind = OCBL_PT_GPT;
        break;
    case OC_PART_KIND_SHADOW:
        /* OCBL-specific semantic: keep the OCIRE recovery volume. */
        out->kind = OCBL_PT_SHADOW;
        break;
    default:
        out->kind = OCBL_PT_NONE;
        return false;
    }

    for (u32 i = 0; i < tbl.count; i++)
        _ocbl_part_copy(out, &tbl.entries[i]);

    if (out->count == 0) {
        /* Signature present but every slot empty/invalid: a FAT boot
         * sector can carry stray bytes at 0x1BE (mformat IPL area) -
         * a whole-disk volume, not a table. */
        out->kind = OCBL_PT_NONE;
        return false;
    }
    return true;
}
