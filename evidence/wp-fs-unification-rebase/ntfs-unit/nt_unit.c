/* Userspace harness for the shared NTFS core: the SAME source that OCSE,
 * OCOS and OCIRE compile, driven against a RAM disk.  Creates as many files
 * in one directory as the installer needs (302) so B+ tree growth is
 * exercised for real, and prints the exact failure point. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "oc_fs_ntfs.h"
/* the core is included, not linked, so the test can inspect the volume's
 * internal state instead of guessing from the public API */
#include "oc_fs_ntfs_core.c"

#define DISK_BYTES (256u*1024u*1024u)
static unsigned char *g_disk;
static unsigned long g_sectors;

static int rd(void *ctx, uint64_t off, void *buf, uint32_t len) {
    (void)ctx;
    if (off + len > (uint64_t)g_sectors*512u) return -1;
    memcpy(buf, g_disk + off, len);
    return 0;
}
static int wr(void *ctx, uint64_t off, const void *buf, uint32_t len) {
    (void)ctx;
    if (off + len > (uint64_t)g_sectors*512u) return -1;
    memcpy(g_disk + off, buf, len);
    return 0;
}
static void *al(void *ctx, uint32_t n) { (void)ctx; return malloc(n); }
static void  fr(void *ctx, void *p) { (void)ctx; free(p); }

int main(int argc, char **argv) {
    int want = argc > 1 ? atoi(argv[1]) : 302;
    oc_ntfs_env_t env;
    oc_ntfs_vol_t *vol = 0;
    oc_ntfs_mkfs_params_t mp;
    int rc, ok = 0;
    FILE *f;

    g_sectors = DISK_BYTES / 512u;
    g_disk = calloc(g_sectors, 512);
    if (!g_disk) { printf("alloc failed\n"); return 1; }

    memset(&env, 0, sizeof env);
    env.read = rd; env.write = wr; env.alloc = al; env.free = fr;

    /* 1. format the RAM disk with our own mkfs */
    memset(&mp, 0, sizeof mp);
    mp.bytes_per_sector = 512;
    mp.sectors_per_cluster = 8;      /* 4 KiB clusters */
    mp.total_sectors = g_sectors;
    mp.volume_serial = 0;
    mp.volume_label = "NTFSTEST";
    rc = oc_ntfs_mkfs(&env, &mp);
    if (rc != OC_NTFS_OK) { printf("MKFS FAILED rc=%d\n", rc); return 1; }
    printf("mkfs ok (%lu sectors)\n", g_sectors);

    /* 2. mount it */
    rc = oc_ntfs_mount(&env, 1, &vol);
    if (rc != OC_NTFS_OK) { printf("MOUNT FAILED rc=%d\n", rc); return 1; }
    printf("mounted\n");
    {
        oc_ntfs_stats_t st;
        oc_ntfs_get_stats(vol, &st);
        printf("stats: clusters_allocated=%llu clusters_freed=%llu\n",
               (unsigned long long)st.clusters_allocated,
               (unsigned long long)st.clusters_freed);
        {
            long z = 0, o = 0;
            for (oc_ntfs_u64 i = 0; i < vol->cluster_bitmap_bytes * 8u; i++) {
                if (oc_ntfs_bit_get(vol->cluster_bitmap, i)) o++; else z++;
            }
            printf("in-memory bitmap: used=%ld free=%ld\n", o, z);
        }
        printf("index_record_size=%u cluster_size=%u\n",
               vol->index_record_size, vol->cluster_size);
        printf("internals: read_only=%d bitmap=%p bitmap_bytes=%llu total_clusters=%llu\n",
               vol->read_only, (void*)vol->cluster_bitmap,
               (unsigned long long)vol->cluster_bitmap_bytes,
               (unsigned long long)vol->total_clusters);
        /* read $Bitmap and count free bits: the allocator refuses at -28
         * when it cannot find one, so this shows whether the on-disk map is
         * sane or mkfs over-reserved it. */
        {
            unsigned char bm[65536];
            oc_ntfs_s64 got = oc_ntfs_read_file(vol, "/$Bitmap", 0, bm, (oc_ntfs_u32)sizeof bm);
            if (got > 0) {
                long zeros = 0, ones = 0;
                for (long i = 0; i < got * 8; i++) {
                    if (bm[i >> 3] & (1u << (i & 7))) ones++; else zeros++;
                }
                printf("\$Bitmap: %ld bytes, used=%ld free=%ld\n", got, ones, zeros);
            } else printf("\$Bitmap read rc=%ld\n", got);
        }
    }

    /* 3. create `want` files in /l1apps */
    rc = oc_ntfs_mkdir(vol, "/l1apps");
    if (rc != OC_NTFS_OK) { printf("MKDIR FAILED rc=%d\n", rc); oc_ntfs_umount(vol); return 1; }

    for (int i = 0; i < want; i++) {
        char path[96];
        snprintf(path, sizeof path, "/l1apps/prog_%03d_test.elf", i);
        rc = oc_ntfs_create_file(vol, path);
        if (rc != OC_NTFS_OK) {
            printf("CREATE FAILED at #%d (%s) rc=%d\n", i, path, rc);
            break;
        }
        ok++;
    }
    printf("created %d/%d\n", ok, want);

    /* 4. read the directory back and count what is actually visible */
    {
        int listed = 0;
        oc_ntfs_dirent_t de;
        uint32_t idx = 0;
        while (oc_ntfs_readdir(vol, "/l1apps", idx, &de) == OC_NTFS_OK) {
            listed++; idx++;
            if (listed > want + 8) break;
        }
        printf("readdir lists %d entries\n", listed);
        if (listed != ok) ok = -1;
    }
    oc_ntfs_umount(vol);

    f = fopen("/tmp/ntfstest/nt-out.img", "wb");
    if (f) { fwrite(g_disk, 512, g_sectors, f); fclose(f); }

    printf("RESULT: %s\n", (ok == want) ? "ALL PASS" : "FAIL");
    return (ok == want) ? 0 : 1;
}
