#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""tools/fix_i18n_missing_keys.py - close the "English text used as a tr_() key"
gap.

THE DEFECT THIS FIXES
=====================
A scan of every L1 app found 49 places that call tr_("...") with the English
SENTENCE as the key:

    puts_(tr_("usage: cp <src> <dst>\\n"));

The app's i18n/en.json has no such key. Per the documented miss semantics
(l1_i18n_api.h: a miss returns the key itself) that call prints the English
sentence under EVERY locale - so the string looks internationalised in the
source and is in fact untranslated at runtime. It is worse than an obvious
hard-code, because a coverage check that counts tr_() calls scores it as
done.

WHAT THIS TOOL DOES
===================
For each such call site it installs a real, stable key:

    tr_("usage: cp <src> <dst>\\n")  ->  tr_("cp_usage")

and adds that key to the app's en.json (English original) and zh.json
(Chinese translation), so the string renders in both locales.

Key names are SEMANTIC, not slugged from the sentence - a generated slug of
"cp: '" is "cp", which says nothing and collides. The mapping below is
hand-written for exactly that reason; it is data, so it is auditable.

The tool is idempotent: running it twice changes nothing the second time,
and it refuses to overwrite an existing key with different text.

Usage:
    python3 tools/fix_i18n_missing_keys.py [--check]

    --check  report what would change and exit non-zero if anything would
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
L1APPS = os.path.join(ROOT, "ocos", "l1apps")

# ---------------------------------------------------------------------------
# The mapping: app -> { english-text-as-currently-written: (key, chinese) }
#
# English lives in en.json (source of truth, byte-identical to what the code
# printed before), Chinese in zh.json. Fragment keys (like cp_sep_and) are
# legitimate: the sentence is assembled from pieces at runtime, so the pieces
# are translated individually - that is how the original code composed it.
# ---------------------------------------------------------------------------
MAP = {
    "chmod": {
        "chmod: cannot change mode\n": ("chmod_err_mode", "chmod：无法修改权限模式\n"),
        "usage: chmod <mode> <path>   (mode in octal, e.g. 644)\n":
            ("chmod_usage", "用法：chmod <模式> <路径>   （模式为八进制，例如 644）\n"),
    },
    "chown": {
        "chown: cannot change owner\n": ("chown_err_owner", "chown：无法修改属主\n"),
        "usage: chown <uid>[:<gid>] <path>\n":
            ("chown_usage", "用法：chown <uid>[:<gid>] <路径>\n"),
    },
    "cp": {
        "cp: '": ("cp_prefix", "cp：'"),
        "' and '": ("cp_sep_and", "' 与 '"),
        "' are the same file\n": ("cp_same_file", "' 是同一个文件\n"),
        "usage: cp <src> <dst>\n": ("cp_usage", "用法：cp <源> <目标>\n"),
    },
    "mv": {
        "mv: '": ("mv_prefix", "mv：'"),
        "' and '": ("mv_sep_and", "' 与 '"),
        "' are the same file\n": ("mv_same_file", "' 是同一个文件\n"),
        "usage: mv <src> <dst>\n": ("mv_usage", "用法：mv <源> <目标>\n"),
    },
    "date": {
        " ms since boot (no RTC driver)\n": ("date_ms_since_boot", " 毫秒（自启动起，无 RTC 驱动）\n"),
    },
    "df": {
        " files (kernel df for full mount table)\n":
            ("df_files_note", " 个文件（用内核 df 查看完整挂载表）\n"),
    },
    "dmesg": {
        "dmesg: service call failed (rc=-1)\n":
            ("dmesg_err_svc", "dmesg：服务调用失败（rc=-1）\n"),
    },
    "edit": {
        " <file>\n": ("edit_file_arg", " <文件>\n"),
    },
    "free": {
        "free: SYS_MEMINFO unavailable (kernel too old)\n":
            ("free_err_unavail", "free：SYS_MEMINFO 不可用（内核版本过旧）\n"),
    },
    "grep": {
        "usage: grep <pattern>\n": ("grep_usage", "用法：grep <模式>\n"),
    },
    "health": {
        "health: service call failed (rc=-1)\n":
            ("health_err_svc", "health：服务调用失败（rc=-1）\n"),
        "usage: health [watch|export [path]]\n":
            ("health_usage", "用法：health [watch|export [路径]]\n"),
    },
    "help_default_test": {
        "help_default_test: run 'help' to see the full A-Z listing\n":
            ("hdt_hint", "help_default_test：运行 'help' 查看完整 A-Z 列表\n"),
    },
    "help_wp_test": {
        "help_wp_test: run 'help' to see the flat A-Z listing\n":
            ("hwt_hint", "help_wp_test：运行 'help' 查看扁平 A-Z 列表\n"),
    },
    "ifconfig": {
        ": kernel bridge unavailable\n": ("ifcfg_bridge_unavail", "：内核网桥不可用\n"),
    },
    "kill": {
        "usage: kill <pid>\n": ("kill_usage", "用法：kill <进程号>\n"),
    },
    "ln": {
        "ln: cannot create symlink (target must be an absolute path)\n":
            ("ln_err_symlink", "ln：无法创建符号链接（目标必须是绝对路径）\n"),
        "usage: ln <old> <new> | ln -s <abs-target> <linkpath>\n":
            ("ln_usage", "用法：ln <旧> <新> | ln -s <绝对目标> <链接路径>\n"),
    },
    "mkdir": {
        "usage: mkdir <path>\n": ("mkdir_usage", "用法：mkdir <路径>\n"),
    },
    "nano": {
        " <file>\n": ("nano_file_arg", " <文件>\n"),
    },
    "netstat": {
        ": kernel bridge unavailable\n": ("netstat_bridge_unavail", "：内核网桥不可用\n"),
    },
    "p2test": {
        "usage: p2test <utf8|read0|pipe>\n":
            ("p2t_usage", "用法：p2test <utf8|read0|pipe>\n"),
    },
    "ping": {
        "ping: kernel bridge unavailable\n": ("ping_bridge_unavail", "ping：内核网桥不可用\n"),
        "usage: ping <host>\n": ("ping_usage", "用法：ping <主机>\n"),
    },
    "ps": {
        "ps: SYS_PS unavailable (kernel too old)\n":
            ("ps_err_unavail", "ps：SYS_PS 不可用（内核版本过旧）\n"),
    },
    "rm": {
        "usage: rm <file>\n": ("rm_usage", "用法：rm <文件>\n"),
    },
    "rmdir": {
        "usage: rmdir <path>\n": ("rmdir_usage", "用法：rmdir <路径>\n"),
    },
    "run": {
        "run: fork failed\n": ("run_err_fork", "run：fork 失败\n"),
        "started in background\n": ("run_bg_started", "已在后台启动\n"),
        "usage: run <program>   (registered programs below)\n":
            ("run_usage", "用法：run <程序>   （已注册程序见下）\n"),
    },
    "sed": {
        "sed: unknown script\n": ("sed_err_script", "sed：未知脚本\n"),
        "usage: sed s/old/new/[g] [file] | sed -n Np [file] | sed Nd [file]\n":
            ("sed_usage", "用法：sed s/旧/新/[g] [文件] | sed -n Np [文件] | sed Nd [文件]\n"),
    },
    "stat": {
        " bytes\n": ("stat_bytes_suffix", " 字节\n"),
        "usage: stat <path>\n": ("stat_usage", "用法：stat <路径>\n"),
    },
    "top": {
        " free\n": ("top_free_suffix", " 空闲\n"),
        " ms\n": ("top_ms_suffix", " 毫秒\n"),
    },
    "touch": {
        "usage: touch <file>\n": ("touch_usage", "用法：touch <文件>\n"),
    },
    "ush": {
        "ush: command not found: ": ("ush_cmd_not_found", "ush：找不到命令："),
    },
    "wget": {
        "usage: wget <host> [port] [path]\n":
            ("wget_usage", "用法：wget <主机> [端口] [路径]\n"),
        "wget: kernel bridge unavailable\n":
            ("wget_bridge_unavail", "wget：内核网桥不可用\n"),
    },
    "write": {
        "usage: write <path> <text>\n": ("write_usage", "用法：write <路径> <文本>\n"),
    },
}


def c_unescape(lit: str) -> str:
    """Turn the C string literal body into the actual text (\\n -> newline)."""
    out = []
    i = 0
    while i < len(lit):
        if lit[i] == "\\" and i + 1 < len(lit):
            n = lit[i + 1]
            if n == "n":
                out.append("\n")
            elif n == "t":
                out.append("\t")
            elif n == "\\":
                out.append("\\")
            elif n == '"':
                out.append('"')
            else:
                out.append("\\" + n)
            i += 2
            continue
        out.append(lit[i])
        i += 1
    return "".join(out)


def c_escape(text: str) -> str:
    """Encode text back into a C string literal body."""
    out = []
    for ch in text:
        if ch == "\n":
            out.append("\\n")
        elif ch == "\t":
            out.append("\\t")
        elif ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        else:
            out.append(ch)
    return "".join(out)


def load_json(p):
    with open(p, encoding="utf-8") as f:
        return json.load(f)


def dump_json(p, d):
    with open(p, "w", encoding="utf-8") as f:
        json.dump(d, f, ensure_ascii=False, indent=2)
        f.write("\n")


def main():
    check = "--check" in sys.argv
    total_keys = 0
    total_sites = 0
    problems = []

    for app, mapping in MAP.items():
        app_dir = os.path.join(L1APPS, app)
        en_p = os.path.join(app_dir, "i18n", "en.json")
        zh_p = os.path.join(app_dir, "i18n", "zh.json")
        if not os.path.isfile(en_p):
            problems.append(f"{app}: missing i18n/en.json")
            continue
        en = load_json(en_p)
        zh = load_json(zh_p) if os.path.isfile(zh_p) else {}

        changed = False

        # 1. install the resources
        for literal, (key, zh_text) in mapping.items():
            text = c_unescape(literal)
            if key in en and en[key] != text:
                problems.append(
                    f"{app}: key {key!r} already exists with different text")
                continue
            if en.get(key) != text:
                en[key] = text
                changed = True
            if zh.get(key) != zh_text:
                zh[key] = zh_text
                changed = True
            total_keys += 1

        # 2. rewrite the call sites in every C source of the app
        for fn in sorted(os.listdir(app_dir)):
            if not fn.endswith(".c"):
                continue
            path = os.path.join(app_dir, fn)
            with open(path, encoding="utf-8") as f:
                src = f.read()
            new = src
            for literal, (key, _zh) in mapping.items():
                # `literal` is already the exact source spelling (\n as two
                # characters), which is what appears between the quotes
                needle = 'tr_("' + c_escape(c_unescape(literal)) + '")'
                if needle in new:
                    total_sites += new.count(needle)
                    new = new.replace(needle, 'tr_("' + key + '")')
            if new != src:
                if not check:
                    with open(path, "w", encoding="utf-8") as f:
                        f.write(new)
                changed = True

        if changed and not check:
            dump_json(en_p, en)
            dump_json(zh_p, zh)

    # 3. verify no tr_() key is still missing a resource entry
    missing_after = []
    for app in sorted(os.listdir(L1APPS)):
        app_dir = os.path.join(L1APPS, app)
        en_p = os.path.join(app_dir, "i18n", "en.json")
        if not os.path.isfile(en_p):
            continue
        try:
            en = load_json(en_p)
        except Exception:
            continue
        keys = set(en)
        for fn in os.listdir(app_dir):
            if not fn.endswith(".c"):
                continue
            with open(os.path.join(app_dir, fn), encoding="utf-8",
                      errors="replace") as f:
                src = f.read()
            for m in re.finditer(r'tr_\("((?:[^"\\]|\\.)*)"\)', src):
                if m.group(1) not in keys:
                    missing_after.append((app, m.group(1)[:50]))

    print(f"fix_i18n_missing_keys: {total_keys} keys installed, "
          f"{total_sites} call sites rewritten")
    for p in problems:
        print("  PROBLEM:", p)
    if missing_after:
        print(f"  REMAINING missing tr_ keys: {len(missing_after)}")
        for a, k in missing_after[:10]:
            print(f"    {a}: tr_(\"{k}\")")
        return 1
    print("  verify: every tr_() key now has an en.json entry")
    return 0


if __name__ == "__main__":
    sys.exit(main())
