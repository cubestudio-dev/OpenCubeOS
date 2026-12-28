/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-09-fix5
 * File: kernel/lib/lib_config.h
 * Purpose: system configuration file subsystem.
 *
 * /etc/opencube.conf is the FIRST user-editable configuration file of the
 * system.  It is plain ASCII text ("key=value" lines, '#' comments, blank
 * lines ignored) and lives on the FAT32 /etc volume so it survives reboots;
 * when no disk is present the kernel falls back to a ramfs /etc and seeds
 * it with the compiled-in defaults (non-persistent, still fully functional).
 *
 * Well-known keys (WP-09-fix5 + WP-10u):
 *
 *   update_url    - HTTP or HTTPS URL of the update manifest (JSON).
 *                 default: https://cubestudio-dev.github.io/OpenCubeOS/update.json
 *   auto_check    - "yes" / "no": run the update check automatically after
 *                 boot completes.  default: "no".
 *   package_url   - HTTP or HTTPS base for update packages (WP-10u).
 *                 Recorded in update.json (package_url) and kept here as
 *                 documentation/fallback.  default: "" (no offline base).
 *   online_update - "yes" / "no": allow the in-system online update
 *                 (oc> update).  "no" restricts the system to offline
 *                 packages (update --local from a USB drive).
 *                 default: "yes".
 *
 * Defined behaviour for missing / empty / invalid values:
 *
 *   - file missing            -> lib_config_init() recreates it from the
 *                                built-in defaults at boot.  On a medium
 *                                that cannot hold the file (the read-only
 *                                release medium, no medium at all) the
 *                                built-in defaults ARE the configuration:
 *                                reads return them and a write stays in
 *                                effect for the session only
 *                                (lib_config_write() succeeds;
 *                                lib_config_backend_fat() is 0, and the
 *                                restore-defaults call clears the session
 *                                values);
 *   - key missing             -> lib_config_read() returns
 *                                OC_CONFIG_E_NOKEY; read_default() fills
 *                                in the default value;
 *   - empty value ("key=")    -> same as key missing;
 *   - auto_check invalid      -> treated as "no" (safe default), a warning
 *                                is logged;
 *   - update_url invalid      -> accepted by lib_config_write (prefix is only
 *                                validated at check time so the user can
 *                                pre-stage http or https URLs);
 *   - non-ASCII bytes         -> rejected on write, ignored on read
 *                                (line skipped; the system is ASCII-only).
 *
 * The public L1 extension surface is l1_ext_config_read / _write / _get_all
 * (kernel/ext.h).  The lib_config_* names here are the kernel-internal
 * implementation.
 */
#ifndef OC_CONFIG_H
#define OC_CONFIG_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* WP-fs-unification-rebase: the config store lives in /config on the REAL
 * root partition, not in /etc.
 *
 * /etc was the historical home (inherited from Unix convention) and, back
 * when the VFS root was a ramfs fabrication, it was a fake directory that
 * died on every reboot.  The VFS is real now, but a system that keeps its
 * own single configuration file inside the Unix-tools directory is still
 * confusing: /etc is where PORTED Unix software keeps its files, and this
 * one belongs to Open Cube itself.  /config makes the ownership obvious,
 * keeps it clear of anything a package might ship, and is still an ordinary
 * directory of the real root, so persistence semantics are unchanged.
 *
 * Every reader and writer of the config goes through OC_CONFIG_PATH, so
 * this single pair of defines is the whole migration - see
 * etc-migration.md of the fs-unification rebase (archived evidence)
 * for the audit. */
#define OC_CONFIG_PATH        "/config/opencube.conf"
#define OC_CONFIG_PATH_DIR    "/config"
#define OC_CONFIG_KEY_URL     "update_url"
#define OC_CONFIG_KEY_AUTOCHECK "auto_check"
#define OC_CONFIG_KEY_PACKAGE_URL "package_url"
#define OC_CONFIG_KEY_ONLINE_UPDATE "online_update"
/* fix3: user-configurable shell output language (en / zh) */
#define OC_CONFIG_KEY_SHELL_LANG "shell.lang"

/* WP-vmware-input-fix 4.2: which boot UI the NEXT boot uses.
 *
 *   boot.ui = log     - the classic scrolling console: every stage line
 *                       with its timestamp goes to the screen (the
 *                       factory default; it is what makes a failure
 *                       diagnosable instead of hidden behind a bar)
 *   boot.ui = splash  - the centered logo + phase progress bar, with the
 *                       full log still captured to klog
 *
 * Set from ring 3 with `config set boot.ui splash` (persisted here) or
 * from the shell with `boot-ui splash`.  Unknown values are rejected, so
 * a typo cannot leave the machine in an unbootable UI state. */
#define OC_CONFIG_KEY_BOOT_UI  "boot.ui"
#define OC_CONFIG_BOOT_UI_LOG    "log"
#define OC_CONFIG_BOOT_UI_SPLASH "splash"
#define OC_CONFIG_DEFAULT_SHELL_LANG "en"

#define OC_CONFIG_DEFAULT_URL       "https://cubestudio-dev.github.io/OpenCubeOS/update.json"
#define OC_CONFIG_DEFAULT_AUTOCHECK "no"
#define OC_CONFIG_DEFAULT_PACKAGE_URL "https://github.com/cubestudio-dev/OpenCubeOS/releases/latest"
#define OC_CONFIG_DEFAULT_ONLINE_UPDATE "yes"

/* Limits (ASCII only; values are trimmed of surrounding spaces). */
#define OC_CONFIG_KEY_MAX     64
#define OC_CONFIG_VAL_MAX     256
#define OC_CONFIG_LINE_MAX    320   /* key '=' value '\n' */
#define OC_CONFIG_FILE_MAX    4096  /* config files stay small */

/* lib_config_read() error codes (all negative). */
#define OC_CONFIG_E_ARGS    (-1)  /* NULL / bad arguments                */
#define OC_CONFIG_E_NOFILE  (-2)  /* /etc/opencube.conf missing or unreadable */
#define OC_CONFIG_E_NOKEY   (-3)  /* key not found (or empty value)      */
#define OC_CONFIG_E_TOOLONG (-4)  /* value does not fit the output buffer */
#define OC_CONFIG_E_IO      (-5)  /* VFS read/write error                */

/* ---- lifecycle ------------------------------------------------------- */

/* Boot-time setup: try to mount the FAT32 /etc volume (ata0), fall back to
 * a ramfs /etc, and make sure /etc/opencube.conf exists (recreate from the
 * built-in defaults when missing).  Returns 0 on success, negative on
 * unrecoverable error.  Safe to call once; later calls are no-ops. */
/* 3.0.0-WP03 G5: the STORAGE backend - the key-value mechanism
 * (this file) is core; the fs side (mount /etc, stat, read, write)
 * is installed at boot by services/fs (fs_config_backend).  A NULL
 * backend (or plain lib_config_init()) runs on the compiled
 * defaults with no persistence. */
typedef struct lib_config_backend {
    const char *name;            /* log text: "fat32"/"ramfs"/"memory" */
    int  persistent;             /* values survive a reboot            */
    /* mount + ensure the file exists (seed `defaults` when missing);
     * returns 0 on success */
    int  (*bring_up)(const char *defaults, int defaults_len);
    /* read the whole file into a kmalloc'd buffer (caller kfree()s);
     * NULL = no file */
    char *(*read)(int *len_out);
    /* overwrite the file; 0 = success */
    int  (*write)(const char *text, int len);
} lib_config_backend_t;

int lib_config_init_with(const lib_config_backend_t *backend);
int lib_config_init(void);   /* = init_with(NULL): in-memory defaults */

/* Delete the config file and recreate it from the built-in defaults.
 * Returns 0 on success. */
int lib_config_restore_defaults(void);

/* ---- key/value access ------------------------------------------------ */

/* Strict read: 0 on success (val_out NUL-terminated),
 * OC_CONFIG_E_* on error.  Whitespace around the value is trimmed. */
int lib_config_read(const char *key, char *val_out, int outlen);

/* Lenient read: like lib_config_read() but a missing file / missing key /
 * empty value yields default_value instead of an error (returns 0,
 * val_out = default_value).  Returns OC_CONFIG_E_* only for bad args or
 * I/O errors. */
int lib_config_read_default(const char *key, char *val_out, int outlen,
                           const char *default_value);

/* Write (create or replace) a key with the given value.  The rest of the
 * file (comments, other keys, blank lines) is preserved.  The value must
 * be printable ASCII (0x20..0x7E) after trimming.  Returns 0 on success.
 * auto_check additionally validates to yes/no (case-insensitive). */
int lib_config_write(const char *key, const char *value);

/* Read the whole configuration file into buf (NUL-terminated).
 * Returns the number of bytes (excluding the NUL) or OC_CONFIG_E_*. */
int lib_config_get_all(char *buf, int buflen);

/* Built-in defaults (also used to seed the file). */
const char *lib_config_default_url(void);
const char *lib_config_default_autocheck(void);

/* Boot-time policy helper: 1 when auto_check=yes, else 0 (invalid values
 * fall back to "no" with a logged warning - documented defaults policy). */
int lib_config_autocheck_enabled(void);

/* fix3: 1 when /etc/opencube.conf lives on the FAT32 /etc volume
 * (lib_config_write edits survive reboots), 0 on the ramfs fallback
 * (writes are in-memory only). Set by lib_config_init(). */
int lib_config_backend_fat(void);

/* WP-10u policy helper: 1 when online_update=yes (default), else 0.
 * Missing key -> enabled (default); invalid values fall back to the
 * default with a logged warning. */
int lib_config_online_update_enabled(void);

/* 3.0.0-WP03: the config accessors formerly declared in the l1_ext.h
 * grab-bag (services/l1/, sections 5) - declarations moved next to their
 * implementations.  The dead shell_cmd_config / shell_cmd_config_test
 * declarations (oc> command bodies, G1) were removed with the user plane. */
int  l1_ext_config_read(const char *key, char *val_out, int outlen);
int  l1_ext_config_write(const char *key, const char *value);
int  l1_ext_config_get_all(char *buf, int buflen);

#ifdef __cplusplus
}
#endif

#endif /* OC_CONFIG_H */
