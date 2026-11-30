---
title: "WP-10c-selfhost — WP-10c-selfhost — rule-9 system self-sufficiency (abdisk / install / grub-install in-system)"
---

# WP-10c-selfhost: WP-10c-selfhost — rule-9 system self-sufficiency (abdisk / install / grub-install in-system)

| | |
|---|---|
| **Version** | `WP-10c-selfhost` |
| **Date** | 2026-10-03 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10c-selfhost |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Rule-9 fix: create A/B update disks, install the OS to a disk and install the GRUB BIOS boot loader entirely from the oc&gt; shell (no host tools). Kernel payload travels with the boot media as a multiboot2 module (grub.cfg/grub-ab.cfg: module2 ... self). Includes: in-system abdisk/install/grub-install/abcfg, boot-time partition scan (&lt;disk&gt;pN), oc_ab_rescan, Microsoft FAT32 cluster table, docs/EXTENSIONS_SELFHOST.md.

### Assets

| asset | bytes | sha256 |
|---|---|---|
| opencube-wp10c-selfhost.iso | 11223040 | 831aef99e003c21f91bd22d1fbcb3b536886af70a9a833ccb69d3a28933a91c8 |
| opencube-wp10c-selfhost-src.zip | 1868434 | 9a466665f388b5ac8c99c156f1dba58dc85c2c16093d99f5a363c724aad9af35 |
| opencube-wp10c-selfhost-update.tar.gz | 483953 | a7cbf44c9be60d75e53d95a49f00247542cf2c0614e0e7e792c4e6b8662c2c74 |

The update.tar.gz kernel self-reports WP-10c-selfhost, so OTA from any WP-10c* install converges (no update loop).

### Verified in QEMU (transcripts in the session report)

- abdisk hda -&gt; boot with NO ISO (-boot c) -&gt; update --status: A/B disk: present, boot: A
- abdisk -&gt; dhcp -&gt; checkupdate (dual manifest) -&gt; update -&gt; reboot -&gt; BOOT_SLOT=B -&gt; slot B boot confirmed (current boot: B)
- install hda -&gt; sync -&gt; boot with NO ISO -&gt; uname + run hello -&gt; self-install from the installed disk
- ab_partition_test 7/7 (BIOS and UEFI/OVMF on AHCI)
- WP-09 18/18 single session; WP-10a (ata_dma/ahci/nvme/virtio/partition/fs_mount/disk_rw); WP-10b (dhcp/ping/rtl8139_test); WP-10c (hda/ac97/sb16/es1370/usb_audio/audio_rw/sample_rate); WP-10u (update_pkg_test 12/12, update_status_test 5/5) - all PASS
- BIOS + UEFI boot; 0 errors 0 warnings (-Wall -Wextra -Werror)

Honest notes: real_hw_test NOT RUN (no real machine in the sandbox); nic_rw_test intermittently FAILs (~1 in 5) on rtl8139 RX timing (pre-existing); abdisk/install write the BIOS boot path only (UEFI machines: boot the installer ISO).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp10c-selfhost-src.zip` — 1,868,434 B
- `opencube-wp10c-selfhost-update.tar.gz` — 483,953 B
- `opencube-wp10c-selfhost.iso` — 11,223,040 B

---

[← 返回历史大区索引](./index)
