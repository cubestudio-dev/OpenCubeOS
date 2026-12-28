/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-11b-realtek-wired-nic-fix5 (K-07)
 * File: ocbl/efi/ocbl_ide.c
 * Purpose: the RAW flavor's native ATA disk backend over the legacy IDE
 *          task files.
 *
 *          After ExitBootServices the loader had exactly one "disk": the
 *          RAM copy of the boot medium (ocbl_ramdisk.c).  Every other disk
 *          of the machine - an installed system, its A/B volume, the
 *          OCIRE recovery disk - was invisible on the UEFI track, so slot
 *          scanning, A/B boot and recovery chaining existed on the BIOS
 *          track only (K-07).  After ExitBootServices the IDE controller
 *          belongs to whoever polls it, exactly as the kernel's own ATA
 *          driver does (drivers/storage/drv_storage_ata.c, whose recipe
 *          this follows: soft reset, signature, IDENTIFY, one LBA28
 *          sector per READ SECTORS command).
 *
 *          Scope: ATA disks on the four legacy IDE slots (primary and
 *          secondary channel, master and slave - the PIIX3/ICH IDE
 *          controllers of the pc machine and PC hardware in IDE mode).
 *          ATAPI devices are skipped (the boot medium already is drive 0
 *          in RAM).  Controllers without legacy task files - AHCI, NVMe,
 *          virtio-blk - are not driven here; the kernel's storage layer
 *          does not drive AHCI or NVMe either.
 */

#include "ocbl_efi_def.h"
#include "ocbl_ide.h"
#include "../common/ocbl_serial.h"

/* ---- port I/O ---- */
static inline u8 inb(u16 port) { u8 v; __asm__ volatile("inb %1, %0" : "=a"(v) : "dN"(port)); return v; }
static inline u16 inw(u16 port) { u16 v; __asm__ volatile("inw %1, %0" : "=a"(v) : "dN"(port)); return v; }
static inline void outb(u16 port, u8 v) { __asm__ volatile("outb %0, %1" :: "a"(v), "dN"(port)); }
static inline void outw(u16 port, u16 v) { __asm__ volatile("outw %0, %1" :: "a"(v), "dN"(port)); }
static inline void io_wait(void) { (void)inb(0x80); }

/* ---- the four slots ---- */
#define IDE_SLOTS 4
static const u16 g_base[IDE_SLOTS] = { 0x1F0, 0x1F0, 0x170, 0x170 };
static const u16 g_ctrl[IDE_SLOTS] = { 0x3F6, 0x3F6, 0x376, 0x376 };

/* task-file registers (offsets from the channel base) */
#define REG_DATA      0
#define REG_FEATURES  1
#define REG_COUNT     2
#define REG_LBA_LO    3
#define REG_LBA_MID   4
#define REG_LBA_HI    5
#define REG_DRIVE     6
#define REG_STATUS    7
#define REG_COMMAND   7
#define REG_ERROR     1
/* alternate status / device control (offsets from the control base) */
#define CTRL_CONTROL  0
#define CTRL_ALTSTAT  0

#define ST_ERR  0x01
#define ST_DRQ  0x08
#define ST_DF   0x20
#define ST_BSY  0x80

#define CMD_IDENTIFY      0xEC
#define CMD_READ_PIO     0x20
#define CMD_WRITE_PIO    0x30
#define CMD_FLUSH_CACHE   0xE7

#define WAIT_MAX_POLLS 400000          /* bounded: no device may hang the loader */

struct ide_disk {
    u8  slot;                         /* legacy slot index */
    u64 sectors;                      /* LBA28 addressable sectors */
};
static struct ide_disk g_disk[IDE_SLOTS];
static u32 g_count;

/* wait: BSY clear, and DRQ set when wanted.  0 = ok, 1 = no device on
 * the bus, -1 = timeout / error */
static int ide_wait(u16 base, int want_drq)
{
    for (u32 i = 0; i < WAIT_MAX_POLLS; i++) {
        u8 s = inb(base + REG_STATUS);
        if (s == 0xFF) return 1;
        if (want_drq && (s & (ST_ERR | ST_DF))) return -1;
        if ((s & ST_BSY) == 0 && (!want_drq || (s & ST_DRQ))) return 0;
        if (i > 64) io_wait();
    }
    return -1;
}

/* select the drive of the slot; 1 = nothing answers on the channel */
static int ide_select(u16 base, u8 slave)
{
    u8 val = (u8)(0xA0 | (slave << 4));   /* always LBA mode in the select */
    for (u32 i = 0; i < WAIT_MAX_POLLS; i++) {
        outb(base + REG_DRIVE, val);
        io_wait();
        u8 back = inb(base + REG_DRIVE);
        if ((back & 0x10) == (val & 0x10)) return 0;
        if (back == 0x00) return 1;
        if (back == 0xFF && inb(base + REG_STATUS) == 0xFF) return 1;
    }
    return 0;                               /* not confirmed: the signature decides */
}

/* IDENTIFY into `id` (256 words).  0 = ok, -1 = no disk */
static int ide_identify(u8 slot, u16* id)
{
    u16 base = g_base[slot];
    u8 slave = (u8)(slot & 1);

    if (ide_select(base, slave) == 1) return -1;

    /* soft reset of the channel, then nIEN kept set (the loader polls) */
    outb(g_ctrl[slot] + CTRL_CONTROL, 0x04);
    io_wait();
    outb(g_ctrl[slot] + CTRL_CONTROL, 0x02);
    io_wait();

    if (ide_wait(base, 0) != 0) return -1;
    /* an empty slot answers 0 (QEMU) or 0xFF (hardware) */
    if (inb(base + REG_STATUS) == 0x00) return -1;
    /* the ATAPI signature (0x14 0xEB) names a packet device: not a disk */
    if (inb(base + REG_LBA_MID) != 0x00 || inb(base + REG_LBA_HI) != 0x00) return -1;

    outb(base + REG_COMMAND, CMD_IDENTIFY);
    io_wait();
    if (ide_wait(base, 1) != 0) return -1;
    for (int i = 0; i < 256; i++)
        id[i] = inw(base + REG_DATA);
    return 0;
}

/* the LBA28 sector count of an IDENTIFY block: words 60-61 when the
 * device supports LBA (word 49 bit 9); never above the LBA28 ceiling */
static u64 ide_capacity(const u16* id)
{
    if (!(id[49] & 0x0100)) return 0;
    u64 s = (u64)id[60] | ((u64)id[61] << 16);
    if (s > 0x0FFFFFFFULL) s = 0x0FFFFFFFULL;
    return s;
}

/* one sector: READ / WRITE SECTORS (LBA28).  0 = ok */
static int ide_sector(u8 slot, u64 lba, int write, u8* buf)
{
    u16 base = g_base[slot];
    u8 slave = (u8)(slot & 1);
    u32 cur = (u32)lba;

    outb(base + REG_DRIVE, (u8)(0xE0 | (slave << 4) | ((cur >> 24) & 0x0F)));
    io_wait();
    if (ide_wait(base, 0) != 0) return -1;
    outb(base + REG_FEATURES, 0x00);
    outb(base + REG_COUNT, 1);
    outb(base + REG_LBA_LO, (u8)(cur & 0xFF));
    outb(base + REG_LBA_MID, (u8)((cur >> 8) & 0xFF));
    outb(base + REG_LBA_HI, (u8)((cur >> 16) & 0xFF));
    outb(base + REG_COMMAND, write ? CMD_WRITE_PIO : CMD_READ_PIO);
    io_wait();
    if (ide_wait(base, 1) != 0) return -1;
    u16* p = (u16*)buf;
    if (write) {
        for (int i = 0; i < 256; i++)
            outw(base + REG_DATA, p[i]);
    } else {
        for (int i = 0; i < 256; i++)
            p[i] = inw(base + REG_DATA);
    }
    io_wait();
    return 0;
}

/* ---- the contract ---- */

void ocbl_ide_init(void)
{
    g_count = 0;
    for (u8 slot = 0; slot < IDE_SLOTS; slot++) {
        u16 id[256];
        if (ide_identify(slot, id) != 0) continue;
        u64 cap = ide_capacity(id);
        if (cap == 0) continue;
        struct ide_disk* d = &g_disk[g_count++];
        d->slot = slot;
        d->sectors = cap;
        ocbl_serial_puts("[ide] disk ");
        ocbl_serial_dec((u64)(g_count - 1));
        ocbl_serial_puts(": ");
        ocbl_serial_dec(cap);
        ocbl_serial_puts(" sectors (512 B) on the ");
        ocbl_serial_puts(slot < 2 ? "primary" : "secondary");
        ocbl_serial_puts(slot & 1 ? " slave" : " master");
        ocbl_serial_puts(" slot\r\n");
    }
    if (g_count == 0)
        ocbl_serial_puts("[ide] no ATA disk on the legacy task files\r\n");
}

u32 ocbl_ide_count(void) { return g_count; }

u64 ocbl_ide_sectors(u32 idx) { return idx < g_count ? g_disk[idx].sectors : 0; }

bool ocbl_ide_read(u32 idx, u64 lba, u16 nsec, void* buf)
{
    if (idx >= g_count || nsec == 0 || buf == 0) return false;
    struct ide_disk* d = &g_disk[idx];
    if (lba + (u64)nsec > d->sectors) return false;
    u8* out = (u8*)buf;
    for (u16 s = 0; s < nsec; s++)
        if (ide_sector(d->slot, lba + s, 0, out + (u32)s * 512) != 0)
            return false;
    return true;
}

bool ocbl_ide_write(u32 idx, u64 lba, u16 nsec, const void* buf)
{
    if (idx >= g_count || nsec == 0 || buf == 0) return false;
    struct ide_disk* d = &g_disk[idx];
    if (lba + (u64)nsec > d->sectors) return false;
    const u8* in = (const u8*)buf;
    for (u16 s = 0; s < nsec; s++)
        if (ide_sector(d->slot, lba + s, 1, (u8*)(in + (u32)s * 512)) != 0)
            return false;
    /* the flags sector must be on the medium before the loader hands over */
    u16 base = g_base[d->slot];
    outb(base + REG_DRIVE, (u8)(0xE0 | ((d->slot & 1) << 4)));
    io_wait();
    outb(base + REG_COMMAND, CMD_FLUSH_CACHE);
    io_wait();
    (void)ide_wait(base, 0);
    return true;
}
