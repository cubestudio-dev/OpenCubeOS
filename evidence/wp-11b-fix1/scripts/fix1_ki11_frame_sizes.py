#!/usr/bin/env python3
"""WP-11b-fix1 (KI-WP11B-11): frame sizes of the AML interpreter functions
in a kernel ELF, and the stack cost of one nested AML method level.

Reads the prologue of each function (pushed registers and 'sub $N,%rsp')
from objdump output; a frame is the return address (8 bytes) plus those.

Nothing here touches any token or manual.

Usage: fix1_ki11_frame_sizes.py <kernel-elf> <aml-max-call-depth.h> <out-file>
Needs objdump and nm in PATH (the OC_TOOLS bin directory).
"""
import hashlib
import os
import re
import subprocess
import sys

ELF, HDR, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
lines = []


def say(s=""):
    lines.append(s)
    print(s)


d = subprocess.run(["objdump", "-d", "--no-show-raw-insn", ELF], capture_output=True, text=True).stdout
ins = []
for l in d.splitlines():
    m = re.match(r"\s*([0-9a-f]+):\t(.*)", l)
    if m:
        ins.append((int(m.group(1), 16), m.group(2).strip()))
syms = {}
for l in subprocess.run(["nm", "-n", ELF], capture_output=True, text=True).stdout.splitlines():
    p = l.split()
    if len(p) == 3 and p[1] in "tTwW":
        syms.setdefault(p[2], int(p[0], 16))
starts = sorted(syms.values())
depth = int(re.search(r"#define\s+AML_MAX_CALL_DEPTH\s+(\d+)",
                     open(HDR, encoding="utf-8").read()).group(1))

say("kernel ELF : %s" % os.path.basename(ELF))
say("elf sha256 : %s" % hashlib.sha256(open(ELF, "rb").read()).hexdigest())
say("source    : objdump -d of that ELF; a frame = return address (8) + pushed registers + 'sub $N,%rsp'")
total = 0
for fn in ("exec_one_term", "call_method", "exec_range.isra.0"):
    s = syms[fn]
    e = min(x for x in starts if x > s)
    pro = [(a, t) for a, t in ins if s <= a < s + 64 and (t.startswith("push") or t.startswith("sub"))]
    pushes = [t for a, t in pro if t.startswith("push") and "%rsp" not in t]
    subs = [int(t.split("$")[1].split(",")[0], 16) for a, t in pro if t.startswith("sub") and "%rsp" in t]
    local = subs[0] if subs else 0
    frame = 8 + 8 * len(pushes) + local
    total += frame
    selfcalls = [a for a, t in ins if s <= a < e and t.startswith("call") and t.split()[-1].split("+")[0].strip("<>") == fn]
    say("%-18s 0x%x-0x%x  pushes=%d  sub $0x%x (%d)  frame=%d bytes%s" %
        (fn, s, e, len(pushes), local, local, frame, ("; calls itself at %d sites" % len(selfcalls)) if selfcalls else ""))
say("one nested AML method level = exec_one_term frame + call_method frame + exec_range frame = %d bytes" % total)
say("AML_MAX_CALL_DEPTH (%s) = %d -> up to %d bytes of nesting alone" % (os.path.basename(HDR), depth, depth * total))
open(OUT, "w", encoding="utf-8").write("\n".join(lines) + "\n")
