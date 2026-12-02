---
title: WP-08a — 完整系统调用集（进程与 IPC）
---

# WP-08a：完整系统调用集（进程与 IPC）

&gt; **中文**：完整系统调用集（进程与 IPC）——项目的第一个公开 Release。

| | |
|---|---|
| **Version** | `WP-08a` |
| **Date** | 2026-09-26 |
| **Tag commit** | `aca166d` |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-08a |
| **截图** | 从 `WP-08a` tag 重建源码后的真实 QEMU 10.2.1 运行 |

WP-08a 是 Open Cube OS 的**第一个公开 Release**，也是第一个交付完整 POSIX 形态系统调用面的版本。此前的 WP-01 到 WP-07 都在没有公开发布的情况下开发；从这里开始，项目对外开放。

## 新增内容

- **完整的系统调用集（40 个调用）**：`fork`、`exec`、`wait`、`kill`、`signal`、
  `mmap`、`munmap`、`mprotect`、`brk`、`pipe`、`dup`、`dup2`、`sigaction`、
  `sigreturn`、`select`、`poll`、`chdir`、`getcwd`、`ioctl`、`getpid`、`getppid`、
  `exit`、`write`、`write_and_exit`、`open`、`close`、`stat`、`readdir`、`mkdir`、
  `rmdir`、`unlink`、`exit2`、`map_solib`、`read`、`write2`、`readline`、`getc`
- **8 个 L1 扩展接口（编号 33 至 40）**
- **7 个用户态测试程序**：`hello`、`fork_test`、`exec_test`、`pipe_test`、
  `signal_test`、`select_test`、`mmap_test`
- Apache 2.0 许可证
- 一套 12 项回归测试（由 `WP-08-final` 补全）

## 修复内容

WP-08a 的源码树被压进 WP-08b 的第 6 批 commit，因此该 tag 指向最早可得的那个 commit（`aca166d`），它同时携带 WP-08a 的状态**与** WP-08b 第 6 批的全部审计修复（P0/P1/P2/P3）。所以启动这个 tag 会报 `WP-08b ready`——这是预期行为，Release 正文中已有说明，不是版本错配。

## 实机截图

下面两张都是**从源码重建的 `WP-08a` tag**于 2026-11-30 在 QEMU 10.2.1 下启动的 `screendump` 截屏——不是用更新版本冒充。

![WP-08a 启动日志](./wp08a-boot.png)

*启动日志到达 `Open Cube OS WP-08b ready`，并给出 `oc>` 提示符。*

![WP-08a 完整命令集](./wp08a-cmd.png)

*WP-08a 构建上的 `help`：完整命令面，含文件系统工具（`mkfs.fat32`/`mkfs.exfat`/`mkfs.ext4`、`mount`、`fsck`）、网络工具（`ifconfig`、`ip`、`route`、`ping`、`netstat`、`dhcp`、`dns`、`wget`）与 `ls pci`。这就是从用户座位看过去的"完整系统调用集"。*

## 打下的基础

此处引入的系统调用 ABI 是今天 54 个系统调用的直系祖先。`fork`/`exec`/`wait` 三件套、信号模型（`sigaction` + `sigreturn`）以及 `map_solib` 动态链接钩子都延续到了当前代码树——后续包只做加宽，没有替换。

## 拓展接口

- **编号 33 至 40**（在 WP-01 至 WP-07 的 32 个之上新增 8 个 L1 扩展点）。

## 已知技术债务

- 该 tag 指向 squash 之后的 commit，因此检出 WP-08a 会显示 WP-08b 的版本串。要重建真正的 squash 前 WP-08a 树，需要原始 zip，而它已不再附在该 Release 上。
- `select`/`poll` 存在，但底层等待队列仍是简单的睡眠链表；没有 epoll 式可扩展多路复用。
- `map_solib` 只映射一个固定的共享库；通用 ELF `DT_NEEDED` 加载器要到很晚才出现。
- 无 SMP：每个系统调用都假设单 CPU。

---

[← 返回历史大区索引](./index)
