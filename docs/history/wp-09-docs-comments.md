---
title: "WP-09-docs-comments — WP-09 docs: refresh stale header comments (ssh.h, crypto.h)"
---

# WP-09-docs-comments: WP-09 docs: refresh stale header comments (ssh.h, crypto.h)

| | |
|---|---|
| **Version** | `WP-09-docs-comments` |
| **Date** | 2026-10-02 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-docs-comments |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Comment-only follow-up to the WP-09 mainstreaming series: kernel header comments that still described the fix5-era SSH/TLS state were updated to the post-mainstreaming reality.

Changed (no code changes):
- kernel/ssh.h: KEX now curve25519-sha256 (preferred) + diffie-hellman-group14-sha256 fallback; host key signature verified before key use (TOFU, fingerprint printed); aes128-ctr preferred + aes128-cbc fallback; hmac-sha2-256; password or publickey auth; key derivation via SHA-256 (RFC 4253 7.2).
- kernel/crypto.h: purpose covers TLS 1.3 / TLS 1.2 / SSH; lists companion primitive modules (aead, sha512, bn, rsa, ec_nist, curve25519, x509); DH note corrected (protocol code uses dh_modexp_n; fixed 1024-bit dh_modexp is the boot cryptotest self-test path).

Verification:
- Full rebuild: 0 errors, 0 warnings (-Wall -Wextra -Werror)
- opencube.elf byte size unchanged (623848)
- QEMU boot spot-check: banner + uname OK

Assets:
- opencube-wp09-docs-comments.iso (10872832 bytes, SHA256 7c1399601549672f497995607f16c175acd9ea9b85648c926a31fab0f60bdfb9)
- opencube-wp09-docs-comments-src.zip (7385488 bytes, SHA256 bd5523bb2c48ee82ca0995551cf6731eec649d160537d7a902dca3da614b0481)

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp09-docs-comments-src.zip` — 7,385,488 B
- `opencube-wp09-docs-comments.iso` — 10,872,832 B

---

[← 返回历史大区索引](./index)
