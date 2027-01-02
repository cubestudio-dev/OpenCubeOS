# WP-11c-wired-nics-other 存量驱动盘点报告

- **文档版本**：2027-01-03
- **工作包**：`WP-11c-wired-nics-other`
- **盘点基线**：公开仓 `main` 头 `97a770d2a`（`git rev-list --count HEAD` = 690，加 `Makefile` 的 `OC_KERNEL_BUILD_OFFSET := 21` 得 build 711；上一结案 Tag `v3.0.0-WP-11b-realtek-wired-nic-fix5` = build 704）
- **盘点对象**：`ocos/drivers/net/` 下与 Broadcom、Qualcomm Atheros、Marvell / Aquantia、ASIX 有线网卡相关的全部代码

## 0. 盘点方法

1. 列出基线提交 `ocos/drivers/net/` 的全部文件。
2. 在基线的 `ocos/` 全树检索四个厂商的 PCI / USB 标识（`14E4`、`1969`、`11AB`、`1D6A`、`0B95`）与家族名（`tg3`、`bnx2`、`bnx2x`、`atl1`、`atl1c`、`atl1e`、`alx`、`sky2`、`atlantic`、`asix`）。
3. 逐个打开命中的文件，记录已实现功能、缺失功能、硬编码物理地址、总线与框架对接情况。
4. 按《驱动存量四原则》对每个文件裁决：合规 → 复用；半成品 → 补齐；不合规 → 原地解耦重构。

## 1. 盘点范围与目录边界

### 1.1 基线目录（`97a770d2a`，`ocos/drivers/net/` 共 21 个文件）

| 文件 | 家族 | 属于本包范围 |
|---|---|---|
| `drv_net_api.h` | 网卡框架接口 | 是（接口扩展） |
| `drv_net_bcm57xx.c` | Broadcom Tigon3（tg3） | 是 |
| `drv_net_brcm.c` / `.h` | Broadcom 无线（b43 / brcmfmac） | 否：无线网卡，属无线框架 `drv_net_wireless.*` |
| `drv_net_other.c` | 3Com 3c59x、NVIDIA nForce、Atheros AR81xx 与 Marvell Yukon 的占位分支 | 是（其中的 AR81xx / Yukon 分支） |
| `drv_net_ath.c` / `.h`、`drv_net_iwlwifi.*`、`drv_net_rtlwifi.*`、`drv_net_wireless.*` | 无线网卡 | 否 |
| `drv_net_e1000e.c`、`e835`、`i40e`、`ice`、`igb`、`ixgbe` | Intel 有线（WP-11a） | 否 |
| `drv_net_rtl8139.c`、`drv_net_rtl8169.c` | Realtek 有线（WP-10b / WP-11b） | 否 |

基线中没有 bnx2、bnx2x、atl1、atl1e、alx、sky2、atlantic、asix 的任何实现；`atl1c` 只有 `drv_net_other.c` 里的一个 BAR 映射占位分支。

### 1.2 目录边界（本报告不覆盖）

- 无线网卡家族（Broadcom b43 / brcmfmac、Atheros ath、Intel iwlwifi、Realtek rtlwifi）由无线框架维护，不属于“有线网卡”。
- Marvell `11AB:4320`（SysKonnect Yukon 第一代，Linux 驱动名 `skge`）不是 Yukon-2：基线占位分支把它列在"Yukon-2 (skge)"下，是归类错误；本包的 sky2 驱动按 Linux `sky2.c` 的 43 个标识覆盖 Yukon-2，`11AB:4320` 记为未覆盖并登记台账。
- 其他 Marvell 家族（`skge`、`mv643xx_eth`、`pxa168_eth`、`nfp`）不在规约 4.3 列出的芯片族中，基线树中也没有存量代码。

## 2. 芯片族清单（目标全集）

| 厂商 | 驱动名 | 芯片 | 总线标识 | 本包文件 |
|---|---|---|---|---|
| Broadcom | tg3 | BCM57xx / 58xx / 59xx（5700 ～ 57766） | `14E4:1600` ～ `14E4:1713`，57 个 | `drv_net_bcm57xx.c`（补齐） |
| Broadcom | bnx2 | NetXtreme II BCM5706 / 5708 / 5709（铜口） | `14E4:164A`、`164C`、`1639` | `drv_net_bnx2.c`（新） |
| Broadcom | bnx2x | NetXtreme II 10G BCM57710 / 57711 / 57712 / 57712E，BCM57800 / 57810 / 57840 | `14E4:164E` ～ `16AF`，17 个 | `drv_net_bnx2x.c`（新） |
| Qualcomm Atheros | atl1 | AR8151（L1） | `1969:1048` | `drv_net_atl1.c`（新） |
| Qualcomm Atheros | atl1c | AR8131 / AR8132（L1C）、AR8151 v1 / v2（L1D）、AR8152 v1.0 / v1.1 / v2.0（L2C） | `1969:1062`、`1063`、`1073`、`1083`、`2060`、`2062` | `drv_net_atl1c.c`（新） |
| Qualcomm Atheros | atl1e | AR813E / AR8132（L1E）、AR8152 v2（L2E） | `1969:1026`、`1066` | `drv_net_atl1e.c`（新） |
| Qualcomm Atheros | alx | AR8161 / AR8162 / AR8171 / AR8172、Killer E2200 / E2400 / E2500 | `1969:1091`、`1090`、`10A1`、`10A0`、`E091`、`E0A1`、`E0B1` | `drv_net_alx.c`（新） |
| Marvell | sky2 | Yukon-2 88E80xx（含 SysKonnect、D-Link 的同片标识） | `1148:9000/9E00/9E01`、`1186:4B00/4001/4B02/4B03`、`11AB:4340` ～ `4382`，43 个 | `drv_net_sky2.c`（新） |
| Aquantia | atlantic | AQC100 / 107 / 108 / 109（B0 / B1 版本，固件 2.x） | `1D6A:0001`、`D100`、`D107` ～ `D109`、`00B1`、`07B1` ～ `09B1`、`11B1`、`12B1`、`80B1`、`87B1` ～ `89B1`、`91B1`、`92B1`，17 个 | `drv_net_atlantic.c`（新） |
| ASIX | asix | AX88772 / 772A / 772B、AX88179 / AX88178A | USB `0B95:7720/772A/772B/172A`、`1790/178A` 及厂商变体，10 个 | `drv_net_asix.c`（新，源码级） |

## 3. 存量驱动 #1：`drv_net_bcm57xx.c`（基线 1196 行）—— tg3

### 3.1 已实现（基线）

- 以 Linux `tg3.c` / `tg3.h` 为硬件事实来源的完整数据通路：SRAM 访问、BD 环（16 字节描述符）、发送 BD 初始化器、接收返回环、状态块、PHY 的 MDIO 访问、链路读取。
- 已对接 WP-08 框架（`OC_DRIVER_DECL("nic", ...)`）与 `bus_pci` 配置访问；BAR 经 PCI 配置空间读取，无硬编码物理地址。
- 4 GiB DMA 边界检查；接收走轮询（`net_poll()` 排空环）。

### 3.2 缺失（相对规约 4.3、4.6 与 Linux `tg3.c`）

- PCI 标识表只有 6 个（`1644`、`1653`、`1673`、`1677`、`4401`、`170C`），BCM57xx / 58xx / 59xx 家族绝大多数型号不被识别。
- 没有 MSI / MSI-X：未申请中断向量，`MSGINT_MODE`（0x6000）未编程，没有中断处理函数。
- 没有队列 / 中断状态查询接口（`driver_nic_ops_ext_t`）。
- 描述符缓冲指针数组 `rx_std_buf`、`tx_slot_buf` 以静态数组占用 BSS（约 8.5 KB）。

### 3.3 裁决：合规存量 → 复用 + 补齐

数据通路与手册对应、无硬编码地址、已对接框架，属合规存量；本包不重写，只补齐：

- PCI 标识表扩为 57 个（Linux `pci_ids.h` `PCI_DEVICE_ID_TIGON3_*` 全表）。
- 通过 WP-09a 总线层申请 MSI / MSI-X（`bus_pci_irq_alloc`），编程 `MSGINT_MODE`（BCM57785 Family Programmer's Guide 57785-PG106-R 第 217 页"MSI-X Vector Mode Selection"、第 522 页"MSI Mode Register"），中断处理函数只应答，接收仍由 `net_poll()` 排空；INTx 回退时按 `tg3_interrupt`（`tg3.c:7548-7558`）先确认中断属于本设备。
- `get_queue_info` / `get_irq_info` 查询接口；指针数组改为 PMM 页分配。

## 4. 存量驱动 #2：`drv_net_other.c`（基线 510 行）中的 AR81xx / Yukon 分支

### 4.1 基线实现

两个"BAR-only"分支：映射 BAR0、把 BAR 头部 6 个字节当作 MAC 地址、以 `send` 返回 -1、`recv` 返回 0 的方式注册一张网卡。注释写明"直到 AR81xx / Yukon 的 DMA 数据通路真正实现"。AR81xx 分支按 `1969:1062/1063/1065/1066` 匹配，Yukon 分支按 `11AB:4320/4350/4361/4362` 匹配。

### 4.2 缺失与错误

- 没有链路识别、没有描述符环、没有收发；MAC 地址来源错误（BAR 头部不是站地址寄存器）。
- 把 `11AB:4320`（Yukon 第一代）归入 Yukon-2。
- 注册的是一张永远不能收发的网卡：网络栈会把它当作可用设备。

### 4.3 裁决：不合规 → 原地解耦重构

占位分支从 `drv_net_other.c` 删除（3Com 3c59x 与 NVIDIA nForce 两个分支保持不动），由四个真实驱动替代：`drv_net_atl1.c`（AR8151）、`drv_net_atl1c.c`（AR813x / AR8152 v1）、`drv_net_atl1e.c`（AR813E / AR8152 v2）、`drv_net_sky2.c`（Yukon-2，含原占位分支列出的 `4350/4361/4362`），以及本包新增的 `drv_net_alx.c`（AR816x / AR817x）。`drv_net_api.h` 里的对应网卡类型枚举同步追加（`NIC_TYPE_ALX` = 15 起，追加到 `NIC_TYPE_ASIX` = 23）。

## 5. 基线中不存在的家族（新建）

bnx2、bnx2x、alx、atl1、atl1e、sky2、atlantic、asix 在基线树中没有任何代码，按规约 4.3 新建；每个家族的依据等级、源码合规证明与 Linux 驱动对比见同目录的《驱动官方手册 / B 级依据查证记录》《源码合规证明》《Linux 驱动对比记录》。

## 6. 盘点结论表

| 家族 | 基线文件 | 基线已实现 | 基线缺失 | 硬编码物理地址 | 总线 / 框架对接 | 四原则裁决 | 本包结果 |
|---|---|---|---|---|---|---|---|
| tg3 | `drv_net_bcm57xx.c` | 数据通路、PHY、链路、轮询收发 | 6 个标识、无 MSI / MSI-X、无查询接口 | 无 | 已对接 WP-08；中断未对接 WP-09a | 合规 → 复用 + 补齐 | 57 个标识、MSI / MSI-X / INTx、查询接口、PMM 缓冲 |
| bnx2 | 无 | — | 全部 | — | — | 新建 | 铜口 5706 / 5708 / 5709 数据通路，固件从 `/config/firmware/` 读取 |
| bnx2x | 无 | — | 全部 | — | — | 新建 | 见《源码合规证明》第 8 节 |
| atl1 / atl1c / atl1e | 仅占位分支 | BAR 映射 | 全部数据通路 | 无 | 占位注册 | 不合规 → 重构 | 三个独立驱动 |
| alx | 无 | — | 全部 | — | — | 新建 | AR816x / AR817x 数据通路，MSI / MSI-X |
| sky2 | 仅占位分支 | BAR 映射 | 全部数据通路 | 无 | 占位注册 | 不合规 → 重构 | 43 个标识，Yukon-2 数据通路 |
| atlantic | 无 | — | 全部 | — | — | 新建 | B0 / B1 数据通路，MSI-X 时 4 个 ring pair + RSS |
| asix | 无 | — | 全部 | — | — | 新建（源码级） | 设备逻辑 + 预留给 USB 栈的传输接口 |
| Broadcom 无线 | `drv_net_brcm.c` | 无线框架 | — | — | 无线框架 | 不在范围 | 不变 |

## 7. 共用子层

七个 PCI 家族重复的 PCI 配置访问、BAR0 映射、中断申请与注册横幅抽取为 `drv_net_wp11c.c` / `.h`（`wp11c_map_bar0`、`wp11c_pci_enable`、`wp11c_find`、`wp11c_irq_setup`、`wp11c_irq_info`、`wp11c_register`）；DMA 内存分配抽取为 `drv_net_dma.h`（4 GiB 边界检查）。两者都是驱动侧辅助文件，不含 `OC_DRIVER_DECL`，不重复实现总线层已有的能力。
