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
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 243 个 `L1SVC_*` 标识 |

## 新增内容
- 一个物理独立的引导兼容层在两条固件轨上都跑在 OCBL **之前**（唯一共享契约：`interface/boot_handoff.h`）。BIOS 轨：El Torito 复合体 `[stage1][core][OCBL.BIN]`——强制打开 A20、在 `0x7C00` 之下建临时 GDT + 256 门 IDT（闭合"继承 IVT"窗口）、8259A 重映射+掩码、unreal 模式屏蔽全部 IOAPIC、扁平化遗留、然后前移 + 纯 El Torito 交接（OCBL 不变）。UEFI 轨：OCRMECL 执行**全部**固件调用（整 ISO RAM 加载、`OCBL.EFI` 的 `LoadImage`、GOP、RSDP、窗口保留、`GetMemoryMap`、`ExitBootServices`），重写 GDT/IDT，在活的 CR3 树上剥掉 NX/RO，然后跳进 OCBL 的 post-EBS 裸入口——交接后零固件服务。OCBL 的 UEFI flavor 现在无固件依赖（RAM 盘后端、带内嵌字体的 fb 控制台、直接 PIT 时钟、捕获式 map 的 E820）。
- `lang_en`/`lang_zh` 资源表 + `get_text(MSG_ID)`（**51 条系统消息**，追加式协议）；L1SVC op 18/19；启动时恢复 `shell.lang`/`serial.encoding`（旧流程只写不读回）；串口探测向导（在 COM1 上发原始 UTF-8 与 GBK 样本让用户选，配置持久化）；`update.json` 增加 `description {en,zh}` 并适配内核 v2 链与网站。20 样本中文审计：100% 中文（证据在树内）。
- `CONFIG_TUI` 三态（`n` 默认=不构建、`h`=隐藏 + 直接调用拦截、`y`=开放）；update 向导检测活体/ISO 环境并以双语拒绝干净退出；网站下载页的死 dev-tab 链接（`#`）换成绝对发布 URL，`update_website.sh` 每次发版生成 dev 块，`tools/verify_download_links.py` 无头断言 5/5。
- 31/31 + WP-08 门禁 43/43 + dhtest 5/5 + SSH E2E 5/5 + HTTPS E2E 8/8 + `make test-strict` **两条轨全绿**（`-cpu qemu64,enforce -machine vmport=off -boot strict=on`）+ `verify_presentation` ALL CHECKS PASS（新口径：312 命令 / 292 列出 / 223 L1SVC op（Release 正文原句里的源码行数按旧口径计数，含生成的数据块，已移除；全站历史页统一为 196,521 行 / 898 文件））。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP-tui-input-encoding-hardening`。
## 修复内容
- **4. 回归与发布**
## 实机截图

![v3_0_0_WP_runtime_hardening_and_experience_rebase 启动画面](./v3_0_0_WP_runtime_hardening_and_experience_rebase.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![v3_0_0_WP_runtime_hardening_and_experience_rebase-2 命令演示](./v3_0_0_WP_runtime_hardening_and_experience_rebase-2.png)

*同一版本执行 `help` 的实际输出。*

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

- 行数口径：全站历史页统一为 196,521 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版确立的 20 类 / 243 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **292 个** ush 用户程序（`ocos/kernel/userprogs_data.h`，原始镜像合计 **957,776 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。
- K-07：UEFI 轨不再扫描非引导磁盘（多盘/A-B/链式加载仍是 BIOS 轨能力；UEFI 磁盘驱动属未来工作）
- K-01/K-02/K-03/K-05/K-06 沿袭（见 KNOWN_ISSUES）

---

[← 返回历史大区索引](./index)
