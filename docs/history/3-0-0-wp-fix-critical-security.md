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
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 228 个 `L1SVC_*` 标识 |

## 新增内容
- ush/apps: #31/#32/#33 stack overflows (all bounded; 600-char alias crashed baseline, clean now), #34 editor refuses to save truncated buffers, #35 `write` actually writes, #36 cp/mv same-file guard.
- Docs/website: #90/#91/#92/#99/#102/#104/#107 version + asset alignment (SHA256 tables in release notes).
- Freeze/GUI/installer: #109/#112 both root mechanisms closed (preemption live, CPU alarm fires, watchdog KILL fires), #110/#130 sys_write2 UTF-8, #111 editor exit clear, #113 OCSE GUI click press-edge latch (REAL PS/2 click proven via QMP), #129 config dialect (aliases + twin-write), #143/#144/#145 OCSE partition/wizard safety.
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `wp-02-ocbl`。
## 修复内容
- **The security & critical-fix batch (40 P0/P1 defects closed)**
  - P0 audit item 001: ring-3 user-pointer validation fence (window bounds + USER-bit page walk + private PDPT[1..3]). Pre-fix, a brk-split supervisor sibling LEAKED kernel heap bytes to the console via sys_write; post-fix all probes return -1 (new `p0leak` regression probe).
  - Kernel core: #3 task_states flags restore, #4 kthread guard pages (force-split + fail-loud; `crashtest ovf` now panics cleanly), #5 sys_kill reap race (12/12 kill/fork stress rounds), #6 exec-failure address-space leak, #7 execve double-buffer + dynamic PT_INTERP support (dyn_hello/so_test/dlsym_test/pie_test/reloc_test now genuinely run).
  - Network: #21 TLS un-anchored chains REFUSED by default (`config set tls.insecure 1` opts in - HTTPS E2E 8/8), #22 DNS random txid + full response validation (poison self-test 4/4), #24 RTO-under-cli ARP deadlock (defer + async request), #142 MSS&gt;1480 silent data loss, #20 AML OpRegion bounds.
## 实机截图

下图是 `v3.0.0-WP-fix-critical-security` 自己的 ISO 在 QEMU 下的真实截屏，未使用其它版本画面冒充。

**该版本在本机 QEMU 10.2.1 下启动到内核初始化后期即触发 ring-0 异常并 halt，没有进入 shell**，因此没有 `help` 界面可拍。第一张是真实启动画面（含完整自检序列），第二张是同一屏的再次抓取。页面按事实记录，不拿别的版本画面替代。

![v3.0.0-WP-fix-critical-security 实机启动画面](./v3_0_0_WP_fix_critical_security.png)

*v3.0.0-WP-fix-critical-security 实机画面：完整启动自检 + 随后触发 `#GP` panic / `System halted`。*

![v3.0.0-WP-fix-critical-security 第二次屏摄](./v3_0_0_WP_fix_critical_security-2.png)

*v3.0.0-WP-fix-critical-security 同一屏的第二次抓取。*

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

- 行数口径：全站历史页统一为 196,521 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版确立的 20 类 / 228 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **276 个** ush 用户程序（`archive/v3.0.0/L0/core/userprogs_data.h`，原始镜像合计 **792,024 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。

---

[← 返回历史大区索引](./index)
