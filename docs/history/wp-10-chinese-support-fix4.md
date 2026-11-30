---
title: "WP-10-chinese_support-fix4 — WP-10-chinese_support-fix4"
---

# WP-10-chinese_support-fix4: WP-10-chinese_support-fix4

| | |
|---|---|
| **Version** | `WP-10-chinese_support-fix4` |
| **Date** | 2026-10-18 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-chinese_support-fix4 |
| **Assets** | 4 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Fourth fix batch over the Chinese support work package.

- Line editor: prompt owned by the editor session (arrow/history redraws no longer overwrite oc&gt;), erase-width fix for stale tails after history navigation; CJK line editing verified end to end.
- Rendering: echo/ls emit UTF-8 user content through the cn path; systematic pixel verification (30720 px, 0 mismatches) - the fix3-era bottom-clip report is a crop artifact.
- TUI: tui-time (clock/sources/RTC write/timezone), tui-sys (8 settings pages, same lib_config keys as the shell), tui-drv (12 hardware pages incl. Display), tui-ext (L1 extension lab).
- TUI L1 extension registry: menu/page/widget/command/theme/hotkey/event sets, selftest ALL PASS.
- Dvorak layout (kbd.layout), quiet log level (log.level), shell command table capacity fix (224 -&gt; 232).
- Commands 221 -&gt; 225; nothing removed; help three modes unchanged.

Gates: 0 errors 0 warnings; regression 28/28; chinese E2E 21/21 BIOS + 21/21 UEFI; TUI E2E 37/37 BIOS + 37/37 UEFI; chinesetest 101/101; dhtest 5/5; SSH 5/5; HTTPS 7/7; host 17/0/2.

Assets: ISO (BIOS+UEFI), source zip, OTA update package, sha256.

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-chinese_support-fix4-sha256.txt` — 106 B
- `opencube-WP-10-chinese_support-fix4-src.zip` — 3,579,928 B
- `opencube-WP-10-chinese_support-fix4-update.tar.gz` — 994,830 B
- `opencube-WP-10-chinese_support-fix4.iso` — 12,185,600 B

---

[← 返回历史大区索引](./index)
