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

- `help` and `help -a` crashed with `#GP` at `iretq` roughly 2 times in 10, while `uname -r`, `ls` and `help -w` never did. They are the only commands that page — they block in `sys_read` waiting for PgDn.
- The blocker was not the scheduler, the TSS or the interrupt frame: Splitting them lets the compiler place code between them. After `sti` the timer IRQ can preempt: the scheduler switches the task out and back, and `hlt` then runs with the syscall's stack context already swapped underneath it — which is exactly the `SS=0` / wild `CS` fault at `iretq`.
- Fused into the standard idle idiom: Enabling interrupts and sleeping become one atomic step. Measured: `help -a` 50 consecutive runs, 0 panics (the criterion asked for 20).
- A note worth recording: the earlier `PAGER=off` experiments were invalid. `sendkey P` does not shift, so `export PAGER=off` was typed as lowercase and the variable was never set (the `env` dump showed `=off` — empty name). Every one of those runs still took the paging path. Typing it as `shift-p` is what isolated `sys_read` in the first place.
- before — after
- `nic_svc_probe_all` — 2055 ms — **10 ms**
- `net_init` — 2120 ms — **31 ms**
- boot to `ush>` — 6909 ms — **1416 ms**
- The website's history page now covers the entire project — 98 entries from WP-01 (2026-09-17) to this release — paginated ten per page, each linking to its own GitHub Release. The seven pre-release packages predate the first GitHub Release (2026-09-28) and were reconstructed from the archaeology archive: each ISO booted under QEMU 10.2.1 and screenshotted, each source tree diffed against its predecessor.
- `CONTRIBUTING.md` now makes the history surfaces part of every release, with two hard rules: screenshots must be real, and history may never be invented.
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP-severe-fix-and-closure`。

## 修复内容

- **Open Cube OS 3.0.0-WP-regression-bisect-and-system-stability-fix**
  - The regression bisect and system stability package. Two defect classes closed at root cause, one hardcoded limit removed for good, and the full project history finally documented.

## 实机截图

下图是 `v3.0.0-WP-regression-bisect-and-system-stability-fix` 自己的 ISO 在 QEMU 下的真实截屏，未使用其它版本画面冒充。

该版本**能正常启动到 ring-3 的 `ush>` 提示符**（第一张图含完整自检序列与 banner）；随后在本机 QEMU 10.2.1 下触发已知的内核栈溢出 `#DF`（见 KNOWN_ISSUES），因此 `help` 没能输出，第二张是同一屏的再次抓取。这点如实记录，不拿别的版本画面替代。

![v3.0.0-WP-regression-bisect-and-system-stability-fix 实机启动画面](./v3_0_0_WP_regression_bisect_and_system_stability_fix.png)

*v3.0.0-WP-regression-bisect-and-system-stability-fix 实机画面：完整自检 + `ush>` 提示符（banner `3.0.0-WP-regression-bisect-and-system-st`）。*

![v3.0.0-WP-regression-bisect-and-system-stability-fix 第二次屏摄](./v3_0_0_WP_regression_bisect_and_system_stability_fix-2.png)

*v3.0.0-WP-regression-bisect-and-system-stability-fix 同一屏的第二次抓取（随后触发 #DF 并 halt，故无 help 输出）。*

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
- The Docs center gains a History section with a page per package: what it added, what it fixed, at least two real screenshots of that exact ISO, the extension interfaces it introduced (numbered as the source numbers them), and its known technical debt.

---

[← 返回历史大区索引](./index)
