---
title: "WP-09-fix2 — WP-09 fix batch 2 (P1 quoting/truncate/FAT32)"
---

# WP-09-fix2: WP-09 fix batch 2 (P1 quoting/truncate/FAT32)

| | |
|---|---|
| **Version** | `WP-09-fix2` |
| **Date** | 2026-09-30 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-fix2 |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

P1 fixes from the independent WP-09 re-review.

- BUG-005: quoted shell arguments silently vanished (echo quoted-a-b printed only c); quoting now works as README promises
- BUG-006: write command and wget(HTTP) did not truncate existing files (XY23456789ABCDEF residue); both now O_TRUNC
- BUG-009: FAT32 rm left orphan LFN slots (later mkdir showed d1file1) and stale VFS cache let cat return deleted data; both fixed
- BUG-010: FAT32 lacked dir_ops-create (mkdir-then-patch left directory entries on failed mv); added real create + fixed fat32_lookup LFN accumulation bug that broke every second long-name create
- BUG-011: docs updated (KNOWN_ISSUES 1.1, STATUS memtest row)

All verified in QEMU including full WP-09 regression suite.

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp09-fix2-src.zip` — 7,196,338 B
- `opencube-wp09-fix2.iso` — 10,762,240 B

---

[← 返回历史大区索引](./index)
