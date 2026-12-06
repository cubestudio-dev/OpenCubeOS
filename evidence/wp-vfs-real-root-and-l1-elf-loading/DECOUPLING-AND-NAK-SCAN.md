# 解耦与 NAK 命名静态扫描报告

工作包：WP-vfs-real-root-and-l1-elf-loading
扫描范围：`ocos/kernel`、`ocos/services`、`ocos/drivers`（不含 `ocos/l1apps` 用户态应用）
扫描日期：2026-12-06

---

## 一、硬编码物理地址扫描

### 1.1 扫描方法

三条正则，覆盖"把数字当地址用"的三种写法：

| # | 正则 | 针对 |
|---|---|---|
| 1 | `\(volatile [a-z0-9]+ ?\*\)\(uintptr_t\)0x[0-9A-Fa-f]{4,}` | 直接解引用数字字面量 |
| 2 | `= 0x[Ff][0-9A-Fa-f]{7}` | 把高地址常量赋值给指针/变量 |
| 3 | `\(u8 ?\*\)0x[0-9A-Fa-f]{6,}` | 把数字强转成字节指针 |

### 1.2 结果

```
规则 1：0 处命中
规则 2：0 处命中（MMIO 类）
规则 3：0 处命中
```

**逻辑代码中不存在把数字字面量直接当作设备物理地址解引用的写法。**

### 1.3 豁免项（架构常量，非硬编码配置地址）

以下常量保留，因为它们是**体系结构规定的固定值**，不是某台机器的配置地址：

| 位置 | 常量 | 依据 | 判定 |
|---|---|---|---|
| `arch_lapic.c` | `LAPIC_BASE_DEFAULT 0xFEE00000` | Intel SDM Vol 3C 10.4.4，xAPIC MMIO 页固定 | 架构常量，保留 |
| `bus_pci_core.c` | 原 `0xFEE00000u` MSI 地址 | Intel SDM Vol 3C 10.11 | **已改为调用 `arch_lapic_msi_addr()`，消除重复** |
| `svc_crash_watchdog.c` | `0xFED1C000` (ICH9 RCBA 默认) | Intel ICH9 datasheet，芯片组复位默认值 | 架构常量，保留并已注释 |

**本轮消除的重复实现：** `bus_pci_core.c` 的 `msi_msg_addr()` 原先自行拼接 `0xFEE00000 | (dest << 12)`，与 LAPIC 层重复。现改为委托 `arch_lapic_msi_addr()`（新增于 `arch_lapic.c/h`），使 LAPIC 基址只有一个所有者。

---

## 二、重复造轮子审查

### 2.1 VFS 真实根挂载复用既有机制

`svc_fs_root.c` 挂载真实根时，**没有**自己实现块设备访问或文件系统解析，全部复用：

| 需求 | 复用的既有组件 | 未新写 |
|---|---|---|
| 枚举块设备 | `driver_block_num_devices()` / `driver_block_get_device()` | ✅ |
| 挂载与 VFS 表登记 | `fs_vfs_mount(fs_type, "/", device)` | ✅ |
| 各文件系统格式校验 | 各驱动自身 `mount()`（FAT32 BPB、ISO9660 PVD 等） | ✅ |

即：根的探测通过**实际挂载尝试**完成，格式知识仍只存在于原驱动中。

### 2.2 L1 磁盘加载复用 VFS

`svc_l1_disk.c` 读 ELF 全部经由 VFS：

| 操作 | 使用接口 |
|---|---|
| 判断目录存在 | `fs_vfs_stat()` |
| 枚举目录 | `fs_vfs_readdir()` |
| 读文件 | `fs_vfs_open()` / `fs_vfs_read()` / `fs_vfs_close()` |

**应用层没有任何文件系统协议重写。** 对 ISO9660 的 8.3 名与 Rock Ridge 长名的差异处理，全部由 VFS/驱动层完成，加载器只看到普通文件名。

### 2.3 未新增的重复设施

- 未新增第二个挂载机制（唯一路径仍是 `fs_vfs_mount`）
- 未新增程序清单文件（`ls /l1apps` 即清单，避免清单与磁盘不一致）
- 未新增 ELF 解析器（复用 `core_usermode.c` 既有加载器与 `elf64_phdrs_check` 校验）

---

## 三、NAK 命名扫描与重命名清单

### 3.1 规范

`[大类]_[分类/作用]_[作用/无]`，其中大类为 `core_`（内核核心）、`svc_`（服务）、`drv_`（驱动）、`arch_`（架构）、`boot_`（引导）、`l1_`（L1 用户态）。

### 3.2 扫描结果

```
ocos/kernel           : 全部符合（core_ / arch_ / boot_ 前缀）
ocos/services/*/src   : 全部符合（svc_ / l1_ 前缀）
ocos/services/*/interface : 全部符合
ocos/drivers/*/       : 全部符合（drv_ 前缀）
```

### 3.3 本轮重命名清单

| 原路径 | 新路径 | 理由 | 引用同步 |
|---|---|---|---|
| `ocos/services/l1/src/l1_tui_entry_filter.c` | `ocos/services/l1/src/svc_l1_tui_entry_filter.c` | 缺 `svc_` 大类前缀，违反 `[大类]_[分类]_[作用]` | 已同步 4 处 |

引用同步详情：

| 文件 | 修改内容 |
|---|---|
| `tools/gen_api_docs.py` | 两处路径字符串 |
| `ocos/services/l1/interface/svc_l1_entry_filter.h` | 头注释中的路径 |
| `docs/reference/presentation-consistency-ledger.md` | A17 行的事实源路径 |
| `website/docs-src/docs/reference/presentation-consistency-ledger.md` | 同上（网站副本） |

重命名后 `make all` 通过，0 错误 0 警告，回归 31/31。

### 3.4 本轮新增文件（均符合规范）

| 文件 | 说明 |
|---|---|
| `ocos/services/fs/interface/svc_fs_root.h` | 真实根挂载接口 |
| `ocos/services/fs/src/svc_fs_root.c` | 真实根挂载实现 |
| `ocos/services/l1/interface/svc_l1_disk.h` | 磁盘 L1 加载器接口 |
| `ocos/services/l1/src/svc_l1_disk.c` | 磁盘 L1 加载器实现 |

（历史文档 `docs/history/`、`docs/release/` 保留原始文件名不改——它们记录的是既往版本的事实，改写会使历史记录失真。）

---

## 四、结论

| 审查项 | 结果 |
|---|---|
| 逻辑代码硬编码物理地址 | **0 处** |
| 重复实现 LAPIC 地址拼接 | 已消除（1 处） |
| 应用层重写文件系统协议 | **0 处** |
| 新增第二套挂载机制 | **0 处** |
| NAK 命名不符 | 已修正 1 处，当前 **0 处** |
| 重命名后构建与回归 | `make all` 0 警告，回归 31/31 PASS |
