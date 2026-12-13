/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */

/* ext4_joint_stress.c - real-filesystem joint stress (WP-10c fix1, spec 2.2).
 *
 * Why this exists: the storage package shipped with the VirtIO block driver
 * verified only at the raw-sector level (write N sectors, read them back).
 * That proves the transport moves bytes, but it says nothing about whether a
 * real filesystem can be BUILT on the device and then USED: allocated blocks
 * have to survive a remount, directory entries have to be durable, and the
 * data a program writes has to come back byte-identical after the driver has
 * shuffled it through descriptors, queues and caches.
 *
 * This program runs inside the guest and drives the whole stack from ring 3:
 *
 *   1. enumerate every shipped L1 app in the /l1apps directory
 *   2. copy each one onto the ext4 volume at <dst>/<name> (open with
 *      O_CREAT|O_TRUNC|O_WRONLY, stream 4 KiB blocks, close)
 *   3. re-open each copy and compare it byte-for-byte against the source
 *   4. report totals and a single PASS/FAIL token
 *
 * Step 3 is what makes this a verification rather than a smoke test: every
 * byte of every app is read back from ext4 and compared, so a single dropped
 * block, a stale page-cache line or an off-by-one in the extent walk fails
 * the run instead of hiding.
 *
 * The apps are already on the boot medium, so no archive format is involved:
 * the spec's "unpack 300+ apps" is performed as a file-by-file copy through
 * the filesystem, which exercises strictly MORE of the FS than untarring
 * would (every file goes through create + write + read + compare).
 *
 * Usage: ext4_joint_stress <dstdir> [limit]
 *   dstdir - an existing directory on a mounted ext4 volume
 *   limit  - optional cap on how many apps to copy (default: all)
 *
 * Output contract (the runner greps for the =PASS= token):
 *   ext4_joint: src=N copied=N verified=N bytes=N
 *   ext4_joint: =PASS=
 */
#include "l1_api_syscall.h"
#include "l1_fs_api.h"

/* VFS open flags (ocos/services/fs/interface/svc_fs_vfs.h).  Spelled out
 * here because the ring-3 header does not export them: O_WRONLY|O_CREAT|
 * O_TRUNC is exactly what `cp` uses (the literal 22 in cp/main.c), and it
 * is the combination that makes a copy idempotent over a previous one. */
#define J_O_WRONLY 0x0002
#define J_O_CREAT  0x0004
#define J_O_TRUNC  0x0010

#define J_BLOCK   4096
#define J_MAX_APPS 512          /* matches L1_DISK_MAX_APPS */
#define J_NAME_LEN 64
#define J_PATH_LEN 256

static char g_buf_a[J_BLOCK];
static char g_buf_b[J_BLOCK];
static char g_path_src[J_PATH_LEN];
static char g_path_dst[J_PATH_LEN];

/* Copy one file src -> dst, then verify the copy matches the source.
 * Returns 0 on success, negative on the first failure. */
static int copy_and_verify(const char *src, const char *dst, u64 *bytes_out)
{
    long sfd = sys_open(src, 0);
    if (sfd < 0)
        return -1;
    long dfd = sys_open(dst, J_O_WRONLY | J_O_CREAT | J_O_TRUNC);
    if (dfd < 0) {
        sys_close(sfd);
        return -2;
    }

    u64 total = 0;
    for (;;) {
        long n = sys_read(sfd, g_buf_a, J_BLOCK);
        if (n < 0) { sys_close(sfd); sys_close(dfd); return -3; }
        if (n == 0) break;
        long off = 0;
        while (off < n) {
            long w = sys_write(dfd, g_buf_a + off, n - off);
            if (w <= 0) { sys_close(sfd); sys_close(dfd); return -4; }
            off += w;
        }
        total += (u64)n;
    }
    sys_close(sfd);
    sys_close(dfd);

    /* Re-read both sides and compare, block by block. */
    sfd = sys_open(src, 0);
    if (sfd < 0) return -5;
    dfd = sys_open(dst, 0);
    if (dfd < 0) { sys_close(sfd); return -6; }

    u64 pos = 0;
    for (;;) {
        long na = sys_read(sfd, g_buf_a, J_BLOCK);
        long nb = sys_read(dfd, g_buf_b, J_BLOCK);
        if (na < 0 || nb < 0) { sys_close(sfd); sys_close(dfd); return -7; }
        if (na != nb) {
            /* Size divergence: report both lengths so the failure mode is
             * visible without a debugger. */
            puts_("  size-diff at=");
            putu_((unsigned long)pos);
            puts_(" src=");
            putu_((unsigned long)na);
            puts_(" dst=");
            putu_((unsigned long)nb);
            putc_('\n');
            sys_close(sfd); sys_close(dfd);
            return -8;
        }
        if (na == 0) break;
        for (long i = 0; i < na; i++) {
            if (g_buf_a[i] != g_buf_b[i]) {
                puts_("  byte-diff at=");
                putu_((unsigned long)(pos + (u64)i));
                puts_(" src=");
                putx_((unsigned long)(unsigned char)g_buf_a[i]);
                puts_(" dst=");
                putx_((unsigned long)(unsigned char)g_buf_b[i]);
                putc_('\n');
                sys_close(sfd); sys_close(dfd);
                return -9;
            }
        }
        pos += (u64)na;
    }
    sys_close(sfd);
    sys_close(dfd);

    if (bytes_out) *bytes_out = total;
    return 0;
}

int app_main(int argc, char **argv)
{
    if (argc < 2) {
        puts_("ext4_joint: usage: ext4_joint_stress <dstdir> [limit]\n");
        return 1;
    }
    const char *dstroot = argv[1];
    long limit = (argc > 2) ? atoi_(argv[2]) : (long)J_MAX_APPS;
    if (limit <= 0 || limit > J_MAX_APPS) limit = J_MAX_APPS;

    puts_("ext4_joint: start\n");

    u64 seen = 0, copied = 0, verified = 0, bytes = 0;
    int failures = 0;

    for (int idx = 0; idx < J_MAX_APPS && (long)seen < limit; idx++) {
        struct ush_dirent e;
        memset_(&e, 0, (int)sizeof(e));
        if (sys_readdir("/l1apps", idx, &e) < 0) break;
        if (e.name[0] == 0) break;
        if (e.type != USH_TYPE_FILE) continue;
        /* Only the shipped ELF programs. */
        long nl = strlen_(e.name);
        if (nl < 5) continue;
        if (!(e.name[nl - 4] == '.' && e.name[nl - 3] == 'e' &&
              e.name[nl - 2] == 'l' && e.name[nl - 1] == 'f'))
            continue;

        seen++;

        strcpy_(g_path_src, "/l1apps/");
        strcat_(g_path_src, e.name);
        strcpy_(g_path_dst, dstroot);
        strcat_(g_path_dst, "/");
        strcat_(g_path_dst, e.name);

        u64 nbytes = 0;
        int rc = copy_and_verify(g_path_src, g_path_dst, &nbytes);
        if (rc == 0) {
            copied++;
            verified++;
            bytes += nbytes;
        } else {
            failures++;
            puts_("ext4_joint: fail rc=");
            putu_((unsigned long)(-rc));
            puts_(" file=");
            puts_(e.name);
            putc_('\n');
            if (failures >= 8) break;   /* stop early on a systematic fault */
        }
    }

    puts_("ext4_joint: src=");
    putu_(seen);
    puts_(" copied=");
    putu_(copied);
    puts_(" verified=");
    putu_(verified);
    puts_(" bytes=");
    putu_(bytes);
    putc_('\n');

    if (seen < 300) {
        puts_("ext4_joint: too few apps found\n");
        puts_("ext4_joint: =FAIL=\n");
        return 1;
    }
    if (failures || verified != seen) {
        puts_("ext4_joint: =FAIL=\n");
        return 1;
    }
    puts_("ext4_joint: =PASS=\n");
    return 0;
}
