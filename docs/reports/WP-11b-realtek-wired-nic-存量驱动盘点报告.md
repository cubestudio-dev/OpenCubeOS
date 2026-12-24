# WP-11b-realtek-wired-nic 存量驱动盘点报告

- **文档版本**：2026-12-24
- **工作包**：`WP-11b-realtek-wired-nic`
- **盘点基线**：公开仓 `main` 头 `cdc6d3060`（`git rev-list --count HEAD` = 612，加 `Makefile:115`
  `OC_KERNEL_BUILD_OFFSET := 21` 得 build **633**；上一结案 Tag `v3.0.0-WP-11a-intel-wired-nic` = build **628**）
- **盘点性质**：第 1~6 节描述的是**基线提交上的存量代码**（改动之前的原样），第 7 节是本包的交付增量。
  两者严格分开，避免把「交付后的状态」误当成「存量」。
- **纪律**：真实第一，拒绝造假。没跑过的写「没跑」，不确定的写「不确定」。

---

## 0. 盘点方法

1. **只读基线**：行数用 `git show HEAD:<file> | wc -l` 取得，全部文件在干净工作树上通读。
2. **代际清单的来源**：Realtek 官方寄存器手册多数不公开（见《驱动官方手册 / B 级依据查证记录》），
   「代际 / 芯片修订」清单以 Linux v6.12 `drivers/net/ethernet/realtek/` 的公开硬件原理为 **B 级依据**：
   - `r8169_main.c`：`rtl8169_pci_tbl[]`（:145-168，PCI ID 表）、`rtl_chip_infos[]`（:93-143，芯片名）、
     `rtl8169_get_mac_version()`（:2214-2352，TxConfig XID → 芯片版本）。
   - `rtase/rtase.h`：`RTASE_HW_VER_MASK` 与多队列 / MSI-X 能力常量。
   - `8139too.c`：`rtl8139_pci_tbl[]`（:241-280）、`rtl_chip_info[]`（:509-558，8139 芯片修订）。
   **只取硬件事实（ID、寄存器、位定义），不复制任何 GPL 代码**；实现见第 7 节。
3. **依据等级**：凡引用寄存器 / 位定义，一律标注来源文件与行号。等级的对应关系集中在《查证记录》，本报告不重复论证。

---

## 1. 盘点范围与目录边界

### 1.1 实际读过的文件（基线 `cdc6d3060`）

| 文件 | 行数 | 性质 |
|---|---|---|
| `ocos/drivers/net/drv_net_rtl8169.c` | 457 | **Realtek 有线存量驱动 #1**（8168 / 8125 / 810x 共用核心） |
| `ocos/drivers/net/drv_net_rtl8139.c` | 439 | **Realtek 有线存量驱动 #2**（8139 / 8139D / 8100 系列） |
| `ocos/drivers/net/drv_net_api.h` | 181 | 网卡驱动内部接口（类型枚举、ops、扩展查询） |
| `ocos/services/net/src/svc_net_drivers.c` | 263 | NIC 注册表 + 探测顺序 + S3 恢复分发 |
| `ocos/services/net/src/svc_net_nic_cmds.c` | 324 | `rtl8139` / `rtl8168` / `rtl8125` / `rtl810x` 及 `*_test` 命令体 |
| `ocos/services/net/src/svc_net_nic_l1.c` | 56 | L1SVC 号 → 命令体映射 |
| `ocos/services/net/interface/svc_net_drivers.h` | 116 | 网卡服务对外接口 |
| `ocos/interface/l1_svc_ops.h` | — | `L1SVC_NIC_RTL8139/8168/8125/810X`（4 个状态 + 4 个 test） |
| `ocos/drivers/bus/interface/bus_pci.h` | 426 | WP-09a PCI 总线契约（配置 / BAR / MSI / MSI-X） |
| `ocos/drivers/bus/drv_bus_pci.c` | 166 | 遗留名 `driver_pci_*` → `bus_pci_*` 纯转发层 |
| `ocos/drivers/bus/src/bus_pci_core.c` | 1365 | 总线实现（只读了中断路由段 :806-1054） |
| `ocos/kernel/arch/x86_64/arch_irq.c` | — | INTx 处理函数注册（16 条 PIC 线） |
| `ocos/drivers/drv_framework.h` | 71 | WP-08 `OC_DRIVER_DECL` 自注册框架 |
| `ocos/l1apps/rtl8168{,_test}/`、`rtl8125{,_test}/`、`rtl8139{,_test}/`、`rtl810x{,_test}/` | 各 14 行 | 8 个 L1 程序（薄壳：`l1svc_main(..., L1SVC_CAT_NIC, <op>)`） |
| `ocos/drivers/net/drv_net_igb.c` | 1176 | **参照物**（WP-11a 合规范式：MSI-X / 多队列 / RSS 的项目内写法） |

### 1.2 目录边界（本报告**不**覆盖）

- `drv_net_rtlwifi.c/.h` 是 Realtek **无线**（`rtlwifi`），属于 WP-10 无线包，不是「有线网卡」。
- `drv_net_other.c`（510 行）里的 NVIDIA nForce 路径（:160-203）实现的是 **8139C+ 兼容的描述符环数据通路**，
  但设备厂商是 NVIDIA（MCP 网卡），不是 Realtek 芯片族。它复用的是「C+ 描述符环」这一硬件设计，
  在本报告中仅作为关联项列出，**不计入 Realtek 代际覆盖**。
- `drv_net_bcm57xx.c`（Broadcom）、`drv_net_ath.c`（Atheros）与 Realtek 无关（后者仅有一处注释引用
  「rtl8139 的做法」）。

---

## 2. Realtek 有线网卡代际清单（目标全集）

「全代际覆盖」需要一个明确的清单。下表是本包承诺覆盖的集合，来源全部为 B 级
（`r8169_main.c` + `rtase` + `8139too.c`），标注 Linux 侧的 MAC 版本号（VER_nn）以便对照。

### 2.1 千兆 / 2.5G / 5G PCIe 家族（r8169 系）

XID 的取法：`xid = (TxConfig >> 20) & 0xfcf`（r8169_main.c:5422）；下表括号内是**不同于缺省 `0x7cf` 的掩码**。

| 代际 | 芯片名（`rtl_chip_infos[]` 原文，:95-143） | XID → MAC 版本（:2231-2332） |
|---|---|---|
| RTL8169 / 8110（PCI） | RTL8169s、RTL8110s、RTL8169sb/8110sb、RTL8169sc/8110sc | `980`(0xfc8)→06，`180`(0xfc8)→05，`100`(0xfc8)→04，`040`(0xfc8)→03，`008`(0xfc8)→02 |
| RTL8168B / 8111B | RTL8168b/8111b | `380`(0x7c8)→17 |
| RTL8168CP / 8111CP | RTL8168cp/8111cp | `3c9`→23，`3c8`→18，`3c8`(0x7c8)→24 |
| RTL8168C / 8111C | RTL8168c/8111c | `3c0`→19，`3c2`→20，`3c3`→21，`3c0`(0x7c8)→22 |
| RTL8168D / 8111D | RTL8168d/8111d | `281`→25，`280`(0x7c8)→26 |
| RTL8168DP / 8111DP | RTL8168dp/8111dp | `28a`→28，`28b`→31 |
| RTL8168E / 8111E / EVL | RTL8168e/8111e、RTL8168evl/8111evl | `2c1`→32，`2c0`(0x7c8)→33，`2c8`(0x7c8)→34 |
| RTL8168F / 8111F | RTL8168f/8111f | `480`→35，`481`→36 |
| RTL8168G / 8111G、GU | RTL8168g/8111g、RTL8168gu/8111gu | `4c0`→40，`509`→42（**非千兆**设备改按 43 处理，:2344-2346） |
| RTL8168H / 8111H | RTL8168h/8111h（`RTL8168M` 同样映射到这一版，:2264-2265） | `541`→46，`6c0`→46（**非千兆**设备改按 48 处理，:2347-2348） |
| RTL8168EP / 8111EP | RTL8168ep/8111ep | `502`→51 |
| RTL8168FP / 8117 | RTL8168fp/RTL8117 | `54a`→52，`54b`→53 |
| RTL8125A | RTL8125A | `609`→61 |
| RTL8125B | RTL8125B | `641`→63 |
| RTL8126A | RTL8126A | `649`→65，`64a`→66 |
| RTL8101E / 8100E | RTL8101e/RTL8100e（VER_12、13、16 在 Linux 里并入 10，`r8169.h:27-30`） | `340`(0x7c8)→10 |
| RTL8102E / 8103E | RTL8102e、RTL8102e/RTL8103e | `348`→07，`248`→07，`349`→08，`249`→08，`348`(0x7c8)→09，`248`(0x7c8)→09 |
| RTL8401 | RTL8401 | `240`→14 |
| RTL8105E | RTL8105e | `409`→29，`408`(0x7c8)→30 |
| RTL8402 | RTL8402 | `440`(0x7c8)→37 |
| RTL8411 | RTL8411 | `488`(0x7c8)→38 |
| RTL8106E | RTL8106e、RTL8106eus | `448`(0x7c8)→39；`509` 在**非千兆**设备上即 8106eus（→43） |
| RTL8411B | RTL8411b | `5c8`→44 |
| RTL8107E | RTL8107e | `541`/`6c0` 在**非千兆**设备上即 8107e（→48） |

**PCI ID 集合**（`rtl8169_pci_tbl[]`，:145-168，vendor `10EC`）：`2502`、`2600`、`8129`、`8136`（`RTL_CFG_NO_GBIT`）、
`8161`、`8162`、`8167`、`8168`、`8169`、`8125`、`8126`、`3000`；
其它厂商的兼容 ID：NCUBE `8168`、D-Link `4300`（含子系统 `4b10`）/`4302`、AT `c107`、USR `0116`、
Linksys `1032`（子系统 `0024`）、`0001:8168`（子系统 `2410`）。

> **关于 ID 与芯片名的对应**：8168 / 8111 的全部修订**共用同一个 `10EC:8168`**，单靠 PCI ID 分不出代际；
> 硬件身份要读 `TxConfig` 的 XID 字段。上表只写了源码里**明确写出**的「XID → 芯片名」对应；
> 某个具体 PCI ID 属于哪一代，我没有 A 级依据，不做声称。

**Linux 已删除支持的修订**（`r8169.h:16-74` 的注释）：VER_01、12（并入 17）、13（并入 10）、
16（并入 10）、27、41、45、47、49、50、60。前四种在硬件上与被并入的修订**同构**，由并入后的代码路径覆盖，
**不是遗漏**；后几种是「从未大量上市的版本」，没有可依据的硬件资料，本包不声称覆盖。

### 2.2 百兆家族（8139 系，PCI）

| 芯片 | PCI ID | 依据 |
|---|---|---|
| RTL8139 / 8139 rev K / 8139A / 8139A rev G / 8139B / 8130 / 8139C / 8100 / 8100B / 8139D / 8101 | `10EC:8139`，按 `TxConfig` 版本位 `HW_REVID(...)` 区分 10 种（`TxVersionMask = 0x7C800000`，8139too.c:407） | 8139too.c:504-564 |
| 8139 兼容克隆（PCI 表内其它厂商 ID） | `10EC:8138`、`1113:1211`、`1500:1360`、`4033:1360`、`1186:1300`、`1186:1340`、`13d1:ab06`、`1259:a117`、`1259:a11e`、`14ea:ab06`、`14ea:ab07`、`11db:1234`、`1432:9130`、`02ac:1012`、`018a:0106`、`126c:1211`、`1743:8139`、`021b:8139`、`16ec:ab06` | 8139too.c:241-262 |

QEMU 10.0.13 内置 `rtl8139` 设备模型，**8139 家族是本包唯一可以动态实测的 Realtek 有线网卡**
（其余 Realtek 有线型号 QEMU 均无模型，这一点在本包中会实测确认，见《查证记录》）。

---

## 3. 存量驱动 #1：`drv_net_rtl8169.c`（457 行）—— 8168 / 8125 / 810x 共用核心

### 3.1 已实现

| 功能 | 位置（基线） | 说明 |
|---|---|---|
| PCI 配置 / BAR | :159-161、:170-190 | 经遗留名 `driver_pci_read_config/write_config`、逐个读 BAR0-2 原始值，**只用 I/O BAR**（PIO） |
| 寄存器访问 | PIO 内联汇编 `in/out` | 一律端口 I/O；MMIO BAR 不用 |
| MAC 读取 | IDR0（0x00）6 字节 | 三族相同 |
| 软复位 | `CR`(0x37) `RST` 位，轮询等待 | |
| 描述符环 | 16 字节描述符：`opts1/opts2/buf_lo/buf_hi`；TX 32 个、RX 64 个；缓冲 2048 字节 | 布局正确（与 B 级 `struct TxDesc/RxDesc` 一致，r8169_main.c:551-561） |
| DMA 内存 | `mem_pmm_alloc_frame()`（恒等映射帧） | 无硬编码地址 |
| 收发 | `send`：拷贝 → 置 OWN/FS/LS/EOR → 敲门铃 → 忙等 OWN 释放；`recv`：轮询 `rx_head`，错误帧回收 | **轮询模式**，`IMR0 = 0` |
| 链路 | 读 `PHYS_SR`(0x6A) 位 3 | **偏移 / 位错误，见 3.2** |
| 注册 | `nic_dev_add` + `OC_DRIVER_DECL("nic", "rtl8168"/"rtl8125"/"rtl810x", …)` | 三个探针共用同一核心 |
| i18n | `net_rtl8169_init_failed`、`net_rtl8169_not_present` | 已有 zh/en |
| 用户命令 | `rtl8168` / `rtl8125` / `rtl810x` 及 `*_test` | L1 程序齐备 |

### 3.2 缺失与错误（相对 B 级依据）

**四处寄存器级事实错误**（按 B 级 `r8169_main.c` 核对；存量驱动从未在真机或模拟器上验证过——
文件头自述「QEMU 没有这一族的模型」）：

| # | 存量写法 | B 级依据 | 后果 |
|---|---|---|---|
| E1 | `R8169_TP_POLL = 0x39`，发送后向 0x39 写 `0x40`（:53、:352） | `TxPoll = 0x38`（r8169_main.c:185）；8125 用 `TxPoll_8125 = 0x90`（:344） | **TX 敲门铃写到了保留寄存器**；8125 的偏移又完全不同 |
| E2 | `R8169_PHYS_SR = 0x6A`、位 3 = 链路（:58、:409、:438） | `PHYstatus = 0x6c`，`LinkStatus = 0x02`（:215、:469） | 链路状态读的不是链路寄存器 |
| E3 | `R8169_CPLUS_MMAPEN = 0x0008` 注为「64 位 DMA」（:81） | `CPlusCmd` 位 3 是 `PCIMulRW`（:458），64 位双地址周期 `PCIDAC` 是位 4（:457）；`MEMMAP` 是 **Config1**(0x52) 的位 3（:413） | 把 8169 的「多次读写」位当成了 64 位 DMA 使能 |
| E4 | 8125 复用 8169 的 `IMR0/ISR0`(0x3C/0x3E) | 8125：`IntrMask_8125 = 0x38`、`IntrStatus_8125 = 0x3c`、32 位（:339-340）；`INT_CFG0_8125 = 0x34`（:336-338） | 8125 的中断寄存器全部读错 |
| E5 | 从不写 `MTPS`（0xEC，最大发送包长） | RTL8111B/8168B Registers DS Rev 1.0 §2.21（文本行 967-977）：000000 是保留的上电值，"驱动必须置非 0 才能正确工作" | 8168B 及之后芯片的最大发送包长寄存器一直是上电值 |

**结构性缺失**（与 WP-11b 规约 4.4~4.8 逐条对照）：

| 规约要求 | 存量状态 |
|---|---|
| MSI / MSI-X、ISR 绑定、状态清除、队列关联（4.5） | **完全没有**：`IMR0 = 0`，纯轮询，无中断处理函数 |
| 多队列与 RSS（4.6） | **完全没有**：单 TX 环 + 单 RX 环，无队列寄存器、无 RSS |
| 芯片修订识别 | **没有**：不读 `TxConfig` XID；三种探针只按 PCI ID 区分 |
| 代际 ID 覆盖 | `rtl8168` 探针只认 `{8168, 8161}`、`rtl8125` 只认 `{8125, 3000}`、`rtl810x` 只认 `{8136, 8137}`。**8169 / 8110、8167、8162、8129、2502、2600 与兼容厂商 ID 无驱动匹配**；`8137` 不在 B 级 PCI 表内 |
| 8126 代际 | **不存在**：类型枚举、探针、命令都没有 |
| 链路速度协商 / 双工 | 只读一个（错误的）位；无 PHY 访问（MDIO）、无速率 / 双工解析 |
| MAC 读写 | 只读 |
| VLAN | 仅置了 `CPLUS_RXVLAN` 位，未解析描述符的 VLAN 标签；无 TX 插入 |
| 校验和卸载 | 仅置了 `CPLUS_RXCSUM` 位，未解析；TX 无 |
| TSO / LRO | 无 |
| 流控 | 无（`CPlusCmd` 直接写 `RXCSUM|0x0008`，其余位全部清掉） |
| 统计寄存器 | 无（只有软件计数 `tx_packets/rx_packets`） |
| 错误处理与复位 | 只判断 `RX_RES` 一位；无 `RxFIFOOver/RxOverflow/TxErr/LinkChg` 处理 |
| 64 位 DMA | `buf_hi` 恒写 0（:148、:340），只有 32 位 DMA |
| 多播过滤 | 无（`RCR = 0x0F` 直接进 **混杂模式**：`AcceptAllPhys` 置位） |
| S3 恢复钩子 | 无（`driver_nic_resume()` 未调用任何 rtl 家族） |
| 队列 / 中断状态查询接口（规约七） | 未实现 `driver_nic_ops_ext_t` 的两个 getter |
| 硬编码物理地址 | **未发现**（BAR 来自配置空间，DMA 内存来自 PMM） |
| 总线 / 框架对接 | PCI 配置访问经 `driver_pci_*` → `bus_pci_*` 转发（**间接复用** WP-09a）；未直接用 `bus_pci_find` / `bus_pci_bar_virt` / `bus_pci_irq_alloc`；已注册 WP-08（三个 `OC_DRIVER_DECL`） |

其它：文件头仍写旧名 `drivers/nic/driver_nic_rtl8169.c` 与「WP-10b」；`#include "drv_net_api.h"` 重复两次（:30-31）。

### 3.3 裁决

**「半成品」**：描述符布局、环管理、注册与 i18n 这部分**合规，保留不重写**；
寄存器级事实错误（E1~E4）与结构性缺失，按 B 级依据**原地补齐 / 原地重构**。

---

## 4. 存量驱动 #2：`drv_net_rtl8139.c`（439 行）—— RTL8139 / 8139D / 8100 系列

### 4.1 已实现

| 功能 | 位置（基线） | 说明 |
|---|---|---|
| PCI ID 与厂商 | :100-101、:213-234 | `10EC:8139/8138`、`1113:1211`（Accton 克隆） |
| I/O BAR0 + PIO | :125-133 | 寄存器偏移与 B 级 `8139too.c:295-332` 逐一一致 |
| MAC 读取 | IDR0 | |
| 软复位 + 等待 | :140-143 | |
| RX 环 | :145-165 | 64 KiB + 16 环绕，64 KiB 对齐，多余帧归还 PMM |
| 4 个 TX 槽 | :272-328 | TSAD0-3 / TSD0-3；OWN/TOK 语义（BUG-0125 修复） |
| RX 溢出恢复 | :330-364 | `RXOVW/FOVW` → 软复位（BUG-0329/0330 修复） |
| 链路 | `MSR`(0x58) 位 2（0 = up） | 与 B 级一致（8139too.c:314 `MediaStatus = 0x58`） |
| i18n | `net_rtl8139_rtl_*` 4 个键 | |
| **动态验证历史** | QEMU `rtl8139` 模型下多轮回归 | **本树中唯一有模拟器实测记录的 Realtek 驱动** |

### 4.2 缺失（相对 B 级 `8139too.c` 与规约 4.5~4.7）

| 规约要求 | 存量状态 |
|---|---|
| 中断（INTx） | **没有**：`IMR = 0`，纯轮询（:170）。8139 **没有 MSI / MSI-X 能力**，只能 INTx；存量未注册任何中断处理 |
| **接收环大小（寄存器级错误）** | `RCR` 只置了 `APM\|AM\|AB\|WRAP\|(0x7<<13)`，**从未置 RBLEN1,0（位 12-11）**：芯片按上电默认的 8 KiB + 16 回绕，而驱动分配 64 KiB + 16 并按 64 KiB 推进 CAPR。数据量小时靠"坏包头 → 软复位"自愈，TCP 批量传输在约 8 KiB 后必然失步（本包实测：吞吐测试停在 8640 字节）。依据：RTL8139C(L) DS Rev 1.6 §6.8（文本行 1015-1019） |
| **接收长度含 CRC** | 把包头长度原样当帧长交付（多 4 字节 FCS，长帧被截到缓冲区大小）。依据：同上 §6.1 RUNT 定义（:714-716）；`8139too.c:1971-1975` |
| 链路速度 / 双工 | 只读链路位；未读 `BasicModeStatus`(0x64) / `BasicModeCtrl`(0x62) 的速率、双工、自协商完成位 |
| MAC 写 | 只读；`Cfg9346` 解锁只用在了 CONFIG1 上 |
| 多播过滤 | 无：置了 `AcceptMulticast` 但从不写 `MAR0-7` |
| VLAN / 校验和卸载 / TSO / LRO | 无。**说明**：本驱动实现的**非 Plus 模式**硬件不提供 VLAN 插入与校验和卸载；这些只存在于 8139**C+** 的描述符环模式。属硬件能力缺失，非驱动缺失（详见《查证记录》） |
| 流控 | 无配置（8139 通过 `NWayAdvert`(0x66) 的暂停位通告流控） |
| 统计寄存器 | 无：`RxMissed`(0x4C，24 位，写清零，8139too.c:309) 未读 |
| S3 恢复钩子 | 无 |
| 队列 / 中断状态查询接口 | 未实现 getter |
| 硬编码物理地址 | **未发现** |
| 总线 / 框架对接 | 同 #1（间接复用；已注册 WP-08 `OC_DRIVER_DECL("nic","rtl8139")`） |

### 4.3 裁决

**合规存量，保留**：基线收发路径在 QEMU 上经过多轮实测与修复，**严禁重写**；
按 B 级依据**原地补齐**中断（INTx）、速率 / 双工、MAC 写、多播过滤、硬件计数、流控通告与状态查询接口。

---

## 5. 框架层盘点（与两个驱动直接相关）

| 项 | 现状（基线） | 影响 |
|---|---|---|
| `nic_dev_add()` 类型上界（`svc_net_drivers.c:43`） | `dev->type > NIC_TYPE_ICE` 即拒绝 | **WP-11a 遗留缺陷**：枚举里 `NIC_TYPE_E835 = 13` 大于 `NIC_TYPE_ICE = 12`，而 `drv_net_e835.c:682` 用的正是 `NIC_TYPE_E835`，注册会被直接拒绝。注释声称「按真实末尾枚举界定」，实际没有做到。本包新增 `NIC_TYPE_RTL8126` 必须动这一行，届时修正上界并实测 |
| `bus_pci_irq_alloc()`（`bus_pci_core.c:987`） | 设备既无 MSI-X 也无 MSI 能力时直接返回 -1 | **RTL8139 是 INTx-only 设备，经 WP-09a 接口申请不到中断**。注释写「INTx 无需在此编程——线已路由」，但代码没有为 INTx 注册处理函数。本包在总线层补 INTx 路径（驱动不得自行路由中断） |
| `driver_nic_resume()`（:253-259） | 只调 5 个 Intel 钩子 | rtl 两个家族无钩子 |
| `nic_svc_probe_all()` 顺序（:224-227） | `… "rtl8168","rtl8125","rtl810x","rtl8139" …` | 需要加入 `rtl8126` |
| `net_poll` 轮询 | 定时器中断里轮询全部已注册网卡 | 中断驱动后仍保留轮询作为兜底；ISR 只清状态、计数 |
| `bus_pci_core.c:527-529`（0x3C 双字的字节序） | `irq_line = (irq >> 8) & 0xFF` 取到的是 **0x3D Interrupt Pin**，`irq_pin = (irq >> 16)` 取到的是 **0x3E Min_Gnt** | 设备树 IRQ 资源一直填的是引脚号；本包的 INTx 路径因此把 8139 处理函数绑到了"线 1"（INTA）而永不触发。**存量缺陷，本包修正** |
| `Makefile` `L0_I18N_GEN` | 变量在 `$(KERNEL)` 规则**之后**才 `:=`；规则先读、先展开，依赖为空 | `make all` 从不重新生成 `ocos/kernel/core_lib_i18n_data.c`，新增 i18n 键在镜像里显示为键名。**存量缺陷，本包修正** |
| `sys_netcmd`（syscall 层） | `op == 1`（ifconfig）时参数被直接清空 | `ifconfig hw <mac>` 的参数到不了内核。**本包修正** |
| `net_tcp_flush_queued()` 与定时器中断里的 `net_poll`（`svc_net_core.c`） | 线程上下文的 flush 先发帧、后记 `rtx_sent`；中断上下文的 flush（队列 nudger）与 ACK 滑动会插在两者之间 | 串口实测（4 流并发 + 主机负载）：`NUDGE-IN-TX`、`SLIDE-IN-TX` 之后 `rtx_len=0 rtx_sent=8`，此后每个 RTO 重发 8 字节陈旧请求；抓包可见请求在同一序号上发了两次、`SND.NXT` 多出 8。SYN 路径同理会丢掉 SYN-ACK。**存量缺陷，本包修正**（KI-WP11B-08） |
| 接收路径 `rx_len + payload_len < 8192`（严格小于）+ 满缓冲时仍通告 64 字节窗口 | 对端按通告的"恰好剩余空间"发来的最后一段（抓包：通告 1356，对端发 1356）被丢弃且不回 ACK；其后的满尺寸段乱序（乱序缓存只收 ≤1024 字节）→ 每个对端 RTO 才前进一段 | 吞吐塌陷到 0.12~0.47 MiB/s，4 流下可慢到每 0.59 s 一段直至超时。**存量缺陷，本包修正**（KI-WP11B-09） |
| `net_cmd_tcpstats` 的 `char buf[120]` | 一行最长 295 字节 | 连接表非空时执行 `tcpstats` 即内核 #GP。**存量缺陷，本包修正**（KI-WP11B-10） |

---

## 6. 四原则判定汇总

| 对象 | 判定 | 处理 |
|---|---|---|
| `drv_net_rtl8169.c` 描述符 / 环 / 注册 / i18n | 合规 | 复用，不重写 |
| `drv_net_rtl8169.c` 寄存器定义 E1~E4 | 不合规 | 原地重构 |
| `drv_net_rtl8169.c` 中断 / 队列 / 功能缺失 | 半成品 | 按 B 级依据补齐 |
| `drv_net_rtl8139.c` 基线收发路径 | 合规（有 QEMU 实测史） | 复用，不重写 |
| `drv_net_rtl8139.c` 功能缺失 | 半成品 | 按 B 级依据补齐 |
| `nic_dev_add()` 类型上界 | 不合规（WP-11a 遗留） | 修正并实测 |
| `bus_pci_irq_alloc()` INTx 路径 | 半成品 | 补齐 INTx |
| TCP 栈：发送序列与中断轮询竞态、接收"恰好装满"丢弃、`tcpstats` 溢出 | 存量缺陷（RTL8139 4 流门实测） | 原地最小修正，逐项记入 KNOWN_ISSUES（KI-WP11B-08~10） |

---

## 7. 本包增量（非存量，交付物）

> 第 1~6 节的基线行号始终指向 `cdc6d3060`，不随交付变化；本节描述交付后的状态。
> 证据文件都在 `evidence/wp-11b-realtek-wired-nic/`。

### 7.1 改动清单

| 文件 | 性质 | 内容 |
|---|---|---|
| `ocos/drivers/net/drv_net_rtl8169.c` | 457 → 2460 行，原地重构 | C+ 描述符环驱动：XID 识别、逐代初始化、MSI-X/MSI/INTx 经 WP-09a 绑定、4 RX 队列 + RSS、站点地址读写、多播表、VLAN 标签计数、校验和判定、统计计数器、错误恢复、S3 恢复 |
| `ocos/drivers/net/drv_net_rtl8139.c` | 439 → 924 行，原地补齐 | INTx 绑定、速率 / 双工 / 流控、站点地址读写（32 位写、读回校验、无 EEPROM 地址时的本地管理地址回退）、多播哈希表、漏包计数、接收环大小位、接收长度去 CRC、队列 / 中断状态查询接口、S3 恢复、7 处裸标签改 i18n |
| `ocos/drivers/bus/interface/bus_pci.h`、`src/bus_pci_core.c` | 原地补齐 + 修缺陷 | 新增 `bus_pci_irq_alloc_intx()`（INTx-only 设备的中断入口）、`bus_pci_irq_free()` 的 INTx 分支；修正 0x3C 双字的 Interrupt Line / Pin 字节取法 |
| `ocos/drivers/net/drv_net_api.h`、`services/net/interface/svc_net_drivers.h` | 原地补齐 | `NIC_TYPE_RTL8126`、`set_mac` 操作、家族恢复钩子与 `rtl8169_set_multiqueue()` 声明 |
| `ocos/services/net/src/svc_net_drivers.c` | 原地补齐 | `nic_dev_add()` 类型上界改用真实末尾枚举（§5 的 WP-11a 遗留缺陷）；探测顺序加入 `rtl8126`；`driver_nic_set_mac()`；恢复钩子接入 |
| `ocos/services/net/src/svc_net_nic_cmds.c`、`svc_net_nic_l1.c`、`svc_net_wl_cmds.h` | 原地补齐 | `nic rtl8126` / `rtl8126_test` 命令；四个 RTL test 命令的 `mq on\|off` 参数 |
| `ocos/services/net/src/svc_net_core.c` | 原地补齐 + 修三处存量缺陷 | `ifconfig hw <mac>`；线程发送序列持有连接（`tx_busy`）而中断轮询把发往该连接的帧留到下一轮处理（§5，KI-WP11B-08）；接收接受恰好装满的段、通告窗口留 64 字节余量（KI-WP11B-09）；`tcpstats` 行缓冲 120 → 320（KI-WP11B-10） |
| `ocos/services/sysapi/interface/svc_sysapi_l1svc.h`、`ocos/interface/l1_svc_ops.h` | 追加 | `L1SVC_NIC_RTL8126 23`、`L1SVC_NIC_RTL8126_TEST 24`（镜像由构建重新生成） |
| `ocos/services/sysapi/src/svc_sysapi_syscall.c` | 原地修正 | `sys_netcmd` 不再丢弃 ifconfig 的参数 |
| `ocos/l1apps/ifconfig/main.c` | 原地补齐 | 把 `hw <mac>` 参数交给内核命令体 |
| `ocos/l1apps/rtl8126/`、`ocos/l1apps/rtl8126_test/` | 新增 | 两个薄壳 L1 程序（含 en / zh 提示） |
| `etc/i18n/l0/{en,zh}.json` | 原地补齐 | 1028 → 1104 键，两份键集合一致 |
| `Makefile` | 修缺陷 | `L0_I18N_GEN` 定义前移、目标改为绝对路径（§5）；版本号改为 `3.0.0-WP-11b-realtek-wired-nic` |
| `tools/run_fix4_https_e2e.py`、`tools/ssh_g11a_e2e.py` | 增强 | 支持 `OC_NETDEV` 选择网卡模型，使上层协议联测可以跑在 Realtek 模型上 |
| `tools/build_release.sh` | 修正 | 启动门禁在 seabios 目录存在时追加第二个 `-L`（解包式工具链的 PC BIOS 不在 qemu 数据目录里，之前门禁报 `NO serial output`）；第 5 步生成文档数据时带注册表抓取（之前每次发版把命令数据与官网统计改成「9 条命令」） |
| `tools/publish_site.py` | 修正 | 未传 `--prune-stale` 时不再把「陈旧路径」放进删除列表（之前每次发布都删掉 gh-pages 的 `downloads/`，KI-WP11B-16） |
| `docs/drivers/network.md`、`docs/l1/driver-nic.md` 及 zh 对应页 | 补充 | 家族表、功能、验证状态 |
| `docs/manual/commands/`（英文 + 中文）与两份 `index.md` | 重新生成 | 由新的 `help -a` 抓取（314 行，行数 = 表头计数）经 `gen_api_docs.py --l1-registry … --pages --pages-zh` 生成；每种语言 334 页（314 个已列程序 + 9 个 `tui*` 名 + 内建行），其中新增 `rtl8126`、`rtl8126_test` 与此前缺页的 `ahci_status` |
| `docs/manual/dictionary/nic.md` 及 zh 对应页、`hidden-commands.md` 及 zh 对应页 | 补充 | `rtl8126` / `rtl8126_test` 字典条目（实际执行示例；网卡条目 20 → 22）；每驱动自测清单 8 → 9 |
| `evidence/help_a_runtime.txt` | 重新抓取 | `help -a` 的 314 行注册表（分页抓取，行数 = 表头计数） |
| `KNOWN_ISSUES.md` | 追加 | KI-WP11B-01~16；KI-WP10D-04 补一条 dhtest 更新；KI-WP10D-07 补「已解决」更新 |

### 7.2 四原则裁决的落实

| 对象 | 第 6 节裁决 | 实际做法 |
|---|---|---|
| `drv_net_rtl8169.c` 描述符 / 环 / 注册 / i18n | 合规，复用 | 描述符布局、环管理思路、`nic_dev_add` 注册方式沿用；E1~E4 逐条修正 |
| `drv_net_rtl8169.c` 寄存器定义与缺失功能 | 不合规 / 半成品，原地补齐 | 同一文件内重写；文件名、注册名、命令名不变 |
| `drv_net_rtl8139.c` 基线收发路径 | 合规（有 QEMU 实测史），不重写 | 收发槽位语义、环分配、`BUG-0125/0329/0330` 的修复**全部保留**；只在外围补功能并修两处寄存器级缺陷 |
| `nic_dev_add()` 类型上界 | 不合规 | 修正 |
| `bus_pci_irq_alloc()` 的 INTx 路径 | 半成品 | 以显式接口 `bus_pci_irq_alloc_intx()` 补齐，MSI/MSI-X 调用方行为不变 |
| TCP 栈三处存量缺陷（§5） | 合规存量代码中的缺陷 | 不重写：各以一处可指认的最小改动修正（一个连接标志 + 一个延迟帧槽；两处比较符 + 一个常量；一个缓冲大小），每处注明实测证据 |

### 7.3 验证状态（如实）

| 家族 | 动态验证 | 结论 |
|---|---|---|
| RTL8139（`rtl8139`） | **已做**：QEMU `rtl8139` 模型，最终构建（worktree 即交付源码，build 633） | `rtl8139_test` PASS；INTx `rx_irq` 随帧增长；`speed=100 duplex=full aneg=done pause=tx/rx/peer`；`ifconfig hw` 写入并读回、组播位地址被拒；`rx_missed=0`；吞吐 64 MiB 与 4×16 MiB 均 `byte verification 100% PASS`；DHCP / DNS / ICMP / HTTP 通过，HTTPS 8/8，SSH 5/5（主机密钥预置后；出厂空配置卷上的失败见 KI-WP11B-14）；L1 回归 33/33；严格启动矩阵双轨绿。证据在 `evidence/wp-11b-realtek-wired-nic/` |
| RTL8169/8110、RTL8168B~FP、RTL8111、RTL8411、RTL810x、RTL8125A/B/BP/D、RTL8126A | **未做**（QEMU 无模型） | 源码级审查 + 《源码合规证明》+《查证记录》；**真机待验** |
| MSI / MSI-X（C+ 家族）、4 RX 队列 + RSS | **未做**（无设备） | **真机待验**；INTx 路径已由 RTL8139 验证 |

**同一次最终批次里没有通过的两项（如实）**：60 次 fork 压力启动 59/60，第 36 次在 fork 路径触发内核 #GP 并停机（存量 MM 缺陷，与本包代码无关，KI-WP11B-11）；SSH 门禁在出厂空配置卷上因首次生成主机密钥超出监听预算而失败（环境预算问题，KI-WP11B-14）。`dhtest` 在 900 s 预算内跑完（5/5）。

### 7.4 子代理参与

子代理只做辅助（收集 / 校验 B 级参考源码、检索手册线索）；寄存器解读、全部驱动与服务代码、自查修正、
全部动态测试与证据整理由主 AI 完成。
