---
title: "v3.0.0-WP-fix-p2-p3-cleanup — P2 清理批次：四批共 25 项缺陷闭合"
---

# v3.0.0-WP-fix-p2-p3-cleanup: P2 清理批次：四批共 25 项缺陷闭合

## 版本信息

| | |
|---|---|
| **Version** | `v3.0.0-WP-fix-p2-p3-cleanup` |
| **Date** | 2026-11-14 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-fix-p2-p3-cleanup) |
| **Assets** | 4 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 228 个 `L1SVC_*` 标识 |

## 新增内容

- 8: table-level ELF phdr validation gate `elf64_phdrs_check()` in BOTH exec paths (sys_execve + dynamic PT_INTERP loops); ld.so switch re-gates; load-window bounds. The five dyn-ELF programs pass the 31/31 gate through the new gate.
- 9: pipe data-plane race closed - avail check + copy + `read_pos` (and the writer mirror) are ONE cli-atomic window in sys_read / sys_write / sys_write2. p2test pipe probe: 100/100 data + 100/100 EOF.
- NEW (found by the p2test probe): pipe slots were never released - `in_use` now clears when the last end closes; the 100-round probe (MAX_PIPES=32) proves slot reuse.
- 10: `user_process_kill(pid)` dead code deleted (dangerous semantics: AS destroyed before EXITED, no fd close, no parent wake).
- 11: watchdog WD_POLICY_KILL stale-tid guard (task state checked) + user processes reaped through `user_process_kill_by_tid`.
- 131: kernel-health monitor feeds its OWN watchdog slot (registered + ARMED, PANIC 15 s); the system-heartbeat slot is no longer kernel-fed, so an L1 hang is detectable again (#112 root cause).
- 25: TCP window-scale shift clamped to &lt;= 14 (RFC 9293); the raw byte was stored unclamped and later used as a shift count (C UB / mod-32 on x86).
- 27: legacy e1000 TX (QEMU default -device e1000 path) now fails honestly: DD-wait timeout or EC/LC status bits return -1 and count in the new `net_stats_t.tx_errors` field.
- 28: FIN-family linger bounded (60 s) - FIN_WAIT_1/FIN_WAIT_2/CLOSING/LAST_ACK no longer leak the 32-slot connection table; progress transitions refresh the deadline.
- 30: all five NIC drivers (rtl8169/igb/ixgbe/bcm57xx/e1000e) clamp RX DMA length to their buffer size and recycle the descriptor.
- 52: OCIRE mailbox carries ver + ones-complement checksum (carved from reserved, layout unchanged); reads reject illegal state enums and enforce the checksum; kernel writes and fresh recovery disks stamp ver=1.
- 132: the install chain lands everything DURABLY before the completion banner (step-9 flush in ocse_inst_install + ocbl-install flush); b5 battery boots the installed disk after a QEMU SIGKILL - boot core byte-identical.
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-NAK`。

## 修复内容

- **The P2 cleanup batch (25 P2 defects closed across four batches)**
  - Every selected P2 from the audit task list is fixed, each with pre/post evidence. The 39 GitHub [P1] issues were re-audited: all 39 map exactly to items already struck off in TASK_LIST.md -&gt; P1 count is zero.

## 实机截图

以下两张均为 `v3.0.0-WP-fix-p2-p3-cleanup` 自己的 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：本地构建该 tag 的源码并打包为 BIOS ISO，未使用其它版本画面冒充。

![v3.0.0-WP-fix-p2-p3-cleanup 实机启动画面](./v3_0_0_WP_fix_p2_p3_cleanup.png)

*v3.0.0-WP-fix-p2-p3-cleanup 实机启动画面。*

![v3.0.0-WP-fix-p2-p3-cleanup help 输出](./v3_0_0_WP_fix_p2_p3_cleanup-2.png)

*v3.0.0-WP-fix-p2-p3-cleanup 执行 help 后的输出。*

## 拓展接口

- **syscall**：54 个 `SYS_*` 定义；上一版 `v3.0.0-NAK` 为 54 个。
- **L1SVC**：20 个 `L1SVC_CAT_*` 类别 / 228 个 `L1SVC_*` 标识；上一版 `v3.0.0-NAK` 为 20 类 / 228 个。
- 相对 `v3.0.0-NAK`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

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

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **277 个** ush 用户程序（`archive/v3.0.0/L0/core/userprogs_data.h`，原始镜像合计 **798,496 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。

---

[← 返回历史大区索引](./index)
