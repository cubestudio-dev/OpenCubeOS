#!/usr/bin/env python3
"""Boot the ISO under QEMU `count` times and count kernel panics.

Each boot runs `forks` commands (every L1 command is one fork+exec), so the
loop measures how often the fork path hits a corrupted page-table entry.
Prints one line per boot and a final total; non-zero exit when any boot
panicked (a boot that never reached the prompt also counts as a failure).

Usage: fork_stress.py <iso> <count> <forks> <label> [log-dir]
"""
import os
import re
import subprocess
import sys
import time


def clean(text):
    text = re.sub(r"\x1b\[[0-9;?]*[a-zA-Z]", "", text).replace("\r", "")
    return [l for l in text.split("\n") if l.strip()]


def main():
    if len(sys.argv) < 5:
        print(__doc__)
        return 2
    iso, count, forks, label = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
    logdir = sys.argv[5] if len(sys.argv) > 5 else None
    if logdir:
        os.makedirs(logdir, exist_ok=True)
    bad = 0
    for i in range(count):
        cmds = ["rtl8139_test"] * forks
        env = dict(os.environ)
        env.setdefault("OC_NETDEV", "rtl8139")
        env.setdefault("OC_CMD_TIMEOUT", "120")
        t0 = time.time()
        p = subprocess.run(["python3", "tools/qemu_runner.py", iso] + cmds,
                           capture_output=True, text=True, timeout=1500, env=env)
        lines = clean(p.stdout + p.stderr)
        # the runner repeats every command under "OUTPUT SUMMARY": count the
        # live transcript only
        for cut, l in enumerate(lines):
            if "OUTPUT SUMMARY" in l:
                lines = lines[:cut]
                break
        panic = [l for l in lines if "KERNEL PANIC" in l or "EXCEPTION" in l]
        tests = [l for l in lines if l.startswith("[rtl8139_test] => ")]
        passed = sum(1 for l in tests if l.strip().endswith("PASS"))
        last_reached = [l for l in lines if l.startswith("[runner] EOF") or "TIMEOUT" in l]
        ok = not panic and passed == forks
        bad += 0 if ok else 1
        print("boot %d (%s): tests PASS %d/%d, panic lines %d, %.0f s -> %s" % (
            i + 1, label, passed, forks, len(panic), time.time() - t0, "OK" if ok else "FAIL"),
            flush=True)
        for l in panic[:3]:
            print("   ", l.strip()[:160])
        if logdir and not ok:
            with open(os.path.join(logdir, "fork-stress-%s-boot%d.log.txt" % (label, i + 1)),
                      "w", encoding="utf-8") as f:
                f.write(p.stdout + "\n--- stderr ---\n" + p.stderr)
    print("TOTAL (%s): boots %d, failing boots %d" % (label, count, bad), flush=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
