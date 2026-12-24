#!/usr/bin/env python3
"""WP-11b-fix1 (KI-WP11B-12): tick-unit evidence, measured on wall clock.

Two guests on a socket netdev; the guest under test is A.  B is the peer
that is frozen with the QEMU monitor ("stop") so that A's frames get no
answer at all - a real black hole, no emulator shortcut.  Then, on A:

  stats                ticks vs ms printed by the kernel timer itself
  ping B (frozen)      ICMP echo wait   : net_icmp_ping, 3000 ms = 300 ticks
  ping never-existing  ARP resolve wait  : 300 ticks ("3 seconds at 100 Hz")
  wget http://B/       TCP connect wait  : 300 ticks ("3 second timeout")
  DHCP (no server)     already wall-clock ms (3 x 800 ms): shown for contrast
  TCP retransmit      SYN retransmissions of the connect: RTO 30 ticks (300 ms)
                       read from a capture on A's netdev

Every duration is the host wall time between sending the command and the
prompt coming back.  "Expected" is what the code comment promises under
OC_TIMER_HZ = 100; before the fix every tick budget was 1024/100 = 10.24
times shorter.

Usage: python3 -I fix1_tick_timing.py <iso> <out-prefix>
"""
import importlib.util
import os
import re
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
PORT = int(os.environ.get("OC_TICK_SOCKET_PORT", "4611"))
IPA, IPB, IPX = "192.168.78.1", "192.168.78.2", "192.168.78.3"
MAC_A, MAC_B = "52:54:00:0a:0c:01", "52:54:00:0a:0c:02"
LOG = open(OUT + ".log.txt", "w", encoding="utf-8")


def say(text):
    sys.stdout.write(text)
    sys.stdout.flush()
    LOG.write(text)
    LOG.flush()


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
    say("[%s] starting\n" % name)
    return pexpect.spawn(cmd[0], cmd[1:], env=env, timeout=300,
                         encoding="utf-8", codec_errors="replace")


def boot(name, child):
    child.expect(qa.PROMPT_RE, timeout=240)
    say("[%s] boot complete\n" % name)


def run(name, child, command, timeout=120):
    """Run one command, return (wall seconds, output)."""
    child.sendline(command)
    t0 = time.time()
    child.expect(qa.PROMPT_RE, timeout=timeout)
    wall = time.time() - t0
    out = qa.strip_ansi(child.before)
    lines = out.split("\n", 1)
    if len(lines) > 1 and lines[0].strip() == command.strip():
        out = lines[1]
    say("[%s] $ %s   (wall %.2f s)\n%s\n" % (name, command, wall, out.strip()))
    return wall, out


def hmp(child, command):
    child.send("\x01c")
    child.expect(r"\(qemu\)", timeout=10)
    child.sendline(command)
    child.expect(r"\(qemu\)", timeout=20)
    child.send("\x01c")
    time.sleep(0.5)


def stats(out):
    m = re.search(r"ticks=(\d+)\s+ms=(\d+)", out)
    return (int(m.group(1)), int(m.group(2))) if m else (None, None)


def syn_times(path):
    """Capture times of A's SYN frames (to B) on A's netdev."""
    try:
        raw = open(path, "rb").read()
    except OSError:
        return []
    e = "<" if raw[:4] == b"\xd4\xc3\xb2\xa1" else ">"
    off = 24
    res = []
    for _ in range(10 ** 7):
        if off + 16 > len(raw):
            break
        ts, frac, caplen, _ = struct.unpack(e + "IIII", raw[off:off + 16])
        off += 16
        pkt = raw[off:off + caplen]
        off += caplen
        if len(pkt) < 34 or pkt[6:12] != bytes.fromhex(MAC_A.replace(":", "")):
            continue
        if (pkt[12] << 8) | pkt[13] != 0x0800 or pkt[23] != 6:
            continue
        if pkt[47] & 0x12 == 0x02:           # SYN without ACK
            res.append(ts + frac / 1e6)
    return res


A = B = None
rows = []
try:
    B = spawn("B", "socket,id=n0,listen=127.0.0.1:%d" % PORT, OUT + ".B.pcap")
    boot("B", B)
    run("B", B, "ip %s 255.255.255.0 %s" % (IPB, IPA))
    A = spawn("A", "socket,id=n0,connect=127.0.0.1:%d" % PORT, OUT + ".A.pcap")
    boot("A", A)
    run("A", A, "ip %s 255.255.255.0 %s" % (IPA, IPB))
    w, o = run("A", A, "ping %s" % IPB, timeout=60)
    say("check: warm ping answered 4x => %s\n" % ("yes" if o.count("reply received") == 4 else "NO"))
    w0, o = run("A", A, "stats")
    t0, ms0 = stats(o)
    hmp(B, "stop")
    say("[B] frozen (monitor 'stop'): every frame from A now goes unanswered\n")
    w, o = run("A", A, "ping %s" % IPB, timeout=120)
    rows.append(("ICMP echo wait, 4 x 3000 ms (frozen peer)", w, 12.0, o.count("timeout")))
    w, o = run("A", A, "ping %s" % IPX, timeout=120)
    rows.append(("ARP resolve wait, 4 x 300 ticks (no such host)", w, 12.0, o.count("timeout")))
    w, o = run("A", A, "wget http://%s/" % IPB, timeout=120)
    rows.append(("TCP connect wait, 300 ticks (frozen peer, ARP cached)", w, 3.0, o.strip().split("\n")[-1]))
    w, o = run("A", A, "dhcp", timeout=120)
    rows.append(("DHCP, 3 x 800 ms wall-clock ms (no server)", w, 2.4, o.count("DHCP") > 0))
    w1, o = run("A", A, "stats")
    t1, ms1 = stats(o)
    hmp(B, "cont")
    time.sleep(1)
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

say("\n== timer counters of the kernel itself\n")
if t0 is not None:
    dms = ms1 - ms0
    dt = t1 - t0
    say("stats before: ticks=%d ms=%d | after: ticks=%d ms=%d\n" % (t0, ms0, t1, ms1))
    say("during the waits (ms): %d | ticks: %d | ms per tick: %.2f | ticks per second: %.2f\n"
        % (dms, dt, (dms / dt) if dt else 0.0, (1000.0 * dt / dms) if dms else 0.0))
say("\n== wall-clock durations on guest A (expected = the comment at 100 Hz)\n")
for label, wall, exp, note in rows:
    say("%-58s wall=%6.2f s expected=%5.1f s ratio=%.2f [%s]\n" % (label, wall, exp, wall / exp if exp else 0, note))
st = syn_times(OUT + ".A.pcap")
say("\n== SYN retransmissions of the connect (A's capture): %d SYN frames\n" % len(st))
if st:
    t_first = st[0]
    say("   SYN times since the first one: %s\n" % ", ".join("%.3f" % (t - t_first) for t in st))
LOG.close()
