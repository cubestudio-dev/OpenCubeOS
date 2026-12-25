#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix2 - release boot gate
# with L1 verification.
# File: tools/boot_l1_gate.py
# Purpose: the boot gate of tools/build_release.sh.  Until WP-11b-fix2
#          that gate stopped at two banner lines in a serial log: a
#          machine that came up with a shell but could start NO L1
#          program at all (q35, KI-WP11B-19) passed it, because the
#          banner is printed by ush itself.  This gate drives the booted
#          system over its serial console and only passes when an L1
#          program really ran:
#
#            1. the banner lines are present (as before) and the
#               pre-kernel boot chain marker (OCRMECL) opened the boot
#            2. the kernel's own count of L1 programs on the medium is
#               at least 1, and a real root medium was mounted
#            3. the "ush>" prompt is reachable
#            4. `hello` (an L1 program from the medium, fork + execve)
#               prints its line
#            5. `uname -a` names THIS tree's release (Makefile
#               OC_RELEASE_VERSION) and no kill/panic text appeared
#
#          Every line it judges is read from the serial console of THIS
#          boot; nothing is taken from a file that could be stale.
#
# Usage: boot_l1_gate.py <iso> --mode bios|uefi [--machine M]
#                        [--pflash CODE VARS | --bios FILE]
#                        [--qemu-arg ARG ...]
#        QEMU, QEMU datadir and seabios dir: --qemu, --datadir,
#        --seabiosdir (or the OC_TOOLS layout <root>/usr/...).
#        --qemu-arg adds raw QEMU arguments (the strict matrix passes its
#        -cpu/-machine/-boot pins this way).
# Exit code: 0 = every check passed, 1 = a check failed (the failing
#            check is named on stderr), 2 = the system did not boot.
# Standard library only (no pexpect): the release chain must not gain
# a dependency.

import argparse
import os
import re
import select
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def find_qemu():
    """OC_TOOLS is either a `dpkg -x` extraction root (<root>/usr/bin) or a
    system install (/usr/bin directly); then the PATH."""
    root = os.environ.get("OC_TOOLS", "/usr")
    for c in (os.path.join(root, "usr", "bin", "qemu-system-x86_64"),
              os.path.join(root, "bin", "qemu-system-x86_64"),
              "/usr/bin/qemu-system-x86_64"):
        if os.access(c, os.X_OK):
            return c
    return shutil.which("qemu-system-x86_64") or "/usr/bin/qemu-system-x86_64"


def release_version():
    """The release banner is the Makefile literal OC_RELEASE_VERSION."""
    try:
        mk = open(os.path.join(ROOT, "Makefile"), encoding="utf-8").read()
        m = re.search(r"^OC_RELEASE_VERSION\s*\?*=\s*(\S+)", mk, re.M)
        if m:
            return m.group(1).strip()
    except OSError:
        pass
    return None


class Serial:
    """QEMU's serial console on stdio, read with timeouts."""

    def __init__(self, cmd):
        self.p = subprocess.Popen(cmd, stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE,
                                  stderr=subprocess.DEVNULL)
        self.buf = ""
        self.eof = False

    def pump(self, timeout):
        if self.eof:
            return False
        r, _, _ = select.select([self.p.stdout], [], [], timeout)
        if not r:
            return False
        d = os.read(self.p.stdout.fileno(), 65536)
        if not d:
            self.eof = True
            return False
        self.buf += d.decode("latin-1").replace("\x00", "")
        return True

    def expect(self, pattern, timeout):
        """Wait until `pattern` (a regex) appears in the unread part of the
        console; returns the text up to and including the match, or None."""
        start = time.time()
        while True:
            m = re.search(pattern, self.buf)
            if m:
                out, self.buf = self.buf[:m.end()], self.buf[m.end():]
                return out
            if time.time() - start > timeout:
                return None
            if not self.pump(min(0.25, timeout)):
                if self.eof or self.p.poll() is not None:
                    return None

    def send(self, line):
        os.write(self.p.stdin.fileno(), (line + "\n").encode("latin-1"))

    def close(self):
        try:
            self.p.kill()
            self.p.wait()
        except Exception:
            pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("iso")
    ap.add_argument("--mode", choices=("bios", "uefi"), required=True)
    ap.add_argument("--machine", default="")
    ap.add_argument("--pflash", nargs=2, metavar=("CODE", "VARS"))
    ap.add_argument("--bios", default="", metavar="FILE", help="-bios FILE firmware")
    ap.add_argument("--qemu-arg", action="append", default=[], metavar="ARG",
                    help="raw QEMU argument (repeatable; may repeat)")
    ap.add_argument("--qemu", default=os.environ.get("OC_QEMU", ""))
    ap.add_argument("--datadir", default="")
    ap.add_argument("--seabiosdir", default="")
    ap.add_argument("--timeout", type=float, default=0.0)
    ap.add_argument("--log", default="", help="keep the console transcript in this file")
    a = ap.parse_args()

    root = os.environ.get("OC_TOOLS", "/usr")
    if not a.qemu:
        a.qemu = find_qemu()
    datadir = a.datadir or os.path.join(root, "usr", "share", "qemu")
    seabios = a.seabiosdir or os.path.join(root, "usr", "share", "seabios")
    if not os.path.isdir(datadir):
        datadir = "/usr/share/qemu"
    if not os.path.isdir(seabios):
        seabios = ""
    # OVMF's PEI/DXE phase under pure TCG is slow: measured on the release
    # host the UEFI track needs ~100 s to reach the shell, the SeaBIOS track
    # ~25 s (comment carried over from build_release.sh).  Keep the tight
    # budget for BIOS and give UEFI room.
    budget = a.timeout or (240.0 if a.mode == "uefi" else 90.0)
    cmd = [a.qemu, "-m", "512", "-cdrom", a.iso, "-boot", "d", "-L", datadir]
    if seabios:
        cmd += ["-L", seabios]
    if a.machine:
        cmd += ["-machine", a.machine]
    if a.pflash:
        cmd += ["-drive", "if=pflash,format=raw,readonly=on,file=" + a.pflash[0],
                "-drive", "if=pflash,format=raw,file=" + a.pflash[1]]
    if a.bios:
        cmd += ["-bios", a.bios]
    cmd += ["-no-reboot", "-display", "none", "-vga", "std", "-monitor", "none"]
    cmd += list(a.qemu_arg)
    cmd += ["-serial", "stdio"]

    release = release_version()
    fails = []
    s = Serial(cmd)
    boot = s.expect(r"ush>\s", budget)
    prompt_ok = boot is not None
    transcript = boot or s.buf
    checks = []

    def check(name, ok, detail):
        checks.append((name, ok, detail))
        print("    %-34s %s%s" % (name, "PASS" if ok else "FAIL", "" if ok else " - " + detail))
        if not ok:
            fails.append(name)

    check("ush> prompt reached", prompt_ok,
          "no prompt within %.0f s" % budget)
    if prompt_ok:
        check("banner lines", ("Type 'help' for built-in commands" in boot
                               and "Open Cube OS User-space Shell" in boot),
              "banner text missing from this boot")
        check("boot chain marker OCRMECL", "OCRMECL" in boot,
              "the pre-kernel boot chain marker is missing")
        m = re.search(r"L1 apps: (\d+) program", boot)
        n = int(m.group(1)) if m else -1
        check("L1 programs on the medium", n >= 1, "counted %d" % n)
        check("real root medium mounted", "root: mounted" in boot and "NO MEDIUM" not in boot,
              "no real root (ramfs only?)")
        # ---- 4. an L1 program from the medium runs (fork + execve) ----
        s.send("hello")
        out = s.expect(r"ush>\s", 20.0) or ""
        transcript += out
        check("L1 program `hello` ran", "hello from userspace" in out
              and "not found" not in out, repr(out.strip()[-80:]))
        # ---- 5. the booted system names THIS release ----
        s.send("uname -a")
        out = s.expect(r"ush>\s", 20.0) or ""
        transcript += out
        if not release:
            check("uname names the release", False, "OC_RELEASE_VERSION not found in the Makefile")
        else:
            check("uname names the release", bool(re.search(r"Open Cube OS %s x86_64" % re.escape(release), out)),
                  "expected %r, got %r" % (release, out.strip()[-60:]))
        check("no kill/panic text", not re.search(r"KILLING|KERNEL PANIC", transcript + s.buf),
              "kill or panic text on the console")
    s.close()
    if a.log:
        with open(a.log, "w", encoding="latin-1") as f:
            f.write(transcript)
    if fails:
        print("boot gate (%s): FAIL at: %s" % (a.mode, ", ".join(fails)), file=sys.stderr)
        return 1 if prompt_ok else 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
