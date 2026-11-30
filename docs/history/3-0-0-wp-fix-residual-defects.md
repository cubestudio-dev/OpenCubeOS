---
title: "v3.0.0-WP-fix-residual-defects — 3.0.0-WP-fix-residual-defects"
---

# v3.0.0-WP-fix-residual-defects: 3.0.0-WP-fix-residual-defects

| | |
|---|---|
| **Version** | `v3.0.0-WP-fix-residual-defects` |
| **Date** | 2026-11-18 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-fix-residual-defects |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### What this release fixes

Three residual defects, each root-caused with live proof on QEMU (evidence/fix-residual-defects/ in the repo):

### 1. awk deadlock (root cause: /pat/-vs-path argument misparse)

`awk '{print}' /etc/motd` hung the whole shell: the `/pat/` filter test accepted ANY '/'-leading word, so the file path became the filter pattern, no file was opened and awk read STDIN while ush blocked in `wait4`. Proven live: feeding the hung session a line containing `etc/motd` made awk print it. Fix: only a bare `/` or a `/.../ ` word is a filter; every other '/'-leading argument is a file. All input forms verified (single quotes, double quotes, pipe, field select, NR, legacy /pat/ + file, stdin filter + Ctrl-D).

### 2. tui-hw / tui-drv page-name handling

The page-name match was case-sensitive, so the natural `tui-hw pci` (lowercase) returned `service call failed (rc=-1)` - no page, no exit key, no hint. Fix: case-insensitive match (pci/PCI/Pci all open the page) and actionable feedback for unknown names (the twelve canonical page names are listed). The four pages (tui-ext/hw/net/sys) were re-verified on both the shipping and the rebuilt ISO across BIOS/UEFI, en/zh, serial and PS/2 keyboards: all render and exit cleanly, no residue.

### 3. ci-gates documentation page

The VitePress build swallowed `make all CC=$&#123;&#123; steps.cc.outputs.cc &#125;&#125;` (Vue interpolation inside inline code, SSR error `reading 'cc'`). Fix: `v-pre` code spans. The published page now shows the expression verbatim in both locales, zero SSR errors.

### Release data

- Version: 3.0.0-WP-fix-residual-defects
- Kernel build stamp: 471 (above the shipping 458, so the numeric remote&gt;local OTA rule offers the update)
- CI: build workflow run #154 green (zero-warning gate)
- Site: ocos.cubestudio.cn updated (OTA manifest build 471)

### Asset SHA-256 (three-way verified: dist = Release = live downloads)

| Asset | SHA-256 |
|---|---|
| opencube-3.0.0-WP-fix-residual-defects.iso | a738e75927f3c10ddf7dfd2f5e67033322fa5c505c7842a73051ad8c80f13d7b |
| opencube-3.0.0-WP-fix-residual-defects-src.zip | 8f3d41efb79229ed06b171383f05181f1363929b91be6128542dc71ca19fccc4 |
| opencube-3.0.0-WP-fix-residual-defects-update.tar.gz | 5929e426ee6b338e748d9c5c2fad8673d641fdb41bd06a91be2ad5dd29561bef |

### Regression

31/31 regression, SSH E2E 5/5, HTTPS E2E 8/8, dhtest full pass, BIOS + UEFI boot gates - all on the release build (evidence/fix-residual-defects/).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-3.0.0-WP-fix-residual-defects-src.zip` — 7,164,501 B
- `opencube-3.0.0-WP-fix-residual-defects-update.tar.gz` — 1,454,062 B
- `opencube-3.0.0-WP-fix-residual-defects.iso` — 4,294,656 B

---

[← 返回历史大区索引](./index)
