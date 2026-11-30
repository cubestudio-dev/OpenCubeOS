---
title: "WP-09-fix1 — WP-09 fix batch 1 (P0 crash/lock/data-loss)"
---

# WP-09-fix1: WP-09 fix batch 1 (P0 crash/lock/data-loss)

| | |
|---|---|
| **Version** | `WP-09-fix1` |
| **Date** | 2026-09-30 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-fix1 |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Fixes from the independent WP-09 re-review (33 findings).

**P0 fixed:**
- BUG-001: kfree early-return paths leaked heap_lock (memtest permanently locked the shell)
- BUG-002: TCP rx-buffer-full silently dropped payload but ACKed it (fake ACK) - wget lost 98.6% of bulk transfer
- BUG-003: vmtest/cr3test polluted the kernel page tables (shared PDPT) -&gt; pftest afterwards triple-faulted
- BUG-004: kill of user processes raced the scheduler (ready-queue resurrection -&gt; #DF after ~15 cycles)

**P1 fixed in the same batch:**
- BUG-007: kill never reaped the g_procs slot nor the user address space (~884KB/kill)
- BUG-008: no scheduler aging - two equal-priority CPU-bound tasks starved the interactive shell forever

All verified in QEMU (memtest alive, vmtest-&gt;pftest PASS, 13x kill cycles clean, run loop x2 responsive, WP-09 regression suite PASS).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp09-fix1-src.zip` — 7,194,654 B
- `opencube-wp09-fix1.iso` — 10,762,240 B

---

[← 返回历史大区索引](./index)
