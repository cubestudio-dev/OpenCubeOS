---
title: "WP-09-fix3 — WP-09 复审 P2/P3：内存统计、键盘环形缓冲与 mkfs 参数"
---

# WP-09-fix3: WP-09 复审 P2/P3：内存统计、键盘环形缓冲与 mkfs 参数

## 版本信息

| | |
|---|---|
| **Version** | `WP-09-fix3` |
| **Date** | 2026-09-30 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-fix3) |
| **Assets** | 2 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 39 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- New tool: build_c_userprog.py regenerates C user ELFs into userprogs_data.h
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-09-fix2`。

## 修复内容

> 该 Release 的正文没有独立的"修复"小节；以下条目在正文中含明确的缺陷/回归标记，据此归入本节。
- BUG-013: sshd exec limit 256 -&gt; 1024 bytes
- BUG-014: new SYS_MEMINFO syscall; ush free shows real PMM stats (was hardcoded 128 MiB on 512 MiB VM)
- BUG-015: keyboard ring 128 -&gt; 1024 (long pasted lines no longer lose ENTER and hang the shell)
- BUG-016: mkfs.fat32 FAT size computed from disk (fsck: sectors_per_fat=504, free=64492/64496 — was 25% coverage)
- BUG-017: umount closes only fds of the unmounted subtree (was: all fds of the same fs type)
- BUG-018: '&lt;' redirect bounded copy (stack overflow fixed)
- BUG-020: run ush & is real background now (was dead code)
- BUG-021: fsck echoes real device + explains FAT32-only scope
- BUG-022: wget TLS buffer 4 KiB -&gt; 16 KiB
- BUG-023: atomic console output (no character-interleaved logs)
- BUG-024: ush rmdir builtin added
- BUG-025: capture overflow warning (was silent)
- BUG-026/032/034: design decisions documented in KNOWN_ISSUES 4.x
- BUG-019: non-deterministic mount issue recorded OPEN (no blind patch)

## 实机截图

以下两张均为 `WP-09-fix3` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-09-fix3 实机画面一](./WP_09_fix3.png)

*WP-09-fix3 实机运行画面（其一）。*

![WP-09-fix3 实机画面二](./WP_09_fix3-2.png)

*WP-09-fix3 实机运行画面（其二）。*

## 拓展接口

- **syscall**：39 个 `SYS_*` 定义；上一版 `WP-09-fix2` 为 38 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- **本版新增 syscall**（相对 `WP-09-fix2`）：`SYS_MEMINFO`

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
