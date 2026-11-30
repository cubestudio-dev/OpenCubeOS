---
title: "WP-10c-update-compat-fix — WP-10c update compatibility fix (dual manifest + 302 redirect)"
---

# WP-10c-update-compat-fix: WP-10c update compatibility fix (dual manifest + 302 redirect)

| | |
|---|---|
| **Version** | `WP-10c-update-compat-fix` |
| **Date** | 2026-10-03 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10c-update-compat-fix |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Fixes the update.json changes-length compatibility break and two defects found while verifying the update path end-to-end.

### Dual manifest (Plan D)

- `/update.json` now serves a SHORT `changes` (83 bytes, fits WP-09's 128-byte buffer) plus an optional `changes_v2_url` field
- `/update-v2.json` serves the same manifest with the FULL-length `changes` (179 bytes)
- WP-09 (published ISO) reads the short manifest and ignores the v2 field; WP-10a+ fetch the long changelog automatically (display-only, best-effort)

### 302 redirect following

- github.com release downloads answer `302` to the CDN; the kernel now follows up to 3 redirects with absolute Location URLs
- github.com's 302 headers are ~5.3 KB: header buffers grown to a full TLS record
- `tls_recv` no longer drops the tail of records larger than the caller's buffer (SHA256 now verifies end-to-end)
- +Sectigo E46/R46 root certificates (12 total)

### Verification

- checkupdate_test 10/10 PASS
- WP-09 ISO + short manifest: PASS (bug reproduced against the long manifest before the fix)
- WP-10c ISO + dual manifest: long changes displayed after an automatic /update-v2.json fetch
- end-to-end: WP-10c-test1 -&gt; `update` -&gt; SHA256 OK -&gt; reboot into slot B -&gt; `Open Cube OS [WP-10c]`
- ISO SHA256: d73b088a60ac707722890601dbd337fabffd790e315edc2ff269d6818dcd3188

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp10c-update-compat-fix-src.zip` — 2,058,502 B
- `opencube-wp10c-update-compat-fix.iso` — 11,044,864 B

---

[← 返回历史大区索引](./index)
