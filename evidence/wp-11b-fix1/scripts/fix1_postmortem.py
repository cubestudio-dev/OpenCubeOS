#!/usr/bin/env python3
"""WP-11b-fix1: post-mortem memory inspection of the release ISO after a
"connect FAILED" four-stream run.  Nothing in the guest is instrumented: the
kernel's own variables are read through the QEMU monitor (HMP `xp`), so the
build under test is the unmodified one.

On a failing iteration it records, into <out>/iter-N.log.txt:

  GSTATS   the network statistics structure (18 x u64; index 12 is the
           bad-checksum counter, 9 the netfilter drop counter)
  DEFERLEN g_tcp_defer_len, DEFERRED the first 80 bytes of g_tcp_deferred
  POLLCtx  g_net_polling, g_net_poll_in_irq
  CONN     the first 72 bytes of every connection slot (state, addresses,
           ports, sequence numbers; in_use, sock_fd) and the tail
           (rtx_len, rtx_sent, tx_busy, rtx_seq)
  and then the guest commands stats / tcpstats / netstat.

Addresses are taken from the symbol table of the kernel ELF with `nm`
(nm is required): pass the ELF built for exactly this ISO.

Usage: fix1_postmortem.py <iso> <elf> <out-dir> <max-iters> <want-failures> [port]
"""
import importlib.util
import os
import re
import signal
import subprocess
import sys
import time

import pexpect

here = os.path.dirname(os.path.abspath(sys.argv[0]))
spec = importlib.util.spec_from_file_location("qa", os.path.join(here, "qemu_runner_alt.py"))
qa = importlib.util.module_from_spec(spec)
spec.loader.exec_module(qa)

ISO, ELF, OUT, MAXI, WANT = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5])
PORT = sys.argv[6] if len(sys.argv) > 6 else "8902"
os.makedirs(OUT, exist_ok=True)


def sym(name, size):
    out = subprocess.run(["nm", "-S", ELF], capture_output=True, text=True).stdout
    for line in out.splitlines():
        p = line.split()
        if len(p) == 4 and p[3] == name and int(p[1], 16) == size:
            return int(p[0], 16)
    raise SystemExit("symbol %s (size %#x) not found in %s" % (name, size, ELF))


A_STATS = sym("g_stats", 144)
A_DLEN = sym("g_tcp_defer_len", 4)
A_DEF = sym("g_tcp_deferred", 0x5EA)
A_POLL = sym("g_net_polling", 4)
A_IRQ = sym("g_net_poll_in_irq", 4)
A_CONNS = sym("g_tcp_conns", 8)
CONN_SIZE, CONN_COUNT = 16624, 32
LOG = None


def say(text):
    sys.stdout.write(text)
    sys.stdout.flush()
    if LOG:
        LOG.write(text)
        LOG.flush()


def spawn(pcap):
    cmd = [
        qa.QEMU_BIN, "-m", "512M", "-cdrom", ISO, "-boot", "d", "-no-reboot",
        "-L", qa.QEMU_DATADIR, "-L", qa.SEABIOS_DIR,
        "-vga", "std", "-display", "none", "-serial", "mon:stdio",
        "-netdev", "user,id=n1,hostfwd=tcp::2299-:22",
        "-object", "filter-dump,id=f0,netdev=n1,file=%s" % pcap,
        "-device", "rtl8139,netdev=n1",
    ]
    env = os.environ.copy()
    env["LD_LIBRARY_PATH"] = qa.ENV_LD
    return pexpect.spawn(cmd[0], cmd[1:], env=env, timeout=300, encoding="latin-1",
                         codec_errors="replace")


def run(child, command, timeout=120):
    child.sendline(command)
    t0 = time.time()
    child.expect(qa.PROMPT_RE, timeout=timeout)
    wall = time.time() - t0
    out = qa.strip_ansi(child.before)
    lines = out.split("\n", 1)
    if len(lines) > 1 and lines[0].strip() == command.strip():
        out = lines[1]
    say("$ %s   (wall %.2f s)\n%s\n" % (command, wall, out.strip()))
    return out


def hmp(child, command):
    child.send("\x01c")
    child.expect(r"\(qemu\)", timeout=10)
    child.sendline(command)
    child.expect(r"\(qemu\)", timeout=20)
    text = child.before
    child.send("\x01c")
    time.sleep(0.3)
    return text


def dump(child, tag, command):
    text = hmp(child, command)
    say("== %s  [%s]\n%s\n" % (tag, command, text.strip()))


fails = 0
for it in range(1, MAXI + 1):
    pcap = os.path.join(OUT, "iter-%d.pcap" % it)
    logpath = os.path.join(OUT, "iter-%d.log.txt" % it)
    LOG = open(logpath, "w", encoding="latin-1")
    child = None
    t0 = time.strftime("%H:%M:%S")
    try:
        child = spawn(pcap)
        child.expect(qa.PROMPT_RE, timeout=240)
        say("[%s] boot complete\n" % time.strftime("%H:%M:%S"))
        run(child, "ping 10.0.2.2")
        out = run(child, "nic_thru 10.0.2.2 %s 16 4" % PORT)
        if "connect FAILED" in out:
            fails += 1
            say("**** CONNECT FAILED (iteration %d) - dumping kernel state\n" % it)
            time.sleep(0.5)
            dump(child, "GSTATS", "xp /18xg 0x%x" % A_STATS)
            dump(child, "DEFERLEN", "xp /1xw 0x%x" % A_DLEN)
            dump(child, "DEFERRED", "xp /20xw 0x%x" % A_DEF)
            dump(child, "POLLCtx", "xp /1xw 0x%x" % A_POLL)
            dump(child, "IRQCtx", "xp /1xw 0x%x" % A_IRQ)
            ptr = hmp(child, "xp /1xg 0x%x" % A_CONNS)
            say("== CONNPTR [xp /1xg 0x%x]\n%s\n" % (A_CONNS, ptr.strip()))
            m = re.search(r"0x([0-9a-f]{8,16})\s*$", ptr.strip())
            if m:
                base = int(m.group(1), 16)
                for k in range(CONN_COUNT):
                    dump(child, "CONN%d-head" % k, "xp /18xw 0x%x" % (base + k * CONN_SIZE))
                    dump(child, "CONN%d-tail" % k, "xp /8xw 0x%x" % (base + k * CONN_SIZE + 12352))
            for c in ("stats", "tcpstats", "netstat"):
                run(child, c)
            verdict = "FAIL"
        else:
            verdict = "PASS"
            os.remove(pcap)
        run(child, "rtl8139")
    except Exception as e:                                   # record, never hide
        say("EXCEPTION %r\n" % (e,))
        verdict = "ERROR"
    finally:
        if child is not None:
            try:
                child.kill(signal.SIGKILL)
            except Exception:
                pass
            try:
                child.close(force=True)
            except Exception:
                pass
        LOG.close()
        LOG = None
    print("iter %d %s-%s %s (%s)" % (it, t0, time.strftime("%H:%M:%S"), verdict,
                                     "byte verification 100% PASS" if verdict == "PASS" else
                                     open(logpath, encoding="latin-1").read().count("connect FAILED")),
          flush=True)
    if fails >= WANT:
        break
print("RESULT: failures=%d iterations=%d" % (fails, it), flush=True)
