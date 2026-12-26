---
title: "v3.0.0-WP-11b-realtek-wired-nic — Open Cube OS 3.0.0-WP-11b-realtek-wired-nic (build 634)"
---

# v3.0.0-WP-11b-realtek-wired-nic：Open Cube OS 3.0.0-WP-11b-realtek-wired-nic (build 634)

| | |
|---|---|
| **版本号** | `v3.0.0-WP-11b-realtek-wired-nic` |
| **日期** | 2026-12-23 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-11b-realtek-wired-nic |
| **资产** | 4 个 |

> 本页正文直接取自该 GitHub Release 的原始 body，未做改写：Release 正文原样保留，其后附完整的中文译文（`### 中文摘要` / `### 中文全译`）。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release 正文（原文照录）

### Open Cube OS 3.0.0-WP-11b-realtek-wired-nic

Build **634** (derived from `git rev-list --count HEAD + 21`, not hand-written).

### Realtek wired NICs

Two drivers cover the Realtek wired line. `drv_net_rtl8139.c` drives RTL8139/8100 in
non-Plus mode (the existing receive path is kept; INTx binding, link speed/duplex/flow
control, station address writes, multicast filter and the missed-frame counter were
added). `drv_net_rtl8169.c` is the C+ descriptor-ring driver for RTL8169/8110,
RTL8168B..FP / RTL8111, RTL8125A/B/BP/D, RTL8126A and RTL810x: chip identification
from `TxConfig`, per-generation initialisation, MSI-X / MSI / INTx bound through the
WP-09a bus layer, four receive queues + RSS (40-byte key, 128-entry redirection table,
read-back gate) on the chips that have them, station address, multicast, tally counters,
error recovery and S3 resume.

Every register constant carries an inline source tag. **A-grade** constants come from
Realtek datasheets (chapter + text line); **B-grade** ones come from the Linux v6.12 and
vendor reference drivers (file + line) because Realtek published no register manual for
RTL8168C and later, RTL8125 and RTL8126. Nothing GPL was copied: the reference sources
were read for behaviour only and stay outside the repository.

### What is verified and what is not

QEMU has exactly one Realtek model, `rtl8139`. Everything below under "tested" ran on
that model. **Every other Realtek family is source-reviewed only and is 真机待验
(pending real hardware)** - including MSI/MSI-X delivery and the four-queue + RSS path,
which no QEMU model can exercise. A wrong B-grade assumption shows up as a probe failure
or a read-back gate that falls back to one queue and says so in the status line.

### Three stock TCP-stack defects found and fixed

The 4-stream throughput shape failed intermittently on the RTL8139 model. Serial traces
and packet captures attributed all of it to the stock stack, none of it to the driver:

1. **The 10 ms timer poll raced a thread's send sequence.** The same bytes went out
   twice, `SND.NXT` ran ahead of what had been sent, and a lost SYN-ACK could not be
   recovered. A thread-context send sequence now owns its connection; the interrupt poll
   leaves owned connections alone and holds frames for them until the next round.
2. **A segment that filled the receive buffer to its last byte was dropped without an
   ACK.** Capture: the guest advertised `win=1356`, the peer sent exactly 1356 bytes, the
   guest never acknowledged, and from then on every full-size segment arrived ahead of a
   hole - one segment per peer RTO. The comparison now accepts an exact fit and the
   advertised window keeps 64 bytes back.
3. **`tcpstats` overflowed a 120-byte line buffer** once a connection was in the table;
   the kernel took a #GP. The buffer is 320 bytes with the bound stated.

### User-visible changes

- `ifconfig hw aa:bb:cc:dd:ee:ff` writes the station address of the active NIC through
  its driver (read back and verified; multicast and all-zero addresses are refused).
- `rtl8126` and `rtl8126_test` for the RTL8126A (5GbE) family.
- `<rtl family>_test mq on|off` switches the receive layout (four queues + RSS, or one
  queue) of every RTL8168/8125/8126/810x chip that is up - the way out on a machine where
  the not-yet-hardware-verified multi-queue path misbehaves.
- Two bus-layer fixes: an INTx-only entry (`bus_pci_irq_alloc_intx`) and the byte order of
  the Interrupt Line / Pin fields.
- `make all` regenerates the L0 translation table (76 new keys stayed untranslated in a
  clean build).

### Gates on the final tree

| Gate | Result |
|---|---|
| Four-component build (`make all`, OCBL, OCSE, OCIRE) | **0 errors 0 warnings** |
| L1 regression | **33/33 OK** on the default NIC and on `rtl8139` |
| Strict start matrix | **BIOS + UEFI GREEN** under `-cpu qemu64,enforce -machine vmport=off -boot strict=on` |
| Throughput on `rtl8139` | single stream 64 MiB and 4 streams x 16 MiB, **100% byte verification** each |
| HTTPS E2E | **8/8 PASS** |
| SSH E2E | **5/5 PASS** with SSH keys provisioned; on a factory-fresh config volume the first-boot key generation exceeds the gate's listen budget under TCG (KI-WP11B-14) |
| `dhtest` | ran to completion once in about 5 min (5/5) |
| 60-boot fork stress | **59/60**; boot 36 stopped in a fork-time kernel fault that predates this package (KI-WP11B-11) |
| ARP / DHCP / DNS / ICMP / HTTP | pass on `rtl8139` |
| Release build (`tools/build_release.sh --deep`) | clean build, **reproducible ELF**, BIOS + UEFI boot gates, 31/31 regression checks (the pre-3.0.0 watchdog-logging gate stays at 7/14, KI-WP10D-05) |

### Known issues carried, not fixed here

- **KI-WP11B-11** (KI-WP11A-20 class): about 1 in 60 boots - more under host load -
  takes a #GP/#PF in `copy_user_address_space()` while forking and the kernel halts.
  MM-owned code; needs a page-table lifetime review.
- **KI-WP11B-15**: `ifconfig` / `netstat` packet counters stay 0 on every registered
  NIC driver (the counters are only maintained on the legacy virtio/e1000 paths).
- **KI-WP11B-12**: network timeouts count ticks at 1024 Hz but compute with
  `OC_TIMER_HZ = 100`, so every tick-based budget is about ten times shorter than its
  comment says.
- **KI-WP11B-13**: cold-ARP connects, loss recovery at one segment per peer RTO on a
  real link, VLAN filtering, TX checksum offload and TSO/LRO are not implemented (no
  stack interface for them).

### Assets

- `opencube-3.0.0-WP-11b-realtek-wired-nic.iso` - bootable ISO (BIOS + UEFI)
- `ocse-3.0.0-WP-11b-realtek-wired-nic.iso` - install-environment ISO
- `opencube-3.0.0-WP-11b-realtek-wired-nic-update.tar.gz` - OTA update package
- `opencube-3.0.0-WP-11b-realtek-wired-nic-src.zip` - deterministic source zip

SHA256 digests of the four assets are in the asset digests of this release and on the
download page.

### 中文摘要

构建 **634**（由 `git rev-list --count HEAD + 21` 推导，非手写）。

**Realtek 有线网卡。** 两个驱动覆盖 Realtek 有线产品线。`drv_net_rtl8139.c` 以非 Plus 模式驱动 RTL8139/8100（原有的接收路径保留；新增了 INTx 绑定、链路速率/双工/流控、站点地址写入、多播过滤器和漏帧计数器）。`drv_net_rtl8169.c` 是面向 RTL8169/8110、RTL8168B..FP / RTL8111、RTL8125A/B/BP/D、RTL8126A 与 RTL810x 的 C+ 描述符环驱动：由 `TxConfig` 识别芯片、按芯片世代分别初始化、MSI-X / MSI / INTx 经 WP-09a 总线层绑定、在具备这些能力的芯片上启用四个接收队列 + RSS（40 字节密钥、128 项重定向表、读回门控）、站点地址、多播、统计计数器、错误恢复与 S3 恢复。

每个寄存器常量都带有内联的来源标注。**A 级**常量来自 Realtek 数据手册（章节 + 文本行）；**B 级**常量来自 Linux v6.12 与厂商参考驱动（文件 + 行），因为 Realtek 没有为 RTL8168C 及之后的芯片、RTL8125 与 RTL8126 发布寄存器手册。没有复制任何 GPL 内容：参考源码只为确认行为而阅读，并且留在仓库之外。

**已验证的与未验证的。** QEMU 恰好只有一种 Realtek 模型，即 `rtl8139`。下文凡标为“已测”的内容都在这个模型上运行过。**其余每一个 Realtek 家族都只做了源码级核对，真机待验**——包括没有任何 QEMU 模型能够运行的 MSI/MSI-X 投递与四队列 + RSS 路径。错误的 B 级假设会表现为探测失败，或者读回门控回落到单队列并在状态行里说明。

**发现并修复了原有 TCP 栈的三处缺陷。** 4 流吞吐这一形态在 RTL8139 模型上间歇性失败。串口踪迹与抓包把失败全部归因于原有 TCP 栈，没有一处归因于驱动：

1. **10 ms 定时器轮询与线程的发送序列发生竞争。** 同样的字节被发出去两次，`SND.NXT` 超前于实际已发送的内容，丢失的 SYN-ACK 无法恢复。现在由线程上下文的发送序列拥有自己的连接；中断轮询不去动已被拥有的连接，并为它们扣住帧，直到下一轮。
2. **把接收缓冲区填到最后一个字节的报文段被丢弃，且没有回 ACK。** 抓包：客户机通告 `win=1356`，对端恰好发来 1356 字节，客户机始终没有确认，从此每个满尺寸报文段都到达在一个空洞之前——对端每过一个 RTO 才到达一个报文段。现在比较逻辑接受恰好填满的情形，通告窗口则少通告 64 字节。
3. **`tcpstats` 溢出了一个 120 字节的行缓冲区**——一旦有连接进入表中就会发生；内核触发 #GP。缓冲区现为 320 字节，界限已写明。

**用户可见的变化。**

- `ifconfig hw aa:bb:cc:dd:ee:ff` 经其驱动写入活动网卡的站点地址（回读并验证过；多播地址与全零地址被拒绝）。
- 面向 RTL8126A（5GbE）家族的 `rtl8126` 与 `rtl8126_test`。
- `<rtl family>_test mq on|off` 切换每颗已启用（up）的 RTL8168/8125/8126/810x 芯片的接收布局（四队列 + RSS，或单队列）——在尚未经硬件验证的多队列路径行为异常的机器上，这是逃生口。
- 两处总线层修复：仅有 INTx 的入口（`bus_pci_irq_alloc_intx`），以及 Interrupt Line / Pin 字段的字节序。
- `make all` 重新生成 L0 翻译表（在干净构建中有 76 个新键保持未翻译）。

**最终树上的门禁。**

| 门禁 | 结果 |
|---|---|
| 四组件构建（`make all`、OCBL、OCSE、OCIRE） | **0 错误 0 警告** |
| L1 回归 | 在默认网卡与 `rtl8139` 上均 **33/33 OK** |
| 严格启动矩阵 | 在 `-cpu qemu64,enforce -machine vmport=off -boot strict=on` 下 **BIOS + UEFI GREEN** |
| `rtl8139` 上的吞吐 | 单流 64 MiB 与 4 流 x 16 MiB，各 **100% 字节校验** |
| HTTPS E2E | **8/8 PASS** |
| SSH E2E | **5/5 PASS**（已置备 SSH 密钥）；在出厂全新的配置卷上，首次启动的密钥生成超出了该门禁在 TCG 下的监听预算（KI-WP11B-14） |
| `dhtest` | 完整跑完一次，约 5 分钟（5/5） |
| 60 次启动 fork 压力测试 | **59/60**；第 36 次启动停在一次 fork 时的内核故障中，该故障早于本包（KI-WP11B-11） |
| ARP / DHCP / DNS / ICMP / HTTP | 在 `rtl8139` 上通过 |
| 发行构建（`tools/build_release.sh --deep`） | 干净构建、**可复现 ELF**、BIOS + UEFI 引导门禁、31/31 回归检查（3.0.0 之前的看门狗日志门禁仍为 7/14，KI-WP10D-05） |

**随包携带、此处未修的已知问题。**

- **KI-WP11B-11**（KI-WP11A-20 一类）：约每 60 次启动有 1 次——宿主机有负载时更多——在 fork 时于 `copy_user_address_space()` 中触发 #GP/#PF，内核停机。属于 MM 负责的代码；需要一次页表生命周期审查。
- **KI-WP11B-15**：`ifconfig` / `netstat` 的包计数在每个已注册的 NIC 驱动上都保持为 0（计数器只在遗留的 virtio/e1000 路径上维护）。
- **KI-WP11B-12**：网络超时按 1024 Hz 计数 tick，计算却用 `OC_TIMER_HZ = 100`，于是每个基于 tick 的预算都比其注释所说的短约十倍。
- **KI-WP11B-13**：冷 ARP 连接、真实链路上每个对端 RTO 只恢复一个报文段的丢包恢复、VLAN 过滤、TX 校验和卸载与 TSO/LRO 均未实现（网络栈没有供它们使用的接口）。

**资产。**

- `opencube-3.0.0-WP-11b-realtek-wired-nic.iso` - 可引导 ISO（BIOS + UEFI）
- `ocse-3.0.0-WP-11b-realtek-wired-nic.iso` - 安装环境 ISO
- `opencube-3.0.0-WP-11b-realtek-wired-nic-update.tar.gz` - OTA 升级包
- `opencube-3.0.0-WP-11b-realtek-wired-nic-src.zip` - 确定性源码包

四个资产的 SHA256 摘要在本 Release 的资产摘要里，也在下载页上。

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## 资产

- `ocse-3.0.0-WP-11b-realtek-wired-nic.iso` — 5,236,736 B
- `opencube-3.0.0-WP-11b-realtek-wired-nic-src.zip` — 17,500,555 B
- `opencube-3.0.0-WP-11b-realtek-wired-nic-update.tar.gz` — 1,200,767 B
- `opencube-3.0.0-WP-11b-realtek-wired-nic.iso` — 10,274,816 B

---

[← 返回历史大区索引](./index)
