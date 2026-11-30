---
title: "wp-02-ocbl — WP-02-ocbl: OCBL bootloader + bootable dual-firmware ISO"
---

# wp-02-ocbl: WP-02-ocbl: OCBL bootloader + bootable dual-firmware ISO

| | |
|---|---|
| **Version** | `wp-02-ocbl` |
| **Date** | 2026-11-08 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp-02-ocbl |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### WP-02-ocbl — the handwritten bootloader (acceptance round 2)

**THE deliverable is the bootable ISO.** `opencubenak-WP-02-ocbl.iso` carries dual El Torito entries and boots on **both firmwares from the same medium**, loading the WP-01 `kernel.elf` through OCBL:

- **BIOS (SeaBIOS)** — El Torito entry 1, no-emulation image `boot/ocbl-bios-cd.bin`. The firmware preloads the whole image (stage 1 + stage 2a + stage 2b + kernel) at 0x7C00; stage 1 makes **zero** INT 13h calls, stage 2a skips its read loop and the shared ELF64 loader parses the kernel straight from 0xFC00 → long mode → four-line NAK banner.
- **UEFI (OVMF / real firmware)** — El Torito entry 2, a 1 MiB FAT volume (`efi.img`) carrying `\EFI\BOOT\BOOTX64.EFI` (the same PE32+ binary of the FAT/USB path) and `\boot\kernel.elf`. The volume is also appended as MBR partition 2 (type 0xEF), so the ISO is USB-stick bootable on UEFI too.
- `/boot/kernel.elf` is additionally visible as a plain ISO file — the very bytes both boot paths load.

### Verified in QEMU from this exact image

| Path | Firmware | Result |
|---|---|---|
| `-cdrom` ISO | SeaBIOS (BIOS) | `Open Cube OS NAK kernel booted` + 3 lines on COM1 **and** on the VGA screen |
| `-pflash` OVMF + `-cdrom` ISO | OVMF (UEFI) | `OCBL: read \boot\kernel.elf, 26528 bytes` → four-line banner on COM1 |
| raw disk `ocbl-bios.bin` | SeaBIOS | regression pass (kernel streamed to 0x20000 via INT 13h) |
| virtual FAT ESP | OVMF | regression pass |

CI gates the ISO structure on every push: dual El Torito entries, image paths, and `/boot/kernel.elf` byte-identical to the fresh build.

### Assets

- `opencubenak-WP-02-ocbl.iso` — bootable dual-firmware ISO (this is what you want)
- `opencubenak-WP-02-ocbl-src.zip` — source at tag `wp-02-ocbl` (beb934e), `archive/` excluded

SHA256 (also recorded in the delivery report):

```
opencubenak-WP-02-ocbl.iso     6869b67d4ddda5e22f73d274015836114869db8ca5170d0ab232da4cd5f66cf6
opencubenak-WP-02-ocbl-src.zip e7d70a670185281b59a250c215988fe44635d106f25d51401686af3b950e3fda
```

No GRUB anywhere on the OCBL boot path (grep-gated in CI). Boot arguments are zeroed; the GRUB-less boot-parameter protocol is a later work package (declared honestly).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencubenak-WP-02-ocbl-src.zip` — 66,555 B
- `opencubenak-WP-02-ocbl.iso` — 2,560,000 B

---

[← 返回历史大区索引](./index)
