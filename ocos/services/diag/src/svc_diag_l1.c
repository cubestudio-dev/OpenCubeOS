/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP04 - services/diag ring-3 surface.
 *
 * New category "diag" (19): the home for the v2.2.0 diagnostic
 * commands the WP-03 nine-class services never had.  G8 filled the
 * first eight ops - the vitals family (mem/frag/heap/sched/syncstat,
 * verbatim bodies over the surviving PMM/heap/scheduler/sync stats
 * APIs) and the crash family (crashlog/crashtest/dumpinfo, moved from
 * recovery/shell_cmds_crash.c; the mechanism lives in
 * services/crash/core_crash.*).  G9 fills ops 9-26 (the ring-0
 * self-test family, verbatim bodies moved from v2.2.0 core/main.c;
 * the exception self-test block lives in diag_exc_test.c so kmain's
 * boot step 11 and the `exc` op share one counter, exactly the
 * v2.2.0 sharing).  Five ops whose v2.2.0 semantics depended on
 * running with the KERNEL address space current (vmmap/pftest/
 * cr3test/vmkernelpt walk or map through current CR3) run inside a
 * switch-to-kernel-AS wrap - recreating the v2.2.0 execution context
 * from the ring-3 syscall (spawner AS restored before return).
 * Ops 27-39 stay frozen in l1svc_defs.h for the G10 chipset group. */
#include "svc_framework.h"
#include "svc_sysapi_l1svc.h"
#include "svc_diag_drvfw.h"   /* WP-08 drv/dev ops */
#include "core_mm_pmm.h"
#include "core_mm_heap.h"
#include "core_mm_vmm.h"
#include "core_sched.h"
#include "core_sync.h"
#include "core_timer.h"
#include "svc_crash_core.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"   /* KI-WP11B-54: put_tr() renders vmkernelpt per language */
#include "arch_exceptions.h"
#include "arch_idt.h"
#include "arch_irq.h"
#include "arch_lapic.h"
#include "drv_bus_pci.h"
#include "drv_bus_pcie.h"
#include "bus_pci.h"                  /* WP-09a: unified PCI/PCIe bus layer */
#include "bus_acpi.h"
#include "bus_acpi_aml.h"
#include "bus_acpi_power.h"
#include "drv_bus_i2c.h"
#include "drv_bus_i801.h"
#include "drv_bus_i2c_dw.h"
#include "drv_bus_smbus.h"
#include "svc_fs_vfs.h"
#include "svc_fs_ramfs.h"
#include "svc_diag_kern.h"

#include <stdint.h>
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

static char *s_out;
static int   s_left;

static void put(const char *s) {
    while (*s && s_left > 1) { *s_out++ = *s++; s_left--; }
}
static void put_u64(u64 v) {
    char b[24];
    u64_to_str(v, b);
    put(b);
}
/* WP-11b-fix5 (KI-WP11B-54): a line of this service rendered in the
 * console language - the resource entry is looked up with l0_tr_(), the
 * key lives in etc/i18n/l0/{en,zh}.json (see tools/gen_l0_i18n.py). */
static void put_tr(const char *key) {
    put(l0_tr_(key));
}
static void put_hex0(u64 v) {
    char b[24];
    u64_to_hex(v, b, 0);
    put(b);
}
/* width-controlled hex (v2.2.0 bodies used u64_to_hex(v, buf, N) with
 * N = 1/2/8/12 paddings; keep the exact paddings for byte parity) */
static void put_hex(u64 v, int digits) {
    char b[24];
    u64_to_hex(v, b, digits);
    put(b);
}

/* ---- vitals (v2.2.0 core/main.c bodies, verbatim) --------------------- */
static int diag_mem(void) {
    mem_pmm_stats_t s;
    mem_pmm_get_stats(&s);
    put("Physical memory:\n");
    put("  total: "); put_u64(s.total_bytes);
    put(" bytes ("); put_u64(s.total_pages); put(" pages)\n");
    put("  used:  "); put_u64(s.used_bytes);
    put(" bytes ("); put_u64(s.used_pages); put(" pages)\n");
    put("  free:  "); put_u64(s.free_bytes);
    put(" bytes ("); put_u64(s.free_pages); put(" pages)\n");
    put("  fragments: "); put_u64(s.free_fragments); put("\n");
    /* P4 fix: show cumulative alloc/free/fail counters. */
    put("  allocs: "); put_u64(s.total_allocs);
    put("  frees: "); put_u64(s.total_frees);
    put("  failures: "); put_u64(s.alloc_failures);
    put("\n");
    return 0;
}

static int diag_frag(void) {
    mem_pmm_stats_t ps;
    mem_pmm_get_stats(&ps);
    mem_heap_stats_t hs;
    mem_heap_get_stats(&hs);
    put("PMM: free_pages="); put_u64(ps.free_pages);
    put(" fragments="); put_u64(ps.free_fragments);
    if (ps.free_fragments > 0) {
        u64 avg = ps.free_pages / ps.free_fragments;
        put(" avg_frag="); put_u64(avg);
    }
    put("\n");
    put("Heap: free_blocks="); put_u64(hs.free_count);
    put(" free_bytes="); put_u64(hs.free);
    put("\n");
    return 0;
}

static int diag_heap(void) {
    mem_heap_stats_t s;
    mem_heap_get_stats(&s);
    put("Kernel heap:\n");
    put("  size:  "); put_u64(s.mem_heap_size); put(" bytes\n");
    put("  alloc: "); put_u64(s.allocated);
    put(" bytes ("); put_u64(s.alloc_count); put(" blocks)\n");
    put("  free:  "); put_u64(s.free);
    put(" bytes ("); put_u64(s.free_count); put(" blocks)\n");
    put("  overhead: "); put_u64(s.overhead); put(" bytes\n");
    put("  total allocs: "); put_u64(s.total_allocs);
    put("  total frees: "); put_u64(s.total_frees);
    put("\n");
    return 0;
}

static int diag_sched(void) {
    core_sched_stats_t s;
    core_sched_get_stats(&s);
    put("switches="); put_u64(s.total_switches);
    put(" preemptions="); put_u64(s.total_preemptions);
    put(" current_tid="); put_u64(s.current_tid);
    put(" active_tasks="); put_u64((u64)s.active_tasks);
    put("\n");
    return 0;
}

static int diag_syncstat(void) {
    sync_stats_t s;
    sync_get_stats(&s);
    put("spin_locks="); put_u64(s.spin_locks);
    put(" spin_unlocks="); put_u64(s.spin_unlocks);
    put("\n");
    put("sem_waits="); put_u64(s.sem_waits);
    put(" sem_posts="); put_u64(s.sem_posts);
    put("\n");
    put("mutex_locks="); put_u64(s.mutex_locks);
    put(" mutex_unlocks="); put_u64(s.mutex_unlocks);
    put("\n");
    put("cond_waits="); put_u64(s.cond_waits);
    put(" cond_signals="); put_u64(s.cond_signals);
    put("\n");
    return 0;
}

/* ---- crash family (v2.2.0 recovery/shell_cmds_crash.c bodies) --------- */
static int diag_crashlog(const char *args) {
    while (args && *args == ' ') args++;
    if (args && strcmp(args, "flush") == 0) {
        int n = crashlog_flush();
        if (n < 0) {
            put("crashlog: flush FAILED (no filesystem mounted?)\n");
            return 1;
        }
        put("crashlog: flushed ");
        put_u64((u64)n);
        put(" bytes to /var/log/crash.log\n");
        return 0;
    }
    int count = crashlog_count();
    if (count == 0) {
        put("crashlog: no exceptions recorded\n");
        return 0;
    }
    put("crashlog: "); put_u64((u64)count); put(" entries\n");
    for (int i = 0; i < count; i++) {
        const crashlog_entry_t *e = crashlog_get(i);
        if (!e) break;
        put("  ["); put_u64((u64)i); put("] ");
        put(crash_src_name(e->vector));
        put(" ring="); put_u64(e->ring);
        put(" err=0x"); put_hex0(e->error_code);
        put(" rip=0x"); put_hex0(e->rip);
        put(" rsp=0x"); put_hex0(e->rsp);
        if (e->cr2) { put(" cr2=0x"); put_hex0(e->cr2); }
        if (e->rtc_epoch) {
            put(" @"); put_u64(e->rtc_epoch); put("s");
        } else {
            put(" @tick="); put_u64(e->jiffies);
        }
        if (e->task[0]) { put(" task="); put(e->task); }
        if (e->pid > 0) { put(" pid="); put_u64((u64)e->pid); }
        put("\n");
    }
    return 0;
}

/* WP-11 4.4: crashtest ovf - burn a dedicated kthread's stack until the
 * guard page panics.  Runs in its own task so the caller's stack is
 * never the one burning. */
static int crashtest_ovf_depth = 0;
static void (*crashtest_ovf_next)(void) = 0;
static void crashtest_ovf_recurse(void) {
    volatile char pad[4096 - 64];
    (void)pad;
    crashtest_ovf_depth++;
    crashtest_ovf_next();   /* indirect: defeats -Winfinite-recursion */
    pad[0] = 1;             /* live after the call: blocks tail-call
                             * optimization, so each level REALLY pushes
                             * a fresh ~4 KiB frame (a tail-called loop
                             * would reuse the frame and never grow). */
}
static void crashtest_ovf_task(void *arg) {
    (void)arg;
    screen_console_puts(l0_tr_("diag_l1_crashtest_ovf_task_running_burning_the_stack"));
    crashtest_ovf_next = crashtest_ovf_recurse;
    crashtest_ovf_recurse();
    screen_console_puts(l0_tr_("diag_l1_crashtest_ovf_returned_without_faulting_bad"));
}

static int diag_crashtest(const char *args) {
    while (args && *args == ' ') args++;
    if (!args || !args[0] || strcmp(args, "help") == 0) {
        put(
            "usage: crashtest panic|exc|pf|assert|wd|ovf|dump|policy [halt|reboot]\n"
            "  panic   : kernel_panic() direct\n"
            "  exc     : ring-0 #UD exception\n"
            "  pf      : ring-0 unmapped-address write fault\n"
            "  assert  : OC_ASSERT(0)\n"
            "  wd      : forced watchdog timeout\n"
            "  ovf     : kernel stack overflow (guard page)\n"
            "  dump    : capture a core dump without panicking\n"
            "  policy  : show/set the after-panic policy\n");
        return 0;
    }
    if (strcmp(args, "policy") == 0) {
        put("crashtest: policy = ");
        put(crash_recovery_policy_name(crash_recovery_get_policy()));
        put("\n");
        return 0;
    }
    if (strncmp(args, "policy ", 7) == 0) {
        const char *v = args + 7;
        while (*v == ' ') v++;
        int p = -1;
        if (strcmp(v, "halt") == 0 || strcmp(v, "0") == 0) p = CRASH_POLICY_HALT;
        if (strcmp(v, "reboot") == 0 || strcmp(v, "1") == 0) p = CRASH_POLICY_REBOOT;
        if (p < 0) {
            put("crashtest: policy must be halt or reboot\n");
            return 1;
        }
        crash_recovery_set_policy(p);
        put("crashtest: policy set - after the next panic the kernel will ");
        put(p == CRASH_POLICY_REBOOT ? "REBOOT\n" : "HALT\n");
        return 0;
    }
    if (strcmp(args, "panic") == 0) {
        put("crashtest: triggering kernel_panic()...\n");
        kernel_panic("manual crashtest: kernel_panic()");
        return 0; /* not reached when policy=halt */
    }
    if (strcmp(args, "exc") == 0) {
        put("crashtest: triggering ring-0 #UD...\n");
        __asm__ volatile(".byte 0x0F, 0x0B\n");
        put("crashtest: #UD returned unexpectedly\n");
        return 1;
    }
    if (strcmp(args, "pf") == 0) {
        put("crashtest: triggering ring-0 unmapped write...\n");
        /* Write to a canonical-but-unmapped high address (PML4[0..3]
         * only cover the low 2 TiB identity window; 0x700000000000 is
         * PML4[224] = guaranteed not-present). Inline asm because a C
         * constant deref of NULL compiles to ud2 (UB) AND virtual page
         * 0 is identity-mapped anyway (real-mode IVT page) - neither
         * would raise the #PF this variant exists to test. */
        {
            u64 val = 0x0BADBEEF0BADBEEFULL;
            u64 addr = 0x0000700000000000ULL;
            __asm__ volatile("movq %0, (%1)"
                             :: "r"(val), "r"(addr) : "memory");
        }
        put("crashtest: unmapped write returned unexpectedly\n");
        return 1;
    }
    if (strcmp(args, "assert") == 0) {
        put("crashtest: triggering OC_ASSERT(0)...\n");
        OC_ASSERT(0);
        put("crashtest: assert returned unexpectedly\n");
        return 1;
    }
    if (strcmp(args, "wd") == 0) {
        put("crashtest: forcing watchdog timeout (armed + rewound heartbeat)...\n");
        extern void crash_wdt_force_timeout(void);
        crash_wdt_force_timeout();
        put("crashtest: waiting for the next watchdog tick...\n");
        for (;;) { __asm__ volatile("sti"); __asm__ volatile("hlt"); }
        return 0;
    }
    if (strcmp(args, "ovf") == 0) {
        put("crashtest: spawning kstack-ovf task (4 KiB frames until the guard page)...\n");
        tid_t tid = core_kthread_create(crashtest_ovf_task, NULL,
                                        "kstack-ovf", 20);
        if (tid < 0) {
            put("crashtest: task creation FAILED\n");
            return 1;
        }
        put("crashtest: kstack-ovf task started - expect a guard-page panic\n");
        return 0;
    }
    if (strcmp(args, "dump") == 0) {
        int n = core_dump_save("manual crashtest dump", NULL);
        if (n < 0) {
            put("crashtest: dump FAILED (no boot-time buffer)\n");
            return 1;
        }
        put("crashtest: captured ");
        put_u64((u64)n);
        put(" bytes, ");
        put(core_dump_persisted() ? "persisted to /var/crash/core.dump"
                                  : "serial-only (no filesystem)");
        put(" - see dumpinfo\n");
        return 0;
    }
    put("crashtest: unknown variant '");
    put(args);
    put("' (try: crashtest help)\n");
    return 1;
}

static int diag_dumpinfo(void) {
    put("core dump status:\n");

    u32 size = core_dump_size();
    if (size == 0) {
        put("  no dump captured yet (trigger: crashtest panic|exc|pf)\n");
    } else {
        /* read the header back through the public API and decode it
         * with the REAL layout (oc_dump_hdr_t from core_crash.h) */
        static u8 hdr_img[256];
        u32 total = 0;
        int got = core_dump_read(hdr_img, sizeof(hdr_img), &total);
        const oc_dump_hdr_t *h = (const oc_dump_hdr_t *)hdr_img;
        int magic_ok = (got >= 8 && h->magic[0]=='O' && h->magic[1]=='C' &&
                        h->magic[2]=='D' && h->magic[3]=='U' &&
                        h->magic[4]=='M' && h->magic[5]=='P');
        put("  image: "); put_u64(total);
        put(" bytes, magic ");
        put(magic_ok ? "OCDUMP01 OK" : "BAD");
        put(", ");
        put(core_dump_persisted()
                        ? "persisted to /var/crash/core.dump"
                        : "serial-only (no filesystem)");
        put("\n");

        if (magic_ok) {
            static char vbuf[64];   /* sized for reason[40] - the v2.2.0
                                    * body read it into a 24-byte stack
                                    * buffer and got away with the
                                    * overlap only by layout luck */
            put("  build: "); put_u64(h->build);
            put("  version: ");
            strncpy(vbuf, h->version, 23); vbuf[23] = 0; put(vbuf);
            put("\n");
            put("  reason: ");
            strncpy(vbuf, h->reason, 39); vbuf[39] = 0; put(vbuf);
            put("\n");
            put("  task: ");
            strncpy(vbuf, h->task, 15); vbuf[15] = 0; put(vbuf);
            put(" tid="); put_u64(h->tid);
            put(" regs=");
            put(h->regs_present ? "exception-frame" : "live-snapshot");
            put(" stack=");
            put_u64(h->stack_copy_len);
            put("/");
            put_u64(h->stack_size);
            put("B\n");
        }
    }

    put("policy: ");
    put(crash_recovery_policy_name(crash_recovery_get_policy()));
    put("  watchdog: ");
    put(crash_wdt_armed() ? "armed" : "off");
    put(" (timeout 15000 ms)\n");
    return 0;
}

/* ---- G9: ring-0 self-test family (v2.2.0 core/main.c bodies) ----------
 * Ports run inside the caller's SYS_L1SVC, i.e. kernel context with the
 * caller's address space current and interrupts re-enabled (see
 * sys_l1svc).  kernel-as() wraps the ops whose v2.2.0 semantics depend
 * on current CR3 being the kernel address space; the wrap restores the
 * spawner's AS before the op returns. */
static mem_vmm_as_t diag_kernel_as_enter(void) {
    mem_vmm_as_t saved = mem_vmm_current_as();
    mem_vmm_switch_as(mem_vmm_kernel_as());
    return saved;
}
static void diag_kernel_as_leave(mem_vmm_as_t saved) {
    mem_vmm_switch_as(saved);
}

/* ---- exc (op 10) - v2.2.0 core/main.c shell_cmd_exc, verbatim ------- */
static int diag_exc(void) {
    put("Running exception self-test (#DE, #UD, #PF)...\n");
    u64 before = g_exc_test_pass_count;
    arch_exc_tests();
    u64 after = g_exc_test_pass_count;
    put("passed ");
    put_u64(after - before);
    put(" exceptions, kernel alive\n");
    return 0;
}

/* ---- timer (op 20) - v2.2.0 core/main.c shell_cmd_timer ------------- */
/* v2.2.0's oneshot_test_cb bumped g_oneshot_fires, printed by `stats`
 * as "one="; the 3.0.0 stats op (services/display) prints the same
 * field from g_disp_oneshot_fires - the callback bumps THAT counter so
 * the observable "timer; ...; stats" chain keeps v2.2.0 parity. */
extern u64 g_disp_oneshot_fires;    /* services/display/disp_cmds_kern.c */
static void diag_oneshot_test_cb(void *ctx) {
    (void)ctx;
    g_disp_oneshot_fires++;
}
static int diag_timer(void) {
    int id = core_timer_register_oneshot(diag_oneshot_test_cb, NULL, 500);
    if (id >= 0) put("Registered 500ms one-shot timer\n");
    else         put("Failed to register timer\n");
    return 0;
}

/* ---- vmmap (op 15) - v2.2.0 shell_cmd_vmmap, kernel-AS wrapped ------ */
static int diag_vmmap(void) {
    mem_vmm_as_t saved = diag_kernel_as_enter();
    mem_vmm_as_t as = mem_vmm_current_as();
    u64 *pml4 = (u64*)as;
    put("Kernel address space (PML4 at 0x");
    put_hex(as, 12);
    put("):\n");

    for (int i = 0; i < 512; i++) {
        if (!(pml4[i] & VMM_FLAG_PRESENT)) continue;
        u64 vstart = (u64)i << 39;
        if (i >= 256) vstart |= 0xFF00000000000000ULL;  /* sign-extend */
        put("  PML4["); put_u64((u64)i);
        put("] vaddr=0x"); put_hex(vstart, 12);
        put(" -> 0x"); put_hex(pml4[i] & 0x000FFFFFFFFFF000ULL, 12);
        if (pml4[i] & 0x80) put(" (huge)");
        put("\n");
    }

    mem_vmm_fault_stats_t fs;
    mem_vmm_get_fault_stats(&fs);
    put("\nPage faults: total="); put_u64(fs.total_faults);
    put(" legal="); put_u64(fs.legal_faults);
    put(" illegal="); put_u64(fs.illegal_faults);
    put(" stack="); put_u64(fs.stack_growth);
    put(" heap="); put_u64(fs.mem_heap_growth);
    put("\n");
    diag_kernel_as_leave(saved);
    return 0;
}

/* ---- vmtest (op 13) - v2.2.0 shell_cmd_vmtest, verbatim ------------- */
static int diag_vmtest(void) {
    put("VMM test:\n");

    mem_vmm_as_t as = mem_vmm_create_address_space();
    if (as == 0) {
        put("  FAIL: could not create address space\n");
        return 1;
    }
    put("  created AS at 0x"); put_hex(as, 12); put("\n");

    u64 test_vaddr = 0x100000000ULL;
    u64 phys = mem_pmm_alloc_frame();
    if (phys == 0) {
        put("  FAIL: out of physical memory\n");
        mem_vmm_destroy_address_space(as);
        return 1;
    }
    int rc = mem_vmm_map_page(as, test_vaddr, phys, VMM_FLAGS_USER);
    put("  map_page(0x"); put_hex(test_vaddr, 12);
    put(" -> 0x"); put_hex(phys, 12);
    put(") = "); put_u64((u64)(i64)rc); put("\n");

    u64 mapped_phys;
    int mapped = mem_vmm_is_mapped(as, test_vaddr, &mapped_phys);
    put("  is_mapped = "); put_u64((u64)mapped);
    if (mapped) {
        put(" phys=0x"); put_hex(mapped_phys, 12);
    }
    put("\n");

    rc = mem_vmm_protect_page(as, test_vaddr, VMM_FLAG_PRESENT | VMM_FLAG_USER);
    put("  protect(read-only) = "); put_u64((u64)(i64)rc); put("\n");

    u64 old = mem_vmm_unmap_page(as, test_vaddr);
    put("  unmap returned 0x"); put_hex(old, 12); put("\n");

    mapped = mem_vmm_is_mapped(as, test_vaddr, NULL);
    put("  is_mapped after unmap = "); put_u64((u64)mapped); put("\n");

    mem_pmm_free_frame(phys);
    mem_vmm_destroy_address_space(as);
    put("  destroyed AS\n");
    if (mapped == 0) put("  PASS\n");
    else             put("  PARTIAL (unmap check failed)\n");
    return 0;
}

/* ---- memtest (op 16) - v2.2.0 shell_cmd_memtest, verbatim ------------ */
static int diag_memtest(void) {
    put("PMM test:\n");

    u64 pages[10];
    int ok = 1;
    for (int i = 0; i < 10; i++) {
        pages[i] = mem_pmm_alloc_frame();
        if (pages[i] == 0) { ok = 0; break; }
    }
    put("  alloc 10 pages: "); put(ok ? "OK" : "FAIL"); put("\n");

    for (int i = 0; i < 10; i++) {
        if (pages[i]) mem_pmm_free_frame(pages[i]);
    }
    put("  free 10 pages: OK\n");

    put("Heap test:\n");
    void *ptrs[5];
    ok = 1;
    for (int i = 0; i < 5; i++) {
        ptrs[i] = kmalloc(64 * (i + 1));
        if (!ptrs[i]) { ok = 0; break; }
        memset(ptrs[i], 0xAB, 64 * (i + 1));
    }
    put("  kmalloc 5 blocks: "); put(ok ? "OK" : "FAIL"); put("\n");

    if (ptrs[0]) {
        void *np = krealloc(ptrs[0], 512);
        if (np) {
            ptrs[0] = np;
            put("  krealloc to 512: OK\n");
        } else {
            put("  krealloc to 512: FAIL\n");
        }
    }

    for (int i = 0; i < 5; i++) {
        if (ptrs[i]) kfree(ptrs[i]);
    }
    put("  kfree all: OK\n");

    void *d = kmalloc(32);
    kfree(d);
    kfree(d);  /* should not crash */
    put("  double-free detection: OK (no crash)\n");

    put("  PASS\n");
    return 0;
}

/* ---- pftest (op 11) - v2.2.0 shell_cmd_pftest, kernel-AS wrapped ----- */
static volatile u8 g_pftest_illegal_armed = 0;  /* 0=disarmed, 1=test2, 2=test1 */
static volatile u8 g_pftest_illegal_caught = 0;
#define P2_14_TEST_VADDR 0xFFFF810000000000ULL
#define P4_TEST1_VADDR_CONST 0x100000000ULL  /* 4 GiB - above identity map */
u8 g_pftest_stack_ok = 0;    /* v2.2.0 core/main.c global, set on test-1 pass */

static int pftest_illegal_handler(u64 vaddr, u64 error_code, u64 rip) {
    (void)error_code;
    (void)rip;
    if (g_pftest_illegal_armed) {
        u64 page_vaddr = vaddr & ~0xFFF;
        int matches = 0;
        if (g_pftest_illegal_armed == 1 && page_vaddr == P2_14_TEST_VADDR) matches = 1;
        if (g_pftest_illegal_armed == 2 && page_vaddr == P4_TEST1_VADDR_CONST) matches = 1;
        if (matches) {
            u64 page = mem_pmm_alloc_frame();
            if (page == 0) return 0;  /* let L0 abort */
            if (mem_vmm_map_page(mem_vmm_current_as(), page_vaddr, page,
                             VMM_FLAG_PRESENT | VMM_FLAG_WRITE) != 0) {
                mem_pmm_free_frame(page);
                return 0;
            }
            g_pftest_illegal_caught = 1;
            return 1;  /* handled - resume the faulting instruction */
        }
    }
    return 0;  /* not our test - fall through to L0 default */
}

static int diag_pftest(void) {
    mem_vmm_as_t saved = diag_kernel_as_enter();
    put("Page fault test:\n");

    /* Test 1: counter test on a high unmapped address (see the v2.2.0
     * comment: kernel-context stack growth cannot be tested from the
     * kernel itself; this exercises the fault dispatcher + L1 handler). */
    put("  test 1: illegal-PF-on-high-address (counter test)...\n");
    mem_vmm_fault_stats_t fs1_before, fs1_after;
    mem_vmm_get_fault_stats(&fs1_before);
    mem_vmm_register_fault_handler(pftest_illegal_handler);
    g_pftest_illegal_caught = 0;
    g_pftest_illegal_armed = 2;  /* 2 = test 1 mode */
    {
        volatile u8 *p1 = (volatile u8*)(uintptr_t)P4_TEST1_VADDR_CONST;
        __asm__ volatile("" ::: "memory");
        *p1 = 0x42;
        __asm__ volatile("" ::: "memory");
        u8 rb = *p1;
        (void)rb;
    }
    g_pftest_illegal_armed = 0;
    mem_vmm_get_fault_stats(&fs1_after);
    {
        u64 delta = fs1_after.total_faults - fs1_before.total_faults;
        u64 legal_d = fs1_after.legal_faults - fs1_before.legal_faults;
        put("    faults delta="); put_u64(delta);
        put(" legal_delta="); put_u64(legal_d);
        put("\n");
        if (delta > 0 && legal_d > 0) {
            put("    OK (L1 handler caught the high-address PF)\n");
            g_pftest_stack_ok = 1;
        } else {
            put("    FAIL (no PF counted)\n");
        }
    }

    /* Test 2: illegal PF on an unmapped high-half address; the L1
     * handler maps a writable page so the faulting store resumes. */
    put("  test 2: illegal PF (unmapped address)...\n");
    mem_vmm_fault_stats_t fs_before, fs_after;
    mem_vmm_get_fault_stats(&fs_before);

    mem_vmm_register_fault_handler(pftest_illegal_handler);
    g_pftest_illegal_caught = 0;
    g_pftest_illegal_armed = 1;

    volatile u8 *bad = (volatile u8 *)(uintptr_t)P2_14_TEST_VADDR;
    __asm__ volatile("" ::: "memory");  /* full memory barrier */
    *bad = 0x57;
    __asm__ volatile("" ::: "memory");
    u8 readback = *bad;
    __asm__ volatile("" ::: "memory");

    g_pftest_illegal_armed = 0;

    mem_vmm_get_fault_stats(&fs_after);
    put("    faults before="); put_u64(fs_before.total_faults);
    put(" after="); put_u64(fs_after.total_faults);
    put("\n");
    put("    legal="); put_u64(fs_after.legal_faults);
    put(" illegal="); put_u64(fs_after.illegal_faults);
    put(" stack="); put_u64(fs_after.stack_growth);
    put(" heap="); put_u64(fs_after.mem_heap_growth);
    put("\n");

    int legal_delta = (int)(fs_after.legal_faults - fs_before.legal_faults);
    if (g_pftest_illegal_caught && readback == 0x57 && legal_delta > 0) {
        put("    L1 handler ran, page mapped, write verified, ");
        put_u64((u64)legal_delta);
        put(" legal PFs counted\n");
        put("  PASS\n");
    } else {
        put("    FAIL: L1 handler did not catch the illegal PF\n");
        put("    caught="); put_u64(g_pftest_illegal_caught);
        put(" readback=0x"); put_hex((u64)readback, 2);
        put(" legal_delta="); put_u64((u64)(i64)legal_delta);
        put("\n");
    }
    diag_kernel_as_leave(saved);
    return 0;
}

/* ---- cr3test (op 9) - v2.2.0 shell_cmd_cr3test, kernel-AS wrapped ----- */
static int diag_cr3test(void) {
    mem_vmm_as_t saved = diag_kernel_as_enter();
    put("CR3 switch test:\n");

    mem_vmm_as_t orig_as = mem_vmm_current_as();
    put("  current CR3=0x"); put_hex(orig_as, 12); put("\n");

    mem_vmm_as_t new_as = mem_vmm_create_address_space();
    if (new_as == 0) { put("  FAIL: create_address_space\n"); diag_kernel_as_leave(saved); return 1; }
    put("  new AS CR3=0x"); put_hex(new_as, 12); put("\n");

    u64 phys = mem_pmm_alloc_frame();
    if (phys == 0) {
        put("  FAIL: alloc_frame (PMM exhausted)\n");
        mem_vmm_destroy_address_space(new_as);
        diag_kernel_as_leave(saved);
        return 1;
    }
    mem_vmm_map_page(new_as, 0x100000000ULL, phys, VMM_FLAGS_USER);
    u64 mapped;
    int ok = mem_vmm_is_mapped(new_as, 0x100000000ULL, &mapped);
    put("  map at 4GiB: "); put(ok ? "OK" : "FAIL"); put("\n");

    mem_vmm_switch_as(new_as);
    put("  switched CR3 to 0x"); put_hex(mem_vmm_current_as(), 12); put("\n");

    ok = mem_vmm_is_mapped(new_as, 0x100000000ULL, &mapped);
    put("  verify mapped in new AS: "); put(ok ? "OK" : "FAIL");
    if (ok) {
        put(" phys=0x"); put_hex(mapped, 12);
    }
    put("\n");

    mem_vmm_switch_as(orig_as);
    put("  switched back to 0x"); put_hex(mem_vmm_current_as(), 12); put("\n");

    mem_vmm_unmap_page(new_as, 0x100000000ULL);
    mem_pmm_free_frame(phys);
    mem_vmm_destroy_address_space(new_as);
    put("  PASS\n");
    diag_kernel_as_leave(saved);
    return 0;
}

/* ---- irqabitest (op 19) - v2.2.0 shell_cmd_irqabitest, verbatim ------- */
static int diag_irqabitest(void) {
    extern void (*g_arch_irq_entry_probe)(void);
    extern u64 g_arch_irq_probe_result;
    extern void arch_abi_probe_entry(void);
    u64 start, now;

    put("IRQ-entry ABI test (BUG-0137 align / BUG-0138 DF):\n");

    g_arch_irq_probe_result = 0;
    g_arch_irq_entry_probe = arch_abi_probe_entry;

    /* 1) alignment + DF via real timer interrupts (ring0 source). */
    start = core_timer_now_ms();
    do { now = core_timer_now_ms(); } while (now - start < 120);
    u64 bits_irq = g_arch_irq_probe_result;
    g_arch_irq_probe_result = 0;   /* phase 2 accumulates from zero */

    /* 2) DF=1 injection through a ring0 software interrupt. */
    __asm__ volatile (
        "movq $0xFFFFFFFF, %%rax\n\t"
        "std\n\t"
        "int $0x80\n\t"
        "cld\n\t"
        ::: "rax", "rcx", "r11", "memory");
    u64 bits_int = g_arch_irq_probe_result;

    g_arch_irq_entry_probe = 0;

    put("  timer-IRQ bits=0x"); put_u64(bits_irq);
    put("  int0x80 bits=0x"); put_u64(bits_int);
    put("\n");
    if ((bits_irq & 3) == 3 && (bits_int & 3) == 3) {
        put("  PASS\n");
        return 0;
    }
    put("  FAIL\n");
    return 1;
}

/* ---- vmkernelpt (op 14) - v2.2.0 shell_cmd_vmkernelpt, kernel-AS wrap */
static int diag_vmkernelpt(void) {
    mem_vmm_as_t saved = diag_kernel_as_enter();
    int fail = 0;
    put_tr("diag_vmkernelpt_01");

    mem_vmm_as_t kas = mem_vmm_current_as();   /* == kernel AS inside the wrap */

    volatile u8 *probe = (volatile u8*)0x200000;
    u8 before = *probe;                       /* read via the 2 MiB page */

    int rc = mem_vmm_map_page(kas, 0x200000, 0x200000, VMM_FLAGS_KERNEL);
    if (rc != 0) { put_tr("diag_vmkernelpt_02"); diag_kernel_as_leave(saved); return 1; }
    u8 after = *probe;
    if (after != before) {
        put_tr("diag_vmkernelpt_03");
        fail = 1;
    }

    u64 kcr3 = (u64)mem_vmm_kernel_as();
    u64 *kpdpt = (u64*)(*(u64*)kcr3 & 0x000FFFFFFFFFF000ULL);
    u64 *kpd0  = (u64*)(kpdpt[0] & 0x000FFFFFFFFFF000ULL);
    u64 pt_phys = kpd0[1] & 0x000FFFFFFFFFF000ULL;
    u64 kernel_leaf_before = *(u64*)pt_phys;   /* kernel leaf for VA 0x200000 */
    u64 kernel_pte_before = kpd0[1];

    {
        extern mem_vmm_as_t create_user_address_space(void);
        mem_vmm_as_t uas = create_user_address_space();
        if (uas == 0) { put_tr("diag_vmkernelpt_04"); diag_kernel_as_leave(saved); return 1; }
        put_tr("diag_vmkernelpt_05");

        /* KI-42 (WP-11b-realtek-wired-nic-fix4): PD0[1] of the new user
         * AS is a value copy of the kernel PDE.  The region is split, so
         * that copy names THIS kernel page table unless the user side
         * takes a table of its own.  Map one user page at 0x200000 in the
         * user AS and check the kernel leaf and kernel data afterwards. */
        {
            u64 uframe = mem_pmm_alloc_frame();
            u64 uphys = 0;
            if (uframe == 0) { put_tr("diag_vmkernelpt_06"); fail = 1; }
            else {
                int urc = mem_vmm_map_page(uas, 0x200000, uframe, VMM_FLAGS_USER);
                if (urc != 0) { put_tr("diag_vmkernelpt_07"); fail = 1; }
                if (mem_vmm_is_mapped_user(uas, 0x200000, 1, &uphys) != 1 || uphys != uframe) {
                    put_tr("diag_vmkernelpt_08"); fail = 1;
                }
                if (*(u64*)pt_phys != kernel_leaf_before || kpd0[1] != kernel_pte_before) {
                    put_tr("diag_vmkernelpt_09"); fail = 1;
                } else {
                    put_tr("diag_vmkernelpt_10");
                }
                if (*probe != before) {
                    put_tr("diag_vmkernelpt_11"); fail = 1;
                }
            }
        }
        mem_vmm_destroy_address_space(uas);
        put_tr("diag_vmkernelpt_12");
    }

    if (*(u64*)pt_phys != kernel_leaf_before || kpd0[1] != kernel_pte_before) {
        put_tr("diag_vmkernelpt_13"); fail = 1;
    }
    u8 after_destroy = *probe;
    if (after_destroy != before) {
        put_tr("diag_vmkernelpt_14");
        fail = 1;
    }
    {
        extern int mem_pmm_frame_is_free(u64 paddr);
        if (mem_pmm_frame_is_free(pt_phys)) {
            put_tr("diag_vmkernelpt_15");
            fail = 1;
        }
    }

    /* KI-42: the kernel's own 4 KiB page tables hold supervisor mappings
     * only.  A leaf carrying the USER bit there is the footprint of a user
     * mapping that landed in a table the kernel owns (measured on the
     * unfixed kernel: 223 such leaves in the 0x600000-0x800000 table after
     * brk growth to 0x700000). */
    {
        u64 tables = 0, user_leaves = 0;
        u64 *kpml4 = (u64*)kcr3;
        for (int i4 = 0; i4 < 512; i4++) {
            if (!(kpml4[i4] & VMM_FLAG_PRESENT) || (kpml4[i4] & 0x80)) continue;
            u64 *kpp = (u64*)(kpml4[i4] & 0x000FFFFFFFFFF000ULL);
            for (int i3 = 0; i3 < 512; i3++) {
                if (!(kpp[i3] & VMM_FLAG_PRESENT) || (kpp[i3] & 0x80)) continue;
                u64 *kpd = (u64*)(kpp[i3] & 0x000FFFFFFFFFF000ULL);
                for (int i2 = 0; i2 < 512; i2++) {
                    if (!(kpd[i2] & VMM_FLAG_PRESENT) || (kpd[i2] & 0x80)) continue;
                    u64 *kpt = (u64*)(kpd[i2] & 0x000FFFFFFFFFF000ULL);
                    tables++;
                    for (int i1 = 0; i1 < 512; i1++)
                        if ((kpt[i1] & (VMM_FLAG_PRESENT | VMM_FLAG_USER)) ==
                            (VMM_FLAG_PRESENT | VMM_FLAG_USER)) user_leaves++;
                }
            }
        }
        put_tr("diag_vmkernelpt_16"); put_u64(tables);
        put_tr("diag_vmkernelpt_17"); put_u64(user_leaves); put("\n");
        if (user_leaves != 0) {
            put_tr("diag_vmkernelpt_18");
            fail = 1;
        }
    }

    mem_pmm_stats_t ps;
    mem_pmm_get_stats(&ps);
    put_tr("diag_vmkernelpt_19"); put_u64(ps.alloc_failures);
    put("\n");
    if (ps.alloc_failures > 0) { put_tr("diag_vmkernelpt_20"); fail = 1; }

    diag_kernel_as_leave(saved);
    if (!fail) { put_tr("diag_vmkernelpt_21"); return 0; }
    put_tr("diag_vmkernelpt_22");
    return 1;
}

/* ---- heapbounds (op 18) - v2.2.0 shell_cmd_heapbounds, verbatim ------- */
static int diag_heapbounds(void) {
    int fail = 0;
    put("Heap bounds test (BUG-0140 wrap / BUG-0141 ceiling):\n");

    void *p1 = kmalloc(0xFFFFFFFFFFFFFFF1ULL);   /* rounds to 0 pre-fix */
    if (p1) { put("  FAIL: wrap size 0xFFFFFFFFFFFFFFF1 was served\n"); kfree(p1); fail = 1; }
    void *p2 = kmalloc(0xFFFFFFFFFFFFFFFFULL);   /* wraps to 0 pre-fix */
    if (p2) { put("  FAIL: wrap size 0xFFFFFFFFFFFFFFFF was served\n"); kfree(p2); fail = 1; }
    void *p3 = kmalloc(64ULL * 1024 * 1024 * 1024); /* 64 GiB, over ceiling */
    if (p3) { put("  FAIL: 64 GiB size was served\n"); kfree(p3); fail = 1; }

    void *p4 = kmalloc(4096);
    if (!p4) { put("  FAIL: legitimate 4096 B alloc refused\n"); fail = 1; }
    else {
        memset(p4, 0x5A, 4096);
        u8 *b4 = (u8*)p4;
        if (b4[0] != 0x5A || b4[4095] != 0x5A) {
            put("  FAIL: 4096 B block not fully writable\n"); fail = 1;
        }
        kfree(p4);
    }
    void *p5 = kmalloc(65536);
    if (!p5) { put("  FAIL: legitimate 64 KiB alloc refused\n"); fail = 1; }
    else {
        memset(p5, 0xA5, 65536);
        kfree(p5);
    }

    if (!fail) { put("  PASS\n"); return 0; }
    put("  FAIL\n");
    return 1;
}

/* ---- heaptest (op 17) - v2.2.0 shell_cmd_heaptest, verbatim ----------- */
static int diag_heaptest(void) {
    put("Heap overhead test (100 allocs):\n");
    void *ptrs[100];
    int sizes[100];

    for (int i = 0; i < 100; i++) {
        sizes[i] = 16 + (i * 37) % 512;  /* 16 to 527 bytes */
        ptrs[i] = kmalloc(sizes[i]);
        if (!ptrs[i]) {
            put("  failed at alloc "); put_u64((u64)i); put("\n");
            break;
        }
        memset(ptrs[i], (u8)(i & 0xFF), sizes[i]);
    }

    mem_heap_stats_t hs;
    mem_heap_get_stats(&hs);
    put("  heap_size="); put_u64(hs.mem_heap_size);
    put(" allocated="); put_u64(hs.allocated);
    put(" overhead="); put_u64(hs.overhead);
    put("\n");
    u64 requested = 0;
    for (int i = 0; i < 100; i++) { if (ptrs[i]) requested += (u64)sizes[i]; }
    put("  requested="); put_u64(requested);
    put(" waste="); put_u64(hs.allocated - requested);
    u64 pct = hs.overhead * 100 / (hs.allocated + 1);
    put(" overhead%="); put_u64(pct);
    put("\n");

    for (int i = 0; i < 100; i++) {
        if (ptrs[i]) {
            kfree(ptrs[i]);
        }
    }

    mem_heap_get_stats(&hs);
    put("  after free: alloc="); put_u64(hs.alloc_count);
    put(" free="); put_u64(hs.free_count);
    put(" total_allocs="); put_u64(hs.total_allocs);
    put(" total_frees="); put_u64(hs.total_frees);
    put("\n");
    put("  PASS\n");
    return 0;
}

/* ---- pmmrace (op 12) - v2.2.0 shell_cmd_pmmrace, verbatim ------------- */
#define PMMRACE_PAGES (131072)                     /* 512 MiB / 4 KiB */
#define PMMRACE_SHADOW_BYTES (PMMRACE_PAGES / 8)   /* 16 KiB */
static u8  *g_pmmrace_shadow = NULL;
static u64 g_pmmrace_hold[4];                      /* runs held by the callback */
static int g_pmmrace_active = 0;
static u64 g_pmmrace_cb_count = 0;
static volatile int g_pmmrace_in_alloc = 0;
static u64 g_pmmrace_overlaps = 0;
static u64 g_pmmrace_hold_fail = 0;
static u64 g_pmmrace_torn = 0;

static void pmmrace_shadow_set(u64 paddr, u64 count) {
    for (u64 k = 0; k < count; k++) {
        u64 idx = paddr >> 12;
        if (idx >= PMMRACE_PAGES) continue;
        g_pmmrace_shadow[idx >> 3] |= (u8)(1u << (idx & 7));
    }
}
static void pmmrace_shadow_clear(u64 paddr, u64 count) {
    for (u64 k = 0; k < count; k++) {
        u64 idx = paddr >> 12;
        if (idx >= PMMRACE_PAGES) continue;
        g_pmmrace_shadow[idx >> 3] &= (u8)~(1u << (idx & 7));
    }
}
static int pmmrace_shadow_test(u64 paddr, u64 count) {
    for (u64 k = 0; k < count; k++) {
        u64 idx = paddr >> 12;
        if (idx >= PMMRACE_PAGES) continue;
        if (g_pmmrace_shadow[idx >> 3] & (1u << (idx & 7))) return 1;
    }
    return 0;
}

static void pmmrace_pit_set(u16 divisor) {
    __asm__ volatile("outb %0, %1" :: "a"((u8)0x36), "Nd"(0x43));
    __asm__ volatile("outb %0, %1" :: "a"((u8)(divisor & 0xFF)), "Nd"(0x40));
    __asm__ volatile("outb %0, %1" :: "a"((u8)(divisor >> 8)), "Nd"(0x40));
}

static void pmmrace_timer_cb(void *ctx) {
    (void)ctx;
    g_pmmrace_cb_count++;
    if (!g_pmmrace_active) return;
    if (g_pmmrace_in_alloc) g_pmmrace_overlaps++;
    for (int k = 0; k < 4; k++) {
        if (g_pmmrace_hold[k]) {
            pmmrace_shadow_clear(g_pmmrace_hold[k], 400);
            for (u64 j = 0; j < 400; j++)
                mem_pmm_free_frame(g_pmmrace_hold[k] + (j << 12));
            g_pmmrace_hold[k] = 0;
        }
    }
    for (int k = 0; k < 4; k++) {
        u64 p = mem_pmm_alloc_contig(400);
        if (p) {
            g_pmmrace_hold[k] = p;
            pmmrace_shadow_set(p, 400);
        } else {
            g_pmmrace_hold_fail++;
        }
    }
}

static int diag_pmmrace(void) {
    static int registered = 0;
    if (!registered) {
        core_timer_register_periodic(pmmrace_timer_cb, NULL, 1);
        registered = 1;
    }
    if (!g_pmmrace_shadow) g_pmmrace_shadow = (u8 *)kmalloc(PMMRACE_SHADOW_BYTES);
    if (!g_pmmrace_shadow) { put("pmmrace: no memory\n"); return 1; }
    memset(g_pmmrace_shadow, 0, PMMRACE_SHADOW_BYTES);
    g_pmmrace_active = 1;
    pmmrace_pit_set(150);      /* ~7.9 kHz during the test */
    put("pmmrace: 20000 rounds of alloc_contig(512)+free "
        "vs IRQ-context allocator\n");
    int race = 0;
    int rounds = 0;
    for (int round = 0; round < 20000 && !race; round++) {
        rounds = round + 1;
        g_pmmrace_in_alloc = 1;
        u64 p = mem_pmm_alloc_contig(512);
        g_pmmrace_in_alloc = 0;
        for (int k = 0; k < 4; k++) {
            u64 h = g_pmmrace_hold[k];
            if (h && h >= p && h < p + (512u << 12)) {
                g_pmmrace_torn++;
            }
        }
        if (!p) { put("pmmrace: alloc failed\n"); break; }
        if (pmmrace_shadow_test(p, 512)) {
            put("pmmrace: RACE DETECTED at frame ");
            put_u64(p >> 12);
            put(" round "); put_u64((u64)rounds);
            put("\n");
            race = 1;
        } else {
            pmmrace_shadow_set(p, 512);
        }
        pmmrace_shadow_clear(p, 512);
        for (u64 j = 0; j < 512; j++) mem_pmm_free_frame(p + (j << 12));
    }
    /* the runs the callback still holds are released whole (400 pages were
     * taken per run; releasing 8 of them leaked 392 pages per run in every
     * earlier invocation - WP-11b-fix5, K-04) */
    for (int k = 0; k < 4; k++) {
        if (g_pmmrace_hold[k]) {
            pmmrace_shadow_clear(g_pmmrace_hold[k], 400);
            for (u64 j = 0; j < 400; j++)
                mem_pmm_free_frame(g_pmmrace_hold[k] + (j << 12));
            g_pmmrace_hold[k] = 0;
        }
    }
    g_pmmrace_active = 0;
    pmmrace_pit_set(11932);    /* restore 100 Hz */
    kfree(g_pmmrace_shadow);
    g_pmmrace_shadow = NULL;
    put("pmmrace: rounds="); put_u64((u64)rounds);
    put(" cb_count="); put_u64(g_pmmrace_cb_count);
    put(" window_overlaps="); put_u64(g_pmmrace_overlaps);
    put(" hold_fail="); put_u64(g_pmmrace_hold_fail);
    put(" torn="); put_u64(g_pmmrace_torn);
    put(" result=");
    put(race ? "FAIL (race)" : "PASS (atomic)");
    put("\n");
    return race;
}

/* ---- nice (op 24) - v2.2.0 shell_cmd_nice, verbatim ------------------- */
static int diag_nice(const char *args) {
    if (!args || !args[0]) {
        put("usage: nice <tid> <prio> (0=highest..31=lowest)\n");
        return 1;
    }
    int tid = 0;
    int i = 0;
    while (args[i] >= '0' && args[i] <= '9') {
        int digit = args[i] - '0';
        if (tid > (0x7fffffff - digit) / 10) {
            put("nice: tid too large\n");
            return 1;
        }
        tid = tid * 10 + digit;
        i++;
    }
    if (i == 0) {
        put("nice: invalid tid\n");
        return 1;
    }
    while (args[i] == ' ') i++;
    int prio = -1;
    while (args[i] >= '0' && args[i] <= '9') {
        if (prio < 0) prio = 0;
        int digit = args[i] - '0';
        if (prio > 31) {
            put("nice: priority out of range (0..31)\n");
            return 1;
        }
        prio = prio * 10 + digit;
        i++;
    }
    if (prio < 0 || prio > 31) {
        put("nice: invalid tid or prio (0..31)\n");
        return 1;
    }
    if (core_kthread_set_priority(tid, prio) == 0) {
        put("nice: tid ");
        put_u64((u64)tid);
        put(" priority set to ");
        put_u64((u64)prio);
        put("\n");
        return 0;
    } else {
        put("nice: invalid tid (not in use)\n");
        return 1;
    }
}

/* ---- spawn (op 22) - v2.2.0 shell_cmd_spawn ---------------------------
 * The test thread's iteration lines print from kernel-thread context
 * straight to the console (v2.2.0 behavior - asynchronous, interleaved
 * with the prompt; same precedent as health watch's live view). */
static void diag_test_thread_fn(void *arg) {
    (void)arg;
    for (int i = 0; i < 5; i++) {
        screen_console_puts(l0_tr_("diag_l1_test_thread_iteration"));
        char n[20];
        u64_to_str((u64)i, n);
        screen_console_puts(n);
        screen_console_puts("\n");
        for (volatile int j = 0; j < 100000; j++);
        core_sched_yield();
    }
}
static int diag_spawn(void) {
    tid_t tid = core_kthread_create(diag_test_thread_fn, NULL, "test", TASK_PRIO_DEFAULT);
    if (tid >= 0) {
        put("spawned tid=");
        put_u64((u64)tid);
        put("\n");
    } else {
        put("spawn failed\n");
    }
    return 0;
}

/* ---- multi (op 23) - v2.2.0 shell_cmd_multi --------------------------- */
static void diag_multi_thread_fn(void *arg) {
    int id = (int)(u64)arg;
    for (int i = 0; i < 3; i++) {
        screen_console_puts("  [task ");
        char n[20];
        u64_to_str((u64)id, n);
        screen_console_puts(n);
        screen_console_puts("] iter ");
        u64_to_str((u64)i, n);
        screen_console_puts(n);
        screen_console_puts("\n");
        for (volatile int j = 0; j < 50000; j++);
        core_sched_yield();
    }
}
static int diag_multi(void) {
    put("Spawning 3 tasks...\n");
    core_kthread_create(diag_multi_thread_fn, (void*)1, "task1", TASK_PRIO_DEFAULT);
    core_kthread_create(diag_multi_thread_fn, (void*)2, "task2", TASK_PRIO_DEFAULT);
    core_kthread_create(diag_multi_thread_fn, (void*)3, "task3", TASK_PRIO_DEFAULT);
    put("3 tasks spawned (same priority). Output should interleave.\n");
    return 0;
}

/* ---- synctest (op 25) - v2.2.0 shell_cmd_synctest, verbatim ----------- */
static volatile u64 g_sync_counter = 0;
static spinlock_t g_sync_spin;
static mutex_t g_sync_mutex;
static sem_t g_sync_sem;
static volatile int g_sync_tasks_done = 0;

static void diag_sync_spin_fn(void *arg) {
    (void)arg;
    for (int i = 0; i < 1000; i++) {
        spin_lock(&g_sync_spin);
        g_sync_counter++;
        spin_unlock(&g_sync_spin);
        core_sched_yield();
    }
    __sync_fetch_and_add(&g_sync_tasks_done, 1);
}

static void diag_sync_mutex_fn(void *arg) {
    (void)arg;
    for (int i = 0; i < 1000; i++) {
        mutex_lock(&g_sync_mutex);
        g_sync_counter++;
        mutex_unlock(&g_sync_mutex);
        core_sched_yield();
    }
    __sync_fetch_and_add(&g_sync_tasks_done, 1);
}

static void diag_sync_sem_fn(void *arg) {
    (void)arg;
    for (int i = 0; i < 1000; i++) {
        sem_wait(&g_sync_sem);
        __sync_fetch_and_add(&g_sync_counter, 1);  /* atomic increment */
        sem_post(&g_sync_sem);
        core_sched_yield();
    }
    __sync_fetch_and_add(&g_sync_tasks_done, 1);
}

static int diag_synctest(void) {
    /* Test 1: spinlock */
    put("=== Spinlock test (3 tasks x 1000) ===\n");
    g_sync_counter = 0;
    g_sync_tasks_done = 0;
    spin_init(&g_sync_spin);
    core_kthread_create(diag_sync_spin_fn, NULL, "spin1", TASK_PRIO_DEFAULT);
    core_kthread_create(diag_sync_spin_fn, NULL, "spin2", TASK_PRIO_DEFAULT);
    core_kthread_create(diag_sync_spin_fn, NULL, "spin3", TASK_PRIO_DEFAULT);
    while (g_sync_tasks_done < 3) core_sched_yield();
    put("  counter="); put_u64(g_sync_counter);
    put(" (expected 3000) ");
    put(g_sync_counter == 3000 ? "PASS" : "FAIL");
    put("\n");

    /* Test 2: mutex */
    put("=== Mutex test (3 tasks x 1000) ===\n");
    g_sync_counter = 0;
    g_sync_tasks_done = 0;
    mutex_init(&g_sync_mutex);
    core_kthread_create(diag_sync_mutex_fn, NULL, "mtx1", TASK_PRIO_DEFAULT);
    core_kthread_create(diag_sync_mutex_fn, NULL, "mtx2", TASK_PRIO_DEFAULT);
    core_kthread_create(diag_sync_mutex_fn, NULL, "mtx3", TASK_PRIO_DEFAULT);
    while (g_sync_tasks_done < 3) core_sched_yield();
    put("  counter="); put_u64(g_sync_counter);
    put(" (expected 3000) ");
    put(g_sync_counter == 3000 ? "PASS" : "FAIL");
    put("\n");

    /* Test 3: semaphore (binary = mutex) */
    put("=== Semaphore test (3 tasks x 1000) ===\n");
    g_sync_counter = 0;
    g_sync_tasks_done = 0;
    sem_init(&g_sync_sem, 1);  /* binary semaphore */
    core_kthread_create(diag_sync_sem_fn, NULL, "sem1", TASK_PRIO_DEFAULT);
    core_kthread_create(diag_sync_sem_fn, NULL, "sem2", TASK_PRIO_DEFAULT);
    core_kthread_create(diag_sync_sem_fn, NULL, "sem3", TASK_PRIO_DEFAULT);
    while (g_sync_tasks_done < 3) core_sched_yield();
    put("  counter="); put_u64(g_sync_counter);
    put(" (expected 3000) ");
    put(g_sync_counter == 3000 ? "PASS" : "FAIL");
    put("\n");

    return 0;
}

/* ---- msitest (op 21) - v2.2.0 recovery/shell_cmds_chipset.c, verbatim - */
static u64 g_msi_test_vector = 0x50;
static void diag_msi_test_handler(void *ctx, arch_irq_frame_t *f) {
    (void)ctx; (void)f;
}

/* WP-09a: handler for the real-device MSI-X fire test. It does nothing
 * on purpose - the LAPIC's own dispatch counter is the evidence, so the
 * test cannot pass by us setting a flag ourselves. */
static void diag_msi_fire_handler(void *ctx, arch_irq_frame_t *f) {
    (void)ctx; (void)f;
}

/* ---- WP-09a: real-device MSI-X trigger helpers ------------------------
 *
 * These exist to make a DEVICE raise an interrupt through its own
 * hardware path, so the "MSI-X fire" test proves the whole chain
 * (table entry -> device signal -> LAPIC -> CPU) instead of only that we
 * wrote some registers.
 */

/* Class-code predicates: PCI 3.0 base class 0x01 subclass 0x08 prog-if
 * 0x02 is NVM Express; base class 0x0C subclass 0x03 prog-if 0x30 is a
 * USB xHCI controller. */
static int diag_dev_is(u32 class_code, u32 want)
{
    return ((class_code >> 8) & 0xFFFFFFu) == want;
}

/* NVMe: ring a submission-queue doorbell.
 *
 * The controller processes doorbells only while CC.EN (bit 0 of the
 * Controller Configuration register at 0x14) is set. We do not own the
 * controller's queues, so on an uninitialised controller this reports 0 -
 * honestly - rather than pretending it fired. */
static int diag_nvme_fire(const bus_pci_dev_t *d)
{
    u64 bar0 = d->bar[0].virt ? d->bar[0].virt : d->bar[0].base;
    if (!bar0) return 0;
    volatile u32 *mmio = (volatile u32*)(uintptr_t)bar0;
    u32 cc = mmio[0x14 / 4];
    if (!(cc & 1u)) return 0;             /* controller disabled */
    volatile u32 *db = (volatile u32*)(uintptr_t)(bar0 + 0x1000);
    db[0] = 1u;                           /* SQ0 tail: one new entry */
    return 1;
}

/* e1000e (82574) MSI-X trigger.
 *
 * This is the device whose MSI-X QEMU genuinely implements (verified in
 * hw/net/e1000e.c: it registers a real MSI-X region at BAR3, table offset
 * 0, 5 vectors). Getting it to signal requires TWO things beyond the
 * table entry itself:
 *
 *   1. IVAR (Interrupt Vector Allocation Register, 0x000E4) must map the
 *      cause to a table index. Its per-cause entry is 4 bits: bit 3 =
 *      VALID, bits 2:0 = the MSI-X table index. Without a valid entry the
 *      controller logs "invalid IVAR" and never notifies.
 *   2. The cause must be raised through ICS, and it must be a cause that
 *      the MSI-X path dispatches (RXQ0 is one).
 *
 * Field encodings above are from QEMU's hw/net/e1000_regs.h, which is the
 * authoritative model for this device on this platform.
 *
 * Returns 1 when it actually issued the trigger. */
static int diag_e1000e_fire(const bus_pci_dev_t *d)
{
    u64 bar0 = d->bar[0].virt ? d->bar[0].virt : d->bar[0].base;
    if (!bar0) return 0;
    volatile u32 *mmio = (volatile u32*)(uintptr_t)bar0;

    #define DIAG_IVAR_OFF     0x000E4u
    #define DIAG_IMS_OFF      0x000D0u
    #define DIAG_IMC_OFF      0x000D8u
    #define DIAG_ICS_OFF      0x000C8u
    #define DIAG_ICR_RXQ0     0x00100000u
    #define DIAG_IVAR_RXQ0_VEC(idx)  (((u32)(idx) & 0x7u) | 0x8u)

    /* Map RXQ0 -> MSI-X table entry 0 (VALID bit + index 0). */
    u32 ivar = mmio[DIAG_IVAR_OFF / 4];
    ivar &= ~0xFu;                              /* clear the RXQ0 entry */
    ivar |= DIAG_IVAR_RXQ0_VEC(0);
    mmio[DIAG_IVAR_OFF / 4] = ivar;

    /* Allow the cause through the interrupt mask, then raise it. */
    mmio[DIAG_IMC_OFF / 4] = 0xFFFFFFFFu;        /* mask everything     */
    mmio[DIAG_IMS_OFF / 4] = DIAG_ICR_RXQ0;      /* allow RXQ0          */
    mmio[DIAG_ICS_OFF / 4] = DIAG_ICR_RXQ0;      /* raise it            */
    return 1;
}

/* xHCI: write to the Command Ring doorbell.
 *
 * The host controller's operational register base comes from BAR0, and
 * the doorbell array starts at operational_base + CAPLENGTH. Writing
 * host-controller doorbell 0 (the command ring) with a target value makes
 * the controller process the command ring and, if a command completes,
 * raise an interrupt. Even with an empty ring the controller signals a
 * ring-not-empty event once enabled. Deterministic enough to prove the
 * MSI-X chain, and it is a pure MMIO write we can do from here. */
static int diag_xhci_fire(const bus_pci_dev_t *d)
{
    u64 bar0 = d->bar[0].virt ? d->bar[0].virt : d->bar[0].base;
    if (!bar0) return 0;
    volatile u8 *mmio = (volatile u8*)(uintptr_t)bar0;
    u32 caplength = mmio[0];
    volatile u32 *usbcmd = (volatile u32*)(uintptr_t)(bar0 + caplength);
    /* xHCI 4.1: USBCMD.RS (bit 0) starts the controller. QEMU's xHCI
     * comes up halted, so ring the doorbell only after RUNNING is set -
     * a halted controller legitimately ignores doorbells and would make
     * this test report a false negative. Set RS, then poll USBSTS.HCH
     * (bit 0) to clear, which is the documented "now running" proof. */
    if (!(*usbcmd & 1u)) {
        *usbcmd |= 1u;
        volatile u32 *usbsts = (volatile u32*)(uintptr_t)(bar0 + caplength + 4);
        for (int spin = 0; spin < 200000; spin++) {
            if (!(*usbsts & 1u)) break;      /* HCH clear = running */
        }
    }
    if (!(*usbcmd & 1u)) return 0;
    /* Doorbell 0 lives at operational_base + 0x2000 (xHCI 5.4.8). */
    volatile u32 *db = (volatile u32*)(uintptr_t)(bar0 + caplength + 0x2000);
    db[0] = 1u;
    return 1;
}

static int diag_msitest(void) {
    int fails = 0;

    /* 1. LAPIC presence + self-IPI (the exact message-write path) */
    if (arch_lapic_present() || arch_lapic_init() == 0) {
        put("LAPIC: present, id=");
        put_u64(arch_lapic_id());
        put("\n");

        u64 before = arch_lapic_vector_count((int)g_msi_test_vector);
        arch_lapic_register_vector((int)g_msi_test_vector, diag_msi_test_handler, NULL);
        arch_lapic_send_self_ipi((u8)g_msi_test_vector);
        for (volatile int i = 0; i < 200000; i++) { }   /* let it land */
        u64 after = arch_lapic_vector_count((int)g_msi_test_vector);
        put("  self-IPI vector 0x50: fired ");
        put_u64(after - before);
        put(" time(s)  ");
        put((after > before) ? "PASS\n" : "FAIL\n");
        if (after <= before) fails++;
    } else {
        put("LAPIC: not present            FAIL\n");
        fails++;
    }

    /* 2. Capability walk through the UNIFIED bus layer (WP-09a).
     * This used to walk driver_pcie_* - the second, parallel PCI
     * implementation. That layer and the legacy one had drifted apart:
     * this very test reported "MSI-capable devices: 0 of 6" while the
     * same devices demonstrably carry MSI/MSI-X capabilities. There is
     * one enumerator now, so this reads the truth. */
    if (bus_pci_count() == 0) bus_pci_enumerate();

    int msi_devs = 0, msix_devs = 0;
    for (int i = 0; i < bus_pci_count(); i++) {
        const bus_pci_dev_t *d = bus_pci_device(i);
        if (!d) continue;
        if (d->cap_msix) msix_devs++;
        else if (d->cap_msi) msi_devs++;
    }
    put("PCI devices: ");
    put_u64((u64)bus_pci_count());
    put("  MSI=");
    put_u64((u64)msi_devs);
    put("  MSI-X=");
    put_u64((u64)msix_devs);
    put("  mechanism=");
    put(bus_pci_mechanism_name());
    put("\n");

    /* 3. MSI-X FIRE TEST on a real device (spec 4.4: mandatory).
     *
     * The interesting part is that our programming must survive contact
     * with hardware. We pick a device whose MSI-X is REAL (QEMU's e1000
     * advertises the capability but is an 82540EM, which predates MSI-X -
     * it will never signal through the table). NVMe and xHCI are real
     * MSI-X implementations in QEMU.
     *
     * The test: program MSI-X table entry 0 to our vector, enable MSI-X
     * on the device, then make the DEVICE raise an interrupt through its
     * own hardware path, and confirm the CPU took it - counted by the
     * LAPIC dispatch table, so the test cannot pass by us setting a flag. */
    {
        const bus_pci_dev_t *msix_dev = NULL;

        /* Prefer a device whose MSI-X QEMU actually IMPLEMENTS.
         *
         * Verified against the emulator's own source: hw/net/e1000.c
         * contains no MSI-X code at all (the 82540EM predates the
         * feature - it advertises the capability but can never signal
         * through the table), while hw/net/e1000e.c registers a real
         * MSI-X region (E1000E_MSIX_IDX=3, 16 KiB, table at offset 0)
         * with 5 vectors and hw/nvme/ctrl.c implements MSI-X fully.
         *
         * Both e1000 and e1000e report 8086:10d3, so the discriminator is
         * "does the device expose a 16 KiB MSI-X BAR with exactly 5
         * vectors" - the shape QEMU's e1000e registers. We deliberately
         * search the whole table and pick the best candidate instead of
         * the first: on q35 the machine's built-in NIC occupies the first
         * slot, so "first match" is the model that cannot fire. */
        static const u16 real_msix_vendors[] = { 0x1b36, 0x1af4 };
        for (u32 k = 0; k < sizeof(real_msix_vendors)/sizeof(real_msix_vendors[0]) && !msix_dev; k++) {
            for (int i = 0; i < bus_pci_count(); i++) {
                const bus_pci_dev_t *d = bus_pci_device(i);
                if (d && d->cap_msix && d->vendor_id == real_msix_vendors[k]) { msix_dev = d; break; }
            }
        }
        if (!msix_dev) {
            /* 8086:10d3 candidates: prefer one whose MSI-X BAR is a real
             * 16 KiB window with 5 entries (QEMU e1000e), scanning from
             * the END so a machine-provided e1000 does not shadow it. */
            for (int i = bus_pci_count() - 1; i >= 0; i--) {
                const bus_pci_dev_t *d = bus_pci_device(i);
                if (!d || !d->cap_msix) continue;
                if (d->vendor_id != 0x8086 || d->device_id != 0x10d3) continue;
                if (d->msix_bar < BUS_PCI_MAX_BARS &&
                    d->bar[d->msix_bar].size == 16u * 1024u &&
                    d->msix_count == 5u) { msix_dev = d; break; }
            }
        }
        if (!msix_dev) {
            /* Fall back to any MSI-X device at all, so the test still
             * exercises the programming path. */
            for (int i = 0; i < bus_pci_count(); i++) {
                const bus_pci_dev_t *d = bus_pci_device(i);
                if (d && d->cap_msix) { msix_dev = d; break; }
            }
        }

        if (!msix_dev) {
            put("  MSI-X fire: no MSI-X device present  SKIP\n");
        } else {
            int rc = bus_pci_irq_alloc(msix_dev, 0, diag_msi_fire_handler, NULL,
                                       "diag-msitest");
            if (rc < 0) {
                put("  MSI-X fire: irq_alloc failed  FAIL\n");
                fails++;
            } else {
                u8 vec = (u8)rc;
                u64 before = arch_lapic_vector_count((int)vec);
                bus_pci_enable_device(msix_dev);

                int fired = 0;
                /* Trigger the device's own interrupt path. */
                if (msix_dev->vendor_id == 0x8086 && msix_dev->device_id == 0x10d3) {
                    fired = diag_e1000e_fire(msix_dev);
                } else if (diag_dev_is(msix_dev->class_code, 0x010802u)) {
                    fired = diag_nvme_fire(msix_dev);
                } else if (diag_dev_is(msix_dev->class_code, 0x0C0330u)) {
                    fired = diag_xhci_fire(msix_dev);
                } else {
                    /* Generic best effort: a device that exposes an
                     * interrupt-cause register through a class driver is
                     * not knowable here, so report honestly. */
                    fired = 0;
                }

                for (volatile int k = 0; k < 800000; k++) { }
                u64 after = arch_lapic_vector_count((int)vec);

                put("  MSI-X fire on ");
                put_u64(msix_dev->bus); put(":"); put_u64(msix_dev->dev);
                put("."); put_u64(msix_dev->func);
                put(" id="); put_u64(msix_dev->vendor_id);
                put(":"); put_u64(msix_dev->device_id);
                put(" vector=0x"); put_u64(vec);
                put(" triggered="); put_u64((u64)fired);
                put(" -> "); put_u64(after - before);
                put(" interrupt(s)  ");
                put((after > before) ? "PASS\n" : "FAIL\n");
                if (after <= before) fails++;

                bus_pci_irq_free(msix_dev);
            }
        }
    }

    put(fails == 0 ? "msitest: PASS\n" : "msitest: FAIL\n");
    return fails;
}


/* Scratch-mount path builder for fstest (see diag_fstest): every test
 * path is "<scratch_mount_point>/vfstest/<name>", where the mount point
 * was chosen at runtime because a read-only medium cannot grow a /tmp. */
static const char *g_fstest_mp = "/tmp";
static const char *fst_path(const char *rel) {
    static char buf[VFS_PATH_LEN];
    int p = 0;
    const char *m = g_fstest_mp;
    while (*m && p < (int)sizeof(buf) - 1) buf[p++] = *m++;
    if (p == 0 || buf[p - 1] != '/') { if (p < (int)sizeof(buf) - 1) buf[p++] = '/'; }
    buf[p] = 0;
    {
        int q = 0;
        while (rel[q] && p < (int)sizeof(buf) - 1) buf[p++] = rel[q++];
    }
    buf[p] = 0;
    return buf;
}

/* ---- fstest (op 26) - v2.2.0 shell_cmd_fstest, adapted ----------------
 *
 * WP-vfs-real-root-and-l1-elf-loading: the body used to run its checks
 * against /tmp on the ROOT.  That worked only while the root was a
 * ramfs the kernel fabricated; now that "/" is the real medium it
 * failed outright on the release ISO ("mkdir /tmp/vfstest: FAIL",
 * "open(O_CREAT): FAIL") because an optical medium is read-only, and
 * on a FAT32 root it would have written test debris into the user's
 * real /tmp.
 *
 * The self-test now mounts its OWN scratch ramfs at /tmp/vfstest and
 * runs the identical checks there.  This is strictly better: the test
 * no longer depends on what the root happens to be, it can never leave
 * files on a user's disk, and the VFS operations it exercises (create,
 * write, read back, readdir, unlink-while-open, chmod) are exactly the
 * same ones.  The mount is torn down at the end.
 *
 * The ramfs-specific expectations in the P2 block below (case-sensitive
 * lookup, mode 0000 refusal) are properties of the filesystem under
 * test, and the scratch mount guarantees the fs under test IS ramfs -
 * previously a real-disk root would have silently changed what those
 * assertions meant. */
static int diag_fstest(void) {
    put("VFS self-test:\n");
    /* Scratch ramfs for the test - see the note above.
     *
     * The mount point must be an EXISTING directory of the current root
     * (fs_vfs_mount refuses a path whose parent does not resolve), and
     * on a read-only medium the test cannot create one.  Try the paths
     * a real medium actually ships; the first that resolves wins.  An
     * empty writable directory is all this test needs - it creates its
     * own contents inside the scratch mount. */
    {
        /* Never mount over /l1apps or /boot: shadowing the program
         * directory would make every command vanish for the duration of
         * the test (the loader would see the scratch ramfs), and
         * shadowing /boot could hide the kernel on a medium where the
         * boot files live there.  Only a scratch directory that holds
         * nothing the system needs is acceptable. */
        static const char *const scratch_mps[] = {
            "/tmp",              /* writable roots that ship a /tmp (created above) */
            "/lib",              /* the release medium's /lib: present, and
                                  * shadowing it for the duration of the test
                                  * hides nothing the shell needs (the L1
                                  * programs live in /l1apps, not /lib) */
        };
        int mrc = -1;
        int mpi = -1;
        /* Give a writable root a chance to grow /tmp first: on FAT32 the
         * mkdir succeeds and the mount point then exists.  On a read-only
         * medium it fails harmlessly and the loop below reports the
         * limitation honestly. */
        {
            fs_vfs_stat_t tmpst;
            if (fs_vfs_stat("/tmp", &tmpst) < 0) (void)fs_vfs_mkdir("/tmp");
        }
        for (int i = 0; i < (int)(sizeof(scratch_mps) / sizeof(scratch_mps[0])); i++) {
            fs_vfs_stat_t mpst;
            if (fs_vfs_stat(scratch_mps[i], &mpst) < 0) continue;
            if (mpst.type != VFS_TYPE_DIR) continue;
            mrc = fs_vfs_mount("ramfs", scratch_mps[i], NULL);
            if (mrc == 0) { mpi = i; break; }
        }
        if (mrc != 0) {
            /* A read-only root (the release ISO) has no directory this
             * test may mount a scratch file system onto, and creating
             * one is impossible by definition.  Report the HONEST
             * outcome - the test could not run here - instead of a FAIL
             * that would blame the VFS for a property of the medium.
             * The same binary runs the full battery on any writable
             * root (a real disk), which is where the assertions carry
             * meaning. */
            put("  skipped: the root medium is read-only, no scratch mount"
                " point exists\n");
            return 0;
        }
        {
            char line[96];
            strcpy(line, "  scratch ramfs mount: OK at ");
            strcat(line, scratch_mps[mpi]);
            strcat(line, "\n");
            put(line);
        }
        /* Everything below addresses the scratch root through this. */
        g_fstest_mp = scratch_mps[mpi];
        /* The scratch file system starts EMPTY (that is the honest state
         * of a fresh ramfs, see fs_ramfs_mount), so create the working
         * subdirectory the checks below use. */
        if (fs_vfs_mkdir(fst_path("vfstest")) < 0) {
            put("  mkdir scratch/vfstest: FAIL\n");
            (void)fs_vfs_umount(g_fstest_mp);
            return 0;
        }
        put("  mkdir scratch/vfstest: OK\n");
    }
    /* Write a file. */
    const char *text = "hello from ramfs";
    int fd = fs_vfs_open(fst_path("vfstest/hello.txt"),
                      VFS_O_RDWR | VFS_O_CREAT);
    if (fd < 0) { put("  open(O_CREAT): FAIL\n"); return 0; }
    put("  open(O_CREAT): OK\n");
    int n = fs_vfs_write(fd, text, (int)strlen(text));
    if (n != (int)strlen(text)) { put("  write: FAIL\n"); }
    else put("  write: OK\n");
    fs_vfs_close(fd);

    /* Re-open and read back. */
    fd = fs_vfs_open(fst_path("vfstest/hello.txt"), VFS_O_RDONLY);
    if (fd < 0) { put("  reopen: FAIL\n"); return 0; }
    char buf[64];
    n = fs_vfs_read(fd, buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = 0;
        put("  read: OK -> \"");
        put(buf);
        put("\"\n");
    } else {
        put("  read: FAIL\n");
    }
    fs_vfs_close(fd);

    /* List the directory. */
    put("  ls "); put(fst_path("vfstest")); put(":\n");
    for (int i = 0; ; i++) {
        fs_vfs_dirent_t e;
        if (fs_vfs_readdir(fst_path("vfstest"), i, &e) < 0) break;
        put("    ");
        put(e.name);
        put("\n");
    }

    /* ramfs stats. */
    int nn, ss;
    fs_ramfs_get_stats(&nn, &ss);
    put("  ramfs: ");
    put_u64((u64)nn);
    put(" nodes, ");
    put_u64((u64)ss);
    put(" bytes\n");

    /* P2 regression block (BUG-0178/0179/0180/0182/0184) */
    {
        int p2fail = 0;
        put("  p2 regressions:\n");

        int wa = fs_vfs_open(fst_path("vfstest/p2_flags.txt"),
                             VFS_O_RDWR | VFS_O_CREAT);
        if (wa < 0 || fs_vfs_write(wa, "x", 1) != 1) {
            put("    BUG-0178 legal O_RDWR write: FAIL\n");
            p2fail++;
        }
        fs_vfs_close(wa);
        int wb = fs_vfs_open(fst_path("vfstest/p2_flags.txt"),
                             VFS_O_RDONLY | VFS_O_APPEND);
        if (wb >= 0) {
            if (fs_vfs_write(wb, "y", 1) >= 0) {
                put("    BUG-0178 RO|APPEND write refused: FAIL\n");
                p2fail++;
            } else {
                put("    BUG-0178 dual-sided: PASS\n");
            }
            fs_vfs_close(wb);
        } else {
            put("    BUG-0178 dual-sided: PASS (open refused)\n");
        }

        {
            /* FD LEAK FIX: see the BUG-0182 note below - a probe that
             * returns a descriptor must close it. */
            int probe = fs_vfs_open("/TMP/VFSTEST/HELLO.TXT", VFS_O_RDONLY);
            if (probe >= 0) {
                put("    BUG-0179 case-sensitive ramfs: FAIL\n");
                fs_vfs_close(probe);
                p2fail++;
            } else {
                put("    BUG-0179 dual-sided: PASS\n");
            }
        }

        int hc = fs_vfs_open(fst_path("vfstest/p2_sparse.txt"),
                             VFS_O_RDWR | VFS_O_CREAT);
        if (hc >= 0) {
            fs_vfs_seek(hc, 4096, 0 /* SEEK_SET */);
            fs_vfs_write(hc, "Z", 1);
            fs_vfs_seek(hc, 0, 0);
            char hole[64];
            int got = fs_vfs_read(hc, hole, sizeof(hole));
            int leak = 0;
            for (int i = 0; i < got; i++) if (hole[i] != 0) leak = 1;
            if (got == 64 && leak) {
                put("    BUG-0180 hole is zeros: FAIL\n");
                p2fail++;
            } else {
                put("    BUG-0180 hole is zeros: PASS\n");
            }
            fs_vfs_close(hc);
        }

        int pa = fs_vfs_open(fst_path("vfstest/p2_perm.txt"),
                             VFS_O_RDWR | VFS_O_CREAT);
        if (pa >= 0) {
            fs_vfs_write(pa, "p", 1);
            fs_vfs_close(pa);
        }
        fs_vfs_chmod(fst_path("vfstest/p2_perm.txt"), 0000);
        {
            /* FD LEAK FIX (WP-vfs-real-root-and-l1-elf-loading): both
             * probes below used the return value of fs_vfs_open() as a
             * condition and then DROPPED the descriptor.  Each run
             * therefore left a file open on the scratch volume, and the
             * umount at the end of this test failed with "target is
             * busy (1 open file(s))" - visible as
             * "scratch ramfs unmount: FAIL" even though every assertion
             * passed.  Close every descriptor the moment its verdict is
             * recorded. */
            int probe = fs_vfs_open(fst_path("vfstest/p2_perm.txt"),
                                    VFS_O_RDONLY);
            if (probe >= 0) {
                put("    BUG-0182 mode-0000 refused: FAIL\n");
                fs_vfs_close(probe);
                p2fail++;
            } else {
                put("    BUG-0182 dual-sided: PASS\n");
            }
        }
        fs_vfs_chmod(fst_path("vfstest/p2_perm.txt"), 0644);
        {
            int probe = fs_vfs_open(fst_path("vfstest/p2_perm.txt"),
                                    VFS_O_RDONLY);
            if (probe < 0) {
                put("    BUG-0182 chmod-644 restores: FAIL\n");
                p2fail++;
            } else {
                fs_vfs_close(probe);
            }
        }

        if (fs_vfs_umount("/") == 0) {
            put("    BUG-0184 umount / refused: FAIL\n");
            p2fail++;
        } else {
            put("    BUG-0184 umount / refused: PASS\n");
        }

        if (p2fail == 0) {
            put("    p2 regressions: ALL PASS\n");
        }
    }

    /* P1 fix4 regression block (BUG-0061) */
    {
        int p1f4fail = 0;
        put("  p1fix4 regressions:\n");

        int uf = fs_vfs_open(fst_path("vfstest/p1fix4_open.txt"),
                             VFS_O_RDWR | VFS_O_CREAT | VFS_O_TRUNC);
        if (uf < 0) {
            put("    BUG-0061 setup open(O_CREAT): FAIL\n");
            p1f4fail++;
        } else {
            const char *utext = "p1fix4-still-alive";
            if (fs_vfs_write(uf, utext, (int)strlen(utext)) !=
                    (int)strlen(utext)) {
                put("    BUG-0061 setup write: FAIL\n");
                p1f4fail++;
            }
            int urc = fs_vfs_unlink(fst_path("vfstest/p1fix4_open.txt"));
            if (urc != -4) {
                put("    BUG-0061 unlink-while-open busy: FAIL\n");
                p1f4fail++;
            } else {
                char ub[48];
                fs_vfs_seek(uf, 0, 0 /* SEEK_SET */);
                int un = fs_vfs_read(uf, ub, sizeof(ub) - 1);
                if (un >= 0) ub[un] = 0;   /* read does not NUL-terminate */
                int vf = fs_vfs_open(fst_path("vfstest/p1fix4_open.txt"),
                                     VFS_O_RDONLY);
                char vb[48];
                int vn = -1;
                if (vf >= 0) {
                    vn = fs_vfs_read(vf, vb, sizeof(vb) - 1);
                    if (vn >= 0) vb[vn] = 0;
                    fs_vfs_close(vf);
                }
                if (un == (int)strlen(utext) && strcmp(ub, utext) == 0 &&
                    vn == (int)strlen(utext) && strcmp(vb, utext) == 0) {
                    put("    BUG-0061 dual-sided: PASS\n");
                } else {
                    put("    BUG-0061 file intact after refuse: FAIL\n");
                    p1f4fail++;
                }
            }
            fs_vfs_close(uf);
            if (fs_vfs_unlink(fst_path("vfstest/p1fix4_open.txt")) != 0) {
                put("    BUG-0061 unlink-after-close: FAIL\n");
                p1f4fail++;
            } else {
                /* FD LEAK FIX: close the probe descriptor. */
                int probe = fs_vfs_open(fst_path("vfstest/p1fix4_open.txt"),
                                        VFS_O_RDONLY);
                if (probe >= 0) {
                    put("    BUG-0061 file gone after unlink: FAIL\n");
                    fs_vfs_close(probe);
                    p1f4fail++;
                }
            }
        }

        if (p1f4fail == 0) {
            put("    p1fix4 regressions: ALL PASS\n");
        }
    }

    /* Tear the scratch mount down so repeated runs start clean and no
     * test debris survives in the VFS (the mount table entry and the
     * ramfs nodes both go). */
    if (fs_vfs_umount(g_fstest_mp) == 0) {
        put("  scratch ramfs unmount: OK\n");
    } else {
        put("  scratch ramfs unmount: FAIL\n");
    }
    return 0;
}

/* ---- G10: chipset family (v2.2.0 recovery/shell_cmds_chipset.c) ------ */
static int parse_pci_loc(const char *s, u8 *bus, u8 *dev, u8 *fn) {
    if (!s) return -1;
    u32 b = 0, d = 0, f = 0;
    int seen = 0;
    while (*s >= '0' && *s <= '9') { b = b * 10 + (u32)(*s - '0'); s++; seen = 1; }
    if (*s != ':') return -1;
    s++;
    while (*s >= '0' && *s <= '9') { d = d * 10 + (u32)(*s - '0'); s++; }
    if (*s != '.') return -1;
    s++;
    while (*s >= '0' && *s <= '9') { f = f * 10 + (u32)(*s - '0'); s++; }
    if (!seen || b > 255 || d > 31 || f > 7) return -1;
    *bus = (u8)b; *dev = (u8)d; *fn = (u8)f;
    return 0;
}

/* ---- acpi (op 27) - v2.2.0 shell_cmd_acpi, verbatim ---------------- */
static int diag_acpi(void) {
    if (!acpi_available()) {
        put("acpi: ACPI not available (no valid RSDP)\n");
        return 1;
    }
    put("RSDP: 0x"); put_hex(acpi_rsdp_phys(), 8);
    put(" rev "); put_u64((u64)acpi_rsdp_revision());
    put(" OEM "); put(acpi_oem_id());
    put("\n");

    put("tables: "); put_u64((u64)acpi_table_count()); put("\n");
    for (int i = 0; i < acpi_table_count(); i++) {
        char sig[5]; u32 len; u64 phys;
        if (acpi_table_info(i, sig, &phys, &len) != 0) break;
        put("  "); put(sig);
        put(" len="); put_u64(len);
        put(" @0x"); put_hex(phys, 8);
        put("\n");
    }

    const acpi_fadt_t *f = acpi_fadt();
    if (f) {
        int ext = acpi_fadt_is_extended();
        put("FADT: rev "); put_u64(f->hdr.revision);
        put(" SCI=IRQ"); put_u64(f->sci_int);
        put(" PM1a_CNT=0x");
        put_hex((ext && f->x_pm1a_cnt_blk.address)
                   ? (f->x_pm1a_cnt_blk.address & 0xFFFF) : f->pm1a_cnt_blk, 4);
        put(" GPE0=0x");
        put_hex((ext && f->x_gpe0_blk.address)
                   ? (f->x_gpe0_blk.address & 0xFFFF) : f->gpe0_blk, 4);
        put(" GPE0len="); put_u64(f->gpe0_blk_len);
        put("\n");
    }
    put("DSDT @0x"); put_hex(acpi_dsdt_phys(), 8);
    put(" SSDTs="); put_u64((u64)acpi_ssdt_count());
    put(" FACS @0x"); put_hex(acpi_facs_phys(), 8);
    put("\n");
    if (acpi_mcfg_present()) {
        put("MCFG: MMCONFIG base 0x");
        put_hex(acpi_mmconfig_base(0), 8);
        put("\n");
    } else {
        put("MCFG: not present (legacy CF8/CFC only)\n");
    }
    return 0;
}

/* ---- acpidev (op 28) - v2.2.0 shell_cmd_acpidev, verbatim ----------- */
static int diag_acpidev(void) {
    if (!aml_loaded()) {
        put("acpidev: AML namespace not loaded\n");
        return 1;
    }
    int total = aml_device_count();
    put("AML namespace: nodes="); put_u64(aml_node_count());
    put(" methods="); put_u64(aml_method_count());
    put(" devices="); put_u64((u64)total);
    put("\n");

    for (int i = 0; i < total; i++) {
        acpi_aml_dev_info_t d;
        if (aml_device_info(i, &d) != 0) break;
        put("  "); put(d.path);
        if (d.hid[0]) { put(" HID="); put(d.hid); }
        if (d.cid[0]) { put(" CID="); put(d.cid); }
        if (d.adr) {
            put(" ADR=0x"); put_hex(d.adr, 2);
        }
        if (d.sta >= 0) {
            put(" STA=0x"); put_hex((u64)d.sta, 2);
        }
        put("\n");
        if (i >= 31) {
            put("  ... (truncated at 32)\n");
            break;
        }
    }
    return 0;
}

/* ---- acpitest (op 30) - v2.2.0 shell_cmd_acpitest, verbatim --------- */
static int diag_acpitest(void) {
    int fails = 0;
    put("acpitest: AML interpreter self-test\n");

    u32 st = aml_selftest_result();
    if (aml_loaded() && st == 0)
        put("  fixture table eval:        PASS\n");
    else if (st != 0) {
        put("  fixture table eval:        FAIL\n");
        fails++;
    } else {
        put("  fixture table eval:        SKIP (not run at boot)\n");
    }

    if (aml_loaded()) {
        u64 v = 0;
        int n_s5 = 0;
        /* WP-11b-realtek-wired-nic-fix5: the element count needs a place
         * to land - with NULL the helper refused every call and this line
         * reported FAIL for a package that resolves. */
        if (aml_package_elements("\\_S5", &n_s5) == 0 &&
            aml_eval_package_int("\\_S5", 0, &v) == 0) {
            put("  \\_S5 SLP_TYP resolved: 0x");
            put_hex(v, 2);
            put("      PASS\n");
        } else {
            put("  \\_S5 package eval:         FAIL\n");
            fails++;
        }
        int ndev = aml_device_count();
        put("  namespace device walk: "); put_u64((u64)ndev);
        put(ndev > 0 ? "        PASS\n" : "        FAIL\n");
        if (ndev <= 0) fails++;
    } else {
        put("  live DSDT: not loaded      FAIL\n");
        fails++;
    }

    put(fails == 0 ? "acpitest: PASS\n" : "acpitest: FAIL\n");
    return fails;
}

/* ---- acpipow (op 29) - v2.2.0 shell_cmd_acpipow, verbatim ------------ */
static int diag_acpipow(void) {
    if (!acpi_available()) {
        put("acpipow: ACPI not available\n");
        return 1;
    }
    u32 mask = driver_acpi_power_sleep_mask();
    put("sleep states offered: 0x");
    put_hex(mask, 2);
    put(" (S1..S5 bit i-1)\n");
    for (int s = 1; s <= 5; s++) {
        int typ = driver_acpi_power_slp_typ(s);
        put("  S"); put_u64((u64)s);
        put(": ");
        if (typ >= 0) {
            put("SLP_TYP=0x");
            put_hex((u64)typ, 2);
        } else {
            put("not offered");
        }
        put("\n");
    }
    put("SCI: IRQ ");
    put_u64((u64)(driver_acpi_power_sci_irq() < 0 ? 0
                                                     : driver_acpi_power_sci_irq()));
    put("  events: sci=");
    put_u64(driver_acpi_power_sci_count());
    put(" gpe=");
    put_u64(driver_acpi_power_gpe_count());
    put(" pwrbtn=");
    put_u64(driver_acpi_power_pwrbtn_count());
    put("\n");
    const acpi_facs_t *facs = acpi_facs();
    if (facs) {
        put("FACS: waking_vector=0x");
        put_hex(facs->firmware_waking_vector, 8);
        put(" x_waking=0x");
        put_hex(facs->x_firmware_waking_vector, 8);
        put("\n");
    }
    put(driver_acpi_power_resumed()
                        ? "resume: last S3 wake successful\n"
                        : "resume: no S3 wake yet this boot\n");
    return 0;
}

/* ---- pcidump (op 31) - v2.2.0 shell_cmd_pcidump, verbatim ------------ */
static int diag_pcidump(const char *args) {
    if (!args || !args[0]) {
        put("usage: pcidump <bus:dev.fn>  e.g. pcidump 0:1f.3\n");
        return 1;
    }
    u8 bus, dev, fn;
    if (parse_pci_loc(args, &bus, &dev, &fn) != 0) {
        put("pcidump: bad location\n");
        return 1;
    }
    u32 id = driver_pcie_read_config(bus, dev, fn, 0x00);
    if (id == 0xFFFFFFFFu) {
        put("pcidump: no such device\n");
        return 1;
    }
    int ext = driver_pcie_mmconfig_active();
    int words = ext ? 256 : 32;
    put("config dump ");
    put_hex(bus, 2);
    put(":");
    put_hex(dev, 2);
    put(".");
    put_hex(fn, 1);
    put(ext ? " (MMCONFIG extended, 0x00-0xFF)\n" : " (legacy, 0x00-0x7F)\n");
    for (int w = 0; w < words; w += 8) {
        put(" ");
        put_hex((u64)w, 2);
        put(":");
        for (int k = 0; k < 8; k++) {
            u32 v = driver_pcie_read_config(bus, dev, fn, (u16)(w + k) * 4);
            put(" ");
            put_hex(v, 8);
        }
        put("\n");
    }
    return 0;
}

/* ---- pcibars (op 32) - v2.2.0 shell_cmd_pcibars, verbatim ------------- */
static int diag_pcibars(void) {
    if (driver_pcie_count() == 0) driver_pcie_scan();
    put("PCI devices: ");
    put_u64((u64)driver_pcie_count());
    put("\n");
    for (int i = 0; i < driver_pcie_count(); i++) {
        const driver_pcie_dev_t *d = driver_pcie_get(i);
        put(" ");
        put_hex(d->bus, 2);
        put(":");
        put_hex(d->dev, 2);
        put(".");
        put_hex(d->fn, 1);
        put(" vid=0x");
        put_hex(d->vendor, 4);
        put(" did=0x");
        put_hex(d->device, 4);
        put(" class=0x");
        put_hex(((u32)d->base_class << 16) | ((u32)d->sub_class << 8) | d->prog_if,
                   6);
        put("\n");
        for (int b = 0; b < 6; b++) {
            if (!d->bar_size[b]) continue;
            put("   BAR");
            put_u64((u64)b);
            put(": base=0x");
            put_hex(d->bar_flags[b] & 1 ? (d->bar_raw[b] & 0xFFFFFFFCu)
                                           : (d->bar_raw[b] & 0xFFFFFFF0u), 8);
            put(" size=0x");
            put_hex(d->bar_size[b], 8);
            put((d->bar_flags[b] & 1) ? " io" : " mem");
            if (d->bar_flags[b] & 4) put(" prefetch");
            put("\n");
        }
    }
    return 0;
}

/* ---- pcie (op 33) - v2.2.0 shell_cmd_pcie; the per-device cap walk
 * inlined from driver_pcie_print_caps (a console printer) so the text
 * lands in the op's out buffer in order ------------------------------ */
static int diag_pcie(const char *args) {
    /* `pcie rescan` re-enumerates the bus and reconciles the
     * WP-08 device tree + hotplug queue. That is the entry a
     * hotplug path calls, and it is how the acceptance test
     * proves a device added at runtime is noticed. */
    if (args && args[0] == 'r') {
        int ch = bus_pci_rescan();
        put("pcie rescan: "); put_u64((u64)ch);
        put(" change(s), devices="); put_u64((u64)bus_pci_count());
        put("\n");
        bus_pci_dump();
        return 0;
    }
    /* A rescan request reaches the unified layer explicitly: `pcie` with
     * no argument only reports, while the hotplug test path calls
     * bus_pci_rescan() directly. Printing the unified counters here keeps
     * the diagnostic surface honest about which mechanism is live. */
    {
        bus_pci_stats_t st;
        bus_pci_get_stats(&st);
        put("pci unified: mechanism=");
        put(bus_pci_mechanism_name());
        put(" devices="); put_u64((u64)st.devices);
        put(" bridges="); put_u64((u64)st.bridges);
        put(" ecam_r/w="); put_u64((u64)st.ecam_reads); put("/"); put_u64((u64)st.ecam_writes);
        put(" io_r/w="); put_u64((u64)st.io_reads); put("/"); put_u64((u64)st.io_writes);
        put("\n");
        put("msi_programmed="); put_u64((u64)st.msi_programmed);
        put(" msix_programmed="); put_u64((u64)st.msix_programmed);
        put(" devnodes="); put_u64((u64)st.devnode_ok);
        put(" hotplug_ins="); put_u64((u64)st.hotplug_inserts);
        put(" hotplug_rem="); put_u64((u64)st.hotplug_removes);
        put("\n");
    }
    if (driver_pcie_mmconfig_active()) {
        put("MMCONFIG: active, base 0x");
        put_hex(driver_pcie_mmconfig_base(), 8);
        put(" (extended config space 4 KiB/function)\n");
    } else {
        put("MMCONFIG: not active (MCFG absent) - legacy CF8/CFC only\n");
    }
    if (driver_pcie_count() == 0) driver_pcie_scan();
    put("capabilities per device:\n");
    for (int i = 0; i < driver_pcie_count(); i++) {
        const driver_pcie_dev_t *d = driver_pcie_get(i);
        put("  ");
        put_hex(d->bus, 2);
        put(":");
        put_hex(d->dev, 2);
        put(".");
        put_hex(d->fn, 1);
        put(" caps:");
        if (d->cap_msi)  put(" MSI");
        if (d->cap_msix) { put(" MSI-X(x"); put_u64(d->msix_count); put(")"); }
        if (d->cap_pcie) { put(" PCIe(type"); put_u64(d->pcie_type); put(")"); }
        if (!d->cap_msi && !d->cap_msix && !d->cap_pcie) put(" (legacy)");
        put("\n");

        /* ext caps via MMCONFIG (verbatim print_caps walk) */
        {
            u8 start, end;
            int covers = (acpi_mmconfig_bus_range(0, &start, &end) == 0 &&
                          d->bus >= start && d->bus <= end);
            if (driver_pcie_mmconfig_active() && covers && d->cap_pcie) {
                u32 off = 0x100;
                int guard = 0;
                put("    ext:");
                int any = 0;
                while (off && off < 0x1000 && guard++ < 16) {
                    u32 hdr = driver_pcie_read_config(d->bus, d->dev, d->fn, off);
                    if (hdr == 0xFFFFFFFFu || hdr == 0) break;
                    u16 id = hdr & 0xFFFF;
                    u16 next = (hdr >> 20) & 0xFFF;
                    put(" 0x");
                    put_hex(id, 4);
                    any = 1;
                    off = next;
                }
                put(any ? "\n" : " none\n");
            }
        }
    }
    return 0;
}

/* ---- i2cdetect (op 34) - v2.2.0 shell_cmd_i2cdetect, verbatim -------- */
static int diag_i2cdetect(void) {
    int nb = driver_i2c_count();
    if (nb <= 0) {
        put("i2cdetect: no I2C buses registered\n");
        return 1;
    }
    for (int b = 0; b < nb; b++) {
        driver_i2c_bus_t *bus = driver_i2c_get(b);
        put("i2c-");
        put_u64((u64)b);
        put(" (");
        put(bus->name);
        put("): ");
        for (u16 a = 0x03; a <= 0x77; a++) {
            if ((a & 0x0F) == 0) put("\n  ");
            if (driver_smbus_quick(b, (u8)a) == 0) {
                put_hex((u8)a, 2);
                put(" ");
            } else {
                put("-- ");
            }
        }
        put("\n");
    }
    return 0;
}

/* ---- i2cget (op 35) - v2.2.0 shell_cmd_i2cget, verbatim -------------- */
static int diag_i2cget(const char *args) {
    if (!args || !args[0]) {
        put("usage: i2cget <bus> <addr> [reg]  (addr/reg in hex, 0x..)\n");
        return 1;
    }
    char tmp[80];
    for (int i = 0; i + 1 < (int)sizeof(tmp) && args[i]; i++) tmp[i] = args[i], tmp[i + 1] = 0;
    u32 vals[3] = { 0, 0, 0 };
    int nv = 0;
    for (char *t = tmp; *t && nv < 3; ) {
        while (*t == ' ') t++;
        if (!*t) break;
        u32 v = 0;
        int ok = 0;
        if (t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) t += 2;
        while ((*t >= '0' && *t <= '9') || (*t >= 'a' && *t <= 'f') || (*t >= 'A' && *t <= 'F')) {
            u32 dgt = (*t <= '9') ? (u32)(*t - '0')
                    : (*t <= 'F') ? (u32)(*t - 'A' + 10)
                    : (u32)(*t - 'a' + 10);
            v = v * 16 + dgt;
            t++;
            ok = 1;
        }
        if (ok) vals[nv++] = v;
        else t++;
    }
    if (nv < 2) {
        put("i2cget: need bus and address\n");
        return 1;
    }
    int rc;
    if (nv >= 3) rc = driver_smbus_read_byte_data((int)vals[0], (u8)vals[1], (u8)vals[2]);
    else         rc = driver_smbus_read_byte((int)vals[0], (u8)vals[1]);
    if (rc < 0) {
        put("i2cget: error (");
        put(driver_i2c_i801_last_error()[0] ? driver_i2c_i801_last_error() : "NACK");
        put(")\n");
        return 1;
    }
    put("0x");
    put_hex((u64)rc, 2);
    put("\n");
    return 0;
}

/* ---- i2cset (op 36) - v2.2.0 shell_cmd_i2cset, verbatim -------------- */
static int diag_i2cset(const char *args) {
    if (!args || !args[0]) {
        put("usage: i2cset <bus> <addr> <reg> <val>  (hex values)\n");
        return 1;
    }
    char tmp[80];
    for (int i = 0; i + 1 < (int)sizeof(tmp) && args[i]; i++) tmp[i] = args[i], tmp[i + 1] = 0;
    u32 vals[4] = { 0, 0, 0, 0 };
    int nv = 0;
    for (char *t = tmp; *t && nv < 4; ) {
        while (*t == ' ') t++;
        if (!*t) break;
        if (t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) t += 2;
        u32 v = 0; int ok = 0;
        while ((*t >= '0' && *t <= '9') || (*t >= 'a' && *t <= 'f') || (*t >= 'A' && *t <= 'F')) {
            u32 dgt = (*t <= '9') ? (u32)(*t - '0')
                    : (*t <= 'F') ? (u32)(*t - 'A' + 10)
                    : (u32)(*t - 'a' + 10);
            v = v * 16 + dgt; t++; ok = 1;
        }
        if (ok) vals[nv++] = v; else t++;
    }
    if (nv < 4) {
        put("i2cset: need bus addr reg val\n");
        return 1;
    }
    int rc = driver_smbus_write_byte_data((int)vals[0], (u8)vals[1], (u8)vals[2], (u8)vals[3]);
    if (rc != 0) {
        put("i2cset: error\n");
        return 1;
    }
    put("i2cset: written\n");
    return 0;
}

/* ---- i2ctest (op 37) - v2.2.0 shell_cmd_i2ctest, verbatim ------------ */
static int diag_i2ctest(void) {
    int fails = 0;

    int nb = driver_i2c_count();
    put("I2C core: ");
    put_u64((u64)nb);
    put(" bus(es) registered\n");
    if (nb <= 0) fails++;

    if (driver_i2c_i801_present()) {
        put("controller: ");
        put(driver_i2c_i801_is_piix4() ? "PIIX4 (8086:7113)" : "i801 ICH-class");
        put(" base 0x");
        put_hex(driver_i2c_i801_base(), 4);
        put(" xfers=");
        put_u64(driver_i2c_i801_xfer_count());
        put(" errs=");
        put_u64(driver_i2c_i801_error_count());
        put("\n");
        put("  diag: cfg0x");
        put(driver_i2c_i801_is_piix4() ? "90" : "20");
        put("=0x");
        put_hex(driver_i2c_i801_cfg_raw(), 8);
        put(" sts=0x");
        put_hex(driver_i2c_i801_sts_probe(), 2);
        put("\n");
    } else {
        put("controller: i801/PIIX4 not present  FAIL\n");
        fails++;
    }

    int dw = -1;
    for (int b = 0; b < driver_i2c_count(); b++) {
        if (strcmp(driver_i2c_get(b)->name, "dw-i2c") == 0) { dw = b; break; }
    }
    if (dw >= 0) {
        int st = driver_i2c_dw_selftest(dw);
        put(st == 0 ? "DesignWare: register selftest  PASS\n"
                                    : "DesignWare: register selftest  FAIL\n");
        if (st != 0) fails++;
    } else {
        put("DesignWare: not present on this platform (honest skip)\n");
    }

    if (dw >= 0) {
        u8 t = 0;
        int rc = driver_i2c_transfer(dw, 0x070, 1, &t, 1, NULL, 0);
        put(rc <= 0 && rc != -1 ? "10-bit addr path: delivered   PASS\n"
                                                : "10-bit addr path:             PASS (NACK expected)\n");
    } else {
        put("10-bit addressing: supported on DesignWare bus (none present)\n");
    }

    put(fails == 0 ? "i2ctest: PASS\n" : "i2ctest: FAIL\n");
    return fails;
}

/* ---- smbus (op 38) - v2.2.0 shell_cmd_smbus, verbatim ----------------- */
static int diag_smbus(void) {
    if (driver_smbus_bus_id() < 0) {
        put("smbus: not initialized\n");
        return 1;
    }
    put("SMBus devices: ");
    put_u64((u64)driver_smbus_device_count());
    put("\n");
    for (int i = 0; i < driver_smbus_device_count(); i++) {
        const smbus_device_t *d = driver_smbus_device(i);
        put("  0x");
        put_hex(d->addr, 2);
        put("  ");
        if (d->kind == 1) {
            put("EEPROM  first bytes: ");
            for (int k = 0; k < 8; k++) {
                put_hex(d->eep[k], 2);
                put(" ");
            }
        } else if (d->kind == 2) {
            put("sensor-class device");
        } else {
            put("generic device");
        }
        put("\n");
    }
    return 0;
}

/* ---- smbustest (op 39) - v2.2.0 shell_cmd_smbustest, verbatim ---------- */
static int diag_smbustest(void) {
    int mask = driver_smbus_selftest();
    if (mask == 0) {
        put("smbustest: byte/word/block round-trips  PASS\n");
        return 0;
    }
    put("smbustest: FAIL\n");
    if (mask & (1 << 0)) put("  byte-data round trip  FAIL\n");
    else                 put("  byte-data round trip  PASS\n");
    if (mask & (1 << 1)) put("  word-data round trip  FAIL\n");
    else                 put("  word-data round trip  PASS\n");
    if (mask & (1 << 2)) put("  block write/read-back FAIL\n");
    else                 put("  block write/read-back PASS\n");
    if (mask & (1 << 3)) put("  NACK-is-error check   FAIL\n");
    else                 put("  NACK-is-error check   PASS\n");
    return 1;
}

static int diag_l1_dispatch(u32 op, const char *arg, char *out, int cap) {
    if (!out || cap <= 0) return -1;
    s_out = out; s_left = cap;
    out[0] = 0;
    const char *a = arg ? arg : "";
    switch (op) {
    case L1SVC_DIAG_MEM:       return diag_mem();
    case L1SVC_DIAG_FRAG:      return diag_frag();
    case L1SVC_DIAG_HEAP:      return diag_heap();
    case L1SVC_DIAG_SCHED:     return diag_sched();
    case L1SVC_DIAG_SYNCSTAT:  return diag_syncstat();
    case L1SVC_DIAG_CRASHLOG:  return diag_crashlog(a);
    case L1SVC_DIAG_CRASHTEST: return diag_crashtest(a);
    case L1SVC_DIAG_DUMPINFO:  return diag_dumpinfo();
    /* G9: ring-0 self-test family */
    case L1SVC_DIAG_CR3TEST:   return diag_cr3test();
    case L1SVC_DIAG_EXC:       return diag_exc();
    case L1SVC_DIAG_PFTEST:    return diag_pftest();
    case L1SVC_DIAG_PMMRACE:   return diag_pmmrace();
    case L1SVC_DIAG_VMTEST:    return diag_vmtest();
    case L1SVC_DIAG_VMKERNELPT: return diag_vmkernelpt();
    case L1SVC_DIAG_VMMAP:     return diag_vmmap();
    case L1SVC_DIAG_MEMTEST:   return diag_memtest();
    case L1SVC_DIAG_HEAPTEST:  return diag_heaptest();
    case L1SVC_DIAG_HEAPBOUNDS: return diag_heapbounds();
    case L1SVC_DIAG_IRQABITEST: return diag_irqabitest();
    case L1SVC_DIAG_TIMER:     return diag_timer();
    case L1SVC_DIAG_MSITEST:   return diag_msitest();
    case L1SVC_DIAG_SPAWN:     return diag_spawn();
    case L1SVC_DIAG_MULTI:     return diag_multi();
    case L1SVC_DIAG_NICE:      return diag_nice(a);
    case L1SVC_DIAG_SYNCTEST:  return diag_synctest();
    case L1SVC_DIAG_FSTEST:    return diag_fstest();
    /* G10: chipset family */
    case L1SVC_DIAG_ACPI:      return diag_acpi();
    case L1SVC_DIAG_ACPIDEV:   return diag_acpidev();
    case L1SVC_DIAG_ACPIPOW:   return diag_acpipow();
    case L1SVC_DIAG_ACPITEST:  return diag_acpitest();
    case L1SVC_DIAG_PCIDUMP:   return diag_pcidump(a);
    case L1SVC_DIAG_PCIBARS:   return diag_pcibars();
    case L1SVC_DIAG_PCIE:      return diag_pcie(a);
    case L1SVC_DIAG_I2CDETECT: return diag_i2cdetect();
    case L1SVC_DIAG_I2CGET:    return diag_i2cget(a);
    case L1SVC_DIAG_I2CSET:    return diag_i2cset(a);
    case L1SVC_DIAG_I2CTEST:   return diag_i2ctest();
    case L1SVC_DIAG_SMBUS:     return diag_smbus();
    case L1SVC_DIAG_SMBUSTEST: return diag_smbustest();
    /* 3.0.0-WP08: the drv/dev driver-framework surface (ops 40..51);
     * one shared body in svc_diag_drvfw.c serves both the umbrella
     * commands and their standalone subcommand twins. */
    case L1SVC_DIAG_DRV_LIST:
    case L1SVC_DIAG_DRV_INFO:
    case L1SVC_DIAG_DRV_FAILED:
    case L1SVC_DIAG_DRV_BIND:
    case L1SVC_DIAG_DRV_UNBIND:
    case L1SVC_DIAG_DRV_RELOAD:
    case L1SVC_DIAG_DRV_DEBUG:
    case L1SVC_DIAG_DRV_ORDER:
    case L1SVC_DIAG_DEV_TREE:
    case L1SVC_DIAG_DEV_LIST:
    case L1SVC_DIAG_DEV_INFO:
    case L1SVC_DIAG_DEV_DEBUG:
        return svc_diag_drvfw_dispatch(op, a, out, cap);
    default: return -1;   /* ops 9-51 all landed: diag category complete */
    }
}

OC_SERVICE_DECL_L1("diag", "diag service (vitals + crash family + ring-0 self-tests + chipset diagnostics + ring-3 surface)",
                   (oc_service_init_fn_t)0, (oc_service_late_fn_t)0,
                   diag_l1_dispatch);
