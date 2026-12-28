#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""
gen_userprogs.py: full regeneration of ocos/kernel/userprogs_data.h.

3.0.0-WP04: one command = one app = one folder (src/L1/<name>/).
Discovery (name resolution is mechanical - no hand-written tables):
  - folder apps : src/L1/<name>/ containing main.c or main.asm;
                 program name = folder name; every *.c in the folder is
                 compiled and linked together (multi-file apps are fine).
  - legacy flat: src/L1/*.c and src/L1/*.asm; program name = basename
                 (the v2.x embedded test programs, unchanged modes).
  - the L1 header set: ocos/interface/ (the former src/L1/_shared/),
                 a header-only library folder, never an app.
  - libfoo.c    : the embedded solib, handled by tools/build_solib.py
                 (solib_data.h, not this header).

WP-runtime-hardening 4.7 (spec 4.7): CONFIG_TUI (passed by the
Makefile rule through the environment, default n) is tri-state.
In state n discovery SKIPS the 9 tui* app folders - their images,
OC_USERPROGS[] registry entries and i18n resources all disappear
together, so the default build's execve surface carries no TUI.  In
states y/h discovery is unchanged; the y/h distinction is a KERNEL
build matter (OC_CONFIG_TUI_HIDDEN in config_gen.h - the k_hidden[]
set and the execve interception), not a registry matter.

Output: one byte array + size per program, plus the OC_USERPROGS[]
registry consumed by core_userprog_lookup() (services/sysapi/
svc_sysapi_syscall.c) - the WP-04 replacement for the old hardcoded if-else
name chain.  A full-file regeneration also purges orphaned blobs whose
sources no longer exist.
"""
import gzip
import json
import os
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# ---- WP-runtime-hardening 4.7: the CONFIG_TUI tri-state ----------------
# The Makefile always passes CONFIG_TUI=<n|h|y>; a bare manual run gets
# the project default n (matching `CONFIG_TUI ?= n` / make defconfig).
CONFIG_TUI = os.environ.get("CONFIG_TUI", "n")
# The 9 TUI app folders (the desktop + its 8 sub-launchers) - skipped
# by discovery when CONFIG_TUI=n; their kernel-side bodies are filtered
# out of KERNEL_C by the same value.
TUI_APP_DIRS = frozenset((
    "tui", "tui-test", "tui-hw", "tui-net", "tui-sysinfo",
    "tui-time", "tui-drv", "tui-sys", "tui-ext",
))
TUI_SKIP = CONFIG_TUI not in ("y", "h")

# ---- 3.0.0-WP04-fix1 (bugs 5/6): per-program work-package tags -------
# Source of truth for the wp registry field. Provenance: the 241
# commands carried over from v2.2.0 keep the service-category tag of
# the v2.2.0 LIVE registration (docs/data/commands.json "cat" at commit
# fb70c48a - the WP-14-era help -w grouping); the 33 programs that were
# never v2.2.0 shell commands (the v2.x ring-3 extension test family:
# fork_test/mmap_test/... plus ld_so and ush itself) take "l1". help
# -w renders groups from this field through the runtime registry - the
# ONLY runtime source (nothing in the kernel or ush is hand-listed).
WP_TAGS = {
    "ab_partition_test": "ota",
    "abcfg": "block",
    "abdisk": "block",
    "ac97": "snd",
    "ac97_test": "snd",
    "acpi": "input",
    "acpidev": "input",
    "acpipow": "input",
    "acpitest": "input",
    "ahci": "block",
    "ahci_test": "block",
    "ahci_status": "block",
    "ahci_stress": "block",
    "arp": "net",
    "ata": "block",
    "ata_dma_test": "block",
    "audio_rw_test": "snd",
    "awk": "ush",
    "badapp": "l1",
    "bcm57xx": "nic",
    "bcm57xx_test": "nic",
    "bt": "nic",
    "cat": "fs",
    "checkupdate": "ota",
    "checkupdate_test": "ota",
    "chinese": "display",
    "chinesetest": "display",
    "chmod": "ush",
    "chown": "ush",
    "clear": "display",
    "config": "ota",
    "boot-ui": "ota",   # WP-vmware-input-fix 4.2: boot.ui key
    "config_test": "ota",
    "cp": "fs",
    "cr3test": "core",
    "crashlog": "core",
    "crashtest": "recovery",
    "cryptotest": "crypto",
    "date": "ush",
    "df": "fs",
    "dhcp": "net",
    "dhtest": "crypto",
    "disk-tool": "mega",
    "disk_rw_test": "block",
    "dlsym_test": "l1",
    "drv": "diag",
    "drv_list": "diag",
    "drv_info": "diag",
    "drv_failed": "diag",
    "drv_bind": "diag",
    "drv_unbind": "diag",
    "drv_reload": "diag",
    "drv_debug": "diag",
    "drv_order": "diag",
    "drv_help": "diag",
    "dev": "diag",
    "dev_tree": "diag",
    "dev_list": "diag",
    "dev_info": "diag",
    "dev_debug": "diag",
    "dev_help": "diag",
    "dmesg": "watchdog",
    "dns": "net",
    "dnstest": "net",
    "dskstat": "block",
    "du": "fs",
    "dumpinfo": "recovery",
    "dyn_hello": "l1",
    "e1000e": "nic",
    "e1000e_test": "nic",
    "echo": "recovery",
    "edit": "fs",
    "encoding": "display",
    "encoding-test": "display",
    "es1370": "snd",
    "es1370_test": "snd",
    "exc": "input",
    "exec_test": "l1",
    "fatmount": "fs",
    "fatstat": "fs",
    "fdref_test": "l1",
    "files": "mega",
    "firewall": "net",
    "font": "display",
    "font-test": "display",
    "fork_test": "l1",
    "frag": "core",
    "free": "ush",
    "fs_mount_test": "block",
    "fsck": "block",
    "fstest": "fs",
    "g6_exec_a": "l1",
    "g6_exec_b": "l1",
    "g6_oom": "l1",
    "g6_test": "l1",
    "g7mmap": "l1",
    "gameport": "camera",
    "gameporttest": "camera",
    "grep": "fs",
    "grub-install": "block",
    "halt": "power",
    "halt_test": "power",
    "hda": "snd",
    "hda_test": "snd",
    "head": "ush",
    "health": "watchdog",
    "heap": "core",
    "heapbounds": "core",
    "heaptest": "core",
    "hello": "l1",
    "help": "recovery",
    "help_a_test": "recovery",
    "help_default_test": "recovery",
    "help_wp_test": "recovery",
    "hpet": "time",
    "hwinfo": "mega",
    "i2cdetect": "input",
    "i2cget": "input",
    "i2cset": "input",
    "i2ctest": "input",
    "ifconfig": "net",
    "igb": "nic",
    "igb_test": "nic",
    "ime": "display",
    "ime-test": "display",
    "install": "block",
    "int3_user": "l1",
    "ip": "net",
    "ir": "camera",
    "irqabitest": "core",
    "irtest": "camera",
    "ixgbe": "nic",
    "ixgbe_test": "nic",
    "kill": "core",
    "l1test": "l1",
    "lang": "display",
    "ld_so": "l1",
    "ldd": "l1",
    "ln": "ush",
    "logcat": "watchdog",
    "logctl": "watchdog",
    "loop": "l1",
    "ls": "fs",
    "lsblk": "block",
    "lspci": "net",
    "main_dyn": "l1",
    "mem": "core",
    "memtest": "core",
    "mkdir": "fs",
    "mkfs.exfat": "block",
    "mkfs.ext4": "block",
    "mkfs.fat32": "block",
    "mmap_multi": "l1",
    "mmap_test": "l1",
    "mount": "fs",
    "mounts": "fs",
    "mprotect_test": "l1",
    "msitest": "input",
    "multi": "core",
    "mv": "fs",
    "nano": "ush",
    "net-tool": "mega",
    "netstat": "net",
    "nf_test": "net",
    "nic_rw_test": "nic",
    "nice": "core",
    "nvme": "block",
    "nvme_test": "block",
    "nvme_status": "block",
    "nvme_stress": "block",
    "nvme_conc": "block",
    "nvme_fault": "block",
    "other_nic_test": "nic",
    "p3_test": "l1",
    "parallel": "camera",
    "paralleltest": "camera",
    "parted": "block",
    "partition_test": "block",
    "pcibars": "input",
    "pcidump": "input",
    "pcie": "input",
    "pf_test": "l1",
    "p0leak": "core",
    "p2test": "core",
    "pftest": "core",
    "pie_test": "l1",
    "ping": "net",
    "pipe_test": "l1",
    "play": "snd",
    "pmmrace": "core",
    "pmtimer": "time",
    "power": "mega",
    "poweroff": "power",
    "poweroff_test": "power",
    "priv_test": "l1",
    "ps": "core",
    "pwd": "fs",
    "real_hw_test": "block",
    "real_update_test": "ota",
    "reboot": "ota",
    "reboot_test": "power",
    "reloc_test": "l1",
    "rm": "fs",
    "rmdir": "fs",
    "rollback": "ota",
    "route": "net",
    "rtc": "time",
    "rtl810x": "nic",
    "rtl810x_test": "nic",
    "rtl8125": "nic",
    "rtl8125_test": "nic",
    "rtl8139": "nic",
    "rtl8139_test": "nic",
    "rtl8168": "nic",
    "rtl8168_test": "nic",
    "run": "core",
    "sample_rate_test": "snd",
    "sb16": "snd",
    "sb16_test": "snd",
    "sched": "core",
    "scsi": "camera",
    "scsitest": "camera",
    "sed": "ush",
    "select_test": "l1",
    "select_zero_test": "l1",
    "serial_encoding": "display",
    "shutdown": "power",
    "signal_test": "l1",
    "sigsegv_test": "l1",
    "sleep": "power",
    "smbus": "input",
    "smbustest": "input",
    "so_test": "l1",
    "sort": "ush",
    "sound": "snd",
    "sound-tool": "mega",
    "spawn": "core",
    "sse_test": "l1",
    "ssh": "crypto",
    "sshd": "crypto",
    "stackovf": "l1",
    "stat": "ush",
    "stats": "display",
    "suspend": "power",
    "suspend_test": "power",
    "sync": "block",
    "syncstat": "core",
    "synctest": "core",
    "sysdiag": "mega",
    "tail": "ush",
    "tcpcc_test": "net",
    "tcpstats": "net",
    "tcptest": "net",
    "timer": "input",
    "top": "ush",
    "touch": "fs",
    "touchpad": "input",
    "touchtest": "input",
    "tree": "fs",
    "tsc": "time",
    "tui": "display",
    "tui-drv": "display",
    "tui-ext": "display",
    "tui-hw": "display",
    "tui-net": "display",
    "tui-sys": "display",
    "tui-sysinfo": "display",
    "tui-test": "display",
    "tui-time": "display",
    "umount": "fs",
    "uname": "display",
    "uniq": "ush",
    "update": "mega",  # WP-l1apps-merge: now the OTA mega-app
    "update_check_test": "ota",
    "update_download_test": "ota",
    "update_install_test": "ota",
    "update_local_test": "ota",
    "update_pkg_test": "ota",
    "update_rollback_test": "ota",
    "update_status_test": "ota",
    "update_verify_test": "ota",
    "usb": "usb",
    "usb_audio_test": "snd",
    "usb_core_test": "usb",
    "usb_hotplug_test": "usb",
    "usb_hub_test": "usb",
    "usb_kbd_test": "usb",
    "usb_mouse_test": "usb",
    "usb_serial_test": "usb",
    "usb_storage_test": "usb",
    "usbaudio": "snd",
    "usbdev": "usb",
    "ush": "l1",
    "uvc": "camera",
    "uvctest": "camera",
    "vi": "ush",
    "virtio_blk_test": "block",
    "virtio_snd_test": "snd",
    "virtiosnd": "snd",
    "vmkernelpt": "core",
    "vmmap": "core",
    "vmtest": "core",
    "volume": "snd",
    "watchdog": "watchdog",
    "wc": "ush",
    "wget": "net",
    "wifi": "nic",
    "write": "block",
}


def wp_tag(name):
    """Work-package tag for a registry entry (unknown -> l1)."""
    return WP_TAGS.get(name, "l1")


L1 = os.path.join(ROOT, "ocos", "l1apps")
BUILD = os.path.join(ROOT, "build")
APPS = os.path.join(ROOT, "ocos", "apps")   # NAK: pure-ELF products (gitignored)
HEADER = os.path.join(ROOT, "ocos", "kernel", "userprogs_data.h")
USER_LD = os.path.join(L1, "user.ld")
LD_SO_LD = os.path.join(L1, "ld_so.ld")

# ---- 3.0.0-WP06g2: per-app i18n resources --------------------------------
# Folder apps carry theirs in src/L1/<name>/i18n/{en,zh}.json; the
# legacy flat programs (no folder of their own) in
# src/L1/_i18n/<name>/{en,zh}.json.  EVERY program must have both
# files - the strict gate fails the build on a missing resource (a
# program without i18n is a delivery violation, not a warning).  The
# reserved key "_hint" is the registry hint (help -a renders it; the
# manual pages quote it), everything else is app text looked up at
# runtime through ocos/interface/l1_i18n_api.h tr_("key").
I18N_FLAT_DIR = os.path.join(L1, "_i18n")
I18N_APPS = []   # (name, en_dict, zh_dict) collected for stats + hints


def i18n_json_paths(name, kind):
    if kind == "folder":
        base = os.path.join(L1, name, "i18n")
    else:
        base = os.path.join(I18N_FLAT_DIR, name)
    return os.path.join(base, "en.json"), os.path.join(base, "zh.json")


def i18n_load(name, kind):
    """Strict-load both dictionaries; returns (en, zh)."""
    dicts = []
    for p in i18n_json_paths(name, kind):
        if not os.path.exists(p):
            fail(f"i18n resource missing: {p}\n"
                 "  every program needs i18n/en.json + i18n/zh.json "
                 "(flat programs: src/L1/_i18n/<name>/)")
        try:
            with open(p, "r", encoding="utf-8") as f:
                d = json.load(f)
        except (OSError, ValueError) as e:
            fail(f"i18n resource unreadable: {p}: {e}")
        if not isinstance(d, dict):
            fail(f"i18n resource must be a flat object: {p}")
        for k, v in d.items():
            if not isinstance(k, str) or not isinstance(v, str):
                fail(f"i18n keys/values must be strings: {p} ({k!r})")
        dicts.append(d)
    return dicts[0], dicts[1]


def c_str_escape(s):
    out = []
    for ch in s:
        if ch == '"':
            out.append('\\"')
        elif ch == "\\":
            out.append("\\\\")
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\t":
            out.append("\\t")
        else:
            out.append(ch)
    return "".join(out)


def gen_i18n_c(name, en, zh):
    """Emit build/userprogs_i18n/<name>_i18n.c; returns the path.

    Tables are emitted KEY-SORTED so tr_() can binary-search them
    (ocos/interface/l1_i18n_api.h).  An empty dictionary emits a one-row sentinel
    table with N=0 (the lookup never touches it)."""
    outdir = os.path.join(BUILD, "userprogs_i18n")
    os.makedirs(outdir, exist_ok=True)
    path = os.path.join(outdir, f"{name}_i18n.c")

    def table(d):
        items = sorted(d.items())
        if not items:
            return "{ { 0, 0 } }"
        rows = ",\n".join(
            f'    {{ "{c_str_escape(k)}", "{c_str_escape(v)}" }}'
            for k, v in items)
        return "{" + rows + "\n}"

    with open(path, "w", encoding="utf-8") as f:
        f.write(f"/* Auto-generated by tools/gen_userprogs.py - DO NOT EDIT.\n"
                f" * App i18n tables: {name} (i18n/en.json + i18n/zh.json). */\n"
                f"#include \"l1_i18n_api.h\"\n"
                f"\n"
                f"const struct i18n_kv I18N_EN[] = {table(en)};\n"
                f"const int I18N_EN_N = {len(en)};\n"
                f"const struct i18n_kv I18N_ZH[] = {table(zh)};\n"
                f"const int I18N_ZH_N = {len(zh)};\n")
    return path

CC = os.environ.get("CC", "/usr/bin/gcc")
NASM = os.environ.get("NASM", "nasm")
LD = os.environ.get("LD", "/usr/bin/ld")

CFLAGS_BASE = [
    "-ffreestanding", "-fno-stack-protector", "-fno-pie", "-fno-pic",
    "-mno-red-zone", "-mno-sse", "-mno-mmx", "-mno-3dnow",
    "-fno-asynchronous-unwind-tables",
    "-Wall", "-Wextra", "-Werror", "-O2", "-std=gnu11",
    "-I", os.path.join(ROOT, "ocos", "interface"),
    # WP-11b-fix5: the L0 error-code vocabulary (include/oc_errno.h) is
    # part of the L1 contract - sys_kill reports -OC_EPERM and friends
    "-I", os.path.join(ROOT, "include"),
]

# Legacy flat-file build modes (carried over verbatim from the v2.x
# Makefile userprogs recipe so every existing program keeps its exact
# image type: pie/pie-foo are ET_DYN with PT_INTERP=/lib/ld.so and the
# kernel would reject a silent ET_EXEC downgrade).
FLAT_PIE = {"dyn_hello.c", "pie_test.c"}
FLAT_PIE_FOO = {"so_test.c", "dlsym_test.c", "reloc_test.c", "main_dyn.c"}

ET_EXEC = 2
ET_DYN = 3
PT_INTERP = 3


def ident(name):
    """C symbol safe form of a program name (mkfs.fat32 -> mkfs_fat32)."""
    import re as _re
    return _re.sub(r"\W", "_", name)


def fail(msg):
    print(f"gen_userprogs: ERROR: {msg}", file=sys.stderr)
    sys.exit(1)


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print(" ".join(cmd))
        print(r.stdout)
        print(r.stderr, file=sys.stderr)
        fail("command failed (see above)")
    return r


def verify_elf(name, data, mode):
    if len(data) < 64 or data[:4] != b"\x7fELF":
        fail(f"{name}: not an ELF")
    e_type = struct.unpack_from("<H", data, 16)[0]
    if mode in ("pie", "pie-foo"):
        if e_type != ET_DYN:
            fail(f"{name}: e_type={e_type}, expected ET_DYN for {mode}")
    elif mode == "exec":
        if e_type != ET_EXEC:
            fail(f"{name}: e_type={e_type}, expected ET_EXEC")
    # ld_so is linked at 0x10000000 with its own script; e_type stays
    # ET_EXEC, verified by the kernel loader at runtime anyway.


def build_crt0():
    """Compile the shared ring-3 crt0 trampoline
    (ocos/interface/l1_crt_entry.asm).  Every folder app links it: it
    reads the execve stack layout
    (argc at [rsp]) BEFORE any compiler prologue and tail-calls
    app_main(argc, argv) - a compiled C _start() cannot do that
    (the compiler may insert `sub $N,%rsp` before any inline asm;
    the WP04 G5 live-catch)."""
    obj = os.path.join(BUILD, "crt0.o")
    run([NASM, "-f", "elf64", "-F", "dwarf", "-g",
         os.path.join(ROOT, "ocos", "interface", "l1_crt_entry.asm"), "-o", obj])
    return obj


def build_solib():
    solib_py = os.path.join(ROOT, "tools", "build_solib.py")
    r = subprocess.run([sys.executable, solib_py], capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, end="")
        print(r.stderr, file=sys.stderr)
        fail("build_solib.py failed (pie-foo programs need build/libfoo.so)")
    return r.stdout


def compile_c(name, c_paths, mode, extra_cflags=None, extra_objs=None):
    """Compile every .c to an object; link per mode; return ELF bytes."""
    objs = []
    cflags = list(CFLAGS_BASE) + (extra_cflags or [])
    if mode == "exec":
        pass
    elif mode in ("pie", "pie-foo"):
        cflags = [f for f in cflags if f not in ("-fno-pie", "-fno-pic")]
        cflags += ["-fPIE"]
    elif mode == "ld_so":
        pass
    for i, c in enumerate(c_paths):
        obj = os.path.join(BUILD, f"{name}_up{i}.o")
        run([CC, *cflags, "-c", c, "-o", obj])
        objs.append(obj)
    elf = os.path.join(APPS, f"{name}.elf")
    if mode == "exec":
        run([LD, "-n", "-nostdlib", "-T", USER_LD,
             "-z", "max-page-size=0x1000", "-z", "noexecstack",
             "-o", elf, *(extra_objs or []), *objs])
    elif mode == "ld_so":
        run([LD, "-n", "-nostdlib", "-T", LD_SO_LD,
             "-z", "max-page-size=0x1000", "-z", "noexecstack",
             "-o", elf, *objs])
    elif mode == "pie":
        run([CC, "-nostdlib", "-pie", "-Wl,--no-as-needed",
             "-Wl,--dynamic-linker=/lib/ld.so", "-o", elf, *objs])
    elif mode == "pie-foo":
        foo = os.path.join(BUILD, "libfoo.so")
        if not os.path.exists(foo):
            fail(f"{name}: build/libfoo.so missing")
        run([CC, "-nostdlib", "-pie", "-Wl,--no-as-needed",
             "-Wl,--dynamic-linker=/lib/ld.so",
             "-L", BUILD, "-lfoo", "-o", elf, *objs])
    subprocess.run(["strip", "--strip-debug", elf], check=False)
    with open(elf, "rb") as f:
        data = f.read()
    verify_elf(name, data, mode)
    return data


def compile_asm(name, asm_paths, ld_script=USER_LD, extra_objs=None):
    objs = []
    for i, a in enumerate(asm_paths):
        obj = os.path.join(BUILD, f"{name}_up{i}.o")
        run([NASM, "-f", "elf64", "-F", "dwarf", "-g", a, "-o", obj])
        objs.append(obj)
    elf = os.path.join(APPS, f"{name}.elf")
    run([LD, "-n", "-nostdlib", "-T", ld_script,
         "-z", "max-page-size=0x1000", "-z", "noexecstack",
         "-o", elf, *(extra_objs or []), *objs])
    subprocess.run(["strip", "--strip-debug", elf], check=False)
    with open(elf, "rb") as f:
        data = f.read()
    verify_elf(name, data, "exec")
    return data


def discover():
    """-> ordered [(name, kind, paths)] ; kind in c/asm with build mode."""
    progs = []  # (name, task-dict)

    # folder apps: name = folder name (one command = one app = one folder)
    for entry in sorted(os.listdir(L1)):
        d = os.path.join(L1, entry)
        if not os.path.isdir(d) or entry in ("_shared", "_i18n"):
            continue
        # WP-runtime-hardening 4.7: CONFIG_TUI=n - the TUI app folders
        # are not discovered: no image, no registry entry, no i18n
        # resource (one knob, three artifacts gone together).
        if TUI_SKIP and entry in TUI_APP_DIRS:
            continue
        if not os.path.exists(os.path.join(d, "main.c")) and \
           not os.path.exists(os.path.join(d, "main.asm")):
            fail(f"src/L1/{entry}/ has no main.c or main.asm - every app "
                 "folder needs exactly one entry point")
        cs = sorted(os.path.splitext(f)[0] and os.path.join(d, f)
                    for f in os.listdir(d) if f.endswith(".c"))
        asms = sorted(os.path.join(d, f)
                      for f in os.listdir(d) if f.endswith(".asm"))
        progs.append((entry, "folder", cs, asms))

    # legacy flat programs: name = basename
    flats = sorted(f for f in os.listdir(L1)
                   if os.path.isfile(os.path.join(L1, f))
                   and (f.endswith(".c") or f.endswith(".asm")))
    for f in flats:
        if f == "libfoo.c":
            continue  # solib, handled by build_solib.py
        name = os.path.splitext(f)[0]
        path = os.path.join(L1, f)
        mode = "exec"
        if f == "ld_so.c":
            mode = "ld_so"
        elif f in FLAT_PIE:
            mode = "pie"
        elif f in FLAT_PIE_FOO:
            mode = "pie-foo"
        progs.append((name, "flat", [path] if f.endswith(".c") else [],
                      [path] if f.endswith(".asm") else [], mode))
    return progs


def emit(progs, blobs):
    lines = []
    lines.append("/* SPDX-License-Identifier: Apache-2.0 */")
    lines.append("/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */")
    lines.append("/* Auto-generated by tools/gen_userprogs.py - DO NOT EDIT.")
    lines.append(" *")
    lines.append(" * 3.0.0-WP04: every ring-3 program embedded in the")
    lines.append(" * kernel image, plus the OC_USERPROGS[] name registry")
    lines.append(" * (the execve surface - core_userprog_lookup() walks")
    lines.append(" * the registry, nothing is hand-registered).")
    lines.append(" *")
    lines.append(" * 3.0.0-WP04 G11c identity-window relief: each program")
    lines.append(" * ships as its OWN gzip stream (userprog_gz_<sym>[];")
    lines.append(" * core_usermode.c inflates lazily per app into a heap")
    lines.append(" * cache on first exec - the raw arrays were 527 KiB of")
    lines.append(" * .rodata and the link outran the 0x400000 guard).")
    lines.append(" * The DEFAULT entry (ush) stays raw: the l1 launcher's")
    lines.append(" * OC_L1_APP_DECL needs compile-time ELF pointers before")
    lines.append(" * any lookup can run.) */")
    lines.append("")
    lines.append('#include "types.h"')
    lines.append("")
    # WP-vfs-real-root-and-l1-elf-loading 4.2: ONLY the default boot entry
    # is embedded.  Every other program ships as a standalone ELF under
    # /l1apps on the medium and is loaded from there by
    # services/l1/svc_l1_disk.c, so the kernel no longer carries an
    # executable table of the L1 set.
    #
    # Why ush stays embedded: the launcher starts it at the end of kmain,
    # and on a machine whose medium is unreadable there would otherwise
    # be no way to reach a shell at all.  One program is the minimum that
    # keeps the machine recoverable; the other 297 are file-system facts.
    for (name, kind, cs, asms, *rest) in progs:
        data = blobs[name]
        sym = ident(name)
        if name == "ush":
            lines.append(f"const u8 userprog_{sym}[] = {{")
            for i in range(0, len(data), 16):
                chunk = data[i:i + 16]
                hex_vals = ", ".join(f"0x{b:02x}" for b in chunk)
                comma = "," if i + 16 < len(data) else ""
                lines.append(f"    {hex_vals}{comma}")
            lines.append("};")
            lines.append(f"const u64 userprog_{sym}_size = {len(data)};")
            lines.append("")
            continue
        # WP-vfs-real-root-and-l1-elf-loading 4.2: NO embedded bytes for
        # this program.  Its ELF is written to ocos/apps/<name>.elf by
        # compile_c()/compile_asm() above and shipped on the medium under
        # /l1apps; the loader reads it from the file system.  Emitting a
        # gzip stream here would keep the whole L1 set in the kernel image
        # (439 KiB) and would also resurrect a deleted program.
        lines.append(f"/* {name}: shipped as /l1apps/{name}.elf ({len(data)} bytes) - not embedded */")
        lines.append("")
    # the registry: DISPLAY METADATA ONLY
    lines.append("/* The L1 name table - DISPLAY METADATA ONLY.")
    lines.append(" *")
    lines.append(" * WP-vfs-real-root-and-l1-elf-loading 4.2: this is no longer")
    lines.append(" * an executable table.  A program's bytes live on the medium")
    lines.append(" * under /l1apps/<name>.elf and are read by")
    lines.append(" * services/l1/svc_l1_disk.c; this array carries only what the")
    lines.append(" * help renderers need (the work-package tag and the bilingual")
    lines.append(" * hint) plus the one embedded entry (ush) the launcher needs")
    lines.append(" * before any file system exists.")
    lines.append(" *")
    lines.append(" * Deleting /l1apps/ls.elf removes the `ls` command even though")
    lines.append(" * \"ls\" still appears here: this table lists NAMES for")
    lines.append(" * presentation, and lookup consults the medium first. */")
    lines.append("const struct oc_userprog_decl OC_USERPROGS[] = {")
    hints = {n: (en.get("_hint", ""), zh.get("_hint", ""))
             for (n, en, zh) in I18N_APPS}
    for (name, *_rest) in progs:
        sym = ident(name)
        wp = wp_tag(name)
        hint_en, hint_zh = hints.get(name, ("", ""))
        if name == "ush":
            lines.append(f"    {{ \"{name}\", (const u8 *)0, userprog_{sym}, "
                         f"0, {len(blobs[name])}, \"{wp}\", "
                         f"\"{c_str_escape(hint_en)}\", \"{c_str_escape(hint_zh)}\" }},")
        else:
            lines.append(f"    {{ \"{name}\", (const u8 *)0, (const u8 *)0, "
                         f"0, 0, \"{wp}\", "
                         f"\"{c_str_escape(hint_en)}\", \"{c_str_escape(hint_zh)}\" }},")
    lines.append("};")
    lines.append(f"const u64 OC_USERPROGS_COUNT = {len(progs)};")
    lines.append(f"#define OC_USERPROGS_COUNT_LITERAL {len(progs)}")
    text = "\n".join(lines) + "\n"
    # 3.0.0-WP06g2: idempotent emit.  The header is now a REAL make
    # target (see the Makefile USERPROGS_HDR rule), so an unchanged
    # regeneration must NOT touch the file - rewriting it would bump
    # the mtime and force a pointless core_usermode.o rebuild on
    # every `make all`.  Byte-compare first, write only on change.
    try:
        with open(HEADER, "r") as f:
            old = f.read()
    except OSError:
        old = None
    if old == text:
        print(f"gen_userprogs: {HEADER} unchanged (mtime kept)")
        return
    with open(HEADER, "w") as f:
        f.write(text)


def main():
    global CRT0
    os.makedirs(BUILD, exist_ok=True)
    os.makedirs(APPS, exist_ok=True)
    CRT0 = build_crt0()
    # Mirror the kernel L1SVC numbering into the app library FIRST so
    # wrapper apps always compile against the current contract.
    r = subprocess.run([sys.executable,
                        os.path.join(ROOT, "tools", "gen_l1svc_ops.py")],
                       capture_output=True, text=True)
    print(r.stdout, end="")
    if r.returncode != 0:
        print(r.stderr, file=sys.stderr)
        fail("gen_l1svc_ops.py failed")

    out = build_solib()
    print(out, end="")

    progs = discover()
    # Global A-Z by name: folder apps and legacy flat programs share ONE
    # sorted registry (the help_*_test apps assert this invariant).
    progs.sort(key=lambda t: t[0])
    names = [p[0] for p in progs]
    if len(set(names)) != len(names):
        dup = [n for n in names if names.count(n) > 1]
        fail(f"duplicate program names (folder vs flat?): {dup}")

    blobs = {}
    for (name, kind, cs, asms, *rest) in progs:
        mode = rest[0] if rest else "exec"
        # 3.0.0-WP06g2: strict i18n gate + the generated tables.
        en, zh = i18n_load(name, kind)
        I18N_APPS.append((name, en, zh))
        i18n_c = None
        if cs and mode != "ld_so":
            i18n_c = gen_i18n_c(name, en, zh)
        if kind == "flat":
            if cs:
                flat_cs = list(cs) + ([i18n_c] if i18n_c else [])
                data = compile_c(name, flat_cs, mode)
            else:
                data = compile_asm(name, asms,
                                  LD_SO_LD if mode == "ld_so" else USER_LD)
        else:
            # folder app: C sources + optional asm, always plain exec.
            # build/crt0.o (assembled from ocos/interface/l1_crt_entry.asm)
            # provides _start (the app defines app_main); a folder program
            # that still defines its own _start (ush) links exactly as
            # before - no crt0, no duplicate entry.
            main_c = cs[0] if cs else ""
            crt = []
            if main_c and os.path.exists(main_c) and \
               "int app_main(" in open(main_c).read():
                crt = [CRT0]
            if i18n_c:
                cs = list(cs) + [i18n_c]
            if cs and asms:
                # link both kinds: compile asm first, then ld everything
                objs = []
                for i, a in enumerate(asms):
                    obj = os.path.join(BUILD, f"{name}_xsm{i}.o")
                    run([NASM, "-f", "elf64", "-F", "dwarf", "-g", a, "-o", obj])
                    objs.append(obj)
                for i, c in enumerate(cs):
                    obj = os.path.join(BUILD, f"{name}_x{i}.o")
                    run([CC, *CFLAGS_BASE, "-c", c, "-o", obj])
                    objs.append(obj)
                elf = os.path.join(APPS, f"{name}.elf")
                run([LD, "-n", "-nostdlib", "-T", USER_LD,
                     "-z", "max-page-size=0x1000", "-z", "noexecstack",
                     "-o", elf, *objs])
                subprocess.run(["strip", "--strip-debug", elf], check=False)
                with open(elf, "rb") as f:
                    data = f.read()
                verify_elf(name, data, "exec")
            elif cs:
                data = compile_c(name, cs, "exec", extra_objs=crt)
            else:
                data = compile_asm(name, asms, extra_objs=crt)
        blobs[name] = data
        print(f"gen_userprogs: {name} = {len(data)} bytes [{mode}]")

    emit(progs, blobs)
    total = sum(len(b) for b in blobs.values())
    zh_hints = sum(1 for (_n, _e, zh) in I18N_APPS if zh.get("_hint"))
    tui_note = ("skipping 9 tui* folders (CONFIG_TUI=n)"
                if TUI_SKIP else f"CONFIG_TUI={CONFIG_TUI}")
    print(f"gen_userprogs: {len(progs)} programs, {total} bytes total "
          f"-> {HEADER} [{tui_note}]")
    print(f"gen_userprogs: i18n: {len(I18N_APPS)} apps carry "
          f"en+zh resources, {zh_hints} zh hints present")


if __name__ == "__main__":
    main()
