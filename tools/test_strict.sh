#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0 */
# Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
# Open Cube OS - 3.0.0-WP-runtime-hardening-and-experience-rebase
# File: tools/test_strict.sh
# Purpose: the STRICT QEMU boot matrix (spec 4.3) - the only accepted
#          proof that the boot chain does not depend on QEMU's
#          default-mode nanny behaviors:
#
#            -cpu qemu64,enforce -machine vmport=off -boot strict=on
#
#          Both firmware tracks of build/opencube.iso must reach the
#          ring-3 ush prompt THROUGH OCRMECL under these arguments.
#
#          WP-11b-realtek-wired-nic-fix2 (KI-WP11B-19): reaching the
#          prompt proved too little - on the q35 machine the shell came
#          up and every L1 program answered "command not found", and a
#          gate that stops at "ush>" calls that green.  Every track now
#          runs tools/boot_l1_gate.py: the same boot, then `hello` (an L1
#          program fork + execve'd from the medium) and `uname -a` (this
#          tree's release) must really run.  Two q35 tracks joined the
#          matrix: SeaBIOS + AHCI and OVMF, the machine the UEFI release
#          gate boots.
#
#          Evidence transcripts (the console of THIS boot, per track)
#          land in
#          evidence/wp-runtime-hardening-and-experience-rebase/strict/.
#
# Usage: bash tools/test_strict.sh        (expects build/opencube.iso)
# Exit:  0 = every track green, 1 = any track failed.
set -e

OC_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$OC_ROOT"
EV="evidence/wp-runtime-hardening-and-experience-rebase/strict"
mkdir -p "$EV"

OC_TOOLS="${OC_TOOLS:-$HOME/opt/extract}"

# Resolve the toolchain layout: the historical default
# (~/opt/extract) is a `dpkg -x` EXTRACTION ROOT, so tools live at
# <root>/usr/bin and firmware at <root>/usr/share.  A system install
# sets OC_TOOLS=/usr and the tools live at /usr/bin DIRECTLY - joining
# "/usr" + "/usr/bin" produced "/usr/usr/bin/qemu-system-x86_64" and the
# strict matrix silently reported RED because QEMU never started (no log
# file was even created).  Detect the shape and fall back to PATH.
_OC_BINDIR="$OC_TOOLS/usr/bin"
_OC_SHAREDIR="$OC_TOOLS/usr/share"
if [ ! -d "$_OC_BINDIR" ] && [ -d "$OC_TOOLS/bin" ]; then
    _OC_BINDIR="$OC_TOOLS/bin"
    _OC_SHAREDIR="$OC_TOOLS/share"
fi
QEMU="$_OC_BINDIR/qemu-system-x86_64"
[ -x "$QEMU" ] || QEMU="$(command -v qemu-system-x86_64 || true)"
OVMF="$_OC_SHAREDIR/ovmf/OVMF.fd"
[ -f "$OVMF" ] || OVMF="$_OC_SHAREDIR/OVMF/OVMF.fd"
[ -f "$OVMF" ] || OVMF="/usr/share/ovmf/OVMF.fd"
export LD_LIBRARY_PATH="$OC_TOOLS/usr/lib/x86_64-linux-gnu:$OC_TOOLS/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

ISO="${1:-build/opencube.iso}"
[ -f "$ISO" ] || { echo "test-strict: FATAL $ISO missing (make iso)" >&2; exit 1; }


run_track() {  # run_track <name> <bios|ovmf> <machine>
    local name="$1" fw="$2" machine="$3"
    local log="$EV/$name.log"
    echo "test-strict: $name booting under: -cpu qemu64,enforce -machine $machine,vmport=off -boot strict=on ($fw)"
    rm -f "$log"
    local mode=bios args=()
    if [ "$fw" = "ovmf" ]; then
        mode=uefi
        args+=(--bios "$OVMF")
    fi
    python3 tools/boot_l1_gate.py "$ISO" --mode "$mode" "${args[@]}" \
        --qemu "$QEMU" --datadir "$OC_TOOLS/usr/share/qemu" \
        --seabiosdir "$OC_TOOLS/usr/share/seabios" --log "$log" \
        --qemu-arg=-cpu --qemu-arg=qemu64,enforce \
        --qemu-arg=-machine --qemu-arg="$machine,vmport=off" \
        --qemu-arg=-boot --qemu-arg=strict=on
    local rc=$?
    if [ $rc -eq 0 ]; then
        echo "test-strict: $name GREEN (OCRMECL -> OCBL -> kernel -> ush -> L1 hello + uname)"
    else
        echo "test-strict: $name RED (rc=$rc) - transcript tail:" >&2
        tail -5 "$log" >&2 || true
    fi
    return $rc
}

# The STRICT pins live in the per-track arguments of run_track.
STRICT="-cpu qemu64,enforce -boot strict=on"

rc=0
run_track strict-bios-bios-seabios bios pc || rc=1
run_track strict-uefi-ovmf ovmf pc || rc=1
# WP-11b-fix2: the q35 machine, where no L1 program started at all
run_track strict-bios-q35-seabios bios q35 || rc=1
run_track strict-uefi-q35-ovmf ovmf q35 || rc=1

if [ $rc -eq 0 ]; then
    echo "test-strict: ALL FOUR TRACKS GREEN under $STRICT (pc + q35, BIOS + UEFI), L1 program run on each"
else
    echo "test-strict: FAILED (see $EV/)" >&2
fi
exit $rc
