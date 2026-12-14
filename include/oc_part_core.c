/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - 3.0.0-WP-10d-storage-sd-mmc-and-partition
 * File: include/oc_part_core.c
 * Purpose: the ONE MBR/GPT partition-table decoder (see oc_part_core.h).
 *
 *          #included (not compiled separately) by the four component
 *          adapters, exactly like include/oc_fs_ntfs_core.c, because the
 *          four build systems never see each other's source trees:
 *
 *            ocbl/common/ocbl_part.c                 (boot loader)
 *            ocos/services/block/src/svc_block_part.c (3.0.0 system)
 *            ocse/drivers/block/driver_block_part.c   (install kernel)
 *            ocire/ocire_disk.c                       (recovery kernel)
 *
 *          No single kernel ever compiles two adapters, so the symbols
 *          exist once per image and nothing is duplicated at link time.
 *
 * ON-DISK AUTHORITY: every offset and every validation rule below is
 * transcribed from the UEFI Specification's GPT chapter, the IBM/Microsoft
 * MBR definition, and IEEE 802.3 CRC32.  The line-by-line citations are in
 * evidence/wp-10d-storage-sd-mmc-and-partition/manual-partition.md.
 *
 * WHY THE VALIDATION LOOKS PARANOID: every field this parser reads comes
 * off a disk that may be hostile, torn by a bad flash, or simply written
 * by a buggy tool.  A partition table is consumed by the boot loader and
 * by the kernel's mount path, so a bad decode is not a cosmetic problem -
 * it can hand the filesystem layer a window pointing into the middle of
 * another volume.  The rules below therefore reject rather than guess,
 * and a rejection leaves the caller with an empty table instead of a
 * half-believed one.
 */

#include "oc_part_core.h"

/* ------------------------------------------------------------------ */
/* Scratch.  Deliberately static and small: OCBL is a boot loader with  */
/* no heap, so the shared core may not allocate.  A sector is 512 bytes */
/* for the MBR/GPT structures we decode (the MBR itself is defined in    */
/* the first 512 bytes of the disk, and a GPT header is at most one      */
/* sector), so 512 bytes plus one entry buffer covers every spec-legal   */
/* layout.  The parser is not re-entrant by design - it is a boot-time   */
/* and mount-time decision point, never a concurrent data path.         */
/* ------------------------------------------------------------------ */
#define OC_PART_SECTOR      512
#define OC_PART_ENTRY_BUF   1024   /* spec-legal entries are 128; 1024 cap */
#define OC_PART_EBR_LIMIT   128    /* EBR chain depth guard              */

static oc_part_u8 s_sec0[OC_PART_SECTOR];    /* MBR / EBR sector       */
static oc_part_u8 s_hdr[OC_PART_SECTOR];     /* GPT header sector      */
static oc_part_u8 s_crc[OC_PART_SECTOR];     /* CRC streaming window   */
static oc_part_u8 s_ent[OC_PART_ENTRY_BUF];  /* one GPT entry          */

/* ------------------------------------------------------------------ */
/* Little-endian readers.  The on-disk structures are LE by definition  */
/* (UEFI GPT and PC MBR both), and the four host kernels all run on     */
/* x86_64 where the host is LE too - but the reads are written out      */
/* explicitly so the core stays correct if a big-endian port ever       */
/* appears, and so the byte order is visible at each use.               */
/* ------------------------------------------------------------------ */
static oc_part_u16 oc_part_rd16(const oc_part_u8 *p)
{
    return (oc_part_u16)((oc_part_u16)p[0] | ((oc_part_u16)p[1] << 8));
}

static oc_part_u32 oc_part_rd32(const oc_part_u8 *p)
{
    return (oc_part_u32)p[0] | ((oc_part_u32)p[1] << 8) |
           ((oc_part_u32)p[2] << 16) | ((oc_part_u32)p[3] << 24);
}

static oc_part_u64 oc_part_rd64(const oc_part_u8 *p)
{
    return (oc_part_u64)oc_part_rd32(p) |
           ((oc_part_u64)oc_part_rd32(p + 4) << 32);
}

static void oc_part_wr32(oc_part_u8 *p, oc_part_u32 v)
{
    p[0] = (oc_part_u8)v;
    p[1] = (oc_part_u8)(v >> 8);
    p[2] = (oc_part_u8)(v >> 16);
    p[3] = (oc_part_u8)(v >> 24);
}

/* ------------------------------------------------------------------ */
/* Shared helpers                                                      */
/* ------------------------------------------------------------------ */

/* IEEE 802.3 CRC32, reflected, polynomial 0xEDB88320, init 0xFFFFFFFF,
 * final inversion.  This is the checksum the UEFI spec names for both
 * GPT CRC32 fields, and the same one gzip/PKZIP use.
 *
 * Nibble-at-a-time would be shorter; the bitwise form is kept because it
 * needs no 1 KiB table, and the table would have to live in .rodata of a
 * boot loader that has none to spare.  At boot the cost is irrelevant
 * (a 16 KiB entry array takes microseconds). */
oc_part_u32 oc_part_crc32(const void *buf, oc_part_u32 len)
{
    const oc_part_u8 *p = (const oc_part_u8 *)buf;
    oc_part_u32 crc = 0xFFFFFFFFu;
    oc_part_u32 i;
    int k;

    for (i = 0; i < len; i++) {
        crc ^= (oc_part_u32)p[i];
        for (k = 0; k < 8; k++) {
            if (crc & 1u)
                crc = (crc >> 1) ^ 0xEDB88320u;
            else
                crc >>= 1;
        }
    }
    return ~crc;
}

/* GPT header CRC32.  Per the UEFI spec the HeaderCRC32 field itself is
 * treated as zero for the computation, and the range is exactly
 * HeaderSize bytes (not the whole sector).  The caller's buffer is
 * restored, so this is safe to call on the decoded header in place. */
oc_part_u32 oc_part_gpt_header_crc(const oc_part_u8 *hdr,
                                   oc_part_u32 header_size)
{
    oc_part_u32 crc;

    if (hdr == 0 || header_size < 16u || header_size > OC_PART_SECTOR)
        return 0u;

    /* The CRC field sits at offset 0x10 in the header. We must compute
     * over the header with that 4-byte field zeroed; the caller may have
     * handed us a const buffer, so the copy is zeroed rather than the
     * input. */
    {
        oc_part_u8 tmp[OC_PART_SECTOR];
        oc_part_u32 i;
        for (i = 0; i < header_size; i++)
            tmp[i] = hdr[i];
        oc_part_wr32(tmp + 0x10, 0u);
        crc = oc_part_crc32(tmp, header_size);
    }
    return crc;
}

/* The on-disk byte form of C12A7328-F81F-11D2-BA4B-00A0C93EC93B.
 * GPT GUIDs store the first three fields little-endian, so the bytes are
 * 28 73 2A C1 / 1F F8 / D2 11 / then the last two fields big-endian. */
const oc_part_u8 OC_PART_GPT_ESP_GUID[16] = {
    0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11,
    0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B,
};

int oc_part_guid_eq(const oc_part_u8 *a, const oc_part_u8 *b)
{
    int i;
    if (a == 0 || b == 0)
        return 0;
    for (i = 0; i < 16; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

/* Collapse a 72-byte UTF-16LE GPT label to ASCII.  The spec allows any
 * BMP character; this core keeps printable ASCII and substitutes '_' for
 * everything else, which is what the shell/`parted` surface can render.
 * A leading UTF-16 NUL terminates (an unused-name partition). */
void oc_part_utf16_to_ascii(const oc_part_u8 *utf16, oc_part_u32 nbytes,
                            char *out, oc_part_u32 cap)
{
    oc_part_u32 c;
    oc_part_u32 n = 0;

    if (out == 0 || cap == 0)
        return;
    out[0] = 0;
    if (utf16 == 0)
        return;

    for (c = 0; c + 1 < nbytes && n + 1 < cap; c += 2) {
        oc_part_u8 lo = utf16[c];
        oc_part_u8 hi = utf16[c + 1];
        if (lo == 0 && hi == 0)
            break;
        if (hi == 0 && lo >= 0x20 && lo < 0x7F)
            out[n++] = (char)lo;
        else
            out[n++] = '_';
    }
    out[n] = 0;
}

/* ------------------------------------------------------------------ */
/* Byte-addressed block I/O helpers                                    */
/* ------------------------------------------------------------------ */

/* Byte offset of logical sector `lba` on the device. */
static oc_part_u64 oc_part_lba_off(const oc_part_env_t *env, oc_part_u64 lba)
{
    return env->base_offset + lba * (oc_part_u64)env->sector_size;
}

/* Read `len` bytes at sector `lba`.  `len` is clamped to one sector; the
 * structures decoded here never exceed a sector. */
static int oc_part_read_lba(const oc_part_env_t *env, oc_part_u64 lba,
                            void *buf, oc_part_u32 len)
{
    if (env->read == 0)
        return OC_PART_ERR_IO;
    if (len > env->sector_size)
        len = env->sector_size;
    return env->read(env->ctx, oc_part_lba_off(env, lba), buf, len);
}

/* Read `len` bytes at an absolute byte offset (used for GPT entries,
 * which are byte-addressed and may not be sector-aligned in exotic
 * entry-size layouts). */
static int oc_part_read_bytes(const oc_part_env_t *env, oc_part_u64 off,
                              void *buf, oc_part_u32 len)
{
    if (env->read == 0)
        return OC_PART_ERR_IO;
    return env->read(env->ctx, env->base_offset + off, buf, len);
}

static void oc_part_zero(oc_part_table_t *out)
{
    oc_part_u32 i;
    out->kind = OC_PART_KIND_NONE;
    out->truncated = 0;
    out->from_backup = 0;
    out->_pad = 0;
    out->count = 0;
    out->disk_sectors = 0;
    for (i = 0; i < OC_PART_MAX_ENTRIES; i++) {
        oc_part_entry_t *e = &out->entries[i];
        e->start_lba = 0;
        e->num_sectors = 0;
        e->mbr_type = 0;
        e->flags = 0;
        e->index = 0;
        {
            int k;
            for (k = 0; k < 16; k++)
                e->gpt_type[k] = 0;
        }
        e->name[0] = 0;
    }
}

/* Append one entry after validation.  Returns 1 when stored, 0 when the
 * entry was refused or the table is full (a full table sets truncated).
 *
 * The range rules are the ones the old per-component decoders disagreed
 * about; they are now one rule set:
 *   - start 0 is impossible for a real partition (LBA0 holds the table)
 *   - num_sectors 0 is meaningless and would produce a zero-length window
 *   - when the capacity is known, the window must fit inside the disk
 * A caller that does not know the capacity passes 0 and keeps the entries
 * the old decoders also kept (validation is weaker, never stronger than
 * the disk evidence allows - and never invents data). */
static int oc_part_add(oc_part_table_t *out, oc_part_u64 start,
                       oc_part_u64 nsec, oc_part_u32 mbr_type,
                       oc_part_u8 flags, oc_part_u8 index,
                       const oc_part_u8 *gpt_type, const char *name,
                       oc_part_u64 capacity)
{
    oc_part_entry_t *e;
    oc_part_u32 i;

    if (start == 0 || nsec == 0)
        return 0;
    if (capacity != 0) {
        /* Guard the addition itself: start + nsec must not wrap. */
        if (start >= capacity)
            return 0;
        if (nsec > capacity - start)
            return 0;
    }
    if (out->count >= OC_PART_MAX_ENTRIES) {
        out->truncated = 1;
        return 0;
    }

    e = &out->entries[out->count];
    e->start_lba = start;
    e->num_sectors = nsec;
    e->mbr_type = mbr_type;
    e->flags = flags;
    e->index = index;
    for (i = 0; i < 16; i++)
        e->gpt_type[i] = gpt_type ? gpt_type[i] : 0;

    i = 0;
    if (name != 0) {
        while (name[i] != 0 && i + 1 < OC_PART_NAME_MAX) {
            e->name[i] = name[i];
            i++;
        }
    }
    e->name[i] = 0;

    out->count++;
    return 1;
}

/* ------------------------------------------------------------------ */
/* MBR                                                                 */
/* ------------------------------------------------------------------ */

#define OC_PART_MBR_SIG_OFF    0x1FE
#define OC_PART_MBR_ENT_OFF    0x1BE
#define OC_PART_MBR_ENT_SIZE   16
#define OC_PART_MBR_SIG        0xAA55u

/* MBR partition type bytes with special meaning in this parser. */
#define OC_PART_TYPE_EMPTY     0x00u
#define OC_PART_TYPE_EXTENDED  0x05u   /* DOS 3.3 extended container   */
#define OC_PART_TYPE_EXT_LBA   0x0Fu   /* Win95 extended (LBA)         */
#define OC_PART_TYPE_EXT_LINUX 0x85u   /* Linux extended               */
#define OC_PART_TYPE_GPT_PROT  0xEEu   /* GPT protective MBR           */
#define OC_PART_TYPE_ESP       0xEFu   /* EFI System Partition         */

static int oc_part_is_extended(oc_part_u32 type)
{
    return type == OC_PART_TYPE_EXTENDED || type == OC_PART_TYPE_EXT_LBA ||
           type == OC_PART_TYPE_EXT_LINUX;
}

/* Decode one MBR/EBR sector's four slots.  `window_base` is the LBA the
 * slot StartLBA fields are relative to: 0 for the primary MBR (where the
 * fields ARE absolute) and the EBR's own LBA for a logical entry (where
 * the spec makes them relative to the EBR).  `base_abs` is the absolute
 * LBA the relative value is added to.
 *
 * This relative-vs-absolute distinction is the classic logical-partition
 * bug: the logical entry's StartLBA is relative to ITS EBR, while the
 * link entry's StartLBA (handled by the caller) is relative to the
 * extended container's start.  Both are explicit here. */
static int oc_part_mbr_slots(const oc_part_u8 *sec, oc_part_table_t *out,
                             oc_part_u64 capacity, oc_part_u64 base_abs,
                             int logical, oc_part_u8 first_index,
                             oc_part_u64 ext_start, int *saw_extended)
{
    int i;
    int added = 0;

    for (i = 0; i < 4; i++) {
        const oc_part_u8 *e = sec + OC_PART_MBR_ENT_OFF +
                              (oc_part_u32)i * OC_PART_MBR_ENT_SIZE;
        oc_part_u32 type = (oc_part_u32)e[4];
        oc_part_u64 start;
        oc_part_u64 nsec;

        if (type == OC_PART_TYPE_EMPTY)
            continue;

        /* The protective entry is not a partition; on a GPT disk it is
         * replaced by the GPT decode, and on the OCIRE shadow disk the
         * caller handles it.  Never emit it as a normal volume. */
        if (type == OC_PART_TYPE_GPT_PROT)
            continue;

        if (!logical && oc_part_is_extended(type)) {
            /* Container only: its payload is the EBR chain, emitted
             * separately.  Report the container's own geometry to the
             * caller so it can walk it. */
            if (saw_extended != 0)
                *saw_extended = 1;
            if (ext_start != 0) {
                /* already set by the first container */
            }
            continue;
        }

        start = (oc_part_u64)oc_part_rd32(e + 8);
        nsec = (oc_part_u64)oc_part_rd32(e + 12);

        /* Relative-to-base for logical entries.  The primary MBR's
         * StartLBA is already absolute, so base_abs is 0 there. */
        if (start != 0)
            start += base_abs;

        {
            oc_part_u8 flags = 0;
            if (e[0] & 0x80u)
                flags |= OC_PART_FLAG_BOOTABLE;
            if (logical)
                flags |= OC_PART_FLAG_LOGICAL;
            if (type == OC_PART_TYPE_ESP)
                flags |= OC_PART_FLAG_ESP;

            added += oc_part_add(out, start, nsec, type, flags,
                                 (oc_part_u8)(first_index + i),
                                 0, "", capacity);
        }
    }
    return added;
}

/* Walk the EBR chain rooted at the extended container `ext_start`. */
static int oc_part_mbr_logical(const oc_part_env_t *env,
                               oc_part_table_t *out, oc_part_u64 capacity,
                               oc_part_u64 ext_start, oc_part_u8 index_hint)
{
    oc_part_u64 ebr = ext_start;
    oc_part_u64 prev_ebr = 0;
    int depth = 0;
    int added = 0;

    while (ebr != 0 && depth < OC_PART_EBR_LIMIT) {
        const oc_part_u8 *e0;
        const oc_part_u8 *e1;
        oc_part_u64 start;
        oc_part_u64 nsec;
        oc_part_u32 type0;
        oc_part_u32 type1;

        if (capacity != 0 && ebr >= capacity)
            break;
        if (oc_part_read_lba(env, ebr, s_sec0, OC_PART_SECTOR) != 0)
            break;
        if (oc_part_rd16(s_sec0 + OC_PART_MBR_SIG_OFF) != OC_PART_MBR_SIG)
            break;

        /* Slot 0 of an EBR describes the logical partition.  Its StartLBA
         * is relative to THIS EBR (spec), so base_abs = ebr. */
        e0 = s_sec0 + OC_PART_MBR_ENT_OFF;
        type0 = (oc_part_u32)e0[4];
        if (type0 != OC_PART_TYPE_EMPTY &&
            type0 != OC_PART_TYPE_GPT_PROT &&
            !oc_part_is_extended(type0)) {
            start = (oc_part_u64)oc_part_rd32(e0 + 8);
            nsec = (oc_part_u64)oc_part_rd32(e0 + 12);
            if (start != 0)
                start += ebr;
            {
                oc_part_u8 flags = OC_PART_FLAG_LOGICAL;
                if (e0[0] & 0x80u)
                    flags |= OC_PART_FLAG_BOOTABLE;
                added += oc_part_add(out, start, nsec, type0, flags,
                                     (oc_part_u8)(index_hint + depth + 4u),
                                     0, "", capacity);
            }
        }

        /* Slot 1 links to the NEXT EBR.  Its StartLBA is relative to the
         * extended container's start, NOT to this EBR - the asymmetry the
         * header comment calls out. */
        e1 = s_sec0 + OC_PART_MBR_ENT_OFF + OC_PART_MBR_ENT_SIZE;
        type1 = (oc_part_u32)e1[4];
        if (type1 == OC_PART_TYPE_EMPTY)
            break;
        if (!oc_part_is_extended(type1))
            break;

        {
            oc_part_u64 next_rel = (oc_part_u64)oc_part_rd32(e1 + 8);
            oc_part_u64 next;
            if (next_rel == 0)
                break;
            next = ext_start + next_rel;
            if (next == ebr || next == prev_ebr)
                break;              /* self/backward loop guard */
            prev_ebr = ebr;
            ebr = next;
        }
        depth++;
    }
    return added;
}

int oc_part_scan_mbr(const oc_part_env_t *env, oc_part_u64 capacity_sectors,
                     oc_part_table_t *out)
{
    oc_part_u64 capacity = 0;
    oc_part_u64 ext_start = 0;
    oc_part_u32 i;
    int saw_extended = 0;

    if (env == 0 || out == 0)
        return OC_PART_ERR_INVAL;
    oc_part_zero(out);
    if (env->read == 0)
        return OC_PART_ERR_IO;
    if (env->sector_size < 512u)
        return OC_PART_ERR_INVAL;

    /* Capacity in the caller's sector units for the range checks. */
    if (capacity_sectors != 0)
        capacity = capacity_sectors;

    if (oc_part_read_lba(env, 0, s_sec0, OC_PART_SECTOR) != 0)
        return OC_PART_ERR_IO;
    if (oc_part_rd16(s_sec0 + OC_PART_MBR_SIG_OFF) != OC_PART_MBR_SIG)
        return OC_PART_ERR_NOSIG;

    out->kind = OC_PART_KIND_MBR;
    out->disk_sectors = capacity;

    /* Primaries.  Collect the extended container's start for the chain
     * walk; a disk may legally carry one container only. */
    for (i = 0; i < 4; i++) {
        const oc_part_u8 *e = s_sec0 + OC_PART_MBR_ENT_OFF +
                              i * OC_PART_MBR_ENT_SIZE;
        oc_part_u32 type = (oc_part_u32)e[4];
        if (oc_part_is_extended(type) && ext_start == 0) {
            oc_part_u64 s = (oc_part_u64)oc_part_rd32(e + 8);
            if (s != 0)
                ext_start = s;
            saw_extended = 1;
        }
    }

    oc_part_mbr_slots(s_sec0, out, capacity, 0, 0, 1, ext_start,
                      &saw_extended);

    if (ext_start != 0)
        oc_part_mbr_logical(env, out, capacity, ext_start, 1);

    /* Signature but every slot empty/invalid: this is the "whole-disk
     * filesystem whose boot sector happens to end in 0x55AA" shape
     * (mformat leaves stray 0x1BE bytes).  Report it as no table rather
     * than invent partitions - the caller may still try a whole-disk FS. */
    if (out->count == 0) {
        out->kind = OC_PART_KIND_NONE;
        return OC_PART_ERR_NOSIG;
    }
    return OC_PART_OK;
}

/* ------------------------------------------------------------------ */
/* GPT                                                                 */
/* ------------------------------------------------------------------ */

#define OC_PART_GPT_SIG         "EFI PART"
#define OC_PART_GPT_SIG_LEN     8
#define OC_PART_GPT_MIN_HDR     92u
#define OC_PART_GPT_REV_MAJOR   1u

/* GPT header field offsets (UEFI spec, 92-byte header). */
#define OC_PART_GPT_OFS_REV      0x08
#define OC_PART_GPT_OFS_HDRSIZE  0x0C
#define OC_PART_GPT_OFS_HDRCRC   0x10
#define OC_PART_GPT_OFS_MYLBA    0x18
#define OC_PART_GPT_OFS_ALTLBA   0x20
#define OC_PART_GPT_OFS_ENTLBA   0x48
#define OC_PART_GPT_OFS_NUMENT   0x50
#define OC_PART_GPT_OFS_ENTSIZE  0x54
#define OC_PART_GPT_OFS_ENTCRC   0x58

/* Partition entry field offsets (UEFI spec, 128-byte minimum entry). */
#define OC_PART_ENT_OFS_START    0x20
#define OC_PART_ENT_OFS_END      0x28
#define OC_PART_ENT_OFS_NAME     0x38
#define OC_PART_ENT_NAME_BYTES   72

/* Validate one candidate GPT header sector.  Returns 0 when the header is
 * spec-valid for the LBA it was read from, negative otherwise.  On
 * success the decoded fields are written through the out-params.
 *
 * Every check here is a documented UEFI requirement:
 *   - signature "EFI PART"
 *   - Revision major == 1
 *   - HeaderSize >= 92 and <= sector size
 *   - HeaderCRC32 over HeaderSize bytes with the CRC field zeroed
 *   - MyLBA equals the LBA the header was actually read from (catches a
 *     backup header being mistaken for the primary and vice versa)
 *   - PartitionEntryLBA / NumberOfPartitionEntries / SizeOfPartitionEntry
 *     sane, with the entry size a power of two >= 128
 */
static int oc_part_gpt_check_header(const oc_part_u8 *hdr,
                                    oc_part_u64 read_lba,
                                    oc_part_u32 sector_size,
                                    oc_part_u64 *ent_lba,
                                    oc_part_u32 *num_ent,
                                    oc_part_u32 *ent_size,
                                    oc_part_u32 *ent_crc,
                                    oc_part_u64 *alt_lba)
{
    oc_part_u32 rev;
    oc_part_u32 hsize;
    oc_part_u32 stored_crc;
    oc_part_u32 calc_crc;
    oc_part_u64 my_lba;
    oc_part_u32 nent;
    oc_part_u32 esize;
    int i;

    for (i = 0; i < OC_PART_GPT_SIG_LEN; i++)
        if (hdr[i] != (oc_part_u8)OC_PART_GPT_SIG[i])
            return OC_PART_ERR_CORRUPT;

    rev = oc_part_rd32(hdr + OC_PART_GPT_OFS_REV);
    if ((rev >> 16) != OC_PART_GPT_REV_MAJOR)
        return OC_PART_ERR_CORRUPT;

    hsize = oc_part_rd32(hdr + OC_PART_GPT_OFS_HDRSIZE);
    if (hsize < OC_PART_GPT_MIN_HDR || hsize > sector_size)
        return OC_PART_ERR_CORRUPT;

    stored_crc = oc_part_rd32(hdr + OC_PART_GPT_OFS_HDRCRC);
    calc_crc = oc_part_gpt_header_crc(hdr, hsize);
    if (calc_crc != stored_crc)
        return OC_PART_ERR_CORRUPT;

    my_lba = oc_part_rd64(hdr + OC_PART_GPT_OFS_MYLBA);
    if (my_lba != read_lba)
        return OC_PART_ERR_CORRUPT;

    *ent_lba = oc_part_rd64(hdr + OC_PART_GPT_OFS_ENTLBA);
    nent = oc_part_rd32(hdr + OC_PART_GPT_OFS_NUMENT);
    esize = oc_part_rd32(hdr + OC_PART_GPT_OFS_ENTSIZE);
    *ent_crc = oc_part_rd32(hdr + OC_PART_GPT_OFS_ENTCRC);
    *alt_lba = oc_part_rd64(hdr + OC_PART_GPT_OFS_ALTLBA);

    if (*ent_lba == 0 || nent == 0)
        return OC_PART_ERR_CORRUPT;
    if (esize < 128u || esize > OC_PART_ENTRY_BUF)
        return OC_PART_ERR_CORRUPT;
    if ((esize & (esize - 1u)) != 0u)     /* must be a power of two */
        return OC_PART_ERR_CORRUPT;

    *num_ent = nent;
    *ent_size = esize;
    return OC_PART_OK;
}

/* Decode the entry array described by a validated header.  Verifies the
 * array CRC32 over the spec range (NumberOfPartitionEntries *
 * SizeOfPartitionEntry) by streaming the array through a sector-sized
 * window, then decodes the used entries one byte-addressed read each.
 *
 * The streaming CRC matters: an entry array is 16 KiB on a default GPT,
 * which is far too big to buffer in a boot loader, and the UEFI spec
 * REQUIRES the array checksum to cover all of it.  Skipping the check
 * because "it does not fit" is exactly the shortcut the spec forbids. */
static int oc_part_gpt_entries(const oc_part_env_t *env, oc_part_table_t *out,
                               oc_part_u64 ent_lba, oc_part_u32 num_ent,
                               oc_part_u32 ent_size, oc_part_u32 ent_crc,
                               oc_part_u64 capacity)
{
    oc_part_u64 array_bytes = (oc_part_u64)num_ent * (oc_part_u64)ent_size;
    oc_part_u64 base_byte = ent_lba * (oc_part_u64)env->sector_size;
    oc_part_u64 done = 0;
    oc_part_u32 crc = 0xFFFFFFFFu;
    oc_part_u32 i;
    oc_part_u32 decode_n;

    /* Stream the entry array for the checksum.  Chunk size is bounded by
     * the sector window; `done` may end mid-sector but the window is
     * re-read from the exact byte offset, so no alignment assumption. */
    while (done < array_bytes) {
        oc_part_u32 chunk = (oc_part_u32)((array_bytes - done >
                                           (oc_part_u64)OC_PART_SECTOR)
                                          ? (oc_part_u64)OC_PART_SECTOR
                                          : (array_bytes - done));
        oc_part_u32 b;
        if (oc_part_read_bytes(env, base_byte + done, s_crc, chunk) != 0)
            return OC_PART_ERR_IO;
        for (b = 0; b < chunk; b++) {
            int k;
            crc ^= (oc_part_u32)s_crc[b];
            for (k = 0; k < 8; k++) {
                if (crc & 1u)
                    crc = (crc >> 1) ^ 0xEDB88320u;
                else
                    crc >>= 1;
            }
        }
        done += chunk;
    }
    if (~crc != ent_crc)
        return OC_PART_ERR_CORRUPT;

    /* Decode.  Only the first OC_PART_MAX_ENTRIES used entries can be
     * stored, but we must scan from the start and keep walking used slots
     * until the table is full; a full table flags truncated.
     *
     * A zeroed type GUID means "unused slot" per the UEFI spec; it is not
     * an error and not a partition. */
    decode_n = num_ent;
    for (i = 0; i < decode_n; i++) {
        const oc_part_u8 *e = s_ent;
        int used = 0;
        oc_part_u64 first;
        oc_part_u64 last;
        int k;

        if (oc_part_read_bytes(env,
                base_byte + (oc_part_u64)i * (oc_part_u64)ent_size,
                s_ent, ent_size) != 0)
            return OC_PART_ERR_IO;

        for (k = 0; k < 16; k++)
            if (e[k] != 0) {
                used = 1;
                break;
            }
        if (!used)
            continue;

        first = oc_part_rd64(e + OC_PART_ENT_OFS_START);
        last = oc_part_rd64(e + OC_PART_ENT_OFS_END);

        /* Refuse inverted entries instead of letting last - first + 1
         * wrap into a ~2^64 sector window. */
        if (first == 0 || last < first)
            continue;

        {
            oc_part_u8 flags = 0;
            char name[OC_PART_NAME_MAX];

            oc_part_utf16_to_ascii(e + OC_PART_ENT_OFS_NAME,
                                   OC_PART_ENT_NAME_BYTES,
                                   name, OC_PART_NAME_MAX);
            if (oc_part_guid_eq(e, OC_PART_GPT_ESP_GUID))
                flags |= OC_PART_FLAG_ESP;

            /* type byte 0 of the GUID is a rough MBR-style indicator and
             * is what the old components exposed; kept for compatibility
             * with the existing `parted` rendering. */
            if (!oc_part_add(out, first, last - first + 1,
                             (oc_part_u32)e[0], flags, (oc_part_u8)(i + 1u),
                             e, name, capacity))
                if (out->count >= OC_PART_MAX_ENTRIES)
                    break;
        }
    }
    return OC_PART_OK;
}

/* Set by oc_part_gpt_at() whenever a candidate header passes full
 * validation.  The top-level dispatcher uses it to tell the two ways a
 * GPT decode can fail apart, which have OPPOSITE meanings:
 *
 *   s_hdr_valid == 0  no GPT header anywhere -> the 0xEE entry is the
 *                     OCIRE WP-01 shadow volume range (SHADOW).
 *   s_hdr_valid == 1  a real, CRC-valid GPT header exists but its
 *                     partition entry array does not check out -> the
 *                     disk is CORRUPT.  Reporting a torn GPT as a shadow
 *                     volume would hand the filesystem layer a bogus
 *                     whole-disk window, which is exactly the class of
 *                     damage this parser exists to prevent. */
static int s_hdr_valid;

/* Decode the GPT using the header at `hdr_lba`.  `from_backup` marks the
 * result so callers can report that they recovered a torn primary. */
static int oc_part_gpt_at(const oc_part_env_t *env, oc_part_u64 capacity,
                          oc_part_table_t *out, oc_part_u64 hdr_lba,
                          int from_backup)
{
    oc_part_u64 ent_lba = 0;
    oc_part_u32 num_ent = 0;
    oc_part_u32 ent_size = 0;
    oc_part_u32 ent_crc = 0;
    oc_part_u64 alt_lba = 0;
    int rc;

    if (capacity != 0 && hdr_lba >= capacity)
        return OC_PART_ERR_CORRUPT;
    if (oc_part_read_lba(env, hdr_lba, s_hdr, OC_PART_SECTOR) != 0)
        return OC_PART_ERR_IO;

    rc = oc_part_gpt_check_header(s_hdr, hdr_lba, env->sector_size,
                                  &ent_lba, &num_ent, &ent_size,
                                  &ent_crc, &alt_lba);
    if (rc != OC_PART_OK)
        return rc;

    /* From here on the header itself is proven good. */
    s_hdr_valid = 1;

    out->kind = OC_PART_KIND_GPT;
    out->from_backup = from_backup ? 1u : 0u;
    rc = oc_part_gpt_entries(env, out, ent_lba, num_ent, ent_size,
                             ent_crc, capacity);
    if (rc != OC_PART_OK) {
        oc_part_zero(out);
        return rc;
    }
    /* An entry array CRC failure is fatal; a table that decoded but has
     * zero used entries is a legal (empty) GPT. */
    return OC_PART_OK;
}

int oc_part_scan_gpt(const oc_part_env_t *env, oc_part_u64 capacity_sectors,
                     oc_part_table_t *out)
{
    oc_part_u64 capacity;
    oc_part_u64 alt_lba = 0;
    oc_part_u64 last_lba;
    int rc;

    if (env == 0 || out == 0)
        return OC_PART_ERR_INVAL;
    oc_part_zero(out);
    if (env->read == 0)
        return OC_PART_ERR_IO;
    if (env->sector_size < 512u)
        return OC_PART_ERR_INVAL;

    capacity = capacity_sectors;
    s_hdr_valid = 0;

    /* Primary at LBA1. */
    rc = oc_part_gpt_at(env, capacity, out, 1, 0);
    if (rc == OC_PART_OK)
        return OC_PART_OK;

    /* The primary is torn or invalid.  The UEFI spec's whole point in
     * keeping a backup at the last usable LBA is this case, so recover
     * from it instead of declaring the disk unpartitioned.
     *
     * Where the backup lives: the primary header's AlternateLBA when we
     * could read enough of the primary to trust it, otherwise the disk's
     * last LBA.  Both are tried. */
    oc_part_zero(out);
    if (oc_part_read_lba(env, 1, s_hdr, OC_PART_SECTOR) == 0) {
        alt_lba = oc_part_rd64(s_hdr + OC_PART_GPT_OFS_ALTLBA);
        /* Sanity: an alternate LBA of 0 or 1 is not a backup. */
        if (alt_lba <= 1)
            alt_lba = 0;
    }

    if (capacity != 0) {
        last_lba = capacity - 1;
        if (alt_lba != 0 && alt_lba != last_lba) {
            rc = oc_part_gpt_at(env, capacity, out, alt_lba, 1);
            if (rc == OC_PART_OK)
                return OC_PART_OK;
            oc_part_zero(out);
        }
        rc = oc_part_gpt_at(env, capacity, out, last_lba, 1);
        if (rc == OC_PART_OK)
            return OC_PART_OK;
        oc_part_zero(out);
    } else if (alt_lba != 0) {
        rc = oc_part_gpt_at(env, capacity, out, alt_lba, 1);
        if (rc == OC_PART_OK)
            return OC_PART_OK;
        oc_part_zero(out);
    }

    /* No usable GPT anywhere. */
    return OC_PART_ERR_CORRUPT;
}

/* ------------------------------------------------------------------ */
/* Top-level dispatch                                                  */
/* ------------------------------------------------------------------ */

int oc_part_scan(const oc_part_env_t *env, oc_part_u64 capacity_sectors,
                 oc_part_table_t *out)
{
    oc_part_u64 capacity;
    oc_part_u32 prot = 0;
    oc_part_u32 real_primary = 0;
    oc_part_u32 i;
    oc_part_u64 shadow_first = 0;
    oc_part_u64 shadow_nsec = 0;
    int rc;

    if (env == 0 || out == 0)
        return OC_PART_ERR_INVAL;
    oc_part_zero(out);
    if (env->read == 0)
        return OC_PART_ERR_IO;
    if (env->sector_size < 512u)
        return OC_PART_ERR_INVAL;

    capacity = capacity_sectors;

    if (oc_part_read_lba(env, 0, s_sec0, OC_PART_SECTOR) != 0)
        return OC_PART_ERR_IO;

    /* No MBR signature at all: no table.  A GPT disk always carries a
     * protective MBR, so a missing signature also rules the GPT out. */
    if (oc_part_rd16(s_sec0 + OC_PART_MBR_SIG_OFF) != OC_PART_MBR_SIG) {
        out->kind = OC_PART_KIND_NONE;
        return OC_PART_ERR_NOSIG;
    }

    for (i = 0; i < 4; i++) {
        const oc_part_u8 *e = s_sec0 + OC_PART_MBR_ENT_OFF +
                              i * OC_PART_MBR_ENT_SIZE;
        oc_part_u32 type = (oc_part_u32)e[4];
        if (type == OC_PART_TYPE_EMPTY)
            continue;
        if (type == OC_PART_TYPE_GPT_PROT) {
            prot++;
            shadow_first = (oc_part_u64)oc_part_rd32(e + 8);
            shadow_nsec = (oc_part_u64)oc_part_rd32(e + 12);
        } else if (!oc_part_is_extended(type)) {
            real_primary++;
        }
    }

    /* Protective MBR present and no ordinary primary: this is either a
     * GPT disk or the OCIRE 0xEE shadow shape.  GPT wins when a valid
     * header exists. */
    if (prot > 0 && real_primary == 0) {
        s_hdr_valid = 0;
        rc = oc_part_scan_gpt(env, capacity, out);
        if (rc == OC_PART_OK) {
            if (out->count > 0 || out->kind == OC_PART_KIND_GPT)
                return OC_PART_OK;
        }
        /* A CRC-valid GPT header existed but its entry array did not
         * validate.  That is a damaged GPT, NOT a shadow volume: refuse
         * it rather than hand out a fabricated whole-disk window. */
        if (s_hdr_valid) {
            oc_part_zero(out);
            return OC_PART_ERR_CORRUPT;
        }
        /* No GPT header anywhere: the 0xEE entry IS the volume range
         * (OCIRE WP-01 shadow disk). */
        oc_part_zero(out);
        out->kind = OC_PART_KIND_SHADOW;
        out->disk_sectors = capacity;
        oc_part_add(out, shadow_first, shadow_nsec,
                    OC_PART_TYPE_GPT_PROT, 0, 1, 0, "", capacity);
        return OC_PART_OK;
    }

    /* Ordinary MBR (possibly with an extended container). */
    oc_part_zero(out);
    rc = oc_part_scan_mbr(env, capacity, out);
    return rc;
}
