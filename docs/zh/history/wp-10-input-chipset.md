---
title: "WP-10-input_chipset — 输入与芯片组：触摸板、I2C/SMBus、PCI/ACPI 与定时器五个域"
---

# WP-10-input_chipset: 输入与芯片组：触摸板、I2C/SMBus、PCI/ACPI 与定时器五个域

## 版本信息

| | |
|---|---|
| **Version** | `WP-10-input_chipset` |
| **Date** | 2026-10-13 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-input_chipset) |
| **Assets** | 2 个附件 |
| **源码规模** | 272 个 `.c/.h/.S/.asm` 文件 / 108,485 行 |
| **syscall 面** | 46 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- SMBus：quick / byte / byte-data / word-data / 块写 + 块读（自描述的 `[count,payload]` 布局）、设备扫描 + EEPROM 分类、NACK 保持为错误的自检。
- I2C：PIIX4（cfg `0x90`）+ ICH 类 i801（cfg `0x20`）+ DesignWare 后端；块传输在 `AUX_CTL.AUX_BLK`（`0x0D` 的 bit 1）下进行。
- **代码规模变化**：相对上一版 `WP-10-AUDIT_P2-fix4`，文件 +25、行数 +9,344。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

以下两张均为 `WP-10-input_chipset` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-10-input_chipset 实机画面一](./WP_10_input_chipset.png)

*WP-10-input_chipset 实机运行画面（其一）。*

![WP-10-input_chipset 实机画面二](./WP_10_input_chipset-2.png)

*WP-10-input_chipset 实机运行画面（其二）。*

## 拓展接口

- **syscall**：46 个 `SYS_*` 定义；上一版 `WP-10-AUDIT_P2-fix4` 为 46 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-10-AUDIT_P2-fix4`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

**syscall 全量（46 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CHMOD`、`SYS_CHOWN`、`SYS_CLOSE`、`SYS_DUP`
- `SYS_DUP2`、`SYS_EXECVE`、`SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`
- `SYS_GETCWD`、`SYS_GETPID`、`SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_LINK`
- `SYS_MAP_SOLIB`、`SYS_MEMINFO`、`SYS_MKDIR`、`SYS_MMAP`、`SYS_MPROTECT`、`SYS_MUNMAP`
- `SYS_NETCMD`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`、`SYS_PS`、`SYS_READ`
- `SYS_READDIR`、`SYS_READLINE`、`SYS_READLINK`、`SYS_RMDIR`、`SYS_SELECT`、`SYS_SIGACTION`
- `SYS_SIGNAL`、`SYS_SIGRETURN`、`SYS_STAT`、`SYS_SYMLINK`、`SYS_UNLINK`、`SYS_UPTIME`
- `SYS_WAIT4`、`SYS_WRITE`、`SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 该版代码树 **272 文件 / 108,485 行**，相对上一版 `WP-10-AUDIT_P2-fix4` 净增 9,344 行，构成后续版本的分支基线。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
