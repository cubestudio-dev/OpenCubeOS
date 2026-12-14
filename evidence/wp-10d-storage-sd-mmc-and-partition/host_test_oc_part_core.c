/* Host test harness for include/oc_part_core.c - NOT shipped code.
 * Reads a real image file through the oc_part_env_t contract and prints
 * what the shared parser decoded, so the decode can be diffed against
 * parted/fdisk output for the same image. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oc_part_core.c"

static FILE *g_f;

static int t_read(void *ctx, oc_part_u64 off, void *buf, oc_part_u32 len)
{
    (void)ctx;
    if (fseek(g_f, (long)off, SEEK_SET) != 0) return -1;
    if (fread(buf, 1, len, g_f) != len) return -1;
    return 0;
}
static int t_write(void *ctx, oc_part_u64 off, const void *buf, oc_part_u32 len)
{
    (void)ctx;
    if (fseek(g_f, (long)off, SEEK_SET) != 0) return -1;
    if (fwrite(buf, 1, len, g_f) != len) return -1;
    return 0;
}

int main(int argc, char **argv)
{
    oc_part_env_t env;
    oc_part_table_t t;
    unsigned long long cap;
    int rc;

    if (argc < 2) { fprintf(stderr, "usage: %s <img> [capacity_sectors]\n", argv[0]); return 2; }
    g_f = fopen(argv[1], "rb");
    if (!g_f) { perror("open"); return 2; }

    if (argc >= 3) cap = strtoull(argv[2], 0, 0);
    else {
        if (fseek(g_f, 0, SEEK_END) != 0) { perror("seek"); return 2; }
        cap = (unsigned long long)ftell(g_f) / 512ull;
        rewind(g_f);
    }

    memset(&env, 0, sizeof env);
    env.read = t_read;
    env.write = t_write;
    env.base_offset = 0;
    env.sector_size = 512;

    printf("== %s  cap=%llu sectors (%llu MiB)\n", argv[1], cap, cap / 2048ull);

    /* CRC32 known-answer check first: the GPT fields are only meaningful
     * if this matches the IEEE 802.3 vector. */
    printf("crc32(\"123456789\") = 0x%08X  (expect 0xCBF43926) %s\n",
           oc_part_crc32("123456789", 9),
           oc_part_crc32("123456789", 9) == 0xCBF43926u ? "OK" : "FAIL");

    rc = oc_part_scan(&env, cap, &t);
    printf("oc_part_scan -> rc=%d kind=%u count=%u truncated=%u backup=%u\n",
           rc, t.kind, t.count, t.truncated, t.from_backup);
    for (oc_part_u32 i = 0; i < t.count; i++) {
        oc_part_entry_t *e = &t.entries[i];
        printf("  [%u] idx=%u start=%llu secs=%llu type=0x%02X flags=0x%02X name='%s'",
               i, e->index, (unsigned long long)e->start_lba,
               (unsigned long long)e->num_sectors, e->mbr_type, e->flags, e->name);
        int nz = 0;
        for (int k = 0; k < 16; k++) if (e->gpt_type[k]) { nz = 1; break; }
        if (nz) {
            printf(" guid=");
            for (int k = 0; k < 16; k++) printf("%02x", e->gpt_type[k]);
        }
        printf("\n");
    }

    rc = oc_part_scan_mbr(&env, cap, &t);
    printf("oc_part_scan_mbr -> rc=%d kind=%u count=%u\n", rc, t.kind, t.count);
    rc = oc_part_scan_gpt(&env, cap, &t);
    printf("oc_part_scan_gpt -> rc=%d kind=%u count=%u backup=%u\n",
           rc, t.kind, t.count, t.from_backup);

    fclose(g_f);
    return 0;
}
