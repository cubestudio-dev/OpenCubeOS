/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - 3.0.0-WP-10d-storage-sd-mmc-and-partition
 * File: include/oc_part_core.h
 * Purpose: THE ONE MBR/GPT partition-table parser shared by OCBL, OCSE,
 *          OCOS and OCIRE.
 *
 *          Before this file the four components each carried their own
 *          decoder and they had drifted apart in ways that mattered:
 *
 *            ocbl/common/ocbl_part.c       MBR + GPT, no CRC32 check,
 *                                          no backup-header fallback,
 *                                          no extended/logical MBR
 *            ocos/services/block/src/
 *              svc_block_part.c            MBR + GPT, header+array CRC32,
 *                                          no extended/logical MBR
 *            ocse/drivers/block/
 *              driver_block_part.c         byte-identical copy of the OCOS
 *                                          one (same include guard!)
 *            ocire/ocire_disk.c            a private GPT walker that only
 *                                          hunts for the ESP, no CRC32
 *
 *          The spec requires ONE set of semantics and ONE error policy, so
 *          the on-disk decoding lives here once and every component links
 *          this file through a thin adapter that supplies block I/O.  This
 *          is the same "single source of truth" arrangement the filesystem
 *          unification already established for NTFS in
 *          include/oc_fs_ntfs_core.c - and for the same reason: the four
 *          kernels have four different include trees and four different
 *          base-type vocabularies, so the shared core defines its own
 *          fixed-width aliases and never includes a component "types.h".
 *
 *          The four components see this directory:
 *              OCBL   -I$(OC_ROOT)/include   (ocbl.mk OCBL_CFLAGS)
 *              OCSE   -I$(OC_ROOT)/include   (ocse.mk OCSE_CFLAGS)
 *              OCOS   -I$(OC_ROOT)/include   (Makefile KERNEL_CFLAGS)
 *              OCIRE  -I$(OC_ROOT)/include   (ocire.mk OCIRE_CFLAGS)
 *
 * ---------------------------------------------------------------------
 * ON-DISK AUTHORITY (every offset below is transcribed from these, see
 * evidence/wp-10d-storage-sd-mmc-and-partition/manual-partition.md):
 *
 *   - UEFI Specification 2.10, chapter 5 "GUID Partition Table (GPT) Disk
 *     Layout": LBA0 protective MBR, LBA1 primary header, partition entry
 *     array, backup header at the last LBA, the 92-byte header layout, the
 *     128-byte entry layout, and the two CRC32 fields (header CRC over
 *     HeaderSize bytes with the CRC field zeroed; entry-array CRC over
 *     NumberOfPartitionEntries * SizeOfPartitionEntry bytes).
 *   - Microsoft "MBR" / IBM PC partitioning: the 16-byte entry at
 *     0x1BE+16*i, the 0xAA55 signature at 0x1FE, extended containers
 *     0x05/0x0F/0x85 and the EBR chain.
 *   - IEEE 802.3 CRC32 (reflected polynomial 0xEDB88320, init
 *     0xFFFFFFFF, final inversion) - the same checksum gzip/PKZIP use and
 *     the one the UEFI GPT fields specify.
 * ---------------------------------------------------------------------
 * SEMANTICS (identical for all four callers - this is the contract):
 *
 *   1. Read LBA0. No 0xAA55 -> OC_PART_KIND_NONE (a whole-disk filesystem
 *      is still possible; the caller decides).
 *   2. A protective 0xEE entry present -> try GPT at LBA1. A VALID GPT
 *      (signature + header CRC32 + MyLBA==1) wins. If the primary header
 *      is invalid or torn, retry the BACKUP header named by the 0xEE entry
 *      or by the disk's last LBA - this is the "backup GPT header support"
 *      the spec requires and the old decoders lacked.
 *   3. 0xEE with no readable/valid GPT header anywhere -> OC_PART_KIND_SHADOW
 *      (the WP-01/WP-02 OCIRE recovery-disk shape: the 0xEE entry IS the
 *      FAT12 shadow range).
 *   4. Otherwise MBR: four primary slots, then - if an extended container
 *      (0x05/0x0F/0x85) is present - walk the EBR chain and emit logical
 *      partitions. The two different StartLBA bases (logical entry is
 *      relative to its own EBR; the next-EBR link is relative to the
 *      extended container's start) are handled explicitly; getting this
 *      wrong is the classic logical-partition bug.
 *   5. Every emitted entry is range-checked against the device capacity
 *      when the caller supplies one (capacity 0 = unknown, skip the check).
 *      Inverted or zero-length entries are refused, never wrapped.
 *   6. A refused/invalid table returns a negative error code and leaves
 *      out->count == 0. It never half-populates a table.
 */
#ifndef OC_PART_CORE_H
#define OC_PART_CORE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Fixed-width aliases.  The four components spell their base types    */
/* differently (u8 vs uint8_t vs their own typedefs), so the shared    */
/* core defines its own and never depends on a kernel "types.h".       */
/* ------------------------------------------------------------------ */
typedef uint8_t  oc_part_u8;
typedef uint16_t oc_part_u16;
typedef uint32_t oc_part_u32;
typedef uint64_t oc_part_u64;

/* ------------------------------------------------------------------ */
/* Return codes.  Negative = the table was refused; 0 = decoded.       */
/* ------------------------------------------------------------------ */
#define OC_PART_OK              0
#define OC_PART_ERR_IO        (-5)   /* block layer reported a failure   */
#define OC_PART_ERR_NOSIG     (-2)   /* no 0xAA55 and no GPT: no table   */
#define OC_PART_ERR_CORRUPT   (-74)  /* CRC/signature/field validation   */
#define OC_PART_ERR_NOMEM     (-12)  /* scratch buffer unavailable       */
#define OC_PART_ERR_INVAL     (-22)  /* bad argument                     */

/* Table kind.  These values are the shared vocabulary; the component
 * adapters map them onto their own enums so no source outside this pair
 * of files has to change. */
#define OC_PART_KIND_NONE     0   /* no partition table                */
#define OC_PART_KIND_MBR      1   /* MBR, primary and/or logical       */
#define OC_PART_KIND_GPT      2   /* GPT (primary or recovered backup) */
#define OC_PART_KIND_SHADOW   3   /* 0xEE with no GPT header (OCIRE)   */

/* Per-entry flags. */
#define OC_PART_FLAG_BOOTABLE 0x01u  /* MBR active bit 0x80             */
#define OC_PART_FLAG_LOGICAL  0x02u  /* came out of the EBR chain       */
#define OC_PART_FLAG_ESP      0x04u  /* GPT ESP GUID / MBR type 0xEF    */
#define OC_PART_FLAG_BACKUP   0x08u  /* recovered from the backup GPT   */

/* Entry capacity.  The old components used 16 and 32; the shared core
 * uses the larger of the two so no caller loses entries it used to see.
 * A GPT disk with more used entries than this reports the first N and
 * sets `truncated`. */
#define OC_PART_MAX_ENTRIES   32

#define OC_PART_NAME_MAX      40   /* GPT label, ASCII-collapsed        */

typedef struct oc_part_entry {
    oc_part_u64 start_lba;
    oc_part_u64 num_sectors;
    oc_part_u32 mbr_type;          /* MBR type byte; 0 for pure GPT     */
    oc_part_u8  flags;             /* OC_PART_FLAG_*                    */
    oc_part_u8  index;             /* 1-based ordinal (slot or entry #) */
    oc_part_u8  gpt_type[16];      /* raw on-disk type GUID, 0 when MBR */
    char        name[OC_PART_NAME_MAX];  /* GPT label or ""             */
} oc_part_entry_t;

typedef struct oc_part_table {
    oc_part_u8  kind;              /* OC_PART_KIND_*                    */
    oc_part_u8  truncated;         /* 1 = more used entries than max    */
    oc_part_u8  from_backup;       /* 1 = decoded the backup GPT header */
    oc_part_u8  _pad;
    oc_part_u32 count;
    oc_part_u64 disk_sectors;      /* capacity the check used, 0=unknown */
    oc_part_entry_t entries[OC_PART_MAX_ENTRIES];
} oc_part_table_t;

/* ------------------------------------------------------------------ */
/* Environment callbacks.  Each component supplies block I/O for its   */
/* own disk abstraction (BIOS int13h for OCBL, the block service for   */
/* OCOS/OCSE, the ATA shim for OCIRE).  Offsets and lengths are in     */
/* BYTES so a caller with a 4096-byte sector needs no translation.     */
/* ------------------------------------------------------------------ */
typedef struct oc_part_env {
    /* Read exactly `len` bytes at absolute byte offset `off`.
     * Return 0 on success, negative on failure. Required. */
    int (*read)(void *ctx, oc_part_u64 off, void *buf, oc_part_u32 len);

    /* Write exactly `len` bytes. May be NULL: the parser itself is
     * read-only; only the table writers use it. */
    int (*write)(void *ctx, oc_part_u64 off, const void *buf, oc_part_u32 len);

    /* Byte offset of the FIRST sector of the disk being parsed.  Some
     * callers address a partition window rather than a whole disk; the
     * parser adds this base to every LBA it computes. */
    oc_part_u64 base_offset;

    /* Logical sector size in bytes. Mainstream value is 512; 4096 is
     * supported. Must be a power of two >= 512. */
    oc_part_u32 sector_size;

    void *ctx;
} oc_part_env_t;

/* ------------------------------------------------------------------ */
/* The parser.  These are the ONLY decoding entry points in the system.*/
/* ------------------------------------------------------------------ */

/* Decode the table on the device described by `env`.
 *
 * `capacity_sectors` is the device size in 512-byte-equivalent units of
 * `env->sector_size`; pass 0 when unknown to skip range checks.
 *
 * Returns OC_PART_OK and fills `out` (out->kind may still be
 * OC_PART_KIND_NONE when the disk simply has no table - that is a
 * successful decode of "nothing there"), or a negative OC_PART_ERR_*.
 * `out` is always fully initialised; a refusal leaves count == 0. */
int oc_part_scan(const oc_part_env_t *env, oc_part_u64 capacity_sectors,
                 oc_part_table_t *out);

/* Decode ONLY the MBR view (primary slots + EBR chain).  Returns
 * OC_PART_OK when an MBR was found, OC_PART_ERR_NOSIG when sector 0 has
 * no 0xAA55.  Used by callers that must not treat a GPT disk as MBR. */
int oc_part_scan_mbr(const oc_part_env_t *env, oc_part_u64 capacity_sectors,
                     oc_part_table_t *out);

/* Decode ONLY the GPT view.  Tries the primary header, then the backup
 * header (alternate LBA from the primary, else the last LBA).  Returns
 * OC_PART_ERR_CORRUPT when neither header validates. */
int oc_part_scan_gpt(const oc_part_env_t *env, oc_part_u64 capacity_sectors,
                     oc_part_table_t *out);

/* ------------------------------------------------------------------ */
/* Shared helpers (exported so the four adapters and the test fixtures */
/* all compute the same checksum and the same GUID comparisons).       */
/* ------------------------------------------------------------------ */

/* IEEE 802.3 CRC32 (reflected 0xEDB88320, init 0xFFFFFFFF, xorout
 * 0xFFFFFFFF) - the checksum the UEFI GPT header and entry-array CRC32
 * fields specify. */
oc_part_u32 oc_part_crc32(const void *buf, oc_part_u32 len);

/* CRC32 of a GPT header with its HeaderCRC32 field (offset 0x10) taken
 * as zero, over `header_size` bytes. `hdr` must hold header_size bytes. */
oc_part_u32 oc_part_gpt_header_crc(const oc_part_u8 *hdr,
                                   oc_part_u32 header_size);

/* The 16-byte on-disk form of the EFI System Partition type GUID
 * C12A7328-F81F-11D2-BA4B-00A0C93EC93B.  GPT GUIDs store the first three
 * fields little-endian, which is why this is not the textual order. */
extern const oc_part_u8 OC_PART_GPT_ESP_GUID[16];

/* Compare two 16-byte on-disk GUIDs. Returns 1 when equal, 0 otherwise. */
int oc_part_guid_eq(const oc_part_u8 *a, const oc_part_u8 *b);

/* Collapse a 72-byte UTF-16LE GPT label into ASCII (bytes >= 0x80 and
 * any non-printable become '_'), NUL-terminated, `cap` bytes max. */
void oc_part_utf16_to_ascii(const oc_part_u8 *utf16, oc_part_u32 nbytes,
                            char *out, oc_part_u32 cap);

#ifdef __cplusplus
}
#endif

#endif /* OC_PART_CORE_H */
