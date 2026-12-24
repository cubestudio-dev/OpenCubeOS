#!/bin/bash
# WP-11b-fix1 (KI-WP11B-13): boot an ISO on the rtl8139 model, run the given
# commands and keep the transcript + the netdev capture.
# Usage: fix1_offload_vm.sh <iso> <out-prefix> <command>...
export OC_TOOLS=/home/z/my-project/download/toolchain
export PATH=$OC_TOOLS/usr/bin:$PATH
export LD_LIBRARY_PATH=$OC_TOOLS/usr/lib/x86_64-linux-gnu:$OC_TOOLS/usr/lib/x86_64-linux-gnu:$OC_TOOLS/lib/x86_64-linux-gnu
export PYTHONPATH=/home/z/my-project/download/pydeps
ISO="$1"; OUT="$2"; shift 2
export OC_NETDEV="${OC_NETDEV:-rtl8139}"
export OC_PCAP="$OUT.pcap"
export OC_HOSTFWD_PORT="${OC_HOSTFWD_PORT:-2298}"
rm -f "$OUT.pcap" "$OUT.log.txt"
python3 /home/z/projects/OpenCubeOS/scripts/qemu_runner_alt.py "$ISO" "$@" > "$OUT.log.txt" 2>&1
echo "exit=$?" >> "$OUT.log.txt"
python3 -I /home/z/projects/OpenCubeOS/scripts/pcap_verify.py "$OUT.pcap" --tso-src-port 1234 > "$OUT.pcap.txt" 2>&1
