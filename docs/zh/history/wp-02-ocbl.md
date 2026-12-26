---
title: "wp-02-ocbl — OCBL 手写引导器与双固件可引导 ISO"
---

# wp-02-ocbl: OCBL 手写引导器与双固件可引导 ISO

## 版本信息

| | |
|---|---|
| **Version** | `wp-02-ocbl` |
| **Date** | 2026-11-08 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp-02-ocbl) |
| **Assets** | 2 个附件 |
| **源码规模** | 195,834 行 / 896 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 228 个 `L1SVC_*` 标识 |

## 新增内容

- BIOS（SeaBIOS）——El Torito 第 1 条目，无仿真镜像 `boot/ocbl-bios-cd.bin`。固件把整个镜像（stage 1 + stage 2a + stage 2b + kernel）预载到 `0x7C00`；stage 1 不做任何 INT 13h 调用，stage 2a 跳过自己的读循环，共享的 ELF64 加载器直接从 `0xFC00` 解析内核 → 长模式 → 四行 NAK 横幅。
- UEFI（OVMF / 真实固件）——El Torito 第 2 条目，一个 1 MiB 的 FAT 卷（`efi.img`），携带 `\EFI\BOOT\BOOTX64.EFI`（与 FAT/USB 路径同一个 PE32+ 二进制）与 `\boot\kernel.elf`。该卷同时作为 MBR 第 2 分区（类型 `0xEF`）附加，因此这张 ISO 在 UEFI 下也能当 U 盘启动。
- `/boot/kernel.elf` 另外还以普通 ISO 文件的形式可见——正是两条引导路径加载的那份字节。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

![wp_02_ocbl 启动画面](./wp_02_ocbl.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![wp_02_ocbl-2 命令演示](./wp_02_ocbl-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：54 个 `SYS_*` 定义；上一版 `nak-01-tree` 为 54 个。
- **L1SVC**：20 个 `L1SVC_CAT_*` 类别 / 228 个 `L1SVC_*` 标识；上一版 `nak-01-tree` 为 20 类 / 228 个。
- 相对 `nak-01-tree`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

**L1SVC 类别共 20 个**：`BLOCK`、`CAMERA`、`CRYPTO`、`DIAG`、`DISPLAY`、`FS`、`HEALTH`、`INPUT`、`KLOG`、`L1`、`NET`、`NIC`、`OCIRE`、`OTA`、`POWER`、`SND`、`TIME`、`TUI`、`USB`、`WATCHDOG`

**各前缀下的 op 数量**：`DIAG`=39、`BLK`=23、`NIC`=20、`DISP`=17、`SND`=17、`OTA`=16、`NET`=14、`CAM`=10、`TUI`=9、`USB`=9、`PWR`=8、`FS`=6、`TIME`=4、`HEALTH`=3

**syscall 全量（54 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CHMOD`、`SYS_CHOWN`、`SYS_CLOSE`、`SYS_DUP`
- `SYS_DUP2`、`SYS_EXECVE`、`SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`
- `SYS_GETCWD`、`SYS_GETPID`、`SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_L1SVC`
- `SYS_LINK`、`SYS_MAP_SOLIB`、`SYS_MEMINFO`、`SYS_MKDIR`、`SYS_MMAP`、`SYS_MPROTECT`
- `SYS_MUNMAP`、`SYS_NETACCEPT`、`SYS_NETBIND`、`SYS_NETCLOSE`、`SYS_NETCMD`、`SYS_NETCONNECT`
- `SYS_NETRECV`、`SYS_NETSEND`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`、`SYS_PS`
- `SYS_READ`、`SYS_READDIR`、`SYS_READLINE`、`SYS_READLINK`、`SYS_RMDIR`、`SYS_SELECT`
- `SYS_SIGACTION`、`SYS_SIGNAL`、`SYS_SIGRETURN`、`SYS_SOCKET`、`SYS_STAT`、`SYS_SYMLINK`
- `SYS_UNLINK`、`SYS_UPTIME`、`SYS_WAIT4`、`SYS_WRITE`、`SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 行数口径：全站历史页统一为 195,834 行 / 896 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版确立的 20 类 / 228 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。

---

[← 返回历史大区索引](./index)
