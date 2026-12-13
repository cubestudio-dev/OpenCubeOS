/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-10a
 * File: shell/shell_cmds_disk_test.c
 * Purpose: WP-10a storage-driver test commands (see header for the list).
 *
 * Design rules:
 *  - No fake data: every round-trip writes a real pattern through the
 *    driver under test, reads it back through the same driver, and
 *    verifies byte-for-byte.
 *  - No silent damage: pattern writes target the tail of the disk
 *    (sectors [size-16, size)), and the original content is saved and
 *    restored afterwards.  partition_test saves/restores LBA 0..33.
 *  - fs_mount_test requires an explicit device argument (never formats
 *    anything implicitly, protects the /etc volume on hda).
 *  - real_hw_test reports NOT RUN when running in a VM - honest output
 *    instead of a fake PASS.
 */
#include "svc_block_cmds.h"
#include "core_kcap.h"
#include "svc_block_drivers.h"
#include "svc_block_cache.h"
#include "svc_block_part.h"
#include "drv_storage_ahci.h"
#include "drv_storage_nvme.h"
#include "drv_storage_ata_dma.h"
#include "drv_storage_ata.h"
#include "drv_storage_virtio_blk.h"  /* WP-10c: virtio-blk stress + conc */
#include "drv_storage_scsi.h"       /* WP-10c: SCSI/LSI stress           */
#include "svc_net_drivers.h"       /* WP-10b: real_hw_test NIC section */
#include "svc_audio_drivers.h"       /* WP-10c: real_hw_test sound section */
#include "drv_usb_core.h"        /* WP-10d: real_hw_test USB section */
#include "drv_usb_hid.h"
#include "drv_usb_msc.h"
#include "drv_usb_serial.h"
#include "drv_usb_audio.h"
/* v2.0.0 (was shell_cmds_disk.h): the WP-10a shared helper decl. */
extern int driver_block_mkfs_fat32_device(int dev_idx);
#include "svc_fs_fat32.h"
#include "svc_fs_vfs.h"
#include "core_timer.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_heap.h"
#include "core_registry.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

/* ---- small report helpers ---- */

static void t_pass(const char *test, const char *what) {
    char line[96];
    strcpy(line, "["); strcat(line, test); strcat(line, "] ");
    strcat(line, what); strcat(line, " => PASS\n");
    screen_console_puts(line);
}

static void t_fail(const char *test, const char *what, const char *actual) {
    char line[140];
    strcpy(line, "["); strcat(line, test); strcat(line, "] ");
    strcat(line, what); strcat(line, " => FAIL (");
    strcat(line, actual); strcat(line, ")\n");
    screen_console_puts(line);
}

/* Read/write round-trip through the RAW (uncached) blk path so the
 * driver under test really moves data.  Sectors [lba, lba+count) must be
 * safe to clobber; the original content is restored.  Returns 0 PASS,
 * -1 FAIL. */
static int rw_roundtrip(const char *test, int dev_idx, u64 lba, u32 count) {
    /* Heap buffers: 3 x 8 KiB is too large for the kernel stack. */
    u8 *orig = (u8 *)kmalloc((u64)count * 512);
    u8 *back = (u8 *)kmalloc((u64)count * 512);
    u8 *pattern = (u8 *)kmalloc((u64)count * 512);
    if (!orig || !back || !pattern) {
        if (orig) kfree(orig);
        if (back) kfree(back);
        if (pattern) kfree(pattern);
        t_fail(test, "alloc buffers", "out of memory");
        return -1;
    }

    driver_block_device_t *d = driver_block_get_device(dev_idx);
    if (!d) {
        kfree(orig); kfree(back); kfree(pattern);
        t_fail(test, "get device", "not found"); return -1;
    }

    int rc = driver_block_read_sectors_raw(dev_idx, lba, count, orig);
    if (rc != 0) {
        char diag[120]; char n[24];
        strcpy(diag, l0_tr_("block_cmds_test_read_original_sectors_rc"));
        u64_to_str((u64)(rc < 0 ? -rc : rc), n); strcat(diag, n);
        strcat(diag, rc < 0 ? "(-)" : "");
        kfree(orig); kfree(back); kfree(pattern);
        t_fail(test, diag, "io error"); return -1;
    }
    /* Deterministic pattern: byte i at sector s = 0xA5 ^ (s*7 + i). */
    for (u32 s = 0; s < count; s++)
        for (int i = 0; i < 512; i++)
            pattern[s * 512 + i] = (u8)(0xA5u ^ ((s * 7u + (u32)i) & 0xFFu));

    rc = driver_block_write_sectors_raw(dev_idx, lba, count, pattern);
    if (rc != 0) {
        char diag[120]; char n[24];
        strcpy(diag, l0_tr_("block_cmds_test_write_pattern_rc"));
        u64_to_str((u64)(rc < 0 ? -rc : rc), n); strcat(diag, n);
        kfree(orig); kfree(back); kfree(pattern);
        t_fail(test, diag, "io error"); return -1;
    }
    rc = driver_block_read_sectors_raw(dev_idx, lba, count, back);
    if (rc != 0) {
        driver_block_write_sectors_raw(dev_idx, lba, count, orig);   /* restore */
        char diag[120]; char n[24];
        strcpy(diag, l0_tr_("block_cmds_test_read_back_pattern_rc"));
        u64_to_str((u64)(rc < 0 ? -rc : rc), n); strcat(diag, n);
        kfree(orig); kfree(back); kfree(pattern);
        t_fail(test, diag, "io error"); return -1;
    }
    int ok = (memcmp(back, pattern, (u64)count * 512) == 0);
    /* Restore original content regardless. */
    driver_block_write_sectors_raw(dev_idx, lba, count, orig);
    kfree(orig); kfree(back); kfree(pattern);
    if (!ok) { t_fail(test, "data compare", "read-back differs"); return -1; }

    char what[80]; char n[24];
    strcpy(what, l0_tr_("block_cmds_test_rw_roundtrip_lba"));
    u64_to_str(lba, n); strcat(what, n);
    strcat(what, " count=");
    u64_to_str(count, n); strcat(what, n);
    t_pass(test, what);
    return 0;
}

/* First device of a given blk type, or -1. */
static int first_dev_of_type(driver_block_type_t type) {
    for (int i = 0; i < BLK_MAX_DEVICES; i++) {
        driver_block_device_t *d = driver_block_get_device(i);
        if (d && d->type == type) return i;
    }
    return -1;
}

/* Tail LBA that is safe to clobber on a device. */
static u64 safe_test_lba(driver_block_device_t *d) {
    return (d->sectors > 32) ? d->sectors - 16 : d->sectors;
}

/* ---- driver_block_ahci_test ---- */

int blk_cmd_ahci_test(const char *args) {
    (void)args;
    int idx = first_dev_of_type(BLK_TYPE_AHCI);
    if (idx < 0) {
        t_fail("ahci_test", "AHCI drive presence", "no AHCI drive registered");
        return 1;
    }
    driver_block_device_t *d = driver_block_get_device(idx);
    char line[120]; char n[24];
    strcpy(line, l0_tr_("block_cmds_test_ahci_test_input_ahci_drive"));
    strcat(line, d->name);
    strcat(line, " sectors=");
    u64_to_str(d->sectors, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);
    driver_block_ahci_print_state();

    int fails = 0;
    if (d->sectors == 0) {
        t_fail("ahci_test", "capacity", "0 sectors"); fails++;
    } else {
        t_pass("ahci_test", "controller init + port discovery + capacity");
    }
    if (rw_roundtrip("ahci_test", idx, safe_test_lba(d), 8) != 0) fails++;
    return fails ? 1 : 0;
}

/* ---- driver_block_nvme_test ---- */

int blk_cmd_nvme_test(const char *args) {
    (void)args;
    int idx = first_dev_of_type(BLK_TYPE_NVME);
    if (idx < 0) {
        t_fail("nvme_test", "NVMe drive presence", "no NVMe drive registered");
        return 1;
    }
    driver_block_device_t *d = driver_block_get_device(idx);
    driver_block_nvme_print_state();

    int fails = 0;
    if (d->sectors == 0) {
        t_fail("nvme_test", "capacity", "0 sectors"); fails++;
    } else {
        t_pass("nvme_test", "controller init + Identify");
    }
    if (driver_block_nvme_num_io_queues() >= 1) {
        t_pass("nvme_test", "I/O queue pairs live");
    } else {
        t_fail("nvme_test", "I/O queue pairs", "0"); fails++;
    }
    if (rw_roundtrip("nvme_test", idx, safe_test_lba(d), 8) != 0) fails++;
    return fails ? 1 : 0;
}

/* ---- driver_block_ata_dma_test ---- */

int blk_cmd_ata_dma_test(const char *args) {
    (void)args;
    int idx = first_dev_of_type(BLK_TYPE_ATA);
    if (idx < 0) {
        t_fail("ata_dma_test", "ATA drive presence", "no ATA drive registered");
        return 1;
    }
    driver_block_device_t *d = driver_block_get_device(idx);
    driver_block_ata_dma_print_state();

    int fails = 0;
    int dma_drive = -1;
    for (int i = 0; i < 4; i++) if (driver_block_ata_dma_available(i)) dma_drive = i;
    if (dma_drive >= 0) {
        t_pass("ata_dma_test", "BMDMA controller + PRDT programmed");
    } else {
        t_fail("ata_dma_test", "BMDMA availability", "no drive on DMA path");
        fails++;
    }
    if (rw_roundtrip("ata_dma_test", idx, safe_test_lba(d), 8) != 0) fails++;

    /* DMA vs PIO timing on the same drive (256 sectors, tail area). */
    if (dma_drive >= 0 && d->sectors > 256 + 16) {
        u64 lba = d->sectors - 256 - 16;
        u8 *buf = (u8 *)kmalloc(256 * 512);
        if (buf) {
            u64 t0, t1, t2, t3;
            t0 = core_timer_ticks();
            (void)driver_block_ata_dma_read_sectors(dma_drive, lba, 256, buf);
            t1 = core_timer_ticks();
            (void)driver_block_ata_read_sectors(dma_drive, lba, 256, buf);
            t2 = core_timer_ticks();
            t3 = t2 - t1;   /* PIO ticks */
            t1 = t1 - t0;   /* DMA ticks */
            char line[120]; char n[24];
            strcpy(line, l0_tr_("block_cmds_test_ata_dma_test_input_read_sectors_expect_dma_f"));
            screen_console_puts(line);
            strcpy(line, l0_tr_("block_cmds_test_ata_dma_test_actual_dma"));
            u64_to_str(t1, n); strcat(line, n);
            strcat(line, l0_tr_("block_cmds_test_ticks_pio"));
            u64_to_str(t3, n); strcat(line, n);
            strcat(line, " ticks => ");
            strcat(line, (t1 <= t3) ? "PASS\n" : "FAIL (DMA slower)\n");
            screen_console_puts(line);
            if (t1 > t3) fails++;
            kfree(buf);
        }
    }
    return fails ? 1 : 0;
}

/* ---- driver_block_virtio_blk_test ---- */

int blk_cmd_virtio_blk_test(const char *args) {
    (void)args;
    int idx = first_dev_of_type(BLK_TYPE_VIRTIO);
    if (idx < 0) {
        t_fail("virtio_blk_test", "virtio drive presence", "no virtio-blk device");
        return 1;
    }
    driver_block_device_t *d = driver_block_get_device(idx);
    char line[120]; char n[24];
    strcpy(line, l0_tr_("block_cmds_test_virtio_blk_test_input_device"));
    strcat(line, d->name);
    strcat(line, " sectors=");
    u64_to_str(d->sectors, n); strcat(line, n);
    strcat(line, "\n");
    screen_console_puts(line);

    int fails = 0;
    /* WP-10a FIX verification: capacity must be non-zero (was 0 because
     * the legacy config was read from I/O offset 0x64 instead of 0x24). */
    if (d->sectors == 0) {
        t_fail("virtio_blk_test", "capacity nonzero", "0 sectors"); fails++;
    } else {
        t_pass("virtio_blk_test", "capacity nonzero (legacy cfg @0x14)");
    }
    if (rw_roundtrip("virtio_blk_test", idx, safe_test_lba(d), 8) != 0) fails++;
    return fails ? 1 : 0;
}

/* ---- disk_rw_test <dev> ---- */

int blk_cmd_disk_rw_test(const char *args) {
    if (!args[0]) {
        screen_console_puts(l0_tr_("block_cmds_test_usage_disk_rw_test_hda_sda_vda_nvme"));
        return 1;
    }
    int idx = driver_block_find_device(args);
    if (idx < 0) {
        t_fail("disk_rw_test", "device lookup", "not found");
        return 1;
    }
    /* WP-compat-and-security-hardening B2: the OCIRE recovery disk is
     * write-closed at the driver layer; report it as the expected
     * refusal instead of a mid-test failure (nothing was written). */
    if (driver_block_is_protected(idx)) {
        t_fail("disk_rw_test", "device gate", "EPERM: OCIRE recovery disk is write-protected");
        return 1;
    }
    driver_block_device_t *d = driver_block_get_device(idx);
    int fails = 0;
    if (rw_roundtrip("disk_rw_test", idx, safe_test_lba(d), 4) != 0) fails++;
    if (rw_roundtrip("disk_rw_test", idx, safe_test_lba(d) + 4, 1) != 0) fails++;
    /* Cached-layer consistency: write through the cached API, flush,
     * then verify through the raw API. */
    u64 lba = safe_test_lba(d) + 8;
    u8 orig[512], back[512], pat[512];
    /* BUG-0240 FIX (A15-14): the original sector must actually be READ
     * into the save buffer before the test touches the device. The old
     * code ignored the read's return value, so on an I/O error `orig`
     * held uninitialized stack bytes and the "restore" below wrote stack
     * garbage onto the disk (violating this file's "No silent damage"
     * rule). Fail fast BEFORE any write instead - if we never wrote,
     * there is nothing to restore. */
    if (driver_block_read_sectors_raw(idx, lba, 1, orig) != 0) {
        t_fail("disk_rw_test", "save original sector", "io error");
        return 1;
    }
    for (int i = 0; i < 512; i++) pat[i] = (u8)(0x5Au ^ i);
    int wrc = driver_block_write_sectors(idx, lba, 1, pat);
    if (wrc == 0) {
        driver_block_flush(driver_block_get_device(idx));
    }
    int brc = (wrc == 0) ? driver_block_read_sectors_raw(idx, lba, 1, back) : -1;
    /* Restore the TRUE original bytes read above (BUG-0240). */
    driver_block_write_sectors_raw(idx, lba, 1, orig);
    driver_block_flush(driver_block_get_device(idx));
    if (wrc != 0) {
        char diag[120]; char n[24];
        strcpy(diag, l0_tr_("block_cmds_test_cached_write_rc"));
        u64_to_str((u64)(wrc < 0 ? -wrc : wrc), n); strcat(diag, n);
        t_fail("disk_rw_test", "cached write + blk_flush", diag);
        fails++;
    } else if (brc != 0) {
        t_fail("disk_rw_test", "raw read-back after flush", "io error");
        fails++;
    } else if (memcmp(back, pat, 512) == 0) {
        t_pass("disk_rw_test", "cached write + blk_flush + raw verify");
    } else {
        t_fail("disk_rw_test", "cached write + blk_flush", "mismatch");
        fails++;
    }
    return fails ? 1 : 0;
}

/* ---- partition_test <dev> ---- */

int blk_cmd_partition_test(const char *args) {
    char devname[BLK_DEV_NAME_LEN];
    if (args[0]) {
        strncpy(devname, args, BLK_DEV_NAME_LEN - 1);
        devname[BLK_DEV_NAME_LEN - 1] = 0;
    } else {
        int idx = first_dev_of_type(BLK_TYPE_ATA);
        if (idx < 0) idx = first_dev_of_type(BLK_TYPE_AHCI);
        if (idx < 0) {
            screen_console_puts(l0_tr_("block_cmds_test_usage_partition_test"));
            return 1;
        }
        driver_block_device_t *d0 = driver_block_get_device(idx);
        strcpy(devname, d0->name);
    }
    int idx = driver_block_find_device(devname);
    if (idx < 0) {
        t_fail("partition_test", "device lookup", "not found");
        return 1;
    }

    /* Save LBA 0..33 (MBR + GPT area).
     *
     * Heap, not .bss: 17 KiB of static scratch pushed the kernel image past
     * the 0x400000 identity-window boundary. The heap is up long before a
     * test command can run, and this file's other tests already allocate
     * their scratch the same way. */
    u8 *gpt_last = NULL;
    u8 *saved = (u8*)kmalloc(34 * 512);
    if (!saved) {
        t_fail("partition_test", "alloc save buffer", "out of memory");
        return 1;
    }
    if (driver_block_read_sectors_raw(idx, 0, 34, saved) != 0) {
        t_fail("partition_test", "save LBA0..33", "io error");
        kfree(saved);
        return 1;
    }

    int fails = 0;
    driver_block_part_table_t tbl;

    /* --- MBR fixture: one FAT32 partition at LBA 2048, 2048 sectors. --- */
    {
        u8 mbr[512];
        memset(mbr, 0, 512);
        mbr[446 + 4] = 0x0B;                       /* type FAT32 */
        *(u32 *)(mbr + 446 + 8)  = 2048;           /* start LBA */
        *(u32 *)(mbr + 446 + 12) = 2048;           /* sectors */
        mbr[510] = 0x55; mbr[511] = 0xAA;
        driver_block_write_sectors_raw(idx, 0, 1, mbr);

        screen_console_puts(l0_tr_("block_cmds_test_partition_test_input_mbr_fixture_part_start"));
        screen_console_puts(l0_tr_("block_cmds_test_partition_test_expect_parse_type_mbr_count_s"));
        if (driver_block_part_parse(idx, &tbl) == 0 && tbl.table_type == PART_TYPE_MBR
            && tbl.count == 1 && tbl.parts[0].start_lba == 2048) {
            t_pass("partition_test", "MBR parse");
        } else {
            char actual[96]; char n[24];
            strcpy(actual, "type=");
            strcat(actual, tbl.table_type == PART_TYPE_GPT ? "GPT" : "MBR");
            strcat(actual, " count=");
            u64_to_str(tbl.count, n); strcat(actual, n);
            if (tbl.count > 0) {
                strcat(actual, " start=");
                u64_to_str(tbl.parts[0].start_lba, n);
                strcat(actual, n);
            }
            t_fail("partition_test", "MBR parse", actual);
            fails++;
        }
    }

    /* --- GPT fixture: protective MBR + header @1 + 2 entries @2. --- */
    {
        gpt_last = (u8*)kmalloc(34 * 512);   /* 17 KiB: heap, not .bss */
        u8 *gpt = gpt_last;
        if (!gpt) { t_fail("partition_test", "alloc gpt buffer", "oom");
                    kfree(saved); return 1; }
        memset(gpt, 0, 34 * 512);
        /* Protective MBR. */
        gpt[446 + 4] = 0xEE;
        *(u32 *)(gpt + 446 + 8)  = 1;
        *(u32 *)(gpt + 446 + 12) = 33;
        gpt[510] = 0x55; gpt[511] = 0xAA;
        /* GPT header at LBA 1 (real field offsets per UEFI spec).
         * WP-10-tui-qa: the BUG-0309-hardened parser checks my_lba == 1
         * and the header CRC32 (computed over HeaderSize bytes with the
         * CRC field itself zeroed) — the old fixture set neither, so
         * "GPT parse" was a guaranteed FAIL after the hardening.  Build
         * a spec-valid header + entry array (both CRCs) via the
         * exported parser CRC so the fixture exercises the real path. */
        u8 *hdr = gpt + 512;
        memcpy(hdr, "EFI PART", 8);
        *(u32 *)(hdr + 12) = 92;         /* header size */
        *(u32 *)(hdr + 16) = 0;          /* header CRC32 (computed below) */
        *(u64 *)(hdr + 24) = 1;          /* my_lba: this header's own LBA */
        *(u64 *)(hdr + 56) = 0;          /* disk GUID (zeros are legal) */
        *(u32 *)(hdr + 80) = 128;        /* num entries */
        *(u32 *)(hdr + 84) = 128;        /* entry size  */
        *(u64 *)(hdr + 72) = 2;          /* entries start LBA */
        /* Two entries at LBA 2 (names are UTF-16LE per spec). */
        u8 *e0 = gpt + 2 * 512;
        e0[0] = 0x63;                    /* rough type byte (part.c reads [0]) */
        *(u64 *)(e0 + 32) = 2048;        /* first lba */
        *(u64 *)(e0 + 40) = 4095;        /* last lba  */
        e0[56] = 'R'; e0[58] = 'O'; e0[60] = 'O'; e0[62] = 'T';  /* UTF-16LE */
        u8 *e1 = gpt + 2 * 512 + 128;
        e1[0] = 0x0B;
        *(u64 *)(e1 + 32) = 4096;
        *(u64 *)(e1 + 40) = 8191;
        e1[56] = 'D'; e1[58] = 'A'; e1[60] = 'T'; e1[62] = 'A';  /* UTF-16LE */
        /* entry-array CRC over the full spec size (128 * 128 bytes) */
        *(u32 *)(hdr + 88) = driver_block_part_crc32(gpt + 2 * 512,
                                                     (u64)128 * 128);
        /* header CRC over HeaderSize bytes with the CRC field zeroed */
        *(u32 *)(hdr + 16) = driver_block_part_crc32(hdr, 92);
        driver_block_write_sectors_raw(idx, 0, 34, gpt);

        screen_console_puts(l0_tr_("block_cmds_test_partition_test_input_gpt_fixture_protective"));
        screen_console_puts(l0_tr_("block_cmds_test_partition_test_expect_parse_type_gpt_count_n"));
        if (driver_block_part_parse(idx, &tbl) == 0 && tbl.table_type == PART_TYPE_GPT
            && tbl.count == 2
            && strncmp(tbl.parts[0].name, "ROOT", 5) == 0
            && strncmp(tbl.parts[1].name, "DATA", 5) == 0) {
            t_pass("partition_test", "GPT parse");
        } else {
            char actual[140]; char n[24];
            strcpy(actual, "type=");
            strcat(actual, tbl.table_type == PART_TYPE_GPT ? "GPT" : "MBR");
            strcat(actual, " count=");
            u64_to_str(tbl.count, n); strcat(actual, n);
            for (int i = 0; i < tbl.count && i < 4; i++) {
                strcat(actual, " p");
                u64_to_str((u64)i, n); strcat(actual, n);
                strcat(actual, "=");
                strcat(actual, tbl.parts[i].name);
            }
            t_fail("partition_test", "GPT parse", actual);
            fails++;
        }
    }

    /* Restore. */
    driver_block_write_sectors_raw(idx, 0, 34, saved);
    driver_block_flush(driver_block_get_device(idx));
    kfree(gpt_last);
    kfree(saved);
    return fails ? 1 : 0;
}

/* ---- fs_mount_test <dev> ---- */

int blk_cmd_fs_mount_test(const char *args) {
    if (!args[0]) {
        screen_console_puts(l0_tr_("block_cmds_test_usage_fs_mount_test_formats_the_device"));
        screen_console_puts(l0_tr_("block_cmds_test_explicit_argument_required_never_touches_a_d"));
        return 1;
    }
    int idx = driver_block_find_device(args);
    if (idx < 0) {
        t_fail("fs_mount_test", "device lookup", "not found");
        return 1;
    }
    driver_block_device_t *d = driver_block_get_device(idx);
    if (d->sectors < 40) {
        t_fail("fs_mount_test", "device size", "too small for FAT32");
        return 1;
    }

    char line[120];
    int fails = 0;
    strcpy(line, l0_tr_("block_cmds_test_fs_mount_test_input_mkfs_fat_fatmount_on"));
    strcat(line, d->name);
    strcat(line, "\n");
    screen_console_puts(line);
    screen_console_puts(l0_tr_("block_cmds_test_fs_mount_test_expect_format_ok_mount_ok_file"));

    /* 1. Format through the same code as the mkfs.fat32 command. */
    if (driver_block_mkfs_fat32_device(idx) != 0) {
        t_fail("fs_mount_test", "mkfs.fat32", "failed");
        return 1;
    }
    t_pass("fs_mount_test", "mkfs.fat32");

    /* 2. Mount. */
    const char *mnt = "/mnt10a";
    if (fs_fat32_mount(d->name, mnt) < 0) {
        t_fail("fs_mount_test", "fatmount", "mount failed");
        return 1;
    }
    t_pass("fs_mount_test", "fatmount");

    /* 3. File round-trip through the VFS. */
    const char *path = "/mnt10a/wp10a.txt";
    const char *msg = "Open Cube OS WP-10a storage driver test - FAT32 on ";
    int fd = fs_vfs_open(path, VFS_O_RDWR | VFS_O_CREAT | VFS_O_TRUNC);
    if (fd < 0) {
        t_fail("fs_mount_test", "create file", "vfs_open failed");
        fs_vfs_umount(mnt);
        return 1;
    }
    char msgbuf[96];
    strcpy(msgbuf, msg);
    strcpy(msgbuf + strlen(msgbuf), d->name);
    int len = strlen(msgbuf);
    if (fs_vfs_write(fd, msgbuf, len) != len) {
        t_fail("fs_mount_test", "write file", "short/failed write");
        fs_vfs_close(fd);
        fs_vfs_umount(mnt);
        return 1;
    }
    fs_vfs_close(fd);

    u8 rb[128];
    memset(rb, 0, sizeof(rb));
    fd = fs_vfs_open(path, VFS_O_RDONLY);
    if (fd < 0) {
        t_fail("fs_mount_test", "reopen file", "vfs_open failed");
        fs_vfs_umount(mnt);
        return 1;
    }
    int got = fs_vfs_read(fd, rb, sizeof(rb) - 1);
    fs_vfs_close(fd);
    rb[got > 0 ? got : 0] = 0;
    if (got == len && memcmp(rb, msgbuf, (u64)len) == 0) {
        t_pass("fs_mount_test", "file write/read round-trip");
    } else {
        t_fail("fs_mount_test", "file read-back", "content mismatch");
        fails++;
    }

    /* 4. Unmount. */
    if (fs_vfs_umount(mnt) == 0) {
        t_pass("fs_mount_test", "umount");
    } else {
        t_fail("fs_mount_test", "umount", "failed");
        fails++;
    }
    return fails ? 1 : 0;
}

/* ---- real_hw_test ---- */

/* CPUID leaf 1, ECX bit 31 = hypervisor present. */
static int under_hypervisor(void) {
    u32 a, b, c, d;
    __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(1u));
    return (int)((c >> 31) & 1u);
}

int blk_cmd_real_hw_test(const char *args) {
    (void)args;
    screen_console_puts(l0_tr_("block_cmds_test_real_hw_test_input_check_execution_environme"));
    if (under_hypervisor()) {
        screen_console_puts(l0_tr_("block_cmds_test_real_hw_test_actual_hypervisor_bit_set_qemu"));
        screen_console_puts(l0_tr_("block_cmds_test_real_hw_test_not_run_no_physical_storage_or"));
        screen_console_puts(l0_tr_("block_cmds_test_real_machine_sata_nvme_ata_and_wp_b_nic_vali"));
        screen_console_puts(l0_tr_("block_cmds_test_needs_bare_metal"));
        screen_console_puts(l0_tr_("block_cmds_test_real_hw_test_wp_u_in_system_update"));
        screen_console_puts(l0_tr_("block_cmds_test_real_hw_test_a_b_update_flows_are_validated"));
        screen_console_puts(l0_tr_("block_cmds_test_update_pkg_test_ab_partition_test_update_tes"));
        screen_console_puts(l0_tr_("block_cmds_test_real_update_test_with_a_real_reboot_real_mac"));
        screen_console_puts(l0_tr_("block_cmds_test_validation_grub_installed_to_a_physical_disk"));
        screen_console_puts(l0_tr_("block_cmds_test_in_this_sandbox"));
        screen_console_puts(l0_tr_("block_cmds_test_real_hw_test_wp_d_usb_real_emulated_hc_devic"));
        driver_usb_print_state();
        driver_usb_msc_print_state();
        driver_usb_serial_print_state();
        driver_usb_mouse_print_state();
        driver_usb_audio_print_state();
        return 0;
    }
    /* Bare metal: report what the drivers detected (real validation). */
    screen_console_puts(l0_tr_("block_cmds_test_real_hw_test_actual_bare_metal_detected"));
    driver_block_ahci_print_state();
    driver_block_ata_dma_print_state();
    driver_block_nvme_print_state();
    screen_console_puts(l0_tr_("block_cmds_test_real_hw_test_wp_b_nic_drivers"));
    driver_nic_e1000e_print_state();
    driver_nic_igb_print_state();
    driver_nic_ixgbe_print_state();
    driver_nic_rtl8139_print_state();
    rtl8168_print_state();
    rtl8125_print_state();
    rtl810x_print_state();
    bcm57xx_print_state();
    other_nics_print_state();
    screen_console_puts(l0_tr_("block_cmds_test_real_hw_test_wp_c_sound_cards"));
    driver_snd_hda_print_state();
    driver_snd_ac97_print_state();
    driver_snd_sb16_print_state();
    driver_snd_es1370_print_state();
    driver_snd_virtio_print_state();
    driver_usb_audio_print_state();
    screen_console_puts(l0_tr_("block_cmds_test_real_hw_test_wp_d_usb"));
    driver_usb_print_state();
    driver_usb_msc_print_state();
    driver_usb_serial_print_state();
    driver_usb_mouse_print_state();
    screen_console_puts(l0_tr_("block_cmds_test_real_hw_test_see_driver_reports_above"));
    return 0;
}

/* ---- registration ---- */


/* ---- v2.0.0 file-local command declarations (collected at boot; see core_registry.h) ---- */

/* ---- WP-10a: ahci_status -------------------------------------------
 *
 * Machine-readable dump of the AHCI controller/port state.  Complements
 * the human-oriented `ahci` command: this one prints one field per token
 * so a script can assert on it, and it reports the interrupt counter that
 * proves completion is interrupt-driven. */
int blk_cmd_ahci_status(const char *args) {
    (void)args;
    int nctrl = driver_block_ahci_num_ctrls();
    if (nctrl <= 0) {
        screen_console_puts("ahci_status: no AHCI controller\n");
        return 1;
    }
    for (int ci = 0; ci < nctrl; ci++) {
        ahci_ctrl_status_t cs;
        if (driver_block_ahci_get_ctrl_status(ci, &cs) != 0) continue;
        char b[160]; char n[24];
        strcpy(b, "ahci_status: ctrl=");
        u64_to_str((u64)ci, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " pci=");
        u64_to_hex((u64)cs.bus, n, 2); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), ":");
        u64_to_hex((u64)cs.dev, n, 2); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), ".");
        u64_to_hex((u64)cs.func, n, 1); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " cap=0x");
        u64_to_hex(cs.cap, n, 0); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " pi=0x");
        u64_to_hex(cs.pi, n, 0); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " ports=");
        u64_to_str((u64)cs.ports_implemented, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "\n");
        screen_console_puts(b);

        strcpy(b, "ahci_status:   irq_mode=");
        u64_to_str((u64)cs.irq_mode, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " irq_vector=");
        u64_to_str((u64)(cs.irq_vector < 0 ? 0 : cs.irq_vector), n);
        strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " irq_count=");
        u64_to_str((u64)cs.irq_count, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " drives=");
        u64_to_str((u64)cs.drives_registered, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "\n");
        screen_console_puts(b);

        for (int pi = 0; pi < (int)cs.ports_implemented; pi++) {
            ahci_port_status_t ps;
            if (driver_block_ahci_get_port_status(ci, pi, &ps) != 0) continue;
            if (!ps.present) continue;
            strcpy(b, "ahci_status:   port=");
            u64_to_str((u64)pi, n); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), ps.is_atapi ? " atapi=1" : " atapi=0");
            strcpy(b + strlen(b), " det=");
            u64_to_str((u64)(ps.ssts & 0xFu), n); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), " tfd=0x");
            u64_to_hex(ps.tfd, n, 0); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), " serr=0x");
            u64_to_hex(ps.serr, n, 0); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), " blk=");
            u64_to_str((u64)ps.block_size, n); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), " sectors=");
            u64_to_str(ps.sectors, n); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), " irqs=");
            u64_to_str((u64)ps.irq_count, n); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), "\n");
            screen_console_puts(b);
        }
    }
    return 0;
}

/* ---- WP-10a: ahci_stress [megabytes] [chunk_kb] --------------------
 *
 * Runs the throughput + interrupt-closure test.  Defaults to 100 MiB in
 * 64 KiB chunks, matching the acceptance criterion in the work package.
 * Deliberately writes from LBA 0 upward, so it is meant for the scratch
 * SATA disk the test harness attaches - never for the root medium. */
int blk_cmd_ahci_stress(const char *args) {
    int idx = first_dev_of_type(BLK_TYPE_AHCI);
    if (idx < 0) {
        screen_console_puts("ahci_stress: no AHCI drive registered\n");
        return 1;
    }
    u64 mb = 100;          /* acceptance default */
    u32 chunk_kb = 64;
    if (args && args[0]) {
        u64 v = 0; int got = 0;
        while (*args >= '0' && *args <= '9') { v = v * 10u + (u64)(*args - '0'); args++; got = 1; }
        if (got) mb = v;
        while (*args == ' ') args++;
        if (*args) {
            u64 c = 0; got = 0;
            while (*args >= '0' && *args <= '9') { c = c * 10u + (u64)(*args - '0'); args++; got = 1; }
            if (got) chunk_kb = (u32)c;
        }
    }
    return driver_block_ahci_stress(idx, mb * 1024u * 1024u, chunk_kb);
}


/* ---- WP-10b: nvme_status -------------------------------------------
 *
 * One field per token so a script can assert on it.  The counters are the
 * ones that make the work package's claims checkable: prp_list_used proves
 * the PRP List path ran, max_single_xfer proves a command carried more than
 * one page, and irq_total proves completion came from the hardware. */
int blk_cmd_nvme_status(const char *args) {
    (void)args;
    nvme_ctrl_status_t cs;
    if (driver_block_nvme_get_status(&cs) != 0) {
        screen_console_puts("nvme_status: no NVMe controller online\n");
        return 1;
    }
    char b[170]; char n[24];
    strcpy(b, "nvme_status: mmio=0x");
    u64_to_hex(cs.mmio_base, n, 0); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " mqes=");
    u64_to_str((u64)cs.mqes, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " dstrd=");
    u64_to_str((u64)cs.dstrd, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " mdts=");
    u64_to_str((u64)cs.mdts, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), "\n");
    screen_console_puts(b);

    strcpy(b, "nvme_status: sector_size=");
    u64_to_str((u64)cs.sector_size, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " sectors=");
    u64_to_str(cs.sectors, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " max_xfer=");
    u64_to_str(cs.max_xfer_bytes, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " prp_reach=");
    u64_to_str(cs.prp_reach_bytes, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), "\n");
    screen_console_puts(b);

    strcpy(b, "nvme_status: queues=");
    u64_to_str((u64)cs.ioq_count, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " prp_list_pages=");
    u64_to_str((u64)cs.prp_list_pages, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), "\n");
    screen_console_puts(b);

    strcpy(b, "nvme_status: reads=");
    u64_to_str(cs.reads, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " writes=");
    u64_to_str(cs.writes, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " flushes=");
    u64_to_str(cs.flushes, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), "\n");
    screen_console_puts(b);

    strcpy(b, "nvme_status: prp_list_used=");
    u64_to_str(cs.prp_list_used, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " max_single_xfer=");
    u64_to_str(cs.max_single_xfer, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " irq_total=");
    u64_to_str(cs.irq_total, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), "\n");
    screen_console_puts(b);

    strcpy(b, "nvme_status: errors=");
    u64_to_str(cs.errors, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " timeouts=");
    u64_to_str(cs.timeouts, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), "\n");
    screen_console_puts(b);

    for (u32 i = 0; i < cs.ioq_count; i++) {
        nvme_queue_status_t qs;
        if (driver_block_nvme_get_queue_status((int)i, &qs) != 0) continue;
        strcpy(b, "nvme_status:   qid=");
        u64_to_str((u64)qs.qid, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " size=");
        u64_to_str((u64)qs.qsize, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " irq_mode=");
        u64_to_str((u64)qs.irq_mode, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " vector=");
        u64_to_str((u64)(qs.irq_vector < 0 ? 0 : qs.irq_vector), n);
        strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " irqs=");
        u64_to_str((u64)qs.irq_count, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " done=");
        u64_to_str((u64)qs.completions, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "\n");
        screen_console_puts(b);
    }
    return 0;
}

/* Parse "<mb> [kb]" from the argument line. */
static void nvme_parse_args(const char *args, u32 *mb, u32 *kb) {
    *mb = 0; *kb = 0;
    if (!args) return;
    while (*args == ' ') args++;
    if (*args >= '0' && *args <= '9') {
        u32 v = 0;
        while (*args >= '0' && *args <= '9') { v = v * 10u + (u32)(*args - '0'); args++; }
        *mb = v;
    }
    while (*args == ' ') args++;
    if (*args >= '0' && *args <= '9') {
        u32 v = 0;
        while (*args >= '0' && *args <= '9') { v = v * 10u + (u32)(*args - '0'); args++; }
        *kb = v;
    }
}

/* ---- WP-10b: nvme_stress [MB] [chunkKB] ---------------------------
 *
 * Walks the device writing a pattern and verifying it byte-for-byte.  A
 * chunk larger than 4 KiB forces the PRP List path; larger than 8 KiB
 * forces more than two pages per command. */
int blk_cmd_nvme_stress(const char *args) {
    u32 mb = 0, kb = 0;
    nvme_parse_args(args, &mb, &kb);
    if (mb == 0u) mb = 4u;
    if (kb == 0u) kb = 512u;
    return driver_block_nvme_stress(kb, mb);
}

/* ---- WP-10b: nvme_conc [MB] [chunkKB] -----------------------------
 *
 * Issues work on every queue without draining in between, so several
 * commands are in flight on different queues simultaneously. */
int blk_cmd_nvme_conc(const char *args) {
    u32 mb = 0, kb = 0;
    nvme_parse_args(args, &mb, &kb);
    if (mb == 0u) mb = 2u;
    if (kb == 0u) kb = 64u;
    return driver_block_nvme_concurrency_test(kb, mb);
}

/* ---- WP-10b: nvme_fault -------------------------------------------
 *
 * Drives the out-of-range and degenerate-request paths.  Nothing here writes
 * outside the namespace: the driver refuses before issuing anything. */
int blk_cmd_nvme_fault(const char *args) {
    (void)args;
    return driver_block_nvme_fault_test();
}

/* ==================================================================
 * WP-10c: SCSI/LSI + virtio-blk stress commands
 * ==================================================================
 * Argument grammar is the same as ahci_stress / nvme_stress:
 *   <cmd> [mb] [kb]      mb default 100, chunk 64 KiB
 * virtio_blk_conc additionally takes a thread count:
 *   virtio_blk_conc [mb] [kb] [threads]      threads default 4, max 8
 *
 * A missing device is reported, never faked: each command fails loudly
 * when the driver family it targets is not present in this boot. */

static int blk_cmd_parse_mb_kb(const char *args, u64 *mb, u32 *chunk_kb) {
    *mb = 100;
    *chunk_kb = 64;
    if (args && args[0]) {
        u64 v = 0; int got = 0;
        while (*args >= '0' && *args <= '9') { v = v * 10u + (u64)(*args - '0'); args++; got = 1; }
        if (got) *mb = v;
        while (*args == ' ') args++;
        if (*args) {
            u64 c = 0; got = 0;
            while (*args >= '0' && *args <= '9') { c = c * 10u + (u64)(*args - '0'); args++; got = 1; }
            if (got) *chunk_kb = (u32)c;
        }
    }
    return 0;
}

int blk_cmd_virtio_blk_stress(const char *args) {
    int idx = first_dev_of_type(BLK_TYPE_VIRTIO);
    u64 mb; u32 chunk_kb;
    if (idx < 0) {
        screen_console_puts("virtio_blk_stress: no virtio-blk device registered\n");
        return 1;
    }
    (void)blk_cmd_parse_mb_kb(args, &mb, &chunk_kb);
    return driver_block_virtio_blk_stress(idx, mb * 1024u * 1024u, chunk_kb);
}

int blk_cmd_scsi_stress(const char *args) {
    int idx = first_dev_of_type(BLK_TYPE_SCSI);
    u64 mb; u32 chunk_kb;
    if (idx < 0) {
        screen_console_puts("scsi_stress: no SCSI disk registered\n");
        return 1;
    }
    (void)blk_cmd_parse_mb_kb(args, &mb, &chunk_kb);
    return driver_scsi_stress(idx, mb * 1024u * 1024u, chunk_kb);
}

int blk_cmd_virtio_blk_conc(const char *args) {
    int idx = first_dev_of_type(BLK_TYPE_VIRTIO);
    u64 mb; u32 chunk_kb;
    u32 nthreads = 4;
    if (idx < 0) {
        screen_console_puts("virtio_blk_conc: no virtio-blk device registered\n");
        return 1;
    }
    (void)blk_cmd_parse_mb_kb(args, &mb, &chunk_kb);
    /* Third numeric field: thread count.  Re-walk the argument string so
     * the shared parser above stays byte-identical to ahci_stress. */
    if (args) {
        const char *p = args;
        int field = 0;
        while (*p && field < 3) {
            while (*p == ' ') p++;
            if (*p < '0' || *p > '9') break;
            u64 v = 0;
            while (*p >= '0' && *p <= '9') { v = v * 10u + (u64)(*p - '0'); p++; }
            field++;
            if (field == 3) nthreads = (u32)v;
        }
    }
    return driver_block_virtio_blk_concurrency_test(idx, chunk_kb,
                                                    (u32)mb, nthreads);
}
