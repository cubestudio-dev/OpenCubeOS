---
title: "WP-10-camera_misc — WP-10-camera_misc — UVC cameras / parallel / game port / infrared / SCSI (LSI 53C895A)"
---

# WP-10-camera_misc: WP-10-camera_misc — UVC cameras / parallel / game port / infrared / SCSI (LSI 53C895A)

| | |
|---|---|
| **Version** | `WP-10-camera_misc` |
| **Date** | 2026-10-14 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-camera_misc |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Five hardware domains enter L0 as bare-metal drivers, verified live in QEMU:

- **UVC cameras**: USB Video Class 1.1 descriptor parser over the WP-10d USB stack, Probe/Commit control, alternate-setting switching, a baseline JPEG decoder (Huffman + dequant + IDCT + YCbCr-to-RGB) and a 20-interface camera core. Fixture-verified (QEMU ships no camera; the uvc command reports zero cameras honestly).
- **IEEE 1284 parallel**: SPP forward/reverse, EPP 1.7/1.9 address/data cycles, ECP mode+FIFO, LPT1-LPT3 (0x378/0x278/0x3BC). SPP bytes verified through the -parallel file: chardev.
- **Game port**: 0x200/0x201 RC-timing axis measurement with calibration, 4 buttons (honestly absent in QEMU).
- **Infrared**: CIR over ACPI, SIR over the secondary 16550 (real loopback), NEC/RC-5/RC-6/SIRC codecs with known-answer vectors.
- **SCSI**: a SAM-style command core (CDB builders for INQUIRY/READ CAPACITY 10+16/READ 10+16/WRITE 10+16/REQUEST SENSE/MODE SENSE/SYNCHRONIZE CACHE, response parsers, per-device queues, transparent UNIT ATTENTION retry) plus an LSI 53C895A HBA backend driven by mini-SCRIPTS programs, including the asynchronous disconnect/reselect protocol for real media I/O. Direct-access targets land in the block layer as sda.. and go through MBR/GPT parsing.

10 new shell commands (uvc, uvctest, parallel, paralleltest, gameport, gameporttest, ir, irtest, scsi, scsitest), total 198 -&gt; 208 (additions only); L1 numbering stays closed at 1-138 (51 kernel-internal interfaces, docs/EXTENSIONS_WP10-camera_misc.md).

Gates: 0 errors 0 warnings (-Werror); batch E2E 12/12 BIOS + 12/12 UEFI; full regression 28/28; SSH E2E 5/5; HTTPS E2E 7/7; host suites 30/30 + 21/21 + 49/49; boot banner verified live (Open Cube OS WP-10-camera_misc).

Assets: opencube-WP-10-camera_misc.iso (11,692,032 B, sha256 a07183ac4c635cde9484183e50e3e81cd847eba5ffcf43502c5d537ffa6f8e2e), opencube-WP-10-camera_misc-src.zip (4,354,300 B, sha256 4a32b71a9684d411bab5580fd350e8c4d3e9b7c70cdbe6f7079a7c1cb6e0bcd6).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-camera_misc-src.zip` — 4,354,300 B
- `opencube-WP-10-camera_misc.iso` — 11,692,032 B

---

[← 返回历史大区索引](./index)
