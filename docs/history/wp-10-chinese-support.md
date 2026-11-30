---
title: "WP-10-chinese_support — WP-10-chinese_support"
---

# WP-10-chinese_support: WP-10-chinese_support

| | |
|---|---|
| **Version** | `WP-10-chinese_support` |
| **Date** | 2026-10-16 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-chinese_support |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Chinese support enters L0 (the 21st work package, WP-10 finale).

- Embedded GB2312 16x16 bitmap font: 6763 hanzi (zones 16-87, 216,416 B compact) + 682 symbols (zones 1-9, 21,824 B), exact Unifont rectangle rasterization, zone/Unicode index tables both directions.
- GB2312 + UTF-8 codec: strict RFC 3629 decode (overlong/surrogate/&gt;U+10FFFF/truncated rejected), encode, bulk conversion through the Unicode pivot, heuristic detection.
- Pluggable font registry + mixed-width renderer: the console cell stays 8x16 (a CJK glyph spans two cells) so cols/rows/scroll/ASCII output are unchanged; the stock putc path is untouched.
- UTF-8 aware line editing (character boundaries + display-width redraw), serial bridge 8-bit pass-through (+0x100 bias), UTF-8 aware cat.
- TUI Chinese layer + three Chinese applications (hardware config / wireless / system info on live driver data) + pinyin IME (3755 level-1 chars, 396 syllables).
- 9 new commands (chinese chinesetest font font-test encoding encoding-test ime ime-test tui-cn), 213 -&gt; 222, additions only; L1 numbering stays closed at 1-138 (34 driver-API interfaces).

Gates: 0 errors 0 warnings; chinesetest 91/91; Chinese E2E 14/14 BIOS + 14/14 UEFI; TUI E2E 32/32 BIOS + 32/32 UEFI; regression 28/28 (baseline 222); dhtest 5/5; SSH E2E 5/5; HTTPS E2E 7/7; host 17/0/2; pixel-verified CJK rendering.

ISO sha256 4bddd0bd30b38a87469f8385f26944c2e06d091208bbc3a065ea9be16f783501
SRC sha256 7d01c38ab7f0fb74f9e7bcc5566051aaa7dce3849b63c39eac3830bc150ed42e

Apache 2.0 - Copyright 2026 cubestudio-dev &lt;cubestudio@qq.com&gt;

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-chinese_support-src.zip` — 3,508,138 B
- `opencube-WP-10-chinese_support.iso` — 12,122,112 B

---

[← 返回历史大区索引](./index)
