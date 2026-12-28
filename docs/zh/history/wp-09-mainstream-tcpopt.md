---
title: "WP-09-mainstream-tcpopt — TCP 选项收尾：时间戳与 MSS/窗口缩放协商"
---

# WP-09-mainstream-tcpopt: TCP 选项收尾：时间戳与 MSS/窗口缩放协商

## 版本信息

| | |
|---|---|
| **Version** | `WP-09-mainstream-tcpopt` |
| **Date** | 2026-10-01 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-mainstream-tcpopt) |
| **Assets** | 2 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 39 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- WP-09 主流化第 6 批（收官）：TCP 选项补全。协商成功后在数据/ACK 包上发送 Timestamps 选项（RFC 7323）；存在 SACK 块时接管选项空间；帧预算做夹取。MSS/WScale/SACK-Permitted/TS 全部在 SYN（24B）上提供，并全部从对端 SYN 解析（`tcptest` 单元检查通过）。活路径协商另由 HTTPS E2E 运行覆盖。`KNOWN_ISSUES` 6.1 记录了一项预存在的显示层滚动边缘 #PF，由长时间脚本会话暴露。提交 `3be4f5a`。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-09-mainstream-tcp`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

以下两张均为 `WP-09-mainstream-tcpopt` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-09-mainstream-tcpopt 实机画面一](./WP_09_mainstream_tcpopt.png)

*WP-09-mainstream-tcpopt 实机运行画面（其一）。*

![WP-09-mainstream-tcpopt 实机画面二](./WP_09_mainstream_tcpopt-2.png)

*WP-09-mainstream-tcpopt 实机运行画面（其二）。*

## 拓展接口

- **syscall**：39 个 `SYS_*` 定义；上一版 `WP-09-mainstream-tcp` 为 39 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-09-mainstream-tcp`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

**syscall 全量（39 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CLOSE`、`SYS_DUP`、`SYS_DUP2`、`SYS_EXECVE`
- `SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`、`SYS_GETCWD`、`SYS_GETPID`
- `SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_MAP_SOLIB`、`SYS_MEMINFO`、`SYS_MKDIR`
- `SYS_MMAP`、`SYS_MPROTECT`、`SYS_MUNMAP`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`
- `SYS_READ`、`SYS_READDIR`、`SYS_READLINE`、`SYS_RMDIR`、`SYS_SELECT`、`SYS_SIGACTION`
- `SYS_SIGNAL`、`SYS_SIGRETURN`、`SYS_STAT`、`SYS_UNLINK`、`SYS_UPTIME`、`SYS_WAIT4`
- `SYS_WRITE`、`SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 行数口径：全站历史页统一为 196,782 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
