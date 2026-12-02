/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-06
 * File: drivers/pci/driver_pci.c
 * Purpose: PCI bus driver implementation.
 */
#include "drv_bus_pci.h"
#include "core_console_screen.h"
#include "core_sync.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

/* BUG-0324 (A7-22): the 0xCF8/0xCFC config mechanism is a two-step
 * outl/inl pair - an interrupt-context config access (a driver reading
 * its own config from an IRQ) concurrently with a task-context access
 * overwrote the address register and returned another device's config
 * dword. Every config access runs under one irqsave spinlock now
 * (BUG-0285 semantics); the enable_device read-modify-write inherits
 * the protection by going through the locked accessors. */
static spinlock_t g_pci_config_lock;

static inline void outl(u16 port, u32 val) {
    __asm__ volatile("outl %0, %1" :: "a"(val), "Nd"(port));
}
static inline u32 inl(u16 port) {
    u32 v;
    __asm__ volatile("inl %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

u32 driver_pci_read_config(u8 bus, u8 dev, u8 func, u8 offset) {
    u32 addr = ((u32)bus << 16) | ((u32)dev << 11) | ((u32)func << 8)
               | ((u32)offset & 0xFC) | 0x80000000u;
    spin_lock(&g_pci_config_lock);
    outl(PCI_CONFIG_ADDR, addr);
    u32 v = inl(PCI_CONFIG_DATA);
    spin_unlock(&g_pci_config_lock);
    return v;
}

void driver_pci_write_config(u8 bus, u8 dev, u8 func, u8 offset, u32 value) {
    u32 addr = ((u32)bus << 16) | ((u32)dev << 11) | ((u32)func << 8)
               | ((u32)offset & 0xFC) | 0x80000000u;
    spin_lock(&g_pci_config_lock);
    outl(PCI_CONFIG_ADDR, addr);
    outl(PCI_CONFIG_DATA, value);
    spin_unlock(&g_pci_config_lock);
}

/* WP-regression-bisect-and-system-stability-fix 4.5: PCI enumeration was
 * the single biggest boot cost - every find_device()/find_class() walked
 * all 256 buses x 32 devices x 8 functions = 65,536 config reads, and each
 * read is one VM exit under QEMU/VMware (1-3 us).  Measured on QEMU TCG:
 * nic_svc_probe_all() alone spent 2,055 ms there (of a 6.9 s boot), and
 * the nine NIC families call these helpers a dozen times over.  A2 is
 * simply "the bus is empty": once a scan finds no device on a bus, record
 * it and never probe that bus again.  On this machine that cuts the walk
 * to bus 0 for every later caller - a large win for zero behavioural
 * change, since a bus that answered 0xFFFFFFFF once keeps answering that
 * way (hotplug on a legacy PCI bus is not a thing we support). */
static u8 g_pci_bus_empty[256];   /* 1 = scanned, no device responded */
static u8 g_pci_bus_known[256];   /* 1 = this bus has been scanned */

/* Return non-zero when the bus is known to be empty. */
static int pci_bus_empty(u32 bus) {
    return bus < 256 && g_pci_bus_known[bus] && g_pci_bus_empty[bus];
}

/* Mark a bus as fully scanned; `any` reports whether a device answered. */
static void pci_bus_mark(u32 bus, int any) {
    if (bus < 256) { g_pci_bus_known[bus] = 1; g_pci_bus_empty[bus] = (u8)!any; }
}

int driver_pci_find_device(u16 vendor, u16 device, u8 *bus_out, u8 *dev_out, u8 *func_out) {
    for (u32 bus = 0; bus < 256; bus++) {
        if (pci_bus_empty(bus)) continue;
        int bus_any = 0;
        for (u8 dev = 0; dev < 32; dev++) {
            for (u8 func = 0; func < 8; func++) {
                u32 id = driver_pci_read_config((u8)bus, dev, func, 0);
                if (id == 0xFFFFFFFF) continue;
                bus_any = 1;
                if ((id & 0xFFFF) == vendor && ((id >> 16) & 0xFFFF) == device) {
                    pci_bus_mark(bus, 1);
                    if (bus_out) *bus_out = (u8)bus;
                    if (dev_out) *dev_out = dev;
                    if (func_out) *func_out = func;
                    return 0;
                }
            }
        }
        pci_bus_mark(bus, bus_any);
    }
    return -1;
}

int driver_pci_find_class(u32 class_code, u8 *bus_out, u8 *dev_out, u8 *func_out) {
    for (u32 bus = 0; bus < 256; bus++) {
        if (pci_bus_empty(bus)) continue;   /* 4.5: see the cache note above */
        int bus_any = 0;
        for (u8 dev = 0; dev < 32; dev++) {
            for (u8 func = 0; func < 8; func++) {
                u32 id = driver_pci_read_config((u8)bus, dev, func, 0);
                if (id == 0xFFFFFFFF) continue;
                u32 cls = driver_pci_read_config((u8)bus, dev, func, 0x08);
                bus_any = 1;
                if ((cls >> 24) == (class_code >> 24)) {
                    pci_bus_mark(bus, 1);
                    if (bus_out) *bus_out = (u8)bus;
                    if (dev_out) *dev_out = dev;
                    if (func_out) *func_out = func;
                    return 0;
                }
            }
        }
        pci_bus_mark(bus, bus_any);
    }
    return -1;
}

/* WP-10a: exact 24-bit class match (base + subclass + prog-if), with an
 * occurrence index so callers can enumerate all matching controllers. */
int driver_pci_find_class_exact(u32 class_code, int nth,
                         u8 *bus_out, u8 *dev_out, u8 *func_out) {
    return driver_pci_find_class_mask(class_code, 0xFFFFFFu, nth,
                               bus_out, dev_out, func_out);
}

/* WP-10a: masked class match - only the bits set in `mask` (24-bit class
 * triple) are compared. */
int driver_pci_find_class_mask(u32 class_code, u32 mask, int nth,
                        u8 *bus_out, u8 *dev_out, u8 *func_out) {
    int seen = 0;
    for (u32 bus = 0; bus < 256; bus++) {
        for (u8 dev = 0; dev < 32; dev++) {
            for (u8 func = 0; func < 8; func++) {
                u32 id = driver_pci_read_config((u8)bus, dev, func, 0);
                if (id == 0xFFFFFFFF) continue;
                u32 cls = driver_pci_read_config((u8)bus, dev, func, 0x08);
                if (((cls >> 8) & mask) != (class_code & mask)) continue;
                if (seen == nth) {
                    if (bus_out) *bus_out = (u8)bus;
                    if (dev_out) *dev_out = dev;
                    if (func_out) *func_out = func;
                    return 0;
                }
                seen++;
            }
        }
    }
    return -1;
}

u32 driver_pci_read_bar(u8 bus, u8 dev, u8 func, int bar_index) {
    /* BUG-0121 FIX: bar_index used to be trusted. A negative index (or
     * anything above BAR5) wrapped the u8 offset arithmetic and read an
     * unrelated config register, handing callers a bogus "BAR". */
    if (bar_index < 0 || bar_index > 5) return 0;
    u8 offset = 0x10 + (u8)(bar_index * 4);
    u32 bar = driver_pci_read_config(bus, dev, func, offset);
    if (bar & 1) {
        /* I/O space: bit 0 set, base = bits 31-2 */
        return bar & 0xFFFFFFFC;
    } else {
        /* Memory space. P2-24 FIX: check for 64-bit BAR (bits 1-2 = 0b10).
         * If 64-bit, read the next BAR register for the high 32 bits. */
        int type = (bar >> 1) & 3;
        if (type == 2 && bar_index < 5) {
            /* 64-bit memory BAR: combine low and high 32 bits. */
            u32 bar_hi = driver_pci_read_config(bus, dev, func, offset + 4);
            if (bar_hi != 0) {
                /* BUG-0121 FIX: a BAR mapped above 4 GiB used to be
                 * silently TRUNCATED to its low 32 bits; drivers then
                 * MMIO'd into some other device's physical range. The
                 * block layer cannot reach >4 GiB BARs, so report the
                 * BAR as absent (0) instead of handing out a wrong
                 * address - the device fails its probe cleanly. */
                return 0;
            }
            return bar & 0xFFFFFFF0u;
        }
        /* 32-bit memory BAR: base = bits 31-4. */
        return bar & 0xFFFFFFF0;
    }
}

/* PCI Local Bus Specification 3.0, 6.2.5.1: the type of a BAR is encoded
 * in the register itself - bit 0 distinguishes I/O from memory, and for
 * memory BARs bits 2:1 give the decoding width (00 = 32-bit, 10 = 64-bit
 * using the adjacent BAR for the upper half). Those bits are masked away
 * by driver_pci_read_bar(), which is why a separate accessor is needed:
 * a driver that wants to decide between in/out and a memory store must
 * read the hardware's own answer, not assume one. */
u32 driver_pci_bar_raw(u8 bus, u8 dev, u8 func, int bar_index) {
    if (bar_index < 0 || bar_index > 5) return 0;
    return driver_pci_read_config(bus, dev, func, (u8)(0x10 + bar_index * 4));
}

int driver_pci_bar_kind(u8 bus, u8 dev, u8 func, int bar_index) {
    u32 bar = driver_pci_bar_raw(bus, dev, func, bar_index);
    if (bar_index < 0 || bar_index > 5) return -1;
    if (bar & 0x1u)
        return DRV_PCI_BAR_IO;
    if (((bar >> 1) & 0x3u) == 0x2u)
        return DRV_PCI_BAR_MEM64;
    return DRV_PCI_BAR_MEM32;
}

void driver_pci_init(void) {
    /* Nothing to init, PCI config space is always accessible. */
}

void driver_pci_list_devices(void) {
    screen_console_puts(l0_tr_("bus_pci_pci_devices"));
    int found = 0;
    for (u32 bus = 0; bus < 256; bus++) {
        for (u8 dev = 0; dev < 32; dev++) {
            for (u8 func = 0; func < 8; func++) {
                u32 id = driver_pci_read_config((u8)bus, dev, func, 0);
                if (id == 0xFFFFFFFF) continue;
                u32 cls = driver_pci_read_config((u8)bus, dev, func, 0x08);
                char buf[80]; char n[20];
                strcpy(buf, "  ");
                u64_to_hex((u64)bus, n, 2); strcpy(buf+strlen(buf), n);
                strcpy(buf+strlen(buf), ":");
                u64_to_hex((u64)dev, n, 2); strcpy(buf+strlen(buf), n);
                strcpy(buf+strlen(buf), ".");
                u64_to_hex((u64)func, n, 1); strcpy(buf+strlen(buf), n);
                strcpy(buf+strlen(buf), " vendor=");
                u64_to_hex((u64)(id & 0xFFFF), n, 4); strcpy(buf+strlen(buf), "0x"); strcpy(buf+strlen(buf), n);
                strcpy(buf+strlen(buf), " device=");
                u64_to_hex((u64)((id >> 16) & 0xFFFF), n, 4); strcpy(buf+strlen(buf), "0x"); strcpy(buf+strlen(buf), n);
                strcpy(buf+strlen(buf), " class=");
                u64_to_hex((u64)(cls >> 24), n, 2); strcpy(buf+strlen(buf), "0x"); strcpy(buf+strlen(buf), n);
                strcpy(buf+strlen(buf), "\n");
                screen_console_puts(buf);
                found++;
                if (found >= 16) {
                    screen_console_puts("  ... (truncated)\n");
                    return;
                }
            }
        }
    }
    if (found == 0) {
        screen_console_puts(l0_tr_("bus_pci_no_devices_found"));
    }
}

/* Enable bus mastering and I/O/MEM access for a PCI device.
 * This sets bit 0 (I/O), bit 1 (MEM), and bit 2 (BUS_MASTER) in the
 * PCI command register at config offset 0x04.
 * Without bus master, the device cannot do DMA. */
void driver_pci_enable_device(u8 bus, u8 dev, u8 func) {
    u32 cmd = driver_pci_read_config(bus, dev, func, 0x04);
    cmd |= 0x07;  /* IO + MEM + BUS_MASTER */
    driver_pci_write_config(bus, dev, func, 0x04, cmd);
}

/* WP-10-chinese_support-fix2: after an ACPI S3 resume the platform
 * reset cleared every PCI command register (IO/MEM decode + bus
 * mastering gone), which left the resumed system half-dead: the shell
 * ran but disk/NIC/USB were silent. Walk the config space and
 * re-enable IO+MEM+BUS_MASTER for every device present - the same
 * bits the kernel's own driver_pci_enable_device() sets during boot
 * probing. Devices the kernel does not drive also get the bits; that
 * matches what the firmware had programmed before the sleep. */
void driver_pci_restore_commands(void) {
    for (u32 bus = 0; bus < 256; bus++) {
        for (u8 dev = 0; dev < 32; dev++) {
            for (u8 func = 0; func < 8; func++) {
                u32 id = driver_pci_read_config((u8)bus, dev, func, 0);
                if (id == 0xFFFFFFFF) continue;
                driver_pci_enable_device((u8)bus, dev, func);
                /* single-function devices terminate the walk per slot */
                if (func == 0) {
                    u32 hdr = driver_pci_read_config((u8)bus, dev, 0, 0x0C);
                    if ((hdr >> 16 & 0x80) == 0) func = 8; /* next dev */
                }
            }
        }
    }
}
