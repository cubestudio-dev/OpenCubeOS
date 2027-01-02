---
title: "v3.0.0-WP-11c-wired-nics-other — Open Cube OS 3.0.0-WP-11c-wired-nics-other（构建 715）"
---

# v3.0.0-WP-11c-wired-nics-other：Open Cube OS 3.0.0-WP-11c-wired-nics-other（构建 715）

| | |
|---|---|
| **版本** | `v3.0.0-WP-11c-wired-nics-other` |
| **构建** | **715**（推导：Tag 所在提交 `cd8d1c1a8` 的 `git rev-list --count` 为 694，加 21 = 715；Release 名称写同一个数字） |
| **日期** | 2027-01-02（20:04 UTC 发布） |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-11c-wired-nics-other |
| **资产** | 4 个（摘要见下） |

## 概要

Intel 与 Realtek 之外的有线网卡家族（`WP-11c-wired-nics-other`，WP-11 组的最后一个子包）：

- **Broadcom Tigon3（tg3，BCM57xx / 58xx / 59xx）**：完整的 57 项 PCI 标识表、经 PCI 总线层的 MSI / MSI-X（BCM57785 Family Programmer's Guide 57785-PG106-R 第 217、522 页）、带 `tg3_interrupt` 归属判断的 INTx 回退、队列与中断查询接口（`WP-11c-P2-78-tg3-msi-msix-datapath-realhw-pending-RealHW-Pending`）。
- **Broadcom NetXtreme II（bnx2，BCM5706 / 5708 / 5709 铜口）**：新增驱动，固件文件从 `/config/firmware/` 读取（`WP-11c-P2-80-bnx2-copper-firmware-from-disk-realhw-pending-RealHW-Pending`）；SerDes 型号与多向量 RSS 为未修项（第 81、82 条）。
- **Broadcom NetXtreme II 10G（bnx2x）**：芯片识别、固件文件校验与只读共享内存阶段；数据通路未实现，附可行性记录登记（`WP-11c-P2-83-bnx2x-datapath-not-implemented-Open`）。
- **Qualcomm Atheros atl1、atl1c、atl1e、alx**：四个新增驱动（第 79 条）；alx 与 atl1e 与参考驱动一致以单队列、RSS 关闭运行（第 90 条）。
- **Marvell Yukon-2（sky2）**：覆盖 43 个 Yukon-2 PCI 标识的新增驱动（第 84 条）；LED / AFE 修正未修（第 85 条）；11AB:4320（Yukon 第一代）未覆盖（第 89 条）。
- **Aquantia AQC1xx（atlantic）**：新增驱动；MSI-X 下 4 个带 RSS 的 ring pair（第 86 条）；A0、AQC113 及之后与固件 1.x 板卡被拒绝（第 87 条）。
- **ASIX AX88772 / AX88179**：源码级实现，传输接口为 USB 栈预留（第 88 条）。
- **旧的"other"驱动**不再注册永远无法传递帧的 AR81xx / Yukon 网卡（第 77 条，已修复）。
- **依据**：有公开手册处为 A 级，否则为 B 级（Linux 6.12.124 的硬件事实；未复制 GPL 代码）；查找记录、源码合规证明与 Linux 驱动对比见 `docs/reports/`。
- **发现并修复的三处发布链缺陷**（第 92、93、94 条）：fix5 收尾文档带有 15 处边界扫描保留词；站点边界扫描没有扫描任何文件；下载页的历史下载表在 fix5 发版时没有重新生成。
- **问题台账**在发版提交时共 168 条，写本页时 169 条（第 94 条在 Tag 之后发现并修复），旧编号保留（已修复 135、已关闭 10、真机待验 12、环境限制 4、未修 8）。

**仅在 QEMU 上验证**：可模拟网卡（`e1000`、`rtl8139`）为动态验证；新家族为源码核对，真机待验。

## 发行构建的门禁

- `tools/build_release.sh --deep`：干净构建 0 error 0 warning；可复现检查 PASS；BIOS 与 UEFI（q35）引导门禁 PASS；深度门禁 PASS（回归链、WP-12 看门狗日志 E2E 14/14）。
- 在 Tag 所在的树上从头重建四组件：`make all`、`ocbl-bios`、`ocse-elf`、`ocire-kernel`，各 0 error 0 warning。
- 发行 ISO 上的回归链：L1 电池在 pc、q35 与 `rtl8139` 上各 33/33；严格矩阵四轨全绿；全量门禁在 e1000 与 `rtl8139` 上各 35/35；DHCP、ARP、DNS、ICMP、HTTP（wget）；抓取帧的 UDP 校验和全部有效；64 MiB 与 4 × 16 MiB 字节校验各 100%；HTTPS 8/8；SSH ALL PASS；dhtest 5/5。
- 发布链：四个提交逐个推送，各有一次 `success` 工作流运行（53349825268、53349946265、53350074196、53350200681）；推送 Tag 之前 `release_checks.py record` / `tag` 通过；Release 的四个资产的服务端摘要与本地文件相等。
- 发行构建脚本的那次运行通过了前四道门禁（干净构建、可复现检查、引导门禁、深度门禁），在发布数据一步因历史数据检查过期而停止；其余步骤逐项运行并记录（`evidence/wp-11c-wired-nics-other/release-build.txt`）。在收尾提交上的从头到尾的一次完整运行记录在 `evidence/wp-11c-wired-nics-other/release-chain.txt` 第 10 节。

## Tag 之后（收尾）

- Tag 之后的提交只含文档、站点数据与工具——`0ac9da245` 之后系统源码没有改动；四个资产即 Tag 所在提交的资产。
- 官网：以 `a6e1c93f7` 的树发布（gh-pages `382c164e1`；Pages 构建运行 53353197453 success）；线上站点写明本版本与构建号。
- 下载区：本版五个文件写入 `downloads/`；上一版的文件复制到历史下载区，并按其 `downloads/` 名称再保留一个发版周期（`tools/archive_downloads.py`）；历史区现为 8 个版本 36 条路径。
- 发行 ISO 的更新回环：在 QEMU 中启动（BIOS 与 UEFI），对线上更新源执行 `checkupdate`，两种模式均回答 `Current version is up to date.`。
- 线上核对、Wiki 同步、凭据痕迹扫描（扫描 15,010 MiB，两枚凭据的值出现 0 次）与边界扫描：`evidence/wp-11c-wired-nics-other/release-chain.txt` 与 `release-boundary-scan.txt`。
- 结项报告：`docs/reports/WP-11c-wired-nics-other-结项报告.md`（中文），含如实申报——bnx2x 数据通路未实现、台账中的未修项，以及只在模拟器中运行过的部分。

## 资产

| 资产 | 字节 | SHA256 |
|---|---|---|
| `opencube-3.0.0-WP-11c-wired-nics-other.iso` | 10412032 | `6e3c16e089be0edecd0de963d5884c725e4842867a5cdbe088e9dfac2216b0bb` |
| `ocse-3.0.0-WP-11c-wired-nics-other.iso` | 6658048 | `2e705ca5757ab0e69c58c17f19d55d04efaf4f602806df1ec1cc2f1fba1928d8` |
| `opencube-3.0.0-WP-11c-wired-nics-other-src.zip` | 18938721 | `28afbe4b7437c1ec502c40d0ea0bffb7d6fb07ef58bb24159159ee502164f3ed` |
| `opencube-3.0.0-WP-11c-wired-nics-other-update.tar.gz` | 1257313 | `1c8bf2fa1bd74c774fbf40b027b768a7b7aed981877ce59aa12b6de8e60cb90a` |

## 发行说明（原样引自 GitHub Release）

> 原样复制自上述 Release；仅降低标题级别以嵌入本页。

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
