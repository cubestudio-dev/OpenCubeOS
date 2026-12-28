/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-runtime-hardening-and-experience-rebase
 * File: ocbl/efi/ocbl_ramdisk.c
 * Purpose: the RAW flavor's ocbl_disk.h backend - the whole boot ISO
 *          as a single read-only RAM disk (the buffer OCRMECL read
 *          from the boot medium before ExitBootServices, handed over
 *          through interface/boot_handoff.h), and, since
 *          WP-11b-realtek-wired-nic-fix5 (K-07), the ATA disks of the
 *          legacy IDE slots (ocbl_ide.c) behind it.
 *
 *          Drive 0 is the RAM copy of the ISO: cdrom-class, 2048-byte
 *          sectors, reads served by plain memcpy.  Drives 1.. are the
 *          ATA disks ocbl_ide_init() found: hard-disk class, 512-byte
 *          sectors, programmed I/O.  The scanner, the filesystem and
 *          the loader layers treat them alike, so the UEFI track now
 *          scans the installed system, its A/B volume and the OCIRE
 *          recovery disk exactly like the BIOS track.
 */
#include "ocbl_efi_def.h"
#include "ocbl_ide.h"
#include "../common/ocbl_disk.h"
#include "../common/ocbl_serial.h"
#include "boot_handoff.h"

static const u8* g_iso;
static u64 g_sectors;

void ocbl_ramdisk_init(const ocr_uefi_handoff_t* h)
{
    g_iso = (const u8*)(u64)h->iso_base;
    g_sectors = h->iso_size / 2048;
    ocbl_serial_puts("[raw] ram disk: ISO ");
    ocbl_serial_dec(h->iso_size);
    ocbl_serial_puts(" bytes (");
    ocbl_serial_dec(g_sectors);
    ocbl_serial_puts(" sectors of 2048)\r\n");
    /* the native disks come after the RAM ISO in the drive list */
    ocbl_ide_init();
}

/* ---- the ocbl_disk.h contract: drive 0 = the RAM ISO, 1.. = ATA disks ---- */

static bool ide_index(u8 drive, u32* idx)
{
    if (drive == 0) return false;
    if ((u32)(drive - 1) >= ocbl_ide_count()) return false;
    *idx = (u32)(drive - 1);
    return true;
}

u32 ocbl_disk_enumerate(u8* drives, u32 max)
{
    if (max < 1)
        return 0;
    drives[0] = 0;
    u32 n = ocbl_ide_count();
    if (n > max - 1) n = max - 1;
    for (u32 i = 0; i < n; i++)
        drives[1 + i] = (u8)(1 + i);
    return 1 + n;
}

u8 ocbl_disk_kind(u8 drive)
{
    return drive == 0 ? 1 : 0;          /* 0: cdrom-like, 2048-byte; else hard disk */
}

bool ocbl_disk_ext_ok(u8 drive)
{
    (void)drive;
    return true;
}

bool ocbl_disk_probe(u8 drive)
{
    if (drive == 0) return g_iso != 0;
    u32 idx;
    return ide_index(drive, &idx);
}

bool ocbl_disk_geom(u8 drive, u64* total_sectors, u16* bytes_per_sector)
{
    if (drive == 0) {
        if (total_sectors)
            *total_sectors = g_sectors;
        if (bytes_per_sector)
            *bytes_per_sector = 2048;
        return true;
    }
    u32 idx;
    if (!ide_index(drive, &idx)) return false;
    if (total_sectors)
        *total_sectors = ocbl_ide_sectors(idx);
    if (bytes_per_sector)
        *bytes_per_sector = 512;
    return true;
}

bool ocbl_disk_read(u8 drive, u64 lba, u16 nsec, void* buf)
{
    if (drive == 0) {
        if (!g_iso || nsec == 0)
            return false;
        if (lba + nsec > g_sectors)
            return false;
        const u8* src = g_iso + lba * 2048;
        for (u64 i = 0; i < (u64)nsec * 2048; i++)
            ((u8*)buf)[i] = src[i];
        return true;
    }
    u32 idx;
    if (!ide_index(drive, &idx)) return false;
    return ocbl_ide_read(idx, lba, nsec, buf);
}

bool ocbl_disk_write(u8 drive, u64 lba, u16 nsec, const void* buf)
{
    if (drive == 0)
        return false;                   /* the RAM ISO is read-only */
    u32 idx;
    if (!ide_index(drive, &idx)) return false;
    return ocbl_ide_write(idx, lba, nsec, buf);
}
