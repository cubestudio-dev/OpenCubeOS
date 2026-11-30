---
title: "WP-10u — WP-10u - In-System Update (A/B partitions)"
---

# WP-10u: WP-10u - In-System Update (A/B partitions)

| | |
|---|---|
| **Version** | `WP-10u` |
| **Date** | 2026-10-02 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10u |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Open Cube OS WP-10u: in-system update (Windows-Update-style) on A/B partitions.

- A/B slot framework: boot/flags + slot A + slot B + data partitions, boot-flag protocol with automatic rollback (next_B/ok_B/bootfail_B)
- Update packages: tar.gz (gzip/DEFLATE + ustar, kernel-side), SHA256 verified (manifest digest over the payload + package digest in update.json)
- Streaming HTTP/HTTPS downloader (two-phase header/body, Content-Length enforced)
- Shell: update / update --local / update --status / rollback / reboot
- Config: 4 keys (update_url, package_url, auto_check, online_update)
- 7 L1 interfaces: oc_ext_update_check_pkg/download/verify/install/rollback/set_boot/get_status
- 11 test commands (update_pkg_test 12/12, ab_partition_test 7/7, update_* 4/4+3/3+4/4+6/6+4/4+4/4+5/5, real_update_test 7/7 with real reboot into slot B verified)
- grub.cfg: slot selection + ISO fallback; UEFI and BIOS boot verified
- WP-09 18/18 regression, WP-10a storage and WP-10b NIC regressions pass

Assets: opencube-wp10u.iso (BIOS+UEFI), opencube-wp10u-src.zip, opencube-wp10u-update.tar.gz (in-system update package).

Apache 2.0. Copyright 2026 cubestudio-dev &lt;cubestudio@qq.com&gt;

## 扩展接口

该 Release 的原始正文中提到了以下接口相关内容：

- 7 L1 interfaces: oc_ext_update_check_pkg/download/verify/install/rollback/set_boot/get_status

## Assets

- `opencube-wp10u-src.zip` — 1,986,287 B
- `opencube-wp10u-update.tar.gz` — 291,264 B
- `opencube-wp10u.iso` — 11,003,904 B

---

[← 返回历史大区索引](./index)
