---
title: "WP-09-mainstream-ssh — WP-09 mainstream SSH (curve25519 + CTR + publickey)"
---

# WP-09-mainstream-ssh: WP-09 mainstream SSH (curve25519 + CTR + publickey)

| | |
|---|---|
| **Version** | `WP-09-mainstream-ssh` |
| **Date** | 2026-10-01 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-mainstream-ssh |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-09 mainstreaming batch 2: SSH. curve25519-sha256 KEX (RFC 8731, both spellings), aes128-ctr (RFC 4344) with group14/CBC fallbacks; publickey auth both directions (RFC 4252, rsa-sha2-256/512, kernel identity key); kernel ssh client verifies server host-key signature over H (RFC 4253 s8) with TOFU SHA-256 fingerprint; standard SSH mpint encoding; comma-bounded name-list negotiation. Test matrix 5/5 PASS (paramiko&lt;-&gt;kernel both directions); regressions unchanged (18/18, dhtest 5/5, cryptotest 3/3, fstest, HTTPS E2E 10148 bytes real-site TLS 1.3). Commit 009ae26.

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-src-mainstream-ssh.zip` — 7,543,914 B
- `opencube-wp09-mainstream-ssh.iso` — 10,852,352 B

---

[← 返回历史大区索引](./index)
