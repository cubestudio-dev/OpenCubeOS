#!/usr/bin/env python3
"""Verify checksums and tags of the frames a guest sent, in a pcap that
QEMU's filter-dump recorded on the netdev (i.e. exactly what left the NIC).

Usage: python3 -I pcap_verify.py <pcap> [--tso-src-port N] [--vlan-tci 0xNNNN]

Prints one line per frame sent by the guest (source MAC of the first such
frame) with its IPv4/transport checksum verdicts, then a summary:
  one "tso burst k: segments=<n> max_payload=<n>" line per large-send burst
  frames=<n> bad_ip=<n> bad_l4=<n> vlan=<n> tso_bursts=<n> tso_segments=<n>
  tso_seq_continuous=<yes|no> tso_max_payload=<n> vlan_tci=<list>
Exit code 0 when every checksum is valid, 1 otherwise.
"""
import struct
import sys


def csum(data):
    if len(data) & 1:
        data += b"\0"
    s = 0
    for i in range(0, len(data), 2):
        s += (data[i] << 8) | data[i + 1]
    while s >> 16:
        s = (s & 0xFFFF) + (s >> 16)
    return (~s) & 0xFFFF


def main():
    argv = sys.argv[1:]
    path = argv[0]
    tso_sport = 1234
    for i in range(1, len(argv) - 1):
        if argv[i] == "--tso-src-port":
            tso_sport = int(argv[i + 1])
    raw = open(path, "rb").read()
    magic = raw[:4]
    if magic == b"\xd4\xc3\xb2\xa1":
        e = "<"
        nano = False
    elif magic == b"\xa1\xb2\xc3\xd4":
        e = ">"
        nano = False
    elif magic == b"\x4d\x3c\xb2\xa1":
        e = "<"
        nano = True
    else:
        print("not a pcap file:", magic.hex())
        return 2
    linktype = struct.unpack(e + "I", raw[20:24])[0]
    off = 24
    guest_mac = None
    frames = 0
    bad_ip = 0
    bad_l4 = 0
    vlan = 0
    tso = []
    tcis = set()
    kinds = {}
    while off + 16 <= len(raw):
        ts_sec, ts_frac, caplen, wirelen = struct.unpack(e + "IIII", raw[off:off + 16])
        off += 16
        pkt = raw[off:off + caplen]
        off += caplen
        if linktype == 1:
            if len(pkt) < 14:
                continue
            eth_type = (pkt[12] << 8) | pkt[13]
            l2 = pkt[14:]
            tagged = False
            tci = None
            if eth_type == 0x8100 and len(pkt) >= 18:
                tagged = True
                tci = (pkt[14] << 8) | pkt[15]
                eth_type = (pkt[16] << 8) | pkt[17]
                l2 = pkt[18:]
        elif linktype in (113, 276):     # Linux SLL / SLL2: skip cooked header
            if linktype == 113:
                eth_type = (pkt[14] << 8) | pkt[15]
                l2 = pkt[16:]
            else:
                eth_type = (pkt[0] << 8) | pkt[1]
                l2 = pkt[20:]
            tagged = False
        else:
            print("unsupported link type", linktype)
            return 2
        src_mac = pkt[6:12]
        if eth_type == 0x0806 and guest_mac is None:
            guest_mac = src_mac
        if guest_mac is None or src_mac != guest_mac:
            continue
        frames += 1
        ip_ok = None
        l4_ok = None
        label = {0x0800: "ip", 0x0806: "arp"}.get(eth_type, "%04x" % eth_type)
        if tagged:
            vlan += 1
            tcis.add(tci)
            label = "vlan%04x-" % tci + label
        if eth_type == 0x0800 and len(l2) >= 20:
            ihl = (l2[0] & 0xF) * 4
            total = (l2[2] << 8) | l2[3]
            proto = l2[9]
            ip_ok = csum(l2[:ihl]) == 0
            if not ip_ok:
                bad_ip += 1
            l4 = l2[ihl:total]
            if proto in (6, 17) and len(l4) >= 8:
                ph = l2[12:20] + bytes([0, proto]) + struct.pack(">H", len(l4))
                l4_ok = csum(ph + l4) == 0
                if not l4_ok:
                    bad_l4 += 1
                sport = (l4[0] << 8) | l4[1]
                dport = (l4[2] << 8) | l4[3]
                if proto == 6 and sport == tso_sport:
                    seq = struct.unpack(">I", l4[4:8])[0]
                    doff = (l4[12] >> 4) * 4
                    tso.append((seq, len(l4) - doff, wirelen))
                label += "/%s" % ("tcp" if proto == 6 else "udp")
            elif proto == 1 and len(l4) >= 8:
                l4_ok = csum(l4) == 0
                if not l4_ok:
                    bad_l4 += 1
                label += "/icmp"
        kinds[label] = kinds.get(label, 0) + 1
        print("%-14s len=%4d ip=%s l4=%s" % (
            label, wirelen, "-" if ip_ok is None else ("ok" if ip_ok else "BAD"),
            "-" if l4_ok is None else ("ok" if l4_ok else "BAD")))
    # Large-send bursts: one burst per descriptor.  A burst starts at the
    # first segment and whenever the sequence number goes backwards (the
    # next test frame starts at its own initial sequence); inside a burst
    # every segment must continue the previous one's sequence.
    cont = True
    max_payload = 0
    bursts = []
    for i, t in enumerate(tso):
        if i and t[0] != tso[i - 1][0] + tso[i - 1][1]:
            if t[0] < tso[i - 1][0]:
                bursts.append([])
            else:
                cont = False
        if not bursts:
            bursts.append([])
        bursts[-1].append(t)
    if tso:
        max_payload = max(t[1] for t in tso)
    for k, b in enumerate(bursts):
        print("tso burst %d: segments=%d max_payload=%d" % (
            k + 1, len(b), max(t[1] for t in b)))
    print("kinds:", " ".join("%s=%d" % kv for kv in sorted(kinds.items())))
    print("frames=%d bad_ip=%d bad_l4=%d vlan=%d tso_bursts=%d tso_segments=%d "
          "tso_seq_continuous=%s tso_max_payload=%d vlan_tci=%s" % (
              frames, bad_ip, bad_l4, vlan, len(bursts), len(tso),
              "yes" if cont else "no", max_payload,
              ",".join("%04x" % t for t in sorted(tcis)) if tcis else "-"))
    return 0 if (bad_ip == 0 and bad_l4 == 0 and cont) else 1


if __name__ == "__main__":
    sys.exit(main())
