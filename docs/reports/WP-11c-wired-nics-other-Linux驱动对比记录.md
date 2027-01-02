# WP-11c-wired-nics-other Linux 驱动对比记录

- **日期**：2027-01-03
- **参照**：Linux 6.12.124（`drivers/net/ethernet/{broadcom,atheros/{atlx,atl1c,atl1e,alx},marvell,aquantia/atlantic}`、`drivers/net/usb`）
- **方法**：逐族核对初始化顺序、寄存器操作与状态机逻辑；不一致处逐条给出依据。Linux 侧的顺序由参考源码的函数调用关系得出；Open Cube OS 侧的顺序由各驱动 `*_setup()` 的实际调用顺序得出。只取硬件事实，不复制代码。

## 1. 总表

| 家族 | Linux 入口 | OC 入口 | 初始化顺序 | 寄存器操作 | 状态机 | 不一致处 |
|---|---|---|---|---|---|---|
| tg3 | `tg3_open` → `tg3_reset_hw`、`tg3_enable_ints` | `bcm_init_hw`、`bcm_irq_setup` | 一致（基线驱动，本包补 MSI / MSI-X） | 一致 | 一致（应答 + 轮询排空） | 本驱动中断处理只应答、由 `net_poll()` 排空，Linux 为 NAPI；见 2.1 |
| bnx2 | `bnx2_open` → `bnx2_reset_nic`（复位、固件、上下文、环、PHY） | `b2_setup` → `b2_reset_chip` … `b2_irq_enable` | 一致 | 一致 | 一致（状态块消费者索引推进） | 单环；SerDes 型号拒绝；见 2.2 |
| bnx2x | `bnx2x_nic_load`（`LOAD_REQ`、init-op 解释器、ramrod 链、PHY） | 识别与只读阶段 | 不适用（数据通路未实现） | shmem 读取一致 | 不适用 | 见 2.3 |
| atl1 | `atl1_reset` → `atl1_init_hw`；`atl1_up` → `atl1_configure` | `atl1_setup` | 一致 | 一致 | 一致（CMB 中断 + 轮询） | 见 2.4 |
| atl1c | `atl1c_open` → `atl1c_up`（`atl1c_configure`） | `l1c_setup` | 一致 | 一致 | 一致 | 见 2.5 |
| atl1e | `atl1e_open` → `atl1e_up` → `atl1e_init_hw`、`atl1e_configure` | `l1e_setup` | 一致 | 一致 | 一致 | 见 2.6 |
| alx | `__alx_open` → `alx_configure`、`alx_reinit_rings`；`alx_init_sw`（复位 MAC / PHY、读 MAC） | `alx_setup` | 一致 | 一致 | 一致 | 见 2.7 |
| sky2 | `sky2_reset` → `sky2_power_on` → `sky2_gmac_reset`；`sky2_up` | `sk_setup` → `sk_reset` … `sk_irq_enable` | 一致 | 一致 | 一致 | LED / AFE 修正未编程；见 2.8 |
| atlantic | `aq_nic_start` → `aq_vec_start`（`hw_ring_tx_start`、`hw_ring_rx_start`）→ `hw_start` | `aq_setup` → `aq_soft_reset` … `aq_start` | 一致 | 一致 | 一致（写回描述符 + 中断掩码） | 单向量；见 2.9 |
| ASIX | `asix_bind` / `ax88179_bind` | `asix_usb_attach()` | 源码级 | 一致 | 不适用 | USB 传输待 WP-14；见 2.10 |

## 2. 逐族对比

### 2.1 tg3（`drv_net_bcm57xx.c`）

- **初始化顺序**：基线驱动已按 `tg3_reset_hw` 的分支顺序编写（复位、SRAM 窗口、BD 环、PHY、主机合并），本包未改。新增的 `bcm_irq_setup()` 在 `bcm_init_hw()` 末尾、`up = 1` 之前调用：申请向量 → `MSGINT_MODE` 编程 → 重臂。Linux 在 `tg3_ints_init`（`tg3.c:11580-11616`）申请 MSI-X / MSI 并编程 `MSGINT_MODE`，在 `tg3_enable_ints`（`tg3.c:1009-1029`）重臂；两处编程的内容相同。
- **寄存器操作**：`MSGINT_MODE` 0x6000 写入 ENABLE（0x2）与 ONE_SHOT_DISABLE（0x20），MSI 与 MSI-X 相同；MULTIVEC_EN（0x80）只在多个 MSI-X 向量时置位（`tg3_ints_init`，`tg3.c:11609-11616`；位定义 `tg3.h:1695-1697`；手册第 217、522 页）。本驱动绑定一个向量，不置 MULTIVEC。应答写 `MAILBOX_INTERRUPT_0` 低双字 0x1（`tg3.c:7559-7561`）；重臂写 `last_tag << 24`（`tg3_enable_ints`，`tg3.c:1020-1023`）。
- **状态机**：Linux 在中断中调度 NAPI 并由 NAPI 推进返回环；OC 的处理函数只应答并计数，`net_poll()` 调用 `recv` 推进返回环。两者推进的是同一个消费者游标（`MAILBOX_RCVRET_CON_IDX_0`，0x280 的低双字 0x284）。
- **不一致处与依据**：单向量（表项 0）；Linux 在 57765 及之后可用多个 MSI-X 向量，本驱动与 WP-11a 各驱动一样绑定一个向量。

### 2.2 bnx2（`drv_net_bnx2.c`）

- **初始化顺序**：`b2_setup`：复位（`b2_reset_chip`，对应 `bnx2_reset_chip`：等待 DMA 完成、`fw_sync`、复位签名）→ `b2_init_chip`（`bnx2_init_chip`：DMA 配置、MQ、RV2P / TBDR、EMAC、RBUF、HC）→ 固件（`b2_firmware_load`：`load_rv2p_fw` + `rv2p_fw_fixup`、`load_cpu_fw`）→ 上下文（`b2_init_context`，对应 `bnx2_init_context` / `bnx2_init_5709_context`）→ TX 环（`bnx2_init_tx_ring`）→ RX 环（`bnx2_init_rx_ring`）→ PHY（`b2_phy_reset_init` / `b2_phy_setup`，对应 `bnx2_init_phy` → `bnx2_init_copper_phy`）→ `b2_set_mac_link`（`bnx2_set_mac_link`，`bnx2.c:1304-1372`）→ 中断使能。Linux 的 `bnx2_open` 顺序为：请求固件 → 中断模式 → `bnx2_alloc_mem` → `bnx2_init_nic`（`bnx2_reset_nic`：复位、固件、上下文、环、`bnx2_init_phy`、`bnx2_set_link`）→ `bnx2_enable_int`。两者的阶段顺序相同：复位 → 芯片初始化 → 固件 → 上下文 → 环 → PHY → 中断。
- **寄存器操作**：205 处带来源注释的寄存器定义（`bnx2.h`）；TX 上下文 16（`HOST_BDIDX` 0x11088 / `HOST_BSEQ` 0x11090）、RX 上下文 0（0x10004 / 0x10008）与 `MB_GET_CID_ADDR`（`bnx2.h:6600`）一致。
- **状态机**：接收以状态块的 `rx_quick_cons` 推进；发送以 `tx_cons` 回收；MSI-X 用 MSI-X 状态块布局，MSI 用普通布局（`bnx2_poll` / `bnx2_poll_msix`）。
- **不一致处与依据**：单环（Linux 按 MSI-X 向量数建环，`bnx2.c:6336`）；SerDes 型号拒绝（`bnx2_init_5706s / 5708s / 5709s_phy` 的块序列未移植）；固件从文件系统读取（Linux 为 `request_firmware`）。

### 2.3 bnx2x（`drv_net_bnx2x.c`）

- 已实现部分与参考一致：芯片号读取（`bnx2x_main.c:11932-11936`）、shrem 基址与有效性（`9646`、`9657-9659`）、固件版本字段（`bnx2x_cmn.c:2382-2387`）、站地址字节序（`bnx2x_main.c:11484-11490`）。
- 未实现部分（`bnx2x_nic_load` 的 `LOAD_REQ` → init-op 解释器 → 状态块 / SPQ / EQ → `FUNCTION_START` → `CLIENT_SETUP` → RSS / MAC / rx-mode ramrod → PHY 初始化）在《源码合规证明》与台账 `WP-11c-P2-83` 中如实登记；本驱动不向芯片写入，也不向 MCP 发命令。

### 2.4 atl1（`drv_net_atl1.c`）

- **初始化顺序**：`atl1_setup`：PCIe 修正 → 读 MAC（`atl1_read_mac`，对应 `atl1_init_hw` 中的 `atl1_init_flash_opcode` + `atl1_read_mac_addr`，`atlx/atl1.c:35-41`、`487-511`）→ 复位（`atl1_reset_hw`）→ PHY（`atl1_phy_init`，对应 `atl1_setup_link` / `atl1_phy_config`）→ 环（`atl1_alloc_rings`、`atl1_configure`）→ 中断 → MAC 控制（`atl1_setup_mac_ctrl`，`atlx/atl1.c:1241-1276`）。Linux：`atl1_reset` = `atl1_reset_hw` + `atl1_init_hw`；`atl1_up` = `atl1_init_ring_ptrs` → `atl1_alloc_rx_buffers` → `atl1_configure` → 中断 → `atl1_check_link`。阶段顺序相同。
- **寄存器操作**：151 处带来源注释（`atlx/atl1.h` 122-134、232-238 的环与邮箱定义）；完成邮箱 `REG_MAILBOX` 0x15F0 的位段（RFD prod [10:0]、RRD cons [21:11]、TPD prod [31:22]）一致。
- **状态机**：中断来源为 CMB 回写的 `int_stats`；处理函数读状态、清 PHY 中断、应答并重新使能 CMB DMA（`atl1_intr`，`atlx/atl1.c:2512-2593`）。
- **不一致处**：无功能差异；Linux 的 VLAN 过滤恢复与多播表由网络栈层处理，OC 由网络栈负责。

### 2.5 atl1c（`drv_net_atl1c.c`）

- **初始化顺序**：`l1c_setup`：PCIe 复位与修正（`l1c_reset_pcie`，`atl1c_main.c:88-134`）→ PHY 复位 → MAC 复位（`atl1c_reset_mac`）→ PHY 初始化（`atl1c_phy_config`、`atl1c_phy_setup_adv`）→ 读 / 设 MAC → 环（`atl1c_configure_des_ring`，`atl1c_main.c:1079-1137`）→ MAC 配置 → 中断 → `l1c_start_mac`（`atl1c_start_mac`，`atl1c_main.c:1225-1260`）。Linux：`atl1c_sw_init`（`atl1c_setup_mac_funcs`、`atl1c_patch_assign`）在探测期，`atl1c_open` → `atl1c_up`（`atl1c_configure`：DMA、TX、RX、描述符环、MAC）在打开期；OC 在一次探测中按同样的相对顺序完成。
- **寄存器操作**：164 处寄存器引用（`atl1c_hw.h`）；MSI 映射表（`atl1c_main.c:806-827`）与表项 0 解除屏蔽（`atl1c_hw.c:1034-1045`）一致。
- **状态机**：`atl1c_intr` 循环读 ISR、清 PHY 中断、应答、计数（`atl1c_main.c:357-380`）；OC 相同。
- **不一致处**：单向量；参考同样单向量。

### 2.6 atl1e（`drv_net_atl1e.c`）

- **初始化顺序**：`l1e_setup`：PCIe 初始化（`atl1e_init_pcie`，`atl1e_hw.c`）→ 硬件复位（`atl1e_irq_reset` 序列）→ 读 MAC → PHY 复位 → PHY 初始化（`atl1e_phy_config`）→ 环（`atl1e_configure_des_ring`，`atl1e_main.c:886-927`）→ 配置 → 中断 → MAC 控制（`atl1e_setup_mac_ctrl`，`atl1e_main.c:1045-1071`）。Linux `atl1e_open` → `atl1e_up`：`atl1e_init_hw` → `atl1e_init_ring_ptrs` → `atl1e_configure` → `atl1e_irq_enable`。阶段顺序相同。
- **寄存器操作**：129 处寄存器引用（`atl1e_hw.h`）；RX FIFO 两页与写偏移邮箱、TPD 门铃 0x15F0、完成 0x1804 一致。
- **状态机**：`atl1e_intr` 的循环与 `AT_MAX_INT_WORK` 上限（`atl1e.h:91`）一致。
- **不一致处**：RSS 关闭，与参考一致（`atl1e_main.c:1003-1017`）。

### 2.7 alx（`drv_net_alx.c`）

- **初始化顺序**：`alx_setup`：PCIe 复位（`alx_reset_pcie`，`alx/hw.c:585-599`）→ PHY 配置检查 → PHY 复位 → MAC 复位（`alx_reset_mac`，`alx/hw.c:401-477`）→ 速率（`alx_setup_speed_duplex`，`alx/hw.c:722`）→ 永久 MAC（`alx_get_perm_macaddr`，`alx/hw.c:291`）→ 环（`alx_alloc_rx_ring` / `alx_alloc_tx_ring`、`alx_init_ring_ptrs`）→ 基本配置 → 填充 → 中断 → `alx_start_mac`（`alx/hw.c:607-627`）→ 中断使能。Linux：`alx_init_sw` 在探测期，`__alx_open`：`alx_alloc_rings` → `alx_configure` → 中断申请 → `alx_reinit_rings` → `alx_irq_enable`；`alx_configure`（`alx/main.c:1139`）依次调用 `alx_configure_basic`、`alx_disable_rss`、`alx_set_rx_mode`，再启动 MAC。阶段顺序相同。
- **寄存器操作**：184 处寄存器引用（`alx/reg.h`）；RSS 关闭与参考一致（`alx_disable_rss`，`alx/hw.c:923-927`；`main.c:1144`）。
- **状态机**：`alx_intr_handle`（`main.c:357-380`）的"读 ISR → 应答并禁止 → 处理 → 重新使能"流程一致。
- **不一致处**：无功能差异。

### 2.8 sky2（`drv_net_sky2.c`）

- **初始化顺序**：`sk_setup`：`sk_reset`（`sky2_reset`：ASF 关闭、复位、PCI 状态、`sky2_power_on`、`sky2_gmac_reset`、定时器）→ `sk_mac_init`（`sky2_mac_init`，`sky2.c:898-1034`）→ `sk_ramset`（`sky2_ramset`，`sky2.c:1037-1074`）→ `sk_qset`（`sky2_qset`，`sky2.c:1079-1082`）→ 预取初始化（`sky2_prefetch_init`）→ RX 启动（`sky2_rx_submit`、`sky2_enable_rx_tx`）→ 中断使能。PHY 初始化在 `sk_reset` 之后、`sk_mac_init` 之前（`sky2_phy_init`，`sky2.c:350-387`、`413-489`）。与 `sky2_up` 的阶段顺序相同。
- **寄存器操作**：224 处寄存器引用（`sky2.h`）；状态 LE 的 OP_RXSTAT / OP_TXINDEXLE 译码与 `sky2_status_intr` 一致。
- **状态机**：读 `Y2_SP_ISRC2` 即屏蔽，`LISR` 重开（`sky2_intr`）；链路事件经 `PHY_M_PS_LINK_UP` 判断（`sky2_link_up` / `sky2_phy_speed`）。
- **不一致处**：按芯片的 LED 与 AFE 修正未编程（`WP-11c-P3-85`）。

### 2.9 atlantic（`drv_net_atlantic.c`）

- **初始化顺序**：`aq_setup`：软复位（`aq_soft_reset`，对应 `hw_atl_utils_soft_reset_rbl / flb`）→ 读 MAC（eFuse）→ `aq_hw_init`（对应 `hw_atl_b0_hw_init_tx_path`、`hw_atl_b0_hw_init_rx_path`、`hw_atl_b0_hw_init_interrupt_moderation` 区段）→ `aq_ring_init`（`hw_atl_b0_hw_ring_tx_init`、`hw_atl_b0_hw_ring_rx_init`，`hw_atl_b0.c:749-818`）→ `aq_start`（`aq_vec_start`：`hw_ring_tx_start`、`hw_ring_rx_start`；`hw_atl_b0_hw_start`）。与 `aq_nic_start` 的阶段顺序相同。
- **寄存器操作**：62 处带来源注释的寄存器定义（`hw_atl_llh_internal.h`）；RSS 的密钥写入（每双字字节翻转）与 64 × 3 位重定向表的打包方式与 `hw_atl_b0_hw_rss_hash_set` / `hw_atl_b0_hw_rss_set`（`hw_atl_b0.c:207-270`）一致；环到向量的映射位段与 `hw_atl_llh.c:132-300` 一致。
- **状态机**：中断读 ISR、清掩码与状态（`hw_atl_b0.c:1013-1028` 的应答流程），接收在重新投递后重开掩码；Linux 以 NAPI 轮询写回描述符，OC 由 `net_poll()` 轮询。
- **不一致处与依据**：四个 ring pair 共用一个向量（Linux 每个 ring pair 一个向量，`aq_nic_cfg_update_num_vecs`）；TX 队列按轮转选择，Linux 按 skb 哈希选择。A0、hw_atl2、固件 1.x 不支持（`WP-11c-P3-87`）。

### 2.10 ASIX（`drv_net_asix.c`）

- `asix_usb_attach()` 的初始化顺序：软件复位与 PHY 选择 → 软件 MII 模式 → 读节点 ID → PHY 自协商 → 硬件 MII 模式 → 中介模式 → RX 控制（`asix_init_88772`）；AX88179：电源 / 复位 → 节点 ID → PHY（`ax88179_bind`）。命令码与头格式与参考一致（见《源码合规证明》1.10）。
- 不一致处：USB 传输由 USB 栈（WP-14）提供，本包不含 URB 提交逻辑；参考驱动的 VLAN、`rx_fixup` 之外的校验和卸载与 `eeprom` 访问未移植。

## 3. 结论

十个家族中，九个的初始化顺序、寄存器操作与状态机逻辑与 Linux 6.12.124 对应驱动一致（差异均为本记录列出的有依据的不一致：单向量、单环、未编程的板级修正、未支持型号）；bnx2x 只完成识别与只读阶段，数据通路未实现并已登记。所有无 QEMU 模型的家族均为源码级核对，动态验证待真机（台账 `WP-11c-P2-78` ～ `WP-11c-P2-88`）。
