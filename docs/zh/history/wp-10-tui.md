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
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- WP-10-tui——第 20 个工作包：终端用户界面（TUI）进入 L0。
- `tui/`（12 个文件）：两个真实渲染后端（帧缓冲字符控制台 + ANSI COM1 串口终端，16 色调色板 + 256 色最近项映射）、窗口系统、文本/属性、输入（`OC_KEY` 映射 + 真实 ANSI CSI 解码 + SGR 鼠标 + 触摸板路径）、面板（指针槽 z 序）、菜单、表单。应用：硬件配置（经实时驱动查询 API 覆盖 11 个域，9 个配置键持久化到 `/etc/opencube.conf`）、无线网络（经真实 STA 状态机的 WiFi 扫描/列表/连接 + 经真实 HCI 栈的蓝牙）、系统信息（总览/进程/日志环/监视器/电源/更新/时间/帮助）。五条 shell 命令：tui / tui-test / tui-hw / tui-net / tui-sysinfo（208 → 213，纯追加）。Ring3 socket API：SYS 103-109（syscall 46 → 53）。`docs/EXTENSIONS_WP10-tui.md`：59 接口契约。
- 同一棵树还处理了全部 12 项交接疑虑（WiFi→`driver_nic` 的 wl0 桥 + `net_poll` 抽干每个在场框架网卡、常驻 USB 轮询线程、OTA 签名验证跟踪、`fs/_raw` 绕过记录在案、`access_ok_str` 有界、fork/`MAX_TASKS` 记录、真实 SB16/UAC1 音量、`make test` host 套件、174 个 `File:` 头、P3 台账 `KNOWN_ISSUES` 15.1）。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-10-camera_misc`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

![WP_10_tui 启动画面](./WP_10_tui.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![WP_10_tui-2 命令演示](./WP_10_tui-2.png)

*同一版本执行 `help` 的实际输出。*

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

- 行数口径：全站历史页统一为 196,782 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
