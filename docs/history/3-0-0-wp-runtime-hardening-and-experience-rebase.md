---
title: "v3.0.0-WP-runtime-hardening-and-experience-rebase — 3.0.0-WP-runtime-hardening-and-experience-rebase"
---

# v3.0.0-WP-runtime-hardening-and-experience-rebase: 3.0.0-WP-runtime-hardening-and-experience-rebase

| | |
|---|---|
| **Version** | `v3.0.0-WP-runtime-hardening-and-experience-rebase` |
| **Date** | 2026-11-21 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-runtime-hardening-and-experience-rebase |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### Runtime hardening & experience rebase (four phases, all gates green)

### 1. Boot-stack rebuild: OCRMECL
A physically separate boot compatibility layer runs BEFORE OCBL on both firmware tracks (the only shared contract: interface/boot_handoff.h). BIOS track: the El Torito composite [stage1][core][OCBL.BIN] - A20 force-on, temp GDT + 256-gate IDT below 0x7C00 (closing the inherited-IVT window), 8259A remap+mask, unreal-mode IOAPIC mask-all, leftover flatten, then the forward move + plain El Torito handoff (OCBL unchanged). UEFI track: OCRMECL performs every firmware call (whole-ISO RAM load, OCBL.EFI LoadImage, GOP, RSDP, window reservation, GetMemoryMap, ExitBootServices), rewrites GDT/IDT, strips NX/RO on the live CR3 tree, and jumps to OCBL's post-EBS raw entry - zero firmware services after handoff. OCBL's UEFI flavor is now firmware-free (ram-disk backend, fb console with embedded font, direct-PIT clock, captured-map E820).

### 2. i18n & encoding
lang_en/lang_zh resource tables + get_text(MSG_ID) (51 system messages, append-only protocol); L1SVC ops 18/19; boot-time restore of shell.lang/serial.encoding (the old flow wrote but never read back); the serial-probe wizard (raw UTF-8 vs GBK samples on COM1, user picks, config persisted); update.json gains description {en,zh} with the kernel v2 chain and the website adapted. 20-sample zh audit: 100% Chinese (evidence in-tree).

### 3. App & frontend tolerance
CONFIG_TUI tri-state (n default = not built, h = hidden + direct-call interception, y = open); the update wizard detects the live/ISO environment and exits cleanly with the bilingual refusal; the website download page's dead dev-tab links (#) replaced with absolute release URLs, update_website.sh now generates the dev block every release, tools/verify_download_links.py asserts 5/5 headless.

### 4. Regression & release
31/31 + WP-08 gate 43/43 + dhtest 5/5 + SSH E2E 5/5 + HTTPS E2E 8/8 + make test-strict BOTH TRACKS GREEN (-cpu qemu64,enforce -machine vmport=off -boot strict=on) + verify_presentation ALL CHECKS PASS (new calibers: 312 commands / 292 listed / 223 L1SVC ops / 165,363 lines).

### Assets (SHA256)
| Asset | SHA256 |
|---|---|
| opencube-...-rebase.iso | 2565f075cef5e31767e7ef03b664b6f9a2f579580a91a4ecf40b10facf2acc89 |
| opencube-...-rebase-src.zip | c735f4975f5ad98100cdaf7c4b7f2b80450be56ea777aa96f5d632766422f7b6 |
| opencube-...-rebase-update.tar.gz | db0c8b33a67543cd47f77d7b7b0a864445bb8350c1700acf6ebe713fa058095b |

### Quick start
```
qemu-system-x86_64 -m 512M -cdrom opencube-3.0.0-WP-runtime-hardening-and-experience-rebase.iso -boot d -display none -serial stdio
ush> lang zh
ush> serial-probe
```

### Known issues
- K-07: the UEFI track no longer scans non-boot disks (multi-disk/A-B/chainload stay BIOS-track capabilities; UEFI disk drivers are future work)
- K-01/K-02/K-03/K-05/K-06 carry over (see KNOWN_ISSUES)

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-3.0.0-WP-runtime-hardening-and-experience-rebase-src.zip` — 7,454,974 B
- `opencube-3.0.0-WP-runtime-hardening-and-experience-rebase-update.tar.gz` — 1,409,549 B
- `opencube-3.0.0-WP-runtime-hardening-and-experience-rebase.iso` — 4,194,304 B

---

[← 返回历史大区索引](./index)
