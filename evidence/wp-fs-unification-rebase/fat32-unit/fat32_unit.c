/* WP-fs-unification-rebase Supplement-2 requirement 2.2:
 * a PURE USERSPACE unit test of the real OCSE FAT32 driver.
 *
 * The driver file is #included verbatim (not copied), so every static
 * function under test is the shipping code. Only the kernel facilities it
 * calls are stubbed: block I/O against a RAM disk, kmalloc/kfree against
 * libc, the console against printf, and the VFS registry against no-ops.
 *
 * Build with -std=gnu11: types.h does "typedef u8 bool", which collides
 * with C23's bool keyword.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* kernel headers FIRST, so every stub below matches its real prototype */
#include "types.h"
#include "fs_vfs.h"
#include "driver_block_blk.h"
#include "driver_block_ata.h"
#include "screen_console.h"
#include "mem_heap.h"
#include "lib_string.h"

/* ---- kernel facility stubs ---- */
static unsigned char *g_disk;
static unsigned long  g_disk_sectors;

void screen_console_puts(const char *s) { fputs(s, stdout); }
void *kmalloc(usize n) { return malloc((size_t)n); }
void  kfree(void *p) { free(p); }
usize u64_to_str(u64 v, char *out) {
    int n = 0; char tmp[32];
    if (v == 0) { out[0] = '0'; out[1] = 0; return 1; }
    while (v) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    out[n] = 0; return (usize)n;
}

/* ---- VFS stubs (the driver only needs these to link) ---- */
int fs_vfs_register_fs(const char *name, fs_vfs_fs_ops_t *f,
                       fs_vfs_file_ops_t *fo, fs_vfs_dir_ops_t *d) {
    (void)name; (void)f; (void)fo; (void)d; return 0;
}
int fs_vfs_set_fs_case_insensitive(const char *n, int flag) {
    (void)n; (void)flag; return 0;
}
int fs_vfs_mount(const char *t, const char *mp, const char *dev) {
    (void)t; (void)mp; (void)dev; return 0;
}
int fs_vfs_open(const char *p, int flags) { (void)p; (void)flags; return -1; }
int fs_vfs_stat(const char *p, fs_vfs_stat_t *st) { (void)p; (void)st; return -1; }
fs_vfs_node_t *fs_vfs_alloc_node(const char *name, int type,
                                 fs_vfs_fs_type_t *fs_type) {
    fs_vfs_node_t *n = (fs_vfs_node_t *)calloc(1, sizeof(*n));
    if (!n) return NULL;
    if (name) strncpy(n->name, name, VFS_NAME_LEN - 1);
    n->type = type;
    n->fs_type = fs_type;
    return n;
}

#include "fs_fat32.c"

/* ---- RAM disk backend ---- */
int driver_block_find_device(const char *name) { (void)name; return 0; }
static driver_block_device_t g_dev;
driver_block_device_t *driver_block_get_device(int index) {
    (void)index; return &g_dev;
}
int driver_block_read_sectors_raw(int d, u64 lba, u32 count, void *buf) {
    (void)d;
    if ((lba + count) > g_disk_sectors) { printf("  [disk] read past end lba=%llu\n", (unsigned long long)lba); return -1; }
    memcpy(buf, g_disk + lba * 512, (size_t)count * 512);
    return 0;
}
int driver_block_write_sectors_raw(int d, u64 lba, u32 count, const void *buf) {
    (void)d;
    if ((lba + count) > g_disk_sectors) { printf("  [disk] write past end lba=%llu\n", (unsigned long long)lba); return -1; }
    memcpy(g_disk + lba * 512, buf, (size_t)count * 512);
    return 0;
}

/* ---- harness ---- */
static void make_disk(unsigned long sectors) {
    g_disk_sectors = sectors;
    g_disk = calloc(sectors, 512);
    memset(&g_dev, 0, sizeof g_dev);
    strcpy(g_dev.name, "test0");
    g_dev.sectors = sectors;
    g_dev.sector_size = 512;
    g_dev.present = 1;
}

int main(void) {
    printf("=== FAT32 LFN unit test (real driver, RAM disk) ===\n");
    make_disk(64u * 1024u * 1024u / 512u);

    /* The volume itself was made by the host's mkfs.vfat (a known-good
     * implementation), so this test isolates the DRIVER's directory logic
     * from any formatting behaviour. */
    {
        FILE *f = fopen("/tmp/fat32test/disk.img", "rb");
        if (!f) { printf("FAIL: no disk.img (run run.sh)\n"); return 1; }
        if (fread(g_disk, 512, g_disk_sectors, f) != g_disk_sectors) {
            printf("FAIL: short read of disk.img\n"); fclose(f); return 1;
        }
        fclose(f);
    }
    printf("loaded host-formatted FAT32 image\n");

    fs_vfs_node_t *root = fs_fat32_fs_mount("test0");
    if (!root) { printf("FAIL: mount\n"); return 1; }
    printf("mounted; root node %p\n", (void *)root);

    /* 50 long names, all sharing the ac97/ahci-style prefixes that broke
     * the real install: each needs LFN slots plus an 8.3 alias. */
    static const char *names[] = {
        "ab_partition_test.elf","abcfg.elf","abdisk.elf","ac97.elf",
        "ac97_test.elf","acpi.elf","acpidev.elf","acpipow.elf",
        "acpitest.elf","ahci.elf","ahci_status.elf","ahci_stress.elf",
        "ahci_test.elf","arp.elf","ata.elf","ata_dma_test.elf",
        "audio_rw_test.elf","awk.elf","base64.elf","battery.elf",
        "blkdev.elf","blockinfo.elf","bmp.elf","bootcfg.elf",
        "calc.elf","calibrate.elf","camera.elf","cat.elf",
        "cd.elf","chmod.elf","chown.elf","chvt.elf",
        "clear.elf","cmdtest.elf","config.elf","cp.elf",
        "cpufreq.elf","crc32.elf","crypto_test.elf","curl.elf",
        "date.elf","dd.elf","debug.elf","df.elf",
        "dhcp.elf","diff.elf","dmesg.elf","dns.elf",
        "dumppci.elf","echo.elf"
    };
    int n = (int)(sizeof(names)/sizeof(names[0]));
    int ok = 0;
    for (int i = 0; i < n; i++) {
        int rc = fs_fat32_create(root, names[i]);
        if (rc != 0) {
            printf("FAIL: create #%d '%s' rc=%d  (created %d before this)\n",
                   i, names[i], rc, ok);
            break;
        }
        ok++;
    }
    printf("\ncreated %d/%d long-named files\n", ok, n);

    /* verify each name is readable back through the driver's own lookup */
    int found = 0;
    {
        fs_fat32_inode_t *rn = (fs_fat32_inode_t *)root->private;
        for (int i = 0; i < ok; i++) {
            if (fs_fat32_find_entry(rn->ctx, rn->start_cluster, names[i],
                                    NULL, NULL, NULL) == 0) found++;
        }
    }
    printf("re-looked-up %d/%d by long name\n", found, ok);

    /* --- subdirectory coverage -------------------------------------
     * FAT spec v1.03 p24-25 requires every non-root directory to carry a
     * "." entry (pointing at itself) and a ".." entry (pointing at the
     * parent, 0 when the parent is the root).  Without them Linux and
     * fsck.fat call the directory corrupt, which is what made an installed
     * tree unreadable even though the files were on disk. */
    int sub_ok = 0;
    {
        int rc;
        rc = fs_fat32_mkdir(root, "l1apps");
        printf("mkdir l1apps -> %d\n", rc);
        if (rc == 0) {
            sub_ok++;
            fs_vfs_node_t *sub = fs_vfs_alloc_node("l1apps", 2, NULL);
            fs_fat32_inode_t *si;
            if (sub) {
                fs_fat32_find_entry(((fs_fat32_inode_t *)root->private)->ctx,
                                    ((fs_fat32_inode_t *)root->private)->start_cluster,
                                    "l1apps", NULL, NULL, NULL);
            }
            (void)si;
            /* create a few files inside by looking the dir up properly */
            {
                fs_fat32_ctx_t *ctx = ((fs_fat32_inode_t *)root->private)->ctx;
                u32 dc = 0, doff = 0;
                fs_fat32_dirent_t de;
                if (fs_fat32_find_entry(ctx,
                        ((fs_fat32_inode_t *)root->private)->start_cluster,
                        "l1apps", &dc, &doff, &de) == 0) {
                    u32 child = (u32)de.first_cluster_lo |
                                ((u32)de.first_cluster_hi << 16);
                    printf("l1apps cluster = %u\n", child);
                    for (int k = 0; k < 5; k++) {
                        char nm[64]; snprintf(nm, sizeof nm, "prog_%02d.elf", k);
                        if (fs_fat32_create_entry(ctx, child, nm, 0, 0, 0,
                                                  NULL, NULL) == 0) sub_ok++;
                    }
                }
            }
            (void)sub;
        }
        rc = fs_fat32_mkdir(root, "etc");
        if (rc == 0) sub_ok++;
        rc = fs_fat32_mkdir(root, "boot");
        if (rc == 0) sub_ok++;
    }
    printf("subdir work ok: %d (3 dirs + 5 files expected: 8)\n", sub_ok);

    /* flush the RAM disk so an independent implementation (Linux vfat) can
     * check the directory we produced - the strongest proof that the
     * on-disk layout is spec-compliant, not merely self-consistent. */
    {
        FILE *f = fopen("/tmp/fat32test/disk-out.img", "wb");
        if (f) { fwrite(g_disk, 512, g_disk_sectors, f); fclose(f); }
    }

    printf("\nRESULT: %s\n",
           (ok == n && found == ok && sub_ok == 8) ? "ALL PASS" : "FAIL");
    return (ok == n && found == ok && sub_ok == 8) ? 0 : 1;
}
