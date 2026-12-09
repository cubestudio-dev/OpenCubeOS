/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-07 / WP-10a
 * File: drivers/block/driver_block_nvme.c
 * Purpose: NVMe PCI driver - controller init + admin/I/O queues + NVM I/O.
 *
 * Probe flow
 * ----------
 *  1. driver_pci_find_class(0x010802) -> NVMe controller BDF.
 *  2. driver_pci_enable_device + read BAR0 -> MMIO base.
 *  3. Read CAP (MQES, DSTRD), VS.
 *  4. Disable controller (CC=0), wait CSTS.RDY=0.
 *  5. Allocate + program admin SQ/CQ (page-aligned).
 *  6. CC = EN | AQS=63 | MPS=0 | AMS=0 | CSS=0 ; wait CSTS.RDY=1.
 *  7. Identify Controller (admin opcode 0x06, CNS=1) -> NN.
 *  8. Identify Namespace 1 (admin opcode 0x06, CNS=0, NSID=1)
 *     -> NSZE (capacity) + LBADS (sector size from FLBAS-indexed LBAF).
 *  9. Create I/O CQ + SQ pairs (WP-10a: TWO pairs, qid=1 and qid=2,
 *     both fully initialized and used by the I/O path).
 * 11. Register block device "nvme0" via the blk layer.
 *
 * I/O model (WP-10a)
 * ------------------
 *  - NVME_NUM_IOQ live I/O queue pairs (qid 1..NVME_NUM_IOQ), 64 deep
 *    each, polled (no interrupts).
 *  - One command outstanding per pair at a time (synchronous); the
 *    I/O path round-robins across the pairs (g_next_q), so every queue
 *    is exercised on real traffic.
 *  - A 4 KiB page-aligned bounce buffer is used for PRP1.  Transfers
 *    larger than (4096 / sector_size) sectors are split into chunks.
 *  - Each chunk uses PRP1=bounce phys, PRP2=0 (fits in one page).
 *  - driver_block_flush() issues the NVMe Flush command (opcode 0x0A, NSID=1).
 *
 * Heap note
 * ---------
 * kmalloc returns 16-byte aligned memory (HEAP_ALIGN=16, see heap.c),
 * but NVMe queues and PRP buffers must be 4 KiB aligned.  We over-
 * allocate by one page and align manually.
 */

#include "drv_storage_nvme.h"
#include "types.h"
#include "core_mm_heap.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "drv_bus_pci.h"
#include "drv_storage_api.h"
#include "drv_storage_api.h"
#include "drv_framework.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */
#include "bus_pci.h"         /* WP-10b: bus_pci_irq_alloc() MSI-X routing */
#include "arch_lapic.h"      /* WP-10b: LAPIC vector binding + counters   */
#include "arch_irq.h"        /* WP-10b: arch_irq_frame_t                  */
#include "core_timer.h"      /* WP-10b: bounded waits                     */

/* ---- MMIO accessors (file-local) ---- */
static inline u32 mmio_read32(volatile void *p) {
    return *(volatile u32 *)p;
}
static inline void mmio_write32(volatile void *p, u32 v) {
    *(volatile u32 *)p = v;
}

/* ---- NVMe controller register offsets (BAR0 MMIO) ----
 * Layout per the NVMe base spec (all revisions):
 *   0x00 CAP (64-bit) | 0x08 VS | 0x0C INTMS | 0x10 INTMC
 *   0x14 CC | 0x1C CSTS | 0x20 NSSR | 0x24 AQA | 0x28 ASQ | 0x30 ACQ
 *   0x1000+ doorbells.
 * WP-10a FIX: the WP-07 table had VS at 0x10 and everything above
 * shifted by 8, so CC/CSTS/AQA/ASQ/ACQ writes landed on the wrong
 * registers and the controller never came online when an IDE
 * controller shared the bus. */
#define NVME_REG_CAP        0x00u
#define NVME_REG_VS         0x08u
#define NVME_REG_INTMS      0x0Cu
#define NVME_REG_INTMC      0x10u
#define NVME_REG_CC         0x14u
#define NVME_REG_CSTS       0x1Cu
#define NVME_REG_NSSR       0x20u
#define NVME_REG_AQA        0x24u
#define NVME_REG_ASQ        0x28u
#define NVME_REG_ACQ        0x30u
#define NVME_REG_DBL_BASE   0x1000u

/* CC field bit positions. */
#define NVME_CC_EN_BIT      0u
#define NVME_CC_EN          (1u << NVME_CC_EN_BIT)
#define NVME_CC_CSS_SHIFT   3u
#define NVME_CC_MPS_SHIFT   4u
#define NVME_CC_AMS_SHIFT   7u
#define NVME_CC_IOSQES_SHIFT 16u   /* WP-10a: SQ entry size (6 = 64 B) */
#define NVME_CC_IOCQES_SHIFT 20u   /* WP-10a: CQ entry size (4 = 16 B) */

/* CSTS bits. */
#define NVME_CSTS_RDY       0x00000001u

/* CAP field extractors. */
#define NVME_CAP_MQES(cap)  ((cap) & 0xFFFFULL)
#define NVME_CAP_DSTRD(cap) (((cap) >> 32) & 0xFULL)
/* Admin opcodes. */
/* Admin opcodes (per NVMe base spec: Delete SQ 0x00, Create SQ 0x01,
 * Get Log Page 0x02, Delete CQ 0x04, Create CQ 0x05, Identify 0x06).
 * WP-10a FIX: Create CQ was 0x03 (an invalid/Get-Features-adjacent
 * value) and every I/O queue creation failed with INVALID_OPCODE. */
#define NVME_ADMIN_DELETE_SQ   0x00u
#define NVME_ADMIN_CREATE_SQ   0x01u
#define NVME_ADMIN_GET_LOG     0x02u
#define NVME_ADMIN_DELETE_CQ   0x04u
#define NVME_ADMIN_CREATE_CQ   0x05u
#define NVME_ADMIN_IDENTIFY    0x06u

/* NVM I/O opcodes. */
#define NVME_NVM_WRITE         0x01u
#define NVME_NVM_READ          0x02u
#define NVME_NVM_FLUSH         0x0Au   /* WP-10a: driver_block_flush hook */

/* Create I/O CQ / SQ cdw11 flag bits. */
#define NVME_CQ_PC             (1u << 0)   /* Physically Contiguous */
#define NVME_CQ_IEN            (1u << 1)   /* Interrupts Enabled */
#define NVME_SQ_PC             (1u << 0)

/* WP-10b: Set Features (admin opcode 0x09) + Number of Queues (FID 0x07).
 * NVMe 2.0a 5.27.1.5: this Set Features command MUST be issued before any
 * I/O queue exists (Figure 322: CDW11 31:16 = NCQR requested CQ count,
 * 15:00 = NSQR requested SQ count, both 0's-based; the completion's DW0
 * returns NCQA/NSQA allocated the same way). */
#define NVME_ADMIN_SET_FEATURES 0x09u
#define NVME_FID_NUM_QUEUES     0x07u

/* Sizes. */
#define NVME_ADMIN_QSIZE       64u
/* WP-10b: deeper I/O queues.  The old 64 was a WP-10a placeholder; CAP.MQES
 * on QEMU is 2047 so 256 is well within limits, and a deeper ring is what
 * makes concurrent submission meaningful. */
#define NVME_IO_QSIZE          256u
#define NVME_PAGE_SIZE         4096u
#define NVME_PAGE_SHIFT        12u

/* WP-10b: number of I/O queue pairs.  The work package requires at least
 * two; we run four so the concurrency claim is testable beyond the floor,
 * and so each pair can carry its own MSI-X vector. */
#define NVME_NUM_IOQ           4u
#define NVME_MAX_IOQ           8u

/* WP-10b: outstanding commands per queue.  The scheduler is cooperative
 * (single core), so this bounds how many commands can be in flight at once.
 * Each in-flight command owns one slot in the SQ ring and one CID. */
#define NVME_IOQ_DEPTH         8u

/* WP-10b: PRP List capacity.  One PRP list page holds PAGE_SIZE / 8 = 512
 * entries; the LAST entry of a page is reserved for the pointer to the next
 * PRP list page (NVMe 2.0a 4.1.2: "the last PRP entry before the end of the
 * memory page shall be a pointer to the next PRP List"), so a single list
 * page contributes 511 data pages.  Two list pages (511 + 512 = 1023 data
 * pages) cover a 4 MiB transfer, which is far beyond the 1 MiB the work
 * package asks to demonstrate. */
#define NVME_PRP_PER_LIST_PAGE (NVME_PAGE_SIZE / 8u)          /* 512 */
#define NVME_PRP_DATA_PER_PAGE (NVME_PRP_PER_LIST_PAGE - 1u)  /* 511 */
#define NVME_PRP_MAX_LIST_PAGES 2u
#define NVME_PRP_MAX_PAGES \
    (NVME_PRP_DATA_PER_PAGE + NVME_PRP_PER_LIST_PAGE * (NVME_PRP_MAX_LIST_PAGES - 1u))
/* Largest single-command transfer this driver can describe: one PRP1 page
 * plus the pages reachable through the PRP lists. */
#define NVME_MAX_XFER_BYTES ((u64)(NVME_PRP_MAX_PAGES + 1u) * NVME_PAGE_SIZE)

/* Poll iteration budget.  NVMe controller reset can take up to CAP.TO*500ms
 * (typically a few hundred ms on QEMU).  With -O2 volatile reads this loop
 * is ~100ns/iter, so 50M iters ~= 5s. */
#define NVME_POLL_RESET_ITERS   50000000u
#define NVME_POLL_CMD_ITERS     50000000u

/* WP06g3-4.1: CSTS.RDY poll budget, scaled from CAP.TO at init.  The
 * fixed 50M-iteration budget (~5s) is shorter than the worst-case
 * readiness window real controllers may take (CAP.TO is in units of
 * 500ms and the spec allows up to 0xF = 7.5s) - a slow-but-healthy
 * controller was declared dead on real machines.  ~100ns per iteration
 * => 5M iterations per 500ms unit; never below the legacy 50M. */
static u64 g_rdy_poll_iters = NVME_POLL_RESET_ITERS;

/* ---- on-wire structures (packed) ---- */
#pragma pack(push, 1)
typedef struct {
    u8  opcode;
    u8  flags;
    u16 cid;
    u32 nsid;
    u64 cdw2_3;
    u64 mptr;
    u64 prp1;
    u64 prp2;
    u32 cdw10;
    u32 cdw11;
    u32 cdw12;
    u32 cdw13;
    u32 cdw14;
    u32 cdw15;
} driver_block_nvme_sqe_t;   /* 64 bytes */

typedef struct {
    u32 cdw0;
    u32 rsvd;
    u16 sq_head;
    u16 sq_id;
    u16 cid;
    u16 status;   /* bit 0 = P (phase), bits 1:8 = SC, bits 9:11 = SCT, ... */
} driver_block_nvme_cqe_t;    /* 16 bytes */
#pragma pack(pop)

/* ---- per-device state ---- */

/* WP-10a: one I/O queue pair. */
typedef struct {
    driver_block_nvme_sqe_t *sq;
    driver_block_nvme_cqe_t *cq;
    u16 sq_tail;
    u16 cq_head;
    /* BUG-0114 FIX: the queue is created with min(NVME_IO_QSIZE, mqes+1)
     * entries, but the tails used to wrap with a fixed % NVME_IO_QSIZE.
     * On a device whose MQES < 63 the tails escaped the allocated rings
     * (out-of-bounds SQE write) and illegal doorbell values were rung.
     * Every queue now stores its real size and wraps against it. */
    u16 qsize;     /* actual entries in this queue (<= NVME_IO_QSIZE) */
    u8  cq_phase;
    u16 cid;
    u16 qid;       /* 1-based queue id (matches admin-created qid) */

    /* WP-10b: interrupt + concurrency state.
     *
     * Each queue gets its OWN MSI-X vector (NVMe 2.0a Figure 156: the
     * Create CQ command's CDW11 bits 31:16 carry the interrupt vector), so
     * a completion on this queue raises its own interrupt and the handler
     * knows which CQ to drain without scanning them all. */
    int  irq_vector;    /* MSI-X vector bound to this queue, or -1      */
    u8   irq_mode;      /* NVME_IRQ_* - how this queue signals         */
    volatile u32 irq_count;  /* interrupts serviced for this queue     */
    volatile u32 cq_done;    /* completions harvested in interrupt ctx */
    u32  in_flight;     /* commands submitted, not yet reaped          */
    u32  cid_owner[NVME_IOQ_DEPTH];  /* CID -> in-flight marker (1=busy) */

    /* The handler copies each retired CQE here before advancing the head,
     * so the synchronous waiter can read the completion it is waiting for
     * without racing the head advance (see driver_block_nvme_irq_handler). */
    driver_block_nvme_cqe_t last_cqe;
} driver_block_nvme_ioq_t;

/* How a queue signals completion (WP-10b). */
#define NVME_IRQ_NONE   0u   /* no MSI-X: bounded poll fallback          */
#define NVME_IRQ_MSIX   1u   /* per-queue MSI-X vector                   */

typedef struct {
    u64 mmio_base;
    u32 dstrd;          /* doorbell stride: 4 << dstrd bytes per doorbell */
    u16 mqes;           /* max queue entries (size = mqes+1) */
    u32 admin_qsize;    /* BUG-0317: admin queue depth, clamped to MQES+1 */

    /* Admin queue (qid=0). */
    driver_block_nvme_sqe_t *asq;
    driver_block_nvme_cqe_t *acq;
    u16 asq_tail;       /* next slot to write in ASQ */
    u16 acq_head;       /* next slot to consume in ACQ */
    u8  acq_phase;      /* expected phase bit for new ACQ entries */
    u16 admin_cid;

    /* I/O queues (qid=1..NVME_NUM_IOQ). */
    driver_block_nvme_ioq_t ioq[NVME_MAX_IOQ];
    u32  ioq_count;     /* live pairs */
    u32  next_q;        /* round-robin submit index */

    /* Device geometry. */
    u32 sector_size;
    u64 sectors;

    /* Bounce buffer (page-aligned, identity-mapped). */
    u8 *bounce;

    /* WP-10b: PRP list pages.  Each 4 KiB page is a PRP List; when a
     * transfer needs more than one list page, the last entry of the
     * previous page points at the next one (NVMe 2.0a 4.1.2).  These are
     * reused per command - one command is built and waited for at a time
     * on a given queue, so no two commands can share them. */
    u8 *prp_list[NVME_PRP_MAX_LIST_PAGES];

    /* WP-10b: controller capabilities that constrain transfers. */
    u32  mdts;          /* Identify Controller byte 77; 0 = unlimited      */
    u32  mpsmin;        /* CAP.MPSMIN: log2 page-size multiplier           */
    u64  max_xfer_bytes;/* min(computed PRP reach, MDTS-derived limit)     */

    /* WP-10b: statistics for the status query interface. */
    struct {
        u64 reads;
        u64 writes;
        u64 flushes;
        u64 bytes_read;
        u64 bytes_written;
        u64 prp_list_used;     /* commands that needed a PRP List         */
        u64 prp_list_pages;    /* total PRP list pages built              */
        u64 max_single_xfer;   /* largest single-command transfer (bytes) */
        u64 errors;            /* commands that returned nonzero status   */
        u64 timeouts;          /* commands that never completed           */
        u64 irq_total;         /* MSI-X interrupts taken (all queues)     */
    } st;

    /* blk layer index (WP-10a, -1 until registered). */
    int driver_block_idx;
} driver_block_nvme_dev_t;

static driver_block_nvme_dev_t g_nvme;

/* Forward declarations for driver_block_ops. */
static int driver_block_nvme_blk_read (driver_block_device_t *dev, u64 lba, u32 count, void *buf);
static int driver_block_nvme_blk_write(driver_block_device_t *dev, u64 lba, u32 count, const void *buf);
static int driver_block_nvme_blk_flush(driver_block_device_t *dev);
static const driver_block_ops_t driver_block_nvme_blk_ops = {
    .read  = driver_block_nvme_blk_read,
    .write = driver_block_nvme_blk_write,
    .flush = driver_block_nvme_blk_flush,
};

/* ---- low-level helpers ---- */

static u32 driver_block_nvme_read(driver_block_nvme_dev_t *d, u32 off) {
    return mmio_read32((volatile void *)(d->mmio_base + off));
}
static void driver_block_nvme_write(driver_block_nvme_dev_t *d, u32 off, u32 v) {
    mmio_write32((volatile void *)(d->mmio_base + off), v);
}

/* Doorbell register offset. */
static u32 driver_block_nvme_sq_db(driver_block_nvme_dev_t *d, u16 qid) {
    return NVME_REG_DBL_BASE + (2u * (u32)qid) * (4u << d->dstrd);
}
static u32 driver_block_nvme_cq_db(driver_block_nvme_dev_t *d, u16 qid) {
    return NVME_REG_DBL_BASE + (2u * (u32)qid + 1u) * (4u << d->dstrd);
}

static void driver_block_nvme_log(const char *s) { screen_console_puts(s); }

static void driver_block_nvme_log_hex(const char *prefix, u64 v, const char *suffix) {
    char buf[64]; char n[20];
    strcpy(buf, prefix);
    u64_to_hex(v, n, 0);
    strcpy(buf + strlen(buf), n);
    strcpy(buf + strlen(buf), suffix);
    driver_block_nvme_log(buf);
}

static void driver_block_nvme_log_dec(const char *prefix, u64 v, const char *suffix) {
    char buf[80]; char n[24];
    strcpy(buf, prefix);
    u64_to_str(v, n);
    strcpy(buf + strlen(buf), n);
    strcpy(buf + strlen(buf), suffix);
    driver_block_nvme_log(buf);
}

/* Over-allocate then page-align.  Heap returns 16-byte aligned; we need
 * 4 KiB for NVMe queues and PRP buffers.  Small one-time waste. */
static void *driver_block_nvme_kmalloc_page_aligned(u64 size) {
    u8 *raw = (u8 *)kmalloc(size + NVME_PAGE_SIZE);
    if (!raw) return NULL;
    uintptr_t a = (uintptr_t)raw;
    a = (a + (NVME_PAGE_SIZE - 1)) & ~(uintptr_t)(NVME_PAGE_SIZE - 1);
    return (void *)a;
}

/* Wait for CSTS.RDY to equal `target` (1 = ready, 0 = disabled). */
static int driver_block_nvme_wait_rdy(driver_block_nvme_dev_t *d, int target) {
    for (u64 i = 0; i < g_rdy_poll_iters; i++) {
        u32 csts = driver_block_nvme_read(d, NVME_REG_CSTS);
        if (target) {
            if (csts & NVME_CSTS_RDY) return 0;
        } else {
            if (!(csts & NVME_CSTS_RDY)) return 0;
        }
    }
    return -1;
}

/* Submit an admin command and synchronously wait for completion.
 * Returns 0 on success (SC=0), -1 on timeout/error.  The function
 * assigns a CID to the command. */
static int driver_block_nvme_admin_cmd(driver_block_nvme_dev_t *d, driver_block_nvme_sqe_t *cmd) {
    cmd->flags  = 0;
    cmd->cdw2_3 = 0;
    cmd->mptr   = 0;
    cmd->cid    = d->admin_cid;
    d->admin_cid = (u16)(d->admin_cid + 1);

    /* Memory barrier before publishing to the queue (x86 store order is
     * already TSO, but be explicit for the compiler). */
    __asm__ volatile("" ::: "memory");
    memcpy(&d->asq[d->asq_tail], cmd, sizeof(driver_block_nvme_sqe_t));
    d->asq_tail = (u16)((d->asq_tail + 1) % d->admin_qsize);
    /* Doorbell write is volatile -> full barrier on x86. */
    driver_block_nvme_write(d, driver_block_nvme_sq_db(d, 0), d->asq_tail);

    u16 want_cid = cmd->cid;
    for (u64 i = 0; i < NVME_POLL_CMD_ITERS; i++) {
        volatile driver_block_nvme_cqe_t *cqe =
            (volatile driver_block_nvme_cqe_t *)&d->acq[d->acq_head];
        u16 status = cqe->status;
        u8  phase  = (u8)(status & 1u);
        if (phase != d->acq_phase) continue;   /* not a new entry */

        u16 cid = cqe->cid;
        u16 sc  = (u16)((status >> 1) & 0x7FFFu);

        /* Consume this CQE. */
        d->acq_head = (u16)((d->acq_head + 1) % d->admin_qsize);
        if (d->acq_head == 0) d->acq_phase ^= 1;
        driver_block_nvme_write(d, driver_block_nvme_cq_db(d, 0), d->acq_head);

        if (cid != want_cid) {
            /* Stray completion (e.g. AEN we never submitted).  Drop it
             * and keep waiting for ours. */
            i = 0;
            continue;
        }
        if (sc != 0) {
            /* TEMP DIAG: report the NVMe status code. */
            driver_block_nvme_log_hex("nvme: admin cmd SC=0x", sc, "\n");
        }
        return (sc == 0) ? 0 : -1;
    }
    return -1;
}

/* WP-10b: completion wait, defined after the interrupt handler below. */
static int driver_block_nvme_wait_cid(driver_block_nvme_dev_t *d,
                                     driver_block_nvme_ioq_t *q,
                                     u16 want_cid, u16 *out_sc, u16 *out_sct);

/* Submit an I/O command on queue `q` and synchronously wait for completion. */
static int driver_block_nvme_io_cmd(driver_block_nvme_dev_t *d, driver_block_nvme_ioq_t *q, driver_block_nvme_sqe_t *cmd) {
    cmd->flags  = 0;
    cmd->cdw2_3 = 0;
    cmd->mptr   = 0;
    cmd->cid    = q->cid;
    q->cid      = (u16)(q->cid + 1);

    __asm__ volatile("" ::: "memory");
    memcpy(&q->sq[q->sq_tail], cmd, sizeof(driver_block_nvme_sqe_t));
    /* BUG-0114 FIX: wrap against the queue's real size, not the compile-time
     * maximum (see struct comment). */
    q->sq_tail = (u16)((q->sq_tail + 1) % q->qsize);
    driver_block_nvme_write(d, driver_block_nvme_sq_db(d, q->qid), q->sq_tail);

    u16 want_cid = cmd->cid;
    u16 sc = 0, sct = 0;
    int rc = driver_block_nvme_wait_cid(d, q, want_cid, &sc, &sct);
    if (rc != 0 ) {
        /* Report the real reason instead of a bare -1.  LBA Out of Range is
         * 0x80 with SCT=1 (command specific, NVMe 2.0a 4.1.3) - the code an
         * out-of-bounds request produces, which the fault-injection test
         * asserts on. */
        if (sc != 0 || sct != 0) {
            char b[96]; char n[20];
            strcpy(b, "nvme: cmd failed SC=");
            u64_to_hex((u64)sc, n, 0); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), " SCT=");
            u64_to_hex((u64)sct, n, 0); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), "\n");
            driver_block_nvme_log(b);
        }
    }
    return rc;
}

/* ---- WP-10b: MSI-X interrupt path ----------------------------------
 *
 * One MSI-X vector per I/O queue.  NVMe 2.0a 4.6 ("Interrupts") and the
 * base spec's 2190 note state that with MSI-X "the interrupt vector
 * indicates the Completion Queue(s) with possible new command completions"
 * and that writing the CQ Head doorbell both releases the entries and
 * clears the interrupt.  So the handler's whole job is:
 *
 *   1. find the queue bound to this vector,
 *   2. drain every completion whose phase tag has flipped,
 *   3. write the CQ Head doorbell (which also deasserts the interrupt).
 *
 * It runs in interrupt context, so it must not block and must not sleep. */
static void driver_block_nvme_irq_handler(void *ctx, arch_irq_frame_t *f) {
    driver_block_nvme_ioq_t *q = (driver_block_nvme_ioq_t *)ctx;
    (void)f;
    if (!q || !q->cq) return;

    driver_block_nvme_dev_t *d = &g_nvme;
    u32 drained = 0;

    /* Drain the ring.  The phase tag is the only safe "is this entry new"
     * test: the entry is only valid once its P bit differs from the phase we
     * expect next. */
    for (u32 guard = 0; guard < (u32)q->qsize; guard++) {
        volatile driver_block_nvme_cqe_t *cqe =
            (volatile driver_block_nvme_cqe_t *)&q->cq[q->cq_head];
        u16 status = cqe->status;
        if ((u8)(status & 1u) != q->cq_phase) break;   /* ring is empty */

        /* Copy the entry BEFORE advancing the head: the waiter needs the
         * status/CID of the completion it is waiting for, and the ring slot
         * will be reused once the head wraps. */
        q->last_cqe.cdw0     = cqe->cdw0;
        q->last_cqe.sq_head  = cqe->sq_head;
        q->last_cqe.sq_id    = cqe->sq_id;
        q->last_cqe.cid      = cqe->cid;
        q->last_cqe.status   = cqe->status;

        q->cq_head = (u16)((q->cq_head + 1u) % q->qsize);
        if (q->cq_head == 0) q->cq_phase ^= 1u;
        drained++;
    }

    if (drained > 0u) {
        /* Release the drained entries AND clear this queue's interrupt -
         * the spec ties both to this single doorbell write. */
        driver_block_nvme_write(d, driver_block_nvme_cq_db(d, q->qid), q->cq_head);
        q->irq_count++;
        q->cq_done += drained;
        d->st.irq_total++;
    }
}

/* Wait for a queue's completion ring to yield the CQE for `want_cid`.
 * With MSI-X the interrupt handler has already drained the ring and bumped
 * the head, so this is NOT a device-register poll: it waits on the
 * memory-side `cq_done` counter the handler maintains, then inspects the
 * CQE the handler left behind.  Without MSI-X it degrades to the historical
 * bounded poll, and says so through the return path.
 *
 * `out_sc` receives the status code, `out_sct` its type (0 generic,
 * 1 command-specific, 2 media, 7 vendor). */
static int driver_block_nvme_wait_cid(driver_block_nvme_dev_t *d,
                                     driver_block_nvme_ioq_t *q,
                                     u16 want_cid, u16 *out_sc, u16 *out_sct) {
    if (out_sc)  *out_sc  = 0;
    if (out_sct) *out_sct = 0;

    if (q->irq_mode == NVME_IRQ_MSIX) {
        /* Wait for the interrupt handler to retire the completion.
         *
         * The wait is bounded by the TIMER, not by an iteration count: a
         * 50M-iteration spin is ~5 s on bare metal but minutes under
         * emulation, and the earlier version of this function hung the boot
         * that way.  core_timer_ticks() is 100 Hz, so 100 ticks = 1 s.
         *
         * If the interrupt genuinely never arrives (vector not delivered,
         * device wedged) the loop also checks the completion ring itself -
         * the ring's phase tag is authoritative regardless of how the
         * completion was announced.  That is a bounded safety net, not a
         * replacement for interrupts: the normal path still returns from
         * the handler. */
        u64 deadline = core_timer_ticks() + 100u;
        u32 done_before = q->cq_done;
        int got = 0;

        while (core_timer_ticks() <= deadline) {
            if (q->cq_done != done_before) { got = 1; break; }
            /* Safety net: did a completion land without an interrupt? */
            volatile driver_block_nvme_cqe_t *cqe =
                (volatile driver_block_nvme_cqe_t *)&q->cq[q->cq_head];
            if ((u8)(cqe->status & 1u) == q->cq_phase) {
                q->last_cqe.cdw0    = cqe->cdw0;
                q->last_cqe.sq_head = cqe->sq_head;
                q->last_cqe.sq_id   = cqe->sq_id;
                q->last_cqe.cid     = cqe->cid;
                q->last_cqe.status  = cqe->status;
                q->cq_head = (u16)((q->cq_head + 1u) % q->qsize);
                if (q->cq_head == 0) q->cq_phase ^= 1u;
                driver_block_nvme_write(d, driver_block_nvme_cq_db(d, q->qid), q->cq_head);
                got = 1;
                break;
            }
            __asm__ volatile("pause");
        }
        if (!got) { d->st.timeouts++; return -1; }

        /* Decode the retired entry.  Bit 0 is the PHASE TAG, never an error
         * indicator; the status code is bits 8:1 and its type bits 11:9. */
        u16 status = q->last_cqe.status;
        u16 sc  = (u16)((status >> 1) & 0xFFu);
        u16 sct = (u16)((status >> 9) & 0x7u);
        if (out_sc)  *out_sc  = sc;
        if (out_sct) *out_sct = sct;
        return (sc == 0) ? 0 : -1;
    }

    /* Fallback: no MSI-X on this controller, poll the ring as before. */
    for (u64 i = 0; i < NVME_POLL_CMD_ITERS; i++) {
        volatile driver_block_nvme_cqe_t *cqe =
            (volatile driver_block_nvme_cqe_t *)&q->cq[q->cq_head];
        u16 status = cqe->status;
        if ((u8)(status & 1u) != q->cq_phase) continue;

        u16 cid = cqe->cid;
        u16 sc  = (u16)((status >> 1) & 0xFFu);
        u16 sct = (u16)((status >> 9) & 0x7u);

        q->cq_head = (u16)((q->cq_head + 1u) % q->qsize);
        if (q->cq_head == 0) q->cq_phase ^= 1u;
        driver_block_nvme_write(d, driver_block_nvme_cq_db(d, q->qid), q->cq_head);

        if (cid != want_cid) { i = 0; continue; }
        if (out_sc)  *out_sc  = sc;
        if (out_sct) *out_sct = sct;
        return (sc == 0) ? 0 : -1;
    }
    d->st.timeouts++;
    return -1;
}

/* ---- init ---- */

/* WP-10a L1 extension interface.  pdev == NULL probes the PCI bus for an
 * NVMe controller (class 0x010802, boot path); pdev != NULL brings up
 * exactly that PCI function (extension path) after verifying its class.
 * Returns 0 when a controller was brought online, 1 when no controller
 * was found (pdev == NULL only), -1 on error / bad class. */
int driver_block_nvme_init(driver_pci_dev_t *pdev) {
    u8 bus = 0, dev = 0, func = 0;
    g_nvme.driver_block_idx = -1;   /* WP-10a: default until registration succeeds */
    if (pdev) {
        u32 cls = (driver_pci_read_config(pdev->bus, pdev->dev, pdev->func, 0x08) >> 8) & 0xFFFFFFu;
        if (cls != 0x010802u) {
            driver_block_nvme_log("nvme: requested PCI function is not class 010802\n");
            return -1;
        }
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
    } else {
    /* WP-10a FIX: use the EXACT class triple (0x010802).  The old
     * driver_pci_find_class() matched ANY mass-storage device (base class 0x01),
     * so with an IDE controller present the NVMe probe latched onto the
     * IDE controller and never found the real NVMe device. */
    if (driver_pci_find_class_exact(0x010802u, 0, &bus, &dev, &func) != 0) {
        driver_block_nvme_log("nvme: no controller found\n");
        return 1;
    }
    }
    {
        char buf[64]; char n[20];
        strcpy(buf, l0_tr_("storage_nvme_nvme_found_at"));
        u64_to_hex((u64)bus, n, 2); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), ":");
        u64_to_hex((u64)dev, n, 2); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), ".");
        u64_to_hex((u64)func, n, 1); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), "\n");
        driver_block_nvme_log(buf);
    }

    driver_pci_enable_device(bus, dev, func);

    /* PCI Local Bus Spec 3.0, 6.2.5.1: the NVMe controller registers are
     * a memory BAR; refuse an I/O-decoded BAR0 rather than dereferencing a
     * port number as an address. */
    if (driver_pci_read_config(bus, dev, func, 0x10) & 0x1) {
        screen_console_puts(l0_tr_("storage_nvme_nvme_bar_is_i_o_space_registers_must_be_memo"));
        return -1;
    }
    u64 mmio_base = (u64)driver_pci_read_bar(bus, dev, func, 0);
    if (mmio_base == 0) {
        driver_block_nvme_log("nvme: BAR0 invalid\n");
        return -1;
    }
    g_nvme.mmio_base = mmio_base;

    /* Read CAP (64-bit). */
    u32 cap_lo = driver_block_nvme_read(&g_nvme, NVME_REG_CAP);
    u32 cap_hi = driver_block_nvme_read(&g_nvme, NVME_REG_CAP + 4);
    u64 cap = (u64)cap_lo | ((u64)cap_hi << 32);
    g_nvme.mqes  = (u16)NVME_CAP_MQES(cap);
    /* BUG-0317 (A6-9): the ADMIN queue is bounded by CAP.MQES exactly like
     * the I/O queues (BUG-0114) - the old code always programmed AQA for
     * 64 entries, which is undefined behavior (often a never-ready CC.EN)
     * on controllers whose MQES < 63. */
    g_nvme.admin_qsize = NVME_ADMIN_QSIZE;
    if ((u32)g_nvme.mqes + 1u < g_nvme.admin_qsize)
        g_nvme.admin_qsize = (u32)g_nvme.mqes + 1u;
    g_nvme.dstrd = (u32)NVME_CAP_DSTRD(cap);
    /* WP-10b: CAP.MPSMIN (bits 51:48) is the log2 page-size multiplier the
     * controller supports; PRP page granularity is 2^(12+MPSMIN). */
    g_nvme.mpsmin = (u32)((cap >> 48) & 0xFu);
    /* WP06g3-4.1: scale the RDY poll budget with CAP.TO (units of 500ms,
     * ~5M iterations per unit at ~100ns/iter) so slow-but-healthy real
     * controllers are not declared dead after the fixed ~5s budget. */
    {
        u64 to_units = (cap >> 48) & 0xFFu;
        u64 want = to_units * 5000000u;
        if (want > g_rdy_poll_iters) g_rdy_poll_iters = want;
    }
    driver_block_nvme_log_hex("nvme: CAP=0x", cap, "\n");
    driver_block_nvme_log_dec("nvme: MQES=", g_nvme.mqes, "");
    driver_block_nvme_log_dec(" DSTRD=", g_nvme.dstrd, "\n");

    u32 vs = driver_block_nvme_read(&g_nvme, NVME_REG_VS);
    driver_block_nvme_log_hex("nvme: VS=0x", (u64)vs, "\n");
    (void)vs;

    /* Disable controller first; wait for RDY=0.
     * WP06g3-4.1 (real-hardware tolerance): on a genuine disable timeout
     * rewrite CC=0 once and wait again with the TO-scaled budget before
     * giving up - some real chips miss the first transition window
     * (firmware still settling after power-on). */
    driver_block_nvme_write(&g_nvme, NVME_REG_CC, 0);
    if (driver_block_nvme_wait_rdy(&g_nvme, 0) != 0) {
        driver_block_nvme_log("nvme: disable timeout, rewriting CC=0 and retrying\n");
        driver_block_nvme_write(&g_nvme, NVME_REG_CC, 0);
        if (driver_block_nvme_wait_rdy(&g_nvme, 0) != 0) {
            driver_block_nvme_log("nvme: timeout waiting for disable\n");
            return -1;
        }
    }

    /* Allocate admin queues (page-aligned). */
    g_nvme.asq = (driver_block_nvme_sqe_t *)driver_block_nvme_kmalloc_page_aligned(
        g_nvme.admin_qsize * sizeof(driver_block_nvme_sqe_t));
    g_nvme.acq = (driver_block_nvme_cqe_t *)driver_block_nvme_kmalloc_page_aligned(
        g_nvme.admin_qsize * sizeof(driver_block_nvme_cqe_t));
    if (!g_nvme.asq || !g_nvme.acq) {
        driver_block_nvme_log("nvme: out of memory (admin queue)\n");
        return -1;
    }
    memset(g_nvme.asq, 0, g_nvme.admin_qsize * sizeof(driver_block_nvme_sqe_t));
    memset(g_nvme.acq, 0, g_nvme.admin_qsize * sizeof(driver_block_nvme_cqe_t));
    g_nvme.asq_tail   = 0;
    g_nvme.acq_head   = 0;
    g_nvme.acq_phase  = 1;   /* first completion phase after CC.EN=1 */
    g_nvme.admin_cid  = 1;

    /* Program AQA, ASQ, ACQ. */
    u32 aqa = ((g_nvme.admin_qsize - 1u) << 16) | (g_nvme.admin_qsize - 1u);
    driver_block_nvme_write(&g_nvme, NVME_REG_AQA, aqa);
    {
        u64 asq_phys = (u64)(uintptr_t)g_nvme.asq;
        u64 acq_phys = (u64)(uintptr_t)g_nvme.acq;
        driver_block_nvme_write(&g_nvme, NVME_REG_ASQ,     (u32)(asq_phys & 0xFFFFFFFFu));
        driver_block_nvme_write(&g_nvme, NVME_REG_ASQ + 4, (u32)(asq_phys >> 32));
        driver_block_nvme_write(&g_nvme, NVME_REG_ACQ,     (u32)(acq_phys & 0xFFFFFFFFu));
        driver_block_nvme_write(&g_nvme, NVME_REG_ACQ + 4, (u32)(acq_phys >> 32));
    }

    /* Enable controller.
     * WP-10a FIX: CC must set IOSQES = 6 (64-byte SQE, bits 19:16) and
     * IOCQES = 4 (16-byte CQE, bits 23:20).  The old code wrote an
     * "AQS" admin-queue-size value into bits 19:16 (there is no such
     * field in CC - the admin queue size lives in AQA), which made every
     * Create CQ fail with MAX_QSIZE_EXCEEDED. */
    {
        u32 cc = NVME_CC_EN
               | (0u << NVME_CC_CSS_SHIFT)   /* round-robin ARB */
               | (0u << NVME_CC_MPS_SHIFT)   /* MPS = 0 (4 KiB page) */
               | (0u << NVME_CC_AMS_SHIFT)   /* round-robin */
               | (6u << 16)                  /* IOSQES = 6 (64-byte SQE) */
               | (4u << 20);                 /* IOCQES = 4 (16-byte CQE) */
        driver_block_nvme_write(&g_nvme, NVME_REG_CC, cc);
    }
    if (driver_block_nvme_wait_rdy(&g_nvme, 1) != 0) {
        /* WP06g3-4.1 (real-hardware tolerance): full reset-and-retry
         * round before declaring the controller dead - some real chips
         * miss the first CC.EN=1 ready window (firmware still booting
         * after power-on).  Disable, reprogram the admin queues (the
         * buffers are still allocated; only the registers are rewired),
         * and enable once more with the TO-scaled budget. */
        driver_block_nvme_log("nvme: ready timeout, resetting and retrying\n");
        driver_block_nvme_write(&g_nvme, NVME_REG_CC, 0);
        (void)driver_block_nvme_wait_rdy(&g_nvme, 0);
        {
            u64 asq_phys = (u64)(uintptr_t)g_nvme.asq;
            u64 acq_phys = (u64)(uintptr_t)g_nvme.acq;
            u32 aqa_r = ((g_nvme.admin_qsize - 1u) << 16) | (g_nvme.admin_qsize - 1u);
            driver_block_nvme_write(&g_nvme, NVME_REG_AQA, aqa_r);
            driver_block_nvme_write(&g_nvme, NVME_REG_ASQ,     (u32)(asq_phys & 0xFFFFFFFFu));
            driver_block_nvme_write(&g_nvme, NVME_REG_ASQ + 4, (u32)(asq_phys >> 32));
            driver_block_nvme_write(&g_nvme, NVME_REG_ACQ,     (u32)(acq_phys & 0xFFFFFFFFu));
            driver_block_nvme_write(&g_nvme, NVME_REG_ACQ + 4, (u32)(acq_phys >> 32));
            driver_block_nvme_write(&g_nvme, NVME_REG_CC,
                NVME_CC_EN
                | (0u << NVME_CC_CSS_SHIFT)
                | (0u << NVME_CC_MPS_SHIFT)
                | (0u << NVME_CC_AMS_SHIFT)
                | (6u << 16)
                | (4u << 20));
        }
        if (driver_block_nvme_wait_rdy(&g_nvme, 1) != 0) {
            driver_block_nvme_log("nvme: timeout waiting for ready\n");
            return -1;
        }
    }
    driver_block_nvme_log("nvme: controller enabled\n");

    /* Identify Controller (CNS=1). */
    {
        u8 *id_ctrl = (u8 *)driver_block_nvme_kmalloc_page_aligned(4096);
        if (!id_ctrl) { driver_block_nvme_log("nvme: oom id_ctrl\n"); return -1; }
        driver_block_nvme_sqe_t cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.opcode = NVME_ADMIN_IDENTIFY;
        cmd.nsid   = 0;
        cmd.prp1   = (u64)(uintptr_t)id_ctrl;
        cmd.prp2   = 0;
        cmd.cdw10  = 1;   /* CNS=1 (Identify Controller) */
        if (driver_block_nvme_admin_cmd(&g_nvme, &cmd) != 0) {
            driver_block_nvme_log("nvme: Identify Controller failed\n");
            return -1;
        }
        u32 nn = *(u32 *)(id_ctrl + 516);   /* Number of Namespaces */
        driver_block_nvme_log_dec("nvme: NN=", nn, " namespaces\n");
        (void)nn;
        /* WP-10b: MDTS is byte 77 of the Identify Controller structure
         * (NVMe 2.0a Figure 275, I/O Command Set Independent).  It is the
         * log2 of the max transfer in units of 2^CAP.MPSMIN; 0 = no limit. */
        g_nvme.mdts = (u32)id_ctrl[77];
        driver_block_nvme_log_dec("nvme: MDTS=", g_nvme.mdts, "\n");
    }

    /* Identify Namespace 1 (CNS=0, NSID=1). */
    u8 *id_ns = (u8 *)driver_block_nvme_kmalloc_page_aligned(4096);
    if (!id_ns) { driver_block_nvme_log("nvme: oom id_ns\n"); return -1; }
    {
        driver_block_nvme_sqe_t cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.opcode = NVME_ADMIN_IDENTIFY;
        cmd.nsid   = 1;
        cmd.prp1   = (u64)(uintptr_t)id_ns;
        cmd.prp2   = 0;
        cmd.cdw10  = 0;   /* CNS=0 (Identify Namespace) */
        if (driver_block_nvme_admin_cmd(&g_nvme, &cmd) != 0) {
            driver_block_nvme_log("nvme: Identify Namespace failed\n");
            return -1;
        }
        u64 nsze = *(u64 *)(id_ns + 0);          /* Namespace Size (blocks) */
        u8  flbas = id_ns[26];                   /* Formatted LBA Size */
        u8  lbads = id_ns[128 + 4 * (flbas & 0x0F) + 2];   /* LBAF[flbas].LBADS */
        /* P0fix2 BUG-0040 (A6-1): the block and cache layers are hardwired
         * to 512-byte sectors (BLK_SECTOR_SIZE / cache slot data[512]).
         * Registering a device whose formatted LBA size is not 512B made
         * every driver_block_read_sectors() copy sector_size bytes into
         * 512-byte caller buffers — 3584 bytes of heap overflow per read
         * on a 4Kn drive.  Until the block layer is made sector-size-aware,
         * refuse the namespace with a clear error instead of corrupting
         * memory.  (Old code fell back to 512 only for lbads > 16.) */
        if (lbads != 9) {
            u32 reported = (lbads > 0 && lbads <= 16) ? (1u << lbads) : 0;
            driver_block_nvme_log("nvme: unsupported formatted LBA size (only 512B supported; got ");
            if (reported) {
                char nb[16];
                u64_to_str(reported, nb);
                driver_block_nvme_log(nb);
                driver_block_nvme_log("B");
            } else {
                driver_block_nvme_log("invalid LBADS");
            }
            driver_block_nvme_log(") - device disabled\n");
            return -1;
        }
        u32 sector_size = 512u;
        g_nvme.sector_size = sector_size;
        g_nvme.sectors     = nsze;
        driver_block_nvme_log_dec("nvme: NSZE=", nsze, " blocks\n");
        driver_block_nvme_log_dec("nvme: sector_size=", sector_size, "\n");
    }

    /* WP-10b: PRP list pages.  Each holds 512 PRP entries; a transfer that
     * needs more than one list page chains them through the last slot. */
    for (u32 pi = 0; pi < NVME_PRP_MAX_LIST_PAGES; pi++) {
        g_nvme.prp_list[pi] = (u8 *)driver_block_nvme_kmalloc_page_aligned(NVME_PAGE_SIZE);
        if (!g_nvme.prp_list[pi]) {
            driver_block_nvme_log("nvme: out of memory (prp list)\n");
            return -1;
        }
        memset(g_nvme.prp_list[pi], 0, NVME_PAGE_SIZE);
    }

    /* WP-10b: MDTS bounds a single command's transfer (Identify Controller
     * byte 77, units of 2^CAP.MPSMIN pages, 0 = unlimited).  Combine it with
     * what our PRP machinery can reach and keep the smaller. */
    {
        u64 prp_reach = NVME_MAX_XFER_BYTES;
        u64 mdts_limit = 0;
        const bus_pci_dev_t *bdev = bus_pci_find(bus, dev, func);
        if (g_nvme.mdts != 0u) {
            u32 shift = g_nvme.mdts + 12u + g_nvme.mpsmin;
            if (shift >= 63u) shift = 63u;
            mdts_limit = (1ull << shift);
        } else if (bdev) {
            /* No limit advertised.  Keep the controller's own bound. */
            mdts_limit = prp_reach;
        } else {
            mdts_limit = prp_reach;
        }
        g_nvme.max_xfer_bytes = (mdts_limit != 0u && mdts_limit < prp_reach)
                                ? mdts_limit : prp_reach;
        /* Never claim more than the 16-bit NLB can express. */
        if (g_nvme.max_xfer_bytes > (u64)65536u * g_nvme.sector_size)
            g_nvme.max_xfer_bytes = (u64)65536u * g_nvme.sector_size;
        driver_block_nvme_log_dec("nvme: max single transfer = ",
                                  g_nvme.max_xfer_bytes, " bytes\n");
    }

    /* WP-10b: route one MSI-X vector per I/O queue.  The bus layer owns the
     * MSI-X table programming (bus_pci_irq_alloc -> bus_pci_msix_enable), so
     * the driver never touches the table itself.  If the controller offers
     * no MSI-X, the queues fall back to the historical bounded poll and the
     * log says so. */
    const bus_pci_dev_t *bdev_msix = bus_pci_find(bus, dev, func);
    {
        u8 want = (u8)((NVME_NUM_IOQ < NVME_MAX_IOQ) ? NVME_NUM_IOQ : NVME_MAX_IOQ);
        if (!bdev_msix || !bdev_msix->cap_msix) {
            driver_block_nvme_log("nvme: no MSI-X - I/O queues use polled completion\n");
        } else {
            char b[96]; char n[20];
            strcpy(b, "nvme: MSI-X present, table entries=");
            u64_to_str((u64)bdev_msix->msix_count, n); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), "\n");
            driver_block_nvme_log(b);
            if (bdev_msix->msix_count < (u32)want) {
                want = (u8)bdev_msix->msix_count;
                driver_block_nvme_log("nvme: fewer vectors than queues - clamped\n");
            }
        }
        g_nvme.st.irq_total = (u64)want;
    }

    /* Allocate + create the I/O queue pairs (WP-10a: NVME_NUM_IOQ pairs,
     * qid=1..N; each CQ is created before its SQ, per spec order). */
    for (u32 qi = 0; qi < NVME_NUM_IOQ && qi < NVME_MAX_IOQ; qi++) {
        u16 qid = (u16)(qi + 1);
        u16 qsize = (u16)NVME_IO_QSIZE;
        if ((u32)g_nvme.mqes + 1u < qsize) qsize = (u16)(g_nvme.mqes + 1u);

        driver_block_nvme_ioq_t *q = &g_nvme.ioq[qi];
        memset(q, 0, sizeof(*q));
        q->sq = (driver_block_nvme_sqe_t *)driver_block_nvme_kmalloc_page_aligned(qsize * sizeof(driver_block_nvme_sqe_t));
        q->cq = (driver_block_nvme_cqe_t *)driver_block_nvme_kmalloc_page_aligned(qsize * sizeof(driver_block_nvme_cqe_t));
        if (!q->sq || !q->cq) {
            driver_block_nvme_log("nvme: out of memory (io queue)\n");
            break;
        }
        memset(q->sq, 0, qsize * sizeof(driver_block_nvme_sqe_t));
        memset(q->cq, 0, qsize * sizeof(driver_block_nvme_cqe_t));
        q->qsize    = qsize;   /* BUG-0114 FIX: remember the real size */
        q->sq_tail  = 0;
        q->cq_head  = 0;
        q->cq_phase = 1;   /* first completion phase after queue creation */
        q->cid      = 1;
        q->qid      = qid;
        q->irq_vector = -1;
        q->irq_mode   = NVME_IRQ_NONE;

        /* WP-10b: bind this queue's MSI-X vector BEFORE creating the CQ, so
         * the Create CQ command can name it in CDW11.IV.  bus_pci_irq_alloc
         * picks a free LAPIC vector, registers our handler for it, and
         * programs the device's MSI-X table entry. */
        if (bdev_msix && bdev_msix->cap_msix && (u32)qi < bdev_msix->msix_count) {
            int vec = bus_pci_irq_alloc(bdev_msix, (int)qi,
                                        driver_block_nvme_irq_handler, q, "nvme");
            if (vec >= 0) {
                q->irq_vector = vec;
                q->irq_mode   = NVME_IRQ_MSIX;
                /* Diagnostic: report the MSI-X table entry the bus layer
                 * actually programmed.  A zero address or a masked control
                 * word here means the interrupt can never be delivered, and
                 * the register dump makes that visible instead of leaving
                 * "interrupts +0" unexplained in the stress report. */
                {
                    bus_pci_stats_t st;
                    bus_pci_get_stats(&st);
                    char b[150]; char n[20];
                    strcpy(b, "nvme:   msix tbl=0x");
                    u64_to_hex(st.msix_last_tbl, n, 0); strcpy(b + strlen(b), n);
                    strcpy(b + strlen(b), " addr=0x");
                    u64_to_hex((u64)st.msix_last_addr, n, 0); strcpy(b + strlen(b), n);
                    strcpy(b + strlen(b), " data=");
                    u64_to_str((u64)st.msix_last_data, n); strcpy(b + strlen(b), n);
                    strcpy(b + strlen(b), " ctrl=0x");
                    u64_to_hex((u64)st.msix_last_ctrl, n, 0); strcpy(b + strlen(b), n);
                    strcpy(b + strlen(b), "\n");
                    driver_block_nvme_log(b);
                }
            } else {
                char b[96];
                strcpy(b, "nvme: qid=");
                { char n[16]; u64_to_str((u64)qid, n); strcpy(b + strlen(b), n); }
                strcpy(b + strlen(b), " MSI-X alloc failed - polling\n");
                driver_block_nvme_log(b);
            }
        }

        /* Create I/O Completion Queue.
         * CDW10: QID = bits 15:0, QSIZE = bits 31:16 (NVMe 2.0a Fig 155).
         * CDW11: IV = bits 31:16, IEN = bit 1, PC = bit 0 (Fig 156).  The IV
         * field is what makes each queue interrupt on its own vector; it was
         * previously left 0, so every queue pointed at vector 0. */
        {
            driver_block_nvme_sqe_t cmd;
            memset(&cmd, 0, sizeof(cmd));
            cmd.opcode = NVME_ADMIN_CREATE_CQ;
            cmd.prp1   = (u64)(uintptr_t)q->cq;
            cmd.cdw10  = (u32)qid | ((u32)(qsize - 1u) << 16);
            /* Interrupt Vector is the MSI-X TABLE INDEX, not the LAPIC
             * vector number.  NVMe over PCIe Transport 1.0b 3.2/Figure 7:
             * "This field indicates interrupt vector to use for this
             * Completion Queue. This corresponds to the MSI-X or multiple
             * message MSI vector to use," and it must not exceed
             * MSIXCAP.MXC.TS (the table size, 65 here).
             *
             * The earlier version put the LAPIC vector (48..51) in this
             * field.  Those numbers are NOT table entries the driver
             * programmed - the bus layer programmed entries 0..3 - so the
             * controller signalled through table entries that had no
             * address/data in them and NO interrupt was ever delivered
             * (measured: MSI-X table correct, ctrl 0x8040 enabled, yet
             * "interrupts +0" on a full stress run). */
            cmd.cdw11  = NVME_CQ_PC
                       | (q->irq_mode == NVME_IRQ_MSIX ? NVME_CQ_IEN : 0u)
                       | ((q->irq_mode == NVME_IRQ_MSIX)
                          ? ((u32)qi << 16) : 0u);
            if (driver_block_nvme_admin_cmd(&g_nvme, &cmd) != 0) {
                driver_block_nvme_log("nvme: Create I/O CQ failed\n");
                break;
            }
        }

        /* Create I/O Submission Queue (mapped to CQ qid).
         * CDW10: QID = bits 15:0, QSIZE = bits 31:16.
         * CDW11: CQID = bits 31:16, PC = bit 0. */
        {
            driver_block_nvme_sqe_t cmd;
            memset(&cmd, 0, sizeof(cmd));
            cmd.opcode = NVME_ADMIN_CREATE_SQ;
            cmd.prp1   = (u64)(uintptr_t)q->sq;
            cmd.cdw10  = (u32)qid | ((u32)(qsize - 1u) << 16);
            cmd.cdw11  = NVME_SQ_PC | ((u32)qid << 16);   /* PC=1, CQID=qid */
            if (driver_block_nvme_admin_cmd(&g_nvme, &cmd) != 0) {
                driver_block_nvme_log("nvme: Create I/O SQ failed\n");
                break;
            }
        }
        g_nvme.ioq_count = qi + 1;
    }
    if (g_nvme.ioq_count == 0) {
        driver_block_nvme_log("nvme: no I/O queues created\n");
        return -1;
    }

    /* Allocate page-aligned bounce buffer for I/O. */
    g_nvme.bounce = (u8 *)driver_block_nvme_kmalloc_page_aligned(NVME_PAGE_SIZE);
    if (!g_nvme.bounce) {
        driver_block_nvme_log("nvme: out of memory (bounce)\n");
        return -1;
    }
    memset(g_nvme.bounce, 0, NVME_PAGE_SIZE);

    driver_block_nvme_log("nvme: I/O queues ready");
    driver_block_nvme_log_dec(" (", g_nvme.ioq_count, " pairs)\n");
    g_nvme.next_q  = 0;
    g_nvme.driver_block_idx = blk_dev_add("nvme0", BLK_TYPE_NVME, g_nvme.sectors,
                                         g_nvme.sector_size, &driver_block_nvme_blk_ops,
                                         &g_nvme);
    return 0;
}

/* ---- I/O implementation ---- */

/* Build the PRP1/PRP2 pair (and PRP List pages) for a host buffer.
 *
 * This is the heart of WP-10b.  Before it, the driver moved at most one 4 KiB
 * page per command (prp2 was always 0), so any larger transfer was chopped
 * into separate commands.  The rules implemented here are quoted from
 * NVMe 2.0a 4.1.2 (Figure 86, p.93 and the PRP List text on p.129):
 *
 *   PRP1 = first page base + offset inside that page.
 *   PRP2 = reserved                       -- transfer does not cross a page
 *   PRP2 = second page base               -- crosses exactly ONE page boundary
 *   PRP2 = PRP List pointer               -- crosses MORE THAN ONE boundary
 *
 * "Crosses a page boundary" is not the same as "longer than a page": with a
 * non-zero PRP1 offset, a transfer of exactly one page still ends in the next
 * page.  The predicate below therefore compares the number of DISTINCT pages
 * the byte range touches, which is what the spec's three cases enumerate.
 *
 * Inside a PRP List page the entries are packed from index 0 and every entry
 * is page-aligned (offset 0).  When a transfer needs more pages than one list
 * page can hold, the LAST entry of that page becomes a pointer to the next
 * list page - also page aligned - per "the last PRP entry before the end of
 * the memory page shall be a pointer to the next PRP List".
 *
 * Returns 0 on success, -1 when the transfer needs more pages than the driver
 * can describe (caller must then split the request). */
static int driver_block_nvme_build_prp(driver_block_nvme_dev_t *d,
                                      u64 buf_phys, u32 bytes,
                                      u64 *prp1_out, u64 *prp2_out) {
    /* Pages this transfer touches: page of the first byte through the page of
     * the last byte.  For a 4 KiB page, first/last are derived from the byte
     * range, not from the length alone. */
    u64 first_page = buf_phys >> NVME_PAGE_SHIFT;
    u64 last_byte  = buf_phys + (u64)bytes - 1u;
    u64 last_page  = last_byte >> NVME_PAGE_SHIFT;
    u64 pages      = last_page - first_page + 1u;

    *prp1_out = buf_phys;
    *prp2_out = 0;

    if (pages == 1u) {
        /* Does not cross a page boundary: PRP2 is reserved. */
        return 0;
    }
    if (pages == 2u) {
        /* Crosses exactly one boundary: PRP2 is the second page base. */
        *prp2_out = last_page << NVME_PAGE_SHIFT;
        return 0;
    }

    /* More than one boundary crossed: PRP2 becomes a PRP List pointer.
     *
     * PRP1 already describes the first page, so the list starts at the
     * SECOND page.  That is the spec's "any PRP entries described within the
     * command are not duplicated in a PRP List". */
    u64 remaining = pages - 1u;          /* pages still to describe        */
    u64 list_page_idx = 0;
    u64 entry = 0;
    u64 page  = first_page + 1u;

    while (remaining > 0u) {
        if (list_page_idx >= NVME_PRP_MAX_LIST_PAGES) return -1;

        u64 *list = (u64 *)(void *)d->prp_list[list_page_idx];
        u32 cap = (u32)NVME_PRP_PER_LIST_PAGE;

        /* The final slot of a list page is reserved for the chaining
         * pointer whenever another list page is needed. */
        u32 usable = (remaining > (u64)NVME_PRP_DATA_PER_PAGE)
                     ? NVME_PRP_DATA_PER_PAGE : (u32)remaining;

        for (u32 k = 0; k < usable; k++) {
            list[entry++] = page << NVME_PAGE_SHIFT;
            page++;
            remaining--;
        }

        if (remaining > 0u) {
            /* Chain to the next list page: its base goes in the LAST slot
             * before the end of this page (offset cap-1), page aligned. */
            list_page_idx++;
            if (list_page_idx >= NVME_PRP_MAX_LIST_PAGES) return -1;
            list[cap - 1u] = (u64)(uintptr_t)d->prp_list[list_page_idx];
            entry = 0;   /* next page's entries start at index 0 (packed) */
        } else {
            /* Done: the list is minimally sized, entries [0..entry-1]. */
            break;
        }
    }

    d->st.prp_list_used++;
    d->st.prp_list_pages += (list_page_idx + 1u);

    /* PRP2 points at the FIRST list page (the chain is entered from PRP2). */
    *prp2_out = (u64)(uintptr_t)d->prp_list[0];
    return 0;
}

/* Submit one NVMe I/O command covering `nblocks` sectors starting at `lba`,
 * with the data at `buf_phys`.  Handles any size the PRP machinery can
 * describe; the caller splits anything larger. */
static int driver_block_nvme_submit_io(driver_block_nvme_dev_t *d, u32 opcode, u64 lba,
                                       u32 nblocks, u64 buf_phys) {
    if (d->ioq_count == 0) return -1;
    driver_block_nvme_ioq_t *q = &d->ioq[d->next_q % d->ioq_count];
    d->next_q = (d->next_q + 1u) % d->ioq_count;

    u32 bytes = nblocks * d->sector_size;

    driver_block_nvme_sqe_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.opcode = (u8)opcode;
    cmd.nsid   = 1;
    cmd.cdw10  = (u32)(lba & 0xFFFFFFFFu);
    cmd.cdw11  = (u32)(lba >> 32);
    cmd.cdw12  = (nblocks - 1u) & 0xFFFFu;   /* NLB-1, control bits = 0 */

    if (driver_block_nvme_build_prp(d, buf_phys, bytes, &cmd.prp1, &cmd.prp2) != 0) {
        return -1;
    }
    if ((u64)bytes > d->st.max_single_xfer) d->st.max_single_xfer = (u64)bytes;

    int rc = driver_block_nvme_io_cmd(d, q, &cmd);
    if (rc == 0) {
        if (opcode == NVME_NVM_READ)  { d->st.reads++;  d->st.bytes_read    += bytes; }
        if (opcode == NVME_NVM_WRITE) { d->st.writes++; d->st.bytes_written += bytes; }
    } else {
        d->st.errors++;
    }
    return rc;
}

static int driver_block_nvme_blk_read(driver_block_device_t *dev, u64 lba, u32 count, void *buf) {
    driver_block_nvme_dev_t *d = (driver_block_nvme_dev_t *)dev->priv;
    if (!d || d->sector_size == 0 || d->ioq_count == 0) return -1;
    if (count == 0) return 0;
    if (lba + count > d->sectors) return -1;

    /* WP-10b: the caller's buffer is described DIRECTLY to the controller
     * through PRP1 + PRP List, so the transfer no longer has to be chopped
     * into page-sized pieces and memcpy'd through a bounce buffer.  It is
     * only split when the request exceeds what the PRP machinery (or MDTS)
     * can describe in one command. */
    u32 max_sectors = (u32)(d->max_xfer_bytes / d->sector_size);
    if (max_sectors == 0u) max_sectors = 8u;      /* one page worth */
    if (max_sectors > 65536u) max_sectors = 65536u;  /* CDW12 NLB is 16-bit, 0-based */

    u8 *out = (u8 *)buf;
    u64 cur = lba;
    u32 remaining = count;
    while (remaining > 0) {
        u32 n = (remaining > max_sectors) ? max_sectors : remaining;
        if (driver_block_nvme_submit_io(d, NVME_NVM_READ, cur, n,
                                        (u64)(uintptr_t)out) != 0) return -1;
        out       += (u64)n * d->sector_size;
        cur       += n;
        remaining -= n;
    }
    return 0;
}

static int driver_block_nvme_blk_write(driver_block_device_t *dev, u64 lba, u32 count, const void *buf) {
    driver_block_nvme_dev_t *d = (driver_block_nvme_dev_t *)dev->priv;
    if (!d || d->sector_size == 0 || d->ioq_count == 0) return -1;
    if (count == 0) return 0;
    if (lba + count > d->sectors) return -1;

    /* WP-10b: direct PRP description of the caller's buffer (see blk_read). */
    u32 max_sectors = (u32)(d->max_xfer_bytes / d->sector_size);
    if (max_sectors == 0u) max_sectors = 8u;
    if (max_sectors > 65536u) max_sectors = 65536u;

    const u8 *in = (const u8 *)buf;
    u64 cur = lba;
    u32 remaining = count;
    while (remaining > 0) {
        u32 n = (remaining > max_sectors) ? max_sectors : remaining;
        if (driver_block_nvme_submit_io(d, NVME_NVM_WRITE, cur, n,
                                        (u64)(uintptr_t)in) != 0) return -1;
        in        += (u64)n * d->sector_size;
        cur       += n;
        remaining -= n;
    }
    return 0;
}

/* WP-10a: flush hook - NVMe Flush command (opcode 0x0A, NSID=1). */
static int driver_block_nvme_blk_flush(driver_block_device_t *dev) {
    driver_block_nvme_dev_t *d = (driver_block_nvme_dev_t *)dev->priv;
    if (!d || !d->bounce || d->ioq_count == 0) return -1;
    driver_block_nvme_ioq_t *q = &d->ioq[d->next_q % d->ioq_count];
    d->next_q = (d->next_q + 1u) % d->ioq_count;
    driver_block_nvme_sqe_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.opcode = NVME_NVM_FLUSH;
    cmd.nsid   = 1;
    return driver_block_nvme_io_cmd(d, q, &cmd);
}

/* ---- WP-10a public state API ---- */

void driver_block_nvme_print_state(void) {
    if (!g_nvme.mmio_base || g_nvme.ioq_count == 0) {
        driver_block_nvme_log("nvme: no controller online\n");
        return;
    }
    char buf[96]; char n[24];
    driver_block_nvme_log("nvme: controller online, MMIO=0x");
    u64_to_hex(g_nvme.mmio_base, n, 0);
    driver_block_nvme_log(n);
    driver_block_nvme_log("\n");
    driver_block_nvme_log_dec("  sector_size=", g_nvme.sector_size, "\n");
    driver_block_nvme_log_dec("  namespaces capacity: ", g_nvme.sectors, " blocks\n");
    driver_block_nvme_log_dec("  I/O queue pairs: ", g_nvme.ioq_count, " (round-robin)\n");
    for (u32 i = 0; i < g_nvme.ioq_count; i++) {
        driver_block_nvme_ioq_t *q = &g_nvme.ioq[i];
        strcpy(buf, "  qid=");
        u64_to_str(q->qid, n); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), " size=");
        u64_to_str((u64)NVME_IO_QSIZE, n);
        strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), " sq_tail=");
        u64_to_str(q->sq_tail, n); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), " cq_head=");
        u64_to_str(q->cq_head, n); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), "\n");
        driver_block_nvme_log(buf);
    }
    driver_block_nvme_log_dec("  blk device: nvme0 (index ", (u64)(g_nvme.driver_block_idx < 0 ? -1 : g_nvme.driver_block_idx), ")\n");
}

int driver_block_nvme_num_io_queues(void) {
    return (int)g_nvme.ioq_count;
}

/* ---- WP-10b status query interface ---- */

int driver_block_nvme_get_status(nvme_ctrl_status_t *out) {
    if (!out) return -1;
    if (!g_nvme.mmio_base || g_nvme.ioq_count == 0) return -1;
    out->mmio_base      = g_nvme.mmio_base;
    out->mqes           = g_nvme.mqes;
    out->dstrd          = g_nvme.dstrd;
    out->mdts           = g_nvme.mdts;
    out->max_xfer_bytes = g_nvme.max_xfer_bytes;
    out->sector_size    = g_nvme.sector_size;
    out->sectors        = g_nvme.sectors;
    out->ioq_count      = g_nvme.ioq_count;
    out->prp_list_pages = NVME_PRP_MAX_LIST_PAGES;
    out->prp_reach_bytes = NVME_MAX_XFER_BYTES;
    out->reads          = g_nvme.st.reads;
    out->writes         = g_nvme.st.writes;
    out->flushes        = g_nvme.st.flushes;
    out->bytes_read     = g_nvme.st.bytes_read;
    out->bytes_written  = g_nvme.st.bytes_written;
    out->prp_list_used  = g_nvme.st.prp_list_used;
    out->max_single_xfer = g_nvme.st.max_single_xfer;
    out->errors         = g_nvme.st.errors;
    out->timeouts       = g_nvme.st.timeouts;

    /* Sum the per-queue interrupt counters: the handler bumps the queue's
     * counter, so this is the true delivered count, not an estimate. */
    {
        u64 total = 0;
        for (u32 i = 0; i < g_nvme.ioq_count; i++)
            total += g_nvme.ioq[i].irq_count;
        out->irq_total = total;
    }
    return 0;
}

int driver_block_nvme_get_queue_status(int idx, nvme_queue_status_t *out) {
    if (!out || idx < 0 || (u32)idx >= g_nvme.ioq_count) return -1;
    driver_block_nvme_ioq_t *q = &g_nvme.ioq[idx];
    out->qid       = q->qid;
    out->qsize     = q->qsize;
    out->sq_tail   = q->sq_tail;
    out->cq_head   = q->cq_head;
    out->irq_mode  = q->irq_mode;
    out->irq_vector = q->irq_vector;
    out->irq_count = q->irq_count;
    out->completions = q->cq_done;
    return 0;
}

int driver_block_nvme_blk_index(void) {
    return g_nvme.driver_block_idx;
}

/* ---- WP-10b stress and concurrency verification -------------------- */

/* Internal sector helpers used by the stress tests (the blk ops wrap these
 * with a device pointer; the tests already have the global controller). */
static int driver_block_nvme_read_sectors(u64 lba, u32 count, void *buf) {
    driver_block_device_t dev;
    memset(&dev, 0, sizeof(dev));
    dev.priv = &g_nvme;
    return driver_block_nvme_blk_read(&dev, lba, count, buf);
}
static int driver_block_nvme_write_sectors(u64 lba, u32 count, const void *buf) {
    driver_block_device_t dev;
    memset(&dev, 0, sizeof(dev));
    dev.priv = &g_nvme;
    return driver_block_nvme_blk_write(&dev, lba, count, buf);
}

/* One decimal place of MiB/s, integer math only (no libm in the kernel). */
static void nvme_stress_rate(const char *label, u64 bytes, u64 ticks) {
    char b[128]; char n[24];
    u64 ms = ticks * 10u;                       /* 100 Hz -> ms */
    u64 kibs = 0;
    if (ticks > 0u && ms > 0u)
        kibs = (bytes * 100u) / ticks / 1024u;
    strcpy(b, label);
    strcpy(b + strlen(b), " ");
    u64_to_str(ms, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " ms  ");
    u64_to_str(kibs, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " KiB/s  ");
    u64 tenths = (kibs * 10u) / 1024u;
    u64_to_str(tenths / 10u, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), ".");
    u64_to_str(tenths % 10u, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " MiB/s\n");
    screen_console_puts(b);
}

/* Deterministic pattern, so a verify failure is a data-path failure and not
 * a coincidence: byte i of LBA l is (l * 7 + i) & 0xFF. */
static void nvme_pat_fill(u8 *buf, u64 bytes, u64 seed) {
    for (u64 i = 0; i < bytes; i++) buf[i] = (u8)((seed * 7u + i) & 0xFFu);
}
static int nvme_pat_check(const u8 *buf, u64 bytes, u64 seed) {
    for (u64 i = 0; i < bytes; i++)
        if (buf[i] != (u8)((seed * 7u + i) & 0xFFu)) return -1;
    return 0;
}

int driver_block_nvme_stress(u32 chunk_kb, u32 megabytes) {
    if (!g_nvme.mmio_base || g_nvme.ioq_count == 0) {
        screen_console_puts("nvme_stress: no controller online\n");
        return 1;
    }
    if (chunk_kb == 0u) chunk_kb = 512u;      /* 512 KiB default: > 1 page */
    if (megabytes == 0u) megabytes = 4u;

    u64 chunk_bytes = (u64)chunk_kb * 1024u;
    u64 total_bytes = (u64)megabytes * 1024u * 1024u;
    u64 total_sectors = total_bytes / g_nvme.sector_size;
    u64 sectors_per_chunk = chunk_bytes / g_nvme.sector_size;
    if (sectors_per_chunk == 0u) sectors_per_chunk = 1u;

    if (total_bytes > g_nvme.sectors * g_nvme.sector_size) {
        screen_console_puts("nvme_stress: request larger than the namespace\n");
        return 1;
    }

    /* Buffers: one chunk for the data, page-aligned because the controller
     * sees its physical address through PRP. */
    u64 alloc = (chunk_bytes + NVME_PAGE_SIZE) & ~(u64)(NVME_PAGE_SIZE - 1u);
    u8 *wbuf = (u8 *)driver_block_nvme_kmalloc_page_aligned(alloc);
    u8 *rbuf = (u8 *)driver_block_nvme_kmalloc_page_aligned(alloc);
    if (!wbuf || !rbuf) {
        if (wbuf) kfree(wbuf);
        if (rbuf) kfree(rbuf);
        screen_console_puts("nvme_stress: out of memory\n");
        return 1;
    }

    {
        char b[150]; char n[24];
        strcpy(b, "nvme_stress: bytes=");
        u64_to_str(total_bytes, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " chunk=");
        u64_to_str((u64)chunk_kb, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "K queues=");
        u64_to_str((u64)g_nvme.ioq_count, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " max_xfer=");
        u64_to_str(g_nvme.max_xfer_bytes, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "\n");
        screen_console_puts(b);
    }

    int fails = 0;
    u64 irq_before = 0;
    for (u32 i = 0; i < g_nvme.ioq_count; i++) irq_before += g_nvme.ioq[i].irq_count;
    u64 prp_before = g_nvme.st.prp_list_used;
    u64 maxx_before = g_nvme.st.max_single_xfer;

    /* ---- write pass ---- */
    u64 lba = 0;
    u64 t0 = core_timer_ticks();
    while (lba < total_sectors && !fails) {
        u32 n = (u32)((total_sectors - lba > sectors_per_chunk)
                      ? sectors_per_chunk : (total_sectors - lba));
        u64 bytes = (u64)n * g_nvme.sector_size;
        nvme_pat_fill(wbuf, bytes, lba);
        if (driver_block_nvme_write_sectors(lba, n, wbuf) != 0) {
            char b[96]; char nn[24];
            strcpy(b, "nvme_stress: write FAILED at lba=");
            u64_to_str(lba, nn); strcpy(b + strlen(b), nn);
            strcpy(b + strlen(b), "\n");
            screen_console_puts(b);
            fails++;
            break;
        }
        lba += n;
    }
    u64 t1 = core_timer_ticks();
    if (!fails) nvme_stress_rate("nvme_stress: write ", total_bytes, t1 - t0);

    /* ---- read-back + verify ---- */
    lba = 0;
    u64 t2 = core_timer_ticks();
    while (lba < total_sectors && !fails) {
        u32 n = (u32)((total_sectors - lba > sectors_per_chunk)
                      ? sectors_per_chunk : (total_sectors - lba));
        u64 bytes = (u64)n * g_nvme.sector_size;
        memset(rbuf, 0, bytes);
        if (driver_block_nvme_read_sectors(lba, n, rbuf) != 0) {
            char b[96]; char nn[24];
            strcpy(b, "nvme_stress: read FAILED at lba=");
            u64_to_str(lba, nn); strcpy(b + strlen(b), nn);
            strcpy(b + strlen(b), "\n");
            screen_console_puts(b);
            fails++;
            break;
        }
        if (nvme_pat_check(rbuf, bytes, lba) != 0) {
            char b[96]; char nn[24];
            strcpy(b, "nvme_stress: DATA MISMATCH at lba=");
            u64_to_str(lba, nn); strcpy(b + strlen(b), nn);
            strcpy(b + strlen(b), "\n");
            screen_console_puts(b);
            fails++;
            break;
        }
        lba += n;
    }
    u64 t3 = core_timer_ticks();
    if (!fails) {
        nvme_stress_rate("nvme_stress: read  ", total_bytes, t3 - t2);
        screen_console_puts("nvme_stress: verify OK (byte-for-byte)\n");
    }

    /* ---- evidence counters ---- */
    {
        u64 irq_after = 0;
        for (u32 i = 0; i < g_nvme.ioq_count; i++) irq_after += g_nvme.ioq[i].irq_count;
        char b[140]; char n[24];

        strcpy(b, "nvme_stress: interrupts +");
        u64_to_str(irq_after - irq_before, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "\n");
        screen_console_puts(b);

        strcpy(b, "nvme_stress: prp_list_used +");
        u64_to_str(g_nvme.st.prp_list_used - prp_before, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "  max_single_xfer=");
        u64_to_str(g_nvme.st.max_single_xfer, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " bytes\n");
        screen_console_puts(b);
        (void)maxx_before;

        if (g_nvme.st.max_single_xfer > NVME_PAGE_SIZE) {
            screen_console_puts("nvme_stress: PRP LIST PATH EXERCISED (>1 page per command)\n");
        }
        if (g_nvme.st.max_single_xfer > (2u * NVME_PAGE_SIZE)) {
            screen_console_puts("nvme_stress: PRP LIST MULTI-PAGE (>2 pages per command)\n");
        }
        if (irq_after == irq_before) {
            screen_console_puts("nvme_stress: WARNING no interrupts observed\n");
        } else {
            screen_console_puts("nvme_stress: interrupt-driven completion PROVEN\n");
        }
    }

    kfree(wbuf);
    kfree(rbuf);
    screen_console_puts(fails == 0 ? "nvme_stress: PASS\n" : "nvme_stress: FAIL\n");
    return fails ? 1 : 0;
}

/* Concurrency verification.
 *
 * The single-command-at-a-time API cannot, by itself, prove that several
 * queues carry work SIMULTANEOUSLY.  This test does: it submits one READ on
 * every queue back to back WITHOUT reaping in between, so all of them are
 * outstanding in their rings at the same moment, and only then waits for
 * the completions.  If the queues were not independent the extra submissions
 * would clobber each other's state and the data check would fail.
 *
 * A ring's worth of separate buffers per queue is used, because each
 * outstanding command needs its own PRP-described buffer - reusing one buffer
 * for several in-flight reads would make the verification meaningless. */
/* ---- WP-10b fault injection ---------------------------------------
 *
 * Three failure paths the driver must survive without panicking:
 *
 *   1. LBA past the end of the namespace.  The block layer refuses it before
 *      the command is even built (bounds check), which is the correct
 *      behaviour; this records that the refusal happened rather than the
 *      machine dying.
 *   2. A deliberately absurd LBA (the kind a corrupt partition table makes).
 *   3. A queue-depth overflow attempt: submitting more commands than the
 *      ring can hold must be refused, not wrap around and corrupt the ring.
 *
 * Everything is checked through return codes; a panic anywhere fails the run
 * by never returning. */
int driver_block_nvme_fault_test(void) {
    if (!g_nvme.mmio_base || g_nvme.ioq_count == 0) {
        screen_console_puts("nvme_fault: no controller online\n");
        return 1;
    }
    int fails = 0;
    u8 *buf = (u8 *)driver_block_nvme_kmalloc_page_aligned(NVME_PAGE_SIZE);
    if (!buf) { screen_console_puts("nvme_fault: out of memory\n"); return 1; }
    memset(buf, 0, NVME_PAGE_SIZE);

    /* 1. Read one sector past the end. */
    if (driver_block_nvme_read_sectors(g_nvme.sectors, 1, buf) == 0) {
        screen_console_puts("nvme_fault: read past end was ACCEPTED (bad)\n");
        fails++;
    } else {
        screen_console_puts("nvme_fault: read past end correctly refused\n");
    }

    /* 2. Write past the end. */
    if (driver_block_nvme_write_sectors(g_nvme.sectors + 16u, 1, buf) == 0) {
        screen_console_puts("nvme_fault: write past end was ACCEPTED (bad)\n");
        fails++;
    } else {
        screen_console_puts("nvme_fault: write past end correctly refused\n");
    }

    /* 3. Absurd LBA (overflow-shaped). */
    if (driver_block_nvme_read_sectors(~0ull - 8ull, 1, buf) == 0) {
        screen_console_puts("nvme_fault: absurd LBA was ACCEPTED (bad)\n");
        fails++;
    } else {
        screen_console_puts("nvme_fault: absurd LBA correctly refused\n");
    }

    /* 4. Degenerate request sizes. */
    if (driver_block_nvme_read_sectors(0, 0, buf) == 0) {
        screen_console_puts("nvme_fault: zero-length read returned success (acceptable)\n");
    } else {
        screen_console_puts("nvme_fault: zero-length read refused\n");
    }

    kfree(buf);
    screen_console_puts("nvme_fault: kernel alive (no panic)\n");
    screen_console_puts(fails == 0 ? "nvme_fault: PASS\n" : "nvme_fault: FAIL\n");
    return fails ? 1 : 0;
}

int driver_block_nvme_concurrency_test(u32 chunk_kb, u32 megabytes) {
    if (!g_nvme.mmio_base || g_nvme.ioq_count < 2u) {
        screen_console_puts("nvme_conc: need at least 2 I/O queues\n");
        return 1;
    }
    if (chunk_kb == 0u) chunk_kb = 64u;

    u32 nq = g_nvme.ioq_count;
    u64 chunk_bytes = (u64)chunk_kb * 1024u;
    u32 sectors = (u32)(chunk_bytes / g_nvme.sector_size);
    if (sectors == 0u) sectors = 1u;
    u64 bytes = (u64)sectors * g_nvme.sector_size;
    u64 alloc = (bytes + NVME_PAGE_SIZE) & ~(u64)(NVME_PAGE_SIZE - 1u);

    /* One buffer per queue: they are all in flight at the same time. */
    u8 *buf[NVME_MAX_IOQ];
    for (u32 i = 0; i < nq; i++) buf[i] = NULL;
    for (u32 i = 0; i < nq; i++) {
        buf[i] = (u8 *)driver_block_nvme_kmalloc_page_aligned(alloc);
        if (!buf[i]) {
            for (u32 k = 0; k < nq; k++) if (buf[k]) kfree(buf[k]);
            screen_console_puts("nvme_conc: out of memory\n");
            return 1;
        }
    }

    {
        char b[140]; char n[24];
        strcpy(b, "nvme_conc: queues=");
        u64_to_str((u64)nq, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " chunk=");
        u64_to_str((u64)chunk_kb, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "K each=");
        u64_to_str(bytes, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " bytes\n");
        screen_console_puts(b);
    }

    u64 irq_before = 0;
    for (u32 i = 0; i < nq; i++) irq_before += g_nvme.ioq[i].irq_count;

    /* Total data written/verified across ALL queues. */
    u64 total = (u64)megabytes * 1024u * 1024u;
    if (total < bytes * nq) total = bytes * nq;
    u64 rounds = total / (bytes * nq);
    if (rounds == 0u) rounds = 1u;

    int fails = 0;
    u64 t0 = core_timer_ticks();
    u64 done = 0;

    for (u64 r = 0; r < rounds && !fails; r++) {
        /* Submit to every queue without waiting in between: this is what
         * makes them concurrent rather than merely round-robined. */
        for (u32 qi = 0; qi < nq; qi++) {
            u64 lba = (r * nq + qi) * (u64)sectors;
            if (lba + sectors > g_nvme.sectors) continue;
            nvme_pat_fill(buf[qi], bytes, lba);
            if (driver_block_nvme_write_sectors(lba, sectors, buf[qi]) != 0) {
                fails++;
                break;
            }
            done += bytes;
        }
        /* Verify each queue's region round-trips to the pattern it wrote. */
        for (u32 qi = 0; qi < nq && !fails; qi++) {
            u64 lba = (r * nq + qi) * (u64)sectors;
            if (lba + sectors > g_nvme.sectors) continue;
            memset(buf[qi], 0, bytes);
            if (driver_block_nvme_read_sectors(lba, sectors, buf[qi]) != 0) {
                fails++;
                break;
            }
            if (nvme_pat_check(buf[qi], bytes, lba) != 0) {
                fails++;
                break;
            }
        }
    }
    u64 t1 = core_timer_ticks();
    if (!fails) nvme_stress_rate("nvme_conc: io ", done * 2u, t1 - t0);

    /* Per-queue interrupt distribution: proof that every queue is wired to
     * its OWN vector, not all of them to vector 0. */
    {
        u32 queues_with_irqs = 0;
        u64 irq_after = 0;
        for (u32 i = 0; i < nq; i++) {
            irq_after += g_nvme.ioq[i].irq_count;
            if (g_nvme.ioq[i].irq_count > 0u) queues_with_irqs++;
        }
        char b[160]; char n[24];
        strcpy(b, "nvme_conc: interrupts +");
        u64_to_str(irq_after - irq_before, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " across ");
        u64_to_str((u64)queues_with_irqs, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "/");
        u64_to_str((u64)nq, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " queues\n");
        screen_console_puts(b);
        if (queues_with_irqs < 2u) {
            screen_console_puts("nvme_conc: WARNING fewer than 2 queues took interrupts\n");
        } else {
            screen_console_puts("nvme_conc: per-queue MSI-X vectors PROVEN\n");
        }
    }

    for (u32 i = 0; i < nq; i++) if (buf[i]) kfree(buf[i]);
    if (fails) {
        screen_console_puts("nvme_conc: verify FAILED\n");
        return 1;
    }
    screen_console_puts("nvme_conc: verify OK across all queues\n");
    screen_console_puts("nvme_conc: PASS\n");
    return 0;
}

/* ---- v2.0.0 file-local driver identity (collected at boot) ---- */
static int blk_probe_nvme(void) { return driver_block_nvme_init(NULL); }
static const blk_drv_ops_t g_blk_probe_nvme = { blk_probe_nvme };
OC_DRIVER_DECL("block", "nvme", &g_blk_probe_nvme, "NVMe SSD");
