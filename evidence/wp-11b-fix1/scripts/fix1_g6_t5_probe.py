#!/usr/bin/env python3
"""WP-11b-fix1 (local aid): boot an ISO once and look at the directory
state around g6_test's T5 (per-process cwd), which prints "T5 FAIL" in
every log since build 605 while both regression gates report green.

The script only sends shell commands and records what comes back; it
changes nothing in the guest that a reboot does not undo.

Usage: fix1_g6_t5_probe.py <iso> <out-log>
"""
import os
import sys

import pexpect

OC_TOOLS = "/home/z/my-project/download/toolchain"
iso, out = sys.argv[1:3]
env = dict(os.environ)
env["LD_LIBRARY_PATH"] = (OC_TOOLS + "/usr/lib/x86_64-linux-gnu:"
                          + OC_TOOLS + "/lib/x86_64-linux-gnu")
child = pexpect.spawn(OC_TOOLS + "/usr/bin/qemu-system-x86_64", [
    "-m", "512M", "-cdrom", iso, "-boot", "d",
    "-L", OC_TOOLS + "/usr/share/qemu", "-L", OC_TOOLS + "/usr/share/seabios",
    "-vga", "std", "-display", "none", "-serial", "mon:stdio",
], timeout=200, encoding="latin-1", codec_errors="replace", env=env)
log = open(out, "w", encoding="latin-1")


def say(s):
    log.write(s + "\n")
    log.flush()


idx = child.expect([r"ush>\s*", pexpect.TIMEOUT], timeout=200)
boot = (child.before or "") + (child.after or "")
say(boot.replace("\x00", ""))
STEPS = [
    ("ls /", 20),
    ("ls /tmp", 20),
    ("mkdir /tmp/g6a", 20),
    ("mkdir /zz1", 20),
    ("mount", 20),
    ("run g6_test", 120),
    ("ls /", 20),
]
for cmd, t in STEPS:
    child.sendline(cmd)
    i = child.expect([r"ush>\s*", pexpect.TIMEOUT], timeout=t)
    o = (child.before or "") + (child.after or "")
    say("\n### sent: %s (waited %ss, %s)\n%s" % (cmd, t, "prompt" if i == 0 else "TIMEOUT", o.replace("\x00", "")))
    if cmd == "run g6_test" and "failed tests" not in o:
        # the test reports asynchronously; if the prompt came back before
        # the tally, wait for the tally line
        i2 = child.expect([r"failed tests = \d+.*", pexpect.TIMEOUT], timeout=150)
        say("\n### g6_test tally\n" + ((child.before or "") + (child.after or "")).replace("\x00", "")
            if i2 == 0 else "\n### no tally within 150 s\n" + (child.before or "").replace("\x00", ""))
child.close(force=True)
log.close()
print("wrote", out)
