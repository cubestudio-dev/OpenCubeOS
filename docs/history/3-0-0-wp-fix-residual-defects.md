---
title: "v3.0.0-WP-fix-residual-defects — 残余缺陷收口：以真实故障复现为驱动的修复"
---

# v3.0.0-WP-fix-residual-defects: 残余缺陷收口：以真实故障复现为驱动的修复

## 版本信息

| | |
|---|---|
| **Version** | `v3.0.0-WP-fix-residual-defects` |
| **Date** | 2026-11-18 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-fix-residual-defects) |
| **Assets** | 3 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 229 个 `L1SVC_*` 标识 |

## 新增内容

- Kernel build stamp: 471 (above the shipping 458, so the numeric remote&gt;local OTA rule offers the update)
- CI: build workflow run #154 green (zero-warning gate)
- Site: ocos.cubestudio.cn updated (OTA manifest build 471)
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP-l1apps-merge`。

## 修复内容

- **What this release fixes**
  - Three residual defects, each root-caused with live proof on QEMU (evidence/fix-residual-defects/ in the repo)
- **Regression**
  - 31/31 regression, SSH E2E 5/5, HTTPS E2E 8/8, dhtest full pass, BIOS + UEFI boot gates - all on the release build (evidence/fix-residual-defects/).

## 实机截图

以下两张均为 `v3.0.0-WP-fix-residual-defects` 自己的 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：本地构建该 tag 的源码并打包为 BIOS ISO，未使用其它版本画面冒充。

![v3.0.0-WP-fix-residual-defects 实机启动画面](./v3_0_0_WP_fix_residual_defects.png)

*v3.0.0-WP-fix-residual-defects 实机启动画面。*

![v3.0.0-WP-fix-residual-defects help 输出](./v3_0_0_WP_fix_residual_defects-2.png)

*v3.0.0-WP-fix-residual-defects 执行 help 后的输出。*

## 拓展接口

- **syscall**：54 个 `SYS_*` 定义；上一版 `v3.0.0-WP-l1apps-merge` 为 54 个。
- **L1SVC**：20 个 `L1SVC_CAT_*` 类别 / 229 个 `L1SVC_*` 标识；上一版 `v3.0.0-WP-l1apps-merge` 为 20 类 / 228 个。
- **本版新增 L1SVC 标识**（相对 `v3.0.0-WP-l1apps-merge`）：`L1SVC_PWR_SUSPEND`

**L1SVC 类别共 20 个**：`BLOCK`、`CAMERA`、`CRYPTO`、`DIAG`、`DISPLAY`、`FS`、`HEALTH`、`INPUT`、`KLOG`、`L1`、`NET`、`NIC`、`OCIRE`、`OTA`、`POWER`、`SND`、`TIME`、`TUI`、`USB`、`WATCHDOG`

**各前缀下的 op 数量**：`DIAG`=39、`BLK`=23、`NIC`=20、`DISP`=17、`SND`=17、`OTA`=16、`NET`=14、`CAM`=10、`PWR`=9、`TUI`=9、`USB`=9、`FS`=6、`TIME`=4、`HEALTH`=3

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
- 该版确立的 20 类 / 229 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **284 个** ush 用户程序（`ocos/kernel/userprogs_data.h`，原始镜像合计 **883,576 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。

---

[← 返回历史大区索引](./index)
