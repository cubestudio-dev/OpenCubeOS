---
title: "wp-audit-01-p1fix2 — WP-AUDIT-01-p1fix2"
---

# wp-audit-01-p1fix2: WP-AUDIT-01-p1fix2

| | |
|---|---|
| **Version** | `wp-audit-01-p1fix2` |
| **Date** | 2026-10-06 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp-audit-01-p1fix2 |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

P1 audit fixes batch 2: items 32..62 (BUG-0073..0103).

- SSH: TOFU known_hosts anchor, per-installation host key (embedded universal RSA key removed)
- TLS: per-cipher key lengths (ChaCha20/AES-256-GCM 32B), CertificateEntry ext skip, 32KiB transcript, ServerHello bounds, zero-length record stall cap, KeyUpdate loop
- Shell: capture stack, relative wildcards, edit/cp integrity, bounded path joins
- ush: unalias guard, O_TRUNC, redirect fd lifecycle (console fd dup + sys_read(0) line mode)
- L1: console hook suppression, real registration + unregister
- Docs: update_url / update_server.py corrections

Regression green: ping 4/4, tcptest ALL PASS, fork/pipe/pmmrace/spawn/l1test PASS, select_zero_test + fdref_test PASS. ISO sha256 960af5549d7ae7408ccd0f5240d878435c96c14d60c68faec68120fe14ef1ff6

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp-audit-01-p1fix2-src.zip` — 2,681,491 B
- `opencube-wp-audit-01-p1fix2.iso` — 11,370,496 B

---

[← 返回历史大区索引](./index)
