---
title: "WP-09-fix4 — wget 100 KB 传输端到端打通与 SEEK_END 语义统一"
---

# WP-09-fix4: wget 100 KB 传输端到端打通与 SEEK_END 语义统一

## 版本信息

| | |
|---|---|
| **Version** | `WP-09-fix4` |
| **Date** | 2026-10-01 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-fix4) |
| **Assets** | 2 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 39 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容
- 管道错误消息：报告**真正**缺失的命令（`echo hi | wc` 不再说 "unknown command: echo"）。
- 启动横幅打印**实时**命令数（78）——README/STATUS 已同步；旧的硬编码 68 与 help 矛盾。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-09-fix3`。
## 修复内容
- **代码修复（43d9b0c + 32f4fb6）**
  - BUG-002 后续——wget 100 KB 端到端修好（102400/102400 字节）。两个根因
  - `cmd_wget` 的 HTTP 响应缓冲（4096 B）原本住在恰为一页 4096 字节的内核线程栈上——静默栈溢出在表头搜索看到之前就破坏了流。现在改为堆分配。
  - 阶段 1 的表头解析器：即使刚找到 `\r\n\r\n`，缓冲已满检查也会触发（第一次 `net_recv` 在 8 KiB `rx_buf` 下返回满 4095 B），于是在 `header_end=200` 成功匹配之后立刻中止。顺序已修正。
## 实机截图

以下两张均为 `WP-09-fix4` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-09-fix4 实机画面一](./WP_09_fix4.png)

*WP-09-fix4 实机运行画面（其一）。*

![WP-09-fix4 实机画面二](./WP_09_fix4-2.png)

*WP-09-fix4 实机运行画面（其二）。*

## 拓展接口

- **syscall**：39 个 `SYS_*` 定义；上一版 `WP-09-fix3` 为 39 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-09-fix3`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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
