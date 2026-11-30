---
title: "wp-audit-01-p0fix1 — WP-AUDIT-01-p0fix1 — first 20 P0 audit fixes"
---

# wp-audit-01-p0fix1: WP-AUDIT-01-p0fix1 — first 20 P0 audit fixes

| | |
|---|---|
| **Version** | `wp-audit-01-p0fix1` |
| **Date** | 2026-10-05 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp-audit-01-p0fix1 |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-AUDIT-01-p0fix1: fixes the first 20 P0 findings of the WP-AUDIT-01 full audit (BUG-0001..BUG-0020, in report order).

Fixed: VFS mount-message stack overflow; mount-point rmdir/unlink/umount protection (KNOWN_ISSUES BUG-019 root cause); ext4 zero group-size #DE halt; FAT32 BPB + cluster bounds; tcptest 33KB boot-stack overflow (RUN-01, 100% crash); kthread stacks 1-&gt;4 pages; SSH client pre-auth overflows (packet cap, banner, name-list, negative lengths, exchange hash, encrypted receive); sshd pre-auth overflows (receive page, e_len, name-list, hash input, four-buffer guard, USERAUTH negatives, CHANNEL_OPEN_FAILURE buffer).

Verified: build 0 errors / 0 warnings (-Wall -Wextra -Werror); BIOS + UEFI boot; per-fix reproduction tests 20/20 (FAIL before, PASS after); regression: userprog set 18/18, dhtest 5/5, cryptotest 3/3, SSH both directions, live checkupdate OTA; 168 command names unchanged; help 3 modes unchanged.

Assets:
- opencube-wp-audit-01-p0fix1.iso  sha256 7427ccda1e2c0ee0197030be461efdfa317ef43238cef5d0550ea1b7317076cb
- opencube-wp-audit-01-p0fix1-src.zip  sha256 c3086997f984c0cae2e9ab8ecd1d9a03559e3af55045c5fe86f3ceeb10336250

Apache-2.0. Copyright 2026 cubestudio-dev &lt;cubestudio@qq.com&gt;

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp-audit-01-p0fix1-src.zip` — 2,323,002 B
- `opencube-wp-audit-01-p0fix1-update.tar.gz` — 533,627 B
- `opencube-wp-audit-01-p0fix1.iso` — 11,337,728 B

---

[← 返回历史大区索引](./index)
