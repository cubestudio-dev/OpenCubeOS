#!/usr/bin/env python3
"""TEMPORARY debug patch v3 for the WP-11b-fix1 "connect FAILED" hunt.

The counter instrumentation of fix1_dbg_rx_patch2.py PLUS one forced race
window in net_tcp_connect(): after the SYN is on the wire the connecting
thread waits 25 ms with interrupts enabled BEFORE `our_seq += 1`, so that
- the SYN-ACK of the host (about 1 ms) is in the receive ring and
- at least two of the real 10 ms timer polls (the interrupt-context
  net_poll that owns the race) run inside the window.

Nothing is forced beyond the wait: the interrupt poll itself meets the
SYN-ACK while the connection is owned and its sequence number is still
the pre-SYN one - the situation that used to hit about one connect in 70.

  - pre-fix port lookup (or no deferral): counter 21 > 0,
    "nic_thru: stream 0 connect FAILED";
  - fixed lookup + interrupt-only deferral: counters 11 and 13 count the
    SYN-ACKs put aside, 21 stays 0, every stream passes.

Usage: fix1_dbg_rx_patch3.py <repo> apply|restore
"""
import subprocess
import sys

here = __file__.rsplit("/", 1)[0]
sys.path.insert(0, here)
import importlib.util  # noqa: E402

spec = importlib.util.spec_from_file_location("p2", here + "/fix1_dbg_rx_patch2.py")
p2 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(p2)

WINDOW = r'''
/* ==== TEMP-DEBUG v3 (WP-11b-fix1 connect hunt; must be removed before commit) ==== */
extern u32 g_dbg2[40];
/* 25 ms of wall clock with interrupts enabled: the SYN-ACK lands in the
 * ring and at least two real 10 ms timer polls run inside the window. */
static void net_dbg3_wait_for_synack(void) {
    u64 t0 = core_timer_now_ms();
    while (core_timer_now_ms() - t0 < 25u) __asm__ volatile("pause");
}
/* ==== END TEMP-DEBUG ==== */

'''

CONNECT_OLD = (
    "    net_tcp_tx_own(c);\n"
    "    net_tcp_send_raw(c, TCP_SYN, NULL, 0);\n"
    "    c->our_seq += 1;\n"
    "    c->driver_snd_una = c->our_seq;\n"
    "    net_tcp_tx_release(c);\n"
)
CONNECT_NEW = (
    "    net_tcp_tx_own(c);\n"
    "    net_tcp_send_raw(c, TCP_SYN, NULL, 0);\n"
    "    net_dbg3_wait_for_synack();   /* TEMP-DEBUG v3: race window forced open */\n"
    "    c->our_seq += 1;\n"
    "    c->driver_snd_una = c->our_seq;\n"
    "    net_tcp_tx_release(c);\n"
)


def main():
    repo, mode = sys.argv[1], sys.argv[2]
    net = repo + "/ocos/services/net/src/svc_net_core.c"
    if mode == "restore":
        subprocess.check_call(["git", "-C", repo, "checkout", "--", net,
                              repo + "/ocos/drivers/net/drv_net_rtl8139.c"])
        return 0
    if p2.patch(net, p2.NET) is False:
        return 1
    if p2.patch(repo + "/ocos/drivers/net/drv_net_rtl8139.c", p2.DRV) is False:
        return 1
    text = open(net, encoding="utf-8").read()
    if text.count(CONNECT_OLD) != 1:
        print("ANCHOR COUNT %d: connect sequence" % text.count(CONNECT_OLD))
        return 1
    text = text.replace(CONNECT_OLD, CONNECT_NEW)
    anchor = "/* ==== END TEMP-DEBUG ==== */\n\n"
    if text.count(anchor) != 1:
        print("ANCHOR COUNT %d: helper block end" % text.count(anchor))
        return 1
    text = text.replace(anchor, anchor + WINDOW, 1)
    open(net, "w", encoding="utf-8").write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
