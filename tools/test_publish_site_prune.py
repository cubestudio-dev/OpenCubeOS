#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""WP-11b-fix5 (row 76): the prune rule of tools/publish_site.py, run against a fake API.

main() is run as it is; only gh(), remote_tree() and OUT are replaced, so the
decision, the deletion entries, the tree verification and the exit code are
the real code.  Four cases:
  1. nothing to upload, the gh-pages commit is young, --prune-stale: deferred,
     nothing deleted, no commit written, exit 3;
  2. nothing to upload, the commit is old enough, --prune-stale: pruned, exit 0,
     downloads/ untouched;
  3. files to upload, --prune-stale: the pages go out, the stale paths stay;
  4. no --prune-stale: a warning, nothing deleted.
Usage: python3 tools/test_publish_site_prune.py   (no network; exit 0 = PASS)
"""
import hashlib
import importlib.util
import io
import os
import sys
import tempfile
import time
from contextlib import redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
TOKENFILE = '/tmp/.gh-token-pub'


def blob_sha(data):
    return hashlib.sha1(b'blob %d\0' % len(data) + data).hexdigest()


def main():
    had_token = os.path.isfile(TOKENFILE)
    if not had_token:
        with open(TOKENFILE, 'w') as f:
            f.write('fake')
    try:
        spec = importlib.util.spec_from_file_location('publish_site', os.path.join(HERE, 'publish_site.py'))
        ps = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(ps)
    finally:
        if not had_token:
            os.unlink(TOKENFILE)
    import datetime as _dt
    results = []

    def case(name, out_files, argv, commit_age, expect):
        world = {'docs/assets/old-a.js': blob_sha(b'a'), 'docs/assets/old-b.js': blob_sha(b'b'),
                 'docs/assets/app.js': blob_sha(b'app-v1'), 'downloads/x.iso': blob_sha(b'iso'),
                 'index.txt': blob_sha(b'index')}
        state = {'posted': None, 'commits': 0, 'patches': 0}
        date = (_dt.datetime.now(_dt.timezone.utc) - _dt.timedelta(seconds=commit_age)
                ).strftime('%Y-%m-%dT%H:%M:%SZ')

        def tree_of(blobs):
            return {'tree': [{'path': p, 'type': 'blob', 'sha': s, 'size': 10} for p, s in blobs.items()]}

        def gh(method, url, payload=None, raw=None):
            if method == 'GET' and '/git/commits/' in url:
                return {'committer': {'date': date}, 'tree': {'sha': 'T0'}}
            if method == 'GET' and url.endswith('/git/trees/T0?recursive=1'):
                return tree_of(world)
            if method == 'GET' and url.endswith('/git/trees/TNEW?recursive=1'):
                after = dict(world)
                for e in state['posted']:
                    if e['sha'] is None:
                        after.pop(e['path'], None)
                    else:
                        after[e['path']] = e['sha']
                return tree_of(after)
            if method == 'POST' and url.endswith('/git/blobs'):
                import base64
                return {'sha': blob_sha(base64.b64decode(payload['content']))}
            if method == 'POST' and url.endswith('/git/trees'):
                state['posted'] = payload['tree']
                return {'sha': 'TNEW'}
            if method == 'POST' and url.endswith('/git/commits'):
                state['commits'] += 1
                return {'sha': 'CNEW'}
            if method == 'PATCH' and url.endswith('/git/refs/heads/gh-pages'):
                state['patches'] += 1
                return {'object': {'sha': 'CNEW'}, 'message': None}
            raise AssertionError('unexpected call %s %s' % (method, url))

        ps.gh = gh
        ps.remote_tree = lambda head: dict(world)
        out = tempfile.mkdtemp(prefix='oc-publish-test-')
        for rel, data in out_files.items():
            p = os.path.join(out, rel)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, 'wb').write(data)
        ps.OUT = out
        fd, msg = tempfile.mkstemp(prefix='oc-publish-msg-', suffix='.txt')   # outside out/: not an upload
        os.write(fd, b'test')
        os.close(fd)
        old_argv = sys.argv
        buf = io.StringIO()
        try:
            sys.argv = ['publish_site.py', 'deadbeef', msg] + argv
            with redirect_stdout(buf):
                rc = ps.main()
        finally:
            sys.argv = old_argv
            os.unlink(msg)
            import shutil
            shutil.rmtree(out, ignore_errors=True)
        text = buf.getvalue()
        deleted = sorted(e['path'] for e in (state['posted'] or []) if e['sha'] is None)
        facts = {'rc': rc, 'deletions': deleted, 'commits': state['commits'], 'patches': state['patches'],
                 'deferred': text.count('prune deferred'), 'WARNING': text.count('WARNING')}
        ok = True
        for key, want in expect.items():
            if key == 'pruned':
                ok &= ('pruning %d stale path' % want) in text
            elif key == 'deferred':            # printed once by the decision, once by the summary
                ok &= facts[key] >= want
            else:
                ok &= facts.get(key) == want
        results.append((name, ok, rc, deleted, state['commits'], text.strip().splitlines()[:1]))
        print('%s: %s (exit %d; deleted %s; commits %d)' % (name, 'PASS' if ok else 'FAIL', rc, deleted, state['commits']))

    same = {'docs/assets/app.js': b'app-v1', 'index.txt': b'index'}
    changed = {'docs/assets/app.js': b'app-v2', 'index.txt': b'index'}
    case('1. prune-only, young commit', same, ['--prune-stale'], 30,
         {'deferred': 1, 'rc': 3, 'deletions': [], 'commits': 0, 'patches': 0})
    case('2. prune-only, old commit', same, ['--prune-stale'], 700,
         {'pruned': 2, 'rc': 0, 'deletions': ['docs/assets/old-a.js', 'docs/assets/old-b.js'], 'commits': 1, 'patches': 1})
    case('3. upload with --prune-stale', changed, ['--prune-stale'], 700,
         {'deferred': 1, 'rc': 0, 'deletions': [], 'commits': 1, 'patches': 1})
    case('4. upload without --prune-stale', changed, [], 700,
         {'WARNING': 1, 'rc': 0, 'deletions': [], 'commits': 1, 'patches': 1})
    bad = [r for r in results if not r[1]]
    print('publish_site prune rule: %d/%d PASS' % (len(results) - len(bad), len(results)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
