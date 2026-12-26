#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Open Cube OS - the issue ledger and the old-id to new-id map (WP-11b-fix4).

The naming rule is the chapter "Issue naming" of docs/dev/naming-nak.md:

    same package:      WP-<owner>-P<0..3>-<nn>-<slug>-<status>
    found elsewhere:   WP-<owner>_WP-<finder>-P<0..3>-<nn>-<slug>-<status>

``docs/data/issue_ledger.json`` is the one data source: one row per issue
with its new id, its old id (``-`` when it never had one), owner, finding
package, level, number, slug, real-time status and the basis of the status.
The ledger never drops an old id: every issue ever recorded under
KI-WP*/K-nn/P-nn/O-nn/PA-nn keeps it in ``old_id``.

Commands (read-only unless stated)::

    python3 tools/audit/issue_ledger.py check
        validates the data and the ledger page KNOWN_ISSUES.md: id grammar,
        owner/finding/level/number/status consistent with the id, statuses in
        the vocabulary, ids and numbers unique, every heading and ledger table
        row of the page named by its new id, every status line equal to the
        data, the ledger section and its Chinese table up to date.
    python3 tools/audit/issue_ledger.py resolve <old-id | new-id | part>
        the interface "old id -> new id" and the reverse; prints every row
        whose ids contain the argument.  Exit 1 when nothing matches.
    python3 tools/audit/issue_ledger.py table [--lang en|zh]
        the ledger table in Markdown.
    python3 tools/audit/issue_ledger.py sync            (writes)
        renames the headings of KNOWN_ISSUES.md to the new ids, refreshes
        the status line under each heading and the new-id cell of each
        ledger table row, writes the ledger section, re-keys the Chinese
        titles in tools/docs/zh_root_tm.json and writes the Chinese table
        there.  Run after the data file changed, then rebuild the mirrors.

``--root`` names the repository root.  Standard library only.
"""
import argparse
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LEDGER = "docs/data/issue_ledger.json"
PAGE = "KNOWN_ISSUES.md"
TM = "tools/docs/zh_root_tm.json"
STATUSES = ["New", "Fixed", "Reserved", "Unconfirmed", "RealHW-Pending", "Env-Limit", "Open", "Closed",
            "Superseded"]
ZH_STATUS = {"New": "新增", "Fixed": "已修复", "Reserved": "已立项（未修）", "Unconfirmed": "未确认",
             "RealHW-Pending": "真机待验", "Env-Limit": "环境限制", "Open": "未修", "Closed": "已关闭",
             "Superseded": "已被取代"}
PKG = r"[A-Za-z0-9.]+(?:-[A-Za-z0-9.]+)*"
ST = "|".join(STATUSES)
ID = re.compile(rf"^WP-(?P<owner>{PKG})(?:_WP-(?P<found>{PKG}))?-P(?P<lvl>[0-3])-(?P<num>\d{{2}})-"
                rf"(?P<slug>[a-z0-9]+(?:-[a-z0-9]+)*)-(?P<st>{ST})$")
HEAD = re.compile(r"^(#{1,3}) ")       # the page title counts as the enclosing entry of the sections
OLD_IDS = r"KI-WP\d+[A-Z]-\d+|K-\d+|P-\d+|O-\d+|PA-\d+"
OLD_HEAD = re.compile(rf"^(#{{2,3}}) (?P<old>{OLD_IDS})\b")
NEW_HEAD = re.compile(rf"^(#{{2,3}}) (WP-{PKG}(?:_WP-{PKG})?-P[0-3]-\d{{2}}-[a-z0-9]+(?:-[a-z0-9]+)*-(?:{ST}))\b")
OLD_ROW = re.compile(rf"^\| (?P<old>{OLD_IDS}) \|")
OLD_PA = re.compile(r"\*\*(?P<old>PA-\d+) \((?:fixed|fixed, recorded)\)\*\*:")
STATUS_LINE = re.compile(r"^> \*\*(?:Issue ledger|问题台账)[:：]\*\* ")
LEDGER_KEY = "Issue ledger - every issue under the new naming"
LEDGER_HEAD_EN = "## " + LEDGER_KEY
LEDGER_HEAD_ZH = "## 问题台账 - 新命名下的全部问题"


def load(root):
    return json.load(open(os.path.join(root, LEDGER), encoding="utf-8"))


def compose(r):
    base = f"-P{r['level'][1]}-{r['number']}-{r['slug']}-{r['status']}"
    return f"{r['owner']}{base}" if r["owner"] == r["found"] else f"{r['owner']}_{r['found']}{base}"


def validate(rows):
    errs, seen_new, seen_old, seen_num = [], set(), set(), set()
    for r in rows:
        nid = r["new_id"]
        m = ID.match(nid)
        if not m:
            errs.append(f"id grammar: {nid}")
            continue
        if r["status"] not in STATUSES:
            errs.append(f"status vocabulary: {nid}")
        if nid != compose(r):
            errs.append(f"fields disagree with the id: {nid} vs {compose(r)}")
        if nid in seen_new:
            errs.append(f"duplicate new id: {nid}")
        seen_new.add(nid)
        if r["old_id"] != "-" and r["old_id"] in seen_old:
            errs.append(f"duplicate old id: {r['old_id']}")
        seen_old.add(r["old_id"])
        key = (r["owner"], r["found"], r["number"])
        if key in seen_num:
            errs.append(f"number used twice for one package pair: {nid}")
        seen_num.add(key)
    return errs


def title_key(head_lines):
    return re.sub(r"\s+", " ", " ".join(HEAD.sub("", h).strip() for h in head_lines)).strip()


def status_line(r, zh=False):
    """The status line under an entry heading - the English page or the Chinese mirror."""
    if not zh:
        return (f"> **Issue ledger:** `{r['new_id']}` | old id: {old_id(r)} | level: {r['level']} | "
                f"status: {r['status']} | basis: {r['note']}")
    return (f"> **问题台账：** `{r['new_id']}` | 旧编号：{old_id(r, True)} | 等级：{r['level']} | "
            f"状态：{ZH_STATUS[r['status']]} | 依据：{r.get('note_zh') or r['note']}")


def old_id(r, zh=False):
    """The old id as the page prints it: ``none`` / 无 for an issue that never had one."""
    if r['old_id'] != '-':
        return r['old_id']
    return '无' if zh else 'none'


def zh_prefix(r):
    """The Chinese mirror body of an entry starts with the Chinese status line."""
    return f"> **问题台账：** `{r['new_id']}`"


def with_status_line(body, line, prefix):
    """`body` (a translation-memory zh_body) with `line` as its first line; a
    status line that is already there (by `prefix`) is replaced."""
    if body.startswith(prefix):
        return line + body[body.index("\n"):] if "\n" in body else line
    return line + "\n\n" + body if body else line


def table(rows, lang):
    zh = lang == "zh"
    if zh:
        out = ["| 新编号 | 旧编号 | 等级 | 状态 | 所属 / 发现工作包 | 依据 |", "|---|---|---|---|---|---|"]
        stat = lambda s: ZH_STATUS[s]   # noqa: E731
    else:
        out = ["| New id | Old id | Level | Status | Owner / finding package | Basis of the status |",
               "|---|---|---|---|---|---|"]
        stat = lambda s: s   # noqa: E731
    for r in sorted(rows, key=lambda k: (k["owner"], k["found"], k["number"])):
        out.append(f"| `{r['new_id']}` | {old_id(r, zh)} | {r['level']} | {stat(r['status'])} | "
                   f"{r['owner']} / {r['found']} | {r['note']} |")
    intro = (("问题命名规范见 `docs/dev/naming-nak.md` 的“问题命名”一章。数据源是 `docs/data/issue_ledger.json`，"
              "`tools/audit/issue_ledger.py check` 校验，`resolve` 后跟旧编号、新编号或其一部分即可查询。"
              "状态是实时状态：取条目自身及其后被引用处的最新陈述，依据列写明出处；没有后续陈述的沿用条目最后写下的状态。"
              "状态随事实变化，全名随之变化，不含状态的前缀不变。")
             if zh else
             ("The naming rule is the chapter \"Issue naming\" of `docs/dev/naming-nak.md`. The data source is "
              "`docs/data/issue_ledger.json`; `tools/audit/issue_ledger.py check` validates it and "
              "`resolve` with an old id, a new id or a part of one queries it. The status is the real-time status: the latest statement of "
              "the entry and of every later record that names it (the basis column names the source); an entry "
              "without a later statement keeps the status it last recorded. The status changes with the facts and "
              "so does the full name; the prefix before the status stays the same."))
    return intro + "\n\n" + "\n".join(out)


def put_section(text, head, body):
    """Replace the section under `head`; insert it before the first '## '."""
    lines = text.split("\n")
    if head in lines:
        i = lines.index(head)
    else:
        i = next(k for k, l in enumerate(lines) if l.startswith("## "))
        lines[i:i] = [head]
    j = i + 1
    while j < len(lines) and not lines[j].startswith("## "):
        j += 1
    return "\n".join(lines[:i + 1] + ["", body, ""] + lines[j:])


BLOCK = re.compile(r"^\s*(?:[-*+] |\d+\. |\||>|#|```|~~~|    )")


def renumber(line, by_old, skip):
    """Old ids inside the title text (after the first ``skip`` characters) name
    other issues: they are written with their new ids."""
    ids = sorted(by_old, key=len, reverse=True)
    pat = re.compile("|".join(rf"(?<![A-Za-z0-9_-]){re.escape(o)}(?![A-Za-z0-9_-])" for o in ids))
    return line[:skip] + pat.sub(lambda m: f"`{by_old[m.group(0)]['new_id']}`", line[skip:])


def cont_flags(lines):
    """True for a heading line that directly follows a heading line of the same
    level: a title wrapped over several heading lines (the parse of
    tools/docs/gen_zh_root.py).  A line inside a fence is never a heading."""
    flags, prev, fence = [False] * len(lines), None, None
    for i, l in enumerate(lines):
        s = l.lstrip()
        if fence:
            if s.startswith(fence):
                fence = None
            prev = None
        elif s.startswith("```") or s.startswith("~~~"):
            fence, prev = s[:3], None
        else:
            m = HEAD.match(l)
            if m:
                lvl = len(m.group(1))
                flags[i] = prev is not None and prev == lvl
                prev = lvl
            else:
                prev = None
    return flags


def put_status(out, lines, i, line):
    """After the heading lines that end at `i`: a title wrapped onto plain text
    lines (one paragraph with the heading), then the status line - replaced
    when one is there, inserted otherwise.  Returns the next unread index."""
    while i < len(lines) and lines[i].strip() and not BLOCK.match(lines[i]):
        out.append(lines[i])
        i += 1
    while i < len(lines) and lines[i].strip() == "":
        out.append(lines[i])
        i += 1
    if i < len(lines) and STATUS_LINE.match(lines[i]):
        out.append(line)
        return i + 1
    out.extend([line, ""])
    return i


def heading_end(lines, flags, i):
    """Index just past the heading lines that start at `i` (a title wrapped over
    several heading lines of the same level counts as one)."""
    j = i + 1
    while j < len(lines) and flags[j]:
        j += 1
    return j


CJK = re.compile(r"[\u3400-\u4dbf\u4e00-\u9fff]")
LATIN = re.compile(r"[A-Za-z]{2,}")
NOSTR = re.compile(r"`[^`\n]*`|<!--.*?-->|https?://\S+")


def source_is_zh(body):
    """True when the English page's body is written in Chinese already."""
    plain = NOSTR.sub(" ", body)
    han = len(CJK.findall(plain))
    latin = len(LATIN.findall(plain))
    return han > 0 and han >= 0.3 * (han + latin)


def body_of(lines, flags, j):
    """The body of an entry whose heading lines end at `j`, up to the next heading."""
    out = []
    while j < len(lines) and not (HEAD.match(lines[j]) and not flags[j]):
        out.append(lines[j])
        j += 1
    return "\n".join(out).strip("\n")


def sync(root):
    rows = load(root)
    errs = validate(rows)
    if errs:
        print("\n".join(errs))
        return 1
    by_old = {r["old_id"]: r for r in rows if r["old_id"] != "-"}
    by_new = {r["new_id"]: r for r in rows}
    text = open(os.path.join(root, PAGE), encoding="utf-8").read()
    lines = text.split("\n")
    flags = cont_flags(lines)
    tm_path = os.path.join(root, TM)
    tm = json.load(open(tm_path, encoding="utf-8"))
    entries = tm.setdefault("KNOWN_ISSUES.md", {}).setdefault("entries", {})
    n_head = n_line = n_row = n_pa = n_zh = 0
    out, i = [], 0
    while i < len(lines):
        l = lines[i]
        m = None if flags[i] else OLD_HEAD.match(l)
        r = by_old.get(m.group("old")) if m else None
        if r is not None:
            lvl, old = m.group(1), m.group("old")
            j = heading_end(lines, flags, i)
            head = [renumber(l, by_old, m.end() if k == i else 0) for k, l in enumerate(lines[i:j], i)]
            new_first = f"{lvl} {r['new_id']}" + head[0][len(lvl) + 1 + len(old):]
            n_head += new_first != l
            # the translation-memory entry of the heading as it was, or of the
            # renamed heading when an earlier sync already moved it
            e = entries.pop(title_key(lines[i:j]), None)
            key = title_key([new_first] + head[1:])
            e = e if e is not None else entries.get(key)
            e = e if e is not None else {}
            zt = e.get("zh_title") or ""
            if zt.startswith(old):
                zt = r["new_id"] + zt[len(old):]
            # other issues the Chinese title names carry their new ids too
            e["zh_title"] = renumber(zt, by_old, 0)
            out.append(new_first)
            out.extend(head[1:])
        else:
            j = i + 1
            m = None if flags[i] else NEW_HEAD.match(l)
            if m and m.group(2) in by_new:
                # an entry already named by its new id (an earlier sync, or
                # written that way): its status line follows the data
                r = by_new[m.group(2)]
                j = heading_end(lines, flags, i)
                key = title_key(lines[i:j])
                e = entries.setdefault(key, {})
                # other issues the Chinese title names carry their new ids too
                if e.get("zh_title"):
                    e["zh_title"] = renumber(e["zh_title"], by_old, 0)
                out.extend(lines[i:j])
            else:
                r = None
        if r is None:
            if not flags[i]:
                m = OLD_ROW.match(l)
                if m and m.group("old") in by_old:
                    # "| P-01 | class | issue | fixed by |" -> one more cell with the new id
                    cell = f"| {m.group('old')} |"
                    rest = l[m.end():]
                    if rest.startswith(" `"):
                        rest = rest.split(" |", 1)[1] if " |" in rest else rest
                    l = f"{cell} `{by_old[m.group('old')]['new_id']}` |{rest}"
                    n_row += 1
                m = OLD_PA.search(l)
                if m and m.group("old") in by_old:
                    l = (l[:m.start()] + f"**`{by_old[m.group('old')]['new_id']}`** (old id {m.group('old')}):"
                         + l[m.end():])
                    n_pa += 1
            out.append(l)
            i += 1
            continue
        if e.get("zh_body"):
            # a translated body starts with the Chinese status line
            e["zh_body"] = with_status_line(e["zh_body"], status_line(r, True), zh_prefix(r))
            n_zh += 1
        # the Chinese status line stands in the memory for every issue entry
        e["zh_status"] = status_line(r, True)
        entries[key] = e
        i = put_status(out, lines, j, status_line(r))
        n_line += 1
    # a translation-memory entry whose key still starts with an old id names
    # a heading that no longer exists (the heading was reworded later)
    stale = [k for k in entries if re.match(rf"^(?:{OLD_IDS})\b", k)]
    for k in stale:
        del entries[k]
    text = put_section("\n".join(out), LEDGER_HEAD_EN, table(rows, "en"))
    entries[LEDGER_KEY] = {"zh_title": LEDGER_HEAD_ZH, "zh_body": table(rows, "zh")}
    open(os.path.join(root, PAGE), "w", encoding="utf-8").write(text)
    json.dump(tm, open(tm_path, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
    open(tm_path, "a", encoding="utf-8").write("\n")
    print(f"sync: {len(rows)} rows; headings renamed {n_head}; status lines {n_line}; table rows {n_row}; "
          f"audit bullets {n_pa}; translated bodies with the Chinese status line {n_zh}; "
          f"stale translation-memory entries dropped {len(stale)}")
    return 0


def check(root):
    rows = load(root)
    errs = validate(rows)
    text = open(os.path.join(root, PAGE), encoding="utf-8").read()
    lines = text.split("\n")
    flags = cont_flags(lines)
    by_old = {r["old_id"]: r for r in rows if r["old_id"] != "-"}
    by_new = {r["new_id"]: r for r in rows}
    cur = None
    for no, l in enumerate(lines, 1):
        if flags[no - 1]:
            continue
        m = OLD_HEAD.match(l)
        if m:
            errs.append(f"{PAGE}:{no}: heading still named by the old id {m.group('old')}")
        m = NEW_HEAD.match(l)
        if m:
            cur = m.group(2)
            if cur not in by_new:
                errs.append(f"{PAGE}:{no}: heading names an id that is not in the data: {cur}")
        elif HEAD.match(l):
            cur = None
        if STATUS_LINE.match(l):
            if cur is None or cur not in by_new:
                errs.append(f"{PAGE}:{no}: a status line without a heading entry")
            elif l != status_line(by_new[cur]):
                errs.append(f"{PAGE}:{no}: the status line under {cur} differs from the data")
        m = OLD_ROW.match(l)
        if m:
            r = by_old.get(m.group("old"))
            if r is None:
                errs.append(f"{PAGE}:{no}: table row {m.group('old')} is not in the data")
            elif r["new_id"] not in l:
                errs.append(f"{PAGE}:{no}: table row {m.group('old')} carries no new id")
    if LEDGER_HEAD_EN not in lines:
        errs.append(f"{PAGE}: the ledger section is missing")
    elif put_section(text, LEDGER_HEAD_EN, table(rows, "en")) != text:
        errs.append(f"{PAGE}: the ledger section differs from the data (run sync)")
    tm = json.load(open(os.path.join(root, TM), encoding="utf-8"))["KNOWN_ISSUES.md"]["entries"]
    if tm.get(LEDGER_KEY, {}).get("zh_body") != table(rows, "zh"):
        errs.append("translation memory: the Chinese ledger table is stale (run sync)")
    # every entry of the page has a Chinese title and body in the translation memory,
    # and every issue entry its Chinese status line; a body that the English page
    # already writes in Chinese needs no translation
    zh_titleless = 0
    untranslated = []
    stack = []                       # (level, key) of the entries that enclose the current one
    for i, l in enumerate(lines):
        if HEAD.match(l) and not flags[i]:
            j = heading_end(lines, flags, i)
            k = title_key(lines[i:j])
            lvl = len(HEAD.match(l).group(1))
            while stack and stack[-1][0] >= lvl:
                stack.pop()
            parent = stack[-1][1] if stack else None
            stack.append((lvl, k))
            if l.startswith("# "):
                continue
            # the entry's own translation, or the one stored under "<parent> / <entry>"
            e = dict(tm.get(k, {}))
            if parent:
                e.update(tm.get(parent + " / " + k, {}))
            zh_titleless += not (e.get("zh_title") or source_is_zh(" ".join(lines[i:j])))
            body = body_of(lines, flags, j)
            if body.startswith("> **Issue ledger:**"):      # the status line is rendered from the memory
                body = body.split("\n", 1)[1] if "\n" in body else ""
            if not e.get("zh_body") and body.strip() and not source_is_zh(body):
                untranslated.append(k)
            m = NEW_HEAD.match(l)
            if m and m.group(2) in by_new and e.get("zh_status") != status_line(by_new[m.group(2)], True):
                errs.append(f"{PAGE}:{i + 1}: the Chinese status line of {m.group(2)} is stale in "
                            "the translation memory (run sync)")
    for r in rows:
        if r["old_id"] != "-" and r["old_id"] not in text:
            errs.append(f"{PAGE}: the old id {r['old_id']} is not on the page any more")
        if r["new_id"] not in text:
            errs.append(f"{PAGE}: the new id {r['new_id']} is not on the page")
    return errs, rows, (zh_titleless, len(untranslated), untranslated)


def resolve(rows, arg):
    hits = [r for r in rows if arg in r["new_id"] or arg in r["old_id"]]
    for r in hits:
        print(f"{old_id(r):>22} -> {r['new_id']}\n{'':>22}    owner {r['owner']} / found {r['found']}, "
              f"{r['level']}, no. {r['number']}, {r['status']}\n{'':>22}    {r['note']}")
    return 1 if not hits else 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=["check", "resolve", "table", "sync"])
    ap.add_argument("arg", nargs="?")
    ap.add_argument("--root", default=ROOT)
    ap.add_argument("--lang", default="en", choices=["en", "zh"])
    a = ap.parse_args()
    if a.cmd == "check":
        errs, rows, (no_title, no_body, untranslated) = check(a.root)
        for e in errs:
            print("FAIL", e)
        if errs:
            print(f"RESULT: {len(errs)} FAIL")
            return 1
        n_fixed = sum(1 for r in rows if r["status"] == "Fixed")
        print(f"RESULT: ALL MATCH - {len(rows)} issues ({n_fixed} fixed, {len(rows) - n_fixed} open, "
              "reserved, closed or limited); every old id mapped; the ledger page and the translation "
              "memory agree with the data")
        if no_title or no_body:
            print(f"NOTE: {no_title} page entries have no Chinese title; {no_body} page entries whose body "
                  "is English still have no Chinese body in the translation memory")
            for k in untranslated:
                print(f"      {k[:110]}")
        return 0
    if a.cmd == "resolve":
        if not a.arg:
            print("resolve: an old id, a new id or a part of one is required")
            return 2
        return resolve(load(a.root), a.arg)
    if a.cmd == "table":
        print(table(load(a.root), a.lang))
        return 0
    return sync(a.root)


if __name__ == "__main__":
    sys.exit(main())
