#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS - v1.0.0 release tooling
# File: tools/build_release.sh
# Purpose: the one-command release builder - the SOP's steps 1-5
#          (docs/release/process.md) executed and gated:
#
#            1. clean build (make all)             - 0 warnings gate
#            2. reproducible-check                 - byte-identical gate
#            3. boot gates (BIOS + UEFI, L1 program run on each) - via QEMU
#            4. deep gates (regression 28, E2E 14) - optional --deep
#            5. version the website data + docs data
#            6. placeholder gate on the release documents - stops here
#               when a document or page carries a marker of unfinished
#               content, before the site build can bake it in
#
#          It does NOT push anything: review the outputs, then run the
#          release chain (tag, Release upload, website, wiki, mirror)
#          manually or with your own tooling - deliberate asymmetry.
#          7. CI granularity record (tools/release_checks.py ci): the
#             generated record of what CI checks must equal the workflow
#             files; a stale one stops the run before the site build.
#             The tag / asset-source checks of the same tool belong to
#             the tag step of the chain (docs/release/process.md, step 5).
#          8. boundary scan (tools/audit/scan_privacy.sh) over the working
#             tree with the shipped word list: one hit outside the tool
#             definitions stops the run before the site build; after the
#             site build the built site is scanned the same way.  The name
#             of a non-public repository is not in the shipped list; it is
#             passed as a local --words extension when the scan runs by hand.
#          Every gate stops the run: nothing is scored or skipped.
#
# Usage: tools/build_release.sh <version> [--deep]
#        (version example: 1.0.0)

set -euo pipefail

OC_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$OC_ROOT"

VER="${1:?usage: build_release.sh <version> [--deep]}"
DEEP=0
[ "${2:-}" = "--deep" ] && DEEP=1

echo "=============================================="
echo " build_release: $VER  (deep=$DEEP)"
echo "=============================================="

# ---- 0. pre-flight ---------------------------------------------------
git status --porcelain | head -5
if [ -n "$(git status --porcelain)" ]; then
    echo "build_release: WARNING - uncommitted changes listed above"
fi
if git rev-parse -q --verify "refs/tags/$VER" >/dev/null 2>&1; then
    echo "build_release: tag $VER already exists - refusing" >&2
    exit 1
fi
git config user.name | grep -q cubestudio-dev \
    || { echo "build_release: git identity is not cubestudio-dev" >&2; exit 1; }

# ---- 1. build --------------------------------------------------------
echo "== [1/6] clean build (make all) =="
make clean >/dev/null
make -j"$(nproc)" all
ls -l build/opencube.iso dist/*.zip dist/*-update.tar.gz 2>/dev/null || true

# ---- 2. reproducibility ----------------------------------------------
echo "== [2/6] reproducible-check =="
make reproducible-check

# ---- 3. boot gates ---------------------------------------------------
echo "== [3/6] boot gates =="
# `reproducible-check` above runs `make clean` twice and only rebuilds the
# bare `kernel` target, so it DELETES the ISO that step 1 produced.  The
# boot gates boot that ISO, so rebuild it here - without this the gate
# fails with "QEMU produced NO serial output" purely because the file is
# missing (observed on the WP-10d release run, rc=1 with
# "Could not open 'build/opencube.iso': No such file or directory").
# `make clean` removes BOTH build/ and dist/ (Makefile:648-649), so after
# reproducible-check the release assets staged by step 1 are gone too -
# not just the ISO.  Step 5 needs dist/OpenCubeOS-src-<ver>.zip and
# dist/OpenCubeOS-<ver>-update.tar.gz, and previously died with
# "update_website: no SRC zip" for exactly that reason.  Restage every
# artifact the release needs, not only the ISO.
_need_restage=0
for f in build/opencube.iso build/ocse.iso "dist/OpenCubeOS-src-$VER.zip" \
         "dist/OpenCubeOS-$VER-update.tar.gz"; do
    [ -f "$f" ] || _need_restage=1
done
if [ "$_need_restage" = "1" ]; then
    echo "  (reproducible-check's 'make clean' removed the staged assets; restaging)"
    make -j"$(nproc)" iso src-zip ota ocse-iso
    for f in build/opencube.iso build/ocse.iso \
             "dist/OpenCubeOS-src-$VER.zip" \
             "dist/OpenCubeOS-$VER-update.tar.gz"; do
        [ -f "$f" ] || { echo "boot gates: failed to restage $f" >&2; exit 1; }
    done
    # update_website.sh needs the dev-channel OCSE medium as
    # dist/ocse-*.iso (it hard-errors without it: "no OCSE ISO for the
    # dev channel").  build_ocse_iso.sh only writes build/ocse.iso, so
    # publish a dated copy into dist/ - nothing else ever did this, which
    # is why the release chain could not finish step 5.
    cp -f build/ocse.iso "dist/ocse-$VER.iso"
fi
source "${OC_TOOLS:-/usr}/usr/share/qemu/../dev/null" 2>/dev/null || true
[ -n "${OC_TOOLS:-}" ] || OC_TOOLS=/usr
QEMU="$OC_TOOLS/usr/bin/qemu-system-x86_64"
[ -x "$QEMU" ] || QEMU="$(command -v qemu-system-x86_64)"
DATADIR="$OC_TOOLS/usr/share/qemu"
[ -d "$DATADIR" ] || DATADIR=/usr/share/qemu
# WP-11b: in a dpkg -x extraction root (OC_TOOLS=<root>) the PC BIOS ships in
# <root>/usr/share/seabios, not in the qemu data directory (Debian layout).
# With only DATADIR on the command line QEMU stops before a single serial
# byte ("could not load PC BIOS 'bios-256k.bin'", rc=1) and this gate reports
# "NO serial output" although the ISO is fine; every other gate in the tree
# passes both -L directories. Add the second one when it exists (a system
# install also finds the BIOS through its compiled-in firmware path).
SEABIOSDIR="$(dirname "$DATADIR")/seabios"
[ -d "$SEABIOSDIR" ] || SEABIOSDIR=""
export LD_LIBRARY_PATH="$OC_TOOLS/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

# WP-11b-realtek-wired-nic-fix2 (KI-WP11B-19): the boot gate.  Until this
# package it grepped two banner lines out of a serial log file - and the
# banner is printed by ush itself, so a machine that came up with a shell
# and could start NO L1 program at all (q35) passed.  The gate now drives
# the booted system over its serial console (tools/boot_l1_gate.py, standard
# library only): banner lines, the OCRMECL boot chain marker, L1 programs
# counted on the medium, a real root medium, the "ush>" prompt, an L1
# program really run (`hello`) and `uname -a` naming this tree's release.
# Every line it judges comes from the console of THIS boot (BUG #63: the
# gate used to grep a fixed /tmp/rel_boot.log, so a stale log from an
# earlier run could pass it); the transcript is kept per mode under
# evidence/ for the record.
boot_gate() {   # boot_gate <bios|uefi> [gate arguments...]
    local mode="$1"; shift
    python3 tools/boot_l1_gate.py build/opencube.iso --mode "$mode" \
        --qemu "$QEMU" --datadir "$DATADIR" ${SEABIOSDIR:+--seabiosdir "$SEABIOSDIR"} \
        --log "evidence/release-boot-gate-$mode.log" "$@"
}
boot_gate bios && echo "    BIOS boot gate: PASS (banner + L1 program run)" \
    || { echo "    BIOS boot gate: FAIL (evidence/release-boot-gate-bios.log)" >&2; exit 1; }
# UEFI via pflash (CODE + writable VARS copy): the plain -bios form
# silently fails to run the payload on current OVMF builds.
# OC_TOOLS is the QEMU tool root; when it is "/usr" the "$OC_TOOLS/usr/..."
# spelling below yields "/usr/usr/share/..." which does not exist, so the
# pflash drive failed to open and QEMU exited before producing any serial
# output - the UEFI gate then reported "FAIL" with an EMPTY log while the
# same command run by hand booted fine.  Resolve the real file with an
# existence check instead of assuming the layout.
OVMF_CODE="${OVMF_FD:-}"
if [ -z "$OVMF_CODE" ]; then
    for cand in "$OC_TOOLS/usr/share/OVMF/OVMF_CODE_4M.fd" \
                "$OC_TOOLS/share/OVMF/OVMF_CODE_4M.fd" \
                /usr/share/OVMF/OVMF_CODE_4M.fd \
                /usr/share/edk2/ovmf/OVMF_CODE.fd; do
        [ -f "$cand" ] && { OVMF_CODE="$cand"; break; }
    done
fi
[ -n "$OVMF_CODE" ] || { echo "boot gates: no OVMF CODE image found (set OVMF_FD)" >&2; exit 1; }
OVMF_VARS="${OVMF_CODE/OVMF_CODE_/OVMF_VARS_}"
[ -f "$OVMF_VARS" ] || OVMF_VARS=/usr/share/OVMF/OVMF_VARS_4M.fd
[ -f "$OVMF_VARS" ] || { echo "boot gates: no OVMF VARS image found" >&2; exit 1; }
echo "  OVMF CODE: $OVMF_CODE"
echo "  OVMF VARS: $OVMF_VARS"
cp -f "$OVMF_VARS" /tmp/rel_ovmf_vars.fd
# The UEFI track is the q35 machine - the one where, before this
# package, no L1 program started at all.  The gate proves L1 runs on it.
boot_gate uefi --machine q35 \
    --pflash "$OVMF_CODE" /tmp/rel_ovmf_vars.fd \
    && echo "    UEFI boot gate (q35): PASS (banner + L1 program run)" \
    || { echo "    UEFI boot gate (q35): FAIL (evidence/release-boot-gate-uefi.log)" >&2; exit 1; }

# ---- 4. deep gates (opt-in; release runs MUST use --deep) ------------
if [ "$DEEP" = "1" ]; then
    echo "== [4/6] deep gates =="
    python3 tools/run_fix4_regression.py build/opencube.iso \
        evidence/release_regression.log | tail -2
    # WP-11b-realtek-wired-nic-fix5 (KI-WP10D-05): the gate is no longer
    # stale.  Its assertions were updated for the 3.0.0 user plane (S10
    # alarms_text JSON, S11 banner text at the ush prompt, the second-boot
    # marker) and the /var/log channel it needs is mounted by the kernel
    # again (fs_root_mount_varlog); the gate measures 14/14 on this tree.
    # It is a release gate like every other one: a failed scenario fails
    # the release.  Run it for the RECORD as well.
    wp12_log=evidence/release_wp12_e2e.txt
    python3 tools/wp12_watchdog_logging_e2e.py build/opencube.iso \
        > "$wp12_log" 2>&1 \
        || { echo "  WP-12 watchdog_logging E2E: FAIL - $(grep -oE '[0-9]+/[0-9]+ scenarios PASS \([0-9]+ failed\)' "$wp12_log" | tail -1)" >&2; \
             echo "    see $wp12_log for the per-scenario verdicts" >&2; exit 1; }
    echo "  WP-12 watchdog_logging E2E: $(grep -oE '[0-9]+/[0-9]+ scenarios PASS' "$wp12_log" | tail -1)"
else
    echo "== [4/6] deep gates SKIPPED (run with --deep for a release) =="
fi

# ---- 5. website + docs data -------------------------------------------
echo "== [5/6] release data =="
# The kernel banner, uname and the OTA manifest all compare build ids
# NUMERICALLY (BUG-0347).  The kernel's id is `git rev-list --count HEAD`
# + OC_KERNEL_BUILD_OFFSET (Makefile:115-116, the +21 alignment).  This
# script used the raw count, so the website/OTA manifest published a build
# id 21 LOWER than the kernel it described - an installed machine running
# that very release would see the "new" manifest as a DOWNGRADE and skip
# it.  Take the offset from the Makefile so the two can never drift.
OC_KERNEL_BUILD_OFFSET=$(sed -n 's/^OC_KERNEL_BUILD_OFFSET *:= *\([0-9]*\).*/\1/p' Makefile | head -1)
BUILD_NO=$(( $(git rev-list --count HEAD) + ${OC_KERNEL_BUILD_OFFSET:-0} ))
DATE=$(date -u +%F)
# NOTE (WP-10d): the `--pages`/`--pages-zh` flags make gen_api_docs PURGE
# every docs/(zh/)manual/commands/*.md page whose command it does not find
# in its `cmds` table, and it builds that table from a runtime registry
# capture.  The shipped capture (evidence/help_a_runtime.txt) is a build-535
# boot log that contains no registry rows at all, so the table collapses to
# the 9 ush builtins and the run deletes 303 real pages per language - pages
# that exist in the previous release and that the hand-written manual
# (function-dictionary.md and friends) still links to, which then makes
# vitepress fail the site build with 422 dead links.  Until the capture is
# regenerated (it needs a pager-aware `help -a` scrape; see KI-WP10D-07),
# keep the data/manifest regeneration but do NOT let it purge the pages.
# NOTE (WP-10d): the `--pages`/`--pages-zh` flags make gen_api_docs PURGE
# every docs/(zh/)manual/commands/*.md page whose command it does not find
# in its `cmds` table.  Without the registry capture on the command line that
# table holds 9 ush built-ins only, so the run deleted 303 real pages per
# language (KI-WP10D-07).  WP-11b: evidence/help_a_runtime.txt is a fresh
# pager-aware `help -a` capture again (314 rows), and the data generation now
# takes it as the L1 registry as well (`--l1-registry`, the same two inputs
# `make api-docs` passes).  Before that this step silently rewrote
# docs/data/commands.json and INTERFACES.md to "9 commands" - which the
# website's stats block then published.  The `--pages` flags stay off here
# on purpose: pages are regenerated by hand with `make`-equivalent flags
# and committed, never purged by a release run.
python3 tools/gen_api_docs.py --help-capture evidence/help_a_runtime.txt --l1-registry evidence/help_a_runtime.txt --md
# WP-11b-fix3: the generated parts of MANIFEST.md (the tree, the version
# paragraph, the line-count section) come from the same data files.
python3 tools/gen_manifest.py
# WP-11b-fix3 (KI-WP11B-29, the root cause): the docs-center mirrors of the
# root documents belong to the release flow.  The gen_api_docs.py call above
# rewrites the English mirrors (docs/root/) from the root files; the Chinese
# mirrors (docs/zh/root/) are rebuilt here from the same root files through
# the translation memory (tools/docs/zh_root_tm.json), so neither mirror can
# carry a root file's old content into the site.  The run records its
# coverage per document in evidence/presentation-audit/zh-mirror-report.txt; a root
# section changed without a translation shows up there as "title only" or
# "English verbatim" (the page then carries the English body under a visible
# marker) - never silent.  Chinese bodies are written into the translation
# memory, never into docs/zh/root/.
python3 tools/docs/gen_zh_root.py
# WP-11b-fix3: the history surfaces are generated, not hand-kept either.
# docs/data/releases.json is the published-Release index (Releases API); a
# network failure keeps the committed copy and is said.  The website history
# is then checked against that index and against the bilingual summaries in
# docs/data/history-summaries.json (a Release without a summary stops the
# build), and the Docs history indexes, the current-release pointer page and
# the Docs sidebar are regenerated from the pages on disk.  The row of the
# release being built is written into history-summaries.json by its closing
# step and is picked up at the next run.
python3 tools/audit/fetch_release_index.py \
    || echo "WARNING: fetch_release_index failed; using the committed docs/data/releases.json"
python3 tools/gen_history_data.py --check
python3 tools/gen_history_index.py
tools/update_website.sh "$VER" "$BUILD_NO" "$DATE"
python3 tools/gen_history_index.py          # the current-release pointer follows update.json

# ---- 6. release documents: placeholder gate --------------------------
# WP-11b-fix2 (4.7).  In WP-11b-fix1 the first site publish built the
# working-tree draft of the closing report into Docs and put it online:
# nothing between the text and the site build could tell a finished page
# from a draft.  The documents this release is about to build are read
# first, and a marker of unfinished content (TODO, a 待定 note, a draft
# note) stops the release HERE, before website/build.sh runs.  Scope: the
# core document set (README, KNOWN_ISSUES, release / history / report
# pages, the website's own pages and manifests) plus every document git
# reports as changed since the nearest tag - committed or not, because
# the working tree is what the build reads.  Legitimate mentions of a
# marker word are recorded, with a reason, in tools/placeholder_allow.txt
# and are printed on every run.  tools/publish_site.py runs the same gate
# on the pages it is about to upload.
echo "== [6/6] release documents: placeholder gate =="
PLACEHOLDER_SINCE="$(git describe --tags --abbrev=0 2>/dev/null || true)"
if ! python3 tools/check_placeholders.py ${PLACEHOLDER_SINCE:+--since "$PLACEHOLDER_SINCE"}; then
    echo "  placeholder gate: FAIL - a document or page of this release carries a marker" >&2
    echo "  of unfinished content; nothing was built or published.  Fix the text, or record" >&2
    echo "  a legitimate mention with its reason in tools/placeholder_allow.txt." >&2
    exit 1
fi

# ---- 6b. CI granularity record -----------------------------------------
# WP-11b-realtek-wired-nic-fix5: the record of what CI checks at which
# granularity (docs/release/ci-gates.md and its Chinese mirror) is
# generated from .github/workflows by tools/release_checks.py.  A workflow
# changed without refreshing the record stops the release HERE, before the
# site build bakes the stale record in.  The tag / asset-source pair is
# checked at the tag step of the chain (`release_checks.py record` then
# `tag`, docs/release/process.md section 5).
if ! python3 tools/release_checks.py ci; then
    echo "  CI granularity record: FAIL - the release would publish a stale record of CI" >&2
    exit 1
fi

# WP-11b-fix5: traces of the working environment (word list
# tools/audit/internal-env-words.txt) stop the run before the site build
# bakes them in; git-ignored files are not part of the surface.
if ! bash tools/audit/scan_privacy.sh > build/release-boundary-scan.txt 2>&1; then
    echo "  boundary scan: FAIL - the tree or the site would publish a trace of the working environment" >&2
    command grep '^{' build/release-boundary-scan.txt | cut -c1-160 >&2
    exit 1
fi
echo "  boundary scan: 0 hits outside the tool definitions"

website/build.sh

# WP-11b-fix5: the built site is scanned with the same word list; the site
# carries no tool definition file, so one hit is one hit.
bash tools/audit/scan_internal_env.sh --root website/out --words tools/audit/internal-env-words.txt \
    --out build/release-boundary-scan-site.txt
if [ -s build/release-boundary-scan-site.txt ]; then
    echo "  boundary scan (site): FAIL - the built site would publish a trace of the working environment" >&2
    cut -c1-160 build/release-boundary-scan-site.txt >&2
    exit 1
fi
echo "  boundary scan (site): 0 hits"

echo "=============================================="
echo " build_release: ALL GATES PASSED"
echo "   version : $VER"
echo "   build   : $BUILD_NO"
echo "   date    : $DATE"
echo "   artifacts:"
sha256sum build/opencube.iso dist/OpenCubeOS-*.zip \
    dist/OpenCubeOS-*-update.tar.gz
echo " Next: tag $VER, push, create the Release, deploy out/, sync wiki."
echo "=============================================="
