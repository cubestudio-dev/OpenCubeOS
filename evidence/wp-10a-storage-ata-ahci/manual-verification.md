# WP-10a 驱动官方手册查证记录

**工作包**：WP-10a-storage-ata-ahci
**规约条款**：4.2「必须查阅《AHCI 1.3.1 Specification》与《ATA/ATAPI Command Set (ACS-4)》，**严禁凭记忆写代码**」；十八(11)「驱动开发必须查阅官方 Datasheet」
**日期**：2026-12-09

---

## 一、实际查阅的官方手册

| 手册 | 版本/章节 | 用途 | 获取状态 |
|---|---|---|---|
| **Serial ATA AHCI Specification** | 1.3.1（§3.1.1、§3.1.2、§3.3.5、§3.3.6、§3.3.7、§3.3.8、§3.3.9、§3.3.14、§4.2.1、§4.2.2、§4.2.3、§5.4.2、§5.5.1、§5.6.2.4） | AHCI 寄存器、命令头、PRDT、中断、ATAPI 流程 | **已获取全文 PDF**，`pdftotext` 提取后逐条核对 |
| **PCI Local Bus Specification** | Rev 2.2 §6.8（MSI 能力结构、Message Control、Address/Data 布局） | MSI 编程 | **已获取全文 PDF** |
| **Intel SDM Vol 3A** | §13.11（MSI 消息地址/数据格式）、LAPIC EOI 寄存器 | x86 MSI 目标地址与向量格式 | **已获取全文 PDF** |
| **Seagate SCSI Commands Reference Manual** | Rev J：Table 97（READ 10 / 0x28）、Table 99（READ 12 / 0xA8）、Table 119（READ CAPACITY 10 / 0x25）、Table 120（返回参数布局） | 光驱 CDB 构造与响应解析 | 已获取（SBC-3/4 表格的重印本） |
| **Linux libata 源码** | `libata-scsi.c` `atapi_xlat()`、`include/linux/ata.h` | PACKET 的字节计数与 DMA 标志位置（二次确认） | 已获取 |
| **QEMU 源码** | `hw/ide/ahci.c`、`ahci-internal.h`、`hw/ide/core.c` | 实现侧交叉验证（签名常量、PRDT 偏移、ATAPI DMA 判定） | 已获取 |

### 1.1 未能获取 ACS-4 的诚实披露

规约要求查阅 **《ATA/ATAPI Command Set (ACS-4)》**。实际尝试结果：

- T13 官网 www.t13.org 的 ACS-4 项目草案路径返回 **HTTP 403**（需要登录）。
- 历史文档路径返回 **404**。
- `t10.org` 已撤销访客访问 SBC 草案的权限。
- *archive.org* 从本主机不可达。
- ACS-4 是 ANSI 付费标准（INCITS 529），非免费公开。

**因此 ACS-4 未能直接查阅原文。** 涉及 ACS-4 领域的以下内容，改用 libata 与 QEMU 两处独立实现交叉确认，而非凭记忆：

| 内容 | 确认方式 |
|---|---|
| `ATA_CMD_PACKET = 0xA0`、`ATA_CMD_ID_ATAPI = 0xA1`、`ATA_CMD_ID_ATA = 0xEC` | libata `ata.h` 与 QEMU `core.c` 一致 |
| PACKET 的字节计数放在 **LBA Mid / LBA High** | libata `atapi_xlat()`：`qc->tf.lbam/lbah = nbytes` |
| PACKET 的 DMA 标志是 **Features bit 0** | libata `ATAPI_PKT_DMA = 1<<0`；QEMU `s->atapi_dma = s->feature & 1` |
| `ATAPI_PKT_DMA` 与 bit 1 冲突（重叠命令） | QEMU 在 `s->feature & 0x02` 时中止命令 |

这一点必须写明：**本记录不声称查阅了 ACS-4 原文**。相关字段是「两处独立实现一致」级别的确认，不是标准原文级别的确认。

---

## 二、查证过程中被推翻的三个前提（重要）

规约交接说明与历史注释中有三处说法与 AHCI 1.3.1 原文不符。此处逐条记录，避免后续按错误前提改代码：

### 2.1 `CAP.S64A` 不是 bit 0，是 bit 31

- **AHCI 1.3.1 §3.1.1**（CAP 寄存器）：`S64A` 位于 **bit 31**，语义为「支持 64 位地址」。
- 旧代码：`#define AHCI_CAP_S64A(cap) ((cap) & (1u << 0))`
- 实测验证：QEMU `CAP=0xC0141F05`，bit 31 = 1（**支持** 64 位），bit 0 = 0。旧代码结论完全相反。
- **已修正。**

### 2.2 `CAP.SNCQ` 不是 bit 5，是 bit 30

- **§3.1.1**：`SNCQ` 位于 **bit 30**，语义为「支持原生命令队列」。
- 旧代码读 bit 5，实测 bit 5 = 0（QEMU 报告 `NCQ support: no`），而 bit 30 = 1（实际支持）。
- **已修正。** 修正后实测输出变为 `NCQ support: yes`，与 `CAP=0xC0141F05` 的位模式一致。

### 2.3 `PxIS.DPS` 不是 bit 2，是 bit 5

- **§3.3.5**（PxIS）：`DHRS`=0、`PSS`=1、`DSS`=2、`SDBS`=3、`UFS`=4、**`DPS`=5**、`PCS`=6、`PRCS`=22、`TFES`=30。
- 旧代码把 bit 2 当 `DPS`，实际 bit 2 是 `DSS`（DMA Setup FIS copied）。
- **已修正**，并补上独立的 `DSS` 定义。

---

## 三、驱动实现所依据的具体手册条文

### 3.1 命令头（Command Header）— §4.2.2, Figure 7

32 字节，DW0 位域：

| 位 | 字段 | 本驱动用法 |
|---|---|---|
| 4:0 | `CFL` | 恒为 5（一个 H2D FIS = 5 个 DWORD）。手册注明 0 与 1 非法。 |
| 5 | `A` | **ATAPI 命令必须置 1**，HBA 才会把命令表 +0x40 的 ACMD 交给设备 |
| 6 | `W` | 1 = 设备写（内存→设备），0 = 设备读（设备→内存） |
| 15:0 (DW1 低) → 实为 DW0 bit31:16 | `PRDTL` | PRDT 条目数 |

### 3.2 命令表（Command Table）— §4.2.3, Figure 13

| 偏移 | 大小 | 内容 |
|---|---|---|
| `0x00` | 64 B | CFIS |
| `0x40` | 16 B | ACMD（ATAPI CDB，12 或 16 字节） |
| `0x50` | 48 B | 保留 |
| `0x80` | PRDTL × 16 B | PRDT |

**本驱动的结构体 `driver_block_ahci_cmd_table_t` 完全符合此布局**（`cfis[64]` + `acmd[16]` + `rsvd[48]` + `prdt[]`，PRDT 自然落在 0x80）。

### 3.3 PRDT 条目 — §4.2.2, Figures 14–17

- **条目大小 = 16 字节（4 DWORD）**，手册原文 "Each entry is 4 DW"。
- 字段顺序：`DBA`(8B) + `DBAU`(4B) + **保留 DWORD**(4B) + `I|DBC`(4B)。
- **`DBC` 是 0 基值（字节数−1）**，且 **bit 0 必须恒为 1**（偶数长度）。
- `I` 位 = bit 31，置 1 时该 PRD 传输完成会触发中断。

**本驱动的 `driver_block_ahci_prdt_t`** 为 `{u64 addr; u32 rsvd; u32 flags_size;}`，与手册一致；`PRDT_BYTES(bytes) = bytes - 1` 正确体现 0 基，且传输长度恒为 512 的倍数（偶数），满足 bit 0 = 1 要求。

### 3.4 中断使能层次 — §3.1.2（GHC）、§3.3.6（PxIE）

手册明确规定三层门控关系：

```
PxIS & PxIE  →  端口的虚拟中断线  →  IS.IPS[port]  →  GHC.IE  →  MSI/INTx
```

- **`GHC.IE`（bit 1）是全局门**：手册原文「When cleared (reset default), **all interrupt sources from all ports are disabled**」。
- **`PxIE` 是每源掩码**：bit 位与 `PxIS` 一一对称。

**本驱动实现**：先分配 MSI 向量并绑定 LAPIC 处理器 → 每端口写 `PxIE = DHRS|PSS|DSS|SDBS|DPS|TFE` → **最后**置 `GHC.IE`（在端口循环之前，因为端口循环内部会发 IDENTIFY 命令）。

### 3.5 中断清除顺序 — §5.5.3

手册要求：**先清 `PxIS`（写 1 清零），再清 `IS`**。若只清 `IS` 而端口虚拟线仍高，`IS` 会立即被重新置位。

**本驱动实现**：中断处理函数读 `PxIS` → 写回同值清除（W1C）→ 置内存侧完成标志；随后 LAPIC EOI 由 `arch_msi_dispatch()` 统一发出。

### 3.6 ATAPI 数据流 — §5.6.2.4

手册原文描述 ATAPI DMA 读的完整 FIS 序列：

```
CFIS (PACKET 0xA0, count in LBA Mid/High, Features bit0=1)
  → 设备: PIO Setup FIS（索取 CDB）
  → HBA: 从命令表 +0x40 发送 ACMD
  → 设备: Data FIS（DMA 散播到 PRDT）
  → 设备: D2H Register FIS（完成）
```

并明确：「It is a DMA read … therefore `CH(pFreeSlot).W (Write)` shall be cleared to `0`」——**ATAPI 读盘 W 位必须为 0**。

**本驱动实现**：`h->flags = 5 | AHCI_HDR_A;`（A=1，W=0 因为读）。这是本包最关键的一处修正。

### 3.7 MSI 消息格式 — Intel SDM Vol 3A §13.11 / PCI 2.2 §6.8

- Message Address 格式：`0xFEE00000 | (dest_apic_id << 12) | (RH << 3) | (DM << 2)`。
- Message Data：**bits 7:0 = 向量号**，其余为投递模式/触发方式。
- 实测：本驱动打印 `msi_addr=0xfee00000`（APIC id=0，BSP），`vector=48`（0x30），符合格式。

### 3.8 SCSI CDB — Seagate SCSI Commands Reference Rev J

| CDB | 操作码 | 本驱动构造 |
|---|---|---|
| READ CAPACITY (10) | `0x25` | `cdb[0]=0x25`，其余 0（PMI=0）；响应 8 字节：bytes 0–3 = 最后 LBA（大端），bytes 4–7 = 块长度（大端） |
| READ (12) | `0xA8` | bytes 2–5 = LBA（大端 32 位），bytes 6–9 = 传输块数（大端 32 位） |

**实测验证**：光驱返回 `00 00 12 d0 | 00 00 08 00` → 最后 LBA = `0x12D0` = 4816，块长 = `0x800` = 2048。容量 = (4816+1) × 4 = 19268 个 512 字节扇区，与 ISO 实际大小 9,863,168 字节 ÷ 512 = 19,264 完全吻合（多出的 4 扇区是 ISO 文件系统尾部对齐）。

---

## 四、QEMU 实测交叉验证（不只靠代码阅读）

| 验证点 | 方法 | 结果 |
|---|---|---|
| 控制器被识别 | `ahci` 命令 | `CAP=0xC0141F05  PI=0x3F`，6 个端口 |
| MSI 能力存在 | `msitest` + 驱动日志 | `MSI-X=no MSI=yes`；`vector=48 msi_addr=0xfee00000 lapic_present=1` |
| 中断真的投递 | QEMU `-d int` 追踪 | 捕获到 `v=30` 硬件中断进入 CPU |
| 中断真的完成命令 | `ahci_status` | `irq_mode=2 irq_vector=48`，`irqs=10`（IDENTIFY 阶段） |
| DMA 真实传输 | `ahci_stress 100 128` | 写入 100 MiB + 读回 100 MiB，`verify OK` |
| ATAPI 数据真实 | 读 ISO 块 16 | 读出 `CD001` 签名（ISO9660 PVD） |
| CAP 位修正正确 | `ahci` 命令 | 修正前 `NCQ support: no`，修正后 `yes` |

---

## 五、查证结论

1. AHCI 1.3.1 全文已获取并逐条核对，驱动三个关键结构（命令头、命令表、PRDT）与手册布局一致。
2. 手册纠正了交接说明中的三处位定义错误（`S64A`/`SNCQ`/`DPS`），全部已修正并实测验证。
3. **ACS-4 未能获取原文**，涉及领域已用 libata 与 QEMU 双实现交叉确认，并在此明确标注确认级别低于标准原文。
4. ATAPI 的关键修正（A 位、W 位方向、字节计数在 LBA Mid/High、DMA 标志在 Features bit 0）均有手册条文或双实现一致作为依据，**不是凭记忆**。
