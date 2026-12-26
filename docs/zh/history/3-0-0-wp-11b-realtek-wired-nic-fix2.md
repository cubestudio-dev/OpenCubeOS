---
title: "v3.0.0-WP-11b-realtek-wired-nic-fix2 — Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix2 (build 660)"
---

# v3.0.0-WP-11b-realtek-wired-nic-fix2：Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix2 (build 660)

| | |
|---|---|
| **版本号** | `v3.0.0-WP-11b-realtek-wired-nic-fix2` |
| **日期** | 2026-12-25 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-11b-realtek-wired-nic-fix2 |
| **资产** | 4 个 |

> 本页正文直接取自该 GitHub Release 的原始 body，未做改写：Release 正文原样保留，其后附完整的中文译文（`### 中文摘要` / `### 中文全译`）。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release 正文（原文照录）

### Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix2

Build **660** (derived: `git rev-list --count HEAD` = 639 at the code-complete commit `8f8d3c2b1`, + 21; not hand-written).

Second supplementary package of 3.0.0-WP-11b-realtek-wired-nic. Its regression gates now read each program's own verdict, and the package says what that showed: **re-graded with the strict tools, the fix1 release logs give 26 of 33 (L1 battery) and 30 of 34 (full gate)**, and fix1's "33/33 on rtl8139" was run on QEMU's default e1000 (KI-WP11B-26). Every number below comes from the evidence under `evidence/wp-11b-fix2/`; the closing report with the root causes is `docs/reports/WP-11b-fix2-结项报告.md`.

### What was fixed, each with a measured root cause

1. **A boot without L1 programs (KI-WP11B-13 item 3), two root causes.**
   - *The status waits gave up before the emulator had reset the drive.* 2-4 % of the fix1 loops under host load came up with no block device or with `L1 apps: 0 program(s)`; fault injection (the fix1 release ISO on a 60-read-IOPS medium) reproduces it 4 of 4 boots, the fixed build boots normally 4 of 4. Every IDE wait now has a 2 s wall-clock budget, an empty slot returns at once, a reset that did not complete is retried, and the L1 directory scan is retried as a whole.
   - *The emulator dropped a drive select.* The acceptance run of the first release candidate (build 659) had one boot of 200 come up with `root: NO MEDIUM` and no IDE message. QEMU's own register trace shows why: a software reset is applied in a bottom half of the emulator's main loop while the control write sets BSY on both units at once, and a task-file write (the drive-select register is one) is dropped while the active unit is busy. The probe of the empty slave returns at once with the slave left selected; the next select of the master was dropped and the probe read the empty unit's registers (cylinder low/high 0xFF/0xFF - all ones, neither an ATA 0/0 nor an ATAPI 0x14/0xEB signature; this sentence read "signature 0/0" until the WP-11b-fix3 correction). A host that runs the emulator's main loop thread 90-250 us late is enough. Measured by delaying that notification: build 659 comes up NO MEDIUM at every one of the 8 delays from 1.5 ms to 300 ms (8 of 8 injected boots; without injection it boots normally), this release normally at all 9. The select is now read back after the write and repeated until the unit answers with it. **The release ISO: 200 consecutive boots, 0 without programs, 0 not normal** (every serial log kept), and 200 more under 8 parallel loops, 0.
2. **Q35 without L1 programs (KI-WP11B-19).** Two defects in the AHCI driver: an ATAPI read whose 512-byte-sector window is not a whole number of blocks (every ELF on the CD) was refused; and the command wait only looked at an interrupt flag - a syscall runs with IF=0, so it never completed in process context. The read takes partial blocks through a bounce buffer, and the wait polls the command slot with a wall-clock bound. Q35 runs the L1 battery 33/33 now.
3. **The system provides `/tmp`; the gates read real verdicts (KI-WP11B-21).** `fs_root_mount_tmp()` is called by the boot flow on every boot: a read-only root gets an empty ramfs at `/tmp` through the ordinary mount path. The L1 battery requires each program's final verdict lines; the full gate takes a (must, forbid) pair per check and has 35 checks. The history correction is above.
4. **UDP without a checksum (KI-WP11B-18):** every IPv4 datagram carries its RFC 768 checksum; a self-test runs at boot (14/14). **`wget` printing no body (KI-WP11B-20):** the console fallback reads the whole body (17943 of 17943 bytes, identical to the page) and is no longer truncated by the 4096-byte text bridge. **TCP (KI-WP11B-13):** six full-size segments in the out-of-order cache (7 dropped segments: peer retransmissions 32 -&gt; 8), a SYN is re-sent, a refused connect fails at once. **ARP counter (KI-WP11B-15).**
5. **Found by the tightened gates.** A kernel panic behind `g6_oom` run twice in one boot: the address-space teardown compared page-directory entries by value, the hardware's Accessed bit made a live kernel page table look private, and the frame was freed (KI-WP11B-27). A dead-but-unwaited child was overwritten by the next process (KI-WP11B-22). Six tests whose printed verdict did not follow from what they ran were corrected without relaxing any expected outcome.

### What is verified and what is not

Verified dynamically on QEMU's `rtl8139` model (and the four-track matrix on pc and q35). **Every other Realtek family, MSI/MSI-X delivery, the four-queue + RSS path are source-reviewed only and 真机待验 (pending verification on real hardware)**; three attempts on different paths for each item were re-measured on this release ISO and are recorded in KNOWN_ISSUES.md. The drive-select confirmation is emulator behaviour seen in QEMU 10.0.13; it has not been run on real hardware.

### Gates on the release build (660)

| Gate | Result |
|---|---|
| Release build (`tools/build_release.sh --deep`) | **ALL GATES PASSED**: clean build 0 warnings, reproducible check PASS, BIOS + UEFI boot gates PASS (an L1 program run and the release in `uname` on each), deep regression 35/35, placeholder gate PASS |
| L1 battery (strict verdicts) | **33/33** on pc, on q35 and on `rtl8139` |
| Full regression gate (strict) | **35/35** on e1000 and on `rtl8139` |
| Strict start matrix | **BIOS + UEFI x pc + q35, all four tracks GREEN**, L1 program run on each |
| Throughput on `rtl8139` | 64 MiB single stream and 4 streams x 16 MiB, **100% byte verification** each |
| Upper protocols | DHCP, ARP, DNS, ICMP pass; HTTP body 17943 of 17943 bytes; **UDP checksum valid on 12 of 12 datagrams each way**; TCP loss recovery and SYN re-send against a lossy peer |
| HTTPS E2E | **8/8 PASS** |
| SSH E2E, factory-fresh config volume | **5/5 PASS** (host key generated in the guest in 19.4 s) |
| `dhtest` | 5/5 |
| Boot acceptance | 200 consecutive boots, 0 anomalies (+200 under load) |

Recorded, not fixed, in KNOWN_ISSUES.md: KI-WP11B-23 (fork does not inherit the mmap region table), KI-WP11B-24 (a syscall runs with IF=0 - handled where it was found, other drivers not checked one by one), KI-WP11B-28 (`sshd` did not reach `listening` once under an overloaded host; not reproduced in three attempts).

### CI

Every push command of this package carried one commit, and the next push started only after the previous one had returned. The pushes were not spaced by a pause of 60 s each: the first five came 5-10 s apart, and so did the two pushes around the commit named below (4 s); only the later ones lay minutes to hours apart. At the time this Release was created, 11 commits followed the base; 10 of them have a workflow run whose head is that commit, and every one of those runs passed. One commit has no run of its own: `96b998da5` (tools only - the gate scripts; nothing in it is compiled). The local remote-tracking reflog has no entry for it either, so whether it reached the remote by a push of its own is not shown. Its files are in the tree of the next run (`b4525904c`, passed) and of every later green run, and the head run covers the final commit. Recorded from the API and the reflog in `evidence/wp-11b-fix2/release/ci-granularity.txt`.

### 中文摘要

3.0.0-WP-11b-realtek-wired-nic 的第二个补充整改包。回归门禁现在读每个程序自己的结论，本包也写明了由此看到的事实：**用收紧后的工具重判 fix1 的发行日志，L1 电池 26/33、全量门禁 30/34**，fix1 的“rtl8139 上 33/33”跑在 QEMU 默认的 e1000 上（KI-WP11B-26）。

1. **启动后没有 L1 程序，两个根因。**其一：fix1 的循环在宿主机负载下有 2–4% 的启动没有块设备或 `L1 apps: 0`——IDE/ATAPI 的状态等待在模拟器完成复位之前放弃；现在每次 IDE 等待有 2 s 墙钟预算。其二（验收时抓到）：第一个候选发行构建 659 的连续启动里 200 次有 1 次是 `root: NO MEDIUM`，日志里没有任何 IDE 报错行。用 QEMU 自带的寄存器跟踪看到：软件复位在模拟器主循环的 bottom half 里执行，而控制口写入会同步置起两个单元的 BSY，任务文件寄存器写入（选盘寄存器是其中之一）在活动单元忙时被直接丢弃；探测空从盘后紧接着的主盘选盘写入被丢弃，探测读到空单元的寄存器（柱面低/高 0xFF/0xFF，全 1——既不是 ATA 的 0/0，也不是 ATAPI 的 0x14/0xEB；本句在 WP-11b-fix3 更正之前写作“签名 0/0”）。把模拟器主循环的通知延后 1.5 ms–300 ms 做故障注入：构建 659 在 8 档全部启动为 NO-MEDIUM（不注入时正常），本发行在 0 与 8 档共 9 次全部正常。现在选盘写入靠读回确认。**发行 ISO 连续启动 200 次，无程序 0 次、非正常 0 次**（串口日志全部保留），8 个并行循环下再启动 200 次也是 0。
2. **Q35 上没有 L1 程序**：AHCI 驱动的两处缺陷——不是整块数目的 ATAPI 读窗口被拒绝；命令等待只看中断标志，而系统调用带 IF=0、在进程里永远等不到。Q35 上 L1 电池现在 33/33。
3. **系统提供 `/tmp`，门禁读真实结论**：`fs_root_mount_tmp()` 每次启动被调用，只读根上经普通挂载路径挂一个空的 ramfs；电池与全量门禁按严格结论判定，历史结论更正如上。
4. **UDP 校验和**（每个数据报按 RFC 768 计算，启动自检 14/14）；**`wget` 不打印正文**（回退路径读完整正文，17943/17943 字节与页面相同）；**TCP**（乱序缓存容纳六条整段，7 段丢失时对端重传 32 → 8 次；SYN 重发；被拒绝的连接立即失败）；**ARP 计数**。
5. **收紧门禁抓到的**：同一次启动里第二次 `g6_oom` 引发的内核崩溃（地址空间销毁按整值比较页目录项，硬件置起的 Accessed 位让内核正在用的页表看起来是私有的，帧被释放，KI-WP11B-27）；已死但未被等待的子进程被下一个进程覆盖（KI-WP11B-22）；六个结论与实际所跑不符的测试得到修正，期望结果没有放宽。

**只在 QEMU 的 `rtl8139` 模型上做了动态验证**；其余 Realtek 家族、MSI/MSI-X、四队列 + RSS 只做了源码级核对，**真机待验**（三项各三条路径的尝试在发行 ISO 上重测，记在 KNOWN_ISSUES.md）。选盘读回确认针对的是 QEMU 10.0.13 里看到的模拟器行为，没有在真机上跑过。如实记录、未修：KI-WP11B-23、KI-WP11B-24、KI-WP11B-28。

### 扩展接口

- `fs_root_mount_tmp()`、`fs_root_tmp_kind()`（`ocos/services/fs/interface/svc_fs_root.h`）：临时目录机制接口，系统启动时由启动流程调用、自动挂载，走 VFS 真实挂载路径。
- 门禁判定接口：`tools/l1_regression_ush.py` 的严格期望表与 `--grade-log`、`tools/run_fix4_regression.py` 的（必须出现, 不得出现）检查对与 `--grade-log`、`tools/boot_l1_gate.py`（L1 程序启动验证的启动门禁）。
- UDP 校验和接口：`net_udp_checksum_selftest()`（启动时双向自检）；`net_udp_send()` 的 RFC 768 校验和。
- 其它新增接口：`core_kcap_passthrough()`（`core_kcap.h`）、`user_process_alloc_slot()`（`core_usermode.h`）、`driver_block_ahci_total_polled()`、`tools/check_placeholders.py`（发布前占位内容门禁）；驱动内部函数 `driver_block_ata_select()`（`ocos/drivers/storage/drv_storage_ata.c`，选盘读回确认，不对外导出）。

### Assets

- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix2.iso` - bootable ISO (BIOS + UEFI)
- `ocse-3.0.0-WP-11b-realtek-wired-nic-fix2.iso` - install-environment ISO
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix2-update.tar.gz` - OTA update package
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix2-src.zip` - deterministic source zip (cut from the tag)

SHA256 digests of the four assets are in the asset digests of this release and on the download page.

### 中文全译

构建号 **660**（推导：代码完成提交 `8f8d3c2b1` 处 `git rev-list --count HEAD` = 639，+ 21；并非手写）。

3.0.0-WP-11b-realtek-wired-nic 的第二个补充整改包。本包的回归门禁现在读取每个程序自己的结论，本包也写明了由此看到的事实：**用严格工具重判，fix1 的发行日志为 L1 电池 26/33、全量门禁 30/34**，而 fix1 的“rtl8139 上 33/33”跑在 QEMU 默认的 e1000 上（KI-WP11B-26）。下面的每个数字都来自 `evidence/wp-11b-fix2/` 下的证据；含根因的结项报告是 `docs/reports/WP-11b-fix2-结项报告.md`。

1. **启动后没有 L1 程序（KI-WP11B-13 第 3 项），两个根因。**
   - *状态等待在模拟器复位完驱动器之前就放弃了。* 宿主机负载下，fix1 的循环有 2–4% 的启动没有块设备或显示 `L1 apps: 0 program(s)`；故障注入（把 fix1 的发行 ISO 放在读 IOPS 为 60 的介质上）4 次启动中 4 次复现，修复后的构建 4 次启动 4 次正常。现在每次 IDE 等待都有 2 s 的墙钟预算，空槽位立即返回，未完成的复位会重试，L1 目录扫描会整体重试。
   - *模拟器丢弃了一次选盘。* 第一个候选发行构建（构建 659）的验收运行中，200 次启动里有 1 次以 `root: NO MEDIUM` 启动且没有任何 IDE 信息。QEMU 自带的寄存器跟踪说明了原因：软件复位在模拟器主循环的 bottom half 里执行，而控制口写入会同时置起两个单元的 BSY，任务文件寄存器写入（选盘寄存器就是其中之一）在活动单元忙时被丢弃。对空从盘的探测立即返回，从盘却留在选中状态；随后对主盘的下一次选盘被丢弃，探测读到的是空单元的寄存器（柱面低/高 0xFF/0xFF——全 1，既不是 ATA 的 0/0 签名，也不是 ATAPI 的 0x14/0xEB 签名；本句在 WP-11b-fix3 更正之前写作“签名 0/0”）。宿主机让模拟器的主循环线程晚跑 90–250 us 就足够了。通过延后该通知来测量：从 1.5 ms 到 300 ms 的 8 档延迟，构建 659 在每一档都启动为 NO MEDIUM（注入启动 8 次中 8 次；不注入时正常启动），本发行在全部 9 档下都正常。现在选盘写入后会读回，并重复直到单元以此应答。**发行 ISO：连续启动 200 次，无程序 0 次，非正常 0 次**（每份串口日志都保留），在 8 个并行循环下再启动 200 次，为 0。
2. **Q35 上没有 L1 程序（KI-WP11B-19）。** AHCI 驱动里的两处缺陷：512 字节扇区窗口不是整块数的 ATAPI 读（光盘上的每个 ELF 文件都是）曾被拒绝；命令等待只看中断标志——系统调用带 IF=0 运行，所以该等待在进程上下文里永远完成不了。现在读取经 bounce buffer 处理不足整块的部分，等待以墙钟为界轮询命令槽。Q35 上 L1 电池现在 33/33。
3. **系统提供 `/tmp`；门禁读取真实结论（KI-WP11B-21）。** 启动流程在每次启动时调用 `fs_root_mount_tmp()`：只读根经普通挂载路径在 `/tmp` 得到一个空的 ramfs。L1 电池要求每个程序的最终结论行；全量门禁每项检查取一对（必须出现，不得出现），共 35 项检查。历史更正见上文。
4. **UDP 没有校验和（KI-WP11B-18）**：现在每个 IPv4 数据报都带有其 RFC 768 校验和；启动时运行一次自检（14/14）。**`wget` 不打印正文（KI-WP11B-20）**：控制台回退路径读完整的正文（17943 字节中的 17943 字节，与页面一致），不再被 4096 字节的文本桥截断。**TCP（KI-WP11B-13）**：乱序缓存里容纳六个整长度的段（丢弃 7 段：对端重传由 32 次降到 8 次），SYN 会重发，被拒绝的连接立即失败。**ARP 计数（KI-WP11B-15）。**
5. **由收紧后的门禁发现。** 同一次启动里把 `g6_oom` 跑到第二次时出现内核 panic：地址空间销毁按值比较页目录项，硬件置起的 Accessed 位让正在使用的内核页表看起来是私有的，帧于是被释放（KI-WP11B-27）。已死但未被等待的子进程被下一个进程覆盖（KI-WP11B-22）。六个所打印的结论并非由其实际所跑内容推出的测试得到修正，没有放宽任何期望结果。

**在 QEMU 的 `rtl8139` 模型上做了动态验证**（四轨矩阵在 pc 与 q35 上）。**其余每个 Realtek 家族、MSI/MSI-X 投递、四队列 + RSS 路径只做了源码级核对，真机待验**；每一项各有三次走不同路径的尝试，已在本发行 ISO 上重测，记录在 KNOWN_ISSUES.md 中。选盘读回确认针对的是在 QEMU 10.0.13 中看到的模拟器行为；它没有在真机上跑过。

**发行构建上的门禁（660）**：

- 发行构建（`tools/build_release.sh --deep`）：**ALL GATES PASSED**：干净构建 0 个警告，可复现检查 PASS，BIOS + UEFI 引导门禁 PASS（每个上都跑了 L1 程序，`uname` 里是本发行），深度回归 35/35，占位门禁 PASS
- L1 电池（严格结论）：pc、q35 与 `rtl8139` 上均 **33/33**
- 全量回归门禁（严格）：e1000 与 `rtl8139` 上均 **35/35**
- 严格启动矩阵：**BIOS + UEFI × pc + q35，四轨全部 GREEN**，每轨都跑了 L1 程序
- `rtl8139` 上的吞吐：64 MiB 单流与 4 流 × 16 MiB，各 **100% 字节校验**
- 上层协议：DHCP、ARP、DNS、ICMP 通过；HTTP 正文 17943 字节中的 17943 字节；**UDP 校验和双向各 12 个数据报中 12 个有效**；对有丢包的对端做 TCP 丢包恢复与 SYN 重发
- HTTPS E2E：**8/8 PASS**
- SSH E2E，出厂全新的配置卷：**5/5 PASS**（主机密钥在客户机内生成，用时 19.4 s）
- `dhtest`：5/5
- 启动验收：连续启动 200 次，0 次异常（负载下另加 200 次）

KNOWN_ISSUES.md 中如实记录、未修：KI-WP11B-23（fork 不继承 mmap 区表）、KI-WP11B-24（系统调用带 IF=0 运行——在发现处已处理，其它驱动未逐个核对）、KI-WP11B-28（`sshd` 在宿主机过载时有一次没有到达 `listening`；三次尝试未复现）。

**CI**：本包的每次推送命令只带一个提交，上一次返回之后才开始下一次。这些推送并没有每次间隔 60 s 的停顿：前五次彼此相隔 5–10 s，下面点名的那个提交前后的两次推送（相隔 4 s）也是如此；只有较晚的推送相隔几分钟到几小时。建本 Release 时，基点之后共有 11 个提交；其中 10 个有一个以其自身为头的 workflow run，这些 run 全部通过。有一个提交没有自己的 run：`96b998da5`（只有工具——门禁脚本；其中没有任何东西参与编译）。本地的远端跟踪 reflog 里也没有它的条目，所以它是否经由一次属于自己的推送到达远端不得而知。它的文件在下一次 run（`b4525904c`，通过）以及之后每个绿色 run 的树里，头部的 run 覆盖最终提交。根据 API 与 reflog 记录在 `evidence/wp-11b-fix2/release/ci-granularity.txt`。

**资产**：

- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix2.iso` - 可引导 ISO（BIOS + UEFI）
- `ocse-3.0.0-WP-11b-realtek-wired-nic-fix2.iso` - 安装环境 ISO
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix2-update.tar.gz` - OTA 更新包
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix2-src.zip` - 确定性源码 zip（从 Tag 切出）

四个资产的 SHA256 摘要见本 Release 的资产摘要与下载页。

## 扩展接口

该 Release 的原始正文中提到了以下接口相关内容：

- 其它新增接口：`core_kcap_passthrough()`（`core_kcap.h`）、`user_process_alloc_slot()`（`core_usermode.h`）、`driver_block_ahci_total_polled()`、`tools/check_placeholders.py`（发布前占位内容门禁）；驱动内部函数 `driver_block_ata_select()`（`ocos/drivers/storage/drv_storage_ata.c`，选盘读回确认，不对外导出）。

## 资产

- `ocse-3.0.0-WP-11b-realtek-wired-nic-fix2.iso` — 5,324,800 B
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix2-src.zip` — 17,683,052 B
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix2-update.tar.gz` — 1,220,971 B
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix2.iso` — 10,330,112 B

---

[← 返回历史大区索引](./index)
