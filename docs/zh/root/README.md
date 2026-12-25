<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- GENERATED zh mirror of the repository-root README.md - maintained by
     tools/docs/gen_zh_root.py (translation memory tools/docs/zh_root_tm.json);
     the source of truth is the root file. Entries: 8, translated in full: 8,
     title only: 0, body only: 0, English verbatim: 0 -->
<div align="center">

# Open Cube OS

OpenCubeOS 曾于 2026-12-20（UTC+8）因维护者环境问题暂停开发。开发环境于 2026-12-23（UTC+8）
重建并通过基线门禁（四组件构建零错误零警告、L1 回归 33/33、严格矩阵 BIOS+UEFI 双绿）；
2026-12-24 交付工作包 WP-11b-realtek-wired-nic（Realtek 有线网卡），同日交付其补充包
WP-11b-realtek-wired-nic-fix1，2026-12-25 交付第二个补充包 WP-11b-realtek-wired-nic-fix2，
2026-12-26 交付第三个 WP-11b-realtek-wired-nic-fix3——见“当前发行”。已发布的版本、文档与
发行资产保持可用。本通告随状态变化更新。CubeStudio 团队对 OpenCubeOS 的投入不变——项目不会中止。

**一个从零写起、启动进入 ring 3 的 x86_64 内核。**

当前发行：**3.0.0-WP-11b-realtek-wired-nic-fix3**——Realtek 有线网卡发行的第三个补充包。
它关闭 fix2 记为未修的三项内核问题，每项都有实测的根因：系统调用内的有界等待现在按时
结束（系统调用里定时器 tick 停摆，所以网络栈的每处有界等待同时受 TSC 墙钟约束；
`g6_test` T8 对沉默主机做 TCP connect，在 fix2 的树上 74.5 s 才返回，现在约 2.9 s）；
`fork` 继承父进程的 mmap 区域表，子进程可以对继承的页做 `munmap` / `mprotect`
（`g6_test` T2）；从未打印 `listening` 的 `sshd` 是调度器里一次 yield 的孤儿竞争——
两个 `cli` 窗口并成一个，并在每次启动时跑一次调度器自测。两处测试侧的缺陷一并修掉
（`g6_test` T5 在同一次启动里可重跑；`hello` 与 `print_u64` 会打印换行）。官网与文档
不再带有手写的数字：站点的数字来自构建时的代码枚举，`tools/audit/verify_website_facts.sh`
把官网、构建产物、两种语言的文档、历史与词典里的每个数字与它对账，历史各面（索引、
逐发行页面、侧边栏）由 Releases API 生成——并为没有页面的三个 Release（WP-10c-fix1、
WP-10d、WP-11a）补齐了两种语言的深度页。环境限制（MSI/MSI-X、多队列/RSS、
RTL8169/8168/8125/8126/810x 各代——QEMU 没有模型）仍为**真机待验**。
[Website](https://ocos.cubestudio.cn/) ·
[Documentation](https://ocos.cubestudio.cn/docs/) ·
[Downloads](#downloads) ·
[Building](BUILDING.md) ·
[Architecture](ARCHITECTURE.md) ·
[Interface Reference](INTERFACES.md)

</div>

---

## 它是什么

Open Cube OS 是 **L0 + L1**：

- **L0 提供服务。** 一个纯服务内核——启动链、核心机制、驱动、根服务
  与编号接口。3.0.0-WP03 彻底删除了 L0 用户面（2.x 的 `oc>` 恢复
  shell、内核内 TUI、输入法引擎）；L0 在 `L0 ready, waiting for L1`
  处结束启动，把机器交给默认的 ring-3 入口。
- **L1 使用服务。** `ocos/l1apps/` 下的 316 个 ring-3 程序（一条命令 =
  一个应用 = 一个文件夹，每一个都列在 `help -a` 里）：默认启动入口是
  `ush` 用户 shell（**327 条不同的命令 = 316 个注册表应用 + 12 个 ush
  内建，`help` 两者皆是、只计一次；L0 中零条命令**；9 个 TUI 子启动器
  文件夹在默认的 `CONFIG_TUI=n` 配置下不构建）、TUI 桌面、编辑器、
  中文控制台 + 拼音输入法——以及 8 个合并的大应用，它们给整个命令面
  一个基于意图的前门：无参数向导，带自动探测与跨域修复（`update`
  向导在检查更新之前，先经 DHCP 修复缺失的 IP、经 `abdisk` 修复缺失的
  A/B 磁盘）、`direct` 显式透传，以及零功能损失的经典逐字分发。

- **不是 Linux 的分支。** 902 个文件中 208,906 行原创 C/汇编，
  Apache 2.0 许可（核实：见下文*数据*）。
- **PC 平台去到哪儿，它就启动到哪儿：** 经 OCBL（树内引导加载器）的
  一个混合 BIOS + UEFI ISO（512 字节实模式 stage 1 / EFI 入口，
  16→32→64 位长模式，动态磁盘扫描）——512 MiB 内存很宽裕，磁盘可选。
- **一个真正的内核：** 抢占式调度器、4 级分页、带 54 个系统调用的
  ring-3 用户程序、覆盖 FAT32/exFAT/ext4/ramfs 的 VFS、带 TLS 1.2/1.3
  与 SSH（客户端*和*服务端）的完整 TCP/IP 栈、在六个硬件家族
  （块设备、NIC、声音、SD、USB、无线）外加一个占位符里经
  `OC_DRIVER_DECL` 声明的 42 个驱动，位于驱动框架之上（设备树、
  电源钩子、热插拔、故障隔离）、崩溃转储、硬件看门狗（Intel TCO /
  ACPI WDAT）、OTA A/B 更新，以及 WP07a 启动状态监视器：六个启动阶段
  记入一个固定的状态区、按阶段的看门狗预算，以及重启后由 OCIRE
  读取、打印停滞点与修复建议的事后 BOOT_FAILED 记录。
- **设计上诚实：** 若 ring-3 世界无法启动，L0 会明说并停住——指引是
  重启或经 OCBL 启动菜单（有意不留可回退的 L0 shell）。

两层架构：

```
L0  OCOS (ocos/)          kernel + drivers + root services + the
                          numbered L1SVC ABI - no shell, no TUI
L1  the world (ocos/l1apps/)  316 programs: ush, TUI, editor, IME,
                          one command per app, and the 8 merged
                          mega-apps (327 distinct commands, all listed)
```

## 亮点

| 领域 | 你得到什么 |
|------|--------------|
| 启动 | OCBL——树内引导加载器：混合 BIOS + UEFI ISO、16→32→64 位长模式、动态磁盘扫描、带 10 秒倒计时的启动菜单（3.0.0 链中没有 GRUB） |
| 内存 | 引导内存映射之上的 PMM 位图、4 级 VMM、经 #PF 真实增长的 kmalloc 堆 |
| CPU | 抢占式优先级 + 轮转调度器、带 IST 栈的 256 门 IDT、100 Hz PIT + HPET/PM-timer/TSC 时源、LAPIC |
| Ring 3 | ELF 加载器、54 个系统调用、信号、fork/exec/管道/select/mmap、动态链接（树内 ld.so、PIE、dlsym）；SYS_L1SVC + SYS_NETCMD 服务桥 |
| 存储 | AHCI、ATA/ATA-DMA、NVMe、virtio-blk、USB MSC、SCSI（LSI）；带 LFN 的 FAT32、exFAT、ext4、ramfs；GPT/MBR 分区；A/B 槽位 |
| 网络 | e1000/e1000e/igb/ixgbe/rtl8139/rtl8169 家族/BCM57xx 驱动、带拥塞控制的 ARP/IPv4/ICMP/UDP/DNS/TCP、套接字、防火墙、HTTPS 客户端（TLS 1.2/1.3 + X.509 链）、SSH 客户端 + sshd |
| USB | UHCI、OHCI、EHCI、xHCI；大容量存储、HID、串口、音频类 |
| 媒体 | HDA / AC97 / SB16 / ES1370 / virtio sound；带 MJPEG 的 UVC 摄像头 |
| 平台 | ACPI（FADT/DSDT/MCFG、真实 AML 遍历器、S3 挂起/恢复）、Intel TCO + ACPI WDAT 硬件看门狗、HPET、i2c/SMBus |
| Shell | ush（Ring 3，默认启动项）：316 个注册表应用 + 12 个内建，带管道/重定向/环境变量/别名/作业；L0 里零条命令 |
| 大应用 | 8 个合并应用（`update`、`disk-tool`、`net-tool`、`sound-tool`、`files`、`sysdiag`、`hwinfo`、`power`）：带跨域修复的意图向导 + `direct` 透传 + 经典逐字分发；破坏性路径由重输 + y/N 双重确认防护 |
| TUI | 桌面、任务栏、菜单、表单、编辑器、系统应用——依托 L1SVC tui 服务的 Ring-3 程序，外加中文控制台层（16x16 字体、拼音 IME） |
| 可靠性 | 崩溃转储到串口 + /etc crashlog、带轮转 + 级别 + 过滤的内核日志、健康监视器（CPU/内存/任务/IO + JSON 导出）、带 SHA256 + 签名与回滚的 OTA |
| OCBL | 树内引导加载器（`ocbl/`）：BIOS stage 1（El Torito / MBR）+ UEFI 入口、启动菜单、安装器目标（`ocbl-install`） |
| OCIRE | 独立恢复内核（`ocire/`）：与 OCOS 零代码共享的第二个 L0，从自己的 ISO 独立启动，把镜像存放在 OCOS 无法读写的隔离分区（见 `docs/dev/ocire.md`） |

## 快速开始

```
# build (Linux): needs gcc nasm xorriso mtools grub-common
#               grub-pc-bin grub-efi-amd64-bin zip python3
tools/build.sh iso

# run it
qemu-system-x86_64 -m 512M -cdrom build/opencube.iso \
    -netdev user,id=n1 -device e1000,netdev=n1

# inside the guest (the default boot entry is the ring-3 ush shell)
ush> hwinfo            (wizard: what hardware is this machine?)
ush> update            (wizard: network -> A/B -> DNS -> check -> install)
ush> help -a           (all 316 registry programs)
ush> dhcp
ush> ping 10.0.2.2
ush> lsblk             (or: disk-tool, and pick it from the menu)
```

用 UEFI 而非 BIOS：`make run-uefi`。Windows 宿主机：`build.ps1`
（WSL2/MSYS2）。完整指南：[BUILDING.md](BUILDING.md)。

## 下载

两个频道出自同一条字节可复现流水线——都在
[GitHub releases 页](https://github.com/cubestudio-dev/OpenCubeOS/releases)
并镜像在[网站下载页](https://ocos.cubestudio.cn/download.html)：

| 频道 | 资产 |
|---------|--------|
| **development preview** | `opencube-<version>.iso`（启动 OCBL → OCOS → ush） |
| **2.2.0**（stable，2.x 线） | `opencube-2.2.0.iso` · `opencube-2.2.0-src.zip`（确定性源码）· `opencube-2.2.0-update.tar.gz`（OTA） |

每份发布说明携带每个资产的 SHA256；网站、
Release 与私有镜像持有逐字节一致的副本。

## 文档

- [BUILDING.md](BUILDING.md)——在 Linux/Windows 上构建、QEMU、
  交叉编译（ARM64/RISC-V shell）、可复现验证
- [ARCHITECTURE.md](ARCHITECTURE.md)——L0/L1 架构，自顶向下
- [INTERFACES.md](INTERFACES.md)——按归属划分的命令面和 L1SVC 服务表
  （从树生成：`make api-docs`）
- [FAQ.md](FAQ.md)——常见问题
- [CONTRIBUTING.md](CONTRIBUTING.md)——基本规则与 PR 门槛
- 完整文档中心（带大应用
  指南的用户手册、开发者手册、驱动上线指南、内部机制）：
  **https://ocos.cubestudio.cn/docs/**

## 数据

下列全部数字在构建时由机器核实（`make api-docs` 写入
`docs/data/*.json`；每项都附上 README 的核实命令）：

- **源代码**：902 个文件、208,906 行——ocos/（内核、驱动、服务、
  interface、l1apps）+ ocbl/ + ocire/，含头文件，不含生成的数据块
  （生成器的口径：`tools/gen_api_docs.py` 的 `STAT_DIRS`/`STAT_EXCLUDE`）。
  核实：
  `python3 tools/gen_api_docs.py && python3 -c "import json;d=json.load(open('docs/data/stats.json'));print(sum(v['lines'] for v in d['dirs'].values()))"`
- **命令**：327 条不同的命令——316 个 ring-3 注册表应用（一条命令 =
  一个应用 = `ocos/l1apps/` 下一个文件夹，8 个合并的大应用也在其中；
  316 个全部列在 `help -a`）+ 12 个 ush 内建（`help` 既是注册表程序
  又是内建，只计一次）+ L0 中 0 条。9 个 TUI 子启动器文件夹（`tui`、
  `tui-test`/`tui-hw`/`tui-net`/`tui-sysinfo`/`tui-time`/`tui-drv`/
  `tui-sys`/`tui-ext`）在默认的 `CONFIG_TUI=n` 配置下不构建
  （`CONFIG_TUI=h` 会注册它们并把它们从列表中隐藏）。命令计数下限由
  回归门强制执行（>= 292）。
- **L1SVC 服务面**：20 个类别 / 239 个编号 op——精确表格见
  [INTERFACES.md](INTERFACES.md)。
- **系统调用**：54——核实：
  `grep -c '#define SYS_' ocos/services/sysapi/interface/svc_sysapi_syscall.h`
- **CI**：每次推送都保持绿色——构建、ISO、软件包、宿主机测试与
  可复现性门（`.github/workflows/build.yml`）。

## 许可

Apache 2.0——见 [LICENSE](LICENSE)。每个源文件携带
`SPDX-License-Identifier: Apache-2.0`。

Copyright 2026 cubestudio-dev &lt;cubestudio@qq.com&gt;
