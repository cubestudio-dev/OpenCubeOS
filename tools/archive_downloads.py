#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Manage the site's download area when a release becomes current (gh-pages).

The current download area (``downloads/``) holds the assets of the release
that is current; the assets of a release that stops being current are copied
into the history download area (``downloads/archive/<version>/``).

Dual naming (K-03, WP-11b-fix5): the copies under ``downloads/`` of the
release that just stopped being current STAY for one more release cycle.
The update manifests have fixed names and pass through caches, so a client
can still hold a manifest that names the previous release's package by its
``downloads/`` path; the file answers at both names until the next release
moves it on. When the next release becomes current, the dual-named copies
of the release before it are removed - its archive copy remains.

    archive_downloads.py <previous-version> <current-version> [--dry-run]

* every blob directly under ``downloads/`` whose name carries
  <previous-version> is written again under ``downloads/archive/<previous-version>/``
  (the same blob, never re-uploaded) and is KEPT under ``downloads/``;
* every blob directly under ``downloads/`` whose name carries neither
  version (a dual-named copy of an older release) is removed;
* nothing else is touched.

One tree, one commit on top of the gh-pages head.  ``--dry-run`` prints
what would happen and writes nothing.  The token is read from the file
named by ``OCOS_TOKEN_FILE`` and travels only in the Authorization header
of the API requests.  Exit 0 on success, 1 on a failed verification or API
error, 2 on a usage error.
"""
import json
import os
import sys
import urllib.error
import urllib.request

REPO = "cubestudio-dev/OpenCubeOS"
API = "https://api.github.com/repos/" + REPO
CUR_PREFIX = "downloads/"
ARCHIVE_PREFIX = "downloads/archive/"

args = [a for a in sys.argv[1:] if not a.startswith("--")]
DRY = "--dry-run" in sys.argv[1:]
if len(args) != 2:
    print(__doc__)
    sys.exit(2)
PREV, CUR = args
if PREV == CUR or PREV in CUR or CUR in PREV:
    print("the two versions must be distinct and neither may contain the other", file=sys.stderr)
    sys.exit(2)

tokfile = os.environ.get("OCOS_TOKEN_FILE")
if not tokfile or not os.path.isfile(tokfile):
    print("OCOS_TOKEN_FILE is not set or unreadable", file=sys.stderr)
    sys.exit(2)
token = open(tokfile, encoding="utf-8").read().strip()
HDR = {"Authorization": "Bearer " + token, "Accept": "application/vnd.github+json",
       "User-Agent": "ocos-release-downloads", "X-GitHub-Api-Version": "2022-11-28",
       "Content-Type": "application/json"}


def gh(method, path, payload=None):
    req = urllib.request.Request(API + path, method=method, headers=HDR,
                                 data=json.dumps(payload).encode() if payload is not None else None)
    try:
        with urllib.request.urlopen(req, timeout=600) as r:
            return json.loads(r.read() or b"null")
    except urllib.error.HTTPError as e:
        # the body of an API error never carries the request headers
        print("gh:", method, path, "HTTP", e.code, e.read()[:300].decode("utf-8", "replace"), file=sys.stderr)
        sys.exit(1)


head = gh("GET", "/git/ref/heads/gh-pages")["object"]["sha"]
tree = gh("GET", "/git/trees/" + head + "?recursive=1")
blobs = {e["path"]: e for e in tree["tree"] if e["type"] == "blob"}
cur = sorted(p for p in blobs if p.startswith(CUR_PREFIX) and not p.startswith(ARCHIVE_PREFIX))

archive_add = []      # (old path, archive path)
stay = []
drop = []
for p in cur:
    name = p[len(CUR_PREFIX):]
    if PREV in name:
        a = "%s%s/%s" % (ARCHIVE_PREFIX, PREV, name)
        if a not in blobs:
            archive_add.append((p, a))
        stay.append((p, a))
    elif CUR in name:
        stay.append((p, None))
    else:
        drop.append(p)

for p, a in archive_add:
    print("archive copy: %s -> %s  blob %s size %d" % (p, a, blobs[p]["sha"][:12], blobs[p]["size"]))
for p, a in stay:
    if a is not None:
        print("dual-named, kept for one more cycle: %s  (archive copy %s%s)"
              % (p, a, " - added" if (p, a) in archive_add else ""))
    else:
        print("current release, stays: %s" % p)
for p in drop:
    print("remove (older dual-named copy): %s  size %d" % (p, blobs[p]["size"]))
print("head %s | archive copies to add: %d | kept under downloads/: %d | removed: %d"
      % (head, len(archive_add), len(stay), len(drop)))
if DRY:
    print("dry-run - nothing written")
    sys.exit(0)
if not archive_add and not drop:
    print("nothing to do")
    sys.exit(0)

entries = [{"path": a, "mode": "100644", "type": "blob", "sha": blobs[p]["sha"]} for p, a in archive_add]
entries += [{"path": p, "mode": "100644", "type": "blob", "sha": None} for p in drop]
new_tree = gh("POST", "/git/trees", {"base_tree": tree["sha"], "tree": entries})
msg = ("downloads: the %s assets are copied into the history download area "
       "(downloads/archive/%s/) and keep their downloads/ names for one more "
       "release cycle (dual naming); %s is current" % (PREV, PREV, CUR))
commit = gh("POST", "/git/commits", {"message": msg, "tree": new_tree["sha"], "parents": [head]})
# the reference is updated through /git/refs/... (plural): /git/ref/... is
# the read form and answers 404 to a PATCH (WP-11b-realtek-wired-nic-fix5, row 75)
gh("PATCH", "/git/refs/heads/gh-pages", {"sha": commit["sha"], "force": False})

check = gh("GET", "/git/trees/" + commit["sha"] + "?recursive=1")
paths = {e["path"]: e for e in check["tree"] if e["type"] == "blob"}
bad = [p for p, a in archive_add + [(p, a) for p, a in stay if a is not None]
       if paths.get(a, {}).get("sha") != blobs[p]["sha"]]
bad += [p for p in drop if p in paths]
print("new gh-pages commit", commit["sha"])
print("archive copies present with the same blob: %d" % (len(archive_add) + sum(1 for _p, a in stay if a is not None) - len(bad)))
print("downloads/ (current area) now:", sorted(p for p in paths if p.startswith(CUR_PREFIX) and not p.startswith(ARCHIVE_PREFIX)))
print("downloads/archive/ blobs:", sum(1 for p in paths if p.startswith(ARCHIVE_PREFIX)))
sys.exit(1 if bad else 0)
