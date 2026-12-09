# WP-10b 存量 NVMe 驱动盘点报告

**工作包**：WP-10b-storage-nvme
**盘点对象**：`ocos/drivers/storage/drv_storage_nvme.c`（826 行）、`drv_storage_nvme.h`（43 行）
**盘点日期**：2026-12-09
**结论摘要**：现有驱动是**功能正确的骨架**——寄存器访问、队列创建、Identify、读写路径都能跑通——但恰好缺本包要求的三项核心能力：**完整 PRP List、真正的多队列并发、MSI-X 中断绑定**。按规约「合规部分严禁重写，只做补齐」，采取**补齐**而非重写。

---

## 一、盘点方法

1. 逐行通读 `drv_storage_nvme.c` 全文 826 行，不凭文件名或注释推断能力。
2. 在 QEMU 10.2.1 下实测真实行为，以运行证据校验代码阅读结论。
3. 解码实际 CAP 寄存器，确认设备能力上限。
4. 对照驱动自述与代码实际行为，找出「自称有但其实没有」的部分。

## 二、实测基线（QEMU `-device nvme`，256 MiB 后端）

```
nvme: found at 00:04.0
nvme: CAP=0x4008200f0107ff
nvme: MQES=2047 DSTRD=0
nvme: VS=0x10400
nvme: controller enabled
nvme: NN=256 namespaces
nvme: NSZE=524288 blocks
nvme: sector_size=512
nvme: I/O queues ready (2 pairs)
```

CAP 解码：

| 字段 | 值 | 含意 |
|---|---|---|
| MQES | 0x7FF = 2047 | 队列最大 **2048** 条目 |
| CQR | 1 | 要求连续队列 |
| TO | 0xF | 就绪超时 7.5 s |
| DSTRD | 0 | 门铃步长 4 字节 |
| MPSMIN | 0 | 最小内存页 **4 KiB**（PRP 页粒度） |
| MPSMAX | 4 | 最大内存页 64 KiB |
| VS | 0x10400 | NVMe 1.4 |

`nvme_test` 实测：

```
[nvme_test] controller init + Identify => PASS
[nvme_test] I/O queue pairs live => PASS
[nvme_test] rw roundtrip lba=524272 count=8 => PASS
  qid=1 size=64 sq_tail=5 cq_head=5
  qid=2 size=64 sq_tail=4 cq_head=4
```

## 三、合规部分（严禁重写，本包一行不动）

以下实现经核对与 NVMe 规范一致，**本包原样保留**：

| 项目 | 说明 |
|---|---|
| 控制器寄存器偏移表 | CAP 0x00 / VS 0x08 / INTMS 0x0C / INTMC 0x10 / CC 0x14 / CSTS 0x1C / NSSR 0x20 / AQA 0x24 / ASQ 0x28 / ACQ 0x30 / 门铃 0x1000，与规范一致 |
| CC 字段 | EN bit0、CSS 3:1、MPS 7:4、AMS 10:9、IOSQES 19:16=6、IOCQES 23:20=4，正确 |
| 门铃偏移公式 | SQ = 0x1000 + 2·qid·(4<<DSTRD)，CQ = 0x1000 + (2·qid+1)·(4<<DSTRD)，正确 |
| 队列大小收敛 | 按 CAP.MQES+1 收敛，避免超限（BUG-0317/BUG-0114 的历史修复），正确 |
| Admin 命令流程 | CID 自增、写 SQE、敲 SQ 门铃、轮询 CQE phase、敲 CQ 门铃，正确 |
| Create CQ / Create SQ 顺序 | 先 CQ 后 SQ，符合规范要求 |
| Create SQ 的 CDW11 | PC=1、CQID 在 31:16，正确 |
| Identify Controller (CNS=1) | opcode 0x06、CDW10=1，正确 |
| Identify Namespace (CNS=0) | opcode 0x06、CDW10=0、NSID=1，正确 |
| NSZE / FLBAS / LBAF.LBADS 解析 | 偏移 0 / 26 / 128+4·(flbas&0xF)+2，正确 |
| 4Kn 拒绝 | LBADS≠9 时明确拒绝而非静默溢出（BUG-0040 修复），正确 |
| CAP.TO 缩放轮询预算 | 避免慢速真实控制器被误判死亡，正确 |
| 禁用/使能超时重试 | 两次机会 + 重写 CC，真实硬件容错，正确 |
| PCI BAR0 I/O 空间检测 | 拒绝 I/O 解码的 BAR0，正确 |
| `OC_DRIVER_DECL` 注册 | 驱动框架身份声明，正确 |
| Flush (0x0A) | NSID=1、无数据，正确 |

## 四、三个硬缺口（本包必须补齐）

### 缺口一：PRP 只有单页，没有 PRP List

**证据（代码）**：

```c
/* submit_io 中 */
cmd.prp1   = (u64)(uintptr_t)d->bounce;
cmd.prp2   = 0;                    /* ← 永远为 0 */
```

```c
/* blk_read / blk_write 中 */
u32 max_per_chunk = NVME_PAGE_SIZE / d->sector_size;   /* = 8 扇区 = 4 KiB */
```

传输被切成 **4 KiB 一块**，每块只用 PRP1 指向一个页，`PRP2` 恒为 0，**从不构建 PRP List**。

**违反的规约条款**：4.3「严禁只实现单页或双页 PRP。必须实现完整的 PRP List（物理区域页链表），支持超过内存页大小的大块 DMA 传输」。

**后果**：任何超过 4 KiB 的传输都被拆成多次独立命令，命令数随数据量线性增长，完全丧失 NVMe 的大块传输能力。

### 缺口二：没有真正的多队列并发

**证据（代码）**：`driver_block_nvme_io_cmd()` 提交一条命令后**原地轮询等待完成**，函数返回才允许下一条：

```c
driver_block_nvme_write(d, driver_block_nvme_sq_db(d, q->qid), q->sq_tail);
u16 want_cid = cmd->cid;
for (u64 i = 0; i < NVME_POLL_CMD_ITERS; i++) {   /* 原地等待 */
    ... if (cid != want_cid) { i = 0; continue; }
    return (sc == 0) ? 0 : -1;
}
```

所谓「round-robin across the pairs」只是**轮流用不同队列串行发**，任一时刻全局只有 **1 条命令在飞**。实测 `sq_tail=5 / cq_head=5` 印证：提交与完成完全同步推进，队列深度恒为 0。

**违反的规约条款**：4.3「严禁只开一个 Admin 队列单打独斗。必须建立至少 2 个以上 I/O 队列（Submission/Completion Queue），并在 Doorbell 寄存器中正确配置」——队列**建了**（2 个），但**没有并发**，队列深度优势完全没用上。

### 缺口三：没有 MSI-X，全靠轮询

**证据（代码自述）**：文件头注释：

```
*  - NVME_NUM_IOQ live I/O queue pairs (qid 1..NVME_NUM_IOQ), 64 deep
*    each, polled (no interrupts).
```

**证据（代码行为）**：`Create CQ` 的 CDW11 只写了 `PC | IEN`：

```c
cmd.cdw11  = NVME_CQ_PC | NVME_CQ_IEN;    /* 没有 IV 字段 */
```

- 从未调用 `bus_pci_irq_alloc()` / `bus_pci_msix_enable()`
- 从未编程 MSI-X 表项
- 从未注册中断处理函数
- `IEN` 位被置 1 却不给向量，等于告诉设备「我要中断」但没告诉它发到哪

**违反的规约条款**：4.3「必须为每个 I/O 队列绑定独立的 MSI-X 中断向量（从 WP-09a 的总线层申请），中断触发后必须在中断上下文安全地处理完成队列（CQ）」；禁止事项「严禁用死循环轮询替代 MSI-X 中断」。

### 设备能力确认（不构成缺口，但决定上限）

实测 `msitest`：`PCI devices: 7  MSI=0  MSI-X=1`，NVMe 控制器（00:04.0）**确实提供 MSI-X 能力**。总线层已暴露 `cap_msix`、`msix_count`、`msix_bar`、`msix_offset` 与 `bus_pci_irq_alloc()`，因此 MSI-X 绑定**可实现**，不是受设备限制而做不了。

## 五、硬编码物理地址扫描

对 `drv_storage_nvme.c` 全文件扫描用作 DMA 基址的字面量：

**结果：未发现硬编码物理地址。**

依据：ASQ/ACQ（`NVME_REG_ASQ`/`ACQ`）、I/O 队列（`q->sq`/`q->cq`）、PRP 缓冲区（`d->bounce`）全部来自 `driver_block_nvme_kmalloc_page_aligned()` → `kmalloc()` 的运行时分配，经 `(u64)(uintptr_t)` 写入寄存器。唯一常量是门铃基址 `0x1000` 与寄存器偏移，这些是**规范定义的寄存器偏移**，不是物理地址。

**规约 4.1 第三条（含硬编码地址必须剥离）：本驱动不适用。**

## 六、处置决定

| 项 | 处置 | 理由 |
|---|---|---|
| 三个缺口（PRP List / 并发 / MSI-X） | **补齐** | 明确的能力缺失，规约要求实现 |
| 上述 16 项合规实现 | **一行不动** | 与规范一致且经实测验证 |
| 轮询等待函数 | **保留并改造** | 中断路径补齐后仍有用途：无 MSI-X 设备时的回退、admin 命令仍然同步 |

**明确不做的事**：不重写控制器初始化流程、不重写寄存器偏移表、不重写 Identify 解析、不重写队列创建与门铃逻辑。新增的是**能力**（PRP List 构建、并发提交/收割、MSI-X 路由），不是替换。

## 七、能力上限约束（影响本包实现方案）

| 约束 | 实测值 | 影响 |
|---|---|---|
| CAP.MQES | 2047（2048 条目） | 队列深度可远超当前 64，本包可提高到 256+ |
| CAP.MPSMIN/MPSMAX | 4 KiB / 64 KiB | PRP 页粒度按 4 KiB（MPS=0），单页 4096 字节 |
| CAP.DSTRD | 0 | 门铃步长 4 字节 |
| **CAP.MQES 与 PRP 无直接关系** | — | PRP List 能力只受 MDTS 与内存限制 |
| MSI-X 表大小 | 由 `msix_count` 决定，需运行时读取 | 队列数不应超过可用向量数 |
