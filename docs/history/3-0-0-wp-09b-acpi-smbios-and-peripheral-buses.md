---
title: "v3.0.0-WP-09b-acpi-smbios-and-peripheral-buses — 推倒重写的 ACPI 与真正可用的 AML 解释器"
---

# v3.0.0-WP-09b-acpi-smbios-and-peripheral-buses：推倒重写的 ACPI 与真正可用的 AML 解释器

## 版本信息

| | |
|---|---|
| **版本号** | `v3.0.0-WP-09b-acpi-smbios-and-peripheral-buses` |
| **构建号** | 556（`git rev-list --count HEAD` 535 + 偏移 21） |
| **日期** | 2026-12-04 |
| **发布** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-09b-acpi-smbios-and-peripheral-buses) |
| **资产** | 4 个（opencube ISO / OCSE 介质 / OTA 升级包 / 源码包） |

## 为什么只能推倒重写

旧的 ACPI 实现有三个结构性缺陷，任何一个都不是打补丁能解决的：

- 遍历表时**没有用表自身声明的长度做边界检查**，一个损坏的长度就能让数组走出表尾；
- 对 RSDP v2 的**两个校验和只验了第一个**（规范要求两个都验）；
- 把「认识哪些表」写成了固定清单，MCFG 因此被特例处理，而不是像其他表一样**按签名找到**。

新实现反过来做：每个表头都先验证（签名、长度、校验和、边界）再缓存，一切都从 RSDP 向下按签名查找，
「机器上有哪些表」是这台机器的属性，不是代码里的菜单。

旧代码 **3364 行全部删除**，没有保留任何兼容层。

## AML 解释器是本包的核心

这是一个真正执行 AML 字节码的栈式虚拟机（ACPI 6.5 第 19 章）：PkgLength 与 NameString 解码、
整数前缀、算术与逻辑运算、命名空间构建（Scope/Device/Method/Name/Alias/ThermalZone/PowerRes）、
带参数帧与递归上限的方法调用、以及 If/Else/While 控制流。

**每一处编码都不是凭记忆写的，而是拿 Intel 的 `iasl` 编译器核对出来的**——正是这个做法抓出了三个真缺陷：

| 缺陷 | 后果 |
|---|---|
| 完全没有 BytePrefix/WordPrefix/DWordPrefix/QWordPrefix 解码 | 所有多字节常量都被当成无关操作码 |
| PkgLength **包含自身字节**，而代码用「长度字段之后 + 长度」当终点 | 每个包都越过 1~4 字节，下一个对象被当成当前包的一部分 |
| NameSeg 是四字节、以 `_` 填充，但只在存储侧剥了填充 | `TIF_` 与 `TIF` 本是同一个名字，方法因此无法按固件用的名字调用 |

还有一类缺陷来自把「执行整个块」和「读一个操作数」混为一谈：`read_termarg()` 调用了
`exec_range()`，于是某个操作符的最后一个操作数会吞掉后面所有语句——方法体照常运行，
返回值却永远是 0。现在 `exec_range()` 是 `exec_one_term()` 的循环，只有一个分派器，且支持单步。

自测手工编码九个构造（加、减、移位、嵌套 Scope、方法调用、If 真、If 假、字符串、While），
走与真实固件完全相同的解码路径：**9/9 通过**。

自测本身也修过一次诚实性问题：早期版本按「前 N 个通过」绘制逐项结果，导致失败的究竟是第几项被标错；
现在记录的是每一项的真实结果。

## SMBIOS

按 SMBIOS 3.7 §5.2.1/5.2.2 扫描 `0xF0000..0xFFFFF`，同时支持 `_SM_`（含独立的 `_DMI_` 锚点校验和）
与 `_SM3_` 两种入口点；结构遍历按 §6.1.2 的字符串集编码。在 QEMU 上实际读出：

```
BIOS    : SeaBIOS 1.17.0-debian-1.17.0-1ubuntu1 (04/01/2014)
System  : QEMU Standard PC (Q35 + ICH9, 2009) (pc-q35-10.2)
Chassis : QEMU
```

## 外设总线框架

`drivers/bus/interface/bus_peripheral.h` 把 I2C（UM10204）、SMBus 3.2（全部协议类型与保留地址表）、
SPI（CPOL/CPHA 四种模式）、GPIO（bank/pin、方向、上下拉）与 UART 配置收在同一套机制中立的 API 之后。
控制器注册一张 ops 表，驱动调用框架、**不再包含任何芯片组头文件**。

i801/PIIX4 SMBus 控制器已注册进该框架并经它实测：

```
peripheral buses: i2c=1 smbus=1 spi=0 gpio=0 uart=0
smbus[0] i801-smbus transfers=112 errors=0
peripheral bus: SMBus via unified API, 8 device(s). OK
```

顺带修正了一个会误报警的计数器：地址探测得到 NACK（该地址没有设备）是**扫描的正常结果**，
不是故障。旧语义把 112 次探测中的 104 次 NACK 计为错误，任何盯着这个计数的健康检查都会在
一条完全健康的总线上告警。

## 时序提前与看门狗技术债

ACPI 表解析现在位于 kmain 的 step 1a，在 boot-state monitor 之前；PCI 总线紧随其后枚举。
于是 6300ESB 看门狗走 `bus_pci_*` 访问配置空间，和任何其他驱动一样——
它曾是整棵树里**最后一处**直接操作 `0xCF8/0xCFC` 的代码，而它能活下来仅仅是因为这个顺序。

扫描结果：总线层之外配置端口访问 **0 处**。

因为总线在 `mem_heap_init()` 之前枚举，它先用一张 32 项的静态表，
堆就绪后由 `bus_pci_rebind_heap()` 提升到堆上。

## 验收

| 门禁 | 结果 |
|---|---|
| `make all` | **0 错误 0 警告** |
| AML 互操作自测 | **9/9** |
| 严格矩阵（`-cpu qemu64,enforce -machine vmport=off -boot strict=on`） | BIOS **通过** + UEFI **通过** |
| `dhtest` | **5/5** |
| 主机回归 | 13 通过（7 个 ARM64 内联汇编既有构建失败，与基线一致） |
| SMBIOS | SeaBIOS / QEMU Q35 身份正确解析 |
| 外设总线 | 统一 API 扫描到 **8 个真实设备**，0 误报错误 |
| 时序 | ACPI + PCI 均在看门狗之前 |
| 配置端口直连 | 总线层之外 **0 处** |
| 四处一致性 | Makefile / 启动横幅 / 官网 / Tag 均为 `3.0.0-WP-09b-acpi-smbios-and-peripheral-buses` |
| 内核与 OCIRE | 均 `build 556`，parity OK |

## 构建号推导

```
git rev-list --count HEAD = 535
535 + OC_KERNEL_BUILD_OFFSET(21) = 556
```

本包实现提交后推导为 555（计数 534）；携带发布数据的提交本身使计数再 +1，
因此最终交付字节的构建号是 556。

## 诚实说明

- 规约标题写作 `...peripheral-bususes`，而第十条与第十七条（命名条款）写作 `...peripheral-buses`。
  本版按**命名条款**执行，与实际发布字符串一致。
- 主机回归的 7 个 BUILD-FAIL 是 x86 内联汇编在这台 ARM64 构建主机上的既有限制，
  与本包改动无关，且已逐项确认失败清单与基线完全相同。
- 本包**未**实现 SPI/GPIO/UART 的真实控制器（QEMU/VMware 的严格矩阵中无对应可验证芯片组）。
  框架接口已完整定义并可用，控制器为后续工作包预留；SMBus/I2C 已有真实控制器并通过验证。
