---
title: "WP-10-AUDIT_P2-fix2 — WP-10-AUDIT_P2-fix2"
---

# WP-10-AUDIT_P2-fix2: WP-10-AUDIT_P2-fix2

| | |
|---|---|
| **Version** | `WP-10-AUDIT_P2-fix2` |
| **Date** | 2026-10-08 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-AUDIT_P2-fix2 |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-10-AUDIT_P2-fix2

P2 batch 2: all 53 fixes (BUG-0189..BUG-0241) + the four findings + the embed-chain Makefile rules + the net_ssh.c header rewrite + the command recount (176).

Scope: fs (FAT32/exFAT/ext4, 12), net_core/tcp_cc (13), ld_so (4), ssh/sshd (10), tls (8), shell (6). Findings: git-describe version baked into the banner, CLOSE_WAIT close_notify with two-sided HTTPS E2E assertions, INTERFACES.md 176, docs/verification/ public sync rule. Embed chain: make userprogs + make userprogs-check (wired into make dist).

Verification: build 0E0W (-Wall -Wextra -Werror); dhtest 5/5; cryptotest 3/3; fstest ALL PASS; boot banner + uname + 12+8 user programs; SSH matrix 5/5 ALL PASS (paramiko&lt;-&gt;sshd password/publickey, ssh-&gt;paramiko password/publickey/legacy); HTTPS E2E with a real OpenSSL peer + CLOSE_NOTIFY_ASSERT PASS + premature-EOF no-hang; mkfs confirm gate dual-sided; help Total: 176 commands.

Stats: 100,230 source lines; 176 commands.
ISO sha256: 83d97ec3a610b708b2e25732b0867b54111df79179b028213ee43ade0f4ce998
SRC zip sha256: c76e5d9cf476980e4bf59c215ca9aebbf77149512d6fecf14828b1c994d4d6c5

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-AUDIT_P2-fix2-src.zip` — 2,802,135 B
- `opencube-WP-10-AUDIT_P2-fix2.iso` — 11,419,648 B

---

[← 返回历史大区索引](./index)
