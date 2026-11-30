---
title: "WP-09-mainstream-nf — WP-09 mainstream netfilter (3 chains + conntrack + policies)"
---

# WP-09-mainstream-nf: WP-09 mainstream netfilter (3 chains + conntrack + policies)

| | |
|---|---|
| **Version** | `WP-09-mainstream-nf` |
| **Date** | 2026-10-01 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-mainstream-nf |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-09 mainstreaming batch 4: full netfilter. INPUT/OUTPUT/FORWARD chains with per-chain default policies, stateful rules (NEW/ESTABLISHED) with an L0 conntrack table (TCP handshake semantics, UDP flows, 60s idle timeout), transport-port matching, per-rule hit counters, REJECT (ICMP dest-unreachable), firewall command with chain/state/policy/ct/reset, nf_test self-test 8/8 incl. real-path ping blocking. FORWARD wired but dormant (single NIC, g_ip_forward=0). Regression 18/18 + tcpcc_test. Commit 69fa0b9.

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-src-mainstream-nf.zip` — 7,557,406 B
- `opencube-wp09-mainstream-nf.iso` — 10,866,688 B

---

[← 返回历史大区索引](./index)
