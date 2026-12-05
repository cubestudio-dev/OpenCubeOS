#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""
tmvm_test.py: the acceptance battery for the TM-VM (time machine).

WP-happy-new-year-2027 spec 六.  Every check below is a REAL execution of a
REAL historical kernel binary through the interpreter - nothing here asserts
on recorded text.

Run:  python3 tools/tmvm_test.py [--verbose]
Exit: number of failed checks (0 = all green).

Checks:
  1 build      - the interpreter + assets compile warning-free for the target
  2 assets     - every asset's payload sha256 matches its metadata (the bytes
                 really are the released historical kernel)
  3 wp01-run   - the WP-01 payload really boots: its OWN boot log appears,
                 produced by its own code through the intercepted COM1 hook
  4 wp02-run   - the WP-02 payload really boots to its own `oc>` prompt
  5 wp02-input - typing `help`+Enter reaches WP-02's own command parser and
                 it prints its own command table (real keyboard path:
                 host key -> scancode -> guest IRQ1 -> guest ISR -> guest echo)
  6 breaker    - Esc aborts immediately (circuit breaker)
  7 isolation  - five hostile guests (infinite loop, wild pointer, div-by-zero,
                 undecodable opcode, bare ret) each end with a named error and
                 the host process survives
"""
import hashlib
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APP = os.path.join(ROOT, "ocos", "l1apps", "tm-vm")
ASSETS = os.path.join(APP, "assets")
BUILD = os.path.join(ROOT, "build")
HARNESS = os.path.join(BUILD, "tmvm_host_test")

VERBOSE = "--verbose" in sys.argv
fails = []


def check(name, ok, detail=""):
    if ok:
        print(f"  PASS  {name}" + (f"   {detail}" if detail and VERBOSE else ""))
    else:
        print(f"  FAIL  {name}   {detail}")
        fails.append(name)
    return ok


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def build_harness():
    print("[1] build the interpreter for the host")
    cc = ["gcc", "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
          "-I", APP,
          os.path.join(ROOT, "tools", "tmvm_host_test.c"),
          os.path.join(APP, "tmvm_core.c"),
          os.path.join(APP, "tmvm_sha256.c"),
          "-o", HARNESS]
    r = run(cc)
    check("build", r.returncode == 0, r.stderr.strip()[:400])
    return r.returncode == 0


def check_assets():
    print("[2] verify every asset is the released historical binary")
    ok_all = True
    for name in sorted(os.listdir(ASSETS)):
        if not name.endswith(".json"):
            continue
        meta = json.load(open(os.path.join(ASSETS, name), encoding="utf-8"))
        binp = os.path.join(ASSETS, meta["name"] + ".bin")
        if not os.path.exists(binp):
            ok_all &= check(f"asset {meta['name']}", False, "payload missing")
            continue
        data = open(binp, "rb").read()
        got = hashlib.sha256(data).hexdigest()
        ok = got == meta["payload_sha256"] and len(data) == meta["payload_size"]
        ok_all &= check(f"asset {meta['name']} sha256", ok,
                        "" if ok else f"got {got}")
    return ok_all


def run_image(name, keys=None, budget=400000000, timeout=600):
    env = dict(os.environ)
    if keys is not None:
        env["TMVM_KEYS"] = keys
    return run([HARNESS, os.path.join(ASSETS, name + ".bin"), str(budget)],
               env=env, timeout=timeout)


def check_wp01():
    print("[3] WP-01 really boots (its own boot log)")
    r = run_image("wp01", budget=60000000)
    out = r.stdout
    # strings that can only come from the WP-01 kernel's own code paths
    need = ["Open Cube OS WP-01 kmain entered",
            "Open Cube OS  [WP-01]",
            "extension API: console hook"]
    ok = all(s in out for s in need)
    ok &= ("exit=2 (halt)" in out)
    return check("wp01 boot log", ok, "" if ok else out[-500:])


ALL_IMAGES = ["wp01", "wp02", "wp04", "wp06", "wp09", "v100"]

# strings that can only be printed by each image's OWN code
BOOT_MARK = {
    "wp01": "Open Cube OS  [WP-01]",
    "wp02": "Open Cube OS  [WP-02]",
    "wp04": "Open Cube OS  [3.0.0-WP04]",
    "wp06": "Open Cube OS  [WP-06]",
    "wp09": "Open Cube OS  [WP-09]",
    "v100": "Open Cube OS  [1.0.0]",
}


def check_all_six():
    """Every carried release must really boot from its own entry point."""
    print("[3b] all six historical releases really start")
    ok_all = True
    for name in ALL_IMAGES:
        r = run_image(name, budget=40000000)
        out = r.stdout
        ok = BOOT_MARK[name] in out
        # and it must not have died on an un-handled guest fault
        ok = ok and "exit=5 (fault)" not in out
        ok_all &= check(f"{name} boots", ok,
                        "" if ok else out[-300:])
    return ok_all


def check_wp02():
    print("[4] WP-02 really boots to its own prompt")
    r = run_image("wp02", budget=400000000)
    out = r.stdout
    need = ["Open Cube OS WP-02 kmain entered",
            "PS/2 keyboard (scancode set 1 -> ASCII)........... OK",
            "Open Cube OS WP-02 ready. Type 'help' for commands.",
            "oc> "]
    ok = all(s in out for s in need)
    return check("wp02 boot to oc>", ok, "" if ok else out[-600:])


def check_interaction():
    print("[5] WP-02 keyboard: typing 'help' runs WP-02's own parser")
    r = run_image("wp02", keys="help\r", budget=400000000)
    out = r.stdout
    # the command table below is printed by WP-02's own help handler
    need = ["oc> help",
            "Commands:",
            "help       - show this message",
            "stats      - show interrupt/timer/exception stats",
            "echo <text> - echo the text back"]
    ok = all(s in out for s in need)
    ok &= "irq_injected=5" in out or "irq_injected=6" in out
    return check("wp02 real keyboard echo", ok, "" if ok else out[-800:])


def check_breaker():
    print("[6] circuit breaker: Esc aborts and returns")
    r = run_image("wp02", keys="hel\x1b", budget=400000000)
    out = r.stdout
    ok = "exit=3 (user-break)" in out
    return check("Esc circuit breaker", ok, "" if ok else out[-400:])


ISOLATION_SRC = r'''
#include <stdio.h>
#include <string.h>
#include "tmvm.h"
void tm_host_putc(tm_u8 c){ (void)c; }
int tm_host_poll_key(void){ return -1; }
int tm_host_peek_key(void){ return -1; }
int tm_host_net_tx(const tm_u8*f,tm_u32 l){ (void)f;(void)l; return 0; }
static tm_seg g_seg;
static tm_image g_img;
static int run_code(const unsigned char *code, int n, unsigned long long budget)
{
    g_seg.offset = 0; g_seg.vaddr = 0x100000;
    g_seg.filesz = n; g_seg.memsz = n; g_seg.flags = 5;
    memset(&g_img, 0, sizeof g_img);
    g_img.name = "hostile"; g_img.version = "X"; g_img.boot_str = "";
    g_img.payload_sz = (tm_u64)n; g_img.entry = 0x100000;
    g_img.segs = &g_seg; g_img.nsegs = 1; g_img.sha256 = "";
    tm_provide_payload(code, (tm_u32)n);
    return tm_run(&g_img, budget);
}
int main(void)
{
    static tm_u8 host_ram[TM_RAM_SIZE];
    int rc;
    if (tm_provide_ram(host_ram, TM_RAM_SIZE) != 0) {
        printf("no guest RAM\n");
        return 2;
    }
    /* 1: infinite loop */
    { unsigned char c[] = {0xEB, 0xFE};
      rc = run_code(c, sizeof c, 200000);
      printf("loop exit=%d\n", rc); }
    /* 2: wild pointer read */
    { unsigned char c[] = {0x48,0xA1,0x00,0x00,0x00,0xFF,0xFF,0xFF,0xFF,0xFF};
      rc = run_code(c, sizeof c, 200000);
      printf("wild exit=%d fault=%s\n", rc, tm_fault_name(tm_last_machine()->fault)); }
    /* 3: divide by zero, no handler */
    { unsigned char c[] = {0x31,0xC9, 0xF7,0xF1};
      rc = run_code(c, sizeof c, 200000);
      printf("div0 exit=%d fault=%s\n", rc, tm_fault_name(tm_last_machine()->fault)); }
    /* 4: undecodable opcode */
    { unsigned char c[] = {0x0F,0xFF,0x0F,0xFF};
      rc = run_code(c, sizeof c, 200000);
      printf("opc exit=%d\n", rc); }
    /* 5: bare ret with a clean stack (walks off the end of memory) */
    { unsigned char c[] = {0xC3};
      rc = run_code(c, sizeof c, 200000);
      printf("ret exit=%d\n", rc); }
    printf("ALIVE\n");
    return 0;
}
'''


def check_isolation():
    print("[7] isolation: hostile guests cannot take the host down")
    src = os.path.join(BUILD, "tmvm_isolation.c")
    exe = os.path.join(BUILD, "tmvm_isolation")
    open(src, "w").write(ISOLATION_SRC)
    r = run(["gcc", "-O2", "-std=gnu11", "-I", APP, src,
             os.path.join(APP, "tmvm_core.c"),
             os.path.join(APP, "tmvm_sha256.c"), "-o", exe])
    if r.returncode != 0:
        return check("isolation build", False, r.stderr.strip()[:400])
    r = run([exe], timeout=180)
    out = r.stdout
    ok = (r.returncode == 0 and "ALIVE" in out)
    # every hostile guest must be STOPPED (exit 4 = step limit, 5 = fault)
    ok &= bool(re.search(r"loop exit=[45]\b", out))
    ok &= "wild exit=5 fault=invalid memory read" in out
    ok &= "div0 exit=5 fault=divide error" in out
    ok &= bool(re.search(r"opc exit=5\b", out))
    ok &= bool(re.search(r"ret exit=[45]\b", out))
    return check("isolation battery", ok, "" if ok else out[-500:])


def main():
    if not build_harness():
        print("\ntmvm_test: cannot build the interpreter; aborting")
        return len(fails)
    check_assets()
    check_wp01()
    check_all_six()
    check_wp02()
    check_interaction()
    check_breaker()
    check_isolation()

    print()
    if fails:
        print(f"tmvm_test: {len(fails)} FAILED: {', '.join(fails)}")
    else:
        print("tmvm_test: all checks PASSED")
    return len(fails)


if __name__ == "__main__":
    sys.exit(main())
