<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- GENERATED zh mirror of the repository-root README.md - maintained by
     tools/docs/gen_zh_root.py (translation memory tools/docs/zh_root_tm.json);
     the source of truth is the root file. Entries: 9, translated in full: 9,
     title only: 0, body only: 0, English verbatim: 0, source already Chinese: 0 -->
<div align="center">

# Open Cube OS

<!-- 这里不需要再加入状态信息，修改其他部分即可！ -->

**一个从零编写的 x86_64 内核，一路引导进入 ring 3。**

当前 Release：**3.0.0-WP-11b-realtek-wired-nic-fix5**——Realtek 有线网卡 Release 的第五个补充包。此前的包留下的未结项在本包闭合：有效载荷之前先枚举 PCI 总线，i6300ESB 看门狗继电器在 BIOS 与 UEFI 启动下都已上膛；更新源的每次取回带防缓存查询，上一版的下载件在一个周期内保留在历史下载区；PMM 位图的每个写入者都在中断保护下运行；OCBL 菜单在 OVMF 下接受按键，其 EFI 形态驱动传统 IDE 槽位；`execve` 接受绝对路径；`read` 与 `SYS_READLINE` 的按键等待改为定时器阻塞；`kill` 返回正确的错误码；用户指针、`mprotect` 与 fork 复制路径遵守用户窗口；WP-12 的门禁重新测得 14/14。树里的三个磁盘启动电池重新运行，它们发现的缺陷已修复：启动时识别出 A/B 更新磁盘；配置读取回退到编译默认值，只读介质上的 `config set` 在本次会话内有效；更新向导可以完成安装；复位停滞的光驱重试后完成注册；AML 解释器保住所加载 DSDT 的取值（S3 至 S5 睡眠状态重新解析得出）。发布链在发布任何内容之前核对 tag 与资产来源记录、报告点名的证据与 CI 粒度记录；边界扫描遇到工作环境的痕迹即终止，公开树只保留最小的发布证据（完整日志在仓库之外归档）。每一个记录过的问题在 NAK 规范的问题命名下都有一个编号并列在台账里（`tools/audit/issue_ledger.py`：150 条，旧编号保留）；没有遗留的已立项（未修）条目——环境限制 3 条、真机待验 6 条与未修 1 条如实标注。环境限制（MSI/MSI-X、多队列/RSS、RTL8169/8168/8125/8126/810x 各代——QEMU 没有对应的型号）仍为 **有待真机验证**（真机待验）。一个纯 L0 服务内核（L0 内没有 shell、没有 TUI、没有输入法），带驱动框架（设备树、电源钩子、热插拔、故障隔离、确定性的初始化顺序）；**316 个 ring 3 程序**位于 `ocos/l1apps/` 之下、由 `help -a` 列出，围绕 **8 个合并的巨型应用**（`update` / `disk-tool` / `net-tool` / `sound-tool` / `files` / `sysdiag` / `hwinfo` / `power`）组织，每个应用既是一个意图向导，*也是*对其下每一条经典命令的原样分发。稳定线：**2.2.0**（2.x 世界的最后一个正式 Release，为参考与真机稳定性而保留）。见 [Releases](https://github.com/cubestudio-dev/OpenCubeOS/releases)。

`ush>` 是提示符。一切皆可扩展。

[网站](https://ocos.cubestudio.cn/) · [文档](https://ocos.cubestudio.cn/docs/) · [下载](#downloads) · [构建](BUILDING.md) · [架构](ARCHITECTURE.md) · [接口参考](INTERFACES.md)

</div>

---

## 它是什么

Open Cube OS 是 **L0 + L1**：

- **L0 提供服务。** 一个纯服务内核——启动链、核心机制、驱动、根服务与编号接口。3.0.0-WP03 彻底删除了 L0 的用户面（2.x 的 `oc>` 恢复 shell、内核内 TUI、输入法引擎）；L0 的启动在 `L0 ready, waiting for L1` 处结束，随后把机器交给默认的 ring 3 入口。
- **L1 使用服务。** `ocos/l1apps/` 下的 316 个 ring 3 程序（一条命令 = 一个应用 = 一个文件夹，每一个都由 `help -a` 列出）：默认启动项是 `ush` 用户 shell（**327 条不同命令 = 316 个注册表应用 + 12 个 ush 内建命令，`help` 兼属两者、只计一次；L0 内零条命令**；9 个 TUI 子启动器文件夹在默认的 `CONFIG_TUI=n` 配置下不参与构建），此外还有 TUI 桌面、编辑器、中文控制台 + 拼音输入法——以及 8 个合并的巨型应用，它们为整个界面提供了一扇基于意图的正门：带自动检测与跨域修复的无参数向导（`update` 向导会先通过 DHCP 修复缺失的 IP、通过 `abdisk` 修复缺失的 A/B 磁盘，然后才去检查更新）、`direct` 显式直通，以及经典命令的原样分发，功能零损失。

- **不是 Linux 的分叉。** 196,782 行原创 C/汇编代码，分布在 898 个文件中，采用 Apache 2.0 许可（验证：见下文 *数据*）。
- **凡是 PC 平台所到之处都能启动：** 一个 BIOS + UEFI 混合 ISO，经由树内自带的引导加载器 OCBL 启动（512 字节的实模式第 1 阶段 / EFI 入口，16→32→64 位长模式，动态磁盘扫描）——512 MiB 内存即可从容运行，磁盘可选。
- **一个真正的内核：** 抢占式调度器、4 级分页、带 54 个系统调用的 ring 3 用户程序、建立在 FAT32/exFAT/ext4/ramfs 之上的 VFS、带 TLS 1.2/1.3 与 SSH（客户端*和*服务端）的完整 TCP/IP 协议栈、通过 `OC_DRIVER_DECL` 声明、分属六个硬件家族（块设备、网卡、声卡、SD、USB、无线）外加一个占位的 42 个驱动——位于驱动框架（设备树、电源钩子、热插拔、故障隔离）之上，此外还有崩溃转储、硬件看门狗（Intel TCO / ACPI WDAT）、OTA A/B 更新，以及 WP07a 启动状态监视器：六个启动阶段记录到一个固定状态区、逐阶段的看门狗预算，以及一条 BOOT_FAILED 事后记录，OCIRE 在重启后读取它并打印停滞点与修复建议。
- **设计上诚实：** 如果 ring 3 世界无法启动，L0 会如实说明并停机——指引是重启或使用 OCBL 启动菜单（刻意不提供可供退回的 L0 shell）。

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

以 UEFI 代替 BIOS：`make run-uefi`。Windows 宿主机：`build.ps1`（WSL2/MSYS2）。完整指南：[BUILDING.md](BUILDING.md)。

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

下列所有数字均在构建时由机器核实（`make api-docs` 写出 `docs/data/*.json`；每项都引用了 README 的验证命令）：

- **源代码**：196,782 行，分布在 898 个文件中——ocos/（内核、驱动、服务、接口、l1apps）+ ocbl/ + ocire/，含头文件，不含生成的数据块（生成器的统计口径：`tools/gen_api_docs.py` 的 `STAT_DIRS`/`STAT_EXCLUDE`；该数字在未构建的检出中与在任何一次构建之后都相同。直到 WP-11b-fix3，排除模式点名的是重构前的文件，于是六个生成的数据块
  - 13,243 行 - 被计入，已构建与未构建的代码树的总数因此不同；更早的各个发布包给出的数字包含它们）。验证：`python3 tools/gen_api_docs.py && python3 -c "import json;d=json.load(open('docs/data/stats.json'));print(sum(v['lines'] for v in d['dirs'].values()))"`
- **命令**：327 条不同命令——316 个 ring 3 注册表应用（一条命令 = 一个应用 = `ocos/l1apps/` 下的一个文件夹，包含 8 个合并的巨型应用；全部 316 个都由 `help -a` 列出）+ 12 个 ush 内建命令（`help` 既是一个注册表程序又是内建命令，只计一次）+ L0 内 0 条。9 个 TUI 子启动器文件夹（`tui`、`tui-test`/`tui-hw`/`tui-net`/`tui-sysinfo`/`tui-time`/`tui-drv`/`tui-sys`/`tui-ext`）在默认的 `CONFIG_TUI=n` 配置下不参与构建（`CONFIG_TUI=h` 会注册它们并把它们从列表中隐藏）。命令数量的下限由回归门禁强制执行（>= 292）。
- **L1SVC 服务面**：20 个类别 / 239 个编号操作——精确的表格见 [INTERFACES.md](INTERFACES.md)。
- **系统调用**：54 个——验证：`grep -c '#define SYS_' ocos/services/sysapi/interface/svc_sysapi_syscall.h`
- **CI**：每次推送都为绿色——构建、ISO、软件包、宿主机测试与可复现性门禁（`.github/workflows/build.yml`）。

## 许可

Apache 2.0——见 [LICENSE](LICENSE)。每个源文件都带有 `SPDX-License-Identifier: Apache-2.0`。

版权所有 2026 cubestudio-dev &lt;cubestudio@qq.com&gt;

## AI 声明

该项目由 AI 辅助开发。
