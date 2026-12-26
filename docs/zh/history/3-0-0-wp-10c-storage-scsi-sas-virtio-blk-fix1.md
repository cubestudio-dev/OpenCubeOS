---
title: "v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 — 3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1"
---

# v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1：3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1

| | |
|---|---|
| **版本号** | `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1` |
| **构建号** | **资产为构建 601**（代码提交 `52a0f600d`：`git rev-list --count` 580 + 21；结项报告记录的 ISO SHA-256 与本 Release 的 ISO 资产摘要一致）。Tag 指向 `e17890d81`，即该提交的父提交。Release 正文写的是构建 599，见「写本页时发现的不一致」。 |
| **日期** | 2026-12-13 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 |
| **资产** | 5 个（见下表，含 SHA-256） |

## 摘要

存储包：真实的 LSI53C895A SCSI 发起端后端（由适配器自身执行 SCRIPTS 程序驱动），VirtIO 块设备的 **Modern 与 Legacy** 两条传输，以及对既有存储驱动逐条对照官方手册（SBC-3 / SPC-3 / VIRTIO 1.2 / LSI53C895A）的审计。

- **SCSI / LSI53C895A**：SELECT+ATN、MESSAGE OUT、COMMAND、DATA、STATUS、MESSAGE IN，随后断开；完成握手另有一段重选脚本。指令编码依据 LSI53C895A 手册 Table 5.1/5.2/5.4。从不发出长度为零的 Block Move（手册把 `DBC=0x000000` 定为无条件非法指令 `DSTAT.IID`）。参考件是 QEMU 默认的 `lsi53c895a`（`-device lsi`）。
- **VirtIO 块设备**：Modern 走 PCI capability 遍历、特性位协商、split-virtqueue 建立与拆除，`DRIVER_OK` 校验、被拒绝时返回 `FAILED`；Legacy 走 I/O 端口 BAR0、PFN 队列、过渡设备 ID `0x1001`。两条传输都在 GB 规模上做了逐字节校验。
- **三个真实缺陷**：READ CAPACITY(16) 的 `ALLOCATION LENGTH` 被写进 CDB 字节 6..9（SBC-3 Table 64 把这几字节定义为 LBA 的高位）；块层钩子没有容量上界；64 位 VirtIO 队列地址寄存器被一次 64 位写入（VIRTIO 1.2 §4.1.3.1 要求 32 位宽访问）。
- **已知问题，以假设而非修复的形式记录**：1 GiB 的 `scsi_stress` 间歇性停滞。可以证明的是 SCSI 命令层完整（8117/8117 个请求关闭，零取消，零相位错误），SCRIPTS 引擎停在数据传送上而适配器不产生中断；主导解释**未经证明**。驱动失败即关闭：适配器停用、干净报错、不 Panic、不静默损坏。
- **验证（Release 正文，构建 599）**：`make all` clean 重建 0 error 0 warning；L1 回归 30/33（`dyn_test`/`test_min`/`test_bss` 在任何版本中都没有源码目录）；严格矩阵 BIOS 与 UEFI 两轨 GREEN；`dhtest` 通过。
- **新增 L1 命令**：`scsi_stress`、`virtio_blk_stress`、`virtio_blk_conc`，均有 en/zh i18n。

整改（构建 601，提交 `52a0f600d`）修掉了系统自身的一个真实缺陷：`sys_read`、`sys_write`、`sys_write2` 把 ring-3 用户缓冲区直接交给文件系统，ext4 写路径又把它交给块层，块层把它当作 DMA **物理**地址交给设备。于是每个整块写都 DMA 读取了错误的物理页，而文件大小与 extent 元数据保持正确，损坏只在数据上出现。三个系统调用现在经内核 bounce 缓冲中转，一次覆盖所有文件系统；同时实现了文档写明的 `dyn_test` -> `so_test` 别名，L1 回归为 33/33（`evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out`）。

## 写本页时发现的不一致（2026-12-26，如实记录）

- 上方 Release 正文是**基础包**的文本：写的是构建 599、L1 30/33，版本串 `3.0.0-WP-10c-storage-scsi-sas-virtio-blk build 599`（不含 `-fix1`）。
- 当前五个资产上传于 2026-12-13 18:37 UTC（API `created_at`）；整改结项报告 `docs/reports/WP-10c-storage-scsi-sas-virtio-blk-fix1-结项报告.md` 日期为 2026-12-14，写明版本串 `3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1`、**构建 601**，其记录的 ISO SHA-256 与今天 ISO 资产的摘要一致。
- **Tag 没有指向它自己资产所用的源码。** `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1` 是打在 `e17890d81` 上的轻量 Tag（基础包的站点数据提交，`git rev-list --count` 579），而该提交是整改代码提交 `52a0f600d`（提交数 580，+ 21 = 601）的**父提交**。Tag 所在提交的站点数据仍是构建 599 与另一个 ISO 摘要（`92faf15a…`）。
- 整改的证据只有 `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out` 一个文件在仓库中（末行 `summary: 33/33 OK, 0 failure(s)`；Release 正文里的 30/33 属于构建 599）。结项报告与提交说明点名的`ext4_verify_3files.log`、`ext4_309apps_final.log`、`conc_run1.log`、`conc_run2.log`、`conc_legacy.log`、`ext4_ls.log` 从未入库。
- 写本页时 Tag 与 Release 正文都**没有**改动；两项发现记入 `KNOWN_ISSUES.md`（`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Reserved`，旧编号 KI-WP11B-40），是否处理由维护者决定。
- WP-11b-fix4（2026-12-26）立项为已立项、未修。立项时复核了上述事实：Releases API（只读）、git，以及启动已发布的 ISO——`OCBL 3.0.0 boot loader (3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 build 601)`，`uname -a` 为 `3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1`；ISO 的 SHA-256 与资产的摘要相同（`evidence/wp-11b-fix4/wp10c-fix1/`）。Tag、Release 正文与资产都没有改动；是否移动 Tag、改正正文或补传证据由维护者决定。

## Release 正文（英文原文）

Release 正文为英文，全文不改写，见上方 Release 链接；本页只做上面的中文摘要。

## 仓库内的证据

- 整改结项报告：`docs/reports/WP-10c-storage-scsi-sas-virtio-blk-fix1-结项报告.md`（构建 601，2026-12-14）。
- `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/`（1 个文件）：

  - `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out`

- 基础包的审计交付物（Release 正文点名）在 `evidence/wp-10c-storage-scsi-sas-virtio-blk/`：`inventory-report.md`、`manual-verification.md`、`scsi-compliance-proof.md`。

## 资产（Releases API，2026-12-26 读取）

| Asset | Size (bytes) | SHA-256 (Releases API `digest`) |
|---|---|---|
| `ocse-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso` | 5,199,872 | `820a8f0dc7f6fe67fb6e416a437e0b1cc3d56e4297bb8e5db14be3cb4c832c8d` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1-src.zip` | 17,060,349 | `e49c5f2852e65b37b2612299ee8b1b6ecb01f84e21d12ce2bc01726d1368beba` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1-update.tar.gz` | 1,172,207 | `8ccb56198b47ea5b22ce7a80bcdf8be123716658d5b38788042336ca3d88bb9e` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso` | 10,176,512 | `5f1cc9c44944daa2cce17cdc0bbdfe67f0e7425c1acb6b27dd5f364d1594c9c4` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso.sha256` | 125 | `70851068c9a7a4e5b0a357660a69ffbf7d46a25f03fcafb2e0dc7f61a0ee167f` |

## 截图

无。该版本没有采集或留存截图；本页引用证据文件，不用其他构建的画面代替。

---

[← 返回历史大区索引](./index)

