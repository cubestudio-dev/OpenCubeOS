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
| **源码规模** | 196,521 行 / 898 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 228 个 `L1SVC_*` 标识 |

## 新增内容

- #8：表级 ELF phdr 校验门 `elf64_phdrs_check()` 接入**两条** exec 路径（`sys_execve` + 动态 `PT_INTERP` 循环）；ld.so 切换后重新过门；加载窗边界。五个动态 ELF 程序经新门走完 31/31。
- #9：管道数据面竞态闭合——可用性检查 + 拷贝 + `read_pos`（写者镜像同理）合并为一个关中断原子窗（`sys_read`/`sys_write`/`sys_write2`）。`p2test` 管道探针：100/100 数据 + 100/100 EOF。
- **新发现**（由 `p2test` 探针暴露出）：管道槽从不释放——`in_use` 现在在最后一端关闭时清零；100 轮探针（`MAX_PIPES=32`）证明槽可复用。
- #10：删除 `user_process_kill(pid)` 死代码（危险语义：在 EXITED 之前销毁 AS，不关 fd，不唤醒父进程）。
- #11：看门狗 `WD_POLICY_KILL` 加陈旧 tid 守卫（检查任务状态）+ 用户进程统一经 `user_process_kill_by_tid` 回收。
- #131：内核健康监控喂**自己的**看门狗槽（已注册 + ARMED，PANIC 15 s）；系统心跳槽不再由内核喂，于是 L1 挂死重新可检（#112 的根因）。
- #25：TCP 窗口缩放移位夹到 ≤14（RFC 9293）；原始字节未夹取就被当移位计数用（C 未定义行为 / x86 上 mod-32）。
- #27：遗留 e1000 TX（QEMU 默认 `-device e1000` 路径）改为诚实失败：DD 等待超时或 EC/LC 状态位返回 -1 并计入新增的 `net_stats_t.tx_errors` 字段。
- #28：FIN 家族 linger 有界（60 s）——`FIN_WAIT_1`/`FIN_WAIT_2`/`CLOSING`/`LAST_ACK` 不再泄漏 32 槽连接表；每次进展转换刷新截止时间。
- #30：五个网卡驱动（rtl8169/igb/ixgbe/bcm57xx/e1000e）把 RX DMA 长度夹到缓冲大小并回收描述符。
- #52：OCIRE mailbox 携带 ver + 反码校验和（从预留区划出，布局不变）；读侧拒绝非法状态枚举并强制校验和；内核写入与全新恢复盘都打上 ver=1。
- #132：安装链在完成横幅之前把一切**持久化**落地（`ocse_inst_install` 的第 9 步 flush + `ocbl-install` flush）；b5 电池在 QEMU `SIGKILL` 后启动安装盘——boot core 字节一致。
- **代码规模变化**：逐版本的文件数与行数增减按旧口径计数（含生成的数据块），已移除；全站历史页统一为 196,521 行 / 898 文件；相对上一版事实源（3.0.0-WP-11b-realtek-wired-nic-fix4 的 195,834 行 / 896 文件），3.0.0-WP-11b-realtek-wired-nic-fix5 的源码净增 +687 行 / +2 个文件，数字随事实源刷新。相对上一版 `v3.0.0-NAK`。

## 修复内容

- **P2 清理批次（四批共闭合 25 项 P2 缺陷）**
  - 审计任务清单里选出的 P2 全部修复，每项都带前后证据。39 个 GitHub `[P1]` issue 重新审计后，全部对应到 `TASK_LIST.md` 中已结项的条目 → P1 计数归零。

## 实机截图

![v3_0_0_WP_fix_p2_p3_cleanup 启动画面](./v3_0_0_WP_fix_p2_p3_cleanup.png)

*该版本在 QEMU 10.2.1 下的实际启动画面。*

![v3_0_0_WP_fix_p2_p3_cleanup-2 命令演示](./v3_0_0_WP_fix_p2_p3_cleanup-2.png)

*同一版本执行 `help` 的实际输出。*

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

- 行数口径：全站历史页统一为 196,521 行 / 898 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。两者（或各版本之间）是同一时期并行推进的分支，发布先后不等于代码包含关系（原句中的规模差异数字已移除）。
- 该版确立的 20 类 / 228 个 L1SVC 标识构成后续版本的 ABI 起点：后续只允许在末尾追加编号，不回改既有编号（编号即契约）。

## 已知技术债务

- **内核镜像逼近 4 MiB 恒等映射窗口**：该版本内嵌 **277 个** ush 用户程序（`archive/v3.0.0/L0/core/userprogs_data.h`，原始镜像合计 **798,496 字节**）。`ocos/kernel/arch/x86_64/linker.ld` 里有链接期断言`ASSERT(__end_of_kernel <= 0x400000, "kernel image grew past the 0x400000 identity-window boundary - move large buffers to kmalloc")`——x86_64 只把 `0x400000-0x600000` 窗口映射进空页表，内核镜像必须止于 `0x400000` 以下。后续版本通过"每个程序单独 gzip、首次 exec 时惰性解压到堆缓存"与"大缓冲区移到 kmalloc"解决。这一条也正是部分 v3.0.0 版本在当前工具链下链接失败的原因，因此那些页面没有实机截图。

---

[← 返回历史大区索引](./index)
