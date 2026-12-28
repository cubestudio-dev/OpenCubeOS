---
title: "v3.0.0-WP-boot-stack-vmware-and-nak-rebase — 引导栈 VMware 兼容与 NAK 重基"
---

# v3.0.0-WP-boot-stack-vmware-and-nak-rebase: 引导栈 VMware 兼容与 NAK 重基

## 版本信息

| | |
|---|---|
| **Version** | `v3.0.0-WP-boot-stack-vmware-and-nak-rebase` |
| **Date** | 2026-11-23 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-boot-stack-vmware-and-nak-rebase) |
| **Assets** | 3 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 243 个 `L1SVC_*` 标识 |

## 新增内容
- 三版本考古（A = 最后的 GRUB，B = 首个 OCBL，C = 当前主干），并把寄存器/硬件移交对比报告入库（`evidence/wp-boot-stack-vmware-and-nak-rebase/handoff-compare-report.md`）：GRUB 隐式完成、而 OCBL/OCRMECL 没做的事。
- F2：COM1 SCR 探测（双图案写读回）——容忍 VMware 的串口行为差异
- F3：VGA 文本行 24 上的进度标记（R/B/F/A/G/P/I/L/M/S）——死点直接显示在面板上
- `ocrmecl/` 与 `ocbl/` 下 13 个文件按 `[大类]_[分类/作用]_[作用/无]` 纯改名（零业务逻辑变更；Makefile、链接脚本与文档引用同步；`boot_handoff.h` 契约不变）。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP-runtime-hardening-and-experience-rebase`。
## 修复内容
- **4.2 VMware 三重故障的结构性修复（F1–F4，禁补丁、禁特判）**
  - F1：串口轮询全链超时（OCRMECL stage1/core、OCBL stage1、`ocbl_serial`）——THR-empty 位卡住不再挂死引导
- **4.4 严格矩阵 + 回归 + 发版**
  - `make test-strict`（`-cpu qemu64,enforce -machine vmport=off -boot strict=on`）在最终发布字节上 BIOS + UEFI **双绿**；31/31 回归 + WP-08 门禁 43/43 + dhtest 5/5 + SSH E2E 5/5 + HTTPS E2E 8/8 + 可复现检查 PASS + 零警告构建；发版工程侧 live-caught 修复已申报（`monitor_screendump` 的 PPM 竞态、`qemu_shot_vnc` 的固件路径、build-511 钉住纪律）。
## 实机截图

![v3_0_0_WP_boot_stack_vmware_and_nak_rebase 启动画面](./v3_0_0_WP_boot_stack_vmware_and_nak_rebase.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![v3_0_0_WP_boot_stack_vmware_and_nak_rebase-2 命令演示](./v3_0_0_WP_boot_stack_vmware_and_nak_rebase-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：54 个 `SYS_*` 定义；上一版 `v3.0.0-WP-runtime-hardening-and-experience-rebase` 为 54 个。
- **L1SVC**：20 个 `L1SVC_CAT_*` 类别 / 243 个 `L1SVC_*` 标识；上一版 `v3.0.0-WP-runtime-hardening-and-experience-rebase` 为 20 类 / 243 个。
- 相对 `v3.0.0-WP-runtime-hardening-and-experience-rebase`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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

- 行数口径：全站历史页统一为 196,782 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版确立的 20 类 / 243 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **292 个** ush 用户程序（`ocos/kernel/userprogs_data.h`，原始镜像合计 **957,776 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。
- K-08（本包申报）：测试环境无法运行 VMware——F1–F4 是结构性修复，由严格矩阵证明；用户侧 VMware 复测是常设验收项（VGA 行 24 标记链会把残余死点暴露在面板上）
- 2.x GRUB 轨在 VMware 下的 FAT32 注册死点属内核设备探测层工作（未来工作包）
- EFI 链接的 ld RWX 段警告（wp06g1 起）与 `make test` 的 host 单测 K-01 沿袭申报
- K-01/K-02/K-03/K-05/K-06/K-07 沿袭不变（见 KNOWN_ISSUES）

---

[← 返回历史大区索引](./index)
