---
title: "WP-14-docs_release — 文档与发版体系收口"
---

# WP-14-docs_release: 文档与发版体系收口

## 版本信息

| | |
|---|---|
| **Version** | `WP-14-docs_release` |
| **Date** | 2026-10-23 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-14-docs_release) |
| **Assets** | 3 个附件 |
| **源码规模** | 407 个 `.c/.h/.S/.asm` 文件 / 161,078 行 |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- None - WP-14 is documentation and release engineering only. The command surface stays 233; L1 stays 162; syscalls stay 53. This is a docs release: the kernel binary is unchanged from WP-13-build_system (ELF byte-identical build, same boot banners).
- **代码规模变化**：相对上一版 `WP-13-build_system`，文件 +0、行数 +16。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

以下两张均为 `WP-14-docs_release` 自己的 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：本地构建该 tag 的源码并打包为 BIOS ISO，未使用其它版本画面冒充。

![WP-14-docs_release 实机启动画面](./WP_14_docs_release.png)

*WP-14-docs_release 实机启动画面。*

![WP-14-docs_release help 输出](./WP_14_docs_release-2.png)

*WP-14-docs_release 执行 help 后的输出。*

## 拓展接口

- **syscall**：53 个 `SYS_*` 定义；上一版 `WP-13-build_system` 为 53 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-13-build_system`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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

- 该版代码树 **407 文件 / 161,078 行**，相对上一版 `WP-13-build_system` 净增 16 行，构成后续版本的分支基线。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- The OTA package embeds the build date (UTC day granularity): it is reproducible within a day, not across days.
- The Windows build path (build.ps1) forwards to WSL2/MSYS2 and is statically verified only - no native Windows host was available.
- TUI=n / CHINESE=n builds ship 216 commands (17 Chinese/TUI commands compiled out) - documented in BUILDING.md.
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
