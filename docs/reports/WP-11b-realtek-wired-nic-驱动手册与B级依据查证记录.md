# WP-11b-realtek-wired-nic 驱动官方手册 / B 级依据查证记录

- **查证点**：2026-12-24
- **工作包**：`WP-11b-realtek-wired-nic`
- **查证性质**：只读查证。驱动里出现的每一个寄存器偏移、位域、描述符布局、队列 / RSS / 中断参数，
  在本记录中都有一条可复核的来源：**要么是 Realtek 官方手册的章节号 + 文本行号（A 级），
  要么是 Linux 主线或 Realtek 厂商驱动源码的文件 + 行号（B 级）**。
- **纪律声明**：严禁凭记忆写驱动。本记录未列出的寄存器，驱动中不得出现；
  B 级依据实现的路径一律标注**真机待验**，**严禁把 B 级说成 A 级**。
- **行号口径**：手册行号是 `pdftotext`（默认模式）输出的**文本行号**，不是 PDF 页码；
  源码行号是所记版本的原始行号。
- **许可隔离**：B 级源码是 Linux 内核（GPL-2.0）与 Realtek 厂商驱动（GPL）的代码，
  **只作行为参考，不复制任何代码**到 Apache 2.0 的 Open Cube OS。

---

## 0. 基线声明

### 0.1 为什么必须有这份记录

网卡驱动的每个常量都是和硅片的契约。Realtek 这一代的问题比别的厂商更突出：
**RTL8168C 之后、RTL8125、RTL8126 没有公开的寄存器级官方手册**。
所以本包的证据分成两等，并且必须逐条说明每一等用在了哪里：

| 等级 | 含义 | 验证状态 |
|---|---|---|
| **A 级** | Realtek 官方 Datasheet / Registers Datasheet 的正文（章节号 + 文本行号） | 手册可直接复核 |
| **B 级** | Linux 主线 `drivers/net/ethernet/realtek/`（v6.12）或 Realtek 厂商 Linux 驱动源码的**行为**（文件 + 函数 + 行号） | **真机待验**：只能证明"参考驱动这样用"，不能证明硅片行为 |

### 0.2 A 级手册清单（本地存放，不入库）

手册只存放在仓库之外的本地目录（目录权限 700、文件 600），**从不提交、从不上传**。
下表给出文件名与 sha256，供审计者用同一份 PDF 复核。

| 手册 | 版本 | 本包用途 | sha256（前 16 位） |
|---|---|---|---|
| RTL8139C(L) Datasheet（JATR-1076-21） | Rev 1.6 | **`drv_net_rtl8139.c` 的全部寄存器 / 位定义**（§5 寄存器表、§6.1~6.24、§9 收发） | `9c0a6bd3ae35551f` |
| RTL8169 / RTL8110S Datasheet | Rev 1.21 | **C+ 驱动的基础**：寄存器映射（§5）、§6.1~6.24、描述符（§9.1/9.2） | `514ca52e56a0000b` |
| RTL8111B / RTL8168B Registers Datasheet | Rev 1.0 | **RMS / C+CR / RDSAR / MTPS 与 C+ 描述符状态位**（§2.1~2.21、描述符表） | `039db487998a2ddb` |
| RTL8139C+ Datasheet | Rev 1.6 | 仅用于型号与能力对照（C+ 描述符环模式**本包未实现**，见 §7） | `f3973ef7d9f6cc9c` |
| RTL8139C Datasheet | Rev 1.4 | 仅用于型号对照 | `a4890fe58731654b` |
| RTL8139D Datasheet | Rev 1.11 | 仅用于型号对照（8139D 与 8139C 寄存器兼容） | `6a4736355e0080ae` |
| RTL8139A/B Programming Guide | v0.1 | 仅用于型号对照 | `f7f44224b2e32cb3` |
| RTL8100C Datasheet | v1.06 | 仅用于 RTL8100（8139 兼容）型号对照 | `d8ca60fd4339316a` |
| RTL8101E-GR Datasheet | v1.1 | 仅用于 RTL8101E（8169 兼容）型号对照 | `31539c0e681d2315` |
| RTL8169SB / RTL8110SB Registers Datasheet | Rev 1.0 | 仅用于 RTL8169SB（8169 兼容）型号对照 | `25869b7994fef397` |
| RTL8169SC / RTL8110SC Registers Datasheet | Rev 1.0 | 仅用于 RTL8169SC 型号对照 | `453e82e92dd79f0e` |

**明确没有 A 级手册的代际**（因此全部是 B 级 + 真机待验）：
RTL8168C / 8168CP / 8168D / 8168E / 8168E-VL / 8168F / 8168G / 8168GU / 8168H / 8168EP / 8168FP、
RTL8117、RTL8111E~FP、RTL8125A/B/BP/D、RTL8126A、RTL8411 / 8402 / 8401、RTL8102E / 8105E / 8106E / 8107E。
这些芯片的寄存器只有厂商 NDA 文档；公开世界里唯一可引用的就是参考驱动的行为。

### 0.3 B 级依据清单

| 来源 | 版本 / 提交 | 文件（行号口径） | sha256 |
|---|---|---|---|
| Linux 主线 | tag `v6.12` → `adc218676eef25575469234709c2d87185ca223a` | `drivers/net/ethernet/realtek/r8169_main.c`（5582 行） | `c7d8ba27d0266db93d5177388b95a688d825ec7244e674a5fd2f2f10d74a0417` |
| Linux 主线 | 同上 | `drivers/net/ethernet/realtek/r8169.h`（芯片版本枚举） | `0caa32bf62eae054150f858d20d02e0da4b4aff8635e238b306cd6cf42056a2f` |
| Linux 主线 | 同上 | `drivers/net/ethernet/realtek/8139too.c`（2678 行） | `5962dfbb78f4a03e322c316f45f5ad9542b4ccab1e6d8cbc6d2e410f582c5191` |
| Linux 主线 | 同上 | `include/linux/pci_ids.h`（非 Realtek 厂商号） | `eea958f8ad7bc107fd5547455d4ff50ae00eeecd5d964f85b6ef8468e3ab6901` |
| Realtek 厂商驱动 | `r8125`（Copyright 2024 Realtek NIC software team） | `src/r8125.h`、`r8125_n.c`、`r8125_rss.c` | 压缩包 `d3a4c51c504fd347bbcee3ff7aa557527903384f5814a77c9f0121ecb1620b88` |
| Realtek 厂商驱动 | `r8126`（DKMS 打包，驱动版本 10.018.00） | `src/r8126.h`、`r8126_n.c` | `681f710b414db8a65808816076c876c505753e41cddb66fa2341953f4f465397` |
| Realtek 厂商驱动 | `r8168` | `src/r8168.h`、`r8168_n.c`、`r8168_rss.c` | `2538b086cd34f7f0a522d199c797c8660636364dd0fca4da6aecec4814847bd6` |
| Realtek 厂商驱动 | `r8168b` | `src/r8168.h`、`r8168_n.c` | `ad2b5096007fa95e3dac829fe043e66ecce32f2f294e72b95e7f3ec449f196fa` |

主线文件经 GitHub API（`torvalds/linux`，`ref=v6.12`）取得，逐个核对 git blob SHA-1 与字节数；
`raw.githubusercontent.com` 在本环境不可达，未使用。厂商压缩包只读取源码文本，**未编译、未执行**。

### 0.4 跨代差异：为什么不能"照一个驱动改改"

查证中确认的代际差异（全部是寄存器级，跨代复制常量必然出错）：

| 项目 | RTL8169 / 8110 / 8168B | RTL8168H | RTL8125B | RTL8125BP / D、RTL8126A | 来源 |
|---|---|---|---|---|---|
| RX 描述符 | 16 字节（`opts1/opts2/addr`） | **32 字节**，RSS 哈希在 +20 | **32 字节**：哈希 +8、地址 +16、opts2 +24、opts1 +28 | **16 字节**（"V4"）：地址 +0、哈希 +4、opts2 +8、opts1 +12 | 8169 DS §9.2；[r8168 r8168.h:1700-1708]；[r8125 r8125.h:1998-2062] |
| TX 敲门铃 | `TxPoll` 0x38（NPQ 位 6） | 同左 | **`TxPoll_8125` 0x90，16 位，位 n = 发送队列 n** | 同 8125 | 8169 DS §6.5；[r8125 r8125_n.c:18912-18920] |
| 中断状态 / 屏蔽 | `ISR` 0x3E、`IMR` 0x3C，16 位 | 同左，另有队列 1~3 的 8 位 `ISR1..3` / `IMR1..3` | **`IntrStatus_8125` 0x3C、`IntrMask_8125` 0x38，32 位**；队列 1~3 在 0x802 / 0x800 + 4·(q−1)，16 位 | 同 8125 | 8169 DS §6.6/6.7；[r8169:339-340]；[r8168 r8168.h:1311-1324]；[r8125 r8125.h:1461-1509] |
| RSS 控制 / 密钥 / 重定向表 | 无 | ERI 0xB8（控制）、0x90（密钥）、0x90 位图（重定向） | **MMIO 0x4500 / 0x4600 / 0x4700** | 同 8125 | [r8168 r8168.h:1700-1720]；[r8125 r8125.h:1525-1573] |
| RX 队列数 | 1 | 4（描述符交错） | 4 | 4 | [r8168 r8168.h:2535-2552]；[r8125 r8125_n.c:17227-17241] |
| 站点地址读取 | IDR0-5（0x00） | IDR0-5 | **`MAC0_BKP` 0x19E0** | 同 8125 | 8169 DS §5；[r8169:5156-5170] |
| 链路速率位 | PHYStatus 位 4（1000F） | 同左 | 位 16 以上另有 2.5G 位 | 位 12 = 5000F | 8169 DS §6.22；[r8125 r8125.h:1678]；[r8126 r8126.h:1760] |
| 中断路由 | ≤8168B 只有 INTx（8169 另清 Config2.MSIEN） | MSI / MSI-X | MSI / MSI-X | MSI / MSI-X | [r8169:5135-5154] |

### 0.5 存放与保密纪律

- 手册：只存本地仓库外目录，权限 600；B 级源码：只存工作区未跟踪目录 `work/refs/`。
  **两者都不进公开仓、不进私密仓、不进 Release、不进证据。**
- Token 不在本记录出现（只以末 4 位出现在发版证据里）。手册与 Token 的核验由主 AI 完成，子代理从未接触 Token 明文。

### 0.6 子代理参与声明

子代理在本包中**只做辅助**：收集 B 级参考源码（下载与校验）与检索公开手册线索。
**全部寄存器解读、全部驱动代码、全部自查与修正、全部动态测试由主 AI 完成**（核心任务占比远高于 70%）。

---

## 1. RTL8139 / 8139D / 8100 —— `drv_net_rtl8139.c`（A 级）

依据：RTL8139C(L) Datasheet Rev 1.6（JATR-1076-21）。行号为文本行号。

| 驱动常量 / 行为 | 值 | 手册位置（章节 / 文本行） | 驱动函数 |
|---|---|---|---|
| 寄存器窗口 | BAR0，I/O 空间，0x100 字节 | §5 寄存器表 | `driver_nic_rtl8139_setup` |
| `IDR0..5` 站点地址 | 0x00~0x05，**只允许 4 字节访问；初值自动装载自 EEPROM** | §6.1 / 文本行 581-589 | 读 + `driver_nic_rtl8139_write_mac` |
| 软复位不改变 IDR / MAR / PCI 配置空间 | `RST` 位 | §6.4 / 文本行 805-809 | `driver_nic_rtl8139_setup` |
| `TSD0..3` / `TSAD0..3` | 0x10 / 0x20 | §6.2 | `ops_send` |
| `RBSTART` / `CAPR` | 0x30 / 0x38 | §5 | RX 环 |
| `CR`（RST / RE / TE / BUFE） | 0x37，位 4 / 3 / 2 / 0 | §6.4 | 复位、使能、空判定 |
| `IMR` / `ISR` | 0x3C / 0x3E，位定义 ROK/RERR/TOK/TERR/RXOVW/FOVW/LINKCHG/TIMOUT/SERR | §6.5 / §6.6 | 中断处理 |
| `TCR` / `RCR` | 0x40 / 0x44；RCR 的 AAP/APM/AM/AB/WRAP 位 0~3、7 | §6.7 / §6.8 | 接收过滤 |
| `MPC` 漏包计数 | 0x4C，24 位，写清零 | §5 | `driver_nic_rtl8139_update_stats` |
| `9346CR` 解锁 | 0x50 = 0xC0 | §6.9 | 写 IDR / BMCR 前置 |
| `CONFIG1`、`MSR` | 0x52 / 0x58；MSR 位 7/6 = Tx/Rx 流控使能，位 3 = 10M，位 2 = LinkB（0 = 通） | §6.11 / §6.12 | 链路、流控 |
| `BMCR` / `BMSR` / `ANAR` / `ANLPAR` | 0x62 / 0x64 / 0x66 / 0x68；ANE 0x0800、RANEG 0x0200、BMSR 自协商完成 0x0020 | §6.18~6.21 | 速率 / 双工 |
| RX 包头长度**含 4 字节 CRC** | RUNT 定义："media header + data + CRC < 64 bytes" | §6.1 / 文本行 714-716 | `ops_recv`（交付长度 = 头长度 − 4） |
| ID 寄存器写入方式 | IDR0-3 一次 32 位写，IDR4-5 一次 32 位写（保留字节 6-7 写 0） | §6.1（"只允许 4 字节访问"，文本行 581-582）+ B 级 `8139too.c:1397-1398`（`rtl8139_hw_start`）、`2247-2248`（`rtl8139_set_mac_address`） | `driver_nic_rtl8139_write_mac` |

B 级补充（`8139too.c` v6.12）：接收长度去 CRC `8139too.c:1971-1975`、注释 `2038`；
TSD OWN/TOK 语义沿用存量驱动的既有实现（有 QEMU 实测史，未改动）。

**动态验证**：QEMU 10.0.13 的 `rtl8139` 模型 → 本包全部动态测试都在这一族上完成（见结项报告）。
模型只实现非 Plus 模式，A 级手册的其它章节（流控、环形缓冲）只做了源码级对照。

---

## 2. RTL8169 / RTL8110 —— `drv_net_rtl8169.c` 基础（A 级 + B 级）

A 级：RTL8169 / RTL8110S Datasheet Rev 1.21。

| 驱动常量 / 行为 | 值 | 手册位置（章节 / 文本行） |
|---|---|---|
| MAC 寄存器映射（0x00~0xEC） | IDR0-5、MAR0-7、DTCCR 0x10、TNPDS 0x20（64 位，256 字节对齐）、THPDS 0x28、TxPoll 0x38、CR 0x37、IMR 0x3C、ISR 0x3E、TCR 0x40、RCR 0x44、9346CR 0x50、PHYAR 0x60、PHYStatus 0x6C、C+CR 0xE0 | §5 / 文本行 736-806（逐项：752 DTCCR、754-757 TNPDS/THPDS） |
| `DTCCR` 统计计数器转储 / 复位 | 0x10，64 字节对齐，命令位 0 = 复位 | §6.1 / 文本行 836-838 |
| `TPPoll` | 0x38，位 7 HPQ、位 6 NPQ | §6.5 / 文本行 940-944 |
| `PHYStatus` 链路 / 速率 / 流控 | 位 1 Link、位 4 1000F、位 6/5 Tx/Rx 流控 | §6.22 / 文本行 1558-1562 |
| `RMS` 最大接收包长 | 0xDA | §6.23 / 文本行 1573-1576 |
| `C+CR`（RxVLAN / RxChkSum / PCIDAC） | 0xE0，位 6 / 5 / 4；**只能 16 位访问** | §6.24；RxVLAN / RxChkSum 文本行 1598-1599 |
| `RCR` 接受位、`TCR` IFG 与 DMA 突发长度 | — | §6.9 / §6.8 |
| 命令 `RST` 位 | 0x37 位 4 | §6.6 |
| 描述符状态字校验和位 | PID1/PID0 = **位 18:17**，IPF = 位 16、UDPF = 位 15、TCPF = 位 14；`Frame_Length` 位 13:0 **含 CRC** | §9.2 / 文本行 2925-2937 |
| VLAN：`TAVA` 位 16、`VLAN_TAG` 位 15:0（在第二个双字） | — | 文本行 2946-2948 |
| 8139 的 IDR 写入访问宽度 | （见 §1） | — |

B 级（`r8169_main.c` v6.12，`r8169:`）——芯片识别、初始化次序、访问器：

| 功能 | 行号 |
|---|---|
| 寄存器枚举 | 172-247（`rtl_registers`） |
| PCI ID 表 | 145-168 |
| 芯片名表 | 93-143 |
| 芯片版本识别（`TxConfig` XID → 版本） | 2214-2352（表 2231-2335） |
| 描述符位 | 482-544 |
| 统计计数器结构 / 读取 / 转储 | 568-609、1794-1851 |
| ERI / PHY OCP / MAC OCP 访问器 | 954-1006 / 1018-1037 / 1039-1088 |
| PHYAR / g-MDIO 访问器 | 1154-1182 / 1107-1132 |
| `rtl8169_hw_config`（链路 / 接受错误帧 / 等） | 3823-3871 |
| `rtl_hw_start_8169` | 3912-3928 |
| `rtl_hw_start_8168` / `rtl_hw_start_8125` | 3899-3910 / 3873-3897 |
| `rtl_hw_start` 总次序 | 3930-3963 |
| `rtl8169_hw_reset` | 2624-2629 |
| `rtl8169_init_phy`（genphy 软复位） | 2433-2453 |
| `rtl8169_hw_initialize` | 5293-5308 |
| 站点地址读 / 写 | 5156-5170 / 2455-2469（`rtl_rar_set`） |
| 接收配置 `rtl8169_init_rxcfg` | 2485-2513 |
| 多播表 | 2786-2824 |
| `rtl_alloc_irq`：VER_02..06 清 MSIEN 且只用 INTx；VER_07..17 只用 INTx；其余全类型 | 5135-5154 |
| `rtl8169_interrupt` | 4677-4707 |
| 中断屏蔽值 / 分配中断 | 5124-5133 / 5135-5154 |
| 发送 / 接收 | 4379-4449 / 4591-4675 |
| 接收校验和 / VLAN | 4581-4589 / 1737-1749 |
| 链路有效 / 唤醒共享 FIFO 就绪 | 5172-5180 |
| PHY-MCU 握手 | 5261-5291 |
| `rtl_init_one` | 5368-5571 |

**说明**：`RTLV_8169S`..`RTLV_8169SC_B`（VER_02..06）的收发与复位路径有 A 级手册支撑；
同一文件里 VER_07 以后的每代配置序列都是 B 级（见 §4）。**真机待验。**

---

## 3. RTL8111B / 8168B —— A 级（RTL8111B/8168B Registers Datasheet Rev 1.0）

| 驱动常量 / 行为 | 值 | 手册位置（章节 / 文本行） |
|---|---|---|
| 寄存器表（IDR / MAR / RMS 0xDA / C+CR 0xE0 / RDSAR 0xE4，256 字节对齐 / MTPS 0xEC） | — | §2.1 / 文本行 284-300、367-372 |
| `RMS`：**必须非 0 才能收包**；超长包置 RWT 与 RES | — | §2.18 / 文本行 925-935 |
| `C+CR`：RxVLAN 位 6、RxChkSum 位 5 | — | 文本行 941-945 |
| `MTPS`：单位 128 字节；000000 保留（上电值）；**驱动必须置非 0** | — | §2.21 / 文本行 967-977 |
| 描述符状态字：CRC 位 19、PID 位 18:17、IPF 16、UDPF 15、TCPF 14 | — | 文本行 3140-3152 |
| VLAN 标签字段 | — | 文本行 3067-3069 |

`MTPS` 这一条同时是存量驱动的一个缺陷：基线 `drv_net_rtl8169.c` 从不写 0xEC（盘点报告 E5）。
本包按手册与 [r8169:3899-3910] 在每次启动序列里写 MTPS。

---

## 4. RTL8168C ~ 8168FP / RTL8111 —— B 级（Linux v6.12 逐代启动序列）

| 芯片版本（枚举值） | 参考启动函数 | `r8169_main.c` 行号 |
|---|---|---|
| RTL8168C（19~22） | `rtl_hw_start_8168c_1..4` → 归并为 8168cp 系路径 | 3043-3084 |
| RTL8168CP（18、23、24） | `rtl_hw_start_8168cp_1..3` | 3043-3084 |
| RTL8168D（25、26） | `rtl_hw_start_8168d` | 3124-3145 |
| RTL8168E（32、33） | `rtl_hw_start_8168e_1/2` | 3147-3209 |
| RTL8168E-VL（34） | `rtl_hw_start_8168evl`（含站点地址 ERI 副本） | 3211-3264 |
| RTL8168F（35、36） | `rtl_hw_start_8168f_1/2` | 3211-3264 |
| RTL8411（38）、RTL8402（37）、RTL8401（14） | `rtl_hw_start_8168f` / `8402` / `8401` | 3211-3264 / 3652-3617 / 3606-3617 |
| RTL8102E（7~9） | `rtl_hw_start_8102e_1/2`、`rtl8102e` | 3562-3604 |
| RTL8105E（29、30） | `rtl_hw_start_8105e_1/2` | 3619-3650 |
| RTL8106E（39、43） | `rtl_hw_start_8106e_1/2` | 3680-3703 |
| RTL8168G（40）、RTL8168GU（42） | `rtl_hw_start_8168g` / `_g_2` | 3266-3318 |
| RTL8411B（44） | `rtl_hw_start_8411b`（含 OCP 修正） | 3347-3391 |
| RTL8168H（46） | `rtl_hw_start_8168h_1` | 3393-3452 |
| RTL8168EP（51） | `rtl_hw_start_8168ep` / `_ep_2` | 3454-3500 |
| RTL8117（53） | `rtl_hw_start_8117` | 3502-3560 |

**未移植**（每一项都在驱动文件头的清单里）：PHY 调谐表（`r8169_phy_config.c`）、PHY-MCU 固件补丁
（`r8169_firmware.c`，8117 之外同样没有）、8411B 的 OCP 修正、`rg_saw_cnt` 步进、EEE、
ASPM / 时钟请求使能（保持关闭）、巨帧。理由见 §7。

---

## 5. RTL8125A / B / BP / D、RTL8126A —— B 级（主线 + 厂商驱动）

| 项目 | 依据 |
|---|---|
| 8125A 启动、8125B 启动 | [r8169:3705-3776]（`rtl_hw_start_8125_common`）、[r8169:3801-3816]、[r8169:3778-3800]（8125a_2） |
| 8126A 启动 | [r8169:3817-3821]；厂商 [r8126 r8126_n.c:11200-11375] |
| 8125 中断寄存器（0x38 / 0x3C，32 位） | [r8169:336-340]；[r8125 r8125.h:1461-1509] |
| 8125 发敲门铃 0x90 | [r8125 r8125_n.c:18912-18920] |
| 8125B RX 描述符布局（32 字节） | [r8125 r8125.h:1998-2050] |
| 8125BP/D、8126A RX 描述符布局（16 字节 "V4"） | [r8125 r8125.h:2051-2062]；[r8126 r8126_n.c:11256-11289] |
| "V4" 描述符需要 0xD8 位 0 | [r8125 r8125_n.c:17474-17480] |
| 站点地址备份寄存器 `MAC0_BKP` 0x19E0 | [r8169:5156-5170]；[r8125 r8125.h:1525-1573 一带的寄存器定义] |
| RX 队列数 `Q_NUM_CTRL` 0x4800 | [r8125 r8125_n.c:17227-17241] |
| RSS 控制 0x4500 / 密钥 0x4600 / 重定向表 0x4700 | [r8125 r8125_rss.c:230]（控制寄存器读）、[299-343]（表）、[121-150]（密钥） |
| 8125 速率位 | [r8125 r8125.h:1678]、[r8125 r8125_n.c:6434] |
| 8126A 5000M 位 | [r8126 r8126.h:1759-1770] |
| 队列 1~3 状态 / 屏蔽、环形缓冲基址 | [r8125 r8125.h:1558-1559]、[r8125 r8125_n.c:14141-14173] |
| 8168H 的多队列 + RSS（作对照） | [r8168 r8168.h:1311-1349、1700-1720、2535-2552]；[r8168 r8168_n.c:5927-5947]；[r8168 r8168_rss.c:176、254-282] |
| 8168H 队列 1~3 状态 / 屏蔽（0x86/0x87/0xC1、0x84/0x85/0xC0） | [r8168 r8168.h:1311-1324]；[r8168 r8168_n.c:4570-4596] |

**必须如实写出的三点**：

1. **RTL8125BP / D 没有 A 级手册，主线 `r8169` 也不支持它们。** 驱动按厂商驱动的寄存器定义
   从 8125B 外推（16 字节 V4 描述符 + 0xD8 位 0），**没有任何参考驱动验证过这个组合** → **真机待验**。
2. **RTL8126A 的 5000M 位**只有厂商头文件一个来源。
3. **8125 四接收队列 + 每队列 `ISR1..3/IMR1..3` + 单 MSI-X 向量**：厂商驱动的多向量路径
   需要 20~31 个向量和厂商耦合配置（新发送描述符格式、TCAM、MCU 补丁），本包**没有实现**；
   本包走的是"单向量 + 每队列状态"的组合，**没有参考驱动在真机上验证过** → **真机待验**，
   轮询（`net_poll`，10 ms）始终兜底。

---

## 6. RTL810x —— A 级（型号）+ B 级（初始化）

8100C / 8101E-GR 的手册只用来确认型号归属（8139 兼容 / 8169 兼容）；
`rtl810x` 探针的初始化路径全部是 §4 里的 B 级序列（8102E / 8105E / 8106E / 8107E）。

---

## 7. 未移植项与理由

| 项目 | 理由 |
|---|---|
| PHY 调谐表、PHY-MCU 固件补丁、8411B OCP 修正、`rg_saw_cnt` | 许可隔离：内容是 Realtek 交付给 Linux 的二进制 / 表数据（GPL），不能复制；PHY 保持上电默认，自协商由通用 MII 完成。**真机待验**：没有调谐表的链路质量未验证 |
| EEE、ASM / 时钟请求使能、巨帧 | 同上，且无法在 QEMU 上验证；驱动主动关闭 ASPM / 时钟请求并禁用 L2/L3 延迟 |
| 8139C+ 描述符环模式（`8139cp`） | QEMU 模型不实现；与本包 `rtl8139` 的非 Plus 模式是两套编程模型。存量驱动按非 Plus 模式实现并保留 |
| 每队列中断向量（8125/8126） | 见 §5 第 3 点 |

---

## 8. 查证结论汇总

| 家族 | 证据等级 | 动态验证 | 状态 |
|---|---|---|---|
| RTL8139 / 8139D / 8100（`rtl8139`） | **A 级**（RTL8139C(L) DS Rev 1.6） | **已动态测试**（QEMU `rtl8139` 模型） | 已验证（INTx、速率/双工/流控状态、MAC 读与写、广播接收、`rx_missed` 读回、64 MiB 与 4×16 MiB 吞吐、ARP/DHCP/DNS/ICMP/HTTP/HTTPS/SSH）。**未验证**：多播哈希表只写入了 MAR 寄存器（QEMU 上没有多播流量），流控协商对等方的实际暂停帧行为，链路事件中断 |
| RTL8169 / 8110（`rtl8168`） | A 级（8169 DS Rev 1.21）+ B 级（识别 / 次序） | 无 QEMU 模型 → 源码级审查 + 《源码合规证明》 | **真机待验** |
| RTL8168B（`rtl8168`） | A 级（8111B DS Rev 1.0）+ B 级 | 同上 | **真机待验** |
| RTL8168C~FP、RTL8117、RTL8411（`rtl8168`） | **B 级**（Linux v6.12） | 同上 | **真机待验** |
| RTL8125A / B（`rtl8125`） | **B 级**（Linux v6.12 + 厂商 r8125） | 同上 | **真机待验** |
| RTL8125BP / D（`rtl8125`） | **B 级**（仅厂商，由 8125B 外推） | 同上 | **真机待验（外推）** |
| RTL8126A（`rtl8126`） | **B 级**（主线 + 厂商 r8126） | 同上 | **真机待验** |
| RTL810x（`rtl810x`） | B 级（型号：A 级手册对照） | 同上 | **真机待验** |
| MSI / MSI-X（C+ 家族） | B 级 + WP-09a 总线层（本包已对 INTx 路径动态验证） | INTx 已验证；MSI/MSI-X **无设备可测** | **真机待验** |
| 4 RX 队列 + RSS（8168H / 8125B / BP / D / 8126A） | B 级 | 无设备可测 | **真机待验** |

**本记录没有任何一条把 B 级依据标成 A 级。**

---

## 附录 A：驱动内全部来源标注（机器抽取，逐条）

由 `scripts/appendix_gen.py` 从两个驱动源文件抽取每一处方括号来源标注：
**驱动行号 → 标注原文**。标注里的 `[r8169:…]` 指 Linux v6.12 `r8169_main.c` 行号，
`[r8125 …]` / `[r8126 …]` / `[r8168 …]` 指厂商驱动源文件行号，`[8169 DS …]` / `[8111B DS …]` 指 A 级手册章节。

<!-- APPENDIX:BEGIN citations -->

| 驱动文件 | 行 | 标注 |
|---|---|---|
| `ocos/drivers/net/drv_net_rtl8169.c` | 34 | `[8169 DS]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 35 | `[8111B DS]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 36 | `[r8169]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 38 | `[r8125]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 39 | `[r8126]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 40 | `[r8168]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 89 | `[r8169:2231-2335]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 148 | `[r8125 r8125_n.c:7524-7569]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 159 | `[8169 DS]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 160 | `[8111B DS]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 164 | `[8169 DS register map 5.x, text lines 736-806]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 166 | `[8169 DS 6.1]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 170 | `[r8169:180]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 172 | `[r8169:336]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 173 | `[r8169:341]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 175 | `[8169 DS 6.5]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 175 | `[r8169:339]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 176 | `[r8169:340]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 188 | `[8169 DS 6.18]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 189 | `[r8169:250]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 191 | `[8169 DS 6.22]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 193 | `[r8169:296]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 201 | `[8169 DS 6.23]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 202 | `[8169 DS 6.24]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 204 | `[8111B DS 2.20]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 206 | `[8111B DS 2.21]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 206 | `[r8169:230]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 208 | `[r8169:326]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 214 | `[r8168 r8168.h:1311-1349, 5927-5947, 2535-2552]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 226 | `[r8125 r8125.h:1461-1509]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 227 | `[r8125 r8125_n.c:18918]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 228 | `[r8169:346]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 238 | `[8169 DS 6.6/6.7]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 239 | `[r8169:358-480]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 252 | `[r8125 r8125.h:1558-1559, r8168 r8168.h:1368-1369]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 256 | `[r8169:379]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 257 | `[8169 DS 6.6]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 261 | `[8169 DS 6.5]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 266 | `[8169 DS 6.9]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 272 | `[r8169:194]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 280 | `[r8125 r8125.h:1610]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 281 | `[8169 DS 6.8]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 286 | `[r8169:409-416]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 301 | `[r8169:443-460]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 303 | `[8169 DS line 1598]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 307 | `[r8169:459-460]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 309 | `[8169 DS 6.22]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 316 | `[r8125 r8125.h:1678, r8125_n.c:6434]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 317 | `[r8126 r8126.h:1760]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 322 | `[8169 DS 6.1]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 325 | `[r8169:273-280]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 337 | `[r8169:327-331]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 342 | `[r8169:337]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 343 | `[r8169:338]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 345 | `[r8169:482-544]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 346 | `[8169 DS 9.1/9.2]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 364 | `[r8169:501-525]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 386 | `[r8168 r8168.h:1700-1708]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 387 | `[r8125 r8125.h:1998-2050]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 388 | `[r8125 r8125.h:2051-2062]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 558 | `[r8169:307-312]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 562 | `[r8169:954-989]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 580 | `[r8169:1039-1088]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 593 | `[r8169:1018-1037]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 604 | `[r8169:2831-2851]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 628 | `[r8169:73]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 634 | `[r8169:1107-1132]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 636 | `[r8169:1154-1182]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 664 | `[r8169:5156-5170]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 694 | `[r8169:2400-2406]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 724 | `[r8169:2786-2824]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 728 | `[8169 DS reg. map]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 757 | `[r8125 r8125_n.c:6434]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 782 | `[r8169:568-609]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 805 | `[r8169:1806-1816]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 819 | `[r8169:766-776]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 823 | `[r8169:4360-4369]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 827 | `[r8168 r8168_n.c:26751-26776]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 827 | `[r8125 r8125_n.c:14476-14491]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 828 | `[r8126 r8126_n.c:11256-11289]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 845 | `[r8169:5418-5430, 2226-2337]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 847 | `[r8169:5386, 2269-2276]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 876 | `[r8169:2900-2904]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 888 | `[r8169:2853-2878]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 896 | `[r8169:2912-2916]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 915 | `[r8169:1469-1473]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 919 | `[r8169:3020-3028]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 923 | `[r8169:3030-3036]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 927 | `[r8169:2918-2941]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 934 | `[r8169:2682-2700]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 945 | `[r8169:2676-2680]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 950 | `[r8169:2702-2712]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 963 | `[r8169:1341-1347]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 970 | `[r8169:5172-5180]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 976 | `[r8169:5261-5308]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1000 | `[r8169:3823-3871]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1003 | `[r8169:3912-3928]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1011 | `[r8169:2769-2784]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1018 | `[r8169:3043-3050]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1023 | `[r8169:3211-3232]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1038 | `[r8169:3266-3287]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1047 | `[r8169:991-996]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1051 | `[r8169:3393-3452]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1067 | `[r8169:3443-3451]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1077 | `[r8169:3454-3479]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1091 | `[r8169:3481-3500]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1099 | `[r8169:3502-3560]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1127 | `[r8169:3899-3910, 3823-3871]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1131 | `[8111B DS 2.21]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1132 | `[r8169:230-237]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1135 | `[r8169:3562-3589]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1145 | `[r8169:3591-3604]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1151 | `[r8169:3038-3041]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1153 | `[r8169:3606-3617]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1156 | `[r8169:3052-3067]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1157 | `[r8169:3086-3101]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1162 | `[r8169:3103-3115]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1164 | `[r8169:3117-3122]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1168 | `[r8169:3069-3074]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1172 | `[r8169:3076-3084]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1175 | `[r8169:3082-3083]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1177 | `[r8169:3124-3145]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1184 | `[r8169:3144]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1188 | `[r8169:3619-3650]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1198 | `[r8169:3147-3176]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1206 | `[r8169:3178-3209]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1222 | `[r8169:3211-3248]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1227 | `[r8169:3250-3264]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1232 | `[r8169:3652-3678]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1244 | `[r8169:3680-3698]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1254 | `[r8169:3289-3318]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1259 | `[r8169:3366-3390]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1262 | `[r8169:3929-3963]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1279 | `[r8169:3705-3776]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1280 | `[r8169:3778-3897]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1318 | `[r8169:3700-3703, 3768]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1327 | `[r8169:3877]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1329 | `[r8169:3879-3894]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1330 | `[r8125 r8125_n.c:4649-4664]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1342 | `[r8169:2485-2513]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1354 | `[r8169:200]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1372 | `[r8169:1692-1710, 2786-2824]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1434 | `[r8125 r8125_n.c:17227-17241]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1435 | `[r8168 r8168_n.c:5927-5947]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1451 | `[r8125 r8125_rss.c:322-343]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1453 | `[r8168 r8168_rss.c:254-282, r8168.h:1316]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1523 | `[r8125 r8125.h:1525-1573]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1526 | `[r8168 r8168.h:1700-1720]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1553 | `[r8125 r8125_n.c:17474-17480]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1568 | `[r8168 r8168.h:2535-2552]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1632 | `[r8169:2756-2767]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1634 | `[r8125 r8125_n.c:14141-14143, 14169-14173]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1654 | `[r8169:5124-5133]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1661 | `[r8169:1488-1494]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1665 | `[r8168 r8168.h:1311-1324, r8168_n.c:4570-4596]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1666 | `[r8125 r8125.h:1461-1469]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1713 | `[r8169:1520-1525]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1729 | `[r8169:4682]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1750 | `[r8169:4685-4690]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1789 | `[r8169:5139-5147]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1830 | `[r8169:3930-3963]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1853 | `[r8169:2739-2748]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1937 | `[r8169:5444-5458]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1939 | `[r8169:5444]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1948 | `[r8169:1520-1525]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1965 | `[r8169:2433-2453]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 1969 | `[r8169:1794-1851]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 2006 | `[r8169:4258-4275]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 2015 | `[r8169:4371-4377]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 2016 | `[8169 DS 6.5]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 2043 | `[r8169:4614-4628]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 2045 | `[r8169:4634-4641]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 2048 | `[r8169:4630-4632]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 2064 | `[r8168 r8168_rss.c:440-446]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 2297 | `[r8169:145-168]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 2302 | `[r8125 r8125_n.c:7563-7568]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | 2363 | `[r8169:5418-5420]` |
| `ocos/drivers/net/drv_net_rtl8169.c` | — | 共 2460 行 |
| `ocos/drivers/net/drv_net_rtl8139.c` | — | 共 924 行 |

<!-- APPENDIX:END citations -->
