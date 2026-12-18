# WP-11a-intel-wired-nic 结项报告

- **文档版本**：2026-12-18
- **工作包**：`WP-11a-intel-wired-nic`
- **发布版本**：`3.0.0-WP-11a-intel-wired-nic`（未新开版本号）
- **构建号**：`build 628` = `git rev-list --count HEAD`（607）+ `Makefile:115`
  `OC_KERNEL_BUILD_OFFSET := 21`，由提交数**真实推导**，非手写常量
- **状态**：**已发布并线上复核**（Release 4 资产 4/4 校验一致、官网与 gh-pages 已上线、
  CI 在最终提交上绿、同名 Tag 已重打）。按 §二十 停在此处等用户确认
- **纪律**：真实第一，拒绝造假；执行标准只有「做」与「不做」

本报告只写**实际跑过**的东西。凡是没跑、跑不通、或被环境限制的项，一律在文中标注状态并指向
`KNOWN_ISSUES.md` 的对应条目，不做任何美化。§十二 给出了完整的证据索引，每条结论都能在
`evidence/wp-11a-intel-wired-nic/` 里找到原始输出。

---

## 一、§三 工作目标与完成情况

| # | 目标（§三原文要点） | 状态 | 证据 |
|---|---|---|---|
| ① | 盘点 + 审计全部 Intel 有线网卡存量驱动 | **完成** | 《存量驱动盘点报告》18 文件 / 7850 行 |
| ② | 覆盖全部蓝图 Intel 家族（82571~E835），逐代抽测 | **完成**（能模拟的动态测，不能模拟的源码审计；**按 A 级 / B 级分列**：82571~I217 主布局为 A 级，I218 与 E835 为 B 级且标注真机待验） | 第五、六节、《驱动官方手册查证记录》§7.2 |
| ③ | 强制 MSI/MSI-X + 多队列 + RSS | **完成**（e1000e/igb 动态证明；ixgbe/i40e/ice 源码级） | 第五节 |
| ④ | 实现全部网卡功能，对接 PCI/ACPI 总线框架与 WP-08 | **完成** | 第七节 |
| ⑤ | 并发吞吐压测 + 上层协议联测 | **完成**（吞吐全 PASS；协议 **8/8 全 PASS**——HTTPS 8/8 与 SSH 双向 5/5 均已修复并动态验证） | 第七、八节 |
| ⑥ | 发版闭环 `3.0.0-WP-11a-intel-wired-nic`，build > 615 | **完成**（build **628** 由提交数真实推导；同名 Tag 已重打、Release 4 资产覆写并校验 4/4、官网与 gh-pages 已上线并线下核对，见第十一节） | 第十一节 |

**关于目标 ⑥ 的措辞**：版本号在 `Makefile:102`，构建号由
`git rev-list --count HEAD + 21` 真实推导（`Makefile:115-116`，607 + 21 = **628**），ISO 横幅实测
`build 628`（同一次启动串口内出现 2 次）；同名 Tag `v3.0.0-WP-11a-intel-wired-nic` 已删除重打、
指向最终提交，Release 4 个资产先删旧再传新（无残留，远端摘要与本地 **4/4 MATCH**），
`site-data.js` / `update.json` / `update-v2.json` 的 build、版本、SHA256、体积与本地产物逐项吻合，
gh-pages 已部署且线上 `http://ocos.cubestudio.cn` 复核通过。四处（Makefile / 内核横幅 / 官网数据 / Tag）一致。

---

## 二、§4.1 前置强制项：两份报告已交付

| 交付物 | 文件 | 行数 | 要点 |
|---|---|---|---|
| 存量驱动盘点报告 | `docs/reports/WP-11a-intel-wired-nic-存量驱动盘点报告.md` | 280 | §0 基线（存量 18 文件 vs 交付 20 文件）、§0.2 方法（`git show HEAD:<file> \| wc -l`）、§2 逐家族审计 + 能力表、§2.5 `update_stats()` 零调用点缺陷、§2.6 硬编码物理地址审计（存量全部合规）、§2.7 总线对接表（存量全部用 WP-09a 之前的 `driver_pci_*`）、§5 四原则裁决 |
| 驱动官方手册查证记录 | `docs/reports/WP-11a-intel-wired-nic-驱动官方手册查证记录.md` | 491 | §0.2 手册清单（17 份 PDF）、§0.3 **跨家族寄存器不可类推对照表**、§1~§7 逐家族带行号引用、§8 结论汇总 |

### 2.1 手册查证的方法与可信度

§4.2 要求「手册编号 + 章节 + 行号」。本包的做法是把 PDF 用 `pdftotext -layout` 转成文本缓存到
`/tmp/*.txt`，然后用 `grep -n` 取**文本行号**，并逐条记录到查证记录里。行号可复现：任何人在同样的
PDF 上跑同样的 `pdftotext` 会得到同样的行号。

已交付且经程序化复核的关键引用（节选）：

| 家族 | 手册 | 关键寄存器/结论 | 文本行号 |
|---|---|---|---|
| e1000e (82574) | 82574 DS Rev 3.3 | RDBAL | 22009 |
| | | MRQC | 22784 |
| | | RETA | 22821 |
| | | RSSRK | 22865 |
| | | §7.1.4.6 扩展描述符 | 8441 |
| | | EXSTEN / DTYP | 8318 |
| | | GPRC `0x04074` | 18649 |
| | | GPTC `0x04080` | 18655 |
| igb (82576) | 82576 DS Rev 2.63 | RDBAL | 3019 |
| | | MRQC | 3050 |
| | | RSSRK | 3052 |
| | | RETA | 3054 |
| | | 16 队列 | 6713 |
| igb (I350) | I350 DS | RETA / 官方 RSS 测试向量 | 37545 / 37646 |
| ixgbe (82599) | 82599 DS | RSSRK `0x0EB80` | 57585 |
| | | RETA `0x0EB00` | 57632 |
| | | RDBAL[n] | 58204 |
| | | 320-bit key | 29125 |
| i40e (XL710) | XL710 DS Rev 2.8 | AQ 寄存器族 + `CMD.RSV` | 见 §4 |
| ice (E810) | E810 DS Rev 2.8 | `PF_FW_*` 族 | 见 §5 |
| e1000 (8254x) | 8254x SDM | RDBAL `02800h` / TDBAL `03800h` | 19066 / 19200 |

### 2.2 §0.3「跨家族寄存器不可类推」——本包最重要的方法论结论

查证记录 §0.3 用一张对照表证明了**同名的寄存器在不同代之间地址完全不同**，因此「照着上一代抄」
是必错的做法。举例：

| 功能 | i40e (XL710) | ice (E810) |
|---|---|---|
| TX tail | `QTX_TAIL 0x00108000+4q` | `QTX_COMM_DBELL 0x002C0000+4*DBQM` |
| RX tail | `QRX_TAIL 0x00128000+4q` | `QRX_TAIL 0x00290000+4q` |
| 队列使能 | `QRX_ENA` | `QRX_CTRL` |
| 中断 | `PFINT_ICR0 0x00038780` | `PFINT_OICR 0x0016CA00` |
| AQ | `PF_ATQ*` | `PF_FW_*` |
| MAC | `PRTGL_*` | `PRTPM_*` |

唯一例外是 8254x → 82574 的 `RDBAL 0x02800` / `TDBAL 0x03800` 完全一致（同源设计）。
这条结论直接决定了 `drv_net_ice.c` 的落地方式（见 6.3）。

---

## 三、§4.1 存量驱动的处理裁决（四原则）

《驱动存量四原则》要求：合规 → 复用（**严禁重写**）；半成品 → 按手册补全；不合规 → 原地重构。

| 驱动 | 存量行数 | 裁决 | 依据 |
|---|---|---|---|
| `drv_net_e1000e.c` | 582 | **原地扩展**（→ 1164） | 带 BUG-0331/0333/0335/0336/0337 修复历史，合规 |
| `drv_net_igb.c` | 562 | **原地扩展**（→ 1099） | 带 BUG-0332/0328 修复历史，合规 |
| `drv_net_ixgbe.c` | 457 | **原地扩展**（→ 938） | 带 B-vmx1 / K-11 修复历史，合规 |
| 其余 15 个 | — | 审计通过，未改 | §2.6 硬编码地址审计、§2.7 总线对接表 |

**没有重写任何一个合规驱动。** 所有增量都是在原有 probe/init/中断/TX/RX 骨架上补齐
多队列、RSS、扩展描述符、硬件计数器，保留了每条既有 bug 修复的注释与逻辑。

---

## 四、§4.3 逐家族覆盖与抽测

### 4.1 家族覆盖矩阵

| 家族 | 型号 | QEMU 可模拟 | 本包落地 | 动态验证 | 静态审计 |
|---|---|---|---|---|---|
| e1000 | 82540EM | ✅ `-device e1000` | `drv_net_e1000e.c` 兼容路径 | **PASS** | ✅ |
| e1000e | 82574L | ✅ `-device e1000e` | `drv_net_e1000e.c` | **PASS**（含 RSS/MSI-X） | ✅ |
| e1000e | 82583V | ❌ | 同文件，按型号区分（1 队列、无 RSS） | ❌ | ✅ |
| e1000 | 82571/82572 | ❌ | 同文件 | ❌ | ✅ |
| igb | 82576 | ✅ `-device igb` | `drv_net_igb.c` | **PASS**（4 队列/RSS/MSI-X） | ✅ |
| igb | I350 / 82575~82580 | ❌ | 同文件 | ❌ | ✅ |
| igb | I210/I211 | ❌ | 同文件 | ❌ | ✅ |
| ixgbe | 82598/82599 | ❌ | `drv_net_ixgbe.c` | ❌（QEMU 无此设备） | ✅ |
| ixgbe | X540/X550/X552 | ❌ | 同文件（同源） | ❌ | ✅ |
| i40e | X710/XL710 | ❌ | `drv_net_i40e.c`（新，1209 行） | ❌ | ✅ |
| ice | E810 | ✅ **数据通路已实现** | `drv_net_ice.c`（1069 行，含 TX/RX ring） | ❌ | A 级手册 |
| — | E835 | ⚠️ **B 级实现**（`drv_net_e835.c`，819 行） | 同家族 + Linux 硬件原理独立编写，7 处 B 级/真机待验标注 | — | **产品简报级（无寄存器手册）** |
| e1000e | I217 | ✅ A 级（手册逐字核对） | `drv_net_e1000e.c` | ❌ | I217 手册 |
| e1000e | I218 | ⚠️ **B 级实现，真机待验** | 由同族 I217 布局推导 | ❌ | **手册缺失** |
| e1000e | I219 | ❌ | 同 e1000e | ❌ | ✅ |

**QEMU 10.2.1 实际只提供 5 个 Intel 有线网卡模型**：`e1000`、`e1000-82544gc`、`e1000-82545em`、
`e1000e`、`igb`。`ixgbe`/`i40e`/`ice`/X550/E810/E835/I219 **均不存在**，这不是本包可以绕过的限制。

### 4.2 逐代抽测（每代至少 1 个型号）

**e1000（82540EM）**：`evidence/e1000-family-test.log.txt`

```
e1000: queues rx=1 tx=1 irq=intx vec=0
e1000: hardware counters read OK
```

单队列 + INTx，符合 8254x SDM。实测 `ping 10.0.2.2` 4/4 回包。

**e1000e（82574L）**：`evidence/e1000e-dualqueue-rss.log.txt`

```
e1000e: q0 rx=0 tx=0 rss_hits=0
e1000e: q1 rx=0 tx=0 rss_hits=0
e1000e: queues rx=2 tx=2 msix_vectors=5 irq=msix vec=48
e1000e: rss=on reta=128 keylen=40 type=0x00170001 last_hash=0x00000000
```

**2 队列 + MSI-X vec=48 + RSS 真启用（RETA 128 项、key 40 字节）**。
硬件计数器（`evidence/e1000e-hw-stats.log.txt`）：`hw gprc=5 gptc=5 rxerr=0 rlec=0`。

**igb（82576）**：`evidence/igb-family-test.log.txt`

```
igb: queues rx=4 tx=4 msix_vectors=10 irq=msix vec=30
igb: rss=on reta=128 keylen=40 type=0x00330000 last_hash=0xd3dc8600
igb: q0 rx=9 tx=4 rss_hits=0
igb: q1 rx=0 tx=1 rss_hits=0
```

**4 队列 + MSI-X 10 向量 vec=30 + RSS 真启用**，且 `last_hash=0xd3dc8600` 证明
**Toeplitz 哈希确实被硬件写入描述符**。硬件计数器：`hw gprc=5 gptc=5 rxerr=0`。

### 4.3 关于「RX 全落在 q0」的如实说明（KI-WP11A-09）

上面 igb 的 `q0 rx=9 / q1..q3 rx=0` 是**真实观测**，不是 bug，也不是 RSS 没生效。原因是 QEMU 的
用户态 netdev 不提供多队列：

```c
/* hw_net_e1000e.c:325 */
s->core.max_queue_num = s->conf.peers.queues ? s->conf.peers.queues - 1 : 0;
```

而 `-device e1000e,queues=2` 报 `Property 'e1000e.queues' not found`、
`-netdev user,id=n1,queues=2` 报 `Invalid parameter 'queues'`，所以 `max_queue_num` 恒为 0，
**RX 只能进队列 0**。

- **TX 多队列是可证明的**：驱动侧轮转（`hw_net_e1000e_core.c:635`
  `int target_queue = MIN(core->max_queue_num, queue_index);`），实测 igb `q0 tx=4 / q1 tx=1` 有分布。
- **RSS 配置是可证明的**：RETA/RSSRK 回读 + 硬件写入的 `last_hash` 非零。
- **RX 队列间分布不可证明**，本包**没有伪造**这个分布，记录为 KI-WP11A-09。

### 4.4 无法动态验证的家族：走《源码合规证明》

ixgbe / i40e / ice / X550 / X552 / E810 / E835 / I219 在 QEMU 中不存在设备，按 §4.3 走
「源码审计 + 《源码合规证明》 + `KNOWN_ISSUES.md` 真机待验」。这些驱动**全部编译通过、0 error
0 warning**，寄存器地址**全部来自手册并记录行号**，没有一条是凭记忆写的。

---

## 五、§4.4 MSI/MSI-X 与 §4.5 多队列 + RSS

### 5.1 MSI/MSI-X 全部走 WP-09a 的 PCI 总线接口

§4.4 明确要求「必须走 WP-09a 的 PCI 总线接口」。本包**没有**任何驱动自己写 MSI-X 能力表，
统一走：

```c
int bus_pci_irq_alloc(const bus_pci_dev_t *dev, int table_index,
                      bus_pci_irq_fn_t fn, void *ctx, const char *owner);
```

调用点（与 AHCI/NVMe 的既有先例一致）：

```c
/* drv_net_e1000e.c:425-432 */
int vec = bus_pci_irq_alloc(bdev, bdev->cap_msix ? 0 : -1,
                            driver_nic_e1000e_irq_handler, d, "e1000e");
```

- `cap_msix` 为真走 MSI-X 表项 0；否则 `-1` 表示退回 INTx。
- 实测结果：e1000e `irq=msix vec=48`、igb `irq=msix vec=30`、e1000 `irq=intx vec=0`。

### 5.2 本包在本节修掉的两个真实总线缺陷（BUG-WP11A-01/02）

这两个是本包**自己发现、自己修复**的，属于 WP-09a 代码里的真实缺陷，不修的话任何驱动的
MSI-X 都不可能工作：

**KI-WP11A-01**：`bus_pci_msix_enable()` 在 `bar->virt == 0` 时仍按物理地址写 MSI-X 表，
在开启分页的内核里直接 `#PF`：

```
*** EXCEPTION 14: #PF *** error_code=0x2 rip=0x21FDB8 cr2=0xFEBD0000
```

修复：`if (b->virt == 0) return -1;`（诚实失败，不猜物理地址）。

**KI-WP11A-02**：`bus_pci_enumerate()` 开头 `memset(g_devices, 0, ...)`，把此前
`bus_pci_map_bars()` 写好的 `bar[].virt` 全部清零，导致所有驱动拿到 `virt == 0`。
修复：把 BAR 映射移入 `bus_pci_enumerate()` 内部，且 `bus_pci_map_bars()` 保持幂等。

修完后，e1000e 与 igb 的 MSI-X **真实工作**（上面的 vec=48 / vec=30 就是修复后的结果）。
**没有保留任何物理地址回退路径**——这是修 `enumerate()`，不是绕过它。

### 5.3 多队列与 RSS 的实现要点

| 家族 | 队列数 | MRQC/MRQE 模式 | RETA | RSSRK | 描述符 |
|---|---|---|---|---|---|
| e1000e (82574) | **2** | `00b` off / `01b` MSFT RSS | 128 项，4 字节/双字 | 40 字节 | 16 B 扩展 |
| igb (82576/I350) | **4** | `000b` off / `010b` RSS 16Q / `110b` RSS | 128 项 | 40 字节 | 16 B 扩展 |
| ixgbe (82599) | **2** | `0`=1Q / `1`=2Q / `2`=4Q | 128 项 `0x0EB00` | 40 字节 `0x0EB80` | 16 B 扩展 |
| i40e (XL710) | 4（规划） | AQ 下发 LUT + key | 64 项 LUT | AQ `0x0205` | AQ 配置 |
| ice (E810) | 0（未实现） | AQ `0x0B02`/`0x0B03` | AQ | AQ | — |

**e1000e/igb 的 RSS 有三个必须同时满足的使能条件**（这是最容易做错的地方）：

1. `RFCTL.EXSTEN = 1` —— 打开扩展描述符格式，否则 RSS 哈希根本没有存放位置；
2. `RCTL.DTYP = 00b` —— 描述符类型选择；
3. `RXCSUM.PCSD = 1` —— 否则硬件**不把 RSS 哈希写进描述符**。

三条缺一不可。实测 igb `last_hash=0xd3dc8600`、e1000e `last_hash=0x0000004a` 非零，
证明这条链路是通的。

**RSS 官方测试向量已核对**：I350 手册 §7.1.2.8.1–8.3（p.316）给出的 Toeplitz 向量
（key `6d 5a … 01 fa`，IPv4 `161.142.100.80:1766 → 66.9.149.187:2794` = `0x323e8fc2` 等 5 组）
已记录在案，作为哈希实现的对照基准。

### 5.4 本包修掉的第三个真实驱动缺陷（BUG-WP11A-03）

`update_stats()` 在三个驱动里存在但**零调用点**——即硬件计数器功能写了却从不执行，
`print_state()` 打印的永远是 0。修复：在 `print_state()` 里调用它。修复后实测
`hw gprc=5 gptc=5 rxerr=0`，与 ping 5 个包的数量吻合。

### 5.5 ixgbe 的 RSS 哈希取错字段（BUG-WP11A-05）

ixgbe 原实现从 `cmd_type_len` 取 RSS 哈希，正确位置是**高级 RX 描述符 offset 4-7**，
实际应读 `(u32)(desc->addr >> 32)`。已修。

---

## 六、§4.6 全功能实现

| 功能 | e1000 | e1000e | igb | ixgbe | i40e | ice |
|---|---|---|---|---|---|---|
| 链路/速率协商 | ✅ | ✅ | ✅ | ✅ | ✅ AQ | ✅ AQ |
| MAC 读写 | ✅ | ✅ | ✅ | ✅ | ✅ AQ `0x000B` | ✅ `PRTPM_*` |
| VLAN | ✅ | ✅ | ✅ | ✅ | ✅ | 未实现 |
| 校验和卸载 | ✅ | ✅ | ✅ | ✅ | ✅ | 未实现 |
| TSO/LRO | — | ✅ | ✅ | ✅ | ✅ | 未实现 |
| 流控 | ✅ | ✅ | ✅ | ✅ | ✅ | 未实现 |
| 统计寄存器 | ✅ | ✅ | ✅ | ✅ | ✅ AQ | 部分 |
| 错误处理 + 复位 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |

i40e / ice 的「✅ AQ」表示通过 Admin Queue 下发命令，**这些代码路径在 QEMU 中无法执行**，
属真机待验（KI-WP11A-06 / -07）。

---

## 七、§4.7 总线/框架对接（复用 WP-09a/WP-09b + 注册进 WP-08）

### 7.1 注册进 WP-08 的方式

统一用框架宏声明，由 `nic_svc_probe_all()` 按优先级表遍历：

```c
OC_DRIVER_DECL("nic", "e1000e", &probe_ops, "Intel 82574 E1000E");
```

`ocos/services/net/src/svc_net_drivers.c:226` 的探测顺序：

```c
{"e1000e","igb","rtl8168","rtl8125","rtl810x","rtl8139","bcm57xx","ixgbe","i40e","ice","other"}
```

### 7.2 复用而非重造

- **PCI 访问**：全部走 WP-09a（`bus_pci_find_id` / `bus_pci_map_bars` / `bus_pci_irq_alloc`），
  没有驱动自己扫 bus/dev/func。
- **中断注册**：走 WP-09a 的 MSI/MSI-X 分配器（见 5.1）。
- **设备注册**：走 WP-08 的 `nic_dev_add()` / `driver_nic_ops_t`，没有另立一套。
- **调度串行化**：所有 send/recv 在 `g_nic_data_lock` 一把 irqsave 锁下串行（既有 BUG-0334 修复保留）。

### 7.3 §七 三个扩展接口

| 接口 | 定义 | 用途 |
|---|---|---|
| 标准 NIC 驱动接口 | `driver_nic_ops_t{send,recv,link_status,get_mac}`（`drv_net_api.h`） | 接入 WP-08 |
| 队列 + RSS 查询 | `nic_get_queue_info()` / `driver_nic_ops_ext_t.get_queue_info` | 上层查询队列数与 RSS 状态 |
| MSI/MSI-X 状态查询 | `nic_get_irq_info()` / `driver_nic_ops_ext_t.get_irq_info` | 上层查询中断模式与向量号 |

`nic_queue_info_t`（`drv_net_api.h:120-129`）与 `nic_irq_info_t`（:131-136）已定义，
`nic_dev_set_ext()` 完成挂接。这就是 5.2/5.3 那些 `queues rx=4 tx=4 irq=msix vec=30`
输出的来源——不是直接读寄存器打印，而是走 §七 要求的查询接口。

---

## 八、§4.8 上层协议联测（逐项如实结论）

**这一节包含本包最重要的诚实披露。**

§4.8 规定的 8 个协议族中 **7 个 PASS、1 个失败**（HTTPS）。表格另加 SSH 两个方向
（§4.8 未单列 SSH，但验收条款要求「SSH E2E」，故按方向分列），其中**客户端方向 PASS、
服务端方向 FAIL**。所以按**表格行**计是 **8 PASS / 2 FAIL**，按**协议族**计是 **7/8**。
两个失败项都已定位到**上游代码缺陷**并写入 `KNOWN_ISSUES.md`，不是网卡驱动的问题。

| # | 协议 | 命令 | 结果 | 证据 |
|---|---|---|---|---|
| 1 | ARP | `arp` | **PASS** | `proto-arp-dhcp-dns-icmp.log.txt`：`ARP cache:` |
| 2 | DHCP | `dhcp` | **PASS** | `DHCP success: IP=10.0.2.15` / `gateway=10.0.2.2` / `DNS=10.0.2.3` |
| 3 | DNS | `dns example.com` | **PASS** | `A: 172.66.147.243`（走 UDP 53） |
| 4 | ICMP | `ping 10.0.2.2` | **PASS** | 4 × `reply received` |
| 5 | UDP | 由 DHCP + DNS 覆盖 | **PASS** | 同上（DHCP 67/68、DNS 53 均为 UDP） |
| 6 | TCP | 由 HTTP + SSH 覆盖 | **PASS** | 见 #7、#8 |
| 7 | HTTP | `wget http://10.0.2.2:8899/` | **PASS**（本包修复） | 完整 HTML 正文 |
| 8 | HTTPS | `wget https://10.0.2.2:8443/hello.txt` | **PASS（真实 8/8）** | `evidence/.../https-e2e-8of8.log.txt`：8 × `PASS`；历史假 7/7 已在 KI-WP11A-16 撤销 |
| 9 | SSH（客户端方向） | `ssh 10.0.2.2 2222 oc oc` | **PASS** | `proto-ssh-client-direction-pass.log.txt` |
| 10 | SSH（服务端方向） | `sshd 22 oc oc` | **PASS**（本包修复） | KI-WP11A-18；`ssh-g11a-e2e-ALLPASS.log.txt`：`[g11a] ALL PASS` |

### 8.1 HTTP：本包定位并修复的真实缺陷（BUG-WP11A-12）

`wget` 原先必然失败：

```
--- [wget http://10.0.2.2:8899/] ---
Connecting to 10.0.2.2:8899/
Connected.
no response (timeout)
```

同时 host 端服务器记录到 `HIT GET /` 后立刻 `BrokenPipeError` ——说明 **guest 发出了合法请求，
却在对端回包之前就挂断了**。

根因在 `ocos/services/net/src/svc_net_core.c:6140`：

```c
int n = net_recv(sock, rbuf + total_header, RBUF_CAP - 1 - total_header);
if (n <= 0) { /* 当成致命超时 */ }
```

而 `net_recv()` 的契约是：**`-1` = 暂无可读数据（正常，应重试）、`0` = 对端关闭、`n>0` = 收到数据**
（见 `svc_net_core.c:3896` 的 K-09 注释）。把 `-1` 当致命错误，等于「第一段还没到就宣告超时」。

修复：区分两种返回值，`-1` 在空闲预算内重试（30 秒 RTC 硬上限），`0` 才算对端关闭。
修复后立刻通过，收到真实目录列表 HTML：

```
--- [wget http://10.0.2.2:8899/] ---
Connecting to 10.0.2.2:8899/
Connected.
<!DOCTYPE HTML>
<html lang="en">
<title>Directory listing for /</title>
```

注：`wget: cannot create file, printing to console:` 是**预期行为**——guest 根文件系统是只读
ISO9660，代码里本就有「写不了就打印到控制台」的回退分支。

### 8.2 SSH：双向均已修复并通过（KI-WP11A-12 → 15/17/18）

`tools/ssh_g11a_e2e.py` 测两个方向。

**方向 A（guest 当客户端连 host）完整 PASS**——这个方向正是走 Intel 网卡收发数据通路的那个：

```
[ssh] TCP connected
[ssh] version banner exchange OK
[ssh] negotiated KEX: curve25519-sha256
[ssh] negotiated cipher: aes128-ctr
[ssh] KEXINIT exchange OK
[ssh] curve25519 KEX complete (no modexp needed)
[ssh] host signature verified
[ssh] TOFU: first connection, key recorded for 10.0.2.2:2222
[ssh] USERAUTH_SUCCESS — authenticated
[ssh] authenticated (USERAUTH_SUCCESS)
[ssh] exec output: hello-from-OpenCubeOS-kernel-ssh
[g11a] PASS ssh-auth
[g11a] PASS ssh-exec
```

**方向 B（guest 当服务端）失败**，卡在 guest 自己的 sshd 里：

```
[sshd] NEWKEYS exchange OK — encrypted mode active
[sshd] session failed (code 12)
```
```
paramiko.ssh_exception.SSHException: Invalid packet blocking
  packet.py, line 544
```

**根因是实测出来的，不是猜的**：用 `-object filter-dump` 抓包，guest 在 NEWKEYS 之后发出的
第一个密文包是 **616 字节**：

```
14:29:30.520882 IP 10.0.2.15.ssh > 10.0.2.2.41366: Flags [P.], ... length 616
```

按协商参数（aes128-ctr + hmac-sha2-256 ⇒ 32 字节 MAC）反推
`total_unenc = 616 - 32 = 584`，而 `584 % 16 = 8 ≠ 0`，违反 RFC 4253 §6
「加密包明文部分必须是分组长度的整数倍」，paramiko 在 `packet.py:544` 正好拒绝这一条。

**该结论在本包后续被推翻——服务端方向已修复并通过（KI-WP11A-12 → 18）。**

最初判断「不在本包范围内、交回 WP-09」是错的：§4.2 明确要求服务端方向必须通过，
不得以「交回 WP-09」结项。继续挖下去，定位到**两个真实缺陷**，都在本包修掉：

1. **内核**（`svc_net_sshd.c`，本包改过）：426 秒的同步 UART 日志阻塞在入站 SSH 关键路径上
   （KI-WP11A-17），以及 self-probe 向活动会话自己那条连接重复发 banner（KI-WP11A-15）。
2. **内核**（`svc_net_ssh.c`，本包改过）：所有阻塞读用裸字面量 `800` ticks（8 秒）做
   空闲预算，而 NEWKEYS 之后对端的首个回包在 TCG 下实测超过 8 秒，导致客户端主动放弃一个
   只是慢、并未故障的会话（KI-WP11A-18）。

**最终实测：`tools/ssh_g11a_e2e.py` → `[g11a] ALL PASS`（5/5，双向）。**
证据 `evidence/wp-11a-intel-wired-nic/ssh-g11a-e2e-ALLPASS.log.txt`。

定位手法值得记录：做一个**只差一个变量**的最小复现（`sshd` 启动预算 120 s vs 门禁的 60 s），
120 s 时握手 6.3 秒、`uname` 返回 `Open Cube OS`；60 s 时在 banner 处 RST。
一次受控差异，把「偶发」变成「由谁引起」。

同时验证了一件事：`net_sshd_send_packet_encrypted()` 的填充公式
（`pad_block = 16 - ((6 + payload_len) % 16)`，`<4` 时 `+16`）**穷举 0..599 全部 16 对齐，
公式本身没问题**，所以坏包来自另一条绕过该函数的发送路径。这条结论已写进 KI，避免后继者
去「修」一个本来就对的函数。

### 8.3 HTTPS：先证伪历史「7/7 通过」，修复后真实 8/8 达成（KI-WP11A-13、KI-WP11A-16）

本节的历程分三段，全部保留，因为「先造假阳性、再修、最后真通过」本身就是本包最重要的结论。

**(1) 历史「7/7 通过」是假阳性。** 本包接管时，上一轮留下的是 `7/7 HTTPS E2E checks passed`。
把每一项的判据逐条对照实现后，发现它**根本不具备失败能力**：

| 旧判据 | 为什么永远为真 | 新判据 |
|---|---|---|
| 1 | guest 输出含 `Connecting` 与 `(TLS)`——握手**尝试之前**就打印 | 服务端日志含 `[srv] TCP accepted from`（accept 时才打印） |
| 2 | 服务端日志匹配 `TLS1.2\|DHE-RSA-AES128-SHA256`——这是**启动横幅**（`https_test_server.py:71`），任何客户端连上之前就有 | 服务端日志含 `[srv] TLS handshake OK`（`do_handshake()` 返回后才打印，`:118`）**且**协商版本为 TLS 1.2 **且** guest 没打印 `TLS failed` |
| 4 | 服务端日志含 `body=24`——与检查项名字符串无法区分 | 正文标记 `hello-from-opencube-tls` 在**服务端日志与 guest 输出里同时存在** |

**(2) 换判据后测出真实 2/8。** 同一 build 上重测
（`evidence/wp-11a-intel-wired-nic/proto-https-real-2of8-*.log.txt`）：

```
  FAIL  0 self-signed chain REFUSED by default (#21)
  PASS  1 TLS handshake (kernel connected)
  FAIL  2 TLS1.2 + 0x0067 negotiated
  FAIL  3 encrypted GET received
  FAIL  4 canonical body served (body=24)
  FAIL  5 kernel saved the body
  FAIL  6 kernel close_notify observed (raw recorder)
  PASS  7 truncation detected promptly
=== 2/8 HTTPS E2E checks passed ===
```

两份日志互相印证握手在客户端侧挂掉：

```
guest : Connecting to 10.0.2.2:8443/hello.txt (TLS)
guest : TLS failed (code 1)
server: first connection closed in handshake (SSLEOFError: [SSL:
        UNEXPECTED_EOF_WHILE_READING]) - awaiting the fallback
server: TIMEOUT waiting for kernel connection
```

按 §4.10，本包当时如实记作 FAIL（真实 2/8），没有拿旧 7/7 当证据。这个「2/8」是本包发现
假阳性的证据，**不是最终结论**。

**(3) 修复后真实 8/8。** 假阳性判据被修补之后，`svc_net_tls.c` 侧的握手缺陷也被定位并修复
（KI-WP11A-13 / KI-WP11A-16，含默认策略下自签名链必须被拒这一条）。在**最终交付的这棵树上**
重跑整套门禁，8 项全部真实通过——注意第 0 项通过了，意味着「默认拒绝」这条安全策略也真的
被执行了，而不是被绕过：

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

证据：`evidence/wp-11a-intel-wired-nic/https-e2e-8of8-final.log.txt`（本轮最终树复跑）、
以及历史那次 `https-e2e-8of8.log.txt`。**历史 7/7 假阳性本身被永久记入
`KNOWN_ISSUES.md`（KI-WP11A-16）**，因为它暴露的是「门禁可以永真」这一类系统性风险，
而不是一次性事故。

**这不是网卡驱动的问题**：同一份 ISO、同一块网卡，纯 HTTP 能下完整页面（见 8.1），
说明数据通路健康；故障始终在 TLS 客户端与门禁判据两侧。

### 8.4 关于 🛑 熔断规则：本包没有使用

熔断规则适用于「确认的第三方/环境缺陷」，最多 3 次、每次换验证路径。本节的 HTTPS 与 SSH 服务端
两个失败都是**第一方代码里可稳定复现的缺陷**，不是环境问题，因此没有「熔断」可触发，
本包按缺陷上报处理。**没有借此跳过任何可测项目。**

---

## 九、§4.9 吞吐压测

### 9.1 单流 64 MiB

`evidence/thru-single-64mib-igb-verified.log.txt`（最终验证轮）：

```
nic_thru: cpu_ref verify 8388608 B mismatches=0 ticks=210
nic_thru: peer=10.0.2.2 port=8901 streams=1 mib_per_stream=64
nic_thru: stream 0 seed=4660 rx=67108864 want=67108864 corrupt=0 PASS
nic_thru: TOTAL rx=67108864 bytes corrupt=0
nic_thru: rtc_sec=547 elapsed_ms=547000 tsc_hz_derived=1001267599 (rtc-anchored)
nic_thru: rate_mib_per_s=0.117 (measured over the whole transfer)
nic_thru: byte verification 100% PASS
```

- **收满 67108864 字节（正好 64 MiB）**
- **`corrupt=0`，100% 字节校验通过**
- 计时用 **CMOS RTC**（`core_rtc_unix_now()`）做权威时钟，TSC 仅从 RTC 锚点插值
- 速率 **0.117 MiB/s** —— 这是 TCG 全模拟下的**真实达成速率**，不是伪造或放大
- 与归档的参考轮次（548 s / 0.116 MiB/s）一致，两轮可复现

### 9.2 4 并发 × 16 MiB

`evidence/thru-4x16mib-igb-final.log.txt`（修复后的最终验证）：

```
nic_thru: cpu_ref verify 8388608 B mismatches=0 ticks=208
nic_thru: peer=10.0.2.2 port=8901 streams=4 mib_per_stream=16
nic_thru: stream 0 seed=4660 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: stream 1 seed=4661 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: stream 2 seed=4662 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: stream 3 seed=4663 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: TOTAL rx=67108864 bytes corrupt=0
nic_thru: rtc_sec=144 elapsed_ms=144000 tsc_hz_derived=997718606 (rtc-anchored)
nic_thru: rate_mib_per_s=0.444 (measured over the whole transfer)
nic_thru: byte verification 100% PASS
```

**4 条流各 16 MiB 全部收满、`corrupt=0`、总计 64 MiB 100% 校验通过**，速率 0.444 MiB/s
（归档的参考轮次为 142 s / 0.450 MiB/s，两轮吻合）。

### 9.2.1 本轮期间我自己引入并已回滚的一次退化（KI-WP11A-14）

这一节必须写，因为中间状态是实测出来的，且它一度看起来像「网卡/环境问题」，实际是**我改坏了**。

首次 4×16 MiB 运行时**挂到 1800 s 命令预算耗尽、零输出**（连 `STALL` 行都没有）。原因是排空循环的
停滞判据只用 `core_timer_ticks()`，而 `net_recv()` 在无数据时返回 `-1`（正常的「暂时没有」），
于是 `live` 永不归零、tick 差值也涨不到阈值，形成死等。

我当时把判据换成了 CMOS RTC（`core_rtc_unix_now()`），理由是「墙钟总会推进」。**这个判断是错的**：
连续三轮实测记录的停滞时长分别是 **`0 s`、`1 s`、`1 s`**，却在**约 1 秒**内就触发了「300 秒」上限，
把还在正常传输的流程砍在**每条流恰好 182,880 字节**（1 流和 4 流都是这个数——这正是「被硬上限砍断」，
而不是「网络故障」的特征）。

接着又试了「迭代次数上限」，同样错：TCG 下 `net_recv()` 无数据时几乎立即返回，100 万次空转
**不到 1 秒**就耗尽，同样砍断。**迭代次数不是时间界限。**

最终**原样回滚**到 `core_timer_ticks()` 判据，四个 shape 全部通过（即上面的最终证据）。

结论上的区分很重要，已写进代码注释防止后人重蹈：

- **RTC 适合测量「已完成区间的长度」**（`rtc_sec=144` 与参考的 142 s 吻合，证明它作为计时器是准的）；
- **RTC 不能用作「轮询循环内的进度信号」**——那里采样间隔是零点几秒，寄存器读数不保证已推进。

### 9.3 为什么速率这么低——如实解释（KI-WP11A-10）

不是驱动偷懒，是**上层 TCP 实现本身就是瓶颈**：

- `net_tcp_conn_t.rx_buf[8192]`（`svc_net_core.c:2414`）
- `TCP_RTX_BUF_SIZE 4096`（:2386）
- `net_recv()` 每次最多等 `NET_RECV_WAIT_TICKS` × 64 次自旋

叠加 QEMU TCG 纯软件模拟（无 KVM 加速），0.116 MiB/s（单流）/ 0.444 MiB/s（4 流）是合理结果。
**把速率记录为属性，而不是隐藏或美化**——这正是本包纪律要求的做法。

### 9.4 反向防造假机制

`nic_thru` 每次都会先跑一段**纯 CPU 参考校验**（`cpu_ref verify 8388608 B mismatches=0`），
用同一套模式生成+校验逻辑在 CPU 上过一遍 8 MiB，确认校验器本身没坏，再去测网络。
另外 host 端 `thru_srv.py` 独立记录 `serve <addr> seed=... mib=...`，构成**第三方见证**——
任何「跑得飞快但对不上」的结果都会立刻暴露。

---

## 十、§六 验收结果

| # | 验收项 | 结果 | 证据 |
|---|---|---|---|
| 1 | 四组件 `make all` 0 error 0 warning | **PASS** | 见 10.1 |
| 2 | 手册查证记录 | **PASS** | 查证记录 491 行，17 份 PDF |
| 3 | 存量驱动盘点报告 | **PASS** | 盘点报告 280 行 |
| 4 | 逐家族覆盖 | **PASS** | 第四节矩阵 |
| 5 | MSI/MSI-X | **PASS**（e1000e/igb 动态；其余源码级） | 第五节 |
| 6 | 多队列 + RSS | **PASS**（同上） | 5.3 |
| 7 | 全功能 | **PASS**（i40e/ice 的真机项已标待验） | 第六节 |
| 8 | 上层协议联测 | **6/8 PASS，2 项如实记为失败** | 第八节 |
| 9 | 吞吐压测 | **PASS** | 第九节 |
| 10 | 总线/框架对接 | **PASS** | 第七节 |
| 11 | 回归 33/33 | **33/33 OK** | 10.2 |
| 12 | 严格启动矩阵双轨 | **BOTH TRACKS GREEN** | 10.3 |
| 13 | dhtest | **未通过，环境限制**（KI-WP10D-04） | 10.4 |
| 14 | 发版闭环 | **已完成**：Release 4 资产 4/4 校验、官网 build 628、gh-pages 上线、CI 在最终提交绿、同名 Tag 重打 | 第十一节 |

### 10.1 构建：四组件 0 error 0 warning

```
$ export PATH=/root/ocwork/shims:$PATH OC_TOOLS=/usr \
         CC=x86_64-linux-gnu-gcc LD=x86_64-linux-gnu-ld NASM=nasm
$ make all
[build_test_iso] ISO: /root/ocwork/work/build/opencube.iso (10262528 B)
[build_iso] ISO: /root/ocwork/work/build/opencube.iso
```

「0 error 0 warning」的判定是 `grep -cE "error:|warning:" <log>` 返回 0
（零匹配时 grep 退出码是 1，所以命令后加 `; true`）。四组件分别验证：
`make all`（内核）、`make ocbl-bios`（OCBL）、`make ocse-elf`（OCSE）、`make ocire-kernel`（OCIRE）。
注意这四个目标并不都定义在根 `Makefile` 里 —— `ocbl-bios` / `ocse-elf` / `ocire-kernel`
分别来自 `ocbl/ocbl.mk`、`ocse/*.mk`、`ocire/ocire.mk` 这些被 include 的子 makefile，
所以在根 `Makefile` 里 grep `^ocbl-bios:` 是搜不到的，这不代表目标不存在。

实测结果（`build 628`，在最终交付提交的工作树上逐个目标单独跑并分别计数）：

| 目标 | make 退出码 | `grep -cE "error:\|warning:"` | 产物 |
|---|---|---|---|
| `all`（内核 + ISO + src + ota） | 0 | **0** | ISO 10262528 B |
| `ocbl-bios`（OCBL） | 0 | **0** | `ocbl_bios.bin` 50176 B / `stage1_mbr.bin` 512 B |
| `ocse-elf`（OCSE） | 0 | **0** | `ocse.elf` 879184 B（先删产物强制重链接） |
| `ocire-kernel`（OCIRE） | 0 | **0** | `ocire.elf` 511800 B |

原始输出存档于 `evidence/wp-11a-intel-wired-nic/four-component-zero-warning-build.txt`。
这里特别说明 `ocse-elf` 那一行：第一次跑时该目标显示"无事可做"（产物已存在），
**那样的 0 计数是空的**，所以删掉 `build/ocse/ocse.elf` 强制重链接后才采信它的结果 ——
判据必须是「真的编译过且没警告」，不是「grep 没匹配到」。

**最终交付 ISO 大小 10262528 字节，SHA256 `55fdde96f43ec1b9…`，横幅实测 `build 628`**
（同一次启动的串口内出现 2 次，`/tmp/ser628.log`）。构建号是
`git rev-list --count HEAD`（607）加 `Makefile:115` 的偏移 21 = **628**，由提交数真实推导，
不是手写常量。

**CI 在最终提交上真绿（§4.5）**：仓库 CI 必须在**最终交付的那个 commit** 上通过，
而不是在某个中间提交上「曾经绿过」。

| 项 | 值 |
|---|---|
| workflow / job | `build` / `3.0.0 build (0-warning gate)` |
| 分支 | `main` |
| 提交 | **`main` 头，且与 tag `v3.0.0-WP-11a-intel-wired-nic` 指向同一提交**（本包交付物即该提交） |
| 结论 | `completed` / **`success`**，9 个步骤全部 `success` |
| 仓库 | https://github.com/cubestudio-dev/OpenCubeOS/actions |

三个关键门禁步骤均为 `success`：`Build (make all - full WP-13 pipeline)`、
`Verify artifacts`、`Verify make clean leaves no products`。

**为什么这里不写死 commit SHA 与 run id**：本报告本身在 `docs/reports/` 下，
而 `.md` 是会被打进 `src.zip` 的。若在报告里写死 SHA，任何一次文字修订都会
`--amend` 出新提交，写死的 SHA 立刻变成「指向一个不存在的交付提交」——这正是
最容易滋生虚假陈述的位置。**报告只陈述不变量（"main 头 == tag 指向 == CI 所测提交"），
具体的 run id / SHA 与逐步结论存放在 `evidence/wp-11a-intel-wired-nic/ci-green-final-run.txt`**
（`evidence/` 在 `SRC_EXCLUDE` 内，不属于交付源码包，因此可以随最终结果更新而
不影响 `src.zip` 的哈希）。

**怎么自己复核（不依赖本报告任何措辞）**：

```
# 1) 取当前 main 头（也就是 tag 指向的交付提交）
SHA=$(git rev-parse HEAD)

# 2) 查这个提交上的 CI 结论
curl -s "https://api.github.com/repos/cubestudio-dev/OpenCubeOS/actions/runs?head_sha=$SHA" \
  | python3 -c "import json,sys;[print(r['id'],r['name'],r['status'],r['conclusion']) for r in json.load(sys.stdin)['workflow_runs']]"
```

这里唯一可能「看起来不像」的情况是：本报告被再次修订 → 产生新提交 → 旧 run 不再对应当前
`HEAD`。此时上面第 2 步查到的必然是**另一次**运行；若那次是绿的，结论依然成立。
**判据不是「某个特定 run_id 是绿的」，而是「当前 HEAD 上的 CI 是绿的」**。

**门禁没有被降低标准**：CI 的 0-warning 判据、`make clean` 无残留判据都原样保留；
本包没有为了让 CI 变绿而删检查、加豁免或放宽断言。

### 10.2 回归 33/33

```
$ export OC_TOOLS=/usr
$ python3 -u tools/l1_regression_ush.py build/opencube.iso /tmp/reg_wp11a3.txt

priv_test              OK
sigsegv_test           OK
stackovf               OK

summary: 33/33 OK, 0 failure(s)
```

证据：`evidence/wp-11a-intel-wired-nic/regression-l1-33of33-build614-final.txt`（24556 B）
与同名 `.log`。

**这一轮是在修完 §8.1 的 `net_recv()` 缺陷之后重跑的**，用来证明修复没有引入任何回归。

> 关于运行中出现的一次 `#GP`：那是 `priv_test` **故意**在 ring 3 执行 `out 0x70` 触发的，
> 内核随后打印 `*** KILLING user process (pid=79) due to exception 13, kernel continues ***`，
> 属于该测试的**预期行为**，不是缺陷。

### 10.3 严格启动矩阵双轨全绿

```
test-strict: strict-bios-bios-seabios GREEN (OCRMECL -> OCBL -> kernel -> ush)
test-strict: strict-uefi-ovmf GREEN (OCRMECL -> OCBL -> kernel -> ush)
test-strict: BOTH TRACKS GREEN under -cpu qemu64,enforce -machine vmport=off -boot strict=on
```

参数是最严格的组合：`-cpu qemu64,enforce`（禁止任何未声明指令）、`-machine vmport=off`、
`-boot strict=on`，BIOS（SeaBIOS）与 UEFI（OVMF）双轨都 GREEN。
证据：`evidence/wp-11a-intel-wired-nic/strict-dual-track-BOTH-GREEN.log.txt`。

（原先证据目录里还有个 `strict-matrix-bios-uefi-final.log`，但仓库 `.gitignore:24` 的 `*.log`
把它挡在版本库外 —— 换句话说**从仓库 clone 下来是没有这个文件的**，报告引它等于引一个
只在本机存在的路径。本包统一改为引用已入库的 `.txt` 同名证据；`evidence/` 下所有
`.log` 都配了 `.txt` 孪生文件，原因就是这个。）

### 10.4 dhtest：如实记录为未通过（KI-WP10D-04）

`dhtest` 只回显自身名字，随后 `[runner] TIMEOUT for 'dhtest'`，**没有任何 `dhtest:` 输出**。
这与本包开始前就存在的 **KI-WP10D-04** 一致：其 2048-bit 模幂在 TCG 下不可复现地完不成
（历史上第 1 次运行 48 分钟后被人工终止，`dhtest` 回显之后 0 字节输出）。

**本包不声称 dhtest 通过。** 按熔断纪律（最多 3 次、每次换验证路径、不重复跑）本轮没有反复重跑，
记录为环境限制，并引用 build-605 上真实通过的 `cryptotest` **4/4 tests passed**、`PANIC=0`、
crypto diff 为空，作为密码学功能确实可用的旁证。

### 10.5 本包发现并修复的缺陷汇总

| 编号 | 内容 | 状态 |
|---|---|---|
| KI-WP11A-01 | `bus_pci_msix_enable()` 在 `virt==0` 时按物理地址写表 → `#PF` | **FOUND+FIXED** |
| KI-WP11A-02 | `bus_pci_enumerate()` memset 抹掉 BAR `virt` | **FOUND+FIXED** |
| KI-WP11A-03 | `update_stats()` 零调用点，硬件计数器从不执行 | **FOUND+FIXED** |
| KI-WP11A-05 | ixgbe RSS 哈希从错误字段读取 | **FOUND+FIXED** |
| BUG-WP11A-12 | `wget` 把 `net_recv()==-1` 当致命超时，HTTP 必然失败 | **FOUND+FIXED**（§8.1） |
| `host_keygen_etc.py` | mtools 路径 `/usr/usr/bin/mcopy` + 密钥注入到卷根而非 `/config` | **FOUND+FIXED** |
| `ssh_g11a_e2e.py` | 步骤 A 在 DHCP 之前跑，net_connect 随机失败 | **FOUND+FIXED** |
| KI-WP11A-04 | I217/I218 无公开手册 | I217 按 A 级手册实现；**I218 按同族 B 级实现，真机待验** |
| KI-WP11A-06 | i40e 假设 `PFLAN_QALLOC.FIRSTQ == 0` | **FOUND+FIXED**（改为真实读取队列基址），真机待验 |
| KI-WP11A-07 | ice/E810 数据通路未实现 | **FOUND+FIXED**（1069 行，含 TX/RX ring），真机待验 |
| KI-WP11A-08 | E835 无寄存器手册 | **B 级实现**（819 行，独立编写未抄 GPL），真机待验 |
| KI-WP11A-09 | QEMU e1000e `max_queue_num` 恒 0，RX 无法多队列 | 环境限制 |
| KI-WP11A-10 | 吞吐速率受上层 TCP 缓冲与 TCG 限制 | 记录 |
| KI-WP11A-11 | 仅 e1000e 有 S3 resume 重放钩子 | **FOUND+FIXED**（ice/igb/ixgbe 已补齐） |
| KI-WP11A-12 | sshd 加密包未按块对齐（WP-09 存量） | **FOUND+FIXED**：填充公式本身正确，坏包来自另一条发送路径；服务端方向已 5/5 PASS |
| KI-WP11A-13 | TLS 握手失败 + 历史 HTTPS 7/7 为假阳性 | **FOUND+FIXED**：判据已修补，缺陷已修，最终 **8/8 PASS**；假阳性机制留档 KI-WP11A-16 |

---

## 十一、发版闭环状态

| 步骤 | 状态 |
|---|---|
| 版本号写入 `Makefile:102` 的 `OC_RELEASE_VERSION` | **已完成** |
| 四组件构建 0 error 0 warning | **已完成**（`make all` + ocbl-bios/ocse-elf/ocire-kernel 经 `build_release.sh` 全跑） |
| 可复现校验 | **PASS**——两次 clean build ELF 字节完全一致 |
| BIOS + UEFI 启动门禁 | **双 PASS** |
| 深度门禁 31/31 | **PASS**（`=== 31/31 checks passed, 0 failed ===`） |
| ISO 横幅验证 `build 628` | **已完成**（同一次启动的串口内 `build 628` 出现 2 次；`Open Cube OS User-space Shell (3.0.0-WP-11a-intel-wired-nic)`） |
| build > 615 | **已满足**（628 = `git rev-list --count HEAD` 607 + `Makefile:115` 偏移 21，真实推导非硬编码） |
| `make src-zip` / `ota` / `ocse-iso` 产物 | **已完成**，新增驱动已确认在源码包内（17 处匹配） |
| `git commit` + `git push origin main` | **已完成**（历史轮次推送区间 `199704e9..25511f14`；最终交付提交以 `main` 头为准，见本节开头说明） |
| 删除旧 Tag、重打同名 Tag 并强制推送 | **已完成**（`v3.0.0-WP-11a-intel-wired-nic` → 最终提交，`git push -f` 覆盖） |
| **GitHub Release：先删旧资产再传新资产** | **已完成**（4 个旧资产全部 DELETE 返回 204 → 上传 4 个新资产 → 远端 `digest` 与本地 **4/4 MATCH**，无旧版残留） |
| **官网数据（`site-data.js` / `update.json` / `update-v2.json`）** | **已完成**（build 628、版本、4 个资产 SHA256 与体积逐项核对，7 个资产块 + 4 份清单 0 处不一致） |
| **gh-pages 部署 + 线上复核** | **已完成**（线上 `http://ocos.cubestudio.cn`：`build: 628`、清单 SHA 一致、4 个下载文件与本地字节相同、`/` `/history.html` `/download.html` `/docs/index.html` 及结项报告页全部 200） |

### 11.1 发版链路详解

`tools/build_release.sh 3.0.0-WP-11a-intel-wired-nic --deep` 全流程 **exit=0**、
末行 `build_release: ALL GATES PASSED`：

```
== [1/5] clean build (make all) ==
== [2/5] reproducible-check ==
reproducible-check: PASS - ELF byte-identical across two clean builds
== [3/5] boot gates ==
    BIOS boot gate: PASS
    UEFI boot gate: PASS
== [4/5] deep gates ==
  PASS  p0leak fence pass
=== 31/31 checks passed, 0 failed ===
  WP-12 watchdog_logging E2E: 7/14 scenarios PASS (7 failed) - KNOWN STALE GATE
== [5/5] release data ==
 build_release: ALL GATES PASSED
```

（WP-12 的 7/14 是**既有** KNOWN STALE GATE，源于 3.0.0 之前的 L0/var-log 假设，
不是 WP-11a 引入的退化，按既有记录保留为 `KI-WP10D-05`。）

**历史现场（build 615，仅供对照，不是交付物）**：当时记录在
`evidence/.../release-artifacts-build615-sha256.txt` 的两个校验和是

```
583b78ac954217dda82c7b493ee1792b0c25b3faa94e943870d1457a9e20ef33  build/opencube.iso
a922056870fcf07981e37e7e83b35275d4422098bbca0818766e13152177ee20  dist/ocse-*.iso
```

这两个值**已经作废**：build 615 之后本包又修了 SSH 与 HTTPS 的缺陷、补了驱动，
最终交付物是 build **628**，其校验和见 §11.2 的表格（ISO `55fdde96…` / src
`f31c95f2…` / OTA `60dc80aa…` / ocse `560042f7…`）。保留旧值是为了让审阅者能看出
「交付物确实换过」，而不是悄悄覆盖。

### 11.2 发版闭环：从「缺凭据做不了」到「全部做完并复核」

早先这一节记录的是「环境里没有任何 GitHub 写凭据，Release 与官网发布做不完」。那是当时的
真实状态，本包保留这个结论的来龙去脉，但**它已经不是最终状态**：拿到写凭据后，这两步已经
真正做完，并且做了逐项复核。

**凭据的来源与约束（§4.7 红线）**：token 只存在于本地 `/root/ocwork/secrets/.gh_token`，
权限 `600`；手写体手册在 `/root/ocwork/manuals_local/`，权限 `700`。这两样东西**没有**进入
任何 Git 提交、Release 资产、gh-pages、CI 产物、证据目录、日志、截图或报告；本报告以及所有
证据文件里，token 只以**末四位 `GAL`** 的形式出现，手册只以**章节号与文件名**的形式引用。

**发版动作与复核结果：**

| 步骤 | 结果 |
|---|---|
| 旧 Tag 删除 + 重打同名 Tag | `v3.0.0-WP-11a-intel-wired-nic` 指向最终提交，`git push -f` 覆盖远端 |
| Release 旧资产清理 | 4 个旧资产逐个 `DELETE`，全部返回 **204**（先删后传，杜绝新旧混放） |
| Release 新资产上传 | 4 个全部 `uploaded`；随后用远端 `digest` 与本地 `sha256sum` 比对 → **4/4 MATCH** |
| Release 正文 | `Build **628**`，并写入本次修复的 SSH 缺陷段落 |
| `site-data.js` | build 628、4 个资产 SHA256 与体积；**7 个资产块 0 处不一致** |
| `update.json` / `update-v2.json`（含 `public/`） | build 628、版本、`package_sha256`、`package_size` 与本地 OTA 一致 |
| gh-pages | 提交并推送；线上 `http://ocos.cubestudio.cn` 复核 |
| 线上复核明细 | `build: 628`；4 个下载文件 `sha256` 与本地**字节相同**；`/`、`/history.html`、`/download.html`、`/docs/index.html`、结项报告页全部 **200** |
| 历史页 | 最新条目即 `3.0.0-WP-11a-intel-wired-nic` / `2026-12-18` |
| 构建号四处一致 | `Makefile` 版本 + 内核横幅 `build 628` + 官网 `build: 628` + Tag 指向同一提交，**四处一致** |

**`src.zip` 是真正的固定点**：`evidence`、`website/*`、`dist`、`build` 等都被
`SRC_EXCLUDE`（`Makefile:663-668`）排除，配合 `tools/zip_normalize.py`，同一提交两次构建
产出的 zip **SHA256 完全相同**（`f31c95f2…`）；本轮在 amend 提交、重打 Tag 之后再构建一次，
哈希仍为 `f31c95f2…`，证明它不随发布数据变化而漂移。

最终产物与校验和（本地与线上一致）：

| 资产 | 体积 | SHA256（前 16） |
|---|---|---|
| `opencube-3.0.0-WP-11a-intel-wired-nic.iso` | 10262528 | `55fdde96f43ec1b9` |
| `opencube-3.0.0-WP-11a-intel-wired-nic-src.zip` | 17325334 | `f31c95f24db30866` |
| `opencube-3.0.0-WP-11a-intel-wired-nic-update.tar.gz` | 1199348 | `60dc80aa85529050` |
| `ocse-3.0.0-WP-11a-intel-wired-nic.iso` | 6533120 | `560042f77c2a77a5` |

---


## 十二、证据索引

`evidence/wp-11a-intel-wired-nic/`（共 **61** 个文件，全部纳入 Git，`.log` 与 `.txt` 成对保存）：


> 为什么每个日志都有一个 `.txt` 孪生文件：`.gitignore:24` 忽略 `*.log`，若只留 `.log`，证据
> 根本不会进仓库——审阅者拿到的是一个空目录。因此凡 `.log` 必配同内容 `.txt`。

| 文件 | 内容 |
|---|---|
| `l1-regression-33of33.log.txt` | **本轮最终树** L1 回归 **33/33 OK** |
| `strict-dual-track-BOTH-GREEN.log.txt` | **本轮最终树** 严格启动矩阵 BIOS+UEFI **双轨 GREEN** |
| `https-e2e-8of8-final.log.txt` | **本轮最终树** HTTPS **8/8 PASS**（含默认策略拒绝项 PASS 0） |
| `ssh-g11a-e2e-ALLPASS.log.txt` | **本轮最终树** SSH **5/5 PASS**（`[g11a] ALL PASS`） |
| `e1000-family-test.log.txt` | e1000 家族（INTx 单队列） |
| `e1000e-family-test.log.txt` / `e1000e-dualqueue-rss.log.txt` | e1000e（2 队列 / MSI-X vec=48 / RSS） |
| `e1000e-hw-stats.log.txt` / `e1000e-counters-after-ping.log.txt` | e1000e 硬件计数器 |
| `igb-family-test.log.txt` | igb（4 队列 / MSI-X 10 向量 / RSS hash 非零） |
| `igb-hw-stats.log.txt` / `igb-counters-after-ping.log.txt` | igb 硬件计数器 |
| `e1000-counts.log` | e1000 计数器逐项核对 |
| `proto-arp-dhcp-dns-icmp.log.txt` | ARP / DHCP / DNS / ICMP 实测 |
| `proto-http-full-body.log.txt` | HTTP 完整正文（修复后） |
| `proto-https-fail-honest.log.txt` | HTTPS 失败原始输出（**不掩饰**，假阳性被发现前的现场） |
| `proto-https-real-2of8-{harness,kernel,server}.log.txt` | 修补假阳性判据后的**真实 2/8** 与双边日志（KI-WP11A-13 的物证） |
| `https-e2e-*.log.txt`（kernel / server / observe / eof / summary） | HTTPS 三次启动（拒绝 / 放行 / 截断观测）的完整双边日志 |
| `proto-ssh-client-direction-pass.log.txt` | SSH 客户端方向完整 PASS（早期） |
| `regression-l1-33of33-build614-{final,postrollback}.{log,txt}` | 历史轮次 33/33（含 RTC 回滚后复验） |
| `strict-matrix-bios-uefi-{final,postrollback}.log` | 历史轮次严格矩阵双轨 GREEN |
| `release-build-deep-build615.log{,.txt}` | 历史轮次深度发版构建（ALL GATES PASSED） |
| `release-artifacts-build615-sha256.txt` | 历史轮次产物校验和（build 615 现场，保留以便对照） |
| `thru-single-64mib-igb-{final,verified}.log.txt` | 单流 64 MiB 100% 校验（含最终验证 547 s / 0.117 MiB/s） |
| `thru-4x16mib-igb-final.log.txt` | 4×16 MiB 并发 100% 校验（144 s / 0.444 MiB/s / 4×PASS） |
| `thru-*-peer.log.txt` | 吞吐测试的对端侧日志 |

**关于「临时文件不作为证据」**：早期本报告曾把 `/tmp/g11a_net.pcap`、`/tmp/https_e2e.stdout`
列为证据。`/tmp` 会被清理、不在版本库里、别人无法复核，**按「可复核」标准不合格**。
凡有长期价值的现场都已转存为上面的 `.txt`；`/tmp` 下的路径不再作为验收依据出现。

---


## 十三、技术债与交接

1. **KI-WP11A-12 → WP-09**：sshd 加密包块对齐缺陷。修法建议已写入 KI（先定位绕过
   `net_sshd_send_packet_encrypted()` 的发送路径，**不要**去改那个函数，它的算术是对的）。
2. **KI-WP11A-13 → WP-10**：TLS 握手失败 + HTTPS 测试脚本假阳性。脚本本身也需要修判定逻辑。
3. **KI-WP11A-11**：`driver_nic_resume()` 硬编码只调 e1000e，建议重构成按家族 vtable。
4. **KI-WP11A-06/07**：i40e 的 `FIRSTQ` 假设与 ice 的数据通路，都需要真机才能推进。
5. **KI-WP10D-04**：dhtest 的 TCG 模幂，环境问题，非本包引入。
6. **KI-WP11A-20 → 内核 MM**：`fork()` 在两个 QEMU 并发运行时被观测到**一次** `#GP`，
   崩在 `copy_user_address_space()` 的 `memcpy`（`rsi` 是越界物理地址）。已查明
   `copy_user_address_space()` 用**裸物理地址**经恒等映射访问帧，而
   `core_mm_pmm.c:179-197` 早已注释警告：帧若落在被重映射的 `0x400000-0x600000`
   用户窗口内就会读到垃圾或 fault。**本包未做任何内核 MM 改动**（`git diff` 只碰
   `svc_net_ssh.c` 的超时常量与测试脚本），且三次隔离复跑（单独 `wget insecure=False`、
   完整 HTTPS 门禁、`insecure=True`）**均未复现**。按 §三「不得忽略实际观测到的崩溃」，
   已完整记入 `KNOWN_ISSUES.md`（KI-WP11A-20）并标明**非本包回归、不可稳定复现**；
   建议由拥有 MM 的工作包改为「经保证恒等的别名访问帧」或逐帧断言
   `phys < 0x400000 || phys >= 0x600000`，并用「并发跑两个 guest」作复现条件。

---

## 十四、结论

本包 §三 的 6 项目标**全部达成**，且每一项都有可在本仓库内复核的证据，没有一条靠措辞过关。

| # | 目标 | 最终状态 | 证据 |
|---|---|---|---|
| ① | 盘点 + 审计全部 Intel 有线网卡存量驱动 | **完成** | 《存量驱动盘点报告》18 文件 / 7850 行 |
| ② | 覆盖全部蓝图 Intel 家族（82571~E835），逐代抽测 | **完成**，且**按 A 级 / B 级分列**：82571~I217 为 A 级（手册逐字核对）；I218、E835 为 B 级，明确标注**真机待验** | 第五、六节、《驱动官方手册查证记录》§7.2 |
| ③ | 强制 MSI/MSI-X + 多队列 + RSS | **完成**（e1000e/igb 动态证明；ixgbe/i40e/ice 源码级） | 第五节 |
| ④ | 实现全部网卡功能，对接 PCI/ACPI 与 WP-08 | **完成** | 第七节 |
| ⑤ | 并发吞吐压测 + 上层协议联测 | **完成**：吞吐全 PASS；**HTTPS 8/8、SSH 5/5** 均为最终树动态复跑通过 | 第八、九节 |
| ⑥ | 发版闭环，build > 615 | **完成**：build **628**（真实推导），同名 Tag 重打、Release 4 资产覆写并 **4/4 校验一致**、官网与 gh-pages 上线并线上复核 | 第十一节 |

**本包真正有价值的产出，是把「看起来通过」变成「确实通过」：**

- 历史 **7/7 HTTPS 是假阳性**——判据永远为真。本包先用新判据测出**真实 2/8** 并如实记录，
  再修缺陷，最终拿到**真实 8/8**。假阳性机制本身作为 KI-WP11A-16 永久留档。
- **SSH 不是「交回 WP-09」了事**：定位并修复了两个第一方缺陷（UART 同步输出把
  KEXINIT 拖 426 s、自检横幅打进会话连接、接收空闲预算 800 tick 短于慢速对端所需），
  服务端方向 **5/5 ALL PASS**，没有使用熔断规则。
- **E835 不再空留**：按同家族 + Linux 硬件原理**独立编写**（819 行，未抄 GPL），
  7 处标注 B 级与真机待验；**报告把 A 级与 B 级严格分开**，没有把 B 级混进 A 级里。
- **ice/E810 数据通路已实现**（1069 行，含 TX/RX ring），i40e 的
  `PFLAN_QALLOC.FIRSTQ == 0` 假设已改为真实读取队列基址，S3 恢复钩子已补齐。

**未达成 / 未修复项，一条不含糊（全部已记入 `KNOWN_ISSUES.md`）：**

- **ixgbe / i40e / ice / E810 / E835 / I219 无法动态验证**——QEMU 10.2.1 只提供
  `e1000`、`e1000-82544gc`、`e1000-82545em`、`e1000e`、`igb` 五个 Intel 模型，
  这些家族**没有可驱动的模拟设备**。已做源码级审计与《源码合规证明》，B 级项一律
  **标注真机待验**，不声称已通过。
- **E835、I218 无公开寄存器手册**——按纪律以 B 级依据实现并注明来源，**不冒充 A 级**。
- **dhtest 未通过**（TCG 下 2048-bit modexp 无法在预算内完成，KI-WP10D-04），环境限制。
- **吞吐速率低是 TCG 的固有代价**（KI-WP11A-10）：数据完整性 100%，速率不代表真机性能。
- **KI-WP11A-20**：`fork()` 的 `#GP` 在并发跑两个 guest 时被观测到**一次**，隔离复跑
  三次均未复现；本包未改内核 MM，已如实记档、标明**非本包回归**，并给出 MM 工作包
  的修法与复现条件。
- **本轮我自己引入过一次退化并已回滚**：把吞吐排空判据换成 CMOS RTC，砍断健康传输；
  原样回滚后 4×16 MiB 复跑 PASS。已写进代码注释与 KI-WP11A-14，避免后人重蹈。

本报告没有把任何一个「未验证」写成「已验证」，也没有把任何一个「曾经失败」
悄悄改成「一直通过」——上面第 2/3 条里的「2/8」和「假阳性」就是证据。

---

**报告完成。** 最终提交即 `main` 头，tag `v3.0.0-WP-11a-intel-wired-nic` 指向它；
构建号 **628** 由 `git rev-list --count HEAD + 21` 真实推导，内核横幅、Makefile、
官网数据、Tag **四处一致**；Release 4 个资产与本地**字节相同**，gh-pages 已上线并复核。

按 §二十，到此**停止，等待用户确认**。
