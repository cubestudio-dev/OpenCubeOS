---
title: "WP-10c — WP-10c - Sound Card Drivers"
---

# WP-10c: WP-10c - Sound Card Drivers

| | |
|---|---|
| **Version** | `WP-10c` |
| **Date** | 2026-10-02 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10c |
| **Assets** | 3 |

> 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Open Cube OS WP-10c: sound card drivers.

- snd framework (kernel/snd.c): register/play/stop/set_rate/set_volume/get_caps
- Intel HDA (CORB/RIRB, codec+widget enumeration, BDL DMA, IOC IRQ)
- AC'97 82801AA (mixer + bus-master BDL DMA, IOC IRQ)
- Sound Blaster 16 (ISA DSP 4.05, 16-bit DMA ch5, block IRQs)
- ES1370/ES1371 (DAC2 frame DMA, PCLKDIV clocking, IRQ)
- virtio-snd (modern virtio-pci, control+TX queues; QEMU 10 has no device model, probe-only)
- USB Audio Class 1.0 over new UHCI host stack (control transfers, enumeration, ISO OUT)
- 9 tests: hda/ac97/sb16/es1370/virtio_snd/usb_audio/audio_rw/sample_rate/real_hw
- 9 commands: sound/hda/ac97/sb16/es1370/virtiosnd/usbaudio/play/volume (+lspci audio class + real_hw_test WP-10c section)
- fix: play/volume shell commands now parse "volume hda 50" correctly (previously silently set 0); unknown tokens rejected with usage text
- docs: EXTENSIONS_WP10c.md, INTERFACES.md updated

In-system update (WP-10u OTA): opencube-wp10c-update.tar.gz carries the same WP-10c kernel; point /etc/opencube.conf update_url at a server serving update.json with package_url/package_sha256/package_size fields, then run `update`.

Assets (SHA256):
- opencube-wp10c.iso 11038720 bytes: 1f8edf001dff4eae71c61cc67e984d9bb2f9238d6e88793b32da81bdafd8e4f4
- opencube-wp10c-src.zip 1965794 bytes: 8af0734e2465bf7817be414d6e6430f13cac79afb179cfb465064e1f2f4aac8c
- opencube-wp10c-update.tar.gz 309653 bytes: 79412bde3038a27912d02e927ad6fd18ce91c58d10bd1347cd4e9903c12d15ff (manifest payload sha256 563b01fdb64bbf997e03e35d6019440d8adcd805f5d2c5ade269f31884a9eeaa)

Environment honesty notes (QEMU 10.0.13 test environment, no bare metal):
- virtio_snd_test: SKIPPED - QEMU 10 has no virtio-snd-pci device model; the driver is probed (PCI vendor/device match) but no live audio is possible in this environment
- sample_rate_test HDA 44.1 kHz live re-program skipped: the QEMU-10 hda codec model dead-loops on 44.1 kHz; 48 kHz live-verified, caps bit checked for 44.1
- real_hw_test: NOT RUN - test VM, bare-metal validation requires real hardware

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp10c-src.zip` — 1,965,794 B
- `opencube-wp10c-update.tar.gz` — 309,653 B
- `opencube-wp10c.iso` — 11,038,720 B

---

[← 返回历史大区索引](./index)
