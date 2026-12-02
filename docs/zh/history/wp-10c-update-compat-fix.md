---
title: "WP-10c-update-compat-fix — 双清单兼容与 302 重定向跟随修复"
---

# WP-10c-update-compat-fix: 双清单兼容与 302 重定向跟随修复

## 版本信息

| | |
|---|---|
| **Version** | `WP-10c-update-compat-fix` |
| **Date** | 2026-10-03 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10c-update-compat-fix) |
| **Assets** | 2 个附件 |
| **源码规模** | 203 个 `.c/.h/.S/.asm` 文件 / 70,918 行 |
| **syscall 面** | 39 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- `/update.json` 现在提供**短** `changes`（83 字节，装得进 WP-09 的 128 字节缓冲）外加可选的 `changes_v2_url` 字段
- `/update-v2.json` 提供同一份清单，但 `changes` 是**全长**（179 字节）
- WP-09（已发布 ISO）读短清单并忽略 v2 字段；WP-10a 及之后自动取长变更日志（仅显示，尽力而为）
- github.com 的 Release 下载返回 `302` 指向 CDN；内核现在最多跟随 3 次重定向并使用绝对 Location URL
- github.com 的 302 响应头约 5.3 KB：头缓冲扩到一整条 TLS 记录
- `tls_recv` 不再丢弃大于调用方缓冲的记录尾部（SHA256 现在能端到端验证）
- 增加 Sectigo E46/R46 根证书（共 12 张）
- **代码规模变化**：相对上一版 `WP-10c-selfhost`，文件 -4、行数 -1,078。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

以下两张均为 `WP-10c-update-compat-fix` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-10c-update-compat-fix 实机画面一](./WP_10c_update_compat_fix.png)

*WP-10c-update-compat-fix 实机运行画面（其一）。*

![WP-10c-update-compat-fix 实机画面二](./WP_10c_update_compat_fix-2.png)

*WP-10c-update-compat-fix 实机运行画面（其二）。*

## 拓展接口

- **syscall**：39 个 `SYS_*` 定义；上一版 `WP-10c-selfhost` 为 39 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-10c-selfhost`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

**syscall 全量（39 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CLOSE`、`SYS_DUP`、`SYS_DUP2`、`SYS_EXECVE`
- `SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`、`SYS_GETCWD`、`SYS_GETPID`
- `SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_MAP_SOLIB`、`SYS_MEMINFO`、`SYS_MKDIR`
- `SYS_MMAP`、`SYS_MPROTECT`、`SYS_MUNMAP`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`
- `SYS_READ`、`SYS_READDIR`、`SYS_READLINE`、`SYS_RMDIR`、`SYS_SELECT`、`SYS_SIGACTION`
- `SYS_SIGNAL`、`SYS_SIGRETURN`、`SYS_STAT`、`SYS_UNLINK`、`SYS_UPTIME`、`SYS_WAIT4`
- `SYS_WRITE`、`SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 该版代码树 **203 文件 / 70,918 行**，比 `WP-10c-selfhost` 少 1,078 行。两者是同一时期并行推进的分支（发布先后 ≠ 代码包含关系），规模差异反映各自批次的交付内容，不代表功能回退。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
