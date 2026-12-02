#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS - WP-all-drivers-datasheet-rebase
# File: tools/zip_normalize.py
"""Make a source archive independent of the commit that produced it.

WHY THIS EXISTS
---------------
`git archive` embeds the commit id in the zip *comment* and stamps every
entry with the commit timestamp. Both make the archive hash a function of
the commit SHA - and the release commit itself contains the manifest that
declares that hash. That is a cycle with no fixed point:

    zip hash  <-  commit id  <-  commit tree  <-  site-data.js  <-  zip hash

The practical symptom was a source asset whose declared SHA256 could never
match the file, so `sha256sum` on the download always looked like a
corruption report.

The fix has two halves. The manifests are already excluded from the archive
(see SRC_EXCLUDE in the Makefile), so the archive does not contain the value
that describes it. This tool does the other half: it clears the commit-id
comment and rewrites every entry timestamp to a fixed epoch. What remains is
a digest over the *file contents and names only*, so re-cutting the same
tree after an unrelated commit produces the same bytes.

Usage: zip_normalize.py <archive.zip> [epoch]
"""

import sys
import zipfile
import os
import shutil

DEFAULT_EPOCH = (1980, 1, 1, 0, 0, 0)


def normalize(path: str, epoch=DEFAULT_EPOCH) -> None:
    tmp = path + ".norm"
    with zipfile.ZipFile(path, "r") as src:
        infos = src.infolist()
        with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as dst:
            for info in infos:
                data = src.read(info.filename)
                zi = zipfile.ZipInfo(info.filename, date_time=epoch)
                # preserve the executable bit, drop everything else so the
                # digest depends on content + name + mode only
                mode = 0o755 if (info.external_attr >> 16) & 0o111 else 0o644
                zi.external_attr = mode << 16
                zi.compress_type = zipfile.ZIP_DEFLATED
                dst.writestr(zi, data)
        # deliberately no comment: the commit id was the whole problem
    shutil.move(tmp, path)


def main() -> int:
    if len(sys.argv) < 2:
        print("usage: zip_normalize.py <archive.zip> [epoch]", file=sys.stderr)
        return 2
    path = sys.argv[1]
    epoch = DEFAULT_EPOCH
    if len(sys.argv) > 2:
        # accept a unix timestamp for reproducibility experiments
        import time

        epoch = time.gmtime(int(sys.argv[2]))[:6]
    if not os.path.isfile(path):
        print(f"zip_normalize: {path} does not exist", file=sys.stderr)
        return 1
    normalize(path, epoch)
    return 0


if __name__ == "__main__":
    sys.exit(main())
