---
title: "WP-13-build_system — WP-13-build_system"
---

# WP-13-build_system: WP-13-build_system

| | |
|---|---|
| **Version** | `WP-13-build_system` |
| **Date** | 2026-10-22 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-13-build_system |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Engineering build system: one-command builds (Linux build.sh / Windows build.ps1 / make all), reproducible builds (byte-identical ELF across clean builds, deterministic SRC zip), ARM64 + RISC-V cross-compilation with live-verified bring-up shells, content-addressed compile cache (3.2x), multi-configuration builds (.config / menuconfig / CONFIG_TUI=n boots 216 commands), CI pipeline, BUILD.md guide. Gates on this ISO: 0 errors 0 warnings, WP-12 E2E 14/14, regression 28/28, dhtest + cryptotest, SSH E2E 5/5, HTTPS E2E 7/7, BIOS + UEFI (233 commands).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-13-build_system-src.zip` — 3,818,679 B
- `opencube-WP-13-build_system-update.tar.gz` — 1,063,589 B
- `opencube-WP-13-build_system.iso` — 12,326,912 B

---

[← 返回历史大区索引](./index)
