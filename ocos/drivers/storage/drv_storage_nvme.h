/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-07 / WP-10a
 * File: drivers/block/driver_block_nvme.h
 * Purpose: NVMe PCI driver - public init entry point + WP-10a additions.
 *
 * Probes for an NVMe controller (PCI class 0x010802).  If found, brings
 * the controller online, creates the admin queue pair plus multiple I/O
 * queue pairs (WP-10a: 2, both fully working), performs Identify
 * Namespace to read capacity/sector size, and registers a single block
 * device ("nvme0") with the blk layer.
 *
 * WP-10a additions:
 *   driver_block_nvme_print_state()  - controller/queue report for the `nvme` command
 *   driver_block_nvme_num_io_queues() - how many I/O queue pairs are live
 *   driver_block_nvme_blk_index()     - blk layer index of the nvme0 device
 *   device Flush (opcode 0x0A) wired into the driver_block_flush() path
 */
#ifndef OC_NVME_H
#define OC_NVME_H

#include "drv_bus_pci.h"

/* WP-10a L1 extension interface: initialize an NVMe controller.
 *
 * pdev != NULL : bring up exactly that PCI function (class 0x010802).
 * pdev == NULL : probe the PCI bus and initialize the first NVMe
 *                controller found (the kmain boot path).
 *
 * Returns 0 when a controller was brought online, 1 when no controller
 * was found (pdev == NULL only), -1 on error or a non-NVMe pdev. */
int driver_block_nvme_init(driver_pci_dev_t *pdev);

/* WP-10a: print controller + I/O queue state (for the `nvme` command). */
void driver_block_nvme_print_state(void);

/* WP-10a: number of live I/O queue pairs (>= 1 when a device exists). */
int driver_block_nvme_num_io_queues(void);

/* WP-10a: blk-layer device index of "nvme0", or -1 if absent. */
int driver_block_nvme_blk_index(void);

/* ---- WP-10b status query interface (spec section 7) ----------------
 *
 * Machine-readable form of the controller/queue state, for the
 * `nvme_status` command and for scripts.  Includes the counters that make
 * the PRP-List and multi-queue claims checkable: how many commands needed a
 * PRP List, the largest single-command transfer actually issued, and the
 * MSI-X interrupt count. */
typedef struct {
    u64 mmio_base;
    u32 mqes;              /* CAP.MQES (0's-based)                      */
    u32 dstrd;
    u32 mdts;              /* Identify Controller byte 77; 0 = unlimited */
    u64 max_xfer_bytes;    /* effective per-command ceiling             */
    u32 sector_size;
    u64 sectors;           /* namespace size in LBAs                    */
    u32 ioq_count;         /* live I/O queue pairs                      */
    u32 prp_list_pages;    /* PRP list pages the driver can chain       */
    u64 prp_reach_bytes;   /* largest transfer the PRP machinery covers */

    /* Statistics. */
    u64 reads, writes, flushes;
    u64 bytes_read, bytes_written;
    u64 prp_list_used;     /* commands that required a PRP List          */
    u64 max_single_xfer;   /* largest single-command transfer (bytes)    */
    u64 errors, timeouts;
    u64 irq_total;         /* MSI-X interrupts taken (all queues)        */
} nvme_ctrl_status_t;

typedef struct {
    u16 qid;
    u16 qsize;
    u16 sq_tail, cq_head;
    u8  irq_mode;          /* 0 none, 1 MSI-X                           */
    int irq_vector;        /* -1 when polled                            */
    u32 irq_count;         /* interrupts serviced on this queue          */
    u32 completions;       /* CQEs harvested in interrupt context        */
} nvme_queue_status_t;

/* Fill `out` with the controller state.  0 on success, -1 when no
 * controller is online. */
int driver_block_nvme_get_status(nvme_ctrl_status_t *out);

/* Fill `out` with queue `idx` (0-based).  0 on success, -1 when the index
 * is out of range. */
int driver_block_nvme_get_queue_status(int idx, nvme_queue_status_t *out);

/* ---- WP-10b stress / verification hooks ---------------------------
 *
 * driver_block_nvme_stress():
 *   Walks the whole device in `chunk_kb` pieces, writing a deterministic
 *   pattern and verifying it on read-back.  Every piece is ONE command, so
 *   a chunk larger than one page proves the PRP List path, and a chunk
 *   larger than 1 MiB proves it across chained list pages.  Reports
 *   throughput, PRP-List usage, interrupt count and a byte-for-byte verify
 *   verdict.  Returns 0 on success.
 *
 * driver_block_nvme_concurrency_test():
 *   Issues commands on EVERY queue back to back (without draining between
 *   them) and then reaps them, so several commands are genuinely in flight
 *   on different queues at the same time.  Verifies each one's data and
 *   reports how many queues participated.
 */
int driver_block_nvme_stress(u32 chunk_kb, u32 megabytes);
int driver_block_nvme_concurrency_test(u32 chunk_kb, u32 megabytes);

/* WP-10b: out-of-range / degenerate-request fault injection.  Returns 0
 * when every illegal request was refused cleanly and the kernel survived. */
int driver_block_nvme_fault_test(void);

#endif /* OC_NVME_H */
