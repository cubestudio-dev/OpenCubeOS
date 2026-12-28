---
title: "WP-10-AUDIT_P2-fix2 — P2 审计第二批：修复项与嵌入链同步"
---

# WP-10-AUDIT_P2-fix2: P2 审计第二批：修复项与嵌入链同步

## 版本信息

| | |
|---|---|
| **Version** | `WP-10-AUDIT_P2-fix2` |
| **Date** | 2026-10-08 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-AUDIT_P2-fix2) |
| **Assets** | 2 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 46 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- Scope: fs (FAT32/exFAT/ext4, 12), net_core/tcp_cc (13), ld_so (4), ssh/sshd (10), tls (8), shell (6). Findings: git-describe version baked into the banner, CLOSE_WAIT close_notify with two-sided HTTPS E2E assertions, INTERFACES.md 176, docs/verification/ public sync rule. Embed chain: make userprogs + make userprogs-check (wired into make dist).
- Verification: build 0E0W (-Wall -Wextra -Werror); dhtest 5/5; cryptotest 3/3; fstest ALL PASS; boot banner + uname + 12+8 user programs; SSH matrix 5/5 ALL PASS (paramiko&lt;-&gt;sshd password/publickey, ssh-&gt;paramiko password/publickey/legacy); HTTPS E2E with a real OpenSSL peer + CLOSE_NOTIFY_ASSERT PASS + premature-EOF no-hang; mkfs confirm gate dual-sided; help Total: 176 commands.
- Stats: 176 commands (the source-line figure this Release body carried was counted with the old caliber, generated data blocks included, and has been removed; every history page states the same site-wide figure, 196,782 lines / 898 files). ISO sha256: 83d97ec3a610b708b2e25732b0867b54111df79179b028213ee43ade0f4ce998 SRC zip sha256: c76e5d9cf476980e4bf59c215ca9aebbf77149512d6fecf14828b1c994d4d6c5
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `wp-audit-01-p1fix4`。

## 修复内容

> 该 Release 的正文没有独立的"修复"小节；以下条目在正文中含明确的缺陷/回归标记，据此归入本节。
- P2 batch 2: all 53 fixes (BUG-0189..BUG-0241) + the four findings + the embed-chain Makefile rules + the net_ssh.c header rewrite + the command recount (176).

## 实机截图

以下两张均为 `WP-10-AUDIT_P2-fix2` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-10-AUDIT_P2-fix2 实机画面一](./WP_10_AUDIT_P2_fix2.png)

*WP-10-AUDIT_P2-fix2 实机运行画面（其一）。*

![WP-10-AUDIT_P2-fix2 实机画面二](./WP_10_AUDIT_P2_fix2-2.png)

*WP-10-AUDIT_P2-fix2 实机运行画面（其二）。*

## 拓展接口

- **syscall**：46 个 `SYS_*` 定义；上一版 `wp-audit-01-p1fix4` 为 46 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `wp-audit-01-p1fix4`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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
