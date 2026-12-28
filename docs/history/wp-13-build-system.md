---
title: "WP-13-build_system — 工程化构建：一条命令出镜像与可复现构建"
---

# WP-13-build_system: 工程化构建：一条命令出镜像与可复现构建

## 版本信息

| | |
|---|---|
| **Version** | `WP-13-build_system` |
| **Date** | 2026-10-22 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-13-build_system) |
| **Assets** | 3 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- Engineering build system: one-command builds (Linux build.sh / Windows build.ps1 / make all), reproducible builds (byte-identical ELF across clean builds, deterministic SRC zip), ARM64 + RISC-V cross-compilation with live-verified bring-up shells, content-addressed compile cache (3.2x), multi-configuration builds (.config / menuconfig / CONFIG_TUI=n boots 216 commands), CI pipeline, BUILD.md guide. Gates on this ISO: 0 errors 0 warnings, WP-12 E2E 14/14, regression 28/28, dhtest + cryptotest, SSH E2E 5/5, HTTPS E2E 7/7, BIOS + UEFI (233 commands).
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-12-watchdog_logging`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

下图是 `WP-13-build_system` 自己的 ISO 在 QEMU 下的真实截屏，未使用其它版本画面冒充。

**该版本在本机 QEMU 10.2.1 下启动到内核初始化后期即触发 ring-0 异常并 halt，没有进入 shell**，因此没有 `help` 界面可拍。第一张是真实启动画面（含完整自检序列），第二张是同一屏的再次抓取。页面按事实记录，不拿别的版本画面替代。

![WP-13-build_system 实机启动画面](./WP_13_build_system.png)

*WP-13-build_system 实机画面：完整启动自检 + 随后触发 `#GP` panic / `System halted`。*

![WP-13-build_system 第二次屏摄](./WP_13_build_system-2.png)

*WP-13-build_system 同一屏的第二次抓取。*

## 拓展接口

- **syscall**：53 个 `SYS_*` 定义；上一版 `WP-12-watchdog_logging` 为 53 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-12-watchdog_logging`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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
