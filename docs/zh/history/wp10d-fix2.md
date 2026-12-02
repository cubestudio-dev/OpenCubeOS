---
title: wp10d-fix2 — 电源管理命令与结构化帮助体系
---

# wp10d-fix2: 电源命令与帮助重写 —— 7 个新 L1 接口与按工作包分组的帮助

&gt; **中文**：补齐电源路径（关机/休眠/停机/重启，每条都在 QEMU 实测），并把帮助系统从"按注册顺序列"重写为"AZ 对齐 + 按工作包分组"。

## 版本信息

| | |
|---|---|
| **Version** | `wp10d-fix2` |
| **Date** | 2026-10-04 |
| **Release** | [wp10d-fix2](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp10d-fix2) |
| **Assets** | 3（ISO + src zip + OTA 包） |
| **本版 syscall 数** | 39 个 `SYS_*` |

## 新增内容

**电源管理五条路径**，每条都附实测：

- `shutdown` / `poweroff`：块设备 flush + QEMU/PIIX4 的 ACPI PM1a_CNT（0x604）、Bochs（0xB004）、传统 APM（0xF000）三路回退；QEMU 实测进程 exit 0。
- `suspend` / `sleep`：在 S3 落地前**诚实地**打印 `Suspend not supported (ACPI required).`
- `halt`：打印 `System halted.` 后进 `cli;hlt` 循环；实测串口静默。
- `reboot`：迁到 `kernel/power.c`，8042 + 0xCF9 回退；实测重启后启动横幅重新出现。

**帮助系统重写**：
- 默认与 `-a`：A-Z 列出全部命令，列对齐。
- `-w`：按工作包标签分组（**19 个规范组**），依赖新增的 `shell_register_command_ex` 注册。
- 旧的"按注册顺序列"被退役。

**7 个新 L1 接口（编号 123–129）**：
`power_shutdown` / `power_suspend` / `power_halt` / `power_reboot` + `shell_register_command_ex` / `shell_list_commands_a_z` / `shell_list_commands_by_wp`

## 修复内容

本版以新增为主，修复项集中在一处：**旧的帮助列表按注册顺序输出**，随命令增多完全不可用；被 A-Z 与按工作包分组两种模式取代。

命令面：**170 条命令，129 个 L1 接口**（正文记载）。

**验证**：0 错 0 警；WP-09 回归 18/18 + `dhtest` 5/5 + `cryptotest` 3/3；真实 ata_dma/AHCI/NVMe/virtio-blk 磁盘上的存储测试；e1000e TX/RX 实测；HDA DMA 播放；USB core 5/5（键鼠+存储）；A/B 更新 7/7；双固件启动矩阵。

## 实机截图

![wp10d_fix2 启动画面](./wp10d_fix2.png)

*该版本在 QEMU 10.2.1 下的实际启动画面（由该 tag 源码构建）。*

![wp10d_fix2 命令演示](./wp10d_fix2-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **L1SVC**：该层尚不存在。
- **syscall**：39 个 `SYS_*`，本版未新增 syscall。
- **L1 扩展接口新增 7 个（123–129）**：上列电源四接口 + `shell_register_command_ex` / `shell_list_commands_a_z` / `shell_list_commands_by_wp`。

`shell_register_command_ex(name, fn, help, wp)` 是这一批影响最深远的接口：它让**每条命令自带工作包标签**，从而使 `help -w` 能按工作包分组——这也是 2.0.0 之后 `CONTRIBUTING.md` 要求"新命令必须用 `shell_register_command_ex` + 工作包标签注册"的由来。

## 打下的基础

两个东西活得比本版久：
1. **`shell_register_command_ex` 的"命令即带工作包标签"模型** —— 一直沿用到 3.0.0 的 `OC_SHELL_CMD` 声明体系。
2. **三路回退的关机路径**（ACPI PM1a → Bochs → APM）—— 使关机在 QEMU、真实 BIOS、以及无 ACPI 的环境下都能工作。

## 已知技术债务

- **`suspend` 是显式的空实现**：只打印"不支持"，S3 要等后续批次。这是申报而非隐瞒，但确实是功能缺口。
- **`halt` 是 `cli;hlt` 死循环**：正文未说明多核下的行为；当时是单核设计，属环境假设。
