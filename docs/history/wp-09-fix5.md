---
title: "WP-09-fix5 — WP-09-fix5 — system config + update check"
---

# WP-09-fix5: WP-09-fix5 — system config + update check

| | |
|---|---|
| **Version** | `WP-09-fix5` |
| **Date** | 2026-10-01 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-fix5 |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-09-fix5: system configuration file + update check

First user-editable system configuration file (/etc/opencube.conf) plus an online update check:

- /etc/opencube.conf on a FAT32 /etc volume (persistent), ramfs fallback with identical defaults
- update_url (https:// -&gt; TLS 1.2, http:// -&gt; plain TCP, other -&gt; error) and auto_check (yes/no, non-blocking boot check) keys
- checkupdate command: fetches the JSON manifest, reports version / time / changes, full-English one-line errors for all failure paths
- config (list/get/set/restore/path), edit (line editor), config_test (7/7), checkupdate_test (6/6) shell commands (83 total)
- L1 interfaces: oc_ext_config_read / _write / _get_all, oc_ext_check_update, oc_ext_check_update_async
- FAT32 fix: creating non-8.3 names (e.g. opencube.conf) was impossible; LFN alias path now works
- WP-09 regression unchanged: 18/18, dhtest 5/5, cryptotest 3/3, SSH both directions, HTTPS E2E

Evidence: docs/VERIFICATION_FIX5.md, docs/CONFIG.md. Apache-2.0.

## 扩展接口

该 Release 的原始正文中提到了以下接口相关内容：

- L1 interfaces: oc_ext_config_read / _write / _get_all, oc_ext_check_update, oc_ext_check_update_async

## Assets

- `opencube-wp09-fix5-src.zip` — 1,798,851 B
- `opencube-wp09-fix5.iso` — 10,780,672 B

---

[← 返回历史大区索引](./index)
