#!/usr/bin/env python3
"""WP-11b-fix1 (KI-WP11B-11): check the page-directory values of an
instrumented hit against the symbol table of the kernel that ran.

The kernel ELF is carved out of the debug ISO that produced the hit log
(the largest ELF64 image embedded in the ISO), so the lookup uses that
build's own symbols, not another build's.  For every distinct
"fork ANOMALY pt frame impossible ... pd[N]=0x..." line of the hit log
the script prints the owning symbol and offset, the section, and whether
the value lies inside that build's boot stack.

Nothing here touches any token or manual.

Usage: fix1_ki11_symbol_check.py <debug-iso> <hit-log> <out-file>
Needs nm and readelf in PATH (the OC_TOOLS bin directory).
"""
import os
import re
import struct
import subprocess
import sys
from collections import Counter

ISO, LOG, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
lines = []


def say(s=""):
    lines.append(s)
    print(s)


# ---- 1. carve the largest kernel ELF out of the ISO ------------------
d = open(ISO, "rb").read()
best = None
i = 0
while True:
    i = d.find(b"\x7fELF", i)
    if i < 0:
        break
    if d[i + 4] == 2 and d[i + 5] == 1:
        e_type, e_machine = struct.unpack_from("<HH", d, i + 16)
        e_shoff, = struct.unpack_from("<Q", d, i + 40)
        e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", d, i + 58)
        if e_machine == 62 and e_shnum >= 12 and i > 0x100000:
            end = 0
            for k in range(e_shnum):
                sh_type, = struct.unpack_from("<I", d, i + e_shoff + k * e_shentsize + 4)
                sh_offset, sh_size = struct.unpack_from("<QQ", d, i + e_shoff + k * e_shentsize + 24)
                if sh_type != 8:
                    end = max(end, sh_offset + sh_size)
            end = max(end, e_shoff + e_shnum * e_shentsize)
            if best is None or end > best[1]:
                best = (i, end)
    i += 4
if best is None:
    raise SystemExit("no kernel ELF found in " + ISO)
elf = os.path.join(os.path.dirname(os.path.abspath(OUT)), ".carved-kernel.elf")
open(elf, "wb").write(d[best[0]:best[0] + best[1]])
import hashlib
say("debug ISO  : %s" % os.path.basename(ISO))
say("iso sha256 : %s" % hashlib.sha256(d).hexdigest())
say("kernel ELF: embedded at ISO offset 0x%x, %d bytes, carved out for nm/readelf" % (best[0], best[1]))

# ---- 2. symbols and sections of that kernel -------------------------
syms = []
for l in subprocess.run(["nm", "-n", elf], capture_output=True, text=True).stdout.splitlines():
    p = l.split()
    if len(p) == 3 and p[0].strip() and p[1] not in ("U", "w", "v", "N", "n"):
        syms.append((int(p[0], 16), p[2]))
syms.sort()
named = {}
for a, n in syms:
    named.setdefault(n, a)
secs = []
for l in subprocess.run(["readelf", "-S", "-W", elf], capture_output=True, text=True).stdout.splitlines():
    p = l.split()
    if len(p) > 7 and p[0].startswith("[") and p[2].startswith("."):
        try:
            secs.append((p[2], int(p[4], 16), int(p[6], 16)))
        except ValueError:
            pass


def owner(a):
    prev = [x for x in syms if x[0] <= a]
    if not prev:
        return "no symbol below"
    return "%s+0x%x" % (prev[-1][1], a - prev[-1][0])


def section(a):
    for n, s, sz in secs:
        if s <= a < s + sz:
            return "%s+0x%x" % (n, a - s)
    return "no section of the ELF"


bot = named.get("__boot_stack_bottom", named["__boot_pd"] + 4 * 4096)   # local label; = __boot_pd + 16 KiB
top = named["__boot_stack_top"]
say("")
say("that build: __boot_stack_bottom=0x%x __boot_stack_top=0x%x (%d bytes) __end_of_kernel=0x%x" %
    (bot, top, top - bot, named["__end_of_kernel"]))
say("            __boot_pd=0x%x (4 tables of 4 KiB; table #3, the 3-4 GiB window, ends at 0x%x = the stack bottom)" %
    (named["__boot_pd"], bot))
say("            core_sched_tick=0x%x arch_isr_common=0x%x exec_one_term=0x%x" %
    (named["core_sched_tick"], named["arch_isr_common"], named["exec_one_term"]))

# ---- 3. the values the hit printed ----------------------------------
raw = open(LOG, "rb").read().decode("utf-8", "replace")
raw = re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", raw).replace("\r", "")
vals = Counter()
for m in re.finditer(r"fork ANOMALY pt frame impossible.*?pd\[(\d+)\]=([0-9a-f]{16})", raw):
    vals[(int(m.group(1)), int(m.group(2), 16))] += 1
say("")
say("hit log %s: %d distinct damaged entries.  Each line was captured twice by the" % (os.path.basename(LOG), len(vals)))
say("serial log; 'in 60 forks' below means every one of that boot's 60 forks saw the same entry:")
say("entry position: table #3 occupies the 4 KiB that end exactly at __boot_stack_bottom;")
say("pd[511] is its last 8 bytes (stack bottom - 8); pd[N] is 8*(512-N) bytes below the stack bottom.")
for (idx, v), c in sorted(vals.items()):
    say("  pd[%d]=0x%09x  in %d forks  %s" % (idx, v, c // 2, owner(v)))
    say("                 section: %-22s in the boot stack range: %s; entry sits %d bytes below the stack bottom" %
        (section(v), "yes (stack bottom + 0x%x)" % (v - bot) if bot <= v < top else "no", 8 * (512 - idx)))
say("")
os.remove(elf)
open(OUT, "w", encoding="utf-8").write("\n".join(lines) + "\n")
