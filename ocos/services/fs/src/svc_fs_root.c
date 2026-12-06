/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-vfs-real-root-and-l1-elf-loading 4.1
 * File: fs/svc_fs_root.c
 * Purpose: mount the REAL root - the physical medium - at "/".
 *
 * WHAT THIS REPLACES
 * ------------------
 * Until this work package the kernel mounted a ramfs at "/" during
 * fs_ramfs_init() and seeded it with /etc /tmp /dev /bin.  The result
 * was that `ls /` listed a fabricated in-memory tree regardless of what
 * medium the machine had booted from: the physical disk's real root was
 * invisible unless the user guessed a mount command, and the fabricated
 * /etc held a motd that existed nowhere on disk.  Test finding 4.1 in
 * the work package is exactly this.
 *
 * WHAT IT DOES
 * ------------
 * After the block and file-system drivers are up, walk the registered
 * block devices and mount the first one carrying a recognised file
 * system AT "/".  The mount goes through the ordinary
 * fs_vfs_mount(fs_type, "/", device) path, so everything downstream -
 * the mount table, the node cache, case-sensitivity rules, the stat and
 * readdir ops - is the same machinery every other mount uses.  No
 * second privileged mount path exists.
 *
 * WHY THIS ORDER
 * --------------
 * Writable media first (fat32, exfat, ext4) and the optical ISO last:
 * a writable root is what lets /l1apps be edited at runtime (work
 * package 4.2 deletes and re-adds a program to prove dynamic loading),
 * while a real ISO as root still beats an in-memory fabrication when
 * the release medium is all that is attached.  Probing is by actually
 * attempting the mount: every driver already validates its own
 * superblock and fails cleanly on a foreign volume, so the probe does
 * not duplicate any on-disk format knowledge here (that would be the
 * "re-invent the wheel" failure the work package forbids).
 *
 * WHEN THERE IS NO MEDIUM
 * -----------------------
 * A machine with no readable medium still needs a root, so ramfs is
 * mounted - but only then, and the fallback is logged with its reason
 * so nobody can mistake it for a real medium.  /l1apps then resolves to
 * the boot medium (the L1 loader tries the root and the boot device),
 * so the shell still starts.
 */
#include "svc_fs_root.h"
#include "svc_fs_vfs.h"
#include "svc_fs_ramfs.h"
#include "svc_fs_iso9660.h"
#include "drv_storage_api.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"

/* Probe order.  Kept as data, not code, so the policy is visible in one
 * place and the user-facing log line can name the candidate. */
static const char *const g_root_fs_order[] = {
    "fat32",    /* RW: the usual system disk */
    "exfat",    /* RW: large removable media */
    "ext4",     /* RO in this kernel, but a real root nonetheless */
    "iso9660",  /* RO: the release medium / an optical-only machine */
};
#define FS_ROOT_ORDER_N ((int)(sizeof(g_root_fs_order) / sizeof(g_root_fs_order[0])))

static fs_root_status_t g_root_status;
static int g_root_done;

/* Copy a bounded string (paths are display-only here). */
static void root_copy(char *dst, usize cap, const char *src) {
    usize i = 0;
    if (!dst || cap == 0) return;
    if (src) {
        while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; }
    }
    dst[i] = 0;
}

/* Try one (fs_type, device) pair.  Returns 1 when it became the root.
 * The fs driver validates the medium itself; a foreign or empty device
 * makes fs_vfs_mount() fail without leaving a partial mount behind. */
static int root_try(const char *fs_type, const char *device) {
    if (fs_vfs_mount(fs_type, "/", device) == 0) {
        root_copy(g_root_status.fs_type, sizeof(g_root_status.fs_type), fs_type);
        root_copy(g_root_status.device, sizeof(g_root_status.device), device);
        return 1;
    }
    return 0;
}

int fs_root_mount(void) {
    int n;
    int i;

    if (g_root_done) return g_root_status.mounted ? 0 : 1;
    g_root_done = 1;
    memset(&g_root_status, 0, sizeof(g_root_status));

    /* Make sure a root exists before any mount is attempted: mounting at
     * "/" needs the VFS tree itself, and the ramfs fallback below mounts
     * into the same slot.  fs_vfs_init() created a placeholder root; the
     * mount replaces it (see the BUG-0184 note in svc_fs_vfs.c). */

    n = driver_block_num_devices();
    {
        char line[128]; char nb[24];
        strcpy(line, l0_tr_("fs_root_probing"));
        u64_to_str((u64)(n > 0 ? n : 0), nb);
        strcat(line, nb);
        strcat(line, l0_tr_("fs_root_probing_tail"));
        screen_console_puts(line);
    }

    for (int dev_i = 0; dev_i < n; dev_i++) {
        driver_block_device_t *d = driver_block_get_device(dev_i);
        if (!d || !d->present || !d->name[0]) continue;
        for (i = 0; i < FS_ROOT_ORDER_N; i++) {
            if (root_try(g_root_fs_order[i], d->name)) {
                g_root_status.mounted = 1;
                {
                    char line[128];
                    strcpy(line, l0_tr_("fs_root_mounted"));
                    strcat(line, g_root_status.fs_type);
                    strcat(line, l0_tr_("fs_root_mounted_dev"));
                    strcat(line, g_root_status.device);
                    strcat(line, l0_tr_("fs_root_mounted_tail"));
                    screen_console_puts(line);
                }
                return 0;
            }
        }
    }

    /* No medium carried a file system this kernel can read.  Mount ramfs
     * as an honest, EMPTY fallback and say why. */
    root_copy(g_root_status.fallback_reason,
              sizeof(g_root_status.fallback_reason),
              l0_tr_("fs_root_no_medium"));
    if (fs_vfs_mount("ramfs", "/", NULL) == 0) {
        root_copy(g_root_status.fs_type, sizeof(g_root_status.fs_type), "ramfs");
        g_root_status.mounted = 0;
        screen_console_puts(l0_tr_("fs_root_fallback_ramfs"));
        return 1;
    }

    /* Even ramfs failed: the VFS keeps its placeholder root.  Report it
     * rather than pretending a root exists. */
    screen_console_puts(l0_tr_("fs_root_failed"));
    return -1;
}

const fs_root_status_t *fs_root_get_status(void) {
    return &g_root_status;
}

int fs_root_is_real(void) {
    return g_root_status.mounted ? 1 : 0;
}
