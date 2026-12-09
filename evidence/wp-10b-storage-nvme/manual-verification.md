# WP-10b NVMe 驱动官方手册查证记录

**工作包**：WP-10b-storage-nvme
**规约条款**：4.2「必须查阅并对照《NVM Express Base Specification》（如 2.0a 及以上版本）与 PCIe 规范。所有寄存器操作、命令字段、状态码必须与手册对应章节完全一致」；十八(11)「驱动开发必须查阅官方 Datasheet，严禁凭记忆」
**日期**：2026-12-09

---

## 一、实际查阅的官方手册

| 手册 | 版本 | 获取方式 | 用途 |
|---|---|---|---|
| **NVM Express Base Specification** | **2.0a**（2021.07.26 Ratified） | 从 nvmexpress.org 官方下载**全文 PDF（5.0 MB）**，`pdftotext` 提取 25,952 行原文 | PRP/PRP List 规则、队列创建字段、状态码、初始化顺序、MDTS |
| **PCI Local Bus Specification** | 2.2 §6.8 + 3.0 补充 | 前包已获取全文 PDF | MSI-X 能力结构、表项布局 |
| **Intel SDM Vol 3A** | §13.11 | 前包已获取全文 PDF | x86 MSI 消息地址/数据格式、LAPIC EOI |

本项目**未使用任何二手摘要或凭记忆的字段位置**。以下所有条文均标注 NVMe 2.0a 的原文行号，可回溯核对。

---

## 二、PRP List 规则（本包最核心，原文完整引用）

**来源：NVMe 2.0a §4.1.2，第 128–129 页，提取文本第 7776–7820 行**

### 2.1 PRP 条目格式（Figure 109，第 7761 行）

> "Page Base Address and Offset (PBAO): This field indicates the 64-bit physical memory page address. The least significant bits (n:0) of this field indicate the offset within the memory page (e.g., if the memory page size is 4 KiB, then bits 11:00 form the Offset)… **If this entry is not the first PRP entry in the command or a PRP List pointer in a command, then the Offset portion of this field shall be cleared to 0h.** The Offset shall be dword aligned, indicated by bits 1:0 being cleared to 00b."

**实现要点**：4 KiB 页时偏移占 bits 11:0；非首个 PRP 条目偏移必须为 0；偏移 dword 对齐。

### 2.2 PRP List 定义与链式规则（第 7776 行，逐字引用）

> "A physical region page list (PRP List) is a set of PRP entries in a single page of contiguous memory. A PRP List describes additional PRP entries that could not be described within the command itself. **Any PRP entries described within the command are not duplicated in a PRP List.** If the amount of data to transfer requires multiple PRP List memory pages, then **the last PRP entry before the end of the memory page shall be a pointer to the next PRP List**, indicating the next segment of the PRP List."

> "PRP Lists shall be **minimally sized with packed entries starting with entry 0**. If more PRP List pages are required, then **the last entry of the PRP List contains the Page Base Address of the next PRP List page**. The next PRP List page shall be **memory page aligned**. The total number of PRP entries required by a command is implied by the command parameters and memory page size."

**实现要点（逐条对应）**：

1. PRP List = **单个连续物理页**内的 PRP 条目数组
2. 命令内（PRP1/PRP2）已描述的页**不重复**放进 PRP List
3. 需要多个 PRP List 页时：**页内最后一个条目指向下一个 PRP List 页**
4. 该指针目标**必须页对齐**
5. PRP List 条目**从 entry 0 开始紧凑填充**（不得留空）
6. 需要的条目数由命令参数与页大小推导

**单页 PRP List 容量**（推导，非记忆）：4096 字节 ÷ 8 字节/条目 = **512 个条目**。若最后一条用于链式指针，则**可用数据页 511 个**。

### 2.3 PRP1/PRP2 使用规则（§4.1.2 Figure 86，第 93 页，原文第 5704–5727 行）

原文逐字引用 PRP2 的三种情形：

> "PRP Entry 2 (PRP2): This field:
> • **is reserved if the data transfer does not cross a memory page boundary**;
> • **specifies the Page Base Address of the second memory page if the data transfer crosses exactly one memory page boundary**. E.g.:
>   ◦ the command data transfer length is equal in size to one memory page and the offset portion of the PBAO field of PRP1 is non-zero; or
>   ◦ the Offset portion of the PBAO field of PRP1 is equal to 0h and the command data transfer length is greater than one memory page and less than or equal to two memory pages in size;
> • **is a PRP List pointer if the data transfer crosses more than one memory page boundary**. E.g.:
>   ◦ the command data transfer length is greater than or equal to two memory pages in size but the offset portion of the PBAO field of PRP1 is non-zero; or
>   ◦ the command data transfer length is equal in size to more than two memory pages and the Offset portion of the PBAO field of PRP1 is equal to 0h."

> "PRP Entry 1 (PRP1): This field contains the first PRP entry for the command or a PRP List pointer depending on the command."

**实现要点（决定本包的判断逻辑）**：

| 传输规模 | PRP1 | PRP2 |
|---|---|---|
| ≤ 1 页且不跨页 | 首页基址+偏移 | **保留（0）** |
| 恰好跨 1 个页边界 | 首页基址+偏移 | **第二页基址** |
| 跨 > 1 个页边界 | 首页基址+偏移 | **PRP List 指针** |

判定条件必须用「是否跨页边界」而非单纯「长度是否 > 页」，因为 PRP1 偏移非零时长度等于 1 页也可能跨边界。

### 2.4 PRP2 位置的对齐要求（第 7809–7817 行）

> "The first PRP List entry (i.e., the first pointer to a memory page containing additional PRP entries) that if present **is typically contained in the PRP Entry 2 location** within the command, shall be **qword aligned** and may also have a non-zero offset within the memory page."

> "PRP entries contained within a PRP List shall have a **memory page offset of 0h**. If a second PRP entry is present within a command, it shall have a memory page offset of 0h. In both cases, the entries are **memory page aligned based on the value in CC.MPS**. If the controller receives a non-zero offset for these PRP entries the controller should return an error of **PRP Offset Invalid**."

**实现要点**：PRP2 作为 PRP List 指针时也须页对齐；PRP List 内所有条目页对齐；否则报 `PRP Offset Invalid`。

---

## 三、多 I/O 队列字段（原文 Figure 155/156，第 155 页，第 9305–9330 行）

**Create I/O Completion Queue（admin opcode 0x05）CDW10**：

> "**Queue Size (QSIZE)**: bits 31:16 … This is a **0's based value**."
> "**Queue Identifier (QID)**: bits 15:00 … This value **shall not exceed the value reported in the Number of Queues feature** … If the value specified is 0h, exceeds the Number of Queues reported, or corresponds to an identifier already in use, the controller should return an error of **Invalid Queue Identifier**."

**Create I/O Completion Queue CDW11（逐字引用）**：

> "**Interrupt Vector (IV)**: bits 31:16 … This field's value is transport specific and is described in the applicable NVMe Transport binding specification if required."
> "**Interrupts Enabled (IEN)**: bit 01. If set to '1', then interrupts are enabled for this Completion Queue."
> "**Physically Contiguous (PC)**: bit 00. If set to '1', then the Completion Queue is physically contiguous and PRP Entry 1 (PRP1) is the address of a contiguous physical buffer."

**这直接确认了缺口**：现有驱动 `cmd.cdw11 = NVME_CQ_PC | NVME_CQ_IEN;` 的 **IV（31:16）为 0**，即两个队列都指向向量 0，从未按队列区分。

**Create I/O Submission Queue CDW11**（现有代码已正确）：PC bit0、CQID bits 31:16。

---

## 四、初始化顺序（§3.5.2 第 109 页，原文第 6728–6740 行）

> "9. If the controller implements I/O queues, then the host should determine the number of I/O Submission Queues and I/O Completion Queues supported using the **Set Features command with the Number of Queues feature identifier**. After determining the number of I/O Queues, the **NVMe Transport specific interrupt registers (e.g. MSI and/or MSI-X registers) should be configured**;
> 10. … allocate the appropriate number of I/O Completion Queues … The I/O Completion Queues are allocated using the **Create I/O Completion Queue** command;
> 11. … allocate the appropriate number of I/O Submission Queues … using the **Create I/O Submission Queue** command;"

**实现顺序（必须遵守）**：Set Features(Number of Queues) → **配置 MSI-X** → Create CQ → Create SQ。

关键：**MSI-X 配置必须在创建队列之前**，这样 Create CQ 时才能给出有效 IV。

---

## 五、MSI-X 与中断语义

### 5.1 不得使用 INTMS/INTMC（第 3421–3423 行，逐字引用）

> "When using MSI-X, the interrupt mask table defined as part of MSI-X should be used to mask interrupts. **Host software shall not access this property when configured for MSI-X; any accesses when configured for MSI-X is undefined.**"

**实现要点**：走 MSI-X 时不碰 `INTMS`/`INTMC`，只用 MSI-X 表项的 Vector Control 掩码位。

### 5.2 中断与 CQ Head 门铃的契约（第 2190–2196 行，逐字引用）

> "If **MSI-X or multiple message MSI is in use**, then the **interrupt vector indicates the Completion Queue(s) with possible new command completions** for the host to process. … The host updates the **CQ Head doorbell** register to release completion queue entries to the controller and **to clear the associated interrupt**."

**实现要点（中断处理函数契约）**：

1. 该向量对应的队列有新完成
2. 逐个读 CQE（比对 phase tag）
3. 写 **CQ Head 门铃** —— **同时释放条目并清除中断**
4. 不发额外 EOI（LAPIC EOI 由架构层统一处理）

### 5.3 CAP.MQES 与队列深度（§3.3.3，现有代码已正确）

CAP.MQES 为 0 基，队列条目数 = MQES+1（实测 2047+1 = 2048）。AQA 与 Create SQ/CQ 的 QSIZE 均用「条目数 − 1」。

---

## 六、MDTS 最大传输尺寸（Identify Controller 字节 77，第 14615 行）

逐字引用：

> "**Maximum Data Transfer Size (MDTS)**: This field indicates the maximum data transfer size for a command that transfers data between host-accessible memory and the controller. The host should not submit a command that exceeds this maximum data transfer size. If a command is submitted that exceeds this transfer size, then the command is **aborted with a status code of Invalid Field in Command**. The value is **in units of the minimum memory page size (CAP.MPSMIN)** and is reported as **a power of two (2^n)**. A value of **0h indicates that there is no maximum data transfer size**."

**实现公式**：`max_bytes = (1 << MDTS) × (1 << (12 + CAP.MPSMIN))`；MDTS=0 时无限制。

**这是约束 PRP List 规模的硬上限**：单条命令的传输字节数不得超过 MDTS，否则被中止。

---

## 七、状态码（异常测试依据）

**来源：§4.1.3 Generic Command Status / Command Specific Status（第 6171 行附近）**

| 状态 | 值 | 类型 | Do Not Retry |
|---|---|---|---|
| **LBA Out of Range** | **0x80** | 命令特定（I/O Command Set） | Yes |
| Capacity Exceeded | 0x81 | 命令特定 | No |
| Namespace Not Ready | 0x82 | 命令特定 | 视情况 |
| Reservation Conflict | 0x83 | 命令特定 | No |
| Format In Progress | 0x84 | 命令特定 | — |
| Invalid Field in Command | 0x02 | 通用（Generic） | — |
| Invalid Opcode | 0x01 | 通用 | — |
| Invalid Namespace | 0x0B | 通用 | — |
| Data Transfer Error | 0x04 | 通用 | — |

**CQE status 字段位布局**（现有代码 `(status >> 1) & 0x7FFF` 已正确）：

- bit 0 = **P（Phase Tag）**
- bits 8:1 = **SC（Status Code）**
- bits 11:9 = **SCT（Status Code Type）**：0=通用，1=命令特定，2=媒体错误，7=厂商特定
- bits 15:14 = M / CRD

**实现要点**：`0x80`（LBA Out of Range）配合 SCT=1。驱动态判断必须区分 SC 与 SCT，不能只看 SC。

---

## 八、NVM 命令字段（Read 0x02 / Write 0x01 / Flush 0x0A）

现有代码已正确使用：

- **CDW10 bits 31:0** = SLBA（起始 LBA 低 32 位）
- **CDW11 bits 31:0** = SLBA 高 32 位
- **CDW12 bits 15:0** = **NLB（0 基，即块数 − 1）**
- **Flush 0x0A**：NSID 有效，无数据转移，PRP 字段不使用

现有代码 `cmd.cdw12 = (nblocks - 1u) & 0xFFFFu;` 正确体现 0 基。

---

## 九、Identify Namespace 字段（现有代码已正确）

| 字段 | 字节偏移 | 现有代码 | 核对结果 |
|---|---|---|---|
| NSZE（命名空间大小，块数） | 0 | `*(u64*)(id_ns + 0)` | 正确 |
| FLBAS（Formatted LBA Size） | 26 | `id_ns[26]` | 正确 |
| LBAF[flbas].LBADS | 128 + 4×(flbas&0xF) + 2 | `id_ns[128 + 4*(flbas&0x0F) + 2]` | 正确 |

**LBADS 的单位**：LBADS=9 表示 2^9 = 512 字节。现有代码用 `lbads != 9` 拒绝 4Kn，正确。

---

## 十、被查证推翻或修正的假设

本次查证**未推翻**任何既有实现（与 WP-10a 不同，那个包发现了三处位定义错误）。现有 NVMe 驱动的寄存器偏移、命令字段、门铃公式、队列创建顺序**全部与 NVMe 2.0a 一致**。

查证确认的**三个缺口**（这些都是「没做」而非「做错」）：

1. **PRP2 恒为 0**，传输被切成 4 KiB —— 违反 §4.1.2 的 PRP List 机制
2. **Create CQ 的 IV 字段为 0** —— 违反 Figure 156，多队列无法区分向量
3. **从未编程 MSI-X** —— 违反 §3.5.2 初始化顺序第 9 步

---

## 十一、查证结论

1. NVMe Base Specification 2.0a **全文 PDF 已获取**（5.0 MB，25,952 行文本），所有条文可回溯核对。
2. PRP List 的链式规则、PRP1/PRP2 三态判定、页对齐约束**逐字引用原文**，不是记忆。
3. 多队列的 IV 字段位置（CDW11 bits 31:16）与初始化顺序**有明确手册依据**。
4. MDTS 公式与状态码值（0x80 = LBA Out of Range）**有明确手册依据**。
5. 实现将严格遵循「Set Features → 配置 MSI-X → Create CQ → Create SQ」顺序。
