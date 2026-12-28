---
title: "v3.0.0-WP08-driver-framework — 驱动框架：元数据声明、依赖拓扑排序与热插拔"
---

# v3.0.0-WP08-driver-framework: 驱动框架：元数据声明、依赖拓扑排序与热插拔

## 版本信息

| | |
|---|---|
| **Version** | `v3.0.0-WP08-driver-framework` |
| **Date** | 2026-11-19 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP08-driver-framework) |
| **Assets** | 3 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 241 个 `L1SVC_*` 标识 |

## 新增内容

- `OC_DRIVER_INFO_DECL` + `.oc_drvi` linker section - metadata registration (core_drv_meta.h)
- `oc_devtree_*` - the device tree without ACPI: register/unregister/find/walkers (core_devtree.h)
- `oc_pm_notify` - driver-level power hooks, children-first suspend / reverse resume (core_pm_hook.h)
- `oc_hotplug_post/drain/subscribe` - IRQ-safe event queue with delivery stats (core_hotplug.h)
- `oc_drv_fail_note/count/at/clear` - failure isolation ledger (core_drv_isolation.h)
- `oc_drvfw_boot/bind/unbind/reload` - registry operations (core_drv_registry.h)
- `svc_diag_drvfw_dispatch` - the diag surface (services/diag)
- `l1_diag_drv_cmd/dev_cmd/...` - the shared ring-3 command layer (ocos/interface/l1_diag_cmds.h)
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP-fix-residual-defects`。

## 修复内容

> 该 Release 的正文没有独立的"修复"小节；以下条目在正文中含明确的缺陷/回归标记，据此归入本节。
- K-04 `pmmrace` can panic the kernel (pre-existing, root-caused; PMM IRQ-atomicity is a separate work package)

## 实机截图

以下两张均为 `v3.0.0-WP08-driver-framework` 自己的官方发布 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：从该版本 GitHub Release 下载官方发布 ISO，未使用其它版本画面冒充。

![v3.0.0-WP08-driver-framework 实机启动画面](./v3_0_0_WP08_driver_framework.png)

*v3.0.0-WP08-driver-framework 实机启动画面。*

![v3.0.0-WP08-driver-framework help 输出](./v3_0_0_WP08_driver_framework-2.png)

*v3.0.0-WP08-driver-framework 执行 help 后的输出。*

## 拓展接口

- **syscall**：54 个 `SYS_*` 定义；上一版 `v3.0.0-WP-fix-residual-defects` 为 54 个。
- **L1SVC**：20 个 `L1SVC_CAT_*` 类别 / 241 个 `L1SVC_*` 标识；上一版 `v3.0.0-WP-fix-residual-defects` 为 20 类 / 229 个。
- **本版新增 L1SVC 标识**（相对 `v3.0.0-WP-fix-residual-defects`）：`L1SVC_DIAG_DEV_DEBUG`、`L1SVC_DIAG_DEV_INFO`、`L1SVC_DIAG_DEV_LIST`、`L1SVC_DIAG_DEV_TREE`、`L1SVC_DIAG_DRV_BIND`、`L1SVC_DIAG_DRV_DEBUG`、`L1SVC_DIAG_DRV_FAILED`、`L1SVC_DIAG_DRV_INFO`、`L1SVC_DIAG_DRV_LIST`、`L1SVC_DIAG_DRV_ORDER`、`L1SVC_DIAG_DRV_RELOAD`、`L1SVC_DIAG_DRV_UNBIND`

**L1SVC 类别共 20 个**：`BLOCK`、`CAMERA`、`CRYPTO`、`DIAG`、`DISPLAY`、`FS`、`HEALTH`、`INPUT`、`KLOG`、`L1`、`NET`、`NIC`、`OCIRE`、`OTA`、`POWER`、`SND`、`TIME`、`TUI`、`USB`、`WATCHDOG`

**各前缀下的 op 数量**：`DIAG`=51、`BLK`=23、`NIC`=20、`DISP`=17、`SND`=17、`OTA`=16、`NET`=14、`CAM`=10、`PWR`=9、`TUI`=9、`USB`=9、`FS`=6、`TIME`=4、`HEALTH`=3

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

- 行数口径：全站历史页统一为 196,782 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版确立的 20 类 / 241 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **300 个** ush 用户程序（`ocos/kernel/userprogs_data.h`，原始镜像合计 **960,408 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。
- K-04 `pmmrace` can panic the kernel (pre-existing, root-caused; PMM IRQ-atomicity is a separate work package)
- K-05 a fresh clone can rotate the OCIRE key; the anchored keypair's private half is lost with the original build host - no release asset depends on it, the next `gen` rotation re-anchors

---

[← 返回历史大区索引](./index)
