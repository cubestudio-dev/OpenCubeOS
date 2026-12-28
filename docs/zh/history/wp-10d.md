---
title: "WP-10d — USB 宿主栈：UHCI/OHCI/EHCI/XHCI 与 HID/存储/串口/音频类驱动"
---

# WP-10d: USB 宿主栈：UHCI/OHCI/EHCI/XHCI 与 HID/存储/串口/音频类驱动

## 版本信息

| | |
|---|---|
| **Version** | `WP-10d` |
| **Date** | 2026-10-03 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10d) |
| **Assets** | 2 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 39 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- 四种主机控制器后端跑在同一個核心上：UHCI、OHCI、EHCI、XHCI。四种传输类型（control / bulk / interrupt / isochronous）、外部 hub、热插拔，以及一个类驱动注册表：HID 键盘 + 鼠标、MSC 存储、CDC-ACM/FTDI 串口、UAC 音频。
- OHCI：主机注册与端口复位经 trace 验证；ED/TD 已执行；设备级 bring-up 尚未通过（正在排查设备侧 STALL）。
- XHCI + SuperSpeed 存储：qemu-xhci 的存储模型是 SS；BOT 的 CSW 回传仍会 stall——开放缺口，UHCI/EHCI 的 MSC 已完整验证。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-10c-usability-audit`。

## 修复内容

- **本轮关键修复**
  - EHCI：qTD `bufptr[0]` 的页内偏移（规范 4.10.2）；SETUP 的 DATA0；异步头 QH 的 H 位（4.9.1.1）；链路类型标记位 2:1（QH=`0x2`）；PORTSC 的 PP/PED 保全；显式 `PRESET=0` 复位完成；IAAD doorbell + IAA 清除；overlay 的 `current_qtd` 清除；clear-halt 的 overlay 复位。XHCI：doorbell 槽索引；PORTSC `0x10` 步长；slot context 的 DW0/DW1 布局；endpoint context 的 DW1/DW2/DW3 布局；SS 的 `bMaxPacketSize0=9` → 512；EP 类型方向码；SS 批量 MPS 1024。OHCI：ED `headP` 地址污染的修复。

## 实机截图

以下两张均为 `WP-10d` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-10d 实机画面一](./WP_10d.png)

*WP-10d 实机运行画面（其一）。*

![WP-10d 实机画面二](./WP_10d-2.png)

*WP-10d 实机运行画面（其二）。*

## 拓展接口

- **syscall**：39 个 `SYS_*` 定义；上一版 `WP-10c-usability-audit` 为 39 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-10c-usability-audit`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

**syscall 全量（39 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CLOSE`、`SYS_DUP`、`SYS_DUP2`、`SYS_EXECVE`
- `SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`、`SYS_GETCWD`、`SYS_GETPID`
- `SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_MAP_SOLIB`、`SYS_MEMINFO`、`SYS_MKDIR`
- `SYS_MMAP`、`SYS_MPROTECT`、`SYS_MUNMAP`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`
- `SYS_READ`、`SYS_READDIR`、`SYS_READLINE`、`SYS_RMDIR`、`SYS_SELECT`、`SYS_SIGACTION`
- `SYS_SIGNAL`、`SYS_SIGRETURN`、`SYS_STAT`、`SYS_UNLINK`、`SYS_UPTIME`、`SYS_WAIT4`
- `SYS_WRITE`、`SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 行数口径：全站历史页统一为 196,521 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
