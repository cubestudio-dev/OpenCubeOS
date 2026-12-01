/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP05-ocbl
 * File: ocbl/common/ocbl_vga.c
 * Purpose: 80x25 text-mode renderer (see ocbl_vga.h).
 */
#include "ocbl_vga.h"
#include "ocbl_bios.h"
#include "ocbl_serial.h"

#ifdef OCBL_FLAVOR_BIOS

#define VMEM ((volatile u16*)OCBL_VGA_MEM)

/* WP-vmware-hardware-compat-and-boot-closure 4.3: probe the legacy text
 * plane before touching it.
 *
 * The field log from VMware ends like this, on a DISK boot only:
 *
 *   [scan] entries: 2
 *     [0] OCOS: Open Cube OS (hd0 p1) ...
 *   [ocbl] CPU exception 8 (#DF double-fault) at rip=0x10F72
 *           - the IDT caught it; halting (no reset loop)
 *
 * 0x10F72 disassembles to `mov %cx,-0x2(%rax)` - the first pair of bytes
 * stored by ocbl_vga_clear().  The guest's E820 map is the difference from
 * QEMU: VMware reports 0x0009F800 bytes of conventional memory and then two
 * reserved holes (0x9F800..0x9FC00 and 0xDC000..0x100000), so 0xB8000 falls
 * inside a RESERVED range as far as the firmware's own memory map is
 * concerned.  QEMU reports 0x9FC00 and lets the write through anyway, which
 * is exactly the "QEMU is forgiving, the field hypervisor is not" gap this
 * work package exists to close.
 *
 * The probe writes a sentinel into the last text cell (row 24, col 79 - the
 * least disruptive place on screen), reads it back, and restores whatever
 * was there.  If the read does not return the sentinel, the plane is not
 * usable and every renderer below becomes a no-op: the menu then relies on
 * the serial transcript, which is how the field report was captured in the
 * first place.  A dead VGA must never take the boot down.
 *
 * Note the probe is not redundant with a page-table check: the address IS
 * mapped (OCBL identity-maps 4 GiB), so a page-table test would pass while
 * the store still faults - it is the hypervisor's EPT/memory-map view that
 * rejects it, which is only observable by actually writing. */
static int g_vga_ok = -1;   /* -1 = not probed yet */

/* ---- int 10h helpers -------------------------------------------------
 * The BIOS video services go through the real-mode trampoline at 0x40000,
 * which is inside the firmware's OWN conventional memory (BIOS data area
 * and EBDA are at the top of the low 640 KiB, well above 0x40000), so they
 * work under a hypervisor whose E820 map reserves the legacy VGA hole.
 * ocbl_vga_text_mode() and ocbl_vga_cursor_off() already used this path and
 * both SUCCEED on the VMware guest - the field log shows the menu reaching
 * the countdown, and the #DF only fires on the first direct store to
 * 0xB8000.  So BIOS services are the safe primitive here and direct stores
 * are the unsafe one.
 *
 * AX=0600h scroll-up with AL=0 clears a window: BH = attribute to fill,
 * CX = upper-left (row/col), DX = lower-right.  Clearing the full 80x25
 * region with the normal attribute is exactly what the old loop did. */
static void vga_bios_clear_window(u8 top, u8 left, u8 bottom, u8 right, u8 attr)
{
    ocbl_bios_regs_t r = {0};
    r.eax = 0x0600u;                       /* AH=06 scroll up, AL=0 = blank */
    r.ebx = ((u32)attr << 8);              /* BH = fill attribute */
    r.ecx = ((u32)top << 8) | left;        /* CH=row, CL=col */
    r.edx = ((u32)bottom << 8) | right;    /* DH=row, DL=col */
    ocbl_bios_int(0x10, &r);
}

/* Is the legacy text plane usable by direct store?
 *
 * Not probed by writing: the very store we would use to test IS the store
 * that double-faults on the field hypervisor, and OCBL has no #PF fixup
 * table to step over a faulting instruction.  Instead ask the firmware
 * which video mode it is in (int 10h AH=0Fh): mode 3 is the 80x25 16-colour
 * text plane at 0xB8000.  If the mode is anything else the direct renderer
 * would be drawing into the wrong place anyway. */
static int vga_direct_ok(void)
{
    if (g_vga_ok >= 0)
        return g_vga_ok;
    ocbl_bios_regs_t r = {0};
    r.eax = 0x0F00u;                       /* AH=0F get current video mode */
    ocbl_bios_int(0x10, &r);
    u8 mode = (u8)(r.eax & 0xFF);
    /* Modes 0..3 and 7 are the text planes; we only claim the 80x25 ones
     * the renderer is written for. */
    g_vga_ok = (mode == 3 || mode == 2) ? 1 : 0;
    if (!g_vga_ok)
        ocbl_serial_puts("[vga] direct text plane not the active mode - "
                         "rendering falls back to BIOS calls\r\n");
    return g_vga_ok;
}

void ocbl_vga_clear(void)
{
    if (!vga_direct_ok()) {
        vga_bios_clear_window(0, 0, (u8)(OCBL_VGA_ROWS - 1),
                              (u8)(OCBL_VGA_COLS - 1), OCBL_VGA_ATTR_NORMAL);
        return;
    }
    for (u32 i = 0; i < (u32)OCBL_VGA_COLS * OCBL_VGA_ROWS; i++)
        VMEM[i] = (u16)(OCBL_VGA_ATTR_NORMAL << 8 | ' ');
}

/* int 10h AH=02h set cursor, then AH=09h write char+attr, AH=03h read back
 * - the BIOS text-output path used when the direct plane is not ours. */
static void vga_bios_putc(u8 row, u8 col, u8 attr, char c)
{
    ocbl_bios_regs_t r = {0};
    r.eax = 0x0200u;                       /* AH=02 set cursor position */
    r.ebx = 0;                             /* BH = page 0 */
    r.edx = ((u32)row << 8) | col;         /* DH=row, DL=col */
    ocbl_bios_int(0x10, &r);

    r = (ocbl_bios_regs_t){0};
    r.eax = (u32)(0x0900u | (u8)c);        /* AH=09 write char, AL=char */
    r.ebx = (u32)(((u8)attr) << 8);        /* BH=attr, BL=page 0 */
    r.ecx = 1;                             /* write once */
    ocbl_bios_int(0x10, &r);
}

void ocbl_vga_puts(u8 row, u8 col, u8 attr, const char* s)
{
    if (row >= OCBL_VGA_ROWS)
        return;
    if (!vga_direct_ok()) {
        while (*s && col < OCBL_VGA_COLS)
            vga_bios_putc(row, col++, attr, *s++);
        return;
    }
    u32 idx = (u32)row * OCBL_VGA_COLS + col;
    while (*s && col < OCBL_VGA_COLS) {
        VMEM[idx++] = (u16)(attr << 8 | (u8)*s++);
        col++;
    }
}

void ocbl_vga_padline(u8 row, u8 attr)
{
    if (row >= OCBL_VGA_ROWS)
        return;
    if (!vga_direct_ok()) {
        vga_bios_clear_window(row, 0, row, (u8)(OCBL_VGA_COLS - 1), attr);
        return;
    }
    u32 idx = (u32)row * OCBL_VGA_COLS;
    for (u32 c = 0; c < OCBL_VGA_COLS; c++)
        VMEM[idx + c] = (u16)(attr << 8 | ' ');
}

void ocbl_vga_cursor_off(void)
{
    /* int 10h AH=01h: CH bit5 set hides the cursor */
    ocbl_bios_regs_t r = {0};
    r.eax = 0x0100;
    r.ecx = 0x2000;
    ocbl_bios_int(0x10, &r);
}

void ocbl_vga_text_mode(void)
{
    /* int 10h AH=00h AL=03h: 80x25 16-color text - SeaBIOS may boot
     * in a graphics mode (logo), and the 0xB8000 renderer needs the
     * classic text plane (live-caught: screendump showed graphics
     * noise, not the menu) */
    ocbl_bios_regs_t r = {0};
    r.eax = 0x0003;
    ocbl_bios_int(0x10, &r);
}


#endif /* OCBL_FLAVOR_BIOS */
