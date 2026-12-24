# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
#!/usr/bin/env python3
"""Run QEMU ISO boot and execute shell commands, capturing output.

Usage: python3 qemu_runner.py <iso_path> <command1> [command2 ...]

Commands prefixed with "@" are executed in the QEMU human monitor
(HMP) instead of the guest shell - the serial console is multiplexed
with the monitor via -serial mon:stdio, so Ctrl-A c switches to it.
This drives WP-10d tests: device_add/device_del (USB hot-plug),
sendkey (USB keyboard input), mouse_move (USB mouse input).

Env:
  OC_USB_SERIAL_ECHO=1  start a TCP echo server and attach QEMU as a
                        socket chardev client, so the guest's
                        usb-serial port loops back (TX -> RX)
  OC_CMD_TIMEOUT=300    per-command timeout
"""
import sys, os, re, time, signal, socket, threading
import pexpect

# Setup LD_LIBRARY_PATH + QEMU paths
# Toolchain layout (no-root sandbox install): OC_TOOLS points at the
# extracted toolchain root (usr/bin, usr/lib, usr/share). Override with
# the OC_TOOLS environment variable when your layout differs.
OC_TOOLS = os.environ.get("OC_TOOLS", os.path.expanduser("~/opt/extract"))


def _oc_tools_layout(root):
    """Resolve the toolchain layout: extraction root vs system install.

    The historical default (~/opt/extract) is a `dpkg -x` EXTRACTION
    ROOT, so tools live at <root>/usr/bin and firmware at
    <root>/usr/share.  A system install sets OC_TOOLS=/usr and the
    tools live at /usr/bin DIRECTLY - blindly joining "/usr" + "/usr/bin"
    produced "/usr/usr/bin/qemu-system-x86_64", which pexpect rejects as
    "command not found" (live-caught running the release gates on the
    permanent host, which has no extract layout).  Return (bindir,
    sharedir, libdir) for whichever shape this root actually is, and
    let the caller fall back to PATH when the binary is not under it.
    """
    bindir = os.path.join(root, "usr", "bin")
    sharedir = os.path.join(root, "usr", "share")
    libdir = os.path.join(root, "usr", "lib", "x86_64-linux-gnu")
    if not os.path.isdir(bindir) and os.path.isdir(os.path.join(root, "bin")):
        bindir = os.path.join(root, "bin")
        sharedir = os.path.join(root, "share")
        libdir = os.path.join(root, "lib", "x86_64-linux-gnu")
    return bindir, sharedir, libdir


_OC_BINDIR, _OC_SHAREDIR, _OC_LIBDIR = _oc_tools_layout(OC_TOOLS)
LIB_PATHS = [_OC_LIBDIR, os.path.join(OC_TOOLS, "usr", "lib")]
ENV_LD = ":".join(LIB_PATHS)

QEMU_BIN = os.path.join(_OC_BINDIR, "qemu-system-x86_64")
if not os.path.exists(QEMU_BIN):
    import shutil as _shutil
    QEMU_BIN = _shutil.which("qemu-system-x86_64") or QEMU_BIN
SEABIOS_DIR = os.path.join(_OC_SHAREDIR, "seabios")
QEMU_DATADIR = os.path.join(_OC_SHAREDIR, "qemu")

# v2.0.0 boot flow: the kernel launcher boots straight into the ring-3
# ush shell, so the serial prompt is 'ush>' after boot and 'oc>' only
# after the user exits ush (or the launcher fails and falls back to the
# recovery shell). Both prompts are valid command-completion markers.
# OC_PROMPT overrides the pattern for special cases (e.g. waiting for a
# sub-shell or a login banner).
PROMPT_RE = os.environ.get("OC_PROMPT", r"(?:ush>|oc>)\s")

def strip_ansi(s):
    s = re.sub(r'\x1b\[[0-9;]*[a-zA-Z]', '', s)
    s = re.sub(r'\x1b\[\?\d+[a-zA-Z]', '', s)
    s = re.sub(r'c\x1b', '', s)
    return s

# ------------------------------------------------------------------
# v2.0.0 boot-flow adapter
# ------------------------------------------------------------------

def boot_to_recovery(child, boot_timeout=150, exit_timeout=60):
    """Drive a freshly spawned QEMU child from power-on to the oc>
    recovery-shell prompt.

    v2.0.0 boots straight into the ring-3 ush shell, so legacy tests
    that need the L0 recovery prompt must first leave ush.  On v1 ISOs
    (already at oc>) this is a no-op.  Returns the concatenated pre-
    prompt output, or raises pexpect.TIMEOUT/EOF.
    """
    import pexpect as _px
    i = child.expect([r"ush>\s", r"Type 'help' for commands",
                      _px.TIMEOUT, _px.EOF], timeout=boot_timeout)
    pre = child.before
    if i == 0:
        # 3.0.0-WP04-fix1 INTENTIONALLY removed the L0 recovery shell:
        # ush now answers `exit` with "ush: 'exit' is not available; use
        # 'shutdown' to power off, 'reboot' to restart" and there is no
        # oc> to fall through to (WP-03 deleted the L0 user plane).  Old
        # behaviour: send exit, wait for the oc> banner, raise TIMEOUT.
        # That made every legacy caller fail on a modern ISO even though
        # ush is perfectly able to run their commands.  So: try exit once,
        # and if the recovery banner does not follow, keep the session on
        # ush> - it is the interactive shell the callers actually need.
        child.sendline("exit")
        j = child.expect([r"Type 'help' for commands", r"ush>\s",
                          _px.TIMEOUT, _px.EOF], timeout=exit_timeout)
        pre += child.before + (child.match.group(0) if j in (0, 1) else "")
        if j == 1:
            # ush refused the exit (declared WP-10d-era behaviour).  The
            # shell is alive and its line editor is armed, which is what
            # the caller needs, so return instead of raising.
            return pre
        if j != 0:
            raise _px.TIMEOUT("recovery shell did not come up after exit")
    elif i == 1:
        pre += child.match.group(0)   # keep the banner text in the stream
    elif i != 1:
        raise _px.TIMEOUT("no shell prompt (ush> or recovery banner) within "
                          f"{boot_timeout}s")
    # v2.0.0: the banner match above fires mid-banner (the READY line),
    # BEFORE interactive_loop() has run shell_lineedit_init() - bytes sent
    # in that window can be dropped by the editor's queue reset.  Wait for
    # the actual oc> prompt so the line editor is armed before we return.
    k = child.expect([r"oc>\s", _px.TIMEOUT, _px.EOF], timeout=exit_timeout)
    if k != 0:
        raise _px.TIMEOUT("recovery prompt (oc>) did not appear within "
                          f"{exit_timeout}s")
    return pre + child.before

# ------------------------------------------------------------------
# OC_USB_SERIAL_ECHO: loopback server for the guest usb-serial port
# ------------------------------------------------------------------

class EchoServer(threading.Thread):
    """Accepts one TCP connection and echoes every byte back."""
    def __init__(self, port):
        super().__init__(daemon=True)
        self.port = port
        self.sock = socket.socket(socket.AF_INET,
                                  socket.SOCK_STREAM)
        self.sock.setsockopt(socket.SOL_SOCKET,
                             socket.SO_REUSEADDR, 1)
        self.sock.bind(("127.0.0.1", port))
        self.sock.listen(1)

    def run(self):
        try:
            conn, _ = self.sock.accept()
            conn.settimeout(0.2)
            while True:
                try:
                    data = conn.recv(256)
                    if not data:
                        break
                    conn.sendall(data)
                except socket.timeout:
                    continue
                except OSError:
                    break
        except OSError:
            pass


def run_qemu_commands(iso_path, commands, timeout_per_cmd=30):
    """Boot ISO, run commands, return all output."""
    cmd = [
        QEMU_BIN,
        "-m", "512M",
        "-cdrom", iso_path,
        "-boot", "d",
        "-L", QEMU_DATADIR,
        "-L", SEABIOS_DIR,
        "-vga", "std", "-display", "none",
        "-serial", "mon:stdio",
        # User-mode networking + e1000 NIC (so the kernel e1000 driver finds it)
        "-netdev", "user,id=n1,hostfwd=tcp::%d-:22" % int(os.environ.get("OC_HOSTFWD_PORT", "2299")),
        "-object", "filter-dump,id=f0,netdev=n1,file=%s" % os.environ.get("OC_PCAP", "/tmp/render/alt_net.pcap") + "",
        "-device", "e1000,netdev=n1",
    ]
    # WP-10d-pre: OC_BOOT_DISK=1 boots the first hard disk (-boot c) with
    # NO cdrom attached - used to prove a disk made with the in-system
    # abdisk / install commands boots on its own (rule-9 self-sufficiency).
    if os.environ.get("OC_BOOT_DISK", "").strip():
        cmd = [c for i, c in enumerate(cmd) if not (
            c == "-cdrom" or (c.startswith("-") is False and cmd[i-1] == "-cdrom"))]
        bi = cmd.index("-boot")
        cmd[bi + 1] = "c"
        print("[runner] OC_BOOT_DISK set: cdrom dropped, -boot c")
    # WP-10u: allow the guest to reboot (end-to-end update test drops
    # -no-reboot so the 8042 reset actually restarts the machine).
    if os.environ.get("OC_ALLOW_REBOOT", "").strip():
        print("[runner] OC_ALLOW_REBOOT set: -no-reboot dropped")
    else:
        cmd.insert(cmd.index("-boot"), "-no-reboot")
    # WP-10b: replace the default NIC model to exercise the WP-10b
    # drivers one at a time (QEMU models only e1000/e1000e/igb/rtl8139
    # from the WP-10b list):
    #   OC_NETDEV=e1000e|igb|rtl8139 python3.13 tools/qemu_runner.py ...
    netdev_model = os.environ.get("OC_NETDEV", "").strip()
    if netdev_model:
        cmd[cmd.index("e1000,netdev=n1")] = f"{netdev_model},netdev=n1"
        print(f"[runner] netdev model: {netdev_model}")
    # WP-09-fix5: optional extra QEMU args (e.g. attach the /etc disk):
    #   OC_EXTRA_QEMU_ARGS="-drive if=ide,format=raw,file=build/etc.img"
    extra = os.environ.get("OC_EXTRA_QEMU_ARGS", "").split()
    if extra:
        cmd.extend(extra)
        print(f"[runner] extra args: {extra}")
    # WP-10d debug: optional QEMU tracing (OC_TRACE=/path/events.txt)
    trace_ev = os.environ.get("OC_TRACE", "").strip()
    if trace_ev:
        cmd.extend(["-trace", f"events={trace_ev}",
                    "-trace", "file=/tmp/oc-trace.log"])
        print("[runner] QEMU trace enabled")
    # WP-10d: USB serial loopback (guest TX -> echo server -> guest RX)
    echo = None
    if os.environ.get("OC_USB_SERIAL_ECHO", "").strip():
        echo = EchoServer(4450)
        echo.start()
        cmd.extend(["-chardev",
                    "socket,id=ser0,host=127.0.0.1,port=4450",
                    "-device", "usb-serial,chardev=ser0"])
        print("[runner] usb-serial loopback: echo server on :4450")
    env = os.environ.copy()
    env["LD_LIBRARY_PATH"] = ENV_LD

    print(f"[runner] starting QEMU: {os.path.basename(iso_path)}")
    print(f"[runner] will run {len(commands)} command(s): {commands}")
    
    cmd_timeout = int(os.environ.get("OC_CMD_TIMEOUT", "300"))
    child = pexpect.spawn(cmd[0], cmd[1:], env=env, timeout=cmd_timeout,
                          encoding='utf-8', codec_errors='replace')
    # real-time passthrough of all serial output to our stdout
    child.logfile_read = sys.stdout
    
    all_output = []
    def hmp_cmd(child, hcmd):
        """Switch to the QEMU monitor, run one HMP command, switch back.
        After switching back to serial the guest shell does NOT reprint
        its prompt (it never left it), so just let the switch settle."""
        child.send("\x01c")                     # Ctrl-A c -> monitor
        child.expect(r"\(qemu\)", timeout=10)
        child.sendline(hcmd)
        child.expect(r"\(qemu\)", timeout=20)
        out = strip_ansi(child.before)
        child.send("\x01c")                     # Ctrl-A c -> serial
        time.sleep(0.5)
        return out

    try:
        # Wait for boot prompt (v2: ring-3 ush by default, oc> on fallback)
        child.expect(PROMPT_RE, timeout=30)
        boot_output = child.before
        all_output.append(("BOOT", strip_ansi(boot_output)))
        print(f"[runner] boot complete ({len(strip_ansi(boot_output))} chars)")

        for c in commands:
            if c.startswith("@"):
                hcmd = c[1:]
                print(f"[runner] HMP: {hcmd}")
                try:
                    out = hmp_cmd(child, hcmd)
                    all_output.append((c, out))
                except pexpect.TIMEOUT:
                    print(f"[runner] HMP TIMEOUT for '{hcmd}'")
                    all_output.append((c, "<<HMP TIMEOUT>>"))
                except pexpect.EOF:
                    print(f"[runner] HMP EOF for '{hcmd}'")
                    all_output.append((c, "<<HMP EOF>>"))
                continue
            print(f"[runner] sending: {c}")
            child.sendline(c)
            try:
                # 300s: 2048-bit DH modexp takes ~60-120s per op in QEMU (dhtest does 2)
                child.expect(PROMPT_RE, timeout=cmd_timeout)
                out = child.before
                # Strip the echoed command line at start
                lines = strip_ansi(out).split('\n', 1)
                if len(lines) > 1 and lines[0].strip() == c.strip():
                    out = lines[1]
                else:
                    out = strip_ansi(out)
                all_output.append((c, out))
                print(f"[runner] got {len(out)} chars for '{c}'")
            except pexpect.TIMEOUT:
                print(f"[runner] TIMEOUT for '{c}'")
                all_output.append((c, f"<<TIMEOUT after {cmd_timeout}s>>"))
            except pexpect.EOF:
                print(f"[runner] EOF for '{c}'")
                all_output.append((c, "<<EOF>>"))
                break
    finally:
        try:
            child.kill(signal.SIGKILL)
        except:
            pass
        child.close(force=True)
    
    return all_output

def main():
    if len(sys.argv) < 3:
        print(f"usage: {sys.argv[0]} <iso> <cmd1> [cmd2 ...]")
        sys.exit(1)
    iso = sys.argv[1]
    cmds = sys.argv[2:]
    
    out = run_qemu_commands(iso, cmds, timeout_per_cmd=120)
    
    print("\n" + "=" * 60)
    print("OUTPUT SUMMARY")
    print("=" * 60)
    for label, content in out:
        print(f"\n--- [{label}] ---")
        # Strip the last prompt line ('ush>' in v2, 'oc>' after exit/fallback)
        print(content.rstrip())

if __name__ == "__main__":
    main()


# =====================================================================
# BUG #66 FIX (P1, WP-fix-critical-security): framebuffer assertions.
# Every E2E driver used `-display none` and asserted ONLY the serial
# stream - the screen content was never machine-checked, so a dead or
# garbage panel passed every gate (the "serial green / screen broken"
# pattern of #110/#111).  These helpers take a REAL screendump through
# the QEMU human monitor and machine-assert its content.
# =====================================================================

def monitor_screendump(sock_path, ppm_path, timeout=15):
    """Connect to a QEMU HMP unix socket, issue `screendump`, and return
    the raw PPM bytes (None on any failure)."""
    import socket as _s
    try:
        s = _s.socket(_s.AF_UNIX, _s.SOCK_STREAM)
        s.settimeout(timeout)
        s.connect(sock_path)
        try:
            s.recv(4096)          # drain the banner
        except Exception:
            pass
        s.sendall(("screendump " + ppm_path + "\n").encode())
        buf = b""
        deadline = time.time() + timeout
        while time.time() < deadline:
            try:
                chunk = s.recv(4096)
            except Exception:
                break
            if not chunk:
                break
            buf += chunk
            if b"(qemu)" in buf:
                break
        s.close()
        # QEMU >= 9 writes the PPM asynchronously AFTER the HMP prompt
        # returns (a background QMP job); reading the file immediately
        # races it. Live-caught on the 3.0.0-WP-boot-stack release
        # re-run against QEMU 10: 'unparseable screendump' (truncated
        # read) / 'screendump failed (no monitor / no file)' (read
        # before the write started). Wait for the file to appear and
        # its size to settle before handing the bytes to the parser.
        deadline = time.time() + 5
        last_size = -1
        while time.time() < deadline:
            try:
                size = os.path.getsize(ppm_path)
            except OSError:
                size = -1
            if size > 0 and size == last_size:
                break
            last_size = size
            time.sleep(0.1)
        with open(ppm_path, "rb") as f:
            return f.read()
    except Exception:
        return None


def ppm_stats(ppm):
    """Parse a P6 PPM and return (distinct_colors, total_samples), or
    (0, 0) when the dump is not a parseable P6."""
    if not ppm or not ppm.startswith(b"P6"):
        return (0, 0)
    # header: P6\n<w> <h>\n<max>\n<binary RGB>
    idx = 2
    dims = []
    while len(dims) < 3 and idx < len(ppm):
        # skip whitespace
        while idx < len(ppm) and ppm[idx:idx+1].isspace():
            idx += 1
        if ppm[idx:idx+1] == b"#":
            while idx < len(ppm) and ppm[idx:idx+1] != b"\n":
                idx += 1
            continue
        start = idx
        while idx < len(ppm) and not ppm[idx:idx+1].isspace():
            idx += 1
        try:
            dims.append(int(ppm[start:idx]))
        except ValueError:
            return (0, 0)
    if len(dims) < 3 or idx >= len(ppm):
        return (0, 0)
    idx += 1                      # the single newline after maxval
    body = ppm[idx:]
    colors = set()
    samples = 0
    # sample every 31st pixel to bound the cost on a 720x400 panel
    for off in range(0, len(body) - 2, 31 * 3):
        colors.add((body[off], body[off+1], body[off+2]))
        samples += 1
        if samples > 20000:
            break
    return (len(colors), samples)


def screen_assert_text(sock_path, ppm_path, min_colors=2, min_fg_ratio=0.002):
    """Assert the framebuffer shows TEXT.  A stock VGA text panel is
    exactly TWO colors (background + glyph foreground), so the machine
    assertion is: at least min_colors distinct colors AND the minority
    (foreground) pixels are a measurable fraction of the panel - a
    blank or garbage panel is one dominant color with (almost) nothing
    else.  Returns (ok, detail) - the BUG #66 panel assertion."""
    ppm = monitor_screendump(sock_path, ppm_path)
    if ppm is None:
        return (False, "screendump failed (no monitor / no file)")
    colors, samples = ppm_stats(ppm)
    if samples == 0:
        return (False, "unparseable screendump")
    if colors < min_colors:
        return (False, f"framebuffer uniform ({colors} color(s) in "
                       f"{samples} samples) - screen is blank")
    # count the dominant color's share
    ppm2 = ppm
    # reuse the same sampling stride as ppm_stats
    idx = 2
    dims = []
    while len(dims) < 3 and idx < len(ppm2):
        while idx < len(ppm2) and ppm2[idx:idx+1].isspace():
            idx += 1
        if ppm2[idx:idx+1] == b"#":
            while idx < len(ppm2) and ppm2[idx:idx+1] != b"\n":
                idx += 1
            continue
        start = idx
        while idx < len(ppm2) and not ppm2[idx:idx+1].isspace():
            idx += 1
        try:
            dims.append(int(ppm2[start:idx]))
        except ValueError:
            return (False, "unparseable PPM header")
    idx += 1
    body = ppm2[idx:]
    counts = {}
    n = 0
    for off in range(0, len(body) - 2, 31 * 3):
        c = (body[off], body[off+1], body[off+2])
        counts[c] = counts.get(c, 0) + 1
        n += 1
        if n > 20000:
            break
    dominant = max(counts.values())
    fg_ratio = 1.0 - (dominant / max(1, n))
    if fg_ratio < min_fg_ratio:
        return (False, f"framebuffer near-uniform ({colors} colors but "
                       f"{fg_ratio*100:.2f}% non-dominant pixels) - "
                       f"screen is blank/garbage")
    return (True, f"{colors} distinct colors, {fg_ratio*100:.2f}% "
                  f"non-dominant pixels in {n} samples")
