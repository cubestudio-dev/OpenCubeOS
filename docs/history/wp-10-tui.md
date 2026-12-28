---
title: "WP-10-tui — TUI 进入 L0：双渲染后端、窗口系统与三个全屏应用"
---

# WP-10-tui: TUI 进入 L0：双渲染后端、窗口系统与三个全屏应用

## 版本信息

| | |
|---|---|
| **Version** | `WP-10-tui` |
| **Date** | 2026-10-15 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-tui) |
| **Assets** | 2 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- WP-10-tui — the 20th work package: a terminal user interface (TUI) enters L0.
- tui/ (12 files): two real render backends (framebuffer character console + ANSI COM1 serial terminal, 16-color palette + 256-color nearest-entry map), window system, text/attributes, input (OC_KEY mapping + a real ANSI CSI decoder + SGR mouse + touchpad path), panels (pointer-slot z-order), menus, forms. Applications: hardware configuration (11 domains through the live driver query APIs, 9 config keys persisted to /etc/opencube.conf), wireless network (WiFi scan/list/connect through the real STA state machine + Bluetooth through the real HCI stack), system information (overview/processes/log ring/monitor/power/update/time/help). Five shell commands: tui / tui-test / tui-hw / tui-net / tui-sysinfo (208 -&gt; 213, additions only). Ring3 socket API: SYS 103-109 (syscalls 46 -&gt; 53). docs/EXTENSIONS_WP10-tui.md: 59-interface contract.
- The same tree dispositions all 12 handover suspicions (WiFi-&gt;driver_nic bridge wl0 + net_poll draining every present framework NIC, the resident USB poll thread, OTA signature verification tracked, fs/_raw bypass documented, access_ok_str bounded, fork/MAX_TASKS documented, real SB16/UAC1 volume, make test host suite, 174 File: headers, P3 ledger KNOWN_ISSUES 15.1).
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-10-camera_misc`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

以下两张均为 `WP-10-tui` 自己的 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：本地构建该 tag 的源码并打包为 BIOS ISO，未使用其它版本画面冒充。

![WP-10-tui 实机启动画面](./WP_10_tui.png)

*WP-10-tui 实机启动画面。*

![WP-10-tui help 输出](./WP_10_tui-2.png)

*WP-10-tui 执行 help 后的输出。*

## 拓展接口

- **syscall**：53 个 `SYS_*` 定义；上一版 `WP-10-camera_misc` 为 46 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- **本版新增 syscall**（相对 `WP-10-camera_misc`）：`SYS_NETACCEPT`、`SYS_NETBIND`、`SYS_NETCLOSE`、`SYS_NETCONNECT`、`SYS_NETRECV`、`SYS_NETSEND`、`SYS_SOCKET`

**syscall 全量（53 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CHMOD`、`SYS_CHOWN`、`SYS_CLOSE`、`SYS_DUP`
- `SYS_DUP2`、`SYS_EXECVE`、`SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`
- `SYS_GETCWD`、`SYS_GETPID`、`SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_LINK`
- `SYS_MAP_SOLIB`、`SYS_MEMINFO`、`SYS_MKDIR`、`SYS_MMAP`、`SYS_MPROTECT`、`SYS_MUNMAP`
- `SYS_NETACCEPT`、`SYS_NETBIND`、`SYS_NETCLOSE`、`SYS_NETCMD`、`SYS_NETCONNECT`、`SYS_NETRECV`
- `SYS_NETSEND`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`、`SYS_PS`、`SYS_READ`
- `SYS_READDIR`、`SYS_READLINE`、`SYS_READLINK`、`SYS_RMDIR`、`SYS_SELECT`、`SYS_SIGACTION`
- `SYS_SIGNAL`、`SYS_SIGRETURN`、`SYS_SOCKET`、`SYS_STAT`、`SYS_SYMLINK`、`SYS_UNLINK`
- `SYS_UPTIME`、`SYS_WAIT4`、`SYS_WRITE`、`SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 行数口径：全站历史页统一为 196,521 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
