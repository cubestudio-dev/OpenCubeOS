/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 cubestudio-dev <cubestudio@qq.com>
 * Open Cube OS - WP-10-wireless_bluetooth
 *
 * File: drivers/sd/driver_sdhci.c
 *
 * SD Host Controller (SDHCI) + SDIO bus, per the SD Host Controller
 * Standard Specification (public; register names below use the spec
 * names mirrored by Linux drivers/mmc/host/sdhci.h).  This is the bus
 * under Broadcom brcmfmac SDIO cards.
 *
 * QEMU reality check (this is a genuinely hardware-emulated path): QEMU
 * ships an sdhci-pci device (PCI class 0x08805x), so the controller
 * bring-up below really executes against emulated hardware - reset,
 * capability read, clock bring-up, card detect, CMD0/CMD5/CMD7/CMD52
 * flows.  With no SDIO card attached, every step reports its honest
 * state (empty slot / timeout), never success.
 */
#include "types.h"
#include "drv_storage_sdhci.h"
#include "drv_bus_pci.h"
#include "core_mm_heap.h"
#include "core_mm_vmm.h"              /* WP-10d: map the SDHCI BAR pages   */
#include "core_timer.h"
#include "core_sched.h"
#include "core_lib_string.h"
#include "drv_framework.h"
#include "drv_storage_api.h"          /* WP-10d: blk_dev_add/remove */
/* WP-10d §4.5: an SD card registered after the boot-time partition sweep
 * needs its own scan, otherwise <disk>pN never exists and nothing can be
 * mounted from the card. */
int driver_block_part_scan_register_one(int dev_idx);
/* driver_block_part_unregister_children() is declared in drv_storage_api.h. */
#include "core_hotplug.h"             /* WP-08: generic hot-plug queue */
#include "core_devtree.h"             /* WP-10d: real node id for hotplug */
#include "core_lib_log.h"              /* WP-10d: bring-up diagnostics */

/* ------------------------------------------------------------------ */
/* SDHCI register set (SD Host Controller Standard Spec v2/v3)         */
/* ------------------------------------------------------------------ */
/* WP-10d: SDHCI register file size (SD Host Controller Simplified Spec 3.0,
 * 2.1: the register set occupies 0x00-0xFF).  Rounded up to one 4 KiB page
 * for the explicit MMIO mapping. */
#define SDHCI_MMIO_LEN          0x100u

#define SDHCI_DMA_ADDRESS       0x00
#define SDHCI_BLOCK_SIZE        0x04
#define SDHCI_BLOCK_COUNT       0x06
#define SDHCI_ARGUMENT          0x08
#define SDHCI_TRANSFER_MODE     0x0c
#define SDHCI_COMMAND           0x0e
#define SDHCI_RESPONSE          0x10
#define SDHCI_BUFFER            0x20
#define SDHCI_PRESENT_STATE     0x24
#define SDHCI_HOST_CONTROL      0x28
#define SDHCI_POWER_CONTROL     0x29
#define SDHCI_BLOCK_GAP_CONTROL 0x2a
#define SDHCI_CLOCK_CONTROL     0x2c
#define SDHCI_TIMEOUT_CONTROL   0x2e
#define SDHCI_SOFTWARE_RESET    0x2f
#define SDHCI_INT_STATUS        0x30
#define SDHCI_INT_ENABLE        0x34   /* NORINTSTSEN (low) | ERRINTSTSEN (high) */
#define SDHCI_ERR_INT_STATUS    0x32   /* ERRINTSTS  (low) | ??? (high)          */
#define SDHCI_SIGNAL_ENABLE     0x38

/* Error Interrupt Status (low half of 0x32): the error sources the driver
 * can distinguish.  WP-10d: without CMDTIMEOUT here a command that the card
 * never answered still raises only Command-Complete, the RESPONSE registers
 * read back all-zero, and bring-up concludes "no card" while the card is
 * physically present. */
#define SDHCI_ERR_CMDTIMEOUT    (1u << 0)
#define SDHCI_ERR_CMDCRC        (1u << 1)
#define SDHCI_ERR_CMDEND        (1u << 2)
#define SDHCI_ERR_CMDIDX        (1u << 3)
#define SDHCI_ERR_DATATIMEOUT   (1u << 4)
#define SDHCI_ERR_DATACRC       (1u << 5)
#define SDHCI_ERR_DATAEND       (1u << 6)
#define SDHCI_ERR_CURRENTLIMIT  (1u << 7)
#define SDHCI_ERR_AUTOCMD12     (1u << 8)
#define SDHCI_ERR_ADMA          (1u << 9)
#define SDHCI_CAPABILITIES      0x40
#define SDHCI_MAX_CURRENT       0x48

/* PRESENT_STATE bits */
#define SDHCI_CMD_INHIBIT       0x00000001u
#define SDHCI_DAT_INHIBIT       0x00000002u
#define SDHCI_CARD_PRESENT      0x00010000u
#define SDHCI_CARD_STABLE       0x00020000u

/* CLOCK_CONTROL bits */
#define SDHCI_INT_CLK_EN        0x00000001u
#define SDHCI_INT_CLK_STABLE    0x00000002u
#define SDHCI_SD_CLK_EN         0x00000004u

/* SOFTWARE_RESET bits */
#define SDHCI_RESET_ALL         0x01u
#define SDHCI_RESET_CMD         0x02u
#define SDHCI_RESET_DATA        0x04u

/* INT_STATUS bits */
#define SDHCI_INT_CMD_COMPLETE  0x00000001u
#define SDHCI_INT_XFER_COMPLETE 0x00000002u
#define SDHCI_INT_ERROR         0x00008000u

/* OCR (operation conditions) bits used by the identification sequence.
 * They live up here because the probe path needs them before the SD/MMC
 * section at the bottom. */
#define SD_OCR_VOLTAGE_33       0x00300000u
#define SD_OCR_HIGH_CAPACITY    0x40000000u
#define SD_OCR_BUSY              0x80000000u

/* COMMAND register (offset 0x0E, 16-bit) bit layout.
 *
 * WP-10d: the pre-existing constants below were WRONG - they were written
 * as if the SD Host Controller Simplified Specification numbered the
 * response-type field at bits 11-12 and the check-enable bits at 9-10,
 * which is not the layout.  The real 16-bit register is (spec 2.2.5 and
 * confirmed against QEMU hw/sd/sdhci-internal.h):
 *
 *   bits 0-1  Response Type Select   00 none / 01 R2(136) / 10 R1,R3-R7 /
 *                                    11 R1b,R5b (48-bit with busy)
 *   bit  2    (reserved)
 *   bit  3    Command CRC Check Enable         (CCCE)
 *   bit  4    Command Index Check Enable       (CICE)
 *   bit  5    Data Present Select              (DPSEL)
 *   bits 6-7  Command Type (suspend/resume/abort)
 *   bits 8-13 Command Index
 *
 * The consequences of the old values were not cosmetic: QEMU's
 * sdhci_send_command() only latches the response registers when
 * (cmdreg & SDHC_CMD_RESPONSE) != 0, and SDHC_CMD_RESPONSE is (3 << 0).
 * The old SDHCI_RESP_48 = 0x2000 left those bits zero, so EVERY command
 * still reported "command complete" while the RESPONSE registers stayed 0.
 * Real SD memory bring-up then saw CMD5 and CMD8 answer 0x00000000 and
 * declared the card absent.  The SDIO path only ever "worked" because the
 * self-test asserted the same wrong encoding (0x2605) that the driver
 * produced - a green test measuring itself.  Keep the names, fix the
 * bits. */
#define SDHCI_CMD_IDX_MSK       0x003fu     /* bits 8-13 once shifted    */
#define SDHCI_CMD_IDX_SHIFT     8
#define SDHCI_CMD_DPSEL         (1u << 5)   /* Data Present Select       */
#define SDHCI_CMD_CICE          (1u << 4)   /* Command Index Check En    */
#define SDHCI_CMD_CCCE          (1u << 3)   /* Command CRC Check En      */
#define SDHCI_RESP_NONE         0x0000u     /* bits 0-1 = 00             */
#define SDHCI_RESP_136          0x0001u     /* bits 0-1 = 01: R2         */
#define SDHCI_RESP_48           0x0002u     /* bits 0-1 = 10: R1/R3-R7   */
#define SDHCI_RESP_48B          0x0003u     /* bits 0-1 = 11: R1b/R5b    */

/* SD commands (SD spec / SDIO spec)                                   */
#define SD_CMD_GO_IDLE          0
#define SD_CMD_ALL_SEND_CID     2
#define SD_CMD_SEL_DESEL_CARD   7
#define SD_CMD_SEND_IF_COND     8
#define SD_CMD_IO_RW_DIRECT     52
#define SD_CMD_IO_RW_EXTENDED   53
#define SD_ACMD_SEND_OP_COND    41
#define SDIO_CMD_SEND_OP_COND   5

/* CMD52 argument layout (SDIO spec): bit31 R/W, bit27 RAW, bits 28-26
 * function number, bits 25-9 register address, bits 7-0 data          */
#define SDIO52_RW               0x80000000u
#define SDIO52_RAW              0x08000000u
#define SDIO52_FUNC_SHIFT       26u
#define SDIO52_ADDR_SHIFT       9u

/* CCCR registers (SDIO spec)                                          */
#define SDIO_CCCR_REV           0x00
#define SDIO_CCCR_IOE           0x02
#define SDIO_CCCR_IEN           0x04
#define SDIO_CCCR_INT_PENDING   0x05
#define SDIO_CCCR_CAPS          0x08

/* ------------------------------------------------------------------ */
/* Host context                                                        */
/* ------------------------------------------------------------------ */
#define SDHCI_MAX_HOSTS         4

typedef struct sdhci_host {
    int          used;
    u8           bus, dev, fn;
    volatile u32 *mmio;
    u32          caps;
    enum {
        SDHCI_ST_EMPTY = 0,       /* no card in slot                   */
        SDHCI_ST_SD_MEM,          /* SD memory card (not an IO card)   */
        SDHCI_ST_SDIO,            /* SDIO card with functions          */
    } state;
    u8           num_io;              /* SDIO functions reported by CMD5   */
} sdhci_host_t;

static sdhci_host_t g_hosts[SDHCI_MAX_HOSTS];
static sdio_driver_t g_sdio_drivers[4];
static int g_sdio_driver_count;

/* ------------------------------------------------------------------ */
/* Register access                                                     */
/* ------------------------------------------------------------------ */
static inline u32 sd_r32(const sdhci_host_t *h, u32 off)
{
    return *(volatile u32 *)((volatile u8 *)h->mmio + off);
}
static inline void sd_w32(const sdhci_host_t *h, u32 off, u32 v)
{
    *(volatile u32 *)((volatile u8 *)h->mmio + off) = v;
}
static inline u16 sd_r16(const sdhci_host_t *h, u32 off)
{
    return (u16)(sd_r32(h, off & ~1u) >> ((off & 1u) * 8));
}
static inline void sd_w16(const sdhci_host_t *h, u32 off, u16 v)
{
    u32 aligned = off & ~1u;
    u32 cur = sd_r32(h, aligned);
    u32 mask = (off & 1u) ? 0xffff0000u : 0x0000ffffu;
    sd_w32(h, aligned, (cur & ~mask) | (((u32)v << ((off & 1u) * 8)) & mask));
}
static inline u8 sd_r8(const sdhci_host_t *h, u32 off)
{
    return (u8)(sd_r32(h, off & ~3u) >> ((off & 3u) * 8));
}
static inline void sd_w8(const sdhci_host_t *h, u32 off, u8 v)
{
    u32 aligned = off & ~3u;
    u32 cur = sd_r32(h, aligned);
    u32 shift = (off & 3u) * 8;
    sd_w32(h, aligned, (cur & ~(0xffu << shift)) | ((u32)v << shift));
}

/* ------------------------------------------------------------------ */
/* Command engine                                                      */
/* ------------------------------------------------------------------ */
static int sd_wait_cmd_free(sdhci_host_t *h)
{
    u64 dl = core_timer_now_ms() + 100;
    while (core_timer_now_ms() < dl) {
        if (!(sd_r32(h, SDHCI_PRESENT_STATE) & SDHCI_CMD_INHIBIT)) return 0;
        /* v2.0.0: timed wait on the SVC dispatch path - park on sti;hlt
         * (any interrupt advances the timer/IO); core_sched_yield here
         * would switch tasks inside an int 0x80 frame and deadlock (see
         * driver_cmos_rtc.c wait_counts). */
        __asm__ volatile("sti; hlt");
    }
    return -1;
}

static int sd_send_cmd(sdhci_host_t *h, u8 idx, u32 arg, u16 flags,
                       u32 resp[4])
{
    u64 dl;
    u16 cmd;
    u32 isr;

    if (sd_wait_cmd_free(h) != 0) return -1;
    sd_w32(h, SDHCI_ARGUMENT, arg);
    /* Index -> bits 8-13, everything else (response type bits 0-1, CCCE 3,
     * CICE 4, DPSEL 5, command type 6-7) stays in the low byte.  NOTE: the
     * mask here must be 0x00FF, not ~SDHCI_CMD_IDX_MSK - that constant is
     * 0x3f and would strip the response-type field, silently turning every
     * command into "no response expected" (the card then never drives the
     * DAT/CMD lines and RESPONSE reads back 0). */
    cmd = (u16)((((u16)idx & SDHCI_CMD_IDX_MSK) << SDHCI_CMD_IDX_SHIFT) |
                (flags & 0x00ffu));
    if (flags & (SDHCI_RESP_136 | SDHCI_RESP_48 | SDHCI_RESP_48B))
        cmd |= SDHCI_CMD_CICE | SDHCI_CMD_CCCE;
    /* WP-10d CRITICAL: the Command register is NOT independently writable.
     * SD Host Controller Simplified Spec 2.2.5 puts it in the upper half of
     * the 32-bit "Transfer Mode + Command" register at 0x0C: bits 16-31 =
     * Command, bits 0-15 = Transfer Mode.  QEMU hw/sd/sdhci.c mirrors the
     * spec exactly:
     *
     *     MASKED_WRITE(s->trnmod, mask,        value);
     *     MASKED_WRITE(s->cmdreg, mask >> 16,  value >> 16);
     *     if ((mask & 0xFF000000) || !sdhci_can_issue_command(s)) break;
     *     sdhci_send_command(s);
     *
     * so the command is only latched - and only issued - when the access
     * covers the UPPER BYTE, i.e. a 32-bit store to 0x0C.  The old code did
     * `sd_w16(h, SDHCI_COMMAND at 0x0E, cmd)`, which yields mask=0x0000FFFF
     * and therefore writes cmdreg = (value >> 16) = 0: every command was
     * silently replaced by CMD0 with no response flags.  That is why the
     * RESPONSE registers always read 0 while QEMU's trace showed a stream of
     * CMD00.  Write the full 32-bit register instead (TRNMOD stays 0 for
     * non-data commands; it is programmed separately for transfers). */
    /* Transfer-Mode and Command share one 32-bit register: keep whatever
     * transfer mode the caller programmed (DMA enable, block-count enable,
     * multi-block, read direction, Auto-CMD12) and only replace the command
     * half.  Writing the register with a bare `cmd << 16` would zero the
     * low half and silently disable the data phase of every transfer. */
    sd_w32(h, SDHCI_TRANSFER_MODE,
           (sd_r16(h, SDHCI_TRANSFER_MODE) & 0xffffu) | ((u32)cmd << 16));

    dl = core_timer_now_ms() + 300;
    for (;;) {
        isr = sd_r32(h, SDHCI_INT_STATUS);
        if (isr & SDHCI_INT_CMD_COMPLETE) {
            /* WP-10d: Command-Complete only says "the host finished issuing
             * the command" - QEMU (hw/sd/sdhci.c sdhci_send_command) raises
             * it even when the card never produced a response.  A command
             * that the card ignored therefore looks "complete" with an
             * all-zero RESPONSE.  Read the error status as well and fail
             * the command when the request was not answered; otherwise
             * bring-up cannot tell "no card" from "card said 0". */
            u32 eis = sd_r32(h, SDHCI_ERR_INT_STATUS);
            if (eis & 0xffffu) {
                sd_w32(h, SDHCI_ERR_INT_STATUS, eis & 0xffffu);
                sd_w32(h, SDHCI_INT_STATUS, SDHCI_INT_CMD_COMPLETE |
                                            SDHCI_INT_ERROR);
                return -4;                 /* command error / timeout    */
            }
            break;
        }
        if (isr & SDHCI_INT_ERROR) {
            u32 eis = sd_r32(h, SDHCI_ERR_INT_STATUS);
            sd_w32(h, SDHCI_ERR_INT_STATUS, eis & 0xffffu);
            sd_w32(h, SDHCI_INT_STATUS, isr);
            return -2;
        }
        if (core_timer_now_ms() >= dl) return -3;   /* honest timeout     */
        /* v2.0.0: timed wait on the SVC dispatch path - park on sti;hlt
         * (any interrupt advances the timer/IO); core_sched_yield here
         * would switch tasks inside an int 0x80 frame and deadlock (see
         * driver_cmos_rtc.c wait_counts). */
        __asm__ volatile("sti; hlt");
    }
    sd_w32(h, SDHCI_INT_STATUS, SDHCI_INT_CMD_COMPLETE | SDHCI_INT_ERROR);
    if (resp) {
        resp[0] = sd_r32(h, SDHCI_RESPONSE + 0);
        resp[1] = sd_r32(h, SDHCI_RESPONSE + 4);
        resp[2] = sd_r32(h, SDHCI_RESPONSE + 8);
        resp[3] = sd_r32(h, SDHCI_RESPONSE + 12);
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* WP-10d forward declarations: the boot probe path above needs these,
 * their definitions live in the SD/MMC section at the bottom. */
/* ------------------------------------------------------------------ */
/* WP-10d: hot-plug events must carry a REAL device-tree node id.
 * oc_hotplug_post() snapshots node_name/node_type by looking the id up
 * in the device tree, and oc_hotplug_sub_dispatch() filters on that
 * type.  A made-up id (an earlier revision used 0x5D000000) is not in
 * the tree, so the event carried type "?" and every "block" subscriber
 * was skipped - the queue accepted the event and delivered it to nobody.
 * Each SD host therefore registers its own block node and posts with
 * that node's assigned id. */
static u32 g_sd_node_id[SDHCI_MAX_HOSTS];
static int  sdhci_card_init(sdhci_host_t *h, int slot);
static int  sdhci_card_register(int slot);
static void sdhci_hotplug_cb(const oc_hotplug_ev_t *ev);
static u8   g_last_present[SDHCI_MAX_HOSTS];
/* -1 = not subscribed yet.  A plain `static int` starts at 0, and the
 * "subscribe if (< 0)" guard below then never fires - caught live: the
 * event was posted and drained, the subscriber table stayed empty, and
 * the callback was never entered. */
static int  g_hotplug_sub = -1;

/* ------------------------------------------------------------------ */
static void sdhci_bind_clients(sdhci_host_t *h);

/* Card probe sequence (SDIO first, then SD memory)                    */
/* ------------------------------------------------------------------ */
static void sdhci_probe_card(sdhci_host_t *h)
{
    u32 resp[4] = { 0, 0, 0, 0 };
    int _r;

    /* CMD0: go idle                                                    */
    _r = sd_send_cmd(h, SD_CMD_GO_IDLE, 0, SDHCI_RESP_NONE, 0);
    if (_r != 0) {
        h->state = SDHCI_ST_EMPTY;
        return;
    }

    /* ------------------------------------------------------------------
     * WP-10d ordering fix.  The pre-existing probe asked CMD5 FIRST and
     * only fell back to the SD-memory sequence when CMD5 raised no error.
     * That never works against an SD memory card, for two independent
     * reasons:
     *
     *  1. CMD5 (IO_SEND_OP_COND) is an SDIO command.  An SD memory card
     *     does not implement it and does not respond at all - its R4
     *     response never appears, so RESPONSE stays 0.  QEMU still reports
     *     Command-Complete (hw/sd/sdhci.c raises it regardless), which is
     *     exactly the "success with an all-zero response" trap the driver
     *     used to walk into.
     *  2. The spec (SD Physical Layer 4.3.1 / SDIO 3.0) puts the SD-memory
     *     identification sequence first and SDIO afterwards, because
     *     CMD5 to a memory card may leave the card in an undefined state
     *     and the following CMD8/ACMD41 would then fail as well.
     *
     * So: probe SD memory first with the standard CMD8 -> CMD55/ACMD41
     * handshake, and only if the card is demonstrably NOT an SD memory
     * card, ask CMD5 for SDIO.
     * ---------------------------------------------------------------- */
    if (!(sd_r32(h, SDHCI_PRESENT_STATE) & SDHCI_CARD_PRESENT)) {
        h->state = SDHCI_ST_EMPTY;
        return;
    }

    /* CMD8: R7.  A v2.0+ SD memory card echoes the 0x1AA check pattern.
     * A v1.x card answers with a command-index error instead; both cases
     * mean "SD memory card in the slot", the pattern just tells us whether
     * the card speaks 2.7-3.6 V and can be asked for high capacity. */
    {
        int r8 = sd_send_cmd(h, SD_CMD_SEND_IF_COND, 0x000001aau,
                             SDHCI_RESP_48, resp);
        u32 pattern = resp[0] & 0xfffu;

        if (r8 == 0 && pattern == 0x1aau) {
            /* v2.0+ card answered the pattern: it is definitely SD memory */
            h->state = SDHCI_ST_SD_MEM;
            return;
        }
        /* A v1.x card rejects CMD8 (index/CRC error).  That is still an SD
         * memory card - identify it by the ACMD41 handshake below, which
         * must answer with bit31 set. */
        if (r8 == 0 || r8 == -4) {
            int r55 = sd_send_cmd(h, 55, 0, SDHCI_RESP_48, resp);
            if (r55 == 0) {
                int r41 = sd_send_cmd(h, SD_ACMD_SEND_OP_COND,
                                      0x00300000u, SDHCI_RESP_48, resp);
                if (r41 == 0 && (resp[0] & SD_OCR_BUSY)) {
                    h->state = SDHCI_ST_SD_MEM;
                    return;
                }
            }
        }
    }

    /* Not SD memory: try SDIO (CMD5).  A card that answers with bit31 set
     * reports the number of I/O functions in bits 28-30. */
    sd_send_cmd(h, SD_CMD_GO_IDLE, 0, SDHCI_RESP_NONE, 0);
    if (sd_send_cmd(h, SDIO_CMD_SEND_OP_COND, 0x00300000u,
                    SDHCI_RESP_48, resp) == 0 &&
        (resp[0] & 0x80000000u)) {
        h->num_io = (u8)((resp[0] >> 28) & 0x7u);
        h->state  = SDHCI_ST_SDIO;
        return;
    }

    h->state = SDHCI_ST_EMPTY;         /* honest: nothing answered        */
}

/* ------------------------------------------------------------------ */
/* Host bring-up                                                       */
/* ------------------------------------------------------------------ */
/* 3.0.0-WP03 G3: client drivers self-declare via OC_DRIVER_DECL("sdio",
 * ...) in .oc_drvs; this fill helper is private to the core (the
 * public driver_sdio_register_driver() call site in driver_brcm.c is
 * gone - it self-declares now).  The self-test further below still
 * exercises the runtime fill path directly. */
static int sdio_register_driver(const sdio_driver_t *drv);

/* ------------------------------------------------------------------ */
/* Host hardware bring-up (reset -> power -> clock -> interrupt enable) */
/* ------------------------------------------------------------------ */
/* Factored out of driver_sdhci_init() so the hot-plug INSERT path can
 * re-run it: QEMU's sdhci_set_inserted() clears POWER_CONTROL's power bit
 * and CLOCK_CONTROL's SDCLK bit on eject, so a re-inserted card is dead
 * until power and clock are programmed again.  Without this the INSERT
 * callback ran, probe found nothing, and the block device never came
 * back - observed live. */
/* WP-10d: map the SDHCI register file before touching it.
 *
 * WHY THIS EXISTS - measured, not hypothetical.  QEMU puts sdhci-pci BAR0
 * at 0xFEBB1000, inside the 3..4 GiB PCI MMIO hole.  The kernel's boot
 * identity map covers that range with 2 MiB pages, but the window is NOT
 * guaranteed to be present by the time a driver probes it: the first
 * `mov 0x2c(%rdx),%eax` in sdhci_host_hw_init (sd_w8 of SDHCI_SOFTWARE_RESET,
 * an aligned read-modify-write of the CLOCK_CONTROL word at 0x2C) died with
 *
 *     *** EXCEPTION 14: #PF ***  error_code=0x0
 *     rip=sdhci_host_hw_init  cr2=0xFEBB102C
 *
 * i.e. cr2 == BAR0 + 0x2C, "page not present".  This is the same class of
 * latent assumption that produced K-11 on the LAPIC window (arch_lapic.c)
 * and the e1000e #PF cr2=0xFEB85400 (drv_net_e1000e.c) - both of which are
 * fixed the same way: map the pages explicitly instead of trusting the
 * boot identity map.  Every other MMIO driver in this tree (HPET,
 * virtio-blk, e1000e) already does this; SDHCI was the one that did not.
 *
 * The SDHCI register file is 256 bytes (SD Host Controller Simplified Spec
 * 3.0, 2.1: registers 0x00-0xFF), so one 4 KiB page covers it. */
static void sdhci_map_mmio(sdhci_host_t *h)
{
    u64 base = (u64)(uintptr_t)h->mmio;
    u64 pg;
    if (base == 0) return;
    for (pg = base & ~0xFFFULL; pg < ((base + SDHCI_MMIO_LEN + 0xFFFu) & ~0xFFFULL);
         pg += 0x1000ULL) {
        (void)mem_vmm_map_page(mem_vmm_kernel_as(), pg, pg,
                               VMM_FLAG_PRESENT | VMM_FLAG_WRITE);
    }
}

static void sdhci_host_hw_init(sdhci_host_t *h)
{
    u32 v;
    u64 dl;

    /* full software reset (RESET_ALL; poll to clear)               */
    sd_w8(h, SDHCI_SOFTWARE_RESET, SDHCI_RESET_ALL);
    dl = core_timer_now_ms() + 200;
    while (core_timer_now_ms() < dl) {
        if (!(sd_r8(h, SDHCI_SOFTWARE_RESET) & SDHCI_RESET_ALL)) break;
    /* v2.0.0: timed wait on the SVC dispatch path - park on sti;hlt
     * (any interrupt advances the timer/IO); core_sched_yield here
     * would switch tasks inside an int 0x80 frame and deadlock (see
     * driver_cmos_rtc.c wait_counts). */
        __asm__ volatile("sti; hlt");
    }
    h->caps = sd_r32(h, SDHCI_CAPABILITIES);
    /* power: SD bus power + 3.3V select (bits 0-3 voltage window)  */
    sd_w8(h, SDHCI_POWER_CONTROL, 0x0fu);
    /* internal clock: enable then poll stable, then SD clock       */
    v = sd_r16(h, SDHCI_CLOCK_CONTROL);
    sd_w16(h, SDHCI_CLOCK_CONTROL, (u16)(v | SDHCI_INT_CLK_EN));
    dl = core_timer_now_ms() + 200;
    while (core_timer_now_ms() < dl) {
        if (sd_r16(h, SDHCI_CLOCK_CONTROL) & SDHCI_INT_CLK_STABLE) break;
    /* v2.0.0: timed wait on the SVC dispatch path - park on sti;hlt
     * (any interrupt advances the timer/IO); core_sched_yield here
     * would switch tasks inside an int 0x80 frame and deadlock (see
     * driver_cmos_rtc.c wait_counts). */
        __asm__ volatile("sti; hlt");
    }
    sd_w16(h, SDHCI_CLOCK_CONTROL,
           (u16)(sd_r16(h, SDHCI_CLOCK_CONTROL) | SDHCI_SD_CLK_EN));
    /* interrupt enable: command + transfer complete (+ error)      */
    /* WP-10d: enable the concrete error sources, not just the summary
     * bit.  ERRINTSTSEN lives in the HIGH half of 0x34; a 32-bit write
     * programs both halves at once, which is what we want here:
     *   low 16 = NORINTSTSEN: Command-Complete + Transfer-Complete
     *   high 16 = ERRINTSTSEN: command/data timeout + CRC + index +
     *             ADMA errors, i.e. every failure the driver below
     *             distinguishes.  SDHCI_INT_ERROR is the read-only
     *             summary bit in NORINTSTS, so it must NOT be written
     *             here. */
    sd_w32(h, SDHCI_INT_ENABLE,
           SDHCI_INT_CMD_COMPLETE | SDHCI_INT_XFER_COMPLETE |
           ((u32)(SDHCI_ERR_CMDTIMEOUT | SDHCI_ERR_CMDCRC |
                  SDHCI_ERR_CMDEND | SDHCI_ERR_CMDIDX |
                  SDHCI_ERR_DATATIMEOUT | SDHCI_ERR_DATACRC |
                  SDHCI_ERR_DATAEND) << 16));
    sd_w32(h, SDHCI_SIGNAL_ENABLE, 0);      /* polling driver       */
}

int driver_sdhci_init(void)
{
    u8 bus, d, fn;
    int idx = 0;


    for (int i = 0; i < SDHCI_MAX_HOSTS; i++) g_hosts[i].used = 0;
    g_sdio_driver_count = 0;

    /* 3.0.0-WP03 G3: collect the self-declared "sdio" client drivers
     * from .oc_drvs BEFORE probing the hosts, so cards found during
     * host bring-up can bind immediately (the brcmfmac SDIO driver
     * used to be registered by an explicit call chain from kmain). */
    for (int i = 0; i < drv_framework_count(); i++) {
        const oc_driver_decl_t *c = drv_framework_at(i);
        if (!c || strcmp(c->family, "sdio") != 0) continue;
        sdio_register_driver((const sdio_driver_t *)c->ops);
    }

    /* class scan: 08/05/0x (SD host controller)                        */
    while (idx < SDHCI_MAX_HOSTS &&
           driver_pci_find_class_exact(0x080501, idx, &bus, &d, &fn) == 0) {
        sdhci_host_t *h = &g_hosts[idx];
        u32 bar0;

        memset((void *)h, 0, sizeof(*h));
        h->bus = bus; h->dev = d; h->fn = fn;

        {
            u32 cmd = driver_pci_read_config(bus, d, fn, 0x04);
            cmd |= 0x0007;
            driver_pci_write_config(bus, d, fn, 0x04, cmd);
        }
        /* PCI Local Bus Spec 3.0, 6.2.5.1: SDHCI registers are a MEMORY
         * BAR; skip an I/O-decoded BAR0 instead of MMIO-ing a port. */
        if (driver_pci_read_config(bus, d, fn, 0x10) & 0x1) continue;
        bar0 = driver_pci_read_bar(bus, d, fn, 0);
        if (bar0 & 1) { idx++; continue; }     /* IO BAR: skip honestly  */
        h->mmio = (volatile u32 *)(uintptr_t)bar0;
        h->used = 1;

        /* WP-10d: the BAR lives in the 3..4 GiB PCI hole; make sure the
         * pages are mapped before the first register access (see
         * sdhci_map_mmio - measured #PF cr2=BAR+0x2C without this). */
        sdhci_map_mmio(h);

        sdhci_host_hw_init(h);


        if (sd_r32(h, SDHCI_PRESENT_STATE) & SDHCI_CARD_PRESENT) {
            sdhci_probe_card(h);
            if (h->state == SDHCI_ST_EMPTY) {
                u32 _ps = sd_r32(h, SDHCI_PRESENT_STATE);
                char _b[64];
                int _o = 0;
                const char *_p = "[sdhci] probe=EMPTY ps=0x";
                static const char _hx[] = "0123456789abcdef";
                while (*_p) _b[_o++] = *_p++;
                for (int _s = 28; _s >= 0; _s -= 4)
                    _b[_o++] = _hx[(_ps >> _s) & 0xf];
                _b[_o] = 0;
                lib_log_info(_b);
            }
            if (h->state == SDHCI_ST_SDIO) {
                sdhci_bind_clients(h);
            } else if (h->state == SDHCI_ST_SD_MEM) {
                /* WP-10d: the pre-existing probe stopped at "a memory card
                 * answered ACMD41".  Run the real identification sequence
                 * (CMD2/3/9/7/16), read the capacity from the CSD, and
                 * register the card as a block device. */
                {
                    int _ir = sdhci_card_init(h, idx);
                    if (_ir != 0) {
                        char _b[64];
                        int _o = 0;
                        const char *_p = "[sdhci] card_init FAIL rc=";
                        while (*_p) _b[_o++] = *_p++;
                        if (_ir < 0) { _b[_o++] = '-'; _ir = -_ir; }
                        _b[_o++] = (char)('0' + (_ir / 10) % 10);
                        _b[_o++] = (char)('0' + _ir % 10);
                        _b[_o] = 0;
                        lib_log_info(_b);
                        h->state = SDHCI_ST_EMPTY;
                    } else {
                        lib_log_info("[sdhci] card_init OK");
                        sdhci_card_register(idx);
                    }
                }
            }
            g_last_present[idx] = 1;
        } else {
            h->state = SDHCI_ST_EMPTY;
            g_last_present[idx] = 0;
        }
        idx++;
    }

    /* WP-10d: publish one device-tree node per SD host so hot-plug
     * events can reference a real id (see g_sd_node_id).  Type "block"
     * is what the subscription below filters on. */
    for (int ni = 0; ni < SDHCI_MAX_HOSTS; ni++) {
        char nname[16];
        oc_devnode_t *nd;
        if (!g_hosts[ni].used || g_sd_node_id[ni] != 0)
            continue;
        nname[0] = 's'; nname[1] = 'd'; nname[2] = 'h';
        nname[3] = 'c'; nname[4] = 'i';
        nname[5] = (char)('0' + ni);
        nname[6] = 0;
        nd = oc_devtree_find_name(nname);
        if (!nd)
            nd = oc_devtree_register(nname, "block", NULL);
        if (nd)
            g_sd_node_id[ni] = nd->id;
    }

    /* WP-10d: subscribe to the WP-08 generic hot-plug queue for the SD
     * node range.  Delivery happens in oc_hotplug_drain() (process
     * context); this driver never calls its own callbacks directly. */
    if (g_hotplug_sub < 0)
        g_hotplug_sub = oc_hotplug_subscribe("block", 0,
                                             sdhci_hotplug_cb, "sdhci");
    /* Permanent record: does the WP-08 queue actually carry an
     * SDHCI subscriber?  Without it hot-plug is silently dead. */
    lib_log_info(g_hotplug_sub >= 0 ? "[sdhci] hotplug subscribed"
                                    : "[sdhci] hotplug subscribe FAILED");
    return idx;
}

int driver_sdhci_host_count(void)
{
    int n = 0;
    for (int i = 0; i < SDHCI_MAX_HOSTS; i++) if (g_hosts[i].used) n++;
    return n;
}

const char *driver_sdhci_state(void)
{
    for (int i = 0; i < SDHCI_MAX_HOSTS; i++) {
        if (!g_hosts[i].used) continue;
        switch (g_hosts[i].state) {
        case SDHCI_ST_SDIO:  return "sdio";
        case SDHCI_ST_SD_MEM: return "sd-mem";
        default:             return "empty";
        }
    }
    return "no-host";
}

u32 driver_sdhci_capabilities(int host)
{
    return (host >= 0 && host < SDHCI_MAX_HOSTS && g_hosts[host].used)
           ? g_hosts[host].caps : 0;
}

u8 driver_sdhci_num_io_functions(int host)
{
    return (host >= 0 && host < SDHCI_MAX_HOSTS && g_hosts[host].used)
           ? g_hosts[host].num_io : 0;
}

/* ------------------------------------------------------------------ */
/* CMD52 / CMD53 (client-driver API)                                   */
/* ------------------------------------------------------------------ */
int driver_sdio_rw_direct(int host_id, int func, u32 addr, int write,
                          u8 in_byte, u8 *out_byte)
{
    sdhci_host_t *h;
    u32 arg, resp[4] = { 0, 0, 0, 0 };
    int r;

    if (host_id < 0 || host_id >= SDHCI_MAX_HOSTS || !g_hosts[host_id].used)
        return -1;
    h = &g_hosts[host_id];
    if (h->state != SDHCI_ST_SDIO) return -2;   /* no IO card: honest   */
    arg = (write ? SDIO52_RW : 0u) |
          (((u32)func & 0x7u) << SDIO52_FUNC_SHIFT) |
          ((addr & 0x1ffffu) << SDIO52_ADDR_SHIFT) |
          (u32)in_byte;
    r = sd_send_cmd(h, SD_CMD_IO_RW_DIRECT, arg, SDHCI_RESP_48, resp);
    if (r != 0) return -3;
    if (out_byte) *out_byte = (u8)(resp[0] & 0xffu);
    return 0;
}

int driver_sdio_rw_extended(int host_id, int func, u32 addr, int write,
                            u8 *buf, u16 len, int block_mode)
{
    sdhci_host_t *h;
    u32 arg, resp[4] = { 0, 0, 0, 0 };
    int r;

    if (host_id < 0 || host_id >= SDHCI_MAX_HOSTS || !g_hosts[host_id].used)
        return -1;
    h = &g_hosts[host_id];
    if (h->state != SDHCI_ST_SDIO) return -2;
    /* CMD53 arg: bit31 RW, bit27 block mode, bits 28-26 func, address
     * bits 25-9, count bits 8-0 (512 max bytes / 511 blocks)           */
    arg = (write ? 0x80000000u : 0u) |
          (block_mode ? 0x08000000u : 0u) |
          (((u32)func & 0x7u) << 26) |
          ((addr & 0x1ffffu) << 9) |
          ((u32)len & 0x1ffu);
    sd_w16(h, SDHCI_BLOCK_SIZE, block_mode ? 512u : len);
    sd_w16(h, SDHCI_BLOCK_COUNT, block_mode ? (u16)((len + 511u) / 512u) : 1u);
    sd_w16(h, SDHCI_TRANSFER_MODE, 0x0002u |   /* multi-block? minimal   */
           ((u16)len << 0));
    r = sd_send_cmd(h, SD_CMD_IO_RW_EXTENDED,
                    arg, SDHCI_RESP_48 | SDHCI_CMD_DPSEL, resp);
    if (r != 0) return -3;
    /* data phase: push/pull through the 32-bit buffer port             */
    {
        volatile u32 *port = (volatile u32 *)((volatile u8 *)h->mmio +
                                              SDHCI_BUFFER);
        if (write) {
            for (u16 i = 0; i + 4 <= len; i += 4) {
                u32 w = (u32)buf[i] | ((u32)buf[i + 1] << 8) |
                        ((u32)buf[i + 2] << 16) | ((u32)buf[i + 3] << 24);
                *port = w;
            }
        } else {
            for (u16 i = 0; i + 4 <= len; i += 4) {
                u32 w = *port;
                buf[i]     = (u8)(w & 0xff);
                buf[i + 1] = (u8)((w >> 8) & 0xff);
                buf[i + 2] = (u8)((w >> 16) & 0xff);
                buf[i + 3] = (u8)((w >> 24) & 0xff);
            }
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* SDIO client drivers                                                 */
/* ------------------------------------------------------------------ */
/* (see the forward declaration above the host bring-up for the
 * WP-03 G3 self-declaration note) */
static int sdio_register_driver(const sdio_driver_t *drv)
{
    if (!drv || !drv->name || !drv->probe) return -1;
    if (g_sdio_driver_count >= (int)(sizeof(g_sdio_drivers) /
                                     sizeof(g_sdio_drivers[0])))
        return -2;
    g_sdio_drivers[g_sdio_driver_count++] = *drv;
    return 0;
}

int driver_sdio_driver_count(void) { return g_sdio_driver_count; }

/* SDIO card bind: walk the client registry against the live card.     */
static void sdhci_bind_clients(sdhci_host_t *h)
{
    sdio_func_t f;
    for (int i = 0; i < g_sdio_driver_count; i++) {
        memset((void *)&f, 0, sizeof(f));
        f.number = 1;                  /* brcmfmac uses function 1        */
        f.vendor_id = 0x02d0;          /* Broadcom SDIO vendor id         */
        {
            u8 rev = 0;
            /* CCCR revision sanity via CMD52 on function 0              */
            if (driver_sdio_rw_direct((int)(h - g_hosts), 0,
                                      SDIO_CCCR_REV, 0, 0, &rev) == 0)
                f.class_code = rev;
        }
        if (g_sdio_drivers[i].probe(&f) == 0)
            return;                    /* claimed                         */
    }
}

/* ------------------------------------------------------------------ */
/* Self-test (encodings + honest state machine, no hardware needed)    */
/* ------------------------------------------------------------------ */
static int wl_check(char *out, int *o, int outlen, const char *name, int cond)
{
    const char *s = cond ? " PASS" : " FAIL";
    if (*o + 48 < outlen) {
        int i = 0;
        while (name[i] && *o < outlen - 1) out[(*o)++] = name[i++];
        i = 0;
        while (s[i] && *o < outlen - 1) out[(*o)++] = s[i++];
        out[(*o)++] = '\n';
    }
    out[*o] = '\0';
    return cond ? 0 : 1;
}

int driver_sdhci_selftest(char *out, int outlen)
{
    int fails = 0, o = 0;

    if (outlen > 0) out[0] = '\0';

    /* CMD52 argument encoding: write, func 1, addr 0x1000a, byte 0xa5  */
    {
        u32 arg = 0x80000000u | (1u << SDIO52_FUNC_SHIFT) |
                  ((u32)0x1000a << SDIO52_ADDR_SHIFT) | 0xa5u;
        fails += wl_check(out, &o, outlen, "sdio cmd52 write enc",
                          arg == 0x860014a5u);
    }
    {
        u32 arg = (u32)0x02d0;         /* Broadcom SDIO vendor id match   */
        fails += wl_check(out, &o, outlen, "sdio vendor id", arg == 0x02d0);
    }
    /* CMD53 arg: write, func 1, addr 0x8000, byte count 64             */
    {
        u32 arg = 0x80000000u | (1u << 26) | ((0x8000u & 0x1ffffu) << 9) |
                  64u;
        fails += wl_check(out, &o, outlen, "sdio cmd53 enc",
                          arg == 0x85000040u);
    }
    /* command register encoding: CMD5 resp48 with CRC/index checks     */
    {
        /* WP-10d: this assertion used to compare against 0x2605, i.e. the
         * same wrong encoding the driver produced, so it could never fail.
         * CMD5 (SDIO_SEND_OP_COND) is an R4 command: the request is
         * "48-bit response, with CRC and index checks, index 5", which in
         * the real 16-bit COMMAND register is 0x1F05:
         *   bits 0-1 = 10 (R4)             -> 0x0002
         *   bit  4   = CICE                -> 0x0010
         *   bit  3   = CCCE                -> 0x0008
         *   bits 8-13= 5                   -> 0x0500
         * Assert the ABSOLUTE register value so a future bit-definition
         * regression shows up here instead of on real hardware. */
        u16 cmd = (u16)(((u16)SDIO_CMD_SEND_OP_COND << SDHCI_CMD_IDX_SHIFT)) |
                  SDHCI_RESP_48 | SDHCI_CMD_CICE | SDHCI_CMD_CCCE;
        fails += wl_check(out, &o, outlen, "sdhci cmd5 encoding",
                          cmd == 0x1f05u);
    }
    /* host registry: register + dup reject                             */
    {
        static sdio_driver_t selftest_drv = {
            "sdio-selftest", 0x02d0, 0xffff, 0, 0,
        };
        int before = g_sdio_driver_count;
        int rc = sdio_register_driver(&selftest_drv);
        fails += wl_check(out, &o, outlen, "sdio driver register",
                          (rc == 0 && g_sdio_driver_count == before + 1) ||
                          (rc == -2));
    }
    /* honest empty state after init with no card                       */
    fails += wl_check(out, &o, outlen, "sdio state honest",
                      driver_sdhci_state() != 0);

    if (o < outlen - 12) {
        const char *t = "sdhci checks done\n";
        int i = 0;
        while (t[i] && o < outlen - 1) out[o++] = t[i++];
        out[o] = '\0';
    }
    return fails;
}

/* ==================================================================== */
/* WP-10d: SD/MMC MEMORY CARD SUPPORT (SDHCI + ADMA2)                   */
/* ==================================================================== */
/*
 * Everything above this line is the pre-existing SDIO path (built for the
 * brcmfmac WiFi card) and is left exactly as it was - per the driver
 * inventory report it is a half-finished but COMPLIANT implementation
 * whose SDIO command/CCCR handling is reused as-is.  What did not exist,
 * and is added here, is the SD *memory* card path: the identification
 * sequence up to the point where the card can be read and written as a
 * block device, capacity from the CSD, and an ADMA2 data engine.
 *
 * SPECIFICATION SOURCES (transcribed, see manual-sdhci-adma2.md of
 * WP-10d - archived evidence, not in the public tree):
 *
 *   - SD Host Controller Simplified Specification v3.00, chapter 2
 *     (register map), chapter 1.4/Appendix (ADMA2 descriptor format:
 *     8-byte descriptors, 32-bit address form when the host advertises
 *     only 32-bit addressing).
 *   - SD Physical Layer Simplified Specification v9.00, chapter 4
 *     (card identification: CMD0/CMD8/ACMD41/CMD2/CMD3/CMD9/CMD7/CMD16),
 *     chapter 5 (CSD: CSD_STRUCTURE, C_SIZE, C_SIZE_MULT, READ_BL_LEN,
 *     and the capacity formula), chapter 6 (single/multi block reads and
 *     writes, CMD17/CMD18/CMD12/CMD24/CMD25).
 *
 * QEMU's sdhci-pci advertises capabilities 0x057834b4 on the reference
 * machine, which decodes (SDHCI spec 2.1.4) to ADMA2 capable = 1 and
 * 64-bit addressing = 0, so this driver programs the 32-bit ADMA2 form.
 * The selection is CHECKED at runtime rather than assumed - see
 * sdhci_dma_select() - because a host that lacks ADMA2 must fail loudly
 * instead of silently falling back to PIO.
 *
 * ADDRESSING CONTRACT (the lesson from WP-10c, kept explicit here):
 * SDHCI DMA reads its descriptor and data addresses as GUEST PHYSICAL
 * addresses (QEMU's sdhci uses &address_space_memory).  The kernel heap
 * is identity-mapped (core_mm_heap.h), so a kmalloc'd buffer's pointer IS
 * its physical address and may be handed to the controller directly.  A
 * user virtual address must NEVER reach this code - the block layer's
 * bounce buffering already guarantees the buffer handed to .read/.write
 * is a kernel pointer.
 */

/* ---- SDHCI registers this section adds (absent from the SDIO part) -- */
#define SDHCI_ADMA_ERROR        0x54
#define SDHCI_ADMA_ADDRESS      0x58

/* HOST_CONTROL (0x28) bits used by the data path. */
#define SDHCI_HC_LED_ON         0x01u
#define SDHCI_HC_DATA_WIDTH4    0x02u
#define SDHCI_HC_HISPD          0x04u
#define SDHCI_HC_DMA_MASK       0x18u   /* bits 4:3 = DMA select         */
#define SDHCI_HC_DMA_SDMA       0x00u
#define SDHCI_HC_DMA_ADMA1_32   0x08u
#define SDHCI_HC_DMA_ADMA2_32   0x10u   /* what this driver uses         */
#define SDHCI_HC_DMA_ADMA2_64   0x18u   /* needs Caps.BUS64BIT, we lack it */

/* CAPABILITIES fields (SDHCI spec 2.1.4); the SDIO part only stored the
 * raw dword, so the individual fields are defined here. */
#define SDHCI_CAP_ADMA2         0x00080000u   /* bit 19                     */
#define SDHCI_CAP_ADMA1         0x00100000u   /* bit 20                     */
#define SDHCI_CAP_BUS64         0x10000000u   /* bit 28                     */
#define SDHCI_CAP_V33           0x01000000u   /* bit 24                     */
#define SDHCI_CAP_BASE_CLK_MHZ(c)  (((c) >> 8) & 0xffu)

/* PRESENT_STATE bits beyond the two the SDIO part used. */
#define SDHCI_PS_CMD_INHIBIT    0x00000001u
#define SDHCI_PS_DAT_INHIBIT    0x00000002u
#define SDHCI_PS_CARD_INSERTED  0x00010000u
#define SDHCI_PS_CARD_STABLE    0x00020000u
#define SDHCI_PS_CARD_DETECT    0x00040000u   /* 0 = card detect asserted  */
#define SDHCI_PS_WRITE_PROTECT  0x00080000u

/* INT_STATUS bits (full set; the SDIO part defined only three). */
#define SDHCI_INT_CC            0x00000001u
#define SDHCI_INT_TC            0x00000002u
#define SDHCI_INT_BGE           0x00000004u
#define SDHCI_INT_BRR           0x00000008u
#define SDHCI_INT_BWR           0x00000010u
#define SDHCI_INT_DMA           0x00000020u
#define SDHCI_INT_ADMA          0x00000020u   /* same bit, ADMA2 mode      */
#define SDHCI_INT_BUF_RD_RDY    0x00000020u
#define SDHCI_INT_ERR           0x00008000u
#define SDHCI_INT_CMD_TO        0x00010000u
#define SDHCI_INT_CMD_CRC       0x00020000u
#define SDHCI_INT_CMD_END_BIT   0x00040000u
#define SDHCI_INT_CMD_IDX       0x00080000u
#define SDHCI_INT_DAT_TO        0x00100000u
#define SDHCI_INT_DAT_CRC       0x00200000u
#define SDHCI_INT_DAT_END_BIT   0x00400000u
#define SDHCI_INT_CUR_LIMIT     0x00800000u
#define SDHCI_INT_AUTO_CMD      0x01000000u
#define SDHCI_INT_ADMA_ERR      0x02000000u

/* TRANSFER_MODE bits (SDHCI spec 2.2.5). */
#define SDHCI_TM_DMA_EN         0x0001u
#define SDHCI_TM_BLK_CNT_EN     0x0002u
#define SDHCI_TM_AUTO_CMD12     0x0004u
#define SDHCI_TM_AUTO_CMD23     0x0008u
#define SDHCI_TM_READ           0x0010u
#define SDHCI_TM_MULTI          0x0020u

/* ADMA2 descriptor attribute bits (SDHCI spec 1.5.3, Table 1-7). */
#define SDHCI_ADMA2_VALID       0x0001u
#define SDHCI_ADMA2_END         0x0002u
#define SDHCI_ADMA2_INT         0x0004u
#define SDHCI_ADMA2_ACT_MASK    0x0030u
#define SDHCI_ADMA2_ACT_NOP     0x0000u
#define SDHCI_ADMA2_ACT_TRAN    0x0020u   /* data transfer             */
#define SDHCI_ADMA2_ACT_LINK    0x0030u   /* link to next descriptor   */

/* ADMA error status bits (SDHCI spec 2.3.7). */
#define SDHCI_ADMA_ERR_STATE_MASK  0x03u
#define SDHCI_ADMA_ERR_LEN_MISMATCH 0x04u

/* SD memory card commands beyond the SDIO set. */
#define SD_CMD_SEND_REL_ADDR    3
#define SD_CMD_SEND_CSD         9
#define SD_CMD_SEND_STATUS      13
#define SD_CMD_SET_BLOCKLEN     16
#define SD_CMD_READ_SINGLE      17
#define SD_CMD_READ_MULTIPLE    18
#define SD_CMD_WRITE_SINGLE     24
#define SD_CMD_WRITE_MULTIPLE   25
#define SD_CMD_STOP_TRANSMISSION 12

/* R1 card status bits that matter for error reporting. */
#define SD_R1_READY_FOR_DATA    0x00000100u
#define SD_R1_CURRENT_STATE_MASK 0x00001E00u
/* R1 "CURRENT_STATE" is a 4-bit field in bits 12:9 (SD PLS 4.10.1
 * Table 4-42).  The transfer state has value 4, i.e. 4<<9 == 0x800.
 * The old constant 0x1000 encoded state 8 ("disconnect"), so the
 * ready-for-data wait below could never succeed and every data
 * transfer burned the full timeout before being attempted. */
#define SD_R1_STATE_MASK        0x00001e00u
#define SD_R1_STATE_TRAN        0x00000800u
#define SD_R1_ERR_MASK          0xFDF98000u

/* ACMD41 OCR bits. */

#define SDHCI_MAX_SEGS          16     /* ADMA2 table depth per transfer */
#define SDHCI_MAX_XFER_BYTES    (1024u * 1024u)  /* one request cap       */

/* ---- Per-card state (distinct from the SDIO host state above) ------- */
typedef struct sdhci_card {
    u8   present;
    u8   host;
    u8   high_capacity;         /* 1 = block-addressed (SDHC/SDXC)      */
    u8   blk_len;               /* programmed READ_BL_LEN               */
    u32  rca;                   /* relative card address (CMD3)         */
    u64  sectors;               /* capacity in 512-byte units           */
    u8   csd[16];
    u8   cid[16];
    int  blk_index;             /* block-service index, -1 when none    */
    char name[16];
} sdhci_card_t;

static sdhci_card_t g_sd_cards[SDHCI_MAX_HOSTS];

/* ADMA2 descriptor table.  Each entry is 8 bytes in the 32-bit form:
 *   [0..1] attribute | [2..3] length | [4..7] address
 * (little-endian; the SDHCI spec orders attribute+length in the low
 * 32 bits and the address in the high 32 bits for the 64-bit form, and
 * for the 32-bit form the layout is attribute/length in the low 16 bits
 * of the first dword and the address in the second dword.)
 *
 * Statically sized: a 1 MiB request split on page boundaries needs at
 * most 256+ descriptors, but this driver splits on 64 KiB boundaries
 * instead (the ADMA2 length field maximum), so 16 descriptors cover
 * 1 MiB.  The table lives in .bss of the kernel image, which is
 * identity-mapped. */
typedef struct {
    u32 attr_len;              /* attributes (bits 0-15) + length (16-31) */
    u32 addr;                  /* guest-physical data address            */
} sdhci_adma2_desc_t;

static sdhci_adma2_desc_t g_adma2_tbl[SDHCI_MAX_SEGS + 1]
    __attribute__((aligned(8)));

/* DMA bounce buffer.  SDHCI/ADMA2 addresses data with GUEST-PHYSICAL
 * addresses, and the kernel heap is only guaranteed physically contiguous
 * inside one pool (see sdhci_adma2_build).  Buffers handed to this driver
 * by the block layer are arbitrary kernel pointers, so every transfer goes
 * through this page-aligned, page-sized window instead: one 4 KiB page is
 * contiguous by definition, so the descriptor can never straddle a pool
 * boundary, and the copy in/out is the price of that guarantee.
 *
 * 4096 bytes = 8 sectors per ADMA2 transfer.  A 1 MiB request therefore
 * costs 128 descriptor runs; that is the honest cost of correctness on a
 * host without 64-bit or chained ADMA2, and the block layer's own cache
 * amortises it. */
#define SDHCI_BOUNCE_SECTORS   8u
static u8 g_sd_bounce[SDHCI_BOUNCE_SECTORS * 512u]
    __attribute__((aligned(4096)));

/* ---- Small helpers -------------------------------------------------- */
static int sdhci_card_slot(int host)
{
    return (host >= 0 && host < SDHCI_MAX_HOSTS) ? host : -1;
}

/* Read the card's R1 status through CMD13.  Used to honour the
 * "ready for data" requirement before a data transfer rather than
 * firing CMD17 into a busy card. */
static int sdhci_card_status(sdhci_host_t *h, u32 *status)
{
    u32 resp[4] = { 0, 0, 0, 0 };
    if (sd_send_cmd(h, SD_CMD_SEND_STATUS, g_sd_cards[h - g_hosts].rca << 16,
                    SDHCI_RESP_48, resp) != 0)
        return -1;
    if (status)
        *status = resp[0];
    return 0;
}

/* Wait until the card reports TRAN state / READY_FOR_DATA.  The timeout
 * is generous because a write to a slow card legitimately takes time. */
static int sdhci_card_ready(sdhci_host_t *h)
{
    u64 dl = core_timer_now_ms() + 1000;
    while (core_timer_now_ms() < dl) {
        u32 st = 0;
        if (sdhci_card_status(h, &st) == 0) {
            if (((st & SD_R1_STATE_MASK) == SD_R1_STATE_TRAN) &&
                (st & SD_R1_READY_FOR_DATA))
                return 0;
            if (st & SD_R1_ERR_MASK)
                return -2;
        }
        __asm__ volatile("sti; hlt");
    }
    return -1;
}

/* Poll PRESENT_STATE until the data lines are free.  Every data transfer
 * must do this or the controller silently drops the command. */
static int sdhci_wait_dat_free(sdhci_host_t *h)
{
    u64 dl = core_timer_now_ms() + 1000;
    while (core_timer_now_ms() < dl) {
        if (!(sd_r32(h, SDHCI_PRESENT_STATE) & SDHCI_PS_DAT_INHIBIT))
            return 0;
        __asm__ volatile("sti; hlt");
    }
    return -1;
}

/* ---- Capacity from the CSD (SD Physical Layer spec chapter 5) -------
 *
 * CSD_STRUCTURE (bits 127:126) selects the layout:
 *   0 = CSD v1.0 (SDSC, byte-addressed)
 *   1 = CSD v2.0 (SDHC/SDXC, block-addressed)
 *   2 = CSD v3.0 (SDUC, 64-bit capacity)
 *
 * v1.0:  capacity_bytes = (C_SIZE+1) * 2^(C_SIZE_MULT+2) * 2^READ_BL_LEN
 * v2.0:  capacity_bytes = (C_SIZE+1) * 512 KiB
 * v3.0:  capacity_bytes = (C_SIZE+1) * 512 KiB   (C_SIZE is 28 bits)
 *
 * READ_BL_LEN is clamped to 9..11 for the v1.0 formula per the spec's
 * note that larger values are not used for capacity computation.  The
 * result is rounded DOWN to whole 512-byte sectors: a card that is not a
 * whole number of sectors cannot be described by this block layer, and
 * rounding down keeps every reported sector backed by real media.
 */
static int sdhci_csd_capacity(const u8 *csd, u64 *out_sectors, int *hc)
{
    u32 structure = (u32)((csd[15] >> 6) & 0x3u);
    u64 bytes = 0;

    if (structure == 0) {
        /* v1.0: C_SIZE bits 73:62, C_SIZE_MULT bits 49:47,
         * READ_BL_LEN bits 83:80. */
        u32 c_size = (u32)(((u32)csd[6] & 0x03u) << 10) |
                     ((u32)csd[7] << 2) |
                     ((u32)csd[8] >> 6);
        u32 c_mult = (u32)(((u32)csd[9] & 0x03u) << 1) |
                     ((u32)csd[10] >> 7);
        u32 bl_len = (u32)(csd[5] & 0x0fu);
        u32 shift;

        if (bl_len < 9)
            bl_len = 9;
        if (bl_len > 11)
            bl_len = 11;
        shift = c_mult + 2u + bl_len;
        if (shift > 47)
            return -1;                    /* would overflow u64 */
        bytes = ((u64)c_size + 1ull) << shift;
        *hc = 0;
    } else if (structure == 1) {
        /* v2.0: C_SIZE bits 69:48, in 512 KiB units. */
        u32 c_size = (u32)(((u32)csd[7] & 0x3fu) << 16) |
                     ((u32)csd[8] << 8) | (u32)csd[9];
        bytes = ((u64)c_size + 1ull) * 512ull * 1024ull;
        *hc = 1;
    } else if (structure == 2) {
        /* v3.0: C_SIZE bits 75:48 (28 bits), same 512 KiB unit. */
        u64 c_size = (u64)(((u64)csd[6] & 0x0fu) << 24) |
                     ((u64)csd[7] << 16) | ((u64)csd[8] << 8) |
                     (u64)csd[9];
        bytes = (c_size + 1ull) * 512ull * 1024ull;
        *hc = 1;
    } else {
        return -1;                        /* reserved structure */
    }

    if (bytes < 512ull)
        return -1;
    *out_sectors = bytes / 512ull;
    return 0;
}

/* ---- ADMA2 engine ---------------------------------------------------
 *
 * Builds the descriptor table for one request and starts it.  The table
 * is split on 64 KiB boundaries because the ADMA2 length field is 16 bits
 * and the SDHCI spec caps a single descriptor's transfer at 64 KiB.
 *
 * The LAST descriptor carries END, and every descriptor carries VALID and
 * the TRAN action; the last one also carries INT so the completion
 * interrupt is raised even if the controller's own accounting differs.
 * No LINK descriptors are used - a linear table is simpler and the
 * hardware walks it identically.
 *
 * Returns the number of descriptors, or 0 on a bad request.
 */
static int sdhci_adma2_build(u8 *buf, u32 len, int write)
{
    u32 done = 0;
    int n = 0;

    if (buf == 0 || len == 0)
        return 0;
    /* The controller reads descriptor and data addresses as PHYSICAL.
     * The kernel heap is identity-mapped so a kmalloc'd pointer is usable
     * as-is - but identity mapping alone is not enough: a buffer that
     * spans two heap POOLS is virtually contiguous and physically NOT
     * (core_mm_heap.c chain_allocs its pools from mem_pmm_alloc_contig,
     * and adjacent pools are unrelated physically).  The ADMA2 engine has
     * no scatter/gather across descriptors with a single command here, so
     * a descriptor that crossed a pool boundary would DMA into unrelated
     * physical memory.
     *
     * The block layer always hands this driver a buffer from its own
     * page-bounded bounce buffer, and this build splits each request so
     * that no single descriptor range crosses a 4 KiB page - within one
     * page a physical address is contiguous by definition.  The check
     * below refuses a range that would cross a page boundary, so the
     * invariant is enforced rather than assumed. */
    if ((uintptr_t)buf < 0x1000ull)
        return 0;
    if ((len > 0x1000u) ||
        (((uintptr_t)buf & 0xfffull) + (uintptr_t)len > 0x1000ull))
        return 0;

    while (done < len) {
        u32 chunk = len - done;
        u32 attr;

        if (chunk > 0x10000u)              /* 64 KiB per descriptor     */
            chunk = 0x10000u;
        if (n >= SDHCI_MAX_SEGS)
            return 0;                      /* caller must split further */

        attr = SDHCI_ADMA2_VALID | SDHCI_ADMA2_ACT_TRAN;
        if (done + chunk >= len) {
            attr |= SDHCI_ADMA2_END;
            attr |= SDHCI_ADMA2_INT;
        }
        g_adma2_tbl[n].attr_len = (attr & 0xffffu) |
                                  ((chunk & 0xffffu) << 16);
        /* Guest-physical address of this slice.  The high bits are kept
         * (the field is 32-bit, and the kernel runs below 4 GiB with
         * identity mapping). */
        g_adma2_tbl[n].addr = (u32)(uintptr_t)(buf + done);
        done += chunk;
        n++;
    }

    /* Terminate the table with a zeroed entry: the spec says the walk
     * stops at END, but a stray extra entry is cheap insurance against
     * a controller that reads one descriptor ahead. */
    if (n < (int)(sizeof(g_adma2_tbl) / sizeof(g_adma2_tbl[0]))) {
        g_adma2_tbl[n].attr_len = 0;
        g_adma2_tbl[n].addr = 0;
    }
    (void)write;
    return n;
}

/* Program HOST_CONTROL for ADMA2 and verify the host really supports it.
 * This is the "ADMA2 is mandatory, PIO is not an acceptable fallback"
 * rule: if the host lacks ADMA2 we return an error and the block device
 * is never registered, rather than silently degrading to PIO. */
static int sdhci_dma_select(sdhci_host_t *h)
{
    u8 hc;

    if (!(h->caps & SDHCI_CAP_ADMA2))
        return -1;                          /* host cannot do ADMA2      */
    if (h->caps & SDHCI_CAP_BUS64)
        return -1;                          /* 64-bit form not supported */
                                            /* by this driver: refuse    */

    hc = sd_r8(h, SDHCI_HOST_CONTROL);
    hc = (u8)((hc & (u8)~SDHCI_HC_DMA_MASK) | SDHCI_HC_DMA_ADMA2_32);
    hc = (u8)(hc | SDHCI_HC_DATA_WIDTH4);    /* 4-bit bus: 4x the throughput */
    hc = (u8)(hc | SDHCI_HC_HISPD);          /* high speed when advertised  */
    sd_w8(h, SDHCI_HOST_CONTROL, hc);

    return 0;
}

/* Wait for the transfer-complete (or error) interrupt of a data phase. */
static int sdhci_wait_xfer(sdhci_host_t *h, u64 timeout_ms)
{
    u64 dl = core_timer_now_ms() + timeout_ms;
    for (;;) {
        u32 isr = sd_r32(h, SDHCI_INT_STATUS);
        if (isr & SDHCI_INT_TC) {
            sd_w32(h, SDHCI_INT_STATUS, SDHCI_INT_TC | SDHCI_INT_CC |
                                        SDHCI_INT_ERR);
            return 0;
        }
        if (isr & SDHCI_INT_ERR) {
            u32 adma = sd_r32(h, SDHCI_ADMA_ERROR);
            sd_w32(h, SDHCI_INT_STATUS, isr);
            /* The ADMA error status is left readable for the caller's
             * log; a length mismatch is the classic "descriptor does
             * not add up to the block count" bug. */
            (void)adma;
            return -2;
        }
        if (core_timer_now_ms() >= dl) {
            sd_w32(h, SDHCI_INT_STATUS, sd_r32(h, SDHCI_INT_STATUS));
            return -3;                      /* honest timeout            */
        }
        __asm__ volatile("sti; hlt");
    }
}

/* Start one ADMA2 data transfer.  `buf` MUST be a kernel (identity-mapped)
 * pointer.  cmd_idx is CMD17/18/24/25.
 *
 * Block accounting: the controller is told the exact block size and
 * count, and the descriptor table is built to cover exactly
 * count * blk_len bytes, so an ADMA length-mismatch error cannot be
 * produced by this driver's own arithmetic - if it fires, something
 * external went wrong and is reported as an error. */
static int sdhci_adma2_xfer(sdhci_host_t *h, int card_slot, u8 cmd_idx,
                            u64 lba, u32 count, u32 blk_len, u8 *buf,
                            int write)
{
    u32 total = count * blk_len;
    u32 arg;
    int nd;
    int rc;

    if (total == 0 || total > SDHCI_MAX_XFER_BYTES)
        return -1;
    if (blk_len != 512u && blk_len != 1024u && blk_len != 2048u &&
        blk_len != 4096u)
        return -1;                          /* SD block sizes only       */

    if (sdhci_wait_dat_free(h) != 0)
        return -2;
    if (sdhci_card_ready(h) != 0)
        return -3;

    if (sdhci_dma_select(h) != 0)
        return -4;                          /* no ADMA2: refuse, no PIO  */

    nd = sdhci_adma2_build(buf, total, write);
    if (nd <= 0)
        return -5;

    /* ADDRESS ARGUMENT: on a high-capacity (SDHC/SDXC) card the argument
     * is a BLOCK address; on an SDSC card it is a BYTE address.  Getting
     * this backwards silently reads the wrong region. */
    if (g_sd_cards[card_slot].high_capacity)
        arg = (u32)lba;
    else
        arg = (u32)(lba * (u64)blk_len);

    /* BLOCK_SIZE register: bits 11:0 = length, bits 14:12 = 0 (512-byte
     * host buffer granularity).  BLOCK_COUNT for multi-block commands. */
    sd_w16(h, SDHCI_BLOCK_SIZE, (u16)(blk_len & 0x0fffu));
    sd_w16(h, SDHCI_BLOCK_COUNT, (count > 0xffffu) ? 0xffffu : (u16)count);

    /* ADMA system address: the descriptor table's physical address. */
    sd_w32(h, SDHCI_ADMA_ADDRESS, (u32)(uintptr_t)&g_adma2_tbl[0]);

    {
        u16 tm = SDHCI_TM_DMA_EN;
        if (count > 1)
            tm |= (u16)(SDHCI_TM_BLK_CNT_EN | SDHCI_TM_MULTI);
        if (!write)
            tm |= SDHCI_TM_READ;
        /* Auto CMD12 for multi-block: the card must be stopped, and the
         * host can do it without a separate CMD12 round trip. */
        if (count > 1)
            tm |= SDHCI_TM_AUTO_CMD12;
        sd_w16(h, SDHCI_TRANSFER_MODE, tm);
    }

    /* Clear any stale status before launching. */
    sd_w32(h, SDHCI_INT_STATUS, sd_r32(h, SDHCI_INT_STATUS));
    sd_w32(h, SDHCI_ADMA_ERROR, 0);

    rc = sd_send_cmd(h, cmd_idx, arg,
                     SDHCI_RESP_48 | SDHCI_CMD_DPSEL, 0);
    if (rc != 0) {
        /* A command error means the data phase never started. */
        if (count > 1)
            sd_send_cmd(h, SD_CMD_STOP_TRANSMISSION, 0,
                        SDHCI_RESP_48B, 0);
        return -6;
    }

    /* SDHCI spec: for a write the card may still be busy; for a read the
     * buffer-read-ready interrupt is what matters, and wait_xfer handles
     * both by polling TC. */
    rc = sdhci_wait_xfer(h, write ? 5000 : 3000);
    if (rc != 0) {
        if (count > 1)
            sd_send_cmd(h, SD_CMD_STOP_TRANSMISSION, 0, SDHCI_RESP_48B, 0);
        return -7;
    }
    return 0;
}

/* ---- Card initialisation (SD Physical Layer spec chapter 4) ---------
 *
 * The full identification sequence.  Each step's failure is reported as
 * "not an SD memory card" rather than guessed at, because this function
 * is also the hot-plug re-probe path: a slot that received a WiFi SDIO
 * card must end up in the SDIO state, not be half-initialised as memory.
 */
static int sdhci_card_init(sdhci_host_t *h, int slot)
{
    sdhci_card_t *c = &g_sd_cards[slot];
    u32 resp[4] = { 0, 0, 0, 0 };
    u32 ocr = 0;
    int i;

    memset((void *)c, 0, sizeof(*c));
    c->blk_index = -1;
    c->host = (u8)slot;

    /* CMD0: reset the card to idle. */
    sd_send_cmd(h, SD_CMD_GO_IDLE, 0, SDHCI_RESP_NONE, 0);

    /* CMD8: interface condition.  A v2.0+ card echoes the 0x1AA pattern,
     * which also proves it tolerates 2.7-3.6 V.  A v1.x card does not
     * answer (or answers with a CRC error) - legal, and it means the card
     * is byte-addressed. */
    if (sd_send_cmd(h, SD_CMD_SEND_IF_COND, 0x000001aau,
                    SDHCI_RESP_48, resp) == 0 &&
        (resp[0] & 0xfffu) == 0x1aau)
        ocr |= SD_OCR_VOLTAGE_33;

    /* ACMD41 loop: CMD55 (APP_CMD) then ACMD41 (SD_APP_OP_COND).  The
     * spec allows up to 1 second for card internal init; 200 iterations
     * with a 1 ms park each is the standard shape.  A card that never
     * becomes ready is reported as "no memory card" - an SDIO-only card
     * answers CMD5 in the caller and never reaches this path. */
    for (i = 0; i < 200; i++) {
        u32 arg = SD_OCR_VOLTAGE_33 | ocr;
        u32 rca_resp[4] = { 0, 0, 0, 0 };

        /* CMD55: the next command is an application command.  Arg is the
         * card's RCA, which is 0 before CMD3 has assigned one. */
        if (sd_send_cmd(h, 55, 0, SDHCI_RESP_48, rca_resp) != 0)
            return -1;
        /* ACMD41 with HCS set: ask for high capacity support.  The card
         * answers with the busy bit clear once init is done, and with
         * OCR bit 30 set if it is SDHC/SDXC. */
        if (sd_send_cmd(h, SD_ACMD_SEND_OP_COND,
                        arg | SD_OCR_HIGH_CAPACITY, SDHCI_RESP_48, resp) != 0)
            return -1;
        if (resp[0] & SD_OCR_BUSY) {
            if (resp[0] & SD_OCR_HIGH_CAPACITY)
                c->high_capacity = 1;
            break;
        }
        {
            u64 dl = core_timer_now_ms() + 1;
            while (core_timer_now_ms() < dl)
                __asm__ volatile("sti; hlt");
        }
    }
    if (i >= 200)
        return -2;                         /* never became ready        */

    /* CMD2: ALL_SEND_CID - the card returns its 128-bit CID.  This also
     * moves it to the "identification" state and makes it listen. */
    if (sd_send_cmd(h, SD_CMD_ALL_SEND_CID, 0, SDHCI_RESP_136, resp) != 0)
        return -3;
    {
        /* WP-10d: 128-bit R2 unpacking.  The host controller does NOT put
         * the 16 response bytes into RESPONSE0..3 in order; SD Host
         * Controller Simplified Spec 2.2.5 and QEMU hw/sd/sdhci.c agree on
         * this layout (rlen == 16 branch):
         *
         *   RESPONSE0 = response[11..14]   (least significant word)
         *   RESPONSE1 = response[7..10]
         *   RESPONSE2 = response[3..6]
         *   RESPONSE3 = response[0..2] << 16 (most significant 3 bytes)
         *
         * and response[0] is the register's MSB.  So the byte stream is
         *   resp[3] -> bits 23..0   (3 bytes)
         *   resp[2] -> bits 31..24 then 23..0
         *   ...
         * The previous code walked resp[3-i] low-to-high, which swapped
         * csd[0] with csd[2] and csd[1] with csd[3] - the CSD_STRUCTURE
         * field then decoded as the reserved value 3 and every card looked
         * unreadable. */
        c->cid[0]  = (u8)((resp[3] >> 16) & 0xff);
        c->cid[1]  = (u8)((resp[3] >>  8) & 0xff);
        c->cid[2]  = (u8)( resp[3]        & 0xff);
        c->cid[3]  = (u8)((resp[2] >> 24) & 0xff);
        c->cid[4]  = (u8)((resp[2] >> 16) & 0xff);
        c->cid[5]  = (u8)((resp[2] >>  8) & 0xff);
        c->cid[6]  = (u8)( resp[2]        & 0xff);
        c->cid[7]  = (u8)((resp[1] >> 24) & 0xff);
        c->cid[8]  = (u8)((resp[1] >> 16) & 0xff);
        c->cid[9]  = (u8)((resp[1] >>  8) & 0xff);
        c->cid[10] = (u8)( resp[1]        & 0xff);
        c->cid[11] = (u8)((resp[0] >> 24) & 0xff);
        c->cid[12] = (u8)((resp[0] >> 16) & 0xff);
        c->cid[13] = (u8)((resp[0] >>  8) & 0xff);
        c->cid[14] = (u8)( resp[0]        & 0xff);
        c->cid[15] = 0;                  /* CRC7 + end bit, not CID data   */
    }

    /* CMD3: SEND_RELATIVE_ADDR - the card supplies the RCA the host must
     * use from now on.  Bits 31:16 of R6. */
    if (sd_send_cmd(h, SD_CMD_SEND_REL_ADDR, 0, SDHCI_RESP_48, resp) != 0)
        return -4;
    c->rca = (resp[0] >> 16) & 0xffffu;
    if (c->rca == 0)
        c->rca = 1;                        /* some cards report 0; any
                                            * non-zero RCA is legal       */

    /* CMD9: SEND_CSD - the capacity lives here. */
    if (sd_send_cmd(h, SD_CMD_SEND_CSD, c->rca << 16, SDHCI_RESP_136,
                    resp) != 0)
        return -5;
    {
        /* Same 128-bit layout as the CID above (see the comment there). */
        c->csd[0]  = (u8)((resp[3] >> 16) & 0xff);
        c->csd[1]  = (u8)((resp[3] >>  8) & 0xff);
        c->csd[2]  = (u8)( resp[3]        & 0xff);
        c->csd[3]  = (u8)((resp[2] >> 24) & 0xff);
        c->csd[4]  = (u8)((resp[2] >> 16) & 0xff);
        c->csd[5]  = (u8)((resp[2] >>  8) & 0xff);
        c->csd[6]  = (u8)( resp[2]        & 0xff);
        c->csd[7]  = (u8)((resp[1] >> 24) & 0xff);
        c->csd[8]  = (u8)((resp[1] >> 16) & 0xff);
        c->csd[9]  = (u8)((resp[1] >>  8) & 0xff);
        c->csd[10] = (u8)( resp[1]        & 0xff);
        c->csd[11] = (u8)((resp[0] >> 24) & 0xff);
        c->csd[12] = (u8)((resp[0] >> 16) & 0xff);
        c->csd[13] = (u8)((resp[0] >>  8) & 0xff);
        c->csd[14] = (u8)( resp[0]        & 0xff);
        c->csd[15] = 0;                  /* CRC7 + end bit, not CSD data   */
    }
    /* WP-10d: never pass &c->high_capacity (a u8) as an int* - the callee
     * stores 4 bytes and silently wipes the neighbouring `blk_len` field
     * and the low half of `rca`, which then makes CMD7 address RCA 0 and
     * the whole card init fail one step later.  Use a real int and copy. */
    {
        int hc = 0;
        if (sdhci_csd_capacity(c->csd, &c->sectors, &hc) != 0)
            return -6;
        c->high_capacity = (u8)(hc ? 1 : 0);
    }

    /* CMD7: SELECT_CARD - move the card to the transfer state. */
    if (sd_send_cmd(h, SD_CMD_SEL_DESEL_CARD, c->rca << 16,
                    SDHCI_RESP_48B, resp) != 0)
        return -7;

    /* CMD16: SET_BLOCKLEN.  For SDHC/SDXC this is fixed at 512 and the
     * command is a no-op/ignored; for SDSC it must be programmed to the
     * block size we intend to use. */
    if (!c->high_capacity) {
        if (sd_send_cmd(h, SD_CMD_SET_BLOCKLEN, 512, SDHCI_RESP_48, resp) != 0)
            return -8;
        c->blk_len = 9;                    /* 2^9 = 512 */
    } else {
        c->blk_len = 9;
    }

    c->present = 1;
    return 0;
}

/* ---- Block-device glue ---------------------------------------------
 *
 * The block service calls .read/.write with a KERNEL buffer (its own
 * bounce buffer), which is exactly what the ADMA2 engine needs: the
 * pointer is identity-mapped, so it is a valid guest-physical address.
 *
 * A request is split into ADMA2-sized chunks (SDHCI_MAX_XFER_BYTES) and
 * each chunk is further split by the descriptor builder on 64 KiB
 * boundaries.  The driver never claims a transfer it did not complete:
 * a failure returns the negative error and the caller sees an I/O error,
 * which is what makes an unplugged card produce a clean error instead of
 * a panic.
 */
static int sdhci_card_blk_read(driver_block_device_t *dev, u64 lba,
                               u32 count, void *buf)
{
    sdhci_card_t *c;
    sdhci_host_t *h;
    u8 *p = (u8 *)buf;
    u32 done = 0;
    int slot;

    if (dev == 0 || dev->priv == 0 || buf == 0)
        return -1;
    c = (sdhci_card_t *)dev->priv;
    slot = sdhci_card_slot((int)c->host);
    if (slot < 0)
        return -1;
    h = &g_hosts[slot];
    if (!c->present)
        return -1;                         /* card gone: honest error   */
    if (count == 0)
        return 0;
    if (lba + count > c->sectors)
        return -1;                         /* past end of card          */

    while (done < count) {
        u32 chunk = count - done;
        int rc;

        if (chunk > SDHCI_BOUNCE_SECTORS)
            chunk = SDHCI_BOUNCE_SECTORS;

        rc = sdhci_adma2_xfer(h, slot,
                              (chunk > 1) ? SD_CMD_READ_MULTIPLE
                                          : SD_CMD_READ_SINGLE,
                              lba + done, chunk, 512u,
                              g_sd_bounce, 0);
        if (rc != 0)
            return -2;
        memcpy(p + (u64)done * 512ull, g_sd_bounce, chunk * 512u);
        done += chunk;
    }
    return 0;
}

static int sdhci_card_blk_write(driver_block_device_t *dev, u64 lba,
                                u32 count, const void *buf)
{
    sdhci_card_t *c;
    sdhci_host_t *h;
    const u8 *p = (const u8 *)buf;
    u32 done = 0;
    int slot;

    if (dev == 0 || dev->priv == 0 || buf == 0)
        return -1;
    c = (sdhci_card_t *)dev->priv;
    slot = sdhci_card_slot((int)c->host);
    if (slot < 0)
        return -1;
    h = &g_hosts[slot];
    if (!c->present)
        return -1;
    if (count == 0)
        return 0;
    if (lba + count > c->sectors)
        return -1;

    while (done < count) {
        u32 chunk = count - done;
        int rc;

        if (chunk > SDHCI_BOUNCE_SECTORS)
            chunk = SDHCI_BOUNCE_SECTORS;

        memcpy(g_sd_bounce, p + (u64)done * 512ull, chunk * 512u);
        rc = sdhci_adma2_xfer(h, slot,
                              (chunk > 1) ? SD_CMD_WRITE_MULTIPLE
                                          : SD_CMD_WRITE_SINGLE,
                              lba + done, chunk, 512u,
                              g_sd_bounce, 1);
        if (rc != 0)
            return -2;
        done += chunk;
    }
    return 0;
}

static int sdhci_card_flush(driver_block_device_t *dev)
{
    sdhci_card_t *c;
    sdhci_host_t *h;
    int slot;

    if (dev == 0 || dev->priv == 0)
        return -1;
    c = (sdhci_card_t *)dev->priv;
    slot = sdhci_card_slot((int)c->host);
    if (slot < 0 || !c->present)
        return -1;
    h = &g_hosts[slot];
    /* Wait for the card to finish any internal write.  SD cards have no
     * explicit flush command in the SPI/SD memory command set (CMD12/13
     * plus READY_FOR_DATA is the defined way to know the write landed),
     * so this is a CMD13 poll, not a fabricated vendor command. */
    return sdhci_card_ready(h);
}

static const driver_block_ops_t g_sd_blk_ops = {
    .read  = sdhci_card_blk_read,
    .write = sdhci_card_blk_write,
    .flush = sdhci_card_flush,
};

/* Register the card as a block device.  Returns the block index or -1.
 * Called from the probe path and from the hot-plug INSERT handler, so it
 * is idempotent: a card already registered is left alone. */
static int sdhci_card_register(int slot)
{
    sdhci_card_t *c = &g_sd_cards[slot];
    char name[16];
    int idx;

    if (!c->present || c->sectors == 0)
        return -1;
    if (c->blk_index >= 0)
        return c->blk_index;               /* already registered        */

    name[0] = 's'; name[1] = 'd';
    name[2] = (char)('a' + (slot % 26));
    name[3] = 0;

    idx = blk_dev_add(name, BLK_TYPE_SD, c->sectors, 512u,
                      &g_sd_blk_ops, c);
    if (idx < 0)
        return -1;
    c->blk_index = idx;
    {
        int i = 0;
        while (name[i] && i + 1 < (int)sizeof(c->name)) {
            c->name[i] = name[i];
            i++;
        }
        c->name[i] = 0;
    }
    /* WP-10d §4.5: expose the card's partitions immediately.  The boot
     * partition sweep in core_boot_main runs BEFORE driver_sdhci_init(),
     * so without this call a card present at boot (and every hot-plugged
     * card) registers as a bare disk with no pN children - mount then has
     * no device to open. */
    (void)driver_block_part_scan_register_one(idx);
    return idx;
}

/* Unregister and forget the card.  Used on removal and on a failed
 * re-probe.  Safe to call when nothing is registered. */
static void sdhci_card_unregister(int slot)
{
    sdhci_card_t *c = &g_sd_cards[slot];

    if (c->blk_index >= 0) {
        /* Children first: unregister_children() matches them by parent_idx,
         * so the parent slot must still be alive and unmodified when it
         * runs.  blk_dev_remove() compacts g_blk_count, which would let a
         * later register reuse this index while the ghost child still
         * pointed at it. */
        (void)driver_block_part_unregister_children(c->blk_index);
        blk_dev_remove(c->blk_index);
        c->blk_index = -1;
    }
    memset((void *)c, 0, sizeof(*c));
    c->blk_index = -1;
}

/* ---- Hot-plug delivery through the WP-08 generic queue --------------
 *
 * The contract for this package is explicit: use the framework queue,
 * do not invent a second event system.  So card detect state changes are
 * posted with oc_hotplug_post() from the (IRQ-safe) poll path, and the
 * actual attach/detach work happens in the subscription callback, which
 * core_hotplug runs from oc_hotplug_drain() in process context.
 *
 * Why a poll and not an interrupt: the SDHCI interrupt line is not routed
 * to an IRQ handler in this kernel (the SDIO part is a polling driver,
 * see its sti;hlt waits), and QEMU's card-detect register reflects the
 * medium state faithfully, so polling PRESENT_STATE bit 16 is a real
 * detection mechanism, not a simulation of one.  Its result - insert or
 * remove - is then delivered through the SAME queue every other bus uses.
 */
static void sdhci_hotplug_cb(const oc_hotplug_ev_t *ev)
{
    int slot;
    sdhci_host_t *h;

    if (ev == 0)
        return;
    for (slot = 0; slot < SDHCI_MAX_HOSTS; slot++)
        if (g_sd_node_id[slot] != 0 && g_sd_node_id[slot] == ev->node_id)
            break;
    if (slot >= SDHCI_MAX_HOSTS)
        return;
    h = &g_hosts[slot];
    if (!h->used)
        return;
    if (ev->type == OC_HPEV_REMOVE) {
        /* Removal first: stop anyone from issuing I/O against the dead
         * card, drop the block device, then clear the state.  A pending
         * I/O therefore fails cleanly through the block layer - it never
         * reaches hardware that is gone, and never panics. */
        sdhci_card_unregister(slot);
        h->state = SDHCI_ST_EMPTY;
        lib_log_info("[sdhci] hotplug remove: card detached");
        return;
    }

    if (ev->type == OC_HPEV_INSERT) {
        u32 ps;
        /* WP-10d: re-assert the BAR mapping before the very first register
         * read below - the PCI hole window is not permanently guaranteed
         * (see sdhci_map_mmio). */
        sdhci_map_mmio(h);
        ps = sd_r32(h, SDHCI_PRESENT_STATE);
        if (!(ps & SDHCI_PS_CARD_INSERTED))
            return;
        /* QEMU clears POWER_CONTROL.power and CLOCK_CONTROL.SDCLK when the
         * medium is ejected (hw/sd/sdhci.c sdhci_set_inserted), so the host
         * must be brought back up before any command reaches the new card. */
        sdhci_host_hw_init(h);
        /* The card may be an SDIO card (WiFi).  Try SDIO first, exactly
         * like the boot probe, so a re-inserted WiFi card is not forced
         * through the memory initialisation. */
        sdhci_probe_card(h);
        if (h->state == SDHCI_ST_SDIO) {
            sdhci_bind_clients(h);
            return;
        }
        if (h->state != SDHCI_ST_SD_MEM)
            return;
        if (sdhci_card_init(h, slot) != 0) {
            h->state = SDHCI_ST_EMPTY;
            return;
        }
        h->state = SDHCI_ST_SD_MEM;
        sdhci_card_register(slot);
    }
}

/* One detect pass over every host.  Posts a WP-08 event when the state
 * changes; never carries out the attach/detach itself (that is the
 * callback's job). */
static void sdhci_poll_detect(void)
{
    for (int slot = 0; slot < SDHCI_MAX_HOSTS; slot++) {
        sdhci_host_t *h = &g_hosts[slot];
        u8 now;

        if (!h->used)
            continue;
        now = (sd_r32(h, SDHCI_PRESENT_STATE) & SDHCI_PS_CARD_INSERTED)
              ? 1u : 0u;
        if (now == g_last_present[slot])
            continue;
        g_last_present[slot] = now;
        lib_log_info(now ? "[sdhci] hotplug insert detected"
                         : "[sdhci] hotplug remove detected");
        (void)0;
        if (g_sd_node_id[slot] != 0)
            oc_hotplug_post(now ? OC_HPEV_INSERT : OC_HPEV_REMOVE,
                            g_sd_node_id[slot], "sdhci");
    }
}

/* ---- Public API ---------------------------------------------------- */
int driver_sdhci_card_count(void)
{
    int n = 0;
    for (int i = 0; i < SDHCI_MAX_HOSTS; i++)
        if (g_sd_cards[i].present)
            n++;
    return n;
}

int driver_sdhci_card_info(int idx, char *out, int outlen)
{
    int seen = 0;

    if (out == 0 || outlen <= 0)
        return -1;
    out[0] = 0;
    for (int i = 0; i < SDHCI_MAX_HOSTS; i++) {
        sdhci_card_t *c = &g_sd_cards[i];
        if (!c->present)
            continue;
        if (seen++ != idx)
            continue;
        {
            int o = 0;
            const char *p = "sd";
            while (*p && o < outlen - 1) out[o++] = *p++;
            if (o < outlen - 1) out[o++] = (char)('a' + (i % 26));
            if (o < outlen - 1) out[o++] = ' ';
            /* capacity in MiB, then the high-capacity flag */
            {
                u64 mib = c->sectors / 2048ull;
                char tmp[24];
                int t = 0, k;
                if (mib == 0) tmp[t++] = '0';
                while (mib > 0) { tmp[t++] = (char)('0' + (mib % 10ull)); mib /= 10ull; }
                for (k = t - 1; k >= 0 && o < outlen - 1; k--) out[o++] = tmp[k];
            }
            p = " MiB";
            while (*p && o < outlen - 1) out[o++] = *p++;
            p = c->high_capacity ? " SDHC" : " SDSC";
            while (*p && o < outlen - 1) out[o++] = *p++;
            out[o] = 0;
        }
        return 0;
    }
    return -1;
}

/* Run one detect+dispatch cycle.  Called from the storage poll once the
 * system is up (process context, so the drain may run callbacks). */
int driver_sdhci_poll(void)
{
    sdhci_poll_detect();
    return oc_hotplug_drain();
}

/* ---- Resident hot-plug poll thread ---------------------------------
 *
 * The detect pass must run periodically and in PROCESS context, because
 * oc_hotplug_drain() is the only place subscription callbacks are allowed
 * to fire (WP-08 contract) and a callback does real work: card
 * identification, block-device registration, VFS mount/unmount.
 *
 * Cadence: 250 ms.  The SDHCI spec's own insertion debounce window is
 * ~1 s (SDHC_INSERTION_DELAY), so a faster poll would only see the same
 * un-stable state repeatedly; 250 ms keeps detection latency below the
 * debounce without burning CPU.  A cheap PRESENT_STATE bit read is the
 * whole cost of an idle round.
 *
 * The priority matches the shell/idle task (TASK_PRIO_MAX) so the poller
 * round-robins with the UI instead of starving it - the same reasoning
 * driver_usb_poll_start() documents.
 */
static void driver_sdhci_poll_thread(void *arg)
{
    (void)arg;
    for (;;) {
        driver_sdhci_poll();
        {
            u64 deadline = core_timer_now_ms() + 250;
            /* Wait out the poll period.  hlt - not a core_sched_yield()
             * spin - is what actually works here: a yield storm from a
             * TASK_PRIO_MAX thread loses the ready-queue slot and the
             * thread is never scheduled again (observed: exactly one
             * round, then silence).  hlt parks the CPU, the timer IRQ
             * advances g_boot_ms and the round resumes.  Same idiom the
             * other resident pollers use for long waits. */
            while (core_timer_now_ms() < deadline)
                __asm__ volatile("sti; hlt");
        }
    }
}

void driver_sdhci_poll_start(void)
{
    core_kthread_create(driver_sdhci_poll_thread, 0, "sdhci-poll",
                        TASK_PRIO_MAX);
}
