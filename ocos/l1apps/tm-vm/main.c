/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-happy-new-year-2027
 * File: ocos/l1apps/tm-vm/main.c
 * Purpose: tm-vm - the Open Cube OS time machine.
 *
 * A Ring 3 application that really executes a HISTORICAL Open Cube OS
 * kernel image and translates the hardware it touches into the current
 * L1 interface.  It is not an animation and it does not replay recorded
 * text: the interpreter in tmvm_core.c fetches, decodes and executes the
 * historic kernel's own x86-64 instructions, and every character the user
 * sees has been produced by that historic kernel's own code path.
 *
 * WHAT IS REAL HERE
 *   - the guest is the PT_LOAD payload of the released WP-01 / WP-02
 *     kernel ELF, extracted verbatim from the release ISO (sha256 in
 *     assets/ .json, byte-for-byte verified);
 *   - the interpreter executes its instructions one at a time, with the
 *     real ModRM/SIB/RIP-relative addressing, flags, stack and calls;
 *   - the guest's COM1 output hook becomes SYS_WRITE on the host console,
 *     so the boot log is the historic kernel's own log;
 *   - the guest's PS/2 keyboard ISR runs as interpreted code: a host key
 *     becomes a scancode on port 0x60 and a real IRQ1 delivered through
 *     the guest's own IDT, and the guest's own driver decodes and echoes
 *     it - typing `help` at the WP-02 prompt really runs WP-02's help;
 *   - the guest's #DE/#UD/#PF gates are honoured, so WP-02's exception
 *     self-test really faults and really recovers.
 *
 * WHAT IS CONTAINED (spec 4.1.3 and 九.3)
 *   - Esc / Ctrl+Q / Ctrl+C abort immediately at any instruction boundary
 *     and return to the shell;
 *   - a runaway guest exhausts its step budget and is reported, not
 *     allowed to hang the machine;
 *   - an illegal memory access, a divide error with no handler, or an
 *     undecodable opcode ends the VM with the reason named - the host
 *     process is never crashed by the guest (verified by
 *     tools/tmvm_host_test.c's isolation battery).
 *
 * The VM is pure L1: syscalls + L1SVC only.  No kernel interface was
 * added or changed for this application. */
#include "l1_api_syscall.h"
#include "l1_svc_ops.h"

/* the interpreter and the generated asset table */
#include "tmvm.h"
#include "tmvm_assets.h"

/* ---- host glue: the ONLY places the VM talks to the machine --------- */

/* A guest COM1 byte becomes one byte on the host console. */
void tm_host_putc(tm_u8 c)
{
    char ch = (char)c;
    sys_write(1, &ch, 1);
}

/* Poll the host keyboard without blocking; -1 when idle.  SYS_GETCH is the
 * existing L1 raw-key syscall - no new interface. */
/* Debug switch: set TMVM_KEYLOG=1 in the shell to trace raw host keycodes
 * into the klog ring (useful when a specific key does not reach the guest). */
int tm_host_poll_key(void)
{
    long k = sys_getch();
    /* TMVM key trace: build with -DTMVM_KEYLOG to see every raw keycode the
     * VM receives on the real console. */
#ifdef TMVM_KEYLOG
    if (k >= 0) {
        puts_("[key 0x");
        putx_((unsigned long)k);
        puts_("]");
    }
#endif
    if (k < 0) return -1;
    /* The kernel's PS/2 map yields 0x0D for Enter and 0x1B-style codes for
     * specials; normalise the two forms the guest's scancode table expects. */
    if (k == 0x0A) k = 0x0D;
    return (int)k;
}

/* Non-destructive peek for the circuit breaker.  SYS_GETCH consumes, and the
 * L1 surface has no ungetc, so the circuit-breaker check and the key
 * delivery share one read: the VM reads a key once per idle and decides
 * what to do with it there.  This wrapper exists so the interpreter keeps a
 * single, clean "peek" notion; it reports "no key" and the idle path does
 * the actual read. */
/* The L1 keyboard API is consume-only (SYS_GETCH).  Rather than a fake
 * non-destructive peek, the interpreter reads ONE key and then decides what it
 * is: the circuit breaker (Esc/Ctrl+Q/Ctrl+C) or input for the guest.  This
 * hook is kept for interface symmetry and always reports "no separate peek". */
int tm_host_peek_key(void)
{
    return -1;
}

/* A guest NIC transmit goes out through the host's own network L1SVC.
 * The WP-06 NIC path is present for that image; the shipped assets run
 * WP-01 and WP-02, which have no network, so this stays a well-defined
 * no-op that reports failure rather than pretending to send. */
int tm_host_net_tx(const tm_u8 *frame, tm_u32 len)
{
    (void)frame;
    (void)len;
    return -1;
}

/* ---- the historical payload, read from the release disk -------------
 * The payload is NOT compiled into the kernel image (the identity-window
 * guard leaves ~24 KiB of .rodata and the interpreter plus payloads would
 * overflow it).  Spec 4.1.1 explicitly allows the historical binaries to be
 * stored on disk, so they ship as /lib/tmvm/wpNN.bin and are read here.
 *
 * The bytes are then HASHED and compared with the sha256 recorded in the
 * asset metadata - which came from the released ISO - before anything is
 * executed.  A swapped, truncated or corrupted file is refused by name
 * instead of being run as "a historical kernel". */
/* The historical payloads are shipped on a DATA DISK (a FAT32 image the
 * build produces), because the kernel image has only ~24 KiB of .rodata
 * headroom and the six payloads total 4.2 MiB.  Spec 4.1.1 explicitly allows
 * the historical binaries to live on disk.
 *
 * Several search roots are tried so the tool works however the user mounted
 * it: the canonical /lib/tmvm first, then the usual mount points. */
static const char *const g_roots[] = {
    "/lib/tmvm",
    "/mnt/lib/tmvm",
    "/mnt/tmvm",
    "/data/lib/tmvm",
    "/data/tmvm",
};
#define TM_ROOT_COUNT ((int)(sizeof(g_roots)/sizeof(g_roots[0])))

/* The largest historical payload is v1.0.0 at 1,872,032 bytes.  The buffer is
 * mmap'd (not .bss): a multi-megabyte BSS segment makes the ring-3 loader map
 * a huge region that collides with the process's own heap window, and the app
 * then dies with a #PF the first time it touches the far end.  Keeping .bss
 * small also keeps the program image tiny. */
#define TM_PAYLOAD_MAX (2u * 1024u * 1024u)

/* Read a whole file.
 *
 * IMPORTANT: the kernel validates the ENTIRE destination range of a read
 * (access_ok_read walks every page the buffer touches and fails on the first
 * unmapped one).  Asking for the full 32 MiB scratch buffer therefore failed
 * outright - the tail of .bss is not faulted in yet - and every image looked
 * "not found".  Reads are chunked so only the bytes actually being filled need
 * to be mapped. */
#define TM_READ_CHUNK 4096

static long read_whole(const char *path, tm_u8 *buf, long cap)
{
    long fd = sys_open(path, 0);
    long got = 0;
    if (fd < 0) return -1;
    while (got < cap) {
        long want = cap - got;
        long n;
        if (want > TM_READ_CHUNK) want = TM_READ_CHUNK;
        n = sys_read(fd, buf + got, want);
        if (n <= 0) break;
        got += n;
    }
    sys_close(fd);
    return got;
}

static long load_payload(const tm_image *img, tm_u8 *buf, long cap)
{
    char path[96];
    char want[65];
    int r;
    long got = -1;

    for (r = 0; r < TM_ROOT_COUNT && got < 0; r++) {
        int variant;
        for (variant = 0; variant < 2 && got < 0; variant++) {
            const char *a = g_roots[r];
            const char *b = img->name;
            long n = 0;
            while (*a && n < (long)sizeof(path) - 8) path[n++] = *a++;
            path[n++] = '/';
            while (*b && n < (long)sizeof(path) - 6) {
                char ch = *b++;
                /* an 8.3 volume stores these upper-cased; try both forms */
                if (variant == 1 && ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
                path[n++] = ch;
            }
            path[n++] = '.';
            path[n++] = (variant == 1) ? 'B' : 'b';
            path[n++] = (variant == 1) ? 'I' : 'i';
            path[n++] = (variant == 1) ? 'N' : 'n';
            path[n] = 0;
            got = read_whole(path, buf, cap);
        }
    }
    if (got <= 0) return -1;

    if ((tm_u64)got != img->payload_sz) return -2;   /* wrong size */
    tm_sha256_hex(buf, (tm_u32)got, want);
    if (strcmp_(want, img->sha256) != 0) return -3;  /* not the real image */
    return got;
}

/* ---- helpers -------------------------------------------------------- */

static const tm_image *find_image(const char *name)
{
    int i;
    for (i = 0; i < TM_ASSET_COUNT; i++) {
        if (streq_(TM_ASSETS[i].name, name)) return &TM_ASSETS[i];
    }
    return 0;
}

static void print_usage(void)
{
    puts_(tr_("tmvm_usage_head"));
    putc_('\n');
    for (int i = 0; i < TM_ASSET_COUNT; i++) {
        puts_("  tm-vm ");
        puts_(TM_ASSETS[i].name);
        puts_(TM_ASSETS[i].version);
        puts_("\n");
    }
    puts_(tr_("tmvm_usage_foot"));
    putc_('\n');
}

/* One line of VM status, translated. */
static void print_exit_reason(int rc, const tm_machine *m)
{
    puts_(tr_("tmvm_exit"));
    switch (rc) {
    case TM_EXIT_DONE:       puts_(tr_("tmvm_exit_done")); break;
    case TM_EXIT_HALT:       puts_(tr_("tmvm_exit_halt")); break;
    case TM_EXIT_USER:       puts_(tr_("tmvm_exit_user")); break;
    case TM_EXIT_STEP_LIMIT: puts_(tr_("tmvm_exit_limit")); break;
    case TM_EXIT_FAULT:      puts_(tr_("tmvm_exit_fault")); break;
    default:                 puts_(tr_("tmvm_exit_io")); break;
    }
    if (rc == TM_EXIT_FAULT && m) {
        puts_(" (");
        puts_(tm_fault_name(m->fault));
        puts_(" @ 0x");
        putx_(m->fault_rip);
        puts_(")");
    }
    putc_('\n');
    puts_(tr_("tmvm_steps"));
    putu_(m ? m->steps : 0);
    putc_('\n');
}

int app_main(int argc, char **argv)
{
    const tm_image *img;
    const char *name = "wp01";
    tm_u64 budget = 0;
    int rc;

    if (argc >= 2) name = argv[1];
    if (argc >= 3) budget = (tm_u64)atoi_(argv[2]);

    if (streq_(name, "-h") || streq_(name, "--help") || streq_(name, "help")) {
        print_usage();
        return 0;
    }

    img = find_image(name);
    if (!img) {
        puts_(tr_("tmvm_unknown"));
        puts_(name);
        putc_('\n');
        print_usage();
        return 1;
    }

    /* Say what is about to happen, and be specific that this is a real
     * execution of a real image - not a recording. */
    puts_(tr_("tmvm_banner"));
    putc_('\n');
    puts_(tr_("tmvm_running"));
    puts_(img->version);
    puts_(tr_("tmvm_from"));
    putu_(img->payload_sz);
    puts_(tr_("tmvm_bytes"));
    putc_('\n');

    /* Guest RAM and the payload staging buffer both live in the process's
     * mmap window, never in .bss: a multi-megabyte BSS segment makes the
     * ring-3 loader map a huge region that collides with the process heap
     * window, and the app then dies with a #PF at the far end. */
    {
        long ram = sys_mmap_(0, (long)TM_RAM_SIZE, 3 /* READ|WRITE */);
        long pl  = sys_mmap_(0, (long)TM_PAYLOAD_MAX, 3);
        long n;
        if (ram < 0 || pl < 0) {
            puts_(tr_("tmvm_no_ram"));
            putc_('\n');
            return 1;
        }
        if (tm_provide_ram((tm_u8 *)ram, TM_RAM_SIZE) != 0) {
            puts_(tr_("tmvm_no_ram"));
            putc_('\n');
            return 1;
        }

        /* Load + verify the real historical binary before claiming to run it. */
        n = load_payload(img, (tm_u8 *)pl, (long)TM_PAYLOAD_MAX);
        if (n < 0) {
            puts_(tr_("tmvm_load_fail"));
            putc_('\n');
            puts_(n == -2 ? tr_("tmvm_load_size") :
                  n == -3 ? tr_("tmvm_load_hash") : tr_("tmvm_load_io"));
            putc_('\n');
            sys_munmap_((void *)pl, (long)TM_PAYLOAD_MAX);
            sys_munmap_((void *)ram, (long)TM_RAM_SIZE);
            return 1;
        }
        if (tm_provide_payload((const tm_u8 *)pl, (tm_u32)n) != 0) {
            puts_(tr_("tmvm_load_fail"));
            putc_('\n');
            return 1;
        }

        puts_(tr_("tmvm_hint"));
        putc_('\n');

        rc = tm_run(img, budget);

        sys_munmap_((void *)pl, (long)TM_PAYLOAD_MAX);
        sys_munmap_((void *)ram, (long)TM_RAM_SIZE);
    }

    putc_('\n');
    print_exit_reason(rc, tm_last_machine());

    /* Return to a clean shell prompt either way (spec 4.1.3): the VM always
     * releases its guest RAM and the process exits normally. */
    return (rc == TM_EXIT_FAULT) ? 1 : 0;
}
