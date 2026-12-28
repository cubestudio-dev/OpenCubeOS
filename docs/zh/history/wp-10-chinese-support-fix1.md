---
title: "WP-10-chinese_support-fix1 — 中文支持第一批修复：8 项用户报障逐项根因处理"
---

# WP-10-chinese_support-fix1: 中文支持第一批修复：8 项用户报障逐项根因处理

## 版本信息

| | |
|---|---|
| **Version** | `WP-10-chinese_support-fix1` |
| **Date** | 2026-10-16 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-chinese_support-fix1) |
| **Assets** | 3 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 53 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- 16 槽窗口池从不释放槽（`tui_window_free` 只把 id 标成 -1），所以约 8 次页面访问后每个 `tui_window_new` 都返回 NULL，应用跌回 shell，TUI 再也起不来。出货的 chinese_support ISO 实测 8/12 轮进/出后就渲染不出来、会话死亡。现在槽会复用，且 `tui_init`/`tui_shutdown` 重置窗口池（`tui_windows_reset`）、文本层缓存（`tui_text_reset`）与 CSI 解码器 + 鼠标状态（`tui_input_reset`）；`tui-cn` 补上了五个英文命令早已具备的对称 `tui_shutdown()`。
- 中文 WiFi SSID 字段改用直接 ASCII 编辑器（拼音编辑器会把每个小写字母变成组句缓冲——连 "home" 都打不出来）。
- 新增全屏拼音组句板作为 `tui-cn` 启动器的第 4 个入口：输入字母、数字 1-9 选、空格 = 首候选、Enter 提交到面板、Esc 退出。
- `ime -i` 打开真正的交互式控制台组句行（旧的 `ime` 命令只是打印了不存在的交互流程的用法）。
- 中文蓝牙页新增 S/P/U/V（真实 HCI 查询 / 连接 / 断开 / 远端名称）；中文硬件页新增 S/L（配置保存/加载）。
- WiFi 连接流程在底行编辑器询问 SSID（Enter = 首个扫描结果，Esc = 取消），而不是静默连到扫描结果 0。
- 系统信息里的更新页跑真实的 check → download → SHA256 校验 → install → set-boot 流程，走与 `update` 命令相同的 OTA API。
- `ota_update.h`：源码 zip 构建（无 `.git`）下 `OC_RELEASE_VERSION` 的回退值不再报八个工作包之前的 "WP-10u"。
- 构建 0 错 0 警——OK（`-Werror`）
- 中文 E2E——17/17 BIOS + 17/17 UEFI
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `WP-10-chinese_support`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

![WP_10_chinese_support_fix1 启动画面](./WP_10_chinese_support_fix1.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![WP_10_chinese_support_fix1-2 命令演示](./WP_10_chinese_support_fix1-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：53 个 `SYS_*` 定义；上一版 `WP-10-chinese_support` 为 53 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-10-chinese_support`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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

- 行数口径：全站历史页统一为 196,782 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
