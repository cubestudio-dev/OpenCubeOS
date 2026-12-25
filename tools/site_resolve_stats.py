#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Open Cube OS - resolve the fact placeholders of the facade pages (build step).

WP-11b-fix3.  The facade pages (website/*.html) and the i18n dictionary
quote figures as placeholders - ``{stats.commands}``, ``{stats.lines}``,
``{svc.diag}`` (a per-service L1SVC op count) - instead of spelling
numbers.  app.js resolves them at runtime from ``assets/site-data.js``
(written by tools/update_website.sh from the fact source); this tool does
the same for the DEPLOYED HTML, so a visitor without JavaScript and a
crawler read the figures too.  It runs on the build output (website/out/),
never on the sources: the sources keep their placeholders.

Usage:
  python3 tools/site_resolve_stats.py <deploy-root>      # e.g. website/out
Exit:  0 all placeholders resolved; 2 an unknown key or a placeholder
left over (the build must stop: a deployed "{stats.x}" is a bug).

The numbers read here are the ones the release wrote into
site-data.js; tools/audit/verify_website_facts.sh checks them against
the enumerations after the build.
"""
import json
import os
import re
import sys


def load_stats(out):
    path = os.path.join(out, "assets", "site-data.js")
    text = open(path, encoding="utf-8").read()
    m = re.search(r"stats:\s*\{(.*?)\n\s*\}", text, re.S)
    if not m:
        sys.stderr.write("no stats block in %s\n" % path)
        sys.exit(2)
    body = re.sub(r"(\n\s*)([A-Za-z0-9_]+):", r'\1"\2":', m.group(1))
    body = re.sub(r",\s*$", "", body.strip())
    body = body.split("/*", 1)[0].strip().rstrip(",")
    try:
        stats = json.loads("{" + body + "}")
    except ValueError as e:
        sys.stderr.write("stats block is not JSON in %s: %s\n" % (path, e))
        sys.exit(2)
    svc = {}
    # one line: [["time", 4], ...] - greedy to the closing bracket
    ms = re.search(r"l1svc:\s*(\[.*\])", text)
    if ms:
        for name, n in re.findall(r'\["([a-z0-9]+)",\s*(\d+)\]', ms.group(1)):
            svc[name] = int(n)
    return stats, svc


def main():
    if len(sys.argv) != 2 or not os.path.isdir(sys.argv[1]):
        sys.stderr.write(__doc__)
        return 2
    out = sys.argv[1]
    stats, svc = load_stats(out)
    rc = 0
    total = 0
    keys = set()
    for fn in sorted(os.listdir(out)):
        if not fn.endswith(".html"):
            continue
        path = os.path.join(out, fn)
        html = open(path, encoding="utf-8").read()
        n_before = html

        def sub(m):
            kind, key = m.group(1), m.group(2)
            table = stats if kind == "stats" else svc
            if key not in table:
                return m.group(0)
            keys.add(kind + "." + key)
            return str(table[key])

        html = re.sub(r"\{(stats|svc)\.([A-Za-z0-9_]+)\}", sub, html)
        left = sorted(set(re.findall(r"\{(?:stats|svc)\.[A-Za-z0-9_]+\}", html)))
        done = sum(1 for _ in re.finditer(r"\{(stats|svc)\.", n_before)) - len(
            re.findall(r"\{(?:stats|svc)\.[A-Za-z0-9_]+\}", html))
        total += done
        if left:
            rc = 2
            print("%s: UNRESOLVED %s" % (fn, ", ".join(left)))
        else:
            print("%s: %d placeholder(s) resolved" % (fn, done))
        if html != n_before:
            with open(path, "w", encoding="utf-8") as f:
                f.write(html)
    print("site_resolve_stats: %d placeholder(s) resolved in %s; keys used: %d; %s"
          % (total, out, len(keys), "OK" if rc == 0 else "UNRESOLVED PLACEHOLDERS"))
    return rc


if __name__ == "__main__":
    sys.exit(main())
