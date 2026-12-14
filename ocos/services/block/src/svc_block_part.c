/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-07
 * File: drivers/block/driver_block_part.c
 * Purpose: MBR + GPT partition table parser.
 */
#include "svc_block_part.h"
#include "svc_block_drivers.h"
#include "drv_storage_api.h"
#include "drv_storage_api.h"
#include "core_mm_heap.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "core_lib_log.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

#pragma pack(push, 1)
typedef struct {
    u8  boot;
    u8  start_chs[3];
    u8  type;
    u8  end_chs[3];
    u32 start_lba;
    u32 sectors;
} mbr_entry_t;

typedef struct {
    u8  boot_code[446];
    mbr_entry_t parts[4];
    u16 signature;   /* 0xAA55 */
} mbr_sector_t;

typedef struct {
    char sig[8];           /* "EFI PART" */
    u32 revision;
    u32 header_size;
    u32 header_crc32;
    u32 reserved;
    u64 my_lba;
    u64 alt_lba;
    u64 first_usable;
    u64 last_usable;
    u8  driver_block_part_disk_guid[16];
    u64 driver_block_part_entry_start;
    u32 num_entries;
    u32 entry_size;
    u32 entries_crc32;
} gpt_header_t;

typedef struct {
    u8  type_guid[16];
    u8  unique_guid[16];
    u64 first_lba;
    u64 last_lba;
    u64 attributes;
    char name[72];   /* UTF-16LE, but we store as raw bytes */
} gpt_entry_t;
#pragma pack(pop)

/* --------------------------------------------------------------------
 * WP-10d: unified partition-table decoder.
 *
 * The two parsers below are now thin adapters over
 * include/oc_part_core.c - the ONE decoder shared by OCBL, OCOS, OCSE and
 * OCIRE.  Before this each component had its own walker and they had
 * drifted: this file had GPT header/entry CRC32 and the BUG-0113
 * entry-size clamp, but NO extended/logical MBR partitions and NO backup
 * GPT header fallback; OCBL had neither the CRCs nor logical partitions;
 * OCIRE had a private ESP-only walker.
 *
 * The shared core is `#include`d (same pattern as
 * include/oc_fs_ntfs_core.c) so the symbols exist exactly once per image.
 *
 * EVERYTHING THESE FUNCTIONS PREVIOUSLY GUARANTEED IS STILL GUARANTEED,
 * because those guarantees now live in the shared core:
 *   - BUG-0309: header CRC32 + entry-array CRC32 verification;
 *   - BUG-0113: entry_size upper bound (the shared core additionally
 *     requires it be a power of two and <= 1024);
 *   - BUG-017: start_lba != 0 and start+sectors <= capacity;
 *   - my_lba must equal the LBA the header was read from.
 * What is NEW here: extended/logical MBR partitions and backup-GPT
 * recovery, both inherited from the shared core.
 * -------------------------------------------------------------------- */
#include "oc_part_core.h"
#include "oc_part_core.c"   /* single implementation, one TU */

/* Bridge the shared decoder to the block service.  Reads go through the
 * RAW (uncached) path on purpose: partition-table bytes must never come
 * from a stale write-back cache line. */
typedef struct {
    int dev_idx;
} _ocos_part_ctx_t;

static int _ocos_part_read(void *ctx, oc_part_u64 off, void *buf,
                           oc_part_u32 len)
{
    _ocos_part_ctx_t *c = (_ocos_part_ctx_t *)ctx;
    oc_part_u8 *p = (oc_part_u8 *)buf;
    oc_part_u32 done = 0;
    u8 sec[512];

    if (!c)
        return -1;
    while (done < len) {
        oc_part_u32 cur = (oc_part_u32)(off + done) & 511u;
        oc_part_u64 lba = (off + done) >> 9;
        oc_part_u32 n = 512u - cur;

        if (n > len - done)
            n = len - done;
        if (driver_block_read_sectors_raw(c->dev_idx, lba, 1, sec) != 0)
            return -1;
        for (oc_part_u32 i = 0; i < n; i++)
            p[done + i] = sec[cur + i];
        done += n;
    }
    return 0;
}

static int _ocos_part_write(void *ctx, oc_part_u64 off, const void *buf,
                            oc_part_u32 len)
{
    (void)ctx; (void)off; (void)buf; (void)len;
    return -1;                  /* the parser never writes the table    */
}

/* Copy the shared core's result into the service's public struct.  The
 * service caps at PART_MAX_PARTITIONS (16), so a table with more entries
 * is truncated here and the caller sees the first 16 - the shared core
 * reports truncated separately, but this API has no field for it. */
static void _ocos_part_copy(driver_block_part_table_t *out,
                            const oc_part_table_t *tbl, int dev_idx)
{
    out->dev_idx = dev_idx;
    out->table_type = (tbl->kind == OC_PART_KIND_GPT) ? PART_TYPE_GPT
                                                      : PART_TYPE_MBR;
    out->count = 0;
    for (u32 i = 0; i < tbl->count; i++) {
        const oc_part_entry_t *e = &tbl->entries[i];
        partition_t *p;

        if (out->count >= PART_MAX_PARTITIONS)
            break;
        p = &out->parts[out->count];
        p->present = 1;
        p->bootable = (e->flags & OC_PART_FLAG_BOOTABLE) ? 1 : 0;
        p->type = e->mbr_type;
        p->start_lba = e->start_lba;
        p->sectors = e->num_sectors;
        memcpy(p->gpt_type_guid, e->gpt_type, 16);
        {
            int ni = 0;
            for (; e->name[ni] && ni < PART_NAME_LEN - 1; ni++)
                p->name[ni] = e->name[ni];
            p->name[ni] = 0;
        }
        if (p->name[0] == 0) {
            /* Keep the historical naming so downstream tooling that
             * matches "MBR-<n>"/"GPT-<n>" does not see a behaviour
             * change on unnamed entries. */
            char nm[20];
            char n[8];
            strcpy(nm, (tbl->kind == OC_PART_KIND_GPT) ? "GPT-" : "MBR-");
            u64_to_str(out->count, n);
            strcat(nm, n);
            strncpy(p->name, nm, PART_NAME_LEN - 1);
        }
        out->count++;
    }
}

/* Run the shared decoder against one device.  `capacity` is the parent's
 * sector count (0 if unknown); the core uses it to reject entries past
 * the end of the medium. */
static int _ocos_part_run(int dev_idx, driver_block_part_table_t *out,
                          int want_gpt)
{
    _ocos_part_ctx_t ctx;
    oc_part_env_t env;
    /* static: see ocbl_part.c - the decoder output is ~2.4 KiB and some
     * of this code runs on small task stacks. */
    static oc_part_table_t tbl;
    driver_block_device_t *pdev;
    u64 cap = 0;
    int rc;

    if (!out)
        return -1;
    memset(out, 0, sizeof(*out));
    out->dev_idx = dev_idx;
    out->table_type = want_gpt ? PART_TYPE_GPT : PART_TYPE_MBR;

    pdev = driver_block_get_device(dev_idx);
    if (pdev)
        cap = pdev->sectors;

    ctx.dev_idx = dev_idx;
    env.read = _ocos_part_read;
    env.write = _ocos_part_write;
    env.base_offset = 0;
    env.sector_size = 512;
    env.ctx = &ctx;

    rc = want_gpt ? oc_part_scan_gpt(&env, cap, &tbl)
                  : oc_part_scan_mbr(&env, cap, &tbl);
    if (rc != OC_PART_OK)
        return -1;

    _ocos_part_copy(out, &tbl, dev_idx);
    return 0;
}

int driver_block_part_parse_mbr(int dev_idx, driver_block_part_table_t *out) {
    return _ocos_part_run(dev_idx, out, 0);
}

int driver_block_part_parse_gpt(int dev_idx, driver_block_part_table_t *out) {
    return _ocos_part_run(dev_idx, out, 1);
}

/* BUG-0309 (A6-13): IEEE CRC32 kept as an exported entry point - test
 * fixtures in this tree build spec-valid GPT images with it.  It is now a
 * forwarder to the shared implementation so there is exactly one CRC32 in
 * the image (a second copy is how the components drifted apart in the
 * first place). */
u32 driver_block_part_crc32(const u8 *buf, u64 len) {
    if (!buf)
        return 0;
    return (u32)oc_part_crc32(buf, (oc_part_u32)len);
}

int driver_block_part_parse(int dev_idx, driver_block_part_table_t *out) {
    /* Full dispatch: protective MBR auto-detected, backup GPT header
     * recovery included, extended/logical MBR partitions included. */
    _ocos_part_ctx_t ctx;
    oc_part_env_t env;
    static oc_part_table_t tbl;
    driver_block_device_t *pdev;
    u64 cap = 0;
    int rc;

    if (!out)
        return -1;
    memset(out, 0, sizeof(*out));
    out->dev_idx = dev_idx;
    out->table_type = PART_TYPE_MBR;

    pdev = driver_block_get_device(dev_idx);
    if (pdev)
        cap = pdev->sectors;

    ctx.dev_idx = dev_idx;
    env.read = _ocos_part_read;
    env.write = _ocos_part_write;
    env.base_offset = 0;
    env.sector_size = 512;
    env.ctx = &ctx;

    rc = oc_part_scan(&env, cap, &tbl);
    if (rc != OC_PART_OK)
        return -1;
    /* A SHADOW result is the OCIRE recovery volume: OCOS must NOT present
     * it as a normal partition table (WP-01 isolation contract). */
    if (tbl.kind == OC_PART_KIND_SHADOW)
        return -1;
    _ocos_part_copy(out, &tbl, dev_idx);
    return 0;
}

partition_t *driver_block_part_get_partition(driver_block_part_table_t *tbl, int index) {
    if (!tbl || index < 0 || index >= tbl->count) return NULL;
    return &tbl->parts[index];
}

/* ---- WP-10d-pre: partition block-device registration -------------
 *
 * Extracted from ota_ab_update.c (WP-10u) so the in-system abdisk /
 * install commands can register freshly written partition tables
 * without rebooting.  Behavior is identical to the original
 * ota_ab_register_partition(): child device named "<parent>pN" that
 * forwards sector I/O to the parent with a start-LBA offset.
 */
typedef struct {
    int parent_idx;
    u64 start_lba;
} driver_block_part_child_priv_t;

static int driver_block_part_child_read(driver_block_device_t *dev, u64 lba, u32 count, void *buf) {
    driver_block_part_child_priv_t *p = (driver_block_part_child_priv_t *)dev->priv;
    if (!p) return -1;
    /* BUG-0310 (A6-14): the child registered `sectors` but never enforced
     * it - I/O past the partition end went straight to the parent disk and
     * could read/write into other partitions. Overflow-safe range check. */
    if (count == 0) return 0;
    if (lba >= dev->sectors || (u64)count > dev->sectors - lba) return -1;
    return driver_block_read_sectors_raw(p->parent_idx, p->start_lba + lba, count, buf);
}

static int driver_block_part_child_write(driver_block_device_t *dev, u64 lba, u32 count, const void *buf) {
    driver_block_part_child_priv_t *p = (driver_block_part_child_priv_t *)dev->priv;
    if (!p) return -1;
    /* BUG-0310 (A6-14): same partition-bounds enforcement as the read path. */
    if (count == 0) return 0;
    if (lba >= dev->sectors || (u64)count > dev->sectors - lba) return -1;
    return driver_block_write_sectors_raw(p->parent_idx, p->start_lba + lba, count, buf);
}

static const driver_block_ops_t g_part_child_ops = {
    .read  = driver_block_part_child_read,
    .write = driver_block_part_child_write,
    .flush = NULL,               /* parent driver flush runs separately */
};

int driver_block_part_register_child(const char *parent_name, int parent_idx,
                        int driver_block_part_no, u64 start_lba, u64 sectors) {
    if (!parent_name || parent_idx < 0 || driver_block_part_no < 1 || driver_block_part_no > 99)
        return -1;
    driver_block_device_t *parent = driver_block_get_device(parent_idx);
    if (!parent || !parent->present) return -1;

    char name[BLK_DEV_NAME_LEN];
    strncpy(name, parent_name, sizeof(name) - 8);
    name[sizeof(name) - 8] = 0;
    int len = (int)strlen(name);
    name[len++] = 'p';
    char num[4];
    u64_to_str((u64)driver_block_part_no, num);
    strcpy(name + len, num);

    int existing = driver_block_find_device(name);
    if (existing >= 0) {
        /* BUG-0117 FIX: the old code returned the EXISTING child
         * untouched, so after abdisk / install laid out a NEW partition
         * table the "<parent>pN" device still reported the OLD
         * start_lba/sectors - mkfs then formatted with stale geometry
         * and overran into the neighbouring partition. Refresh the
         * geometry in place instead (same-name calls with identical
         * geometry stay idempotent). */
        driver_block_device_t *ed = driver_block_get_device(existing);
        if (!ed || !ed->present) return -1;
        driver_block_part_child_priv_t *ep =
            (driver_block_part_child_priv_t *)ed->priv;
        if (!ep) return -1;
        ep->parent_idx = parent_idx;
        ep->start_lba  = start_lba;
        ed->sectors    = sectors;
        return existing;
    }

    driver_block_part_child_priv_t *priv =
        (driver_block_part_child_priv_t *)kmalloc(sizeof(driver_block_part_child_priv_t));
    if (!priv) return -1;
    priv->parent_idx = parent_idx;
    priv->start_lba = start_lba;

    driver_block_device_t dev;
    memset(&dev, 0, sizeof(dev));
    strncpy(dev.name, name, BLK_DEV_NAME_LEN - 1);
    dev.type = parent->type;          /* partition inherits the disk class */
    dev.sectors = sectors;
    dev.sector_size = 512;
    dev.present = 1;
    dev.priv = priv;
    int idx = blk_dev_add_ptr(&dev, &g_part_child_ops);
    if (idx < 0) kfree(priv);
    return idx;
}

/* ---- WP-10d fix: release the partition children of a removed disk ----
 * register_child() adds a "<parent>pN" device to the global block table,
 * but nothing ever took those children back out again.  blk_dev_remove()
 * only clears the parent slot, so after an SD hot-plug eject the stale
 * "sdap1" (and its kmalloc'd priv) stayed present forever: `lsblk` kept
 * listing a partition of a disk that no longer existed, and after a
 * DIFFERENT card was inserted it reported the OLD card's geometry
 * (observed: new 32 MiB card, stale "sdap1 126976 sectors").  Any I/O
 * attempted through such a ghost would be routed to a recycled parent
 * index, which is exactly the kind of dangling reference §4.5 forbids.
 * Called by the unregister path, before blk_dev_remove(parent). */
int driver_block_part_unregister_children(int parent_idx) {
    if (parent_idx < 0 || parent_idx >= BLK_MAX_DEVICES) return -1;
    int released = 0;
    for (int i = 0; i < BLK_MAX_DEVICES; i++) {
        driver_block_device_t *d = driver_block_get_device(i);
        if (!d || !d->priv) continue;
        /* Only partition children carry this priv type, and the ops table
         * identity is what proves it - never guess from the name alone. */
        if (d->ops != &g_part_child_ops) continue;
        driver_block_part_child_priv_t *p =
            (driver_block_part_child_priv_t *)d->priv;
        if (p->parent_idx != parent_idx) continue;
        void *priv = d->priv;
        blk_dev_remove(i);          /* clears identity + stats, shrinks count */
        kfree(priv);                /* release the child geometry record */
        released++;
    }
    return released;
}

/* ---- WP-10d-pre: MBR partition table writer ------------------------
 * Used by abdisk / install to lay out a disk from inside the OS.
 * Sector 0 = 446 bytes code area (left zero here; grub-install fills
 * it with the GRUB boot image), 4 x 16-byte entries, 0xAA55 signature.
 */
int driver_block_part_write_mbr_table(int dev_idx,
                         const u8 types[4], const u32 starts[4],
                         const u32 sectors4[4]) {
    if (dev_idx < 0 || !types || !starts || !sectors4) return -1;
    u8 buf[512];
    memset(buf, 0, sizeof(buf));
    for (int i = 0; i < 4; i++) {
        if (types[i] == 0) continue;
        u8 *e = buf + 446 + i * 16;
        e[0] = 0x00;                       /* not bootable (GRUB manages) */
        e[1] = 0xFE; e[2] = 0xFF; e[3] = 0xFF;
        e[4] = types[i];
        e[5] = 0xFE; e[6] = 0xFF; e[7] = 0xFF;
        u32 start = starts[i], size = sectors4[i];
        memcpy(e + 8, &start, 4);       /* little-endian host */
        memcpy(e + 12, &size, 4);
    }
    buf[510] = 0x55;
    buf[511] = 0xAA;
    return driver_block_write_sectors_raw(dev_idx, 0, 1, buf);
}

/* ---- WP-10d-pre: boot-time partition scan --------------------------
 * Register "<parent>pN" child devices for every partition of every
 * block device (MBR or GPT).  Without this, a single-system install
 * disk (1 partition) has no child devices after a reboot and its
 * system partition cannot be mounted; the A/B scan in ota_ab_update.c only
 * covers the A/B layout.  Idempotent via driver_block_part_register_child().
 */
/* ---- WP-07: OCIRE recovery-disk isolation ---------------------------
 * The WP-07 recovery disk carries two STANDARD FAT32 partitions, so
 * the generic partition scan would register them as ordinary block
 * devices - the WP-02 isolation contract (the recovery media is not
 * the running system's to touch) must survive the layout change.
 * The disk is identified by the OCIREAB1 flags sector at LBA 1024
 * (the same anchor OCBL and OCIRE use); its partitions are never
 * registered and parted reports it as opaque. */
static int driver_block_is_ocire_disk_impl(int dev_idx)
{
    static int cached_idx = -1;
    static int cached_verdict = 0;
    if (dev_idx == cached_idx)
        return cached_verdict;
    u8 sec[512];
    if (driver_block_read_sectors_raw(dev_idx, 1024, 1, sec) != 0)
        return 0;                    /* unreadable: not ours to judge */
    int hit = (sec[0] == 'O' && sec[1] == 'C' && sec[2] == 'I' &&
               sec[3] == 'R' && sec[4] == 'E' && sec[5] == 'A' &&
               sec[6] == 'B' && sec[7] == '1');
    cached_idx = dev_idx;
    cached_verdict = hit;
    return hit;
}

/* public alias for blk_cmd_parted (svc_block_cmds.c) */
int driver_block_is_ocire_disk_public(int dev_idx)
{
    return driver_block_is_ocire_disk_impl(dev_idx);
}

/* Scan exactly one device and register its partition children.
 * Returns the number of children registered.
 *
 * Extracted from driver_block_part_scan_register_all() so a bus that
 * registers a disk AFTER the boot-time partition sweep (the SD card,
 * whose host probes later than the block layer bring-up) can expose its
 * partitions without rescanning every device.  Observed live: an SD card
 * present at boot showed up as plain "sda" with no "sdap1" child, so its
 * filesystem could never be mounted - the card was invisible to the VFS.
 */
int driver_block_part_scan_register_one(int i) {
    int registered = 0;
    {
        driver_block_device_t *dev = driver_block_get_device(i);
        if (!dev || !dev->present) return 0;
        /* WP-07: the OCIRE recovery disk stays opaque - no child
         * devices, nothing for parted/mkfs/disk_rw to touch.
         * WP-compat-and-security-hardening B2: defense in depth -
         * the anchor hit ALSO (re-)arms the whole-disk write
         * protection, so the isolation and the write-closure can
         * never drift apart (ocembed_early_protect() already armed
         * it before this scan on every boot). */
        if (driver_block_is_ocire_disk_impl(i)) {
            lib_log_info("partscan: OCIRE recovery disk - partitions "
                         "not exposed, disk armed read-only");
            driver_block_set_protected(i);
            return 0;
        }
        driver_block_part_table_t tbl;
        if (driver_block_part_parse(i, &tbl) != 0) return 0;
        for (int p = 0; p < tbl.count && p < PART_MAX_PARTITIONS; p++) {
            if (!tbl.parts[p].present) continue;
            if (driver_block_part_register_child(dev->name, i, p + 1,
                                    tbl.parts[p].start_lba,
                                    tbl.parts[p].sectors) >= 0)
                registered++;
        }
    }
    return registered;
}

void driver_block_part_scan_register_all(void) {
    int n = driver_block_num_devices();      /* snapshot: children registered
                                       below are not re-scanned */
    int registered = 0;
    for (int i = 0; i < n; i++) {
        registered += driver_block_part_scan_register_one(i);
    }
    if (registered > 0) {
        char line[80]; char num[8];
        strcpy(line, l0_tr_("block_part_partscan"));
        u64_to_str((u64)registered, num); strcat(line, num);
        strcat(line, l0_tr_("block_part_partition_device_s_registered"));
        lib_log_info(line);
    }
}

void driver_block_part_print(const driver_block_part_table_t *tbl) {
    if (!tbl) return;
    char line[120]; char n[24];
    const char *tn = (tbl->table_type == PART_TYPE_GPT) ? "GPT" : "MBR";
    strcpy(line, l0_tr_("block_part_partition_table")); strcat(line, tn); strcat(line, "):\n");
    screen_console_puts(line);
    screen_console_puts(l0_tr_("block_part_start_sectors_type_name"));
    for (int i = 0; i < tbl->count; i++) {
        const partition_t *p = &tbl->parts[i];
        if (!p->present) continue;
        strcpy(line, "  "); u64_to_str(i, n); strcat(line, n);
        strcat(line, "  ");
        u64_to_str(p->start_lba, n); int pad = 14 - strlen(n);
        for (int j = 0; j < pad; j++) strcat(line, " ");
        strcat(line, n); strcat(line, "  ");
        u64_to_str(p->sectors, n); pad = 14 - strlen(n);
        for (int j = 0; j < pad; j++) strcat(line, " ");
        strcat(line, n); strcat(line, "  0x");
        u64_to_hex(p->type, n, 2); strcat(line, n);
        strcat(line, "  "); strcat(line, p->name);
        strcat(line, "\n");
        screen_console_puts(line);
    }
}
