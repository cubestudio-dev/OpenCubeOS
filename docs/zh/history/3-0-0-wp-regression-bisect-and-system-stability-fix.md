---
title: "v3.0.0-WP-regression-bisect-and-system-stability-fix — 回归二分定位与系统稳定性修复"
---

# v3.0.0-WP-regression-bisect-and-system-stability-fix: 回归二分定位与系统稳定性修复

## 版本信息

| | |
|---|---|
| **Version** | `v3.0.0-WP-regression-bisect-and-system-stability-fix` |
| **Date** | 2026-11-29 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-regression-bisect-and-system-stability-fix) |
| **Assets** | 4 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 243 个 `L1SVC_*` 标识 |

## 新增内容

- `help` 与 `help -a` 大约每 10 次有 2 次在 `iretq` 处 `#GP` 崩溃，而 `uname -r`、`ls`、`help -w` 从不如此。它们是无唯一会分页的命令——在 `sys_read` 里阻塞等 PgDn。
- 阻塞点不在调度器、不在 TSS、也不在中断帧：拆开写让编译器能在两者之间放代码。`sti` 之后定时器 IRQ 可以抢占：调度器把任务换出再换回，`hlt` 就带着已被换掉的 syscall 栈上下文执行——这正是 `iretq` 处 `SS=0` / 野 `CS` 的故障形态。
- 合并成标准 idle 惯用法后：使能中断与睡眠成为一个原子步骤。实测：`help -a` 连跑 50 次，0 panic（验收标准只要求 20 次）。
- 一条值得记录的复盘：此前的 `PAGER=off` 实验全部无效。`sendkey P` 不打 shift，所以 `export PAGER=off` 被打成小写，变量从未被设置（`env` 转储显示 `=off`——空名字）。那些运行全都还走着分页路径。打成 `shift-p` 才是隔离出 `sys_read` 的关键。
- 修复前 —— 修复后
- `nic_svc_probe_all` —— 2055 ms —— **10 ms**
- `net_init` —— 2120 ms —— **31 ms**
- 启动到 `ush>` —— 6909 ms —— **1416 ms**
- 网站的 history 页现在覆盖整个项目——从 WP-01（2026-09-17）到本版的 **98 条**，每页十条分页，每条链接到自己的 GitHub Release。七个预发布包早于第一个 GitHub Release（2026-09-28），是从考古归档重建的：每个 ISO 在 QEMU 10.2.1 下启动并截图，每棵源码树与前驱做 diff。
- `CONTRIBUTING.md` 现在把历史面纳入每次发布，并立两条硬规则：**截图必须真实**、**历史不得编造**。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP-severe-fix-and-closure`。

## 修复内容

- **Open Cube OS 3.0.0-WP-regression-bisect-and-system-stability-fix**
  - 回归二分与系统稳定性包。两类缺陷在根因层闭合，一处硬编码上限被永久移除，项目历史第一次被完整记录。

## 实机截图

![v3_0_0_WP_regression_bisect_and_system_stability_fix 启动画面](./v3_0_0_WP_regression_bisect_and_system_stability_fix.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![v3_0_0_WP_regression_bisect_and_system_stability_fix-2 命令演示](./v3_0_0_WP_regression_bisect_and_system_stability_fix-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：54 个 `SYS_*` 定义；上一版 `v3.0.0-WP-severe-fix-and-closure` 为 54 个。
- **L1SVC**：20 个 `L1SVC_CAT_*` 类别 / 243 个 `L1SVC_*` 标识；上一版 `v3.0.0-WP-severe-fix-and-closure` 为 20 类 / 243 个。
- 相对 `v3.0.0-WP-severe-fix-and-closure`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

**L1SVC 类别共 20 个**：`BLOCK`、`CAMERA`、`CRYPTO`、`DIAG`、`DISPLAY`、`FS`、`HEALTH`、`INPUT`、`KLOG`、`L1`、`NET`、`NIC`、`OCIRE`、`OTA`、`POWER`、`SND`、`TIME`、`TUI`、`USB`、`WATCHDOG`

**各前缀下的 op 数量**：`DIAG`=51、`BLK`=23、`NIC`=20、`DISP`=19、`SND`=17、`OTA`=16、`NET`=14、`CAM`=10、`PWR`=9、`TUI`=9、`USB`=9、`FS`=6、`TIME`=4、`HEALTH`=3

**syscall 全量（54 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CHMOD`、`SYS_CHOWN`、`SYS_CLOSE`、`SYS_DUP`
- `SYS_DUP2`、`SYS_EXECVE`、`SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`
- `SYS_GETCWD`、`SYS_GETPID`、`SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_L1SVC`
- `SYS_LINK`、`SYS_MAP_SOLIB`、`SYS_MEMINFO`、`SYS_MKDIR`、`SYS_MMAP`、`SYS_MPROTECT`
- `SYS_MUNMAP`、`SYS_NETACCEPT`、`SYS_NETBIND`、`SYS_NETCLOSE`、`SYS_NETCMD`、`SYS_NETCONNECT`
- `SYS_NETRECV`、`SYS_NETSEND`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`、`SYS_PS`
- `SYS_READ`、`SYS_READDIR`、`SYS_READLINE`、`SYS_READLINK`、`SYS_RMDIR`、`SYS_SELECT`
- `SYS_SIGACTION`、`SYS_SIGNAL`、`SYS_SIGRETURN`、`SYS_SOCKET`、`SYS_STAT`、`SYS_SYMLINK`
- `SYS_UNLINK`、`SYS_UPTIME`、`SYS_WAIT4`、`SYS_WRITE`、`SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 行数口径：全站历史页统一为 196,521 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版确立的 20 类 / 243 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **294 个** ush 用户程序（`ocos/kernel/userprogs_data.h`，原始镜像合计 **947,632 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。
- Docs 中心新增 History 区，一个包一页：它新增了什么、修了什么、该 ISO 至少两张真实截图、它引入的扩展接口（按源码自己的编号）、以及已知技术债。

---

[← 返回历史大区索引](./index)
