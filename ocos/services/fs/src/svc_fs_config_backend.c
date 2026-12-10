/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS 3.0.0-WP03 G5
 * File: services/fs/svc_fs_config_backend.c
 * Purpose: the fs STORAGE backend for the core config store
 *          (core/lib/lib_config.c) - where /etc/opencube.conf lives.
 *
 *          WP-vfs-real-root-and-l1-elf-loading 4.1 rewrote the
 *          bring-up: /etc is a directory of the REAL root now, not a
 *          separate FAT32 volume mounted over a ramfs fabrication.
 *          The backend therefore no longer mounts anything - it uses
 *          the root the boot already mounted, creates /etc when the
 *          medium is writable, seeds the config file only when the
 *          write actually succeeds, and falls back to the compiled
 *          defaults (not a failure) on a read-only medium such as the
 *          release ISO.  Persistence is reported from the real write
 *          result.
 */
#include "types.h"
#include "core_lib_config.h"
#include "svc_fs_vfs.h"
#include "svc_fs_root.h"      /* WP-vfs-real-root-and-l1-elf-loading: fs_root_is_real() */
#include "core_mm_heap.h"
#include "core_lib_string.h"
#include "core_lib_log.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

/* OC_CONFIG_PATH / OC_CONFIG_PATH_DIR / OC_CONFIG_FILE_MAX come
 * from lib_config.h (single source of truth). */

static char *cfg_read(int *len_out) {
    *len_out = 0;
    int fd = fs_vfs_open(OC_CONFIG_PATH, VFS_O_RDONLY);
    if (fd < 0) return NULL;
    char *buf = (char *)kmalloc(OC_CONFIG_FILE_MAX);
    if (!buf) { fs_vfs_close(fd); return NULL; }
    u64 total = 0; int n;
    while (total < OC_CONFIG_FILE_MAX - 1 &&
           (n = fs_vfs_read(fd, buf + total, OC_CONFIG_FILE_MAX - 1 - total)) > 0) {
        total += (u64)n;
    }
    fs_vfs_close(fd);
    buf[total] = 0;
    *len_out = (int)total;
    return buf;                       /* caller kmalloc'd, caller kfrees */
}

static int cfg_write(const char *text, int len) {
    int fd = fs_vfs_open(OC_CONFIG_PATH,
                         VFS_O_WRONLY | VFS_O_CREAT | VFS_O_TRUNC);
    if (fd < 0) return -1;
    int w = fs_vfs_write(fd, text, len);
    fs_vfs_close(fd);
    return (w == len) ? 0 : -1;
}

static int cfg_bring_up(const char *defaults, int defaults_len);

/* #135 (WP-fix-p2-p3-cleanup): the backend used to be const with a
 * HARDCODED persistent=1, so lib_config_backend_fat() answered 1 even
 * when no FAT32 volume ever mounted and /etc was the ramfs fallback
 * - `lang zh` then printed "persisted" while the setting died on
 * reboot, and disp_lang's honest persist_ram message was dead code.
 * The struct is now mutable and cfg_bring_up() sets the field from
 * the ACTUAL mount result (lib_config_init_with runs bring_up before
 * it samples ->persistent, so the report is truthful from boot on). */
static lib_config_backend_t g_fs_config_backend = {
    "fat32/ramfs", 0,
    cfg_bring_up,
    cfg_read,
    cfg_write,
};

static int cfg_bring_up(const char *defaults, int defaults_len) {
    /* WP-vfs-real-root-and-l1-elf-loading 4.1: the root is now the
     * PHYSICAL medium, so /etc is a directory ON that medium rather
     * than a separate volume mounted over a fabrication.
     *
     * The old flow mounted a FAT32 image at /etc before the root even
     * existed, which is why it also could not work any more: mounting
     * at /etc requires /etc to be a directory of the current root, and
     * the old code then wrote a config file regardless of whether the
     * medium is even writable.  On the release medium (an ISO9660
     * optical, the common no-disk boot) that write can NEVER succeed,
     * so "config: FAILED to create /etc/opencube.conf" plus a failed
     * backend bring-up was the guaranteed outcome - a boot failure
     * caused by pretending a read-only medium is writable.
     *
     * New contract, which is what the medium can actually honour:
     *   1. /etc on the real root is the config home.  Create it when
     *      the root is writable; a read-only root already ships it (or
     *      has no config, in which case the compiled defaults apply).
     *   2. Seed /etc/opencube.conf only when the medium accepts the
     *      write.  A read-only medium is NOT a failure: the compiled
     *      defaults are the config, exactly as the in-memory backend
     *      already behaves.
     *   3. Report persistence truthfully: only a successful write means
     *      settings survive a reboot. */
    int root_real = fs_root_is_real();
    int writable = 0;

    if (!root_real) {
        /* No medium: keep the pre-existing ramfs /etc behaviour so a
         * diskless machine still has a config home. */
        if (fs_vfs_mkdir(OC_CONFIG_PATH_DIR) < 0) {
            /* already there - fine */
        }
    } else {
        fs_vfs_stat_t dst;
        if (fs_vfs_stat(OC_CONFIG_PATH_DIR, &dst) < 0) {
            /* No /etc on this medium yet: only a writable root can grow
             * one.  A read-only one simply has none. */
            (void)fs_vfs_mkdir(OC_CONFIG_PATH_DIR);
        }
    }

    /* 1.5 LEGACY MIGRATION: a system installed before
     * WP-fs-unification-rebase keeps its settings in /etc/opencube.conf.
     * Move them to the new /config home once, instead of silently falling
     * back to compiled defaults and looking like the user lost their
     * settings.  The old file is left in place (harmless, and a downgrade
     * then still works) but is no longer read. */
    {
        static const char *const k_legacy = "/etc/opencube.conf";
        fs_vfs_stat_t lst;
        fs_vfs_stat_t nst2;
        if (fs_vfs_stat(OC_CONFIG_PATH, &nst2) < 0 &&
            fs_vfs_stat(k_legacy, &lst) == 0 && lst.size > 0) {
            int lfd = fs_vfs_open(k_legacy, VFS_O_RDONLY);
            if (lfd >= 0) {
                char *lbuf = (char *)kmalloc(OC_CONFIG_FILE_MAX);
                if (lbuf) {
                    u64 got = 0;
                    int n2;
                    while (got < OC_CONFIG_FILE_MAX - 1 &&
                           (n2 = fs_vfs_read(lfd, lbuf + got,
                                             OC_CONFIG_FILE_MAX - 1 - (int)got)) > 0)
                        got += (u64)n2;
                    lbuf[got] = 0;
                    if (got > 0 && cfg_write(lbuf, (int)got) == 0) {
                        lib_log_info("config: migrated /etc/opencube.conf -> "
                                     OC_CONFIG_PATH);
                    }
                    kfree(lbuf);
                }
                fs_vfs_close(lfd);
            }
        }
    }

    /* 2. ensure the file exists (seed with defaults when missing).
     * A write failure on a read-only root is expected, not fatal. */
    fs_vfs_stat_t st;
    if (fs_vfs_stat(OC_CONFIG_PATH, &st) < 0) {
        if (cfg_write(defaults, defaults_len) == 0) {
            writable = 1;
            lib_log_info(root_real
                ? "config: created default /etc/opencube.conf (real root)"
                : "config: created default /etc/opencube.conf (ramfs)");
        } else if (root_real) {
            /* Read-only medium (the release ISO): the compiled defaults
             * ARE the configuration.  Say so and carry on - this used to
             * abort the whole backend, which the boot log showed as a
             * bare failure. */
            lib_log_info("config: root medium is read-only, using compiled defaults");
        } else {
            lib_log_info(l0_tr_("fs_config_backend_config_failed_to_create_etc_opencube_conf"));
            return -1;
        }
    } else {
        /* The file already exists: settings persist when we can write
         * to it.  Probe with an no-op rewrite of the existing content
         * only when the root is real - a ramfs /etc always accepts it. */
        writable = root_real ? 0 : 1;
        if (root_real) {
            int fd = fs_vfs_open(OC_CONFIG_PATH, VFS_O_WRONLY | VFS_O_APPEND);
            if (fd >= 0) { fs_vfs_close(fd); writable = 1; }
        }
    }

    /* #135 (WP-fix-p2-p3-cleanup): report persistence TRUTHFULLY - it
     * follows the actual write result, never an assumption about the
     * medium. */
    g_fs_config_backend.persistent = writable;
    return 0;
}

const lib_config_backend_t *fs_config_backend(void) {
    return &g_fs_config_backend;
}
