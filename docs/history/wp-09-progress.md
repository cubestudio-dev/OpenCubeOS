---
title: "WP-09-progress — WP-09 progress: 5/8 features done (TCP reliability + options + routing + DNS + firewall)"
---

# WP-09-progress: WP-09 progress: 5/8 features done (TCP reliability + options + routing + DNS + firewall)

| | |
|---|---|
| **Version** | `WP-09-progress` |
| **Date** | 2026-09-28 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-progress |
| **Assets** | 1 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-09 is in progress. 5 of 8 features implemented + QEMU-tested. Code for TLS/crypto also landed (handshake in progress).

### Done (5/8) — all QEMU-tested
1. **TCP reliability** — RTO, fast retransmit, congestion control (Reno-like), sliding window
2. **TCP options** — MSS, SACK-Permitted, Window Scale, Timestamps
3. **Routing table** — add/del/list/lookup + ARP refresh (`route` / `arp` shell commands)
4. **DNS CNAME + AAAA** — extended `dns` shell command
5. **Firewall (netfilter)** — hook-based packet filter (`firewall` shell command)

### In progress (3/8) — code present, not yet fully working
6. **TLS 1.2 client** — `kernel/crypto.c` (AES-128-CTR / SHA-256 / HMAC-SHA-256 / HKDF / 2048-bit DH modexp, NIST vectors verified) + `kernel/tls.c` (handshake state machine). Blocked by `tcp_send_raw` IP length bug (in progress).
7. **HTTPS client** — `wget https://` prefix detection. Blocked by TLS handshake.
8. **SSH client+server** — Not yet implemented.

### Latest commits at this snapshot
- `7b93706` WP-09 FIX: TCP SYN options alignment bug (root cause of TLS failure)
- `05ca2df` WP-09: TLS 1.2 + HTTPS support (code compiles, handshake in progress)
- `52797aa` WP-09: crypto.c — AES-128-CTR + SHA-256 + HMAC + HKDF + DH modexp
- `8b80960` WP-09: shell commands for all 5 features + QEMU-tested actual output

### Regression
12/12 PASS (8 user programs + heaptest + p3_test + crashlog + l1test), zero regression vs WP-08-final.

### Asset
- `opencube-wp09-progress.iso` — bootable ISO with WP-09 progress build.

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp09-progress.iso` — 10,694,656 B

---

[← 返回历史大区索引](./index)
