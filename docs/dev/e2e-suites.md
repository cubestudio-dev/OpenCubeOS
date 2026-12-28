<!-- SPDX-License-Identifier: Apache-2.0 -->
# End-to-end suites

The deep tests that gate a release. All of them drive a real QEMU
boot through pexpect on the serial console; the matrix below is
what the release evidence quotes (real outputs, skip counts
declared). CI itself is build-only - these run in the test environment at release time
(`tools/build_release.sh --deep`).

## 1. The verification matrix

| # | Gate | Tool | The line it must print |
|---|------|------|------------------------|
| 1 | Host unit tests (`make test`) | `tools/run_host_tests.py` | all harnesses PASS (SKIP-FIXTURE declared) |
| 2 | Full regression 31/31 | `tools/run_fix4_regression.py` | `=== 31/31 checks passed` |
| 3 | SSH E2E | `tools/ssh_g11a_e2e.py` | `[g11a] ALL PASS` (5 checks) |
| 4 | HTTPS E2E | `tools/run_fix4_https_e2e.py` | `=== 8/8 HTTPS E2E checks passed` |
| 5 | Watchdog/logging/health | `tools/wp12_watchdog_logging_e2e.py` | S1-S14 |
| 6 | TUI / Chinese / desktop | `tools/wp10_*.py` | per-suite |
| 7 | Mega-app smoke | the WP-l1apps-merge smoke script | 21/21 |

## 2. The regression gate - all 31 checks

`tools/run_fix4_regression.py` boots the ISO (512M, `-serial mon:stdio`, e1000 user-net, an HMP monitor unix socket for the
framebuffer assertion), waits for `ush>`, runs 25 commands, then
checks. Each pattern is scoped to ONE command's output section
(BUG #64 fix: whole-log matching was structurally always-true) and
the echoed command line is stripped so name-bearing patterns can
never be self-satisfied.

**Boot group (6)**

1. screen framebuffer alive (BUG #66) - HMP screendump, >= 2
   colors + a measurable foreground ratio (serial-only gates once
   passed on a dead panel)
2. boot banner ready - `Open Cube OS User-space Shell \(3\.0\.0`
3. boot prompt hint - `Type 'help' for built-in commands`
4. boot complete OK - `boot complete\.+ OK`
5. exception self-test 3/3
6. command count >= 276 - counted dynamically from the `help -a`
   registry rows (measured **284** on the WP-l1apps-merge tree);
   the interface-freeze floor

**System group (2)**

7. uname current tree - version regex incl. WP-10/11/12/13/14
   markers
8. crashlog clean boot - `no exceptions recorded|0 entries|N entries`

**Self-test programs group (17)**

9. heaptest pass - `\bPASS\b`
10. fstest pass - `VFS self-test.*PASS`
11. cryptotest NIST pass
12. l1test wp8b loader 14/14 - `ext_wp8b selftest 14/14 - PASS`
13. l1test job steps PASS
14. l1test overall PASS
15. hello output
16. fork_test
17. exec_test
18. pipe_test
19. signal_test
20. select_test
21. mmap_test
22. mmap_multi
23. g7mmap (BUG-0281)
24. p3_test (priority)
25. g6_test full chain - async tally `failed tests = 0` (separate
    300 s wait)

**Dynamic-link group (5)**

26. dyn_hello - `hello from dynamic program`
27. so_test - `foo_add(2,3)=5`
28. dlsym_test - `foo_add(7,8)=15`
29. pie_test - `loaded at 0x...`
30. reloc_test - `foo_add=30 foo_global=42 fp=300`

**Security group (1)**

31. p0leak fence pass - `all kernel-address probes fenced`

Exit code = number of failed checks; the release matrix quotes
31/31.

## 3. The SSH E2E (5/5) - tools/ssh_g11a_e2e.py

Direction A (guest client -> host `tools/paramiko_sshd.py` on
:2222):

1. `ssh-auth` - `[ssh] authenticated (USERAUTH_SUCCESS)`
2. `ssh-exec` - `[ssh] exec output: hello-from-OpenCubeOS-kernel-ssh`

Direction B (guest `sshd 22 oc oc` <- host paramiko client via
hostfwd tcp::2223-:22):

3. `sshd-listen` - `listening on port 22`
4. `sshd-exec` - client `uname` returns `Open Cube OS`
5. `sshd-capture-log` - `exec: captured N bytes of output`

Operational notes baked into the tooling:

- TCG RSA-2048 keygen > 500 s - pre-seed the host key (n||d, 256 B
  each, e=65537) into `build/etc.img` with
  `tools/host_keygen_etc.py`; the loader takes the "key already on
  disk" fast path (`OC_ETC_IMG` selects the pre-seeded image).
- Generous paramiko timeouts (banner 420 s) - every TCG handshake
  stage takes tens of seconds.
- Warm the ARP cache with one client-direction packet before the
  server test (cold-cache SYN-ACK stall).

## 4. The HTTPS E2E (8/8) - tools/run_fix4_https_e2e.py

Against `tools/https_test_server.py` (one-request OpenSSL server
matched to the kernel client: TLS 1.2 only, 0x0067
DHE-RSA-AES128-SHA256, 1024-bit RFC 3526 DH, self-signed; `observe`
mode = raw-byte close_notify recorder; `eof` mode = hard-close
truncation server):

0. **self-signed chain REFUSED by default** (BUG #21 acceptance) -
   `config set tls.insecure 1` is the explicit opt-in used for the
   compatibility pass
1. TLS handshake - kernel logs `Connecting ... (TLS)`
2. TLS 1.2 + cipher DHE-RSA-AES128-SHA256 (0x0067) negotiated
   (server side)
3. encrypted `GET /hello.txt` received (server side)
4. canonical body served (`body=24`)
5. kernel saved the body (`wget` + `cat /wget_https.html` matches)
6. kernel close_notify observed (raw-byte recorder mode)
7. **truncation guard** - the hard-close server (`eof` mode) makes
   the kernel fail promptly (< 45 s, error text) instead of
   hanging

Cert/DH fixtures are generated in-run: openssl self-signed
RSA-2048 + DH params pinned to the RFC 3526 1024-bit MODP group
(ASN.1-built from the server's own `P_HEX`).

## 5. The mega-app smoke (21/21)

Phase A - classic dispatch is byte-compatible: `disk-tool lsblk`,
`net-tool ip`, `sound-tool sound`, `sysdiag health`, `hwinfo uname`, `power sleep 1`, `files df`, `update status`,
`disk-tool direct lsblk`, and the unknown-op usage line.

Phase B - the wizards: every app's no-arg menu renders and quits
on `q`; `disk-tool` runs lsblk through menu key 1 + the ENTER
pause; `update` walks steps 1-2 for real (network check, A/B
absence handling) and returns to ush cleanly.

Note: there is no committed `tools/test_megaapps.py` in the tree -
the smoke rig is referenced as "the WP-l1apps-merge smoke script"
(21/21 quoted in the release notes); a maintainer reproducing the
matrix re-creates it from the Phase A/B checklists above.

## 6. Host unit tests - tools/run_host_tests.py

The harnesses compile L0 components host-side and run them:
multiboot2 parser (ASAN), crypto (NIST AES/SHA/HMAC, RSA, X.509,
AEAD), TLS 1.3 key schedule vs RFC 8448, TCP congestion control
(CUBIC), block-512 gate, and the subsystem batteries (BT, WiFi,
camera, SCSI, IR, touchpad). SKIP-FIXTURE harnesses run for real
when the openssl fixtures exist - the state is always declared.
Full inventory: [host-tests.md](host-tests.md).

## 7. Watchdog / TUI / Chinese suites

`tools/wp12_watchdog_logging_e2e.py` - 14 scenarios S1-S14: klog
levels/switches, logcat filters, dmesg replay, logctl,
persistence + rotation `.1` chains, the global filter, **S12: the
Intel TCO real reset + second boot** (q35, `-no-reboot`, discover,
arm, starve, assert the second boot), **S13: ACPI WDAT** (a
synthetic-but-valid WDAT table injected with
`tools/make_wdat_table.py` via `-acpitable` drives the real q35
TCO registers), policy kill, health JSON.

`tools/wp10_*.py` - TUI/Chinese/desktop/ chipset / timer / wireless /
camera families; the manual verifier re-runs FLAPPING checks as
isolated fresh-QEMU scenarios (QEMU drops serial RX bytes after
HMP screendumps - verified with an in-kernel RX trace; functional
rounds therefore never take screenshots).

## 8. pexpect mechanics and serial-echo tolerance

The shared patterns every suite inherits
(`tools/qemu_runner.py`):

- `pexpect.spawn(QEMU, [...], encoding="latin-1", codec_errors="replace")` - latin-1 so every byte survives; NULs
  stripped before regex.
- Prompt regex `(?:ush>|oc>)\s` (override `OC_PROMPT`); the v2
  flow adapter `boot_to_recovery()` sends `exit` at `ush>` to
  reach the `oc>` recovery prompt.
- `strip_ansi()` removes CSI sequences before matching.
- **Serial-echo tolerance** - the "ega]" phenomenon: when the
  guest echoes the typed command, the echo can overlap the
  *output* of the same command and eat the leading `"e"` of a
  `[tag]` bracket, so `gen_api_docs.py` treats `[tag]` brackets as
  optional and the regression gate scopes every pattern to its own
  command section and strips the echo line first.
- Keystrokes a serial link cannot carry (arrows/Home/End) go
  through the HMP monitor `sendkey`; pointer input via QMP
  `input-send-event` (HMP mouse_move is dead on `-display none` +
  QEMU 10); screendumps via HMP `screendump` on a unix monitor
  socket; raw serial via unix-socket chardevs when control bytes
  must arrive verbatim.
- Known flake source: QEMU intermittently drops serial RX right
  after an HMP screendump -> functional rounds never take
  screenshots; flapping checks re-run isolated
  (`wp10_native_manual.py`).

## 9. NIC frame offload and tick units (WP-11b-fix1) - what the rtl8139
## model can show

QEMU's `rtl8139` is the only Realtek model, and it emulates the C+
descriptor mode (QEMU reports PCI revision 0x20): tag insertion, transmit
checksum offload and large send can therefore be verified dynamically on
that one chip. Everything of the RTL8169/8168/8125/8126 family is
source-reviewed against the datasheets only (KNOWN_ISSUES.md,
KI-WP11B-06 and KI-WP11B-07).

The scripts named in the table are the working scripts of WP-11b-fix1; they are archived with the evidence of that package and are not in the public tree (the method column stays the description of each check).

| Check | How | The line it must print |
|---|---|---|
| Software completion and 802.1Q helpers | `nic_offload selftest` (one boot, `OC_NETDEV=rtl8139`) | three `=> PASS` lines (tag insert/extract, TCP completion, UDP completion) |
| Transmit checksum + segmentation | `nic_offload on all`, `nic_offload tso-test`, `dns example.com`, `nic_thru`; capture on the netdev (`-object filter-dump`), verified with `wp-11b-fix1/scripts/pcap_verify.py` (archived evidence) | `bad_ip=0 bad_l4=0`, `tso_seq_continuous=yes`, each burst's `max_payload` equal to its MSS |
| Receive poll trace | `rtl8139` after traffic | `rx poll trace` lines (index, action, length, status word) |
| 802.1Q end to end | `wp-11b-fix1/scripts/fix1_vlan_two_vm.py <iso> <out>`: two guests on a socket netdev, static addresses, distinct MACs | `E2E step: ... => PASS` x 13 (S0-S6: untagged baseline, hardware tag + hardware strip, VID filter drop and admit, tagged replies, software tag + strip, tags off) |
| First connect after a mode switch | `wp-11b-fix1/scripts/fix1_connect_stress.sh <iso> <boots> <out-dir> cp` (control: `np`) | `failed_connects=0` on every boot |
| Tick unit | `wp-11b-fix1/scripts/fix1_tick_timing.py <iso> <out>`: guest A against a guest frozen with the monitor (`stop`), so nothing answers | `ms per tick` about 10 and the wall times of the ARP, ICMP and connect waits equal to their comments |
| Fork-stress audit | `wp-11b-fix1/scripts/fix1_fork_audit.py <run-dir> [command] [out]` over the logs of `fix1_accept_loop.sh` | one `CLEAN` line per boot; the last two lines give the launches really made and the panics |
| Boot census | `wp-11b-fix1/scripts/fix1_boot_census.py <build> <dir-or-log>... [out]` | `NORMAL / NO-MEDIUM / ZERO-PROGRAMS` counts; a boot without programs is never a pass |
| 4 x 16 MiB gate verdict | `wp-11b-fix1/scripts/fix1_long_tests.sh <repo> <evidence> thru4` (peer `thru_srv.py` on port 8901) | the verdict is in the logs, never the runner's exit code: guest `byte verification 100% PASS`, four `complete` lines in the peer log, no `connect FAILED` (KI-WP11B-17) |

`ping` on this stack always sends four echoes; a missing answer costs
3 s each (300 ticks at 100 Hz).

## 10. Operational notes changed by WP-11b-fix1

- `nic_offload on ...` switches the RTL8139 to its C+ datapath (the chip
  is reset); `nic_offload off` returns to the non-Plus path. Offload is
  off by default; the stack completes in software whatever the device
  does not take, so the frame on the wire is identical either way.
- `nic_vlan tag <vid>` tags every transmitted frame (hardware when
  `nic_offload on vlan` was given, software otherwise). `nic_vlan filter
  on` receives only the VIDs added with `nic_vlan filter add` - add them
  first; untagged frames are never filtered.
- A TCP frame that arrives for a connection while a thread is inside a
  send sequence on it is put aside by the 10 ms interrupt poll and
  processed by the next poll (KI-WP11B-17). A thread's own nested poll -
  the ARP resolve inside a send - still reads the ring and processes a
  frame of that owner there; otherwise the ARP reply queued behind it
  would never be read.
- A boot that prints `NO MEDIUM` or `L1 apps: 0 program(s)` has no L1
  programs (`ush: command not found` for everything): a stock boot
  anomaly (KI-WP11B-13, item 3; on 2026-12-24: 6 of 136 boots inside the
  fix1 regression chain, 0 of 96 in the re-runs afterwards, 1 of 48 of the
  previous release's ISO in the same loop). Such a boot is "not run" for
  every loop and gate; boot again, and count it in the record
  (`wp-11b-fix1/scripts/fix1_boot_census.py` (archived evidence)).
- `wp-11b-fix1/scripts/fix1_fork_loop.sh` (archived evidence) prints `forks=<its
  argument>` for every boot, boots without programs included. Count what
  happened with `wp-11b-fix1/scripts/fix1_fork_audit.py <run-dir>`
  before quoting a fork-stress number.
- The joint test's HTTP line: on the read-only root `wget` always falls
  back to the console and prints only the body bytes that came with the
  headers (KI-WP11B-20). When the server sends the body in a segment of
  its own the line ends after `cannot create file, printing to console:`
  although the exchange completed; keep a capture (`OC_PCAP`) of the step
  so the exchange itself is on record.
- `g6_test` T5 fails on every boot from the CD alone (`g6_test: T5 FAIL`
  and `failed tests = 1` in the deep gate's log since build 605) while both
  gates stay green: check 25's pattern accepts any `=PASS=` line of another
  sub-test, and the L1 battery is a liveness battery. Read the g6 tally
  before quoting 31/31 or 33/33 (KI-WP11B-21; one probe boot in
  `wp-11b-fix1/ki21/g6-t5-probe.log.txt` (archived evidence): the root is the CD,
  `mkdir /tmp/g6a` answers `cannot create`).
- On the Q35 machine no L1 program starts at all (KI-WP11B-19), so a boot
  gate there can only check the shell banner.

## 11. Disk-boot batteries and the program medium (WP-11b-realtek-wired-nic-fix5)

Three batteries boot a system from a disk and run L1 programs on it.
Since the L1-elf-loading rebase the programs live on the release
medium, so each battery attaches `build/opencube.iso` as the program
medium (the kernel mounts it as its root; the hard disk still boots
first).  Until this package none of them was run by a gate, and all
three had gone stale (ledger row 72); running them found four kernel
defects (rows 66 to 70).

| Battery | Tool | The line it must print | What it proves |
|---|------|------|------|
| OCIRE recovery (6 cases) | `tools/run_wp07_tests.py` | `[wp07] 6/6 passed` | the ESP listed over a GPT FAT32 volume; a forged update signature refused; a signed package flashed to slot B and armed - the recovery kernel of the test disks is compiled with a throwaway public key (`make OCIRE_ED25519_PUB=...`), the committed anchor is not touched and the project-key build is restored afterwards; a dead slot B abandoned on the next boot; two failed boots route to OCIRE with the [R]/[C] menu; a dead S3 wake vector leaves SLEEP_ARMED behind and brings the [W]/[R]/[C] menu |
| OCIRE-supervised boot (3 cases) | `tools/run_ocire_supervised_tests.py` | `supervised battery: 3 passed, 0 failed` | the supervisor hands the machine to OCOS, whole-disk protection armed, boot signal written, protected log agent, kill refused, the 60 s watchdog disarmed, and on an unsupervised boot the embed dormant while the recovery disk stays write-closed by its anchors (`ocembed_early_protect()`, WP-compat-and-security-hardening B2).  Its on-disk verify step (recovery-shell `syscheck` and `logread` after a supervised boot) is open on the dual-slot recovery disk (ledger row 73): the two supervised cases end as FAIL until it is resolved |
| A/B update chain (10 links) | `tools/abchain_e2e.py` | `=== update full-chain: ALL PASS` | slot-A boot from the A/B disk, DHCP, `config set` on the read-only medium, `update --status` with the A/B disk present, the wizard through download, SHA256, the flash to slot B and the boot flag, the reboot into slot B with the package kernel, and the two byte proofs against the disk image |

All three need `make all` once, run one guest at a time, and rebuild
their own test disks (`build/ocire/*.img`, `build/abdisk.img`: about
1.3 GiB - delete them when space is short).  The chain battery serves
its manifest and package from a fixture on TCP port 8008 and rebuilds
the kernel twice for the package; the others need the loader binaries
under `build/ocbl/`.
