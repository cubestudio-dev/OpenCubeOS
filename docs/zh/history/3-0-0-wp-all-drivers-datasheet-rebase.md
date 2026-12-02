---
title: "v3.0.0-WP-all-drivers-datasheet-rebase — 全量驱动对照官方硬件手册重构"
---

# v3.0.0-WP-all-drivers-datasheet-rebase: 全量驱动对照官方硬件手册重构

## 版本信息

| | |
|---|---|
| **版本** | `v3.0.0-WP-all-drivers-datasheet-rebase` |
| **日期** | 2026-12-02 |
| **发布** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-all-drivers-datasheet-rebase) |
| **资产** | 4 个（opencube ISO / OCSE 镜像 / OTA 更新包 / 源码包） |

## 新增内容

- PCI BAR 空间类型访问接口 `driver_pci_bar_kind()` 与 `driver_pci_bar_raw()`：
  `driver_pci_read_bar()` 返回的是已掩码的地址，调用方无法判断该窗口是 I/O 还是内存
  （PCI Local Bus Spec 3.0, 6.2.5.1）。
- `make test-vmware-sim` 与本轮所用的功能验收脚本。

## 修复内容

### e1000 设备复位（8254x SDM，Intel 317453-006 Rev 4.0，§13.4.1）

CTRL.RST（bit 26）自清零，会复位除 PCI 配置空间外的整个控制器，且要求驱动在置位后
等待约 1 微秒才能轮询该位或访问其他寄存器。驱动原先完全跳过了复位。现在会置位、
等待、以有界循环轮询自清零，并重新使能总线主控。

### e1000 EEPROM 握手（Table 13-7）

START 在 bit 0（自清零），DONE 在 bit 4 且硬件忽略对它的写。旧代码写了 bit 4 却去轮询
bit 9——那是 ADDR 字段内的位——于是握手永远无法完成，DATA 在传输中途被采样。
现在只写 START，在 bit 4 轮询 DONE。

### 11 个驱动的 PCI BAR 类型校验

AHCI（BAR5 内存，AHCI 1.3.1 §2.1.11）、NVMe（BAR0 内存）、SDHCI、EHCI、OHCI、iwlwifi、
rtlwifi、brcm、ath（拒绝或跳过 I/O 解码的 BAR0），以及反方向的 Bus-Master IDE 端口块
（BAR4 必须是 I/O）与 legacy virtio-blk（BAR0 必须是 I/O）。

## 实机截图

![e1000 链路 UP 与 ping 回应](./3_0_0_WP_all_drivers_datasheet_rebase.png)

*e1000：`link: UP`，`ping 10.0.2.2` 有回应。*

![AHCI 真实 LBA 写读往返](./3_0_0_WP_all_drivers_datasheet_rebase-2.png)

*AHCI：真实 LBA 写读往返与 flush+裸读校验，全部 PASS。*

> **诚实说明**：以上截图来自 QEMU 验收台，**不是 VMware 实机**。

## 拓展接口

本版本不新增 L1 业务接口。新增的都是驱动层内部访问接口。

## 已知技术债务

| 项 | 状态 |
|---|---|
| 82574 Datasheet | 未获取 —— e1000e 路径未改 |
| i8042 规范 | 未获取 —— PS/2 路径未改 |
| OCBL 键盘 IRQ1 解屏蔽 | 需实机确认 |
