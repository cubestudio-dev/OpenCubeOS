/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-08a
 * File: kernel/core/core_syscall.c
 * Purpose: Complete syscall set — process management, IPC, signals, memory,
 *          file/directory, and I/O multiplexing.
 */
#include "svc_sysapi_syscall.h"
#include "core_usermode.h"
#include "core_sched.h"
#include "core_mm_vmm.h"
#include "core_mm_pmm.h"
#include "core_mm_heap.h"
#include "svc_fs_vfs.h"
#include "core_console_screen.h"
#include "drv_input_console.h"
#include "svc_display_cn.h"   /* WP06g1: sys_write console fallback -> UTF-8 wide path */
#include "svc_encoding_core.h"     /* WP06g1: ENC_UTF8 for console_cn_puts_enc */
#include "core_tty_utf8.h"        /* WP-tui-input-encoding-hardening 4.3:
                                    * the cross-write UTF-8 TTY (per-byte echo) */
#include "core_lib_string.h"
#include "oc_errno.h"     /* WP-11b-fix5: sys_kill reports -OC_EPERM / -OC_ESRCH / -OC_EINVAL */
#include "drv_input_keyboard.h"
#include "svc_fs_path.h"   /* 3.0.0-WP03: path resolution (ex shell_resolve_path) */
#include "arch_idt.h"
#include "core_timer.h"
#include "svc_net_core.h"   /* WP-10-tui: socket syscalls */   /* P2-04: core_timer_now_ms() for sys_uptime */
#include "svc_sysapi_l1svc.h" /* v2.0.0: SYS_L1SVC category/op numbering */
#include "core_registry.h"
#include "svc_framework.h" /* v2.0.0: service dispatch */
#include "core_lib_klog.h"    /* 3.0.0-WP03 G4: ocire_guard kill refusal log */
#include "config_gen.h"   /* WP-runtime-hardening 4.7: OC_CONFIG_TUI_HIDDEN */
#include "svc_l1_entry_filter.h" /* 4.7: the k_hidden set (l1 service) */
#include "core_i18n_res.h"      /* 4.7: get_text(MSG_TUI_ENTRY_BLOCKED) */

/* WP-08b Batch 5: libfoo.so bytes are defined in usermode.c (which
 * #includes solib_data.h). We just reference them here so sys_map_solib
 * can copy them into user address space. Including solib_data.h directly
 * here would cause a duplicate-definition linker error (both usermode.o
 * and syscall.o would define solib_libfoo). */
extern const u8 solib_libfoo[];
extern const u64 solib_libfoo_size;

#define USER_LIMIT 0x0000800000000000ULL

/* BUG-AUD-2a-001 FIX (P0, WP-fix-critical-security): the old bounds
 * check only rejected NULL and >= USER_LIMIT (128 TiB).  Everything
 * below 128 TiB was accepted and left to the page walk - which only
 * checked PRESENT, not USER.  The user window is actually
 * [USER_CODE_BASE, USER_STACK_TOP): program image at 0x400000, brk
 * from 0x500000, solibs/mmap below 0x3FFF0000, 64 KiB stack below
 * 0x40000000.  Below 0x400000 lies the kernel identity window
 * (kernel image 1-4 MiB); at/above 0x40000000 the user AS shares the
 * kernel PDPT[1..3] subtree (1-4 GiB supervisor mappings).  Both are
 * kernel memory and must NEVER pass a user-pointer check.  This is
 * the same lower-bound discipline sys_mem_munmap/mprotect already
 * enforce (BUG-003); read/write now enforce it too. */
static int valid_user_ptr(u64 addr) {
    return addr >= USER_CODE_BASE && addr < USER_STACK_TOP;
}
static int valid_user_buf(u64 addr, u64 len) {
    if (addr < USER_CODE_BASE) return 0;
    if (addr >= USER_STACK_TOP) return 0;
    if (len > 65536) return 0;
    if (addr + len > USER_STACK_TOP) return 0;
    return 1;
}

/* P3-9 FIX: access_ok — range + mapping check.
 *
 * The old `valid_user_buf` only checked that [addr, addr+len) lay
 * below USER_LIMIT. It did NOT verify that every page in the range
 * was actually mapped in the caller's address space. If a user
 * program passed an unmapped pointer (NULL, a freed-mmap address,
 * or a stack guard zone), the kernel would #PF when dereferencing
 * it → kill the kernel or the user process with no diagnostic.
 *
 * access_ok walks every 4 KiB page in [addr, addr+len) and calls
 * mem_vmm_is_mapped on each. Returns 1 if all pages are mapped, 0
 * otherwise. Callers should treat 0 as -EINVAL.
 *
 * We also implement copy_from_user / copy_to_user — for now these
 * are direct memcpy (the page-walk above guarantees safety). Future
 * hardening could replace the memcpy with a byte-wise copy that
 * catches a #PF in the middle (e.g. if the page is unmapped between
 * the access_ok check and the copy under concurrent munmap). */
static int access_ok_read(u64 addr, u64 len) {
    if (!valid_user_buf(addr, len)) return 0;
    user_proc_t *proc = user_process_current();
    if (!proc || !proc->as) return 0;  /* no AS — fail closed */
    /* Walk every page that the buffer touches.
     * BUG-AUD-2a-001 FIX (P0): the walk now demands the USER flag on
     * the leaf PTE.  PRESENT-only accepted supervisor leaves, and the
     * user brk/mmap split of a copied kernel huge PDE exposes exactly
     * such leaves (kernel heap frames) inside the user window. */
    u64 start = addr & ~0xFFFULL;
    u64 end = addr + len;
    if (end < addr) return 0;  /* overflow */
    for (u64 a = start; a < end; a += 0x1000) {
        u64 phys;
        if (!mem_vmm_is_mapped_user(proc->as, a, 0, &phys)) return 0;
    }
    return 1;
}

/* access_ok for a NUL-terminated string in user memory. We can't
 * know len ahead of time, so we walk pages from addr until we either
 * find a NUL byte or hit USER_LIMIT / an unmapped page.
 * WP-10-tui: bounded to ACCESS_OK_STR_MAX_PAGES pages (64 KiB) so a
 * hostile unterminated string cannot pin the single CPU scanning the
 * whole user window with interrupts off (denial of service). Every
 * in-kernel caller passes paths/commands far below that bound. */
#define ACCESS_OK_STR_MAX_PAGES 16
static int access_ok_str(u64 addr) {
    if (!valid_user_ptr(addr)) return 0;
    user_proc_t *proc = user_process_current();
    if (!proc || !proc->as) return 0;
    u64 a = addr & ~0xFFFULL;
    for (u32 page = 0; page < ACCESS_OK_STR_MAX_PAGES && a < USER_LIMIT; page++) {
        u64 phys;
        /* BUG-AUD-2a-001 FIX (P0): same USER-flag fence as access_ok_read. */
        if (!mem_vmm_is_mapped_user(proc->as, a, 0, &phys)) return 0;
        /* Scan the page for a NUL byte. */
        const u8 *p = (const u8*)(a + (addr > a ? (addr - a) : 0));
        u64 scan_end = a + 0x1000;
        for (const u8 *q = p; q < (const u8*)scan_end; q++) {
            if (*q == 0) return 1;  /* found NUL — string is mapped */
        }
        a += 0x1000;
        addr = a;  /* subsequent pages start at offset 0 */
    }
    return 0;  /* no NUL within the bounded window */
}

/* copy_from_user: copy bytes from user VA to kernel buffer.
 * Returns 0 on success, -1 on failure (unmapped page mid-copy). */
static int copy_from_user(void *dst, u64 src, u64 len) {
    if (!access_ok_read(src, len)) return -1;
    memcpy(dst, (const void*)(uintptr_t)src, len);
    return 0;
}

/* copy_to_user: copy bytes from kernel buffer to user VA. */
static int copy_to_user(u64 dst, const void *src, u64 len) {
    if (!access_ok_read(dst, len)) return -1;  /* write needs same mapping */
    memcpy((void*)(uintptr_t)dst, src, len);
    return 0;
}

/* P5 fix: resolve a user-supplied path against the shell's cwd.
 * The VFS requires absolute paths (fs_vfs_normalize rejects paths not
 * starting with '/'). User programs like ush pass relative paths
 * (e.g. "test.txt") which the kernel must resolve against the cwd
 * before passing to fs_vfs_open/fs_vfs_stat/fs_vfs_readdir/etc.
 *
 * fspath_resolve_base prepends the process cwd to relative paths and normalizes
 * the result. We then copy the resolved absolute path into a kernel
 * buffer so subsequent VFS calls don't touch user memory.
 *
 * Returns:
 *   0 on success — `out` contains the resolved absolute path
 *  -1 on failure — path is NULL, unmapped, or too long */
static int resolve_user_path(u64 user_path, char *out, int out_len) {
    if (!access_ok_str(user_path)) return -1;
    /* First copy the user path into a local buffer. */
    char user_buf[256];
    {
        const char *p = (const char*)(uintptr_t)user_path;
        u64 n = 0;
        while (n < 255 && p[n] != '\0') n++;
        if (copy_from_user(user_buf, user_path, n + 1) != 0) return -1;
        user_buf[n] = 0;
    }
    /* BUG-0278 FIX (A2-14): resolve against the CALLER's per-process cwd
     * (copied in at fork, seeded from the kernel shell at spawn time,
     * changed only by this process's own chdir). The old code resolved
     * every relative path against the kernel shell's single global
     * g_cwd, so any process's chdir moved the path base of ALL
     * processes - relative opens/stat/mkdirs could land in a directory
     * the caller never selected. */
    user_proc_t *proc = user_process_current();
    if (proc) {
        if (fspath_resolve_base(proc->cwd, user_buf, out, out_len) < 0) return -1;
        return 0;
    }
    /* Defensive fallback (no current user process): kernel fallback
     * cwd (rescued WP-03 into core/lib/lib_fspath.c). */
    if (fspath_resolve(user_buf, out, out_len) < 0) return -1;
    return 0;
}

/* P3-12 placeholder — real implementation arrives in Batch 4.
 * Kept as a non-static stub so the table registration works.
 * The forward declaration is moved below sys_sigaction. */

/* ---- Pipe implementation ---- */
#define PIPE_BUF_SIZE 4096
#define MAX_PIPES 32

/* P3-15 FIX: Wait queue for pipe readers/writers.
 * Old code stored a single tid in `reader_waiting` / `writer_waiting`.
 * If two readers blocked on the same pipe, only the second's tid was
 * recorded — the first was never woken (lost forever, leaked the
 * thread slot, deadlocked the system under any 2-reader scenario).
 *
 * Now we use a small fixed-size array of tids. PIPE_WAIT_QUEUE_MAX
 * is the maximum number of threads that can block on one pipe end
 * simultaneously. 8 is plenty for typical pipelines (e.g. `a|b|c`
 * has at most 2 readers per pipe end). */
#define PIPE_WAIT_QUEUE_MAX 8
typedef struct {
    u8 buf[PIPE_BUF_SIZE];
    u32 read_pos;
    u32 write_pos;
    int in_use;
    int reader_count;
    int writer_count;
    /* P3-15: wait queues (arrays of tids, -1 = empty slot). */
    int reader_waiters[PIPE_WAIT_QUEUE_MAX];
    int writer_waiters[PIPE_WAIT_QUEUE_MAX];
} sys_pipe_t;

/* fix2: the pipe table moved from a 133 KiB static to a kmalloc'd
 * allocation (the linker's own advice): the kernel image had drifted
 * within a few KiB of the 0x400000 identity-window guard rail and the
 * fix2 work pushed it over. Pipes only exist after user processes run
 * (the syscall path), so the heap is always up by the time this is
 * needed. */
static sys_pipe_t *g_pipes = NULL;

static int pipes_ready(void) {
    if (g_pipes) return 0;
    g_pipes = (sys_pipe_t *)kmalloc(sizeof(sys_pipe_t) * MAX_PIPES);
    if (!g_pipes) return -1;
    memset(g_pipes, 0, sizeof(sys_pipe_t) * MAX_PIPES);
    return 0;
}

static sys_pipe_t *pipe_get(int pipe_id) {
    if (pipes_ready() != 0) return NULL;
    if (pipe_id < 1 || pipe_id > MAX_PIPES) return NULL;
    if (!g_pipes[pipe_id - 1].in_use) return NULL;
    return &g_pipes[pipe_id - 1];
}

static int pipe_alloc(void) {
    if (pipes_ready() != 0) return 0;
    for (int i = 0; i < MAX_PIPES; i++) {
        if (!g_pipes[i].in_use) {
            memset(&g_pipes[i], 0, sizeof(g_pipes[i]));
            g_pipes[i].in_use = 1;
            for (int j = 0; j < PIPE_WAIT_QUEUE_MAX; j++) {
                g_pipes[i].reader_waiters[j] = -1;
                g_pipes[i].writer_waiters[j] = -1;
            }
            return i + 1;
        }
    }
    return 0;
}

static u32 pipe_data_avail(sys_pipe_t *p) { return p->write_pos - p->read_pos; }
static u32 pipe_space_avail(sys_pipe_t *p) { return PIPE_BUF_SIZE - pipe_data_avail(p); }

/* P3-15: Wait-queue helpers. Add a tid to the queue (first free slot).
 * Wake-one: wake the FIRST waiter in queue order (FIFO). Wake-all:
 * wake every waiter (used when the pipe is closed). */
static void pipe_wait_add(int *queue, int tid) {
    for (int i = 0; i < PIPE_WAIT_QUEUE_MAX; i++) {
        if (queue[i] == -1) { queue[i] = tid; return; }
    }
    /* Queue full — caller will fall through to busy-loop. Should be
     * rare in practice (would require >8 threads blocked on one pipe). */
}
static void pipe_wait_remove(int *queue, int tid) {
    for (int i = 0; i < PIPE_WAIT_QUEUE_MAX; i++) {
        if (queue[i] == tid) { queue[i] = -1; return; }
    }
}
static void pipe_wake_one(int *queue) {
    for (int i = 0; i < PIPE_WAIT_QUEUE_MAX; i++) {
        if (queue[i] != -1) {
            core_kthread_wake(queue[i]);
            queue[i] = -1;
            return;
        }
    }
}
static void pipe_wake_all(int *queue) {
    for (int i = 0; i < PIPE_WAIT_QUEUE_MAX; i++) {
        if (queue[i] != -1) {
            core_kthread_wake(queue[i]);
            queue[i] = -1;
        }
    }
}

/* P3-11: Exposed pipe-close helper. Called from user_process_reap_resources
 * (defined in usermode.c) which can't see sys_pipe_t (file-local here).
 * kind: 2 = reader, 3 = writer. Decrements count and wakes any waiters. */
void pipe_close_fd(int pipe_id, int kind) {
    sys_pipe_t *p = pipe_get(pipe_id);
    if (!p) return;
    if (kind == 2) p->reader_count--;
    else           p->writer_count--;
    /* P3-15: wake ALL waiters on pipe close (data may now be readable
     * because writer_count==0, or writable because reader_count==0). */
    pipe_wake_all(p->reader_waiters);
    pipe_wake_all(p->writer_waiters);
    /* WP-fix-p2-p3-cleanup (found by the p2test pipe stress probe):
     * in_use was NEVER cleared, so every pipe() consumed one of the 32
     * slots forever - after 32 pipe()/close() cycles pipe_alloc()
     * returned 0 and every later pipeline in ush failed.  Both ends
     * gone (reader_count <= 0 && writer_count <= 0) means no fd table
     * entry references this pipe anymore: release the slot.  Waiters
     * were woken above and re-check the counts through their saved
     * pointer, so freeing here is safe. */
    if (p->reader_count <= 0 && p->writer_count <= 0)
        p->in_use = 0;
}

static int sys_proc_fd_alloc(user_proc_t *proc) {
    for (int i = 3; i < PROC_MAX_FDS; i++) {
        if (proc->fds[i].kind == 0) { proc->fds[i].kind = 1; return i; }
    }
    return -1;
}

/* ============================================================
 * ELF64 layouts + table-level validation gate (#8,
 * WP-fix-p2-p3-cleanup).  The typedefs used to live inside
 * sys_execve; they are promoted to file scope so the validation
 * helper below (and every exec mapping loop) can share them.
 * ============================================================ */
typedef struct __attribute__((packed)) {
    u8 ident[16]; u16 type; u16 machine; u32 version; u64 entry; u64 phoff;
    u64 shoff; u32 flags; u16 ehsize; u16 phentsize; u16 phnum;
    u16 shentsize; u16 shnum; u16 shstrndx;
} elf64_hdr_t;
typedef struct __attribute__((packed)) {
    u32 type; u32 flags; u64 offset; u64 vaddr; u64 paddr;
    u64 filesz; u64 memsz; u64 align;
} elf64_phdr_t;

/* #8 (WP-fix-p2-p3-cleanup): table-level ELF program-header
 * validation gate for sys_execve.  The P3-13/P3-14 checks in
 * core_usermode.c only guard the post-ld.so-switch path of
 * user_process_create; sys_execve's own mapping loops ran with ZERO
 * table validation, so a malformed image could push p_offset or
 * p_filesz past the blob end (kernel-heap OOB read copied into
 * USER-readable pages) or wrap p_vaddr + p_memsz into the kernel
 * window.  Gate every image (main, libfoo, ld.so) through here
 * BEFORE any field is trusted:
 *   - phentsize must match the struct (no misaligned iteration)
 *   - phnum sane (non-zero, <= 256)
 *   - phoff + phnum*phentsize <= size, overflow-checked
 *   - per PT_LOAD: offset+filesz <= size (OOB read guard),
 *     memsz >= filesz (BSS underflow guard), vaddr+memsz does not
 *     wrap, and vaddr stays below USER_LIMIT (kernel-space guard).
 * Returns 0 = table trustworthy, -1 = reject the exec. */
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
        if (ph[i].vaddr >= USER_LIMIT) return -1;       /* kernel space */
    }
    return 0;
}

/* #12 (WP-fix-p2-p3-cleanup): UTF-8-aware console chunking.  The
 * 512-byte cli windows in sys_write / sys_write2 emit each chunk as
 * an independent console_cn_puts_enc() decode with no cross-call
 * state, so a chunk boundary landing mid multi-byte sequence painted
 * the leading bytes as Latin-1 mojibake (frame buffer) once per ~171
 * hanzi.  This helper shrinks a NON-FINAL chunk back to the start of
 * the sequence that the boundary would have split, so every complete
 * glyph is emitted inside one cli window.  The FINAL chunk is never
 * shrunk: a sequence truncated by the caller's own buffer length is
 * invalid input and the decoder emits it raw either way. */
static u64 utf8_safe_chunk(const u8 *p, u64 remain, u64 want) {
    if (want > remain) want = remain;
    if (want == remain) return want;   /* final chunk: no boundary to fix */
    /* How many continuation bytes (10xxxxxx) end at the boundary? */
    u64 back = 0;
    while (back < 3 && back < want && (p[want - 1 - back] & 0xC0) == 0x80)
        back++;
    if (back == 0) return want;        /* boundary on a lead/ASCII byte */
    u8 lead = p[want - 1 - back];
    u64 need = 0;                      /* full sequence length */
    if      ((lead & 0xE0) == 0xC0) need = 2;
    else if ((lead & 0xF0) == 0xE0) need = 3;
    else if ((lead & 0xF8) == 0xF0) need = 4;
    /* No valid lead byte within 3 bytes: garbage, emit as-is. */
    if (need == 0) return want;
    /* Sequence bytes inside the chunk: back + 1 (the lead).  If the
     * sequence needs more than that, it crosses the boundary: cut at
     * the lead byte so the NEXT chunk carries it whole. */
    if (back + 1 < need) {
        u64 cut = want - (back + 1);
        if (cut == 0) return want;     /* pathological: emit raw */
        return cut;
    }
    return want;
}

/* ============================================================
 * SYS_GETPID / SYS_GETPPID / SYS_EXIT2
 * ============================================================ */
static u64 sys_getpid(u64 a1, u64 a2, u64 a3, u64 a4) {
    (void)a1;(void)a2;(void)a3;(void)a4;
    user_proc_t *p = user_process_current();
    return p ? (u64)p->pid : 0;
}

static u64 sys_getppid(u64 a1, u64 a2, u64 a3, u64 a4) {
    (void)a1;(void)a2;(void)a3;(void)a4;
    user_proc_t *p = user_process_current();
    return p ? (u64)p->ppid : 0;
}

static u64 sys_exit2(u64 code, u64 a2, u64 a3, u64 a4) {
    (void)a2;(void)a3;(void)a4;
    user_proc_t *p = user_process_current();
    if (p) {
        /* WP-08cd: Clear the L1-entry running flag ONLY when the ush
         * process itself exits (not when pipe children exit).
         * The ush process has no parent user process (parent_tid=0
         * because it was started from the kernel shell). Pipe children
         * have parent_tid = ush's tid (> 0), so they don't clear it. */
        /* BUG-0290: the flag is now volatile at its definition (it is
         * polled by the kernel shell's sti/hlt spin in another task);
         * this declaration must spell the same qualifier to stay
         * type-consistent with the definition (plain `extern int`
         * against a `volatile int` object is undefined behaviour). */
        extern volatile int g_l1_entry_running;
        extern volatile int g_l1_entry_pid;  /* 3.0.0-WP04: only the
         * launcher-recorded default app clears the flag (a kernel-
         * spawned job program must not "exit the shell") */
        if (p->pid == g_l1_entry_pid) {
            g_l1_entry_running = 0;
        }
        /* P3-11 FIX: Use the unified reaper so SIGKILL/exception/exit
         * all share the same cleanup logic (close fds + destroy AS). */
        user_process_reap_resources(p, (int)code);
        if (p->parent_tid > 0) core_kthread_wake(p->parent_tid);
    }
    task_t *t = core_kthread_current();
    if (t) t->state = TASK_EXITED;
    for (;;) core_kthread_block();
    return 0;
}

/* ============================================================
 * SYS_FORK (10) — true POSIX fork
 * ============================================================ */
static u64 sys_fork(u64 a1, u64 a2, u64 a3, u64 a4) {
    (void)a1;(void)a2;(void)a3;(void)a4;
    user_proc_t *parent = user_process_current();
    if (!parent) return (u64)-1;

    u64 *frame = user_get_current_frame();
    if (!frame) return (u64)-1;
    arch_irq_frame_t *f = (arch_irq_frame_t*)frame;

    /* WP-11b-fix2: the shared slot rule (user_process_alloc_slot) - a
     * dead-but-unwaited child keeps its slot while a free one exists. */
    int child_idx = user_process_alloc_slot();
    if (child_idx < 0) return (u64)-1;

    user_proc_t *child = &g_procs[child_idx];
    memset(child, 0, sizeof(*child));
    /* BUG-047 FIX: Use the global monotonic PID counter instead of
     * parent->pid * 100 + child_idx. The old formula could collide
     * with g_next_pid (e.g., if g_next_pid reaches 101, it would
     * collide with a child of pid=1). Now we use a shared counter
     * that guarantees uniqueness. */
    extern int g_next_pid;
    child->pid = g_next_pid++;
    child->ppid = parent->pid;
    child->alive = 1;
    child->parent_tid = parent->tid;
    child->brk = parent->brk;
    /* BUG-0274 FIX (A2-10): inherit the per-process allocator cursors.
     * The child's address space is a full deep copy of the parent's
     * (including mmap'd pages and dlopen'd .so images), but the old code
     * left mmap_base/next_solib_addr zeroed, so the child's first mmap
     * restarted at USER_MMAP_BASE and its first dlopen at USER_SOLIB_BASE
     * - on top of the inherited pages. map_user_pages overwrites PTEs
     * without freeing, so the inherited frames leaked and the inherited
     * data was silently replaced. POSIX fork clones the address space
     * AND its allocation state, so copy both cursors. */
    child->mmap_base = parent->mmap_base;
    child->next_solib_addr = parent->next_solib_addr;
    /* KI-WP11B-23 (WP-11b-fix3): inherit the mmap REGION TABLE with the
     * cursor.  The child's address space is a deep copy, so every page the
     * parent's table describes is mapped in the child too - but the table
     * itself used to stay empty (it was added by BUG-0281 after BUG-0274
     * made the cursors inherited).  In the child, munmap/mprotect on an
     * inherited page were then rejected as "not this process's range", while
     * the next mmap bumped past the very pages the absent entries should
     * have described.  POSIX fork clones the address space AND its
     * bookkeeping, so the table is copied like the cursors.  g6_test T2
     * (mprotect + munmap on the inherited page in the child, parent's page
     * unchanged) failed on the old kernel and passes with this copy. */
    memcpy(child->mmap_regions, parent->mmap_regions, sizeof(child->mmap_regions));
    /* BUG-0278 FIX (A2-14): fork inherits the parent's per-process cwd. */
    memcpy(child->cwd, parent->cwd, USER_CWD_LEN);
    strncpy(child->name, parent->name, 31);

    child->as = copy_user_address_space(parent->as);
    /* 2.2.0 wait4-vs-fork fix: a failed fork leaves a half-created
     * corpse entry (alive=0, waited=0, parent_tid = the LIVE parent).
     * POSIX never created this child, so the parent's later wait4 must
     * never collect it: detach it (-1 = no task can own it) instead of
     * leaving a collectable zombie for the same parent. */
    if (child->as == 0) { child->alive = 0; child->parent_tid = -1; return (u64)-1; }

    child->is_fork_child = 1;
    child->fork_rip = f->rip;
    child->fork_rsp = f->rsp;
    child->fork_rflags = f->rflags;
    child->fork_rax = 0;
    /* WP-08cd: Copy the full IRQ frame into proc struct.
     * The struct has 22 u64 fields (r15-rax, int_no, error_code, rip-ss). */
    {
        u64 *src = (u64*)frame;
        for (int i = 0; i < 22; i++)
            child->fork_regs[i] = src[i];
        /* Override rax to 0 (fork return value for child) */
        child->fork_regs[14] = 0;
    }

    for (int i = 0; i < NSIG; i++)
        child->sig_handlers[i] = parent->sig_handlers[i];

    for (int i = 0; i < PROC_MAX_FDS; i++) {
        child->fds[i] = parent->fds[i];
        if (child->fds[i].kind == 2) {
            sys_pipe_t *p = pipe_get(child->fds[i].pipe_id);
            if (p) p->reader_count++;
        } else if (child->fds[i].kind == 3) {
            sys_pipe_t *p = pipe_get(child->fds[i].pipe_id);
            if (p) p->writer_count++;
        } else if (child->fds[i].kind == 1) {
            /* BUG-0098 FIX (A2-5): the child shares the parent's VFS
             * open-file slot. Add a reference so a later close by EITHER
             * side only drops its own reference instead of destroying
             * the slot (which left the survivor with a dangling fd whose
             * reads failed and writes were silently lost). */
            fs_vfs_fd_addref(child->fds[i].fs_vfs_fd);
        }
    }

    child->tid = core_kthread_create(user_task_launcher, child, child->name, TASK_PRIO_DEFAULT);
    /* 2.2.0 wait4-vs-fork fix: same half-product corpse rule as the
     * address-space failure above - the task was never created, so the
     * entry must not be attributable to the living parent either. */
    if (child->tid < 0) { child->alive = 0; child->parent_tid = -1; return (u64)-1; }
    core_kthread_set_cr3(child->tid, child->as);
    /* Kernel-#UD root-cause fix (T1/T4/T6-collect crash investigation).
     * user_process_create sets task_t.rsp0 for exec-launched processes
     * (the BUG-029 TSS fix), but this fork path never did, so the forked
     * child's task kept rsp0 = 0. core_sched_switch_to skips the TSS
     * update when next->rsp0 == 0, which left the TSS pointing at the
     * PARENT's kernel-stack top. While the child ran in ring 3, every
     * interrupt then pushed its frame - and, if the tick's scheduler
     * switched away, the whole core_sched_tick -> core_sched_switch_to ->
     * arch_context_switch chain - onto the PARENT's kernel stack, saving
     * the child's rsp/rip there (observed live: child task rsp=0x643EE0
     * inside the parent's 0x63E000..0x644000 stack window). When the
     * parent later resumed, its stack slots had been overwritten by the
     * child's kernel activity, and the next `ret` popped child data
     * (&g_procs[1].fork_rsp / &g_procs[1].pid / &g_procs[1].sig_handlers
     * [10]+1 - the three #UD rip values captured in the crash dumps) as
     * a return address: kernel #UD inside g_procs[] right after a child
     * exits, in the T1 tri-generation fork, T4 post-signal exit2 and T6
     * collect configurations. The same stack-crossing is the pre-existing
     * baseline T2 freeze (silent corruption without the #UD). Set the
     * child's rsp0 exactly like the exec path does. */
    {
        task_t *ct = core_kthread_get_task(child->tid);
        if (ct) ct->rsp0 = (u64)(uintptr_t)ct->stack_base + ct->stack_size;
    }

    /* BUG-0042 FIX: inherit the parent's FPU/SSE state. The parent may
     * hold newer FPU data in the live registers than its task_t image
     * (which is only refreshed on switch-out), so fxsave the live state
     * first, then copy it into the child's task_t. The child therefore
     * observes the same FPU/SSE values the parent had at fork(), as a
     * real address-space clone must. */
    {
        task_t *pt = core_kthread_current();
        task_t *ct = core_kthread_get_task(child->tid);
        if (pt && ct) {
            __asm__ volatile("fxsave %0" : "=m"(pt->fpu_state) :: "memory");
            pt->fpu_saved = 1;
            memcpy(ct->fpu_state, pt->fpu_state, sizeof(ct->fpu_state));
            ct->fpu_saved = 1;
        }
    }

    return (u64)child->pid;
}

/* ============================================================
 * SYS_WAIT4 (12)
 * ============================================================ */
static u64 sys_wait4(u64 pid_arg, u64 status_ptr, u64 options, u64 a4) {
    (void)options;(void)a4;
    /* P3-10 FIX: validate status_ptr mapping BEFORE the wait loop.
     * Old code only checked valid_user_ptr (range), not mapping. If
     * the user passed an unmapped pointer, the kernel would #PF when
     * writing the exit code, killing the kernel (not the user). Now
     * we check up-front and reject unmapped pointers. */
    if (status_ptr != 0 && !access_ok_read(status_ptr, sizeof(int)))
        return (u64)-1;
    tid_t parent_tid = core_kthread_current_tid();
    for (;;) {
        int found_alive = 0;
        for (int i = 0; i < MAX_USER_PROCS; i++) {
            if (g_procs[i].parent_tid != parent_tid) continue;
            if (g_procs[i].pid == 0) continue;
            if ((i64)pid_arg > 0 && g_procs[i].pid != (pid_t)pid_arg) continue;
            if (!g_procs[i].alive && !g_procs[i].waited) {
                g_procs[i].waited = 1;
                if (status_ptr)
                    *(int*)(uintptr_t)status_ptr = g_procs[i].exit_code;
                /* BUG-0099 FIX (A2-6): stale-tid guard. The child EXITED,
                 * the scheduler may already have reaped its task slot
                 * (core_sched_reap_exited) and a NEW task may have been
                 * created with the same tid. Blindly calling
                 * core_kthread_destroy(g_procs[i].tid) then killed the
                 * innocent new tenant of that slot (its stack freed under
                 * it mid-run). Only destroy when the slot still holds an
                 * EXITED task; if it was already reaped or reused, there
                 * is nothing left to destroy. */
                task_t *t = core_kthread_get_task(g_procs[i].tid);
                if (t && t->state == TASK_EXITED)
                    core_kthread_destroy(g_procs[i].tid);
                return (u64)g_procs[i].pid;
            }
            if (g_procs[i].alive) found_alive = 1;
        }
        if (!found_alive) return (u64)-1;
        core_kthread_block();
    }
}

static u64 sys_kill(u64 pid_arg, u64 sig, u64 a3, u64 a4) {
    (void)a3;(void)a4;
    /* WP-11b-fix5 (WP-03-P3-01): distinct machine-readable codes, in
     * the oc_errno.h vocabulary: an illegal signal, a protected process
     * and an unknown pid no longer share one -1. */
    if (sig >= NSIG) return (u64)-OC_EINVAL;
    for (int i = 0; i < MAX_USER_PROCS; i++) {
        if (g_procs[i].alive && g_procs[i].pid == (pid_t)pid_arg) {
            /* 3.0.0-WP03 G4: process protection layer 1 - the OCIRE
             * log agent (ocire_guard) cannot be signalled or killed
             * from ring 3, whatever the signal number.  The recovery
             * side's eyes stay alive by design; only a full OCOS
             * reboot (or the OCIRE supervisor) ends it. */
            if (g_procs[i].ocire_guard) {
                klog_write(KLOG_WARN, "kill",
                           "kill pid=%d refused: ocire_guard process",
                           (int)(pid_t)pid_arg);
                return (u64)-OC_EPERM;
            }
            /* BUG-0277 FIX follow-up: resolve self-kill BEFORE the reap
             * clears g_procs[i].alive - user_process_current() only
             * returns LIVE entries, so a post-reap comparison always
             * misses and the kill returns into a destroyed AS. */
            int is_self = (user_process_current() == &g_procs[i]);
            if (sig == SIGKILL) {
                /* P3-11 FIX: Old code just set alive=0 + TASK_EXITED,
                 * leaking the entire PML4/PDPT/PD0/PT (~3-4 pages per
                 * kill) AND leaving any open pipe fds dangling (the
                 * reader_count/writer_count never decremented, so a
                 * blocked peer would block forever). Now we call the
                 * unified reaper — same path as sys_exit2.
                 *
                 * BUG #5 FIX (P1, WP-fix-critical-security): the order
                 * used to be reap-then-exit-mark.  Between the AS
                 * destruction and the EXITED marking, a timer tick
                 * could still schedule the victim (it sat in the
                 * ready queue with a live tid) onto its FREED CR3 -
                 * garbage execution / kernel crash under fork+kill
                 * pressure.  Mark EXITED and dequeue FIRST (wake()
                 * only transitions BLOCKED->READY, so the dead task
                 * can never be re-queued), THEN reap the resources. */
                core_sched_task_exited(g_procs[i].tid);
                user_process_reap_resources(&g_procs[i], 128 + (int)sig);
                if (g_procs[i].parent_tid > 0) core_kthread_wake(g_procs[i].parent_tid);
                if (is_self) {
                    task_t *t = core_kthread_current();
                    if (t) t->state = TASK_EXITED;
                    for (;;) core_kthread_block();
                }
                return 0;
            }
            g_procs[i].pending_signal = (int)sig;
            if (g_procs[i].sig_handlers[sig] == NULL) {
                /* Default action terminates the process — use reaper.
                 * BUG #5 FIX: same reorder as the SIGKILL branch -
                 * dequeue + mark EXITED before the AS is destroyed. */
                core_sched_task_exited(g_procs[i].tid);
                user_process_reap_resources(&g_procs[i], 128 + (int)sig);
                if (g_procs[i].parent_tid > 0) core_kthread_wake(g_procs[i].parent_tid);
                if (is_self) {
                    /* Same self-kill rule as the SIGKILL path above:
                     * default action on the CALLING task (raise() to
                     * self with no handler) must never return to user
                     * mode — see the BUG-0277 follow-up comment. */
                    task_t *t = core_kthread_current();
                    if (t) t->state = TASK_EXITED;
                    for (;;) core_kthread_block();
                }
            }
            return 0;
        }
    }
    return (u64)-OC_ESRCH;
}

static u64 sys_pipe(u64 pipefd_ptr, u64 a2, u64 a3, u64 a4) {
    (void)a2;(void)a3;(void)a4;
    /* P3-9 FIX: validate pipefd_ptr is mapped (was only range-check). */
    if (!access_ok_read(pipefd_ptr, sizeof(int) * 2)) return (u64)-1;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    int pipe_id = pipe_alloc();
    if (pipe_id == 0) return (u64)-1;
    int read_fd = sys_proc_fd_alloc(proc);
    if (read_fd < 0) { g_pipes[pipe_id-1].in_use = 0; return (u64)-1; }
    proc->fds[read_fd].kind = 2;
    proc->fds[read_fd].pipe_id = pipe_id;
    int write_fd = sys_proc_fd_alloc(proc);
    if (write_fd < 0) { proc->fds[read_fd].kind = 0; g_pipes[pipe_id-1].in_use = 0; return (u64)-1; }
    proc->fds[write_fd].kind = 3;
    proc->fds[write_fd].pipe_id = pipe_id;
    sys_pipe_t *p = pipe_get(pipe_id);
    if (p) { p->reader_count = 1; p->writer_count = 1; }
    int *pipefd = (int*)(uintptr_t)pipefd_ptr;
    pipefd[0] = read_fd;
    pipefd[1] = write_fd;
    return 0;
}

#define SYSREAD_KEY_POLL_MS 20   /* stdin wake period, ms (timed block) */

static u64 sys_read(u64 fd, u64 buf, u64 count, u64 a4) {
    (void)a4;
    /* #14 (WP-fix-p2-p3-cleanup): POSIX - read(fd, buf, 0) returns 0
     * immediately: no blocking, no buffer touch, no key consumed.  The
     * old stdin loop wrote ub[0] BEFORE checking got >= count, so a
     * zero-length read still swallowed one keystroke and stored 1 byte
     * (a page-boundary buffer then took a spurious fault). */
    if (count == 0) return 0;
    /* P3-9 FIX: verify buffer is mapped (was only range-check). */
    if (!access_ok_read(buf, count)) return (u64)-1;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    if (fd >= PROC_MAX_FDS) return (u64)-1;
    sys_proc_fd_t *pfd = &proc->fds[fd];
    /* BUG-0090 FIX completion (A16-3): stdin (fd 0) is the console
     * keyboard. POSIX stdio semantics: read(0,...) blocks until at
     * least one byte is available from the keyboard queue, then drains
     * the queue (up to count). Before this, kind-0 reads returned -1,
     * so a stdin-reading builtin (bare `cat`) exited immediately after
     * a `cat < file` redirect instead of waiting on the keyboard. */
    if (pfd->kind == 0) {
        u8 *ub = (u8*)(uintptr_t)buf;
        u64 got = 0;
        for (;;) {
            /* WP-11b-fix5 (WP-03-P2-02): a timed block instead of the bare
             * sti;hlt park. The queue is polled first - a queued key is
             * returned at once - and an empty queue blocks the task on
             * the scheduler until a one-shot timer wakes it 20 ms later
             * (core_kthread_sleep_ms; blocking on this syscall frame is
             * the same primitive the pipe reads of sys_read use). The
             * bare park could freeze a task that was preempted mid-halt
             * (resumed onto hlt with IF=0, see pwr_cmd_sleep); it stays
             * only as the fallback of a full timer table - ONE asm block,
             * so the pair cannot be split by a scheduling point. */
            int k = driver_input_keyboard_getch();
            if (k < 0) {
                if (core_kthread_sleep_ms(SYSREAD_KEY_POLL_MS) != 0)
                    __asm__ volatile("sti; hlt" ::: "memory");
                continue;
            }
            if (k == 0x04) {           /* Ctrl-D = EOF, POSIX tty rule */
                if (got == 0) return 0;
                break;
            }
            if (k == '\r') k = '\n';   /* Enter arrives as CR from the PS/2 layer */
            ub[got++] = (u8)k;
            if (k == '\n' || got >= count) break;
        }
        return got;
    }
    if (pfd->kind == 1) {
        /* Same DMA-address rule as sys_write above: the file system hands
         * this buffer to the block driver, which gives it to the device as a
         * physical address, but `buf` is a ring-3 virtual address in a process
         * with its own page tables.  Read into a kernel identity-mapped bounce
         * buffer and copy the result back, so every file system reads correctly. */
        if (count == 0) return 0;
        u8 *kbuf = (u8 *)kmalloc((u32)count);
        if (!kbuf) return (u64)-1;
        u64 rrc = (u64)fs_vfs_read(pfd->fs_vfs_fd, kbuf, (int)count);
        if ((long)rrc > 0) memcpy((void*)(uintptr_t)buf, kbuf, (u32)rrc);
        kfree(kbuf);
        return rrc;
    }
    if (pfd->kind == 2) {
        sys_pipe_t *p = pipe_get(pfd->pipe_id);
        if (!p) return (u64)-1;
        /* BUG-0100 FIX (A2-7): lost-wakeup race. The old code checked
         * pipe_data_avail() OUTSIDE any critical section, then added
         * itself to the wait queue and blocked. A timer preemption (or
         * simply the writer running on the next slice) between the
         * check and the enqueue let the writer fill the pipe and call
         * pipe_wake_one() while reader_waiters was still empty: the
         * wake was lost, we then enqueued and blocked forever with
         * data already sitting in the buffer. Check + enqueue + block
         * are now one cli-atomic window; the writer can only run
         * before (its wake is then harmless, the recheck sees data)
         * or after (its wake finds us queued). core_kthread_block()
         * saves our (IF=0) rflags at the switch-out, so after wake we
         * re-enable IF explicitly before touching shared state again. */
        u64 irq_flags;
        for (;;) {
            __asm__ volatile("pushfq; popq %0; cli" : "=r"(irq_flags));
            if (pipe_data_avail(p) > 0) break;   /* #9: stay cli-atomic through the copy */
            if (p->writer_count == 0) {
                if (irq_flags & 0x200) __asm__ volatile("sti");
                return 0;  /* EOF: all writers gone */
            }
            /* P3-15: add to wait queue (FIFO), not single slot. */
            int my_tid = core_kthread_current_tid();
            pipe_wait_add(p->reader_waiters, my_tid);
            core_kthread_block();
            pipe_wait_remove(p->reader_waiters, my_tid);
            if (irq_flags & 0x200) __asm__ volatile("sti");
        }
        /* #9 (WP-fix-p2-p3-cleanup): the data-plane race.  The old code
         * re-enabled interrupts between the wait loop and the copy, so
         * two readers (fork/dup makes that legal) could both compute
         * avail from the same read_pos, get the SAME bytes (duplicate
         * delivery), then both advance read_pos past write_pos -
         * pipe_data_avail (u32 write_pos - read_pos) underflowed to
         * ~4 GiB and every later read on this pipe returned ring-buffer
         * garbage.  The avail check + copy + read_pos writeback are now
         * ONE cli-atomic window (the copy is <= 4 KiB, the window is
         * short); wake + return happen after the flags are restored. */
        {
            u32 avail = pipe_data_avail(p);
            if (avail > count) avail = (u32)count;
            u8 *dst = (u8*)(uintptr_t)buf;
            for (u32 i = 0; i < avail; i++)
                dst[i] = p->buf[(p->read_pos + i) % PIPE_BUF_SIZE];
            p->read_pos += avail;
            if (irq_flags & 0x200) __asm__ volatile("sti");
            /* P3-15: wake ONE writer (not just one specific tid). */
            pipe_wake_one(p->writer_waiters);
            return (u64)avail;
        }
    }
    return (u64)-1;
}

static u64 sys_write(u64 fd, u64 buf, u64 len, u64 a4) {
    (void)a4;
    /* P3-9 FIX: verify buffer is mapped (was only range-check).
     * If no current proc (early debug path), still need range-check only. */
    if (!valid_user_buf(buf, len)) return (u64)-1;
    user_proc_t *proc = user_process_current();
    if (!proc) {
        /* WP06g1 fix (system-side mojibake root cause A): route the
         * early console fallback through the UTF-8 wide decoder - the
         * old byte-at-a-time stock putc painted every byte of a
         * multi-byte CJK glyph as its own Latin-1 cell (three solid
         * blocks per hanzi). ASCII output is byte-identical (the cn
         * path passes < 0x80 straight to the stock putc). */
        /* 4.3: through the cross-write UTF-8 TTY so a per-byte
         * echo stream renders complete glyphs (see core_tty_utf8.c) */
        core_tty_utf8_write((const u8*)(uintptr_t)buf, (u32)len);
        return len;
    }
    /* P3-9: for the actual write path, mapping is required. */
    if (!access_ok_read(buf, len)) return (u64)-1;
    /* P2-10 FIX: do NOT hardcode fd 1/2 to console. A user process can
     * redirect stdout/stderr via dup2 (e.g. `cmd > file` runs in ush:
     * sys_dup2(fs_vfs_fd, 1)). The old code unconditionally wrote to the
     * console for fd==1 or fd==2, bypassing the fd table and breaking
     * output redirection. Now we consult the fd table first, and only
     * fall back to the console if the fd slot is genuinely empty. */
    if (fd < PROC_MAX_FDS) {
        sys_proc_fd_t *pfd = &proc->fds[fd];
        if (pfd->kind == 1) {
            /* The buffer is a ring-3 virtual address and the process owns its
             * page tables (core_usermode.c enters ring 3 with mov %cr3), so
             * the address is NOT the physical address.  Block drivers hand
             * the buffer straight to the device as a DMA address, so a file
             * system writing a user buffer directly made virtio DMA read from
             * the wrong physical page: multi-block copies landed as zeros on
             * disk while the file size and extents stayed correct.  Bounce
             * through a kernel-owned identity-mapped buffer (the kernel heap
             * is identity mapped) so every file system is fixed in one place. */
            if (len == 0) return 0;
            u8 *kbuf = (u8 *)kmalloc((u32)len);
            if (!kbuf) return (u64)-1;
            memcpy(kbuf, (const void*)(uintptr_t)buf, (u32)len);
            u64 wrc = (u64)fs_vfs_write(pfd->fs_vfs_fd, kbuf, (int)len);
            kfree(kbuf);
            return wrc;
        }
        if (pfd->kind == 3) {
            sys_pipe_t *p = pipe_get(pfd->pipe_id);
            if (!p) return (u64)-1;
            u32 remaining = (u32)len;
            u64 total_written = 0;
            const u8 *src = (const u8*)(uintptr_t)buf;
            u64 irq_flags;
            while (remaining > 0) {
                /* BUG-0100 FIX (A2-7): writer-side lost-wakeup race,
                 * mirror of the sys_read fix below/above: the old code
                 * checked pipe_space_avail() un-protected, then
                 * enqueued and blocked - a reader draining and waking
                 * in that window lost the wake and the writer slept
                 * with room already available. Check + enqueue + block
                 * are now one cli-atomic window. */
                __asm__ volatile("pushfq; popq %0; cli" : "=r"(irq_flags));
                while (pipe_space_avail(p) == 0) {
                    /* P6 fix: old code returned -1 when reader_count == 0,
                     * losing data. This caused the ush pipe race: the
                     * producer child (echo) would write to the pipe while
                     * the consumer child (cat) hadn't been scheduled yet.
                     * If reader_count was 0 (race with close), the write
                     * failed and the data was lost forever.
                     *
                     * Fix: only fail if the buffer is full AND reader_count
                     * is 0 (no one will ever read the data). If there's
                     * space in the buffer, write the data even with 0
                     * readers — a future reader (forked later by the
                     * parent) will find it. */
                    if (p->reader_count == 0) {
                        /* Buffer is full and no readers. In POSIX this
                         * would be SIGPIPE/EPIPE. We return what we've
                         * written so far (or -1 if nothing). */
                        if (irq_flags & 0x200) __asm__ volatile("sti");
                        return total_written > 0 ? total_written : (u64)-1;
                    }
                    /* P3-15: wait queue (FIFO), not single slot. */
                    int my_tid = core_kthread_current_tid();
                    pipe_wait_add(p->writer_waiters, my_tid);
                    core_kthread_block();
                    pipe_wait_remove(p->writer_waiters, my_tid);
                    /* BUG-0100 FIX: woken inside the cli window - the
                     * block saved IF=0 (BUG-0103 restores it exactly),
                     * re-enable before the space recheck loops. */
                    if (irq_flags & 0x200) __asm__ volatile("sti");
                }
                /* #9 (WP-fix-p2-p3-cleanup): the writer-side data race.
                 * The old code re-enabled interrupts right here, BEFORE
                 * the copy: two writers could both see the same free
                 * space and interleave overwrites, and both advance
                 * write_pos - skewing it past the real data.  The space
                 * check + copy + write_pos writeback are now ONE
                 * cli-atomic window (mirror of the sys_read fix); the
                 * wake happens after the flags are restored. */
                u32 space = pipe_space_avail(p);
                u32 to_write = remaining < space ? remaining : space;
                for (u32 i = 0; i < to_write; i++)
                    p->buf[(p->write_pos + i) % PIPE_BUF_SIZE] = src[total_written + i];
                p->write_pos += to_write;
                total_written += to_write;
                remaining -= to_write;
                if (irq_flags & 0x200) __asm__ volatile("sti");
                /* P3-15: wake ONE reader (FIFO). */
                pipe_wake_one(p->reader_waiters);
            }
            return total_written;
        }
    }
    /* fd not pointing to a real file/pipe. For the conventional
     * "stdout/stderr" fds 1 and 2, fall back to the console.
     * WP-09-FIX BUG-023: emit the whole write atomically (cli window,
     * capped at 512 bytes per chunk) so concurrent user processes cannot
     * interleave character-by-character on the serial console
     * ("parent: pid= 3 ppid=0 child=4child: pid= 4 ppid=3").
     * WP06g1 fix (system-side mojibake root cause A): each chunk now
     * flows through the UTF-8 wide decoder instead of the byte-at-a-
     * time stock putc - a multi-byte CJK glyph renders as ONE 16px
     * glyph (2 cells) instead of one Latin-1 block per byte.  ASCII
     * stays byte-identical: the cn path passes < 0x80 straight to the
     * stock putc, and invalid bytes are emitted raw exactly as the
     * old loop did (console_cn_puts_enc's error branch).  The chunk
     * boundaries can split a UTF-8 sequence, but the cli window keeps
     * the stream contiguous - no foreign output lands between the
     * pieces, so every UTF-8 terminal still decodes the full write
     * correctly. */
    if (fd == 1 || fd == 2) {
        const char *p = (const char*)(uintptr_t)buf;
        u64 done = 0;
        while (done < len) {
            /* #12 (WP-fix-p2-p3-cleanup): shrink the chunk to a UTF-8
             * sequence boundary (look back at most 3 bytes) so a CJK
             * glyph is never split across two cli windows - each chunk
             * is decoded independently by console_cn_puts_enc, and the
             * split halves used to paint as Latin-1 mojibake on the
             * frame buffer. */
            u64 chunk = utf8_safe_chunk((const u8*)(p + done), len - done, 512);
            u64 eflags;
            __asm__ volatile("pushfq; popq %0; cli" : "=r"(eflags));
            /* 4.3: the TTY carries an incomplete tail across the
             * cli windows - the per-byte echo writes of the ush line
             * editor complete their glyphs here instead of painting
             * one raw Latin-1 block per byte */
            core_tty_utf8_write((const u8*)(uintptr_t)(p + done),
                                (u32)chunk);
            __asm__ volatile("pushq %0; popfq" : : "r"(eflags));
            done += chunk;
        }
        return len;
    }
    return (u64)-1;
}

static u64 sys_dup(u64 fd, u64 a2, u64 a3, u64 a4) {
    (void)a2;(void)a3;(void)a4;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    if (fd >= PROC_MAX_FDS) return (u64)-1;
    sys_proc_fd_t *pfd = &proc->fds[fd];
    int new_fd = sys_proc_fd_alloc(proc);
    if (new_fd < 0) return (u64)-1;
    /* BUG-0090 FIX completion (A16-3): fd 0/1/2 start as kind-0 console
     * placeholders, but POSIX shells MUST be able to dup/dup2 them to
     * save and restore stdio across a redirect (ush does exactly that).
     * A kind-0 dup just clones the placeholder: no pipe refcount, no VFS
     * refcount, nothing to release on close. Returning -1 here made every
     * ush redirect PERMANENTLY re-bind fd 1 to the redirect file (the
     * save failed, so the restore was skipped) — console output of the
     * whole session then went into that file. */
    if (pfd->kind == 0) {
        memset(&proc->fds[new_fd], 0, sizeof(proc->fds[new_fd]));
        proc->fds[new_fd].kind = 0;
        return (u64)new_fd;
    }
    proc->fds[new_fd] = *pfd;
    if (pfd->kind == 2) { sys_pipe_t *p = pipe_get(pfd->pipe_id); if (p) p->reader_count++; }
    else if (pfd->kind == 3) { sys_pipe_t *p = pipe_get(pfd->pipe_id); if (p) p->writer_count++; }
    else if (pfd->kind == 1) {
        /* BUG-0098 FIX (A2-5): dup shares the open file - add a
         * reference so the two fds close independently. */
        fs_vfs_fd_addref(pfd->fs_vfs_fd);
    }
    return (u64)new_fd;
}

static u64 sys_dup2(u64 oldfd, u64 newfd, u64 a3, u64 a4) {
    (void)a3;(void)a4;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    if (oldfd >= PROC_MAX_FDS || newfd >= PROC_MAX_FDS) return (u64)-1;
    sys_proc_fd_t *pfd = &proc->fds[oldfd];
    /* BUG-0090 FIX completion (A16-3): kind-0 (console) sources are
     * valid dup2 sources — restoring stdio after a redirect dup2's a
     * saved kind-0 console placeholder back over the redirected slot. */
    if (pfd->kind == 0) {
        if (oldfd == newfd) return (u64)newfd;
        if (proc->fds[newfd].kind != 0) {
            if (proc->fds[newfd].kind == 2) { sys_pipe_t *p = pipe_get(proc->fds[newfd].pipe_id); if (p) p->reader_count--; }
            else if (proc->fds[newfd].kind == 3) { sys_pipe_t *p = pipe_get(proc->fds[newfd].pipe_id); if (p) p->writer_count--; }
            else if (proc->fds[newfd].kind == 1) {
                fs_vfs_close(proc->fds[newfd].fs_vfs_fd);
            }
        }
        memset(&proc->fds[newfd], 0, sizeof(proc->fds[newfd]));
        proc->fds[newfd].kind = 0;
        return (u64)newfd;
    }
    if (oldfd == newfd) return (u64)newfd;
    if (proc->fds[newfd].kind != 0) {
        if (proc->fds[newfd].kind == 2) { sys_pipe_t *p = pipe_get(proc->fds[newfd].pipe_id); if (p) p->reader_count--; }
        else if (proc->fds[newfd].kind == 3) { sys_pipe_t *p = pipe_get(proc->fds[newfd].pipe_id); if (p) p->writer_count--; }
        else if (proc->fds[newfd].kind == 1) {
            /* BUG-0098 FIX (A2-5): the overwritten target's reference to
             * its open file goes away with the overwrite - release it via
             * fs_vfs_close, which now only drops the reference (the slot
             * itself survives while any other holder keeps one). The old
             * code leaked the slot outright here. */
            fs_vfs_close(proc->fds[newfd].fs_vfs_fd);
        }
        proc->fds[newfd].kind = 0;
    }
    proc->fds[newfd] = *pfd;
    if (pfd->kind == 2) { sys_pipe_t *p = pipe_get(pfd->pipe_id); if (p) p->reader_count++; }
    else if (pfd->kind == 3) { sys_pipe_t *p = pipe_get(pfd->pipe_id); if (p) p->writer_count++; }
    else if (pfd->kind == 1) {
        /* BUG-0098 FIX (A2-5): dup2 shares the open file - add a
         * reference so oldfd and newfd close independently. */
        fs_vfs_fd_addref(pfd->fs_vfs_fd);
    }
    return (u64)newfd;
}

/* BUG-0281 (A2-9) FIX: mmap window region-table helpers. Regions are
 * non-overlapping by construction (mmap refuses overlaps), so coverage
 * and overlap tests reduce to interval arithmetic over the table. All
 * of these run on the CALLER'S OWN process table - "foreign" here means
 * a window range this process never mapped, which is exactly what the
 * teardown calls must refuse instead of silently ignoring. */
static int mmap_regions_overlaps(user_proc_t *p, u64 s, u64 e) {
    for (int i = 0; i < PROC_MAX_MMAP_REGIONS; i++) {
        if (p->mmap_regions[i].start == 0) continue;
        u64 rs = p->mmap_regions[i].start;
        u64 re = rs + p->mmap_regions[i].pages * 0x1000;
        if (s < re && rs < e) return 1;
    }
    return 0;
}

/* 1 = every page of [s, e) lies inside some region of p. */
static int mmap_regions_covered(user_proc_t *p, u64 s, u64 e) {
    u64 covered = 0;
    for (int i = 0; i < PROC_MAX_MMAP_REGIONS; i++) {
        if (p->mmap_regions[i].start == 0) continue;
        u64 rs = p->mmap_regions[i].start;
        u64 re = rs + p->mmap_regions[i].pages * 0x1000;
        u64 os = s > rs ? s : rs;
        u64 oe = e < re ? e : re;
        if (oe > os) covered += oe - os;
    }
    return covered == e - s;
}

/* Carve [s, e) out of the region table: edge overlap trims a region,
 * an interior range splits it into two survivors. Returns -1 (without
 * touching anything) when a split would need a free slot and the table
 * is full, so callers can reject BEFORE unmapping any PTE. */
static int mmap_regions_carve(user_proc_t *p, u64 s, u64 e) {
    int splits_needed = 0;
    for (int i = 0; i < PROC_MAX_MMAP_REGIONS; i++) {
        if (p->mmap_regions[i].start == 0) continue;
        u64 rs = p->mmap_regions[i].start;
        u64 re = rs + p->mmap_regions[i].pages * 0x1000;
        if (rs < s && e < re) splits_needed++;  /* interior: 2 survivors */
    }
    int free_slots = 0;
    for (int i = 0; i < PROC_MAX_MMAP_REGIONS; i++)
        if (p->mmap_regions[i].start == 0) free_slots++;
    if (splits_needed > free_slots) return -1;

    for (int i = 0; i < PROC_MAX_MMAP_REGIONS; i++) {
        if (p->mmap_regions[i].start == 0) continue;
        u64 rs = p->mmap_regions[i].start;
        u64 re = rs + p->mmap_regions[i].pages * 0x1000;
        if (re <= s || rs >= e) continue;         /* untouched */
        if (rs >= s && re <= e) {                  /* fully removed */
            p->mmap_regions[i].start = 0;
            p->mmap_regions[i].pages = 0;
            continue;
        }
        if (rs < s) {                              /* keep left survivor */
            p->mmap_regions[i].pages = (s - rs) / 0x1000;
            if (e < re) {                          /* + right survivor */
                for (int j = 0; j < PROC_MAX_MMAP_REGIONS; j++) {
                    if (p->mmap_regions[j].start != 0) continue;
                    p->mmap_regions[j].start = e;
                    p->mmap_regions[j].pages = (re - e) / 0x1000;
                    break;
                }
            }
        } else {                                   /* keep right survivor */
            u64 npages = (re - e) / 0x1000;
            p->mmap_regions[i].start = e;
            p->mmap_regions[i].pages = npages;
        }
    }
    return 0;
}

static u64 sys_mem_mmap(u64 addr, u64 length, u64 prot, u64 a4) {
    /* BUG-0281 (A2-9) FIX: the old implementation threw away addr and
     * prot ((void)addr;(void)prot;) and always mapped PRESENT|WRITE|USER:
     * MAP_FIXED, PROT_NONE and read-only were silently upgraded to RW.
     * Now:
     *   - prot is honoured and validated (bits outside PROT_READ|WRITE|
     *     EXEC are rejected; PROT_NONE maps the frames PRESENT but
     *     WITHOUT the USER bit, so ring 3 faults on any access while
     *     the PTE stays reclaimable by munmap/mprotect);
     *   - a non-zero addr is a real hint: page-aligned and inside the
     *     window, or the call is rejected - never silently redirected;
     *   - the allocation is bounded by the SAME window end that munmap
     *     and mprotect enforce (USER_MMAP_WINDOW_END, just below the
     *     user stack), so a mapping can no longer grow past the reach
     *     of its own teardown syscalls;
     *   - the region is recorded in proc->mmap_regions, which is what
     *     munmap/mprotect use to verify ownership (a fork child keeps
     *     the copied pages but restarts with an empty table, matching
     *     sys_fork's documented non-inheritance of mmap_base - A2-10
     *     domain).
     * a4 (flags) is accepted-and-identical by design: this kernel has a
     * single anonymous mapping type, MAP_SHARED/MAP_PRIVATE have the
     * same semantics here (documented; no other flag bits exist). */
    (void)a4;
    if (length == 0) return (u64)-1;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    /* P3-6 FIX: sanity cap (unchanged); the window bound below is the
     * real limit. */
    if (length > 0x40000000ULL) return (u64)-1;  /* 1 GiB sanity cap */
    if (prot & ~7ULL) return (u64)-1;  /* PROT_* mask is 0..7 */
    u64 pages = (length + 0xFFF) / 0x1000;
    u64 map_flags = VMM_FLAG_PRESENT | VMM_FLAG_USER;
    if (prot & 2) map_flags |= VMM_FLAG_WRITE;
    if (!(prot & 4)) map_flags |= VMM_FLAG_NOEXEC;
    if (!(prot & 1)) map_flags &= ~VMM_FLAG_USER;  /* PROT_NONE */
    u64 base;
    if (addr == 0) {
        /* BUG-010 FIX: per-process bump allocator (see original note). */
        if (proc->mmap_base == 0) proc->mmap_base = USER_MMAP_BASE;
        base = proc->mmap_base;
    } else {
        /* BUG-0281: addr is a real hint now - page-aligned and inside
         * the mmap window, or rejected. */
        if (addr & 0xFFF) return (u64)-1;
        if (addr < USER_MMAP_BASE) return (u64)-1;
        base = addr;
    }
    /* BUG-0281: the whole [base, base+span) range must sit inside the
     * ONE window [USER_MMAP_BASE, USER_MMAP_WINDOW_END) that munmap and
     * mprotect enforce - a mapping above the window end would be
     * unreachable by its own teardown syscalls (the exact A2-9
     * inconsistency). The base>END case must be tested explicitly:
     * USER_MMAP_WINDOW_END - base would wrap around in unsigned
     * arithmetic and silently pass the pages check. base == END is
     * rejected by the pages check (any length needs >= 1 page). */
    if (base < USER_MMAP_BASE ||
        base > USER_MMAP_WINDOW_END ||
        pages > (USER_MMAP_WINDOW_END - base) / 0x1000) return (u64)-1;
    u64 span = pages * 0x1000;
    /* Refuse to overlap a region this process already owns (a silent
     * overwrite would leak the old frames and replace live data), and
     * refuse when the region table is full - both checks happen BEFORE
     * any frame is allocated. */
    if (mmap_regions_overlaps(proc, base, base + span)) return (u64)-1;
    int slot = -1;
    for (int i = 0; i < PROC_MAX_MMAP_REGIONS; i++) {
        if (proc->mmap_regions[i].start == 0) { slot = i; break; }
    }
    if (slot < 0) return (u64)-1;
    u64 result = base;
    u64 mapped = 0;  /* P3-5: track how many we successfully mapped */
    for (u64 i = 0; i < pages; i++) {
        u64 phys = mem_pmm_alloc_frame();
        if (phys == 0) {
            /* P3-5 FIX: Partial-failure cleanup (unchanged). */
            for (u64 j = 0; j < mapped; j++) {
                u64 old_pte = mem_vmm_unmap_page(proc->as, base + j * 0x1000);
                if (old_pte & VMM_FLAG_PRESENT) {
                    u64 p = old_pte & 0x000FFFFFFFFFF000ULL;
                    if (p != 0) mem_pmm_free_frame(p);
                }
            }
            return (u64)-1;
        }
        mem_vmm_map_page(proc->as, base + i * 0x1000, phys, map_flags);
        memset((void*)phys, 0, 0x1000);
        mapped++;
    }
    proc->mmap_regions[slot].start = base;
    proc->mmap_regions[slot].pages = pages;
    /* Bump only moves forward: past anonymous allocations, and past a
     * successful hint range so a later bump can never collide with it. */
    if (addr == 0 || base + span > proc->mmap_base)
        proc->mmap_base = base + span;
    return result;
}

/* BUG-003 FIX (P0): Validate that the target address range lies within
 * user-accessible virtual memory (USER_BRK_BASE .. USER_MMAP_BASE+LIMIT)
 * BEFORE modifying PTEs. Without this check, a malicious or buggy user
 * program could call sys_mem_munmap on a kernel address (e.g., 0x100000)
 * and unmap kernel pages — the kernel would then triple-fault on the
 * next access to that address, or worse, the freed frames could be
 * reused by a subsequent mmap, giving the user program read/write
 * access to kernel physical memory (privilege escalation).
 *
 * The same risk exists for sys_mem_mprotect — modifying protection bits on
 * a kernel page could grant user write access to kernel data.
 *
 * Fix: reject any address outside the user-mapped region. */
static u64 sys_mem_munmap(u64 addr, u64 length, u64 a3, u64 a4) {
    (void)a3;(void)a4;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    /* P3-6 FIX: page-align addr and length, and check overflow.
     * addr is rounded DOWN to a page boundary; length is rounded UP.
     * addr + length must not wrap (overflow). */
    if (length == 0) return (u64)-1;
    if (length > 0x40000000ULL) return (u64)-1;
    u64 end = addr + length;
    if (end < addr) return (u64)-1;  /* overflow */
    addr = addr & ~0xFFFULL;
    u64 end_aligned = (end + 0xFFF) & ~0xFFFULL;
    /* BUG-003 FIX (P0): reject addresses outside user-mapped region.
     * User mappings live in [USER_BRK_BASE, USER_MMAP_WINDOW_END).
     * Anything outside this range is either kernel identity-mapped
     * (0..USER_BRK_BASE) or the user stack / shared kernel page-table
     * region. We refuse to munmap kernel pages. */
    if (addr < USER_BRK_BASE) return (u64)-1;
    /* BUG-0281: SAME window bound mmap enforces (was the unreachable
     * USER_MMAP_BASE+0x10000000, which also covered the user stack).
     * Anything mmap can produce is now munmap-able, and nothing above
     * the window (e.g. the stack) is not. */
    if (end_aligned > USER_MMAP_WINDOW_END) return (u64)-1;
    u64 pages = (end_aligned - addr) / 0x1000;
    /* BUG-0281: the window portion of the range must belong to regions
     * this process actually mapped (foreign/unmapped window ranges are
     * rejected instead of silently "succeeding"). The carve also needs
     * a slot check up front so a split can never leave a half-updated
     * table behind a failed munmap. Below-window ranges (brk, solib)
     * keep the historical per-page teardown behaviour. */
    u64 ws = addr > USER_MMAP_BASE ? addr : USER_MMAP_BASE;
    u64 we = end_aligned < USER_MMAP_WINDOW_END ? end_aligned : USER_MMAP_WINDOW_END;
    if (ws < we) {
        if (!mmap_regions_covered(proc, ws, we)) return (u64)-1;
        if (mmap_regions_carve(proc, ws, we) != 0) return (u64)-1;
    }
    /* P2-26 FIX: Free the physical pages backing the unmapped VA range.
     * mem_vmm_unmap_page returns the old PTE, from which we extract the
     * physical frame and return it to PMM. Without this, munmap leaks
     * physical memory (the VA is unmapped but the frame remains
     * allocated). */
    /* P3-3 FIX: mem_vmm_unmap_page now returns the FULL old PTE (address +
     * flags), so the PRESENT-bit check below actually works (old code
     * masked off flags so PRESENT was always 0 → never freed). */
    for (u64 i = 0; i < pages; i++) {
        u64 old_pte = mem_vmm_unmap_page(proc->as, addr + i * 0x1000);
        if (old_pte & VMM_FLAG_PRESENT) {
            u64 phys = old_pte & 0x000FFFFFFFFFF000ULL;
            if (phys != 0) mem_pmm_free_frame(phys);
        }
    }
    return 0;
}

static u64 sys_mem_mprotect(u64 addr, u64 len, u64 prot, u64 a4) {
    (void)a4;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    /* P3-6 FIX: page-align and overflow-check, same as sys_mem_munmap. */
    if (len == 0) return (u64)-1;
    if (len > 0x40000000ULL) return (u64)-1;
    u64 end = addr + len;
    if (end < addr) return (u64)-1;
    addr = addr & ~0xFFFULL;
    u64 end_aligned = (end + 0xFFF) & ~0xFFFULL;
    /* BUG-003 FIX (P0): reject addresses outside user-mapped region.
     * Same rationale as sys_mem_munmap — don't let user code modify
     * protection bits on kernel pages. */
    if (addr < USER_BRK_BASE) return (u64)-1;
    /* BUG-0281: SAME window bound mmap/munmap enforce (the old
     * USER_MMAP_BASE+0x10000000 also covered the user stack). */
    if (end_aligned > USER_MMAP_WINDOW_END) return (u64)-1;
    /* BUG-0281: prot must be a valid PROT_* mask. The old code silently
     * dropped unknown bits; PROT_NONE (0) maps the pages PRESENT but
     * WITHOUT the USER bit (ring 3 faults on any access) so the PTEs
     * stay reclaimable by munmap and re-protectable by mprotect. */
    if (prot & ~7ULL) return (u64)-1;
    u64 flags = VMM_FLAG_PRESENT;
    if (prot & 1) flags |= VMM_FLAG_USER;
    if (prot & 2) flags |= VMM_FLAG_WRITE;
    if (!(prot & 4)) flags |= VMM_FLAG_NOEXEC;
    u64 pages = (end_aligned - addr) / 0x1000;
    /* BUG-0281: the window portion of the range must belong to regions
     * this process actually mapped - mprotect on someone else's (or an
     * unmapped) window range is rejected instead of silently ignored.
     * Below-window ranges (brk, loader/solib text+data for the W^X
     * RELRO pass) keep the historical behaviour. */
    u64 ws = addr > USER_MMAP_BASE ? addr : USER_MMAP_BASE;
    u64 we = end_aligned < USER_MMAP_WINDOW_END ? end_aligned : USER_MMAP_WINDOW_END;
    if (ws < we && !mmap_regions_covered(proc, ws, we)) return (u64)-1;
    /* WP-11b-fix5 (KI-WP11B-47): the part of the range below the
     * window (brk and the loader's segments; the window part was checked
     * against the region table above) must be leaves this process owns. The old
     * loop called mem_vmm_protect_page() on every page, ignored its
     * answer and returned 0 - an unmapped page inside the range was left
     * as it was and the caller was told the whole range was done. Every
     * page is checked before any of them is changed, so a range that
     * fails is not applied in part. A PROT_NONE page is PRESENT and
     * owned and passes the check (it is what re-protect brings back). */
    u64 bw_end = end_aligned < USER_MMAP_BASE ? end_aligned : USER_MMAP_BASE;
    for (u64 p = addr; p < bw_end; p += 0x1000)
        if (!mem_vmm_is_mapped(proc->as, p, NULL)) return (u64)-1;
    for (u64 i = 0; i < pages; i++) {
        if (mem_vmm_protect_page(proc->as, addr + i * 0x1000, flags) != 0)
            return (u64)-1;
    }
    return 0;
}

static u64 sys_mem_brk(u64 addr, u64 a2, u64 a3, u64 a4) {
    (void)a2;(void)a3;(void)a4;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    if (addr == 0) return proc->brk;
    if (addr < USER_BRK_BASE) return proc->brk;
    if (addr >= USER_MMAP_BASE) return proc->brk;
    u64 old_brk = proc->brk;
    u64 new_brk = (addr + 0xFFF) & ~0xFFFULL;
    if (new_brk > old_brk) {
        /* Expand: map new pages from old_brk..new_brk. */
        u64 vaddr = (old_brk + 0xFFF) & ~0xFFFULL;
        u64 mapped_since_start = 0;  /* P3-8: for OOM rollback */
        while (vaddr < new_brk) {
            u64 phys = mem_pmm_alloc_frame();
            if (phys == 0) {
                /* P3-8 FIX: OOM during expansion — old code returned
                 * proc->brk (the OLD brk) but left the partial
                 * mappings in place. The user would see brk unchanged
                 * but the physical pages were allocated (leaked).
                 * Now we unmap and free everything we mapped in this
                 * call before returning the old brk. */
                u64 rollback_vaddr = (old_brk + 0xFFF) & ~0xFFFULL;
                for (u64 j = 0; j < mapped_since_start; j++) {
                    u64 old_pte = mem_vmm_unmap_page(proc->as, rollback_vaddr + j * 0x1000);
                    if (old_pte & VMM_FLAG_PRESENT) {
                        u64 p = old_pte & 0x000FFFFFFFFFF000ULL;
                        if (p != 0) mem_pmm_free_frame(p);
                    }
                }
                return proc->brk;  /* brk unchanged */
            }
            mem_vmm_map_page(proc->as, vaddr, phys, VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER);
            memset((void*)phys, 0, 0x1000);
            vaddr += 0x1000;
            mapped_since_start++;
        }
    } else if (new_brk < old_brk) {
        /* P3-7 FIX: Shrink — unmap and free pages in [new_brk, old_brk).
         * Old code silently updated proc->brk without releasing the
         * backing physical pages, leaking one frame per page of brk
         * shrink. Common pattern: malloc(N) then free(N) → user calls
         * sbrk(-N) → pages were never reclaimed. */
        u64 vaddr = new_brk;
        while (vaddr < old_brk) {
            u64 old_pte = mem_vmm_unmap_page(proc->as, vaddr);
            if (old_pte & VMM_FLAG_PRESENT) {
                u64 p = old_pte & 0x000FFFFFFFFFF000ULL;
                if (p != 0) mem_pmm_free_frame(p);
            }
            vaddr += 0x1000;
        }
    }
    proc->brk = new_brk;
    return proc->brk;
}

static u64 sys_signal(u64 sig, u64 handler, u64 a3, u64 a4) {
    (void)a3;(void)a4;
    if (sig >= NSIG) return (u64)-1;
    user_proc_t *p = user_process_current();
    if (!p) return (u64)-1;
    signal_handler_fn old = p->sig_handlers[sig];
    p->sig_handlers[sig] = (signal_handler_fn)handler;
    return (u64)old;
}

static u64 sys_sigaction(u64 sig, u64 act_ptr, u64 oldact_ptr, u64 a4) {
    (void)a4;
    if (sig >= NSIG) return (u64)-1;
    user_proc_t *p = user_process_current();
    if (!p) return (u64)-1;
    signal_handler_fn old = p->sig_handlers[sig];
    /* P3-9 FIX: verify act_ptr/oldact_ptr mappings (was only range). */
    if (act_ptr && access_ok_read(act_ptr, sizeof(sigaction_t))) {
        sigaction_t *act = (sigaction_t*)(uintptr_t)act_ptr;
        p->sig_handlers[sig] = act->sa_handler;
    }
    if (oldact_ptr && access_ok_read(oldact_ptr, sizeof(sigaction_t))) {
        sigaction_t *oldact = (sigaction_t*)(uintptr_t)oldact_ptr;
        oldact->sa_handler = old;
        oldact->sa_flags = 0;
        oldact->sa_mask = 0;
    }
    return 0;
}

static u64 sys_sigreturn(u64 a1, u64 a2, u64 a3, u64 a4) {
    /* P3-12 FIX: Real sigreturn implementation.
     *
     * When the kernel delivers a signal (in core_syscall_dispatch), it
     * saves the pre-signal IRQ frame into proc->sig_saved_frame
     * (22 u64s: r15..ss) and modifies the live frame so iretq jumps
     * to the user's signal handler.
     *
     * The handler runs in user mode. When it's done, it invokes
     * SYS_SIGRETURN (int 0x80 with rax=42). At that point we are
     * back in core_syscall_dispatch with the live frame pointing at the
     * instruction AFTER the handler's `int 0x80`. We:
     *   1. Find the current proc.
     *   2. Check sig_in_progress — if 0, the call is bogus (return 0).
     *   3. Copy sig_saved_frame back into the live IRQ frame
     *      (which is g_current_frame / the regs[] passed to
     *      core_syscall_dispatch). This overwrites rip, rsp, rflags,
     *      rdi, etc. — restoring the user's pre-signal state.
     *   4. Clear sig_in_progress.
     *
     * After sys_sigreturn returns, core_syscall_dispatch continues and
     * checks pending_signal again — but we've cleared it during
     * delivery, so no infinite recursion. iretq then jumps to the
     * original RIP with the original RSP/RFLAGS/registers.
     *
     * Restored state includes:
     *   - All GP registers (r15..rax)
     *   - RIP, RSP, RFLAGS
     *   - CS, SS (segment selectors — ring-3 user-mode)
     *   - Signal mask is implicit (no separate mask in this kernel)
     *
     * The signal mask is "implicitly" restored because there's no
     * explicit signal-mask field in this kernel's user_proc_t.
     * Pending signals during handler execution were never blocked
     * — a future hardening could add a sig_blocked field. */
    (void)a1;(void)a2;(void)a3;(void)a4;
    user_proc_t *p = user_process_current();
    if (!p || !p->sig_in_progress) return 0;  /* bogus sigreturn */
    /* Get the live frame pointer saved by core_syscall_dispatch. */
    u64 *frame = user_get_current_frame();
    if (!frame) return 0;
    /* Restore the 22 u64 frame. */
    for (int i = 0; i < 22; i++)
        frame[i] = p->sig_saved_frame[i];
    p->sig_in_progress = 0;
    return 0;
}

static u64 sys_chdir(u64 path, u64 a2, u64 a3, u64 a4) {
    (void)a2;(void)a3;(void)a4;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    /* BUG-0278 FIX (A2-14): chdir moves THIS process's cwd, not the
     * kernel shell's global g_cwd. The path is copy-in'd first (the old
     * code handed the raw user pointer to the cwd setter, which read it
     * directly - style-inconsistent with the rest of the syscall layer).
     * Validation mirrors the kernel shell's cd: the resolved path must
     * exist and be a directory. */
    if (!access_ok_str(path)) return (u64)-1;
    char user_buf[256];
    {
        const char *p = (const char*)(uintptr_t)path;
        u64 n = 0;
        while (n < 255 && p[n] != '\0') n++;
        if (copy_from_user(user_buf, path, n + 1) != 0) return (u64)-1;
        user_buf[n] = 0;
    }
    char resolved[USER_CWD_LEN];
    {
        if (fspath_resolve_base(proc->cwd, user_buf, resolved,
                                (int)sizeof(resolved)) < 0)
            return (u64)-1;
    }
    fs_vfs_stat_t st;
    if (fs_vfs_stat(resolved, &st) < 0) return (u64)-1;
    if (st.type != VFS_TYPE_DIR) return (u64)-1;
    /* resolved is <= USER_CWD_LEN-1 bytes (normalize enforces maxlen). */
    strcpy(proc->cwd, resolved);
    return 0;
}

static u64 sys_getcwd(u64 buf, u64 size, u64 a3, u64 a4) {
    (void)a3;(void)a4;
    /* P3-9 FIX: caller wants us to write 'size' bytes (or fewer). Verify
     * the destination range is mapped before writing. We use copy_to_user
     * for the actual write so the access-check + copy is atomic-ish. */
    if (!access_ok_read(buf, size)) return (u64)-1;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    /* BUG-0278 FIX (A2-14): report THIS process's cwd, not the kernel
     * shell's global g_cwd. */
    int len = strlen(proc->cwd);
    if (len >= (int)size) return (u64)-1;
    if (copy_to_user(buf, proc->cwd, (u64)len + 1) != 0) return (u64)-1;
    return buf;
}

static u64 sys_ioctl(u64 fd, u64 cmd, u64 arg, u64 a4) {
    (void)fd;(void)cmd;(void)arg;(void)a4;
    return 0;
}

#define FD_SET_BYTES 128

static u64 sys_select(u64 nfds, u64 readfds_ptr, u64 timeout_ms, u64 a4) {
    (void)a4;
    /* P3-9 FIX: verify readfds buffer is mapped (was only range-check). */
    if (!readfds_ptr || !access_ok_read(readfds_ptr, FD_SET_BYTES)) return (u64)-1;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    u8 *readfds = (u8*)(uintptr_t)readfds_ptr;
    extern u64 core_timer_ticks(void);
    u64 start_ticks = core_timer_ticks();
    u64 timeout_ticks = timeout_ms / 10;
    if (timeout_ticks == 0 && timeout_ms > 0) timeout_ticks = 1;
    tid_t my_tid = core_kthread_current_tid();

    for (;;) {
        int ready_count = 0;
        int bad_fd = 0;
        u8 result[FD_SET_BYTES];
        memset(result, 0, FD_SET_BYTES);
        /* BUG-0100 FIX (A2-7) + BUG-0101 FIX (A2-8): the whole
         * scan -> timeout-check -> enqueue -> block sequence runs
         * inside ONE cli-atomic window. The old code re-opened the
         * lost-wakeup hole the pipe read/write fixes close: data
         * could arrive (and wake an empty wait queue) between the
         * ready scan and the pipe_wait_add, leaving the thread
         * asleep with a readable pipe. Single-CPU cli makes scan +
         * enqueue atomic against the writer; core_kthread_block()
         * saves our IF=0 rflags at switch-out (BUG-0103), so we
         * re-enable IF right after the wake. */
        u64 irq_flags;
        __asm__ volatile("pushfq; popq %0; cli" : "=r"(irq_flags));
        for (u64 fd = 0; fd < nfds && fd < PROC_MAX_FDS; fd++) {
            if (!(readfds[fd / 8] & (1 << (fd % 8)))) continue;
            sys_proc_fd_t *pfd = &proc->fds[fd];
            if (pfd->kind == 0) {
                /* BUG-0101 FIX (A2-8): POSIX semantics. An fd that is
                 * not open is EBADF, not "never ready": the old code
                 * silently skipped it, so a select set containing only
                 * such fds (e.g. stdin 0, which this kernel does not
                 * auto-open) was neither ready nor waitable - with
                 * timeout_ms == 0 it blocked FOREVER instead of
                 * returning immediately. */
                bad_fd = 1;
                break;
            }
            int is_ready = 0;
            if (pfd->kind == 2) {
                sys_pipe_t *p = pipe_get(pfd->pipe_id);
                if (p && (pipe_data_avail(p) > 0 || p->writer_count == 0)) is_ready = 1;
            } else if (pfd->kind == 1) is_ready = 1;
            if (is_ready) { result[fd / 8] |= (1 << (fd % 8)); ready_count++; }
        }
        if (bad_fd) {
            if (irq_flags & 0x200) __asm__ volatile("sti");
            return (u64)-1;  /* EBADF */
        }
        if (ready_count > 0) {
            if (irq_flags & 0x200) __asm__ volatile("sti");
            memcpy(readfds, result, FD_SET_BYTES);
            return (u64)ready_count;
        }
        if (timeout_ms == 0) {
            /* BUG-0101 FIX (A2-8): timeout_ms == 0 means "poll once and
             * return immediately" (POSIX). The old code treated 0 as
             * "no timeout" and fell through to an unbounded block -
             * the exact opposite. */
            if (irq_flags & 0x200) __asm__ volatile("sti");
            memcpy(readfds, result, FD_SET_BYTES);
            return 0;
        }
        if (timeout_ms != (u64)-1) {
            u64 elapsed = core_timer_ticks() - start_ticks;
            if (elapsed >= timeout_ticks) {
                if (irq_flags & 0x200) __asm__ volatile("sti");
                memcpy(readfds, result, FD_SET_BYTES);
                return 0;
            }
        }
        for (u64 fd = 0; fd < nfds && fd < PROC_MAX_FDS; fd++) {
            if (!(readfds[fd / 8] & (1 << (fd % 8)))) continue;
            sys_proc_fd_t *pfd = &proc->fds[fd];
            if (pfd->kind == 2) {
                sys_pipe_t *p = pipe_get(pfd->pipe_id);
                /* P3-15: add to wait queue (was single-slot). */
                if (p) pipe_wait_add(p->reader_waiters, my_tid);
            }
        }
        core_kthread_block();
        for (u64 fd = 0; fd < nfds && fd < PROC_MAX_FDS; fd++) {
            if (!(readfds[fd / 8] & (1 << (fd % 8)))) continue;
            sys_proc_fd_t *pfd = &proc->fds[fd];
            if (pfd->kind == 2) {
                sys_pipe_t *p = pipe_get(pfd->pipe_id);
                /* P3-15: remove from wait queue. */
                if (p) pipe_wait_remove(p->reader_waiters, my_tid);
            }
        }
        if (irq_flags & 0x200) __asm__ volatile("sti");
    }
}

typedef struct { int fd; short events; short revents; } pollfd_t;

static u64 sys_poll(u64 fds_ptr, u64 nfds, u64 timeout_ms, u64 a4) {
    (void)a4;
    /* P0fix2 BUG-0031 (A2-1): nfds is user-controlled and the old
     * `nfds * sizeof(pollfd_t)` silently wrapped mod 2^64 (nfds = 2^61
     * multiplies to 0), so the access_ok check passed with len 0 and the
     * loop then wrote pfds[i].revents far beyond the validated range —
     * the first unmapped page made it a ring-0 #PF and a kernel HALT.
     * Cap nfds: fd indices are checked against PROC_MAX_FDS below, so any
     * larger poll can never be meaningful. */
    if (nfds > 4096) return (u64)-1;
    /* P3-9 FIX: verify pollfd array is mapped (was only range-check). */
    if (!access_ok_read(fds_ptr, nfds * sizeof(pollfd_t))) return (u64)-1;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    pollfd_t *pfds = (pollfd_t*)(uintptr_t)fds_ptr;
    extern u64 core_timer_ticks(void);
    u64 start_ticks = core_timer_ticks();
    for (;;) {
        int ready_count = 0;
        for (u64 i = 0; i < nfds; i++) {
            pfds[i].revents = 0;
            int fd = pfds[i].fd;
            if (fd < 0 || fd >= PROC_MAX_FDS) continue;
            sys_proc_fd_t *pfd = &proc->fds[fd];
            if (pfd->kind == 0) continue;
            if (pfd->kind == 2) {
                sys_pipe_t *p = pipe_get(pfd->pipe_id);
                if (p && (pipe_data_avail(p) > 0 || p->writer_count == 0)) {
                    if (pfds[i].events & 0x001) pfds[i].revents |= 0x001;
                }
            } else if (pfd->kind == 1) {
                if (pfds[i].events & 0x001) pfds[i].revents |= 0x001;
            }
            if (pfds[i].revents) ready_count++;
        }
        if (ready_count > 0) return (u64)ready_count;
        if (timeout_ms != (u64)-1) {
            u64 elapsed = core_timer_ticks() - start_ticks;
            if (elapsed * 10 >= timeout_ms) return 0;
        }
        core_sched_yield();
    }
}

/* P0fix2 BUG-0033 (A2-3): write to a user VA through the TARGET address
 * space's page tables (software walk -> physical address), safe while CR3
 * still points at the kernel address space.  The old code dereferenced user
 * VAs directly under the kernel CR3, so the writes fell into the 0-4GiB
 * identity window (silently lost on a 512MiB box, live physical frames on
 * bigger machines). */
static void sys_execve_write_user(mem_vmm_as_t as, u64 va, const void *data, u64 len) {
    const u8 *src = (const u8 *)data;
    while (len > 0) {
        u64 phys = 0;
        if (!mem_vmm_is_mapped(as, va, &phys) || phys == 0) return;
        u64 off = va & 0xFFFULL;
        u64 chunk = PMM_PAGE_SIZE - off;
        if (chunk > len) chunk = len;
        memcpy((void *)(uintptr_t)(phys + off), src, (usize)chunk);
        src += chunk;
        va += chunk;
        len -= chunk;
    }
}

/* BUG-0249 FIX (A16-11): single name -> embedded-program lookup shared
 * by sys_execve and the L1 job API (job_create, l1/l1_wp8cd.c). One
 * table means the two paths can never disagree about what a program
 * name resolves to. Returns the ELF pointer and stores its size in
 * *size_out (when size_out != 0), or NULL for an unknown name.
 *
 * WP-vfs-real-root-and-l1-elf-loading 4.2: the DISK is the program
 * source now.  services/l1/svc_l1_disk.c lists /l1apps on the real
 * medium and reads the ELF through the VFS, so a program exists
 * exactly when its file exists - deleting /l1apps/ls.elf makes `ls`
 * report "command not found" without a rebuild, and copying it back
 * makes it run again.  That is the whole point of the work package,
 * and it is why this function no longer walks an embedded byte table:
 * an in-kernel table would keep a deleted program alive.
 *
 * The embedded registry still answers for the entries the kernel must
 * have before a file system exists (the DEFAULT boot entry, ush) and
 * as a fallback on a machine whose medium carries no /l1apps - the
 * fallback is what keeps a diskless boot useful, and it is logged so
 * nobody mistakes it for disk-loaded execution.
 */
const u8 *core_userprog_lookup(const char *name, u64 *size_out) {
    if (!name)
        return NULL;
    /* compat alias used by early boot paths */
    if (strcmp(name, "usershell") == 0)
        name = "ush";
    /* ARCHIVE-README.md documents dyn_test as an alias for so_test (the
     * old dyn_test.elf was byte-identical to so_test.elf).  That claim
     * was never implemented in code, so the name resolved to nothing and
     * the regression battery reported it missing in every release.  The
     * alias is cheap and the two images really are the same test, so
     * honour the documented contract here rather than keep a stale
     * "program not found" row. */
    else if (strcmp(name, "dyn_test") == 0)
        name = "so_test";
#if OC_CONFIG_TUI_HIDDEN
    /* WP-runtime-hardening 4.7 (spec 4.7): CONFIG_TUI=h - the hidden
     * TUI entries never RESOLVE either.  This is the single funnel
     * every program-name resolution passes through (sys_execve, the
     * L1 job API, the sshd remote exec, ldd), so one policy covers
     * every direct-invocation path.  Silent here: the human block
     * line is printed by sys_execve (once per user-visible attempt);
     * returning NULL gives every caller its normal "command not
     * found" contract. */
    if (l1_entry_hidden(name))
        return NULL;
#endif
    /* 1. THE DISK FIRST (work package 4.2).  A file on the real
     * medium is authoritative: if the user deleted it, the command is
     * gone even when an embedded copy exists.  This is what makes the
     * "delete it and it stops working / put it back and it runs"
     * acceptance test true rather than cosmetic. */
    {
        extern const u8 *l1_disk_load(const char *name, u64 *size_out);
        extern int l1_disk_available(void);
        if (l1_disk_available()) {
            u64 dsize = 0;
            const u8 *delf = l1_disk_load(name, &dsize);
            if (delf && dsize > 0) {
                if (size_out) *size_out = dsize;
                return delf;
            }
            /* /l1apps exists but does NOT carry this program: it was
             * deleted (or never shipped).  Report not-found instead of
             * resurrecting an embedded copy - otherwise deleting a
             * program would appear to do nothing. */
            return NULL;
        }
    }
    for (u64 i = 0; i < OC_USERPROGS_COUNT; i++) {
        if (strcmp(name, OC_USERPROGS[i].name) == 0) {
            /* 3.0.0-WP04 G11c: entries are gzip'd (ush is raw); the
             * inflate is cached per app in core_usermode.c. */
            const u8 *elf = core_userprog_inflate(i);
            if (!elf) return NULL;
            if (size_out)
                *size_out = OC_USERPROGS[i].raw_size;
            return elf;
        }
    }
    {
        /* BUG-0092 FIX (A16-5): fall back to the WP-08cd L1 tool table -
         * a tool registered via tool_register() is genuinely
         * executable by name. */
        extern int l1_wp8cd_tool_find(const char *name, const u8 **elf, u64 *size);
        u64 tool_size = 0;
        const u8 *tool_elf = NULL;
        if (l1_wp8cd_tool_find(name, &tool_elf, &tool_size) && tool_elf) {
            if (size_out)
                *size_out = tool_size;
            return tool_elf;
        }
    }
    return NULL;
}

static u64 sys_execve(u64 path, u64 argv, u64 envp, u64 a4) {
    /* P4 fix: actually USE argv (was ignored). The kernel still uses
     * embedded ELF byte arrays (no VFS file loading yet), but argv[0]
     * is now used to set up the user stack properly:
     *   argc = number of argv entries
     *   argv[] pointers (NULL-terminated)
     *   envp[] pointers (NULL-terminated)
     *   strings (the actual argv/envp content)
     * RSP points to argc on entry.
     *
     * If argv is NULL or argv[0] is NULL, we fall back to using `path`
     * as the program name (back-compat with old callers). */
    (void)a4;
    /* P3-9 FIX: path is a NUL-terminated string — copy it to a local
     * kernel buffer via copy_from_user so subsequent reads can't #PF
     * on user memory mid-exec. Max 256 bytes (longer is rejected). */
    char path_buf[256];
    if (!access_ok_str(path)) return (u64)-1;
    {
        const char *p = (const char*)(uintptr_t)path;
        u64 n = 0;
        while (n < 255 && p[n] != '\0') n++;
        if (copy_from_user(path_buf, path, n + 1) != 0) return (u64)-1;
        path_buf[n] = 0;
    }
    const char *name = path_buf;

#if OC_CONFIG_TUI_HIDDEN
    /* WP-runtime-hardening 4.7 (spec 4.7): CONFIG_TUI=h - direct
     * invocation of a hidden TUI entry is intercepted BEFORE the name
     * resolution: print the block line (active locale through
     * get_text) and fail exactly like an unknown command.  The check
     * runs on the RAW requested path, before the argv[0] override and
     * before the /bin/ strip: ush retries a failed execve with the
     * "/bin/<name>" form, and that prefixed retry must stay silent
     * (the core_userprog_lookup funnel above still blocks it), so the
     * user sees ONE block line per command - not two. */
    if (l1_entry_hidden(path_buf)) {
        screen_console_puts(path_buf);
        screen_console_puts(": ");
        screen_console_puts(get_text(MSG_TUI_ENTRY_BLOCKED));
        screen_console_puts("\n");
        return (u64)-1;
    }
#endif

    /* P4 fix: if argv is provided and argv[0] is non-NULL, use argv[0]
     * as the program name (POSIX semantics — `execv("/bin/ls", ["ls",
     * "-l"])` should resolve to "ls"). We strip /bin/ from argv[0]
     * the same way we do for path. */
    char argv0_buf[256];
    argv0_buf[0] = 0;
    if (argv != 0 && access_ok_read(argv, sizeof(u64))) {
        u64 argv0_ptr = *(u64*)(uintptr_t)argv;
        if (argv0_ptr != 0 && access_ok_str(argv0_ptr)) {
            const char *p = (const char*)(uintptr_t)argv0_ptr;
            u64 n = 0;
            while (n < 255 && p[n] != '\0') n++;
            if (copy_from_user(argv0_buf, argv0_ptr, n + 1) == 0) {
                argv0_buf[n] = 0;
            }
        }
    }
    /* If argv[0] was provided, use it as the program name. */
    if (argv0_buf[0] != 0) {
        /* Copy argv0_buf to path_buf (reuse the buffer). */
        int i = 0;
        while (i < 255 && argv0_buf[i] != 0) {
            path_buf[i] = argv0_buf[i];
            i++;
        }
        path_buf[i] = 0;
        name = path_buf;
    }

    /* Strip /bin/ prefix if present */
    if (name[0] == '/' && name[1] == 'b' && name[2] == 'i' &&
        name[3] == 'n' && name[4] == '/') name += 5;

    /* BUG-0249 FIX (A16-11): the name -> embedded-ELF chain moved into
     * core_userprog_lookup() so sys_execve and the L1 job API resolve
     * program names from ONE table (behavior unchanged here). */
    u64 elf_size = 0;
    const u8 *elf = core_userprog_lookup(name, &elf_size);
    if (!elf) return (u64)-1;

    /* #8 (WP-fix-p2-p3-cleanup): table-level gate BEFORE any field of
     * the program-header table is trusted.  sys_execve's mapping loops
     * (generic static path, dyn-main, libfoo, and the ld.so switch
     * below) used to run with zero validation: a malformed image could
     * push p_offset/p_filesz past the blob (kernel-heap OOB read
     * copied into USER-readable pages) or wrap vaddr+memsz into the
     * kernel window. */
    if (elf64_phdrs_check(elf, elf_size) != 0) return (u64)-1;

    /* WP-fix-critical-security (P0 fence fallout, #7): dynamic-image
     * support.  sys_execve used to map ET_DYN (PIE) images at their RAW
     * p_vaddr (~0x1000) - INSIDE the kernel identity window below
     * USER_CODE_BASE.  The P0 user-pointer fence now (correctly)
     * rejects buffers there, which exposed the defect: `run` on any
     * dynamic program died silently.  Detect PT_INTERP up front and run
     * the image through the SAME embedded-ld.so + ASLR layout
     * user_process_create uses: main at MAIN_PROG_BASE+aslr, libfoo at
     * SOLIB_LIBFOO_BASE+aslr, the API page at LDSO_API_TABLE_ADDR with
     * the bases published, ld.so's own segments at their link
     * addresses, and ld.so's entry as the process entry. */
    const u8 *ldso_data = 0;
    u64 ldso_size = 0;
    {
        elf64_hdr_t *h = (elf64_hdr_t*)elf;
        if (elf_size >= sizeof(elf64_hdr_t) &&
            h->phentsize == sizeof(elf64_phdr_t) && h->phnum > 0 &&
            (u64)h->phoff + (u64)h->phnum * (u64)h->phentsize <= elf_size) {
            elf64_phdr_t *ph = (elf64_phdr_t*)(elf + h->phoff);
            for (int i = 0; i < h->phnum; i++) {
                if (ph[i].type == 3 /* PT_INTERP */) {
                    if (ph[i].offset + ph[i].filesz <= elf_size) {
                        const char *ip = (const char*)(elf + ph[i].offset);
                        ldso_data = user_interp_lookup(ip, ph[i].filesz, &ldso_size);
                    }
                    break;
                }
            }
        }
    }

    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;

    /* P0fix2 BUG-0033 (A2-3) step 1: read argv/envp NOW, before the CR3
     * switch and before the old address space is destroyed.  Here CR3 is
     * still the caller's user address space and proc->as is the same one
     * access_ok_* validates, so both the checks and the dereferences see
     * the same, correct memory. */
    typedef struct { u8 data[32][256]; int len[32]; int count; } exec_args_buf_t;
    exec_args_buf_t *ab = (exec_args_buf_t *)kmalloc(sizeof(exec_args_buf_t));
    exec_args_buf_t *eb = (exec_args_buf_t *)kmalloc(sizeof(exec_args_buf_t));
    if (!ab || !eb) {
        if (ab) kfree(ab);
        if (eb) kfree(eb);
        return (u64)-1;
    }
    memset(ab, 0, sizeof(*ab));
    memset(eb, 0, sizeof(*eb));
    if (argv != 0) {
        for (int a = 0; a < 32; a++) {
            u64 entry_ptr = argv + (u64)a * sizeof(u64);
            if (!access_ok_read(entry_ptr, sizeof(u64))) break;
            u64 str_ptr = *(u64 *)(uintptr_t)entry_ptr;
            if (str_ptr == 0) break;
            if (!access_ok_str(str_ptr)) break;
            const char *sp = (const char *)(uintptr_t)str_ptr;
            int slen = 0;
            while (slen < 255 && sp[slen] != 0) slen++;
            memcpy(ab->data[a], sp, (usize)slen);
            ab->data[a][slen] = 0;
            ab->len[a] = slen;
            ab->count++;
        }
    }
    if (envp != 0) {
        for (int e = 0; e < 32; e++) {
            u64 entry_ptr = envp + (u64)e * sizeof(u64);
            if (!access_ok_read(entry_ptr, sizeof(u64))) break;
            u64 str_ptr = *(u64 *)(uintptr_t)entry_ptr;
            if (str_ptr == 0) break;
            if (!access_ok_str(str_ptr)) break;
            const char *sp = (const char *)(uintptr_t)str_ptr;
            int slen = 0;
            while (slen < 255 && sp[slen] != 0) slen++;
            memcpy(eb->data[e], sp, (usize)slen);
            eb->data[e][slen] = 0;
            eb->len[e] = slen;
            eb->count++;
        }
    }

    extern mem_vmm_as_t mem_vmm_kernel_as(void);
    /* BUG #7 FIX (P1, WP-fix-critical-security): build the NEW address
     * space completely BEFORE destroying the old one.  POSIX requires
     * execve failure to preserve the calling image; the old order
     * (destroy old -> create new) returned -1 on OOM with proc->as==0
     * and a stale task->cr3, so the iretq back to ring 3 landed on the
     * kernel CR3 and the process died instead of failing gracefully.
     * Any failure below now unwinds ONLY the new AS and returns -1
     * with the caller's image untouched. */
    mem_vmm_as_t old_as = proc->as;
    mem_vmm_as_t new_as = create_user_address_space();
    if (new_as == 0) {
        kfree(ab);
        kfree(eb);
        return (u64)-1;              /* old image intact */
    }

    elf64_hdr_t *hdr = (elf64_hdr_t*)elf;
    elf64_phdr_t *phdr = (elf64_phdr_t*)(elf + hdr->phoff);
    if (ldso_data) {
        /* ---- dynamic image: main + libfoo + API page, then ld.so ---- */
        u64 dyn_main_base = MAIN_PROG_BASE + user_aslr_page_slice(0x10000000ULL);
        u64 dyn_lib_base  = SOLIB_LIBFOO_BASE + user_aslr_page_slice(0x08000000ULL);
        proc->next_solib_addr = USER_SOLIB_BASE + user_aslr_page_slice(0x00800000ULL);
        /* main PT_LOADs at dyn_main_base (+ BSS zero pages) */
        for (int i = 0; i < hdr->phnum; i++) {
            if (phdr[i].type != 1) continue;
            /* #8 (WP-fix-p2-p3-cleanup): bound the randomized load
             * window.  p_vaddr used to be added to dyn_main_base with
             * no range check; a huge or wrapping vaddr mapped user
             * pages anywhere (including over the stack window or past
             * USER_STACK_TOP).  Reject instead of mapping. */
            u64 mbase = dyn_main_base + phdr[i].vaddr;
            if (mbase < dyn_main_base || mbase >= USER_STACK_TOP ||
                phdr[i].memsz > USER_STACK_TOP - mbase) {
                mem_vmm_destroy_address_space(new_as);
                kfree(ab); kfree(eb);
                return (u64)-1;
            }
            if (map_user_pages(new_as, dyn_main_base + phdr[i].vaddr,
                               elf + phdr[i].offset, phdr[i].filesz) != 0) {
                mem_vmm_destroy_address_space(new_as);
                kfree(ab); kfree(eb);
                return (u64)-1;
            }
            if (phdr[i].memsz > phdr[i].filesz) {
                u64 bss_start = dyn_main_base + phdr[i].vaddr + phdr[i].filesz;
                u64 bss_end = bss_start + (phdr[i].memsz - phdr[i].filesz);
                u64 page = bss_start & ~0xFFFULL;
                while (page < bss_end) {
                    u64 phys;
                    /* Test the USER view, not the bare PRESENT bit.
                     * Splitting a 2 MiB kernel identity PDE for this
                     * address space installs 512 PRESENT-but-SUPERVISOR
                     * child PTEs that alias kernel frames.  A
                     * PRESENT-only test answers "already mapped" for a
                     * bss page user mode can never touch, the loop skips
                     * allocating a real frame, and the first user write
                     * faults (error_code 0x7 on a page-aligned cr2 -
                     * live-caught by `run reloc_test`, whose RW PT_LOAD
                     * ends exactly on such a boundary).  Require
                     * USER+WRITE and install a real zeroed user frame. */
                    if (!mem_vmm_is_mapped_user(new_as, page, 1, &phys)) {
                        phys = mem_pmm_alloc_frame();
                        if (phys) {
                            mem_vmm_map_page(new_as, page, phys,
                                         VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER);
                            memset((void*)phys, 0, PMM_PAGE_SIZE);
                        }
                    }
                    page += PMM_PAGE_SIZE;
                }
            }
        }
        /* embedded libfoo.so at dyn_lib_base (+ BSS) */
        {
            extern const u8 solib_libfoo[];
            extern const u64 solib_libfoo_size;
            elf64_hdr_t *lh = (elf64_hdr_t*)solib_libfoo;
            if ((u64)solib_libfoo_size >= sizeof(elf64_hdr_t) &&
                lh->phentsize == sizeof(elf64_phdr_t)) {
                elf64_phdr_t *lph = (elf64_phdr_t*)(solib_libfoo + lh->phoff);
                for (int i = 0; i < lh->phnum; i++) {
                    if (lph[i].type != 1) continue;
                    /* #8 (WP-fix-p2-p3-cleanup): same window bound for
                     * the libfoo PT_LOADs (BUG-0280 rejected the
                     * "embedded blobs are trusted" premise). */
                    u64 lbase = dyn_lib_base + lph[i].vaddr;
                    if (lbase < dyn_lib_base || lbase >= USER_STACK_TOP ||
                        lph[i].memsz > USER_STACK_TOP - lbase) {
                        mem_vmm_destroy_address_space(new_as);
                        kfree(ab); kfree(eb);
                        return (u64)-1;
                    }
                    if (map_user_pages(new_as, dyn_lib_base + lph[i].vaddr,
                                       solib_libfoo + lph[i].offset,
                                       lph[i].filesz) != 0) {
                        mem_vmm_destroy_address_space(new_as);
                        kfree(ab); kfree(eb);
                        return (u64)-1;
                    }
                    if (lph[i].memsz > lph[i].filesz) {
                        u64 bss_start = dyn_lib_base + lph[i].vaddr + lph[i].filesz;
                        u64 bss_end = bss_start + (lph[i].memsz - lph[i].filesz);
                        u64 page = bss_start & ~0xFFFULL;
                        while (page < bss_end) {
                            u64 phys;
                            /* Same USER-view rule as the main-program bss
                             * loop above. */
                            if (!mem_vmm_is_mapped_user(new_as, page, 1, &phys)) {
                                phys = mem_pmm_alloc_frame();
                                if (phys) {
                                    mem_vmm_map_page(new_as, page, phys,
                                                 VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER);
                                    memset((void*)phys, 0, PMM_PAGE_SIZE);
                                }
                            }
                            page += PMM_PAGE_SIZE;
                        }
                    }
                }
            }
        }
        /* API page at the fixed address + publish the randomized bases */
        {
            u64 api_phys = mem_pmm_alloc_frame();
            if (api_phys == 0) {
                mem_vmm_destroy_address_space(new_as);
                kfree(ab); kfree(eb);
                return (u64)-1;
            }
            mem_vmm_map_page(new_as, LDSO_API_TABLE_ADDR, api_phys,
                             VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER);
            memset((void*)api_phys, 0, PMM_PAGE_SIZE);
            *(u64 *)(api_phys + LDSO_API_MAIN_BASE_SLOT) = dyn_main_base;
            *(u64 *)(api_phys + LDSO_API_LIBFOO_BASE_SLOT) = dyn_lib_base;
        }
        /* Redirect the remaining generic path onto ld.so: its PT_LOADs
         * map at their own link addresses (ET_EXEC at 0x10000000) and
         * the process entry becomes ld.so's entry. */
        elf = ldso_data;
        /* #8 (WP-fix-p2-p3-cleanup): keep elf_size in sync with the
         * switch - the variable still carried the MAIN image's size, so
         * any size-based reasoning below described the wrong blob. */
        elf_size = ldso_size;
        hdr = (elf64_hdr_t*)elf;
        phdr = (elf64_phdr_t*)(elf + hdr->phoff);
        /* #8: second gate - the generic mapping loop below iterates the
         * ld.so program headers with zero checks of its own; a
         * malformed interp blob got the same OOB/wrap treatment as the
         * main image. */
        if (elf64_phdrs_check(elf, elf_size) != 0) {
            mem_vmm_destroy_address_space(new_as);
            kfree(ab); kfree(eb);
            return (u64)-1;
        }
    }
    for (int i = 0; i < hdr->phnum; i++) {
        if (phdr[i].type != 1) continue;
        /* P0 fence (BUG-AUD-2a-001): a STATIC image linked below
         * USER_CODE_BASE would land inside the kernel identity
         * window - reject instead of mapping user pages over kernel
         * memory. (Dynamic images never reach here: their vaddrs are
         * offset by dyn_main_base above.) */
        if (phdr[i].vaddr < USER_CODE_BASE) {
            mem_vmm_destroy_address_space(new_as);
            kfree(ab);
            kfree(eb);
            return (u64)-1;
        }
        /* BUG #7 FIX: map failures are FATAL for the exec (a half-
         * mapped image is a guaranteed ring-3 #PF) - unwind the new
         * AS and keep the old image. The old code ignored the return
         * value entirely. */
        if (map_user_pages(new_as, phdr[i].vaddr, elf + phdr[i].offset,
                           phdr[i].filesz) != 0) {
            mem_vmm_destroy_address_space(new_as);
            kfree(ab);
            kfree(eb);
            return (u64)-1;
        }
        /* P6 fix: handle BSS (memsz > filesz). The old code only mapped
         * filesz bytes, leaving the BSS portion unmapped. Programs with
         * uninitialized globals (static variables in BSS) would #PF on
         * access. Now we zero-fill the extra pages, same as
         * user_process_create does. */
        if (phdr[i].memsz > phdr[i].filesz) {
            u64 bss_start = phdr[i].vaddr + phdr[i].filesz;
            u64 bss_end = bss_start + (phdr[i].memsz - phdr[i].filesz);
            u64 page = bss_start & ~0xFFFULL;
            while (page < bss_end) {
                u64 phys;
                if (!mem_vmm_is_mapped(new_as, page, &phys)) {
                    phys = mem_pmm_alloc_frame();
                    if (phys) {
                        mem_vmm_map_page(new_as, page, phys,
                                     VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER);
                        memset((void*)phys, 0, PMM_PAGE_SIZE);
                    }
                }
                page += PMM_PAGE_SIZE;
            }
        }
    }
    u64 stack_base = USER_STACK_TOP - USER_STACK_SIZE;
    for (u64 vaddr = stack_base; vaddr < USER_STACK_TOP; vaddr += 0x1000) {
        u64 phys = mem_pmm_alloc_frame();
        /* BUG #7 FIX: a missing stack page used to be silently skipped
         * (`if (phys)`) - the process then entered ring 3 without parts
         * of its stack. Treat it as a fatal, unwinding the new AS. */
        if (phys == 0) {
            mem_vmm_destroy_address_space(new_as);
            kfree(ab);
            kfree(eb);
            return (u64)-1;
        }
        mem_vmm_map_page(new_as, vaddr, phys, VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER);
        /* P0fix2 BUG-0033 (A2-3): zero the new stack pages (same as
         * user_process_create) so argc/argv reads never see old PMM
         * frame garbage. */
        memset((void *)(uintptr_t)phys, 0, PMM_PAGE_SIZE);
    }
    proc->entry_point = hdr->entry;
    proc->brk = USER_BRK_BASE;
    proc->is_fork_child = 0;
    /* BUG-0277 FIX (A2-13a): POSIX exec resets all caught signals to
     * their default action and drops pending/queued signals. The old
     * code kept the PREVIOUS program's handler table, so a stale
     * user-space handler VA pointing into the destroyed image survived
     * exec; the next SIGUSR1-style delivery then iretq'd into whatever
     * bytes the NEW program happened to have at that address. */
    for (int i = 0; i < NSIG; i++) proc->sig_handlers[i] = NULL;
    proc->pending_signal = 0;
    proc->sig_in_progress = 0;
    proc->sigsegv_delivered = 0;   /* WP-11: new program, fresh guard */

    /* BUG #7 FIX (commit point): the new AS is fully built and every
     * failure path above has returned with the OLD image intact.  Now
     * it is safe to commit: switch CR3 to the kernel AS (never run on
     * the tables we are about to free), destroy the old image, and
     * adopt the new one. */
    __asm__ volatile("mov %0, %%cr3" :: "r"(mem_vmm_kernel_as()) : "memory");
    if (old_as) mem_vmm_destroy_address_space(old_as);
    proc->as = new_as;

    /* P4 fix: build a proper user stack with argc + argv[] + envp[].
     * Layout (top to bottom, RSP grows down):
     *   [strings area]     <- strings for argv and envp, packed
     *   [envp ptrs]        <- NULL-terminated array of u64 pointers
     *   [argv ptrs]        <- NULL-terminated array of u64 pointers
     *   argc (u64)         <- RSP points here on entry
     *
     * P0fix2 BUG-0033 (A2-3) step 2: every write below goes through the NEW
     * address space's page tables via sys_execve_write_user(); the strings
     * come from the kernel buffers captured before the CR3 switch.  The old
     * code wrote the user stack VAs directly under the kernel CR3 identity
     * window, so the bytes landed outside the freshly mapped stack frames. */
    u64 rsp = USER_STACK_TOP;
    u64 argv_str_addrs[32];  /* max 32 argv entries */
    u64 envp_str_addrs[32];  /* max 32 envp entries */
    int argc = 0;
    /* Copy argv strings to top of stack (growing down), argv[0] highest. */
    for (int a = 0; a <= ab->count && a < 32; a++) {
        int slen = (a < ab->count) ? ab->len[a] : -1;
        if (a == ab->count) {
            /* Fallback when no argv[0] came through: use path (program name). */
            if (ab->count != 0) break;
            slen = 0;
            while (slen < 255 && path_buf[slen] != 0) slen++;
            rsp -= (u64)slen + 1;
            sys_execve_write_user(proc->as, rsp, path_buf, (u64)slen + 1);
            argv_str_addrs[argc++] = rsp;
            break;
        }
        rsp -= (u64)slen + 1;
        sys_execve_write_user(proc->as, rsp, ab->data[a], (u64)slen + 1);
        argv_str_addrs[argc++] = rsp;
    }
    /* Copy envp strings to stack. */
    int envc = 0;
    for (int e = 0; e <= eb->count && e < 32; e++) {
        if (e == eb->count) break;
        rsp -= (u64)eb->len[e] + 1;
        sys_execve_write_user(proc->as, rsp, eb->data[e], (u64)eb->len[e] + 1);
        envp_str_addrs[envc++] = rsp;
    }
    /* The buffers are fully consumed; free them before entering ring 3. */
    kfree(ab);
    kfree(eb);
    /* Align RSP to 16 bytes (ABI requirement). */
    rsp &= ~0xFFULL;
    /* Push envp[] pointer array (NULL-terminated). */
    {
        u64 zero = 0;
        rsp -= sizeof(u64);
        sys_execve_write_user(proc->as, rsp, &zero, sizeof(u64));
        for (int i = envc - 1; i >= 0; i--) {
            rsp -= sizeof(u64);
            sys_execve_write_user(proc->as, rsp, &envp_str_addrs[i], sizeof(u64));
        }
    }
    u64 envp_array_addr = rsp;
    /* Push argv[] pointer array (NULL-terminated). */
    {
        u64 zero = 0;
        rsp -= sizeof(u64);
        sys_execve_write_user(proc->as, rsp, &zero, sizeof(u64));
        for (int i = argc - 1; i >= 0; i--) {
            rsp -= sizeof(u64);
            sys_execve_write_user(proc->as, rsp, &argv_str_addrs[i], sizeof(u64));
        }
    }
    u64 argv_array_addr = rsp;
    /* Push argc. */
    {
        u64 argc_val = (u64)argc;
        rsp -= sizeof(u64);
        sys_execve_write_user(proc->as, rsp, &argc_val, sizeof(u64));
    }
    /* RSP now points at argc. argv_array_addr is at RSP+8, envp at the
     * appropriate offset. The user's _start can read argc from (RSP),
     * argv from (RSP+8), envp from (RSP+8 + (argc+1)*8). */
    (void)argv_array_addr; (void)envp_array_addr;
    proc->user_rsp = rsp;
    core_kthread_set_cr3(proc->tid, proc->as);
    __asm__ volatile("mov %0, %%cr3" :: "r"(proc->as) : "memory");
    enter_ring3(proc->entry_point, proc->user_rsp, proc->as);
    return 0;
}

/* WP-08b Batch 5: Solib name table for SYS_MAP_SOLIB.
 * Maps .so name → embedded ELF data.
 *
 * solib_libfoo and solib_libfoo_size are defined in usermode.c (which
 * #includes solib_data.h). They're not compile-time constants from
 * syscall.c's point of view (they're extern), so we can't put them in
 * a static-initializer. Instead we use a runtime-initialized table. */
struct solib_entry { const char *name; const u8 *data; u64 size; };
static struct solib_entry g_solib_table[1];
static int g_solib_table_inited = 0;
static void solib_table_init(void) {
    if (g_solib_table_inited) return;
    g_solib_table[0].name = "libfoo.so";
    g_solib_table[0].data = solib_libfoo;
    g_solib_table[0].size = solib_libfoo_size;
    g_solib_table_inited = 1;
}

/* WP-08b Batch 5: SYS_MAP_SOLIB — map a .so by name into user space.
 * Called by ld.so's dlopen() to dynamically load a shared library.
 * Args: rdi=name_ptr (user), rsi=name_len, rdx=flags (unused), r10=0
 * Returns: base address of the mapped .so, or 0 on failure.
 * Maps at proc->next_solib_addr (bump allocator from 0x38000000). */
static u64 sys_map_solib(u64 name_ptr, u64 name_len, u64 flags, u64 a4) {
    (void)flags; (void)a4;
    /* P3-9 FIX: validate name_ptr mapping (was only range-check). */
    if (!access_ok_read(name_ptr, name_len) || name_len == 0 || name_len > 64)
        return 0;
    solib_table_init();
    /* Copy name from user memory. */
    char name[64];
    const char *p = (const char *)(uintptr_t)name_ptr;
    u64 i;
    for (i = 0; i < name_len && i < 63; i++) {
        if (p[i] == '\0') break;
        name[i] = p[i];
    }
    name[i] = '\0';
    /* Look up in solib table. */
    const u8 *data = NULL; u64 size = 0;
    for (u64 j = 0; j < sizeof(g_solib_table)/sizeof(g_solib_table[0]); j++) {
        if (g_solib_table[j].name &&
            strcmp(name, g_solib_table[j].name) == 0) {
            data = g_solib_table[j].data;
            size = g_solib_table[j].size;
            break;
        }
    }
    if (!data) return 0;

    /* BUG-0280 FIX (A2-16): the inline ELF parse used to trust every
     * header field (e_phoff/e_phnum/p_offset/p_filesz/p_memsz/p_vaddr)
     * on the strength of "embedded blobs are trusted". That premise
     * dies the day the table is fed from anywhere else, and the
     * unchecked fields gave OOB kernel reads / wild mappings. Validate
     * the same fields user_process_create validates (P3-13/P3-14),
     * sized for this loader. */
    if (size < 64) return 0;
    /* Use raw casts (elf64_hdr_t is defined in usermode.c, not exported). */
    const u8 *hdr = data;
    if (hdr[0] != 0x7f || hdr[1] != 'E' || hdr[2] != 'L' || hdr[3] != 'F')
        return 0;
    if (hdr[4] != 2) return 0;  /* ELF64 */
    u16 e_type = *(u16*)(data + 16);
    if (e_type != 3) return 0;  /* ET_DYN */
    u64 e_phoff = *(u64*)(data + 32);
    u16 e_phentsize = *(u16*)(data + 54);
    u16 e_phnum = *(u16*)(data + 56);
    if (e_phentsize != 56) return 0;
    if (e_phnum == 0 || e_phnum > 64) return 0;
    {
        u64 phdr_table_end = e_phoff + (u64)e_phnum * 56;
        if (e_phoff >= size || phdr_table_end < e_phoff || phdr_table_end > size)
            return 0;
    }
    /* Find current process. */
    user_proc_t *proc = user_process_current();
    if (!proc) return 0;

    /* The dlopen bump window is [USER_SOLIB_BASE, USER_MMAP_BASE): the
     * documented per-process .so region below the mmap base. A bump that
     * walked past USER_MMAP_BASE would overwrite the process's (or a
     * future) mmap mappings, and a zero cursor would map at VA 0 — both
     * fail closed here. */
    u64 base = proc->next_solib_addr;
    if (base == 0) base = USER_SOLIB_BASE;
    if (base < USER_SOLIB_BASE || base >= USER_MMAP_BASE) return 0;

    /* Pass 1: validate every PT_LOAD and size the whole image. */
    #define SOLIB_MAX_SEGS 16
    u64 max_end = 0;
    int nseg = 0;
    for (int k = 0; k < e_phnum; k++) {
        const u8 *ph = data + e_phoff + (u64)k * 56;
        u32 p_type = *(u32*)(ph);
        if (p_type != 1) continue;  /* PT_LOAD */
        u64 p_offset = *(u64*)(ph + 8);
        u64 p_vaddr  = *(u64*)(ph + 16);
        u64 p_filesz = *(u64*)(ph + 32);
        u64 p_memsz  = *(u64*)(ph + 40);
        if (p_memsz < p_filesz) return 0;              /* negative BSS */
        u64 file_end = p_offset + p_filesz;
        if (file_end < p_offset || file_end > size) return 0;
        u64 mem_end = p_vaddr + p_memsz;
        if (mem_end < p_vaddr) return 0;               /* overflow */
        if (p_vaddr >= USER_MMAP_BASE) return 0;       /* not a solib VA */
        u64 seg_end = (mem_end + 0xFFFULL) & ~0xFFFULL;
        if (seg_end > max_end) max_end = seg_end;
        if (++nseg > SOLIB_MAX_SEGS) return 0;
    }
    if (nseg == 0) return 0;
    /* Window cap: fail closed BEFORE touching any page table if this
     * .so would not fit in the remaining solib window. On failure the
     * bump cursor is not advanced, so a later dlclose-less retry of a
     * smaller image (or the same image after the region is drained)
     * still lands correctly. */
    if (base + max_end > USER_MMAP_BASE) return 0;

    /* Pass 2: map. Every page this call installs is recorded so a
     * mid-way failure (map_user_pages short, frame OOM) unmaps and
     * frees exactly what it installed - the old code returned 0 with
     * the already-mapped segments left behind (PTE + frame leak) and
     * an unadvanced cursor, so the NEXT dlopen re-mapped the same range
     * over the surviving PTEs and leaked the old frames again. */
    typedef struct { u64 start; u64 pages; } solib_seg_roll_t;
    solib_seg_roll_t roll[SOLIB_MAX_SEGS];
    int nroll = 0;
    for (int k = 0; k < e_phnum; k++) {
        const u8 *ph = data + e_phoff + (u64)k * 56;
        u32 p_type = *(u32*)(ph);
        if (p_type != 1) continue;
        u64 p_offset = *(u64*)(ph + 8);
        u64 p_vaddr  = *(u64*)(ph + 16);
        u64 p_filesz = *(u64*)(ph + 32);
        u64 p_memsz  = *(u64*)(ph + 40);
        u64 load_vaddr = base + p_vaddr;
        u64 seg_start = load_vaddr & ~0xFFFULL;
        u64 seg_pages = ((load_vaddr + p_memsz + 0xFFFULL) & ~0xFFFULL) - seg_start;
        roll[nroll].start = seg_start;
        roll[nroll].pages = seg_pages;
        nroll++;
        if (map_user_pages(proc->as, load_vaddr,
                          data + p_offset, p_filesz) != 0)
            goto solib_fail;
        /* bss zero pages. */
        if (p_memsz > p_filesz) {
            u64 bs = load_vaddr + p_filesz;
            u64 be = load_vaddr + p_memsz;
            u64 page = bs & ~0xFFFULL;
            while (page < be) {
                u64 phys;
                if (!mem_vmm_is_mapped(proc->as, page, &phys)) {
                    phys = mem_pmm_alloc_frame();
                    if (phys == 0) goto solib_fail;   /* OOM: roll back */
                    if (mem_vmm_map_page(proc->as, page, phys,
                        VMM_FLAG_PRESENT | VMM_FLAG_WRITE | VMM_FLAG_USER) != 0) {
                        mem_pmm_free_frame(phys);
                        goto solib_fail;
                    }
                    memset((void*)phys, 0, PMM_PAGE_SIZE);
                }
                page += PMM_PAGE_SIZE;
            }
        }
        continue;
    solib_fail:
        for (int s = 0; s < nroll; s++) {
            for (u64 pg = 0; pg < roll[s].pages; pg++) {
                u64 old_pte = mem_vmm_unmap_page(proc->as,
                                                 roll[s].start + pg * 0x1000);
                if (old_pte & VMM_FLAG_PRESENT) {
                    u64 fr = old_pte & 0x000FFFFFFFFFF000ULL;
                    if (fr != 0) mem_pmm_free_frame(fr);
                }
            }
        }
        return 0;   /* next_solib_addr unchanged: no leak, no overlap */
    }
    /* Advance bump allocator (guaranteed <= USER_MMAP_BASE by pass 1). */
    proc->next_solib_addr = base + max_end;
    return base;
    #undef SOLIB_MAX_SEGS
}

/* WP-08cd forward declarations */
static u64 sys_socket(u64 type, u64 a2, u64 a3, u64 a4);
static u64 sys_netbind(u64 sock, u64 ip, u64 port, u64 a4);
static u64 sys_netconnect(u64 sock, u64 ip, u64 port, u64 a4);
static u64 sys_netaccept(u64 lsock, u64 ip_out, u64 port_out, u64 a4);
static u64 sys_netsend(u64 sock, u64 buf, u64 len, u64 a4);
static u64 sys_netrecv(u64 sock, u64 buf, u64 maxlen, u64 a4);
static u64 sys_netclose(u64 sock, u64 a2, u64 a3, u64 a4);
static u64 sys_open(u64 path, u64 flags, u64 a3, u64 a4);
static u64 sys_close(u64 fd, u64 a2, u64 a3, u64 a4);
static u64 sys_stat(u64 path, u64 stat_buf, u64 a3, u64 a4);
static u64 sys_readdir(u64 path, u64 index, u64 dirent_buf, u64 a4);
static u64 sys_mkdir(u64 path, u64 a2, u64 a3, u64 a4);
static u64 sys_rmdir(u64 path, u64 a2, u64 a3, u64 a4);
static u64 sys_unlink(u64 path, u64 a2, u64 a3, u64 a4);
static u64 sys_write2(u64 fd, u64 buf, u64 len, u64 a4);
static u64 sys_readline(u64 buf, u64 maxlen, u64 a3, u64 a4);

static u64 sys_getch(u64 a1, u64 a2, u64 a3, u64 a4);
static u64 sys_uptime(u64 a1, u64 a2, u64 a3, u64 a4);
static u64 sys_meminfo(u64 buf, u64 a2, u64 a3, u64 a4);
void core_syscall_wp08a_init(void) {
    core_syscall_register(SYS_FORK, sys_fork);
    core_syscall_register(SYS_EXECVE, sys_execve);
    core_syscall_register(SYS_WAIT4, sys_wait4);
    core_syscall_register(SYS_KILL, sys_kill);
    core_syscall_register(SYS_GETPID, sys_getpid);
    core_syscall_register(SYS_GETPPID, sys_getppid);
    core_syscall_register(SYS_EXIT2, sys_exit2);
    core_syscall_register(SYS_PIPE, sys_pipe);
    core_syscall_register(SYS_DUP, sys_dup);
    core_syscall_register(SYS_DUP2, sys_dup2);
    core_syscall_register(SYS_MMAP, sys_mem_mmap);
    core_syscall_register(SYS_MUNMAP, sys_mem_munmap);
    core_syscall_register(SYS_MPROTECT, sys_mem_mprotect);
    core_syscall_register(SYS_BRK, sys_mem_brk);
    core_syscall_register(SYS_SIGNAL, sys_signal);
    core_syscall_register(SYS_SIGACTION, sys_sigaction);
    core_syscall_register(SYS_SIGRETURN, sys_sigreturn);
    core_syscall_register(SYS_CHDIR, sys_chdir);
    core_syscall_register(SYS_GETCWD, sys_getcwd);
    core_syscall_register(SYS_IOCTL, sys_ioctl);
    core_syscall_register(SYS_READ, sys_read);
    core_syscall_register(SYS_SELECT, sys_select);
    core_syscall_register(SYS_POLL, sys_poll);
    core_syscall_register(SYS_WRITE, sys_write);
    core_syscall_register(SYS_MAP_SOLIB, sys_map_solib);  /* WP-08b Batch 5 */
    /* WP-08cd: File operations + shell support */
    core_syscall_register(SYS_OPEN, sys_open);
    core_syscall_register(SYS_CLOSE, sys_close);
    core_syscall_register(SYS_STAT, sys_stat);
    core_syscall_register(SYS_READDIR, sys_readdir);
    core_syscall_register(SYS_MKDIR, sys_mkdir);
    core_syscall_register(SYS_RMDIR, sys_rmdir);
    core_syscall_register(SYS_UNLINK, sys_unlink);
    core_syscall_register(SYS_WRITE2, sys_write2);
    core_syscall_register(SYS_READLINE, sys_readline);
    core_syscall_register(SYS_GETCH, sys_getch);
    core_syscall_register(SYS_UPTIME, sys_uptime);  /* P2-04 */
    core_syscall_register(SYS_MEMINFO, sys_meminfo);  /* WP-09-FIX BUG-014 */
    /* 3.0.0-WP04-fix1 (bug 11): this memset ran at init time when
     * g_pipes is still NULL (the pipe table is LAZY - allocated on the
     * first pipe syscall, see pipes_ready()), so it wrote 8 zero bytes
     * to physical address 0x0. It was also wrong twice over even with
     * a table: sizeof(g_pipes) is the POINTER size (8), not the array
     * size, and the lazy allocation already memsets the whole table on
     * every successful kmalloc. Line removed; nothing else needed. */
}

/* ============================================================
 * WP-08cd: File operations + user-space shell support
 * ============================================================ */

/* SYS_OPEN(3): open a file path, return fd >= 0 or -1.
 * Maps to fs_vfs_open. flags: 0=read, 1=write, 2=read+write. */
static u64 sys_open(u64 path, u64 flags, u64 a3, u64 a4) {
    (void)a3; (void)a4;
    /* P5 fix: resolve relative paths against cwd before passing to VFS.
     * Old code passed "test.txt" directly to fs_vfs_open which rejected it
     * because fs_vfs_normalize requires absolute paths. */
    char resolved[256];
    if (resolve_user_path(path, resolved, sizeof(resolved)) < 0) return (u64)-1;
    int fs_vfs_fd = fs_vfs_open(resolved, (int)flags);
    if (fs_vfs_fd < 0) return (u64)-1;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    for (int i = 3; i < PROC_MAX_FDS; i++) {
        if (proc->fds[i].kind == 0) {
            proc->fds[i].kind = 1;
            proc->fds[i].fs_vfs_fd = fs_vfs_fd;
            return (u64)i;
        }
    }
    fs_vfs_close(fs_vfs_fd);
    return (u64)-1;  /* no free fd */
}

/* SYS_CLOSE(4): close a file descriptor. */
/* SYS_CLOSE(4): close a file descriptor.
 * BUG-001 FIX (P0): For pipe fds (kind 2/3), decrement reader_count /
 * writer_count and wake waiters. Without this, the count never reaches 0
 * so sys_read's EOF branch (`if (writer_count == 0) return 0`) is never
 * taken, causing permanent deadlock after any `cmd1 | cmd2` in ush. */
static u64 sys_close(u64 fd, u64 a2, u64 a3, u64 a4) {
    (void)a2; (void)a3; (void)a4;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    if (fd >= PROC_MAX_FDS) return (u64)-1;
    sys_proc_fd_t *pfd = &proc->fds[fd];
    if (pfd->kind == 0) return (u64)-1;
    int saved_kind = pfd->kind;
    int saved_pipe_id = pfd->pipe_id;
    int saved_vfs_fd = pfd->fs_vfs_fd;
    /* Mark free first so concurrent ops don't see stale state */
    pfd->kind = 0;
    pfd->pipe_id = 0;
    pfd->fs_vfs_fd = 0;
    if (saved_kind == 1) {
        fs_vfs_close(saved_vfs_fd);
    } else if (saved_kind == 2 || saved_kind == 3) {
        /* Decrement pipe reference count and wake any waiters */
        sys_pipe_t *pp = pipe_get(saved_pipe_id);
        if (pp) {
            if (saved_kind == 2) pp->reader_count--;
            else                  pp->writer_count--;
            /* P3-15: wake ALL waiters on close. */
            pipe_wake_all(pp->reader_waiters);
            pipe_wake_all(pp->writer_waiters);
            /* WP-fix-p2-p3-cleanup (pipe slot leak): mirror the
             * pipe_close_fd() fix - release the slot when the last end
             * is closed, or 32 pipe()/close() cycles exhaust the table
             * forever. */
            if (pp->reader_count <= 0 && pp->writer_count <= 0)
                pp->in_use = 0;
        }
    }
    return 0;
}

/* SYS_STAT(5): stat a file path. stat_buf points to a user buffer
 * of at least sizeof(fs_vfs_stat_t) bytes. Returns 0 or -1. */
static u64 sys_stat(u64 path, u64 stat_buf, u64 a3, u64 a4) {
    (void)a3; (void)a4;
    /* P5 fix: resolve relative paths. */
    char resolved[256];
    if (resolve_user_path(path, resolved, sizeof(resolved)) < 0) return (u64)-1;
    if (!access_ok_read(stat_buf, sizeof(fs_vfs_stat_t))) return (u64)-1;
    fs_vfs_stat_t st;
    if (fs_vfs_stat(resolved, &st) < 0) return (u64)-1;
    if (copy_to_user(stat_buf, &st, sizeof(st)) != 0) return (u64)-1;
    return 0;
}

/* SYS_READDIR(6): read directory entry by index.
 * (path, index, dirent_buf) → 0 on success, -1 on end/error. */
static u64 sys_readdir(u64 path, u64 index, u64 dirent_buf, u64 a4) {
    (void)a4;
    /* P5 fix: resolve relative paths. */
    char resolved[256];
    if (resolve_user_path(path, resolved, sizeof(resolved)) < 0) return (u64)-1;
    if (!access_ok_read(dirent_buf, sizeof(fs_vfs_dirent_t))) return (u64)-1;
    fs_vfs_dirent_t e;
    if (fs_vfs_readdir(resolved, (int)index, &e) < 0)
        return (u64)-1;
    if (copy_to_user(dirent_buf, &e, sizeof(e)) != 0) return (u64)-1;
    return 0;
}

/* SYS_MKDIR(7): create a directory. */
static u64 sys_mkdir(u64 path, u64 a2, u64 a3, u64 a4) {
    (void)a2; (void)a3; (void)a4;
    /* P5 fix: resolve relative paths. */
    char resolved[256];
    if (resolve_user_path(path, resolved, sizeof(resolved)) < 0) return (u64)-1;
    return (u64)fs_vfs_mkdir(resolved);
}

static u64 sys_rmdir(u64 path, u64 a2, u64 a3, u64 a4) {
    (void)a2; (void)a3; (void)a4;
    /* P5 fix: resolve relative paths. */
    char resolved[256];
    if (resolve_user_path(path, resolved, sizeof(resolved)) < 0) return (u64)-1;
    return (u64)fs_vfs_rmdir(resolved);
}

static u64 sys_unlink(u64 path, u64 a2, u64 a3, u64 a4) {
    (void)a2; (void)a3; (void)a4;
    /* P5 fix: resolve relative paths. */
    char resolved[256];
    if (resolve_user_path(path, resolved, sizeof(resolved)) < 0) return (u64)-1;
    return (u64)fs_vfs_unlink(resolved);
}

/* SYS_WRITE2(72): fd-aware write.
 * (fd, buf, len) → bytes written or -1.
 * fd=1 → console (stdout), fd=2 → console (stderr),
 * fd=pipe_write → pipe, fd=vfs → fs_vfs_write. */
static u64 sys_write2(u64 fd, u64 buf, u64 len, u64 a4) {
    (void)a4;
    /* P3-9 FIX: verify buf mapping (was only range-check). */
    if (!access_ok_read(buf, len)) return (u64)-1;
    user_proc_t *proc = user_process_current();
    if (!proc) return (u64)-1;
    if (fd >= PROC_MAX_FDS) return (u64)-1;
    sys_proc_fd_t *pfd = &proc->fds[fd];
    if (pfd->kind == 0) {
        /* fd not open: check if it's stdout/stderr (1 or 2) */
        if (fd == 1 || fd == 2) {
            /* BUG-0276 FIX (A2-12): same cli-atomic emission window as
             * the sys_write console fallback (WP-09-FIX BUG-023). The
             * old write2 path emitted character-by-character with
             * interrupts on, so concurrent user processes interleaved
             * on the serial console; the two write syscalls now behave
             * identically. */
            const char *p = (const char*)(uintptr_t)buf;
            u64 done = 0;
            while (done < len) {
                /* #12 (WP-fix-p2-p3-cleanup): UTF-8 sequence boundary
                 * chunking, same as the sys_write console fallback - a
                 * CJK glyph split across two cli windows painted as
                 * Latin-1 mojibake on the frame buffer. */
                u64 chunk = utf8_safe_chunk((const u8*)(p + done), len - done, 512);
                u64 eflags;
                __asm__ volatile("pushfq; popq %0; cli" : "=r"(eflags));
                /* BUG #130/#110 FIX (P1, WP-fix-critical-security): the
                 * WP06g1 UTF-8 fix only reached sys_write - this write2
                 * fallback still emitted BYTE-at-a-time putc, so every
                 * multi-byte CJK glyph painted as one solid block per
                 * byte (ush output, help tables, command echo).  The
                 * two write syscalls now REALLY behave identically:
                 * each chunk flows through the UTF-8 wide decoder. */
                /* 4.3: same TTY as sys_write (cross-write UTF-8) */
                core_tty_utf8_write((const u8*)(uintptr_t)(p + done),
                                    (u32)chunk);
                __asm__ volatile("pushq %0; popfq" : : "r"(eflags));
                done += chunk;
            }
            return len;
        }
        return (u64)-1;
    }
    if (pfd->kind == 1) {
        /* VFS fd: write to file.  Same DMA-address rule as sys_write: the
         * buffer is a ring-3 virtual address in a process with its own page
         * tables, and the block driver hands it to the device as a physical
         * address.  Bounce through the identity-mapped kernel heap. */
        if (len == 0) return 0;
        u8 *kbuf = (u8 *)kmalloc((u32)len);
        if (!kbuf) return (u64)-1;
        memcpy(kbuf, (const void*)(uintptr_t)buf, (u32)len);
        u64 wrc = (u64)fs_vfs_write(pfd->fs_vfs_fd, kbuf, (int)len);
        kfree(kbuf);
        return wrc;
    }
    if (pfd->kind == 3) {
        /* pipe-write fd */
        sys_pipe_t *p = pipe_get(pfd->pipe_id);
        if (!p) return (u64)-1;
        const u8 *src = (const u8*)(uintptr_t)buf;
        u64 written = 0;
        u64 irq_flags;
        while (written < len) {
            /* BUG-0276 FIX (A2-12): mirror the cli-atomic wait window
             * sys_write received in the BUG-0100 fix. The old write2
             * loop checked pipe_space_avail() UNPROTECTED and only then
             * (pages later) joined the writer wait queue — a timer
             * preemption in that open window let a reader drain the
             * pipe and call pipe_wake_one(writer_waiters) while the
             * queue was still empty: the wake was lost, write2 then
             * enqueued and blocked forever with space already
             * available (lost-wakeup hang on the write2 path). Check +
             * enqueue + block are now one cli-atomic window, exactly
             * the sys_write shape; the wake ordering matches too
             * (leave the window before the copy, wake the reader after
             * the data is in the buffer, recheck space after the wake
             * by looping instead of the old break-on-still-full short
             * write). */
            __asm__ volatile("pushfq; popq %0; cli" : "=r"(irq_flags));
            while (pipe_space_avail(p) == 0) {
                /* BUG-0276 FIX (A2-12): mirror sys_write's P6 rule for a
                 * FULL pipe with NO reader: fail instead of blocking
                 * forever. The old write2 branch unconditionally joined
                 * the writer wait queue, so a full pipe whose reader had
                 * gone parked the writer permanently (pipe_wait_all only
                 * fires on close of a remaining end). Same semantics as
                 * sys_write: with buffer space left, the data is still
                 * accepted even with 0 readers (a later forked reader
                 * may pick it up); with a full buffer and no reader the
                 * data can never be consumed - return what was written
                 * (or -1 if nothing). */
                if (p->reader_count == 0) {
                    if (irq_flags & 0x200) __asm__ volatile("sti");
                    return written > 0 ? written : (u64)-1;
                }
                /* P3-15: wait queue (FIFO), not single slot. */
                int my_tid = core_kthread_current_tid();
                pipe_wait_add(p->writer_waiters, my_tid);
                core_kthread_block();
                pipe_wait_remove(p->writer_waiters, my_tid);
                /* BUG-0276 FIX: woken inside the cli window - the
                 * block saved IF=0 (BUG-0103 restores it exactly),
                 * re-enable before the space recheck loops. */
                if (irq_flags & 0x200) __asm__ volatile("sti");
            }
            /* #9 (WP-fix-p2-p3-cleanup): writer-side data race, mirror
             * of the sys_write fix - the old code left the cli window
             * BEFORE the copy, so two writers could see the same space
             * and overwrite each other's bytes while both advanced
             * write_pos.  Space check + copy + write_pos writeback are
             * now ONE cli-atomic window; wake after the restore. */
            u32 space = pipe_space_avail(p);
            u32 to_copy = (u32)((len - written < space) ? (len - written) : space);
            u32 wpos = p->write_pos % PIPE_BUF_SIZE;
            if (wpos + to_copy > PIPE_BUF_SIZE) to_copy = PIPE_BUF_SIZE - wpos;
            memcpy(p->buf + wpos, src + written, to_copy);
            p->write_pos += to_copy;
            written += to_copy;
            if (irq_flags & 0x200) __asm__ volatile("sti");
            /* P3-15: wake ONE reader (FIFO). */
            pipe_wake_one(p->reader_waiters);
        }
        return written;
    }
    return (u64)-1;
}

/* SYS_READLINE(73): read a line from keyboard.
 * (buf, maxlen) → bytes read (not including \n) or 0.
 * WP-08cd: Reads raw characters from keyboard queue, echoes them,
 * handles backspace. Does NOT use the kernel's global readline
 * state (g_line/g_line_ready) to avoid interference between
 * the kernel shell and ush. */
static u64 sys_readline(u64 buf, u64 maxlen, u64 a3, u64 a4) {
    (void)a3; (void)a4;
    /* P3-9 FIX: verify buf mapping (was only range-check). */
    if (maxlen == 0) return 0;
    if (maxlen > 255) maxlen = 255;
    if (!access_ok_read(buf, maxlen)) return (u64)-1;
    char line[256];
    int len = 0;
    for (;;) {
        /* WP-11b-fix5 (WP-03-P2-02): a timed block instead of the bare
         * sti;hlt park - the same primitive and period as the stdin wait
         * of sys_read (SYSREAD_KEY_POLL_MS).  The queue is polled first;
         * the bare park stays only as the fallback of a full timer table,
         * as ONE asm block so no scheduling point splits the pair. */
        int k = driver_input_keyboard_getch();
        if (k < 0) {
            if (core_kthread_sleep_ms(SYSREAD_KEY_POLL_MS) != 0)
                __asm__ volatile("sti; hlt" ::: "memory");
            continue;
        }
        if (k == 0x0A || k == 0x0D) {
            /* Enter: finish line */
            screen_console_putc('\n');
            break;
        }
        if (k == 0x08 || k == 0x7F) {
            /* Backspace */
            if (len > 0) {
                len--;
                screen_console_putc('\b');
                screen_console_putc(' ');
                screen_console_putc('\b');
            }
            continue;
        }
        if (k >= 0x20 && k < 0x7F && len < (int)maxlen - 1) {
            line[len++] = (char)k;
            screen_console_putc((char)k);
        }
    }
    line[len] = 0;
    memcpy((void*)(uintptr_t)buf, line, (u64)len);
    ((char*)(uintptr_t)buf)[len] = 0;  /* null-terminate user buffer */
    return (u64)len;
}

/* SYS_GETCH(74): read one raw character from keyboard (no echo, no line edit).
 * Returns the ASCII key, or -1 if no key available. Non-blocking. */
static u64 sys_getch(u64 a1, u64 a2, u64 a3, u64 a4) {
    (void)a1;(void)a2;(void)a3;(void)a4;
    int k = driver_input_keyboard_getch();
    if (k < 0) return (u64)-1;
    return (u64)k;
}

/* P2-04 FIX: SYS_UPTIME(75): return milliseconds since boot from the kernel
 * PIT-driven tick counter. Replaces the hardcoded date string in ush. */
static u64 sys_uptime(u64 a1, u64 a2, u64 a3, u64 a4) {
    (void)a1;(void)a2;(void)a3;(void)a4;
    return core_timer_now_ms();
}

/* WP-09-FIX BUG-014: SYS_MEMINFO(76): fill a user buffer with REAL PMM
 * numbers (total/used/free bytes) so ush `free` no longer prints
 * hardcoded fake data (it claimed 128 MiB total on a 512 MiB VM). */
static u64 sys_meminfo(u64 buf, u64 a2, u64 a3, u64 a4) {
    (void)a2;(void)a3;(void)a4;
    mem_pmm_stats_t s;
    mem_pmm_get_stats(&s);
    u64 out[3];
    out[0] = s.total_bytes;
    out[1] = s.used_bytes;
    out[2] = s.free_bytes;
    if (copy_to_user(buf, out, sizeof(out)) < 0) return (u64)-1;
    return 0;
}

/* ============================================================
 * WP-10-wp08fix1: links / permissions / net bridge / process table
 * Syscalls 96-102 backing the new ush toolset. All of them route to
 * the REAL kernel implementations (fs_vfs_*, the WP-06 network shell
 * commands, the scheduler task table) - no stubs.
 * ============================================================ */

/* SYS_SYMLINK(96): create a symbolic link. (target, linkpath) -> 0/-1. */
static u64 sys_symlink(u64 target, u64 linkpath, u64 a3, u64 a4) {
    (void)a3; (void)a4;
    char t[256], l[256];
    if (resolve_user_path(target, t, sizeof(t)) < 0) return (u64)-1;
    if (resolve_user_path(linkpath, l, sizeof(l)) < 0) return (u64)-1;
    /* WP-10-wp08fix1: pass the real fs_vfs error code through (the ush
     * tools print it for diagnostics). */
    return (u64)(long)fs_vfs_symlink(t, l);
}

/* SYS_READLINK(97): read a symlink target. (path, buf, cap) -> len/-1. */
static u64 sys_readlink(u64 path, u64 buf, u64 cap, u64 a4) {
    (void)a4;
    char p[256];
    if (!valid_user_ptr(buf) || cap == 0 || cap > 1024) return (u64)-1;
    if (resolve_user_path(path, p, sizeof(p)) < 0) return (u64)-1;
    char target[256];
    int n = fs_vfs_readlink(p, target, sizeof(target));
    if (n < 0) return (u64)-1;
    if (n > (int)cap - 1) n = (int)cap - 1;
    if (copy_to_user(buf, target, (u64)n) < 0) return (u64)-1;
    /* NUL-terminate for the user (the byte after the copied target). */
    {
        char z = 0;
        copy_to_user(buf + n, &z, 1);
    }
    return (u64)n;
}

/* SYS_LINK(98): create a hard link. (oldpath, newpath) -> 0/-1. */
static u64 sys_link(u64 oldpath, u64 newpath, u64 a3, u64 a4) {
    (void)a3; (void)a4;
    char o[256], nn[256];
    if (resolve_user_path(oldpath, o, sizeof(o)) < 0) return (u64)-1;
    if (resolve_user_path(newpath, nn, sizeof(nn)) < 0) return (u64)-1;
    return (u64)(long)fs_vfs_link(o, nn);
}

/* SYS_CHMOD(99): change permission bits. (path, mode) -> 0/-1. */
static u64 sys_chmod(u64 path, u64 mode, u64 a3, u64 a4) {
    (void)a3; (void)a4;
    char p[256];
    if (resolve_user_path(path, p, sizeof(p)) < 0) return (u64)-1;
    return (u64)(long)fs_vfs_chmod(p, (u32)(mode & 07777));
}

/* SYS_CHOWN(100): change owner. (path, uid, gid) -> 0/-1. */
static u64 sys_chown(u64 path, u64 uid, u64 gid, u64 a4) {
    (void)a4;
    char p[256];
    if (resolve_user_path(path, p, sizeof(p)) < 0) return (u64)-1;
    return (u64)(long)fs_vfs_chown(p, (u32)uid, (u32)gid);
}

/* Copy a NUL-terminated string from user memory. Returns 0 on success,
 * -1 if unmapped/too long. */
static int copy_user_str(u64 src, char *dst, int cap) {
    if (!access_ok_str(src)) return -1;
    const char *p = (const char*)(uintptr_t)src;
    u64 n = 0;
    while (n < (u64)cap - 1 && p[n] != '\0') n++;
    if (p[n] != '\0') return -1;             /* ran past cap */
    if (copy_from_user(dst, src, n + 1) != 0) return -1;
    dst[n] = 0;
    return 0;
}

/* ================================================================
 * WP-10-tui: kernel socket API exposed to ring3 (SYS 103-109).
 * Socket ids come from the net stack's own table (MAX_SOCKETS), NOT
 * from the process fd table: they do not participate in dup/select/
 * poll/fork.  Buffers cross the ring boundary through the same
 * copy_from_user/copy_to_user paths the fs syscalls use.
 * ================================================================ */
#define OC_NET_SOCK_BUF_MAX 4096

static u64 sys_socket(u64 type, u64 a2, u64 a3, u64 a4) {
    (void)a2; (void)a3; (void)a4;
    if (type != SOCK_TCP && type != SOCK_UDP) return (u64)-1;
    int r = net_socket((int)type);
    return (r < 0) ? (u64)-1 : (u64)r;
}

static u64 sys_netbind(u64 sock, u64 ip, u64 port, u64 a4) {
    (void)a4;
    return (net_bind((int)sock, (u32)ip, (u16)port) == 0) ? 0 : (u64)-1;
}

static u64 sys_netconnect(u64 sock, u64 ip, u64 port, u64 a4) {
    (void)a4;
    return (net_connect((int)sock, (u32)ip, (u16)port) == 0) ? 0 : (u64)-1;
}

static u64 sys_netaccept(u64 lsock, u64 ip_out, u64 port_out, u64 a4) {
    (void)a4;
    u32 ip = 0; u16 port = 0;
    int r = net_accept((int)lsock, &ip, &port);
    if (r < 0) return (u64)-1;
    if (valid_user_ptr(ip_out) &&
        copy_to_user(ip_out, &ip, 4) != 0) return (u64)-1;
    if (valid_user_ptr(port_out) &&
        copy_to_user(port_out, &port, 2) != 0) return (u64)-1;
    return (u64)r;
}

static u64 sys_netsend(u64 sock, u64 buf, u64 len, u64 a4) {
    (void)a4;
    if (len == 0) return 0;
    if (len > OC_NET_SOCK_BUF_MAX) return (u64)-1;
    if (!valid_user_ptr(buf)) return (u64)-1;
    u8 kbuf[OC_NET_SOCK_BUF_MAX];
    if (copy_from_user(kbuf, buf, len) != 0) return (u64)-1;
    int r = net_send((int)sock, kbuf, (int)len);
    return (r < 0) ? (u64)-1 : (u64)r;
}

static u64 sys_netrecv(u64 sock, u64 buf, u64 maxlen, u64 a4) {
    (void)a4;
    if (maxlen == 0) return 0;
    if (maxlen > OC_NET_SOCK_BUF_MAX) maxlen = OC_NET_SOCK_BUF_MAX;
    if (!valid_user_ptr(buf)) return (u64)-1;
    u8 kbuf[OC_NET_SOCK_BUF_MAX];
    int r = net_recv((int)sock, kbuf, (int)maxlen);
    if (r < 0) return (u64)-1;
    if (r > 0 && copy_to_user(buf, kbuf, (u64)r) != 0) return (u64)-1;
    return (u64)r;
}

static u64 sys_netclose(u64 sock, u64 a2, u64 a3, u64 a4) {
    (void)a2; (void)a3; (void)a4;
    return (net_close((int)sock) == 0) ? 0 : (u64)-1;
}

/* SYS_NETCMD(101): run a WP-06 network command body in the kernel and
 * capture its REAL output for the user-space tools (ifconfig/ping/
 * netstat/wget).  3.0.0-WP03: the shell's captured-execution path is
 * gone; the syscall calls the net service's exported bridge
 * (net_netcmd_captured), which dispatches the identical bodies
 * through the core_kcap capture machinery.  (op, arg, out, cap) ->
 * 0/-1. */
static u64 sys_netcmd(u64 op, u64 arg, u64 out, u64 cap) {
    char argbuf[250];
    if (!valid_user_ptr(out) || cap == 0 || cap > 8192) return (u64)-1;
    if (op == 3) {
        argbuf[0] = 0;               /* netstat: no argument */
    } else if (op == 1) {
        /* WP-11b: ifconfig takes "hw <aa:bb:cc:dd:ee:ff" (station-address
         * write); no argument still means status only. */
        if (copy_user_str(arg, argbuf, sizeof(argbuf)) < 0) argbuf[0] = 0;
    } else if (op == 2 || op == 4) { /* ping / wget: host (+ port/path) */
        if (copy_user_str(arg, argbuf, sizeof(argbuf)) < 0) return (u64)-1;
    } else {
        return (u64)-1;
    }
    {
        /* WP-10-wp08fix1: kmalloc'd per call (was an 8 KiB static - the
         * kernel .bss must stay below the 0x400000 identity-window
         * boundary, see the historical editor.c).
         *
         * v2.0.0 group O fix: re-enable interrupts around the captured
         * execution (same root cause as the sys_l1svc fix): the int
         * 0x80 gate clears IF on entry, and the net bodies reached
         * through this bridge (ifconfig MMIO polls, ping ICMP reply
         * wait, dhcp DISCOVER/OFFER timeouts) are driven by IRQ/tick
         * time.  With IF held clear those waits spin forever. */
        char *kout = (char *)kmalloc(8192);
        if (!kout) return (u64)-1;
        __asm__ volatile("sti");
        extern int net_netcmd_captured(u32 op, const char *arg, char *out, int cap);
        net_netcmd_captured((u32)op, argbuf, kout, 8192);
        __asm__ volatile("cli");
        int n = (int)strlen(kout);
        if (n > (int)cap - 1) n = (int)cap - 1;
        int rc = copy_to_user(out, kout, (u64)n);
        if (rc == 0) {
            char z = 0;
            copy_to_user(out + n, &z, 1);
        }
        kfree(kout);
        if (rc < 0) return (u64)-1;
    }
    return 0;
}

/* SYS_PS(102): copy the live task table to user space.
 * (buf, cap) -> entry count / -1. The kernel-side entry layout is
 * core_sched_task_info_t (tid/state/priority/name[32]/cpu ticks); the
 * user-side mirror lives in userprogs/ush.c. */
static u64 sys_ps(u64 buf, u64 cap, u64 a3, u64 a4) {
    (void)a3; (void)a4;
    if (!valid_user_ptr(buf)) return (u64)-1;
    if (cap < sizeof(core_sched_task_info_t) ||
        cap > sizeof(core_sched_task_info_t) * 64) return (u64)-1;
    int max = (int)(cap / sizeof(core_sched_task_info_t));
    {
        /* P0fix2 BUG-0034 (A2-4): ktab was a fixed 3584-byte stack array on
         * a small kernel thread stack (entry frame plus a nested timer IRQ
         * on top left almost no headroom on a 1-page stack).  Size it for
         * the caller's cap and take it from the heap instead. */
        core_sched_task_info_t *ktab =
            (core_sched_task_info_t *)kmalloc(sizeof(core_sched_task_info_t) * (u64)max);
        if (!ktab) return (u64)-1;
        int n = core_sched_task_info_get(ktab, max);
        if (n < 0) { kfree(ktab); return (u64)-1; }
        if (copy_to_user(buf, ktab, (u64)n * sizeof(core_sched_task_info_t)) < 0) {
            kfree(ktab);
            return (u64)-1;
        }
        kfree(ktab);
        return (u64)n;
    }
}

/* Register the WP-10-wp08fix1 syscalls. Called from usermode_init(). */
void core_syscall_wp08fix1_init(void) {
    core_syscall_register(SYS_SYMLINK, sys_symlink);
    core_syscall_register(SYS_READLINK, sys_readlink);
    core_syscall_register(SYS_LINK, sys_link);
    core_syscall_register(SYS_CHMOD, sys_chmod);
    core_syscall_register(SYS_CHOWN, sys_chown);
    core_syscall_register(SYS_NETCMD, sys_netcmd);
    core_syscall_register(SYS_PS, sys_ps);
    /* WP-10-tui: socket API for ring3. */
    core_syscall_register(SYS_SOCKET, sys_socket);
    core_syscall_register(SYS_NETBIND, sys_netbind);
    core_syscall_register(SYS_NETCONNECT, sys_netconnect);
    core_syscall_register(SYS_NETACCEPT, sys_netaccept);
    core_syscall_register(SYS_NETSEND, sys_netsend);
    core_syscall_register(SYS_NETRECV, sys_netrecv);
    core_syscall_register(SYS_NETCLOSE, sys_netclose);
}

/* SYS_L1SVC(110): route one ring-3 service call to the owning L0
 * service's l1_dispatch (see services/l1/l1svc_defs.h).  The category
 * arrives as a NUMBER; the number->folder-name mapping and the
 * per-service op numbering both live in l1svc_defs.h.  Output is a
 * NUL-terminated text buffer rendered by the service itself.
 * (cat, op, arg, out, cap) -> 0/-1; `cap` arrives through
 * core_syscall_arg5() (the 5th argument slot, r8). */
static u64 sys_l1svc(u64 cat, u64 op, u64 arg, u64 out) {
    u64 cap = core_syscall_arg5();
    /* 3.0.0-WP03 G4: the OCIRE log agent calls the power sleep with
     * out=0/cap=0 (fire-and-forget, no status line wanted - its
     * source is frozen on the OCIRE side).  Accept that spelling:
     * the service renders into a kernel scratch buffer and the
     * copy-back is skipped.  Anything else with a bad out stays an
     * error, exactly as before. */
    static char kout_scratch[256];   /* task-context only (syscalls
                                      * never nest in one task) */
    char *kout;
    int no_copy = 0;
    if (out == 0) {
        if (cap != 0) return (u64)-1;
        kout = kout_scratch;
        cap = sizeof(kout_scratch);
        no_copy = 1;
    } else {
        /* 3.0.0-WP06g2: the L1SVC text-surface cap ceiling rises
         * 8192 -> 32768: help -a renders the FULL 274-program
         * registry with the bilingual per-program hints (~12 KiB);
         * 8192 truncated it mid-list (an English-era inherited
         * limit - the plain name-only listing never approached it).
         * Callers still pass their own cap; only the guard rail
         * moves.  (sys_netcmd keeps its 8192.) */
        if (!valid_user_ptr(out) || cap == 0 || cap > 32768) return (u64)-1;
        kout = (char *)kmalloc(cap);
        if (!kout) return (u64)-1;
    }
    const char *cat_name = L1SVC_CAT_NAME((u32)cat);
    if (!cat_name) {
        if (!no_copy) kfree(kout);
        return (u64)-1;
    }
    /* 3.0.0-WP03 G4: the OCIRE log agent appends kernel-log snapshots
     * of up to 4096 bytes in ONE LOG_APPEND call (its klog[4096]
     * buffer) - the generic 256-byte arg cap would refuse it.  The
     * category gets a dedicated stack buffer (kernel stacks are 10
     * pages = 40 KiB, so 4 KiB is safe).  All other categories keep
     * the 256-byte contract unchanged. */
    char karg_ocire[4096];
    char karg[256];
    char *argbuf = karg;
    int    argcap = (int)sizeof(karg);
    if (cat == L1SVC_CAT_OCIRE) {
        argbuf = karg_ocire;
        argcap = (int)sizeof(karg_ocire);
    }
    argbuf[0] = 0;
    if (arg) {
        if (copy_user_str(arg, argbuf, argcap) < 0) {
            if (!no_copy) kfree(kout);
            return (u64)-1;
        }
    }
    kout[0] = 0;
    /* The service's own return code (command exit status) is NOT the
     * syscall status: a service that ran and reported "usage error" or
     * "device not present" in its text output still completed the call
     * successfully.  Only an unrouteable category/op returns -1.
     *
     * v2.0.0 group N fix: re-enable interrupts around the dispatch.
     * The syscall entry (int 0x80, interrupt gate) clears IF, and the
     * service bodies run with the captured-output primitive can spend
     * hundreds of milliseconds in device-wait loops whose timeouts are
     * driven by the timer tick (e.g. paralleltest nibble handshake,
     * usb_storage_test enumeration).  With IF held clear the tick
     * never advances and those loops spin forever (same root cause as
     * the sys_read sti;hlt pair below).  Nested IRQs during the
     * dispatch are ordinary kernel re-entrancy: they iretq straight
     * back into the syscall context, exactly like every other syscall
     * that runs with interrupts enabled. */
    __asm__ volatile("sti");
    int rc = svc_framework_dispatch(cat_name, (u32)op,
                                        argbuf[0] ? argbuf : 0, kout, (int)cap);
    __asm__ volatile("cli");
    if (no_copy) {
        /* fire-and-forget spelling: the status line went to the
         * scratch buffer; nothing is copied back */
        return (rc < 0) ? (u64)-1 : 0;
    }
    if (rc < 0 && kout[0] == 0) {
        /* dispatch refused the op outright (unknown op): syscall error */
        kfree(kout);
        return (u64)-1;
    }
    {
        u64 n = strlen(kout);
        if (n > cap - 1) n = cap - 1;
        int cpy = copy_to_user(out, kout, n);
        if (cpy == 0) {
            char z = 0;
            copy_to_user(out + n, &z, 1);
        }
        kfree(kout);
        return (cpy == 0) ? 0 : (u64)-1;
    }
}

void core_syscall_l1svc_init(void) {
    core_syscall_register(SYS_L1SVC, sys_l1svc);
}
