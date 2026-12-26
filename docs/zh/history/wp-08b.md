---
title: "WP-08b — 第六批：47 项审计缺陷全清，系统获得 in-tree 动态链接"
---

# WP-08b: 第六批：47 项审计缺陷全清，系统获得 in-tree 动态链接

## 版本信息

| | |
|---|---|
| **Version** | `WP-08b` |
| **Date** | 2026-09-26 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-08b) |
| **Assets** | 2 个附件 |
| **源码规模** | 195,834 行 / 896 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 27 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- 全部 47 项审计缺陷修复（P0=2、P1=8、P2=29、P3=8）——完整审计通过
- 动态链接（`ld.so`、5 种重定位类型、`dlopen`/`dlsym`/`dlclose`、`ldd`）
- 10 个 L1 扩展接口（编号 41–50）
- 5 个动态测试程序（dyn_hello、so_test、dlsym_test、pie_test、reloc_test）
- 源码行数：Release 正文原句里的行数按旧口径计数（含生成的数据块），已移除；全站历史页统一为 195,834 行 / 896 文件，口径见上方“源码规模”一栏。
- 17/17 测试 PASS

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

以下两张均为 `WP-08b` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-08b 实机画面一](./WP_08b.png)

*WP-08b 实机运行画面（其一）。*

![WP-08b 实机画面二](./WP_08b-2.png)

*WP-08b 实机运行画面（其二）。*

## 拓展接口

- **syscall**：27 个 `SYS_*` 定义。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。

**syscall 全量（27 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_DUP`、`SYS_DUP2`、`SYS_EXECVE`、`SYS_EXIT`
- `SYS_EXIT2`、`SYS_FORK`、`SYS_GETCWD`、`SYS_GETPID`、`SYS_GETPPID`、`SYS_IOCTL`
- `SYS_KILL`、`SYS_MAP_SOLIB`、`SYS_MMAP`、`SYS_MPROTECT`、`SYS_MUNMAP`、`SYS_PIPE`
- `SYS_POLL`、`SYS_READ`、`SYS_SELECT`、`SYS_SIGACTION`、`SYS_SIGNAL`、`SYS_SIGRETURN`
- `SYS_WAIT4`、`SYS_WRITE`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 行数口径：全站历史页统一为 195,834 行 / 896 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除；本页是该系列可追溯的最早基线。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
