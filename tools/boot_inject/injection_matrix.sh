#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS - boot fault injection on the emulator: one boot of an ISO
# per main-loop notification delay, classified from the guest's own serial
# log.  Written for WP-11b-fix2 as a local aid (it produced
# the archived evidence of WP-11b-fix2), promoted to tools/ in
# WP-11b-fix3
# (KI-WP11B-34).
#
# The delay is applied by evn_delay.c next to this script (LD_PRELOAD into
# QEMU): every eventfd notification of the emulator's main loop is
# forwarded late by <delay> microseconds, so a software reset of an IDE
# channel - which QEMU applies in a bottom half of that main loop - stays
# pending for at least that long while the virtual CPU runs on.  0 = no
# injection.
#
# Usage: injection_matrix.sh <iso> <label> <out-dir> <delay-us> [delay-us ...]
# Output: <out-dir>/<label>-<delay>us.serial.txt (whole serial log),
#         <out-dir>/<label>-<delay>us.stdout (QEMU stderr: the shim's line),
#         <out-dir>/<label>-matrix.txt (one line per boot).
# Env:   OC_TOOLS   toolchain root holding usr/bin/qemu-system-x86_64
#                   (default: $HOME/opt/extract)
#        EVN_SHIM   an existing evn-delay.so; default: built from evn_delay.c
#                   into <out-dir> (cc -O2 -shared -fPIC -ldl -lpthread)
#        BOOT_WAIT  seconds one boot may take (default 30)
# Refuses to start while any qemu-system-x86_64 is running: a loaded host
# changes the timing these boots are meant to measure.
set -u
ISO="${1:?iso}"; LABEL="${2:?label}"; OUT="${3:?out dir}"; shift 3
[ -f "$ISO" ] || { echo "no such ISO: $ISO" >&2; exit 2; }
ISO="$(readlink -f -- "$ISO")"
HERE="$(cd "$(dirname "$0")" && pwd)"
T="${OC_TOOLS:-$HOME/opt/extract}"
WAIT="${BOOT_WAIT:-30}"
export LD_LIBRARY_PATH=$T/usr/lib/x86_64-linux-gnu:$T/lib/x86_64-linux-gnu
Q=$T/usr/bin/qemu-system-x86_64
mkdir -p "$OUT"
if [ ! -x "$Q" ]; then
    echo "no qemu-system-x86_64 under OC_TOOLS=$T" >&2; exit 2
fi
if [ -n "$(pgrep -f qemu-system-x86_64 || true)" ]; then
    echo "refusing to start: QEMU guests are already running" >&2; exit 2
fi
SHIM="${EVN_SHIM:-$OUT/evn-delay.so}"
if [ ! -e "$SHIM" ] || [ "$HERE/evn_delay.c" -nt "$SHIM" ]; then
    "${CC:-cc}" -O2 -shared -fPIC -o "$SHIM" "$HERE/evn_delay.c" -ldl -lpthread || exit 2
fi
M="$OUT/$LABEL-matrix.txt"
{
    echo "# $LABEL: one boot per main-loop notification delay (fault injection on the emulator, tools/boot_inject/evn_delay.c)"
    echo "# date: $(date -u +%FT%TZ)   ISO: $(sha256sum "$ISO" | cut -c1-64)"
    echo "# delay 0 = no injection.  classification from the guest's own serial log."
} > "$M"
for D in "$@"; do
    n="$OUT/$LABEL-$D"
    if [ "$D" = 0 ]; then
        "$Q" -m 512M -cdrom "$ISO" -boot d -no-reboot -L "$T/usr/share/qemu" -L "$T/usr/share/seabios" \
            -display none -serial "file:$n.serial.txt" -monitor none > "$n.stdout" 2>&1 &
    else
        LD_PRELOAD=$SHIM EVN_DELAY_US=$D "$Q" -m 512M -cdrom "$ISO" -boot d -no-reboot \
            -L "$T/usr/share/qemu" -L "$T/usr/share/seabios" \
            -display none -serial "file:$n.serial.txt" -monitor none > "$n.stdout" 2>&1 &
    fi
    pid=$!
    sleep "$WAIT"
    kill $pid 2>/dev/null
    wait $pid 2>/dev/null
    s=$(tr -d '\r' < "$n.serial.txt")
    if ! grep -q "ush> " "$n.serial.txt"; then kind="NO-PROMPT"
    elif grep -q "root: NO MEDIUM" "$n.serial.txt"; then kind="NO-MEDIUM"
    else kind="NORMAL"; fi
    l1=$(printf '%s' "$s" | grep -a -o "L1 apps: [^\n]*" | head -1 | cut -c1-60)
    blk=$(printf '%s' "$s" | grep -a -o "block devices: [0-9]*" | head -1)
    retry=$(printf '%s' "$s" | grep -a -c "atapi: no drive found")
    shim=$(grep -a "evn-delay" "$n.stdout" | head -1)
    printf '%-9s %-12s %-22s %-24s pass-retry-lines=%s %s\n' "$D" "$kind" "$l1" "$blk" "$retry" "$shim" >> "$M"
done
cat "$M"
