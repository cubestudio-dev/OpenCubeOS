# WP-11c-wired-nics-other 源码合规证明

- **日期**：2027-01-03
- **基线**：`97a770d2a` + 本包改动
- **适用对象**：QEMU 无法动态验证的家族——tg3（BCM57xx / 58xx / 59xx）、bnx2（BCM5706 / 5708 / 5709 铜口）、bnx2x（BCM5771x / 578xx，识别与只读阶段）、atl1、atl1c、atl1e、alx、sky2（Yukon-2）、atlantic（AQC1xx）、ASIX（AX88772 / AX88179，源码级）
- **依据等级**：见《WP-11c-wired-nics-other-驱动官方手册与B级依据查证记录》；本文每一行的"依据"列写的是手册章节，或 Linux 6.12.124 的函数名与 `文件:行号`（缩写同查证记录第 0.2 节）

## 1. 逐项对照（寄存器、位域、时序、中断配置）

每个驱动文件的 `#define` 都带来源注释；下表列出各族的关键项。带来源注释的寄存器定义数量：alx 234、atl1 151、atl1c 181、atl1e 134、bnx2 205、sky2 231、atlantic 62、tg3 133。

### 1.1 tg3（`drv_net_bcm57xx.c`）

| 项 | 实现 | 依据 |
|---|---|---|
| 消息中断模式 | `MSGINT_MODE`（0x6000）写 ENABLE（0x2）| ONE_SHOT_DISABLE（0x20），MSI 与 MSI-X 相同；MULTIVEC_EN（0x80）只在多个 MSI-X 向量时置位（本驱动单向量，不置） | BCM57785 Family Programmer's Guide 57785-PG106-R 第 217 页"MSI-X Vector Mode Selection"、第 522 页"MSI Mode Register"；`tg3.h:1695-1697`；`tg3_ints_init`，`tg3.c:11609-11616` |
| 中断向量申请 | 经 WP-09a：`bus_pci_irq_alloc()`，MSI-X 表项 0，失败回退 MSI，再回退 INTx（`bus_pci_irq_alloc_intx`） | `tg3.c:10546-10549`（`tg3_msi`） |
| 中断应答 | 向 `MAILBOX_INTERRUPT_0`（0x200，低双字 0x204）写 0x1：清 INTA# 并进入处理中合并 | `tg3_interrupt`，`tg3.c:7559-7561`；`tg3.h:307`、`17-18` |
| INTx 归属判断 | INTx 模式下先查状态块 `SD_STATUS_UPDATED` 与 `PCISTATE_INT_NOT_ACTIVE`（bit 1） | `tg3.c:7548-7558`；`tg3.h:257` |
| 中断重臂 | `last_tag << 24` 写回邮箱，`MISC_HOST_CTRL` 清 `MASK_PCI_INT`（0x2） | `tg3_enable_ints`，`tg3.c:1009-1029`；`tg3.h:120` |
| 接收完成 | 返回环 + 状态块轮询（芯片不写生产者环）；本包保持基线实现 | 基线驱动，`tg3_rx` |
| PCI 标识 | 57 项（`14E4:1600` ～ `1713`） | `pci_ids.h` `PCI_DEVICE_ID_TIGON3_*` |

### 1.2 bnx2（`drv_net_bnx2.c`）

| 项 | 实现 | 依据 |
|---|---|---|
| 复位 | 5709：`MISC_COMMAND_SET` SW_RESET；其余：`PCICFG_MISC_COMMAND` CORE_RST_REQ；等待 `PCICFG_PCI_CLOCK_CTL_BITS` 稳定；`PCICFG_SWAP_DIAG0` 读到 0x01020304 为端序正确 | `bnx2_reset_chip` |
| 共享内存与 MAC | MCP 暂存区签名 → 共享内存基址，无签名时固定宿主视图 0x167C00（`h:7455`）；`PORT_HW_CFG_MAC_UPPER / LOWER` 0x50 / 0x54 取站地址（`h:7220`、`7223`） | `bnx2_init_board`，`bnx2.c:8222-8234`、`8299-8308` |
| 固件 | `wl_fw_read_file()` 读取 `/config/firmware/bnx2-mips-06-6.2.3.fw` 等；RV2P 装载带页大小修正；MIPS CPU（RXP / TXP / TPAT / COM / CP）经 `CPU_MODE` SOFT_HALT（bit 10）装入 | `bnx2_init_fw`、`load_rv2p_fw` + `rv2p_fw_fixup`、`load_cpu_fw`，`bnx2.c:61-65`、`3700-3752` |
| 上下文 | 5706：vcid 循环初始化；5709：CTX 存储器初始化 + 两页宿主内存 | `bnx2_init_context`、`bnx2_init_5709_context`（`bnx2.c`） |
| 芯片初始化 | `DMA_CONFIG`、MQ 映射、RV2P / TBDR、EMAC、RBUF、HC 跳变点与节拍、`HC_CONFIG`、`MISC_ENABLE_DEFAULT`（0x17FFFFFF） | `bnx2_init_chip`（`bnx2.c`） |
| TX 环 | CID 16：`HOST_BDIDX` 0x11088、`HOST_BSEQ` 0x11090 | `MB_GET_CID_ADDR`（`bnx2.h:6600`）、`bnx2_init_tx_ring` |
| RX 环 | CID 0：`HOST_BDIDX` 0x10004、`HOST_BSEQ` 0x10008；255 个 BD，长度 1534 | `bnx2_init_rx_ring`（`bnx2.c:5218-5300`） |
| 中断 | MSI 或 MSI-X 表项 0；MSI-X 状态块布局；`PCICFG_INT_ACK_CMD` 应答序列 | `bnx2_setup_msix_tbl`（`bnx2.c:6280-6340`）、`bnx2_poll_msix` / `bnx2_interrupt` |
| PHY | 铜口经 `EMAC_MDIO_COMM`（PHY 地址 1）；速率 / 双工应用到 MAC | `bnx2_init_copper_phy`、`bnx2_setup_copper_phy`、`bnx2_set_mac_link`（`bnx2.c:1304-1372`） |

### 1.3 bnx2x（`drv_net_bnx2x.c`，识别与只读阶段）

| 项 | 实现 | 依据 |
|---|---|---|
| PCI 标识与类别 | 17 项；E1 / E1H / E2 按 `bnx2x_ids[]` 分类 | `pci_ids.h:2187-2244`；`bnx2x.h:853-872` |
| 芯片号 | `MISC_REG_CHIP_NUM` 0xA408，读 0xFFFFFFFF 视为无设备 | `bnx2x_reg.h:1501`；`bnx2x_main.c:11932-11936` |
| shrem 基址 | `MISC_REG_SHARED_MEM_ADDR` 0xA2B4；0 或 0xFFFFFFFF = 无 MCP | `bnx2x_reg.h:1838`；`bnx2x_main.c:9646`、`9651-9654` |
| shrem 有效性 | `validity_map[port]` 的 `SHR_MEM_VALIDITY_MB`（0x00200000） | `bnx2x_hsi.h:1640`；`bnx2x_main.c:9657-9659` |
| 布局 | `dev_info` 0x8；`port_hw_config[port]` 0x34 + port × 400，`mac_upper` +16 / `mac_lower` +20；`port_mb[port].link_status` 0x664 + port × 16 | `bnx2x_hsi.h:1633-1675`、`360-393`、`1194-1250` |
| 站地址字节序 | MAC[0:1] = `mac_upper` 高字节在前，MAC[2:5] = `mac_lower` 高字节在前 | `bnx2x_set_mac_buf`，`bnx2x_main.c:11484-11490`；读取 `11859-11860` |
| 固件版本 | `XSEM_REG_PRAM` 0x2C0000：major [7:0]、minor [15:8]、rev [23:16] | `bnx2x_reg.h:5934`；`bnx2x_cmn.c:2382-2387` |
| 固件文件头 | 13 段（长度、偏移）各按大端读取，偏移 4 字节对齐且不越界 | `bnx2x_fw_file_hdr.h`；`bnx2x_main.c:13423-13446` |

### 1.4 atl1（`drv_net_atl1.c`，AR8151）

| 项 | 实现 | 依据 |
|---|---|---|
| 复位 | `MASTER_CTRL` SOFT_RST，然后 PHY_ENABLE（0x140C = 1） | `atl1_reset_hw` 与 `atl1_hw.h` |
| PCIe 修正 | 0x12FC = 0x6500；0x1008 \|= 0x8000 | `atl1_main.c` / `atl1_hw.h` |
| MAC | SPI Flash 0x1F000 处以 Atmel 操作码读取 | `atl1_init_flash_opcode`、`atl1_read_mac_addr`，`atlx/atl1.c:35-41`、`487-511` |
| 环 | RFD（12 字节）/ RRD（16 字节）各 512，TPD 256；完成邮箱 `REG_MAILBOX` 0x15F0：RFD prod [10:0]、RRD cons [21:11]、TPD prod [31:22] | `atl1_hw.h:122-134`、`232-238` |
| 完成与中断 | CMB（`coals_msg_block`）DMA 回写；`IMR` 写 `intr_mask`（有中断时） | `atl1_intr`，`atlx/atl1.c:2512-2593`；MAC 控制位 `atl1_setup_mac_ctrl`，`atlx/atl1.c:1241-1276` |
| PHY | reg 18 = 0xC00、29 = 0x29、30 = 0；通告全速率；1000BASE-T 控制；BMCR RESET \| ANENABLE | `atl1_phy_config`、`atl1_phy_setup_autoneg_adv`、`atl1_setup_link`（`atlx/atl1.c`） |
| 多队列 / RSS | 单 TPD 环、单 RFD / RRD 环对，无重定向表与 RSS 密钥寄存器 | `atlx/atl1.h:122-134`、`232-238` |

### 1.5 atl1c（`drv_net_atl1c.c`，AR813x / AR8151 / AR8152 v1）

| 项 | 实现 | 依据 |
|---|---|---|
| PCIe 复位与修正 | `LINK_CTRL` 0x68、`DMA_DBG` 0x1114（bit 0） | `atl1c_hw.h:75`、`125`；`atl1c_reset_pcie`（`atl1c_main.c:88-134`）、`atl1c_pcie_patch` |
| 主控 | `MASTER_CTRL` 0x1400：INT_RDCLR（bit 14）、SOFT_RST（bit 0）、中断节拍使能 | `atl1c_hw.h:192-213` |
| MAC 控制 | `MAC_CTRL` 0x1480：速率、CRC32 哈希、广播、校验和卸载 | `atl1c_hw.h:365-372` |
| 描述符环 | RFD / RRD / TPD / CMB；`configure_des_ring` | `atl1c_configure_des_ring`、`atl1c_init_ring_ptrs`（`atl1c_main.c:1079-1137`） |
| PHY | 内部 PHY：dbg 寄存器与扩展寄存器初始化序列，`atl1c_phy_config`、`atl1c_phy_setup_adv` | `atl1c_main.c` `atl1c_phy_config`；`atl1c_hw.c` `atl1c_phy_setup_adv` |
| 中断 | ISR / IMR；MSI 映射表（`MSI_MAP_TBL1/2`、`MSI_ID_MAP`）；表项 0 解除屏蔽 | `atl1c_main.c:357-380`、`806-827`；`atl1c_hw.c:1034-1045` |
| 多队列 / RSS | `RXQ.RSS_MODE_DIS`，重定向表寄存器不动 | `atl1c_sw_init`（`tx_queue_count = 1`） |

### 1.6 atl1e（`drv_net_atl1e.c`，AR813E / AR8152 v2）

| 项 | 实现 | 依据 |
|---|---|---|
| 型号区分 | 1969:1026（L1E）、1969:1066（版本 ≥ 0xF0 为 L2E revB） | `atl1e_main.c:12`、`atl1e_hw.h` |
| PCIe 初始化 | `l1e_init_pcie` | `atl1e_init_pcie`（`atl1e_hw.c`） |
| 硬件复位 | `l1e_reset_hw`（`atl1e_irq_reset` 的寄存器序列） | `atl1e_irq_reset`、`atl1e_reset_task`（`atl1e_main.c`） |
| RX FIFO | 两页（1536 字节、32 字节对齐）+ 每页一个 32 位写偏移邮箱，每帧后回收（page_size 0） | `atl1e_hw.h` 与 `atl1e_main.c` 的 RX 页设置 |
| TPD 环 | 256 项；门铃 `REG_MB_TPD_PROD_IDX` 0x15F0；完成 `REG_TPD_CONS_IDX` 0x1804 | `atl1e_hw.h` |
| 中断 | `IMR_NORMAL_MASK`；ISR / IMR；MSI | `atl1e_intr`（`atl1e_main.c`） |
| PHY 修正 | dbg 0x0B = 0xBC00、0x00 = 0x02EF、0x12 = 0x4C04、0x04 = 0x8BBB、0x05 = 0x2C46；`INT_CTRL` 0x0C00 | `atl1e_phy_config`、`atl1e_phy_setup_autoneg_adv`（`atl1e_main.c`、`atl1e_hw.c`） |
| RSS | RSS 关闭（`rrs_type` 不含 HASH 位、不设 RSS 模式） | `atl1e_main.c:1003-1017` |

### 1.7 alx（`drv_net_alx.c`，AR816x / AR817x）

| 项 | 实现 | 依据 |
|---|---|---|
| MAC 复位 | `MASTER` 0x1400 DMA_MAC_RST（bit 0）；`MAC_STS` 0x1410 等待 IDLE（0xF） | `reg.h:114`、`126`、`152-160`；`alx_reset_mac`（`hw.c`） |
| PHY 复位 | `PHY_CTRL` 0x140C：POWER_DOWN、PLL_ON、RST_ANALOG、IDDQ、GATE_25M、LEDMODE、DSPRST_OUT | `reg.h:133-146`；`alx_reset_phy` |
| PCIe | `alx_reset_pcie` | `alx_reset_pcie`（`hw.c`） |
| 速率 | `alx_setup_speed` | `alx_setup_speed_duplex`（`alx/hw.c:722`） |
| 环与队列 | RX / TX 描述符环，`init_ring_ptrs` | `alx_alloc_rx_ring` / `alx_alloc_tx_ring`、`alx_init_ring_ptrs`（`alx/main.c`） |
| 中断 | ISR / IMR / `INT_RETRIG`；MSI / MSI-X 映射（`MSI_MAP_TBL1/2`、`MSI_ID_MAP`），表项 0 解除屏蔽 | `main.c:357-380`、`806-827`；`hw.c:1034-1045` |
| RSS | `RXQ0` 先置 RSS_HASH_EN 等，随后按参考关闭（`alx_disable_rss`） | `reg.h:342-364`；`hw.c:923-927`、`1005-1007`；`main.c:1144` |

### 1.8 sky2（`drv_net_sky2.c`，Yukon-2）

| 项 | 实现 | 依据 |
|---|---|---|
| 芯片识别 | `B2_CHIP_ID` 0x11B、`B2_MAC_CFG` 0x11A，按芯片置特性位与 `hw_mhz` | `sky2.h:283-284` |
| 复位 | ASF 关闭、`CTST` RST_SET / RST_CLR、PCI 状态清除、上电、定时器、RI 超时、状态 BMU | `sky2.h:255`、`385-387`；`sky2_reset` |
| PHY | 通用铜口：`MDI_XMODE` 0x30、通告全速率、1000T 全双工、`INT_MASK` AN_COMPL | `sky2_phy_init`，`sky2.c:350-387`、`413-489` |
| MAC | `mac_init` | `sky2_mac_init`，`sky2.c:898-1034` |
| RAM | `ramset` | `sky2_ramset`，`sky2.c:1037-1074` |
| 队列 | `qset`；RX 提交 ADDR64 + PACKET LE；TX 单 LE，门铃 `PREF_UNIT_PUT_IDX` | `sky2_qset`（`sky2.c:1079-1082`）、`sky2_rx_submit`、`sky2_xmit_frame` |
| 状态译码 | OP_RXSTAT / OP_TXINDEXLE | `sky2_status_intr`（`sky2.c`） |
| 中断 | 读 `Y2_SP_ISRC2` 即屏蔽；`LISR` 重开；`recv` 中 `STAT_CTRL` CLR_IRQ | `sky2.h:343-352`；`sky2_intr` |
| 链路 | `PHY_M_PS_LINK_UP` | `sky2_link_up` / `sky2_phy_speed`（`sky2.c`）；位定义 `sky2.h` |

### 1.9 atlantic（`drv_net_atlantic.c`，AQC1xx B0 / B1）

| 项 | 实现 | 依据 |
|---|---|---|
| 软复位 | RBL / FLB 两条路径：0x404、0x53C、0x3A0、0x32A8、0x388、0x520、0x704 | `hw_atl_utils_soft_reset_rbl / flb`，`u:171-238` |
| 固件邮箱 | RAM 信号量（0x3A0 + 4 × 2）、`MIF_ADDR` 0x208、`MIF_VAL` 0x20C、`MIF_CMD` 0x200 | `u:23-24`、`330-340` |
| MAC | eFuse 0x364 起 160 字节，双字字节翻转 | `fw2x.c:279-299` |
| 单播过滤 | 33 项（`HW_ATL_B0_MAC_MAX` = 33U）；MSB 寄存器 0x5114 + 8 × i：使能 bit 31、动作 [18:16]；LSW 0x5110 + 8 × i | `hw_atl_b0_internal.h:28`；`hw_atl_llh_internal.h:834-872`；`b:502-504`、`536-559` |
| 广播 | `RX_FILTER_BC` 0x5100：动作 1（bit 12）、阈值 | `b:527-528` |
| VLAN | TPID 0x8100 / 0x88A8；promiscuous VLAN、接受无标签帧 | `b:513-519` |
| TX 路径 | 0x7900、0x7820、0x7824、0x7B40、0x7040 | `b:449-472` |
| RX 路径 | 0x5700、0x54C0、0x5100、0x5110 + 8i、0x5270、0x5250、0x5284、0x5280、0x5A30、0x5040 | `b:487-534` |
| 固件控制 | `FW_CONTROL` 0x368 全速率（0xF20）、`FW_CONTROL2` 0x36C（流控位） | `f:179-245` |
| PCI | 控制寄存器 6（0x1014）、TX DMA 请求上限 24 | `b:587-595` |
| 中断 | `ITR_GLOBAL_CTL` 0x2300：MSI-X 0x20000026 / MSI 0x20000025 / INTx 0x20000080；自动屏蔽 0x2090；`GEN_IRQ_MAP` 0x2180；环映射 0x2100 + 4 × (ring / 2)（偶环 RX 向量 [12:8] / 使能 15、TX [28:24] / 使能 31；奇环 [4:0] / 7、[20:16] / 23） | `b:606-623`；`aq_hw_atl_igcr_table_`；`hw_atl_llh.c:132-300` |
| 环寄存器 | TX 基址 0x7C00 + 0x40q、控制 0x7C08 + 0x40q（EN bit 31、LEN [12:3]）、尾 0x7C10 + 0x40q；RX 0x5B00 / 0x5B08 / 0x5B10 + 0x20q、缓冲大小 0x5B18 + 0x20q | `r:559-568`、`1635-1714`、`477-501`、`188` |
| 描述符 | TXD 16 字节：`LEN` [19:4]、TYPE bit 0、DD bit 20、EOP bit 21、WB bit 27；`ctl2` 载荷长度 << 14；RX 写回：DD bit 0、EOP bit 1、rx_stat [5:2] | `hw_atl_utils.h:18-46`；`hw_atl_b0_internal.h:38-46`、`127-131` |
| RSS | `RX_FLT_RSS_CONTROL1` 0x54C0 = 0xA2222222（8 TC、2 位索引）；密钥 40 字节经 0x54D0（ADDR [4:0]、WE bit 5）/ 0x54D4，每双字按大端写；重定向表 64 项 × 3 位打包为 13 个半字经 0x54E0（ADDR [3:0]、WE bit 4）/ 0x54E4 | `b0_internal.h:73-74`、`155`；`b:207-270`；`r:903-930` |
| 链路 | `FW_STATE` 0x370 的速率位（0xF20） | `f:247-277` |

### 1.10 ASIX（`drv_net_asix.c`，源码级）

| 项 | 实现 | 依据 |
|---|---|---|
| 厂商请求 | 请求类型 0x40（输出）/ 0xC0（输入），请求 0x01；AX88772 命令码 0x06 / 0x07 / 0x08 / 0x0A / 0x13 / 0x14 / 0x0F / 0x10 / 0x1B / 0x20 / 0x22 | `asix.h:37-65` |
| AX88179 寄存器访问 | `AX_ACCESS_MAC` 0x01、`AX_ACCESS_PHY` 0x02、`PHY_ID` 0x03、`PHYPWR_RSTCTL` 0x26 | `ax88179_178a.c:30-33`、`17` |
| PHY 访问 | AX88772：先 `SET_SW_MII`，`READ / WRITE_MII_REG`（value = PHY、index = 寄存器、2 字节小端） | `asix_common.c` `asix_mdio_read / write` |
| 接收头 | AX88772：4 字节小端，长度 [15:0]、反码 [26:16]、2 字节对齐；AX88179：尾部 4 字节给出包数与头偏移，每包 4 字节头，长度 [28:16]，CRC / DROP 错误位 29 / 31 | `asix_common.c:139-200`；`ax88179_178a.c:1380-1470`、`28-29` |
| 发送头 | AX88772：4 字节（长度 + 反码）；AX88179：8 字节（长度、补齐长度） | `ax88179_tx_fixup` |
| 端点 | 由 USB 栈传入（`asix_usb_attach()` 参数），不写死 | 《AX88179 Datasheet》v1.3.1 第 5.3 节（端点来自配置描述符） |
| 多队列 / RSS / MSI | 不适用：单批传输端点、无中断 | 协议层事实 |

## 2. 规约逐条对照

| 规约 | 结果 |
|---|---|
| 4.2 存量四原则 | tg3 合规存量复用 + 补齐；AR81xx / Yukon 占位分支不合规，原地重构为真实驱动；3c59x / nForce 分支不动；见《存量驱动盘点报告》 |
| 4.4 A 级优先 | tg3 MSI / MSI-X 与 ASIX 硬件层为 A 级；其余各族 A 级不可得，尝试过程记录在案；B 级实现标注真机待验 |
| 4.5 源码级审查 | 本文第 1 节逐项对照 |
| 4.6 MSI / MSI-X 与多队列 / RSS | 见第 3 节 |
| 4.7 全功能 | 见第 4 节（含缺口与原因） |
| 4.8 总线与框架 | 见第 5 节 |

## 3. MSI / MSI-X 与多队列 / RSS

| 家族 | 硅件有 MSI / MSI-X | 本驱动 | 硅件有多队列 / RSS | 本驱动 |
|---|---|---|---|---|
| tg3 | 是 | MSI-X 表项 0（MULTIVEC），MSI，INTx 回退 | 多接收环（57765 代起） | 单环，RSS 不适用（与参考驱动的单队列一致） |
| bnx2 | 是 | MSI-X 表项 0 或 MSI | 5709 多环 RSS | 单环，RSS 关闭（`WP-11c-P3-82`） |
| bnx2x | 是 | 未申请（数据通路未实现） | 是 | 未实现（`WP-11c-P2-83`） |
| atl1 | 是 | MSI，INTx 回退 | 无 | 不适用 |
| atl1c | 是 | MSI-X / MSI | RSS 模式位存在 | 单队列，RSS 关闭（参考同） |
| atl1e | 是 | MSI，INTx 回退 | RSS 密钥寄存器存在 | 单队列，RSS 关闭（`WP-11c-P3-90`） |
| alx | 是 | MSI-X（表项 0）/ MSI / INTx | RSS 引擎存在 | 单队列，RSS 关闭（`WP-11c-P3-90`） |
| sky2 | 是 | MSI-X / MSI / INTx | 每端口一个接收队列 | 不适用（可计算哈希但不能导向多队列） |
| atlantic | 是 | MSI-X / MSI / INTx | 是 | MSI-X 时 4 个 ring pair + RSS（密钥、64 项重定向表） |
| ASIX | 不适用 | — | 不适用 | 不适用 |

所有 PCI 家族的中断都经 WP-09a 总线层申请（`bus_pci_irq_alloc` / `bus_pci_irq_alloc_intx`），处理函数只应答，接收由 `net_poll()` 排空环；队列与中断状态经 `driver_nic_ops_ext_t.get_queue_info` / `get_irq_info` 提供。

## 4. 全功能对照与缺口

| 功能 | 覆盖情况 |
|---|---|
| 链路状态与速率 | 全部 PCI 家族（bnx2x 为共享内存只读） |
| MAC 读取 | 全部家族（ASIX 经 `READ_NODE_ID` / MAC 寄存器） |
| MAC 写入 | tg3 / bnx2 / atlantic / sky2 等有可写站地址寄存器的家族提供 `set_mac`，并以回读为准；无此能力的家族不提供 |
| 收发队列与数据帧收发 | tg3、bnx2、atl1、atl1c、atl1e、alx、sky2、atlantic；ASIX 源码级；bnx2x 未实现 |
| VLAN | 链路层由网络栈处理；atlantic 置 TPID 与无标签接受；其余家族按参考默认 |
| 校验和卸载 | 参考驱动中作为可选特性的 TX / RX 校验和卸载未在本包接入（WP-11b-fix1 的 `svc_net_offload` 契约只在 Realtek 驱动实现）；atlantic 的写回描述符已带校验和状态位，供后续接入 |
| TSO / LRO | 未接入（原因同上） |
| 流控 | atlantic 固件控制位置流控位；其余家族按参考默认（IEEE 802.3x PAUSE 的 MAC 侧使能位） |
| 统计 | 各驱动维护软件计数（收发包、丢弃、错误、中断计数），经 `get_queue_info` 报告；硬件统计寄存器未读取 |
| 错误处理与复位 | 各驱动有软复位路径与中断错误位处理；总线错误 / DMA 错误的中断位按参考清除并计数 |
| 缺口 | 第 1 节各表的最后一行与《查证记录》第 3 节；全部登记在 KNOWN_ISSUES.md（`WP-11c-P2-78` ～ `WP-11c-P3-91`） |

## 5. 总线与框架对接

- PCI 配置访问、BAR 映射：`driver_pci_read_config` / `driver_pci_read_bar`（WP-09a）；BAR0 经配置空间取得，无硬编码物理地址。
- 中断：`bus_pci_find`、`bus_pci_irq_alloc`、`bus_pci_irq_alloc_intx`、`bus_pci_irq_mode`（WP-09a）；路由沿用 WP-09b 的成果，驱动不做路由。
- 注册：每个驱动一个 `OC_DRIVER_DECL("nic", ...)`，由 WP-08 框架收集并探测；成功后 `nic_dev_add()` + `nic_dev_set_ext()`。
- 网卡类型枚举追加：`NIC_TYPE_ALX` = 15 ～ `NIC_TYPE_ASIX` = 23，`NIC_TYPE_LAST` 同步。
- ASIX：`asix_usb_attach(const asix_usb_ops_t *ops, void *dev, u16 vendor_id, u16 device_id, u8 ep_in, u8 ep_out)`，传输接口（控制传输、批量传输、日志）由 USB 栈提供；无 USB 栈时探测只报告，编译不依赖 USB 栈。
- 共用子层：`drv_net_wp11c.c` / `.h`、`drv_net_dma.h`（NAK 命名，驱动侧辅助，无 `OC_DRIVER_DECL`）。

## 6. 十二条硬性规则的机械检查

| 检查 | 结果 |
|---|---|
| 许可证隔离 | 13 个本包文件 SPDX 均为 Apache-2.0；GPL 字样 0 处；无 GPL 代码块 |
| 无硬编码物理地址 | 指针强转字面地址 0 处 |
| i18n | 28 个新键在 `etc/i18n/l0/{en,zh}.json` 中均存在；控制台输出的唯一字面量是一个换行 |
| 编译 | `-Wall -Wextra -Werror` 下 0 error 0 warning（`make all` 结果见结项报告） |
| 用户可用性 | 可模拟设备上的动态套件与真机待验标注见结项报告 |

## 7. 源码自查发现并修正的问题（透明记录）

- atlantic 的单播过滤循环次数最初写成 38；对照 `hw_atl_b0_internal.h:28`（`HW_ATL_B0_MAC_MAX` = 33U）更正为 33。
- tg3 中断处理最初不区分 INTx；补充 `tg3_interrupt` 的归属判断（`tg3.c:7548-7558`），INTx 模式下不启用 `MSGINT_MODE`。
- tg3 的 `MSGINT_MODE` 最初只写 ENABLE（及 MSI-X 时的 MULTIVEC）；对照 `tg3_ints_init`（`tg3.c:11609-11616`）补充 ONE_SHOT_DISABLE（0x20）——参考驱动对所有消息模式都置该位。
- 内核映像预算：九个家族在 -O2 下使映像距 0x400000 上限仅 4 KiB；按无线块的先例把本包驱动与 WP-11a / WP-11b 的 Intel / Realtek 驱动改为 -Os 编译（只改代码生成，不改源码），`__end_of_kernel` 回到 0x3FB000。
