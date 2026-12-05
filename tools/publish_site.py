#!/usr/bin/env python3
"""Publish the whole website to gh-pages through the Git Data API.

Why this exists
  The previous deploys hand-listed ~22 files, so a release updated the facade
  data but left 1171 documentation pages, the history index and the pages
  themselves pointing at the release before it. The site looked stale because
  it WAS stale - the deploy set was the bug, not the content.

  This script diffs the built out/ tree against the live gh-pages tree by git
  blob hash and uploads exactly what differs, in parallel. Unchanged files
  keep their existing blobs (base_tree), so nothing is re-uploaded and the
  resulting tree is a complete, self-consistent copy of out/.

Usage:  publish_site.py <parent-commit-sha> <commit-message-file>
"""
import base64
import hashlib
import json
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed

REPO = 'cubestudio-dev/OpenCubeOS'
API = 'https://api.github.com/repos/' + REPO
OUT = 'out'
TOKEN = open('/tmp/.gh-token-pub').read().strip()
WORKERS = 4
RETRIES = 6


def gh(method, url, payload=None, raw=None):
    for attempt in range(RETRIES):
        cmd = ['curl', '-sL', '-X', method,
               '-H', 'Authorization: token ' + TOKEN,
               '-H', 'Accept: application/vnd.github+json',
               '-H', 'Content-Type: application/json']
        body = None
        if payload is not None:
            cmd += ['--data-binary', '@-']
            body = json.dumps(payload).encode()
        elif raw is not None:
            cmd += ['--data-binary', '@-']
            body = raw
        cmd.append(url)
        r = subprocess.run(cmd, capture_output=True, input=body)
        txt = r.stdout.decode('utf-8', 'replace')
        try:
            return json.loads(txt)
        except Exception:
            time.sleep(2 + attempt * 2)
    raise RuntimeError('gh failed: %s %s' % (method, url))


def git_blob_sha(path):
    data = open(path, 'rb').read()
    h = hashlib.sha1()
    h.update(b'blob %d\0' % len(data))
    h.update(data)
    return h.hexdigest(), data


def remote_tree(head_sha):
    commit = gh('GET', API + '/git/commits/' + head_sha)
    tree_sha = commit['tree']['sha']
    tree = gh('GET', API + '/git/trees/' + tree_sha + '?recursive=1')
    if tree.get('truncated'):
        raise RuntimeError('remote tree truncated - refusing to diff incompletely')
    return {e['path']: e['sha'] for e in tree['tree'] if e['type'] == 'blob'}


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    parent = sys.argv[1]
    msg = open(sys.argv[2], encoding='utf-8').read()

    print('reading remote tree ...', flush=True)
    remote = remote_tree(parent)
    print('remote blobs:', len(remote), flush=True)

    # Collect local files that differ.
    todo = []
    for root, _dirs, files in os.walk(OUT):
        for fn in files:
            p = os.path.join(root, fn)
            rel = os.path.relpath(p, OUT)
            sha, data = git_blob_sha(p)
            if remote.get(rel) != sha:
                todo.append((rel, data))
    todo.sort()
    total_bytes = sum(len(d) for _r, d in todo)
    print('to upload: %d files, %.1f MB' % (len(todo), total_bytes / 1048576.0),
          flush=True)

    CACHE = '/tmp/site_blob_cache.json'
    cache = {}
    if os.path.isfile(CACHE):
        try:
            cache = json.load(open(CACHE))
        except Exception:
            cache = {}
    print('blob cache entries:', len(cache), flush=True)

    entries = []
    done = [0]

    def upload(item):
        rel, data = item
        sha, _ = git_blob_sha(os.path.join(OUT, rel))
        if cache.get(rel) == sha:
            done[0] += 1
            return {'path': rel, 'mode': '100644', 'type': 'blob', 'sha': sha}
        # Concurrency occasionally trips a transient server-side rejection;
        # back off and retry rather than failing the whole publish.
        for attempt in range(6):
            r = gh('POST', API + '/git/blobs',
                   {'content': base64.b64encode(data).decode(),
                    'encoding': 'base64'})
            if 'sha' in r:
                break
            time.sleep(2 + attempt * 3)
        if 'sha' not in r:
            raise RuntimeError('blob failed for %s: %s' % (rel, r))
        cache[rel] = r['sha']
        done[0] += 1
        if done[0] % 50 == 0 or done[0] == len(todo):
            print('  %d/%d' % (done[0], len(todo)), flush=True)
            json.dump(cache, open(CACHE, 'w'))
        return {'path': rel, 'mode': '100644', 'type': 'blob', 'sha': r['sha']}

    with ThreadPoolExecutor(max_workers=WORKERS) as ex:
        futs = [ex.submit(upload, it) for it in todo]
        for f in as_completed(futs):
            entries.append(f.result())

    # base_tree is the parent COMMIT's tree: every path we do not list keeps
    # its existing blob, so this single call produces a tree that is exactly
    # out/ - changed files replaced, everything else untouched. Using
    # base_tree=None here would silently delete every page we did not upload,
    # which is the classic way a "partial deploy" wipes a site.
    parent_tree = gh('GET', API + '/git/commits/' + parent)['tree']['sha']

    # The API rejects a tree with this many entries, so build it the way git
    # itself does: group the changes by their top-level directory, create one
    # tree per group, then a small root tree that points at those.
    groups = {}
    for e in entries:
        top = e['path'].split('/', 1)[0]
        groups.setdefault(top, []).append(e)

    # IMPORTANT: entries here are FLAT relative paths, never nested tree
    # objects. GitHub merges a flat entry onto base_tree at that exact path,
    # but a directory entry (mode 040000) REPLACES the whole subtree. An
    # earlier version of this script nested the tree and silently dropped
    # ~2600 files (assets/site-data.js, most of docs/, all of downloads/)
    # because of exactly that. One flat call with ~1200 entries is fine.
    def chunk(seq, n):
        for i in range(0, len(seq), n):
            yield seq[i:i + n]

    tree = None
    # Commit in batches so no single API call is huge: each batch adds its
    # files on top of the tree produced by the previous batch.
    parent_tree_seen = gh('GET', API + '/git/commits/' + parent)['tree']['sha']
    base_tree = parent_tree_seen
    batches = list(chunk(entries, 300))
    print('tree batches:', len(batches), flush=True)
    cur_tree = base_tree
    for bi, batch in enumerate(batches, 1):
        # Tree creation intermittently returns a bare Server Error under load;
        # retry with backoff before giving up.
        for attempt in range(6):
            r = gh('POST', API + '/git/trees',
                   {'base_tree': cur_tree, 'tree': batch})
            if 'sha' in r:
                break
            print('  batch %d retry %d: %s'
                  % (bi, attempt + 1, r.get('message')), flush=True)
            time.sleep(3 + attempt * 4)
        if 'sha' not in r:
            raise RuntimeError('tree batch %d failed: %s' % (bi, r))
        cur_tree = r['sha']
        print('  batch %d/%d (%d entries) -> %s'
              % (bi, len(batches), len(batch), cur_tree[:10]), flush=True)
    tree = {'sha': cur_tree}
    print('new tree:', tree['sha'], flush=True)

    # SAFETY: refuse to publish a tree that lost files. A deploy must only
    # ever replace content, never delete pages - the previous attempt dropped
    # ~2600 blobs and this check would have caught it before the commit.
    # GitHub occasionally answers a large recursive tree query with an error
    # body (or a transient 5xx) instead of the tree; retry a few times before
    # giving up rather than dying on a missing 'tree' key.
    verify = None
    for attempt in range(6):
        try:
            verify = gh('GET', API + '/git/trees/' + tree['sha'] + '?recursive=1')
        except Exception as e:
            verify = None
        if isinstance(verify, dict) and 'tree' in verify:
            break
        wait = 3 * (attempt + 1)
        print('  verify retry %d/6 (waiting %ds)' % (attempt + 1, wait), flush=True)
        time.sleep(wait)
    if not isinstance(verify, dict) or 'tree' not in verify:
        raise RuntimeError('tree verification failed after retries: %r' % (verify,))
    if verify.get('truncated'):
        raise RuntimeError('verification tree truncated - refusing to publish')
    new_blobs = set(e['path'] for e in verify['tree'] if e['type'] == 'blob')
    old_verify = None
    for attempt in range(6):
        try:
            old_verify = gh('GET', API + '/git/trees/' + parent_tree_seen +
                            '?recursive=1')
        except Exception:
            old_verify = None
        if isinstance(old_verify, dict) and 'tree' in old_verify:
            break
        time.sleep(3 * (attempt + 1))
    if not isinstance(old_verify, dict) or 'tree' not in old_verify:
        raise RuntimeError('parent tree verification failed after retries')
    old_blobs = set(e['path'] for e in old_verify['tree'] if e['type'] == 'blob')
    lost = old_blobs - new_blobs
    if lost:
        raise RuntimeError('refusing to publish: tree would drop %d files, e.g. %s'
                           % (len(lost), sorted(lost)[:5]))
    print('verified: %d blobs, %d kept from base, 0 lost'
          % (len(new_blobs), len(old_blobs & new_blobs)), flush=True)

    commit = gh('POST', API + '/git/commits',
                {'message': msg, 'tree': tree['sha'], 'parents': [parent]})
    if 'sha' not in commit:
        raise RuntimeError('commit failed: %s' % commit)
    print('commit:', commit['sha'], flush=True)

    ref = gh('PATCH', API + '/git/refs/heads/gh-pages',
             {'sha': commit['sha'], 'force': True})
    print('gh-pages ->', ref.get('object', {}).get('sha'),
          'err:', ref.get('message'), flush=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
