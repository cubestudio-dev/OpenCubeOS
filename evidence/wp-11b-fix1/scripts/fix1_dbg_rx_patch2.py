#!/usr/bin/env python3
"""TEMPORARY debug counters for the WP-11b-fix1 "connect FAILED" hunt (v2).

No serial output in any hot path: only increments, so the timing of the
release build is perturbed as little as possible.  One block of lines is
printed at the end of `nic_thru`:

  DBG-CNT <hex counters>   (two lines: 0..15, 16..31)
  DBG-SA  <capr status|plen dport> x 4   the last four SYN-ACK frames read

Counters:
   1 driver reset by ISR overflow flags     2 by the handler's overflow flag
   3 driver polls that saw the buffer empty 4 bad header -> soft reset
   6 frame larger than the buffer (dropped) 10 SYN-ACK frames read by the driver
  10 SYN-ACK frames reaching the net_poll IP dispatch
  11 frames put aside (owned connection)    12 deferred frames processed
  13 SYN-ACK frames put aside                14 IP: not for us   15 IP: bad length
  16 IP checksum bad  17 netfilter drop      18 TCP checksum bad
  19 SYN-ACK reaching the TCP input on a SYN_SENT connection
  20 SYN-ACK without a connection           21 SYN-ACK rejected (ack mismatch)
  22 connects established                  23 connect timeouts
  24 net_poll calls from the interrupt     25 from a thread
  26 frames read in interrupt context      27 in thread context

Usage: fix1_dbg_rx_patch2.py <repo> apply|restore
"""
import subprocess
import sys

DRV_HELP = r'''
/* ==== TEMP-DEBUG v2 (WP-11b-fix1 connect hunt; must be removed before commit) ==== */
u32 g_dbg2[40];
static void r8_dbg2_sa(const u8 *b, int copy, u16 status, u16 plen, u16 capr) {
    if (copy >= 54 && b[12] == 0x08 && b[13] == 0 && b[23] == 6 && (b[14] & 0x0F) == 5 &&
        (b[47] & 0x12) == 0x12) {
        g_dbg2[9]++;
        u32 k = g_dbg2[8]++ & 3u;
        g_dbg2[32 + k] = (u32)capr;
        g_dbg2[36 + k] = ((u32)status << 16) | ((u32)plen << 8) | b[37];
    }
}
/* ==== END TEMP-DEBUG ==== */

'''

DRV = [
    ("static int driver_nic_rtl8139_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {\n    (void)ndev;\n",
     DRV_HELP + "static int driver_nic_rtl8139_ops_recv(driver_nic_device_t *ndev, void *buf, int maxlen) {\n    (void)ndev;\n"),
    ("    u16 isr = inw_p(d->io + R8139_ISR);\n    if (isr & (R8139_ISR_RXOVW | R8139_ISR_FOVW)) {\n",
     "    u16 isr = inw_p(d->io + R8139_ISR);\n    if (isr & (R8139_ISR_RXOVW | R8139_ISR_FOVW)) {\n        g_dbg2[1]++;\n"),
    ("    if (d->rx_ovw_pending) {\n        d->rx_ovw_pending = 0;\n        driver_nic_rtl8139_rx_reset(d);\n        return 0;\n    }\n\n    if (inb_p(d->io + R8139_CR) & R8139_CR_BUFE) {\n",
     "    if (d->rx_ovw_pending) {\n        g_dbg2[2]++;\n        d->rx_ovw_pending = 0;\n        driver_nic_rtl8139_rx_reset(d);\n        return 0;\n    }\n\n    if (inb_p(d->io + R8139_CR) & R8139_CR_BUFE) {\n        g_dbg2[3]++;\n"),
    ("    if (!(status & R8139_ISR_ROK) || plen == 0) {\n",
     "    if (!(status & R8139_ISR_ROK) || plen == 0) {\n        g_dbg2[4]++;\n"),
    ("    int copy = (int)plen - 4;\n    if (copy > maxlen) {\n",
     "    int copy = (int)plen - 4;\n    if (copy > maxlen) {\n        g_dbg2[6]++;\n"),
    ("        ((u8 *)buf)[i] = d->rx_ring[(off + i) & (R8139_RX_RING - 1)];\n    }\n\n    driver_nic_rtl8139_rx_advance(d, plen);\n",
     "        ((u8 *)buf)[i] = d->rx_ring[(off + i) & (R8139_RX_RING - 1)];\n    }\n    r8_dbg2_sa((const u8 *)buf, copy, status, plen, d->capr);\n\n    driver_nic_rtl8139_rx_advance(d, plen);\n"),
]

NET_HELP = r'''
/* ==== TEMP-DEBUG v2 (WP-11b-fix1 connect hunt; must be removed before commit) ==== */
extern u32 g_dbg2[40];
static int net_dbg2_sa(const u8 *ip, int len) {     /* IPv4 + IHL 5 + TCP SYN|ACK */
    return len >= 40 && (ip[0] & 0xF0) == 0x40 && ip[9] == 6 && (ip[33] & 0x12) == 0x12;
}
static void net_dbg2_dump(void) {
    char line[200]; int n = 0; int k = 0;
    for (int row = 0; row < 5; row++) {
        n = 0;
        const char *tag = (row == 4) ? "DBG-SA  " : (row == 0) ? "DBG-CNT " : "        ";
        for (const char *p = tag; *p; p++) line[n++] = *p;
        for (int i = 0; i < 8; i++) {
            u32 v = g_dbg2[k++];
            for (int s = 28; s >= 0; s -= 4) { u32 d = (v >> s) & 0xF; line[n++] = d < 10 ? (char)('0' + d) : (char)('A' + d - 10); }
            line[n++] = (i == 7) ? '\n' : ' ';
        }
        line[n] = 0;
        screen_console_puts(line);
    }
}
/* ==== END TEMP-DEBUG ==== */

'''

NET = [
    ("/* WP-11b-fix1 (KI-WP11B-13): the same summing routine for the software\n * completion of an offloaded checksum (svc_net_offload.c). */\nu16 net_internet_checksum(",
     NET_HELP + "/* WP-11b-fix1 (KI-WP11B-13): the same summing routine for the software\n * completion of an offloaded checksum (svc_net_offload.c). */\nu16 net_internet_checksum("),
    ("        u16 claimed = ntohs(iph->total_len);\n        if (claimed < (u16)hdr_len || claimed > len) return;\n",
     "        u16 claimed = ntohs(iph->total_len);\n        if (claimed < (u16)hdr_len || claimed > len) { g_dbg2[15]++; return; }\n"),
    ("    if (internet_checksum(iph, hdr_len, 0) != 0) {\n        g_stats.net_rx_bad_checksum++;\n        return;\n",
     "    if (internet_checksum(iph, hdr_len, 0) != 0) {\n        g_stats.net_rx_bad_checksum++;\n        g_dbg2[16]++;\n        return;\n"),
    ("    if (!for_us) {\n        /* WP-09 mainstream: FORWARD chain",
     "    if (!for_us) {\n        g_dbg2[14]++;\n        /* WP-09 mainstream: FORWARD chain"),
    ("        if (verdict == NF_ACTION_DROP) {\n            g_stats.net_netfilter_drop++;\n            return;  /* packet dropped by firewall */\n",
     "        if (verdict == NF_ACTION_DROP) {\n            g_stats.net_netfilter_drop++;\n            g_dbg2[17]++;\n            return;  /* packet dropped by firewall */\n"),
    ("                if (checksum_fold(raw) != 0xFFFFu) {\n                    g_stats.net_rx_bad_checksum++;\n                    return;\n                }\n            }\n            net_tcp_handle_packet(",
     "                if (checksum_fold(raw) != 0xFFFFu) {\n                    g_stats.net_rx_bad_checksum++;\n                    g_dbg2[18]++;\n                    return;\n                }\n            }\n            net_tcp_handle_packet("),
    ("    net_tcp_conn_t *c = net_tcp_find_conn(src_ip, dst_port, src_port);\n\n    /* WP-09 mainstream: stale SACK blocks",
     "    net_tcp_conn_t *c = net_tcp_find_conn(src_ip, dst_port, src_port);\n"
     "    if ((flags & 0x12) == 0x12) {\n"
     "        if (c && c->state == TCP_SYN_SENT) g_dbg2[19]++;\n"
     "        else if (!c) g_dbg2[20]++;\n"
     "    }\n\n    /* WP-09 mainstream: stale SACK blocks"),
    ("                if (ack != c->our_seq) break;\n                c->our_ack = seq + 1;\n",
     "                if (ack != c->our_seq) { g_dbg2[21]++; break; }\n                c->our_ack = seq + 1;\n"),
    ("        if (c->state == TCP_ESTABLISHED) {\n            return (int)(c - g_tcp_conns);\n        }\n    }\n    c->in_use = 0;\n    return -1;\n",
     "        if (c->state == TCP_ESTABLISHED) {\n            g_dbg2[22]++;\n            return (int)(c - g_tcp_conns);\n        }\n    }\n    g_dbg2[23]++;\n    c->in_use = 0;\n    return -1;\n"),
    ("    if (g_net_polling) return;\n    g_net_polling = 1;\n",
     "    if (g_net_polling) return;\n    g_net_polling = 1;\n    g_dbg2[g_net_poll_in_irq ? 24 : 25]++;\n"),
    ("        net_ip_handle_packet(g_tcp_deferred, g_tcp_defer_len);\n        g_tcp_defer_len = 0;\n",
     "        net_ip_handle_packet(g_tcp_deferred, g_tcp_defer_len);\n        g_tcp_defer_len = 0;\n        g_dbg2[12]++;\n"),
    ("        if (len <= 0) break;\n        if (len < 14) continue;\n        eth_hdr_t *eh = (eth_hdr_t *)buf;\n        u16 ethertype = ntohs(eh->ethertype);\n        const void *payload = buf + 14;\n        int payload_len = len - 14;\n",
     "        if (len <= 0) break;\n        if (len < 14) continue;\n        g_dbg2[g_net_poll_in_irq ? 26 : 27]++;\n        eth_hdr_t *eh = (eth_hdr_t *)buf;\n        u16 ethertype = ntohs(eh->ethertype);\n        const void *payload = buf + 14;\n        int payload_len = len - 14;\n"
     "        if (ethertype == ETH_TYPE_IP && net_dbg2_sa((const u8 *)payload, payload_len)) g_dbg2[10]++;\n"),
    ("                memcpy(g_tcp_deferred, payload, (usize)payload_len);\n                g_tcp_defer_len = payload_len;\n                break;\n",
     "                memcpy(g_tcp_deferred, payload, (usize)payload_len);\n                g_tcp_defer_len = payload_len;\n"
     "                g_dbg2[11]++;\n                if (net_dbg2_sa((const u8 *)payload, payload_len)) g_dbg2[13]++;\n                break;\n"),
    ("    for (int i = 0; i < opened; i++)\n        if (st[i].fd >= 0) net_close(st[i].fd);\n    kfree(buf);\n    return fails ? 1 : 0;\n",
     "    for (int i = 0; i < opened; i++)\n        if (st[i].fd >= 0) net_close(st[i].fd);\n    net_dbg2_dump();\n    kfree(buf);\n    return fails ? 1 : 0;\n"),
]


def patch(path, edits):
    text = open(path, encoding="utf-8").read()
    for anchor, repl in edits:
        if text.count(anchor) != 1:
            print("ANCHOR COUNT %d in %s: %r" % (text.count(anchor), path, anchor[:80]))
            return False
        text = text.replace(anchor, repl)
    open(path, "w", encoding="utf-8").write(text)
    return True


def main():
    repo, mode = sys.argv[1], sys.argv[2]
    net = repo + "/ocos/services/net/src/svc_net_core.c"
    drv = repo + "/ocos/drivers/net/drv_net_rtl8139.c"
    if mode == "restore":
        subprocess.check_call(["git", "-C", repo, "checkout", "--", net, drv])
        return 0
    if patch(net, NET) is False:
        return 1
    if patch(drv, DRV) is False:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
