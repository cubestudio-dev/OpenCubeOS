---
title: "WP-10c-usability-audit — WP-10c usability audit (rule 9)"
---

# WP-10c-usability-audit: WP-10c usability audit (rule 9)

| | |
|---|---|
| **Version** | `WP-10c-usability-audit` |
| **Date** | 2026-10-03 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10c-usability-audit |
| **Assets** | 3 |

> 本页正文直接取自该 GitHub Release 的原始 body；除行数口径那一行（全站统一口径，见该行说明）外未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Open Cube OS WP-10c - full system usability audit (rule 9: every feature usable from the user's perspective).

### What changed

- **rule-9 fixes** (935b20c): A/B disk discovery works on any block device (not only hda); mkfs.fat32/exfat wipe the reserved area and mkfs.ext4 clears LBA 0 so a previous format cannot confuse fsck; fsck identifies exFAT and ext2/3/4 volumes before the FAT32 parse instead of misreporting 'FAT32 PASS'; PMM reserves the low-memory tail so fork/mmap child address spaces are never allocated next to the boot stack (fixes the mmap_multi/fork triple fault); update_server.py gained --pkg; new step-by-step OTA user guide docs/UPDATE-HOWTO.md.
- **rule-9 audit** (8ae9e8c): new docs/TRY-IT.md user guide (storage / network / sound / OTA in QEMU with expected outputs); play and volume now print the available device names when an unknown device is given ('volume wifi' used to be easy to misread); README quick start links both guides; stats refreshed (the source-line figure this Release body carried was counted with the old caliber, generated data blocks included, and has been removed; every history page states the same site-wide figure, 195,834 lines / 896 files).

### Audit results (all verified live in QEMU)

- WP-09 regression 18/18 (uname, hello, fork, exec, pipe, signal, select, mmap, mmap_multi, dyn_hello, so_test, dlsym, pie, reloc, p3_test, heaptest, l1test, crashlog baseline)
- WP-10a storage: full user flow (lsblk / mkfs.fat32 / fatmount / write / cat / df / umount / fsck) + AHCI, NVMe, virtio-blk device-model tests + ATA DMA + partition + fs_mount tests
- WP-10b network: e1000, e1000e, igb, rtl8139 families (link + TX/RX ARP + DHCP + ping)
- WP-10c sound: HDA / AC97 / SB16 / ES1370 / USB audio all registered, per-card play + volume, family tests, audio_rw_test 5/5, sample_rate_test; virtio_snd SKIPPED (no QEMU model)
- WP-10u OTA: A/B disk tooling verified end-to-end - update -&gt; SHA256 OK -&gt; slot B -&gt; real reboot -&gt; 'current boot: B' -&gt; rollback -&gt; real reboot -&gt; 'current boot: A'; dual-manifest long changelog (update.json + update-v2.json) verified

### Honest environment notes

- virtio_snd_test SKIPPED: QEMU 10 has no virtio-snd-pci device model.
- real_hw_test NOT RUN: no real hardware in this environment.
- sample_rate_test verifies the HDA 44.1 kHz capability bit instead of re-programming the rate (QEMU-10 intel-hda model dead-loops on live re-program).

### Assets

| file | size | sha256 |
|------|------|--------|
| opencube-wp10c-usability-audit.iso | 11,046,912 | ec6b940ec30d8e670226360ec182a067dcaa4f2e1d8570a60b20463b4c933b16 |
| opencube-wp10c-usability-audit-src.zip | see below | 22a01d37efbcf7825a42d77a03060cc14adf97cc87a9cd31333de566f91a4f96 |

Apache 2.0 - Copyright 2026 cubestudio-dev &lt;cubestudio@qq.com&gt;

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp10c-usability-audit-src.zip` — 1,986,169 B
- `opencube-wp10c-usability-audit-update.tar.gz` — 315,356 B
- `opencube-wp10c-usability-audit.iso` — 11,046,912 B

---

[← 返回历史大区索引](./index)
