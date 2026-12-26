<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- GENERATED zh mirror of the repository-root FAQ.md - maintained by
     tools/docs/gen_zh_root.py (translation memory tools/docs/zh_root_tm.json);
     the source of truth is the root file. Entries: 9, translated in full: 9,
     title only: 0, body only: 0, English verbatim: 0, source already Chinese: 0 -->

# FAQ - Open Cube OS

常见问题，答案来自真实代码库。
凡引用某个限制之处，都点名了定义它的头文件。

## 项目

**Open Cube OS 是什么？**
一个从零写起的 x86_64 内核（"L0"），提供服务——内存、调度、VFS、
网络、驱动——没有任何交互式用户面，外加一个 ring-3 应用层
（"L1"），其默认启动入口是 ush 用户 shell。它从一个混合 BIOS+UEFI
ISO 启动，给你 **327 条不同的命令**（316 个 ring-3 注册表程序 + 12 个
ush 内建，`help` 两者皆是、只计一次）去查看和控制机器。

**这个 "L0 / L1" 是什么？**
两个环：

- **L0 = 提供服务。** 本仓库的内核一半（`ocos/kernel`、
  `ocos/drivers`、`ocos/services`、`ocos/interface`）：完整的
  服务内核、驱动与服务实现——没有任何交互式用户面（2.x 的 `oc>`
  恢复 shell 已在 3.0.0-WP03 中删除）。
- **L1 = 使用服务。** 经扩展面触达 L0 能力的 ring-3 应用：编号的
  L1SVC op 表（20 个类别 / 239 个 op，
  `ocos/services/sysapi/interface/svc_sysapi_l1svc.h`）加上经典
  syscall。`ocos/l1apps/` 在树内携带 L1 一侧：316 个 ring-3 程序，
  从 `ush`（唯一 `OC_L1_APP_DECL` 的应用，默认启动入口）到编辑器、
  合并的大应用与测试电池。

设计原则是"一切皆可扩展"：驱动、服务或 L1 应用，在实现它的文件里
声明即加入（`OC_*_DECL`，见 ARCHITECTURE.md——没有注册调用点）。

**它是 Linux 吗？**
不是。不是分支，不是发行版。系统源码的每一行（按
`docs/data/stats.json` 的 `make api-docs` 口径为 195,669 行：内核、
驱动、服务、启动链与 ring-3 程序）都是 Apache 2.0 下的原创代码。
它不运行 Linux 二进制；它运行自己的小型 ELF 用户程序（见
`ocos/l1apps/` 与 `run` 命令）。

**什么许可证？**
Apache 2.0（见 `LICENSE`）。每个源文件都携带
`SPDX-License-Identifier: Apache-2.0` 头。

## 启动

**怎么启动它？**
```
qemu-system-x86_64 -m 512 -cdrom opencube-<version>.iso
```
或把 ISO 写进 U 盘启动真机。ISO 是混合的：legacy BIOS
（El Torito）和 UEFI（EFI 启动镜像）一样能启动——
`make run-bios` / `make run-uefi` 做 QEMU 变体。默认启动
落进 Ring-3 的 `ush>` 提示符；`exit` 掉入 2.x 的 `oc>`
恢复 shell（3.0.0 中已删除）。

**需要硬盘吗？**
不需要。ISO 自包含启动（内核作为 multiboot2 模块挂载）。
磁盘只在你想要 A/B 更新槽位、/etc 持久卷或 `install`
命令的目标盘时才有意义。

**为什么启动菜单显示 slot A / slot B / slot ISO？**
那是 A/B 更新方案（`services/ota/ota_ab.{c,h}`）。GRUB 读
启动槽位标志并启动活动槽位；`abcfg`/`ab_partition_test`
和 OTA 命令在系统内控制它。

## Shell

**有多少条命令？**
327 条不同的命令：`ocos/l1apps/` 下的 316 个 ring-3 注册表程序
（在 `ush>` 提示符下 `help -a` 全部列出）加上 12 个 ush 内建
（`help` 既是注册表程序又是内建；含作业控制三件套）。在客户机里
现场核实，或 `make api-docs` 后读 `docs/data/commands.json`。v1.0.0
基线的 233 条命令被整体映射——见 `INTERFACES.md` 第 1c 部分的
兼容表。

**完整的命令列表在哪？**
在 `ush>`：`help -a`（按字母序）、`help -w`（按工作包）、`help`
（短列表）。ush 内：`help`。`docs/manual/dictionary/` 下的参考文档
覆盖默认构建的每一条命令（两种语言）。

**为什么所有系统字符串都是英文？**
控制台与内核路径在设计上就是 ASCII（见 `CONTRIBUTING.md` 基本
规则 1）；存在独立的中文控制台/TUI 层（`chinese/` 树，`chinese`
命令），但系统自身的字符串为硬件兼容保持 ASCII。

## 限制与设计选择

**它需要多少 RAM？**
它在 512 MiB 的 QEMU 客户机中可以从容运行。物理内存管理器解析 multiboot2 内存映射，并管理引导加载程序所报告的一切内存；PMM 中没有固定的上限。

**为什么定时器是 100 Hz？**
PIT 被编程为 100 Hz（`core/core_timer.h`）——10 ms 的节拍驱动调度器的轮转时间片和软定时器轮。此外还支持 HPET 和 TSC 作为时间源（`hpet`、`pmtimer`、`tsc` 命令），但 PIT 仍然是节拍源。

**命令可以被移除吗？**
不会悄悄移除——接口契约规定命令面只会增长；任何真正的删除都必须在删除登记簿中声明（`INTERFACES.md` 第 2d 部分；v2.0.0 代码树只移除了五个 init/probe 接线条目，每一条都连同其替代项一并声明）。L0 不再注册任何命令（2.x 的 L0 shell 及其上限已不复存在）；ring-3 程序注册表（`ocos/kernel/userprogs_data.h`）由 `tools/gen_userprogs.py` 生成，而回归门禁强制执行下限（>= 292）。

**我的文件放在哪里？**
默认是 `ramfs`（在内存中，易失）；你挂载或格式化的 FAT32 / exFAT / ext4 卷（`mkfs.fat32` 等，来自 ush）是持久的；32 MiB 的 `/etc` 卷保存跨重启的配置（`etc.img`、`opencube.conf`）。

## 网络

**网络栈做什么？**
以太网 + ARP + IPv4 + ICMP + UDP + DNS + TCP（带拥塞
控制）、用户程序套接字、HTTPS 客户端（TLS 1.2/1.3，
RSA/EC 证书验证）、SSH 客户端，以及 SSH *服务器*
（客户机上的 `sshd`，密钥在 /etc 卷上）。NIC 层支持
e1000/e1000e/igb/ixgbe/rtl8139/rtl8169（rtl8168/8125/810x
家族）和 BCM57xx 网卡；QEMU 默认的 `-device e1000` 开箱
即用。

**QEMU 里怎么联网？**
```
qemu-system-x86_64 -m 512 -cdrom opencube.iso \
    -netdev user,id=n1 -device e1000,netdev=n1
```
然后在客户机里：`dhcp`、`ping 10.0.2.2`、`wget 10.0.2.2`、
`dns example.com`。

## 调试

**怎么看内核日志？**
`dmesg`（环形缓冲）、`logcat`（实时跟随）、`logctl`（级别
控制与过滤）——日志子系统是 `services/klog/lib_klog.{c,h}`，
带轮转（/etc 卷上的 `kernel.log`、`kernel.log.1`、…）。

**它在我的机器上三重故障 / 重启——怎么办？**
带 `-serial file:log.txt` 启动，读最后一条没有打印 `OK`
的自检行；那就是失败的子系统。崩溃恢复路径
（`crashtest`、`dumpinfo`、/etc 卷上的 crashlog）带寄存器
转储捕获 panic。

**怎么带调试符号构建？**
默认构建已经带 `-g` 并链接，然后从最终 ELF 剥离调试
符号；`strip` 之前的构建工件在流水线期间留在 `build/`
里（`opencube_base.elf`）。

## 构建与可复现性

**构建可复现吗？**
是——`make reproducible-check` 从干净状态构建内核两次并逐
字节比较 ELF；它必须打印 `PASS`。树中没有
`__DATE__`/`__TIME__`/`__TIMESTAMP__` 宏，链接顺序固定，
`strip` 移除携带路径的节。源码 zip 是确定性的
`git archive`（树序、提交 mtime、索引权限）。OTA 包内嵌
构建日（UTC）——按设计它一天之内可复现。

**对业余内核来说 CI 为什么重要？**
CI 门禁（`.github/workflows/build.yml`）是可移植的真相：
runner 上更严格的 GCC、更新的 binutils 或更新的 GRUB
会拒绝本地工具链默默接受的东西——2.0.0 发布就是这样
发布了本地能编译、CI 上不能的源码（端口约束汇编、退役的
GRUB 模块、C23 的 `bool` 关键字；全部在 2.1.0 修复）。
自 2.1.0 起门禁是硬的：发布 tag 必须指向 CI 绿的提交。

**Windows？**
`build.ps1` 经 WSL2（推荐）或 MSYS2 工具链驱动同一流水线
——见 `BUILDING.md`。

## 扩展

**怎样写一个 L1 扩展？**
读 `docs/l1/`（树内指南集：overview、surface map、app anatomy、
writing-apps、solib loader，以及 driver block/nic/snd、ota、
watchdog-health、tui-ext 与 wizard-library 指南）。编号的 L1SVC 面
（20 个类别 / 239 个 op）定义在
`ocos/services/sysapi/interface/svc_sysapi_l1svc.h`；每个服务的头
文件记录在 `INTERFACES.md`，而 tui-ext、watchdog/health 与
wizard-library 这些扩展点在 `docs/l1/` 下各有自己的指南。

**我能从用户程序添加自己的 shell 命令吗？**
不能靠注册调用——自 3.0.0 起 shell 就是 ring-3 的 `ush`，一条命令
本身就是 ring-3 程序（`ocos/l1apps/` 下一个文件夹，见
`docs/l1/writing-apps.md`；2.x 的 `l1_ext.h` register 类钩子已不在）。
动态加载器支持 L1 共享对象（`.so`，`ocos/l1apps/ld_so.c`；在客户机里
试试 `so_test` 与 `dlsym_test`）。
