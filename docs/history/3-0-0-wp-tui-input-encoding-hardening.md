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
- The eight legacy TUI sub-launchers (`tui-test`, `tui-hw`, `tui-net`, `tui-sysinfo`, `tui-time`, `tui-drv`, `tui-sys`, `tui-ext`) stay registered and directly executable - only their LISTING is gone: `help` / `help -a` no longer show them, the desktop tree lost the Extensions lab mirror node. Reconciled calibers: 311 registered / 292 listed / 8 hidden (the presentation gates assert both). No code path was removed; the single fact source is the `k_hidden[]` table in `l1_tui_entry_filter.c`.
- The ush line editor echoed each key event as a one-byte write; a pasted or IME-committed CJK glyph arrives as 3-4 such writes and the console decoded each independently. The TTY now reassembles multi-byte sequences across writes (`core_tty_utf8.c`): receive and echo are byte-exact, `cat` of a UTF-8 file returns the exact sequence, backspace deletes a WHOLE character (the 2-cell wipe on the wire), the 80-cell wrap never splits a glyph, and advance is per-CHARACTER. VLM-read VGA screendumps + raw-byte hexdumps in the evidence. Not in scope (unchanged by design): input methods, a locale system, filename normalization.
- H2 - the El Torito boot drive number is firmware-chosen (the reporter's VMware passes 0x9F, not 0xE0+): the scan never saw the boot CD. Gated on the El Torito flavor now.
- H4 - the page-table relocation for low-EBDA machines targeted the trampoline's own address and the return path hardcoded CR3. Relocation target moved with a single-source-of-truth publish; the forced-build matrix proves old vs new.
- Plus: CMOS register selects keep the NMI mask set, and the UEFI getkey accepts the CSI-arrow tails OVMF's ConIn can steal.
- verify_presentation: ALL CHECKS PASS (dictionary 311/292 calibers, fact source, privacy, exemptions)
- The space matrix (six paths) and the UTF-8 chain (7/7) re-run green on the final tree
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP08-driver-framework`。
## 修复内容
- **TUI input and encoding hardening**
  - The input/encoding/display hardening batch: five user-reported defects driven to root cause with reproduction evidence on every one, plus the full three-chain sweep behind them. Every fix follows the "standard discipline, no per-platform special-casing" rule.
- **5. The VMware triple-fault fix (five findings, four code fixes)**
  - H1 - the OCBL 64-bit core never loaded an IDT: it inherited the firmware's real-mode IVT state, which misdecodes any vectoring in long mode. OCBL now builds its own 256-gate table; the real-mode trampoline swaps the vectoring discipline at every mode boundary. Proven deterministically without VMware: an NMI latched at a breakpoint in pure 64-bit OCBL code kills the pre-fix build and is absorbed by the fixed one.
  - H3 - the state monitor's EBDA guard read I/O ports instead of the BDA memory word, so it never fired. Fixed by reading the BDA in memory.
## 实机截图

以下两张均为 `v3.0.0-WP-tui-input-encoding-hardening` 自己的官方发布 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：从该版本 GitHub Release 下载官方发布 ISO，未使用其它版本画面冒充。

![v3.0.0-WP-tui-input-encoding-hardening 实机启动画面](./v3_0_0_WP_tui_input_encoding_hardening.png)

*v3.0.0-WP-tui-input-encoding-hardening 实机启动画面。*

![v3.0.0-WP-tui-input-encoding-hardening help 输出](./v3_0_0_WP_tui_input_encoding_hardening-2.png)

*v3.0.0-WP-tui-input-encoding-hardening 执行 help 后的输出。*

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
- K-06 the OCBL menu cannot be driven from the keyboard under OVMF while boot services are live (no input source delivers; the menu auto-boots the default entry after the 10 s countdown). The BIOS flavor's menu is fully keyable. Candidate future fix: a WaitForEvent-based menu loop.
- K-01/K-02/K-03/K-05 carry over unchanged (see KNOWN_ISSUES).

---

[← 返回历史大区索引](./index)
