/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: ocire/ocire_fs_ext.c
 * Purpose: ext4 and exFAT read/write inside the OCIRE recovery kernel.
 *
 * OCIRE is an independent kernel (own include tree, own linker script, no
 * OCOS headers, no heap, no VFS).  Rather than write a third and fourth
 * copy of two large drivers, the OCOS implementations are compiled in
 * VERBATIM through ocire/shim/ - a handful of headers that map OCOS's
 * primitive names onto OCIRE's - and the three VFS entry points the drivers
 * actually reference are implemented below against a bounded arena.
 *
 * That keeps one implementation of ext4 (including its JBD2 replay) and one
 * of exFAT for both kernels: a bug fixed in ocos/services/fs/src/ is fixed
 * in the recovery environment too, which is the whole point of the
 * filesystem contract this work package exists to establish.
 */
#include "ocire_types.h"
#include "ocire_ata.h"
#include "ocire_util.h"
#include "ocire_console.h"

#include "types.h"
#include "core_mm_heap.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "svc_block_drivers.h"
#include "svc_fs_vfs.h"

/* ---- the bounded arena (OCIRE has no heap) ---- */
static u8  g_fs_arena[OCIRE_FS_ARENA_SIZE];
static u32 g_fs_arena_used;

void *ocire_fs_alloc(u32 len) {
    u32 a = (len + 15u) & ~15u;
    if (g_fs_arena_used + a > OCIRE_FS_ARENA_SIZE) return (void *)0;
    {
        void *p = (void *)&g_fs_arena[g_fs_arena_used];
        g_fs_arena_used += a;
        return p;
    }
}
void ocire_fs_free(void *p) { (void)p; }
void ocire_fs_arena_reset(void) { g_fs_arena_used = 0; }

/* ---- i18n: turn the drivers' message keys into readable words ---- */
const char *ocire_fs_tr(const char *key) {
    static char out[96];
    const char *p = key;
    usize i = 0, o = 0;
    if (!key) return "";
    /* strip the family prefix so "fs_ext4_ext_registered_read_only"
     * becomes "registered read only" */
    if (oc_fs_strncmp(p, "fs_ext4_ext_", 12) == 0)      p += 12;
    else if (oc_fs_strncmp(p, "fs_exfat_exfat_", 15) == 0) p += 15;
    else if (oc_fs_strncmp(p, "fs_ext4_", 8) == 0)      p += 8;
    else if (oc_fs_strncmp(p, "fs_exfat_", 9) == 0)     p += 9;
    while (p[i] && o < sizeof(out) - 1) {
        out[o++] = (p[i] == '_') ? ' ' : p[i];
        i++;
    }
    out[o] = 0;
    return out;
}

/* ---- string helpers ---- */
void *oc_fs_memset(void *d, int c, usize n) {
    u8 *p = (u8 *)d; while (n--) *p++ = (u8)c; return d;
}
void *oc_fs_memcpy(void *d, const void *s, usize n) {
    u8 *a = (u8 *)d; const u8 *b = (const u8 *)s; while (n--) *a++ = *b++; return d;
}
int oc_fs_memcmp(const void *a, const void *b, usize n) {
    const u8 *x = (const u8 *)a, *y = (const u8 *)b;
    while (n--) { if (*x != *y) return (int)*x - (int)*y; x++; y++; }
    return 0;
}
usize oc_fs_strlen(const char *s) { usize n = 0; while (s && s[n]) n++; return n; }
int oc_fs_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(u8)*a - (int)(u8)*b;
}
int oc_fs_strncmp(const char *a, const char *b, usize n) {
    while (n && *a && *a == *b) { a++; b++; n--; }
    if (!n) return 0;
    return (int)(u8)*a - (int)(u8)*b;
}
char *oc_fs_strcpy(char *d, const char *s) {
    char *r = d; while ((*d++ = *s++) != 0) {} return r;
}
char *oc_fs_strncpy(char *d, const char *s, usize n) {
    usize i = 0;
    for (; i < n && s[i]; i++) d[i] = s[i];
    for (; i < n; i++) d[i] = 0;
    return d;
}
char *oc_fs_strcat(char *d, const char *s) {
    char *r = d; while (*d) d++; while ((*d++ = *s++) != 0) {} return r;
}
int oc_fs_strcasecmp(const char *a, const char *b) {
    /* BUGFIX: the first cut of this shim ran an "upper-case is already upper"
     * branch that actually did x -= 32 on 'A'..'Z', turning 'O' into '/'.
     * Every exFAT name comparison then compared mangled bytes, so the exFAT
     * driver could not find files it had just written - which looked like a
     * driver bug until the on-disk NameHash and SetChecksum came out correct
     * and the comparison itself was the only thing left. */
    for (;;) {
        u8 x = (u8)*a++, y = (u8)*b++;
        if (x >= 'A' && x <= 'Z') x = (u8)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (u8)(y + 32);
        if (x != y) return (int)x - (int)y;
        if (!x) return 0;
    }
}
usize u64_to_str(u64 v, char *out) {
    int n = 0; char t[32];
    if (!v) { out[0] = '0'; out[1] = 0; return 1; }
    while (v) { t[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    for (int i = 0; i < n; i++) out[i] = t[n - 1 - i];
    out[n] = 0; return (usize)n;
}
usize u64_to_hex(u64 v, char *out, int upper) {
    static const char lo[] = "0123456789abcdef";
    static const char up[] = "0123456789ABCDEF";
    const char *d = upper ? up : lo;
    char t[32]; int n = 0, i;
    if (!v) { out[0] = '0'; out[1] = 0; return 1; }
    while (v) { t[n++] = d[v & 0xFu]; v >>= 4; }
    for (i = 0; i < n; i++) out[i] = t[n - 1 - i];
    out[n] = 0; return (usize)n;
}

/* ---- block layer: OCOS names -> OCIRE ATA ---- */
static driver_block_device_t g_fs_dev;

driver_block_device_t *ocire_fs_get_device(int index) {
    const ocire_ata_dev_t *info = ocire_ata_dev(index);
    if (!info || !info->present) return (driver_block_device_t *)0;
    oc_fs_memset(&g_fs_dev, 0, (usize)sizeof(g_fs_dev));
    g_fs_dev.name[0] = 'a'; g_fs_dev.name[1] = 't'; g_fs_dev.name[2] = 'a';
    g_fs_dev.name[3] = (char)('0' + (index > 9 ? 9 : index));
    g_fs_dev.name[4] = 0;
    g_fs_dev.sectors = info->sectors;
    g_fs_dev.sector_size = 512u;
    g_fs_dev.present = 1;
    g_fs_dev.index = index;
    return &g_fs_dev;
}
int ocire_fs_find_device(const char *name) {
    /* The drivers hand us the device string from the mount call: "ata0",
     * "ata1", ...  Parse the trailing digits - returning a constant 0 here
     * would silently mount disk 0 no matter which disk the operator asked
     * about, which is exactly the kind of quiet wrong answer a recovery tool
     * must never give. */
    usize n, i = 0;
    int idx = 0, seen = 0;
    if (!name || !name[0]) return -1;
    if (name[0] >= '0' && name[0] <= '9') {
        while (name[i] >= '0' && name[i] <= '9') {
            idx = idx * 10 + (name[i] - '0'); i++; seen = 1;
        }
        return seen ? idx : -1;
    }
    n = oc_fs_strlen(name);
    while (n > 0 && name[n - 1] >= '0' && name[n - 1] <= '9') n--;
    for (i = n; name[i]; i++) { idx = idx * 10 + (name[i] - '0'); seen = 1; }
    return seen ? idx : 0;      /* "ata" with no digit = the first disk */
}
driver_block_device_t *driver_block_get_device(int index) {
    return ocire_fs_get_device(index);
}
int driver_block_find_device(const char *name) { return ocire_fs_find_device(name); }
int driver_block_num_devices(void) { return 1; }
int driver_block_read_sectors_raw(int dev, u64 lba, u32 count, void *buf) {
    return ocire_ata_read(dev, lba, count, buf) == 0 ? 0 : -1;
}
int driver_block_write_sectors_raw(int dev, u64 lba, u32 count, const void *buf) {
    return ocire_ata_write(dev, lba, count, buf) == 0 ? 0 : -1;
}

/* ---- the three VFS entry points the drivers reference ---- */
fs_vfs_node_t *fs_vfs_alloc_node(const char *name, int type,
                                 fs_vfs_fs_type_t *fs_type) {
    fs_vfs_node_t *n = (fs_vfs_node_t *)ocire_fs_alloc((u32)sizeof(*n));
    if (!n) return (fs_vfs_node_t *)0;
    oc_fs_memset(n, 0, (usize)sizeof(*n));
    if (name) oc_fs_strncpy(n->name, name, VFS_NAME_LEN - 1);
    n->type = type;
    n->fs_type = fs_type;
    return n;
}
int fs_vfs_register_fs(const char *name, fs_vfs_fs_ops_t *fs_ops,
                       fs_vfs_file_ops_t *file_ops, fs_vfs_dir_ops_t *dir_ops) {
    /* The drivers keep their ops in file-scope statics; because they are
     * #included into this translation unit those statics are directly
     * reachable below, so registration has nothing to do here. */
    (void)name; (void)fs_ops; (void)file_ops; (void)dir_ops;
    return 0;
}
int fs_vfs_set_fs_case_insensitive(const char *n, int flag) {
    (void)n; (void)flag; return 0;
}
void fs_vfs_attach_child(fs_vfs_node_t *p, fs_vfs_node_t *c) {
    if (!p || !c) return;
    c->parent = p;
    c->next_sibling = p->first_child;
    p->first_child = c;
}

/* ---- the drivers, compiled in verbatim ---- */
/* the init entry points are declared by the headers the drivers include */
void fs_exfat_init(void);
void fs_ext4_init(void);

#include "../../ocos/services/fs/src/svc_fs_exfat.c"
#include "../../ocos/services/fs/src/svc_fs_ext4w.c"
#include "../../ocos/services/fs/src/svc_fs_ext4.c"

/* ==================================================================
 * Public API used by the OCIRE shell
 * ================================================================== */

/* Registration happens once, lazily: the drivers keep their ops in statics
 * and only publish them through fs_vfs_register_fs(). */
static int g_fs_ext_inited;

static void ocire_fs_ext_init(void) {
    if (g_fs_ext_inited) return;
    g_fs_ext_inited = 1;
    fs_exfat_init();
    fs_ext4_init();
}

static fs_vfs_node_t *g_ext_roots[2];      /* [0]=ext4, [1]=exfat */

int ocire_ext4_mount(int ata_idx) {
    ocire_fs_ext_init();
    ocire_fs_arena_reset();
    char devname[8];
    int k = 0;
    if (!g_ext4_fs_ops.mount) return -1;
    ocire_fs_get_device(ata_idx);          /* refresh g_fs_dev */
    devname[k++] = 'a'; devname[k++] = 't'; devname[k++] = 'a';
    devname[k++] = (char)('0' + (ata_idx % 10));
    devname[k] = 0;
    g_ext_roots[0] = g_ext4_fs_ops.mount(devname);
    return g_ext_roots[0] ? 0 : -1;
}

int ocire_exfat_mount(int ata_idx) {
    ocire_fs_ext_init();
    ocire_fs_arena_reset();
    char devname[8];
    int k = 0;
    if (!g_exfat_fs_ops.mount) return -1;
    ocire_fs_get_device(ata_idx);
    devname[k++] = 'a'; devname[k++] = 't'; devname[k++] = 'a';
    devname[k++] = (char)('0' + (ata_idx % 10));
    devname[k] = 0;
    g_ext_roots[1] = g_exfat_fs_ops.mount(devname);
    return g_ext_roots[1] ? 0 : -1;
}

/* 0 = ext4, 1 = exfat */
fs_vfs_node_t *ocire_fs_root(int which) { return g_ext_roots[which & 1]; }

fs_vfs_dir_ops_t *ocire_fs_dir_ops(int which) {
    return (which == 0) ? &g_ext4_dir_ops : &g_exfat_dir_ops;
}
fs_vfs_file_ops_t *ocire_fs_file_ops(int which) {
    return (which == 0) ? &g_ext4_file_ops : &g_exfat_file_ops;
}

/* ==================================================================
 * Recovery shell command: ext4check / exfatcheck                 */
void ocire_cmd_fscheck(int ata_idx, int which) {
    fs_vfs_node_t *root;
    fs_vfs_dir_ops_t *dops;
    fs_vfs_file_ops_t *fops;
    const char *fsname = which == 0 ? "ext4" : "exfat";
    int rc, i;

    ocire_putdec("disk index: ", (u64)ata_idx);
    ocire_puts("mounting ");
    ocire_puts(fsname);
    ocire_puts(" volume\n");

    rc = (which == 0) ? ocire_ext4_mount(ata_idx) : ocire_exfat_mount(ata_idx);
    if (rc != 0) {
        ocire_puts(fsname);
        ocire_puts(": mount FAILED (no such volume, or unsupported)\n");
        return;
    }
    root = ocire_fs_root(which);
    dops = ocire_fs_dir_ops(which);
    fops = ocire_fs_file_ops(which);
    ocire_puts(fsname);
    ocire_puts(": mounted as the root directory\n");

    /* --- read/write proof ------------------------------------------------
     * The point of this command is the CONTRACT: the recovery kernel must be
     * able to read AND write these volumes, not merely recognise them. */
    if (dops && dops->readdir) {
        fs_vfs_dirent_t de;
        int shown = 0;
        ocire_puts("root directory:\n");
        for (i = 0; i < 8; i++) {
            oc_fs_memset(&de, 0, (usize)sizeof(de));
            if (dops->readdir(root, i, &de) != 0) break;
            ocire_puts("  ");
            ocire_puts(de.name);
            if (de.type == VFS_TYPE_DIR) ocire_puts("/");
            ocire_puts("\n");
            shown++;
        }
        if (!shown) ocire_puts("  (empty)\n");
    }

    if (dops && fops && dops->create && dops->lookup && fops->open &&
        fops->write && fops->read) {
        const char *fname = "OCIRE_FS_T.TXT";
        const char *payload = "ocire-wrote-this";
        int n = (int)oc_fs_strlen(payload);
        char back[32];
        fs_vfs_node_t *f = dops->lookup(root, fname);

        if (!f) {
            int crc = dops->create(root, fname);
            if (crc != 0) {
                ocire_puts("  create failed, rc: ");
                ocire_putdec("", (u64)(u32)(-crc));
                ocire_puts("\n");
            }
            /* The drivers cache directory state inside the mount context, so
             * a lookup issued in the same session as the create can miss the
             * entry that was just written.  Remounting re-reads the volume
             * from the medium, which is also the stronger test: it proves the
             * entry really reached the disk. */
            (void)(which == 0 ? ocire_ext4_mount(ata_idx)
                              : ocire_exfat_mount(ata_idx));
            root = ocire_fs_root(which);
            dops = ocire_fs_dir_ops(which);
            fops = ocire_fs_file_ops(which);
            f = dops->lookup(root, fname);
            if (!f) {
                ocire_puts("  created, but the entry is not visible after a "
                           "remount\n");
                ocire_puts("VERDICT: write path FAILED\n");
                return;
            }
            ocire_puts("  created and survived a remount\n");
        } else {
            ocire_puts("  file already present from an earlier session\n");
        }

        if (fops->open(f, VFS_O_WRONLY) != 0) {
            ocire_puts("  open for write failed\n");
            ocire_puts("VERDICT: write path FAILED\n");
            return;
        }
        {
            int w = fops->write(f, 0, payload, n);
            if (fops->close) fops->close(f);
            ocire_putdec("  wrote bytes: ", (u64)(w < 0 ? 0 : w));
            if (w != n) {
                ocire_puts("VERDICT: write path FAILED\n");
                return;
            }
        }
        oc_fs_memset(back, 0, sizeof(back));
        if (fops->open(f, VFS_O_RDONLY) != 0) {
            ocire_puts("  reopen for read failed\n");
            ocire_puts("VERDICT: read-back FAILED\n");
            return;
        }
        {
            int r = fops->read(f, 0, back, n);
            if (fops->close) fops->close(f);
            if (r <= 0) {
                ocire_puts("VERDICT: read-back FAILED\n");
                return;
            }
            back[r < (int)sizeof(back) - 1 ? r : (int)sizeof(back) - 1] = 0;
        }
        ocire_puts("  read back: ");
        ocire_puts(back);
        ocire_puts("\n");
        ocire_puts(oc_fs_strcmp(back, payload) == 0
                   ? "VERDICT: read/write OK\n"
                   : "VERDICT: DATA MISMATCH\n");
        return;
    }
    ocire_puts("VERDICT: mount + read OK, write not exercised\n");
}
