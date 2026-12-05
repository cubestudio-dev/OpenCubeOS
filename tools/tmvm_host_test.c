/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-happy-new-year-2027
 * File: tools/tmvm_host_test.c
 * Purpose: host-side harness for the TM-VM interpreter.
 *
 * This is how the interpreter is VERIFIED (not eyeballed): it links the
 * real ocos/l1apps/tm-vm/tmvm_core.c against a plain host main() and runs
 * the actual historical kernel payloads (tm-vm/assets/wpNN.bin) through
 * it, printing what the guest itself emits on its COM1 hook.
 *
 * Build:  gcc -O2 -std=gnu11 -I ocos/l1apps/tm-vm \
 *             tools/tmvm_host_test.c ocos/l1apps/tm-vm/tmvm_core.c \
 *             ocos/l1apps/tm-vm/tmvm_sha256.c -o build/tmvm_host_test
 * Run:    build/tmvm_host_test ocos/l1apps/tm-vm/assets/wp01.bin <entry> ...
 *
 * The harness is also where the ISOLATION tests live: tm_run returns a
 * TM_EXIT_* code for a runaway guest and the process survives, which is
 * the property the spec demands (a TM-VM fault may never take the host
 * down).  A .bss guest RAM of 4 MiB means the harness needs no privileges.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tmvm.h"

/* ---- host glue the interpreter calls ------------------------------ */
void tm_host_putc(tm_u8 c)
{
    fputc((int)c, stdout);
    fflush(stdout);
}

/* No real keyboard in the harness: a key script can be fed through
 * TMVM_KEYS so the interactive path can be exercised deterministically. */
static const char *g_keys;
static int g_key_pos;

int tm_host_poll_key(void)
{
    if (!g_keys) return -1;
    if (!g_keys[g_key_pos]) return -1;
    return (unsigned char)g_keys[g_key_pos++];
}

/* Non-destructive peek: the circuit breaker must be able to observe Esc
 * without eating an ordinary keystroke. */
int tm_host_peek_key(void)
{
    if (!g_keys) return -1;
    if (!g_keys[g_key_pos]) return -1;
    return (unsigned char)g_keys[g_key_pos];
}

int tm_host_net_tx(const tm_u8 *frame, tm_u32 len)
{
    printf("[host-net-tx %u bytes]", len);
    if (len >= 14) {
        printf(" dst=%02x:%02x:%02x:%02x:%02x:%02x",
               frame[0], frame[1], frame[2], frame[3], frame[4], frame[5]);
    }
    printf("\n");
    fflush(stdout);
    return 0;
}

/* ---- a tiny JSON field reader so the harness takes the SAME
 * metadata file the application uses (no second copy of the truth) -- */
static int json_bool(const char *buf, const char *key, int dflt)
{
    char pat[64];
    const char *p;
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    p = strstr(buf, pat);
    if (!p) return dflt;
    p = strchr(p, ':');
    if (!p) return dflt;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    if (!strncmp(p, "true", 4))  return 1;
    if (!strncmp(p, "false", 5)) return 0;
    return (int)strtol(p, NULL, 10) != 0;
}

static long json_num(const char *buf, const char *key, long dflt)
{
    char pat[64];
    const char *p;
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    p = strstr(buf, pat);
    if (!p) return dflt;
    p = strchr(p, ':');
    if (!p) return dflt;
    return strtol(p + 1, NULL, 10);
}

static char *read_file(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *b;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = (char *)malloc((size_t)n + 1);
    if (!b) { fclose(f); return NULL; }
    if (fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); fclose(f); return NULL; }
    b[n] = 0;
    fclose(f);
    if (out_len) *out_len = (size_t)n;
    return b;
}

int main(int argc, char **argv)
{
    char *bin = NULL, *meta = NULL;
    size_t bin_len = 0, meta_len = 0;
    static tm_seg segs[8];
    int nsegs = 0, i;
    tm_image img;
    int rc;
    char meta_path[512];

    if (argc < 2) {
        fprintf(stderr,
            "usage: %s <assets>/wpNN.bin [max_steps]\n"
            "       reads <assets>/wpNN.json next to the .bin\n", argv[0]);
        return 2;
    }

    bin = read_file(argv[1], &bin_len);
    if (!bin) { fprintf(stderr, "cannot read %s\n", argv[1]); return 2; }

    snprintf(meta_path, sizeof(meta_path), "%s", argv[1]);
    {
        char *dot = strrchr(meta_path, '.');
        if (dot) strcpy(dot, ".json");
    }
    meta = read_file(meta_path, &meta_len);
    if (!meta) { fprintf(stderr, "cannot read %s\n", meta_path); free(bin); return 2; }

    /* segments: offset/vaddr/filesz/memsz appear in document order, one
     * object per PT_LOAD - exactly what gen_tmvm_assets.py emits. */
    for (i = 0; i < 8; i++) {
        long off, va, fs, ms;
        char key[64];
        snprintf(key, sizeof(key), "\"offset\"");
        {
            const char *p = meta;
            int seen = -1;
            while ((p = strstr(p, key)) != NULL) {
                seen++;
                if (seen == i) break;
                p += strlen(key);
            }
            if (!p) break;
            off = json_num(p, "offset", 0);
            va  = json_num(p, "vaddr", 0);
            fs  = json_num(p, "filesz", 0);
            ms  = json_num(p, "memsz", 0);
        }
        segs[i].offset = (tm_u32)off;
        segs[i].vaddr  = (tm_u64)va;
        segs[i].filesz = (tm_u32)fs;
        segs[i].memsz  = (tm_u32)ms;
        segs[i].flags  = 5;
        nsegs++;
    }
    if (nsegs == 0) { fprintf(stderr, "no segments parsed from %s\n", meta_path); return 2; }

    if (getenv("TMVM_KEYS")) g_keys = getenv("TMVM_KEYS");

    /* the interpreter no longer owns a static guest RAM: the caller supplies
     * it, exactly as the ring-3 application does with its mmap() */
    {
        static tm_u8 host_ram[TM_RAM_SIZE];
        if (tm_provide_ram(host_ram, TM_RAM_SIZE) != 0) {
            fprintf(stderr, "cannot provide guest RAM\n");
            return 2;
        }
    }

    memset(&img, 0, sizeof(img));
    img.name = argv[1];
    img.entry = (tm_u64)json_num(meta, "c_entry", 0);
    if (!img.entry) img.entry = (tm_u64)json_num(meta, "entry", 0);
    img.payload_sz = (tm_u64)bin_len;
    img.segs = segs;
    img.nsegs = nsegs;
    img.has_keyboard = json_bool(meta, "has_keyboard", 0);
    img.has_network  = json_bool(meta, "has_network", 0);
    img.sha256 = "";
    /* the harness supplies the payload directly (the application reads it
     * from the release disk and verifies it against the same hash) */
    if (tm_provide_payload((const tm_u8 *)bin, (tm_u32)bin_len) != 0) {
        fprintf(stderr, "cannot provide payload\n");
        return 2;
    }

    printf("=== TM-VM host harness: %s\n", argv[1]);
    printf("=== entry=0x%llx payload=%zu nsegs=%d kbd=%d net=%d\n",
           (unsigned long long)img.entry, bin_len, nsegs,
           img.has_keyboard, img.has_network);
    printf("=== guest output begins\n");

    if (getenv("TMVM_TRACE")) {
        /* single-step the named guest addresses and report what happens */
        unsigned long long a1 = strtoull(getenv("TMVM_TRACE"), NULL, 0);
        unsigned long long a2 = getenv("TMVM_TRACE2") ?
                                strtoull(getenv("TMVM_TRACE2"), NULL, 0) : 0;
        static tm_machine mm;
        tm_machine *mp = &mm;
        if (tm_load(mp, &img) != 0) { printf("load failed\n"); return 1; }
        for (unsigned long long i = 0; i < 20000000ULL; i++) {
            unsigned long long rip = mp->cpu.rip;
            if (rip == a1 || (a2 && rip == a2)) {
                printf("=== TRACE hit rip=0x%llx idtr=0x%llx gdtr=0x%llx\n",
                       rip, (unsigned long long)mp->cpu.idtr_base,
                       (unsigned long long)mp->cpu.gdtr_base);
            }
            {
                static int gdtr_done, idtr_done;
                if (mp->cpu.gdtr_base && !gdtr_done) {
                    printf("=== FIRST gdtr base=0x%llx limit=0x%x at rip=0x%llx\n",
                           (unsigned long long)mp->cpu.gdtr_base,
                           mp->cpu.gdtr_limit,
                           (unsigned long long)mp->cpu.rip);
                    gdtr_done = 1;
                }
                if (mp->cpu.idtr_base && !idtr_done) {
                    printf("=== FIRST idtr base=0x%llx limit=0x%x at rip=0x%llx\n",
                           (unsigned long long)mp->cpu.idtr_base,
                           mp->cpu.idtr_limit,
                           (unsigned long long)mp->cpu.rip);
                    idtr_done = 1;
                }
            }
            if (rip == 0x104000ULL && !a2) {
                printf("=== at helper: rdi=0x%llx rsi=0x%llx\n",
                       (unsigned long long)mp->cpu.r[7],
                       (unsigned long long)mp->cpu.r[6]);
            }
            {
                int r = tm_step(mp);
                if (r < 0) {
                    printf("=== stopped: fault=%d rip=0x%llx idtr=0x%llx gdtr=0x%llx\n",
                           mp->fault, (unsigned long long)mp->cpu.rip,
                           (unsigned long long)mp->cpu.idtr_base,
                           (unsigned long long)mp->cpu.gdtr_base);
                    break;
                }
            }
        }
        printf("=== final idtr=0x%llx gdtr=0x%llx\n",
               (unsigned long long)mp->cpu.idtr_base,
               (unsigned long long)mp->cpu.gdtr_base);
        return 0;
    }
    rc = tm_run(&img, argc >= 3 ? strtoull(argv[2], NULL, 10) : 20000000ULL);

    printf("\n=== guest output ends\n");
    {
        const tm_machine *m = tm_last_machine();
        printf("=== exit=%d (%s) steps=%llu serial_chars=%llu io_in=%llu io_out=%llu\n",
               rc,
               rc == TM_EXIT_DONE ? "done" :
               rc == TM_EXIT_HALT ? "halt" :
               rc == TM_EXIT_USER ? "user-break" :
               rc == TM_EXIT_STEP_LIMIT ? "step-limit" :
               rc == TM_EXIT_FAULT ? "fault" : "io-error",
               (unsigned long long)m->steps,
               (unsigned long long)m->serial_chars,
               (unsigned long long)m->io_in,
               (unsigned long long)m->io_out);
        {
            unsigned long long a = 0x1104e0;
            const tm_u8 *rr = tm_ram();
            unsigned h, t;
            memcpy(&h, rr + 0x1104e4, 4);
            memcpy(&t, rr + 0x1104e0, 4);
            printf("=== guest kbd ring head=%u tail=%u (0x110500 first bytes: %02x %02x)\n",
                   h, t, rr[0x110500], rr[0x110501]);
            (void)a;
        }
        printf("=== irq_depth=%d keyq=%d\n", m->irq_depth, (m->key_tail - m->key_head + 64) % 64);
        printf("=== irq_injected=%llu kbd_out=0x%x ints_on=%d idle=%llu keypos=%d\n",
               (unsigned long long)m->irq_injected, m->kbd_out, m->ints_on,
               (unsigned long long)m->idle_count, g_key_pos);
        printf("=== idtr_base=0x%llx limit=0x%x gdtr_base=0x%llx\n",
               (unsigned long long)m->cpu.idtr_base, m->cpu.idtr_limit,
               (unsigned long long)m->cpu.gdtr_base);
        if (getenv("TMVM_RSP_TRACE")) {
            printf("=== final: rsp=0x%llx\n", (unsigned long long)m->cpu.r[4]);
        }
        if (getenv("TMVM_RSP_SAMPLES")) {
            printf("=== final rsp=0x%llx irq_depth=%d\n",
                   (unsigned long long)m->cpu.r[4], m->irq_depth);
        }
        if (rc == TM_EXIT_FAULT && getenv("TMVM_TRACE_LAST")) {
            int pos = m->trace_pos, i;
            printf("=== cur_insn=0x%llx fault_rip=0x%llx fault_addr=0x%llx\n",
                   (unsigned long long)m->cur_insn,
                   (unsigned long long)m->fault_rip,
                   (unsigned long long)m->fault_addr);
            printf("=== last %d guest rips (oldest first):\n", TM_TRACE_DEPTH);
            printf("=== 32 dwords at guest stack 0x37fe80..0x37ff20:\n   ");
            {
                const tm_u8 *r = tm_ram();
                for (i = 0; i < 32; i++) {
                    unsigned long long v;
                    memcpy(&v, r + 0x37fe80 + i * 8, 8);
                    printf(" 0x%llx", v);
                    if ((i & 3) == 3) printf("\n   ");
                }
                printf("\n");
            }
            for (i = 0; i < TM_TRACE_DEPTH; i++) {
                int idx = (pos + i) % TM_TRACE_DEPTH;
                tm_u64 a = m->trace[idx];
                const tm_u8 *r = tm_ram();
                printf("   0x%llx  bytes:", (unsigned long long)a);
                for (int k = 0; k < 6; k++) printf(" %02x", r[a + (unsigned)k]);
                printf("\n");
            }
        }
        if (rc == TM_EXIT_FAULT) {
            printf("=== rax=0x%llx rdx=0x%llx rcx=0x%llx\n",
                   (unsigned long long)m->cpu.r[0],
                   (unsigned long long)m->cpu.r[2],
                   (unsigned long long)m->cpu.r[1]);
            printf("=== rsp=0x%llx rbp=0x%llx\n",
                   (unsigned long long)m->cpu.r[4],
                   (unsigned long long)m->cpu.r[5]);
            printf("=== fault: %s at rip=0x%llx addr=0x%llx opcode=0x%x\n",
                   tm_fault_name(m->fault),
                   (unsigned long long)m->fault_rip,
                   (unsigned long long)m->fault_addr,
                   m->fault_opcode);
        }
    }
    if (getenv("TMVM_DUMP_IDT33")) {
        const tm_u8 *r = tm_ram();
        tm_u64 base = tm_last_machine()->cpu.idtr_base;
        printf("=== idtr=0x%llx gate33 @0x%llx:", (unsigned long long)base,
               (unsigned long long)(base + 33 * 16));
        for (int i = 0; i < 16; i++) printf(" %02x", r[base + 33 * 16 + i]);
        printf("\n");
    }
    if (getenv("TMVM_DUMP_MBI")) {
        const tm_u8 *ram = tm_ram();
        const tm_u8 *t = ram + TM_MBI_ADDR + 72;
        int i;
        printf("=== mbi fb tag:");
        for (i = 0; i < 44; i++) printf(" %02x", t[i]);
        printf("\n=== mbi[28]=%u mbi[29]=%u mbi[30]=%u mbi[31]=%u\n",
               t[28], t[29], t[30], t[31]);
    }
    if (getenv("TMVM_DUMP_ADDR")) {
        unsigned long long a = strtoull(getenv("TMVM_DUMP_ADDR"), NULL, 0);
        const tm_u8 *ram = tm_ram();
        int n = getenv("TMVM_DUMP_LEN") ? atoi(getenv("TMVM_DUMP_LEN")) : 32;
        printf("=== ram[0x%llx] (%d bytes):", a, n);
        for (int i = 0; i < n; i++) printf(" %02x", ram[a + (unsigned)i]);
        printf("\n");
    }
    free(bin);
    free(meta);
    return rc == TM_EXIT_DONE || rc == TM_EXIT_HALT ||
           rc == TM_EXIT_STEP_LIMIT ? 0 : 1;
}
