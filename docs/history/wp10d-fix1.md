---
title: "wp10d-fix1 — WP-10d-fix1"
---

# wp10d-fix1: WP-10d-fix1

| | |
|---|---|
| **Version** | `wp10d-fix1` |
| **Date** | 2026-10-04 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp10d-fix1 |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-10d-fix1: checkupdate v2 changelog field-name fix.

- kernel: the v2 long-changelog parser accepts BOTH field names (canonical "changes" and WP-10d's "changes_full"), "changes" wins; oversized values report -8 instead of being silently dropped; checkupdate_test extended to 12 items, all PASS
- website: update-v2.json renamed back to "changes" so every existing kernel generation upgrades to the long changelog again; manifests -&gt; WP-10d-fix1
- docs/CONFIG.md 6.1 dual-manifest field-name note
- Verified: 0 errors 0 warnings (-Wall -Wextra -Werror); config_test 10/10; checkupdate_test 12/12; tcpcc_test ALL PASS; end-to-end Plan D over local HTTP with both field names; BIOS + UEFI (OVMF) boot matrix

Assets: opencube-wp10d-fix1.iso (BIOS+UEFI bootable), opencube-wp10d-fix1-src.zip (full source), opencube-wp10d-fix1-update.tar.gz (in-system OTA package, version WP-10d-fix1)

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp10d-fix1-src.zip` — 2,169,571 B
- `opencube-wp10d-fix1-update.tar.gz` — 515,515 B
- `opencube-wp10d-fix1.iso` — 11,282,432 B

---

[← 返回历史大区索引](./index)
