---
title: "v3.0.0-WP-severe-fix-and-closure — 兼容修复与版本回滚包：五项现场严重缺陷闭合"
---

# v3.0.0-WP-severe-fix-and-closure: 兼容修复与版本回滚包：五项现场严重缺陷闭合

## 版本信息

| | |
|---|---|
| **Version** | `v3.0.0-WP-severe-fix-and-closure` |
| **Date** | 2026-11-28 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-severe-fix-and-closure) |
| **Assets** | 4 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 243 个 `L1SVC_*` 标识 |

## 新增内容
- **AML Alias / 未初始化 dst**：`aml_store_value()` 把未初始化的栈上 `acpi_value_t` 传给 `aml_val_copy()`，后者第一步就是 `aml_val_clear(dst)` → 对栈垃圾执行 `kfree()`。这正是 kmain 第 1 阶段之后的 `#GP`。
- `sys_execve` 的 bss 循环只信裸 PRESENT 位：切分 2 MiB 内核恒等 PDE 会装出 PRESENT 但 SUPERVISOR 的子 PTE，于是"已映射"对用户态永远碰不到的页也回答是；循环跳过真实帧，第一次用户写就缺页。这杀掉了 `run reloc_test` 于 `ld.so+0xDD3`（`R_X86_64_COPY` 写进 bss 槽）。两条循环现在都要求 USER+WRITE。
- **内嵌 solib 的 VMA 转换**（wp8b 加载器）：扁平拷贝的 `.so` 其 RW 段 `p_offset≠p_vaddr`，查表偏 `0x1000`，`.data` 符号被拒。自检还读了陈旧硬编码偏移（`0x250`/`0x298` vs 真实 `0x2c0`/`0x308`）。`l1test` 现在 **14/14**。
- 内核侧计数器：DHCP 成功（`10.0.2.15/24`，网关 `10.0.2.2`，DNS `10.0.2.3`）、ARP 回复=1 且网关已缓存、ICMP 4/4、`TCP connections: 1`、TX/RX 递增、驱动 TX 错误 0。
- `l1_api_surface.h`、`l1_api_syscall.h`、`l1_svc_ops.h`、`l1_fs_api.h`、`l1_i18n_api.h`、`l1_i18n_res.h`、`l1_wizard_api.h`、`l1_editor_core.h`、`l1_diag_cmds.h`、`l1_crt_entry.asm`（其中 9 个经 `git mv`）。269 处 include 站点重写，引用计数与改名前的测量字节一致（256/221/16/10/9/4/3/1）；从 `ocos/l1apps` 出发**零** `ocos/{services,drivers,kernel}/…` 路径可达。
- `tools/build_release.sh` 发布的构建号比它描述的内核低 21（用了裸 `rev-list --count` 而非 count+offset）。因为更新检查按构建号数值比较，一个发布可能对正在运行它的机器看起来像"降级"。脚本现在从 `Makefile` 读偏移；构建 = **532**。
- OCSE 安装器内核在 gcc 15 下编译不过（合法 16 字符表触发 `-Werror=unterminated-string-initialization`）。经授权的 vendored-edit 通道做一字节加宽。
- `/NOSPLASH.TXT` 诊断开关死了两次：探针在监视器标志未稳定时提前返回，还要求读一个 1 字节标记而该舞台是空的。开着 splash 时，`boot complete ... OK` 与 `exception self-test: 3/3` 从未到达串口。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP-boot-stack-vmware-and-nak-rebase`。
## 修复内容
- **修好引导后暴露的缺陷**
- **同时修复**
  - 测试工具可移植性：37 个脚本假设 `OC_TOOLS` 是 `dpkg -x` 解包根，在系统安装下会拼出 `/usr/usr/bin/...`，于是每个门禁都以 "command not found" 失败。`qemu_runner.py`、`run_fix4_regression.py`、`run_fix4_https_e2e.py`、`ssh_g11a_e2e.py` 与 `test_strict.sh` 现在能识别布局。
## 实机截图

![v3_0_0_WP_severe_fix_and_closure 启动画面](./v3_0_0_WP_severe_fix_and_closure.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![v3_0_0_WP_severe_fix_and_closure-2 命令演示](./v3_0_0_WP_severe_fix_and_closure-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：54 个 `SYS_*` 定义；上一版 `v3.0.0-WP-boot-stack-vmware-and-nak-rebase` 为 54 个。
- **L1SVC**：20 个 `L1SVC_CAT_*` 类别 / 243 个 `L1SVC_*` 标识；上一版 `v3.0.0-WP-boot-stack-vmware-and-nak-rebase` 为 20 类 / 243 个。
- 相对 `v3.0.0-WP-boot-stack-vmware-and-nak-rebase`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **293 个** ush 用户程序（`ocos/kernel/userprogs_data.h`，原始镜像合计 **945,160 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。

---

[← 返回历史大区索引](./index)
