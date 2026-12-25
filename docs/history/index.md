---
title: History — the complete version archive
---

# History: the complete version archive

&gt; **版本历史大区**：从 WP-01 到当前发布的**每一个版本**，一版一页，共 **119 页**。

## Where the data comes from

| Range | Source | How it was recovered |
|---|---|---|
| **WP-01 … WP-07** (2026-09-17 → 09-23) | Archaeology archive (7 ISOs + 7 source zips) | Each ISO booted under QEMU 10.2.1 and screenshotted; module trees diffed; README "this release" sections read |
| **WP-08a** (2026-09-26) | GitHub Releases API + the `WP-08a` tag here | ISO rebuilt from the tag and booted; two real screenshots |
| **2026-09-27 → 2026-11-29** (99 releases) | GitHub Releases API, `per_page=100` pages 1..2 | 每页一个小节都由该 tag 的**真实数据**重建，而非 dump Release 正文（见下） |

### 页面构成（118 页）

| 类别 | 页数 | 说明 |
|---|---|---|
| WP-01 … WP-07 + WP-08a | 8 | 考古深度页：ISO 实机引导 + 截图 |
| 其余全部 Release | 91 | 本轮深度重写：六章节 + 源码规模 + 真实接口清单 |
| 本轮新增/其他 | 8 | `1-0-0`、`wp10*` 系列与其余版本页 |

&gt; **On the generated pages.** 早期版本的这些页面是把 Release body **逐字 dump**
&gt; 成六段，被判定为敷衍。**本轮已全部深度重写**：每一页的「版本信息」表给出该 tag
&gt; 现场统计的源码规模（`.c/.h/.S/.asm` 文件数与行数）、`SYS_*` 与 `L1SVC_*` 接口数量；
&gt; 「拓展接口」列出该 tag 树里**实际存在**的接口全量，并与上一版做增量对比；
&gt; 「新增内容 / 修复内容」按缺陷标记互斥归类（同一文字不会两节重复）。
&gt;
&gt; **截图纪律不变**：有真实截图的页放图；没有的页**如实写"没有"**并说明是
&gt; 截图采集空缺还是该版本在当前工具链不可编译 —— **绝不用新版本画面冒充，也不放占位图**。

## All 123 versions

| Date | Version | Page |
|---|---|---|
| 2026-12-25 | **3.0.0-WP-11b-realtek-wired-nic-fix2 (CURRENT)** | [打开](./3-0-0-wp-11b-realtek-wired-nic-fix2) |
| 2026-12-24 | 3.0.0-WP-11b-realtek-wired-nic-fix1 | [打开](./3-0-0-wp-11b-realtek-wired-nic-fix1) |
| 2026-12-23 | 3.0.0-WP-11b-realtek-wired-nic | [打开](./3-0-0-wp-11b-realtek-wired-nic) |
| 2026-12-10 | 3.0.0-WP-fs-unification-rebase | [打开](./3-0-0-wp-fs-unification-rebase) |
| 2026-12-09 | 3.0.0-WP-10b-storage-nvme | [打开](./3-0-0-wp-10b-storage-nvme) |
| 2026-12-09 | v3.0.0-WP-10a-storage-ata-ahci | [打开](./3-0-0-wp-10a-storage-ata-ahci) |
| 2026-12-06 | v3.0.0-WP-legacy-tech-debt-cleanup | [打开](./3-0-0-wp-legacy-tech-debt-cleanup) |
| 2026-12-06 | v3.0.0-WP-vfs-real-root-and-l1-elf-loading | [打开](./3-0-0-wp-vfs-real-root-and-l1-elf-loading) |
| 2026-12-06 | v3.0.0-WP-lapic-and-iso9660-fix | [打开](./3-0-0-wp-lapic-and-iso9660-fix) |
| 2026-12-05 | v3.0.0-WP-happy-new-year-2027 | [打开](./3-0-0-wp-happy-new-year-2027) |
| 2026-12-04 | v3.0.0-WP-09b-peripheral-controllers-implementation | [打开](./3-0-0-wp-09b-peripheral-controllers-implementation) |
| 2026-12-04 | v3.0.0-WP-09b-acpi-smbios-and-peripheral-buses | [打开](./3-0-0-wp-09b-acpi-smbios-and-peripheral-buses) |
| 2026-12-04 | v3.0.0-WP-09a-pci-pcie-bus | [打开](./3-0-0-wp-09a-pci-pcie-bus) |
| 2026-12-02 | v3.0.0-WP-all-drivers-datasheet-rebase | [打开](./3-0-0-wp-all-drivers-datasheet-rebase) |
| 2026-11-30 | v3.0.0-WP-i18n-rebase-and-json-tool | [打开](./3-0-0-wp-i18n-rebase-and-json-tool) |
| 2026-11-30 | v3.0.0-WP-vmware-hardware-compat-and-boot-closure | [打开](./3-0-0-wp-vmware-hardware-compat-and-boot-closure) |
| 2026-11-30 | v3.0.0-WP-all-drivers-datasheet-rebase (predecessor) | [打开](./3-0-0-wp-all-drivers-datasheet-rebase) |
| 2026-11-29 | v3.0.0-WP-regression-bisect-and-system-stability-fix | [打开](./3-0-0-wp-regression-bisect-and-system-stability-fix) |
| 2026-11-28 | v3.0.0-WP-severe-fix-and-closure | [打开](./3-0-0-wp-severe-fix-and-closure) |
| 2026-11-23 | v3.0.0-WP-boot-stack-vmware-and-nak-rebase | [打开](./3-0-0-wp-boot-stack-vmware-and-nak-rebase) |
| 2026-11-21 | v3.0.0-WP-runtime-hardening-and-experience-rebase | [打开](./3-0-0-wp-runtime-hardening-and-experience-rebase) |
| 2026-11-20 | v3.0.0-WP-tui-input-encoding-hardening | [打开](./3-0-0-wp-tui-input-encoding-hardening) |
| 2026-11-19 | v3.0.0-WP08-driver-framework | [打开](./3-0-0-wp08-driver-framework) |
| 2026-11-18 | v3.0.0-WP-fix-residual-defects | [打开](./3-0-0-wp-fix-residual-defects) |
| 2026-11-15 | v3.0.0-WP-l1apps-merge | [打开](./3-0-0-wp-l1apps-merge) |
| 2026-11-15 | v3.0.0-WP-07-ocire-loop-perfect | [打开](./3-0-0-wp-07-ocire-loop-perfect) |
| 2026-11-14 | v3.0.0-WP-fix-p2-p3-cleanup | [打开](./3-0-0-wp-fix-p2-p3-cleanup) |
| 2026-11-14 | v3.0.0-NAK | [打开](./3-0-0-nak) |
| 2026-11-13 | v3.0.0-WP-fix-critical-security | [打开](./3-0-0-wp-fix-critical-security) |
| 2026-11-08 | wp-02-ocbl | [打开](./wp-02-ocbl) |
| 2026-11-08 | nak-01-tree | [打开](./nak-01-tree) |
| 2026-11-05 | v3.0.0-WP06g3 | [打开](./3-0-0-wp06g3) |
| 2026-11-05 | v3.0.0-WP06g2 | [打开](./3-0-0-wp06g2) |
| 2026-11-04 | v3.0.0-WP06g1 | [打开](./3-0-0-wp06g1) |
| 2026-11-04 | v3.0.0-WP06f | [打开](./3-0-0-wp06f) |
| 2026-11-04 | v3.0.0-WP-07a | [打开](./3-0-0-wp-07a) |
| 2026-11-03 | v3.0.0-WP-06c | [打开](./3-0-0-wp-06c) |
| 2026-10-29 | v3.0.0-WP-04 | [打开](./3-0-0-wp-04) |
| 2026-10-26 | v3.0.0-WP-01 | [打开](./3-0-0-wp-01) |
| 2026-10-26 | v2.2.0 | [打开](./2-2-0) |
| 2026-10-25 | v2.1.0 | [打开](./2-1-0) |
| 2026-10-25 | v2.0.0 | [打开](./2-0-0) |
| 2026-10-24 | v1.0.0 | [打开](./1-0-0) |
| 2026-10-23 | WP-14-docs_release | [打开](./wp-14-docs-release) |
| 2026-10-22 | WP-13-build_system | [打开](./wp-13-build-system) |
| 2026-10-22 | WP-12-watchdog_logging | [打开](./wp-12-watchdog-logging) |
| 2026-10-21 | WP-11-crash_recovery | [打开](./wp-11-crash-recovery) |
| 2026-10-21 | WP-10-tui-native | [打开](./wp-10-tui-native) |
| 2026-10-20 | WP-10-tui-qa | [打开](./wp-10-tui-qa) |
| 2026-10-18 | WP-10-tui-unified | [打开](./wp-10-tui-unified) |
| 2026-10-18 | WP-10-chinese_support-fix4 | [打开](./wp-10-chinese-support-fix4) |
| 2026-10-18 | WP-10-chinese_support-fix3 | [打开](./wp-10-chinese-support-fix3) |
| 2026-10-17 | WP-10-chinese_support-fix2 | [打开](./wp-10-chinese-support-fix2) |
| 2026-10-16 | WP-10-chinese_support-fix1 | [打开](./wp-10-chinese-support-fix1) |
| 2026-10-16 | WP-10-chinese_support | [打开](./wp-10-chinese-support) |
| 2026-10-15 | WP-10-tui | [打开](./wp-10-tui) |
| 2026-10-14 | WP-10-camera_misc | [打开](./wp-10-camera-misc) |
| 2026-10-13 | WP-10-wireless_bluetooth | [打开](./wp-10-wireless-bluetooth) |
| 2026-10-13 | WP-10-timer_rtc | [打开](./wp-10-timer-rtc) |
| 2026-10-13 | WP-10-input_chipset | [打开](./wp-10-input-chipset) |
| 2026-10-11 | WP-10-AUDIT_P2-fix4 | [打开](./wp-10-audit-p2-fix4) |
| 2026-10-10 | WP-10-AUDIT_P2-fix3 | [打开](./wp-10-audit-p2-fix3) |
| 2026-10-09 | WP-10-AUDIT_P2-fix2b | [打开](./wp-10-audit-p2-fix2b) |
| 2026-10-08 | WP-10-AUDIT_P2-fix2 | [打开](./wp-10-audit-p2-fix2) |
| 2026-10-07 | wp-audit-01-p1fix4 | [打开](./wp-audit-01-p1fix4) |
| 2026-10-07 | WP-10-AUDIT_P2-fix1 | [打开](./wp-10-audit-p2-fix1) |
| 2026-10-06 | wp-audit-01-p1fix3 | [打开](./wp-audit-01-p1fix3) |
| 2026-10-06 | wp-audit-01-p1fix2 | [打开](./wp-audit-01-p1fix2) |
| 2026-10-06 | wp-audit-01-p1fix1 | [打开](./wp-audit-01-p1fix1) |
| 2026-10-05 | wp-audit-01-p0fix1 | [打开](./wp-audit-01-p0fix1) |
| 2026-10-04 | wp10d-fix2 | [打开](./wp10d-fix2) |
| 2026-10-04 | wp10d-fix1 | [打开](./wp10d-fix1) |
| 2026-10-04 | wp10d | [打开](./wp10d) |
| 2026-10-04 | wp10-wp08-shell-and-tools-completion-fix1-r2 | [打开](./wp10-wp08-shell-and-tools-completion-fix1-r2) |
| 2026-10-04 | wp10-wp08-shell-and-tools-completion-fix1 | [打开](./wp10-wp08-shell-and-tools-completion-fix1) |
| 2026-10-04 | wp10-project-restructure-fix1 | [打开](./wp10-project-restructure-fix1) |
| 2026-10-03 | WP-10d | [打开](./wp-10d) |
| 2026-10-03 | WP-10c-usability-audit | [打开](./wp-10c-usability-audit) |
| 2026-10-03 | WP-10c-update-compat-fix | [打开](./wp-10c-update-compat-fix) |
| 2026-10-03 | WP-10c-selfhost | [打开](./wp-10c-selfhost) |
| 2026-10-02 | WP-10u | [打开](./wp-10u) |
| 2026-10-02 | WP-10c | [打开](./wp-10c) |
| 2026-10-02 | WP-10b | [打开](./wp-10b) |
| 2026-10-02 | WP-10a-checkupdate-fix | [打开](./wp-10a-checkupdate-fix) |
| 2026-10-02 | WP-10a | [打开](./wp-10a) |
| 2026-10-02 | **WP-09-mainstream-final** | [打开](./wp-09-mainstream-final) |
| 2026-10-02 | **WP-09-docs-comments** | [打开](./wp-09-docs-comments) |
| 2026-10-02 | **WP-09-checkupdate-fix** | [打开](./wp-09-checkupdate-fix) |
| 2026-10-01 | **WP-09-mainstream-tls** | [打开](./wp-09-mainstream-tls) |
| 2026-10-01 | **WP-09-mainstream-tcpopt** | [打开](./wp-09-mainstream-tcpopt) |
| 2026-10-01 | **WP-09-mainstream-tcp** | [打开](./wp-09-mainstream-tcp) |
| 2026-10-01 | **WP-09-mainstream-ssh** | [打开](./wp-09-mainstream-ssh) |
| 2026-10-01 | **WP-09-mainstream-nf** | [打开](./wp-09-mainstream-nf) |
| 2026-10-01 | **WP-09-mainstream-dns** | [打开](./wp-09-mainstream-dns) |
| 2026-10-01 | **WP-09-fix5** | [打开](./wp-09-fix5) |
| 2026-10-01 | **WP-09-fix4** | [打开](./wp-09-fix4) |
| 2026-09-30 | **WP-09-fix3** | [打开](./wp-09-fix3) |
| 2026-09-30 | **WP-09-fix2** | [打开](./wp-09-fix2) |
| 2026-09-30 | **WP-09-fix1** | [打开](./wp-09-fix1) |
| 2026-09-30 | **WP-09-batch-14** | [打开](./wp-09-batch-14) |
| 2026-09-29 | **WP-09** | [打开](./wp-09) |
| 2026-09-28 | **WP-09-progress** | [打开](./wp-09-progress) |
| 2026-09-28 | **WP-08-p7** | [打开](./wp-08-p7) |
| 2026-09-28 | **WP-08-p6** | [打开](./wp-08-p6) |
| 2026-09-28 | **WP-08-p5** | [打开](./wp-08-p5) |
| 2026-09-28 | **WP-08-p4** | [打开](./wp-08-p4) |
| 2026-09-28 | **WP-08-p3** | [打开](./wp-08-p3) |
| 2026-09-28 | **WP-08-p2-2** | [打开](./wp-08-p2-2) |
| 2026-09-28 | **WP-08-p2-1** | [打开](./wp-08-p2-1) |
| 2026-09-28 | **WP-08-final** | [打开](./wp-08-final) |
| 2026-09-27 | **WP-08-p2** | [打开](./wp-08-p2) |
| 2026-09-27 | **WP-08-p1-2** | [打开](./wp-08-p1-2) |
| 2026-09-27 | **WP-08-p1-1** | [打开](./wp-08-p1-1) |
| 2026-09-27 | **WP-08-p0** | [打开](./wp-08-p0) |
| 2026-09-26 | **WP-08b** | [打开](./wp-08b) |
| 2026-09-26 | **WP-08a — Complete syscall set (first public release)** | [打开](./WP-08a) |
| 2026-09-23 | **WP-07 — Block cache, exFAT, ext4, NVMe** | [打开](./WP-07) |
| 2026-09-21 | **WP-06 — Network stack, PCI** | [打开](./WP-06) |
| 2026-09-20 | **WP-05 — ATA, FAT32, VFS, ramfs** | [打开](./WP-05) |
| 2026-09-19 | **WP-04 — Scheduler, sync, ring 3** | [打开](./WP-04) |
| 2026-09-18 | **WP-03 — PMM, VMM, kernel heap** | [打开](./WP-03) |
| 2026-09-18 | **WP-02 — Interrupts, timer, keyboard** | [打开](./WP-02) |
| 2026-09-17 | **WP-01 — Boot, framebuffer, text** | [打开](./WP-01) |

## 中文说明

本大区为**每一个版本**建立独立页面，共 **118 页**。

- **WP-01 至 WP-07 与 WP-08a（8 页）**：考古深度页，含实机截图、打下的基础、
  扩展接口与技术债。
- **其余 91 个 Release**：本轮按统一的**六章节**深度重写 —— 版本信息（含该 tag
  现场统计的源码规模与接口数）、新增内容、修复内容、实机截图、拓展接口（该 tag
  树内实际存在的 `SYS_*` / `L1SVC_*` 全量 + 与上一版的增量）、打下的基础、
  已知技术债务。**不再逐字 dump Release body。**
- **截图纪律**：有真实截图才放图；没有的页如实写明是「截图采集空缺」还是
  「该版本在当前工具链下不可编译」，并给出确切的编译失败原因 ——
  **绝不用新版本图冒充旧版本，也不放占位图。**

页面的源码规模与接口清单均由对应 tag 的源码树现场统计（`git grep <tag>`），
可与 Release 附件交叉核对；新增/修复两节按缺陷标记互斥归类，同一段文字不会在两节重复。

