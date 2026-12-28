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
    "ext4",     /* RW now (WP-fs-unification-rebase added the write path) */
    "ntfs",     /* RW: the Windows-interop system volume */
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
/* Root hint from the boot loader.
 *
 * Route B keeps /boot on its own small FAT32 volume (the kernel and the
 * recovery image) while the system tree lives on a second partition.  Before
 * any file system is mounted there is no VFS tree to probe THROUGH - mounting
 * a candidate somewhere other than "/" fails because the mount point's parent
 * cannot be resolved - and "/" itself cannot be unmounted once taken.  So the
 * boot loader tells us which volume to use, exactly like Linux's root=.
 *
 * OCBL reads /boot/ocos-root.txt from the volume it loaded the kernel from
 * and passes its contents as "ocos.root=<device>".  A value of "-" (or an
 * absent hint) means "probe as before". */
static char g_root_hint[32];

void fs_root_set_hint(const char *device) {
    if (!device) { g_root_hint[0] = 0; return; }
    usize i = 0;
    while (device[i] && i < sizeof(g_root_hint) - 1) {
        g_root_hint[i] = device[i];
        i++;
    }
    g_root_hint[i] = 0;
}

/* Mount one candidate AT "/".  Once a candidate is accepted it must be the
 * right one: the root cannot be replaced afterwards. */
static int root_try(const char *fs_type, const char *device) {
    if (fs_vfs_mount(fs_type, "/", device) != 0) return 0;
    root_copy(g_root_status.fs_type, sizeof(g_root_status.fs_type), fs_type);
    root_copy(g_root_status.device, sizeof(g_root_status.device), device);
    return 1;
}

/* Mount the BOOT MEDIUM at /bootmedia when the root came from a
 * different device.
 *
 * The L1 loader searches /l1apps and then /bootmedia/l1apps
 * (services/l1/svc_l1_disk.c).  The second path was documented but
 * never actually created by anyone: nothing mounted a boot medium at
 * /bootmedia, so on a machine whose real root is a small writable disk
 * (the common `-cdrom release.iso -drive etc.img` layout) the /l1apps
 * directory exists only on the optical disc and the loader found zero
 * programs - live-caught running the K-09 SSH gate, where `sshd` came
 * back "command not found" on an ISO that demonstrably carries
 * /l1apps/sshd.elf.
 *
 * Picks the first device that is readable, carries a file system this
 * kernel knows, and is NOT the device the root already came from.
 * Best-effort by design: a machine with a single medium needs nothing
 * here (its /l1apps is already at /l1apps), so failure is silent.
 * Returns 1 when something was mounted. */
static int root_mount_bootmedia(void) {
    int n = driver_block_num_devices();
    for (int i = 0; i < n; i++) {
        driver_block_device_t *d = driver_block_get_device(i);
        if (!d || !d->present || !d->name[0]) continue;
        /* Skip the device the root came from - its /l1apps is already
         * reachable at /l1apps. */
        if (g_root_status.device[0] &&
            strcmp(d->name, g_root_status.device) == 0) continue;
        for (int f = 0; f < FS_ROOT_ORDER_N; f++) {
            fs_vfs_stat_t st;
            if (fs_vfs_mount(g_root_fs_order[f], BOOT_MEDIA_DIR, d->name) != 0)
                continue;
            /* Only keep it if it actually carries /l1apps - otherwise
             * unmount and try the next candidate so a stray data disk
             * cannot shadow the boot medium. */
            if (fs_vfs_stat(BOOT_MEDIA_DIR "/l1apps", &st) == 0 &&
                st.type == VFS_TYPE_DIR) {
                return 1;
            }
            (void)fs_vfs_umount(BOOT_MEDIA_DIR);
        }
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

    /* Pass 1: the volume the boot loader pointed us at wins outright.
     * Mounting anywhere but "/" is impossible before a root exists, so this
     * hint is what makes route B (separate FAT32 /boot + system volume)
     * deterministic instead of a race over device ordering. */
    for (int pass = 0; pass < 2; pass++) {
    int used_hint = (pass == 0 && g_root_hint[0]);
    for (int dev_i = 0; dev_i < n; dev_i++) {
        driver_block_device_t *d = driver_block_get_device(dev_i);
        if (!d || !d->present || !d->name[0]) continue;
        if (used_hint && strcmp(d->name, g_root_hint) != 0) continue;
        for (i = 0; i < FS_ROOT_ORDER_N; i++) {
            if (root_try(g_root_fs_order[i], d->name) == 1) {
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
                /* The L1 programs may live on a DIFFERENT medium than
                 * the root (release ISO + small data disk): make that
                 * medium reachable at /bootmedia so the loader's second
                 * search path actually exists. */
                if (root_mount_bootmedia())
                    screen_console_puts(l0_tr_("fs_root_bootmedia"));
                return 0;
            }
        }
    }
    }   /* end pass loop */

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

/* ---- WP-11b-realtek-wired-nic-fix2 4.2: the temporary directory ----
 *
 * Until this package /tmp existed only where the medium happened to carry
 * it.  On a boot from the release CD alone the root is iso9660, `mkdir
 * /tmp/x` answered "cannot create", and every program that needs scratch
 * space failed there - g6_test's T5 at its first mkdir, on every such boot
 * since the real root replaced the seeded ramfs (KI-WP11B-21).  Tests
 * that created /tmp themselves only papered over it for their own run.
 *
 * The system now provides /tmp by itself, in the boot flow, through the
 * same fs_vfs_mount() path every other mount uses - the mount table gets a
 * real entry, `mount` lists it, nothing is fabricated:
 *   - writable root with /tmp: the real directory is used as it is;
 *   - writable root without /tmp: the directory is created on the medium;
 *   - read-only root (iso9660): an empty ramfs is mounted at /tmp.  A /tmp
 *     the medium ships is shadowed for the session (the VFS keeps the old
 *     node and restores it on unmount), so nothing on the medium changes.
 */
static int g_tmp_kind;

int fs_root_mount_tmp(void) {
    if (g_tmp_kind != FS_TMP_NONE) return 0;

    int read_only = (strcmp(g_root_status.fs_type, "iso9660") == 0);
    fs_vfs_stat_t st;
    int have_dir = (fs_vfs_stat(FS_TMP_DIR, &st) == 0 && st.type == VFS_TYPE_DIR);

    if (read_only) {
        if (fs_vfs_mount("ramfs", FS_TMP_DIR, NULL) != 0) {
            screen_console_puts(l0_tr_("fs_root_tmp_failed"));
            return -1;
        }
        g_tmp_kind = FS_TMP_RAMFS;
        screen_console_puts(l0_tr_("fs_root_tmp_ramfs"));
        return 0;
    }

    if (have_dir) {
        g_tmp_kind = FS_TMP_REAL_DIR;
        screen_console_puts(l0_tr_("fs_root_tmp_real"));
        return 0;
    }
    if (fs_vfs_mkdir(FS_TMP_DIR) == 0) {
        g_tmp_kind = FS_TMP_REAL_DIR;
        screen_console_puts(l0_tr_("fs_root_tmp_created"));
        return 0;
    }

    /* The root is not read-only by name but refused the directory (a full
     * or write-protected volume, or /tmp exists and is not a directory):
     * fall back to the same ramfs, so scratch space exists either way. */
    if (fs_vfs_mount("ramfs", FS_TMP_DIR, NULL) == 0) {
        g_tmp_kind = FS_TMP_RAMFS;
        screen_console_puts(l0_tr_("fs_root_tmp_ramfs"));
        return 0;
    }
    screen_console_puts(l0_tr_("fs_root_tmp_failed"));
    return -1;
}

/* ---- WP-11b-realtek-wired-nic-fix5 (KI-WP10D-05): the log directory ----
 *
 * The kernel log's on-disk channel is /var/log/kernel.log
 * (services/klog, svc_klog_file.c).  A boot from the release CD has a
 * read-only iso9660 root that carries no /var/log: `logctl status`
 * answered "file: /var/log/kernel.log not open", a flush wrote nothing
 * and the rotation chain never had a file - the whole file channel of
 * the log existed on an installed (writable) system only.  /var/log is
 * now provided the way /tmp is (above):
 *   - read-only root: a ramfs is mounted at /var and /var/log is created
 *     in it - the log lives in memory for this session (a read-only
 *     medium cannot carry it across reboots; `logctl status` says so);
 *   - writable root without /var/log: the directory is created on the
 *     medium - a real persistent log, as before. */
int fs_root_mount_varlog(void) {
    int read_only = (strcmp(g_root_status.fs_type, "iso9660") == 0);
    fs_vfs_stat_t st;
    if (read_only) {
        if (fs_vfs_mount("ramfs", "/var", NULL) != 0) {
            screen_console_puts(l0_tr_("fs_root_varlog_failed"));
            return -1;
        }
        if (fs_vfs_mkdir(FS_VARLOG_DIR) != 0) {
            screen_console_puts(l0_tr_("fs_root_varlog_failed"));
            return -1;
        }
        screen_console_puts(l0_tr_("fs_root_varlog_ramfs"));
        return 0;
    }
    if (fs_vfs_stat(FS_VARLOG_DIR, &st) == 0 && st.type == VFS_TYPE_DIR)
        return 0;                       /* the medium carries /var/log */
    if (fs_vfs_mkdir("/var") != 0 && !(fs_vfs_stat("/var", &st) == 0 && st.type == VFS_TYPE_DIR))
        return -1;
    if (fs_vfs_mkdir(FS_VARLOG_DIR) != 0)
        return -1;
    screen_console_puts(l0_tr_("fs_root_varlog_created"));
    return 0;
}

int fs_root_tmp_kind(void) {
    return g_tmp_kind;
}

int fs_root_is_real(void) {
    return g_root_status.mounted ? 1 : 0;
}
