---
title: "v3.0.0-WP-all-drivers-datasheet-rebase — 全量驱动对照官方硬件手册重构"
---

# v3.0.0-WP-all-drivers-datasheet-rebase: 全量驱动对照官方硬件手册重构

## 版本信息

| | |
|---|---|
| **版本** | `v3.0.0-WP-all-drivers-datasheet-rebase` |
| **构建号** | 549（`git rev-list --count HEAD` 528 + 偏移 21） |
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

## 构建号 549 修复的发版工程缺陷

审计上一版自身产物时，暴露出发版链路上的三处缺陷。本版全部修复，且每处修复都是机制性的，不依赖人工记忆。

### OCIRE 与内核版本头已经脱节

`ocire_version_gen.h` 提交时为 `3.0.0-WP-regression-bisect-and-system-stability-fix build 539`，而内核头写的是 `3.0.0-WP-all-drivers-datasheet-rebase build 546`。发布的 `ocire.elf` 本身是对的（其生成器读同一组变量），但被提交的那个头是陈旧的；而 `make all` 从不依赖 OCIRE 目标，所以没有任何东西会去刷新它。

现在 `tools/check_version_parity.sh` 解析两个头，一旦不一致**直接构建失败**。ISO 目标依赖它，且 `ocire.mk` 补上了反向依赖，使守卫在比较前先重新生成 OCIRE 头——没有这条反向依赖，守卫会读到陈旧副本而误判通过。

### 长期存在的"差 1"漂移

两个生成的版本头此前被 git 跟踪。每次构建都会重写它们，工作树变脏，而提交刷新后的头又使 `git rev-list --count HEAD` 加一——刚刚烘焙进产物的数字立刻作废。这就是每个发布 ISO 都带着**父提交**构建号的原因：推导为 545 时产物是 544，推导为 547 时产物是 546。

现在这两个头已取消跟踪并被忽略，构建号在干净树上一次算出，构建也不会再弄脏它。本版是第一次让"公布的数字、产物里的数字、tag 推导的数字"三者同为 549。

### 源码包无法与自身摘要一致

`git archive` 会把 commit id 写进 zip 注释，并用提交时间戳标记成员；而发布提交里又含有声明该源码包摘要的清单——这是一个没有不动点的循环，所以每个源码资产都带着**上一版**的摘要。

现已在打包时排除清单文件，并由 `tools/zip_normalize.py` 清空注释、固定时间戳。摘要只覆盖文件名、内容与权限位；同一棵树两次打包结果字节一致（已验证：两次均为 `6d13180a…`）。

### `tools/build_iso.sh` 忽略 `BUILD=`

它把 `BUILD="$OC_ROOT/build"` 写死，导致验证时一个新内核和旧的引导组件被装进同一个 ISO。现在它接受继承的 `BUILD`，Makefile 也会传进去。

## 拓展接口

本版本不新增 L1 业务接口。新增的都是驱动层内部访问接口。

## 已知技术债务

| 项 | 状态 |
|---|---|
| 82574 Datasheet | 未获取 —— e1000e 路径未改 |
| i8042 规范 | 未获取 —— PS/2 路径未改 |
| OCBL 键盘 IRQ1 解屏蔽 | 需实机确认 |
