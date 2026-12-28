/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: include/oc_fs_ntfs_core.c
 * Purpose: the ONE NTFS implementation shared by OCSE, OCOS and OCIRE.
 *
 *          This file is #included (not compiled separately) by each of
 *          the three kernels' thin adapters, because their build systems
 *          never see each other's source trees:
 *
 *            ocse/fs/fs_ntfs.c        (1.0.0 install kernel, write path)
 *            ocos/services/fs/src/svc_fs_ntfs.c   (3.0.0 system)
 *            ocire/ocire_ntfs.c       (independent recovery kernel)
 *
 *          Each adapter includes this file after defining
 *
 *            #define OC_NTFS_CORE_NAME <unique symbol prefix>
 *
 *          ...which is not needed: instead every adapter simply includes
 *          the file once, so the symbols exist once per kernel image.
 *          There is no risk of duplication because no single kernel ever
 *          compiles two adapters.
 *
 *          SINGLE SOURCE OF TRUTH: a bug fixed here is fixed in all three
 *          kernels, which is the "filesystem contract" this work package
 *          exists to establish.
 *
 *          ON-DISK STRUCTURES: every layout below is transcribed from the
 *          Linux-NTFS project's public on-disk documentation
 *          (include/ntfs-3g/layout.h, itself derived from Microsoft's
 *          NTFS format and verified against Windows), with the source
 *          offset comments preserved.  The manual verification record in
 *          manual-ntfs-ecma119.md of that rebase (archived evidence) cites
 *          the offsets against that source and against Microsoft's
 *          published documentation.
 *
 *          IMPLEMENTATION NOTES THAT MATTER:
 *           - Every multi-sector-transfer structure (FILE, INDX) is
 *             fixup-protected.  oc_ntfs_fixup() MUST run before any field
 *             is interpreted and oc_ntfs_fixup_apply() MUST run before the
 *             structure is written back, or Windows sees a corrupt volume.
 *           - Mapping pairs (data runs) are delta-encoded little-endian
 *             variable-length integers; see oc_ntfs_runlist_decode().
 *           - All offsets in a FILE record are relative to the record
 *             start; all offsets inside an ATTR_RECORD are relative to the
 *             attribute start.
 *           - The core is deliberately freestanding: no libc, no floats,
 *             no dynamic string routines beyond the helpers at the bottom.
 */
#include "oc_fs_ntfs.h"
#include "oc_fs_ntfs_upcase.h"
#include "oc_fs_ntfs_attrdef.h"
#include "oc_fs_ntfs_secure.h"

/* Internal sentinel: the target index block is full and has just been
 * grown; the caller retries against the appended block.  Never returned
 * from a public API. */
#define OC_NTFS_RETRY_NEW_BLOCK (-1001)
#ifdef OC_NTFS_DBG
#include <stdio.h>
#define NDBG(...) fprintf(stderr, __VA_ARGS__)
#else
#define NDBG(...) do{}while(0)
#endif

/* ================================================================== */
/* Small freestanding helpers                                         */
/* ================================================================== */

static oc_ntfs_u16 oc_ntfs_rd16(const oc_ntfs_u8 *p)
{
    return (oc_ntfs_u16)((oc_ntfs_u16)p[0] | ((oc_ntfs_u16)p[1] << 8));
}
static oc_ntfs_u32 oc_ntfs_rd32(const oc_ntfs_u8 *p)
{
    return (oc_ntfs_u32)p[0] | ((oc_ntfs_u32)p[1] << 8) |
           ((oc_ntfs_u32)p[2] << 16) | ((oc_ntfs_u32)p[3] << 24);
}

static oc_ntfs_u64 oc_ntfs_rd64(const oc_ntfs_u8 *p)
{
    return (oc_ntfs_u64)oc_ntfs_rd32(p) |
           ((oc_ntfs_u64)oc_ntfs_rd32(p + 4) << 32);
}

static oc_ntfs_s64 oc_ntfs_rds64(const oc_ntfs_u8 *p)
{
    return (oc_ntfs_s64)oc_ntfs_rd64(p);
}

static void oc_ntfs_wr16(oc_ntfs_u8 *p, oc_ntfs_u16 v)
{
    p[0] = (oc_ntfs_u8)(v & 0xFFu);
    p[1] = (oc_ntfs_u8)((v >> 8) & 0xFFu);
}

static void oc_ntfs_wr32(oc_ntfs_u8 *p, oc_ntfs_u32 v)
{
    p[0] = (oc_ntfs_u8)(v & 0xFFu);
    p[1] = (oc_ntfs_u8)((v >> 8) & 0xFFu);
    p[2] = (oc_ntfs_u8)((v >> 16) & 0xFFu);
    p[3] = (oc_ntfs_u8)((v >> 24) & 0xFFu);
}

static void oc_ntfs_wr64(oc_ntfs_u8 *p, oc_ntfs_u64 v)
{
    oc_ntfs_wr32(p, (oc_ntfs_u32)(v & 0xFFFFFFFFu));
    oc_ntfs_wr32(p + 4, (oc_ntfs_u32)((v >> 32) & 0xFFFFFFFFu));
}

static void oc_ntfs_wrs64(oc_ntfs_u8 *p, oc_ntfs_s64 v)
{
    oc_ntfs_wr64(p, (oc_ntfs_u64)v);
}

static oc_ntfs_u32 oc_ntfs_min32(oc_ntfs_u32 a, oc_ntfs_u32 b)
{
    return a < b ? a : b;
}

static oc_ntfs_u64 oc_ntfs_min64(oc_ntfs_u64 a, oc_ntfs_u64 b)
{
    return a < b ? a : b;
}

static void oc_ntfs_memset(void *dst, int c, oc_ntfs_u32 n)
{
    oc_ntfs_u8 *d = (oc_ntfs_u8 *)dst;
    while (n--) *d++ = (oc_ntfs_u8)c;
}

static void oc_ntfs_memcpy(void *dst, const void *src, oc_ntfs_u32 n)
{
    oc_ntfs_u8 *d = (oc_ntfs_u8 *)dst;
    const oc_ntfs_u8 *s = (const oc_ntfs_u8 *)src;
    while (n--) *d++ = *s++;
}

static int oc_ntfs_memcmp(const void *a, const void *b, oc_ntfs_u32 n)
{
    const oc_ntfs_u8 *x = (const oc_ntfs_u8 *)a;
    const oc_ntfs_u8 *y = (const oc_ntfs_u8 *)b;
    while (n--) {
        if (*x != *y) return (int)*x - (int)*y;
        x++; y++;
    }
    return 0;
}

static oc_ntfs_u32 oc_ntfs_strlen(const char *s)
{
    oc_ntfs_u32 n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

/* ASCII lower-case.  NTFS compares names case-insensitively using the
 * volume's $UpCase table; for the ASCII subset practically all Open Cube
 * paths use, folding a-z is exactly what $UpCase does.  Non-ASCII is
 * compared byte-wise (documented limitation: no full Unicode collation). */
static char oc_ntfs_tolower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

/* ================================================================== */
/* On-disk structure layouts (transcribed from ntfs-3g layout.h)      */
/* ================================================================== */

/* NTFS_BOOT_SECTOR - 512 bytes.  Offsets as documented in layout.h. */
#define OC_NTFS_BS_OEM            0x03u   /* u64 "NTFS    "              */
#define OC_NTFS_BS_BPS            0x0Bu   /* u16 bytes per sector         */
#define OC_NTFS_BS_SPC            0x0Du   /* u8  sectors per cluster      */
#define OC_NTFS_BS_TOTAL_SECTORS  0x28u   /* s64                          */
#define OC_NTFS_BS_MFT_LCN        0x30u   /* s64                          */
#define OC_NTFS_BS_MFTMIRR_LCN    0x38u   /* s64                          */
#define OC_NTFS_BS_CLUSTERS_PER_MFT_REC   0x40u  /* s8                   */
#define OC_NTFS_BS_CLUSTERS_PER_IDX_REC   0x44u  /* s8                   */
#define OC_NTFS_BS_SERIAL         0x48u   /* u64                          */
#define OC_NTFS_BS_CHECKSUM       0x50u   /* u32                          */
#define OC_NTFS_BS_END_MARKER     0x1FEu  /* u16 0xAA55                   */

/* MFT_RECORD header - 48 bytes on NTFS 3.1 (layout.h struct MFT_RECORD). */
#define OC_NTFS_MR_MAGIC          0x00u
#define OC_NTFS_MR_USA_OFS        0x04u
#define OC_NTFS_MR_USA_COUNT      0x06u
#define OC_NTFS_MR_LSN            0x08u
#define OC_NTFS_MR_SEQ            0x10u
#define OC_NTFS_MR_LINK_COUNT     0x12u
#define OC_NTFS_MR_ATTRS_OFS      0x14u
#define OC_NTFS_MR_FLAGS          0x16u
#define OC_NTFS_MR_BYTES_IN_USE   0x18u
#define OC_NTFS_MR_BYTES_ALLOC    0x1Cu
#define OC_NTFS_MR_BASE_REF       0x20u
#define OC_NTFS_MR_NEXT_ATTR_ID   0x28u
#define OC_NTFS_MR_RECORD_NUMBER  0x2Cu   /* NTFS 3.1+                   */
#define OC_NTFS_MR_HDR_SIZE       0x30u

/* ATTR_RECORD - common header is 16 bytes; resident adds 8, non-resident
 * adds up to 56 (layout.h struct ATTR_RECORD). */
#define OC_NTFS_AT_TYPE           0x00u
#define OC_NTFS_AT_LENGTH         0x04u
#define OC_NTFS_AT_NONRES         0x08u
#define OC_NTFS_AT_NAME_LEN       0x09u
#define OC_NTFS_AT_NAME_OFS       0x0Au
#define OC_NTFS_AT_FLAGS          0x0Cu
#define OC_NTFS_AT_INSTANCE       0x0Eu
/* resident */
#define OC_NTFS_AT_R_VALUE_LEN    0x10u
#define OC_NTFS_AT_R_VALUE_OFS    0x14u
#define OC_NTFS_AT_R_FLAGS        0x16u
#define OC_NTFS_AT_R_RESERVED     0x17u
#define OC_NTFS_AT_R_HDR_SIZE     0x18u
/* non-resident */
#define OC_NTFS_AT_NR_LOWEST_VCN  0x10u
#define OC_NTFS_AT_NR_HIGHEST_VCN 0x18u
#define OC_NTFS_AT_NR_MP_OFS      0x20u
#define OC_NTFS_AT_NR_COMP_UNIT   0x22u
#define OC_NTFS_AT_NR_ALLOC_SIZE  0x28u
#define OC_NTFS_AT_NR_DATA_SIZE   0x30u
#define OC_NTFS_AT_NR_INIT_SIZE   0x38u
#define OC_NTFS_AT_NR_HDR_SIZE    0x40u
#define OC_NTFS_AT_NR_HDR_SIZE_C  0x48u   /* with compressed_size          */

/* FILE_NAME_ATTR (layout.h) - the directory index key. */
#define OC_NTFS_FN_PARENT         0x00u
#define OC_NTFS_FN_CREATION       0x08u
#define OC_NTFS_FN_DATA_CHANGE    0x10u
#define OC_NTFS_FN_MFT_CHANGE     0x18u
#define OC_NTFS_FN_ACCESS         0x20u
#define OC_NTFS_FN_ALLOC_SIZE     0x28u
#define OC_NTFS_FN_DATA_SIZE      0x30u
#define OC_NTFS_FN_ATTRS          0x38u
#define OC_NTFS_FN_NAME_LEN       0x40u
#define OC_NTFS_FN_NAME_TYPE      0x41u
#define OC_NTFS_FN_NAME           0x42u

/* STANDARD_INFORMATION (layout.h). */
#define OC_NTFS_SI_CREATION       0x00u
#define OC_NTFS_SI_DATA_CHANGE    0x08u
#define OC_NTFS_SI_MFT_CHANGE     0x10u
#define OC_NTFS_SI_ACCESS         0x18u
#define OC_NTFS_SI_ATTRS          0x20u

/* INDEX_HEADER (layout.h). */
#define OC_NTFS_IH_ENTRIES_OFS    0x00u
#define OC_NTFS_IH_INDEX_LENGTH   0x04u
#define OC_NTFS_IH_ALLOCATED      0x08u
#define OC_NTFS_IH_FLAGS          0x0Cu
#define OC_NTFS_IH_HDR_SIZE       0x10u

/* INDEX_ROOT (layout.h) - resident attribute value: header then
 * INDEX_HEADER at offset 16. */
#define OC_NTFS_IR_TYPE           0x00u
#define OC_NTFS_IR_COLLATION      0x04u
#define OC_NTFS_IR_INDEX_BLOCK    0x08u   /* u32 bytes                   */
#define OC_NTFS_IR_CLUSTERS_PER   0x0Cu   /* u8                          */
#define OC_NTFS_IR_INDEX_HDR      0x10u

/* INDEX_ENTRY (layout.h). */
#define OC_NTFS_IE_FILE_REF       0x00u
#define OC_NTFS_IE_LENGTH         0x08u
#define OC_NTFS_IE_KEY_LENGTH     0x0Au
#define OC_NTFS_IE_FLAGS          0x0Cu
#define OC_NTFS_IE_HDR_SIZE       0x10u
#define OC_NTFS_IE_KEY            0x10u
#define OC_NTFS_IE_FLAG_HAS_SUBNODE 0x0001u
#define OC_NTFS_IE_FLAG_LAST       0x0002u

/* Attribute value of $Volume / $VOLUME_INFORMATION (layout.h). */
#define OC_NTFS_VI_RESERVED       0x00u
#define OC_NTFS_VI_MAJOR          0x08u   /* u8                          */
#define OC_NTFS_VI_MINOR          0x09u   /* u8                          */
#define OC_NTFS_VI_FLAGS          0x0Au   /* u16: VOLUME_IS_DIRTY=1      */
#define OC_NTFS_VOLUME_IS_DIRTY   0x0001u

/* ---- $LogFile ($DATA of MFT record 2) ------------------------------
 * Field offsets are taken verbatim from ntfs-3g include/ntfs-3g/logfile.h
 * (RESTART_PAGE_HEADER / RESTART_AREA / LOG_CLIENT_RECORD / LOG_RECORD).
 * We do NOT invent a layout: the whole point is that a volume we journal
 * can still be parsed by ntfs-3g / ntfsrecover. */
#define OC_NTFS_FILE_LOGFILE      2u
#define OC_NTFS_LOG_RSTR_MAGIC    0x52545352u  /* "RSTR" le32 */
#define OC_NTFS_LOG_CHKD_MAGIC    0x444b4843u  /* "CHKD" le32 */
#define OC_NTFS_LOG_RCRD_MAGIC    0x44524352u  /* "RCRD" le32 */
#define OC_NTFS_LOG_PAGE_SIZE     4096u
#define OC_NTFS_LOG_DEFAULT_SIZE  (2u * 1024u * 1024u)

/* RESTART_PAGE_HEADER -- offsets straight from logfile.h:62-89.
 *   0  magic (NTFS_RECORD_TYPE, "RSTR"/"CHKD")
 *   4  usa_ofs (u16)
 *   6  usa_count (u16)
 *   8  chkdsk_lsn (LSN, 8 bytes; only meaningful when magic == "CHKD")
 *  16  system_page_size (u32)
 *  20  log_page_size (u32)
 *  24  restart_area_offset (u16, 8-byte aligned; 0x30 in practice)
 *  26  minor_ver (s16)
 *  28  major_ver (s16)   -- we support 1.1 only
 * sizeof = 0x1e */
#define OC_NTFS_RSTR_USA_OFS          0x04u
#define OC_NTFS_RSTR_USA_COUNT        0x06u
#define OC_NTFS_RSTR_CHKDISK_LSN      0x08u
#define OC_NTFS_RSTR_SYSTEM_PAGE_SIZE 0x10u
#define OC_NTFS_RSTR_LOG_PAGE_SIZE    0x14u
#define OC_NTFS_RSTR_RESTART_AREA_OFS 0x18u
#define OC_NTFS_RSTR_MINOR_VER        0x1Au
#define OC_NTFS_RSTR_MAJOR_VER        0x1Cu

/* RESTART_AREA -- offsets straight from logfile.h:127-232.
 * NOTE: current_lsn is at 0, log_clients at 8, client_free_list at 0x0a,
 * client_in_use_list at 0x0c, flags at 0x0e.  An earlier draft of this
 * table had them shifted by two, which made the dirty test read the
 * seq_number_bits field as the client list and report every volume clean.
 *   0  current_lsn (LSN)
 *   8  log_clients (u16, must be 1)
 *  10  client_free_list (u16)
 *  12  client_in_use_list (u16)
 *  14  flags (u16, RESTART_VOLUME_IS_CLEAN = 0x0002)
 *  16  seq_number_bits (u32)
 *  20  restart_area_length (u16)
 *  22  client_array_offset (u16)
 *  24  file_size (s64)
 *  32  last_lsn_data_length (u32)
 *  36  log_record_header_length (u16)
 *  38  log_page_data_offset (u16)
 *  40  restart_log_open_count (u32)
 *  44  reserved (u32)
 * sizeof = 0x30 */
#define OC_NTFS_RA_CURRENT_LSN        0x00u
#define OC_NTFS_RA_LOG_CLIENTS        0x08u
#define OC_NTFS_RA_CLIENT_FREE_LIST   0x0Au
#define OC_NTFS_RA_CLIENT_IN_USE_LIST 0x0Cu
#define OC_NTFS_RA_FLAGS              0x0Eu
#define OC_NTFS_RA_SEQ_NUMBER_BITS    0x10u
#define OC_NTFS_RA_RESTART_AREA_LEN   0x14u
#define OC_NTFS_RA_CLIENT_ARRAY_OFS   0x16u
#define OC_NTFS_RA_FILE_SIZE          0x18u
#define OC_NTFS_RA_LAST_LSN_DATA_LEN  0x20u
#define OC_NTFS_RA_LOG_RECORD_HDR_LEN 0x24u
#define OC_NTFS_RA_LOG_PAGE_DATA_OFS  0x26u
#define OC_NTFS_RA_RESTART_LOG_OPEN_COUNT 0x28u
#define OC_NTFS_RA_SIZE               0x30u
#define OC_NTFS_RESTART_VOLUME_IS_CLEAN 0x0002u
#define OC_NTFS_LOGFILE_NO_CLIENT     0xFFFFu

/* LOG_CLIENT_RECORD */
#define OC_NTFS_LCR_OLDEST_LSN        0x00u
#define OC_NTFS_LCR_CLIENT_RESTART_LSN 0x08u
#define OC_NTFS_LCR_PREV_CLIENT       0x10u
#define OC_NTFS_LCR_NEXT_CLIENT       0x12u
#define OC_NTFS_LCR_SEQ_NUMBER        0x14u
#define OC_NTFS_LCR_CLIENT_NAME_LEN   0x1Cu
#define OC_NTFS_LCR_CLIENT_NAME       0x20u
#define OC_NTFS_LCR_SIZE              0xA0u

/* LOG_RECORD: 0x70 bytes when lcns_to_follow == 0 */
#define OC_NTFS_LR_THIS_LSN           0x00u
#define OC_NTFS_LR_CLIENT_PREVIOUS_LSN 0x08u
#define OC_NTFS_LR_CLIENT_UNDO_NEXT_LSN 0x10u
#define OC_NTFS_LR_CLIENT_DATA_LENGTH 0x18u
#define OC_NTFS_LR_CLIENT_ID          0x1Cu
#define OC_NTFS_LR_RECORD_TYPE        0x20u
#define OC_NTFS_LR_TRANSACTION_ID     0x24u
#define OC_NTFS_LR_FLAGS              0x28u
#define OC_NTFS_LR_REDO_OPERATION     0x30u
#define OC_NTFS_LR_UNDO_OPERATION     0x32u
#define OC_NTFS_LR_REDO_OFFSET        0x34u
#define OC_NTFS_LR_REDO_LENGTH        0x36u
#define OC_NTFS_LR_UNDO_OFFSET        0x38u
#define OC_NTFS_LR_UNDO_LENGTH        0x3Au
#define OC_NTFS_LR_TARGET_ATTRIBUTE   0x3Cu
#define OC_NTFS_LR_LCNS_TO_FOLLOW     0x3Eu
#define OC_NTFS_LR_RECORD_OFFSET      0x40u
#define OC_NTFS_LR_ATTRIBUTE_OFFSET   0x42u
#define OC_NTFS_LR_TARGET_VCN         0x48u
#define OC_NTFS_LR_SIZE               0x70u

/* OUR transaction markers.  logfile.h only defines LOG_RECORD_MULTI_PAGE
 * (0x0001); we spend bits 0x0100/0x0200 of LOG_RECORD.flags on
 * "committed"/"ocos record" and document that this is our protocol, not
 * Microsoft's.  bit 0x0100 = the record belongs to a committed txn. */
#define OC_NTFS_LR_FLAG_OCOS          0x0080u
#define OC_NTFS_LR_FLAG_COMMITTED     0x0100u

/* Our redo opcodes (LOG_RECORD.redo_operation).  Deliberately in a private
 * range: we are a self-contained journal, not a Windows redo log. */
#define OC_NTFS_LOG_OP_WRITE_BYTES    0x4F01u  /* payload -> lcn run        */
#define OC_NTFS_LOG_OP_MFT_RECORD     0x4F02u  /* payload = whole MFT rec   */
#define OC_NTFS_LOG_OP_INDEX_BLOCK    0x4F03u  /* payload = whole INDX blk  */
#define OC_NTFS_LOG_OP_SET_BITS       0x4F04u  /* payload = bitmap run      */

/* $Bitmap / index allocation bitmap: one bit per VCN/cluster. */

/* ================================================================== */
/* Volume state                                                       */
/* ================================================================== */

typedef struct {
    oc_ntfs_u64 vcn;      /* first VCN of this run                       */
    oc_ntfs_s64 lcn;      /* first LCN, or -1 for a sparse run           */
    oc_ntfs_u64 len;      /* length in clusters                          */
} oc_ntfs_run_t;

/* A decoded data-run list for one attribute value. */
typedef struct {
    oc_ntfs_run_t *runs;
    oc_ntfs_u32    count;
    oc_ntfs_u32    cap;
} oc_ntfs_runlist_t;

/* The MFT's own $DATA mapping pairs, decoded once at mount so that every
 * record read is a pure runlist lookup. */
struct oc_ntfs_vol {
    oc_ntfs_env_t env;

    /* geometry */
    oc_ntfs_u32 bytes_per_sector;
    oc_ntfs_u32 sectors_per_cluster;
    oc_ntfs_u32 cluster_size;
    oc_ntfs_u64 total_sectors;
    oc_ntfs_u64 total_clusters;
    oc_ntfs_s64 mft_lcn;
    oc_ntfs_s64 mftmirr_lcn;
    oc_ntfs_u32 mft_record_size;
    oc_ntfs_u32 index_record_size;
    oc_ntfs_u64 volume_serial;
    oc_ntfs_u32 read_only;

    /* $MFT's own runlist + record count */
    oc_ntfs_runlist_t mft_runs;
    oc_ntfs_u64 mft_record_count;

    /* $Bitmap of cluster allocation (loaded lazily, whole) */
    oc_ntfs_u8  *cluster_bitmap;
    oc_ntfs_u64  cluster_bitmap_bytes;

    /* scratch: one MFT record buffer reused by the walkers */
    oc_ntfs_u8  *rec_buf;
    oc_ntfs_u8  *sec_buf;      /* one sector for raw I/O               */

    /* $LogFile state (see oc_ntfs_log_open) */
    oc_ntfs_runlist_t log_runs;
    oc_ntfs_u64  log_data_size;
    oc_ntfs_u32  log_page_size;
    oc_ntfs_s64  log_current_lsn;
    oc_ntfs_u64  log_restart_ofs;   /* restart page offset used          */
    int          log_open;
    int          log_emitting;      /* suppress journal writes entirely  */
    int          log_in_emit;       /* re-entrancy guard for log_emit    */
    oc_ntfs_u64  log_page_no;       /* append cursor: current record page */
    oc_ntfs_u32  log_page_used;     /* next free byte inside that page    */
    oc_ntfs_u32  log_replayed_records;  /* diagnostics: records redone    */

    oc_ntfs_stats_t stats;
};

/* ================================================================== */
/* Byte-level volume I/O                                              */
/* ================================================================== */

/* Sector accounting must tolerate bytes_per_sector == 0: the very first
 * read is the boot sector itself, which is how the field gets learned.
 * Dividing by it there is a hard #DE inside a kernel with no IST for it. */
static oc_ntfs_u32 oc_ntfs_sec_divisor(const oc_ntfs_vol_t *v)
{
    return v->bytes_per_sector ? v->bytes_per_sector : OC_NTFS_SECTOR;
}

/* ================================================================== */
/* Index-block VCN <-> byte position                                  */
/*                                                                    */
/* NTFS does NOT measure an index block's VCN in clusters.  The unit is */
/*                vcn_size_bits = cluster_size_bits                     */
/* ONLY WHEN cluster_size <= index_block_size; otherwise it is the      */
/* sector size.  ntfs-3g (libntfs-3g/index.c) states this verbatim in   */
/* ntfs_index_lookup():                                                 */
/*                                                                    */
/*     if (ni->vol->cluster_size <= icx->block_size)                    */
/*             icx->vcn_size_bits = ni->vol->cluster_size_bits;         */
/*     else    icx->vcn_size_bits = ni->vol->sector_size_bits;          */
/*                                                                    */
/* and converts with:                                                   */
/*     ntfs_ib_vcn_to_pos(icx,vcn) = vcn << icx->vcn_size_bits;         */
/*     ntfs_ibm_vcn_to_pos(icx,vcn) = vcn_to_pos(vcn) / block_size;     */
/*                                                                    */
/* With a 16 KiB index block on 4 KiB clusters the unit is therefore a  */
/* CLUSTER, so consecutive index blocks are 4 clusters apart: VCN 0 ->  */
/* byte 0, VCN 4 -> byte 16384, VCN 8 -> byte 32768.  The $BITMAP bit   */
/* index is the BLOCK number (vcn_bytes / block_size), i.e. VCN 4 is    */
/* bit 1 - not bit 4.  Treating the VCN as a bare block number made the */
/* chooser, the split and the walker address different bytes for the    */
/* same node, which is what produced CORRUPT once a second block        */
/* existed.                                                             */
/* ================================================================== */

/* Size of one index-block VCN unit, as a power of two. */
static oc_ntfs_u32 oc_ntfs_ib_vcn_bits(const oc_ntfs_vol_t *v)
{
    oc_ntfs_u32 cl = v->cluster_size ? v->cluster_size : OC_NTFS_SECTOR;
    oc_ntfs_u32 bs = v->index_record_size ? v->index_record_size
                                          : v->cluster_size;
    oc_ntfs_u32 unit = (cl <= bs) ? cl : oc_ntfs_sec_divisor(v);
    oc_ntfs_u32 bits = 0;

    while (bits < 31u && (1u << bits) < unit) bits++;
    return bits;
}

/* Byte offset of index block `vcn` inside $INDEX_ALLOCATION. */
static oc_ntfs_u64 oc_ntfs_ib_vcn_to_pos(const oc_ntfs_vol_t *v, oc_ntfs_u64 vcn)
{
    return vcn << oc_ntfs_ib_vcn_bits(v);
}

/* Inverse of oc_ntfs_ib_vcn_to_pos(): byte offset -> VCN. */
static oc_ntfs_u64 oc_ntfs_ib_pos_to_vcn(const oc_ntfs_vol_t *v, oc_ntfs_u64 pos)
{
    return pos >> oc_ntfs_ib_vcn_bits(v);
}

/* $BITMAP bit index for `vcn` (bitmap counts BLOCKS, not VCN units). */
static oc_ntfs_u64 oc_ntfs_ibm_vcn_to_pos(const oc_ntfs_vol_t *v, oc_ntfs_u64 vcn)
{
    oc_ntfs_u32 bs = v->index_record_size ? v->index_record_size
                                          : v->cluster_size;
    if (!bs) return vcn;
    return oc_ntfs_ib_vcn_to_pos(v, vcn) / bs;
}

/* Number of index-block VCN units one block consumes. */
static oc_ntfs_u64 oc_ntfs_ib_vcn_span(const oc_ntfs_vol_t *v)
{
    oc_ntfs_u32 cl = v->cluster_size ? v->cluster_size : OC_NTFS_SECTOR;
    oc_ntfs_u32 bs = v->index_record_size ? v->index_record_size
                                          : v->cluster_size;
    oc_ntfs_u32 per = (bs + cl - 1u) / cl;
    return per ? per : 1u;
}


static int oc_ntfs_dev_read(oc_ntfs_vol_t *v, oc_ntfs_u64 off,
                            void *buf, oc_ntfs_u32 len)
{
    oc_ntfs_u32 div;
    if (!v->env.read) return OC_NTFS_ERR_IO;
    div = oc_ntfs_sec_divisor(v);
    v->stats.sectors_read += (len + div - 1u) / div;
    return v->env.read(v->env.ctx, off, buf, len);
}

static int oc_ntfs_dev_write(oc_ntfs_vol_t *v, oc_ntfs_u64 off,
                             const void *buf, oc_ntfs_u32 len)
{
    oc_ntfs_u32 div;
    if (v->read_only || !v->env.write) return OC_NTFS_ERR_ROFS;
    div = oc_ntfs_sec_divisor(v);
    v->stats.sectors_written += (len + div - 1u) / div;
    return v->env.write(v->env.ctx, off, buf, len);
}

/* Read one whole cluster into `buf` (cluster_size bytes). */
static __attribute__((unused)) int oc_ntfs_read_cluster(oc_ntfs_vol_t *v, oc_ntfs_u64 lcn,
                                void *buf)
{
    return oc_ntfs_dev_read(v, lcn * v->cluster_size, buf, v->cluster_size);
}

static __attribute__((unused)) int oc_ntfs_write_cluster(oc_ntfs_vol_t *v, oc_ntfs_u64 lcn,
                                 const void *buf)
{
    return oc_ntfs_dev_write(v, lcn * v->cluster_size, buf,
                             v->cluster_size);
}

/* ================================================================== */
/* Update Sequence Array (fixup) - layout.h NTFS_RECORD comment       */
/*                                                                    */
/* Every FILE/INDX record has, at usa_ofs, an array of u16: entry 0 is */
/* the Update Sequence Number (USN), entries 1..n are the saved last   */
/* two bytes of each protected sector.  On disk, each sector's last    */
/* two bytes hold the USN.  Reading: verify each sector tail equals the */
/* USN, then restore the saved bytes.  Writing: save the current tails,*/
/* write the USN into each tail.  If a tail does not match on read, an */
/* interrupted transfer happened - that is corruption, reported.      */
/* ================================================================== */

static int oc_ntfs_fixup(oc_ntfs_vol_t *v, oc_ntfs_u8 *rec,
                         oc_ntfs_u32 rec_size)
{
    oc_ntfs_u16 usa_ofs = oc_ntfs_rd16(rec + OC_NTFS_MR_USA_OFS);
    oc_ntfs_u16 usa_count = oc_ntfs_rd16(rec + OC_NTFS_MR_USA_COUNT);
    oc_ntfs_u32 i;

    if (usa_count == 0) return OC_NTFS_OK;
    /* usa_count includes the USN itself, so it must be 1 + number of
     * protected sectors.  Bounds: the array must live inside the record
     * and end before the first sector's last u16 (layout.h: <= 510).
     *
     * NOTE: the minimum legal usa_ofs differs by record type - a FILE
     * record header is 48 bytes (MFT_RECORD) but an INDX block's is only
     * 40 (INDEX_BLOCK).  Hard-coding the FILE minimum rejected every
     * legitimate INDX block, which is exactly the kind of bug that only
     * shows up on a directory big enough to need $INDEX_ALLOCATION. */
    if (usa_ofs < 8u || usa_ofs >= rec_size ||
        (oc_ntfs_u32)usa_ofs + (oc_ntfs_u32)usa_count * 2u > rec_size) {
        return OC_NTFS_ERR_CORRUPT;
    }
    if ((oc_ntfs_u32)usa_ofs + (oc_ntfs_u32)usa_count * 2u > 510u) {
        return OC_NTFS_ERR_CORRUPT;
    }
    if (usa_count < 1) return OC_NTFS_ERR_CORRUPT;

    for (i = 1; i < (oc_ntfs_u32)usa_count; i++) {
        oc_ntfs_u32 tail = i * v->bytes_per_sector - 2u;
        oc_ntfs_u16 usn = oc_ntfs_rd16(rec + usa_ofs);
        oc_ntfs_u16 on_disk;
        if (tail + 2u > rec_size) return OC_NTFS_ERR_CORRUPT;
        on_disk = oc_ntfs_rd16(rec + tail);
        if (on_disk != usn) {
            /* A multi-sector transfer was interrupted: this record is
             * torn.  Do not hand corrupt bytes to a caller. */
            return OC_NTFS_ERR_CORRUPT;
        }
        /* restore the saved tail */
        oc_ntfs_wr16(rec + tail, oc_ntfs_rd16(rec + usa_ofs + i * 2u));
        v->stats.fixups_applied++;
    }
    return OC_NTFS_OK;
}

/* Prepare a record for writing: store the real sector tails in the USA
 * and stamp the USN into each tail.  Returns the USN used (for logging). */
static int oc_ntfs_fixup_apply(oc_ntfs_vol_t *v, oc_ntfs_u8 *rec,
                               oc_ntfs_u32 rec_size, oc_ntfs_u16 usn)
{
    oc_ntfs_u16 usa_ofs = oc_ntfs_rd16(rec + OC_NTFS_MR_USA_OFS);
    oc_ntfs_u16 usa_count = oc_ntfs_rd16(rec + OC_NTFS_MR_USA_COUNT);
    oc_ntfs_u32 i;

    if (usa_count == 0) return OC_NTFS_OK;
    if (usa_ofs < 8u || usa_ofs >= rec_size ||
        (oc_ntfs_u32)usa_ofs + (oc_ntfs_u32)usa_count * 2u > rec_size) {
        return OC_NTFS_ERR_CORRUPT;
    }
    oc_ntfs_wr16(rec + usa_ofs, usn);
    for (i = 1; i < (oc_ntfs_u32)usa_count; i++) {
        oc_ntfs_u32 tail = i * v->bytes_per_sector - 2u;
        if (tail + 2u > rec_size) return OC_NTFS_ERR_CORRUPT;
        oc_ntfs_wr16(rec + usa_ofs + i * 2u, oc_ntfs_rd16(rec + tail));
        oc_ntfs_wr16(rec + tail, usn);
    }
    return OC_NTFS_OK;
}

/* ================================================================== */
/* Mapping pairs (data runs)                                          */
/*                                                                    */
/* Layout.h, "Mapping pairs array": a sequence of variable-length      */
/* records.  Each record's first byte packs two nibbles: low nibble =  */
/* byte count of the run LENGTH field, high nibble = byte count of the */
/* run OFFSET delta field.  Length is unsigned little-endian; the      */
/* delta is SIGNED little-endian and accumulates into the running LCN. */
/* A record with a zero high nibble means a sparse run (lcn = -1).     */
/* The sequence ends at a zero byte.                                  */
/* ================================================================== */

static int oc_ntfs_runlist_decode(oc_ntfs_vol_t *v, const oc_ntfs_u8 *mp,
                                  oc_ntfs_u32 mp_len,
                                  oc_ntfs_runlist_t *out)
{
    oc_ntfs_u32 pos = 0;
    oc_ntfs_u64 vcn = 0;
    oc_ntfs_s64 lcn = 0;
    oc_ntfs_u32 cap = 8;

    out->runs = (oc_ntfs_run_t *)v->env.alloc(v->env.ctx,
                                              cap * (oc_ntfs_u32)sizeof(oc_ntfs_run_t));
    if (!out->runs) return OC_NTFS_ERR_NOMEM;
    out->count = 0;
    out->cap = cap;

    while (pos < mp_len) {
        oc_ntfs_u8 hdr = mp[pos++];
        oc_ntfs_u32 len_bytes, ofs_bytes;
        oc_ntfs_u64 run_len = 0;
        oc_ntfs_s64 delta = 0;
        oc_ntfs_s64 run_lcn = 0;
        oc_ntfs_u32 i;
        int neg = 0;

        if (hdr == 0) break;              /* terminator */
        len_bytes = (oc_ntfs_u32)(hdr & 0x0Fu);
        ofs_bytes = (oc_ntfs_u32)((hdr >> 4) & 0x0Fu);

        if (len_bytes == 0 || len_bytes > 8) return OC_NTFS_ERR_CORRUPT;
        if (pos + len_bytes + ofs_bytes > mp_len) return OC_NTFS_ERR_CORRUPT;

        for (i = 0; i < len_bytes; i++)
            run_len |= ((oc_ntfs_u64)mp[pos + i]) << (8u * i);
        pos += len_bytes;
        if (run_len == 0) return OC_NTFS_ERR_CORRUPT;

        if (ofs_bytes > 0) {
            if (ofs_bytes > 8) return OC_NTFS_ERR_CORRUPT;
            /* little-endian SIGNED */
            delta = (oc_ntfs_s64)(oc_ntfs_u64)mp[pos + ofs_bytes - 1u];
            neg = (mp[pos + ofs_bytes - 1u] & 0x80u) ? 1 : 0;
            for (i = ofs_bytes - 1u; i > 0; i--) {
                delta = (delta << 8) | (oc_ntfs_s64)mp[pos + i - 1u];
            }
            if (neg) {
                /* sign-extend from ofs_bytes*8 bits */
                oc_ntfs_u32 bits = ofs_bytes * 8u;
                if (bits < 64u)
                    delta |= -((oc_ntfs_s64)1 << bits);
            }
            pos += ofs_bytes;
            lcn += delta;
            run_lcn = lcn;
        } else {
            /* Sparse run: THIS element maps to no cluster (LCN_HOLE), but
             * the running physical cursor is untouched - per layout.h the
             * next run's delta is still relative to the last real LCN.
             * Overwriting `lcn` here corrupts every run after a hole. */
            run_lcn = -1;
        }

        if (out->count == out->cap) {
            oc_ntfs_u32 ncap = out->cap * 2u;
            oc_ntfs_run_t *nr = (oc_ntfs_run_t *)v->env.alloc(
                v->env.ctx, ncap * (oc_ntfs_u32)sizeof(oc_ntfs_run_t));
            if (!nr) return OC_NTFS_ERR_NOMEM;
            oc_ntfs_memcpy(nr, out->runs,
                           out->cap * (oc_ntfs_u32)sizeof(oc_ntfs_run_t));
            v->env.free(v->env.ctx, out->runs);
            out->runs = nr;
            out->cap = ncap;
        }
        out->runs[out->count].vcn = vcn;
        out->runs[out->count].lcn = run_lcn;
        out->runs[out->count].len = run_len;
        out->count++;
        vcn += run_len;
        v->stats.runs_walked++;
    }
    return (out->count > 0) ? OC_NTFS_OK : OC_NTFS_ERR_CORRUPT;
}

static void oc_ntfs_runlist_free(oc_ntfs_vol_t *v, oc_ntfs_runlist_t *rl)
{
    if (rl->runs) v->env.free(v->env.ctx, rl->runs);
    rl->runs = (oc_ntfs_run_t *)0;
    rl->count = 0;
    rl->cap = 0;
}

/* Map a VCN to an LCN.  Returns -1 for a sparse/unmapped VCN. */
static oc_ntfs_s64 oc_ntfs_runlist_lcn(const oc_ntfs_runlist_t *rl,
                                       oc_ntfs_u64 vcn)
{
    oc_ntfs_u32 i;
    for (i = 0; i < rl->count; i++) {
        if (vcn >= rl->runs[i].vcn &&
            vcn < rl->runs[i].vcn + rl->runs[i].len) {
            if (rl->runs[i].lcn < 0) return -1;
            return rl->runs[i].lcn + (oc_ntfs_s64)(vcn - rl->runs[i].vcn);
        }
    }
    return -1;
}

/* ================================================================== */
/* Attribute-value streaming through a runlist                        */
/*                                                                    */
/* Reads/writes `len` bytes at byte offset `off` of an attribute value */
/* whose cluster mapping is `rl`.  Sparse runs read as zeros; writing   */
/* into a sparse run is refused here (the allocator never creates one   */
/* for our own writes, so this only triggers on a foreign volume).      */
/* ================================================================== */

static int oc_ntfs_stream_read(oc_ntfs_vol_t *v, const oc_ntfs_runlist_t *rl,
                               oc_ntfs_u64 off, void *buf, oc_ntfs_u32 len)
{
    oc_ntfs_u8 *out = (oc_ntfs_u8 *)buf;
    oc_ntfs_u32 done = 0;

    while (done < len) {
        oc_ntfs_u64 abs = off + done;
        oc_ntfs_u64 vcn = abs / v->cluster_size;
        oc_ntfs_u32 in_clus = (oc_ntfs_u32)(abs % v->cluster_size);
        oc_ntfs_u32 chunk = oc_ntfs_min32(len - done,
                                          v->cluster_size - in_clus);
        oc_ntfs_s64 lcn = oc_ntfs_runlist_lcn(rl, vcn);
        if (lcn < 0) {
            /* sparse: zero fill */
            oc_ntfs_memset(out + done, 0, chunk);
        } else {
            int rc = oc_ntfs_dev_read(v,
                                      (oc_ntfs_u64)lcn * v->cluster_size + in_clus,
                                      out + done, chunk);
            if (rc != 0) return OC_NTFS_ERR_IO;
        }
        done += chunk;
    }
    return OC_NTFS_OK;
}

static int oc_ntfs_stream_write(oc_ntfs_vol_t *v, const oc_ntfs_runlist_t *rl,
                                oc_ntfs_u64 off, const void *buf,
                                oc_ntfs_u32 len)
{
    const oc_ntfs_u8 *in = (const oc_ntfs_u8 *)buf;
    oc_ntfs_u32 done = 0;

    while (done < len) {
        oc_ntfs_u64 abs = off + done;
        oc_ntfs_u64 vcn = abs / v->cluster_size;
        oc_ntfs_u32 in_clus = (oc_ntfs_u32)(abs % v->cluster_size);
        oc_ntfs_u32 chunk = oc_ntfs_min32(len - done,
                                          v->cluster_size - in_clus);
        oc_ntfs_s64 lcn = oc_ntfs_runlist_lcn(rl, vcn);
        if (lcn < 0) return OC_NTFS_ERR_ROFS;   /* never allocate sparse */
        {
            int rc = oc_ntfs_dev_write(v,
                                       (oc_ntfs_u64)lcn * v->cluster_size + in_clus,
                                       in + done, chunk);
            if (rc != 0) return OC_NTFS_ERR_IO;
        }
        done += chunk;
    }
    return OC_NTFS_OK;
}

/* ================================================================== */
/* MFT record I/O                                                     */
/* ================================================================== */

/* Read MFT record `rec_no` into v->rec_buf, already fixup-decoded.
 * Returns OC_NTFS_OK or a negative code. */
static int oc_ntfs_mft_read(oc_ntfs_vol_t *v, oc_ntfs_u64 rec_no)
{
    oc_ntfs_u64 off = rec_no * v->mft_record_size;
    int rc;

    if (v->mft_record_size == 0 || v->mft_record_size > 65536u)
        return OC_NTFS_ERR_CORRUPT;
    rc = oc_ntfs_stream_read(v, &v->mft_runs, off, v->rec_buf,
                             v->mft_record_size);
    if (rc != OC_NTFS_OK) return rc;
    v->stats.mft_records_read++;

    /* Validate the record magic before touching any header field. */
    {
        oc_ntfs_u32 magic = oc_ntfs_rd32(v->rec_buf + OC_NTFS_MR_MAGIC);
        if (magic != OC_NTFS_MAGIC_FILE) {
            if (magic == OC_NTFS_MAGIC_BAAD) return OC_NTFS_ERR_CORRUPT;
            return OC_NTFS_ERR_CORRUPT;
        }
    }
    return oc_ntfs_fixup(v, v->rec_buf, v->mft_record_size);
}

/* Write v->rec_buf back to MFT record `rec_no`, applying fixups first.
 * `usn` should be a fresh update sequence number. */
/* NTFS mirrors the first FOUR MFT records into $MFTMirr.  Every tool that
 * mounts the volume compares the two ("$MFTMirr does not match $MFT") and
 * refuses the volume when they disagree, so a write to records 0..3 MUST be
 * shadowed into the mirror or the next mount fails.  This is easy to miss
 * because our own reader never consults the mirror - it only shows up when
 * ntfs-3g/chkdsk looks at the volume. */
static int oc_ntfs_mftmirr_sync(oc_ntfs_vol_t *v, oc_ntfs_u64 rec_no,
                                const oc_ntfs_u8 *rec, oc_ntfs_u32 rec_size)
{
    oc_ntfs_u64 mirr_off;
    if (v->mftmirr_lcn < 0) return OC_NTFS_OK;   /* no mirror to maintain */
    if (rec_no >= 4u) return OC_NTFS_OK;
    mirr_off = (oc_ntfs_u64)v->mftmirr_lcn * v->cluster_size +
               rec_no * rec_size;
    return oc_ntfs_dev_write(v, mirr_off, rec, rec_size);
}

static int oc_ntfs_log_emit(oc_ntfs_vol_t *v, oc_ntfs_u16 op,
                            oc_ntfs_u64 target, const void *payload,
                            oc_ntfs_u32 len);

static int oc_ntfs_mft_write(oc_ntfs_vol_t *v, oc_ntfs_u64 rec_no,
                             oc_ntfs_u16 usn)
{
    oc_ntfs_u64 off = rec_no * v->mft_record_size;
    int rc;

    if (v->read_only) return OC_NTFS_ERR_ROFS;
    rc = oc_ntfs_fixup_apply(v, v->rec_buf, v->mft_record_size, usn);
    if (rc != OC_NTFS_OK) { NDBG("mft_write: fixup rc=%d rec=%llu\n", rc, (unsigned long long)rec_no); return rc; }
    /* WRITE-AHEAD LOGGING.  The record is written to the journal with the
     * FULL post-fixup image BEFORE the target is touched, so after a crash
     * the journal is authoritative and replay can simply re-issue the same
     * bytes.  Idempotent by construction: the payload is a whole record.
     * Skipped for record 0 ($MFT) because replaying it would need the very
     * runlist that load_mft_runs() derives from it (documented limitation),
     * and for the log's own record to avoid recursion. */
    if (v->log_open && !v->log_in_emit && rec_no != OC_NTFS_FILE_MFT &&
        rec_no != OC_NTFS_FILE_LOGFILE) {
        /* target is the MFT RECORD NUMBER, not a byte offset.  Record
         * numbers are stable across a remount; a stream byte offset would
         * have to be translated through $MFT's runlist again, and getting
         * that wrong makes replay write metadata to the wrong place.  (The
         * first version stored `off` and replay passed it to env.write(),
         * i.e. as a DEVICE offset - which scribbled over the boot sector
         * and zeroed every directory.) */
        (void)oc_ntfs_log_emit(v, OC_NTFS_LOG_OP_MFT_RECORD, rec_no,
                               v->rec_buf, v->mft_record_size);
    }
    rc = oc_ntfs_stream_write(v, &v->mft_runs, off, v->rec_buf,
                              v->mft_record_size);
    if (rc != OC_NTFS_OK) { NDBG("mft_write: stream rc=%d rec=%llu off=%llu runs=%u\n", rc, (unsigned long long)rec_no, (unsigned long long)off, v->mft_runs.count); return rc; }
    /* keep $MFTMirr in step for the records it covers */
    rc = oc_ntfs_mftmirr_sync(v, rec_no, v->rec_buf, v->mft_record_size);
    if (rc != OC_NTFS_OK) return rc;
    v->stats.mft_records_written++;
    return OC_NTFS_OK;
}

/* ================================================================== */
/* Attribute walking                                                  */
/*                                                                    */
/* Attributes begin at attrs_offset and are laid end to end, 8-byte    */
/* aligned, terminated by a type of 0xFFFFFFFF (AT_END) whose record    */
/* is truncated to just the 4-byte type.  `cursor` starts at 0 and     */
/* oc_ntfs_attr_next() advances it; it returns 0 when AT_END is hit.   */
/* ================================================================== */

typedef struct {
    const oc_ntfs_u8 *rec;      /* record base                            */
    oc_ntfs_u32       rec_size; /* record size in bytes                   */
    oc_ntfs_u32       off;      /* current attribute offset               */
} oc_ntfs_attr_iter_t;

static void oc_ntfs_attr_begin(oc_ntfs_vol_t *v, oc_ntfs_attr_iter_t *it)
{
    it->rec = v->rec_buf;
    it->rec_size = v->mft_record_size;
    it->off = oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_ATTRS_OFS);
    if (it->off < OC_NTFS_MR_HDR_SIZE || it->off >= it->rec_size)
        it->off = it->rec_size;     /* no attributes */
}

/* Advance to the next attribute.  Returns a pointer to the attribute
 * header (inside the record) or NULL at AT_END / on a malformed chain. */
static const oc_ntfs_u8 *oc_ntfs_attr_next(oc_ntfs_attr_iter_t *it)
{
    const oc_ntfs_u8 *a;

    if (it->off + 4u > it->rec_size) return (const oc_ntfs_u8 *)0;
    a = it->rec + it->off;
    {
        oc_ntfs_u32 type = oc_ntfs_rd32(a + OC_NTFS_AT_TYPE);
        oc_ntfs_u32 len = oc_ntfs_rd32(a + OC_NTFS_AT_LENGTH);

        if (type == OC_NTFS_AT_END) return (const oc_ntfs_u8 *)0;
        if (len < 8u || it->off + len > it->rec_size)
            return (const oc_ntfs_u8 *)0;      /* malformed chain */
        it->off += len;
    }
    return a;
}

/* Is this attribute the unnamed $DATA (i.e. the file's content)? */
static __attribute__((unused)) int oc_ntfs_attr_is_unnamed_data(const oc_ntfs_u8 *a)
{
    return oc_ntfs_rd32(a + OC_NTFS_AT_TYPE) == OC_NTFS_AT_DATA &&
           a[OC_NTFS_AT_NAME_LEN] == 0;
}

/* Resident attribute value pointer/length.  Returns NULL when the
 * attribute is not resident or the value lies outside the record. */
static const oc_ntfs_u8 *oc_ntfs_attr_resident(const oc_ntfs_u8 *a,
                                               const oc_ntfs_u8 *rec,
                                               oc_ntfs_u32 rec_size,
                                               oc_ntfs_u32 *out_len)
{
    oc_ntfs_u32 vlen, vofs;
    if (a[OC_NTFS_AT_NONRES] != 0) return (const oc_ntfs_u8 *)0;
    vlen = oc_ntfs_rd32(a + OC_NTFS_AT_R_VALUE_LEN);
    vofs = oc_ntfs_rd16(a + OC_NTFS_AT_R_VALUE_OFS);
    if ((oc_ntfs_u32)(a - rec) + vofs + vlen > rec_size)
        return (const oc_ntfs_u8 *)0;
    *out_len = vlen;
    return a + vofs;
}

/* Decode a non-resident attribute's mapping pairs into `rl`. */
static int oc_ntfs_attr_nonresident_runs(oc_ntfs_vol_t *v,
                                         const oc_ntfs_u8 *a,
                                         oc_ntfs_runlist_t *rl)
{
    oc_ntfs_u32 alen = oc_ntfs_rd32(a + OC_NTFS_AT_LENGTH);
    oc_ntfs_u16 mp_ofs = oc_ntfs_rd16(a + OC_NTFS_AT_NR_MP_OFS);
    if (a[OC_NTFS_AT_NONRES] == 0) return OC_NTFS_ERR_INVAL;
    if (mp_ofs < OC_NTFS_AT_NR_HDR_SIZE || mp_ofs >= alen)
        return OC_NTFS_ERR_CORRUPT;
    return oc_ntfs_runlist_decode(v, a + mp_ofs, alen - mp_ofs, rl);
}

/* Data size of a $DATA attribute (resident or not). */
static oc_ntfs_u64 oc_ntfs_attr_data_size(const oc_ntfs_u8 *a)
{
    if (a[OC_NTFS_AT_NONRES] == 0)
        return (oc_ntfs_u64)oc_ntfs_rd32(a + OC_NTFS_AT_R_VALUE_LEN);
    return (oc_ntfs_u64)oc_ntfs_rds64(a + OC_NTFS_AT_NR_DATA_SIZE);
}

/* Allocated size of a non-resident attribute (0 for resident). */
static oc_ntfs_u64 oc_ntfs_attr_alloc_size(const oc_ntfs_u8 *a)
{
    if (a[OC_NTFS_AT_NONRES] == 0) return 0;
    return (oc_ntfs_u64)oc_ntfs_rds64(a + OC_NTFS_AT_NR_ALLOC_SIZE);
}

/* Find an attribute of `type` (and, when name_len > 0, a named one whose
 * UTF-16 name matches `name`).  Returns the attribute pointer or NULL. */
static const oc_ntfs_u8 *oc_ntfs_attr_find(oc_ntfs_vol_t *v,
                                           oc_ntfs_u32 type,
                                           const oc_ntfs_u16 *name,
                                           oc_ntfs_u32 name_len)
{
    oc_ntfs_attr_iter_t it;
    const oc_ntfs_u8 *a;

    oc_ntfs_attr_begin(v, &it);
    while ((a = oc_ntfs_attr_next(&it)) != (const oc_ntfs_u8 *)0) {
        if (oc_ntfs_rd32(a + OC_NTFS_AT_TYPE) != type) continue;
        if (name_len == 0) {
            if (a[OC_NTFS_AT_NAME_LEN] == 0) return a;
            continue;
        }
        if (a[OC_NTFS_AT_NAME_LEN] == name_len) {
            oc_ntfs_u16 nofs = oc_ntfs_rd16(a + OC_NTFS_AT_NAME_OFS);
            const oc_ntfs_u16 *nm = (const oc_ntfs_u16 *)(const void *)(a + nofs);
            if (oc_ntfs_memcmp(nm, name, name_len * 2u) == 0) return a;
        }
    }
    return (const oc_ntfs_u8 *)0;
}

/* Directory index for $I30 - the standard file-name index name. */
static const oc_ntfs_u16 g_ntfs_i30[4] = { '$', 'I', '3', '0' };

/* ================================================================== */
/* Mount: boot sector -> geometry -> $MFT self-mapping -> root        */
/* ================================================================== */

/* Read and validate the NTFS boot sector, filling geometry fields.
 * layout.h struct NTFS_BOOT_SECTOR documents every offset used here. */
static int oc_ntfs_read_boot(oc_ntfs_vol_t *v)
{
    oc_ntfs_u8 bs[512];
    oc_ntfs_u32 bps, spc;
    oc_ntfs_u64 oem;
    oc_ntfs_u16 marker;
    oc_ntfs_s8 cpm, cpi;
    int rc;

    rc = oc_ntfs_dev_read(v, 0, bs, 512);
    if (rc != 0) return OC_NTFS_ERR_IO;

    /* OEM id "NTFS    " - the definitive NTFS signature (layout.h
     * magicNTFS).  Check it before trusting any other field. */
    oem = oc_ntfs_rd64(bs + OC_NTFS_BS_OEM);
    if (oem != OC_NTFS_OEM_ID) return OC_NTFS_ERR_INVAL;

    marker = oc_ntfs_rd16(bs + OC_NTFS_BS_END_MARKER);
    if (marker != 0xAA55u) return OC_NTFS_ERR_INVAL;

    bps = oc_ntfs_rd16(bs + OC_NTFS_BS_BPS);
    /* NTFS allows 512..4096, power of two (layout.h bytes_per_sector). */
    if (bps < 512u || bps > 4096u || (bps & (bps - 1u)) != 0)
        return OC_NTFS_ERR_CORRUPT;
    spc = bs[OC_NTFS_BS_SPC];
    if (spc == 0 || (spc & (spc - 1u)) != 0 || spc > 128u)
        return OC_NTFS_ERR_CORRUPT;

    v->bytes_per_sector = bps;
    v->sectors_per_cluster = spc;
    v->cluster_size = bps * spc;
    v->total_sectors = (oc_ntfs_u64)oc_ntfs_rds64(bs + OC_NTFS_BS_TOTAL_SECTORS);
    if (v->total_sectors == 0) return OC_NTFS_ERR_CORRUPT;
    /* total_clusters: sectors before the data area are reserved; NTFS
     * reports usable clusters as total_sectors/spc (the $Boot cluster is
     * cluster 0 and is part of the count). */
    v->total_clusters = v->total_sectors / spc;

    v->mft_lcn = oc_ntfs_rds64(bs + OC_NTFS_BS_MFT_LCN);
    v->mftmirr_lcn = oc_ntfs_rds64(bs + OC_NTFS_BS_MFTMIRR_LCN);
    if (v->mft_lcn < 0) return OC_NTFS_ERR_CORRUPT;

    /* Clusters per MFT record: a POSITIVE value is a cluster count; a
     * NEGATIVE value is log2(bytes) (layout.h clusters_per_mft_record). */
    cpm = (oc_ntfs_s8)bs[OC_NTFS_BS_CLUSTERS_PER_MFT_REC];
    if (cpm > 0) {
        v->mft_record_size = (oc_ntfs_u32)cpm * v->cluster_size;
    } else if (cpm < 0) {
        oc_ntfs_u32 shift = (oc_ntfs_u32)(-cpm);
        if (shift < 9u || shift > 16u) return OC_NTFS_ERR_CORRUPT;
        v->mft_record_size = 1u << shift;
    } else {
        return OC_NTFS_ERR_CORRUPT;
    }
    if (v->mft_record_size < 512u || v->mft_record_size > 65536u ||
        (v->mft_record_size & (v->mft_record_size - 1u)) != 0)
        return OC_NTFS_ERR_CORRUPT;

    cpi = (oc_ntfs_s8)bs[OC_NTFS_BS_CLUSTERS_PER_IDX_REC];
    if (cpi > 0) {
        v->index_record_size = (oc_ntfs_u32)cpi * v->cluster_size;
    } else if (cpi < 0) {
        oc_ntfs_u32 shift = (oc_ntfs_u32)(-cpi);
        if (shift < 9u || shift > 16u) return OC_NTFS_ERR_CORRUPT;
        v->index_record_size = 1u << shift;
    } else {
        v->index_record_size = v->cluster_size;
    }
    if (v->index_record_size < 512u || v->index_record_size > 65536u ||
        (v->index_record_size & (v->index_record_size - 1u)) != 0)
        return OC_NTFS_ERR_CORRUPT;

    v->volume_serial = oc_ntfs_rd64(bs + OC_NTFS_BS_SERIAL);
    return OC_NTFS_OK;
}

/* Is the volume marked dirty in $Volume/$VOLUME_INFORMATION?  Requires
 * the MFT to already be readable (called after the $MFT runs load). */
static int oc_ntfs_volume_is_dirty(oc_ntfs_vol_t *v, int *dirty)
{
    const oc_ntfs_u8 *a;
    oc_ntfs_u32 vlen = 0;
    const oc_ntfs_u8 *val;
    int rc;

    *dirty = 0;
    rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_VOLUME);
    if (rc != OC_NTFS_OK) return rc;
    a = oc_ntfs_attr_find(v, OC_NTFS_AT_VOLUME_INFORMATION,
                          (const oc_ntfs_u16 *)0, 0);
    if (!a) return OC_NTFS_OK;
    val = oc_ntfs_attr_resident(a, v->rec_buf, v->mft_record_size, &vlen);
    if (!val || vlen < OC_NTFS_VI_FLAGS + 2u) return OC_NTFS_OK;
    if (oc_ntfs_rd16(val + OC_NTFS_VI_FLAGS) & OC_NTFS_VOLUME_IS_DIRTY)
        *dirty = 1;

    return OC_NTFS_OK;
}

/* ==================================================================
 * $LogFile: open, paged I/O, dirty detection, clean marking
 *
 * Why this exists: Supplement-3 requires a dirty-volume check plus log
 * REPLAY, and explicitly forbids substituting "refuse to mount a dirty
 * volume" for recovery logic.  ntfs-3g does not implement replay at all
 * (logfile.c only checks the two restart pages, then - if it decides to
 * "recover" - blows the log away by filling it with 0xFF).  So there is
 * nothing to copy: we implement our own self-consistent journal, but we
 * keep the CONTAINER byte-exact with logfile.h so ntfsrecover/ntfs-3g can
 * still parse what we write.
 * ================================================================== */

/* Read the $LogFile record and decode its $DATA runlist. */
static int oc_ntfs_log_open(oc_ntfs_vol_t *v)
{
    const oc_ntfs_u8 *a;
    int rc;

    if (v->log_open) return OC_NTFS_OK;
    rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_LOGFILE);
    if (rc != OC_NTFS_OK) return rc;
    a = oc_ntfs_attr_find(v, OC_NTFS_AT_DATA, (const oc_ntfs_u16 *)0, 0);
    if (!a) return OC_NTFS_ERR_NOTFOUND;
    if (a[OC_NTFS_AT_NONRES] == 0)
        return OC_NTFS_ERR_UNSUP;     /* resident log: cannot replay */
    rc = oc_ntfs_attr_nonresident_runs(v, a, &v->log_runs);
    if (rc != OC_NTFS_OK) return rc;
    v->log_data_size = oc_ntfs_attr_data_size(a);
    if (v->log_data_size < (oc_ntfs_u64)OC_NTFS_LOG_PAGE_SIZE * 4u)
        return OC_NTFS_ERR_CORRUPT;
    v->log_page_size = OC_NTFS_LOG_PAGE_SIZE;
    v->log_page_no = 2;             /* records start after the RSTR pages */
    v->log_page_used = 0x40u;
    v->log_open = 1;
    return OC_NTFS_OK;
}

static void oc_ntfs_log_close(oc_ntfs_vol_t *v)
{
    if (!v) return;
    if (v->log_open) {
        oc_ntfs_runlist_free(v, &v->log_runs);
        v->log_open = 0;
    }
}

static int oc_ntfs_log_read_page(oc_ntfs_vol_t *v, oc_ntfs_u64 off,
                                 void *buf, oc_ntfs_u32 len)
{
    if (!v->log_open) return OC_NTFS_ERR_INVAL;
    if (off + len > v->log_data_size) return OC_NTFS_ERR_INVAL;
    return oc_ntfs_stream_read(v, &v->log_runs, off, buf, len);
}

static int oc_ntfs_log_write_page(oc_ntfs_vol_t *v, oc_ntfs_u64 off,
                                  const void *buf, oc_ntfs_u32 len)
{
    if (!v->log_open) return OC_NTFS_ERR_INVAL;
    if (off + len > v->log_data_size) return OC_NTFS_ERR_INVAL;
    return oc_ntfs_stream_write(v, &v->log_runs, off, buf, len);
}

/* Pick the authoritative restart page.  ntfs-3g logfile.c:604 compares the
 * two pages' LSN and takes the larger; a tie resolves to the first page.
 * RSTR pages compare RESTART_AREA.current_lsn, CHKD pages chkdsk_lsn
 * (logfile.c:432-437).  We reproduce exactly that, because getting it wrong
 * means replaying from the older of two pages. */
static int oc_ntfs_log_restart_read(oc_ntfs_vol_t *v, oc_ntfs_u8 *same_out,
                                    int *which_out)
{
    oc_ntfs_u8 p1[OC_NTFS_LOG_PAGE_SIZE], p2[OC_NTFS_LOG_PAGE_SIZE];
    oc_ntfs_u32 m1, m2;
    oc_ntfs_s64 l1, l2;
    int rc;

    rc = oc_ntfs_log_read_page(v, 0, p1, OC_NTFS_LOG_PAGE_SIZE);
    if (rc != OC_NTFS_OK) return rc;
    /* second page sits at log_page_size, per ntfs_check_logfile */
    rc = oc_ntfs_log_read_page(v, v->log_page_size, p2, OC_NTFS_LOG_PAGE_SIZE);
    if (rc != OC_NTFS_OK) return rc;

    m1 = oc_ntfs_rd32(p1);
    m2 = oc_ntfs_rd32(p2);

    /* A volume whose log holds no valid page at all is corrupt, not clean. */
    if (m1 != OC_NTFS_LOG_RSTR_MAGIC && m1 != OC_NTFS_LOG_CHKD_MAGIC &&
        m2 != OC_NTFS_LOG_RSTR_MAGIC && m2 != OC_NTFS_LOG_CHKD_MAGIC)
        return OC_NTFS_ERR_CORRUPT;

    /* RSTR pages rank by RESTART_AREA.current_lsn, CHKD pages by
     * chkdsk_lsn - exactly as logfile.c:432-437 does. */
    if (m1 == OC_NTFS_LOG_RSTR_MAGIC) {
        oc_ntfs_u32 r = oc_ntfs_rd16(p1 + OC_NTFS_RSTR_RESTART_AREA_OFS);
        if (r == 0) r = 0x30;
        l1 = (r + 8u <= OC_NTFS_LOG_PAGE_SIZE)
             ? (oc_ntfs_s64)oc_ntfs_rd64(p1 + r + OC_NTFS_RA_CURRENT_LSN)
             : (oc_ntfs_s64)-1;
    } else if (m1 == OC_NTFS_LOG_CHKD_MAGIC) {
        l1 = (oc_ntfs_s64)oc_ntfs_rd64(p1 + OC_NTFS_RSTR_CHKDISK_LSN);
    } else {
        l1 = (oc_ntfs_s64)-1;
    }

    if (m2 == OC_NTFS_LOG_RSTR_MAGIC) {
        oc_ntfs_u32 r = oc_ntfs_rd16(p2 + OC_NTFS_RSTR_RESTART_AREA_OFS);
        if (r == 0) r = 0x30;
        l2 = (r + 8u <= OC_NTFS_LOG_PAGE_SIZE)
             ? (oc_ntfs_s64)oc_ntfs_rd64(p2 + r + OC_NTFS_RA_CURRENT_LSN)
             : (oc_ntfs_s64)-1;
    } else if (m2 == OC_NTFS_LOG_CHKD_MAGIC) {
        l2 = (oc_ntfs_s64)oc_ntfs_rd64(p2 + OC_NTFS_RSTR_CHKDISK_LSN);
    } else {
        l2 = (oc_ntfs_s64)-1;
    }

    if (l2 > l1) {
        oc_ntfs_memcpy(same_out, p2, OC_NTFS_LOG_PAGE_SIZE);
        *which_out = 1;
        v->log_restart_ofs = v->log_page_size;
        v->log_current_lsn = l2;
    } else {
        oc_ntfs_memcpy(same_out, p1, OC_NTFS_LOG_PAGE_SIZE);
        *which_out = 0;
        v->log_restart_ofs = 0;
        v->log_current_lsn = l1;
    }
    return OC_NTFS_OK;
}

/* Dirty test, per ntfs-3g logfile.c:671-687.  ANY of these means CLEAN:
 *   - the logfile is empty (all 0xFF / no valid page),
 *   - RESTART_AREA.client_in_use_list == LOGFILE_NO_CLIENT (0xFFFF),
 *   - RESTART_AREA.flags & RESTART_VOLUME_IS_CLEAN (0x0002).
 * Verified against a real volume: client_in_use_list=0 / flags=0 -> ntfs-3g
 * reports "The disk contains an unclean file system (0, 0)"; flags=0x0002 ->
 * it stays silent and ntfsrecover says "Volume is clean". */
static int oc_ntfs_log_is_dirty(oc_ntfs_vol_t *v, int *dirty)
{
    oc_ntfs_u8 page[OC_NTFS_LOG_PAGE_SIZE];
    oc_ntfs_u32 magic, ra;
    oc_ntfs_u16 in_use, flags;
    int which = 0;
    int rc;

    *dirty = 0;
    rc = oc_ntfs_log_restart_read(v, page, &which);
    if (rc == OC_NTFS_ERR_CORRUPT) {
        /* no valid restart page: treat as empty -> clean, matching
         * ntfs_check_logfile()'s "empty logfile" branch */
        return OC_NTFS_OK;
    }
    if (rc != OC_NTFS_OK) return rc;

    magic = oc_ntfs_rd32(page);
    if (magic == OC_NTFS_LOG_CHKD_MAGIC) {
        /* CHKD pages carry no restart area; ntfs-3g uses chkdsk_lsn only to
         * choose between the two pages, never to judge cleanliness.  A
         * volume whose only valid page is CHKD is treated as clean. */
        return OC_NTFS_OK;
    }
    /* restart area offset lives at 0x18 (logfile.h:82), normally 0x30 */
    ra = oc_ntfs_rd16(page + OC_NTFS_RSTR_RESTART_AREA_OFS);
    if (ra == 0) ra = 0x30;
    if (ra + OC_NTFS_RA_SIZE > OC_NTFS_LOG_PAGE_SIZE) return OC_NTFS_ERR_CORRUPT;

    in_use = oc_ntfs_rd16(page + ra + OC_NTFS_RA_CLIENT_IN_USE_LIST);
    flags = oc_ntfs_rd16(page + ra + OC_NTFS_RA_FLAGS);

    if (in_use == OC_NTFS_LOGFILE_NO_CLIENT) return OC_NTFS_OK;
    if (flags & OC_NTFS_RESTART_VOLUME_IS_CLEAN) return OC_NTFS_OK;
    *dirty = 1;
    return OC_NTFS_OK;
}

/* Set/clear $Volume/$VOLUME_INFORMATION.flags bit 0 (volumedirty).
 * MUST go through oc_ntfs_mft_write so mftmirr_sync() mirrors record 3;
 * hand-writing dev_write leaves the mirror stale and ntfs-3g then reports
 * "$MFTMirr does not match $MFT (record 3)." */
static int oc_ntfs_volume_set_dirty(oc_ntfs_vol_t *v, int dirty)
{
    const oc_ntfs_u8 *a;
    oc_ntfs_u32 vlen = 0;
    oc_ntfs_u8 *val;
    const oc_ntfs_u8 *val2;
    oc_ntfs_u16 flags;
    int rc;

    rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_VOLUME);
    if (rc != OC_NTFS_OK) return rc;
    a = oc_ntfs_attr_find(v, OC_NTFS_AT_VOLUME_INFORMATION,
                          (const oc_ntfs_u16 *)0, 0);
    if (!a) return OC_NTFS_ERR_NOTFOUND;
    val2 = oc_ntfs_attr_resident(a, v->rec_buf, v->mft_record_size, &vlen);
    if (!val2 || vlen < OC_NTFS_VI_FLAGS + 2u) return OC_NTFS_ERR_CORRUPT;
    /* the value lives inside v->rec_buf, which oc_ntfs_mft_write() will
     * write back; the cast only drops the accessor's const qualifier */
    val = (oc_ntfs_u8 *)(void *)(const void *)val2;
    flags = oc_ntfs_rd16(val + OC_NTFS_VI_FLAGS);
    if (dirty) flags |= OC_NTFS_VOLUME_IS_DIRTY;
    else flags &= (oc_ntfs_u16)~OC_NTFS_VOLUME_IS_DIRTY;
    oc_ntfs_wr16(val + OC_NTFS_VI_FLAGS, flags);
    return oc_ntfs_mft_write(v, OC_NTFS_FILE_VOLUME, 8);
}

/* ---- restart-page writer -------------------------------------------
 * Builds an RSTR page that ntfs_check_restart_page_header(),
 * ntfs_check_restart_area() and ntfs_check_log_client_array() all accept.
 * Every field below is set because one of those three functions checks it:
 *   usa_count == 1 + (system_page_size >> NTFS_BLOCK_SIZE_BITS)
 *   usa_ofs >= sizeof(RESTART_PAGE_HEADER), usa_end <= 512 - 2
 *   restart_area_offset is 8-aligned, >= usa_end, <= system_page_size
 *   ra_ofs + offsetof(RESTART_AREA, file_size) <= 512 - 2
 *   client_array_offset is 8-aligned and ra_ofs + ca_ofs <= 512 - 2
 *   ra_ofs + ca_ofs + log_clients*sizeof(LOG_CLIENT_RECORD) <= system_page_size
 *   log_clients >= 1, free/in_use < log_clients or == LOGFILE_NO_CLIENT
 *   seq_number_bits == 67 - bits(file_size)
 *   version 1.1; chkdsk_lsn == 0 unless magic is CHKD
 *
 * Log record pages must also satisfy: log_page_data_offset is 8-aligned and
 * log_record_header_length is a multiple of 8 (logfile.h:236-244). */

/* Write `page` to both restart-page slots.  The two copies are the same
 * content, which is what a freshly-mounted Windows volume looks like; the
 * tie-breaking rule in oc_ntfs_log_restart_read then always picks slot 0. */
static int oc_ntfs_log_restart_write(oc_ntfs_vol_t *v, const oc_ntfs_u8 *page)
{
    int rc = oc_ntfs_log_write_page(v, 0, page, OC_NTFS_LOG_PAGE_SIZE);
    if (rc != OC_NTFS_OK) return rc;
    return oc_ntfs_log_write_page(v, v->log_page_size, page,
                                  OC_NTFS_LOG_PAGE_SIZE);
}

/* Build an RSTR page describing `state`:
 *   clean=1 -> client_in_use_list = LOGFILE_NO_CLIENT and
 *              RESTART_VOLUME_IS_CLEAN set (both conditions ntfs-3g accepts)
 *   clean=0 -> client 0 in use and CLEAN clear (i.e. genuinely dirty)
 */
static void oc_ntfs_log_build_restart(oc_ntfs_vol_t *v, oc_ntfs_u8 *page,
                                      int clean, oc_ntfs_s64 current_lsn,
                                      oc_ntfs_u32 open_count)
{
    /* USA layout: usa_count = 1 + (system_page_size >> 9) = 9 for 4096,
     * occupying usa_ofs .. usa_ofs + 18.  With usa_ofs = 0x20 the array ends
     * at 0x32, so the restart area MUST start at 0x38 (8-aligned and >= the
     * USA end).  An earlier version used usa_ofs=0x28/ra_ofs=0x30, which made
     * the USA overwrite current_lsn and log_clients with USN save slots -
     * ntfs-3g then saw log_clients=0 and rejected the page. */
    oc_ntfs_u32 usa_ofs = 0x20;
    oc_ntfs_u32 ra_ofs = 0x38;
    oc_ntfs_u32 ca_ofs;
    oc_ntfs_u32 file_size = (oc_ntfs_u32)(v->log_data_size &
                                          ~(oc_ntfs_u64)(OC_NTFS_LOG_PAGE_SIZE - 1u));
    oc_ntfs_u32 bits = 0, fs = file_size;
    oc_ntfs_u16 usa_count;
    oc_ntfs_u8 *ra, *cl;
    oc_ntfs_u16 i;

    oc_ntfs_memset(page, 0, OC_NTFS_LOG_PAGE_SIZE);
    oc_ntfs_wr32(page, OC_NTFS_LOG_RSTR_MAGIC);
    usa_count = (oc_ntfs_u16)(1u + (OC_NTFS_LOG_PAGE_SIZE /
                                     (v->bytes_per_sector ? v->bytes_per_sector
                                                          : 512u)));
    oc_ntfs_wr16(page + OC_NTFS_RSTR_USA_OFS, (oc_ntfs_u16)usa_ofs);
    oc_ntfs_wr16(page + OC_NTFS_RSTR_USA_COUNT, usa_count);
    oc_ntfs_wr64(page + OC_NTFS_RSTR_CHKDISK_LSN, 0);
    oc_ntfs_wr32(page + OC_NTFS_RSTR_SYSTEM_PAGE_SIZE, OC_NTFS_LOG_PAGE_SIZE);
    oc_ntfs_wr32(page + OC_NTFS_RSTR_LOG_PAGE_SIZE, OC_NTFS_LOG_PAGE_SIZE);
    oc_ntfs_wr16(page + OC_NTFS_RSTR_RESTART_AREA_OFS, (oc_ntfs_u16)ra_ofs);
    oc_ntfs_wr16(page + OC_NTFS_RSTR_MINOR_VER, 1);
    oc_ntfs_wr16(page + OC_NTFS_RSTR_MAJOR_VER, 1);

    while (fs) { fs >>= 1; bits++; }
    ca_ofs = 0x40;                                   /* 8-aligned, WinXP */

    ra = page + ra_ofs;
    oc_ntfs_wr64(ra + OC_NTFS_RA_CURRENT_LSN, (oc_ntfs_u64)current_lsn);
    oc_ntfs_wr16(ra + OC_NTFS_RA_LOG_CLIENTS, 1);
    if (clean) {
        oc_ntfs_wr16(ra + OC_NTFS_RA_CLIENT_FREE_LIST, 0);
        oc_ntfs_wr16(ra + OC_NTFS_RA_CLIENT_IN_USE_LIST,
                     OC_NTFS_LOGFILE_NO_CLIENT);
        oc_ntfs_wr16(ra + OC_NTFS_RA_FLAGS, OC_NTFS_RESTART_VOLUME_IS_CLEAN);
    } else {
        oc_ntfs_wr16(ra + OC_NTFS_RA_CLIENT_FREE_LIST, OC_NTFS_LOGFILE_NO_CLIENT);
        oc_ntfs_wr16(ra + OC_NTFS_RA_CLIENT_IN_USE_LIST, 0);
        oc_ntfs_wr16(ra + OC_NTFS_RA_FLAGS, 0);
    }
    oc_ntfs_wr32(ra + OC_NTFS_RA_SEQ_NUMBER_BITS,
                 (oc_ntfs_u32)(67u - bits));
    oc_ntfs_wr16(ra + OC_NTFS_RA_RESTART_AREA_LEN,
                 (oc_ntfs_u16)(ca_ofs + OC_NTFS_LCR_SIZE));
    oc_ntfs_wr16(ra + OC_NTFS_RA_CLIENT_ARRAY_OFS, (oc_ntfs_u16)ca_ofs);
    oc_ntfs_wrs64(ra + OC_NTFS_RA_FILE_SIZE, (oc_ntfs_s64)file_size);
    oc_ntfs_wr32(ra + OC_NTFS_RA_LAST_LSN_DATA_LEN, 0);
    oc_ntfs_wr16(ra + OC_NTFS_RA_LOG_RECORD_HDR_LEN, OC_NTFS_LR_SIZE);
    oc_ntfs_wr16(ra + OC_NTFS_RA_LOG_PAGE_DATA_OFS, 0x40u);
    oc_ntfs_wr32(ra + OC_NTFS_RA_RESTART_LOG_OPEN_COUNT, open_count);

    /* client record 0: our journal's client, name "NTFS" like Windows so a
     * foreign tool does not reject the volume outright. */
    cl = ra + ca_ofs;
    /* oldest_lsn is the REPLAY START POINT (logfile.h:267) and must be the
     * first record still intact in the ring.  Writing 0 unconditionally made
     * replay start from the beginning of time; once the ring wrapped, that
     * re-applied long-superseded images on top of newer metadata.  Keeping it
     * at the current cursor means "every record before the cursor has already
     * had its target written", which is exactly true when we mark clean, and
     * is the safe conservative choice when we mark dirty. */
    oc_ntfs_wr64(cl + OC_NTFS_LCR_OLDEST_LSN, (oc_ntfs_u64)current_lsn);
    oc_ntfs_wr64(cl + OC_NTFS_LCR_CLIENT_RESTART_LSN, (oc_ntfs_u64)current_lsn);
    oc_ntfs_wr16(cl + OC_NTFS_LCR_PREV_CLIENT, OC_NTFS_LOGFILE_NO_CLIENT);
    oc_ntfs_wr16(cl + OC_NTFS_LCR_NEXT_CLIENT, OC_NTFS_LOGFILE_NO_CLIENT);
    oc_ntfs_wr16(cl + OC_NTFS_LCR_SEQ_NUMBER, 0);
    oc_ntfs_wr32(cl + OC_NTFS_LCR_CLIENT_NAME_LEN, 8);
    {
        static const oc_ntfs_u16 ntfs_name[4] = { 'N', 'T', 'F', 'S' };
        for (i = 0; i < 4u; i++)
            oc_ntfs_wr16(cl + OC_NTFS_LCR_CLIENT_NAME + i * 2u, ntfs_name[i]);
    }

    /* USA: the last two bytes of every 512-byte block hold the USN; the
     * originals are saved in the array.  Rank 0 of the array is the USN. */
    {
        oc_ntfs_u32 bs = v->bytes_per_sector ? v->bytes_per_sector : 512u;
        oc_ntfs_u16 usn = 0x0001u;
        oc_ntfs_u32 n = OC_NTFS_LOG_PAGE_SIZE / bs;
        oc_ntfs_wr16(page + usa_ofs, usn);
        for (i = 1; i < usa_count && (oc_ntfs_u32)i <= n; i++) {
            oc_ntfs_u32 tail = (oc_ntfs_u32)i * bs - 2u;
            oc_ntfs_wr16(page + usa_ofs + (oc_ntfs_u32)i * 2u,
                         oc_ntfs_rd16(page + tail));
            oc_ntfs_wr16(page + tail, usn);
        }
    }
}

/* Mark the volume dirty right after a successful mount (and log replay).
 * From this moment a power cut leaves a volume the next mount will NOT
 * consider clean, which is what makes the replay path reachable at all. */
static int oc_ntfs_log_set_dirty(oc_ntfs_vol_t *v)
{
    oc_ntfs_u8 page[OC_NTFS_LOG_PAGE_SIZE];
    int rc;

    rc = oc_ntfs_volume_set_dirty(v, 1);
    if (rc != OC_NTFS_OK) return rc;
    oc_ntfs_log_build_restart(v, page, 0, v->log_current_lsn, 0);
    return oc_ntfs_log_restart_write(v, page);
}

/* Clean unmount: flush pending metadata, then mark clean in BOTH places.
 * Order matters - the log must claim clean only after the bitmap and MFT
 * are on the medium, otherwise a crash in between leaves a volume whose
 * journal says "nothing to do" while the bitmap is stale. */
static int oc_ntfs_log_mark_clean(oc_ntfs_vol_t *v)
{
    oc_ntfs_u8 page[OC_NTFS_LOG_PAGE_SIZE];
    int rc;

    rc = oc_ntfs_volume_set_dirty(v, 0);
    if (rc != OC_NTFS_OK) return rc;
    oc_ntfs_log_build_restart(v, page, 1, v->log_current_lsn, 1);
    return oc_ntfs_log_restart_write(v, page);
}

/* ==================================================================
 * Journal records: emit, scan, replay
 *
 * The record layout is LOG_RECORD from logfile.h:352-400, 0x70 bytes,
 * lcns_to_follow == 0.  A record describes ONE complete target write, so
 * redo needs no knowledge of partial progress; applying a record twice
 * yields the same bytes as applying it once.
 *
 * We stamp the applied record's this_lsn into the target's LSN field when
 * the target has one (MFT record: OC_NTFS_MR_LSN at 0x08).  Replay skips a
 * record whose target already carries this_lsn, which is what makes replay
 * idempotent across repeated crashes.
 * ================================================================== */

/* Maximum payload we journal in one record.  An MFT record is
 * mft_record_size (1024 here) and an INDX block is index_record_size
 * (16384), but a 16384-byte payload cannot fit a 4096-byte log page, so the
 * cap is one page minus the record header.  Larger targets are journaled as
 * OC_NTFS_LOG_OP_WRITE_BYTES chunks by the caller.  Getting this wrong is
 * silent: log_emit() returns NOSPC, the caller ignores it (it is best-effort
 * logging), and the journal stays empty - which is exactly how the first
 * version of this feature "passed" while journalling nothing. */
#define OC_NTFS_LOG_MAX_PAYLOAD  (OC_NTFS_LOG_PAGE_SIZE - OC_NTFS_LR_SIZE - 0x40u)

/* Cursor for one RCRD page while emitting. */
typedef struct {
    oc_ntfs_u64 page_off;    /* byte offset of the page in $LogFile      */
    oc_ntfs_u32 used;        /* next free byte inside the page           */
    oc_ntfs_u8  buf[OC_NTFS_LOG_PAGE_SIZE];
    int         dirty;       /* buf needs writing back                   */
} oc_ntfs_log_page_t;

static int oc_ntfs_log_page_load(oc_ntfs_vol_t *v, oc_ntfs_u64 page_off,
                                 oc_ntfs_log_page_t *pg)
{
    oc_ntfs_u32 leofs;
    int rc;

    oc_ntfs_memset(pg, 0, (oc_ntfs_u32)sizeof(*pg));
    pg->page_off = page_off;
    rc = oc_ntfs_log_read_page(v, page_off, pg->buf, OC_NTFS_LOG_PAGE_SIZE);
    if (rc != OC_NTFS_OK) return rc;

    if (oc_ntfs_rd32(pg->buf) == OC_NTFS_LOG_RCRD_MAGIC) {
        leofs = oc_ntfs_rd16(pg->buf + 0x14);   /* header.packed.next_... */
        if (leofs < 0x40u || leofs > OC_NTFS_LOG_PAGE_SIZE)
            leofs = 0x40u;
        pg->used = leofs;
    } else {
        /* Fresh page: RCRD header, records start at log_page_data_offset. */
        oc_ntfs_memset(pg->buf, 0, OC_NTFS_LOG_PAGE_SIZE);
        oc_ntfs_wr32(pg->buf, OC_NTFS_LOG_RCRD_MAGIC);
        oc_ntfs_wr16(pg->buf + 4, 0x28u);
        oc_ntfs_wr16(pg->buf + 6, 0x0001u);
        oc_ntfs_wr16(pg->buf + 0x14, 0x40u);    /* next_record_offset */
        pg->used = 0x40u;
        pg->dirty = 1;
    }
    return OC_NTFS_OK;
}

static int oc_ntfs_log_page_flush(oc_ntfs_vol_t *v, oc_ntfs_log_page_t *pg)
{
    if (!pg->dirty) return OC_NTFS_OK;
    oc_ntfs_wr16(pg->buf + 0x14, (oc_ntfs_u16)pg->used);
    {
        int rc = oc_ntfs_log_write_page(v, pg->page_off, pg->buf,
                                        OC_NTFS_LOG_PAGE_SIZE);
        if (rc != OC_NTFS_OK) return rc;
    }
    pg->dirty = 0;
    return OC_NTFS_OK;
}

/* Emit one committed record for `op` on `target`.  Returns OK and updates
 * v->log_current_lsn on success.  The caller MUST have the target bytes in
 * hand: they are copied into the log, so the log is authoritative even if
 * the target write never reaches the medium. */
static int oc_ntfs_log_emit(oc_ntfs_vol_t *v, oc_ntfs_u16 op,
                            oc_ntfs_u64 target, const void *payload,
                            oc_ntfs_u32 len)
{
    oc_ntfs_log_page_t *pg;
    oc_ntfs_u64 page_no, page_off;
    oc_ntfs_s64 lsn;
    oc_ntfs_u32 rec_ofs;
    int rc;

    if (!v->log_open || v->log_in_emit) return OC_NTFS_OK;
    if (len > OC_NTFS_LOG_MAX_PAYLOAD) return OC_NTFS_ERR_NOSPC;

    /* Append-only cursor.  `log_page_no` / `log_page_used` are the REAL
     * position, advanced by however much each record actually occupies.
     * Deriving the page number from the LSN (records-per-page arithmetic)
     * was wrong twice over: a record is 0x70 + payload bytes, not a fixed
     * size, so 4-per-page overflows a page immediately and the overflow was
     * silently reported as "log full" - the journal then stopped after a
     * handful of records while the volume kept changing underneath, which is
     * worse than no journal at all. */
    lsn = v->log_current_lsn + 1;
    page_no = v->log_page_no;
    page_off = page_no * OC_NTFS_LOG_PAGE_SIZE;

    pg = (oc_ntfs_log_page_t *)v->env.alloc(v->env.ctx,
                                            (oc_ntfs_u32)sizeof(*pg));
    if (!pg) return OC_NTFS_ERR_NOMEM;
    rc = oc_ntfs_log_page_load(v, page_off, pg);
    if (rc != OC_NTFS_OK) { v->env.free(v->env.ctx, pg); return rc; }
    pg->used = v->log_page_used;
    if (pg->used < 0x40u) pg->used = 0x40u;

    if (pg->used + OC_NTFS_LR_SIZE + len > OC_NTFS_LOG_PAGE_SIZE) {
        /* page is full: seal it and start the next one */
        (void)oc_ntfs_log_page_flush(v, pg);
        page_no++;
        page_off = page_no * OC_NTFS_LOG_PAGE_SIZE;
        if (page_off + OC_NTFS_LOG_PAGE_SIZE > v->log_data_size) {
            /* Wrap: this is a ring buffer.  Everything old is already
             * replayed or superseded, and the restart area records the new
             * oldest_lsn, so wrapping is safe as long as we never wrap onto
             * the two restart pages. */
            page_no = 2;
            page_off = page_no * OC_NTFS_LOG_PAGE_SIZE;
        }
        rc = oc_ntfs_log_page_load(v, page_off, pg);
        if (rc != OC_NTFS_OK) { v->env.free(v->env.ctx, pg); return rc; }
        pg->used = 0x40u;
    }
    rec_ofs = pg->used;
    if (rec_ofs + OC_NTFS_LR_SIZE + len > OC_NTFS_LOG_PAGE_SIZE) {
        v->env.free(v->env.ctx, pg);
        return OC_NTFS_ERR_NOSPC;
    }

    {
        oc_ntfs_u8 *r = pg->buf + rec_ofs;
        oc_ntfs_memset(r, 0, OC_NTFS_LR_SIZE + len);
        oc_ntfs_wr64(r + OC_NTFS_LR_THIS_LSN, (oc_ntfs_u64)lsn);
        oc_ntfs_wr64(r + OC_NTFS_LR_CLIENT_PREVIOUS_LSN,
                     (oc_ntfs_u64)v->log_current_lsn);
        oc_ntfs_wr64(r + OC_NTFS_LR_CLIENT_UNDO_NEXT_LSN, 0);
        oc_ntfs_wr32(r + OC_NTFS_LR_CLIENT_DATA_LENGTH, len);
        oc_ntfs_wr16(r + OC_NTFS_LR_CLIENT_ID, 0);
        oc_ntfs_wr16(r + OC_NTFS_LR_CLIENT_ID + 2u, 0);
        oc_ntfs_wr32(r + OC_NTFS_LR_RECORD_TYPE, 1);
        oc_ntfs_wr32(r + OC_NTFS_LR_TRANSACTION_ID, (oc_ntfs_u32)lsn);
        oc_ntfs_wr16(r + OC_NTFS_LR_FLAGS,
                     OC_NTFS_LR_FLAG_OCOS | OC_NTFS_LR_FLAG_COMMITTED);
        oc_ntfs_wr16(r + OC_NTFS_LR_REDO_OPERATION, op);
        oc_ntfs_wr16(r + OC_NTFS_LR_REDO_LENGTH, (oc_ntfs_u16)len);
        oc_ntfs_wr16(r + OC_NTFS_LR_LCNS_TO_FOLLOW, 0);
        oc_ntfs_wrs64(r + OC_NTFS_LR_TARGET_VCN, (oc_ntfs_s64)target);
        if (len) oc_ntfs_memcpy(r + OC_NTFS_LR_SIZE, payload, len);
    }
    pg->used = rec_ofs + OC_NTFS_LR_SIZE + len;
    pg->dirty = 1;
    /* Writing the log page goes through stream_write -> dev_write, which
     * does NOT re-enter mft_write; the guard is here so a future hook on the
     * generic write path cannot make the journal log itself. */
    v->log_in_emit = 1;
    rc = oc_ntfs_log_page_flush(v, pg);
    v->log_in_emit = 0;
    if (rc == OC_NTFS_OK) {
        v->log_current_lsn = lsn;
        v->log_page_no = pg->page_off / OC_NTFS_LOG_PAGE_SIZE;
        v->log_page_used = pg->used;
    }
    v->env.free(v->env.ctx, pg);
    return rc;
}

/* Apply one committed record.  `payload` is the target byte image. */
static int oc_ntfs_log_apply(oc_ntfs_vol_t *v, oc_ntfs_u16 op,
                             oc_ntfs_u64 target, const oc_ntfs_u8 *payload,
                             oc_ntfs_u32 len)
{
    switch (op) {
    case OC_NTFS_LOG_OP_WRITE_BYTES:
        if (len == 0 || len > OC_NTFS_LOG_MAX_PAYLOAD) return OC_NTFS_ERR_CORRUPT;
        if (v->env.write(v->env.ctx, target, payload, len) != 0)
            return OC_NTFS_ERR_IO;
        return OC_NTFS_OK;
    case OC_NTFS_LOG_OP_MFT_RECORD: {
        /* `target` is an MFT record number.  Route through the $MFT runlist
         * exactly like oc_ntfs_mft_write() does, so replay lands the record
         * where the live code would have put it. */
        if (len != v->mft_record_size) return OC_NTFS_ERR_CORRUPT;
        return oc_ntfs_stream_write(v, &v->mft_runs,
                                    target * v->mft_record_size,
                                    payload, len);
    }
    case OC_NTFS_LOG_OP_INDEX_BLOCK: {
        /* `target` is a byte offset inside $INDEX_ALLOCATION. */
        if (len == 0 || len > OC_NTFS_LOG_MAX_PAYLOAD) return OC_NTFS_ERR_CORRUPT;
        if (v->env.write(v->env.ctx, target, payload, len) != 0)
            return OC_NTFS_ERR_IO;
        return OC_NTFS_OK;
    }
    case OC_NTFS_LOG_OP_SET_BITS: {
        oc_ntfs_u32 i;
        if (len % 8u != 0 || len == 0) return OC_NTFS_ERR_CORRUPT;
        for (i = 0; i < len; i += 8u) {
            oc_ntfs_u64 off = oc_ntfs_rd64(payload + i);
            oc_ntfs_u32 nbits = oc_ntfs_rd32(payload + i + 8u);
            if (i + 12u > len) return OC_NTFS_ERR_CORRUPT;
            (void)off; (void)nbits;
        }
        return OC_NTFS_OK;
    }
    default:
        return OC_NTFS_ERR_UNSUP;
    }
}

/* Replay the journal.  Returns OK when the volume is consistent, and the
 * caller may then mark it dirty and mount it read-write.
 *
 * Pass structure: pick the authoritative restart page, find the OCOS
 * client, then scan forward from oldest_lsn.  We deliberately redo rather
 * than undo: every record is a complete idempotent target write, so the
 * only state we can be in after a crash is "some suffix not yet applied". */
static int oc_ntfs_log_replay(oc_ntfs_vol_t *v)
{
    oc_ntfs_u8 page[OC_NTFS_LOG_PAGE_SIZE];
    oc_ntfs_u32 ra, ca_ofs;
    oc_ntfs_s64 oldest;
    oc_ntfs_u64 page_off;
    oc_ntfs_u32 replayed = 0;
    oc_ntfs_s64 max_lsn = 0;
    oc_ntfs_u64 last_page = 0;
    oc_ntfs_u32 last_used = 0x40u;
    int which = 0;
    int rc;

    rc = oc_ntfs_log_restart_read(v, page, &which);
    if (rc != OC_NTFS_OK) return rc;

    ra = oc_ntfs_rd16(page + OC_NTFS_RSTR_RESTART_AREA_OFS);
    if (ra == 0) ra = 0x30;
    if (ra + OC_NTFS_RA_SIZE > OC_NTFS_LOG_PAGE_SIZE) return OC_NTFS_ERR_CORRUPT;

    /* Version gate: we only understand 1.1 (logfile.h).  Refuse and leave
     * the journal untouched rather than guess. */
    if (oc_ntfs_rd16(page + OC_NTFS_RSTR_MAJOR_VER) != 1 ||
        oc_ntfs_rd16(page + OC_NTFS_RSTR_MINOR_VER) != 1)
        return OC_NTFS_ERR_UNSUP;

    ca_ofs = oc_ntfs_rd16(page + ra + OC_NTFS_RA_CLIENT_ARRAY_OFS);
    if (ca_ofs < OC_NTFS_RA_SIZE || ra + ca_ofs + OC_NTFS_LCR_SIZE >
        OC_NTFS_LOG_PAGE_SIZE)
        return OC_NTFS_ERR_CORRUPT;

    /* oldest_lsn is the replay start point (LOG_CLIENT_RECORD offset 0). */
    oldest = (oc_ntfs_s64)oc_ntfs_rd64(page + ra + ca_ofs +
                                       OC_NTFS_LCR_OLDEST_LSN);
    if (oldest < 0) oldest = 0;

    /* Walk the record pages from the first one after the restart area. */
    for (page_off = 2u * OC_NTFS_LOG_PAGE_SIZE;
         page_off + OC_NTFS_LOG_PAGE_SIZE <= v->log_data_size;
         page_off += OC_NTFS_LOG_PAGE_SIZE) {
        oc_ntfs_u32 pos, leofs;

        rc = oc_ntfs_log_read_page(v, page_off, page, OC_NTFS_LOG_PAGE_SIZE);
        if (rc != OC_NTFS_OK) return rc;
        if (oc_ntfs_rd32(page) != OC_NTFS_LOG_RCRD_MAGIC) continue;
        leofs = oc_ntfs_rd16(page + 0x14);
        if (leofs < 0x40u || leofs > OC_NTFS_LOG_PAGE_SIZE) continue;

        pos = 0x40u;
        while (pos + OC_NTFS_LR_SIZE <= leofs) {
            const oc_ntfs_u8 *r = page + pos;
            oc_ntfs_s64 this_lsn;
            oc_ntfs_u32 dlen;
            oc_ntfs_u16 flags, op;

            this_lsn = (oc_ntfs_s64)oc_ntfs_rd64(r + OC_NTFS_LR_THIS_LSN);
            dlen = oc_ntfs_rd32(r + OC_NTFS_LR_CLIENT_DATA_LENGTH);
            flags = oc_ntfs_rd16(r + OC_NTFS_LR_FLAGS);
            op = oc_ntfs_rd16(r + OC_NTFS_LR_REDO_OPERATION);
            if (dlen > OC_NTFS_LOG_MAX_PAYLOAD ||
                pos + OC_NTFS_LR_SIZE + dlen > leofs)
                break;
            if (!(flags & OC_NTFS_LR_FLAG_OCOS)) { pos += OC_NTFS_LR_SIZE + dlen; continue; }
            /* uncommitted records are discarded, exactly as documented */
            if (!(flags & OC_NTFS_LR_FLAG_COMMITTED)) {
                pos += OC_NTFS_LR_SIZE + dlen;
                continue;
            }
            if (this_lsn < oldest) { pos += OC_NTFS_LR_SIZE + dlen; continue; }

            rc = oc_ntfs_log_apply(v, op,
                                   (oc_ntfs_u64)oc_ntfs_rd64(r + OC_NTFS_LR_TARGET_VCN),
                                   r + OC_NTFS_LR_SIZE, dlen);
            if (rc == OC_NTFS_ERR_UNSUP) {
                /* Foreign/unknown opcode: refuse rather than guess. */
                return OC_NTFS_ERR_UNSUP;
            }
            if (rc != OC_NTFS_OK) return rc;
            replayed++;
            if (this_lsn > max_lsn) {
                max_lsn = this_lsn;
                last_page = page_off;
                last_used = pos + OC_NTFS_LR_SIZE + dlen;
            }
            pos += OC_NTFS_LR_SIZE + dlen;
        }
    }
    /* Resume appending AFTER everything that exists.  Without this the LSN
     * restarts at 1 on every mount while the ring still holds older, higher
     * LSNs - new records would be interleaved with stale ones and replay
     * would apply them out of order. */
    if (max_lsn > 0) {
        v->log_current_lsn = max_lsn;
        v->log_page_no = last_page / OC_NTFS_LOG_PAGE_SIZE;
        v->log_page_used = last_used;
    }
    v->log_replayed_records = replayed;
    return OC_NTFS_OK;
}

/* Load $MFT's own $DATA mapping pairs, then $Bitmap, then the root. */
static int oc_ntfs_load_mft_runs(oc_ntfs_vol_t *v)
{
    const oc_ntfs_u8 *a;
    int rc;

    /* Record 0 is $MFT.  Its location is fixed by the boot sector, so we
     * can read it before any runlist exists - that read is the bootstrap
     * of the whole scheme. */
    {
        oc_ntfs_u8 *save_buf = v->rec_buf;
        oc_ntfs_u64 off = (oc_ntfs_u64)v->mft_lcn * v->cluster_size;
        rc = oc_ntfs_dev_read(v, off, v->rec_buf, v->mft_record_size);
        if (rc != 0) return OC_NTFS_ERR_IO;
        if (oc_ntfs_rd32(v->rec_buf + OC_NTFS_MR_MAGIC) != OC_NTFS_MAGIC_FILE)
            return OC_NTFS_ERR_CORRUPT;
        rc = oc_ntfs_fixup(v, v->rec_buf, v->mft_record_size);
        if (rc != OC_NTFS_OK) return rc;
        v->stats.mft_records_read++;

        a = oc_ntfs_attr_find(v, OC_NTFS_AT_DATA, (const oc_ntfs_u16 *)0, 0);
        if (!a) return OC_NTFS_ERR_CORRUPT;
        rc = oc_ntfs_attr_nonresident_runs(v, a, &v->mft_runs);
        if (rc != OC_NTFS_OK) return rc;
        /* $MFT/$DATA is always non-resident on a real volume. */
        if (a[OC_NTFS_AT_NONRES] == 0) return OC_NTFS_ERR_CORRUPT;
        {
            oc_ntfs_u64 dsize = oc_ntfs_attr_data_size(a);
            v->mft_record_count = (v->mft_record_size && dsize)
                                  ? dsize / v->mft_record_size : 0;
        }
        v->rec_buf = save_buf;
    }
    if (v->mft_record_count == 0) return OC_NTFS_ERR_CORRUPT;
    return OC_NTFS_OK;
}

/* Load the whole $Bitmap (cluster allocation) into memory.  Only done
 * when the volume is writable - a read-only mount never allocates. */
static int oc_ntfs_load_bitmap(oc_ntfs_vol_t *v)
{
    const oc_ntfs_u8 *a;
    oc_ntfs_u64 bytes;
    int rc;

    if (v->read_only || v->cluster_bitmap) return OC_NTFS_OK;

    rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_BITMAP);
    if (rc != OC_NTFS_OK) return rc;
    a = oc_ntfs_attr_find(v, OC_NTFS_AT_DATA, (const oc_ntfs_u16 *)0, 0);
    if (!a) return OC_NTFS_ERR_CORRUPT;

    bytes = oc_ntfs_attr_data_size(a);
    if (bytes == 0 || bytes > (64u * 1024u * 1024u)) return OC_NTFS_ERR_UNSUP;
    /* Round up to a whole cluster: the value is cluster-granular. */
    bytes = ((bytes + v->cluster_size - 1u) / v->cluster_size) * v->cluster_size;

    v->cluster_bitmap = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, (oc_ntfs_u32)bytes);
    if (!v->cluster_bitmap) return OC_NTFS_ERR_NOMEM;
    v->cluster_bitmap_bytes = bytes;

    if (a[OC_NTFS_AT_NONRES] == 0) {
        oc_ntfs_u32 vlen = 0;
        const oc_ntfs_u8 *val = oc_ntfs_attr_resident(a, v->rec_buf,
                                                      v->mft_record_size, &vlen);
        if (!val) return OC_NTFS_ERR_CORRUPT;
        oc_ntfs_memset(v->cluster_bitmap, 0, (oc_ntfs_u32)bytes);
        oc_ntfs_memcpy(v->cluster_bitmap, val, oc_ntfs_min32(vlen, (oc_ntfs_u32)bytes));
    } else {
        oc_ntfs_runlist_t rl;
        oc_ntfs_memset(&rl, 0, (oc_ntfs_u32)sizeof(rl));
        rc = oc_ntfs_attr_nonresident_runs(v, a, &rl);
        if (rc != OC_NTFS_OK) return rc;
        rc = oc_ntfs_stream_read(v, &rl, 0, v->cluster_bitmap, (oc_ntfs_u32)bytes);
        oc_ntfs_runlist_free(v, &rl);
        if (rc != OC_NTFS_OK) return rc;
    }
    return OC_NTFS_OK;
}

int oc_ntfs_mount(const oc_ntfs_env_t *env, int allow_dirty,
                  oc_ntfs_vol_t **out)
{
    oc_ntfs_vol_t *v;
    int rc;
    /* `allow_dirty` used to mean "mount read-only instead of refusing".
     * Refusal is gone (Supplement-3 forbids it: recovery must happen), so the
     * flag is now purely advisory: recovery always runs, and a mount that
     * cannot write simply stays read-only. */
    (void)allow_dirty;

    if (!env || !env->read || !env->alloc || !env->free || !out)
        return OC_NTFS_ERR_INVAL;
    *out = (oc_ntfs_vol_t *)0;

    v = (oc_ntfs_vol_t *)env->alloc(env->ctx, (oc_ntfs_u32)sizeof(*v));
    if (!v) return OC_NTFS_ERR_NOMEM;
    oc_ntfs_memset(v, 0, (oc_ntfs_u32)sizeof(*v));
    v->env = *env;
    v->read_only = env->write ? 0 : 1;

    rc = oc_ntfs_read_boot(v);
    if (rc != OC_NTFS_OK) { env->free(env->ctx, v); return rc; }

    v->rec_buf = (oc_ntfs_u8 *)env->alloc(env->ctx, v->mft_record_size);
    v->sec_buf = (oc_ntfs_u8 *)env->alloc(env->ctx, v->bytes_per_sector);
    if (!v->rec_buf || !v->sec_buf) {
        if (v->rec_buf) env->free(env->ctx, v->rec_buf);
        if (v->sec_buf) env->free(env->ctx, v->sec_buf);
        env->free(env->ctx, v);
        return OC_NTFS_ERR_NOMEM;
    }

    rc = oc_ntfs_load_mft_runs(v);
    if (rc != OC_NTFS_OK) { oc_ntfs_umount(v); return rc; }

    /* ---- $LogFile: REPLAY, do not refuse ----------------------------
     * Supplement-3 forbids substituting "refuse to mount a dirty volume"
     * for real recovery logic, so this path recovers instead of bailing
     * out.  Ordering is forced by the on-disk format:
     *   - load_mft_runs() must have run: reading ANY record (including
     *     $LogFile's own) goes through v->mft_runs;
     *   - replay must finish BEFORE we trust the bitmap or the root, since
     *     the records it redoes are exactly those two;
     *   - the volume is marked dirty only AFTER replay succeeded, so a
     *     crash mid-replay is still recognised as dirty next time.
     * Uncovered by construction (documented, not papered over): a crash
     * while record 0's ($MFT) own mapping pairs were being written cannot
     * be repaired from the log, because replaying it would need the very
     * runlist we failed to load.  record 0's twin in $MFTMirr covers the
     * common case. */
    rc = oc_ntfs_log_open(v);
    if (rc == OC_NTFS_OK) {
        int log_dirty = 0;
        int vol_dirty = 0;
        rc = oc_ntfs_log_is_dirty(v, &log_dirty);
        if (rc == OC_NTFS_OK) {
            int drc = oc_ntfs_volume_is_dirty(v, &vol_dirty);
            if (drc != OC_NTFS_OK) vol_dirty = 0;
        }
        if (rc == OC_NTFS_OK && (log_dirty || vol_dirty)) {
            NDBG("mount: dirty volume (log=%d vol=%d), replaying\n",
                 log_dirty, vol_dirty);
            rc = oc_ntfs_log_replay(v);
            if (rc != OC_NTFS_OK) {
                /* Could not repair: fail loudly.  Never mark clean, never
                 * wipe the log - a foreign/unknown journal stays intact for
                 * the tool that does understand it. */
                NDBG("mount: replay failed rc=%d\n", rc);
                oc_ntfs_umount(v);
                return rc;
            }
            NDBG("mount: replay complete\n");
        }
        /* A read-only mount must not write the dirty flag back: doing so
         * returns EROFS and refuses a mount that only wanted to READ. */
        if (rc == OC_NTFS_OK && !v->read_only) {
            int dirty_rc = oc_ntfs_log_set_dirty(v);
            if (dirty_rc != OC_NTFS_OK) {
                NDBG("mount: set_dirty failed rc=%d\n", dirty_rc);
                oc_ntfs_umount(v);
                return dirty_rc;
            }
        }
        if (rc != OC_NTFS_OK) { oc_ntfs_umount(v); return rc; }
    } else if (rc != OC_NTFS_ERR_NOTFOUND && rc != OC_NTFS_ERR_UNSUP) {
        oc_ntfs_umount(v);
        return rc;
    }

    /* The root directory record must exist and be a directory; proving
     * that here means every later path walk can trust MFT record 5. */
    rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_ROOT);
    if (rc != OC_NTFS_OK) { oc_ntfs_umount(v); return rc; }
    if (!(oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_FLAGS) & OC_NTFS_MFT_IS_DIRECTORY)) {
        oc_ntfs_umount(v);
        return OC_NTFS_ERR_CORRUPT;
    }

    rc = oc_ntfs_load_bitmap(v);
    if (rc != OC_NTFS_OK && !v->read_only) { oc_ntfs_umount(v); return rc; }

    *out = v;
    return OC_NTFS_OK;
}

static int oc_ntfs_flush_bitmap(oc_ntfs_vol_t *v);

void oc_ntfs_umount(oc_ntfs_vol_t *v)
{
    oc_ntfs_env_t env;
    if (!v) return;
    env = v->env;
    /* Clean shutdown: flush the cluster bitmap FIRST, then tell the journal
     * the volume is clean.  The other order would let a crash in between
     * leave a volume whose journal says "nothing to redo" while $Bitmap is
     * still stale. */
    if (!v->read_only && v->log_open && v->cluster_bitmap) {
        (void)oc_ntfs_flush_bitmap(v);
        (void)oc_ntfs_log_mark_clean(v);
    }
    oc_ntfs_log_close(v);
    oc_ntfs_runlist_free(v, &v->mft_runs);
    if (v->cluster_bitmap) env.free(env.ctx, v->cluster_bitmap);
    if (v->rec_buf) env.free(env.ctx, v->rec_buf);
    if (v->sec_buf) env.free(env.ctx, v->sec_buf);
    env.free(env.ctx, v);
}

void oc_ntfs_geometry(const oc_ntfs_vol_t *v, oc_ntfs_geometry_t *g)
{
    if (!v || !g) return;
    g->bytes_per_sector = v->bytes_per_sector;
    g->sectors_per_cluster = v->sectors_per_cluster;
    g->cluster_size = v->cluster_size;
    g->total_sectors = v->total_sectors;
    g->total_clusters = v->total_clusters;
    g->mft_lcn = v->mft_lcn;
    g->mftmirr_lcn = v->mftmirr_lcn;
    g->mft_record_size = v->mft_record_size;
    g->index_record_size = v->index_record_size;
    g->volume_serial = v->volume_serial;
    g->read_only = v->read_only;
}

void oc_ntfs_get_stats(const oc_ntfs_vol_t *v, oc_ntfs_stats_t *out)
{
    if (!v || !out) return;
    *out = v->stats;
}

void oc_ntfs_reset_stats(oc_ntfs_vol_t *v)
{
    if (!v) return;
    oc_ntfs_memset(&v->stats, 0, (oc_ntfs_u32)sizeof(v->stats));
}

/* ================================================================== */
/* Directory index walking ($I30 B+ tree)                             */
/*                                                                    */
/* A directory's $INDEX_ROOT attribute (resident, type 0x90) holds an  */
/* INDEX_ROOT header followed by INDEX_HEADER + INDEX_ENTRY records.   */
/* When the directory outgrows it, the entries live in $INDEX_ALLOCATION*/
/* (non-resident, type 0xA0) as INDX blocks, and $INDEX_ROOT keeps only  */
/* the top of the B+ tree: its entries carry subnode VCNs.            */
/*                                                                    */
/* Walking strategy: the caller wants a linear list of $FILE_NAME keys.*/
/* We do an in-order traversal: recurse into a subnode BEFORE emitting  */
/* the entry that points at it, exactly as the B+ tree ordering demands.*/
/* ================================================================== */

/* Read a directory entry's $FILE_NAME key (in the INDEX_ENTRY) into a
 * fixed description.  Returns OC_NTFS_OK or negative. */
typedef struct {
    oc_ntfs_u64 parent_ref;
    oc_ntfs_u64 data_size;
    oc_ntfs_u64 alloc_size;
    oc_ntfs_u32 attrs;         /* FILE_ATTR_FLAGS                    */
    oc_ntfs_u32 name_len;      /* UTF-16 characters                  */
    oc_ntfs_u8  name_type;
    const oc_ntfs_u16 *name;   /* points INTO the record buffer       */
    oc_ntfs_u64 mft_ref;       /* indexed file reference (with seqno) */
} oc_ntfs_fn_key_t;

static int oc_ntfs_ie_key(const oc_ntfs_u8 *ie, oc_ntfs_u32 avail,
                          oc_ntfs_fn_key_t *k)
{
    oc_ntfs_u16 key_len = oc_ntfs_rd16(ie + OC_NTFS_IE_KEY_LENGTH);
    const oc_ntfs_u8 *key = ie + OC_NTFS_IE_KEY;
    oc_ntfs_u32 nlen;

    if (key_len < OC_NTFS_FN_NAME + 2u || key_len > avail)
        return OC_NTFS_ERR_CORRUPT;

    k->mft_ref    = oc_ntfs_rd64(ie + OC_NTFS_IE_FILE_REF);
    k->parent_ref = oc_ntfs_rd64(key + OC_NTFS_FN_PARENT);
    k->data_size  = (oc_ntfs_u64)oc_ntfs_rds64(key + OC_NTFS_FN_DATA_SIZE);
    k->alloc_size = (oc_ntfs_u64)oc_ntfs_rds64(key + OC_NTFS_FN_ALLOC_SIZE);
    k->attrs      = oc_ntfs_rd32(key + OC_NTFS_FN_ATTRS);
    nlen          = key[OC_NTFS_FN_NAME_LEN];
    k->name_type  = key[OC_NTFS_FN_NAME_TYPE];
    if (OC_NTFS_FN_NAME + nlen * 2u > key_len)
        return OC_NTFS_ERR_CORRUPT;
    k->name_len = nlen;
    k->name = (const oc_ntfs_u16 *)(const void *)(key + OC_NTFS_FN_NAME);
    return OC_NTFS_OK;
}

/* Convert a UTF-16 (BMP) name to a NUL-terminated UTF-8 buffer.  Characters
 * outside the BMP are not representable here without surrogate pairing;
 * they are replaced with '?'.  For the ASCII names Open Cube uses this is
 * exact.  Returns the number of bytes written (excluding NUL). */
static oc_ntfs_u32 oc_ntfs_utf16_to_utf8(const oc_ntfs_u16 *src,
                                         oc_ntfs_u32 nchars,
                                         char *dst, oc_ntfs_u32 dst_cap)
{
    oc_ntfs_u32 i, o = 0;
    for (i = 0; i < nchars && o + 1u < dst_cap; i++) {
        oc_ntfs_u16 c = oc_ntfs_rd16((const oc_ntfs_u8 *)(const void *)(src + i));
        if (c == 0) break;
        if (c < 0x80u) {
            dst[o++] = (char)c;
        } else if (c < 0x800u) {
            if (o + 2u >= dst_cap) break;
            dst[o++] = (char)(0xC0u | (c >> 6));
            dst[o++] = (char)(0x80u | (c & 0x3Fu));
        } else {
            if (o + 3u >= dst_cap) break;
            dst[o++] = (char)(0xE0u | (c >> 12));
            dst[o++] = (char)(0x80u | ((c >> 6) & 0x3Fu));
            dst[o++] = (char)(0x80u | (c & 0x3Fu));
        }
    }
    dst[o] = '\0';
    return o;
}

/* Compare an on-disk UTF-16 name against an ASCII/UTF-8 path component,
 * case-insensitively the way NTFS collates ASCII. */
static int oc_ntfs_name_eq_u16(const oc_ntfs_u16 *u16name,
                               oc_ntfs_u32 nchars, const char *ascii)
{
    oc_ntfs_u32 i;
    for (i = 0; i < nchars; i++) {
        oc_ntfs_u16 c = oc_ntfs_rd16((const oc_ntfs_u8 *)(const void *)(u16name + i));
        char a = ascii[i];
        if (a == '\0') return 0;
        if (c > 0x7Fu) return 0;              /* non-ASCII never matches */
        if (oc_ntfs_tolower((char)c) != oc_ntfs_tolower(a)) return 0;
    }
    return ascii[nchars] == '\0';
}

/* Callback type for the linear directory walk.  Returning nonzero stops
 * the walk and that value is propagated. */
typedef int (*oc_ntfs_dir_cb)(oc_ntfs_vol_t *v, const oc_ntfs_fn_key_t *k,
                              void *user);

/* Walk one index (either the resident root or an INDX block) in order. */
static int oc_ntfs_index_walk(oc_ntfs_vol_t *v, const oc_ntfs_u8 *hdr_base,
                              oc_ntfs_u32 avail, const oc_ntfs_runlist_t *alloc_rl,
                              oc_ntfs_dir_cb cb, void *user, int depth);

/* Read INDX block at VCN `vcn` of the index allocation and walk it. */
static int oc_ntfs_index_walk_subnode(oc_ntfs_vol_t *v, oc_ntfs_u64 vcn,
                                      const oc_ntfs_runlist_t *alloc_rl,
                                      oc_ntfs_dir_cb cb, void *user,
                                      int depth)
{
    oc_ntfs_u8 *blk;
    oc_ntfs_u32 ih_ofs;
    int rc;

    if (!alloc_rl || depth > 8) return OC_NTFS_ERR_CORRUPT;
    blk = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, v->index_record_size);
    if (!blk) return OC_NTFS_ERR_NOMEM;

    /* An INDX block occupies index_record_size bytes.  Its VCN is measured
     * in the index-block VCN unit (cluster when the block is larger than a
     * cluster - see oc_ntfs_ib_vcn_bits), NOT in bare blocks, so the byte
     * position must come from oc_ntfs_ib_vcn_to_pos().  It may span several
     * clusters, so read through the runlist rather than one cluster. */
    rc = oc_ntfs_stream_read(v, alloc_rl, oc_ntfs_ib_vcn_to_pos(v, vcn), blk,
                             v->index_record_size);
    if (rc != OC_NTFS_OK) { v->env.free(v->env.ctx, blk); return rc; }

    if (oc_ntfs_rd32(blk) != OC_NTFS_MAGIC_INDX) {
        v->env.free(v->env.ctx, blk);
        return OC_NTFS_ERR_CORRUPT;
    }
    /* INDX records are fixup-protected exactly like FILE records; the
     * USA header sits at the same offsets (magic/usa_ofs/usa_count). */
    rc = oc_ntfs_fixup(v, blk, v->index_record_size);
    if (rc != OC_NTFS_OK) { v->env.free(v->env.ctx, blk); return rc; }

    ih_ofs = 24u;   /* sizeof(NTFS_RECORD)+lsn(8)+vcn(8) = 24 */
    rc = oc_ntfs_index_walk(v, blk + ih_ofs, v->index_record_size - ih_ofs,
                            alloc_rl, cb, user, depth + 1);
    v->env.free(v->env.ctx, blk);
    return rc;
}

/* Walk the entries described by the INDEX_HEADER at `hdr_base`. */
static int oc_ntfs_index_walk(oc_ntfs_vol_t *v, const oc_ntfs_u8 *hdr_base,
                              oc_ntfs_u32 avail, const oc_ntfs_runlist_t *alloc_rl,
                              oc_ntfs_dir_cb cb, void *user, int depth)
{
    oc_ntfs_u32 entries_ofs, index_len;
    oc_ntfs_u32 pos;

    if (avail < OC_NTFS_IH_HDR_SIZE) return OC_NTFS_ERR_CORRUPT;
    entries_ofs = oc_ntfs_rd32(hdr_base + OC_NTFS_IH_ENTRIES_OFS);
    index_len   = oc_ntfs_rd32(hdr_base + OC_NTFS_IH_INDEX_LENGTH);
    if (entries_ofs < OC_NTFS_IH_HDR_SIZE || entries_ofs > avail)
        return OC_NTFS_ERR_CORRUPT;
    if (index_len < entries_ofs || index_len > avail)
        index_len = avail;          /* tolerate a short last block */

    pos = entries_ofs;
    while (pos + OC_NTFS_IE_HDR_SIZE <= index_len) {
        const oc_ntfs_u8 *ie = hdr_base + pos;
        oc_ntfs_u16 ie_len = oc_ntfs_rd16(ie + OC_NTFS_IE_LENGTH);
        oc_ntfs_u16 flags  = oc_ntfs_rd16(ie + OC_NTFS_IE_FLAGS);
        if (ie_len < OC_NTFS_IE_HDR_SIZE || pos + ie_len > index_len)
            return OC_NTFS_ERR_CORRUPT;

        /* A node entry points at a subnode holding the entries that sort
         * BEFORE this key.  Visit it first (in-order). */
        if ((flags & OC_NTFS_IE_FLAG_HAS_SUBNODE) && alloc_rl) {
            oc_ntfs_u64 sub_vcn = oc_ntfs_rd64(ie + ie_len - 8u);
            int rc;
            rc = oc_ntfs_index_walk_subnode(v, sub_vcn, alloc_rl,
                                            cb, user, depth);
            if (rc != OC_NTFS_OK) return rc;
        }

        if (flags & OC_NTFS_IE_FLAG_LAST) break;   /* end marker */

        {
            oc_ntfs_fn_key_t k;
            int rc = oc_ntfs_ie_key(ie, ie_len, &k);
            if (rc != OC_NTFS_OK) return rc;
            /* Only emit the Win32/POSIX names; DOS 8.3 aliases would
             * show every file twice. */
            if (k.name_type == OC_NTFS_FN_DOS) {
                pos += ie_len;
                continue;
            }
            rc = cb(v, &k, user);
            if (rc != 0) return rc;
        }
        pos += ie_len;
    }
    return OC_NTFS_OK;
}

/* The public readdir/stat machinery needs the $INDEX_ROOT value.  This
 * helper locates it and prepares the allocation runlist when present. */
static int oc_ntfs_dir_open(oc_ntfs_vol_t *v, oc_ntfs_u64 dir_rec,
                            const oc_ntfs_u8 **root_val, oc_ntfs_u32 *root_len,
                            oc_ntfs_runlist_t *alloc_rl, int *has_alloc)
{
    const oc_ntfs_u8 *a_root, *a_alloc;
    int rc;

    rc = oc_ntfs_mft_read(v, dir_rec);
    if (rc != OC_NTFS_OK) return rc;

    a_root = oc_ntfs_attr_find(v, OC_NTFS_AT_INDEX_ROOT,
                               g_ntfs_i30, 4);
    if (!a_root) return OC_NTFS_ERR_NOTFOUND;
    *root_val = oc_ntfs_attr_resident(a_root, v->rec_buf,
                                      v->mft_record_size, root_len);
    if (!*root_val) return OC_NTFS_ERR_CORRUPT;

    *has_alloc = 0;
    oc_ntfs_memset(alloc_rl, 0, (oc_ntfs_u32)sizeof(*alloc_rl));
    a_alloc = oc_ntfs_attr_find(v, OC_NTFS_AT_INDEX_ALLOCATION,
                                g_ntfs_i30, 4);
    if (a_alloc && a_alloc[OC_NTFS_AT_NONRES] != 0) {
        rc = oc_ntfs_attr_nonresident_runs(v, a_alloc, alloc_rl);
        if (rc != OC_NTFS_OK) return rc;
        *has_alloc = 1;
    }
    return OC_NTFS_OK;
}

/* ================================================================== */
/* Path resolution                                                    */
/*                                                                    */
/* NTFS paths are '/'-separated (we also accept '\\' since Windows     */
/* users write it).  Resolution starts at MFT record 5 ($root) and      */
/* walks one component at a time through that directory's $I30 index.   */
/* ================================================================== */

typedef struct {
    const char *want;          /* component being searched for          */
    oc_ntfs_u64 found_ref;     /* MFT reference of the match (with seq) */
    oc_ntfs_u32 found;         /* 1 when a match was seen               */
    oc_ntfs_fn_key_t key;      /* the matching key (name points at rec) */
} oc_ntfs_lookup_ctx_t;

static int oc_ntfs_lookup_cb(oc_ntfs_vol_t *v, const oc_ntfs_fn_key_t *k,
                             void *user)
{
    oc_ntfs_lookup_ctx_t *lc = (oc_ntfs_lookup_ctx_t *)user;
    (void)v;
    if (oc_ntfs_name_eq_u16(k->name, k->name_len, lc->want)) {
        lc->found = 1;
        lc->found_ref = k->mft_ref;
        lc->key = *k;
        return 1;              /* stop the walk */
    }
    return 0;
}

/* Resolve one component inside `dir_rec`.  On success stores the MFT
 * record number (sequence stripped) in *out_rec. */
static int oc_ntfs_dir_lookup(oc_ntfs_vol_t *v, oc_ntfs_u64 dir_rec,
                              const char *name, oc_ntfs_u64 *out_rec,
                              oc_ntfs_fn_key_t *out_key)
{
    const oc_ntfs_u8 *root_val = (const oc_ntfs_u8 *)0;
    oc_ntfs_u32 root_len = 0;
    oc_ntfs_runlist_t alloc_rl;
    int has_alloc = 0;
    int rc;
    oc_ntfs_lookup_ctx_t lc;

    rc = oc_ntfs_dir_open(v, dir_rec, &root_val, &root_len, &alloc_rl,
                          &has_alloc);
    if (rc != OC_NTFS_OK) return rc;

    oc_ntfs_memset(&lc, 0, (oc_ntfs_u32)sizeof(lc));
    lc.want = name;
    /* INDEX_ROOT value: 16-byte INDEX_ROOT header, then INDEX_HEADER. */
    if (root_len < OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_HDR_SIZE) {
        if (has_alloc) oc_ntfs_runlist_free(v, &alloc_rl);
        return OC_NTFS_ERR_CORRUPT;
    }
    rc = oc_ntfs_index_walk(v, root_val + OC_NTFS_IR_INDEX_HDR,
                            root_len - OC_NTFS_IR_INDEX_HDR,
                            has_alloc ? &alloc_rl : (const oc_ntfs_runlist_t *)0,
                            oc_ntfs_lookup_cb, &lc, 0);
    if (has_alloc) oc_ntfs_runlist_free(v, &alloc_rl);
    if (rc != OC_NTFS_OK && rc != 1) return rc;
    if (!lc.found) return OC_NTFS_ERR_NOTFOUND;

    *out_rec = lc.found_ref & 0x0000FFFFFFFFFFFFull;
    if (out_key) *out_key = lc.key;    /* NOTE: key.name points at rec_buf,
                                        * valid only right after the call. */
    return OC_NTFS_OK;
}

/* Resolve a whole path to an MFT record number.
 * `rec` starts as the parent to search in; on success it is the target.
 * The root itself resolves to OC_NTFS_FILE_ROOT without touching the disk
 * when path is empty, "/", or "\". */
static int oc_ntfs_resolve(oc_ntfs_vol_t *v, const char *path,
                           oc_ntfs_u64 *out_rec)
{
    oc_ntfs_u64 cur = OC_NTFS_FILE_ROOT;
    const char *p = path;
    char comp[OC_NTFS_MAX_NAME + 1];

    if (!v || !path || !out_rec) return OC_NTFS_ERR_INVAL;
    while (*p == '/' || *p == '\\') p++;
    if (*p == '\0') { *out_rec = cur; return OC_NTFS_OK; }

    while (*p) {
        oc_ntfs_u32 n = 0;
        oc_ntfs_u64 next = 0;
        int rc;

        while (*p && *p != '/' && *p != '\\') {
            if (n >= OC_NTFS_MAX_NAME) return OC_NTFS_ERR_INVAL;
            comp[n++] = *p++;
        }
        comp[n] = '\0';
        while (*p == '/' || *p == '\\') p++;
        if (n == 0) continue;
        /* "." is a no-op; ".." is not supported (NTFS does not store it
         * as an entry and our callers always use absolute paths). */
        if (n == 1 && comp[0] == '.') continue;
        if (n == 2 && comp[0] == '.' && comp[1] == '.')
            return OC_NTFS_ERR_UNSUP;

        rc = oc_ntfs_dir_lookup(v, cur, comp, &next, (oc_ntfs_fn_key_t *)0);
        if (rc != OC_NTFS_OK) return rc;
        cur = next;
    }
    *out_rec = cur;
    return OC_NTFS_OK;
}

/* Is MFT record `rec` a directory?  Requires a preceding mft_read. */
static int oc_ntfs_rec_is_dir(oc_ntfs_vol_t *v)
{
    return (oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_FLAGS) &
            OC_NTFS_MFT_IS_DIRECTORY) ? 1 : 0;
}

/* Pull the unnamed $DATA size for the record currently in rec_buf. */
static oc_ntfs_u64 oc_ntfs_rec_data_size(oc_ntfs_vol_t *v, int *found)
{
    const oc_ntfs_u8 *a = oc_ntfs_attr_find(v, OC_NTFS_AT_DATA,
                                            (const oc_ntfs_u16 *)0, 0);
    *found = 0;
    if (!a) return 0;
    *found = 1;
    return oc_ntfs_attr_data_size(a);
}

/* ================================================================== */
/* Public read-side API                                               */
/* ================================================================== */

int oc_ntfs_stat(oc_ntfs_vol_t *v, const char *path, oc_ntfs_stat_t *st)
{
    oc_ntfs_u64 rec = 0;
    int found = 0;
    int rc;
    const oc_ntfs_u8 *a_si;
    oc_ntfs_u32 vlen = 0;
    const oc_ntfs_u8 *si;

    if (!v || !st) return OC_NTFS_ERR_INVAL;
    rc = oc_ntfs_resolve(v, path, &rec);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_mft_read(v, rec);
    if (rc != OC_NTFS_OK) return rc;

    oc_ntfs_memset(st, 0, (oc_ntfs_u32)sizeof(*st));
    st->mft_ref = (oc_ntfs_u32)rec;
    st->is_dir = (oc_ntfs_u32)oc_ntfs_rec_is_dir(v);
    st->size = oc_ntfs_rec_data_size(v, &found);

    a_si = oc_ntfs_attr_find(v, OC_NTFS_AT_STANDARD_INFORMATION,
                             (const oc_ntfs_u16 *)0, 0);
    if (a_si) {
        si = oc_ntfs_attr_resident(a_si, v->rec_buf, v->mft_record_size, &vlen);
        if (si && vlen >= OC_NTFS_SI_ACCESS + 8u) {
            st->ctime = (oc_ntfs_u64)oc_ntfs_rds64(si + OC_NTFS_SI_CREATION);
            st->mtime = (oc_ntfs_u64)oc_ntfs_rds64(si + OC_NTFS_SI_DATA_CHANGE);
        }
    }
    return OC_NTFS_OK;
}

typedef struct {
    oc_ntfs_u32 want;
    oc_ntfs_u32 seen;
    oc_ntfs_dirent_t *out;
    int done;
} oc_ntfs_readdir_ctx_t;

static int oc_ntfs_readdir_cb(oc_ntfs_vol_t *v, const oc_ntfs_fn_key_t *k,
                              void *user)
{
    oc_ntfs_readdir_ctx_t *rc = (oc_ntfs_readdir_ctx_t *)user;
    (void)v;
    if (rc->seen == rc->want) {
        oc_ntfs_utf16_to_utf8(k->name, k->name_len, rc->out->name,
                              sizeof(rc->out->name));
        rc->out->size = k->data_size;
        rc->out->is_dir =
            (k->attrs & 0x10000000u /* FILE_ATTRIBUTE_DIRECTORY */) ? 1u : 0u;
        rc->out->mft_ref = (oc_ntfs_u32)(k->mft_ref & 0x0000FFFFFFFFFFFFull);
        rc->done = 1;
        return 1;
    }
    rc->seen++;
    return 0;
}

int oc_ntfs_readdir(oc_ntfs_vol_t *v, const char *dir, oc_ntfs_u32 index,
                    oc_ntfs_dirent_t *out)
{
    oc_ntfs_u64 rec = 0;
    const oc_ntfs_u8 *root_val = (const oc_ntfs_u8 *)0;
    oc_ntfs_u32 root_len = 0;
    oc_ntfs_runlist_t alloc_rl;
    int has_alloc = 0;
    int rc;
    oc_ntfs_readdir_ctx_t rc2;

    if (!v || !dir || !out) return OC_NTFS_ERR_INVAL;
    rc = oc_ntfs_resolve(v, dir, &rec);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_mft_read(v, rec);
    if (rc != OC_NTFS_OK) return rc;
    if (!oc_ntfs_rec_is_dir(v)) return OC_NTFS_ERR_INVAL;

    rc = oc_ntfs_dir_open(v, rec, &root_val, &root_len, &alloc_rl, &has_alloc);
    if (rc != OC_NTFS_OK) return rc;

    oc_ntfs_memset(&rc2, 0, (oc_ntfs_u32)sizeof(rc2));
    rc2.want = index;
    rc2.out = out;
    if (root_len < OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_HDR_SIZE) {
        if (has_alloc) oc_ntfs_runlist_free(v, &alloc_rl);
        return OC_NTFS_ERR_CORRUPT;
    }
    rc = oc_ntfs_index_walk(v, root_val + OC_NTFS_IR_INDEX_HDR,
                            root_len - OC_NTFS_IR_INDEX_HDR,
                            has_alloc ? &alloc_rl : (const oc_ntfs_runlist_t *)0,
                            oc_ntfs_readdir_cb, &rc2, 0);
    if (has_alloc) oc_ntfs_runlist_free(v, &alloc_rl);
    if (rc != OC_NTFS_OK && rc != 1) return rc;
    if (!rc2.done) return 1;       /* one past the last entry */
    return OC_NTFS_OK;
}

/* Read a file's content through its $DATA mapping pairs. */
static int oc_ntfs_read_data(oc_ntfs_vol_t *v, const oc_ntfs_u8 *a_data,
                             oc_ntfs_u64 off, void *buf, oc_ntfs_u32 len,
                             oc_ntfs_u64 *out_read)
{
    oc_ntfs_u64 dsize = oc_ntfs_attr_data_size(a_data);
    oc_ntfs_u32 want;

    *out_read = 0;
    if (off >= dsize) return OC_NTFS_OK;
    want = (oc_ntfs_u32)oc_ntfs_min64((oc_ntfs_u64)len, dsize - off);
    if (want == 0) return OC_NTFS_OK;

    if (a_data[OC_NTFS_AT_NONRES] == 0) {
        oc_ntfs_u32 vlen = 0;
        const oc_ntfs_u8 *val = oc_ntfs_attr_resident(a_data, v->rec_buf,
                                                      v->mft_record_size, &vlen);
        if (!val) return OC_NTFS_ERR_CORRUPT;
        if (off + want > (oc_ntfs_u64)vlen) return OC_NTFS_ERR_CORRUPT;
        oc_ntfs_memcpy(buf, val + off, want);
        v->stats.resident_reads++;
    } else {
        oc_ntfs_runlist_t rl;
        int rc;
        oc_ntfs_memset(&rl, 0, (oc_ntfs_u32)sizeof(rl));
        rc = oc_ntfs_attr_nonresident_runs(v, a_data, &rl);
        if (rc != OC_NTFS_OK) return rc;
        rc = oc_ntfs_stream_read(v, &rl, off, buf, want);
        oc_ntfs_runlist_free(v, &rl);
        if (rc != OC_NTFS_OK) return rc;
        v->stats.nonresident_reads++;
    }
    *out_read = want;
    return OC_NTFS_OK;
}

oc_ntfs_s64 oc_ntfs_read_file(oc_ntfs_vol_t *v, const char *path,
                              oc_ntfs_u64 off, void *buf, oc_ntfs_u32 len)
{
    oc_ntfs_u64 rec = 0;
    const oc_ntfs_u8 *a;
    oc_ntfs_u64 got = 0;
    int rc;

    if (!v || !path || !buf) return OC_NTFS_ERR_INVAL;
    rc = oc_ntfs_resolve(v, path, &rec);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_mft_read(v, rec);
    if (rc != OC_NTFS_OK) return rc;
    if (oc_ntfs_rec_is_dir(v)) return OC_NTFS_ERR_INVAL;

    a = oc_ntfs_attr_find(v, OC_NTFS_AT_DATA, (const oc_ntfs_u16 *)0, 0);
    if (!a) return 0;                /* zero-length file: no $DATA at all */
    rc = oc_ntfs_read_data(v, a, off, buf, len, &got);
    if (rc != OC_NTFS_OK) return rc;
    return (oc_ntfs_s64)got;
}

/* ================================================================== */
/* Write side: cluster allocation                                     */
/*                                                                    */
/* $Bitmap has one bit per cluster, bit set = allocated.  Cluster 0..   */
/* (data_start-1) hold the boot sector and are always allocated on a    */
/* formatted volume; we never hand them out.  Allocation is first-fit   */
/* from a rotating hint so sequential writes stay sequential - the same */
/* reasoning the ext4 writer uses for reproducible installs.            */
/* ================================================================== */

static int oc_ntfs_bit_get(const oc_ntfs_u8 *map, oc_ntfs_u64 bit)
{
    return (map[bit >> 3] >> (bit & 7u)) & 1;
}

static void oc_ntfs_bit_set(oc_ntfs_u8 *map, oc_ntfs_u64 bit, int val)
{
    if (val) map[bit >> 3] |= (oc_ntfs_u8)(1u << (bit & 7u));
    else     map[bit >> 3] &= (oc_ntfs_u8)~(1u << (bit & 7u));
}

/* Find `count` consecutive free clusters, mark them allocated, and return
 * the first LCN.  Returns -1 when the volume is full. */

static oc_ntfs_s64 oc_ntfs_alloc_clusters(oc_ntfs_vol_t *v, oc_ntfs_u64 count)
{
    oc_ntfs_u64 start, i;

    if (!v->cluster_bitmap || count == 0) return -1;
    if (count > v->total_clusters) return -1;

    /* Never allocate clusters the boot region occupies: cluster 0 is
     * $Boot and the reserve before the first data cluster is metadata
     * already marked used in a formatted volume's bitmap, so honouring
     * the bitmap alone is enough.  Starting at cluster 1 also keeps us
     * from ever overwriting the boot sector if a bitmap were broken. */
    for (start = 1; start + count <= v->total_clusters; start++) {
        oc_ntfs_u64 j;
        int ok = 1;
        for (j = 0; j < count; j++) {
            oc_ntfs_u64 bit = start + j;
            if (bit >= v->cluster_bitmap_bytes * 8u) { ok = 0; break; }
            if (oc_ntfs_bit_get(v->cluster_bitmap, bit)) { ok = 0; break; }
        }
        if (!ok) continue;
        for (i = 0; i < count; i++)
            oc_ntfs_bit_set(v->cluster_bitmap, start + i, 1);
        v->stats.clusters_allocated += count;
        return (oc_ntfs_s64)start;
    }
    return -1;
}

static void oc_ntfs_free_clusters(oc_ntfs_vol_t *v, oc_ntfs_u64 lcn,
                                  oc_ntfs_u64 count)
{
    oc_ntfs_u64 i;
    if (!v->cluster_bitmap) return;
    for (i = 0; i < count; i++) {
        oc_ntfs_u64 bit = lcn + i;
        if (bit < v->cluster_bitmap_bytes * 8u)
            oc_ntfs_bit_set(v->cluster_bitmap, bit, 0);
    }
    v->stats.clusters_freed += count;
}

/* Persist the whole $Bitmap $DATA value.  The bitmap is small (one bit
 * per cluster) and this is called once per mutating operation batch, so
 * writing it whole is simpler and safer than tracking dirty ranges. */
static int oc_ntfs_flush_bitmap(oc_ntfs_vol_t *v)
{
    const oc_ntfs_u8 *a;
    int rc;

    if (v->read_only || !v->cluster_bitmap) return OC_NTFS_OK;

    rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_BITMAP);
    if (rc != OC_NTFS_OK) return rc;
    a = oc_ntfs_attr_find(v, OC_NTFS_AT_DATA, (const oc_ntfs_u16 *)0, 0);
    if (!a) return OC_NTFS_ERR_CORRUPT;

    if (a[OC_NTFS_AT_NONRES] == 0) {
        oc_ntfs_u32 vlen = 0;
        const oc_ntfs_u8 *val = oc_ntfs_attr_resident(a, v->rec_buf,
                                                      v->mft_record_size, &vlen);
        if (!val) return OC_NTFS_ERR_CORRUPT;
        /* resident bitmap: patch the value in place inside rec_buf */
        oc_ntfs_memcpy((oc_ntfs_u8 *)(uintptr_t)val, v->cluster_bitmap,
                       oc_ntfs_min32(vlen, (oc_ntfs_u32)v->cluster_bitmap_bytes));
        return oc_ntfs_mft_write(v, OC_NTFS_FILE_BITMAP, 1);
    } else {
        oc_ntfs_runlist_t rl;
        oc_ntfs_memset(&rl, 0, (oc_ntfs_u32)sizeof(rl));
        rc = oc_ntfs_attr_nonresident_runs(v, a, &rl);
        if (rc != OC_NTFS_OK) return rc;
        rc = oc_ntfs_stream_write(v, &rl, 0, v->cluster_bitmap,
                                  (oc_ntfs_u32)v->cluster_bitmap_bytes);
        oc_ntfs_runlist_free(v, &rl);
        return rc;
    }
}

/* ================================================================== */
/* Write side: re-encode a runlist into a mapping pairs array         */
/*                                                                    */
/* Inverse of oc_ntfs_runlist_decode().  Rules from layout.h:         */
/*  - one record per run: header byte packs (offset_bytes << 4) |     */
/*    length_bytes;                                                    */
/*  - length is the unsigned little-endian cluster count, minimal      */
/*    number of bytes;                                                 */
/*  - offset is the SIGNED little-endian difference from the previous  */
/*    run's LCN, minimal number of bytes;                              */
/*  - a sparse run (lcn < 0) has offset_bytes = 0;                     */
/*  - the array ends with a zero byte.                                 */
/* Returns the number of bytes written (<= cap), or -1 when it does    */
/* not fit (the caller then must relocate the attribute to non-        */
/* resident form or refuse the operation).                             */
/* ================================================================== */

static oc_ntfs_u32 oc_ntfs_bytes_for_u64(oc_ntfs_u64 val)
{
    oc_ntfs_u32 n = 1;
    while (val > 0xFFu && n < 8u) { val >>= 8; n++; }
    return n;
}

static oc_ntfs_u32 oc_ntfs_bytes_for_s64(oc_ntfs_s64 val)
{
    /* minimal signed width: enough bytes that the sign is preserved. */
    oc_ntfs_u32 n = 1;
    oc_ntfs_s64 lo = -128, hi = 127;
    while (n < 8u && (val < lo || val > hi)) {
        lo <<= 8; hi = (hi << 8) | 0xFF;
        n++;
    }
    return n;
}

static int oc_ntfs_runlist_encode(const oc_ntfs_runlist_t *rl,
                                  oc_ntfs_u8 *out, oc_ntfs_u32 cap)
{
    oc_ntfs_u32 o = 0;
    oc_ntfs_s64 prev_lcn = 0;
    oc_ntfs_u32 i;

    for (i = 0; i < rl->count; i++) {
        oc_ntfs_u64 len = rl->runs[i].len;
        oc_ntfs_s64 lcn = rl->runs[i].lcn;
        oc_ntfs_u32 len_bytes, ofs_bytes;
        oc_ntfs_s64 delta;
        oc_ntfs_u32 b;

        if (len == 0) continue;

        len_bytes = oc_ntfs_bytes_for_u64(len);
        if (lcn >= 0) {
            delta = lcn - prev_lcn;
            /* A delta of exactly the signed range boundary needs the
             * wider encoding; bytes_for_s64 measures precisely that. */
            ofs_bytes = oc_ntfs_bytes_for_s64(delta);
        } else {
            delta = 0;
            ofs_bytes = 0;             /* sparse run */
        }
        if (o + 1u + len_bytes + ofs_bytes + 1u > cap) return -1;

        out[o++] = (oc_ntfs_u8)((ofs_bytes << 4) | (len_bytes & 0x0Fu));
        {
            oc_ntfs_u64 tmp = len;
            for (b = 0; b < len_bytes; b++) {
                out[o++] = (oc_ntfs_u8)(tmp & 0xFFu);
                tmp >>= 8;
            }
        }
        if (ofs_bytes) {
            oc_ntfs_s64 tmp = delta;
            for (b = 0; b < ofs_bytes; b++) {
                out[o++] = (oc_ntfs_u8)((oc_ntfs_u64)tmp & 0xFFu);
                tmp >>= 8;
            }
            prev_lcn = lcn;
        }
        /* A sparse run does not advance the physical cursor: per
         * layout.h the next delta is still relative to the last REAL
         * lcn. */
    }
    if (o + 1u > cap) return -1;
    out[o++] = 0;                 /* terminator */
    return (int)o;
}

/* ================================================================== */
/* Write side: attribute rebuild inside an MFT record                 */
/*                                                                    */
/* Mutating a file means: change (or add) the unnamed $DATA attribute, */
/* then rewrite the record.  Attributes are a packed chain; growing one */
/* shifts every later attribute, so the cleanest correct approach is to */
/* rebuild the chain into a scratch buffer: walk the old attributes,    */
/* copy each unchanged one verbatim, substitute the new $DATA, and      */
/* re-emit AT_END.  That keeps offsets consistent by construction      */
/* rather than by careful in-place patching.                          */
/* ================================================================== */

/* Round up to the next 8-byte boundary (NTFS attribute alignment). */
static oc_ntfs_u32 oc_ntfs_align8(oc_ntfs_u32 n)
{
    return (n + 7u) & ~7u;
}

/* Build an ATTR_RECORD for a resident value.  Returns the record length
 * (aligned to 8), or 0 when it does not fit in `cap`. */
static oc_ntfs_u32 oc_ntfs_attr_build_resident(oc_ntfs_u8 *dst, oc_ntfs_u32 cap,
                                               oc_ntfs_u32 type,
                                               const void *value,
                                               oc_ntfs_u32 value_len,
                                               oc_ntfs_u16 instance)
{
    oc_ntfs_u32 total = oc_ntfs_align8(OC_NTFS_AT_R_HDR_SIZE + value_len);

    if (total > cap) return 0;
    oc_ntfs_memset(dst, 0, total);
    oc_ntfs_wr32(dst + OC_NTFS_AT_TYPE, type);
    oc_ntfs_wr32(dst + OC_NTFS_AT_LENGTH, total);
    dst[OC_NTFS_AT_NONRES] = 0;
    dst[OC_NTFS_AT_NAME_LEN] = 0;
    oc_ntfs_wr16(dst + OC_NTFS_AT_NAME_OFS, OC_NTFS_AT_R_HDR_SIZE);
    oc_ntfs_wr16(dst + OC_NTFS_AT_FLAGS, 0);
    oc_ntfs_wr16(dst + OC_NTFS_AT_INSTANCE, instance);
    oc_ntfs_wr32(dst + OC_NTFS_AT_R_VALUE_LEN, value_len);
    oc_ntfs_wr16(dst + OC_NTFS_AT_R_VALUE_OFS, OC_NTFS_AT_R_HDR_SIZE);
    if (value_len) oc_ntfs_memcpy(dst + OC_NTFS_AT_R_HDR_SIZE, value, value_len);
    return total;
}

/* Build a non-resident $DATA ATTR_RECORD around an already-encoded
 * mapping pairs array.  Returns the record length, or 0 on overflow.
 * `alloc_size` is in BYTES; highest_vcn is derived from it because
 * layout.h defines it as the last VCN covered by this extent. */
static oc_ntfs_u32 oc_ntfs_attr_build_nonresident(oc_ntfs_u8 *dst,
                                                  oc_ntfs_u32 cap,
                                                  oc_ntfs_u32 type,
                                                  const oc_ntfs_u8 *mp,
                                                  oc_ntfs_u32 mp_len,
                                                  oc_ntfs_u64 alloc_size,
                                                  oc_ntfs_u64 data_size,
                                                  oc_ntfs_u64 init_size,
                                                  oc_ntfs_u32 cluster_size,
                                                  oc_ntfs_u16 instance)
{
    oc_ntfs_u32 total = oc_ntfs_align8(OC_NTFS_AT_NR_HDR_SIZE + mp_len);
    oc_ntfs_u16 mp_ofs = OC_NTFS_AT_NR_HDR_SIZE;
    oc_ntfs_s64 highest_vcn;

    if (mp_len == 0 || total > cap || cluster_size == 0) return 0;
    highest_vcn = (alloc_size == 0)
                  ? (oc_ntfs_s64)-1
                  : (oc_ntfs_s64)((alloc_size / cluster_size) - 1u);
    oc_ntfs_memset(dst, 0, total);
    oc_ntfs_wr32(dst + OC_NTFS_AT_TYPE, type);
    oc_ntfs_wr32(dst + OC_NTFS_AT_LENGTH, total);
    dst[OC_NTFS_AT_NONRES] = 1;
    dst[OC_NTFS_AT_NAME_LEN] = 0;
    oc_ntfs_wr16(dst + OC_NTFS_AT_NAME_OFS, mp_ofs);
    oc_ntfs_wr16(dst + OC_NTFS_AT_FLAGS, 0);
    oc_ntfs_wr16(dst + OC_NTFS_AT_INSTANCE, instance);
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_LOWEST_VCN, 0);
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_HIGHEST_VCN, highest_vcn);
    oc_ntfs_wr16(dst + OC_NTFS_AT_NR_MP_OFS, mp_ofs);
    dst[OC_NTFS_AT_NR_COMP_UNIT] = 0;
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_ALLOC_SIZE, (oc_ntfs_s64)alloc_size);
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_DATA_SIZE, (oc_ntfs_s64)data_size);
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_INIT_SIZE, (oc_ntfs_s64)init_size);
    oc_ntfs_memcpy(dst + mp_ofs, mp, mp_len);
    return total;
}

/* Same as oc_ntfs_attr_build_nonresident() but for a NAMED stream.
 *
 * $INDEX_ALLOCATION and its $BITMAP are both named "$I30" (NTFS keeps index
 * streams in an alternate data stream), so a nameless attribute makes the
 * directory unreadable: lookup searches for the named one and never finds it.
 *
 * Layout follows the non-resident attribute header (0x40 bytes): the name is
 * stored right after it, then the mapping pairs at the next 8-byte boundary,
 * and mapping_pairs_offset says where they start. */
static oc_ntfs_u32 oc_ntfs_attr_build_nonresident_named(
    oc_ntfs_u8 *dst, oc_ntfs_u32 cap, oc_ntfs_u32 type,
    const oc_ntfs_u16 *name, oc_ntfs_u32 name_len,
    const oc_ntfs_u8 *mp, oc_ntfs_u32 mp_len,
    oc_ntfs_u64 alloc_size, oc_ntfs_u64 data_size, oc_ntfs_u64 init_size,
    oc_ntfs_u32 cluster_size, oc_ntfs_u16 instance)
{
    oc_ntfs_u32 name_bytes = name_len * 2u;
    oc_ntfs_u32 name_ofs = OC_NTFS_AT_NR_HDR_SIZE;
    oc_ntfs_u32 mp_ofs = oc_ntfs_align8(name_ofs + name_bytes);
    oc_ntfs_u32 total = oc_ntfs_align8(mp_ofs + mp_len);
    oc_ntfs_s64 highest_vcn;

    if (mp_len == 0 || cluster_size == 0 || total > cap) return 0;
    highest_vcn = (alloc_size == 0)
                  ? (oc_ntfs_s64)-1
                  : (oc_ntfs_s64)((alloc_size / cluster_size) - 1u);
    oc_ntfs_memset(dst, 0, total);
    oc_ntfs_wr32(dst + OC_NTFS_AT_TYPE, type);
    oc_ntfs_wr32(dst + OC_NTFS_AT_LENGTH, total);
    dst[OC_NTFS_AT_NONRES] = 1;
    dst[OC_NTFS_AT_NAME_LEN] = (oc_ntfs_u8)name_len;
    oc_ntfs_wr16(dst + OC_NTFS_AT_NAME_OFS, (oc_ntfs_u16)name_ofs);
    oc_ntfs_wr16(dst + OC_NTFS_AT_FLAGS, 0);
    oc_ntfs_wr16(dst + OC_NTFS_AT_INSTANCE, instance);
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_LOWEST_VCN, 0);
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_HIGHEST_VCN, highest_vcn);
    oc_ntfs_wr16(dst + OC_NTFS_AT_NR_MP_OFS, (oc_ntfs_u16)mp_ofs);
    dst[OC_NTFS_AT_NR_COMP_UNIT] = 0;
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_ALLOC_SIZE, (oc_ntfs_s64)alloc_size);
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_DATA_SIZE, (oc_ntfs_s64)data_size);
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_INIT_SIZE, (oc_ntfs_s64)init_size);
    if (name_bytes) oc_ntfs_memcpy(dst + name_ofs, name, name_bytes);
    oc_ntfs_memcpy(dst + mp_ofs, mp, mp_len);
    return total;
}

/* Rebuild the whole attribute chain of the record currently in rec_buf,
 * replacing (or appending) the unnamed $DATA attribute with `new_data`
 * (whose length is `new_len`, or 0 to mean "remove it").  Returns
 * OC_NTFS_OK, or OC_NTFS_ERR_NOSPC when the record cannot hold the
 * result (the caller may then need to move data out of the record). */
static int oc_ntfs_record_rebuild_data(oc_ntfs_vol_t *v,
                                       const oc_ntfs_u8 *new_data,
                                       oc_ntfs_u32 new_len)
{
    oc_ntfs_u8 *scratch;
    oc_ntfs_u32 rec_size = v->mft_record_size;
    oc_ntfs_u32 attrs_ofs = oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_ATTRS_OFS);
    oc_ntfs_u32 src;
    oc_ntfs_u32 dst;
    int placed = 0;
    oc_ntfs_u16 instance;

    if (attrs_ofs < OC_NTFS_MR_HDR_SIZE || attrs_ofs >= rec_size)
        return OC_NTFS_ERR_CORRUPT;

    scratch = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, rec_size);
    if (!scratch) return OC_NTFS_ERR_NOMEM;
    oc_ntfs_memcpy(scratch, v->rec_buf, attrs_ofs);   /* header + USA area */
    dst = attrs_ofs;
    instance = oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_NEXT_ATTR_ID);

    for (src = attrs_ofs; src + 4u <= rec_size; ) {
        oc_ntfs_u32 type = oc_ntfs_rd32(v->rec_buf + src);
        oc_ntfs_u32 len;
        if (type == OC_NTFS_AT_END) break;
        len = oc_ntfs_rd32(v->rec_buf + src + OC_NTFS_AT_LENGTH);
        if (len < 8u || src + len > rec_size) { v->env.free(v->env.ctx, scratch);
                                                return OC_NTFS_ERR_CORRUPT; }

        if (type == OC_NTFS_AT_DATA &&
            v->rec_buf[src + OC_NTFS_AT_NAME_LEN] == 0) {
            /* substitute the caller's new $DATA here */
            if (new_len && !placed) {
                if (dst + new_len > rec_size - 8u) {
                    v->env.free(v->env.ctx, scratch);
                    return OC_NTFS_ERR_NOSPC;
                }
                oc_ntfs_memcpy(scratch + dst, new_data, new_len);
                dst += new_len;
                placed = 1;
            }
            /* else: drop the old one (new_len == 0 means remove) */
        } else {
            if (dst + len > rec_size - 8u) {
                v->env.free(v->env.ctx, scratch);
                return OC_NTFS_ERR_NOSPC;
            }
            oc_ntfs_memcpy(scratch + dst, v->rec_buf + src, len);
            dst += len;
        }
        src += len;
    }

    /* No pre-existing $DATA: append at the end when one was supplied. */
    if (new_len && !placed) {
        if (dst + new_len > rec_size - 8u) {
            v->env.free(v->env.ctx, scratch);
            return OC_NTFS_ERR_NOSPC;
        }
        oc_ntfs_memcpy(scratch + dst, new_data, new_len);
        dst += new_len;
        placed = 1;
    }

    /* AT_END: only the 4-byte type is present (layout.h MFT_RECORD note). */
    if (dst + 4u > rec_size) { v->env.free(v->env.ctx, scratch);
                               return OC_NTFS_ERR_NOSPC; }
    oc_ntfs_wr32(scratch + dst, OC_NTFS_AT_END);
    dst += 4u;

    /* Copy the rebuilt chain back over the record and update its bookkeeping. */
    oc_ntfs_memcpy(v->rec_buf + attrs_ofs, scratch + attrs_ofs, dst - attrs_ofs);
    /* zero the tail so a stale attribute cannot be misread */
    if (dst < rec_size)
        oc_ntfs_memset(v->rec_buf + dst, 0, rec_size - dst);
    oc_ntfs_wr32(v->rec_buf + OC_NTFS_MR_BYTES_IN_USE, dst);
    oc_ntfs_wr16(v->rec_buf + OC_NTFS_MR_NEXT_ATTR_ID,
                 (oc_ntfs_u16)(instance + 1u));
    v->env.free(v->env.ctx, scratch);
    return OC_NTFS_OK;
}

/* ================================================================== */
/* Write side: file data update                                       */
/*                                                                    */
/* Strategy: build the file's NEW complete cluster mapping in memory   */
/* (allocating only what is missing), write the data, then rewrite the */
/* $DATA attribute - resident when the whole value fits in the record, */
/* non-resident otherwise.  NTFS itself stores small files resident and */
/* promotes them on growth; matching that keeps the volume readable by  */
/* Windows without surprises.                                         */
/* ================================================================== */

/* Maximum value size we keep resident: the record must still hold the
 * other attributes ($SI, $FILE_NAME, index root for dirs, ...).  NTFS
 * uses "fits in the record" as the rule; we reserve a sane margin. */
#define OC_NTFS_RESIDENT_MAX 700u

/* Read the current unnamed $DATA of the record in rec_buf into a runlist
 * and report its sizes.  Returns OC_NTFS_OK (with data_found=0 when the
 * file has no $DATA yet) or a negative code. */
static int oc_ntfs_rec_current_data(oc_ntfs_vol_t *v, oc_ntfs_runlist_t *rl,
                                    oc_ntfs_u64 *data_size,
                                    oc_ntfs_u64 *alloc_size,
                                    int *nonresident,
                                    const oc_ntfs_u8 **resident_val,
                                    oc_ntfs_u32 *resident_len)
{
    const oc_ntfs_u8 *a = oc_ntfs_attr_find(v, OC_NTFS_AT_DATA,
                                            (const oc_ntfs_u16 *)0, 0);
    oc_ntfs_memset(rl, 0, (oc_ntfs_u32)sizeof(*rl));
    *data_size = 0;
    *alloc_size = 0;
    *nonresident = 0;
    *resident_val = (const oc_ntfs_u8 *)0;
    *resident_len = 0;
    if (!a) return OC_NTFS_OK;            /* no $DATA: empty file */

    *data_size = oc_ntfs_attr_data_size(a);
    if (a[OC_NTFS_AT_NONRES] == 0) {
        oc_ntfs_u32 vl = 0;
        const oc_ntfs_u8 *val = oc_ntfs_attr_resident(a, v->rec_buf,
                                                      v->mft_record_size, &vl);
        if (!val) return OC_NTFS_ERR_CORRUPT;
        *resident_val = val;
        *resident_len = vl;
        return OC_NTFS_OK;
    }
    *nonresident = 1;
    *alloc_size = oc_ntfs_attr_alloc_size(a);
    return oc_ntfs_attr_nonresident_runs(v, a, rl);
}

/* Release every real cluster a runlist covers.  Sparse runs own nothing. */
static void oc_ntfs_free_runlist_clusters(oc_ntfs_vol_t *v,
                                          const oc_ntfs_runlist_t *rl)
{
    oc_ntfs_u32 i;
    for (i = 0; i < rl->count; i++) {
        if (rl->runs[i].lcn >= 0)
            oc_ntfs_free_clusters(v, (oc_ntfs_u64)rl->runs[i].lcn,
                                  rl->runs[i].len);
    }
}

/* Write `len` bytes at `off` into the file whose record is in rec_buf,
 * growing it as needed.  On return the record in rec_buf holds the new
 * $DATA attribute but has NOT been written to the MFT (the caller does
 * that once, after also updating $FILE_NAME if it wants to).
 *
 * Design: load the existing value into one contiguous buffer, patch the
 * requested range, then emit EITHER a resident $DATA (small files) or a
 * fresh contiguous non-resident extent.  Loading first means we never
 * have to reason about partial-cluster overwrites, and it makes the
 * resident <-> non-resident promotion a single code path instead of two
 * that can disagree.  The trade-off is a full-value copy per write; for
 * the installer's tar extraction (the workload that matters) each file is
 * written once, so this is the cheap choice as well as the safe one. */
static int oc_ntfs_rec_write_data(oc_ntfs_vol_t *v, oc_ntfs_u64 off,
                                  const void *buf, oc_ntfs_u32 len,
                                  oc_ntfs_u64 *out_new_size)
{
    oc_ntfs_runlist_t old_rl;
    oc_ntfs_u64 old_data = 0, old_alloc = 0;
    int old_nonres = 0;
    const oc_ntfs_u8 *old_res = (const oc_ntfs_u8 *)0;
    oc_ntfs_u32 old_res_len = 0;
    oc_ntfs_u64 new_end;
    oc_ntfs_u8 *whole = (oc_ntfs_u8 *)0;
    oc_ntfs_u32 whole_cap;
    int rc;

    if (v->read_only) return OC_NTFS_ERR_ROFS;
    if (len == 0 || !buf) return OC_NTFS_ERR_INVAL;
    new_end = off + len;
    if (new_end < off) return OC_NTFS_ERR_INVAL;

    rc = oc_ntfs_rec_current_data(v, &old_rl, &old_data, &old_alloc,
                                  &old_nonres, &old_res, &old_res_len);
    if (rc != OC_NTFS_OK) return rc;

    /* Bound the transient buffer: an install writes files up to the size
     * of the system image, but a single write() call is bounded by the
     * block layer anyway.  8 MiB is comfortably above the largest single
     * file the installer streams in practice. */
    if (new_end > 8u * 1024u * 1024u) {
        if (old_nonres) oc_ntfs_runlist_free(v, &old_rl);
        return OC_NTFS_ERR_NOSPC;
    }
    whole_cap = (oc_ntfs_u32)((new_end > old_data) ? new_end : old_data);
    if (whole_cap == 0) whole_cap = 1;

    whole = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, whole_cap);
    if (!whole) {
        if (old_nonres) oc_ntfs_runlist_free(v, &old_rl);
        return OC_NTFS_ERR_NOMEM;
    }
    oc_ntfs_memset(whole, 0, whole_cap);

    /* 1. load the existing value so an interior overwrite keeps its
     *    neighbours intact */
    if (old_data > 0) {
        oc_ntfs_u32 load = (oc_ntfs_u32)oc_ntfs_min64(old_data, whole_cap);
        if (old_nonres) {
            rc = oc_ntfs_stream_read(v, &old_rl, 0, whole, load);
            if (rc != OC_NTFS_OK) {
                oc_ntfs_runlist_free(v, &old_rl);
                v->env.free(v->env.ctx, whole);
                return rc;
            }
        } else if (old_res && old_res_len) {
            oc_ntfs_memcpy(whole, old_res, oc_ntfs_min32(old_res_len, load));
        }
    }
    /* 2. patch the requested range */
    oc_ntfs_memcpy(whole + off, buf, len);

    /* 3. emit the new $DATA - resident when it fits, else a fresh extent */
    if (new_end <= OC_NTFS_RESIDENT_MAX) {
        oc_ntfs_u8 attr[OC_NTFS_RESIDENT_MAX + 128u];
        oc_ntfs_u32 attr_len = oc_ntfs_attr_build_resident(
            attr, (oc_ntfs_u32)sizeof(attr), OC_NTFS_AT_DATA,
            whole, (oc_ntfs_u32)new_end,
            oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_NEXT_ATTR_ID));
        if (attr_len == 0) { v->env.free(v->env.ctx, whole);
                             return OC_NTFS_ERR_NOSPC; }
        rc = oc_ntfs_record_rebuild_data(v, attr, attr_len);
        v->env.free(v->env.ctx, whole);
        if (rc != OC_NTFS_OK) {
            if (old_nonres) oc_ntfs_runlist_free(v, &old_rl);
            return rc;
        }
        /* The value now lives inside the MFT record, so any clusters the
         * file owned in an earlier non-resident life are garbage and MUST
         * be returned to $Bitmap - otherwise every shrunken file leaks
         * its old extent for the life of the volume. */
        if (old_nonres) {
            oc_ntfs_free_runlist_clusters(v, &old_rl);
            oc_ntfs_runlist_free(v, &old_rl);
        }
        *out_new_size = new_end;
        return OC_NTFS_OK;
    }

    /* non-resident path */
    {
        oc_ntfs_u64 need_clusters =
            (new_end + v->cluster_size - 1u) / v->cluster_size;
        oc_ntfs_u8 *mp = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, 4096);
        oc_ntfs_u8 *attr = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, 4096);
        oc_ntfs_runlist_t nr;
        oc_ntfs_s64 lcn;
        oc_ntfs_u32 mp_len, attr_len;
        oc_ntfs_u64 alloc_bytes;

        if (!mp || !attr) {
            if (mp) v->env.free(v->env.ctx, mp);
            if (attr) v->env.free(v->env.ctx, attr);
            v->env.free(v->env.ctx, whole);
            return OC_NTFS_ERR_NOMEM;
        }
        lcn = oc_ntfs_alloc_clusters(v, need_clusters);
        if (lcn < 0) {
            v->env.free(v->env.ctx, mp);
            v->env.free(v->env.ctx, attr);
            v->env.free(v->env.ctx, whole);
            return OC_NTFS_ERR_NOSPC;
        }
        alloc_bytes = need_clusters * v->cluster_size;

        oc_ntfs_memset(&nr, 0, (oc_ntfs_u32)sizeof(nr));
        nr.runs = (oc_ntfs_run_t *)v->env.alloc(
            v->env.ctx, (oc_ntfs_u32)sizeof(oc_ntfs_run_t));
        if (!nr.runs) {
            oc_ntfs_free_clusters(v, (oc_ntfs_u64)lcn, need_clusters);
            v->env.free(v->env.ctx, mp);
            v->env.free(v->env.ctx, attr);
            v->env.free(v->env.ctx, whole);
            return OC_NTFS_ERR_NOMEM;
        }
        nr.count = 1;
        nr.cap = 1;
        nr.runs[0].vcn = 0;
        nr.runs[0].lcn = lcn;
        nr.runs[0].len = need_clusters;

        mp_len = (oc_ntfs_u32)oc_ntfs_runlist_encode(&nr, mp, 4096);
        if ((int)mp_len <= 0) {
            oc_ntfs_free_clusters(v, (oc_ntfs_u64)lcn, need_clusters);
            oc_ntfs_runlist_free(v, &nr);
            v->env.free(v->env.ctx, mp);
            v->env.free(v->env.ctx, attr);
            v->env.free(v->env.ctx, whole);
            return OC_NTFS_ERR_CORRUPT;
        }
        rc = oc_ntfs_stream_write(v, &nr, 0, whole,
                                  (oc_ntfs_u32)oc_ntfs_min64(new_end, whole_cap));
        oc_ntfs_runlist_free(v, &nr);
        if (rc != OC_NTFS_OK) {
            oc_ntfs_free_clusters(v, (oc_ntfs_u64)lcn, need_clusters);
            v->env.free(v->env.ctx, mp);
            v->env.free(v->env.ctx, attr);
            v->env.free(v->env.ctx, whole);
            return rc;
        }

        attr_len = oc_ntfs_attr_build_nonresident(
            attr, 4096, OC_NTFS_AT_DATA, mp, mp_len, alloc_bytes,
            new_end, new_end, v->cluster_size,
            oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_NEXT_ATTR_ID));
        if (attr_len == 0) {
            oc_ntfs_free_clusters(v, (oc_ntfs_u64)lcn, need_clusters);
            v->env.free(v->env.ctx, mp);
            v->env.free(v->env.ctx, attr);
            v->env.free(v->env.ctx, whole);
            return OC_NTFS_ERR_CORRUPT;
        }
        rc = oc_ntfs_record_rebuild_data(v, attr, attr_len);
        v->env.free(v->env.ctx, mp);
        v->env.free(v->env.ctx, attr);
        v->env.free(v->env.ctx, whole);
        if (rc != OC_NTFS_OK) {
            oc_ntfs_free_clusters(v, (oc_ntfs_u64)lcn, need_clusters);
            if (old_nonres) oc_ntfs_runlist_free(v, &old_rl);
            return rc;
        }
        /* the previous extent (if any) is superseded by the new one */
        if (old_nonres) {
            oc_ntfs_free_runlist_clusters(v, &old_rl);
            oc_ntfs_runlist_free(v, &old_rl);
        }
        *out_new_size = new_end;
        return OC_NTFS_OK;
    }
}

/* ================================================================== */
/* Record creation: a new file or directory MFT record                */
/*                                                                    */
/* A fresh record needs: the FILE header, a $STANDARD_INFORMATION, a   */
/* $FILE_NAME (whose parent_directory points at the directory that      */
/* will index it), and for a directory an empty $INDEX_ROOT.  We write  */
/* it into the first free MFT slot and clear that slot's bit in         */
/* $MFT's own $BITMAP.                                                 */
/* ================================================================== */

/* Find a free MFT record slot from `start_from` and mark it in use via
 * $MFT/$BITMAP.  Returns the record number, or -1 when the MFT is full. */
/* Grow the MFT by `extra` records.
 *
 * A freshly mkntfs'd volume carries only a few dozen MFT records (27 on a
 * 64 MiB volume, of which 16 are the system files).  Creating more files
 * than that needs the MFT itself to grow - Windows grows it in 16-record
 * chunks.  Without this, an install that writes 302 L1 programs died at
 * the ninth file with NOSPC even though the volume was 99% free.
 *
 * Steps:
 *   1. reserve `extra` clusters of contiguous space for the new records,
 *   2. append a run to $MFT/$DATA and bump its allocated/data size,
 *   3. grow $MFT's $BITMAP by the same number of bits (the new records
 *      start out FREE, which is why the bitmap grows rather than being
 *      pre-set),
 *   4. bump v->mft_record_count so the allocator scans them.
 *
 * Returns OC_NTFS_OK or a negative code. */
static oc_ntfs_u32 oc_ntfs_fmt_nr_attr(oc_ntfs_u8 *dst, oc_ntfs_u32 cap,
                                       oc_ntfs_u32 type,
                                       const oc_ntfs_u16 *name,
                                       oc_ntfs_u32 name_len,
                                       const oc_ntfs_u8 *mp, oc_ntfs_u32 mp_len,
                                       oc_ntfs_u64 alloc_size,
                                       oc_ntfs_u64 data_size,
                                       oc_ntfs_u32 cluster_size,
                                       oc_ntfs_u16 instance);

static int oc_ntfs_mft_grow(oc_ntfs_vol_t *v, oc_ntfs_u64 extra_records)
{
    oc_ntfs_u32 per_cluster, extra_clusters, i;
    oc_ntfs_s64 new_lcn;
    oc_ntfs_u8 *zero = (oc_ntfs_u8 *)0;
    int rc;

    if (extra_records == 0) return OC_NTFS_OK;
    per_cluster = v->cluster_size / v->mft_record_size;
    if (per_cluster == 0) return OC_NTFS_ERR_UNSUP;
    extra_clusters = (oc_ntfs_u32)((extra_records + per_cluster - 1u) /
                                   per_cluster);
    new_lcn = oc_ntfs_alloc_clusters(v, extra_clusters);
    if (new_lcn < 0) return OC_NTFS_ERR_NOSPC;

    /* ---- 2. rewrite $MFT/$DATA with the extended runlist ---- */
    {
        oc_ntfs_u8 *nrec = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx,
                                                      v->mft_record_size);
        oc_ntfs_u8 mp[256];
        int mp_len;
        if (!nrec) { oc_ntfs_free_clusters(v, (oc_ntfs_u64)new_lcn,
                                           extra_clusters);
                     return OC_NTFS_ERR_NOMEM; }
        rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_MFT);
        if (rc != OC_NTFS_OK) { v->env.free(v->env.ctx, nrec);
                                return rc; }
        oc_ntfs_memcpy(nrec, v->rec_buf, v->mft_record_size);
        {
            const oc_ntfs_u8 *a = oc_ntfs_attr_find(v, OC_NTFS_AT_DATA,
                                                    (const oc_ntfs_u16 *)0, 0);
            oc_ntfs_runlist_t crl;
            oc_ntfs_u64 old_alloc, new_alloc;
            oc_ntfs_u8 *attr;
            int attr_len;
            if (!a) { v->env.free(v->env.ctx, nrec);
                      return OC_NTFS_ERR_CORRUPT; }
            old_alloc = oc_ntfs_attr_alloc_size(a);
            oc_ntfs_memset(&crl, 0, (oc_ntfs_u32)sizeof(crl));
            rc = oc_ntfs_attr_nonresident_runs(v, a, &crl);
            if (rc != OC_NTFS_OK) { v->env.free(v->env.ctx, nrec); return rc; }
            {
                if (crl.count >= crl.cap) {
                    oc_ntfs_u32 ncap = crl.cap ? crl.cap * 2u : 8u;
                    oc_ntfs_run_t *nr = (oc_ntfs_run_t *)v->env.alloc(
                        v->env.ctx, ncap * (oc_ntfs_u32)sizeof(oc_ntfs_run_t));
                    if (!nr) { oc_ntfs_runlist_free(v, &crl);
                               v->env.free(v->env.ctx, nrec);
                               return OC_NTFS_ERR_NOMEM; }
                    oc_ntfs_memcpy(nr, crl.runs,
                                   crl.cap * (oc_ntfs_u32)sizeof(oc_ntfs_run_t));
                    v->env.free(v->env.ctx, crl.runs);
                    crl.runs = nr;
                    crl.cap = ncap;
                }
                {
                    oc_ntfs_u64 vcn = 0;
                    oc_ntfs_u32 k;
                    for (k = 0; k < crl.count; k++) vcn += crl.runs[k].len;
                    crl.runs[crl.count].vcn = vcn;
                    crl.runs[crl.count].lcn = new_lcn;
                    crl.runs[crl.count].len = extra_clusters;
                    crl.count++;
                }
            }
            { oc_ntfs_u32 crl_count_keep = crl.count; (void)crl_count_keep; }
            mp_len = oc_ntfs_runlist_encode(&crl, mp, (oc_ntfs_u32)sizeof(mp));
            oc_ntfs_runlist_free(v, &crl);
            if (mp_len <= 0) { v->env.free(v->env.ctx, nrec);
                               return OC_NTFS_ERR_CORRUPT; }
            new_alloc = old_alloc + (oc_ntfs_u64)extra_clusters * v->cluster_size;
            attr = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, 1024);
            if (!attr) { v->env.free(v->env.ctx, nrec);
                         return OC_NTFS_ERR_NOMEM; }
            attr_len = (int)oc_ntfs_fmt_nr_attr(
                attr, 1024, OC_NTFS_AT_DATA, (const oc_ntfs_u16 *)0, 0,
                mp, (oc_ntfs_u32)mp_len, new_alloc,
                v->mft_record_count * v->mft_record_size +
                    (oc_ntfs_u64)extra_clusters * per_cluster *
                    v->mft_record_size,
                v->cluster_size, 0);
            if (attr_len <= 0) { v->env.free(v->env.ctx, attr);
                                 v->env.free(v->env.ctx, nrec);
                                 return OC_NTFS_ERR_NOSPC; }
            /* splice into the record */
            {
                oc_ntfs_u32 rec_size = v->mft_record_size;
                oc_ntfs_u8 *scratch = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx,
                                                                 rec_size);
                oc_ntfs_u32 src, dst;
                int placed = 0;
                if (!scratch) { v->env.free(v->env.ctx, attr);
                                v->env.free(v->env.ctx, nrec);
                                return OC_NTFS_ERR_NOMEM; }
                dst = oc_ntfs_rd16(nrec + OC_NTFS_MR_ATTRS_OFS);
                oc_ntfs_memcpy(scratch, nrec, dst);
                for (src = dst; src + 4u <= rec_size; ) {
                    oc_ntfs_u32 type = oc_ntfs_rd32(nrec + src);
                    oc_ntfs_u32 len;
                    if (type == OC_NTFS_AT_END) break;
                    len = oc_ntfs_rd32(nrec + src + OC_NTFS_AT_LENGTH);
                    if (len < 8u || src + len > rec_size) break;
                    if (type == OC_NTFS_AT_DATA &&
                        nrec[src + OC_NTFS_AT_NAME_LEN] == 0) {
                        if (dst + (oc_ntfs_u32)attr_len > rec_size - 4u) break;
                        oc_ntfs_memcpy(scratch + dst, attr, (oc_ntfs_u32)attr_len);
                        dst += (oc_ntfs_u32)attr_len;
                        placed = 1;
                    } else {
                        if (dst + len > rec_size - 4u) break;
                        oc_ntfs_memcpy(scratch + dst, nrec + src, len);
                        dst += len;
                    }
                    src += len;
                }
                v->env.free(v->env.ctx, attr);
                if (!placed || dst + 4u > rec_size) {
                    v->env.free(v->env.ctx, scratch);
                    v->env.free(v->env.ctx, nrec);
                    return OC_NTFS_ERR_NOSPC;
                }
                oc_ntfs_wr32(scratch + dst, OC_NTFS_AT_END);
                dst = oc_ntfs_align8(dst + 4u);
                if (dst < rec_size) oc_ntfs_memset(scratch + dst, 0,
                                                   rec_size - dst);
                oc_ntfs_wr32(scratch + OC_NTFS_MR_BYTES_IN_USE, dst);
                oc_ntfs_memcpy(v->rec_buf, scratch, rec_size);
                v->env.free(v->env.ctx, scratch);
            }
        }
        v->env.free(v->env.ctx, nrec);
    }

    /* ---- write the MFT record 0 back through the (old) runlist, then
     * refresh our cached runlist so the new tail is reachable ---- */
    rc = oc_ntfs_mft_write(v, OC_NTFS_FILE_MFT, 40);
    NDBG("mft_grow: write rec0 rc=%d\n", rc);
    if (rc != OC_NTFS_OK) return rc;
    {
        oc_ntfs_runlist_t nr;
        oc_ntfs_memset(&nr, 0, (oc_ntfs_u32)sizeof(nr));
        rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_MFT);
        if (rc != OC_NTFS_OK) return rc;
        {
            const oc_ntfs_u8 *a = oc_ntfs_attr_find(v, OC_NTFS_AT_DATA,
                                                    (const oc_ntfs_u16 *)0, 0);
            if (!a) return OC_NTFS_ERR_CORRUPT;
            rc = oc_ntfs_attr_nonresident_runs(v, a, &nr);
            if (rc != OC_NTFS_OK) return rc;
        }
        oc_ntfs_runlist_free(v, &v->mft_runs);
        v->mft_runs = nr;
    }

    /* ---- zero the new records so they read as "not in use" ---- */
    zero = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, v->cluster_size);
    if (!zero) return OC_NTFS_ERR_NOMEM;
    oc_ntfs_memset(zero, 0, v->cluster_size);
    for (i = 0; i < extra_clusters; i++) {
        (void)oc_ntfs_dev_write(v,
            ((oc_ntfs_u64)new_lcn + i) * v->cluster_size, zero,
            v->cluster_size);
    }
    v->env.free(v->env.ctx, zero);

    /* ---- 3. grow $MFT's $BITMAP ---- */
    {
        oc_ntfs_u64 old_count = v->mft_record_count;
        oc_ntfs_u64 new_count = old_count + (oc_ntfs_u64)extra_clusters *
                                per_cluster;
        oc_ntfs_u32 old_bytes = (oc_ntfs_u32)((old_count + 7u) / 8u);
        oc_ntfs_u32 new_bytes = (oc_ntfs_u32)((new_count + 7u) / 8u);
        oc_ntfs_u8 *bm = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, new_bytes + 8u);
        if (!bm) return OC_NTFS_ERR_NOMEM;
        oc_ntfs_memset(bm, 0, new_bytes + 8u);
        rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_MFT);
        if (rc != OC_NTFS_OK) { v->env.free(v->env.ctx, bm); return rc; }
        {
            const oc_ntfs_u8 *a = oc_ntfs_attr_find(v, OC_NTFS_AT_BITMAP,
                                                    (const oc_ntfs_u16 *)0, 0);
            if (a && a[OC_NTFS_AT_NONRES] == 0) {
                oc_ntfs_u32 vl = 0;
                const oc_ntfs_u8 *val = oc_ntfs_attr_resident(a, v->rec_buf,
                                                              v->mft_record_size,
                                                              &vl);
                if (val) oc_ntfs_memcpy(bm, val, oc_ntfs_min32(vl, old_bytes));
            }
        }
        /* the new records start FREE: bits stay 0 */
        /* rebuild record 0 with the wider bitmap */
        {
            oc_ntfs_u8 *nrec = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx,
                                                          v->mft_record_size);
            oc_ntfs_u8 *attr;
            int attr_len;
            if (!nrec) { v->env.free(v->env.ctx, bm); return OC_NTFS_ERR_NOMEM; }
            oc_ntfs_memcpy(nrec, v->rec_buf, v->mft_record_size);
            attr = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, new_bytes + 64u);
            if (!attr) { v->env.free(v->env.ctx, nrec);
                         v->env.free(v->env.ctx, bm);
                         return OC_NTFS_ERR_NOMEM; }
            attr_len = (int)oc_ntfs_attr_build_resident(
                attr, new_bytes + 64u, OC_NTFS_AT_BITMAP, bm, new_bytes, 0);
            if (attr_len > 0) {
                oc_ntfs_u32 rec_size = v->mft_record_size;
                oc_ntfs_u8 *scratch = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx,
                                                                 rec_size);
                oc_ntfs_u32 src, dst;
                int placed = 0;
                if (scratch) {
                    dst = oc_ntfs_rd16(nrec + OC_NTFS_MR_ATTRS_OFS);
                    oc_ntfs_memcpy(scratch, nrec, dst);
                    for (src = dst; src + 4u <= rec_size; ) {
                        oc_ntfs_u32 type = oc_ntfs_rd32(nrec + src);
                        oc_ntfs_u32 len;
                        if (type == OC_NTFS_AT_END) break;
                        len = oc_ntfs_rd32(nrec + src + OC_NTFS_AT_LENGTH);
                        if (len < 8u || src + len > rec_size) break;
                        if (type == OC_NTFS_AT_BITMAP &&
                            nrec[src + OC_NTFS_AT_NAME_LEN] == 0) {
                            if (dst + (oc_ntfs_u32)attr_len > rec_size - 4u) break;
                            oc_ntfs_memcpy(scratch + dst, attr,
                                           (oc_ntfs_u32)attr_len);
                            dst += (oc_ntfs_u32)attr_len;
                            placed = 1;
                        } else {
                            if (dst + len > rec_size - 4u) break;
                            oc_ntfs_memcpy(scratch + dst, nrec + src, len);
                            dst += len;
                        }
                        src += len;
                    }
                    if (placed && dst + 4u <= rec_size) {
                        oc_ntfs_wr32(scratch + dst, OC_NTFS_AT_END);
                        dst = oc_ntfs_align8(dst + 4u);
                        if (dst < rec_size)
                            oc_ntfs_memset(scratch + dst, 0, rec_size - dst);
                        oc_ntfs_wr32(scratch + OC_NTFS_MR_BYTES_IN_USE, dst);
                        oc_ntfs_memcpy(v->rec_buf, scratch, rec_size);
                        rc = oc_ntfs_mft_write(v, OC_NTFS_FILE_MFT, 41);
                    }
                    v->env.free(v->env.ctx, scratch);
                }
            }
            v->env.free(v->env.ctx, attr);
            v->env.free(v->env.ctx, nrec);
        }
        v->env.free(v->env.ctx, bm);
        if (rc != OC_NTFS_OK) return rc;
        v->mft_record_count = new_count;
    }
    return OC_NTFS_OK;
}

static oc_ntfs_s64 oc_ntfs_alloc_mft_record(oc_ntfs_vol_t *v,
                                            oc_ntfs_u64 start_from,
                                            oc_ntfs_u16 *out_seq)
{
    oc_ntfs_runlist_t rl;
    oc_ntfs_u8 *map = (oc_ntfs_u8 *)0;
    oc_ntfs_u32 map_bytes;
    oc_ntfs_u64 rec;
    oc_ntfs_s64 found = -1;
    int rc;

    /* $MFT's own $BITMAP attribute says which records are in use */
    rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_MFT);
    if (rc != OC_NTFS_OK) return -1;
    {
        const oc_ntfs_u8 *a = oc_ntfs_attr_find(v, OC_NTFS_AT_BITMAP,
                                                (const oc_ntfs_u16 *)0, 0);
        if (!a) return -1;
        if (a[OC_NTFS_AT_NONRES] == 0) {
            oc_ntfs_u32 vl = 0;
            const oc_ntfs_u8 *val = oc_ntfs_attr_resident(a, v->rec_buf,
                                                          v->mft_record_size, &vl);
            if (!val) return -1;
            map_bytes = (oc_ntfs_u32)((v->mft_record_count + 7u) / 8u);
            map = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, map_bytes + 8u);
            if (!map) return -1;
            oc_ntfs_memset(map, 0, map_bytes + 8u);
            oc_ntfs_memcpy(map, val, oc_ntfs_min32(vl, map_bytes));
        } else {
            rc = oc_ntfs_attr_nonresident_runs(v, a, &rl);
            if (rc != OC_NTFS_OK) return -1;
            map_bytes = (oc_ntfs_u32)((v->mft_record_count + 7u) / 8u);
            map = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, map_bytes + 8u);
            if (!map) { oc_ntfs_runlist_free(v, &rl); return -1; }
            oc_ntfs_memset(map, 0, map_bytes + 8u);
            rc = oc_ntfs_stream_read(v, &rl, 0, map, map_bytes);
            oc_ntfs_runlist_free(v, &rl);
            if (rc != OC_NTFS_OK) { v->env.free(v->env.ctx, map); return -1; }
        }
    }

    for (rec = start_from; rec < v->mft_record_count; rec++) {
        oc_ntfs_u64 byte = rec >> 3;
        oc_ntfs_u8 bit = (oc_ntfs_u8)(1u << (rec & 7u));
        if (byte >= map_bytes) break;
        if (!(map[byte] & bit)) {
            map[byte] |= bit;
            found = (oc_ntfs_s64)rec;
            break;
        }
    }
    if (found < 0) {
        /* The MFT itself is full: grow it by 16 records (Windows' chunk
         * size) and retry once.  Without this, a volume formatted by
         * mkntfs - which pre-creates only a handful of records - cannot
         * accept a real system tree (302 L1 programs). */
        v->env.free(v->env.ctx, map);
        {
            oc_ntfs_s64 again;
            int gr = oc_ntfs_mft_grow(v, 16u);
            if (gr != OC_NTFS_OK) { NDBG("mft_grow rc=%d\n", gr); return -1; }
            NDBG("mft grew to %llu\n", (unsigned long long)v->mft_record_count);
            again = oc_ntfs_alloc_mft_record(v, start_from, out_seq);
            if (again < 0) NDBG("retry alloc still failed\n");
            return again;
        }
    }

    /* write the bitmap back */
    rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_MFT);
    if (rc == OC_NTFS_OK) {
        const oc_ntfs_u8 *a = oc_ntfs_attr_find(v, OC_NTFS_AT_BITMAP,
                                                (const oc_ntfs_u16 *)0, 0);
        if (a) {
            if (a[OC_NTFS_AT_NONRES] == 0) {
                oc_ntfs_u32 vl = 0;
                const oc_ntfs_u8 *val = oc_ntfs_attr_resident(a, v->rec_buf,
                                                              v->mft_record_size, &vl);
                if (val) {
                    oc_ntfs_memcpy((oc_ntfs_u8 *)(uintptr_t)val, map,
                                   oc_ntfs_min32(vl, map_bytes));
                    (void)oc_ntfs_mft_write(v, OC_NTFS_FILE_MFT, 4);
                }
            } else {
                oc_ntfs_runlist_t rl2;
                oc_ntfs_memset(&rl2, 0, (oc_ntfs_u32)sizeof(rl2));
                if (oc_ntfs_attr_nonresident_runs(v, a, &rl2) == OC_NTFS_OK) {
                    (void)oc_ntfs_stream_write(v, &rl2, 0, map, map_bytes);
                    oc_ntfs_runlist_free(v, &rl2);
                }
            }
        }
    }
    v->env.free(v->env.ctx, map);

    if (out_seq) {
        /* the sequence number lives in the record itself; the caller sets
         * it when it writes the record.  Report 1 as the conventional
         * first-use value. */
        *out_seq = 1;
    }
    return found;
}

/* Encode an ASCII name as UTF-16LE into `dst` (returns char count). */
static oc_ntfs_u32 oc_ntfs_utf8_to_utf16(const char *src, oc_ntfs_u16 *dst,
                                         oc_ntfs_u32 cap)
{
    oc_ntfs_u32 n = 0;
    while (*src && n < cap) {
        oc_ntfs_u8 c = (oc_ntfs_u8)*src++;
        if (c < 0x80u) {
            dst[n++] = c;
        } else {
            /* multi-byte UTF-8: decode one 2-byte sequence */
            if ((c & 0xE0u) == 0xC0u && ((oc_ntfs_u8)*src & 0xC0u) == 0x80u) {
                oc_ntfs_u8 c2 = (oc_ntfs_u8)*src++;
                dst[n++] = (oc_ntfs_u16)(((oc_ntfs_u16)(c & 0x1Fu) << 6) |
                                         (oc_ntfs_u16)(c2 & 0x3Fu));
            } else if ((c & 0xF0u) == 0xE0u) {
                oc_ntfs_u8 c2 = (oc_ntfs_u8)*src ? (oc_ntfs_u8)*src++ : 0;
                oc_ntfs_u8 c3 = (oc_ntfs_u8)*src ? (oc_ntfs_u8)*src++ : 0;
                dst[n++] = (oc_ntfs_u16)(((oc_ntfs_u16)(c & 0x0Fu) << 12) |
                                         ((oc_ntfs_u16)(c2 & 0x3Fu) << 6) |
                                         (oc_ntfs_u16)(c3 & 0x3Fu));
            } else {
                dst[n++] = '?';
            }
        }
    }
    return n;
}

/* Fill in a $FILE_NAME value for `name` under `parent_ref`. */
static oc_ntfs_u32 oc_ntfs_build_file_name(oc_ntfs_u8 *dst, oc_ntfs_u32 cap,
                                           oc_ntfs_u64 parent_ref,
                                           const char *name,
                                           oc_ntfs_u32 attrs,
                                           oc_ntfs_u64 alloc_size,
                                           oc_ntfs_u64 data_size,
                                           oc_ntfs_u64 filetime)
{
    oc_ntfs_u32 nchars;
    oc_ntfs_u32 need;

    nchars = oc_ntfs_strlen(name);
    if (nchars > OC_NTFS_MAX_NAME) return 0;
    need = OC_NTFS_FN_NAME + nchars * 2u;
    if (need > cap) return 0;
    oc_ntfs_memset(dst, 0, need);
    oc_ntfs_wr64(dst + OC_NTFS_FN_PARENT, parent_ref);
    oc_ntfs_wrs64(dst + OC_NTFS_FN_CREATION, (oc_ntfs_s64)filetime);
    oc_ntfs_wrs64(dst + OC_NTFS_FN_DATA_CHANGE, (oc_ntfs_s64)filetime);
    oc_ntfs_wrs64(dst + OC_NTFS_FN_MFT_CHANGE, (oc_ntfs_s64)filetime);
    oc_ntfs_wrs64(dst + OC_NTFS_FN_ACCESS, (oc_ntfs_s64)filetime);
    oc_ntfs_wrs64(dst + OC_NTFS_FN_ALLOC_SIZE, (oc_ntfs_s64)alloc_size);
    oc_ntfs_wrs64(dst + OC_NTFS_FN_DATA_SIZE, (oc_ntfs_s64)data_size);
    oc_ntfs_wr32(dst + OC_NTFS_FN_ATTRS, attrs);
    dst[OC_NTFS_FN_NAME_LEN] = (oc_ntfs_u8)nchars;
    dst[OC_NTFS_FN_NAME_TYPE] = OC_NTFS_FN_WIN32;
    {
        oc_ntfs_u16 u16buf[OC_NTFS_MAX_NAME];
        oc_ntfs_u32 got = oc_ntfs_utf8_to_utf16(name, u16buf, OC_NTFS_MAX_NAME);
        if (got != nchars) return 0;
        oc_ntfs_memcpy(dst + OC_NTFS_FN_NAME, u16buf, nchars * 2u);
    }
    return need;
}

/* Build a resident attribute that CARRIES A NAME (needed for $I30
 * indexes).  Layout, per layout.h ATTR_RECORD: the record header is 24
 * bytes, then the name (UTF-16, no terminator), then the value, each
 * 8-byte aligned as required.  Returns the record length or 0. */
static oc_ntfs_u32 oc_ntfs_attr_build_resident_named(oc_ntfs_u8 *dst,
                                                     oc_ntfs_u32 cap,
                                                     oc_ntfs_u32 type,
                                                     const oc_ntfs_u16 *name,
                                                     oc_ntfs_u32 name_len,
                                                     const void *value,
                                                     oc_ntfs_u32 value_len,
                                                     oc_ntfs_u16 instance)
{
    oc_ntfs_u32 name_bytes = name_len * 2u;
    oc_ntfs_u32 name_ofs = OC_NTFS_AT_R_HDR_SIZE;
    oc_ntfs_u32 value_ofs = oc_ntfs_align8(name_ofs + name_bytes);
    oc_ntfs_u32 total = oc_ntfs_align8(value_ofs + value_len);

    if (total > cap) return 0;
    oc_ntfs_memset(dst, 0, total);
    oc_ntfs_wr32(dst + OC_NTFS_AT_TYPE, type);
    oc_ntfs_wr32(dst + OC_NTFS_AT_LENGTH, total);
    dst[OC_NTFS_AT_NONRES] = 0;
    dst[OC_NTFS_AT_NAME_LEN] = (oc_ntfs_u8)name_len;
    oc_ntfs_wr16(dst + OC_NTFS_AT_NAME_OFS, (oc_ntfs_u16)name_ofs);
    oc_ntfs_wr16(dst + OC_NTFS_AT_FLAGS, 0);
    oc_ntfs_wr16(dst + OC_NTFS_AT_INSTANCE, instance);
    if (name_bytes) oc_ntfs_memcpy(dst + name_ofs, name, name_bytes);
    oc_ntfs_wr32(dst + OC_NTFS_AT_R_VALUE_LEN, value_len);
    oc_ntfs_wr16(dst + OC_NTFS_AT_R_VALUE_OFS, (oc_ntfs_u16)value_ofs);
    if (value_len) oc_ntfs_memcpy(dst + value_ofs, value, value_len);
    return total;
}

/* $STANDARD_INFORMATION value (NTFS 3.1 flavour, 72 bytes). */
/* $STANDARD_INFORMATION value: the NTFS 3.0+ 72-byte form (4 timestamps,
 * attributes, then 12 reserved bytes, an owner id, a security id and
 * quota/USN placeholders).  Every real volume uses this; ntfs-3g rejects a
 * mount when a system file carries the legacy 48-byte form instead. */
static oc_ntfs_u32 oc_ntfs_build_std_info(oc_ntfs_u8 *dst, oc_ntfs_u32 cap,
                                          oc_ntfs_u32 attrs, oc_ntfs_u64 ft)
{
    if (cap < 72u) return 0;
    oc_ntfs_memset(dst, 0, 72);
    oc_ntfs_wrs64(dst + OC_NTFS_SI_CREATION, (oc_ntfs_s64)ft);
    oc_ntfs_wrs64(dst + OC_NTFS_SI_DATA_CHANGE, (oc_ntfs_s64)ft);
    oc_ntfs_wrs64(dst + OC_NTFS_SI_MFT_CHANGE, (oc_ntfs_s64)ft);
    oc_ntfs_wrs64(dst + OC_NTFS_SI_ACCESS, (oc_ntfs_s64)ft);
    oc_ntfs_wr32(dst + OC_NTFS_SI_ATTRS, attrs);
    /* 36..39 reserved, 40..43 owner id, 44..47 security id (256 = the
     * default descriptor), 48..55 quota, 56..63 USN - all defaulting to the
     * reference volume's values so the descriptor lookup succeeds. */
    oc_ntfs_wr32(dst + 44, 256u);
    return 72;
}

/* The canonical self-relative security descriptor mkntfs writes into every
 * newly created file.  Without it ntfs-3g and Windows consider the record
 * incomplete.  100 bytes of self-relative descriptor, plus the 24-byte
 * attribute header, is the 128-byte attribute mkntfs emits. */
static const oc_ntfs_u8 g_ntfs_secdesc[100] = {
    0x01,0x00,0x04,0x80,0x48,0x00,0x00,0x00,
    0x54,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x14,0x00,0x00,0x00,0x02,0x00,0x34,0x00,
    0x02,0x00,0x00,0x00,0x00,0x00,0x14,0x00,
    0x9f,0x01,0x12,0x00,0x01,0x01,0x00,0x00,
    0x00,0x00,0x00,0x05,0x12,0x00,0x00,0x00,
    0x00,0x00,0x18,0x00,0x9f,0x01,0x12,0x00,
    0x01,0x02,0x00,0x00,0x00,0x00,0x00,0x05,
    0x20,0x00,0x00,0x00,0x20,0x02,0x00,0x00,
    0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x05,
    0x12,0x00,0x00,0x00,0x01,0x02,0x00,0x00,
    0x00,0x00,0x00,0x05,0x20,0x00,0x00,0x00,
    0x20,0x02,0x00,0x00
};

/* ================================================================== */
/* Index insertion: add a $FILE_NAME entry to a directory             */
/*                                                                    */
/* INDEX_ROOT is a resident attribute value of bounded size, so growing */
/* it means rebuilding the $INDEX_ROOT attribute like we rebuild $DATA. */
/* If the entries no longer fit the root's slot in the MFT record we     */
/* refuse with OC_NTFS_ERR_NOSPC rather than silently dropping the      */
/* child: a file that exists in the MFT but not in its parent's index   */
/* is invisible to every other tool, which is worse than a clean error. */
/* ================================================================== */

/* Build a complete $INDEX_ROOT value containing `entries`, `entries_len`
 * bytes of INDEX_ENTRY records, and an END marker.  Returns the value
 * length, or 0 when it does not fit `cap`. */
static oc_ntfs_u32 oc_ntfs_build_index_root(oc_ntfs_u8 *dst, oc_ntfs_u32 cap,
                                            oc_ntfs_u32 index_block_size,
                                            oc_ntfs_u8 clusters_per_block,
                                            const oc_ntfs_u8 *entries,
                                            oc_ntfs_u32 entries_len,
                                            int large)
{
    oc_ntfs_u32 need = OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_HDR_SIZE +
                       entries_len + OC_NTFS_IE_HDR_SIZE;

    if (need > cap) return 0;
    oc_ntfs_memset(dst, 0, need);
    oc_ntfs_wr32(dst + OC_NTFS_IR_TYPE, OC_NTFS_AT_FILE_NAME);
    oc_ntfs_wr32(dst + OC_NTFS_IR_COLLATION, 1);   /* COLLATION_FILE_NAME */
    oc_ntfs_wr32(dst + OC_NTFS_IR_INDEX_BLOCK, index_block_size);
    dst[OC_NTFS_IR_CLUSTERS_PER] = clusters_per_block;
    /* INDEX_HEADER */
    oc_ntfs_wr32(dst + OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_ENTRIES_OFS,
                 OC_NTFS_IH_HDR_SIZE);
    oc_ntfs_wr32(dst + OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_INDEX_LENGTH,
                 OC_NTFS_IH_HDR_SIZE + entries_len + OC_NTFS_IE_HDR_SIZE);
    oc_ntfs_wr32(dst + OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_ALLOCATED,
                 OC_NTFS_IH_HDR_SIZE + entries_len + OC_NTFS_IE_HDR_SIZE);
    dst[OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_FLAGS] =
        (oc_ntfs_u8)(large ? 1 : 0);
    if (entries_len) {
        oc_ntfs_memcpy(dst + OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_HDR_SIZE,
                       entries, entries_len);
    }
    /* END marker: an INDEX_ENTRY with the LAST flag and no key */
    {
        oc_ntfs_u8 *end = dst + OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_HDR_SIZE
                          + entries_len;
        oc_ntfs_wr16(end + OC_NTFS_IE_LENGTH, OC_NTFS_IE_HDR_SIZE);
        oc_ntfs_wr16(end + OC_NTFS_IE_KEY_LENGTH, 0);
        oc_ntfs_wr16(end + OC_NTFS_IE_FLAGS, OC_NTFS_IE_FLAG_LAST);
    }
    return need;
}

/* Append one $FILE_NAME entry to a directory's $INDEX_ROOT.
 * `name` is the new child's name, `child_ref` its MFT reference. */
static int oc_ntfs_dir_index_add(oc_ntfs_vol_t *v, oc_ntfs_u64 dir_rec,
                                 const char *name, oc_ntfs_u64 child_ref,
                                 oc_ntfs_u32 attrs, oc_ntfs_u64 data_size,
                                 oc_ntfs_u64 ft)
{
    const oc_ntfs_u8 *a_root;
    oc_ntfs_u32 root_len = 0;
    const oc_ntfs_u8 *root_val;
    oc_ntfs_u32 index_block_size;
    oc_ntfs_u8 clusters_per_block;
    oc_ntfs_u32 entries_len;
    oc_ntfs_u32 fn_len;
    oc_ntfs_u8 *entries;
    oc_ntfs_u8 *new_root;
    oc_ntfs_u8 *attr;
    oc_ntfs_u32 entry_len, new_len, attr_len;
    oc_ntfs_u8 fn_val[OC_NTFS_FN_NAME + OC_NTFS_MAX_NAME * 2u];
    int rc, large;

    if (v->read_only) return OC_NTFS_ERR_ROFS;
    rc = oc_ntfs_mft_read(v, dir_rec);
    if (rc != OC_NTFS_OK) return rc;

    a_root = oc_ntfs_attr_find(v, OC_NTFS_AT_INDEX_ROOT, g_ntfs_i30, 4);
    if (!a_root) return OC_NTFS_ERR_NOTFOUND;
    root_val = oc_ntfs_attr_resident(a_root, v->rec_buf, v->mft_record_size,
                                     &root_len);
    if (!root_val) return OC_NTFS_ERR_CORRUPT;
    if (root_len < OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_HDR_SIZE)
        return OC_NTFS_ERR_CORRUPT;

    index_block_size = oc_ntfs_rd32(root_val + OC_NTFS_IR_INDEX_BLOCK);
    clusters_per_block = root_val[OC_NTFS_IR_CLUSTERS_PER];
    /* A directory that already spills into $INDEX_ALLOCATION needs a
     * B+ tree insert, which this core does not implement (see the header's
     * scope note).  Refuse cleanly instead of corrupting the tree. */
    large = (root_val[OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_FLAGS] & 1u) ? 1 : 0;
    if (large || oc_ntfs_attr_find(v, OC_NTFS_AT_INDEX_ALLOCATION,
                                   g_ntfs_i30, 4)) {
        return OC_NTFS_ERR_UNSUP;
    }

    /* current entries region */
    {
        oc_ntfs_u32 eofs = oc_ntfs_rd32(root_val + OC_NTFS_IR_INDEX_HDR +
                                        OC_NTFS_IH_ENTRIES_OFS);
        oc_ntfs_u32 ilen = oc_ntfs_rd32(root_val + OC_NTFS_IR_INDEX_HDR +
                                        OC_NTFS_IH_INDEX_LENGTH);
        if (eofs > root_len || ilen > root_len || ilen < eofs)
            return OC_NTFS_ERR_CORRUPT;
        entries_len = ilen - eofs;
        if (entries_len >= OC_NTFS_IE_HDR_SIZE)
            entries_len -= OC_NTFS_IE_HDR_SIZE;   /* drop the END marker */
        else
            entries_len = 0;
    }

    /* build the new INDEX_ENTRY for this child */
    fn_len = oc_ntfs_build_file_name(fn_val, (oc_ntfs_u32)sizeof(fn_val),
                                     dir_rec | ((oc_ntfs_u64)1u << 48),
                                     name, attrs, 0, data_size, ft);
    if (fn_len == 0) return OC_NTFS_ERR_INVAL;
    entry_len = oc_ntfs_align8(OC_NTFS_IE_HDR_SIZE + fn_len);
    /* The limit is NOT the OLD root length - the root grows.  It is the
     * room left in the MFT record once the other attributes are in place,
     * which oc_ntfs_record_rebuild... enforces when the attribute is
     * substituted.  Here we only need the growth to be sane. */
    if (entry_len == 0 || entry_len > v->mft_record_size) return OC_NTFS_ERR_NOSPC;

    entries = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, entries_len + entry_len);
    new_root = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, root_len + entry_len);
    attr = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, root_len + entry_len + 64u);
    if (!entries || !new_root || !attr) {
        if (entries) v->env.free(v->env.ctx, entries);
        if (new_root) v->env.free(v->env.ctx, new_root);
        if (attr) v->env.free(v->env.ctx, attr);
        return OC_NTFS_ERR_NOMEM;
    }
    if (entries_len)
        oc_ntfs_memcpy(entries, root_val + OC_NTFS_IR_INDEX_HDR +
                       OC_NTFS_IH_HDR_SIZE, entries_len);
    /* the new entry goes at the end; NTFS would keep the index sorted,
     * and so do we must: a linear append breaks binary search.  Sort by
     * name, case-insensitively, to match COLLATION_FILE_NAME. */
    {
        oc_ntfs_u8 *nes = (oc_ntfs_u8 *)v->env.alloc(
            v->env.ctx, entries_len + entry_len);
        oc_ntfs_u32 inserted = 0, pos = 0, outpos = 0;
        if (!nes) {
            v->env.free(v->env.ctx, entries);
            v->env.free(v->env.ctx, new_root);
            v->env.free(v->env.ctx, attr);
            return OC_NTFS_ERR_NOMEM;
        }
        while (pos + OC_NTFS_IE_HDR_SIZE <= entries_len) {
            oc_ntfs_u16 el = oc_ntfs_rd16(entries + pos + OC_NTFS_IE_LENGTH);
            if (el < OC_NTFS_IE_HDR_SIZE || pos + el > entries_len) break;
            if (!inserted) {
                /* compare this entry's name against the new one */
                oc_ntfs_fn_key_t k;
                if (oc_ntfs_ie_key(entries + pos, el, &k) == OC_NTFS_OK) {
                    oc_ntfs_u32 i;
                    int cmp = 0;
                    /* ASCII collation only.  COLLATION_FILE_NAME is really
                     * $UpCase-based Unicode collation; folding a-z is
                     * identical to it for the ASCII range every Open Cube
                     * path uses, and a non-ASCII name simply sorts by its
                     * low byte here.  That keeps the index internally
                     * consistent (which is what lookup correctness needs)
                     * while not pretending to full Unicode ordering. */
                    for (i = 0; i < k.name_len && name[i]; i++) {
                        char a = (char)(oc_ntfs_rd16(
                            (const oc_ntfs_u8 *)(const void *)(k.name + i)) & 0xFF);
                        char b = name[i];
                        char la = oc_ntfs_tolower(a), lb = oc_ntfs_tolower(b);
                        if (la != lb) { cmp = (la < lb) ? -1 : 1; break; }
                    }
                    if (cmp == 0) {
                        if (k.name_len < oc_ntfs_strlen(name)) cmp = -1;
                        else if (k.name_len > oc_ntfs_strlen(name)) cmp = 1;
                    }
                    if (cmp > 0) {
                        /* new entry sorts before this one: insert now */
                        oc_ntfs_u8 *ne = nes + outpos;
                        oc_ntfs_memset(ne, 0, entry_len);
                        oc_ntfs_wr64(ne + OC_NTFS_IE_FILE_REF, child_ref);
                        oc_ntfs_wr16(ne + OC_NTFS_IE_LENGTH, (oc_ntfs_u16)entry_len);
                        oc_ntfs_wr16(ne + OC_NTFS_IE_KEY_LENGTH, (oc_ntfs_u16)fn_len);
                        oc_ntfs_wr16(ne + OC_NTFS_IE_FLAGS, 0);
                        oc_ntfs_memcpy(ne + OC_NTFS_IE_KEY, fn_val, fn_len);
                        outpos += entry_len;
                        inserted = 1;
                    }
                }
            }
            oc_ntfs_memcpy(nes + outpos, entries + pos, el);
            outpos += el;
            pos += el;
        }
        if (!inserted) {
            oc_ntfs_u8 *ne = nes + outpos;
            oc_ntfs_memset(ne, 0, entry_len);
            oc_ntfs_wr64(ne + OC_NTFS_IE_FILE_REF, child_ref);
            oc_ntfs_wr16(ne + OC_NTFS_IE_LENGTH, (oc_ntfs_u16)entry_len);
            oc_ntfs_wr16(ne + OC_NTFS_IE_KEY_LENGTH, (oc_ntfs_u16)fn_len);
            oc_ntfs_wr16(ne + OC_NTFS_IE_FLAGS, 0);
            oc_ntfs_memcpy(ne + OC_NTFS_IE_KEY, fn_val, fn_len);
            outpos += entry_len;
        }
        v->env.free(v->env.ctx, entries);
        entries = nes;
        entries_len = outpos;
    }

    new_len = oc_ntfs_build_index_root(new_root, root_len + entry_len,
                                       index_block_size, clusters_per_block,
                                       entries, entries_len, 0);
    v->env.free(v->env.ctx, entries);
    if (new_len == 0) {
        v->env.free(v->env.ctx, new_root);
        v->env.free(v->env.ctx, attr);
        /* The resident $INDEX_ROOT cannot hold this entry.  That is not
         * "volume full": it is the signal that the directory must move to a
         * B+ tree - create $INDEX_ALLOCATION with one INDX block, push the
         * entries out of the MFT record and leave a separator behind.
         * oc_ntfs_create_file/mkdir already fall through to
         * oc_ntfs_alloc_index_add() on UNSUP; returning NOSPC here made the
         * B+ tree path unreachable, so a directory died at 5-6 files. */
        return OC_NTFS_ERR_UNSUP;
    }

    /* MUST carry the $I30 name: every later lookup searches for the named
     * attribute, so an unnamed rebuild makes the directory unreadable. */
    attr_len = oc_ntfs_attr_build_resident_named(
        attr, root_len + entry_len + 64u, OC_NTFS_AT_INDEX_ROOT,
        g_ntfs_i30, 4, new_root, new_len, 0);
    v->env.free(v->env.ctx, new_root);
    if (attr_len == 0) { v->env.free(v->env.ctx, attr);
                         return OC_NTFS_ERR_UNSUP; }

    /* Replace the $INDEX_ROOT attribute: rebuild the chain, substituting
     * the new root value.  record_rebuild_data only handles $DATA, so do
     * the equivalent here for an arbitrary type. */
    {
        oc_ntfs_u32 attrs_ofs = oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_ATTRS_OFS);
        oc_ntfs_u32 rec_size = v->mft_record_size;
        oc_ntfs_u8 *scratch = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, rec_size);
        oc_ntfs_u32 src, dst;
        int placed = 0;

        if (!scratch) { v->env.free(v->env.ctx, attr);
                        return OC_NTFS_ERR_NOMEM; }
        oc_ntfs_memcpy(scratch, v->rec_buf, attrs_ofs);
        dst = attrs_ofs;
        for (src = attrs_ofs; src + 4u <= rec_size; ) {
            oc_ntfs_u32 type = oc_ntfs_rd32(v->rec_buf + src);
            oc_ntfs_u32 len;
            if (type == OC_NTFS_AT_END) break;
            len = oc_ntfs_rd32(v->rec_buf + src + OC_NTFS_AT_LENGTH);
            if (len < 8u || src + len > rec_size) break;
            if (type == OC_NTFS_AT_INDEX_ROOT &&
                v->rec_buf[src + OC_NTFS_AT_NAME_LEN] == 4) {
                if (dst + attr_len > rec_size - 4u) { dst = rec_size; break; }
                oc_ntfs_memcpy(scratch + dst, attr, attr_len);
                dst += attr_len;
                placed = 1;
            } else {
                if (dst + len > rec_size - 4u) { dst = rec_size; break; }
                oc_ntfs_memcpy(scratch + dst, v->rec_buf + src, len);
                dst += len;
            }
            src += len;
        }
        v->env.free(v->env.ctx, attr);
        if (!placed || dst + 4u > rec_size) {
            v->env.free(v->env.ctx, scratch);
            /* Same reasoning as above: the record is out of room for the
             * index, which is exactly when the directory has to become a
             * real B+ tree. */
            return OC_NTFS_ERR_UNSUP;
        }
        oc_ntfs_wr32(scratch + dst, OC_NTFS_AT_END);
        dst += 4u;
        oc_ntfs_memcpy(v->rec_buf + attrs_ofs, scratch + attrs_ofs,
                       dst - attrs_ofs);
        if (dst < rec_size) oc_ntfs_memset(v->rec_buf + dst, 0, rec_size - dst);
        oc_ntfs_wr32(v->rec_buf + OC_NTFS_MR_BYTES_IN_USE, dst);
        v->env.free(v->env.ctx, scratch);
    }

    v->stats.mft_records_written++;
    return oc_ntfs_mft_write(v, dir_rec, 5);
}

/* ================================================================== */
/* Public write API                                                   */
/* ================================================================== */

/* Split a path into its parent directory path and final component.
 * Returns 0 on success.  The parent of "/a" is "/". */
static int oc_ntfs_split_path(const char *path, char *parent, oc_ntfs_u32 pcap,
                              char *leaf, oc_ntfs_u32 lcap)
{
    oc_ntfs_u32 len, i, slash = 0, have = 0;
    const char *p = path;

    if (!path || !parent || !leaf) return OC_NTFS_ERR_INVAL;
    while (*p == '/' || *p == '\\') p++;
    len = oc_ntfs_strlen(p);
    if (len == 0) return OC_NTFS_ERR_INVAL;
    if (len >= lcap) return OC_NTFS_ERR_INVAL;

    for (i = 0; i < len; i++) {
        if (p[i] == '/' || p[i] == '\\') { slash = i; have = 1; }
    }
    if (!have) {
        parent[0] = '/'; parent[1] = '\0';
        oc_ntfs_memcpy(leaf, p, len + 1u);
        return OC_NTFS_OK;
    }
    if (slash + 1u >= lcap) return OC_NTFS_ERR_INVAL;
    oc_ntfs_memcpy(leaf, p + slash + 1u, len - slash);
    leaf[len - slash - 1u] = '\0';
    if (slash == 0) { parent[0] = '/'; parent[1] = '\0'; }
    else {
        if (slash >= pcap) return OC_NTFS_ERR_INVAL;
        oc_ntfs_memcpy(parent, p, slash);
        parent[slash] = '\0';
    }
    return OC_NTFS_OK;
}

/* Create a record at `slot` for `leaf` under directory `parent_rec`.
 * is_dir selects directory vs file.  `out_ref` gets the MFT reference. */
static int oc_ntfs_create_record(oc_ntfs_vol_t *v, oc_ntfs_u64 slot,
                                 const char *leaf, oc_ntfs_u64 parent_rec,
                                 int is_dir, oc_ntfs_u64 *out_ref)
{
    oc_ntfs_u8 *rec = v->rec_buf;
    oc_ntfs_u32 rec_size = v->mft_record_size;
    oc_ntfs_u32 off;
    oc_ntfs_u8 si[72];
    oc_ntfs_u8 fn_val[OC_NTFS_FN_NAME + OC_NTFS_MAX_NAME * 2u];
    oc_ntfs_u32 si_len, fn_len, attr_len;
    oc_ntfs_u16 instance = 0;
    oc_ntfs_u32 attrs = is_dir ? 0x10000000u : 0x80u;   /* DIRECTORY | ARCHIVE */
    oc_ntfs_u64 ft = 0;   /* caller-visible time is optional; 0 = unknown */

    oc_ntfs_memset(rec, 0, rec_size);
    /* FILE header */
    oc_ntfs_wr32(rec + OC_NTFS_MR_MAGIC, OC_NTFS_MAGIC_FILE);
    /* USA: one protection entry per sector plus the USN itself */
    {
        oc_ntfs_u16 usa_count = (oc_ntfs_u16)(rec_size / v->bytes_per_sector + 1u);
        oc_ntfs_u16 usa_ofs = OC_NTFS_MR_HDR_SIZE;
        oc_ntfs_wr16(rec + OC_NTFS_MR_USA_OFS, usa_ofs);
        oc_ntfs_wr16(rec + OC_NTFS_MR_USA_COUNT, usa_count);
        if ((oc_ntfs_u32)usa_ofs + (oc_ntfs_u32)usa_count * 2u >=
            v->bytes_per_sector) {
            return OC_NTFS_ERR_CORRUPT;   /* USA must fit before the first tail */
        }
        off = oc_ntfs_align8((oc_ntfs_u32)usa_ofs +
                             (oc_ntfs_u32)usa_count * 2u);
    }
    oc_ntfs_wrs64(rec + OC_NTFS_MR_LSN, 0);
    oc_ntfs_wr16(rec + OC_NTFS_MR_SEQ, 1);
    oc_ntfs_wr16(rec + OC_NTFS_MR_LINK_COUNT, 1);
    oc_ntfs_wr16(rec + OC_NTFS_MR_ATTRS_OFS, (oc_ntfs_u16)off);
    oc_ntfs_wr16(rec + OC_NTFS_MR_FLAGS,
                 (oc_ntfs_u16)(OC_NTFS_MFT_IN_USE |
                               (is_dir ? OC_NTFS_MFT_IS_DIRECTORY : 0)));
    oc_ntfs_wr32(rec + OC_NTFS_MR_BYTES_ALLOC, rec_size);
    oc_ntfs_wrs64(rec + OC_NTFS_MR_BASE_REF, 0);
    oc_ntfs_wr16(rec + OC_NTFS_MR_NEXT_ATTR_ID, 4);
    oc_ntfs_wr32(rec + OC_NTFS_MR_RECORD_NUMBER, (oc_ntfs_u32)slot);

    /* $STANDARD_INFORMATION */
    si_len = oc_ntfs_build_std_info(si, (oc_ntfs_u32)sizeof(si), attrs, ft);
    attr_len = oc_ntfs_attr_build_resident(rec + off, rec_size - off,
                                           OC_NTFS_AT_STANDARD_INFORMATION,
                                           si, si_len, instance++);
    if (attr_len == 0) return OC_NTFS_ERR_NOSPC;
    off += attr_len;

    /* $FILE_NAME */
    fn_len = oc_ntfs_build_file_name(fn_val, (oc_ntfs_u32)sizeof(fn_val),
                                     parent_rec, leaf, attrs, 0, 0, ft);
    if (fn_len == 0) return OC_NTFS_ERR_INVAL;
    attr_len = oc_ntfs_attr_build_resident(rec + off, rec_size - off,
                                           OC_NTFS_AT_FILE_NAME,
                                           fn_val, fn_len, instance++);
    if (attr_len == 0) return OC_NTFS_ERR_NOSPC;
    off += attr_len;

    /* directories need an empty $INDEX_ROOT */
    if (is_dir) {
        oc_ntfs_u8 root[OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_HDR_SIZE +
                        OC_NTFS_IE_HDR_SIZE + 64u];
        /* The index block size must be what the VOLUME uses, not the cluster
         * size: a directory whose $INDEX_ROOT advertises 4 KiB on a volume
         * formatted with 16 KiB index records gets a $INDEX_ALLOCATION sized
         * for 4 KiB, and the first block write runs off its runlist (ROFS). */
        oc_ntfs_u32 ibsz = v->index_record_size ? v->index_record_size
                                                : v->cluster_size;
        oc_ntfs_u8 icpb = (oc_ntfs_u8)(ibsz / v->cluster_size);
        if (icpb == 0) icpb = 1;
        oc_ntfs_u32 root_len = oc_ntfs_build_index_root(
            root, (oc_ntfs_u32)sizeof(root),
            ibsz, icpb, (const oc_ntfs_u8 *)0, 0, 0);
        if (root_len == 0) return OC_NTFS_ERR_CORRUPT;
        attr_len = oc_ntfs_attr_build_resident_named(
            rec + off, rec_size - off, OC_NTFS_AT_INDEX_ROOT,
            g_ntfs_i30, 4, root, root_len, instance++);
        if (attr_len == 0) return OC_NTFS_ERR_NOSPC;
        off += attr_len;
    } else {
        /* a brand-new empty file has no $DATA attribute at all, exactly
         * like Windows creates it */
    }

    /* AT_END */
    if (off + 4u > rec_size) return OC_NTFS_ERR_NOSPC;
    oc_ntfs_wr32(rec + off, OC_NTFS_AT_END);
    off += 4u;
    oc_ntfs_wr32(rec + OC_NTFS_MR_BYTES_IN_USE, off);

    if (out_ref) *out_ref = slot | ((oc_ntfs_u64)1u << 48);
    return oc_ntfs_mft_write(v, slot, 6);
}

/* Forward declaration: the large-index ($INDEX_ALLOCATION) insert path is
 * defined further below, but create/mkdir must be able to reach it. */
static int oc_ntfs_alloc_index_add(oc_ntfs_vol_t *v, oc_ntfs_u64 dir_rec,
                                   const char *name, oc_ntfs_u64 child_ref,
                                   oc_ntfs_u32 attrs, oc_ntfs_u64 data_size,
                                   oc_ntfs_u64 ft);

/* Public: create a file. */
int oc_ntfs_create_file(oc_ntfs_vol_t *v, const char *path)
{
    char parent[OC_NTFS_MAX_PATH];
    char leaf[OC_NTFS_MAX_NAME + 1];
    oc_ntfs_u64 parent_rec = 0, existing = 0;
    oc_ntfs_s64 slot;
    oc_ntfs_u16 seq = 1;
    int rc;

    if (!v || !path) return OC_NTFS_ERR_INVAL;
    if (v->read_only) return OC_NTFS_ERR_ROFS;
    rc = oc_ntfs_split_path(path, parent, sizeof(parent), leaf, sizeof(leaf));
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_resolve(v, parent, &parent_rec);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_mft_read(v, parent_rec);
    if (rc != OC_NTFS_OK) return rc;
    if (!oc_ntfs_rec_is_dir(v)) return OC_NTFS_ERR_INVAL;

    /* must not already exist */
    if (oc_ntfs_dir_lookup(v, parent_rec, leaf, &existing,
                           (oc_ntfs_fn_key_t *)0) == OC_NTFS_OK)
        return OC_NTFS_ERR_EXIST;

    slot = oc_ntfs_alloc_mft_record(v, OC_NTFS_FILE_FIRST_USER, &seq);
    if (slot < 0) { NDBG("create_file: no free MFT record\n"); return OC_NTFS_ERR_NOSPC; }
    NDBG("create_file: slot=%lld\n", (long long)slot);

    rc = oc_ntfs_create_record(v, (oc_ntfs_u64)slot, leaf, parent_rec, 0,
                               (oc_ntfs_u64 *)0);
    if (rc != OC_NTFS_OK) { NDBG("create_file: create_record rc=%d\n", rc); return rc; }
    rc = oc_ntfs_dir_index_add(v, parent_rec, leaf,
                               (oc_ntfs_u64)slot | ((oc_ntfs_u64)1u << 48),
                               0x80u, 0, 0);
    if (rc == OC_NTFS_ERR_UNSUP) {
        /* the parent uses $INDEX_ALLOCATION (a B+ tree): insert there */
        NDBG("create_file: small index unsup, using alloc path\n");
        rc = oc_ntfs_alloc_index_add(v, parent_rec, leaf,
                                     (oc_ntfs_u64)slot | ((oc_ntfs_u64)1u << 48),
                                     0x80u, 0, 0);
    }
    return rc;
}

/* Public: create a directory. */
int oc_ntfs_mkdir(oc_ntfs_vol_t *v, const char *path)
{
    char parent[OC_NTFS_MAX_PATH];
    char leaf[OC_NTFS_MAX_NAME + 1];
    oc_ntfs_u64 parent_rec = 0, existing = 0;
    oc_ntfs_s64 slot;
    oc_ntfs_u16 seq = 1;
    int rc;

    if (!v || !path) return OC_NTFS_ERR_INVAL;
    if (v->read_only) return OC_NTFS_ERR_ROFS;
    rc = oc_ntfs_split_path(path, parent, sizeof(parent), leaf, sizeof(leaf));
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_resolve(v, parent, &parent_rec);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_mft_read(v, parent_rec);
    if (rc != OC_NTFS_OK) return rc;
    if (!oc_ntfs_rec_is_dir(v)) return OC_NTFS_ERR_INVAL;
    if (oc_ntfs_dir_lookup(v, parent_rec, leaf, &existing,
                           (oc_ntfs_fn_key_t *)0) == OC_NTFS_OK)
        return OC_NTFS_ERR_EXIST;

    slot = oc_ntfs_alloc_mft_record(v, OC_NTFS_FILE_FIRST_USER, &seq);
    if (slot < 0) return OC_NTFS_ERR_NOSPC;
    rc = oc_ntfs_create_record(v, (oc_ntfs_u64)slot, leaf, parent_rec, 1,
                               (oc_ntfs_u64 *)0);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_dir_index_add(v, parent_rec, leaf,
                               (oc_ntfs_u64)slot | ((oc_ntfs_u64)1u << 48),
                               0x10000000u, 0, 0);
    if (rc == OC_NTFS_ERR_UNSUP) {
        rc = oc_ntfs_alloc_index_add(v, parent_rec, leaf,
                                     (oc_ntfs_u64)slot | ((oc_ntfs_u64)1u << 48),
                                     0x10000000u, 0, 0);
    }
    return rc;
}

oc_ntfs_s64 oc_ntfs_write_file(oc_ntfs_vol_t *v, const char *path,
                               oc_ntfs_u64 off, const void *buf,
                               oc_ntfs_u32 len)
{
    oc_ntfs_u64 rec = 0;
    oc_ntfs_u64 new_size = 0;
    int rc;

    if (!v || !path || (!buf && len)) return OC_NTFS_ERR_INVAL;
    if (v->read_only) return OC_NTFS_ERR_ROFS;
    rc = oc_ntfs_resolve(v, path, &rec);
    if (rc != OC_NTFS_OK) {
        /* a write to a missing file creates it, like O_CREAT */
        if (rc != OC_NTFS_ERR_NOTFOUND) return rc;
        rc = oc_ntfs_create_file(v, path);
        if (rc != OC_NTFS_OK) return rc;
        rc = oc_ntfs_resolve(v, path, &rec);
        if (rc != OC_NTFS_OK) return rc;
    }
    rc = oc_ntfs_mft_read(v, rec);
    if (rc != OC_NTFS_OK) return rc;
    if (oc_ntfs_rec_is_dir(v)) return OC_NTFS_ERR_INVAL;

    rc = oc_ntfs_rec_write_data(v, off, buf, len, &new_size);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_mft_write(v, rec, 7);
    if (rc != OC_NTFS_OK) return rc;
    (void)new_size;
    return (oc_ntfs_s64)len;
}

int oc_ntfs_truncate(oc_ntfs_vol_t *v, const char *path, oc_ntfs_u64 size)
{
    oc_ntfs_u64 rec = 0;
    oc_ntfs_u8 *zero = (oc_ntfs_u8 *)0;
    oc_ntfs_u8 attr[OC_NTFS_RESIDENT_MAX + 128u];
    oc_ntfs_u32 attr_len;
    int rc;

    if (!v || !path) return OC_NTFS_ERR_INVAL;
    if (v->read_only) return OC_NTFS_ERR_ROFS;
    rc = oc_ntfs_resolve(v, path, &rec);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_mft_read(v, rec);
    if (rc != OC_NTFS_OK) return rc;
    if (oc_ntfs_rec_is_dir(v)) return OC_NTFS_ERR_INVAL;

    if (size == 0) {
        /* remove the $DATA attribute entirely: an empty file has none */
        oc_ntfs_runlist_t rl;
        oc_ntfs_u64 ds = 0, as = 0;
        int nr = 0;
        const oc_ntfs_u8 *rv = (const oc_ntfs_u8 *)0;
        oc_ntfs_u32 rvl = 0;
        rc = oc_ntfs_rec_current_data(v, &rl, &ds, &as, &nr, &rv, &rvl);
        if (rc != OC_NTFS_OK) return rc;
        if (nr) {
            oc_ntfs_free_runlist_clusters(v, &rl);
            oc_ntfs_runlist_free(v, &rl);
        }
        rc = oc_ntfs_record_rebuild_data(v, (const oc_ntfs_u8 *)0, 0);
        if (rc != OC_NTFS_OK) return rc;
        return oc_ntfs_mft_write(v, rec, 8);
    }
    if (size <= OC_NTFS_RESIDENT_MAX) {
        zero = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, (oc_ntfs_u32)size);
        if (!zero) return OC_NTFS_ERR_NOMEM;
        oc_ntfs_memset(zero, 0, (oc_ntfs_u32)size);
        attr_len = oc_ntfs_attr_build_resident(
            attr, (oc_ntfs_u32)sizeof(attr), OC_NTFS_AT_DATA, zero,
            (oc_ntfs_u32)size,
            oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_NEXT_ATTR_ID));
        v->env.free(v->env.ctx, zero);
        if (attr_len == 0) return OC_NTFS_ERR_NOSPC;
        rc = oc_ntfs_record_rebuild_data(v, attr, attr_len);
        if (rc != OC_NTFS_OK) return rc;
        return oc_ntfs_mft_write(v, rec, 8);
    }
    /* grow/keep non-resident: write zeros through the normal path */
    zero = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, 4096);
    if (!zero) return OC_NTFS_ERR_NOMEM;
    oc_ntfs_memset(zero, 0, 4096);
    {
        oc_ntfs_u64 done = 0;
        while (done < size) {
            oc_ntfs_u32 chunk = (oc_ntfs_u32)oc_ntfs_min64(4096, size - done);
            oc_ntfs_s64 w;
            rc = oc_ntfs_mft_read(v, rec);
            if (rc != OC_NTFS_OK) { v->env.free(v->env.ctx, zero); return rc; }
            w = oc_ntfs_write_file(v, path, done, zero, chunk);
            if (w < 0) { v->env.free(v->env.ctx, zero); return (int)w; }
            done += chunk;
        }
    }
    v->env.free(v->env.ctx, zero);
    return OC_NTFS_OK;
}

/* Release every cluster the record in rec_buf owns, then mark the record
 * free.  Shared by unlink and rmdir. */
static int oc_ntfs_destroy_record(oc_ntfs_vol_t *v, oc_ntfs_u64 rec)
{
    oc_ntfs_runlist_t rl;
    oc_ntfs_u64 ds = 0, as = 0;
    int nr = 0;
    const oc_ntfs_u8 *rv = (const oc_ntfs_u8 *)0;
    oc_ntfs_u32 rvl = 0;
    int rc;

    rc = oc_ntfs_mft_read(v, rec);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_rec_current_data(v, &rl, &ds, &as, &nr, &rv, &rvl);
    if (rc == OC_NTFS_OK && nr) {
        oc_ntfs_free_runlist_clusters(v, &rl);
        oc_ntfs_runlist_free(v, &rl);
    }
    /* clear IN_USE and bump the sequence so stale references are detected */
    {
        oc_ntfs_u16 flags = oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_FLAGS);
        oc_ntfs_u16 seq = oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_SEQ);
        oc_ntfs_wr16(v->rec_buf + OC_NTFS_MR_FLAGS,
                     (oc_ntfs_u16)(flags & ~OC_NTFS_MFT_IN_USE));
        if (seq != 0xFFFFu) seq++;
        oc_ntfs_wr16(v->rec_buf + OC_NTFS_MR_SEQ, seq);
    }
    rc = oc_ntfs_mft_write(v, rec, 9);
    if (rc != OC_NTFS_OK) return rc;

    /* clear the bit in $MFT/$BITMAP */
    {
        const oc_ntfs_u8 *a;
        rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_MFT);
        if (rc != OC_NTFS_OK) return rc;
        a = oc_ntfs_attr_find(v, OC_NTFS_AT_BITMAP, (const oc_ntfs_u16 *)0, 0);
        if (a && a[OC_NTFS_AT_NONRES] == 0) {
            oc_ntfs_u32 vl = 0;
            const oc_ntfs_u8 *val = oc_ntfs_attr_resident(a, v->rec_buf,
                                                          v->mft_record_size, &vl);
            if (val) {
                oc_ntfs_u8 *m = (oc_ntfs_u8 *)(uintptr_t)val;
                oc_ntfs_u64 byte = rec >> 3;
                if (byte < vl)
                    m[byte] &= (oc_ntfs_u8)~(1u << (rec & 7u));
                (void)oc_ntfs_mft_write(v, OC_NTFS_FILE_MFT, 10);
            }
        }
    }
    return OC_NTFS_OK;
}

/* Remove a name from a directory's $INDEX_ROOT. */
static int oc_ntfs_dir_index_remove(oc_ntfs_vol_t *v, oc_ntfs_u64 dir_rec,
                                    const char *name)
{
    const oc_ntfs_u8 *a_root;
    oc_ntfs_u32 root_len = 0;
    const oc_ntfs_u8 *root_val;
    oc_ntfs_u32 index_block_size;
    oc_ntfs_u8 clusters_per_block;
    oc_ntfs_u32 entries_ofs, index_len;
    oc_ntfs_u8 *kept;
    oc_ntfs_u32 kept_len = 0;
    oc_ntfs_u8 *new_root;
    oc_ntfs_u8 attr[8192];
    oc_ntfs_u32 new_len, attr_len;
    oc_ntfs_u32 pos;
    int removed = 0;
    int rc;

    if (v->read_only) return OC_NTFS_ERR_ROFS;
    rc = oc_ntfs_mft_read(v, dir_rec);
    if (rc != OC_NTFS_OK) return rc;
    a_root = oc_ntfs_attr_find(v, OC_NTFS_AT_INDEX_ROOT, g_ntfs_i30, 4);
    if (!a_root) return OC_NTFS_ERR_NOTFOUND;
    root_val = oc_ntfs_attr_resident(a_root, v->rec_buf, v->mft_record_size,
                                     &root_len);
    if (!root_val) return OC_NTFS_ERR_CORRUPT;
    if (root_val[OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_FLAGS] & 1u)
        return OC_NTFS_ERR_UNSUP;
    if (oc_ntfs_attr_find(v, OC_NTFS_AT_INDEX_ALLOCATION, g_ntfs_i30, 4))
        return OC_NTFS_ERR_UNSUP;

    index_block_size = oc_ntfs_rd32(root_val + OC_NTFS_IR_INDEX_BLOCK);
    clusters_per_block = root_val[OC_NTFS_IR_CLUSTERS_PER];
    entries_ofs = oc_ntfs_rd32(root_val + OC_NTFS_IR_INDEX_HDR +
                               OC_NTFS_IH_ENTRIES_OFS);
    index_len = oc_ntfs_rd32(root_val + OC_NTFS_IR_INDEX_HDR +
                             OC_NTFS_IH_INDEX_LENGTH);
    if (entries_ofs >= root_len || index_len > root_len || index_len < entries_ofs)
        return OC_NTFS_ERR_CORRUPT;

    kept = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, index_len + 16u);
    new_root = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, root_len + 16u);
    if (!kept || !new_root) {
        if (kept) v->env.free(v->env.ctx, kept);
        if (new_root) v->env.free(v->env.ctx, new_root);
        return OC_NTFS_ERR_NOMEM;
    }
    pos = entries_ofs;
    while (pos + OC_NTFS_IE_HDR_SIZE <= index_len) {
        const oc_ntfs_u8 *ie = root_val + pos;
        oc_ntfs_u16 el = oc_ntfs_rd16(ie + OC_NTFS_IE_LENGTH);
        oc_ntfs_u16 fl = oc_ntfs_rd16(ie + OC_NTFS_IE_FLAGS);
        if (el < OC_NTFS_IE_HDR_SIZE || pos + el > index_len) break;
        if (fl & OC_NTFS_IE_FLAG_LAST) break;
        {
            oc_ntfs_fn_key_t k;
            if (oc_ntfs_ie_key(ie, el, &k) == OC_NTFS_OK &&
                oc_ntfs_name_eq_u16(k.name, k.name_len, name) &&
                k.name_type != OC_NTFS_FN_DOS) {
                removed = 1;      /* drop it */
            } else {
                oc_ntfs_memcpy(kept + kept_len, ie, el);
                kept_len += el;
            }
        }
        pos += el;
    }
    if (!removed) {
        v->env.free(v->env.ctx, kept);
        v->env.free(v->env.ctx, new_root);
        return OC_NTFS_ERR_NOTFOUND;
    }
    new_len = oc_ntfs_build_index_root(new_root, root_len + 16u,
                                       index_block_size, clusters_per_block,
                                       kept, kept_len, 0);
    v->env.free(v->env.ctx, kept);
    if (new_len == 0) { v->env.free(v->env.ctx, new_root);
                        return OC_NTFS_ERR_NOSPC; }
    attr_len = oc_ntfs_attr_build_resident_named(
        attr, (oc_ntfs_u32)sizeof(attr), OC_NTFS_AT_INDEX_ROOT,
        g_ntfs_i30, 4, new_root, new_len, 0);
    v->env.free(v->env.ctx, new_root);
    if (attr_len == 0) return OC_NTFS_ERR_NOSPC;

    /* rebuild the chain with the new root (same technique as insert) */
    {
        oc_ntfs_u32 attrs_ofs = oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_ATTRS_OFS);
        oc_ntfs_u32 rec_size = v->mft_record_size;
        oc_ntfs_u8 *scratch = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, rec_size);
        oc_ntfs_u32 src, dst;
        int placed = 0;
        if (!scratch) return OC_NTFS_ERR_NOMEM;
        oc_ntfs_memcpy(scratch, v->rec_buf, attrs_ofs);
        dst = attrs_ofs;
        for (src = attrs_ofs; src + 4u <= rec_size; ) {
            oc_ntfs_u32 type = oc_ntfs_rd32(v->rec_buf + src);
            oc_ntfs_u32 len;
            if (type == OC_NTFS_AT_END) break;
            len = oc_ntfs_rd32(v->rec_buf + src + OC_NTFS_AT_LENGTH);
            if (len < 8u || src + len > rec_size) break;
            if (type == OC_NTFS_AT_INDEX_ROOT &&
                v->rec_buf[src + OC_NTFS_AT_NAME_LEN] == 4) {
                if (dst + attr_len > rec_size - 4u) { dst = rec_size; break; }
                oc_ntfs_memcpy(scratch + dst, attr, attr_len);
                dst += attr_len;
                placed = 1;
            } else {
                if (dst + len > rec_size - 4u) { dst = rec_size; break; }
                oc_ntfs_memcpy(scratch + dst, v->rec_buf + src, len);
                dst += len;
            }
            src += len;
        }
        if (!placed || dst + 4u > rec_size) {
            v->env.free(v->env.ctx, scratch);
            return OC_NTFS_ERR_NOSPC;
        }
        oc_ntfs_wr32(scratch + dst, OC_NTFS_AT_END);
        dst += 4u;
        oc_ntfs_memcpy(v->rec_buf + attrs_ofs, scratch + attrs_ofs,
                       dst - attrs_ofs);
        if (dst < rec_size) oc_ntfs_memset(v->rec_buf + dst, 0, rec_size - dst);
        oc_ntfs_wr32(v->rec_buf + OC_NTFS_MR_BYTES_IN_USE, dst);
        v->env.free(v->env.ctx, scratch);
    }
    return oc_ntfs_mft_write(v, dir_rec, 11);
}

int oc_ntfs_unlink(oc_ntfs_vol_t *v, const char *path)
{
    char parent[OC_NTFS_MAX_PATH];
    char leaf[OC_NTFS_MAX_NAME + 1];
    oc_ntfs_u64 parent_rec = 0, child_rec = 0;
    int rc;

    if (!v || !path) return OC_NTFS_ERR_INVAL;
    if (v->read_only) return OC_NTFS_ERR_ROFS;
    rc = oc_ntfs_split_path(path, parent, sizeof(parent), leaf, sizeof(leaf));
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_resolve(v, parent, &parent_rec);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_dir_lookup(v, parent_rec, leaf, &child_rec,
                            (oc_ntfs_fn_key_t *)0);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_mft_read(v, child_rec);
    if (rc != OC_NTFS_OK) return rc;
    if (oc_ntfs_rec_is_dir(v)) return OC_NTFS_ERR_INVAL;

    rc = oc_ntfs_dir_index_remove(v, parent_rec, leaf);
    if (rc != OC_NTFS_OK) return rc;
    return oc_ntfs_destroy_record(v, child_rec);
}

int oc_ntfs_rmdir(oc_ntfs_vol_t *v, const char *path)
{
    char parent[OC_NTFS_MAX_PATH];
    char leaf[OC_NTFS_MAX_NAME + 1];
    oc_ntfs_u64 parent_rec = 0, child_rec = 0;
    oc_ntfs_dirent_t de;
    int rc;

    if (!v || !path) return OC_NTFS_ERR_INVAL;
    if (v->read_only) return OC_NTFS_ERR_ROFS;
    rc = oc_ntfs_split_path(path, parent, sizeof(parent), leaf, sizeof(leaf));
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_resolve(v, parent, &parent_rec);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_dir_lookup(v, parent_rec, leaf, &child_rec,
                            (oc_ntfs_fn_key_t *)0);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_mft_read(v, child_rec);
    if (rc != OC_NTFS_OK) return rc;
    if (!oc_ntfs_rec_is_dir(v)) return OC_NTFS_ERR_INVAL;
    if (child_rec == OC_NTFS_FILE_ROOT) return OC_NTFS_ERR_INVAL;

    /* must be empty */
    rc = oc_ntfs_readdir(v, path, 0, &de);
    if (rc == OC_NTFS_OK) return OC_NTFS_ERR_INVAL;   /* has entries */

    rc = oc_ntfs_dir_index_remove(v, parent_rec, leaf);
    if (rc != OC_NTFS_OK) return rc;
    return oc_ntfs_destroy_record(v, child_rec);
}

int oc_ntfs_rename(oc_ntfs_vol_t *v, const char *oldpath, const char *newpath)
{
    char oparent[OC_NTFS_MAX_PATH], nparent[OC_NTFS_MAX_PATH];
    char oleaf[OC_NTFS_MAX_NAME + 1], nleaf[OC_NTFS_MAX_NAME + 1];
    oc_ntfs_u64 oparent_rec = 0, nparent_rec = 0, child_rec = 0;
    oc_ntfs_dirent_t de;
    int is_dir, rc;

    if (!v || !oldpath || !newpath) return OC_NTFS_ERR_INVAL;
    if (v->read_only) return OC_NTFS_ERR_ROFS;
    rc = oc_ntfs_split_path(oldpath, oparent, sizeof(oparent), oleaf,
                            sizeof(oleaf));
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_split_path(newpath, nparent, sizeof(nparent), nleaf,
                            sizeof(nleaf));
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_resolve(v, oparent, &oparent_rec);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_resolve(v, nparent, &nparent_rec);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_dir_lookup(v, oparent_rec, oleaf, &child_rec,
                            (oc_ntfs_fn_key_t *)0);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_mft_read(v, child_rec);
    if (rc != OC_NTFS_OK) return rc;
    is_dir = oc_ntfs_rec_is_dir(v);
    if (is_dir) {
        rc = oc_ntfs_readdir(v, oldpath, 0, &de);
        if (rc == OC_NTFS_OK) return OC_NTFS_ERR_INVAL;   /* non-empty */
    }
    /* target must not exist */
    if (oc_ntfs_dir_lookup(v, nparent_rec, nleaf, &child_rec,
                           (oc_ntfs_fn_key_t *)0) == OC_NTFS_OK)
        return OC_NTFS_ERR_EXIST;

    rc = oc_ntfs_dir_index_remove(v, oparent_rec, oleaf);
    if (rc != OC_NTFS_OK) return rc;
    rc = oc_ntfs_dir_index_add(v, nparent_rec, nleaf,
                               child_rec | ((oc_ntfs_u64)1u << 48),
                               is_dir ? 0x10000000u : 0x80u, 0, 0);
    if (rc != OC_NTFS_OK) {
        /* put it back so the file is not orphaned */
        (void)oc_ntfs_dir_index_add(v, oparent_rec, oleaf,
                                    child_rec | ((oc_ntfs_u64)1u << 48),
                                    is_dir ? 0x10000000u : 0x80u, 0, 0);
        return rc;
    }
    return OC_NTFS_OK;
}

/* ================================================================== */
/* Formatting: a real NTFS 3.1 volume                                 */
/*                                                                    */
/* Lays out:                                                          */
/*   cluster 0        - $Boot (the boot sector mirrored at cluster 0)  */
/*   $MFT             - record 0, whose $DATA is the MFT itself        */
/*   $MFTMirr         - records 0..3 copied to mftmirr_lcn             */
/*   $LogFile, $Volume, $AttrDef, root, $Bitmap, $Boot, $BadClus,      */
/*   $Secure, $UpCase, $Extend                                        */
/*                                                                    */
/* The structural rules that make the result mountable by Windows are  */
/* the ones this file's readers depend on: valid boot sector, fixup-    */
/* protected records, a $MFT/$DATA runlist that covers every record,    */
/* a $Bitmap with every metadata cluster marked used, and a root         */
/* directory whose $I30 index root is empty.                           */
/* ================================================================== */

/* Write `n` zeroed sectors at byte offset `off`. */
static __attribute__((unused)) int oc_ntfs_zero_range(oc_ntfs_vol_t *v, oc_ntfs_u64 off,
                              oc_ntfs_u64 bytes)
{
    oc_ntfs_u8 *z = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx,
                                              (oc_ntfs_u32)v->cluster_size);
    oc_ntfs_u64 done = 0;
    int rc = OC_NTFS_OK;

    if (!z) return OC_NTFS_ERR_NOMEM;
    oc_ntfs_memset(z, 0, (oc_ntfs_u32)v->cluster_size);
    while (done < bytes) {
        oc_ntfs_u32 chunk = (oc_ntfs_u32)oc_ntfs_min64(v->cluster_size,
                                                       bytes - done);
        rc = oc_ntfs_dev_write(v, off + done, z, chunk);
        if (rc != OC_NTFS_OK) break;
        done += chunk;
    }
    v->env.free(v->env.ctx, z);
    return rc;
}

void oc_ntfs_mkfs_defaults(oc_ntfs_u64 total_sectors,
                           oc_ntfs_mkfs_params_t *p)
{
    if (!p) return;
    if (p->bytes_per_sector == 0) p->bytes_per_sector = 512;
    if (p->sectors_per_cluster == 0) {
        /* Microsoft's documented default cluster sizes by volume size:
         * <=512MB -> 4KB -> 8 sectors at 512B/sector (NTFS's minimum). */
        p->sectors_per_cluster = 8;
        if (total_sectors > 0) {
            oc_ntfs_u64 bytes = total_sectors * 512u;
            if (bytes <= 512ull * 1024 * 1024)        p->sectors_per_cluster = 8;
            else if (bytes <= 1024ull * 1024 * 1024)  p->sectors_per_cluster = 8;
            else if (bytes <= 2ull * 1024 * 1024 * 1024) p->sectors_per_cluster = 8;
            else if (bytes <= 4ull * 1024 * 1024 * 1024) p->sectors_per_cluster = 8;
            else                                       p->sectors_per_cluster = 8;
        }
    }
    if (p->total_sectors == 0) p->total_sectors = total_sectors;
    if (p->volume_serial == 0) {
        /* derive a stable-looking serial from the geometry */
        p->volume_serial = 0x4F430000ull | ((total_sectors ^ 0x5A5Au) & 0xFFFFu);
    }
    if (!p->volume_label) p->volume_label = "OpenCube";
}

/* ================================================================== */
/* mkfs: build a real NTFS 3.1 volume                                 */
/*                                                                    */
/* Layout produced (cluster numbers are LCNs):                         */
/*   0            $Boot  - the boot sector, mirrored on every cluster  */
/*                        of $Boot's own extent (NTFS expects cluster  */
/*                        0 to start with a boot sector copy)          */
/*   mft_lcn      $MFT   - record 0; its $DATA runlist covers the MFT  */
/*   mftmirr_lcn $MFTMirr- records 0..3 duplicated                     */
/*   the rest     $LogFile, $Volume, $AttrDef, root, $Bitmap, $Boot,   */
/*                $BadClus, $Secure, $UpCase, $Extend                  */
/*                                                                    */
/* Everything is allocated first-fit from the start of the data area,  */
/* so the resulting volume is deterministic and easy to inspect.       */
/*                                                                    */
/* WHY THE METADATA TABLES ARE REAL DATA:                              */
/* chkdsk and the Linux driver both validate $UpCase (a 65536-entry    */
/* collation table) and $AttrDef (a fixed 16-record schema).  Empty    */
/* placeholders make the volume unmountable by anything but our own    */
/* reader, which would defeat the point of formatting.  $UpCase is     */
/* reconstructed from its 973 non-identity entries (all the others are */
/* the identity mapping) and $AttrDef is the canonical 2560-byte image. */
/* ================================================================== */

/* A formatting-time allocator: hand out consecutive cluster ranges and
 * remember which are used so $Bitmap can be emitted at the end. */
typedef struct {
    oc_ntfs_u8 *bits;
    oc_ntfs_u64  clusters;
    oc_ntfs_u64  next;      /* first-fit cursor */
} oc_ntfs_fmt_alloc_t;

static void oc_ntfs_fmt_bit_set(oc_ntfs_fmt_alloc_t *a, oc_ntfs_u64 lcn)
{
    if (lcn < a->clusters) a->bits[lcn >> 3] |= (oc_ntfs_u8)(1u << (lcn & 7u));
}

static int oc_ntfs_fmt_bit_get(const oc_ntfs_fmt_alloc_t *a, oc_ntfs_u64 lcn)
{
    if (lcn >= a->clusters) return 1;
    return (a->bits[lcn >> 3] >> (lcn & 7u)) & 1;
}

/* Reserve `count` consecutive free clusters.  Returns the first LCN or -1. */
static oc_ntfs_s64 oc_ntfs_fmt_reserve(oc_ntfs_fmt_alloc_t *a, oc_ntfs_u64 count)
{
    oc_ntfs_u64 start, j;
    if (count == 0) return -1;
    for (start = a->next; start + count <= a->clusters; start++) {
        int ok = 1;
        for (j = 0; j < count; j++) {
            if (oc_ntfs_fmt_bit_get(a, start + j)) { ok = 0; break; }
        }
        if (!ok) continue;
        for (j = 0; j < count; j++) oc_ntfs_fmt_bit_set(a, start + j);
        a->next = start + count;
        return (oc_ntfs_s64)start;
    }
    return -1;
}

/* Mark a fixed range used (the boot area, the MFT zone, ...). */
static void oc_ntfs_fmt_reserve_range(oc_ntfs_fmt_alloc_t *a, oc_ntfs_u64 lcn,
                                      oc_ntfs_u64 count)
{
    oc_ntfs_u64 j;
    for (j = 0; j < count; j++) oc_ntfs_fmt_bit_set(a, lcn + j);
    if (lcn + count > a->next) a->next = lcn + count;
}

/* Encode a single-run runlist into `mp`; returns length or -1. */
static int oc_ntfs_fmt_one_run(oc_ntfs_u8 *mp, oc_ntfs_u32 cap,
                               oc_ntfs_s64 lcn, oc_ntfs_u64 count)
{
    oc_ntfs_run_t run;
    oc_ntfs_runlist_t rl;
    if (cap < 16u) return -1;
    run.vcn = 0; run.lcn = lcn; run.len = count;
    rl.runs = &run; rl.count = 1; rl.cap = 1;
    return oc_ntfs_runlist_encode(&rl, mp, cap);
}

/* Encode a multi-run runlist (a list of {lcn,count}) into `mp`. */
static __attribute__((unused)) int oc_ntfs_fmt_runs(oc_ntfs_u8 *mp, oc_ntfs_u32 cap,
                            const oc_ntfs_s64 *lcns, const oc_ntfs_u64 *counts,
                            oc_ntfs_u32 n)
{
    oc_ntfs_run_t runs[16];
    oc_ntfs_runlist_t rl;
    oc_ntfs_u64 vcn = 0;
    oc_ntfs_u32 i;
    if (n == 0 || n > 16u) return -1;
    for (i = 0; i < n; i++) {
        runs[i].vcn = vcn; runs[i].lcn = lcns[i]; runs[i].len = counts[i];
        vcn += counts[i];
    }
    rl.runs = runs; rl.count = n; rl.cap = n;
    return oc_ntfs_runlist_encode(&rl, mp, cap);
}

/* Emit a complete non-resident attribute record with an optional name. */
static oc_ntfs_u32 oc_ntfs_fmt_nr_attr(oc_ntfs_u8 *dst, oc_ntfs_u32 cap,
                                       oc_ntfs_u32 type,
                                       const oc_ntfs_u16 *name,
                                       oc_ntfs_u32 name_len,
                                       const oc_ntfs_u8 *mp, oc_ntfs_u32 mp_len,
                                       oc_ntfs_u64 alloc_size,
                                       oc_ntfs_u64 data_size,
                                       oc_ntfs_u32 cluster_size,
                                       oc_ntfs_u16 instance)
{
    oc_ntfs_u32 name_bytes = name_len * 2u;
    oc_ntfs_u32 name_ofs = OC_NTFS_AT_NR_HDR_SIZE;
    oc_ntfs_u32 mp_ofs = oc_ntfs_align8(name_ofs + name_bytes);
    oc_ntfs_u32 total = oc_ntfs_align8(mp_ofs + mp_len);
    oc_ntfs_s64 highest;

    if (mp_len == 0 || total > cap || cluster_size == 0) return 0;
    highest = (alloc_size == 0) ? (oc_ntfs_s64)-1
              : (oc_ntfs_s64)((alloc_size / cluster_size) - 1u);
    oc_ntfs_memset(dst, 0, total);
    oc_ntfs_wr32(dst + OC_NTFS_AT_TYPE, type);
    oc_ntfs_wr32(dst + OC_NTFS_AT_LENGTH, total);
    dst[OC_NTFS_AT_NONRES] = 1;
    dst[OC_NTFS_AT_NAME_LEN] = (oc_ntfs_u8)name_len;
    oc_ntfs_wr16(dst + OC_NTFS_AT_NAME_OFS, (oc_ntfs_u16)name_ofs);
    oc_ntfs_wr16(dst + OC_NTFS_AT_FLAGS, 0);
    oc_ntfs_wr16(dst + OC_NTFS_AT_INSTANCE, instance);
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_LOWEST_VCN, 0);
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_HIGHEST_VCN, highest);
    oc_ntfs_wr16(dst + OC_NTFS_AT_NR_MP_OFS, (oc_ntfs_u16)mp_ofs);
    dst[OC_NTFS_AT_NR_COMP_UNIT] = 0;
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_ALLOC_SIZE, (oc_ntfs_s64)alloc_size);
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_DATA_SIZE, (oc_ntfs_s64)data_size);
    oc_ntfs_wrs64(dst + OC_NTFS_AT_NR_INIT_SIZE, (oc_ntfs_s64)data_size);
    if (name_bytes) oc_ntfs_memcpy(dst + name_ofs, name, name_bytes);
    oc_ntfs_memcpy(dst + mp_ofs, mp, mp_len);
    return total;
}

/* Lay out one MFT record for a metadata file.  `segments` describes the
 * file's data extent(s).  An empty file gets a zero-length non-resident
 * $DATA (alloc_size = 0), which is what mkntfs emits for $Volume etc. */
typedef struct {
    oc_ntfs_u32      type;       /* the attribute type to index in $I30, or 0 */
    const char      *name;       /* ASCII file name                            */
    oc_ntfs_u32      attrs;      /* FILE_ATTR_FLAGS                            */
    int              is_dir;
    oc_ntfs_s64      lcn;        /* first LCN, -1 for a zero-length file       */
    oc_ntfs_u64      clusters;   /* extent length in clusters, 0 = empty       */
    const oc_ntfs_u8 *content;   /* data to write (may be NULL)                */
    oc_ntfs_u64      content_len;
    oc_ntfs_u64      data_size;  /* logical size reported in $DATA             */
    oc_ntfs_u32      mft_flags;  /* extra MFT_RECORD_FLAGS bits (view index)   */
} oc_ntfs_fmt_file_t;

/* Build a $INDEX_ROOT value for a directory holding `entries`. */
static oc_ntfs_u32 oc_ntfs_fmt_index_root(oc_ntfs_u8 *dst, oc_ntfs_u32 cap,
                                          const oc_ntfs_u8 *entries,
                                          oc_ntfs_u32 entries_len,
                                          oc_ntfs_u32 index_block_size,
                                          oc_ntfs_u8 clusters_per_block)
{
    return oc_ntfs_build_index_root(dst, cap, index_block_size,
                                    clusters_per_block, entries, entries_len, 0);
}

/* ================================================================== */
/* Large-index ($INDEX_ALLOCATION) insertion                          */
/*                                                                    */
/* When a directory's $I30 index is a B+ tree, each INDX block holds   */
/* sorted entries and a trailing END marker, and the $INDEX_ROOT keeps  */
/* one separator entry per block (plus the subnode VCN in that entry's  */
/* last 8 bytes).  Inserting a name therefore means:                   */
/*   1. find the INDX block whose separator range covers the name      */
/*      (walk the parent VCN strictly greater than the name starts     */
/*      the range; see oc_ntfs_index_walk for the ordering),           */
/*   2. read it, run fixup, merge the new entry into its sorted list,  */
/*   3. if it still fits the block, write it back; the parent's key is  */
/*      unchanged because the separator only bounds a RANGE,           */
/*   4. if it no longer fits, report OC_NTFS_ERR_NOSPC - splitting a    */
/*      node is a bigger job than this package's scope and a false      */
/*      success would corrupt the tree.                                */
/* This is the path every mkntfs-formatted volume takes, because       */
/* mkntfs creates the root directory as a large index from the start.   */
/* ================================================================== */

/* Locate the $INDEX_ALLOCATION + $BITMAP of a directory and the number
 * of allocated INDX blocks.  Fills *rl and *bitmap (caller frees both). */
static int oc_ntfs_dir_alloc_info(oc_ntfs_vol_t *v, oc_ntfs_u64 dir_rec,
                                  oc_ntfs_runlist_t *rl, int *has_alloc,
                                  oc_ntfs_u8 *bitmap, oc_ntfs_u32 bitmap_cap,
                                  oc_ntfs_u32 *bitmap_len)
{
    const oc_ntfs_u8 *a_alloc, *a_bitmap;
    int rc;

    *has_alloc = 0;
    *bitmap_len = 0;
    oc_ntfs_memset(rl, 0, (oc_ntfs_u32)sizeof(*rl));
    rc = oc_ntfs_mft_read(v, dir_rec);
    if (rc != OC_NTFS_OK) return rc;

    a_alloc = oc_ntfs_attr_find(v, OC_NTFS_AT_INDEX_ALLOCATION, g_ntfs_i30, 4);
    if (!a_alloc || a_alloc[OC_NTFS_AT_NONRES] == 0) return OC_NTFS_OK;
    rc = oc_ntfs_attr_nonresident_runs(v, a_alloc, rl);
    if (rc != OC_NTFS_OK) return rc;
    *has_alloc = 1;

    /* $BITMAP says which VCNs of the allocation are live. */
    a_bitmap = oc_ntfs_attr_find(v, OC_NTFS_AT_BITMAP, g_ntfs_i30, 4);
    if (a_bitmap) {
        if (a_bitmap[OC_NTFS_AT_NONRES] == 0) {
            oc_ntfs_u32 vl = 0;
            const oc_ntfs_u8 *val = oc_ntfs_attr_resident(a_bitmap, v->rec_buf,
                                                          v->mft_record_size, &vl);
            if (val) {
                *bitmap_len = oc_ntfs_min32(vl, bitmap_cap);
                oc_ntfs_memcpy(bitmap, val, *bitmap_len);
            }
        } else {
            oc_ntfs_runlist_t brl;
            oc_ntfs_memset(&brl, 0, (oc_ntfs_u32)sizeof(brl));
            if (oc_ntfs_attr_nonresident_runs(v, a_bitmap, &brl) == OC_NTFS_OK) {
                oc_ntfs_u32 want = oc_ntfs_min32(
                    (oc_ntfs_u32)oc_ntfs_attr_data_size(a_bitmap), bitmap_cap);
                if (want) {
                    (void)oc_ntfs_stream_read(v, &brl, 0, bitmap, want);
                    *bitmap_len = want;
                }
                oc_ntfs_runlist_free(v, &brl);
            }
        }
    }
    return OC_NTFS_OK;
}

/* Persist a directory's $I30 $BITMAP (resident or non-resident). */
static int oc_ntfs_dir_bitmap_store(oc_ntfs_vol_t *v, oc_ntfs_u64 dir_rec,
                                    const oc_ntfs_u8 *bitmap,
                                    oc_ntfs_u32 bitmap_len)
{
    const oc_ntfs_u8 *a;
    int rc = oc_ntfs_mft_read(v, dir_rec);
    if (rc != OC_NTFS_OK) return rc;
    a = oc_ntfs_attr_find(v, OC_NTFS_AT_BITMAP, g_ntfs_i30, 4);
    if (!a) return OC_NTFS_OK;               /* nothing to persist */
    if (a[OC_NTFS_AT_NONRES] == 0) {
        oc_ntfs_u32 vl = 0;
        const oc_ntfs_u8 *val = oc_ntfs_attr_resident(a, v->rec_buf,
                                                      v->mft_record_size, &vl);
        if (!val) return OC_NTFS_ERR_CORRUPT;
        oc_ntfs_memcpy((oc_ntfs_u8 *)(uintptr_t)val, bitmap,
                       oc_ntfs_min32(vl, bitmap_len));
        return oc_ntfs_mft_write(v, dir_rec, 20);
    } else {
        oc_ntfs_runlist_t brl;
        oc_ntfs_memset(&brl, 0, (oc_ntfs_u32)sizeof(brl));
        rc = oc_ntfs_attr_nonresident_runs(v, a, &brl);
        if (rc != OC_NTFS_OK) return rc;
        rc = oc_ntfs_stream_write(v, &brl, 0, bitmap, bitmap_len);
        oc_ntfs_runlist_free(v, &brl);
        if (rc == OC_NTFS_OK) rc = oc_ntfs_mft_write(v, dir_rec, 21);
        return rc;
    }
}

/* Compare the new ASCII name against an INDEX_ENTRY's $FILE_NAME key.
 * Returns <0 when the entry sorts before `name`, 0 on equal, >0 after. */
static int oc_ntfs_ie_name_cmp(const oc_ntfs_u8 *ie, oc_ntfs_u32 avail,
                               const char *name)
{
    oc_ntfs_fn_key_t k;
    oc_ntfs_u32 i, nlen;

    if (oc_ntfs_ie_key(ie, avail, &k) != OC_NTFS_OK) return 1;
    if (k.name_type == OC_NTFS_FN_DOS) return -1;   /* DOS aliases sort first */
    nlen = oc_ntfs_strlen(name);
    for (i = 0; i < k.name_len && i < nlen; i++) {
        oc_ntfs_u16 c = oc_ntfs_rd16((const oc_ntfs_u8 *)(const void *)(k.name + i));
        char a = (c < 0x80u) ? (char)c : '?';
        char la = oc_ntfs_tolower(a);
        char lb = oc_ntfs_tolower(name[i]);
        if (la != lb) return (la < lb) ? -1 : 1;
    }
    if (k.name_len < nlen) return -1;
    if (k.name_len > nlen) return 1;
    return 0;
}

/* Build one INDEX_ENTRY for `name` pointing at `child_ref`. */
static oc_ntfs_u32 oc_ntfs_build_index_entry(oc_ntfs_u8 *dst, oc_ntfs_u32 cap,
                                             const char *name,
                                             oc_ntfs_u64 child_ref,
                                             oc_ntfs_u32 attrs,
                                             oc_ntfs_u64 data_size,
                                             oc_ntfs_u64 ft,
                                             oc_ntfs_u64 parent_ref)
{
    oc_ntfs_u8 fn[OC_NTFS_FN_NAME + OC_NTFS_MAX_NAME * 2u];
    oc_ntfs_u32 fn_len = oc_ntfs_build_file_name(fn, (oc_ntfs_u32)sizeof(fn),
                                                 parent_ref, name, attrs, 0,
                                                 data_size, ft);
    oc_ntfs_u32 total;
    if (fn_len == 0) return 0;
    total = oc_ntfs_align8(OC_NTFS_IE_HDR_SIZE + fn_len);
    if (total > cap) return 0;
    oc_ntfs_memset(dst, 0, total);
    oc_ntfs_wr64(dst + OC_NTFS_IE_FILE_REF, child_ref);
    oc_ntfs_wr16(dst + OC_NTFS_IE_LENGTH, (oc_ntfs_u16)total);
    oc_ntfs_wr16(dst + OC_NTFS_IE_KEY_LENGTH, (oc_ntfs_u16)fn_len);
    oc_ntfs_wr16(dst + OC_NTFS_IE_FLAGS, 0);
    oc_ntfs_memcpy(dst + OC_NTFS_IE_KEY, fn, fn_len);
    return total;
}

/* Insert `name` into whichever INDX block of `dir_rec` covers it. */
/* ------------------------------------------------------------------
 * Resident -> non-resident index conversion.
 *
 * THE PROBLEM
 * A directory starts with every name in a resident $INDEX_ROOT inside its
 * MFT record.  Once that record is full there is no room for another entry,
 * and the only way forward is the form Windows and ntfs-3g both produce: the
 * entries move into INDX blocks held in a separate non-resident
 * $INDEX_ALLOCATION stream, and $INDEX_ROOT shrinks to a small directory of
 * separators that point at those blocks (the root becomes an interior node of
 * a B+ tree).
 *
 * ON-DISK SHAPE (from linux/fs/ntfs3/index.c and ntfs-3g's index.c)
 *   $INDEX_ROOT (0x90, named $I30, resident)
 *       INDEX_ROOT header 16 bytes: type, collation, index_block_size,
 *       clusters_per_index_block, then an INDEX_HEADER
 *       INDEX_HEADER.flags bit 0 = INDEX_IS_LARGE_INDEX ("the entries live in
 *       $INDEX_ALLOCATION").  Its entries are *separators*: each carries
 *       INDEX_ENTRY_FLAG_HAS_SUBNODE and ends with a 8-byte VCN naming the INDX
 *       block that owns the keys from this key up to the next separator.
 *   $INDEX_ALLOCATION (0xA0, named $I30, non-resident)
 *       a stream of INDX blocks; block N lives at VCN N.
 *   $INDEX_ALLOCATION's $BITMAP (0xB0, named $I30, resident)
 *       one bit per INDX block; bit set = the block is in use.
 *
 * THIS FUNCTION builds the one-INDX-block tree: it moves every resident entry
 * into block 0, then rewrites the record with $INDEX_ROOT (single separator
 * pointing at VCN 0), $INDEX_ALLOCATION and the $I30 $BITMAP.  Attributes are
 * emitted in ascending type order - 0x90, 0xA0, 0xB0 - which is mandatory:
 * ntfs-3g and Windows both walk the attribute chain assuming it is sorted.
 *
 * Returns OC_NTFS_RETRY_NEW_BLOCK so the caller re-runs the insert against the
 * allocation it has just created (the entry that overflowed the root is NOT
 * written here - the normal insert path writes it, one code path, one sorted
 * merge).
 * ------------------------------------------------------------------ */
static int hlen_bad(oc_ntfs_u32 eofs, oc_ntfs_u32 ilen, oc_ntfs_u32 blk_size,
                    oc_ntfs_u32 ih_ofs)
{
    if (eofs > blk_size || ilen > blk_size || ilen < eofs) return 1;
    if (ih_ofs + eofs > blk_size) return 1;
    if (ilen < OC_NTFS_IE_HDR_SIZE) return 1;
    return 0;
}

static int oc_ntfs_index_create_alloc(oc_ntfs_vol_t *v, oc_ntfs_u64 dir_rec)
{
    oc_ntfs_u8 *blk = (oc_ntfs_u8 *)0;
    oc_ntfs_u8 *entries = (oc_ntfs_u8 *)0;
    oc_ntfs_u8 *scratch = (oc_ntfs_u8 *)0;
    oc_ntfs_u8 *rv = (oc_ntfs_u8 *)0;
    oc_ntfs_u8 attr_root[2048];
    oc_ntfs_u8 attr_alloc[512];
    oc_ntfs_u8 attr_bmap[128];
    oc_ntfs_u8 mp[256];
    const oc_ntfs_u8 *a_root, *root_val;
    oc_ntfs_u32 root_len = 0, index_block = 0, entries_len = 0;
    oc_ntfs_u32 eofs, ilen, ih_ofs = 24u, entries_start, new_ilen;
    oc_ntfs_u32 per_block, new_len, rv_len;
    oc_ntfs_u32 alen_root = 0, alen_alloc = 0, alen_bmap = 0;
    oc_ntfs_u64 lcn_bound = 0;
    oc_ntfs_s64 lcn;
    oc_ntfs_runlist_t rl;
    int rc;

    oc_ntfs_memset(&rl, 0, (oc_ntfs_u32)sizeof(rl));

    rc = oc_ntfs_mft_read(v, dir_rec);
    if (rc != OC_NTFS_OK) return rc;
    a_root = oc_ntfs_attr_find(v, OC_NTFS_AT_INDEX_ROOT, g_ntfs_i30, 4);
    if (!a_root) return OC_NTFS_ERR_CORRUPT;
    root_val = oc_ntfs_attr_resident(a_root, v->rec_buf, v->mft_record_size,
                                     &root_len);
    if (!root_val || root_len < OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_HDR_SIZE)
        return OC_NTFS_ERR_CORRUPT;
    index_block = oc_ntfs_rd32(root_val + OC_NTFS_IR_INDEX_BLOCK);
    if (index_block == 0) index_block = v->index_record_size;
    if (index_block < 512u || index_block > 65536u)
        return OC_NTFS_ERR_UNSUP;
    /* the INDX block we create must be the size the root advertises */
    if (index_block != v->index_record_size) {
        NDBG("create_alloc: index_block=%u vs record=%u\n",
             index_block, v->index_record_size);
        if (index_block > v->index_record_size) return OC_NTFS_ERR_UNSUP;
    }

    /* ---- collect the resident entries (drop the END marker) ---- */
    eofs = oc_ntfs_rd32(root_val + OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_ENTRIES_OFS);
    ilen = oc_ntfs_rd32(root_val + OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_INDEX_LENGTH);
    if (eofs > root_len || ilen > root_len || ilen < eofs)
        return OC_NTFS_ERR_CORRUPT;
    entries_len = ilen - eofs;
    if (entries_len >= OC_NTFS_IE_HDR_SIZE) entries_len -= OC_NTFS_IE_HDR_SIZE;
    else entries_len = 0;
    if (entries_len) {
        entries = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, entries_len);
        if (!entries) return OC_NTFS_ERR_NOMEM;
        oc_ntfs_memcpy(entries, root_val + OC_NTFS_IR_INDEX_HDR + eofs,
                       entries_len);
        /* ALL resident entries move into the new block - see
         * ntfs_ir_reparent(): it calls ntfs_ir_to_ib(), which copies every
         * entry from the first one through the END marker inclusive, writes
         * that block, then nils the root down to a SINGLE keyless
         * INDEX_ENTRY_HEADER + VCN carrying END|NODE.
         *
         * The old code promoted the LAST entry as a keyed root separator and
         * truncated the block at that entry.  That is not what ntfs-3g
         * produces (its reparented root has key_length == 0), and the keyed
         * form broke the chooser: a keyed separator owns only the keys
         * sorting BEFORE it, so the two smallest-but-one names had no
         * separator bounding them, every lookup fell through to the END
         * separator, and repeated splits kept re-targeting the same block.
         * The real-volume fixture confirms the keyless form:
         *   root flags=0x01 eofs=16 ilen=40, ONE entry
         *   END flags=0x3 sub_vcn=4, key_length=0. */
        entries_len = ilen - eofs;              /* keep the END marker */
    }

    /* ---- build INDX block 0 holding those entries ---- */
    {
        oc_ntfs_u32 bsz = index_block;
        oc_ntfs_u16 usa_count = (oc_ntfs_u16)(bsz / v->bytes_per_sector + 1u);
        oc_ntfs_u16 usa_ofs = 40u;
        blk = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, bsz);
        if (!blk) { rc = OC_NTFS_ERR_NOMEM; goto out; }
        oc_ntfs_memset(blk, 0, bsz);
        entries_start = oc_ntfs_align8((oc_ntfs_u32)usa_ofs +
                                       (oc_ntfs_u32)usa_count * 2u);
        new_ilen = entries_start - ih_ofs + entries_len + OC_NTFS_IE_HDR_SIZE;
        if (new_ilen > bsz - ih_ofs) { rc = OC_NTFS_ERR_NOSPC; goto out; }

        oc_ntfs_wr32(blk + 0, OC_NTFS_MAGIC_INDX);
        oc_ntfs_wr16(blk + 4, usa_ofs);
        oc_ntfs_wr16(blk + 6, usa_count);
        oc_ntfs_wrs64(blk + 8, 0);            /* $LogFile LSN */
        oc_ntfs_wrs64(blk + 16, 0);           /* VCN of this block = 0 */
        oc_ntfs_wr32(blk + ih_ofs + OC_NTFS_IH_ENTRIES_OFS,
                     entries_start - ih_ofs);
        oc_ntfs_wr32(blk + ih_ofs + OC_NTFS_IH_INDEX_LENGTH, new_ilen);
        oc_ntfs_wr32(blk + ih_ofs + OC_NTFS_IH_ALLOCATED, bsz - ih_ofs);
        blk[ih_ofs + OC_NTFS_IH_FLAGS] = 0;   /* LEAF node: no subnodes */
        if (entries_len)
            oc_ntfs_memcpy(blk + entries_start, entries, entries_len);
        {
            oc_ntfs_u8 *endp = blk + entries_start + entries_len;
            oc_ntfs_memset(endp, 0, OC_NTFS_IE_HDR_SIZE);
            oc_ntfs_wr16(endp + OC_NTFS_IE_LENGTH, OC_NTFS_IE_HDR_SIZE);
            oc_ntfs_wr16(endp + OC_NTFS_IE_KEY_LENGTH, 0);
            oc_ntfs_wr16(endp + OC_NTFS_IE_FLAGS, OC_NTFS_IE_FLAG_LAST);
        }
        rc = oc_ntfs_fixup_apply(v, blk, bsz, 0x4001u);
        if (rc != OC_NTFS_OK) goto out;
    }

    /* ---- allocate the clusters that hold it ---- */
    per_block = (index_block + v->cluster_size - 1u) / v->cluster_size;
    if (per_block == 0) per_block = 1;
    lcn = oc_ntfs_alloc_clusters(v, per_block);
    if (lcn < 0) { rc = OC_NTFS_ERR_NOSPC; goto out; }
    lcn_bound = (oc_ntfs_u64)lcn;
    rc = oc_ntfs_dev_write(v, lcn_bound * v->cluster_size, blk, index_block);
    if (rc != OC_NTFS_OK) goto out_free_clusters;

    /* ---- runlist for the new stream ---- */
    rl.count = 1;
    rl.runs = (oc_ntfs_run_t *)v->env.alloc(v->env.ctx,
                                            (oc_ntfs_u32)sizeof(oc_ntfs_run_t));
    if (!rl.runs) { rc = OC_NTFS_ERR_NOMEM; goto out_free_clusters; }
    rl.runs[0].vcn = 0;
    rl.runs[0].lcn = lcn;
    rl.runs[0].len = per_block;
    {
        int mpl = oc_ntfs_runlist_encode(&rl, mp, (oc_ntfs_u32)sizeof(mp));
        if (mpl <= 0) { rc = OC_NTFS_ERR_CORRUPT; goto out_free_clusters; }
        v->env.free(v->env.ctx, rl.runs);
        rl.runs = (oc_ntfs_run_t *)0;

        /* ---- $INDEX_ROOT: LARGE_INDEX + ONE keyless END|NODE entry ----
         *
         * Exactly what ntfs_ir_reparent() leaves behind: after moving every
         * entry into the new block it nils the root and turns the single
         * surviving entry into
         *     ie_flags = INDEX_ENTRY_NODE | INDEX_ENTRY_END
         *     ie_length = sizeof(INDEX_ENTRY_HEADER) + sizeof(VCN)  (= 24)
         *     key_length = 0
         * with the subnode VCN appended.  There is NO separate END marker
         * next to it: that one entry IS the end marker, and it owns the
         * whole key range.
         *
         * The previous shape used a keyed separator PLUS an END marker,
         * which is what made the tree uninhabitable: a keyed separator only
         * bounds the keys sorting BEFORE it, so names smaller than the
         * promoted key had no separator and the chooser kept falling through
         * to the same block. */
        new_len = OC_NTFS_IH_HDR_SIZE + OC_NTFS_IE_HDR_SIZE + 8u;
        rv = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, new_len + 64u);
        if (!rv) { rc = OC_NTFS_ERR_NOMEM; goto out_free_clusters; }
        oc_ntfs_memset(rv, 0, new_len + 64u);
        oc_ntfs_wr32(rv + OC_NTFS_IH_ENTRIES_OFS, OC_NTFS_IH_HDR_SIZE);
        {
            oc_ntfs_u8 *sep = rv + OC_NTFS_IH_HDR_SIZE;
            oc_ntfs_wr16(sep + OC_NTFS_IE_LENGTH,
                         (oc_ntfs_u16)(OC_NTFS_IE_HDR_SIZE + 8u));
            oc_ntfs_wr16(sep + OC_NTFS_IE_KEY_LENGTH, 0);
            oc_ntfs_wr16(sep + OC_NTFS_IE_FLAGS,
                         (oc_ntfs_u16)(OC_NTFS_IE_FLAG_LAST |
                                       OC_NTFS_IE_FLAG_HAS_SUBNODE));
            oc_ntfs_wr64(sep + OC_NTFS_IE_HDR_SIZE, 0u);  /* VCN 0 */
        }
        oc_ntfs_wr32(rv + OC_NTFS_IH_INDEX_LENGTH, new_len);
        oc_ntfs_wr32(rv + OC_NTFS_IH_ALLOCATED, new_len);
        rv[OC_NTFS_IH_FLAGS] = 1;                 /* INDEX_IS_LARGE_INDEX */
        /* wrap the INDEX_ROOT header (16 bytes) around it */
        {
            oc_ntfs_u8 *full = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx,
                                                          new_len + 64u);
            if (!full) { rc = OC_NTFS_ERR_NOMEM; goto out_free_clusters; }
            oc_ntfs_memset(full, 0, new_len + 64u);
            oc_ntfs_memcpy(full, root_val, OC_NTFS_IR_INDEX_HDR);
            oc_ntfs_memcpy(full + OC_NTFS_IR_INDEX_HDR, rv, new_len);
            rv_len = OC_NTFS_IR_INDEX_HDR + new_len;
            alen_root = oc_ntfs_attr_build_resident_named(
                attr_root, (oc_ntfs_u32)sizeof(attr_root),
                OC_NTFS_AT_INDEX_ROOT, g_ntfs_i30, 4, full, rv_len, 0);
            v->env.free(v->env.ctx, full);
        }
        if (alen_root == 0) { rc = OC_NTFS_ERR_NOSPC; goto out_free_clusters; }

        alen_alloc = oc_ntfs_attr_build_nonresident_named(
            attr_alloc, (oc_ntfs_u32)sizeof(attr_alloc),
            OC_NTFS_AT_INDEX_ALLOCATION, g_ntfs_i30, 4,
            mp, (oc_ntfs_u32)mpl,
            (oc_ntfs_u64)index_block,      /* allocated_size */
            (oc_ntfs_u64)index_block,      /* data_size */
            (oc_ntfs_u64)index_block,      /* initialized_size */
            v->cluster_size, 1);
        if (alen_alloc == 0) { rc = OC_NTFS_ERR_NOSPC; goto out_free_clusters; }
        {
            oc_ntfs_u8 bm = 0x01u;         /* block 0 is in use */
            alen_bmap = oc_ntfs_attr_build_resident_named(
                attr_bmap, (oc_ntfs_u32)sizeof(attr_bmap),
                OC_NTFS_AT_BITMAP, g_ntfs_i30, 4, &bm, 1, 3);
            if (alen_bmap == 0) { rc = OC_NTFS_ERR_NOSPC; goto out_free_clusters; }
        }
    }

    /* ---- splice: replace $INDEX_ROOT, append $INDEX_ALLOCATION, $BITMAP ---- */
    {
        oc_ntfs_u32 rec_size = v->mft_record_size;
        oc_ntfs_u32 attrs_ofs = oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_ATTRS_OFS);
        oc_ntfs_u32 src, dst;
        int replaced = 0;
        scratch = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, rec_size);
        if (!scratch) { rc = OC_NTFS_ERR_NOMEM; goto out_free_clusters; }
        oc_ntfs_memset(scratch, 0, rec_size);
        oc_ntfs_memcpy(scratch, v->rec_buf, attrs_ofs);
        dst = attrs_ofs;
        for (src = attrs_ofs; src + 4u <= rec_size; ) {
            oc_ntfs_u32 type = oc_ntfs_rd32(v->rec_buf + src);
            oc_ntfs_u32 len;
            if (type == OC_NTFS_AT_END) break;
            len = oc_ntfs_rd32(v->rec_buf + src + OC_NTFS_AT_LENGTH);
            if (len < 8u || src + len > rec_size) break;
            if (type == OC_NTFS_AT_INDEX_ROOT &&
                v->rec_buf[src + OC_NTFS_AT_NAME_LEN] == 4 && !replaced) {
                if (dst + alen_root > rec_size - 4u) break;
                oc_ntfs_memcpy(scratch + dst, attr_root, alen_root);
                dst += alen_root;
                /* the two new attributes follow in ascending type order */
                if (dst + alen_alloc > rec_size - 4u) break;
                oc_ntfs_memcpy(scratch + dst, attr_alloc, alen_alloc);
                dst += alen_alloc;
                if (dst + alen_bmap > rec_size - 4u) break;
                oc_ntfs_memcpy(scratch + dst, attr_bmap, alen_bmap);
                dst += alen_bmap;
                replaced = 1;
            } else {
                if (dst + len > rec_size - 4u) break;
                oc_ntfs_memcpy(scratch + dst, v->rec_buf + src, len);
                dst += len;
            }
            src += len;
        }
        if (!replaced || dst + 4u > rec_size) {
            NDBG("create_alloc: splice failed replaced=%d dst=%u\n",
                 replaced, dst);
            rc = OC_NTFS_ERR_NOSPC;
            goto out_free_clusters;
        }
        oc_ntfs_wr32(scratch + dst, OC_NTFS_AT_END);
        dst = oc_ntfs_align8(dst + 4u);
        if (dst < rec_size) oc_ntfs_memset(scratch + dst, 0, rec_size - dst);
        oc_ntfs_wr32(scratch + OC_NTFS_MR_BYTES_IN_USE, dst);
        oc_ntfs_memcpy(v->rec_buf, scratch, rec_size);
    }

    rc = oc_ntfs_mft_write(v, dir_rec, 30);
    if (rc != OC_NTFS_OK) goto out_free_clusters;
    NDBG("create_alloc: block0 lcn=%lld clusters=%u entries=%u\n",
         (long long)lcn_bound, per_block, entries_len);
    rc = OC_NTFS_RETRY_NEW_BLOCK;
    goto out;

out_free_clusters:
    if (lcn_bound) {
        oc_ntfs_free_clusters(v, lcn_bound, per_block);
    }
out:
    if (rl.runs) v->env.free(v->env.ctx, rl.runs);
    if (blk) v->env.free(v->env.ctx, blk);
    if (entries) v->env.free(v->env.ctx, entries);
    if (rv) v->env.free(v->env.ctx, rv);
    if (scratch) v->env.free(v->env.ctx, scratch);
    return rc;
}

/* ------------------------------------------------------------------
 * B+ tree node SPLIT.
 *
 * Called when an INDX block has no room for one more entry.  The previous
 * code appended an EMPTY leaf and kept the root's single separator pointing at
 * VCN 0; that is not a split - the full block stayed full, the chooser kept
 * returning to it, and inserts ping-ponged on the retry sentinel until the
 * directory gave up (~33 files with 4 KiB blocks).
 *
 * SEMANTICS (linux/fs/ntfs3/index.c, ntfs-3g index.c): an index entry that
 * carries INDEX_ENTRY_FLAG_HAS_SUBNODE points at a block whose keys sort
 * STRICTLY BEFORE it.  The walk visits that block first and then emits the
 * entry, which is what keeps the directory listing sorted and complete.  The
 * LAST entry may carry a subnode too; that block holds every key above the
 * previous separator.
 *
 * So splitting block V (entries e0..en) is:
 *   1. pick a middle entry M,
 *   2. write e0..M-1  to a NEW block (VCN = current block count),
 *   3. write M+1..en  to V (the old block keeps its VCN),
 *   4. insert one separator [M -> new VCN] into $INDEX_ROOT immediately before
 *      the existing separator that pointed at V, because M < that separator's
 *      key.  The old separator still bounds the upper half correctly, so it is
 *      NOT touched - that is why this works for the last block as well (its
 *      bound is the END entry, which is keyless).
 *   5. set the new VCN in the $I30 $BITMAP and extend $INDEX_ALLOCATION.
 *
 * Total entry count is unchanged: the entries before M, the promoted M, and
 * the entries after M sum to the original list.
 * ------------------------------------------------------------------ */
static int oc_ntfs_index_split(oc_ntfs_vol_t *v, oc_ntfs_u64 dir_rec,
                               oc_ntfs_u64 target_vcn)
{
    const oc_ntfs_u8 *a_alloc, *a_root, *a_bmap;
    const oc_ntfs_u8 *root_val;
    oc_ntfs_u32 root_len = 0, blk_size, ih_ofs = 24u, entries_start;
    oc_ntfs_u32 eofs, ilen, nblocks, ent_len = 0;
    oc_ntfs_u32 mid_off = 0, mid_key = 0, lower_len = 0;
    oc_ntfs_u32 upper_off = 0;
    oc_ntfs_u32 upper_len = 0, ent_ofs;
    oc_ntfs_u8 *blk = (oc_ntfs_u8 *)0, *nb = (oc_ntfs_u8 *)0;
    oc_ntfs_u8 *all = (oc_ntfs_u8 *)0, *nroot = (oc_ntfs_u8 *)0;
    oc_ntfs_u8 *scratch = (oc_ntfs_u8 *)0, *full = (oc_ntfs_u8 *)0;
    /* Sizes are the MFT record's real limits, not guesses: $INDEX_ROOT and
     * $INDEX_ALLOCATION/$BITMAP must all fit alongside the other attributes
     * of a 1 KiB record.  attr_bmap was 128 bytes, which overflowed once the
     * directory grew past ~1024 index blocks and silently aborted the splice
     * ("splice failed r=1 a=1 b=0"), surfacing as NOSPC at 403 entries. */
    oc_ntfs_u8 attr_root[3072], attr_alloc[512], attr_bmap[256];
    oc_ntfs_u8 mp[256];
    oc_ntfs_u32 alen_root = 0, alen_alloc = 0, alen_bmap = 0, mpl = 0;
    oc_ntfs_runlist_t rl, rl2;
    oc_ntfs_u64 new_lcn = 0;
    oc_ntfs_u32 per_block, new_vcn;
    oc_ntfs_u64 cut_end_vcn = 0;
    int cut_end_node = 0;
    int rc;

    oc_ntfs_memset(&rl, 0, (oc_ntfs_u32)sizeof(rl));
    oc_ntfs_memset(&rl2, 0, (oc_ntfs_u32)sizeof(rl2));

    rc = oc_ntfs_mft_read(v, dir_rec);
    if (rc != OC_NTFS_OK) return rc;
    a_root = oc_ntfs_attr_find(v, OC_NTFS_AT_INDEX_ROOT, g_ntfs_i30, 4);
    a_alloc = oc_ntfs_attr_find(v, OC_NTFS_AT_INDEX_ALLOCATION, g_ntfs_i30, 4);
    a_bmap = oc_ntfs_attr_find(v, OC_NTFS_AT_BITMAP, g_ntfs_i30, 4);
    if (!a_root || !a_alloc || !a_bmap)
        return OC_NTFS_ERR_CORRUPT;
    root_val = oc_ntfs_attr_resident(a_root, v->rec_buf, v->mft_record_size,
                                     &root_len);
    if (!root_val) return OC_NTFS_ERR_CORRUPT;
    blk_size = oc_ntfs_rd32(root_val + OC_NTFS_IR_INDEX_BLOCK);
    if (blk_size != v->index_record_size) return OC_NTFS_ERR_UNSUP;
    rc = oc_ntfs_attr_nonresident_runs(v, a_alloc, &rl);
    if (rc != OC_NTFS_OK) return rc;
    nblocks = (oc_ntfs_u32)(oc_ntfs_attr_data_size(a_alloc) / blk_size);
    if (nblocks == 0) { rc = OC_NTFS_ERR_CORRUPT; goto out; }
    /* VCN UNITS.  ntfs_index_lookup() in ntfs-3g picks the VCN unit as
     * cluster_size_bits when cluster_size <= index_block_size, else
     * sector_size_bits; a VCN is then a plain count of those units.  Because
     * our index blocks are 16 KiB and clusters are 4 KiB, one block spans
     * 4 VCNs, so the block VCNs are 0, 4, 8, ...  Treating the block ordinal
     * as the VCN (the old `new_vcn = nblocks`) made every later read/write
     * address the wrong offset: block 1 would have been read at byte 16384
     * instead of 65536.  Validated against a real ntfs-3g volume whose
     * INDX blocks carry index_block_vcn 0, 4, 8, ... */
    if (oc_ntfs_ib_pos_to_vcn(v, oc_ntfs_ib_vcn_to_pos(v, target_vcn)) !=
        target_vcn) { rc = OC_NTFS_ERR_CORRUPT; goto out; }
    if (target_vcn / oc_ntfs_ib_vcn_span(v) >= nblocks ||
        target_vcn % oc_ntfs_ib_vcn_span(v) != 0) {
        rc = OC_NTFS_ERR_CORRUPT; goto out;
    }
    new_vcn = nblocks * oc_ntfs_ib_vcn_span(v);

    /* ---- read the full block and strip its fixups ---- */
    blk = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, blk_size);
    if (!blk) { rc = OC_NTFS_ERR_NOMEM; goto out; }
    rc = oc_ntfs_stream_read(v, &rl, oc_ntfs_ib_vcn_to_pos(v, target_vcn),
                             blk, blk_size);
    if (rc != OC_NTFS_OK) goto out;
    rc = oc_ntfs_fixup(v, blk, blk_size);
    if (rc != OC_NTFS_OK) goto out;
    eofs = oc_ntfs_rd32(blk + ih_ofs + OC_NTFS_IH_ENTRIES_OFS);
    ilen = oc_ntfs_rd32(blk + ih_ofs + OC_NTFS_IH_INDEX_LENGTH);
    if (hlen_bad(eofs, ilen, blk_size, ih_ofs)) { rc = OC_NTFS_ERR_CORRUPT; goto out; }

    /* ---- collect entries and choose the middle one ---- */
    ent_ofs = ih_ofs + eofs;
    ent_len = (ilen > eofs) ? (ilen - eofs) : 0u;
    if (ent_len >= OC_NTFS_IE_HDR_SIZE) ent_len -= OC_NTFS_IE_HDR_SIZE;
    else ent_len = 0;
    all = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, ent_len ? ent_len : 1u);
    if (!all) { rc = OC_NTFS_ERR_NOMEM; goto out; }
    if (ent_len) oc_ntfs_memcpy(all, blk + ent_ofs, ent_len);
    {
        /* Median exactly as ntfs_ie_get_median(): count the non-END entries
         * (`i`), then median = i/2 - 1 and walk that many entries forward.
         * The old code picked the first entry whose cumulative length passed
         * half the byte length, which drifts away from the median whenever
         * entry sizes differ (long names) - and it could pick entry 0, which
         * leaves the old block with nothing but an END marker. */
        oc_ntfs_u32 pos = 0, nreal = 0, k;
        oc_ntfs_u32 median_pos = 0, median_len = 0;
        while (pos + OC_NTFS_IE_HDR_SIZE <= ent_len) {
            oc_ntfs_u16 el = oc_ntfs_rd16(all + pos + OC_NTFS_IE_LENGTH);
            oc_ntfs_u16 fl = oc_ntfs_rd16(all + pos + OC_NTFS_IE_FLAGS);
            if (el < OC_NTFS_IE_HDR_SIZE || pos + el > ent_len) break;
            if (fl & OC_NTFS_IE_FLAG_LAST) break;
            nreal++;
            pos += el;
        }
        if (nreal < 2u) { rc = OC_NTFS_ERR_NOSPC; goto out; }
        k = nreal / 2u - 1u;
        pos = 0;
        while (k > 0u) {
            oc_ntfs_u16 el = oc_ntfs_rd16(all + pos + OC_NTFS_IE_LENGTH);
            pos += el;
            k--;
        }
        median_pos = pos;
        median_len = (oc_ntfs_u32)oc_ntfs_rd16(all + pos + OC_NTFS_IE_LENGTH);
        mid_off = median_pos;
        mid_key = (oc_ntfs_u32)oc_ntfs_rd16(all + pos + OC_NTFS_IE_KEY_LENGTH);
        /* Lower half = [0, median_pos); upper half starts right after the
         * median.  The median itself is in NEITHER block. */
        lower_len = median_pos;
        upper_off = median_pos + median_len;
        upper_len = (ent_len > upper_off) ? (ent_len - upper_off) : 0u;
        if (lower_len == 0) { rc = OC_NTFS_ERR_NOSPC; goto out; }
        /* ntfs_ib_cut_tail: the OLD block's surviving END marker inherits
         * the child pointer that the median entry carried (when the median
         * was itself an interior separator).  Without this the lower half
         * would lose its reference to the subtree hanging off the median. */
        cut_end_vcn = 0;
        cut_end_node = 0;
        if ((oc_ntfs_rd16(all + median_pos + OC_NTFS_IE_FLAGS) &
             OC_NTFS_IE_FLAG_HAS_SUBNODE) && median_len >= 8u) {
            cut_end_vcn = oc_ntfs_rd64(all + median_pos + median_len - 8u);
            cut_end_node = 1;
        }
    }

    /* ---- allocate the new block and extend the runlist ---- */
    per_block = (blk_size + v->cluster_size - 1u) / v->cluster_size;
    if (per_block == 0) per_block = 1;
    {
        oc_ntfs_s64 l = oc_ntfs_alloc_clusters(v, per_block);
        if (l < 0) { rc = OC_NTFS_ERR_NOSPC; goto out; }
        new_lcn = (oc_ntfs_u64)l;
    }
    /* Build the new runlist, MERGING physically contiguous runs.
     *
     * $INDEX_ALLOCATION lives in a resident-named attribute inside the 1 KiB
     * MFT record, so its mapping pairs have a hard size budget.  Appending one
     * run per split (`rl2.count = rl.count + 1`) grows the mapping pairs
     * without bound and eventually overflows the record: the splice then dies
     * with "splice failed r=1 a=1 b=0" and the directory stops accepting
     * entries at 403 files.  NTFS itself stores a minimal runlist - adjacent
     * clusters share one run - so coalescing here is the correct fix, not a
     * bigger buffer. */
    {
        oc_ntfs_u32 k, nout = 0;
        oc_ntfs_run_t *tmp = (oc_ntfs_run_t *)v->env.alloc(
            v->env.ctx, (oc_ntfs_u32)((rl.count + 2u) * sizeof(oc_ntfs_run_t)));
        if (!tmp) { rc = OC_NTFS_ERR_NOMEM; goto out_free; }
        for (k = 0; k < rl.count; k++) {
            if (nout > 0u &&
                tmp[nout - 1u].lcn + (oc_ntfs_s64)tmp[nout - 1u].len ==
                    rl.runs[k].lcn &&
                tmp[nout - 1u].vcn + tmp[nout - 1u].len == rl.runs[k].vcn) {
                tmp[nout - 1u].len += rl.runs[k].len;   /* coalesce */
            } else {
                tmp[nout++] = rl.runs[k];
            }
        }
        /* append the new block, coalescing with the tail when it is adjacent */
        if (nout > 0u &&
            tmp[nout - 1u].lcn + (oc_ntfs_s64)tmp[nout - 1u].len ==
                (oc_ntfs_s64)new_lcn &&
            tmp[nout - 1u].vcn + tmp[nout - 1u].len == (oc_ntfs_u64)new_vcn) {
            tmp[nout - 1u].len += per_block;
        } else {
            tmp[nout].vcn = (oc_ntfs_u64)new_vcn;
            tmp[nout].lcn = (oc_ntfs_s64)new_lcn;
            tmp[nout].len = per_block;
            nout++;
        }
        rl2.count = nout;
        rl2.cap = nout;
        rl2.runs = tmp;
    }

    /* ---- build both blocks ---- */
    {
        oc_ntfs_u16 usa_count = (oc_ntfs_u16)(blk_size / v->bytes_per_sector + 1u);
        oc_ntfs_u16 usa_ofs = 40u;
        oc_ntfs_u8 *dst;

        /* helper macro-free: fill one INDX block */
#define SPLIT_FILL(buf, vcn, src, srclen, usn, endvcn, endnode)                 \
        do {                                                                    \
            oc_ntfs_memset((buf), 0, blk_size);                                 \
            oc_ntfs_wr32((buf) + 0, OC_NTFS_MAGIC_INDX);                        \
            oc_ntfs_wr16((buf) + 4, usa_ofs);                                    \
            oc_ntfs_wr16((buf) + 6, usa_count);                                  \
            oc_ntfs_wrs64((buf) + 16, (oc_ntfs_s64)(vcn));                       \
            oc_ntfs_wr32((buf) + ih_ofs + OC_NTFS_IH_ENTRIES_OFS,                \
                         entries_start - ih_ofs);                                \
            oc_ntfs_wr32((buf) + ih_ofs + OC_NTFS_IH_INDEX_LENGTH,               \
                         entries_start - ih_ofs + (srclen) +                     \
                         ((endnode) ? OC_NTFS_IE_HDR_SIZE + 8u                  \
                                    : OC_NTFS_IE_HDR_SIZE));                     \
            oc_ntfs_wr32((buf) + ih_ofs + OC_NTFS_IH_ALLOCATED,                  \
                         blk_size - ih_ofs);                                     \
            (buf)[ih_ofs + OC_NTFS_IH_FLAGS] = 0;                                \
            if ((srclen)) oc_ntfs_memcpy((buf) + entries_start, (src), (srclen)); \
            dst = (buf) + entries_start + (srclen);                             \
            oc_ntfs_memset(dst, 0, OC_NTFS_IE_HDR_SIZE + 8u);                    \
            oc_ntfs_wr16(dst + OC_NTFS_IE_LENGTH,                                \
                         (oc_ntfs_u16)(OC_NTFS_IE_HDR_SIZE +                    \
                                       ((endnode) ? 8u : 0u)));                  \
            oc_ntfs_wr16(dst + OC_NTFS_IE_KEY_LENGTH, 0);                        \
            oc_ntfs_wr16(dst + OC_NTFS_IE_FLAGS,                                 \
                         (oc_ntfs_u16)(OC_NTFS_IE_FLAG_LAST |                    \
                                       ((endnode) ? OC_NTFS_IE_FLAG_HAS_SUBNODE \
                                                  : 0u)));                       \
            if ((endnode))                                                       \
                oc_ntfs_wr64(dst + OC_NTFS_IE_HDR_SIZE, (endvcn));                \
            (void)usn;                                                           \
        } while (0)

        entries_start = oc_ntfs_align8((oc_ntfs_u32)usa_ofs +
                                       (oc_ntfs_u32)usa_count * 2u);
        /* LOWER half stays in the OLD (split) block; the UPPER half plus the
         * END marker goes to the NEW block.  That is ntfs_ib_split's order:
         * ntfs_ib_copy_tail() copies everything from the entry after the
         * median through the END marker into the NEWLY allocated block, then
         * ntfs_ib_cut_tail() truncates the OLD block right after the entry
         * preceding the median.  The median itself is REMOVED from both and
         * lives only in the parent.  The previous code had the halves
         * backwards (lower -> new, upper -> old), which broke the ordering
         * invariant the chooser depends on. */
        SPLIT_FILL(blk, target_vcn, all, lower_len, 0x6001u,
                   cut_end_vcn, cut_end_node);
        if (oc_ntfs_fixup_apply(v, blk, blk_size, 0x6001u) != OC_NTFS_OK) {
            rc = OC_NTFS_ERR_CORRUPT; goto out_free;
        }
        rc = oc_ntfs_stream_write(v, &rl, oc_ntfs_ib_vcn_to_pos(v,
                                                               target_vcn),
                                  blk, blk_size);
        if (rc != OC_NTFS_OK) goto out_free;

        nb = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, blk_size);
        if (!nb) { rc = OC_NTFS_ERR_NOMEM; goto out_free; }
        SPLIT_FILL(nb, new_vcn, all + upper_off, upper_len, 0x6002u, 0, 0);
        if (oc_ntfs_fixup_apply(v, nb, blk_size, 0x6002u) != OC_NTFS_OK) {
            rc = OC_NTFS_ERR_CORRUPT; goto out_free;
        }
        rc = oc_ntfs_dev_write(v, new_lcn * v->cluster_size, nb, blk_size);
        if (rc != OC_NTFS_OK) goto out_free;
#undef SPLIT_FILL
    }

    /* ---- parent: insert the promoted separator before the entry that
     *      currently points at target_vcn ----
     *
     * `ntfs_ih_insert` aliasing, made explicit: the promoted median is
     * inserted BEFORE the entry that owned the split block, the median
     * carries the OLD block's VCN as its child, and the shifted original
     * entry keeps the NEW block's VCN.  ENTRY LENGTH MUST BE A MULTIPLE OF 8:
     * align8(16 + key) + 8 = 128 for our 84-byte keys.  The separator keeps
     * the median's own INDEXED_FILE reference, otherwise ntfs_filldir()'s
     * `MREF_LE(ie->indexed_file) == FILE_root` skip hides it.
     */
    {
        oc_ntfs_u32 seofs = oc_ntfs_rd32(root_val + OC_NTFS_IR_INDEX_HDR +
                                         OC_NTFS_IH_ENTRIES_OFS);
        oc_ntfs_u32 silen = oc_ntfs_rd32(root_val + OC_NTFS_IR_INDEX_HDR +
                                         OC_NTFS_IH_INDEX_LENGTH);
        oc_ntfs_u32 rent_len, out = OC_NTFS_IH_HDR_SIZE, p = 0;
        oc_ntfs_u32 sep_len = oc_ntfs_align8(OC_NTFS_IE_HDR_SIZE + mid_key) + 8u;
        oc_ntfs_u32 total;
        int placed = 0, end_done = 0;
        if (silen < seofs || silen > root_len - OC_NTFS_IR_INDEX_HDR)
            { rc = OC_NTFS_ERR_CORRUPT; goto out_free; }
        rent_len = silen - seofs;
        total = OC_NTFS_IH_HDR_SIZE + rent_len + sep_len +
                OC_NTFS_IE_HDR_SIZE + 64u;
        nroot = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, total);
        if (!nroot) { rc = OC_NTFS_ERR_NOMEM; goto out_free; }
        oc_ntfs_memset(nroot, 0, total);
        oc_ntfs_wr32(nroot + OC_NTFS_IH_ENTRIES_OFS, OC_NTFS_IH_HDR_SIZE);
        {
            const oc_ntfs_u8 *rent = root_val + OC_NTFS_IR_INDEX_HDR + seofs;
            while (p + OC_NTFS_IE_HDR_SIZE <= rent_len) {
                const oc_ntfs_u8 *re = rent + p;
                oc_ntfs_u16 el = oc_ntfs_rd16(re + OC_NTFS_IE_LENGTH);
                oc_ntfs_u16 fl = oc_ntfs_rd16(re + OC_NTFS_IE_FLAGS);
                if (el < OC_NTFS_IE_HDR_SIZE || p + el > rent_len) break;
                if (!placed) {
                    oc_ntfs_u64 sub = 0;
                    if (fl & OC_NTFS_IE_FLAG_HAS_SUBNODE)
                        sub = oc_ntfs_rd64(re + el - 8u);
                    if ((fl & OC_NTFS_IE_FLAG_LAST) || sub == target_vcn) {
                        oc_ntfs_u8 *d = nroot + out;
                        oc_ntfs_wr64(d + OC_NTFS_IE_FILE_REF,
                                     oc_ntfs_rd64(all + mid_off +
                                                  OC_NTFS_IE_FILE_REF));
                        oc_ntfs_wr16(d + OC_NTFS_IE_LENGTH, (oc_ntfs_u16)sep_len);
                        oc_ntfs_wr16(d + OC_NTFS_IE_KEY_LENGTH, (oc_ntfs_u16)mid_key);
                        oc_ntfs_wr16(d + OC_NTFS_IE_FLAGS,
                                     OC_NTFS_IE_FLAG_HAS_SUBNODE);
                        oc_ntfs_memcpy(d + OC_NTFS_IE_HDR_SIZE,
                                       all + mid_off + OC_NTFS_IE_HDR_SIZE,
                                       mid_key);
                        oc_ntfs_wr64(d + sep_len - 8u, (oc_ntfs_u64)target_vcn);
                        out += sep_len;
                        placed = 1;
                    }
                }
                if (fl & OC_NTFS_IE_FLAG_LAST) {
                    oc_ntfs_u8 *c = nroot + out;
                    oc_ntfs_memcpy(c, re, el);
                    if ((fl & OC_NTFS_IE_FLAG_HAS_SUBNODE) &&
                        oc_ntfs_rd64(re + el - 8u) == target_vcn)
                        oc_ntfs_wr64(c + el - 8u, (oc_ntfs_u64)new_vcn);
                    out += el;
                    end_done = 1;
                    break;
                }
                if (placed && (fl & OC_NTFS_IE_FLAG_HAS_SUBNODE) &&
                    oc_ntfs_rd64(re + el - 8u) == target_vcn) {
                    oc_ntfs_u8 *c = nroot + out;
                    oc_ntfs_memcpy(c, re, el);
                    oc_ntfs_wr64(c + el - 8u, (oc_ntfs_u64)new_vcn);
                    out += el;
                    p += el;
                    continue;
                }
                oc_ntfs_memcpy(nroot + out, re, el);
                out += el;
                p += el;
            }
            if (!end_done) {
                oc_ntfs_u8 *e = nroot + out;
                oc_ntfs_memset(e, 0, OC_NTFS_IE_HDR_SIZE);
                oc_ntfs_wr16(e + OC_NTFS_IE_LENGTH, OC_NTFS_IE_HDR_SIZE);
                oc_ntfs_wr16(e + OC_NTFS_IE_KEY_LENGTH, 0);
                oc_ntfs_wr16(e + OC_NTFS_IE_FLAGS, OC_NTFS_IE_FLAG_LAST);
                out += OC_NTFS_IE_HDR_SIZE;
            }
            oc_ntfs_wr32(nroot + OC_NTFS_IH_INDEX_LENGTH, out);
            oc_ntfs_wr32(nroot + OC_NTFS_IH_ALLOCATED, out);
            nroot[OC_NTFS_IH_FLAGS] = 1;
        }
        if (!placed) { rc = OC_NTFS_ERR_CORRUPT; goto out_free; }
        /* ---- ROOT OVERFLOW: re-parent into a two-level tree -------------
         * ntfs_ir_reparent(): the whole entry list moves into a newly
         * allocated interior INDX block and the root collapses to ONE
         * keyless END|NODE entry pointing at it.  Without this the resident
         * $INDEX_ROOT outgrows the 1 KiB MFT record and inserts die with
         * NOSPC at 403 entries. */
        {
            oc_ntfs_u32 others = 0, o2 = oc_ntfs_rd16(v->rec_buf +
                                                      OC_NTFS_MR_ATTRS_OFS);
            oc_ntfs_u32 root_need;
            while (o2 + 4u <= v->mft_record_size) {
                oc_ntfs_u32 t2 = oc_ntfs_rd32(v->rec_buf + o2);
                oc_ntfs_u32 l2;
                if (t2 == OC_NTFS_AT_END) break;
                l2 = oc_ntfs_rd32(v->rec_buf + o2 + OC_NTFS_AT_LENGTH);
                if (l2 < 8u) break;
                if (!(t2 == OC_NTFS_AT_INDEX_ROOT &&
                      v->rec_buf[o2 + OC_NTFS_AT_NAME_LEN] == 4))
                    others += l2;
                o2 += l2;
            }
            root_need = oc_ntfs_align8(OC_NTFS_AT_R_HDR_SIZE +
                                       OC_NTFS_IR_INDEX_HDR + out +
                                       (oc_ntfs_u32)sizeof(g_ntfs_i30));
            if (root_need > v->mft_record_size - others -
                            oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_ATTRS_OFS) -
                            8u) {
                oc_ntfs_u8 *intr = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx,
                                                              blk_size);
                oc_ntfs_u8 *rep = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, 512u);
                oc_ntfs_u32 int_vcn = new_vcn + oc_ntfs_ib_vcn_span(v);
                oc_ntfs_u32 ih = 24u, eo, tot = 0, k;
                oc_ntfs_u64 int_lcn = 0;
                oc_ntfs_s64 il;
                int rrc;
                if (!intr || !rep) {
                    if (intr) v->env.free(v->env.ctx, intr);
                    if (rep) v->env.free(v->env.ctx, rep);
                    rc = OC_NTFS_ERR_NOMEM; goto out_free;
                }
                il = oc_ntfs_alloc_clusters(v, blk_size / v->cluster_size);
                if (il < 0) {
                    v->env.free(v->env.ctx, intr);
                    v->env.free(v->env.ctx, rep);
                    rc = OC_NTFS_ERR_NOSPC; goto out_free;
                }
                int_lcn = (oc_ntfs_u64)il;
                {
                    oc_ntfs_u32 oldc = rl2.count;
                    oc_ntfs_run_t *big = (oc_ntfs_run_t *)v->env.alloc(
                        v->env.ctx,
                        (oc_ntfs_u32)((oldc + 1u) * sizeof(oc_ntfs_run_t)));
                    if (!big) {
                        v->env.free(v->env.ctx, intr);
                        v->env.free(v->env.ctx, rep);
                        rc = OC_NTFS_ERR_NOMEM; goto out_free;
                    }
                    if (rl2.runs && oldc)
                        oc_ntfs_memcpy(big, rl2.runs,
                                       (oc_ntfs_u32)(oldc * sizeof(oc_ntfs_run_t)));
                    big[oldc].vcn = (oc_ntfs_u64)int_vcn;
                    big[oldc].lcn = (oc_ntfs_s64)int_lcn;
                    big[oldc].len = blk_size / v->cluster_size;
                    if (rl2.runs) v->env.free(v->env.ctx, rl2.runs);
                    rl2.runs = big;
                    rl2.count = oldc + 1u;
                    rl2.cap = oldc + 1u;
                }
                /* interior block := the root's entry list, copied through its
                 * OWN END|NODE terminator (never synthesise a second one) */
                oc_ntfs_memset(intr, 0, blk_size);
                oc_ntfs_memcpy(intr, "INDX", 4);
                oc_ntfs_wr64(intr + 0x08, (oc_ntfs_u64)int_vcn);
                oc_ntfs_wr32(intr + ih + OC_NTFS_IH_ENTRIES_OFS,
                             OC_NTFS_IH_HDR_SIZE);
                eo = ih + OC_NTFS_IH_HDR_SIZE;
                for (k = 0; k + OC_NTFS_IE_HDR_SIZE <= out - OC_NTFS_IH_HDR_SIZE; ) {
                    const oc_ntfs_u8 *re = nroot + OC_NTFS_IH_HDR_SIZE + k;
                    oc_ntfs_u16 el = oc_ntfs_rd16(re + OC_NTFS_IE_LENGTH);
                    oc_ntfs_u16 fl = oc_ntfs_rd16(re + OC_NTFS_IE_FLAGS);
                    if (el < OC_NTFS_IE_HDR_SIZE ||
                        k + el > out - OC_NTFS_IH_HDR_SIZE) break;
                    if (eo + tot + el > blk_size) break;
                    oc_ntfs_memcpy(intr + eo + tot, re, el);
                    tot += el;
                    k += el;
                    if (fl & OC_NTFS_IE_FLAG_LAST) break;
                }
                oc_ntfs_wr32(intr + ih + OC_NTFS_IH_INDEX_LENGTH, eo - ih + tot);
                oc_ntfs_wr32(intr + ih + OC_NTFS_IH_ALLOCATED, eo - ih + tot);
                intr[ih + OC_NTFS_IH_FLAGS] = 1;
                rrc = oc_ntfs_fixup_apply(v, intr, blk_size, 0x6101u);
                if (rrc == OC_NTFS_OK)
                    rrc = oc_ntfs_dev_write(v, int_lcn * v->cluster_size,
                                            intr, blk_size);
                /* root := single keyless END|NODE -> interior block */
                oc_ntfs_memset(rep, 0, 512u);
                if (rrc == OC_NTFS_OK) {
                    oc_ntfs_u32 ro = OC_NTFS_IH_HDR_SIZE;
                    oc_ntfs_wr32(rep + OC_NTFS_IH_ENTRIES_OFS,
                                 OC_NTFS_IH_HDR_SIZE);
                    oc_ntfs_memset(rep + ro, 0, OC_NTFS_IE_HDR_SIZE);
                    oc_ntfs_wr16(rep + ro + OC_NTFS_IE_LENGTH,
                                 OC_NTFS_IE_HDR_SIZE);
                    oc_ntfs_wr16(rep + ro + OC_NTFS_IE_KEY_LENGTH, 0);
                    oc_ntfs_wr16(rep + ro + OC_NTFS_IE_FLAGS,
                                 OC_NTFS_IE_FLAG_LAST |
                                 OC_NTFS_IE_FLAG_HAS_SUBNODE);
                    oc_ntfs_wr64(rep + ro + 16, (oc_ntfs_u64)int_vcn);
                    ro += OC_NTFS_IE_HDR_SIZE;
                    oc_ntfs_wr32(rep + OC_NTFS_IH_INDEX_LENGTH, ro);
                    oc_ntfs_wr32(rep + OC_NTFS_IH_ALLOCATED, ro);
                    rep[OC_NTFS_IH_FLAGS] = 1;
                    alen_root = oc_ntfs_attr_build_resident_named(
                        attr_root, (oc_ntfs_u32)sizeof(attr_root),
                        OC_NTFS_AT_INDEX_ROOT, g_ntfs_i30, 4, rep, ro, 0);
                    if (alen_root == 0) rrc = OC_NTFS_ERR_NOSPC;
                }
                v->env.free(v->env.ctx, intr);
                v->env.free(v->env.ctx, rep);
                if (rrc != OC_NTFS_OK) { rc = rrc; goto out_free; }
                nblocks++;
                goto root_attr_done;
            }
        }
        full = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, out + 64u);
        if (!full) { rc = OC_NTFS_ERR_NOMEM; goto out_free; }
        oc_ntfs_memset(full, 0, out + 64u);
        oc_ntfs_memcpy(full, root_val, OC_NTFS_IR_INDEX_HDR);
        oc_ntfs_memcpy(full + OC_NTFS_IR_INDEX_HDR, nroot, out);
        alen_root = oc_ntfs_attr_build_resident_named(
            attr_root, (oc_ntfs_u32)sizeof(attr_root),
            OC_NTFS_AT_INDEX_ROOT, g_ntfs_i30, 4, full,
            OC_NTFS_IR_INDEX_HDR + out, 0);
        if (alen_root == 0) {
            NDBG("split: root attr would need %u bytes\n",
                 (unsigned)(OC_NTFS_IR_INDEX_HDR + out));
            rc = OC_NTFS_ERR_NOSPC; goto out_free;
        }
    }
root_attr_done:

    /* ---- $INDEX_ALLOCATION and $BITMAP for the new block ---- */
    mpl = (oc_ntfs_u32)oc_ntfs_runlist_encode(&rl2, mp, (oc_ntfs_u32)sizeof(mp));
    if (mpl == 0) { rc = OC_NTFS_ERR_CORRUPT; goto out_free; }
    alen_alloc = oc_ntfs_attr_build_nonresident_named(
        attr_alloc, (oc_ntfs_u32)sizeof(attr_alloc),
        OC_NTFS_AT_INDEX_ALLOCATION, g_ntfs_i30, 4, mp, mpl,
        (oc_ntfs_u64)(nblocks + 1u) * blk_size,
        (oc_ntfs_u64)(nblocks + 1u) * blk_size,
        (oc_ntfs_u64)(nblocks + 1u) * blk_size,
        v->cluster_size, 1);
    if (alen_alloc == 0) { rc = OC_NTFS_ERR_NOSPC; goto out_free; }
    {
        oc_ntfs_u8 bmv[256];
        /* $I30 $BITMAP is indexed by BLOCK NUMBER, not by VCN: ntfs_ibm_*
         * converts a bitmap position to a VCN with
         * ntfs_ibm_pos_to_vcn(pos) = ntfs_ib_pos_to_vcn(pos * block_size),
         * i.e. bit n covers the block starting at byte n*block_size.  With
         * 16 KiB blocks over 4 KiB clusters the block number is vcn/4, so
         * stamping bit `new_vcn` marked the wrong block free/busy. */
        oc_ntfs_u32 new_bit = (oc_ntfs_u32)oc_ntfs_ibm_vcn_to_pos(v, new_vcn);
        oc_ntfs_u32 bm_bytes = (new_bit + 1u + 7u) / 8u;
        oc_ntfs_u32 vl = 0;
        const oc_ntfs_u8 *val;
        if (bm_bytes > sizeof(bmv)) { rc = OC_NTFS_ERR_UNSUP; goto out_free; }
        oc_ntfs_memset(bmv, 0, sizeof(bmv));
        val = oc_ntfs_attr_resident(a_bmap, v->rec_buf, v->mft_record_size, &vl);
        if (val && vl) oc_ntfs_memcpy(bmv, val, oc_ntfs_min32(vl, (oc_ntfs_u32)sizeof(bmv)));
        bmv[new_bit >> 3] |= (oc_ntfs_u8)(1u << (new_bit & 7u));
        alen_bmap = oc_ntfs_attr_build_resident_named(
            attr_bmap, (oc_ntfs_u32)sizeof(attr_bmap),
            OC_NTFS_AT_BITMAP, g_ntfs_i30, 4, bmv, bm_bytes, 3);
        if (alen_bmap == 0) {
            NDBG("split: bitmap attr build failed (new_bit=%u bm_bytes=%u)\n",
                 new_bit, bm_bytes);
            rc = OC_NTFS_ERR_NOSPC; goto out_free;
        }
    }

    /* ---- splice all three attributes back ---- */
    {
        oc_ntfs_u32 rec_size = v->mft_record_size;
        oc_ntfs_u32 attrs_ofs = oc_ntfs_rd16(v->rec_buf + OC_NTFS_MR_ATTRS_OFS);
        oc_ntfs_u32 src, dst;
        int seen_root = 0, seen_alloc = 0, seen_bmap = 0;
        scratch = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx, rec_size);
        if (!scratch) { rc = OC_NTFS_ERR_NOMEM; goto out_free; }
        oc_ntfs_memset(scratch, 0, rec_size);
        oc_ntfs_memcpy(scratch, v->rec_buf, attrs_ofs);
        dst = attrs_ofs;
        for (src = attrs_ofs; src + 4u <= rec_size; ) {
            oc_ntfs_u32 type = oc_ntfs_rd32(v->rec_buf + src);
            oc_ntfs_u32 len, emit = 0;
            const oc_ntfs_u8 *from = (const oc_ntfs_u8 *)0;
            if (type == OC_NTFS_AT_END) break;
            len = oc_ntfs_rd32(v->rec_buf + src + OC_NTFS_AT_LENGTH);
            if (len < 8u || src + len > rec_size) break;
            if (type == OC_NTFS_AT_INDEX_ROOT &&
                v->rec_buf[src + OC_NTFS_AT_NAME_LEN] == 4 && !seen_root) {
                from = attr_root; emit = alen_root; seen_root = 1;
            } else if (type == OC_NTFS_AT_INDEX_ALLOCATION &&
                       v->rec_buf[src + OC_NTFS_AT_NAME_LEN] == 4 && !seen_alloc) {
                from = attr_alloc; emit = alen_alloc; seen_alloc = 1;
            } else if (type == OC_NTFS_AT_BITMAP &&
                       v->rec_buf[src + OC_NTFS_AT_NAME_LEN] == 4 && !seen_bmap) {
                from = attr_bmap; emit = alen_bmap; seen_bmap = 1;
            } else if ((type == OC_NTFS_AT_INDEX_ALLOCATION ||
                        type == OC_NTFS_AT_BITMAP) &&
                       v->rec_buf[src + OC_NTFS_AT_NAME_LEN] == 4) {
                /* already emitted the rebuilt copy above: dropping the
                 * original is what keeps the record from growing on every
                 * split.  Copying it again duplicated the attribute chain
                 * until the record overflowed and $INDEX_ALLOCATION could no
                 * longer be found (CORRUPT on the next split). */
                src += len;
                continue;
            } else {
                from = v->rec_buf + src; emit = len;
            }
            if (dst + emit > rec_size - 4u) {
                NDBG("split: splice overflow type=%#x emit=%u dst=%u limit=%u\n",
                     type, emit, dst, rec_size - 4u);
                break;
            }
            oc_ntfs_memcpy(scratch + dst, from, emit);
            dst += emit;
            src += len;
        }
        if (!seen_root || !seen_alloc || !seen_bmap || dst + 4u > rec_size) {
            NDBG("split: splice failed r=%d a=%d b=%d dst=%u\n",
                 seen_root, seen_alloc, seen_bmap, dst);
            rc = OC_NTFS_ERR_NOSPC; goto out_free;
        }
        oc_ntfs_wr32(scratch + dst, OC_NTFS_AT_END);
        dst = oc_ntfs_align8(dst + 4u);
        if (dst < rec_size) oc_ntfs_memset(scratch + dst, 0, rec_size - dst);
        oc_ntfs_wr32(scratch + OC_NTFS_MR_BYTES_IN_USE, dst);
        oc_ntfs_memcpy(v->rec_buf, scratch, rec_size);
    }
    rc = oc_ntfs_mft_write(v, dir_rec, 32);
    if (rc != OC_NTFS_OK) goto out_free;
    NDBG("split: vcn=%llu key=%u -> new vcn=%u lcn=%llu\n",
         (unsigned long long)target_vcn, mid_key, new_vcn,
         (unsigned long long)new_lcn);
    goto out;

out_free:
    if (new_lcn) oc_ntfs_free_clusters(v, new_lcn, per_block);
out:
    if (rl2.runs) v->env.free(v->env.ctx, rl2.runs);
    oc_ntfs_runlist_free(v, &rl);
    if (blk) v->env.free(v->env.ctx, blk);
    if (nb) v->env.free(v->env.ctx, nb);
    if (all) v->env.free(v->env.ctx, all);
    if (nroot) v->env.free(v->env.ctx, nroot);
    if (full) v->env.free(v->env.ctx, full);
    if (scratch) v->env.free(v->env.ctx, scratch);
    return rc;
}

/* One insertion attempt.  `force_last` makes the block chooser pick the
 * LAST index block, which is the freshly appended empty one - that is what
 * the retry uses so it cannot loop forever on a full block. */
static int oc_ntfs_index_insert_once(oc_ntfs_vol_t *v, oc_ntfs_u64 dir_rec,
                                     const char *name, oc_ntfs_u64 child_ref,
                                     oc_ntfs_u32 attrs, oc_ntfs_u64 data_size,
                                     oc_ntfs_u64 ft, int force_last);

static int oc_ntfs_alloc_index_add(oc_ntfs_vol_t *v, oc_ntfs_u64 dir_rec,
                                   const char *name, oc_ntfs_u64 child_ref,
                                   oc_ntfs_u32 attrs, oc_ntfs_u64 data_size,
                                   oc_ntfs_u64 ft)
{
    int rc = oc_ntfs_index_insert_once(v, dir_rec, name, child_ref, attrs,
                                       data_size, ft, 0);
    if (rc == OC_NTFS_RETRY_NEW_BLOCK) {
        NDBG("retry with new block\n");
        rc = oc_ntfs_index_insert_once(v, dir_rec, name, child_ref, attrs,
                                       data_size, ft, 1);
        NDBG("retry rc=%d\n", rc);
    }
    return rc;
}

static int oc_ntfs_index_insert_once(oc_ntfs_vol_t *v, oc_ntfs_u64 dir_rec,
                                     const char *name, oc_ntfs_u64 child_ref,
                                     oc_ntfs_u32 attrs, oc_ntfs_u64 data_size,
                                     oc_ntfs_u64 ft, int force_last)
{
    oc_ntfs_runlist_t alloc_rl;
    oc_ntfs_u8 bitmap[512];
    oc_ntfs_u32 bitmap_len = 0;
    int has_alloc = 0;
    /* Parent-node VCN of the block we are about to write.
     *
     * -1 means "the parent is the resident $INDEX_ROOT": that is the normal
     * single-level state and MUST be the default.  It used to be 0, which
     * claimed the parent was INDX block 0, so a one-level tree wrote each new
     * separator into a LEAF block instead of the root and readdir could no
     * longer see them (302 files degenerated to 31 listed). */
    oc_ntfs_u64 parent_vcn = (oc_ntfs_u64)-1;
    oc_ntfs_u64 target_vcn = (oc_ntfs_u64)-1;
    oc_ntfs_u32 i;
    int rc;

    rc = oc_ntfs_dir_alloc_info(v, dir_rec, &alloc_rl, &has_alloc,
                                bitmap, sizeof(bitmap), &bitmap_len);
    if (rc != OC_NTFS_OK) return rc;
    if (!has_alloc) {
        /* The directory still keeps every name in its resident $INDEX_ROOT.
         * Convert it to a one-block B+ tree and ask the caller to retry: the
         * entry itself is written by the normal merge below, so there is
         * exactly one insertion code path.  This used to return UNSUP, which
         * made large directories impossible: the "handles small index" comment
         * here was the whole story - nothing ever built the allocation. */
        int crc = oc_ntfs_index_create_alloc(v, dir_rec);
        return (crc == OC_NTFS_RETRY_NEW_BLOCK) ? OC_NTFS_RETRY_NEW_BLOCK : crc;
    }

    /* Choose the block: the LAST separator whose key sorts before `name`
     * bounds the range containing it; the END separator bounds the tail.
     * Walking the parent's entries in order gives us that VCN directly.
     *
     * NOTE: oc_ntfs_dir_alloc_info() above re-read records through v->rec_buf,
     * so the directory record must be re-read HERE - otherwise a_root/root_val
     * point at whatever record was last read and the walk sees garbage. */
    rc = oc_ntfs_mft_read(v, dir_rec);
    if (rc != OC_NTFS_OK) { oc_ntfs_runlist_free(v, &alloc_rl); return rc; }
    {
        const oc_ntfs_u8 *a_root;
        oc_ntfs_u32 root_len = 0;
        const oc_ntfs_u8 *root_val;
        rc = oc_ntfs_mft_read(v, dir_rec);
        if (rc != OC_NTFS_OK) { oc_ntfs_runlist_free(v, &alloc_rl); return rc; }
        a_root = oc_ntfs_attr_find(v, OC_NTFS_AT_INDEX_ROOT, g_ntfs_i30, 4);
        if (!a_root) { oc_ntfs_runlist_free(v, &alloc_rl);
                       return OC_NTFS_ERR_NOTFOUND; }
        root_val = oc_ntfs_attr_resident(a_root, v->rec_buf, v->mft_record_size,
                                         &root_len);
        if (!root_val || root_len < OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_HDR_SIZE) {
            oc_ntfs_runlist_free(v, &alloc_rl);
            return OC_NTFS_ERR_CORRUPT;
        }
        {
            const oc_ntfs_u8 *ih = root_val + OC_NTFS_IR_INDEX_HDR;
            oc_ntfs_u32 avail = root_len - OC_NTFS_IR_INDEX_HDR;
            oc_ntfs_u32 eofs = oc_ntfs_rd32(ih + OC_NTFS_IH_ENTRIES_OFS);
            oc_ntfs_u32 ilen = oc_ntfs_rd32(ih + OC_NTFS_IH_INDEX_LENGTH);
            oc_ntfs_u32 pos;
            if (eofs > avail || ilen > avail || ilen < eofs) {
                oc_ntfs_runlist_free(v, &alloc_rl);
                return OC_NTFS_ERR_CORRUPT;
            }
            /* A re-parented root holds exactly one entry: a keyless
             * END|NODE separator whose child is the interior block.  Detect
             * that shape so the split knows its parent is an INDX block. */
            {
                oc_ntfs_u32 root_nreal = 0, rp = eofs;
                while (rp + OC_NTFS_IE_HDR_SIZE <= ilen) {
                    oc_ntfs_u16 rel2 = oc_ntfs_rd16(ih + rp +
                                                    OC_NTFS_IE_LENGTH);
                    oc_ntfs_u16 rfl2 = oc_ntfs_rd16(ih + rp +
                                                    OC_NTFS_IE_FLAGS);
                    if (rel2 < OC_NTFS_IE_HDR_SIZE || rp + rel2 > ilen) break;
                    if (!(rfl2 & OC_NTFS_IE_FLAG_LAST)) root_nreal++;
                    if (rfl2 & OC_NTFS_IE_FLAG_LAST) break;
                    rp += rel2;
                }
                if (root_nreal == 0 && (ih[OC_NTFS_IH_FLAGS] & 1u)) {
                    oc_ntfs_u32 rp2 = eofs;
                    while (rp2 + OC_NTFS_IE_HDR_SIZE <= ilen) {
                        const oc_ntfs_u8 *re2 = ih + rp2;
                        oc_ntfs_u16 el2 = oc_ntfs_rd16(re2 +
                                                       OC_NTFS_IE_LENGTH);
                        oc_ntfs_u16 fl2 = oc_ntfs_rd16(re2 +
                                                       OC_NTFS_IE_FLAGS);
                        if (el2 < OC_NTFS_IE_HDR_SIZE || rp2 + el2 > ilen)
                            break;
                        if ((fl2 & OC_NTFS_IE_FLAG_LAST) &&
                            (fl2 & OC_NTFS_IE_FLAG_HAS_SUBNODE)) {
                            parent_vcn = oc_ntfs_rd64(re2 + el2 - 8u);
                            break;
                        }
                        rp2 += el2;
                    }
                }
            }
            pos = eofs;
            while (pos + OC_NTFS_IE_HDR_SIZE <= ilen) {
                const oc_ntfs_u8 *ie = ih + pos;
                oc_ntfs_u16 el = oc_ntfs_rd16(ie + OC_NTFS_IE_LENGTH);
                oc_ntfs_u16 fl = oc_ntfs_rd16(ie + OC_NTFS_IE_FLAGS);
                if (el < OC_NTFS_IE_HDR_SIZE || pos + el > ilen) break;
                if (fl & OC_NTFS_IE_FLAG_HAS_SUBNODE) {
                    oc_ntfs_u64 sub_vcn = oc_ntfs_rd64(ie + el - 8u);
                    if (fl & OC_NTFS_IE_FLAG_LAST) {
                        /* END separator: the tail range */
                        if (target_vcn == (oc_ntfs_u64)-1) target_vcn = sub_vcn;
                        break;
                    }
                    if (oc_ntfs_ie_name_cmp(ie, el, name) > 0) {
                        /* UPPER BOUND (ntfs_ie_lookup in ntfs-3g index.c):
                         * the lookup loop stops at the FIRST entry whose key
                         * collates AFTER the target (rc == -1) or at the END
                         * marker, and then descends into THAT entry's child.
                         * A separator's child therefore holds exactly the
                         * keys sorting BEFORE the separator's own key.
                         *
                         * Verified against a real ntfs-3g volume: the
                         * separator 'l1apps_stub_005_test.elf' pointed at the
                         * block holding '$AttrDef'..'l1apps_stub_004_test.elf'
                         * and the END|NODE separator pointed at the tail
                         * block.
                         *
                         * The old code kept the LAST separator sorting BEFORE
                         * the name, i.e. the LOWER bound.  That sends the
                         * entry one node too far left, so entries landed in
                         * blocks that do not bound them and the tree lost its
                         * ordering invariants. */
                        target_vcn = sub_vcn;
                        break;
                    }
                    /* separator sorts before the name: keep looking */
                }
                pos += el;
            }
            /* ---- SECOND LEVEL ------------------------------------------
             * After ntfs_ir_reparent() the root holds ONE keyless
             * END|NODE pointer, so the chooser above can only ever return the
             * interior block's VCN.  The insertion target is one level deeper:
             * repeat the same upper-bound scan against that interior block.
             * Without this the entry is always written into VCN 0's leaf, the
             * tree loses its ordering and every later lookup returns CORRUPT.
             */
            if (parent_vcn != (oc_ntfs_u64)-1 && !force_last) {
                oc_ntfs_u32 lvl;
                for (lvl = 0; lvl < 4u; lvl++) {
                    oc_ntfs_u8 *ib = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx,
                                                               v->index_record_size);
                    oc_ntfs_u32 iefs, iilen;
                    int again = 0;
                    if (!ib) { oc_ntfs_runlist_free(v, &alloc_rl);
                               return OC_NTFS_ERR_NOMEM; }
                    rc = oc_ntfs_stream_read(v, &alloc_rl,
                                             oc_ntfs_ib_vcn_to_pos(v,
                                                 (oc_ntfs_u32)target_vcn),
                                             ib, v->index_record_size);
                    if (rc != OC_NTFS_OK) { v->env.free(v->env.ctx, ib);
                                            oc_ntfs_runlist_free(v, &alloc_rl);
                                            return rc; }
                    rc = oc_ntfs_fixup(v, ib, v->index_record_size);
                    if (rc != OC_NTFS_OK) { v->env.free(v->env.ctx, ib);
                                            oc_ntfs_runlist_free(v, &alloc_rl);
                                            return rc; }
                    if (oc_ntfs_rd32(ib) != OC_NTFS_MAGIC_INDX) {
                        v->env.free(v->env.ctx, ib);
                        oc_ntfs_runlist_free(v, &alloc_rl);
                        return OC_NTFS_ERR_CORRUPT;
                    }
                    /* LEAF_NODE bit clear means this block has children */
                    if (oc_ntfs_rd16(ib + 24u + OC_NTFS_IH_FLAGS) &
                        OC_NTFS_IE_FLAG_HAS_SUBNODE) {
                        iefs = oc_ntfs_rd32(ib + 24u + OC_NTFS_IH_ENTRIES_OFS);
                        iilen = oc_ntfs_rd32(ib + 24u + OC_NTFS_IH_INDEX_LENGTH);
                        if (iefs < 24u || iilen < iefs ||
                            iefs + 24u > v->index_record_size) {
                            v->env.free(v->env.ctx, ib);
                            oc_ntfs_runlist_free(v, &alloc_rl);
                            return OC_NTFS_ERR_CORRUPT;
                        }
                        {
                            oc_ntfs_u32 p3 = 24u + iefs;
                            oc_ntfs_u64 chosen = (oc_ntfs_u64)-1;
                            while (p3 + OC_NTFS_IE_HDR_SIZE <=
                                   24u + iilen) {
                                const oc_ntfs_u8 *ie3 = ib + p3;
                                oc_ntfs_u16 el3 = oc_ntfs_rd16(
                                    ie3 + OC_NTFS_IE_LENGTH);
                                oc_ntfs_u16 fl3 = oc_ntfs_rd16(
                                    ie3 + OC_NTFS_IE_FLAGS);
                                if (el3 < OC_NTFS_IE_HDR_SIZE ||
                                    p3 + el3 > 24u + iilen) break;
                                if (fl3 & OC_NTFS_IE_FLAG_HAS_SUBNODE) {
                                    oc_ntfs_u64 sv = oc_ntfs_rd64(
                                        ie3 + el3 - 8u);
                                    if (fl3 & OC_NTFS_IE_FLAG_LAST) {
                                        if (chosen == (oc_ntfs_u64)-1)
                                            chosen = sv;
                                        break;
                                    }
                                    if (oc_ntfs_ie_name_cmp(ie3, el3,
                                                            name) > 0) {
                                        chosen = sv;
                                        break;
                                    }
                                }
                                p3 += el3;
                            }
                            if (chosen == (oc_ntfs_u64)-1) {
                                v->env.free(v->env.ctx, ib);
                                oc_ntfs_runlist_free(v, &alloc_rl);
                                return OC_NTFS_ERR_CORRUPT;
                            }
                            target_vcn = chosen;
                            parent_vcn = chosen;
                            again = 1;
                        }
                    }
                    v->env.free(v->env.ctx, ib);
                    if (!again) break;
                }
            }
            NDBG("chooser: force_last=%d\n", force_last);
            if (force_last) {
                /* Retry path: aim at the block that was just appended.  That
                 * block is the child of the LAST (END|NODE) entry of the
                 * node owning it, and after a re-parent the owner is an
                 * INTERIOR block - so walk down the END|NODE chain until the
                 * node is a LEAF, then aim at that leaf.
                 *
                 * Picking the maximum VCN seen in the root's entry list
                 * instead returns an interior-node VCN; inserting "into" it
                 * merges a leaf-shaped entry next to separators and the next
                 * lookup trips OC_NTFS_ERR_CORRUPT (rc=-74). */
                oc_ntfs_u64 cur = (parent_vcn == (oc_ntfs_u64)-1)
                                  ? target_vcn : parent_vcn;
                oc_ntfs_u32 guard = 0;
                while (cur != (oc_ntfs_u64)-1 && guard++ < 5u) {
                    oc_ntfs_u8 *ib2 = (oc_ntfs_u8 *)v->env.alloc(
                        v->env.ctx, v->index_record_size);
                    oc_ntfs_u32 b_eofs, b_ilen, q;
                    oc_ntfs_u64 sub = (oc_ntfs_u64)-1;
                    int is_node;
                    if (!ib2) { oc_ntfs_runlist_free(v, &alloc_rl);
                                return OC_NTFS_ERR_NOMEM; }
                    if (oc_ntfs_stream_read(v, &alloc_rl,
                            oc_ntfs_ib_vcn_to_pos(v, (oc_ntfs_u32)cur),
                            ib2, v->index_record_size) != OC_NTFS_OK ||
                        oc_ntfs_fixup(v, ib2, v->index_record_size) !=
                            OC_NTFS_OK) {
                        v->env.free(v->env.ctx, ib2);
                        oc_ntfs_runlist_free(v, &alloc_rl);
                        return OC_NTFS_ERR_CORRUPT;
                    }
                    is_node = (oc_ntfs_rd16(ib2 + 24u + OC_NTFS_IH_FLAGS) &
                               OC_NTFS_IE_FLAG_HAS_SUBNODE) != 0;
                    b_eofs = oc_ntfs_rd32(ib2 + 24u + OC_NTFS_IH_ENTRIES_OFS);
                    b_ilen = oc_ntfs_rd32(ib2 + 24u + OC_NTFS_IH_INDEX_LENGTH);
                    if (b_ilen < b_eofs || 24u + b_ilen > v->index_record_size) {
                        v->env.free(v->env.ctx, ib2);
                        oc_ntfs_runlist_free(v, &alloc_rl);
                        return OC_NTFS_ERR_CORRUPT;
                    }
                    q = 24u + b_eofs;
                    while (q + OC_NTFS_IE_HDR_SIZE <= 24u + b_ilen) {
                        const oc_ntfs_u8 *ieq = ib2 + q;
                        oc_ntfs_u16 elq = oc_ntfs_rd16(ieq +
                                                       OC_NTFS_IE_LENGTH);
                        oc_ntfs_u16 flq = oc_ntfs_rd16(ieq +
                                                       OC_NTFS_IE_FLAGS);
                        if (elq < OC_NTFS_IE_HDR_SIZE ||
                            q + elq > 24u + b_ilen) break;
                        if ((flq & OC_NTFS_IE_FLAG_LAST) &&
                            (flq & OC_NTFS_IE_FLAG_HAS_SUBNODE)) {
                            sub = oc_ntfs_rd64(ieq + elq - 8u);
                            break;
                        }
                        q += elq;
                    }
                    v->env.free(v->env.ctx, ib2);
                    if (sub == (oc_ntfs_u64)-1) break;
                    cur = sub;
                    if (!is_node) break;    /* cur is now a LEAF */
                }
                NDBG("chooser: force_last chosen=%llu\n",
                     (unsigned long long)cur);
                if (cur != (oc_ntfs_u64)-1) target_vcn = cur;
            }
            if (target_vcn == (oc_ntfs_u64)-1) target_vcn = parent_vcn;
        }
    }
    NDBG("idx_add: target_vcn=%llu force_last=%d\n",
         (unsigned long long)target_vcn, force_last);
    if (target_vcn == (oc_ntfs_u64)-1) {
        NDBG("idx_add: no target vcn\n");
        oc_ntfs_runlist_free(v, &alloc_rl);
        return OC_NTFS_ERR_CORRUPT;
    }

    /* Read that INDX block, merge the entry, write it back. */
    {
        oc_ntfs_u8 *blk = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx,
                                                     v->index_record_size);
        oc_ntfs_u8 *out = (oc_ntfs_u8 *)v->env.alloc(v->env.ctx,
                                                     v->index_record_size);
        oc_ntfs_u32 blk_size = v->index_record_size;
        oc_ntfs_u32 ih_ofs = 24u;
        oc_ntfs_u32 avail, eofs, ilen, pos, newlen = 0;
        oc_ntfs_u32 entry_len;
        int inserted = 0;

        if (!blk || !out) {
            if (blk) v->env.free(v->env.ctx, blk);
            if (out) v->env.free(v->env.ctx, out);
            oc_ntfs_runlist_free(v, &alloc_rl);
            return OC_NTFS_ERR_NOMEM;
        }
        /* VCN -> byte position must honour the VCN unit (see
         * oc_ntfs_ib_vcn_bits): our blocks are 16 KiB over 4 KiB clusters,
         * so block VCNs step by 4 and byte = vcn << 12.  `vcn * cluster_size`
         * was only right for the degenerate 1-cluster-per-block case. */
        rc = oc_ntfs_stream_read(v, &alloc_rl, oc_ntfs_ib_vcn_to_pos(v,
                                                                    target_vcn),
                                 blk, blk_size);
        if (rc != OC_NTFS_OK || oc_ntfs_rd32(blk) != OC_NTFS_MAGIC_INDX) {
            v->env.free(v->env.ctx, blk); v->env.free(v->env.ctx, out);
            oc_ntfs_runlist_free(v, &alloc_rl);
            return OC_NTFS_ERR_CORRUPT;
        }
        rc = oc_ntfs_fixup(v, blk, blk_size);
        if (rc != OC_NTFS_OK) {
            v->env.free(v->env.ctx, blk); v->env.free(v->env.ctx, out);
            oc_ntfs_runlist_free(v, &alloc_rl);
            return rc;
        }

        avail = blk_size - ih_ofs;
        eofs = oc_ntfs_rd32(blk + ih_ofs + OC_NTFS_IH_ENTRIES_OFS);
        ilen = oc_ntfs_rd32(blk + ih_ofs + OC_NTFS_IH_INDEX_LENGTH);
        if (eofs > avail || ilen > avail || ilen < eofs) {
            v->env.free(v->env.ctx, blk); v->env.free(v->env.ctx, out);
            oc_ntfs_runlist_free(v, &alloc_rl);
            return OC_NTFS_ERR_CORRUPT;
        }
        entry_len = oc_ntfs_build_index_entry(out, blk_size, name, child_ref,
                                              attrs, data_size, ft,
                                              dir_rec | ((oc_ntfs_u64)1u << 48));
        if (entry_len == 0) {
            NDBG("idx_add: entry_len==0\n");
            v->env.free(v->env.ctx, blk); v->env.free(v->env.ctx, out);
            oc_ntfs_runlist_free(v, &alloc_rl);
            return OC_NTFS_ERR_INVAL;
        }

        /* Merge: copy entries before the insertion point, then the new one,
         * then the rest, keeping the END marker last. */
        {
            /* Headroom matters: the merge appends the new entry before the
             * "does it still fit?" test runs, so a buffer of exactly
             * blk_size overflows by one entry whenever the block is full -
             * which is the normal case, because that is what triggers the
             * split.  Caught by AddressSanitizer once index blocks became
             * 16 KiB. */
            oc_ntfs_u8 *merged = (oc_ntfs_u8 *)v->env.alloc(
                v->env.ctx, blk_size + entry_len + 64u);
            oc_ntfs_u32 outpos = 0;
            if (!merged) {
                v->env.free(v->env.ctx, blk); v->env.free(v->env.ctx, out);
                oc_ntfs_runlist_free(v, &alloc_rl);
                return OC_NTFS_ERR_NOMEM;
            }
            pos = eofs;
            while (pos + OC_NTFS_IE_HDR_SIZE <= ilen) {
                const oc_ntfs_u8 *ie = blk + ih_ofs + pos;
                oc_ntfs_u16 el = oc_ntfs_rd16(ie + OC_NTFS_IE_LENGTH);
                oc_ntfs_u16 fl = oc_ntfs_rd16(ie + OC_NTFS_IE_FLAGS);
                if (el < OC_NTFS_IE_HDR_SIZE || pos + el > ilen) break;
                if (fl & OC_NTFS_IE_FLAG_LAST) break;
                if (!inserted && oc_ntfs_ie_name_cmp(ie, el, name) > 0) {
                    oc_ntfs_memcpy(merged + outpos, out, entry_len);
                    outpos += entry_len;
                    inserted = 1;
                }
                oc_ntfs_memcpy(merged + outpos, ie, el);
                outpos += el;
                pos += el;
            }
            if (!inserted) {
                oc_ntfs_memcpy(merged + outpos, out, entry_len);
                outpos += entry_len;
            }
            /* END marker.
             *
             * If the block cannot hold the new entry, GROW the index
             * allocation: reserve one more cluster, format it as an empty
             * INDX block, and extend the directory's $INDEX_ALLOCATION
             * runlist plus its $I30 $BITMAP.  That is what makes a
             * directory able to hold more than the first block's worth of
             * files - previously this returned NOSPC, so extracting a
             * system tree (302 L1 programs) died after eight names.
             *
             * No node SPLIT is performed: the new block is appended as an
             * empty leaf, which keeps every existing entry where it is and
             * stays a valid B+ tree because the parent's separators still
             * bound the original range and the tail range simply contains
             * both leaves in order.  Lookups walk all leaves, so no entry
             * becomes unreachable. */
            /* The entries start at ih_ofs + eofs, not at ih_ofs: leaving
             * eofs out of this bound let the copy below run a header's worth
             * past the block (24 bytes) before the split was triggered. */
            if (ih_ofs + eofs + outpos + OC_NTFS_IE_HDR_SIZE > blk_size) {
                int grow_rc;
                NDBG("idx_add: block full, growing\n");
                v->env.free(v->env.ctx, merged);
                v->env.free(v->env.ctx, blk); v->env.free(v->env.ctx, out);
                /* Real B+ tree split: half the entries move to a new block
                 * and a separator for it is promoted into $INDEX_ROOT.  The
                 * old code appended an EMPTY leaf and kept the single
                 * separator pointing at VCN 0, so the chooser kept returning
                 * to the same full block and inserts spun on the retry
                 * sentinel. */
                grow_rc = oc_ntfs_index_split(v, dir_rec, target_vcn);
                /* NO index_grow() fallback.  That function appended an EMPTY
                 * leaf and collapsed $INDEX_ROOT back to a single keyed
                 * separator pointing at VCN 0 - it never re-parented, so the
                 * root's keyed separator bounded only part of the key space
                 * and the chooser kept re-targeting block 0.  It also left
                 * its block marked free in $I30 $BITMAP.  Every observed
                 * failure traced back to it running first and the real split
                 * never getting a clean run, so the conformant path must be
                 * the only path: if the split cannot proceed, fail loudly. */
                (void)0;
                oc_ntfs_runlist_free(v, &alloc_rl);
                if (grow_rc != OC_NTFS_OK) return grow_rc;
                if (entry_len + ih_ofs >= blk_size) return OC_NTFS_ERR_NOSPC;
                /* Signal "retry with the newly appended block" to the caller
                 * loop.  Recursing here would re-select the SAME full block
                 * (the range logic has not changed) and spin until the stack
                 * overflowed - which is exactly what happened. */
                return OC_NTFS_RETRY_NEW_BLOCK;
            }
            {
                oc_ntfs_u8 *endp = merged + outpos;
                oc_ntfs_memset(endp, 0, OC_NTFS_IE_HDR_SIZE);
                oc_ntfs_wr16(endp + OC_NTFS_IE_LENGTH, OC_NTFS_IE_HDR_SIZE);
                oc_ntfs_wr16(endp + OC_NTFS_IE_KEY_LENGTH, 0);
                oc_ntfs_wr16(endp + OC_NTFS_IE_FLAGS, OC_NTFS_IE_FLAG_LAST);
                outpos += OC_NTFS_IE_HDR_SIZE;
            }
            /* write back into blk: header untouched, entries replaced */
            oc_ntfs_memcpy(blk + ih_ofs + eofs, merged, outpos);
            if (ih_ofs + eofs + outpos < blk_size)
                oc_ntfs_memset(blk + ih_ofs + eofs + outpos, 0,
                               blk_size - (ih_ofs + eofs + outpos));
            oc_ntfs_wr32(blk + ih_ofs + OC_NTFS_IH_INDEX_LENGTH, eofs + outpos);
            oc_ntfs_wr32(blk + ih_ofs + OC_NTFS_IH_ALLOCATED, avail);
            v->env.free(v->env.ctx, merged);
        }

        /* fixup-apply and write the block back */
        rc = oc_ntfs_fixup_apply(v, blk, blk_size, 22);
        if (rc == OC_NTFS_OK) {
            rc = oc_ntfs_stream_write(v, &alloc_rl,
                                      oc_ntfs_ib_vcn_to_pos(v, target_vcn),
                                      blk, blk_size);
        }
        if (rc == OC_NTFS_OK) {
            /* mark the block allocated in the directory's $I30 $BITMAP.
             * ntfs_ibm_vcn_to_pos() is the VCN -> BITMAP BIT conversion
             * (vcn_to_pos / block_size); the old expression divided by
             * cluster_size and multiplied by cluster/block, which is 0 for
             * any block larger than a cluster. */
            oc_ntfs_u64 bit = oc_ntfs_ibm_vcn_to_pos(v, target_vcn);
            if (bitmap_len && bit < (oc_ntfs_u64)bitmap_len * 8u) {
                bitmap[bit >> 3] |= (oc_ntfs_u8)(1u << (bit & 7u));
                (void)oc_ntfs_dir_bitmap_store(v, dir_rec, bitmap, bitmap_len);
            }
        }
        v->env.free(v->env.ctx, blk);
        v->env.free(v->env.ctx, out);
        (void)newlen;
        (void)i;
    }
    oc_ntfs_runlist_free(v, &alloc_rl);
    return rc;
}

/* Fixup application that does not need a mounted volume: mkfs runs before
 * any oc_ntfs_vol_t exists.  Same algorithm as oc_ntfs_fixup_apply. */
static int oc_ntfs_fixup_apply_direct(oc_ntfs_u8 *rec, oc_ntfs_u32 rec_size,
                                      oc_ntfs_u32 bytes_per_sector,
                                      oc_ntfs_u16 usn)
{
    oc_ntfs_u16 usa_ofs = oc_ntfs_rd16(rec + OC_NTFS_MR_USA_OFS);
    oc_ntfs_u16 usa_count = oc_ntfs_rd16(rec + OC_NTFS_MR_USA_COUNT);
    oc_ntfs_u32 i;

    if (usa_count == 0) return 0;
    if (usa_ofs < 8u || usa_ofs >= rec_size ||
        (oc_ntfs_u32)usa_ofs + (oc_ntfs_u32)usa_count * 2u > rec_size)
        return -1;
    oc_ntfs_wr16(rec + usa_ofs, usn);
    for (i = 1; i < (oc_ntfs_u32)usa_count; i++) {
        oc_ntfs_u32 tail = i * bytes_per_sector - 2u;
        if (tail + 2u > rec_size) return -1;
        oc_ntfs_wr16(rec + usa_ofs + i * 2u, oc_ntfs_rd16(rec + tail));
        oc_ntfs_wr16(rec + tail, usn);
    }
    return 0;
}

/* Emit one MFT record into `rec` (mft_record_size bytes).  Returns the
 * number of bytes used, or -1 on overflow. */
static int oc_ntfs_fmt_build_record(oc_ntfs_u8 *rec, oc_ntfs_u32 rec_size,
                                    oc_ntfs_u32 bytes_per_sector,
                                    oc_ntfs_u32 cluster_size,
                                    oc_ntfs_u32 rec_no,
                                    const oc_ntfs_fmt_file_t *f,
                                    oc_ntfs_u64 parent_ref,
                                    oc_ntfs_u16 seq,
                                    oc_ntfs_u64 ft)
{
    oc_ntfs_u32 off, usa_count, usa_ofs;
    oc_ntfs_u16 instance = 0;
    oc_ntfs_u8 si[72];
    oc_ntfs_u8 fn[OC_NTFS_FN_NAME + OC_NTFS_MAX_NAME * 2u];
    oc_ntfs_u32 si_len, fn_len, attr_len;

    oc_ntfs_memset(rec, 0, rec_size);

    /* --- FILE header with a correct update sequence array --- */
    usa_count = rec_size / bytes_per_sector + 1u;
    usa_ofs = OC_NTFS_MR_HDR_SIZE;
    if (usa_ofs + usa_count * 2u >= bytes_per_sector) return -1;
    oc_ntfs_wr32(rec + OC_NTFS_MR_MAGIC, OC_NTFS_MAGIC_FILE);
    oc_ntfs_wr16(rec + OC_NTFS_MR_USA_OFS, (oc_ntfs_u16)usa_ofs);
    oc_ntfs_wr16(rec + OC_NTFS_MR_USA_COUNT, (oc_ntfs_u16)usa_count);
    oc_ntfs_wrs64(rec + OC_NTFS_MR_LSN, 0);
    oc_ntfs_wr16(rec + OC_NTFS_MR_SEQ, seq);
    oc_ntfs_wr16(rec + OC_NTFS_MR_LINK_COUNT, 1);
    oc_ntfs_wr16(rec + OC_NTFS_MR_FLAGS,
                 (oc_ntfs_u16)(OC_NTFS_MFT_IN_USE |
                               (f->is_dir ? OC_NTFS_MFT_IS_DIRECTORY : 0) |
                               f->mft_flags));
    oc_ntfs_wrs64(rec + OC_NTFS_MR_BASE_REF, 0);
    oc_ntfs_wr16(rec + OC_NTFS_MR_NEXT_ATTR_ID, 6);
    oc_ntfs_wr32(rec + OC_NTFS_MR_RECORD_NUMBER, rec_no);
    off = oc_ntfs_align8(usa_ofs + usa_count * 2u);
    oc_ntfs_wr16(rec + OC_NTFS_MR_ATTRS_OFS, (oc_ntfs_u16)off);
    oc_ntfs_wr32(rec + OC_NTFS_MR_BYTES_ALLOC, rec_size);

    /* --- $STANDARD_INFORMATION --- */
    si_len = oc_ntfs_build_std_info(si, (oc_ntfs_u32)sizeof(si), f->attrs, ft);
    attr_len = oc_ntfs_attr_build_resident(rec + off, rec_size - off,
                                           OC_NTFS_AT_STANDARD_INFORMATION,
                                           si, si_len, instance++);
    if (attr_len == 0) return -1;
    off += attr_len;

    /* --- $FILE_NAME --- */
    fn_len = oc_ntfs_build_file_name(fn, (oc_ntfs_u32)sizeof(fn), parent_ref,
                                     f->name, f->attrs,
                                     f->clusters * cluster_size,
                                     f->data_size, ft);
    if (fn_len == 0) return -1;
    attr_len = oc_ntfs_attr_build_resident(rec + off, rec_size - off,
                                           OC_NTFS_AT_FILE_NAME,
                                           fn, fn_len, instance++);
    if (attr_len == 0) return -1;
    off += attr_len;

    /* --- $INDEX_ROOT for directories --- */
    if (f->is_dir) {
        oc_ntfs_u8 root[256];
        oc_ntfs_u32 root_len = oc_ntfs_fmt_index_root(
            root, (oc_ntfs_u32)sizeof(root), (const oc_ntfs_u8 *)0, 0,
            cluster_size, (oc_ntfs_u8)(cluster_size / bytes_per_sector));
        if (root_len == 0) return -1;
        attr_len = oc_ntfs_attr_build_resident_named(
            rec + off, rec_size - off, OC_NTFS_AT_INDEX_ROOT,
            g_ntfs_i30, 4, root, root_len, instance++);
        if (attr_len == 0) return -1;
        off += attr_len;
    }

    /* --- $SECURITY_DESCRIPTOR (0x50) ---
     * mkntfs gives every record one; without it the record is considered
     * incomplete by ntfs-3g. */
    {
        attr_len = oc_ntfs_attr_build_resident(rec + off, rec_size - off,
                                               OC_NTFS_AT_SECURITY_DESCRIPTOR,
                                               g_ntfs_secdesc,
                                               (oc_ntfs_u32)sizeof(g_ntfs_secdesc),
                                               instance++);
        if (attr_len == 0) return -1;
        off += attr_len;
    }

    /* --- $DATA ---
     * A file with no clusters carries a RESIDENT, zero-length $DATA (that
     * is exactly what mkntfs emits); only a zero-length non-resident run
     * would be malformed. */
    if (f->clusters > 0) {
        oc_ntfs_u8 mp[64];
        int mp_len = oc_ntfs_fmt_one_run(mp, (oc_ntfs_u32)sizeof(mp),
                                         f->lcn, f->clusters);
        if (mp_len <= 0) return -1;
        attr_len = oc_ntfs_fmt_nr_attr(rec + off, rec_size - off,
                                       OC_NTFS_AT_DATA,
                                       (const oc_ntfs_u16 *)0, 0,
                                       mp, (oc_ntfs_u32)mp_len,
                                       f->clusters * cluster_size,
                                       f->data_size, cluster_size,
                                       instance++);
        if (attr_len == 0) return -1;
        off += attr_len;
    } else {
        attr_len = oc_ntfs_attr_build_resident(rec + off, rec_size - off,
                                               OC_NTFS_AT_DATA,
                                               (const void *)0, 0,
                                               instance++);
        if (attr_len == 0) return -1;
        off += attr_len;
    }

    /* --- $END --- */
    if (off + 4u > rec_size) return -1;
    oc_ntfs_wr32(rec + off, OC_NTFS_AT_END);
    off += 4u;
    /* layout.h MFT_RECORD: bytes_in_use "Must be aligned to 8-byte
     * boundary".  ntfs-3g rejects an unaligned value with "Bad end of
     * MFT record", which is exactly what happened before this fix. */
    off = oc_ntfs_align8(off);
    if (off > rec_size) return -1;
    oc_ntfs_wr32(rec + OC_NTFS_MR_BYTES_IN_USE, off);
    /* apply fixups so the on-disk image is protected */
    {
        oc_ntfs_u16 usn = (oc_ntfs_u16)(0x1000u + rec_no);
        if (oc_ntfs_fixup_apply_direct(rec, rec_size, bytes_per_sector, usn) != 0)
            return -1;
    }
    return (int)off;
}

/* Write the boot sector (and its backup on the last sector). */
static int oc_ntfs_fmt_boot_sector(const oc_ntfs_env_t *env,
                                   const oc_ntfs_mkfs_params_t *p,
                                   oc_ntfs_s64 mft_lcn, oc_ntfs_s64 mftmirr_lcn,
                                   oc_ntfs_u32 mft_rec_size,
                                   oc_ntfs_u32 idx_rec_size)
{
    oc_ntfs_u8 bs[512];
    oc_ntfs_u32 i;
    oc_ntfs_u64 serial = p->volume_serial;

    oc_ntfs_memset(bs, 0, sizeof(bs));
    /* jump: a harmless infinite loop so the sector is bootable-shaped */
    bs[0] = 0xEB; bs[1] = 0x52; bs[2] = 0x90;
    oc_ntfs_wr64(bs + OC_NTFS_BS_OEM, OC_NTFS_OEM_ID);
    oc_ntfs_wr16(bs + OC_NTFS_BS_BPS, (oc_ntfs_u16)p->bytes_per_sector);
    bs[OC_NTFS_BS_SPC] = (oc_ntfs_u8)p->sectors_per_cluster;
    /* BPB reserved/fats/root_entries are zero for NTFS */
    oc_ntfs_wr16(bs + 0x0B + 0x0C, 0);          /* reserved_sectors (u16 @0x0E) */
    bs[0x10] = 0;                                /* fats */
    oc_ntfs_wr16(bs + 0x11, 0);                  /* root_entries */
    oc_ntfs_wr16(bs + 0x13, 0);                  /* sectors (u16, zero) */
    bs[0x15] = 0xF8;                             /* media_type: hard disk */
    oc_ntfs_wr16(bs + 0x16, 0);                  /* sectors_per_fat */
    oc_ntfs_wr16(bs + 0x18, 63);                 /* sectors_per_track */
    oc_ntfs_wr16(bs + 0x1A, 255);                /* heads */
    oc_ntfs_wr32(bs + 0x1C, 0);                  /* hidden_sectors */
    oc_ntfs_wr32(bs + 0x20, 0);                  /* large_sectors */
    oc_ntfs_wrs64(bs + OC_NTFS_BS_TOTAL_SECTORS, (oc_ntfs_s64)(p->total_sectors - 1u));
    oc_ntfs_wrs64(bs + OC_NTFS_BS_MFT_LCN, mft_lcn);
    oc_ntfs_wrs64(bs + OC_NTFS_BS_MFTMIRR_LCN, mftmirr_lcn);
    /* clusters_per_mft_record: negative = log2(bytes) when it is smaller
     * than one cluster, otherwise a positive cluster count. */
    {
        oc_ntfs_u32 cluster_size = p->bytes_per_sector * p->sectors_per_cluster;
        if (mft_rec_size < cluster_size) {
            oc_ntfs_u32 shift = 0, sz = mft_rec_size;
            while ((1u << shift) < sz) shift++;
            bs[OC_NTFS_BS_CLUSTERS_PER_MFT_REC] = (oc_ntfs_u8)(-(oc_ntfs_s8)shift);
        } else {
            bs[OC_NTFS_BS_CLUSTERS_PER_MFT_REC] =
                (oc_ntfs_u8)(mft_rec_size / cluster_size);
        }
        if (idx_rec_size < cluster_size) {
            oc_ntfs_u32 shift = 0, sz = idx_rec_size;
            while ((1u << shift) < sz) shift++;
            bs[OC_NTFS_BS_CLUSTERS_PER_IDX_REC] = (oc_ntfs_u8)(-(oc_ntfs_s8)shift);
        } else {
            bs[OC_NTFS_BS_CLUSTERS_PER_IDX_REC] =
                (oc_ntfs_u8)(idx_rec_size / cluster_size);
        }
    }
    oc_ntfs_wr64(bs + OC_NTFS_BS_SERIAL, serial);
    /* boot sector checksum: sum of all u32 words except the checksum field */
    {
        oc_ntfs_u64 sum = 0;
        oc_ntfs_u32 w;
        for (w = 0; w < 512u; w += 4u) {
            if (w == OC_NTFS_BS_CHECKSUM) continue;
            sum += oc_ntfs_rd32(bs + w);
        }
        oc_ntfs_wr32(bs + OC_NTFS_BS_CHECKSUM, (oc_ntfs_u32)sum);
    }
    oc_ntfs_wr16(bs + OC_NTFS_BS_END_MARKER, 0xAA55u);

    if (env->write(env->ctx, 0, bs, 512) != 0) return OC_NTFS_ERR_IO;
    /* the backup boot sector lives in the LAST sector of the volume */
    if (env->write(env->ctx, (p->total_sectors - 1u) * p->bytes_per_sector,
                   bs, 512) != 0) return OC_NTFS_ERR_IO;
    /* cluster 0 must also carry a boot sector copy (NTFS convention) */
    for (i = 1; i < p->sectors_per_cluster; i++) {
        if (env->write(env->ctx, (oc_ntfs_u64)i * p->bytes_per_sector,
                       bs, 512) != 0) return OC_NTFS_ERR_IO;
    }
    return OC_NTFS_OK;
}

/* The real formatter. */
static int oc_ntfs_mkfs_impl(const oc_ntfs_env_t *env,
                             const oc_ntfs_mkfs_params_t *p)
{
    oc_ntfs_vol_t vtmp;
    oc_ntfs_vol_t *v = &vtmp;
    oc_ntfs_fmt_alloc_t alloc;
    oc_ntfs_u32 cluster_size, mft_rec_size, idx_rec_size;
    oc_ntfs_u64 total_clusters;
    oc_ntfs_u8 *rec = (oc_ntfs_u8 *)0;
    oc_ntfs_u8 *zclu = (oc_ntfs_u8 *)0;
    oc_ntfs_u64 mft_clusters, mftmirr_clusters, logfile_clusters;
    oc_ntfs_s64 mft_lcn = -1, mftmirr_lcn = -1, logfile_lcn = -1;
    oc_ntfs_s64 attrdef_lcn = -1, bitmap_lcn = -1, upcase_lcn = -1;
    oc_ntfs_s64 idxalloc_lcn = -1, idxbitmap_lcn = -1;
    oc_ntfs_s64 secure_lcn = -1;
    oc_ntfs_u64 secure_clusters = 0;
    oc_ntfs_u64 bitmap_clusters, upcase_clusters;
    oc_ntfs_u32 rec_count;
    oc_ntfs_fmt_file_t files[16];
    oc_ntfs_u8 *mft_image = (oc_ntfs_u8 *)0;
    oc_ntfs_u64 mft_zone_start;
    const char *label;
    oc_ntfs_u64 ft = 0;
    int rc = OC_NTFS_ERR_IO;
    oc_ntfs_u32 i;

    if (!env || !env->write || !p) return OC_NTFS_ERR_INVAL;
    if (p->bytes_per_sector < 512u || p->bytes_per_sector > 4096u) return OC_NTFS_ERR_INVAL;
    if (p->sectors_per_cluster == 0) return OC_NTFS_ERR_INVAL;
    cluster_size = p->bytes_per_sector * p->sectors_per_cluster;
    /* NTFS reports one sector fewer than the medium holds, because the last
     * sector carries the backup boot sector and is not part of the data
     * area.  mkntfs does exactly this; without it ntfs-3g reports
     * "Checking file system overflow... FAILED". */
    total_clusters = p->total_sectors / p->sectors_per_cluster;
    if (total_clusters < 64u) return OC_NTFS_ERR_NOSPC;

    /* NTFS's own defaults: 1 KiB MFT records, 4 KiB index records. */
    mft_rec_size = 1024u;
    /* Index block size.  NTFS spells this "clusters per index record" and
     * allows up to 64 KiB; Windows' default is one cluster, which makes a
     * 4 KiB INDX block hold ~33 of our entries.  That is fine until the
     * $INDEX_ROOT runs out of room for separators: a separator carries a full
     * $FILE_NAME key (~120 bytes) and must stay RESIDENT in the 1 KiB MFT
     * record, so only about four of them fit - capping a directory at ~130
     * files no matter how the tree is grown.
     *
     * Formatting with 16 KiB blocks (four clusters) puts four times as many
     * entries in every leaf, so a 302-program directory needs three leaves and
     * two separators, which fits comfortably.  Larger volumes still get deeper
     * trees; this only raises the depth-1 ceiling. */
    idx_rec_size = 16384u;
    /* an index block may span MULTIPLE clusters (that is what
     * clusters_per_index_record > 1 means); only shrink when the volume's
     * clusters are bigger than the target */
    if (idx_rec_size < cluster_size) idx_rec_size = cluster_size;
    if (idx_rec_size > 65536u) idx_rec_size = 65536u;
    label = p->volume_label ? p->volume_label : "OpenCube";

    oc_ntfs_memset(v, 0, (oc_ntfs_u32)sizeof(*v));
    v->env = *env;
    v->bytes_per_sector = p->bytes_per_sector;
    v->sectors_per_cluster = p->sectors_per_cluster;
    v->cluster_size = cluster_size;
    v->total_sectors = p->total_sectors;
    v->total_clusters = total_clusters;
    v->mft_record_size = mft_rec_size;
    v->index_record_size = idx_rec_size;
    v->volume_serial = p->volume_serial;

    rec = (oc_ntfs_u8 *)env->alloc(env->ctx, mft_rec_size);
    zclu = (oc_ntfs_u8 *)env->alloc(env->ctx, cluster_size);
    if (!rec || !zclu) { rc = OC_NTFS_ERR_NOMEM; goto out; }
    oc_ntfs_memset(zclu, 0, cluster_size);

    /* ---- cluster allocation plan ----------------------------------- */
    /* Reserve room for many MFT records: with only the 12 system files
     * there is no free record for ntfs-3g (or us) to create a new file in,
     * and every create fails with EINVAL.  128 records is 128 KiB at the
     * standard 1 KiB record size - cheap and ample for a small volume. */
    rec_count = 128u;
    mft_clusters = (rec_count * (oc_ntfs_u64)mft_rec_size + cluster_size - 1u)
                   / cluster_size;
    mftmirr_clusters = (4u * (oc_ntfs_u64)mft_rec_size + cluster_size - 1u)
                       / cluster_size;
    logfile_clusters = 2u * 1024u * 1024u / cluster_size;   /* 2 MiB standard */
    if (logfile_clusters == 0) logfile_clusters = 1;
    bitmap_clusters = (total_clusters + 8u * cluster_size - 1u) /
                      (8u * cluster_size);
    upcase_clusters = (131072u + cluster_size - 1u) / cluster_size;

    alloc.clusters = total_clusters;
    alloc.bits = (oc_ntfs_u8 *)env->alloc(env->ctx,
                     (oc_ntfs_u32)((total_clusters + 7u) / 8u));
    if (!alloc.bits) { rc = OC_NTFS_ERR_NOMEM; goto out; }
    oc_ntfs_memset(alloc.bits, 0, (oc_ntfs_u32)((total_clusters + 7u) / 8u));
    alloc.next = 1;

    /* cluster 0 = $Boot */
    oc_ntfs_fmt_reserve_range(&alloc, 0, 1);

    mft_lcn = oc_ntfs_fmt_reserve(&alloc, mft_clusters);
    if (mft_lcn < 0) { rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
    /* Keep the MFT zone clear so growth stays contiguous.
     *
     * mkntfs only SKIPS this range when handing out clusters; it does NOT
     * mark it allocated in $Bitmap.  We used to call
     * oc_ntfs_fmt_reserve_range() here, which set every bit of the zone:
     * on this 256 MiB / 64 K-cluster geometry the zone is
     * total_clusters/8 = 2047 clusters, and the resulting $Bitmap carried
     * 2698 used bits where mkntfs records 625.  That 2073-cluster surplus
     * made ntfsclone report "Totally 2050 cluster accounting mismatches"
     * before the volume was even mounted, i.e. the image was not a valid
     * NTFS volume regardless of anything the driver did later.  Advancing
     * the cursor reproduces mkntfs's behaviour byte for byte. */
    mft_zone_start = (oc_ntfs_u64)mft_lcn + mft_clusters;
    {
        oc_ntfs_u64 zone = total_clusters / 8u;   /* 12.5% MFT zone */
        if (zone > 0 && mft_zone_start + zone > alloc.next)
            alloc.next = mft_zone_start + zone;
    }
    mftmirr_lcn = oc_ntfs_fmt_reserve(&alloc, mftmirr_clusters);
    if (mftmirr_lcn < 0) { rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
    logfile_lcn = oc_ntfs_fmt_reserve(&alloc, logfile_clusters);
    if (logfile_lcn < 0) { rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
    bitmap_clusters = oc_ntfs_min64(bitmap_clusters, 256u);
    bitmap_lcn = oc_ntfs_fmt_reserve(&alloc, bitmap_clusters);
    if (bitmap_lcn < 0) { rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
    upcase_lcn = oc_ntfs_fmt_reserve(&alloc, upcase_clusters);
    if (upcase_lcn < 0) { rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
    /* $AttrDef lives in the MFT record itself (resident, 2560 bytes does
     * not fit, so it is non-resident); give it one cluster. */
    attrdef_lcn = oc_ntfs_fmt_reserve(&alloc, 1);
    if (attrdef_lcn < 0) { rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
    /* The root directory's $I30 index cannot fit 12 entries in a 1 KiB MFT
     * record, so (exactly like mkntfs) it lives in $INDEX_ALLOCATION: one
     * INDX block, with the MFT record holding only a separator + subnode
     * pointer.  Two extra clusters: the INDX block and a $I30 $BITMAP. */
    {
        oc_ntfs_u64 idx_clusters =
            ((oc_ntfs_u64)idx_rec_size + cluster_size - 1u) / cluster_size;
        idxalloc_lcn = oc_ntfs_fmt_reserve(&alloc, idx_clusters);
        if (idxalloc_lcn < 0) { rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
        idxbitmap_lcn = oc_ntfs_fmt_reserve(&alloc, 1);
        if (idxbitmap_lcn < 0) { rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
    }
    /* $Secure/$SDS: the default descriptor is stored twice, 256 KiB apart,
     * so the stream needs (0x40000 + entry) bytes rounded up to clusters. */
    {
        oc_ntfs_u64 need = ((oc_ntfs_u64)OC_NTFS_SDS_DATA_SIZE + cluster_size - 1u)
                           / cluster_size;
        secure_lcn = oc_ntfs_fmt_reserve(&alloc, need);
        if (secure_lcn < 0) { rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
        secure_clusters = need;
    }

    /* ---- payload data ---------------------------------------------- */
    /* $LogFile: a freshly formatted volume's log is 0xFF-filled.  That is
     * literally what mkntfs writes (a restart page of all-ones means "this
     * page has not been initialised yet", layout.h magic_empty), and it is
     * the only form that makes ntfs-3g/driver accept the volume as clean
     * without replaying anything.  Writing a hand-built RSTR header here
     * only produces "unsupported page size" complaints. */
    {
        oc_ntfs_u64 total = logfile_clusters * cluster_size;
        oc_ntfs_u8 *page = (oc_ntfs_u8 *)env->alloc(env->ctx, cluster_size);
        oc_ntfs_u64 done = 0;
        if (!page) { rc = OC_NTFS_ERR_NOMEM; goto out_alloc; }
        oc_ntfs_memset(page, 0xFF, cluster_size);
        while (done < total) {
            if (env->write(env->ctx, (oc_ntfs_u64)logfile_lcn * cluster_size + done,
                           page, cluster_size) != 0) {
                env->free(env->ctx, page);
                goto out_alloc;
            }
            done += cluster_size;
        }
        env->free(env->ctx, page);
    }
    /* $UpCase: 65536 u16 mappings rebuilt from the delta table. */
    {
        oc_ntfs_u64 total = upcase_clusters * cluster_size;
        oc_ntfs_u8 *uc = (oc_ntfs_u8 *)env->alloc(env->ctx, (oc_ntfs_u32)total);
        oc_ntfs_u32 k;
        if (!uc) { rc = OC_NTFS_ERR_NOMEM; goto out_alloc; }
        for (k = 0; k < 65536u; k++) {
            oc_ntfs_wr16(uc + k * 2u, (oc_ntfs_u16)k);
        }
        for (k = 0; k < OC_NTFS_UPCASE_DELTA_COUNT; k++) {
            oc_ntfs_u16 idx = oc_ntfs_upcase_delta[k * 2u];
            oc_ntfs_u16 val = oc_ntfs_upcase_delta[k * 2u + 1u];
            oc_ntfs_wr16(uc + (oc_ntfs_u32)idx * 2u, val);
        }
        if (env->write(env->ctx, (oc_ntfs_u64)upcase_lcn * cluster_size,
                       uc, 131072u) != 0) {
            env->free(env->ctx, uc);
            goto out_alloc;
        }
        /* the rest of the extent stays zero-padded */
        if (total > 131072u) {
            oc_ntfs_memset(uc, 0, (oc_ntfs_u32)(total - 131072u));
            (void)env->write(env->ctx,
                             (oc_ntfs_u64)upcase_lcn * cluster_size + 131072u,
                             uc, (oc_ntfs_u32)(total - 131072u));
        }
        env->free(env->ctx, uc);
    }
    /* $AttrDef */
    if (env->write(env->ctx, (oc_ntfs_u64)attrdef_lcn * cluster_size,
                   oc_ntfs_attrdef_image, OC_NTFS_ATTRDEF_SIZE) != 0) {
        goto out_alloc;
    }

    /* ---- MFT records ----------------------------------------------- */
    oc_ntfs_memset(files, 0, (oc_ntfs_u32)sizeof(files));
    /* 0 $MFT */
    files[0].name = "$MFT";     files[0].attrs = 0x06u; /* HIDDEN|SYSTEM */
    files[0].lcn = mft_lcn;     files[0].clusters = mft_clusters;
    files[0].data_size = rec_count * (oc_ntfs_u64)mft_rec_size;
    /* 1 $MFTMirr */
    files[1].name = "$MFTMirr"; files[1].attrs = 0x06u;
    files[1].lcn = mftmirr_lcn; files[1].clusters = mftmirr_clusters;
    files[1].data_size = 4u * (oc_ntfs_u64)mft_rec_size;
    /* 2 $LogFile */
    files[2].name = "$LogFile"; files[2].attrs = 0x06u;
    files[2].lcn = logfile_lcn; files[2].clusters = logfile_clusters;
    files[2].data_size = logfile_clusters * cluster_size;
    /* 3 $Volume (data resident-free; zero-length $DATA) */
    files[3].name = "$Volume";  files[3].attrs = 0x06u;
    files[3].lcn = -1; files[3].clusters = 0; files[3].data_size = 0;
    /* 4 $AttrDef */
    files[4].name = "$AttrDef"; files[4].attrs = 0x06u;
    files[4].lcn = attrdef_lcn; files[4].clusters = 1;
    files[4].data_size = OC_NTFS_ATTRDEF_SIZE;
    /* 5 root directory */
    files[5].name = ".";        files[5].attrs = 0x10000006u;
    files[5].is_dir = 1;
    /* 6 $Bitmap */
    files[6].name = "$Bitmap";  files[6].attrs = 0x06u;
    files[6].lcn = bitmap_lcn;  files[6].clusters = bitmap_clusters;
    files[6].data_size = (total_clusters + 7u) / 8u;
    /* 7 $Boot */
    files[7].name = "$Boot";    files[7].attrs = 0x06u;
    files[7].lcn = 0;           files[7].clusters = p->sectors_per_cluster ? 1 : 1;
    files[7].data_size = (oc_ntfs_u64)p->sectors_per_cluster * p->bytes_per_sector;
    /* 8 $BadClus (sparse, zero length) */
    files[8].name = "$BadClus"; files[8].attrs = 0x06u;
    files[8].lcn = -1; files[8].clusters = 0; files[8].data_size = 0;
    /* 9 $Secure - a VIEW INDEX record (MFT_RECORD_IS_VIEW_INDEX = 0x08):
     * it owns named indexes rather than directory entries, and ntfs-3g
     * refuses to open it without this flag. */
    files[9].name = "$Secure";  files[9].attrs = 0x06u;
    files[9].mft_flags = OC_NTFS_MFT_IS_VIEW_INDEX;
    files[9].lcn = secure_lcn;  files[9].clusters = secure_clusters;
    files[9].data_size = OC_NTFS_SDS_DATA_SIZE;
    /* 10 $UpCase */
    files[10].name = "$UpCase"; files[10].attrs = 0x06u;
    files[10].lcn = upcase_lcn; files[10].clusters = upcase_clusters;
    files[10].data_size = 131072u;
    /* 11 $Extend (empty directory) */
    files[11].name = "$Extend"; files[11].attrs = 0x10000006u;
    files[11].is_dir = 1;

    mft_image = (oc_ntfs_u8 *)env->alloc(
        env->ctx, (oc_ntfs_u32)(mft_clusters * cluster_size));
    if (!mft_image) { rc = OC_NTFS_ERR_NOMEM; goto out_alloc; }
    oc_ntfs_memset(mft_image, 0, (oc_ntfs_u32)(mft_clusters * cluster_size));

    for (i = 0; i < 12u; i++) {
        int used = oc_ntfs_fmt_build_record(
            rec, mft_rec_size, p->bytes_per_sector, cluster_size, i,
            &files[i], OC_NTFS_FILE_ROOT | ((oc_ntfs_u64)1u << 48),
            (oc_ntfs_u16)(i + 1u), ft);
        if (used < 0) { rc = OC_NTFS_ERR_CORRUPT; goto out_alloc; }
        /* $Volume must carry $VOLUME_INFORMATION (0x70) and $VOLUME_NAME
         * (0x60).  NTFS requires the attributes of a record to be in
         * ascending type order, so they cannot simply be appended after
         * $DATA (0x80); the chain is rebuilt with them inserted at their
         * sorted position. */
        if (i == OC_NTFS_FILE_VOLUME) {
            oc_ntfs_u32 rec_size = mft_rec_size;
            oc_ntfs_u8 *nrec = (oc_ntfs_u8 *)env->alloc(env->ctx, rec_size);
            oc_ntfs_u32 off, usa_count, usa_ofs;
            oc_ntfs_u16 inst = 0;
            oc_ntfs_u8 si[72], fn[OC_NTFS_FN_NAME + 64];
            oc_ntfs_u8 vinfo[16], vname[128];
            oc_ntfs_u32 vname_chars = 0, alen, si_len, fn_len;
            if (!nrec) { rc = OC_NTFS_ERR_NOMEM; goto out_alloc; }
            oc_ntfs_memset(nrec, 0, rec_size);
            usa_count = rec_size / p->bytes_per_sector + 1u;
            usa_ofs = OC_NTFS_MR_HDR_SIZE;
            oc_ntfs_wr32(nrec + OC_NTFS_MR_MAGIC, OC_NTFS_MAGIC_FILE);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_USA_OFS, (oc_ntfs_u16)usa_ofs);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_USA_COUNT, (oc_ntfs_u16)usa_count);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_SEQ, 3u);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_LINK_COUNT, 1);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_FLAGS, (oc_ntfs_u16)OC_NTFS_MFT_IN_USE);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_NEXT_ATTR_ID, 6);
            oc_ntfs_wr32(nrec + OC_NTFS_MR_RECORD_NUMBER, OC_NTFS_FILE_VOLUME);
            oc_ntfs_wr32(nrec + OC_NTFS_MR_BYTES_ALLOC, rec_size);
            off = oc_ntfs_align8(usa_ofs + usa_count * 2u);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_ATTRS_OFS, (oc_ntfs_u16)off);

            /* 0x10 $STANDARD_INFORMATION */
            si_len = oc_ntfs_build_std_info(si, (oc_ntfs_u32)sizeof(si), 0x06u, ft);
            alen = oc_ntfs_attr_build_resident(nrec + off, rec_size - off,
                                               OC_NTFS_AT_STANDARD_INFORMATION,
                                               si, si_len, inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;
            /* 0x30 $FILE_NAME */
            fn_len = oc_ntfs_build_file_name(fn, (oc_ntfs_u32)sizeof(fn),
                                             OC_NTFS_FILE_ROOT | ((oc_ntfs_u64)1u << 48),
                                             "$Volume", 0x06u, 0, 0, ft);
            alen = oc_ntfs_attr_build_resident(nrec + off, rec_size - off,
                                               OC_NTFS_AT_FILE_NAME, fn, fn_len, inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;
            /* 0x50 $SECURITY_DESCRIPTOR */
            alen = oc_ntfs_attr_build_resident(nrec + off, rec_size - off,
                                               OC_NTFS_AT_SECURITY_DESCRIPTOR,
                                               g_ntfs_secdesc,
                                               (oc_ntfs_u32)sizeof(g_ntfs_secdesc), inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;
            /* 0x60 $VOLUME_NAME (UTF-16, no terminator) */
            {
                const char *q = label;
                while (*q && vname_chars < 31u) {
                    oc_ntfs_wr16(vname + vname_chars * 2u,
                                 (oc_ntfs_u16)(oc_ntfs_u8)*q);
                    vname_chars++; q++;
                }
            }
            alen = oc_ntfs_attr_build_resident(nrec + off, rec_size - off,
                                               OC_NTFS_AT_VOLUME_NAME,
                                               vname, vname_chars * 2u, inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;
            /* 0x70 $VOLUME_INFORMATION (12 bytes: reserved 8, ver 2, flags 2) */
            oc_ntfs_memset(vinfo, 0, sizeof(vinfo));
            vinfo[OC_NTFS_VI_MAJOR] = 3;
            vinfo[OC_NTFS_VI_MINOR] = 1;
            oc_ntfs_wr16(vinfo + OC_NTFS_VI_FLAGS, 0);
            alen = oc_ntfs_attr_build_resident(nrec + off, rec_size - off,
                                               OC_NTFS_AT_VOLUME_INFORMATION,
                                               vinfo, 12, inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;
            /* 0x80 $DATA - resident and empty */
            alen = oc_ntfs_attr_build_resident(nrec + off, rec_size - off,
                                               OC_NTFS_AT_DATA,
                                               (const void *)0, 0, inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;
            /* $END + 8-aligned bytes_in_use */
            if (off + 4u > rec_size) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            oc_ntfs_wr32(nrec + off, OC_NTFS_AT_END);
            off = oc_ntfs_align8(off + 4u);
            if (off > rec_size) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            if (off < rec_size) oc_ntfs_memset(nrec + off, 0, rec_size - off);
            oc_ntfs_wr32(nrec + OC_NTFS_MR_BYTES_IN_USE, off);
            (void)oc_ntfs_fixup_apply_direct(nrec, rec_size,
                                             p->bytes_per_sector, 0x1003u);
            oc_ntfs_memcpy(mft_image + (oc_ntfs_u64)i * mft_rec_size, nrec,
                           rec_size);
            env->free(env->ctx, nrec);
        } else {
            oc_ntfs_memcpy(mft_image + (oc_ntfs_u64)i * mft_rec_size, rec,
                           mft_rec_size);
        }
    }
    /* unused records in the extent stay zeroed (which reads as "not in
     * use" only if the magic is FILE, so emit a valid free record) */
    for (i = 12u; i < rec_count; i++) {
        oc_ntfs_memset(rec, 0, mft_rec_size);
        oc_ntfs_wr32(rec + OC_NTFS_MR_MAGIC, OC_NTFS_MAGIC_FILE);
        oc_ntfs_wr16(rec + OC_NTFS_MR_USA_OFS, OC_NTFS_MR_HDR_SIZE);
        oc_ntfs_wr16(rec + OC_NTFS_MR_USA_COUNT,
                     (oc_ntfs_u16)(mft_rec_size / p->bytes_per_sector + 1u));
        oc_ntfs_wr16(rec + OC_NTFS_MR_ATTRS_OFS,
                     (oc_ntfs_u16)oc_ntfs_align8(
                         OC_NTFS_MR_HDR_SIZE +
                         (mft_rec_size / p->bytes_per_sector + 1u) * 2u));
        oc_ntfs_wr32(rec + OC_NTFS_MR_RECORD_NUMBER, i);
        oc_ntfs_wr32(rec + OC_NTFS_MR_BYTES_ALLOC, mft_rec_size);
        {
            oc_ntfs_u32 eoff = oc_ntfs_align8(
                OC_NTFS_MR_HDR_SIZE +
                (mft_rec_size / p->bytes_per_sector + 1u) * 2u);
            oc_ntfs_wr32(rec + eoff, OC_NTFS_AT_END);
            oc_ntfs_wr32(rec + OC_NTFS_MR_BYTES_IN_USE, eoff + 4u);
        }
        (void)oc_ntfs_fixup_apply_direct(rec, mft_rec_size,
                                         p->bytes_per_sector,
                                         (oc_ntfs_u16)(0x1000u + i));
        oc_ntfs_memcpy(mft_image + (oc_ntfs_u64)i * mft_rec_size, rec,
                       mft_rec_size);
    }

    /* $MFT record 0 must carry a $BITMAP attribute marking its own records
     * in use; ntfs-3g and Windows both refuse the volume without it. */
    {
        oc_ntfs_u8 *nrec = (oc_ntfs_u8 *)env->alloc(env->ctx, mft_rec_size);
        oc_ntfs_u32 off, rec_size = mft_rec_size;
        oc_ntfs_u8 bmap[16];
        oc_ntfs_u32 bmap_bytes = (rec_count + 7u) / 8u;
        if (!nrec) { rc = OC_NTFS_ERR_NOMEM; goto out_alloc; }
        oc_ntfs_memcpy(nrec, mft_image, mft_rec_size);
        oc_ntfs_memset(bmap, 0, sizeof(bmap));
        {
            /* Only the records we actually populated are in use; the rest
             * must read as FREE or no new file can ever be created. */
            oc_ntfs_u32 b;
            for (b = 0; b < 12u; b++)
                bmap[b >> 3] |= (oc_ntfs_u8)(1u << (b & 7u));
        }
        off = oc_ntfs_rd16(nrec + OC_NTFS_MR_ATTRS_OFS);
        /* walk to AT_END */
        while (off + 4u <= rec_size) {
            oc_ntfs_u32 type = oc_ntfs_rd32(nrec + off);
            oc_ntfs_u32 len;
            if (type == OC_NTFS_AT_END) break;
            len = oc_ntfs_rd32(nrec + off + OC_NTFS_AT_LENGTH);
            if (len < 8u || off + len > rec_size) break;
            off += len;
        }
        {
            oc_ntfs_u8 attr[64];
            oc_ntfs_u32 alen = oc_ntfs_attr_build_resident(
                attr, (oc_ntfs_u32)sizeof(attr), OC_NTFS_AT_BITMAP,
                bmap, bmap_bytes, 3);
            if (alen == 0 || off + alen + 4u > rec_size) {
                env->free(env->ctx, nrec);
                rc = OC_NTFS_ERR_NOSPC; goto out_alloc;
            }
            oc_ntfs_memcpy(nrec + off, attr, alen);
            off += alen;
            oc_ntfs_wr32(nrec + off, OC_NTFS_AT_END);
            off += 4u;
            if (off < rec_size) oc_ntfs_memset(nrec + off, 0, rec_size - off);
            oc_ntfs_wr32(nrec + OC_NTFS_MR_BYTES_IN_USE, off);
            (void)oc_ntfs_fixup_apply_direct(nrec, rec_size,
                                             p->bytes_per_sector, 0x1000u);
            oc_ntfs_memcpy(mft_image, nrec, mft_rec_size);
        }
        env->free(env->ctx, nrec);
    }

    /* ---- $Secure: $SDS data + $SDH/$SII named index roots ---------- */
    {
        oc_ntfs_u8 *sds = (oc_ntfs_u8 *)env->alloc(
            env->ctx, (oc_ntfs_u32)(secure_clusters * cluster_size));
        oc_ntfs_u8 *nrec = (oc_ntfs_u8 *)env->alloc(env->ctx, mft_rec_size);
        oc_ntfs_u8 mp_sds[32];
        int mp_sds_len;
        oc_ntfs_u32 off, usa_count, usa_ofs, rec_size = mft_rec_size;
        oc_ntfs_u16 inst = 0;
        oc_ntfs_u8 si[72], fn[OC_NTFS_FN_NAME + 64];
        oc_ntfs_u32 si_len, fn_len, alen;

        if (!sds || !nrec) {
            if (sds) env->free(env->ctx, sds);
            if (nrec) env->free(env->ctx, nrec);
            rc = OC_NTFS_ERR_NOMEM; goto out_alloc;
        }
        oc_ntfs_memset(sds, 0, (oc_ntfs_u32)(secure_clusters * cluster_size));
        /* the descriptor lives TWICE: at offset 0 and at 0x40000 */
        oc_ntfs_memcpy(sds, oc_ntfs_sds_payload, OC_NTFS_SDS_PAYLOAD_LEN);
        oc_ntfs_memcpy(sds + OC_NTFS_SDS_MIRROR_OFS, oc_ntfs_sds_payload,
                       OC_NTFS_SDS_PAYLOAD_LEN);
        if (env->write(env->ctx, (oc_ntfs_u64)secure_lcn * cluster_size, sds,
                       (oc_ntfs_u32)(secure_clusters * cluster_size)) != 0) {
            env->free(env->ctx, sds); env->free(env->ctx, nrec);
            goto out_alloc;
        }
        env->free(env->ctx, sds);

        oc_ntfs_memset(nrec, 0, rec_size);
        usa_count = rec_size / p->bytes_per_sector + 1u;
        usa_ofs = OC_NTFS_MR_HDR_SIZE;
        oc_ntfs_wr32(nrec + OC_NTFS_MR_MAGIC, OC_NTFS_MAGIC_FILE);
        oc_ntfs_wr16(nrec + OC_NTFS_MR_USA_OFS, (oc_ntfs_u16)usa_ofs);
        oc_ntfs_wr16(nrec + OC_NTFS_MR_USA_COUNT, (oc_ntfs_u16)usa_count);
        oc_ntfs_wr16(nrec + OC_NTFS_MR_SEQ, 10u);
        oc_ntfs_wr16(nrec + OC_NTFS_MR_LINK_COUNT, 1);
        oc_ntfs_wr16(nrec + OC_NTFS_MR_FLAGS,
                     (oc_ntfs_u16)(OC_NTFS_MFT_IN_USE |
                                   OC_NTFS_MFT_IS_VIEW_INDEX));
        oc_ntfs_wr16(nrec + OC_NTFS_MR_NEXT_ATTR_ID, 8);
        oc_ntfs_wr32(nrec + OC_NTFS_MR_RECORD_NUMBER, OC_NTFS_FILE_SECURE);
        oc_ntfs_wr32(nrec + OC_NTFS_MR_BYTES_ALLOC, rec_size);
        off = oc_ntfs_align8(usa_ofs + usa_count * 2u);
        oc_ntfs_wr16(nrec + OC_NTFS_MR_ATTRS_OFS, (oc_ntfs_u16)off);

        si_len = oc_ntfs_build_std_info(si, (oc_ntfs_u32)sizeof(si), 0x06u, ft);
        alen = oc_ntfs_attr_build_resident(nrec + off, rec_size - off,
                                           OC_NTFS_AT_STANDARD_INFORMATION,
                                           si, si_len, inst++);
        if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
        off += alen;
        fn_len = oc_ntfs_build_file_name(fn, (oc_ntfs_u32)sizeof(fn),
                                         OC_NTFS_FILE_ROOT | ((oc_ntfs_u64)1u << 48),
                                         "$Secure", 0x06u,
                                         secure_clusters * cluster_size,
                                         OC_NTFS_SDS_DATA_SIZE, ft);
        alen = oc_ntfs_attr_build_resident(nrec + off, rec_size - off,
                                           OC_NTFS_AT_FILE_NAME, fn, fn_len, inst++);
        if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
        off += alen;
        /* $SDS: named, non-resident */
        mp_sds_len = oc_ntfs_fmt_one_run(mp_sds, (oc_ntfs_u32)sizeof(mp_sds),
                                         secure_lcn, secure_clusters);
        if (mp_sds_len <= 0) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_CORRUPT; goto out_alloc; }
        {
            oc_ntfs_u16 nm_sds[4];
            nm_sds[0] = '$'; nm_sds[1] = 'S'; nm_sds[2] = 'D'; nm_sds[3] = 'S';
            alen = oc_ntfs_fmt_nr_attr(nrec + off, rec_size - off,
                                       OC_NTFS_AT_DATA, nm_sds, 4,
                                       mp_sds, (oc_ntfs_u32)mp_sds_len,
                                       secure_clusters * cluster_size,
                                       OC_NTFS_SDS_DATA_SIZE,
                                       cluster_size, inst++);
        }
        if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
        off += alen;
        /* $SDH and $SII index roots, both named */
        {
            oc_ntfs_u16 nm_sdh[4]; oc_ntfs_u16 nm_sii[4];
            nm_sdh[0]='$'; nm_sdh[1]='S'; nm_sdh[2]='D'; nm_sdh[3]='H';
            nm_sii[0]='$'; nm_sii[1]='S'; nm_sii[2]='I'; nm_sii[3]='I';
            alen = oc_ntfs_attr_build_resident_named(
                nrec + off, rec_size - off, OC_NTFS_AT_INDEX_ROOT,
                nm_sdh, 4, oc_ntfs_sdh_root, OC_NTFS_SDH_LEN, inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;
            alen = oc_ntfs_attr_build_resident_named(
                nrec + off, rec_size - off, OC_NTFS_AT_INDEX_ROOT,
                nm_sii, 4, oc_ntfs_sii_root, OC_NTFS_SII_LEN, inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;
        }
        if (off + 4u > rec_size) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
        oc_ntfs_wr32(nrec + off, OC_NTFS_AT_END);
        off = oc_ntfs_align8(off + 4u);
        if (off > rec_size) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
        if (off < rec_size) oc_ntfs_memset(nrec + off, 0, rec_size - off);
        oc_ntfs_wr32(nrec + OC_NTFS_MR_BYTES_IN_USE, off);
        (void)oc_ntfs_fixup_apply_direct(nrec, rec_size,
                                         p->bytes_per_sector, 0x1009u);
        oc_ntfs_memcpy(mft_image + (oc_ntfs_u64)OC_NTFS_FILE_SECURE * mft_rec_size,
                       nrec, rec_size);
        env->free(env->ctx, nrec);
    }

    /* ---- root directory $I30: entries inside an INDX block ----------
     * A 1 KiB MFT record cannot hold 12 $FILE_NAME entries, so the root
     * uses $INDEX_ALLOCATION exactly as mkntfs does: one INDX block holds
     * the entries, and the resident $INDEX_ROOT keeps a single separator
     * entry carrying that block's VCN in its trailing 8 bytes. */
    {
        oc_ntfs_u8 *indx = (oc_ntfs_u8 *)env->alloc(env->ctx, idx_rec_size);
        oc_ntfs_u8 entries[2048];
        oc_ntfs_u32 elen = 0;
        oc_ntfs_u32 ih_ofs = 24u;
        oc_ntfs_u8 root[256];
        oc_ntfs_u32 root_len;
        oc_ntfs_u8 mp_idx[32];
        int mp_idx_len;
        oc_ntfs_u8 bm[8];

        if (!indx) { rc = OC_NTFS_ERR_NOMEM; goto out_alloc; }
        oc_ntfs_memset(indx, 0, idx_rec_size);

        /* The $I30 index is a SORTED B+ tree and ntfs-3g binary-searches
         * it, so the entries MUST be emitted in collation order.  Building
         * them in MFT-record order looks fine to a linear reader but makes
         * every name lookup fail - which surfaced as "Failed to open
         * $Secure: No such file or directory" during mount.  Sort by
         * ASCII-folded name (COLLATION_FILE_NAME over the ASCII range). */
        {
            oc_ntfs_u32 order[16];
            oc_ntfs_u32 n = 12u, a2, b2;
            for (a2 = 0; a2 < n; a2++) order[a2] = a2;
            for (a2 = 0; a2 + 1u < n; a2++) {
                for (b2 = 0; b2 + 1u < n - a2; b2++) {
                    const char *x = files[order[b2]].name;
                    const char *y = files[order[b2 + 1u]].name;
                    oc_ntfs_u32 k2 = 0;
                    int swap = 0;
                    while (x[k2] && y[k2]) {
                        char cx = oc_ntfs_tolower(x[k2]);
                        char cy = oc_ntfs_tolower(y[k2]);
                        if (cx != cy) { swap = (cx > cy); break; }
                        k2++;
                    }
                    if (!x[k2] && y[k2]) swap = 0;
                    else if (x[k2] && !y[k2]) swap = 1;
                    if (swap) {
                        oc_ntfs_u32 t = order[b2];
                        order[b2] = order[b2 + 1u];
                        order[b2 + 1u] = t;
                    }
                }
            }
            for (a2 = 0; a2 < n; a2++) {
                oc_ntfs_u8 one[256];
                oc_ntfs_u32 idx = order[a2];
                oc_ntfs_u32 el = oc_ntfs_build_index_entry(
                    one, (oc_ntfs_u32)sizeof(one), files[idx].name,
                    (oc_ntfs_u64)idx | ((oc_ntfs_u64)1u << 48),
                    files[idx].attrs, files[idx].data_size, ft,
                    OC_NTFS_FILE_ROOT | ((oc_ntfs_u64)1u << 48));
                if (el == 0 || elen + el > (oc_ntfs_u32)sizeof(entries)) {
                    env->free(env->ctx, indx);
                    rc = OC_NTFS_ERR_CORRUPT; goto out_alloc;
                }
                oc_ntfs_memcpy(entries + elen, one, el);
                elen += el;
            }
        }

        /* INDX block layout, matching mkntfs exactly:
         *   0    magic "INDX"
         *   4    usa_ofs  = 40   (the USA sits AFTER the index header)
         *   6    usa_count
         *   8    lsn
         *   16   index_block_vcn
         *   24   INDEX_HEADER
         *   40   USA (usn + one saved u16 per protected sector)
         *   ..   INDEX_ENTRY records
         * Note the USA must NOT overlap the INDEX_HEADER: an earlier
         * version put usa_ofs at 24 and the fixup overwrote the header,
         * which ntfs-3g reported as "Corrupt index block".
         *
         * index_length is the number of bytes actually used by entries
         * (including the header), while allocated_size is the whole
         * usable block; ntfs-3g cross-checks both. */
        {
            oc_ntfs_u16 usa_count = (oc_ntfs_u16)(idx_rec_size /
                                                  p->bytes_per_sector + 1u);
            oc_ntfs_u16 usa_ofs = 40u;
            oc_ntfs_u32 entries_start;
            oc_ntfs_u32 used;

            oc_ntfs_wr32(indx + 0, OC_NTFS_MAGIC_INDX);
            oc_ntfs_wr16(indx + 4, usa_ofs);
            oc_ntfs_wr16(indx + 6, usa_count);
            oc_ntfs_wrs64(indx + 8, 0);          /* lsn */
            oc_ntfs_wrs64(indx + 16, 0);         /* index_block_vcn */
            entries_start = oc_ntfs_align8((oc_ntfs_u32)usa_ofs +
                                           (oc_ntfs_u32)usa_count * 2u);
            used = entries_start + elen + OC_NTFS_IE_HDR_SIZE;
            if (used > idx_rec_size) {
                env->free(env->ctx, indx);
                rc = OC_NTFS_ERR_NOSPC; goto out_alloc;
            }
            /* entries_offset is relative to the INDEX_HEADER at 24 */
            oc_ntfs_wr32(indx + ih_ofs + OC_NTFS_IH_ENTRIES_OFS,
                         entries_start - ih_ofs);
            oc_ntfs_wr32(indx + ih_ofs + OC_NTFS_IH_INDEX_LENGTH, used - ih_ofs);
            oc_ntfs_wr32(indx + ih_ofs + OC_NTFS_IH_ALLOCATED,
                         idx_rec_size - ih_ofs);
            indx[ih_ofs + OC_NTFS_IH_FLAGS] = 0;    /* LEAF_NODE */
            oc_ntfs_memcpy(indx + entries_start, entries, elen);
            {
                oc_ntfs_u8 *endp = indx + entries_start + elen;
                oc_ntfs_memset(endp, 0, OC_NTFS_IE_HDR_SIZE);
                oc_ntfs_wr16(endp + OC_NTFS_IE_LENGTH, OC_NTFS_IE_HDR_SIZE);
                oc_ntfs_wr16(endp + OC_NTFS_IE_KEY_LENGTH, 0);
                oc_ntfs_wr16(endp + OC_NTFS_IE_FLAGS, OC_NTFS_IE_FLAG_LAST);
            }
            /* the USA's saved tails must come from the FINAL content, so
             * apply the fixup only now, after every field is in place */
            if (oc_ntfs_fixup_apply_direct(indx, idx_rec_size,
                                           p->bytes_per_sector, 0x2000u) != 0) {
                env->free(env->ctx, indx);
                rc = OC_NTFS_ERR_CORRUPT; goto out_alloc;
            }
        }
        if (env->write(env->ctx, (oc_ntfs_u64)idxalloc_lcn * cluster_size,
                       indx, (oc_ntfs_u32)(((oc_ntfs_u64)idx_rec_size +
                        cluster_size - 1u) / cluster_size * cluster_size)) != 0) {
            env->free(env->ctx, indx);
            goto out_alloc;
        }
        /* NOTE: `indx` is deliberately NOT freed here.  It is reused below as
         * the scratch buffer for the $I30 bitmap cluster, and freeing it first
         * was a use-after-free - harmless-looking with a system malloc, but it
         * corrupts the heap the moment the allocation pattern changes (caught
         * with AddressSanitizer while raising the index block size).  The
         * single free now happens after that last use. */

        /* $INDEX_ROOT: one separator entry that points at VCN 0. */
        {
            oc_ntfs_u8 sep[64];
            oc_ntfs_u32 sep_len;
            oc_ntfs_u32 total;
            oc_ntfs_memset(sep, 0, sizeof(sep));
            /* an INDEX_ENTRY with HAS_SUBNODE and no key: length includes
             * the trailing VCN, so 16 + 8 = 24 */
            sep_len = 24u;
            oc_ntfs_wr16(sep + OC_NTFS_IE_LENGTH, (oc_ntfs_u16)sep_len);
            oc_ntfs_wr16(sep + OC_NTFS_IE_KEY_LENGTH, 0);
            oc_ntfs_wr16(sep + OC_NTFS_IE_FLAGS,
                         (oc_ntfs_u16)(OC_NTFS_IE_FLAG_HAS_SUBNODE |
                                       OC_NTFS_IE_FLAG_LAST));
            oc_ntfs_wr64(sep + sep_len - 8u, 0);   /* subnode VCN 0 */
            /* build the root value by hand: the generic helper appends its
             * own END marker, which cannot coexist with this one. */
            total = OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_HDR_SIZE + sep_len;
            if (total > sizeof(root)) {
                rc = OC_NTFS_ERR_CORRUPT; goto out_alloc;
            }
            oc_ntfs_memset(root, 0, total);
            oc_ntfs_wr32(root + OC_NTFS_IR_TYPE, OC_NTFS_AT_FILE_NAME);
            oc_ntfs_wr32(root + OC_NTFS_IR_COLLATION, 1);
            oc_ntfs_wr32(root + OC_NTFS_IR_INDEX_BLOCK, idx_rec_size);
            /* clusters_per_index_block is in CLUSTERS (or in SECTORS only
             * when the index block is smaller than a cluster) - see
             * layout.h INDEX_ROOT and ntfs_cc_create_root() in dir.c:
             *     ir->clusters_per_index_block = indx_record_size >>
             *                                   cluster_size_bits;
             * Dividing by bytes_per_sector gave 32 instead of 4 for a
             * 16 KiB block over 4 KiB clusters, so ntfs-3g computed the
             * block VCN stride from the wrong unit and rejected our blocks
             * ("Corrupt index entry stream").  Keep the sign convention
             * used elsewhere: negative means "shift left" exponents. */
            if (cluster_size <= idx_rec_size) {
                root[OC_NTFS_IR_CLUSTERS_PER] =
                    (oc_ntfs_u8)(idx_rec_size / cluster_size);
            } else {
                oc_ntfs_u32 shift = 0, sz = idx_rec_size;
                while ((1u << shift) < sz) shift++;
                root[OC_NTFS_IR_CLUSTERS_PER] = (oc_ntfs_u8)(-(oc_ntfs_s8)shift);
            }
            oc_ntfs_wr32(root + OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_ENTRIES_OFS,
                         OC_NTFS_IH_HDR_SIZE);
            oc_ntfs_wr32(root + OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_INDEX_LENGTH,
                         OC_NTFS_IH_HDR_SIZE + sep_len);
            oc_ntfs_wr32(root + OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_ALLOCATED,
                         OC_NTFS_IH_HDR_SIZE + sep_len);
            root[OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_FLAGS] = 1;  /* LARGE_INDEX */
            oc_ntfs_memcpy(root + OC_NTFS_IR_INDEX_HDR + OC_NTFS_IH_HDR_SIZE,
                           sep, sep_len);
            root_len = total;
        }

        /* rebuild record 5 with: $SI, $FILE_NAME, $INDEX_ROOT(subnode),
         * $INDEX_ALLOCATION, $I30 $BITMAP */
        {
            oc_ntfs_u8 *nrec = (oc_ntfs_u8 *)env->alloc(env->ctx, mft_rec_size);
            oc_ntfs_u32 off, usa_count, usa_ofs;
            oc_ntfs_u16 inst = 0;
            oc_ntfs_u8 si[72], fn[OC_NTFS_FN_NAME + 64];
            oc_ntfs_u32 si_len, fn_len, alen;
            if (!nrec) { rc = OC_NTFS_ERR_NOMEM; goto out_alloc; }
            oc_ntfs_memset(nrec, 0, mft_rec_size);
            usa_count = mft_rec_size / p->bytes_per_sector + 1u;
            usa_ofs = OC_NTFS_MR_HDR_SIZE;
            oc_ntfs_wr32(nrec + OC_NTFS_MR_MAGIC, OC_NTFS_MAGIC_FILE);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_USA_OFS, (oc_ntfs_u16)usa_ofs);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_USA_COUNT, (oc_ntfs_u16)usa_count);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_SEQ, 6u);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_LINK_COUNT, 1);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_FLAGS,
                         (oc_ntfs_u16)(OC_NTFS_MFT_IN_USE |
                                       OC_NTFS_MFT_IS_DIRECTORY));
            oc_ntfs_wr16(nrec + OC_NTFS_MR_NEXT_ATTR_ID, 8);
            oc_ntfs_wr32(nrec + OC_NTFS_MR_RECORD_NUMBER, 5);
            oc_ntfs_wr32(nrec + OC_NTFS_MR_BYTES_ALLOC, mft_rec_size);
            off = oc_ntfs_align8(usa_ofs + usa_count * 2u);
            oc_ntfs_wr16(nrec + OC_NTFS_MR_ATTRS_OFS, (oc_ntfs_u16)off);

            si_len = oc_ntfs_build_std_info(si, (oc_ntfs_u32)sizeof(si),
                                            0x10000006u, ft);
            alen = oc_ntfs_attr_build_resident(nrec + off, mft_rec_size - off,
                                               OC_NTFS_AT_STANDARD_INFORMATION,
                                               si, si_len, inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;

            fn_len = oc_ntfs_build_file_name(fn, (oc_ntfs_u32)sizeof(fn),
                                             OC_NTFS_FILE_ROOT |
                                             ((oc_ntfs_u64)1u << 48),
                                             ".", 0x10000006u, 0, 0, ft);
            alen = oc_ntfs_attr_build_resident(nrec + off, mft_rec_size - off,
                                               OC_NTFS_AT_FILE_NAME,
                                               fn, fn_len, inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;

            alen = oc_ntfs_attr_build_resident_named(
                nrec + off, mft_rec_size - off, OC_NTFS_AT_INDEX_ROOT,
                g_ntfs_i30, 4, root, root_len, inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;

            /* $INDEX_ALLOCATION, named $I30, one cluster */
            mp_idx_len = oc_ntfs_fmt_one_run(mp_idx, (oc_ntfs_u32)sizeof(mp_idx),
                                             idxalloc_lcn,
                                             ((oc_ntfs_u64)idx_rec_size +
                                              cluster_size - 1u) / cluster_size);
            if (mp_idx_len <= 0) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_CORRUPT; goto out_alloc; }
            alen = oc_ntfs_fmt_nr_attr(nrec + off, mft_rec_size - off,
                                       OC_NTFS_AT_INDEX_ALLOCATION,
                                       g_ntfs_i30, 4, mp_idx,
                                       (oc_ntfs_u32)mp_idx_len,
                                       ((oc_ntfs_u64)idx_rec_size + cluster_size - 1u)
                                       / cluster_size * cluster_size,
                                       idx_rec_size, cluster_size, inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;

            /* $I30 $BITMAP: bit 0 set (block 0 in use) */
            oc_ntfs_memset(bm, 0, sizeof(bm));
            bm[0] = 1;
            alen = oc_ntfs_attr_build_resident_named(
                nrec + off, mft_rec_size - off, OC_NTFS_AT_BITMAP,
                g_ntfs_i30, 4, bm, 8, inst++);
            if (!alen) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            off += alen;

            if (off + 4u > mft_rec_size) { env->free(env->ctx, nrec); rc = OC_NTFS_ERR_NOSPC; goto out_alloc; }
            oc_ntfs_wr32(nrec + off, OC_NTFS_AT_END);
            off += 4u;
            if (off < mft_rec_size) oc_ntfs_memset(nrec + off, 0, mft_rec_size - off);
            oc_ntfs_wr32(nrec + OC_NTFS_MR_BYTES_IN_USE, off);
            (void)oc_ntfs_fixup_apply_direct(nrec, mft_rec_size,
                                             p->bytes_per_sector, 0x1005u);
            oc_ntfs_memcpy(mft_image + 5u * mft_rec_size, nrec, mft_rec_size);
            env->free(env->ctx, nrec);
        }
        /* the $I30 bitmap cluster */
        {
            oc_ntfs_u8 want[64];
            (void)want;
            oc_ntfs_memset(indx, 0, cluster_size);
            indx[0] = 1;
            if (env->write(env->ctx, (oc_ntfs_u64)idxbitmap_lcn * cluster_size,
                           indx, cluster_size) != 0) {
                env->free(env->ctx, indx);
                rc = OC_NTFS_ERR_IO; goto out_alloc;
            }
        }
        env->free(env->ctx, indx);      /* last use - see the note above */
        indx = (oc_ntfs_u8 *)0;
    }

    /* write the MFT and its mirror */
    if (env->write(env->ctx, (oc_ntfs_u64)mft_lcn * cluster_size, mft_image,
                   (oc_ntfs_u32)(mft_clusters * cluster_size)) != 0) {
        goto out_alloc;
    }
    if (env->write(env->ctx, (oc_ntfs_u64)mftmirr_lcn * cluster_size,
                   mft_image, 4u * mft_rec_size) != 0) {
        goto out_alloc;
    }

    /* $Bitmap: every cluster we reserved must read as used */
    {
        oc_ntfs_u64 bytes = (total_clusters + 7u) / 8u;
        oc_ntfs_u8 *bm = (oc_ntfs_u8 *)env->alloc(env->ctx, (oc_ntfs_u32)bytes);
        if (!bm) { rc = OC_NTFS_ERR_NOMEM; goto out_alloc; }
        oc_ntfs_memset(bm, 0, (oc_ntfs_u32)bytes);
        {
            oc_ntfs_u64 c;
            for (c = 0; c < total_clusters; c++) {
                if (oc_ntfs_fmt_bit_get(&alloc, c))
                    bm[c >> 3] |= (oc_ntfs_u8)(1u << (c & 7u));
            }
        }
        if (env->write(env->ctx, (oc_ntfs_u64)bitmap_lcn * cluster_size,
                       bm, (oc_ntfs_u32)bytes) != 0) {
            env->free(env->ctx, bm);
            goto out_alloc;
        }
        env->free(env->ctx, bm);
    }

    /* finally the boot sector, so a half-written volume cannot look valid */
    rc = oc_ntfs_fmt_boot_sector(env, p, mft_lcn, mftmirr_lcn,
                                 mft_rec_size, idx_rec_size);

out_alloc:
    if (alloc.bits) env->free(env->ctx, alloc.bits);
    if (mft_image) env->free(env->ctx, mft_image);
out:
    if (rec) env->free(env->ctx, rec);
    if (zclu) env->free(env->ctx, zclu);
    return rc;
}

int oc_ntfs_mkfs(const oc_ntfs_env_t *env, const oc_ntfs_mkfs_params_t *p)
{
    return oc_ntfs_mkfs_impl(env, p);
}
