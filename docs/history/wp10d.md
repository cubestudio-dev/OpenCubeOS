---
title: WP-10d — USB 主控全家桶：UHCI/OHCI/EHCI/XHCI 与四类设备驱动
---

# WP-10d: USB 主机栈 —— 四种控制器后端加 HID / MSC / 串口 / 音频

&gt; **中文**：USB 子系统的集中交付。四种主机控制器（UHCI/OHCI/EHCI/XHCI）各自跑通枚举与设备级 bring-up，外加 HID 键鼠、MSC 存储、CDC-ACM/FTDI 串口、UAC 1.0/2.0 音频四类设备驱动。

## 版本信息

| | |
|---|---|
| **Version** | `WP-10d` |
| **Date** | 2026-10-04 |
| **Release** | [WP-10d](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10d) |
| **Assets** | 3（ISO + src zip + OTA 包） |
| **本版 syscall 数** | 39 个 `SYS_*` |

## 新增内容

**四种主机控制器后端**，每个都跑通完整链路：

- **UHCI（PIIX3）**：键盘/鼠标/hub 枚举、MSC、FAT32 往返、热插拔全通。
- **OHCI（pci-ohci）**：独立会话全 PASS —— 带产品字符串的枚举、`usb_core_test` 5/5、MSC 容量/MBR/写读回、FAT32 mkfs+mount+文件往返、真实热插拔。
- **EHCI（usb-ehci）**：键鼠+存储枚举、MSC 读写、FAT32 mount 与文件往返、STALL 恢复。
- **XHCI（qemu-xhci）**：键鼠枚举、HID attach、`usb_core_test` 5/5。

**四类设备驱动**：HID 键盘/鼠标、MSC 存储、CDC-ACM 与 FTDI 串口、UAC 1.0/2.0 音频类。

**hub 遍历与热插拔**：支持经外部 hub 的设备发现。

## 修复内容

本批的修复分散在各控制器的 bring-up 过程中，每条都是"实测卡住 → 定位 → 修"：

| 控制器 | 缺陷 | 根因 |
|---|---|---|
| OHCI | 控制传输 DATA 阶段的 TD_R 缓冲取整错误 | 长度未按 TD 粒度对齐 |
| OHCI | 状态阶段方向仅存 u32、被截断成 u8 | **每个**状态阶段都 STALL |
| OHCI | 中断 IN 的 TD_R 错误 | 同上族 |
| XHCI | Reset Endpoint / Set TR Dequeue 的端点 ID 位置错 | 规范 Table 6-42/6-44 要求 bit 20:16，旧布局使 STALL 恢复**不可能** |

XHCI 那条尤其典型：一个位域位置写错，导致"恢复"这个动作本身永远失败。

## 实机截图

![wp10d 启动画面](./wp10d.png)

*该版本在 QEMU 10.2.1 下的实际启动画面（由该 tag 源码构建）。*

![wp10d 命令演示](./wp10d-2.png)

*同一版本执行 `help` 的实际输出。*

## 关于截图缺失的说明

`WP-10d` 是 2026-10-04 的版本，其源码树在**当前工具链（gcc 15.2）下无法完整构建**（构建系统仍引用重构前的路径与头文件布局），因此无法产出一张"该版本自己启动起来"的真实截图。

按项目纪律，**不使用其他版本的截图冒充**本版，也不放占位图。本页的实机信息以上方表格中的 QEMU 验证记录为准（正文明确列出 UHCI/OHCI/EHCI 均完成真实设备枚举与往返测试）。

## 拓展接口

- **L1SVC**：该层尚不存在。
- **syscall**：39 个 `SYS_*`，本版正文未声明新增 syscall。
- 新增的是**内核内 USB 类驱动框架**（四种 HCI 后端 + 四类设备类驱动），属内核内契约。

## 打下的基础

四种 HCI 后端并存的设计，使"换一台机器 USB 仍能工作"不再依赖单一控制器实现。这套结构一路保留到 3.0.0：当前 `ocos/drivers/usb/` 下仍是 `drv_usb_uhci.c` / `drv_usb_ohci.c` / `drv_usb_ehci.c` / `drv_usb_xhci.c` 四后端 + `drv_usb_hid.c` / `drv_usb_msc.c` / `drv_usb_serial.c` / `drv_usb_audio.c` 四类驱动，文件名遵循 NAK 命名法但结构未变。

## 已知技术债务

正文明确申报了一项**诚实的缺口**：

&gt; "honest gap: qemu-xhci usb-storage CSW handback still stalls (UHCI/OHCI/EHCI MSC fully verified)"

即 xHCI 下的 USB 存储，命令状态字（CSW）回传阶段仍会 stall；其余三种控制器的 MSC 均已完整验证。这是本版最实质的技术债，且因为写清了"哪种控制器、哪个阶段"，可被后续直接接手。

另一项：`WP-10d` 与 `wp10d`（小写，次日）两个 tag 几乎同名，属发布命名的历史遗留混乱。
