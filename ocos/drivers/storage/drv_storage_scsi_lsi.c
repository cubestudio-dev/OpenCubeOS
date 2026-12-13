/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10-camera_misc
 * File: drivers/scsi/driver_scsi_lsi.c
 *
 * LSI 53C895A SCSI HBA backend (the QEMU "-device lsi" model and
 * the real 53C8XX chip family share this programming interface).
 *
 * Transaction model — one mini SCRIPTS program per command, built
 * in kernel memory and started by writing DSP (registers 0x2C..0x2F;
 * the write to byte 3 launches the engine):
 *
 *     SELECT with ATN  <target>, relative jump to the next insn
 *     MSG  OUT  1 byte   IDENTIFY (0x80 | lun)
 *     CMD       cdb_len  the CDB
 *     DATA IN/OUT  n     the data phase (skipped for 0-length)
 *     STATUS    1 byte   the command status
 *     MSG  IN   1 byte   the completion message
 *     Interrupt          raises DSTAT.SIR = normal end
 *
 * The driver then polls ISTAT0 for DIP|SIP (polled model, like the
 * kernel's AHCI/NVMe), reads DSTAT / SIST0 / SIST1 to classify the
 * outcome and hands the status to the SCSI core:
 *
 *     DSTAT.SIR               -> command ran; check c->status
 *     SIST1.STO               -> selection timeout: no target
 *     SIST0.MA / UDC / SGE, DSTAT.IID/BF/MDPE/ABRT -> transport error
 *
 * REQUEST SENSE is fetched automatically when a command ends with
 * CHECK CONDITION, mirroring the SAM error-recovery flow.
 */
#include "types.h"
#include "core_lib_string.h"
#include "core_mm_heap.h"
#include "core_console_screen.h"
#include "drv_bus_pci.h"
#include "drv_storage_scsi.h"
#include "drv_storage_scsi_lsi.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

static inline u8  lsi_inb(u16 p)  { u8 v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline void lsi_outb(u16 p, u8 v) { __asm__ volatile("outb %0, %1" :: "a"(v), "Nd"(p)); }

/* SCRIPTS program buffer.  WP-10-tui-qa: the command-phase script
   (lsi_build_script1) is 32 dwords in the worst case - the data-less
   route adds the "park" conditional JUMP + INTERRUPT pair (4) that
   keeps the engine out of a phase it cannot move in:
   SELECT 2 + MO 2 + CMD 2 + 2 phase JUMPs 4 + park JUMP 2 +
   park INT 2 + STATUS 2 + MSG-IN 2 + 3 MSG-IN loop JUMPs 6 + INT 2 +
   disconnect branch 3 pairs 6 = 32.  The reselected script2 peaks at
   16.  The old 16-dword buffer let script1 overrun 56 bytes into the
   adjacent BSS (ELF layout: straight into g_exfat_dir_ops - verified
   by nm on the release build).  40 dwords covers both with margin; an
   overflow guard in the builders makes the bound explicit. */
#define LSI_SCRIPT_DWORDS 40
#define LSI_POLL_MAX      20000000   /* generous: TCG runs slow     */
static u32 lsi_script_buf[LSI_SCRIPT_DWORDS];
static scsi_lsi_state_t lsi_state;
static scsi_hba_t       lsi_hba;

/* ------------------------------------------------------------------ */
/* register helpers                                                    */
/* ------------------------------------------------------------------ */

static inline u8 lsi_rd(u8 reg)      { return lsi_inb(lsi_state.io_base + reg); }
static inline void lsi_wr(u8 reg, u8 v) { lsi_outb(lsi_state.io_base + reg, v); }

/* clear both interrupt latches so the next command starts clean   */
static void lsi_ack_irqs(void)
{
    if (lsi_rd(LSI_ISTAT0) & (LSI_ISTAT0_DIP | LSI_ISTAT0_SIP)) {
        (void)lsi_rd(LSI_DSTAT);
        (void)lsi_rd(LSI_SIST0);
        (void)lsi_rd(LSI_SIST1);
    }
}

static void lsi_soft_reset(void)
{
    lsi_wr(LSI_ISTAT0, LSI_ISTAT0_SRST);      /* assert  */
    lsi_wr(LSI_ISTAT0, 0);                    /* deassert */
    lsi_wr(LSI_SCNTL0, 0x00);                 /* initiator mode, no
                                                 special options     */
    lsi_wr(LSI_SCNTL1, 0x00);                 /* no reset, connect off */
    lsi_wr(LSI_SCNTL3, 0x03);                 /* clock divide /2 (QEMU
                                                 ignores timing)      */
    lsi_wr(LSI_SXFER,  0x00);                 /* async, 8-bit         */
    lsi_wr(LSI_SCID, (u8)(0x40 | lsi_state.initiator_id));  /* RRE +
                                                 initiator ID        */
    lsi_wr(LSI_DMODE, 0x00);                  /* direct addressing,
                                                 no 40/64-bit modes  */
    lsi_wr(LSI_DIEN,  0x00);                  /* DIP reflects dstat
                                                 regardless (QEMU)   */
    lsi_wr(LSI_SIEN0, 0x10);                  /* RSL reselect notice
                                                 (polled via ISTAT0) */
    lsi_wr(LSI_SIEN1, 0x00);
    lsi_ack_irqs();
}

/* ------------------------------------------------------------------ */
/* SCRIPTS construction + execution                                    */
/* ------------------------------------------------------------------ */

/* Write one 32-bit word into DSP (LSB first; writing 0x2F starts
 * the engine — do that last). */
static void lsi_load_dsp(u32 val)
{
    lsi_wr(LSI_DSP + 0, (u8)(val));
    lsi_wr(LSI_DSP + 1, (u8)(val >> 8));
    lsi_wr(LSI_DSP + 2, (u8)(val >> 16));
    lsi_wr(LSI_DSP + 3, (u8)(val >> 24));   /* <- engine starts here */
}

/* ------------------------------------------------------------------ */
/* SCRIPTS construction + execution                                    */
/* ------------------------------------------------------------------ */

/* ---- SCRIPTS construction (two scripts per transaction) ----------
 *
 * Script 1 (command phase):
 *   SELECT with ATN -> IDENTIFY -> CDB -> MSG-IN loop -> INT.
 *   The MSG-IN loop drains every message byte the target sends and
 *   ends the script on the first COMMAND COMPLETE (0x00, synchronous
 *   command) or DISCONNECT (0x04, asynchronous media I/O); SFTR
 *   bytes like SAVE DATA POINTER (0x02) / RESTORE POINTERS (0x03)
 *   loop transparently.  lsi_state.msg_in then tells which way the
 *   command went.
 *
 * Script 2 (reselected data phase, asynchronous commands only):
 *   MSG-IN (the reselect IDENTIFY) -> DATA -> STATUS -> MSG-IN loop
 *   -> INT.  Executed after the target reselected the bus.
 */

/* build the command-phase script.  After the CDB the bus phase
 * decides the route:
 *   MESSAGE IN  -> asynchronous command: drain SAVE POINTER /
 *                  DISCONNECT bytes and end (reselect handled by
 *                  script 2 once the data is ready);
 *   STATUS      -> the command already finished (immediate completion
 *                  or a synchronous CHECK CONDITION): skip straight to
 *                  STATUS;
 *   DATA IN/OUT -> data-bearing command: move the data, then STATUS;
 *   anything else -> data-less command still in flight: park on an INT
 *                  and let command completion resume the engine at the
 *                  STATUS instruction.
 * Every route ends in the same terminating INT. */
static int lsi_build_script1(u8 target, u8 lun, const u8 *cdb, u8 cdb_len,
                              u8 *data, u32 data_len, u8 dir)
{
    u32 *s = lsi_state.script;
    int  i = 0;
    int  sync_status, msgin_move, jmp0, jmp4, back_jmp, int_insn;
    int  disc_move, disc_j4, disc_back;
    int  park_jmp = -1, park_int = -1;
    u32  phase = (dir == SCSI_DIR_OUT) ? LSI_PHASE_DO : LSI_PHASE_DI;

    lsi_state.msg_out = (u8)(0x80 | lun);        /* IDENTIFY        */

    s[i++] = 0x44000008u | ((u32)target << 16);  /* SELECT with ATN */
    s[i++] = 0x00000008u;                        /* rel -> next insn */

    s[i++] = ((u32)LSI_PHASE_MO << 24) | 1;
    s[i++] = (u32)(uintptr_t)&lsi_state.msg_out;

    s[i++] = ((u32)LSI_PHASE_CMD << 24) | cdb_len;
    s[i++] = (u32)(uintptr_t)cdb;

    s[i++] = 0x878A0000u;                        /* JUMP phase==MI  */
    s[i++] = 0;                                  /* -> disc branch  */
    s[i++] = 0x838A0000u;                        /* JUMP phase==ST  */
    s[i++] = 0;                                  /* -> STATUS       */

    if (data_len) {
        s[i++] = (phase << 24) | data_len;       /* DATA (sync)     */
        s[i++] = (u32)(uintptr_t)data;
    } else {
        /* This command moves no data, so there is no DATA instruction
         * that could consume a data phase.  A command the target
         * completes asynchronously (SYNCHRONIZE CACHE is handed to the
         * media layer as blk_aio_flush) leaves the bus in DATA IN with
         * the command still outstanding; running the STATUS move now
         * would be a phase mismatch (SIST0.MA).  Park on a script INT
         * instead: command completion then raises the STATUS phase and
         * resumes the engine at the STATUS instruction below.
         *
         * A Block Move with TC=0 must NOT be used as the wait: LSI
         * 53C895A manual section 4 "Interrupt Status" states DSTAT.IID
         * is set when a Block Move is executed with 0x000000 loaded
         * into the DMA Byte Counter, i.e. that encoding is illegal.
         *
         * 0x83820000 = Transfer Control / IT=10 / OPC=000 JUMP /
         * RA=1 (relative) / CompP=1 (compare SCSI phase with the
         * SCSIP field 011 = STATUS) / JMP=0, so the jump is taken
         * exactly when the bus phase is NOT STATUS. */
        park_jmp = i;
        s[i++] = 0x83820000u;                    /* JUMP phase!=ST  */
        s[i++] = 0;                              /* -> park INT     */
        park_int = i;
        s[i++] = 0x98080000u;                    /* INTERRUPT (SIR) */
        s[i++] = 0x00000000u;
    }

    sync_status = i;
    s[i++] = ((u32)LSI_PHASE_STAT << 24) | 1;
    s[i++] = (u32)(uintptr_t)&lsi_state.status;

    msgin_move = i;
    s[i++] = ((u32)LSI_PHASE_MI << 24) | 1;
    s[i++] = (u32)(uintptr_t)&lsi_state.msg_in;
    jmp0 = i;
    s[i++] = 0x808C0000u;
    s[i++] = 0;
    jmp4 = i;
    s[i++] = 0x808C0004u;
    s[i++] = 0;
    back_jmp = i;
    s[i++] = 0x808CFF00u;
    s[i++] = 0;

    int_insn = i;
    s[i++] = 0x98080000u;
    s[i++] = 0x00000000u;

    /* disconnect branch: drain 0x02/0x03/... until 0x04            */
    disc_move = i;
    s[i++] = ((u32)LSI_PHASE_MI << 24) | 1;
    s[i++] = (u32)(uintptr_t)&lsi_state.msg_in;
    disc_j4 = i;
    s[i++] = 0x808C0004u;
    s[i++] = 0;
    disc_back = i;
    s[i++] = 0x808CFF00u;
    s[i++] = 0;

    s[6 + 1]        = (u32)(i32)((disc_move * 4) - (6 * 4 + 8));
    s[8 + 1]        = (u32)(i32)((sync_status * 4) - (8 * 4 + 8));
    if (park_jmp >= 0) {
        /* The park INT sits immediately before the STATUS move, so a
         * completion-resumed engine starts at exactly that move. */
        s[park_jmp + 1] = (u32)(i32)((park_int * 4) - (park_jmp * 4 + 8));
    }
    s[jmp0 + 1]     = (u32)(i32)((int_insn * 4) - (jmp0 * 4 + 8));
    s[jmp4 + 1]     = (u32)(i32)((int_insn * 4) - (jmp4 * 4 + 8));
    s[back_jmp + 1] = (u32)(i32)((msgin_move * 4) - (back_jmp * 4 + 8));
    s[disc_j4 + 1]  = (u32)(i32)((int_insn * 4) - (disc_j4 * 4 + 8));
    s[disc_back + 1]= (u32)(i32)((disc_move * 4) - (disc_back * 4 + 8));
    /* WP-10-tui-qa: refuse a torn program instead of overrunning the
     * static buffer (defense in depth on top of the 40-dword sizing). */
    return (i > LSI_SCRIPT_DWORDS) ? -1 : 0;
}

/* build the reselected data-phase script */
static int lsi_build_script2(u8 *data, u32 data_len, u8 dir)
{
    u32 *s = lsi_state.script;
    int  i = 0;
    int  msgin_move, jmp0, jmp4, back_jmp, int_insn;
    u32  phase = (dir == SCSI_DIR_OUT) ? LSI_PHASE_DO : LSI_PHASE_DI;

    s[i++] = ((u32)LSI_PHASE_MI << 24) | 1;      /* reselect ID     */
    s[i++] = (u32)(uintptr_t)&lsi_state.msg_in;

    if (data_len) {
        s[i++] = (phase << 24) | data_len;
        s[i++] = (u32)(uintptr_t)data;
    }

    s[i++] = ((u32)LSI_PHASE_STAT << 24) | 1;
    s[i++] = (u32)(uintptr_t)&lsi_state.status;

    msgin_move = i;
    s[i++] = ((u32)LSI_PHASE_MI << 24) | 1;
    s[i++] = (u32)(uintptr_t)&lsi_state.msg_in;
    jmp0 = i;
    s[i++] = 0x808C0000u;
    s[i++] = 0;
    jmp4 = i;
    s[i++] = 0x808C0004u;
    s[i++] = 0;
    back_jmp = i;
    s[i++] = 0x808CFF00u;
    s[i++] = 0;

    int_insn = i;
    s[i++] = 0x98080000u;
    s[i++] = 0x00000000u;

    s[jmp0 + 1]     = (u32)(i32)((int_insn * 4) - (jmp0 * 4 + 8));
    s[jmp4 + 1]     = (u32)(i32)((int_insn * 4) - (jmp4 * 4 + 8));
    s[back_jmp + 1] = (u32)(i32)((msgin_move * 4) - (back_jmp * 4 + 8));
    /* WP-10-tui-qa: same torn-program guard as script 1. */
    return (i > LSI_SCRIPT_DWORDS) ? -1 : 0;
}

/* Read and validate the interrupt latches exactly once (they clear on
 * read).  Returns 0 when the terminating script INT fired with no
 * transport error, 1 when the selection timed out (no target at that
 * ID - the normal answer while scanning absent targets, and the chip
 * allocates nothing before aborting the selection), -1 on a hard
 * transport or protocol error. */
static int lsi_reap_irqs(void)
{
    u8 sist1, sist0, dstat;

    sist1 = lsi_rd(LSI_SIST1);
    sist0 = lsi_rd(LSI_SIST0);
    dstat = lsi_rd(LSI_DSTAT);

    if (sist1 & LSI_SIST1_STO) {
        /* Nobody answered the SELECT.  lsi_bad_selection() raises STO
         * and disconnects *before* any request is allocated, so this
         * path never leaks one - and it must be judged before MA.
         * After the disconnect the bus phase drops to DO, so the very
         * next instruction (the MESSAGE OUT move) is a phase mismatch
         * and sets SIST0.MA as well; STO therefore arrives with MA
         * attached and is still an ordinary "no target" answer. */
        return 1;
    }
    if ((sist0 & (LSI_SIST0_MA | LSI_SIST0_SGE | LSI_SIST0_UDC |
                  LSI_SIST0_RST | LSI_SIST0_PAR)) ||
        (dstat & (LSI_DSTAT_IID | LSI_DSTAT_BF |
                  LSI_DSTAT_MDPE | LSI_DSTAT_ABRT))) {
        return -1;                               /* bus/protocol    */
    }
    if (!(dstat & LSI_DSTAT_SIR))
        return -1;                               /* not a script INT */
    return 0;
}

/* Poll ISTAT0 until the chip latches an interrupt, then reap it. */
static int lsi_poll_irq(void)
{
    int tries;

    for (tries = 0; tries < LSI_POLL_MAX; tries++) {
        u8 istat = lsi_rd(LSI_ISTAT0);
        if (istat & (LSI_ISTAT0_DIP | LSI_ISTAT0_SIP))
            return lsi_reap_irqs();
    }
    return -2;                        /* -2: no IRQ ever latched */
}

/* Wait until the target has actually reselected us.
 *
 * Reselection is not a script termination, so it never sets DSTAT.SIR.
 * The chip performs it from inside lsi_update_irq(), and that path only
 * runs on register accesses the device model treats as IRQ-relevant: a
 * DSTAT read (0x0c) rewrites the latch and calls the update, while an
 * ISTAT0 read (0x14) merely returns the latched value.  Polling ISTAT0
 * alone can therefore spin until it times out on a healthy controller.
 *
 * The decisive state bit is SCNTL1.CON, not the interrupt latches.
 * lsi_reselect() sets CON as its very first observable effect and only
 * lsi_disconnect() clears it, whereas SIST0.RSL is a latch that a
 * normal SIST0/SIST1 read clears.  Reaping script 1's terminal INT also
 * swallows that RSL, so waiting on SIP after the fact hangs forever -
 * exactly the failure the 384 MiB trace ended in: queue_req -> reselect
 * -> RSL, then silence.  CON cannot be lost that way: it stays set
 * until the target disconnects again. */
static int lsi_poll_notice(void)
{
    int tries;

    for (tries = 0; tries < LSI_POLL_MAX; tries++) {
        /* The order matters.  lsi_update_irq() only performs the
         * deferred reselection when no interrupt is pending:
         *
         *   if (!s->current && !level && lsi_irq_on_rsl(s) &&
         *       !(s->scntl1 & LSI_SCNTL1_CON)) { lsi_reselect(...); }
         *
         * "level" is computed from DSTAT & DIEN and from
         * SIST0/SIST1 & SIEN0/SIEN1.  A stale SIST0.RSL latch therefore
         * pins level at 1 - and because SIEN0 has RSL enabled, that
         * latch does count - so the reselection can never fire.  The
         * latches clear on read, so reading them first is what lets the
         * device model make progress; only then does the DSTAT read get
         * to run an update with level == 0 and reselect us. */
        (void)lsi_rd(LSI_SIST1);
        (void)lsi_rd(LSI_SIST0);
        (void)lsi_rd(LSI_DSTAT);   /* clears DSTAT, drives the update */

        /* SCNTL1.CON is the durable proof of a live nexus:
         * lsi_reselect() sets it, only lsi_disconnect() clears it, and
         * a plain read has no side effects.  Waiting on SIP instead
         * loses the race, because reaping script 1's terminal INT also
         * clears the RSL latch that carried the notice. */
        if (lsi_rd(LSI_SCNTL1) & LSI_SCNTL1_CON)
            break;
    }
    if (tries >= LSI_POLL_MAX)
        return -1;                               /* never reselected */
    /* Clear the RSL raised by the reselection itself: a lingering RSL
     * would hold the interrupt line high into the next transaction. */
    (void)lsi_rd(LSI_SIST1);
    (void)lsi_rd(LSI_SIST0);
    (void)lsi_rd(LSI_DSTAT);
    return 0;
}

/* Start the engine and wait for the terminating INT.  Returns the
 * lsi_reap_irqs() verdict (0 INT fired, 1 no target, -1 hard error). */
static int lsi_run_wait(void)
{
    lsi_state.status = 0xFF;                     /* sentinel        */
    lsi_state.msg_in = 0xFF;

    lsi_load_dsp((u32)(uintptr_t)lsi_state.script);
    return lsi_poll_irq();
}

/* A hard transport failure can leave a request allocated inside the
 * controller.  QEMU models this exactly: a Block Move executed in the
 * wrong phase stops the engine through SIST0.MA but keeps the lsi
 * request (s->current) alive, and the next lsi_do_command then trips
 * assert(s->current == NULL).  The initiator side has no way to
 * reclaim that request - a soft reset is not an escape either, because
 * lsi_soft_reset() asserts on a non-empty queue - so the only honest
 * recovery is to declare the adapter dead and refuse all further I/O
 * rather than issue a SELECT that would fault the host. */
static int lsi_wedge(void)
{
    /* A hardware-level transport error has left the controller in an
     * unknown state.  Issuing another SELECT in that state would either
     * fault the emulated controller or silently drop the command, so the
     * adapter is latched dead and every later transfer is refused with a
     * clean I/O error.  This is the only safe recovery: a soft reset is
     * not an escape, because the controller may still hold an
     * in-flight request that a reset cannot reclaim. */
    lsi_state.wedged = 1;
    screen_console_puts("lsi: transport error - adapter disabled\n");
    return -1;
}

/* Execute one complete SCSI transaction for the core. */
static int lsi_exec(scsi_hba_t *hba, u8 target, u8 lun, scsi_cmd_t *c)
{
    int rc;

    (void)hba;
    if (lsi_state.wedged)
        return -1;                  /* adapter unusable after fault */
    if (!lsi_state.script || target > 6)
        return -1;
    if (c->data_len > 0x00FFFFFFu)
        return -1;                               /* 24-bit count    */

    lsi_ack_irqs();
    /* initiator-only use of the chip: a connection left over by an
     * aborted transaction would make the SELECT report "already
     * reselected" and jump to a stale DNAD. */
    if (lsi_rd(LSI_SCNTL1) & LSI_SCNTL1_CON)
        lsi_wr(LSI_SCNTL1, 0);

    /* ---- script 1: command phase ---- */
    if (lsi_build_script1(target, lun, c->cdb, c->cdb_len,
                          c->data, c->data_len, c->dir) != 0)
        return lsi_wedge();
    rc = lsi_run_wait();
    if (rc == 1)
        return -1;                  /* nobody at that target ID     */
    if (rc != 0)
        return lsi_wedge();


    if (lsi_state.msg_in == 0xFF) {
        /* The command moves no data and the target had not reached
         * STATUS when the CDB was accepted, so script 1 parked on its
         * INT with the bus still in DATA IN and the command
         * outstanding.  Command completion later sets the STATUS
         * phase, frees the request and resumes the engine at the
         * STATUS instruction, which runs the STATUS + MESSAGE IN tail
         * and raises the terminal INT - wait for that one here. */
        /* Completion of the outstanding command is driven from the
         * device side, so the terminal MESSAGE IN byte can land after
         * the IRQ that woke us.  STATUS is transferred before MESSAGE
         * IN in the tail, therefore msg_in leaving 0xFF is the exact
         * "transaction finished" condition; wait on it, bounded. */
        u32 tries;
        for (tries = 0; tries < LSI_POLL_MAX; tries++) {
            /* ISTAT0 is a port read, and every port access returns to
             * the device model, which is what lets the outstanding
             * command finish.  A tight memory-only loop would never
             * hand control back and would time out on a cache flush
             * that is merely slow. */
            u8 istat = lsi_rd(LSI_ISTAT0);
            if (istat & (LSI_ISTAT0_DIP | LSI_ISTAT0_SIP)) {
                (void)lsi_rd(LSI_SIST1);   /* clear the park INT     */
                (void)lsi_rd(LSI_SIST0);
                (void)lsi_rd(LSI_DSTAT);
            }
            if (lsi_state.msg_in != 0xFF)
                break;
        }
        if (lsi_state.msg_in == 0xFF)
            return lsi_wedge();     /* no terminal message: unsafe  */
    }

    if (lsi_state.msg_in == 0x00) {
        /* synchronous completion: STATUS was already transferred   */
        if (lsi_state.status == 0xFF)
            return lsi_wedge();
        c->status  = lsi_state.status;
        c->xfered  = c->data_len;
    } else if (lsi_state.msg_in == 0x04) {
        /* asynchronous: the target disconnected and will reselect
         * when the data is ready (SIEN0.RSL + SCID.RRE are enabled,
         * so QEMU reselects automatically as soon as it can).      */
        if (lsi_poll_notice() != 0)
            return lsi_wedge();

        /* ---- script 2: reselected data phase ---- */
        if (lsi_build_script2(c->data, c->data_len, c->dir) != 0)
            return lsi_wedge();
        if (lsi_run_wait() != 0)
            return lsi_wedge();
        if (lsi_state.msg_in != 0x00 || lsi_state.status == 0xFF)
            return lsi_wedge();
        c->status  = lsi_state.status;
        c->xfered  = c->data_len;
    } else {
        return lsi_wedge();         /* unexpected message           */
    }

    /* CHECK CONDITION: fetch sense data (SAM error recovery); the
     * REQUEST SENSE runs as its own transaction.  Only reachable after
     * a clean transport result, so the adapter is known-good here. */
    if (c->status == SCSI_STATUS_CHECK_COND) {
        u8 sc[6];
        enum { SENSE_ALLOC = 18 };   /* fixed-format sense length   */
        scsi_cdb_request_sense(sc, SENSE_ALLOC);

        lsi_ack_irqs();
        if (lsi_rd(LSI_SCNTL1) & LSI_SCNTL1_CON)
            lsi_wr(LSI_SCNTL1, 0);
        if (lsi_build_script1(target, lun, sc, 6, c->sense, SENSE_ALLOC,
                              SCSI_DIR_IN) != 0)
            return lsi_wedge();
        if (lsi_run_wait() != 0)
            return lsi_wedge();
        if (lsi_state.msg_in == 0x00 &&
            lsi_state.status == SCSI_STATUS_GOOD)
            c->sense_len = SENSE_ALLOC;          /* sense captured  */
    }
    return 0;
}

static const scsi_hba_ops_t lsi_ops = {
    .exec = lsi_exec,
};

/* ------------------------------------------------------------------ */
/* PCI probe + target scan                                             */
/* ------------------------------------------------------------------ */

int driver_scsi_lsi_init(void)
{
    u8 bus, dev, func;
    u32 io_base;
    int found, attached = 0, target;

    /* driver_pci_find_device returns 0 when the device IS found. */
    found = driver_pci_find_device(LSI_PCI_VENDOR, LSI_PCI_DEVICE,
                                   &bus, &dev, &func);
    if (found != 0)
        return 0;                    /* honest: no LSI chip present */

    driver_pci_enable_device(bus, dev, func);
    io_base = driver_pci_read_bar(bus, dev, func, 0);
    if (!io_base)
        return 0;                    /* BAR0 absent               */

    memset(&lsi_state, 0, sizeof(lsi_state));
    lsi_state.io_base      = (u16)(io_base & 0xFFFC);
    lsi_state.initiator_id = 7;
    lsi_state.present      = 1;

    lsi_state.script = lsi_script_buf;   /* static: heap-independent */

    lsi_soft_reset();

    memcpy(lsi_hba.name, "lsi0", 5);
    lsi_hba.initiator_id = lsi_state.initiator_id;
    lsi_hba.priv         = &lsi_state;
    lsi_hba.ops          = &lsi_ops;
    if (scsi_hba_register(&lsi_hba) < 0) {
        lsi_state.script = NULL;
        return 0;
    }

    screen_console_puts(l0_tr_("storage_scsi_lsi_scsi_lsi_ca_hba_polled_scripts_engine"));

    /* scan targets 0..6 (7 is our initiator id) for LUN 0         */
    for (target = 0; target <= 6; target++) {
        int idx = scsi_attach_target(&lsi_hba, (u8)target, 0);
        if (idx >= 0) {
            scsi_dev_t *d = scsi_get(idx);
            attached++;
            if (d && d->pdt == SCSI_PDT_DIRECT_ACCESS && d->blk_idx >= 0) {
                screen_console_puts(d->name);   /* e.g. "sda" in blk */
                screen_console_puts("\n");
            }
        }
    }
    return attached;
}
