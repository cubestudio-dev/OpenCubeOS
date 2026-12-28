---
title: "WP-10-tui-qa — 统一 TUI 桌面全量 QA：22 项修复覆盖 9 组"
---

# WP-10-tui-qa: 统一 TUI 桌面全量 QA：22 项修复覆盖 9 组

## 版本信息

| | |
|---|---|
| **Version** | `WP-10-tui-qa` |
| **Date** | 2026-10-20 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-tui-qa) |
| **Assets** | 3 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容
- G version recompile trigger: version_gen.h regenerates on version change — incremental builds kept a stale release banner over new code
- H serial TUI input P2: the ESC-stash now flushes when the queue drains — after any Esc every subsequent plain key lagged one behind (reproduced live; tui-test 90→93)
- I Chinese-rendering screenshot gate: framebuffer pixel verification + zoomed crops + VLM-read of the glyphs
- Withdrawn: l1_wp8cd `kill 128+SIGKILL` (repo-wide exit-code convention, not a defect)
- Documented: wireless RX has no verifiable path under QEMU (KNOWN_ISSUES 15.10)
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-10-tui-unified`。
## 修复内容
- **Fixes (groups A–I)**
  - A LSI SCRIPTS buffer 16→32 dwords (P1: 56-byte overflow landed in g_exfat_dir_ops); inbound TCP SACK finally mapped into rtx_sacked; DHCP server-id captured from the lease; ACPI _PTS passes the real state + S3 resume replays _WAK; IR SIR defers to an active Bluetooth H4 on COM2
  - B mkfs.exfat sizes the FAT by fixed-point iteration (old 1-sector FAT overflowed into the cluster heap on 191-sector volumes); fs_exfat FAT bounds; fsck BPB==512 gate + honest FAIL/SCAN-INCOMPLETE/PASS verdicts; GPT fixture CRCs
  - C cn_add %-Ns width support; capacity carry at 1023.9→"1.1GiB"; test labels renumbered; the ~1400 lines of Chinese twin pages revived through language-aware dispatchers (desktop + tui-hw/net/sysinfo/drv + new Overview node); crash guard became a 4-deep stack
## 实机截图

以下两张均为 `WP-10-tui-qa` 自己的官方发布 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：从该版本 GitHub Release 下载官方发布 ISO，未使用其它版本画面冒充。

![WP-10-tui-qa 实机启动画面](./WP_10_tui_qa.png)

*WP-10-tui-qa 实机启动画面。*

![WP-10-tui-qa help 输出](./WP_10_tui_qa-2.png)

*WP-10-tui-qa 执行 help 后的输出。*

## 拓展接口

- **syscall**：53 个 `SYS_*` 定义；上一版 `WP-10-tui-unified` 为 53 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-10-tui-unified`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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

- H serial TUI input P2: the ESC-stash now flushes when the queue drains — after any Esc every subsequent plain key lagged one behind (reproduced live; tui-test 90→93)
- 行数口径：全站历史页统一为 196,521 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
