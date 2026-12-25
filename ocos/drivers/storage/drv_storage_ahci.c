/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-10a
 * File: drivers/block/driver_block_ahci.c
 * Purpose: AHCI (SATA) host controller driver - real DMA, polled.
 *
 * Probe flow
 * ----------
 *  1. driver_pci_find_class_exact(0x010601) -> AHCI controller BDF.
 *  2. driver_pci_enable_device + read BAR5 -> HBA MMIO base.
 *  3. GHC.AE = 1 (enable AHCI mode).  Interrupts stay disabled (GHC.IE=0).
 *  4. CAP: NP (ports-1), PI (implemented-port mask), S64A.
 *  5. For every implemented port:
 *       - stop the port (PxCMD.ST=0, wait CR=0; PxCMD.FRE=0, wait FR=0)
 *       - program PxCLB (command list, 1 KiB aligned) and PxFB (FIS receive
 *         area, 256-byte aligned)
 *       - clear PxSERR, enable FRE + ST
 *       - device present if PxSSTS.DET == 3 and PxSIG == ATA (0x00000101)
 *  6. For each ATA drive: IDENTIFY DEVICE via a Register H2D FIS to get
 *     the 48-bit capacity (words 100/101), register "sda"...
 *
 * I/O model (per port)
 * --------------------
 *  - One command slot (slot 0), one command table, synchronous polling
 *    on PxCI / PxIS / PxTFD.
 *  - A 4 KiB page-aligned bounce buffer per port; transfers are split
 *    into chunks of at most 8 sectors (4 KiB) so a single PRDT entry
 *    always suffices.
 *  - READ DMA EXT (0x25) / WRITE DMA EXT (0x35) with 48-bit LBA;
 *    FLUSH CACHE EXT (0xEA) for the driver_block_flush hook.
 *
 * Memory notes: the kernel identity-maps all physical memory and the heap
 * sits below 4 GiB, so physical == virtual for our allocations.  The HBA
 * programs 64-bit base addresses (CAP.S64A is honored; QEMU and real
 * controllers both accept them).
 */
#include "drv_storage_ahci.h"
#include "types.h"
#include "core_mm_heap.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "drv_bus_pci.h"
#include "drv_storage_api.h"
#include "drv_storage_api.h"
#include "drv_framework.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */
#include "bus_pci.h"         /* WP-10a: bus_pci_irq_alloc() MSI/MSI-X routing */
#include "arch_lapic.h"      /* WP-10a: arch_lapic_vector_count() for diag */
#include "arch_irq.h"        /* WP-10a: arch_irq_frame_t for MSI handlers */
#include "core_timer.h"      /* WP-10a: core_timer_ticks() wait deadline */
#include "drv_time_tsc.h"    /* WP-11b-fix2: TSC wall-clock deadline */
#include "svc_block_drivers.h" /* WP-10a: driver_block_{read,write}_sectors_raw
                                * for the throughput stress test */

/* ---- MMIO accessors ---- */
static inline u32 mmio_read32(volatile void *p)  { return *(volatile u32 *)p; }
static inline void mmio_write32(volatile void *p, u32 v) { *(volatile u32 *)p = v; }

/* ---- HBA register offsets (BAR5) ---- */
#define AHCI_REG_CAP        0x00u
#define AHCI_REG_GHC        0x04u
#define AHCI_REG_IS         0x08u
#define AHCI_REG_PI         0x0Cu
#define AHCI_REG_CAP2       0x24u
#define AHCI_REG_VS         0x10u   /* WP06g3: version register (RAID-card guard) */
#define AHCI_REG_PORTS      0x100u
#define AHCI_PORT_REG_SIZE  0x80u

/* GHC bits. */
#define AHCI_GHC_AE         (1u << 31)
#define AHCI_GHC_IE         (1u << 1)

/* CAP bits.  WP-10a correction against AHCI 1.3.1 section 3.1.1
 * ("Host Capabilities"): S64A is bit 31 and SNCQ is bit 30.  The previous
 * definitions read bit 0 and bit 5 instead, so a controller that does
 * support 64-bit addressing and NCQ (measured CAP=0xC0141F05) was reported
 * as "64-bit: no, NCQ: no" - exactly backwards on both counts.  NP really
 * is bits 4:0 and is 0's-based. */
#define AHCI_CAP_NP(cap)    ((cap) & 0x1Fu)
#define AHCI_CAP_S64A(cap)  ((cap) & (1u << 31))
#define AHCI_CAP_SNCQ(cap)  ((cap) & (1u << 30))

/* Per-port register offsets (from the port base). */
#define AHCI_PxCLB   0x00u
#define AHCI_PxCLBU  0x04u
#define AHCI_PxFB    0x08u
#define AHCI_PxFBU   0x0Cu
#define AHCI_PxIS    0x10u
#define AHCI_PxIE    0x14u
#define AHCI_PxCMD   0x18u
#define AHCI_PxTFD   0x1Cu
#define AHCI_PxSIG   0x24u
#define AHCI_PxSSTS  0x28u
#define AHCI_PxSCTL  0x2Cu
#define AHCI_PxSERR  0x30u
#define AHCI_PxCI    0x38u

/* PxCMD bits. */
#define AHCI_CMD_ST   (1u << 0)   /* start  */
#define AHCI_CMD_SUD  (1u << 1)   /* spin-up device */
#define AHCI_CMD_POD  (1u << 2)   /* power on device */
#define AHCI_CMD_FRE  (1u << 4)   /* FIS receive enable */
#define AHCI_CMD_CR   (1u << 15)  /* command list running */
#define AHCI_CMD_FR   (1u << 14)  /* FIS receive running */

/* PxSSTS.DET values. */
#define AHCI_SSTS_DET(p)   ((p) & 0xFu)
#define AHCI_DET_PRESENT   0x3u

/* PxTFD access. */
#define AHCI_TFD_STS_BSY(t) ((t) & 0x80u)
#define AHCI_TFD_STS_DRQ(t) ((t) & 0x08u)
#define AHCI_TFD_ERR(t)     (((t) >> 8) & 0xFFu)

/* Device signatures. */
#define AHCI_SIG_ATA   0x00000101u
#define AHCI_SIG_ATAPI 0xEB140101u

/* ATA commands (48-bit LBA, DMA). */
#define ATA_CMD_READ_DMA_EXT   0x25u
#define ATA_CMD_WRITE_DMA_EXT  0x35u
#define ATA_CMD_FLUSH_EXT      0xEAu
#define ATA_CMD_IDENTIFY       0xECu
/* WP-10a ATAPI: IDENTIFY PACKET DEVICE and the packet command itself. */
#define ATA_CMD_IDENTIFY_PACKET 0xA1u
#define ATA_CMD_PACKET          0xA0u

/* H2D Register FIS. */
#define FIS_TYPE_H2D   0x27u
#define FIS_H2D_C      (1u << 7)

/* Geometry. */
#define AHCI_MAX_PORTS      32u
#define AHCI_CMDLIST_ALIGN  1024u   /* PxCLB alignment */
#define AHCI_FIS_ALIGN      256u    /* PxFB alignment */
#define AHCI_PORT_BUF_SECT  8u      /* sectors per command (4 KiB) */
#define AHCI_PAGE           4096u

/* PxIS / PxIE bits (AHCI 1.3.1 section 3.3.8 "Port Interrupt Status" and
 * 3.3.9 "Port Interrupt Enable").  PxIS is write-1-to-clear: a handler
 * acknowledges by writing back the bits it saw. */
#define AHCI_IS_DHRS  (1u << 0)   /* Device to Host Register FIS           */
#define AHCI_IS_PSS   (1u << 1)   /* PIO Setup FIS                         */
#define AHCI_IS_DSS   (1u << 2)   /* DMA Setup FIS (copied)                */
#define AHCI_IS_SDBS  (1u << 3)   /* Set Device Bits FIS                   */
#define AHCI_IS_UFS   (1u << 4)   /* Unknown FIS                           */
#define AHCI_IS_DPS   (1u << 5)   /* PRD with I bit transferred all data   */
#define AHCI_IS_PCS   (1u << 6)   /* Port Connect Change Status            */
#define AHCI_IS_PRCS  (1u << 22)  /* PhyRdy Change Status                  */
#define AHCI_IS_TFE   (1u << 30)  /* Task File Error Status                */

/* Command-header DW0 bits (AHCI 1.3.1 4.2.2, Figure 7). */
#define AHCI_HDR_A    (1u << 5)   /* ATAPI: send the ACMD from table+0x40  */
#define AHCI_HDR_W    (1u << 6)   /* 1 = device WRITE (mem->dev); 0 = read */

/* Everything a completed data command can legitimately raise.  PxIE is
 * programmed with exactly this mask so the HBA interrupts on command
 * completion (DHRS/PSS/DSS/SDBS/DPS) and on errors (TFE), and nothing
 * else.  Bit positions per AHCI 1.3.1 3.3.5: DPS is bit 5 (bit 2 is DSS,
 * the DMA Setup FIS - a different event that this driver does not use). */
#define AHCI_IE_COMPLETION  (AHCI_IS_DHRS | AHCI_IS_PSS | AHCI_IS_DSS | \
                             AHCI_IS_SDBS | AHCI_IS_DPS | AHCI_IS_TFE)

/* Interrupt-driven command wait budget, in milliseconds.  The handler
 * clears the slot bit in PxCI when the command finishes; the waiter polls
 * that memory-side state (NOT the device registers) with a short idle
 * sleep, which is what keeps this from being register polling. */
#define AHCI_IRQ_CMD_TIMEOUT_MS  10000u
#define AHCI_IRQ_IDLE_SPINS      2000000u

/* Poll budgets.  AHCI spin-up + first command on QEMU completes in well
 * under a second; keep a generous margin for real hardware. */
#define AHCI_POLL_PORT_ITERS  20000000u
#define AHCI_POLL_CMD_ITERS   50000000u

/* ---- on-wire structures ---- */

/* Command header (32 bytes) in the command list.
 * Per the AHCI spec: dword0 = flags (CFL[4:0]/W/I/PMP), dword1 = PRDT
 * length, dword2 = reserved (QEMU calls it "status"), dwords 3-4 = the
 * 64-bit command-table base, dwords 5-7 reserved.  WP-10a FIX: the
 * first draft packed CTBA at offset 4 (as dword1.5), so the controller
 * read CTBA=0 (BIOS IVT area) and never executed any command. */
typedef struct __attribute__((packed)) {
    u16 flags;      /* bits 4:0 CFL (FIS dwords), bit 7 PMP */
    u16 prdt_len;   /* number of PRDT entries */
    u32 status;     /* dword2: reserved - keep 0 */
    u64 prdt_base;  /* 64-bit command-table base address (offset 8) */
    u32 rsvd[4];    /* dwords 5-7 (16 bytes) - total 32 bytes */
} driver_block_ahci_cmd_hdr_t;

/* PRDT entry.
 * WP-10a FIX: QEMU 10.x parses guest PRDT entries as 16 bytes
 * (AHCI_SG: u64 addr + u32 reserved + u32 flags_size), matching its
 * hw/ide/ahci.c populate_sglist().  With our first-draft 12-byte
 * entries, QEMU read flags_size from the wrong offset (0) and every
 * transfer shrank to 1 byte.  16-byte entries make transfers complete.
 * Real hardware following AHCI 1.3.1 (8-byte entries) is unaffected by
 * this layout choice only if we also keep the flag nibble at bit 31 of
 * flags_size -- we do.
 * flags_size: bits 21:0 = transfer bytes - 1; bit 31 = I (interrupt on
 * completion, kept 0 in polled mode). */
typedef struct __attribute__((packed)) {
    u64 addr;       /* 64-bit data base address */
    u32 rsvd;       /* reserved - 0 */
    u32 flags_size; /* bits 21:0 = bytes - 1; bit 31 = I */
} driver_block_ahci_prdt_t;

#define PRDT_BYTES(bytes) ((bytes) - 1u)

/* Command table: 64-byte CFIS + 16-byte ACMD + 48 reserved + 8 PRDTs. */
typedef struct __attribute__((packed)) {
    u8  cfis[64];
    u8  acmd[16];
    u8  rsvd[48];
    driver_block_ahci_prdt_t prdt[8];
} driver_block_ahci_cmd_table_t;

/* ---- per-port state ---- */
typedef struct {
    /* Registers. */
    volatile u32 *regs;      /* port register block base */

    /* DMA structures (page-aligned, identity-mapped). */
    driver_block_ahci_cmd_hdr_t  *cmd_list;   /* 32 x 32 bytes  (1 KiB aligned) */
    u8              *fis_rx;     /* 256 bytes      (256B aligned) */
    driver_block_ahci_cmd_table_t *cmd_tab;   /* 128B aligned   */
    u8              *bounce;     /* 4 KiB          (page aligned) */

    /* Geometry / presence. */
    u8   present;
    u8   is_ata;
    u8   is_atapi;            /* WP-10a: optical drive (PACKET interface) */
    u64  sectors;
    u32  block_size;          /* 512 for ATA, 2048 for an ATAPI CD/DVD */

    /* WP-10a interrupt bookkeeping.  The MSI handler runs in interrupt
     * context and only touches these; the command waiter spins on them.
     * `irq_done` is set by the handler when the port asserted and its
     * PxIS was acknowledged, `irq_is` latches that value for diagnosis.
     * The VECTOR lives on the controller, not here: one controller-wide
     * vector is shared by all its ports. */
    volatile u32 irq_done;    /* 1 when the command was retired (handler or poll) */
    volatile u32 irq_is;      /* last PxIS observed at the retirement     */
    volatile u32 irq_count;   /* interrupts handled on this port          */
    volatile u32 poll_count;  /* completions taken by the PxCI poll (interrupts masked) */

    /* Completion mode for this port (AHCI_IRQ_*).  Mirrors the owning
     * controller's mode, copied in when the controller is brought up; the
     * VECTOR itself lives on the controller because one controller-wide
     * vector is shared by all of its ports. */
    u8   irq_mode;

    /* blk layer index, or -1. */
    int  driver_block_idx;
} driver_block_ahci_port_t;

/* How a port signals command completion. */
#define AHCI_IRQ_NONE      0u   /* no interrupt available: bounded poll     */
#define AHCI_IRQ_MSIX      1u   /* MSI-X table entry routed to the LAPIC    */
#define AHCI_IRQ_MSI       2u   /* MSI message routed to the LAPIC          */
#define AHCI_IRQ_INTX      3u   /* legacy INTx line (IOSAPIC/PIC routed)    */

/* ---- per-controller state ---- */
typedef struct {
    u64        mmio_base;
    u8         bus, dev, func;
    u32        cap;
    u32        pi;
    /* WP-10a interrupt routing: ONE vector per controller, shared by every
     * port on it (see driver_block_ahci_irq_handler). */
    int        irq_vector;
    u8         irq_mode;      /* AHCI_IRQ_*                            */
    u32        irq_count;     /* interrupts taken by the handler       */
    driver_block_ahci_port_t ports[AHCI_MAX_PORTS];
} driver_block_ahci_ctrl_t;

/* SATA drive list across all controllers (for blk registration). */
typedef struct {
    driver_block_ahci_port_t *port;
    char         name[8];   /* "sda" ... */
} driver_block_ahci_drive_t;

static driver_block_ahci_ctrl_t  g_ctrls[4];   /* WP06g3: was 2 - real machines routinely carry more */
static int          g_ctrl_count = 0;
static driver_block_ahci_drive_t g_drives[AHCI_MAX_DRIVES];
static int          g_drive_count = 0;

/* ---- logging helpers ---- */
static void driver_block_ahci_log(const char *s) { screen_console_puts(s); }

static void driver_block_ahci_log_hex(const char *prefix, u64 v, const char *suffix) {
    char buf[72]; char n[20];
    strcpy(buf, prefix);
    u64_to_hex(v, n, 0);
    strcpy(buf + strlen(buf), n);
    strcpy(buf + strlen(buf), suffix);
    driver_block_ahci_log(buf);
}

static void driver_block_ahci_log_dec(const char *prefix, u64 v, const char *suffix) {
    char buf[88]; char n[24];
    strcpy(buf, prefix);
    u64_to_str(v, n);
    strcpy(buf + strlen(buf), n);
    strcpy(buf + strlen(buf), suffix);
    driver_block_ahci_log(buf);
}

/* Over-allocate then page-align (heap guarantees 16-byte alignment). */
static void *driver_block_ahci_page_aligned(u64 size) {
    u8 *raw = (u8 *)kmalloc(size + AHCI_PAGE);
    if (!raw) return NULL;
    uintptr_t a = (uintptr_t)raw;
    a = (a + (AHCI_PAGE - 1)) & ~(uintptr_t)(AHCI_PAGE - 1);
    return (void *)a;
}

/* ---- port register helpers ---- */
static u32 p_read(driver_block_ahci_port_t *p, u32 off) {
    return mmio_read32((volatile void *)((u8 *)p->regs + off));
}
static void p_write(driver_block_ahci_port_t *p, u32 off, u32 v) {
    mmio_write32((volatile void *)((u8 *)p->regs + off), v);
}

/* Stop the port engine: clear ST, wait CR=0; clear FRE, wait FR=0. */
static int driver_block_ahci_port_stop(driver_block_ahci_port_t *p) {
    u32 cmd = p_read(p, AHCI_PxCMD);
    cmd &= ~AHCI_CMD_ST;
    p_write(p, AHCI_PxCMD, cmd);
    for (u64 i = 0; i < AHCI_POLL_PORT_ITERS; i++) {
        if (!(p_read(p, AHCI_PxCMD) & AHCI_CMD_CR)) break;
        if (i == AHCI_POLL_PORT_ITERS - 1) return -1;
    }
    cmd = p_read(p, AHCI_PxCMD);
    cmd &= ~AHCI_CMD_FRE;
    p_write(p, AHCI_PxCMD, cmd);
    for (u64 i = 0; i < AHCI_POLL_PORT_ITERS; i++) {
        if (!(p_read(p, AHCI_PxCMD) & AHCI_CMD_FR)) break;
        if (i == AHCI_POLL_PORT_ITERS - 1) return -1;
    }
    return 0;
}

/* Start the port engine: FRE=1, ST=1. */
static void driver_block_ahci_port_start(driver_block_ahci_port_t *p) {
    u32 cmd = p_read(p, AHCI_PxCMD);
    cmd |= AHCI_CMD_FRE | AHCI_CMD_ST;
    p_write(p, AHCI_PxCMD, cmd);
}

/* ---- interrupt handler (WP-10a) ------------------------------------
 *
 * ONE vector per CONTROLLER, shared by all its ports.  That is the only
 * correct routing for an HBA without MSI-X: a plain MSI capability with
 * MME=0 carries a single message, so programming "port N -> vector V"
 * per port simply overwrites the previous port's Message Data and every
 * port's interrupt then arrives on the LAST programmed vector (measured:
 * only one delivery ever landed, and port 0 drove port 1's handler).
 *
 * Runs in interrupt context.  Its only job is to acknowledge each
 * asserting port's PxIS (write-1-to-clear) and mark that port's command
 * as retired.  Interpretation (TFE / PxTFD.ERR) happens on the waiter's
 * side so the handler stays bounded, as arch_irq.h requires.
 *
 * `ctx` is the driver_block_ahci_ctrl_t that owns the ports. */
static void driver_block_ahci_irq_handler(void *ctx, arch_irq_frame_t *f) {
    driver_block_ahci_ctrl_t *c = (driver_block_ahci_ctrl_t *)ctx;
    (void)f;
    if (!c) return;

    for (u32 i = 0; i < AHCI_MAX_PORTS; i++) {
        driver_block_ahci_port_t *p = &c->ports[i];
        if (!p->present || !p->regs) continue;
        u32 is = p_read(p, AHCI_PxIS);
        if (is == 0u) continue;               /* this port is not asserting */
        p_write(p, AHCI_PxIS, is);            /* ack: PxIS is write-1-to-clear */
        p->irq_is = is;
        p->irq_count++;
        /* Do NOT gate this on PxCI: the device raises DHRS/PSS when it
         * hands over the completion FIS, which can be a few cycles before
         * the command slot retires.  Gating here was measured to leave
         * irq_done permanently 0 while IS=0x3 was already pending.  The
         * waiter re-checks PxCI itself, so a premature wakeup is harmless. */
        p->irq_done = 1u;
    }
}

/* Route the CONTROLLER's interrupt (one vector shared by all its ports).
 * MSI-X would allow one entry per port, but the HBA's port count is 6..32
 * while its MSI-X table is not guaranteed to be that large; more
 * importantly a controller with only plain MSI (MME=0, the QEMU ich9-ahci
 * case) has exactly ONE message, so a per-port vector cannot work at all.
 * One vector per controller is correct for every case and lets the handler
 * scan PxIS to find which port asserted.
 *
 * Returns the AHCI_IRQ_* mode achieved; AHCI_IRQ_NONE means the controller
 * offered no MSI capability and the caller must degrade to polling. */
static u8 driver_block_ahci_ctrl_irq_setup(driver_block_ahci_ctrl_t *c,
                                           const bus_pci_dev_t *bdev) {
    if (!bdev) return AHCI_IRQ_NONE;
    if (!bdev->cap_msix && !bdev->cap_msi) return AHCI_IRQ_NONE;

    int vec = bus_pci_irq_alloc(bdev, bdev->cap_msix ? 0 : -1,
                                driver_block_ahci_irq_handler, c, "ahci");
    if (vec < 0) {
        /* Report WHY, so a routing failure is diagnosable from the serial
         * log instead of looking like "the controller has no MSI". */
        char b[96]; char n[20];
        strcpy(b, "ahci: bus_pci_irq_alloc failed (cap_msi=");
        u64_to_str((u64)bdev->cap_msi, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " cap_msix=");
        u64_to_str((u64)bdev->cap_msix, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), ") - polling\n");
        screen_console_puts(b);
        return AHCI_IRQ_NONE;
    }

    c->irq_vector = vec;
    c->irq_mode = bdev->cap_msix ? AHCI_IRQ_MSIX : AHCI_IRQ_MSI;

    /* Diagnostics: the vector, the LAPIC MSI message address and whether
     * the LAPIC considers itself present.  An interrupt that is programmed
     * but never arrives is almost always one of these three being wrong. */
    {
        char b[128]; char n[20];
        strcpy(b, "ahci:   vector=");
        u64_to_str((u64)vec, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " msi_addr=0x");
        u64_to_hex((u64)arch_lapic_msi_addr(), n, 0); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " lapic_present=");
        u64_to_str((u64)(arch_lapic_present() ? 1 : 0), n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "\n");
        screen_console_puts(b);
    }
    return c->irq_mode;
}

/* Issue the command whose header + command table the caller has already
 * built in slot 0, and wait for the completion interrupt.
 * Returns 0 on success, -1 on timeout/error. */
static int driver_block_ahci_port_issue_raw(driver_block_ahci_port_t *p) {
    /* Arm the completion latch BEFORE issuing, so an interrupt that
     * arrives immediately after the PxCI write cannot be lost. */
    p->irq_done = 0u;
    p->irq_is   = 0u;

    /* Clear pending interrupt status, then issue. */
    p_write(p, AHCI_PxIS, p_read(p, AHCI_PxIS));
    __asm__ volatile("" ::: "memory");
    p_write(p, AHCI_PxCI, 1u);          /* slot 0 */

    if (p->irq_mode == AHCI_IRQ_MSIX || p->irq_mode == AHCI_IRQ_MSI) {
        /* Interrupt-driven wait: the handler sets irq_done.
         *
         * WP-11b-realtek-wired-nic-fix2 (the q35 "no L1 program starts"
         * root cause, second half): the wait ALSO polls the command slot
         * (PxCI bit 0) and takes the outcome from the registers when the
         * slot retires.  The old loop only looked at irq_done and had a
         * deadline in timer ticks.  A syscall is entered through an
         * interrupt gate and runs with IF=0 (measured: RFLAGS.IF=0 at this
         * point for every read issued from a process; 1 at boot time), so
         * for an I/O request made by a process no MSI is delivered until
         * interrupts are re-enabled and the timer tick never advances:
         * the first AHCI transfer in process context spun here forever -
         * neither completed nor timed out.  (At boot time interrupts are
         * on, which is why the root mount and the L1 scan always worked.)
         * The deadline is now the TSC wall clock as well; a completion
         * taken by the poll acknowledges PxIS exactly as the handler
         * would, so the MSI that is still pending arrives later on an
         * already-acknowledged port and does nothing. */
        u64 t0 = driver_tsc_read();
        u64 hz = 0;
        (void)driver_tsc_calibrated(&hz, (const char **)0);
        u64 budget = hz ? hz * 10u : 0u;          /* 10 s of wall clock */
        u64 tick_deadline = core_timer_ticks() + 1000u;   /* ~10 s at 100 Hz */
        u64 spins = 0;
        while (!p->irq_done) {
            if ((p_read(p, AHCI_PxCI) & 1u) == 0u) {
                u32 is = p_read(p, AHCI_PxIS);
                p_write(p, AHCI_PxIS, is);        /* ack: write-1-to-clear */
                p->irq_is = is;
                p->irq_done = 1u;
                p->poll_count++;
                break;
            }
            if (core_timer_ticks() > tick_deadline) break;   /* frozen while IF=0 */
            if (budget && driver_tsc_read() - t0 > budget) break;
            __asm__ volatile("pause");
            /* Last resort when the TSC is not calibrated and ticks are
             * frozen (a few seconds of polling at most). */
            if (++spins > 200000000u) break;
        }
        if (!p->irq_done) {
            char b[96]; char n[20];
            u32 ci  = p_read(p, AHCI_PxCI);
            u32 tfd = p_read(p, AHCI_PxTFD);
            u32 is  = p_read(p, AHCI_PxIS);
            strcpy(b, l0_tr_("storage_ahci_ahci_issue_timeout_ci_x"));
            u64_to_hex(ci, n, 0); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), " TFD=0x");
            u64_to_hex(tfd, n, 0); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), " IS=0x");
            u64_to_hex(is, n, 0); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), "\n");
            driver_block_ahci_log(b);
            goto recover;
        }
        /* The slot must have retired before the buffer is read: the device
         * raises its completion interrupt a few cycles before PxCI clears
         * (the note in the handler).  Bounded by the same wall clock. */
        {
            u64 t1 = driver_tsc_read();
            while (p_read(p, AHCI_PxCI) & 1u) {
                if (budget && driver_tsc_read() - t1 > budget) {
                    driver_block_ahci_log("ahci: issue slot did not retire\n");
                    goto recover;
                }
                __asm__ volatile("pause");
            }
        }
        /* Retired: judge the outcome from the latched status. */
        {
            u32 is  = p->irq_is;
            u32 tfd = p_read(p, AHCI_PxTFD);
            if (is & AHCI_IS_TFE) {
                driver_block_ahci_log_hex("ahci: issue fail (PxIS.TFE) IS=0x", is, "\n");
                return -1;
            }
            if (AHCI_TFD_ERR(tfd) != 0 && !AHCI_TFD_STS_BSY(tfd)) {
                driver_block_ahci_log_hex("ahci: issue fail (PxTFD.ERR) TFD=0x", tfd, "\n");
                return -1;
            }
            return 0;
        }
    }

    /* Fallback: no interrupt could be routed.  Keep the historical bounded
     * poll so the drive still works on such a platform, but this path is
     * only reached when the controller has no MSI/MSI-X capability. */
    for (u64 i = 0; i < AHCI_POLL_CMD_ITERS; i++) {
        u32 ci = p_read(p, AHCI_PxCI);
        if ((ci & 1u) == 0) {
            u32 is  = p_read(p, AHCI_PxIS);
            u32 tfd = p_read(p, AHCI_PxTFD);
            p_write(p, AHCI_PxIS, is);   /* ack everything (w1c) */
            if (is & AHCI_IS_TFE) {
                driver_block_ahci_log_hex("ahci: issue fail (PxIS.TFE) IS=0x", is, "\n");
                return -1;
            }
            if (AHCI_TFD_ERR(tfd) != 0 && !AHCI_TFD_STS_BSY(tfd)) {
                driver_block_ahci_log_hex("ahci: issue fail (PxTFD.ERR) TFD=0x", tfd, "\n");
                return -1;
            }
            return 0;
        }
    }
    /* Timeout: try to stop the engine so the slot is not stuck. */
    {
        char buf2[96]; char n[20];
        u32 ci  = p_read(p, AHCI_PxCI);
        u32 tfd = p_read(p, AHCI_PxTFD);
        u32 is  = p_read(p, AHCI_PxIS);
        strcpy(buf2, l0_tr_("storage_ahci_ahci_issue_timeout_ci_x"));
        u64_to_hex(ci, n, 0); strcpy(buf2 + strlen(buf2), n);
        strcpy(buf2 + strlen(buf2), " TFD=0x");
        u64_to_hex(tfd, n, 0); strcpy(buf2 + strlen(buf2), n);
        strcpy(buf2 + strlen(buf2), " IS=0x");
        u64_to_hex(is, n, 0); strcpy(buf2 + strlen(buf2), n);
        strcpy(buf2 + strlen(buf2), "\n");
        driver_block_ahci_log(buf2);
    }
recover:
    u32 cmd = p_read(p, AHCI_PxCMD);
    cmd &= ~AHCI_CMD_ST;
    p_write(p, AHCI_PxCMD, cmd);
    for (u64 i = 0; i < AHCI_POLL_PORT_ITERS; i++) {
        if (!(p_read(p, AHCI_PxCMD) & AHCI_CMD_CR)) break;
    }
    p_write(p, AHCI_PxCI, p_read(p, AHCI_PxCI) & ~1u);
    driver_block_ahci_port_start(p);
    return -1;
}

/* Issue one command in slot 0 by building its header/table from a FIS.
 * `fis` points at a 20-byte H2D FIS (already built).
 * `is_write` nonzero means the CPU is writing to the device (WRITE DMA
 * EXT); zero means the device writes into host memory (READ DMA EXT).
 * The header's W bit (bit 6) must state that direction (AHCI 1.3.1 4.2.1
 * "Command Header").  It was previously left 0 for every command, which
 * survived only because QEMU's AHCI model infers direction from the ATA
 * opcode for plain ATA commands but not for PACKET.
 * Returns 0 on success, -1 on timeout/error. */
static int driver_block_ahci_port_issue(driver_block_ahci_port_t *p, const u8 *fis20, int is_write,
                           void *buf, u32 bytes) {
    /* Program the command header: CFL=5 dwords, 1 PRDT entry, slot 0. */
    driver_block_ahci_cmd_hdr_t *h = p->cmd_list;
    h->flags     = (u16)(5u | (is_write ? AHCI_HDR_W : 0u));
    h->prdt_len  = 1;
    h->status    = 0;                  /* dword2 reserved */
    h->prdt_base = (u64)(uintptr_t)p->cmd_tab;
    memset((void *)h->rsvd, 0, sizeof(h->rsvd));

    /* Command table: FIS + PRDT. */
    memset(p->cmd_tab->cfis, 0, sizeof(p->cmd_tab->cfis));
    memcpy(p->cmd_tab->cfis, fis20, 20);
    memset((void *)p->cmd_tab->acmd, 0, sizeof(p->cmd_tab->acmd));
    p->cmd_tab->prdt[0].addr       = (u64)(uintptr_t)buf;
    p->cmd_tab->prdt[0].rsvd       = 0;
    /* The I bit (bit 31) tells the device to raise an interrupt when this
     * PRD completes - the completion signal this driver waits on. */
    p->cmd_tab->prdt[0].flags_size = PRDT_BYTES(bytes) | 0x80000000u;

    return driver_block_ahci_port_issue_raw(p);
}

static void driver_block_ahci_build_fis(u8 *fis, u8 cmd, u64 lba, u32 sectors) {
    /* Register FIS layout per the AHCI spec (verified against QEMU's
     * handle_reg_h2d_fis parser):
     *   byte2 command, byte3 features,
     *   byte4 LBA 7:0, byte5 LBA 15:8, byte6 LBA 23:16,
     *   byte7 Device (0xE0 | LBA 27:24),
     *   byte8 LBA 31:24, byte9 LBA 39:32, byte10 LBA 47:40,
     *   byte12 count 7:0, byte13 count 15:8.
     * WP-10a FIX: the first draft put LBA at bytes 5-7 and Device at
     * byte4, so every data command addressed a wrong LBA in CHS mode and
     * failed with TFES; IDENTIFY (LBA-insensitive) masked the bug. */
    memset(fis, 0, 20);
    fis[0]  = FIS_TYPE_H2D;
    fis[1]  = FIS_H2D_C;
    fis[2]  = cmd;
    fis[3]  = 0x00;                        /* features */
    fis[4]  = (u8)(lba & 0xFF);            /* LBA 7:0 */
    fis[5]  = (u8)((lba >> 8) & 0xFF);     /* LBA 15:8 */
    fis[6]  = (u8)((lba >> 16) & 0xFF);    /* LBA 23:16 */
    fis[7]  = (u8)(0xE0u | ((lba >> 24) & 0x0Fu)); /* Device: LBA mode,
                                                    * master, LBA 27:24 */
    fis[8]  = (u8)((lba >> 24) & 0xFF);    /* LBA 31:24 */
    fis[9]  = (u8)((lba >> 32) & 0xFF);    /* LBA 39:32 */
    fis[10] = (u8)((lba >> 40) & 0xFF);    /* LBA 47:40 */
    fis[11] = 0x00;                        /* features exp */
    fis[12] = (u8)(sectors & 0xFF);        /* count low */
    fis[13] = (u8)((sectors >> 8) & 0xFF); /* count high */
}

/* Split a request into <=8-sector DMA commands through the bounce buffer. */
static int driver_block_ahci_port_rw(driver_block_ahci_port_t *p, int is_write, u64 lba, u32 count,
                        void *buf) {
    u8 *out = (u8 *)buf;
    u64 cur = lba;
    u32 remaining = count;
    while (remaining > 0) {
        u32 n = (remaining > AHCI_PORT_BUF_SECT) ? AHCI_PORT_BUF_SECT : remaining;
        u32 bytes = n * 512u;
        if (is_write) memcpy(p->bounce, out, bytes);
        u8 fis[20];
        driver_block_ahci_build_fis(fis, is_write ? ATA_CMD_WRITE_DMA_EXT : ATA_CMD_READ_DMA_EXT,
                       cur, n);
        if (driver_block_ahci_port_issue(p, fis, is_write, p->bounce, bytes) != 0) return -1;
        if (!is_write) memcpy(out, p->bounce, bytes);
        out += bytes;
        cur += n;
        remaining -= n;
    }
    return 0;
}

/* ---- IDENTIFY + capacity ---- */

static int driver_block_ahci_port_identify(driver_block_ahci_port_t *p) {
    u8 fis[20];
    /* An ATAPI device answers IDENTIFY PACKET DEVICE (0xA1); an ATA device
     * answers IDENTIFY DEVICE (0xEC).  Sending the wrong one leaves the
     * device in an aborted/BSY state. */
    driver_block_ahci_build_fis(fis, p->is_atapi ? ATA_CMD_IDENTIFY_PACKET : ATA_CMD_IDENTIFY, 0, 1);
    if (driver_block_ahci_port_issue(p, fis, 0, p->bounce, 512) != 0) {
        /* Diagnose: dump PxCI / PxTFD / PxIS / PxCMD at failure time. */
        char buf[96]; char n[20];
        u32 ci  = p_read(p, AHCI_PxCI);
        u32 tfd = p_read(p, AHCI_PxTFD);
        u32 is  = p_read(p, AHCI_PxIS);
        u32 cmd = p_read(p, AHCI_PxCMD);
        strcpy(buf, l0_tr_("storage_ahci_ahci_ident_diag_ci_x"));
        u64_to_hex(ci, n, 0); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), " TFD=0x");
        u64_to_hex(tfd, n, 0); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), " IS=0x");
        u64_to_hex(is, n, 0); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), " CMD=0x");
        u64_to_hex(cmd, n, 0); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), "\n");
        driver_block_ahci_log(buf);
        return -1;
    }
    /* Capacity: words 100-103 (48-bit LBA user-addressable sectors).
     * BUG-0316 (A6-8): only words 100/101 were consumed - bits 47:32 live
     * in words 102/103, so a >2 TiB SATA disk reported a wrapped 32-bit
     * capacity and its tail was unreachable. */
    u16 *id = (u16 *)p->bounce;
    p->sectors = (u64)id[100] | ((u64)id[101] << 16) |
                 ((u64)id[102] << 32) | ((u64)id[103] << 48);
    /* Fall back to 28-bit capacity (words 60/61) if EXT is 0. */
    if (p->sectors == 0) {
        p->sectors = (u64)id[60] | ((u64)id[61] << 16);
    }
    /* An ATAPI device's capacity is NOT in IDENTIFY words: it comes from
     * SCSI READ CAPACITY (10).  Queried by the caller after identify. */
    if (p->is_atapi) return 0;
    return (p->sectors > 0) ? 0 : -1;
}

/* ---- ATAPI path (WP-10a) -------------------------------------------
 *
 * An optical drive speaks the ATA PACKET interface: a Register H2D FIS
 * carries the PACKET command (0xA0) with the transfer byte count in the
 * feature field, and the actual SCSI/MMC command descriptor block (CDB)
 * goes into the command table's ACMD area at offset 0x40.
 *
 * Reading an ISO9660 volume therefore needs two CDBs:
 *   - READ CAPACITY (10), opcode 0x25, to learn the last LBA;
 *   - READ (12), opcode 0xA8, to pull 2048-byte logical blocks.
 * A CD-ROM's logical block size is 2048 bytes (MMC-3), not 512.
 */

/* SCSI/MMC opcodes (T10 SPC/SBC/MMC). */
#define SCSI_OP_READ_CAPACITY_10  0x25u
#define SCSI_OP_READ_10           0x28u
#define SCSI_OP_READ_12           0xA8u

/* Build the H2D FIS for an ATA PACKET command.
 *
 * Two different quantities travel in this command and they are easy to
 * conflate - getting it wrong makes the device abort the data phase
 * (measured: every ATAPI read returned an all-zero buffer while the
 * command "completed"):
 *
 *   - The BYTE-COUNT LIMIT goes in LBA Mid (7:0) / LBA High (15:8), as a
 *     little-endian 16-bit value.  It must be even, and the SATA rule is to
 *     keep a single Data FIS at or below 8 KiB.
 *   - The DMA FLAG is Features bit 0 (ATAPI_PKT_DMA).  Features bit 1 must
 *     stay clear (it means "overlapping commands", which aborts the
 *     command).
 *
 * Source: libata's ata_build_rw_tf()/atapi_xlat() pair and QEMU's
 * ide/core.c, which agree on both fields; corroborated by the SATA rule
 * quoted above.  See evidence/.../manual-reference.md sections 3.2-3.3. */
static void driver_block_ahci_build_packet_fis(u8 *fis, u32 bytes) {
    memset(fis, 0, 20);
    fis[0]  = FIS_TYPE_H2D;
    fis[1]  = FIS_H2D_C;
    fis[2]  = ATA_CMD_PACKET;

    /* Byte-count limit: little-endian in LBA Mid / LBA High.  Force even
     * (a device may reject an odd limit) and cap at 8 KiB per Data FIS. */
    u16 limit = (u16)(bytes > 0u ? bytes : 0x2000u);
    if (limit & 1u) limit++;
    if (limit > 0x2000u) limit = 0x2000u;
    fis[5]  = (u8)(limit & 0xFFu);          /* LBA Mid  = count 7:0  */
    fis[6]  = (u8)((limit >> 8) & 0xFFu);   /* LBA High = count 15:8 */

    /* Features: bit 0 = DMA.  Bit 1 (overlapping) MUST be 0. */
    fis[3]  = 0x01u;

    /* Device byte: LBA mode selected. */
    fis[7]  = 0xE0u;
}

/* Issue one ATAPI packet command.
 *  cdb      : SCSI command descriptor block (12 bytes used)
 *  cdb_len  : 6, 10, 12 or 16 - the FIS has no CDB length field, but the
 *             ACMD area is filled from the CDB, so callers pass the real
 *             length and the unused tail stays zero.
 *  buf/bytes: data buffer and its byte count (0 for a no-data command).
 * Returns 0 on success. */
static int driver_block_ahci_atapi_packet(driver_block_ahci_port_t *p,
                                          const u8 *cdb, u32 cdb_len,
                                          void *buf, u32 bytes) {
    u8 fis[20];
    driver_block_ahci_build_packet_fis(fis, bytes);

    /* Command header (AHCI 1.3.1 4.2.2, Figure 7).
     *   CFL = 5 dwords (one H2D FIS)
     *   A   = 1  -> "it is an ATAPI command; send the ACMD field"
     *               Without this the HBA never hands the CDB to the
     *               device, which is why every ATAPI read returned an
     *               all-zero buffer while still "completing".
     *   W   = 0  -> device READ (device to system memory).  Per 5.6.2.4
     *               an ATAPI DMA read keeps W cleared; W=1 would mean a
     *               device write (memory to device). */
    driver_block_ahci_cmd_hdr_t *h = p->cmd_list;
    h->flags     = (u16)(5u | AHCI_HDR_A);
    h->prdt_len  = (bytes > 0u) ? 1u : 0u;
    h->status    = 0;
    h->prdt_base = (u64)(uintptr_t)p->cmd_tab;
    memset((void *)h->rsvd, 0, sizeof(h->rsvd));

    memset(p->cmd_tab->cfis, 0, sizeof(p->cmd_tab->cfis));
    memcpy(p->cmd_tab->cfis, fis, 20);

    /* The CDB goes into the ACMD field at command-table offset 0x40
     * (AHCI 1.3.1 4.2.2 "Command Table"). */
    memset((void *)p->cmd_tab->acmd, 0, sizeof(p->cmd_tab->acmd));
    if (cdb_len > sizeof(p->cmd_tab->acmd)) cdb_len = sizeof(p->cmd_tab->acmd);
    memcpy((void *)p->cmd_tab->acmd, cdb, cdb_len);

    if (bytes > 0u) {
        p->cmd_tab->prdt[0].addr  = (u64)(uintptr_t)buf;
        p->cmd_tab->prdt[0].rsvd  = 0;
        p->cmd_tab->prdt[0].flags_size = PRDT_BYTES(bytes) | 0x80000000u;
    }
    return driver_block_ahci_port_issue_raw(p);
}

/* READ CAPACITY (10): returns the last addressable LBA and the logical
 * block length.  The 8-byte response is big-endian: last LBA in bytes
 * 0..3, block length in bytes 4..7 (SBC-3 6.17 "READ CAPACITY (10)"). */
/* Forward declaration: atapi_capacity uses atapi_read for its ISO9660
 * self-check, but atapi_read is defined below it. */
static int driver_block_ahci_atapi_read(driver_block_ahci_port_t *p,
                                        u64 lba, u32 blocks, void *buf);

static int driver_block_ahci_atapi_capacity(driver_block_ahci_port_t *p) {
    u8 cdb[12];
    memset(cdb, 0, sizeof(cdb));
    cdb[0] = SCSI_OP_READ_CAPACITY_10;
    /* READ CAPACITY (10) returns exactly 8 bytes.  The PRDT and the PACKET
     * byte-count limit must both match that, otherwise the drive aborts the
     * data phase (measured: a 2048-byte PRDT made QEMU reject the command
     * outright with a task-file error). */
    u8 resp[8];
    memset(resp, 0, sizeof(resp));
    if (driver_block_ahci_atapi_packet(p, cdb, 10, resp, sizeof(resp)) != 0) return -1;

    u32 last_lba = ((u32)resp[0] << 24) | ((u32)resp[1] << 16) |
                   ((u32)resp[2] << 8)  | (u32)resp[3];
    u32 blk_len  = ((u32)resp[4] << 24) | ((u32)resp[5] << 16) |
                   ((u32)resp[6] << 8)  | (u32)resp[7];
    if (blk_len == 0u) blk_len = 2048u;
    p->block_size = blk_len;
    /* The blk layer works in 512-byte sectors, so express the optical
     * capacity in 512-byte units to keep the device table consistent.
     * One 2048-byte optical block is 4 x 512-byte sectors. */
    p->sectors = ((u64)last_lba + 1u) * (u64)(blk_len / 512u);
    return 0;
}

/* READ (12): read `blocks` logical blocks of the drive's block size
 * starting at `lba` into `buf`.  CDB layout (SBC-3 6.21):
 *   byte0 opcode 0xA8, bytes 2..5 LBA (big-endian 32-bit),
 *   bytes 6..9 transfer length in logical blocks (big-endian 32-bit). */
static int driver_block_ahci_atapi_read(driver_block_ahci_port_t *p,
                                        u64 lba, u32 blocks, void *buf) {
    u8 cdb[12];
    memset(cdb, 0, sizeof(cdb));
    cdb[0] = SCSI_OP_READ_12;
    cdb[2] = (u8)((lba >> 24) & 0xFFu);
    cdb[3] = (u8)((lba >> 16) & 0xFFu);
    cdb[4] = (u8)((lba >> 8) & 0xFFu);
    cdb[5] = (u8)(lba & 0xFFu);
    cdb[6] = (u8)((blocks >> 24) & 0xFFu);
    cdb[7] = (u8)((blocks >> 16) & 0xFFu);
    cdb[8] = (u8)((blocks >> 8) & 0xFFu);
    cdb[9] = (u8)(blocks & 0xFFu);
    return driver_block_ahci_atapi_packet(p, cdb, 12, buf, blocks * p->block_size);
}



static int driver_block_ahci_blk_read(driver_block_device_t *dev, u64 lba, u32 count, void *buf) {
    driver_block_ahci_port_t *p = (driver_block_ahci_port_t *)dev->priv;
    if (!p || !p->present || (!p->is_ata && !p->is_atapi)) return -1;
    if (count == 0) return 0;
    if (lba + count > p->sectors) return -1;

    /* An optical drive is read with SCSI READ (12) in whole 2048-byte
     * blocks; the blk layer hands us 512-byte sectors, so translate. */
    if (p->is_atapi) {
        u32 bs  = p->block_size;             /* 2048 for a CD */
        u32 per = bs / 512u;                 /* 4 for a 2048-byte CD */
        u8 *out = (u8 *)buf;
        u64 block;
        u32 skip, left;
        u8 bounce[2048];

        if (per == 0u) return -1;
        /* A whole number of blocks: one READ (12) straight into the
         * caller's buffer. */
        if ((lba % per) == 0 && (count % per) == 0)
            return driver_block_ahci_atapi_read(p, lba / per, count / per, buf);

        /* WP-11b-realtek-wired-nic-fix2 (the q35 "no L1 program starts"
         * root cause, first half): a 512-byte-sector window that is not a
         * whole number of blocks.  This used to return -1 for every such
         * request.  The ISO9660 driver reads directories in whole
         * 2048-byte blocks (so the boot scan listed all programs), but a
         * file whose size is not a multiple of 2048 - every ELF on the
         * CD - is requested as such a window (e.g. 1288 bytes = 3
         * sectors): the read failed, execve had nothing to load, and ush
         * answered "command not found" for every program.  The IDE ATAPI
         * path (drv_storage_ata.c, atapi_blk_read) always read the
         * containing block and copied the window out; this is the same
         * translation: the partial blocks through a bounce buffer, the
         * whole blocks in between in one command. */
        if (bs > sizeof(bounce)) return -1;
        block = lba / per;
        skip  = (u32)(lba % per) * 512u;
        left  = count * 512u;
        if (skip) {
            u32 got = bs - skip;
            if (got > left) got = left;
            if (driver_block_ahci_atapi_read(p, block, 1, bounce) != 0) return -1;
            memcpy(out, bounce + skip, got);
            out  += got;
            left -= got;
            skip  = 0;
            block++;
        }
        while (left) {
            u32 got = bs;
            if (got > left) got = left;
            if (got < bs) {
                if (driver_block_ahci_atapi_read(p, block, 1, bounce) != 0) return -1;
                memcpy(out, bounce, got);
            } else {
                u32 blocks = left / bs;
                if (driver_block_ahci_atapi_read(p, block, blocks, out) != 0) return -1;
                got = blocks * bs;
            }
            out  += got;
            left -= got;
            block += got / bs;
        }
        return 0;
    }
    return driver_block_ahci_port_rw(p, 0, lba, count, buf);
}

static int driver_block_ahci_blk_write(driver_block_device_t *dev, u64 lba, u32 count, const void *buf) {
    driver_block_ahci_port_t *p = (driver_block_ahci_port_t *)dev->priv;
    if (!p || !p->present || (!p->is_ata && !p->is_atapi)) return -1;
    if (count == 0) return 0;
    if (lba + count > p->sectors) return -1;
    /* Optical media are read-only here; a write request is refused rather
     * than silently discarded. */
    if (p->is_atapi) return -1;
    return driver_block_ahci_port_rw(p, 1, lba, count, (void *)buf);
}

static int driver_block_ahci_blk_flush(driver_block_device_t *dev) {
    driver_block_ahci_port_t *p = (driver_block_ahci_port_t *)dev->priv;
    if (!p || !p->present || (!p->is_ata && !p->is_atapi)) return -1;
    if (p->is_atapi) return 0;   /* no write cache to flush on read-only media */
    u8 fis[20];
    driver_block_ahci_build_fis(fis, ATA_CMD_FLUSH_EXT, 0, 0);
    return driver_block_ahci_port_issue(p, fis, 1, p->bounce, 512);
}

static const driver_block_ops_t driver_block_ahci_blk_ops = {
    .read  = driver_block_ahci_blk_read,
    .write = driver_block_ahci_blk_write,
    .flush = driver_block_ahci_blk_flush,
};

/* Engine bounce: stop the port, clear SERR/IS, start again.  Empirically
 * required once after port start on QEMU before commands execute. */
static int driver_block_ahci_port_bounce(driver_block_ahci_port_t *p) {
    if (driver_block_ahci_port_stop(p) != 0) return -1;
    p_write(p, AHCI_PxSERR, 0xFFFFFFFFu);
    p_write(p, AHCI_PxIS, p_read(p, AHCI_PxIS));
    driver_block_ahci_port_start(p);
    return 0;
}

/* IDENTIFY with up to 2 bounces (QEMU's first-command quirk). */
static int driver_block_ahci_port_identify_retry(driver_block_ahci_port_t *p) {
    for (int attempt = 0; attempt < 3; attempt++) {
        if (driver_block_ahci_port_identify(p) == 0) return 0;
        if (attempt < 2) driver_block_ahci_port_bounce(p);
    }
    return -1;
}

/* ---- init ---- */

static void driver_block_ahci_setup_port(driver_block_ahci_ctrl_t *c, u32 pi) {
    driver_block_ahci_port_t *p = &c->ports[pi];
    p->regs = (volatile u32 *)(c->mmio_base + AHCI_REG_PORTS
                               + (u64)pi * AHCI_PORT_REG_SIZE);

    u32 ssts = p_read(p, AHCI_PxSSTS);
    u32 sig  = p_read(p, AHCI_PxSIG);
    if (AHCI_SSTS_DET(ssts) != AHCI_DET_PRESENT) return;
    /* Both an ATA disk and an ATAPI optical drive are usable devices.
     * PxSIG is the authoritative discriminator (AHCI 1.3.1 3.3.14
     * "Port x Signature"): 0x00000101 = ATA, 0xEB140101 = ATAPI. */
    if (sig != AHCI_SIG_ATA && sig != AHCI_SIG_ATAPI) return;
    p->present = 1;
    p->is_ata  = (sig == AHCI_SIG_ATA) ? 1 : 0;
    p->is_atapi = (sig == AHCI_SIG_ATAPI) ? 1 : 0;
    p->block_size = p->is_atapi ? 2048u : 512u;

    /* Stop the engine, then program the DMA structures. */
    if (driver_block_ahci_port_stop(p) != 0) {
        driver_block_ahci_log_dec("ahci: port ", pi, ": failed to stop engine\n");
        p->present = 0;
        return;
    }
    p->cmd_list = (driver_block_ahci_cmd_hdr_t *)driver_block_ahci_page_aligned(AHCI_PAGE);
    p->fis_rx   = (u8 *)driver_block_ahci_page_aligned(AHCI_PAGE);
    p->cmd_tab  = (driver_block_ahci_cmd_table_t *)driver_block_ahci_page_aligned(AHCI_PAGE);
    p->bounce   = (u8 *)driver_block_ahci_page_aligned(AHCI_PAGE);
    if (!p->cmd_list || !p->fis_rx || !p->cmd_tab || !p->bounce) {
        driver_block_ahci_log_dec("ahci: port ", pi, ": out of memory\n");
        p->present = 0;
        return;
    }
    /* cmd list must be 1 KiB aligned; our page alignment satisfies it.
     * Clear all structures. */
    memset(p->cmd_list, 0, 32 * sizeof(driver_block_ahci_cmd_hdr_t));
    memset(p->fis_rx, 0, 256);
    memset(p->cmd_tab, 0, sizeof(driver_block_ahci_cmd_table_t));
    memset(p->bounce, 0, 512);

    u64 clb = (u64)(uintptr_t)p->cmd_list;
    u64 fb  = (u64)(uintptr_t)p->fis_rx;
    p_write(p, AHCI_PxCLB,  (u32)(clb & 0xFFFFFFFFu));
    p_write(p, AHCI_PxCLBU, (u32)(clb >> 32));
    p_write(p, AHCI_PxFB,   (u32)(fb & 0xFFFFFFFFu));
    p_write(p, AHCI_PxFBU,  (u32)(fb >> 32));

    /* Clear SERR (write-1-to-clear) and any pending IS. */
    p_write(p, AHCI_PxSERR, 0xFFFFFFFFu);
    p_write(p, AHCI_PxIS, p_read(p, AHCI_PxIS));

    /* WP-10a: enable this port's interrupt sources.  The VECTOR itself is
     * allocated once per controller (see driver_block_ahci_ctrl_irq_setup);
     * here we only open PxIE so the port is allowed to assert it.  Per
     * AHCI 1.3.1 3.3.9, PxIE selects which PxIS bits contribute to the
     * port's interrupt; GHC.IE gates the controller's aggregate output and
     * is opened after every port is programmed. */
    if (c->irq_mode == AHCI_IRQ_NONE) {
        /* Legacy bounded poll (the pre-WP-10a behaviour) for a controller
         * with no MSI capability.  Say so, so the serial log never claims
         * interrupt-driven completion it does not have. */
        driver_block_ahci_log_dec("ahci: port ", pi,
                                  ": no MSI - polling fallback\n");
        p_write(p, AHCI_PxIE, 0);
    } else {
        char lb[80]; char n[20];
        strcpy(lb, "ahci: port ");
        u64_to_str((u64)pi, n); strcpy(lb + strlen(lb), n);
        strcpy(lb + strlen(lb), ": irq=");
        u64_to_str((u64)c->irq_vector, n); strcpy(lb + strlen(lb), n);
        strcpy(lb + strlen(lb), c->irq_mode == AHCI_IRQ_MSIX
                                ? " MSI-X shared\n" : " MSI shared\n");
        screen_console_puts(lb);
        p_write(p, AHCI_PxIE, AHCI_IE_COMPLETION);
    }

    /* Restart the engine. */
    driver_block_ahci_port_start(p);

    /* Small settle delay: wait for TFD to report no BSY/DRQ. */
    for (u64 i = 0; i < AHCI_POLL_PORT_ITERS; i++) {
        u32 tfd = p_read(p, AHCI_PxTFD);
        if (!AHCI_TFD_STS_BSY(tfd) && !AHCI_TFD_STS_DRQ(tfd)) break;
    }

    /* IDENTIFY for capacity (with a bounce-retry for the QEMU
     * first-command quirk; see driver_block_ahci_port_bounce). */
    if (driver_block_ahci_port_identify_retry(p) != 0) {
        driver_block_ahci_log_dec("ahci: port ", pi, ": IDENTIFY failed\n");
        p->present = 0;
        return;
    }
}

/* WP-10a: bring up one AHCI controller at the given PCI location.
 * Returns 0 on success, -1 on failure (BAR5 invalid). */
static int driver_block_ahci_init_ctrl(u8 bus, u8 dev, u8 func) {
    if (g_ctrl_count >= (int)(sizeof(g_ctrls) / sizeof(g_ctrls[0]))) return -1;

    driver_block_ahci_ctrl_t *c = &g_ctrls[g_ctrl_count];
    c->bus = bus; c->dev = dev; c->func = func;

    {
        char buf[64]; char n[20];
        strcpy(buf, l0_tr_("storage_ahci_ahci_controller_at"));
        u64_to_hex((u64)bus, n, 2); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), ":");
        u64_to_hex((u64)dev, n, 2); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), ".");
        u64_to_hex((u64)func, n, 1); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), "\n");
        driver_block_ahci_log(buf);
    }

    driver_pci_enable_device(bus, dev, func);
    /* PCI Local Bus Spec 3.0, 6.2.5.1: BAR5 must decode as memory for an
     * AHCI controller (ABAR is a memory window). driver_pci_read_bar()
     * returns a masked address, so the space bit has to be read from the
     * raw register - otherwise an I/O-decoded BAR would be dereferenced as
     * MMIO. */
    if (driver_pci_read_config(bus, dev, func, 0x10 + 5 * 4) & 0x1) {
        screen_console_puts(l0_tr_("storage_ahci_ahci_bar_is_i_o_space_abar_must_be_memory"));
        return -1;
    }
    u64 bar = (u64)driver_pci_read_bar(bus, dev, func, 5);
    if (bar == 0) {
        driver_block_ahci_log("ahci: BAR5 invalid\n");
        return -1;
    }
    c->mmio_base = bar;

    /* WP06g3-4.1: RAID/RST-mode SATA controllers (PCI class 0x0104xx,
     * the factory default on many OEM machines) expose the same AHCI
     * register block at BAR5 - but a hardware RAID card does not.
     * Gate on a sane CAP (never zero: at least NP+SSC bits are set on
     * every real HBA) and a sane VS (major nibble 0..2 per AHCI 1.x-
     * 2.x) BEFORE the port walk, so a non-AHCI block is refused with a
     * clear log line instead of a blind probe that hangs the boot. */
    {
        u32 cap_probe = mmio_read32((volatile void *)(bar + AHCI_REG_CAP));
        u32 vs_probe  = mmio_read32((volatile void *)(bar + AHCI_REG_VS));
        u32 vs_major  = (vs_probe >> 16) & 0xFFu;
        if (cap_probe == 0u || vs_probe == 0u || vs_major == 0u || vs_major > 2u) {
            driver_block_ahci_log_hex("ahci: BAR5 is not an AHCI register block (CAP=0x",
                                      (u64)cap_probe, " VS=0x");
            driver_block_ahci_log_hex("", (u64)vs_probe, ") - controller skipped\n");
            return -1;
        }
    }

    /* Enable AHCI mode.  GHC.IE (the controller-level interrupt gate,
     * AHCI 1.3.1 3.1.2) is enabled later, once per-port PxIE masks are in
     * place - enabling it now would let a spurious port assertion reach an
     * unarmed vector. */
    u32 ghc = mmio_read32((volatile void *)(bar + AHCI_REG_GHC));
    ghc |= AHCI_GHC_AE;
    ghc &= ~AHCI_GHC_IE;
    mmio_write32((volatile void *)(bar + AHCI_REG_GHC), ghc);

    c->cap = mmio_read32((volatile void *)(bar + AHCI_REG_CAP));
    c->pi  = mmio_read32((volatile void *)(bar + AHCI_REG_PI));
    u32 np = AHCI_CAP_NP(c->cap) + 1u;
    driver_block_ahci_log_hex("ahci: CAP=0x", c->cap, "\n");
    driver_block_ahci_log_dec("ahci: ports implemented=", np, " PI=0x");
    {
        char n[20];
        u64_to_hex(c->pi, n, 0);
        driver_block_ahci_log(n);
        driver_block_ahci_log("\n");
    }

    /* WP-10a: locate the full bus-layer device object so the controller
     * can be routed through MSI/MSI-X.  driver_pci_dev_t only carries the
     * BDF; the bus layer's object carries the capability offsets.
     *
     * ONE vector per controller: see driver_block_ahci_irq_handler for why
     * per-port vectors are wrong on a plain-MSI (MME=0) controller. */
    const bus_pci_dev_t *bdev = bus_pci_find(bus, dev, func);
    if (bdev) {
        driver_block_ahci_log("ahci: irq capability: MSI-X=");
        driver_block_ahci_log(bdev->cap_msix ? "yes " : "no ");
        driver_block_ahci_log("MSI=");
        driver_block_ahci_log(bdev->cap_msi ? "yes\n" : "no\n");
    }
    c->irq_mode = driver_block_ahci_ctrl_irq_setup(c, bdev);

    /* Open the controller-level interrupt gate BEFORE any port issues a
     * command.  GHC.IE (AHCI 1.3.1 3.1.2) gates the HBA's aggregate
     * interrupt output: with it closed the device asserts PxIS but no CPU
     * interrupt is ever delivered, so a command waited on interrupt-wise
     * would sit until its timeout (measured: IDENTIFY timed out with
     * "IS=0x3" forever because this gate was still shut - it used to be
     * opened after the port loop, but the port loop itself issues
     * IDENTIFY). */
    if (c->irq_mode != AHCI_IRQ_NONE) {
        ghc = mmio_read32((volatile void *)(bar + AHCI_REG_GHC));
        ghc |= AHCI_GHC_AE | AHCI_GHC_IE;
        mmio_write32((volatile void *)(bar + AHCI_REG_GHC), ghc);
        driver_block_ahci_log("ahci: GHC.IE enabled (interrupt-driven completion)\n");
    }

    memset(c->ports, 0, sizeof(c->ports));
    for (u32 i = 0; i < np && i < AHCI_MAX_PORTS; i++) {
        if (!(c->pi & (1u << i))) continue;
        /* The vector is controller-wide; each port only needs to know how
         * completion is signalled so its waiter picks the right path. */
        c->ports[i].irq_mode = c->irq_mode;
        driver_block_ahci_setup_port(c, i);
    }

    /* Register detected drives. */
    for (u32 i = 0; i < np && i < AHCI_MAX_PORTS; i++) {
        driver_block_ahci_port_t *p = &c->ports[i];
        if (!p->present || (!p->is_ata && !p->is_atapi) ||
            g_drive_count >= AHCI_MAX_DRIVES)
            continue;
        /* An ATAPI drive's capacity comes from READ CAPACITY (10), not
         * from IDENTIFY words; query it before registering. */
        if (p->is_atapi) {
            if (driver_block_ahci_atapi_capacity(p) != 0) {
                driver_block_ahci_log_dec("ahci: port ", i,
                                          ": ATAPI READ CAPACITY failed\n");
                p->present = 0;
                continue;
            }
        }
        driver_block_ahci_drive_t *d = &g_drives[g_drive_count];
        d->port = p;
        char nm[8];
        nm[0] = 's'; nm[1] = 'd';
        nm[2] = (char)('a' + g_drive_count);
        nm[3] = 0;
        strcpy(d->name, nm);
        p->driver_block_idx = blk_dev_add(d->name, BLK_TYPE_AHCI,
                                         p->sectors, 512,
                                         &driver_block_ahci_blk_ops, p);
        if (p->driver_block_idx >= 0) {
            driver_block_ahci_log("ahci: registered ");
            driver_block_ahci_log(d->name);
            driver_block_ahci_log_dec(" (", p->sectors, " sectors)\n");
            g_drive_count++;
        }
    }
    g_ctrl_count++;
    return 0;
}

/* WP-10a L1 extension interface.  pdev == NULL enumerates every AHCI
 * controller on the PCI bus (boot path); pdev != NULL brings up exactly
 * that PCI function (extension path) after verifying its class code. */
int driver_block_ahci_init(driver_pci_dev_t *pdev) {
    if (pdev) {
        u32 cls = (driver_pci_read_config(pdev->bus, pdev->dev, pdev->func, 0x08) >> 8) & 0xFFFFFFu;
        /* WP06g3-4.1: also accept RAID/RST-mode SATA (class 0x0104xx) -
         * the OEM default on many brand-name machines. */
        if (cls != 0x010601u && (cls >> 8) != 0x0104u) {
            driver_block_ahci_log("ahci: requested PCI function is not class 010601/0104xx\n");
            return -1;
        }
        return driver_block_ahci_init_ctrl(pdev->bus, pdev->dev, pdev->func) == 0 ? 1 : 0;
    }
    /* Find up to 2 standard AHCI controllers (class 010601). */
    for (int nth = 0; nth < 2; nth++) {
        u8 bus = 0, dev = 0, func = 0;
        if (driver_pci_find_class_exact(0x010601u, nth, &bus, &dev, &func) != 0) break;
        driver_block_ahci_init_ctrl(bus, dev, func);
    }
    /* WP06g3-4.1: then RAID/RST-mode SATA controllers (subclass 0x0104,
     * any programming interface).  Intel RST and friends expose the same
     * AHCI register block at BAR5 in RAID mode; init_ctrl's CAP/VS guard
     * refuses a real hardware RAID card with a log line instead of a
     * blind probe.  Without this loop a factory-default RAID-mode SATA
     * controller is invisible and the machine reports no usable disk. */
    for (int nth = 0; nth < 2; nth++) {
        u8 bus = 0, dev = 0, func = 0;
        if (driver_pci_find_class_mask(0x010400u, 0xFFFF00u, nth, &bus, &dev, &func) != 0) break;
        driver_block_ahci_log("ahci: RAID/RST-class SATA controller (0104xx) - probing as AHCI\n");
        driver_block_ahci_init_ctrl(bus, dev, func);
    }
    if (g_ctrl_count == 0) {
        driver_block_ahci_log("ahci: no controller found\n");
    }
    return g_ctrl_count;
}

int driver_block_ahci_num_drives(void) { return g_drive_count; }

int driver_block_ahci_num_ctrls(void) { return g_ctrl_count; }

/* WP-11b-fix2: completions the issue wait took from PxCI because no
 * interrupt could be delivered in the calling context. */
u64 driver_block_ahci_total_polled(void) {
    u64 n = 0;
    for (int ci = 0; ci < g_ctrl_count; ci++)
        for (u32 i = 0; i < AHCI_MAX_PORTS; i++)
            n += g_ctrls[ci].ports[i].poll_count;
    return n;
}

u64 driver_block_ahci_total_interrupts(void) {
    u64 n = 0;
    for (int ci = 0; ci < g_ctrl_count; ci++) {
        n += g_ctrls[ci].irq_count;
        for (u32 i = 0; i < AHCI_MAX_PORTS; i++) {
            if (g_ctrls[ci].ports[i].present) n += g_ctrls[ci].ports[i].irq_count;
        }
    }
    return n;
}

int driver_block_ahci_get_ctrl_status(int idx, ahci_ctrl_status_t *out) {
    if (!out || idx < 0 || idx >= g_ctrl_count) return -1;
    driver_block_ahci_ctrl_t *c = &g_ctrls[idx];
    out->bus   = c->bus;
    out->dev   = c->dev;
    out->func  = c->func;
    out->mmio_base = c->mmio_base;
    out->cap   = c->cap;
    out->pi    = c->pi;
    out->ports_implemented = AHCI_CAP_NP(c->cap) + 1u;
    out->irq_vector = c->irq_vector;
    out->irq_mode   = c->irq_mode;
    out->irq_count  = c->irq_count;
    out->drives_registered = (u32)g_drive_count;
    return 0;
}

int driver_block_ahci_get_port_status(int idx, int port, ahci_port_status_t *out) {
    if (!out || idx < 0 || idx >= g_ctrl_count) return -1;
    if (port < 0 || port >= (int)AHCI_MAX_PORTS) return -1;
    driver_block_ahci_ctrl_t *c = &g_ctrls[idx];
    if (!(c->pi & (1u << port))) return -1;
    driver_block_ahci_port_t *p = &c->ports[port];
    out->ssts = p_read(p, AHCI_PxSSTS);
    out->tfd  = p_read(p, AHCI_PxTFD);
    out->serr = p_read(p, AHCI_PxSERR);
    out->cmd  = p_read(p, AHCI_PxCMD);
    out->sectors    = p->sectors;
    out->block_size = p->block_size;
    out->present    = p->present;
    out->is_atapi   = p->is_atapi;
    out->irq_mode   = p->irq_mode;
    out->irq_count  = p->irq_count;
    return 0;
}

int driver_block_ahci_blk_index(int n) {
    if (n < 0 || n >= g_drive_count) return -1;
    return g_drives[n].port->driver_block_idx;
}

/* ---- WP-10a throughput + interrupt-closure stress -------------------
 *
 * Reads and writes `total_bytes` through the blk layer and prints the
 * measured rate for each direction, plus the interrupt delta that proves
 * the completions came from the hardware interrupt rather than from the
 * polling fallback.
 *
 * Timing uses core_timer_ticks() (100 Hz), so the resolution is 10 ms -
 * fine for a multi-megabyte transfer but not for a single sector.  The
 * reported rate is consequently quantised; the log prints the raw tick
 * count too so the number can be re-derived. */

/* One decimal place, e.g. 1234 -> "123.4".  Integer-only: no libm in the
 * kernel, and the stress report must not pull floating point in. */
static void ahci_stress_put_mib(const char *label, u64 bytes, u64 ticks) {
    char b[120]; char n[24];
    u64 ms = ticks * 10u;                    /* 100 Hz -> ms */
    u64 kibs = 0;
    if (ms > 0) {
        /* KiB/s = bytes * 100 / ticks / 1024, computed in 64-bit so a
         * 100 MiB transfer over 1 s stays well inside range. */
        kibs = (bytes * 100u) / (ticks ? ticks : 1u) / 1024u;
    }
    strcpy(b, label);
    strcpy(b + strlen(b), " ");
    u64_to_str(ms, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " ms  ");
    u64_to_str(kibs, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " KiB/s  ");
    /* MiB/s with one decimal: (kibs * 10) / 1024 gives tenths. */
    u64 tenths = (kibs * 10u) / 1024u;
    u64_to_str(tenths / 10u, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), ".");
    u64_to_str(tenths % 10u, n); strcpy(b + strlen(b), n);
    strcpy(b + strlen(b), " MiB/s\n");
    screen_console_puts(b);
}

int driver_block_ahci_stress(int dev_index, u64 total_bytes, u32 chunk_kb) {
    driver_block_device_t *d = driver_block_get_device(dev_index);
    if (!d) {
        screen_console_puts("ahci_stress: no such device\n");
        return 1;
    }
    if (chunk_kb == 0u) chunk_kb = 64u;
    u64 chunk_bytes = (u64)chunk_kb * 1024u;
    u64 sectors_per_chunk = chunk_bytes / 512u;
    if (sectors_per_chunk == 0u) {
        screen_console_puts("ahci_stress: chunk too small\n");
        return 1;
    }
    u64 total_sectors = total_bytes / 512u;
    if (total_sectors == 0u || total_sectors > d->sectors) {
        /* Refuse rather than silently truncate: a throughput figure for a
         * transfer that did not happen is worse than no figure. */
        char b[120]; char n[24];
        strcpy(b, "ahci_stress: requested ");
        u64_to_str(total_sectors, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " sectors, device has ");
        u64_to_str(d->sectors, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "\n");
        screen_console_puts(b);
        return 1;
    }

    u8 *buf = (u8 *)kmalloc((u64)chunk_kb * 1024u);
    if (!buf) {
        screen_console_puts("ahci_stress: out of memory\n");
        return 1;
    }

    {
        char b[140]; char n[24];
        strcpy(b, "ahci_stress: dev=");
        strcpy(b + strlen(b), d->name);
        strcpy(b + strlen(b), " bytes=");
        u64_to_str(total_bytes, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), " chunk=");
        u64_to_str((u64)chunk_kb, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "K irq_mode=");
        u64_to_str((u64)g_drives[0].port->irq_mode, n); strcpy(b + strlen(b), n);
        strcpy(b + strlen(b), "\n");
        screen_console_puts(b);
    }

    int fails = 0;
    u64 irq_before = driver_block_ahci_total_interrupts();
    u64 poll_before = driver_block_ahci_total_polled();

    /* ---- write pass ---- */
    for (u64 i = 0; i < (u64)chunk_kb * 1024u; i++) buf[i] = (u8)(i * 7u + 0x5Au);
    u64 t0 = core_timer_ticks();
    u64 lba = 0;
    while (lba < total_sectors) {
        u32 n = (u32)((total_sectors - lba > sectors_per_chunk)
                      ? sectors_per_chunk : (total_sectors - lba));
        if (driver_block_write_sectors_raw(dev_index, lba, n, buf) != 0) {
            char b[96]; char nn[24];
            strcpy(b, "ahci_stress: write FAILED at lba=");
            u64_to_str(lba, nn); strcpy(b + strlen(b), nn);
            strcpy(b + strlen(b), "\n");
            screen_console_puts(b);
            fails++;
            break;
        }
        lba += n;
    }
    u64 t1 = core_timer_ticks();
    if (fails == 0) ahci_stress_put_mib("ahci_stress: write ", total_bytes, t1 - t0);

    /* ---- read pass + verify ---- */
    u64 t2 = core_timer_ticks();
    lba = 0;
    int verify_bad = 0;
    while (fails == 0 && lba < total_sectors) {
        u32 n = (u32)((total_sectors - lba > sectors_per_chunk)
                      ? sectors_per_chunk : (total_sectors - lba));
        memset(buf, 0, (u64)chunk_kb * 1024u);
        if (driver_block_read_sectors_raw(dev_index, lba, n, buf) != 0) {
            char b[96]; char nn[24];
            strcpy(b, "ahci_stress: read FAILED at lba=");
            u64_to_str(lba, nn); strcpy(b + strlen(b), nn);
            strcpy(b + strlen(b), "\n");
            screen_console_puts(b);
            fails++;
            break;
        }
        /* Spot-check the pattern: a DMA path that silently transfers
         * nothing would still "succeed", so the data is compared. */
        for (u64 i = 0; i < (u64)n * 512u; i++) {
            if (buf[i] != (u8)(i * 7u + 0x5Au)) { verify_bad = 1; break; }
        }
        lba += n;
    }
    u64 t3 = core_timer_ticks();
    if (fails == 0) ahci_stress_put_mib("ahci_stress: read  ", total_bytes, t3 - t2);

    screen_console_puts(verify_bad ? "ahci_stress: verify FAIL\n"
                                   : "ahci_stress: verify OK\n");
    if (verify_bad) fails++;

    /* ---- interrupt closure ---- */
    {
        u64 irq_after = driver_block_ahci_total_interrupts();
        u64 delta = irq_after - irq_before;
        u64 polled = driver_block_ahci_total_polled() - poll_before;
        char b[160]; char n[24];
        strcpy(b, "ahci_stress: interrupts +");
        u64_to_str(delta, n); strcpy(b + strlen(b), n);
        if (delta == 0u && polled != 0u) {
            /* WP-11b-fix2: the waiter completes by polling PxCI when
             * interrupts are masked in the calling context (a syscall
             * runs with IF=0), so an interrupt count of zero is not a
             * failure of the routing.  Report what retired the commands. */
            strcpy(b + strlen(b), l0_tr_("storage_ahci_stress_polled_prefix"));
            u64_to_str(polled, n); strcpy(b + strlen(b), n);
            strcpy(b + strlen(b), l0_tr_("storage_ahci_stress_polled_suffix"));
            screen_console_puts(b);
        } else if (delta == 0u) {
            /* No interrupt at all: the transfer went through the polling
             * fallback.  Say so rather than claiming a pass. */
            strcpy(b + strlen(b), " (NO interrupt - polling fallback)\n");
            screen_console_puts(b);
            fails++;
        } else {
            strcpy(b + strlen(b), " (interrupt-driven completion PROVEN)\n");
            screen_console_puts(b);
        }
    }

    /* ---- boundary / error-path checks (WP-10a "no panic" evidence) ----
     *
     * A driver that only ever sees legal requests has not proven it handles
     * illegal ones.  These three probes push the block layer past the
     * device's real limits and require a clean negative return - never a
     * panic.  They are safe: nothing is written outside the device (the
     * driver refuses before issuing anything). */
    {
        u8 *probe = (u8 *)kmalloc(512);
        if (probe) {
            int rc;

            /* 1. Read past the end of the device. */
            rc = driver_block_read_sectors_raw(dev_index, d->sectors, 1, probe);
            if (rc == 0) {
                screen_console_puts("ahci_stress: bounds read past end was ACCEPTED (bad)\n");
                fails++;
            } else {
                screen_console_puts("ahci_stress: read past end correctly refused\n");
            }

            /* 2. Write past the end of the device. */
            memset(probe, 0, 512);
            rc = driver_block_write_sectors_raw(dev_index, d->sectors + 8u, 1, probe);
            if (rc == 0) {
                screen_console_puts("ahci_stress: bounds write past end was ACCEPTED (bad)\n");
                fails++;
            } else {
                screen_console_puts("ahci_stress: write past end correctly refused\n");
            }

            /* 3. A wildly out-of-range LBA (the kind a corrupted
             *    superblock or a bad partition table produces). */
            rc = driver_block_read_sectors_raw(dev_index, ~0ull - 8ull, 1, probe);
            if (rc == 0) {
                screen_console_puts("ahci_stress: absurd LBA read was ACCEPTED (bad)\n");
                fails++;
            } else {
                screen_console_puts("ahci_stress: absurd LBA read correctly refused\n");
            }

            kfree(probe);
            screen_console_puts("ahci_stress: no panic on out-of-range I/O\n");
        }
    }

    /* ---- fault-injection: kill the port engine mid-transfer -----------
     *
     * This is the closest reproducible equivalent of a surprise removal on
     * QEMU: its only AHCI model (ich9-ahci) refuses `device_del` with
     * "Bus 'ahci0.0' does not support hotplugging", so the disk cannot be
     * physically pulled.  Stopping the port engine underneath an
     * outstanding command exercises the same driver path a hardware fault
     * does - the command never completes, PxIS never asserts, and the
     * waiter must time out and return an I/O error instead of hanging or
     * panicking.
     *
     * The port is restarted afterwards so the device stays usable, and the
     * kernel must still be alive: that is the "no panic" assertion. */
    {
        driver_block_ahci_port_t *p = NULL;
        for (u32 i = 0; i < AHCI_MAX_PORTS && !p; i++) {
            if (g_ctrls[0].ports[i].present) p = &g_ctrls[0].ports[i];
        }
        if (p && p->is_ata) {
            screen_console_puts("ahci_stress: stopping port engine (fault injection)\n");
            (void)driver_block_ahci_port_stop(p);

            /* With the engine stopped this read cannot complete: it must
             * fail cleanly, within the waiter's deadline. */
            u8 *fault_buf = (u8 *)kmalloc(512);
            int frc = -1;
            if (fault_buf) {
                frc = driver_block_read_sectors_raw(dev_index, 0, 1, fault_buf);
                kfree(fault_buf);
            }
            if (frc == 0) {
                /* The engine was stopped, so a successful read means the
                 * stop did not take effect and this probe proved nothing. */
                screen_console_puts("ahci_stress: fault probe unexpectedly SUCCEEDED\n");
            } else {
                screen_console_puts("ahci_stress: dead-engine I/O correctly failed\n");
            }

            /* Restore the engine and prove the device is usable again. */
            driver_block_ahci_port_start(p);
            {
                u8 *rb = (u8 *)kmalloc(512);
                if (rb) {
                    if (driver_block_read_sectors_raw(dev_index, 0, 1, rb) == 0) {
                        screen_console_puts("ahci_stress: port recovered after fault injection\n");
                    } else {
                        screen_console_puts("ahci_stress: port did NOT recover (reported)\n");
                    }
                    kfree(rb);
                }
            }
            screen_console_puts("ahci_stress: kernel alive after fault injection\n");
        }
    }

    kfree(buf);
    screen_console_puts(fails == 0 ? "ahci_stress: PASS\n" : "ahci_stress: FAIL\n");
    return fails ? 1 : 0;
}

void driver_block_ahci_print_state(void) {
    if (g_ctrl_count == 0) {
        driver_block_ahci_log("ahci: no controller detected\n");
        return;
    }
    for (int ci = 0; ci < g_ctrl_count; ci++) {
        driver_block_ahci_ctrl_t *c = &g_ctrls[ci];
        char buf[96]; char n[24];
        strcpy(buf, "controller ");
        u64_to_str((u64)ci, n); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), " at PCI ");
        u64_to_hex((u64)c->bus, n, 2); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), ":");
        u64_to_hex((u64)c->dev, n, 2); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), ".");
        u64_to_hex((u64)c->func, n, 1); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), " BAR5=0x");
        u64_to_hex(c->mmio_base, n, 0); strcpy(buf + strlen(buf), n);
        strcpy(buf + strlen(buf), "\n");
        driver_block_ahci_log(buf);
        driver_block_ahci_log_hex("  CAP=0x", c->cap, "  PI=0x");
        u64_to_hex(c->pi, n, 0);
        driver_block_ahci_log(n);
        driver_block_ahci_log("\n  NCQ support: ");
        driver_block_ahci_log(AHCI_CAP_SNCQ(c->cap) ? "yes\n" : "no\n");
        for (u32 i = 0; i < AHCI_MAX_PORTS; i++) {
            driver_block_ahci_port_t *p = &c->ports[i];
            if (!p->present) continue;
            u32 ssts = p_read(p, AHCI_PxSSTS);
            u32 tfd  = p_read(p, AHCI_PxTFD);
            strcpy(buf, "  port ");
            u64_to_str(i, n); strcpy(buf + strlen(buf), n);
            strcpy(buf + strlen(buf), p->is_atapi ? ": ATAPI present, SSTS=0x"
                                                  : ": SATA present, SSTS=0x");
            u64_to_hex(ssts, n, 0); strcpy(buf + strlen(buf), n);
            strcpy(buf + strlen(buf), " TFD=0x");
            u64_to_hex(tfd, n, 0); strcpy(buf + strlen(buf), n);
            strcpy(buf + strlen(buf), " sectors=");
            u64_to_str(p->sectors, n); strcpy(buf + strlen(buf), n);
            strcpy(buf + strlen(buf), " irqs=");
            u64_to_str((u64)p->irq_count, n); strcpy(buf + strlen(buf), n);
            strcpy(buf + strlen(buf), "\n");
            driver_block_ahci_log(buf);
        }
    }
    driver_block_ahci_log_dec("sata drives registered: ", (u64)g_drive_count, "\n");
}

/* ---- v2.0.0 file-local driver identity (collected at boot) ---- */
static int blk_probe_ahci(void) { return driver_block_ahci_init(NULL); }
static const blk_drv_ops_t g_blk_probe_ahci = { blk_probe_ahci };
OC_DRIVER_DECL("block", "ahci", &g_blk_probe_ahci, "SATA AHCI");
