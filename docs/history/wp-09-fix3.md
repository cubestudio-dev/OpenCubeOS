---
title: "WP-09-fix3 — WP-09 fix batch 3 (P2/P3 quality + TCP flow control)"
---

# WP-09-fix3: WP-09 fix batch 3 (P2/P3 quality + TCP flow control)

| | |
|---|---|
| **Version** | `WP-09-fix3` |
| **Date** | 2026-09-30 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-fix3 |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

P2/P3 fixes from the independent WP-09 re-review.

- BUG-013: sshd exec limit 256 -&gt; 1024 bytes
- BUG-014: new SYS_MEMINFO syscall; ush free shows real PMM stats (was hardcoded 128 MiB on 512 MiB VM)
- BUG-015: keyboard ring 128 -&gt; 1024 (long pasted lines no longer lose ENTER and hang the shell)
- BUG-016: mkfs.fat32 FAT size computed from disk (fsck: sectors_per_fat=504, free=64492/64496 — was 25% coverage)
- BUG-017: umount closes only fds of the unmounted subtree (was: all fds of the same fs type)
- BUG-018: '&lt;' redirect bounded copy (stack overflow fixed)
- BUG-020: run ush & is real background now (was dead code)
- BUG-021: fsck echoes real device + explains FAT32-only scope
- BUG-022: wget TLS buffer 4 KiB -&gt; 16 KiB
- BUG-023: atomic console output (no character-interleaved logs)
- BUG-024: ush rmdir builtin added
- BUG-025: capture overflow warning (was silent)
- BUG-026/032/034: design decisions documented in KNOWN_ISSUES 4.x
- BUG-019: non-deterministic mount issue recorded OPEN (no blind patch)
- TCP flow control hardening: 8 KiB rx buffer, real receive-window advertisement, window-update ACKs, net_poll reentrancy guard
- New tool: build_c_userprog.py regenerates C user ELFs into userprogs_data.h

Full WP-09 regression suite PASS in QEMU.

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp09-fix3-src.zip` — 7,201,635 B
- `opencube-wp09-fix3.iso` — 10,762,240 B

---

[← 返回历史大区索引](./index)
