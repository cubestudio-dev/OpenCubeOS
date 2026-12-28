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
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- WP-12：看门狗（硬件 TCO/WDAT + 软件）+ 统一日志 + 健康监控
- 硬件看门狗：Intel TCO 发现（LPC `PMBASE +0x60`、经 PCI config `0xF0` 开 RCBA、arm 时清除 RCBA+`0x3410` 的 GCS NO_REBOOT——即 `iTCO_wdt` 的 `update_no_reboot_bit` 步骤，经 `-trace tco_timer_expired` 活捉），外加完整的 ACPI WDAT 解析器（24 字节条目、尊重 Header Length、SystemIO + SystemMemory GAS 使用表自身的 value/mask），有 WDAT 时优先用它。`watchdog hw start N` 武装真实倒计时，到期硬复位机器（QEMU q35：**真实**复位 → 第二次启动到达 shell；用 `-acpitable` 注入的合成 164 字节 WDAT 驱动同一条寄存器路径）。默认 pc 机型诚实地报告没有。
- 软件看门狗：16 个受监控槽（`watchdog_register`/`start`/`feed`/`stop`/`set_timeout`），跑在 1 秒的内核 tick 上，四种超时策略——PANIC 走完整 WP-11 崩溃路径、REBOOT、KILL 只杀任务（内核继续跑）、LOG 每轮记一次。槽 0 包装 WP-11 的系统心跳；健康采样器每秒喂它（启动默认仍为 DISARMED，即 WP-11 记录的决定）。
- 健康监控：1 秒采样器（CPU 忙碌率取自新增的调度器 idle/total 计数器、PMM + 堆内存、任务状态、磁盘 + 网络计数器），带上升沿告警（内存 90%、任务 64、CPU 连续 10 个样本 ≥90%）与 JSON 导出（`/var/log/health.json`）。
- 新命令：`dmesg`、`logcat`（`-l/-m/-k/-t/-n` + `-f` 跟随）、`logctl`（status/level/enable/disable/clear/flush/rotate/threshold/export/filter/test）、`watchdog`（status/slots/hw 家族 + test kill|panic|log）、`health`、`health watch`、`health export`——共 226 → 233 条（`SHELL_MAX_COMMANDS` 由 232 提到 256：232 填满后悄无声息地拒绝了最后一次注册，在启动横幅处被活捉）。L1 扩展接口：146 → 162（klog 6 + watchdog 5 + health 5）。
- 资产：ISO 12,326,912 B（sha256 `5e1d231d...`）、SRC zip 3,797,140 B（`07fc65b2...`）、更新包 1,063,428 B（`e1967c4c...`）——与站点下载三方一致。Build 250。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-11-crash_recovery`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

![WP_12_watchdog_logging 启动画面](./WP_12_watchdog_logging.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![WP_12_watchdog_logging-2 命令演示](./WP_12_watchdog_logging-2.png)

*同一版本执行 `help` 的实际输出。*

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

- 行数口径：全站历史页统一为 196,521 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
