#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""token_trace_scan.py - look for traces of GitHub tokens, without printing them.

A READ-ONLY scan (WP-11b-fix3, 4.2).  It never prints a token, an
authorization header or anything a token could be rebuilt from: the report
carries byte counts, hit counts, object ids / paths / commit ids and, for a
credential-shaped literal, only its length and its last four characters.

Scopes (--git REPO / --files ROOT, as many as given, each repeated):
  --git REPO    every object of the repository's object store - reachable or
                not: `git cat-file --batch-all-objects` streams commits, tags,
                trees and blobs alike - plus the working tree's tracked and
                untracked (not ignored) files.
  --files ROOT  every regular file under ROOT (--exclude PATH may be given
                more than once; a directory is skipped when it equals or is
                below an excluded path).

What is looked for (classes):
  actual        the values of the token files in --tokens-dir and the forms
                a leaked push header takes: base64(token) and
                base64("x-access-token:" + token).
  pat-pat       a PAT shape: github_pat_ / ghp_ / gho_ / ghu_ / ghs_ / ghr_
                followed by 22+ base62 characters.
  pat-auth      an "Authorization" with a scheme (basic / bearer / token).
  pat-bearer    "Bearer" followed by a credential-shaped run of 20+ chars.
  pat-basic     "Basic" followed by a credential-shaped run of 16+ chars.
  pat-b64       a base64 form of "x-access-token:" with 12+ more base64
                characters - what a push header looks like once encoded.
  keyword       the bare words basic / bearer and "Authorization:" - counted
                per scope, never listed: a word is not a credential.

For a pattern hit the run after the keyword is classified:
  code      it contains characters of source code (quote, +, $, %, {, ...) -
            a header assembled at run time.
  word      nothing credential-shaped follows.
  literal   a plain credential-shaped string.  Its length is reported; its
            last four characters only when it has the shape of a PAT or
            equals a known token value ("actual") - for any other literal
            not even the tail is printed.
--show-masked-lines adds the line of each listed hit with every run of 12+
such characters replaced by "<run:N>".

Usage:
  token_trace_scan.py --tokens-dir DIR --out REPORT
                      [--git REPO ...] [--files ROOT ...] [--exclude PATH ...]
                      [--max-list N] [--show-masked-lines] [--no-commits]
Exit status: 0 when no known token value was found in any scope, 1 when one
was (the report says where; nothing is done about it).
"""
import base64
import os
import re
import subprocess
import sys

XAT = base64.b64encode(b"x-access-token:")[:16]        # the constant part
RUN = rb"[A-Za-z0-9+/=_-]{20,}"
RE_PAT = re.compile(rb"(?:github_pat_|gh[pousr]_)[A-Za-z0-9]{22,}")
RE_AUTH = re.compile(rb"(?i)authorization[\s\"'`*]{0,6}[:=][\s\"'`*(]{0,6}(basic|bearer|token)\b")
RE_BEARER = re.compile(rb"(?i)\bbearer\s+" + RUN)
RE_BASIC = re.compile(rb"(?i)\bbasic\s+[A-Za-z0-9+/=]{16,}")
RE_B64 = re.compile(re.escape(XAT) + rb"[A-Za-z0-9+/=]{12,}")
RE_KEYWORD = re.compile(rb"(?i)\b(?:basic|bearer)\b|Authorization:")
RE_MASK = re.compile(rb"[A-Za-z0-9+/=_-]{12,}")
CODE_CHARS = set(b"\"'`+$%{}()<>;,*\\|!?[]~^")


def last4(b):
    return b[-4:].decode("ascii", "replace")


def read_tokens(tokdir):
    """[(label, [value forms])] - the values stay in memory, the labels carry last4 only."""
    out = []
    for n in sorted(os.listdir(tokdir)):
        p = os.path.join(tokdir, n)
        if not os.path.isfile(p):
            continue
        raw = open(p, "rb").read().strip()
        if len(raw) < 20 or b"\n" in raw:
            continue                                   # not a token file
        out.append((n + " (last4 " + last4(raw) + ")",
                    [raw, base64.b64encode(raw), base64.b64encode(b"x-access-token:" + raw)]))
    return out


def classify(after):
    """The bytes right after a scheme keyword -> (shape, literal run)."""
    lit = re.split(rb"[\s\"'`,;)]", after[:60].lstrip(b" \t\"'`("), 1)[0]
    if not lit or len(lit) < 8:
        return "word", lit
    if any(c in CODE_CHARS for c in lit):
        return "code", lit
    return "literal", lit


def scan_data(data, tokens):
    """-> (hits, keyword count); a hit is (class, shape, length, last4, offset)."""
    hits = []
    for label, forms in tokens:
        for f in forms:
            off = data.find(f)
            while off != -1:
                hits.append(("actual:" + label, "literal", len(f), label[-4:], off))   # last4 of the token only
                off = data.find(f, off + 1)
    for m in RE_PAT.finditer(data):
        lit = m.group(0)
        hits.append(("pat-pat", "literal", len(lit), last4(lit), m.start()))
    for rx, cls in ((RE_AUTH, "pat-auth"), (RE_BEARER, "pat-bearer"), (RE_BASIC, "pat-basic")):
        for m in rx.finditer(data):
            shape, lit = classify(data[m.end():m.end() + 60])
            hits.append((cls, shape, len(lit), "", m.start()))       # length only: the tail of an unknown literal is not printed
    for m in RE_B64.finditer(data):
        lit = m.group(0)
        hits.append(("pat-b64", "literal", len(lit), "", m.start()))
    return hits, len(RE_KEYWORD.findall(data))


def masked_line(data, off):
    a = data.rfind(b"\n", 0, off) + 1
    b = data.find(b"\n", off)
    line = data[a:(len(data) if b == -1 else b)][:200]
    return RE_MASK.sub(lambda m: b"<run:%d>" % len(m.group(0)), line).decode("ascii", "replace")


def opts(args, name):
    vals, i = [], 0
    while i < len(args):
        if args[i] == name and i + 1 < len(args):
            vals.append(args[i + 1])
            i += 2
        else:
            i += 1
    return vals


def main():
    args = sys.argv[1:]
    if "--tokens-dir" not in args or "--out" not in args:
        sys.exit(__doc__)
    tokens = read_tokens(opts(args, "--tokens-dir")[0])
    out = opts(args, "--out")[0]
    git_repos = [os.path.abspath(r) for r in opts(args, "--git")]
    file_roots = [os.path.abspath(r) for r in opts(args, "--files")]
    excludes = [os.path.abspath(e) for e in opts(args, "--exclude")]
    max_list = int((opts(args, "--max-list") or ["200"])[0])
    masked = "--show-masked-lines" in args
    L = []

    def emit(s=""):
        L.append(s)
        sys.stdout.write(s[:200] + ("\n" if len(s) <= 200 else " …\n"))
        sys.stdout.flush()

    state = {"bytes": 0, "actual": 0, "listed": {}}

    def note(desc, cls, shape, ln, l4, off, data=None, obj=None):
        """List a hit.  Literal-shaped hits are listed up to --max-list per class and shape;
        code- and word-shaped ones (a header assembled at run time, a bare word) only up to 40:
        the first kind may be a credential, the second is source text."""
        cap = max_list if shape == "literal" else min(max_list, 40)
        key = (cls, shape)
        n = state["listed"].get(key, 0)
        state["listed"][key] = n + 1
        if n >= cap:
            return
        detail = "shape=%s" % shape
        if shape == "literal":
            detail += " literal_len=%d" % ln
            if l4:
                detail += " literal_last4=%s" % l4
        emit("  [%s] %s | %s" % (cls, desc, detail))
        if masked and data is not None and shape == "literal" and not cls.startswith("actual:"):
            emit("        masked line: " + masked_line(data, off))
        if cls.startswith("actual:") and obj is not None:          # the commits that carry the object
            r = subprocess.run(["git", "-C", obj[0], "log", "--all", "--reflog", "--find-object=" + obj[1],
                               "--format=%H %ad %s", "--date=short"], capture_output=True, text=True)
            cs = [c for c in r.stdout.split("\n") if c.strip()]
            emit("        commits touching this object: %d%s" % (len(cs), "" if cs else "  (unreachable, or in none)"))
            for c in cs[:20]:
                emit("          " + c[:120])

    def not_listed():
        for (cls, shape), cnt in sorted(state["listed"].items()):
            cap = max_list if shape == "literal" else min(max_list, 40)
            if cnt > cap:
                emit("   (%d further hits of class %s, shape %s, not listed; --max-list raises the cap)" % (cnt - cap, cls, shape))

    def summary(by_class, nbytes, kw, n):
        emit("   scanned: %d item(s), %d content bytes (%.1f MiB); bare keyword occurrences: %d" % (n, nbytes, nbytes / 1048576.0, kw))
        for cls in sorted(by_class):
            emit("   hits of class %-44s %d" % (cls, by_class[cls]))
        act = sum(v for k, v in by_class.items() if k.startswith("actual:"))
        state["actual"] += act
        emit("   actual token value present: %s (%d hit(s))" % ("YES" if act else "no", act))

    emit("token trace scan - read-only; no token, no header, no reducible fragment is printed")
    emit("token files (values never printed): %s" % (", ".join(l for l, _ in tokens) or "none"))
    emit("report file: %s" % out)

    for repo in git_repos:
        emit("")
        emit("== git object store + working tree: %s" % repo)
        names = {}
        r = subprocess.run(["git", "-C", repo, "rev-list", "--objects", "--all", "--reflog", "--indexed-objects"],
                           capture_output=True, text=True, errors="replace")
        for ln in r.stdout.split("\n"):
            parts = ln.split(" ", 1)
            if len(parts) == 2:
                names.setdefault(parts[0], parts[1])
        emit("   objects named by rev-list --objects --all --reflog --indexed-objects: %d" % len(names))
        proc = subprocess.Popen(["git", "-C", repo, "cat-file", "--batch-all-objects", "--batch", "--buffer"],
                                stdout=subprocess.PIPE)
        n = nbytes = kw = 0
        by_class = {}
        with_hits = {}
        while True:
            hdr = proc.stdout.readline()
            if not hdr:
                break
            oid, typ, size = hdr.split()
            size = int(size)
            data = proc.stdout.read(size)
            proc.stdout.read(1)
            if len(data) != size:
                emit("   !! short read on %s (%d of %d bytes) - this repository is reported as PARTIAL" % (oid.decode()[:12], len(data), size))
                break
            n += 1
            nbytes += len(data)
            hits, k = scan_data(data, tokens)
            kw += k
            if hits:
                with_hits[oid.decode()] = (typ.decode(), size, hits)
                for (cls, shape, ln, l4, off) in hits:
                    by_class[cls] = by_class.get(cls, 0) + 1
        proc.wait()
        state["bytes"] += nbytes
        summary(by_class, nbytes, kw, n)
        emit("   objects with hits: %d; hit objects that no ref or reflog reaches: %d"
             % (len(with_hits), sum(1 for o in with_hits if o not in names)))
        state["listed"].clear()
        for oid in sorted(with_hits):
            typ, size, hits = with_hits[oid]
            desc = "%s type=%s size=%d path=%s%s" % (
                oid[:12], typ, size, (names.get(oid, "-") or "-")[:90],
                "" if oid in names else " [UNREACHABLE from every ref and reflog]")
            for (cls, shape, ln, l4, off) in hits:
                note(desc, cls, shape, ln, l4, off, None, (repo, oid))
        not_listed()
        # the working tree, separately from the object store
        emit("   -- working tree (git ls-files -c -o --exclude-standard):")
        r = subprocess.run(["git", "-C", repo, "ls-files", "-c", "-o", "--exclude-standard", "-z"], capture_output=True)
        wt_class = {}
        m = wt_bytes = wt_kw = 0
        state["listed"].clear()
        for rel in [x for x in r.stdout.decode("utf-8", "replace").split("\0") if x]:
            fp = os.path.join(repo, rel)
            if os.path.islink(fp) or not os.path.isfile(fp):
                continue
            data = open(fp, "rb").read()
            m += 1
            wt_bytes += len(data)
            hits, k = scan_data(data, tokens)
            wt_kw += k
            for (cls, shape, ln, l4, off) in hits:
                wt_class[cls] = wt_class.get(cls, 0) + 1
                note("worktree:" + rel[:100], cls, shape, ln, l4, off, data)
        state["bytes"] += wt_bytes
        summary(wt_class, wt_bytes, wt_kw, m)
        not_listed()

    for root in file_roots:
        emit("")
        emit("== files under %s" % root)
        n = nb = kw = 0
        by_class = {}
        state["listed"].clear()
        skipped = []
        for dp, dn, fn in os.walk(root):
            if any(dp == e or dp.startswith(e + os.sep) for e in excludes):
                skipped.append(dp)
                dn[:] = []
                continue
            for f in fn:
                fp = os.path.join(dp, f)
                if os.path.islink(fp) or not os.path.isfile(fp):
                    continue
                try:
                    data = open(fp, "rb").read()
                except OSError:
                    continue
                n += 1
                nb += len(data)
                hits, k = scan_data(data, tokens)
                kw += k
                for (cls, shape, ln, l4, off) in hits:
                    by_class[cls] = by_class.get(cls, 0) + 1
                    note(fp[:120], cls, shape, ln, l4, off, data)
        state["bytes"] += nb
        summary(by_class, nb, kw, n)
        not_listed()
        if skipped:
            emit("   directories skipped (excluded on the command line): %s" % "; ".join(sorted(set(skipped))[:8]))

    emit("")
    emit("TOTAL content bytes scanned: %d (%.1f MiB)" % (state["bytes"], state["bytes"] / 1048576.0))
    emit("KNOWN TOKEN VALUES FOUND: %s (%d hit(s))" % ("YES - reported at the end of the package, not handled here" if state["actual"] else "none", state["actual"]))
    open(out, "w", encoding="utf-8").write("\n".join(L) + "\n")
    return 1 if state["actual"] else 0


if __name__ == "__main__":
    sys.exit(main())
