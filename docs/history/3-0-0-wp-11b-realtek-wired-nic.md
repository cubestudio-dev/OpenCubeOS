---
title: "v3.0.0-WP-11b-realtek-wired-nic — Open Cube OS 3.0.0-WP-11b-realtek-wired-nic (build 634)"
---

# v3.0.0-WP-11b-realtek-wired-nic: Open Cube OS 3.0.0-WP-11b-realtek-wired-nic (build 634)

| | |
|---|---|
| **Version** | `v3.0.0-WP-11b-realtek-wired-nic` |
| **Date** | 2026-12-23 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-11b-realtek-wired-nic |
| **Assets** | 4 |

> 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### Open Cube OS 3.0.0-WP-11b-realtek-wired-nic

Build **634** (derived from `git rev-list --count HEAD + 21`, not hand-written).

### Realtek wired NICs

Two drivers cover the Realtek wired line. `drv_net_rtl8139.c` drives RTL8139/8100 in
non-Plus mode (the existing receive path is kept; INTx binding, link speed/duplex/flow
control, station address writes, multicast filter and the missed-frame counter were
added). `drv_net_rtl8169.c` is the C+ descriptor-ring driver for RTL8169/8110,
RTL8168B..FP / RTL8111, RTL8125A/B/BP/D, RTL8126A and RTL810x: chip identification
from `TxConfig`, per-generation initialisation, MSI-X / MSI / INTx bound through the
WP-09a bus layer, four receive queues + RSS (40-byte key, 128-entry redirection table,
read-back gate) on the chips that have them, station address, multicast, tally counters,
error recovery and S3 resume.

Every register constant carries an inline source tag. **A-grade** constants come from
Realtek datasheets (chapter + text line); **B-grade** ones come from the Linux v6.12 and
vendor reference drivers (file + line) because Realtek published no register manual for
RTL8168C and later, RTL8125 and RTL8126. Nothing GPL was copied: the reference sources
were read for behaviour only and stay outside the repository.

### What is verified and what is not

QEMU has exactly one Realtek model, `rtl8139`. Everything below under "tested" ran on
that model. **Every other Realtek family is source-reviewed only and is 真机待验
(pending real hardware)** - including MSI/MSI-X delivery and the four-queue + RSS path,
which no QEMU model can exercise. A wrong B-grade assumption shows up as a probe failure
or a read-back gate that falls back to one queue and says so in the status line.

### Three stock TCP-stack defects found and fixed

The 4-stream throughput shape failed intermittently on the RTL8139 model. Serial traces
and packet captures attributed all of it to the stock stack, none of it to the driver:

1. **The 10 ms timer poll raced a thread's send sequence.** The same bytes went out
   twice, `SND.NXT` ran ahead of what had been sent, and a lost SYN-ACK could not be
   recovered. A thread-context send sequence now owns its connection; the interrupt poll
   leaves owned connections alone and holds frames for them until the next round.
2. **A segment that filled the receive buffer to its last byte was dropped without an
   ACK.** Capture: the guest advertised `win=1356`, the peer sent exactly 1356 bytes, the
   guest never acknowledged, and from then on every full-size segment arrived ahead of a
   hole - one segment per peer RTO. The comparison now accepts an exact fit and the
   advertised window keeps 64 bytes back.
3. **`tcpstats` overflowed a 120-byte line buffer** once a connection was in the table;
   the kernel took a #GP. The buffer is 320 bytes with the bound stated.

### User-visible changes

- `ifconfig hw aa:bb:cc:dd:ee:ff` writes the station address of the active NIC through
  its driver (read back and verified; multicast and all-zero addresses are refused).
- `rtl8126` and `rtl8126_test` for the RTL8126A (5GbE) family.
- `<rtl family>_test mq on|off` switches the receive layout (four queues + RSS, or one
  queue) of every RTL8168/8125/8126/810x chip that is up - the way out on a machine where
  the not-yet-hardware-verified multi-queue path misbehaves.
- Two bus-layer fixes: an INTx-only entry (`bus_pci_irq_alloc_intx`) and the byte order of
  the Interrupt Line / Pin fields.
- `make all` regenerates the L0 translation table (76 new keys stayed untranslated in a
  clean build).

### Gates on the final tree

| Gate | Result |
|---|---|
| Four-component build (`make all`, OCBL, OCSE, OCIRE) | **0 errors 0 warnings** |
| L1 regression | **33/33 OK** on the default NIC and on `rtl8139` |
| Strict start matrix | **BIOS + UEFI GREEN** under `-cpu qemu64,enforce -machine vmport=off -boot strict=on` |
| Throughput on `rtl8139` | single stream 64 MiB and 4 streams x 16 MiB, **100% byte verification** each |
| HTTPS E2E | **8/8 PASS** |
| SSH E2E | **5/5 PASS** with SSH keys provisioned; on a factory-fresh config volume the first-boot key generation exceeds the gate's listen budget under TCG (KI-WP11B-14) |
| `dhtest` | ran to completion once in about 5 min (5/5) |
| 60-boot fork stress | **59/60**; boot 36 stopped in a fork-time kernel fault that predates this package (KI-WP11B-11) |
| ARP / DHCP / DNS / ICMP / HTTP | pass on `rtl8139` |
| Release build (`tools/build_release.sh --deep`) | clean build, **reproducible ELF**, BIOS + UEFI boot gates, 31/31 regression checks (the pre-3.0.0 watchdog-logging gate stays at 7/14, KI-WP10D-05) |

### Known issues carried, not fixed here

- **KI-WP11B-11** (KI-WP11A-20 class): about 1 in 60 boots - more under host load -
  takes a #GP/#PF in `copy_user_address_space()` while forking and the kernel halts.
  MM-owned code; needs a page-table lifetime review.
- **KI-WP11B-15**: `ifconfig` / `netstat` packet counters stay 0 on every registered
  NIC driver (the counters are only maintained on the legacy virtio/e1000 paths).
- **KI-WP11B-12**: network timeouts count ticks at 1024 Hz but compute with
  `OC_TIMER_HZ = 100`, so every tick-based budget is about ten times shorter than its
  comment says.
- **KI-WP11B-13**: cold-ARP connects, loss recovery at one segment per peer RTO on a
  real link, VLAN filtering, TX checksum offload and TSO/LRO are not implemented (no
  stack interface for them).

### Assets

- `opencube-3.0.0-WP-11b-realtek-wired-nic.iso` - bootable ISO (BIOS + UEFI)
- `ocse-3.0.0-WP-11b-realtek-wired-nic.iso` - install-environment ISO
- `opencube-3.0.0-WP-11b-realtek-wired-nic-update.tar.gz` - OTA update package
- `opencube-3.0.0-WP-11b-realtek-wired-nic-src.zip` - deterministic source zip

SHA256 digests of the four assets are in the asset digests of this release and on the
download page.

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `ocse-3.0.0-WP-11b-realtek-wired-nic.iso` — 5,236,736 B
- `opencube-3.0.0-WP-11b-realtek-wired-nic-src.zip` — 17,500,555 B
- `opencube-3.0.0-WP-11b-realtek-wired-nic-update.tar.gz` — 1,200,767 B
- `opencube-3.0.0-WP-11b-realtek-wired-nic.iso` — 10,274,816 B

---

[← 返回历史大区索引](./index)
