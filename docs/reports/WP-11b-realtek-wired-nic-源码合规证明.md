# WP-11b-realtek-wired-nic 源码合规证明

- **日期**：2026-12-24
- **基线**：`cdc6d3060` + 本包改动
- **适用对象**：QEMU 无法动态验证的家族 —— RTL8169/8110、RTL8168B~FP / RTL8111、RTL810x、
  RTL8125A/B/BP/D、RTL8126A（驱动文件 `ocos/drivers/net/drv_net_rtl8169.c`，四个 `"nic"` 驱动身份：
  `rtl8168` / `rtl8125` / `rtl8126` / `rtl810x`）。
- **诚实边界（先说清楚）**：本文证明的是"**源码合规**"——每个常量有来源、每条用户可见字符串走
  i18n、无硬编码物理地址、许可隔离、编译 0 警告、框架对接正确、自查发现的问题已修正。
  **源码合规不等于真机验证**：这四个家族在本包里**没有任何真机或模拟器上的实测**，
  全部标注**真机待验**。唯一做了动态测试的 Realtek 驱动是 `drv_net_rtl8139.c`（见结项报告）。

---

## 1. 依据等级

| 驱动路径 | 等级 | 说明 |
|---|---|---|
| RTL8169 / 8110 的寄存器、描述符、C+ 命令位 | **A 级**（RTL8169 DS Rev 1.21） | 《查证记录》§2 |
| RTL8168B 的 RMS / C+CR / RDSAR / MTPS 与描述符状态位 | **A 级**（RTL8111B/8168B Registers DS Rev 1.0） | 《查证记录》§3 |
| 芯片识别、初始化次序、访问器 | B 级（Linux v6.12 `r8169_main.c`） | 《查证记录》§2 |
| RTL8168C~FP / 8117 / 8411 的逐代配置 | **B 级** | 《查证记录》§4 |
| RTL8125A/B、8126A | **B 级**（主线 + 厂商驱动） | 《查证记录》§5 |
| RTL8125BP/D | **B 级（外推）** | 《查证记录》§5 |

**没有任何一条 B 级依据被标成 A 级。** 驱动源码里每一处引用都有行内标注（`[8169 DS x.y]`、
`[8111B DS x.y]`、`[r8169:行号]`、`[r8125 文件:行号]`、`[r8168 文件:行号]`、`[r8126 文件:行号]`），
全部条目见《查证记录》附录 A。

---

## 2. 规约逐条对照

### 2.1 全代际覆盖（规约 4.4）

| 要求 | 实现位置（`drv_net_rtl8169.c`） | 动态验证 |
|---|---|---|
| 型号识别 | `rtl_identify()`：读 `TxConfig` 取 XID，对照 52 项 XID 表（主线 47 项 + 厂商 5 项）；`0x509` 按 GMII 有无区分 8106E/8106EUS；厂商 XID `0x640/0x680/0x681/0x688/0x689` 另列 | 无（无模型） |
| 链路检测 | `rtl_phy_status()` / `rtl_link_ok()`（PHYStatus 位 1；8125 为 32 位读） | 无 |
| MAC 读取 | `rtl_get_mac()`：ERI 0xE0/0xE4（8168EVL 及之后）、`MAC0_BKP`（8125）、IDR（其余） | 无 |
| MAC 写入 | `rtl_set_mac_regs()`（MAC4 后 MAC0，提交读；8168EVL 另写 ERI 副本）；`rtl_ops_set_mac()` 读回校验 | 无 |
| RX / TX 环 | `rtl_rings_alloc()` / `rtl_rings_reset()` / `rtl_desc_addr_fill()`；8168H 的接收描述符交错存放 | 无 |
| 帧收发 | `rtl_ops_send()`（补齐 60 字节、敲门铃、有界等待）、`rtl_rx_one()` / `rtl_ops_recv()`（按校验和判定、FCS 去除、VLAN 标签计数、RSS 哈希记录） | 无 |
| 错误处理与复位 | `rtl_irq_handler()`（SYSE / PCSTO → `need_recover`）、`rtl_reinit()`、`rtl_hw_reset()`、`rtl_wait_txrx_empty()`、`rtl_rxdv_gate()` | 无 |
| 统计寄存器 | `rtl_update_stats()` / `rtl_counters_cmd()`（DTCCR 转储；8168C 起"接收中转储 + 复位"） | 无 |
| S3 恢复 | `rtl_resume_dev()` / `driver_nic_rtl{8168,8125,8126,810x}_resume()` | 无 |

**代际覆盖**：`g_rtl8168_ids`（10EC:8168/8161/8167/8162/8169/8129/2502/2600 及主线兼容卡
1186:4300/4302、1259:C107、16EC:0116、1737:1032、10FF:8168、0001:8168）、`g_rtl8125_ids`
（8125、3000）、`g_rtl8126_ids`（8126）、`g_rtl810x_ids`（8136、8137）。
主线明确禁用的 XID（0x608、0x300、0x540/0x501/0x4C1/0x288）保持禁用——**没有为了"覆盖"而放宽**。

### 2.2 MSI / MSI-X（规约 4.5）

| 要求 | 实现 | 动态验证 |
|---|---|---|
| 经 WP-09a 绑定 | `rtl_bind_irq()`：有 MSI-X 能力则取表项 0（`bus_pci_irq_alloc(dev, 0, …)`），否则 MSI（`table_index = -1`）；两者都失败则 `bus_pci_irq_alloc_intx()`；再失败如实报告 `polling`。驱动**不自己路由中断、不写向量号** | INTx 路径已由 RTL8139 动态验证；**MSI/MSI-X 无设备可测** |
| 早代只能 INTx | `rtl_irq_setup()`：≤8168B 走 INTx；≤8169SC 另清 Config2.MSIEN [r8169:5139-5147] | 无 |
| ISR 绑定 | `rtl_irq_handler()`：计数、W1C 应答、RX 未排空前屏蔽 RX 中断源 | 无 |
| 状态清除 | `rtl_irq_ack_all()` / `rtl_qisr_ack()` | 无 |
| 队列关联 | 8168H 与 8125 的队列 1~3 有独立 `ISR1..3` / `IMR1..3`，由 `rtl_qisr_read()` / `rtl_qimr_write()` 管理 | 无 |

**如实说明**：本包只使用**一个** MSI-X / MSI 向量覆盖全部队列。厂商驱动的多向量中断路径
需要 20~31 个向量，并与厂商耦合配置（新发送描述符格式、TCAM、MCU 补丁）绑定，**没有实现**。

### 2.3 多队列 + RSS（规约 4.6）

| 要求 | 实现 | 依据 |
|---|---|---|
| 哈希密钥 | `rtl_key_word()`（40 字节，Microsoft Toeplitz 默认密钥）；`rtl_mq_program()` 写入 RSS 密钥寄存器，`rtl_key_read()` 读回作诊断 | [r8125 r8125_rss.c:121-150]；[r8168 r8168_rss.c:111-129] |
| 重定向表 | `rtl_reta_build()`：128 项按队列数轮流分布，`rtl_mq_program()` 写入（8125：0x4700 起 32 个双字；8168H：0x90 起 8 个双字位图），`rtl_reta_read()` 读回作诊断 | [r8125 r8125_rss.c:299-343]；[r8168 r8168_rss.c:254-282] |
| 队列映射 | `rtl_mq_program()`：写 RSS 控制、密钥、重定向表、队列数；**读回控制寄存器与队列数寄存器**做门限，不一致即回退单队列 | [r8125 r8125_rss.c:230]；[r8168 r8168_rss.c:176]；[r8125 r8125_n.c:17227-17241] |
| 适用芯片 | `rtl_chip_caps().mq_capable`：8168H、8125B、8125BP、8125D、8126A；默认开启，可经 `<家族>_test mq off` 关闭 | — |
| 8125 的寄存器可达性 | `rtl_mq_regs_reachable()`：0x4500~0x4801 只有在 BAR 足够长时才访问 | [r8125 r8125.h:1525-1573] |

**如实说明**：发送侧始终单队列（没有分类策略时第二个环只会让同一流的帧乱序）。
8125 的"4 接收队列 + 每队列 ISR/IMR + 单向量"组合**没有任何参考驱动在真机上验证过**。

### 2.4 全功能（规约 4.7）

| 功能 | 状态 | 说明 |
|---|---|---|
| 链路 / 速率协商 | 已实现（源码级） | `rtl_phy_start_nway()` + 速率解析（10/100/1000/2500/5000） |
| MAC 读写 | 已实现（源码级；`ifconfig hw` 命令面在 RTL8139 上动态验证） | `driver_nic_set_mac()` 拒绝组播位与全零地址 |
| VLAN | **部分**：接收端统计 VLAN 标签帧数、保持去标签位；**未实现** VLAN 过滤/剥离配置与发送插 tag | 本协议栈没有 VLAN 接口；帧原样交付 |
| 校验和卸载 | **部分**：使能接收校验和判定并计数（`csum_ok` / `csum_bad`）；协议栈仍软件校验每一帧；**未实现** 发送校验和卸载 | 本协议栈没有部分校验和接口 |
| TSO / LRO | **未实现** | 本协议栈没有 GSO / 聚合接收接口；文件内注释说明 |
| 流控 | 已配置（源码级）：速率/ 双工 / 流控位读取，暂停门限与 FIFO 配置 | |
| 统计寄存器 | 已实现（源码级）：DTCCR 转储 | |
| 错误处理 / 复位 | 已实现（源码级） | |

缺少项的理由都写在这里，没有用"支持"二字带过。

### 2.5 总线 / 框架对接（规约 4.8）

- PCI：只通过 WP-09a 的 `bus_pci_find` / `bus_pci_find_id` / `bus_pci_enable_device` /
  `bus_pci_read_config16` / `bus_pci_write_config{,8,16}`；MMIO 地址取自 `bus_pci_dev_t.bar[].virt`。
- 中断：只通过 `bus_pci_irq_alloc` / `bus_pci_irq_alloc_intx` / `bus_pci_irq_free`。
- 注册：`nic_dev_add()` + `nic_dev_set_ext()`；WP-08 身份 `OC_DRIVER_DECL("nic", …)` ×5
  （`rtl8168`、`rtl8125`、`rtl8126`、`rtl810x`、`rtl8139`）。
- L1SVC 编号只追加不重排：`L1SVC_NIC_RTL8126 23`、`L1SVC_NIC_RTL8126_TEST 24`。
- 没有另起一套总线、中断或注册机制（不过度解耦）。

---

## 3. 十二条硬性规则的机械检查

### 3.1 许可证隔离

| 检查 | 结果 |
|---|---|
| 两个驱动文件首行 | `/* SPDX-License-Identifier: Apache-2.0 */`，版权 `cubestudio-dev <cubestudio@qq.com>` |
| 文件内是否出现 "GNU General Public" / "GPL-2" | 0 处（只在文件头声明"未复制任何 GPL 代码"） |
| GPL 参考源码位置 | 仓库之外（`work/refs/`），未跟踪、未入仓 |
| 实现方式 | 全部代码为本包新写；参考源码只用于读行为（寄存器、位、次序） |
| QEMU RTL8139 模型源码（`hw/net/rtl8139.c`，MIT 许可，v10.0.0，sha256 `caddad9f…`） | 仓库外 `work/refs/qemu/`，未跟踪、未入仓；只用于理解仿真器的 ISR / CAPR / 接收环语义以定位测试失败，未复制任何代码 |
| TCP 栈三处修正（KI-WP11B-08~10） | 均为本系统自有逻辑的最小修正，不涉及任何外部源码 |

### 3.2 无硬编码物理地址

对两个驱动文件做数值字面量扫描（≥ 0x10000、≤ 32 位），命中项逐个归类如下，**没有一个是物理地址**：

| 字面量 | 含义 |
|---|---|
| `0x010000`、`0x10000000`、`0x20000000`、`0x40000000`、`0x80000000` | 描述符 / 状态位（FIRST_FRAG、LAST_FRAG、OWN、EOR、RSS 哈希有效位等） |
| `0x000fff00`、`0x00ffff00`、`0x00ffffff` | 寄存器位掩码（8125 PHYStatus 速率位、漏包计数低 24 位） |
| `0x07ff0060` | ERI 写入值（RSS / FIFO 配置） |
| `0x03000800` | RTL8139 TCR 值（IFG + DMA 突发长度） |
| `0xEDB88320` | 以太网 CRC-32 反射多项式 |

BAR 地址来自 `bus_pci_dev_t`，DMA 缓冲区全部来自 `mem_pmm_alloc_frame()` / `mem_pmm_alloc_contig()`。

### 3.3 i18n

`scripts/i18n_missing_keys.py`（扫描本包触碰的全部 L0 源文件）：

```
used=236 en=1104 zh=1104 missing_en=0 missing_zh=0 only_en=0 only_zh=0
```

两个驱动文件里 `screen_console_puts("…")` 带裸字符串字面量的调用：**0 处**（设备名与 `msix` / `msi` /
`intx` / `polling` 这类取值除外，它们不是标签）。

### 3.4 编译

四组件干净构建（`make all` 从空 `build/`、`OC_CACHE_OFF=1`；ocbl-bios / ocse-elf / ocire-kernel 强制重连）：
每个目标 `make exit 0`、`error:`/`warning:` 计数 0。证据：
`evidence/wp-11b-realtek-wired-nic/four-component-*.log.txt` 与
`four-component-zero-warning-build.txt`（完整日志，未截断）。

### 3.5 用户可用性

| 用户可见命令 | 行为 |
|---|---|
| `rtl8168` / `rtl8125` / `rtl8126` / `rtl810x` | 家族状态（设备不存在时如实打印"<家族>: not present"） |
| `rtl8168_test` / `rtl8125_test` / `rtl8126_test` / `rtl810x_test` | 设备不存在 → SKIPPED（不产出假输出） |
| `<上述 test> mq on\|off` | 切换多队列布局，下一个轮询周期生效 |
| `ifconfig hw aa:bb:cc:dd:ee:ff` | 写站点地址；驱动不支持 / 地址非法 → "not set" |
| `rtl8139` / `rtl8139_test` | RTL8139 家族状态与测试（**已动态测试**） |
| `tcpstats` | 连接表非空时也能正常打印（存量实现在一次传输后执行即内核崩溃，KI-WP11B-10） |

---

## 4. 源码自查发现并修正的问题（透明记录）

自查过程中逐条与依据对照，发现并当场修正了以下问题。它们说明一件事：**写的时候查过，也要回头再查一遍。**

| # | 问题 | 修正 | 怎么发现的 |
|---|---|---|---|
| 1 | 校验和判定位按"第二个双字"读取 | 状态字（opts1）位 18:14（A 级：8111B DS 文本行 3142-3152） | 与手册逐位对照 |
| 2 | `0x2FC` 的置位 / 清位写反 | `rtl_eri_mod(d, 0x2fc, 0x01, 0x06)` | 复核位语义 |
| 3 | 多队列门限依赖密钥 / 重定向表读回 | 改为只依赖参考驱动读过的两个寄存器（RSS 控制、队列数） | 核对厂商代码的读取行为 |
| 4 | 平台复位后重新生成站点地址 | 改为回放已登记的地址 | 自查恢复路径 |
| 5 | `CPlusCmd` 掩码保留调试位 | `R8169_CP_MASK = 0x2063`（`CPCMD_MASK`） | 对照 [r8169:459-460] |
| 6 | DMA 地址高 32 位未检查 | 环地址 ≥ 4 GiB 即初始化失败 | 自查 |
| 7 | 中断计数在屏蔽期间重复累加 | 只统计实际未屏蔽的中断源 | 自查 |
| 8 | 接收帧长超过调用方缓冲区时被截断交付 | 改为丢弃并计数 | 自查 |
| 9 | 接收排空无上限 | 255 轮上限 | 自查 |
| 10 | 8125 的队列 / RSS 寄存器不看 BAR 长度就访问 | `rtl_mq_regs_reachable()` 门限 | 自查（越界会写到相邻设备） |
| 11 | 状态行缓冲区偏小（队列行 438 字节 / 288） | 512 字节；8139 中断行 256 字节 | 按最坏情况实算 |
| 12 | `ifconfig hw` 用未清零的缓冲区做 `strcat` 目标 | `macstr[0] = 0`（第二次调用时内核栈溢出 → 三重故障） | **动态测试抓到** |
| 13 | RTL8139 站点地址按字节写入（注释称 Linux 也如此——记忆错误） | 改为手册要求的 32 位写；重读 `8139too.c:1397-1398 / 2247-2248` 后更正注释 | **重读源码抓到** |
| 14 | RTL8139 接收环大小位从未置位（存量缺陷） | `RBLEN = 11`（64K + 16） | **吞吐测试抓到** |
| 15 | PCI 总线层取错 Interrupt Line / Pin 字节（存量缺陷） | 修正 `0x3C` 双字的字节序 | **INTx 中断计数为 0 抓到** |
| 16 | `make all` 从不重生成 L0 i18n 表（存量缺陷） | 变量定义前移、目标改为绝对路径 | **状态行显示键名抓到** |
| 17 | syscall 桥丢弃 ifconfig 参数（存量行为） | `op == 1` 复制参数 | **`ifconfig hw` 无效抓到** |
| 18 | TCP 栈：中断轮询的 flush / ACK 滑动可插入线程的发送序列（存量缺陷） | 线程发送序列持有连接（`tx_busy`）；中断轮询跳过持有中的连接，并把发往它的帧留到下一轮按序处理 | **4 流并发门 + 主机负载抓到**（串口 `NUDGE-IN-TX` / `SLIDE-IN-TX` / `TXEND 0 8`；抓包里请求在同一序号发两次、`SND.NXT` 多 8、每 0.59 s 重发 8 字节陈旧数据） |
| 19 | TCP 栈：恰好装满接收缓冲的段被丢弃且不回 ACK；满缓冲仍通告 64 字节窗口（存量缺陷） | 比较改 `<=`；通告窗口留 64 字节余量 | **吞吐塌陷抓到**（抓包：通告 1356 / 对端发 1356 / 不回 ACK / 之后每 RTO 一段） |
| 20 | `tcpstats` 行缓冲 120 字节（存量缺陷） | 320 字节，注明 295 字节上界 | **修复 #19 后紧接 `tcpstats` 执行即 #GP 抓到** |
| 21 | `tools/build_release.sh` 的启动门禁只给 QEMU 传一个数据目录：在解包式工具链里 PC BIOS 在 `usr/share/seabios/`，QEMU 报 `could not load PC BIOS 'bios-256k.bin'` 退出，门禁报「NO serial output」 | 存在时追加第二个 `-L` | **`build_release --deep` 第 3 步失败抓到**（同一 ISO 用两个 `-L` 手跑即通过） |
| 22 | `tools/build_release.sh` 第 5 步生成文档数据时不带注册表抓取，把 `docs/data/commands.json`、`INTERFACES.md` 与官网统计块改成「9 条命令」（自 WP-10d 起每次发版都如此） | 与 `make api-docs` 一致，传 `--l1-registry` | **本轮发版构建后核对生成物时抓到**；重新生成后为 334 行 |
| 23 | `tools/publish_site.py` 在没传 `--prune-stale` 时仍把陈旧路径放进删除列表，发布站点会删掉 gh-pages 的整个 `downloads/` | 告警分支清空待删列表 | **本轮发版时抓到**：官网下载 404 数分钟，按旧 blob 恢复后线上 4/4 一致 |

---

## 5. 真机待验清单（本证明覆盖不到的）

1. MSI / MSI-X 绑定与向量投递（所有 C+ 家族）。
2. 4 接收队列 + RSS（8168H、8125B/BP/D、8126A），含读回门限在真机上的表现。
3. 8125 的每队列 `ISR1..3` / `IMR1..3` + 单向量组合。
4. RTL8125BP / D 的寄存器布局（由 8125B 外推）。
5. RTL8126A 的 5000M 速率位。
6. 各代 PHY：未移植调谐表与 MCU 固件，链路质量、EEE、ASPM 行为未验证。
7. RTL810x 百兆的 XID `0x509` 二义性处理。
8. RTL8169 / 8110 最早期型号（VER_02..06）的 INTx-only 路径。
9. 8139 在真实硬件上的 IDR 32 位写与 `RBLEN = 64K`（QEMU 模型已验证，硅片未验证）。
10. 真实链路丢包时的恢复节奏：乱序缓存只收 4 段、每段 ≤ 1024 字节，满尺寸段靠对端 RTO 逐段恢复（QEMU 用户态网络不丢帧，KI-WP11B-13）。
11. RTL8139 的 INTx 中断计数、`rx_missed`、`MPC` 在硅片上的读回值与链路事件（`LINKCHG`）行为。

---

## 附录 A：函数索引（机器抽取，行号对应本包交付的源文件）


<!-- APPENDIX:BEGIN functions -->

| 文件 | 函数 | 行 |
|---|---|---|
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_dev_of` | 463 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_out8` | 470 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_out16` | 471 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_out32` | 472 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_in8` | 473 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_in16` | 474 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_in32` | 475 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rd8` | 477 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rd16` | 481 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rd32` | 485 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_wr8` | 489 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_wr16` | 493 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_wr32` | 497 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_mod8` | 501 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_mod16` | 504 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_mod32` | 507 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_spin` | 514 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_mdelay` | 517 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_wait_reg` | 523 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_dma_alloc` | 541 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_eri_write` | 563 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_eri_read` | 569 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_eri_mod` | 575 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_ocp_read` | 581 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_ocp_write` | 585 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_ocp_mod` | 588 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_phy_ocp_read` | 594 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_phy_ocp_write` | 599 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_csi_read` | 605 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_csi_write` | 610 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_phy_read` | 632 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_phy_write` | 641 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_phy_start_nway` | 655 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_get_mac` | 665 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_mac_valid` | 677 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_set_mac_regs` | 688 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_eth_crc` | 707 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_bitrev32` | 718 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_set_rx_mode` | 729 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_phy_status` | 756 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_link_ok` | 760 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_link_speed` | 765 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_counters_cmd` | 793 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_update_stats` | 802 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_chip_caps` | 820 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_identify` | 848 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_unlock` | 869 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_lock` | 870 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_pci_commit` | 871 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_clkreq_disable` | 877 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_aspm_latency` | 889 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_l2l3_disable` | 897 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_aspm_clkreq_off` | 906 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_reset_packet_filter` | 915 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_fifo_size` | 919 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_pause_thresholds` | 923 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_exit_l1_enable` | 928 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_wait_txrx_empty` | 935 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rxdv_gate` | 951 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_stop_cmac` | 964 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_ll_share_fifo_ready` | 970 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_mcu_init` | 977 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_8169` | 1003 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_8168cp` | 1018 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_8168f` | 1023 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_8168g` | 1038 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_8168h` | 1051 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_8168ep` | 1077 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_8168ep_x` | 1091 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_8117` | 1099 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_8168` | 1128 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_8125_common` | 1281 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_cfg_8125` | 1326 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rxcfg_base` | 1343 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rx_layout` | 1359 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_apply_rxcfg` | 1373 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rx_bufs_ensure` | 1391 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_log2` | 1393 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rss_ctrl_value` | 1413 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rss_ctrl_read` | 1419 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rss_ctrl_write` | 1422 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_key_word` | 1426 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_key_read` | 1430 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_qnum_write` | 1436 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_qnum_read` | 1446 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_reta_build` | 1454 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_reta_read` | 1472 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_reta_count` | 1475 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_mq_program` | 1489 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_mq_off` | 1517 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_mq_regs_reachable` | 1527 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_mq_apply` | 1533 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rx_desc` | 1571 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rx_buf` | 1576 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rx_give` | 1584 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rx_bufs_ensure` | 1592 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rings_reset` | 1600 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rings_alloc` | 1611 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_write_addr` | 1635 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_desc_addr_fill` | 1639 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_irq_mask_value` | 1655 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_events` | 1661 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_qisr_read` | 1671 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_qisr_ack` | 1676 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_qimr_write` | 1686 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_irq_disable` | 1696 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_irq_apply` | 1703 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_irq_ack_all` | 1713 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_irq_handler` | 1724 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_irq_rx_reenable` | 1762 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_bind_irq` | 1771 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_irq_setup` | 1792 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_hw_reset` | 1824 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_hw_start` | 1831 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_reinit` | 1860 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_mac_init` | 1875 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_d3_pll_down` | 1896 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_map_regs` | 1905 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_bring_up` | 1938 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_ops_send` | 1986 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_rx_one` | 2035 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_ops_recv` | 2077 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_ops_link` | 2100 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_ops_get_mac` | 2105 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_ops_set_mac` | 2113 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_get_queue_info` | 2131 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_get_irq_info` | 2148 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_print_state` | 2178 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_resume_dev` | 2276 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_id_match` | 2316 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl_init_family` | 2323 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl8168_init` | 2402 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl8125_init` | 2406 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl8126_init` | 2410 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl810x_init` | 2414 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl8168_print_state` | 2419 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl8125_print_state` | 2420 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl8126_print_state` | 2421 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl810x_print_state` | 2422 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `driver_nic_rtl8168_resume` | 2424 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `driver_nic_rtl8125_resume` | 2425 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `driver_nic_rtl8126_resume` | 2426 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `driver_nic_rtl810x_resume` | 2427 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `rtl8169_set_multiqueue` | 2433 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `nic_probe_rtl8168` | 2445 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `nic_probe_rtl8125` | 2449 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `nic_probe_rtl8126` | 2453 |
| `ocos/drivers/net/drv_net_rtl8169.c` | `nic_probe_rtl810x` | 2457 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `outb_p` | 42 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `outw_p` | 43 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `outl_p` | 44 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `inb_p` | 45 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `inw_p` | 46 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `inl_p` | 47 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_rcr` | 122 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_ops_send` | 192 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_ops_recv` | 193 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_ops_link` | 194 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_ops_mac` | 195 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_ops_set_mac` | 196 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_write_mac` | 197 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_mac_valid` | 198 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_get_queue_info` | 208 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_get_irq_info` | 209 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_eth_crc` | 219 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_set_multicast` | 235 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_pci_enable` | 250 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_update_stats` | 265 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_irq_handler` | 280 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_rx_irq_reenable` | 308 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_irq_setup` | 324 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_link_info` | 343 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_mac_valid` | 363 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_write_mac` | 378 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_setup` | 392 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_init` | 504 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_ops_send` | 574 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_rx_reset` | 639 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_rx_advance` | 664 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_ops_recv` | 672 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_ops_link` | 733 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_ops_mac` | 742 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_ops_set_mac` | 753 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_get_queue_info` | 763 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_get_irq_info` | 780 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_print_state` | 797 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `driver_nic_rtl8139_resume` | 901 |
| `ocos/drivers/net/drv_net_rtl8139.c` | `nic_probe_rtl8139` | 921 |

<!-- APPENDIX:END functions -->
