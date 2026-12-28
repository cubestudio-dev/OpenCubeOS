<!-- SPDX-License-Identifier: Apache-2.0 -->
# The release process (SOP)

The exact sequence a release walks. Every step has a gate; a failed
gate stops the release.

## 0. Pre-flight

```
git fetch && git status        (clean tree, correct branch)
git tag --list 'v*'           (the new tag does not exist yet)
git config user.name / user.email   (author = cubestudio-dev <cubestudio@qq.com>)
```

## 1. Build

```
make clean && make -j$(nproc) all
```

Gate: 0 errors 0 warnings (`-Wall -Wextra -Werror` is in the flags)
**on BOTH the local toolchain and the GitHub Actions runner** - the
2.0.0 release shipped source that compiled locally but not on CI
(the tui_core.c port-constraint P0; see KNOWN_ISSUES.md). CI green
is a hard release gate, not a nice-to-have.
Outputs: `build/opencube.iso`, `dist/OpenCubeOS-<ver>-src.zip`,
`dist/OpenCubeOS-<ver>-update.tar.gz`.

## 2. Reproducibility

```
make reproducible-check
```

Gate: `PASS - ELF byte-identical across two clean builds`.

## 3. Boot gates

```
make run-bios      (banner + ring-3 ush> + boot complete)
make run-uefi      (same, through OVMF)
```

The default boot lands in the ring-3 `ush>` shell; the 2.x `oc>` prompt appears
after `exit` (or on launcher failure - the recovery posture).

## 4. Deep test gates (on the built ISO)

The 2.1.0 verification matrix - every suite drives a real QEMU boot
over the serial console; paste the real outputs (skip counts
included) into the release evidence:

| Gate | Command | What it proves |
|------|---------|----------------|
| Host unit tests | `make test` | 17 harnesses PASS (+2 SKIP-FIXTURE without openssl fixtures - declare the skips) |
| Watchdog/logging/health E2E | `tools/wp12_watchdog_logging_e2e.py` | 14 scenarios (S1-S14 incl. Intel TCO real reset) |
| TUI command surface E2E | `tools/wp10_tui_e2e.py` | the L0 TUI commands on the v2 boot flow |
| Chinese console E2E | `tools/wp10_chinese_e2e.py` | the CJK layer end to end |
| TUI desktop apps E2E | `tools/wp10_tuiqa_apps_e2e.py` | the desktop five-app flow from `ush>` |
| Native desktop E2E | `tools/wp10_native_e2e.py` | the native editor/file-manager flows |
| L1 per-app record | run every `l1apps/` program via `run` from ush | ush + each embedded program actually executes (2.1.0 addition; see docs/dev/e2e-suites.md) |

## 5. Tag + Release

```
git tag -a v<version>          # ONLY on a CI-green commit
git push origin main --tags
```

GitHub Release from the tag with the note containing: change summary,
new interfaces, known issues, the SHA256 of the four assets. Attach
the four assets (the two ISOs, the source zip, the update package).
The release script (`tools/build_release.sh --deep`) gates the
build and regenerates the release data; the Release is created from
its outputs.

**Release gate (2.1.0): the tag must point at the CI-green commit.
Never tag a red commit.**

**Release-chain checks (3.0.0-WP-11b-realtek-wired-nic-fix5,
`tools/release_checks.py`).** The tag and the assets are checked, not
assumed - run before the Release is created, each check stops on a
list of what is wrong:

```
python3 tools/release_checks.py tag <version> v<version>
python3 tools/release_checks.py evidence docs/release/<closing report>.md KNOWN_ISSUES.md
python3 tools/release_checks.py ci
```

- `tag` reads the record `tools/build_release.sh` writes after its
  last gate (`dist/asset-source-<version>.txt`: the HEAD commit, the
  uncommitted paths, the build number, the digest of the four
  assets). The tag's commit must be the recorded commit, the recorded
  tree must have been clean, and the assets on disk must still hash to
  the recorded digests - the bytes about to be uploaded are the bytes
  that passed the gates.
- `evidence` takes the documents that speak for the release (the
  closing report, KNOWN_ISSUES.md): every `evidence/...` path they
  name must exist and be tracked by git.
- `ci` compares the generated CI granularity record of
  [ci-gates](ci-gates.md) with `.github/workflows/*.yml`.

**Boundary scan (3.0.0-WP-11b-realtek-wired-nic-fix5).**
`tools/audit/scan_privacy.sh` scans the working tree and, with
`--site <dir>`, the built site against the word list
`tools/audit/internal-env-words.txt`; a hit outside the three tool
definition files is a stop. `tools/build_release.sh` runs it on the
tree before the site build and stops on a hit. The name of a
non-public repository is not in the shipped word list; a scan by hand
passes it as a local `--words` extension (the shipped list plus that
line).

The record is written by `record` at the build the tag is created on:
after `tools/build_release.sh` passed its gates and its release data
is committed, the four assets are built once more on the clean release
commit, `record` runs there, the tag is created on that commit, and
`tag` checks the pair before anything is uploaded.

## 6. Website + wiki

```
tools/update_website.sh    (versions/hashes/downloads on the site)
tools/sync_wiki.sh         (docs/ -> the GitHub Wiki)
```

Gate: the live site shows the new version, the SHA256 of the four
assets match the Release, downloads resolve HTTP 200 and hash-verify, and the
site stats block is REGENERATED from `docs/data/*.json` (never
copied from a stale block - the 2.0.0 site shipped a stale 130,011
line count that way).

## 7. The 12-point check

1. The public repo's remote HEAD matches local.
2. The tag exists on the public repo and points at a CI-green commit.
3. Author identity on every release commit.
4. gh-pages updated (live site serves the new version).
5. update.json: version + build + package_sha256 (both copies -
   website/ top level AND website/public/ - byte-identical).
6. Three-way asset hashes: local = Release API digest = live
   download.
7. Website numbers (commands/interfaces/lines) match
   `docs/data/*.json` (regenerated, not copied).
8. The gates in step 4 all green (paste the outputs, skip counts
   declared).
9. Token hygiene (only last-4 ever shown).
10. Whole-repo number consistency: 327 commands (316 ring-3 programs +
    12 ush built-ins; `help` is both and is counted once) / 20 categories /
    239 L1SVC ops / 54 syscalls / the
    current stats.json line count (recomputed every release; never a
    stale figure).
11. CI green on the release commit (and on the tagged commit).
12. `tools/release_checks.py tag` passed (the tag is the source of the
    four assets), `evidence` passed on the closing report and
    KNOWN_ISSUES.md, `ci` passed (see §5).
13. `tools/audit/scan_privacy.sh` ended with 0 hits outside the tool
    definition files on the tree and on the built site (see §5).

## 9. Report

The delivery report quotes: build evidence (local + CI), all gate
outputs, push outputs (public + private), the Release URL, the site
URL, the SHA256 of the four assets, and the honest-deviation list.
