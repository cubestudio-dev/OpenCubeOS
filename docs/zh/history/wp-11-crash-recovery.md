---
title: "WP-11-crash_recovery — 崩溃恢复：panic 现场、核心转储、崩溃日志与恢复策略"
---

# WP-11-crash_recovery: 崩溃恢复：panic 现场、核心转储、崩溃日志与恢复策略

## 版本信息

| | |
|---|---|
| **Version** | `WP-11-crash_recovery` |
| **Date** | 2026-10-21 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-11-crash_recovery) |
| **Assets** | 2 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- 崩溃捕获：统一 `kernel_panic_frame`——横幅 + 16 个 GPR 寄存器快照 + 调用回溯，串口与红色 VGA 控制台同时输出；L1 panic 处理链（声明接管的处理函数会恢复该帧）；`OC_ASSERT` 来源。
- Core dump：`oc_dump_hdr_t` + 寄存器块 + 内核栈窗口；持久化到 `/var/crash/core.dump`（ramfs 或 FAT32），无文件系统时在串口上十六进制转储；`dumpinfo` 解码头部。
- 崩溃日志：32 条环形缓冲（vector/ring/err/rip/rsp/cr2/task/tid/pid + RTC），`crashlog` 命令 + 刷新到 `/var/log/crash.log`。
- 恢复策略：HALT 安全循环或生产用 REBOOT（8042 + `0xCF9`）——QEMU 已验证 panic → 复位 → 第二次启动。
- 看门狗：1 秒 tick，启动时处于解除状态（已记录的决定），`crashtest wd` 驱动真实 tick 路径。
- 内核栈溢出：每个 kthread 栈都有守护页、调度器的 rsp 边界检查、带任务名的 `KERNEL STACK OVERFLOW` 归因（`crashtest ovf`）。
- Ring-3 SIGSEGV：共享投递原语——装了处理函数的出错进程会收到真正的信号（3 次投递乒乓守卫，exec 时重置）；`run sigsegv_test` / `stackovf` / `badapp`。
- TUI 隔离：受守护的 TUI 页内发生真实 ring-0 故障时，longjmp 回到幸存的桌面（Control Panel → Crash test）。
- 命令：`crashtest`（panic/exc/pf/assert/wd/ovf/dump/policy）+ `dumpinfo`；`crashlog` 补全（224 → 226）。L1 接口 138 → 146。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-10-tui-native`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

![WP_11_crash_recovery 启动画面](./WP_11_crash_recovery.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![WP_11_crash_recovery-2 命令演示](./WP_11_crash_recovery-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：53 个 `SYS_*` 定义；上一版 `WP-10-tui-native` 为 53 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-10-tui-native`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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
