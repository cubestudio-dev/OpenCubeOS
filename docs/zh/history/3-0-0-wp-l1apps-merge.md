---
title: "v3.0.0-WP-l1apps-merge — 应用合并：200+ 分散命令收拢为 8 个 mega-app"
---

# v3.0.0-WP-l1apps-merge: 应用合并：200+ 分散命令收拢为 8 个 mega-app

## 版本信息

| | |
|---|---|
| **Version** | `v3.0.0-WP-l1apps-merge` |
| **Date** | 2026-11-15 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-l1apps-merge) |
| **Assets** | 4 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 228 个 `L1SVC_*` 标识 |

## 新增内容

- `website/` 构建流水线恢复进仓库：`build.sh` + 从 pre-NAK 快照恢复的 VitePress 源，并更新到融合大应用时代（侧边栏：大应用页、含 app-anatomy / wizard-library / writing-apps 的 ring-3 应用指南、OCIRE 页、发布说明索引、292 命令标签；`ush>` 时代的描述）。
- **823 页（en + zh）**——百科式重写：四套文档系统从全仓扫描重建，零遗漏深度。新增：系统全景 / 完整目录树图 / 隐藏机制汇编 / 私有头文件；L1SVC 接口字典（全部 208 op）/ syscall 参考（54）/ 内核数据结构（逐字 C）/ 调用链 / 调试与崩溃手册 / 隐藏调试接口（93 个测试桩）/ 编写服务；构建参考 / 守护脚本 / CI 门禁 / 工具清单（117）/ 灾难恢复；296 命令功能字典（含隐藏参数标注）/ ush 参考 / 错误码（61 个 errno + panic）/ 全子系统报错库 / 静默失败。被取代的页面已删除；链接扫描：2678 个 md + 94704 条构建链接，0 断链。
- OTA 手册（en + zh）记录更新源/镜像（官方 + GitHub raw + jsDelivr、`config set update_url`）与 4 KiB 分块下载器（`DL_CHUNK` / `ota_update_download`）——比 RAM 大得多的包也能下载。
- 全文检索重新索引（CJK 感知分词器）并已验证。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP-07-ocire-loop-perfect`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

![v3_0_0_WP_l1apps_merge 启动画面](./v3_0_0_WP_l1apps_merge.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![v3_0_0_WP_l1apps_merge-2 命令演示](./v3_0_0_WP_l1apps_merge-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：54 个 `SYS_*` 定义；上一版 `v3.0.0-WP-07-ocire-loop-perfect` 为 54 个。
- **L1SVC**：20 个 `L1SVC_CAT_*` 类别 / 228 个 `L1SVC_*` 标识；上一版 `v3.0.0-WP-07-ocire-loop-perfect` 为 20 类 / 229 个。
- **本版移除的 L1SVC 标识**（相对 `v3.0.0-WP-07-ocire-loop-perfect`）：`L1SVC_PWR_SUSPEND`

**L1SVC 类别共 20 个**：`BLOCK`、`CAMERA`、`CRYPTO`、`DIAG`、`DISPLAY`、`FS`、`HEALTH`、`INPUT`、`KLOG`、`L1`、`NET`、`NIC`、`OCIRE`、`OTA`、`POWER`、`SND`、`TIME`、`TUI`、`USB`、`WATCHDOG`

**各前缀下的 op 数量**：`DIAG`=39、`BLK`=23、`NIC`=20、`DISP`=17、`SND`=17、`OTA`=16、`NET`=14、`CAM`=10、`TUI`=9、`USB`=9、`PWR`=8、`FS`=6、`TIME`=4、`HEALTH`=3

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

- 行数口径：全站历史页统一为 196,782 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。两者（或各版本之间）是同一时期并行推进的分支，发布先后不等于代码包含关系（原句中的规模差异数字已移除）。
- 该版确立的 20 类 / 228 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **284 个** ush 用户程序（`ocos/kernel/userprogs_data.h`，原始镜像合计 **883,544 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。

---

[← 返回历史大区索引](./index)
