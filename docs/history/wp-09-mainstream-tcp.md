---
title: "WP-09-mainstream-tcp — WP-09 mainstream TCP (CUBIC + SACK + fast recovery)"
---

# WP-09-mainstream-tcp: WP-09 mainstream TCP (CUBIC + SACK + fast recovery)

| | |
|---|---|
| **Version** | `WP-09-mainstream-tcp` |
| **Date** | 2026-10-01 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-mainstream-tcp |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-09 mainstreaming batch 3: TCP reliability. CUBIC congestion control (RFC 8312: cubic curve, beta=0.7, Reno-friendly part, fast convergence) as pure functions with 24 host vectors + in-kernel tcpcc_test; fast retransmit skipping SACK-covered ranges with full fast-recovery inflation/deflation; RTO response per RFC 8312; SACK receive-side reporting (RFC 2018); Karn RTT sampling; congestion-avoidance per-RTT growth fix. Loss/congestion simulation via real packet path in tcpcc_test. Regression 18/18 + HTTPS E2E real-site 10148 bytes. Commit d658856.

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-src-mainstream-tcp.zip` — 7,552,437 B
- `opencube-wp09-mainstream-tcp.iso` — 10,858,496 B

---

[← 返回历史大区索引](./index)
