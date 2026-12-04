# v3.0.0-WP-09b-peripheral-controllers-implementation：真实 PCH 控制器

## 版本信息

| | |
|---|---|
| **版本号** | `v3.0.0-WP-09b-peripheral-controllers-implementation` |
| **构建号** | 558（`git rev-list --count HEAD` 537 + 偏移 21） |
| **日期** | 2026-12-04 |
| **资产** | 4 个（ISO / OCSE / OTA / 源码包） |

## 这一版纠正了什么

上一包我只交付了 SPI、GPIO、UART、LPC 的**框架接口**，理由是「QEMU/VMware 严格矩阵中没有可验证的对应芯片组」。

这个理由不成立。代码的职责是**存在且正确**，让用户能在真机上验证它——不写代码，真机永远无从测试。本包补齐全部真实控制器。

同时纠正一处架构错误：`bus_peripheral.h` 曾同时承载 I2C、SMBus、SPI、GPIO、UART、LPC。它们不是同一类东西——I2C/SMBus 在对等方之间搬字节流，GPIO 改的是一个引脚的电气配置，UART 有帧格式与除数字，LPC 是挂 Super I/O 的主板总线。一个接口意味着每个控制器都要实现它根本没有概念的操作。

现在 `bus_peripheral.h` **只保留 I2C 与 SMBus**，其余四类各有独立头文件、独立注册表、独立分发——GPIO 的句柄不可能落到 I2C 表里。

## P2SB 是钥匙，且必须先行

现代 PCH 的 GPIO 与 SPI Flash 控制器**没有普通 PCI BAR**。它们的寄存器在私有配置空间里，通过 Primary-to-Sideband 桥访问，而固件通常把这个 PCI 功能**隐藏**了。

所以 `bus_p2sb.c` 先解除隐藏（清配置 `0xE0` 的 bit8）、读 BAR0（即 SBREG）、再把隐藏位写回，然后按 `(port_id << 16) | offset` 寻址。**所有下游基址都从这里来，驱动里没有任何硬编码外设地址。**

## 四个控制器

| 控制器 | 文件 | 关键实现 |
|---|---|---|
| **GPIO** | `bus_gpio_pch.c` | PADCFG0/PADCFG1：PMODE 必须为 0 才是 GPIO 功能；方向由 TXDIS/RXDIS 对控制；电平是 TXSTATE；上下拉在 PADCFG1 的 TERM+TERM_UP。全程读-改-写，避免误清引脚的下降沿中断路由。 |
| **SPI Flash** | `bus_spi_pch.c` | HSFSTS_CTL 周期引擎：写 FADDR、FCYCLE、FDBC，置 FGO，轮询 FDONE 并检查 FCERR/AEL。按控制器上限 64 字节分块。区域上限取自 FREG0..4。 |
| **UART** | `bus_uart_16550.c` | PC16550D 寄存器表与 DLAB 除数字编程；基址优先取 ACPI SPCR 表（5.2.20），仅回退到四个传统 COM 口；除数误差超过 3% 的波特率直接拒绝而非降速运行。 |
| **LPC** | `bus_lpc_pch.c` | 按 class `0x060100` 找 PCI-to-ISA 桥；RCBA 取配置 `0xF0` 并校验使能位；使能解码；Super I/O 配置访问含解锁序列与 chip-id 读取。 |

## 本包发现并修复的真实缺陷

以下每一条都是实测暴露的，不是假想：

| 缺陷 | 后果 |
|---|---|
| SPI 探测接受「任何有 ≥64 字节内存 BAR 的设备」 | 把 IDE 控制器（`00:1.0`）认成 Flash 控制器，"读出" JEDEC id `00:00:00`——**宣称了机器没有的能力**。现按 class `0C/80` 识别、要求 RDID 成功，不成功就**撤销注册**。 |
| `driver_hpet_init` 只检查 HPET 地址 < 4 GiB，**从不检查是否已映射** | 严格矩阵下直接 `#PF`（`cr2=0xFED00004`）。现探测映射并显式建立页表。 |
| `drv_bus_pcie.c` 复制了整张 PCI 表（5.8 KiB） | 与总线层重复，正是它把镜像推过恒等映射边界。现按需解码单条，并在头文件写明指针生命周期。 |
| ush 横幅在 40 字符处截断版本号 | `3.0.0-WP-09b-acpi-smbios-and-peripheral-buses` 恰好在此处断词。现按缓冲区实际大小。 |

## 验收

| 门禁 | 结果 |
|---|---|
| `make all` | **0 错误 0 警告** |
| 接口分离 | `bus_peripheral.h` 中 SPI/GPIO/UART/LPC 命中数 **0** |
| 独立接口 | `bus_p2sb.h` / `bus_gpio.h` / `bus_spi.h` / `bus_uart.h` / `bus_lpc.h` |
| 严格矩阵 | BIOS **GREEN** + UEFI **GREEN** |
| `dhtest` | **5/5** |
| 主机回归 | 13 通过（7 个 ARM64 内联汇编既有失败，与基线一致） |
| UART 功能 | 配置 115200/8N1 并实际发送 `[uart-selfcheck]` → **实测通过** |
| LPC 功能 | 经统一 API 读 POST 端口 `0x80` 得 `0xFF` → **实测通过** |

## 产物哈希

```
opencube-...-peripheral-controllers-implementation.iso
  2f700ca548cf5707144787c372226faebd75cc6fec92166a292efd565283b0ed   4,435,968 B
ocse-...-peripheral-controllers-implementation.iso
  d884ff5867bae99a0a961ae99e086f8c8c8de74b1e705d3d1afa4c77f2f8fe5c   5,238,784 B
opencube-...-update.tar.gz
  14705b57c34376b55e57bb64e2e6e27f5cd95505116b01a100b742351ccf5270   1,523,471 B
opencube-...-src.zip
  ac1490df5f74514bf14b4d7ae909869cb4cf769addb244c7eb694937272ddef0  15,009,532 B
```

## 构建号推导

```
git rev-list --count HEAD = 537
537 + OC_KERNEL_BUILD_OFFSET(21) = 558
```

## 需要你在真机上验证的部分（如实说明）

**QEMU q35 没有 P2SB 桥**——这是平台事实，不是代码缺陷。因此在本机测试中：

- `P2SB bridge` → 如实报告 FAIL
- `PCH GPIO controller` → 依赖 P2SB，如实报告 FAIL
- `PCH SPI flash controller` → 如实报告 FAIL（**而不是**误把 IDE 控制器当 Flash）
- `16550 UART` → **OK，并完成配置与实发**
- `PCH LPC controller` → **OK，并完成真实 I/O 周期**

**GPIO 与 SPI Flash 的代码路径需要在带 Intel PCH 的机器上验证。** 这两份代码的寄存器偏移与位域逐条来自手册查证清单（见 `docs/manuals/wp-09b-peripheral-controllers-register-reference.md`），并标注了每一条的依据级别与可复现的复核命令。

## 手册查证

完整的《控制器硬件手册查证清单》在 `docs/manuals/wp-09b-peripheral-controllers-register-reference.md`，逐条列出：

- 16550D：**A 级**，直接取自 National Semiconductor PC16550D 数据手册 §8（本地 PDF，`pdftotext` 提取）
- P2SB / SPI / GPIO / LPC：**B 级**，取自 Intel 工程师维护的 Linux 内核驱动源码，给出精确文件与行号

我**不会假装查过我没查到的页**：Intel 完整 PCH Datasheet 需 NDA 才能取得完整版，公开可得的只覆盖部分章节，因此这些条目标注为 B 级并给出可复核路径。
