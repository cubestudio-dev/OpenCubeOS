#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Open Cube OS - one line-count figure for every history surface (WP-11b-fix4).

Every history page, the history index data and every text that quotes a
Release body state the same figure: the enumeration of the current release
tree under the documented caliber (generated data blocks are not counted).
The number is the fact source ``docs/data/stats.json`` - 195,669 lines at the unification of 2026-12-26,
195,834 after the release build of WP-11b-fix4 (+165 source lines of the KI-42 fix),
196,521 after the release build of WP-11b-fix5 (+687 source lines in 2 files) / 898 files - and the
site-wide caliber dates from 2026-12-26.  The note on every page names the growth against the previous
fact source, so a reader sees why the figure moved.  A per-release
figure that was counted with the old caliber (generated data blocks included)
is replaced; the line says so, and the old number is not kept on the page.

Functions:

  ``figure(root)``          -> ("196,521", "898") from docs/data/stats.json
  ``unify_text(text, lines, files)`` -> (text, figures replaced)
  ``refresh_text(text, old, new)``   -> text with the figure brought up to date
  ``old_figure_lines(text, lines)``  -> figures that differ from the unified one

Users: ``tools/gen_history_docs.py`` (a page that quotes a Release body),
``tools/audit/verify_history_line_caliber.py`` (the check) and this file as a
command for a one-off pass over existing files::

    python3 tools/history_line_caliber.py [--root <repo>] [--apply] <file>...

Without ``--apply`` nothing is written.
"""
import json
import os
import re
import sys

SINCE = "2026-12-26"           # the day the one site-wide caliber was introduced
STATS = "docs/data/stats.json"
# the previous fact source (the release build of WP-11b-fix4) and the release
# whose source moved the figure: the note on every page names the difference
PREV_LINES, PREV_FILES, PREV_VERSION = 195834, 896, "3.0.0-WP-11b-realtek-wired-nic-fix4"
GROWTH_VERSION = "3.0.0-WP-11b-realtek-wired-nic-fix5"


def figure(root):
    """The unified figure: the fact source docs/data/stats.json."""
    d = json.load(open(os.path.join(root, STATS), encoding="utf-8"))
    return f"{d['total_lines']:,}", str(d["total_files"])


# ---- statements of a release's own scale (hand-written deep pages) ----------
ROW = re.compile(r"^\| \*\*源码规模\*\* \| \d[\d,]* 个 `\.c/\.h/\.S/\.asm` 文件 / \d[\d,]* 行 \|$")
TREE = re.compile(r"^- 该版代码树 \*\*\d[\d,]* 文件 / \d[\d,]* 行\*\*(.*)$")
PREV = re.compile(r"[，比] `([^`]+)`")
SCALE = re.compile(r"^- \*\*代码规模变化\*\*：相对上一版 `([^`]+)`，文件 [\-+][\d,]+、行数 [\-\+][\d,]+。$")
SRC_EN = re.compile(r"^- Source: \*\*\d[\d,]* lines / \d[\d,]* files\*\* \(regenerated from "
                    r"`docs/data/stats\.json` at release time\)\.$")
SRC_ZH = re.compile(r"^- 源码：\d[\d,]* 行 / 含文档：\d[\d,]* 行$")

# the sentence a generated page carries when it quotes a Release body
QUOTE_OLD = "原始 body，未做改写。"
QUOTE_NEW = "原始 body；除行数口径那一行（全站统一口径，见该行说明）外未做改写。"
HEAD_EN_OLD = "## Release notes (verbatim from the GitHub Release)"
HEAD_EN_NEW = ("## Release notes (from the GitHub Release body; only the line-count line "
               "carries the site-wide caliber note)")

# ---- any other figure inside a quoted body ----------------------------------
NUM = r"\d{1,3}(?:,\d{3})+"
GEN_EN = re.compile(rf"(?P<n>{NUM})\s*(?:source\s+)?lines?(?:\s*/\s*(?P<f>\d+)\s+files?)?\b")
GEN_ZH = re.compile(rf"(?P<n>{NUM})\s*行(?P<d>\s*/\s*含文档：\d[\d,]*\s*行)?")


def _texts(lines, files):
    zh_pair = f"{lines} 行 / {files} 文件"
    en_pair = f"{lines} lines / {files} files"
    return {
        "row": f"| **源码规模** | {zh_pair}（全站统一口径：生成的数据块不计入；见本页“行数口径”） |",
        "note": (f"- 行数口径：全站历史页统一为 {zh_pair}——现行口径（生成的数据块不计入，自 {SINCE} 起全站统一）"
                 f"下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`" + _growth_zh(lines, files) + "。"
                 "本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除"),
        "scale": (f"- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；"
                  f"全站历史页统一为 {zh_pair}" + _growth_zh(lines, files) + "。"),
        "src_en": (f"- Line count caliber: every history page states the same figure, {en_pair} - "
                   "the current release tree under the site-wide caliber (generated data blocks are not "
                   f"counted; one figure for the whole site since {SINCE}; the number is the fact source "
                   "`docs/data/stats.json`" + _growth_en(lines, files) + "). The per-release figure this page carried was counted with "
                   "the old caliber (generated data blocks included) and has been removed."),
        "src_zh": (f"- 源码行数：Release 正文原句里的行数按旧口径计数（含生成的数据块），已移除；"
                   f"全站历史页统一为 {zh_pair}，口径见上方“源码规模”一栏。"),
        "gen_en": en_pair, "gen_en_nf": f"{lines} lines", "gen_zh": f"{lines} 行",
        "note_en": (f" (site-wide caliber: generated data blocks not counted; one figure for the whole "
                    f"site since {SINCE}, the enumeration of the current release tree in docs/data/stats.json; "
                    "the figure this text originally stated was counted with the old caliber and has been "
                    "replaced)"),
        "note_zh": (f"（全站统一口径：生成的数据块不计入，自 {SINCE} 起全站统一，数字为现行发行树在 "
                    "`docs/data/stats.json` 里的枚举结果；原句中的行数按旧口径计数，已替换）"),
    }


def _growth(lines, files):
    """(+lines, +files) of the current tree against the previous fact source"""
    return int(lines.replace(",", "")) - PREV_LINES, int(files) - PREV_FILES


def _growth_zh(lines, files):
    dl, df = _growth(lines, files)
    return (f"；相对上一版事实源（{PREV_VERSION} 的 {PREV_LINES:,} 行 / {PREV_FILES} 文件），"
            f"{GROWTH_VERSION} 的源码净增 {dl:+,} 行 / {df:+d} 个文件，数字随事实源刷新")


def _growth_en(lines, files):
    dl, df = _growth(lines, files)
    return (f"; against the previous fact source ({PREV_LINES:,} lines / {PREV_FILES} files at "
            f"{PREV_VERSION}) the source of {GROWTH_VERSION} adds {dl:+,} lines in {df:+d} files - "
            f"the figure follows the fact source")


def _generic(line, t, state):
    """Replace a remaining figure inside one line; the note follows the first
    replaced figure of the text (``state[0]`` says whether it was written)."""
    def en(m):
        if m.group("n") == t["_lines"]:
            return m.group(0)
        new = t["gen_en"] if m.group("f") else t["gen_en_nf"]
        if not state[0]:
            state[0] = True
            new += t["note_en"]
        state[1] += 1
        return new

    def zh(m):
        if m.group("n") == t["_lines"]:
            return m.group(0)
        new = t["gen_zh"]
        if not state[0]:
            state[0] = True
            new += t["note_zh"]
        state[1] += 1
        return new

    return GEN_ZH.sub(zh, GEN_EN.sub(en, line))


# ---- the unified statements as an earlier pass wrote them (re-rendered to
# ---- the current wording and figure) --------------------------------------
ANY = r"[\d,]+"
ROW_UNI = re.compile(rf"^\| \*\*源码规模\*\* \| {ANY} 行 / \d+ 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”一节） \|$")
NOTE_UNI = re.compile(rf"^- 行数口径：全站历史页统一为 {ANY} 行 / \d+ 文件（(?:2026-12-26|2026-12-28) 按现行发行树重新枚举，"
                      rf"生成的数据块不计入）。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），"
                      rf"已移除(?P<tail>；上一版：`[^`]+`|；本页是该系列可追溯的最早基线)?。(?P<rest>.*)$")
SCALE_UNI = re.compile(rf"^- \*\*代码规模变化\*\*：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；"
                       rf"全站历史页统一为 {ANY} 行 / \d+ 文件。相对上一版 `([^`]+)`。$")
SRC_EN_UNI = re.compile(rf"^- Line count caliber: every history page states the same figure, {ANY} lines / \d+ files "
                        r"\(re-enumerated on 2026-12-26 from the current release tree; generated data blocks are "
                        r"not counted\)\. The per-release figure this page carried was counted with the old caliber "
                        r"\(generated data blocks included\) and has been removed\.$")
SRC_ZH_UNI = re.compile(rf"^- 源码行数：Release 正文原句里的行数按旧口径计数（含生成的数据块），已移除；"
                        rf"全站历史页统一为 {ANY} 行 / \d+ 文件，口径见上方“源码规模”一栏。$")
ROW_2_0_0 = re.compile(rf"^\| Source \| {ANY} lines / \d+ files \(site-wide caliber, re-enumerated 2026-12-26; "
                       r"generated data blocks excluded\), Apache 2\.0 \|$")
TITLE_NOTE = re.compile(rf"^> 行数口径：本页标题原有的行数按旧口径计数（含生成的数据块），已移除；"
                        rf"全站历史页统一为 {ANY} 行 / \d+ 文件（(?:2026-12-26|2026-12-28) 按现行发行树重新枚举，生成的数据块不计入）。$")
MARK = ("全站统一", "全站历史页统一", "site-wide", "Line count caliber", "行数口径")
OLD_NOTE_EN = (" (site-wide caliber: re-enumerated on 2026-12-26 from the current release tree, generated data "
               "blocks not counted; the figure this text originally stated was counted with the old caliber "
               "and has been replaced)")
OLD_NOTE_ZH = "（全站统一口径：(?:2026-12-26|2026-12-28) 按现行发行树重新枚举，生成的数据块不计入；原句中的行数按旧口径计数，已替换）"


def _refresh_line(l, lines, t):
    """A statement that names the unified caliber keeps its wording and
    gets the current figure."""
    def en(m):
        if m.group("n") == t["_lines"]:
            return m.group(0)
        state = [True, 0]
        return _generic(m.group(0), t, state)

    def zh(m):
        if m.group("n") == t["_lines"]:
            return m.group(0)
        state = [True, 0]
        return _generic(m.group(0), t, state)

    return GEN_ZH.sub(zh, GEN_EN.sub(en, l))


def unify_text(text, lines, files, generic=False):
    """Return (text with the unified figure, number of figures replaced).

    The statement forms (scale row, tree bullet, scale-change bullet, source
    bullet) are always handled.  ``generic=True`` additionally replaces a
    figure left anywhere else by the unified one plus one note per text -
    for a quoted Release body.  Off for hand-written pages: a number followed
    by "行" there may be something else (the size of a generated blob in the
    explanation of the caliber itself)."""
    if generic:
        return _unify(text, lines, files, True)
    return _unify(text, lines, files, False)


def _unify(text, lines, files, generic):
    t = _texts(lines, files)
    t["_lines"] = lines
    out = []
    state = [False, 0]            # note written?, figures replaced
    for l in text.split("\n"):
        # notes as an earlier revision of this module wrote them
        l = l.replace(OLD_NOTE_EN, t["note_en"]).replace(OLD_NOTE_ZH, t["note_zh"])
        l = re.sub(r" \(re-enumerated on (?:2026-12-26|2026-12-28) from the current release tree\)", "", l)
        if ROW.match(l) or ROW_UNI.match(l):
            out.append(t["row"]); state[1] += 1; continue
        m = TREE.match(l)
        if m or NOTE_UNI.match(l):
            tail = (m or NOTE_UNI.match(l)).group(1) or ""
            rest = NOTE_UNI.match(l).group(2) if not m else ""
            if m and "并行推进的分支" in tail:
                rest = ("两者（或各版本之间）是同一时期并行推进的分支，发布先后不等于代码包含关系"
                        "（原句中的规模差异数字已移除）。")
            note = t["note"]
            pm = PREV.search(tail)
            if pm:
                note += f"；上一版：`{pm.group(1)}`"
            elif "最早基线" in tail:
                note += "；本页是该系列可追溯的最早基线"
            out.append(note + "。" + rest); state[1] += 1; continue
        m = SCALE.match(l) or SCALE_UNI.match(l)
        if m:
            out.append(t["scale"] + f"相对上一版 `{m.group(1)}`。"); state[1] += 1; continue
        if SRC_EN.match(l) or SRC_EN_UNI.match(l):
            out.append(t["src_en"]); state[1] += 1; continue
        if SRC_ZH.match(l) or SRC_ZH_UNI.match(l):
            out.append(t["src_zh"]); state[1] += 1; continue
        m = ROW_2_0_0.match(l)
        if m:
            out.append(f"| Source | {t['gen_en']} (site-wide caliber: generated data blocks excluded; "
                       "docs/data/stats.json), Apache 2.0 |"); state[1] += 1; continue
        if TITLE_NOTE.match(l):
            out.append("> " + t["note"][2:] + "。"); state[1] += 1; continue
        if old_figure_lines(l, lines) and any(k in l for k in MARK):
            new = _refresh_line(l, lines, t)
            if new != l:
                state[1] += 1
            out.append(new); continue
        if generic:
            out.append(_generic(l, t, state))
        else:
            out.append(l)
    new = "\n".join(out)
    if state[1]:
        new = new.replace(QUOTE_OLD, QUOTE_NEW).replace(HEAD_EN_OLD, HEAD_EN_NEW)
    return new, state[1]


def refresh_text(text, old_lines, lines, files, old_files=None):
    """A figure that the site stated before the fact source moved: bring it to
    the current one.  Only the previously unified numbers are touched: the
    line figure and, when the file count moved too, the file count."""
    if old_lines == lines:
        return text
    o = re.escape(old_lines)
    text = re.sub(rf"(?<![\d,]){o}(?= 行 / \d+ 文件| lines / \d+ files| 行| lines)",
                  lines, text)
    if old_files and old_files != files:
        text = re.sub(rf"(?<![\d,]){old_files}(?= 个文件| 文件| files)", files, text)
    return text


def old_figure_lines(text, lines):
    """Lines that still carry a figure that differs from the unified one.  A
    line that states the unified figure may discuss other figures (the
    explanation of the caliber itself)."""
    bad = []
    for i, l in enumerate(text.split("\n")):
        if f"{lines} 行" in l or f"{lines} lines" in l:
            continue
        for m in GEN_EN.finditer(l):
            if m.group("n") != lines and not _file_size(m.start(), l):
                bad.append((i + 1, m.group(0)))
        for m in GEN_ZH.finditer(l):
            if m.group("n") != lines and not _file_size(m.start(), l):
                bad.append((i + 1, m.group(0)))
    return bad


def _file_size(pos, line):
    """`file.name` 12,345 lines: the size of one file, not the project."""
    before = line[max(0, pos - 60):pos]
    return re.search(r"`[^`]+\.[A-Za-z0-9]+`\s*$", before) is not None


def main():
    args = sys.argv[1:]
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    if "--root" in args:
        root = args[args.index("--root") + 1]
    apply = "--apply" in args
    lines, files = figure(root)
    for f in [a for a in args if not a.startswith("--") and a != root]:
        text = open(f, encoding="utf-8").read()
        new, n = unify_text(text, lines, files)
        if apply and n:
            open(f, "w", encoding="utf-8").write(new)
        left = old_figure_lines(new, lines)
        print(f"{f}: figures replaced {n}{' (written)' if apply and n else ''}; "
              f"figures differing from {lines} left: {len(left)}")


if __name__ == "__main__":
    main()
