---
title: "v3.0.0-WP-boot-stack-vmware-and-nak-rebase — 3.0.0-WP-boot-stack-vmware-and-nak-rebase"
---

# v3.0.0-WP-boot-stack-vmware-and-nak-rebase: 3.0.0-WP-boot-stack-vmware-and-nak-rebase

| | |
|---|---|
| **Version** | `v3.0.0-WP-boot-stack-vmware-and-nak-rebase` |
| **Date** | 2026-11-23 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-boot-stack-vmware-and-nak-rebase |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### Boot-stack VMware & NAK rebase (all gates green on build 511)

### 4.1 The handoff compare report
Three-version archaeology (A = last GRUB, B = first OCBL, C = current main) with the register/hardware handoff comparison report in-tree (`evidence/wp-boot-stack-vmware-and-nak-rebase/handoff-compare-report.md`): what GRUB implicitly set up that OCBL/OCRMECL did not.

### 4.2 The VMware triple-fault structural fixes (F1-F4, no patches, no special-casing)
- F1: serial polling timeouts across the whole chain (OCRMECL stage1/core, OCBL stage1, ocbl serial) - a stuck THR-empty bit no longer hangs the boot
- F2: COM1 SCR probe (dual-pattern write/read-back) - VMware's serial differences tolerated
- F3: VGA progress marks (R/B/F/A/G/P/I/L/M/S) on text row 24 - a dead point shows on the panel
- F4: IA32_EFER explicitly normalized at handoff (with the rcx-clobber bug fixed)
Three live-caught bugs found and fixed during the work (the EFER rcx clobber, the vga_mark ES/flat-cache break, the vga_mark bh residue).

### 4.3 The NAK naming rebase of the boot chain
13 files renamed per [category]_[class/role]_[role] in ocrmecl/ + ocbl/ (pure renames, zero business logic; Makefiles, link scripts and docs re-referenced; the boot_handoff.h contract unchanged).

### 4.4 Strict matrix + regression + release
`make test-strict` (`-cpu qemu64,enforce -machine vmport=off -boot strict=on`) BIOS + UEFI BOTH GREEN on the final release bytes; 31/31 regression + WP-08 gate 43/43 + dhtest 5/5 + SSH E2E 5/5 + HTTPS E2E 8/8 + reproducible-check PASS + 0-warning build; release-engineering live-caught fixes declared (monitor_screendump PPM race, qemu_shot_vnc firmware paths, the build-511 pinning discipline).

### Assets (SHA256)
| Asset | SHA256 |
|---|---|
| opencube-...-nak-rebase.iso | fb8965f42885088fb9e760a04084ddccba982bc18376480d3d34d5e4df4491a8 |
| opencube-...-nak-rebase-src.zip | 00fbbe86610d065bd8cda26ce3d05a1d23f2050727789776aabeb85389604675 |
| opencube-...-nak-rebase-update.tar.gz | 24bc7c1d8593c25dbcfa79cac7d55ac897efb0a873247e47372ec5a068d98692 |

### Quick start
```
qemu-system-x86_64 -m 512M -cdrom opencube-3.0.0-WP-boot-stack-vmware-and-nak-rebase.iso -boot d -display none -serial stdio
ush> uname
```

### Known issues
- K-08 (this package): the sandbox cannot run VMware - F1-F4 are structural fixes proven by the strict matrix; the user-side VMware re-test is the standing acceptance item (the VGA row-24 mark chain exposes any residual dead point on the panel)
- The 2.x GRUB-track FAT32-registration dead point under VMware is kernel device-probing work (future package)
- EFI ld RWX warnings (wp06g1 era) and `make test` host-unit K-01 carry over declared
- K-01/K-02/K-03/K-05/K-06/K-07 carry over (see KNOWN_ISSUES)

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-3.0.0-WP-boot-stack-vmware-and-nak-rebase-src.zip` — 7,466,216 B
- `opencube-3.0.0-WP-boot-stack-vmware-and-nak-rebase-update.tar.gz` — 1,409,400 B
- `opencube-3.0.0-WP-boot-stack-vmware-and-nak-rebase.iso` — 4,196,352 B

---

[← 返回历史大区索引](./index)
