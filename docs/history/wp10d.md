---
title: "wp10d — WP-10d: USB host stack (UHCI/OHCI/EHCI/XHCI)"
---

# wp10d: WP-10d: USB host stack (UHCI/OHCI/EHCI/XHCI)

| | |
|---|---|
| **Version** | `wp10d` |
| **Date** | 2026-10-04 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp10d |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-10d delivers the USB host stack: all four controller backends (UHCI, OHCI, EHCI, XHCI) with device-level bring-up, plus HID keyboard/mouse, MSC storage, CDC-ACM/FTDI serial and UAC 1.0/2.0 audio class drivers, hub walking and hot-plug.

### Highlights

- UHCI (PIIX3): full chain - kbd/mouse/hub enumeration, MSC, FAT32 round-trip, hot-plug
- OHCI (pci-ohci): independent session all-PASS - enumeration with product strings, usb_core_test 5/5, MSC capacity/MBR/write-read-back, FAT32 mkfs+mount+file round-trip, real hot-plug; fixes: TD_R buffer rounding on control DATA TDs, status-TD direction kept in u32 (u8 truncation STALLed every status stage), TD_R on interrupt IN
- EHCI (usb-ehci): kbd+mouse+storage enumeration, MSC read/write, FAT32 mount and file round-trip, STALL recovery
- XHCI (qemu-xhci): kbd+mouse enumeration, HID attach, usb_core_test 5/5; fix: Reset Endpoint / Set TR Dequeue endpoint ID moved to control bits 20:16 (spec Table 6-42/6-44) - the old layout made STALL recovery impossible; honest gap: qemu-xhci usb-storage CSW handback still stalls (UHCI/OHCI/EHCI MSC fully verified)

### Verification

- Build: 0 errors / 0 warnings (-Wall -Wextra -Werror)
- Boot matrix: BIOS (SeaBIOS) + UEFI (OVMF 4M) both reach the oc&gt; prompt
- Regression: WP-09 boot self-tests (66 OK), WP-10b e1000e/rtl8139/igb link+TX+RX, WP-10u update_pkg_test 12/12, rule-9 self-hosting commands (abdisk/install/grub-install)
- 159 shell commands registered at boot (live count)

### Assets

- OpenCubeOS-WP-10d-*.iso - bootable ISO (BIOS + UEFI, El Torito)
- OpenCubeOS-src-WP-10d-*.zip - full source (Apache 2.0)

Apache 2.0 - cubestudio-dev &lt;cubestudio@qq.com&gt;

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp10d-update.tar.gz` — 515,027 B
- `OpenCubeOS-src-WP-10d-20261004-043911.zip` — 2,163,811 B
- `OpenCubeOS-WP-10d-20261004-043911.iso` — 11,282,432 B

---

[← 返回历史大区索引](./index)
