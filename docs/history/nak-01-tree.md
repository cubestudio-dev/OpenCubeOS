---
title: "nak-01-tree — WP-01-tree (NAK-01-tree) — bootable skeleton (GRUB + Multiboot2, x86_64)"
---

# nak-01-tree: WP-01-tree (NAK-01-tree) — bootable skeleton (GRUB + Multiboot2, x86_64)

| | |
|---|---|
| **Version** | `nak-01-tree` |
| **Date** | 2026-11-08 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/nak-01-tree |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Work package **WP-01-tree**: build system skeleton + bootable kernel skeleton.

Boot banner (VGA screen and COM1 serial, byte-identical):

```
Open Cube OS NAK kernel booted
Version: WP-01-tree
Arch: x86_64
Build: 2026-11-08 23:28:42 +08:00
```

Assets:
- `opencubenak-WP-01-tree.iso` — bootable GRUB/Multiboot2 ISO, boots in QEMU (`qemu-system-x86_64 -m 128M -cdrom opencubenak-WP-01-tree.iso -serial stdio`). SHA256 `7a481a22be0cee476b145be0edc83d4c541d69b26a69b6e66a13411e5a7312d0`.
- `opencubenak-WP-01-tree-src.zip` — full source of ocos/ ocbl/ ocse/ ocire/ plus the root files (archive/ and build/ excluded). SHA256 `3b7ce9dc286f77844e7d4e852e668e2e6ebc6b3f1ab79a44ce56a3a17ba6a8c2`.

Source naming follows `[class]_[category]_[role]`: `core_*` kernel core, `drv_*` drivers, `svc_*` services (API headers under `ocos/interface/`). The kernel ELF is reproducible: two clean builds with `SOURCE_DATE_EPOCH=1751313600` produce byte-identical `kernel.elf` (sha256 `0611f87d45efb6f9815cee11f15d9d85c0a5b5518fa94e7e78f5e9330b56731b`).

Built by commit `3c5718c6de2113bf8efab011f3c82940fda498cd` (CI green, run 42495105166).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencubenak-WP-01-tree-src.zip` — 36,804 B
- `opencubenak-WP-01-tree.iso` — 2,736,128 B

---

[← 返回历史大区索引](./index)
