---
title: "v3.0.0-WP-11a-intel-wired-nic — Open Cube OS 3.0.0-WP-11a-intel-wired-nic (build 628)"
---

# v3.0.0-WP-11a-intel-wired-nic：Open Cube OS 3.0.0-WP-11a-intel-wired-nic (build 628)

| | |
|---|---|
| **版本号** | `v3.0.0-WP-11a-intel-wired-nic` |
| **构建号** | **628**（Release 所写；Tag 所在提交 `5e8a5daed` 的 `git rev-list --count` 为 607，+ 21 = 628）。 |
| **日期** | 2026-12-18 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-11a-intel-wired-nic |
| **资产** | 4 个（见下表，含 SHA-256） |

## 摘要

构建 **628**（`git rev-list --count HEAD` + 21 推导，非手写）。

**Intel 有线网卡**：寄存器常量逐条可追溯到手册地址与行号——e1000e（82574 Rev 3.3 - 2 队列 + RSS；82583V Rev 2.6 - 1 队列）、igb（16 队列，0x40 步长）、ixgbe（RETA 0x0EB00）、i40e（XL710 Rev 2.8）、ice（E810 613875 Rev 2.8）。ice 数据通路完整（QENA_REQ/QENA_STAT 使能队列、256 位 QRX_CONTEXT、TAIL doorbell、描述符 DD 完成）。i40e 不再硬编码队列基址：`PFLAN_RX_QALLOC`/`PFLAN_TX_QALLOC` 在探测时读取，且只在 VALID 置位时采信。ice、igb、ixgbe 增加了 S3 恢复钩子，各自只重放能合法重建的内容。

**缺失芯片，按依据级别分开陈述**：

- I217-LM / I217-V：**A 级**——I217 数据手册（257741）的寄存器表与驱动的 82574 偏移逐字段比对，全部一致，因此 I217 是设备 ID 扩展而不是新布局。
- I218-V / I218-LM：**B 级**——没有 I218 手册，按同系列硬件原则支持并明确标注真机待验。
- E835：**B 级，已实现**——Intel 只发布了四页产品简介，没有寄存器手册；按简介的 800 系列兼容性声明与 Linux 硬件原则从零编写（Apache-2.0，**未复制 GPL 源码**）；**不**声称 RSS 与 MSI-X。

**两个真实协议缺陷，已修复**：

1. 入站 SSH 关键路径上的同步 UART 日志：SERVICE_REQUEST 到 SERVICE_ACCEPT 之间 **426,960 tick**，   正落在客户端 420 s 认证超时处；把整个会话的日志延迟写入环形缓冲后，握手从 456,000 tick 降到 **29,180 tick（约 3 s）**。
2. `sshd` 向活动会话自己的连接发送了第二个 SSH banner，客户端因此以 `Invalid packet blocking` 中止；   单会话探测现在比较连接身份，不再碰活动会话，真正不同的对端仍被拒绝。

SSH 客户端原先每次阻塞读只有 800 tick（8 s）空闲预算，短于 TCG 下 NEWKEYS 之后应答所需时间；现为 `SSH_RECV_IDLE_TICKS = 1500`，且是每收到一字节就重置的空闲计时，死对端仍有界。服务器方向现在也通过。

**最终 ISO 上的门禁**：HTTPS E2E **8/8 PASS**；SSH 双向 **5/5 PASS**；L1 回归 **33/33**；严格双轨 BIOS + UEFI GREEN；`make all` 0 error 0 warning。

**如实说明**：早先的 "HTTPS 7/7" 是不能失败的判定式造成的**假阳性**，已在 `KNOWN_ISSUES.md` （KI-WP11A-16）撤回；QEMU 的用户态 netdev 下 `max_queue_num` 恒为 0，无法演示 e1000e RX 多队列（KI-WP11A-09），MSI-X、RSS 与 TX 轮转**已**证明；TCG 下 64 MiB 单流吞吐 0.116 MiB/s、4×16 MiB 为 0.450 MiB/s，均 100% 字节校验（KI-WP11A-10）；E835、I218 与 XL710 级 i40e 的寄存器偏移仍**真机待验**。

## Release 正文（英文原文）

Release 正文为英文，全文不改写，见上方 Release 链接；本页只做上面的中文摘要。

## 仓库内的证据

- `docs/reports/` 下的结项、存量驱动盘点与手册查证记录：

  - `docs/reports/docs/reports/WP-11a-intel-wired-nic-存量驱动盘点报告.md`
  - `docs/reports/docs/reports/WP-11a-intel-wired-nic-结项报告.md`
  - `docs/reports/docs/reports/WP-11a-intel-wired-nic-驱动官方手册查证记录.md`
- `evidence/wp-11a-intel-wired-nic/`（40 个文件）。注意：`release-artifacts-build615-sha256.txt` 记录的是**构建 615** 的产物哈希；Release 资产是构建 628，下表四个摘要都不在该文件中。该目录里的门禁日志文件名带的是构建 614 与 615；Release 正文写明其门禁表是在最终 ISO 上跑的。

  - `evidence/wp-11a-intel-wired-nic/ci-green-final-run.txt`
  - `evidence/wp-11a-intel-wired-nic/e1000-family-test.log.txt`
  - `evidence/wp-11a-intel-wired-nic/e1000e-counters-after-ping.log.txt`
  - `evidence/wp-11a-intel-wired-nic/e1000e-dualqueue-rss.log.txt`
  - `evidence/wp-11a-intel-wired-nic/e1000e-hw-stats.log.txt`
  - `evidence/wp-11a-intel-wired-nic/four-component-zero-warning-build.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-8of8-final.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-8of8.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-https_eof_server.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-https_kernel.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-https_kernel_observe.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-https_observe.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-https_server.log.txt`
  - `evidence/wp-11a-intel-wired-nic/https-e2e-summary.log.txt`
  - `evidence/wp-11a-intel-wired-nic/igb-counters-after-ping.log.txt`
  - `evidence/wp-11a-intel-wired-nic/igb-family-test.log.txt`
  - `evidence/wp-11a-intel-wired-nic/igb-hw-stats.log.txt`
  - `evidence/wp-11a-intel-wired-nic/l1-regression-33of33.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-arp-dhcp-dns-icmp.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-http-full-body.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-https-fail-honest.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-https-real-2of8-harness.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-https-real-2of8-kernel.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-https-real-2of8-server.log.txt`
  - `evidence/wp-11a-intel-wired-nic/proto-ssh-client-direction-pass.log.txt`
  - `evidence/wp-11a-intel-wired-nic/regression-l1-33of33-build614-final.txt`
  - `evidence/wp-11a-intel-wired-nic/regression-l1-33of33-build614-postrollback.txt`
  - `evidence/wp-11a-intel-wired-nic/regression-l1-33of33-build614.txt`
  - `evidence/wp-11a-intel-wired-nic/release-artifacts-build615-sha256.txt`
  - `evidence/wp-11a-intel-wired-nic/release-build-deep-build615.log.txt`
  - `evidence/wp-11a-intel-wired-nic/ssh-g11a-e2e-ALLPASS.log.txt`
  - `evidence/wp-11a-intel-wired-nic/strict-dual-track-BOTH-GREEN.log.txt`
  - `evidence/wp-11a-intel-wired-nic/strict-matrix-bios-uefi-postrollback.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-4x16mib-igb-final.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-4x16mib-igb-peer.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-4x16mib-igb.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-single-64mib-igb-final.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-single-64mib-igb-peer.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-single-64mib-igb-verified.log.txt`
  - `evidence/wp-11a-intel-wired-nic/thru-single-64mib-igb.log.txt`

## 资产（Releases API，2026-12-26 读取）

| Asset | Size (bytes) | SHA-256 (Releases API `digest`) |
|---|---|---|
| `ocse-3.0.0-WP-11a-intel-wired-nic.iso` | 6,533,120 | `560042f77c2a77a536957966e6ec55c7ea6f20f1c898519024340d72229b686b` |
| `opencube-3.0.0-WP-11a-intel-wired-nic-src.zip` | 17,330,971 | `bc8dcfa9bf4c757d946b22c31a1b0c413d1bd468433d94574842d69871270d0f` |
| `opencube-3.0.0-WP-11a-intel-wired-nic-update.tar.gz` | 1,199,331 | `bc67ddecc2af92c95bcdfac59ab3dddb9f9f96036199bab0448bcdca69c5312a` |
| `opencube-3.0.0-WP-11a-intel-wired-nic.iso` | 10,262,528 | `55fdde96f43ec1b973414a7dbfdd77fd94e021b86cbed8493c3800c5bfe43acf` |

Release 正文写 ISO 为 10,262,528 B，与表中 API 大小一致；正文写的 src.zip 大小（"17,320,290 B"）与当前资产的 API 大小（17,330,971 B）不同。四个当前摘要以表中 API `digest` 值为准。

## 截图

无。该版本没有采集或留存截图；本页引用证据文件，不用其他构建的画面代替。

---

[← 返回历史大区索引](./index)

