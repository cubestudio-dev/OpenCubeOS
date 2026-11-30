---
title: "wp10d-fix2 — WP-10d-fix2"
---

# wp10d-fix2: WP-10d-fix2

| | |
|---|---|
| **Version** | `wp10d-fix2` |
| **Date** | 2026-10-04 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp10d-fix2 |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-10d-fix2: power management commands + structured help rewrite.

- Power: shutdown/poweroff (block flush + QEMU/PIIX4 ACPI PM1a_CNT 0x604, Bochs 0xB004, legacy APM 0xF000 - QEMU verified, process exit 0), suspend/sleep (honest 'Suspend not supported (ACPI required).' until S3 lands), halt (System halted. + cli;hlt loop - live silence verified), reboot (moved to kernel/power.c, 8042 + 0xCF9 fallback, live restart verified: boot banner reappears)
- Help: default and -a list all commands A-Z with aligned columns; -w groups them by work-package tag (19 canonical groups) via the new shell_register_command_ex registration; the old registration-order listing is retired
- 7 new L1 interfaces (items 123-129): power_shutdown/power_suspend/power_halt/power_reboot + shell_register_command_ex/shell_list_commands_a_z/shell_list_commands_by_wp
- 170 shell commands, 129 L1 interfaces
- Verified: 0 errors 0 warnings (-Wall -Wextra -Werror); WP-09 regression 18/18 + dhtest 5/5 + cryptotest 3/3; storage tests on real ata_dma/AHCI/NVMe/virtio-blk disks; e1000e TX/RX live path; HDA DMA play; USB core 5/5 with kbd/mouse/storage; A/B update 7/7 (abdisk + ab_partition_test); BIOS + UEFI boot matrix

Assets: opencube-wp10d-fix2.iso (BIOS+UEFI bootable), opencube-wp10d-fix2-src.zip (full source), opencube-wp10d-fix2-update.tar.gz (in-system OTA package, version WP-10d-fix2)

## 扩展接口

该 Release 的原始正文中提到了以下接口相关内容：

- 7 new L1 interfaces (items 123-129): power_shutdown/power_suspend/power_halt/power_reboot + shell_register_command_ex/shell_list_commands_a_z/shell_list_commands_by_wp
- 170 shell commands, 129 L1 interfaces

## Assets

- `opencube-wp10d-fix2-src.zip` — 2,181,429 B
- `opencube-wp10d-fix2-update.tar.gz` — 519,175 B
- `opencube-wp10d-fix2.iso` — 11,292,672 B

---

[← 返回历史大区索引](./index)
