---
title: "WP-09-mainstream-final — Open Cube OS WP-09 — mainstreaming series complete (formal release)"
---

# WP-09-mainstream-final: Open Cube OS WP-09 — mainstreaming series complete (formal release)

| | |
|---|---|
| **Version** | `WP-09-mainstream-final` |
| **Date** | 2026-10-02 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-mainstream-final |
| **Assets** | 2 |

> 本页正文直接取自该 GitHub Release 的原始 body；除行数口径那一行（全站统一口径，见该行说明）外未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Formal closing release of the WP-09 mainstreaming series (six batches + verification & fix batches). Built from the verified tree; every claim below was re-measured in the closing verification pass.

### What WP-09 mainstreaming delivered

- Modern TLS: TLS 1.3 (X25519 + AES-128-GCM, ChaCha20-Poly1305 suites) + TLS 1.2 ECDHE-GCM fallback; X.509 certificate chain verification against 10 embedded public CA roots with hostname match — the handshake fails closed on verification errors; close_notify sent on shutdown.
- Mainstream SSH (client + server): curve25519-sha256 preferred with diffie-hellman-group14-sha256 fallback; aes128-ctr preferred with aes128-cbc fallback (RFC 4253 6.3 rolling IV); hmac-sha2-256; rsa-sha2-256/512 host-key signature verification over H before keys are used (TOFU, fingerprint printed); password + publickey authentication; bidirectional interop with paramiko 5.0 (5-case matrix ALL PASS, including the legacy group14+cbc fallback path).
- TCP reliability: CUBIC (RFC 8312) congestion control, SACK, fast retransmit/recovery; tcpcc_test ALL PASS.
- Full netfilter: three chains with policies, state matching, conntrack (TCP/UDP), REJECT, per-rule hit counters; nf_test 8/8 ALL PASS.
- DNS: seven record types (A/AAAA/CNAME/MX/TXT/NS/SRV); dnstest 6/6 live ALL PASS.
- Full TCP options: MSS + Window Scale + SACK-Permitted + Timestamps (RFC 7323), bidirectional parsing; tcptest ALL PASS.
- checkupdate works end to end against the live GitHub Pages manifest over TLS 1.3 (config read -&gt; DNS -&gt; handshake + CA chain verification -&gt; HTTPS GET -&gt; JSON parse -&gt; version compare): 'Current version is up to date.' checkupdate_test 6/6.

### Closing verification (this release tree)

- Full rebuild: 0 errors, 0 warnings (-Wall -Wextra -Werror)
- 18/18 QEMU regression (boot banner + uname + 12 user programs + p3_test + heaptest + l1test + crashlog)
- cryptotest 3/3 (NIST vectors); dhtest 5/5 (group14 truth vectors, determinism IDENTICAL, 8..256-byte scale sweep)
- HTTPS E2E against three real sites: cubestudio-dev.github.io (update.json, live), google.com (14852 bytes), cloudflare.com (11291 bytes)
- Three-way SHA256 identical: local build = GitHub Release asset = website /downloads/ file
- 30/30 GitHub Releases have assets; remote main + gh-pages + all release tags authored 100% by cubestudio-dev
- Privacy sweep clean (no tokens/keys/password literals/dead early-test domains)
- SPDX+Copyright headers: 0 files missing (kernel/boot/userprogs/tools)

### Stats

- Source lines: the figure this Release body carried was counted with the old caliber (generated data blocks included) and has been removed; every history page states the same site-wide figure, 196,782 lines / 898 files.
- 57 numbered L1 extension interfaces (WP-01..07: 32 + WP-08: 25); 87 shell commands (live boot self-test + help count); 37 syscalls; 9 work packages

Assets:
- opencube-wp09-mainstream-final.iso (10872832 bytes, SHA256 828df7ecc6e3779ca8548e08fc2e05663e2d59ae5ea3ac2aec41c4c72b2a2b0c)
- opencube-wp09-mainstream-final-src.zip (12962828 bytes, SHA256 75adbf66464a39ea7e6acd7cf177d1a25d0bd165fb4cae1893f9656e2a2b0256)

## 扩展接口

该 Release 的原始正文中提到了以下接口相关内容：

- 57 numbered L1 extension interfaces (WP-01..07: 32 + WP-08: 25); 87 shell commands (live boot self-test + help count); 37 syscalls; 9 work packages

## Assets

- `opencube-wp09-mainstream-final-src.zip` — 12,962,828 B
- `opencube-wp09-mainstream-final.iso` — 10,872,832 B

---

[← 返回历史大区索引](./index)
