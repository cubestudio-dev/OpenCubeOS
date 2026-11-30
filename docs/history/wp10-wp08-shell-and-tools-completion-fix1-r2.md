---
title: "wp10-wp08-shell-and-tools-completion-fix1-r2 — WP-10-wp08_shell_and_tools_completion-fix1-r2"
---

# wp10-wp08-shell-and-tools-completion-fix1-r2: WP-10-wp08_shell_and_tools_completion-fix1-r2

| | |
|---|---|
| **Version** | `wp10-wp08-shell-and-tools-completion-fix1-r2` |
| **Date** | 2026-10-04 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp10-wp08-shell-and-tools-completion-fix1-r2 |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Re-release of WP-10-wp08_shell_and_tools_completion-fix1 with three correctness fixes: (1) kernel heap pool cap raised 1 MiB -&gt; 4 MiB so 256 MiB FAT32 volumes mount (fs_mount_test 4/4), (2) xHCI Route String + Root Hub Port number fixed per spec 6.2.5 and hub-port hot-plug enumeration added (usb hub children + kbd behind an external hub verified in QEMU), (3) stale oc_ prefix in a help string corrected. Same version string WP-10-wp08_shell_and_tools_completion-fix1, 172 commands, 24/24 end-to-end, 0 errors 0 warnings. ISO 770f1c57..., src c2df3fda..., update pkg 8e4a0f27 (532854 B).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp10-wp08-shell-and-tools-completion-fix1-src.zip` — 2,262,002 B
- `opencube-wp10-wp08-shell-and-tools-completion-fix1-update.tar.gz` — 532,854 B
- `opencube-wp10-wp08-shell-and-tools-completion-fix1.iso` — 11,335,680 B

---

[← 返回历史大区索引](./index)
