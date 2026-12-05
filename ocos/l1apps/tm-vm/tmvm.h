/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-happy-new-year-2027
 * File: ocos/l1apps/tm-vm/tmvm.h
 * Purpose: the TM-VM (time machine) private interface - a Ring 3 x86-64
 *          instruction interpreter that really executes a historical
 *          Open Cube OS kernel image and translates the hardware it
 *          touches into the CURRENT L1SVC surface.
 *
 * ARCHITECTURE (spec 4.1):
 *
 *   the guest is a REAL historical kernel binary (the PT_LOAD payload of
 *   the WP-01/WP-02 kernel ELF, extracted verbatim from the release ISO
 *   and carried in tm-vm/assets_gen.c).  The interpreter fetches,
 *   decodes and executes its x86-64 instructions one at a time against a
 *   flat 4 MiB guest physical memory (app .bss - it costs no kernel
 *   image bytes).  Nothing is replayed: every byte the guest prints is
 *   produced by the guest's own code path.
 *
 *   What the guest sees as "hardware" is emulated here and translated to
 *   the host's real interfaces:
 *
 *     0x3F8..0x3FF  COM1 UART      -> out 0x3F8 emits a character on the
 *                                     host console (SYS_WRITE, fd 1).
 *                                     This is the guest's OWN output hook
 *                                     (every one of these kernels tees
 *                                     its console to COM1 through
 *                                     serial_hook), so the replay text is
 *                                     genuinely the guest's.
 *     i8042 0x60/0x64              -> in 0x60 returns a REAL host
 *                                     scancode (SYS_GETCH drained into a
 *                                     scancode queue); IRQ1 is injected
 *                                     through the guest's own IDT so the
 *                                     guest's own keyboard handler decodes
 *                                     it and its own console echoes it.
 *     0xB8000 text VGA             -> classic text-memory interception
 *                                     (kept for images that use it; the
 *                                     WP-01..WP-07 kernels use the VBE
 *                                     framebuffer instead).
 *     VBE framebuffer (multiboot2)-> a real region of guest RAM; the
 *                                     guest computes every pixel itself.
 *     e1000/virtio NIC (WP-06)     -> register window intercepted; a
 *                                     transmit is lifted off the guest TX
 *                                     ring and re-sent through the host
 *                                     network L1SVC (SYS_NETCMD).
 *     PIT/CMOS/RTC                 -> synthesised tick/date reads.
 *     MSR/CR/privileged insns      -> intercepted (no real ring 0 is
 *                                     ever entered; the guest runs wholly
 *                                     inside this Ring 3 process).
 *
 * CIRCUIT BREAKER (spec 4.1.3): every instruction boundary polls the
 * host keyboard.  Esc / Ctrl+Q aborts immediately.  A guest that loops
 * forever trips the step budget; a guest that touches an address outside
 * its RAM, divides by zero, or executes an undecodable byte produces a
 * guest fault - both are reported and the VM exits CLEANLY, leaving the
 * host shell untouched (spec 九.3: a TM-VM fault may never panic the
 * host).                                                              */
#ifndef OC_TMVM_H
#define OC_TMVM_H

/* ---- fixed-width types (self-contained: the app compiles its own copy
 * of the header-only L1 library, but the interpreter is deliberately
 * independent of it so the core can be unit-tested on the host). ---- */
typedef unsigned char      tm_u8;
typedef signed char        tm_i8;
typedef unsigned short     tm_u16;
typedef signed short       tm_i16;
typedef unsigned int       tm_u32;
typedef signed int         tm_i32;
typedef unsigned long long tm_u64;
typedef signed long long   tm_i64;

/* ---- guest physical memory ----------------------------------------
 * Flat, identity-mapped: guest address == byte offset.  Lives in the
 * app's .bss (NOBITS - it is allocated zeroed by the ring-3 loader and
 * therefore costs ZERO kernel image bytes, which matters because the
 * kernel image must stay below 0x400000). */
#define TM_RAM_SIZE      (32u * 1024u * 1024u)

/* Guest virtual/physical layout given to the historical kernel.  The
 * images link at 0x100000 (1 MiB); everything here is chosen so the
 * multiboot2 structures, the framebuffer and the guest stack never
 * overlap any PT_LOAD of the versions we carry (whose highest vaddr +
 * memsz is 0x17c000 for WP-06). */
#define TM_IMAGE_BASE    0x00100000u   /* where PT_LOADs are placed */
/* The guest images link at 1 MiB and the LARGEST one (v1.0.0) occupies up to
 * 0x3F4000, so everything the VM itself injects must sit ABOVE that - the
 * original 0x1E0000 MBI / 0x200000 framebuffer / 0x380000 stack overlapped
 * those images outright (caught by the footprint check in
 * tools/tmvm_test.py).  16 MiB of guest RAM gives room for the images plus
 * these structures with a wide margin. */
#define TM_MBI_ADDR      0x00500000u   /* multiboot2 info structure */
#define TM_FB_ADDR       0x00510000u   /* emulated VBE framebuffer */
/* The historical kernels announce and EXPECT an 800x600x32 surface: it is
 * what their own boot logs print, and v3.0.0-WP04's extension self-test
 * compares the reported width against 800 (0x320) - presenting 640x480 made
 * that self-test fail legitimately.  Match the hardware they were written
 * for. */
#define TM_FB_W          800u
#define TM_FB_H          600u
#define TM_FB_PITCH      (TM_FB_W * 4u)
#define TM_GUEST_STACK   0x01000000u   /* top of the guest stack */
#define TM_GUEST_STACK_SZ 0x00040000u  /* 256 KiB of room for deep call
                                        * chains: the kernels' own init path
                                        * nests several frames deep and a
                                        * 64 KiB stack sitting 109 KiB above
                                        * the framebuffer was silently
                                        * overrun into VRAM (caught as
                                        * corrupt return addresses like
                                        * 0x303000380000 inside
                                        * core_sched_init). */

/* Classic text-mode VGA window: intercepted so a guest that pokes it
 * gets its characters translated onto the host console. */
#define TM_VGA_TEXT_ADDR 0x000B8000u
#define TM_VGA_TEXT_SIZE 0x00008000u

/* ---- exit reasons ------------------------------------------------- */
enum {
    TM_EXIT_NONE = 0,
    TM_EXIT_DONE,        /* guest returned from its entry point */
    TM_EXIT_HALT,        /* guest halted with no work left */
    TM_EXIT_USER,        /* circuit breaker: Esc / Ctrl+Q */
    TM_EXIT_STEP_LIMIT,  /* runaway guest: step budget exhausted */
    TM_EXIT_FAULT,       /* guest fault: bad memory, bad opcode, #DE */
    TM_EXIT_IO_ERROR     /* host-side failure */
};

/* Guest fault classes, reported by name so the user sees WHY a historic
 * kernel stopped instead of a generic failure. */
enum {
    TM_FAULT_NONE = 0,
    TM_FAULT_MEM_READ,
    TM_FAULT_MEM_WRITE,
    TM_FAULT_MEM_FETCH,
    TM_FAULT_OPCODE,
    TM_FAULT_DIV0,
    TM_FAULT_UNSUPPORTED,
    TM_FAULT_UD,          /* architecturally invalid instruction (#UD) */
    TM_FAULT_STACK,
    TM_FAULT_PRIVILEGED
};

/* ---- the guest CPU ------------------------------------------------
 * x86-64 general purpose registers in encoding order, so ModRM.reg and
 * ModRM.rm can index the array directly once the REX bits are folded
 * in.  RIP/RFLAGS are separate because they are not ModRM-addressable. */
typedef struct {
    tm_u64 r[16];   /* RAX RCX RDX RBX RSP RBP RSI RDI R8..R15 */
    tm_u64 rip;
    tm_u64 rflags;

    /* Segment bases.  All of these kernels run with flat segments, but
     * the boot GDT does load real selectors, so the interpreter keeps
     * the architectural registers and reports them faithfully. */
    tm_u64 cr0, cr2, cr3, cr4;
    tm_u64 gdtr_base, idtr_base;
    tm_u32 gdtr_limit, idtr_limit;
    tm_u32 cs, ds, es, fs, gs, ss;
    tm_u16 tr;
    tm_u64 msr_efer;      /* IA32_EFER as the guest wrote it          */

    /* Pending-injection state: when the host has a key for the guest the
     * interpreter raises the guest's own IRQ1 by walking its IDT. */
    int    irq_pending;   /* 0 = none, else the vector to inject */
} tm_cpu;

/* ---- machine (memory + device state) ------------------------------ */
typedef struct {
    tm_cpu  cpu;

    /* one byte per COM1 register: 0..7 -> 0x3F8..0x3FF */
    tm_u8   uart_reg[8];
    /* last scancode handed to the guest through port 0x60 */
    tm_u8   kbd_out;
    /* set once the guest has unmasked interrupts (sti) - IRQ injection
     * only happens while the guest would really accept one */
    int     ints_on;

    /* e1000-style register window (the WP-06 NIC).  Only the handful the
     * driver actually touches is modelled; a transmit is detected on the
     * TDT write. */
    tm_u32  nic[64];

    /* diagnostic: the last instructions executed, so a fault can be
     * explained from evidence instead of guesswork */
#define TM_TRACE_DEPTH 24
    tm_u64  trace[TM_TRACE_DEPTH];
    int     trace_pos;
    int     guest_idle;
    int     any_key_seen;  /* has the user typed at least one key? */
    int     key_q[64];     /* host keys waiting for the guest  */
    int     key_head, key_tail;
    int     rex_present;   /* REX prefix seen for the current instruction */
    int     irq_depth;

    /* accounting */
    tm_u64  steps;
    tm_u64  idle_count;
    tm_u64  io_in, io_out;
    tm_u64  serial_chars;
    tm_u64  irq_injected;
    tm_u64  nic_tx_frames;

    /* fault reporting */
    int     fault;        /* TM_FAULT_* */
    tm_u64  fault_addr;
    tm_u64  fault_rip;
    tm_u64  cur_insn;      /* address of the instruction being decoded */
    tm_u32  fault_opcode;

    /* printed-a-banner helper: the first N characters of the guest's
     * serial stream are kept so the app can show "what this version
     * printed" in the summary line. */
    int     serial_capture_full;
} tm_machine;

/* ---- the image we are about to run --------------------------------
 * One entry per historical release, generated mechanically by
 * tools/gen_tmvm_assets.py from the .bin/.json asset pair. */
typedef struct {
    const char *name;      /* "wp01"                                   */
    const char *version;   /* "WP-01"                                  */
    const char *boot_str;  /* the banner this version really prints    */
    tm_u64      payload_sz;/* size of the PT_LOAD payload, in bytes    */
    const char *sha256;    /* the payload's hash, verified before use  */
    tm_u64      entry;     /* guest entry (the kernel's kmain)         */
    const struct tm_seg *segs;
    int         nsegs;
    int         has_keyboard;
    int         has_network;
} tm_image;

typedef struct tm_seg {
    tm_u32 offset;   /* offset of this segment inside payload */
    tm_u64 vaddr;    /* guest virtual (and physical) address  */
    tm_u32 filesz;   /* bytes present in the payload          */
    tm_u32 memsz;    /* bytes of memory to reserve            */
    tm_u32 flags;    /* 5 = R+X, 6 = R+W                      */
} tm_seg;

/* ---- the public entry points -------------------------------------- */

/* Load `img` into the machine and run it.
 *   max_steps : step budget before TM_EXIT_STEP_LIMIT (0 = default)
 * Returns one of the TM_EXIT_* codes.  On any exit the machine is left
 * consistent enough for tm_report() to describe what happened. */
int  tm_run(const tm_image *img, tm_u64 max_steps);

/* Reset the machine to a power-on state and lay out the image. */
int  tm_load(tm_machine *m, const tm_image *img);

/* Build the multiboot2 handoff structure the historical kernel expects.
 * Exposed separately so the test battery can assert on it. */
void tm_build_multiboot2(tm_machine *m);

/* Human-readable name of a fault class (English; the app translates). */
const char *tm_fault_name(int fault);

/* The serial text the guest produced, for the app's summary. */
const char *tm_serial_text(void);
void        tm_serial_reset(void);

/* Host <-> guest glue (implemented in tmvm_hw.c):
 *   tm_host_putc     - one guest COM1 byte onto the host console
 *   tm_host_poll_key - poll the host keyboard, return -1 when idle
 * Both are the ONLY places the VM talks to the host. */
void tm_host_putc(tm_u8 c);
int  tm_host_poll_key(void);
int  tm_host_peek_key(void);
int  tm_host_net_tx(const tm_u8 *frame, tm_u32 len);

/* Test/diagnostic access to guest RAM (the host harness and the in-system
 * self-test use it to assert on machine structures without guessing). */
tm_u8 *tm_ram(void);

/* The machine of the most recent tm_run(), for post-mortem reporting. */
const tm_machine *tm_last_machine(void);

/* The caller supplies the historical payload bytes before tm_run(): the
 * ring-3 application reads them from the release disk, the host test harness
 * from the asset file.  Providing them explicitly keeps ONE loading path and
 * makes the provenance of the executed bytes visible at the call site.
 * Returns 0 on success; the buffer must stay valid for the whole run. */
int tm_provide_payload(const tm_u8 *payload, tm_u32 size);

/* The caller must provide the guest RAM (the app mmaps TM_RAM_SIZE bytes).
 * Passing it in keeps the program's .bss small and the ring-3 loader happy. */
int tm_provide_ram(tm_u8 *ram, tm_u32 size);

/* SHA-256 of `data`, written as 64 lowercase hex chars + NUL. */
void tm_sha256_hex(const tm_u8 *data, tm_u32 len, char out[65]);

/* Dispatch one instruction.  Returns 0 on success, or sets m->fault and
 * returns -1.  0-length/undecodable encodings set TM_FAULT_OPCODE. */
int tm_step(tm_machine *m);

#endif /* OC_TMVM_H */
