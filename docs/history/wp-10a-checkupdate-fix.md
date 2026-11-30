---
title: "WP-10a-checkupdate-fix — WP-10a fix: checkupdate vs long server manifests + CLOSE_WAIT send noise"
---

# WP-10a-checkupdate-fix: WP-10a fix: checkupdate vs long server manifests + CLOSE_WAIT send noise

| | |
|---|---|
| **Version** | `WP-10a-checkupdate-fix` |
| **Date** | 2026-10-02 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10a-checkupdate-fix |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Fixes the WP-09-mainstream-final checkupdate regression ("JSON parse failed") reported on 2026-10-02.

Root cause: the live update manifest grew its changes string to 174 bytes while the kernel-side oc_update_info_t.changes buffer was 128 bytes; json_get_string returned -8 and the whole check failed. Same ISO, changed server side.

Fixes:
- oc_update_info_t.changes (and L1 mirror oc_ext_update_info_t) 128 -&gt; 256 bytes
- changes is display-only: over-long values are truncated (heap re-parse) instead of failing the check
- new net_tcp_established(fd); tls_close skips the closing alert on non-ESTABLISHED connections (removes the [tcp] send fail ... (CLOSE_WAIT) noise after Connection: close responses)
- website/public/update.json changes shortened to 97 bytes so the already-shipped WP-09-mainstream-final ISO works again against the live manifest
- checkupdate_test 6 -&gt; 8 cases (300-byte parse + 128-byte -8 regression mechanism)

Verification: build 0 errors 0 warnings (-Wall -Wextra -Werror); live checkupdate up-to-date with no CLOSE_WAIT noise; checkupdate_test 8/8 PASS; WP-09 18/18 regression all PASS (fork_test included).

SHA256
- opencube-wp10a-checkupdate-fix.iso: c23e66777f48a17b7c4dcd6d8762bd3bfa3f902661807eb87a6b7149c0231ad4
- opencube-wp10a-checkupdate-fix-src.zip: 95ad7480d766fd53bc496f7a95c2e5d548248a27405c84a4b89a23df109ab31b

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp10a-checkupdate-fix-src.zip` — 24,211,355 B
- `opencube-wp10a-checkupdate-fix.iso` — 10,899,456 B

---

[← 返回历史大区索引](./index)
