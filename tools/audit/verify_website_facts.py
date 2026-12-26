#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Open Cube OS - fact verifier for the website and the docs (WP-11b-fix3).

The wrapper is tools/audit/verify_website_facts.sh; it rebuilds the fact
source (tools/audit/build_fact_source.sh) and calls this script.

Every figure the project shows to the outside is derived here from its fact
source, never typed in: a surface (a page, a dictionary string, a data
file) is scanned for number-bearing phrases ("327 commands", "316
programs", "239 numbered ops", "8 hidden", "build 660", a version string)
and each phrase is checked against the fact source.  A number that
disagrees with its fact is a FAIL unless an entry in
tools/audit/website_facts_allow.json allows it with a reason (a dated
record, the v1.0.0 baseline, a quote of an older Release).  Numbers below
``SMALL`` cannot be told from an ordinary count ("three commands were
run") and are ignored unless they are one of the known stale values.

Checks:
  A  website/assets/site-data.js  stats block and L1SVC list == fact source
  B  version / build: Makefile, update.json, site-data, README, docs index
  C  facade sources (website/*.html, i18n.js, app.js, style-free) phrases
  D  built site (website/out, when present): no leftover placeholder, the
     facade numbers, the footer build
  E  Markdown surfaces EN + zh (root documents, docs index, manual, dev,
     arch, l1, release handbook, the generated mirrors)
  F  history: the generated files are current, every sidebar link and
     history URL resolves, every published Release has its row
  G  dictionary and command pages against the enumeration
  H  (``--online BASE``) the deployed site: the pages, the four assets
     (HTTP 200 and the API digest), the ISO hash loop, no old-version text

Output: PASS/FAIL lines and a reconciliation table (Markdown) under
``evidence/<package>/website/`` (default ``evidence/website-facts/``).
Exit: 0 all pass; 2 any FAIL.

Usage: verify_website_facts.py --root DIR [--out-dir DIR] [--no-build]
          [--facts FILE] [--online BASE-URL]
"""
import argparse
import json
import os
import re
import subprocess
import sys
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SMALL = 100     # a count below this is an ordinary local count, not a surface claim (small stale values sit in STALE)
VER_RE = re.compile(r"3\.0\.0-WP-[A-Za-z0-9][A-Za-z0-9._-]*[A-Za-z0-9]")
# stale values seen in the tree before WP-11b-fix3 (detector only; a stale
# value is flagged even when it is below SMALL)
STALE = {
    "commands": {251, 285, 296, 303, 311, 312, 313, 326, 336, 233},
    "programs": {274, 275, 284, 300, 301, 314, 292},
    "builtins": {11, 19},
    "hidden": {8, 9, 93},
    "ops": {158, 190, 208, 221, 223, 245},
    "drivers": {15, 16, 38},
    "syscalls": {53},
}
F = {}          # fact source
PER_SERVICE_BAD = []
RES = []        # (check, ok, detail)
TABLE = []      # reconciliation rows


def fact(key):
    c, a = F["commands"], F["abi"]
    return {"commands": c["total"], "programs": c["ring3_total"], "builtins": c["builtin_words"],
            "hidden": c["hidden"], "notbuilt": c["not_built"], "ops": a["l1svc_ops"],
            "syscalls": a["syscalls"], "drivers": F["drivers"]["legacy_oc_drv_decl"],
            "driver_framework": F["drivers"]["framework_oc_drvi_decl"],
            "families": F["drivers"]["family_count"], "services": F["services"]["oc_svc_decl"],
            "files": int(F.get("_stats_files", 0)), "lines": F.get("_stats_lines", ""),
            "l1svc_wrapped": c["l1svc_wrapped"], "flat": c["ring3_flat"], "appdirs": c["ring3_app_dir"],
            "lines_n": int(str(F.get("_stats_lines", "0")).replace(",", "")),
            "svc_folders": F.get("_svc_folders", 0)}[key]


BY = {}      # service -> numbered ops (docs/data/interfaces.json)


def mask_per_service(t):
    """Per-service counts are their own fact: <svc> (N ops) and NAME N lists.
    Valid ones are masked (so the total-ops pattern does not see them), stale
    ones are marked for the table."""
    global PER_SERVICE_BAD
    PER_SERVICE_BAD = []
    names = {"time": "TIME", "fs": "FS", "block": "BLOCK", "nic": "NIC", "snd": "SND", "ota": "OTA",
             "power": "POWER", "display": "DISPLAY", "input": "INPUT", "camera": "CAMERA", "usb": "USB",
             "net": "NET", "crypto": "CRYPTO", "health": "HEALTH", "klog": "KLOG", "watchdog": "WATCHDOG",
             "l1": "L1", "diag": "DIAG", "tui": "TUI", "ocembed": "OCIRE"}
    rev = {v: k for k, v in names.items()}

    def svc_pair(m):
        if m.lastindex == 1:                 # the two diag-only patterns carry the count in group 1
            svc, n = "diag", int(m.group(1))
        else:
            svc, n = m.group(1).lower(), int(m.group(2))
        if BY.get(svc) == n:
            return " (service) "
        PER_SERVICE_BAD.append((svc, n, BY.get(svc)))
        return " (service) "

    for pat in (r"services/([a-z0-9]+)\s*\(\s*(\d+)\s+ops\)",
                r"\(([a-z0-9]+)\)\s*\(\s*(\d+)\s+ops\)",
                r"Cat \"([a-z0-9]+)\" \((\d+) ops\)",
                r"\bthe ([a-z0-9]+) service'?s? (\d+) ops\b",
                r"\bL1SVC ([a-z0-9]+) category'?s? (\d+) ops\b",
                r"\b([a-z0-9]+) 服务的 (\d+) 个操作",
                r"\bdiag\b[^.\n]{0,30}?\((\d+) (?:ops|个 op)\)",
                r"category's hidden depth \((\d+) ops\)",
                r"services/diag[ \t]*\n+(?:[ \t]*\n)*(\d+) ops",
                r"services/diag[ \t]*\n+(?:[ \t]*\n)*(\d+) 个 op",
                r"类别[^.\n]{0,20}?（(\d+) 个 op）"):
        t = re.sub(pat, svc_pair, t)

    def name_pair(m):
        svc, n = rev.get(m.group(1), ""), int(m.group(2))
        if BY.get(svc) == n:
            return "%s N " % m.group(1)
        PER_SERVICE_BAD.append((svc, n, BY.get(svc)))
        return "%s N " % m.group(1)

    # a NAME N list item (TIME 4, FS 6 ... / DIAG 39 = ...) - not "OCIRE 16 KiB"
    t = re.sub(r"\b(%s) (\d+)(?=[ \t]*[,、=)])" % "|".join(sorted(names.values(), key=len, reverse=True)),
               name_pair, t)
    return t


def result(check, ok, detail):
    RES.append((check, ok, detail))
    print("  %s  %s%s" % ("PASS" if ok else "FAIL", check, "" if ok else " - " + detail))


def row(surface, claim, found, expected, ok, note=""):
    TABLE.append((surface, claim, found, expected, "PASS" if ok else "FAIL", note))


# phrase patterns: (claim, regex, fact key, group no., optional ZH)
PATTERNS = [
    ("commands", r"(\d[\d,]*)[ \t]+(?:distinct[ \t]+|registered[ \t]+|listed[ \t]+|shell[ \t]+|available[ \t]+)?commands\b", "commands"),
    ("commands", r"(\d[\d,]*)\s*条(?:\s*Shell)?\s*命令", "commands"),
    ("flat", r"(\d+)[ \t]+(?:flat|single-file)[ \t]+(?:ring-3[ \t]+)?(?:programs|probes)", "flat"),
    ("flat", r"(\d+)\s*个?平坦(?:单文件)?程序", "flat"),
    ("appdirs", r"(\d+)[ \t]+(?:folder apps|app folders|directory apps)", "appdirs"),
    ("appdirs", r"(\d+)\s*个(?:程序)?目录", "appdirs"),
    ("svc_folders", r"(\d+)[ \t]+service families", "svc_folders"),
    ("svc_folders", r"(\d+)\s*个服务家族", "svc_folders"),
    ("programs", r"(\d[\d,]*)[ \t]+(?:registered[ \t]+|registry[ \t]+|ring-3[ \t]+|gzip-embedded[ \t]+|embedded[ \t]+|gzip'd[ \t]+|gzip\'d[ \t]+|listed[ \t]+|merged[ \t]+)?programs\b", "programs"),
    ("programs", r"(\d[\d,]*)\s*个(?:已注册|注册表)?(?:ring-3\s*)?(?:gzip\s*(?:压缩|内嵌)\s*)?程序(?!头)", "programs"),
    ("programs", r"(\d[\d,]*)\s*(?:个|条目)?\s*(?:-entry|-项)\s*(?:program registry|的程序注册表)", "programs"),
    ("builtins", r"(\d+)[ \t]+ush[ \t]+built-?ins", "builtins"),
    ("builtins", r"(\d+)\s*个\s*ush\s*内建", "builtins"),
    ("hidden", r"(\d+)[ \t]+(?:entries[ \t]+)?hidden\b", "hidden"),
    ("hidden", r"(\d+)\s*个?隐藏", "hidden"),
    ("ops", r"(\d+)[ \t]+(?:numbered[ \t]+|L1SVC[ \t]+|service[ \t]+|ring-3[ \t]+)?ops\b", "ops"),
    ("ops", r"(\d+)[ \t]+(?:service[ \t]+)?operations?[ \t]+return", "ops"),
    ("ops", r"(\d+)\s*(?:个)?(?:编号\s*)?(?:L1SVC\s*)?(?:op|op\b|操作)", "ops"),
    ("drivers", r"(\d+)[ \t]+drivers\b", "drivers"),
    ("drivers", r"(\d+)\s*个?\s*驱动(?!槽)", "drivers"),
    ("syscalls", r"(\d+)[ \t]+syscalls\b", "syscalls"),
    ("lines", r"([\d,]+)[ \t]+lines (?:of original C/assembly )?across[ \t]+(\d+)[ \t]+files", "lines"),
    ("lines", r"([\d,]+)[ \t]+lines", "lines"),      # a PROJECT total only: see the 100000 floor in scan()
    ("services", r"(\d+)[ \t]+(?:service[ \t]+|L1SVC[ \t]+)?(?:categories|families)\b", "services"),
]
ALLOW = []


def allowed(rel, claim, number, text):
    for a in ALLOW:
        if a["file"] and not re.search(a["file"], rel):
            continue
        if a["claim"] != claim:
            continue
        if int(a["number"]) != number:
            continue
        if a.get("context") and not re.search(a["context"], text):
            continue
        return a["reason"]
    return None


def scan(rel, text, lang, strip_code=True):
    """Scan one surface; code blocks are stripped (they quote real output)."""
    hits = {}
    if strip_code:
        t = re.sub(r"```.*?```", " ", text, flags=re.S)
        t = re.sub(r"`[^`\n]*`", " ", t)
    else:
        t = text
    t = re.sub(r"<!--.*?-->", " ", t, flags=re.S)
    global PER_SERVICE_BAD
    PER_SERVICE_BAD = []
    t = mask_per_service(t)
    for svc, n, want in PER_SERVICE_BAD:
        hits.setdefault("svcops!:", set()).add((n, None, svc, want))
    for claim, pat, key in PATTERNS:
        for m in re.finditer(pat, t):
            n = int(m.group(1).replace(",", ""))
            if key == "lines" and n == fact("lines_n"):
                hits.setdefault(key, set()).add(n)
                continue
            if key == "lines" and n < 100000 and m.lastindex != 2:
                continue                  # a file's own line count, not the project total
            if key == "lines" and m.lastindex == 2 and int(m.group(2)) != fact("files"):
                hits.setdefault(key + "!:", set()).add((n, None, t.count("\n", 0, m.start()) + 1))
                continue
            if n == fact(key):
                hits.setdefault(key, set()).add(n)
                continue
            if n < SMALL and n not in STALE.get(key, set()):
                continue                      # an ordinary count ("the 3 commands below")
            # the reason context is looked for near the figure, not anywhere on the page
            why = allowed(rel, key, n, t[max(0, m.start() - 240):m.end() + 240])
            line = t.count("\n", 0, m.start()) + 1
            hits.setdefault(key + "!:", set()).add((n, why, line))
    return hits


def scan_report(rel, text, lang):
    hits = scan(rel, text, lang)
    for key in sorted(k for k in hits if not k.endswith("!:")):
        row(rel, "%s stated" % key, ", ".join(str(x) for x in sorted(hits[key])) if hits[key] else "-",
            str(fact(key)), True)
    bad = [k for k in hits if k.endswith("!:") and k != "svcops!:"]
    for (n, why, svc, want) in sorted(hits.get("svcops!:", set())):
        row(rel, "ops of service %s" % svc, str(n), str(want), False)
    if "svcops!:" in hits:
        bad_ = True
    for key in sorted(bad):
        for n, why, line in sorted(hits[key]):
            base = key[:-2]
            if why:
                row(rel, "%s (allowed)" % base, str(n), str(fact(base)), True, why)
            else:
                row(rel, "%s" % base, str(n), str(fact(base)), False, "line ~%d" % line)
    return bool(hits.get("svcops!:")) or any(why is None for k in bad for (n, why, line) in hits[k])


def read(rel):
    return open(os.path.join(ROOT, rel), encoding="utf-8").read()


def main():
    global F, ALLOW, ROOT
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=ROOT)
    ap.add_argument("--facts", default=None)
    ap.add_argument("--out-dir", default=None)
    ap.add_argument("--online", default=None)
    ap.add_argument("--history", action="store_true", help="also run the history generators in --check mode")
    a = ap.parse_args()
    ROOT = a.root
    facts_path = a.facts or os.path.join(ROOT, "build/fact-source.json")
    F = json.load(open(facts_path, encoding="utf-8"))
    stats = json.load(open(os.path.join(ROOT, "docs/data/stats.json"), encoding="utf-8"))
    # The fact source of the line count is itself a generated file, so it can
    # be stale against the tree - and every surface quoting the old total would
    # then agree with it for the wrong reason (WP-11b-fix3: the scheduler
    # self-test landed after the last `make api-docs`, and every hand-written
    # figure matched the stale file instead of the tree).  The enumeration is
    # recomputed here: a stale stats.json fails the gate (section S) and the
    # checks below use the tree's numbers, not the file's.
    stale = None
    gen = os.path.join(ROOT, "tools/gen_api_docs.py")
    if os.path.exists(gen):
        import importlib.util
        spec = importlib.util.spec_from_file_location("gen_api_docs", gen)
        try:
            g = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(g)
            g.ROOT = ROOT
            now = g.extract_stats()
            stale = ((int(stats["total_lines"]), int(stats["total_files"]))
                     != (now["total_lines"], now["total_files"]))
            F["_stats_files"] = now["total_files"]
            F["_stats_lines"] = format(now["total_lines"], ",")
        except Exception as e:                       # never hide a figure behind a broken import
            stale = "generator failed: %s" % e
    if stale is None or isinstance(stale, str):
        F["_stats_files"] = int(stats["total_files"])
        F["_stats_lines"] = format(int(stats["total_lines"]), ",")
    allow_path = os.path.join(ROOT, "tools/audit/website_facts_allow.json")
    ALLOW = json.load(open(allow_path, encoding="utf-8")) if os.path.exists(allow_path) else []
    IF = json.load(open(os.path.join(ROOT, "docs/data/interfaces.json"), encoding="utf-8"))
    global BY
    BY = IF["l1svc_ops_by_service"]
    F["_svc_folders"] = sum(1 for d in os.listdir(os.path.join(ROOT, "ocos/services"))
                            if os.path.isdir(os.path.join(ROOT, "ocos/services", d)))
    fails = 0

    def up_version():
        return json.load(open(os.path.join(ROOT, "website/update.json"), encoding="utf-8"))

    # ---- A. site-data.js
    print("=== A. website/assets/site-data.js")
    sd = read("website/assets/site-data.js")
    m = re.search(r"stats:\s*\{(.*?)\n\s*\}", sd, re.S)
    exp = {"commands": fact("commands"), "programs": fact("programs"), "builtins": fact("builtins"),
           "hidden": fact("hidden"), "notBuilt": fact("notbuilt"), "appDirs": F["commands"]["ring3_app_dir"],
           "flatC": F["commands"]["ring3_flat_c"], "flatAsm": F["commands"]["ring3_flat_asm"],
           "services": fact("services"), "interfaces": fact("ops"), "syscalls": fact("syscalls"),
           "drivers": fact("drivers"), "driverFamilies": F["drivers"]["family_count"],
           "driverFramework": fact("driver_framework"), "files": int(F["_stats_files"]),
           "lines": str(F["_stats_lines"])}
    if not m:
        result("A site-data stats block present", False, "no stats block")
    else:
        got = dict(re.findall(r"\n\s*([A-Za-z0-9_]+):\s*(\"[^\"]*\"|[^,\n]+),?", m.group(1)))
        got = {k: (v.strip('"') if v.startswith('"') else int(v)) for k, v in got.items()}
        for k in sorted(exp):
            row("site-data.js stats", k, str(got.get(k)), str(exp[k]), got.get(k) == exp[k])
        result("A stats block == fact source (%d keys)" % len(exp), all(got.get(k) == exp[k] for k in exp),
               "differs: %s" % [k for k in exp if got.get(k) != exp[k]])
    l1 = re.search(r"l1svc:\s*(\[.*\])", sd)
    l1d = dict((n, int(v)) for n, v in re.findall(r'\["([a-z0-9]+)",\s*(\d+)\]', l1.group(1))) if l1 else {}
    ok = l1d == IF["l1svc_ops_by_service"]
    row("site-data.js l1svc", "per-service op counts", str(sorted(l1d.items())), "interfaces.json", ok)
    result("A l1svc list == docs/data/interfaces.json (%d services, sum %d)" % (len(l1d), sum(l1d.values())),
           ok and sum(l1d.values()) == fact("ops"), "differs")

    # ---- B. version / build
    print("=== B. version and build")
    upd = up_version()
    mk = re.search(r"^OC_RELEASE_VERSION[ \t]*[?:]?=[ \t]*(\S+)", read("Makefile"), re.M)
    mkv = mk.group(1) if mk else ""
    sdv = re.search(r"^\s*version:\s*\"([^\"]+)\"", sd, re.M)
    sdv = sdv.group(1) if sdv else ""
    sdb = re.search(r"^\s*build:\s*(\d+)", sd, re.M)
    sdb = int(sdb.group(1)) if sdb else 0
    # The build number is derived at the RELEASE commit of the version - the
    # commit the tag v<version> points at - not at HEAD: the commits that
    # close a release follow its tag, and their count is not the release's.
    # In a checkout that has no such tag HEAD is used, and the row says so.
    basis = "v%s" % upd.get("version", "")
    has_tag = subprocess.run(["git", "-C", ROOT, "rev-parse", "--verify", "--quiet", basis + "^{commit}"],
                             capture_output=True, text=True).stdout.strip()
    if not has_tag:
        basis = "HEAD"
    count = int(subprocess.run(["git", "-C", ROOT, "rev-list", "--count", basis], capture_output=True, text=True).stdout)
    off = int(re.search(r"^OC_KERNEL_BUILD_OFFSET[ \t]*[?:]?=[ \t]*(\d+)", read("Makefile"), re.M).group(1))
    derived = count + off
    readme = re.search(VER_RE, read("README.md"))
    docsidx = re.search(VER_RE, read("docs/index.md"))
    readme_has = upd.get("version", "x") in read("README.md")
    docsidx_has = upd.get("version", "x") in read("docs/index.md")
    for name, v in (("Makefile OC_RELEASE_VERSION", mkv), ("website/update.json version", upd.get("version")),
                    ("site-data.js version", sdv), ("README.md mentions the version", "yes" if readme_has else "no")):
        row("version", name, v, upd.get("version") if not name.endswith("mentions the version") else "yes",
            v == (upd.get("version") if not name.endswith("mentions the version") else "yes"))
    result("B one version everywhere (Makefile, update.json, site-data) and README states it",
           len({mkv, upd.get("version"), sdv}) == 1 and readme_has,
           "versions differ or the current version is missing from README.md")
    row("build", "update.json build", str(upd.get("build")), str(derived), upd.get("build") == derived)
    row("build", "site-data.js build", str(sdb), str(derived), sdb == derived)
    row("build", "git rev-list --count %s + offset" % basis, "%d + %d = %d" % (count, off, derived), "the derivation",
         True, "> 660 required for WP-11b-fix3: %s" % ("yes" if derived > 660 else "NO"))
    result("B update.json build == site-data build == derived build (%d)" % derived,
           upd.get("build") == derived == sdb, "differs")

    # ---- C. facade sources
    print("=== C. facade sources (website/*.html, assets/i18n.js)")
    bad = False
    for fn in sorted(os.listdir(os.path.join(ROOT, "website"))):
        if not fn.endswith(".html"):
            continue
        rel = "website/" + fn
        bad |= scan_report(rel, read(rel), "en")
    # i18n strings are scanned one value at a time (html-escaped entities are not phrases)
    i18n = read("website/assets/i18n.js")
    for lang in ("en", "zh"):
        for v in re.findall(r":\s*\"((?:[^\"\\]|\\.)*)\"", i18n):
            try:
                s = json.loads('"' + v + '"')
            except ValueError:
                continue
            bad |= scan_report("website/assets/i18n.js[%s]" % lang, s.replace("&lt;", "<").replace("&gt;", ">").replace("&middot;", "·"), lang)
    result("C facade phrases", not bad, "see the reconciliation table")

    # ---- D. built site
    print("=== D. built site (website/out)")
    out = os.path.join(ROOT, "website/out")
    if not os.path.isdir(out):
        print("  (no build output: skipped)")
    else:
        bad = False
        left = []
        for fn in sorted(os.listdir(out)):
            if not fn.endswith(".html"):
                continue
            h = open(os.path.join(out, fn), encoding="utf-8").read()
            if re.search(r"\{(?:stats|svc)\.[A-Za-z0-9_]+\}", h):
                left.append(fn)
            bad |= scan_report("website/out/" + fn, h, "en")
        result("D no unresolved {stats.*}/{svc.*} placeholder", not left, str(left))
        ok = read("website/out/assets/site-data.js") == sd
        result("D out/assets/site-data.js == the source", ok, "differs (rebuild)")
        idx = open(os.path.join(out, "index.html"), encoding="utf-8").read()
        want = ["data-count=\"%d\">%d" % (fact("commands"), fact("commands"))]
        result("D index.html stat strip carries the fact numbers", all(w in idx for w in want), "missing")
        result("D facade phrases in the build", not bad, "see the table")

    # ---- E. Markdown surfaces
    print("=== E. Markdown surfaces (EN + zh)")
    md = []
    for d, pat in (("docs", r"\.md$"), ("docs/zh", r"\.md$"), ("docs/manual", r"\.md$"), ("docs/zh/manual", r"\.md$"),
                   ("docs/dev", r"\.md$"), ("docs/zh/dev", r"\.md$"), ("docs/arch", r"\.md$"), ("docs/zh/arch", r"\.md$"),
                   ("docs/l1", r"\.md$"), ("docs/zh/l1", r"\.md$"), ("docs/release", r"\.md$"), ("docs/zh/release", r"\.md$"),
                   ("docs/root", r"\.md$"), ("docs/zh/root", r"\.md$"), ("docs/manual/commands", r"index\.md$"),
                   ("docs/zh/manual/commands", r"index\.md$"), ("docs/manual/dictionary", r"index\.md$"),
                   ("docs/zh/manual/dictionary", r"index\.md$"), (".", r"^(README|ARCHITECTURE|FAQ|MANIFEST|BUILDING|CONTRIBUTING|INTERFACES)\.md$")):
        p = os.path.join(ROOT, d)
        if not os.path.isdir(p):
            continue
        for fn in sorted(os.listdir(p)):
            if re.search(pat, fn) and not any(x in fn for x in ("presentation-consistency-ledger", "3.0.0-",
                                                                "KNOWN_ISSUES", "wp04-l1-migration")):
                md.append(os.path.join(d, fn).replace("./", "", 1))
    bad = False
    for rel in md:
        lang = "zh" if "/zh/" in rel else "en"
        bad |= scan_report(rel, read(rel), lang)
    result("E Markdown phrases on %d surfaces" % len(md), not bad, "see the table")

    # ---- F. history
    print("=== F. history surfaces")
    for tool in ("tools/gen_manifest.py", "tools/gen_history_index.py", "tools/gen_history_data.py"):
        r = subprocess.run([sys.executable, os.path.join(ROOT, tool), "--root", ROOT, "--check"], capture_output=True, text=True)
        result("F %s --check" % tool, r.returncode == 0, (r.stdout + r.stderr).strip()[:160])
    rel_idx = json.load(open(os.path.join(ROOT, "docs/data/releases.json"), encoding="utf-8"))
    side = read("website/docs-src/.vitepress/history-sidebar.mts")
    links = set(re.findall(r"link:\s*\"(/[^\"\s]+)\"", side))
    missing = []
    for l in links:
        if l.rstrip("/") in ("", "/history", "/zh/history"):
            continue
        parts = l.strip("/").split("/")
        if parts[0] == "zh":
            cand = "docs/zh/" + "/".join(parts[1:-1] + [parts[-1] + ".md"])
        else:
            cand = "docs/" + "/".join(parts[:-1] + [parts[-1] + ".md"])
        if not os.path.exists(os.path.join(ROOT, cand)):
            missing.append(l)
    result("F every Docs sidebar history link has a page (%d links)" % len(links), not missing, str(missing[:6]))
    hd = json.loads(subprocess.run(["node", "-e", "const fs=require('fs'),vm=require('vm');const c={window:{}};"
                                    "vm.createContext(c);vm.runInContext(fs.readFileSync(process.argv[1],'utf8'),c);"
                                    "console.log(JSON.stringify(c.window.OC_HISTORY))", os.path.join(ROOT, "website/assets/history-data.js")],
                                   capture_output=True, text=True).stdout or "[]")
    urls = {r["html_url"] for r in rel_idx["releases"]} | {"https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-NAK"}
    stray = [h["url"] for h in hd if h.get("url") and h["url"] not in urls]
    result("F every history URL is a Release in docs/data/releases.json (%d rows)" % len(hd), not stray, str(stray[:4]))
    oldest = rel_idx["releases"][0]
    result("F first history row == update.json version", bool(hd) and hd[0]["version"] == upd.get("version"),
           "%s vs %s" % (hd[0]["version"] if hd else "-", upd.get("version")))

    # ---- G. dictionary and command pages
    print("=== G. dictionary and command pages against the enumeration")
    import glob
    names = {c["name"] for c in json.load(open(os.path.join(ROOT, "docs/data/commands.json"), encoding="utf-8"))["commands"]}
    for sub in ("docs/manual/dictionary", "docs/zh/manual/dictionary"):
        ents = set()
        for f in glob.glob(os.path.join(ROOT, sub, "*.md")):
            if f.endswith("index.md"):
                continue
            ents |= set(re.findall(r"^### ([a-z0-9_][a-z0-9_.-]*)\s*$", open(f, encoding="utf-8").read(), re.M))
        row(sub, "entries == enumeration", "%d (missing %d, extra %d)" % (len(ents), len(names - ents), len(ents - names)),
            len(names), ents == names, "regenerate with tools/docs/cap_examples.py + tools/docs/gen_dictionary.py")
    slug = lambda n: re.sub(r"[^a-z0-9]+", "-", n.lower()).strip("-")
    for sub in ("docs/manual/commands", "docs/zh/manual/commands"):
        pg = {os.path.basename(f)[:-3] for f in glob.glob(os.path.join(ROOT, sub, "*.md"))} - {"index"}
        want = {n.replace(".", "-") for n in names}
        row(sub, "pages == enumeration (+ the marked tui* pages)", "%d pages" % len(pg),
            "%d built + 9 tui*" % len(want), want <= pg, "missing: %s" % sorted(want - pg)[:5])

    # ---- H. online
    if a.online:
        print("=== H. online (%s)" % a.online)

        def get(path):
            req = urllib.request.Request(a.online.rstrip("/") + path, headers={"User-Agent": "ocos-verify"})
            try:
                with urllib.request.urlopen(req, timeout=60) as r:
                    return r.status, r.read()
            except Exception as e:
                return 0, str(e).encode()

        # The five facade pages take their figures and their version from
        # assets/site-data.js at run time, so the version string is not in
        # their HTML (WP-11b-fix3); they must reference the data file.  The
        # docs pages are static and must carry the version string themselves.
        FACADE = ("", "download.html", "architecture.html", "history.html", "about.html")
        for page in FACADE + ("docs/", "docs/history/", "docs/zh/history/"):
            st, body = get("/" + page if page else "/")
            h = body.decode("utf-8", "replace")
            old = set(re.findall(VER_RE, h)) - {upd.get("version")}
            if page in FACADE:
                ref = "assets/site-data.js" in h
                row("online /" + page, "HTTP 200 and assets/site-data.js referenced (the figures and the version are run-time data)",
                    "%d, %s" % (st, "referenced" if ref else "NOT referenced"), "200, referenced", st == 200 and ref,
                    ("old version text: %s" % sorted(old)[:4]) if old else "")
            else:
                hit = re.search(VER_RE, h)
                row("online /" + page, "HTTP 200 with the current version", "%d, %s" % (st, hit.group(0) if hit else "-"),
                    upd.get("version"), st == 200 and hit is not None and hit.group(0) == upd.get("version"),
                    ("old version text: %s" % sorted(old)[:4]) if old else "")
        worst = 0
        for name in ("opencube-%s.iso" % upd["version"], "opencube-%s-src.zip" % upd["version"],
                     "opencube-%s-update.tar.gz" % upd["version"]):
            st, body = get("/downloads/" + name)
            row("online asset", name, "HTTP %d" % st, "200", st == 200)
            worst |= (st != 200)
        st, body = get("/downloads/opencube-%s.iso.sha256" % upd["version"])
        row("online asset", "ISO .sha256", "HTTP %d" % st, "200", st == 200)
        st, iso = get("/downloads/opencube-%s.iso" % upd["version"])
        import hashlib
        if st == 200:
            import io
            h = hashlib.sha256(iso).hexdigest()
            want = re.search(r"iso:\s*\{[^}]*sha256:\s*\"([0-9a-f]{64})\"", sd)
            row("online", "ISO sha256 == site-data.js", h[:16] + "…", (want.group(1) if want else "")[:16] + "…",
                bool(want) and want.group(1) == h)
        result("H four assets reachable", worst == 0 and st == 200, "see the table")

    # ---- S. fact-source freshness
    print("=== S. fact-source freshness (docs/data/stats.json against the tree)")
    if stale is None:
        result("S stats.json freshness", True, "generator not found; the file's figures are used")
    elif isinstance(stale, str):
        result("S stats.json freshness", False, stale + "; the file's figures are used")
    else:
        result("S docs/data/stats.json == the tree's enumeration (%s lines, %d files)" % (F["_stats_lines"], F["_stats_files"]),
               not stale, "stats.json says %s lines, %d files - run `make api-docs`"
               % (format(int(stats["total_lines"]), ","), int(stats["total_files"])))

    # ---- report
    out_dir = a.out_dir or os.path.join(ROOT, "evidence/website-facts")
    os.makedirs(out_dir, exist_ok=True)
    fails = sum(1 for _, ok, _ in RES if not ok) + sum(1 for r in TABLE if r[4] == "FAIL")
    lines = ["# Website and docs fact reconciliation (tools/audit/verify_website_facts.sh)", "",
             "Fact source: `%s` (built by `tools/audit/build_fact_source.sh`); commands %d, programs %d, "
             "ush built-ins %d, hidden %d, L1SVC ops %d, syscalls %d, services %d, drivers %d."
             % (os.path.relpath(facts_path, ROOT), fact("commands"), fact("programs"), fact("builtins"),
                fact("hidden"), fact("ops"), fact("syscalls"), fact("services"), fact("drivers")), "",
             "| Check | Result | Detail |", "|---|---|---|"]
    for check, ok, detail in RES:
        lines.append("| %s | %s | %s |" % (check, "PASS" if ok else "FAIL", "" if ok else detail.replace("|", "/")))
    lines += ["", "| Surface | Claim | Found | Expected | Result | Note |", "|---|---|---|---|---|---|"]
    for r in TABLE:
        lines.append("| %s | %s | %s | %s | %s | %s |" % tuple(str(x).replace("|", "/") for x in r))
    lines += ["", "Allowed exceptions (tools/audit/website_facts_allow.json): %d" % len(ALLOW)]
    with open(os.path.join(out_dir, "reconciliation.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    for check, ok, detail in RES:
        if not ok:
            print("  FAILED: %s - %s" % (check, detail))
    print("verify_website_facts: %d check(s), %d FAIL; table %s" % (
        len(RES) + len(TABLE), fails, os.path.relpath(os.path.join(out_dir, "reconciliation.md"), ROOT)))
    return 2 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
