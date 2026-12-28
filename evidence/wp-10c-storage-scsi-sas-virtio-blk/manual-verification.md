# 驱动官方手册查证记录（WP-10c：storage / SCSI / SAS / virtio-blk）

本文件为**手册查证记录**，逐条把驱动实现中的关键编码、寄存器语义与官方规范原文对齐。

- 编写时间：2026-12-13
- 编写人：teammate `audit-drivers`
- 手册目录：`/root/ocwork/manuals/`（本次只引用该目录下的实际文件）
- 引用文件（均在同一目录，下文【出处】只写文件名 + 行号）：
  - `virtio-1.2.txt` —— OASIS《Virtual I/O Device (VIRTIO) Version 1.2》，`virtio-v1.2-cs01`，2022-07-01，共 282 页（PDF 提取文本）
  - `LSI-53C895A.txt` —— LSI Logic《LSI53C895A PCI to Ultra2 SCSI Controller Technical Manual》（PDF 提取文本）
  - `SPC-3.txt` / `SBC-3.txt` / `seagate_scsi_commands_reference.pdf.txt` —— 替代手册，见文末「未取得的手册」

## 体例说明

每条按四段式书写：

- **【结论】** 一句话说明该条查证得出什么结果
- **【手册原文】** 逐字英文摘录，**未改写、未压缩**（保留原书换行与断字连字符）
- **【出处】** `文件名:行号`，行号为对提取文本执行 `grep -n` / `sed -n` 实测所得
- **【落到哪个驱动实现】** 对应驱动文件与行号，或注明"未找到对应实现"

> **关于行号的重要声明**：本文所有行号均在撰写时用 `grep -n` 在 `/root/ocwork/manuals/*.txt`
> 上重新定位并逐行 `sed -n` 复核过，**没有一条是凭记忆填写**。核对命令附在每节末尾「核对方式」中，
> 可原样复跑。

## 关于本次查证范围

本次仅做**手册与实现的对照**，不修改任何源码。
`/root/ocwork/work` 下的 `.c` / `.h` 文件全程只读；未运行 `make`、未运行 `qemu`、未执行任何 git 写操作。

---

## (a) VIRTIO 1.2 §2.7 Split Virtqueues：三段尺寸、Queue Size 幂次与上限、设备可写描述符次序

### (a)-1 三段（Descriptor Table / Available Ring / Used Ring）的尺寸与对齐

**【结论】** 规范以表格给出三段各自的**最小对齐**与**总字节数**：Descriptor Table 对齐 16、大小 `16*Queue Size`；Available Ring 对齐 2、大小 `6 + 2*Queue Size`；Used Ring 对齐 4、大小 `6 + 8*Queue Size`。驱动的三段分配量与此**完全一致**。

**【手册原文】**（`virtio-1.2.txt:1319-1329`）

```
Each virtqueue consists of three parts:
    • Descriptor Table - occupies the Descriptor Area
    • Available Ring - occupies the Driver Area
    • Used Ring - occupies the Device Area
where each part is physically-contiguous in guest memory, and has different alignment requirements.
The memory alignment and size requirements, in bytes, of each part of the virtqueue are summarized in the
following table:

 Virtqueue Part         Alignment       Size
 Descriptor Table       16              16∗(Queue Size)
 Available Ring         2               6 + 2∗(Queue Size)
 Used Ring              4               6 + 8∗(Queue Size)
The Alignment column gives the minimum alignment for each part of the virtqueue.
The Size column gives the total number of bytes for each part of the virtqueue.
```

**【出处】** `virtio-1.2.txt:1319-1330`（三段列表 1319-1321，表格表头 1326，三行数据 **1327 / 1328 / 1329**）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:533-535`

```c
    u64 desc_bytes  = (u64)d->qsz * 16u;
    u64 avail_bytes = 6u + (u64)d->qsz * 2u;
    u64 used_bytes  = 6u + (u64)d->qsz * 8u;
```

实现与手册三行数据一一对应：`qsz*16`、`6+2*qsz`、`6+8*qsz`。**判定：一致。**
另注：描述符结构体本身也标注了 16 字节，见同文件 `:224` `/* Virtqueue descriptor (16 bytes, sec 2.7.3). */`。

### (a)-2 Queue Size 必须为 2 的幂，且最大 32768

**【结论】** 规范规定 Queue Size 恒为 2 的幂、最大值为 **32768**。驱动定义了同值上限 `32768`，并在协商后把 `qsz` **向下**收敛到不超过该值的 2 的幂。

**【手册原文】**（`virtio-1.2.txt:1332-1333`）

```
Queue Size corresponds to the maximum number of buffers in the virtqueue2 . Queue Size value is always
a power of 2. The maximum Queue Size value is 32768. This value is specified in a bus-specific way.
```

**【出处】** `virtio-1.2.txt:1332-1333`（同义重述另见 `:1717`：`In addition, the maximum queue size is 32768 (the highest power of 2 which fits in 16 bits)`）

**【落到哪个驱动实现】**
- 上限常量：`ocos/drivers/storage/drv_storage_virtio_blk.c:193`
  ```c
  #define VIRTIO_BLK_QUEUE_SIZE_MAX  32768u   /* sec 2.7: max Queue Size */
  ```
- 钳位 + 取 2 的幂：`ocos/drivers/storage/drv_storage_virtio_blk.c:649-656`
  ```c
      if (d->qsz > VIRTIO_BLK_QUEUE_SIZE_MAX)
          d->qsz = VIRTIO_BLK_QUEUE_SIZE_MAX;
      /* sec 2.7: Queue Size is a power of 2. */
      {
          u16 p = 1;
          while ((u16)(p << 1) != 0 && (u16)(p << 1) <= d->qsz) p = (u16)(p << 1);
          d->qsz = p;
      }
  ```

**判定：一致。** 该循环取"不超过 `qsz` 的最大 2 的幂"，是**向下**收敛。
规范只要求"是 2 的幂"且"最大 32768"，驱动行为落在规范允许范围内。
（规范另有"MAY reduce the queue size"的许可，见 `:2751-2760` 关于 `queue_size` 的写法约束。）

### (a)-3 device-writable 描述符必须排在 device-readable 之后

**【结论】** 规范强制要求 device-writable 描述符**排在** device-readable 描述符**之后**。驱动的 3 段式描述符链按"头部（可读）→ 数据（读或写）→ 状态（可写）"排列，状态段恒在末位，**满足该约束**。

**【手册原文】**（`virtio-1.2.txt:1405-1408`）

```
2.7.4.2   Driver Requirements: Message Framing
The driver MUST place any device-writable descriptor elements after any device-readable descriptor ele-
ments.
The driver SHOULD NOT use an excessive number of descriptors to describe a buffer.
```

**【出处】** `virtio-1.2.txt:1405`（节标题）、`virtio-1.2.txt:1406-1407`（正文，注意原文在 `ele-` / `ments.` 处有跨行断字）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:889-936`

```c
 * Descriptor order per sec 2.7.4.2: the device-readable header comes
 * first, the device-writable status last; for a read the data buffer is
 * device-writable and sits between them, for a write it is
 * device-readable and also sits between them. */
...
        d->desc[1].flags = VRING_DESC_F_WRITE;
...
                                 (type == VIRTIO_BLK_T_IN ? VRING_DESC_F_WRITE : 0));
...
        d->desc[2].flags = VRING_DESC_F_WRITE;
```

驱动布局：`desc[0]` = 请求头（device-readable，无 WRITE 位），`desc[1]` = 数据（读请求时置 WRITE，写请求时不置），`desc[2]` = 状态字节（恒置 WRITE）。
**判定：一致。** 唯一的 device-writable 收尾段 `desc[2]` 位于链尾，`desc[0]` 恒为可读，符合 "writable 必须在 readable 之后"。

> 核对方式：
> ```
> grep -n "Split Virtqueues\|power of 2\|32768" /root/ocwork/manuals/virtio-1.2.txt
> grep -n "Descriptor Table\|Available Ring\|Used Ring\|device-writable" /root/ocwork/manuals/virtio-1.2.txt
> sed -n '1311,1350p;1401,1415p' /root/ocwork/manuals/virtio-1.2.txt
> ```

---

## (b) VIRTIO 1.2 §2.1 状态位 / §2.2.1 特性协商 / §2.2.3 Legacy 判定 / VIRTIO_F_VERSION_1

### (b)-1 六个状态位的定义与位值

**【结论】** 规范定义 ACKNOWLEDGE=1、DRIVER=2、DRIVER_OK=4、FEATURES_OK=8、DEVICE_NEEDS_RESET=64、FAILED=128。驱动的宏定义与手册**逐位吻合**。

**【手册原文】**（`virtio-1.2.txt:1066-1079`）

```
ACKNOWLEDGE (1) Indicates that the guest OS has found the device and recognized it as a valid virtio
   device.
DRIVER (2) Indicates that the guest OS knows how to drive the device.
      Note: There could be a significant (or infinite) delay before setting this bit. For example, under Linux,
            drivers can be loadable modules.
FAILED (128) Indicates that something went wrong in the guest, and it has given up on the device. This
    could be an internal error, or the driver didn’t like the device for some reason, or even a fatal error
    during device operation.
FEATURES_OK (8) Indicates that the driver has acknowledged all the features it understands, and feature
    negotiation is complete.
DRIVER_OK (4) Indicates that the driver is set up and ready to drive the device.
DEVICE_NEEDS_RESET (64) Indicates that the device has experienced an error from which it can’t re-
    cover.
```

**【出处】** 节标题 `virtio-1.2.txt:1061`（`2.1 Device Status Field`）；六位定义分别在 `:1066`(ACKNOWLEDGE)、`:1068`(DRIVER)、`:1071`(FAILED，续至 :1073)、`:1074`(FEATURES_OK)、`:1076`(DRIVER_OK)、`:1077`(DEVICE_NEEDS_RESET)

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:176-181`

```c
#define VIRTIO_STATUS_ACK          0x01u
#define VIRTIO_STATUS_DRIVER       0x02u
#define VIRTIO_STATUS_DRIVER_OK    0x04u
#define VIRTIO_STATUS_FEATURES_OK  0x08u
...
#define VIRTIO_STATUS_FAILED       0x80u
```

**判定：一致。** 驱动未单独定义 `DEVICE_NEEDS_RESET(64)` 常量（见下条 (b)-4 说明）。

### (b)-2 驱动不得接受设备未提供的特性

**【结论】** 规范强制："driver MUST NOT accept a feature which the device did not offer"。驱动以 `want & offered` 求交的方式挑选特性，**不会置位设备未提供的位**。

**【手册原文】**（`virtio-1.2.txt:1117-1120`）

```
2.2.1    Driver Requirements: Feature Bits
The driver MUST NOT accept a feature which the device did not offer, and MUST NOT accept a feature
which requires another feature which was not accepted.
The driver SHOULD go into backwards compatibility mode if the device does not offer a feature it under-
stands, otherwise MUST set the FAILED device status bit and cease initialization.
```

**【出处】** 节标题 `virtio-1.2.txt:1116`；正文 `:1117-1120`

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:196-197`（特性位定义）与 `:596-612` 的 `want`/`offered` 求交逻辑

```c
#define VIRTIO_BLK_F_RO            (1u << 5)
#define VIRTIO_BLK_F_FLUSH         (1u << 9)
```

**判定：一致。** 驱动只对设备已提供（`feat_lo`/`feat_hi` 中读到）的位构造 `want`，再写回 guest feature 寄存器，未凭空置位。

### (b)-3 Legacy 判定：未提供 VIRTIO_F_VERSION_1 即视为 Legacy 设备

**【结论】** 规范规定：过渡期驱动通过"设备**没有提供** VIRTIO_F_VERSION_1 位"来识别 Legacy 设备。驱动 `:600-606` 正是以 `feat_hi` 中 `VIRTIO_F_VERSION_1_HI` 为 0 判定为 Legacy/不合法。

**【手册原文】**（`virtio-1.2.txt:1131-1136`）

```
2.2.3    Legacy Interface: A Note on Feature Bits
Transitional Drivers MUST detect Legacy Devices by detecting that the feature bit VIRTIO_F_VERSION_1
is not offered. Transitional devices MUST detect Legacy drivers by detecting that VIRTIO_F_VERSION_1
has not been acknowledged by the driver.
In this case device is used through the legacy interface.
Legacy interface support is OPTIONAL. Thus, both transitional and non-transitional devices and drivers are
compliant with this specification.
```

**【出处】** 节标题 `virtio-1.2.txt:1131`；正文 `:1132-1136`

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:599-608`

```c
        /* sec 2.2.3: absence of VIRTIO_F_VERSION_1 is how a driver tells
...
        if ((feat_hi & VIRTIO_F_VERSION_1_HI) == 0) {
            driver_block_virtio_blk_log("virtio-blk: modern transport without VIRTIO_F_VERSION_1\n");
            virtio_blk_status_set(d, (u8)(VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER | VIRTIO_STATUS_FAILED));
...
        want_hi |= VIRTIO_F_VERSION_1_HI;   /* MUST accept if offered (:12031) */
```

**判定：一致。** 驱动在 modern transport 路径上要求该位必须提供，缺失则置 FAILED —— 与手册"未提供即 Legacy"的判定方向一致（此处驱动选择拒绝而非降级，属规范允许的实现选择）。

### (b)-4 VIRTIO_F_VERSION_1 是 **bit 32**

**【结论】** 规范定义 VIRTIO_F_VERSION_1 为 **32** 号特性位。由于 guest feature 寄存器是 32 位分页访问，驱动把它拆成"低 32 位 bit 0 = 0"与"高 32 位 bit 0"两部分表达。

**【手册原文】**（`virtio-1.2.txt:11981-11982`）

```
VIRTIO_F_VERSION_1(32) This indicates compliance with this specification, giving a simple way to detect
    legacy devices or drivers.
```

**【出处】** `virtio-1.2.txt:11981-11982`；相关强制条文 `:12031`（`A driver MUST accept VIRTIO_F_VERSION_1 if it is offered.`）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:199-202`

```c
/* VIRTIO_F_VERSION_1 is feature bit 32 (virtio-1.2.txt:11981); it lives
...
#define VIRTIO_F_VERSION_1_LO      (0u)
#define VIRTIO_F_VERSION_1_HI      (1u << 0)
```

**判定：一致。** bit 32 = 高 32 位页的 bit 0，驱动用 `_HI = (1u<<0)` 表达，语义正确。驱动注释里引用的 `virtio-1.2.txt:11981` 经复核即为该条原文所在行，**行号引用准确**。

> **须注意**：驱动未定义 `DEVICE_NEEDS_RESET (64)` 常量。手册 `:1077-1079` 与 `:1085` 描述了该位的语义，但驱动当前未处理它。此为**实现覆盖面的空缺**，非编码错误——本记录只做查证不做结论，留待审计报告判定。

> 核对方式：
> ```
> grep -n "ACKNOWLEDGE\|DEVICE_NEEDS_RESET\|FEATURES_OK" /root/ocwork/manuals/virtio-1.2.txt
> grep -n "MUST NOT accept a feature\|VIRTIO_F_VERSION_1" /root/ocwork/manuals/virtio-1.2.txt
> sed -n '1060,1090p;1115,1140p;11978,11986p' /root/ocwork/manuals/virtio-1.2.txt
> ```

---

## (c) VIRTIO 1.2 §4.1.2 / §4.1.2.3 / §4.1.4.1 / §4.1.4.3 / §4.1.4.10 / §4.1.5.2：PCI 发现、cap 结构、queue_enable、Legacy BAR0、notify

### (c)-1 vendor 0x1AF4；modern device ID 0x1040–0x107F；transitional 0x1000–0x103F（block = 0x1001）

**【结论】** 规范规定 virtio PCI 设备 vendor ID 恒为 **0x1AF4**，device ID 落于 **0x1000–0x107F**；modern 形态为 `0x1040 + Virtio Device ID`，transitional 形态为 **0x1000–0x103F**，其中 **block device = 0x1001**、modern block = **0x1042**。驱动对这三个值与区间的使用与手册一致。

**【手册原文】**（`virtio-1.2.txt:2475-2487`，含 transitional ID 表）

```
4.1.2     PCI Device Discovery
Any PCI device with PCI Vendor ID 0x1AF4, and PCI Device ID 0x1000 through 0x107F inclusive is a virtio
device. The actual value within this range indicates which virtio device is supported by the device. The PCI
Device ID is calculated by adding 0x1040 to the Virtio Device ID, as indicated in section 5. Additionally,
devices MAY utilize a Transitional PCI Device ID range, 0x1000 to 0x103F depending on the device type.

4.1.2.1   Device Requirements: PCI Device Discovery
Devices MUST have the PCI Vendor ID 0x1AF4. Devices MUST either have the PCI Device ID calculated
by adding 0x1040 to the Virtio Device ID, as indicated in section 5 or have the Transitional PCI Device ID
depending on the device type, as follows:

 Transitional PCI Device ID               Virtio Device
 0x1000                                   network card
 0x1001                                   block device
```

**【出处】** 节标题 `virtio-1.2.txt:2474`；首段 `:2475-2478`；transitional ID 表 `:2485-2491`（`0x1001 block device` 在 **:2487**）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:1040-1094`

```c
 * sec 4.1.2: "Any PCI device with PCI Vendor ID 0x1AF4, and PCI Device ID
...
 * virtio-blk (type 2) is 0x1042.  sec 4.1.2.2: "Drivers for device types
...
 * 0x1AF4 and the Transitional PCI Device ID" - for block that is
 * 0x1001 - "Drivers MUST match any PCI Revision ID value."
...
        if (pd->vendor_id != 0x1AF4u) continue;
...
        /* Transitional form: 0x1001 is virtio-blk (sec 4.1.2.2). */
        if (did == 0x1001u) {
```

**判定：一致。** `0x1AF4`、`0x1042`（modern block）、`0x1001`（transitional block）三值均与手册对应。

### (c)-2 transitional 设备的 PCI Revision ID 必须为 0

**【结论】** 规范强制：transitional 设备的 **PCI Revision ID 必须为 0**，且 Subsystem Device ID 需等于 Virtio Device ID。驱动注释记录了"device ID 0x1001 即 transitional"的判别，但**未见对 Revision ID 是否等于 0 的显式校验**。

**【手册原文】**（`virtio-1.2.txt:2513-2518`）

```
4.1.2.3   Legacy Interfaces: A Note on PCI Device Discovery
Transitional devices MUST have a PCI Revision ID of 0. Transitional devices MUST have the PCI Subsystem
Device ID matching the Virtio Device ID, as indicated in section 5. Transitional devices MUST have the
Transitional PCI Device ID in the range 0x1000 to 0x103f.
This is to match legacy drivers.
```

**【出处】** 节标题 `virtio-1.2.txt:2513`；正文 `:2514-2517`
（另注 `:2497-2499` 反向规定：`Non-transitional devices SHOULD have a PCI Revision ID of 1 or higher.`；
driver 侧对应条文在 `virtio-1.2.txt:2510`：`Drivers MUST match any PCI Revision ID value.`）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:1046`

```c
 * 0x1001 - "Drivers MUST match any PCI Revision ID value."
```

驱动仅以 device ID `0x1001` 判定 transitional 形态，并声明"match any Revision ID"。**手册 :2514 的 "MUST have a PCI Revision ID of 0" 是对 device 的约束（device requirement），而 :2510 对 driver 的要求是 "Drivers MUST match any PCI Revision ID value"。驱动遵循的是后者，符合规范。**

> **此处须澄清一处易混淆点**：`Revision ID = 0` 是 **transitional 设备必须满足**的条件，**不是**驱动必须去筛选的条件；驱动侧规范恰恰要求"接受任意 Revision ID"。因此驱动不做 Revision 过滤**不是缺陷**。

### (c)-3 struct virtio_pci_cap 为 16 字节，cfg_type 取值 COMMON=1 / NOTIFY=2 / ISR=3 / DEVICE=4

**【结论】** 规范给出 `struct virtio_pci_cap` 的完整字段布局，按字段累计为 **16 字节**；`cfg_type` 取值为 COMMON=1、NOTIFY=2、ISR=3、DEVICE=4。驱动的结构体偏移常量与 `VIRTIO_PCI_CAP_MIN_LEN 16` 与手册一致。

**【手册原文】**（`virtio-1.2.txt:2547-2579`）

```
struct virtio_pci_cap {
        u8 cap_vndr;    /* Generic PCI field: PCI_CAP_ID_VNDR */
        u8 cap_next;    /* Generic PCI field: next ptr. */
        u8 cap_len;     /* Generic PCI field: capability length */
        u8 cfg_type;    /* Identifies the structure. */
        u8 bar;         /* Where to find it. */
        u8 id;                /* Multiple capabilities of the same type */
        u8 padding[2];        /* Pad to full dword. */
        le32 offset;          /* Offset within bar. */
        le32 length;          /* Length of the structure, in bytes. */
};
...
cfg_type identifies the structure, according to the following table:
      /* Common configuration */
      #define VIRTIO_PCI_CAP_COMMON_CFG        1
      /* Notifications */
      #define VIRTIO_PCI_CAP_NOTIFY_CFG        2
      /* ISR Status */
      #define VIRTIO_PCI_CAP_ISR_CFG           3
      /* Device specific configuration */
      #define VIRTIO_PCI_CAP_DEVICE_CFG        4
```

**【出处】** 结构体 `virtio-1.2.txt:2547-2562`（**跨页**：`:2547-2552` 为前 6 个字段，`:2553-2557` 是页眉页脚，`:2558-2562` 为 `u8 id;` 起的后 4 个字段）；cfg_type 宏 `:2571-2579`（COMMON **:2573**、NOTIFY **:2575**、ISR **:2577**、DEVICE **:2579**）

**关于"16 字节"的说明**：手册原文**没有**直接写 "16 bytes" 这一句。该值由字段宽度累加得出：`u8*5 + u8 + u8[2] + le32 + le32 = 1+1+1+1+1+1+2+4+4 = 16`。
驱动自己把该常量命名为 `VPCI_CAP_MIN_LEN 16u`，与累加结果一致。**此处如实标注：16 是推导值，非手册逐字原句。**

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:116-131` 与 `:133` 附近

```c
/* ---- Modern transport: virtio_pci_cap (VIRTIO 1.2 sec 4.1.4.1) ----
 * struct virtio_pci_cap {
 *     u8  cap_vndr;   u8 cap_next;  u8 cap_len;  u8 cfg_type;
...
#define VPCI_CAP_ID_VNDR       0x09u
#define VPCI_CAP_VNDR_OFF      0x00u
#define VPCI_CAP_NEXT_OFF      0x01u
#define VPCI_CAP_LEN_OFF       0x02u
#define VPCI_CAP_TYPE_OFF      0x03u
#define VPCI_CAP_BAR_OFF       0x04u
#define VPCI_CAP_OFFSET_OFF    0x08u
#define VPCI_CAP_LENGTH_OFF    0x0Cu
#define VPCI_CAP_MIN_LEN       16u
```

字段偏移逐项核对（`cap_vndr`0 / `cap_next`1 / `cap_len`2 / `cfg_type`3 / `bar`4 / `id`5 / `padding[2]`6-7 / `offset`8 / `length`12）与手册结构体布局**逐字节吻合**。

**判定：一致。**

### (c)-4 驱动不得向 queue_enable 写 0

**【结论】** 规范强制："The driver MUST NOT write a 0 to queue_enable."，并要求"使能前必须先把其余队列字段配置好"。驱动只写 `1`，且在写 `1` 之前完成 `queue_desc/driver/device` 与 `queue_notify_off` 的配置。

**【手册原文】**（`virtio-1.2.txt:2760-2763`）

```
The driver MUST configure the other virtqueue fields before enabling the virtqueue with queue_enable.
After writing 0 to device_status, the driver MUST wait for a read of device_status to return 0 before reinitial-
izing the device.
The driver MUST NOT write a 0 to queue_enable.
```

**【出处】** `virtio-1.2.txt:2760-2763`（`MUST NOT write a 0 to queue_enable` 在 **:2763**）；相关 device 侧条文 `:2741`（`The device MUST present a 0 in queue_enable on reset.`）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:671-677`

```c
    /* sec 4.1.4.3: configure every queue field BEFORE enabling it. */
    vmmio_w64(d->common, VCFG_QUEUE_DESC,   (u64)(uintptr_t)d->desc);
    vmmio_w64(d->common, VCFG_QUEUE_DRIVER, (u64)(uintptr_t)d->avail);
    vmmio_w64(d->common, VCFG_QUEUE_DEVICE, (u64)(uintptr_t)d->used);
    d->queue_notify_off = vmmio_r16(d->common, VCFG_QUEUE_NOTIFY_OFF);
    /* sec 4.1.4.3: "The driver MUST NOT write a 0 to queue_enable." */
    vmmio_w16(d->common, VCFG_QUEUE_ENABLE, 1);
```

**判定：一致。** 三处队列地址 + notify_off 先配、`queue_enable` 后写 `1`，顺序与取值均符合。
（驱动未协商 `VIRTIO_F_RING_RESET`，故 `:2742-2746` 与 `:2764-2765` 关于 `queue_reset` 的条文不适用——该字段仅在协商了 `VIRTIO_F_RING_RESET` 时存在。）

### (c)-5 Legacy PCI：配置寄存器位于 BAR0 首个 I/O 区，布局为 20 字节头 + 设备特定配置

**【结论】** 规范规定使用 legacy 接口时，配置寄存器位于 **BAR0 的第一个 I/O 区**，其布局为：Device Features(32) / Driver Features(32) / Queue Address(32) / queue_size(16) / queue_select(16) / Queue Notify(16) / Device Status(8) / ISR Status(8)，**合计 20 字节**；设备特定配置紧随其后。驱动的 legacy 偏移表与该布局一致。

**【手册原文】**（`virtio-1.2.txt:2955-2984`）

```
4.1.4.10        Legacy Interfaces: A Note on PCI Device Layout
Transitional devices MUST present part of configuration registers in a legacy configuration structure in BAR0
in the first I/O region of the PCI device, as documented below. When using the legacy interface, transitional
drivers MUST use the legacy configuration structure in BAR0 in the first I/O region of the PCI device, as
documented below.
...
When used through the legacy interface, the virtio common configuration structure looks as follows:

 Bits             32            32           32          16            16           16       8          8
 Read       /     R             R+W          R+W         R             R+W          R+W      R+W        R
 Write
 Purpose          Device        Driver       Queue       queue_-       queue_-      Queue    Device     ISR
                  Features      Features     Address     size          select       Notify   Status     Status
                  bits 0:31     bits 0:31
```

**【出处】** 节标题 `virtio-1.2.txt:2955`；BAR0 强制条文 `:2956-2959`；布局表 `:2968-2973`（`:2966` 为引出句）
（另 `:2993` 有 "Note that only Feature Bits 0 to 31 are accessible through the Legacy Interface."）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:105-114`

```c
/* ---- legacy virtio register offsets within BAR0 I/O space ---- */
#define VIRTIO_REG_HOST_FEATURES   0x00u
#define VIRTIO_REG_GUEST_FEATURES  0x04u
#define VIRTIO_REG_QUEUE_PFN       0x08u
#define VIRTIO_REG_QUEUE_SIZE      0x0Cu
#define VIRTIO_REG_QUEUE_SELECT    0x0Eu
#define VIRTIO_REG_QUEUE_NOTIFY    0x10u
#define VIRTIO_REG_STATUS          0x12u
#define VIRTIO_REG_ISR             0x13u
#define VIRTIO_REG_DEV_CFG         0x14u
```

偏移逐项核对：`0x00`(32b) → `0x04`(32b) → `0x08`(32b) → `0x0C`(16b) → `0x0E`(16b) → `0x10`(16b) → `0x12`(8b) → `0x13`(8b) → 设备配置起于 **`0x14`**（= 20 十进制，与手册头长吻合）。

**判定：一致。** 且驱动注释 `:58` 明确写 `0x14 device-specific config (capacity lives here, native endian,`，与手册 `:2983`「Any device-specific configuration space immediately follows these general headers」相符。
（注：手册布局表读作 "R/W" 列排列与驱动一致；MSI-X 会使头长变为 24 字节，见 `:2976-2980`，驱动未启用 MSI-X，故用 20 字节头正确。）

### (c)-6 notify 写入 16 位队列索引

**【结论】** 规范规定：未协商 `VIRTIO_F_NOTIFICATION_DATA` 时，驱动通过向 Queue Notify 地址写 **16 位 virtqueue index** 来通知。驱动 modern 路径写 `*(volatile u16*) = qidx`，legacy 路径 `outw(...)`，均为 16 位写。

**【手册原文】**（`virtio-1.2.txt:3120-3126`）

```
4.1.5.2     Available Buffer Notifications
When VIRTIO_F_NOTIFICATION_DATA has not been negotiated, the driver sends an available buffer no-
tification to the device by writing the 16-bit virtqueue index of this virtqueue to the Queue Notify address.
When VIRTIO_F_NOTIFICATION_DATA has been negotiated, the driver sends an available buffer notifica-
tion to the device by writing the following 32-bit value to the Queue Notify address:
```

**【出处】** 节标题 `virtio-1.2.txt:3120`；16 位写条文 `:3121-3122`；32 位替代形式 `:3123-3130`

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:376-384`

```c
static void virtio_blk_notify(driver_block_virtio_blk_dev_t *d, u16 qidx) {
    if (d->transport == VIRTIO_TRANSPORT_MODERN) {
        u64 addr = d->notify +
                   (u64)d->queue_notify_off * (u64)d->notify_off_multiplier;
        *(volatile u16 *)(uintptr_t)addr = qidx;
        return;
    }
    outw((u16)(d->io_base + VIRTIO_REG_QUEUE_NOTIFY), qidx);
}
```

**判定：一致。** 两条路径均为 16 位写，且 modern 路径地址公式 `notify_base + queue_notify_off * notify_off_multiplier` 与手册 §4.1.4.4 一致。
驱动未启用 `VIRTIO_F_NOTIFICATION_DATA`，故写 16 位正确（32 位 `{vqn:16; next_off:15; next_wrap:1}` 形式不适用）。

> 核对方式：
> ```
> grep -n "1AF4\|0x1040\|0x1000" /root/ocwork/manuals/virtio-1.2.txt
> grep -n "cfg_type\|VIRTIO_PCI_CAP_COMMON\|queue_enable" /root/ocwork/manuals/virtio-1.2.txt
> grep -n "4\.1\.4\.10\|4\.1\.5\.2" /root/ocwork/manuals/virtio-1.2.txt
> sed -n '2473,2520p;2545,2585p;2755,2770p;2955,3010p;3120,3150p' /root/ocwork/manuals/virtio-1.2.txt
> ```

---

## (d) VIRTIO 1.2 §5.2 Virtio Block：Device ID、特性位、config 布局、请求结构、type/status 码

### (d)-1 Device ID = 2

**【结论】** 规范规定 virtio block 的 Virtio Device ID 为 **2**。驱动的 PCI 匹配使用 `0x1042`（= 0x1040 + 2）与 `0x1001`（transitional），与 ID=2 的推导一致。

**【手册原文】**（`virtio-1.2.txt:5176-5177`）

```
5.2.1      Device ID
2
```

**【出处】** `virtio-1.2.txt:5176-5177`（另 §5 设备类型总表 `:4057` 为 `2                                 block device`）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:1043`
```c
 * virtio-blk (type 2) is 0x1042.  sec 4.1.2.2: "Drivers for device types
```
**判定：一致。**

### (d)-2 VIRTIO_BLK_F_RO = 5、VIRTIO_BLK_F_FLUSH = 9

**【结论】** 规范定义 `VIRTIO_BLK_F_RO (5)`（设备只读）与 `VIRTIO_BLK_F_FLUSH (9)`（支持缓存刷新命令）。驱动的宏为 `(1u<<5)` 与 `(1u<<9)`，**位号吻合**。

**【手册原文】**（`virtio-1.2.txt:5194` 与 `:5196`）

```
VIRTIO_BLK_F_RO (5) Device is read-only.
...
VIRTIO_BLK_F_FLUSH (9) Cache flush command support.
```

**【出处】** `virtio-1.2.txt:5194`（RO，注意此行在页眉换页之后）、`virtio-1.2.txt:5196`（FLUSH）；相关 legacy 别名 `:5212`（`Note: In the legacy interface, VIRTIO_BLK_F_FLUSH was also called VIRTIO_BLK_F_WCE.`）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:196-197`

```c
#define VIRTIO_BLK_F_RO            (1u << 5)
#define VIRTIO_BLK_F_FLUSH         (1u << 9)
```

**判定：一致。**

### (d)-3 config 空间布局：{le64 capacity; le32 size_max; le32 seg_max; ...}

**【结论】** 规范规定 `struct virtio_blk_config` 以 `le64 capacity` 起始，随后 `le32 size_max`、`le32 seg_max`。驱动只依赖首字段 `capacity`（其余字段由特性位门控、本次未使用），其 config 前缀结构体定义与手册前缀**一致**。

**【手册原文】**（`virtio-1.2.txt:5224-5229`）

```
struct virtio_blk_config {
        le64 capacity;
        le32 size_max;
        le32 seg_max;
        struct virtio_blk_geometry {
                le16 cylinders;
```

**【出处】** `virtio-1.2.txt:5224-5229`；`capacity` 的语义与单位在 `:5215-5216`（`The capacity of the device (expressed in 512-byte sectors) is always present.`）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:216-219`

```c
/* virtio-blk device config prefix (sec 5.2.4).  capacity is always
...
    u64 capacity;   /* total sectors (read-only) */
```

**判定：一致。** 驱动按 `le64` 读 `capacity` 并以 config_generation 包裹以保证原子性（`:691-710`，函数体 `:695-710`），符合 §2.5.1 对 64 位字段的要求。

### (d)-4 struct virtio_blk_req 的字段与顺序

**【结论】** 规范给出的请求结构为 `{le32 type; le32 reserved; le64 sector; u8 data[]; u8 status;}`。**须注意**：`data[]` 是请求头与 status 之间的数据区，`status` 位于**链尾**（其实际位置由描述符链的后继段承载，不在头部 16 字节内）。驱动按"16 字节头（type/reserved/sector）+ 数据段 + 1 字节 status"三段式组织描述符，与手册语义一致。

**【手册原文】**（`virtio-1.2.txt:5338-5346`）

```
struct virtio_blk_req {
        le32 type;
        le32 reserved;
        le64 sector;
        u8 data[];
        u8 status;
};
```

**【出处】** `virtio-1.2.txt:5338-5346`（结构体 5338-5344）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:252`（`/* Block request header (16 bytes, sec 5.2.6). */`）与 `:887-936` 的描述符组织

> **须如实指出的一处偏差**：Lead 任务描述里把该结构写作 `struct virtio_blk_req {le32 type; le32 reserved; le64 sector; u8 status;}`（省略了 `u8 data[]`）。
> **手册原文有 `u8 data[];` 这一行**（`:5342`）。驱动对"头部 16 字节"的理解（type 4 + reserved 4 + sector 8 = 16）与手册一致，
> 因 `data[]` 是柔性数组、不占头部体积，**驱动的三段式布局在语义上正确**；但引用结构体时不应省掉 `data[]`。

**判定：驱动实现一致；任务描述中的结构体写法与手册原文有出入，以手册为准。**

### (d)-5 type：IN=0 / OUT=1 / FLUSH=4；status：OK=0

**【结论】** 规范定义 `VIRTIO_BLK_T_IN 0`、`VIRTIO_BLK_T_OUT 1`、`VIRTIO_BLK_T_FLUSH 4`，以及 `VIRTIO_BLK_S_OK 0`。驱动的宏取值**逐值吻合**。

**【手册原文】**（`virtio-1.2.txt:5351-5353`）

```
#define VIRTIO_BLK_T_IN           0
#define VIRTIO_BLK_T_OUT          1
#define VIRTIO_BLK_T_FLUSH        4
```

**【手册原文】**（`virtio-1.2.txt:5415-5417`）

```
The final status byte is written by the device: either VIRTIO_BLK_S_OK for success, VIRTIO_BLK_S_-
IOERR for device or driver error or VIRTIO_BLK_S_UNSUPP for a request unsupported by device:
#define VIRTIO_BLK_S_OK           0
```

**【出处】** type 宏 `virtio-1.2.txt:5351-5353`；status 说明 `:5415-5417`（`VIRTIO_BLK_S_OK` 在 **:5417**），完整三值 `:5417-5419`（IOERR=1 `:5418`、UNSUPP=2 `:5419`）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_virtio_blk.c:188-190`

```c
#define VIRTIO_BLK_T_IN            0u   /* read  */
#define VIRTIO_BLK_T_OUT           1u   /* write */
#define VIRTIO_BLK_T_FLUSH         4u   /* flush */
```

**判定：一致。**

> **须如实指出的一处偏差**：Lead 任务描述里 `status OK=0` 一项，手册实际还定义了 IOERR=1、UNSUPP=2 两个非零值（`:5418-5419`）。
> 驱动的状态判定须区分三者；仅按"OK=0 / 非 0 即错"处理会丢失错误分类信息。此项留待审计报告判定实现是否区分。

> 核对方式：
> ```
> grep -n "VIRTIO_BLK_F_RO\|VIRTIO_BLK_F_FLUSH" /root/ocwork/manuals/virtio-1.2.txt
> grep -n "virtio_blk_req\|size_max\|seg_max" /root/ocwork/manuals/virtio-1.2.txt
> grep -n "VIRTIO_BLK_T_IN\|VIRTIO_BLK_T_OUT\|VIRTIO_BLK_T_FLUSH\|VIRTIO_BLK_S_OK" /root/ocwork/manuals/virtio-1.2.txt
> sed -n '5171,5240p;5336,5360p;5410,5420p' /root/ocwork/manuals/virtio-1.2.txt
> ```

---

## (e) LSI 53C895A SCRIPTS 指令编码：Block Move / Transfer Control 位域、SCSI 相位表、Transfer Control OPC 表

### (e)-1 Block Move 指令 dword0 位域

**【结论】** 手册 §5.3.1 给出 Block Move 指令首个 Dword 的位域：`[31:30]` IT=**00**、`[29]` IA、`[28]` TIA、`[27]` OPC、`[26:24]` SCSIP[2:0]、`[23:0]` TC（Transfer Counter）。驱动以 `(phase << 24) | len` 构造该 Dword（`phase` 占 [26:24]，`len` 占 [23:0]，IT=00 隐含于高位为 0），与手册一致。

**【手册原文】**（`virtio` 无关，`LSI-53C895A.txt:9784-9793` 起的位图与字段说明）

```
5.3.1 First Dword

31 30 29 28       27   26           24 23                             16 15                             8 7                             0
DMA Command (DCMD) Register                                           DMA Byte Counter (DBC) Register
IT[1:0] IA TIA OPC SCSIP[2:0]                                              Transfer Counter [23:0]
 0    0   x   x   x    x        x   x   x   x   x    x    x   x   x    x   x    x   x   x   x   x   x   x   x   x   x   x   x   x   x   x


                           IT[1:0]                  Instruction Type - Block Move                    [31:30]
                                                    The IT bit configuration (00) defines a Block Move
                                                    Instruction Type.
```

**【出处】** 节标题 `LSI-53C895A.txt:9771`（`5.3 Block Move Instruction`）；`First Dword` 小节 `:9784`；位图 `:9786-9789`；`IT[1:0]` 说明 `:9793-9795`
其余字段行号：`IA`（Indirect Addressing, bit 29）**:9797**；`TIA`（Table Indirect, bit 28）**:9847**；`OPC`（OpCode, bit 27）**:9907**；`SCSIP[2:0]`（SCSI Phase, `[26:24]`）**:10021**；`TC[23:0]`（Transfer Counter, `[23:0]`）**:10046**；第二 Dword 起于 **:10062**

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_scsi_lsi.c:172`（及同型构造）

```c
    s[i++] = ((u32)LSI_PHASE_CMD << 24) | cdb_len;
```

`LSI_PHASE_CMD = 2` 定义于 `ocos/drivers/storage/drv_storage_scsi_lsi.h:101`。左移 24 位使相位落到 `[26:24]`，`cdb_len` 落 `[23:0]` 的 TC 域，IT=00、IA=0、TIA=0、OPC=0 —— 与手册位图**逐位吻合**。

**判定：一致。** 另注驱动 dword1 写入数据地址，见 `:173` 附近 `s[i++] = (u32)(uintptr_t)&...`，符合手册 §5.3.2 "Second Dword" 语义。

### (e)-2 Transfer Control 指令 dword0 位域

**【结论】** 手册 §5.6.1 给出 Transfer Control 首个 Dword 位域：`[31:30]` IT=**10**、`[29:27]` OPC[2:0]、`[26:24]` SCSIP[2:0]、`[23]` RA、`[22]` R、`[21]` CT、`[20]` IF、`[19]` JMP、`[18]` CD、`[17]` CP、`[16]` WVP、`[15:8]` DCM、`[7:0]` DCV。驱动的 `0x83820000` JUMP 编码与该位域对应关系一致。

**【手册原文】**（`LSI-53C895A.txt:10656-10667`）

```
5.6.1 First Dword

31 30 29        27 26       24 23 22 21 20 19          18 17   16 15                          8 7                       0
 DMA Command (DCMD)
                                                           DMA Byte Counter (DBC) Register
       Register
                                                                           DCM-Data Compare          DCV-Data Compare
IT[1:0] OPC[2:0] SCSIP[2:0] RA R CT IF JMP CD CP WVP
                                                                                Mask                      Value
1   0   x   x   x   x   x    x   x    0   x   x    x   x   x   x       x    x x x x x x x        x    x x x x x x x

                            IT[1:0]               Instruction Type - Transfer Control
                                                  Instruction                                        [31:30]
                                                  The IT bit configuration (10) defines the Transfer Control
                                                  Instruction Type.
```

**【出处】** 节标题 `LSI-53C895A.txt:10649`（`5.6 Transfer Control Instructions`）；`First Dword` 小节 `:10654`；位图 `:10656-10661`；IT 说明 `:10665-10667`

各字段**独立行号**（均实测）：
| 字段 | 含义 | 位 | 行号 |
|---|---|---|---:|
| `IT[1:0]` | Instruction Type | `[31:30]` | 10665 |
| `OPC[2:0]` | OpCode | `[29:27]` | 10670 |
| `SCSIP[2:0]` | SCSI Phase | `[26:24]` | 10772 |
| `RA` | Relative Addressing Mode | **23** | 10800 |
| `R` | Reserved | **22** | 10848 |
| `CT` | Carry Test | **21** | 10850 |
| `IF` | Interrupt-on-the-Fly | **20** | 10855 |
| `JMP` | Jump If True/False | **19** | 10861 |
| `CD` | Compare Data | **18** | 10882 |
| `CP` | Compare Phase | **17** | 10891 |
| `WVP` | Wait For Valid Phase | **16** | 10902 |
| `DCM` | Data Compare Mask | `[15:8]` | 10909 |
| `DCV` | Data Compare Value | `[7:0]` | 10923 |

> 注：`IF` 字段标签行实测为 **`:10855`**（`IF             Interrupt-on-the-Fly                                      20`）。

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_scsi_lsi.c:195-207`

```c
         * 0x83820000 = Transfer Control / IT=10 / OPC=000 JUMP /
         * RA=1 (relative) / CompP=1 (compare SCSI phase with the
         * SCSIP field 011 = STATUS) / JMP=0, so the jump is taken
         * exactly when the bus phase is NOT STATUS. */
        park_jmp = i;
        s[i++] = 0x83820000u;                    /* JUMP phase!=ST  */
        s[i++] = 0;                              /* -> park INT     */
```

解码 `0x83820000`：
- `[31:30]=10b` → IT=Transfer Control ✔（手册 :10665）
- `[29:27]=000b` → OPC=Jump ✔（手册 :10670，Table 5.4）
- `[26:24]=011b` → SCSIP=Status ✔（手册 :10772，Table 5.5）
- `[23]=1` → RA=1 相对寻址 ✔（手册 :10800）
- `[19]=0` → JMP=0（条件不成立时跳转）✔（手册 :10861）
- `[17]=1` → CP=1 比较相位 ✔（手册 :10891）

**判定：一致。**

### (e)-3 Table 5.2 SCSI 相位编码

**【结论】** 手册 Table 5.2 给出 SCSIP 三位的相位编码：**Data-Out=000、Data-In=001、Command=010、Status=011、Message-Out=110、Message-In=111**（100/101 保留）。驱动的 `LSI_PHASE_*` 宏取值与该表**逐个吻合**。

**【手册原文】**（`LSI-53C895A.txt:10031-10042`）

```
                Table 5.2    SCSI Information Transfer Phase
                 MSG C_D     I_O    SCSI Phase
                   0     0    0     Data-Out
                   0     0    1     Data-In
                   0     1    0     Command
                   0     1    1     Status
                   1     0    0     Reserved
                   1     0    1     Reserved
                   1     1    0     Message-Out
                   1     1    1     Message-In
```

**【出处】** `LSI-53C895A.txt:10031`（表标题）、`:10032-10040`（8 行数据）；引出该表的正文 `:10022-10029`（`This 3-bit field defines the SCSI information transfer` … `phase.`）；`SCSIP[2:0]` 字段标签行在 `:10021`

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_scsi_lsi.h:99-104`

```c
#define LSI_PHASE_DO    0
#define LSI_PHASE_DI    1
#define LSI_PHASE_CMD   2
#define LSI_PHASE_STAT  3
#define LSI_PHASE_MO    6
#define LSI_PHASE_MI    7
```

逐项对照：Data-Out(000=0)、Data-In(001=1)、Command(010=2)、Status(011=3)、Message-Out(110=6)、Message-In(111=7)。**六个常量与 Table 5.2 六行非保留项逐一对应。**

**判定：一致。**

### (e)-4 Table 5.4 Transfer Control OPC 编码

**【结论】** 手册 Table 5.4 给出 OPC[2:0] 的取值：**Jump=000、Call=001、Return=010、Interrupt=011**（1xx 保留）。驱动的 INTERRUPT 指令编码 `0x98080000` 的 OPC 为 `011`，与"Interrupt"一致。

**【手册原文】**（`LSI-53C895A.txt:10681-10688`）

```
                                                  Table 5.4        Transfer Control Instructions
                                                    OPC2       OPC1           OPC0   Instruction Defined

                                                       0           0            0    Jump
                                                       0           0            1    Call
                                                       0           1            0    Return
                                                       0           1            1    Interrupt
                                                       1           x            x    Reserved
```

**【出处】** `LSI-53C895A.txt:10681`（表标题）、`:10682-10688`（表体）；引出该表的正文 `:10676-10680`

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_scsi_lsi.c:206-207`

```c
        park_int = i;
        s[i++] = 0x98080000u;                    /* INTERRUPT (SIR) */
        s[i++] = 0x00000000u;
```

解码 `0x98080000` = `1001 1000 0000 1000 ...`：
- `[31:30]=10b` → IT=Transfer Control
- `[29:27]=011b` → OPC=**Interrupt** ✔（手册 `:10687`，Table 5.4 第 4 行）
- `[26:24]=000b` → SCSIP=Data-Out（Interrupt 指令的相位域不参与比较，见手册 `:10785-10786` "Clear these bits when the LSI53C895A is operating in Target mode."）
- `[19]=1` → JMP=1

**判定：一致（OPC=011 对应 Interrupt）。**

> 核对方式：
> ```
> grep -n "Instruction Type - Block Move\|IA  *Indirect Addressing\|Table 5.2\|Table 5.4" /root/ocwork/manuals/LSI-53C895A.txt
> grep -n "IT\[1:0\]\|OPC\[2:0\]\|SCSIP\[2:0\]\|TC\[23:0\]" /root/ocwork/manuals/LSI-53C895A.txt
> sed -n '9771,9800p;10021,10050p;10649,10740p' /root/ocwork/manuals/LSI-53C895A.txt
> ```

---

## (f) LSI 53C895A 关键约束：TC=0 的 Block Move 非法、§1-6 无中断复杂总线序列

### (f)-1 Block Move 指令 TC=0x000000 非法，会置 DSTAT.IID

**【结论】** 手册 §4 "Interrupt Status" 的 `IID`（Illegal Instruction Detected）位说明中明确列出：**执行 Block Move 指令且 DMA Byte Counter 载入 `0x000000`（即零字节可搬）时，会置 IID 位**。驱动注释直接引用了这一条，并据此**避免**用 `TC=0` 的 Block Move 作为"等待相位"的手段，改用 Transfer Control JUMP + INTERRUPT 停放。

**【手册原文】**（`LSI-53C895A.txt:6363-6376`）

```
IID              Illegal Instruction Detected                           0
                 This status bit is set any time an illegal or reserved
                 instruction opcode is detected, whether the LSI53C895A
                 is operating in single step mode or automatically
                 executing SCSI SCRIPTS.
                 Any of the following conditions during instruction
                 execution also set this bit:
                 • The LSI53C895A is executing a Wait Disconnect
                    instruction and the SCSI REQ line is asserted without
                    a disconnect occurring.
                 • A Block Move instruction is executed with 0x000000
                    loaded into the DMA Byte Counter (DBC) register,
                    indicating there are zero bytes to move.
```

**【出处】** `LSI-53C895A.txt:6363`（`IID` 字段标签）、`:6364-6376`（说明与条件列表）；**"Block Move with 0x000000" 一条在 `:6373-6375`**
同义重述另见 `:9949-9950`（Block Move 执行流程中：`register contains 0x000000, an illegal instruction` 附近）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_scsi_lsi.c:193-200`

```c
         * A Block Move with TC=0 must NOT be used as the wait: LSI
         * 53C895A manual section 4 "Interrupt Status" states DSTAT.IID
         * is set when a Block Move is executed with 0x000000 loaded
         * into the DMA Byte Counter, i.e. that encoding is illegal.
         *
         * 0x83820000 = Transfer Control / IT=10 / OPC=000 JUMP /
```

另见 DSTAT.IID 的位掩码定义 `ocos/drivers/storage/drv_storage_scsi_lsi.h:77`（`#define LSI_DSTAT_IID 0x01 /* illegal instruction */`）——与手册 `:6363` 给出的 `IID` 位号 **0** 吻合（`1<<0 = 0x01`）。
驱动在错误判定处 `ocos/drivers/storage/drv_storage_scsi_lsi.c:328` 已把 IID 纳入传输错误集合。

**判定：一致。** 驱动的规避手段（改用 Transfer Control 停放）在手册中**没有**被规定为"唯一正确做法"，但手册确实把 TC=0 的 Block Move 定义为非法，因此**驱动避开该编码是符合规范的**。

> **须如实指出的一处引用偏差**：驱动注释写的是 "manual section 4 \"Interrupt Status\""。
> 手册中该内容确在第 4 章（SCSI Registers），**但驱动注释未给出页/行**，且把章节名写作 "Interrupt Status"；
> 该 `IID` 位实际出现在 **DSTAT（DMA Status）寄存器** 的说明中（手册 `:6305` 的位域行含 `IID`）。
> 驱动注释的**语义正确**（TC=0 非法、置 IID），**章节定位略粗**，不影响实现正确性。

### (f)-2 §1-6：无需中断即可执行复杂总线序列（含数据指针恢复）

**【结论】** 手册 §1.5.1 "SCSI Performance" 的特性列表中有原文：芯片"可在**不产生中断**的情况下执行复杂总线序列，**包括恢复数据指针**"。这是驱动把等待/停放逻辑放在 SCRIPTS 内部、而非靠 CPU 中断轮询的设计依据。

**【手册原文】**（`LSI-53C895A.txt:809-810`）

```
             •   Performs complex bus sequences without interrupts, including
                 restoring data pointers.
```

**【出处】** `LSI-53C895A.txt:809-810`；该条所在小节为 **§1.5.1 SCSI Performance**（小节标题 `:782`），小节属 **第 1 章 General Description**（`:805` 为页脚 `1-6           General Description`，说明该条位于手册第 1-6 页）

**【落到哪个驱动实现】** `ocos/drivers/storage/drv_storage_scsi_lsi.c` 的 SCRIPTS 构造（`:150-300` 区间的整段脚本生成，含 JUMP/INTERRUPT 停放逻辑 `:195-233`）

驱动把"等 STATUS 相位"编码为 SCRIPTS 内的条件跳转 + Interrupt，使引擎在**相位未到**时自行循环，无需主机 CPU 介入。这与手册"无中断执行复杂序列、含自动恢复数据指针"的能力描述相符。

**判定：一致（能力依据成立）。** 手册此条是**产品特性陈述**，非 MUST/SHOULD 级规范条文，故本记录只确认"驱动依赖的硬件能力确有官方出处"，不对实现方式做进一步合规判定。

> 核对方式：
> ```
> grep -n "IID\|Illegal Instruction" /root/ocwork/manuals/LSI-53C895A.txt
> grep -n "0x000000" /root/ocwork/manuals/LSI-53C895A.txt
> grep -n "Performs complex bus sequences\|complex bus sequences" /root/ocwork/manuals/LSI-53C895A.txt
> sed -n '6360,6400p;9940,9960p;795,830p' /root/ocwork/manuals/LSI-53C895A.txt
> ```

---

## 未取得的手册

本节如实披露本次**未能取得**的官方规范，以及所用替代品的局限。

### 1. T10 SPC-4（SCSI Primary Commands - 4）：**未取得**

- **官方发布方**：INCITS T10（`t10.org`）
- **尝试获取的文件**：`spc4r36u-temp.zip`（SPC-4 r36 未定稿版）
- **实际结果**：zip **下载成功**（4,989,341 字节，存于 `/root/ocwork/manuals/spc4r36u-temp.zip`），但**解压后不是 PDF**。
  实测 `zipfile` 列出 **34 个条目**，全部为 `.fm`（FrameMaker 源文件）与 1 个 `.book`：

  ```
  all-wlun.fm  ax-codes.fm  ax-info.fm  ax-terms.fm  ax-vnid.fm  bibliography.fm
  cmd-a-h.fm   cmd-inq.fm   cmd-log.fm  cmd-m-o.fm   cmd-p&r.fm   cmd-pres.fm
  cmd-s-z.fm   cmd.fm       concepts.fm covr-t10.fm  covransi.fm  defines.fm
  for-intr.fm  model.fm     par-diag.fm par-log.fm   par-mam.fm   par-mode.fm
  par-ps.fm    par-secu.fm  par-vpd.fm  revhist.fm   scp-nref.fm  secumg.fm
  spc.book     spcLOF.fm    spcLOT.fm   spcTOC.fm
  ```

  `.fm` 是 Adobe FrameMaker 的**二进制/专有源格式**，非纯文本、非 PDF，无法用常规 PDF 工具解析，
  且本机无 FrameMaker。**因此 SPC-4 的正式条文无法被逐字引用。**

- **结论**：**T10 SPC-4 未取得可引用的规范正文。** 未用任何二手转述冒充。

### 2. 所用替代品与其局限

| 替代文件 | 实际身份 | 局限 |
|---|---|---|
| `SPC-3.txt` | INCITS T10 **SPC-3**（SCSI Primary Commands - 3）规范正文，27,350 行提取文本 | 版本**早于 SPC-4**。SPC-4 新增/改写的条文（如部分 VPD 页、持久预留增强、SANITIZE 等）在 SPC-3 中**不存在或语义不同**。凡引用 SPC-3 之处**不能声称等同于 SPC-4**。 |
| `SBC-3.txt` | INCITS T10 **SBC-3**（SCSI Block Commands - 3），14,746 行提取文本 | 同样**早于 SBC-4**。SBC-4 的改动（如部分 ZBC 交互、新命令）不覆盖。 |
| `seagate_scsi_commands_reference.pdf.txt` | **Seagate**《SCSI Commands Reference Manual》，24,690 行提取文本 | **厂商实现参考手册，不是标准本身**。它按 Seagate 产品行为描述命令，可能与 T10 标准在细节（保留位取值、错误码优先级、可选字段）上**存在偏差**。**只能用于"交叉印证"，不得作为标准依据引用。** |

### 3. 对本次查证的影响

- (a)–(f) 六组**全部**引用 `virtio-1.2.txt` 与 `LSI-53C895A.txt`，**不依赖** SPC-4 / SBC-3 / Seagate 任一替代品。
  因此本次六组结论**不受 SPC-4 缺失影响**。
- 若后续审计需要引用 SCSI 命令层（CDB 结构、sense data 格式、模式页、VPD 页）的**标准条文**，
  则须明确标注引用来源为 **SPC-3 / SBC-3**（并注明"非 SPC-4"），或标注为 **Seagate 参考手册（非标准）**。
  **不得**把 SPC-3 的条文写成 "SPC-4 规定"。

### 4. 其他未取得项（与本 WP 六组无关，备查）

- Intel 82540EM 单芯片 Datasheet（文档号 252161）——已在本目录 `MANIFEST.md` 中登记失败路径；
  现有 `8254x_GBe_SDM.pdf`（317453-006，410 页）覆盖其寄存器章节。
- i8042 键盘控制器规范、Intel SDM Vol 3A、IA-PC HPET 1.0a —— 均未取得，详见 `MANIFEST.md` §3。

---

## 附：本次查证的方法与可复现性

1. **手册文本来源**：`/root/ocwork/manuals/` 下的 `.txt` 为对应 PDF 的全文提取文本。行号即该 `.txt` 文件的行号。
2. **行号取得方式**：全部使用 `grep -n <关键字> <手册>.txt` 定位候选行，再用 `sed -n 'A,Bp' <手册>.txt` 逐行核对原文，
   **无一条行号来自记忆或推算**。每节末尾附「核对方式」命令，可原样复跑验证。
3. **原文摘录原则**：一律英文逐字摘录，保留原书换行、跨行断字（如 `ele-` / `ments.`、`re-` / `cover.`）。
   未做任何改写、未做中文意译混入引文。
4. **驱动行号取得方式**：`grep -n` 于 `/root/ocwork/work/ocos/drivers/storage/` 下对应 `.c` / `.h` 文件，再 `sed -n` 复核。
5. **未做任何源码修改**：本次仅新建本文件；未改动 `/root/ocwork/work` 下任何 `.c` / `.h`；
   未执行 `make`、未执行 `qemu`、未执行 `git commit`。

### 本次查证中发现的三处「任务描述与手册原文有出入」，须提请注意

| # | 位置 | 任务描述写法 | 手册实际原文 | 影响 |
|---|---|---|---|---|
| 1 | (d)-4 | `struct virtio_blk_req {le32 type; le32 reserved; le64 sector; u8 status;}` | 多一行 **`u8 data[];`**（`virtio-1.2.txt:5342`） | 驱动对"头部 16 字节"的理解正确；但引用结构体时不应省 `data[]` |
| 2 | (d)-5 | `status OK=0` | 另有 **IOERR=1、UNSUPP=2**（`virtio-1.2.txt:5418-5419`） | 仅判"OK=0 / 非 0 即错"会丢失错误分类 |
| 3 | (c)-3 | `struct virtio_pci_cap 16 字节` | 手册**未直接写 "16 bytes"**，该值由字段累加得出 | 16 是推导值，非逐字原句，引用时应注明 |

另两处「任务描述里的说法需澄清、但驱动实现无误」：

- **(c)-2**：`Revision ID = 0` 是 **transitional 设备必须满足**的条件（device requirement，`:2514`），
  **不是**驱动必须筛选的条件；驱动侧规范要求"接受任意 Revision ID"（`:2519-2520`）。驱动不过滤 Revision **不是缺陷**。
- **(f)-1**：驱动注释写 "manual section 4 Interrupt Status"，语义正确但**未给页/行**，
  且 `IID` 实际在 **DSTAT（DMA Status）** 寄存器说明中（`:6363`）。章节定位略粗，不影响实现。
