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

Usage:  publish_site.py <parent-commit-sha> <commit-message-file> [--prune-stale]

  The deploy only ever ADDS or REPLACES files, so every file that a previous
  out/ contained but the current one does not stays on gh-pages forever.  Over
  many releases that accretion pushed the published tree to 920 MB - close to
  the 1 GB Pages ceiling - and the legacy builder started failing with
  "Page build failed".  --prune-stale additionally removes the remote paths
  that are absent from out/, which is what keeps the tree tracking the build
  instead of growing without bound.  It is opt-in because deleting pages is
  dangerous: only pass it after confirming the dropped paths are unreferenced.
  It also prunes only when no cache can still hand out a page that names a
  dropped path (WP-11b-fix5): this run must change nothing else, and the
  gh-pages commit it builds on must be at least PRUNE_MIN_AGE seconds old.
  Otherwise the stale paths stay, the run says so, and a prune-only run after
  the cache period removes them.
"""
import base64
import hashlib
import json
import os
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from datetime import datetime, timezone

REPO = 'cubestudio-dev/OpenCubeOS'
API = 'https://api.github.com/repos/' + REPO
# WP-11b-fix5: the cache in front of the site keeps an HTML page for this
# many seconds (cache-control: max-age=600).  A page cached before a deploy
# names the hashed assets of the build before it, so a path may be pruned
# only once every page that could name it has expired.
PRUNE_MIN_AGE = 600
# WP-10d: resolve out/ relative to the repo, not the caller's cwd.  The bare
# 'out' only worked when the operator happened to run the script from
# website/, which no doc says and which tools/ scripts never do.  Run from
# anywhere else and os.walk('out') yields nothing: local_paths and todo both
# come out EMPTY, the script prints "to upload: 0 files" and "publishes" a
# tree identical to the live one - a silent no-op that reads like a
# successful deploy.  That is exactly what the first three attempts did.
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                   'website', 'out')
TOKEN = open('/tmp/.gh-token-pub').read().strip()
WORKERS = 4
RETRIES = 6


def _curl_cfg_quote(value):
    """Quote a value for a curl config file line (backslash and quote)."""
    return value.replace('\\', '\\\\').replace('"', '\\"')


def gh(method, url, payload=None, raw=None):
    # WP-11b-fix5 (KI-WP11B-55): the Authorization header travels in a curl
    # CONFIG read from stdin, never as a -H argument - a command-line
    # argument is visible to every process of the host (`ps`) and lands in
    # shell history and CI logs.  The request body goes through a private
    # temporary file because stdin carries the config.
    body = None
    if payload is not None:
        body = json.dumps(payload).encode()
    elif raw is not None:
        body = raw
    cfg = '\n'.join([
        'header = "Authorization: token %s"' % _curl_cfg_quote(TOKEN),
        'header = "Accept: application/vnd.github+json"',
        'header = "Content-Type: application/json"',
    ]) + '\n'
    for attempt in range(RETRIES):
        cmd = ['curl', '-sL', '-X', method, '--config', '-']
        bodyfile = None
        if body is not None:
            fd, bodyfile = tempfile.mkstemp(prefix='publish-body.')
            os.write(fd, body)
            os.close(fd)
            cmd += ['--data-binary', '@' + bodyfile]
        cmd.append(url)
        try:
            r = subprocess.run(cmd, capture_output=True, input=cfg.encode())
        finally:
            if bodyfile is not None:
                os.unlink(bodyfile)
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


def prune_now(n_changed, age):
    """May --prune-stale drop the stale paths in this run?  -> (yes, why not)

    WP-11b-fix5: the cache in front of the site keeps an HTML page for
    PRUNE_MIN_AGE seconds, and a page cached before a deploy names the
    hashed assets of the build before it.  A path may be dropped only when
    no cached page can name it: (a) this run changes nothing else, so out/
    and gh-pages hold the same pages and every cached page names assets of
    the deployed build; (b) the gh-pages commit this run builds on is at
    least PRUNE_MIN_AGE seconds old, so no page cached before that deploy is
    served any more.
    """
    if n_changed:
        return False, 'this run uploads %d file(s)' % n_changed
    if age < PRUNE_MIN_AGE:
        return False, 'the gh-pages commit is %d s old' % int(age)
    return True, ''


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    parent = sys.argv[1]
    msg = open(sys.argv[2], encoding='utf-8').read()
    prune = '--prune-stale' in sys.argv[3:]

    print('reading remote tree ...', flush=True)
    remote = remote_tree(parent)
    print('remote blobs:', len(remote), flush=True)

    # Collect local files that differ, and remember everything that exists
    # locally so the prune step can tell a stale remote path from a live one.
    todo = []
    local_paths = set()
    for root, _dirs, files in os.walk(OUT):
        for fn in files:
            p = os.path.join(root, fn)
            rel = os.path.relpath(p, OUT)
            local_paths.add(rel)
            sha, data = git_blob_sha(p)
            if remote.get(rel) != sha:
                todo.append((rel, data))
    todo.sort()

    # A file that is on gh-pages but that this build no longer produces is a
    # leftover from an older out/.  Remove it with an explicit null entry
    # (the tree API's deletion form) so the published site tracks the build.
    # WP-11b-fix4: downloads/ (the release assets and the history download
    # area downloads/archive/) is written by the release flow, never by this
    # build; a path under it is never stale.
    stale = sorted(p for p in set(remote) - local_paths
                   if not p.startswith('downloads/'))
    pruned, deferred = [], 0
    if prune and stale:
        # WP-11b-fix5: a prune runs only when no cache can still hand out a
        # page that names a dropped path (prune_now below); otherwise the
        # stale paths stay and a prune-only run after the cache period
        # removes them.
        commit = gh('GET', API + '/git/commits/' + parent)
        age = time.time() - datetime.strptime(
            commit['committer']['date'], '%Y-%m-%dT%H:%M:%SZ'
        ).replace(tzinfo=timezone.utc).timestamp()
        ok, why = prune_now(len(todo), age)
        if not ok:
            deferred = len(stale)
            print('prune deferred: %d stale path(s) kept - %s; run --prune-stale '
                  'again with an unchanged %s at least %d s after the last publish'
                  % (deferred, why, OUT, PRUNE_MIN_AGE), flush=True)
        else:
            stale_bytes = sum(
                e.get('size', 0)
                for e in gh('GET', API + '/git/trees/'
                            + commit['tree']['sha'] + '?recursive=1')['tree']
                if e['type'] == 'blob' and e['path'] in set(stale))
            print('pruning %d stale paths (%.1f MB on gh-pages)'
                  % (len(stale), stale_bytes / 1048576.0), flush=True)
            pruned = stale
    elif stale:
        print('WARNING: %d stale paths on gh-pages are absent from %s; '
              'pass --prune-stale to remove them' % (len(stale), OUT),
              flush=True)
    # Only what a run deliberately pruned may reach the deletion entries
    # below.  WP-11b: the warning branch used to leave the list set, so an
    # "add or replace only" publish deleted every stale path right after
    # printing that it would not (all 13 files of downloads/ then; restored
    # from the previous gh-pages head).  WP-11b-fix5: the first version of
    # the deferral above kept the list the same way - its first real run
    # printed "prune deferred: 29 stale path(s) kept" and then dropped them
    # ("29 pruned" on its own summary line).  The assignment is therefore
    # unconditional and outside every branch.
    stale = pruned

    # WP-11b-fix2 (4.7): the placeholder gate, on the PAGES this publish is
    # about to put online - every built .html/.htm/.md of `todo` (scripts,
    # search indexes and vendored assets are not documents).  In
    # WP-11b-fix1 the first site publish put the working-tree draft of the
    # closing report online; this is the step that refuses exactly that.
    # Exit 0 publishes nothing on a refusal: return 1 right here.
    pages = sorted(r for r, _d in todo if r.endswith(('.html', '.htm', '.md')))
    if pages:
        fd, listfile = tempfile.mkstemp(prefix='oc-publish-pages-', suffix='.txt')
        with os.fdopen(fd, 'w', encoding='utf-8') as f:
            f.write('\n'.join(pages) + '\n')
        try:
            gate = subprocess.run(
                [sys.executable,
                 os.path.join(os.path.dirname(os.path.abspath(__file__)),
                              'check_placeholders.py'),
                 '--root', OUT, '--no-core', '--list-file', listfile],
                capture_output=True, text=True)
        finally:
            os.unlink(listfile)
        sys.stdout.write(gate.stdout)
        if gate.returncode != 0:
            print('publish refused: %d page(s) about to go online carry a '
                  'marker of unfinished content (gate exit %d). Nothing was '
                  'uploaded.' % (len(pages), gate.returncode),
                  flush=True)
            return 1

    total_bytes = sum(len(d) for _r, d in todo)
    print('to upload: %d files, %.1f MB' % (len(todo), total_bytes / 1048576.0),
          flush=True)
    if not todo and not stale:
        # Nothing to upload and nothing to prune: gh-pages already holds out/
        # (and the kept downloads).  No empty commit, no Pages build.
        print('nothing to publish: gh-pages holds this build%s'
              % ('' if not deferred else ' (prune deferred: %d stale path(s) kept)' % deferred),
              flush=True)
        return 3 if deferred else 0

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

    # Deletion is a flat entry with a null sha.  It must ride along with the
    # uploads in the same tree call, because a separate call without
    # base_tree would wipe everything else.
    for rel in stale:
        entries.append({'path': rel, 'mode': '100644', 'type': 'blob',
                        'sha': None})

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
    # WP-10d: 300-entry chaining could never finish - by batch 13 the tree
    # chain was deep enough that GitHub answered every retry with a bare 404
    # on POST /git/trees.  A single flat call succeeds: measured on this
    # tree, one ~1220-entry call went through after three transient
    # retries ("Server Error" x2, then a "too large" timeout, then OK),
    # verified 3770 blobs / 3745 kept from base.
    batches = list(chunk(entries, 2000))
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
    # The only acceptable deletion is a path this run deliberately pruned: a
    # live file that vanished because out/ no longer contains it.  Anything
    # else means the tree lost content and the publish must not happen.
    unexpected = lost - set(stale)
    if unexpected:
        raise RuntimeError('refusing to publish: tree would drop %d files, e.g. %s'
                           % (len(unexpected), sorted(unexpected)[:5]))
    print('verified: %d blobs, %d kept from base, %d pruned%s'
          % (len(new_blobs), len(old_blobs & new_blobs), len(lost),
             '' if not deferred else ' (prune deferred: %d stale path(s) kept)' % deferred),
          flush=True)

    commit = gh('POST', API + '/git/commits',
                {'message': msg, 'tree': tree['sha'], 'parents': [parent]})
    if 'sha' not in commit:
        raise RuntimeError('commit failed: %s' % commit)
    print('commit:', commit['sha'], flush=True)

    ref = gh('PATCH', API + '/git/refs/heads/gh-pages',
             {'sha': commit['sha'], 'force': True})
    print('gh-pages ->', ref.get('object', {}).get('sha'),
          'err:', ref.get('message'), flush=True)
    # A deferred prune of a run that had nothing else to do is not a
    # completed prune: exit 3 says so without calling the publish a failure.
    return 3 if deferred and not todo else 0


if __name__ == '__main__':
    sys.exit(main())
