#!/bin/bash
# WP-11b-fix1: reproduction loop for the 4-stream throughput shape with a
# packet capture on the guest's netdev (the single 64 MiB shape passed; the
# 4 x 16 MiB shape hit "stream 2 connect FAILED" once).
#
#   fix1_thru4_loop.sh <iso> <out-dir> <iterations> [port] [mib] [streams]
#
# Every iteration boots a fresh VM, runs `ping 10.0.2.2` and one
# `nic_thru 10.0.2.2 <port> <mib> <streams>`, and keeps the serial log, the
# netdev capture and the peer's log of that iteration.
# The exit code is the number of iterations whose guest log does NOT carry
# "byte verification 100% PASS".
set -u
ISO="$1"; OUT="$2"; N="$3"; PORT="${4:-8902}"; MIB="${5:-16}"; ST="${6:-4}"
RS=/home/z/projects/OpenCubeOS/scripts
export OC_TOOLS=/home/z/my-project/download/toolchain
export PATH="$OC_TOOLS/usr/bin:$PATH"
export LD_LIBRARY_PATH="$OC_TOOLS/usr/lib/x86_64-linux-gnu:$OC_TOOLS/usr/lib/x86_64-linux-gnu:$OC_TOOLS/lib/x86_64-linux-gnu"
mkdir -p "$OUT"
pkill -f "scripts/thru_srv.py $PORT" 2>/dev/null; sleep 0.3
setsid nohup python3 "$RS/thru_srv.py" "$PORT" 127.0.0.1 > "$OUT/peer-all.log" 2>&1 < /dev/null &
sleep 0.5
fails=0
for i in $(seq 1 "$N"); do
    t0=$(date +%H:%M:%S)
    OC_NETDEV=rtl8139 OC_PCAP="$OUT/iter-$i.pcap" python3 "$RS/qemu_runner_alt.py" "$ISO" \
        "ping 10.0.2.2" "nic_thru 10.0.2.2 $PORT $MIB $ST" "rtl8139" \
        > "$OUT/iter-$i.log.txt" 2>&1
    if grep -q "byte verification 100% PASS" "$OUT/iter-$i.log.txt"; then v=PASS; else v=FAIL; fails=$((fails+1)); fi
    # keep the capture of failing iterations only (75 MiB per pass)
    [ "$v" = PASS ] && rm -f "$OUT/iter-$i.pcap"
    rate=$(grep -o "rate_mib_per_s=[0-9.]*" "$OUT/iter-$i.log.txt" | head -1)
    echo "iter $i $t0-$(date +%H:%M:%S) $v $rate $(grep -c "connect FAILED" "$OUT/iter-$i.log.txt") connect-failed-lines"
done
pkill -f "scripts/thru_srv.py $PORT" 2>/dev/null
sleep 0.5
echo "RESULT: iterations=$N fails=$fails"
exit $fails
