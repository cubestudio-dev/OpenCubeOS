/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-05/WP-07
 * File: drivers/block/driver_block_ata.c
 * Purpose: ATA/IDE PIO driver (LBA28, polling, no IRQ).
 *
 * We support up to four drives on two channels (primary 0x1F0, secondary
 * 0x170). Each channel has a master and a slave. Reads/writes use 16-bit
 * PIO DATA IN/OUT (rep insw / rep outsw emitted as a tight loop).
 *
 * Status register bits:
 *   0x80 ERR  - error
 *   0x40 DRQ  - data request (ready to transfer)
 *   0x20 SRV  - service
 *   0x10 DF   - drive fault
 *   0x08  - data index
 *   0x01  - error
 *
 * This driver does NOT use interrupts; it spins on the status register's
 * BSY/DRQ bits. That's fine for a hobby kernel.
 */
#include "drv_storage_ata.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "drv_time_tsc.h"   /* WP-compat-and-security-hardening B3: TSC wall-clock deadlines */
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

/* ---- Port I/O helpers ---- */

static inline void outb(u16 p, u8  v) { __asm__ volatile("outb %0, %1" :: "a"(v),  "Nd"(p)); }
static inline void outw(u16 p, u16 v) { __asm__ volatile("outw %0, %1" :: "a"(v),  "Nd"(p)); }
static inline u8   inb (u16 p)        { u8  v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline u16  inw (u16 p)        { u16 v; __asm__ volatile("inw %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline void io_wait(void)      { outb(0x80, 0); }

/* ---- ATA register offsets from the channel base ---- */
#define ATA_REG_DATA     0
#define ATA_REG_ERROR    1
#define ATA_REG_FEATURES 1
#define ATA_REG_COUNT    2
#define ATA_REG_LBA_LO   3
#define ATA_REG_LBA_MID  4
#define ATA_REG_LBA_HI   5
#define ATA_REG_DRIVE    6
#define ATA_REG_STATUS   7
#define ATA_REG_COMMAND  7

/* Control register (offset from control base). */
#define ATA_REG_CONTROL  0

/* Status bits. */
#define ATA_SR_ERR   0x01
#define ATA_SR_DRQ   0x08
#define ATA_SR_DF    0x20
#define ATA_SR_BSY   0x80

/* Commands. */
#define ATA_CMD_READ_PIO    0x20
#define ATA_CMD_WRITE_PIO   0x30
#define ATA_CMD_IDENTIFY    0xEC
/* WP-lapic-and-iso9660-fix: ATAPI (packet interface). An optical drive
 * answers the reset signature with LBA_MID=0x14 / LBA_HI=0xEB, which the
 * ATA-only probe treats as "not a device" - so before this the kernel could
 * not see a CD/DVD at all and an ISO9660 volume had nothing to be mounted
 * from. */
#define ATA_CMD_PACKET      0xA0
#define ATAPI_SIG_MID       0x14
#define ATAPI_SIG_HI        0xEB
#define ATAPI_BLOCK_SIZE    2048   /* user block of an optical volume */
#define ATA_SR_DRDY         0x40

/* ---- WP-lapic-and-iso9660-fix: ATAPI entry points (defined below) ---- */
int  driver_block_atapi_detect(int drive);
int  driver_block_atapi_capacity(int drive, u32 *sectors_out);
int  driver_block_atapi_read(int drive, u64 lba, int count, void *buf);
void driver_block_atapi_register_blk(void);

/* Channel bases. */
static const u16 g_chan_base[4]    = { 0x1F0, 0x1F0, 0x170, 0x170 };
static const u16 g_chan_ctrl[4]    = { 0x3F6, 0x3F6, 0x376, 0x376 };

/* Drive select byte (LBA mode | slave bit). */
static u8 driver_block_ata_drive_select(int drive) {
    u8 head = 0xE0;             /* LBA mode, master */
    if (drive & 1) head = 0xF0; /* slave */
    return head;
}

/* Wait for BSY to clear and - with want_drq - for DRQ to be set.
 * Returns 0 when the device is ready, 1 when no device answers on the
 * channel (the status port reads all ones), -1 on error or timeout.
 *
 * WP-compat-and-security-hardening B3: wall-clock bounded (TSC) -
 * iteration counts are no time bound at all on a hypervisor (each inb
 * is a VM exit).
 * WP-severe-fix-and-closure B-vmx1: PACED - one status read per ~50 us
 * of wall clock.  B3 bounded the wait TIME; this bounds the VM-EXIT
 * COUNT, which is the actual VMware boot-crawl driver.
 *
 * WP-11b-realtek-wired-nic-fix2 (the boot that comes up without
 * programs, KI-WP11B-13 item 3): two changes.
 *   Budget: 100 ms -> 2 s.  QEMU applies a software reset (SRST) in a
 *   bottom half, so the device really stays BSY until the emulator's
 *   main loop runs.  On an overloaded host the whole emulator is not
 *   scheduled for 100 ms and more at a time; the old wait then gave up
 *   before the reset had been applied, the optical drive was not
 *   detected, no block device was registered and the boot mounted an
 *   empty ramfs ("root: NO MEDIUM"): measured 2-4 % of the boots in the
 *   fix1 loops under load, 0 % with nothing else on the host.  A real
 *   drive answers in microseconds, so the longer budget costs nothing.
 *   Order: the status is read BEFORE the budget is judged on every
 *   iteration, so a device that became ready while the vCPU was not
 *   running is seen even when the wall clock has run out.
 *   No device: a status of all ones is a floating bus (an empty drive
 *   slot) - return at once instead of waiting out the budget; this also
 *   takes ~190 ms off every boot (three empty slots on the pc machine). */
#define ATA_WAIT_FAST_POLLS   16u       /* status reads before pacing starts */
#define ATA_WAIT_BUDGET_MS    2000u     /* wall-clock budget of one wait */
#define ATA_WAIT_MAX_POLLS    400000000ull   /* only for an uncalibrated TSC */
#define ATAPI_REGISTER_ATTEMPTS 3           /* passes of the ATAPI registration when no drive is found */
#define ATA_SELECT_BUDGET_MS 20u           /* wall-clock budget of one drive selection */

/* Select the unit of a channel - and make sure the selection was taken.
 *
 * WP-11b-fix2 (KI-WP11B-13 item 3, second shape - the boot that came up
 * with NO MEDIUM).  One boot of 200 on the release ISO (build 659, a
 * single guest on a quiet host) registered no block device while the
 * other 199 boots and the 200 of the parallel loop found cd0: the probe
 * of the optical drive answered "no packet device" and printed nothing.
 * Found with QEMU's own trace of the IDE registers (hw/ide/core.c,
 * 10.0.13): a software reset is applied in a bottom half of the
 * emulator's main loop, but the control-register write sets BSY on every
 * unit of the channel at once, and a task-file write - the drive-select
 * register is one - is dropped while the active unit has BSY or DRQ
 * (ide_ctrl_write, ide_ioport_write).  The probe of the EMPTY slave
 * answers "not busy" at once (an empty unit's status reads clear) while
 * the channel is still resetting, the slave left selected; the next
 * select of the master on that channel was then dropped and the probe
 * read the empty unit's registers: cylinder low/high 0xFF/0xFF - all
 * ones, neither an ATA (0x00/0x00) nor an ATAPI (0x14/0xEB) signature.
 * (Until WP-11b-fix3 this comment said "signature 0/0".  That value is
 * what a channel with no drive at all answers - 0x1f4/0x1f5 in the
 * trace; the channel that carries the drive answered 0xFF/0xFF on both
 * selects, boot/injection/trace-build659-3000us.txt.)
 * A host that runs the emulator's main loop thread late by more than
 * the 90-250 us between the two probes is enough.  Measured by
 * delaying the emulator's main-loop notifications: build 659 comes up
 * NO MEDIUM at all 8 injected delays (1.5 ms to 300 ms), the fixed
 * build normally at all of them (boot transcripts of WP-11b-fix2,
 * archived evidence).  The
 * status wait on a unit WITH a drive covers the reset already (BSY is
 * visible there); the hole was the select right after a probe of an
 * empty unit.
 * The register is read back after the write: every unit of the channel
 * answers with the value written (bit 4 is the unit).  While it does
 * not match, the channel is busy and the write is repeated.
 * Returns 0 when the unit is selected; 1 when nothing answers on the
 * channel: a read-back of exactly zero (emulator behaviour; a real drive
 * answers bit 7), or all ones together with a status of all ones (a
 * floating bus - an empty channel, or a machine whose legacy IDE ports
 * nothing decodes, where waiting out the budget on every probe would
 * cost a quarter of a second per boot); -1 when the selection was not
 * confirmed within ATA_SELECT_BUDGET_MS.  The callers (the two reset-and-signature
 * probes) return "no drive" on 1 and go on exactly as before on -1: the
 * status and signature reads then decide, and the ATAPI registration is
 * repeated as a whole (driver_block_atapi_register_blk).  A device that
 * does not echo the register - not seen here; real hardware is
 * untested - costs the budget once per probe and is not lost.
 * A -1 is recorded in g_ata_select_unconfirmed: the ATAPI registration
 * repeats its pass only then (driver_block_atapi_register_blk). */
static int g_ata_select_unconfirmed;
/* WP-11b-realtek-wired-nic-fix5: set when a reset of a DETECTED optical
 * drive stayed busy through its whole wait (driver_block_ata_wait returns
 * -1).  The registration pass repeats then, as it does for an
 * unconfirmed selection: until this change such a pass ended as final
 * with no device (a boot of the release ISO attached to a hard-disk
 * boot, A/B chain battery, 2026-12-29: READ CAPACITY failed twice, both
 * recoveries timed out, cd0 was never registered and the programs of the
 * disc were missing while three boots of the same command line around it
 * registered the drive). */
static int g_atapi_reset_stalled;
static int driver_block_ata_select(u16 base, u8 value) {
    u64 t0 = driver_tsc_read();
    u64 hz = 0;
    (void)driver_tsc_calibrated(&hz, (const char **)0);
    u64 budget = hz ? hz / 1000ull * ATA_SELECT_BUDGET_MS : 0u;
    for (u64 i = 0; i < ATA_WAIT_MAX_POLLS; i++) {
        outb(base + ATA_REG_DRIVE, value);
        io_wait();
        u8 back = inb(base + ATA_REG_DRIVE);
        if ((back & 0x10) == (value & 0x10)) return 0;
        if (back == 0x00) return 1;
        if (back == 0xFF && inb(base + ATA_REG_STATUS) == 0xFF) return 1;   /* floating */
        if (budget && driver_tsc_read() - t0 > budget) { g_ata_select_unconfirmed = 1; return -1; }
        if (i >= ATA_WAIT_FAST_POLLS) driver_tsc_pause_us(50);
    }
    g_ata_select_unconfirmed = 1;
    return -1;
}

static int driver_block_ata_wait(u16 base, int want_drq) {
    u64 t0 = driver_tsc_read();
    u64 hz = 0;
    (void)driver_tsc_calibrated(&hz, (const char **)0);
    u64 budget = hz ? hz / 1000ull * ATA_WAIT_BUDGET_MS : 0;
    for (u64 i = 0; i < ATA_WAIT_MAX_POLLS; i++) {
        u8 s = inb(base + ATA_REG_STATUS);
        if (s == 0xFF) return 1;                 /* no device on the bus */
        if (want_drq) {
            if (s & ATA_SR_ERR) return -1;
            if (s & ATA_SR_DF)  return -1;
        }
        if ((s & ATA_SR_BSY) == 0 && (!want_drq || (s & ATA_SR_DRQ))) return 0;
        if (budget && driver_tsc_read() - t0 > budget) return -1;
        if (i >= ATA_WAIT_FAST_POLLS) driver_tsc_pause_us(50);
    }
    return -1;
}

/* Wait for BSY to clear. Returns 0 on success, -1 on timeout or no device. */
static int driver_block_ata_wait_bsy(u16 base) {
    return (driver_block_ata_wait(base, 0) == 0) ? 0 : -1;
}

/* Wait for DRQ to set (and BSY clear). Returns 0 on success, -1 on
 * timeout, error or no device. */
static int driver_block_ata_wait_drq(u16 base) {
    return (driver_block_ata_wait(base, 1) == 0) ? 0 : -1;
}

static void ata_log_num(u64 v) {
    char n[24];
    u64_to_str(v, n);
    screen_console_puts(n);
}

/* ---- Public API ---- */

void driver_block_ata_init(void) {
    /* Disable interrupts on both channels via the control register
     * (bit 1 = nIEN). */
    outb(g_chan_ctrl[0], 0x02);
    outb(g_chan_ctrl[2], 0x02);

    /* Probe and report. */
    for (int d = 0; d < 4; d++) {
        if (driver_block_ata_detect(d)) {
            char msg[60];
            const char *chan = (d < 2) ? "primary" : "secondary";
            const char *role = (d & 1) ? "slave" : "master";
            strcpy(msg, l0_tr_("storage_ata_ata"));
            strcpy(msg + strlen(msg), chan);
            strcpy(msg + strlen(msg), " ");
            strcpy(msg + strlen(msg), role);
            strcpy(msg + strlen(msg), " present\n");
            screen_console_puts(msg);
        }
    }
}

int driver_block_ata_detect(int drive) {
    if (drive < 0 || drive > 3) return 0;
    u16 base = g_chan_base[drive];
    u16 ctrl = g_chan_ctrl[drive];

    /* Select the drive (and make sure the channel took the selection).
     * Nothing answers on the channel: no drive.  Not confirmed within the
     * budget: go on - the status and the signature below decide. */
    if (driver_block_ata_select(base, driver_block_ata_drive_select(drive)) == 1)
        return 0;
    /* Issue a soft reset, then wait. */
    outb(ctrl + ATA_REG_CONTROL, 0x04);  /* SRST */
    io_wait();
    /* fix3: clear SRST AND nIEN (was 0x02 = nIEN set, IRQ line masked).
     * With nIEN=1 QEMU never raises the IDE interrupt line, and the
     * Bus-Master status bit BMIS.INT is set from that very line - so a
     * pure-polling DMA read saw BMIS==0 forever and ~25% of early boots
     * lost their first READ DMA ("fat32: read boot sector failed").
     * The kernel keeps the PIC line masked itself (no ATA IRQ handler
     * is registered), so unmasking nIEN at the device is safe here. */
    outb(ctrl + ATA_REG_CONTROL, 0x00);  /* clear SRST + nIEN */
    io_wait();
    /* Wait for BSY clear. */
    if (driver_block_ata_wait_bsy(base) < 0) return 0;
    /* A drive that is present answers READY once it is not busy.  A status
     * of zero - neither busy, ready, in error nor requesting data - is an
     * empty drive slot (QEMU answers zero for a unit without a backend;
     * real hardware reads all ones there).  WP-11b-fix2: returning here
     * saves the IDENTIFY below, which nothing would answer: with the
     * 2 s wait budget an empty slot would otherwise cost two seconds per
     * probe (measured: 10 s on a two-slot machine). */
    if (inb(base + ATA_REG_STATUS) == 0x00) return 0;
    /* Read signature: LBA_MID and LBA_HI must be 0x00 0x00 for ATA. */
    u8 mid = inb(base + ATA_REG_LBA_MID);
    u8 hi  = inb(base + ATA_REG_LBA_HI);
    if (mid != 0x00 || hi != 0x00) return 0;
    /* Issue IDENTIFY to confirm. */
    outb(base + ATA_REG_COMMAND, ATA_CMD_IDENTIFY);
    io_wait();
    if (driver_block_ata_wait_drq(base) < 0) return 0;
    /* Drain the 256-word IDENTIFY data so the drive is in a clean state. */
    for (int i = 0; i < 256; i++) {
        (void)inw(base + ATA_REG_DATA);
    }
    return 1;
}

int driver_block_ata_read_sectors(int drive, u64 lba, int count, void *buf) {
    if (drive < 0 || drive > 3) return -1;
    if (count <= 0) return 0;
    if (lba + (u64)count > 0x10000000ULL) return -2;  /* LBA28 limit */
    u16 base = g_chan_base[drive];
    u8 *out = (u8 *)buf;

    for (int s = 0; s < count; s++) {
        u32 cur = (u32)(lba + (u64)s);
        /* Select drive + LBA top 4 bits. */
        outb(base + ATA_REG_DRIVE, (u8)(driver_block_ata_drive_select(drive) | ((cur >> 24) & 0x0F)));
        io_wait();
        outb(base + ATA_REG_FEATURES, 0x00);
        outb(base + ATA_REG_COUNT, 1);
        outb(base + ATA_REG_LBA_LO, (u8)(cur & 0xFF));
        outb(base + ATA_REG_LBA_MID, (u8)((cur >> 8) & 0xFF));
        outb(base + ATA_REG_LBA_HI, (u8)((cur >> 16) & 0xFF));
        outb(base + ATA_REG_COMMAND, ATA_CMD_READ_PIO);
        io_wait();
        if (driver_block_ata_wait_drq(base) < 0) {
            /* fix3 diag: intermittent early-boot mount failure was
             * traced to this path (PIO ops active when the BMDMA
             * registration lost the IDENTIFY race). Log the status. */
            u8 st = inb(base + ATA_REG_STATUS);
            u8 err = inb(base + ATA_REG_ERROR);
            screen_console_puts(l0_tr_("storage_ata_ata_pio_read_drq_timeout_lba"));
            char n[12]; u64_to_str(cur, n);
            screen_console_puts(n);
            screen_console_puts(" st=");
            u64_to_hex(st, n, 2); screen_console_puts(n);
            screen_console_puts(" err=");
            u64_to_hex(err, n, 2); screen_console_puts(n);
            screen_console_puts("\n");
            return (s > 0) ? s : -3;
        }
        /* Read 256 16-bit words = 512 bytes. */
        u16 *p = (u16 *)(out + s * 512);
        for (int i = 0; i < 256; i++) {
            p[i] = inw(base + ATA_REG_DATA);
        }
        /* Tiny delay between sectors. */
        io_wait();
    }
    return count;
}

int driver_block_ata_write_sectors(int drive, u64 lba, int count, const void *buf) {
    if (drive < 0 || drive > 3) return -1;
    if (count <= 0) return 0;
    if (lba + (u64)count > 0x10000000ULL) return -2;
    u16 base = g_chan_base[drive];
    const u8 *in = (const u8 *)buf;

    for (int s = 0; s < count; s++) {
        u32 cur = (u32)(lba + (u64)s);
        outb(base + ATA_REG_DRIVE, (u8)(driver_block_ata_drive_select(drive) | ((cur >> 24) & 0x0F)));
        io_wait();
        outb(base + ATA_REG_FEATURES, 0x00);
        outb(base + ATA_REG_COUNT, 1);
        outb(base + ATA_REG_LBA_LO, (u8)(cur & 0xFF));
        outb(base + ATA_REG_LBA_MID, (u8)((cur >> 8) & 0xFF));
        outb(base + ATA_REG_LBA_HI, (u8)((cur >> 16) & 0xFF));
        outb(base + ATA_REG_COMMAND, ATA_CMD_WRITE_PIO);
        io_wait();
        if (driver_block_ata_wait_drq(base) < 0) return (s > 0) ? s : -3;
        /* Write 256 16-bit words. */
        const u16 *p = (const u16 *)(in + s * 512);
        for (int i = 0; i < 256; i++) {
            outw(base + ATA_REG_DATA, p[i]);
        }
        /* Flush via the cache-flush command (0xE7) — wait for BSY clear. */
        outb(base + ATA_REG_COMMAND, 0xE7);
        io_wait();
        if (driver_block_ata_wait_bsy(base) < 0) return (s + 1 < count) ? (s + 1) : -4;
    }
    return count;
}

/* ---- WP-07 blk layer integration ---- */
#include "drv_storage_api.h"
#include "drv_framework.h"

static int driver_block_ata_blk_read(driver_block_device_t *dev, u64 lba, u32 count, void *buf) {
    int drive = (int)(uintptr_t)dev->priv;
    int rc = driver_block_ata_read_sectors(drive, lba, (int)count, buf);
    return (rc == (int)count) ? 0 : -1;
}

static int driver_block_ata_blk_write(driver_block_device_t *dev, u64 lba, u32 count, const void *buf) {
    int drive = (int)(uintptr_t)dev->priv;
    int rc = driver_block_ata_write_sectors(drive, lba, (int)count, buf);
    return (rc == (int)count) ? 0 : -1;
}

static const driver_block_ops_t driver_block_ata_blk_ops = { .read = driver_block_ata_blk_read, .write = driver_block_ata_blk_write };

/* Register all detected ATA drives with the block layer. Called after driver_block_init.
 * Uses driver_block_ata_detect() to check presence and IDENTIFY to read capacity.
 * WP-10a: driver_block_ata_dma_init() runs BEFORE this function and may already have
 * registered a drive with DMA ops — in that case do not register a second
 * (PIO) entry for the same device name. */
void driver_block_ata_register_blk(void) {
    for (int drive = 0; drive < 4; drive++) {
        if (driver_block_ata_detect(drive)) {
            char name[8] = "hd?";
            name[2] = 'a' + (char)drive;
            /* WP-10a: skip drives already registered by the BMDMA driver. */
            if (driver_block_find_device(name) >= 0) continue;
            /* Read capacity from IDENTIFY data (word 60-61). */
            u16 base = g_chan_base[drive];
            driver_block_ata_drive_select(drive);
            io_wait();
            outb(base + 2, 0); outb(base + 3, 0); outb(base + 4, 0); outb(base + 5, 0);
            outb(base + 7, 0xEC);  /* IDENTIFY */
            io_wait();
            u8 st = inb(base + 7);
            if (st == 0) continue;
            if (driver_block_ata_wait_bsy(base) < 0) continue;
            if (!(inb(base + 7) & 0x08)) continue;  /* DRQ */
            u16 id[256];
            for (int i = 0; i < 256; i++) id[i] = inw(base);
            u32 sectors = (u32)id[60] | ((u32)id[61] << 16);
            blk_dev_add(name, BLK_TYPE_ATA, sectors, 512, &driver_block_ata_blk_ops, (void*)(uintptr_t)drive);
        }
    }
}

/* ---- WP-10a: capacity query for the Bus-Master DMA driver ----
 * Same PIO IDENTIFY sequence as driver_block_ata_register_blk() above, wrapped as a
 * single-drive query.  Returns 0 on success, negative if the drive is
 * absent or the IDENTIFY data is unusable. */
int driver_block_ata_identify_capacity(int drive, u32 *sectors_out) {
    if (drive < 0 || drive > 3 || !sectors_out) return -1;
    if (!driver_block_ata_detect(drive)) return -1;
    u16 base = g_chan_base[drive];
    driver_block_ata_drive_select(drive);
    io_wait();
    outb(base + 2, 0); outb(base + 3, 0); outb(base + 4, 0); outb(base + 5, 0);
    outb(base + 7, 0xEC);  /* IDENTIFY DEVICE */
    io_wait();
    u8 st = inb(base + 7);
    if (st == 0) return -1;
    if (driver_block_ata_wait_bsy(base) < 0) return -1;
    if (!(inb(base + 7) & 0x08)) return -1;  /* DRQ */
    u16 id[256];
    for (int i = 0; i < 256; i++) id[i] = inw(base);
    u32 sectors = (u32)id[60] | ((u32)id[61] << 16);
    if (sectors == 0) return -1;
    *sectors_out = sectors;
    return 0;
}

/* ---- v2.0.0 file-local driver identity (collected at boot) ---- */
static int blk_probe_ata(void) { driver_block_ata_init();
    driver_block_ata_register_blk();   /* PIO registration (BMDMA-first skip) */
    /* WP-lapic-and-iso9660-fix: optical drives are ATAPI, so the ATA pass
     * above never sees them; register them so their ISO9660 volumes can be
     * mounted. */
    driver_block_atapi_register_blk();
    return 0; }
static const blk_drv_ops_t g_blk_probe_ata = { blk_probe_ata };
OC_DRIVER_DECL("block", "ata", &g_blk_probe_ata, "ATA/ATAPI PIO (legacy ISA IDE)");

/* ==================================================================
 * WP-lapic-and-iso9660-fix: ATAPI (optical) support
 *
 * A CD/DVD drive is an ATAPI device, not an ATA one:
 *   - the reset signature is LBA_MID=0x14 / LBA_HI=0xEB (ATA drives answer
 *     0x00/0x00), so driver_block_ata_detect() rejects it;
 *   - it is read with PACKET (0xA0) plus a 12-byte SCSI CDB;
 *   - its geometry comes from READ CAPACITY(10), not IDENTIFY DEVICE.
 *
 * Without this the kernel registers no block device for the optical drive,
 * so the ISO9660 driver has nothing to mount.
 * ================================================================== */

/* One reset-and-signature pass.  Returns 1 = ATAPI signature, 0 = no
 * device or another signature, -1 = the device stayed busy for the whole
 * wait (the emulator had no time to apply the reset). */
static int atapi_probe(int drive) {
    u16 base, ctrl;
    u8 mid, hi;
    int w;

    if (drive < 0 || drive > 3) return 0;
    base = g_chan_base[drive];
    ctrl = g_chan_ctrl[drive];

    /* WP-11b-fix2: make sure the channel took the selection before the
     * reset.  Nothing answers on the channel: no drive.  Not confirmed
     * within the budget: go on as before. */
    if (driver_block_ata_select(base, driver_block_ata_drive_select(drive)) == 1) return 0;
    outb(ctrl + ATA_REG_CONTROL, 0x04);   /* SRST */
    io_wait();
    outb(ctrl + ATA_REG_CONTROL, 0x00);   /* clear SRST + nIEN */
    io_wait();

    w = driver_block_ata_wait(base, 0);
    if (w < 0) { g_atapi_reset_stalled = 1; return -1; }
    if (w > 0) return 0;

    mid = inb(base + ATA_REG_LBA_MID);
    hi  = inb(base + ATA_REG_LBA_HI);
    return (mid == ATAPI_SIG_MID && hi == ATAPI_SIG_HI) ? 1 : 0;
}

int driver_block_atapi_detect(int drive) {
    /* WP-11b-fix2: a reset that did not complete is retried (the drive
     * may simply have had no time to be reset yet).  A device that
     * answers with another signature, or none at all, ends the probe. */
    for (int attempt = 1; attempt <= 3; attempt++) {
        int r = atapi_probe(drive);
        if (r >= 0) return r;
        if (attempt < 3) {
            screen_console_puts(l0_tr_("storage_ata_atapi_reset_timeout_prefix"));
            ata_log_num((u64)drive);
            screen_console_puts(l0_tr_("storage_ata_atapi_reset_timeout_mid"));
            ata_log_num((u64)attempt);
            screen_console_puts(l0_tr_("storage_ata_atapi_reset_timeout_tail"));
        }
    }
    return 0;
}

/* Bring a drive back after a failed packet command: the device sits in
 * the middle of a command it never finished; only a reset clears it.
 * Same sequence as the detection; returns 0 when the ATAPI signature
 * is back, -1 otherwise. */
static int atapi_recover(int drive) {
    return (atapi_probe(drive) == 1) ? 0 : -1;
}

/* PACKET command carrying a 12-byte CDB, transferring exactly `read_bytes`
 * of data phase into `read_buf` (0 = no data phase).
 *
 * The ATAPI byte-count limit MUST be programmed before the PACKET command and
 * must equal the transfer size: with it left at zero the drive expects an
 * unbounded transfer and READ CAPACITY(10)'s 8-byte reply fails. */
static int atapi_packet_bytes(int drive, const u8 cdb[12], void *read_buf,
                              u32 read_bytes) {
    u16 base = g_chan_base[drive];
    int i;

    outb(base + ATA_REG_DRIVE, driver_block_ata_drive_select(drive));
    for (i = 0; i < 4; i++) io_wait();

    (void)inb(base + ATA_REG_STATUS);
    outb(base + ATA_REG_FEATURES, 0x00);        /* PIO, no DMA */
    {
        u32 limit = read_bytes ? read_bytes : 0xFFFEu;
        if (limit > 0xFFFEu) limit = 0xFFFEu;
        outb(base + ATA_REG_LBA_MID, (u8)(limit & 0xFF));
        outb(base + ATA_REG_LBA_HI,  (u8)((limit >> 8) & 0xFF));
    }
    outb(base + ATA_REG_COUNT, 0x00);

    /* Wait until the device accepts a command (BSY clear).  WP-11b-fix2:
     * the four waits below used 100000 unpaced status reads as their
     * only bound - a few milliseconds under an emulator, far less than
     * a slow host needs to hand the emulator a sector of the medium.
     * They share the 2 s wall-clock wait of the detection now. */
    if (driver_block_ata_wait(base, 0) != 0) return -1;

    outb(base + ATA_REG_COMMAND, ATA_CMD_PACKET);
    for (i = 0; i < 4; i++) io_wait();

    /* The device asserts DRQ to request the CDB. */
    if (driver_block_ata_wait(base, 1) != 0) return -1;

    for (i = 0; i < 6; i++) {                   /* 12-byte CDB as 6 words */
        u16 w = (u16)cdb[i * 2] | ((u16)cdb[i * 2 + 1] << 8);
        outw(base + ATA_REG_DATA, w);
    }
    for (i = 0; i < 4; i++) io_wait();

    if (!read_buf || read_bytes == 0) {
        return (driver_block_ata_wait(base, 0) == 0) ? 0 : -1;
    }

    {
        u8 *out = (u8*)read_buf;
        u32 left = read_bytes;
        while (left) {
            u32 chunk = (left >= ATAPI_BLOCK_SIZE) ? ATAPI_BLOCK_SIZE : left;
            u32 words = (chunk + 1) / 2;
            if (driver_block_ata_wait(base, 1) != 0) return -1;
            for (i = 0; i < (int)words; i++) {
                u16 w = inw(base + ATA_REG_DATA);
                if ((u32)(i * 2) < chunk)     out[i * 2] = (u8)(w & 0xFF);
                if ((u32)(i * 2 + 1) < chunk) out[i * 2 + 1] = (u8)(w >> 8);
            }
            out  += chunk;
            left -= chunk;
            for (i = 0; i < 2; i++) io_wait();
        }
    }
    return 0;
}

/* Capacity without re-probing: the caller has already established that
 * `drive` is ATAPI (re-detecting issues a second SRST, which can disturb the
 * device immediately after the first probe). */
static int atapi_capacity_noprobe(int drive, u32 *sectors_out) {
    u8 cdb[12], buf[8];
    u32 last;

    if (!sectors_out) return -1;
    memset(cdb, 0, sizeof(cdb));
    cdb[0] = 0x25;                        /* READ CAPACITY(10) */
    for (int attempt = 1; attempt <= 3; attempt++) {
        if (atapi_packet_bytes(drive, cdb, buf, 8) != 0) {
            /* WP-11b-fix2: one failed command must not cost the drive
             * its registration. */
            if (attempt == 3) return -1;
            screen_console_puts(l0_tr_("storage_ata_atapi_capacity_retry_prefix"));
            ata_log_num((u64)drive);
            screen_console_puts(l0_tr_("storage_ata_atapi_attempt_mid"));
            ata_log_num((u64)attempt);
            screen_console_puts(l0_tr_("storage_ata_atapi_retry_tail"));
            if (atapi_recover(drive) != 0) return -1;
            continue;
        }

        /* READ CAPACITY(10) returns the LAST logical block (big-endian 32)
         * followed by the block length; the count is last + 1. */
        last = ((u32)buf[0] << 24) | ((u32)buf[1] << 16) |
               ((u32)buf[2] << 8)  | (u32)buf[3];
        if (last == 0) return -1;
        *sectors_out = last + 1;
        return 0;
    }
    return -1;
}

int driver_block_atapi_capacity(int drive, u32 *sectors_out) {
    if (!driver_block_atapi_detect(drive)) return -1;
    return atapi_capacity_noprobe(drive, sectors_out);
}

int driver_block_atapi_read(int drive, u64 lba, int count, void *buf) {
    u8 cdb[12];
    if (count <= 0) return 0;
    if (lba > 0xFFFFFFFFull) return -1;
    memset(cdb, 0, sizeof(cdb));
    cdb[0] = 0x28;                        /* READ(10) */
    cdb[2] = (u8)((lba >> 24) & 0xFF);
    cdb[3] = (u8)((lba >> 16) & 0xFF);
    cdb[4] = (u8)((lba >> 8) & 0xFF);
    cdb[5] = (u8)(lba & 0xFF);
    cdb[7] = (u8)((count >> 8) & 0xFF);
    cdb[8] = (u8)(count & 0xFF);
    /* WP-11b-fix2: a READ (10) that failed is retried after a reset of
     * the drive.  One failed block read at boot used to cost the whole
     * session: the ISO9660 driver could not read the records of /l1apps,
     * the scan reported "L1 apps: 0 program(s)" and nothing could be
     * started.  READ (10) is idempotent, so a retry is always safe. */
    for (int attempt = 1; attempt <= 3; attempt++) {
        if (atapi_packet_bytes(drive, cdb, buf,
                               (u32)count * ATAPI_BLOCK_SIZE) == 0) {
            if (attempt > 1) {
                screen_console_puts(l0_tr_("storage_ata_atapi_recovered_prefix"));
                ata_log_num((u64)drive);
                screen_console_puts(l0_tr_("storage_ata_atapi_recovered_mid"));
                ata_log_num((u64)(attempt - 1));
                screen_console_puts(l0_tr_("storage_ata_atapi_recovered_tail"));
            }
            return 0;
        }
        if (attempt == 3) break;
        screen_console_puts(l0_tr_("storage_ata_atapi_read_retry_prefix"));
        ata_log_num((u64)drive);
        screen_console_puts(l0_tr_("storage_ata_atapi_read_retry_mid"));
        ata_log_num(lba);
        screen_console_puts(l0_tr_("storage_ata_atapi_attempt_mid"));
        ata_log_num((u64)attempt);
        screen_console_puts(l0_tr_("storage_ata_atapi_retry_tail"));
        if (atapi_recover(drive) != 0) break;
    }
    return -1;
}

/* The block layer addresses 512-byte sectors; an optical drive transfers
 * 2048-byte blocks. 2048 = 4 x 512, so translate by reading the containing
 * block and copying the requested window out. */
static int atapi_blk_read(driver_block_device_t *dev, u64 lba, u32 count,
                          void *buf) {
    int drive;
    u8 *out = (u8*)buf;
    u64 block;
    u32 skip, need, nblk;
    u8 bounce[ATAPI_BLOCK_SIZE];

    if (!dev || !dev->priv || count == 0) return -1;
    drive = (int)(uintptr_t)dev->priv - 1;

    block = lba / 4;
    skip  = (u32)(lba % 4) * 512u;
    need  = skip + count * 512u;
    nblk  = (need + ATAPI_BLOCK_SIZE - 1) / ATAPI_BLOCK_SIZE;

    if (nblk == 1) {
        if (driver_block_atapi_read(drive, block, 1, bounce) != 0) return -1;
        memcpy(out, bounce + skip, count * 512u);
        return 0;
    }
    while (count) {
        u32 in_blk = ATAPI_BLOCK_SIZE - skip;
        u32 take   = count * 512u;
        if (take > in_blk) take = in_blk;
        if (driver_block_atapi_read(drive, block, 1, bounce) != 0) return -1;
        memcpy(out, bounce + skip, take);
        out   += take;
        count -= take / 512u;
        skip   = 0;
        block++;
    }
    return 0;
}

/* Optical media is read-only: refuse a write instead of dropping it. */
static int atapi_blk_write(driver_block_device_t *dev, u64 lba, u32 count,
                           const void *buf) {
    (void)dev; (void)lba; (void)count; (void)buf;
    return -1;
}

static const driver_block_ops_t g_atapi_blk_ops = {
    .read  = atapi_blk_read,
    .write = atapi_blk_write
};

void driver_block_atapi_register_blk(void) {
    /* WP-11b-fix2 (KI-WP11B-13 item 3, the boot that came up with NO
     * MEDIUM).  The ATAPI probe of a channel answers "no packet device"
     * when its reset is still pending (see driver_block_ata_select).  The
     * select is confirmed before every reset, which covers an emulator
     * whose main loop runs late by up to ATA_SELECT_BUDGET_MS.  When a
     * pass finds no drive AND a selection stayed unconfirmed in it (a
     * channel was still busy), the pass is repeated (ATAPI_REGISTER_ATTEMPTS
     * passes, a short pause between them): a later pass finds the drive
     * once the pending reset has run.  A pass in which every channel
     * answered cleanly is final - a machine without an optical drive on
     * the legacy IDE ports costs nothing, as before.  The pass is
     * repeated as well when the reset of a DETECTED drive stayed busy
     * through its whole wait (g_atapi_reset_stalled): such a drive fails
     * READ CAPACITY and stayed unregistered for the boot.  A drive that
     * answers its reset but refuses the command (an empty tray) is not
     * stalled and keeps the single pass. */
    int registered = 0;
    for (int attempt = 1; attempt <= ATAPI_REGISTER_ATTEMPTS; attempt++) {
        int unconfirmed;   /* a selection the pass could not confirm */
        int optical_no = 0;   /* optical devices are numbered cd0, cd1, ... */
        registered = 0;
        g_ata_select_unconfirmed = 0;
        g_atapi_reset_stalled = 0;
        for (int drive = 0; drive < 4; drive++) {
            char name[8];
            u32 blocks = 0;

            /* Detect ONCE per pass and reuse the answer: detect() issues a
             * SRST, and a second immediate call can miss the signature. */
            if (!driver_block_atapi_detect(drive)) continue;   /* (retries a reset that did not complete) */

            /* Number optical devices sequentially, NOT by IDE drive index: a CD
             * on the secondary channel is IDE drive 2, but it is the FIRST optical
             * device and both the bootloader and the user call it "cd0". Using the
             * drive index produced "cd2", so `mount cd0` could never find the
             * drive the bootloader had just booted from. */
            name[0] = 'c'; name[1] = 'd';
            name[2] = (char)('0' + optical_no); name[3] = 0;
            optical_no++;
            if (driver_block_find_device(name) >= 0) { registered++; continue; }

            if (atapi_capacity_noprobe(drive, &blocks) != 0) continue;

            /* Capacity is reported in 512-byte sectors, the block layer's unit. */
            blk_dev_add(name, BLK_TYPE_ATA, (u64)blocks * 4ull, 512,
                        &g_atapi_blk_ops, (void*)(uintptr_t)(drive + 1));
            registered++;
        }
        unconfirmed = g_ata_select_unconfirmed || g_atapi_reset_stalled;
        if (registered > 0 || !unconfirmed) return;   /* found, or nothing is busy: final */
        if (attempt < ATAPI_REGISTER_ATTEMPTS) {
            char b[96], n[12];
            strcpy(b, l0_tr_("storage_ata_atapi_pass_retry_prefix"));
            u64_to_str((u64)attempt, n); strcat(b, n);
            strcat(b, l0_tr_("storage_ata_atapi_pass_retry_tail"));
            screen_console_puts(b);
            /* let a late completion of the reset run before the next pass */
            driver_tsc_pause_us(20000);
        }
    }
}
