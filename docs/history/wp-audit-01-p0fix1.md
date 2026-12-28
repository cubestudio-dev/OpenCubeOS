---
title: "wp-audit-01-p0fix1 — 全量审计前 20 项 P0 修复（BUG-0001..0020）"
---

# wp-audit-01-p0fix1: 全量审计前 20 项 P0 修复（BUG-0001..0020）

## 版本信息

| | |
|---|---|
| **Version** | `wp-audit-01-p0fix1` |
| **Date** | 2026-10-05 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp-audit-01-p0fix1) |
| **Assets** | 3 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 46 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- Assets: - opencube-wp-audit-01-p0fix1.iso sha256 7427ccda1e2c0ee0197030be461efdfa317ef43238cef5d0550ea1b7317076cb - opencube-wp-audit-01-p0fix1-src.zip sha256 c3086997f984c0cae2e9ab8ecd1d9a03559e3af55045c5fe86f3ceeb10336250
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-10d`。

## 修复内容

> 该 Release 的正文没有独立的"修复"小节；以下条目在正文中含明确的缺陷/回归标记，据此归入本节。
- WP-AUDIT-01-p0fix1: fixes the first 20 P0 findings of the WP-AUDIT-01 full audit (BUG-0001..BUG-0020, in report order).
- Fixed: VFS mount-message stack overflow; mount-point rmdir/unlink/umount protection (KNOWN_ISSUES BUG-019 root cause); ext4 zero group-size #DE halt; FAT32 BPB + cluster bounds; tcptest 33KB boot-stack overflow (RUN-01, 100% crash); kthread stacks 1-&gt;4 pages; SSH client pre-auth overflows (packet cap, banner, name-list, negative lengths, exchange hash, encrypted receive); sshd pre-auth overflows (receive page, e_len, name-list, hash input, four-buffer guard, USERAUTH negatives, CHANNEL_OPEN_FAILURE buffer).

## 实机截图

以下两张均为 `wp-audit-01-p0fix1` 自己的官方发布 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：从该版本 GitHub Release 下载官方发布 ISO，未使用其它版本画面冒充。

![wp-audit-01-p0fix1 实机启动画面](./wp_audit_01_p0fix1.png)

*wp-audit-01-p0fix1 实机启动画面。*

![wp-audit-01-p0fix1 help 输出](./wp_audit_01_p0fix1-2.png)

*wp-audit-01-p0fix1 执行 help 后的输出。*

## 拓展接口

- **syscall**：46 个 `SYS_*` 定义；上一版 `WP-10d` 为 39 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- **本版新增 syscall**（相对 `WP-10d`）：`SYS_CHMOD`、`SYS_CHOWN`、`SYS_LINK`、`SYS_NETCMD`、`SYS_PS`、`SYS_READLINK`、`SYS_SYMLINK`

**syscall 全量（46 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CHMOD`、`SYS_CHOWN`、`SYS_CLOSE`、`SYS_DUP`
- `SYS_DUP2`、`SYS_EXECVE`、`SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`
- `SYS_GETCWD`、`SYS_GETPID`、`SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_LINK`
- `SYS_MAP_SOLIB`、`SYS_MEMINFO`、`SYS_MKDIR`、`SYS_MMAP`、`SYS_MPROTECT`、`SYS_MUNMAP`
- `SYS_NETCMD`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`、`SYS_PS`、`SYS_READ`
- `SYS_READDIR`、`SYS_READLINE`、`SYS_READLINK`、`SYS_RMDIR`、`SYS_SELECT`、`SYS_SIGACTION`
- `SYS_SIGNAL`、`SYS_SIGRETURN`、`SYS_STAT`、`SYS_SYMLINK`、`SYS_UNLINK`、`SYS_UPTIME`
- `SYS_WAIT4`、`SYS_WRITE`、`SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 行数口径：全站历史页统一为 196,782 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
