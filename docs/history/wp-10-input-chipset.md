---
title: "WP-10-input_chipset — WP-10-input_chipset — input devices + chipset"
---

# WP-10-input_chipset: WP-10-input_chipset — input devices + chipset

| | |
|---|---|
| **Version** | `WP-10-input_chipset` |
| **Date** | 2026-10-13 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-input_chipset |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Five L0 domains, live-verified in QEMU on BIOS and UEFI boots:

1. **Touchpad (I2C HID)**: transport + HID descriptor parser + type-B multitouch decoder + gesture engine (TAP / two-finger SCROLL / PINCH / three-finger SWIPE); QEMU ships no I2C-HID model, pipeline proven by the synthetic touchtest fixtures + a host regression test.
2. **PCI/PCIe**: CF8/CFC + MMCONFIG extended config space, device cache scan, capability walk, BAR sizing/assignment, MSI/MSI-X message programming over the xAPIC delivery path (LAPIC base mask, self-IPI shorthand and LINT0 ExtINT handling fixed in this batch).
3. **ACPI**: RSDP (Multiboot2 tags 14/15), RSDT/XSDT/FADT/MADT/MCFG/HPET, minimal AML interpreter (namespace/methods/_HID/_STA/_ADR/\_Sx), S5 shutdown + S3 suspend-to-RAM with a 32-bit resume trampoline, SCI (IRQ9) + GPE dispatch, canonical \_SB_ device paths.
4. **SMBus**: quick / byte / byte-data / word-data / block write + block read (self-describing [count,payload] layout), device scan + EEPROM classification, NACK-stays-error self-check.
5. **I2C**: PIIX4 (cfg 0x90) + ICH-class i801 (cfg 0x20) + DesignWare backends; block transfers under AUX_CTL.AUX_BLK (0x0D bit 1).

**16 new shell commands** (acpi acpidev acpitest acpipow msitest pcidump pcibars pcie i2cdetect i2cget i2cset i2ctest smbus smbustest touchpad touchtest) — Total: 176 -&gt; 192, additions only (interface freeze holds).

**Gates**: build 0 errors 0 warnings (-Werror); chipset E2E 28/28 on BIOS and 28/28 on UEFI; full regression 28/28; dhtest 5/5; cryptotest 4/4 NIST; fstest p2 ALL PASS; SSH E2E 5/5; HTTPS E2E 7/7.

**License**: LICENSE restored to the verbatim official Apache-2.0 text (byte-diff vs apache.org shows only the appendix copyright line: cubestudio-dev); NOTICE now lists GRUB's unicode.pf2 font (GPL-3.0-or-later + font exception) as a separate work; SPDX headers on every source file (0 missing); provenance of the earlier text tampering recorded in the commit message (git shows the file entered the repo already modified; the pre-git editor is unknown).

Eleven live-boot defects found by the E2E gate are documented with root causes in docs/EXTENSIONS_WP10-input_chipset.md.

Assets (sha256):
- opencube-WP-10-input_chipset.iso: 844e346d855723072daab7138625fceaaf068e6eb04fd72ee7a00938f378e9af
- opencube-WP-10-input_chipset-src.zip: 83cae823acc65df935b981ad748c0917033360cd8035f2543e7e0e18db11bbbc

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-input_chipset-src.zip` — 2,795,097 B
- `opencube-WP-10-input_chipset.iso` — 11,554,816 B

---

[← 返回历史大区索引](./index)
