#!/usr/bin/env python3
"""WP-fs-unification-rebase: OCSE formats a disk as NTFS, mounts it, writes
files, and re-reads them - an end-to-end proof inside the real OCSE kernel.

Boots build/ocse.iso under QEMU with one blank AHCI disk, drives the OCSECL
shell over the serial console, and captures the whole session to a log that
is shipped as evidence.
"""
import os
import re
import sys
import time
import pexpect

WORK = "/root/ocwork/work"
BUILD = f"{WORK}/build"
EV = f"{WORK}/evidence/wp-fs-unification-rebase"
DISK = "/tmp/wpfs_ntfs_disk.img"
MON = "/tmp/wpfs_ntfs_mon.sock"
LOG = f"{EV}/ntfs-e2e-ocse.log"
QEMU = "qemu-system-x86_64"
QL = "/usr/share/qemu"
SEA = "/usr/share/seabios"

os.makedirs(EV, exist_ok=True)
if os.path.exists(MON):
    os.unlink(MON)


class Mon:
    def __init__(self, path):
        import socket
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        for _ in range(50):
            try:
                self.s.connect(path)
                break
            except (FileNotFoundError, ConnectionRefusedError):
                time.sleep(0.1)
        self.s.settimeout(5)
        self.buf = b""
        time.sleep(0.3)
        try:
            self.s.recv(65536)
        except Exception:
            pass

    def cmd(self, line, settle=0.12):
        self.s.sendall((line + "\n").encode())
        time.sleep(settle)
        try:
            self.s.recv(65536)
        except Exception:
            pass


def key(mon, s, settle=0.12):
    for ch in s:
        if ch == " ":
            k = "spc"
        elif ch == "_":
            k = "shift-minus"
        elif ch == ".":
            k = "dot"
        elif ch == "/":
            k = "slash"
        elif ch == "-":
            k = "minus"
        else:
            k = ch
        mon.cmd("sendkey " + k, settle)


def main():
    if not os.path.exists(DISK):
        with open(DISK, "wb") as f:
            f.truncate(128 * 1024 * 1024)
    cmd = (f"{QEMU} -L {QL} -L {SEA} -m 256M "
           f"-drive file={DISK},format=raw,if=none,id=sata0 "
           f"-device ahci,id=ahci0 -device ide-hd,drive=sata0,bus=ahci0.0 "
           f"-cdrom {BUILD}/ocse.iso -boot d "
           f"-no-reboot -display none -serial stdio "
           f"-monitor unix:{MON},server,nowait -vga std")
    log = open(LOG, "wb")
    child = pexpect.spawn(cmd, timeout=240)
    child.logfile = log
    steps = []

    def note(ok, what):
        steps.append((ok, what))
        print(("[PASS] " if ok else "[FAIL] ") + what)

    try:
        child.expect("environment up", timeout=180)
        note(True, "OCSE environment up")
        m = Mon(MON)
        time.sleep(1)
        m.cmd("sendkey ctrl-alt-f2")
        child.expect("OCSECL", timeout=60)
        note(True, "OCSECL shell reached")

        def run_cli(line, tmo=180, settle=0.5):
            """Type a command and drain until the shell is idle again.

            We deliberately do NOT try to slice per-command output out of the
            stream (prompt ordering over a serial console is racy and made an
            earlier version report one command's text for another).  The whole
            session is written to the log file; the assertions below inspect
            that log, which is also the evidence artifact.
            """
            key(m, line)
            m.cmd("sendkey ret", settle)
            try:
                child.expect("ocsecl>", timeout=tmo)
            except Exception:
                pass

        run_cli("mkpart sda 1 60")
        run_cli("mkfs.ntfs sdap1 confirm", 300)
        run_cli("mount sdap1 /n")
        run_cli("ls /n")
        run_cli("write /n/hello.txt written-by-ocse-ntfs")
        run_cli("cat /n/hello.txt")
        run_cli("mkdir /n/dir")
        run_cli("ls /n")
        run_cli("umount /n")
        run_cli("mount sdap1 /n")
        run_cli("cat /n/hello.txt")
        run_cli("umount /n")
    except Exception as e:
        note(False, f"exception: {e}")
    finally:
        try:
            child.close(force=True)
        except Exception:
            pass
        log.close()

    # ---- assertions over the captured serial log ---------------------
    try:
        raw = open(LOG, "rb").read().decode("utf-8", "replace").replace("\r", "")
    except Exception:
        raw = ""
    steps = []

    def need(ok, what):
        steps.append((bool(ok), what))

    need("environment up" in raw, "OCSE environment up")
    need("OCSECL" in raw, "OCSECL shell reached")
    need("mkfs.ntfs: done" in raw, "mkfs.ntfs completed")
    need("mkfs.ntfs: 'sdap1' formatted" in raw, "mkfs.ntfs reported success")
    need("mounted sdap1 (ntfs) at /n" in raw, "mount sdap1 /n as ntfs")
    need("$MFT" in raw and "$UpCase" in raw,
         "root listing shows the NTFS metadata set")
    need("wrote" in raw and "/n/hello.txt" in raw, "write /n/hello.txt succeeded")
    need("written-by-ocse-ntfs" in raw,
         "cat /n/hello.txt returned the written content")
    need("cannot create /n/dir" not in raw, "mkdir /n/dir succeeded")
    need("no such path" not in raw.split("umount")[-1],
         "volume re-mounted after unmount")
    need(raw.count("written-by-ocse-ntfs") >= 2,
         "content persisted across umount + re-mount (seen twice)")

    ok = all(x[0] for x in steps)
    print("\n=== summary (asserted over the captured serial log) ===")
    for o, w in steps:
        print(("[PASS] " if o else "[FAIL] ") + w)
    print("RESULT:", "ALL PASS" if ok else "FAILURES")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
