---
title: "WP-10-chinese_support-fix1 — 中文支持第一批修复：8 项用户报障逐项根因处理"
---

# WP-10-chinese_support-fix1: 中文支持第一批修复：8 项用户报障逐项根因处理

## 版本信息

| | |
|---|---|
| **Version** | `WP-10-chinese_support-fix1` |
| **Date** | 2026-10-16 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-chinese_support-fix1) |
| **Assets** | 3 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- The 16-slot window pool never released slots (tui_window_free only marked id=-1), so after ~8 page visits every tui_window_new returned NULL, applications dropped back to the shell and the TUI could not be started again. The released chinese_support ISO measures 8/12 enter/exit rounds rendering, then the session dies. Slots are reused now, and tui_init/tui_shutdown reset the pool (tui_windows_reset), the text-layer caches (tui_text_reset) and the CSI decoder + mouse state (tui_input_reset); tui-cn gained the symmetric tui_shutdown() the five English commands already had.
- The Chinese WiFi SSID field uses a direct ASCII editor (the pinyin editor turned every lowercase letter into a composition buffer - even "home" was impossible to type).
- New full-screen pinyin composition pad as the tui-cn launcher's 4th entry: type letters, digits 1-9 pick, Space = first candidate, Enter commits to the pad, Esc leaves.
- `ime -i` opens a real interactive console composition line (the old `ime` command printed usage for an interactive flow that did not exist).
- The Chinese bluetooth page gained S/P/U/V (real HCI inquiry / connect / disconnect / remote name); the Chinese hardware page gained S/L (config save/load).
- The WiFi connect flow asks for the SSID on a bottom-line editor (Enter = first scan result, Esc = cancel) instead of silently connecting to scan result 0.
- The system-info update page runs the real check -&gt; download -&gt; SHA256-verify -&gt; install -&gt; set-boot flow through the same OTA APIs as the update command.
- ota_update.h: the OC_RELEASE_VERSION fallback for source-zip builds (no .git) no longer reports the eight-work-package-old "WP-10u".
- Build 0 errors 0 warnings — OK (-Werror)
- Chinese E2E — 17/17 BIOS + 17/17 UEFI
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-10-chinese_support`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

以下两张均为 `WP-10-chinese_support-fix1` 自己的官方发布 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：从该版本 GitHub Release 下载官方发布 ISO，未使用其它版本画面冒充。

![WP-10-chinese_support-fix1 实机启动画面](./WP_10_chinese_support_fix1.png)

*WP-10-chinese_support-fix1 实机启动画面。*

![WP-10-chinese_support-fix1 help 输出](./WP_10_chinese_support_fix1-2.png)

*WP-10-chinese_support-fix1 执行 help 后的输出。*

## 拓展接口

- **syscall**：53 个 `SYS_*` 定义；上一版 `WP-10-chinese_support` 为 53 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-10-chinese_support`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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
