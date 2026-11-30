---
title: "WP-10-tui-unified — WP-10-tui-unified"
---

# WP-10-tui-unified: WP-10-tui-unified

| | |
|---|---|
| **Version** | `WP-10-tui-unified` |
| **Date** | 2026-10-18 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-tui-unified |
| **Assets** | 4 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Unified TUI character desktop (parts 1-4).

- Single entry: tui (tui-cn removed, 225 -&gt; 224 commands)
- Dynamic 6-level menu registry + five desktop applications (Files / Processes / Editor / Terminal / System Info) over the real VFS, g_procs, nano and ring-3 ush
- Command Bridge, Chinese Input pad, Control Panel, Extensions lab; en/zh labels with runtime F2 switch; digit 1-9 quick-open
- Ring-3 I/O containment: TSS IOPB offset field fixed (0x64 -&gt; 0x66, SDM table 8-2); run priv_test proves out 0x70 from ring 3 raises #GP(0), process killed, kernel continues (BIOS + UEFI)
- Gates: build 0E0W (-Werror), tui-test 90/90 x2, regression 28/28, chinese E2E 21/21 x2, TUI E2E 37/37 x2

Assets: ISO (BIOS+UEFI) + sha256 + full source zip + OTA update package (build 228).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-tui-unified-update.tar.gz` — 1,017,159 B
- `OpenCubeOS-src-WP-10-tui-unified-20261018-173140.zip` — 3,661,512 B
- `OpenCubeOS-WP-10-tui-unified-20261018-173140.iso` — 12,232,704 B
- `OpenCubeOS-WP-10-tui-unified-20261018-173140.iso.sha256` — 115 B

---

[← 返回历史大区索引](./index)
