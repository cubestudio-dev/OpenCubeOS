---
title: "v3.0.0-WP-11c-wired-nics-other — Open Cube OS 3.0.0-WP-11c-wired-nics-other (build 715)"
---

# v3.0.0-WP-11c-wired-nics-other: Open Cube OS 3.0.0-WP-11c-wired-nics-other (build 715)

| | |
|---|---|
| **Version** | `v3.0.0-WP-11c-wired-nics-other` |
| **Build** | **715** (derived: the tag commit `cd8d1c1a8` has `git rev-list --count` 694, + 21 = 715; the Release name carries the same number) |
| **Date** | 2027-01-02 (published 20:04 UTC) |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-11c-wired-nics-other |
| **Assets** | 4 (listed below with digests) |

## Summary

The wired NIC families beyond Intel and Realtek (`WP-11c-wired-nics-other`, the last sub-package of the WP-11 group):

- **Broadcom Tigon3 (tg3, BCM57xx / 58xx / 59xx)**: the full 57-entry PCI id table, MSI / MSI-X through the PCI bus layer (BCM57785 Family Programmer's Guide 57785-PG106-R p.217 and p.522), an INTx fallback with the ownership check of `tg3_interrupt`, the queue and interrupt query interfaces (`WP-11c-P2-78-tg3-msi-msix-datapath-realhw-pending-RealHW-Pending`).
- **Broadcom NetXtreme II (bnx2, BCM5706 / 5708 / 5709 copper)**: a new driver whose firmware files are read from `/config/firmware/` (`WP-11c-P2-80-bnx2-copper-firmware-from-disk-realhw-pending-RealHW-Pending`); the SerDes variants and multi-vector RSS are open items (rows 81, 82).
- **Broadcom NetXtreme II 10G (bnx2x)**: detection, firmware-file validation and a read-only shared-memory stage; the datapath is not implemented and is recorded with its feasibility record (`WP-11c-P2-83-bnx2x-datapath-not-implemented-Open`).
- **Qualcomm Atheros atl1, atl1c, atl1e, alx**: four new drivers (row 79); alx and atl1e run one queue with RSS off as their reference drivers do (row 90).
- **Marvell Yukon-2 (sky2)**: a new driver for the 43 Yukon-2 PCI ids (row 84); LED / AFE workarounds open (row 85); 11AB:4320 (Yukon-1) is not covered (row 89).
- **Aquantia AQC1xx (atlantic)**: a new driver; with MSI-X four ring pairs with RSS (row 86); A0, AQC113+ and firmware 1.x boards refused (row 87).
- **ASIX AX88772 / AX88179**: source level, the transfer interface reserved for the USB stack (row 88).
- **The legacy "other" driver** no longer registers AR81xx / Yukon cards that could never pass a frame (row 77, Fixed).
- **Basis**: A level where a manual is public, otherwise B level (the hardware facts of Linux 6.12.124; no GPL code copied); the search record, the source-compliance proof and the Linux comparison are in `docs/reports/`.
- **Three release-chain defects found and fixed** (rows 92, 93, 94): the fix5 closing documents carried 15 words the boundary scan reserves; the site boundary scan scanned no file; the history download table of the download page had not been regenerated at the fix5 release.
- **The issue ledger** holds 168 issues at the release commit, 169 when this page was written (row 94 was found and fixed after the tag) - 135 fixed, 10 closed, 12 pending on real hardware, 4 environment limits, 8 open.

**Verified on QEMU only**: the emulatable NICs (`e1000`, `rtl8139`) dynamically; the new families are source-verified and pending verification on real hardware.

## Gates on the release build

- `tools/build_release.sh --deep`: clean build 0 error 0 warning; reproducible check PASS; BIOS and UEFI (q35) boot gates PASS; deep gates PASS (regression chain, WP-12 watchdog/logging E2E 14/14).
- Four components rebuilt from scratch on the tagged tree: `make all`, `ocbl-bios`, `ocse-elf`, `ocire-kernel`, 0 errors and 0 warnings each.
- Regression chain on the release ISO: L1 battery 33/33 on pc, q35 and `rtl8139`; strict matrix four tracks GREEN; full gate 35/35 on e1000 and on `rtl8139`; DHCP, ARP, DNS, ICMP, HTTP (wget); UDP checksums valid in the captured frames; 64 MiB and 4 × 16 MiB byte verification 100%; HTTPS 8/8; SSH ALL PASS; dhtest 5/5.
- Release chain: four commits pushed one per push, each with a `success` workflow run (53349825268, 53349946265, 53350074196, 53350200681); `release_checks.py record` / `tag` passed before the tag was pushed; the Release holds the four assets with server digests equal to the local files.
- The release build script's run passed its first four gates (clean build, reproducible check, boot gates, deep gates) and stopped at the release-data step on a stale history-data check; the remaining steps were run one by one and recorded (`evidence/wp-11c-wired-nics-other/release-build.txt`).  An end-to-end run at the closing commit is recorded in `evidence/wp-11c-wired-nics-other/release-chain.txt`, section 10.

## After the tag (closing)

- Commits after the tag carry documents, site data and tooling only - no system source changed after `0ac9da245`; the four assets are those of the tag commit.
- Site: published from the tree of `a6e1c93f7` (gh-pages `382c164e1`; Pages build run 53353197453 success); the live site names this version and build.
- Download area: the five files of the release written into `downloads/`; the files of the previous release copied into the history download area and kept under their `downloads/` names for one more release cycle (`tools/archive_downloads.py`); the history area holds 36 paths of 8 versions.
- The release ISO's update loop: booted in QEMU (BIOS and UEFI), `checkupdate` against the live update source answers `Current version is up to date.` in both modes.
- Online check, wiki sync, credential trace scan (0 occurrences of the two credential values in 15,010 MiB scanned) and boundary scans: `evidence/wp-11c-wired-nics-other/release-chain.txt` and `release-boundary-scan.txt`.
- The closing report: `docs/reports/WP-11c-wired-nics-other-结项报告.md` (Chinese), with the honest declarations - the bnx2x datapath not implemented, the open items of the ledger and what ran only in the emulator.

## Assets

| Asset | Bytes | SHA256 |
|---|---|---|
| `opencube-3.0.0-WP-11c-wired-nics-other.iso` | 10412032 | `6e3c16e089be0edecd0de963d5884c725e4842867a5cdbe088e9dfac2216b0bb` |
| `ocse-3.0.0-WP-11c-wired-nics-other.iso` | 6658048 | `2e705ca5757ab0e69c58c17f19d55d04efaf4f602806df1ec1cc2f1fba1928d8` |
| `opencube-3.0.0-WP-11c-wired-nics-other-src.zip` | 18938721 | `28afbe4b7437c1ec502c40d0ea0bffb7d6fb07ef58bb24159159ee502164f3ed` |
| `opencube-3.0.0-WP-11c-wired-nics-other-update.tar.gz` | 1257313 | `1c8bf2fa1bd74c774fbf40b027b768a7b7aed981877ce59aa12b6de8e60cb90a` |

## Release notes (verbatim from the GitHub Release)

> Copied unchanged from the Release named above; only the heading levels were demoted so that they nest under this page.

### Open Cube OS 3.0.0-WP-11c-wired-nics-other / Open Cube OS 3.0.0-WP-11c-wired-nics-other

**English** · [中文](#中文)

Open Cube OS 3.0.0-WP-11c-wired-nics-other - build 715 (derived: the tag commit `cd8d1c1a8` has `git rev-list --count` 694, + 21). The wired NIC families beyond Intel and Realtek.

#### What is in this release

- **Broadcom Tigon3 (tg3, BCM57xx / 58xx / 59xx)**: the full 57-entry PCI id table, MSI / MSI-X through the PCI bus layer, an INTx fallback, and the queue and interrupt query interfaces.
- **Broadcom NetXtreme II (bnx2, BCM5706 / 5708 / 5709 copper)**: a new driver; its firmware files are read from `/config/firmware/` (not shipped).
- **Broadcom NetXtreme II 10G (bnx2x, BCM5771x / 578xx)**: detection, firmware-file validation and a read-only shared-memory stage (bootcode, firmware version, MAC, link state); the datapath is not implemented and is recorded as an open item.
- **Qualcomm Atheros atl1, atl1c, atl1e, alx**: four new drivers (AR8151, AR813x / AR815x, AR813E / AR8152, AR816x / AR817x).
- **Marvell Yukon-2 (sky2)**: a new driver for the 43 Yukon-2 PCI ids.
- **Aquantia AQC1xx (atlantic)**: a new driver; with MSI-X it runs four ring pairs with RSS (hash key, 64-entry redirection table).
- **ASIX AX88772 / AX88179 (USB)**: implemented at source level; the transfer interface is reserved for the USB stack (WP-14).
- The BAR-only AR81xx / Yukon stubs of the legacy "other" driver are removed; the network stack no longer sees cards that cannot pass a frame.
- The Intel and Realtek wired NIC drivers compile at `-Os` for the 0x400000 identity-window budget (code generation only).

#### Basis and verification

Every new family is source-verified: against the official manual where one is public (the BCM57785 Family Programmer's Guide for the tg3 message interrupts; the ASIX AX88179 datasheet for the hardware layer) and otherwise against the hardware facts of the Linux 6.12.124 drivers (no GPL code copied). QEMU has no model for these chips and no hardware was available, so their datapaths are **pending verification on real hardware** (真机待验). The records are in `docs/reports/`: the driver inventory, the manual / B-grade verification record, the source-compliance proof and the Linux comparison.

#### Gates on the release build

| Gate | Result |
|---|---|
| `tools/build_release.sh --deep` | clean build 0 error 0 warning; reproducible check PASS (ELF byte-identical across two clean builds); BIOS and UEFI (q35) boot gates PASS; deep gates PASS (regression chain, WP-12 watchdog/logging E2E 14/14) |
| Four components rebuilt from scratch (`make all`, `ocbl-bios`, `ocse-elf`, `ocire-kernel`) | 0 error 0 warning each |
| L1 battery | 33/33 on pc, on q35 and on rtl8139 |
| Strict boot matrix | four tracks GREEN (pc + q35, BIOS + UEFI), an L1 program run on each |
| Full regression gate | 35/35 on e1000 and on rtl8139 |
| Protocols on the emulated NIC | DHCP, ARP, DNS, ICMP (ping), HTTP (wget), UDP checksums valid in the captured frames, HTTPS 8/8, SSH ALL PASS, dhtest 5/5 |
| Throughput | 64 MiB single stream and 4 × 16 MiB: byte verification 100% each |
| Release chain | placeholder gate PASS; CI granularity record matches; boundary scan 0 hits on the tree and 3784 files of the built site scanned with 0 hits; `release_checks.py record` / `tag`: the tag names the commit the four assets were built from |

#### Known issues

The issue ledger holds 168 issues, the old ids kept (`KNOWN_ISSUES.md`, `docs/data/issue_ledger.json`): 134 fixed, 10 closed, 12 pending on real hardware (the six earlier ones and the six families of this release), 4 environment limits and 8 open entries - among the open ones the bnx2x datapath, the bnx2 SerDes variants and multi-vector RSS, the RSS steering of alx / atl1e, the per-chip LED / AFE workarounds of sky2, the A0 / AQC113+ / firmware 1.x Atlantic boards, and Marvell 11AB:4320 (Yukon-1).

#### Assets

| Asset | Bytes | SHA256 |
|---|---|---|
| `opencube-3.0.0-WP-11c-wired-nics-other.iso` | 10412032 | `6e3c16e089be0edecd0de963d5884c725e4842867a5cdbe088e9dfac2216b0bb` |
| `ocse-3.0.0-WP-11c-wired-nics-other.iso` | 6658048 | `2e705ca5757ab0e69c58c17f19d55d04efaf4f602806df1ec1cc2f1fba1928d8` |
| `opencube-3.0.0-WP-11c-wired-nics-other-src.zip` | 18938721 | `28afbe4b7437c1ec502c40d0ea0bffb7d6fb07ef58bb24159159ee502164f3ed` |
| `opencube-3.0.0-WP-11c-wired-nics-other-update.tar.gz` | 1257313 | `1c8bf2fa1bd74c774fbf40b027b768a7b7aed981877ce59aa12b6de8e60cb90a` |

---

### 中文

Open Cube OS 3.0.0-WP-11c-wired-nics-other——构建 715（推导：Tag 所在提交 `cd8d1c1a8` 的 `git rev-list --count` 为 694，加 21）。Intel 与 Realtek 之外的有线网卡家族。

#### 本版内容

- **Broadcom Tigon3（tg3，BCM57xx / 58xx / 59xx）**：完整的 57 项 PCI 标识表、经 PCI 总线层的 MSI / MSI-X、INTx 回退，以及队列与中断查询接口。
- **Broadcom NetXtreme II（bnx2，BCM5706 / 5708 / 5709 铜口）**：新增驱动；固件文件从 `/config/firmware/` 读取（不随系统分发）。
- **Broadcom NetXtreme II 10G（bnx2x，BCM5771x / 578xx）**：芯片识别、固件文件校验与只读共享内存阶段（bootcode、固件版本、MAC、链路状态）；数据通路未实现，登记为未修项。
- **Qualcomm Atheros atl1、atl1c、atl1e、alx**：四个新增驱动（AR8151、AR813x / AR815x、AR813E / AR8152、AR816x / AR817x）。
- **Marvell Yukon-2（sky2）**：覆盖 43 个 Yukon-2 PCI 标识的新增驱动。
- **Aquantia AQC1xx（atlantic）**：新增驱动；MSI-X 下运行 4 个带 RSS 的 ring pair（哈希键、64 项重定向表）。
- **ASIX AX88772 / AX88179（USB）**：源码级实现；传输接口为 USB 栈（WP-14）预留。
- 删除旧"other"驱动中仅映射 BAR 的 AR81xx / Yukon 占位分支；网络栈不再看到无法传递帧的网卡。
- Intel 与 Realtek 有线网卡驱动以 `-Os` 编译，以满足 0x400000 恒等窗口预算（只改代码生成）。

#### 依据与验证

每个新家族均经源码核对：有公开官方手册处对照手册（tg3 消息中断对照 BCM57785 Family Programmer's Guide；ASIX 硬件层对照 AX88179 数据手册），否则对照 Linux 6.12.124 驱动的硬件事实（未复制 GPL 代码）。QEMU 没有这些芯片的型号，也没有可用的硬件，因此其数据通路**有待真机验证**（真机待验）。记录见 `docs/reports/`：存量驱动盘点报告、驱动官方手册 / B 级依据查证记录、源码合规证明、Linux 驱动对比记录。

#### 发行构建的门禁

| 门禁 | 结果 |
|---|---|
| `tools/build_release.sh --deep` | 干净构建 0 error 0 warning；可复现检查 PASS（两次干净构建的 ELF 逐字节相同）；BIOS 与 UEFI（q35）引导门禁 PASS；深度门禁 PASS（回归链、WP-12 看门狗日志 E2E 14/14） |
| 四组件从头重建（`make all`、`ocbl-bios`、`ocse-elf`、`ocire-kernel`） | 各 0 error 0 warning |
| L1 电池 | pc、q35 与 rtl8139 上各 33/33 |
| 严格启动矩阵 | 四轨全绿（pc + q35，BIOS + UEFI），每轨运行一个 L1 程序 |
| 全量回归门禁 | e1000 与 rtl8139 上各 35/35 |
| 可模拟网卡上的协议 | DHCP、ARP、DNS、ICMP（ping）、HTTP（wget）、抓取帧的 UDP 校验和全部有效、HTTPS 8/8、SSH ALL PASS、dhtest 5/5 |
| 吞吐 | 单流 64 MiB 与 4 × 16 MiB：字节校验各 100% |
| 发布链 | 占位门禁 PASS；CI 粒度记录一致；树与构建站点的边界扫描 0 命中（站点扫描 3784 个文件）；`release_checks.py record` / `tag`：Tag 所指提交即四个资产的来源 |

#### 已知问题

问题台账共 168 条，旧编号保留（`KNOWN_ISSUES.md`、`docs/data/issue_ledger.json`）：已修复 134、已关闭 10、真机待验 12（此前 6 条与本版 6 个家族）、环境限制 4、未修 8——未修项包括 bnx2x 数据通路、bnx2 的 SerDes 型号与多向量 RSS、alx / atl1e 的 RSS 导向、sky2 按芯片的 LED / AFE 修正、Atlantic 的 A0 / AQC113 及之后 / 固件 1.x 板卡，以及 Marvell 11AB:4320（Yukon 第一代）。

#### 资产

| 资产 | 字节 | SHA256 |
|---|---|---|
| `opencube-3.0.0-WP-11c-wired-nics-other.iso` | 10412032 | `6e3c16e089be0edecd0de963d5884c725e4842867a5cdbe088e9dfac2216b0bb` |
| `ocse-3.0.0-WP-11c-wired-nics-other.iso` | 6658048 | `2e705ca5757ab0e69c58c17f19d55d04efaf4f602806df1ec1cc2f1fba1928d8` |
| `opencube-3.0.0-WP-11c-wired-nics-other-src.zip` | 18938721 | `28afbe4b7437c1ec502c40d0ea0bffb7d6fb07ef58bb24159159ee502164f3ed` |
| `opencube-3.0.0-WP-11c-wired-nics-other-update.tar.gz` | 1257313 | `1c8bf2fa1bd74c774fbf40b027b768a7b7aed981877ce59aa12b6de8e60cb90a` |
