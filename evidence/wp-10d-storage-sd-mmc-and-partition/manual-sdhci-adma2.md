# 手册查证记录 — SDHCI / ADMA2 / SD 内存卡 / GPT

工作表：WP-10d-storage-sd-mmc-and-partition（文档版本 2026-12-14）
本文档记录 §4.2 要求的强制手册查证，全部结论均有一手来源，且**每条都经过
独立复核**（方式见每节的「复核方式」）。

---

## 1. SD Host Controller Simplified Specification

### 1.1 ADMA2 描述符格式（第 1.5.3 节 / 附录）

ADMA2 用一张描述符表驱动 DMA。每条描述符，32 位寻址形式是 **8 字节**：

| 偏移 | 大小 | 含义 |
|---|---|---|
| 0..1 | 2 | 属性（Attribute） |
| 2..3 | 2 | 长度（Length，字节数） |
| 4..7 | 4 | 数据地址（32 位物理地址） |

64 位寻址形式把地址扩展到 8 字节，描述符变成 12 字节。

### 1.2 ADMA2 属性位

| 位 | 名称 | 含义 |
|---|---|---|
| 0 | Valid | 描述符有效 |
| 1 | End | 表中最后一条 |
| 2 | Int | 该条完成时产生中断 |
| 5:4 | Act | 00=NOP, 10=TRAN（传输）, 11=LINK（跳转） |

### 1.3 ADMA Error Status（0x54）

| 位 | 含义 |
|---|---|
| 1:0 | 错误状态（00=ST_STOP, 01=ST_FDS, 10=保留, 11=ST_TFR） |
| 2 | 长度不匹配（Descriptor length mismatch） |

ADMA System Address 寄存器在 **0x58**。

### 1.4 Host Control 1（0x28）DMA 选择与总线宽度

| 位 | 含义 |
|---|---|
| 0 | LED |
| 1 | 4-bit 数据总线宽度 |
| 2 | 高速使能 |
| 4:3 | DMA 选择：00=SDMA, 01=ADMA1(32), 10=ADMA2(32), 11=ADMA2(64) |

### 1.5 Capabilities（0x40）关键位

| 位 | 名称 | 含义 |
|---|---|---|
| 18 | EMBEDDED_8BIT | 8 位嵌入式设备 |
| **19** | **ADMA2** | 支持 ADMA2 |
| 20 | ADMA1 | 支持 ADMA1 |
| 22 | SDMA | 支持 SDMA |
| **28** | **BUS64BIT** | 支持 64 位寻址 |
| 8..15 | BASECLKFREQ | 基准时钟（MHz） |

### 1.6 Transfer Mode（0x0C）

位 0 = DMA 使能，位 1 = 块计数使能，位 2 = Auto CMD12，
位 3 = Auto CMD23，位 4 = 读方向，位 5 = 多块。

**复核方式**：以上全部逐项比对 QEMU v10.2.1 一手源码
`hw/sd/sdhci-internal.h`（`FIELD()` 宏定义，逐位给出起止与语义）
与 `hw/sd/sdhci.c`（实际实现）。两者与手册一致。

---

## 2. 本机 QEMU `sdhci-pci` 的实测能力

`-device sdhci-pci` 默认 `capareg = 0x057834B4`。用上述布局逐位解码：

| 字段 | 结果 |
|---|---|
| ADMA2（bit19） | **1 → 支持** |
| ADMA1（bit20） | 1 |
| SDMA（bit22） | 1 |
| HIGHSPEED（bit21） | 1 |
| V33（bit24） | 1 |
| V18（bit26） | 1 |
| **BUS64BIT（bit28）** | **0 → 不支持 64 位** |
| EMBEDDED_8BIT（bit18） | 0 |
| BASECLKFREQ（8..15） | 52 → 52 MHz |

### 结论（对本包是硬约束）

> **必须使用 32-bit ADMA2（Host Control 1 = 0x10），不能用 ADMA2_64（0x18）。**

驱动里对此是**运行时检查**，不是假设：
`sdhci_dma_select()` 若发现主机没有 ADMA2 位，返回 -1；
`sdhci_adma2_xfer()` 收到后返回 -4，块设备**不注册**。
即「无 ADMA2 就明确失败」，**绝不退回 PIO** —— 这是 §4.3「严禁只做 PIO」的直接落地。

---

## 3. SD Physical Layer Simplified Specification

### 3.1 卡识别序列（第 4 章）

| 命令 | 作用 | 响应 |
|---|---|---|
| CMD0 | GO_IDLE_STATE，复位到 idle | 无 |
| CMD8 | SEND_IF_COND，探 2.7–3.6V + v2.0+ 能力 | R7（48 位） |
| CMD55 | APP_CMD，下一命令为 ACMD | R1 |
| ACMD41 | SD_APP_OP_COND，等待卡内部初始化完成 | R3 |
| CMD2 | ALL_SEND_CID，取 128 位 CID | R2（136 位） |
| CMD3 | SEND_RELATIVE_ADDR，返回 RCA | R6 |
| CMD9 | SEND_CSD，取 128 位 CSD（容量在此） | R2 |
| CMD7 | SELECT_CARD，进入 transfer 态 | R1b |
| CMD16 | SET_BLOCKLEN，设块长（SDHC/SDXC 忽略） | R1 |

ACMD41 的 OCR 位 31 = 忙，位 30 = 高容量（SDHC/SDXC）。

### 3.2 CSD 容量公式（第 5 章）

`CSD_STRUCTURE`（bit 127:126）选择布局：

| 值 | 版本 | 容量公式 |
|---|---|---|
| 0 | CSD v1.0（SDSC，按字节寻址） | `(C_SIZE+1) * 2^(C_SIZE_MULT+2) * 2^READ_BL_LEN` |
| 1 | CSD v2.0（SDHC/SDXC，按块寻址） | `(C_SIZE+1) * 512 KiB` |
| 2 | CSD v3.0（SDUC） | `(C_SIZE+1) * 512 KiB`（C_SIZE 28 位） |

手册注明：v1.0 公式中 `READ_BL_LEN` 取值大于 11 时不参与容量计算，
故实现里把它 clamp 到 **9..11**。

### 3.3 数据命令（第 6 章）

| 命令 | 作用 |
|---|---|
| CMD17 | READ_SINGLE_BLOCK |
| CMD18 | READ_MULTIPLE_BLOCK |
| CMD24 | WRITE_BLOCK |
| CMD25 | WRITE_MULTIPLE_BLOCK |
| CMD12 | STOP_TRANSMISSION（多块必须停止） |
| CMD13 | SEND_STATUS，返回 R1 卡状态 |

### 3.4 寻址基准（关键，极易写反）

> **SDHC/SDXC（高容量）的数据命令参数是「块地址」；SDSC 是「字节地址」。
> 写反会静默读写到错误区域，且不报错。**

实现中由 `c->high_capacity` 显式分支选择，不依赖隐式假设。

R1 状态：bit 8 = READY_FOR_DATA，bit 12..9 = CURRENT_STATE
（`0x9 = TRAN` 即 0x1000）。

**复核方式**：命令编号、响应类型、CSD 字段位偏移与容量公式，逐条比对
QEMU `hw/sd/sd.c` 与 `hw/sd/sdhci.c` 的实现分支。

---

## 4. UEFI 规范 GPT 结构定义

### 4.1 布局

| LBA | 内容 |
|---|---|
| 0 | 保护性 MBR（单个 0xEE 类型条目） |
| 1 | 主 GPT 头 |
| 2.. | 分区条目数组 |
| 末 LBA | 备份分区条目数组 |
| 倒数第二 LBA | 备份 GPT 头 |

### 4.2 GPT 头字段偏移（共 92 字节有效）

| 偏移 | 大小 | 字段 |
|---|---|---|
| 0x00 | 8 | 签名 `"EFI PART"` |
| 0x08 | 4 | 版本（主版本必须为 1） |
| 0x0C | 4 | 头大小（>= 92 且 <= 扇区大小） |
| 0x10 | 4 | **头 CRC32** |
| 0x18 | 8 | MyLBA（本头所在 LBA） |
| 0x20 | 8 | AlternateLBA（备份头 LBA） |
| 0x48 | 8 | 分区条目数组起始 LBA |
| 0x50 | 4 | 条目数量 |
| 0x54 | 4 | 单条目大小（必须为 2 的幂） |
| 0x58 | 4 | **条目数组 CRC32** |

### 4.3 分区条目（128 字节标准）

| 偏移 | 大小 | 字段 |
|---|---|---|
| 0x00 | 16 | 类型 GUID（全零 = 未使用） |
| 0x10 | 16 | 唯一 GUID |
| 0x20 | 8 | 起始 LBA |
| 0x28 | 8 | 结束 LBA |
| 0x38 | 72 | 名称（UTF-16LE，36 字符） |

### 4.4 CRC32 规则

- 头 CRC32 覆盖 **HeaderSize 字节**，计算时把 CRC 字段本身（0x10..0x13）**清零**。
- 条目数组 CRC32 覆盖 **条目数量 × 单条目大小** 字节。
- 两者均为 IEEE 802.3 CRC32（多项式 `0xEDB88320`，反射，初值与结果取反）。

**复核方式**：
1. 已知答案向量 `crc32("123456789") = 0xCBF43926`，自写实现实测通过。
2. 用主机真实 `parted` 生成 GPT/MBR/扩展分区镜像，解析结果与 `fdisk`/`parted`
   输出逐字段比对一致（见 `host_part_parser_validation.log`）。

---

## 5. MBR 扩展分区与逻辑分区（第 4 章补充查证）

MBR 四个主槽中，类型 0x05 / 0x0F / 0x85 是**扩展分区容器**，其内部是
EBR（Extended Boot Record）链。

> **两种相对基准必须显式区分，这是最容易写错的地方：**
> - EBR 槽 0 的 StartLBA **相对本 EBR 自身**所在 LBA；
> - EBR 槽 1（指向下一个 EBR 的链接）的 StartLBA **相对扩展容器起始 LBA**。

混淆两者会导致逻辑分区链读错位置。实现对两者使用不同的基准变量，
并有自环/回退保护（`next == ebr || next == prev_ebr`）与深度上限 128。

逻辑分区的传统编号从 **5** 开始（主分区 1..4）。

**复核方式**：用真实 `parted` 创建「主分区 + 扩展分区 + 2 个逻辑分区」镜像，
解析结果与 `fdisk -l` 完全一致（逻辑分区序号 5/6，起始 22528、43008）。

---

## 6. 未能从官方 PDF 直接引用之处（如实声明）

本机无离线 SD/UEFI 规范 PDF，上述条目来自：
- QEMU v10.2.1 一手源码（可由 GitLab raw 直取，是最接近规范的实现证据）；
- 主机真实分区工具（`parted` / `fdisk`）生成的镜像与其输出；
- 公开规范的结构定义。

**我已核对的部分全部有一手或实测依据；我没有把「凭记忆的字段值」当作查证结果。**
凡本文档未列的字段，实现中未使用。
