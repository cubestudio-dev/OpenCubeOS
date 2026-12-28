---
title: "v3.0.0-WP-runtime-hardening-and-experience-rebase — 运行时加固与体验重基（四阶段）"
---

# v3.0.0-WP-runtime-hardening-and-experience-rebase: 运行时加固与体验重基（四阶段）

## 版本信息

| | |
|---|---|
| **Version** | `v3.0.0-WP-runtime-hardening-and-experience-rebase` |
| **Date** | 2026-11-21 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-runtime-hardening-and-experience-rebase) |
| **Assets** | 3 个附件 |
| **源码规模** | 196,782 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 243 个 `L1SVC_*` 标识 |

## 新增内容
- A physically separate boot compatibility layer runs BEFORE OCBL on both firmware tracks (the only shared contract: interface/boot_handoff.h). BIOS track: the El Torito composite [stage1][core][OCBL.BIN] - A20 force-on, temp GDT + 256-gate IDT below 0x7C00 (closing the inherited-IVT window), 8259A remap+mask, unreal-mode IOAPIC mask-all, leftover flatten, then the forward move + plain El Torito handoff (OCBL unchanged). UEFI track: OCRMECL performs every firmware call (whole-ISO RAM load, OCBL.EFI LoadImage, GOP, RSDP, window reservation, GetMemoryMap, ExitBootServices), rewrites GDT/IDT, strips NX/RO on the live CR3 tree, and jumps to OCBL's post-EBS raw entry - zero firmware services after handoff. OCBL's UEFI flavor is now firmware-free (ram-disk backend, fb console with embedded font, direct-PIT clock, captured-map E820).
- lang_en/lang_zh resource tables + get_text(MSG_ID) (51 system messages, append-only protocol); L1SVC ops 18/19; boot-time restore of shell.lang/serial.encoding (the old flow wrote but never read back); the serial-probe wizard (raw UTF-8 vs GBK samples on COM1, user picks, config persisted); update.json gains description {en,zh} with the kernel v2 chain and the website adapted. 20-sample zh audit: 100% Chinese (evidence in-tree).
- CONFIG_TUI tri-state (n default = not built, h = hidden + direct-call interception, y = open); the update wizard detects the live/ISO environment and exits cleanly with the bilingual refusal; the website download page's dead dev-tab links (#) replaced with absolute release URLs, update_website.sh now generates the dev block every release, tools/verify_download_links.py asserts 5/5 headless.
- 31/31 + WP-08 gate 43/43 + dhtest 5/5 + SSH E2E 5/5 + HTTPS E2E 8/8 + make test-strict BOTH TRACKS GREEN (-cpu qemu64,enforce -machine vmport=off -boot strict=on) + verify_presentation ALL CHECKS PASS (new calibers: 312 commands / 292 listed / 223 L1SVC ops (the source-line figure this Release body carried was counted with the old caliber, generated data blocks included, and has been removed; every history page states the same site-wide figure, 196,782 lines / 898 files)).
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,782 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 196,782 行 / 898 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +948 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP-tui-input-encoding-hardening`。
## 修复内容
- **4. Regression & release**
## 实机截图

以下两张均为 `v3.0.0-WP-runtime-hardening-and-experience-rebase` 自己的官方发布 ISO 在 QEMU 下的真实截屏（第一张为启动完成画面，第二张为执行 `help` 后的输出）。来源：从该版本 GitHub Release 下载官方发布 ISO，未使用其它版本画面冒充。

![v3.0.0-WP-runtime-hardening-and-experience-rebase 实机启动画面](./v3_0_0_WP_runtime_hardening_and_experience_rebase.png)

*v3.0.0-WP-runtime-hardening-and-experience-rebase 实机启动画面。*

![v3.0.0-WP-runtime-hardening-and-experience-rebase help 输出](./v3_0_0_WP_runtime_hardening_and_experience_rebase-2.png)

*v3.0.0-WP-runtime-hardening-and-experience-rebase 执行 help 后的输出。*

## 拓展接口

- **syscall**：54 个 `SYS_*` 定义；上一版 `v3.0.0-WP-tui-input-encoding-hardening` 为 54 个。
- **L1SVC**：20 个 `L1SVC_CAT_*` 类别 / 243 个 `L1SVC_*` 标识；上一版 `v3.0.0-WP-tui-input-encoding-hardening` 为 20 类 / 241 个。
- **本版新增 L1SVC 标识**（相对 `v3.0.0-WP-tui-input-encoding-hardening`）：`L1SVC_DISP_GETTEXT`、`L1SVC_DISP_SER_PROBE`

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
- K-07: the UEFI track no longer scans non-boot disks (multi-disk/A-B/chainload stay BIOS-track capabilities; UEFI disk drivers are future work)
- K-01/K-02/K-03/K-05/K-06 carry over (see KNOWN_ISSUES)

---

[← 返回历史大区索引](./index)
