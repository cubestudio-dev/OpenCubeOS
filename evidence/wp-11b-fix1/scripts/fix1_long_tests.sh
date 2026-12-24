#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# WP-11b-fix1: the gates that need QEMU and more wall time than one
# foreground command allows, run one after another (never two guests with
# the same host-forward port at once).
#
# Usage: fix1_long_tests.sh <repo-root> <evidence-dir> <steps...>
#   steps (default: all, in this order):
#     proto   ARP / DHCP / DNS / ICMP / HTTP joint test + ifconfig/netstat
#             against the driver counters (KI-WP11B-15)
#     l1      L1 regression 33/33 (default e1000 model)
#     l1-rtl  L1 regression 33/33 on the rtl8139 model
#     strict  strict matrix, BIOS + UEFI dual track
#     thru    nic_thru single stream 64 MiB on rtl8139 (peer witness)
#     thru4   nic_thru 4 streams x 16 MiB on rtl8139 (peer witness)
#     https   HTTPS end-to-end on rtl8139
#     ssh     SSH end-to-end on rtl8139 (fresh volume: the host key is
#             generated in the guest on first start; budget 3600 s)
#     dh      dhtest (2048/3072-bit Diffie-Hellman) on rtl8139
#     fork    60 boots x 60 forks (KI-WP11B-11 acceptance), full serial logs
# Every step writes its complete log into <evidence-dir>; the summary line
# "<step>: exit=<n>" goes to stdout.  A failed step does not stop the batch.
# The throughput steps (proto, thru, thru4) also print "verdict=0|1": the
# exit code alone is not their verdict (see thru_verdict below).
set -u
ROOT="${1:?repo root}"
EVD="${2:?evidence dir}"
shift 2
STEPS="${*:-proto l1 l1-rtl strict thru thru4 https ssh dh fork}"
mkdir -p "$EVD"
cd "$ROOT" || exit 2
export OC_TOOLS=/home/z/my-project/download/toolchain
export PATH="$OC_TOOLS/usr/bin:$PATH"
export LD_LIBRARY_PATH="$OC_TOOLS/usr/lib/x86_64-linux-gnu:$OC_TOOLS/usr/lib/x86_64-linux-gnu:$OC_TOOLS/lib/x86_64-linux-gnu"
export PYTHONPATH=/home/z/my-project/download/pydeps${PYTHONPATH:+:$PYTHONPATH}
PEER_LOG="$EVD/../fix1-thru-srv.log"
HTTP_LOG="$EVD/../fix1-http-srv.log"

peer_restart() {
    pkill -f "scripts/thru_srv.py 8901" 2>/dev/null
    sleep 0.5
    setsid nohup python3 /home/z/projects/OpenCubeOS/scripts/thru_srv.py 8901 127.0.0.1 \
        > "$PEER_LOG" 2>&1 < /dev/null &
    sleep 1
}

# The runner's exit code only says whether the commands came back; the
# verdict of a throughput step is in the logs: the guest must print the
# byte-verification line and the peer must have served every stream
# completely.  A refused or failed connect in the guest is a failure even
# when the remaining streams pass.
thru_verdict() {   # <guest-log> <peer-log> <streams>
    local log="$1" peer="$2" n="$3" ok=1 c
    if grep -aq "byte verification 100% PASS" "$log"; then
        echo "   guest: byte verification 100% PASS"
    else
        echo "   guest: 'byte verification 100% PASS' NOT in the log"
        ok=0
    fi
    c=$(grep -ac " complete$" "$peer" 2>/dev/null); c=${c:-0}
    if [ "${c:-0}" -ge "$n" ]; then
        echo "   peer: $c stream(s) served completely (want >= $n)"
    else
        echo "   peer: $c stream(s) served completely (want >= $n)"
        ok=0
    fi
    c=$(grep -ac "connect FAILED" "$log" 2>/dev/null)
    if [ "${c:-0}" -gt 0 ]; then
        echo "   guest: 'connect FAILED' lines: $c"
        ok=0
    fi
    [ "$ok" = 1 ]
}

http_restart() {
    pkill -f "http.server 8899" 2>/dev/null
    sleep 0.5
    ( cd /tmp/render/www && setsid nohup python3 -m http.server 8899 \
        > "$HTTP_LOG" 2>&1 < /dev/null & )
    sleep 1
}

for step in $STEPS; do
    case "$step" in
    proto)
        peer_restart          # nic_thru (64 MiB, port 8901) needs its peer
        http_restart
        OC_NETDEV=rtl8139 OC_CMD_TIMEOUT=1800 python3 tools/qemu_runner.py build/opencube.iso \
            dhcp arp "dns example.com" "ping 10.0.2.2" "wget http://10.0.2.2:8899/" tcpstats \
            nic_thru "rtl8139" ifconfig netstat "rtl8139" ifconfig netstat \
            > "$EVD/proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt" 2>&1
        rc=$?
        cp "$PEER_LOG" "$EVD/proto-thru-peer.log.txt"
        echo "proto: exit=$rc (nic_thru part:)"
        thru_verdict "$EVD/proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt" "$PEER_LOG" 1
        pkill -f "http.server 8899" 2>/dev/null ;;
    l1)
        python3 -u tools/l1_regression_ush.py build/opencube.iso "$EVD/l1-regression-33of33.log.txt"
        echo "l1: exit=$?" ;;
    l1-rtl)
        OC_NETDEV=rtl8139 python3 -u tools/l1_regression_ush.py build/opencube.iso \
            "$EVD/l1-regression-33of33-rtl8139.log.txt"
        echo "l1-rtl: exit=$?" ;;
    strict)
        make test-strict > "$EVD/strict-dual-track.log.txt" 2>&1
        echo "strict: exit=$?" ;;
    thru)
        peer_restart
        OC_NETDEV=rtl8139 OC_CMD_TIMEOUT=1800 python3 tools/qemu_runner.py build/opencube.iso \
            "ping 10.0.2.2" "nic_thru" "rtl8139" > "$EVD/thru-single-64mib-rtl8139.log.txt" 2>&1
        rc=$?
        cp "$PEER_LOG" "$EVD/thru-single-64mib-rtl8139-peer.log.txt"
        echo "thru: exit=$rc"
        thru_verdict "$EVD/thru-single-64mib-rtl8139.log.txt" "$EVD/thru-single-64mib-rtl8139-peer.log.txt" 1
        echo "thru: verdict=$?" ;;
    thru4)
        peer_restart
        OC_NETDEV=rtl8139 OC_CMD_TIMEOUT=1800 python3 tools/qemu_runner.py build/opencube.iso \
            "ping 10.0.2.2" "nic_thru 10.0.2.2 8901 16 4" "rtl8139" > "$EVD/thru-4x16mib-rtl8139.log.txt" 2>&1
        rc=$?
        cp "$PEER_LOG" "$EVD/thru-4x16mib-rtl8139-peer.log.txt"
        echo "thru4: exit=$rc"
        thru_verdict "$EVD/thru-4x16mib-rtl8139.log.txt" "$EVD/thru-4x16mib-rtl8139-peer.log.txt" 4
        echo "thru4: verdict=$?" ;;
    https)
        http_restart
        OC_NETDEV=rtl8139 python3 tools/run_fix4_https_e2e.py \
            "$EVD/https-e2e-rtl8139.log.txt" > "$EVD/https-e2e-rtl8139-stdout.log.txt" 2>&1
        echo "https: exit=$?"
        pkill -f "http.server 8899" 2>/dev/null ;;
    ssh)
        OC_NETDEV=rtl8139 python3 tools/ssh_g11a_e2e.py build/opencube.iso \
            > "$EVD/ssh-g11a-e2e-rtl8139-fresh-volume.log.txt" 2>&1
        echo "ssh: exit=$?" ;;
    dh)
        OC_NETDEV=rtl8139 OC_CMD_TIMEOUT=1800 python3 tools/qemu_runner.py build/opencube.iso \
            "dhtest" > "$EVD/dhtest-rtl8139.log.txt" 2>&1
        echo "dh: exit=$?" ;;
    fork)
        # the loop script changes directory, so the ISO path must be absolute;
        # its output goes to download/evidence/<name> (relative to the workspace)
        /home/z/projects/OpenCubeOS/scripts/fix1_accept_loop.sh "$(pwd)/build/opencube.iso" 60 \
            "fix1/fix1-ki11-final-60boots" > "$EVD/fix1-ki11-final-60boots.txt" 2>&1
        echo "fork: exit=$?" ;;
    *) echo "$step: unknown step" ;;
    esac
    date +"step $step finished %H:%M:%S"
done
pkill -f "scripts/thru_srv.py 8901" 2>/dev/null
pkill -f "http.server 8899" 2>/dev/null
echo "batch done"
