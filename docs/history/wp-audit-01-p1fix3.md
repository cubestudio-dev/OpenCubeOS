---
title: "wp-audit-01-p1fix3 — P1 审计收尾：剩余 31 项修复"
---

# wp-audit-01-p1fix3: P1 审计收尾：剩余 31 项修复

## 版本信息

| | |
|---|---|
| **Version** | `wp-audit-01-p1fix3` |
| **Date** | 2026-10-06 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp-audit-01-p1fix3) |
| **Assets** | 2 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 46 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- Highlights: A/B update targets the non-booted slot; OTA integer/stack hardening; constant-time EC scalar multiplication and modexp (timing side channels closed; NIST + truth-vector regression green); GPT/NVMe/ATA bounds; write-back cache no longer silently drops data; umount / is now protected with busy detection; sshd blocking accept is Ctrl+C-cancellable (0.1 s); scheduler 100 ms interactive ceiling under CPU load; a real modal vi (NORMAL/INSERT/:w/:q/:wq/:q!); NIC probe dead-code fixes, honest send failures, datasheet-correct ixgbe descriptors, rtl8169 TX EOR, bcm57xx TX reclaim + RX submission (code level per datasheet); virtio-snd capability parsing fixed; HDA volume actually works.
- Assets: opencube-wp-audit-01-p1fix3.iso (sha256 8fe3d496...), opencube-wp-audit-01-p1fix3-src.zip (sha256 fe2b45b4..., 2.7 MB). Apache 2.0.
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `wp-audit-01-p1fix2`。

## 修复内容

> 该 Release 的正文没有独立的"修复"小节；以下条目在正文中含明确的缺陷/回归标记，据此归入本节。
- Open Cube OS WP-AUDIT-01-p1fix3 — remaining 31 P1 audit fixes (BUG-0104..0135; BUG-0106 verified as already fixed by the p1fix2 PRNG rework).

## 实机截图

![wp_audit_01_p1fix3 启动画面](./wp_audit_01_p1fix3.png)

*该版本在 QEMU 10.2.1 下的实际启动画面（由该 tag 源码构建）。*

![wp_audit_01_p1fix3 命令演示](./wp_audit_01_p1fix3-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：46 个 `SYS_*` 定义；上一版 `wp-audit-01-p1fix2` 为 46 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `wp-audit-01-p1fix2`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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
