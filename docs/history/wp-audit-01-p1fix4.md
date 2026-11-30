---
title: "wp-audit-01-p1fix4 — WP-AUDIT-01-p1fix4"
---

# wp-audit-01-p1fix4: WP-AUDIT-01-p1fix4

| | |
|---|---|
| **Version** | `wp-audit-01-p1fix4` |
| **Date** | 2026-10-07 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp-audit-01-p1fix4 |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-AUDIT-01-p1fix4 - post-acceptance hotfix release (follows wp-audit-01-p1fix3).

### Fixed
- **HTTPS E2E mid-handshake disconnect (root cause fixed)**: wget passed the URL host verbatim into the certificate chain verification, so the IP literal "10.0.2.2" was used as a dNSName reference identity; a SAN-less (or non-matching) certificate failed fatally with X509_E_HOSTNAME ~0.02 s after ServerHello - before any modexp. Introduced by 555fe1f (mainstream TLS batch), NOT by p1fix3.
  - Fix: IP literals (IPv4 dotted-quad / IPv6) are now stored as an EMPTY hostname per RFC 6125 (no reference identity), so both the TLS 1.2 and TLS 1.3 paths skip the dNSName comparison; TLS 1.3 chain policy aligned with TLS 1.2 (un-anchored chain warns and continues; only a true dNSName mismatch is fatal).
  - E2E verified against a real OpenSSL peer (tools/https_test_server.py): handshake OK (TLSv1.2 DHE-RSA-AES128-SHA256), GET received (65 B), 108 B response, 24 B body saved to /wget_https.html, clean close_notify.
- TLS bring-up probes silenced: TLS_DBG 1 -&gt; 0 (all probes compiled out, zero runtime cost; set to 1 and rebuild to re-enable) and the two unguarded [tls-dbg] printf sites wrapped in #if TLS_DBG.
- docs/BUILD.md: new section documenting build/etc.img (32 MiB FAT32, label OCS_ETC; per-installation SSH material per the BUG-0075 trust model; why it is gitignored; the verified mformat + host_keygen_etc recreation recipe).

### Assets
- opencube-wp-audit-01-p1fix4.iso - 11,374,592 B - sha256 ddb61e9955caa56e8f0123b8cba2c41ac80c95cf8c626f9f173218a99e02a90d
- opencube-wp-audit-01-p1fix4-src.zip - 2,708,740 B - sha256 17531c2694c048fb1c5a376132802914e19f3969469978ce21820a186bff8de6

### Regression on this exact build
18/18 (boot + uname + 12 user programs + p3_test + heaptest + l1test + crashlog 3/3 + stats IRQ0==ticks), dhtest 5/5, cryptotest 3/3, SSH dual-direction matrix 5/5, HTTPS E2E PASS. Stats: 95,001 source lines / 138 L1 interfaces / 44 syscalls / 173 shell commands.

Apache-2.0. Copyright 2026 cubestudio-dev &lt;cubestudio@qq.com&gt;.

## 扩展接口

该 Release 的原始正文中提到了以下接口相关内容：

- 18/18 (boot + uname + 12 user programs + p3_test + heaptest + l1test + crashlog 3/3 + stats IRQ0==ticks), dhtest 5/5, cryptotest 3/3, SSH dual-direction matrix 5/5, HTTPS E2E PASS. Stats: 95,001 source lines / 138 L1 interfaces / 44 syscalls / 173 shell commands.

## Assets

- `opencube-wp-audit-01-p1fix4-src.zip` — 2,708,740 B
- `opencube-wp-audit-01-p1fix4.iso` — 11,374,592 B

---

[← 返回历史大区索引](./index)
