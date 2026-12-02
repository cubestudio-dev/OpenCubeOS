---
title: wp10d-fix1 — checkupdate 长变更日志字段名兼容
---

# wp10d-fix1: 清单字段名修复 —— 让每一代内核都能读到长变更日志

&gt; **中文**：`checkupdate` 的 v2 长变更日志解析器此前只认 `changes_full`，而新清单写的是 `changes`。本版让解析器同时接受两个名字，并明确了超大值的处理。

## 版本信息

| | |
|---|---|
| **Version** | `wp10d-fix1` |
| **Date** | 2026-10-04 |
| **Release** | [wp10d-fix1](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp10d-fix1) |
| **Assets** | 3（ISO + src zip + OTA 包） |
| **本版 syscall 数** | 39 个 `SYS_*` |

## 新增内容

- **双字段名兼容解析**：v2 长变更日志解析器同时接受 `changes`（规范名）与 `changes_full`（WP-10d 引入的名字），`changes` 优先。
- **超大值显式报错**：超长值返回 `-8`，不再被静默丢弃。
- **`checkupdate_test` 扩展到 12 项**。

## 修复内容

| 层面 | 修复 |
|---|---|
| 内核 | v2 解析器双字段名兼容；超大值不再静默丢弃 |
| 网站 | `update-v2.json` 字段名改回 `changes`，使所有既有内核世代都能重新升级到长变更日志 |
| 文档 | `docs/CONFIG.md` 6.1 节补上双清单字段名说明 |

**验证**：0 错 0 警（`-Wall -Wextra -Werror`）；`config_test` 10/10；`checkupdate_test` 12/12；`tcpcc_test` ALL PASS；本地 HTTP 上两种字段名的端到端 Plan D 验证；BIOS + UEFI（OVMF）启动矩阵通过。

## 实机截图

![wp10d_fix1 启动画面](./wp10d_fix1.png)

*该版本在 QEMU 10.2.1 下的实际启动画面（由该 tag 源码构建）。*

![wp10d_fix1 命令演示](./wp10d_fix1-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **L1SVC**：该层尚不存在。
- **syscall**：39 个 `SYS_*`，本版未新增。

**本版真正的"接口"是 OTA 清单的字段契约**：`changes` 与 `changes_full` 并存、前者优先。它约束的是内核与清单之间的兼容性，而非 syscall 面。

## 打下的基础

**"清单字段名必须与解析器严格对齐"** 这条教训在 3.0.0 被再次踩中并写进发布纪律：wp-severe-fix-and-closure 的 update-chain 验证里，测试清单用了 `sha256`，而生产解析器读的是 `package_sha256`，导致 `update: manifest has no package_url`。修复方式是"让测试清单按生产格式生成"——本版处理的正是同一类问题的早期形态。

## 已知技术债务

- **双名字兼容是过渡方案**：规范名定为 `changes`，但 `changes_full` 永远留在解析器里，属长期兼容负担。
- 本版与 `WP-10d` 的先后关系（同日、后者修前者引入的字段名）说明当时清单格式缺少版本化演进机制。
