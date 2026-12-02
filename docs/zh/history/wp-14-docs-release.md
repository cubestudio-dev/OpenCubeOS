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

- 无——WP-14 只做文档与发版工程。命令面保持 233 条、L1 保持 162 个、syscall 保持 53 个。这是文档发布：内核二进制与 WP-13-build_system 相同（ELF 字节一致构建，启动横幅一致）。
- **代码规模变化**：相对上一版 `WP-13-build_system`，文件 +0、行数 +16。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

![WP_14_docs_release 启动画面](./WP_14_docs_release.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![WP_14_docs_release-2 命令演示](./WP_14_docs_release-2.png)

*同一版本执行 `help` 的实际输出。*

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

- OTA 包内嵌构建日期（UTC 日粒度）：同日内可复现，跨日不可复现。
- Windows 构建路径（`build.ps1`）转发到 WSL2/MSYS2，只做了静态验证——没有原生 Windows 宿主可用。
- `TUI=n` / `CHINESE=n` 构建发 216 条命令（17 条中文/TUI 命令被编译掉）——见 `BUILDING.md`。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
