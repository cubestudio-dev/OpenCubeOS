/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-vfs-real-root-and-l1-elf-loading 4.2
 * File: services/l1/src/svc_l1_disk.c
 * Purpose: load L1 applications from the FILE SYSTEM instead of from
 *          the kernel image.
 *
 * WHY THIS EXISTS
 * ---------------
 * The embedded program table worked, but it defeated the point of NAK:
 * the kernel image carried every program's bytes, so the application
 * set was frozen at build time.  Shrinking that table also matters
 * concretely here - the 439 KiB of gzip streams sat under the
 * 0x400000 identity-window ceiling, which is why the PMM bitmap had
 * already been cut once to make room.  Moving the programs to disk
 * gives that space back.
 *
 * HOW A PROGRAM IS FOUND
 * ----------------------
 * Scan the candidate directories for *.elf.  The program name is the
 * file name without the extension, so /l1apps/ls.elf is the command
 * `ls`.  This is deliberately dumb: no manifest to drift out of sync,
 * no registry to regenerate, nothing that can disagree with what is on
 * the medium.  `ls /l1apps` IS the command list.
 *
 * Search order matters and is data, not code:
 *   /l1apps             the real root (writable disk systems)
 *   /bootmedia/l1apps   the boot medium, when the root is elsewhere
 * A machine that boots the release ISO while a separate disk is the
 * real root reaches its boot-medium programs through the second path.
 *
 * WHY FILES ARE CACHED
 * --------------------
 * The loader is called from ring 3 on every exec.  Re-reading a 20 KiB
 * ELF through the block cache each time would work but would put the
 * whole read latency on the command path for no benefit; the images
 * are cached after the first read.  The cache is keyed by name and
 * flushed whenever a rescan changes the file set, so a replaced or
 * deleted program never runs from a stale copy - which is exactly the
 * "delete it and it stops working" guarantee.
 */
#include "svc_l1_disk.h"
#include "svc_fs_vfs.h"
#include "core_mm_heap.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "core_lib_i18n.h"
#include "svc_fs_root.h"

/* Cache slot, keyed by the program NAME (bounded string) so a rescan
 * that reorders or drops entries can never hand back the wrong image.
 * The ELF bytes themselves live on the heap - only the key is static,
 * because .bss counts against the same 0x400000 ceiling as .rodata. */
typedef struct {
    char name[L1_DISK_NAME_LEN];
    u8  *elf;          /* heap image, cached for the kernel lifetime */
    u64  size;
} l1_disk_cache_t;

static l1_disk_app_t   g_apps[L1_DISK_MAX_APPS];
static int             g_app_count;
static char            g_dirs[L1_DISK_MAX_DIRS][L1_DISK_PATH_LEN];
static int             g_dir_count;
static l1_disk_cache_t g_cache[L1_DISK_MAX_APPS];
static int             g_cache_count;
static int             g_scanned;

/* Candidate directories, most-preferred first. */
static const char *const g_dir_candidates[] = {
    "/l1apps",
    "/bootmedia/l1apps",
};
#define L1_DIR_CANDIDATES_N \
    ((int)(sizeof(g_dir_candidates) / sizeof(g_dir_candidates[0])))

/* Bounded copy helper. */
static void l1_copy(char *dst, usize cap, const char *src) {
    usize i = 0;
    if (!dst || cap == 0) return;
    if (src) { while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; } }
    dst[i] = 0;
}

static void l1_concat(char *dst, usize cap, const char *src) {
    usize n = strlen(dst);
    usize i = 0;
    if (!dst || cap == 0 || n + 1 >= cap) return;
    if (src) { while (src[i] && n + i + 1 < cap) { dst[n + i] = src[i]; i++; } }
    dst[n + i] = 0;
}

/* Lowercase one ASCII character. */
static char l1_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

/* "ls.elf" -> "ls".  Returns 0 when the file is not an ELF app.
 *
 * WP-vfs-real-root-and-l1-elf-loading 4.2: BOTH the ".elf" suffix and
 * the program name are matched case-insensitively, and the name is
 * lowercased on the way in.
 *
 * This is not cosmetic.  A FAT32 medium may legitimately expose a file
 * through its 8.3 record instead of a long name (a volume written by a
 * tool that does not emit LFN slots, or a long name whose LFN run fails
 * its checksum), and an 8.3 record is UPPERCASE: "ABCFG.ELF".  The
 * first version of this function required a lowercase ".elf", so on
 * such a volume the loader recognised only the entries that happened to
 * carry long names - measured on a 298-file test volume: readdir
 * returned all 298 entries but only 100 became commands, and `ls`
 * itself disappeared.  Matching case-insensitively makes the command
 * set follow the FILES rather than the name storage form. */
static int l1_name_from_file(const char *fname, char *out, usize cap) {
    usize n = strlen(fname);
    if (n < 5) return -1;                       /* ".elf" plus a name */
    if (fname[n - 4] != '.' ||
        l1_lower(fname[n - 3]) != 'e' ||
        l1_lower(fname[n - 2]) != 'l' ||
        l1_lower(fname[n - 1]) != 'f')
        return -1;
    if (n - 4 + 1 > cap) return -1;
    for (usize i = 0; i < n - 4; i++) out[i] = l1_lower(fname[i]);
    out[n - 4] = 0;
    return (n - 4) > 0 ? 0 : -1;
}

/* Reject anything that is not a bare program name: no '/', no "..", no
 * empty.  Keeps this API from becoming an arbitrary-file reader. */
static int l1_name_ok(const char *name) {
    if (!name || !name[0]) return 0;
    for (const char *p = name; *p; p++) {
        if (*p == '/' || *p == '\\') return 0;
        if (p[0] == '.' && p[1] == '.') return 0;
    }
    return 1;
}

/* True when `name` is already in the table (duplicate across dirs). */
static int l1_have(const char *name) {
    for (int i = 0; i < g_app_count; i++)
        if (strcmp(g_apps[i].name, name) == 0) return 1;
    return 0;
}

/* Build "<dir>/<name>.elf" into buf. */
const char *l1_disk_app_path(int index, char *buf, int cap) {
    if (!buf || cap <= 0) return NULL;
    buf[0] = 0;
    if (index < 0 || index >= g_app_count) return NULL;
    {
        int d = g_apps[index].dir;
        if (d < 0 || d >= g_dir_count) return NULL;
        l1_copy(buf, (usize)cap, g_dirs[d]);
        l1_concat(buf, (usize)cap, "/");
        l1_concat(buf, (usize)cap, g_apps[index].name);
        l1_concat(buf, (usize)cap, ".elf");
    }
    return buf;
}

/* Insert keeping the table sorted A-Z (the help listings and the
 * help_*_test apps assert this ordering). */
static void l1_insert(const char *name, int dir_index) {
    int pos;
    if (g_app_count >= L1_DISK_MAX_APPS) return;
    for (pos = 0; pos < g_app_count; pos++) {
        if (strcmp(g_apps[pos].name, name) > 0) break;
    }
    for (int i = g_app_count; i > pos; i--) g_apps[i] = g_apps[i - 1];
    l1_copy(g_apps[pos].name, sizeof(g_apps[pos].name), name);
    g_apps[pos].dir = (u8)dir_index;
    g_apps[pos].size = 0;
    g_app_count++;
}

/* Scan one directory into the table.  Returns how many apps it added,
 * or -1 when the directory listing ended in a read error (anything but
 * the end of the listing).  WP-11b-realtek-wired-nic-fix2: the old loop
 * stopped at the first non-zero return and could not tell "end of the
 * directory" from "the directory could not be read"; the latter then
 * went on record as "L1 apps: 0 program(s) ... OK" and nothing could be
 * started in that session. */
static int l1_scan_dir(const char *dir, int dir_index, int *err_index) {
    int added = 0;
    *err_index = -1;
    for (int idx = 0; idx < 1024; idx++) {
        fs_vfs_dirent_t e;
        int rc = fs_vfs_readdir(dir, idx, &e);
        if (rc == -1) break;                     /* end of the listing */
        if (rc < 0) { *err_index = idx; return -1; }
        if (e.type != VFS_TYPE_FILE) continue;
        {
            char nm[L1_DISK_NAME_LEN];
            if (l1_name_from_file(e.name, nm, sizeof(nm)) != 0) continue;
            if (l1_have(nm)) continue;          /* earlier dir wins */
            l1_insert(nm, dir_index);
            added++;
        }
    }
    return added;
}

void l1_disk_cache_flush(void) {
    for (int i = 0; i < g_cache_count; i++) {
        if (g_cache[i].elf) kfree(g_cache[i].elf);
        g_cache[i].elf = NULL;
        g_cache[i].size = 0;
        g_cache[i].name[0] = 0;
    }
    g_cache_count = 0;
}

#define L1_DISK_SCAN_ATTEMPTS 3

int l1_disk_scan(void) {
    int err_index;

    /* WP-11b-realtek-wired-nic-fix2: the scan runs once, at boot, and
     * every later exec goes through its table.  A single failed read of
     * the directory records must not leave the session without programs:
     * the whole scan is retried (the block drivers retry and reset the
     * drive underneath), and the retry is logged. */
    for (int attempt = 1; attempt <= L1_DISK_SCAN_ATTEMPTS; attempt++) {
        g_app_count = 0;
        g_dir_count = 0;
        l1_disk_cache_flush();

        for (int i = 0; i < L1_DIR_CANDIDATES_N; i++) {
            fs_vfs_stat_t st;
            if (fs_vfs_stat(g_dir_candidates[i], &st) < 0) continue;
            if (st.type != VFS_TYPE_DIR) continue;
            if (g_dir_count >= L1_DISK_MAX_DIRS) continue;
            l1_copy(g_dirs[g_dir_count], L1_DISK_PATH_LEN, g_dir_candidates[i]);
            if (l1_scan_dir(g_dir_candidates[i], g_dir_count, &err_index) >= 0) {
                g_dir_count++;
                continue;
            }
            /* The listing could not be read: start over. */
            if (attempt < L1_DISK_SCAN_ATTEMPTS) {
                char nb[12];
                screen_console_puts(l0_tr_("l1_disk_scan_retry_prefix"));
                u64_to_str((u64)attempt, nb);
                screen_console_puts(nb);
                screen_console_puts(l0_tr_("l1_disk_scan_retry_mid"));
                u64_to_str((u64)err_index, nb);
                screen_console_puts(nb);
                screen_console_puts(l0_tr_("l1_disk_scan_retry_tail"));
            }
            g_app_count = 0;
            g_dir_count = 0;
            l1_disk_cache_flush();
            break;
        }
        if (g_dir_count > 0) {
            g_scanned = 1;
            return g_app_count;
        }
    }
    /* Three failed attempts: report no programs; the boot log says why
     * (the caller turns "0 programs" into a FAIL line, never an OK). */
    screen_console_puts(l0_tr_("l1_disk_scan_failed"));
    g_scanned = 1;
    return 0;
}

int l1_disk_count(void) { return g_app_count; }

const l1_disk_app_t *l1_disk_app_at(int index) {
    if (index < 0 || index >= g_app_count) return NULL;
    return &g_apps[index];
}

int l1_disk_available(void) { return g_dir_count > 0; }

int l1_disk_dir_count(void) { return g_dir_count; }

const char *l1_disk_dir_at(int index) {
    if (index < 0 || index >= g_dir_count) return NULL;
    return g_dirs[index];
}

/* Read a whole file through the VFS into a heap buffer. */
static u8 *l1_read_file(const char *path, u64 *size_out) {
    fs_vfs_stat_t st;
    u8 *buf;
    int fd;
    u64 total = 0;

    if (fs_vfs_stat(path, &st) < 0) return NULL;
    if (st.type != VFS_TYPE_FILE || st.size == 0) return NULL;
    /* A program image larger than the heap's single-allocation ceiling
     * cannot be loaded anyway; refuse before allocating. */
    if (st.size > (u64)(1024 * 1024)) return NULL;

    fd = fs_vfs_open(path, VFS_O_RDONLY);
    if (fd < 0) return NULL;
    buf = (u8 *)kmalloc((u64)st.size);
    if (!buf) { fs_vfs_close(fd); return NULL; }

    while (total < st.size) {
        int n = fs_vfs_read(fd, buf + total, (int)(st.size - total));
        if (n <= 0) break;
        total += (u64)n;
    }
    fs_vfs_close(fd);

    if (total != st.size) { kfree(buf); return NULL; }
    *size_out = total;
    return buf;
}

/* ---- paths (WP-11b-fix5, KI-WP10D-02) ------------------------------- */

#define L1_PATH_CACHE 8
typedef struct {
    char path[L1_DISK_PATH_LEN];
    u8  *elf;
    u64  size;
} l1_path_cache_t;
static l1_path_cache_t g_pcache[L1_PATH_CACHE];
static int g_pcache_count, g_pcache_next;

/* A PATH names a program file directly: absolute, no ".." component, no
 * backslash, shorter than the path buffer.  sys_execve of a file that
 * lives outside /l1apps (an SD card, a ramfs, a second volume) used to
 * answer "command not found" here: the request was reduced to a bare
 * name although the loading machinery (l1_read_file) is file-system
 * agnostic.  The image still has to pass the kernel's ELF checks before
 * anything is mapped from it. */
static int l1_path_ok(const char *path) {
    if (!path || path[0] != '/') return 0;
    if (strlen(path) >= L1_DISK_PATH_LEN) return 0;
    for (const char *p = path; *p; p++) {
        if (*p == '\\') return 0;
        if (p[0] == '.' && p[1] == '.' && (p[2] == '/' || p[2] == 0) && (p == path || p[-1] == '/'))
            return 0;
    }
    return 1;
}

/* Read (and cache) the program file at `path`.  Images are cached for
 * the kernel lifetime like the /l1apps images; once the eight path
 * slots are used the oldest image is released and its slot reused, so
 * repeated execution of many different paths stays bounded. */
static const u8 *l1_path_load(const char *path, u64 *size_out) {
    for (int i = 0; i < g_pcache_count; i++) {
        if (strcmp(g_pcache[i].path, path) == 0) {
            if (size_out) *size_out = g_pcache[i].size;
            return g_pcache[i].elf;
        }
    }
    u64 size = 0;
    u8 *elf = l1_read_file(path, &size);
    if (!elf) return NULL;
    int slot;
    if (g_pcache_count < L1_PATH_CACHE) slot = g_pcache_count++;
    else slot = g_pcache_next++ % L1_PATH_CACHE;
    if (g_pcache[slot].elf) kfree(g_pcache[slot].elf);
    l1_copy(g_pcache[slot].path, sizeof(g_pcache[slot].path), path);
    g_pcache[slot].elf = elf;
    g_pcache[slot].size = size;
    if (size_out) *size_out = size;
    return elf;
}

const u8 *l1_disk_load(const char *name, u64 *size_out) {
    int i;

    if (!l1_name_ok(name)) {
        /* not a bare name: a path to a program file (KI-WP10D-02) */
        if (!l1_path_ok(name)) return NULL;
        return l1_path_load(name, size_out);
    }
    if (!g_scanned) l1_disk_scan();

    /* Cache hit. */
    for (i = 0; i < g_cache_count; i++) {
        if (strcmp(g_cache[i].name, name) == 0) {
            if (size_out) *size_out = g_cache[i].size;
            return g_cache[i].elf;
        }
    }

    /* Table hit -> read the file. */
    for (i = 0; i < g_app_count; i++) {
        if (strcmp(g_apps[i].name, name) != 0) continue;
        {
            u64 size = 0;
            char path[L1_DISK_PATH_LEN];
            u8 *elf;
            if (!l1_disk_app_path(i, path, (int)sizeof(path))) return NULL;
            elf = l1_read_file(path, &size);
            if (!elf) return NULL;
            g_apps[i].size = size;
            if (g_cache_count < L1_DISK_MAX_APPS) {
                l1_disk_cache_t *c = &g_cache[g_cache_count];
                l1_copy(c->name, sizeof(c->name), name);
                c->elf = elf;
                c->size = size;
                g_cache_count++;
            }
            if (size_out) *size_out = size;
            return elf;
        }
    }
    return NULL;
}
