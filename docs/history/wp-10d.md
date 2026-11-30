---
title: "WP-10d — WP-10d — USB host stack (UHCI/OHCI/EHCI/XHCI)"
---

# WP-10d: WP-10d — USB host stack (UHCI/OHCI/EHCI/XHCI)

| | |
|---|---|
| **Version** | `WP-10d` |
| **Date** | 2026-10-03 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10d |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### WP-10d — USB host stack

Four host controller backends on one core: UHCI, OHCI, EHCI, XHCI.
Four transfer types (control / bulk / interrupt / isochronous),
external hubs, hot-plug, and a class-driver registry:
HID keyboard + mouse, MSC storage, CDC-ACM/FTDI serial, UAC audio.

### Live-verified in QEMU (UHCI)
core 5/5, storage 4/4 (BOT+SCSI rw), UAC audio, hub/hotplug,
serial loopback.

### Live-verified in QEMU (EHCI)
core 5/5, storage 5/5 (capacity/MBR/rw round-trip), keyboard + mouse
enumeration and HID events, FAT32 mount + file round-trip,
BIOS and UEFI (OVMF) boot with EHCI enumeration.

### Live-verified in QEMU (XHCI)
core 5/5, keyboard + mouse enumeration and HID attach
(qemu-xhci USB2 ports).

### Honest status
- OHCI: host registration and port reset verified via traces; ED/TDs
  executed; device-level bring-up not passed yet (investigating a
  device-side STALL).
- XHCI + SuperSpeed storage: qemu-xhci's storage model is SS; the BOT
  CSW handback still stalls - open gap, UHCI/EHCI MSC fully verified.

### Key fixes this round
EHCI: qTD bufptr[0] in-page offset (spec 4.10.2); SETUP DATA0; async
head QH H bit (4.9.1.1); link type tag bits 2:1 (QH=0x2); PORTSC PP/PED
preservation; explicit PRESET=0 reset completion; IAAD doorbell + IAA
clearing; overlay current_qtd clearing; clear-halt overlay reset.
XHCI: doorbell slot indexing; PORTSC 0x10 stride; slot context DW0/DW1
layout; endpoint context DW1/DW2/DW3 layout; SS bMaxPacketSize0=9 -&gt;
512; EP type direction codes; SS bulk MPS 1024.
OHCI: ED headP address pollution fix.

### Assets
- `opencube-wp10d.iso` — 11,282,432 bytes — sha256 `5552faeb88d868f64042e97379ec2a4ee28a1f5a5bb88902eb9766e61b2e76a6`
- `opencube-wp10d-src.zip` — 2,156,706 bytes — sha256 `42e7fec9252adeb96e5fe9102731dce08e226274b761b7352e4fc589d6f0534a`

License: Apache 2.0 (c) cubestudio-dev &lt;cubestudio@qq.com&gt;

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp10d-src.zip` — 2,156,706 B
- `opencube-wp10d.iso` — 11,282,432 B

---

[← 返回历史大区索引](./index)
