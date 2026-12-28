#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Neutral form for traces of the working environment in published text.

Text that leaves the repository (documents, history pages, history data)
carries facts, not the place where the work was done.  This module rewrites
the trace forms of ``tools/audit/internal-env-words.txt`` that occur in text:

  local home paths                -> home-relative (``~/...``)
  the test-host word (zh)         -> "测试环境" ("Windows Sandbox" stays a product name)
  the non-public archive (zh)     -> "非公开归档仓" (私密仓 / 私密镜像)
  the TLS library name            -> the TLS layer
  the early download host         -> ``early-server.invalid``
  internal audit item ids         -> "audit item N" / "审计项 N"
  the session words (zh)          -> "主会话" / "本会话"
  the last-four label             -> "末 4 位" / "last four characters"

The replacement is per line; the Chinese form is used on a line that carries
Chinese characters.  Generators call ``neutralize()`` before they write a page
or a data file, so a regeneration from the sources cannot bring a trace back.

Usage:
  tools/audit/neutralize_boundary.py --check FILE...   counts (exit 1 when found)
  tools/audit/neutralize_boundary.py --apply FILE...   rewrites in place, prints counts
"""
import json
import re
import sys
from collections import defaultdict

CJK = re.compile(r"[\u4e00-\u9fff]")


def _audit(m, zh):
    return ("审计项 " if zh else "audit item ") + m.group("n")


RULES = [
    ("home-workspace-download", re.compile(r"/home/z/projects/OpenCubeOS/download"), lambda m, zh: "~/projects/OpenCubeOS/download"),
    ("home-workspace", re.compile(r"/home/z/projects/OpenCubeOS"), lambda m, zh: "~/projects/OpenCubeOS"),
    ("home-local-download", re.compile(r"/home/z/my-project/download"), lambda m, zh: "~/my-project/download"),
    ("home", re.compile(r"/home/z(?:/[A-Za-z0-9_.-]+)*"), lambda m, zh: "~" + m.group(0)[len("/home/z"):]),
    # the first form of this tool used angle placeholders; outside a code span
    # a reader takes them for an HTML tag, so they are folded into the forms above
    ("legacy-local-download", re.compile(r"<local>/download"), lambda m, zh: "~/my-project/download"),
    ("legacy-local", re.compile(r"<local>"), lambda m, zh: "~"),
    ("legacy-workspace", re.compile(r"<workspace>"), lambda m, zh: "~/projects/OpenCubeOS"),
    ("legacy-early-server", re.compile(r"<early-server>"), lambda m, zh: "early-server.invalid"),
    ("windows-sandbox", re.compile(r"Windows 沙盒"), lambda m, zh: "Windows Sandbox"),
    ("sandbox-era", re.compile(r"沙箱时代"), lambda m, zh: "早期测试"),
    ("sandbox-cn", re.compile(r"沙箱|沙盒"), lambda m, zh: "测试环境"),
    ("private-repo-cn", re.compile(r"私密仓"), lambda m, zh: "非公开归档仓"),
    ("private-mirror-cn", re.compile(r"私密镜像"), lambda m, zh: "非公开归档仓"),
    ("gnutls-verb", re.compile(r"still GnuTLS-resets here"), lambda m, zh: "is still reset at the TLS layer here"),
    ("gnutls-recv", re.compile(r"GnuTLS recv error"), lambda m, zh: "TLS recv error"),
    ("gnutls", re.compile(r"GnuTLS"), lambda m, zh: "TLS 库" if zh else "the TLS stack"),
    ("early-host-url", re.compile(r"https?://helloopencubeos\.space-z\.ai/(?P<p>[A-Za-z0-9_./-]+)"), lambda m, zh: "https://early-server.invalid/" + m.group("p")),
    ("early-host", re.compile(r"helloopencubeos\.space-z\.ai"), lambda m, zh: "early-server.invalid"),
    ("audit-id", re.compile(r"(?<!BUG-)AUD-2[a-z][~-](?P<n>[0-9]+)"), _audit),
    ("main-session", re.compile(r"主 AI "), lambda m, zh: "主会话"),
    ("this-session", re.compile(r"本 AI "), lambda m, zh: "本会话"),
    ("assistant-session", re.compile(r"助手会话"), lambda m, zh: "会话"),
    ("last4", re.compile(r"\blast4\b"), lambda m, zh: "末 4 位" if zh else "last four characters"),
]
ANY = re.compile("|".join("(?:%s)" % p.pattern for _, p, _ in RULES))


def _zh_near(line, m):
    """Chinese form when Chinese characters sit in the clause of the match"""
    window = line[max(0, m.start() - 30):m.start()] + line[m.end():m.end() + 30]
    return bool(CJK.search(window))


def neutralize_line(line, counts):
    if not ANY.search(line):
        return line
    for name, pat, fn in RULES:
        def rep(m, fn=fn, name=name):
            counts[name] += 1
            return fn(m, _zh_near(line, m))
        line = pat.sub(rep, line)
    return line


def neutralize(text):
    """returns (text, counts)"""
    counts = defaultdict(int)
    return "\n".join(neutralize_line(l, counts) for l in text.split("\n")), dict(counts)


def neutralize_json(obj):
    """every string of a loaded JSON document"""
    if isinstance(obj, dict):
        return {k: neutralize_json(v) for k, v in obj.items()}
    if isinstance(obj, list):
        return [neutralize_json(v) for v in obj]
    if isinstance(obj, str):
        return neutralize(obj)[0]
    return obj


def main(argv):
    if len(argv) < 2 or argv[1] not in ("--check", "--apply"):
        sys.stdout.write(__doc__)
        return 0
    apply, rc = argv[1] == "--apply", 0
    total = defaultdict(int)
    for f in argv[2:]:
        text = open(f, encoding="utf-8").read()
        new, counts = neutralize(text)
        n = sum(counts.values())
        rc = rc or (1 if n else 0)
        for k, v in counts.items():
            total[k] += v
        print(f"{f}: {n} replacement(s) {'applied' if apply else 'pending'}"
              + (" " + json.dumps(counts, ensure_ascii=False, sort_keys=True) if counts else ""))
        if apply and n:
            open(f, "w", encoding="utf-8").write(new)
    print("total:", sum(total.values()), json.dumps(total, ensure_ascii=False, sort_keys=True))
    return rc


if __name__ == "__main__":
    sys.exit(main(sys.argv))
