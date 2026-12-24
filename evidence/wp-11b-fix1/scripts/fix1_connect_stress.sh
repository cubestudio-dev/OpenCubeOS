#!/bin/bash
# WP-11b-fix1 (KI-WP11B-13): TCP connect stress after a mode switch.
# For each of <boots> fresh boots: DHCP, then (cp) switch the rtl8139 to
# C+ mode with every offload on and connect twice - the first connect
# resolves ARP inside C+ mode - or (np) connect twice in non-Plus mode
# as the control.  One connect = 1 MiB verified against the host peer.
# Usage: fix1_connect_stress.sh <iso> <boots> <out-dir> <cp|np> [port]
export OC_TOOLS=/home/z/my-project/download/toolchain
export PATH=$OC_TOOLS/usr/bin:$PATH
export LD_LIBRARY_PATH=$OC_TOOLS/usr/lib/x86_64-linux-gnu:$OC_TOOLS/usr/lib/x86_64-linux-gnu:$OC_TOOLS/lib/x86_64-linux-gnu
export PYTHONPATH=/home/z/my-project/download/pydeps
ISO="$1"; BOOTS="$2"; OUT="$3"; MODE="$4"; PORT="${5:-8902}"
export OC_NETDEV="${OC_NETDEV:-rtl8139}"
export OC_HOSTFWD_PORT="${OC_HOSTFWD_PORT:-2297}"
mkdir -p "$OUT"
if [ "$MODE" = "cp" ]; then
    CMDS=(dhcp "nic_offload on all" "nic_thru 10.0.2.2 $PORT 1 1" "nic_thru 10.0.2.2 $PORT 1 1" "rtl8139")
else
    CMDS=(dhcp "nic_thru 10.0.2.2 $PORT 1 1" "nic_thru 10.0.2.2 $PORT 1 1" "rtl8139")
fi
ok1=0; bad1=0; ok2=0; bad2=0
for i in $(seq 1 "$BOOTS"); do
    log="$OUT/boot$(printf '%03d' "$i").log.txt"
    python3 /home/z/projects/OpenCubeOS/scripts/qemu_runner_alt.py "$ISO" "${CMDS[@]}" > "$log" 2>&1
    # the runner repeats every output in its "OUTPUT SUMMARY" section:
    # count the live transcript only
    f=$(sed '/OUTPUT SUMMARY/,$d' "$log" | grep -c "connect FAILED")
    p=$(sed '/OUTPUT SUMMARY/,$d' "$log" | grep -c "byte verification 100% PASS")
    first_fail=$(sed '/OUTPUT SUMMARY/,$d' "$log" | awk '/stream 0 connect FAILED/{print "FAIL"; exit} /stream 0 seed=/{print "PASS"; exit}')
    [ "$first_fail" = "PASS" ] && ok1=$((ok1+1)) || bad1=$((bad1+1))
    if [ "$f" -eq 0 ] && [ "$p" -eq 2 ]; then ok2=$((ok2+1)); else bad2=$((bad2+1)); fi
    echo "boot $i: first-connect=$first_fail pass_lines=$p failed_connects=$f"
done > "$OUT/summary.txt"
echo "mode=$MODE boots=$BOOTS first-connect pass=$ok1 fail=$bad1 both-connects-clean pass=$ok2 fail=$bad2" >> "$OUT/summary.txt"
cat "$OUT/summary.txt"
