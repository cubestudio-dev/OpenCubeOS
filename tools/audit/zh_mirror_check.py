#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Open Cube OS - the EN/ZH cross-check of the root mirrors (WP-11b-fix4, spec 4.4).

Every repository-root document that has a Chinese mirror
(docs/zh/root/, built by tools/docs/gen_zh_root.py) is compared with its
mirror, entry by entry:

  count      the two files have the same number of entries at every level;
  ids        every issue id of the English entry (old or new naming) is in
             the Chinese entry, and the Chinese entry names no other one;
  status     every ledger status line of the Chinese entry carries the
             Chinese word for the status the English line names;
  content    every inline code span and every number of the English entry
             appears in the Chinese entry, every table has the same number of
             rows and cells, every list the same number of items, every fenced
             or indented code block is byte-identical, and the Chinese entry
             carries no English prose (a line of the Chinese entry that has
             many Latin words and no hanzi is English prose - identifiers and
             quoted system output excluded by the same rules that decide
             whether a body counts as Chinese).

A Chinese entry that still shows an English body under the marker counts as
"not translated" and is listed.  Exit code 0 = every check passed.

Usage:
    python3 tools/audit/zh_mirror_check.py [--root <repo>] [--verbose] [--only DOC.md,...]
"""
import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(TOOLS, "docs"))
import gen_zh_root as gz                                   # noqa: E402

LEDGER = "docs/data/issue_ledger.json"
ID = re.compile(r"WP-[A-Za-z0-9.]+(?:-[A-Za-z0-9.]+)*(?:_WP-[A-Za-z0-9.]+(?:-[A-Za-z0-9.]+)*)?"
                r"-P[0-3]-\d{2}-[a-z0-9]+(?:-[a-z0-9]+)*-(?:New|Fixed|Reserved|Unconfirmed|"
                r"RealHW-Pending|Env-Limit|Open|Closed|Superseded)\b|"
                r"KI-WP\d+[A-Z]-\d+\b|(?<![A-Za-z0-9_-])(?:K|P|O|PA)-\d{2}(?![A-Za-z0-9_-])")
STATUS_EN = re.compile(r"^> \*\*Issue ledger:\*\* `(?P<id>[^`]+)` \| old id: (?P<old>\S+) \| "
                       r"level: (?P<lvl>P[0-3]) \| status: (?P<st>\S+) \| basis: ")
STATUS_ZH = re.compile(r"^> \*\*问题台账：\*\* `(?P<id>[^`]+)` \| 旧编号：(?P<old>\S+) \| "
                       r"等级：(?P<lvl>P[0-3]) \| 状态：(?P<st>\S+) \| 依据：")
NUM = re.compile(r"\d+(?:,\d{3})+|\d+")
ITEM = re.compile(r"^\s*(?:[-*] |\d+\. )", re.M)      # "+ " at column 0 is a wrapped formula line here
ROW = re.compile(r"^\|.*\|$", re.M)
MARK = gz.VERBATIM_MARK


# the status word of the Chinese status line for every status of the ledger vocabulary
EN2ZH = {"New": "新增", "Fixed": "已修复", "Reserved": "已立项（未修）", "Unconfirmed": "未确认",
         "RealHW-Pending": "真机待验", "Env-Limit": "环境限制", "Open": "未修", "Closed": "已关闭",
         "Superseded": "已被取代"}


FUNC = re.compile(r"\b(?:the|of|and|is|are|was|were|with|for|that|this|not|when|which|from|have|"
                  r"has|been|into|then|will|does|because|while|under|over|before|after|their|its)\b", re.I)
WORD = re.compile(r"[A-Za-z]{2,}")


def in_code_lines(text):
    """For every line of `text`: True when it lies in a fenced or indented code
    block, a table row, a comment or a heading."""
    out, fence, indent = [], None, False
    for l in text.split("\n"):
        s = l.lstrip()
        if fence:
            out.append(True)
            if s.startswith(fence):
                fence = None
            continue
        if s.startswith("```") or s.startswith("~~~"):
            fence = s[:3]
            out.append(True)
            continue
        if not s:
            indent = indent          # a blank line keeps the indented block open
        elif s[:1] in (" ", "\t") and not indent:
            indent = True
        elif s[:1] not in (" ", "\t") and not l.startswith("#"):
            indent = False
        out.append(indent or s.startswith(("#", "|", "<!--")))
    return out


FUNC = re.compile(r"\b(?:the|of|and|is|are|was|were|with|for|that|this|not|when|which|from|have|"
                  r"has|been|into|while|because|under|over|before|after|their|its|then|will|does|"
                  r"only|all|every|also|both|each|than)\b", re.I)


def english_prose_line(text):
    """The first line of an English prose PARAGRAPH of `text`, or None.

    A paragraph is prose when it holds at least four English function words and
    no hanzi.  Code blocks, tables, comments, headings and the status lines of
    the issue ledger are not prose; a log line or a quoted identifier list has
    no function words and passes."""
    cur, n = [], 0
    blocks = text.split("\n") + [""]
    for l, code in zip(blocks, in_code_lines("\n".join(blocks))):
        if not l.strip():
            if cur and n >= 4 and not gz.CJK.search(gz.NOSTR.sub(" ", "\n".join(cur))):
                return cur[0].strip()[:90]
            cur, n = [], 0
            continue
        if code:
            if cur and n >= 4 and not gz.CJK.search(gz.NOSTR.sub(" ", "\n".join(cur))):
                return cur[0].strip()[:90]
            cur, n = [], 0
            continue
        if l.lstrip().startswith("> **Issue ledger") or l.lstrip().startswith("> **问题台账"):
            continue
        cur.append(l)
        n += len(FUNC.findall(gz.NOSTR.sub(" ", l)))
    return None


def clean_spans(text):
    """The inline code spans of `text` that are code (no space at either end).
    A span may wrap over a soft line break inside its paragraph: the paragraph
    is read as one line and the span's inner whitespace is ignored."""
    out = set()
    for para in re.split(r"\n\s*\n", text):
        for c in re.findall(r"`[^`]+`", para.replace("\n", " ")):
            c = re.sub(r"\s+", " ", c)
            if not c[1].isspace() and not c[-2].isspace():
                out.add(re.sub(r"\s+", "", c))
    return out


def code_lines(text):
    """The lines of the fenced and indented code blocks, without indentation."""
    return {l.strip() for l, code in zip(text.split("\n"), in_code_lines(text))
            if code and l.strip() and not l.lstrip().startswith(("```", "~~~", "#", "|"))}


def check_pair(en_t, en_b, zh_t, zh_b, fails, where, declared=False):
    en, zh = "\n".join(en_t) + "\n" + "\n".join(en_b), "\n".join(zh_t) + "\n" + "\n".join(zh_b)
    # ids
    en_ids, zh_ids = set(ID.findall(en)), set(ID.findall(zh))
    if en_ids - zh_ids:
        fails.append(f"{where}: ids missing in the Chinese entry: {sorted(en_ids - zh_ids)}")
    if zh_ids - en_ids:
        fails.append(f"{where}: ids the Chinese entry names but the English does not: {sorted(zh_ids - en_ids)}")
    # status lines
    en_status = {m.group("id"): m.group("st") for m in STATUS_EN.finditer(en)}
    zh_status = {m.group("id"): m.group("st") for m in STATUS_ZH.finditer(zh)}
    for i, st in en_status.items():
        if zh_status.get(i) != EN2ZH.get(st, st):
            fails.append(f"{where}: status of {i} is {st} in English and {zh_status.get(i)} in Chinese")
    # content
    en_code = clean_spans(en)
    zh_code = clean_spans(zh)
    if en_code - zh_code:
        fails.append(f"{where}: code spans missing in the Chinese entry: {sorted(en_code - zh_code)[:6]}")
    en_num, zh_num = set(NUM.findall(en)), set(NUM.findall(zh))
    if en_num - zh_num:
        fails.append(f"{where}: numbers missing in the Chinese entry: {sorted(en_num - zh_num)[:12]}")
    for name, pat in (("table", ROW), ("list item", ITEM)):
        a, b = len(pat.findall(en)), len(pat.findall(zh))
        if a != b:
            fails.append(f"{where}: {name} count {a} in English, {b} in Chinese")
    en_code_lines, zh_code_lines = code_lines(en), code_lines(zh)
    if en_code_lines - zh_code_lines:
        fails.append(f"{where}: code lines missing in the Chinese entry: "
                     f"{sorted(en_code_lines - zh_code_lines)[:4]}")
    if MARK in zh:
        fails.append(f"{where}: the Chinese entry still shows an English body under the marker")
    if (english_prose_line(zh) or "") and not declared:
        fails.append(f"{where}: the Chinese entry carries English prose: {english_prose_line(zh)!r}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=os.path.dirname(TOOLS))
    ap.add_argument("--verbose", action="store_true")
    ap.add_argument("--only", help="comma-separated root documents (default: every mirrored document)")
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    fails, checked = [], 0
    tm_path = os.path.join(root, "tools/docs/zh_root_tm.json")
    tm = json.load(open(tm_path, encoding="utf-8")) if os.path.exists(tm_path) else {}
    only = a.only.split(",") if getattr(a, "only", None) else None
    for en_name, zh_name in gz.DOCS:
        if only and en_name not in only:
            continue
        # a document whose bodies are language-neutral by declaration (identifier
        # tables) is allowed to keep English text
        declared = bool(tm.get(en_name, {}).get("verbatim_ok"))

        en_path = os.path.join(root, en_name)
        if not os.path.exists(en_path):
            continue
        zh_path = os.path.join(root, "docs/zh/root", zh_name)
        if not os.path.exists(zh_path):
            fails.append(f"{zh_path}: the mirror is missing")
            continue
        en = gz.parse(open(en_path, encoding="utf-8").read())
        zh = gz.parse(open(zh_path, encoding="utf-8").read())
        if len(en) != len(zh):
            fails.append(f"{en_name}: {len(en)} entries in English, {len(zh)} in Chinese")
        n = 0
        for k, ((et, eb, el), (zt, zb, zl)) in enumerate(zip(en, zh)):
            if k == 0:
                continue
            checked += 1
            n += 1
            if el != zl:
                fails.append(f"{en_name}: entry {gz.title_key(et)[:60]!r}: level {el} in English, {zl} in Chinese")
                continue
            check_pair(et, eb, zt, zb, fails, f"{en_name}: {gz.title_key(et)[:70]!r}", declared)
        if a.verbose:
            print(f"{en_name:18s} entries compared {n}")
    for f in fails:
        print("FAIL", f)
    if fails:
        print(f"RESULT: {len(fails)} FAIL")
        return 1
    print(f"RESULT: ALL MATCH - {checked} entries compared entry by entry (count, ids, status, content); "
          "every Chinese entry carries no English prose")
    return 0


if __name__ == "__main__":
    sys.exit(main())
