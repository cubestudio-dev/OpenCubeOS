#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Open Cube OS - Chinese mirrors of the root documents (WP-11b-fix3).

``docs/zh/root/*.md`` are the Chinese mirrors of the root documents; the
docs center and the wiki read them.  Until WP-11b-fix3 they were
hand-maintained translations and drifted: the Chinese Known-issues page
stopped at K-10 while the English file grew by ~70 entries
(KI-WP11B-29).  This generator rebuilds every mirror FROM the root
file, entry by entry, so the two can never disagree on structure,
order or numbers:

  * the document is split into entries (a heading line - a long title
    wrapped over several heading lines counts as one - plus its body);
  * for every entry the translation memory (``--tm`` JSON) is asked
    for a Chinese title and, optionally, a Chinese body;
  * a translated entry is written in Chinese; an entry whose body has
    no translation yet keeps the English body VERBATIM under a fixed
    marker line, so nothing is stale, dropped or invented - the gap is
    visible on the page and counted in the report;
  * code blocks, tables, identifiers and numbers are never touched.

The report (stdout and ``evidence/presentation-audit/zh-mirror-report.txt``) gives,
per document, the number of entries and how many are translated in
full, title only, or verbatim.  The release flow runs this generator
after the English mirrors (tools/build_release.sh step 5).

Usage:
  python3 tools/docs/gen_zh_root.py [--tm tools/docs/zh_root_tm.json]
      [--root <repo root>] [--only KNOWN_ISSUES.md] [--report <file>]

Translation-memory shape::

  {"KNOWN_ISSUES.md": {"preamble": "<markdown>",       # entry 0 (before the first heading)
                       "title_rules": [["<regex over the English title>", "<replacement>"]],
                       "verbatim_ok": true,
                       "entries": {"<English title, one line>":
                                   {"zh_title": "...", "zh_body": "..."},
                                   "<parent title> / <English title>":
                                   {"zh_body": "..."},
                                   "<English title, one line>":
                                   {"zh_title": "...", "zh_status": "..."}}}}

"title_rules" translates a title by pattern, carrying numbers over from
the English (a version string, an operation count); an explicit entry
wins over a rule.  "verbatim_ok" marks a document whose bodies are
language-neutral (identifier tables): they are copied without the
marker and only counted.

A body may be null/missing: the entry is then counted as title-only,
unless the English body is itself written in Chinese (counted as
"source already Chinese": copied as it is, without the marker).

An entry nested under another one (a sub-heading of an issue entry) may
be addressed as "<parent title> / <title>": two entries can carry the
same heading (two "Symptom" sections) and still get their own body.
"zh_status" is the Chinese rendering of the English status line that
tools/audit/issue_ledger.py writes under an issue heading; when the
body starts with that line, the mirror shows the Chinese one instead.
"""
import argparse
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# root file -> Chinese mirror file name
DOCS = [
    ("KNOWN_ISSUES.md", "KNOWN_ISSUES.md"),
    ("README.md", "README.md"),
    ("ARCHITECTURE.md", "ARCHITECTURE.md"),
    ("BUILDING.md", "BUILDING.md"),
    ("CONTRIBUTING.md", "CONTRIBUTING.md"),
    ("FAQ.md", "FAQ.md"),
    ("INTERFACES.md", "INTERFACES.md"),
    ("LICENSE", "LICENSE.md"),
]
HEAD = re.compile(r"^(#+) ")
VERBATIM_MARK = "<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->"


def parse(md):
    """[(title lines, body lines, level)]; entry 0 is the preamble.

    A heading line inside a fenced code block (a shell comment at
    column 0, a tree diagram's title) is not a heading: the fence
    state is tracked, and such lines belong to the enclosing entry."""
    entries = [([], [], None)]
    cur_title = False
    fence = None
    for l in md.split("\n"):
        s = l.lstrip()
        if fence:
            if s.startswith(fence):
                fence = None
            in_code = True
        elif s.startswith("```") or s.startswith("~~~"):
            fence = s[:3]
            in_code = True
        else:
            in_code = False
        m = None if in_code else HEAD.match(l)
        if m:
            t, _b, lvl = entries[-1]
            if cur_title and t and lvl == len(m.group(1)):
                t.append(l)                 # wrapped title
            else:
                entries.append(([l], [], len(m.group(1))))
                cur_title = True
        else:
            cur_title = False
            entries[-1][1].append(l)
    return entries


def title_key(title_lines):
    text = " ".join(HEAD.sub("", l).strip() for l in title_lines)
    return re.sub(r"\s+", " ", text).strip()


def body_text(body_lines):
    return "\n".join(body_lines).strip("\n")


CJK = re.compile(r"[\u3400-\u4dbf\u4e00-\u9fff]")
LATIN = re.compile(r"[A-Za-z]{2,}")
STATUS_EN = re.compile(r"^> \*\*Issue ledger:\*\* ")
NOSTR = re.compile(r"`[^`\n]*`|<!--.*?-->|https?://\S+")


def source_is_zh(body):
    """True when the English page's body is written in Chinese already (its
    Latin words are identifiers): then it needs no translation and no marker."""
    plain = NOSTR.sub(" ", body)
    han = len(CJK.findall(plain))
    latin = len(LATIN.findall(plain))
    return han > 0 and han >= 0.3 * (han + latin)


def lookup(tm, parent, key):
    """The translation-memory entry of a heading: the exact heading key, or
    "<parent heading> / <heading>" for an entry nested under another (two
    entries may carry the same heading, e.g. "Symptom"); the nested entry
    wins where both exist."""
    ent = tm.get("entries", {})
    e = dict(ent.get(key, {}))
    if parent:
        e.update(ent.get(parent + " / " + key, {}))
    return e


def build(src, tm):
    entries = parse(src)
    out = []
    full = partial = verbatim = source_zh = 0
    stack = []                       # (level, key) of the entries that enclose the current one
    for k, (t, b, lvl) in enumerate(entries):
        if k == 0:
            pre = tm.get("preamble")
            out.append(pre if pre else body_text(b))
            continue
        key = title_key(t)
        while stack and stack[-1][0] >= lvl:
            stack.pop()
        parent = stack[-1][1] if stack else None
        e = lookup(tm, parent, key)
        stack.append((lvl, key))
        zh_title = (e or {}).get("zh_title")
        if not zh_title:
            # a rule keeps numbers that the title carries (a version, an op
            # count) in step with the English source by construction
            for pat, repl in tm.get("title_rules", []):
                m = re.search(pat, key)
                if m:
                    zh_title = m.expand(repl)
                    break
        zh_body = (e or {}).get("zh_body")
        if zh_title:
            out.append("#" * lvl + " " + zh_title.strip())
        else:
            out.append("\n".join(t))
        body = body_text(b)
        zh_status = (e or {}).get("zh_status")
        if zh_status and STATUS_EN.match(body):     # the ledger status line of the entry
            nl = body.find("\n")
            body = zh_status + ("\n" + body[nl + 1:] if nl >= 0 else "")
        if zh_body:
            out.append(zh_body.strip())
            if zh_title:
                full += 1
            else:                      # translated body under an English title
                partial += 1
        elif source_is_zh(body):
            source_zh += 1             # the source entry itself is written in Chinese
            out.append(body)
        else:
            if body and not tm.get("verbatim_ok"):
                out.append(VERBATIM_MARK)
            if body:
                out.append(body)
            if not zh_title:
                verbatim += 1         # nothing translated
    text = "\n\n".join(out) + "\n"
    return text, len(entries) - 1, full, partial, verbatim, source_zh


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tm", default=os.path.join(ROOT, "tools/docs/zh_root_tm.json"))
    ap.add_argument("--root", default=ROOT)
    ap.add_argument("--only", default=None)
    ap.add_argument("--report", default=None)
    a = ap.parse_args()
    with open(a.tm, encoding="utf-8") as f:
        tm_all = json.load(f)
    lines = []
    total = [0, 0, 0, 0, 0]  # entries, full, body-only, verbatim, source already Chinese
    for src_name, zh_name in DOCS:
        if a.only and a.only != src_name:
            continue
        src_path = os.path.join(a.root, src_name)
        if not os.path.exists(src_path):
            lines.append("%-18s skipped (no root file)" % src_name)
            continue
        with open(src_path, encoding="utf-8") as f:
            src = f.read()
        tm = tm_all.get(src_name, {})
        text, n, full, partial, verb, src_zh = build(src, tm)
        title_only = n - full - partial - verb - src_zh
        gen = ("<!-- GENERATED zh mirror of the repository-root %s - maintained by\n"
               "     tools/docs/gen_zh_root.py (translation memory tools/docs/zh_root_tm.json);\n"
               "     the source of truth is the root file. Entries: %d, translated in full: %d,\n"
               "     title only: %d, body only: %d, English verbatim: %d, source already Chinese: %d -->\n"
               % (src_name, n, full, title_only, partial, verb, src_zh))
        spdx = "<!-- SPDX-License-Identifier: Apache-2.0 -->\n"
        if text.startswith(spdx):
            text = spdx + gen + text[len(spdx):]
        else:
            text = gen + text
        dst = os.path.join(a.root, "docs/zh/root", zh_name)
        with open(dst, "w", encoding="utf-8") as f:
            f.write(text)
        total[0] += n; total[1] += full; total[2] += partial; total[3] += verb; total[4] += src_zh
        lines.append("%-18s entries %3d  translated in full %3d  title only %3d  "
                     "body only %2d  English verbatim %3d  source already Chinese %3d"
                     % (src_name, n, full, title_only, partial, verb, src_zh))
    lines.append("%-18s entries %3d  translated in full %3d  title only %3d  "
                 "body only %2d  English verbatim %3d  source already Chinese %3d"
                 % ("TOTAL", total[0], total[1],
                    total[0] - total[1] - total[2] - total[3] - total[4], total[2], total[3], total[4]))
    report = "\n".join(lines) + "\n"
    sys.stdout.write(report)
    rp = a.report or os.path.join(a.root, "evidence/presentation-audit/zh-mirror-report.txt")
    with open(rp, "w", encoding="utf-8") as f:
        f.write(report)
    return 0


if __name__ == "__main__":
    sys.exit(main())
