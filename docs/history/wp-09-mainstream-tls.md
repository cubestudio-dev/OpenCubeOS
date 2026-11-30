---
title: "WP-09-mainstream-tls — WP-09 mainstream TLS (TLS 1.3 + ECDHE/DHE + CA verification)"
---

# WP-09-mainstream-tls: WP-09 mainstream TLS (TLS 1.3 + ECDHE/DHE + CA verification)

| | |
|---|---|
| **Version** | `WP-09-mainstream-tls` |
| **Date** | 2026-10-01 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-mainstream-tls |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-09 mainstream TLS batch

Modern TLS client replacing the legacy DHE/AES-CBC-only stack:
- TLS 1.3 (RFC 8446): X25519 key exchange, AES-128/256-GCM, ChaCha20-Poly1305, full HKDF key schedule validated against RFC 8448 official vectors (10/10)
- TLS 1.2 fallback: ECDHE_RSA with AES-GCM/ChaCha20-Poly1305 and DHE_RSA AES-CBC (0x0067 retained), real ServerKeyExchange signature verification (RSA PKCS1v1.5 and RSA-PSS)
- X.509 chain and hostname (SAN dNSName) verification against embedded public CA roots (ISRG X1/X2, GTS R1/R4, DigiCert, GlobalSign, Baltimore, Amazon, Microsoft)
- Streaming SHA-256/HMAC removes the 4KB scratch-buffer limit (transcripts over full certificate chains) and fixes a PMM page leak
- RTC (CMOS) time source for certificate validity checks

Verification (real outputs in release notes of each test):
- Real-site HTTPS from the kernel: github.io / google.com / cloudflare.com all download successfully
- Host tests: RFC 8448 key schedule 10/10, X.509 real-site chains 6/6, RFC 7748 X25519 6/6, NIST ECDSA 7/7, RSA 4/4
- Kernel regression: 18/18, dhtest 5/5, cryptotest 3/3, SSH bidirectional PASS

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-src-mainstream-tls.zip` — 1,872,301 B
- `opencube-wp09-mainstream-tls.iso` — 10,842,112 B

---

[← 返回历史大区索引](./index)
