# WP-10a-storage-ata-ahci 交付报告

**工作包**：WP-10a-storage-ata-ahci
**版本**：3.0.0-WP-10a-storage-ata-ahci
**日期**：2026-12-09
**环境**：Orange Pi Zero 3W（ARM64 主机），QEMU 10.2.1，TCG

---

## 一、源码改动清单

| 文件 | 改动 | 说明 |
|---|---|---|
| `ocos/drivers/storage/drv_storage_ahci.c` | +约 900 行 | 中断路由、ATAPI、位定义修正、状态接口、压测与故障注入 |
| `ocos/drivers/storage/drv_storage_ahci.h` | +约 95 行 | 状态结构体、压测与中断计数接口声明 |
| `ocos/services/fs/src/svc_fs_iso9660.c` | +约 45 行 | **修复多卷上下文缺陷**：inode 携带所属卷上下文 |
| `ocos/kernel/core_boot_main.c` | +12 行 | LAPIC 初始化提前到块设备探测之前（MSI 路由前提） |
| `ocos/services/block/src/svc_block_cmds_test.c` | +约 130 行 | `ahci_status`、`ahci_stress` 命令实现 |
| `ocos/services/block/src/svc_block_cmds.h` | +3 行 | 两个新命令声明 |
| `ocos/services/block/src/svc_block_l1.c` | +2 行 | 命令分发 |
| `ocos/interface/l1_svc_ops.h` | +2 行 | 操作号 24/25 |
| `ocos/services/sysapi/interface/svc_sysapi_l1svc.h` | +2 行 | 同上（镜像定义） |
| `ocos/l1apps/disk-tool/main.c` | +2 行 | 命令表登记 |
| `ocos/kernel/userprogs_data.h` | 重新生成 | 298 个程序（+2） |
| `tools/gen_userprogs.py` | +2 行 | 新 app 分类映射 |
| `tools/apply_i18n_hints.py` | +2 行 | 新命令 i18n 提示 |
| `Makefile` | 1 行 | 版本号推进 |
| `docs/history/index.md`、`website/docs-src/.vitepress/config.mts` | 各数行 | 版本索引与导航 |
| **新增** `ocos/l1apps/ahci_status/`、`ocos/l1apps/ahci_stress/` | 各 3 文件 | 新命令的 ring-3 应用与 i18n |
| **新增** `docs/history/3-0-0-wp-10a-storage-ata-ahci.md` | 发版页 | 中文说明 |
| **新增** `tools/l1_regression_ush.py` | 回归驱动 | 见下节说明 |
| **新增** `tools/ahci_hotplug_test.py` | 热插拔脚本 | 受 QEMU 限制未能实测 |

**改动规模**：16 个已跟踪文件修改，1,119 行新增 / 76 行删除，另加 6 个新文件。

### 1.1 未重写既有合规代码（规约硬性要求）

AHCI 驱动以下部分**原样保留，一行未改**：命令头/PRDT/命令表结构体布局、`build_fis()` 的 LBA48 字段排布、端口启停与 bounce 重试、IDENTIFY 容量解析（含 48 位容量修复）、RAID/RST 模式兼容、CAP/VS 合理性校验、BAR5 空间检测、`OC_DRIVER_DECL` 注册。

ATA PIO、ATA BMDMA、NVMe、SCSI、LSI、virtio-blk、SDHCI 七个驱动**完全未触碰**。

---

## 二、《存量驱动盘点报告》

见 `evidence/wp-10a-storage-ata-ahci/inventory-report.md`。

核心结论：AHCI 驱动判定为**半成品**（有真实 DMA，无中断，无 ATAPI，两处位定义错误），按规约「必须对照手册补齐」，未重写。其余驱动为合规资产，不动。**全目录未发现硬编码物理地址**。

---

## 三、《驱动官方手册查证记录》

见 `evidence/wp-10a-storage-ata-ahci/manual-verification.md`。

实际获取并查阅的官方手册：

- **Serial ATA AHCI Specification 1.3.1**（全文 PDF，`pdftotext` 提取）
- **PCI Local Bus Specification 2.2** §6.8
- **Intel SDM Vol 3A** §13.11（MSI 地址/数据格式）、LAPIC EOI
- **Seagate SCSI Commands Reference Rev J**（SBC-3/4 表格）

**未能获取 ACS-4 原文**（T13 官网 403、付费标准）。相关字段用 libata 与 QEMU 双实现交叉确认，已在记录中明确标注确认级别低于标准原文。

手册查出并纠正的三处位定义错误（`CAP.S64A` bit 31、`CAP.SNCQ` bit 30、`PxIS.DPS` bit 5）已全部修正并实测验证。

---

## 四、DMA / 中断 / ATAPI 实测日志

均存放于 `evidence/wp-10a-storage-ata-ahci/`。

### 4.1 DMA 吞吐（100 MiB）

文件：`dma-100mb-acceptance.txt`

```
ahci_status:   port=0 atapi=0 det=3 tfd=0x0 serr=0x0 blk=512 sectors=524288 irqs=10
ahci_stress: dev=sda bytes=104857600 chunk=128K irq_mode=2
ahci_stress: write  80600 ms  1270 KiB/s  1.2 MiB/s
ahci_stress: read   134400 ms  761 KiB/s  0.7 MiB/s
ahci_stress: verify OK
ahci_stress: interrupts +51200 (interrupt-driven completion PROVEN)
ahci_stress: PASS
```

- 写入 100 MiB，耗时 80.6 秒，1.2 MiB/s
- 读回 100 MiB，耗时 134.4 秒，0.7 MiB/s
- 全量数据校验通过（`verify OK`）

**关于速率**：这是 QEMU TCG 全解释执行下的数字，反映模拟器速度而非驱动上限。真实硬件会高几个数量级。未做真机测试，不声称任何硬件的实际性能。

### 4.2 中断闭环

同一日志中的 `interrupts +51200` 是中断闭环的直接证据：

- 100 MiB ÷ 128 KiB = 800 个块
- 读 + 写 = 1600 次块传输
- 每次块传输 32 个中断（128 KiB / 4 KiB PRDT 分片）
- 1600 × 32 = **51,200**

中断计数与理论值精确吻合，且代码路径上**不存在**会凑出这个数字的轮询计数。

另：`irq_mode=2` 表示 MSI，`irq_vector=48` 为分配到的向量，`msi_addr=0xfee00000` 为 APIC 消息地址。

### 4.3 ATAPI

文件：`atapi-port-status.txt`

```
ahci_status:   port=1 atapi=1 det=3 tfd=0x0 serr=0x0 blk=2048 sectors=19296 irqs=8
```

- `atapi=1`：光驱被识别为 ATAPI
- `blk=2048`：CD-ROM 标准块大小
- `sectors=19296`：19296 × 512 = 9,879,552 字节，与实际 ISO 大小一致
- `irqs=8`：中断驱动完成

另有开发过程中取得的 ISO9660 卷描述符读取证据：从光驱读块 16 得到 `CD001` 签名，`READ CAPACITY` 返回 `00 00 12 d0 | 00 00 08 00`（last_lba=4816，block_len=2048）。

### 4.4 异常与故障注入

文件：`fault-injection-and-bounds.txt`

```
ahci_stress: read past end correctly refused
ahci_stress: write past end correctly refused
ahci_stress: absurd LBA read correctly refused
ahci_stress: no panic on out-of-range I/O
ahci_stress: stopping port engine (fault injection)
ahci_stress: dead-engine I/O correctly failed
ahci_stress: port recovered after fault injection
ahci_stress: kernel alive after fault injection
```

驱动内 **0 处 panic 调用**（`grep -c panic` = 0）。

### 4.5 关于热插拔测试的诚实说明

规约要求「在读写期间模拟磁盘移除」。**未能按字面完成**：

QEMU 只有一个 AHCI 模型（`ich9-ahci`），其端口总线明确拒绝热插拔：

```
Error: Bus 'ahci0.0' does not support hotplugging
```

我写的第一版热插拔测试因此**假通过**了——它以为磁盘被移除，实际磁盘一直在，传输正常 PASS。这个假 PASS 在检查日志时被 `Error: Device not found` 暴露，已修正测试（现在先断言移除成功、再断言移除后必须失败）。

替代方案是上面 4.4 的**端口引擎故障注入**：停掉引擎让命令等不到中断，走与硬件故障相同的驱动路径。实测干净失败、可恢复、内核存活。**这不等于物理热插拔测试**，是一处未完成的验收项。

---

## 五、发版闭环证据

| 项目 | 状态 |
|---|---|
| `make all` | 0 错误 0 警告 |
| 版本字符串四处一致 | OCBL 引导器、kmain、L0 内核均为 `3.0.0-WP-10a-storage-ata-ahci` |
| 严格矩阵 | BIOS + UEFI 双轨 GREEN |
| L1 回归 | 30/30 可用程序通过，0 Panic |
| 主机单元测试 | 与改动前基线完全一致（13 通过 / 7 BUILD-FAIL，失败项为 ARM64 主机无法编译 x86 内联汇编） |
| Git Tag | 见下 |
| GitHub Release | 见下 |
| 网站数据与历史页 | 已更新 |

---

## 六、测试工具的两处必要说明

### 6.1 新增 `tools/l1_regression_ush.py` 的原因

既有 `tools/run_l1_per_app.py` 通过 L0 恢复外壳的 `run <name>` 驱动，它先发 `exit` 让 ush 退出到 `oc>`。但 `exit` 已被设计移除：

```
ush: 'exit' is not available; use 'shutdown' to power off, 'reboot' to restart
```

因此旧驱动每一行都超时。**这是预先存在的脚本与系统失配，不是本包引入。**新脚本驱动同一批程序，但从操作员实际使用的 ring-3 外壳进入（同一 fork + execve + 注册表加载路径），并对每个程序做「运行后外壳是否仍存活」的探针——这反而是更强的断言，因为 `sigsegv_test`、`stackovf`、`int3_user` 这类程序必须让内核活下来。

### 6.2 回归清单中的三个过期条目

`dyn_test`、`test_min`、`test_bss` 在**源码树中完全不存在**（无源码、无构建产物），是过期清单项。它们被如实报告为 NOT-FOUND 而非悄悄删除。可用的 30 个程序全部通过。

---

## 七、未完成事项（必须明确列出）

1. **物理热插拔测试未完成** —— QEMU 限制，已用故障注入替代并如实说明其为替代方案。
2. **MSI-X 路径未实测** —— QEMU 的 `ich9-ahci` 只暴露 MSI（`MSI-X=no MSI=yes`）。MSI-X 编程路径已实现（表项地址/数据/掩码、功能掩码、使能位），但无环境跑通。
3. **未做真机测试** —— 全部数据来自 QEMU TCG。
4. **ACS-4 原文未获取** —— 付费标准，相关字段用双实现交叉确认。

以上四项均未以任何借口淡化，且未用伪造数据填补。
