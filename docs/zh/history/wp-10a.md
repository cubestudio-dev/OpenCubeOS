---
title: "WP-10a — 裸金属存储驱动：AHCI/NVMe/ATA-DMA/virtio-blk 与块层抽象"
---

# WP-10a: 裸金属存储驱动：AHCI/NVMe/ATA-DMA/virtio-blk 与块层抽象

## 版本信息

| | |
|---|---|
| **Version** | `WP-10a` |
| **Date** | 2026-10-02 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10a) |
| **Assets** | 2 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 39 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- Open Cube OS WP-10a：主流裸机存储驱动。
- AHCI SATA（`kernel/ahci.c`）：精确匹配 class `0x010601`、`GHC.AE`、每端口命令表/命令表/H2D FIS、IDENTIFY、经每端口 4 KiB 弹跳缓冲的 48 位 LBA READ/WRITE DMA EXT、FLUSH CACHE EXT、多控制器（2 个）+ 多端口、blk 设备 sda……
- NVMe（`kernel/nvme.c`）：精确匹配 class `0x010802`、BAR0 MMIO、admin 队列对、Identify Controller + Namespace、**两对**完整可用的 I/O 队列对（轮转）、Read/Write/Flush、blk 设备 `nvme0`。
- ATA 总线主控 DMA（`kernel/ata_dma.c`）：PCI IDE class `0x0101`（任意 prog-if）、BAR4 上的 BMDMA 寄存器、PRDT、沿用 hda 编号、保留 WP-05 的 PIO 回退、DMA 对 PIO 的计时自检。
- `blk_ops_t` 新增可选的 flush 钩子；`blk_flush(dev)` = OS 写回刷新 + 驱动 flush。
- 新 L1 API：`blk_register` / `blk_read` / `blk_write` / `blk_flush` / `blk_set_ops`、`pci_find_class_exact` / `pci_find_class_mask` + `pci_dev_t`、`ahci_init(pci_dev)` / `nvme_init(pci_dev)` / `ata_dma_init(pci_dev)`、`ata_identify_capacity`。
- FAT32 移到 blk 层：可在**任意**驱动上挂载（hda/sda/vda/nvme0 均已用文件往返验证）。
- 每个设备都做 MBR + GPT 分区解析（`part.c` 经 blk 层）。
- 状态命令：ahci、nvme、ata、dskstat（驱动汇总行）。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-09-mainstream-final`。

## 修复内容

- **回归修复**
  - 挂上新驱动后 `fork_test` 报 `#PF err=0x2`：落在 `0x400000-0x600000` 的页表帧经 P3-1 重映射后的用户窗口解析。根因修复是在 `pmm_init` 里预留那 512 个物理帧（见 `docs/EXTENSIONS_WP10a.md` 第 5 节）。WP-09 回归 18/18 在**四块磁盘全挂**的情况下重新通过。

## 实机截图

以下两张均为 `WP-10a` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-10a 实机画面一](./WP_10a.png)

*WP-10a 实机运行画面（其一）。*

![WP-10a 实机画面二](./WP_10a-2.png)

*WP-10a 实机运行画面（其二）。*

## 拓展接口

- **syscall**：39 个 `SYS_*` 定义；上一版 `WP-09-mainstream-final` 为 39 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-09-mainstream-final`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

**syscall 全量（39 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CLOSE`、`SYS_DUP`、`SYS_DUP2`、`SYS_EXECVE`
- `SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`、`SYS_GETCWD`、`SYS_GETPID`
- `SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_MAP_SOLIB`、`SYS_MEMINFO`、`SYS_MKDIR`
- `SYS_MMAP`、`SYS_MPROTECT`、`SYS_MUNMAP`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`
- `SYS_READ`、`SYS_READDIR`、`SYS_READLINE`、`SYS_RMDIR`、`SYS_SELECT`、`SYS_SIGACTION`
- `SYS_SIGNAL`、`SYS_SIGRETURN`、`SYS_STAT`、`SYS_UNLINK`、`SYS_UPTIME`、`SYS_WAIT4`
- `SYS_WRITE`、`SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 行数口径：全站历史页统一为 196,782 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
