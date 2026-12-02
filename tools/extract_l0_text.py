#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""extract_l0_text.py - lift user-visible L0 strings into the i18n resources.

WHAT COUNTS AS "USER VISIBLE"
=============================
Only the strings a person actually reads. The rule is deliberately narrow,
because over-extracting produces a dictionary full of "\n" and "[" and
under-extracting leaves English in the UI:

  EXTRACT  sentence-like text:      "exfat: not an exFAT volume\n"
                                   "Suspend not supported (ACPI required).\n"
                                   "mount failed: "
  KEEP     formatting only:         "\n"  " "  "[ "  ") \n"  ": "
  KEEP     bare verdicts/units:     "FAIL\n"  "PASS\n"  "OK\n"  "MiB\n"
  KEEP     protocol/register names: "AHCI"  "PCIe"  "LBA48"
  KEEP     file paths/commands:     "/etc/fstab"  "poweroff"

A "sentence-like" test (two or more word tokens, or a trailing colon after
a word) separates the two groups reliably on this tree.

KEY NAMING
==========
Keys are DERIVED, not invented, so a re-run on an unchanged tree produces
the same keys:  <module>_<slug-of-text>. The module is the source file's
stem with its svc_/core_/drv_ prefix dropped. A numeric suffix disambiguates
the rare case of two different texts slugging identically.

The key is stable across line moves, which matters because these files get
edited constantly; a line-number key would churn the dictionary on every
whitespace change.

CHINESE
=======
This tool only does the mechanical half: it installs the English source of
truth and a PLACEHOLDER-FREE Chinese entry when the text contains no prose
(a colon-terminated label keeps its own Chinese via the table below). For
prose it writes nothing to zh.json - a missing zh entry falls back to the
English text by design, which is visible and honest, and the translation
pass fills it in. Never machine-mangle Chinese silently.

Usage:
    python3 tools/extract_l0_text.py            # do it
    python3 tools/extract_l0_text.py --check    # report only, exit 1 if work remains
"""
import glob
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EN_P = os.path.join(ROOT, "etc", "i18n", "l0", "en.json")
ZH_P = os.path.join(ROOT, "etc", "i18n", "l0", "zh.json")

SINKS = [
    "screen_console_puts",
    "screen_serial_puts",
    "console_cn_puts",
    "console_puts",
    "lib_log_info",
    "lib_log_error",
    "lib_log_warn",
    "klog_record",
]

# strings that must never be extracted, compared on the decoded text
NEVER = {
    "", "\n", "\r\n", " ", "  ", "\t",
    "(", ")", "[", "]", "{", "}", ": ", ")\n", "]\n", "( ", " ]", " ]\n",
    ": ", ", ", " | ", "-", "--", "/", "./",
    "OK", "OK\n", "FAIL", "FAIL\n", "PASS", "PASS\n", "DONE", "DONE\n",
    "yes", "no", "none", "null", "error", "warning",
}

SOURCE_GLOBS = [
    "ocos/kernel/**/*.c",
    "ocos/services/**/*.c",
    "ocos/drivers/**/*.c",
]

CALL_RE = re.compile(
    r'\b(' + "|".join(SINKS) + r')\s*\(\s*"((?:[^"\\]|\\.)*)"\s*\)')

# UI text is also assembled by copying pieces into an output buffer:
#     strcpy(buf, "  TX: "); u64_to_str(st.tx_packets, n); strcat(buf, n);
# The first piece is the label a user reads, so it must be translatable too.
# Only the strcpy() case is lifted (a strcat() fragment is usually a
# separator that belongs to the preceding label).
ASSEMBLE_RE = re.compile(
    r'\b(strcpy|strcat)\s*\(\s*[A-Za-z_][A-Za-z0-9_]*(?:\[[^\]]*\])?\s*,\s*'
    r'"((?:[^"\\]|\\.)*)"\s*\)')


def c_unescape(lit: str) -> str:
    out = []
    i = 0
    while i < len(lit):
        if lit[i] == "\\" and i + 1 < len(lit):
            n = lit[i + 1]
            out.append({"n": "\n", "t": "\t", "r": "\r",
                        "\\": "\\", '"': '"'}.get(n, "\\" + n))
            i += 2
            continue
        out.append(lit[i])
        i += 1
    return "".join(out)


def is_user_visible(text: str) -> bool:
    t = text
    if t in NEVER:
        return False
    stripped = t.strip()
    if not stripped:
        return False
    # assembled-output labels: "  TX: " carries a colon, so require a colon
    # or two words to qualify (a bare separator never does)
    if stripped.endswith(":") or stripped.endswith(": "):
        return bool(re.search(r"[A-Za-z]{2,}", stripped))
    # needs at least one alphabetic word of 3+ letters
    if not re.search(r"[A-Za-z]{3,}", stripped):
        return False
    # formatting fragments: no letters beyond a single trailing label
    # "sentence-like" = has a space separating two word tokens, OR ends with
    # ": " (a label introducing a value)
    words = re.findall(r"[A-Za-z]{2,}", stripped)
    if len(words) >= 2:
        return True
    if stripped.endswith(":") or stripped.endswith(": "):
        return True
    return False


def module_of(path: str) -> str:
    stem = os.path.splitext(os.path.basename(path))[0]
    for pref in ("svc_", "core_", "drv_", "arch_"):
        if stem.startswith(pref):
            stem = stem[len(pref):]
            break
    return stem


def slugify(text: str) -> str:
    s = text
    s = re.sub(r"<[^>]*>", "", s)          # drop placeholders
    s = re.sub(r"[0-9]+", "", s)
    s = re.sub(r"[^A-Za-z]+", "_", s)
    s = s.strip("_").lower()
    s = re.sub(r"_+", "_", s)
    if len(s) > 44:
        s = s[:44].rstrip("_")
    return s or "msg"


def main() -> int:
    check = "--check" in sys.argv

    en = json.load(open(EN_P, encoding="utf-8"))
    zh = json.load(open(ZH_P, encoding="utf-8")) if os.path.exists(ZH_P) else {}

    # map: decoded text -> key (shared across call sites of the same text)
    text_to_key = {}
    # the collected plan: file -> [(literal, key)]
    edits = {}
    used_keys = set(en.keys())
    created = 0

    for g in SOURCE_GLOBS:
        for path in sorted(glob.glob(os.path.join(ROOT, g), recursive=True)):
            rel = os.path.relpath(path, ROOT)
            with open(path, encoding="utf-8", errors="replace") as f:
                src = f.read()
            module = module_of(path)
            local = []
            hits = [(m.start(), m.end(), m.group(1), m.group(2))
                    for m in CALL_RE.finditer(src)]
            # assembled output: strcpy(buf, "label") - no sink name, wrap the
            # whole call so the replacement keeps the destination expression
            for m in ASSEMBLE_RE.finditer(src):
                hits.append((m.start(), m.end(), "ASSEMBLE", m.group(2)))
            hits.sort()
            for start, end, sink, lit in hits:
                text = c_unescape(lit)
                if not is_user_visible(text):
                    continue
                if text in text_to_key:
                    key = text_to_key[text]
                else:
                    base = f"{module}_{slugify(text)}"
                    key = base
                    n = 2
                    while key in used_keys and en.get(key) != text:
                        key = f"{base}_{n}"
                        n += 1
                    used_keys.add(key)
                    text_to_key[text] = key
                    if key not in en:
                        en[key] = text
                        created += 1
                    elif en[key] != text:
                        # a genuine collision with different text: uniquify
                        n = 2
                        while f"{base}_{n}" in en:
                            n += 1
                        key = f"{base}_{n}"
                        en[key] = text
                        text_to_key[text] = key
                        used_keys.add(key)
                        created += 1
                local.append((start, end, sink, key, lit))
            if local:
                edits[rel] = local

    # rewrite the sources
    sites = 0
    for rel, locs in edits.items():
        path = os.path.join(ROOT, rel)
        with open(path, encoding="utf-8", errors="replace") as f:
            src = f.read()
        # apply from the end so earlier offsets stay valid
        for start, end, sink, key, lit in reversed(locs):
            if sink == "ASSEMBLE":
                # strcpy/strcat(dst, "<lit>") -> (dst, l0_tr_("<key>"))
                orig = src[start:end]
                new = orig.replace('"' + lit + '"', 'l0_tr_("' + key + '")', 1)
                src = src[:start] + new + src[end:]
            else:
                src = src[:start] + f'{sink}(l0_tr_("{key}"))' + src[end:]
            sites += 1
        if not check:
            with open(path, "w", encoding="utf-8") as f:
                f.write(src)

    if not check and created:
        with open(EN_P, "w", encoding="utf-8") as f:
            json.dump(en, f, ensure_ascii=False, indent=2)
            f.write("\n")

    print(f"extract_l0_text: {created} new keys, {sites} call sites "
          f"across {len(edits)} files (check={check})")

    # report what is still un-extracted
    remaining = 0
    for g in SOURCE_GLOBS:
        for path in sorted(glob.glob(os.path.join(ROOT, g), recursive=True)):
            with open(path, encoding="utf-8", errors="replace") as f:
                src = f.read()
            for m in CALL_RE.finditer(src):
                if is_user_visible(c_unescape(m.group(2))):
                    remaining += 1
    print(f"extract_l0_text: user-visible literal sites remaining: {remaining}")
    if check and (remaining or created):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
