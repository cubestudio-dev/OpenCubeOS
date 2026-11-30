---
title: "WP-10-chinese_support-fix1 — WP-10-chinese_support-fix1"
---

# WP-10-chinese_support-fix1: WP-10-chinese_support-fix1

| | |
|---|---|
| **Version** | `WP-10-chinese_support-fix1` |
| **Date** | 2026-10-16 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-chinese_support-fix1 |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

User-reported fix batch on the WP-10-chinese_support release (8 findings, each root-caused, fixed, and regression-tested; no new commands - the count stays 222).

### 1(c) TUI session lifecycle (the serious one)

The 16-slot window pool never released slots (tui_window_free only marked id=-1), so after ~8 page visits every tui_window_new returned NULL, applications dropped back to the shell and the TUI could not be started again. The released chinese_support ISO measures 8/12 enter/exit rounds rendering, then the session dies. Slots are reused now, and tui_init/tui_shutdown reset the pool (tui_windows_reset), the text-layer caches (tui_text_reset) and the CSI decoder + mouse state (tui_input_reset); tui-cn gained the symmetric tui_shutdown() the five English commands already had.

Two more session bugs fixed in the same pass: tui_getch_timeout tested c != 0 but the keyboard queue returns -1 when empty - the -1 was fed into the CSI decoder and pages exited on the first poll; and the physical Esc key mapped to raw 0x1B, which the CSI decoder swallowed as a sequence opener (it now maps through OC_KEY_ESC_KEY). The serial CSI decoder follows ANSI properly: a control sequence is ESC [ params final - until the '[' arrives, every byte is a plain keypress, so "ESC ESC q" (leave a page, then quit) can no longer swallow the q.

### 1(a) Reachable Chinese input

- The Chinese WiFi SSID field uses a direct ASCII editor (the pinyin editor turned every lowercase letter into a composition buffer - even "home" was impossible to type).
- New full-screen pinyin composition pad as the tui-cn launcher's 4th entry: type letters, digits 1-9 pick, Space = first candidate, Enter commits to the pad, Esc leaves.
- `ime -i` opens a real interactive console composition line (the old `ime` command printed usage for an interactive flow that did not exist).
- The Chinese bluetooth page gained S/P/U/V (real HCI inquiry / connect / disconnect / remote name); the Chinese hardware page gained S/L (config save/load).

### 1(b) English TUI gaps

- The WiFi connect flow asks for the SSID on a bottom-line editor (Enter = first scan result, Esc = cancel) instead of silently connecting to scan result 0.
- The system-info update page runs the real check -&gt; download -&gt; SHA256-verify -&gt; install -&gt; set-boot flow through the same OTA APIs as the update command.
- ota_update.h: the OC_RELEASE_VERSION fallback for source-zip builds (no .git) no longer reports the eight-work-package-old "WP-10u".

### 2(a) Update chain

The chinese_support release never generated an OTA package, so update.json still pointed at camera_misc (build 193) and chinese_support ISOs (build 187) were offered an OLDER build as an update. This release ships the OTA package (opencube-WP-10-chinese_support-fix1-update.tar.gz) and refreshes update.json / update-v2.json. The baked build counter is made monotonic again per RELEASE_PACKAGING.md section 4.1: this ISO is built with `make OC_KERNEL_BUILD=194` (max(rev-list count 190, previous published 193 + 1)), and the manifest publishes build=194 - so chinese_support (187), camera_misc (193) and this release (194) all resolve correctly against the live manifest.

### 2(b) Website

The about-page timeline gains the missing batches (WP-10-AUDIT_P2-fix2/fix2b through WP-10-chinese_support, zh + en); the badge/brand/download strings move to WP-10-chinese_support-fix1; downloads/ + update manifests refresh with this release.

### Gates

| Gate | Result |
|---|---|
| Build 0 errors 0 warnings | OK (-Werror) |
| fix1 integration checks (live QEMU, fix1_verify.py) | 7/7 (released ISO before the fix: 1c-B FAIL 8/12 + session death) |
| chinesetest (incl. fix1 blocks [13]/[14]) | 91/91 |
| Chinese E2E | 17/17 BIOS + 17/17 UEFI |
| TUI E2E (incl. 4 fix1 tui-test checks + re-enter regression) | BIOS 18/18+20/20, UEFI 18/18+20/20 |
| Regression | 28/28 (baseline 222) |

### Assets

- `opencube-WP-10-chinese_support-fix1.iso` - 12,132,352 B, SHA256 0f21870673085619c3ee9f732dd48c26b00d12596a83ff95358dc76d7843a6a4 (BIOS + UEFI dual boot)
- `opencube-WP-10-chinese_support-fix1-src.zip` - 3,534,568 B, SHA256 3e22771141a7374bd6685a4f97020fe30a7aa35c455c1f69916fbae64b157ced
- `opencube-WP-10-chinese_support-fix1-update.tar.gz` - 969,351 B, SHA256 fbb04ffd78fef74c320ff46e81e016d248622c661ae43fe1fce83f5af5112e0f (in-system OTA payload; the same bytes are published on gh-pages downloads/ and referenced by update.json)

All three are also published on the project site /downloads/ (3-way identical rule, hash-gated at website build time).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-chinese_support-fix1-src.zip` — 3,534,568 B
- `opencube-WP-10-chinese_support-fix1-update.tar.gz` — 969,351 B
- `opencube-WP-10-chinese_support-fix1.iso` — 12,132,352 B

---

[← 返回历史大区索引](./index)
