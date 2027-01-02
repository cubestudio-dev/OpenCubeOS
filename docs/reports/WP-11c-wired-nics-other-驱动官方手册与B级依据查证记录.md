# WP-11c-wired-nics-other 驱动官方手册 / B 级依据查证记录

- **查证点**：2027-01-03
- **工作包**：`WP-11c-wired-nics-other`
- **查证性质**：只读查证。驱动里出现的每一个寄存器偏移、位域、描述符布局、队列 / RSS / 中断参数，在源码里都带一条可复核的来源注释：**要么是官方手册的章节与页码（A 级），要么是 Linux 6.12.124 对应驱动源码的文件与行号（B 级）**。本记录写明每个家族选用的等级、A 级手册的尝试过程与未采用 A 级的原因。

## 0. 基线声明

### 0.1 等级定义

- **A 级**：芯片厂商公开发布的寄存器级手册（Programmer's Guide / Datasheet），逐条标注章节或页码。
- **B 级**：Linux 内核对应驱动源码中体现的硬件原理（寄存器偏移、位域、描述符、时序、初始化顺序）。只取硬件事实，不复制代码；实现独立编写，许可证为 Apache 2.0。
- B 级实现全部标注"真机待验"。

### 0.2 参考树

Linux 6.12.124 源码树，路径 `drivers/net/ethernet/{broadcom,atheros/{atlx,atl1c,atl1e,alx},marvell,aquantia/atlantic}`、`drivers/net/usb`、`include/linux/pci_ids.h`。驱动源码注释中的缩写：`h:` = 寄存器头文件、`c:` / `m:` = 主驱动文件、`b:` = `hw_atl_b0.c`、`r:` = `hw_atl_llh_internal.h`、`u:` = `hw_atl_utils.c`、`f:` = `fw2x.c`、`x:` = `ax88179_178a.c`。

### 0.3 A 级手册

| 家族 | A 级手册 | 状态 |
|---|---|---|
| tg3（BCM57780 / 57785 / 57761 / 57765 / 57791 一代） | Broadcom《BCM57785 Family Programmer's Guide》57785-PG106-R：第 217 页"MSI-X Vector Mode Selection"、第 522 页"MSI Mode Register" | 已获得，用于 MSI / MSI-X 编程；手册归档在非公开位置，不入公开仓 |
| tg3 早期型号（5700 ～ 5709、5714 ～ 5719） | 无公开寄存器手册 | B 级（`tg3.h` / `tg3.c`） |
| bnx2 / bnx2x | 无公开寄存器手册（见 1.2、1.3） | B 级 |
| Atheros atl1 / atl1c / atl1e / alx | 无公开寄存器手册（见 1.4） | B 级 |
| Marvell sky2 | 无公开寄存器手册（见 1.5） | B 级 |
| Aquantia atlantic | 无公开寄存器手册（见 1.6） | B 级 |
| ASIX AX88179 | ASIX《AX88179 Datasheet》v1.3.1（41 页，公开分发副本，sha256 `5f6fb75413a2c22b6e8622014e82b2a030de7547d1499c839d9c730efda2ff40`）：引脚、EEPROM / eFuse 映射（第 4 节，Node ID 第 4.1.1 节）、电气参数、封装 | A 级，但只覆盖硬件层；不含寄存器级编程模型 |
| ASIX AX88772 | 未获得 | B 级 |

### 0.4 子代理参与声明

子代理只做了资料整理：sky2、atlantic 两个家族的寄存器事实清单，以及 bnx2x 的事实清单（667 行，逐条带 `file:line` 引用）。全部驱动代码、本记录、合规证明与 Linux 对比由执行本包的会话编写，不经子代理；子代理未接触任何凭据。

## 1. A 级尝试过程（搜索渠道、查询、结果）

以下为 2027-01-03 的实际搜索记录（公开网络搜索）：

### 1.1 tg3

BCM57785 家族手册已获得并用于 MSI / MSI-X（第 0.3 节）。早期型号的寄存器（5700 ～ 5709 代）没有对应的手册可核对，这些型号的寄存器沿用基线驱动中标注为 `tg3.h` / `tg3.c` 行号的 B 级来源，本包未改写其数据通路。

### 1.2 bnx2（BCM5706 / 5708 / 5709）

- 查询："Broadcom BCM5709 NetXtreme II programmer's guide register manual bnx2 datasheet pdf"。
- 结果：只命中《Broadcom NetXtreme II Network Adapter User Guide》（安装与操作指南）、Dell / Cisco 的适配器说明页与 Broadcom 支持下载页；没有寄存器级手册。
- 结论：A 级不可得，采用 B 级（`bnx2.h` 的寄存器与位域、`bnx2.c` 的初始化顺序与固件文件名）。

### 1.3 bnx2x（BCM5771x / 578xx）

- 查询："Broadcom BCM57711 BCM57810 NetXtreme II 10GbE programmer's guide register reference manual bnx2x"。
- 结果：同一份用户指南、Broadcom《NX1_NX2_RSS Software User Manual》（驱动配置说明）、适配器说明页；没有寄存器级手册。
- 结论：A 级不可得，采用 B 级（`bnx2x_main.c`、`bnx2x_hsi.h`、`bnx2x_reg.h`、`bnx2x_fw_file_hdr.h`、`bnx2x_sp.c`、`bnx2x_link.c`、`bnx2x_init_ops.h`）。

### 1.4 Atheros（AR813x / AR815x / AR816x / AR817x）

- 查询："Qualcomm Atheros AR8161 AR8131 AR8151 alx atl1c datasheet register programming manual pdf"。
- 结果：Dell 与 Microsoft 更新目录的驱动下载页、FreeBSD `alc(4)` 手册页、Qualcomm 文档站的一份文档（`docs.qualcomm.com` 编号 80-PT790-1）；打开该链接只到达登录页，内容不可得。
- 结论：A 级不可得，采用 B 级（`atlx/atl1.h`、`atlx/atl1.c`、`atlx/atlx.c`、`atl1c/atl1c_hw.h`、`atl1c/atl1c_main.c`、`atl1e/atl1e_hw.h`、`atl1e/atl1e_main.c`、`alx/reg.h`、`alx/hw.c`、`alx/main.c`）。

### 1.5 Marvell Yukon-2（88E80xx）

- 查询："Marvell Yukon-2 88E8056 88E8075 sky2 register datasheet programmer's manual pdf"。
- 结果：Marvell《Alaska 88E151x Datasheet》（PHY 收发器，不是 Yukon-2 控制器）、Yukon II 新闻稿、Marvell 文档库首页、Microsoft 更新目录；没有 Yukon-2 控制器的寄存器手册。
- 结论：A 级不可得，采用 B 级（`sky2.h`、`sky2.c`）。

### 1.6 Aquantia Atlantic（AQC1xx）

- 查询："Aquantia AQC107 AQC113 atlantic register map programming guide datasheet hardware interface specification"。
- 结果：Marvell AQC113 / AQC114 产品简介、OPNsense 驱动配置文章、DPDK Atlantic 驱动文档、AQR113 PHY 规格书、NetBSD `aq(4)` 手册页；没有寄存器手册。
- 结论：A 级不可得，采用 B 级（`hw_atl_b0.c`、`hw_atl_b0_internal.h`、`hw_atl_llh_internal.h`、`hw_atl_utils.c`、`fw2x.c`、`aq_nic.c`、`aq_vec.c`、`aq_ring.c`、`aq_pci_func.c`）。

### 1.7 ASIX（AX88772 / AX88179）

- 查询："ASIX AX88772 AX88179 datasheet programming guide register request specification pdf"。
- 结果：公开分发的《AX88179 Datasheet》v1.3.1（96boards 的 Vision mezzanine 资料页）、Amazon 商品图、ASIX 支持下载页、alldatasheet 的 AX88772 页。
- 对《AX88179 Datasheet》v1.3.1 的核对：已下载并阅读（sha256 见第 0.3 节）。目录为引脚、信号描述、功能描述、EEPROM / eFuse 映射、USB 配置结构、电气参数、封装、订购信息、DWOL 附录。第 4.1.1 节"Node ID (00~02h)"写明 Node ID 0 ～ 5 即 MAC 地址；第 4 节多处写明"请参考 AX88179 EEPROM User Guide"。全文没有厂商请求码、寄存器映射、收发头格式——这些在 ASIX 不公开发布的编程指南中。
- ASIX 支持下载页：页面由脚本加载，抓取只得到分类标题（"Product Brief, Product Introduction and Datasheet"、"Reference Manuals and User Guides"），没有可下载的编程指南。
- 结论：A 级手册存在但只覆盖硬件层（已用于核对 MAC 地址来源与"端点由描述符给出"的做法）；协议层采用 B 级（`asix.h`、`asix_common.c`、`asix_devices.c`、`ax88179_178a.c`）。AX88772 的手册未获得，B 级。

## 2. 各家族 B 级依据与参考原因

| 家族 | 驱动文件 | B 级来源（文件） | 参考内容 | 依据等级 | 标注 |
|---|---|---|---|---|---|
| tg3 | `drv_net_bcm57xx.c` | `tg3.h`（寄存器与位域）、`tg3.c`（初始化顺序、`tg3_interrupt` 7539 ～ 7566、`tg3_enable_ints` 1009 ～ 1030） | MSI / MSI-X 之外的寄存器与数据通路 | A 级（MSI / MSI-X）+ B 级（其余） | 真机待验 |
| bnx2 | `drv_net_bnx2.c` | `bnx2.h`（201 处寄存器引用）、`bnx2.c`（复位、上下文、固件加载与文件名、环初始化） | 寄存器、上下文内存、固件文件格式、环协议 | B 级 | 真机待验 |
| bnx2x | `drv_net_bnx2x.c` | `bnx2x_hsi.h`（shmem 布局 1633 ～ 1675、`port_hw_cfg` 360 ～ 393、`port_mb` 1194 ～ 1250）、`bnx2x_reg.h`（0xa2b4、0xa408、0x2c0000）、`bnx2x_main.c`（9646、9657、11050、11484、11859）、`bnx2x_cmn.c`（2382 ～ 2387）、`bnx2x_fw_file_hdr.h` | PCI 标识、芯片类别、shmem 读取、固件文件头 | B 级 | 数据通路未实现（见合规证明第 8 节） |
| atl1 | `drv_net_atl1.c` | `atlx/atl1.h`（寄存器）、`atlx/atl1.c`（`atl1_intr` 2512 ～ 2593、`atl1_init_hw`、SPI Flash MAC 读取 `atl1_read_mac_addr` 487 ～ 511）、`atlx/atlx.c`（中断掩码辅助） | 寄存器、RFD / RRD / TPD 环、邮箱寄存器 | B 级 | 真机待验 |
| atl1c | `drv_net_atl1c.c` | `atl1c_hw.h`（164 处寄存器引用）、`atl1c_main.c`（初始化顺序、中断 357 ～ 380） | 寄存器、描述符、MSI / MSI-X 映射表、PHY 修正 | B 级 | 真机待验 |
| atl1e | `drv_net_atl1e.c` | `atl1e_hw.h`（129 处寄存器引用）、`atl1e_main.c`（初始化、RRS 类型 1003 ～ 1017、RSS 模式 1017） | 寄存器、TPD / RX FIFO 页、邮箱、PHY 修正 | B 级 | 真机待验 |
| alx | `drv_net_alx.c` | `alx/reg.h`（184 处寄存器引用）、`alx/hw.c`（`alx_disable_rss` 923 ～ 927、`alx_setup_mac_clk` 等）、`alx/main.c`（中断 357 ～ 380、MSI 映射 806 ～ 827） | 寄存器、描述符、队列、中断映射 | B 级 | 真机待验 |
| sky2 | `drv_net_sky2.c` | `sky2.h`（224 处寄存器引用）、`sky2.c`（复位、`sky2_phy_init`、LE 格式、状态译码） | 寄存器、LE 位域、PHY 初始化 | B 级 | 真机待验 |
| atlantic | `drv_net_atlantic.c` | `hw_atl_llh_internal.h`（寄存器地址与位域）、`hw_atl_b0.c`（`hw_atl_b0_hw_init_*`、环初始化 749 ～ 818、RSS 207 ～ 270、中断 606 ～ 623）、`hw_atl_utils.c`（软复位、MAC 读取）、`fw2x.c`（链路状态） | 寄存器、描述符、环、RSS、固件邮箱 | B 级 | 真机待验 |
| asix | `drv_net_asix.c` | `asix.h`（命令码 37 ～ 65）、`asix_common.c`（RX 头解码 139 ～ 200、PHY 访问）、`ax88179_178a.c`（RX / TX 头、PHY 访问 339）、`asix_devices.c`（USB 标识 1486 ～ 1640） | 厂商请求、PHY 访问、收发头格式 | A 级（硬件层）+ B 级（协议） | 真机待验；USB 栈（WP-14）待接入 |

## 3. 未移植项与理由

| 项 | 理由 |
|---|---|
| bnx2 SerDes 型号（5706S / 5708S / 5709S） | 光纤 PHY 块序列（SHNIC / BobCat）无板卡与手册核对，先完成铜口型号；台账 `WP-11c-P3-81` |
| bnx2 多向量 RSS | 参考驱动按每个 MSI-X 向量一环、每向量一个状态块驱动；本驱动绑定一个向量；台账 `WP-11c-P3-82` |
| bnx2x 数据通路 | 需要固件文件 init-op 解释器、ILT / CDU 上下文、五种 ramrod 与板级 PHY 初始化；关键布局在无手册、无硬件时无法核对；台账 `WP-11c-P2-83` |
| alx / atl1e 的 RSS | 参考驱动均以单队列运行并关闭 RSS，且无可获得来源描述重定向表；台账 `WP-11c-P3-90` |
| sky2 按芯片的 LED / AFE 修正 | 影响链路灯与特定板卡的信号调校，不影响帧通路；台账 `WP-11c-P3-85` |
| atlantic A0 / AQC113 及之后 / 固件 1.x、EEE / PTP / 协商流控 | 寄存器块或协议不同，不在本包阅读的参考文件内；台账 `WP-11c-P3-87` |
| ASIX 的动态验证 | 系统尚无 USB 栈（WP-14）；台账 `WP-11c-P2-88` |
| Marvell 11AB:4320（Yukon-1） | 不属于 Yukon-2，也不在本包芯片族清单内；台账 `WP-11c-P3-89` |

## 4. 存放与保密纪律

手册只存放在非公开位置并归档到非公开仓库，不进入公开仓；公开仓中的本记录只引用手册的公开文档编号与章节页码。规约文件同样只存本地与非公开仓库。任何凭据都不进入任何仓库。
