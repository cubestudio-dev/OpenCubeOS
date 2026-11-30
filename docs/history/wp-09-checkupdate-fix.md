---
title: "WP-09-checkupdate-fix — WP-09 fix: live update_url + site update.json (checkupdate now works end to end)"
---

# WP-09-checkupdate-fix: WP-09 fix: live update_url + site update.json (checkupdate now works end to end)

| | |
|---|---|
| **Version** | `WP-09-checkupdate-fix` |
| **Date** | 2026-10-02 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-checkupdate-fix |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Full-verification finding: the checkupdate feature's real-world path was broken twice over.

1) The compiled-in default (kernel/config.h) and the shipped /etc/opencube.conf still pointed at the deprecated sandbox-era server helloopencubeos.space-z.ai.
2) The website never published update.json at all - a wget of https://cubestudio-dev.github.io/OpenCubeOS/update.json returned the site's 404 HTML page (the ~10KB downloads recorded during the mainstreaming batches were that 404 page, not the manifest).

Fix:
- OC_CONFIG_DEFAULT_URL and etc/opencube.conf -&gt; https://cubestudio-dev.github.io/OpenCubeOS/update.json
- docs/CONFIG.md example + defaults table row updated
- website/public/update.json: real manifest {version: WP-09, time: 2026-10-02, changes: ...} matching the kernel parser schema and OC_UPDATE_CURRENT_VERSION

Verified:
- rebuild 0 errors 0 warnings (-Wall -Wextra -Werror)
- new URL present in the ELF (compiled-in default + ramfs seed) and in the ISO /etc FAT32 volume
- site update.json live (HTTP 200)
- kernel checkupdate E2E against the real server over TLS: "Current version is up to date. Version: WP-09" (config read -&gt; DNS -&gt; TLS handshake + CA chain verification -&gt; HTTPS GET -&gt; JSON parse -&gt; version compare)
- checkupdate_test 6/6 PASS including the live probe

Assets:
- opencube-wp09-checkupdate-fix.iso (10872832 bytes, SHA256 0a8148553cbf7cb966dcc4aa9c1d339e3dc089c77e67388786cdfa82e6cc1473)
- opencube-wp09-checkupdate-fix-src.zip (12962732 bytes, SHA256 3089507ade60b6572440e4019eaa1926e1cfe1a275f81dabd1f88a1e4534b847)

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp09-checkupdate-fix-src.zip` — 12,962,732 B
- `opencube-wp09-checkupdate-fix.iso` — 10,872,832 B

---

[← 返回历史大区索引](./index)
