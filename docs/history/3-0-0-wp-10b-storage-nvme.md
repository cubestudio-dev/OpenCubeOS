# 3.0.0-WP-10b-storage-nvme

**发布日期**：2026-12-09
**工作包**：WP-10b-storage-nvme
**主题**：NVMe 的完整 PRP List、多 I/O 队列并发与 MSI-X 中断

---

## 这一版做了什么

上一版打通了 AHCI 与光驱的通道，但 PCIe 上的 NVMe 固态硬盘一直停在「能跑」的程度：一次只能搬一个 4 KiB 页，命令必须一条一条串行等完，完成状态全靠轮询。这一版把 NVMe 真正该有的三件东西补齐。

### 1. 完整的 PRP List

旧实现里 `PRP2` 恒为 0，每次传输被切成 4 KiB 一块。现在按 NVMe 2.0a §4.1.2 实现完整的三态判定：

| 传输规模 | PRP1 | PRP2 |
|---|---|---|
| 不跨页边界 | 首页基址 + 偏移 | 保留（0） |
| 恰好跨一个边界 | 首页基址 + 偏移 | 第二页基址 |
| 跨多个边界 | 首页基址 + 偏移 | **PRP List 指针** |

判定依据是「是否跨页边界」而不是长度——PRP1 偏移非零时，一个页大小的传输也会跨进下一页。

PRP List 的一页放 512 个条目，最后一格留给指向下一页 PRP List 的指针，因此一页可描述 511 个数据页；需要更多时链式接下一页。实测单条命令搬运 **512 KiB（128 个内存页）**，`PRP LIST MULTI-PAGE` 标志出现，说明链式规则真的被用到了。

并且读写路径不再经过 bounce 缓冲与 memcpy——调用方的缓冲区地址直接进 PRP。

### 2. 多 I/O 队列并发

队列从 2 个 64 深提到 **4 个 256 深**。更重要的是不再是「建了但串行用」：`nvme_conc` 测试会连续向所有队列提交、中间不收割，让多条命令同时在各自队列里在途，最后统一收尾并逐个校验数据。

实测 4 个队列全部参与，数据零错。

### 3. 每队列独立的 MSI-X 向量

初始化顺序按 NVMe 2.0a §3.5.2：Set Features(Number of Queues) → 配置 MSI-X → Create CQ → Create SQ。

每个队列从 WP-09a 总线层申请自己的向量，`Create CQ` 时写进 `CDW11.IV`；中断处理函数在中断上下文里按 phase tag 收割对应队列的完成项，写 CQ Head 门铃（这一步同时释放条目并清除中断），不阻塞、不分配内存。

实测 4 个队列拿到 4 个不同向量（48/49/50/51），`interrupts +32 across 4/4 queues` —— 每个队列都在自己的向量上收到中断。

## 一个只有实测才能发现的坑

第一版我把 LAPIC 向量号（48–51）写进了 `CDW11.IV`。MSI-X 表项诊断显示配置完全正确：

```
msix tbl=0xfebb2000 addr=0xfee00000 data=48 ctrl=0x8040
```

使能位已置、掩码已清、地址数据都对。但压测报 `interrupts +0`。

查 NVMe over PCIe Transport 1.0b Figure 7 才明白：**IV 是 MSI-X 表项索引，不是 LAPIC 向量号**。设备去信号表项 48，而我只编程了表项 0–3。改成表项索引后中断立即生效。

静态看代码「每个队列一个不同向量」完全合理，只有真跑起来才会暴露。

## 实测数据（QEMU 10.2.1，TCG）

**PRP List 大块传输（16 MiB，1 MiB 块）**：

```
nvme_stress: bytes=16777216 chunk=1024K queues=4 max_xfer=524288
nvme_stress: write  2620 ms  6253 KiB/s  6.1 MiB/s
nvme_stress: read   4710 ms  3478 KiB/s  3.3 MiB/s
nvme_stress: verify OK (byte-for-byte)
nvme_stress: interrupts +58
nvme_stress: prp_list_used +64  max_single_xfer=524288 bytes
nvme_stress: PRP LIST PATH EXERCISED (>1 page per command)
nvme_stress: PRP LIST MULTI-PAGE (>2 pages per command)
nvme_stress: interrupt-driven completion PROVEN
```

**多队列并发**：

```
nvme_conc: queues=4 chunk=256K each=262144 bytes
nvme_conc: interrupts +32 across 4/4 queues
nvme_conc: per-queue MSI-X vectors PROVEN
nvme_conc: verify OK across all queues
```

**异常注入**：

```
nvme_fault: read past end correctly refused
nvme_fault: write past end correctly refused
nvme_fault: absurd LBA correctly refused
nvme_fault: kernel alive (no panic)
```

## 未做的事

- **没有真机测试。** 所有数字来自 QEMU TCG，反映模拟器速度而不是驱动上限，更不是真实 NVMe SSD 的性能。
- **并发是协作式的。** 调度器单核，并发靠「多队列同时在途」实现，不是多核并行；未做多核验证。
- **未实现 SGL。** 只做了 PRP（PSDT=00），NVMe 也支持 SGL，本包未做，规约也未要求。
- **未把队列压满。** 环深 256 但每轮只提交一条，环回卷边界未测。
- **热插拔未测**（QEMU 的 NVMe 也不支持运行中拔出）。

## 关于由谁做

规约要求核心必须亲自操刀。本包的控制器初始化、PRP List 构建、多队列管理、MSI-X 中断处理全部由我本人完成；我另外派了一个子代理查手册，但它跑超时没有产出，最终**我亲自下载并解析了 NVMe 2.0a 与 NVMe over PCIe 1.0b 的原文 PDF**（分别 5.0 MB / 845 KB），查证记录里的每条规则都标了原文行号。

## 质量门

| 项目 | 结果 |
|---|---|
| `make all` | **0 错误 0 警告** |
| 严格启动矩阵 | **BIOS + UEFI 双轨 GREEN** |
| L1 程序回归 | **30/30 可用程序通过**，0 Panic |
| 驱动内 panic 调用 | **0 处** |
