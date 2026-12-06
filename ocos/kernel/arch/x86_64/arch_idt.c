/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - WP-02
 * File: kernel/arch/x86_64/arch_idt.c
 * Purpose: GDT/TSS/IDT/PIC setup + exception handlers + IRQ dispatch.
 *
 * Layout:
 *   1. New GDT with TSS entry (for IST stack switching).
 *   2. TSS with IST1 (panic stack for #DF/#MC) and IST2 (debug stack).
 *   3. 256-entry IDT, populated from arch_isr_table[] in arch_idt_stub.S.
 *   4. 8259 PIC remap (master at 0x20-0x27, slave at 0xA0-0xA7;
 *      IRQ0-15 ? vectors 32-47).
 *   5. Exception dispatch: 0..31 ? arch_exc_dispatch().
 *   6. IRQ dispatch: 32..47 ? arch_irq_dispatch().
 *   7. Per-vector counters for on-screen stats.
 */
#include "arch_idt.h"
#include "arch_pic.h"
#include "arch_exceptions.h"
#include "arch_irq.h"
#include "arch_lapic.h"
#include "core_lib_string.h"

/* ---- I/O port helpers ---- */
static inline void outb(u16 p, u8 v) { __asm__ volatile("outb %0, %1" :: "a"(v), "Nd"(p)); }
static inline u8   inb(u16 p)        { u8 v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline void outw(u16 p, u16 v){ __asm__ volatile("outw %0, %1" :: "a"(v), "Nd"(p)); }
static inline void io_wait(void)     { outb(0x80, 0); }

/* ---- Per-vector counters ---- */
u64 arch_irq_counts[OC_IDT_ENTRIES];
u64 arch_exc_counts[OC_IDT_ENTRIES];

/* ---- GDT / TSS ---- */
/* GDT layout (matches selector values used in boot.S):
 *   0x00 null
 *   0x08 code32  (legacy, unused in long mode but kept for compatibility)
 *   0x10 data    (used by kernel data segments)
 *   0x18 code64  (kernel code)
 *   0x20 TSS     (64-bit TSS, 16 bytes)
 *
 * We lay the GDT out as a single byte array so the TSS (16-byte system
 * descriptor) is guaranteed to be contiguous with the 8-byte entries.
 */
typedef struct arch_gdt_entry {
    u16 limit_low;
    u16 base_low;
    u8  base_mid;
    u8  access;
    u8  flags_limit_high;
    u8  base_high;
} __attribute__((packed)) arch_gdt_entry_t;

typedef struct arch_tss {
    u32 reserved0;
    /* WP-legacy-tech-debt-cleanup: RSP0/RSP1/RSP2 and IST1..IST7 are
     * FULL 64-bit fields in the 64-bit TSS (Intel SDM Vol 3C Table 8-2:
     * RSP0 at offset 0x04, RSP1 0x0C, RSP2 0x14, IST1 0x24, IST2 0x2C,
     * IST3 0x34, IST4 0x3C, IST5 0x44, IST6 0x4C, IST7 0x54).
     *
     * They used to be declared as a u32 "low"/"high" PAIR, which is the
     * 16-bit/legacy mental model.  The layout happens to keep the SAME
     * 4-byte grid, so the offsets of the later fields still lined up and
     * nothing crashed at init - but every writer split the address as
     * "low = value & 0xFFFFFFFF; high = value >> 32", which lands the low
     * half in the FIRST 4 bytes of the u64 and the high half in the
     * SECOND.  For a kernel address below 4 GiB that means:
     *
     *     rsp0 = (real_address << 32) | 0        <-- completely bogus
     *
     * Measured live (QEMU monitor `xp /16gx 0x2ec000`):
     *     0x2ec000: 0x007ce00000000000 ...
     * i.e. TSS.RSP0 read back as 0x007ce00000000000 for a stack at
     * 0x7ce000.  Consequences, all reproduced:
     *   - a ring-3 -> ring-0 interrupt loaded RSP0 into RSP, so the
     *     kernel ran on the bogus address and the #UD/#PF that followed
     *     reported `ss=0x0` in the panic frame (SS had never been
     *     re-loaded from the TSS frame because RSP was already invalid);
     *   - the panic report's rsp/ss lines were garbage exactly as the
     *     old "arch_irq_frame_t mismatch" debt note claimed - but the
     *     frame was fine, the TSS was not.
     * Declaring the fields as u64 fixes the layout AND the semantics in
     * one move; the writers below now assign plain values. */
    u64 rsp0;
    u64 rsp1;
    u64 rsp2;
    u32 reserved1;
    u32 reserved2;
    u64 ist1;
    u64 ist2;
    u64 ist3;
    u64 ist4;
    u64 ist5;
    u64 ist6;
    u64 ist7;
    u32 reserved3;
    u32 reserved4;
    u16 reserved5;                        /* SDM table 8-2: 0x64-0x65 */
    u16 iopb_offset;                      /* SDM table 8-2: at 0x66!  */
    /* WP-10-tui-unified: the I/O permission bitmap lives INSIDE the TSS
     * limit so its bytes are always read in-range (real hardware treats
     * an out-of-limit bitmap entry as denied; some virtual CPU models
     * are lenient and read whatever follows).  All bits set = every
     * port in [0, 256) denied from ring 3 (CPL > IOPL).  Ports outside
     * this range fall past the TSS limit and are denied on real
     * hardware by the same rule.
     *
     * PRIV_TEST ROOT CAUSE (WP-10-tui-unified): iopb_offset used to sit
     * at 0x64 and a u16 pad at 0x66 - but SDM table 8-2 puts the IOPB
     * offset field AT 0x66, so the CPU (and every honest emulator)
     * read the pad (0) as the bitmap offset: the bitmap started at TSS
     * byte 0, i.e. over the all-zero header - every port was allowed
     * from ring 3.  priv_test (out 0x70 from ring 3) caught it. */
    u8  iopb[32];
} __attribute__((packed)) arch_tss_t;

/* GDT: 6 8-byte entries + 1 16-byte system entry = 64 bytes total.
 * Entries: null, code32, data, code64, TSS(16B), user_code64, user_data. */
static u8 g_gdt[64] __attribute__((aligned(16)));
static arch_tss_t g_tss __attribute__((aligned(16)));
static u8 g_panic_stack[8192] __attribute__((aligned(16)));
static u8 g_debug_stack[8192] __attribute__((aligned(16)));

/* BUG-0139: expose the IST2 region bounds so the kill path can assert it
 * no longer runs on IST2 after switching to the dedicated exit stack. */
void arch_ist2_range(u64 *base, u64 *size) {
    *base = (u64)(uintptr_t)g_debug_stack;
    *size = sizeof(g_debug_stack);
}

/* WP-11-crash_recovery: expose the IST1 panic-stack bounds so
 * kernel_panic_frame can switch onto a FRESH stack when a #DF leaves
 * the faulting task's own stack burned out (guard page below, return
 * addresses overwritten by the recursion that caused it). */
void arch_ist1_range(u64 *base, u64 *size) {
    *base = (u64)(uintptr_t)g_panic_stack;
    *size = sizeof(g_panic_stack);
}

/* The IDT itself. */
static arch_idt_gate_t g_idt[OC_IDT_ENTRIES] __attribute__((aligned(4096)));
static arch_idt_ptr_t  g_idt_ptr;

/* isr table from arch_idt_stub.S (256 function pointers). */
extern u64 arch_isr_table[];

/* GDT pointer used by `lgdt`. */
typedef struct arch_gdt_ptr {
    u16 limit;
    u64 base;
} __attribute__((packed)) arch_gdt_ptr_t;
static arch_gdt_ptr_t g_gdt_ptr;

static void arch_gdt_set_entry(int i, u32 base, u32 limit, u8 access, u8 flags) {
    arch_gdt_entry_t *e = (arch_gdt_entry_t*)&g_gdt[i * 8];
    e->limit_low         = limit & 0xFFFF;
    e->base_low          = base & 0xFFFF;
    e->base_mid          = (base >> 16) & 0xFF;
    e->access            = access;
    e->flags_limit_high  = ((limit >> 16) & 0x0F) | (flags << 4);
    e->base_high         = (base >> 24) & 0xFF;
}

static void arch_gdt_set_sys_entry(int i, u64 base, u32 limit, u8 access, u8 flags) {
    /* 16-byte system descriptor (TSS in long mode). */
    u8 *e = &g_gdt[i * 8];
    u16 lim_lo = limit & 0xFFFF;
    u16 base_lo = base & 0xFFFF;
    u8  base_mid = (base >> 16) & 0xFF;
    u8  base_hi  = (base >> 24) & 0xFF;
    u32 base_hi32 = (base >> 32) & 0xFFFFFFFF;
    *(u16*)(e + 0)  = lim_lo;
    *(u16*)(e + 2)  = base_lo;
    *(u8 *)(e + 4)  = base_mid;
    *(u8 *)(e + 5)  = access;
    *(u8 *)(e + 6)  = ((limit >> 16) & 0x0F) | (flags << 4);
    *(u8 *)(e + 7)  = base_hi;
    *(u32*)(e + 8)  = base_hi32;
    *(u32*)(e + 12) = 0;
}

static void tss_init(void) {
    memset(&g_tss, 0, sizeof(g_tss));
    /* IST1 = panic stack (for #DF / #MC). */
    u64 p1 = (u64)(uintptr_t)(g_panic_stack + sizeof(g_panic_stack));
    g_tss.ist1 = p1;
    /* IST2 = debug stack. */
    u64 p2 = (u64)(uintptr_t)(g_debug_stack + sizeof(g_debug_stack));
    g_tss.ist2 = p2;
    /* rsp0 = kernel stack (the boot stack). Set by long_mode_init; we leave
     * it zero here, which means the CPU uses the current RSP on int->kernel
     * transitions. That's fine because we already run at ring 0. */
    g_tss.iopb_offset = offsetof(arch_tss_t, iopb);
    /* deny every port covered by the in-limit bitmap (bit set = denied) */
    memset(g_tss.iopb, 0xFF, sizeof(g_tss.iopb));
}

static void arch_gdt_init(void) {
    /* Indices in g_gdt (each entry is 8 bytes; system entry at index 4
     * occupies 16 bytes):
     *   0 = null          (selector 0x00)
     *   1 = code32        (selector 0x08)
     *   2 = data          (selector 0x10)
     *   3 = code64        (selector 0x18)
     *   4 = TSS (16-byte) (selector 0x20)
     *   5 = user code64   (selector 0x28, ring 3)
     *   6 = user data     (selector 0x30, ring 3) */
    arch_gdt_set_entry(1, 0, 0xFFFFF, 0x9A, 0xC);  /* code32: P|ring0|code|RX, 4K|32-bit */
    arch_gdt_set_entry(2, 0, 0xFFFFF, 0x92, 0xC);  /* data:   P|ring0|data|RW, 4K|32-bit */
    arch_gdt_set_entry(3, 0, 0xFFFFF, 0x9A, 0xA);  /* code64: P|ring0|code|RX, 4K|64-bit (L=1) */
    arch_gdt_set_sys_entry(4, (u64)(uintptr_t)&g_tss, sizeof(g_tss) - 1, 0x89, 0x0);
    /* 0x89 = P|ring0|system|TSS64-available. TSS is 16 bytes, occupies
     * indices 4 AND 5. So user segments start at index 6. */
    arch_gdt_set_entry(6, 0, 0xFFFFF, 0xFA, 0xA);  /* user code64: P|ring3|code|RX, 4K|64-bit (sel 0x30) */
    arch_gdt_set_entry(7, 0, 0xFFFFF, 0xF2, 0xC);  /* user data:   P|ring3|data|RW, 4K|32-bit (sel 0x38) */

    g_gdt_ptr.limit = sizeof(g_gdt) - 1;   /* 63 */
    g_gdt_ptr.base  = (u64)(uintptr_t)g_gdt;
}

/* Set TSS RSP0 (the kernel stack used on int/syscall from ring 3). */
void arch_set_tss_rsp0(u64 rsp0) {
    g_tss.rsp0 = rsp0;
}

void arch_idt_set_gate(int vector, void (*handler)(void), u8 flags, u8 ist) {
    u64 addr = (u64)(uintptr_t)handler;
    arch_idt_gate_t *g = &g_idt[vector];
    g->offset_low   = addr & 0xFFFF;
    g->selector     = 0x18;       /* kernel code64 */
    g->ist          = ist & 0x7;
    g->flags        = flags;
    g->offset_mid   = (addr >> 16) & 0xFFFF;
    g->offset_high  = (addr >> 32) & 0xFFFFFFFF;
    g->reserved0    = 0;
}

static void arch_idt_install_stubs(void) {
    for (int i = 0; i < OC_IDT_ENTRIES; i++) {
        u8 ist = 0;
        u8 flags = 0x8E;  /* P|ring0|interrupt gate */
        /* #DF (8) and #MC (18) use IST1 (panic stack). */
        if (i == 8 || i == 18) ist = 1;
        /* NMI (2) and #DB (1) and #BP (3) use IST2 (debug stack). */
        if (i == 1 || i == 2 || i == 3) ist = 2;
        /* Syscall entry (vector 128 = 0x80) uses DPL=3 so ring 3 can call it. */
        if (i == 0x80) flags = 0xEE;  /* P|ring3|interrupt gate */
        /* #BP (3) uses DPL=3 so ring 3 can raise breakpoints (int3) - the
         * mainstream debugging semantics (Linux delivers SIGTRAP there).
         * It runs on IST2, which is exactly the BUG-0139 kill-path stress. */
        if (i == 3) flags = 0xEE;    /* P|ring3|interrupt gate */
        arch_idt_set_gate(i, (void(*)(void))arch_isr_table[i], flags, ist);
    }
}

static void arch_idt_ptr_init(void) {
    g_idt_ptr.limit = sizeof(g_idt) - 1;
    g_idt_ptr.base  = (u64)(uintptr_t)g_idt;
}

/* ---- 8259 PIC ---- */
void arch_pic_remap(void) {
    /* ICW1: start init, cascade, expect ICW4. */
    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();
    /* ICW2: vector offsets. Master 0x20-0x27, slave 0x28-0x2F. */
    outb(0x21, OC_IRQ0_VECTOR); io_wait();
    outb(0xA1, OC_IRQ0_VECTOR + 8); io_wait();
    /* ICW3: master tells slave is on IRQ2 (bit 2); slave tells its cascade
     * identity is 2. */
    outb(0x21, 0x04); io_wait();
    outb(0xA1, 0x02); io_wait();
    /* ICW4: 8086 mode, auto-EOI off, normal EOI. */
    outb(0x21, 0x01); io_wait();
    outb(0xA1, 0x01); io_wait();
    /* Mask everything initially; drivers unmask what they need. */
    outb(0x21, 0xFB);  /* mask all except IRQ2 (cascade) */
    outb(0xA1, 0xFF);
}

/* P1-3 FIX: all three PIC helpers now bounds-check irq < 16. Previously
 * irq >= 16 caused a shift past the 8-bit outb operand width (UB). */
void arch_pic_mask(u8 irq) {
    if (irq >= 16) return;
    u16 port = irq < 8 ? 0x21 : 0xA1;
    u8  bit  = irq < 8 ? irq : irq - 8;
    outb(port, inb(port) | (1 << bit));
}

void arch_pic_unmask(u8 irq) {
    if (irq >= 16) return;
    u16 port = irq < 8 ? 0x21 : 0xA1;
    u8  bit  = irq < 8 ? irq : irq - 8;
    outb(port, inb(port) & ~(1 << bit));
}

void arch_pic_eoi(u8 irq) {
    if (irq >= 16) return;
    if (irq >= 8) outb(0xA0, 0x20);
    outb(0x20, 0x20);
}

/* ---- Load GDT/IDT/TR (assembly helper) ---- */
/* Defined in arch_idt_load.S */
void arch_load_gdt_idt_tr(const arch_gdt_ptr_t *arch_gdt_ptr,
                        const arch_idt_ptr_t *arch_idt_ptr,
                        u16 tr_selector);

/* WP-10-input_chipset: 10-byte (limit+base) descriptors of the live
 * GDT and IDT for the S3 resume trampoline. */
void arch_gdt_descriptor(void *out10) {
    u8 *o = (u8*)out10;
    *(u16*)(o + 0) = g_gdt_ptr.limit;
    *(u64*)(o + 2) = g_gdt_ptr.base;
}

void arch_idt_descriptor(void *out10) {
    u8 *o = (u8*)out10;
    *(u16*)(o + 0) = g_idt_ptr.limit;
    *(u64*)(o + 2) = g_idt_ptr.base;
}

void arch_idt_load(void) {
    /* Enable NXE (no-execute) bit in EFER so VMM_FLAG_NOEXEC works. */
    __asm__ volatile(
        "mov $0xC0000080, %%ecx\n"
        "rdmsr\n"
        "or $0x800, %%eax\n"
        "wrmsr\n"
        ::: "eax", "ecx", "edx", "memory"
    );
    arch_load_gdt_idt_tr(&g_gdt_ptr, &g_idt_ptr, 0x20);
}

/* ---- Top-level init ---- */
void arch_idt_init(void) {
    memset(g_idt, 0, sizeof(g_idt));
    memset(arch_irq_counts, 0, sizeof(arch_irq_counts));
    memset(arch_exc_counts, 0, sizeof(arch_exc_counts));

    tss_init();
    arch_gdt_init();
    arch_idt_install_stubs();
    arch_idt_ptr_init();
    arch_pic_remap();
    arch_idt_load();

    /* Install exception + IRQ dispatch tables (in exceptions.c / irq.c). */
    arch_exc_init();
    arch_irq_init();
}

/* ---- Dispatch (called from arch_idt_stub.S) ----
 * arch_isr_dispatch receives rdi = pointer to an arch_irq_frame_t on the stack.
 * It dispatches to either arch_exc_dispatch (vector 0..31) or
 * arch_irq_dispatch (vector 32..47), then returns. The stub does the iretq.
 */
/* BUG-0137/BUG-0138 regression hook: armed by the shell `irqabitest` command.
 * When non-NULL it is called as the FIRST action of arch_isr_dispatch, at the
 * C entry of the dispatch chain, for every vector taken while armed. NULL at
 * all other times (one predictable branch on the hot path, never taken). */
void (*g_arch_irq_entry_probe)(void) = 0;
u64 g_arch_irq_probe_result = 0;

void arch_isr_dispatch(arch_irq_frame_t *f) {
    if (g_arch_irq_entry_probe)
        g_arch_irq_entry_probe();
    u64 v = f->int_no;
    if (v < 32) {
        arch_exc_counts[v]++;
        arch_exc_dispatch(f);
    } else if (v < 48) {
        arch_irq_counts[v]++;
        arch_irq_dispatch(f);
    } else if (v < 0x80) {
        /* WP-10-input_chipset: MSI / MSI-X dispatch vectors 0x30..0x6F
         * (delivered by the LAPIC; see arch_lapic.c). */
        arch_irq_counts[v]++;
        arch_msi_dispatch(f);
    } else if (v == 0x80) {
        /* Syscall (int 0x80 from ring 3). */
        arch_irq_counts[v]++;
        extern void core_syscall_dispatch(u64 *regs);
        /* Pass the register array from the frame. The frame starts with
         * r15 at offset 0, so f itself is the register array. */
        core_syscall_dispatch((u64*)f);
    }
    /* vectors 0x80+ that are not the syscall (e.g. LAPIC spurious 0xFF)
     * are counted and dropped. */
}
