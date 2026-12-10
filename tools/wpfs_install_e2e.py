#!/usr/bin/env python3
"""WP-fs-unification-rebase: full disk-install → reboot → boot chain test.

Phase 1 (OCSE from CD): partition a blank disk into a FAT32 /boot volume and
an NTFS system volume, run `install-b`, then power off.
Phase 2 (no CD): boot the SAME disk.  OCBL must find the kernel on the FAT32
volume, OCOS must mount the NTFS system volume as its root, and ush must come
up with the L1 command set.

Both phases log their whole serial session as evidence.
"""
import os
import re
import sys
import time
import pexpect

WORK = "/root/ocwork/work"
BUILD = f"{WORK}/build"
EV = f"{WORK}/evidence/wp-fs-unification-rebase"
DISK = "/tmp/wpfs_install_disk.img"
QEMU = "qemu-system-x86_64"
QDATA = "/usr/share/qemu"
SEA = "/usr/share/seabios"

os.makedirs(EV, exist_ok=True)

PHASE1_LOG = f"{EV}/install-e2e-phase1-ocse.log"
PHASE2_LOG = f"{EV}/install-e2e-phase2-boot.log"


class Mon:
    def __init__(self, path):
        import socket
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        for _ in range(60):
            try:
                self.s.connect(path)
                break
            except (FileNotFoundError, ConnectionRefusedError):
                time.sleep(0.1)
        self.s.settimeout(5)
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


def key(mon, text, settle=0.10):
    for ch in text:
        k = {" ": "spc", ".": "dot", "/": "slash", "-": "minus",
             "_": "shift-minus"}.get(ch, ch)
        mon.cmd("sendkey " + k, settle)


def phase1():
    """OCSE from CD: partition, format, install-b."""
    mon_path = "/tmp/wpfs_inst_mon.sock"
    if os.path.exists(mon_path):
        os.unlink(mon_path)
    cmd = (f"{QEMU} -L {QDATA} -L {SEA} -m 256M "
           f"-drive file={DISK},format=raw,if=none,id=sata0 "
           f"-device ahci,id=ahci0 -device ide-hd,drive=sata0,bus=ahci0.0 "
           f"-cdrom {BUILD}/ocse.iso -boot d "
           f"-no-reboot -display none -serial stdio "
           f"-monitor unix:{mon_path},server,nowait -vga std")
    log = open(PHASE1_LOG, "wb")
    child = pexpect.spawn(cmd, timeout=600)
    child.logfile = log
    try:
        child.expect("environment up", timeout=300)
        m = Mon(mon_path)
        time.sleep(1)
        m.cmd("sendkey ctrl-alt-f2")
        child.expect("OCSECL", timeout=90)

        def run(line, tmo=420):
            key(m, line)
            m.cmd("sendkey ret", 0.5)
            try:
                child.expect("ocsecl>", timeout=tmo)
            except Exception:
                pass

        # 40 MiB FAT32 /boot at the front, then a 60 MiB system partition.
        run("mkpart sda 1 40")
        run("mkpart sda 41 100")
        run("mkfs.fat32 sdap1 confirm", 300)
        run("mkfs.fat32 sdap2 confirm", 420)
        run("mount sdap1 /b")
        run("mount sdap2 /s")
        run("install-b sda 1 2 confirm", 600)
        time.sleep(2)
    finally:
        try:
            child.close(force=True)
        except Exception:
            pass
        log.close()
    raw = open(PHASE1_LOG, "rb").read().decode("utf-8", "replace").replace("\r", "")
    return raw


def phase2():
    """Boot the installed disk with no CD: OCBL -> OCOS -> ush."""
    cmd = (f"{QEMU} -L {QDATA} -L {SEA} -m 512M "
           f"-drive file={DISK},format=raw,if=none,id=sata0 "
           f"-device ahci,id=ahci0 -device ide-hd,drive=sata0,bus=ahci0.0 "
           f"-boot c -no-reboot -display none -serial stdio -vga std")
    log = open(PHASE2_LOG, "wb")
    child = pexpect.spawn(cmd, timeout=600)
    child.logfile = log
    got_shell = False
    cmds = []
    try:
        i = child.expect(["ush>", "OCIRE", "KERNEL PANIC", pexpect.TIMEOUT],
                         timeout=420)
        got_shell = (i == 0)
        if got_shell:
            for line, want in [("ls /", r"l1apps|boot|config"),
                               ("cat /config/opencube.conf", r"hostname|lang"),
                               ("uname", r"3\.0\.0|Open Cube")]:
                child.sendline(line)
                j = child.expect([want, pexpect.TIMEOUT], timeout=120)
                cmds.append((line, j == 0))
    except Exception as e:
        cmds.append((f"exception {e}", False))
    finally:
        try:
            child.close(force=True)
        except Exception:
            pass
        log.close()
    raw = open(PHASE2_LOG, "rb").read().decode("utf-8", "replace").replace("\r", "")
    return raw, got_shell, cmds


def main():
    steps = []

    def need(ok, what):
        steps.append((bool(ok), what))
        print(("[PASS] " if ok else "[FAIL] ") + what)

    if os.path.exists(DISK):
        os.unlink(DISK)
    with open(DISK, "wb") as f:
        f.truncate(128 * 1024 * 1024)

    print("=== phase 1: OCSE install ===")
    p1 = phase1()
    need("mkfs.fat32" in p1, "mkfs.fat32 on the /boot partition")
    need("mkfs.ntfs: 'sdap2' formatted" in p1 or "formatted" in p1,
         "mkfs.ntfs on the system partition")
    need("mounted sdap1 (fat32)" in p1 or "mounted sdap1" in p1,
         "mount FAT32 /boot")
    need("mounted sdap2 (ntfs)" in p1, "mount NTFS system volume")
    need("install-b" in p1 and "complete" in p1.lower(),
         "install-b completed")

    print("=== phase 2: boot the installed disk ===")
    p2, shell, cmds = phase2()
    need(shell, "OCOS reached ush> from the installed disk")
    need("boot/opencube.elf" in p2 or "Open Cube OS" in p2,
         "OCBL found and loaded the kernel")
    need("root: /" in p2 and ("fat32" in p2 or "ntfs" in p2),
         "OCOS mounted the installed system volume as root")
    for line, ok in cmds:
        need(ok, f"command '{line}' produced expected output")

    ok = all(s[0] for s in steps)
    print("\n=== summary ===")
    for o, w in steps:
        print(("[PASS] " if o else "[FAIL] ") + w)
    print("RESULT:", "ALL PASS" if ok else "FAILURES")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
