#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Open Cube OS - the one line-count caliber of every history surface
(WP-11b-fix4, spec 4.5 and 7).

Check, read-only:

  A. the fact source: docs/data/stats.json names the figure;
  B. that figure is the enumeration of THIS tree (tools/gen_api_docs.py
     extract_stats, the same recomputation as tools/audit/verify_website_facts
     section S);
  C. no history page, package release-note page, history summary or website
     history row states a source-line figure other than the unified one (a
     line that states the unified figure may discuss other figures - the
     explanation of the caliber itself);
  D. every page with a "源码规模" row states the unified figure.

Usage:
    python3 tools/audit/verify_history_line_caliber.py [--root <repo>] [--verbose]
Exit code 0 = every check passed, 1 = a check failed.
"""
import argparse
import glob
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path.insert(0, TOOLS)
from history_line_caliber import figure, old_figure_lines   # noqa: E402

SURFACES = ["docs/history", "docs/zh/history"]
NOTES = ["docs/release/3.0.0-WP-*.md", "docs/zh/release/3.0.0-WP-*.md"]
SUMMARIES = "docs/data/history-summaries.json"
SITE = "website/assets/history-data.js"
ROW = re.compile(r"^\| \*\*源码规模\*\* \| (?P<l>[\d,]+) 行 / (?P<f>\d+) 文件")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=os.path.dirname(TOOLS))
    ap.add_argument("--verbose", action="store_true")
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    os.chdir(root)
    fails, checks = [], 0

    # A + B - the fact source and the tree
    lines, files = figure(root)
    checks += 1
    try:
        from gen_api_docs import extract_stats
        st = extract_stats()
        if st["total_lines"] != int(lines.replace(",", "")) or st["total_files"] != int(files):
            fails.append(f"B: docs/data/stats.json says {lines} lines / {files} files, this tree "
                         f"enumerates to {st['total_lines']:,} / {st['total_files']} - stale fact source")
    except Exception as e:                                   # noqa: BLE001
        fails.append(f"B: cannot enumerate the tree ({e})")
    if a.verbose:
        print(f"unified figure: {lines} lines / {files} files (docs/data/stats.json)")

    # C + D - every surface
    n_files = n_rows = 0
    paths = []
    for d in SURFACES:
        paths += sorted(glob.glob(os.path.join(d, "*.md")))
    for pat in NOTES:
        paths += sorted(glob.glob(pat))
    for p in paths:
        n_files += 1
        text = open(p, encoding="utf-8").read()
        for ln, fig in old_figure_lines(text, lines):
            fails.append(f"C: {p}:{ln} states {fig}, not {lines}")
        for l in text.split("\n"):
            m = ROW.match(l)
            if m:
                n_rows += 1
                checks += 1
                if m.group("l") != lines or m.group("f") != files:
                    fails.append(f"D: {p} scale row states {m.group('l')} / {m.group('f')}")

    # the history summaries (bodies and titles) and the website history rows
    d = json.load(open(SUMMARIES, encoding="utf-8"))
    n_sum = 0
    for e in d:
        for k in ("body_en", "body_zh", "title_en", "title_zh"):
            if k in e:
                n_sum += 1
                for ln, fig in old_figure_lines(e[k], lines):
                    fails.append(f"C: {SUMMARIES} [{e.get('version')}].{k} states {fig}, not {lines}")
    if os.path.exists(SITE):
        site = open(SITE, encoding="utf-8").read()
        for ln, fig in old_figure_lines(site, lines):
            fails.append(f"C: {SITE}:{ln} states {fig}, not {lines}")

    if a.verbose:
        print(f"pages checked: {n_files}; scale rows: {n_rows}; summary fields: {n_sum}")
    for f in fails:
        print("FAIL", f)
    if fails:
        print(f"RESULT: {len(fails)} FAIL")
        return 1
    print(f"RESULT: ALL MATCH - every history surface states {lines} lines / {files} files "
          f"({n_files} pages, {n_rows} scale rows, {n_sum} summary fields)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
