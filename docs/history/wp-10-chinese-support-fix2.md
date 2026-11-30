---
title: "WP-10-chinese_support-fix2 — WP-10-chinese_support-fix2"
---

# WP-10-chinese_support-fix2: WP-10-chinese_support-fix2

| | |
|---|---|
| **Version** | `WP-10-chinese_support-fix2` |
| **Date** | 2026-10-17 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-chinese_support-fix2 |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-10-chinese_support-fix2 — user-reported fix batch (3 findings, root-caused, fixed, regression-tested, re-verified on a clean tag-time rebuild)

### What was fixed

### 1. TUI functionality (EN + CN)
- Three TUI session-leak paths closed (tui main app / tui-cn launcher / chinesetest): the console state is restored and the `oc>` prompt stays alive after exit
- The serial CSI decoder delivers a lone ESC instead of eating it (serial users press Esc once, not twice)
- The hardware page really scrolls; sound-page volume +/- really scales playback (software attenuation when no hardware mixer claims the card)
- clock_24h / tz_offset preferences are consumed; menus take real mouse events; the EXITED status maps honestly
- CN parity: the Chinese update page runs the real OTA flow, the time page has a preferences form, the monitor auto-samples, the processes page gained priority + scrolling + live kill refresh, the overview gained memory/block devices, windows adapt to resize

### 2. Chinese rendering
- Every CJK glyph renders fully: the WIDE_CONT cell was repainted with the background color, clipping the right half of every hanzi (pixel-verified against the font bitmaps)
- Missing-box width consistency, console last-column wrap, font-test cursor, UTF-8 editor line ops fixed in the same pass
- CN launcher status bar/forms localized (the shell layer stays English by design)

### 3. Suspend (S3)
- The resume trampoline is real 16-bit big-real-mode code now (SeaBIOS farcall16big enters it; the old 32-bit code took a #UD storm on the first instruction)
- Full resume chain re-arms: core_timer_resume keeps the 10 ms network poll (the network was dead after wake), PCI command registers restored, legacy e1000 replay wired, UART RX re-initialized
- suspend_test probes read-only (it would sleep a real S3 machine forever)
- Same-class fixes: fsck goes through the blk registry (mkfs'd sda/vda are fsck-able), ping/dhcp return honest exit codes, the shell supports `$?`

### Verification

- Build: 0 errors 0 warnings (-Werror), clean rebuild AFTER the tag (version string baked from git describe)
- Release smoke: 6/6 (banner + `uname -a` = WP-10-chinese_support-fix2, echo, help, chinesetest 101/101, prompt alive)
- TUI E2E: 37/37 BIOS + 37/37 UEFI; render-pixel E2E: ALL PASS
- Suspend E2E: ALL PASS on two QEMU generations (10.0.13 and 8.1.5)
- System E2E: ALL PASS; regression 28/28 (baseline 222 commands)

### Assets (3-way identical: GitHub Release + site /downloads/ + local build)

- `opencube-WP-10-chinese_support-fix2.iso` — sha256 `156b8eabfaab86a4578c3656a6b4eb968cf40bc7df03b1c45582dc6caeb9e301` (12,144,640 B)
- `opencube-WP-10-chinese_support-fix2-src.zip` — sha256 `c6e8e7c5cb85879f2b9f246b7fe26f61e2502cfb69654710c7e05f7b4cb7e409` (3,534,122 B, standard exclusion list per docs/RELEASE_PACKAGING.md)
- OTA package + update.json refreshed: build 198 (monotonic per RELEASE_PACKAGING.md §4.1)

127,616 lines of source. 22 work packages. 222 commands, 138 L1 interfaces (numbering stays closed), 53 syscalls.

Apache 2.0.

## 扩展接口

该 Release 的原始正文中提到了以下接口相关内容：

- 127,616 lines of source. 22 work packages. 222 commands, 138 L1 interfaces (numbering stays closed), 53 syscalls.

## Assets

- `opencube-WP-10-chinese_support-fix2-src.zip` — 3,534,122 B
- `opencube-WP-10-chinese_support-fix2-update.tar.gz` — 975,118 B
- `opencube-WP-10-chinese_support-fix2.iso` — 12,144,640 B

---

[← 返回历史大区索引](./index)
