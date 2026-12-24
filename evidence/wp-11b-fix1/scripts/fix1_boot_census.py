#!/usr/bin/env python3
"""WP-11b-fix1 (KI-WP11B-13 item 3): census of "boot without programs" boots.

Reads serial logs (one boot per file) and classifies each by what the L1
enumeration printed:

  NORMAL        `L1 apps: N program(s) on disk at /l1apps` with N > 0
  NO-MEDIUM     `root: NO MEDIUM` / `L1 apps: no /l1apps on the medium`
  ZERO-PROGRAMS `L1 apps: 0 program(s) on disk at /l1apps`
  OTHER         the file has no L1 enumeration line at all (not a full boot,
                or several boots in one file) - listed, not counted

Only files whose boot banner carries the given build number are counted.

Usage: fix1_boot_census.py <build> <dir-or-file> [<dir-or-file> ...] [<out-file>]
"""
import glob
import os
import re
import sys

build = sys.argv[1]
out = None
paths = sys.argv[2:]
if paths and not os.path.exists(paths[-1]) and paths[-1].endswith(".txt"):
    out = paths[-1]
    paths = paths[:-1]
files = []
for p in paths:
    if os.path.isdir(p):
        files += sorted(glob.glob(os.path.join(p, "*.log.txt"))) + sorted(glob.glob(os.path.join(p, "*.log")))
    elif os.path.isfile(p):
        files.append(p)
rows = []
for p in files:
    raw = open(p, "rb").read().decode("utf-8", "replace")
    raw = re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", raw).replace("\r", "")
    if ("build %s)" % build) not in raw:
        continue
    l1 = re.findall(r"L1 apps: (\d+) program\(s\) on disk", raw)
    if "root: NO MEDIUM" in raw or "L1 apps: no /l1apps on the medium" in raw:
        cls = "NO-MEDIUM"
    elif l1 and l1[-1] == "0":
        cls = "ZERO-PROGRAMS"
    elif l1:
        cls = "NORMAL"
    else:
        cls = "OTHER"
    if "KERNEL PANIC" in raw:
        cls += "+PANIC"
    rows.append((cls, p))
lines = []
tot = {"NORMAL": 0, "NO-MEDIUM": 0, "ZERO-PROGRAMS": 0, "OTHER": 0}
for cls, p in rows:
    tot[cls.replace("+PANIC", "")] += 1
lines.append("build %s: %d boot logs; NORMAL=%d NO-MEDIUM=%d ZERO-PROGRAMS=%d OTHER=%d" %
             (build, len(rows), tot["NORMAL"], tot["NO-MEDIUM"], tot["ZERO-PROGRAMS"], tot["OTHER"]))
with_prog = tot["NORMAL"]
if with_prog + tot["NO-MEDIUM"] + tot["ZERO-PROGRAMS"]:
    lines.append("boots that reached the L1 enumeration: %d; without programs: %d (%.1f %%)" %
                 (with_prog + tot["NO-MEDIUM"] + tot["ZERO-PROGRAMS"], tot["NO-MEDIUM"] + tot["ZERO-PROGRAMS"],
                  100.0 * (tot["NO-MEDIUM"] + tot["ZERO-PROGRAMS"]) / (with_prog + tot["NO-MEDIUM"] + tot["ZERO-PROGRAMS"])))
for cls, p in rows:
    if cls != "NORMAL":
        lines.append("  %-18s %s" % (cls, p))
text = "\n".join(lines)
print(text)
if out:
    open(out, "w", encoding="utf-8").write(text + "\n")
