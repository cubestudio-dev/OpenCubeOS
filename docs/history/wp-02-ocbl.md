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
| **源码规模** | 195,669 行 / 896 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 228 个 `L1SVC_*` 标识 |

## 新增内容

- BIOS (SeaBIOS) — El Torito entry 1, no-emulation image `boot/ocbl-bios-cd.bin`. The firmware preloads the whole image (stage 1 + stage 2a + stage 2b + kernel) at 0x7C00; stage 1 makes zero INT 13h calls, stage 2a skips its read loop and the shared ELF64 loader parses the kernel straight from 0xFC00 → long mode → four-line NAK banner.
- UEFI (OVMF / real firmware) — El Torito entry 2, a 1 MiB FAT volume (`efi.img`) carrying `\EFI\BOOT\BOOTX64.EFI` (the same PE32+ binary of the FAT/USB path) and `\boot\kernel.elf`. The volume is also appended as MBR partition 2 (type 0xEF), so the ISO is USB-stick bootable on UEFI too.
- `/boot/kernel.elf` is additionally visible as a plain ISO file — the very bytes both boot paths load.

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

下图是 `wp-02-ocbl` 自己的官方发布 ISO 在 QEMU 下的真实截屏，未使用其它版本画面冒充。

该版本是 **NAK 内核 bring-up 里程碑**：内核打印启动 banner 后即停住，**这一版还没有 shell**（`oc>` / `ush>` 都不存在），所以不存在"启动画面 + help 输出"两张不同界面的照片。下面两张都是真实屏摄（同一屏的两次抓取，光标位置有差异），如实标注它们不是两个不同界面。

![wp-02-ocbl 实机启动画面](./wp_02_ocbl.png)

*wp-02-ocbl 实机画面：`NAK kernel booted` / `Version` / `Arch` / `Build` 四行 banner。*

![wp-02-ocbl 第二次屏摄](./wp_02_ocbl-2.png)

*wp-02-ocbl 同一屏的第二次抓取（该版本无 shell，故无 help 界面）。*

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

- 行数口径：全站历史页统一为 195,669 行 / 896 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版确立的 20 类 / 228 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。

---

[← 返回历史大区索引](./index)
