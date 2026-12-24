# WP-11b-realtek-wired-nic 结项报告

- **文档版本**：2026-12-24
- **工作包**：`WP-11b-realtek-wired-nic`
- **发布版本**：`3.0.0-WP-11b-realtek-wired-nic`（未新开版本号）
- **构建号**：`build 634` = `git rev-list --count HEAD`（613）+ `Makefile:115`
  `OC_KERNEL_BUILD_OFFSET := 21`，由提交数**真实推导**，非手写常量
- **状态**：**已发布并线上复核**（Release 4 个资产 4/4 校验一致、官网与 gh-pages 已上线并下载复核、
  CI 在交付提交上绿、Tag 指向交付提交）。按 §二十 停在此处等用户确认
- **纪律**：真实第一，拒绝造假；执行标准只有「做」与「不做」

本报告只写**实际跑过**的东西。凡是没跑、跑不通、或被环境限制的项，一律在文中标注状态并指向
`KNOWN_ISSUES.md` 的对应条目，不做任何美化。第十三节给出证据索引，每条结论都能在
`evidence/wp-11b-realtek-wired-nic/` 里找到原始输出。

---

## 一、工作目标与完成情况

| # | 规约要求 | 状态 | 证据 |
|---|---|---|---|
| ① | §4.1 前置：Token 核验、基线构建、规约只存本地 | **完成** | 第二节 |
| ② | §4.2 / §4.3 盘点全部 Realtek 有线网卡存量代码，A 级手册优先、否则 B 级并记录 | **完成** | 《存量驱动盘点报告》（311 行）、《驱动手册与 B 级依据查证记录》（482 行） |
| ③ | §4.4 全代际覆盖（8139 / 8111 / 8125 / 8126 / 8169），QEMU 可测的动态测，其余源码级 + 真机待验 | **完成**（RTL8139 在 QEMU 模型上动态验证；其余家族源码级审查，一律标注**真机待验**） | 第四、五节 |
| ④ | §4.5 MSI/MSI-X 经 WP-09a | **完成（源码级）**；INTx 路径动态验证，MSI/MSI-X 无设备可测 → 真机待验 | 第六节 |
| ⑤ | §4.6 多队列 + RSS | **完成（源码级）**；真机待验 | 第六节 |
| ⑥ | §4.7 全功能，缺项说明理由 | **完成**，VLAN / 校验和卸载 / TSO / LRO 为部分或未实现并写明理由 | 第七节 |
| ⑦ | §4.8 复用 WP-09a / WP-09b，注册进 WP-08，不过度解耦 | **完成** | 第八节 |
| ⑧ | §4.9 上层协议联测（ARP / DHCP / DNS / ICMP / UDP / TCP / HTTP / HTTPS / SSH） | **完成**：DHCP / ARP / DNS / ICMP / HTTP / TCP / UDP 通过，HTTPS **8/8**，SSH **5/5 ALL PASS**（密钥预置后）；在出厂空配置卷上 SSH 门禁因首次生成主机密钥超预算而失败，如实留档（KI-WP11B-14） | 第九节 |
| ⑨ | §4.10 吞吐：单流 ≥ 64 MiB、≥ 4 并发 × 16 MiB，100% 字节校验 | **完成**：64 MiB 与 4×16 MiB 均 `byte verification 100% PASS` | 第十节 |
| ⑩ | §4.11 无法测试的写入 `KNOWN_ISSUES.md` 为真机待验 | **完成** | KI-WP11B-06 / 07 / 11 / 13 / 14 |
| ⑪ | §六 验收：四组件 0 error 0 warning、L1 回归 33/33、严格矩阵双轨、dhtest、版本与构建号 | **四组件 0/0；L1 33/33；双轨绿；dhtest 本次跑完（5/5）；build 634 > 628** | 第十一节 |
| ⑫ | §七 发版闭环（提交、Tag、Release、官网、历史页、Docs 深页、ISO 哈希往返） | **完成**；Token 受限项如实记录 | 第十二节 |

**关于构建号的措辞**：版本号在 `Makefile:102`，构建号由 `git rev-list --count HEAD + 21`
真实推导（`Makefile:115-116`，613 + 21 = **634**），不是手写常量。

---

## 二、§4.1 前置强制项

### 2.1 Token 核验（只出现末 4 位）

三个既有 Token 逐个向 GitHub API 核验（`scripts/gh_token_check.py`，本地脚本，不入库；
只输出 `last4`，不打印、不记录任何 Token 明文）：

| Token（last4） | `/user` | 公开仓 `cubestudio-dev/OpenCubeOS` | 私密仓 | 结论 |
|---|---|---|---|---|
| `FyqA` | 401 `Bad credentials` | — | — | **不可用** |
| `nWFk` | 200 `login=cubestudio-dev` | 读 | **写** | 用于私密镜像 |
| `JGAL` | 200 `login=cubestudio-dev` | **写** | 404 | 用于公开仓推送、Release、Pages、wiki；**2026-12-25 11:36:31 UTC 到期** |

- **没有生成任何新 Token**。
- `nWFk` 对公开仓推送返回 403、`JGAL` 对私密仓返回 404：这是既有的分工（`SYNC-RULES.md`），
  不是本包的新限制；两者都如实记录，WP-11b 结束后一并报告。
- `JGAL` 的到期时间来自 GitHub 响应头 `github-authentication-token-expiration`。
  它在本包发版期间仍有效；到期后公开仓的发版动作需要用户更换 Token（用户决策项，见第十四节）。

### 2.2 基线确认

开工时公开仓 `main` 头 `cdc6d3060`，`git rev-list --count HEAD` = 612，工作树干净，
基线构建 build 633，四组件 0 error 0 warning，L1 回归 33/33，严格矩阵 BIOS + UEFI 双绿
（环境重建记录，2026-12-23）。

### 2.3 规约的存放

规约文件只保存在本地仓库外目录，**没有提交到公开仓、没有提交到私密仓、没有推送**：

| 项 | 值 |
|---|---|
| 路径 | `/home/z/my-project/download/wp/WP-11b-realtek-wired-nic.md`（仓库外；工作区 `work/wp/` 下另有一份未跟踪副本） |
| sha256 | `aee7d5dd25750a73e86b1192164ae5b3a2dbc975e07558adb47b7be357a1d736` |
| 行数 | 296 |

手册与 Token 同样从未进入任何仓库、Release、CI 产物、证据目录或日志：
手册只以**文件名 + 版本 + sha256 前 16 位 + 章节号 + 文本行号**的形式出现在《查证记录》里；
Token 只以末 4 位出现。核对方法见第十四节。

---

## 三、《存量驱动盘点报告》与四原则裁决

| 交付物 | 文件 | 行数 | 要点 |
|---|---|---|---|
| 存量驱动盘点报告 | `docs/reports/WP-11b-realtek-wired-nic-存量驱动盘点报告.md` | 311 | §1 实际读过的 16 类文件（行数用 `git show HEAD:<file> \| wc -l` 取自基线）；§2 代际全集；§3 / §4 两个存量驱动逐条对照 B 级依据列缺失与错误；§5 框架层；§6 四原则裁决；§7 交付增量（与存量严格分开） |
| 查证记录 | `docs/reports/WP-11b-realtek-wired-nic-驱动手册与B级依据查证记录.md` | 482 | 11 份 A 级手册清单（sha256）、8 项 B 级来源（文件 + 行号口径 + sha256）、跨代差异表、逐家族带行号引用、附录 A 机器抽取的逐条来源标注 |
| 源码合规证明 | `docs/reports/WP-11b-realtek-wired-nic-源码合规证明.md` | 405 | 规约逐条对照、十二条硬性规则的机械检查、20 条自查发现并修正的问题、真机待验清单 11 项 |

《驱动存量四原则》的裁决与落实（盘点报告 §6 / §7.2）：

| 对象 | 存量 | 裁决 | 实际做法 |
|---|---|---|---|
| `drv_net_rtl8139.c` | 439 行，有 QEMU 实测史，带 `BUG-0125/0329/0330` 修复 | **合规 → 复用，不重写** | 收发槽位语义、环分配与每条既有修复**全部保留**（439 → 924 行，只在外围补功能并修 2 处寄存器级缺陷） |
| `drv_net_rtl8169.c` | 457 行 | **不合规 / 半成品 → 原地补齐** | 同一文件内重写为 C+ 描述符环驱动（457 → 2460 行）；文件名、注册名、命令名不变；合规部分（描述符布局、环管理思路、`nic_dev_add` 注册方式）沿用 |
| `nic_dev_add()` 类型上界 | WP-11a 遗留 | **不合规 → 修正** | 改用真实末尾枚举 |
| `bus_pci_irq_alloc()` 的 INTx 路径 | 半成品 | **补齐** | 新增显式接口 `bus_pci_irq_alloc_intx()`，MSI/MSI-X 调用方行为不变 |
| TCP 栈三处存量缺陷（KI-WP11B-08 / 09 / 10） | 合规存量代码中的缺陷 | **不重写** | 各以一处可指认的最小改动修正，每处注明实测证据 |

**没有推倒重写任何合规存量代码。**

---

## 四、手册查证：A 级与 B 级严格分列

### 4.1 等级的含义

| 等级 | 含义 | 验证状态 |
|---|---|---|
| **A 级** | Realtek 官方 Datasheet / Registers Datasheet 的正文（章节号 + `pdftotext` 文本行号） | 手册可直接复核 |
| **B 级** | Linux 主线 v6.12 `drivers/net/ethernet/realtek/` 与 Realtek 厂商驱动的**行为**（文件 + 函数 + 行号） | **真机待验**：只能证明「参考驱动这样用」，不能证明硅片行为 |

### 4.2 本包的等级分布（《查证记录》§8）

| 家族 | 等级 | 动态验证 | 状态 |
|---|---|---|---|
| RTL8139 / 8139D / 8100 | **A 级**（RTL8139C(L) DS Rev 1.6） | **已做**（QEMU `rtl8139` 模型） | 已验证 |
| RTL8169 / 8110 | A 级（8169 DS Rev 1.21）+ B 级（识别 / 次序） | 无模型 → 源码级 | **真机待验** |
| RTL8168B / 8111B | A 级（8111B Registers DS Rev 1.0）+ B 级 | 同上 | **真机待验** |
| RTL8168C ~ 8168FP、RTL8111、RTL8411 | **B 级**（Linux v6.12） | 同上 | **真机待验** |
| RTL8125A / B | **B 级**（主线 + 厂商 r8125） | 同上 | **真机待验** |
| RTL8125BP / D | **B 级（外推，仅厂商）** | 同上 | **真机待验（外推）** |
| RTL8126A | **B 级**（主线 + 厂商 r8126） | 同上 | **真机待验** |
| RTL810x | B 级（型号对照为 A 级） | 同上 | **真机待验** |
| MSI / MSI-X（C+ 家族） | B 级 + WP-09a 总线层 | INTx 已验证；MSI/MSI-X 无设备可测 | **真机待验** |
| 4 RX 队列 + RSS | B 级 | 无设备可测 | **真机待验** |

**没有任何一条 B 级依据被标成 A 级。** Realtek 自 RTL8168C 之后、RTL8125、RTL8126 没有公开的
寄存器级手册，公开世界里唯一可引用的是参考驱动的行为——本包如实把它们写成 B 级 + 真机待验，
而不是「有手册」。

### 4.3 许可证隔离

「不复制 GPL 代码；Open Cube OS 为 Apache 2.0，严格许可证隔离」：

- Linux（GPL-2.0）与 Realtek 厂商驱动（GPL）**只作行为参考**（寄存器、位、次序），存放在
  仓库之外的未跟踪目录；**没有复制任何代码**。两个驱动文件首行 `/* SPDX-License-Identifier: Apache-2.0 */`，
  版权 `cubestudio-dev <cubestudio@qq.com>`。
- 定位测试失败时读了 QEMU `hw/net/rtl8139.c`（MIT 许可，v10.0.0），同样仓库外、未跟踪、未入仓、
  未复制任何代码（只为理解仿真器的 ISR / CAPR / 接收环语义）。
- 本包对 TCP 栈的三处修正都是本系统自有逻辑的最小改动，不涉及任何外部源码。

---

## 五、逐代际覆盖（§4.4）

| 代际 | 型号 / XID 识别 | 落地 | 动态验证 |
|---|---|---|---|
| RTL8139 / 8139A/B/C/D、8100 | `8139too.c` 的 PCI ID 与芯片修订表（B 级对照）+ 8139C(L) 手册（A 级寄存器） | `drv_net_rtl8139.c` | **PASS**（QEMU 模型）：链路、MAC 读写、RX / TX 环、帧收发、INTx、广播接收（DHCP 应答）、`rx_missed` 读回、吞吐与协议联测。**未验证**：多播哈希表（QEMU 上没有多播流量，只写入了 MAR 寄存器）、暂停帧行为、`LINKCHG` 中断 |
| RTL8169 / 8110S / SB / SC | `rtl_identify()`：`TxConfig` XID 对照 52 项表 | `drv_net_rtl8169.c` | 无（源码级，真机待验） |
| RTL8111B / 8168B | 同上 | 同上 | 无（源码级，真机待验） |
| RTL8168C ~ 8168FP / 8111、RTL8411 | 逐代初始化序列 | 同上 | 无（源码级，真机待验） |
| RTL8125 A / B / BP / D | 同上（BP / D 由 8125B 外推） | 同上 | 无（源码级，真机待验） |
| RTL8126A | `g_rtl8126_ids`（10EC:8126） | 同上 | 无（源码级，真机待验） |
| RTL810x（8100 / 8101 / 8102E …） | `g_rtl810x_ids`（8136 / 8137），`0x509` 按 GMII 有无区分 8106E / 8106EUS | 同上 | 无（源码级，真机待验） |

主线明确禁用的 XID（`0x608`、`0x300`、`0x540/0x501/0x4C1/0x288`）保持禁用——**没有为了「覆盖」而放宽**。

链路检测、MAC 读取、RX / TX 环、帧 I/O 在 C+ 家族中的实现位置与未验证状态逐项列在
《源码合规证明》§2.1。**8139C+ 的描述符环（Plus）模式本包未实现**：QEMU 模型不实现它，而且它与 `rtl8139` 驱动所用的非 Plus 模式
是两套编程模型；存量驱动按非 Plus 模式实现并原样保留（《查证记录》§7）。8139C+ 兼容卡在真机上的表现
**未验证**，列入真机待验。

---

## 六、MSI/MSI-X（§4.5）与多队列 + RSS（§4.6）

### 6.1 中断

| 要求 | 实现 | 动态验证 |
|---|---|---|
| 经 WP-09a 绑定 | `rtl_bind_irq()`：有 MSI-X 能力取表项 0（`bus_pci_irq_alloc(dev, 0, …)`），否则 MSI，再否则 `bus_pci_irq_alloc_intx()`，都失败如实报告 `polling`；驱动**不自己路由中断、不写向量号** | INTx 路径已由 RTL8139 动态验证（`irq=intx line=11 rx_irq=16396 …`）；MSI/MSI-X 无设备可测 |
| ISR 绑定 | `rtl_irq_handler()`：计数、W1C 应答、RX 未排空前屏蔽 RX 中断源 | 源码级 |
| 状态清除 | `rtl_irq_ack_all()` / `rtl_qisr_ack()` | 源码级 |
| 队列关联 | 8168H 与 8125 的队列 1~3 有独立 `ISR1..3` / `IMR1..3` | 源码级 |

**如实说明**：本包只用**一个** MSI-X / MSI 向量覆盖全部队列。厂商驱动的多向量中断路径需要 20~31 个向量，
并与厂商耦合配置（新发送描述符格式、TCAM、MCU 补丁）绑定，**没有实现**。

### 6.2 多队列 + RSS

| 要求 | 实现 | 依据（全部 B 级） |
|---|---|---|
| 哈希密钥 | `rtl_key_word()`：40 字节 Microsoft Toeplitz 默认密钥，写入 RSS 密钥寄存器，读回作诊断 | `[r8125 r8125_rss.c:121-150]`；`[r8168 r8168_rss.c:111-129]` |
| 重定向表 | `rtl_reta_build()`：128 项按队列数轮流分布，写入并读回作诊断 | `[r8125 r8125_rss.c:299-343]`；`[r8168 r8168_rss.c:254-282]` |
| 队列映射 | `rtl_mq_program()`：RSS 控制、密钥、重定向表、队列数；**读回控制寄存器与队列数寄存器做门限**，不一致即回退单队列 | `[r8168 r8168_rss.c:176]`；`[r8125 r8125_n.c:17227-17241]` |
| 适用芯片 | 8168H、8125B、8125BP、8125D、8126A；默认开启，`<家族>_test mq off` 可关 | — |
| 8125 寄存器可达性 | `rtl_mq_regs_reachable()`：0x4500~0x4801 只在 BAR 足够长时才访问 | `[r8125 r8125.h:1525-1573]` |

**如实说明**：发送侧始终单队列。8125 的「4 接收队列 + 每队列 ISR / IMR + 单向量」组合**没有任何参考驱动在真机上
验证过**。QEMU 只有 RTL8139 一个 Realtek 模型，而 8139 在硅片上就是单队列、无 MSI——所以本包的 MSI / MSI-X 与
RSS **全部是源码级验证 + 真机待验**，没有任何动态证明，报告不把它们写成「已验证」。

---

## 七、全功能（§4.7）

| 功能 | 状态 | 说明 |
|---|---|---|
| 链路 / 速率协商 | 已实现 | RTL8139 动态验证（`speed=100 duplex=full aneg=done`）；C+ 家族源码级 |
| MAC 读取 / 写入 | 已实现 | RTL8139：IDR 32 位写、读回校验（动态验证）；`ifconfig hw <mac>` 命令面动态验证；C+ 家族源码级 |
| 多播过滤 | 已实现 | RTL8139：哈希表与 `AM` 位的写入在初始化路径上；**QEMU 上没有多播流量，未验证**（真机待验） |
| VLAN | **部分**：接收端统计带标签帧、保持去标签位；**未实现**过滤 / 剥离配置与发送插 tag | 本协议栈没有 VLAN 接口；帧原样交付 |
| 校验和卸载 | **部分**：接收判定并计数（`csum_ok` / `csum_bad`）；**未实现**发送校验和卸载 | 本协议栈没有部分校验和接口，仍软件校验每一帧 |
| TSO / LRO | **未实现** | 本协议栈没有 GSO / 聚合接收接口 |
| 流控 | 已配置 | RTL8139 动态验证（`pause=tx/rx/peer`）；C+ 家族源码级 |
| 统计寄存器 | 已实现 | RTL8139：`rx_missed`（动态验证）；C+：DTCCR 转储（源码级） |
| 错误处理 / 复位 | 已实现 | RTL8139：中断错误计数 `err_irq`（动态验证）；C+：SYSE / PCSTO → `need_recover`（源码级） |

缺项的理由都写在这里，没有用「支持」二字带过。

---

## 八、总线 / 框架对接（§4.8）

- **PCI**：只通过 WP-09a 的 `bus_pci_find` / `bus_pci_find_id` / `bus_pci_enable_device` /
  `bus_pci_read_config16` / `bus_pci_write_config{,8,16}`；MMIO 地址取自 `bus_pci_dev_t.bar[].virt`。
- **中断**：只通过 `bus_pci_irq_alloc` / `bus_pci_irq_alloc_intx` / `bus_pci_irq_free`。
- **注册**：`nic_dev_add()` + `nic_dev_set_ext()`；WP-08 身份 `OC_DRIVER_DECL("nic", …)` ×5
  （`rtl8168`、`rtl8125`、`rtl8126`、`rtl810x`、`rtl8139`）。
- **L1SVC**：编号只追加不重排——`L1SVC_NIC_RTL8126 23`、`L1SVC_NIC_RTL8126_TEST 24`。
- 没有另起一套总线、中断或注册机制（不过度解耦）。

本包在总线层修掉的 2 个真实缺陷（都是存量）：`bus_pci_irq_alloc()` 没有 INTx-only 设备的入口
（RTL8139 中断计数恒为 0 抓到）；Interrupt Line / Pin 字节取法把 `0x3C` 双字的字节序取错。

---

## 九、上层协议联测（§4.9，逐项如实结论）

全部在 **QEMU `rtl8139` 模型**上跑（`OC_NETDEV=rtl8139`），不是在 e1000 上「顺带测一下」。

| 协议 | 命令 | 结果 | 证据 |
|---|---|---|---|
| DHCP（UDP 67/68） | `dhcp` | `DHCP success: IP=10.0.2.15`、`mask=255.255.255.0`、`gateway=10.0.2.2`、`DNS=10.0.2.3` | `proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt` |
| ARP | `arp` | 流量之前：`ARP cache: (cache empty)`；DHCP + DNS + ping 之后：`10.0.2.3 -> 52:55:0a:00:02:03`、`10.0.2.2 -> 52:55:0a:00:02:02`；`rtl8139_test` 的「TX ARP request / RX ARP reply」PASS | 同上、`proto-arp-after-traffic-rtl8139.log.txt` |
| DNS（UDP 53） | `dns example.com` | `A: 172.66.147.243` | 同上 |
| ICMP | `ping 10.0.2.2` | `reply received` ×4 | 同上 |
| TCP | 下列 HTTP / HTTPS / SSH 与第十节的 64 MiB、4×16 MiB 传输 | 见各行 |
| HTTP | `wget http://10.0.2.2:8899/` | `Connected.`；根文件系统只读，`wget: cannot create file, printing to console:` 后打印正文的前约 600 字节（含标记 `wp11b-http-full-body- rtl8139`） | 同上 |
| HTTPS | `tools/run_fix4_https_e2e.py`（WP-11a 修过判定的可证伪版本） | **8/8 PASS** | `https-e2e-rtl8139.log.txt` |
| SSH（客户端方向） | `ssh 10.0.2.2 2222 oc oc` | PASS（`ssh-auth`、`ssh-exec`） | `ssh-g11a-e2e-rtl8139*.log.txt` |
| SSH（服务端方向） | hostfwd `tcp::2223-:22` → `sshd 22 oc oc` | **PASS**（`sshd-listen`、`sshd-exec`（客户端看到 `Open Cube OS`）、`sshd-capture-log`），主机密钥预置之后 | 同上 |

**`tcpstats` 不再崩**（KI-WP11B-10 的修正）：传输之后执行输出 `TCP reliability stats:`，内核保持运行。


HTTPS 8 项（原始输出）：

```
  PASS  0 self-signed chain REFUSED by default (#21)
  PASS  1 TLS handshake (kernel connected)
  PASS  2 TLS1.2 negotiated (ECDHE-RSA-AES128-GCM-SHA256)
  PASS  3 encrypted GET received
  PASS  4 canonical body served (body=24)
  PASS  5 kernel saved the body
  PASS  6 kernel close_notify observed (raw recorder)
  PASS  7 truncation detected promptly
=== 8/8 HTTPS E2E checks passed ===
```

### 9.1 SSH：出厂空配置卷上的一次真实失败（KI-WP11B-14）

最终批次里的第一次 SSH 门禁结果是 **`sshd-listen` FAIL、`sshd-exec` FAIL**，原始日志保留为
`ssh-g11a-e2e-rtl8139-fresh-volume.log.txt`，**没有覆盖掉**。现场：

```
ush> sshd 22 oc oc
[sshd] starting on port 22 (one session, then exit; Ctrl+C cancels wait)
[sshd] host key generation running in background (sshd-hkgen); Ctrl+C stops WAITING only
[sshd] generating per-installation host key (RSA-2048, one-time)...
```

之后直到门禁的监听预算（`sc(…, 420)` + `wait_for(…, 180)`，共 600 s）用完，客机没有打印
`[sshd] listening on port 22`；主机侧三次连接都是
`Error reading SSH protocol banner [Errno 104] Connection reset by peer`（没有监听者时 QEMU 回 RST）。

**原因**：HTTPS 门禁每轮都用 `reset_etc_img()` 把 `/etc` 配置卷恢复成出厂状态，SSH 主机密钥随之被删；
`sshd` 在没有密钥时要在客机里跑 RSA-2048 的 Miller-Rabin 素数生成（`net_sshd_hkgen_thread`，
源码注释写明「RSA-2048 generation takes >300 s under the TCG interpreter」）。在这台只有 TCG 的主机上
它超过了门禁 600 s 的监听预算。这是**测试环境预算问题**，不是 RTL8139 驱动或 TCP 栈的缺陷：
同一份最终 ISO 在预置密钥后的结果见 9.2。

实测一次（`scripts/wp11b_fresh_keygen_timing.sh`，本地脚本，不入库）：把出厂 `etc.img` 的副本接给同一份最终 ISO，
`sshd 22 oc oc` 之后 **29 min 27 s 内没有出现 `listening on port 22`**，测量到此为止（我停掉了 VM，以便把 CPU 让给发版构建），
所以真实耗时只知道「更长」；证据在 `fresh-keygen-timing/`。门禁 600 s 的监听预算与这个量级差得很远。

### 9.2 SSH：密钥预置后的结果

仓库自带的 `tools/host_keygen_etc.py` 就是为此而设（在主机上生成密钥并注入配置卷，文件头注释：
「so the QEMU guest does not have to run the minutes-long Miller-Rabin keygen under TCG」）；
WP-11a 的 5/5 通过同样建立在已存在的主机密钥上（其日志第一行即 `[sshd] host key: per-installation`）。

用仓库自带工具 `python3 tools/host_keygen_etc.py` 生成并注入密钥后，同一份最终 ISO、同一台主机的门禁结果：

```
ush> sshd 22 oc oc
[sshd] host key: per-installation (1 authorized key)
[sshd] listening on port 22 (serves one session then returns; Ctrl+C cancels the wait)

[g11a] PASS ssh-auth
[g11a] PASS ssh-exec
[g11a] PASS sshd-listen
[g11a] PASS sshd-exec (client saw: 'Open Cube OS')
[g11a] PASS sshd-capture-log
[g11a] ALL PASS
```

证据：`ssh-g11a-e2e-rtl8139.log.txt`。

---

## 十、吞吐压测（§4.10）与本包修掉的三处 TCP 栈存量缺陷

### 10.1 单流 64 MiB（RTL8139，最终构建）

```
nic_thru: peer=10.0.2.2 port=8901 streams=1 mib_per_stream=64
nic_thru: stream 0 seed=4660 rx=67108864 want=67108864 corrupt=0 PASS
nic_thru: TOTAL rx=67108864 bytes corrupt=0
nic_thru: rate_mib_per_s=16.000 (measured over the whole transfer)
nic_thru: byte verification 100% PASS
```

对端侧：`[05:00:24] accept` → `[05:00:28] serve … seed=4660 mib=64 sent=67108864 complete`
（对端墙钟约 4 s，与客机 `rtc_sec=4` 一致；`16.000` 是整秒粒度下的 64 MiB / 4 s，不是精确值）。

### 10.2 4 并发 × 16 MiB（RTL8139，最终构建）

```
nic_thru: peer=10.0.2.2 port=8901 streams=4 mib_per_stream=16
nic_thru: stream 0 seed=4660 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: stream 1 seed=4661 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: stream 2 seed=4662 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: stream 3 seed=4663 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: TOTAL rx=67108864 bytes corrupt=0
nic_thru: byte verification 100% PASS
```

对端侧四个连接 `sent=16777216 complete` ×4。传输后的驱动状态：
`tx=63015 rx=46623`、`err_irq=0 ovw_irq=0`、`rx_missed=0`、`queues rx=1 tx=1`（8139 硅片即单队列）。

**关于速率**：QEMU 用户态网络不按 100 Mbit 链路限速，`rate_mib_per_s` 是 TCG 下真实达到的速率，
不代表真机性能；验收口径是**字节数与 100% 校验**，不是速率。

### 10.3 这两个形状是怎么「先失败、后通过」的

本包最早在 RTL8139 上跑 4 并发时**间歇性失败**（卡死或 `connect FAILED`；主机有 CPU 负载时
5 次启动里 3 次中招，无负载时同一循环通过）。串口与抓包把失败归到了**三处 TCP 栈存量缺陷**上，
全部修在 `ocos/services/net/src/svc_net_core.c`，每处是一处可指认的最小改动：

| 编号 | 现象 | 根因 | 修正 |
|---|---|---|---|
| KI-WP11B-08 | 同一 8 字节请求每个 RTO 重发一遍，流降到每 RTO 一段；或 `net_connect` 超时而对端其实回了 SYN-ACK | 10 ms 定时轮询的 flush / ACK 滑动可以插进线程发送序列的「已发出、未记账」窗口；SYN 与 `our_seq += 1` 之间同理 | 线程发送序列持有连接（`tx_busy`），中断轮询不碰被持有的连接，发往它的帧留到下一轮按序处理 |
| KI-WP11B-09 | 恰好装满接收缓冲的段被丢弃且不回 ACK（抓包：通告窗口 1356、对端发 1356），此后满尺寸段乱序，每个 RTO 才前进一段，吞吐塌陷 | `rx_len + payload_len < sizeof(rx_buf)` 是严格小于；满缓冲仍通告 64 字节窗口 | 改为 `<=`；通告窗口留 64 字节余量 |
| KI-WP11B-10 | 传输后执行 `tcpstats` → 内核 #GP | 行缓冲 `char buf[120]`，行最长 295 字节 | 320 字节，注明上界 |

修正后在主机 CPU 负载下 5 次启动 × 3 轮 = **15/15 `byte verification 100% PASS`**、0 次发送记账不一致
（KI-WP11B-08 的验证记录）。这三处**不是 RTL8139 驱动的缺陷**：驱动在失败现场没有丢帧、没有错误中断，
`DBG-TXINCONS` 等串口证据与抓包都指向栈的记账时序。

**与 WP-11a 的吞吐数字的关系（不确定）**：WP-11a 的记录是 64 MiB 单流 547 s（0.117 MiB/s）、4×16 MiB 144 s；
本包修正后同样的形状是 4 s 量级。我没有在修正前的树上重跑 WP-11a 的 igb 形状去确认那两个慢数字是否出自同样的缺陷，
所以这里只并列陈述，不下因果结论。

---

## 十一、验收结果

| # | 验收项 | 结果 | 证据 |
|---|---|---|---|
| 1 | 四组件 `make all` 0 error 0 warning | **PASS** | 11.1 |
| 2 | 手册 / B 级依据查证记录 | **完成**（A 级 / B 级分列） | 查证记录 482 行 |
| 3 | 存量驱动盘点报告 | **完成** | 盘点报告 311 行 |
| 4 | 逐代际覆盖 | **完成**（RTL8139 动态；其余源码级 + 真机待验） | 第五节 |
| 5 | MSI / MSI-X | **源码级完成**，无设备可测 → 真机待验 | 第六节 |
| 6 | 多队列 + RSS | 同上 | 6.2 |
| 7 | 全功能 | **完成**，缺项写明理由 | 第七节 |
| 8 | 上层协议联测 | HTTPS 8/8；SSH 见 9.1 / 9.2 | 第九节 |
| 9 | 吞吐压测 | **PASS**（64 MiB 与 4×16 MiB 均 100% 校验） | 第十节 |
| 10 | 总线 / 框架对接 | **完成** | 第八节 |
| 11 | L1 回归 33/33 | **33/33 OK**（默认网卡与 `OC_NETDEV=rtl8139` 各一遍） | 11.2 |
| 12 | 严格启动矩阵双轨 | **BOTH TRACKS GREEN** | 11.3 |
| 13 | dhtest | **本次跑完：5/5 correctness tests passed** | 11.4 |
| 14 | 60 次 fork 压力启动 | **59/60**，第 36 次 ring-0 #GP → 内核停机（KI-WP11B-11，存量 MM 缺陷，未修） | 11.5 |
| 15 | 发版闭环 | **完成**（见 12.1~12.7） | 第十二节 |

### 11.1 构建：四组件 0 error 0 warning

| 目标 | make 退出码 | `error:` / `warning:` | 产物 |
|---|---|---|---|
| `all`（内核 + ISO + src + ota） | 0 | **0 / 0** | — |
| `ocbl-bios`（OCBL） | 0 | **0 / 0** | — |
| `ocse-elf`（OCSE，先删产物强制重链接） | 0 | **0 / 0** | — |
| `ocire-kernel`（OCIRE） | 0 | **0 / 0** | — |

原始输出：`evidence/wp-11b-realtek-wired-nic/four-component-zero-warning-build.txt`（完整日志未截断，逐目标）。
采集时刻 2026-12-24T04:45:34+08:00，基线提交 `cdc6d3060` + 未提交的本包改动（即交付源码）。
**采集之后没有再改任何手写源文件**（只有文档、证据与构建自动重生成的 3 个头文件变化）；
发版时的 `tools/build_release.sh --deep` 在提交后的干净树上又做了一次带 0 警告门禁的构建（第十二节）。

### 11.2 L1 回归 33/33

```
$ OC_NETDEV=rtl8139 python3 -u tools/l1_regression_ush.py build/opencube.iso …

summary: 33/33 OK, 0 failure(s)
```

默认网卡（e1000）一遍、`rtl8139` 一遍，都是 **33/33 OK**：
`l1-regression-33of33.log.txt`、`l1-regression-33of33-rtl8139.log.txt`。

> `priv_test` 故意在 ring 3 执行 `out 0x70`，内核打印 `KILLING user process … exception 13`，是该测试的预期行为，不是缺陷。

### 11.3 严格启动矩阵双轨

```
test-strict: strict-bios-bios-seabios GREEN (OCRMECL -> OCBL -> kernel -> ush)
test-strict: strict-uefi-ovmf GREEN (OCRMECL -> OCBL -> kernel -> ush)
test-strict: BOTH TRACKS GREEN under -cpu qemu64,enforce -machine vmport=off -boot strict=on
```

证据：`strict-dual-track.log.txt`。

### 11.4 dhtest：这次跑完了

KI-WP10D-04 记录的是「TCG 下 2048-bit 模幂在预算内完不成」。在重建后的环境里，最终批次用
`OC_CMD_TIMEOUT=900` 跑 `dhtest`，**整条命令跑完并返回**：

```
  g^x mod p (1024-bit) … Time: 67070 ms
  TLS KEX (2 modexp) time: 149400 ms (premaster non-zero)
  2048-bit modexp time: 223996 / 0 ms
DH modexp scale sweep (truth vectors, python3 pow()):  len=8…256: PASS ×6
  5/5 correctness tests passed
```

从发出命令到返回约 5.2 min（05:39:32 → 05:44:48），在 900 s 预算内。这是**一次跑完**的如实记录，
不是「dhtest 现在总是通过」：它的耗时随 TCG 主机负载变化，900 s 仍是环境给的预算。证据：`dhtest-rtl8139.log.txt`。

### 11.5 60 次 fork 压力启动：59/60

```
boot 36 (final): tests PASS 0/8, panic lines 3, 975 s -> FAIL
    *** EXCEPTION 13: #GP General Protection ***
    *** KERNEL PANIC: ring-0 exception 13 (#GP General Protection) ***
TOTAL (final): boots 60, failing boots 1
```

第 36 次启动在第一条命令（`rtl8139_test`，即一次 fork）处触发**内核态 #GP → KERNEL PANIC → HALT**。
寄存器与符号（`nm build/opencube.elf`）：

```
rip = memcpy+0x10          rdi = 0x00A2A000 (目标帧)   rsi = rbp = 0x0003411B7FC08000 (源)
stack: copy_user_address_space+0x18e -> sys_fork+0x126 -> core_syscall_dispatch+0x70 -> arch_isr_common+0x27
task  : tid=3 name=ush user-pid=1
```

`copy_user_address_space()` 把页表项里的物理地址当指针用（恒等映射），这次读到的「页表项」是垃圾值，
掩码后的源地址 `0x0003411B7FC08000` **非规范**（bits 63:48 为 `0x0003` 而 bit 47 为 0），于是在 ring 0 触发 #GP 而不是 #PF——
没有修复点，内核按策略停机。这与 KI-WP11A-20 / KI-WP11B-11 是同一类故障路径。本包先后观测到四次，
源地址分别是 `0x0000909090909000`（两次，#GP，同样非规范）、`0xFFFFF000`（#PF，规范但未映射）和这次的
`0x0003411B7FC08000`（#GP）：**四次都是 ring 0 故障 → `KERNEL PANIC` → `policy: HALT`，整机停机**，
异常号只取决于垃圾值是否规范。前三发生在主机有 CPU 负载时（4 并发循环，约占启动数的 3%），这次发生时主机上
没有别的负载（HTTPS / SSH / dhtest 都已结束）。其中一次的完整串口在 `tcp-fault-boot-under-load.log.txt`。

**未修**：路径上没有本包的任何代码（`copy_user_address_space` / `sys_fork` / PMM），本包没有改动内核 MM。
这是用户需要知道并决策的一项（第十四节）。证据：`fork-stress-60boots.txt`、
`fork-stress-final-boot36.log.txt`（完整串口，含寄存器与调用栈）。

---

## 十二、发版闭环

下面是实际执行的结果；执行前写下的计划保留在 12.8，供对照。

### 12.1 交付提交与构建号

| 项 | 值 |
|---|---|
| 交付提交 | `8c257b83af6134f5410e04d51dca5cfe3ba742c7`，作者 `cubestudio-dev <cubestudio@qq.com>`；`git rev-list --count HEAD` = 613，加 `Makefile:115` 的偏移 21 = build **634**（真实推导） |
| Tag | `v3.0.0-WP-11b-realtek-wired-nic`（附注 Tag）→ 同一提交 |
| 推送 | 公开仓 `main`：`cdc6d3060..8c257b83a`。第一次 `git push origin main` 遇到 `Empty reply from server`（网络），同一时刻的 Tag 推送成功；重试后 `main` 推送成功 |
| 内核横幅 | `OCBL 3.0.0 boot loader (3.0.0-WP-11b-realtek-wired-nic build 634)`（`release-banner-build634.log.txt`） |

提交里没有规约、手册、Token 或未跟踪的参考源码（核对方法见 14.6）。本报告之后的提交只含发版数据、历史页、证据与文本修订，
都在 Tag 之后，不改变交付提交与构建号。

### 12.2 `tools/build_release.sh 3.0.0-WP-11b-realtek-wired-nic --deep`

```
== [1/5] clean build (make all) ==
== [2/5] reproducible-check ==
reproducible-check: PASS - ELF byte-identical across two clean builds
== [3/5] boot gates ==
    BIOS boot gate: PASS
    UEFI boot gate: PASS
== [4/5] deep gates ==
=== 31/31 checks passed, 0 failed ===
    WP-12 watchdog_logging E2E: 7/14 scenarios PASS (7 failed) - KNOWN STALE GATE
== [5/5] release data ==
 build_release: ALL GATES PASSED
   version : 3.0.0-WP-11b-realtek-wired-nic
   build   : 634
```

WP-12 的 7/14 是既有的 KNOWN STALE GATE（KI-WP10D-05），与本包无关。

**第一次跑没有通过**：同一命令在 BIOS 启动门禁处停下（`QEMU produced NO serial output (rc=1)`）。手跑同一条 QEMU 命令得到
`could not load PC BIOS 'bios-256k.bin'`——脚本只传了一个 `-L` 数据目录，而这套解包式工具链的 PC BIOS 在
`usr/share/seabios/`。同一脚本的第 5 步还会把命令数据与官网统计改成「9 条命令」（生成时不带注册表抓取，自 WP-10d 起每次发版如此，
KI-WP10D-07）。两处都在 `tools/build_release.sh` 里修正后重跑通过；失败与修正记在同一份证据文件的末尾。

### 12.3 资产：本地 = Release = 线上

| 资产 | 体积（字节） | sha256 |
|---|---|---|
| `opencube-3.0.0-WP-11b-realtek-wired-nic.iso` | 10274816 | `6f5c5c31547b4d696305623cd4e5f2c25a7c3852b7de52dafcb7467cb221da8b` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-src.zip` | 17500555 | `62912a797e70be2f64a6bdb5ec0718b06960b4d39b9016a81a8906232f0ae576` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-update.tar.gz` | 1200767 | `f5f85aed4cf0c8ea965284f2327a963de556d8e4f84ade85aaca6d1754bcc8a0` |
| `ocse-3.0.0-WP-11b-realtek-wired-nic.iso` | 5236736 | `3fa4e7664c496edf70766800cd2c495a3ecf27e1e7c426658458c8838403f164` |

- **`src.zip` 是从 Tag 切出的**（`src-zip: cutting from tag v3.0.0-WP-11b-realtek-wired-nic`）。把官网数据并入提交、Tag 重指到修订后的提交之后
  再切一次，哈希仍是 `62912a79…`（`website/` 与 `evidence/` 不在源码包里，发布数据不使它漂移）。
- **Release**（id `495383904`，发布于 `2026-12-23T23:38:53Z`，即 UTC+8 的 2026-12-24 07:38）：4 个资产 `state=uploaded`，
  远端 `digest` 与本地 sha256、体积 **4/4 一致**。
- **线上**（`https://ocos.cubestudio.cn/downloads/…`）：4 个文件重新下载，体积与 sha256 与本地 **4/4 一致**——ISO 哈希往返成立。
  `assets/site-data.js`、`assets/history-data.js`、`update.json`、`update-v2.json` 的线上内容与仓库文件 sha256 一致；
  `/`、`/history.html`、`/download.html`、`/docs/index.html` 与 Docs 深页 `/docs/history/3-0-0-wp-11b-realtek-wired-nic`
  （页内 `build 634`）全部 200。

### 12.4 官网、历史页、wiki，以及一次要如实写出的失误

- `website/assets/site-data.js`：`version 3.0.0-WP-11b-realtek-wired-nic`、`build 634`、`date 2026-12-23`（与 GitHub Release 的 UTC
  发布日一致；本地日期是 12-24）、4 个资产的 sha256 与体积。
- **历史页**：`website/assets/history-data.js` 新增置顶条目（中英标题与正文各一）；Docs 深页 `docs/history/3-0-0-wp-11b-realtek-wired-nic.md`
  由 `gen_history_docs.py` 从 Release 正文生成，并接入历史索引页与文档站侧栏的 CURRENT。
- **wiki**：`tools/sync_wiki.sh` 推送 166 页（83 个映射页的中英各一）。
- **失误（KI-WP11B-16）**：`tools/publish_site.py` 在没有传 `--prune-stale` 的情况下仍然删掉了 60 个「不在本次构建输出里」的远端路径，
  其中包含整个 `downloads/`——我刚放上去的 4 个资产和以前版本留下的 9 个，官网下载链接因此 404 了几分钟。已从上一个 gh-pages
  提交按原 blob 恢复 13 个文件，并修掉脚本里的缺陷（告警分支没有清空待删列表）。恢复后线上 4/4 一致。
- gh-pages 提交：下载资产 `d78f6f12` → 站点发布 `8c7e6f99`（误删）→ 恢复 `5603d46a`。
- `update.json` 的中文说明与英文相同：这是 `update_website.sh` 在未传中文变更说明时的既有行为，本包没有改它。

### 12.5 CI

| 项 | 值 |
|---|---|
| workflow / job | `build` / `3.0.0 build (0-warning gate)` |
| 提交 | `8c257b83a` = `main` 的交付提交 = Tag 指向的提交 |
| run | `51465249380`：`completed` / **`success`**（2026-12-23T23:38:07Z → 23:40:36Z） |

之后的发版数据与证据提交在 Tag 之后推送，各自再触发一次 CI；这些结果记在证据文件与最终回复里，报告正文不写死后面的 run id。

### 12.6 Token 受限项（如实）

| 项 | 结果 |
|---|---|
| `FyqA` | 401，不可用 |
| `JGAL`（公开仓） | 推送、Tag、Release 创建与 4 次资产上传、gh-pages、wiki 全部成功；到期时间 2026-12-25 11:36:31 UTC |
| `nWFk`（私密仓） | 私密镜像同步见 12.7 |
| 生成新 Token | 没有 |
| Token 出现形式 | 只有末 4 位。推送经 askpass 读文件；REST 经本地脚本放进 Authorization 头；`publish_site.py` 按其自身设计从 `/tmp/.gh-token-pub` 读取，该临时文件用完即删 |

### 12.7 私密镜像

私密仓是**快照镜像**：它的 `main` 把公开树放在 `oc-os/` 子目录下（旁边是它自己的 `SYNC-RULES.md`、`TASK_LIST.md`、`audit/`、`internal/`），
每次同步是一个 `mirror: public main <短哈希>` 提交，其 `oc-os/` 子树**就是**公开提交的树对象。本次同步用 git 底层命令
（`mktree` + `commit-tree`）构造该提交，推送前在本地校验 `oc-os/` 的树哈希等于公开树，再用 `nWFk` 经 askpass 推送；Token 不出现在命令行里。

| 项 | 值 |
|---|---|
| 上一次快照 | `bc790dde6`（公开 `cdc6d306`） |
| 本次快照 | `58ff4ef24650039166ce48a4a1c8014a1df78800`：公开 `f5beb9490`（交付提交之后的第二个提交，含发版数据、历史页与发版证据） |
| 校验 | `oc-os/` 树 = 公开树 `ff0fccc2af000385f425d84202c83a7995d3abba`（推送前本地比对通过） |
| 范围 | `cdc6d306..f5beb94`，3 个公开提交；两次快照之间 166 个路径不同 |
| 推送 | `main`：`bc790dde6..58ff4ef24`（`nWFk`） |
| Tag | 没有向私密仓推发版 Tag。`git ls-remote` 核对：私密仓现有 78 个 ref，没有任何 `v3.0.0-*` Tag（最近的是 `private-archive-wp10d-part3`），与 WP-11a 发版时一致；公开提交对象不在私密仓的历史里，推 Tag 会把整条公开历史当作游离对象带进去 |

本报告的这次提交（含 12.7 与两份核对文件）推送后会再做一次同样的快照，使镜像与最终的 `main` 一致；那一次的记录只出现在最终回复里，
因为一份文件无法包含「写完它自己之后」的提交哈希。证据：`release-private-mirror.txt`。

### 12.8 执行前写下的计划（保留供对照）

| 步骤 | 做法 | 约束 |
|---|---|---|
| 提交 | 作者 `cubestudio-dev <cubestudio@qq.com>`；不含规约、手册、Token、未跟踪的参考源码 | `git rev-list --count HEAD` 613 → build 634 |
| 发版构建 | `tools/build_release.sh 3.0.0-WP-11b-realtek-wired-nic --deep` | 需要提交后的干净树；构建号取自提交数 |
| Tag | `v3.0.0-WP-11b-realtek-wired-nic` 指向交付提交 | 资产不变则不重打 |
| Release | 先建 Release 再传 4 个资产；远端 `digest` 与本地 sha256 逐个比对 | |
| 官网 / 历史页 | 历史页与 Docs 深页；gh-pages 经 `publish_site.py` | 线上核对 `build`、版本、4 个资产的 sha256 |
| wiki / 私密镜像 | 公开仓动作用 `JGAL`，私密仓用 `nWFk` | Token 只以 last4 出现在证据里 |
---

## 十三、证据索引

`evidence/wp-11b-realtek-wired-nic/`（`.log` 被 `.gitignore:24` 挡在版本库外，所以凡 `.log` 都配同内容的 `.log.txt`）：

| 文件 | 内容 |
|---|---|
| `four-component-{all,ocbl-bios,ocse-elf,ocire-kernel}.log.txt`、`four-component-zero-warning-build.txt` | 四组件构建完整输出与 0/0 计数 |
| `l1-regression-33of33.log.txt`、`l1-regression-33of33-rtl8139.log.txt` | L1 回归 33/33（e1000 / rtl8139） |
| `strict-dual-track.log.txt` | 严格矩阵 BIOS + UEFI 双轨 GREEN |
| `thru-single-64mib-rtl8139.log.txt`、`…-peer.log.txt` | 单流 64 MiB（客机 + 对端） |
| `thru-4x16mib-rtl8139.log.txt`、`…-peer.log.txt` | 4 并发 × 16 MiB（客机 + 对端） |
| `https-e2e-rtl8139.log.txt` | HTTPS 8/8 |
| `https-e2e-rtl8139-https_{kernel,kernel_refused,kernel_observe,kernel_eof,server,observe,eof_server}.log.txt` | HTTPS 各次启动的双边日志 |
| `ssh-g11a-e2e-rtl8139-fresh-volume.log.txt` | SSH 在出厂空配置卷上的**失败现场**（KI-WP11B-14） |
| `ssh-g11a-e2e-rtl8139.log.txt` | SSH 密钥预置后的结果 |
| `dhtest-rtl8139.log.txt` | dhtest 跑完（5/5） |
| `fork-stress-60boots.txt`、`fork-stress-final-boot36.log.txt` | 60 次 fork 压力（59/60）与失败启动的完整串口 |
| `proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt`、`proto-arp-after-traffic-rtl8139.log.txt` | ARP / DHCP / DNS / ICMP / HTTP + Realtek 命令（`rtl8139`、`rtl8139_test`、`nic_rw_test`、`ifconfig hw`、`rtl8126*`） |
| `tcp-stock-stack-wire-evidence.txt` | 存量 TCP 栈的抓包摘录：同一请求发两次、恰好装满窗口的段不被 ACK、每 RTO 一段的停滞节奏 |
| `tcp-stock-stack-4x4mib-under-load-summary.txt`、`tcp-fixed-stack-4x16mib-under-load-summary.txt` | 修正前后 4 并发循环的逐启动结论（存量 5 次启动 3 次失败；修正后 15/15） |
| `tcp-stock-stack-{stall,connect-timeout}-boot.log.txt`、`tcp-race-hit-serial-trace-boot.log.txt`、`tcp-tcpstats-overflow-boot.log.txt`、`tcp-fault-boot-under-load.log.txt` | 上述结论所依据的完整串口日志 |
| `help_a_runtime.txt`（仓库级路径 `evidence/help_a_runtime.txt`） | `help -a` 全量抓取：314 行，行数 = 表头计数 |
| `fresh-keygen-timing/` | 出厂空配置卷首次生成 SSH 主机密钥的计时 |
| （发版证据：提交、构建、Release、线上复核的记录在发版后补充到这里） | 第十二节 |

---

## 十四、如实声明

### 14.1 熔断规则：本包没有使用

没有出现「第三方 / 环境缺陷试满三次」后停手的情形。出厂空卷的 SSH 失败与 fork 停机都不是靠熔断放过去的：
前者查明了预算原因并用仓库自带工具补测，后者如实记档并交回用户决策。

### 14.2 真机待验（不声称已验证）

1. MSI / MSI-X 绑定与向量投递（所有 C+ 家族）。
2. 4 接收队列 + RSS（8168H、8125B / BP / D、8126A），含读回门限在真机上的表现。
3. 8125 的每队列 `ISR1..3` / `IMR1..3` + 单向量组合。
4. RTL8125BP / D 的寄存器布局（由 8125B 外推）。
5. RTL8126A 的 5000M 速率位。
6. 各代 PHY：未移植调谐表与 MCU 固件，链路质量、EEE、ASPM 行为未验证。
7. RTL810x 百兆的 XID `0x509` 二义性处理；RTL8169 / 8110 最早期型号（VER_02..06）的 INTx-only 路径。
8. 8139 在真实硬件上的 IDR 32 位写与 `RBLEN = 64K`（QEMU 模型已验证，硅片未验证）。
9. 真实链路丢包时的恢复节奏：乱序缓存只收 4 段、每段 ≤ 1024 字节（KI-WP11B-13）。

### 14.3 未修复、需要用户决策的项

1. **fork 路径的内核故障（KI-WP11A-20 → KI-WP11B-11）**：存量 MM 缺陷，本包两次观测（负载下约 3% 的启动；
   以及最终 60 次压力里 1 次整机停机）。修法需要 MM 负责人复核 `copy_user_address_space()` 经恒等映射读页表的做法；
   本包没有动内核 MM。**是否单独立项修复，由用户决定。**
2. **出厂空配置卷上的 SSH 门禁预算（KI-WP11B-14）**：测试环境问题；真机上密钥生成是亚秒级。是否把门禁的监听预算
   改成随「是否正在生成密钥」自适应，由用户决定（本包没有改门禁脚本的这段逻辑）。
3. **KI-WP11B-12（tick 1024 Hz vs `OC_TIMER_HZ` 100）**：属内核定时器接口，未在本包修。
4. **KI-WP11B-15（`ifconfig` / `netstat` 的收发包计数在所有注册驱动上恒为 0）**：存量框架缺陷，计数只在旧的 virtio / e1000 路径里累加；
   修法是在两个调用点各加一行计数。是否在本包之外单独修，由用户决定。
5. **`JGAL` Token 2026-12-25 11:36:31 UTC 到期**：之后的公开仓发版动作需要用户提供新 Token；本包没有生成新 Token。
6. **公开仓与私密仓的 Token 分工不可互换**（`nWFk` 推公开仓 403、`JGAL` 看不到私密仓）：按既有规则执行并记录。

### 14.4 子代理参与

子代理只做辅助：收集 / 校验 B 级参考源码（下载与校验）、检索公开手册线索。寄存器解读、全部驱动与服务代码、
全部自查与修正、全部动态测试与证据整理、Token 与手册核验、提交与发版由主 AI 完成。子代理从未接触 Token 明文，
手册与 Token 没有经子代理上传到任何位置。

### 14.5 本轮我自己引入或自找的问题（透明记录）

- **端口冲突是我自己造成的**：早先我开的探针 VM 占着 hostfwd 2223，导致当时批次的 `ssh` / `dh` / `stress`
  步骤因 `Could not set up host forwarding rule` 失败——不是产品缺陷。最终批次在没有任何其它 QEMU 的情况下重跑。
- **抓包文件被我自己的备用 runner 截断过一次**：它曾把包写到与主 runner 相同的 `/tmp/guest_net.pcap`。
  已改成独立路径；受影响的那次迭代的包只救回尾部 8 帧，结论以串口证据为准。
- **README 的程序数我一度写错**：先按旧文字推成「323 个注册表程序 + 9 个隐藏 TUI 启动器 + 11 个内建 = 334 条命令」。
  对照生成物后更正：注册表 `OC_USERPROGS_COUNT = 314`，默认 `CONFIG_TUI=n` 下 9 个 `tui*` 文件夹**根本不构建**，
  `help` 的内建行是 **12** 条；命令数 326 = 314 + 12。README 与两份功能字典页都按实测值改回。
- **调试补丁脚本的一次原地改写被弄坏**（编译失败），重写后恢复；交付树里没有任何调试插桩。
- 一次宽泛的 `pkill` 误杀了一轮复现里的 VM，循环继续，该轮不计入。

### 14.6 规约、手册与 Token 从未进入任何仓库、Release、CI 或日志：核对方法

| 对象 | 核对方法 | 结果 |
|---|---|---|
| 规约文件 | `git ls-files` 与提交对象里按文件名匹配 `WP-11b-realtek-wired-nic.md`；工作区里的副本在仓库之外或未跟踪 | 不在任何提交里；路径与 sha256 只写在报告里（2.3） |
| 手册（PDF）与 B 级参考源码 | 对全部提交对象按路径匹配 `*.pdf`、`work/refs/`、`r8169_main.c`、`r8125`、`r8168.h` 等；只在本地 `work/refs/` 与仓库外目录 | 不在任何提交里；报告里只有文件名、版本、sha256 前 16 位与章节 / 行号 |
| Token 明文 | `scripts/scan_objects_for_tokens.py`（本地脚本）逐个检查公开仓全部提交的变更文件里是否出现三个 Token 的明文；证据文件再 `grep` 一遍 | 结果记在 `evidence/wp-11b-realtek-wired-nic/release-token-scan.txt`（只含计数与末 4 位） |
| Token 的使用方式 | 推送经 askpass 读文件；REST 经本地脚本放进 Authorization 头；没有写进任何远端 URL、提交信息或输出 | 日志里只出现末 4 位 |

---

## 十五、结论

本包把 Realtek 有线网卡这一条线从「两个存量驱动、多数代际没有实现」做到了「全代际有驱动、每一处常量可追溯」，
并且在 QEMU 唯一的 Realtek 模型上把它跑通了协议联测与两个吞吐形状。三份报告把 **A 级 / B 级**、
**已动态验证 / 源码级**、**已验证 / 真机待验** 分得很清楚，没有任何一处把 B 级写成 A 级，或把源码级写成已验证。

有价值的产出不只是驱动：4 并发吞吐形状的间歇性失败把 **三处 TCP 栈存量缺陷**翻了出来并修掉，
它们与网卡型号无关，影响每一个走注册驱动路径的网卡。

**没有达成、没有掩饰的：**

- **MSI / MSI-X 与 4 队列 + RSS 没有任何动态证明**：没有设备可测，全部标为真机待验。
- **fork 路径的内核停机（KI-WP11B-11）没有修**：60 次启动里 1 次整机停机，是 WP-11a 就记录过的 MM 存量缺陷；
  本包没有动内核 MM，修不修、由谁修，交用户决策。
- **SSH 门禁在出厂空配置卷上过不了监听预算**（KI-WP11B-14）：主机密钥预置后 5/5 ALL PASS，失败现场原样保留。
- **`ifconfig` / `netstat` 的收发包计数恒为 0**（KI-WP11B-15）：存量框架缺陷，未修。
- **dhtest 只有一次跑完的记录**，KI-WP10D-04 保持 OPEN。

**报告完成。** 按 §二十，到此**停止，等待用户确认**。
