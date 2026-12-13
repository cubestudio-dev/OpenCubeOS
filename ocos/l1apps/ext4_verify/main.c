/* ext4_verify - compare two files block by block.
 *
 * Purpose: after copying a file onto a writable ext4 volume, report
 * exactly WHICH 4096-byte logical blocks differ and at what offset
 * inside the block, so a multi-block write defect can be pinned to a
 * block index instead of a single opaque "mismatch".
 *
 * Usage: ext4_verify <src> <dst>
 * Prints one line per differing block (first 8), then a summary line.
 * Exit status is 0 when the files are byte-identical.
 */
#include "l1_api_syscall.h"
#include "l1_fs_api.h"
#include "l1_i18n_api.h"

#define V_BLOCK 4096

static char g_a[V_BLOCK];
static char g_b[V_BLOCK];

int app_main(int argc, char **argv) {
    if (argc < 3) {
        puts_(tr_("usage"));
        putc_('\n');
        return 1;
    }
    long sfd = sys_open(argv[1], 0);
    if (sfd < 0) {
        puts_(tr_("open_src"));
        putc_('\n');
        return 1;
    }
    long dfd = sys_open(argv[2], 0);
    if (dfd < 0) {
        sys_close(sfd);
        puts_(tr_("open_dst"));
        putc_('\n');
        return 1;
    }

    unsigned long blocks = 0;
    unsigned long bad_blocks = 0;
    unsigned long shown = 0;
    unsigned long src_total = 0;
    unsigned long dst_total = 0;

    for (;;) {
        long na = sys_read(sfd, g_a, V_BLOCK);
        long nb = sys_read(dfd, g_b, V_BLOCK);
        if (na < 0 || nb < 0) break;
        if (na == 0 && nb == 0) break;
        src_total += (unsigned long)na;
        dst_total += (unsigned long)nb;
        if (na != nb) {
            puts_(tr_("len_diff"));
            puts_(" block=");
            putu_(blocks);
            puts_(" src=");
            putu_((unsigned long)na);
            puts_(" dst=");
            putu_((unsigned long)nb);
            putc_('\n');
            bad_blocks++;
            break;
        }
        long first = -1;
        for (long i = 0; i < na; i++) {
            if (g_a[i] != g_b[i]) { first = i; break; }
        }
        if (first >= 0) {
            bad_blocks++;
            if (shown < 8) {
                shown++;
                puts_(tr_("blk_diff"));
                puts_(" blk=");
                putu_(blocks);
                puts_(" off=");
                putu_((unsigned long)first);
                puts_(" src=");
                putx_((unsigned long)(unsigned char)g_a[first]);
                puts_(" dst=");
                putx_((unsigned long)(unsigned char)g_b[first]);
                putc_('\n');
            }
        }
        blocks++;
    }

    puts_(tr_("summary"));
    puts_(" blocks=");
    putu_(blocks);
    puts_(" bad=");
    putu_(bad_blocks);
    puts_(" src_bytes=");
    putu_(src_total);
    puts_(" dst_bytes=");
    putu_(dst_total);
    putc_('\n');

    sys_close(sfd);
    sys_close(dfd);
    if (bad_blocks == 0 && src_total == dst_total) {
        puts_(tr_("pass"));
        putc_('\n');
        return 0;
    }
    puts_(tr_("fail"));
    putc_('\n');
    return 1;
}
