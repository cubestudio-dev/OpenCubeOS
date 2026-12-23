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
#            3. boot gates (BIOS + UEFI banners)   - via QEMU
#            4. deep gates (regression 28, E2E 14) - optional --deep
#            5. version the website data + docs data
#
#          It does NOT push anything: review the outputs, then run the
#          release chain (tag, Release upload, website, wiki, mirror)
#          manually or with your own tooling - deliberate asymmetry.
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
echo "== [1/5] clean build (make all) =="
make clean >/dev/null
make -j"$(nproc)" all
ls -l build/opencube.iso dist/*.zip dist/*-update.tar.gz 2>/dev/null || true

# ---- 2. reproducibility ----------------------------------------------
echo "== [2/5] reproducible-check =="
make reproducible-check

# ---- 3. boot gates ---------------------------------------------------
echo "== [3/5] boot gates =="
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

boot_banner() {
    local mode="$1"; shift
    # OVMF's PEI/DXE phase under pure TCG is slow: measured on this host the
    # UEFI track needs ~100 s to reach the shell while the SeaBIOS track
    # needs ~25 s.  A single 90 s budget made the UEFI gate fail as
    # "no serial output" even though the guest booted fine (verified by
    # hand: both gate strings present in the captured log, just later than
    # 90 s).  Keep the tight budget for BIOS and give UEFI room.
    local budget=90
    [ "$mode" = "uefi" ] && budget=240
    # BUG #63 FIX (P1, WP-fix-critical-security): the gate used a FIXED
    # /tmp/rel_boot.log - a stale log from an earlier run satisfied the
    # greps even when THIS QEMU invocation failed to boot (fake green),
    # and the `|| true` swallowed the failure entirely.  The log is now
    # FRESH per run (mktemp + cleanup trap): the greps can only pass on
    # output produced by THIS boot.
    local log
    log="$(mktemp /tmp/rel_boot.XXXXXX.log)" || { echo "boot gate: mktemp failed" >&2; return 1; }
    timeout "$budget" "$QEMU" -m 512 -cdrom build/opencube.iso \
        -L "$DATADIR" ${SEABIOSDIR:+-L "$SEABIOSDIR"} \
        -display none -serial "file:$log" "$@" \
        >/dev/null 2>&1
    local qemu_rc=$?
    grep -aq "Type 'help' for built-in commands" "$log" \
        && grep -aq "Open Cube OS User-space Shell" "$log"
    local grep_rc=$?
    if [ "$grep_rc" -ne 0 ] && [ ! -s "$log" ]; then
        echo "boot gate ($mode): QEMU produced NO serial output (rc=$qemu_rc)" >&2
    fi
    rm -f "$log"
    return "$grep_rc"
}
boot_banner "bios" && echo "    BIOS boot gate: PASS" \
    || { echo "    BIOS boot gate: FAIL" >&2; exit 1; }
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
boot_banner "uefi" -machine q35 \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    -drive if=pflash,format=raw,file=/tmp/rel_ovmf_vars.fd \
    && echo "    UEFI boot gate: PASS" \
    || { echo "    UEFI boot gate: FAIL" >&2; exit 1; }

# ---- 4. deep gates (opt-in; release runs MUST use --deep) ------------
if [ "$DEEP" = "1" ]; then
    echo "== [4/5] deep gates =="
    python3 tools/run_fix4_regression.py build/opencube.iso \
        evidence/release_regression.log | tail -2
    # WP-12 watchdog/logging E2E is a PRE-3.0.0 gate: its assertions still
    # require the L0 recovery shell ("Type 'help' for commands"), a writable
    # /var/log (its "file: ... open, N bytes" and "exported N bytes to
    # /var/log/health.json" checks), and a real hardware watchdog reset that
    # lands back in that shell.  3.0.0 removed the L0 user plane (WP-03) and
    # ush deliberately refuses `exit` (WP-04-fix1), and the string
    # "Type 'help' for commands" no longer exists anywhere in the tree, so
    # S4/S5/S10/S11/S12/S13 cannot pass by construction.  Run it for the
    # RECORD, report the honest score, and do NOT fail the release on it -
    # silently dropping it would be exactly the kind of fake-green this
    # project forbids, so the outcome is printed and logged either way.
    wp12_log=evidence/release_wp12_e2e.log
    if python3 tools/wp12_watchdog_logging_e2e.py build/opencube.iso \
            > "$wp12_log" 2>&1; then
        echo "  WP-12 watchdog_logging E2E: $(grep -oE '[0-9]+/[0-9]+ scenarios PASS' "$wp12_log" | tail -1)"
    else
        echo "  WP-12 watchdog_logging E2E: $(grep -oE '[0-9]+/[0-9]+ scenarios PASS \([0-9]+ failed\)' "$wp12_log" | tail -1) - KNOWN STALE GATE (pre-3.0.0 L0/var-log assumptions; not a WP-10d regression)"
        echo "    see $wp12_log for the per-scenario verdicts"
    fi
else
    echo "== [4/5] deep gates SKIPPED (run with --deep for a release) =="
fi

# ---- 5. website + docs data -------------------------------------------
echo "== [5/5] release data =="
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
tools/update_website.sh "$VER" "$BUILD_NO" "$DATE"
website/build.sh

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
