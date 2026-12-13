# 存量驱动审查报告

审查对象：`ocos/drivers/storage/` 下 SCSI / LSI 53C895A / virtio-blk 存量驱动
审查基线手册：VIRTIO 1.2（`virtio-v1.2-cs01`, 01 July 2022）、SPC-3、SBC-3、LSI 53C895A Programming Guide
审查性质：**只读代码审查**。未修改任何 `.c/.h`，未运行 `make` / `qemu` / `git commit` / `git checkout`。
本文件是本次任务唯一写入的文件。

> 关于任务标题中的 **SAS**：全树不存在 SAS 驱动（见 §5.1），故本报告的实际审查范围为 SCSI 核心、LSI 53C895A SCSI HBA、virtio-blk 三者。

---

## 1. 审查范围与方法

### 1.1 实际读取的文件（逐文件行数）

`file:line` 均指 `/root/ocwork/work/` 工作树内的相对路径。行数由 `wc -l` 实测于审查当时。

| 文件 | 行数 | 读取程度 | 在本报告中的作用 |
|---|---|---|---|
| `ocos/drivers/storage/drv_storage_scsi.c` | 956（审查时）/ 973（修复后） | 全文 | SCSI 核心：CDB 构造、解析、HBA 注册、块层挂钩、`scsi_stress` |
| `ocos/drivers/storage/drv_storage_scsi.h` | 272 | 全文 | SCSI 核心对外接口与常量 |
| `ocos/drivers/storage/drv_storage_scsi_lsi.c` | 718（审查时）/ 606（诊断代码清除后） | 全文 | LSI 53C895A HBA：SCRIPTS 构造与执行、IRQ 处理 |
| `ocos/drivers/storage/drv_storage_scsi_lsi.h` | 150（审查时）/ 137（诊断字段清除后） | 全文 | 寄存器偏移、位定义、`scsi_lsi_state_t` |
| `ocos/drivers/storage/drv_storage_virtio_blk.c` | 1620（审查时）/ 1647（修复后） | 全文 | virtio-blk 双传输（Modern / Legacy） |
| `ocos/drivers/storage/drv_storage_virtio_blk.h` | 31 | 全文 | virtio-blk 对外接口 |
| `ocos/drivers/storage/drv_storage_api.h` | 117 | 相关片段 | `driver_block_device_t.sectors` 容量字段 |
| `ocos/services/block/src/svc_block_drivers.c` | 355 | 相关片段 | 块层读写路径（容量校验的有无） |
| `ocos/services/block/src/svc_block_part.c` | 468 | 相关片段 | 唯一存在的容量边界比较 |
| `ocos/services/camera/src/svc_camera_cmds_scsi.c` | 346 | 相关片段 | `scsi_cdb_read_capacity16()` 的第二个调用方 |

审查目标六文件合计 **3747 行**（审查当时）；含辅助文件总计读取 **5033 行**。

> **行号基准说明**：报告正文的 `file:line` 引用以**审查当时**的行号为准（与 §3.1「发现时位置」一致）。审查结束后 Lead 修复了 N-1/N-2/N-3 并清除了临时诊断代码，上述四文件行数随之变化，部分引用已偏移。凡涉及修复后位置的表述，均已单独标注「当前状态」并给出复核实测行号；未标注者即为审查当时行号。

### 1.2 手册基线（本地副本，均逐条 `grep -n` / `sed -n` 复核后才引用）

| 手册 | 本地路径 | 行数 |
|---|---|---|
| VIRTIO 1.2 | `/root/ocwork/manuals/virtio-1.2.txt` | 15421 |
| SPC-3 | `/root/ocwork/manuals/SPC-3.txt` | 27349 |
| SBC-3 | `/root/ocwork/manuals/SBC-3.txt` | 14745 |
| LSI 53C895A | `/root/ocwork/manuals/LSI-53C895A.txt` | 16546 |

### 1.3 方法

1. **逐文件通读**六个目标文件，不做抽样；对每个规范判定点回到源码确认 `file:line`。
2. **每一条规范引用都写前复核**：对拟引用的手册行号先用 `grep -n` 定位章节标题、再用 `sed -n` 读原文，确认标题与正文对得上才写入本报告。本报告不引用任何"凭记忆"的手册行号。
3. **规范符合性判定只依据手册原文**，不依据源码注释。源码注释中对"手册要求"的转述被视为**待验证主张**，与手册原文逐条比对（由此发现的注释与手册不符之处见 §3.3 编号 C-3、C-4）。
4. **区分"规范不合规"与"临时诊断代码"**：`drv_storage_scsi_lsi.c` 中的 `lsi_wedge` / `lsi_dbg: WEDGE` / `live_*` 直读寄存器 / `last_*` 锁存，是 Lead 为定位失败点加入的**临时诊断代码**，单独列于 §3.2，**不计入合规矩阵的不合规项**。
5. **证据与代码分离**：实测日志（§5.2 存疑项 Q-1、Q-2 中引用）只用于说明"哪条规范在真实运行中确实被触发/未被触发"，不用于推断规范要求。
6. 判定用词：**合规** = 手册要求已被满足且能在源码中指出满足点；**不合规** = 手册明确要求（MUST / MUST NOT / shall）而源码未满足；**部分合规** = 要求仅在部分路径/部分条件下满足。凡证据不足以判定者一律进 §5，不写"大概/可能/应该"。

### 1.4 关于本轮未覆盖的相邻文件（如实声明）

`drv_storage_ahci.c/.h`、`drv_storage_ata.c/.h`、`drv_storage_ata_dma.c/.h`、`drv_storage_nvme.c/.h`、`drv_storage_sdhci.c/.h`、`drv_storage_disk_setup.h`、`drv_storage_api.h`（除 `:53` 容量字段）**未纳入本次审查**。任务指定的手册基线（VIRTIO/SPC-3/SBC-3/LSI）不覆盖这些驱动的协议，纳入会造成无基线判定。

---

## 2. 逐条合规矩阵表

编号规则：`V-*` = VIRTIO 1.2 条款；`S-*` = SPC-3 / SBC-3 条款；`L-*` = LSI 53C895A 条款。
"原文要求（英文摘录）"为手册原文逐字摘录；"依据"只写手册定位与源码定位，不写推测。

| 编号 | 规范条款 | 原文要求（英文摘录） | 现存实现位置 file:line | 判定 | 依据 |
|---|---|---|---|---|---|
| V-01 | VIRTIO 1.2 §2.1 设备状态字段 | "The driver MUST NOT clear a device status bit. If the driver sets the FAILED bit, the driver MUST later reset the device to recover from this failure." (`virtio-1.2.txt:1083`) | `drv_storage_virtio_blk.c:356-366`（`virtio_blk_status_set/get`，置位语义）、`:605`/`:626`/`:636`/`:643`/`:661`/`:684` 置 FAILED、`:555-563`/`:712-723` 复位 | 合规 | 状态写入一律为"读回当前值后按位置位"的形式（不整写常量），未出现清位写入；置 FAILED 后均经 `virtio_blk_reset_modern()` 复位（`:555-563`，`:717` 为 teardown 调用点） |
| V-02 | §2.2.1 特性位 | "The driver MUST NOT accept a feature which the device did not offer, and MUST NOT accept a feature which requires another feature which was not accepted." (`:1117`) | Modern：`drv_storage_virtio_blk.c:596-613`；Legacy：`:819-829` | 合规 | 两传输均先读设备特性，再仅对设备已 offer 的位执行按位或（`want_lo`/`want_hi` 累加）（`:597-598`、`:819-829`），无硬写未 offer 位 |
| V-03 | §2.2.3 Legacy 设备识别 | "Transitional Drivers MUST detect Legacy Devices by detecting that the feature bit VIRTIO_F_VERSION_1 is not offered." (`:1132`） | `drv_storage_virtio_blk.c:603-608`（Modern 必须 offer VERSION_1）、`:1079-1106`（`virtio_blk_pci_find` 按 Device ID 分流，注释在 `:1090-1091`） | 部分合规 | Modern 路径正确要求 VERSION_1 已 offer；但传输分流实际依据 **PCI Device ID**（`:1079-1106`：`0x1040..0x107F` 现代、`0x1001` legacy），而非按 §2.2.3 的字面方式（读特性位）判定。对 transitional 设备 ID 分流与手册不完全等价。该差异本身不构成不合规（ID 分流是 transitional 设备的常规识别方式，且与 §4.1.2 的 ID 表一致），故仅记"部分合规"，不另立不合规项 |
| V-04 | §2.4.2 复位完成判定 | "The driver SHOULD consider a driver-initiated reset complete when it reads device status as 0." (`:1182`) | `drv_storage_virtio_blk.c:555-563`（`virtio_blk_reset_modern`：写 0 后轮询状态读到 0，`VIRTIO_BLK_TIMEOUT_TICKS` 为界）、`:712-727` | 合规 | 复位后确实以"读回 0"为完成条件，且有界 |
| V-05 | §2.5.1 配置空间读取 | "Drivers MUST NOT assume reads from fields greater than 32 bits wide are atomic, nor are reads from multiple fields: drivers SHOULD read device configuration space fields like so:" (config_generation 夹逼) (`:1200-1208`) | `drv_storage_virtio_blk.c:691-710`（`virtio_blk_capacity_modern`） | 合规 | 严格按 `before / 读两个 32 位半字 / after` 循环，`after != before` 重试，16 次上限（`:704-709`） |
| V-06 | §2.7 队列尺寸 | "Queue Size value is always a power of 2. The maximum Queue Size value is 32768." (`:1332-1333`) | `drv_storage_virtio_blk.c:648-657`（clamp 到 `VIRTIO_BLK_QUEUE_SIZE_MAX 32768u`、向下取 2 的幂后回写）；`:836-842`（legacy 拒绝 `qsz==0 \|\| qsz > 32768`） | 合规 | Modern 主动 clamp 并回写；Legacy 拒绝越界值 |
| V-07 | §2.7.1 队列各部件对齐 | "The driver MUST ensure that the physical address of the first byte of each virtqueue part is a multiple of the specified alignment value in the above table." (`:1339`) | Modern：`drv_storage_virtio_blk.c:532-549`；Legacy：`:778-794` | 合规 | 表（`:1326-1329`）要求 desc 16 / avail 2 / used 4。Modern 三块各自 `kmalloc_page_aligned_tracked` 独立分配（`:534-547`），页对齐必然满足三种对齐；Legacy 单块页对齐分配后 `used_off` 再向上页对齐（`:781-782`），avail 紧接 desc 之后（desc 大小 `qsz*16` 为 16 的倍数，故 avail 满足 2 字节对齐） |
| V-08 | §2.7 队列部件尺寸 | 表 `:1326-1329`：Descriptor Table `16∗(Queue Size)`；Available Ring `6 + 2∗(Queue Size)`；Used Ring `6 + 8∗(Queue Size)` | `drv_storage_virtio_blk.c:534-547`（`qsz*16`、`6+qsz*2`、`6+qsz*8`）；`:780-784`（`avail_size`、`used_size`、`total`） | 合规 | 三处尺寸表达式与手册表逐项一致 |
| V-09 | §2.7.4.2 消息分帧 | "The driver MUST place any device-writable descriptor elements after any device-readable descriptor elements." (`:1406`) | `drv_storage_virtio_blk.c:893-981`（desc[0] header 只读 → desc[1] 数据（读请求时置 `VIRTQ_DESC_F_WRITE`）→ desc[2] status 置 WRITE） | 合规 | 请求头在前，设备可写的数据/状态描述符在后；FLUSH 路径（无数据描述符）同样把 status 放在 header 之后 |
| V-10 | §2.7.13.3.1 更新 idx 前的屏障 | "The driver MUST perform a suitable memory barrier before the idx update, to ensure the device sees the most up-to-date copy." (`:1760`) | `drv_storage_virtio_blk.c:948-957` 区段（`__asm__ volatile("" ::: "memory")` 后写 `avail->idx`，再 `virtio_blk_notify`）；消费 used 前亦有屏障（`:962-968` 区段） | 合规 | 编译器屏障位于 idx 写之前，notify 在 idx 写之后 |
| V-11 | §3.1.1 设备初始化 8 步 | 步骤 1 复位、2 ACK、3 DRIVER、4 读写特性子集、5 "Set the FEATURES_OK status bit. The driver MUST NOT accept new feature bits after this step."(`:2405`)、6 重读状态、7 设备特定设置、8 DRIVER_OK | `drv_storage_virtio_blk.c:566-689`（Modern：`:580` 复位 → `:586` ACK\|DRIVER → `:590-613` 特性 → `:616-628` FEATURES_OK + 重读 → `:632-677` 队列 → `:679-686` DRIVER_OK）；Legacy 走 §3.1.2 变体 `:799-867` | 合规 | 八步顺序与手册一致；`:610-613` 特性写入全部发生在 FEATURES_OK（`:618`）之前，之后无特性写入 |
| V-12 | §3.1.1 步骤 5/6 的 FEATURES_OK 校验 | 步骤 6 要求重读状态确认设备未清除 FEATURES_OK | `drv_storage_virtio_blk.c:620-628` | 合规 | 写 FEATURES_OK 后重读，`& FEATURES_OK == 0` 即置 FAILED 并返回 -1 |
| V-13 | §3.1.1 DRIVER_OK 前不得通知队列 | "The driver MUST NOT send any buffer available notifications to the device before setting DRIVER_OK." (`:2414`，原文位于 §3.1.1 序列之后) | `drv_storage_virtio_blk.c:679-687`（DRIVER_OK 在前）→ 首次 notify 只发生在 `:957`（`xfer_locked` 内，仅在 `d->ready` 后可达） | 合规 | `d->ready` 在 `:687` 才置 1，所有 notify 路径经 `:989-996` 的 `d->ready` 门控 |
| V-14 | §3.3.1 设备清理 | "Thus a driver MUST ensure a virtqueue isn't live (by device reset) before removing exposed buffers." (`:2449`) | `drv_storage_virtio_blk.c:712-727`（`virtio_blk_teardown_modern`：先复位等待状态 0，再释放三块队列内存） | 合规 | 释放顺序正确：复位 → 等状态 0 → `kfree` |
| V-15 | §4.1.2 / §4.1.2.2 PCI 发现与匹配 | §4.1.2 `:2474`；§4.1.2.2 Driver Requirements `:2505` | `drv_storage_virtio_blk.c:1079-1106`（`vendor_id != 0x1AF4` 跳过；modern `0x1040..0x107F` 且子类型 2；legacy `0x1001`） | 合规 | Vendor ID 与 Device ID 匹配逻辑符合 §4.1.2 的 ID 表；未对 Revision ID 作硬性假设（§4.1.2.3 `:2513` 的 Revision 0 是**设备**要求） |
| V-16 | §4.1.3 64 位字段的可分半访问 | "64-bit fields are to be treated as two 32-bit fields, with low 32 bit part followed by the high 32 bit part." (`:2523-2524`，§4.1.3 标题见 `:2519`) | `drv_storage_virtio_blk.c:691-710`（capacity 按两个 `vmmio_r32` 组合） | 合规 | 读侧严格按两半处理，低半在前 |
| V-17 | §4.1.3.1 访问宽度 | "the driver MUST use 8-bit wide accesses for 8-bit wide fields, 16-bit wide and aligned accesses for 16-bit wide fields and 32-bit wide and aligned accesses for 32-bit and 64-bit wide fields. For 64-bit fields, the driver MAY access each of the high and low 32-bit parts of the field independently." (`:2527-2529`) | `drv_storage_virtio_blk.c:689-691`（三处队列地址写入）→ 访问器 `:350-366` | 不合规（已修复） | 发现时 `vmmio_w64` 为单次 64 位写（`:353`），违反只允许半字访问的规则；修复后 `vmmio_r64`/`vmmio_w64` 改为低/高 32 位两次访问，并注明"deliberately no single-shot 64-bit reader/writer"，现符合 §4.1.3.1。详见 §3.1 N-1 |
| V-18 | §4.1.4.1 / §4.1.4.3 能力结构与 common_cfg | §4.1.4.1 Driver Reqs `:2629`；§4.1.4.3 布局 `:2645`；`queue_notify_off` 为 `le16` `:2664` | `drv_storage_virtio_blk.c:123-131`（`VPCI_CAP_MIN_LEN 16`）、`:426-459`（`virtio_blk_resolve_cap`）、`:144-162`（common_cfg 偏移）、`:675`（`queue_notify_off` 按 `vmmio_r16` 读） | 合规 | 能力长度下限、BAR 号、MEM32/MEM64 类型、`bar_base != 0` 均有校验；`queue_notify_off` 按 16 位读 |
| V-19 | §4.1.4.3.2 队列写序与 queue_enable | "The driver MUST configure the other virtqueue fields before enabling the virtqueue with queue_enable." / "The driver MUST NOT write a 0 to queue_enable." (`:2760`, `:2763`) | `drv_storage_virtio_blk.c:671-677` | 合规 | `queue_enable` 仅在 `:677` 写一次值 1；所有队列字段（`:657`、`:672-675`）在此之前配置完成 |
| V-20 | §4.1.4.3.2 复位后等待状态 0 | "After writing 0 to device_status, the driver MUST wait for a read of device_status to return 0 before reinitializing the device." (`:2761-2762`) | `drv_storage_virtio_blk.c:555-563`；`:580` 处调用 | 合规 | 轮询到状态 0 才继续 ACK/DRIVER |
| V-21 | §4.1.4.3.2 禁止写只读字段 | "The driver MUST NOT write to device_feature, num_queues, config_generation, queue_notify_off or queue_notify_data." (`:2755-2756`) | `drv_storage_virtio_blk.c:633`（`VCFG_NUM_QUEUES` 只读）、`:675`（`queue_notify_off` 只读）、`:700`（`config_generation` 只读） | 合规 | 三个字段在源码中只出现读访问，无写访问 |
| V-22 | §4.1.4.4 notify 地址公式与 multiplier | §4.1.4.4 `:2770`；`le32 notify_off_multiplier` `:2775`；地址公式 `:2785`；multiplier 约束 `:2798`/`:2807`；cap.length 下限 `:2803`/`:2813` | `drv_storage_virtio_blk.c:376-384`（`notify + queue_notify_off * notify_off_multiplier`）、`:507-518`（multiplier 在读之前先取） | 合规 | 公式与手册一致；multiplier 为 0 时所有队列共享同一地址，与手册允许的情形一致 |
| V-23 | §4.1.4.5 ISR 状态 | "reading this register resets it to 0" (`:2817`) | `drv_storage_virtio_blk.c:386-393`（`virtio_blk_ack_irq`：Modern 读 `d->isr` 偏移 0，Legacy `inb(VIRTIO_REG_ISR)`） | 合规 | 以读 ISR 作为应答手段，与手册描述一致。§4.1.4.5.1 `:2838`（"The device MUST present at least one VIRTIO_PCI_CAP_ISR_CFG capability."）是**设备**要求，驱动侧未强制 ISR cap 存在不构成不合规；但探测逻辑宽以待之的后果见存疑项 Q-3 |
| V-24 | §4.1.5.2 通知宽度 | "the driver sends an available buffer notification to the device by writing the 16-bit virtqueue index of this virtqueue to the Queue Notify address." (`:3120`) | `drv_storage_virtio_blk.c:376-384`（Modern `*(volatile u16 *)`；Legacy `outw`） | 合规 | 两传输均为 16 位写；`VIRTIO_F_NOTIFICATION_DATA` 未协商，故 32 位变体（`:3120` 原文后半）不适用 |
| V-25 | §4.1.4.10 / §4.1.5.1.3.1 Legacy PCI 布局 | Legacy 头 20 字节布局 `:2968-2973`；MSI-X 未启用时设备特定配置在偏移 20 `:2979-2982` | `drv_storage_virtio_blk.c:106-114`（Legacy 偏移表）、`:869-879`（`virtio_blk_capacity_legacy` 从偏移 `0x14`=20 读容量；`:869-874` 为注释） | 合规 | 偏移 20 与手册"MSI-X 未启用时 device-specific 起于偏移 20"一致；`:874` 注释记录此处曾由 `0x64` 修正为 `0x14` |
| V-26 | §5.2.3 / §5.2.4 virtio-blk 特性位与配置 | §5.2.3 特性位 `:5185`；§5.2.4 配置布局 `:5214`（`le64 capacity; le32 size_max; le32 seg_max; …`）；§5.2.4.1 `:5266` | `drv_storage_virtio_blk.c:196-197`（`VIRTIO_BLK_F_RO (1u<<5)`、`VIRTIO_BLK_F_FLUSH (1u<<9)`）、`:216-257`（`driver_block_virtio_blk_cfg_t` / 描述符 / 请求头结构） | 合规 | 特性位常量与 §5.2.3 表一致；配置结构首字段为 `u64 capacity` |
| V-27 | §5.2.6 virtio_blk_req 结构 | §5.2.6 `:5335`；`u8 data[]` `:5342`；IOERR=1 / UNSUPP=2 `:5418-5419` | `drv_storage_virtio_blk.c:252-257`（`outhdr {u32 type; u32 reserved; u64 sector;}`）、`:893-981`（请求拼装） | 合规 | `type/reserved/sector` 三字段与手册一致；状态字节由设备写回后检查 `== 0`（`:981`） |
| V-28 | §5.2.6.1 不得越容量提交 | "A driver MUST NOT submit a request which would cause a read or write beyond capacity." (`:5427`) | virtio：`drv_storage_virtio_blk.c:999-1026`；SCSI：`drv_storage_scsi.c:615-653`；块层：`ocos/services/block/src/svc_block_drivers.c:152-185` | 不合规（已修复） | 发现时三条路径均无 `lba + count > sectors` 校验；修复后 `scsi_blk_read`/`scsi_blk_write`（`:615-653`）入口加入溢出安全门 `if (d->sectors && (lba >= d->sectors \|\| count > d->sectors - lba)) return -1;`，virtio 读写钩子同类校验亦已加。详见 §3.1 N-2 |
| V-29 | VIRTIO_F_VERSION_1 必须接受 | "A driver MUST accept VIRTIO_F_VERSION_1 if it is offered." (`:12031`) | `drv_storage_virtio_blk.c:608`（`want_hi \|= VIRTIO_F_VERSION_1_HI`）、`:199-202`（位常量 `VIRTIO_F_VERSION_1_HI (1u<<0)` 对应特性位 32，`:11981` 定义 "VIRTIO_F_VERSION_1(32)"） | 合规 | 已 offer 则强制置位；未 offer 则按 §2.2.3 判定为不可用并置 FAILED（`:603-607`） |
| S-01 | SBC-3 READ(10) CDB 布局 | Table 56（§5.11 `:7608`，`Table 56 :7614`）：CDB[7..8] 为 16 位 TRANSFER LENGTH | `drv_storage_scsi.c:142-154`（`scsi_cdb_read10`：`cdb[7]=(blocks>>8)`、`cdb[8]=blocks`） | 合规 | 字段位置与位数与 SBC-3 Table 56 一致 |
| S-02 | SBC-3 WRITE(10) CDB 布局 | §5.32 `:10209`（操作码 2Ah，布局同 READ(10)） | `drv_storage_scsi.c:156-168`（`scsi_cdb_write10`） | 合规 | 操作码与字段布局一致 |
| S-03 | SBC-3 READ(16) CDB 布局 | Table 60（§5.13 `:7952`，`:7958`）：`0` OPERATION CODE (88h)；`2..9` LOGICAL BLOCK ADDRESS；`10..13` TRANSFER LENGTH；`14` GROUP NUMBER/Reserved；`15` CONTROL（见 `:7964`, `:7967-7978`） | `drv_storage_scsi.c:170-188`（`scsi_cdb_read16`：`cdb[2..9]` 为 8 字节 LBA、`cdb[10..13]` 为 4 字节长度、`cdb[15]` CONTROL） | 合规 | 操作码 88h、LBA 8 字节、长度 4 字节、CONTROL 在字节 15，与 Table 60 逐字段一致 |
| S-04 | SBC-3 WRITE(16) CDB 布局 | §5.34 `:10468`（操作码 8Ah，其余同 READ(16)） | `drv_storage_scsi.c:190-194`（`scsi_cdb_write16`：复用 `read16` 布局后改操作码为 0x8A） | 合规 | 仅操作码不同，其余字段复用 READ(16) 布局正确 |
| S-05 | SBC-3 READ CAPACITY(10) CDB 布局 | Table 62（§5.15，`:8099-8102` 要求 PMI=0 时 LOGICAL BLOCK ADDRESS 必须为 0，否则 ILLEGAL REQUEST / INVALID FIELD IN CDB） | `drv_storage_scsi.c:116-123`（`scsi_cdb_read_capacity10`：LBA 全零、PMI=0） | 合规 | LBA 置 0 且 PMI=0，满足 `:8099-8102` |
| S-06 | SBC-3 READ CAPACITY(16) CDB 布局 | Table 64（§5.16.1 `:8164`；表体 `:8173-8193`）：`0` OPERATION CODE (9Eh)；`1` SERVICE ACTION (10h)；`2..9` LOGICAL BLOCK ADDRESS；**`10..13` ALLOCATION LENGTH**；`14` PMI；`15` CONTROL | `drv_storage_scsi.c:125-147`（`scsi_cdb_read_capacity16`） | 不合规（已修复） | 发现时 `alloc_len` 被写入字节 6..9（LBA 位 39:8）、字节 10..13 置零；修复后 `cdb[2..9]` 全清、`cdb[10..13]` 承载 ALLOCATION LENGTH、`cdb[14]` PMI=0、`cdb[15]` CONTROL，与 Table 64 逐字段一致。`tests/host_scsi_test.c:297-308` 已改为全 16 字节比对。详见 §3.1 N-3 |
| S-07 | SBC-3 READ CAPACITY(16) 参数数据 | Table 65（§5.16.2 `:8209-8236`）：`0..7` RETURNED LOGICAL BLOCK ADDRESS；`8..11` LOGICAL BLOCK LENGTH IN BYTES | `drv_storage_scsi.c:248-256`（`scsi_parse_capacity16`：`be64(r)` 取 LBA、`be32(r+8)` 取块长） | 合规 | 解析偏移与 Table 65 一致（`:8220` LBA 0..7、`:8224` 块长 8..11） |
| S-08 | SPC-3 INQUIRY CDB 布局 | Table 80（§6.4 `:9336`；表体 `:9343-9357`）：`1` 位 0 = EVPD；`2` PAGE CODE；`3..4` ALLOCATION LENGTH；`5` CONTROL。`:9363-9366` 规定 EVPD=0 时 PAGE CODE 必须为 0 | `drv_storage_scsi.c:97-105`（`scsi_cdb_inquiry`：EVPD=0、PAGE CODE=0、`cdb[4]=alloc_len`） | 合规 | EVPD=0 且 PAGE CODE=0，符合 `:9363-9366`；alloc_len 落在字节 4 的 16 位字段低字节 |
| S-09 | SPC-3 INQUIRY 分配长度下限 | "If EVPD is set to zero, the allocation length should be at least five," (`:9371-9372`) | `drv_storage_scsi.c:498-499`（`scsi_inquiry` 传 `SCSI_INQ_STD`）；`drv_storage_scsi.h` 中 `SCSI_INQ_STD 36` | 合规 | 36 ≥ 5，且足以覆盖标准 INQUIRY 数据（`:219-236` 解析使用到 `r[35]`） |
| S-10 | SPC-3 REQUEST SENSE CDB 布局 | §6.27 `:13727` | `drv_storage_scsi.c:107-114`（`scsi_cdb_request_sense`：操作码 03h、DESC=0、`cdb[4]=alloc_len`）；调用点 `:527`（`scsi_test_unit_ready`）、以及 LSI 内 `SENSE_ALLOC=18` 处 | 合规 | 操作码与字段位置正确；固定格式 sense 用 18 字节分配长度合理：`scsi_parse_sense`（`:258-287`）固定格式分支最长读到 `s[13]`（`:273-274`），18 字节足够覆盖；`:642` 的注释也标为 "fixed-format sense length" |
| S-11 | SPC-3 TEST UNIT READY CDB 布局 | §6.33 `:14380` | `drv_storage_scsi.c:91-95`（`scsi_cdb_test_unit_ready`：6 字节全零） | 合规 | TUR 为全零 6 字节 CDB |
| S-12 | SBC-3 SYNCHRONIZE CACHE(10) CDB 布局 | Table 82（§5.24 `:9073`；表体 `:9080-9093`）：`0` OPERATION CODE (35h)；`1` SYNC_NV/IMMED；`2..5` LOGICAL BLOCK ADDRESS；`6` GROUP NUMBER；`7..8` NUMBER OF LOGICAL BLOCKS；`9` CONTROL | `drv_storage_scsi.c:206-213`（`scsi_cdb_sync_cache10`：LBA 全零、块数全零=全部、SYNC_NV=0/IMMED=0） | 合规 | 操作码 35h、LBA 在 2..5、块数在 7..8、CONTROL 在 9，与 Table 82 一致；块数 0 表示"从 LBA 到介质末尾全部同步"，符合 `:9127-9130` 语义（"A NUMBER OF LOGICAL BLOCKS field set to zero specifies that all logical blocks starting with the one specified in the LOGICAL BLOCK ADDRESS field to the last logical block on the medium shall be synchronized."） |
| S-13 | SBC-3 越界 LBA 的设备侧应答 | "If the LBA plus the transfer length exceeds the capacity of the medium, then the device server shall terminate the command with CHECK CONDITION status with the sense key set to ILLEGAL REQUEST and the additional sense code set to LOGICAL BLOCK ADDRESS OUT OF RANGE."（READ(10) `:7897-7900`；WRITE(10) `:10414-10417`；SYNCHRONIZE CACHE(10) `:9130-9132`） | 驱动侧无对应校验（见 V-28）；实测 `drv_storage_scsi.c:923-941` 的边界探测依赖设备回 CHECK CONDITION 才"被拒" | 部分合规 | 设备行为符合 SBC-3；但驱动把"越界必须被拒"的责任完全交给设备（`:923-941` 的 `scsi_stress` 断言只在设备正确回 CHECK CONDITION 时成立），驱动自身未落实 V-28 的 MUST NOT。详见 N-2 |
| S-14 | SPC-3 MODE SENSE(6) CDB 布局 | Table 97（§6.9 `:10518`；表体 `:10526-10540`）：`2` PC\|PAGE CODE；`3` SUBPAGE CODE；`4` ALLOCATION LENGTH | `drv_storage_scsi.c:196-204`（`scsi_cdb_mode_sense6`：`cdb[2]=page_code`、`cdb[3]=0`、`cdb[4]=alloc_len`） | 合规 | 字段位置与 Table 97 一致；`cdb[2]` 高 2 位 PC=0 表示当前值，与 `:10559` 的 PC 编码表相容。注：本函数在当前树内**无调用点**（`grep` 仅命中定义与声明） |
| L-01 | LSI DSP 逐字节装载顺序 | "When writing this register eight bits at a time, writing the upper eight bits begins execution of SCSI SCRIPTS." (`LSI-53C895A.txt:7447`) | `drv_storage_scsi_lsi.c:113-119`（`lsi_load_dsp`：按 `+0/+1/+2/+3` 写，注释标明第 4 字节启动引擎） | 合规 | 低字节先写、高字节最后写，与手册一致 |
| L-02 | LSI Select 指令的 RA / ENDID / ATN 编码 | I/O 指令首 DWORD：IT[1:0]=01（`:10101` 小节，`:10103` 为位域图）；ENDID[19:16] 目的 SCSI ID（`:10400`）；RA bit 23 相对寻址（`:10800-10806`）；ATN bit 3 为 Set/Clear 语义（`:10428-10432`） | `drv_storage_scsi_lsi.c:166-167`（`0x44000008u \| target<<16` 为 SELECT，次字 `0x00000008u` 为相对偏移） | 合规 | 解码为 IT=01、OPC=000（Select）、RA(26)=1 相对、ENDID=target、ATN=1，与该手册位域一致（I/O 指令的 RA 在 bit 23，与 TI(bit 25) 组合决定寻址方式，见 `:10336-10341`：`0/1` = Table Indirect、`1/0` = Relative、`1/1` = Table Relative） |
| L-03 | LSI Transfer Control 的相位比较与跳转极性 | Table 5.4（`:10681-10688`，JMP 行见 `:10684-10688`）：OPC=000 Jump / 011 Interrupt；SCSIP[2:0] `:10772-10778` 配 Table 5.5（`:10788-10798`）；JMP bit 19 极性 `:10861-10880`（bit19=0 且比较 false → 跳转） | `drv_storage_scsi_lsi.c:175-183`（`0x878A0000`/`0x838A0000` 相位跳转、`0x83820000` JMP=0 的"相位≠ST 则跳"）、`:203-207`（相位≠STATUS 跳到 park INT） | 合规 | SCSIP 字段值与 Table 5.5 的 MI=111 / ST=011 一致；JMP=0 的极性用法与 `:10874-10880` 表一致 |
| L-04 | LSI TC=0 的 Block Move 属非法并置 IID | Block Move 首 DWORD 的 TC[23:0]（`:9784` §5.3.1）；非法指令条件："A Block Move instruction is executed with 0x000000 loaded into the DMA Byte Counter (DBC) register, indicating there are zero bytes to move." (`:6373-6375`) | `drv_storage_scsi_lsi.c:186-207`（零长度数据路径用"相位跳转 + Interrupt"park，而不是发 TC=0 的 Block Move；`:186-202` 为对应说明注释） | 合规 | 明确规避了 `:6373-6375` 的非法条件：不发生 TC=0 的 Block Move |
| L-05 | LSI DSTAT 连续 8 位读之间需延时 | "When performing consecutive 8-bit reads of the DSTAT, SCSI Interrupt Status Zero (SIST0) and SCSI Interrupt Status One (SIST1) registers (in any order), insert a delay equivalent to 12 CLK periods between the reads to ensure that the interrupts clear properly." (`:6316-6320`) | `drv_storage_scsi_lsi.c:70-77`（`lsi_ack_irqs`：`:73-75` DSTAT→SIST0→SIST1 三次连续 8 位读，无间隔）；同类背靠背读另见 `lsi_reap_irqs`（`:306-308` SIST1→SIST0→DSTAT）、`lsi_poll_notice`（`:379-381` 与 `:395-397`）、`lsi_exec` park 循环（`:488-490`） | 部分合规 | 源码共有 5 处对 DSTAT/SIST0/SIST1 的背靠背 8 位读（`:73-75`、`:306-308`、`:379-381`、`:395-397`、`:488-490`），均无任何延时补偿。手册原文为操作建议（"insert a delay"），未使用 MUST/SHALL，故记为部分合规而非不合规。详见 Q-5 |
| L-06 | LSI 检查条件后的 SENSE 恢复 | SAM 错误恢复要求 CHECK CONDITION 后取 sense 数据 | `drv_storage_scsi_lsi.c:525-544`（状态为 `SCSI_STATUS_CHECK_COND` 时，另起一次 REQUEST SENSE 事务，`SENSE_ALLOC=18`；成功时置 `c->sense_len`） | 合规 | 状态判定后用独立事务取 sense，并在成功时置 `c->sense_len` |
| L-07 | LSI 向量编码：I/O 指令非法 Sel 位 | "If this bit is set on any other I/O instruction, an illegal instruction interrupt is generated." (`:10394-10396`，Sel = bit 24) | `drv_storage_scsi_lsi.c:164-170`（IDENTIFY 用 Block Move 而非 I/O 指令的 Sel 位；Select 指令才用 Sel 语义） | 合规 | 未在非 Select 的 I/O 指令上置 Sel 位 |
| L-08 | LSI 单次传输 24 位计数上限 | Block Move TC[23:0]（`:9784`） | `drv_storage_scsi_lsi.c:552-553`（`c->data_len > 0x00FFFFFFu` 直接拒绝） | 合规 | 驱动显式拒绝超出 24 位计数的请求，避免截断 |

**矩阵统计**：合计 **51** 条（V-29 / S-14 / L-8）。
- 合规 **45** 条
- 部分合规 **3** 条（V-03、S-13、L-05）
- 不合规 **3** 条（V-17、V-28、S-06）

§4 的"已合规项清单"另行按实现点组织（4.1 节 19 项、4.2 节 10 项、4.3 节 13 项、4.4 节 12 项，合计 54 项实现要点），与上表 45 条矩阵合规行是**两种不同粒度的计数**：矩阵按"规范条款"计数，§4 按"实现点"计数，故 §4 条目数多于矩阵合规行数。

---

## 3. 【不合规项清单】

以下每条给出 `file:line`、问题、以及**建议修法**。按任务要求，建议仅为咨询意见，**本报告未修改任何源码**。

> **重要**：§3.1 的 3 条不合规项在审查结束后**均已由 Lead 修复**，§3.2 的临时诊断代码**亦已全部清除**。本报告保留"发现时"的原始描述以留存审查记录，每条末尾另附「当前状态」记录修复与复核结果。判断当前代码是否合规，应以「当前状态」及各条标注的修复后行号为准。

### 3.1 规范不合规项（3 条，**审查结束后均已修复**）

> **状态说明**：下列三条不合规项均由 Lead 在本报告定稿后独立复核并修复，**修复代码非本报告作者所写**。本小节保留"发现问题时的原始代码与手册依据"作为审查记录，并在每条末尾追加「**当前状态**」记录修复结果与复核实测位置。修复后的实际情况以「当前状态」为准。

#### N-1（对应 V-17）64 位队列地址字段使用 64 位单次写

- **发现时位置**：`ocos/drivers/storage/drv_storage_virtio_blk.c:672-674`
  ```c
  672:    vmmio_w64(d->common, VCFG_QUEUE_DESC,   (u64)(uintptr_t)d->desc);
  673:    vmmio_w64(d->common, VCFG_QUEUE_DRIVER, (u64)(uintptr_t)d->avail);
  674:    vmmio_w64(d->common, VCFG_QUEUE_DEVICE, (u64)(uintptr_t)d->used);
  ```
  当时访问器定义为单次 64 位访问：`*(volatile u64 *)(uintptr_t)(base + off) = v;`
- **手册依据**：VIRTIO 1.2 §4.1.3.1（`virtio-1.2.txt:2526-2529`）原文：
  > "For device configuration access, the driver MUST use 8-bit wide accesses for 8-bit wide fields, 16-bit wide and aligned accesses for 16-bit wide fields and **32-bit wide accesses for 32-bit wide fields** … For 64-bit fields, the driver MAY access each of the high and low 32-bit parts of the field independently."
- **问题**：`queue_desc` / `queue_driver` / `queue_device` 在 §4.1.4.3 布局（`:2645` 起）中均为 64 位字段。手册对 64 位字段只允许"分别访问高/低 32 位半字"，并未允许单次 64 位访问。发现时的实现用的是单次 64 位写，且同文件读路径（capacity，原 `:691-710`）已严格按半字处理，属实现内部不一致。
- **当前状态：已修复。** `vmmio_r64`/`vmmio_w64` 已改为低 32 位 + 高 32 位两次 `vmmio_r32`/`vmmio_w32` 访问（`drv_storage_virtio_blk.c:350-366`），并注明 "There is deliberately no single-shot 64-bit reader/writer"。三处队列地址写入位置现为 `:689-691`，仍调用 `vmmio_w64`，但该函数内部已是两次 32 位访问，符合手册。

#### N-2（对应 V-28、S-13）驱动侧完全没有容量越界校验

- **发现时位置**：
  - virtio-blk 读写：`ocos/drivers/storage/drv_storage_virtio_blk.c:999-1026`，仅校验"字节数不超过 32 位"（`u64 bytes = (u64)count * VIRTIO_BLK_SECTOR_SIZE; if (bytes > 0xFFFFFFFFull) return -1;`），未比较 `lba + count` 与设备容量。
  - SCSI 读写：`ocos/drivers/storage/drv_storage_scsi.c` 的 `scsi_read_blocks` / `scsi_write_blocks`，仅校验指针/`count`/`block_size` 非零，以及 `lba > 0xFFFFFFFF` 分支下的 `count <= 0xFFFF`。
  - 块层：`ocos/services/block/src/svc_block_drivers.c:152-185`，唯一门控是 OCIRE 写保护（`:179` `return -OC_EPERM`），无容量比较。
- **手册依据**：VIRTIO 1.2 §5.2.6.1（`virtio-1.2.txt:5426-5427`）原文：
  > "A driver MUST NOT submit a request which would cause a read or write beyond capacity."
  以及 SBC-3 READ(10)（`SBC-3.txt:7897-7900`）、WRITE(10)（`:10414-10417`）、SYNCHRONIZE CACHE(10)（`:9130-9132`）——这些条款规定**设备**在越界时的行为，不能替代驱动侧的 MUST NOT 义务。
- **问题**：这是**无条件**的驱动侧义务（MUST NOT submit），不是"设备会拒绝即可"。发现时实现把越界请求原样提交给设备。
- **佐证**：`scsi_stress` 的边界探测能被"拒绝"，靠的是设备回 CHECK CONDITION，而非驱动拦截；唯一存在的容量比较在 `ocos/services/block/src/svc_block_part.c:86-87`，且只用于分区表项合法性校验，不在读写路径上。容量字段本身可得（`ocos/drivers/storage/drv_storage_api.h:53` `u64 sectors;`，`svc_block_drivers.c:62-77` 的 `blk_dev_add` 会复制该值）。
- **当前状态：已修复。** `drv_storage_scsi.c` 的 `scsi_blk_read`（`:615-636`）与 `scsi_blk_write`（`:638-653`）入口均加入溢出安全的容量门：
  ```c
  if (d->sectors && (lba >= d->sectors || count > d->sectors - lba))
      return -1;
  ```
  该写法把比较转化为减法，避免 `lba + count` 溢出；`drv_storage_virtio_blk.c` 的读写钩子亦已加同类校验。

#### N-3（对应 S-06）READ CAPACITY(16) CDB 的 ALLOCATION LENGTH 写在错误字节

- **发现时位置**：`ocos/drivers/storage/drv_storage_scsi.c:125-140`。发现时实现把 `alloc_len` 写入 `cdb[6..9]`，而 `cdb[10..13]` 置零。
- **手册依据**：SBC-3 §5.16.1 Table 64（`SBC-3.txt:8164` 章节，表体 `:8173-8193`）：
  ```
  8179:     0    OPERATION CODE (9Eh)
  8181:     1    Reserved / SERVICE ACTION (10h)
  8183:     2    (MSB)
  8184:   .....    LOGICAL BLOCK ADDRESS
  8186:     9    (LSB)
  8187:    10    (MSB)
  8188:   .....    ALLOCATION LENGTH
  8190:    13    (LSB)
  8191:    14    Reserved / PMI
  8193:    15    CONTROL
  ```
- **问题**：ALLOCATION LENGTH 应在**字节 10..13**，发现时写在**字节 6..9**（即 LBA 位 39:8），且字节 10..13 被置零。后果有两层：① 设备读到的 ALLOCATION LENGTH 为 0，按 SBC-3 `:8200` 将不返回参数数据；② 字节 2..9 本应整体构成 LOGICAL BLOCK ADDRESS，`alloc_len=32` 落到 `cdb[9]` 使 LBA 从 0 变成 32。
- **影响范围**：该 CDB 只在 `scsi_read_capacity` 检测到 `last_lba == 0xFFFFFFFF` 时才构造（当时 `:555-563`），即容量 > 2 TiB 路径；实测设备为 1 GiB，故本轮所有实测均未触发该分支。这是**代码层可确定的构造错误**。
- **测试侧连带问题**：`tests/host_scsi_test.c` 当时的断言正是 `cdb[9] == 32`，即**把错误行为固定成了期望值**，因此该缺陷不可能被单元测试发现。
- **当前状态：已修复。** `scsi_cdb_read_capacity16`（现 `:125-147`）已按 Table 64 重写：`cdb[2..9]` 全部清零（LBA=0），`cdb[10..13]` 写入 ALLOCATION LENGTH，`cdb[14]` 保留+PMI=0，`cdb[15]` CONTROL，并在函数内注释说明原始错误。`tests/host_scsi_test.c:297-308` 的断言已改为**全 16 字节字段比对**（`rc16 lba zero` / `rc16 alloc len` / `rc16 trailer` 三段），同类错位今后无法再逃过测试。

### 3.2 临时诊断代码（**已清除**，单独小节，不计入不合规项）

审查期间 `drv_storage_scsi_lsi.c` 曾含 Lead 为定位 1 GiB `scsi_stress` 失败点而临时加入的诊断/观测代码。**审查结束时该批代码已全部清除**（清除工作由 Lead 完成，非本报告所为；本报告仅记录状态，不作合规判定）：

- **`lsi_wedge()` 已改为无参**：`ocos/drivers/storage/drv_storage_scsi_lsi.c:421-433`。现函数体仅保留 `lsi_state.wedged = 1;`（`:430`）与一行 `"lsi: transport error - adapter disabled"` 打印（`:431`），原名 `"lsi_dbg: WEDGE site="` 的 site 编号打印已删除。
- **11 处带参调用点已全部改为无参 `lsi_wedge()`**：`drv_storage_scsi_lsi.c:458`、`:463`、`:496`、`:502`、`:510`、`:514`、`:516`、`:518`、`:522`、`:538`、`:540`。原先 site=1..11 的编号语义在现行代码中已不存在，无法再据 site 号定位失败分支。
- **`last_*` 锁存字段与 `live_*` 直读打印块已删除**：`scsi_lsi_state_t`（`drv_storage_scsi_lsi.h:107-129`）现仅保留 `wedged`（`:128`）及其语义注释（`:121-127`），`last_sist0/1`、`last_dstat`、`last_istat0/1`、`last_dsp`、`last_sstat1/0`、`last_scntl1`、`last_rc` 均已移除；`lsi_wedge` 内的 `live_dbc`/`live_dnad`/`live_dsp`/`live_scntl1`/`live_sstat1`/`live_istat1`/`live_dsps`/`phase` 直读块随之删除。
- **`LSI_PARK_TIMEOUT_TICKS` 与 `core_timer.h` 已移除**：`drv_storage_scsi_lsi.c` 不再包含 `core_timer.h`，其配套的 park 超时常量一并删除。
- **保留项（勿误删）**：`wedged` 安全机制本身仍在 —— 置位点 `drv_storage_scsi_lsi.c:430`，门控点 `:441`（`if (lsi_state.wedged)` 后所有后续请求直接返回 -1）。该机制是有意的失效保护，不是诊断残留。

> 说明：本报告 §2 合规矩阵与 §3.1 不合规项的判定均基于**规范条款与代码逻辑**，不依赖上述诊断代码；其清除不影响任何既有判定。§5 存疑项 Q-1 中引用的 `WEDGE` 现场证据取自历史日志，与当前源码状态无关。

### 3.3 其他代码卫生问题（非规范不合规，单独记录）

以下不影响手册符合性，但属客观缺陷，一并记录以便处理：

- **C-1 重复 include**：`ocos/drivers/storage/drv_storage_scsi.c:30-31`
  ```c
  30: #include "drv_storage_api.h"
  31: #include "drv_storage_api.h"
  ```
  同一头文件连续包含两次。有 include guard，无功能影响。
- **C-2 重复注释块**：`ocos/drivers/storage/drv_storage_scsi.c:695-698`，同一条 INQUIRY 说明注释（"INQUIRY first: an absent target answers with SELECTION TIMEOUT (transport error), present ones with standard data"）连续出现两遍。
- **C-3 头文件注释的 SCRIPTS 编码错误**：`ocos/drivers/storage/drv_storage_scsi_lsi.h:18-19`
  ```
  18:  *   Select       insn>>30 == 1, opcode 0, target id in bits 19:16,
  19:  *                0x47000000 == "Select with ATN, relative jump"
  ```
  注释称 `0x47000000` 是"Select with ATN, relative jump"。按手册位域解码：`0x47000000` → IT[31:30]=01、OPC[29:27]=111（=Table 5.4 `:10684-10688` 中 OPC=111 属 Reserved，非 Jump/Call/Return/Interrupt，见 `:10684-10688`），与该注释描述不符。实际代码用的是 `0x44000008u`（`drv_storage_scsi_lsi.c:166`），解码为 IT=01、OPC=000（Select）、RA=1，才是正确编码。**注释错、代码对**。
- **C-4 手册引用章节号错误（3 处）**：
  - `ocos/drivers/storage/drv_storage_scsi.c:556` 注释写 `READ CAPACITY(16) (SPC-4)`。任务指定基线为 SPC-3；且 READ CAPACITY(16) 实为 **SBC-3 §5.16**（`SBC-3.txt:8164`），不在 SPC-3 中。
  - `ocos/drivers/storage/drv_storage_scsi.c:926` 注释写 `SYNCHRONIZE CACHE(10) closure (SPC-3 sec 6.8)`。SPC-3 §6.8 实为 **MODE SELECT(10)**（`SPC-3.txt:10490`）；SYNCHRONIZE CACHE(10) 是 **SBC-3 §5.24**（`SBC-3.txt:9073`）。
  - `ocos/drivers/storage/drv_storage_scsi.h:14` 注释称 "SPC / SBC as used by SCSI-2 through SPC-4 disks"，超出本轮基线范围（仅记录，不判不合规）。

---

## 4. 【已合规项清单】

**本节列出的实现均为已满足手册要求的部分，明确禁止以"重构/统一风格"为由推倒重写。** 每条都给出源码位置与对应手册依据，便于后续改动时回归。

### 4.1 virtio-blk Modern 传输（`drv_storage_virtio_blk.c`）

| 项 | 位置 | 满足的手册要求 |
|---|---|---|
| 8 位状态字段读写 | `:355-366`（`virtio_blk_status_set/get`，Modern 走 `vmmio_w8/w8`） | §4.1.3.1 `:2527`（8 位字段用 8 位访问） |
| 状态置位而非清位 | `:356-366`、`:605`/`:626`/`:636`/`:643`/`:661`/`:684` | §2.1 `:1083` |
| FEATURES_OK 写入后重读校验 | `:616-628` | §3.1.1 步骤 5/6 `:2405` |
| 复位后等待状态读回 0 | `:555-563` | §2.4.2 `:1182`、§4.1.4.3.2 `:2761-2762` |
| `queue_size` 取 2 的幂且不超 32768，并回写 | `:648-657` | §2.7 `:1332-1333`、§4.1.4.3.2 `:2758-2759` |
| `queue_enable` 只写 1，且在所有队列字段之后 | `:671-677` | §4.1.4.3.2 `:2760`、`:2763` |
| 三块队列内存按 `16∗qsz` / `6+2∗qsz` / `6+8∗qsz` 各自页对齐分配 | `:532-549` | §2.7 表 `:1326-1329`、§2.7.1 `:1339` |
| 描述符顺序 header → data → status（设备可写在后） | `:893-981` | §2.7.4.2 `:1406` |
| `avail->idx` 更新前有编译器屏障 | `:948-957` 区段 | §2.7.13.3.1 `:1760` |
| capacity 按 config_generation 夹逼 + 两个 32 位半字读取 | `:691-710` | §2.5.1 `:1200-1208`、§4.1.3.1 `:2529` |
| 未协商 VIRTIO_F_VERSION_1 即拒绝 Modern 路径 | `:599-608` | §2.2.3 `:1132`、§VIRTIO_F_VERSION_1 `:12031` |
| 只接受设备已 offer 的特性位 | `:596-613` | §2.2.1 `:1117` |
| teardown 先复位等状态 0 再释放队列内存 | `:712-723` | §3.3.1 `:2449` |
| notify 为 16 位队列索引写 | `:376-384` | §4.1.5.2 `:3120` |
| notify 地址 = `notify + queue_notify_off * notify_off_multiplier` | `:376-384`、`:507-518` | §4.1.4.4 `:2770`/`:2785` |
| 读 ISR 以应答中断 | `:386-393` | §4.1.4.5 `:2817` |
| 从不写 `device_feature`/`num_queues`/`config_generation`/`queue_notify_off` | `:633`、`:675`、`:700` 均为读 | §4.1.4.3.2 `:2755-2756` |
| 设备 ID 匹配（vendor 0x1AF4；modern 0x1040-0x107F 子类型 2；legacy 0x1001） | `:1079-1106` | §4.1.2 `:2474`、§4.1.2.2 `:2505` |
| DRIVER_OK 之后才允许 notify | `:679-687`（置 `ready`）、`:989-996`（门控） | §3.1.1 `:2414` |

### 4.2 virtio-blk Legacy 传输（同文件）

| 项 | 位置 | 满足的手册要求 |
|---|---|---|
| 只写已 offer 的特性位（FLUSH / RO 可选） | `:819-829` | §2.2.1 `:1117` |
| `want == 0` 时不写 GUEST_FEATURES | `:820-826`（含原因注释） | §3.1.2 变体：仅要求写入已接受的子集（`:2416`） |
| 队列尺寸校验（拒绝 0 与 > 32768） | `:834-843` | §2.7 `:1333` |
| 单块页对齐分配 + `used_off` 页对齐 + 尺寸表达式正确 | `:778-794` | §2.7.2 legacy 布局 `:1342`、表 `:1326-1329` |
| Queue PFN 写 `desc >> 12` | `:859` | §4.1.5.1.3.1 legacy 队列配置 `:3114` |
| 状态为 8 位端口写 | `:355-366`（Legacy 分支 `outb/inb`） | §4.1.4.10 布局 `:2968-2973`（Device Status 为 8 位） |
| 设备特定配置在偏移 20 读取容量 | `:869-879` | §4.1.4.10 `:2979-2982` |
| notify 为 16 位端口写 | `:383`（`outw`） | §4.1.5.2 `:3120` |
| ISR 用 `inb` 读以应答 | `:392` | §4.1.4.5 `:2817` |
| Modern 初始化失败时回退 Legacy 前先 teardown | `:1108-1126` | §3.3.1 `:2449` |

### 4.3 SCSI 核心（`drv_storage_scsi.c` / `.h`）

| 项 | 位置 | 满足的手册要求 |
|---|---|---|
| READ(10)/WRITE(10) 16 位传输长度 | `:142-168` | SBC-3 Table 56（`:7608`/`:7614`）、§5.32 `:10209` |
| READ(16)/WRITE(16) 8 字节 LBA + 4 字节长度 + CONTROL 在字节 15 | `:170-194` | SBC-3 Table 60（`:7958-7978`）、§5.34 `:10468` |
| READ CAPACITY(10) 的 LBA=0、PMI=0 | `:116-123` | SBC-3 `:8099-8102` |
| READ CAPACITY(10)→(16) 的升级条件（`last_lba == 0xFFFFFFFF`） | `:548-556` | SBC-3 `:8138-8141`（"shall set … to FFFF_FFFFh. The application client should then issue a READ CAPACITY (16)"） |
| RC16 参数数据解析偏移（LBA 0..7、块长 8..11） | `:248-256` | SBC-3 Table 65 `:8220-8226` |
| INQUIRY EVPD=0 且 PAGE CODE=0 | `:97-105` | SPC-3 `:9363-9366` |
| INQUIRY 分配长度 36 ≥ 5 | `:498-499`、`drv_storage_scsi.h` `SCSI_INQ_STD 36` | SPC-3 `:9371-9372` |
| TEST UNIT READY 为 6 字节全零 | `:91-95` | SPC-3 `:14380` |
| REQUEST SENSE 固定格式、DESC=0 | `:107-114` | SPC-3 `:13727` |
| SYNCHRONIZE CACHE(10) 操作码/字段位置/块数 0=全部 | `:206-213` | SBC-3 Table 82 `:9080-9093` |
| Sense 解析支持固定格式（0x70/0x71）与描述符格式（0x72/0x73） | `:258-287` | SPC-3 §6.27 `:13727` 区段 |
| CHECK CONDITION 后自动取 sense（UA 重试） | `:436-474`（3 次 UA 重试循环 `:462`） | SAM 错误恢复 |
| 每设备队列深度限制为 1（`q_max = 1`） | `:338-344`（`scsi_dev_arm`） | 与单请求槽设计一致，非规范要求 |

### 4.4 LSI 53C895A（`drv_storage_scsi_lsi.c` / `.h`）

| 项 | 位置 | 满足的手册要求 |
|---|---|---|
| DSP 逐字节写、高字节最后写以启动引擎 | `:113-119` | `LSI-53C895A.txt:7447` |
| Select 指令 RA=1 相对寻址、ENDID=target、ATN 置位 | `:166-167` | I/O 指令首字 `:10101`、ENDID `:10400`、RA `:10800-10806`、ATN `:10428-10432` |
| 相对偏移按"下一条指令地址"打补丁 | `:242-255`（修补 `s[6+1]`、`s[8+1]`、`park_jmp+1`、`jmp0+1`、`jmp4+1`、`back_jmp+1`、`disc_j4+1`、`disc_back+1`） | RA 语义 `:10800-10806`（相对值为"from the current DSP address (pointing to the next instruction)"） |
| 相位比较 SCSIP 值与 Table 5.5 一致（MI=111/ST=011/CMD=010/MO=110） | `:169-183`、`:210-216` | SCSIP `:10772-10778`、Table 5.5 `:10788-10798` |
| Transfer Control JMP=0 表示"比较为假则跳" | `:203`、`:218-224` | JMP `:10861-10880`（极性表 `:10874-10880`） |
| 零长度数据时用"相位跳转 + Interrupt"park，避免 TC=0 的 Block Move | `:186-207` | 非法指令条件 `:6373-6375` |
| 拒绝超过 24 位计数的传输 | `:552-553` | Block Move TC[23:0] `:9784` |
| CHECK CONDITION 后另起 REQUEST SENSE 事务取 sense | `:525-544` | SAM 错误恢复 |
| 软复位序列（SRST 触发、SCNTL0/1/3、SXFER、SCID、DMODE、DIEN、SIEN0/1 全部初始化） | `:85-105` | 手册寄存器语义（DSTAT/ISTAT/DSP 等见 `:5350-5365` 寄存器表） |
| IRQ 汇总识别（SIST1.STO 优先、MA/SGE/UDC/RST/PAR 与 DSTAT.IID/BF/MDPE/ABRT 判错、无 SIR 判错） | `:308-342`（`lsi_reap_irqs`） | DSTAT 位表 `:6305`、SIST0/SIST1 位定义 |
| 单请求串行（`script` 静态缓冲 + 轮询等待），无并发重入 | `:446-453`、`:57-58` | 与轮询模型设计一致 |
| PCI 匹配 0x1000/0x0012，BAR0 掩码 `& 0xFFFC` | `:680-718` | 手册设备标识 |

---

## 5. 【未覆盖/存疑项】

### 5.1 未覆盖项

**U-1 全树不存在 SAS 驱动。** 任务标题含 SAS，但实际树内无对应实现。证据：
- `grep -rln "SAS" ocos/drivers ocos/services` 仅命中 5 处，全部与本主题无关：
  - `ocos/drivers/net/drv_net_wireless.h:55`（`WL_STYPE_DISASSOC`）
  - `ocos/services/crypto/interface/svc_crypto_rsa.h`、`ocos/services/crypto/src/svc_crypto_rsa.c`（`RSASSA` 签名）
  - `ocos/services/net/src/svc_net_ssh.c:1212`、`ocos/services/net/src/svc_net_sshd.c`（SSH 协议标识）
- `ocos/drivers/storage/` 下无任何 `*sas*` 文件名（目录共 19 个文件，已全部列出确认）。
- 结论：**SAS 部分无审查对象**，本报告不覆盖，也不应据此报告推断 SAS 实现质量。

**U-2 相邻存储驱动未纳入。** `drv_storage_ahci.c/.h`、`drv_storage_ata.c/.h`、`drv_storage_ata_dma.c/.h`、`drv_storage_nvme.c/.h`、`drv_storage_sdhci.c/.h`、`drv_storage_disk_setup.h` 未读。理由：任务指定的手册基线不含 AHCI/NVMe/SD 规范，纳入将产生无据判定。

**U-3 QEMU 设备模型源码不可得。** 宿主机仅有 `/usr/bin/qemu-system-x86_64` 二进制，无 `hw/scsi/lsi53c895a.c` 源码树。因此无法从设备模型侧确认 site=2 / site=7 两类 wedge 的确切成因，只能依据已录制的 trace（见 Q-1）。

**U-4 `manual-verification.md` 已记录的三处"任务描述 vs 手册原文"出入**（该文件由 `audit-drivers` 维护，本报告不重复其内容，仅交叉引用）：
- `virtio_blk_req` 的 `u8 data[]` 见 `virtio-1.2.txt:5342`；
- IOERR=1 / UNSUPP=2 见 `:5418-5419`；
- "16 bytes"（`virtio_pci_cap` 长度）为**推导值**，手册未直接给出。

### 5.2 存疑项

**Q-1（重点）1 GiB `scsi_stress` 失败：存在两类不同现场，均为间歇性、均未解决。**

命令统一为 `scsi_stress 1024 256`（1 GiB / 256 KiB 分块）或 `scsi_stress 1024 128`（128 KiB 分块），日志 banner 统一为 `3.0.0-WP-fs-unification-rebase build 597`。全部 1 GiB 运行记录（`grep -al "scsi_stress: dev=sda bytes=1073741824"` 穷尽扫描 `/root/ocwork/*.log`、`/root/ocwork/*.txt` 及本 evidence 目录所得）如下：

| 日志 | 分块 | 结果 | WEDGE 现场 |
|---|---|---|---|
| `rate_run1.log` | 256K | **PASS** | 无 |
| `rate_run3.log` | 256K | **PASS** | 无 |
| `log_lsi_1g_scsi.log` | 256K | **PASS** | 无 |
| `c128_run3.log` | 128K | **PASS** | 无 |
| `rate_run2.log` | 256K | FAIL | **site=2**（`:249`、`:506`） |
| `smp2_run1.log` | 256K | FAIL | **site=2** |
| `smp2_run2.log` | 256K | FAIL | **site=2** |
| `full_summary.txt` | 256K | FAIL | **site=7**（`:7`） |
| `log_full.txt` | 256K | FAIL | **site=7**（`:250`、`:508`） |
| `c128_run1.log` | 128K | FAIL | **site=2** |
| `c128_run2.log` | 128K | FAIL | **site=2** |
| `c128_run4.log` | 128K | FAIL | **site=2** |
| `log-scsi-gb.log` | 256K | FAIL | 无（读阶段 lba=0） |

合计 4 PASS / 9 FAIL。**结论：site=7 现场确实存在**（`log_full.txt:250`/`:508`、`full_summary.txt:7`），与 site=2 现场并列，是两类不同特征。二者共同点：`dstat=0x80`（仅 DFE）、`istat1=0x02`（SRUN 仍置位）、`scntl1=0x10`（CON 仍置位）、`live_dbc=020000`（131072 字节 = 一个 128 KiB 分块未完成）、`live_dnad` 与 `live_dsps` 相同；差异点见下。

**两类现场的逐字段对比**（逐字节取自 `rate_run2.log:249` 与 `log_full.txt:250`）：

| 字段 | site=2 | site=7 | 含义 |
|---|---|---|---|
| `msg_in` | `ff` | `80` | site=2 无终止消息；site=7 为命令完成消息（MSG IN 0x80） |
| `rc` | `-2` | `0` | site=2 等待超时返回 -2；site=7 的等待调用本身**返回了 0** |
| `dsp` / `live_dsp` | `0039d030` | `0039d010` | 停机程序地址不同 |
| `live_sstat1` | `00` | `01` | SSTAT1 bit0 = I_O，故 site=7 停在 **Data-In** 阶段 |
| `phase` | `0` | `1` | 同上，site=7 为读路径 |

**site=2** 对应"`lsi_run_wait()` 轮询 ISTAT0 的 DIP\|SIP 超时、未等到中断"，即写路径（`phase=0`、`rc=-2`）在某个 128 KiB 分块中途停摆，随后 `write FAILED at lba=…`。

**site=7** 对应"等待调用返回 0，但随后的状态检查不满足（`msg_in != 0x00 \|\| status == 0xFF`），于是判定为 wedge"，即读路径（`phase=1`、`sstat1` 的 I_O 位为 1）收到 `msg_in=0x80` 而非期望的 `0x00`，且 `status=0xFF`（未取到有效 STATUS）。`log_full.txt:251` 报 `read FAILED at lba=2045952`。

> 关于 site 编号与现行代码的对应关系：审查末期 Lead 已把 `lsi_wedge()` 改为无参并删除 site 编号打印（见 §3.2），故现行源码中已不存在 site=1..11 的编号语义，**无法再从现行源码直接定位 site=7 对应哪个分支**。上文的语义归属是依据"现场字段值 + 当时 11 处调用点的分支顺序"推断的，属存疑性质，已如实标注。

**任务描述中另外三项断言的核对结果：**

1. **"失败命令只交付了一块 128 KiB 数据"** —— 与 `live_dbc=020000`（131072 字节）一致，**可确认**。两类现场均为该值。

2. **"设备侧未再触发 `lsi_transfer_data`"** —— **仍无法证实**。现有 4 份 QEMU trace（`lsi_tr1.txt`、`lsi_tr384.txt`、`lsi_tr1g.txt`、`lsi_tr1g_scsi.txt`）全部录自**通过**的运行（`lsi_tr1g_scsi.txt` 与 `log_lsi_1g_scsi.log` 配对，后者为 PASS），其中 `lsi_transfer_data` 出现 16,405 次（`lsi_do_dma` 16,407 次），证明正常运行中该事件大量触发；但**没有任何 trace 录自 site=2 或 site=7 失败的那次运行**，故该断言对失败现场既无法证实也无法证伪。

3. **"`lsi_queue_req`/`badphase`/`do_dma_unavailable` 计数均为 0"** —— **部分不成立**。`lsi_execute_script_blockmove_badphase` 与 `lsi_do_dma_unavailable` 在 4 份 trace 中确实均为 0 次（逐文件 `grep -c` 实测，且这两个事件在 `traceargs_scsi.txt` 的 18 个启用事件清单内，故"0 次"= "确实未发生"而非"未采集"）；但 `lsi_queue_req` 在 `lsi_tr1g_scsi.txt` 中出现 **2 次**（`:430`、`:160171`），不是 0，且两处上下文均为 `scsi_disk_read_complete` → `scsi_req_data` → `lsi_queue_req` → `lsi_reselect` 的正常异步完成序列。**且这些 trace 全部来自通过的运行**，即便计数为 0 也不能推断失败时的设备侧行为。

4. **另一份无 WEDGE 的失败日志特征不同**：`log-scsi-gb.log:248-256`（`build 597`）无 WEDGE 输出，失败点在**读阶段 `lba=0`**（首块即失败），且 `read FAILED` 与 `verify OK` 同时出现：
   ```
   250: scsi_stress: read FAILED at lba=0
   252: scsi_stress: verify OK
   253: scsi_stress: sync cache FAILED
   ```
   这与 site=2（写路径 `lba=390144`）、site=7（读路径 `lba=2045952`）均不同，构成**第三类失败特征**。

**Q-2 二进制与源码的版本错位（限定表述）。** `verify NOT RUN (read pass failed)` 这段分支在当前工作区 `drv_storage_scsi.c:898-907` 中存在，但**尚未提交**：`git log -S "verify NOT RUN" -- ocos/drivers/storage/drv_storage_scsi.c` 无任何命中，该文件在工作区为 `M`（已修改未提交）状态。据此：
- `log-scsi-gb.log:252` 打印 `verify OK`，说明该日志由**更早的、尚不含此分支的二进制**产生，与"当前源码在 `fails != 0` 时打印 `verify NOT RUN`"不一致——即**该份旧日志与当前源码不可一一对应**。
- 但这项结论**仅适用于早于该修正的二进制**。审查末期 Lead 新建的日志（`log_full.txt`、`full_summary.txt`、`smp2_*`、`c128_*`、`rate_run*`）产自修复后的构建，其行为与当前源码一致，**不能据此认为"所有日志都不可信"**。
- 由于 `git log -S` 无命中，也无法用提交历史为该分支确定引入时点；本项仅记录"banner 号相同但行为不同"这一事实，不进一步推断。

**Q-3 `virtio_blk_scan_caps` 把 ISR 能力视为可选。** `drv_storage_virtio_blk.c:534`：`if (out->have_common && out->have_notify && out->have_device) return 0;`，即缺少 ISR cap 也算探测成功。手册 §4.1.4.5.1（`:2838`）"The device MUST present at least one VIRTIO_PCI_CAP_ISR_CFG capability." 是**设备**义务，驱动宽以待之不违反驱动侧条款；但若设备确实缺 ISR cap，`virtio_blk_ack_irq`（`:399-403`）读 `d->isr + 0`（`:402`） 会命中未初始化地址。源码未说明此时 `d->isr` 的取值（`virtio_blk_scan_caps` 未命中时不赋值）。属**防御不足**，是否构成实际风险取决于 `g_dev` 是否被清零——该点本轮未逐行确认，列入存疑。

**Q-4 `queue_size` 回写与"MAY reduce"的边界。** `drv_storage_virtio_blk.c:659-669` 的注释（`:659-661`）称"QEMU 报告 256，1024 保持请求环足够长"，但代码实际是**向下取 2 的幂且不超过设备报告值**，只会等于或小于设备值，符合 "A driver MAY reduce the queue size; never increase it"，该注释中 "1024" 的表述与实际 clamp 逻辑（`VIRTIO_BLK_QUEUE_SIZE_MAX`）无关，属注释易误解，不构成不合规。

**Q-5 LSI 连续 8 位读之间的 12 CLK 延时（对应 L-05）。** 手册 `:6316-6320` 用 "insert a delay" 表述，未使用 MUST/SHALL，故本报告记为"部分合规"而非"不合规"。但需说明：该延时的作用是"ensure that the interrupts clear properly"，缺少它是否会导致中断标志清除不彻底，本轮无证据可判定（若成立则会波及 `lsi_poll_irq` 对 ISTAT0 的轮询判定）。本轮**没有**证据能证明 site=2 / site=7 两类 wedge 与该缺失延时相关（两类现场的 `dstat` 均为 `0x80`，显示 SIR 并未置位），但也无法排除。列入存疑，不建议在未定位根因前改动。

**Q-6 `scsi_stress` 的容量断言依赖设备而非驱动。** `drv_storage_scsi.c:923-941` 用 `d->sectors` 作为越界 LBA 去做"应被拒"的断言，而驱动本身无容量校验（见 N-2）。该断言能否通过完全取决于设备是否按 SBC-3 READ(10) `:7897-7900` / WRITE(10) `:10414-10417` 回 CHECK CONDITION。若换用不严格实现 SBC-3 的设备（或设备侧容量与 `d->sectors` 不一致），该断言会给出误导性结果。属测试设计问题，列入存疑。

**Q-7 `scsi_read_capacity` 对 `last_lba == 0xFFFFFFFF` 的处理前提。** `:548-556` 以"最后 LBA 恰为全 F"作为升级到 RC16 的唯一条件。按 SBC-3 `:8138-8145`，设备在容量超过 RC10 可表示上限时**应**返回 `FFFF_FFFFh`，因此该前提成立；但若设备容量恰好等于 2^32 块（边界情形），PMI=0 时设备按 `:8142-8145` 应返回 `min(last LBA, FFFF_FFFFh)` = `FFFF_FFFFh`，此时驱动会误升级到 RC16。RC16 路径本身已按 N-3 修复（CDB 字段正确），故误升级只会多花一次命令、不会返回错误容量；但该边界情形**无实测覆盖**（实测设备 1 GiB，从未触发），列入存疑。

---

## 6. 结论摘要

- **不合规项：3 条（审查结束后均已由 Lead 修复）**
  - **N-1** `drv_storage_virtio_blk.c:672-674`（发现时）：64 位队列地址字段用 64 位单次写，违反 VIRTIO 1.2 §4.1.3.1（`virtio-1.2.txt:2527-2529`）。**已修复**：`vmmio_r64`/`vmmio_w64` 改为低/高 32 位两次访问（`:350-366`）。
  - **N-2** `drv_storage_virtio_blk.c:999-1026`、`drv_storage_scsi.c:564-602`/`:608-636`、`ocos/services/block/src/svc_block_drivers.c:152-185`（发现时）：无容量越界校验，违反 VIRTIO 1.2 §5.2.6.1（`:5427`）。**已修复**：`scsi_blk_read`/`scsi_blk_write`（`:615-653`）与 virtio 读写钩子均加溢出安全容量门。
  - **N-3** `drv_storage_scsi.c:125-140`（发现时）：READ CAPACITY(16) 的 ALLOCATION LENGTH 写在字节 6..9（应为 10..13），且 LBA 未全清，违反 SBC-3 Table 64（`SBC-3.txt:8173-8193`）。**已修复**：`cdb[2..9]` 全清、`cdb[10..13]` 承载 ALLOCATION LENGTH（现 `:125-147`）；`tests/host_scsi_test.c:297-308` 已由"断言 `cdb[9]==32`"改为全 16 字节字段比对。
- **部分合规项：3 条**（V-03 传输分流方式、S-13 越界责任在设备侧、L-05 缺少手册建议的读间延时）
- **已合规项：45 条（矩阵口径）；§4 另按实现点列出 54 项**（详见 §4，逐项含源码位置与手册依据，**不得推倒重写**）
- **未覆盖项：4 条**（U-1 无 SAS 驱动、U-2 相邻驱动未纳入、U-3 无 QEMU 源码、U-4 交叉引用 `manual-verification.md`）
- **存疑项：7 条**（Q-1 1 GiB 失败存在 site=2 与 site=7 两类现场、共 9 次 FAIL，纯间歇性未解决；Q-2 旧日志与源码版本错位（仅限早于该修正的二进制）；Q-3 ISR 能力可选；Q-4 注释易误解；Q-5 读间延时缺失；Q-6 测试断言依赖设备；Q-7 RC10→RC16 升级边界）
- **临时诊断代码**：审查期间存在于 `drv_storage_scsi_lsi.c`，**审查结束时已全部清除**（`lsi_wedge` 改无参、`last_*` 与 `live_*` 打印块删除、`LSI_PARK_TIMEOUT_TICKS` 与 `core_timer.h` 移除），保留 `wedged` 安全机制本身。详见 §3.2，**不计入不合规**。
- **本轮未修改任何源码**；未运行 `make` / `qemu` / `git commit` / `git checkout`。§3.1 所列修复与 §3.2 所列清除均由 Lead 完成，非本报告作者所为。

### 6.1 证据强度说明（供收口时权衡）

| 判定 | 证据类型 | 强度 |
|---|---|---|
| N-1 / N-2 / N-3 | 手册条款 vs 源码逐行比对 | **强**（可对着手册表格逐字段复核，不依赖运行时证据） |
| V-03 / S-13 / L-05 | 手册表述与实现路径差异 | 中（涉及"义务主体"与"建议性措辞"的解释，已在各行给出原文） |
| Q-1 两类现场 | 现场日志的寄存器值 + 手册位定义 | 中偏强（字段值确定，site 编号到分支的对应因诊断代码已删除而弱化） |
| Q-2 版本错位 | `git log -S` 无命中 + 日志措辞差异 | 中（仅能证明"该旧日志非当前源码产物"，不能推广到所有日志） |
| Q-3..Q-7 | 源码缺省行为/测试设计 | 弱至中，均明确标注为存疑而非结论 |

> **关于本轮的核心未决问题**：1 GiB `scsi_stress` 失败经穷尽扫描共 13 份相关日志（4 PASS / 9 FAIL），失败分为 site=2（写路径、`rc=-2` 超时）、site=7（读路径、`rc=0` 但状态检查不满足）与 `log-scsi-gb.log`（读阶段 lba=0、无 WEDGE）三类特征。全部为**间歇性**，同一 build 下既出现 PASS 也出现 FAIL。**本轮未定位根因**，且由于诊断代码已清除、无失败运行的 trace，现有证据不足以进一步收敛。建议后续如需定位，保留一份失败运行的 QEMU trace（当前 4 份 trace 全部来自通过的运行）。
