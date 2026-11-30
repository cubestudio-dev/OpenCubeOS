---
title: "WP-09-batch-14 — WP-09-batch-14 — SSH K mismatch ROOT-CAUSE fixed + working kernel sshd (paramiko-verified)"
---

# WP-09-batch-14: WP-09-batch-14 — SSH K mismatch ROOT-CAUSE fixed + working kernel sshd (paramiko-verified)

| | |
|---|---|
| **Version** | `WP-09-batch-14` |
| **Date** | 2026-09-30 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-batch-14 |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-09 batch 14 — the SSH client K mismatch is fixed at the root, and the kernel now ships a working sshd.

### SSH client: K mismatch — three root causes fixed
1. **DH group14 prime corrupt** (transcription error from byte 64 on, 176+ wrong bytes) — now `dh_group14_prime` in crypto.c, verified byte-for-byte against paramiko's `kex_group14.P`.
2. **Sequence numbers not advancing** for unencrypted KEX packets (RFC 4253 §6.4) — first encrypted packet carried the wrong seq -&gt; MAC mismatch.
3. **AES-128-CBC IVs never rolled** (RFC 4253 §6.3) — added rolling `iv_c2s_next`/`iv_s2c_next` + in-packet CBC chaining fix.

### sshd (new)
Kernel SSH server: group14-sha256 + rsa-sha2-256 host key + aes128-cbc + hmac-sha2-256; SERVICE_REQUEST/ACCEPT; password userauth; session channels; exec via `shell_execute_captured()`; CHANNEL_DATA + exit-status + EOF.

### shell
New public `shell_execute_captured()`; capture hierarchy fixed; sshd exec no longer NULLs the boot-time serial hook.

### net
TCP out-of-order segment cache, duplicate re-ACK, `net_accept()`.

### Verification evidence
- `dhtest` 5/5 PASS (fixed vectors from python3 `pow()` + modexp scale sweep 8..256 bytes)
- Kernel client `K[:8]=f9f90d85d1da2581` == paramiko server `K[:8]=f9f90d85d1da2581` (independent implementations agree)
- Kernel sshd vs paramiko client: auth + exec output round trip PASS (4/4)
- Regression: 12/12 user tests + p3_test + heaptest + l1test PASS; crashlog clean
- Build: 0 errors / 0 warnings (-Wall -Wextra -Werror)

### Assets
- `opencube-wp09-batch14.iso` (bootable, BIOS+UEFI)
- `opencube-wp09-batch14-src.zip` (full source, Apache 2.0)

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp09-batch14-src.zip` — 1,661,398 B
- `opencube-wp09-batch14.iso` — 10,760,192 B

---

[← 返回历史大区索引](./index)
