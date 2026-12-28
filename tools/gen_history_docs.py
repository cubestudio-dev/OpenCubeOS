#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Regenerate the Docs history section: ONE PAGE PER RELEASE.

The Docs history section must cover every release, not just the archaeology
that still has ISOs to boot. This tool turns the GitHub Releases API response
into one Markdown page per release.

    curl -sS --config <(printf 'header = "Authorization: token %s"\n' "$T") \
      'https://api.github.com/repos/cubestudio-dev/OpenCubeOS/releases?per_page=100&page=1' \
      -o releases.json
    (the header goes in a curl config read from a pipe, not in a -H argument:
    a command-line argument is visible to every process of the host)
    python3 tools/gen_history_docs.py releases.json

Three mechanical transformations only (the third one is the line-count caliber
of WP-11b-fix4):

  * headings are demoted to h3 so they nest under the page's own h1;
  * angle brackets outside code are escaped to HTML entities, because a
    release body like "boot-time partition scan (<disk>pN)" is otherwise
    parsed as a Vue/HTML tag and fails the build. Bodies containing
    "{{ ... }}" would be evaluated as interpolations, same reason.
  * the line-count caliber (WP-11b-fix4, tools/history_line_caliber.py): a
    per-release source-line figure is replaced by the site-wide figure
    the current figure of docs/data/stats.json (196,521 lines / 898 files at
    3.0.0-WP-11b-realtek-wired-nic-fix5), and the line says so.

Apart from those three, bodies are copied VERBATIM. If a release body is empty
the page says so.
No screenshots are invented for releases whose ISOs are gone.
"""
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from history_line_caliber import figure, unify_text   # noqa: E402  (WP-11b-fix4)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools", "audit"))
from neutralize_boundary import neutralize   # noqa: E402  (WP-11b-fix5)

# Pages that already exist as hand-written deep pages (archaeology + the
# first public release); the generator must not overwrite them.
EXISTING = {'WP-01', 'WP-02', 'WP-03', 'WP-04', 'WP-05', 'WP-06', 'WP-07', 'WP-08a'}


def slug(tag):
    s = tag[1:] if tag.startswith('v') else tag
    return re.sub(r'[^a-z0-9]+', '-', s.lower()).strip('-')


def esc(text):
    """VitePress evaluates {{ }} as Vue interpolation."""
    return text.replace('{{', '&#123;&#123;').replace('}}', '&#125;&#125;')


def escape_angle_outside_code(text):
    out, fence = [], False
    for line in text.split('\n'):
        if line.startswith('```') or line.startswith('~~~'):
            fence = not fence
            out.append(line)
            continue
        if fence:
            out.append(line)
            continue
        # the blockquote markers of a line are Markdown, not text: they are
        # not escaped (a quoted Release body keeps its quote lines - until
        # WP-11b-fix4 they came out as a literal "&gt;").  A line without a
        # marker has none: `re.match` returns None there (until the closing
        # of WP-11b-fix4 the function raised on every such line).
        m = re.match(r'^((?:> ?)+)', line)
        quote = m.group(0) if m else ''
        parts = re.split(r'(`[^`]*`)', line[len(quote):])
        for i, p in enumerate(parts):
            if p.startswith('`') and p.endswith('`') and len(p) >= 2:
                continue
            parts[i] = p.replace('<', '&lt;').replace('>', '&gt;')
        out.append(quote + ''.join(parts))
    return '\n'.join(out)


def demote(body):
    out, fence = [], False
    for line in body.split('\n'):
        if line.startswith('```'):
            fence = not fence
        if not fence and re.match(r'^#{1,2}\s+', line):
            line = '### ' + re.sub(r'^#{1,2}\s+', '', line)
        out.append(line)
    return '\n'.join(out)


def interfaces(body):
    """Lines of the body that actually mention interfaces - no invention."""
    if not body:
        return []
    hits = []
    for line in body.split('\n'):
        l = line.strip()
        if l and re.search(r'(ext(ension)?\s+interface|L1\s+interface|interface[s]?\s*\(items?|新增接口)', l, re.I):
            hits.append(re.sub(r'^[-*]\s*', '', l))
    return hits[:12]


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else 'releases.json'
    out_dir = sys.argv[2] if len(sys.argv) > 2 else 'docs/history'
    rels = json.load(open(src, encoding='utf-8'))
    os.makedirs(out_dir, exist_ok=True)

    n = 0
    for r in sorted(rels, key=lambda x: (x.get('published_at') or '')):
        tag = r['tag_name']
        if tag in EXISTING:
            continue
        date = (r.get('published_at') or '')[:10]
        title = r.get('name') or tag
        url = f'https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/{tag}'
        body = (r.get('body') or '').strip()
        body, _replaced = unify_text(body, generic=True, *figure(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))   # one line-count caliber site-wide
        body, _traces = neutralize(body)   # traces of the working environment never reach a page
        ifaces = interfaces(body)
        assets = r.get('assets') or []

        L = ['---', f'title: {json.dumps(tag + " — " + title, ensure_ascii=False)}', '---', '']
        L += [f'# {tag}: {esc(title)}', '']
        L += ['| | |', '|---|---|',
              f'| **Version** | `{tag}` |', f'| **Date** | {date} |',
              f'| **Release** | {url} |']
        if assets:
            L.append(f'| **Assets** | {len(assets)} |')
        L += ['',
              '> 本页正文直接取自该 GitHub Release 的原始 body，未做改写。'
              '源码事实细节请点上方 Release 链接查看附件与讨论。', '',
              '## Release notes', '']
        L.append(escape_angle_outside_code(esc(demote(body))) if body
                 else '*(this release has an empty body)*')
        L += ['', '## 扩展接口', '']
        if ifaces:
            L.append('该 Release 的原始正文中提到了以下接口相关内容：')
            L.append('')
            L += ['- ' + esc(h) for h in ifaces]
        else:
            L.append('该 Release 的原始正文未提及新增扩展接口。')
        L.append('')
        if assets:
            L += ['## Assets', '']
            L += [f"- `{a['name']}` — {a['size']:,} B" for a in assets]
            L.append('')
        L += ['---', '', '[← 返回历史大区索引](./index)']

        open(os.path.join(out_dir, slug(tag) + '.md'), 'w', encoding='utf-8').write('\n'.join(L) + '\n')
        n += 1
    print(f'generated {n} pages into {out_dir}')


if __name__ == '__main__':
    main()
