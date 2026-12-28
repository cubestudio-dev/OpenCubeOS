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
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 39 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- 新工具：`build_c_userprog.py` 把 C 用户 ELF 重新生成进 `userprogs_data.h`
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-09-fix2`。

## 修复内容

> 该 Release 的正文没有独立的"修复"小节；以下条目在正文中含明确的缺陷/回归标记，据此归入本节。
- BUG-013：`sshd` 的 exec 上限 256 → 1024 字节
- BUG-014：新增 `SYS_MEMINFO` syscall；ush 的 `free` 显示真实 PMM 统计（此前在 512 MiB 虚拟机上硬编码 128 MiB）
- BUG-015：键盘环形缓冲 128 → 1024（长粘贴行不再丢 ENTER 并卡住 shell）
- BUG-016：`mkfs.fat32` 的 FAT 大小按磁盘计算（`fsck`：`sectors_per_fat=504`、`free=64492/64496`——此前只覆盖 25%）
- BUG-017：`umount` 只关闭被卸载子树的 fd（此前关掉同一文件系统类型的全部 fd）
- BUG-018：`<` 重定向的有界拷贝（修复栈溢出）
- BUG-020：`run ush &` 现在是真正的后台执行（此前是死代码）
- BUG-021：`fsck` 回显真实设备并说明只支持 FAT32 的范围
- BUG-022：`wget` 的 TLS 缓冲 4 KiB → 16 KiB
- BUG-023：原子化控制台输出（日志不再按字符交错）
- BUG-024：ush 新增 `rmdir` 内建
- BUG-025：捕获溢出警告（此前静默）
- BUG-026/032/034：设计决策记录在 `KNOWN_ISSUES` 4.x
- BUG-019：非确定性的挂载问题登记为 **OPEN**（不打盲补丁）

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

- 行数口径：全站历史页统一为 196,521 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
