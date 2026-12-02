---
title: "WP-08-final — WP-08 收尾：92+ 缺陷全清，12 项回归全通过"
---

# WP-08-final: WP-08 收尾：92+ 缺陷全清，12 项回归全通过

## 版本信息

| | |
|---|---|
| **Version** | `WP-08-final` |
| **Date** | 2026-09-28 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-08-final) |
| **Assets** | 1 个附件 |
| **源码规模** | 118 个 `.c/.h/.S/.asm` 文件 / 40,631 行 |
| **syscall 面** | 38 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容
- P6：execve BSS + 管道写入
- P7：堆锁泄漏（heaptest + 管道 + 合并三者的根因）
- hello　2. fork_test　3. exec_test　4. pipe_test
- signal_test　6. select_test　7. mmap_test　8. mmap_multi
- heaptest　10. p3_test　11. crashlog　12. l1test
- 可从以下地址获取：https://helloopencubeos.space-z.ai/downloads/oc-os-wp08-final-audit.zip
- **代码规模变化**：相对上一版 `WP-08-p2`，文件 +1、行数 -6,921。
## 修复内容
- **缺陷修复总账（共 92+ 项）**
  - P0：4 项（安全）
  - P1：11 项（功能性）
  - P2：32 项（质量）
- **12 项回归测试套件**
## 实机截图

以下两张均为 `WP-08-final` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-08-final 实机画面一](./WP_08_final.png)

*WP-08-final 实机运行画面（其一）。*

![WP-08-final 实机画面二](./WP_08_final-2.png)

*WP-08-final 实机运行画面（其二）。*

## 拓展接口

- **syscall**：38 个 `SYS_*` 定义；上一版 `WP-08-p2` 为 38 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-08-p2`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

**syscall 全量（38 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CLOSE`、`SYS_DUP`、`SYS_DUP2`、`SYS_EXECVE`
- `SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`、`SYS_GETCWD`、`SYS_GETPID`
- `SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_MAP_SOLIB`、`SYS_MKDIR`、`SYS_MMAP`
- `SYS_MPROTECT`、`SYS_MUNMAP`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`、`SYS_READ`
- `SYS_READDIR`、`SYS_READLINE`、`SYS_RMDIR`、`SYS_SELECT`、`SYS_SIGACTION`、`SYS_SIGNAL`
- `SYS_SIGRETURN`、`SYS_STAT`、`SYS_UNLINK`、`SYS_UPTIME`、`SYS_WAIT4`、`SYS_WRITE`
- `SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 该版代码树 **118 文件 / 40,631 行**，比 `WP-08-p2` 少 6,921 行。两者是同一时期并行推进的分支（发布先后 ≠ 代码包含关系），规模差异反映各自批次的交付内容，不代表功能回退。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
