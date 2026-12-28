---
title: "v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 — 3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1"
---

# v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1：3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1

| | |
|---|---|
| **版本号** | `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1` |
| **构建号** | **资产为构建 601**（代码提交 `52a0f600d`：`git rev-list --count` 580 + 21）。自 2026-12-28 起 Tag 指向该提交；2026-12-13 至 2026-12-28 期间指向其父提交 `e17890d81`。见「WP-11b-fix4 发现、WP-11b-fix5 回溯更正」。 |
| **日期** | 2026-12-13 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 |
| **资产** | 5 个（见下表，含 SHA-256） |

## 摘要

存储包：真实的 LSI53C895A SCSI 发起端后端（由适配器自身执行 SCRIPTS 程序驱动），VirtIO 块设备的 **Modern 与 Legacy** 两条传输，以及对既有存储驱动逐条对照官方手册（SBC-3 / SPC-3 / VIRTIO 1.2 / LSI53C895A）的审计。

- **三个真实缺陷，已修复**：READ CAPACITY(16) 的 `ALLOCATION LENGTH` 被写进 CDB 字节 6..9（SBC-3 Table 64 把这几字节定义为 LBA 的高位）；块层钩子没有容量上界；64 位 VirtIO 队列地址寄存器被一次 64 位写入（VIRTIO 1.2 §4.1.3.1 要求 32 位宽访问）。
- **整改（构建 601）修复的两个缺陷**：`sys_write`、`sys_write2`、`sys_read` 把 ring-3 用户缓冲区直接交给文件系统，ext4 写路径又把它当作 DMA **物理**地址交给块层，多块文件的整块写全部读错物理页，只有尾块正确；三个系统调用现在经内核 bounce buffer 拷贝，一处覆盖 ext4、FAT32、exFAT、NTFS、ISO9660。`core_userprog_lookup()` 实现了文档写明的 `dyn_test` -> `so_test` 别名，L1 回归为 33/33（`evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out`）。
- **已知问题，以假设而非修复的形式记录**：1 GiB 的 `scsi_stress` 间歇性停滞。SCSI 命令层完整（8117/8117 个请求关闭，零取消，零相位错误），SCRIPTS 引擎停在数据传送上而适配器不产生中断；主导解释未经证明。驱动失败即关闭：适配器停用、干净报错、不 Panic、不静默损坏（`KNOWN_ISSUES.md`，`WP-10c-P2-01-scsi-stress-intermittent-stall-lsi-Reserved`）。
- **构建 601 的已知缺陷，后续版本已修复**：约六十分之一次启动在首次 `fork` 时因 `copy_user_address_space` 中的 #GP 停机（`WP-11b-P0-11-fork-gp-pf-recurrence-early-stack-overflow`，3.0.0-WP-11b-realtek-wired-nic-fix1 修复）；q35 机器上所有 L1 程序 "command not found"，严格矩阵的两条 q35 轨道为 RED（`WP-11b-P0-19-q35-pci-testdev-boot-death`，3.0.0-WP-11b-realtek-wired-nic-fix2 修复）。

## WP-11b-fix4 发现（2026-12-26）、WP-11b-fix5 回溯更正（2026-12-28）

2026-12-26 发现并立项为未修（`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree`，旧编号 KI-WP11B-40）：

- Tag 指向 `e17890d81`（基础包的站点数据提交，提交数 579），即整改提交的父提交；已发布的 ISO 打印 `3.0.0-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 build 601`。
- Release 正文是基础包的文本：构建 599、L1 30/33，版本串不含 `-fix1`。
- 结项报告与提交说明点名的证据中，仓库里只有 `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out` 一个文件。

2026-12-28 按 WP-11b-fix5 的回溯授权所做的更正（仅限本 Release）：

- Tag 由 `e17890d81` 移到资产来源提交 `52a0f600d`。依据：已发布 ISO 打印的构建号（提交数 580 + 21）；从 `52a0f600d` 的树裁切的源码包与已发布 src.zip 逐字节一致（从 `e17890d81` 裁切则差 3 个文件、20 个条目）。
- Release 正文改为构建 601：整改的两项修复、附记录的验证表、本构建的已知缺陷及修复版本、Tag、五个资产与带日期的更正记录。
- 五个资产未改动，未重传。
- `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/reverify-2026-12-28.txt`：2026-12-28 在已发布 ISO 上重跑同一组检查的结果（ext4 三文件校验 bad=0、309 个程序拷贝并回读、VirtIO 并发 3/3 PASS、严格启动矩阵 pc 机器 BIOS 与 UEFI GREEN、`dhtest` 5/5）。`evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/retro-correction-2026-12-28.txt`：Tag 与 Release 的前后记录。
- 结项报告带 2026-12-28 的勘误。

## Release 正文（英文原文）

Release 正文为英文，全文不改写，见上方 Release 链接；本页做中文摘要。

## 仓库内的证据

- 整改结项报告（含 2026-12-28 勘误）：`docs/reports/WP-10c-storage-scsi-sas-virtio-blk-fix1-结项报告.md`（构建 601，2026-12-14）。
- `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/`（3 个文件）：

  - `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out`
  - `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/reverify-2026-12-28.txt`
  - `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/retro-correction-2026-12-28.txt`

- 基础包的审计交付物（Release 正文点名）在 `evidence/wp-10c-storage-scsi-sas-virtio-blk/`：`inventory-report.md`、`manual-verification.md`、`scsi-compliance-proof.md`。

## 资产（Releases API，2026-12-28 读取）

| 资产 | 大小（字节） | SHA-256（Releases API `digest`） |
|---|---|---|
| `ocse-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso` | 5,199,872 | `820a8f0dc7f6fe67fb6e416a437e0b1cc3d56e4297bb8e5db14be3cb4c832c8d` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1-src.zip` | 17,060,349 | `e49c5f2852e65b37b2612299ee8b1b6ecb01f84e21d12ce2bc01726d1368beba` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1-update.tar.gz` | 1,172,207 | `8ccb56198b47ea5b22ce7a80bcdf8be123716658d5b38788042336ca3d88bb9e` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso` | 10,176,512 | `5f1cc9c44944daa2cce17cdc0bbdfe67f0e7425c1acb6b27dd5f364d1594c9c4` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso.sha256` | 125 | `70851068c9a7a4e5b0a357660a69ffbf7d46a25f03fcafb2e0dc7f61a0ee167f` |

五个资产是 2026-12-13 上传的；回溯更正没有改动其内容与上传记录。125 字节的 `.iso.sha256` 资产第一行即上表 ISO 的摘要。

## 截图

无。本版本没有采集或归档截图；本页引用证据文件，不以其他构建的截图代替。

---

[← 返回完整版本归档](./index)
