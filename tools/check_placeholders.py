#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Release gate: no placeholder marker reaches a document or a page that
is about to be published.

Why this exists (WP-11b-fix2, 4.7).  In WP-11b-fix1 the first site
publish built the working-tree draft of the closing report - markers and
all - into Docs and put it online.  The publish step had no way to tell a
finished page from a draft.  This gate reads the documents and pages of a
release and refuses while any of them carries a marker of unfinished
content.

What counts as a marker (TOKENS below): the usual TODO / FIXME / TBD /
DRAFT words, lorem ipsum, coming soon, XXX fill-ins, and the Chinese
forms - （待定）, 待补充, 待填写, 待完善, （草稿）, 草稿页, 施工中, 建设中.
It is a narrow list on purpose: an ordinary word that merely talks ABOUT
drafts ("草稿保留" in the shell manual, "占位图" in a history page) is
prose, not a marker.

Scope.  Three sets are checked, each optional:
  core set   README, KNOWN_ISSUES (both mirrors), the release/history/
             report pages (zh and en), the website's own pages and data,
             the website's OTA manifests.  Always on unless --no-core.
  PATH ...  explicit files or directories (scanned recursively for
             .md .html .htm .json .js .txt .yml .yaml; node_modules, out,
             .git, dist and build directories are skipped).
  --since REF
             every document git reports as changed between REF and the
             WORKING TREE (committed or not, untracked included) under
             docs/, website/, README.md, KNOWN_ISSUES.md.  The working
             tree is what a publish builds, so that is what is checked.
  --list-file FILE
             paths (repo-relative) one per line - what a publish is
             about to upload.

Known legitimate mentions are not re-argued on every run: a line that
matches an entry of tools/placeholder_allow.txt (REGEX # reason, one per
line) is exempt and is REPORTED as exempt, so an exemption is a reviewed
decision with a reason, never a silent pass.

Exit: 0 no marker, 1 marker found, 2 usage error / nothing to check.
Usage:
  check_placeholders.py [PATH ...] [--since REF] [--list-file FILE]
                        [--no-core] [--root DIR]
Called by tools/build_release.sh (before the site build), by
tools/publish_site.py (on the pages about to go online) and by hand before
any publish outside those scripts.
"""
import argparse
import html
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# The allow file sits next to this script in the REPO, whatever data
# root is being checked (publish_site.py checks the built tree).
ALLOW_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                         "placeholder_allow.txt")
TEXT_EXT = (".md", ".html", ".htm", ".json", ".js", ".txt", ".yml", ".yaml")
SKIP_DIRS = {"node_modules", "out", ".git", "dist", "build", ".vitepress",
             "__pycache__"}
# Prefixes a --since change must lie under to be a document of the release.
SINCE_PREFIXES = ("docs/", "website/", "README.md", "KNOWN_ISSUES.md")

# (regex, label).  Uppercase-only where the lowercase word is ordinary
# prose ("todo list", "draft"); case-insensitive where it is not.
TOKENS = [
    (r"\bTODO\b", "TODO"),
    (r"(?i)\bFIXME\b", "FIXME"),
    (r"(?i)\bTBD\b", "TBD"),
    (r"(?i)\bTBA\b", "TBA"),
    (r"(?i)lorem\s+ipsum", "lorem ipsum"),
    (r"(?i)coming\s+soon", "coming soon"),
    (r"\bX{3,}\b", "XXX"),
    (r"\bDRAFT\b", "DRAFT"),
    (r"[（(【\[]\s*待定\s*[）)】\]]", "（待定）"),
    (r"待定稿", "待定稿"),
    (r"待补充", "待补充"),
    (r"待填写", "待填写"),
    (r"待完善", "待完善"),
    (r"待撰写", "待撰写"),
    (r"此处待", "此处待…"),
    (r"未完待续", "未完待续"),
    (r"施工中", "施工中"),
    (r"建设中", "建设中"),
    (r"[（(【\[]\s*草稿\s*[）)】\]]", "（草稿）"),
    (r"草稿页", "草稿页"),
    (r"草稿状态", "草稿状态"),
    (r"请勿发布", "请勿发布"),
]

CORE_SET = [
    "README.md",
    "KNOWN_ISSUES.md",
    "docs/root",
    "docs/index.md",
    "docs/zh/index.md",
    "docs/release",
    "docs/zh/release",
    "docs/history",
    "docs/zh/history",
    "docs/reports",
    "docs/zh/reports",
    "docs/data",
    "website/index.html",
    "website/about.html",
    "website/architecture.html",
    "website/download.html",
    "website/history.html",
    "website/update.json",
    "website/update-v2.json",
    "website/assets/site-data.js",
]


def load_allow():
    """[(compiled regex, raw line)] from the allow file (may be absent)."""
    path = ALLOW_FILE
    out = []
    if not os.path.exists(path):
        return out
    with open(path, encoding="utf-8") as f:
        for raw in f:
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            pat = line.split("#", 1)[0].strip()
            if not pat:
                continue
            out.append((re.compile(pat), pat))
    return out


def is_text(path):
    try:
        with open(path, "rb") as f:
            head = f.read(8192)
    except OSError:
        return False
    return b"\x00" not in head


def scan_dir(path):
    for dirpath, dirnames, filenames in os.walk(path):
        dirnames[:] = sorted(d for d in dirnames if d not in SKIP_DIRS)
        for fn in sorted(filenames):
            if fn.endswith(TEXT_EXT):
                yield os.path.join(dirpath, fn)


def git_files(root, args):
    try:
        r = subprocess.run(["git"] + args, cwd=root, capture_output=True,
                           text=True, check=True)
    except (OSError, subprocess.CalledProcessError):
        return []
    return [l.strip() for l in r.stdout.split("\n") if l.strip()]


def since_files(root, ref):
    """Documents git sees as changed between ref and the working tree,
    plus untracked documents."""
    names = git_files(root, ["-c", "core.quotepath=off", "diff", "--name-only",
                             ref, "--"]) + \
            git_files(root, ["-c", "core.quotepath=off", "ls-files",
                             "--others", "--exclude-standard"])
    out = []
    for n in names:
        if n.startswith(SINCE_PREFIXES) and n.endswith(TEXT_EXT):
            parts = n.split("/")
            if not any(p in SKIP_DIRS for p in parts[:-1]):
                out.append(n)
    return sorted(set(out))


# The unit of judgement is a SENTENCE, not a line: a built page is one
# minified line holding the whole document, so a line-based exemption
# would excuse the entire page.  Split at sentence ends (both writing
# systems) and strip markup, so the same sentence is judged identically
# in its markdown source and in the page built from it.
SEGMENT = re.compile(r"[^。！？!?\n；;]+")
TAG = re.compile(r"<[^>]*>")


def segments(text):
    """(line no, plain sentence) for every sentence of the text."""
    for m in SEGMENT.finditer(text):
        plain = html.unescape(TAG.sub("", m.group(0))).strip()
        if plain:
            yield text.count("\n", 0, m.start()) + 1, plain


def check_file(abs_path, rel, allow):
    """(hits, exempted): hits = [(line no, label, sentence)], exempted
    likewise."""
    hits, exempted = [], []
    try:
        with open(abs_path, encoding="utf-8", errors="replace") as f:
            text = f.read()
    except OSError as e:
        return [(0, "unreadable", str(e))], []
    for no, sent in segments(text):
        found = [label for pat, label in TOKENS if re.search(pat, sent)]
        if not found:
            continue
        if any(rx.search(sent) for rx, _ in allow):
            exempted.append((no, ", ".join(found), sent[:100]))
        else:
            hits.append((no, ", ".join(found), sent[:100]))
    return hits, exempted


def main():
    ap = argparse.ArgumentParser(add_help=True)
    ap.add_argument("paths", nargs="*")
    ap.add_argument("--since", metavar="REF")
    ap.add_argument("--list-file")
    ap.add_argument("--no-core", action="store_true")
    ap.add_argument("--root", default=ROOT)
    a = ap.parse_args()
    root = os.path.abspath(a.root)

    files = []                       # repo-relative
    if not a.no_core:
        for c in CORE_SET:
            p = os.path.join(root, c)
            if os.path.isdir(p):
                files += [os.path.relpath(x, root) for x in scan_dir(p)]
            elif os.path.isfile(p):
                files.append(c)
    for p in a.paths:
        ap_ = p if os.path.isabs(p) else os.path.join(root, p)
        if os.path.isdir(ap_):
            files += [os.path.relpath(x, root) for x in scan_dir(ap_)]
        elif os.path.isfile(ap_):
            files.append(os.path.relpath(ap_, root))
        else:
            print("placeholder check: no such file or directory: %s" % p)
            return 2
    if a.since:
        files += since_files(root, a.since)
    if a.list_file:
        with open(a.list_file, encoding="utf-8") as f:
            files += [l.strip() for l in f if l.strip()]
    files = sorted(set(f for f in files
                       if os.path.isfile(os.path.join(root, f))
                       and f.endswith(TEXT_EXT)
                       and not any(part in SKIP_DIRS
                                   for part in f.split("/")[:-1])))
    if not files:
        print("placeholder check: nothing to check")
        return 2

    allow = load_allow()
    scope = "core set" if not a.no_core else "explicit paths"
    if a.since:
        scope += ", changes since %s" % a.since
    print("placeholder check: %d file(s) in scope (%s)" % (len(files), scope))
    bad = 0
    exempt_total = 0
    for rel in files:
        hits, exempted = check_file(os.path.join(root, rel), rel, allow)
        for no, label, text in hits:
            bad += 1
            print("  %s:%d: %s  | %s" % (rel, no, label, text))
        if exempted:
            exempt_total += len(exempted)
            for no, label, _text in exempted:
                print("  %s:%d: %s  (exempt: %s)" % (
                    rel, no, label, os.path.basename(ALLOW_FILE)))
    if bad:
        print("placeholder check: FAIL - %d line(s) carry a marker of "
              "unfinished content" % bad)
        print("  fix the text, or - when the line is legitimate prose - "
              "record it with its reason in %s" % ALLOW_FILE)
        return 1
    print("placeholder check: PASS - no marker in %d file(s) "
          "(%d sentence(s) exempt by %s)" % (len(files), exempt_total,
                                         os.path.basename(ALLOW_FILE)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
