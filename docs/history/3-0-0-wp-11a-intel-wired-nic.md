---
title: "v3.0.0-WP-11a-intel-wired-nic — Open Cube OS 3.0.0-WP-11a-intel-wired-nic (build 628)"
---

# v3.0.0-WP-11a-intel-wired-nic: Open Cube OS 3.0.0-WP-11a-intel-wired-nic (build 628)

| | |
|---|---|
| **Version** | `v3.0.0-WP-11a-intel-wired-nic` |
| **Build** | **628** (as the Release says; the tag commit `5e8a5daed` has `git rev-list --count` 607, + 21 = 628). |
| **Date** | 2026-12-18 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-11a-intel-wired-nic |
| **Assets** | 4 (listed below with digests) |

## Summary

Intel wired NICs: e1000e (82574 Rev 3.3 - 2 queues + RSS; 82583V Rev 2.6 - 1 queue), igb (16 queues, 0x40 stride), ixgbe (RETA 0x0EB00), i40e (XL710 Rev 2.8) and ice (E810 613875 Rev 2.8), with every register constant traceable to a manual address and line number. The ice datapath is complete. i40e no longer hard-codes its queue base (`PFLAN_RX_QALLOC`/`PFLAN_TX_QALLOC` are read at probe and trusted only when VALID is set). Missing chips are graded separately: I217-LM / I217-V A-grade (the I217 register map compared field by field), I218-V / I218-LM B-grade, E835 B-grade and implemented, with RSS and MSI-X deliberately not claimed for it.

Two real protocol defects were found and fixed: synchronous UART logging on the incoming-SSH critical path (426,960 ticks between SERVICE_REQUEST and SERVICE_ACCEPT, brought to 29,180), and `sshd` greeting the live session's own connection with a second SSH banner. The SSH client's bare 800-tick idle budget became `SSH_RECV_IDLE_TICKS = 1500`, an idle timer reset on every byte.

Gates on the final ISO: HTTPS E2E 8/8, SSH both directions 5/5, L1 regression 33/33, strict dual-track BIOS + UEFI GREEN, `make all` 0 errors 0 warnings. The Release also retracts the earlier "HTTPS 7/7" figure as a false positive (KI-WP11A-16) and states what QEMU cannot demonstrate (e1000e RX multi-queue, KI-WP11A-09) and the TCG throughput figures (KI-WP11A-10).

## Release notes (verbatim from the GitHub Release)

> Copied unchanged on 2026-12-26 from the Release named above; only the heading levels were demoted so that they nest under this page.

### Open Cube OS 3.0.0-WP-11a-intel-wired-nic

Build **628** (derived from `git rev-list --count HEAD + 21`, not hand-written).

The SSH fix in this build is a real one: every blocking read in the SSH client used a bare
`800`-tick idle budget (8 s), which is shorter than a post-NEWKEYS reply costs under TCG, so a
slow-but-healthy peer was aborted. It is now `SSH_RECV_IDLE_TICKS = 1500`; the budget is an idle
timer reset on every byte, so a dead peer is still bounded. Server direction now passes too.

### Intel wired NICs

Every register constant is traceable to a manual address and line number: e1000e
(82574 Rev 3.3 - 2 queues + RSS; 82583V Rev 2.6 - 1 queue), igb (16 queues, 0x40
stride), ixgbe (RETA 0x0EB00), i40e (XL710 Rev 2.8) and ice (E810 613875 Rev 2.8).
The **ice datapath** is complete: queue enable through QENA_REQ/QENA_STAT, the
256-bit QRX_CONTEXT (BASE/QLEN/DBUFF), TAIL doorbells and descriptor DD completion.

**i40e** no longer hard-codes its queue base. `PFLAN_RX_QALLOC`/`PFLAN_TX_QALLOC`
are read at probe and only trusted when VALID is set, because on a part whose
queues are split across PFs, addressing 0..N would program another function's
queue.

**S3 resume** hooks were added for ice, igb and ixgbe. Each replays only what it
can legitimately rebuild; ice rewrites the QRX_CONTEXT because a reset destroys it.

### Missing chips: A-grade vs B-grade, stated separately

- **I217-LM / I217-V - A-grade.** The I217 datasheet (257741) register map was
  compared field by field against this driver's 82574 offsets; every one matches,
  so I217 is a device-ID extension, not a new layout.
- **I218-V / I218-LM - B-grade.** No I218 datasheet is held. Supported on
  same-family hardware principle and explicitly marked 真机待验.
- **E835 - B-grade, implemented.** Intel published no register manual for E835,
  only a four-page product brief. The brief's 800-series compatibility statement
  supplies the same-family basis, Linux hardware principles supply the queue-engine
  behaviour, and the driver is written from scratch under Apache-2.0 with **no GPL
  source copied**. RSS and MSI-X are deliberately **not** claimed, because both
  need the Admin Queue engine that only an A-grade manual can specify.

The B-grade risk is visible rather than hidden: `send`/`recv` succeed only when the
device genuinely sets a descriptor DD bit, so a wrong same-family assumption
produces a probe failure or a dead datapath instead of a silent fake success. One
run on real hardware settles it. 真机待验.

### Two real protocol defects found and fixed

**1. Synchronous UART logging on the incoming-SSH critical path.** One log line
costs about a thousand timer ticks under TCG; the tick trace showed **426,960
ticks between SERVICE_REQUEST and SERVICE_ACCEPT** - exactly where the client's
420 s auth timeout fired. Deferring the whole session's logging into a ring
brought the handshake from 456,000 ticks to **29,180 (~3 s)**.

**2. sshd greeted the live session's own connection with a second SSH banner.**
A filter-dump showed two banner segments at consecutive sequence numbers on the
single connection the client used, so every client aborted with `Invalid packet
blocking`. The one-session-at-a-time probe now compares connection identity and
leaves the live session strictly alone; a genuinely different peer is still
refused as before.

### Gates (all on the final ISO)

| Gate | Result |
|---|---|
| HTTPS E2E | **8/8 PASS** (incl. close_notify observed, truncation detected) |
| SSH both directions | **5/5 PASS** (`ssh-auth`, `ssh-exec`, `sshd-listen`, `sshd-exec`, `sshd-capture-log`) |
| L1 regression | **33/33 OK**, 0 failures |
| Strict dual-track | **BIOS + UEFI GREEN** under `-cpu qemu64,enforce -machine vmport=off` |
| Build | `make all`, **0 errors 0 warnings** |
| CI | workflow run [50200885173](https://github.com/cubestudio-dev/OpenCubeOS/actions/runs/50200885173) - success |

### Honest notes

- The earlier "HTTPS 7/7" figure was a **false positive** from predicates that
  could not fail. It is retracted in `KNOWN_ISSUES.md` (KI-WP11A-16) and must not
  be read as a regression.
- QEMU cannot demonstrate e1000e RX multi-queue: `max_queue_num` is always 0 under
  a user-mode netdev (KI-WP11A-09, source-audited). MSI-X, RSS and TX
  round-robin **are** proven; RX landing on queue 0 is the emulator's limitation.
- 64 MiB single-stream throughput is **0.116 MiB/s** under TCG, 4×16 MiB is
  **0.450 MiB/s**; both 100% byte-verified (KI-WP11A-10).
- E835, I218 and the XL710-class i40e register offsets remain **真机待验**.

### Assets

- `opencube-3.0.0-WP-11a-intel-wired-nic.iso` - bootable ISO (10,262,528 B)
- `ocse-3.0.0-WP-11a-intel-wired-nic.iso` - install medium
- `opencube-3.0.0-WP-11a-intel-wired-nic-update.tar.gz` - OTA package
- `opencube-3.0.0-WP-11a-intel-wired-nic-src.zip` - source archive (normalized, 17,320,290 B)

SHA256 digests for all four are in `website/assets/site-data.js` and match these
files byte for byte.

## Evidence in this repository

- Closing, inventory and manual-verification records under `docs/reports/`:

  - `docs/reports/docs/reports/WP-11a-intel-wired-nic-存量驱动盘点报告.md`
  - `docs/reports/docs/reports/WP-11a-intel-wired-nic-结项报告.md`
  - `docs/reports/docs/reports/WP-11a-intel-wired-nic-驱动官方手册查证记录.md`
- `evidence/wp-11a-intel-wired-nic/` (40 files). Note: `release-artifacts-build615-sha256.txt` records the artifact hashes of **build 615**; the Release assets are build 628 and none of the four digests in the table below appears in that file. The gate logs in this directory carry builds 614 and 615 in their names; the Release states that its gate table was run on the final ISO.

  - `evidence/wp-11a-intel-wired-nic/ci-green-final-run.txt`
  - `evidence/wp-11a-intel-wired-nic/e1000-family-test.log.txt`
  - `evidence/wp-11a-intel-wired-nic/e1000e-counters-after-ping.log.txt`
  - `evidence/wp-11a-intel-wired-nic/e1000e-dualqueue-rss.log.txt`
  - `evidence/wp-11a-intel-wired-nic/e1000e-hw-stats.log.txt`
  - `evidence/wp-11a-intel-wired-nic/four-component-zero-warning-build.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-8of8-final.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-8of8.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-https_eof_server.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-https_kernel.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-https_kernel_observe.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-https_observe.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-https_server.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-summary.log.txt`
  - `evidence/wp-11a-intel-wired-nic/igb-counters-after-ping.log.txt`
  - `evidence/wp-11a-intel-wired-nic/igb-family-test.log.txt`
  - `evidence/wp-11a-intel-wired-nic/igb-hw-stats.log.txt`
  - `evidence/wp-11a-intel-wired-nic/l1-regression-33of33.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-arp-dhcp-dns-icmp.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-http-full-body.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-https-fail-honest.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-https-real-2of8-harness.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-https-real-2of8-kernel.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-https-real-2of8-server.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-ssh-client-direction-pass.log.txt`
  - `evidence/wp-11a-intel-wired-nic/regression-l1-33of33-build614-final.txt`
  - `evidence/wp-11a-intel-wired-nic/regression-l1-33of33-build614-postrollback.txt`
  - `evidence/wp-11a-intel-wired-nic/regression-l1-33of33-build614.txt`
  - `evidence/wp-11a-intel-wired-nic/release-artifacts-build615-sha256.txt`
  - `evidence/wp-11a-intel-wired-nic/release-build-deep-build615.log.txt`
  - `evidence/wp-11a-intel-wired-nic/ssh-g11a-e2e-ALLPASS.log.txt`
  - `evidence/wp-11a-intel-wired-nic/strict-dual-track-BOTH-GREEN.log.txt`
  - `evidence/wp-11a-intel-wired-nic/strict-matrix-bios-uefi-postrollback.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-4x16mib-igb-final.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-4x16mib-igb-peer.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-4x16mib-igb.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-single-64mib-igb-final.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-single-64mib-igb-peer.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-single-64mib-igb-verified.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-single-64mib-igb.log.txt`

## Assets (Releases API, read on 2026-12-26)

| Asset | Size (bytes) | SHA-256 (Releases API `digest`) |
|---|---|---|
| `ocse-3.0.0-WP-11a-intel-wired-nic.iso` | 6,533,120 | `560042f77c2a77a536957966e6ec55c7ea6f20f1c898519024340d72229b686b` |
| `opencube-3.0.0-WP-11a-intel-wired-nic-src.zip` | 17,330,971 | `bc8dcfa9bf4c757d946b22c31a1b0c413d1bd468433d94574842d69871270d0f` |
| `opencube-3.0.0-WP-11a-intel-wired-nic-update.tar.gz` | 1,199,331 | `bc67ddecc2af92c95bcdfac59ab3dddb9f9f96036199bab0448bcdca69c5312a` |
| `opencube-3.0.0-WP-11a-intel-wired-nic.iso` | 10,262,528 | `55fdde96f43ec1b973414a7dbfdd77fd94e021b86cbed8493c3800c5bfe43acf` |

The Release text gives the size of the ISO as 10,262,528 B, which is the API size in the table; its src.zip size ("17,320,290 B") differs from the API size of the current asset (17,330,971 B). The four current digests are the API `digest` values in the table.

## Screenshots

None. No screenshot was captured or archived for this release; this page references the evidence files instead of substituting a picture from another build.

---

[← Back to the complete version archive](./index)

