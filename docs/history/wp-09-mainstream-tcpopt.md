---
title: "WP-09-mainstream-tcpopt — WP-09 mainstream TCP options (Timestamps enabled + tcptest)"
---

# WP-09-mainstream-tcpopt: WP-09 mainstream TCP options (Timestamps enabled + tcptest)

| | |
|---|---|
| **Version** | `WP-09-mainstream-tcpopt` |
| **Date** | 2026-10-01 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-mainstream-tcpopt |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-09 mainstreaming batch 6 (final): TCP options completion. Timestamps option now sent on data/ACK packets when negotiated (RFC 7323), SACK blocks take the option space when present, frame-budget clamp; MSS/WScale/SACK-Permitted/TS all provided on SYN (24B) and all parsed from peer SYNs (tcptest unit checks PASS). Live-path negotiation additionally covered by the HTTPS E2E run. KNOWN_ISSUES 6.1 documents a pre-existing display-layer scroll-edge #PF surfaced by long scripted sessions. Commit 3be4f5a.

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-src-mainstream-tcpopt.zip` — 7,561,646 B
- `opencube-wp09-mainstream-tcpopt.iso` — 10,872,832 B

---

[← 返回历史大区索引](./index)
