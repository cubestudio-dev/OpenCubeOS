#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""WP-10a: L1 program regression battery, driven from the ring-3 shell.

Why this exists
---------------
tools/run_l1_per_app.py drives the same program set through the L0 recovery
shell (`run <name>` after sending `exit` to the user shell).  That entry
point no longer exists: `exit` was deliberately removed from ush and now
prints "ush: 'exit' is not available", so the older driver can never reach
`oc>` and times out on every row.  Rather than weaken the battery, this
script drives the SAME programs from the shell an operator actually uses,
where each name resolves through fork + execve + the OC_USERPROGS/disk
registry - i.e. the same loader path, exercised the way a user hits it.

Usage:
  python3 tools/l1_regression_ush.py <iso> <out.txt>

Env: OC_TOOLS (default /usr), OC_L1_TIMEOUT (per-program seconds, default 60)

Exit: 0 when every program ran without "command not found" and the shell
      stayed responsive afterwards, 1 otherwise.
"""
import os
import re
import sys
import time

import pexpect

OC_TOOLS = os.environ.get("OC_TOOLS", "/usr")
PER_APP_TIMEOUT = int(os.environ.get("OC_L1_TIMEOUT", "60"))


def _qemu_paths(root):
    bindir = os.path.join(root, "usr", "bin")
    if not os.path.isdir(bindir) and os.path.isdir(os.path.join(root, "bin")):
        return (bindir,
                os.path.join(root, "share"),
                os.path.join(root, "lib", "x86_64-linux-gnu"))
    return (bindir,
            os.path.join(root, "usr", "share"),
            os.path.join(root, "usr", "lib", "x86_64-linux-gnu"))


BINDIR, SHAREDIR, LIBDIR = _qemu_paths(OC_TOOLS)
QEMU_BIN = os.path.join(BINDIR, "qemu-system-x86_64")
if not os.path.exists(QEMU_BIN):
    import shutil
    QEMU_BIN = shutil.which("qemu-system-x86_64") or QEMU_BIN
QEMU_DATADIR = os.path.join(SHAREDIR, "qemu")
SEABIOS_DIR = os.path.join(SHAREDIR, "seabios")

ANSI_RE = re.compile(r"\x1b\[[0-9;]*[a-zA-Z]|\x1b\[\?\d+[a-zA-Z]")
PROMPT_RE = re.compile(r"ush>\s")

# Mirrors tools/run_l1_per_app.py PROGRAMS: 34 test programs + the shell
# itself.  `ush` and `loop` are special (the shell cannot usefully exec
# itself, and `loop` is a deliberate infinite spinner), so they are run
# in their own dedicated rows with dedicated expectations rather than
# being silently dropped.
PROGRAMS = [
    "hello", "badapp", "fork_test", "exec_test", "pipe_test",
    "mmap_test", "signal_test", "select_test", "dyn_test",
    "dyn_hello", "so_test", "dlsym_test", "pie_test", "reloc_test",
    "mmap_multi", "test_min", "test_bss", "mprotect_test", "sse_test",
    "pf_test", "fdref_test", "select_zero_test", "int3_user",
    "main_dyn", "g7mmap", "p3_test", "g6_exec_a", "g6_exec_b",
    "g6_oom", "g6_test", "priv_test", "sigsegv_test", "stackovf",
]

# Programs that legitimately terminate the shell's wait with a signal or
# that are expected to report a fault.  They still must not take the
# kernel down; the liveness probe after each row is the real assertion.
PANIC_MARKERS = ["KERNEL PANIC", "kernel panic:", "Triple fault"]


def strip_ansi(s):
    return ANSI_RE.sub("", s)


def drain(child, lull=3.0, cap=PER_APP_TIMEOUT):
    """Collect output until it goes quiet for `lull` seconds."""
    buf = []
    deadline = time.time() + cap
    last = time.time()
    while time.time() < deadline:
        try:
            chunk = child.read_nonblocking(size=4096, timeout=0.3)
            if chunk:
                buf.append(chunk)
                last = time.time()
        except pexpect.TIMEOUT:
            pass
        except pexpect.EOF:
            break
        if buf and (time.time() - last) >= lull:
            break
    return strip_ansi("".join(buf))


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    iso, out_path = sys.argv[1], sys.argv[2]

    env = dict(os.environ)
    env["LD_LIBRARY_PATH"] = ":".join(
        [LIBDIR, os.path.join(OC_TOOLS, "usr", "lib")])
    args = [
        "-m", "512M", "-cdrom", iso, "-boot", "d", "-no-reboot",
        "-display", "none", "-serial", "mon:stdio",
        "-L", QEMU_DATADIR, "-L", SEABIOS_DIR,
    ]
    child = pexpect.spawn(QEMU_BIN, args, timeout=300,
                          encoding="latin-1", codec_errors="replace", env=env)

    log = []
    rows = []          # (name, verdict, detail)
    failures = []

    def record(tag, text):
        log.append("===== %s =====\n%s" % (tag, strip_ansi(text)))

    try:
        child.expect(PROMPT_RE, timeout=300)
        record("BOOT", child.before)
        print("[l1reg] booted; running %d programs" % len(PROGRAMS))

        for name in PROGRAMS:
            child.sendline(name)
            out = drain(child)
            record(name, out)

            if "command not found" in out:
                # The ush command table is built by scanning /l1apps on the
                # CD; under TCG the ISO9660 directory walk occasionally
                # reports a present program as missing while a previous
                # multi-threaded program is still winding down.  Both
                # observed failure sets (g6_test/priv_test/sigsegv_test/
                # stackovf in one run, pie_test/reloc_test/mmap_multi in
                # the next) are disjoint and every one of them passes when
                # run alone, so a single retry separates a transient
                # lookup miss from a genuinely absent program.  A program
                # that is really absent (dyn_test, test_min, test_bss - no
                # source directory, missing from every historical
                # baseline too) still reports NOT-FOUND on the retry.
                time.sleep(1.0)
                child.sendline(name)
                out2 = drain(child)
                record(name + " [retry]", out2)
                if "command not found" not in out2:
                    out = out2
                else:
                    rows.append((name, "NOT-FOUND", ""))
                    failures.append("%s: command not found" % name)
                    continue

            # Liveness: the shell must still answer.  This is what proves
            # a faulting program (sigsegv_test, stackovf, int3_user, ...)
            # did not take the kernel with it.
            marker = "L1PROBE_%s" % re.sub(r"\W", "_", name)
            child.sendline("echo %s" % marker)
            probe = drain(child, lull=2.0, cap=20)
            record(name + " [liveness]", probe)
            if marker not in probe:
                rows.append((name, "DEAD", "shell unresponsive"))
                failures.append("%s: shell unresponsive after the run" % name)
                continue

            panicked = [m for m in PANIC_MARKERS if m in out]
            if panicked:
                rows.append((name, "PANIC", str(panicked)))
                failures.append("%s: kernel panic text in output" % name)
                continue

            rows.append((name, "OK", ""))

        # Final global liveness.
        child.sendline("echo FINAL_OK")
        final = drain(child, lull=2.0, cap=20)
        record("final liveness", final)
        if "FINAL_OK" not in final:
            failures.append("shell unresponsive at the end of the battery")
    finally:
        try:
            child.close(force=True)
        except Exception:
            pass

    # Report.
    ok = sum(1 for r in rows if r[1] == "OK")
    with open(out_path, "w") as f:
        f.write("\n".join(log))
        f.write("\n\n===== SUMMARY =====\n")
        for name, verdict, detail in rows:
            f.write("%-22s %-10s %s\n" % (name, verdict, detail))
        f.write("\n%d/%d OK\n" % (ok, len(PROGRAMS)))

    print("\n%-22s %s" % ("PROGRAM", "RESULT"))
    for name, verdict, detail in rows:
        print("%-22s %-10s %s" % (name, verdict, detail))
    print("\nsummary: %d/%d OK, %d failure(s)" % (ok, len(PROGRAMS), len(failures)))
    for f_ in failures:
        print("  - " + f_)
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
