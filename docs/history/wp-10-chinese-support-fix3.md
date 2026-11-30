---
title: "WP-10-chinese_support-fix3 — WP-10-chinese_support-fix3"
---

# WP-10-chinese_support-fix3: WP-10-chinese_support-fix3

| | |
|---|---|
| **Version** | `WP-10-chinese_support-fix3` |
| **Date** | 2026-10-18 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-chinese_support-fix3 |
| **Assets** | 4 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Screenshot-driven fix batch on the chinese_support release. Every Chinese TUI page was reviewed as a QEMU screendump image; three real defects found and fixed:

1. **zh system messages rendered as hollow boxes** on the framebuffer (shell_lang / main.c banner / shell.c help + unknown-command printed through the 8x16 ASCII font while the header claimed the console_cn path). All shell_msg() output sites now render 16x16 hanzi on screen and mirror UTF-8 on serial; help -w gained a localized tail (English column byte-identical).
2. **TUI PCI page printed "2x:2x,0 4x:4x class 2x2x"** (EN tui-hw + CN tui-cn twins): the page-local formatters lacked zero-padded %02x/%04x width support (a WP-10-tui era defect the walkthrough surfaced). Real ids now: 00:00.0 8086:1237 ... 00:03.0 8086:100e.
3. **The cross-reboot persistence claim was false**: lib_config mounted /etc from the hard-coded "ata0" alias while the ATA DMA driver registers drives as hda..hdd - the mount silently fell back to ramfs and "persisted" lied. lib_config now tries the alias then every registered block device; `lang zh` reports honestly per backend. Verified end to end on a real disk (snapshot off): write zh -&gt; reboot -&gt; Chinese banner + "Shell 输出语言：zh" + host-side mtype reads shell.lang=zh from etc.img.

User decision honored: suspend/suspend_test entry points hidden (TUI power page 4 -&gt; 3 actions, command count 222 -&gt; 220) and the new `lang` command brings the count to 221. shell.lang=en|zh is a validated config key; `tui` opens the Chinese launcher when shell.lang=zh.

**Gates**: 0 errors 0 warnings; chinese E2E 21/21 BIOS + 21/21 UEFI (config disk attached); TUI E2E 37/37 BIOS + 37/37 UEFI; chinesetest 101/101; full regression 28/28 (baseline 221); screenshot walkthrough of every Chinese TUI page + the update page (check-update feedback stays visible).

**SHA256**
- OpenCubeOS-WP-10-chinese_support-fix3.iso: `4220aee197338bf95e9e7d610013c1f20dade453f418c56505995877da4a7f29`
- OpenCubeOS-src-WP-10-chinese_support-fix3.zip: `0ae92515c2da6c12ac84d5f43c1e90f0726885fd669d8bb7d8a2ae81728ec50a`

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-chinese_support-fix3-update.tar.gz` — 977,199 B
- `OpenCubeOS-src-WP-10-chinese_support-fix3-20261018-043249.zip` — 3,568,117 B
- `OpenCubeOS-WP-10-chinese_support-fix3.iso` — 12,146,688 B
- `OpenCubeOS-WP-10-chinese_support-fix3.iso.sha256` — 108 B

---

[← 返回历史大区索引](./index)
