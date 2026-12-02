---
title: wp10-wp08-shell-and-tools-completion-fix1-r2 — 重发：三处正确性修复
---

# wp10-wp08-shell-and-tools-completion-fix1-r2: 重发版 —— 三处修复换来 256 MiB 卷可挂载

&gt; **中文**：同名版本的重发。三处修复中，一处把内核堆池上限从 1 MiB 提到 4 MiB——这直接决定了 256 MiB 的 FAT32 卷能否挂载。

## 版本信息

| | |
|---|---|
| **Version** | `wp10-wp08-shell-and-tools-completion-fix1-r2` |
| **Date** | 2026-10-04 |
| **Release** | [该版本 r2](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp10-wp08-shell-and-tools-completion-fix1-r2) |
| **Assets** | 3（ISO + src zip + OTA 包） |
| **版本串** | 与首版相同（`WP-10-wp08_shell_and_tools_completion-fix1`） |
| **本版 syscall 数** | 46 个 `SYS_*` |

## 新增内容

重发版不新增功能，其"新增"是三处修复带来的能力解禁：

- **256 MiB 的 FAT32 卷可以挂载了**（`fs_mount_test` 4/4）。此前内核堆池上限 1 MiB，不足以支撑大卷的挂载元数据。
- **经外部 hub 的 USB 键盘可用了**（hub 端口热插拔枚举补齐）。

## 修复内容

| # | 修复 | 影响 |
|---|---|---|
| 1 | 内核堆池上限 1 MiB → **4 MiB** | 256 MiB FAT32 卷可挂载；`fs_mount_test` 4/4 |
| 2 | xHCI 的 Route String 与 Root Hub Port 编号按规范 6.2.5 修正，并补 hub 端口热插拔枚举 | 外部 hub 后的键盘键盘在 QEMU 中验证可用 |
| 3 | 一处帮助文本里的陈旧 `oc_` 前缀修正 | 文本一致性 |

**验证**：版本串与首版相同；172 条命令；24/24 端到端；0 错 0 警。正文给出三个资产的哈希前缀：ISO `770f1c57...`、src `c2df3fda...`、update `8e4a0f27...`（532,854 B）。

## 实机截图

![wp10_wp08_shell_and_tools_completion_fix1_r2 启动画面](./wp10_wp08_shell_and_tools_completion_fix1_r2.png)

*该版本在 QEMU 10.2.1 下的实际启动画面（由该 tag 源码构建）。*

![wp10_wp08_shell_and_tools_completion_fix1_r2 命令演示](./wp10_wp08_shell_and_tools_completion_fix1_r2-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **L1SVC**：该层尚不存在。
- **syscall**：46 个 `SYS_*`，与首版持平，本版未新增。
- 无新增内部接口：三处都是既有路径的修正。

## 打下的基础

**堆池上限从"硬编码常数"变成"需要按最坏用例反推的参数"** 这条经验，在本版第一次以具体数字出现（1 MiB → 4 MiB，为 256 MiB 卷服务）。同样的教训在 3.0.0 反复重现：

- 2.2.0 的内核线程栈从 6 页提到 10 页（测量得到的最深调用链 ~23.6 KB + IRQ 嵌套）；
- 3.0.0 regression-bisect 里 OCBL core 的 40960 B 硬编码上限导致安装盘写入被截断，改为向文件系统查询实际大小。

## 已知技术债务

- **版本串与首版完全相同**（正文明确："Same version string WP-10-wp08_shell_and_tools_completion-fix1"），两个 Release 只能靠 tag 名区分。这对 OTA 更新检查（按版本串或构建号比较）是不友好的——用户无法从横幅判断自己装的是首版还是 r2。
- 3 处修复中第 3 处（帮助文本前缀）属极轻微项，却与堆上限这样的关键修复并列在同一次重发里，说明当时缺少"按严重度分批"的发布节奏。
