---
title: "WP-09-fix4 — WP-09-fix4"
---

# WP-09-fix4: WP-09-fix4

| | |
|---|---|
| **Version** | `WP-09-fix4` |
| **Date** | 2026-10-01 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-fix4 |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-09 FIX batch 4: BUG-002 app-layer root cause (wget 100 KB NOW FULLY WORKING) + docs-sync

### Code fixes (43d9b0c + 32f4fb6)
- **BUG-002 FOLLOW-UP — wget 100 KB fixed end-to-end (102400/102400 bytes)**. Two root causes:
  1. `cmd_wget` HTTP response buffer (4096 B) lived on a kernel-thread stack that is exactly one 4096-byte page — silent stack overflow corrupted the stream before the header search saw it. Now heap-allocated.
  2. Phase 1 header parser: buffer-full check fired even when `\r\n\r\n` had just been found (first `net_recv` returns a full 4095 B with the 8 KiB rx_buf), aborting right after a successful match at `header_end=200`. Order fixed.
- **BUG-029**: SEEK_END semantics unified (ramfs/fat32 applied size-offset twice → seek(fd,0,SEEK_END) returned 0).
- Pipe error message: reports the ACTUAL missing command (`echo hi | wc` no longer says "unknown command: echo").
- Boot banner prints the LIVE command count (78) — README/STATUS synced; old hardcoded 68 contradicted help.

### Verified in QEMU (this build)
- wget http://10.0.2.2:8008/test100k.bin → **Saved 102400 bytes** (reproduced twice)
- Regression 18/18, dhtest 5/5, cryptotest 3/3, memtest/vmtest/cr3test/pftest PASS
- SSH both directions (kernel sshd ↔ paramiko, kernel ssh → paramiko server, exec round-trip)
- HTTPS E2E (TLS 1.2 DHE-RSA-AES128-SHA256, correct payload)
- Privacy scan of SRC zip: no tokens/keys/internal hosts/worklogs/local deploy scripts
- SPDX coverage 127/127 source files

### Assets
- `opencube-wp09-fix4.iso` (10762240 B) — SHA256 `b8c5bf7844091aaab843956276d53279c2634370812d90b66ef6d7e865e4321c`
- `opencube-wp09-fix4-src.zip` (1763506 B) — SHA256 `c5e54074ffa31e6a44184a506ec1473472b7b289a4bf15c43b0afc56531e5e36`

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp09-fix4-src.zip` — 1,763,506 B
- `opencube-wp09-fix4.iso` — 10,762,240 B

---

[← 返回历史大区索引](./index)
