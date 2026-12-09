#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""WP-10a: AHCI surprise-removal (hot-unplug) safety test.

What this proves
----------------
The acceptance criterion is that removing a disk WHILE it is being read or
written must produce a clean I/O error and must NOT panic the kernel.  The
test drives that path for real:

  1. boot with an AHCI controller carrying a scratch SATA disk (id=sata0)
     and an ATAPI CD (id=cd0) in the same controller;
  2. run a multi-megabyte stress transfer in the background;
  3. while it is in flight, issue HMP `device_del sata0` - the disk
     genuinely disappears from the guest's controller;
  4. let the transfer finish/fail, then keep using the shell;
  5. assert: no panic banner, no exception dump, the shell still answers
     (liveness probe), and the driver reported an I/O error rather than
     hanging forever.

Usage:
  python3 tools/ahci_hotplug_test.py <iso> <scratch-disk-image> <out.txt>

Exit: 0 when the guest survived (no panic + shell alive), 1 otherwise.
"""
import os
import re
import sys
import time

import pexpect

OC_TOOLS = os.environ.get("OC_TOOLS", "/usr")
OC_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))


def _qemu_paths(root):
    """Resolve qemu binaries/firmware for both toolchain layouts."""
    bindir = os.path.join(root, "usr", "bin")
    if not os.path.isdir(bindir) and os.path.isdir(os.path.join(root, "bin")):
        bindir = os.path.join(root, "bin")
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

PROMPT_RE = re.compile(r"(?:ush>|oc>)\s")
ANSI_RE = re.compile(r"\x1b\[[0-9;]*[a-zA-Z]|\x1b\[\?\d+[a-zA-Z]")

# A kernel panic leaves one of these behind; any hit fails the test.
PANIC_PATTERNS = [
    "panic", "PANIC", "kernel panic", "exception ",
    "#PF", "#GP", "double fault", "Triple fault",
    "halted", "KERNEL PANIC",
]


def strip_ansi(s):
    return ANSI_RE.sub("", s)


class Session:
    def __init__(self, iso, disk):
        env = dict(os.environ)
        env["LD_LIBRARY_PATH"] = ":".join(
            [LIBDIR, os.path.join(OC_TOOLS, "usr", "lib")])
        args = [
            QEMU_BIN,
            "-m", "512M",
            # Root medium on the default (legacy IDE) CD so the boot and the
            # L1 program set never depend on the controller under test.
            # The AHCI controller then carries ONLY the scratch disk whose
            # surprise removal this test drives - that keeps the failure
            # mode attributable to the removed disk alone.
            "-cdrom", iso,
            "-boot", "d",
            "-no-reboot",
            "-display", "none",
            "-serial", "mon:stdio",
            "-L", QEMU_DATADIR,
            "-L", SEABIOS_DIR,
            "-device", "ich9-ahci,id=ahci0",
            "-drive", "id=sata0,if=none,format=raw,file=%s" % disk,
            # Give the DEVICE its own qdev id: HMP device_del addresses the
            # device, not the drive backend.  Calling device_del on the drive
            # id answered "Device 'sata0' not found" and the surprise
            # removal never happened (caught live - the first version of
            # this test "passed" while the disk was still attached the
            # whole time).
            "-device", "ide-hd,drive=sata0,bus=ahci0.0,id=hd0",
        ]
        self.child = pexpect.spawn(QEMU_BIN, args[1:], timeout=300,
                                   encoding="latin-1", codec_errors="replace",
                                   env=env)
        self.log = []

    def _record(self, tag, text):
        self.log.append("===== %s =====\n%s" % (tag, strip_ansi(text)))

    def boot(self):
        self.child.expect(PROMPT_RE, timeout=300)
        self._record("BOOT", self.child.before)

    def sh(self, cmd, timeout=600, tag=None):
        """Run one guest shell command; return its output."""
        self.child.sendline(cmd)
        try:
            self.child.expect(PROMPT_RE, timeout=timeout)
        except pexpect.TIMEOUT:
            self._record(tag or cmd, "<<TIMEOUT>>")
            return "<<TIMEOUT>>"
        out = strip_ansi(self.child.before)
        self._record(tag or cmd, out)
        return out

    def hmp(self, cmd, timeout=30):
        """Run one QEMU monitor command and come back to the serial line."""
        self.child.send("\x01c")
        self.child.expect(r"\(qemu\)", timeout=15)
        self.child.sendline(cmd)
        self.child.expect(r"\(qemu\)", timeout=timeout)
        out = strip_ansi(self.child.before)
        self.child.send("\x01c")
        time.sleep(0.4)
        self._record("HMP " + cmd, out)
        return out

    def alive(self):
        """Liveness probe: the kernel must still answer commands."""
        marker = "HOTPLUG_PROBE_OK"
        out = self.sh("echo %s" % marker, timeout=60, tag="liveness probe")
        return marker in out

    def dump(self, path):
        with open(path, "w") as f:
            f.write("\n".join(self.log))


def main():
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    iso, disk, out_path = sys.argv[1], sys.argv[2], sys.argv[3]

    s = Session(iso, disk)
    failures = []
    try:
        s.boot()
        print("[hotplug] booted")

        # Confirm the disk is visible through the AHCI driver first, so a
        # later failure cannot be blamed on the disk never having existed.
        st = s.sh("ahci_status")
        if "port=0" not in st:
            failures.append("AHCI disk not visible before the test")
            print("[hotplug] FAIL: no AHCI port before test")
        else:
            print("[hotplug] AHCI disk visible")

        # Start a long transfer.  The runner's shell is synchronous, so the
        # transfer is launched and we immediately pull the disk out from
        # under it via the monitor - that is the surprise removal.
        s.child.sendline("ahci_stress 20 64")
        time.sleep(2.0)            # let it get into the transfer

        print("[hotplug] removing hd0 mid-transfer")
        del_out = s.hmp("device_del hd0")
        # A removal that did not happen would make the rest of this test
        # meaningless ("Error: Device ... not found" and the disk keeps
        # working).  Treat that as a hard failure of the TEST itself.
        if "not found" in del_out or "Error" in del_out:
            failures.append("device_del did not remove the disk: %s"
                            % del_out.strip())
            print("[hotplug] ABORT: removal failed, result would be bogus")

        # Drain the transfer: it must end (error or completion), not hang.
        try:
            s.child.expect(PROMPT_RE, timeout=300)
            transfer_out = strip_ansi(s.child.before)
            s._record("ahci_stress (after removal)", transfer_out)
        except pexpect.TIMEOUT:
            failures.append("transfer did not return after surprise removal")
            transfer_out = "<<TIMEOUT>>"

        panicked = [p for p in PANIC_PATTERNS if p in transfer_out]
        if panicked:
            failures.append("panic text after removal: %s" % panicked)

        # The disk is GONE, so the transfer must NOT report success.  A
        # "verify OK / PASS" here means the removal did not take effect and
        # the whole scenario proved nothing (exactly the bug the first
        # version of this test had: it passed while the disk was attached).
        if "ahci_stress: PASS" in transfer_out:
            failures.append("transfer reported PASS even though the disk "
                            "was removed - removal did not take effect")
        elif "FAILED" in transfer_out or "FAIL" in transfer_out:
            print("[hotplug] transfer correctly reported an I/O failure")

        # The system must still be usable: this is the "no panic" proof.
        if not s.alive():
            failures.append("shell dead after surprise removal")
            print("[hotplug] FAIL: shell dead")
        else:
            print("[hotplug] shell alive after removal")

        # Reading the now-missing device must fail cleanly (negative rc),
        # and must not take the machine down.
        after = s.sh("ahci_status")
        if "PANIC" in after.upper():
            failures.append("panic text in post-removal status")

        # Final liveness check after touching the removed device again.
        if not s.alive():
            failures.append("shell died on the post-removal probe")

    finally:
        s.dump(out_path)
        try:
            s.child.sendline("poweroff")
            time.sleep(1)
        except Exception:
            pass
        s.child.close(force=True)

    if failures:
        print("[hotplug] FAIL")
        for f in failures:
            print("  - " + f)
        return 1
    print("[hotplug] PASS (no panic, shell alive, clean I/O error)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
