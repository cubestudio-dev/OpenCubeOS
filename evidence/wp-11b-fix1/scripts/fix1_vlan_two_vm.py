#!/usr/bin/env python3
"""WP-11b-fix1 (KI-WP11B-13): 802.1Q end-to-end between two guests.

Two QEMU guests, each with an rtl8139 NIC, are joined by a socket netdev
(no slirp in between: the frames one NIC transmits are exactly the frames
the other NIC receives).  Both are configured statically.  A filter-dump
on each netdev records what that NIC saw on the wire.  Steps:

  S0  baseline, both non-Plus, nothing tagged           -> ping replies
  S1  hardware: A tags VID 100 (TAGC), B de-tags (RxVLAN) -> replies,
      B reports the tag in its receive status
  S2  B's VID filter holds only 200                       -> A's frames
      dropped at B, no replies, B counts them (with the filter
      on only listed VIDs are received, so VIDs are added first)
  S3  B admits 100 too                                   -> replies
  S4  B tags its replies VID 200, A filters on 100 only    -> replies
      dropped at A; A admits 200                          -> replies
  S5  software path: both back in non-Plus mode, tags still
      configured - the stack inserts and removes the tag  -> replies
  S6  tags off

Usage: python3 -I fix1_vlan_two_vm.py <iso> <out-prefix>
Exit code: number of failed steps.  Transcript <out>.log.txt, captures
<out>.A.pcap and <out>.B.pcap.
"""
import importlib.util
import os
import signal
import struct
import sys
import time

import pexpect

here = os.path.dirname(os.path.abspath(sys.argv[0]))
spec = importlib.util.spec_from_file_location("qa", os.path.join(here, "qemu_runner_alt.py"))
qa = importlib.util.module_from_spec(spec)
spec.loader.exec_module(qa)

ISO, OUT = sys.argv[1], sys.argv[2]
PORT = int(os.environ.get("OC_VLAN_SOCKET_PORT", "4601"))
IPA, IPB = "192.168.77.1", "192.168.77.2"
LOG = open(OUT + ".log.txt", "w", encoding="utf-8")


def say(text):
    sys.stdout.write(text)
    sys.stdout.flush()
    LOG.write(text)
    LOG.flush()


# Distinct station addresses for the two guests (QEMU's rtl8139 default
# would give both the same one, and the captures could not tell the
# directions apart).
MAC_A = os.environ.get("OC_VLAN_MAC_A", "52:54:00:0a:0b:01")
MAC_B = os.environ.get("OC_VLAN_MAC_B", "52:54:00:0a:0b:02")


def spawn(name, netdev_arg, pcap):
    cmd = [
        qa.QEMU_BIN, "-m", "512M", "-cdrom", ISO, "-boot", "d", "-no-reboot",
        "-L", qa.QEMU_DATADIR, "-L", qa.SEABIOS_DIR,
        "-vga", "std", "-display", "none", "-serial", "mon:stdio",
        "-netdev", netdev_arg,
        "-object", "filter-dump,id=f0,netdev=n0,file=%s" % pcap,
        "-device", "rtl8139,netdev=n0,mac=" + (MAC_B if name == "B" else MAC_A),
    ]
    env = os.environ.copy()
    env["LD_LIBRARY_PATH"] = qa.ENV_LD
    for p in (pcap,):
        if os.path.exists(p):
            os.unlink(p)
    say("[%s] starting: %s\n" % (name, " ".join(cmd[1:])))
    child = pexpect.spawn(cmd[0], cmd[1:], env=env, timeout=300,
                          encoding="utf-8", codec_errors="replace")
    return child


def boot(name, child):
    say("[%s] booting\n" % name)
    child.expect(qa.PROMPT_RE, timeout=240)
    say("[%s] boot complete\n" % name)


def run(name, child, command, timeout=120):
    say("[%s] $ %s\n" % (name, command))
    child.sendline(command)
    try:
        child.expect(qa.PROMPT_RE, timeout=timeout)
    except pexpect.TIMEOUT:
        out = "<<TIMEOUT after %ds>>" % timeout
        say("[%s] %s\n" % (name, out))
        return out
    out = qa.strip_ansi(child.before)
    lines = out.split("\n", 1)
    if len(lines) > 1 and lines[0].strip() == command.strip():
        out = lines[1]
    say("[%s] %s\n" % (name, out.strip()))
    return out


def check(label, ok):
    say("E2E step: %-62s => %s\n" % (label, "PASS" if ok else "FAIL"))
    return 0 if ok else 1


def ping_ok(out):
    return out.count("reply received") == 4


def has(out, needle):
    return needle in out


fails = 0
A = B = None
try:
    # B listens; A connects to it when it starts, so B is up first.
    B = spawn("B", "socket,id=n0,listen=127.0.0.1:%d" % PORT, OUT + ".B.pcap")
    boot("B", B)
    run("B", B, "ip %s 255.255.255.0 %s" % (IPB, IPA))
    A = spawn("A", "socket,id=n0,connect=127.0.0.1:%d" % PORT, OUT + ".A.pcap")
    boot("A", A)
    run("A", A, "ip %s 255.255.255.0 %s" % (IPA, IPB))

    # S0 baseline
    o = run("A", A, "ping %s" % IPB, timeout=60)
    fails += check("S0 baseline untagged ping A -> B", ping_ok(o))

    # S1 hardware tag and strip
    run("B", B, "nic_offload on vlan")
    run("A", A, "nic_offload on vlan")
    run("A", A, "nic_vlan tag 100")
    o = run("A", A, "ping %s" % IPB, timeout=60)
    fails += check("S1 hardware tag VID 100 (A) + hardware strip (B)", ping_ok(o))
    ob = run("B", B, "nic_offload status")
    oa = run("A", A, "nic_offload status")
    fails += check("S1 B counted the de-tagged frames (rx vlan hw >= 4)",
                   "rx vlan hw=" in ob and int(ob.split("rx vlan hw=")[1].split()[0]) >= 4)
    fails += check("S1 A counted hardware-tagged frames (tx hw vlan >= 4)",
                   "tx hw vlan=" in oa and int(oa.split("tx hw vlan=")[1].split()[0]) >= 4)

    # S2 VID filter drops
    run("B", B, "nic_vlan filter add 200")
    run("B", B, "nic_vlan filter on")
    o = run("A", A, "ping %s" % IPB, timeout=60)
    fails += check("S2 B's VID filter (200 only) drops VID 100", o.count("timeout") == 4)
    ob = run("B", B, "nic_offload status")
    fails += check("S2 B counted the filtered frames (filtered >= 4)",
                   "filtered=" in ob and int(ob.split("filtered=")[1].split()[0]) >= 4)

    # S3 admit
    run("B", B, "nic_vlan filter add 100")
    o = run("A", A, "ping %s" % IPB, timeout=60)
    fails += check("S3 B admits VID 100", ping_ok(o))

    # S4 tagged replies, filter on A
    run("B", B, "nic_vlan tag 200")
    run("A", A, "nic_vlan filter add 100")
    run("A", A, "nic_vlan filter on")
    o = run("A", A, "ping %s" % IPB, timeout=60)
    fails += check("S4 A's filter (100 only) drops B's VID 200 replies", o.count("timeout") == 4)
    oa = run("A", A, "nic_offload status")
    fails += check("S4 A counted the filtered frames (filtered >= 4)",
                   "filtered=" in oa and int(oa.split("filtered=")[1].split()[0]) >= 4)
    run("A", A, "nic_vlan filter add 200")
    o = run("A", A, "ping %s" % IPB, timeout=60)
    fails += check("S4 A admits VID 200", ping_ok(o))

    # S5 software path
    run("A", A, "nic_offload off")
    run("B", B, "nic_offload off")
    o = run("A", A, "ping %s" % IPB, timeout=60)
    fails += check("S5 software tag (A) + software strip (B), non-Plus", ping_ok(o))
    oa = run("A", A, "nic_offload status")
    fails += check("S5 A counted software-tagged frames (sw vlan >= 4)",
                   "sw vlan=" in oa and int(oa.split("sw vlan=")[1].split()[0]) >= 4)

    # S6 tags off
    run("A", A, "nic_vlan tag off")
    run("B", B, "nic_vlan tag off")
    o = run("A", A, "ping %s" % IPB, timeout=60)
    fails += check("S6 tags off, untagged ping again", ping_ok(o))
    run("A", A, "nic_offload status")
    run("B", B, "nic_offload status")
finally:
    for c in (A, B):
        if c is None:
            continue
        try:
            c.kill(signal.SIGKILL)
        except Exception:
            pass
        try:
            c.close(force=True)
        except Exception:
            pass


def dump(path, name):
    """Frames per direction and tag on one netdev capture."""
    try:
        raw = open(path, "rb").read()
    except OSError as e:
        say("[%s] no capture: %s\n" % (name, e))
        return
    e = "<" if raw[:4] == b"\xd4\xc3\xb2\xa1" else ">"
    off = 24
    kinds = {}
    while off + 16 <= len(raw):
        _, _, caplen, _ = struct.unpack(e + "IIII", raw[off:off + 16])
        off += 16
        pkt = raw[off:off + caplen]
        off += caplen
        if len(pkt) < 14:
            continue
        src = pkt[6:12]
        if src == bytes.fromhex(MAC_A.replace(":", "")):
            who = "A"
        elif src == bytes.fromhex(MAC_B.replace(":", "")):
            who = "B"
        else:
            who = "other"
        et = (pkt[12] << 8) | pkt[13]
        if et == 0x8100:
            tag = "vlan%04x" % ((pkt[14] << 8) | pkt[15])
            et = (pkt[16] << 8) | pkt[17]
        else:
            tag = "untagged"
        kind = {0x0800: "ip", 0x0806: "arp"}.get(et, "%04x" % et)
        k = "%s %s %s" % (who, kind, tag)
        kinds[k] = kinds.get(k, 0) + 1
    say("[%s] capture frames: %s\n" % (name, " ".join("%s=%d" % kv for kv in sorted(kinds.items())) or "none"))


time.sleep(1)
dump(OUT + ".A.pcap", "A")
dump(OUT + ".B.pcap", "B")
say("E2E result: failed steps = %d\n" % fails)
LOG.close()
sys.exit(min(fails, 255))
