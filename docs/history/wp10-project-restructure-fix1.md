---
title: "wp10-project-restructure-fix1 — WP-10-project_restructure-fix1"
---

# wp10-project-restructure-fix1: WP-10-project_restructure-fix1

| | |
|---|---|
| **Version** | `wp10-project-restructure-fix1` |
| **Date** | 2026-10-04 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp10-project-restructure-fix1 |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### WP-10-project_restructure-fix1 - full project restructure

Complete restructure per the new layout spec (one folder per module, `[category]_[specific]` naming).

### Structure
- `kernel/`: `main.c` + `arch/x86_64/` + `core/` + `mem/` + `lib/` + `crypto/` + `ota/` + `generated/`
- `drivers/`: `block/` `nic/` `snd/` `usb/` `input/` `display/` `pci/`
- `fs/` (vfs/fat32/exfat/ext4/ramfs), `net/`, `shell/`, `l1/`, `libs/` (ld.so), `boot/`

### Interfaces
- 10113 renames to the new convention: `usb_->driver_usb_`, `vfs_->fs_vfs_`,
  `blk_->driver_block_`, `cmd_->shell_cmd_`, `pmm_->mem_pmm_`, `bn_->crypto_bn_`,
  `tcp_->net_tcp_`, `update_->ota_update_`, `mb2_->arch_multiboot2_`, ...
- Standard names restored (`memcpy`, `strlen`); `kmalloc` kept (Linux convention)
- Shell command surface unchanged: 170 commands, help 3 modes (A-Z / -w / error)

### Verification (all real QEMU runs)
- Build: 0 errors / 0 warnings; BIOS + UEFI (OVMF) dual boot, banner `WP-10-project_restructure-fix1`
- WP-09: l1test PASS, dhtest 5/5, cryptotest 3/3, tcpcc_test ALL PASS, nf_test ALL PASS, vmtest PASS, synctest PASS
- WP-10a: ata_dma 3/3, ahci 2/2, nvme 3/3, virtio-blk 2/2, disk_rw (hda+nvme0), partition 2/2, fs_mount 4/4
- WP-10b: e1000e TX/RX PASS + nic_rw_test PASS; WP-10c: hda_test PASS
- WP-10u: update_pkg 12/12, update_status 5/5, ab_partition 7/7
- WP-10d: usb_core 5/5, usb_kbd, usb_mouse, usb_storage PASS

Apache-2.0 - cubestudio-dev &lt;cubestudio@qq.com&gt;

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp10-project-restructure-fix1-src.zip` — 2,208,967 B
- `opencube-wp10-project-restructure-fix1-update.tar.gz` — 517,288 B
- `opencube-wp10-project-restructure-fix1.iso` — 11,300,864 B

---

[← 返回历史大区索引](./index)
