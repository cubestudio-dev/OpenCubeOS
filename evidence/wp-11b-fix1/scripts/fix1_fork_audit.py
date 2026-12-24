#!/usr/bin/env python3
"""WP-11b-fix1 (KI-WP11B-11): audit the logs of a fork-stress run boot by boot.

`fix1_fork_loop.sh` prints "forks=<N>" from its argument; it does not look at
what the guest did.  This script reads every serial log of the run and counts
what actually happened in the live transcript (the runner's "OUTPUT SUMMARY"
section repeats the command outputs, so it is cut off first):

  - the build number of the boot banner, and the L1 program count line;
  - how many commands were sent, how many answered "command not found"
    (a boot without programs: no launch, so no fork happened in it), and
    how many really ran;
  - kernel panics, lost prompts (TIMEOUT / EOF), FORKDBG reports.

Usage: fix1_fork_audit.py <run-dir> [<command>] [<out-file>]
Exit code 0 when every boot ran every command with no panic and no lost
prompt, 1 otherwise.
"""
import glob
import os
import re
import sys

run = sys.argv[1]
cmd = sys.argv[2] if len(sys.argv) > 2 else "stats"
out_path = sys.argv[3] if len(sys.argv) > 3 else None
lines = []


def say(s=""):
    lines.append(s)
    print(s)


logs = sorted(glob.glob(os.path.join(run, "forkloop-*.log.txt")))
if not logs:
    raise SystemExit("no forkloop-*.log.txt under " + run)
say("fork-stress audit of %s  (%d boot logs, command = %s)" % (run, len(logs), cmd))
say("boot  build  programs-on-disk  sent  not-found  ran  FORKDBG  panics  lost-prompts  verdict")
tot_sent = tot_ran = tot_notfound = tot_bad = 0
clean_boots = 0
for p in logs:
    raw = open(p, "rb").read().decode("utf-8", "replace")
    raw = re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", raw).replace("\r", "")
    live = raw.split("OUTPUT SUMMARY")[0]
    m = re.search(r"build (\d+)\)", live)
    build = m.group(1) if m else "?"
    m = re.search(r"L1 apps: (\d+) program\(s\) on disk", live) or re.search(r"L1 apps: (no )?/l1apps", live)
    progs = m.group(1) if m and m.group(1) else ("0 (no /l1apps)" if m else "?")
    sent = live.count("[runner] sending: %s" % cmd)
    notfound = live.count("command not found: %s" % cmd)
    ran = sent - notfound
    dbg = raw.count("FORKDBG")
    pan = raw.count("KERNEL PANIC")
    lost = len(re.findall(r"runner\] (TIMEOUT|EOF)", raw))
    boot_no = re.search(r"(\d+)\.log", p).group(1)
    if ran == sent and sent > 0 and notfound == 0 and pan == 0 and lost == 0 and dbg == 0:
        verdict = "CLEAN"
    elif notfound == sent and pan == 0 and lost == 0:
        verdict = "NO PROGRAMS (no launch, no fork happened)"
    else:
        verdict = "FAIL"
    if verdict != "CLEAN":
        tot_bad += 1
    else:
        clean_boots += 1
    tot_sent += sent
    tot_ran += ran
    tot_notfound += notfound
    say("%5s  %5s  %16s  %4d  %9d  %4d  %7d  %6d  %13d  %s" %
        (boot_no, build, progs, sent, notfound, ran, dbg, pan, lost, verdict))
say("boots: %d | clean boots (every command ran, no panic, no lost prompt): %d | boots without programs: %d | other: %d" %
    (len(logs), clean_boots, sum(1 for l in lines if "NO PROGRAMS" in l), tot_bad - sum(1 for l in lines if "NO PROGRAMS" in l)))
say("launches (each one a fork of the shell process): %d of %d sent; kernel panics: %d; lost prompts: %d" %
    (tot_ran, tot_sent, sum(int(l.split()[7]) for l in lines if re.match(r"\s*\d+\s+\d", l)),
     sum(int(l.split()[8]) for l in lines if re.match(r"\s*\d+\s+\d", l))))
if out_path:
    open(out_path, "w", encoding="utf-8").write("\n".join(lines) + "\n")
sys.exit(0 if tot_bad == 0 else 1)
