---
title: wp10-project-restructure-fix1 — 全项目结构重构与 10113 处重命名
---

# wp10-project-restructure-fix1: 结构重构 —— 10113 处符号重命名与模块化布局

&gt; **中文**：把整个源码树按"一个模块一个目录、`[category]_[specific]` 命名"重排，涉及 10,113 处符号重命名的一揽子结构工程。

## 版本信息

| | |
|---|---|
| **Version** | `wp10-project-restructure-fix1` |
| **Date** | 2026-10-04 |
| **Release** | [wp10-project-restructure-fix1](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp10-project-restructure-fix1) |
| **Assets** | 3（ISO + src zip + OTA 包） |
| **本版 syscall 数** | 39 个 `SYS_*` |

## 新增内容

**新的目录布局**：

```
kernel/   main.c + arch/x86_64/ + core/ + mem/ + lib/ + crypto/ + ota/ + generated/
drivers/  block/ nic/ snd/ usb/ input/ display/ pci/
fs/       vfs / fat32 / exfat / ext4 / ramfs
net/  shell/  l1/  libs/(ld.so)  boot/
```

**10,113 处符号重命名**到新约定，正文给出了映射方向：

| 旧前缀 | 新前缀 |
|---|---|
| `usb_` | `driver_usb_` |
| `vfs_` | `fs_vfs_` |
| `blk_` | `driver_block_` |
| `cmd_` | `shell_cmd_` |
| `pmm_` | `mem_pmm_` |
| `bn_` | `crypto_bn_` |
| `tcp_` | `net_tcp_` |
| `update_` | `ota_update_` |
| `mb2_` | `arch_multiboot2_` |

**标准名恢复**：`memcpy` / `strlen` 等恢复为标准拼写；`kmalloc` 保留（跟随 Linux 惯例）。

**命令面不变**：170 条命令，`help` 三模式（A-Z / `-w` / 错误）。

## 修复内容

本批是**纯结构重构**，不改业务逻辑。它"修复"的是此前目录扁平、前缀混乱导致的不可维护性。

**验证（全部真实 QEMU 运行）**：

- 构建：0 错 0 警；BIOS + UEFI（OVMF）双启，横幅为 `WP-10-project_restructure-fix1`。
- WP-09：`l1test` PASS、`dhtest` 5/5、`cryptotest` 3/3、`tcpcc_test` ALL PASS、`nf_test` ALL PASS、`vmtest` PASS、`synctest` PASS。
- WP-10a：`ata_dma` 3/3、`ahci` 2/2、`nvme` 3/3、`virtio-blk` 2/2、`disk_rw`（hda+nvme0）、`partition` 2/2、`fs_mount` 4/4。
- WP-10b：`e1000e` TX/RX PASS + `nic_rw_test` PASS。
- WP-10c：`hda_test` PASS。
- WP-10u：`update_pkg` 12/12、`update_status` 5/5、`ab_partition` 7/7。
- WP-10d：`usb_core` 5/5、`usb_kbd`、`usb_mouse`、`usb_storage` PASS。

## 实机截图

![wp10_project_restructure_fix1 启动画面](./wp10_project_restructure_fix1.png)

*该版本在 QEMU 10.2.1 下的实际启动画面（由该 tag 源码构建）。*

![wp10_project_restructure_fix1 命令演示](./wp10_project_restructure_fix1-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **L1SVC**：该层尚不存在。
- **syscall**：39 个 `SYS_*`，本版未新增。

本版的"接口"是**命名契约本身**：`[category]_[specific]` 的文件名与符号名规则。这条规则是后来 NAK 重构（3.0.0-NAK，`ocos/kernel/core_*`、`ocos/drivers/drv_*`、`ocos/services/svc_*`）的直系前身。

## 打下的基础

**"一个模块一个目录"** 与 **"前缀即分类"** 这两条，构成了 3.0.0 NAK 布局的骨架。当前树的 `ocos/kernel/`（扁平 `core_*.c`）、`ocos/drivers/<class>/drv_*.c`、`ocos/services/<svc>/` 下的 `interface/` 与 `src/` 两分（`svc_*`） 都是这条思路的延续与强化。

同时，本批的 10,113 处重命名规模证明：**大规模自动重命名必须配自动化的引用修复工具**。3.0.0 的 `tools/nak_migrate.py` + `tools/nak_fix_refs.py` + `tools/nak_map.tsv`（1234 条映射）正是这套方法论的成熟版。

## 已知技术债务

- **重命名不留旧名别名**：`vfs_` → `fs_vfs_` 等是硬切，任何引用旧名的外部代码（或文档）都会失效。正文未提及是否提供兼容层。
- **`kmalloc` 保留而 `memcpy` 恢复标准名**，这条不一致属于有意为之（跟随 Linux 惯例），但意味着"标准名"规则本身有例外，需要口头知识才能掌握。
