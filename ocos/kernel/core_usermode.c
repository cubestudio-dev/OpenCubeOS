/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-04/WP-08a
 * File: kernel/core/core_usermode.c
 * Purpose: Userspace support - ring 3, syscalls, ELF loader, process table.
 */
#include "core_usermode.h"
#include "core_mm_pmm.h"
#include "core_mm_vmm.h"
#include "core_mm_heap.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "core_i18n_res.h"   /* P2A-L0-I18N: get_text(MSG_USER_*) loader errors */
#include "arch_idt.h"
#include "core_console_fb.h"
#include "arch_multiboot2.h"
#include "userprogs_data.h"
#include "solib_data.h"
#include "core_sched.h"
#include "core_lib_gzip.h"   /* 3.0.0-WP04 G11c: per-app program inflate */
#include "core_boot_state.h"   /* 3.0.0-WP07a: the L1_READY syscall gate */
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

/* ---- 3.0.0-WP04 G11c: gzip'd program cache -------------------------
 * Each registry entry (except the raw ush default) ships as its own
 * gzip stream; the first exec inflates it into a heap buffer that
 * stays for the kernel's lifetime.  Boot order guarantees the cache is
 * only ever touched post-heap: the l1 launcher spawns ush from the
 * RAW entry (no inflate), and every other program arrives through
 * core_userprog_lookup() from ring 3 (execve/job_create) - long after
 * the heap is up. */
static u8 *g_prog_cache[OC_USERPROGS_COUNT_LITERAL];
_Static_assert(OC_USERPROGS_COUNT_LITERAL > 0, "registry empty");

typedef struct {
    u8  *p;
    u64  cap;
    u64  len;
} prog_gz_sink_t;

static int prog_gz_sink(void *ctx, const u8 *data, int len) {
    prog_gz_sink_t *s = ctx;
    if (!s->p || len < 0 || s->len + (u64)len > s->cap) return -1;
    for (int i = 0; i < len; i++) s->p[s->len++] = data[i];
    return 0;
}

const u8 *core_userprog_inflate(u64 idx) {
    if (idx >= OC_USERPROGS_COUNT) return NULL;
    if (g_prog_cache[idx]) return g_prog_cache[idx];
    const struct oc_userprog_decl *d = &OC_USERPROGS[idx];
    if (d->raw) return d->raw;         /* raw entry (ush) */
    if (!d->gz || d->raw_size == 0) return NULL;
    u8 *buf = kmalloc(d->raw_size);
    lib_gzip_t *gz = kmalloc(sizeof(lib_gzip_t));
    if (!buf || !gz) { kfree(buf); kfree(gz); return NULL; }
    memset(gz, 0, sizeof(*gz));
    prog_gz_sink_t sink;
    sink.p   = buf;
    sink.cap = d->raw_size;
    sink.len = 0;
    lib_gzip_init(gz, prog_gz_sink, &sink);
    int rc = lib_gzip_feed(gz, d->gz, (int)d->gz_len);
    if (rc == 0) rc = lib_gzip_finish(gz);
    kfree(gz);
    if (rc != 0 || sink.len != d->raw_size) {
        kfree(buf);
        return NULL;
    }
    g_prog_cache[idx] = buf;
    return buf;
}

/* Syscall table. */
#define MAX_SYSCALLS 256
static core_syscall_handler_fn g_syscalls[MAX_SYSCALLS];

/* v2.0.0: 5th syscall argument (r8).  core_syscall_dispatch stores it
 * here before invoking the handler; SYS_L1SVC is the only 5-arg
 * syscall today.  Syscalls never nest (ring-3 int 0x80 -> handler ->
 * return), so a single slot is race-free; signal delivery happens
 * AFTER the handler returns and never re-enters this path. */
static u64 g_syscall_arg5;
u64 core_syscall_arg5(void) { return g_syscall_arg5; }

/* User process table. (non-static for syscall.c) */
user_proc_t g_procs[MAX_USER_PROCS];
int g_next_pid = 1;
volatile int g_l1_entry_running = 0;  /* WP-08cd (renamed 3.0.0-WP03): set by the L1 launcher when the default ring-3 entry starts; BUG-047: non-static for fork() access; BUG-0290: volatile - cleared by sys_exit2 in another task, polled by the launcher's scheduler-yield loop (l1_launcher.c) */
/* 3.0.0-WP04 G7 live-catch: the exit-flag rule "parent_tid == 0 clears
 * g_l1_entry_running" was written when the launcher was the ONLY
 * kernel-context spawner.  WP-04 services (l1test's job_create) spawn
 * kernel-parented programs too - the v2.2.0 l1test caught a spawned
 * hello clearing the flag mid-session and the launcher declaring the
 * shell dead ("recovery shell taking over").  The launcher now records
 * the default app's pid here, and only THAT pid clears the flag. */
volatile int g_l1_entry_pid = 0;

/* WP-08a: saved interrupt frame pointer (for fork). */
static u64 *g_current_frame = NULL;

/* WP-08b Batch 2: embedded interpreter (ld.so) lookup table.
 *
 * When a dynamic ELF (ET_DYN) has a PT_INTERP program header, the kernel
 * reads the interpreter path string (e.g., "/lib/ld.so") and looks it up
 * in this table. The matching entry provides an embedded ELF blob that
 * the kernel maps into the user address space and jumps to.
 *
 * For Batch 2 the table has one entry: "/lib/ld.so" → userprog_ld_so (a
 * minimal test program that prints "ld.so started" and exits). Later
 * batches will replace this with a real ld.so implementation. */
extern const u8 userprog_ld_so[];
extern const u64 userprog_ld_so_size;

/* WP-08b Batch 3: the kernel maps the main program's PT_LOAD segments
 * at MAIN_PROG_BASE so that ld.so can read the main ELF's .dynamic
 * section from a fixed address. The main program is a PIE (ET_DYN) so
 * its p_vaddr values are relative to load base 0; we map each PT_LOAD
 * at MAIN_PROG_BASE + p_vaddr, which puts the in-memory image at
 * 0x20000000 (load base) + p_vaddr.
 *
 * 0x20000000 = 512 MB is chosen to not collide with:
 *   - ld.so at 0x10000000 (256 MB)
 *   - heap region around 0x500000 (5 MB, USER_BRK_BASE)
 *   - user stack at 0x40000000 (1 GB, USER_STACK_TOP)
 *   - the main program's own PT_LOAD would have been at low vaddrs
 *     (0, 0x1000, etc.) but we OFFSET them by the (randomized) base.
 *
 * BUG-0216 FIX (A13-28): MAIN_PROG_BASE / SOLIB_LIBFOO_BASE are the
 * START of each region, not the load address. Each dynamic load picks a
 * page-aligned base inside the region (rdtsc-driven, see
 * user_aslr_page_slice below); ld.so receives the actual bases through
 * two reserved slots in the (fixed) API page. */
/* WP-fix-critical-security: MAIN_PROG_BASE / SOLIB_LIBFOO_BASE and the
 * API-page slots moved to core_usermode.h - both loaders share them. */

/* WP-08b Batch 4a: the kernel maps the embedded libfoo.so (from
 * solib_data.h) to SOLIB_LIBFOO_BASE so ld.so can read its ELF header,
 * .dynamic, .dynsym, .dynstr from a fixed address.
 *
 * 0x30000000 = 768 MB is above main program @ 0x20000000 and below
 * user stack @ 0x40000000. Doesn't collide with anything.
 *
 * For Batch 4a the kernel always maps libfoo.so unconditionally when
 * loading an ET_DYN ELF (since it's the only embedded .so for now).
 * Later batches will let ld.so decide which .so to load (via DT_NEEDED
 * parsing → name → kernel syscall → map). */

/* BUG-0216 FIX (A13-28): load-base randomization. The kernel owns the
 * main/libfoo/dlopen mappings, so the randomization happens HERE (the
 * loader side cannot randomize what it does not map). Each dynamic
 * process gets a page-aligned base inside the region its layout already
 * reserved:
 *   main   : 0x20000000..0x2FF00000 (256 MB region, 1 MiB top guard)
 *   libfoo : 0x30000000..0x37F00000 (stays below the dlopen bump region)
 *   dlopen : 0x38000000 + randomized start (below mmap at 0x3C000000)
 * Entropy comes from rdtsc (two independent samples, mixed). The two
 * pre-mapped bases are then published to ld.so via reserved slots in
 * the API page (LDSO_API_TABLE_ADDR itself stays FIXED; the dlopen/
 * dlsym/dlclose pointer layout at offsets 0/8/16 is unchanged).
 * W^X is enforced on the loader side: after ld.so applies a module's
 * relocations it calls sys_mem_mprotect (32) to strip +W from text and
 * +X from data segments. */
#define LDSO_API_MAIN_BASE_SLOT   24  /* byte offset in the API page */
#define LDSO_API_LIBFOO_BASE_SLOT 32  /* byte offset in the API page */

static inline u64 rdtsc_u64(void) {
    u32 lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return ((u64)hi << 32) | (u64)lo;
}

/* Page-aligned random offset in [0, region_span - 1 MiB). Two rdtsc
 * samples are taken and each is mixed with the splitmix64 finalizer, so
 * back-to-back calls (main base + libfoo base in the same load)
 * decorrelate even when the TSC barely advances between them. */
static u64 user_aslr_page_slice_impl(u64 region_span) {
    u64 a = rdtsc_u64();
    u64 b = rdtsc_u64();
    u64 keep;
    a ^= a >> 33; a *= 0xff51afd7ed558ccdULL; a ^= a >> 33;
    a *= 0xc4ceb9fe1a85ec53ULL; a ^= a >> 33;
    b ^= b >> 33; b *= 0xff51afd7ed558ccdULL; b ^= b >> 33;
    b *= 0xc4ceb9fe1a85ec53ULL; b ^= b >> 33;
    keep = (region_span >> 12) - 256;  /* keep 1 MiB clear below region top */
    if (keep == 0) keep = 1;
    return ((a ^ b) % keep) << 12;
}

struct interp_entry {
    const char *path;
    const char *prog_name;   /* 3.0.0-WP04 G11c: resolved through the
                              * gzip registry + inflate cache on use
                              * (the raw userprog_ld_so array is gone) */
};
static const struct interp_entry g_interp_table[] = {
    { "/lib/ld.so", "ld_so" },
};
#define NUM_INTERP_ENTRIES (sizeof(g_interp_table) / sizeof(g_interp_table[0]))

/* interp_lookup: find an embedded ld.so ELF by its PT_INTERP path.
 * `path` may or may not be NUL-terminated; `path_len` is its max length
 * (typically the PT_INTERP p_filesz). Returns the ELF data pointer and
 * writes its size to *out_size, or returns NULL if no entry matches. */
static const u8 *interp_lookup(const char *path, u64 path_len, u64 *out_size) {
    for (u64 i = 0; i < NUM_INTERP_ENTRIES; i++) {
        const char *p = path;
        const char *q = g_interp_table[i].path;
        u64 plen = 0;
        /* Walk both strings while within bounds, both non-NUL, and equal. */
        while (plen < path_len && *p != '\0' && *q != '\0') {
            if (*p != *q) break;
            p++; q++; plen++;
        }
        /* Match: the table entry's path is fully consumed (at NUL), AND
         * the input is also at end (either at NUL or at path_len). */
        if (*q == '\0' && (plen == path_len || *p == '\0')) {
            /* 3.0.0-WP04 G11c: resolve through the gzip registry +
             * inflate cache (see g_interp_table).  The walk stays in
             * core - core_userprog_lookup() lives in services/sysapi
             * and core must not depend on services. */
            /* WP-vfs-real-root-and-l1-elf-loading 4.2: the interpreter
             * is now a DISK program like every other L1 entry (it is
             * shipped as /l1apps/ld_so.elf), so it is loaded through the
             * same file-system loader.  The old path inflated an
             * embedded gzip stream from the registry; that stream is
             * gone, and reading the registry here would have returned a
             * NULL gz pointer and broken every dynamically linked
             * program (the regression battery caught exactly that:
             * dyn_hello/so_test/dlsym_test/pie_test/reloc_test all
             * failed with "unknown program").
             *
             * Order: disk first (authoritative - a replaced ld.so must
             * be what runs), then the embedded registry as the
             * no-medium fallback (ush is the only embedded entry, so
             * this normally reports not-found on a diskless box, which
             * is the honest answer: there is no interpreter to load). */
            {
                extern const u8 *l1_disk_load(const char *name, u64 *size_out);
                extern int l1_disk_available(void);
                if (l1_disk_available()) {
                    u64 dsize = 0;
                    const u8 *delf = l1_disk_load(g_interp_table[i].prog_name,
                                                  &dsize);
                    if (delf && dsize > 0) { *out_size = dsize; return delf; }
                }
            }
            for (u64 k = 0; k < OC_USERPROGS_COUNT; k++) {
                if (strcmp(g_interp_table[i].prog_name,
                           OC_USERPROGS[k].name) == 0) {
                    if (!OC_USERPROGS[k].gz && !OC_USERPROGS[k].raw) return NULL;
                    const u8 *elf = core_userprog_inflate(k);
                    if (!elf) return NULL;
                    *out_size = OC_USERPROGS[k].raw_size;
                    return elf;
                }
            }
            return NULL;
        }
    }
    return NULL;
}

/* WP-fix-critical-security (P0 fence fallout, #7): public wrappers so
 * the sys_execve loader can run dynamic images through the SAME
 * embedded ld.so + ASLR layout user_process_create uses (one layout,
 * not two).  sys_execve used to map ET_DYN images at their RAW
 * p_vaddr (~0x1000) - INSIDE the kernel identity window below
 * USER_CODE_BASE - which the P0 user-pointer fence now rejects. */
const u8 *user_interp_lookup(const char *path, u64 path_len, u64 *out_size) {
    return interp_lookup(path, path_len, out_size);
}

u64 user_aslr_page_slice(u64 region_span) {
    return user_aslr_page_slice_impl(region_span);
}

/* ELF64 header structures (minimal). */
typedef struct {
    u8  ident[16];
    u16 type;
    u16 machine;
    u32 version;
    u64 entry;
    u64 phoff;
    u64 shoff;
    u32 flags;
    u16 ehsize;
    u16 phentsize;
    u16 phnum;
    u16 shentsize;
    u16 shnum;
    u16 shstrndx;
} __attribute__((packed)) elf64_hdr_t;

typedef struct {
    u32 type;
    u32 flags;
    u64 offset;
    u64 vaddr;
    u64 paddr;
    u64 filesz;
    u64 memsz;
    u64 align;
} __attribute__((packed)) elf64_phdr_t;

/* #8 (WP-fix-p2-p3-cleanup): table-level ELF program-header
 * validation gate, the same checks P3-13/P3-14 run for the
 * post-ld.so-switch path - promoted into a helper so the dyn-main and
 * libfoo mapping loops can run it BEFORE trusting any field.  The old
 * dyn-main loop mapped with ZERO validation: a malformed PIE could
 * push p_offset/p_filesz past the blob (kernel-heap OOB read copied
 * into USER-readable pages) or wrap p_vaddr + p_memsz past the user
 * window.  Returns 0 = table trustworthy, -1 = reject the image. */
static int elf64_phdrs_check(const u8 *elf, u64 size) {
    if (!elf || size < sizeof(elf64_hdr_t)) return -1;
    elf64_hdr_t *h = (elf64_hdr_t *)elf;
    if (h->phentsize != sizeof(elf64_phdr_t)) return -1;
    if (h->phnum == 0 || h->phnum > 256) return -1;
    u64 tbl_end = (u64)h->phoff + (u64)h->phnum * (u64)h->phentsize;
    if (tbl_end < (u64)h->phoff || tbl_end > size) return -1;
    elf64_phdr_t *ph = (elf64_phdr_t *)(elf + h->phoff);
    for (int i = 0; i < h->phnum; i++) {
        if (ph[i].type != 1 /* PT_LOAD */) continue;
        u64 file_end = (u64)ph[i].offset + (u64)ph[i].filesz;
        if (file_end < (u64)ph[i].offset || file_end > size) return -1;
        if (ph[i].memsz < ph[i].filesz) return -1;
        u64 mem_end = (u64)ph[i].vaddr + (u64)ph[i].memsz;
        if (mem_end < (u64)ph[i].vaddr) return -1;      /* wraparound */
        if (ph[i].vaddr >= 0x0000800000000000ULL) return -1; /* kernel space */
    }
    return 0;
}

/* Forward declarations. */
u64 core_syscall_exit(u64 code, u64 arg2, u64 arg3, u64 arg4);
u64 core_syscall_write(u64 buf, u64 len, u64 arg3, u64 arg4);
u64 core_syscall_write_and_exit(u64 buf, u64 len, u64 arg3, u64 arg4);

void usermode_init(void) {
    memset(g_syscalls, 0, sizeof(g_syscalls));
    memset(g_procs, 0, sizeof(g_procs));
    g_next_pid = 1;
    g_current_frame = NULL;
    g_syscalls[0] = core_syscall_exit;
    g_syscalls[1] = core_syscall_write;
    g_syscalls[2] = core_syscall_write_and_exit;

    extern void core_syscall_wp08a_init(void);
    core_syscall_wp08a_init();

    /* WP-10-wp08fix1: links / permissions / net bridge / process table. */
    extern void core_syscall_wp08fix1_init(void);
    core_syscall_wp08fix1_init();

    /* v2.0.0: SYS_L1SVC - ring-3 service call surface (per-service
     * l1_dispatch; see services/l1/l1svc_defs.h). */
    extern void core_syscall_l1svc_init(void);
    core_syscall_l1svc_init();
}

int core_syscall_register(int num, core_syscall_handler_fn handler) {
    if (num < 0 || num >= MAX_SYSCALLS || !handler) return -1;
    g_syscalls[num] = handler;
    return 0;
}

u64 core_syscall_write(u64 buf, u64 len, u64 arg3, u64 arg4) {
    (void)arg3; (void)arg4;
    const u64 USER_LIMIT = 0x0000800000000000ULL;
    if (buf >= USER_LIMIT) return (u64)-1;
    if (len > 65536) len = 65536;
    if (buf + len > USER_LIMIT) return (u64)-1;
    /* BUG-011 FIX: Check that the user buffer is actually mapped.
     * Old code only checked range, not mapping. If a user program
     * passes an unmapped pointer (e.g., 0x2000 in the NULL guard
     * zone), the kernel would #PF → halt (pre-BUG-001) or kill
     * (post-BUG-001). Now we return -1 gracefully. */
    user_proc_t *proc = user_process_current();
    if (proc && proc->as) {
        for (u64 a = buf & ~0xFFFULL; a < buf + len; a += 0x1000) {
            u64 phys;
            if (!mem_vmm_is_mapped(proc->as, a, &phys)) return (u64)-1;
        }
    }
    const char *p = (const char*)buf;
    for (u64 i = 0; i < len; i++) screen_console_putc(p[i]);
    return len;
}

u64 core_syscall_write_and_exit(u64 buf, u64 len, u64 arg3, u64 arg4) {
    (void)arg3; (void)arg4;
    const u64 USER_LIMIT = 0x0000800000000000ULL;
    if (buf < USER_LIMIT && buf + len <= USER_LIMIT && len <= 65536) {
        /* P3-4 FIX: Add the same mapping check as core_syscall_write.
         * Old code only validated the address RANGE, not whether the
         * pages were actually mapped. If a user program passed an
         * unmapped pointer (e.g. NULL or a guard-zone address), the
         * kernel would #PF on the read → kill/halt. Now we check
         * mem_vmm_is_mapped for every page in the buffer range first. */
        user_proc_t *proc = user_process_current();
        if (proc && proc->as) {
            for (u64 a = buf & ~0xFFFULL; a < buf + len; a += 0x1000) {
                u64 phys;
                if (!mem_vmm_is_mapped(proc->as, a, &phys)) {
                    /* Unmapped pointer — exit silently with no output */
                    core_syscall_exit(0, 0, 0, 0);
                    return 0;
                }
            }
        }
        const char *p = (const char*)buf;
        for (u64 i = 0; i < len; i++) screen_console_putc(p[i]);
    }
    core_syscall_exit(0, 0, 0, 0);
    return 0;
}

u64 core_syscall_exit(u64 code, u64 arg2, u64 arg3, u64 arg4) {
    (void)arg2; (void)arg3; (void)arg4;
    tid_t tid = core_kthread_current_tid();
    for (int i = 0; i < MAX_USER_PROCS; i++) {
        if (g_procs[i].alive && g_procs[i].tid == tid) {
            /* P0fix2 BUG-0032 (A2-2): n was char[8] while u64_to_str can
             * emit up to 20 digits + NUL for a user-controlled exit code —
             * an up-to-13-byte overflow of this kernel stack frame.  24
             * covers any u64. */
            char n[24]; u64_to_str((u64)g_procs[i].pid, n);
            screen_console_puts(l0_tr_("usermode_user_process"));
            screen_console_puts(n);
            screen_console_puts(l0_tr_("usermode_exited_code"));
            u64_to_str(code, n);
            screen_console_puts(n);
            screen_console_puts(")\n");
            /* BUG-0275 FIX (A2-11): SYS_EXIT(0) now runs the SAME cleanup
             * path as SYS_EXIT2. The old code only destroyed the address
             * space: (a) fds were never closed, so VFS slots leaked and
             * pipe reader/writer counts never dropped (the peer's read
             * blocked forever instead of seeing EOF); (b) the parent was
             * never woken, so a wait4 blocked forever; (c) exit_code was
             * never written, so wait4 reported 0. The unified reaper
             * handles (a)+(c), the explicit wake handles (b), and the
             * L1-entry running flag follows the same sys_exit2 rule. */
            extern volatile int g_l1_entry_running;  /* BUG-0290: matches the volatile definition */
            extern volatile int g_l1_entry_pid;     /* 3.0.0-WP04: launcher-recorded default-app pid */
            if (g_procs[i].pid == g_l1_entry_pid) {
                g_l1_entry_running = 0;
            }
            user_process_reap_resources(&g_procs[i], (int)code);
            if (g_procs[i].parent_tid > 0) core_kthread_wake(g_procs[i].parent_tid);
            break;
        }
    }
    task_t *t = core_kthread_current();
    if (t) t->state = TASK_EXITED;
    for (;;) core_kthread_block();
    return 0;
}

/* WP-11-crash_recovery 4.5: ONE signal-delivery primitive shared by
 * the syscall-return path (P3-12, pending_signal set by sys_kill) and
 * the ring-3 exception path (SIGSEGV on #PF/#UD/#GP/...).
 *
 * Preconditions (caller checked): proc is the current user process,
 * proc->sig_handlers[sig] != NULL, proc->sig_in_progress == 0.
 * Delivery: saves the 22-u64 frame into sig_saved_frame, marks
 * sig_in_progress, rewrites the live frame (rip=handler, rdi=sig) and
 * installs the BUG-0277 on-stack restorer trampoline so a plain `ret`
 * still reaches SYS_SIGRETURN.
 * Returns 0 on success (iretq will enter the handler), -1 when the
 * user stack window is unusable AND the raw rip/rdi fallback could
 * not be taken either (never happens in practice - the raw fallback
 * has no preconditions). */
int user_signal_deliver(user_proc_t *proc, arch_irq_frame_t *f, int sig) {
    signal_handler_fn handler = proc->sig_handlers[sig];
    if (!handler || sig <= 0 || sig >= NSIG) return -1;

    /* Save the 22 u64 frame (r15..ss). */
    u64 *src = (u64 *)f;
    for (int i = 0; i < 22; i++)
        proc->sig_saved_frame[i] = src[i];
    proc->sig_in_progress = 1;
    proc->pending_signal = 0;

    /* Modify the live frame so iretq jumps to the handler. */
    f->rip = (u64)(uintptr_t)handler;
    f->rdi = (u64)sig;          /* first arg = signal number */
    /* BUG-0277 FIX (A2-13b): place an on-stack restorer so a handler
     * that ends with a plain `ret` still reaches SYS_SIGRETURN. The
     * old ABI only rewrote rip/rdi and left rsp alone, so `ret` popped
     * arbitrary interrupted-frame data as a return address and jumped
     * into the weeds.
     *
     * Layout (stack grows down; everything below the interrupted rsp
     * is fair game for signal delivery):
     *   ret_slot = aligned(osp - 16)   <- handler's fake return
     *                                     address, popped by `ret`
     *   trampoline at STK_BASE+0x400  <- "mov eax,42; int 0x80"
     * The trampoline lives at the bottom of the stack window (out of
     * the handler's downward growth), is re-written on every delivery
     * (idempotent, per-address-space), and only depends on pages this
     * kernel mapped itself (the full stack window). Handlers that call
     * SYS_SIGRETURN explicitly (the old documented ABI) keep working:
     * the restorer is simply never executed. If the interrupted rsp is
     * outside the stack window or the pages are not mapped, we fall
     * back to the raw rip/rdi delivery rather than risking a kernel
     * write to an unmapped user page. */
    {
        u64 osp = f->rsp;
        u64 stk_base = USER_STACK_TOP - USER_STACK_SIZE;
        u64 tramp = stk_base + 0x400;
        if (osp > tramp + 0x40 && osp <= USER_STACK_TOP) {
            u64 ret_slot = (osp - 16) & ~0xFULL;
            u64 phys1, phys2;
            if (mem_vmm_is_mapped(proc->as, ret_slot & ~0xFFFULL, &phys1) &&
                mem_vmm_is_mapped(proc->as, tramp & ~0xFFFULL, &phys2)) {
                /* mov eax,42 ; int 0x80 ; hlt (never reached) */
                static const u8 tramp_code[8] =
                    { 0xB8, 0x2A, 0x00, 0x00, 0x00, 0xCD, 0x80, 0xF4 };
                memcpy((void *)(uintptr_t)tramp, tramp_code, sizeof(tramp_code));
                memcpy((void *)(uintptr_t)ret_slot, &tramp, sizeof(tramp));
                f->rsp = ret_slot;
            }
        }
    }
    return 0;
}

void core_syscall_dispatch(u64 *regs) {
    arch_irq_frame_t *f = (arch_irq_frame_t*)regs;
    u64 core_syscall_num = f->rax;
    u64 arg1 = f->rdi;
    u64 arg2 = f->rsi;
    u64 arg3 = f->rdx;
    u64 arg4 = regs[5];  /* r10 */
    g_syscall_arg5 = regs[7];  /* r8 - v2.0.0: SYS_L1SVC cap */

    /* WP-08a: save frame pointer for fork access */
    g_current_frame = regs;

    /* 3.0.0-WP07a: the FIRST syscall from the default L1 entry marks
     * L1_READY - ush is up and actually serving (its first console
     * write lands here).  The gate is a single global load on the
     * hot path; the pid compare only runs until the one-shot fires.
     *
     * K-08 second line of defense (WP-severe-fix-and-closure): while
     * g_l1_entry_pid is still 0 - the registration window the
     * launcher now closes with an interrupts-off create - the default
     * entry is the ONLY ring-3 process that exists, so a first
     * syscall from ANY pid is the L1_READY point.  Without this the
     * residual window (a timer IRQ landing between create and
     * register) would again leave the splash hook installed and
     * swallow the whole banner. */
    if (boot_state_l1_pending()) {
        user_proc_t *bs_p = user_process_current();
        extern volatile int g_l1_entry_pid;
        if (bs_p && (bs_p->pid == g_l1_entry_pid || g_l1_entry_pid == 0))
            boot_state_l1_syscall();
    }

    if (core_syscall_num < MAX_SYSCALLS && g_syscalls[core_syscall_num]) {
        f->rax = g_syscalls[core_syscall_num](arg1, arg2, arg3, arg4);
    } else {
        f->rax = (u64)-1;
    }

    /* P3-12 FIX: Signal delivery (WP-11: the body moved into
     * user_signal_deliver() above so the ring-3 exception path can
     * deliver SIGSEGV with the EXACT same semantics - frame save,
     * handler entry, BUG-0277 restorer trampoline). */
    user_proc_t *proc = user_process_current();
    if (proc && proc->pending_signal > 0 && proc->pending_signal < NSIG) {
        int sig = proc->pending_signal;
        if (proc->sig_handlers[sig] != NULL && !proc->sig_in_progress) {
            user_signal_deliver(proc, f, sig);
        }
    }

    g_current_frame = NULL;
}

void user_set_current_frame(u64 *frame_regs) { g_current_frame = frame_regs; }
u64 *user_get_current_frame(void) { return g_current_frame; }

/* P3-11 FIX: Unified resource reaper.
 *
 * Old code had THREE separate paths that "killed" a user process:
 *   1. sys_exit2 — closed pipe fds + destroyed AS ✓
 *   2. sys_kill (SIGKILL + default action) — set alive=0 + EXITED,
 *      but did NOT close fds or destroy AS ✗ (leaked PML4/PDPT/PD0/PT
 *      and any open VFS/pipe fds — pipe counts never decremented)
 *   3. exception kill — destroyed AS but did NOT close pipe fds ✗
 *      (pipe readers could block forever waiting for a writer that
 *      had been killed by an exception)
 *
 * Now all three call this single helper, which:
 *   - marks the process dead
 *   - sets the exit code
 *   - closes ALL pipe fds (decrements reader/writer counts, wakes waiters)
 *   - closes ALL VFS fds (fs_vfs_close)
 *   - destroys the user AS (after switching to kernel CR3)
 *
 * Note: the caller is responsible for setting task->state = TASK_EXITED
 * and waking parent_tid (this helper doesn't know the calling context). */

/* Forward-declared helpers in syscall.c — keep the pipe struct private
 * (sys_pipe_t is file-local in syscall.c). We just call these accessors
 * via their non-static exports. */
extern void pipe_close_fd(int pipe_id, int kind);  /* syscall.c */
extern void fs_vfs_close(int fd);  /* vfs.h */

void user_process_reap_resources(user_proc_t *p, int exit_code) {
    if (!p) return;
    p->alive = 0;
    p->exit_code = exit_code;
    /* Close all fds (VFS + pipe). */
    for (int i = 0; i < PROC_MAX_FDS; i++) {
        int kind = p->fds[i].kind;
        int pipe_id = p->fds[i].pipe_id;
        int fs_vfs_fd = p->fds[i].fs_vfs_fd;
        if (kind == 0) continue;
        p->fds[i].kind = 0;
        p->fds[i].pipe_id = 0;
        p->fds[i].fs_vfs_fd = 0;
        if (kind == 2 || kind == 3) {
            pipe_close_fd(pipe_id, kind);
        } else if (kind == 1) {
            fs_vfs_close(fs_vfs_fd);
        }
    }
    /* Destroy the user AS. Switch to kernel CR3 first so we don't
     * destroy the page tables we're running on. */
    if (p->as) {
        __asm__ volatile("mov %0, %%cr3" : : "r"(mem_vmm_kernel_as()) : "memory");
        mem_vmm_destroy_address_space(p->as);
        p->as = 0;
    }
    /* 2.2.0 wait4-vs-fork fix (KNOWN_ISSUES open item): orphan-detach.
     * Every g_procs entry that still points at the dying process as its
     * parent - LIVING children orphaned by this death AND dead-but-
     * unwaited zombies left behind by an earlier crashed/killed child
     * of p (e.g. a #PF-killed child, exit_code = 128+14 = 142) - must
     * stop being attributable to p->tid. p's task slot is about to be
     * freed and the tid REUSED by a later task; a reused tid made the
     * next wait4(pid=0, any-child) call collect the stale zombie's exit
     * code and return BEFORE the caller's own child was ever scheduled
     * (observed live: g6_exec_a in a same-boot marathon and in a fresh
     * boot after pf_test/sigsegv_test rows printed "child status = 142"
     * and its FAIL verdict ahead of its own child's first output line).
     * The sentinel -1 is a value no task can own (tids are >= 0), so
     * wait4's parent_tid == current-tid scan can never match an orphan,
     * the exit/wake paths' `> 0` checks skip it, and the L1-entry
     * flag's `== 0` test is untouched. The slot itself stays recyclable
     * (alive == 0) for the next user_process_create. */
    for (int i = 0; i < MAX_USER_PROCS; i++) {
        if (&g_procs[i] != p && g_procs[i].parent_tid == p->tid)
            g_procs[i].parent_tid = -1;
    }
}

/* WP-11b-realtek-wired-nic-fix2 (found by the strict verdict of
 * pf_test): a dead-but-unwaited child is a ZOMBIE its parent may still
 * wait for.  Both creation paths used to take the first !alive slot, so
 * a child that died before its parent got around to wait - or before the
 * parent forked its very next child - was overwritten by the next process
 * and the parent's wait4(pid) returned -1 with the caller's status
 * variable untouched (observed 3 times in 4 runs of a test that forks
 * two children and waits each one by pid).
 *
 * A dead slot is freely reusable when
 *   - it was never used (pid == 0),
 *   - its exit status was collected (waited),
 *   - it was orphan-detached (parent_tid == -1: no task can own it), or
 *   - it has no user parent (parent_tid == 0: started by the kernel, no
 *     user process can call wait4 for it).
 * Only a zombie whose parent_tid names a task is held for that parent.
 * When no free slot exists the table holds nothing but unwaited zombies
 * of (possibly living) parents: the oldest - lowest pid - is reused, as
 * before this fix, rather than refusing every process creation on the
 * system (the table has 16 slots).  A fully-alive table gives -1. */
int user_process_alloc_slot(void) {
    int zombie = -1;
    for (int i = 0; i < MAX_USER_PROCS; i++) {
        user_proc_t *p = &g_procs[i];
        if (p->alive) continue;
        if (p->pid == 0 || p->waited || p->parent_tid <= 0) return i;
        if (zombie < 0 || p->pid < g_procs[zombie].pid) zombie = i;
    }
    return zombie;
}

user_proc_t *user_process_current(void) {
    tid_t tid = core_kthread_current_tid();
    for (int i = 0; i < MAX_USER_PROCS; i++) {
        if (g_procs[i].alive && g_procs[i].tid == tid) return &g_procs[i];
    }
    return NULL;
}

/* Build a user address space with per-process page tables.
 * WP-08a: Creates SEPARATE PDPT0 and PD0 for each address space. */
mem_vmm_as_t create_user_address_space(void) {
    u64 pml4_phys = mem_pmm_alloc_frame();
    if (pml4_phys == 0) return 0;
    memset((void*)pml4_phys, 0, PMM_PAGE_SIZE);
    u64 *pml4 = (u64*)pml4_phys;

    u64 *mem_vmm_kern_pml4 = (u64*)(mem_vmm_kernel_as());

    /* Copy kernel PML4 entries 1-3 (supervisor-only, shared). */
    for (int i = 1; i < 4; i++) pml4[i] = mem_vmm_kern_pml4[i];

    /* Create a separate PDPT for PML4[0] (0-512GiB) */
    u64 pdpt_phys = mem_pmm_alloc_frame();
    if (pdpt_phys == 0) { mem_pmm_free_frame(pml4_phys); return 0; }
    memset((void*)pdpt_phys, 0, PMM_PAGE_SIZE);
    u64 *pdpt = (u64*)pdpt_phys;
    pml4[0] = pdpt_phys | 0x007;

    u64 *mem_vmm_kern_pdpt = (u64*)(mem_vmm_kern_pml4[0] & 0x000FFFFFFFFFF000ULL);

    /* Create a new PD for PDPT[0] (0-1GiB, where user code/stack live) */
    u64 pd0_phys = mem_pmm_alloc_frame();
    if (pd0_phys == 0) { mem_pmm_free_frame(pdpt_phys); mem_pmm_free_frame(pml4_phys); return 0; }
    memset((void*)pd0_phys, 0, PMM_PAGE_SIZE);
    u64 *pd0 = (u64*)pd0_phys;
    pdpt[0] = pd0_phys | 0x007;

    /* Copy kernel PD0 entries (512 x 2MiB huge pages, supervisor-only) */
    u64 *mem_vmm_kern_pd0 = (u64*)(mem_vmm_kern_pdpt[0] & 0x000FFFFFFFFFF000ULL);
    for (int i = 0; i < 512; i++) pd0[i] = mem_vmm_kern_pd0[i];

    /* BUG-AUD-2a-001 FIX (P0, WP-fix-critical-security): PDPT[1..3]
     * (1-4 GiB) used to SHARE the kernel's PD physical pages, so any
     * kernel-side walk_pt(create=1) at >= 1 GiB (e.g. the kthread
     * guard-remap) split a huge PDE INSIDE the shared PD and the new
     * supervisor 4K leaves became instantly visible (and walkable) in
     * every user AS.  Each user AS now takes a PRIVATE COPY of the
     * three PD pages - kernel-side splits no longer mutate user ASes.
     * The copy is a snapshot: entries are value-copies of the kernel's
     * current huge PDEs, which map the same physical 2 MiB regions
     * with the same supervisor flags, so kernel code running on a user
     * CR3 still resolves 1-4 GiB identity addresses identically.
     * destroy frees the private copies (entries that still equal the
     * kernel's are skipped there - only the PD page itself is ours). */
    for (int i = 1; i < 4; i++) {
        u64 kern_pd = mem_vmm_kern_pdpt[i] & 0x000FFFFFFFFFF000ULL;
        if (!(mem_vmm_kern_pdpt[i] & VMM_FLAG_PRESENT) || kern_pd == 0) {
            pdpt[i] = 0;  /* nothing mapped there in the kernel either */
            continue;
        }
        u64 priv_phys = mem_pmm_alloc_frame();
        if (priv_phys == 0) {
            /* Roll back everything allocated so far. */
            mem_pmm_free_frame(pd0_phys);
            mem_pmm_free_frame(pdpt_phys);
            mem_pmm_free_frame(pml4_phys);
            for (int j = 1; j < i; j++) {
                u64 p = pdpt[j] & 0x000FFFFFFFFFF000ULL;
                if (p) mem_pmm_free_frame(p);
            }
            return 0;
        }
        memcpy((void*)priv_phys, (const void*)kern_pd, PMM_PAGE_SIZE);
        pdpt[i] = priv_phys | 0x003;  /* present | writable (supervisor) */
    }

    /* P3-1 FIX (security): The old code split the 2MiB huge page at PD0[2]
     * (0x400000-0x600000) and PRE-POPULATED all 512 PT entries with
     * `base_phys + i*0x1000` — pointing them at the KERNEL's identity-
     * mapped physical pages. Although the flags lacked the USER bit
     * (so ring-3 couldn't read them directly), the kernel's physical
     * pages were still mapped into the user AS. Any future bug that
     * accidentally set USER on these PTEs would leak kernel memory.
     *
     * Fix: allocate an empty PT, leave all entries 0 (Not Present).
     * User memory allocators (map_user_pages, sys_mem_brk, sys_mem_mmap) call
     * mem_vmm_map_page → walk_pt(create=1) which fills entries on demand
     * with NEW physical pages from mem_pmm_alloc_frame.
     *
     * Kernel still has access to its 0x400000-0x600000 data via the
     * shared kernel PML4[1..3] identity mapping (1-4GiB region), and
     * via the un-split huge pages at PD0[0,1,3..511].
     *
     * WP-10a NOTE: because this window is no longer identity-mapped in
     * user address spaces, mem_pmm_init() reserves the 0x400000-0x600000
     * PHYSICAL frames so that no page table, kernel stack, or physical
     * dereference target ever lands in the remapped window (see the
     * comment in pmm.c). */
    u64 pt_phys = mem_pmm_alloc_frame();
    if (pt_phys == 0) {
        mem_pmm_free_frame(pd0_phys); mem_pmm_free_frame(pdpt_phys); mem_pmm_free_frame(pml4_phys);
        /* BUG-AUD-2a-001 FIX: also roll back the private PDPT[1..3]
         * copies allocated above. */
        for (int j = 1; j < 4; j++) {
            u64 p = pdpt[j] & 0x000FFFFFFFFFF000ULL;
            if (p) mem_pmm_free_frame(p);
        }
        return 0;
    }
    memset((void*)pt_phys, 0, PMM_PAGE_SIZE);
    /* Replace the huge PDE with the empty PT pointer. P|W|U so the
     * walk can succeed for ring-0 in supervisor mode (USER bit on
     * intermediate tables is required so user code can traverse to
     * its own leaf PTEs which ARE User-flagged). */
    pd0[2] = pt_phys | 0x007;

    return pml4_phys;
}

/* WP-08a: Copy all user-accessible pages from src_as to a new address space. */
mem_vmm_as_t copy_user_address_space(mem_vmm_as_t src_as) {
    if (src_as == 0) return 0;
    mem_vmm_as_t dst_as = create_user_address_space();
    if (dst_as == 0) return 0;

    u64 *src_pml4 = (u64*)src_as;
    u64 *dst_pml4 = (u64*)dst_as;

    for (int pml4_idx = 0; pml4_idx < 4; pml4_idx++) {
        u64 pml4e = src_pml4[pml4_idx];
        if (!(pml4e & VMM_FLAG_PRESENT)) continue;
        u64 *src_pdpt = (u64*)(pml4e & 0x000FFFFFFFFFF000ULL);
        u64 dst_pdpte = dst_pml4[pml4_idx];
        if (!(dst_pdpte & VMM_FLAG_PRESENT)) continue;
        u64 *dst_pdpt = (u64*)(dst_pdpte & 0x000FFFFFFFFFF000ULL);

        for (int pdpt_idx = 0; pdpt_idx < 512; pdpt_idx++) {
            u64 pdpte = src_pdpt[pdpt_idx];
            if (!(pdpte & VMM_FLAG_PRESENT)) continue;
            u64 *src_pd = (u64*)(pdpte & 0x000FFFFFFFFFF000ULL);
            u64 dst_pdpte2 = dst_pdpt[pdpt_idx];
            u64 *dst_pd;
            if (!(dst_pdpte2 & VMM_FLAG_PRESENT)) {
                u64 pd_phys = mem_pmm_alloc_frame();
                if (pd_phys == 0) {
                    /* BUG-0279 FIX (A2-15b): OOM must not return a
                     * half-copied address space (the old code returned
                     * the partial dst_as and sys_fork then spawned a
                     * child on a broken AS that died at its first
                     * missing page). Tear the partial copy down and
                     * report failure so the fork fails cleanly. */
                    mem_vmm_destroy_address_space(dst_as);
                    return 0;
                }
                dst_pd = (u64*)pd_phys;
                memset(dst_pd, 0, PMM_PAGE_SIZE);
                dst_pdpt[pdpt_idx] = pd_phys | 0x007;
            } else {
                dst_pd = (u64*)(dst_pdpte2 & 0x000FFFFFFFFFF000ULL);
            }

            for (int pd_idx = 0; pd_idx < 512; pd_idx++) {
                u64 pde = src_pd[pd_idx];
                if (!(pde & VMM_FLAG_PRESENT)) continue;
                if (pde & 0x80) continue;  /* skip huge pages */

                u64 *src_pt = (u64*)(pde & 0x000FFFFFFFFFF000ULL);
                u64 dst_pde = dst_pd[pd_idx];
                u64 *dst_pt;

                if (!(dst_pde & VMM_FLAG_PRESENT)) {
                    u64 pt_phys = mem_pmm_alloc_frame();
                    if (pt_phys == 0) {
                        /* BUG-0279 FIX (A2-15b): OOM must not return a
                         * half-copied address space (the old code returned
                         * the partial dst_as and sys_fork spawned a child
                         * on a broken AS that died at its first missing
                         * page). Tear the partial copy down and report
                         * failure so the fork fails cleanly. */
                        mem_vmm_destroy_address_space(dst_as);
                        return 0;
                    }
                    dst_pt = (u64*)pt_phys;
                    memset(dst_pt, 0, PMM_PAGE_SIZE);
                    dst_pd[pd_idx] = pt_phys | 0x007;
                } else if (dst_pde & 0x80) {
                    /* Split dst huge page into a PT */
                    u64 huge_phys = dst_pde & 0x000FFFFFFFE00000ULL;
                    u64 huge_flags = dst_pde & 0xFFF;
                    u64 pt_phys = mem_pmm_alloc_frame();
                    if (pt_phys == 0) {
                        /* BUG-0279 FIX (A2-15b): same fail-closed rollback. */
                        mem_vmm_destroy_address_space(dst_as);
                        return 0;
                    }
                    dst_pt = (u64*)pt_phys;
                    memset(dst_pt, 0, PMM_PAGE_SIZE);
                    for (int i = 0; i < 512; i++)
                        dst_pt[i] = (huge_phys + (u64)i * PMM_PAGE_SIZE) | (huge_flags & ~0x80ull);
                    dst_pd[pd_idx] = pt_phys | 0x007;
                } else {
                    dst_pt = (u64*)(dst_pde & 0x000FFFFFFFFFF000ULL);
                }

                for (int pt_idx = 0; pt_idx < 512; pt_idx++) {
                    u64 pte = src_pt[pt_idx];
                    if (!(pte & VMM_FLAG_PRESENT)) continue;
                    if (!(pte & VMM_FLAG_USER)) continue;
                    u64 src_phys = pte & 0x000FFFFFFFFFF000ULL;
                    u64 dst_phys = mem_pmm_alloc_frame();
                    if (dst_phys == 0) {
                        /* BUG-0279 FIX (A2-15b): same fail-closed rollback. */
                        mem_vmm_destroy_address_space(dst_as);
                        return 0;
                    }
                    memcpy((void*)dst_phys, (void*)src_phys, PMM_PAGE_SIZE);
                    u64 flags = pte & 0xFFF;
                    flags |= (pte & VMM_FLAG_NOEXEC);
                    dst_pt[pt_idx] = dst_phys | flags;
                }
            }
        }
    }
    return dst_as;
}

int map_user_pages(mem_vmm_as_t as, u64 vaddr, const void *src, u64 size) {
    u64 offset = 0;
    while (offset < size) {
        u64 page_vaddr = (vaddr + offset) & ~0xFFFULL;
        u64 phys = mem_pmm_alloc_frame();
        if (phys == 0) return -1;
        if (mem_vmm_map_page(as, page_vaddr, phys,
                         VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER) != 0) {
            mem_pmm_free_frame(phys);
            return -1;
        }
        u64 page_offset = (vaddr + offset) & 0xFFF;
        u64 copy_size = PMM_PAGE_SIZE - page_offset;
        if (copy_size > size - offset) copy_size = size - offset;
        memcpy((u8*)phys + page_offset, (const u8*)src + offset, copy_size);
        offset += copy_size;
    }
    return 0;
}

void user_task_launcher(void *arg) {
    user_proc_t *proc = (user_proc_t*)arg;

    task_t *t = core_kthread_current();
    u64 mem_vmm_kern_rsp = (u64)(uintptr_t)t->stack_base + t->stack_size;
    arch_set_tss_rsp0(mem_vmm_kern_rsp);

    mem_vmm_as_t user_as = proc->as;
    if (user_as == 0) {
        screen_console_puts(get_text(MSG_USER_NO_ADDR_SPACE));
        screen_console_puts("\n");
        /* BUG-0279 FIX (A2-15a): the old code parked this thread in
         * core_kthread_block() forever, leaking its MAX_TASKS slot (and
         * leaving the process table entry marked alive). Terminate the
         * same way sys_exit2 does: mark the task EXITED so the
         * scheduler's reaper frees the stack + slot, mark the process
         * dead with a failure code, and wake a waiting parent. */
        proc->alive = 0;
        proc->exit_code = -1;
        if (proc->parent_tid > 0) core_kthread_wake(proc->parent_tid);
        if (t) t->state = TASK_EXITED;
        for (;;) core_kthread_block();
    }
    __asm__ volatile("mov %0, %%cr3\n" :: "r"(user_as) : "memory");

    if (proc->is_fork_child) {
        /* WP-08cd: Fork child — restore ALL callee-saved registers
         * from the saved IRQ frame, then IRETQ to user mode. */
        enter_ring3_fork(proc->fork_regs, user_as);
    } else {
        enter_ring3(proc->entry_point, proc->user_rsp, user_as);
    }

    for (;;) core_kthread_block();
}

void enter_ring3(u64 entry_point, u64 user_rsp, u64 user_cr3) {
    (void)user_cr3;
    __asm__ volatile(
        "mov $0x3B, %%ax\n"
        "push %%rax\n"
        "push %0\n"
        "pushf\n"
        "orl $0x200, (%%rsp)\n"
        "mov $0x33, %%ax\n"
        "push %%rax\n"
        "push %1\n"
        "mov $0x3B, %%ax\n"
        "mov %%ax, %%ds\n"
        "mov %%ax, %%es\n"
        "mov %%ax, %%fs\n"
        "mov %%ax, %%gs\n"
        "iretq\n"
        :
        : "r"(user_rsp), "r"(entry_point)
        : "rax", "memory"
    );
}

pid_t user_process_create(const u8 *elf_data, u64 elf_size, const char *name) {
    if (!elf_data || elf_size < sizeof(elf64_hdr_t)) return -1;
    elf64_hdr_t *hdr = (elf64_hdr_t*)elf_data;
    if (hdr->ident[0] != 0x7f || hdr->ident[1] != 'E' ||
        hdr->ident[2] != 'L'  || hdr->ident[3] != 'F') {
        screen_console_puts(get_text(MSG_USER_NOT_ELF));
        screen_console_puts("\n");
        return -1;
    }
    if (hdr->ident[4] != 2) {
        screen_console_puts(l0_tr_("usermode_user_not_elf"));
        return -1;
    }

    /* WP-08b Batch 3: when loading a dynamic ELF, save the original
     * (main program) ELF data + size so we can map it to MAIN_PROG_BASE
     * after the user address space is created. ld.so reads the main
     * program's .dynamic section from there. */
    const u8 *main_elf_data_orig = NULL;
    u64 main_elf_size_orig = 0;

    /* WP-08b Batch 2: detect ET_DYN, parse PT_INTERP, look up ld.so,
     * and redirect the load path so the existing PT_LOAD loop below
     * maps the ld.so ELF (not the main program) and the entry point
     * becomes ld.so's _start.
     *
     * The kernel's job for ET_DYN (per HANDOFF.md):
     *   1. Recognize ET_DYN
     *   2. Parse PT_INTERP to find the ld.so path
     *   3. Map ld.so, jump to ld.so entry
     * Batch 2 does all three. The ld.so itself only prints a banner
     * and exits (real dynamic linking is later batches). */
    if (hdr->type == 3 /* ET_DYN */) {
        /* P4 fix: silenced success-path messages — was printing "ET_DYN detected",
         * "dynlink: dynamic ELF, requires ld.so", etc. on every dynamic load.
         * Now silent on success; only error messages are printed. */

        /* Parse program headers looking for PT_INTERP (type == 3). */
        elf64_phdr_t *phdr = (elf64_phdr_t*)(elf_data + hdr->phoff);
        const char *interp_path = NULL;
        u64 interp_path_len = 0;
        for (int i = 0; i < hdr->phnum; i++) {
            if (phdr[i].type != 3 /* PT_INTERP */) continue;
            if (phdr[i].offset + phdr[i].filesz > elf_size) {
                screen_console_puts(l0_tr_("usermode_pt_interp_offset_out_of_bounds"));
                return -1;
            }
            interp_path = (const char*)(elf_data + phdr[i].offset);
            interp_path_len = phdr[i].filesz;
            break;
        }
        if (!interp_path) {
            screen_console_puts(l0_tr_("usermode_dynlink_pt_interp_not_present"));
            return -1;
        }
        /* P4 fix: silenced — was printing the PT_INTERP path here. */

        /* Look up the embedded ld.so ELF by interpreter path. */
        u64 ldso_size = 0;
        const u8 *ldso_data = interp_lookup(interp_path, interp_path_len, &ldso_size);
        if (!ldso_data) {
            screen_console_puts(l0_tr_("usermode_dynlink_no_embedded_ld_so_for_path"));
            return -1;
        }
        /* Validate ld.so ELF header. */
        if (ldso_size < sizeof(elf64_hdr_t)) {
            screen_console_puts(l0_tr_("usermode_dynlink_ld_so_too_small"));
            return -1;
        }
        elf64_hdr_t *ldso_hdr = (elf64_hdr_t*)ldso_data;
        if (ldso_hdr->ident[0] != 0x7f || ldso_hdr->ident[1] != 'E' ||
            ldso_hdr->ident[2] != 'L'  || ldso_hdr->ident[3] != 'F') {
            screen_console_puts(l0_tr_("usermode_dynlink_ld_so_not_an_elf_file"));
            return -1;
        }
        if (ldso_hdr->ident[4] != 2) {
            screen_console_puts(l0_tr_("usermode_dynlink_ld_so_not_elf"));
            return -1;
        }
        /* Find ld.so's first PT_LOAD vaddr — this is the "load base"
         * we report to the user. ld.so (ET_EXEC) is linked at 0x10000000. */
        elf64_phdr_t *ldso_phdr = (elf64_phdr_t*)(ldso_data + ldso_hdr->phoff);
        int has_load = 0;
        for (int i = 0; i < ldso_hdr->phnum; i++) {
            if (ldso_phdr[i].type == 1 /* PT_LOAD */) {
                has_load = 1;
                break;
            }
        }
        if (!has_load) {
            screen_console_puts(l0_tr_("usermode_dynlink_ld_so_has_no_pt_load_segment"));
            return -1;
        }
        /* P4 fix: silenced — was printing "mapping ld.so at 0x...". */

        /* WP-08b Batch 3: save the main program ELF data + size so we
         * can map it to MAIN_PROG_BASE after the user address space is
         * created below. ld.so will read the main ELF's .dynamic section
         * from MAIN_PROG_BASE.
         *
         * We save BEFORE the redirect below, otherwise elf_data/elf_size
         * would point at ld.so's bytes instead of the main program's. */
        main_elf_data_orig = elf_data;
        main_elf_size_orig = elf_size;

        /* P4 fix: silenced — was printing "mapping main program ELF at 0x...". */

        /* WP-08b Batch 4a: the kernel also maps the embedded libfoo.so
         * to SOLIB_LIBFOO_BASE so ld.so can read its ELF header +
         * .dynamic + .dynsym + .dynstr from a fixed address.
         *
         * For Batch 4a the kernel always maps libfoo.so unconditionally
         * (it's the only embedded .so for now). Later batches will let
         * ld.so drive the loading via DT_NEEDED + name → syscall → map. */
        /* P4 fix: silenced — was printing "mapping libfoo.so at 0x...". */

        /* P4 fix: silenced — was printing "jumping to ld.so entry". */

        /* Redirect: from here on, load ld.so instead of the main program.
         * The PT_LOAD loop below will iterate ldso's program headers and
         * map them; proc->entry_point will be set to ldso_hdr->entry
         * (ld.so's _start). The main program is NOT loaded by the kernel
         * in Batch 2 — that becomes ld.so's job in later batches. */
        elf_data = ldso_data;
        elf_size = ldso_size;
        hdr = ldso_hdr;
    }

    /* WP-11b-fix2: the shared slot rule (never a zombie a parent may
     * still wait for while a free slot exists). */
    int slot = user_process_alloc_slot();
    if (slot < 0) {
        /* BUG-0134 FIX: say WHY the creation failed instead of a bare -1
         * ("failed to create process" gave the operator no clue that the
         * concurrency cap had been hit, or that 16 is the limit). */
        /* P2A-L0-I18N: the constant label goes through the message
         * resource; the " (max N processes)" tail stays as-is (it is
         * the variable part of the line, not a table message). */
        screen_console_puts(get_text(MSG_USER_PROC_TABLE_FULL));
        screen_console_puts(" (max ");
        char nb[12];
        u64_to_str((u64)MAX_USER_PROCS, nb);
        screen_console_puts(nb);
        screen_console_puts(" processes)\n");
        return -1;
    }

    user_proc_t *proc = &g_procs[slot];
    memset(proc, 0, sizeof(*proc));
    proc->pid = g_next_pid++;
    proc->alive = 1;
    /* BUG-0278 FIX (A2-14): seed the per-process cwd with a COPY of the
     * kernel fallback cwd (core/lib/lib_fspath.c since WP-03; was the
     * shell's g_cwd) at spawn time.  The two stay independent
     * afterwards: a user-process cd never moves the kernel fallback or
     * any other process's base. */
    {
        extern const char *fspath_kernel_cwd(void);
        const char *kcwd = fspath_kernel_cwd();
        if (kcwd && kcwd[0]) {
            strncpy(proc->cwd, kcwd, USER_CWD_LEN - 1);
            proc->cwd[USER_CWD_LEN - 1] = 0;
        } else {
            strcpy(proc->cwd, "/");
        }
    }
    /* WP-08b Batch 5: dlopen bump allocator. BUG-0216 FIX: start the
     * bump at a randomized page inside the 0x38000000 region (8 MB span)
     * instead of the fixed 0x38000000. */
    proc->next_solib_addr = USER_SOLIB_BASE + user_aslr_page_slice(0x00800000ULL);
    if (name) strncpy(proc->name, name, 31);

    proc->as = create_user_address_space();
    if (proc->as == 0) { proc->alive = 0; return -1; }

    /* WP-08b Batch 3: if loading a dynamic ELF, map the main program's
     * PT_LOAD segments at MAIN_PROG_BASE so ld.so can read .dynamic.
     *
     * The main program is a PIE (ET_DYN), so its p_vaddr values are
     * relative to load base 0. We offset each PT_LOAD's vaddr by
     * MAIN_PROG_BASE so the in-memory image lives at 0x20000000 + p_vaddr.
     * ld.so reads the main ELF header at 0x20000000, walks program
     * headers, finds PT_DYNAMIC, and reads .dynamic at
     * MAIN_PROG_BASE + dyn_phdr->vaddr.
     *
     * We also handle bss (memsz > filesz) by allocating fresh zero
     * pages, same as the existing PT_LOAD loop below. */
    if (main_elf_data_orig) {
        /* BUG-0216 FIX: randomized load bases for THIS process's dynamic
         * image. Computed once per dynamic load; the loops below offset
         * every PT_LOAD by these instead of the fixed region starts. */
        u64 dyn_main_base = MAIN_PROG_BASE + user_aslr_page_slice(0x10000000ULL);
        u64 dyn_lib_base  = SOLIB_LIBFOO_BASE + user_aslr_page_slice(0x08000000ULL);
        elf64_hdr_t *main_hdr = (elf64_hdr_t*)main_elf_data_orig;
        if (main_elf_size_orig >= sizeof(elf64_hdr_t)) {
            /* #8 (WP-fix-p2-p3-cleanup): the dyn-main mapping loop used
             * to run with ZERO validation - the P3-13/P3-14 checks below
             * only guard the post-ld.so-switch path, and this loop runs
             * FIRST.  A malformed PIE could push p_offset/p_filesz past
             * the blob (kernel-heap OOB read copied into USER-readable
             * pages) or wrap p_vaddr into the kernel window.  Gate the
             * table + every PT_LOAD before mapping anything. */
            if (elf64_phdrs_check(main_elf_data_orig, main_elf_size_orig) != 0) {
                screen_console_puts(get_text(MSG_USER_ELF_HDR_CHECKS));
                screen_console_puts("\n");
                proc->alive = 0;
                goto fail_as;
            }
            elf64_phdr_t *main_phdr =
                (elf64_phdr_t*)(main_elf_data_orig + main_hdr->phoff);
            for (int i = 0; i < main_hdr->phnum; i++) {
                if (main_phdr[i].type != 1 /* PT_LOAD */) continue;
                u64 load_vaddr = dyn_main_base + main_phdr[i].vaddr;
                /* #8: bound the randomized load window - reject a
                 * wrapping or out-of-window vaddr instead of mapping
                 * user pages over the stack window / past the user
                 * space end. */
                if (load_vaddr < dyn_main_base || load_vaddr >= USER_STACK_TOP ||
                    main_phdr[i].memsz > USER_STACK_TOP - load_vaddr) {
                    screen_console_puts(l0_tr_("usermode_dynlink_main_pt_load_out_of_user_window"));
                    proc->alive = 0;
                    goto fail_as;
                }
                if (map_user_pages(proc->as, load_vaddr,
                                   main_elf_data_orig + main_phdr[i].offset,
                                   main_phdr[i].filesz) != 0) {
                    screen_console_puts(get_text(MSG_USER_MAP_PT_LOAD_FAILED));
                    screen_console_puts("\n");
                    proc->alive = 0;
                    goto fail_as;
                }
                /* Allocate fresh zero pages for the bss region
                 * (memsz > filesz) so .bss reads as zero. */
                if (main_phdr[i].memsz > main_phdr[i].filesz) {
                    u64 bss_start = load_vaddr + main_phdr[i].filesz;
                    u64 bss_end = bss_start +
                                  (main_phdr[i].memsz - main_phdr[i].filesz);
                    u64 page = bss_start & ~0xFFFULL;
                    while (page < bss_end) {
                        u64 phys;
                        if (!mem_vmm_is_mapped(proc->as, page, &phys)) {
                            phys = mem_pmm_alloc_frame();
                            if (phys) {
                                mem_vmm_map_page(proc->as, page, phys,
                                             VMM_FLAG_PRESENT | VMM_FLAG_WRITE |
                                             VMM_FLAG_USER);
                                memset((void*)phys, 0, PMM_PAGE_SIZE);
                            }
                        }
                        page += PMM_PAGE_SIZE;
                    }
                }
            }
        }

        /* WP-08b Batch 4a: map the embedded libfoo.so (from solib_data.h)
         * to SOLIB_LIBFOO_BASE so ld.so can read its ELF header + .dynamic
         * + .dynsym + .dynstr from a fixed address.
         *
         * Same approach as the main program: libfoo.so is a PIE (ET_DYN),
         * so its p_vaddr values are relative to load base 0; we offset by
         * SOLIB_LIBFOO_BASE so the in-memory image lives at
         * 0x30000000 + p_vaddr.
         *
         * For Batch 4a the kernel maps libfoo.so unconditionally (it's
         * the only embedded .so for now). ld.so will just read the ELF
         * header and validate it; actual .so usage is Batch 4b+. */
        {
            elf64_hdr_t *lib_hdr = (elf64_hdr_t*)solib_libfoo;
            if (solib_libfoo_size >= sizeof(elf64_hdr_t)) {
                /* #8 (WP-fix-p2-p3-cleanup): gate + window bound for the
                 * libfoo loop too (same defect class; BUG-0280 rejected
                 * the "embedded blobs are trusted" premise). */
                if (elf64_phdrs_check(solib_libfoo, (u64)solib_libfoo_size) != 0) {
                    screen_console_puts(l0_tr_("usermode_dynlink_libfoo_failed_elf_header_checks"));
                    proc->alive = 0;
                    goto fail_as;
                }
                elf64_phdr_t *lib_phdr =
                    (elf64_phdr_t*)(solib_libfoo + lib_hdr->phoff);
                for (int i = 0; i < lib_hdr->phnum; i++) {
                    if (lib_phdr[i].type != 1 /* PT_LOAD */) continue;
                    u64 load_vaddr = dyn_lib_base + lib_phdr[i].vaddr;
                    if (load_vaddr < dyn_lib_base || load_vaddr >= USER_STACK_TOP ||
                        lib_phdr[i].memsz > USER_STACK_TOP - load_vaddr) {
                        screen_console_puts(l0_tr_("usermode_dynlink_libfoo_pt_load_out_of_user_window"));
                        proc->alive = 0;
                        goto fail_as;
                    }
                    if (map_user_pages(proc->as, load_vaddr,
                                       solib_libfoo + lib_phdr[i].offset,
                                       lib_phdr[i].filesz) != 0) {
                        screen_console_puts(l0_tr_("usermode_dynlink_failed_to_map_libfoo_so_pt_load"));
                        proc->alive = 0;
                        goto fail_as;
                    }
                    /* Allocate fresh zero pages for libfoo.so's bss. */
                    if (lib_phdr[i].memsz > lib_phdr[i].filesz) {
                        u64 bss_start = load_vaddr + lib_phdr[i].filesz;
                        u64 bss_end = bss_start +
                                      (lib_phdr[i].memsz - lib_phdr[i].filesz);
                        u64 page = bss_start & ~0xFFFULL;
                        while (page < bss_end) {
                            u64 phys;
                            if (!mem_vmm_is_mapped(proc->as, page, &phys)) {
                                phys = mem_pmm_alloc_frame();
                                if (phys) {
                                    mem_vmm_map_page(proc->as, page, phys,
                                                 VMM_FLAG_PRESENT | VMM_FLAG_WRITE |
                                                 VMM_FLAG_USER);
                                    memset((void*)phys, 0, PMM_PAGE_SIZE);
                                }
                            }
                            page += PMM_PAGE_SIZE;
                        }
                    }
                }
            }
        }

        /* WP-08b Batch 5: map a writable page at LDSO_API_TABLE_ADDR
         * for ld.so to write its dlopen/dlsym/dlclose function pointers.
         * ld.so fills this at startup; user programs read from 0x08000000
         * to call the dynamic linker API. */
        {
            u64 api_phys = mem_pmm_alloc_frame();
            if (api_phys) {
                mem_vmm_map_page(proc->as, LDSO_API_TABLE_ADDR, api_phys,
                             VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER);
                memset((void*)api_phys, 0, PMM_PAGE_SIZE);
                /* BUG-0216 FIX: publish the randomized dynamic bases to
                 * ld.so. The API page keeps dlopen/dlsym/dlclose at
                 * offsets 0/8/16 (user programs read those); slots 24/32
                 * hold the main-program and libfoo.so load bases
                 * (page-aligned, randomized above). ld.so reads them at
                 * startup instead of hardcoding 0x20000000/0x30000000. */
                *(u64 *)(api_phys + LDSO_API_MAIN_BASE_SLOT) = dyn_main_base;
                *(u64 *)(api_phys + LDSO_API_LIBFOO_BASE_SLOT) = dyn_lib_base;
            }
        }
    }

    elf64_phdr_t *phdr = (elf64_phdr_t*)(elf_data + hdr->phoff);

    /* P3-13 FIX: ELF program-header bounds validation.
     *
     * Old code did ZERO validation on the program-header table or
     * individual program-header fields before dereferencing them.
     * A malformed (or malicious) ELF could specify:
     *   - phoff pointing past end of file → OOB read of kernel memory
     *   - phentsize != sizeof(elf64_phdr_t) → misaligned iteration
     *   - p_offset + p_filesz > elf_size → OOB read during map_user_pages
     *   - p_vaddr + p_memsz overflow → wraps to small VA, clobbering kernel
     *   - p_memsz < p_filesz → negative BSS size (underflow in loop)
     *   - p_vaddr in kernel space (>= USER_LIMIT) → kernel-page overwrite
     * Each of these is a real, exploitable bug. The kernel MUST validate
     * before trusting any field from a user-supplied binary.
     *
     * The fix: before the load loop, verify:
     *   1. phoff + phnum * phentsize <= elf_size (program-header table fits)
     *   2. phentsize == sizeof(elf64_phdr_t) (no misalignment)
     *   3. For each PT_LOAD: p_offset+p_filesz <= elf_size,
     *      p_vaddr+p_memsz doesn't overflow, p_memsz >= p_filesz,
     *      p_vaddr is in user space (< USER_LIMIT).
     */
    if (hdr->phentsize != sizeof(elf64_phdr_t)) {
        screen_console_puts(get_text(MSG_USER_BAD_PHENTSIZE));
        screen_console_puts("\n");
        goto fail_as;
    }
    /* Check phoff + phnum * phentsize <= elf_size (with overflow guard). */
    {
        u64 phdr_table_end = (u64)hdr->phoff + (u64)hdr->phnum * (u64)hdr->phentsize;
        if (hdr->phoff >= elf_size || hdr->phnum == 0 ||
            phdr_table_end < hdr->phoff ||  /* overflow */
            phdr_table_end > elf_size) {
            screen_console_puts(l0_tr_("usermode_user_program_header_table_out_of_bounds"));
            goto fail_as;
        }
    }
    /* P3-14 FIX: Pre-validate every PT_LOAD range and check for overlaps.
     * Overlapping PT_LOAD segments would cause the second one to silently
     * overwrite the first one's mappings (and the backing physical pages
     * would be leaked, because map_user_pages allocates a fresh frame and
     * overwrites the PTE without freeing the old frame). */
    for (int i = 0; i < hdr->phnum; i++) {
        if (phdr[i].type != 1 /* PT_LOAD */) continue;
        /* p_offset + p_filesz must be within the ELF file. */
        u64 file_end = phdr[i].offset + phdr[i].filesz;
        if (file_end < phdr[i].offset || file_end > elf_size) {
            screen_console_puts(l0_tr_("usermode_user_pt_load_file_range_out_of_bounds"));
            goto fail_as;
        }
        /* p_vaddr + p_memsz must not overflow. */
        u64 mem_end = phdr[i].vaddr + phdr[i].memsz;
        if (mem_end < phdr[i].vaddr) {
            screen_console_puts(get_text(MSG_USER_PTL_VADDR_OVERFLOW));
            screen_console_puts("\n");
            goto fail_as;
        }
        /* p_memsz must be >= p_filesz (BSS section is memsz - filesz). */
        if (phdr[i].memsz < phdr[i].filesz) {
            screen_console_puts(l0_tr_("usermode_user_pt_load_memsz_filesz"));
            goto fail_as;
        }
        /* p_vaddr must be in user space. */
        if (phdr[i].vaddr >= 0x0000800000000000ULL) {
            screen_console_puts(get_text(MSG_USER_PTL_IN_KERNEL_SPACE));
            screen_console_puts("\n");
            goto fail_as;
        }
        /* Check for overlap with previous PT_LOAD segments. */
        for (int j = 0; j < i; j++) {
            if (phdr[j].type != 1) continue;
            u64 j_start = phdr[j].vaddr;
            u64 j_end = phdr[j].vaddr + phdr[j].memsz;
            u64 i_start = phdr[i].vaddr;
            u64 i_end = phdr[i].vaddr + phdr[i].memsz;
            /* Overlap if i_start < j_end && j_start < i_end. */
            if (i_start < j_end && j_start < i_end) {
                screen_console_puts(l0_tr_("usermode_user_pt_load_segments_overlap"));
                goto fail_as;
            }
        }
    }

    /* P3-14 FIX (additional): before mapping each PT_LOAD, if a page is
     * already mapped (from a previous PT_LOAD — should NOT happen now
     * because we rejected overlaps above, but be defensive), free the
     * old physical frame first. The old map_user_pages path allocated
     * a fresh frame and overwrote the PTE — leaking the old frame.
     * We do this per-page in the loop below. */
    for (int i = 0; i < hdr->phnum; i++) {
        if (phdr[i].type != 1) continue;
        /* For each page in this PT_LOAD's range, if already mapped,
         * free the old physical frame BEFORE map_user_pages allocates
         * a new one and overwrites the PTE. This prevents the leak. */
        {
            u64 v = phdr[i].vaddr & ~0xFFFULL;
            u64 end = phdr[i].vaddr + phdr[i].filesz;
            while (v < end) {
                u64 old_phys;
                if (mem_vmm_is_mapped(proc->as, v, &old_phys)) {
                    /* Unmap + free the old frame. */
                    u64 old_pte = mem_vmm_unmap_page(proc->as, v);
                    if (old_pte & VMM_FLAG_PRESENT) {
                        u64 p = old_pte & 0x000FFFFFFFFFF000ULL;
                        if (p != 0) mem_pmm_free_frame(p);
                    }
                }
                v += 0x1000;
            }
        }
        if (map_user_pages(proc->as, phdr[i].vaddr,
                           elf_data + phdr[i].offset, phdr[i].filesz) != 0) {
            goto fail_as;
        }
        if (phdr[i].memsz > phdr[i].filesz) {
            u64 bss_start = phdr[i].vaddr + phdr[i].filesz;
            u64 bss_end = bss_start + (phdr[i].memsz - phdr[i].filesz);
            u64 page = bss_start & ~0xFFFULL;
            while (page < bss_end) {
                u64 phys;
                if (mem_vmm_is_mapped(proc->as, page, &phys)) {
                    /* BSS FIX: Page is mapped (from split PT in
                     * create_user_address_space) but might lack the
                     * USER flag. Ensure it's user-accessible + writable
                     * + zeroed in the bss portion. */
                    mem_vmm_protect_page(proc->as, page,
                        VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER);
                    /* Zero the bss portion within this page.
                     * WP-10-wp08fix1 FIX: since the P3-1 security fix the
                     * user window is NOT identity-mapped in the user AS,
                     * and we are still running on the KERNEL CR3 here.
                     * The old memset(vaddr) therefore cleared kernel
                     * image memory through the kernel identity window
                     * whenever bss_start landed inside the filesz page
                     * (the new bigger ush triggered exactly that: the
                     * boot #UD'ed right after `run ush` because the
                     * kernel's own code had been zeroed). Zero through
                     * the frame's PHYSICAL address instead, exactly the
                     * way map_user_pages() copies file data. */
                    u64 zero_start = (page < bss_start) ? bss_start : page;
                    u64 zero_end = (page + PMM_PAGE_SIZE < bss_end)
                                   ? page + PMM_PAGE_SIZE : bss_end;
                    if (zero_end > zero_start) {
                        u64 off = zero_start - page;   /* offset in frame */
                        memset((void*)(uintptr_t)(phys + off), 0,
                                  (int)(zero_end - zero_start));
                    }
                } else {
                    /* Page not mapped: allocate fresh zero page. */
                    phys = mem_pmm_alloc_frame();
                    if (phys) {
                        mem_vmm_map_page(proc->as, page, phys,
                                     VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER);
                        memset((void*)phys, 0, PMM_PAGE_SIZE);
                    }
                }
                page += PMM_PAGE_SIZE;
            }
        }
    }

    proc->entry_point = hdr->entry;
    proc->brk = USER_BRK_BASE;

    u64 stack_base = USER_STACK_TOP - USER_STACK_SIZE;
    for (u64 vaddr = stack_base; vaddr < USER_STACK_TOP; vaddr += PMM_PAGE_SIZE) {
        u64 phys = mem_pmm_alloc_frame();
        if (phys) mem_vmm_map_page(proc->as, vaddr, phys,
                               VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER);
    }
    proc->user_rsp = USER_STACK_TOP - 16;

    proc->tid = core_kthread_create(user_task_launcher, proc, proc->name, TASK_PRIO_DEFAULT);
    if (proc->tid < 0) goto fail_as;   /* BUG #6: AS leak on thread-table exhaustion */
    core_kthread_set_cr3(proc->tid, proc->as);
    /* BUG-029 FIX: Set rsp0 for TSS stack switching on ring-3 IRQ. */
    {
        task_t *t = core_kthread_get_task(proc->tid);
        if (t) t->rsp0 = (u64)(uintptr_t)t->stack_base + t->stack_size;
    }
    return proc->pid;

fail_as:
    /* BUG #6 FIX (P1, WP-fix-critical-security): every early exit
     * after create_user_address_space() used to `return -1` directly,
     * leaking the ENTIRE fresh address space (PML4 + private PDPT +
     * PD0 + PT + every mapped image/stack frame) on exec failure or
     * OOM.  Fork's teardown had this cleanup; exec's create path did
     * not.  Destroy the AS, clear the slot, THEN fail.  A later
     * user_process_reap_resources() sees as==0 and skips - no double
     * free. */
    if (proc->as) {
        mem_vmm_destroy_address_space(proc->as);
        proc->as = 0;
    }
    proc->alive = 0;
    return -1;
}

/* BUG-0134 FIX: expose the kernel task id (tid) behind a user process.
 * The `run` command used to print only the process id (pid), while `kill`
 * consumes a tid — two different numbering spaces, so the audit noted
 * "run 输出 pid 与 kill 需要的 tid 对应关系不明确". The shell now prints
 * both, looked up through this helper. Returns the tid, or -1 if no
 * alive process owns that pid. */
int user_process_get_tid(pid_t pid) {
    for (int i = 0; i < MAX_USER_PROCS; i++) {
        if (g_procs[i].alive && g_procs[i].pid == pid) return g_procs[i].tid;
    }
    return -1;
}

/* WP-10-tui-unified: `kill <tid>` semantics as a reusable API (the
 * TUI task manager is the first L1 user).  Same unified reaper the
 * shell kill command runs for user processes. */
int user_process_kill_by_tid(tid_t tid) {
    for (int i = 0; i < MAX_USER_PROCS; i++) {
        if (!g_procs[i].alive || g_procs[i].tid != tid) continue;
        if (tid == core_kthread_current_tid()) return -2;
        user_process_reap_resources(&g_procs[i], 128 + 9 /* SIGKILL */);
        if (g_procs[i].parent_tid > 0)
            core_kthread_wake(g_procs[i].parent_tid);
        core_sched_task_exited(g_procs[i].tid);
        return 0;
    }
    return -1;
}

/* #10 (WP-fix-p2-p3-cleanup): user_process_kill(pid) was deleted.
 * It had NO callers (only this definition, its header declaration and
 * a stale comment in tui_dt_proc.c) and its semantics violated three
 * system invariants at once: it destroyed the victim's address space
 * BEFORE the task was marked EXITED (a timer preemption in that
 * window left a READY task running on freed page tables), it never
 * closed pipe/VFS fds (the peer blocked forever), and it never wrote
 * the exit code or woke a wait4-ing parent (the user_proc_t entry
 * stayed alive forever).  Anyone "fixing kill semantics" by wiring
 * this back would have re-introduced all three regressions.  The
 * unified reaper path is user_process_kill_by_tid() above - use it. */

void user_process_list(void) {
    char buf[80]; char n[20];
    screen_console_puts(l0_tr_("usermode_pid_tid_entry_name"));
    for (int i = 0; i < MAX_USER_PROCS; i++) {
        if (!g_procs[i].alive) continue;
        strcpy(buf, "");
        u64_to_str((u64)g_procs[i].pid, n); strcpy(buf+strlen(buf), n);
        while (strlen(buf) < 5) strcpy(buf+strlen(buf), " ");
        u64_to_str((u64)g_procs[i].tid, n); strcpy(buf+strlen(buf), n);
        while (strlen(buf) < 10) strcpy(buf+strlen(buf), " ");
        u64_to_hex(g_procs[i].entry_point, n, 8); strcpy(buf+strlen(buf), "0x");
        strcpy(buf+strlen(buf), n);
        while (strlen(buf) < 25) strcpy(buf+strlen(buf), " ");
        strcpy(buf+strlen(buf), g_procs[i].name);
        screen_console_puts(buf);
        screen_console_putc('\n');
    }
}
