<!-- SPDX-License-Identifier: Apache-2.0 -->
# 网卡点亮手册

## 系列

| 驱动 | PCI ID（系列） | QEMU | 命令 | 测试 |
|--------|------------------|------|---------|------|
| e1000 | 8086:100e 等 | `-device e1000`（默认） | `ifconfig` | 通过 dhcp 运行 `dhcptest` |
| e1000e | 8086:10d3 等 | `-device e1000e` | `e1000e` | `e1000e_test` |
| igb | 8086:1533 时代 |（直通） | `igb` | `igb_test` |
| ixgbe | 8086:10fb 时代 |（直通） | `ixgbe` | `ixgbe_test` |
| rtl8139 | 10ec:8139 | `-device rtl8139` | `rtl8139` | `rtl8139_test` |
| rtl8169 系列 | 10ec:8168/8125/8126/810x |（真实硬件） | `rtl8168`/`rtl8125`/`rtl8126`/`rtl810x` | `*_test` |
| BCM57xx | 14e4:16xx 时代 |（真实硬件） | `bcm57xx` | `bcm57xx_test` |

## Realtek 有线网卡系列（3.0.0-WP-11b）

| 驱动 | 芯片 | PCI ID | 命令 | QEMU 模型 |
|------|------|--------|------|-----------|
| `rtl8139` | RTL8139/8100 系列，非 Plus 模式 | 10ec:8139、10ec:8138、1113:1211 | `rtl8139`、`rtl8139_test` | `-device rtl8139`（已动态测试） |
| `rtl8168` | RTL8169/8110、RTL8168B..FP、RTL8111、RTL8101/8102E/8105E/8106E(S)/8107E、RTL8401/8402/8411 | 10ec:8169、8168、8167、8161、8162、8129、2502、2600、8137，以及主线所列兼容卡（1186:4300/4302、1259:c107、16ec:0116、1737:1032、10ff:8168、0001:8168） | `rtl8168`、`rtl8168_test` | 无（仅源码级审查，真机待验） |
| `rtl8125` | RTL8125A/B/BP/D（2.5GbE） | 10ec:8125、10ec:3000 | `rtl8125`、`rtl8125_test` | 无（真机待验） |
| `rtl8126` | RTL8126A（5GbE） | 10ec:8126 | `rtl8126`、`rtl8126_test` | 无（真机待验） |
| `rtl810x` | RTL810x 百兆 | 10ec:8136、10ec:8137 | `rtl810x`、`rtl810x_test` | 无（真机待验） |

`rtl8168`、`rtl8125`、`rtl8126`、`rtl810x` 是同一个 C+ 描述符环驱动
（`ocos/drivers/net/drv_net_rtl8169.c`）的四个 ring-3 入口。

- 中断：所有系列都经 WP-09a 总线层绑定（`bus_pci_irq_alloc` /
  `bus_pci_irq_alloc_intx`）；模式由能力表决定（MSI-X / MSI / INTx），
  驱动不做假设；绑定失败如实显示为 `polling`，绝不会把失败说成
  “中断已工作”。RTL8139 与 RTL8169..8168B 只有 INTx。
- 队列：RTL8168H、RTL8125B/BP/D、RTL8126A 以 4 个 RX 队列 + RSS
  （40 字节密钥、128 项重定向表）启动；其余芯片单队列。芯片对
  队列数/RSS 控制寄存器读回不一致时，驱动回退到单队列并在状态行说明。
- `ifconfig hw aa:bb:cc:dd:ee:ff` 通过当前驱动写入站点地址（读回校验）。
- `<rtl 系列>_test mq on|off` 让所有在线的 RTL8168/8125/8126/810x 芯片
  切换队列布局 —— 这是多队列路径异常时的逃生口（下一个轮询周期生效）。

**硬件验证状态**：只有 `rtl8139` 有 QEMU 模型并做了动态测试。C+ 驱动
的其余部分（MSI/MSI-X 绑定、4 RX 队列 + RSS、校验和判定、VLAN 标签
计数、统计计数器、8125BP/D 与 8126A 寄存器布局）只对照 Realtek 官方
手册与 Linux / 厂商参考源码做了审查，均为**真机待验**。

## 点亮顺序

1. `lspci` 显示网卡；系列初始化程序会绑定它。
2. `ifconfig` 显示接口 + MAC；`nicstat` 显示计数器。
3. `dhcp`（或静态 `ip`/`ifconfig` 配置）。
4. `ping 10.0.2.2` 然后 `dns example.com` 然后 `wget <host>`。
5. 门禁：`nic_rw_test`、`tcptest`、SSH/HTTPS 端到端测试。

## 两个实例之间的环回

共享 socket/udp 多播上的两个 QEMU 实例为网卡测试构成了一个真实的双节点网络 - `*_test` 命令同时针对单节点和对等场景编写。

## 注意事项

- RX 校验和链：任何网卡变更都会重新运行 `tcpstats` + `tcptest`
  （双补码 Bug 正好藏在那里）。
- 链路状态轮询与中断因系列而异；`link_status` 操作是契约。
