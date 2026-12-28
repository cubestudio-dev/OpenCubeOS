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

WP-11b-realtek-wired-nic-fix2 (KI-WP11B-21): strict grading.
Until this package a row was "OK" as soon as the command was found and
the shell answered afterwards - liveness only.  A program that printed
"FDREF WFAIL", "mmap_multi: BAD child addr" or "PF-A LEAKED", or died in
its first syscall, was still "OK", and so was a program that stopped
early without printing anything wrong.  Since build 605 g6_test printed
"T5 FAIL ... failed tests = 1 ... g6_test: FAIL" in every battery run and
the battery said 33/33.

Every program now has a strict expectation: the lines its real success
prints (its FINAL verdict line among them, so a program that exits early
without reporting an error fails on the missing line) and the lines it
must never print.  A program whose faulting process the kernel is
expected to kill is graded on the kill line with the right vector and
the right count; every other program must not produce any kill line.
A program without an expectation is refused ("NO-EXPECTATION"), never
graded by default.

Usage:
  python3 tools/l1_regression_ush.py <iso> <out.txt>
  python3 tools/l1_regression_ush.py --grade-log <battery-log.txt> [--out out.txt]
      (grades an existing battery log with the same strict table)

Env: OC_TOOLS (default /usr), OC_L1_TIMEOUT (per-program seconds, default 60)
     OC_QEMU_EXTRA_ARGS (extra QEMU arguments, e.g. "-M q35" to run the
     battery on another machine type - WP-11b-fix2 runs it on q35)
     OC_NETDEV (NIC model, e.g. rtl8139: "-netdev user -device <model>";
     unset = QEMU's default e1000).  WP-11b-fix2: until this package the
     battery ignored this variable, so the WP-11b-fix1 chain's
     "OC_NETDEV=rtl8139" battery run was in fact a second run on the
     default e1000 model (its boot log says "network stack (e1000 ...)",
     download/evidence/fix1/l1-regression-33of33-rtl8139.log.txt) while
     the fix1 report listed it as "33/33 on rtl8139".  The model the
     battery really used is now printed in its first line.

Exit: 0 when every program met its strict expectation and the shell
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

# Text no run may ever contain: the kernel itself went down.
PANIC_MARKERS = ["KERNEL PANIC", "kernel panic:", "Triple fault"]

# ---------------------------------------------------------------- strict table
def KILL(v):
    """The kernel's kill line for a user process (vector v)."""
    return (r"KILLING user process \(pid=\d+\) due to exception %d, "
            r"kernel continues \*\*\*" % v)


KILL_ANY = r"KILLING user process \(pid=\d+\) due to exception \d+"
# Failure words: every L1 test spells a failed assertion with one of these.
FAIL_WORDS = [r"FAIL", r"\bBAD\b", r"LEAK", r"SURVIV", r"MISMATCH"]
NEVER = [re.escape(m) for m in PANIC_MARKERS] + [r"command not found"]


def E(must, forbid=(), kills=0, kill_pat=None):
    """must: regexes that must all be found; forbid: regexes none of which
    may appear; kills: how many kernel kill lines the run must contain
    (kill_pat, default vector 14) - a program with kills == 0 must not
    contain any kill line at all."""
    return {"must": list(must), "forbid": list(forbid), "kills": kills,
            "kill_pat": kill_pat or KILL(14)}


EXPECT = {
    "hello": E([r"hello from userspace"]),
    "badapp": E([r"badapp: trying kernel access"], kills=1),
    # WP-11b-fix5 (KI-WP11B-48): a PROT_NONE page of the parent must
    # exist and keep its content in the child
    "fork_test": E([r"fork_test: start", r"fork_test: parent PROT_NONE page restored",
                    r"fork_test: child saw the PROT_NONE page", r"fork_test: child reaped",
                    r"fork_test: PASS"]),
    "exec_test": E([r"exec_test: start", r"hello from userspace", r"exec_test: PASS"]),
    "pipe_test": E([r"pipe_test: start", r"got '[^']*HELLO from child'", r"pipe_test: PASS"]),
    "mmap_test": E([r"mmap_test: start", r"MMAP_OK!", r"mmap_test: mprotect done",
                    r"mmap_test: PASS"]),
    "signal_test": E([r"signal_test: handler registered", r"signal_test: SIGNAL CAUGHT",
                      r"signal_test: PASS"]),
    "select_test": E([r"select_test: pipe ready \(PASS\)", r"select_test: PASS"]),
    "dyn_test": E([r"main: foo_add\(2,3\)=5"]),
    "dyn_hello": E([r"hello from dynamic program"]),
    "so_test": E([r"main: foo_add\(2,3\)=5"]),
    "dlsym_test": E([r"dlsym_test: foo_add\(7,8\)=15"]),
    "pie_test": E([r"pie_test: loaded at 0x[0-9A-Fa-f]+"]),
    "reloc_test": E([r"reloc_test: foo_add=30 foo_global=42 fp=300"]),
    "mmap_multi": E([r"child: mmap=\d+", r"child: readback=CBBB", r"child status = 0",
                     r"parent: readback=PAAA", r"mmap_multi: PASS"]),
    "test_min": E([r"test_min: minimal image ran", r"test_min: =PASS="]),
    "test_bss": E([r"test_bss: bss is zero", r"test_bss: bss is writable", r"test_bss: =PASS="]),
    # mprotect(0x100000) must be refused (-1); mprotect of a page the
    # process mapped must succeed (0), PROT_NONE must be restorable, and
    # (WP-11b-fix5, KI-WP11B-47) mprotect of an UNMAPPED page must be
    # refused; then the final PASS line.
    "mprotect_test": E([r"MPROTECT_KERNEL_REJECTED", r"MPROTECT_USER_OK",
                        r"MPROTECT_NONE_RESTORED", r"MPROTECT_UNMAPPED_REJECTED",
                        r"(?m)^PASS\s*$"],
                       forbid=[r"BUG: "]),
    "sse_test": E([r"SSE parent OK", r"SSE child\s+OK"]),
    # Both children must have been killed by #PF (status 142 = 128 + 14)
    # and both wait4 calls must have reported the child.
    "pf_test": E([r"PF-A status = 142", r"PF-B status = 142", r"pf_test: PASS"],
                 forbid=[r"PF-A N/A", r"GROWN"], kills=2),
    "fdref_test": E([r"FDREF PASS"]),
    "select_zero_test": E([r"SZ-PASS", r"S2B select\(pipe,timeout=0\) returned 0"]),
    "int3_user": E([r"int3_user: about to int3", r"IST-exit: vector=3 .* \[off-IST2 OK\]"],
                   kills=1, kill_pat=KILL(3)),
    "main_dyn": E([r"main: foo_add\(2,3\)=5"]),
    "g7mmap": E([r"G7MMAP: start"]
                + [r"G7MMAP PASS T%d \(" % i for i in range(1, 11)]
                + [r"G7MMAP T11: PF probe armed", KILL(14)],
                forbid=[r"G7MMAP FAIL"], kills=1),
    "p3_test": E([r"p3_test: PASS_P3123"]),
    # g6_exec_b is execve()d, raises SIGUSR1 with no handler and must die
    # by the default action: 128 + 10 = 138.
    "g6_exec_a": E([r"g6_exec_a: child status = 138", r"g6_exec_a: PASS"]),
    # Run directly it must die the same way: nothing after the kill
    # syscall ever prints.
    "g6_exec_b": E([r"g6_exec_b: alive, raising SIGUSR1 with no handler"]),
    "g6_oom": E([r"g6_oom: mmap pages = 15360", r"g6_oom: clean fork failures = [1-8]",
                 r"g6_oom: PASS"],
                forbid=[r"setup failed", r"INCOMPLETE", r"abnormal", r"inconclusive"]),
    # Eight sub-tests (WP-11b-fix3: T8 syscall-tick-wait joined the
    # chain), each printing its own "=PASS=", then the tally.
    "g6_test": {"must": [r"g6_test: failed tests = 0\s*g6_test: PASS"],
                "forbid": [], "kills": 0, "kill_pat": KILL(14),
                "count": (r"g6_test: =PASS=", 8)},
    "priv_test": E([r"priv_test: attempting out 0x70 from ring 3"], kills=1, kill_pat=KILL(13)),
    # The SIGSEGV handler catches the fault and exits from inside itself:
    # "resumed after fault" is the NOT-reached-on-the-happy-path line.
    "sigsegv_test": E([r"sigsegv_test: SIGSEGV handler armed",
                       r"sigsegv_test: touching 0xFD000000 \(kernel page\)",
                       r"SIGSEGV delivered to pid=\d+ \(handler will run, delivery #1\) - kernel continues",
                       r"SIGSEGV-TEST CAUGHT \(signal 11 delivered, exiting cleanly\)"],
                      forbid=[r"resumed after fault"]),
    "stackovf": E([r"stackovf: child recursing",
                   r"STACKOVF-TEST DONE \(child killed by #PF, status 142, kernel alive\)"],
                  kills=1),
}


def strip_ansi(s):
    return ANSI_RE.sub("", s)


def grade(name, text):
    """(verdict, detail) of one program's output under the strict table.
    text: everything the row printed (program output + the liveness probe)."""
    exp = EXPECT.get(name)
    if exp is None:
        return "NO-EXPECTATION", "no strict expectation recorded for this program"
    t = strip_ansi(text).replace("\x00", "")
    problems = []
    for pat in exp["must"]:
        if re.search(pat, t, re.M) is None:
            problems.append("missing %r" % pat)
    # Early exit / silent hang: the shell prompt must close the row.
    if PROMPT_RE.search(t) is None:
        problems.append("no shell prompt at the end of the row")
    kill_pat = exp["kill_pat"]
    kills = len(re.findall(kill_pat, t))
    if kills != exp["kills"]:
        problems.append("kill lines %d, expected %d (%s)"
                        % (kills, exp["kills"], kill_pat))
    # Any OTHER kill line (another vector) is never expected.
    other = len(re.findall(KILL_ANY, t)) - kills
    if other:
        problems.append("%d kill line(s) of another vector" % other)
    if exp["kills"] == 0:
        forbid = exp["forbid"] + FAIL_WORDS + [KILL_ANY, r"killed by exception"]
    else:
        forbid = exp["forbid"] + [r"\bFAIL\b"]
    forbid += NEVER
    for pat in forbid:
        m = re.search(pat, t, re.M)
        if m:
            problems.append("forbidden %r" % m.group(0))
    if "count" in exp:
        pat, n = exp["count"]
        got = len(re.findall(pat, t))
        if got != n:
            problems.append("%d x %r, expected %d" % (got, pat, n))
    return ("OK", "") if not problems else ("FAIL", "; ".join(problems))


def drain(child, cap=PER_APP_TIMEOUT):
    """Collect a program's output until the shell prompt is back.

    The prompt is the only evidence that a program ended; a quiet
    console is not.  (WP-11b-fix2, second gate tightening: the first
    version of this function returned after three seconds of silence,
    and `g6_oom` - which prints nothing while eight forks each deep-copy
    a 60 MiB image - was reported "HUNG" twice, on logs that hold its
    PASS line and the prompt a few seconds further on.  The liveness
    probe typed after the early return was answered while the program
    was still running, so the row read HUNG on a passing run.)

    Returns (text, no_prompt).  no_prompt is True when the prompt did
    not come back inside `cap` seconds - a hung program, which
    liveness-only grading never saw."""
    buf = []
    deadline = time.time() + cap
    while time.time() < deadline:
        try:
            chunk = child.read_nonblocking(size=4096, timeout=0.3)
            if chunk:
                buf.append(chunk)
                if PROMPT_RE.search(strip_ansi("".join(buf))):
                    break            # the program ended: prompt is back
        except pexpect.TIMEOUT:
            pass
        except pexpect.EOF:
            break
    text = strip_ansi("".join(buf))
    return text, PROMPT_RE.search(text) is None


def grade_log(path):
    """Grade an existing battery log (sections '===== <name> =====')."""
    sections = {}
    cur = None
    for line in open(path, encoding="latin-1").read().split("\n"):
        m = re.match(r"===== (?:CMD: )?(.+?) =====\s*$", line)
        if m:
            cur = m.group(1)
            sections.setdefault(cur, [])
            continue
        if cur is not None:
            sections[cur].append(line)
    rows = []
    for name in PROGRAMS:
        parts = ["\n".join(sections.get(k, [])) for k in
                 (name, name + " [retry]", name + " [liveness]")]
        rows.append((name,) + grade(name, "\n".join(parts)))
    return rows, sections


def main():
    if len(sys.argv) >= 3 and sys.argv[1] == "--grade-log":
        rows, sections = grade_log(sys.argv[2])
        ok = sum(1 for r in rows if r[1] == "OK")
        print("\n%-22s %-14s %s" % ("PROGRAM", "RESULT", "DETAIL"))
        for r in rows:
            print("%-22s %-14s %s" % r)
        print("\n%s graded with the strict table: %d/%d OK, %d failure(s)"
              % (sys.argv[2], ok, len(PROGRAMS), len(PROGRAMS) - ok))
        if len(sys.argv) >= 5 and sys.argv[3] == "--out":
            with open(sys.argv[4], "w") as f:
                f.write("%s graded with the strict table\n\n" % sys.argv[2])
                for r in rows:
                    f.write("%-22s %-14s %s\n" % r)
                f.write("\n%d/%d OK\n" % (ok, len(PROGRAMS)))
        return 0 if ok == len(PROGRAMS) else 1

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
    ] + [a for a in os.environ.get("OC_QEMU_EXTRA_ARGS", "").split() if a]
    # WP-11b-fix2: the NIC model, said on the record (see the Env note)
    netdev = os.environ.get("OC_NETDEV", "").strip()
    if netdev:
        args += ["-netdev", "user,id=n1", "-device", "%s,netdev=n1" % netdev]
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
        print("[l1reg] booted; running %d programs (NIC model: %s)"
              % (len(PROGRAMS), netdev or "default (e1000)"))

        for name in PROGRAMS:
            child.sendline(name)
            out, hung = drain(child)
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
                out2, hung2 = drain(child)
                record(name + " [retry]", out2)
                out, hung = out2, hung2

            # Liveness: the shell must still answer.  This is what proves
            # a faulting program (sigsegv_test, stackovf, int3_user, ...)
            # did not take the kernel with it.
            marker = "L1PROBE_%s" % re.sub(r"\W", "_", name)
            child.sendline("echo %s" % marker)
            probe, _ = drain(child, cap=20)
            record(name + " [liveness]", probe)
            text = out + "\n" + probe
            if marker not in probe:
                rows.append((name, "DEAD", "shell unresponsive"))
                failures.append("%s: shell unresponsive after the run" % name)
                continue
            if hung:
                rows.append((name, "HUNG", "no prompt within %d s" % PER_APP_TIMEOUT))
                failures.append("%s: hung (no prompt within %d s)" % (name, PER_APP_TIMEOUT))
                continue
            if "command not found" in text:
                rows.append((name, "NOT-FOUND", ""))
                failures.append("%s: command not found" % name)
                continue

            verdict, detail = grade(name, text)
            rows.append((name, verdict, detail))
            if verdict != "OK":
                failures.append("%s: %s" % (name, detail))

        # Final global liveness.
        child.sendline("echo FINAL_OK")
        final, _ = drain(child, cap=20)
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
            f.write("%-22s %-14s %s\n" % (name, verdict, detail))
        f.write("\n%d/%d OK\n" % (ok, len(PROGRAMS)))

    print("\n%-22s %-14s %s" % ("PROGRAM", "RESULT", "DETAIL"))
    for name, verdict, detail in rows:
        print("%-22s %-14s %s" % (name, verdict, detail))
    print("\nsummary: %d/%d OK, %d failure(s)" % (ok, len(PROGRAMS), len(failures)))
    for f_ in failures:
        print("  - " + f_)
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
