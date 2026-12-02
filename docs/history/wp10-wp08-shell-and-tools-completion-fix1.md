---
title: wp10-wp08-shell-and-tools-completion-fix1 — 双 shell 行编辑、完整工具集与 nano 式编辑器
---

# wp10-wp08-shell-and-tools-completion-fix1: WP-08 规格收口 —— 行编辑、真后端工具集、双编辑器

&gt; **中文**：补齐 WP-08 规格里欠的三块：两个 shell 的完整行编辑、ush 缺失的工具集（真内核后端、无 stub）、以及两个 shell 上的 nano 式编辑器。附带修掉两个隐蔽的内存破坏 bug。

## 版本信息

| | |
|---|---|
| **Version** | `wp10-wp08-shell-and-tools-completion-fix1` |
| **Date** | 2026-10-04 |
| **Release** | [该版本](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp10-wp08-shell-and-tools-completion-fix1) |
| **Assets** | 3（ISO + src zip + OTA 包） |
| **本版 syscall 数** | 46 个 `SYS_*` |

## 新增内容

**1. oc&gt; 行编辑（内核侧）**
- 上下键历史翻页（32 条，草稿保留）、左右/Home/End
- `Ctrl+A/E`（行首/行尾）、`Ctrl+U/K`（删至行首/行尾）、`Ctrl+W`（删词）
- Delete、`Ctrl+C` 取消（打印 `^C`）、Tab 补全 = 命令表 + VFS 路径

**2. ush 行编辑（ring 3）**
- 同样的键集，独立实现，跑在 `SYS_GETCH` 之上（不依赖内核头文件）

**3. ush 工具集补全（真后端）**
- `ln`（硬链接共享 ramfs inode，真 `nlink`）、`ln -s`（解析跟随，8 跳后 `ELOOP`）
- `chmod` / `chown`（VFS 节点 mode/uid/gid）
- `sed`（`s/old/new/g`、`-n Np`、`Nd`）、`awk`（`{print $N|NF|NR}`）
- `ping` / `wget` / `netstat` / `ifconfig` 经 `SYS_NETCMD` → `shell_execute_captured`（与 oc&gt; 同一条 WP-06 代码路径）
- `ps` / `top` / `kill` 经 `SYS_PS`（活的调度器任务表）、`du` 递归
- `stat` 与 `env`：WP-08 起就在 help 里列着，本版真正实现

**4. 编辑器（nano 式，两个 shell）**
- oc&gt;：`nano` / `vi` 命令（`shell/editor.c` 的 `editor_open/editor_save/editor_close`）
- ush：`nano` / `vi` 内建；WP-05 的 `edit` 行编辑器保持不变

**5. 扩展接口 130–138**
- `shell_lineedit_init/history_add/history_get/cursor_move/tab_complete/ctrlc`
- `editor_open/editor_save/editor_close`（见 `docs/EXTENSIONS_WP10-wp08fix1.md`）

## 修复内容

**两个隐蔽的内存破坏 bug 被修掉**（本批最实质的部分）：

1. **用户 BSS 清零走了虚拟地址**：旧代码对 `bss_start` 做 vaddr `memset`，当 `bss_start` 落在 `filesz` 所在的那一页里时，会**破坏内核镜像内存**，导致 `run ush` 时启动 `#UD`。修复：BSS 清零改走帧的物理地址。
2. **内核镜像超出 `0x400000` 恒等窗口**：用户地址空间要切分这个窗口，大缓冲被迫迁到 `kmalloc`，并在 `linker.ld` 里加 `ASSERT` 护栏。

其余修复：
- ush Tab 补全的 dirent 布局与内核对齐（64 字节名）
- OTA 版本缓冲加宽到 64 字节（42 字符的版本串装不进 `version[32]`；修后实测 `checkupdate` 报 "Current version is up to date."）

**验证**：24/24 端到端（`tools/wp10_wp08fix1_test.py`，真实按键）；0 错 0 警；SeaBIOS + OVMF 双启验证；QEMU 下经 dhcp + TLS 对 GitHub Pages 做实时更新检查；回归覆盖 WP-09/WP-10a/WP-10b/WP-10c/WP-10u/WP-10d 全套。

命令数：oc&gt; **172** 条（170 不变 + `nano` / `vi`）。

## 实机截图

![wp10_wp08_shell_and_tools_completion_fix1 启动画面](./wp10_wp08_shell_and_tools_completion_fix1.png)

*该版本在 QEMU 10.2.1 下的实际启动画面（由该 tag 源码构建）。*

![wp10_wp08_shell_and_tools_completion_fix1 命令演示](./wp10_wp08_shell_and_tools_completion_fix1-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **L1SVC**：该层尚不存在。
- **syscall 新增 7 个**（本 tag 树从 39 增至 46）：
  `SYS_CHMOD` `SYS_CHOWN` `SYS_LINK` `SYS_NETCMD` `SYS_PS` `SYS_READLINK` `SYS_SYMLINK`
- **L1 扩展接口新增 9 个（130–138）**：`shell_lineedit_*` 六个 + `editor_open/save/close` 三个。

`SYS_NETCMD` 值得单独记：它让 ring-3 的 `ping`/`wget`/`netstat`/`ifconfig` 复用内核同一条网络命令执行路径（`shell_execute_captured`），而不是在用户态重写一套——这是"ring 3 拿到服务、但不重复实现"的早期范例。

## 打下的基础

- **`SYS_NETCMD` 的"薄封装复用内核路径"模式**，是后来 `SYS_L1SVC`（2.0.0）的直接思想来源：用户态只发参数、内核侧拥有数据和渲染。
- **`SYS_PS` 暴露活的调度器任务表**，使 `ps`/`top`/`kill` 从"读静态表"变成"看真实进程"。
- **行编辑的键集约定**（32 条历史、Ctrl+A/E/U/K/W、Tab 补全）此后未变，一直沿用到 3.0.0 的 ush。

## 已知技术债务

- **`awk` 的解析器极简**：正文只列出 `{print $N|NF|NR}` 这一种模式。这个极简实现后来在 3.0.0 的 wp-fix-residual-defects 批次暴露了真实缺陷——`awk '{print}' /etc/motd` 会把文件路径误当 `/pat/` 过滤模式，导致整个 shell 挂死（awk 读 STDIN，ush 阻塞在 `wait4`）。
- **`stat` 与 `env` 曾在 help 里列了多批却未实现**："文档先于实现"是本版修掉的历史债，但说明此前的 help 清单不是从代码生成的，而是手写的。
