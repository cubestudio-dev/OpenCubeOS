/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP03 - kernel main entry (kmain).
 * 3.0.0-WP03: the L0 user plane is gone (oc> shell, commands, TUI,
 * IME all deleted); kmain is now a pure service-kernel boot: it
 * brings up the mechanisms (framebuffer console, IDT/PIC/timer,
 * PMM/VMM/heap, scheduler/sync, userspace), collects the driver /
 * service / L1-app declarations, probes the hardware, arms the
 * crash infrastructure, announces "L0 ready, waiting for L1" and
 * hands the machine to the default ring-3 entry (ush) via the L1
 * launcher.  The historical kmain bodies (self-test commands, the
 * ssh/sshd/net command wrappers) either died with the user plane or
 * were rescued into their owning services/ folders.
 *
 * =====================================================================
 * 3.0.0-WP03 G5: the BOOT DEPENDENCY CHAIN (the spec's five phases,
 * mapped onto this function - each phase prints a "boot chain N/4"
 * marker that the boot-order test asserts):
 *
 *   PHASE 1  kernel core mechanisms        (nothing above may depend
 *     serial/fb console, log, oc.* embed facts, banner, IDT/PIC,
 *     exceptions, PIT, keyboard/serial input, PMM/VMM/heap,
 *     scheduler/sync, userspace, registry collection, ACPI + PCIe +
 *     watchdog hardware + I2C/SMBus chipset, RTC + HPET time sources
 *
 *   PHASE 2  drivers + driver-free services   (interleaved: the two
 *     halves are independent of each other - VFS/ramfs need no
 *     driver, the block/USB/wireless/SD/BT/camera/misc drivers need
 *     no service; the boot log order within this phase is free)
 *     VFS + ramfs (driver-free services; encoding + the dynamic
 *     loader are demand-initialized on first use), block driver
 *     family probe (COLLECTED from .oc_drvs), SCSI, USB stack
 *
 *   PHASE 3  driver-dependent services     (each mounts/starts only
 *     FAT/exFAT/ext4 volume drivers + the /etc config + A/B slots
 *     (need the block family), the PM timer (needs ACPI + config),
 *     wireless families (need the fs for firmware files) + SDHCI,
 *     Bluetooth, camera, legacy ports, the network stack (needs the
 *     NIC family), the audio service (needs the snd family)
 *
 *   PHASE 4  interfaces ready              (everything is up: crash
 *     dump + crashlog + soft watchdog armed, the health monitor
 *     started, the auto-update check scheduled, the slot-B boot
 *     confirmed, the OCIRE embed boot-confirmation - on a supervised
 *     boot SIGNAL_OK + the i6300esb disarm + the whole-disk write
 *     protection + the protected agent)
 *
 *   PHASE 5  "L0 ready, waiting for L1"   (the expected terminal
 *     state of the L0 console: the launcher hands the machine to the
 *     default ring-3 entry, ush)
 * =====================================================================
 */
#include "types.h"
#include "arch_multiboot2.h"
#include "core_console_fb.h"
#include "core_console_font.h"
#include "core_console_screen.h"
#include "svc_font_engine.h"    /* 3.0.0-WP03: was l1_ext.h (services/l1/ grab-bag, split per root service) */
int l1_ext_self_test(void);  /* boot/l1_selftest.c - WP-01 extension self-test */
#include "svc_ipc_wp8a.h"   /* BUG-0254 FIX: the 21 int 0x80 wrappers get kernel-side callers (selftest step 8) */
#include "core_lib_log.h"
#include "core_lib_string.h"
#include "core_i18n_res.h"   /* P2A-L0-I18N: get_text(MSG_BOOT_*) FATAL lines */

/* WP-02 headers. */
#include "arch_idt.h"
#include "arch_pic.h"
#include "arch_exceptions.h"
#include "arch_irq.h"
#include "core_timer.h"
#include "drv_input_keyboard.h"
#include "drv_input_serial.h"
/* WP06g3-4.2: the serial tee with the configurable output encoding
 * (serial_encoding utf8|gbk) - the single conversion point for every
 * console byte that reaches COM1. */
#include "svc_display_serial_enc.h"
#include "core_kcap.h"      /* 3.0.0-WP03: captured-run infra + base hook */
#include "drv_input_console.h"

/* WP-03 headers. */
#include "core_mm_pmm.h"
#include "core_mm_vmm.h"
#include "core_mm_heap.h"

/* WP-04 headers. */
#include "core_sched.h"
#include "core_sync.h"
#include "core_usermode.h"
#include "svc_display_lang.h"   /* 3.0.0-WP03: console language (ex shell_lang) */
#include "core_i18n_lang.h"     /* WP-i18n-rebase-and-json-tool: dynamic language registry */
#include "svc_crash_core.h"   /* WP-11-crash_recovery */

/* WP-05 headers. */
#include "svc_fs_vfs.h"
#include "svc_fs_ramfs.h"
#include "svc_fs_root.h"        /* WP-vfs-real-root-and-l1-elf-loading: real root */
#include "drv_storage_ata.h"
#include "svc_fs_fat32.h"
#include "svc_crash_watchdog.h"     /* WP-12: watchdog subsystem init */
#include "svc_diag_kern.h"   /* 3.0.0-WP04: exception self-test block (boot step 11 + L1 exc op share the counter) */
#include "svc_health_core.h"       /* WP-12: health monitor init */

/* WP-06 headers. */
#include "svc_net_core.h"
#include "config_gen.h"   /* WP-13 multi-config: OC_CONFIG_* + stubs */
/* 3.0.0-WP03: the CJK display pipeline is unconditional (the
 * CONFIG_TUI / CONFIG_CHINESE gates are deleted with the TUI user
 * plane). */
#include "svc_font_chinese.h"
#include "svc_encoding_core.h"
#include "svc_font_render_cn.h"
#include "svc_display_cn.h"

void net_wl_fw_provider_install(void); /* 3.0.0-WP03 G2: wl firmware provider (services/net/wl_fw.c) */
#include "svc_block_drivers.h"
#include "svc_block_cache.h"
#include "svc_block_part.h"
#include "drv_storage_virtio_blk.h"
#include "drv_storage_nvme.h"
#include "drv_storage_ahci.h"      /* WP-10a: SATA */
#include "drv_storage_ata_dma.h"   /* WP-10a: Bus-Master IDE */
#include "svc_net_drivers.h"            /* WP-10b: NIC drivers + test/status commands */
#include "svc_selfhost_ab.h"       /* WP-10u: A/B slots + in-system update */
#include "svc_power_core.h"           /* WP-10d-fix2: shutdown/suspend/halt/reboot */
#include "svc_audio_drivers.h"             /* WP-10c: sound card drivers */
#include "drv_usb_core.h"              /* WP-10d: USB stack */
#include "drv_usb_hid.h"
#include "drv_usb_msc.h"
#include "drv_usb_serial.h"
#include "drv_usb_audio.h"
#include "svc_fs_exfat.h"
#include "svc_fs_ext4.h"
#include "svc_fs_iso9660.h"
#include "svc_fs_ntfs.h"
#include "drv_storage_disk_setup.h"   /* WP-10d-pre: abdisk/install/grub-install */
#include "bus_acpi.h"
#include "bus_smbios.h"
#include "bus_peripheral.h"
#include "bus_p2sb.h"
#include "bus_gpio.h"
#include "bus_spi.h"
#include "bus_uart.h"
#include "bus_lpc.h"               /* WP-10-input_chipset: ACPI core */
#include "bus_acpi_aml.h"           /* WP-10-input_chipset: AML interpreter */
#include "bus_acpi_power.h"         /* WP-10-input_chipset: S3/S4/S5 + SCI */
#include "bus_pci.h"                  /* WP-09a: unified PCI/PCIe bus layer */
#include "drv_bus_pcie.h"               /* WP-10-input_chipset: PCIe/MSI layer */
#include "drv_bus_i801.h"           /* WP-10-input_chipset: i801/PIIX4 I2C */
#include "drv_bus_smbus.h"              /* WP-10-input_chipset: SMBus protocol */
#include "drv_input_i2chid.h"       /* WP-10-input_chipset: touchpad */
#include "arch_lapic.h"                /* WP-10-input_chipset: LAPIC/MSI */
#include "drv_time_cmos_rtc.h"           /* WP-10-timer_rtc: CMOS RTC IRQ/alarm */
#include "drv_net_wireless.h"           /* WP-10-wireless_bluetooth: 802.11 core */
#include "drv_net_iwlwifi.h"            /* WP-10-wireless_bluetooth: Intel */
#include "drv_net_rtlwifi.h"            /* WP-10-wireless_bluetooth: Realtek */
#include "drv_net_ath.h"                /* WP-10-wireless_bluetooth: Atheros */
#include "drv_net_brcm.h"               /* WP-10-wireless_bluetooth: Broadcom */
#include "drv_storage_sdhci.h"              /* WP-10-wireless_bluetooth: SDHCI/SDIO */
#include "drv_misc_bt.h"                 /* WP-10-wireless_bluetooth: Bluetooth */
#include "drv_misc_camera.h"             /* WP-10-camera_misc: camera core */
#include "drv_misc_camera_uvc.h"         /* WP-10-camera_misc: UVC class */
#include "drv_misc_parallel.h"           /* WP-10-camera_misc: IEEE 1284 */
#include "drv_misc_gameport.h"           /* WP-10-camera_misc: game port */
#include "drv_misc_ir.h"                 /* WP-10-camera_misc: infrared */
#include "drv_storage_scsi.h"               /* WP-10-camera_misc: SCSI core */
#include "drv_storage_scsi_lsi.h"           /* WP-10-camera_misc: LSI HBA */
#include "drv_time_hpet.h"               /* WP-10-timer_rtc: HPET */
#include "drv_time_pmtimer.h"            /* WP-10-timer_rtc: ACPI PM timer */
#include "drv_time_tsc.h"                /* WP-compat-and-security-hardening B3: TSC cal + I/O deadlines */
#include "core_lib_config.h"   /* WP-09-fix5: /etc/opencube.conf */
const lib_config_backend_t *fs_config_backend(void); /* 3.0.0-WP03 G5: services/fs */
#include "core_lib_klog.h"     /* WP-12: unified kernel log */
#include "svc_klog_file.h"     /* 3.0.0-WP03 G5: services/klog (the on-disk sink) */
void crash_install_panic_handlers(void); /* 3.0.0-WP03 G5: services/crash */
#include "svc_selfhost_update.h"   /* WP-09-fix5: checkupdate */
#include "version_gen.h"   /* WP-10-tui-qa: version recompile trigger (Makefile note) */
#include "core_registry.h"
#include "svc_framework.h"
#include "drv_framework.h"
#include "core_drv_registry.h"   /* WP-08: metadata driver framework */
#include "svc_ocembed_core.h"      /* 3.0.0-WP03 G4: OCIRE embed (boot signal + agent) */
#include "core_boot_state.h"   /* 3.0.0-WP07a: the boot-state monitor */
#include "core_boot_splash.h"  /* WP-compat B5: the boot splash */
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

/* User program data (defined in usermode.c). */
/* 3.0.0-WP04 G11c: a 70-line block of dead `extern const u8
 * userprog_*[]` declarations (leftovers from the v2.x boot-time
 * self-test spawns that WP-03 removed - nothing referenced
 * them) is deleted together with the gzip registry switch:
 * those symbols no longer exist.  */
static inline void outb(u16 port, u8 v) {
    __asm__ volatile("outb %0, %1" :: "a"(v), "Nd"(port));
}
static inline u8 inb(u16 port) {
    u8 v;
    __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}
#define COM1 0x3F8
static void screen_serial_init(void) {
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x80);
    outb(COM1 + 0, 0x01);
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);
    outb(COM1 + 2, 0xC7);
    outb(COM1 + 4, 0x0B);
}
static void screen_serial_putc(char c) {
    /* B-vmx1 (WP-severe-fix-and-closure): the THRE wait is now bounded.
     * The raw loop spun on inb(COM1+5) forever when the UART is broken
     * or absent (an un-throttled port-I/O = VM-exit storm under
     * VMware); a healthy 16550 answers THRE on the first read, so the
     * cap only ever fires on dead hardware - and then we drop the byte
     * instead of hanging the boot. */
    for (int i = 0; i < 1000000; i++) {
        if (inb(COM1 + 5) & 0x20) {
            outb(COM1, (u8)c);
            return;
        }
    }
}
static void screen_serial_puts(const char *s) {
    while (*s) screen_serial_putc(*s++);
}
/* WP06g3-4.2: the console base hook now lives in services/display/
 * serial_enc.c (serial_enc_hook) - it tees through the configurable
 * output encoding (serial_encoding utf8|gbk) instead of raw bytes. */

/* Draw the splash banner. All ASCII - no em dash. */
static void draw_banner(void) {
    u32 band_color = screen_fb_rgb(0x18, 0x18, 0x28);
    screen_fb_fill_rect(0, 0, screen_fb_get_info()->width, 80, band_color);
    screen_console_move_cursor(2, 1);
    screen_console_putc(' ');
    screen_console_putc(' ');
    u32 saved_fg = screen_console_get()->fg_pixel;
    u32 saved_bg = screen_console_get()->bg_pixel;
    screen_console_get()->fg_pixel = screen_fb_rgb(0xFF, 0xFF, 0xFF);
    screen_console_get()->bg_pixel = band_color;
    screen_console_puts("Open Cube OS  [" OC_RELEASE_VERSION "]");
    screen_console_get()->fg_pixel = saved_fg;
    screen_console_get()->bg_pixel = saved_bg;
    screen_console_move_cursor(0, 4);
}

/* WP-02 boot log with real timestamps. */
static void lib_log_stage_ts(const char *stage, const char *status) {
    char tmp[80];
    char ts[16];
    core_timer_format_hms(core_timer_now_ms(), ts);
    int p = 0;
    tmp[p++] = '[';
    strcpy(tmp + p, ts); p += strlen(ts);
    tmp[p++] = ']'; tmp[p++] = ' ';
    strcpy(tmp + p, stage); p += strlen(stage);
    usize stage_len = strlen(stage);
    usize dot_count = 50 > stage_len ? (50 - stage_len) : 1;
    for (usize i = 0; i < dot_count; i++) tmp[p++] = '.';
    tmp[p++] = ' ';
    strcpy(tmp + p, status); p += strlen(status);
    tmp[p] = 0;
    screen_console_puts(tmp);
    screen_console_putc('\n');
    /* WP-12: mirror the boot stage into the unified klog ring (record
     * only - this line is already on the console) so dmesg shows the
     * full boot sequence. */
    klog_record(lib_log_status_is_failure(status)
                    ? KLOG_ERROR : KLOG_INFO, "boot", tmp);
}
#define OC_LOG_OK2(stage)    lib_log_stage_ts((stage), "OK")
#define OC_LOG_FAIL2(stage) lib_log_stage_ts((stage), "FAIL")

/* ---- Exception self-test ----
 * 3.0.0-WP04: the block moved VERBATIM to services/diag/diag_exc_test.c
 * (exported via diag_kern.h) so the boot self-test below and the ring-3
 * `exc` op share ONE counter - the exact v2.2.0 sharing between
 * kmain's boot test and the core/main.c shell command. */

/* ---- WP-11b-fix1 (KI-WP11B-11): the boot stack takeover ----
 *
 * kmain starts on the 32 KiB static stack of core_boot_entry.S, and that
 * stack sits directly above the boot page directories.  Measured on this
 * tree: the DSDT load of the AML interpreter recurses to its call-depth
 * limit (AML_MAX_CALL_DEPTH = 16 levels, about 1.8 KiB per level through
 * exec_one_term/call_method/exec_range) and leaves EIGHTY BYTES of that
 * stack - in every boot, not only in a failing one.  A timer tick that
 * arrives while the recursion is that deep pushes its own frames below the
 * stack bottom, i.e. into the tail of page directory #3, and replaces the
 * entries of the 3..4 GiB MMIO window with return addresses.  The kernel
 * repairs its own LAPIC entry (arch_lapic.c), but every user address space
 * created afterwards copies the damaged directory, and fork()'s page-table
 * walk then follows a text address as if it were a page table: the
 * "#GP in copy_user_address_space" halt of about one boot in sixty
 * (KI-WP11B-11; the same shape as the K-11 boot-stack overrun in
 * core_boot_entry.S).
 *
 * The static stack is 32 KiB because the kernel image must end below
 * 0x400000 (linker.ld), so it cannot simply grow.  As soon as the PMM and
 * the VMM are up, kmain therefore takes over a large stack from RAM - with
 * a guard page underneath, like every kthread stack - and continues the
 * boot there.  The static stack then only carries the short early phase
 * (measured: 1.5 KiB before this point). */
#define BOOT_STACK_PAGES 32        /* 128 KiB: 4x the deepest measured boot */

static void kmain_late(const char *cmdline);

/* Never returns when the stack was taken over. */
static void boot_stack_takeover(const char *cmdline) {
    u64 base = mem_pmm_alloc_contig(BOOT_STACK_PAGES);
    if (base == 0) {
        klog_write(KLOG_WARN, "boot",
                   "boot stack takeover: no %d contiguous pages, staying "
                   "on the static 32 KiB stack", BOOT_STACK_PAGES);
        return;
    }
    /* Guard page below the stack (WP-11-crash_recovery 4.4 rule): a boot
     * chain that outgrows even this stack raises #PF on the unmapped page
     * instead of overwriting whatever sits below it. */
    mem_vmm_split_huge_page(mem_vmm_kernel_as(), base);
    mem_vmm_unmap_page(mem_vmm_kernel_as(), base);
    {
        u64 probe;
        if (mem_vmm_is_mapped(mem_vmm_kernel_as(), base, &probe))
            klog_write(KLOG_WARN, "boot",
                       "boot stack takeover: guard page unmap FAILED at 0x%lx "
                       "(stack protection absent)", base);
    }
    {
        /* arch_boot_stack.S */
        extern void arch_boot_run_on_stack(u64 stack_top,
                                           void (*fn)(const char *),
                                           const char *arg);
        arch_boot_run_on_stack(base + (u64)BOOT_STACK_PAGES * PMM_PAGE_SIZE,
                               kmain_late, cmdline);
    }
}

void kmain(u64 magic, u64 mbi_phys) {
    /* ---- 0. Serial console ---- */
    screen_serial_init();
    serial_enc_init();   /* WP06g3-4.2: tee state (default utf8) */
    screen_serial_putc('\r'); screen_serial_putc('\n');
    screen_serial_puts("[oc] Open Cube OS " OC_RELEASE_VERSION " kmain entered\r\n");

    /* ---- 1. Validate multiboot2 ---- */
    if (magic != OC_MB2_MAGIC) {
        /* P2A-L0-I18N: the three kmain FATAL lines render through the
         * message resource (zh once `lang zh` persisted, en otherwise;
         * disp_lang_get() reads its static en default until the config
         * backend is up, so a boot-time failure is still English). */
        screen_serial_puts(get_text(MSG_BOOT_MB2_MAGIC_BAD));
        screen_serial_puts("\r\n");
        for (;;) { __asm__ volatile("hlt"); }
    }
    arch_multiboot2_info_t mbi;
    if (arch_multiboot2_parse(&mbi, (uintptr_t)mbi_phys) != 0) {
        screen_serial_puts(get_text(MSG_BOOT_MB2_PARSE));
        screen_serial_puts("\r\n");
        for (;;) { __asm__ volatile("hlt"); }
    }

    /* ---- 1a. 3.0.0-WP-09b: ACPI core FIRST ----
     *
     * The ACPI tables are parsed here, before the boot-state monitor and
     * therefore before the 6300ESB watchdog is touched. That ordering is
     * the whole point of this step: the watchdog needs config-space
     * access, and once ACPI is up it can go through the bus layer like
     * every other driver instead of reaching for the 0xCF8/0xCFC port pair
     * by hand (the "no platform address in a driver" rule).
     *
     * It is safe this early: the parser only walks firmware-published
     * tables inside the kernel's identity map, needs no heap and no
     * scheduler, and validates every header (signature, length,
     * checksum, bounds) before use. */
    if (acpi_init(mbi.rsdp_phys) == 0) {
    }

    /* ---- 1a-2. PCI/PCIe bus enumeration ----
     *
     * Enumerated here, right after ACPI, for the same reason ACPI moved
     * up: the 6300ESB watchdog below is a PCI device, and it must be
     * reached through the bus layer like everything else. The bus layer
     * needs the MCFG table to pick ECAM (hence after ACPI) and nothing
     * else: the early scan keeps its table in a static store (the heap is
     * not up yet) and publishes nothing into the device tree.
     *
     * Enumeration is cheap (one config cycle per present function) and
     * idempotent; the driver-probe phase later re-uses this table.
     *
     * WP-11b-fix5 (K-02): this call had been dropped by the WP-09b
     * rewrite while its comment stayed - the table stayed empty, every
     * boot reported "0 function(s)", the watchdog relay was reported
     * "absent" in every recorded boot, and a machine with a 6300ESB was
     * reset by the watchdog OCBL had armed, about 30 s after handoff. */
    (void)bus_pci_early_init();

    /* ---- 1b. 3.0.0-WP07a: the boot-state monitor comes alive ----
     * Parse the oc.* monitor facts from the command line (the
     * /HANGAT diagnostic halt, the oc.stmon=off disable), take the
     * 6300ESB watchdog over from OCBL's relay handoff, then record
     * stage 1: kmain is executing. */
    boot_state_early_init(mbi.cmdline);
    boot_state_advance(OCST_STAGE_KM_AIN_ENTERED);

    /* ---- 2. Framebuffer ---- */
    if (screen_fb_init(mbi.fb) != 0) {
        screen_serial_puts(get_text(MSG_BOOT_FB_INIT));
        screen_serial_puts("\r\n");
        for (;;) { __asm__ volatile("hlt"); }
    }

    /* ---- 3. Console + log + serial hook ---- */
    screen_console_init();
    /* WP-10-chinese_support: activate the mixed-width renderer (ASCII
     * output stays byte-identical; CJK codepoints render 16x16) and
     * load the embedded GB2312 font. */
    render_chinese_init();
    console_cn_init();
    lib_log_init();
    klog_init();     /* WP-12: unified kernel log, before any entry */
    screen_console_reset(screen_fb_rgb(0xE0, 0xE0, 0xE0),
                     screen_fb_rgb(0x10, 0x10, 0x14));
    core_kcap_set_base_hook(serial_enc_hook, NULL);

    /* WP-compat-and-security-hardening B5: the boot splash goes up
     * BEFORE the first console log line: from here on the screen
     * shows the centered logo + the phase progress bar, and every
     * kernel log byte is captured to klog (the background boot log -
     * /var/log/kernel.log + the serial transcript) instead of
     * scrolling past.  oc.splash=0 boots the classic way. */
    boot_splash_begin(mbi.cmdline);

    /* G5 boot chain marker: phase 1/4 - kernel core mechanisms (the
     * console/log stack above IS phase 1's first bring-up; the marker
     * prints the moment it can be seen) */
    OC_LOG_OK2("boot chain 1/4: kernel core mechanisms");

    /* ---- 3b. 3.0.0-WP03 G4: OCIRE embed facts ----
     * Parse the oc.* command-line facts the recovery supervisor
     * handed over (kexec) and capture the injected log-agent module.
     * On a normal GRUB boot nothing matches and the embed service
     * stays dormant.  Runs before the banner so a supervised boot is
     * distinguishable from the very first console lines. */
    ocembed_early_init(mbi.cmdline);

    /* ---- 4. Banner ---- */
    draw_banner();

    /* ---- 5. Boot log (WP-01 stages) ---- */
    lib_log_info("Open Cube OS - L0 kernel (" OC_RELEASE_VERSION ")");
    lib_log_info(l0_tr_("boot_main_apache_licensed_see_license"));
    screen_console_putc('\n');

    OC_LOG_OK("multiboot2 handshake");
    OC_LOG_OK("long mode entry");
    OC_LOG_OK("framebuffer 800x600x32");

    {
        char line[128];
        const screen_fb_info_t* fb = screen_fb_get_info();
        char hex[32], dec[16];
        strcpy(line, l0_tr_("boot_main_fb_addr_x"));
        u64_to_hex((u64)(uintptr_t)fb->addr, hex, 12);
        strcpy(line + strlen(line), hex);
        strcpy(line + strlen(line), " pitch=");
        u64_to_str(fb->pitch, dec); strcpy(line + strlen(line), dec);
        strcpy(line + strlen(line), " mask=R");
        u64_to_str(fb->red_size,   dec); strcpy(line + strlen(line), dec);
        strcpy(line + strlen(line), "G");
        u64_to_str(fb->green_size, dec); strcpy(line + strlen(line), dec);
        strcpy(line + strlen(line), "B");
        u64_to_str(fb->blue_size,  dec); strcpy(line + strlen(line), dec);
        lib_log_info(line);
    }

    OC_LOG_OK("console grid");
    OC_LOG_OK("default 8x16 font engine");
    l1_ext_register_font_engine(l1_ext_default_font_engine());
    OC_LOG_OK("WP-01 ext: fb access / renderer / font / console hook");

    /* ---- 6. WP-02: IDT + PIC + exceptions ---- */
    arch_idt_init();
    OC_LOG_OK2("IDT + GDT + TSS (256 gates)");
    OC_LOG_OK2("8259 PIC remap (IRQ0-15 -> vec 32-47)");

    /* ---- 7. WP-02: system tick (B4: RTC 1024 Hz first, PIT fallback) -- */
    core_timer_init(mbi.cmdline);
    {
        char line[64];
        strcpy(line, l0_tr_("boot_main_system_tick"));
        strcat(line, core_timer_source());
        strcat(line, core_timer_source()[0] == 'r'
                       ? " (RTC 1024 Hz)" : " (PIT 100 Hz fallback)");
        OC_LOG_OK2(line);
    }
    /* WP-compat-and-security-hardening B3: calibrate the TSC NOW (the
     * RTC 1024 Hz tick gives a ~31 ms window; HPET/PM timer are not up
     * yet, PIT would cost 1.1 s).  Every I/O wait loop below (ATA PIO
     * + DMA) gets its wall-clock deadline from this - the fix for the
     * VMware "a 50M-iteration inb poll walks for minutes" crawl. */
    driver_tsc_autocalibrate();
    {
        u64 tsc_hz; const char *tsc_src = 0;
        if (driver_tsc_calibrated(&tsc_hz, &tsc_src) == 0) {
            char line[88]; char n[24];
            strcpy(line, l0_tr_("boot_main_tsc_calibrated"));
            u64_to_str(tsc_hz / 1000000ull, n); strcat(line, n);
            strcat(line, " MHz (");
            strcat(line, tsc_src ? tsc_src : "?");
            strcat(line, l0_tr_("boot_main_i_o_waits_are_wall_clock_bounded"));
            OC_LOG_OK2(line);
        }
    }

    /* ---- 8. WP-02: Keyboard + serial input ---- */
    driver_input_keyboard_init();
    OC_LOG_OK2("PS/2 keyboard (scancode set 1 -> ASCII)");
    screen_serial_in_init();
    /* Supplement 4.1: the serial line is an OPTIONAL second input source.
     * Without a UART the console and the PS/2 keyboard stay fully
     * functional; report which way it went instead of pretending. */
    if (screen_serial_present())
        OC_LOG_OK2("COM1 serial RX -> keyboard queue");
    else
        OC_LOG_OK2("no UART at 0x3F8 - serial RX disabled (PS/2 only)");
    screen_console_in_init();
    OC_LOG_OK2("console input line editor");

    /* ---- 9. Enable interrupts ---- */
    __asm__ volatile("sti");
    OC_LOG_OK2("interrupts enabled (sti)");

    /* ---- 10. WP-01 extension self-test (boot/l1_selftest.c) ---- */
    int passed = l1_ext_self_test();
    {
        char line[64]; char dec[8];
        strcpy(line, l0_tr_("boot_main_wp_ext_self_test"));
        u64_to_str((u64)passed, dec); strcpy(line + strlen(line), dec);
        strcpy(line + strlen(line), "/4 points reachable");
        lib_log_info(line);
    }
    if (passed == 4) OC_LOG_OK2("WP-01 extension self-test");
    else             OC_LOG_FAIL2("WP-01 extension self-test");

    /* Re-install serial hook (WP-01 self-test clears it in step 4). */
    core_kcap_set_base_hook(serial_enc_hook, NULL);

    /* ---- 11. WP-02 exception self-test ---- */
    {
        u64 before = g_exc_test_pass_count;
        arch_exc_tests();
        u64 after = g_exc_test_pass_count;
        char line[80]; char n[20];
        strcpy(line, l0_tr_("boot_main_exception_self_test"));
        u64_to_str(after - before, n); strcpy(line + strlen(line), n);
        strcpy(line + strlen(line), "/3 (#DE/#UD/#PF) caught, kernel alive");
        lib_log_info(line);
        if (after - before == 3) OC_LOG_OK2("exception self-test");
        else                     OC_LOG_FAIL2("exception self-test");
    }

    /* ---- 12. WP-03: PMM + VMM + Heap ---- */
    mem_pmm_init(&mbi);
    OC_LOG_OK2("PMM (physical memory manager)");

    mem_vmm_init();
    OC_LOG_OK2("VMM (virtual memory manager)");

    /* WP-11b-fix1 (KI-WP11B-11): everything from here on runs on the
     * large guarded stack (see boot_stack_takeover above).  kmain's own
     * frame stays on the static stack and is abandoned there: the
     * continuation receives every value it needs as an argument. */
    boot_stack_takeover(mbi.cmdline);
    /* Reached only when the takeover found no memory; then the old
     * behaviour applies - the rest of the boot on the static stack. */
    kmain_late(mbi.cmdline);
}

/* The boot from the heap init to the idle loop (was the tail of kmain). */
static void kmain_late(const char *cmdline) {
    mem_heap_init();
    klog_grow();     /* WP-12: swap the bootstrap ring for the full 1024 */

    /* The PCI bus was enumerated before the heap existed (step 1a, so the
     * watchdog could be reached through it) and used a static table. Move
     * that table onto the heap now that the allocator is up. */
    (void)bus_pci_rebind_heap();
    OC_LOG_OK2("kernel heap (kmalloc/kfree)");

    /* ---- 12b. WP-04: Scheduler + Sync ---- */
    core_sched_init();
    OC_LOG_OK2("scheduler (preemptive, priority + round-robin)");
    OC_LOG_OK2("sync primitives (spinlock/sem/mutex/cond)");

    /* ---- 12c. WP-04: Userspace ---- */
    usermode_init();
    OC_LOG_OK2("userspace (ring 3, syscalls, ELF loader)");

    /* ---- 12c-2. declaration registry collection ----
     * Walk the .oc_drvs/.oc_svcs/.oc_apps linker sections once,
     * early: every later consumer (the driver probe passes, the
     * SYS_L1SVC dispatch, the L1 launcher) reads the collected
     * tables.  (3.0.0-WP03: the .oc_cmds section died with the oc>
     * command surface.)  NAK: the three collectors live in their
     * owning frameworks - ocos/drivers/drv_framework.c,
     * ocos/services/svc_framework.c and the kernel-core app registry
     * - and run back-to-back exactly here. */
    drv_framework_collect();
    svc_framework_collect();
    core_registry_collect();
    {
        char line[96]; char n[12];
        strcpy(line, l0_tr_("boot_main_registry_drv"));
        u64_to_str((u64)drv_framework_count(), n); strcat(line, n);
        strcat(line, " svc=");  u64_to_str((u64)svc_framework_count(), n); strcat(line, n);
        strcat(line, " app=");  u64_to_str((u64)core_registry_apps_count(), n); strcat(line, n);
        lib_log_info(line);
    }

    /* ---- 3.0.0-WP08: metadata driver framework ----
     * Collect the .oc_drvi descriptors, compute the deterministic
     * (dependency-topological) init order, run the init + auto-bind
     * passes with failure isolation, drain the hotplug queue.  Runs
     * right after the registry collectors: the heap, the scheduler
     * and the sync primitives are up, and nothing later depends on
     * the legacy family-manager sequence being first (the two
     * registration paths coexist by contract). */
    oc_drvfw_boot();

    /* ---- WP-10-input_chipset: ACPI + chipset + input ----
     * Order matters: AML evaluation needs the kernel heap (values are
     * kmalloc-backed); the PCI cache scan must run BEFORE the storage
     * drivers probe devices (BAR sizing rewrites config BARs); the
     * ACPI power module registers the SCI on the PIC (IRQ9). */
    /* SMBIOS/DMI: the machine's own identity (BIOS vendor, system and
     * board manufacturer). Parsed from the SMBIOS entry point, which
     * firmware publishes in the 0xF0000..0xFFFFF window (SMBIOS 3.7
     * 5.2.1/5.2.2) - no platform address is assumed, the window is what
     * the specification fixes. */
    if (smbios_init() == 0) {
        smbios_dump();
        OC_LOG_OK2("SMBIOS/DMI (BIOS + system + board identity)");
    } else {
        OC_LOG_FAIL2("SMBIOS/DMI");
    }

    /* AML interpreter self-test: builds a synthetic definition block
     * covering arithmetic, nested scope, method call and If/While, and
     * executes it through the same decoder real firmware uses. Runs here
     * so a regression is visible in the boot log immediately. It uses its
     * own namespace and finishes with aml_reset(), so the firmware
     * namespace loaded below is unaffected. */
    {
        int st = aml_selftest();
        if (st == 0) OC_LOG_OK2("AML interpreter self-test (9/9)");
        else         OC_LOG_FAIL2("AML interpreter self-test");
    }

    /* The tables themselves were parsed at step 1a (before the watchdog).
     * Here we build the AML namespace from the DSDT and every SSDT, which
     * is what the methods (_STA/_CRS/_PTS/_Sx) need, and then initialise
     * the power layer against the now-populated namespace. */
    if (acpi_available()) {
        if (acpi_dsdt_phys())
            aml_load_table_phys(acpi_dsdt_phys());
        for (int i = 0; i < acpi_ssdt_count(); i++)
            aml_load_table_phys(acpi_ssdt_phys(i));
        if (aml_loaded()) OC_LOG_OK2("AML namespace (DSDT + SSDTs)");
        driver_acpi_power_init();
    } else {
        OC_LOG_FAIL2("ACPI: RSDP not found (no ACPI power paths)");
    }
    /* WP-09a: the unified PCI/PCIe bus layer. It picks its own access
     * mechanism (ECAM when the platform advertised an MCFG window, else
     * the legacy port pair), enumerates the topology depth-first through
     * bridges, sizes and maps the BARs, and publishes every device into
     * the WP-08 device tree. The old driver_pcie_scan() call is gone:
     * there is one enumerator, not two. */
    {
        /* Already enumerated at step 1a-2 (before the watchdog). Report
         * what that scan found rather than scanning again. */
        int pci_n = bus_pci_count();
        if (pci_n >= 0) {
            char line[96]; char n[16];
            strcpy(line, "PCI/PCIe bus (");
            strcat(line, bus_pci_mechanism_name());
            strcat(line, "): ");
            u64_to_str((u64)pci_n, n); strcat(line, n);
            strcat(line, " function(s)");
            OC_LOG_OK2(line);
            bus_pci_dump();
        } else {
            OC_LOG_FAIL2("PCI/PCIe bus enumeration");
        }
    }
    (void)driver_pcie_assign_bars();
    watchdog_init();   /* WP-12: WDAT/TCO probe + soft slots + 1s tick */
    if (watchdog_hw_present()) OC_LOG_OK2("hardware watchdog (TCO/WDAT probe)");
    if (driver_i2c_i801_init() == 0) OC_LOG_OK2("i801/PIIX4 SMBus controller");

    /* ---- WP-09b-peripheral-controllers-implementation ----
     *
     * P2SB FIRST. On a modern PCH the GPIO and SPI-flash controllers have
     * no ordinary PCI BAR: their registers live in private config space
     * reached through the Primary-to-Sideband bridge. The bridge is
     * normally hidden by firmware, so it must be unhidden, its BAR read,
     * and the hide restored before anything downstream can be found.
     * Every base address below comes from it - there is no literal address
     * anywhere in these drivers.
     */
    {
        int ok_p2sb = (p2sb_init() == 0);

        if (ok_p2sb) {
            p2sb_dump();
            OC_LOG_OK2("P2SB bridge (PCH private config space)");
        } else {
            OC_LOG_FAIL2("P2SB bridge");
        }

        /* GPIO / SPI-flash hang off P2SB. */
        if (ok_p2sb && bus_gpio_pch_init() == GPIO_OK) {
            OC_LOG_OK2("PCH GPIO controller");
            bus_gpio_pch_dump();
        } else {
            OC_LOG_FAIL2("PCH GPIO controller");
        }
        if (bus_spi_pch_init() == SPI_OK) {
            OC_LOG_OK2("PCH SPI flash controller");
            bus_spi_pch_dump();
        } else {
            OC_LOG_FAIL2("PCH SPI flash controller");
        }

        /* UART and LPC are ordinary PCI/legacy devices. */
        if (bus_uart_16550_init() == UART_OK) {
            OC_LOG_OK2("16550 UART");
            bus_uart_16550_dump();
            /* Prove the driver actually drives the part: configure a line
             * and transmit through the unified API. Reading LSR afterwards
             * shows the transmitter really accepted the bytes. */
            {
                uart_config_t cfg;
                cfg.baud = 115200; cfg.data_bits = 8;
                cfg.parity = UART_PARITY_NONE; cfg.stop = UART_STOP_1;
                int uc = bus_uart_count() > 0 ? 0 : -1;
                if (uc >= 0) {
                    if (bus_uart_configure(uc, &cfg) == UART_OK) {
                        const char *msg = "[uart-selfcheck]";
                        (void)bus_uart_write(uc, (const u8*)msg, 16);
                        uart_status_t st;
                        if (bus_uart_status(uc, &st) == UART_OK && st.thre)
                            OC_LOG_OK2("16550 UART: configured + transmitted");
                        else
                            OC_LOG_FAIL2("16550 UART: transmit");
                    } else {
                        OC_LOG_FAIL2("16550 UART: configure");
                    }
                }
            }
        } else {
            OC_LOG_FAIL2("16550 UART");
        }
        if (bus_lpc_pch_init() == LPC_OK) {
            OC_LOG_OK2("PCH LPC controller");
            bus_lpc_pch_dump();
            /* Prove the LPC I/O path drives real cycles: read the POST
             * diagnostic port through the unified API. 0x80 is the
             * architectural POST port on every PC; a value coming back at
             * all shows the LPC bridge forwarded the cycle. */
            {
                int lc = bus_lpc_count() > 0 ? 0 : -1;
                u8 post = 0;
                if (lc >= 0 && bus_lpc_io_read8(lc, 0x80, &post) == LPC_OK) {
                    char line[80]; char n[8];
                    strcpy(line, "PCH LPC: I/O cycle read POST=0x");
                    u64_to_hex((u64)post, n, 2); strcat(line, n);
                    OC_LOG_OK2(line);
                }
            }
        } else {
            OC_LOG_FAIL2("PCH LPC controller");
        }
        bus_gpio_dump();
        bus_spi_dump();
        bus_uart_dump();
        bus_lpc_dump();
    }

    /* WP-09b: prove the DECOUPLED peripheral-bus framework works against
     * the real controller - scan the SMBus through bus_smbus_scan(), which
     * knows nothing about i801/PIIX4 and reaches the chip only through the
     * ops table the controller registered. This is the acceptance test
     * for "统一接口 + 真实芯片组控制器", run at boot so a regression is
     * visible in the log rather than at first use. */
    {
        int ubus = bus_smbus_count() > 0 ? 0 : -1;
        if (ubus < 0) {
            OC_LOG_FAIL2("peripheral bus: no SMBus controller registered");
        } else {
            u8 found[32];
            int n = bus_smbus_scan(ubus, found, (int)sizeof(found));
            char line[96]; char num[8];
            strcpy(line, "peripheral bus: SMBus via unified API, ");
            u64_to_str((u64)n, num); strcat(line, num);
            strcat(line, " device(s)");
            OC_LOG_OK2(line);
            bus_peripheral_dump();
        }
    }
    (void)driver_smbus_init();
    (void)driver_input_i2chid_init();
    OC_LOG_OK2("chipset layer (PCIe/MSI/I2C/SMBus/touchpad)");

    /* ---- WP-10-timer_rtc: time sources ----
     * ACPI tables (FADT/HPET) are parsed above; the PIT tick is already
     * running (WP-02), so the CMOS RTC probe can resolve the FADT
     * century register and HPET/PM-timer see their ACPI bases. */
    if (driver_cmos_rtc_init() == 0)
        OC_LOG_OK2("CMOS RTC (ports 0x70/0x71, VRT set)");
    else
        OC_LOG_FAIL2("CMOS RTC: probe inconclusive (VRT not set)");
    if (driver_hpet_init() == 0)
        OC_LOG_OK2("HPET (ACPI table + MMIO caps)");
    else
        OC_LOG_FAIL2("HPET: no usable ACPI HPET table");
    /* PM timer init follows lib_config_init() below so the runtime
     * pmtimer.width override is readable (see driver_pmtimer.c). */

    /* ---- G5 boot chain marker: phase 2/4 - drivers + driver-free
     * services (VFS/ramfs need no driver; the driver families need
     * no service - the halves are independent, their order is free) */
    OC_LOG_OK2("boot chain 2/4: drivers + driver-free services");
    /* 3.0.0-WP07a: phase 1 (core mechanisms incl. the scheduler)
     * completed at this boundary - the SCHED_READY state point. */
    boot_state_advance(OCST_STAGE_SCHED_READY);

    /* ---- 12d. WP-05: VFS + ramfs + ATA + FAT32 ---- */
    fs_vfs_init();
    OC_LOG_OK2("VFS (virtual file system)");

    /* WP-vfs-real-root-and-l1-elf-loading 4.1: ramfs is REGISTERED here,
     * not mounted.  The root decision belongs to fs_root_mount() below,
     * which runs once the block drivers have discovered their devices -
     * it mounts the physical medium at "/".  Mounting ramfs here first
     * is what used to make "/" an in-memory fabrication. */
    fs_ramfs_init();
    OC_LOG_OK2("ramfs (registered; used only when no medium is attached)");

    block_svc_init();
    driver_block_cache_init();
    /* WP-10a: the LAPIC must be up BEFORE the block drivers probe, because
     * MSI/MSI-X routing is what gives AHCI interrupt-driven command
     * completion - and arch_lapic_register_vector() refuses to bind a
     * vector while the LAPIC is not enabled.  Probing first left every
     * AHCI port on the polling fallback (measured: "bus_pci_irq_alloc
     * failed" on both ports although the controller reports MSI).  The
     * call is idempotent, so the later unconditional init below still
     * runs and remains the authority for the S3-resume path; this early
     * call deliberately does not log, so the boot transcript keeps its
     * established line order. */
    arch_lapic_init();
    /* v2.0.0: storage bring-up is COLLECTED - each block driver file
     * declares OC_DRIVER_DECL("block", ...) and block_svc_probe_all()
     * walks them in BMDMA-first order (see services/block). */
    block_svc_probe_all();
    OC_LOG_OK2("ATA/IDE PIO driver (LBA28)");

    /* WP-10-camera_misc: SCSI core + LSI 53C895A HBA.  Runs BEFORE the
     * partition scan below so discovered disks (sda..) get their
     * MBR/GPT children; without the chip (most machines) nothing
     * attaches and the scsi command reports zero targets honestly. */
    driver_scsi_lsi_init();
    OC_LOG_OK2("virtio-blk + AHCI + NVMe drivers");

    /* ---- WP-10d: full USB stack ----
     * Class drivers register FIRST so the enumeration probes them:
     * HID keyboards/mice (boot protocol), MSC storage (BOT + SCSI,
     * lands in the blk table as usda/usdb before the partition scan
     * below), CDC-ACM + FTDI serial, UAC audio, UVC video.  Then all
     * four host controller backends probe PCI (UHCI + OHCI + EHCI +
     * XHCI) and enumerate their root hubs.  A poll kernel thread
     * keeps hot-plug, input and serial RX alive for the whole session.
     * 3.0.0-WP03 G3: the class drivers above are COLLECTED - each
     * class-driver file declares OC_DRIVER_DECL("usb", ...) and
     * driver_usb_probe_all() walks the section before probing hosts
     * (the explicit kmain registration calls are gone). */
    {
        int uh = driver_usb_probe_all();
        char line[80]; char num[12];
        strcpy(line, l0_tr_("boot_main_usb_hosts_up"));
        u64_to_str((u64)(uh > 0 ? uh : 0), num);
        strcat(line, num);
        OC_LOG_OK2(line);
    }

    /* WP-10-tui: start the resident USB poll thread - hot-plug, HID
     * and serial RX plus MSC test-unit-ready now run without a test
     * command having to drive them (closes the "comment claimed a
     * resident poller, code never started one" gap). */
    driver_usb_poll_start();

    OC_LOG_OK2("USB stack (4 HC backends, HID/MSC/serial/audio)");

    /* ---- G5 boot chain marker: phase 3/4 - driver-dependent
     * services (everything below mounts or starts ONLY after its
     * driver family probed: the volume drivers + config + A/B need
     * the block family, wireless needs mounted firmware files, the
     * net stack needs the NIC family, snd needs the snd family) */
    OC_LOG_OK2("boot chain 3/4: driver-dependent services");
    /* 3.0.0-WP07a: phase 2 (all driver families probed/initialized)
     * completed at this boundary - the DRIVERS_READY state point. */
    boot_state_advance(OCST_STAGE_DRIVERS_READY);

    fs_fat32_init();
    fs_exfat_init();
    fs_ext4_init();
    fs_iso9660_init();   /* WP-lapic-and-iso9660-fix: ECMA-119 read-only */
    /* WP-fs-unification-rebase: NTFS (R/W) from the SHARED core that OCSE
     * and OCIRE also compile - one implementation, three kernels. */
    fs_ntfs_init();
    OC_LOG_OK2("FAT32 (R/W) + exFAT (R/W) + ext4 (RO/RW) + NTFS (R/W) drivers");



    /* ---- WP-vmware-input-fix 4.2: apply the persisted boot UI ----
     *
     * boot_splash_begin() runs at the very top of kmain, BEFORE any
     * storage exists, so it can only honour the command line there and
     * falls back to the factory default (the scrolling log).  The
     * user's choice lives in /etc/opencube.conf, which only becomes
     * readable here - after the FS drivers and the config backend are
     * up.  That is why the splash is not simply "on unless told
     * otherwise": the machine boots printing its real log, and this
     * point promotes the screen to the progress bar when the user asked
     * for it.  Everything above still lands in klog + the serial
     * transcript, so nothing is lost either way.
     *
     * The command line keeps the final word, matching boot_splash_begin:
     * an explicit oc.splash=0/1 must not be undone by the file. */
    {
        int cmdline_says = 0;          /* 0 = not given, 1 = force on, -1 = force off */
        if (cmdline) {
            const char *p = cmdline;
            while (*p) {
                if (p == cmdline || p[-1] == ' ') {
                    if (strncmp(p, "oc.splash=0", 11) == 0) cmdline_says = -1;
                    else if (strncmp(p, "oc.splash=1", 11) == 0) cmdline_says = 1;
                }
                while (*p && *p != ' ') p++;
                while (*p == ' ') p++;
            }
        }
        if (cmdline_says == 0) {
            char v[OC_CONFIG_VAL_MAX];
            if (lib_config_read(OC_CONFIG_KEY_BOOT_UI, v, sizeof(v)) == 0 &&
                strcmp(v, OC_CONFIG_BOOT_UI_SPLASH) == 0)
                boot_splash_promote();
        }
    }

    /* ---- WP-runtime-hardening 4.4/4.5: restore the persisted console
     * locale + serial encoding (the old flow WROTE shell.lang on every
     * `lang zh` but never read it back - a zh user rebooted to English
     * every time; serial.encoding is new).  Unknown values degrade to
     * the defaults (en / utf8) exactly like the manual commands. */
    {
        char v[32];
        if (lib_config_read("shell.lang", v, sizeof(v)) == 0 && v[0])
            disp_lang_set_str(v);
        if (lib_config_read("serial.encoding", v, sizeof(v)) == 0 && v[0])
            serial_enc_set(v);
    }

    /* ---- WP-10-timer_rtc: ACPI PM timer ----
     * Initialized after lib_config_init() so the pmtimer.width config
     * key is readable when the counter mask is chosen. */
    if (driver_pmtimer_init() == 0)
        OC_LOG_OK2("ACPI PM timer (FADT PM_TMR_BLK)");
    else
        OC_LOG_FAIL2("ACPI PM timer: no usable PM_TMR_BLK");

    /* ---- WP-10u: A/B slot framework + in-system update ----
     * Reads oc.slot= from the multiboot2 command line here; the scan of
     * the disks for the A/B layout, the partition block devices and the
     * mounts /ab/boot + /ab/a + /ab/b + /data run in ota_ab_init() after
     * the real root is mounted below (WP-11b-realtek-wired-nic-fix5).
     * For slot-B boots a pessimistic bootfail marker is written there
     * (removed again by ota_update_confirm_boot() once the system is
     * fully up). */
    ota_ab_set_boot_slot_arg(cmdline);
    /* WP-compat-and-security-hardening B2: arm the OCIRE recovery
     * disk(s) read-only UNCONDITIONALLY before any partition child
     * device exists.  Every L1 write surface (mkfs.*, disk_rw, fs
     * mounts) inherits the refusal; the kernel trusted channel
     * (mailbox/log) stays open.  Runs on every boot - the WP-03
     * "supervised only" gate is closed here. */
    ocembed_early_protect();
    driver_block_part_scan_register_all();   /* WP-10d-pre: expose <disk>pN for every
                                   partition before the A/B scan so
                                   install disks are mountable too */
    /* WP-11b-realtek-wired-nic-fix5: ota_ab_init() runs after the root
     * below.  It mounts /ab/boot, /ab/a and /ab/b, and until the real-root
     * rebase it ran here into the ramfs that was the root at that time.
     * Since the rebase "/" is a placeholder node without a file system
     * until fs_root_mount(): the mkdirs of the mount points failed, the
     * first mount reported "parent path does not exist" and every boot
     * with a valid A/B disk said "abupdate: no A/B disk (update target
     * unavailable)" - the in-system update had no target until `abdisk`
     * was run again.  The boot-slot argument and the partition scan stay
     * here; only the mount part needs the root. */

    /* ---- WP-vfs-real-root-and-l1-elf-loading 4.1: THE REAL ROOT ----
     * Mount the physical medium at "/".  Runs HERE and not earlier: the
     * probe needs the block devices (registered by block_svc_probe_all
     * above, with the partition scan finishing before this point) and
     * the file-system drivers registered just above.  Everything the
     * boot does afterwards - the config store, the log file, the L1
     * launcher - then sees the medium's real tree.
     *
     * No medium => an honest empty ramfs and a logged reason; the L1
     * loader still finds the boot medium for /l1apps. */
    {
        /* WP-fs-unification-rebase: the boot loader names the system volume
         * on the command line ("ocos.root=sdap2"), the way Linux passes
         * root=.  Route B keeps /boot on a small FAT32 partition and the
         * system tree on another, so "first mountable volume wins" would pick
         * the wrong one; the hint makes the choice explicit. */
        if (cmdline) {
            const char *p = cmdline;
            while (*p) {
                if ((p == cmdline || p[-1] == ' ') &&
                    strncmp(p, "ocos.root=", 10) == 0) {
                    char dev[32];
                    int k = 0;
                    p += 10;
                    while (*p && *p != ' ' && k < (int)sizeof(dev) - 1)
                        dev[k++] = *p++;
                    dev[k] = 0;
                    if (k > 0) fs_root_set_hint(dev);
                    break;
                }
                p++;
            }
        }
        int rrc = fs_root_mount();
        if (rrc == 0) {
            const fs_root_status_t *rs = fs_root_get_status();
            char line[80];
            strcpy(line, "root: / is a real ");
            strcat(line, rs->fs_type);
            strcat(line, " medium");
            OC_LOG_OK2(line);
        } else if (rrc > 0) {
            OC_LOG_FAIL2("root: no medium readable, / is an empty ramfs");
        } else {
            OC_LOG_FAIL2("root: mount failed, / is an empty placeholder");
        }
    }

    /* WP-10u: the A/B slots.  Needs the root (the mount points live on
     * it) and the registered partition devices: scans the disks for the
     * A/B layout, mounts /ab/boot + /ab/a + /ab/b + /data and, for a
     * slot-B boot, writes the pessimistic bootfail marker that
     * ota_update_confirm_boot() removes at the end of the boot
     * (WP-11b-realtek-wired-nic-fix5: moved here from before the root
     * mount, see the note above the real-root block). */
    ota_ab_init();

    /* ---- WP-11b-realtek-wired-nic-fix2 4.2: /tmp must be writable on
     * every boot - on the read-only release CD and on the no-medium ramfs
     * too, where nothing could create it before (KI-WP11B-21).  The policy
     * belongs to the owner of the root decision: fs_root_mount_tmp() keeps
     * a /tmp the medium ships, creates it on a writable medium, or mounts
     * an empty ramfs at /tmp over a read-only one, and logs which. */
    if (fs_root_mount_tmp() != 0) {
        OC_LOG_FAIL2("tmp: no writable /tmp (ramfs mount failed)");
    }

    /* ---- WP-11b-realtek-wired-nic-fix5 (KI-WP10D-05): /var/log must be
     * writable on every boot too - it is the kernel log's file channel,
     * and the read-only release CD carries no such directory (flush wrote
     * nothing, the rotation chain had no file).  Same policy as /tmp:
     * a ramfs at /var on a read-only root, the real directory otherwise. */
    if (fs_root_mount_varlog() != 0) {
        OC_LOG_FAIL2("log: no writable /var/log (ramfs mount failed)");
    }

    /* ---- WP-vfs-real-root-and-l1-elf-loading 4.2: the L1 program set
     * comes from the medium, not from the kernel image.
     *
     * Scans /l1apps (and /bootmedia/l1apps) and builds the loader's
     * table.  Runs right after the root mount, so the scan sees the
     * real tree.  A machine with no /l1apps anywhere keeps the embedded
     * registry as a fallback, which the log line makes explicit. */
    {
        extern int l1_disk_scan(void);
        extern int l1_disk_available(void);
        extern int l1_disk_dir_count(void);
        extern const char *l1_disk_dir_at(int);
        int dn = l1_disk_scan();
        if (l1_disk_available() && dn > 0) {
            char line[96]; char nb[12];
            strcpy(line, "L1 apps: ");
            u64_to_str((u64)dn, nb);
            strcat(line, nb);
            strcat(line, " program(s) on disk at ");
            strcat(line, l1_disk_dir_at(0));
            OC_LOG_OK2(line);
        } else if (l1_disk_available()) {
            /* WP-11b-realtek-wired-nic-fix2: this used to be logged as
             * "L1 apps: 0 program(s) on disk at /l1apps .... OK" while
             * nothing could be started (KI-WP11B-13 item 3).  It is a
             * failure of the boot, and is logged as one. */
            OC_LOG_FAIL2("L1 apps: the program directory is present but no program could be read");
        } else {
            OC_LOG_FAIL2("L1 apps: no /l1apps on the medium, using the embedded fallback");
        }
    }

    /* ---- WP-09-fix5: system configuration (/etc/opencube.conf) ----
     * WP-vfs-real-root-and-l1-elf-loading 4.1: RUNS AFTER THE ROOT
     * MOUNT above.  The config file lives at /etc/opencube.conf ON THE
     * REAL ROOT, so bringing the store up before the root exists read
     * a fabrication (or nothing) and then reported a bring-up failure.
     * The ordering here is what makes the config a real file on a real
     * medium.
     *
     * 3.0.0-WP03 G5: the config store's STORAGE is an installed
     * backend (the fs side lives in services/fs; core/lib keeps only
     * the key-value mechanism). */
    lib_config_init_with(fs_config_backend());

    /* WP-12 log file: attach it HERE, on the real root.  klog_on_mount
     * used to run before any medium existed, so it created /var/log on
     * the ramfs fabrication and the kernel log went to memory.  On a
     * writable real root it now lands on the disk; on the read-only
     * release medium kf_open() fails cleanly and the log stays in the
     * ring (honest: there is nowhere to write). */
    klog_on_mount();

    /* WP-10-wireless_bluetooth: 802.11 core + family probes.  Each
     * family runs its real PCI/USB enumeration; without matching
     * hardware the device stays DOWN (honest state surfaced by the
     * wifi command).  Runs after FAT mounts so firmware files under
     * /etc/firmware are loadable. */
    /* 3.0.0-WP03 G2: hand the wl framework its firmware-file provider
     * (fs reads live in the net root service now - no drivers->services
     * edge).  Installed after FAT mounts, before any family probe. */
    net_wl_fw_provider_install();
    /* 3.0.0-WP03 G3: the 802.11 families are COLLECTED - each family
     * file declares OC_DRIVER_DECL("wireless", ...) and the core
     * walks the section inside driver_wireless_init() (the explicit
     * kmain per-family register calls are gone). */
    driver_wireless_init();
    /* SDHCI hosts (real emulated hardware in QEMU via sdhci-pci) run
     * before the wireless probe so brcmfmac-SDIO cards can be bound
     * (the SDIO client drivers are collected at driver_sdhci_init
     * from their OC_DRIVER_DECL("sdio", ...) declarations).  */
    driver_sdhci_init();
    driver_sdhci_poll_start();   /* WP-10d: SD card hot-plug detect thread */
    wl_device_probe_all();
    /* WP-10-tui: bridge the wireless STA into the NIC framework so
     * its RX ring feeds the TCP/IP stack (no carrier -> honest DOWN
     * link; associated -> data frames flow). */
    wl_nic_bridge_register();
    /* Bluetooth stack: HCI over the first available transport (USB
     * dongle, else the COM2 H4 UART).  Without either, the bt command
     * reports "no transport" honestly. */
    bt_stack_init();

    /* WP-10-camera_misc: camera core.  The UVC class driver is
     * collected with the other USB class drivers before host
     * enumeration (WP-03 G3); without hardware the uvc command
     * reports zero cameras honestly. */
    camera_init();
    /* WP-10-camera_misc: legacy ports (IEEE 1284 parallel, game
     * adapter) + infrared probe.  Missing hardware reports honestly. */
    parallel_init();
    parallel_probe_all();
    gameport_init();
    gameport_probe_all();
    ir_init();
    ir_probe_all();

    /* fix3 note (kept for history): core_power_suspend() stays compiled
     * (a retained kernel capability) - its command entry points left
     * with the user plane in WP-03. */
    arch_lapic_init();
    OC_LOG_OK2("LAPIC (local APIC)");

    /* ---- 12e. WP-06: Network stack ---- */
    net_init();
    net_start_timer();
    OC_LOG_OK2("network stack (e1000 + TCP/IP + socket API)");
    /* WP-11b-realtek-wired-nic-fix2 (KI-WP11B-18): the UDP checksum of
     * both directions (RFC 768), exercised once on every boot over the
     * very functions the wire path uses. */
    {
        extern int net_udp_checksum_selftest(void);
        int r = net_udp_checksum_selftest();
        int passed = r >> 8, total = r & 0xFF;
        char line[64]; char nb[12];
        strcpy(line, l0_tr_("boot_udp_csum_selftest_prefix"));
        u64_to_str((u64)passed, nb); strcat(line, nb);
        strcat(line, l0_tr_("boot_udp_csum_selftest_mid"));
        u64_to_str((u64)total, nb); strcat(line, nb);
        strcat(line, l0_tr_((passed == total && total > 0)
                            ? "boot_udp_csum_selftest_pass" : "boot_udp_csum_selftest_fail"));
        screen_console_puts(line);
    }
    health_init();   /* WP-12: 1 s sampler + alarms + JSON export */
    OC_LOG_OK2("health monitor (cpu/mem/tasks/disk/net + alarms)");

    /* ---- WP-10c: sound card drivers (HDA/AC'97/SB16/ES1370/virtio/USB) ----
     * Probes all six families; those without hardware simply stay
     * unregistered.  Then the status/test commands. */
    snd_svc_init();
    if (snd_svc_probe_all() == 0) {
        char line[80]; char num[8];
        strcpy(line, l0_tr_("boot_main_sound"));
        u64_to_str((u64)driver_snd_num_devices(), num); strcat(line, num);
        strcat(line, l0_tr_("boot_main_card_s_registered"));
        OC_LOG_OK2(line);
    } else {
        OC_LOG_OK2("sound: no sound card present (probe OK)");
    }
    /* ---- 12f. WP-07: Disk subsystem summary ---- */
    {
        char line[120]; char n[24];
        int nd = driver_block_num_devices();
        strcpy(line, l0_tr_("boot_main_block_devices")); u64_to_str((u64)nd, n); strcat(line, n);
        strcat(line, " registered");
        lib_log_info(line);
        driver_block_cache_stats_t cs;
        driver_block_cache_get_stats(&cs);
        strcpy(line, l0_tr_("boot_main_disk_cache_slots_lru_write_back"));
        lib_log_info(line);
    }
    OC_LOG_OK2("disk subsystem (block dev + cache + partition + FS)");

    /* ---- 14. WP-03: Verify PMM + heap work ---- */
    {
        mem_pmm_stats_t ps;
        mem_pmm_get_stats(&ps);
        char line[100]; char n[20];
        strcpy(line, l0_tr_("boot_main_pmm"));
        u64_to_str(ps.total_pages, n); strcpy(line+strlen(line), n);
        strcpy(line+strlen(line), " pages, ");
        u64_to_str(ps.free_pages, n); strcpy(line+strlen(line), n);
        strcpy(line+strlen(line), " free");
        lib_log_info(line);
    }
    {
        void *test = kmalloc(256);
        if (test) {
            memset(test, 0x55, 256);
            kfree(test);
            OC_LOG_OK2("kmalloc/kfree self-test");
        } else {
            OC_LOG_FAIL2("kmalloc/kfree self-test");
        }
    }
    /* ---- 14b. WP-11b-fix3 (KI-WP11B-28): scheduler yield self-test ----
     * Every boot proves that a yield interrupted by a timer tick right
     * after it popped its own tid does not orphan the yielding task (the
     * sshd "never listening" of fix2).  Needs the tick running and the
     * task table up - both are true here.  Bounded: on a broken kernel it
     * costs the 2 s budget and reports FAIL; on a fixed one it takes a
     * few ms. */
    if (core_sched_yield_selftest() == 0) {
        OC_LOG_OK2(l0_tr_("boot_main_sched_yield_selftest"));
    } else {
        OC_LOG_FAIL2(l0_tr_("boot_main_sched_yield_selftest"));
    }

    /* ---- 15a. WP-08cd L1 extension self-test ---- */
    extern void ext_wp8cd_selftest(void);
    ext_wp8cd_selftest();

    /* ---- 15z. WP-i18n-rebase-and-json-tool: dynamic language packs ----
     *
     * Runs HERE rather than beside lib_config_init() because the packs live
     * on the /etc volume and that volume's FAT probe can still be in flight
     * earlier. By this point every filesystem is mounted, so the scan sees a
     * real directory - which it did not when this ran at the earlier spot
     * (the scan reported "no such directory: /etc/lang" while `ls /etc/lang`
     * at the shell listed ru.json fine).
     */
    /* ---- 12e. WP-i18n-rebase-and-json-tool: dynamic language packs ----
     *
     * This is the point where the "English fallback is allowed" period
     * ENDS. Everything above ran before a filesystem existed, so the
     * compiled-in L0_I18N_EN/ZH tables were the only possible source and
     * the early-boot banners legitimately print English.
     *
     * From here on /lang is readable, so the registry scans it and every
     * <code>.json it finds becomes a selectable language - no C change, no
     * rebuild. i18n_lang_init() also applies the configured locale, so a
     * machine whose config says "ru" comes up Russian once the pack is
     * present. The return value is logged honestly: 0 loaded is normal on
     * a system with no packs (the built-in en/zh still answer).
     */
    {
        int nlang = i18n_lang_init();
        if (nlang > 0) {
            lib_log_info(l0_tr_("boot_main_in_language_packs_loaded"));
            lib_log_info(i18n_lang_current());
        } else {
            lib_log_info(l0_tr_("boot_main_in_no_external_language_packs_built_in_en_zh"));
        }
    }


    /* ---- 16. Boot complete ---- */
    screen_console_putc('\n');
    OC_LOG_OK2("boot complete");

    /* ---- G5 boot chain marker: phase 4/4 - interfaces ready (the
     * crash/health/embed infrastructure arms on a fully-up system) */
    OC_LOG_OK2("boot chain 4/4: interfaces ready");
    /* 3.0.0-WP07a: phase 3 (all driver-dependent root services up)
     * completed at this boundary - the SERVICES_READY state point. */
    boot_state_advance(OCST_STAGE_SERVICES_READY);

    /* ---- 16a. WP-11-crash_recovery: panic infrastructure ----
     * The core-dump buffer is allocated ONCE here - after this point
     * kmalloc may fail or the heap may corrupt, but the panic path
     * only ever touches the already-reserved buffer. The soft
     * watchdog registers its 1 s tick now but starts DISARMED (long
     * synchronous commands own the shell task and cannot kick; see
     * crash_wdt_kick / crashtest wd). */
    core_dump_alloc();
    crash_install_panic_handlers();   /* 3.0.0-WP03 G5: route the core panic slot here */
    crashlog_boot_alloc();
    crash_wdt_init();
    OC_LOG_OK2("crash recovery armed (panic + dump + crashlog)");

    /* ---- 16b. WP-09-fix5: config-driven auto update check ----
     * Runs in its own kernel thread; never blocks the boot path and
     * skips (with a log entry) when the network is not ready. */
    if (lib_config_autocheck_enabled()) {
        ota_update_check_async();
    }

    /* ---- 16c. WP-10u: confirm a slot-B boot ----
     * The system is fully up: clear the pessimistic bootfail marker
     * and promote slot B to the confirmed default (ok_B). */
    ota_update_confirm_boot();

    /* ---- 16d. 3.0.0-WP03 G4: OCIRE boot confirmation ----
     * The whole L0 is up.  On a supervised boot: write SIGNAL_OK into
     * the recovery mailbox (+boot_count), DISARM the i6300esb the
     * supervisor armed (inside its 60 s window - we are ~2 s in),
     * ARM the whole-disk write protection on the recovery disk and
     * spawn the injected log agent as the protected ocire_guard
     * process.  No-op on a normal boot. */
    ocembed_boot_confirm();

    /* ---- 17. 3.0.0-WP03 boot flow: L0 is a pure service kernel ----
     * L0 finishes init, announces readiness, and hands the machine to
     * the DEFAULT L1 entry (ring 3, declared via OC_L1_APP_DECL -
     * ush).  There is no interactive kernel shell anymore: the boot
     * task parks in the launcher's scheduler yield loop below (and in
     * the idle halt when the app exits).  The "L0 ready, waiting for
     * L1" line is the expected terminal state of the L0 console. */
    OC_LOG_OK2("L0 ready, waiting for L1");
    {
        extern void l1_launcher_boot_default(void);
        l1_launcher_boot_default();
    }

    for (;;) __asm__ volatile("hlt");
}
