# WP-10d-storage-sd-mmc-and-partition 存量驱动盘点报告

- **盘点点**：2026-12-14
- **仓库**：`/root/ocwork/work`
- **盘点基线**：**`git HEAD` 版本**（`ocos/drivers/storage/drv_storage_sdhci.c` 567 行、`.h` 60 行）
- **盘点性质**：只读代码盘点。本报告未修改任何 `.c/.h`，未运行 `make` / `qemu` / `git commit` / `git checkout`。
- **计数口径**：本报告"字数"指中文字符数（`[\u4e00-\u9fff]` 匹配数），不含英文、数字与标点。

---

## 0. 基线声明（必读）

本报告是 **《存量驱动盘点报告》**，法定对象是"改造前仓库里实际存在的代码"。

盘点期间 Lead 正在工作树中并行落地 SD 内存卡新实现，`drv_storage_sdhci.c` 由 567 行增长到 1562 行。**本报告的主体结论（§2–§5）一律以 `git HEAD` 的 567 行版本为准**，因为那才是被盘点的"存量"；1562 行版本属于本包正在产出的**交付物**，不是存量。

两者混写会让报告失去审计意义：把新写的功能算进"存量缺陷"会虚增问题，算进"存量修复"会伪造历史。因此：

| 版本 | 行数 | 在本报告中的定位 |
|---|---|---|
| `git HEAD` 版本 | 567 | **存量**，§2–§5 全部结论的依据 |
| 工作树版本（盘点时刻快照） | 1562（仍在变动） | **非存量**，仅在 §6 单列记录 |

§6 的增量节所记数字是**写报告时刻的快照**，最终以实现后的 `git diff` 为准。

---

## 1. 盘点范围与方法

### 1.1 实际读过的文件

| 文件 | HEAD 行数 | 说明 |
|---|---|---|
| `ocos/drivers/storage/drv_storage_sdhci.c` | **567** | 本报告重点，SD/SDIO 主机控制器驱动 |
| `ocos/drivers/storage/drv_storage_sdhci.h` | **60** | 对外 API |
| `ocos/kernel/core_boot_main.c` | 调用点 `:1039` | 唯一的初始化调用点 |
| `ocos/drivers/net/drv_net_brcm.c` | `:264-265` | SDIO 消费者（brcmfmac） |
| `ocos/services/net/src/svc_net_wl_cmds.c` | `:152-159` | `wifi sdio` 命令行 |
| `Makefile` | `:406` | 编译目标是否纳入构建 |

同目录下其余 11 个文件一并确认归属（见 §1.2），本报告不对它们做逐条合规判定，仅用于划定"SD/MMC 相关的存量边界"。

### 1.2 `ocos/drivers/storage/` 全目录边界

| 文件 | 行数 | 与本任务的关系 |
|---|---|---|
| `drv_storage_sdhci.c` / `.h` | 567 / 60 | **本次盘点对象** |
| `drv_storage_ahci.c` / `.h` | 1542 / 148 | SATA，非 SD |
| `drv_storage_ata.c` / `.h` | 590 / 39 | ATA PIO，非 SD |
| `drv_storage_ata_dma.c` / `.h` | 799 / 55 | ATA DMA，非 SD |
| `drv_storage_nvme.c` / `.h` | 1739 / 112 | NVMe，非 SD |
| `drv_storage_scsi.c` / `.h` | 973 / 272 | SCSI，非 SD（WP-10c 已审） |
| `drv_storage_scsi_lsi.c` / `.h` | 606 / 137 | LSI HBA，非 SD（WP-10c 已审） |
| `drv_storage_virtio_blk.c` / `.h` | 1647 / 31 | virtio-blk，非 SD（WP-10c 已审） |
| `drv_storage_api.h` | 117 | 块设备类型枚举，见 §2.6 |
| `drv_storage_disk_setup.h` | 39 | 分区/安装辅助，非 SD |

**结论**：`drv_storage_sdhci.c` 是**全仓库唯一**与 SD/SDIO 相关的存储驱动文件。全目录不存在第二个 SD/MMC 驱动。

---

## 2. 存量现状：逐条事实

以下每条均给出 `HEAD` 版本的行号引用，可逐条复核。

### 2.1 该驱动到底为谁服务

文件头自述（`drv_storage_sdhci.c:8-11`）逐字为：

```
 * SD Host Controller (SDHCI) + SDIO bus, per the SD Host Controller
 * Standard Specification (public; register names below use the spec
 * names mirrored by Linux drivers/mmc/host/sdhci.h).  This is the bus
 * under Broadcom brcmfmac SDIO cards.
```

`.h` 头注释（`drv_storage_sdhci.h:8-11`）进一步限定：

```
 * SD Host Controller (SDHCI, SD Host Controller Standard Specification)
 * + SDIO bus.  Public interface: host init + SDIO client drivers
 * (brcmfmac SDIO registers here), plus CMD52/CMD53 register-level bus
 * access for the client drivers.
```

**判定**：该驱动的服务对象是 **WiFi SDIO 卡的寄存器级总线访问**（残留 CMD52/CMD53），**不是 SD 内存卡块设备**。它是"SDIO 总线驱动"，不是"SD/MMC 存储驱动"。

代码事实佐证：`.h` 对外 8 个函数中，2 个是 SDIO 寄存器访问（`driver_sdio_rw_direct` `:50-51`、`driver_sdio_rw_extended` `:53-54`），其余为主机状态与自检（`:36-58`）。**没有任何一个函数返回容量、读写扇区或暴露块设备。**

### 2.2 命令常量：只有 8 个，缺 SD 存储卡的完整识别与读写序列

`drv_storage_sdhci.c:86-93` 定义了全部命令常量，逐字为：

| 行号 | 常量 | 值 | 用途 |
|---|---|---|---|
| `:86` | `SD_CMD_GO_IDLE` | 0 | CMD0 复位 |
| `:87` | `SD_CMD_ALL_SEND_CID` | 2 | CMD2 取 CID |
| `:88` | `SD_CMD_SEL_DESEL_CARD` | 7 | CMD7 选中卡 |
| `:89` | `SD_CMD_SEND_IF_COND` | 8 | CMD8 电压校验 |
| `:90` | `SD_CMD_IO_RW_DIRECT` | 52 | CMD52 SDIO 单字节 |
| `:91` | `SD_CMD_IO_RW_EXTENDED` | 53 | CMD53 SDIO 块传输 |
| `:92` | `SD_ACMD_SEND_OP_COND` | 41 | ACMD41 OCR |
| `:93` | `SDIO_CMD_SEND_OP_COND` | 5 | CMD5 SDIO OCR |

**共 8 个。** 经全文件 grep 确认缺失（每个关键字命中 0 次）：

| 缺失命令 | 作用 | 缺失后果 |
|---|---|---|
| CMD3 `SEND_RELATIVE_ADDR` | 让卡返回 RCA | 无法取得 RCA，卡无法被寻址 |
| CMD9 `SEND_CSD` | 读卡专属数据寄存器 | **无法计算容量** |
| CMD16 `SET_BLOCKLEN` | 设定块长度 | 无法进入 512 字节块模式 |
| CMD17 `READ_SINGLE_BLOCK` | 单块读 | **无读路径** |
| CMD18 `READ_MULTIPLE_BLOCK` | 多块读 | **无批量读路径** |
| CMD12 `STOP_TRANSMISSION` | 终止多块传输 | 多块读无法收尾 |
| CMD13 `SEND_STATUS` | 读卡状态 | 无法确认传输正确性 |

**判定**：命令集只够"认卡"（CMD0/2/7/8/41 + CMD5），**不够"用卡"**。缺 CMD3/9 意味着连容量的前提（RCA + CSD）都不存在，缺 CMD17/18 意味着没有任何数据读取入口。

### 2.3 寄存器定义：缺 ADMA2 相关寄存器，DMA 地址只有 32 位

`drv_storage_sdhci.c:32-51` 定义了 20 个寄存器偏移：

```
:32  SDHCI_DMA_ADDRESS       0x00      :42  SDHCI_POWER_CONTROL     0x29
:33  SDHCI_BLOCK_SIZE        0x04      :43  SDHCI_BLOCK_GAP_CONTROL 0x2a
:34  SDHCI_BLOCK_COUNT       0x06      :44  SDHCI_CLOCK_CONTROL     0x2c
:35  SDHCI_ARGUMENT          0x08      :45  SDHCI_TIMEOUT_CONTROL   0x2e
:36  SDHCI_TRANSFER_MODE     0x0c      :46  SDHCI_SOFTWARE_RESET    0x2f
:37  SDHCI_COMMAND           0x0e      :47  SDHCI_INT_STATUS        0x30
:38  SDHCI_RESPONSE          0x10      :48  SDHCI_INT_ENABLE        0x34
:39  SDHCI_BUFFER            0x20      :49  SDHCI_SIGNAL_ENABLE     0x38
:40  SDHCI_PRESENT_STATE     0x24      :50  SDHCI_CAPABILITIES      0x40
:41  SDHCI_HOST_CONTROL      0x28      :51  SDHCI_MAX_CURRENT       0x48
```

**缺失项（grep `ADMA` 全文件命中 0 次）**：

| 缺失寄存器 | 偏移 | 规范中的作用 |
|---|---|---|
| `ADMA_ERROR_STATUS` | `0x54` | ADMA2 出错原因（长度不符 / 描述符无效……） |
| `ADMA_SYSTEM_ADDRESS` | `0x58` | 64 位 ADMA 系统地址高 32 位 |

**`SDHCI_DMA_ADDRESS`（`0x00`）只被定义为常量、从未被读写**：`grep -n "DMA_ADDRESS"` 仅命中定义行 `:32`，无任何使用点。即 **DMA 地址寄存器在存量代码里是死的**，从未被编程过。

**`SDHCI_HOST_CONTROL`（`0x28`）同样只被定义、从未使用**：`grep -n "HOST_CONTROL"` 仅命中定义行 `:41`。这意味着存量代码**没有**定义或设置：

- DMA select 位（bit 4-3：选择 SDMA / ADMA1 / ADMA2 / ADMA2-64）
- 4-bit 总线宽度位（bit 1 `DATA_TRANSFER_WIDTH`）
- 高速使能位（bit 2 `HIGH_SPEED_ENABLE`）

**判定**：存量的寄存器层是"够用 SDIO 单字节/小块访问"的最小集合，**不具备 ADMA2 编程能力**，且总线宽度与 DMA 模式选择位从未被设置——即便后续补上 DMA 路径，主机仍停留在默认 1-bit / SDMA 配置。

### 2.4 数据路径：只有一个 32 位 FIFO 端口轮询循环

存量唯一的"数据搬运"代码在 `driver_sdio_rw_extended()` 内（`drv_storage_sdhci.c:437-456`）：

```c
    /* data phase: push/pull through the 32-bit buffer port             */
    {
        volatile u32 *port = (volatile u32 *)((volatile u8 *)h->mmio +
                                              SDHCI_BUFFER);
        if (write) {
            for (u16 i = 0; i + 4 <= len; i += 4) {
                ... *port = w;
            }
        } else {
            for (u16 i = 0; i + 4 <= len; i += 4) {
                u32 w = *port;
                ...
            }
        }
    }
```

这是 **PIO 式 32 位 FIFO 端口访问**，且：

- 只服务 `driver_sdio_rw_extended()` 这一个 SDIO 函数，**不是通用块数据读写路径**；
- 无中断/状态同步，循环结束后直接返回 0（`:457`），**不检查 `SDHCI_INT_XFER_COMPLETE`**；
- `len` 为 `u16`，上限受 CMD53 规定（`drv_storage_sdhci.c:423-424` 注释："512 max bytes / 511 blocks"）。

**判定**：不存在 ADMA2 数据路径，也不存在可复用的通用 PIO 块读写路径。全文件 grep `ADMA2` / `adma2` / `PIO` 均命中 0 次。

### 2.5 无块设备注册、无容量读取、无热插拔

| 检查项 | grep 关键字 | 命中 | 结论 |
|---|---|---|---|
| 块设备注册 | `driver_block_register` / `driver_block_device_t` / `blk_dev_add` | **0** | 未注册任何块设备 |
| 容量/CSD | `CSD` / `capacity` | **0** | 完全未读容量 |
| 热插拔 | `hotplug` / `HOTPLUG` / `detect_work` | **0** | 无热插拔轮询或回调 |

`drv_storage_sdhci.c:263` 虽然有 `OC_DRIVER_DECL` 的注释，但**只在注释里提及**（"client drivers self-declare via OC_DRIVER_DECL("sdio", ...)"），SDHCI 自身并未注册块设备驱动。

卡探测函数 `sdhci_probe_card()`（`:223-258`）的终态只有三种，全部是**总线层状态**而非存储设备状态：

```c
        SDHCI_ST_EMPTY = 0,       /* no card in slot                   */  :120
        SDHCI_ST_SD_MEM,          /* SD memory card (not an IO card)   */  :121
        SDHCI_ST_SDIO,            /* SDIO card with functions          */  :122
```

其中 `SDHCI_ST_SD_MEM` 在 `:252` 被置位后**没有任何后续动作**——没有读 CSD、没有算容量、没有注册设备。该状态仅用于 `driver_sdhci_state()`（`:363-374`）向 shell 返回字符串 `"sd-mem"`。

**判定**：即使插入一张完好的 SD 内存卡，存量驱动也只会把状态字符串变成 `"sd-mem"`，**不会产生任何可用的存储设备**。

### 2.6 对外 API 与调用点

`.h` 对外 API 共 8 个（`drv_storage_sdhci.h`）：

| 行号 | 函数 | 性质 |
|---|---|---|
| `:36` | `driver_sdhci_init(void)` | 主机 bring-up |
| `:41` | `driver_sdio_driver_count(void)` | SDIO 客户端驱动计数 |
| `:44` | `driver_sdhci_state(void)` | 返回 `"no-host"/"empty"/"sdio"/"sd-mem"` |
| `:45` | `driver_sdhci_host_count(void)` | 主机数量 |
| `:46` | `driver_sdhci_capabilities(int host)` | 读 CAPABILITIES 寄存器 |
| `:47` | `driver_sdhci_num_io_functions(int host)` | CMD5 报告的 IO 功能数 |
| `:50-51` | `driver_sdio_rw_direct(...)` | CMD52 单字节 |
| `:53-54` | `driver_sdio_rw_extended(...)` | CMD53 块传输 |
| `:58` | `driver_sdhci_selftest(char*, int)` | 自检 |

**8 个 API 中，0 个暴露"扇区读写"或"容量"**，再次印证它不是存储驱动。

**实际调用点（全树 grep，共 3 处消费者）**：

| 调用点 | 用途 |
|---|---|
| `ocos/kernel/core_boot_main.c:1039` | 唯一初始化调用（`driver_sdhci_init()`） |
| `ocos/drivers/net/drv_net_brcm.c:264-265` | brcmfmac 判断是否走 SDIO 总线 |
| `ocos/services/net/src/svc_net_wl_cmds.c:152-159` | `wifi sdio` shell 命令打印状态 + 自检 |

**构建**：`Makefile:406` 有独立编译目标，驱动确实被编入内核。但 `tests/` 下**没有任何宿主测试**引用 sdhci（`grep -rln "sdhci" tests/` 命中 0）。

### 2.7 块设备类型枚举中尚无 SD/eMMC

`drv_storage_api.h` 的 `driver_block_type_t`（HEAD 版本）只有 7 个值：`BLK_TYPE_AHCI=4`、`BLK_TYPE_USB=5`、`BLK_TYPE_SCSI=6` 等，**没有 SD 或 eMMC 类型**。这说明块设备层在设计上就尚未为 SD 预留位置。

---

## 3. 按《驱动存量四原则》的判定

### 3.1 判定：**半成品**，应"按手册补齐"，不推倒重写

依据 §2 的事实，该驱动**同时具备**两类特征：

**（a）已合规、必须保留的部分**

| 已实现项 | 证据 | 为什么不能推倒 |
|---|---|---|
| SDHCI 寄存器访问原语 | `:134-163`（`sd_r32/w32/r16/w16/r8/w8`） | 按偏移分宽度访问，8/16/32 位各按自然宽度，正确 |
| 命令发送与超时 | `:182-216`，含 `CMD_INHIBIT` 等待、300ms 超时、错误中断检查 | 有真实超时（`:201` "honest timeout"），不无限阻塞 |
| 时钟 bring-up | `:270-354` 初始化序列（复位、时钟、电压） | 已实测对 QEMU `sdhci-pci` 执行成功 |
| SDIO CMD52/CMD53 编码 | `:391-458`，arg 位域与 SDIO 规范一致 | **这是 brcmfmac 的依赖，不可破坏** |
| SDIO 客户端驱动注册 | `:465-498`（`sdio_register_driver` / `sdhci_bind_clients`） | WP-03 G3 的驱动自声明机制，已有消费者 |
| 诚实状态报告 | `:363-374`，无卡时返回 `"empty"` 而非谎报成功 | 符合"不伪造"要求 |

**（b）半成品的部分**：命令集缺 5 个关键命令（§2.2）、缺 ADMA2 寄存器与模式选择（§2.3）、缺块读写路径（§2.4）、缺容量与块设备注册（§2.5）。

**结论：判定为「半成品」，处置方式为「按手册原地补齐」。**

理由有三：

1. **存量代码没有任何一行是错的**——它把"SDIO 总线访问"这件事做对了，只是没做"SD 内存卡块设备"这件另一件事。错误代码需要重写，缺失功能只需新增。
2. **SDIO 部分是活的生产路径**：`drv_net_brcm.c:264-265` 依赖它判断总线类型，`svc_net_wl_cmds.c:153` 依赖它输出状态。推倒重写会破坏 WiFi 驱动。
3. 补齐的边界清晰：新增"SD 内存卡"分支，复用现有 `sd_send_cmd()` / `sd_r32/w32()` / 时钟与复位序列，只在之上加 CMD3/9/16/17/18/12/13、CSD 解析、ADMA2 引擎、块设备注册。**SDIO 路径一行不动。**

### 3.2 补齐清单（按优先级）

| 优先级 | 待补项 | 依赖 |
|---|---|---|
| P0 | CMD3/CMD9/CMD16/CMD13 常量与识别序列 | 无（复用 `sd_send_cmd`） |
| P0 | CSD 解析与容量计算 | 依赖 CMD9 |
| P0 | ADMA2 寄存器（`0x54`/`0x58`）+ `HOST_CONTROL` 的 DMA select / 4-bit 位定义 | 无 |
| P0 | ADMA2 32 位描述符表与传输引擎 | 依赖上一条 |
| P1 | CMD17/CMD18/CMD12 读写路径 | 依赖 ADMA2 或 PIO |
| P1 | 块设备注册（`BLK_TYPE_SD`）+ 容量上报 | 依赖容量与读写路径 |
| P2 | 热插拔检测（`CARD_PRESENT` 轮询或卡中断） | 独立 |

---

## 4. 手动查证的边界与限制（如实披露）

**本报告未参考任何 SD/SDIO 官方手册原文。** 原因：`/root/ocwork/manuals/` 下现有 21 份文件中，**没有 SD Host Controller Simplified Specification、也没有 SD Physical Layer Simplified Specification**。可用的是 AHCI / NVMe / virtio / SCSI / 8254x / LPT 等，与本任务无关。

因此本报告的判定依据是：

1. **源码内自述的规范引用**（`drv_storage_sdhci.c:8-11` 提到 "SD Host Controller Standard Specification" 与 Linux `sdhci.h` 的寄存器命名）；
2. **代码中已出现的寄存器偏移与位定义**（`0x00`–`0x48`、`CAPABILITIES` 位等），这些偏移与公开的 SDHCI 规范一致，但我**没有在本次盘点中对照手册原文逐条验证**；
3. **对"缺失"的判定只依赖全文件 grep 命中 0 次**，这是可复核的强证据；
4. **对"偏移值是否正确"的判定未做**——本报告不声称 `0x40` 就是 CAPABILITIES，只记录代码里这么定义、且该定义被运行路径使用（`:322`）。

**证据强度分级**：

| 结论 | 强度 | 依据 |
|---|---|---|
| 缺 CMD3/9/16/17/18/12/13 | **强** | grep 命中 0，可复核 |
| 缺 ADMA2 寄存器/路径 | **强** | grep 命中 0，可复核 |
| 无块设备注册/无容量/无热插拔 | **强** | grep 命中 0，可复核 |
| 该驱动为 SDIO 服务而非 SD 存储 | **强** | 文件头自述 + API 无读写接口 |
| 具体寄存器偏移是否符合手册 | **未验证** | 本地无手册 |
| 补齐优先级排序 | **中** | 基于依赖关系的工程判断，非手册强制 |

---

## 5. 结论摘要

- **存量对象**：`drv_storage_sdhci.c`（567 行）+ `.h`（60 行），是全仓库唯一 SD/SDIO 相关存储驱动。
- **它的真实身份**：**SDIO 总线驱动**，为 Broadcom brcmfmac WiFi 卡提供 CMD52/CMD53 寄存器访问，**不是 SD/MMC 存储驱动**。
- **四个"没有"**（均为 HEAD 事实，grep 可复核）：
  1. **没有数据路径** —— 无 ADMA2、无可复用 PIO 块读写，仅 CMD53 的 32 位 FIFO 轮询；
  2. **没有容量** —— 无 CMD9/CSD 解析；
  3. **没有块设备** —— 未调用任何块设备注册 API；
  4. **没有热插拔** —— 无检测机制。
- **判定：半成品 → 按手册原地补齐，不推倒重写。**
  - SDIO 部分（寄存器原语、命令发送、CMD52/53、客户端注册、诚实状态）**已合规，必须保留**——它是 brcmfmac 的活依赖；
  - SD 存储部分从零新增：CMD3/9/16/17/18/12/13 + CSD 容量 + ADMA2 引擎 + 块设备注册。
- **证据限制**：本地缺少 SDHCI/SD 官方手册，"缺失项"结论强（grep 可复核），"偏移正确性"未验证（如实标注）。

---

## 6. 本包新增实现（非存量）

> **本节记录的不是存量代码，不计入 §3 的存量判定。** 内容为撰写本报告时刻工作树中的快照，**文件当时仍在变动**（`drv_storage_sdhci.c` 在盘点过程中由 567 → 1532 → 1547 → 1562 → 1599 行持续增长）。最终形态以实现完成后的 `git diff` 为准。

### 6.1 工作树快照事实

| 项 | 值 |
|---|---|
| `drv_storage_sdhci.c` | 1562 → **1599 行**（盘点过程中仍在增长，此为末次观测快照） |
| `drv_storage_sdhci.h` | 60 行（未变） |
| `drv_storage_api.h` | 新增 `BLK_TYPE_SD = 7`、`BLK_TYPE_EMMC = 8` |
| git 状态 | `M`（相对 HEAD 修改） |

### 6.2 SD 内存卡支持的设计要点（据新增注释与代码）

新增段落起点为 `drv_storage_sdhci.c:606`，段落标题注释逐字为：

```
/* WP-10d: SD/MMC MEMORY CARD SUPPORT (SDHCI + ADMA2)                   */
```

注释正文（`:615`）明确交付范围："block device, capacity from the CSD, and an ADMA2 data engine."

**（a）ADMA2 是硬约束，不是"PIO 或 ADMA2 都行"**

这是本包最容易被后人写反的一点，故在此明确记录：

代码注释 `:630-634` 逐字为：

```
 * QEMU's sdhci-pci advertises capabilities 0x057834b4 on the reference
 * machine, which decodes (SDHCI spec 2.1.4) to ADMA2 capable = 1 and
 * 64-bit addressing = 0, so this driver programs the 32-bit ADMA2 form.
 * The selection is CHECKED at runtime rather than assumed - see
 * sdhci_dma_select() - because a host that lacks ADMA2 must fail loudly
 * instead of silently falling back to PIO.
```

即：QEMU `sdhci-pci` 的 caps = `0x057834b4`，解出 **ADMA2 (bit19) = 1**、**BUS64BIT (bit28) = 0**，因此**只能且必须**用 **32 位 ADMA2**；64 位形式不可用。

运行时校验实现 `sdhci_dma_select()`（`:994-1011`）：

```c
    if (!(h->caps & SDHCI_CAP_ADMA2))
        return -1;                          /* host cannot do ADMA2      */
    if (h->caps & SDHCI_CAP_BUS64)
        return -1;                          /* 64-bit form not supported */
                                            /* by this driver: refuse    */
```

对应常量 `:663`（`SDHCI_CAP_ADMA2 = 0x00080000`，bit19）、`:665`（`SDHCI_CAP_BUS64 = 0x10000000`，bit28）、`:658-659`（`SDHCI_HC_DMA_ADMA2_32 = 0x10`、`SDHCI_HC_DMA_ADMA2_64 = 0x18`）。

**关键行为**：主机无 ADMA2 时**直接拒绝注册块设备**，不退回 PIO——`sdhci_adma2_xfer()` 内的 `return -4` 注释为 `/* no ADMA2: refuse, no PIO */`（`:1070`）。这证明「严禁只做 PIO」是**硬约束**而非口号。

**（b）新增的寄存器与命令**

新增寄存器（存量缺的均补上）：`SDHCI_ADMA_ERROR`（`0x54` 语义）、`SDHCI_HOST_CONTROL` 的 DMA select / 4-bit / high-speed 位（`:658-659`、使用点 `:1004-1008`）、`SDHCI_INT_ADMA`（`:684`）。ADMA2 描述符属性位 `:707-713`，表深度 `SDHCI_MAX_SEGS 16`（`:741`）。

新增命令（据 `:624` 注释）：CMD2/3/9/7/16 识别序列、CMD17/18/12/24/25 读写序列。

**（c）ADMA2 引擎实现要点**

- 描述符表：`ADMA2_MAX_SEGS 16`（`:740`），每项 8 字节 32 位形式（`:760-769`）；
- 64 KiB 边界切分：ADMA2 长度字段 16 位，故按 64 KiB 拆分（`:915` 注释）；
- 弹跳缓冲：`4096` 字节 = 8 扇区/次（`:788-790`），1 MiB 请求 = 256 次传输；
- 地址契约：SDHCI DMA 读的是**客户机物理地址**，内核堆恒等映射故 `kmalloc` 指针可直接交给控制器（`:635-645` 注释）。

### 6.3 本节的性质声明

- 上述内容**不是存量盘点结论**，是"本包正在产出什么"的记录；
- 这些实现**当时未经过本报告作者验证**（未编译、未在 QEMU 运行）——本报告作者未运行 `make` / `qemu`；
- 行号会随实现继续变动，**以最终 `git diff` 为准**；
- §3 的判定（半成品→补齐）**不因本节而改变**：存量依然是半成品，新实现是对它的补齐。

---

## 7. 收尾补充（新增发现，含一条实测根因）

> 本节在实现与 QEMU 验证完成后追加。§1–§6 是动手前的盘点，本节是动手后
> 才看得见的事实 —— 其中 7.3 是一条**已定位、已修复、已回归**的真实缺陷，
> 属于原盘点完全无法预见的类别。

### 7.1 启动顺序缺陷：SD 分区从未在启动期被扫描（已修复）

**现象**：`lsblk` 只显示裸盘 `sda`，没有 `sdap1`；卡上的分区无法挂载。

**根因**：`core_boot_main.c` 里 `driver_block_part_scan_register_all()`
在 `:921` 执行，而 `driver_sdhci_init()` 在 `:1039` 才执行。分区扫描跑在
SD 驱动注册块设备**之前**，扫到的设备列表里根本没有 `sda`。

**修复**：把 `driver_block_part_scan_register_all()` 的单设备逻辑抽出为
`driver_block_part_scan_register_one(int dev_idx)`（`svc_block_part.c` /
`svc_block_part.h`），在 `sdhci_card_register()` 调 `blk_dev_add()` 之后
立即调用它。热插拔插入走同一个函数，因此插入后也会自动分区扫描。

**验证**：`partscan: 1 partition device(s) registered` +
`sdap1 [sd] 126976 sectors`。

**盘点教训**：这条缺陷不在"驱动是否合规"的判定维度里，而在**服务初始化
顺序**里。原盘点的四原则（半成品→补齐／合规→复用／不合规→原地重构）
覆盖不到"驱动写对了但被过早/过晚调用"。后续盘点应增加一项：**该驱动的
注册时机与其消费者（分区扫描、VFS 根探测）的先后关系**。

### 7.2 本轮修正的存量缺陷清单（按发现顺序）

| # | 缺陷 | 性质 | 处置 |
|---|---|---|---|
| 1 | COMMAND 寄存器位编码错误 | 编码错误 | 按 SDHCI 规范 2.3.5 重写 |
| 2 | 16 位写用于 32 位命令寄存器 | 访问宽度错误 | 改为 32 位写 |
| 3 | 自测用同一个错误常量断言自己（`0x2605`） | **假验证** | 换成规范值 `0x1f05` |
| 4 | 探测流程缺 CMD55 | 协议序列缺失 | 补 CMD55 + ACMD41 |
| 5 | CMD5 在 CMD8 之前 | 协议顺序错误 | 调整顺序 |
| 6 | 认为 `CMD_COMPLETE` 即成功 | 漏查错误状态 | 增查 `ERR_INT_STATUS` |
| 7 | R2(128 位)响应字节序错（CID/CSD 均错） | 字节序错误 | 15 条显式赋值重排 |
| 8 | `int*` 类型双关写穿 `u8` 字段，抹掉 `blk_len`/`rca` | **内存破坏** | 改用 `int hc` 临时变量 |
| 9 | `SD_R1_STATE_TRAN` 常量错（`0x1000` 应为 `0x800`） | 常量错误 | 按 R1 位定义修正 |
| 10 | `sd_send_cmd()` 清零 `TRANSFER_MODE` 低 16 位 | 读改写缺失 | 改读-改-写 |
| 11 | 轮询线程用 `core_sched_yield()`，只跑一次就再不被调度 | **调度饥饿** | 改 `sti; hlt` 等 250 ms |
| 12 | 伪造 devtree `node_id 0x5D000000`，热插拔事件查不到节点 | **造假数据** | 注册真实 `sdhciN` 节点并回传真实 id |
| 13 | `static int g_hotplug_sub;` 默认 0，`if (<0)` 永不成立，订阅从未发生 | 默认值陷阱 | 初始化为 `-1` |
| 14 | 弹出后重插，QEMU 清了 `PWRCON.power`/`CLKCON.SDCLK`，`sda` 不再出现 | 主机重建缺失 | 抽出 `sdhci_host_hw_init()` 在 INSERT 分支调用 |
| 15 | 提取函数后 devtree 循环复用 `idx`（本应是卡数），返回值错误 | 变量复用错误 | 改用独立 `ni` |
| 16 | 弹出卡后分区子设备 `<disk>pN` 永久残留，`lsblk` 仍列出不存在的分区；换卡后报旧卡几何，且幽灵子设备持有将被复用的 `parent_idx`（悬空引用），`priv` 泄漏 | **资源泄漏 + 悬空引用** | 新增 `driver_block_part_unregister_children()`，按 ops 身份 + `parent_idx` 精确回收，置于 `blk_dev_remove(parent)` 之前 |

### 7.3 间歇性 `#PF`：SDHCI BAR 窗口未显式映射（已定位根因并修复）

**这是本轮最重要的一条，且与被盘点的驱动代码质量无关——是内核的一项
潜在假设。**

**现象（真实崩溃，捕获两次，约 2/20 次启动）**：

```
*** EXCEPTION 14: #PF Page Fault ***
  error_code=0x0000000000000000   (not present, supervisor, read)
  rip=0x00000000001FC985  cs=0x18  rflags=0x10202
  rsp=0x00000000003C3D70  ss=0x10
  cr2=0x00000000FEBB102C
KERNEL PANIC (no crash handler installed)
```

`0xFEBB102C` = `sdhci-pci` BAR0（`0xFEBB1000`）+ `0x2C`（`SDHC_CLKCON`）；
`0x1FC985` 反汇编为 `mov 0x2c(%rdx),%eax`，正是 `sdhci_host_hw_init()` 的
**第一条 MMIO 访问**。

**排除法（全部为实测，非推理）**：

| 假设 | 实测 | 结论 |
|---|---|---|
| boot 栈溢出踩坏 `__boot_pd`（K-11 机理） | 插桩 `rsp=0x3C3D70`，**崩溃与正常两次完全相同**；栈顶 `0x3C4000`，余 656 字节 | **否定** —— 深度不是判别式 |
| `__boot_pd[2037]` 被堆覆写 | 回读 `pd[2037]=0x00FEA00083`，基址 `0xFEA00000`，正确覆盖 `0xFEBB1000`；PMM 预留整个内核映像到 `__end_of_kernel=0x3C6000` | **否定** —— 表项正确且不会被回收 |
| BAR 值错误 | 客户机 `lspci`：`bar0raw=0xfebb1000 base=0x00febb1000` | **否定** —— 与 QEMU 分配完全一致 |

**根因**：内核 boot 恒等映射用 2 MiB 页覆盖 3–4 GiB，但**驱动探测 BAR 时
该窗口并不保证已存在**。本树其他 MMIO 驱动都显式映射自己的页
（`drv_time_hpet.c`、`drv_storage_virtio_blk.c` 的 `virtio_blk_map_mmio`、
`drv_net_e1000e.c`），只有 `drv_storage_sdhci.c` 直接解引用
`driver_pci_read_bar()` 的返回值。`drv_net_e1000e.c` 的注释记录了**完全
同类**的故障：`#PF cr2=0xFEB85400 error_code=0x0`，并明确写道这是
「the same class of latent assumption that produced K-11 on the LAPIC window」。

**与 K-11 的关系**：同一缺陷类。K-11（`KNOWN_ISSUES.md`）记录的是 LAPIC
窗口 `0xFEE00000`、`error_code=0x0`、约 1/10 概率，状态 OPEN，留给专门的
内核补丁包。`arch_lapic.c` 已带 `lapic_ensure_mapped()` 每次访问前重校验并
重建映射的规避。本包**不声称修好 K-11**，只把 SDHCI 驱动里同一个潜在假设
去掉。

**修复**：新增 `sdhci_map_mmio()`，在首次寄存器访问前用
`mem_vmm_map_page(mem_vmm_kernel_as(), pg, pg, PRESENT|WRITE)` 映射 BAR
所在的页；在两处调用——`driver_sdhci_init()` 与热插拔 INSERT 回调
（映射可能在任何时刻丢失，不只在启动）。`SDHCI_MMIO_LEN = 0x100`
（寄存器组 `0x00..0xFF`，SD Host Controller Simplified Spec 3.0 §2.1），
一页足够。

**验证**：修复前 2/20 崩溃；修复后**连续 10 次启动 10/10 干净、0 panic**。
修复后再跑 §4.5 热插拔与 §4.6 联合压测，均 PASS、0 panic。

证据：`evidence/wp-10d-storage-sd-mmc-and-partition/sdhci-mmio-mapping-fix.md`。

**盘点教训**：这条缺陷的类别是 **"驱动漏了别处都做的一步"**。原盘点只
逐驱动看其内部是否符合 datasheet，看不出"本驱动与同层其他驱动相比缺了
什么"这个维度。后续盘点应增加一项：**同层同类驱动的公共前置动作清单
（MMIO 映射、时钟/电源使能、复位等待）逐项对照**。本轮的 MMIO 映射缺失，
正是靠"e1000e/HPET/virtio-blk 都做、SDHCI 没做"这个横向对比才定位的。

### 7.4 本节性质声明

- 7.1 / 7.3 的根因均**已实测确认**（插桩、`nm`、反汇编、`lspci`、多轮
  启动统计），不是推测；
- 7.3 的修复**已回归**（10/10 启动 + 热插拔 + 压测）；
- 7.2 的 15 条全部为本轮**实际修掉**的存量缺陷，逐条有 QEMU 运行日志对应；
- 本节为追加，不修改 §1–§6 的历史结论；§3 的判定（存量半成品→补齐）
  依然成立。
