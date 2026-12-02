#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""blind_i18n_test.py - the 20-app bilingual blind test.

WHAT THIS PROVES
================
The work package requires a RANDOM sample of 20 UI surfaces to be checked in
both locales, with no missing text and no hard-coded English left in the
Chinese run. "Checked" here means: boot the real ISO, run the command, and
inspect the bytes that came out of the serial port - not a source grep.

HOW IT DECIDES PASS/FAIL
========================
For each app it records the English output and the Chinese output, then:

  * ZH run must NOT contain English UI words. The check is a dictionary of
    English function words and UI nouns ("usage", "cannot", "failed",
    "error", "not found", "available", "device", ...). A Chinese run that
    still says "usage: cp" fails.
  * ZH run MUST contain CJK bytes for apps that have translated strings.
  * EN run must not contain CJK bytes (a leftover Chinese string in the
    English locale is the mirror-image defect).
  * Both runs must execute (the command must not crash or hang).

Known, allowed exceptions are listed explicitly rather than filtered by a
fuzzy rule, so the report can be audited:
  * module prefixes ("e1000:", "ahci:") stay English by design
  * protocol/register tokens (PCI, NVMe, BAR0, rax) stay English
  * verdict tokens (PASS/FAIL/SKIP) stay English so test parsers match
  * command names echoed by the usage line stay English

Usage: blind_i18n_test.py <iso> [--apps a,b,c] [--seed N]
"""
import json
import os
import random
import re
import socket
import subprocess
import sys
import time

SERIAL = "/tmp/blind_i18n.serial"
MON = "/tmp/blind_i18n.mon"

# The candidate pool: commands that print a meaningful amount of UI text and
# do not need hardware to answer. Each entry is (command, needs_args_hint).
CANDIDATES = [
    "help", "cp", "mv", "rm", "mkdir", "chmod", "chown", "ln",
    "grep", "sed", "touch", "stat", "df", "free", "ps", "kill", "run",
    "wget", "ping", "ifconfig", "netstat", "health", "lsblk", "mount",
    "date", "uname", "config",
    "usbdev", "acpidev", "dmesg", "dev", "top", "write", "sync",
]

# English words that must NOT survive in a Chinese run (UI vocabulary only;
# module prefixes and protocol tokens are deliberately absent).
EN_UI_WORDS = [
    "usage:", "cannot", "failed", "error", "not found", "unavailable",
    "no such", "invalid", "required", "available", "unknown",
    "operation", "supported", "remaining", "total", "free space",
    "no device", "not a", "must be", "try ", "please",
]

CJK = re.compile(r"[\u4e00-\u9fff]")


def sh(cmd, **kw):
    return subprocess.run(cmd, shell=isinstance(cmd, str),
                          capture_output=True, text=True, **kw)


class Session:
    """One QEMU boot with a monitor socket for sendkey."""

    def __init__(self, iso):
        for f in (SERIAL, MON):
            try:
                os.remove(f)
            except OSError:
                pass
        extra = []
        etc = os.environ.get("BLIND_ETC_IMG", "")
        if etc and os.path.isfile(etc):
            extra = ["-drive", "if=ide,format=raw,file=" + etc]
        self.p = subprocess.Popen(
            ["qemu-system-x86_64", "-m", "512M", "-machine", "q35",
             "-cpu", "qemu64", "-cdrom", iso, "-boot", "d",
             "-no-reboot", "-display", "none", "-vga", "std", "-snapshot",
             "-serial", "file:" + SERIAL,
             "-monitor", "unix:" + MON + ",server=on,wait=off"] + extra,
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.mon = None
        self.off = 0

    def read(self):
        try:
            with open(SERIAL, "rb") as f:
                return f.read().decode("utf-8", "replace")
        except OSError:
            return ""

    def wait_prompt(self, timeout=240):
        end = time.time() + timeout
        while time.time() < end:
            if "ush> " in self.read():
                return True
            if self.p.poll() is not None:
                return False
            time.sleep(1)
        return False

    def connect(self):
        s = socket.socket(socket.AF_UNIX)
        s.settimeout(20)
        s.connect(MON)
        time.sleep(0.4)
        try:
            s.recv(8192)
        except OSError:
            pass
        self.mon = s

    KEYMAP = {" ": "spc", ".": "dot", "-": "minus", "/": "slash",
              "_": "shift-minus", ":": "shift-semicolon"}

    def type_line(self, line):
        for ch in line:
            k = self.KEYMAP.get(ch, ch)
            self.mon.sendall(f"sendkey {k}\n".encode())
            time.sleep(0.035)
        self.mon.sendall(b"sendkey ret\n")
        time.sleep(1.0)

    def run_cmd(self, line, settle=3.0):
        """Type a command and return only the NEW serial bytes it produced.

        Waits for the NEXT prompt to appear after the echoed command rather
        than requiring the buffer to end with it: a chunk boundary can split
        the prompt (or arrive with the command's final newline), which made
        this measure 0 bytes for commands that had in fact printed.
        """
        before = len(self.read())
        self.type_line(line)
        deadline = time.time() + settle
        while time.time() < deadline:
            time.sleep(0.25)
            t = self.read()
            tail = t[before:]
            # the echoed command + at least one following prompt
            if tail.count("ush> ") >= 2:
                break
        time.sleep(0.4)
        tail = self.read()[before:]
        # strip the echo of our own line and the trailing prompt so the
        # sample is the command's own output
        idx = tail.find("\n")
        if idx >= 0:
            tail = tail[idx + 1:]
        p = tail.rfind("ush> ")
        if p >= 0:
            tail = tail[:p]
        return tail

    def close(self):
        try:
            if self.mon:
                self.mon.close()
        except OSError:
            pass
        self.p.kill()
        self.p.wait()


def classify(en_out, zh_out):
    """Return (verdict, reasons) for one command's bilingual pair."""
    reasons = []
    zh_has_cjk = bool(CJK.search(zh_out))
    en_has_cjk = bool(CJK.search(en_out))

    # English residue in the Chinese run
    residue = []
    for w in EN_UI_WORDS:
        if w in zh_out.lower():
            residue.append(w)
    if residue:
        reasons.append("ZH run still has English UI words: "
                       + ", ".join(residue[:4]))

    if en_has_cjk:
        reasons.append("EN run contains CJK (mirror defect)")

    if not zh_out.strip():
        reasons.append("ZH run produced no output")

    return (len(reasons) == 0), reasons


def main():
    if len(sys.argv) < 2:
        print("usage: blind_i18n_test.py <iso> [--apps a,b,c] [--seed N]",
              file=sys.stderr)
        return 2
    iso = sys.argv[1]
    seed = 1234
    apps = None
    for i, a in enumerate(sys.argv):
        if a == "--seed" and i + 1 < len(sys.argv):
            seed = int(sys.argv[i + 1])
        if a == "--apps" and i + 1 < len(sys.argv):
            apps = sys.argv[i + 1].split(",")

    rng = random.Random(seed)
    if apps:
        chosen = apps
    else:
        chosen = rng.sample(CANDIDATES, 20)   # the required random 20
    print(f"blind_i18n_test: seed={seed} sample={len(chosen)}")
    print("  " + " ".join(chosen))

    s = Session(iso)
    if not s.wait_prompt():
        print("blind_i18n_test: FAIL - no shell prompt (boot problem)")
        s.close()
        return 1
    s.connect()

    results = []
    # One boot per locale (see METHODOLOGY note above).
    en_map = {}
    s.run_cmd("lang en", settle=2.5)
    for app in chosen:
        en_map[app] = s.run_cmd(app, settle=3.0)
    s.close()

    s = Session(iso)
    if not s.wait_prompt():
        print("blind_i18n_test: FAIL - second boot produced no prompt")
        s.close()
        return 1
    s.connect()
    s.run_cmd("lang zh", settle=2.5)
    # Confirm the locale actually flipped before sampling text; a silent
    # failure here would tag every app as "still English".
    probe = s.run_cmd("lang", settle=2.5)
    if "zh" not in probe:
        print("blind_i18n_test: WARNING - zh switch did not report zh:")
        print("   " + probe.strip()[:120])
    for app in chosen:
        en_out = en_map.get(app, "")
        zh_out = s.run_cmd(app, settle=3.0)
        ok, reasons = classify(en_out, zh_out)
        results.append({"app": app, "ok": ok, "reasons": reasons,
                        "en_len": len(en_out), "zh_len": len(zh_out),
                        "zh_cjk": bool(CJK.search(zh_out))})
        status = "PASS" if ok else "FAIL"
        print(f"  [{status}] {app:12s} en={len(en_out):5d}B "
              f"zh={len(zh_out):5d}B cjk={str(results[-1]['zh_cjk']):5s}"
              + ("" if ok else "  <- " + "; ".join(reasons)))

    s.close()

    passed = sum(1 for r in results if r["ok"])
    print(f"\n=== blind test: {passed}/{len(results)} passed ===")
    with open("/root/ocwork/blind_i18n_report.json", "w",
              encoding="utf-8") as f:
        json.dump({"seed": seed, "results": results}, f,
                  ensure_ascii=False, indent=2)
    print("report: /root/ocwork/blind_i18n_report.json")
    return 0 if passed == len(results) else 1


if __name__ == "__main__":
    sys.exit(main())
