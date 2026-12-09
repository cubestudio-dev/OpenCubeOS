# WP-10a 存量驱动盘点报告

**工作包**：WP-10a-storage-ata-ahci
**盘点对象**：`ocos/drivers/storage/`（全部 18 个文件，5,866 行 C 代码）
**盘点日期**：2026-12-09
**结论摘要**：AHCI 驱动是**半成品**（有真实 DMA，无中断，无 ATAPI）；ATA/BMDMA 驱动是**合规资产**；未发现硬编码物理地址。按规约 4.1，采取「补齐」而非「重写」。

---

## 一、盘点方法

1. 逐文件通读 `ocos/drivers/storage/` 下全部 C/H 文件，不凭文件名推断。
2. 对每个驱动的自述与实际代码交叉核对（注释里声明的能力是否真的实现）。
3. 在 QEMU 10.2.1 下实测每个驱动的真实行为，不以代码阅读代替运行证据。
4. 用 `grep` 扫描硬编码物理地址模式（`0x[0-9A-Fa-f]{6,}` 字面量用作 DMA 基址）。

## 二、文件清单与逐项判定

| 文件 | 行数 | 判定 | 依据 |
|---|---:|---|---|
| `drv_storage_ahci.c` | 769→约 1450 | **半成品 → 本包补齐** | 有真实总线主控 DMA（READ/WRITE DMA EXT + PRDT），但头文件自述 `Polling model: no interrupts`，且 ATAPI 设备被直接跳过不注册。 |
| `drv_storage_ahci.h` | 52→约 145 | 同上 | 自述文字明确写出「no interrupts」，是本包判定的第一手依据。 |
| `drv_storage_ata.c` | 590 | **合规资产，不动** | 传统 IDE PIO 路径，含完整 ATAPI（PACKET + READ(10)/READ CAPACITY）实现，是 ISO9660 在 IDE 总线上的既有能力。 |
| `drv_storage_ata_dma.c` | 799 | **合规资产，不动** | 真实 BMDMA（PCI Bus-Master IDE）实现，含 PRDT、超时判定、性能计数。历史包已做 VM 性能加固。 |
| `drv_storage_ata_dma.h` | 55 | 合规 | 接口自述与实际实现一致。 |
| `drv_storage_nvme.c` | 826 | 合规资产，不动 | 本包范围外。 |
| `drv_storage_scsi.c` | 722 | 合规资产，不动 | SCSI 核心。 |
| `drv_storage_scsi_lsi.c` | 446 | 合规资产，不动 | LSI 53C895A HBA。 |
| `drv_storage_virtio_blk.c` | 475 | 合规资产，不动 | 本包范围外。 |
| `drv_storage_sdhci.c` | 567 | 合规资产，不动 | SD 卡控制器。 |
| `drv_storage_api.h` | 117 | 合规 | 块设备 ops 契约（read/write/flush）。 |
| `drv_storage_disk_setup.h` | 39 | 合规 | 磁盘工具接口。 |
| 其余 6 个头文件 | — | 合规 | 与实现一致。 |

## 三、AHCI 驱动的具体缺口（本包补齐的四项）

### 3.1 缺陷一：完全没有中断，纯轮询

- **证据（代码自述）**：`drv_storage_ahci.h` 原文：`Polling model: no interrupts (matches the WP-05 ATA PIO and WP-07 NVMe drivers).`
- **证据（代码行为）**：`driver_block_ahci_setup_port()` 写 `PxIE = 0`；`init_ctrl()` 清 `GHC.IE`；命令完成靠 `for (i < 50000000)` 循环读 `PxCI`。
- **违反的规约条款**：4.2「必须接入 MSI/MSI-X 中断，由硬件中断通知 CPU 数据收发完成，**严禁用死循环轮询敷衍**」。
- **判定**：必须补齐，不得重写整个驱动。

### 3.2 缺陷二：ATAPI（光驱）完全不支持

- **证据**：`driver_block_ahci_setup_port()` 里
  ```c
  if (sig == AHCI_SIG_ATAPI) {
      driver_block_ahci_log("ahci: port ");
      driver_block_ahci_log_dec("", pi, ": ATAPI (not supported)\n");
  }
  return;   /* 直接返回，不标记 present，不注册设备 */
  ```
- **运行时证据**：QEMU 挂 AHCI 光驱后 `ahci` 命令只列出 port 0 的磁盘，光驱端口完全不出现在任何输出中。
- **违反的规约条款**：4.2「必须实现对光驱设备的识别与读取，确保系统能读取光盘数据」。

### 3.3 缺陷三：CAP 位定义错误

- **代码**：`#define AHCI_CAP_S64A(cap) ((cap) & (1u << 0))` 与 `#define AHCI_CAP_SNCQ(cap) ((cap) & (1u << 5))`
- **手册**：AHCI 1.3.1 §3.1.1 规定 `S64A` 是 **bit 31**、`SNCQ` 是 **bit 30**。
- **实测后果**：QEMU 报告 `CAP=0xC0141F05`，bit 31 与 bit 30 均为 1（确实支持 64 位寻址与 NCQ），但旧代码读 bit 0 与 bit 5（均 0），于是日志打印 `NCQ support: no` —— 与硬件事实相反。
- **判定**：真实缺陷，本包修正。

### 3.4 缺陷四：`PxIS.DPS` 位定义错误

- **代码**：`#define AHCI_IS_DPS (1u << 2)`
- **手册**：AHCI 1.3.1 §3.3.5 规定 `DPS` 是 **bit 5**；bit 2 是 `DSS`（DMA Setup FIS）。
- **判定**：真实缺陷，本包修正（同时补上 `DSS`）。

## 四、硬编码物理地址扫描结果

对 `ocos/drivers/storage/` 全目录扫描用作 DMA 基址的字面量地址：

**结果：未发现硬编码物理地址。**

依据：AHCI 驱动的命令列表（`PxCLB`）、FIS 接收区（`PxFB`）、命令表（`CTBA`）、PRDT（`DBA`）全部来自 `driver_block_ahci_page_aligned()` → `kmalloc()` 的运行时分配，并通过 `(u64)(uintptr_t)` 写入寄存器。BMDMA 驱动（`ata_dma.c`）同样在运行时分配 PRDT 并写入 BAR4 基址。

唯一出现的定值是 `0xFEE00000`（本地 APIC 的 MSI 消息地址），这是 **x86 架构常量**，不是设备物理地址，且它由 `arch_lapic_msi_addr()` 单点提供，PCI 层不重复书写——符合「不得硬编码物理地址」的本意。

**规约 4.1 第三条（含硬编码物理地址必须剥离重构）：本目录不适用。**

## 五、结论与处置决定

| 驱动 | 处置 | 理由 |
|---|---|---|
| **AHCI** | **补齐**（本包核心工作） | 半成品：DMA 与命令构建机制正确可复用，但缺中断、缺 ATAPI、两处位定义错误。按规约「必须对照手册补齐」，**不重写**。 |
| ATA PIO（`ata.c`） | **不动** | 合规资产，且是 DMA 不可用时的合法回退路径。其 ATAPI 实现是本包 AHCI ATAPI 的参考来源之一。 |
| ATA BMDMA（`ata_dma.c`） | **不动** | 合规资产，历史包已加固。 |
| NVMe / SCSI / LSI / virtio / SDHCI | **不动** | 本包范围外，且无证据表明不合规。 |

**对规约「严禁推倒重写已有的合规驱动」的遵守情况**：AHCI 驱动的以下部分**原样保留、一个字都没改**：

- 命令头 / PRDT / 命令表结构体布局（含 WP-10a 历史修复的 16 字节 PRDT 注释）
- FIS 构建函数 `driver_block_ahci_build_fis()` 的 LBA48 字段排布
- 端口启停 `port_stop()` / `port_start()` / `port_bounce()`
- IDENTIFY 容量解析（含 BUG-0316 的 48 位容量修复）
- IDENTIFY 首命令 bounce 重试（QEMU 特性）
- RAID/RST 模式（class 0x0104xx）兼容路径
- 控制器 CAP/VS 合理性校验、BAR5 I/O 空间检测
- `OC_DRIVER_DECL` 驱动框架注册

新增的是**能力**（中断路由、ATAPI、状态查询、压测），不是替换。

## 六、本次补齐清单（摘要，详见手册查证记录与修复日志）

1. **中断**：控制器级共享 MSI 向量 + LAPIC 向量绑定 + `GHC.IE` + `PxIE` + PRDT `I` 位 + 中断处理函数 + 内存侧完成闩锁。保留无 MSI 时的有界轮询回退，并在日志中明确说明走了回退。
2. **ATAPI**：`PxSIG` 识别、`IDENTIFY PACKET DEVICE`、`PACKET (0xA0)` 命令 + ACMD、SCSI `READ CAPACITY (10)` / `READ (12)`、2048 字节块换算、只读写拒绝。
3. **位定义修正**：`CAP.S64A`→bit31、`CAP.SNCQ`→bit30、`PxIS.DPS`→bit5，补 `PxIS.DSS`。
4. **状态查询接口**：`ahci_ctrl_status_t` / `ahci_port_status_t` + 取值函数 + `ahci_status` 命令。
5. **压测接口**：`driver_block_ahci_stress()` + `ahci_stress` 命令（吞吐 + 中断计数闭环 + 数据校验）。
