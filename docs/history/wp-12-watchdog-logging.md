---
title: "WP-12-watchdog_logging — 看门狗、统一日志与健康监控"
---

# WP-12-watchdog_logging: 看门狗、统一日志与健康监控

## 版本信息

| | |
|---|---|
| **Version** | `WP-12-watchdog_logging` |
| **Date** | 2026-10-22 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-12-watchdog_logging) |
| **Assets** | 3 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- WP-12-watchdog_logging: watchdog (hardware TCO/WDAT + software) + unified logging + health monitor
- Hardware watchdog: Intel TCO discovery (LPC PMBASE +0x60, RCBA enable via PCI config 0xF0, GCS NO_REBOOT at RCBA+0x3410 cleared on arm - the iTCO_wdt update_no_reboot_bit step, found live via -trace tco_timer_expired) plus a full ACPI WDAT parser (24-byte entries, Header Length honoured, SystemIO + SystemMemory GAS with the table's own value/mask), WDAT taking precedence when present. `watchdog hw start N` arms the real countdown and expiry hard-resets the machine (QEMU q35: REAL reset -&gt; second boot reaches the shell; a synthetic 164-byte WDAT injected with -acpitable drives the same register path). The default pc machine reports none honestly.
- Software watchdog: 16 monitored slots (watchdog_register/start/feed/stop/set_timeout) on a 1 s kernel tick with four timeout policies - PANIC through the full WP-11 crash path, REBOOT, KILL task-only (kernel keeps running), LOG once per episode. Slot 0 wraps the WP-11 system heartbeat; the health sampler feeds it every second (boot default stays DISARMED, the documented WP-11 decision).
- Health monitor: a 1 s sampler (CPU busy% from new scheduler idle/total counters, PMM + heap memory, task states, disk + network counters) with rising-edge alarms (mem 90%, tasks 64, cpu = 90% for 10 consecutive samples) and a JSON export (/var/log/health.json).
- New commands: dmesg, logcat (-l/-m/-k/-t/-n + -f follow), logctl (status/level/enable/disable/clear/flush/rotate/threshold/export/filter/test), watchdog (status/slots/hw family + test kill|panic|log), health, health watch, health export - 226 -&gt; 233 total (SHELL_MAX_COMMANDS 232 -&gt; 256 after 232 filled exactly and silently refused the last registration, found live at the boot banner). L1 extension interfaces: 146 -&gt; 162 (klog 6 + watchdog 5 + health 5).
- Assets: ISO 12,326,912 B (sha256 5e1d231de96c8681ff872df5dabff35454126e58252da151972af0e8ffb93314), SRC zip 3,797,140 B (07fc65b24aa93271b89e0b6cf8241f90090b9455e8a5c6c23362d37e10e8ff9d), update package 1,063,428 B (e1967c4cb5ddcaad5996fa44a1e304d255d76d688cc90d3dbc7b2233a4d31034) - 3-way identical with the site downloads. Build 250.
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-11-crash_recovery`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

以下两张均为 `WP-12-watchdog_logging` 自己的 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：本地构建该 tag 的源码并打包为 BIOS ISO，未使用其它版本画面冒充。

![WP-12-watchdog_logging 实机启动画面](./WP_12_watchdog_logging.png)

*WP-12-watchdog_logging 实机启动画面。*

![WP-12-watchdog_logging help 输出](./WP_12_watchdog_logging-2.png)

*WP-12-watchdog_logging 执行 help 后的输出。*

## 拓展接口

- **syscall**：53 个 `SYS_*` 定义；上一版 `WP-11-crash_recovery` 为 53 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-11-crash_recovery`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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
