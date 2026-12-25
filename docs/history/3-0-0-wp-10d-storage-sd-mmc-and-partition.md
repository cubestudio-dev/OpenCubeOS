---
title: "v3.0.0-WP-10d-storage-sd-mmc-and-partition — 3.0.0-WP-10d-storage-sd-mmc-and-partition (build 610)"
---

# v3.0.0-WP-10d-storage-sd-mmc-and-partition: 3.0.0-WP-10d-storage-sd-mmc-and-partition (build 610)

| | |
|---|---|
| **Version** | `v3.0.0-WP-10d-storage-sd-mmc-and-partition` |
| **Build** | **610** (as the Release name says; the tag commit `eb73a12eb` has `git rev-list --count` 589, + 21 = 610). |
| **Date** | 2026-12-14 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-10d-storage-sd-mmc-and-partition |
| **Assets** | 4 (listed below with digests) |

## Summary

The SD/MMC driver was redone with ADMA2 forced (a 32-bit descriptor table; reads and writes all go through DMA, and `sdhci_dma_select()` returns -4 instead of falling back to PIO when DMA is not possible). One shared MBR/GPT implementation, `include/oc_part_core.c` (931 lines), now serves the four components OCBL / OCSE / OCOS / OCIRE. Hot-plug goes through the WP-08 generic queue, and an SD-card stress test with `mkfs.ext4` and `ext4_joint` compared 309 files byte for byte (309/309/309).

Defects found and fixed in the package: the SDHCI BAR MMIO was unmapped (intermittent `#PF`, KI-WP10D-01); the ICH9 RCBA GCS page was unmapped, so every UEFI boot panicked in `watchdog_init` (KI-WP10D-06); ghost partition child nodes leaked on removal; five defects in the release flow. Recorded and not fixed: KI-WP10D-02, -03, -04, -05, -07 (the Release text lists each).

## Release notes (verbatim from the GitHub Release, in Chinese)

> Copied unchanged on 2026-12-26 from the Release named above; only the heading levels were demoted so that they nest under this page.

### Open Cube OS 3.0.0-WP-10d-storage-sd-mmc-and-partition (build 610)

SD/MMC 驱动重做与分区表解析统一。

### 目标达成（§三）

1. **SD/MMC 驱动盘点与重做，ADMA2 强制** —— 32-bit ADMA2 描述符表，
   实测读 + 写全部走 DMA（`trace_sdhci_read_dataport` 零命中），
   `sdhci_dma_select()` 在无法 DMA 时返回 -4 而非回退 PIO。
2. **MBR/GPT 四组件统一** —— 单一共享实现 `include/oc_part_core.c`
   （931 行，Lead 手写，`-Wall -Wextra -Werror` 无警告），OCBL / OCSE /
   OCOS / OCIRE 四个适配点全部改为调用它，语义与错误码一致。
   覆盖 MBR 主分区 + 扩展/逻辑分区、GPT 保护性 MBR + 主头 + CRC32 +
   条目数组 + **备份 GPT 头**。
3. **热插拔经 WP-08 通用队列** —— 插入自动扫描并挂载，拔出安全卸载
   并释放资源；在途 I/O 安全失败（设备查找 =&gt; FAIL，不 Panic）；
   全程无内核 Panic。
4. **SD 卡联合文件系统压力测试** —— `mkfs.ext4` + VFS 挂载 + 复用
   `ext4_joint`，**309 个文件逐字节一致**（309/309/309）。

### 门禁结果

| 门禁 | 结果 |
|---|---|
| `make all` | 0 error / 0 warning |
| BIOS boot gate | PASS |
| UEFI boot gate | PASS（史上首次真正引导，见下） |
| reproducible-check | PASS（两次 clean build ELF 字节一致） |
| deep gates | 31/31 |
| WP-12 E2E | 7/14，已知过期门禁（KI-WP10D-05），非本包回归 |

### 本包发现并修复的真实缺陷

- **KI-WP10D-01** SDHCI BAR MMIO 未映射导致间歇 `#PF`（FIXED）
- **KI-WP10D-06** ICH9 RCBA GCS 未映射导致**每次 UEFI 启动必 Panic**
  （FIXED）—— `cr2=0xFED1F410` = RCBA+0x3410，`rip` 落在 `watchdog_init`；
  此前从未发现，因为 UEFI 门禁更早就因 OVMF 路径拼接错误而失败，
  压根没引导到能暴露它的位置
- **幽灵分区子节点资源泄漏**（FIXED）—— 磁盘拔出时 `<disk>pN` 子节点
  未回收，新增 `driver_block_part_unregister_children()`
- **发版链路五个缺陷**（FIXED）：`reproducible-check` 删除 ISO、
  OVMF 路径拼接错误、UEFI 门禁超时、OCSE 介质未入 `dist/`、
  `gen_api_docs` 误删 303 页文档

### 已知问题

- **KI-WP10D-02** SD 卡上执行 ELF：超出本包范围（记录在案）
- **KI-WP10D-03** fork `#GP`：OPEN，先于本包存在
- **KI-WP10D-04** dhtest：环境限制，两次长跑未完成即按指令终止，
  不计为通过也不计为回归；live crypto 证据为 build 605 的
  `cryptotest` 4/4（SHA-256 / AES-128 / HMAC-SHA256 / HMAC-SHA384，PANIC=0）
- **KI-WP10D-05** WP-12 E2E 门禁过期：脚本自 2026-11-17 未维护，
  14 场景中 7 个依赖已被 WP-03/WP-04-fix1 移除的 `oc>` 与
  `/var/log` 假设
- **KI-WP10D-07** 文档工具债：`gen_api_docs` 无法枚举 L1 命令面

### 产物

| 文件 | 大小 | SHA-256 |
|---|---|---|
| `opencube-3.0.0-WP-10d-storage-sd-mmc-and-partition.iso` | 10209280 | `d6957ffd2035b062f6bada924a3faf0ffe042f029f0600e2395ac5d100c5cd0a` |
| `opencube-...-src.zip` | 17173435 | `b68ba34ca1d35f85d7e42e548a12586bdb90d84827f9e720bad4903020e33a20` |
| `opencube-...-update.tar.gz` | 1179461 | `8f83edec3048c14d68a64b5b7dbe0a2a04702d5b8b75c78f632e5110361b1e15` |
| `ocse-...iso` | 5249024 | `7e952ded9b1f72e573dfe7ead19247a4745a23b457b258a7001ef2e02af47a0e` |

## Evidence in this repository

- Closing and inventory reports under `docs/reports/`:

  - `docs/reports/docs/reports/WP-10d-storage-sd-mmc-and-partition-四组件分区表解析盘点报告.md`
  - `docs/reports/docs/reports/WP-10d-storage-sd-mmc-and-partition-存量驱动盘点报告.md`
  - `docs/reports/docs/reports/WP-10d-storage-sd-mmc-and-partition-结项报告.md`
- `evidence/wp-10d-storage-sd-mmc-and-partition/` (21 files); `release-closed-loop-build610.txt` records the Release id, the four assets and the same four SHA-256 digests as the API, plus a round trip of the downloaded ISO:

  - `evidence/wp-10d-storage-sd-mmc-and-partition/four-component-parser-consistency.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/host_part_parser_validation.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/host_test_oc_part_core.c`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/manual-sdhci-adma2.md`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/qemu-cryptotest-build605.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/qemu-sd-blk-rw-test.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/qemu-sd-enumeration.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/qemu-sd-ext4-joint-stress-final.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/qemu-sd-ext4-joint-stress-post-mmio-fix.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/qemu-sd-ext4-joint-stress.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/qemu-sd-hotplug-final.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/qemu-sd-hotplug-post-mmio-fix.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/qemu-sd-hotplug.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/qemu-sd-mbr-gpt-dual-track.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/qemu-sdhci-adma2-trace.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/regression-l1-33of33-build605-RUNLOG.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/regression-l1-33of33-build605.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/regression-strict-matrix-build605.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/release-closed-loop-build610.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/sd-elf-exec-scope.txt`
  - `evidence/wp-10d-storage-sd-mmc-and-partition/sdhci-mmio-mapping-fix.md`

## Assets (Releases API, read on 2026-12-26)

| Asset | Size (bytes) | SHA-256 (Releases API `digest`) |
|---|---|---|
| `ocse-3.0.0-WP-10d-storage-sd-mmc-and-partition.iso` | 5,249,024 | `7e952ded9b1f72e573dfe7ead19247a4745a23b457b258a7001ef2e02af47a0e` |
| `opencube-3.0.0-WP-10d-storage-sd-mmc-and-partition-src.zip` | 17,173,435 | `b68ba34ca1d35f85d7e42e548a12586bdb90d84827f9e720bad4903020e33a20` |
| `opencube-3.0.0-WP-10d-storage-sd-mmc-and-partition-update.tar.gz` | 1,179,461 | `8f83edec3048c14d68a64b5b7dbe0a2a04702d5b8b75c78f632e5110361b1e15` |
| `opencube-3.0.0-WP-10d-storage-sd-mmc-and-partition.iso` | 10,209,280 | `d6957ffd2035b062f6bada924a3faf0ffe042f029f0600e2395ac5d100c5cd0a` |

## Screenshots

None. No screenshot was captured or archived for this release; this page references the evidence files instead of substituting a picture from another build.

---

[← Back to the complete version archive](./index)

