---
title: "v3.0.0-WP-tui-input-encoding-hardening — TUI 输入与编码加固"
---

# v3.0.0-WP-tui-input-encoding-hardening: TUI 输入与编码加固

## 版本信息

| | |
|---|---|
| **Version** | `v3.0.0-WP-tui-input-encoding-hardening` |
| **Date** | 2026-11-20 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-tui-input-encoding-hardening) |
| **Assets** | 3 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 241 个 `L1SVC_*` 标识 |

## 新增内容
- 八个遗留 TUI 子启动器（`tui-test`、`tui-hw`、`tui-net`、`tui-sysinfo`、`tui-time`、`tui-drv`、`tui-sys`、`tui-ext`）保持注册且可直接执行——只是**从列表里消失**：`help` / `help -a` 不再显示，桌面树丢掉 Extensions lab 镜像节点。口径：311 注册 / 292 列出 / 8 隐藏（展示门禁同时断言两个数字）。没有代码路径被删除；唯一事实源是 `l1_tui_entry_filter.c` 里的 `k_hidden[]` 表。
- ush 行编辑把每个按键事件当作一次单字节写入；粘贴或输入法提交的 CJK 字形会分 3–4 次到达，控制台每次独立解码。TTY 现在**跨 write 边界重组多字节序列**（`core_tty_utf8.c`）：接收与回显字节精确、`cat` 一个 UTF-8 文件返回确切序列、退格删掉**整个字符**（线上擦 2 格）、80 格换行绝不切开字形、前进按**字符**计。证据含 VLM 读的 VGA 截图与原始字节 hexdump。明确不在范围内（设计上未变）：输入法、locale 系统、文件名规范化。
- H2——El Torito 的启动盘号是固件选的（报告者的 VMware 传 `0x9F` 而非 `0xE0+`）：扫描从未看到启动 CD。现改为按 El Torito flavor 判定。
- H4——低 EBDA 机器的页表搬移目标指向跳板自己的地址，返回路径又硬编码 CR3。搬移目标改为单一事实源发布；强制构建矩阵证明新旧差异。
- 另加：CMOS 寄存器选择保持 NMI 掩码置位；UEFI getkey 接受 OVMF 的 ConIn 可能偷走的 CSI 方向键尾巴。
- `verify_presentation`：ALL CHECKS PASS（字典 311/292 口径、事实源、隐私、豁免）
- 空格矩阵（六路径）与 UTF-8 链（7/7）在最终树上重跑绿
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP08-driver-framework`。
## 修复内容
- **TUI 输入与编码加固**
  - 输入/编码/显示加固批次：五个用户上报的缺陷全部追到根因，每个都附复现证据，另有三条链路背后的全量排查。每处修法都遵循"标准纪律、不做按平台特判"的规则。
- **5. VMware 三重故障修复（五个发现，四个代码修复）**
  - H1——OCBL 的 64 位核心从不加载 IDT：它继承了固件的实模式 IVT 状态，在长模式下任何向量化都会被错误解码。现在 OCBL 自建 256 门表；实模式跳板在每个模式边界切换向量化纪律。用确定性方式在无 VMware 环境下证明：在纯 64 位 OCBL 代码的断点处锁存一个 NMI，修复前版本必死、修复后被吸收。
  - H3——状态监视器的 EBDA 守卫读的是 I/O 端口而不是 BDA 内存字，因此从未触发。改为读内存里的 BDA。
## 实机截图

![v3_0_0_WP_tui_input_encoding_hardening 启动画面](./v3_0_0_WP_tui_input_encoding_hardening.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![v3_0_0_WP_tui_input_encoding_hardening-2 命令演示](./v3_0_0_WP_tui_input_encoding_hardening-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：54 个 `SYS_*` 定义；上一版 `v3.0.0-WP08-driver-framework` 为 54 个。
- **L1SVC**：20 个 `L1SVC_CAT_*` 类别 / 241 个 `L1SVC_*` 标识；上一版 `v3.0.0-WP08-driver-framework` 为 20 类 / 241 个。
- 相对 `v3.0.0-WP08-driver-framework`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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

- 行数口径：全站历史页统一为 196,521 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版确立的 20 类 / 241 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **300 个** ush 用户程序（`ocos/kernel/userprogs_data.h`，原始镜像合计 **960,408 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。
- K-06：OCBL 菜单在 OVMF 引导服务存活期间无法从键盘驱动（没有输入源能投递；菜单在 10 秒倒计时后自动引导默认项）。BIOS flavor 的菜单完全可键盘操作。候选未来修法：基于 `WaitForEvent` 的菜单循环。
- K-01/K-02/K-03/K-05 沿袭不变（见 KNOWN_ISSUES）。

---

[← 返回历史大区索引](./index)
