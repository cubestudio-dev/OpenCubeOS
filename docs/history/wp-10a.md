---
title: "WP-10a — WP-10a — Storage Drivers (AHCI / NVMe / ATA DMA / virtio-blk)"
---

# WP-10a: WP-10a — Storage Drivers (AHCI / NVMe / ATA DMA / virtio-blk)

| | |
|---|---|
| **Version** | `WP-10a` |
| **Date** | 2026-10-02 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10a |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Open Cube OS WP-10a: mainstream bare-metal storage drivers.

### Drivers
- **AHCI SATA** (kernel/ahci.c): exact class 0x010601 probe, GHC.AE, per-port command list / command table / H2D FIS, IDENTIFY, 48-bit LBA READ/WRITE DMA EXT via per-port 4 KiB bounce buffer, FLUSH CACHE EXT, multi-controller (2) + multi-port, blk devices sda...
- **NVMe** (kernel/nvme.c): exact class 0x010802 probe, BAR0 MMIO, admin queue pair, Identify Controller + Namespace, TWO fully working I/O queue pairs (round-robin), Read/Write/Flush, blk device nvme0.
- **ATA Bus-Master DMA** (kernel/ata_dma.c): PCI IDE class 0x0101 any prog-if, BMDMA registers at BAR4, PRDT, same hda numbering, WP-05 PIO fallback preserved, DMA-vs-PIO timing self-test.
- **virtio-blk** (kernel/virtio_blk.c): capacity read fixed (was 0), blk device vda.

### Block layer / interfaces
- blk_ops_t gains an optional flush hook; blk_flush(dev) = OS write-back flush + driver flush.
- New L1 API: blk_register / blk_read / blk_write / blk_flush / blk_set_ops, pci_find_class_exact / pci_find_class_mask + pci_dev_t, ahci_init(pci_dev) / nvme_init(pci_dev) / ata_dma_init(pci_dev), ata_identify_capacity.
- FAT32 moved to the blk layer: mounts on ANY driver (hda/sda/vda/nvme0 verified with file round-trips).
- MBR + GPT partition parsing on every device (part.c via blk layer).

### Shell (98 commands)
- Status: ahci, nvme, ata, dskstat (driver summary line).
- Tests: ahci_test, nvme_test, ata_dma_test (DMA vs PIO timing), virtio_blk_test, disk_rw_test, partition_test (MBR+GPT fixtures), fs_mount_test (mkfs+mount+file round-trip), real_hw_test (CPUID hypervisor check; NOT RUN under VM by design, full report on bare metal).

### Regression fix
fork_test #PF err=0x2 with the new drivers attached: page-table frames landing in 0x400000-0x600000 resolved through the P3-1-remapped user window. Root-fixed by reserving those 512 physical frames in pmm_init (see docs/EXTENSIONS_WP10a.md section 5). WP-09 regression 18/18 passes again WITH all four disks attached.

### Verification
- 0 errors / 0 warnings (-Wall -Wextra -Werror)
- BIOS (SeaBIOS) + UEFI (OVMF) boot both OK
- lsblk: hda / vda / sda / nvme0, 32 MiB each
- All eight WP-10a tests PASS (QEMU)
- WP-09 18/18 regression in one session with all four disks attached
- dhtest 5/5, boot exception self-test 3/3

### Assets
- opencube-wp10a.iso (10,899,456 bytes, SHA256 0a1838930fc5f0694484e1804d7c7ae4b49988b58eb001db61b2fc560e056923)
- opencube-wp10a-src.zip (18,582,848 bytes, SHA256 c1b399778a3cdc26fa1810a86049fc4735e65ccd62568e83cf9c95edcdf696d6)

Apache-2.0. (C) 2026 cubestudio-dev &lt;cubestudio@qq.com&gt;

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp10a-src.zip` — 18,582,848 B
- `opencube-wp10a.iso` — 10,899,456 B

---

[← 返回历史大区索引](./index)
