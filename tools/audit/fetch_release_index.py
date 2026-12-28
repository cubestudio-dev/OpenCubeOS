#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""Open Cube OS - the release index (fact source for everything "history").

Writes ``docs/data/releases.json``: one trimmed record per GitHub Release of
the repository - tag, name, published date, draft and prerelease flags, the
Release URL and the assets with size and sha256 digest - newest first, and
nothing else (no bodies: they stay on the Release page).  WP-11b-fix3: the
history index, the Docs sidebar and the website history are generated or
checked against this file, so a count or a link on any of them can never
come from memory.

The token is read from the file named by ``OCOS_TOKEN_FILE`` and travels
only in the Authorization header.  It is never printed, and neither is any
other credential.  Without the variable the request goes out unauthenticated
(public data, the lower rate limit applies) and a draft Release is not
answered; the file says which of the two it is (``drafts_visible``).  A read that
finds the list unchanged leaves the file untouched: ``generated`` names the
read that last changed the list, so a release build on an unchanged list
leaves a clean tree clean (WP-11b-fix5).

Usage:
  python3 tools/audit/fetch_release_index.py [--repo cubestudio-dev/OpenCubeOS]
      [--out docs/data/releases.json] [--root <repo root>]
Exit: 0 written; 1 an API error; 2 nothing published / malformed answer.
"""
import argparse
import datetime
import json
import os
import sys
import urllib.error
import urllib.request

API = "https://api.github.com/"


def get(url, token):
    hdr = {"Accept": "application/vnd.github+json", "User-Agent": "ocos-release-index",
          "X-GitHub-Api-Version": "2022-11-28"}
    if token:
        hdr["Authorization"] = "Bearer " + token
    req = urllib.request.Request(url, headers=hdr)
    try:
        with urllib.request.urlopen(req, timeout=120) as r:
            return r.status, json.loads(r.read().decode("utf-8"))
    except urllib.error.HTTPError as e:
        sys.stderr.write("fetch_release_index: HTTP %d on %s\n" % (e.code, url))
        return e.code, None
    except Exception as e:                       # network failure: report, never retry blindly
        sys.stderr.write("fetch_release_index: network error: %s\n" % e)
        return 0, None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", default="cubestudio-dev/OpenCubeOS")
    ap.add_argument("--out", default=None)
    ap.add_argument("--root", default=os.path.dirname(os.path.dirname(os.path.dirname(
        os.path.abspath(__file__)))))
    a = ap.parse_args()
    tokfile = os.environ.get("OCOS_TOKEN_FILE")
    token = None
    if tokfile:
        if not os.path.isfile(tokfile):
            sys.stderr.write("fetch_release_index: OCOS_TOKEN_FILE is not readable\n")
            return 2
        with open(tokfile, encoding="utf-8") as fh:
            token = fh.read().strip()
    rels = []
    page = 1
    while True:
        status, data = get("%srepos/%s/releases?per_page=100&page=%d" % (API, a.repo, page), token)
        if not data or not isinstance(data, list):
            return 1
        for r in data:
            rels.append({
                "tag_name": r.get("tag_name"), "name": r.get("name"),
                "published_at": r.get("published_at"), "created_at": r.get("created_at"),
                "draft": bool(r.get("draft")), "prerelease": bool(r.get("prerelease")),
                "id": r.get("id"), "html_url": r.get("html_url"),
                "assets": [{"name": x.get("name"), "size": x.get("size"), "digest": x.get("digest")}
                           for x in (r.get("assets") or [])]})
        if len(data) < 100:
            break
        page += 1
    published = [r for r in rels if not r["draft"] and r["published_at"]]
    if not published:
        sys.stderr.write("fetch_release_index: no published release in the answer\n")
        return 2
    published.sort(key=lambda r: (r["published_at"], r["id"]), reverse=True)
    out = {
        "generated": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "source": "GitHub Releases API, repos/%s/releases" % a.repo,
        "pages": page,
        # "draft" counts the drafts the API ANSWERED: a draft Release is
        # visible to an authenticated request only.  The flag says which of
        # the two this file is (WP-11b-fix3: a release build run without the
        # token wrote "draft": 0 while a draft exists).
        "drafts_visible": bool(token),
        "total": len(rels), "draft": len(rels) - len(published), "published": len(published),
        "releases": published,
    }
    path = a.out or os.path.join(a.root, "docs/data/releases.json")
    # WP-11b-fix5: a read that finds the list unchanged leaves the file as it
    # is - "generated" names the read that last CHANGED the list.  A release
    # build on an unchanged list leaves a clean tree clean; the asset-source
    # record of the tag step (tools/release_checks.py record) needs that.
    try:
        with open(path, encoding="utf-8") as f:
            have = json.load(f)
    except (OSError, ValueError):
        have = None
    if isinstance(have, dict):
        if {k: v for k, v in have.items() if k != "generated"} == {k: v for k, v in out.items() if k != "generated"}:
            print("releases.json: unchanged since %s; the file is kept" % have.get("generated"))
            return 0
        out["generated"] = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        json.dump(out, f, ensure_ascii=False, indent=1)
        f.write("\n")
    tags = [r["tag_name"] for r in published]
    print("releases.json: %d releases in the API (%d draft), %d published, %d distinct tags; "
          "oldest %s, newest %s -> %s"
          % (len(rels), len(rels) - len(published), len(published), len(set(tags)),
             published[-1]["published_at"][:10], published[0]["published_at"][:10],
             os.path.relpath(path, a.root)))
    return 1 if len(set(tags)) != len(tags) else 0


if __name__ == "__main__":
    sys.exit(main())
