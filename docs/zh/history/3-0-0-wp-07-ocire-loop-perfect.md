---
title: "v3.0.0-WP-07-ocire-loop-perfect — OCIRE 闭环：双向自举与恢复链路打通"
---

# v3.0.0-WP-07-ocire-loop-perfect: OCIRE 闭环：双向自举与恢复链路打通

## 版本信息

| | |
|---|---|
| **Version** | `v3.0.0-WP-07-ocire-loop-perfect` |
| **Date** | 2026-11-15 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-07-ocire-loop-perfect) |
| **Assets** | 4 个附件 |
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 229 个 `L1SVC_*` 标识 |

## 新增内容

- **双独立分区（靠物理隔离防砖）**：恢复盘携带 OCIRE-A（p1，LBA 2048）与 OCIRE-B（p2，LBA 133120），是两块**真实的 64 MiB FAT32 分区**，各自装一套完整恢复环境。OCBL 从恢复盘自身启动，并从 LBA 1024 的 OCIREAB1 标志区选槽；try-slot 加载失败则同一次启动内回落到另一个槽。
- **安全 OTA（严格手动）**：新的 OCIRE `update` 命令从真实 GPT ESP 读 `\EFI\OpenCube\ocire-update.bin` + `.sig`，用内置 Ed25519 公钥验证（独立的核内实现），伪造包一律拒绝，写入**非活动槽**，SHA-256 校验回读，然后武装。没有网络、没有定时器——只因为你敲了它。主机侧工具：`tools/gen_ocire_ed25519.py`（密钥生成 + 签名，RFC 8032 参考算法并与 OpenSSL 交叉校验）。
- **引导失败接管**：两次**连续**判定失败（`0x9B000` 引导记录的计数器）后自动引导 OCIRE 并给出阻塞菜单：
- `[R]` 回滚到上一个 OCOS 版本　`[C]` 继续尝试引导 OCOS
- 用 `/HANGAT=3` + i6300ESB 看门狗现场证明：内核真的挂住、硬件真的复位、OCBL 真的判定了两次。
- **S3/S0ix 唤醒失败接管**：`power suspend`（新的 L1 面）用 `SLEEP_ARMED` 标志括住真实 ACPI S3。复位后发现该标志仍置位，就记录 `WAKE_FAILED` 并给出：
- `[W]` 从睡眠唤醒失败。`[R]` 回滚到上一个 OCOS 版本　`[C]` 尝试正常引导 OCOS
- 现场证明：挂起、破坏 `0x8000` 唤醒跳板、唤醒——机器带 `SLEEP_ARMED` 残留复位，正是"死唤醒"场景。
- 新的 shell 面：`update`、`ls [slotA:|slotB:]`、`slots`（EN+zh 帮助）。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-WP-fix-p2-p3-cleanup`。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

![v3_0_0_WP_07_ocire_loop_perfect 启动画面](./v3_0_0_WP_07_ocire_loop_perfect.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![v3_0_0_WP_07_ocire_loop_perfect-2 命令演示](./v3_0_0_WP_07_ocire_loop_perfect-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：54 个 `SYS_*` 定义；上一版 `v3.0.0-WP-fix-p2-p3-cleanup` 为 54 个。
- **L1SVC**：20 个 `L1SVC_CAT_*` 类别 / 229 个 `L1SVC_*` 标识；上一版 `v3.0.0-WP-fix-p2-p3-cleanup` 为 20 类 / 228 个。
- **本版新增 L1SVC 标识**（相对 `v3.0.0-WP-fix-p2-p3-cleanup`）：`L1SVC_PWR_SUSPEND`

**L1SVC 类别共 20 个**：`BLOCK`、`CAMERA`、`CRYPTO`、`DIAG`、`DISPLAY`、`FS`、`HEALTH`、`INPUT`、`KLOG`、`L1`、`NET`、`NIC`、`OCIRE`、`OTA`、`POWER`、`SND`、`TIME`、`TUI`、`USB`、`WATCHDOG`

**各前缀下的 op 数量**：`DIAG`=39、`BLK`=23、`NIC`=20、`DISP`=17、`SND`=17、`OTA`=16、`NET`=14、`CAM`=10、`PWR`=9、`TUI`=9、`USB`=9、`FS`=6、`TIME`=4、`HEALTH`=3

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
- 该版确立的 20 类 / 229 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **284 个** ush 用户程序（`ocos/kernel/userprogs_data.h`，原始镜像合计 **883,576 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。
- `make test` 的 host 装置在本测试环境上自树重构以来就构建失败（基线 `8a0acc1` 表现一致——是 `tools/run_host_tests.py` 里陈旧的路径重映射，不是 WP-07 的回归）。
- git smart-HTTP 推送在此环境仍被 TLS 库 重置；发布改走 `api.github.com` 的 commit-replay 通道（树 SHA 逐一核验）。

---

[← 返回历史大区索引](./index)
