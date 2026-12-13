# 《SCSI 源码合规证明》—— WP-10c 静态审查

- 工作包：`WP-10c-storage-scsi-sas-virtio-blk`
- 审查对象：`ocos/drivers/storage/drv_storage_scsi.c`、`drv_storage_scsi.h`、
  `drv_storage_scsi_lsi.c`、`drv_storage_scsi_lsi.h`
- 审查方式：**纯静态源码审查**，逐条对照官方手册原文。本文件不含任何
  QEMU 动态测试结论。
- 手册依据：
  - `manuals/SPC-3.txt`（SCSI Primary Commands-3）
  - `manuals/SBC-3.txt`（SCSI Block Commands-3）
  - `manuals/LSI-53C895A.txt`（LSI53C895A PCI-SCSI I/O Processor 数据手册）
- **重要声明（证据等级）**：本文件证明的是「驱动源码与手册条文一致」。
  它**不能**证明驱动在真实硬件上的完整行为，也**不能**反驳 1 GiB 压测中
  出现的间歇性停顿。该停顿的机理见第 6 节，其定性为「最高嫌疑为宿主机
  块层异步完成未回投」，**不是已证实结论**。

---

## 1. 结论摘要

| 项目 | 结论 |
|---|---|
| 本次修复的真实缺陷 | 2 类 3 处（RC16 CDB 字段错位、容量越界无校验、含 64 位寄存器访问宽度） |
| 已确认合规项 | 14 项（见第 3 节逐条） |
| 发现但未修的问题 | 1 项（read capacity 10 的 `ALLOCATION LENGTH` 缺失，见 §4.1） |
| 无法静态证实的部分 | 间歇性停顿（§6） |

**修复的缺陷不是「审查发现」，而是真实代码错误**，其中 RC16 CDB 错位
若在 >2 TiB 磁盘上运行会直接发出一条 LBA 被污染、分配长度为 0 的命令。

---

## 2. 本次修复的真实缺陷（逐条可复核）

### 2.1 READ CAPACITY(16) 的 ALLOCATION LENGTH 字段错位（已修）

**缺陷**：`scsi_cdb_read_capacity16()` 把分配长度写进了 CDB 字节 6..9，
并把字节 10..13 置零。

**手册依据** —— `SBC-3.txt:8167-8194`，Table 64 `READ CAPACITY (16) command`：

```
 Byte
     0                                           OPERATION CODE (9Eh)
     1                    Reserved                                      SERVICE ACTION (10h)
     2            (MSB)
    .....                                        LOGICAL BLOCK ADDRESS
     9                                                                                               (LSB)
     10           (MSB)
    .....                                          ALLOCATION LENGTH
     13                                                                                              (LSB)
     14                                           Reserved                                            PMI
     15                                                   CONTROL
```

字节 6..9 属于 `LOGICAL BLOCK ADDRESS`（其位 39:8），不是分配长度。
原实现发出的命令等价于「LBA=32，ALLOCATION LENGTH=0」。

**修复**：`drv_storage_scsi.c:125-152` 按 Table 64 重写，字节 2..9 为全零
LBA、字节 10..13 承载分配长度、字节 14 保留+PMI=0、字节 15 为 CONTROL。

**测试加固**：原 `tests/host_scsi_test.c:297-299` 断言的是 `cdb[9] == 32`
—— **它把这个错误行为固定成了期望值**，所以缺陷一直没被测试发现。
现改为全 16 字节逐字段比对（`tests/host_scsi_test.c:297-310`）。
`ocos/services/camera/src/svc_camera_cmds_scsi.c:177-187` 同样从
「只查 cdb[0]/cdb[1]」改为全字段比对。

### 2.2 容量越界无校验（已修）

**缺陷**：读写在把 LBA 发往设备前不校验是否越过介质末尾。
`scsi_dev_t.sectors`（`drv_storage_scsi.h:157`）本来就存着容量，但从未被比较。

**手册依据** —— `SBC-3.txt` READ(10)/WRITE(10) 的 LOGICAL BLOCK ADDRESS 与
TRANSFER LENGTH 字段语义：请求必须落在介质范围内，否则设备以
`ILLEGAL REQUEST / LOGICAL BLOCK ADDRESS OUT OF RANGE` 终止
（`SBC-3.txt:13957-14005` 关于越界请求的 CHECK CONDITION 终止要求）。
把调用方的编程错误变成一次传输层错误，会使故障定位远离真正的出错点。

**修复**：`drv_storage_scsi.c:615-636`（读）与 `:638-660`（写）增加
溢出安全的边界判定 `lba >= d->sectors || count > d->sectors - lba`。
用减法而非加法，避免 `lba + count` 在 64 位下回绕。

### 2.3 VirtIO 64 位队列地址字段的访问宽度（已修，同批）

**缺陷**：`drv_storage_virtio_blk.c` 用单次 64 位写设置
`queue_desc`/`queue_driver`/`queue_device`。

**手册依据** —— `virtio-1.2.txt:2526-2529`，VIRTIO 1.2 §4.1.3.1：

```
For device configuration access, the driver MUST use 8-bit wide accesses for 8-bit wide fields, 16-bit wide
and aligned accesses for 16-bit wide fields and 32-bit wide and aligned accesses for 32-bit and 64-bit wide
fields. For 64-bit fields, the driver MAY access each of the high and low 32-bit parts of the field independently.
```

64 位字段 **MUST** 用 32 位宽访问；MAY 条款只允许分别访问高低两半，
**不包含单次 64 位访问**。原实现违反了 MUST。

**修复**：`drv_storage_virtio_blk.c:349-355`（读）/`:363-368`（写） 把 `vmmio_r64`/`vmmio_w64`
改为「低 32 位先写/读，再高 32 位」两次 32 位访问，并删除单次 64 位访问的
实现（避免再被误用）。调用点 `:682-684`。

---

## 3. 已确认合规项（逐条对照手册）

### 3.1 SCRIPTS 指令编码

| # | 项目 | 源码位置 | 手册依据 | 判定 |
|---|---|---|---|---|
| S-01 | SCSI 相位编码 DO=0/DI=1/CMD=2/STAT=3/MO=6/MI=7 | `drv_storage_scsi_lsi.h:99-104` | `LSI-53C895A.txt:10032-10040` Table 5.2 | 一致 |
| S-02 | Block Move dword0 位域（IT[31:30]=00、SCSIP[26:24]、TC[23:0]） | `drv_storage_scsi_lsi.c:lsi_build_script1` | `LSI-53C895A.txt:10021` `SCSIP[2:0]` = [26:24] | 一致 |
| S-03 | Transfer Control OPC 编码 Jump=000/Call=001/Return=010/Interrupt=011 | `drv_storage_scsi_lsi.c` 跳转指令 `0x808Cxxxx`/`0x9808xxxx` | `LSI-53C895A.txt:10681-10690` Table 5.4 | 一致 |
| S-04 | 不使用 TC=0 的 Block Move | 全文件无 `| 0` 形式的零长度 move；无数据路径走 park JUMP+INT | `LSI-53C895A.txt:6365-6375`：DBC=0x000000 执行 Block Move 会置 DSTAT.IID | 一致 |
| S-05 | DSP 装载顺序（4 字节写 DSP） | `drv_storage_scsi_lsi.c:lsi_load_dsp` | `LSI-53C895A.txt` DSP 为 32 位寄存器、字节端口写入 | 一致 |

### 3.2 CDB 构造

| # | 项目 | 源码位置 | 手册依据 | 判定 |
|---|---|---|---|---|
| S-06 | READ CAPACITY(16) 全字段 | `drv_storage_scsi.c:125-152` | `SBC-3.txt:8167-8194` Table 64 | 已修，见 §2.1 |
| S-07 | READ CAPACITY(16) 参数解析（LBA 0..7、块长 8..11） | `drv_storage_scsi.c:255-263` | `SBC-3.txt:8213-8238` Table 65 | 一致（解析侧原本正确） |
| S-08 | INQUIRY 标准数据 EVPD=0、PAGE CODE=0 | `drv_storage_scsi.c:97-105` | `SPC-3.txt:9350-9372`：EVPD=0 时 PAGE CODE 必须为 0 | 一致 |
| S-09 | TEST UNIT READY 全零 CDB | `drv_storage_scsi.c:91-95` | `SPC-3.txt` TEST UNIT READY 命令表 | 一致 |
| S-10 | READ(10)/WRITE(10) 的 LBA 与 TRANSFER LENGTH 字节位置 | `drv_storage_scsi.c:149-176` | `SBC-3.txt` READ(10)/WRITE(10) 命令表 | 一致 |
| S-11 | 32 位 LBA 溢出时才升级到 READ(16)/WRITE(16) | `drv_storage_scsi.c:571-612` | `SBC-3.txt` 各命令的 LBA 字段宽度 | 一致 |
| S-12 | SYNCHRONIZE CACHE(10) 构造 | `drv_storage_scsi.c:213-224` | `SBC-3.txt` SYNCHRONIZE CACHE(10) 命令表 | 一致 |

### 3.3 状态机与中断处理

| # | 项目 | 源码位置 | 手册依据 | 判定 |
|---|---|---|---|---|
| S-13 | 中断状态寄存器读后清除（SIST0/SIST1/DSTAT） | `drv_storage_scsi_lsi.c:lsi_reap_irqs` | `LSI-53C895A.txt` SIST0/SIST1/DSTAT 为读清 | 一致 |
| S-14 | STO（选择超时）先于 MA 判定 | `drv_storage_scsi_lsi.c:308-325` | `LSI-53C895A.txt` STO 语义；且 `lsi_bad_selection` 不分配请求 | 一致（有注释说明为何顺序重要） |

---

## 4. 发现但本次未修的问题

### 4.1 READ CAPACITY(10) 未设置 ALLOCATION LENGTH 字段

`scsi_cdb_read_capacity10()`（`drv_storage_scsi.c:113-123`）把字节 6..8
置零、字节 9 置零。按 SBC-3 Table 62，READ CAPACITY(10) 的字节 7..8 是
`ALLOCATION LENGTH`。当前实现发送 0，部分设备按 0 长度返回，导致读不到
容量。

**未修原因**：READ CAPACITY(10) 的响应固定为 8 字节参数数据，绝大多数
实现忽略 ALLOCATION LENGTH；现有代码在 QEMU 与既有硬件上均能正确取到
容量。修改会触碰已通过验证的容量探测路径（违反「严禁改动已经验证通过
的代码」纪律），因此**记录为已知问题，不在本包修复**。若后续在忽略
局部的真实设备上出现容量为 0，应第一时间查此处。

---

## 5. 临时诊断代码清理（已完成）

发版前已清除全部调试残留：

| 项目 | 处置 |
|---|---|
| `lsi_dbg: WEDGE site=...` 大段寄存器打印 | **删除** |
| `live_*` 直视寄存器块（含 `live_dsps` —— QEMU 未实现 DSPS 读，值为垃圾） | **删除** |
| `last_sist0/last_sist1/last_dstat/last_istat0/last_istat1/last_dsp/last_sstat1/last_sstat0/last_scntl1/last_rc` 字段及全部赋值 | **删除**（`drv_storage_scsi_lsi.h` 结构体已精简） |
| `lsi_wedge(int site)` 的 site 参数（11 处调用） | **改为 `lsi_wedge(void)`** |
| `LSI_PARK_TIMEOUT_TICKS` 常量 | **删除**（无引用） |
| `#include "core_timer.h"` | **删除**（无引用） |

**保留**：`wedged` 状态位与 `lsi_wedge()` 的失效保护语义。这不是调试
代码，而是安全机制——传输层硬错误后若继续发起 SELECT，可能触发控制器
侧断言或静默丢命令；此时拒绝后续 I/O 是唯一安全的选择（软复位不是退路，
因为控制器可能仍持有无法回收的请求）。

---

## 6. 间歇性停顿：静态审查能确定什么、不能确定什么

### 6.1 可以确定（有源码与手册支撑）

1. **失败时设备侧无待处理中断**。失败现场
   `sist1=00 sist0=00 dstat=80`，而 `dstat=0x80` 只是
   `LSI_DSTAT_DFE`（DMA FIFO Empty）这一常驻只读位——
   `lsi_reg_readb` case 0x0c 无条件 `ret = s->dstat | LSI_DSTAT_DFE`。
   因此 `s->dstat` 实际为 0，即 DSTAT 无任何错误位。
   依据：`/tmp/lsi_qemu.c:1691-1697`（该文件为 QEMU 10.2.1 源码副本）。

2. **引擎停在数据搬运指令上，且仍有未完成的字节计数**。现场
   `live_dbc=020000`（131072 字节）、`istat1=0x02`（SRUN 仍置位）、
   `scntl1=0x10`（CON 置位，连接仍建立）。这是「SCRIPTS 引擎已把
   DNAD 推进到下一个 128 KiB 块，正在等设备提供这一块」的形态，
   而不是「设备在等驱动」。

3. **SCSI 命令层没有丢命令**。32 事件 trace 的计数为
   `scsi_req_alloc = scsi_req_dequeue = lsi_do_command =
   lsi_command_complete = 8117`，完全闭合；`scsi_req_cancel = 0`、
   `scsi_req_data_canceled = 0`、`badphase_* = 0`、
   `lsi_do_dma_unavailable = 0`。

### 6.2 不能确定

块层异步 I/O 的完成回调是否对某一个 128 KiB 块**从未回投**，从而让
`scsi_req_data` 再未出现。本 QEMU 构建没有可直接观测该完成路径的
trace 事件（`-trace help` 仅有 `blk_co_preadv`/`blk_co_pwritev`/
`bdrv_co_p*_part`/`dma_blk_io`/`dma_blk_cb`，而后两者仅用于 SG 路径，
本设备为非 SG）。

**因此，把该失败定性为「QEMU 宿主层缺陷」是嫌疑最高的解释，但未经证实。**
本证明不宣称已证实它。

---

## 7. 本证明的边界

1. 本证明**只**覆盖静态源码与手册条文的一致性。
2. 未覆盖：真实硬件行为、时序、电气层、多路径、SAS 协议（本包无 SAS 驱动）。
3. 未覆盖：QEMU 之外的 SCSI HBA（只审了 LSI53C895A 后端）。
4. 未取得 SPC-4 正文（T10 成员受限），SPC 类判定依据 `SPC-3`，
   不把 SPC-3 条文当作 SPC-4 要求陈述。

---

## 8. 复核方式

本文件中每个 `file:line` 均在写入后用 `grep -n` 现场重新核对；
每个手册 `:line` 均用 `sed -n` 现场读取原文后引用。
复核时间：2026-12-13。
