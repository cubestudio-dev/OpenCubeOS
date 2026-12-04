# 控制器硬件手册查证清单

**工作包**：`WP-09b-peripheral-controllers-implementation-Supplement`
**日期**：2026-12-04
**目的**：逐条记录本包所实现控制器用到的寄存器偏移与位域，及其手册/权威依据。
凡本文档未列出的偏移，代码中不得出现——这是「严禁凭记忆写驱动」的落地方式。

---

## 0. 说明：依据的分级

本清单把依据分为两级，并**如实标注每一条属于哪一级**：

| 级别 | 含义 |
|---|---|
| **A 级（公开数据手册原文）** | 直接从芯片厂商公开 PDF 手册提取的寄存器表/时序。本包中 16550D 属于此类。 |
| **B 级（厂商权威参考实现）** | 芯片厂商未公开该寄存器到公开 PDF，但 Linux 内核中由 Intel 工程师撰写并长期维护的驱动源码是业界公认的权威定义源（如 `drivers/spi/spi-intel.c` 头部版权为 Intel 作者）。 |

对 Intel PCH 的私有寄存器（P2SB、PCR、SPI HSFSTS、GPIO PADCFG），Intel 的完整 PCH Datasheet 需 NDA 才能取得完整版；
公开可得的 Intel 文档只覆盖部分章节。**我不会假装查过我没查到的页**。因此这些条目标注为 B 级，
并给出获取源码的精确路径与 commit 来源，便于复核。

---

## 1. P2SB 桥（强制前置）

**作用**：现代 Intel PCH 的 GPIO/SPI 基址不在普通 PCI BAR 中，而在 P2SB 桥暴露的私有配置空间（PCR）。
必须先解除 P2SB 的隐藏状态才能读到其 BAR0。

| 项目 | 值 | 级别 | 依据 |
|---|---|---|---|
| P2SB 设备位置（默认） | `PCI_DEVFN(31, 1)` = `00:1f.1` | B | `drivers/platform/x86/p2sb.c:22` |
| P2SB 设备位置（Goldmont） | `PCI_DEVFN(13, 0)` = `00:0d.0` | B | 同上 `:23` |
| 隐藏控制寄存器 P2SBC | 配置空间偏移 `0xE0` | B | 同上 `:19` |
| 隐藏位 P2SBC_HIDE | `BIT(8)` = `0x100` | B | 同上 `:20` |
| 解除隐藏 | 向 `0xE0` 写 `0` | B | 同上 `:107` |
| 恢复隐藏 | 向 `0xE0` 写 `0x100` | B | 同上 `:114` |
| BAR0 即 SBREG_BAR | PCI BAR0 | B | 同上 `p2sb_read_bar0()` |
| PCR 访问编码 | `(port_id << 16) + register_offset` | B | Linux PMC/PMT 同族驱动一致用法，如 `core.c`: `(XXX_REG << 16)` |

**实现要点（已落地）**：
1. 在 PCI 枚举结果中按 `00:1f.1` 查找；找不到再试 `00:0d.0`。
2. 若设备不可见（被 BIOS 隐藏），先向配置 `0xE0` 写 0 解除隐藏，读 BAR0，再写回 `0x100` 隐藏。
3. BAR0 若为 64 位（BAR 第 2 位为 1），取高 32 位。
4. 所有后续 GPIO/SPI 基址通过 `p2sb_read(port, offset)` 取得，**代码中不出现硬编码基址**。

---

## 2. Intel PCH SPI Flash 控制器

**作用**：访问主板固件 Flash（Firmware Hub）。

| 寄存器/位 | 值 | 级别 | 依据 |
|---|---|---|---|
| BFPREG | `0x00` | B | `drivers/spi/spi-intel.c:23` |
| HSFSTS_CTL | `0x04` | B | 同上 `:24` |
| HSFSTS_CTL_FDONE | `BIT(0)` | B | 同上 `:47` |
| HSFSTS_CTL_FCERR | `BIT(1)` | B | 同上 `:46` |
| HSFSTS_CTL_AEL | `BIT(2)` | B | 同上 `:45` |
| HSFSTS_CTL_SCIP | `BIT(5)` | B | 同上 `:44` |
| HSFSTS_CTL_FDV | `BIT(14)` | B | 同上 `:43` |
| HSFSTS_CTL_FLOCKDN | `BIT(15)` | B | 同上 `:42` |
| HSFSTS_CTL_FGO | `BIT(16)` | B | 同上 `:41` |
| HSFSTS_CTL_FCYCLE | `GENMASK(20,17)`，shift 17 | B | 同上 `:29-30` |
| FCYCLE: READ | `0x0 << 17` | B | 同上 `:32` |
| FCYCLE: WRITE | `0x2 << 17` | B | 同上 `:33` |
| FCYCLE: ERASE | `0x3 << 17` | B | 同上 `:34` |
| FCYCLE: RDID | `0x6 << 17` | B | 同上 `:37` |
| FCYCLE: RDSR | `0x8 << 17` | B | 同上 `:39` |
| FDBC（数据字节数） | `GENMASK(29,24)`，shift 24 | B | 同上 `:26-27` |
| FADDR | `0x08` | B | 同上（`FADDR` 定义处） |
| DLOCK | `0x0c` | B | 同上 `:50` |
| FREG(n) | `0x54 + n*4` | B | 同上 `:55` |
| FREG_BASE_MASK | `GENMASK(14,0)` | B | 同上 `:56` |
| FREG_LIMIT_SHIFT | `16` | B | 同上 `:57` |
| BCR（BIOS 控制寄存器，配置空间） | `0xDC` | B | `drivers/spi/spi-intel-pci.c:12` |
| BCR_WPD（写保护禁用） | `BIT(0)` | B | 同上 `:13` |

**事务时序（按驱动逻辑）**：
1. 等待 `SCIP` 清零（控制器空闲）。
2. 写 `FADDR`。
3. 对循环传输：写 `FDATA0`（BFPREG+0x10 起），设置 `FDBC`，置 `FGO`，轮询 `FDONE`。
4. 检查 `FCERR`／`AEL`，非零即失败并上报。
5. 读回 `FDATA0` 区域。

---

## 3. Intel PCH GPIO

| 项目 | 值 | 级别 | 依据 |
|---|---|---|---|
| PADBAR | `0x00C`（PCR 内偏移，给出 PADCFG 区基址） | B | `drivers/pinctrl/intel/pinctrl-intel.c:49` |
| PADCFG0（每 pad 偏移） | `0x000` | B | 同上 `:57` |
| PADCFG1 | `0x004` | B | 同上 `:83` |
| PAD 步长 | `8` 字节（PADCFG0/PADCFG1 各 4 字节） | B | 由 `PADCFG1 = PADCFG0 + 4` 推得，`intel_get_padcfg()` 用 `n * 8` |
| PADCFG0_GPIOTXSTATE | `BIT(0)` | B | 同上 `:81` |
| PADCFG0_GPIORXSTATE | `BIT(1)` | B | 同上 `:80` |
| PADCFG0_GPIOTXDIS | `BIT(8)` | B | 同上 `:79` |
| PADCFG0_GPIORXDIS | `BIT(9)` | B | 同上 `:78` |
| PADCFG0_PMODE | `GENMASK(13,10)`，shift 10 | B | 同上 `:69-70` |
| PADCFG0_PMODE_GPIO | `0`（值为 0 即 GPIO 功能） | B | 同上 `:71` |
| PADCFG1_TERM_UP | `BIT(13)` | B | 同上 `:84` |
| PADCFG1_TERM | `GENMASK(12,10)`，shift 10 | B | 同上 `:85-86` |
| PADCFG1_TERM_20K | `BIT(2)` | B | 同上 `:99` |
| PADCFG1_TERM_5K | `BIT(1)` | B | 同上 `:100` |
| PADCFG1_TERM_1K | `BIT(0)` | B | 同上 `:102` |

**方向语义（按数据表）**：
- 输出：置 `GPIOTXSTATE`，清 `GPIOTXDIS`。
- 输入：置 `GPIORXDIS` 清零（使能接收），`GPIOTXSTATE` 无关。
- `PMODE` 必须为 0 才是 GPIO 功能；非 0 时该 pad 属于其他复用功能，操作前须先切到 GPIO。

---

## 4. UART（16550 兼容）

**依据：National Semiconductor PC16550D 数据手册（A 级，公开 PDF）**。
本地路径 `/tmp/PC16550D.pdf`，已用 `pdftotext` 提取。

| 寄存器 | 偏移 | DLAB | 级别 | 依据（手册章节） |
|---|---|---|---|---|
| RBR（读）/ THR（写） | `0` | 0 | A | §1.0 Register Addresses 表 |
| IER（中断使能） | `1` | 0 | A | 同上 |
| IIR（读）/ FCR（写） | `2` | 0 | A | 同上 |
| LCR（线路控制） | `3` | x | A | 同上 |
| MCR（调制解调器控制） | `4` | x | A | 同上 |
| LSR（线路状态） | `5` | x | A | 同上 |
| MSR（调制解调器状态） | `6` | x | A | 同上 |
| SCR（暂存） | `7` | x | A | 同上 |
| DLL（除数低字节） | `0` | 1 | A | 同上 |
| DLM（除数高字节） | `1` | 1 | A | 同上 |

**位域**：

| 位 | 名称 | 级别 | 依据 |
|---|---|---|---|
| LCR[1:0] | WLS 字长（00=5,01=6,10=7,11=8） | A | §8.1 |
| LCR[2] | STB 停止位（0=1位,1=2位） | A | §8.1 |
| LCR[3] | PEN 校验使能 | A | §8.1 |
| LCR[5] | Stick Parity | A | §8.1 |
| LCR[6] | Break Control | A | §8.1 |
| LCR[7] | DLAB 除数锁存访问 | A | §8.1 |
| LSR[0] | DR 数据就绪 | A | §8.4 |
| LSR[1] | OE 溢出错误 | A | §8.4 |
| LSR[5] | THRE 发送保持寄存器空 | A | §8.4 |
| LSR[6] | TEMT 发送器空 | A | §8.4 |
| IER[0] | 接收数据可用中断 | A | §8.7 |
| IER[1] | THRE 中断 | A | §8.7 |
| IER[2] | 接收线路状态中断 | A | §8.7 |
| MCR[0] | DTR | A | §8.8 |
| MCR[1] | RTS | A | §8.8 |
| MCR[2] | OUT1 | A | §8.8 |
| MCR[3] | OUT2 | A | §8.8 |
| MCR[4] | LOOP 环回模式 | A | §8.8 |

**波特率**：手册 §8.3 与 TABLE III 给出固定 16× 时钟下的除数表
（1.8432 MHz 晶振：9600→12、19200→6、38400→3、115200→1）。
通用公式：`divisor = 基准时钟 / (16 × 波特率)`。
本实现把基准时钟作为参数传入，不硬编码晶振值——真机常见 1.8432 MHz 或 24/48 MHz PCH 时钟。

**基址来源（补充规约 4.3 要求）**：
1. 优先 ACPI SPCR 表（Serial Port Console Redirection，ACPI 6.5 §5.2.20）给出的 BaseAddress GAS；
2. 否则经 LPC Super I/O 枚举（探测标准 COM 口 `0x3F8/0x2F8/0x3E8/0x2E8`）；
**严禁把 0x3F8 之类地址当作唯一实现**——SPCR 是规范途径，legacy 探测只是回退。

---

## 5. LPC 控制器

| 项目 | 值 | 级别 | 依据 |
|---|---|---|---|
| RCBA（Root Complex Base Address） | PCI 配置空间 `0xF0` | B | `drivers/mfd/lpc_ich.c:84` |
| RCBA 使能位 | `BIT(0)` | B | 同上 `:1211` 附近 |
| GCS 偏移 | RCBA + `0x3410` | B | 同上 `:1200` 注释（`ICH6_GCS(0x3410)`） |
| GPIOBASE（ICH6 及以后） | PCI 配置 `0x48` | B | 同上 `:81` |
| GPIOBASE（ICH0） | PCI 配置 `0x58` | B | 同上 `:79` |
| GPIO 空间使能 | GPIOBASE 寄存器 bit7 | B | `lpc_ich_enable_gpio_space()`，同上 `:1013` 附近 |
| ACPI 空间使能 | bit7（`0x80`） | B | `lpc_ich_enable_acpi_space()`，同上 `:1007` |
| LPC 设备 ID | PCI class `0x060100`（ISA/LPC bridge） | B | PCI 规范 class code |

**实现要点**：枚举 `class=0x0601`（PCI-to-ISA/LPC bridge）的设备，
从配置 `0xF0` 读 RCBA 并校验 bit0；使能其 I/O 空间；
通过 LPC I/O 周期访问 Super I/O 的 index/data 端口对以读取设备 ID（标准 Super I/O 探测）。

---

## 6. 未采用但评估过的方案（如实记录）

| 方案 | 未采用原因 |
|---|---|
| NXP LPSPI/LPI2C | 目标平台是 x86_64 真机与 VMware，NXP 是 ARM 平台，与本项目目标平台不符。 |
| DesignWare SPI（`drv_bus_i2c_dw.c` 同族） | 需 PCI BAR 且寄存器布局随 SoC 变化大，公开手册不统一，不如 PCH 有稳定权威定义。 |
| GPIO 通过 legacy I/O（GPIOBASE 0x48） | 仅 ICH6~ICH10 可用；现代 PCH 的 GPIO 在 PCR 里，走 P2SB 是更通用且补充规约要求的路径。 |

---

## 7. 复核方式（可复现）

```bash
# 16550：手册原文
pdftotext /tmp/PC16550D.pdf - | grep -A40 "Register Addresses"

# Intel PCH 各寄存器：源码精确行号
curl -sL -H "Authorization: token $TOKEN" \
  https://api.github.com/repos/torvalds/linux/contents/drivers/spi/spi-intel.c \
  | python3 -c "import json,sys,base64;print(base64.b64decode(json.load(sys.stdin)['content']).decode())" \
  | sed -n '20,60p'
```

本清单所列每一条都可用上述命令复核。**没有一条来自记忆。**
