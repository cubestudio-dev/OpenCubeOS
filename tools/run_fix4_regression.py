#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Full regression gate for WP-10-AUDIT_P2-fix4 (restores the lost
run_g9_regression.py coverage: boot/system checks + every ring-3 user
program + the G6/G7/G8 suites + crypto/FS self-tests).  SSH and HTTPS
E2E run through their own tools (ssh_mainstream_test.py, https E2E
session) and are not part of this script.

WP-11b-realtek-wired-nic-fix2 (KI-WP11B-21): strict verdicts.
Until this package every check was ONE lenient pattern searched in its
command's section, and those patterns could be satisfied by anything
that looked like success.  The g6_test check accepted
`failed tests = 0|g6_test.*PASS|...|\\b=PASS=`: any one sub-test's
"=PASS=" line passed it while the tally said "failed tests = 1 ...
g6_test: FAIL" - which is exactly what g6_test printed from build 605
on, in the release logs of every build up to 642.  Each check is now a
pair (must, forbid): the must patterns are the program's own FINAL
verdict lines, all of which must be present; the forbid patterns are
its failure words, none of which may appear.  A program that stops early
and never prints its verdict fails on the missing line.  Patterns are
case-sensitive and match whole verdict strings, so no pattern can be
satisfied by another sub-test's "=PASS=".

The same grading can be replayed on an existing log (the format this
script writes, or a `--- [<command>] ---` list preceded by the boot
section):  python3 tools/run_fix4_regression.py --grade-log <log> [--out f]
That is the negative test for this gate: it turns the recorded
"g6_test: T5 FAIL ... failed tests = 1" logs of builds 605-642 into
FAILs, where the old pattern said PASS.

Usage: python3 tools/run_fix4_regression.py <iso> [outlog]
       (env OC_QEMU_EXTRA_ARGS: extra QEMU arguments, e.g. "-M q35";
        OC_NETDEV: NIC model, default e1000 - printed on the first line;
        OC_RELEASE_REF: the release a graded log was built as, if it is
        not the one the Makefile names)
Exit code: number of failed checks."""
import os, re, sys
import pexpect
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_runner import screen_assert_text   # BUG #66: panel assertion

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OC_TOOLS = os.environ.get("OC_TOOLS", os.path.expanduser("~/opt/extract"))
def _oc_layout(root):
    """Resolve extraction-root (~/opt/extract) vs system (/usr) layout.

    The extract layout keeps tools at <root>/usr/bin; a system install
    has OC_TOOLS=/usr and tools at /usr/bin directly.  Joining blindly
    produced "/usr/usr/bin/..." which pexpect rejects (live-caught on the
    permanent host).  Returns (qemu_bin, qemu_datadir, seabios_dir).
    """
    bindir = os.path.join(root, "usr", "bin")
    sharedir = os.path.join(root, "usr", "share")
    if not os.path.isdir(bindir) and os.path.isdir(os.path.join(root, "bin")):
        bindir = os.path.join(root, "bin")
        sharedir = os.path.join(root, "share")
    q = os.path.join(bindir, "qemu-system-x86_64")
    if not os.path.exists(q):
        import shutil as _sh
        q = _sh.which("qemu-system-x86_64") or q
    return q, os.path.join(sharedir, "qemu"), os.path.join(sharedir, "seabios")


QEMU, QEMU_DATADIR, SEABIOS_DIR = _oc_layout(OC_TOOLS)
# BUG #66: monitor socket + screendump path for the panel assertion.
MONITOR_SOCK = "/tmp/wp01_reg_monitor.sock"
PPM_PATH = "/tmp/wp01_reg_screen.ppm"


def _release_version():
    """The release banner is the Makefile literal OC_RELEASE_VERSION."""
    try:
        mk = open(os.path.join(ROOT, "Makefile"), encoding="utf-8").read()
        m = re.search(r"^OC_RELEASE_VERSION\s*\?*=\s*(\S+)", mk, re.M)
        if m:
            return m.group(1).strip()
    except OSError:
        pass
    return None


# OC_RELEASE_REF: the release a graded LOG was built as, when it is not
# the one this tree's Makefile names (re-grading the fix1 release log with
# the fix2 tools would otherwise fail `uname` on the tree's own version -
# an artifact of the reference, not of the log).
RELEASE = os.environ.get("OC_RELEASE_REF", "").strip() or _release_version()

# WP-11b-fix2: the NIC model.  Until this package the gate was pinned to
# QEMU's e1000 and ignored OC_NETDEV (the variable every other gate
# tool honours), so a run meant for the rtl8139 model silently measured
# e1000 instead.  The model in use is printed on the first line.
NIC_MODEL = os.environ.get("OC_NETDEV", "").strip() or "e1000"

# Commands whose output keeps arriving AFTER the shell prompt: the
# driver waits for the marker before the next command, so the verdict
# lands in its own section.  (g6_test prints its tally asynchronously;
# g7mmap ends by being killed by the kernel.)
CMDS = [
    # WP-compat B9: the ush pager must stay out of the driver's way -
    # stream `help -a` instead of waiting for PgDn.
    "export PAGER=off",
    "uname -a",
    "help -a",
    "heaptest",
    "fstest",
    "cryptotest",
    "crashlog",
    "l1test",
    "run hello",
    "run fork_test",
    "run exec_test",
    "run pipe_test",
    "run signal_test",
    "run select_test",
    "run mmap_test",
    "run mmap_multi",
    "run g7mmap",
    "run dyn_hello",
    "run so_test",
    "run dlsym_test",
    "run pie_test",
    "run reloc_test",
    "run p3_test",
    "run g6_test",
    "run p0leak",
]
ASYNC_END = {
    "run g6_test": r"g6_test: failed tests = \d+\s*g6_test: (PASS|FAIL)",
    "run g7mmap": r"KILLING user process \(pid=\d+\) due to exception \d+, kernel continues",
}

KILL = r"KILLING user process \(pid=\d+\) due to exception (\d+), kernel continues \*\*\*"
PANIC = [r"KERNEL PANIC", r"kernel panic:", r"Triple fault"]
# Failure words of the programs below: each spells a failed assertion
# with one of these.
FAILW = [r"FAIL", r"\bBAD\b", r"LEAK", r"MISMATCH"]
NO_KILL = [KILL, r"killed by exception"]


def C(name, cmd, must, forbid=(), count=None):
    """One strict check.  must/forbid: lists of case-sensitive regexes
    (re.M); count: (regex, exact number of matches) for repeated lines
    such as sub-test results."""
    if must is None:
        return (name, cmd, None, [], count)      # dynamic check
    return (name, cmd, list(must), list(forbid) + PANIC, count)


# Boot-section markers of a boot that left the operator without a
# program to run: an empty in-memory root ("NO MEDIUM") or an empty
# /l1apps listing (KI-WP11B-13, 6 boots of 232 before this package).
BOOT_NO_PROGS = [r"root: NO MEDIUM", r"L1 apps: 0 program",
                 r"no /l1apps on the medium", r"tmp: FATAL", r"no writable /tmp"]

CHECKS = [
    # (name, command whose section is graded, must, forbid, count).
    # The two dynamic checks carry must=None: the framebuffer assertion
    # ("SCREEN") and the command-count floor ("help -a").
    C("screen framebuffer alive (BUG #66)", "SCREEN", None),
    # WP-compat B9: the banner's parenthetical is the uname fetch OR
    # the honest 'run uname -r' hint - match the banner line itself.
    C("boot banner ready",        None, [r"Open Cube OS User-space Shell \("], BOOT_NO_PROGS),
    C("boot prompt hint",         None, [r"Type 'help' for built-in commands"], BOOT_NO_PROGS),
    C("boot complete OK",         None, [r"boot complete\.+ OK"], BOOT_NO_PROGS),
    C("exception self-test 3/3",  None, [r"exception self-test: 3/3"], BOOT_NO_PROGS),
    # WP-11b-fix2: the boot must have found the medium, the programs and
    # a writable /tmp - the three things whose absence was invisible to
    # a banner-only gate.
    C("boot: real root medium mounted", None,
      [r"root: mounted \S+ from \S+ at / \(physical medium\)"], BOOT_NO_PROGS),
    C("boot: L1 programs found (>= 250)", "L1COUNT", None),
    C("boot: writable /tmp provided", None,
      [r"tmp: (read-only root - empty ramfs mounted at /tmp"
       r"|directory created on the root file system"
       r"|using the /tmp of the root file system)"], BOOT_NO_PROGS),
    # WP-11b-fix2 (KI-WP11B-18): the UDP checksum of both directions
    # (RFC 768) is exercised on every boot; "N/N" with the same N twice
    # and never a FAIL line.
    C("boot: UDP checksum self-test", None,
      [r"udp checksum self-test: (\d+)/\1 PASS"],
      [r"udp checksum self-test: \d+/\d+ FAIL"]),
    # Command-count floor (was a stale literal "Total: 233 commands"
    # that no longer exists in the help -a output at all).  The count
    # is now measured from the registry listing itself: two-space
    # indented "name  [tag]  description" lines.  Interface freeze
    # rule: commands may be ADDED, never removed - so the gate asserts
    # the count never drops below the recorded floor.  292 = the
    # WP-tui-input-encoding-hardening 4.1 baseline (300 ring-3
    # programs minus the 8 legacy TUI sub-launchers hidden from the
    # listing - they stay REGISTERED and directly executable).  The
    # floor is a minimum, not a statement of the current surface: the
    # current counts come from the code enumeration and are gated by
    # tools/audit/verify_website_facts.sh (WP-11b-fix3).
    C("command count >= 292",     "help -a", None),
    # uname must name THIS tree's release (the Makefile literal), not
    # "some 3.0.0": a forgotten version bump now fails the gate.
    C("uname current release",    "uname -a", None),
    C("heaptest pass",            "heaptest",
      [r"Heap overhead test", r"(?m)^\s*PASS\s*$"], FAILW),
    C("fstest pass",              "fstest",
      [r"scratch ramfs mount: OK", r"p2 regressions: ALL PASS",
       r"p1fix4 regressions: ALL PASS", r"scratch ramfs unmount: OK"], FAILW),
    C("cryptotest NIST pass",     "cryptotest",
      [r"SHA-256: PASS", r"AES-128: PASS", r"HMAC-SHA256: PASS", r"HMAC-SHA384: PASS",
       r"4/4 tests passed"], FAILW),
    # Clean boot: nothing has faulted before this command runs.
    C("crashlog clean boot",      "crashlog",
      [r"crashlog: no exceptions recorded"], FAILW),
    C("l1test wp8b loader 14/14", "l1test",
      [r"ext_wp8b: 14/14 self-tests passed"],
      [r"- FAIL", r"FAIL"]),
    # Every job-interface step must print its own "- PASS" verdict.
    C("l1test job steps PASS",    "l1test",
      [r"job_create -> job_id=\d+ spawned \S+ pid=\d+ - PASS",
       r"job_control\(bg\) = 0 - PASS",
       r"fg returned after target exit \(pid=\d+ alive=0, job retired\) - PASS",
       r"job_list after fg: 1 active \(loop\) - PASS",
       r"kill \(process reaped\) \+ job_list=0 active - PASS",
       r"ext_wp8b selftest 14/14 - PASS"],
      [r"- FAIL", r"FAIL"]),
    C("l1test overall PASS",      "l1test",
      [r"L1 job interface test: PASS"], [r"- FAIL", r"FAIL"]),
    C("hello output",             "run hello", [r"hello from userspace"], NO_KILL),
    C("fork_test pass",           "run fork_test",
      [r"fork_test: PASS"], FAILW + NO_KILL),
    C("exec_test pass",           "run exec_test",
      [r"hello from userspace", r"exec_test: PASS"], FAILW + NO_KILL),
    C("pipe_test pass",           "run pipe_test",
      [r"got '[^']*HELLO from child'", r"pipe_test: PASS"], FAILW + NO_KILL),
    C("signal_test pass",         "run signal_test",
      [r"signal_test: SIGNAL CAUGHT", r"signal_test: PASS"], FAILW + NO_KILL),
    C("select_test pass",         "run select_test",
      [r"select_test: pipe ready \(PASS\)", r"select_test: PASS"], FAILW + NO_KILL),
    C("mmap_test pass",           "run mmap_test",
      [r"MMAP_OK!", r"mmap_test: mprotect done", r"mmap_test: PASS"], FAILW + NO_KILL),
    C("mmap_multi pass",          "run mmap_multi",
      [r"child: readback=CBBB", r"child status = 0", r"parent: readback=PAAA",
       r"mmap_multi: PASS"], FAILW + NO_KILL),
    # T1..T10 each print their own verdict, then the T11 probe must be
    # killed by the kernel (#PF).
    C("g7mmap pass",              "run g7mmap",
      [r"G7MMAP: start"] + [r"G7MMAP PASS T%d \(" % i for i in range(1, 11)]
      + [r"G7MMAP T11: PF probe armed"],
      FAILW + [r"due to exception (?!14,)\d+, kernel continues"],
      count=(r"KILLING user process \(pid=\d+\) due to exception 14, kernel continues \*\*\*", 1)),
    C("dyn_hello output",         "run dyn_hello",
      [r"hello from dynamic program"], NO_KILL),
    C("so_test pass",             "run so_test", [r"main: foo_add\(2,3\)=5"], NO_KILL),
    C("dlsym_test pass",          "run dlsym_test", [r"dlsym_test: foo_add\(7,8\)=15"], NO_KILL),
    C("pie_test pass",            "run pie_test", [r"pie_test: loaded at 0x[0-9A-Fa-f]+"], NO_KILL),
    C("reloc_test pass",          "run reloc_test", [r"reloc_test: foo_add=30 foo_global=42 fp=300"], NO_KILL),
    C("p3_test pass",             "run p3_test", [r"p3_test: PASS_P3123"], FAILW + NO_KILL),
    # The tally is THE verdict: "failed tests = 0" (on a line of its
    # own since WP-11b-fix3, when print_u64 stopped overwriting its
    # newline) followed by "g6_test: PASS".  Each of the eight
    # sub-tests must have printed its own "=PASS="; any "FAIL" word
    # (T<n> FAIL, a child FAIL line, the FAIL tally) fails the check.
    C("g6_test full chain pass",  "run g6_test",
      [r"g6_test: failed tests = 0\s*g6_test: PASS"], FAILW + NO_KILL,
      count=(r"g6_test: =PASS=", 8)),
    # WP-fix-critical-security: the P0 user-pointer fence probe rides
    # the regression gate so every future release re-proves it.
    C("p0leak fence pass",        "run p0leak",
      [r"p0leak: kernel-image write REJECTED", r"p0leak: split-sibling write REJECTED",
       r"p0leak: kernel-addr read REJECTED",
       r"p0leak: PASS - all kernel-address probes fenced"],
      # its own failure words: "... FAILED", "BUG - ...", "LEAKED DATA",
      # "ACCEPTED (write path!)", "SUCCEEDED (leak!)"
      [r"FAILED", r"BUG - ", r"LEAK", r"ACCEPTED", r"SUCCEEDED"]),
]


def grade(name, cmd, must, forbid, count, section, boot):
    """(ok, detail) of one check over its own section."""
    if must is None:
        if cmd == "SCREEN":
            return None                       # the live framebuffer assertion
        if cmd == "help -a":
            n = len(re.findall(r"(?m)^  \S+ +\[[^\]]*\]  ", section("help -a")))
            return n >= 292, "measured %d" % n
        if cmd == "L1COUNT":
            m = re.search(r"L1 apps: (\d+) program", boot)
            n = int(m.group(1)) if m else -1
            return n >= 250, "measured %d" % n
        if cmd == "uname -a":
            if not RELEASE:
                return False, "OC_RELEASE_VERSION not found in the Makefile"
            sec = section("uname -a")
            if not re.search(r"Open Cube OS %s x86_64" % re.escape(RELEASE), sec):
                return False, "uname does not name the release %s" % RELEASE
            if re.search(r"KILLING|KERNEL PANIC", sec):
                return False, "kill/panic text"
            return True, RELEASE
        return False, "unknown dynamic check"
    problems = []
    for pat in must:
        if re.search(pat, section(cmd) if cmd else boot, re.M) is None:
            problems.append("missing %r" % pat)
    scope = section(cmd) if cmd else boot
    for pat in forbid:
        m = re.search(pat, scope, re.M)
        if m:
            problems.append("forbidden %r" % m.group(0))
    if count:
        pat, n = count
        got = len(re.findall(pat, scope, re.M))
        if got != n:
            problems.append("%d x %r, expected %d" % (got, pat, n))
    return (not problems), "; ".join(problems)


def grade_log(path):
    """Replay the strict checks over a log this script wrote."""
    text = open(path, encoding="latin-1").read().replace("\x00", "")
    outputs = {}
    boot = text
    parts = re.split(r"(?m)^--- \[(.+?)\] ---\r?\n", text)
    if len(parts) > 1:
        boot = parts[0]
        for i in range(1, len(parts), 2):
            outputs[parts[i]] = parts[i + 1]

    def section(cmd):
        raw = outputs.get(cmd, "")
        lines = raw.split("\n")
        if lines and lines[0].strip().startswith(cmd.split()[0]):
            lines = lines[1:]          # strip the echoed command line
        return "\n".join(lines)

    res = []
    for name, cmd, must, forbid, count in CHECKS:
        if cmd == "SCREEN":
            continue
        ok, detail = grade(name, cmd, must, forbid, count, section, boot)
        res.append((name, ok, detail))
    return res


def main():
    if len(sys.argv) >= 3 and sys.argv[1] == "--grade-log":
        res = grade_log(sys.argv[2])
        print("release reference for `uname`: %s" % RELEASE)
        for name, ok, detail in res:
            print("  %s  %s%s" % ("PASS" if ok else "FAIL", name,
                                 "" if ok else " (%s)" % detail))
        bad = sum(1 for r in res if not r[1])
        print("=== %s graded with the strict checks: %d/%d checks passed, %d failed ==="
              % (sys.argv[2], len(res) - bad, len(res), bad))
        if len(sys.argv) >= 5 and sys.argv[3] == "--out":
            with open(sys.argv[4], "w") as f:
                f.write("%s graded with the strict checks of "
                        "tools/run_fix4_regression.py (WP-11b-realtek-wired-nic-fix2)\n"
                        "release reference for `uname`: %s\n" % (sys.argv[2], RELEASE))
                for name, ok, detail in res:
                    f.write("  %s  %s%s\n" % ("PASS" if ok else "FAIL", name,
                                             "" if ok else " (%s)" % detail))
                f.write("=== %d/%d checks passed, %d failed ===\n"
                        % (len(res) - bad, len(res), bad))
        return bad

    iso = sys.argv[1]
    outlog = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "build", "regression_full.log")
    print("[reg] NIC model: %s%s" % (NIC_MODEL, "" if os.environ.get("OC_NETDEV", "").strip()
                                    else " (default; set OC_NETDEV to change)"))
    env = dict(os.environ)
    env["LD_LIBRARY_PATH"] = (f"{OC_TOOLS}/usr/lib/x86_64-linux-gnu:"
                              f"{OC_TOOLS}/lib/x86_64-linux-gnu")
    child = pexpect.spawn(QEMU, [
        "-m","512M","-cdrom",iso,"-boot","d",
        "-L",QEMU_DATADIR,"-L",SEABIOS_DIR,
        "-vga","std","-display","none","-serial","mon:stdio",
        "-netdev","user,id=n1","-device","%s,netdev=n1" % NIC_MODEL,
        # BUG #66: a real HMP channel so the gate can screendump and
        # machine-assert the framebuffer (serial-only gates passed on
        # a dead panel).
        "-monitor", f"unix:{MONITOR_SOCK},server,nowait",
    ] + [a for a in os.environ.get("OC_QEMU_EXTRA_ARGS", "").split() if a],
        timeout=200, encoding="latin-1", codec_errors="replace", env=env)
    child.expect(r"ush>\s*", timeout=200)
    boot_out = child.before or ""      # banner + boot self-test lines
    # BUG #66: assert the SCREEN (not just the serial line) is alive.
    screen_ok, screen_detail = screen_assert_text(MONITOR_SOCK, PPM_PATH)
    outputs = {}
    for c in CMDS:
        child.sendline(c)
        idx = child.expect([r"ush>\s*", pexpect.TIMEOUT], timeout=180)
        outputs[c] = (child.before or "") + ("\n<<TIMEOUT>>" if idx == 1 else "")
        if c in ASYNC_END and not re.search(ASYNC_END[c], outputs[c]):
            # The verdict arrives after the prompt: wait for its marker
            # so it is graded with ITS command, not with the next one.
            # (A marker that arrived before the prompt needs no wait.)
            try:
                child.expect([ASYNC_END[c], pexpect.TIMEOUT], timeout=300)
                outputs[c] += "\n<<ASYNC>>\n" + (child.before or "") + (child.after or "")
            except Exception:
                pass
        print(f"[reg] ran: {c} ({len(outputs[c])} bytes)")
    child.close(force=True)

    combined = (boot_out + "\n"
                + "\n".join(f"--- [{c}] ---\n{o}" for c, o in outputs.items()))
    combined = combined.replace("\x00", "")   # NUL bytes break regex blocks
    os.makedirs(os.path.dirname(outlog), exist_ok=True)
    with open(outlog, "w") as f:
        f.write(combined)

    # BUG #64 FIX: per-section scoping.  boot_out is the boot section;
    # every other check only sees ITS OWN command's output (first line
    # = the echoed command, stripped so a name-bearing pattern can
    # never be satisfied by the echo itself).
    def section(cmd):
        raw = outputs.get(cmd, "")
        lines = raw.split("\n")
        if lines and lines[0].strip().startswith(cmd.split()[0]):
            lines = lines[1:]          # strip the echoed command line
        return "\n".join(lines)

    boot = boot_out
    passed = failed = 0
    print("\n=== regression checks (strict, WP-11b-fix2) ===")
    for name, cmd, must, forbid, count in CHECKS:
        if must is None and cmd == "SCREEN":
            ok = screen_ok
            detail = screen_detail
        else:
            ok, detail = grade(name, cmd, must, forbid, count, section, boot)
        print(f"  {'PASS' if ok else 'FAIL'}  {name}" + ("" if ok else f"  -- {detail}"))
        passed += bool(ok)
        failed += (not ok)
    print(f"=== {passed}/{len(CHECKS)} checks passed, {failed} failed ===")
    return failed


if __name__ == "__main__":
    sys.exit(main())
