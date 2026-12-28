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
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- Panic capture: unified kernel_panic_frame - banner + 16-GPR register snapshot + call traceback, serial AND the red VGA console; L1 panic-handler chain (a handler claiming recovery resumes the frame); OC_ASSERT source.
- Core dump: oc_dump_hdr_t + register block + kernel-stack window; persisted to /var/crash/core.dump (ramfs or FAT32) or hex-dumped on serial with no filesystem; dumpinfo decodes the header.
- Crash log: 32-entry ring (vector/ring/err/rip/rsp/cr2/task/tid/pid + RTC), crashlog command + flush to /var/log/crash.log.
- Recovery policy: HALT safe loop or production REBOOT (8042 + 0xCF9) - QEMU-verified panic -&gt; reset -&gt; second boot.
- Watchdog: 1 s tick, boot-disarmed (documented decision), crashtest wd drives the real tick path.
- Kernel-stack overflow: guard pages on every kthread stack, scheduler rsp bounds check, KERNEL STACK OVERFLOW attribution with the task name (crashtest ovf).
- Ring-3 SIGSEGV: shared delivery primitive - a faulting process with a handler gets a real signal (3-delivery ping-pong guard, reset on exec); run sigsegv_test / stackovf / badapp.
- TUI containment: a real ring-0 fault inside a guarded TUI page longjmps back to the surviving desktop (Control Panel -&gt; Crash test).
- Commands: crashtest (panic/exc/pf/assert/wd/ovf/dump/policy) + dumpinfo; crashlog completed (224 -&gt; 226). L1 interfaces 138 -&gt; 146.
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-10-tui-native`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

以下两张均为 `WP-11-crash_recovery` 自己的官方发布 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：从该版本 GitHub Release 下载官方发布 ISO，未使用其它版本画面冒充。

![WP-11-crash_recovery 实机启动画面](./WP_11_crash_recovery.png)

*WP-11-crash_recovery 实机启动画面。*

![WP-11-crash_recovery help 输出](./WP_11_crash_recovery-2.png)

*WP-11-crash_recovery 执行 help 后的输出。*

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

- 行数口径：全站历史页统一为 196,782 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
