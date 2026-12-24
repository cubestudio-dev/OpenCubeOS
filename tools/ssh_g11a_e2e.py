#!/usr/bin/env python3
"""WP-04 G11a ssh/sshd e2e (3.0.0 adaptation of the v2.2.0 rigs).

A: guest `ssh 10.0.2.2 2222 oc oc` -> host paramiko_sshd.py -> expect
   "[ssh] authenticated (USERAUTH_SUCCESS)" + "[ssh] exec output: hello-from-OpenCubeOS-kernel-ssh".
B: guest `sshd 22 oc oc` -> host paramiko client through the runner's
   hostfwd (tcp::2223-:22) -> exec uname -> expect "Open Cube OS".

K-09 root fix (WP-severe-fix-and-closure): the guest is driven over a
unix-socket serial line now (was `-serial stdio` + pexpect). The stdio
chardev measurably starves the QEMU main loop in this sandbox (see the
HTTPS E2E's b-k09 evidence: a mon:stdio boot answers ping 2/4 where the
same ISO answers 4/4 over a unix-socket serial) and the SSH handshakes
then missed their windows - the same kernel, the same ISO, a healthy
network stack, an unhealthy harness channel.
"""
import os, sys, time, subprocess, socket, re
import paramiko

# WP-11b-fix1 (KI-WP11B-14): seconds the gate gives the first-boot host key
# generation on a factory-fresh config volume (TCG: minutes; hardware:
# seconds).  Documented in docs/dev/e2e-suites.md and KNOWN_ISSUES.md.
SSHD_KEYGEN_BUDGET = int(os.environ.get("OC_SSHD_KEYGEN_BUDGET", "3600"))

# WP-11b: QEMU NIC model under test (default e1000; the Realtek wired
# package runs this gate with OC_NETDEV=rtl8139).
NETDEV_MODEL = os.environ.get("OC_NETDEV", "e1000").strip() or "e1000"

OC_TOOLS = os.environ.get("OC_TOOLS", os.path.expanduser("~/opt/extract"))
def _oc_tools_layout(root):
    """Resolve the toolchain layout.

    The historical default (~/opt/extract) is a dpkg -x EXTRACTION ROOT,
    so the tools live at <root>/usr/bin and the firmware at
    <root>/usr/share.  A system install has OC_TOOLS=/usr and the tools
    live at /usr/bin directly - joining "/usr" + "/usr/bin" produced the
    nonsense path "/usr/usr/bin/qemu-system-x86_64" (live-caught running
    the gate on the permanent host, which does not use the extract
    layout).  Detect which one this is and return (bindir, sharedir,
    libdir) accordingly, falling back to PATH for the binary.
    """
    import shutil
    bindir = os.path.join(root, "usr", "bin")
    sharedir = os.path.join(root, "usr", "share")
    libdir = os.path.join(root, "usr", "lib", "x86_64-linux-gnu")
    if not os.path.isdir(bindir):
        # system layout: <root>/bin
        cand = os.path.join(root, "bin")
        if os.path.isdir(cand):
            bindir = cand
            sharedir = os.path.join(root, "share")
            libdir = os.path.join(root, "lib", "x86_64-linux-gnu")
    return bindir, sharedir, libdir

_OC_BINDIR, _OC_SHAREDIR, _OC_LIBDIR = _oc_tools_layout(OC_TOOLS)
import shutil
QEMU = os.path.join(_OC_BINDIR, "qemu-system-x86_64")
if not os.path.exists(QEMU):
    QEMU = shutil.which("qemu-system-x86_64") or QEMU

def main():
    iso = sys.argv[1]
    print(f"[g11a] netdev model: {NETDEV_MODEL}", flush=True)
    # host ssh server for test A
    server = subprocess.Popen(
        ["python3", "tools/paramiko_sshd.py", "2222"],
        cwd=os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1.5)
    env = dict(os.environ)
    env["LD_LIBRARY_PATH"] = (f"{_OC_LIBDIR}:"
                                  f"{os.path.join(OC_TOOLS, 'lib', 'x86_64-linux-gnu')}")
    ser = "/tmp/g11a_serial.sock"
    if os.path.exists(ser):
        os.unlink(ser)
    child = subprocess.Popen([QEMU,
        "-m", "512M", "-cdrom", iso, "-boot", "d",
        "-L", os.path.join(_OC_SHAREDIR, "qemu"),
        "-L", os.path.join(_OC_SHAREDIR, "seabios"),
        "-display", "none", "-monitor", "none", "-no-reboot", "-snapshot",
        "-netdev", "user,id=n1,hostfwd=tcp::2223-:22",
        "-object", "filter-dump,id=f0,netdev=n1,file=/tmp/g11a_net.pcap",
        "-device", f"{NETDEV_MODEL},netdev=n1",
        "-drive", "if=ide,format=raw,file=build/etc.img",
        "-serial", f"unix:{ser},server=on,wait=on",
    ], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=env)
    sock = None
    for _ in range(120):
        try:
            sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            sock.connect(ser)
            break
        except OSError:
            sock = None
            time.sleep(0.5)
    if sock is None:
        child.kill(); server.terminate()
        print("[g11a] FAIL harness: serial socket never came up")
        return 1
    sock.settimeout(0.3)
    buf = b""

    def pump(t):
        nonlocal buf
        end = time.time() + t
        while time.time() < end:
            try:
                d = sock.recv(4096)
                if d:
                    buf += d
                    sys.stdout.write(d.decode("utf-8", "replace"))
                    sys.stdout.flush()
            except socket.timeout:
                pass

    def wait_for(pat, timeout):
        nonlocal buf
        end = time.time() + timeout
        while time.time() < end:
            if pat in buf:
                return True
            pump(0.5)
        return pat in buf

    def wait_new(pat, timeout):
        # wait for `pat` appearing AFTER the last prompt already in buf
        nonlocal buf
        pre = len(buf)
        end = time.time() + timeout
        while time.time() < end:
            pump(0.5)
            if buf.find(pat, pre) != -1:
                return True
        return buf.find(pat, pre) != -1

    def sc(cmd, t=120):
        sock.sendall(cmd.encode() + b"\n")
        wait_new(b"ush>", t)

    ok = True
    try:
        wait_for(b"ush>", 240)
        pump(1.0)
        # ---- A: guest ssh client -> host paramiko server ----
        # WP-11a FIX (flaky g11a): step A used to run before any DHCP
        # lease existed.  It sometimes passed because the guest's ssh
        # retried long enough to hit the coalesced DHCP window, and
        # sometimes died immediately at net_connect ("net_connect
        # failed", no IP yet) - observed both outcomes on this host with
        # the same ISO.  Acquire the lease first, exactly like step B
        # already does, so the client direction no longer races the
        # network configuration.
        # WP-11a FIX (flaky g11a, second cause): both waits were far too
        # short for TCG.  `sc()` returns after its timeout WITHOUT the
        # command having finished, so a slow DHCP left the subsequent
        # ssh with no lease ("net_connect failed") and a slow ssh was
        # still in KEX when the PASS predicate was sampled.  An isolated
        # client-direction run on this host completed the whole session
        # (KEX + auth + channel + exec) and printed the expected output;
        # merged runs only ever differed in how long each stage was
        # given.  Measured end-to-end client session on this TCG host:
        # ~200-420 s, so budget 600 s per stage.
        sc("dhcp", 300)
        sc("ssh 10.0.2.2 2222 oc oc", 600)
        if wait_for(b"[ssh] authenticated (USERAUTH_SUCCESS)", 180):
            print("\n[g11a] PASS ssh-auth")
        else:
            print("\n[g11a] FAIL ssh-auth"); ok = False
        if wait_for(b"[ssh] exec output: hello-from-OpenCubeOS-kernel-ssh", 120):
            print("\n[g11a] PASS ssh-exec")
        else:
            print("\n[g11a] FAIL ssh-exec"); ok = False
        wait_for(b"ush>", 120)
        # ---- B: guest sshd <- host paramiko client ----
        # WP-11a FIX (§4.2) — THE GATE'S OWN 60 s BUDGET WAS THE DEFECT.
        #
        # `sc(..., 60)` returned as soon as it saw a stale "ush>" while
        # the guest was still inside screen_console_puts() writing
        # "[sshd] listening on port 22 ..." character-by-character to
        # the emulated UART.  Under TCG that one synchronous line costs
        # ~1000 timer ticks, so the host connected ~14 s BEFORE the
        # accept loop was reachable; the queued SYN landed on a
        # listener-less socket and QEMU answered with an RST,
        # paramiko reported "Error reading SSH protocol banner[Errno
        # 104]", and checks 3-5 failed against a server that never got
        # to read the client's banner.  Reproduced deterministically:
        # connect immediately after "listening" -> RST; wait for the
        # console to go quiet first -> handshake completes in ~6 s.
        #
        # So: let `sshd` print with a realistic budget, then wait until
        # the serial line is genuinely idle (no new bytes for a full
        # second) before dialling.  The client window is unchanged.
        sc("dhcp", 60)
        sc("sshd 22 oc oc", 420)
        # WP-11b-fix1 (KI-WP11B-14): a factory-fresh config volume carries no
        # /config/ssh_host_key, so `sshd` first generates the per-installation
        # RSA-2048 host key (Miller-Rabin prime search in the sshd-hkgen
        # thread) and listens only afterwards.  Under the TCG interpreter that
        # generation takes minutes (the old 600 s listen budget = 420 + 180 s
        # here could never cover it), while on hardware it is seconds.  The
        # gate now recognises the "generating in background" notice and gives
        # the generation SSHD_KEYGEN_BUDGET seconds (3600, i.e. an hour,
        # about four times the slowest run observed under TCG) on top of the
        # command wait; the keygen line itself reports the real duration and
        # is echoed into the evidence.  A volume that already has a key keeps
        # the short budget (180 s).
        keygen_s = None
        if wait_for(b"host key generation running in background", 5):
            print(f"\n[g11a] fresh config volume: host key being generated, "
                  f"listening budget {SSHD_KEYGEN_BUDGET} s")
            t_key = time.time()
            wait_for(b"listening on port 22", SSHD_KEYGEN_BUDGET)
            keygen_s = time.time() - t_key
            # language-neutral: the guest may report in English or Chinese
            m = re.search(r"(?:took |用时 )(\d+) (?:ms|毫秒)(?:, |，)Miller-Rabin "
                         r"(?:tests p/q|测试次数 p/q): (\d+)/(\d+)", buf.decode("latin-1"))
            if m:
                print(f"\n[g11a] guest keygen report: {m.group(1)} ms, "
                      f"Miller-Rabin tests p/q {m.group(2)}/{m.group(3)}; "
                      f"waited {keygen_s:.0f} s of wall clock for the listener")
        else:
            wait_for(b"listening on port 22", 180)
        # Serial-idle barrier: keep pumping until 1 s passes with no
        # new guest output, so the UART line is free and net_accept()
        # is actually spinning.
        quiet_since = time.time()
        while time.time() - quiet_since < 1.0:
            n0 = len(buf)
            pump(0.2)
            if len(buf) != n0:
                quiet_since = time.time()
        if b"listening on port 22" in buf:
            print("\n[g11a] PASS sshd-listen")
        else:
            print("\n[g11a] FAIL sshd-listen"); ok = False
        # host client through the hostfwd
        cli_out = None
        # TCG: the guest's SSH handshake (KEX + AES + RSA) takes tens of
        # seconds per stage; a short banner/kex timeout aborts a session
        # the guest is still working on.  Generous windows, and a
        # second attempt: the first SYN can still arrive in the
        # millisecond between the idle barrier and the accept loop's
        # next poll, which QEMU answers with an RST.  Real clients
        # retry; a retry loop is not a lowered bar, it is the same
        # predicate applied to a transient connect refusal.
        for attempt in (1, 2, 3):
            try:
                c = paramiko.SSHClient()
                c.set_missing_host_key_policy(paramiko.AutoAddPolicy())
                c.connect("127.0.0.1", port=2223, username="oc", password="oc",
                          timeout=90, banner_timeout=420, auth_timeout=420,
                          allow_agent=False, look_for_keys=False)
                _, out, _ = c.exec_command("uname", timeout=420)
                cli_out = out.read().decode("latin-1")
                c.close()
                break
            except Exception as e:
                print(f"\n[g11a] sshd connect attempt {attempt} failed: {e}")
                if attempt == 3:
                    break
                time.sleep(5)
        if cli_out is not None and "Open Cube OS" in cli_out:
            print(f"\n[g11a] PASS sshd-exec (client saw: {cli_out.strip()!r})")
        else:
            print(f"\n[g11a] FAIL sshd-exec (client saw: {cli_out!r})"); ok = False
        if wait_for(b"exec: captured ", 420):
            print("\n[g11a] PASS sshd-capture-log")
        else:
            print("\n[g11a] FAIL sshd-capture-log"); ok = False
        wait_for(b"ush>", 120)
        sock.sendall(b"poweroff\n")
    finally:
        pump(5.0)
        try:
            child.wait(timeout=30)
        except Exception:
            child.kill()
        sock.close()
        server.terminate()
    print("\n[g11a] " + ("ALL PASS" if ok else "FAILURES"))
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
