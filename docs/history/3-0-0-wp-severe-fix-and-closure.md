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
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 243 个 `L1SVC_*` 标识 |

## 新增内容
- AML Alias / uninitialised dst: `aml_store_value()` passed an uninitialised stack `acpi_value_t` to `aml_val_copy()`, whose first act is `aml_val_clear(dst)` → `kfree()` on stack garbage. That was the `#GP` right after kmain stage 1.
- `sys_execve` bss loops trusted bare PRESENT: splitting a 2 MiB kernel identity PDE installs PRESENT-but-SUPERVISOR child PTEs, so "already mapped" was answered for a page user mode can never touch; the loop skipped the real frame and the first user write faulted. That killed `run reloc_test` at `ld.so+0xDD3` (`R_X86_64_COPY` into the bss slot). Both loops now require USER+WRITE.
- Embedded-solib VMA translation in the wp8b loader: the flat-copied `.so` has `p_offset≠p_vaddr` for its RW segment, so table lookups landed 0x1000 off and `.data` symbols were rejected. The self-test also read stale hard-coded offsets (0x250/0x298 vs the real 0x2c0/0x308). `l1test` is now 14/14.
- Kernel-side counters: DHCP success (10.0.2.15/24, gw 10.0.2.2, dns 10.0.2.3), ARP reply=1 with the gateway cached, ICMP 4/4, `TCP connections: 1`, TX/RX climbing, driver TX errors 0.
- `l1_api_surface.h`, `l1_api_syscall.h`, `l1_svc_ops.h`, `l1_fs_api.h`, `l1_i18n_api.h`, `l1_i18n_res.h`, `l1_wizard_api.h`, `l1_editor_core.h`, `l1_diag_cmds.h`, `l1_crt_entry.asm` (9 via `git mv`). 269 include sites rewritten with reference counts byte-identical to the pre-rename measurement (256/221/16/10/9/4/3/1); zero `ocos/{services,drivers,kernel}/…` paths reachable from `ocos/l1apps`.
- `tools/build_release.sh` published a build id 21 lower than the kernel it described (raw `rev-list --count` instead of count+offset). Because the update check compares build ids numerically, a release could look like a downgrade to a machine running it. The script now reads the offset from the `Makefile`; build = 532.
- The OCSE installer kernel did not compile on gcc 15 (`-Werror=unterminated-string-initialization` on a legal 16-char table). One-byte widening through the sanctioned vendored-edit channel.
- `/NOSPLASH.TXT` diagnostics switch was dead twice over: the probe returned early on an unsettled monitor flag and demanded a 1-byte read of a marker staged empty. With the splash on, `boot complete ... OK` and `exception self-test: 3/3` never reach serial.
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP-boot-stack-vmware-and-nak-rebase`。
## 修复内容
- **Defects the fixed boot exposed**
- **Also fixed**
  - Test-tooling portability: 37 scripts assumed `OC_TOOLS` is a `dpkg -x` extraction root and built `/usr/usr/bin/...` on a system install, so every gate failed with "command not found" instead of running. `qemu_runner.py`, `run_fix4_regression.py`, `run_fix4_https_e2e.py`, `ssh_g11a_e2e.py` and `test_strict.sh` now detect the layout.
## 实机截图

以下两张均为 `v3.0.0-WP-severe-fix-and-closure` 自己的 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：本地构建该 tag 的源码并打包为 BIOS ISO，未使用其它版本画面冒充。

![v3.0.0-WP-severe-fix-and-closure 实机启动画面](./v3_0_0_WP_severe_fix_and_closure.png)

*v3.0.0-WP-severe-fix-and-closure 实机启动画面。*

![v3.0.0-WP-severe-fix-and-closure help 输出](./v3_0_0_WP_severe_fix_and_closure-2.png)

*v3.0.0-WP-severe-fix-and-closure 执行 help 后的输出。*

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

- 行数口径：全站历史页统一为 196,782 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版确立的 20 类 / 243 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **293 个** ush 用户程序（`ocos/kernel/userprogs_data.h`，原始镜像合计 **945,160 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。

---

[← 返回历史大区索引](./index)
