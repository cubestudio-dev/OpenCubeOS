/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS WP-08cd - User-space Shell (ush)
 *
 * A ring-3 shell that uses syscalls for all I/O:
 * - SYS_READLINE(73) for keyboard input (with line editing)
 * - SYS_WRITE2(72) for output (console/pipe/file)
 * - SYS_FORK(10) + SYS_EXECVE(11) + SYS_WAIT4(12) for command execution
 * - SYS_PIPE(20) + SYS_DUP2(51) for pipes
 * - SYS_OPEN(3) + SYS_CLOSE(4) for file redirect
 *
 * Features: prompt, fork+exec, pipe (|), redirect (> >> <),
 * environment variables ($VAR), built-in commands (cd, exit, export,
 * alias, unalias, history).
 */

#define SYS_WRITE    1
#define SYS_EXIT2   16
#define SYS_FORK    10
#define SYS_EXECVE  11
#define SYS_WAIT4   12
#define SYS_PIPE    20
#define SYS_DUP     50
#define SYS_DUP2    51
#define SYS_CHDIR   60
#define SYS_GETCWD  61
#define SYS_OPEN     3
#define SYS_CLOSE    4
#define SYS_READ     70
#define SYS_WRITE2  72
#define SYS_READLINE 73
#define SYS_GETCH      74
#define SYS_UPTIME     75   /* P2-04: kernel tick counter */
#define SYS_MEMINFO    76   /* WP-09-FIX BUG-014: real PMM stats */

/* Additional syscalls for built-in tools */
#define SYS_STAT     5
#define SYS_READDIR  6
#define SYS_MKDIR    7
#define SYS_RMDIR    8
#define SYS_UNLINK   9
#define SYS_KILL    13
#define SYS_GETPID  14

/* WP-10-wp08fix1: links, permissions, network bridge, process table */
#define SYS_SYMLINK  96
#define SYS_READLINK 97
#define SYS_LINK     98
#define SYS_CHMOD    99
#define SYS_CHOWN   100
#define SYS_NETCMD  101
#define SYS_PS      102
#define SYS_L1SVC   110

/* 3.0.0-WP04: the SVC dispatch table is GONE from ush.  Every former
 * table row is now its own ring-3 app (ocos/l1apps/<name>/main.c, a
 * thin l1svc_main() wrapper over ocos/interface/l1_api_syscall.h); ush
 * reaches them like any other program through fork + execve + the
 * generated OC_USERPROGS registry.  G5: the file tools, the net bridge
 * tools and the nano/vi editor moved out the same way (see the
 * `3.0.0-WP04: ... moved to src/L1/<name>/` markers below); the shell
 * keeps only its own process-state builtins
 * (cd/exit/help/export/alias/unalias/history/set/env/jobs/fg/bg) plus
 * the line editor. */

/* SYS_NETCMD bridge op codes (kernel net_core.c contract) */
#define NETCMD_IFCONFIG  1
#define NETCMD_PING      2
#define NETCMD_NETSTAT   3
#define NETCMD_WGET      4

/* 3.0.0-WP04 G5: USH_TYPE_* moved to ocos/interface/l1_fs_api.h (only
 * the moved file-tool apps use them now). */

typedef unsigned long u64;
/* VFS on-wire structures - must match kernel layout (vfs.h, VFS_NAME_LEN=64).
 * The kernel's sys_readdir/sys_stat memcpy sizeof(vfs_dirent_t / vfs_stat_t)
 * bytes into our buffer, so our struct size must equal the kernel's.
 * WP-10-wp08fix1: fs_vfs_stat_t grew mode/uid/gid/nlink - mirrored here.
 * 3.0.0-WP04 G5: the shared copy of these structs now lives in
 * ocos/interface/l1_fs_api.h; ush_stat and ush_ps_entry are GONE from
 * here (all their users became apps) - ush keeps ush_dirent for Tab file-name
 * completion. */
struct ush_dirent {
    char name[64];
    int  type;
    u64  inode;
};
/* 3.0.0-WP04 G5: ush_ps_entry moved to
 * ocos/interface/l1_api_syscall.h (ps/top apps). */

/* Inline syscall wrappers */
static inline long syscall0(long n) {
    long r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n) : "rcx","r11","memory");
    return r;
}
static inline long syscall1(long n, long a) {
    long r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "D"(a) : "rcx","r11","memory");
    return r;
}
static inline long syscall2(long n, long a, long b) {
    long r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n),"D"(a),"S"(b) : "rcx","r11","memory");
    return r;
}
static inline long syscall3(long n, long a, long b, long c) {
    long r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n),"D"(a),"S"(b),"d"(c) : "rcx","r11","memory");
    return r;
}

#define sys_write(fd, buf, len)  syscall3(SYS_WRITE2, (fd), (long)(buf), (len))
#define sys_readline(buf, max)   syscall2(SYS_READLINE, (long)(buf), (max))
#define sys_read1(buf)            syscall3(SYS_READ, 0, (long)(buf), 1)
#define sys_getch()           syscall0(SYS_GETCH)
#define sys_fork()               syscall0(SYS_FORK)
#define sys_execve(path, argv, envp) syscall3(SYS_EXECVE, (long)(path), (long)(argv), (long)(envp))
/* SYS_WAIT4 is 4-arg; spell the status_ptr (0 = not collected) so the
 * call site can never leak stale register state into the kernel. */
#define sys_wait4(pid)           syscall2(SYS_WAIT4, (pid), 0)
#define sys_exit2(code)          syscall1(SYS_EXIT2, (code))
#define sys_pipe(fds)            syscall1(SYS_PIPE, (long)(fds))
#define sys_dup(old)             syscall2(SYS_DUP, (old), 0)
#define sys_dup2(old, new)       syscall2(SYS_DUP2, (old), (new))
#define sys_chdir(path)          syscall1(SYS_CHDIR, (long)(path))
#define sys_open(path, flags)    syscall2(SYS_OPEN, (long)(path), (flags))
#define sys_close(fd)            syscall1(SYS_CLOSE, (fd))
#define sys_readdir(path, idx, buf) syscall3(SYS_READDIR, (long)(path), (long)(idx), (long)(buf))
#define sys_getpid()                syscall0(SYS_GETPID)
#define sys_l1svc(cat, op, arg, out, cap) syscall5(SYS_L1SVC, (long)(cat), (long)(op), (long)(arg), (long)(out), (long)(cap))

/* 3.0.0-WP04 G5: the fs/proc/mem/net macro wrappers below moved to
 * ocos/interface/l1_api_syscall.h as static inline functions (sys_read/sys_stat/
 * sys_mkdir/sys_rmdir/sys_unlink/sys_kill/sys_getcwd/sys_uptime/
 * sys_meminfo/sys_symlink/sys_readlink/sys_link/sys_chmod/sys_chown/
 * sys_netcmd/sys_ps) - only the migrated tool apps use them now. */

/* 5-argument syscall (v2.0.0: SYS_L1SVC needs it). */
static inline long syscall5(long n, long a, long b, long c, long d, long e) {
    long r;
    register long r10 __asm__("r10") = d;
    register long r8  __asm__("r8")  = e;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8) : "rcx", "r11", "memory");
    return r;
}

/* 3.0.0-WP04-fix1: the L1SVC category/op numbers come from the SAME
 * generated mirror every other L1 app uses (ocos/interface/l1_svc_ops.h) -
 * ush previously hand-spelled its op constants, which is how the WP-08
 * era constants drifted from the numbering contract. */
#include "l1_svc_ops.h"
#include "l1_i18n_api.h"   /* WP06g2: tr_() + the per-app tables */

/* String helpers (no libc) */
static int strlen_(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}
static int streq(const char *a, const char *b) {
    int i = 0;
    while (a[i] && a[i] == b[i]) i++;
    return a[i] == 0 && b[i] == 0;
}
static int __attribute__((unused)) strncmp_(const char *a, const char *b, int n) {
    for (int i = 0; i < n; i++) {
        if (a[i] != b[i]) return a[i] - b[i];
        if (!a[i]) return 0;
    }
    return 0;
}
static void strcpy_(char *d, const char *s) {
    int i = 0;
    while (s[i]) { d[i] = s[i]; i++; }
    d[i] = 0;
}
static void strncpy_(char *d, const char *s, int n) {
    int i = 0;
    while (s[i] && i < n - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}
static void strcat_(char *d, const char *s) {
    int dl = strlen_(d);
    int i = 0;
    while (s[i]) { d[dl + i] = s[i]; i++; }
    d[dl + i] = 0;
}
static void __attribute__((unused)) memset_(void *d, int c, int n) {
    char *p = (char*)d;
    for (int i = 0; i < n; i++) p[i] = (char)c;
}
static int isspace_(char c) { return c == ' ' || c == '\t'; }

/* Parse decimal integer (returns 0 on no digits).
 * 3.0.0-WP04-fix1: exit was the last caller (it took an exit-code
 * argument); kept for future callers, marked unused like the other
 * kept helpers so the 0-warning gate stays green. */
static int __attribute__((unused)) atoi_(const char *s) {
    int n = 0;
    int sign = 1;
    int i = 0;
    if (s[0] == '-') { sign = -1; i = 1; }
    else if (s[0] == '+') i = 1;
    while (s[i] >= '0' && s[i] <= '9') {
        n = n * 10 + (s[i] - '0');
        i++;
    }
    return n * sign;
}

/* 3.0.0-WP04 G5: strstr_/strcmp_ moved to ocos/interface (l1_fs_api.h
 * carries strstr_; l1_api_syscall.h carries strcmp_) - grep/awk/sort are
 * apps now. */

/* ==================================================================
 * WP-compat-and-security-hardening B6: the long-output pager.
 *
 * `help -a` dumps ~300 lines and the top scrolls away before it can
 * be read.  While the pager is active, puts_/putc_ CAPTURE the output
 * into a line buffer instead of emitting it; pager_end() then either
 * passes a short burst (<= one screen) straight through, or enters
 * the viewer:
 *   PgDn (keycode 0x87, ANSI [6~)  - forward one screen
 *   PgUp (keycode 0x86, ANSI [5~)  - back one screen
 *   space - forward; q / Enter - leave the viewer (rest is dropped)
 * Keys are read through sys_read(0, &c, 1) - the kernel's blocking
 * key read (the sti;hlt park behind it burns no CPU).  No new kernel
 * interface: the keycodes are what the keyboard/serial drivers
 * already enqueue for those keys.
 * ================================================================== */
#define PAGER_MAX_LINES    480   /* help -a measures ~311 lines */
#define PAGER_LINE_BYTES   100
#define PAGER_SCREEN_ROWS  24    /* one classic text screen */
#define PAGER_KEY_PGUP     0x86
#define PAGER_KEY_PGDN     0x87

static char g_pager_lines[PAGER_MAX_LINES][PAGER_LINE_BYTES];
static int  g_pager_count;
static int  g_pager_active;
static int  g_pager_overflow;

static const char *env_get(const char *name);   /* B9: PAGER switch (defined below) */
static void pager_begin(void) {
    /* B9: PAGER=off/0 in the environment disables the viewer - the
     * non-interactive test drivers export it so `help -a` streams
     * instead of waiting for PgDn keys that will never come. */
    const char *pg = env_get("PAGER");
    if (pg[0] == 'o' || pg[0] == '0') {   /* off / 0 */
        g_pager_count = 0;
        g_pager_active = 0;
        g_pager_overflow = 0;
        return;
    }
    g_pager_count = 0;
    g_pager_active = 1;
    g_pager_overflow = 0;
}

/* Capture one output string, splitting at '\n' (an exact capture of
 * the stream semantics - the bytes leave through pager_end instead). */
static void pager_feed(const char *s) {
    if (g_pager_overflow) return;      /* capacity exceeded: passthrough mode */
    while (*s) {
        if (g_pager_count >= PAGER_MAX_LINES) {
            /* Over capacity: dump what we hold in order, then stream
             * the remainder directly (the pager degrades to a plain
             * passthrough instead of truncating silently). */
            g_pager_overflow = 1;
            for (int i = 0; i < g_pager_count; i++) {
                sys_write(1, g_pager_lines[i], strlen_(g_pager_lines[i]));
                sys_write(1, "\n", 1);
            }
            g_pager_active = 0;
            return;
        }
        char *dst = g_pager_lines[g_pager_count];
        int n = 0;
        while (*s && *s != '\n' && n < PAGER_LINE_BYTES - 1) dst[n++] = *s++;
        dst[n] = 0;
        if (*s == '\n') s++;
        g_pager_count++;
    }
}

static void pager_render_status(int top, int end) {
    char bar[PAGER_LINE_BYTES];
    int o = 0;
    const char pre[] = "[-- lines ";
    for (int i = 0; pre[i] && o < 96; i++) bar[o++] = pre[i];
    o += 0;   /* numbers below appended manually */
    char n[12];
    /* from-line */
    int v = top + 1, k = 0;
    if (v == 0) n[k++] = '0';
    while (v > 0 && k < 10) { n[k++] = '0' + (v % 10); v /= 10; }
    for (int i = k - 1; i >= 0 && o < 96; i--) bar[o++] = n[i];
    if (o < 96) bar[o++] = '-';
    /* to-line */
    v = end, k = 0;
    if (v == 0) n[k++] = '0';
    while (v > 0 && k < 10) { n[k++] = '0' + (v % 10); v /= 10; }
    for (int i = k - 1; i >= 0 && o < 96; i--) bar[o++] = n[i];
    /* total */
    if (o < 96) bar[o++] = '/';
    v = g_pager_count, k = 0;
    if (v == 0) n[k++] = '0';
    while (v > 0 && k < 10) { n[k++] = '0' + (v % 10); v /= 10; }
    /* The digits were built backwards, so they are emitted backwards too.
     * This loop used to count UP from k-1, which is false immediately
     * (i >= 0 holds for every positive int), so it read past the end of
     * n[] and copied stack garbage into the status bar for the remaining
     * ~90 bytes. On VGA that garbage paints as solid blocks - the row of
     * squares under "[-- lines 1-23/..." that the field report shows. */
    for (int i = k - 1; i >= 0 && o < 96; i--) bar[o++] = n[i];
    const char post[] = "  PgDn:next PgUp:prev q:quit --]";
    for (int i = 0; post[i] && o < 98; i++) bar[o++] = post[i];
    bar[o] = 0;
    sys_write(1, bar, o);
    sys_write(1, "\n", 1);
}

static void pager_end(void) {
    if (!g_pager_active) return;
    g_pager_active = 0;
    if (g_pager_count <= PAGER_SCREEN_ROWS) {
        /* short burst: straight through, no viewer */
        for (int i = 0; i < g_pager_count; i++) {
            sys_write(1, g_pager_lines[i], strlen_(g_pager_lines[i]));
            sys_write(1, "\n", 1);
        }
        return;
    }
    int rows = PAGER_SCREEN_ROWS - 1;   /* keep the last row for the status bar */
    int top = 0;
    for (;;) {
        int end = top + rows;
        if (end > g_pager_count) end = g_pager_count;
        for (int i = top; i < end; i++) {
            sys_write(1, g_pager_lines[i], strlen_(g_pager_lines[i]));
            sys_write(1, "\n", 1);
        }
        pager_render_status(top, end);
        char c = 0;
        long got = sys_read1(&c);            /* blocking key read (SYS_READ fd 0) */
        if (got != 1) break;
        if ((unsigned char)c == PAGER_KEY_PGDN || c == ' ') {
            top += rows;
            if (top >= g_pager_count) break;   /* ran off the end */
            /* the last page: align it to the bottom */
            if (top > g_pager_count - rows) top = g_pager_count - rows;
        } else if ((unsigned char)c == PAGER_KEY_PGUP) {
            top -= rows;
            if (top < 0) top = 0;
        } else if (c == 'q' || c == 'Q' || c == '\n' || c == '\r') {
            break;
        }
        /* any other key: redisplay the same window */
    }
}

/* Output helpers */
static void puts_(const char *s) {
    if (g_pager_active) { pager_feed(s); return; }
    sys_write(1, s, strlen_(s));
}
static void putc_(char c) {
    if (g_pager_active) {
        char b[2];
        b[0] = c; b[1] = 0;
        if (c == '\n') pager_feed("\n");
        else pager_feed(b);
        return;
    }
    sys_write(1, &c, 1);
}
static void putu_(u64 v) {
    char buf[20];
    int i = 0;
    if (v == 0) { putc_('0'); return; }
    while (v > 0 && i < 19) { buf[i++] = '0' + (v % 10); v /= 10; }
    while (i > 0) putc_(buf[--i]);
}

/* Environment variables (simple: fixed-size array) */
#define MAX_ENV 32
#define ENV_NAME_LEN 32
#define ENV_VAL_LEN  256
static struct { char name[ENV_NAME_LEN]; char val[ENV_VAL_LEN]; } g_env[MAX_ENV];
static int g_env_count = 0;

static const char *env_get(const char *name) {
    for (int i = 0; i < g_env_count; i++) {
        if (streq(g_env[i].name, name)) return g_env[i].val;
    }
    return "";
}
static void env_set(const char *name, const char *val) {
    for (int i = 0; i < g_env_count; i++) {
        if (streq(g_env[i].name, name)) {
            strncpy_(g_env[i].val, val, ENV_VAL_LEN);
            return;
        }
    }
    if (g_env_count < MAX_ENV) {
        strncpy_(g_env[g_env_count].name, name, ENV_NAME_LEN);
        strncpy_(g_env[g_env_count].val, val, ENV_VAL_LEN);
        g_env_count++;
    }
}

/* Aliases */
#define MAX_ALIAS 16
static struct { char name[32]; char val[64]; } g_alias[MAX_ALIAS];
static int g_alias_count = 0;

/* Job control (background tasks) */
#define MAX_JOBS 16
static struct { char name[32]; int pid; int active; } g_jobs[MAX_JOBS];
static int g_job_count = 0;

static const char *alias_get(const char *name) {
    for (int i = 0; i < g_alias_count; i++) {
        if (streq(g_alias[i].name, name)) return g_alias[i].val;
    }
    return 0;
}
static void alias_set(const char *name, const char *val) {
    for (int i = 0; i < g_alias_count; i++) {
        if (streq(g_alias[i].name, name)) {
            strncpy_(g_alias[i].val, val, 64);
            return;
        }
    }
    if (g_alias_count < MAX_ALIAS) {
        strncpy_(g_alias[g_alias_count].name, name, 32);
        strncpy_(g_alias[g_alias_count].val, val, 64);
        g_alias_count++;
    }
}

/* Command history */
#define MAX_HISTORY 16
static char g_history[MAX_HISTORY][256];
static int g_history_count = 0;

static void history_add(const char *line) {
    /* WP-10-wp08fix1: skip a consecutive duplicate (bash-like). Without
     * this, recalling a command and running it again pushed the same
     * line twice, which shifted the Up/Down paging position and broke
     * history navigation. */
    if (g_history_count > 0 &&
        strncmp_(g_history[g_history_count - 1], line, 256) == 0) {
        return;
    }
    if (g_history_count < MAX_HISTORY) {
        strncpy_(g_history[g_history_count], line, 256);
        g_history_count++;
    } else {
        /* Shift left */
        for (int i = 0; i < MAX_HISTORY - 1; i++) {
            strcpy_(g_history[i], g_history[i + 1]);
        }
        strncpy_(g_history[MAX_HISTORY - 1], line, 256);
    }
}

/* Expand $VAR in a line. Result written to `out`. */
static void expand_env(const char *in, char *out, int outlen) {
    int oi = 0;
    int i = 0;
    while (in[i] && oi < outlen - 1) {
        if (in[i] == '$') {
            i++;
            char name[32];
            int ni = 0;
            while (in[i] && ((in[i] >= 'A' && in[i] <= 'Z') ||
                             (in[i] >= 'a' && in[i] <= 'z') ||
                             (in[i] >= '0' && in[i] <= '9') ||
                             in[i] == '_') && ni < 31) {
                name[ni++] = in[i++];
            }
            name[ni] = 0;
            if (ni > 0) {
                const char *val = env_get(name);
                int vl = strlen_(val);
                for (int v = 0; v < vl && oi < outlen - 1; v++)
                    out[oi++] = val[v];
            } else {
                out[oi++] = '$';
            }
        } else {
            out[oi++] = in[i++];
        }
    }
    out[oi] = 0;
}

/* Split a command line into argv (by spaces). Returns argc.
 * Handles quotes ("..." and '...'). */
static int parse_args(char *line, char *argv[], int max_argv) {
    int argc = 0;
    int i = 0;
    while (line[i] && argc < max_argv - 1) {
        /* Skip leading spaces */
        while (line[i] && isspace_(line[i])) i++;
        if (!line[i]) break;
        /* WP-10-wp08fix1: single-quoted tokens keep their spaces and are
         * stripped, so `awk '{print $2}' f` arrives as ONE argument
         * ({print $2}) like a real shell. */
        if (line[i] == '\'') {
            i++;
            argv[argc++] = &line[i];
            while (line[i] && line[i] != '\'') i++;
            if (line[i]) { line[i] = 0; i++; }
            continue;
        }
        argv[argc++] = &line[i];
        /* Find end of this token */
        while (line[i] && !isspace_(line[i])) i++;
        if (line[i]) { line[i] = 0; i++; }
    }
    argv[argc] = 0;
    return argc;
}

/* 3.0.0-WP04 G5: the nano/vi editor moved to ocos/interface/l1_editor_core.h;
 * the apps src/L1/nano/, src/L1/vi/ and src/L1/edit/ (the v2.2.0 L0
 * `edit` command) are thin shells over it (reached via execve). */

/* Built-in commands. Return 1 if handled, 0 if not. */
/* ------------------------------------------------------------------ */
/* v2.0.0 L1 service-call commands (SYS_L1SVC)                        */
/* Each entry maps a shell word to one kernel service operation; the  */
/* service renders the text, ush only forwards argv and prints.       */
/* ------------------------------------------------------------------ */
static int builtin_cmd(int argc, char *argv[]) {
    if (argc == 0) return 1;
    if (streq(argv[0], "cd")) {
        if (argc > 1) sys_chdir(argv[1]);
        else sys_chdir("/");
        return 1;
    }
    if (streq(argv[0], "exit")) {
        /* 3.0.0-WP04-fix1 (bug 1 + bug 4): there is nothing to exit
         * TO. WP-03 removed the L0 user plane, so once ush exits the
         * launcher returns into kmain's bare halt loop and the machine
         * sits blank - exactly what the old exit produced (and the
         * launcher then LIED about a "recovery shell taking over").
         * The shell is the user surface now, so exit refuses with
         * guidance instead of killing the session. DECLARED behavior
         * change per the fix1 spec ("exit is deleted, or changed to
         * prompt to use shutdown to shut down"); kept as a word so
         * scripts see a clean message instead of a not-found error. */
        puts_("ush: 'exit' is not available; use 'shutdown' to power off, 'reboot' to restart\n");
        return 1;
    }
    /* 3.0.0-WP04-fix1 (bugs 5 + 6): three modes, all registry-driven.
     *   help          -> short: shell built-ins + the registry count
     *   help -a       -> built-ins + EVERY registry entry, A-Z, tagged
     *   help -w       -> built-ins + registry grouped by work package
     * The command list is NO LONGER hand-written anywhere in ush: the
     * registry text comes from the kernel L1SVC "l1" service (op
     * L1SVC_L1_APPS, mode in arg), which renders from OC_USERPROGS[]
     * - the registry has it, help shows it. The old ~100-line static
     * list (which still advertised the deleted oc> shell, GRUB-era
     * families and commands that moved to apps) is gone. */
    if (streq(argv[0], "help")) {
        /* WP06g2: the built-in help text renders through the app's
         * i18n resource (src/L1/ush/i18n/{en,zh}.json) - English keys
         * stay the source of truth, `lang zh` serves the Chinese
         * column.  Nothing is hand-written twice. */
        static const char *builtin_rows[] = {
            "cd [dir]        ",
            "help [-a|-w]    ",
            "export VAR=val  ",
            "alias name=val  ",
            "unalias name    ",
            "env             ",
            "set             ",
            "history         ",
            "jobs            ",
            "fg [job]        ",
            "bg              ",
            "exit            ",
            (const char *)0
        };
        static const char *builtin_keys[] = {
            "help_row_cd", "help_row_help", "help_row_export",
            "help_row_alias", "help_row_unalias", "help_row_env",
            "help_row_set", "help_row_history", "help_row_jobs",
            "help_row_fg", "help_row_bg", "help_row_exit",
            (const char *)0
        };
        int mode = 0;   /* 0 = short, 'a' = all, 'w' = by work package */
        if (argc > 1) {
            if (streq(argv[1], "-a") || streq(argv[1], "--all")) mode = 'a';
            else if (streq(argv[1], "-w") || streq(argv[1], "--wp")) mode = 'w';
            else {
                puts_("help: unknown option '");
                puts_(argv[1]);
                puts_("' (use: help, help -a, help -w)\n");
                return 1;
            }
        }
        pager_begin();   /* B6: capture the whole help burst */
        puts_(tr_("help_title"));
        for (int i = 0; builtin_rows[i]; i++) {
            puts_(builtin_rows[i]);
            puts_(tr_(builtin_keys[i]));
            puts_("\n");
        }
        puts_(tr_("help_registry_note"));
        /* WP06g2: 8192 -> 32768, same as l1svc_main - help -a with
         * the bilingual hints is ~14 KiB and 8 KiB cut it at so_test
         * (live-caught by the H1 per-program battery). */
        static char out[32768];
        if (mode == 0) {
            long rc = sys_l1svc(L1SVC_CAT_L1, L1SVC_L1_APPS, 0,
                                (long)out, (long)sizeof(out));
            if (rc == 0) {
                /* count the listed names (skip the -- footer line) */
                int n = 0;
                for (const char *q = out; *q; ) {
                    const char *e = q;
                    while (*e && *e != '\n') e++;
                    if (!(q[0] == '-' && q[1] == '-')) n++;
                    if (!*e) break;
                    q = e + 1;
                }
                puts_(tr_("help_registry_prefix"));
                putu_((u64)n);
                puts_(tr_("help_registry_suffix"));
            } else {
                puts_(tr_("help_registry_unavailable"));
            }
        } else {
            long rc = sys_l1svc(L1SVC_CAT_L1, L1SVC_L1_APPS,
                                (long)(mode == 'a' ? "-a" : "-w"),
                                (long)out, (long)sizeof(out));
            if (rc == 0) puts_(out);
            else puts_(tr_("help_registry_listing_failed"));
        }
        putc_('\n');
        pager_end();   /* B6: the long-output viewer */
        return 1;
    }
    /* 3.0.0-WP04 G5: write moved to src/L1/write/ (app via execve). */
    if (streq(argv[0], "export")) {
        if (argc > 1) {
            char *eq = argv[1];
            while (*eq && *eq != '=') eq++;
            if (*eq == '=') {
                *eq = 0;
                env_set(argv[1], eq + 1);
            } else {
                env_set(argv[1], "");
            }
        }
        return 1;
    }
    /* 3.0.0-WP04 G5: echo moved to src/L1/echo/ (app via execve). */
    if (streq(argv[0], "alias")) {
        if (argc < 2) {
            for (int i = 0; i < g_alias_count; i++) {
                puts_(g_alias[i].name);
                puts_("='");
                puts_(g_alias[i].val);
                puts_("'\n");
            }
            return 1;
        }
        char *eq = argv[1];
        while (*eq && *eq != '=') eq++;
        if (*eq == '=') {
            /* P2-02 FIX: support `alias name=value` form */
            *eq = 0;
            alias_set(argv[1], eq + 1);
        } else if (argc >= 3) {
            /* P2-02 FIX: support `alias name value` (space) form */
            char combined[256];
            strncpy_(combined, argv[1], (int)sizeof(combined));
            int used = strlen_(combined);
            for (int i = 2; i < argc && used + 2 < (int)sizeof(combined); i++) {
                if (i > 2) combined[used++] = ' ';
                int l = strlen_(argv[i]);
                if (used + l >= (int)sizeof(combined))
                    l = (int)sizeof(combined) - 1 - used;
                for (int k = 0; k < l; k++) combined[used++] = argv[i][k];
            }
            combined[used] = 0;
            alias_set(argv[1], combined);
        } else {
            /* `alias name` with no value — print the alias if defined. */
            const char *v = alias_get(argv[1]);
            if (v) {
                puts_(argv[1]);
                puts_("='");
                puts_(v);
                puts_("'\n");
            } else {
                puts_("alias: no such alias\n");
            }
        }
        return 1;
    }
    if (streq(argv[0], "unalias")) {
        /* BUG-0088 FIX (A16-1): with no argument argv[1] is NULL and
         * streq dereferenced it, crashing ush. Require a name. */
        if (!argv[1]) {
            puts_("usage: unalias name\n");
            return 1;
        }
        /* Simple: just overwrite with empty */
        for (int i = 0; i < g_alias_count; i++) {
            if (streq(g_alias[i].name, argv[1])) {
                g_alias[i].name[0] = 0;
                return 1;
            }
        }
        return 1;
    }
    if (streq(argv[0], "history")) {
        for (int i = 0; i < g_history_count; i++) {
            putu_(i + 1);
            putc_(' ');
            puts_(g_history[i]);
            putc_('\n');
        }
        return 1;
    }
    /* 3.0.0-WP04 G5: pwd moved to src/L1/pwd/ (app via execve; a forked
     * app inherits the shell cwd, so the output is unchanged). */
    if (streq(argv[0], "set")) {
        if (argc > 1) {
            puts_(argv[1]);
            puts_("=");
            puts_(env_get(argv[1]));
            putc_('\n');
        }
        return 1;
    }
    /* WP-10-wp08fix1: `env` was listed in `help` since WP-08 but was never
     * actually implemented - the dispatch table jumped from `set` straight
     * to the file tools. Print the REAL environment table. */
    if (streq(argv[0], "env")) {
        for (int i = 0; i < g_env_count; i++) {
            puts_(g_env[i].name);
            putc_('=');
            puts_(g_env[i].val);
            putc_('\n');
        }
        return 1;
    }

    /* ============= File tools: all moved out (3.0.0-WP04 G5) ============= */

    /* 3.0.0-WP04 G5: ls moved to src/L1/ls/ (app via execve). */

    /* 3.0.0-WP04 G5: cat moved to src/L1/cat/ (app via execve). */

    /* 3.0.0-WP04 G5: wc moved to src/L1/wc/ (app via execve). */

    /* 3.0.0-WP04 G5: grep moved to src/L1/grep/ (app via execve). */

    /* 3.0.0-WP04 G5: head moved to src/L1/head/ (app via execve). */

    /* 3.0.0-WP04 G5: tail moved to src/L1/tail/ (app via execve). */

    /* 3.0.0-WP04 G5: mkdir moved to src/L1/mkdir/ (app via execve). */

    /* 3.0.0-WP04 G5: rmdir moved to src/L1/rmdir/ (app via execve). */

    /* 3.0.0-WP04 G5: touch moved to src/L1/touch/ (app via execve). */

    /* 3.0.0-WP04 G5: rm moved to src/L1/rm/ (app via execve). */

    /* 3.0.0-WP04 G5: cp moved to src/L1/cp/ (app via execve). */

    /* 3.0.0-WP04 G5: mv moved to src/L1/mv/ (app via execve). */

    /* 3.0.0-WP04 G5: sort moved to src/L1/sort/ (app via execve). */

    /* 3.0.0-WP04 G5: uniq moved to src/L1/uniq/ (app via execve). */

    /* 3.0.0-WP04 G5: ps moved to src/L1/ps/ (app via execve). */
    /* 3.0.0-WP04 G5: top moved to src/L1/top/ (app via execve). */

    /* 3.0.0-WP04 G5: kill moved to src/L1/kill/ (app via execve). */

    /* 3.0.0-WP04 G5: date moved to src/L1/date/ (app via execve). */

    /* 3.0.0-WP04: builtin uname removed - the v2.2.0 shell always
     * dispatched it through the SVC table (this branch was dead);
     * the uname app (src/L1/uname/) now serves it via execve. */
    /* 3.0.0-WP04 G5: free moved to src/L1/free/ (app via execve). */

    /* 3.0.0-WP04 G5: df moved to src/L1/df/ (app via execve). */

    /* 3.0.0-WP04 G5: stat moved to src/L1/stat/ (app via execve). */

    /* 3.0.0-WP04 G5: du moved to src/L1/du/ (app via execve). */

    /* ================= link/perm tools: moved out (3.0.0-WP04 G5) ================ */

    /* 3.0.0-WP04 G5: ln moved to src/L1/ln/ (app via execve). */

    /* 3.0.0-WP04 G5: chmod moved to src/L1/chmod/ (app via execve). */

    /* 3.0.0-WP04 G5: chown moved to src/L1/chown/ (app via execve). */

    /* 3.0.0-WP04 G5: sed moved to src/L1/sed/ (app via execve). */

    /* 3.0.0-WP04 G5: awk moved to src/L1/awk/ (app via execve). */

    /* 3.0.0-WP04 G5: ping moved to src/L1/ping/ (app via execve). */

    /* 3.0.0-WP04 G5: wget moved to src/L1/wget/ (app via execve). */

    /* 3.0.0-WP04 G5: netstat/ifconfig moved to src/L1/{netstat,ifconfig}/ (apps via execve). */

    /* 3.0.0-WP04 G5: nano/vi moved to src/L1/{nano,vi,edit}/ over
     * ocos/interface/l1_editor_core.h (apps via execve). */

    return 0;
}

/* Execute a single command (no pipes).
 * Handles redirect (> >> <).
 * Returns exit status. */
static int exec_single(char *cmd) {
    /* Parse redirect operators */
    char *redir_out = 0;
    int redir_append = 0;
    char *redir_in = 0;

    /* Find > and < in cmd */
    char *p = cmd;
    char *out_start = cmd;
    while (*p) {
        if (*p == '>') {
            *p = 0;
            p++;
            if (*p == '>') { redir_append = 1; p++; }
            while (*p == ' ') p++;
            /* P4 fix: empty redirect (`echo hi >` with no filename) —
             * old code set redir_out = p (pointing at '\0'), then later
             * sys_open("") returned -1 and output silently fell back to
             * console. Now we print an error and return. */
            if (*p == 0 || *p == '<') {
                puts_("ush: syntax error near '>'\n");
                return 1;
            }
            redir_out = p;
            while (*p && *p != ' ' && *p != '<') p++;
            if (*p) { *p = 0; p++; }
        } else if (*p == '<') {
            *p = 0;
            p++;
            while (*p == ' ') p++;
            /* P4 fix: empty input redirect (`cat <` with no filename). */
            if (*p == 0 || *p == '>') {
                puts_("ush: syntax error near '<'\n");
                return 1;
            }
            redir_in = p;
            while (*p && *p != ' ' && *p != '>') p++;
            if (*p) { *p = 0; p++; }
        } else {
            p++;
        }
    }

    char *argv[32];
    int argc = parse_args(out_start, argv, 32);
    if (argc == 0) return 0;

    /* WP-08cd: Redirect — save/restore fd 0/1 instead of fork.
     * This avoids fork-related issues (child can't make syscalls
     * properly in some cases). We dup the original fd, redirect,
     * run the builtin, then restore.
     *
     * BUG-0090 FIX (A16-3): this path had three fd-lifecycle bugs:
     *   1. the redirect fd was never closed after dup2 (fd leak),
     *   2. after a builtin, fd 1 was closed to "restore" the console —
     *      but fd 1 was merely OVERWRITTEN by dup2, and closing it left
     *      the slot empty forever (the next dup2 of the next command
     *      then reused slot 1 for the FILE), and stdin was NEVER
     *      restored: after `cmd < file` every later command read from
     *      the already-closed file (stdin permanently re-bound),
     *   3. the exec-child path closed fd 1 in the PARENT after wait()
     *      — a double close in disguise.
     * With the kernel-side fd refcounting (BUG-0098) the correct
     * sequence is: dup() the originals, dup2 the redirect fd over
     * 0/1, close the redirect fd (refcount now makes this safe), run,
     * then dup2 the saved originals back and close them. */
    if (redir_out || redir_in) {
        /* A16-14 FIX: the alias check lived only on the no-redirect
         * path, so `alias ll='ls -l'` + `ll > f` exec'd the literal
         * "ll" (and failed silently). Expand the command word here too,
         * BEFORE the redirect fds are opened — an alias that expands to
         * nothing then no longer creates an empty redirect file. */
        const char *alr = alias_get(argv[0]);
        if (alr) {
            /* BUG #33 FIX (P1, WP-fix-critical-security): the alias body
             * was concatenated with the arguments UNBOUNDED - a long
             * alias plus arguments smashed the 512-byte stack buffer
             * (RIP control proven in the audit).  Bound every append. */
            char newcmd[512];
            strcpy_(newcmd, alr);
            int too_long = 0;
            for (int i = 1; i < argc; i++) {
                int l = 0; while (newcmd[l]) l++;
                int a = 0; while (argv[i][a]) a++;
                if (l + 1 + a + 1 > (int)sizeof(newcmd)) { too_long = 1; break; }
                strcat_(newcmd, " "); strcat_(newcmd, argv[i]);
            }
            if (too_long) {
                puts_("ush: alias expansion too long\n");
                return 0;
            }
            argc = parse_args(newcmd, argv, 32);
            if (argc == 0) return 0;
        }
        int saved_out = sys_dup(1);   /* keep the real console slot */
        int saved_in  = sys_dup(0);
        if (redir_out) {
            /* P2-15 FIX: pass O_TRUNC (0x10) when not appending so that
             * `echo new > existing` truncates the existing content instead
             * of leaving the old tail bytes still visible. Flag values:
             *   6  = WRONLY(2) | CREAT(4)
             *   14 = 6 | APPEND(8)
             *   22 = 6 | TRUNC(16)  -- used for `>` */
            int fd = sys_open(redir_out, redir_append ? 14 : 22);
            if (fd >= 0) {
                sys_dup2(fd, 1);  /* stdout → file */
                sys_close(fd);    /* safe now: fd 1 holds its own ref */
            }
        }
        if (redir_in) {
            int fd = sys_open(redir_in, 1);  /* RDONLY */
            if (fd >= 0) {
                sys_dup2(fd, 0);  /* stdin → file */
                sys_close(fd);
            }
        }
        /* Run built-in (writes to redirected fd 1) */
        if (builtin_cmd(argc, argv)) {
            /* Restore the saved console fds. */
            if (saved_out >= 0) { sys_dup2(saved_out, 1); sys_close(saved_out); }
            if (saved_in  >= 0) { sys_dup2(saved_in,  0); sys_close(saved_in);  }
            return 0;
        }
        /* Not a builtin: try exec in child (child inherits the redirect) */
        long pid = sys_fork();
        if (pid == 0) {
            long ret = sys_execve((long)argv[0], (long)argv, 0);
            if (ret < 0) {
                /* BUG #31 FIX (P1): the command name was appended to
                 * "/bin/" UNBOUNDED into path[64] - a 100+ char command
                 * name smashed the stack.  Refuse names that cannot
                 * fit (they cannot be real /bin/ programs anyway). */
                char path[64];
                int n0 = 0; while (argv[0][n0]) n0++;
                if (5 + n0 + 1 <= (int)sizeof(path)) {
                    strcpy_(path, "/bin/"); strcat_(path, argv[0]);
                    sys_execve((long)path, (long)argv, 0);
                }
            }
            sys_exit2(1);
        }
        sys_wait4(pid);
        /* Parent: restore the console fds (single close per save). */
        if (saved_out >= 0) { sys_dup2(saved_out, 1); sys_close(saved_out); }
        if (saved_in  >= 0) { sys_dup2(saved_in,  0); sys_close(saved_in);  }
        return 0;
    }

    /* Check built-in (no redirect — runs in parent) */
    if (builtin_cmd(argc, argv)) return 0;

    /* Check alias */
    const char *al = alias_get(argv[0]);
    if (al) {
        /* BUG #33 FIX: bounded alias expansion (see the redirect path). */
        char newcmd[512];
        strcpy_(newcmd, al);
        int too_long = 0;
        for (int i = 1; i < argc; i++) {
            int l = 0; while (newcmd[l]) l++;
            int a = 0; while (argv[i][a]) a++;
            if (l + 1 + a + 1 > (int)sizeof(newcmd)) { too_long = 1; break; }
            strcat_(newcmd, " "); strcat_(newcmd, argv[i]);
        }
        if (too_long) {
            puts_("ush: alias expansion too long\n");
            return 0;
        }
        argc = parse_args(newcmd, argv, 32);
        if (builtin_cmd(argc, argv)) return 0;
    }

    /* Fork and exec */
    long pid = sys_fork();
    if (pid < 0) {
        puts_("ush: fork failed\n");
        return -1;
    }
    if (pid == 0) {
        /* Child: set up redirect */
        if (redir_out) {
            /* P2-15 FIX: pass O_TRUNC for non-append `>` */
            int fd = sys_open(redir_out, redir_append ? 14 : 22);
            if (fd >= 0) {
                sys_dup2(fd, 1);  /* redirect stdout to file */
                sys_close(fd);
            }
        }
        if (redir_in) {
            int fd = sys_open(redir_in, 1);
            if (fd >= 0) {
                sys_dup2(fd, 0);  /* redirect stdin from file */
            }
        }
        /* Exec */
        long ret = sys_execve((long)argv[0], (long)argv, 0);
        /* If exec failed, try with /bin/ prefix */
        if (ret < 0) {
            /* BUG #31 FIX: bounded - see the redirect path. */
            char path[64];
            int n0 = 0; while (argv[0][n0]) n0++;
            if (5 + n0 + 1 <= (int)sizeof(path)) {
                strcpy_(path, "/bin/");
                strcat_(path, argv[0]);
                ret = sys_execve((long)path, (long)argv, 0);
            }
        }
        if (ret < 0) {
            puts_(tr_("ush_cmd_not_found"));
            puts_(argv[0]);
            putc_('\n');
        }
        sys_exit2(1);
    }
    /* Parent: wait for child.  3.0.0-WP04 G5 live-catch: SYS_WAIT4 is a
     * 4-argument syscall (pid, status_ptr, options, ...); the old
     * syscall1 wrapper left RSI holding whatever the preceding code
     * left there, and the kernel's status_ptr validation rejected the
     * garbage pointer -> wait4 returned -1 immediately and the shell
     * printed the prompt before the child ever ran (observed: `date`
     * output landing after the prompt, `echo` intermittently lost).
     * v2.x got away with it only because its code layout happened to
     * leave RSI = 0 at this call site.  Pass status_ptr = 0
     * explicitly ("do not collect an exit status") - the wrapper
     * macro below now spells the second argument. */
    sys_wait4(pid);
    return 0;
}

/* Execute a pipeline: cmd1 | cmd2 | ... | cmdN.
 * Splits by |, creates pipes, forks for each segment. */
static void exec_pipeline(char *line) {
    /* Split by | */
    char *segments[8];
    int nseg = 0;
    char *p = line;
    segments[nseg++] = p;
    while (*p) {
        if (*p == '|') {
            *p = 0;
            p++;
            if (nseg < 8) segments[nseg++] = p;
        } else {
            p++;
        }
    }

    if (nseg == 1) {
        /* No pipe: just exec_single */
        exec_single(segments[0]);
        return;
    }

    /* Create pipes
     * P5 fix: old code had two bugs:
     * 1. Called sys_wait4(pid) AFTER each child — deadlocked when the
     *    producer's pipe buffer filled before the consumer was forked.
     * 2. Closed prev_read (pipe read end) at the START of the next
     *    iteration, BEFORE the next child was forked. This dropped
     *    reader_count to 0, causing the producer's sys_write to fail
     *    (writer_count > 0 but reader_count == 0 → write returns -1,
     *    data lost).
     *
     * Fix: fork ALL children first (so all pipe ends are connected),
     * close the parent's copies of all pipe fds AFTER all forks,
     * then wait for all children. */
    int prev_read = -1;
    long pids[8];
    int npids = 0;
    /* Track pipe fds the parent needs to close after all forks. */
    int parent_close_after[16];
    int n_parent_close = 0;
    for (int i = 0; i < nseg; i++) {
        int pipefds[2] = {0, 0};
        int has_next = (i < nseg - 1);
        if (has_next) {
            sys_pipe((long)pipefds);
        }

        long pid = sys_fork();
        if (pid == 0) {
            /* Child */
            if (prev_read >= 0) {
                sys_dup2(prev_read, 0);
                sys_close(prev_read);
            }
            if (has_next) {
                sys_close(pipefds[0]);  /* close read end */
                sys_dup2(pipefds[1], 1);  /* stdout → pipe write */
                sys_close(pipefds[1]);
            }
            exec_single(segments[i]);
            sys_exit2(0);
        }
        /* Parent: DON'T close prev_read yet — the next child needs
         * to inherit it via fork. Close it AFTER the next fork. */
        if (prev_read >= 0 && n_parent_close < 16) {
            parent_close_after[n_parent_close++] = prev_read;
        }
        if (has_next) {
            /* Close the write end in the parent — the child has it
             * via dup2. But DON'T close the read end yet (it's prev_read
             * for the next child). */
            sys_close(pipefds[1]);
            prev_read = pipefds[0];
        } else {
            prev_read = -1;
        }
        if (pid > 0 && npids < 8) pids[npids++] = pid;
    }
    /* P5 fix: NOW close all parent's pipe read ends (after all children
     * are forked). This ensures reader_count stays > 0 while producers
     * are writing. */
    for (int i = 0; i < n_parent_close; i++) {
        sys_close(parent_close_after[i]);
    }
    /* P5 fix: wait for ALL children after all are forked. */
    for (int i = 0; i < npids; i++) {
        sys_wait4(pids[i]);
    }
}

/* ==================================================================\n * WP-10-wp08fix1: full line editing for the ush prompt
 * ==================================================================
 * Keys: Up/Down history, Left/Right/Home/End cursor, Delete,
 * Ctrl+A/E (line start/end), Ctrl+U/K (kill to start/end),
 * Ctrl+W (kill word), Ctrl+C (cancel line), Tab (completion).
 * Rendering uses only \r and re-printing (console has no ANSI).
 */

/* ==================================================================
 * WP06g1: UTF-8 aware line editing
 * ==================================================================
 * Pasted CJK text is multi-byte UTF-8; the byte-at-a-time editor
 * below used to split glyphs in half on every Backspace/Left/Right
 * (a 2-cell hanzi moved the cursor 1 cell) and "\b \b" erased only
 * the left half of a wide glyph.  All cursor motion and deletion is
 * now CHARACTER-based, and the backspace wipe width mirrors the
 * kernel renderer's per-codepoint advance (see render_cn.c: 16px =
 * 2 cells for every codepoint the gb2312 font covers plus the
 * cp_is_cjk_range() wide ranges; 8px = 1 cell otherwise). */

/* GB2312 symbol-zone codepoints below U+2E80: every one renders 16px
 * through the embedded 682-symbol table (the kernel's generic CJK
 * range check starts at U+2E80, so these need an explicit table to
 * stay column-exact).  Generated from the GB2312 mapping.
 * #42 (WP-fix-p2-p3-cleanup): the eleven sub-0x100 ranges from the
 * generator output (0x00A4..0x00FC - Latin-1 area) are DELETED:
 * u8_cols() returns 1 cell for every cp < 0x100 BEFORE this table is
 * consulted, and the kernel's render_chinese_width() fixes the same
 * codepoints to 1 cell too - the rows were unreachable dead data, and
 * the old "every one renders 16px" comment was wrong for exactly
 * them (a future kernel change would have desynced the two sides).
 * Invariant: this table only covers [0x0100, 0x2E7F]; both sides
 * treat everything below 0x100 as one cell. */
static const struct { unsigned short lo, hi; } k_gb2312_narrow[] = {
    {0x0101,0x0101},
    {0x0113,0x0113},{0x011B,0x011B},{0x012B,0x012B},{0x014D,0x014D},
    {0x016B,0x016B},{0x01CE,0x01CE},{0x01D0,0x01D0},{0x01D2,0x01D2},
    {0x01D4,0x01D4},{0x01D6,0x01D6},{0x01D8,0x01D8},{0x01DA,0x01DA},
    {0x01DC,0x01DC},{0x02C7,0x02C7},{0x02C9,0x02C9},{0x0391,0x03A1},
    {0x03A3,0x03A9},{0x03B1,0x03C1},{0x03C3,0x03C9},{0x0401,0x0401},
    {0x0410,0x044F},{0x0451,0x0451},{0x2015,0x2016},{0x2018,0x2019},
    {0x201C,0x201D},{0x2026,0x2026},{0x2030,0x2030},{0x2032,0x2033},
    {0x203B,0x203B},{0x2103,0x2103},{0x2116,0x2116},{0x2160,0x216B},
    {0x2190,0x2193},{0x2208,0x2208},{0x220F,0x220F},{0x2211,0x2211},
    {0x221A,0x221A},{0x221D,0x221E},{0x2220,0x2220},{0x2225,0x2225},
    {0x2227,0x222B},{0x222E,0x222E},{0x2234,0x2237},{0x223D,0x223D},
    {0x2248,0x2248},{0x224C,0x224C},{0x2260,0x2261},{0x2264,0x2265},
    {0x226E,0x226F},{0x2299,0x2299},{0x22A5,0x22A5},{0x2312,0x2312},
    {0x2460,0x2469},{0x2474,0x249B},{0x2500,0x254B},{0x25A0,0x25A1},
    {0x25B2,0x25B3},{0x25C6,0x25C7},{0x25CB,0x25CB},{0x25CE,0x25CF},
    {0x2605,0x2606},{0x2640,0x2640},{0x2642,0x2642},
};

/* UTF-8 continuation byte test. */
static int u8_cont(char c) { return (((unsigned char)c) & 0xC0) == 0x80; }

/* Length of the UTF-8 sequence starting at s (bounded by avail).
 * Invalid lead -> 1 (treated as one single-byte cell, matching the
 * kernel console's raw-byte fallback). */
static int u8_charlen(const char *s, int avail) {
    unsigned char b = (unsigned char)s[0];
    if (b < 0x80) return 1;
    int n = 0;
    if ((b & 0xE0) == 0xC0) n = 2;
    else if ((b & 0xF0) == 0xE0) n = 3;
    else if ((b & 0xF8) == 0xF0) n = 4;
    if (n == 0 || n > avail) return 1;
    for (int i = 1; i < n; i++)
        if (!u8_cont(s[i])) return 1;   /* broken sequence: 1 cell */
    return n;
}

/* Decode the character at s (length known good) to a codepoint. */
static unsigned int u8_cp(const char *s, int n) {
    unsigned int cp = (unsigned char)s[0];
    if (n == 2) cp = ((cp & 0x1F) << 6) | ((unsigned char)s[1] & 0x3F);
    else if (n == 3) cp = ((cp & 0x0F) << 12)
                        | (((unsigned char)s[1] & 0x3F) << 6)
                        | ((unsigned char)s[2] & 0x3F);
    else if (n == 4) cp = ((cp & 0x07) << 18)
                        | (((unsigned char)s[1] & 0x3F) << 12)
                        | (((unsigned char)s[2] & 0x3F) << 6)
                        | ((unsigned char)s[3] & 0x3F);
    return cp;
}

/* Display columns of the character at s - mirrors the kernel's
 * render_chinese_width(): 2 cells for the gb2312-font codepoints
 * (all GB2312 hanzi + symbols) and the wide CJK ranges, else 1. */
static int u8_cols(const char *s, int avail) {
    int n = u8_charlen(s, avail);
    if (n == 1) return 1;
    unsigned int cp = u8_cp(s, n);
    if (cp < 0x100) return 1;
    if (cp >= 0x2E80 && cp <= 0x9FFF) return 2;   /* CJK + kana + yi */
    if (cp >= 0xF900 && cp <= 0xFAFF) return 2;   /* compat ideographs */
    if (cp >= 0xFF00 && cp <= 0xFF60) return 2;   /* fullwidth forms */
    if (cp >= 0x20000 && cp <= 0x2FFFD) return 2; /* ext-B plane */
    if (cp >= 0x30000 && cp <= 0x3FFFD) return 2; /* ext-G plane */
    if (cp < 0x2E80) {
        for (unsigned i = 0;
             i < sizeof(k_gb2312_narrow) / sizeof(k_gb2312_narrow[0]); i++)
            if (cp >= k_gb2312_narrow[i].lo && cp <= k_gb2312_narrow[i].hi)
                return 2;   /* gb2312 symbol-zone glyph (16px) */
    }
    return 1;
}

/* Start byte of the character that ends at cur (i.e. the previous
 * character's lead byte).  cur must be a character boundary. */
static int u8_prev(const char *line, int cur) {
    int p = cur - 1;
    while (p > 0 && u8_cont(line[p])) p--;
    if (p < 0) p = 0;
    return p;
}

/* Start byte of the character at cur (defensive: skips a broken
 * continuation run so the cursor always lands on a boundary). */
static int u8_next(const char *line, int cur, int llen) {
    if (cur >= llen) return llen;
    while (cur < llen && u8_cont(line[cur])) cur++;
    if (cur >= llen) return llen;
    return cur + u8_charlen(line + cur, llen - cur);
}

/* Redraw the input line with the cursor at `cur`.
 * 3.0.0-WP04-fix1 (bug 7): the redraw must be PROMPT-AWARE and must
 * clear to the PREVIOUS rendered length, not one trailing cell:
 *  - the old redraw started at column 0, painting the line OVER the
 *    prompt: broken cursor geometry and what looked like duplicated
 *    text after every history/cursor operation;
 *  - clearing exactly one cell left the tail of a recalled longer
 *    history entry on screen (the "history concatenation" ghost)
 *    and left stale bytes after delete/kill operations ("delete does
 *    not redraw"). The prompt is remembered in g_le_prompt by the
 * read loop; g_le_prevlen tracks the previous rendered length. */
static const char *g_le_prompt = "";
static int g_le_prevlen = 0;

static void le_redraw(const char *line, int llen, int cur) {
    char cr = '\r';
    char sp = ' ';
    int plen = strlen_(g_le_prompt);
    sys_write(1, &cr, 1);
    sys_write(1, g_le_prompt, plen);
    if (llen > 0) sys_write(1, line, llen);
    for (int i = llen; i < g_le_prevlen; i++)
        sys_write(1, &sp, 1);      /* wipe the old render's tail */
    sys_write(1, &cr, 1);
    sys_write(1, g_le_prompt, plen);
    if (cur > 0) sys_write(1, line, cur);
    g_le_prevlen = llen;
}

/* Insert a char at the cursor position. Returns the new cursor.
 * (Byte-at-a-time on purpose: the multi-byte characters of a pasted
 * CJK glyph accumulate one byte per key event exactly as the serial
 * bridge delivers them; the renderer above reassembles them.) */
static int le_insert(char *line, int llen, int cur, char c, int cap) {
    if (llen + 1 >= cap) return cur;
    if (cur == llen) {
        line[llen] = c;
        putc_(c);
    } else {
        for (int i = llen; i > cur; i--) line[i] = line[i - 1];
        line[cur] = c;
        le_redraw(line, llen + 1, cur + 1);
    }
    line[llen + 1] = 0;
    return cur + 1;
}

/* Delete the char before the cursor (whole UTF-8 character, wipe
 * exactly as many cells as it rendered). */
static int le_backspace(char *line, int llen, int cur) {
    if (cur <= 0) return cur;
    int pstart = u8_prev(line, cur);
    int n = cur - pstart;
    int cols = u8_cols(line + pstart, n);
    for (int i = pstart; i + n <= llen; i++) line[i] = line[i + n];
    line[llen - n] = 0;
    if (cur == llen) {
        for (int i = 0; i < cols; i++) puts_("\b \b");
    } else {
        le_redraw(line, llen - n, pstart);
    }
    return pstart;
}

/* Delete the char AT the cursor (whole UTF-8 character). */
static int le_delete(char *line, int llen, int cur) {
    if (cur >= llen) return cur;
    if (cur < llen && u8_cont(line[cur]))
        cur = u8_prev(line, cur);   /* defensive: snap to boundary */
    int n = u8_charlen(line + cur, llen - cur);
    for (int i = cur; i + n <= llen; i++) line[i] = line[i + n];
    line[llen - n] = 0;
    le_redraw(line, llen - n, cur);
    return cur;
}

/* Main shell loop */
void _start(void) {
    /* Initialize environment */
    env_set("PATH", "/bin:/");
    env_set("HOME", "/");
    env_set("PS1", "ush> ");

    /* 3.0.0-WP04-fix1 (bug 8): the banner version tracks the REAL
     * kernel release - fetched from the uname service at startup -
     * instead of a frozen work-package label. The old hardcoded
     * "(WP-08)" string outlived four work packages. The literal
     * below is only the build-time FALLBACK for a failed fetch. */
    {
        char rel[64];
        rel[0] = 0;
        long rc = sys_l1svc(L1SVC_CAT_DISPLAY, L1SVC_DISP_UNAME,
                            (long)"-r", (long)rel, (long)sizeof(rel));
        int rl = 0;
        if (rc == 0) {
            /* 40 was too short for the current version scheme:
             * "3.0.0-WP-09b-acpi-smbios-and-peripheral-buses" is 47
             * characters, so the banner showed a truncated
             * "...peripheral-" with no way to tell it was cut. The
             * buffer is 64; use it. */
            while (rel[rl] && rel[rl] != '\n' && rl < (int)sizeof(rel) - 1) rl++;
            rel[rl] = 0;
        }
        puts_("\nOpen Cube OS User-space Shell (");
        /* WP-compat B9: the fetch occasionally loses the race with the
         * splash handoff (see KNOWN_ISSUES) - say so honestly instead
         * of showing a frozen, ever-stale version literal.  `uname -r`
         * is the authoritative surface and it works. */
        puts_(rc == 0 && rel[0] ? rel : "run 'uname -r' for the version");
        puts_(")\n");
    }
    puts_("Type 'help' for built-in commands.\n\n");

    char line[512];
    char expanded[512];
    /* WP-10-wp08fix1: history navigation state */
    int  hist_nav = -1;             /* -1 = typing a draft */
    char hist_draft[256];

    for (;;) {
        /* Print prompt */
        const char *ps1 = env_get("PS1");
        if (!ps1[0]) ps1 = "ush> ";
        puts_(ps1);
        /* 3.0.0-WP04-fix1 (bug 7): the line editor redraw is prompt-
         * aware (see le_redraw) - remember the prompt and reset the
         * previous-render length for the fresh line. */
        g_le_prompt = ps1;
        g_le_prevlen = 0;

        /* Read a line: full editing (history/cursor/Tab/Ctrl+C) */
        int llen = 0;
        int cur = 0;
        int bg = 0;  /* background flag */
        hist_nav = -1;
        line[0] = 0;
        for (;;) {
            long k = sys_getch();
            if (k < 0) { /* No key, spin-wait briefly */
                for (volatile int s = 0; s < 100; s++);
                continue;
            }
            if (k == '\n' || k == '\r') {
                putc_('\n');
                break;
            }
            if (k == 0x03) { /* Ctrl+C: cancel the line */
                puts_("^C\n");
                llen = 0;
                cur = 0;
                line[0] = 0;
                goto next_prompt;
            }
            if (k == 0x80) { /* Up: older history entry */
                if (g_history_count > 0) {
                    if (hist_nav == -1) {
                        strncpy_(hist_draft, line, (int)sizeof(hist_draft));
                        hist_nav = g_history_count - 1;
                    } else if (hist_nav > 0) {
                        hist_nav--;
                    } else {
                        continue;   /* oldest entry */
                    }
                    strncpy_(line, g_history[hist_nav], (int)sizeof(hist_draft));
                    llen = strlen_(line);
                    cur = llen;
                    le_redraw(line, llen, cur);
                }
                continue;
            }
            if (k == 0x81) { /* Down: newer history entry (or draft) */
                if (hist_nav != -1) {
                    if (hist_nav < g_history_count - 1) {
                        hist_nav++;
                        strncpy_(line, g_history[hist_nav], (int)sizeof(hist_draft));
                    } else {
                        hist_nav = -1;
                        strncpy_(line, hist_draft, (int)sizeof(hist_draft));
                    }
                    llen = strlen_(line);
                    cur = llen;
                    le_redraw(line, llen, cur);
                }
                continue;
            }
            if (k == 0x82) { /* Left */
                if (cur > 0) {
                    cur = u8_prev(line, cur);
                    le_redraw(line, llen, cur);
                }
                continue;
            }
            if (k == 0x83) { /* Right */
                if (cur < llen) {
                    cur = u8_next(line, cur, llen);
                    le_redraw(line, llen, cur);
                }
                continue;
            }
            if (k == 0x84 || k == 0x01) { /* Home / Ctrl+A */
                cur = 0;
                le_redraw(line, llen, cur);
                continue;
            }
            if (k == 0x85 || k == 0x05) { /* End / Ctrl+E */
                cur = llen;
                le_redraw(line, llen, cur);
                continue;
            }
            if (k == 0x89) { /* Delete: remove char at cursor */
                cur = le_delete(line, llen, cur);
                llen = strlen_(line);
                continue;
            }
            if (k == 0x15) { /* Ctrl+U: kill to line start */
                if (cur > 0) {
                    int rest = llen - cur;
                    for (int i = 0; i < rest; i++) line[i] = line[cur + i];
                    llen = rest;
                    line[llen] = 0;
                    cur = 0;
                    le_redraw(line, llen, cur);
                }
                continue;
            }
            if (k == 0x0B) { /* Ctrl+K: kill to line end */
                if (cur < llen) {
                    llen = cur;
                    line[llen] = 0;
                    le_redraw(line, llen, cur);
                }
                continue;
            }
            if (k == 0x17) { /* Ctrl+W: kill the previous word */
                if (cur > 0) {
                    int p = cur;
                    while (p > 0 && line[p - 1] == ' ') p--;
                    while (p > 0 && line[p - 1] != ' ') p--;
                    int removed = cur - p;
                    int rest = llen - cur;
                    for (int i = 0; i < rest; i++) line[p + i] = line[cur + i];
                    llen -= removed;
                    line[llen] = 0;
                    cur = p;
                    le_redraw(line, llen, cur);
                }
                continue;
            }
            if (k == 0x08 || k == 0x7F) { /* Backspace */
                cur = le_backspace(line, llen, cur);
                llen = strlen_(line);
                continue;
            }
            if (k == '\t') { /* Tab completion (cursor at end of line) */
                if (cur != llen) continue;   /* simple: complete at EOL only */
                line[llen] = 0;
                /* Try to complete command name or file name */
                /* Find last word */
                int wstart = llen;
                while (wstart > 0 && line[wstart-1] != ' ') wstart--;
                char *word = line + wstart;
                int wlen = llen - wstart;
                if (wlen <= 0) continue;
                /* 3.0.0-WP04-fix1 (bug 7 Tab + bug 6): the candidate set
                 * is the LIVE registry (fetched through the L1SVC
                 * listing - the exact text help prints) plus the true
                 * shell built-ins. The old ~200-name hardcoded array
                 * still listed commands that had moved to apps (and
                 * had drifted from the registry), which is what made
                 * Tab completion complete into stale names. */
                static char regbuf[8192];
                static char *cands[300];
                int ncand = 0;
                long rc = sys_l1svc(L1SVC_CAT_L1, L1SVC_L1_APPS, 0,
                                    (long)regbuf, (long)sizeof(regbuf));
                if (rc == 0) {
                    char *rp = regbuf;
                    while (*rp && ncand < 290) {
                        if (rp[0] == '-' && rp[1] == '-') {
                            /* skip the "-- N programs registered --" footer */
                            while (*rp && *rp != '\n') rp++;
                            if (*rp) rp++;
                            continue;
                        }
                        cands[ncand++] = rp;
                        while (*rp && *rp != '\n') rp++;
                        if (*rp) *rp++ = 0;
                    }
                }
                static const char *le_builtins[] = {
                    "cd", "help", "export", "alias", "unalias",
                    "env", "set", "history", "jobs", "fg", "bg",
                    "exit", (const char *)0
                };
                for (int b = 0; le_builtins[b] && ncand < 299; b++)
                    cands[ncand++] = (char *)le_builtins[b];
                int found = 0;
                int blen = 0;
                char match[64];
                match[0] = 0;
                for (int ci = 0; ci < ncand; ci++) {
                    if (strncmp_(cands[ci], word, wlen) == 0) {
                        if (found == 0) {
                            strcpy_(match, cands[ci]);
                            blen = strlen_(match);
                        } else {
                            /* Find common prefix */
                            int jj = 0;
                            while (jj < blen && match[jj] && cands[ci][jj] && match[jj] == cands[ci][jj]) jj++;
                            blen = jj;
                            match[blen] = 0;
                        }
                        found++;
                    }
                }
                if (found == 1 && blen > wlen) {
                    /* Complete the word.
                     * BUG #32 FIX (P1): every appended byte is bounded -
                     * a long completion used to run line[llen++] past
                     * the 512-byte buffer (out-of-bounds write). */
                    for (int i = wlen; i < blen && llen < 510; i++) {
                        line[llen++] = match[i];
                        putc_(match[i]);
                    }
                    /* Add space if single match */
                    if (llen < 510) { line[llen++] = ' '; putc_(' '); }
                } else if (found > 1 && blen > wlen) {
                    /* Complete common prefix */
                    for (int i = wlen; i < blen && llen < 510; i++) {
                        line[llen++] = match[i];
                        putc_(match[i]);
                    }
                }
                /* P4 fix: if no builtin matched AND the word looks like a
                 * file path (contains '/' or the previous token is a command
                 * that takes a file arg like nano/vi/cat/...), try to
                 * complete file names from the VFS. */
                if (found == 0 && wlen > 0) {
                    /* Determine the directory to scan. */
                    char dir[64];
                    char file_prefix[64];
                    int dlen = 0;
                    int flen = 0;
                    int last_slash = -1;
                    for (int i = 0; i < wlen; i++) {
                        if (word[i] == '/') last_slash = i;
                    }
                    if (last_slash >= 0) {
                        /* Copy directory part up to and including the slash. */
                        for (int i = 0; i <= last_slash; i++) {
                            if (dlen < 63) dir[dlen++] = word[i];
                        }
                        dir[dlen] = 0;
                        for (int i = last_slash + 1; i < wlen; i++) {
                            if (flen < 63) file_prefix[flen++] = word[i];
                        }
                        file_prefix[flen] = 0;
                    } else {
                        /* No slash — scan cwd. */
                        dir[0] = '.'; dir[1] = 0; dlen = 1;
                        for (int i = 0; i < wlen; i++) {
                            if (flen < 63) file_prefix[flen++] = word[i];
                        }
                        file_prefix[flen] = 0;
                    }
                    /* Scan the directory entries via sys_readdir. */
                    char fmatch[64];
                    int fblen = 0;
                    int ffound = 0;
                    fmatch[0] = 0;
                    for (int idx = 0; idx < 64; idx++) {
                        /* WP-10-wp08fix1 FIX: the kernel copies
                         * sizeof(fs_vfs_dirent_t) bytes (char name[64]; int
                         * type; u64 inode) - the old 32-byte-name local
                         * struct here was smaller than that and the kernel
                         * copy overflowed this stack frame. Use the same
                         * layout as ush_dirent (64-byte name). */
                        struct ush_dirent e;
                        memset_(&e, 0, (int)sizeof(e));
                        if (sys_readdir((long)dir, idx, (long)&e) < 0) break;
                        if (e.name[0] == 0) break;
                        /* Check if the entry starts with file_prefix. */
                        int plen = flen;
                        int matches = 1;
                        for (int j = 0; j < plen; j++) {
                            if (e.name[j] != file_prefix[j]) { matches = 0; break; }
                        }
                        if (!matches) continue;
                        if (ffound == 0) {
                            for (int j = 0; j < 32 && e.name[j]; j++) {
                                if (fblen < 63) fmatch[fblen++] = e.name[j];
                            }
                            fmatch[fblen] = 0;
                        } else {
                            int j = 0;
                            while (j < fblen && fmatch[j] && e.name[j] && fmatch[j] == e.name[j]) j++;
                            fblen = j;
                            fmatch[fblen] = 0;
                        }
                        ffound++;
                    }
                    if (ffound == 1 && fblen > flen) {
                        /* Complete the file name.
                         * BUG #32 FIX: bounded append (see above). */
                        for (int i = flen; i < fblen && llen < 510; i++) {
                            line[llen++] = fmatch[i];
                            putc_(fmatch[i]);
                        }
                        if (llen < 510) { line[llen++] = ' '; putc_(' '); }
                    } else if (ffound > 1 && fblen > flen) {
                        for (int i = flen; i < fblen && llen < 510; i++) {
                            line[llen++] = fmatch[i];
                            putc_(fmatch[i]);
                        }
                    }
                }
                /* WP-10-wp08fix1: redraw the whole line after completion
                 * (same rendering rule as the kernel oc> line editor) so
                 * the completed word is always visible in place. */
                cur = llen;
                le_redraw(line, llen, cur);
                continue;
            }
            /* WP-10-tui-qa: the old empty '&' branch here was dead code
             * (the real background handling is the line[llen-1]=='&'
             * check after Enter, below); removed. */
            /* 3.0.0-WP04-fix1 (bug 7 char loss): serial-pasted UTF-8
             * bytes (CJK text) arrive biased by +0x100 from the COM1
             * bridge (they must not collide with the OC_KEY_* special
             * range). The old filter dropped them silently - pasted
             * Chinese simply vanished from the line. Strip the bias
             * and store the RAW byte: a multi-byte glyph accumulates
             * byte-by-byte exactly as the kernel console editor does,
             * and the terminal reassembles it on echo. */
            if (k >= 0x100 && k <= 0x1FF) {
                char c = (char)(k & 0xFF);
                cur = le_insert(line, llen, cur, c, 511);
                llen = strlen_(line);
                continue;
            }
            if (k >= 0x20 && k < 0x7F && llen < 510) {
                cur = le_insert(line, llen, cur, (char)k, 511);
                llen = strlen_(line);
            }
        }
        line[llen] = 0;
        long len = llen;

        /* Check for & (background) */
        if (len > 0 && line[len-1] == '&') {
            bg = 1;
            line[--len] = 0;
            /* Trim trailing space */
            while (len > 0 && line[len-1] == ' ') line[--len] = 0;
        }

        /* Skip empty lines */
        if (!line[0]) {
        next_prompt:
            continue;
        }

        /* Add to history */
        history_add(line);

        /* Expand $VAR */
        expand_env(line, expanded, 512);

        /* Check for jobs/fg/bg builtins (need shell state) */
        {
            /* parse first word */
            int ti = 0;
            while (expanded[ti] && expanded[ti] != ' ') ti++;
            char saved = expanded[ti];
            expanded[ti] = 0;
            if (streq(expanded, "jobs")) {
                for (int i = 0; i < g_job_count; i++) {
                    if (g_jobs[i].active) {
                        putu_(i); puts_(" "); puts_(g_jobs[i].name); puts_("\n");
                    }
                }
                bg = 0;
                goto done_cmd;
            }
            if (streq(expanded, "fg") || streq(expanded, "bg")) {
                expanded[ti] = saved;
                /* Simple: just print "not available in this context" */
                puts_("ush: job control requires external programs\n");
                bg = 0;
                goto done_cmd;
            }
            expanded[ti] = saved;
        }

        /* Execute (with background flag) */
        if (bg) {
            /* Background: fork without wait */
            long pid = sys_fork();
            if (pid == 0) {
                /* Child: run the command */
                exec_pipeline(expanded);
                sys_exit2(0);
            }
            /* Parent: don't wait, track as background job */
            if (g_job_count < 16) {
                /* Store job name (simplified) */
                strncpy_(g_jobs[g_job_count].name, expanded, 31);
                g_jobs[g_job_count].pid = (int)pid;
                g_jobs[g_job_count].active = 1;
                g_job_count++;
            }
            puts_("[");
            putu_(g_job_count);
            puts_("] ");
            putu_(pid);
            puts_("\n");
        } else {
            exec_pipeline(expanded);
        }
    done_cmd:
        bg = 0;
    }
}
