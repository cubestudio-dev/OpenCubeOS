#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Open Cube OS - history index, Docs history sidebar, current-release pointer.

WP-11b-fix3.  Until this tool the three history surfaces were hand-kept and
had drifted the way hand-kept numbers do: the index said "All 123 versions"
over 123 rows for 122 pages, its prose said 119 and 118, the Docs sidebar
said "December 2026 (11)" over 12 items and listed none of WP-10c-fix1,
WP-10d and WP-11a, and the page ``current-release.md`` called a release of
early December "current" on its own.  Everything here is DERIVED from facts:

  * the pages on disk - ``docs/history/*.md`` and ``docs/zh/history/*.md``
    (one file = one page = one row = one sidebar item);
  * ``docs/data/releases.json`` (``tools/audit/fetch_release_index.py``):
    the published GitHub Releases with their dates.  A page whose name
    matches a Release tag takes its date from there; any other page must
    state its own date in its version table (``| **Date** | YYYY-MM-DD |``
    or ``| **日期** |``); a page that has neither stops the tool (no silent
    fallback);
  * ``website/update.json``: the current release (the pointer pages and the
    ``CURRENT`` entry of the sidebar).

Outputs (regenerated in full, never hand-edited):
  docs/history/index.md, docs/zh/history/index.md      the index pages
  docs/history/current-release.md,
  docs/zh/history/current-release.md                   pointer pages
  website/docs-src/.vitepress/history-sidebar.mts      the items of the History
                                                       group of the Docs sidebar
``--check`` regenerates in memory and exits 1 when a file on disk differs
(the release flow and tools/audit/verify_website_facts.sh run it).

Usage:
  python3 tools/gen_history_index.py [--root <repo root>] [--check]
"""
import argparse
import datetime
import glob
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PUBLISHED = "docs/data/releases.json"
CURRENT = "website/update.json"
ARCHAEOLOGY = ["WP-01", "WP-02", "WP-03", "WP-04", "WP-05", "WP-06", "WP-07"]
POINTER = "current-release"
MONTH_EN = ["January", "February", "March", "April", "May", "June", "July",
            "August", "September", "October", "November", "December"]


def slug(tag):
    s = tag[1:] if tag.startswith("v") else tag
    return re.sub(r"[^a-z0-9]+", "-", s.lower()).strip("-")


def h1(text):
    m = re.search(r"^# (.+)$", text, re.M)
    return m.group(1).strip() if m else ""


def page_date(text):
    m = re.search(r"\*\*(?:Date|日期)\*\*\s*\|\s*(\d{4}-\d{2}-\d{2})", text)
    return m.group(1) if m else None


def shots(sub, text):
    """The page's own screenshots: a .png it references, next to it."""
    n = 0
    for name in set(re.findall(r"\(([^()\s]+\.png)\)", text)):
        if os.path.exists(os.path.join(ROOT, sub, os.path.basename(name))):
            n += 1
    return n


def collect(root, sub, releases):
    """[(stem, label, date, source, shots)] sorted newest first."""
    by_slug = {}
    for r in releases:
        by_slug.setdefault(slug(r["tag_name"]), []).append(r)
    rows = []
    for path in sorted(glob.glob(os.path.join(root, sub, "*.md"))):
        stem = os.path.basename(path)[:-3]
        if stem in ("index", POINTER):
            continue
        text = open(path, encoding="utf-8").read()
        rel = by_slug.get(stem.lower())
        if rel:
            if len(rel) != 1:
                sys.exit("gen_history_index: %s matches %d Release tags" % (path, len(rel)))
            rows.append((stem, rel[0]["tag_name"], rel[0]["published_at"][:10], "api", shots(sub, text)))
        else:
            d = page_date(text)
            if not d:
                sys.exit("gen_history_index: %s matches no Release and states no date "
                         "(| **Date** | YYYY-MM-DD | or | **日期** |) - give it one" % path)
            label = stem if stem in ARCHAEOLOGY else (h1(text) or stem)
            rows.append((stem, label, d, "page", shots(sub, text)))
    rows.sort(key=lambda r: (r[2], r[1]), reverse=True)
    return rows


def q(s):
    return json.dumps(s, ensure_ascii=False)


def sidebar_items(rows, prefix, zh, cur):
    items = [{"text": "完整版本档案" if zh else "The complete version archive",
              "link": prefix + "/"}]
    if cur:
        have = [r for r in rows if slug(r[1]) == slug(cur)]
        if have:
            items.append({"text": ("当前版本 — " if zh else "CURRENT — ") + cur,
                          "link": "%s/%s" % (prefix, have[0][0])})
    groups = []
    for r in rows:
        y, m = int(r[2][:4]), int(r[2][5:7])
        if not groups or groups[-1][0] != (y, m):
            groups.append(((y, m), []))
        groups[-1][1].append({"text": r[1], "link": "%s/%s" % (prefix, r[0])})
    for i, ((y, m), its) in enumerate(groups):
        label = ("%d 年 %d 月（%d）" % (y, m, len(its)) if zh
                 else "%s %d (%d)" % (MONTH_EN[m - 1], y, len(its)))
        items.append({"text": label, "collapsed": i >= 2, "items": its})
    return items


def render_ts(items):
    L = []
    for it in items:
        if "items" not in it:
            L.append("  { text: %s, link: %s }," % (q(it["text"]), q(it["link"])))
            continue
        L.append("  { text: %s, collapsed: %s, items: [" %
                 (q(it["text"]), "true" if it["collapsed"] else "false"))
        for x in it["items"]:
            L.append("    { text: %s, link: %s }," % (q(x["text"]), q(x["link"])))
        L.append("  ] },")
    return "\n".join(L)


def build(root):
    rel_idx = json.load(open(os.path.join(root, PUBLISHED), encoding="utf-8"))
    releases = rel_idx["releases"]
    current = json.load(open(os.path.join(root, CURRENT), encoding="utf-8"))
    cur = current.get("version") or ""
    now = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d")
    en = collect(root, "docs/history", releases)
    zh = collect(root, "docs/zh/history", releases)
    rel_slug = {slug(r["tag_name"]) for r in releases}
    en_slug = {slug(r[1]) for r in en}
    zh_slug = {slug(r[1]) for r in zh}
    no_en = [r for r in releases if slug(r["tag_name"]) not in en_slug]
    no_zh = [r for r in releases if slug(r["tag_name"]) not in zh_slug]
    cur_row = [r for r in en if slug(r[1]) == slug(cur)]
    cur_rel = [r for r in releases if slug(r["tag_name"]) == slug(cur)]
    files = {}

    def table(rows, lang):
        if lang == "en":
            L = ["| Date | Version | Page | Screenshots |", "|---|---|---|---|"]
            word, yes = "[Open]", "yes (%d)"
        else:
            L = ["| 日期 | 版本 | 页面 | 截图 |", "|---|---|---|---|"]
            word, yes = "[打开]", "有（%d）"
        for stem, label, date, src, n in rows:
            L.append("| %s | `%s` | %s(./%s) | %s |" % (date, label, word, stem, yes % n if n else "0"))
        return "\n".join(L)

    def counts(rows, lang):
        arch = sum(1 for r in rows if r[3] == "page" and r[1] in ARCHAEOLOGY)
        api = sum(1 for r in rows if r[3] == "api")
        shot = sum(1 for r in rows if r[4])
        if lang == "en":
            return "\n".join([
                "| What | Count | How it is counted |", "|---|---|---|",
                "| Pages in this archive | %d | one file per page under `docs/history/` "
                "(this index and the pointer page excluded) |" % len(rows),
                "| Pages matching a published GitHub Release | %d | page name = Release tag; "
                "date from the API |" % api,
                "| Published GitHub Releases, total | %d | `docs/data/releases.json`; "
                "%d of them have no page here |" % (len(releases), len(no_en)),
                "| Archaeology pages (WP-01 … WP-07; no GitHub Release) | %d | fixed list in the tool; "
                "date stated on the page |" % arch,
                "| Other pages | %d | date stated on the page |" % (len(rows) - api - arch),
                "| Pages with their own screenshots | %d | a `.png` next to the page that the page "
                "references |" % shot,
                "| Pages in Chinese (`docs/zh/history/`) | %d | %d published Releases have no Chinese "
                "page yet |" % (len(zh), len(no_zh))])
        return "\n".join([
            "| 项目 | 数量 | 怎么数 |", "|---|---|---|",
            "| 本档案页数 | %d | `docs/zh/history/` 下一个文件一页（不含本索引与指针页） |" % len(rows),
            "| 对应已发布 GitHub Release 的页 | %d | 页名 = Release Tag，日期取自 API |" % api,
            "| 已发布 GitHub Release 总数 | %d | `docs/data/releases.json`；其中 %d 个没有中文页 |" % (len(releases), len(no_zh)),
            "| 考古页（WP-01 … WP-07，没有 GitHub Release） | %d | 工具内固定清单，日期取自页面 |" % arch,
            "| 其他页 | %d | 日期取自页面 |" % (len(rows) - api - arch),
            "| 带自有截图的页 | %d | 页面引用、且放在页面旁边的 `.png` |" % shot,
            "| 英文页（`docs/history/`） | %d | 其中 %d 页没有中文页 |" % (len(en), len(en) - len(zh_slug & en_slug))])

    # ---- English index
    cur_line = ""
    if cur_row:
        rel_url = cur_rel[0]["html_url"] if cur_rel else ""
        cur_line = ("**Current release:** `%s` - build %s, %s - [its page](./%s)%s. The Docs sidebar "
                    "marks the same entry `CURRENT`.\n\n"
                    % (cur, current.get("build"), cur_row[0][2], cur_row[0][0],
                       (" - [GitHub Release](%s)" % rel_url) if rel_url else ""))
    L = ["---", "title: History - the complete version archive", "---", "",
         "# History: the complete version archive", "",
         "> **中文**：版本历史大区。从 WP-01 到当前发布的每一个版本，一版一页。本页由 "
         "`tools/gen_history_index.py` 从页面文件与 Release 索引生成，计数不靠手写。", "",
         cur_line.rstrip("\n"), "",
         "Generated on %s from the page files under `docs/history/` and `docs/data/releases.json` "
         "(GitHub Releases API; the list last changed on %s)." % (now, rel_idx["generated"][:10]), "",
         counts(en, "en"), "",
         "A page that quotes a Release body says so on the page; a page whose Release is not "
         "published (a draft) states its own date. Evidence paths named on the pages of "
         "releases up to 3.0.0-WP-11b-realtek-wired-nic-fix4 refer to `evidence/` of the tree at "
         "that release's tag; since 3.0.0-WP-11b-realtek-wired-nic-fix5 the public tree carries "
         "the minimal release evidence only.", ""]
    if no_en:
        L += ["## Releases without a page here", ""]
        L += ["- `%s` (%s)" % (r["tag_name"], r["published_at"][:10]) for r in no_en]
        L.append("")
    L += ["## All %d pages" % len(en), "", table(en, "en"), ""]
    files["docs/history/index.md"] = "\n".join(L)

    # ---- Chinese index
    cur_line = ""
    if cur_row:
        zh_row = [r for r in zh if slug(r[1]) == slug(cur)]
        target = zh_row[0][0] if zh_row else cur_row[0][0]
        link = ("./%s" % target) if zh_row else ("../../history/%s" % target)
        rel_url = cur_rel[0]["html_url"] if cur_rel else ""
        cur_line = ("**当前版本**：`%s`——构建 %s，日期 %s——[本版本页](%s)%s。Docs 侧栏把同一条目标为“当前版本”。\n\n"
                    % (cur, current.get("build"), cur_row[0][2], link,
                       ("，[GitHub Release](%s)" % rel_url) if rel_url else ""))
    L = ["---", "title: 历史 - 完整版本档案", "---", "",
         "# 历史：完整版本档案", "",
         "> **English**: The complete version archive - one page per version from WP-01 to the "
         "current release. This page is generated by `tools/gen_history_index.py` from the page "
         "files and the Release index; no count here is typed by hand.", "",
         cur_line.rstrip("\n"), "",
         "生成时间 %s；来源为 `docs/zh/history/` 下的页面文件与 `docs/data/releases.json`"
         "（GitHub Releases API；该列表最后一次变更于 %s）。" % (now, rel_idx["generated"][:10]), "",
         counts(zh, "zh"), "",
         "3.0.0-WP-11b-realtek-wired-nic-fix4 及之前各版本的页面所写的证据路径，指该发版标签树中的 `evidence/`；"
         "自 3.0.0-WP-11b-realtek-wired-nic-fix5 起，公开树只保留最小的发布证据。"]
    if no_zh:
        L += ["## 尚无中文页的 Release（%d 个）" % len(no_zh), "",
              "以下 Release 已有英文页而没有中文页。补齐之前如实列出，不假装存在：", ""]
        L += ["- `%s`（%s）— [英文页](../../history/%s)" % (r["tag_name"], r["published_at"][:10], slug(r["tag_name"]))
              for r in no_zh]
        L.append("")
    L += ["## 全部 %d 页" % len(zh), "", table(zh, "zh"), ""]
    files["docs/zh/history/index.md"] = "\n".join(L)

    # ---- pointer pages
    if cur_row:
        rel_url = cur_rel[0]["html_url"] if cur_rel else ""
        files["docs/history/current-release.md"] = "\n".join([
            "---", "title: Current release", "---", "",
            "# Current release", "",
            "> **中文**：当前发布版本。", "",
            "**The current release is [`%s`](./%s)** - build %s, %s%s." %
            (cur, cur_row[0][0], current.get("build"), cur_row[0][2],
             (" - [GitHub Release](%s)" % rel_url) if rel_url else ""), "",
            "Generated by `tools/gen_history_index.py` from `website/update.json`, the file the "
            "website reads as well; nothing on this page is typed by hand. The complete archive: "
            "[History](./index).", ""])
        zh_row = [r for r in zh if slug(r[1]) == slug(cur)]
        if zh_row:
            files["docs/zh/history/current-release.md"] = "\n".join([
                "---", "title: 当前版本", "---", "",
                "# 当前版本", "",
                "**当前发布版本是 [`%s`](./%s)**——构建 %s，日期 %s%s。" %
                (cur, zh_row[0][0], current.get("build"), zh_row[0][2],
                 ("，[GitHub Release](%s)" % rel_url) if rel_url else ""), "",
                "本页由 `tools/gen_history_index.py` 从 `website/update.json` 生成（官网读的也是这个文件），"
                "页面上没有任何手写内容。完整档案：[历史](./index)。", ""])
    en_items = sidebar_items(en, "/history", False, cur)
    zh_items = sidebar_items(zh, "/zh/history", True, cur)
    files["website/docs-src/.vitepress/history-sidebar.mts"] = "\n".join([
        "/* GENERATED by tools/gen_history_index.py - DO NOT EDIT.",
        "   The History group of the Docs sidebar, one item per page on disk:",
        "   %d pages under docs/history/, %d under docs/zh/history/, current release %s. */" %
        (len(en), len(zh), cur or "-"),
        "export default {",
        "  en: [", render_ts(en_items), "  ],",
        "  zh: [", render_ts(zh_items), "  ]",
        "};", ""])
    facts = {"en_pages": len(en), "zh_pages": len(zh), "releases": len(releases),
             "no_en": no_en, "no_zh": no_zh, "current": cur,
             "en_shot_pages": sum(1 for r in en if r[4]),
             "zh_shot_pages": sum(1 for r in zh if r[4])}
    return files, facts


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=ROOT)
    ap.add_argument("--check", action="store_true",
                    help="compare with the files on disk, write nothing")
    a = ap.parse_args()
    files, facts = build(a.root)
    if a.check:
        bad = []
        for rel, text in sorted(files.items()):
            path = os.path.join(a.root, rel)
            old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
            if old != text:
                bad.append(rel)
        if bad:
            print("gen_history_index --check: STALE (run tools/gen_history_index.py): %s"
                  % ", ".join(bad))
            return 1
        print("gen_history_index --check: OK (%d English pages, %d Chinese pages, %d published "
              "Releases, current %s)" % (facts["en_pages"], facts["zh_pages"], facts["releases"],
                                         facts["current"]))
        return 0
    for rel, text in sorted(files.items()):
        path = os.path.join(a.root, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
        if old != text:
            with open(path, "w", encoding="utf-8") as f:
                f.write(text)
            print("gen_history_index: wrote %s" % rel)
    print("gen_history_index: %d English pages, %d Chinese pages, %d published Releases; "
          "Releases without a page: EN %d, ZH %d; current %s"
          % (facts["en_pages"], facts["zh_pages"], facts["releases"], len(facts["no_en"]),
             len(facts["no_zh"]), facts["current"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
