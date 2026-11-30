---
title: "WP-10-tui-native — WP-10-tui-native"
---

# WP-10-tui-native: WP-10-tui-native

| | |
|---|---|
| **Version** | `WP-10-tui-native` |
| **Date** | 2026-10-21 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-tui-native |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Native TUI applications completion + full zh-CN localization (groups A-C).

**Groups**
- A: native TUI editor + file-manager completion + confirm dialog
- B: digit quick-open + focus/lifetime alignment
- C: zh completion sweep (terminal banners, desktop init errors, ext lab strings) + files delete-cancel fix (cancel no longer exits the whole app)

**Gates**
- Build: 0 errors / 0 warnings (gcc -Wall -Wextra)
- Regression: 28/28 PASS
- tui-test: 93/93 PASS
- E2E BIOS: 31/36 (5 flaps = QEMU 16550 RX byte loss under serial-TUI TX flood; all 5 isolated re-runs PASS, kernel function intact — see KNOWN_ISSUES)
- E2E UEFI: 31/36 (same 5 flaps)

**Assets**
- `OpenCubeOS-WP-10-tui-native.iso` — 12,271,616 B, sha256 `f1c1ba1296223864897ef9ceef835a446a4404abfadf74af2d13379e1ae8e3e1`
- `OpenCubeOS-WP-10-tui-native-src.zip` — 3,703,927 B, sha256 `90aa576e3bb7d9745426dad1bf6e3c8e2a74fd3fdce6f778a2c3e069f66933f6`

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `OpenCubeOS-WP-10-tui-native-src.zip` — 3,703,927 B
- `OpenCubeOS-WP-10-tui-native.iso` — 12,271,616 B

---

[← 返回历史大区索引](./index)
