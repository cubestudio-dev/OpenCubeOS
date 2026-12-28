---
title: "v3.0.0-WP-fix-critical-security — 安全与关键修复批次：40 项 P0/P1 缺陷闭合"
---

# v3.0.0-WP-fix-critical-security: 安全与关键修复批次：40 项 P0/P1 缺陷闭合

## 版本信息

| | |
|---|---|
| **Version** | `v3.0.0-WP-fix-critical-security` |
| **Date** | 2026-11-13 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-fix-critical-security) |
| **Assets** | 4 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 228 个 `L1SVC_*` 标识 |

## 新增内容
- ush/应用：#31/#32/#33 三处栈溢出（全部有界；600 字符别名在基线上会崩，现在干净）、#34 编辑器拒绝保存被截断的缓冲、#35 `write` 真正写入、#36 cp/mv 同文件保护。
- 文档/网站：#90/#91/#92/#99/#102/#104/#107 版本与资产对齐（发布说明中的 SHA256 表）。
- 冻结/GUI/安装器：#109/#112 两个根机制闭合（抢占生效、CPU 告警触发、看门狗 KILL 触发）、#110/#130 `sys_write2` 的 UTF-8、#111 编辑器退出清屏、#113 OCSE GUI 点击按下沿锁存（经 QMP 证明**真实 PS/2 点击**）、#129 config 方言（别名 + 双写）、#143/#144/#145 OCSE 分区/向导安全。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `wp-02-ocbl`。
## 修复内容
- **安全与关键修复批次（40 项 P0/P1 缺陷闭合）**
  - P0 审计项 001：ring-3 用户指针校验栅栏（窗口边界 + USER 位页遍历 + 私有 `PDPT[1..3]`）。修复前，一个由 brk 切分出的 supervisor 邻近页会经 `sys_write` 把内核堆字节泄漏到控制台；修复后所有探针返回 -1（新增 `p0leak` 回归探针）。
  - 内核核心：#3 `task_states` 标志恢复、#4 kthread 守护页（强制切分 + 失败即报；`crashtest ovf` 现在干净 panic）、#5 `sys_kill` 回收竞态（12/12 杀/叉压力轮）、#6 exec 失败的地址空间泄漏、#7 execve 双缓冲 + 动态 `PT_INTERP` 支持（dyn_hello/so_test/dlsym_test/pie_test/reloc_test 现在真正能跑）。
  - 网络：#21 TLS 未锚定链**默认拒绝**（`config set tls.insecure 1` 选择加入——HTTPS E2E 8/8）、#22 DNS 随机 txid + 完整响应校验（投毒自测 4/4）、#24 关中断下 RTO 与 ARP 的死锁（延迟 + 异步请求）、#142 MSS&gt;1480 的静默丢数据、#20 AML OpRegion 边界。
## 实机截图

![v3_0_0_WP_fix_critical_security 启动画面](./v3_0_0_WP_fix_critical_security.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![v3_0_0_WP_fix_critical_security-2 命令演示](./v3_0_0_WP_fix_critical_security-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：54 个 `SYS_*` 定义；上一版 `wp-02-ocbl` 为 54 个。
- **L1SVC**：20 个 `L1SVC_CAT_*` 类别 / 228 个 `L1SVC_*` 标识；上一版 `wp-02-ocbl` 为 20 类 / 228 个。
- 相对 `wp-02-ocbl`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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

- 行数口径：全站历史页统一为 196,782 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版确立的 20 类 / 228 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **276 个** ush 用户程序（`archive/v3.0.0/L0/core/userprogs_data.h`，原始镜像合计 **792,024 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。

---

[← 返回历史大区索引](./index)
