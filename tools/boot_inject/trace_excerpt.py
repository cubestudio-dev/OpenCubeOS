#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""The kernel's IDE probe sequence out of a QEMU
trace (`-d trace:ide_* -D <file> -msg timestamp=on`), condensed.

The raw trace is ~300 MB per boot (SeaBIOS reads the whole image through
the ATAPI PACKET command); this keeps what a reader needs in order to see
the probe sequence of the kernel: control-register writes (every software
reset), drive-select writes and their read-backs, the resets a bottom half
of the emulator's main loop executed (`ide_reset`: two lines per channel,
both units), the status reads (consecutive equal lines collapsed into one
with a count), the signature reads (Cylinder Low / High) and the commands.

Promoted from the WP-11b-fix2 evidence to tools/ in WP-11b-fix3
(KI-WP11B-34); the logic is unchanged.

Usage: trace_excerpt.py <trace-file> <out-file> [<max-lines>]
The window starts 3 trace lines before the first software reset of the
kernel (the first `Device Control` write of 0x04: SeaBIOS writes 0x08 and
0x0a) and ends at the first PACKET command (cmd 0xa0).
"""
import re
import sys

src, out = sys.argv[1:3]
limit = int(sys.argv[3]) if len(sys.argv) > 3 else 200
KEEP = re.compile(r"ide_ctrl_write|Device/Head|ide_reset|Status\)|Cylinder|Alt Status|ide_bus_exec_cmd")
LINE = re.compile(r"(\d+)@(\d+)\.(\d+):(\S+) (.*)")

kept = []          # (trace line no, seconds.micro (within the second), kind, text)
first = None
with open(src, encoding="latin-1") as f:
    for n, l in enumerate(f, 1):
        if first is None:
            if "Device Control); val 0x04" in l:
                first = n
            continue
        if n < first - 3:
            continue
        if KEEP.search(l):
            m = LINE.match(l.rstrip("\n"))
            text = re.sub(r"; bus 0x[0-9a-f]+", "", m.group(5))
            text = re.sub(r"; state 0x[0-9a-f]+", "", text).replace("IDE PIO ", "")
            ts = (int(m.group(2)) % 1000) + int(m.group(3)) / 1e6
            kept.append([n, ts, m.group(4), text])
            if m.group(4) == "ide_bus_exec_cmd" and "cmd 0xa0" in text:
                break
            if len(kept) > 6000:
                break
if not kept:
    raise SystemExit("no kernel software reset found in %s" % src)

# consecutive equal lines collapse into one row with a count (a status poll);
# the value read or written stays in the shape, so a change of value starts
# a new row; resets are listed one per line (which unit the main loop reset)
rows = []
for k in kept:
    kind, text = k[2], k[3]
    ptrs = re.findall(r"0x[0-9a-f]{6,}", text)
    shape = kind + " " + re.sub(r"0x[0-9a-f]{6,}", "@", text)
    no_collapse = kind == "ide_reset"
    if not no_collapse and rows and rows[-1][0] == shape:
        r = rows[-1]
        r[2] = k[1]
        r[3] += 1
    else:
        rows.append([shape, k[1], k[1], 1, kind, text])

# a repeated two-line cycle (a select write and its read-back: the unit did
# not take it yet) is one row: "wr ... / rd ...  x<N>"
cyc = []
i = 0
while i < len(rows):
    r = rows[i]
    if (i + 3 < len(rows) and "Device/Head" in r[5] and r[5].startswith("wr ")
            and rows[i + 1][5].startswith("rd ") and rows[i + 2][0] == r[0]
            and rows[i + 3][0] == rows[i + 1][0]):
        j = i
        n = 0
        while (j + 3 < len(rows) and rows[j][0] == r[0] and rows[j + 1][0] == rows[i + 1][0]):
            j += 2
            n += 1
        cyc.append(["cycle", r[1], rows[j - 1][2], n, "cycle", r[5] + "  /  " + rows[i + 1][5]])
        i = j
    else:
        cyc.append(r)
        i += 1
rows = cyc

with open(out, "w", encoding="utf-8") as f:
    f.write("condensed from %s by tools/boot_inject/trace_excerpt.py: trace lines %d..%d\n"
            % (src, kept[0][0], kept[-1][0]))
    f.write("time: the emulator's own host clock (seconds.microseconds, truncated to the second);\n"
            "'ide_reset' lines are resets EXECUTED by the emulator's main loop (one per unit);\n"
            "'Device/Head' lines are drive-select writes and their read-backs; x<N> counts\n"
            "consecutive equal lines (a status poll).\n")
    for shape, t0, t1, cnt, kind, text in rows[:limit]:
        ts = ("%.6f" % t0) if cnt == 1 else ("%.6f .. %.6f" % (t0, t1))
        extra = ("  x%d" % cnt) if cnt > 1 else ""
        name = "" if text.startswith(("rd ", "wr ")) else (kind + " ")
        f.write("%10s  %s%s%s\n" % (ts, name, text, extra))
print("wrote %s: %d rows" % (out, min(len(rows), limit)))
