#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS - the evidence of the dropped-drive-select fault injection,
# produced in one go (WP-11b-fix2 local aid, promoted to tools/ in
# WP-11b-fix3, KI-WP11B-34):
#   1. the injection matrix of a "before" ISO (one boot per delay),
#   2. the injection matrix of the ISO under test,
#   3. one traced boot of each (QEMU -d trace:ide_*) with the registers'
#      sequence condensed by trace_excerpt.py.
# Every boot is classified from the guest's own serial log.
#
# Usage: injection_evidence.sh <before-iso> <test-iso> <evidence-dir> \
#            [all|traces] [before-label] [test-label]
# "traces" runs the traced boots only.  Env: OC_TOOLS, EVN_SHIM, BOOT_WAIT
# as for injection_matrix.sh; TRACE_DELAYS="before-delay test-delay" sets
# the two traced delays in microseconds (default "3000 300000").
set -u
OLD="${1:?before iso}"; REL="${2:?test iso}"; EV="${3:?evidence dir}"
[ -f "$OLD" ] && [ -f "$REL" ] || { echo "an ISO path does not exist" >&2; exit 2; }
MODE="${4:-all}"
L_OLD="${5:-before}"; L_REL="${6:-test}"
T="${OC_TOOLS:-$HOME/opt/extract}"
HERE="$(cd "$(dirname "$0")" && pwd)"
export LD_LIBRARY_PATH=$T/usr/lib/x86_64-linux-gnu:$T/lib/x86_64-linux-gnu
Q=$T/usr/bin/qemu-system-x86_64
WAIT="${BOOT_WAIT:-30}"
TRACES="${TRACE_DELAYS:-3000 300000}"
# every path absolute: the script changes directory below
EV="$(mkdir -p "$EV" && cd "$EV" && pwd)" || exit 2
OLD="$(readlink -f -- "$OLD")"; REL="$(readlink -f -- "$REL")"
EVN="$EV/boots"
mkdir -p "$EVN"
cd "$EV" || exit 2

sha() { sha256sum "$1" | cut -c1-64; }
{
    echo "# provenance of the two ISOs (sha256)"
    echo "# before: $(sha "$OLD")   $1"
    echo "# test:   $(sha "$REL")   $2"
    echo "# date: $(date -u +%FT%TZ)"
} > provenance.txt

if [ "$MODE" = all ]; then
    bash "$HERE/injection_matrix.sh" "$OLD" "$L_OLD" "$EVN" 0 1500 3000 6000 15000 25000 50000 100000 300000
    bash "$HERE/injection_matrix.sh" "$REL" "$L_REL" "$EVN" 0 1500 3000 6000 15000 25000 50000 100000 300000
    mv "$EVN/$L_OLD-matrix.txt" "$EVN/$L_REL-matrix.txt" "$EV"/
fi
SHIM="${EVN_SHIM:-$EVN/evn-delay.so}"
if [ ! -e "$SHIM" ]; then
    "${CC:-cc}" -O2 -shared -fPIC -o "$SHIM" "$HERE/evn_delay.c" -ldl -lpthread || exit 2
fi

trace_boot() {   # trace_boot <iso> <delay-us> <label>
    local iso=$1 d=$2 l=$3 pid s k
    rm -f "$EV/$l.trace.full"
    LD_PRELOAD="$SHIM" EVN_DELAY_US=$d \
    "$Q" -m 512M -cdrom "$iso" -boot d -no-reboot -L "$T/usr/share/qemu" -L "$T/usr/share/seabios" \
        -display none -serial "file:$EV/$l.serial.txt" -monitor none \
        -d trace:ide_* -D "$EV/$l.trace.full" -msg timestamp=on > "$EV/$l.stdout" 2>&1 &
    pid=$!
    sleep "$WAIT"
    kill $pid 2>/dev/null
    wait $pid 2>/dev/null
    s=$(tr -d '\r' < "$EV/$l.serial.txt")
    if ! grep -q "ush> " "$EV/$l.serial.txt"; then k="NO-PROMPT"
    elif grep -q "root: NO MEDIUM" "$EV/$l.serial.txt"; then k="NO-MEDIUM"
    else k="NORMAL"; fi
    printf '%s: delay %s us -> %s; %s\n' "$l" "$d" "$k" "$(printf '%s' "$s" | grep -a -o 'L1 apps: [^\n]*' | head -1 | cut -c1-50)" >> "$EV/trace-boots.txt"
    python3 "$HERE/trace_excerpt.py" "$EV/$l.trace.full" "$EV/$l.txt" 200
    rm -f "$EV/$l.trace.full"
}
echo "# the traced boots (QEMU -d trace:ide_* -D <file> -msg timestamp=on, $WAIT s each)" > "$EV/trace-boots.txt"
set -- $TRACES
trace_boot "$OLD" "$1" "trace-$L_OLD-$1us"
trace_boot "$REL" "$2" "trace-$L_REL-$2us"
cat "$EV/trace-boots.txt"
