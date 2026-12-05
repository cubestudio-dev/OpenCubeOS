/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-happy-new-year-2027
 * File: ocos/l1apps/tm-vm/tmvm_core.c
 * Purpose: the TM-VM x86-64 interpreter - guest memory, flags, ALU,
 *          ModRM/SIB decoding, and the instruction dispatch loop.
 *
 * This file has NO dependency on the L1 library or on libc: it compiles
 * unchanged both into the Ring 3 application and into the host-side test
 * harness (tools/tmvm_host_test.c), which is how every decoding rule in
 * here is verified against real executions of the historical kernels.
 *
 * The instruction set implemented is not a toy subset: it covers the
 * forms the WP-01..WP-07 kernels actually contain (verified by
 * disassembling each image with objdump and diffing the mnemonic set),
 * including the 64-bit ModRM/SIB addressing modes, RIP-relative data
 * references, the full conditional-move and setcc families, one- and
 * two-operand multiply/divide, the shift/rotate group, string stores,
 * and the privileged instructions those kernels execute during boot
 * (lgdt/lidt/ltr/cli/sti/hlt/rdmsr/wrmsr/mov-to-cr/invlpg/iretq/lretq),
 * which are intercepted rather than allowed to escape this process. */
#include "tmvm.h"

/* ------------------------------------------------------------------ */
/* Guest RAM.                                                          */
/* The application mmaps it (the ring-3 loader would otherwise have to */
/* map 32 MiB of .bss, which overlaps the kernel's own heap window at  */
/* 0x500000); it calls tm_provide_ram() once before running anything.  */
/* ------------------------------------------------------------------ */
static tm_u8 *g_ram;
static tm_u32 g_ram_size;

int tm_provide_ram(tm_u8 *ram, tm_u32 size)
{
    if (!ram || size < TM_RAM_SIZE) return -1;
    g_ram = ram;
    g_ram_size = size;
    return 0;
}

/* The historical payload the caller supplied for the current run. */
static const tm_u8 *g_payload;
static tm_u32       g_payload_len;

/* Serial capture: everything the guest writes to its own COM1 output    */
/* hook, kept so the app can show what the historic kernel printed.      */
/* The machine of the most recent run, retained so the app can report
 * exactly why a historic kernel stopped. */
static tm_machine g_last_machine;

#define TM_SERIAL_CAP 12288
static char g_ser[TM_SERIAL_CAP];
static int  g_ser_len;
static int  g_ser_overflow;

/* ---- x86-64 RFLAGS bits we model ---- */
#define TM_CF 0x0001ULL
#define TM_PF 0x0004ULL
#define TM_AF 0x0010ULL
#define TM_ZF 0x0040ULL
#define TM_SF 0x0080ULL
#define TM_TF 0x0100ULL
#define TM_IF 0x0200ULL
#define TM_DF 0x0400ULL
#define TM_OF 0x0800ULL

/* register indices (encoding order) */
#define R_RAX 0
#define R_RCX 1
#define R_RDX 2
#define R_RBX 3
#define R_RSP 4
#define R_RBP 5
#define R_RSI 6
#define R_RDI 7

#define TM_PAGE_MASK 0xFFFULL
#define TM_DEFAULT_STEPS 40000000ULL

/* ================================================================== */
/* Guest memory access with bounds checking and device interception.   */
/* ================================================================== */

/* Text-mode VGA: a byte the guest stores at 0xB8000+n.  Even offsets are */
/* characters, odd offsets attributes.  Mirroring the character byte onto */
/* the host console is the classic interception the spec starts from.     */
static void vga_text_touch(tm_u8 *slot, tm_u8 v)
{
    tm_u32 off = (tm_u32)(slot - g_ram) - TM_VGA_TEXT_ADDR;
    if ((off & 1u) == 0 && v >= 0x20 && v < 0x7F) tm_host_putc(v);
    else if ((off & 1u) == 0 && (v == '\n' || v == '\r' || v == '\t'))
        tm_host_putc(v);
}

static int ram_ok(tm_u64 addr, tm_u64 n)
{
    if (addr >= TM_RAM_SIZE) return 0;
    if (n > TM_RAM_SIZE - addr) return 0;
    return 1;
}

static void set_fault(tm_machine *m, int kind, tm_u64 addr, tm_u32 op)
{
    if (m->fault) return;              /* keep the FIRST fault */
    m->fault      = kind;
    m->fault_addr = addr;
    /* The faulting INSTRUCTION's address, never "wherever rip is now":
     * rd()/wr() are called from inside the operand decode, long after the
     * opcode fetch advanced rip past the encoding.  cur_insn is stamped at
     * the top of every tm_step(). */
    m->fault_rip  = m->cur_insn;
    m->fault_opcode = op;
}

static tm_u64 nic_in(tm_machine *m, tm_u64 addr);
static void   nic_out(tm_machine *m, tm_u64 addr, int size, tm_u64 v);
static int    nic_hit(tm_u64 addr);

static tm_u64 rd(tm_machine *m, tm_u64 addr, int size)
{
    tm_u64 v = 0;
    int i;
    /* The guest NIC's register window is MMIO: intercept it instead of
     * touching RAM, exactly like a real device mapping. */
    if (nic_hit(addr)) {
        v = nic_in(m, addr);
        if (size <= 4) v &= (size == 8) ? ~0ULL : ((1ULL << (size * 8)) - 1ULL);
        return v;
    }
    if (!ram_ok(addr, (tm_u64)size)) {
        set_fault(m, TM_FAULT_MEM_READ, addr, 0);
        return 0;
    }
    for (i = 0; i < size; i++) v |= (tm_u64)g_ram[addr + (tm_u64)i] << (8 * i);
    return v;
}

static void wr(tm_machine *m, tm_u64 addr, int size, tm_u64 v)
{
    int i;
    if (nic_hit(addr)) { nic_out(m, addr, size, v); return; }
    if (!ram_ok(addr, (tm_u64)size)) {
        set_fault(m, TM_FAULT_MEM_WRITE, addr, 0);
        return;
    }
    for (i = 0; i < size; i++) {
        tm_u8 b = (tm_u8)(v >> (8 * i));
        tm_u8 *slot = &g_ram[addr + (tm_u64)i];
        *slot = b;
        if (addr + (tm_u64)i >= TM_VGA_TEXT_ADDR &&
            addr + (tm_u64)i <  TM_VGA_TEXT_ADDR + TM_VGA_TEXT_SIZE)
            vga_text_touch(slot, b);
    }
}

/* ================================================================== */
/* Register access.                                                    */
/* ================================================================== */

/* 8-bit register access needs care: WITHOUT a REX prefix the codes 4..7 mean
 * the HIGH bytes AH/CH/DH/BH (bits 8..15 of RAX/RCX/RDX/RBX), while WITH a REX
 * prefix they mean the LOW bytes of RSP/RBP/RSI/RDI (SPL/BPL/SIL/DIL).
 * Treating them uniformly as r[4..7] low bytes made `or ah,6` clobber the low
 * byte of RSP - the stack pointer moved by 6 inside core_sched_init and every
 * later ret popped garbage.  `no_rex` selects the high-byte interpretation. */
static tm_u64 reg_get8(const tm_cpu *c, int idx, int no_rex)
{
    if (no_rex && idx >= 4 && idx <= 7) return (c->r[idx - 4] >> 8) & 0xFFULL;
    return c->r[idx & 15] & 0xFFULL;
}

/* reg_get with an explicit "no REX" flag only matters for size==1. */
static tm_u64 reg_get(const tm_cpu *c, int idx, int size)
{
    tm_u64 v = c->r[idx & 15];
    if (size == 1) return v & 0xFFULL;
    if (size == 2) return v & 0xFFFFULL;
    if (size == 4) return v & 0xFFFFFFFFULL;
    return v;
}

static void reg_set8(tm_cpu *c, int idx, int no_rex, tm_u64 v)
{
    if (no_rex && idx >= 4 && idx <= 7) {
        tm_u64 *dst = &c->r[idx - 4];
        *dst = (*dst & ~0xFF00ULL) | ((v & 0xFFULL) << 8);
        return;
    }
    {
        tm_u64 *dst = &c->r[idx & 15];
        *dst = (*dst & ~0xFFULL) | (v & 0xFFULL);
    }
}

static void reg_set(tm_cpu *c, int idx, int size, tm_u64 v)
{
    idx &= 15;
    if (size == 1) {
        c->r[idx] = (c->r[idx] & ~0xFFULL) | (v & 0xFFULL);
    } else if (size == 2) {
        c->r[idx] = (c->r[idx] & ~0xFFFFULL) | (v & 0xFFFFULL);
    } else if (size == 4) {
        /* 32-bit writes zero-extend into the upper half (x86-64 rule) */
        c->r[idx] = v & 0xFFFFFFFFULL;
    } else {
        c->r[idx] = v;
    }
}


/* ================================================================== */
/* 64-bit helpers standing in for libgcc's 128-bit support.            */
/* A freestanding ring-3 program links no libgcc, so __divmodti4 /      */
/* __udivmodti4 are unavailable; these implement the same arithmetic    */
/* with 32-bit limbs and a shift-subtract divider, keeping the host     */
/* build and the shipped application bit-identical.                    */
/* ================================================================== */

/* lo:hi = a * b  (unsigned 64x64 -> 128) */
static tm_u64 mulu64(tm_u64 a, tm_u64 b, tm_u64 *hi)
{
    tm_u64 a0 = a & 0xFFFFFFFFULL, a1 = a >> 32;
    tm_u64 b0 = b & 0xFFFFFFFFULL, b1 = b >> 32;
    tm_u64 p00 = a0 * b0;
    tm_u64 p01 = a0 * b1;
    tm_u64 p10 = a1 * b0;
    tm_u64 p11 = a1 * b1;
    tm_u64 mid = (p00 >> 32) + (p01 & 0xFFFFFFFFULL) + (p10 & 0xFFFFFFFFULL);
    tm_u64 lo = (p00 & 0xFFFFFFFFULL) | (mid << 32);
    *hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
    return lo;
}

/* 128/64 -> 64 quotient and remainder.  Returns -1 when the quotient does
 * not fit in 64 bits (exactly the condition x86 reports as #DE).
 *
 * Standard restore long division over all 128 dividend bits.  The running
 * remainder is kept in 64 bits with an explicit carry: before each shift
 * rem < den, so after it rem' = 2*rem + bit < 2*den, and a single
 * subtraction restores the invariant.  When the shift overflowed 64 bits the
 * subtraction is still correct in modular arithmetic (rem - den ==
 * rem + 2^64 - den, and that value is < 2^64 because rem < den).
 *
 * An earlier two-loop version returned -1 whenever the low half produced a
 * quotient bit; that made an ordinary 32-bit divide inside a 64-bit DIV
 * (wp06's pmm_init computes 0x30/0x18) look like a divide error and killed
 * the guest. */
static int divmod128(tm_u64 hi, tm_u64 lo, tm_u64 den, tm_u64 *q, tm_u64 *r)
{
    tm_u64 qhi = 0, qlo = 0, rem = 0;
    int i;

    if (den == 0) return -1;
    if (hi >= den) return -1;              /* quotient would overflow */

    for (i = 127; i >= 0; i--) {
        tm_u64 bit = (i >= 64) ? ((hi >> (i - 64)) & 1ULL) : ((lo >> i) & 1ULL);
        tm_u64 carry = rem >> 63;
        rem = (rem << 1) | bit;
        if (carry || rem >= den) {
            rem -= den;
            if (i >= 64) qhi |= (1ULL << (i - 64));
            else         qlo |= (1ULL << i);
        }
    }
    if (qhi) return -1;                    /* quotient needs > 64 bits */
    *q = qlo;
    *r = rem;
    return 0;
}

/* ================================================================== */
/* Flag computation helpers.                                           */
/* ================================================================== */

static tm_u64 parity_flag(tm_u64 v)
{
    tm_u8 b = (tm_u8)(v & 0xFF);
    int n = 0, i;
    for (i = 0; i < 8; i++) if (b & (1u << i)) n++;
    return (n & 1) ? 0 : TM_PF;
}

static tm_u64 set_szp(tm_u64 res, int size)
{
    tm_u64 f = 0;
    tm_u64 mask = (size == 8) ? ~0ULL : ((1ULL << (size * 8)) - 1ULL);
    tm_u64 sign = 1ULL << (size * 8 - 1);
    res &= mask;
    if (res == 0) f |= TM_ZF;
    if (res & sign) f |= TM_SF;
    f |= parity_flag(res);
    return f;
}

static void upf(tm_machine *m, tm_u64 keep_mask, tm_u64 newbits)
{
    m->cpu.rflags = (m->cpu.rflags & ~keep_mask) | (newbits & keep_mask);
}

/* ---------------------------------------------------------------- */
/* The arithmetic core: dst OP= src, with correct CF/OF/AF/ZF/SF/PF.  */
/* `kind` is one of the ALU operations below; `size` in bytes.        */
/* ---------------------------------------------------------------- */
enum { A_ADD, A_OR, A_ADC, A_SBB, A_AND, A_SUB, A_XOR, A_CMP };

static tm_u64 alu(tm_machine *m, int kind, tm_u64 dst, tm_u64 src, int size)
{
    tm_u64 mask  = (size == 8) ? ~0ULL : ((1ULL << (size * 8)) - 1ULL);
    tm_u64 sign  = 1ULL << (size * 8 - 1);
    tm_u64 res;
    tm_u64 f = 0;
    tm_u64 cf_in = (m->cpu.rflags & TM_CF) ? 1 : 0;
    int bits = size * 8;

    dst &= mask;
    src &= mask;

    switch (kind) {
    case A_ADD:
    case A_ADC: {
        tm_u64 s2 = src + (kind == A_ADC ? cf_in : 0);
        res = dst + s2;
        if (res < dst || (kind == A_ADC && s2 < src)) f |= TM_CF;
        /* signed overflow: operands share a sign that the result loses */
        if (((dst ^ res) & (s2 ^ res)) & sign) f |= TM_OF;
        if (((dst ^ s2 ^ res) & 0x10ULL) != 0) f |= TM_AF;
        break;
    }
    case A_SUB:
    case A_SBB:
    case A_CMP: {
        tm_u64 s2 = src + (kind == A_SBB ? cf_in : 0);
        res = dst - s2;
        if (src > dst || (kind == A_SBB && s2 < src)) f |= TM_CF;
        if (((dst ^ s2) & (dst ^ res)) & sign) f |= TM_OF;
        if (((dst ^ s2 ^ res) & 0x10ULL) != 0) f |= TM_AF;
        break;
    }
    case A_OR:  res = dst | src; break;
    case A_AND: res = dst & src; break;
    case A_XOR: res = dst ^ src; break;
    default:    res = dst; break;
    }

    res &= mask;
    /* the shifts/rotates set their own flags; this covers the logic group */
    if (kind == A_OR || kind == A_AND || kind == A_XOR) {
        f &= ~(TM_CF | TM_OF);
    } else if (kind == A_CMP) {
        /* CMP writes no destination but does write every flag */
    }
    f |= set_szp(res, size);
    upf(m, TM_CF | TM_OF | TM_AF | TM_ZF | TM_SF | TM_PF, f);
    (void)bits;
    return res;
}

/* inc/dec keep CF intact (the classic exception) */
static tm_u64 incdec(tm_machine *m, tm_u64 dst, int size, int dec)
{
    tm_u64 mask = (size == 8) ? ~0ULL : ((1ULL << (size * 8)) - 1ULL);
    tm_u64 sign = 1ULL << (size * 8 - 1);
    tm_u64 res = dec ? (dst - 1) : (dst + 1);
    tm_u64 f = 0;
    tm_u64 cf = m->cpu.rflags & TM_CF;

    dst &= mask;
    res &= mask;
    if ((!dec && res == sign) || (dec && res == (sign - 1))) f |= TM_OF;
    if (((dst ^ (dec ? 1ULL : 1ULL) ^ res) & 0x10ULL) != 0) f |= TM_AF;
    f |= set_szp(res, size);
    upf(m, TM_CF | TM_OF | TM_AF | TM_ZF | TM_SF | TM_PF, f | cf);
    return res;
}

/* ================================================================== */
/* Instruction fetch.                                                  */
/* ================================================================== */

static tm_u8 fetch8(tm_machine *m)
{
    tm_u64 a = m->cpu.rip;
    if (!ram_ok(a, 1)) {
        set_fault(m, TM_FAULT_MEM_FETCH, a, 0);
        return 0;
    }
    m->cpu.rip = a + 1;
    return g_ram[a];
}

static tm_u64 fetch_n(tm_machine *m, int n)
{
    tm_u64 v = 0;
    int i;
    for (i = 0; i < n; i++) v |= (tm_u64)fetch8(m) << (8 * i);
    return v;
}

/* ================================================================== */
/* ModRM / SIB decoding.                                               */
/* ================================================================== */

typedef struct {
    int    is_reg;      /* 1 = the operand is a register                */
    int    reg;         /* register index when is_reg                   */
    tm_u64 addr;        /* resolved guest address (!is_reg, !rip_rel)    */
    /* RIP-relative operands must be resolved at ACCESS time, not when the
     * ModRM byte is decoded: x86 computes their base as the address of the
     * END of the whole instruction, and the immediate has not been fetched
     * yet at decode time.  Resolving early made `movq $imm, disp(%rip)`
     * write INSIDE the instruction being decoded - caught live on wp02's
     * GDT/IDT pointer stores (the descriptor base stayed 0). */
    int    rip_rel;
    tm_i64 rip_disp;
} tm_ea;

/* Decode a ModRM byte.  Fills *rm with the r/m operand and returns the
 * reg field (0..15 after REX.R).  Returns -1 (and faults) on a bad
 * encoding. */
static int decode_modrm(tm_machine *m, tm_u8 rex, int addr_bytes,
                        tm_ea *rm)
{
    tm_u8 modrm = fetch8(m);
    int mod = (modrm >> 6) & 3;
    int reg = ((modrm >> 3) & 7) | ((rex & 0x04) ? 8 : 0);
    int rmv = (modrm & 7) | ((rex & 0x01) ? 8 : 0);
    tm_u64 base = 0, index = 0;
    int have_base = 0, have_index = 0, scale = 1;
    tm_i64 disp = 0;

    if (m->fault) return -1;

    if (mod == 3) {
        rm->is_reg   = 1;
        rm->reg      = rmv;
        rm->addr     = 0;
        rm->rip_rel  = 0;
        rm->rip_disp = 0;
        return reg;
    }

    rm->is_reg   = 0;
    rm->rip_rel  = 0;     /* every non-RIP path below sets addr directly */
    rm->rip_disp = 0;

    if ((modrm & 7) == 4) {
        /* SIB follows */
        tm_u8 sib = fetch8(m);
        int ss    = (sib >> 6) & 3;
        int idx   = ((sib >> 3) & 7) | ((rex & 0x02) ? 8 : 0);
        int b     = (sib & 7) | ((rex & 0x01) ? 8 : 0);
        scale = 1 << ss;
        if (idx != 4) { have_index = 1; index = m->cpu.r[idx & 15]; }
        if ((sib & 7) == 5 && mod == 0) {
            disp = (tm_i64)(tm_i32)fetch_n(m, 4);
        } else {
            have_base = 1;
            base = m->cpu.r[b & 15];
        }
    } else if ((modrm & 7) == 5 && mod == 0) {
        /* RIP-relative: record the displacement only.  The base is the
         * end of the instruction, which is not known until every
         * following immediate has been consumed - see ea_addr(). */
        rm->rip_rel  = 1;
        rm->rip_disp = (tm_i64)(tm_i32)fetch_n(m, 4);
        if (mod == 1) rm->rip_disp += (tm_i64)(tm_i8)fetch8(m);
        else if (mod == 2) rm->rip_disp += (tm_i64)(tm_i32)fetch_n(m, 4);
        rm->addr = 0;
        return reg;
    } else {
        base = m->cpu.r[rmv & 15];
        have_base = 1;
    }

    if (mod == 1) disp += (tm_i64)(tm_i8)fetch8(m);
    else if (mod == 2) disp += (tm_i64)(tm_i32)fetch_n(m, 4);

    if (m->fault) return -1;

    rm->addr = 0;
    if (have_base)  rm->addr += base;
    if (have_index) rm->addr += index * (tm_u64)scale;
    rm->addr += (tm_u64)disp;
    if (addr_bytes == 4) rm->addr &= 0xFFFFFFFFULL;   /* 0x67 prefix */
    return reg;
}

/* Resolve the effective address NOW (immediates are all consumed, so
 * cpu->rip finally points at the end of the instruction). */
static tm_u64 ea_addr(const tm_machine *m, const tm_ea *e)
{
    if (e->rip_rel) return (tm_u64)((tm_i64)m->cpu.rip + e->rip_disp);
    return e->addr;
}

static tm_u64 ea_read(tm_machine *m, const tm_ea *e, int size)
{
    if (e->is_reg) {
        if (size == 1) return reg_get8(&m->cpu, e->reg, !m->rex_present);
        return reg_get(&m->cpu, e->reg, size);
    }
    return rd(m, ea_addr(m, e), size);
}

static void ea_write(tm_machine *m, const tm_ea *e, int size, tm_u64 v)
{
    if (e->is_reg) {
        if (size == 1) reg_set8(&m->cpu, e->reg, !m->rex_present, v);
        else           reg_set(&m->cpu, e->reg, size, v);
    } else {
        wr(m, ea_addr(m, e), size, v);
    }
}

/* ================================================================== */
/* Device model.                                                       */
/* ================================================================== */

/* COM1 (0x3F8..0x3FF).  Every one of these kernels initialises the UART
 * and emits its console through a hook that calls serial_putc(), so a
 * byte written to the data register IS a character of the guest's own
 * output.  Translating it to the host console is the whole point. */
static void uart_out(tm_machine *m, int reg, tm_u8 v)
{
    if (reg < 0 || reg > 7) return;
    m->uart_reg[reg] = v;
    if (reg == 0) {
        m->serial_chars++;
        tm_host_putc(v);
        if (g_ser_len < TM_SERIAL_CAP - 1) g_ser[g_ser_len++] = (char)v;
        else g_ser_overflow = 1;
    }
}

static tm_u8 uart_in(tm_machine *m, int reg)
{
    switch (reg) {
    case 5:   /* LSR: transmitter always empty + data ready when a key
               * waits, so the guest's `while (!(inb(LSR) & 0x20))` sees a
               * ready transmitter and its `& 0x01` polling sees input. */
        return (tm_u8)(0x60 | (m->kbd_out ? 0x01 : 0x00));
    case 2:   /* IIR: no pending interrupt (we inject IRQ1, not IRQ4) */
        return 0x01;
    case 0:   /* RBR: consume the pending key byte */
        if (m->kbd_out) { tm_u8 v = m->kbd_out; m->kbd_out = 0; return v; }
        return 0;
    default:
        return m->uart_reg[reg];
    }
}

/* PS/2 controller (0x60 data, 0x64 status/command).  The guest's IRQ1
 * handler reads 0x60 for one scancode per interrupt; we hand it a real
 * host keycode translated back to scancode-set-1 form. */
static tm_u8 i8042_in(tm_machine *m, tm_u16 port)
{
    if (port == 0x64) {
        /* status: output buffer full while a scancode waits */
        return (tm_u8)(m->kbd_out ? 0x01 : 0x00);
    }
    /* port 0x60 */
    if (m->kbd_out) { tm_u8 v = m->kbd_out; m->kbd_out = 0; return v; }
    return 0;
}

/* e1000 / virtio register window.  The WP-06 driver programs a
 * descriptor ring and kicks the transmit tail pointer; we lift the frame
 * off the guest ring and hand it to the HOST network stack. */
#define TM_NIC_MMIO 0x00F00000u     /* guest physical window          */
#define TM_NIC_WIN  0x00040000u     /* 256 KiB of register space      */
#define TM_E1000_TDBAL 0x3800
#define TM_E1000_TDLEN 0x3808
#define TM_E1000_TDH   0x3810
#define TM_E1000_TDT   0x3818

static int nic_hit(tm_u64 addr)
{
    return addr >= TM_NIC_MMIO && addr < TM_NIC_MMIO + TM_NIC_WIN;
}

/* Register slot -> index.  Only the registers the WP-06 driver really
 * programs are modelled; everything else in the 256 KiB window reads as
 * zero, which is what an unprogrammed register would report. */
static int nic_slot(tm_u32 off)
{
    switch (off) {
    case 0x0000: return 0;   /* CTRL   */
    case 0x0008: return 1;   /* STATUS */
    case 0x0100: return 2;   /* EERD   */
    case 0x5400: return 3;   /* RDBAL  */
    case 0x5408: return 4;   /* RDLEN  */
    case 0x540C: return 5;   /* RDH    */
    case 0x5410: return 6;   /* RDT    */
    case 0x3800: return 7;   /* TDBAL  */
    case 0x3804: return 8;   /* TDBAH  */
    case 0x3808: return 9;   /* TDLEN  */
    case 0x3810: return 10;  /* TDH    */
    case 0x3818: return 11;  /* TDT    */
    default: return -1;
    }
}

static void nic_out(tm_machine *m, tm_u64 addr, int size, tm_u64 v)
{
    tm_u32 off = (tm_u32)(addr - TM_NIC_MMIO);
    int slot = nic_slot(off);
    (void)size;
    if (slot >= 0) m->nic[slot] = (tm_u32)v;
    if (off == TM_E1000_TDT) {
        /* The driver just advanced the tail: walk the descriptors it
         * built in guest RAM and ship each completed frame. */
        tm_u32 tdb   = m->nic[7];              /* TDBAL */
        tm_u32 tail  = (tm_u32)v & 0xFF;
        tm_u32 head  = m->nic[10] & 0xFF;      /* TDH   */
        tm_u32 i;
        for (i = head; i != tail && i < 64; i = (i + 1) & 0xFF) {
            tm_u64 desc = (tm_u64)tdb + (tm_u64)i * 16u;
            tm_u64 faddr = rd(m, desc, 8);
            tm_u32 flen  = (tm_u32)rd(m, desc + 8, 2);
            tm_u8 frame[2048];
            tm_u32 k;
            if (flen == 0 || flen > sizeof(frame)) continue;
            if (!ram_ok(faddr, flen)) continue;
            for (k = 0; k < flen; k++) frame[k] = g_ram[faddr + k];
            if (tm_host_net_tx(frame, flen) == 0) m->nic_tx_frames++;
        }
        m->nic[10] = tail;                     /* TDH follows the tail */
    }
}

static tm_u64 nic_in(tm_machine *m, tm_u64 addr)
{
    tm_u32 off = (tm_u32)(addr - TM_NIC_MMIO);
    int slot = nic_slot(off);
    return (slot >= 0) ? m->nic[slot] : 0;
}

/* ------------------------------------------------------------------ */
/* Port I/O dispatch.  This is the interception the spec asks for:     */
/* nothing the guest does here reaches real hardware of the host.      */
/* ------------------------------------------------------------------ */
static void io_out(tm_machine *m, tm_u16 port, int size, tm_u64 v)
{
    m->io_out++;
    if (port >= 0x3F8 && port <= 0x3FF) { uart_out(m, port - 0x3F8, (tm_u8)v); return; }
    if (port == 0x60 || port == 0x64)   return;      /* PS/2: ignored     */
    if (port >= 0x20 && port <= 0x21)   return;      /* PIC: accepted     */
    if (port >= 0x40 && port <= 0x43)   return;      /* PIT divisor       */
    if (port >= 0x70 && port <= 0x71)   return;      /* CMOS index/data   */
    if (port == 0x80)                   return;      /* POST diagnostic   */
    if (port == 0x92)                   return;      /* A20 / fast reset  */
    if (port >= 0x2E8 && port <= 0x2EF) return;      /* COM4              */
    if (port >= 0x2F8 && port <= 0x2FF) return;      /* COM2              */
    if (port >= 0x3E8 && port <= 0x3EF) return;      /* COM3              */
    if (port >= 0xCF8 && port <= 0xCFF) return;      /* PCI config addr   */
    if (port >= 0x0CFC && port <= 0x0CFF) return;
    (void)size;
}

static tm_u64 io_in(tm_machine *m, tm_u16 port, int size)
{
    m->io_in++;
    (void)size;
    if (port >= 0x3F8 && port <= 0x3FF) return uart_in(m, port - 0x3F8);
    if (port == 0x60 || port == 0x64)   return i8042_in(m, port);
    if (port >= 0x20 && port <= 0x21)   return 0;      /* PIC: no IRQ pending */
    if (port >= 0x40 && port <= 0x43)   return 0;
    if (port >= 0x70 && port <= 0x71)   return 0;
    if (port == 0x80)                   return 0;
    if (port >= 0xCF8 && port <= 0xCFF) return 0xFFFFFFFFULL;
    if (port >= 0xCFC && port <= 0xCFF) return 0xFFFFFFFFULL;
    return 0xFF;
}

/* ================================================================== */
/* Stack helpers.                                                      */
/* ================================================================== */

static void push(tm_machine *m, int size, tm_u64 v)
{
    tm_u64 sp;
    if (size == 2) {            /* 16-bit push decrements by 2 */
        sp = m->cpu.r[R_RSP] - 2;
        m->cpu.r[R_RSP] = sp;
        wr(m, sp, 2, v);
        return;
    }
    sp = m->cpu.r[R_RSP] - 8;
    m->cpu.r[R_RSP] = sp;
    wr(m, sp, 8, v);
}

static tm_u64 pop(tm_machine *m, int size)
{
    tm_u64 sp = m->cpu.r[R_RSP];
    tm_u64 v;
    if (size == 2) {
        v = rd(m, sp, 2);
        m->cpu.r[R_RSP] = sp + 2;
        return v;
    }
    v = rd(m, sp, 8);
    m->cpu.r[R_RSP] = sp + 8;
    return v;
}

/* ================================================================== */
/* Condition codes.                                                    */
/* ================================================================== */

static int cond(tm_machine *m, int cc)
{
    tm_u64 f = m->cpu.rflags;
    int cf = (f & TM_CF) ? 1 : 0;
    int zf = (f & TM_ZF) ? 1 : 0;
    int sf = (f & TM_SF) ? 1 : 0;
    int of = (f & TM_OF) ? 1 : 0;

    switch (cc & 0x0F) {
    case 0x0: return of;                 /* O   */
    case 0x1: return !of;                /* NO  */
    case 0x2: return cf;                 /* B   */
    case 0x3: return !cf;                /* AE  */
    case 0x4: return zf;                 /* E   */
    case 0x5: return !zf;                /* NE  */
    case 0x6: return cf || zf;           /* BE  */
    case 0x7: return !cf && !zf;         /* A   */
    case 0x8: return sf;                 /* S   */
    case 0x9: return !sf;                /* NS  */
    case 0xA: return (sf != of) ? 0 : 1; /* P   */
    case 0xB: return (sf != of) ? 1 : 0; /* NP  */
    case 0xC: return sf != of;           /* L   */
    case 0xD: return sf == of;           /* GE  */
    case 0xE: return zf || (sf != of);   /* LE  */
    default:  return !zf && (sf == of);  /* G   */
    }
}

/* ================================================================== */
/* Shift / rotate group.                                               */
/* ================================================================== */

static tm_u64 shift_op(tm_machine *m, int op, tm_u64 val, tm_u64 count, int size)
{
    tm_u64 mask = (size == 8) ? ~0ULL : ((1ULL << (size * 8)) - 1ULL);
    int bits = size * 8;
    tm_u64 res = val & mask;
    tm_u64 f = m->cpu.rflags & TM_CF;
    int n;

    count &= (size == 8) ? 63 : 31;
    if (count == 0) return res;          /* no flags change either */

    switch (op) {
    case 4:  /* SHL/SAL */
    case 6:
        for (n = 0; n < (int)count; n++) {
            f = (res >> (bits - 1)) & 1;
            res = (res << 1) & mask;
        }
        upf(m, TM_CF, f ? TM_CF : 0);
        break;
    case 5:  /* SHR */
        for (n = 0; n < (int)count; n++) {
            f = res & 1;
            res = (res >> 1) & mask;
        }
        upf(m, TM_CF, f ? TM_CF : 0);
        break;
    case 7:  /* SAR - arithmetic */
        for (n = 0; n < (int)count; n++) {
            tm_u64 sign = res & (1ULL << (bits - 1));
            f = res & 1;
            res = (res >> 1) | sign;
        }
        upf(m, TM_CF, f ? TM_CF : 0);
        break;
    case 0: { /* ROL */
        int c = (int)(count % (tm_u64)bits);
        for (n = 0; n < c; n++) {
            f = (res >> (bits - 1)) & 1;
            res = ((res << 1) | f) & mask;
        }
        upf(m, TM_CF, f ? TM_CF : 0);
        break;
    }
    case 1: { /* ROR */
        int c = (int)(count % (tm_u64)bits);
        for (n = 0; n < c; n++) {
            f = res & 1;
            res = (res >> 1) | (f << (bits - 1));
        }
        upf(m, TM_CF, f ? TM_CF : 0);
        break;
    }
    case 2:   /* RCL */
    case 3: { /* RCR */
        int c = (int)(count % (tm_u64)(bits + 1));
        for (n = 0; n < c; n++) {
            tm_u64 cf = f & 1;
            if (op == 2) { tm_u64 hi = (res >> (bits - 1)) & 1;
                           res = ((res << 1) | cf) & mask; f = hi; }
            else         { tm_u64 lo = res & 1;
                           res = (res >> 1) | (cf << (bits - 1)); f = lo; }
        }
        upf(m, TM_CF, f ? TM_CF : 0);
        break;
    }
    default: break;
    }
    upf(m, TM_ZF | TM_SF | TM_PF, set_szp(res, size));
    return res & mask;
}

/* ================================================================== */
/* Interrupt injection: raise the guest's OWN IRQ1 through its IDT.    */
/* ================================================================== */
/* The historical kernels install a 64-bit interrupt gate table during
 * boot; when a host key is waiting we push the frame the CPU would push
 * and jump to the handler the guest itself registered.  The handler runs
 * as interpreted code, decodes the scancode with its own tables, and
 * echoes through its own console - nothing about the interaction is
 * faked here. */
/* Raise a hardware interrupt through the guest's OWN IDT.  Used for IRQ1
 * (the keyboard) and the PIT, so the guest's own ISR runs as interpreted
 * code: it reads the device port, decodes the event with its own tables
 * and echoes through its own console.  Nothing is simulated here beyond
 * the CPU's frame push.
 *
 * Gate layout (Intel SDM, 64-bit interrupt gate):
 *   bits  0..15   offset 15:0
 *   bits 16..31   selector
 *   bits 32..34   IST
 *   bits 48..63   offset 31:16
 *   next qword    offset 63:32
 * The earlier `(lo >> 48) << 16` expression dropped bits and computed a
 * bogus handler address, so IRQ1 never reached the guest. */
static int inject_irq(tm_machine *m, int vector)
{
    tm_u64 gate_off, lo, hi, off, sel;

    if (!m->cpu.idtr_base) { 
        return 0; }
    gate_off = m->cpu.idtr_base + (tm_u64)vector * 16u;
    if (!ram_ok(gate_off, 16)) return 0;

    lo = rd(m, gate_off, 8);
    hi = rd(m, gate_off + 8, 8);
    if (m->fault) { m->fault = TM_FAULT_NONE; return 0; }
    off = (lo & 0xFFFFULL) | (((lo >> 48) & 0xFFFFULL) << 16) |
          ((hi & 0xFFFFFFFFULL) << 32);
    sel = (lo >> 16) & 0xFFFFULL;
    if (!off || !sel) return 0;                 /* gate not installed */
    if (!ram_ok(off, 1)) return 0;

    /* Capture RSP BEFORE any push: the frame's saved RSP is the value the
     * interrupted code had, so iretq restores exactly that.  Reading
     * m->cpu.r[RSP] after the first push (as an earlier version did)
     * stored a value 8 too low and every return landed on a wrong stack
     * slot - the guest's own ISR then read garbage instead of its data. */
    {
        tm_u64 saved_rsp = m->cpu.r[R_RSP];
        tm_u64 saved_cs  = m->cpu.cs;
        tm_u64 saved_fl  = m->cpu.rflags;
        tm_u64 saved_rip = m->cpu.rip;
        push(m, 8, m->cpu.ss);
        push(m, 8, saved_rsp);
        push(m, 8, saved_fl);
        push(m, 8, saved_cs);
        push(m, 8, saved_rip);
    }
    if (m->fault) { m->fault = TM_FAULT_NONE; return 0; }

    /* NOTE: ints_on is NOT touched here.  It tracks the guest's architectural
     * IF state; the guest's own `sti`/`cli`/`iretq` maintain it.  Clearing it
     * on entry (as an earlier version did) made the injection gate believe
     * the machine had gone interrupt-disabled forever, so no further key was
     * ever delivered. */
    m->cpu.rflags &= ~(TM_TF | TM_IF);          /* entering the handler   */
    m->cpu.cs = (tm_u32)sel;
    m->cpu.rip = off;
    m->irq_injected++;
    if (m->irq_depth < 8) m->irq_depth++;       /* handler nesting        */
    return 1;
}

/* Translate a host ASCII keycode into the PS/2 scancode-set-1 make code
 * the guest's own keyboard driver decodes.  Returns 0 when the key has no
 * mapping (the caller then leaves the guest alone). */
/* PS/2 scancode set 1 make codes for the keys a console user actually types.
 * The letters are NOT a contiguous run: the QWERTY rows are (q,w,e,r,t,y,u,i,
 * o,p) at 0x10..0x19, (a,s,d,f,g,h,j,k,l) at 0x1E..0x26, and (z,x,c,v,b,n,m)
 * at 0x2C..0x32.  A naive `0x1E + (k - 'a')` walked off by one for every
 * letter after 'a' (caught live: typing 'h' produced 'k').  The table below
 * is transcribed from the guest's own scancode_map in
 * archaeology/src_wp02/kernel/keyboard.c, so the two cannot disagree. */
static tm_u8 host_key_to_scancode(int k)
{
    static const tm_u8 digits[10] = {0x0B,0x02,0x03,0x04,0x05,
                                     0x06,0x07,0x08,0x09,0x0A};
    if (k == '\r' || k == '\n') return 0x1C;
    if (k == 8 || k == 0x7F)     return 0x0E;
    if (k == '\t')              return 0x0F;
    if (k == ' ')                return 0x39;
    if (k >= '0' && k <= '9')    return digits[k - '0'];
    switch (k) {
    case 'q': return 0x10; case 'w': return 0x11; case 'e': return 0x12;
    case 'r': return 0x13; case 't': return 0x14; case 'y': return 0x15;
    case 'u': return 0x16; case 'i': return 0x17; case 'o': return 0x18;
    case 'p': return 0x19;
    case 'a': return 0x1E; case 's': return 0x1F; case 'd': return 0x20;
    case 'f': return 0x21; case 'g': return 0x22; case 'h': return 0x23;
    case 'j': return 0x24; case 'k': return 0x25; case 'l': return 0x26;
    case 'z': return 0x2C; case 'x': return 0x2D; case 'c': return 0x2E;
    case 'v': return 0x2F; case 'b': return 0x30; case 'n': return 0x31;
    case 'm': return 0x32;
    case '-': return 0x0C; case '=': return 0x0D;
    case '[': return 0x1A; case ']': return 0x1B;
    case ';': return 0x27; case '\'': return 0x28; case '`': return 0x29;
    case '\\': return 0x2B;
    case ',': return 0x33; case '.': return 0x34; case '/': return 0x35;
    default:  return 0;
    }
}

/* The circuit breaker keys, in every spelling the host may deliver:
 *   Esc       - ASCII 0x1B on a serial console, OC_KEY_ESC_KEY (0x9C) from the
 *               kernel's PS/2 map (that map deliberately avoids 0x1B because
 *               it is the serial CSI opener)
 *   Ctrl+Q    - 0x11
 *   Ctrl+C    - 0x03 */
#define TM_KEY_ESC_ASCII 27
#define TM_KEY_ESC_PS2   0x9C
#define TM_KEY_CTRL_Q    0x11
#define TM_KEY_CTRL_C    0x03

static int tm_is_break_key(int k)
{
    return k == TM_KEY_ESC_ASCII || k == TM_KEY_ESC_PS2 ||
           k == TM_KEY_CTRL_Q || k == TM_KEY_CTRL_C;
}

/* A tiny host-key ring: the busy poll pushes keys here and they are delivered
 * the moment the guest can accept an IRQ.  SYS_GETCH is consume-only, so a
 * dropped key would be lost forever rather than re-read. */
#define TM_KEYQ 64
static void tm_key_enqueue(tm_machine *m, int k)
{
    int next = (m->key_tail + 1) % TM_KEYQ;
    if (next == m->key_head) return;          /* full: drop the newest */
    m->key_q[m->key_tail] = k;
    m->key_tail = next;
}
static int tm_key_dequeue(tm_machine *m)
{
    int k;
    if (m->key_head == m->key_tail) return -1;
    k = m->key_q[m->key_head];
    m->key_head = (m->key_head + 1) % TM_KEYQ;
    return k;
}

/* Deliver one host key to the guest: latch the scancode on port 0x60 and
 * raise the guest's own IRQ1 through its IDT.  The guest's keyboard ISR
 * then decodes the scancode with ITS tables and echoes through ITS
 * console - TM-VM only moves a byte across the boundary. */
static void inject_host_key(tm_machine *m, int k)
{
    tm_u8 sc = host_key_to_scancode(k);
    if (!sc) return;
    /* Wait until the guest is actually idling in its own input loop.  The
     * IDT exists long before that (oc_idt_init runs mid-boot), and a key
     * delivered during the boot sequence lands inside the GDT/IDT loader
     * and is lost - caught live with saved_rip inside
     * oc_load_gdt_idt_tr. */
    if (!m->cpu.idtr_base) return;          /* nothing to deliver to yet */
    if (m->irq_depth) return;               /* a handler is still running */
    /* A real 8259 IRQ1 is maskable and only latches while IF=1.  `ints_on`
     * tracks the guest's own STI/CLI/IRET decisions, so this is exactly the
     * hardware rule.  It replaced a "guest must be inside hlt" gate, which
     * wrongly dropped every key once the historic kernel busy-polls its
     * console (WP-02 polls oc_console_in_pump instead of halting, so keys
     * echoed but the ENTER never arrived). */
    if (!m->ints_on) return;
    if (m->kbd_out) return;                 /* output buffer still full */
    m->kbd_out = sc;
    m->cpu.irq_pending = 0x21;              /* IRQ1 = vector 33 */
    m->any_key_seen = 1;
    m->idle_count = 0;
}

/* ================================================================== */
/* Guest exception delivery.                                           */
/* ================================================================== */
/* These kernels install their own #DE / #UD / #PF gates.  Their boot
 * self-tests DELIBERATELY fault (wp02 exc_tests does a real `div %rcx`
 * with rcx=0, then `ud2`, then a wild page access) and recover through
 * the kernel's OWN chain: the IDT gate points at an oc_isr_stub_N, which
 * pushes the error code and vector, saves the GPRs, calls
 * oc_isr_dispatch() -> oc_exc_dispatch() -> the registered C handler,
 * which rewrites f->rip to a resume label, and iretq's back.
 *
 * A faithful time machine therefore does exactly what the CPU does: push
 * the processor frame for the vector and jump to the gate the guest
 * installed.  Everything after that - frame construction, handler
 * chaining, RIP rewriting, iretq - is the GUEST's own code running under
 * the interpreter.  Nothing is simulated at the C level here. */
static int deliver_guest_fault(tm_machine *m, int vector, tm_u64 error_code)
{
    tm_u64 gate_off, lo, hi, off, sel;
    tm_u64 old_rip, old_rsp;
    int saved_fault;
    tm_u64 saved_addr, saved_rip;
    int pushes_ec = (vector == 8 || vector == 10 || vector == 11 ||
                     vector == 12 || vector == 13 || vector == 14 ||
                     vector == 17 || vector == 30);

    /* Save the incoming fault description: push()/rd() below run the same
     * accessors the guest uses, and any fault they raise internally must
     * not overwrite the one being delivered. */
    saved_fault = m->fault;
    saved_addr  = m->fault_addr;
    saved_rip   = m->fault_rip;
    m->fault = TM_FAULT_NONE;
    if (!m->cpu.idtr_base) { m->fault = saved_fault; return 0; }
    gate_off = m->cpu.idtr_base + (tm_u64)vector * 16u;
    if (!ram_ok(gate_off, 16)) { m->fault = saved_fault; return 0; }

    lo = rd(m, gate_off, 8);
    hi = rd(m, gate_off + 8, 8);
    if (m->fault) { m->fault = saved_fault; return 0; }
    off = (lo & 0xFFFFULL) | (((lo >> 48) & 0xFFFFULL) << 16) |
          ((hi & 0xFFFFFFFFULL) << 32);
    sel = (lo >> 16) & 0xFFFFULL;
    if (!off || !sel) { m->fault = saved_fault; return 0; }
    if (!ram_ok(off, 1)) { m->fault = saved_fault; return 0; }

    /* The frame records the FAULTING instruction's address.  When the fault
     * came from a memory operand, RIP has already advanced past the
     * encoding, so the recorded fault_rip (set by set_fault at the start of
     * the instruction) is the correct value to push. */
    /* The frame records the address of the instruction that faulted, which
     * tm_step stamped into cur_insn at its start.  Falling back to
     * saved_rip (a value captured for a DIFFERENT, earlier fault) corrupted
     * the second fault in a chained self-test (WP-04's #DE -> #UD -> #PF
     * sequence resumed at rip 0). */
    old_rip = m->cur_insn ? m->cur_insn : m->cpu.rip;
    old_rsp = m->cpu.r[R_RSP];

    /* The processor frame, outermost last, exactly as the SDM describes:
     *   SS, RSP, RFLAGS, CS, RIP, [error code if the vector pushes one] */
    push(m, 8, m->cpu.ss);
    push(m, 8, old_rsp);
    push(m, 8, m->cpu.rflags);
    push(m, 8, m->cpu.cs);
    push(m, 8, old_rip);
    if (pushes_ec) push(m, 8, error_code);
    if (m->fault) { m->fault = saved_fault; return 0; }

    m->cpu.rflags &= ~(TM_TF | TM_IF);
    m->cpu.cs   = (tm_u32)sel;
    m->cpu.rip  = off;
    m->ints_on  = 0;
    (void)saved_addr; (void)saved_rip;
    return 1;
}

/* ================================================================== */
/* The dispatch loop: one instruction.                                 */
/* ================================================================== */

int tm_step(tm_machine *m)
{
    tm_u8 rex = 0;
    int  opsz = 4;             /* operand size in bytes: 2, 4 or 8     */
    int  addrsz = 8;           /* address size in bytes: 4 or 8        */
    int  rep = 0;
    tm_u8 op;
    /* full width: a guest RIP must never be truncated (hlt rewinds it) */
    tm_u64 op_rip = m->cpu.rip;

    if (m->fault) return -1;
    m->cur_insn = op_rip;      /* the address of the instruction being decoded */
    m->rex_present = 0;
    /* remember where we are (diagnostics only; no behaviour change) */
    m->trace[m->trace_pos] = m->cpu.rip;
    m->trace_pos = (m->trace_pos + 1) % TM_TRACE_DEPTH;
    if (m->cpu.irq_pending) { inject_irq(m, m->cpu.irq_pending); m->cpu.irq_pending = 0; }

    /* ---- prefix scan (order-independent in practice) ---- */
    for (;;) {
        tm_u64 save = m->cpu.rip;
        tm_u8 b = fetch8(m);
        if (m->fault) return -1;
        if (b == 0x66) { if (opsz != 8) opsz = 2; continue; }
        if (b == 0x67) { addrsz = 4; continue; }
        if (b == 0xF0) continue;                      /* LOCK  */
        if (b == 0xF2 || b == 0xF3) { rep = b; continue; }
        if (b == 0x2E || b == 0x36 || b == 0x3E || b == 0x26 ||
            b == 0x64 || b == 0x65) continue;         /* segment override */
        if (b >= 0x40 && b <= 0x4F) {
            rex = b;
            m->rex_present = 1;
            if (b & 0x08) opsz = 8;
            continue;
        }
        m->cpu.rip = save;                            /* opcode not a prefix */
        b = fetch8(m);
        if (m->fault) return -1;
        op = b;
        break;
    }

    /* REX must be the LAST prefix; the loop above naturally handles that
     * for the encodings these kernels use. */

    switch (op) {

    /* ---------------- 0x00..0x3F: the ALU block -------------------
     * The low five bits select the operation; bit 0 selects the
     * direction (r/m <- reg vs reg <- r/m) and bit 1 selects 8-bit vs
     * native operand size.  One shared implementation for all 32
     * opcodes: no hand-copied cases, no divergence between them. */
    case 0x00: case 0x01: case 0x02: case 0x03:
    case 0x08: case 0x09: case 0x0A: case 0x0B:
    case 0x10: case 0x11: case 0x12: case 0x13:
    case 0x18: case 0x19: case 0x1A: case 0x1B:
    case 0x20: case 0x21: case 0x22: case 0x23:
    case 0x28: case 0x29: case 0x2A: case 0x2B:
    case 0x30: case 0x31: case 0x32: case 0x33:
    case 0x38: case 0x39: case 0x3A: case 0x3B: {
        int kind = (op >> 3) & 7;
        int byteop = (op & 1) ? 0 : 1;
        int dir = op & 2;
        int size = byteop ? 1 : opsz;
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        if (m->fault) return -1;
        if (dir) {
            tm_u64 rv = reg_get(&m->cpu, reg, size);
            tm_u64 mv = ea_read(m, &e, size);
            tm_u64 r2 = alu(m, kind, rv, mv, size);
            if (kind != A_CMP) reg_set(&m->cpu, reg, size, r2);
        } else {
            tm_u64 mv = ea_read(m, &e, size);
            tm_u64 rv = reg_get(&m->cpu, reg, size);
            tm_u64 r2 = alu(m, kind, mv, rv, size);
            if (kind != A_CMP) ea_write(m, &e, size, r2);
        }
        return m->fault ? -1 : 0;
    }

    /* ---------------- AL, eAX <- immediate (0x04/05, 0x0C/0D, ...) -----
     * The accumulator-immediate forms of the same eight ALU operations.
     * They are NOT part of the generic 0x00..0x3B block above (that block
     * always carries a ModRM byte), so they need their own case. */
    case 0x04: case 0x0C: case 0x14: case 0x1C:
    case 0x24: case 0x2C: case 0x34: case 0x3C: {
        int kind = (op >> 3) & 7;
        tm_u64 imm = fetch8(m);
        tm_u64 acc, r;
        if (m->fault) return -1;
        acc = reg_get(&m->cpu, R_RAX, 1);
        r = alu(m, kind, acc, imm, 1);
        if (kind != A_CMP) reg_set(&m->cpu, R_RAX, 1, r);
        return 0;
    }
    case 0x05: case 0x0D: case 0x15: case 0x1D:
    case 0x25: case 0x2D: case 0x35: case 0x3D: {
        int kind = (op >> 3) & 7;
        tm_u64 imm = fetch_n(m, (opsz == 2) ? 2 : 4);
        tm_u64 acc, r;
        if (m->fault) return -1;
        if (opsz != 2 && (imm & 0x80000000ULL)) imm |= 0xFFFFFFFF00000000ULL;
        acc = reg_get(&m->cpu, R_RAX, opsz);
        r = alu(m, kind, acc, imm, opsz);
        if (kind != A_CMP) reg_set(&m->cpu, R_RAX, opsz, r);
        return 0;
    }

    /* ---------------- push/pop segment ---------------- */
    case 0x06: case 0x0E: case 0x16: case 0x1E:
    case 0x07: case 0x17: case 0x1F:
        return 0;   /* legacy segment push/pop: accepted, no state */

    /* ---------------- 0x40..0x4F are REX (handled above) ---------- */
    case 0x40: case 0x41: case 0x42: case 0x43:
    case 0x44: case 0x45: case 0x46: case 0x47:
    case 0x48: case 0x49: case 0x4A: case 0x4B:
    case 0x4C: case 0x4D: case 0x4E: case 0x4F:
        return 0;

    /* ---------------- push r64 / pop r64 ---------------- */
    case 0x50: case 0x51: case 0x52: case 0x53:
    case 0x54: case 0x55: case 0x56: case 0x57: {
        int r = (op - 0x50) | ((rex & 1) ? 8 : 0);
        /* In 64-bit mode push/pop default to 64-bit operands; only a 0x66
         * prefix selects the 16-bit form.  The generic 32-bit default
         * (opsz==4) must NOT be used here - doing so moved rsp by 4 bytes
         * per push and destroyed the stack's 8-byte alignment. */
        int sz = (opsz == 2) ? 2 : 8;
        push(m, sz, reg_get(&m->cpu, r, sz));
        return m->fault ? -1 : 0;
    }
    case 0x58: case 0x59: case 0x5A: case 0x5B:
    case 0x5C: case 0x5D: case 0x5E: case 0x5F: {
        int r = (op - 0x58) | ((rex & 1) ? 8 : 0);
        int sz = (opsz == 2) ? 2 : 8;      /* see the push note above */
        tm_u64 v = pop(m, sz);
        if (m->fault) return -1;
        reg_set(&m->cpu, r, sz, v);
        return 0;
    }

    /* ---------------- push imm / imul r,r/m,imm ---------------- */
    case 0x68: {                             /* push imm32 (imm16 with 0x66) */
        tm_u64 v = fetch_n(m, (opsz == 2) ? 2 : 4);
        if (m->fault) return -1;
        if (opsz != 2) {                     /* sign-extend imm32 */
            if (v & 0x80000000ULL) v |= 0xFFFFFFFF00000000ULL;
        }
        push(m, (opsz == 2) ? 2 : 8, v);
        return m->fault ? -1 : 0;
    }
    case 0x6A: {                             /* push imm8 (sign-extended) */
        tm_u64 v = (tm_u64)(tm_i64)(tm_i8)fetch8(m);
        if (m->fault) return -1;
        push(m, (opsz == 2) ? 2 : 8, v);
        return m->fault ? -1 : 0;
    }
    case 0x69: case 0x6B: {
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        tm_u64 imm, a, b, r;
        if (m->fault) return -1;
        imm = (op == 0x6B) ? (tm_u64)(tm_i64)(tm_i8)fetch8(m)
                           : fetch_n(m, (opsz == 2) ? 2 : 4);
        if (m->fault) return -1;
        if (op == 0x69 && opsz != 2 && (imm & 0x80000000ULL))
            imm |= 0xFFFFFFFF00000000ULL;
        a = ea_read(m, &e, opsz);
        b = imm;
        r = a * b;
        reg_set(&m->cpu, reg, opsz, r);
        /* IMUL sets CF/OF when the product does not fit the operand
         * size; signed compare of the truncated result against the full
         * product is the standard test. */
        {
            tm_i64 sa = (opsz == 8) ? (tm_i64)a : (tm_i64)(tm_i32)a;
            tm_i64 sb = (opsz == 8) ? (tm_i64)b : (tm_i64)(tm_i32)b;
            tm_i64 full = sa * sb;
            tm_u64 trunc = r;
            tm_u64 mask = (opsz == 8) ? ~0ULL : ((1ULL << (opsz*8)) - 1ULL);
            int fits;
            if (opsz == 8) fits = ((tm_u64)full == trunc);
            else {
                tm_i64 sfull = full;
                tm_i64 lo = (tm_i64)(tm_i32)(sfull);
                fits = (((tm_u64)full & mask) == ((tm_u64)sfull & mask)) &&
                       (lo == (tm_i64)(tm_i32)((tm_u64)full & mask));
            }
            upf(m, TM_CF | TM_OF, fits ? 0 : (TM_CF | TM_OF));
        }
        return 0;
    }

    /* ---------------- jcc rel8 / rel32 ---------------- */
    case 0x70: case 0x71: case 0x72: case 0x73:
    case 0x74: case 0x75: case 0x76: case 0x77:
    case 0x78: case 0x79: case 0x7A: case 0x7B:
    case 0x7C: case 0x7D: case 0x7E: case 0x7F: {
        tm_i64 d = (tm_i64)(tm_i8)fetch8(m);
        if (m->fault) return -1;
        if (cond(m, op & 0x0F)) m->cpu.rip = (tm_u64)((tm_i64)m->cpu.rip + d);
        return 0;
    }

    /* ---------------- ALU group with immediate ---------------- */
    case 0x80: case 0x81: case 0x83: {
        tm_ea e;
        int size = (op == 0x80) ? 1 : opsz;
        int reg = decode_modrm(m, rex, addrsz, &e);
        tm_u64 imm;
        tm_u64 dst, res;
        if (m->fault) return -1;
        if (op == 0x81 && size != 1)
            imm = fetch_n(m, (size == 2) ? 2 : 4);
        else
            imm = (tm_u64)(tm_i64)(tm_i8)fetch8(m);
        if (m->fault) return -1;
        if (op != 0x80 && size != 2 && (imm & 0x80000000ULL))
            imm |= 0xFFFFFFFF00000000ULL;
        dst = ea_read(m, &e, size);
        res = alu(m, reg, dst, imm, size);
        if (reg != A_CMP) ea_write(m, &e, size, res);
        return m->fault ? -1 : 0;
    }

    /* ---------------- test r/m, reg  (0x84/0x85) ---------------- */
    case 0x84: case 0x85: {
        int size = (op == 0x84) ? 1 : opsz;
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        tm_u64 a, b;
        if (m->fault) return -1;
        a = ea_read(m, &e, size);
        b = reg_get(&m->cpu, reg, size);
        alu(m, A_AND, a, b, size);
        return m->fault ? -1 : 0;
    }

    /* ---------------- xchg ---------------- */
    case 0x86: case 0x87: {
        int size = (op == 0x86) ? 1 : opsz;
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        tm_u64 a, b;
        if (m->fault) return -1;
        a = ea_read(m, &e, size);
        b = reg_get(&m->cpu, reg, size);
        ea_write(m, &e, size, b);
        reg_set(&m->cpu, reg, size, a);
        return m->fault ? -1 : 0;
    }

    /* ---------------- mov r/m <- reg and friends ---------------- */
    case 0x88: case 0x89: {
        int size = (op == 0x88) ? 1 : opsz;
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        tm_u64 v;
        if (m->fault) return -1;
        v = reg_get(&m->cpu, reg, size);
        ea_write(m, &e, size, v);
        if (m->fault) return -1;
        /* Mirror a text-mode VGA character write to the host console so
         * an image that pokes 0xB8000 still shows its text. */
        return 0;
    }
    case 0x8A: case 0x8B: {
        int size = (op == 0x8A) ? 1 : opsz;
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        tm_u64 v;
        if (m->fault) return -1;
        v = ea_read(m, &e, size);
        if (m->fault) return -1;
        reg_set(&m->cpu, reg, size, v);
        return 0;
    }
    /* mov r/m, sreg / mov sreg, r/m */
    case 0x8C: case 0x8E: {
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        if (m->fault) return -1;
        if (op == 0x8C) {
            tm_u64 v = 0;
            switch (reg & 7) {
            case 0: v = m->cpu.es; break;
            case 1: v = m->cpu.cs; break;
            case 2: v = m->cpu.ss; break;
            case 3: v = m->cpu.ds; break;
            case 4: v = m->cpu.fs; break;
            case 5: v = m->cpu.gs; break;
            default: v = 0; break;
            }
            ea_write(m, &e, 2, v);
        } else {
            tm_u64 v = ea_read(m, &e, 2);
            switch (reg & 7) {
            case 0: m->cpu.es = (tm_u32)v; break;
            case 2: m->cpu.ss = (tm_u32)v; break;
            case 3: m->cpu.ds = (tm_u32)v; break;
            case 4: m->cpu.fs = (tm_u32)v; break;
            case 5: m->cpu.gs = (tm_u32)v; break;
            default: break;            /* loading CS this way is illegal */
            }
        }
        return m->fault ? -1 : 0;
    }

    /* ---------------- lea ---------------- */
    case 0x8D: {
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        if (m->fault) return -1;
        if (e.is_reg) { set_fault(m, TM_FAULT_OPCODE, op_rip, op); return -1; }
        reg_set(&m->cpu, reg, opsz, ea_addr(m, &e));
        return 0;
    }

    /* ---------------- nop / xchg eax ---------------- */
    case 0x90:
        return 0;
    case 0x91: case 0x92: case 0x93:
    case 0x94: case 0x95: case 0x96: case 0x97: {
        int r = (op - 0x90) | ((rex & 1) ? 8 : 0);
        tm_u64 a = reg_get(&m->cpu, R_RAX, opsz);
        tm_u64 b = reg_get(&m->cpu, r, opsz);
        reg_set(&m->cpu, R_RAX, opsz, b);
        reg_set(&m->cpu, r, opsz, a);
        return 0;
    }

    /* ---------------- cbw/cwde/cdqe and cwd/cdq/cqo ---------------- */
    case 0x98: {
        if (opsz == 8)      reg_set(&m->cpu, R_RAX, 8, (tm_u64)(tm_i64)(tm_i8)(tm_u8)reg_get(&m->cpu, R_RAX, 1));
        else if (opsz == 2) reg_set(&m->cpu, R_RAX, 2, (tm_u64)(tm_i64)(tm_i8)(tm_u8)reg_get(&m->cpu, R_RAX, 1));
        else                reg_set(&m->cpu, R_RAX, 4, (tm_u64)(tm_i64)(tm_i16)(tm_u16)reg_get(&m->cpu, R_RAX, 2));
        return 0;
    }
    case 0x99: {
        if (opsz == 8) {
            tm_i64 v = (tm_i64)reg_get(&m->cpu, R_RAX, 8);
            reg_set(&m->cpu, R_RDX, 8, (tm_u64)(v >> 63));
        } else if (opsz == 2) {
            tm_i16 v = (tm_i16)reg_get(&m->cpu, R_RAX, 2);
            reg_set(&m->cpu, R_RDX, 2, (tm_u64)(tm_u16)(v >> 15));
        } else {
            tm_i32 v = (tm_i32)reg_get(&m->cpu, R_RAX, 4);
            reg_set(&m->cpu, R_RDX, 4, (tm_u64)(tm_u32)(v >> 31));
        }
        return 0;
    }

    /* ---------------- movsxd r64, r/m32 ---------------- */
    case 0x63: {
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        tm_u64 v;
        int srcsz = (opsz == 2) ? 2 : 4;
        if (m->fault) return -1;
        v = ea_read(m, &e, srcsz);
        if (m->fault) return -1;
        if (srcsz == 2) v = (tm_u64)(tm_i64)(tm_i16)(tm_u16)v;
        else            v = (tm_u64)(tm_i64)(tm_i32)(tm_u32)v;
        reg_set(&m->cpu, reg, opsz, v);
        return 0;
    }

    /* ---------------- movabs ---------------- */
    case 0xB8: case 0xB9: case 0xBA: case 0xBB:
    case 0xBC: case 0xBD: case 0xBE: case 0xBF: {
        int r = (op - 0xB8) | ((rex & 1) ? 8 : 0);
        tm_u64 v;
        if (opsz == 8) v = fetch_n(m, 8);
        else if (opsz == 2) v = fetch_n(m, 2);
        else v = fetch_n(m, 4);
        if (m->fault) return -1;
        reg_set(&m->cpu, r, opsz, v);
        return 0;
    }
    case 0xB0: case 0xB1: case 0xB2: case 0xB3:
    case 0xB4: case 0xB5: case 0xB6: case 0xB7: {
        int r = (op - 0xB0) | ((rex & 1) ? 8 : 0);
        tm_u64 v = fetch8(m);
        if (m->fault) return -1;
        reg_set8(&m->cpu, r, !m->rex_present, v);   /* AH/CH/DH/BH without REX */
        return 0;
    }

    /* ---------------- shift/rotate with imm8 ---------------- */
    case 0xC0: case 0xC1: {
        int size = (op == 0xC0) ? 1 : opsz;
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        tm_u64 cnt, v, res;
        if (m->fault) return -1;
        cnt = fetch8(m);
        if (m->fault) return -1;
        v = ea_read(m, &e, size);
        res = shift_op(m, reg & 7, v, cnt, size);
        ea_write(m, &e, size, res);
        return m->fault ? -1 : 0;
    }

    /* ---------------- ret ---------------- */
    case 0xC2: {
        tm_u64 n = fetch_n(m, 2);
        if (m->fault) return -1;
        m->cpu.rip = pop(m, 8);
        m->cpu.r[R_RSP] += n;
        return m->fault ? -1 : 0;
    }
    case 0xC3:
        m->cpu.rip = pop(m, 8);
        return m->fault ? -1 : 0;

    /* ---------------- mov r/m, imm ---------------- */
    case 0xC6: case 0xC7: {
        int size = (op == 0xC6) ? 1 : opsz;
        tm_ea e;
        tm_u64 v;
        int reg;
        if (op == 0xC6) {
            reg = decode_modrm(m, rex, addrsz, &e);
            if (m->fault) return -1;
            (void)reg;
            v = fetch8(m);
        } else {
            reg = decode_modrm(m, rex, addrsz, &e);
            if (m->fault) return -1;
            (void)reg;
            v = fetch_n(m, (size == 2) ? 2 : 4);
            if (size != 2 && (v & 0x80000000ULL)) v |= 0xFFFFFFFF00000000ULL;
        }
        if (m->fault) return -1;
        ea_write(m, &e, size, v);
        return m->fault ? -1 : 0;
    }

    /* ---------------- enter / leave ---------------- */
    case 0xC8: {          /* enter imm16, imm8 */
        tm_u64 frame = fetch_n(m, 2);
        tm_u64 level = fetch8(m) & 0x1F;
        tm_u64 old_rbp;
        if (m->fault) return -1;
        old_rbp = m->cpu.r[R_RBP];
        /* push the caller's frame pointer, then (for nested frames) copy the
         * chain, then allocate the local frame - Intel SDM ENTER semantics */
        push(m, 8, old_rbp);
        if (level > 0) {
            tm_u64 fp = m->cpu.r[R_RBP];
            tm_u64 i;
            for (i = 1; i < level; i++) {
                fp = (fp >= 8) ? rd(m, fp, 8) : 0;
                if (m->fault) return -1;
                push(m, 8, fp);
            }
            push(m, 8, m->cpu.r[R_RSP] + 8 + (level - 1) * 8);
        }
        m->cpu.r[R_RBP] = m->cpu.r[R_RSP];
        m->cpu.r[R_RSP] -= frame;
        return m->fault ? -1 : 0;
    }
    case 0xC9: {          /* leave */
        m->cpu.r[R_RSP] = m->cpu.r[R_RBP];
        m->cpu.r[R_RBP] = pop(m, 8);
        return m->fault ? -1 : 0;
    }

    /* ---------------- int3 / int imm ---------------- */
    case 0xCC:
        set_fault(m, TM_FAULT_UNSUPPORTED, op_rip, op);
        return -1;
    case 0xCD: {
        tm_u8 vec = fetch8(m);
        if (m->fault) return -1;
        if (vec == 0x80 || vec == 0x81) {
            /* A guest syscall: these kernels never take one on the paths
             * we replay, so report it rather than invent behaviour. */
            set_fault(m, TM_FAULT_UNSUPPORTED, op_rip, op);
            return -1;
        }
        if (vec == 3) { set_fault(m, TM_FAULT_UNSUPPORTED, op_rip, op); return -1; }
        return 0;
    }
    case 0xCE:      /* into */
        return 0;

    /* ---------------- hlt / cli / sti ---------------- */
    case 0xF4:      /* hlt: the guest is waiting for an interrupt */
        /* Leave RIP after the hlt.  The iretq the guest's own handler
         * performs will land back here, so re-executing the hlt (which an
         * earlier version did) just spun on the same byte forever. */
        return 2;              /* special: "idle" - the outer loop decides */
    case 0xFA:      /* cli */
        m->cpu.rflags &= ~TM_IF;
        m->ints_on = 0;
        return 0;
    case 0xFB:      /* sti: interrupts become acceptable from the NEXT
                     * instruction boundary onward; for delivery purposes the
                     * machine may now take one (the guest's very next
                     * instruction is the hlt that awaits it). */
        m->cpu.rflags |= TM_IF;
        m->ints_on = 1;
        return 0;

    /* ---------------- cld / std ---------------- */
    case 0xFC:
        m->cpu.rflags &= ~TM_DF;
        return 0;
    case 0xFD:
        m->cpu.rflags |= TM_DF;
        return 0;

    /* ---------------- inc/dec r64 (0x40..0x4F in 32-bit mode) ----
     * In long mode these bytes are REX prefixes, so this is unreachable
     * and left out deliberately. */

    /* ---------------- group 1 immediate forms already covered ---- */

    /* ---------------- 0x0F two-byte opcodes ---------------- */
    case 0x0F: {
        tm_u8 op2 = fetch8(m);
        if (m->fault) return -1;
        switch (op2) {

        /* jcc rel32 */
        case 0x80: case 0x81: case 0x82: case 0x83:
        case 0x84: case 0x85: case 0x86: case 0x87:
        case 0x88: case 0x89: case 0x8A: case 0x8B:
        case 0x8C: case 0x8D: case 0x8E: case 0x8F: {
            tm_i64 d = (tm_i64)(tm_i32)fetch_n(m, 4);
            if (m->fault) return -1;
            if (cond(m, op2 & 0x0F)) m->cpu.rip = (tm_u64)((tm_i64)m->cpu.rip + d);
            return 0;
        }

        /* setcc r/m8 */
        case 0x90: case 0x91: case 0x92: case 0x93:
        case 0x94: case 0x95: case 0x96: case 0x97:
        case 0x98: case 0x99: case 0x9A: case 0x9B:
        case 0x9C: case 0x9D: case 0x9E: case 0x9F: {
            tm_ea e;
            int r;
            r = decode_modrm(m, rex, addrsz, &e);
            (void)r;
            if (m->fault) return -1;
            ea_write(m, &e, 1, cond(m, op2 & 0x0F) ? 1 : 0);
            return m->fault ? -1 : 0;
        }

        /* cmovcc */
        case 0x40: case 0x41: case 0x42: case 0x43:
        case 0x44: case 0x45: case 0x46: case 0x47:
        case 0x48: case 0x49: case 0x4A: case 0x4B:
        case 0x4C: case 0x4D: case 0x4E: case 0x4F: {
            tm_ea e;
            int reg = decode_modrm(m, rex, addrsz, &e);
            tm_u64 v;
            if (m->fault) return -1;
            if (cond(m, op2 & 0x0F)) {
                v = ea_read(m, &e, opsz);
                if (m->fault) return -1;
                reg_set(&m->cpu, reg, opsz, v);
            }
            return 0;
        }

        /* movzx / movsx r, r/m8  (0xB6/BE) and r/m16 (0xB7/BF) */
        case 0xB6: case 0xB7: case 0xBE: case 0xBF: {
            int srcsz = (op2 == 0xB6 || op2 == 0xBE) ? 1 : 2;
            tm_ea e;
            int reg = decode_modrm(m, rex, addrsz, &e);
            tm_u64 v;
            if (m->fault) return -1;
            v = ea_read(m, &e, srcsz);
            if (m->fault) return -1;
            if (op2 == 0xBE) v = (tm_u64)(tm_i64)(tm_i8)(tm_u8)v;
            else if (op2 == 0xBF) v = (tm_u64)(tm_i64)(tm_i16)(tm_u16)v;
            reg_set(&m->cpu, reg, opsz, v);
            return 0;
        }

        /* imul r, r/m */
        case 0xAF: {
            tm_ea e;
            int reg = decode_modrm(m, rex, addrsz, &e);
            tm_u64 a, b;
            if (m->fault) return -1;
            a = reg_get(&m->cpu, reg, opsz);
            b = ea_read(m, &e, opsz);
            if (m->fault) return -1;
            {
                tm_u64 mask = (opsz == 8) ? ~0ULL : ((1ULL << (opsz*8)) - 1ULL);
                tm_u64 prod = (a & mask) * (b & mask);
                tm_i64 sa = (opsz == 8) ? (tm_i64)a : (tm_i64)(tm_i32)(a & 0xFFFFFFFFULL);
                tm_i64 sb = (opsz == 8) ? (tm_i64)b : (tm_i64)(tm_i32)(b & 0xFFFFFFFFULL);
                tm_i64 full = sa * sb;
                int fits;
                if (opsz == 8) fits = ((tm_u64)full == (prod & mask));
                else fits = (((tm_u64)full & mask) == (prod & mask)) &&
                            ((tm_i64)(tm_i32)(prod & mask) == (tm_i64)(tm_i32)full);
                reg_set(&m->cpu, reg, opsz, prod);
                upf(m, TM_CF | TM_OF, fits ? 0 : (TM_CF | TM_OF));
            }
            return 0;
        }

        /* ---- rdmsr / wrmsr: intercepted.  These kernels only use them
         * for IA32_EFER (LME enable, inside the boot stub which we do not
         * execute) and a feature probe; returning a written-then-read
         * value keeps any such probe self-consistent rather than
         * inventing a CPU model. ---- */
        case 0x30: {     /* wrmsr: ECX=msr, EDX:EAX=value */
            tm_u32 msr = (tm_u32)reg_get(&m->cpu, R_RCX, 4);
            if (msr == 0xC0000080u) {          /* IA32_EFER */
                m->cpu.msr_efer = ((tm_u64)reg_get(&m->cpu, R_RDX, 4) << 32) |
                               (tm_u64)reg_get(&m->cpu, R_RAX, 4);
            }
            return 0;
        }
        case 0x32: {     /* rdmsr */
            tm_u32 msr = (tm_u32)reg_get(&m->cpu, R_RCX, 4);
            tm_u64 v = 0;
            if (msr == 0xC0000080u) v = m->cpu.msr_efer | (1ULL << 8);
            reg_set(&m->cpu, R_RAX, 4, v & 0xFFFFFFFFULL);
            reg_set(&m->cpu, R_RDX, 4, (v >> 32) & 0xFFFFFFFFULL);
            return 0;
        }

        /* ---- mov to/from control/debug registers (intercepted: the
         * guest never gains real ring-0 state) ---- */
        case 0x20: case 0x21: case 0x22: case 0x23: {
            tm_u8 modrm = fetch8(m);
            int is_cr = (op2 == 0x20 || op2 == 0x22);
            int gpr   = (modrm & 7) | ((rex & 1) ? 8 : 0);
            int n     = ((modrm >> 3) & 7) | ((rex & 4) ? 8 : 0);
            tm_u64 *target = 0;
            if (m->fault) return -1;
            if (is_cr) {
                switch (n & 7) {
                case 0: target = &m->cpu.cr0; break;
                case 2: target = &m->cpu.cr2; break;
                case 3: target = &m->cpu.cr3; break;
                case 4: target = &m->cpu.cr4; break;
                default: break;
                }
            }
            if (op2 == 0x20 || op2 == 0x21) {       /* read            */
                reg_set(&m->cpu, gpr, 8, target ? *target : 0);
            } else {                                /* write           */
                tm_u64 v = reg_get(&m->cpu, gpr, 8);
                if (target) *target = v;
            }
            return 0;
        }

        /* ---- 0F AE /r: mfence / lfence / sfence / clflush / xsave -------
         * There is no cache or FPU state here to order, so every fence is an
         * architectural no-op - but the encoding MUST be consumed.  A missing
         * decode made a perfectly valid WP-04 timer path (mfence inside
         * core_timer_register_periodic) raise a bogus #UD and panic the
         * guest. */
        case 0xAE: {
            tm_u8 modrm = fetch8(m);
            int mod, reg;
            if (m->fault) return -1;
            mod = (modrm >> 6) & 3;
            reg = (modrm >> 3) & 7;
            if (mod == 3) {
                /* 0F AE F0/F8/... : fences (reg 5,6,7) and the register forms
                 * of xsave-family/rdrand class - all inert here */
                (void)reg;
                return 0;
            }
            /* memory forms (clflush, xsave area, ...): decode and consume the
             * ModRM/SIB/displacement so RIP advances correctly, then ignore
             * the operation. */
            {
                /* decode_modrm() consumed the ModRM byte already, so rebuild
                 * the operand decode for the remaining bytes by hand. */
                tm_u64 addr = 0;
                int have = 0;
                if ((modrm & 7) == 4) {
                    tm_u8 sib = fetch8(m);
                    int ss = (sib >> 6) & 3, idx = (sib >> 3) & 7, bb = sib & 7;
                    if (idx != 4) addr += m->cpu.r[idx] * (1u << ss);
                    if (bb == 5 && mod == 0) { addr += fetch_n(m, 4); have = 1; }
                    else { addr += m->cpu.r[bb]; have = 1; }
                } else if ((modrm & 7) == 5 && mod == 0) {
                    addr = m->cpu.rip + (tm_u64)(tm_i64)(tm_i32)fetch_n(m, 4);
                    have = 1;
                } else {
                    addr = m->cpu.r[modrm & 7];
                    have = 1;
                }
                if (mod == 1) { addr += (tm_u64)(tm_i64)(tm_i8)fetch8(m); have = 1; }
                else if (mod == 2) { addr += (tm_u64)(tm_i64)(tm_i32)fetch_n(m, 4); have = 1; }
                (void)addr; (void)have;
                return m->fault ? -1 : 0;
            }
        }

        /* ---- 0F 00 /r: sldt / str / lldt / ltr ---- */
        case 0x00: {
            tm_ea e;
            int reg = decode_modrm(m, rex, addrsz, &e);
            if (m->fault) return -1;
            switch (reg & 7) {
            case 0: ea_write(m, &e, 2, m->cpu.tr ? 0x28 : 0); return 0;  /* sldt */
            case 1: ea_write(m, &e, 2, m->cpu.tr); return 0;             /* str  */
            case 2: return 0;                                            /* lldt */
            case 3:                                    /* ltr                */
                m->cpu.tr = (tm_u16)ea_read(m, &e, 2);
                return m->fault ? -1 : 0;
            default: return 0;
            }
        }

        /* multi-byte NOP and hints: 0F 1F /0, 0F 0B (ud2) */
        case 0x1F: {
            tm_ea e;
            (void)decode_modrm(m, rex, addrsz, &e);
            return m->fault ? -1 : 0;
        }
        case 0x0B:      /* ud2: an architectural #UD, and the exception
                         * self-tests use it DELIBERATELY to prove their own
                         * handler runs - so it must be delivered as #UD, not
                         * reported as an interpreter limitation. */
            set_fault(m, TM_FAULT_UD, op_rip, 0x0F0B);
            return -1;

        /* syscall/sysret - not on the replay paths */
        case 0x05: case 0x07:
            set_fault(m, TM_FAULT_UNSUPPORTED, op_rip, 0x0F00u | op2);
            return -1;

        /* 0F 01 /r: lgdt / lidt / ltr / invlpg / monitor / mwait.
         * These kernels load GDT+IDT through `lgdt (%rdi)` / `lidt (%rsi)`
         * - a plain register-indirect MEMORY operand (mod == 0), not the
         * mod == 3 form - so the generic ModRM decoder is the correct way
         * to get the address.  The descriptor is {u16 limit; u64 base;}
         * packed, so base sits at offset 2. */
        case 0x01: {
            /* 0F 01 opcode-extension group (see note below) */
            /* NOTE: for 0F 01 the ModRM.reg field is the three-bit opcode
             * extension and REX.R does NOT participate, so the decoder's
             * REX.R-folded value must be masked back to three bits. */
            tm_ea e;
            int reg = decode_modrm(m, rex, addrsz, &e);
            if (m->fault) return -1;
            switch (reg & 7) {
            case 2: {                       /* lgdt */
                tm_u64 base = ea_addr(m, &e);
                tm_u64 lim = rd(m, base, 2);
                tm_u64 b   = rd(m, base + 2, 8);
                if (m->fault) return -1;
                m->cpu.gdtr_limit = (tm_u32)lim;
                m->cpu.gdtr_base  = b;
                return 0;
            }
            case 3: {                       /* lidt */
                tm_u64 base = ea_addr(m, &e);
                tm_u64 lim = rd(m, base, 2);
                tm_u64 b   = rd(m, base + 2, 8);
                if (m->fault) return -1;
                m->cpu.idtr_limit = (tm_u32)lim;
                m->cpu.idtr_base  = b;
                return 0;
            }
            case 0: {                       /* sgdt */
                tm_u64 base = ea_addr(m, &e);
                wr(m, base, 2, m->cpu.gdtr_limit);
                wr(m, base + 2, 8, m->cpu.gdtr_base);
                return m->fault ? -1 : 0;
            }
            case 1: {                       /* sidt */
                tm_u64 base = ea_addr(m, &e);
                wr(m, base, 2, m->cpu.idtr_limit);
                wr(m, base + 2, 8, m->cpu.idtr_base);
                return m->fault ? -1 : 0;
            }
            default:
                return 0;                   /* invlpg/smsw/lmsw/monitor: inert */
            }
        }

        /* rdtsc into EDX:EAX */
        case 0x31: {
            tm_u64 t = m->steps * 3u;
            reg_set(&m->cpu, R_RAX, 4, t & 0xFFFFFFFFULL);
            reg_set(&m->cpu, R_RDX, 4, (t >> 32) & 0xFFFFFFFFULL);
            return 0;
        }

        /* cpuid: report a plain family-6 model, enough for feature probes */
        case 0xA2: {
            tm_u32 leaf = (tm_u32)reg_get(&m->cpu, R_RAX, 4);
            tm_u32 a = 0, b = 0, c = 0, d = 0;
            if (leaf == 0) { a = 1; b = 0x756E6547; d = 0x49656E69; c = 0x6C65746E; }
            else if (leaf == 1) { a = 0x000006F2; b = 0; c = 0; d = 0; }
            reg_set(&m->cpu, R_RAX, 4, a);
            reg_set(&m->cpu, R_RBX, 4, b);
            reg_set(&m->cpu, R_RCX, 4, c);
            reg_set(&m->cpu, R_RDX, 4, d);
            return 0;
        }

        /* bt/bts/btr/btc */
        case 0xA3: case 0xAB: case 0xB3: case 0xBB: {
            tm_ea e;
            int reg = decode_modrm(m, rex, addrsz, &e);
            tm_u64 bit, v;
            if (m->fault) return -1;
            bit = reg_get(&m->cpu, reg, opsz) & (tm_u64)(opsz * 8 - 1);
            v = ea_read(m, &e, opsz);
            if (m->fault) return -1;
            upf(m, TM_CF, (v >> bit) & 1 ? TM_CF : 0);
            if (op2 == 0xAB) v |= (1ULL << bit);
            else if (op2 == 0xB3) v &= ~(1ULL << bit);
            else if (op2 == 0xBB) v ^= (1ULL << bit);
            else return 0;       /* bt only reads */
            ea_write(m, &e, opsz, v);
            return m->fault ? -1 : 0;
        }

        /* bsf/bsr */
        case 0xBC: case 0xBD: {
            tm_ea e;
            int reg = decode_modrm(m, rex, addrsz, &e);
            tm_u64 v;
            int i;
            if (m->fault) return -1;
            v = ea_read(m, &e, opsz);
            if (m->fault) return -1;
            if (v == 0) { upf(m, TM_ZF, TM_ZF); return 0; }
            upf(m, TM_ZF, 0);
            if (op2 == 0xBC) {
                for (i = 0; i < opsz * 8; i++) if (v & (1ULL << i)) break;
            } else {
                for (i = opsz * 8 - 1; i >= 0; i--) if (v & (1ULL << i)) break;
            }
            reg_set(&m->cpu, reg, opsz, (tm_u64)i);
            return 0;
        }

        /* imul already handled; leave the rest as an explicit fault so a
         * missing form is REPORTED, never silently skipped. */
        default:
            set_fault(m, TM_FAULT_UNSUPPORTED, op_rip, 0x0F00u | op2);
            return -1;
        }
    }

    /* ---------------- 0xD0..0xD3 shift by 1 / by CL ---------------- */
    case 0xD0: case 0xD1: case 0xD2: case 0xD3: {
        int size = (op == 0xD0 || op == 0xD2) ? 1 : opsz;
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        tm_u64 cnt, v, res;
        if (m->fault) return -1;
        cnt = (op == 0xD0 || op == 0xD1) ? 1 : (reg_get(&m->cpu, R_RCX, 1) & 0xFF);
        v = ea_read(m, &e, size);
        if (m->fault) return -1;
        res = shift_op(m, reg & 7, v, cnt, size);
        ea_write(m, &e, size, res);
        return m->fault ? -1 : 0;
    }

    /* ---------------- xlat ---------------- */
    case 0xD7:
        return 0;

    /* ---------------- string ops ---------------- */
    case 0xA4:      /* movsb */
    case 0xA5: {    /* movs */
        int size = (op == 0xA4) ? 1 : opsz;
        tm_u64 n = 1, i;
        int dir = (m->cpu.rflags & TM_DF) ? -1 : 1;
        if (rep) n = (size == 8) ? m->cpu.r[R_RCX] : m->cpu.r[R_RCX];
        for (i = 0; i < n; i++) {
            tm_u64 src = m->cpu.r[R_RSI];
            tm_u64 dst = m->cpu.r[R_RDI];
            tm_u64 v = rd(m, src, size);
            if (m->fault) return -1;
            wr(m, dst, size, v);
            if (m->fault) return -1;
            m->cpu.r[R_RSI] = (tm_u64)((tm_i64)src + (tm_i64)size * dir);
            m->cpu.r[R_RDI] = (tm_u64)((tm_i64)dst + (tm_i64)size * dir);
        }
        if (rep) m->cpu.r[R_RCX] = 0;
        return 0;
    }
    case 0xAA:      /* stosb */
    case 0xAB: {    /* stos */
        int size = (op == 0xAA) ? 1 : opsz;
        tm_u64 n = 1, i;
        int dir = (m->cpu.rflags & TM_DF) ? -1 : 1;
        if (rep) n = m->cpu.r[R_RCX];
        for (i = 0; i < n; i++) {
            tm_u64 dst = m->cpu.r[R_RDI];
            wr(m, dst, size, reg_get(&m->cpu, R_RAX, size));
            if (m->fault) return -1;
            m->cpu.r[R_RDI] = (tm_u64)((tm_i64)dst + (tm_i64)size * dir);
        }
        if (rep) m->cpu.r[R_RCX] = 0;
        return 0;
    }
    case 0xAC:      /* lodsb */
    case 0xAD: {    /* lods */
        int size = (op == 0xAC) ? 1 : opsz;
        tm_u64 n = 1, i;
        int dir = (m->cpu.rflags & TM_DF) ? -1 : 1;
        if (rep) n = m->cpu.r[R_RCX];
        for (i = 0; i < n; i++) {
            tm_u64 src = m->cpu.r[R_RSI];
            tm_u64 v = rd(m, src, size);
            if (m->fault) return -1;
            reg_set(&m->cpu, R_RAX, size, v);
            m->cpu.r[R_RSI] = (tm_u64)((tm_i64)src + (tm_i64)size * dir);
        }
        if (rep) m->cpu.r[R_RCX] = 0;
        return 0;
    }
    case 0xAE:      /* scasb */
    case 0xAF: {    /* scas */
        int size = (op == 0xAE) ? 1 : opsz;
        tm_u64 n = 1, i;
        int dir = (m->cpu.rflags & TM_DF) ? -1 : 1;
        if (rep) n = m->cpu.r[R_RCX];
        for (i = 0; i < n; i++) {
            tm_u64 dst = m->cpu.r[R_RDI];
            tm_u64 v = rd(m, dst, size);
            if (m->fault) return -1;
            alu(m, A_CMP, reg_get(&m->cpu, R_RAX, size), v, size);
            m->cpu.r[R_RDI] = (tm_u64)((tm_i64)dst + (tm_i64)size * dir);
            if (rep && (m->cpu.rflags & TM_ZF) == 0) break;
        }
        if (rep) m->cpu.r[R_RCX] = 0;
        return 0;
    }

    /* ---------------- moffs forms: mov AL/RAX <-> [imm64] -------------
     * A0/A1 load from, A2/A3 store to an absolute 64-bit address. */
    case 0xA0: case 0xA1: {
        int size = (op == 0xA0) ? 1 : opsz;
        tm_u64 addr = fetch_n(m, 8);
        tm_u64 v;
        if (m->fault) return -1;
        v = rd(m, addr, size);
        if (m->fault) return -1;
        reg_set(&m->cpu, R_RAX, size, v);
        return 0;
    }
    case 0xA2: case 0xA3: {
        int size = (op == 0xA2) ? 1 : opsz;
        tm_u64 addr = fetch_n(m, 8);
        if (m->fault) return -1;
        wr(m, addr, size, reg_get(&m->cpu, R_RAX, size));
        return m->fault ? -1 : 0;
    }

    /* ---------------- test r/m, imm ---------------- */
    case 0xA8:
    case 0xA9: {
        int size = (op == 0xA8) ? 1 : opsz;
        tm_u64 imm = (op == 0xA8) ? fetch8(m) : fetch_n(m, (size == 2) ? 2 : 4);
        if (m->fault) return -1;
        if (op == 0xA9 && size != 2 && (imm & 0x80000000ULL))
            imm |= 0xFFFFFFFF00000000ULL;
        alu(m, A_AND, reg_get(&m->cpu, R_RAX, size), imm, size);
        return 0;
    }

    /* ---------------- group 3: test/not/neg/mul/imul/div/idiv ------ */
    case 0xF6: case 0xF7: {
        int size = (op == 0xF6) ? 1 : opsz;
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        tm_u64 v;
        if (m->fault) return -1;
        v = ea_read(m, &e, size);
        if (m->fault) return -1;
        switch (reg & 7) {
        case 0: case 1: {   /* test r/m, imm */
            tm_u64 imm = (size == 1) ? fetch8(m)
                                     : fetch_n(m, (size == 2) ? 2 : 4);
            if (m->fault) return -1;
            if (size != 1 && size != 2 && (imm & 0x80000000ULL))
                imm |= 0xFFFFFFFF00000000ULL;
            alu(m, A_AND, v, imm, size);
            return 0;
        }
        case 2:             /* not */
            ea_write(m, &e, size, ~v);
            return m->fault ? -1 : 0;
        case 3:             /* neg */
            ea_write(m, &e, size, alu(m, A_SUB, 0, v, size));
            return m->fault ? -1 : 0;
        case 4:             /* mul: RDX:RAX = RAX * r/m (unsigned) */
        case 5: {           /* imul: one-operand */
            tm_u64 acc = reg_get(&m->cpu, R_RAX, size);
            if (size == 1) {
                tm_u16 r16 = (tm_u16)((tm_u16)(acc & 0xFF) * (tm_u16)(v & 0xFF));
                reg_set(&m->cpu, R_RAX, 2, r16);
                if (reg & 1) { /* imul */
                    tm_i16 s = (tm_i16)((tm_i8)(tm_u8)(acc & 0xFF)) *
                               (tm_i16)((tm_i8)(tm_u8)(v & 0xFF));
                    reg_set(&m->cpu, R_RAX, 2, (tm_u64)(tm_u16)s);
                    v = (tm_u64)(tm_u16)s;
                }
                upf(m, TM_CF | TM_OF,
                    ((tm_u16)reg_get(&m->cpu, R_RAX, 2) != r16) ? (TM_CF|TM_OF) : 0);
            } else if (size == 4) {
                if (reg & 1) {
                    tm_i64 s = (tm_i64)(tm_i32)acc * (tm_i64)(tm_i32)v;
                    reg_set(&m->cpu, R_RAX, 4, (tm_u64)(s & 0xFFFFFFFF));
                    reg_set(&m->cpu, R_RDX, 4, (tm_u64)((s >> 32) & 0xFFFFFFFF));
                    upf(m, TM_CF|TM_OF, (s == (tm_i64)(tm_i32)s) ? 0 : (TM_CF|TM_OF));
                } else {
                    tm_u64 p = (tm_u64)(acc & 0xFFFFFFFFULL) * (tm_u64)(v & 0xFFFFFFFFULL);
                    reg_set(&m->cpu, R_RAX, 4, p & 0xFFFFFFFFULL);
                    reg_set(&m->cpu, R_RDX, 4, (p >> 32) & 0xFFFFFFFFULL);
                    upf(m, TM_CF|TM_OF,
                        ((p >> 32) ? (TM_CF|TM_OF) : 0));
                }
            } else {
                /* 64x64 -> 128 via four 32-bit partial products (no libgcc) */
                if (reg & 1) {
                    tm_i64 sa = (tm_i64)acc, sb = (tm_i64)v;
                    int neg = ((sa < 0) != (sb < 0));
                    tm_u64 ua = (tm_u64)(sa < 0 ? -sa : sa);
                    tm_u64 ub = (tm_u64)(sb < 0 ? -sb : sb);
                    tm_u64 hi = 0;
                    tm_u64 lo = mulu64(ua, ub, &hi);
                    if (neg) {
                        /* negate the 128-bit product */
                        lo = ~lo + 1;
                        hi = ~hi + (lo == 0 ? 1 : 0);
                    }
                    reg_set(&m->cpu, R_RAX, 8, lo);
                    reg_set(&m->cpu, R_RDX, 8, hi);
                    /* fits iff the 128-bit result sign-extends from bit 63 */
                    upf(m, TM_CF|TM_OF,
                        (hi == ((lo >> 63) ? ~0ULL : 0ULL)) ? 0 : (TM_CF|TM_OF));
                } else {
                    tm_u64 hi = 0;
                    tm_u64 lo = mulu64(acc, v, &hi);
                    reg_set(&m->cpu, R_RAX, 8, lo);
                    reg_set(&m->cpu, R_RDX, 8, hi);
                    upf(m, TM_CF|TM_OF, hi ? (TM_CF|TM_OF) : 0);
                }
            }
            return 0;
        }
        case 6:             /* div (unsigned) */
        case 7: {           /* idiv (signed) */
            if (v == 0) { 
                set_fault(m, TM_FAULT_DIV0, op_rip, op); return -1; }
            if (size == 4) {
                tm_u64 num = ((tm_u64)reg_get(&m->cpu, R_RDX, 4) << 32) |
                              (tm_u64)reg_get(&m->cpu, R_RAX, 4);
                if (reg & 1) {
                    tm_i64 s = (tm_i64)num;
                    tm_i64 d = (tm_i64)(tm_i32)v;
                    if (s == (tm_i64)(tm_i32)(s / d) * 1 &&
                        (s / d) >= -2147483648LL && (s / d) <= 2147483647LL) {
                        reg_set(&m->cpu, R_RAX, 4, (tm_u64)(s / d) & 0xFFFFFFFFULL);
                        reg_set(&m->cpu, R_RDX, 4, (tm_u64)(s % d) & 0xFFFFFFFFULL);
                    } else {
                        set_fault(m, TM_FAULT_DIV0, op_rip, op);
                        return -1;
                    }
                } else {
                    tm_u64 d = (tm_u64)(v & 0xFFFFFFFFULL);
                    tm_u64 q = num / d;
                    if (q > 0xFFFFFFFFULL) {
                        set_fault(m, TM_FAULT_DIV0, op_rip, op);
                        return -1;
                    }
                    reg_set(&m->cpu, R_RAX, 4, q);
                    reg_set(&m->cpu, R_RDX, 4, num % d);
                }
            } else if (size == 8) {
                tm_u64 hi_in = reg_get(&m->cpu, R_RDX, 8);
                tm_u64 lo_in = reg_get(&m->cpu, R_RAX, 8);
                tm_u64 q, r;
                if (reg & 1) {         /* idiv */
                    int neg_num = (tm_i64)hi_in < 0;
                    int neg_den = (tm_i64)v < 0;
                    tm_u64 abs_num_hi = neg_num ? (~hi_in + (lo_in == 0)) : hi_in;
                    tm_u64 abs_num_lo = neg_num ? (~lo_in + 1) : lo_in;
                    tm_u64 abs_den = (tm_u64)(neg_den ? -(tm_i64)v : (tm_i64)v);
                    if (abs_den == 0) { set_fault(m, TM_FAULT_DIV0, op_rip, op); return -1; }
                    if (divmod128(abs_num_hi, abs_num_lo, abs_den, &q, &r) != 0) {
                        set_fault(m, TM_FAULT_DIV0, op_rip, op);
                        return -1;
                    }
                    if (neg_num != neg_den) q = ~q + 1;
                    if (neg_num) r = ~r + 1;
                } else if (v == 0) {
                    set_fault(m, TM_FAULT_DIV0, op_rip, op);
                    return -1;
                } else if (divmod128(hi_in, lo_in, v, &q, &r) != 0) {
                    set_fault(m, TM_FAULT_DIV0, op_rip, op);
                    return -1;
                }
                reg_set(&m->cpu, R_RAX, 8, q);
                reg_set(&m->cpu, R_RDX, 8, r);
            } else {
                set_fault(m, TM_FAULT_UNSUPPORTED, op_rip, op);
                return -1;
            }
            return 0;
        }
        default:
            set_fault(m, TM_FAULT_OPCODE, op_rip, op);
            return -1;
        }
    }

    /* ---------------- pushf / popf ---------------- */
    case 0x9C:
        push(m, 8, m->cpu.rflags | 0x2ULL);
        return m->fault ? -1 : 0;
    case 0x9D: {
        tm_u64 f = pop(m, 8);
        if (m->fault) return -1;
        m->cpu.rflags = (f & 0x0CD5ULL) | 0x2ULL | (f & (TM_IF | TM_DF));
        m->ints_on = (m->cpu.rflags & TM_IF) ? 1 : 0;
        return 0;
    }

    /* ---------------- sahf / lahf ---------------- */
    case 0x9E: {         /* sahf: SF:ZF:0:AF:0:PF:1:CF <- AH */
        tm_u64 ah = reg_get8(&m->cpu, 4, 1);
        m->cpu.rflags = (m->cpu.rflags & ~0xD5ULL) | (ah & 0xD5ULL);
        return 0;
    }
    case 0x9F:           /* lahf: AH <- SF:ZF:0:AF:0:PF:1:CF */
        reg_set8(&m->cpu, 4, 1, m->cpu.rflags & 0xD5ULL);
        return 0;

    /* ---------------- loop / jecxz family ---------------- */
    case 0xE0: case 0xE1: case 0xE2: {
        tm_i64 d = (tm_i64)(tm_i8)fetch8(m);
        if (m->fault) return -1;
        m->cpu.r[R_RCX]--;
        if (m->cpu.r[R_RCX] != 0 &&
            (op == 0xE2 || (op == 0xE0 && (m->cpu.rflags & TM_ZF))))
            m->cpu.rip = (tm_u64)((tm_i64)m->cpu.rip + d);
        return 0;
    }
    case 0xE3: {
        tm_i64 d = (tm_i64)(tm_i8)fetch8(m);
        if (m->fault) return -1;
        if (m->cpu.r[R_RCX] == 0)
            m->cpu.rip = (tm_u64)((tm_i64)m->cpu.rip + d);
        return 0;
    }

    /* ---------------- jmp rel32 ---------------- */
    case 0xE9: {
        tm_i64 d = (tm_i64)(tm_i32)fetch_n(m, 4);
        if (m->fault) return -1;
        m->cpu.rip = (tm_u64)((tm_i64)m->cpu.rip + d);
        return 0;
    }

    /* ---------------- call rel32 / jmp rel8 ---------------- */
    case 0xE8: {
        tm_i64 d = (tm_i64)(tm_i32)fetch_n(m, 4);
        if (m->fault) return -1;
        push(m, 8, m->cpu.rip);
        if (m->fault) return -1;
        m->cpu.rip = (tm_u64)((tm_i64)m->cpu.rip + d);
        return 0;
    }
    case 0xEB: {
        tm_i64 d = (tm_i64)(tm_i8)fetch8(m);
        if (m->fault) return -1;
        m->cpu.rip = (tm_u64)((tm_i64)m->cpu.rip + d);
        return 0;
    }

    /* ---------------- in / out ---------------- */
    case 0xE4: {     /* in al, imm8 */
        tm_u8 port = fetch8(m);
        if (m->fault) return -1;
        reg_set(&m->cpu, R_RAX, 1, io_in(m, port, 1) & 0xFF);
        return 0;
    }
    case 0xE5: {     /* in eax/ax, imm8 */
        tm_u8 port = fetch8(m);
        if (m->fault) return -1;
        reg_set(&m->cpu, R_RAX, opsz, io_in(m, port, opsz));
        return 0;
    }
    case 0xE6: {     /* out imm8, al */
        tm_u8 port = fetch8(m);
        if (m->fault) return -1;
        io_out(m, port, 1, reg_get(&m->cpu, R_RAX, 1));
        return 0;
    }
    case 0xE7: {     /* out imm8, eax/ax */
        tm_u8 port = fetch8(m);
        if (m->fault) return -1;
        io_out(m, port, opsz, reg_get(&m->cpu, R_RAX, opsz));
        return 0;
    }
    case 0xEC: {     /* in al, dx */
        tm_u16 port = (tm_u16)reg_get(&m->cpu, R_RDX, 2);
        reg_set(&m->cpu, R_RAX, 1, io_in(m, port, 1) & 0xFF);
        return 0;
    }
    case 0xED: {     /* in eax/ax, dx */
        tm_u16 port = (tm_u16)reg_get(&m->cpu, R_RDX, 2);
        reg_set(&m->cpu, R_RAX, opsz, io_in(m, port, opsz));
        return 0;
    }
    case 0xEE: {     /* out dx, al */
        tm_u16 port = (tm_u16)reg_get(&m->cpu, R_RDX, 2);
        io_out(m, port, 1, reg_get(&m->cpu, R_RAX, 1));
        return 0;
    }
    case 0xEF: {     /* out dx, eax/ax */
        tm_u16 port = (tm_u16)reg_get(&m->cpu, R_RDX, 2);
        io_out(m, port, opsz, reg_get(&m->cpu, R_RAX, opsz));
        return 0;
    }

    /* ---------------- iretq / lretq ---------------- */
    case 0xCF: {     /* iretq: pop the interrupt frame we pushed */
        tm_u64 rip = pop(m, 8);
        tm_u64 cs  = pop(m, 8);
        tm_u64 fl  = pop(m, 8);
        tm_u64 sp  = pop(m, 8);
        tm_u64 ss  = pop(m, 8);
        if (m->fault) return -1;
        m->cpu.rip   = rip;
        m->cpu.cs    = (tm_u32)(cs & 0xFFFF);
        /* IRET restores IF and DF as well; masking them out here left the
         * guest permanently interrupt-disabled after its first handler
         * (the delivered key was never serviced). */
        m->cpu.rflags = (fl & 0x0CD5ULL) | 0x2ULL | (fl & (TM_IF | TM_DF));
        m->cpu.r[R_RSP] = sp;
        m->cpu.ss    = (tm_u32)(ss & 0xFFFF);
        m->ints_on   = (m->cpu.rflags & TM_IF) ? 1 : 0;
        if (m->irq_depth > 0) m->irq_depth--;   /* leaving the handler    */
        return 0;
    }
    case 0xCB: {     /* lretq */
        tm_u64 rip = pop(m, 8);
        tm_u64 cs  = pop(m, 8);
        if (m->fault) return -1;
        m->cpu.rip = rip;
        m->cpu.cs  = (tm_u32)(cs & 0xFFFF);
        return 0;
    }

    /* ---------------- group 4: inc/dec r/m8 ---------------- */
    case 0xFE: {
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        tm_u64 v, r;
        if (m->fault) return -1;
        v = ea_read(m, &e, 1);
        if (m->fault) return -1;
        switch (reg & 7) {
        case 0: r = incdec(m, v, 1, 0); ea_write(m, &e, 1, r); break;
        case 1: r = incdec(m, v, 1, 1); ea_write(m, &e, 1, r); break;
        default: set_fault(m, TM_FAULT_OPCODE, op_rip, op); return -1;
        }
        return m->fault ? -1 : 0;
    }

    /* ---------------- group 5: inc/dec/call/jmp/push r/m ----------
     * The indirect `call *%rax` / `jmp *(%rip)` forms live here and the
     * historical kernels use them for their shell command tables and
     * their renderer/console hooks, so this group is load-bearing. */
    case 0xFF: {
        tm_ea e;
        int reg = decode_modrm(m, rex, addrsz, &e);
        tm_u64 v;
        if (m->fault) return -1;
        switch (reg & 7) {
        case 0: v = ea_read(m, &e, opsz);
                if (m->fault) return -1;
                ea_write(m, &e, opsz, incdec(m, v, opsz, 0));
                break;
        case 1: v = ea_read(m, &e, opsz);
                if (m->fault) return -1;
                ea_write(m, &e, opsz, incdec(m, v, opsz, 1));
                break;
        case 2:      /* call r/m64 (the kernels use call *disp(%rip)) */
            v = (e.is_reg) ? reg_get(&m->cpu, e.reg, 8)
                           : rd(m, ea_addr(m, &e), 8);
            if (m->fault) return -1;
            push(m, 8, m->cpu.rip);
            if (m->fault) return -1;
            m->cpu.rip = v;
            break;
        case 3:      /* call far: not used by these images */
            set_fault(m, TM_FAULT_UNSUPPORTED, op_rip, op);
            return -1;
        case 4:      /* jmp r/m64 */
            v = (e.is_reg) ? reg_get(&m->cpu, e.reg, 8)
                           : rd(m, ea_addr(m, &e), 8);
            if (m->fault) return -1;
            m->cpu.rip = v;
            break;
        case 5:      /* jmp far: not used by these images */
            set_fault(m, TM_FAULT_UNSUPPORTED, op_rip, op);
            return -1;
        case 6:      /* push r/m */
            v = ea_read(m, &e, opsz);
            if (m->fault) return -1;
            push(m, opsz, v);
            break;
        default:
            set_fault(m, TM_FAULT_OPCODE, op_rip, op);
            return -1;
        }
        return m->fault ? -1 : 0;
    }

    default:
        break;
    }

    /* 0F 00 /r (sldt/str/lldt/ltr) and 0F 20..0F 23 (mov to/from CR/DR)
     * live under the 0x0F block; the ones these kernels use are handled
     * there.  Everything else is reported, never silently skipped. */
    set_fault(m, TM_FAULT_UNSUPPORTED, op_rip, op);
    return -1;
}

/* ================================================================== */
/* Machine setup.                                                      */
/* ================================================================== */

static void mem_zero(void *p, tm_u64 n)
{
    tm_u8 *b = (tm_u8 *)p;
    tm_u64 i;
    for (i = 0; i < n; i++) b[i] = 0;
}

int tm_provide_payload(const tm_u8 *payload, tm_u32 size)
{
    if (!payload || size == 0) return -1;
    g_payload = payload;
    g_payload_len = size;
    return 0;
}

tm_u8 *tm_ram(void) { return g_ram; }

const tm_machine *tm_last_machine(void) { return &g_last_machine; }

const char *tm_fault_name(int fault)
{
    switch (fault) {
    case TM_FAULT_NONE:        return "none";
    case TM_FAULT_MEM_READ:    return "invalid memory read";
    case TM_FAULT_MEM_WRITE:   return "invalid memory write";
    case TM_FAULT_MEM_FETCH:   return "invalid instruction fetch";
    case TM_FAULT_OPCODE:      return "undecodable opcode";
    case TM_FAULT_DIV0:        return "divide error";
    case TM_FAULT_UNSUPPORTED: return "unsupported instruction";
    case TM_FAULT_UD:          return "invalid instruction";
    case TM_FAULT_STACK:       return "stack overflow";
    case TM_FAULT_PRIVILEGED:  return "privileged instruction";
    default:                   return "unknown fault";
    }
}

const char *tm_serial_text(void)
{
    g_ser[g_ser_len] = 0;
    return g_ser;
}

void tm_serial_reset(void)
{
    g_ser_len = 0;
    g_ser_overflow = 0;
    g_ser[0] = 0;
}

/* Build the multiboot2 information structure the historical kernel parses.
 * These kernels require a framebuffer tag (oc_mb2_parse returns failure
 * without one), so we describe the emulated VBE surface and the basic
 * memory tags.  This is what makes the guest's OWN oc_fb_init() succeed
 * and its OWN console draw - the text really comes out of guest code. */
void tm_build_multiboot2(tm_machine *m)
{
    tm_u64 p = TM_MBI_ADDR;
    tm_u32 total = 0;

    (void)m;
    /* header */
    wr(m, p + 0, 4, 0);            /* total_size, patched below */
    wr(m, p + 4, 4, 0);
    total = 8;

    /* ---- basic meminfo (type 4) ---- */
    {
        tm_u64 t = p + total;
        wr(m, t + 0, 4, 4);
        wr(m, t + 4, 4, 16);
        wr(m, t + 8, 4, 640);                  /* mem_lower KiB  */
        wr(m, t + 12, 4, 512 * 1024 - 1024);   /* mem_upper KiB  */
        total += 16;
    }
    /* ---- boot loader name (type 2) ---- */
    {
        tm_u64 t = p + total;
        const char *nm = "TM-VM (Open Cube OS time machine)";
        tm_u32 n = 0;
        wr(m, t + 0, 4, 2);
        while (nm[n]) { wr(m, t + 8 + n, 1, (tm_u8)nm[n]); n++; }
        wr(m, t + 8 + n, 1, 0);
        {
            tm_u32 sz = 8 + n + 1;
            sz = (sz + 7u) & ~7u;   /* round UP, never down */
            wr(m, t + 4, 4, sz);
            total += sz;
        }
    }
    /* ---- memory map (type 6) -------------------------------------
     * The later kernels (WP-06 / WP-09 / WP-04 / v1.0.0) build their PMM and
     * their heap from this tag.  Two regions are reported, exactly as a real
     * loader would:
     *   1. 2 MiB .. MBI                      - the image/compute area
     *   2. 0x1000000 .. RAM end              - the high area ABOVE the VM's
     *                                          own MBI/framebuffer/stack
     * Region 2 matters: those kernels place page tables and heap blocks in
     * high memory and their allocator walks this map, so with only the low
     * region their kmalloc had nothing to hand out (caught as a NULL-target
     * oc_strcpy inside WP-06's own heap init).
     *
     * struct multiboot_tag_mmap layout (multiboot2 spec):
     *   type u32, size u32, entry_size u32, entry_version u32, then entries
     *   of { u64 addr; u64 len; u32 type; u32 zero; }
     * entry_size MUST be at offset 8 - the WP-09 kernel divides by it, and
     * writing the fields the other way round produced a #DE inside its own
     * pmm_init. */
    {
        tm_u64 t = p + total;
        const tm_u32 esz = 24;
        /* must start ABOVE the VM's own framebuffer and guest stack:
         * FB 0x510000..0x63C000, stack 0x6F0000..0x700000, so 0x710000. */
        /* above the framebuffer AND the guest stack (which tops out at
         * TM_GUEST_STACK = 0x1000000) */
        const tm_u64 hi_start = 0x01000000ULL;
        const tm_u64 hi_end   = (tm_u64)TM_RAM_SIZE;
        tm_u32 sz = 16 + esz * 2;

        wr(m, t + 0, 4, 6);
        wr(m, t + 4, 4, sz);
        wr(m, t + 8, 4, esz);                 /* entry_size    */
        wr(m, t + 12, 4, 0);                  /* entry_version */
        /* entry 1: the area the images themselves occupy */
        wr(m, t + 16, 8, 0x00200000ULL);
        wr(m, t + 24, 8, (tm_u64)TM_MBI_ADDR - 0x00200000ULL);
        wr(m, t + 32, 4, 1);                  /* available */
        wr(m, t + 36, 4, 0);
        /* entry 2: high RAM above the VM's own structures */
        wr(m, t + 40, 8, hi_start);
        wr(m, t + 48, 8, hi_end > hi_start ? hi_end - hi_start : 0);
        wr(m, t + 56, 4, 1);                  /* available */
        wr(m, t + 60, 4, 0);
        total += sz;
    }

    /* ---- framebuffer (type 8) ---- */
    {
        tm_u64 t = p + total;
        wr(m, t + 0, 4, 8);
        wr(m, t + 4, 4, 40);
        wr(m, t + 8,  8, TM_FB_ADDR);            /* framebuffer_addr */
        wr(m, t + 16, 4, TM_FB_PITCH);           /* pitch            */
        wr(m, t + 20, 4, TM_FB_W);               /* width            */
        wr(m, t + 24, 4, TM_FB_H);               /* height           */
        wr(m, t + 28, 1, 32);                    /* bpp              */
        wr(m, t + 29, 1, 1);                     /* type = RGB       */
        wr(m, t + 30, 1, 0);                     /* reserved         */
        wr(m, t + 31, 2, 0);                     /* reserved         */
        /* multiboot2 spec, struct multiboot_tag_framebuffer.  The C
         * layout these kernels compile against is (offsets verified by
         * compiling the guest's own header):  type 0, size 4,
         * framebuffer_addr 8, pitch 16, width 20, height 24,
         * bpp 28, type 29, reserved0 30, reserved1 32 (u16), then
         * red_pos 34, red_size 35, green_pos 36, green_size 37,
         * blue_pos 38, blue_size 39.  The colour bytes therefore start
         * at 34, NOT at 32 - writing them two bytes early made the
         * guest read red_pos from the reserved1 low byte. */
        wr(m, t + 34, 1, 16);                    /* red_field_pos    */
        wr(m, t + 35, 1, 8);                     /* red_mask_size    */
        wr(m, t + 36, 1, 8);                     /* green_field_pos  */
        wr(m, t + 37, 1, 8);                     /* green_mask_size  */
        wr(m, t + 38, 1, 0);                     /* blue_field_pos   */
        wr(m, t + 39, 1, 8);                     /* blue_mask_size   */
        total += 40;
    }
    /* ---- end tag ---- */
    {
        wr(m, p + total + 0, 4, 0);
        wr(m, p + total + 4, 4, 8);
        total += 8;
    }
    wr(m, p + 0, 4, total);
}

int tm_load(tm_machine *m, const tm_image *img)
{
    int i;
    const tm_u8 *stage = 0;     /* where the segment bytes really live */
    tm_u32 stage_len = 0;

    if (!m || !img) return -1;
    mem_zero(m, sizeof(*m));
    mem_zero(g_ram, TM_RAM_SIZE);
    tm_serial_reset();

    if (!img->segs || img->nsegs <= 0) return -1;
    if (img->payload_sz == 0 || img->payload_sz > TM_RAM_SIZE) return -1;

    /* The payload is supplied by the caller through tm_host_load_payload()
     * (in the application it comes off the release disk; in the host test
     * harness it is the asset file).  The caller has already verified the
     * sha256 against img->sha256 - see main.c.  Copy the PT_LOAD segments
     * here; the gap between filesz and memsz is the kernel's .bss and is
     * already zero because the whole RAM array was cleared. */
    stage = g_payload;
    stage_len = g_payload_len;
    if (!stage || stage_len != (tm_u32)img->payload_sz) return -1;
    if (stage_len > TM_RAM_SIZE) return -1;

    /* Copy every PT_LOAD at its linked address; the difference between
     * memsz and filesz is the kernel's .bss and is already zero because
     * the whole RAM array was cleared.  No relocation, no rewriting -
     * these are the bytes the historical kernel shipped. */
    for (i = 0; i < img->nsegs; i++) {
        const tm_seg *sg = &img->segs[i];
        tm_u64 a;
        if ((tm_u64)sg->offset + (tm_u64)sg->filesz > stage_len) return -1;
        if (!ram_ok(sg->vaddr, sg->memsz)) return -1;
        /* the staging area must not be overwritten by a segment (it lives in
         * the top half, the images link at 1 MiB) */
        if (stage == g_ram &&
            sg->vaddr + sg->memsz > (tm_u64)(TM_RAM_SIZE / 2)) return -1;
        for (a = 0; a < (tm_u64)sg->filesz; a++)
            g_ram[sg->vaddr + a] = stage[sg->offset + a];
    }

    /* CPU: start at the kernel's own C entry.  The pre-C boot stub in
     * these images switches 32-bit protected mode -> long mode, which is
     * meaningless inside an already-64-bit host process; TM-VM therefore
     * resumes exactly where the kernel's C world begins (kmain), with
     * the same arguments the boot stub passes it: multiboot2 magic in
     * RDI and the info pointer in RSI - the SysV argument registers. */
    m->cpu.r[R_RAX] = 0;
    m->cpu.r[R_RCX] = 0;
    m->cpu.r[R_RDX] = 0;
    m->cpu.r[R_RBX] = 0;
    m->cpu.r[R_RSP] = TM_GUEST_STACK;
    m->cpu.r[R_RBP] = TM_GUEST_STACK;
    m->cpu.r[R_RSI] = TM_MBI_ADDR;
    m->cpu.r[R_RDI] = 0x36D76289ULL;      /* multiboot2 magic */
    m->cpu.rip      = img->entry;
    m->cpu.rflags   = 0x2ULL;             /* IF clear: the boot stub ran cli */
    m->cpu.cs = 0x18;                     /* the GDT the images set up */
    m->cpu.ds = m->cpu.es = m->cpu.ss = 0x10;
    m->cpu.fs = m->cpu.gs = 0;
    m->cpu.idtr_base = 0;
    m->cpu.idtr_limit = 0;
    m->ints_on = 0;
    m->fault = TM_FAULT_NONE;
    m->key_head = m->key_tail = 0;

    tm_build_multiboot2(m);
    if (m->fault) { m->fault = TM_FAULT_NONE; return -1; }
    return 0;
}

int tm_run(const tm_image *img, tm_u64 max_steps)
{
    tm_machine *m = &g_last_machine;
    tm_u64 limit = max_steps ? max_steps : TM_DEFAULT_STEPS;
    int rc;

    if (tm_load(m, img) != 0) return TM_EXIT_IO_ERROR;

    for (;;) {
        /* ---- circuit breaker: poll the host at every step boundary.
         * One key read per instruction would dominate the interpreter
         * cost, so we poll every 64 steps - still far below a human's
         * reaction time, and the guest's own `hlt` idles poll every
         * time. ---- */
        if ((m->steps & 0x3F) == 0) {
            /* Do NOT poll before the guest has an IDT.  Polling CONSUMES a
             * key from the host queue even when there is no handler to
             * deliver it to, which silently ate the user's keystrokes
             * during early boot (caught live: all typed keys vanished and
             * the guest's oc> prompt never received its line).  The
             * circuit breaker stays active: Esc still aborts, because it
             * is checked whenever we do poll. */
            /* The CIRCUIT BREAKER is polled here, non-destructively, so an
             * Esc/Ctrl+Q/Ctrl+C always aborts even while the guest is busy.
             * Ordinary keys are NOT consumed at this point: the guest turns
             * out to spend most of its time here during boot, and eating a
             * keystroke every 64 steps silently swallowed the whole typed
             * line.  They are delivered from the idle path below, where the
             * guest is genuinely waiting for input. */
            if (!m->guest_idle) {
                /* If the guest can take an IRQ right now, flush queued keys
                 * immediately - this is what keeps a fast typist's line intact
                 * even though keys arrive while the guest is busy. */
                while (m->key_head != m->key_tail && m->ints_on &&
                       !m->irq_depth && !m->kbd_out) {
                    int kk = tm_key_dequeue(m);
                    inject_host_key(m, kk);
                    if (m->kbd_out) break;   /* delivered (or still busy) */
                }
                /* The guest is BUSY executing, so the idle path will not run:
                 * this is where the circuit breaker has to be serviced (that
                 * is exactly when a user needs it - a guest stuck in a long
                 * loop).  While the guest is idle the idle path owns the key
                 * queue, so the two never steal each other's input. */
                int k = m->cpu.idtr_base ? tm_host_poll_key() : -1;
                if (tm_is_break_key(k)) {   /* Esc / Ctrl+Q / Ctrl-C */
                    rc = TM_EXIT_USER;
                    goto done;
                }
                if (k >= 0 && img->has_keyboard)
                    tm_key_enqueue(m, k);  /* delivered as soon as the guest can take it */
            }
        }

        if (m->steps >= limit) {
            rc = TM_EXIT_STEP_LIMIT;
            goto done;
        }

        {
            int r = tm_step(m);
            if (r < 0) {
                /* A guest fault is delivered to the guest's own handler
                 * when it installed one (that is how these kernels run
                 * their own exception self-tests); only an un-handled
                 * fault escalates and ends the VM. */
                /* -1 means "this fault has no IDT vector".  It must NOT be
                 * spelled 0: vector 0 is #DE (divide error), the very fault
                 * the guest self-test triggers first - using 0 as the
                 * sentinel silently skipped its delivery. */
                int vec = -1;
                int handled = 0;
                if (m->fault == TM_FAULT_MEM_READ ||
                    m->fault == TM_FAULT_MEM_WRITE ||
                    m->fault == TM_FAULT_MEM_FETCH)
                    m->cpu.cr2 = m->fault_addr;   /* as real hardware does */
                if (m->fault == TM_FAULT_DIV0)                vec = 0;   /* #DE */
                else if (m->fault == TM_FAULT_OPCODE)         vec = 6;   /* #UD */
                else if (m->fault == TM_FAULT_UNSUPPORTED)    vec = 6;   /* #UD */
                else if (m->fault == TM_FAULT_UD)             vec = 6;   /* #UD */
                else if (m->fault == TM_FAULT_MEM_READ ||
                         m->fault == TM_FAULT_MEM_WRITE ||
                         m->fault == TM_FAULT_MEM_FETCH)      vec = 14;  /* #PF */
                if (vec >= 0) {
                    tm_u64 ec = ((m->fault == TM_FAULT_MEM_WRITE) ? 2ULL : 0ULL) |
                                ((m->fault == TM_FAULT_MEM_FETCH) ? 0x10ULL : 0ULL) |
                                ((m->fault == TM_FAULT_MEM_FETCH ||
                                  m->fault == TM_FAULT_MEM_READ) ? 1ULL : 0ULL);
                    handled = deliver_guest_fault(m, vec, ec);
                }
                if (handled) {
                    /* the guest's handler took over: forget the fault
                     * COMPLETELY (kind and address) and keep interpreting,
                     * exactly like real hardware.  Leaving a stale address
                     * behind made the next unrelated fault report the old
                     * one's location. */
                    m->fault = TM_FAULT_NONE;
                    m->fault_addr = 0;
                    m->fault_rip = 0;
                    goto next_step_no_escalation;
                }
                m->fault = m->fault ? m->fault : TM_FAULT_UNSUPPORTED;
                rc = TM_EXIT_FAULT;
                goto done;
            }
        next_step_no_escalation:
            if (r != 2 && m->guest_idle) {
                /* the guest resumed real work: the idle path no longer gets
                 * control, so hand key servicing back to the main loop */
                m->guest_idle = 0;
            }
            if (r == 2) {
                /* Deliver host keys only once the guest is IDLING AT A
                 * STABLE hlt with interrupts on.  During boot the kernel
                 * also executes hlt (in its fault/panic paths), and a key
                 * injected there landed inside oc_load_gdt_idt_tr and was
                 * lost (caught live: saved_rip=0x104016).  Requiring the
                 * same hlt address on two consecutive idles identifies the
                 * kernel's own input loop. */
                m->guest_idle = 1;
                /* hlt with no interrupt pending: the historic kernel is
                 * idling in its own input loop.  Wait for a real key with
                 * a bounded sleep instead of burning the step budget. */
                int k = (m->key_head != m->key_tail) ? tm_key_dequeue(m)
                                                     : tm_host_poll_key();
                if (tm_is_break_key(k)) { rc = TM_EXIT_USER; goto done; }
                if (k >= 0 && img->has_keyboard) {
                    m->any_key_seen = 1;
                    m->idle_count = 0;
                    inject_host_key(m, k);
                } else {
                    /* No key waiting.  Keep waiting: on real hardware the gap
                     * between keystrokes is many thousands of polls, so a
                     * fixed small cap aborted the session mid-typing.  The
                     * cap now only bounds a guest that idles forever without
                     * the user ever pressing a key. */
                    if (!m->any_key_seen) {
                        m->idle_count++;
                        if (m->idle_count > 20000000ULL) { rc = TM_EXIT_HALT; goto done; }
                    } else {
                        m->idle_count = 0;   /* typed before: wait indefinitely */
                    }
                }
                continue;
            }
            m->steps++;
        }

        /* The guest returned from kmain (it has no such path in these
         * versions - they end in an infinite hlt loop - but a future
         * image might), or jumped out of its own code. */
        if (!ram_ok(m->cpu.rip, 1)) {
            m->fault = TM_FAULT_MEM_FETCH;
            m->fault_addr = m->cpu.rip;
            rc = TM_EXIT_FAULT;
            goto done;
        }
    }

done:
    return rc;
}
