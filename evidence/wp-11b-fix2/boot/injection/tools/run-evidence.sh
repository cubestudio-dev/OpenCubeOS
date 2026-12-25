#!/usr/bin/env bash
# WP-11b-fix2 (local aid): the evidence of the dropped-drive-select fault
# injection, produced in one go:
#   1. the injection matrix of the superseded candidate's ISO (build 659,
#      rebuilt from its commit in a separate worktree),
#   2. the injection matrix of the release ISO,
#   3. one traced boot of each (QEMU -d trace:ide_*) with the registers'
#      sequence condensed by fix2_trace_excerpt.py.
# Every boot is classified from the guest's own serial log.
#
# Usage: fix2_injection_evidence.sh <old-iso> <release-iso> <evidence-dir> [traces]
set -u
OLD="${1:?old iso}"; REL="${2:?release iso}"; EV="${3:?evidence dir}"
T=/home/z/my-project/download/toolchain
SCRIPTS="$(cd "$(dirname "$0")" && pwd)"
export LD_LIBRARY_PATH=$T/usr/lib/x86_64-linux-gnu:$T/usr/lib/x86_64-linux-gnu:$T/lib/x86_64-linux-gnu
Q=$T/usr/bin/qemu-system-x86_64
EVN="$EV/boots"
mkdir -p "$EVN"
cd "$EV" || exit 2

sha() { sha256sum "$1" | cut -c1-64; }
{
    echo "# provenance of the two ISOs (sha256)"
    echo "# old:      $(sha "$OLD")   $1"
    echo "# release:  $(sha "$REL")   $2"
    echo "# date: $(date -u +%FT%TZ)"
} > provenance.txt

if [ "${4:-all}" = all ]; then      # a 4th argument of "traces" runs the traced boots only
    bash "$SCRIPTS/fix2_injection_matrix.sh" "$OLD" build659 "$EVN" 0 1500 3000 6000 15000 25000 50000 100000 300000
    bash "$SCRIPTS/fix2_injection_matrix.sh" "$REL" release "$EVN" 0 1500 3000 6000 15000 25000 50000 100000 300000
    mv "$EVN"/build659-matrix.txt "$EVN"/release-matrix.txt "$EV"/
fi

trace_boot() {   # trace_boot <iso> <delay-us> <label>
    local iso=$1 d=$2 l=$3 pid s
    rm -f "$EV/$l.trace.full"
    LD_PRELOAD="${EVN_SHIM:-/home/z/projects/OpenCubeOS/work/scratch-fix2/evn-delay.so}" EVN_DELAY_US=$d \
    "$Q" -m 512M -cdrom "$iso" -boot d -no-reboot -L "$T/usr/share/qemu" -L "$T/usr/share/seabios" \
        -display none -serial "file:$EV/$l.serial.txt" -monitor none \
        -d trace:ide_* -D "$EV/$l.trace.full" -msg timestamp=on > "$EV/$l.stdout" 2>&1 &
    pid=$!
    sleep 30
    kill $pid 2>/dev/null
    wait $pid 2>/dev/null
    s=$(tr -d '\r' < "$EV/$l.serial.txt")
    if ! grep -q "ush> " "$EV/$l.serial.txt"; then k="NO-PROMPT"
    elif grep -q "root: NO MEDIUM" "$EV/$l.serial.txt"; then k="NO-MEDIUM"
    else k="NORMAL"; fi
    printf '%s: delay %s us -> %s; %s\n' "$l" "$d" "$k" "$(printf '%s' "$s" | grep -a -o 'L1 apps: [^\n]*' | head -1 | cut -c1-50)" >> "$EV/trace-boots.txt"
    python3 "$SCRIPTS/fix2_trace_excerpt.py" "$EV/$l.trace.full" "$EV/$l.txt" 200
    rm -f "$EV/$l.trace.full"
}
echo "# the traced boots (QEMU -d trace:ide_* -D <file> -msg timestamp=on, 30 s each)" > "$EV/trace-boots.txt"
trace_boot "$OLD" 3000 trace-build659-3000us
trace_boot "$REL" 300000 trace-release-300000us
cat "$EV/trace-boots.txt"
ls -la "$EV" | head -30
