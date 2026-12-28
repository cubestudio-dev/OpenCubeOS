---
title: "WP-09-progress — WP-09 中期进度：TCP/TLS/加密 5/8 落地"
---

# WP-09-progress: WP-09 中期进度：TCP/TLS/加密 5/8 落地

## 版本信息

| | |
|---|---|
| **Version** | `WP-09-progress` |
| **Date** | 2026-09-28 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-progress) |
| **Assets** | 1 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 38 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- WP-09 进行中：8 项功能里已实现 5 项并通过 QEMU 测试。TLS/加密代码也已落地（握手进行中）。
- TCP 可靠性——RTO、快速重传、拥塞控制（类 Reno）、滑动窗口
- TCP 选项——MSS、SACK-Permitted、Window Scale、Timestamps
- 路由表——add/del/list/lookup + ARP 刷新（`route` / `arp` shell 命令）
- DNS CNAME + AAAA——扩展的 `dns` shell 命令
- 防火墙（netfilter）——基于钩子的包过滤器（`firewall` shell 命令）
- SSH 客户端+服务端——**尚未实现**。
- `05ca2df` WP-09：TLS 1.2 + HTTPS 支持（代码可编译，握手进行中）
- `52797aa` WP-09：`crypto.c`——AES-128-CTR + SHA-256 + HMAC + HKDF + DH 模幂
- `8b80960` WP-09：全部 5 项功能的 shell 命令 + 经 QEMU 测试的实际输出
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-08-p7`。

## 修复内容

- **回归**
  - 12/12 PASS（8 个用户程序 + heaptest + p3_test + crashlog + l1test），相对 WP-08-final 零回归。

## 实机截图

以下两张均为 `WP-09-progress` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-09-progress 实机画面一](./WP_09_progress.png)

*WP-09-progress 实机运行画面（其一）。*

![WP-09-progress 实机画面二](./WP_09_progress-2.png)

*WP-09-progress 实机运行画面（其二）。*

## 拓展接口

- **syscall**：38 个 `SYS_*` 定义；上一版 `WP-08-p7` 为 38 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-08-p7`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

**syscall 全量（38 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CLOSE`、`SYS_DUP`、`SYS_DUP2`、`SYS_EXECVE`
- `SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`、`SYS_GETCWD`、`SYS_GETPID`
- `SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_MAP_SOLIB`、`SYS_MKDIR`、`SYS_MMAP`
- `SYS_MPROTECT`、`SYS_MUNMAP`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`、`SYS_READ`
- `SYS_READDIR`、`SYS_READLINE`、`SYS_RMDIR`、`SYS_SELECT`、`SYS_SIGACTION`、`SYS_SIGNAL`
- `SYS_SIGRETURN`、`SYS_STAT`、`SYS_UNLINK`、`SYS_UPTIME`、`SYS_WAIT4`、`SYS_WRITE`
- `SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 行数口径：全站历史页统一为 196,782 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- SSH 客户端+服务端——**尚未实现**。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
