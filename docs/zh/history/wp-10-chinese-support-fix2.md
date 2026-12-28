---
title: "WP-10-chinese_support-fix2 — 中文支持第二批修复：3 项报障根因处理"
---

# WP-10-chinese_support-fix2: 中文支持第二批修复：3 项报障根因处理

## 版本信息

| | |
|---|---|
| **Version** | `WP-10-chinese_support-fix2` |
| **Date** | 2026-10-17 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-chinese_support-fix2) |
| **Assets** | 3 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- 三条 TUI 会话泄漏路径闭合（tui 主应用 / tui-cn 启动器 / chinesetest）：退出后控制台状态恢复、`oc>` 提示符仍存活
- 串口 CSI 解码器会把孤立的 ESC 交付出去而不是吃掉（串口用户按一次 Esc，不用按两次）
- 硬件页真的能滚动；声音页的音量 +/- 真的会缩放播放（当没有硬件混音器认领该声卡时走软件衰减）
- `clock_24h` / `tz_offset` 偏好被真正消费；菜单接受真实鼠标事件；EXITED 状态诚实映射
- 中文对等：中文更新页跑真实 OTA 流程，时间页有偏好表单，监视器自动采样，进程页新增优先级 + 滚动 + kill 实时刷新，总览新增内存/块设备，窗口适配缩放
- 每个 CJK 字形都完整渲染：WIDE_CONT 单元格曾被背景色重绘，裁掉每个汉字的右半（已对字体点阵做像素级核验）
- CN 启动器的状态栏/表单已本地化（shell 层按设计保持英文）
- 恢复跳板现在是真正的 16 位 big-real-mode 代码（SeaBIOS 的 `farcall16big` 进入它；旧的 32 位代码在第一条指令就吃了 #UD 风暴）
- 完整恢复链重新武装：`core_timer_resume` 保留 10 ms 网络轮询（此前唤醒后网络是死的）、PCI 命令寄存器恢复、遗留 e1000 重放接线、UART RX 重新初始化
- `suspend_test` 只做只读探测（否则会把真实 S3 机器永久睡过去）
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-10-chinese_support-fix1`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

![WP_10_chinese_support_fix2 启动画面](./WP_10_chinese_support_fix2.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![WP_10_chinese_support_fix2-2 命令演示](./WP_10_chinese_support_fix2-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：53 个 `SYS_*` 定义；上一版 `WP-10-chinese_support-fix1` 为 53 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-10-chinese_support-fix1`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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
