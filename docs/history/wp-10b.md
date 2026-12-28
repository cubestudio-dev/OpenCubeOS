---
title: "WP-10b — WP-10b — NIC Drivers (e1000e / igb / ixgbe / RTL8139 / RTL8168 / RTL8125 / RTL810x / BCM57xx + legacy)"
---

# WP-10b: WP-10b — NIC Drivers (e1000e / igb / ixgbe / RTL8139 / RTL8168 / RTL8125 / RTL810x / BCM57xx + legacy)

| | |
|---|---|
| **Version** | `WP-10b` |
| **Date** | 2026-10-02 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10b |
| **Assets** | 2 |

> 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-10b: NIC drivers for mainstream wired Ethernet adapters.

New nic_* framework (kernel/nic.h/.c): nic_register / nic_send / nic_recv /
nic_link_status / nic_get_mac + nic_probe_all()/nic_active(); net.c routes
through it when a WP-10b driver owns the hardware, falling back to the
legacy e1000/virtio-net paths (WP-06..WP-09 untouched).

Families: e1000e (82574L/82577LM/82583V), igb (82575/82576, 2 RX+2 TX queues,
advanced descriptors, MDIC auto-negotiation), rtl8139, rtl8168/8125/810x
(shared RTL8169-family core), bcm57xx (Tigon3), ixgbe (82598/82599/X550),
other legacy (3c59x / nForce / AR81xx / Yukon). 10 new tests + 8 status
commands (116 commands total). Version identity: WP-10b.

QEMU-verified end to end (dhcp + ping + HTTPS wget over TLS 1.3):
e1000e, igb, rtl8139.  ixgbe / RTL8169-family / BCM57xx / legacy have no
QEMU device model and no real hardware in the build environment: they are
datasheet-derived, compile clean (0 errors 0 warnings), PCI-probe (finding
nothing), and their tests report SKIPPED honestly.  real_hw_test reports
NOT RUN in a VM.

Regression: WP-09 18/18 all PASS; WP-10a storage suite (AHCI / NVMe /
virtio-blk / ATA DMA / MBR+GPT / FAT32 mount) all PASS with four disks
attached. Boot verified on SeaBIOS (BIOS) and OVMF (UEFI).

SHA256
- opencube-wp10b.iso: aaacd1451f8065026b8dd9e9c2063b4b5502606b6c7716caafbaf8c727fb559f
- opencube-wp10b-src.zip: 1093bbed91c38a1e0395ac14a6a9ad2b0bcbe621a954c61578143a8cf14aafa5

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp10b-src.zip` — 24,253,510 B
- `opencube-wp10b.iso` — 10,930,176 B

---

[← 返回历史大区索引](./index)
