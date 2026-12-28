---
title: "WP-09-checkupdate-fix — checkupdate 真实链路两次断点的根因修复"
---

# WP-09-checkupdate-fix: checkupdate 真实链路两次断点的根因修复

## 版本信息

| | |
|---|---|
| **Version** | `WP-09-checkupdate-fix` |
| **Date** | 2026-10-02 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-checkupdate-fix) |
| **Assets** | 2 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 39 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- The compiled-in default (kernel/config.h) and the shipped /etc/opencube.conf still pointed at the deprecated early-test server early-server.invalid.
- The website never published update.json at all - a wget of https://cubestudio-dev.github.io/OpenCubeOS/update.json returned the site's 404 HTML page (the ~10KB downloads recorded during the mainstreaming batches were that 404 page, not the manifest).
- OC_CONFIG_DEFAULT_URL and etc/opencube.conf -&gt; https://cubestudio-dev.github.io/OpenCubeOS/update.json
- docs/CONFIG.md example + defaults table row updated
- website/public/update.json: real manifest {version: WP-09, time: 2026-10-02, changes: ...} matching the kernel parser schema and OC_UPDATE_CURRENT_VERSION
- rebuild 0 errors 0 warnings (-Wall -Wextra -Werror)
- new URL present in the ELF (compiled-in default + ramfs seed) and in the ISO /etc FAT32 volume
- site update.json live (HTTP 200)
- kernel checkupdate E2E against the real server over TLS: "Current version is up to date. Version: WP-09" (config read -&gt; DNS -&gt; TLS handshake + CA chain verification -&gt; HTTPS GET -&gt; JSON parse -&gt; version compare)
- checkupdate_test 6/6 PASS including the live probe
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-09-mainstream-tls`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

以下两张均为 `WP-09-checkupdate-fix` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-09-checkupdate-fix 实机画面一](./WP_09_checkupdate_fix.png)

*WP-09-checkupdate-fix 实机运行画面（其一）。*

![WP-09-checkupdate-fix 实机画面二](./WP_09_checkupdate_fix-2.png)

*WP-09-checkupdate-fix 实机运行画面（其二）。*

## 拓展接口

- **syscall**：39 个 `SYS_*` 定义；上一版 `WP-09-mainstream-tls` 为 39 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-09-mainstream-tls`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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
