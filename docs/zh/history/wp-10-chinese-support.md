---
title: "WP-10-chinese_support — 中文支持进入 L0：字形、输入法与中文 TUI 页面"
---

# WP-10-chinese_support: 中文支持进入 L0：字形、输入法与中文 TUI 页面

## 版本信息

| | |
|---|---|
| **Version** | `WP-10-chinese_support` |
| **Date** | 2026-10-16 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-chinese_support) |
| **Assets** | 2 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- 内嵌 GB2312 16x16 点阵字体：6763 个汉字（区 16-87，紧凑 216,416 B）+ 682 个符号（区 1-9，21,824 B），精确的 Unifont 矩形光栅化，区/Unicode 索引表双向可用。
- GB2312 + UTF-8 编解码：严格 RFC 3629 解码（拒绝过长编码/代理区/&gt;U+10FFFF/截断）、编码、经 Unicode 枢轴的批量转换、启发式检测。
- 可插拔字体注册表 + 混宽渲染器：控制台单元格仍是 8x16（一个 CJK 字形占两格），因此列数/行数/滚动/ASCII 输出都不变；原有的 `putc` 路径未改。
- UTF-8 感知的行编辑（字符边界 + 显示宽度重绘）、串口桥 8 位透传（+0x100 偏置）、UTF-8 感知的 `cat`。
- TUI 中文层 + 三个中文应用（硬件配置 / 无线 / 基于实时驱动数据的系统信息）+ 拼音输入法（3755 个一级汉字，396 个音节）。
- 9 条新命令（`chinese` `chinesetest` `font` `font-test` `encoding` `encoding-test` `ime` `ime-test` `tui-cn`），213 → 222，纯追加；L1 编号仍封顶在 1–138（34 个驱动 API 接口）。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-10-tui`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

![WP_10_chinese_support 启动画面](./WP_10_chinese_support.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![WP_10_chinese_support-2 命令演示](./WP_10_chinese_support-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：53 个 `SYS_*` 定义；上一版 `WP-10-tui` 为 53 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-10-tui`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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
