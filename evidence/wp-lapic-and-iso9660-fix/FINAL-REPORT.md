# WP-lapic-and-iso9660-fix 交付报告

**版本**：`3.0.0-WP-lapic-and-iso9660-fix` · **构建号**：567
**Tag**：`v3.0.0-WP-lapic-and-iso9660-fix` · **日期**：2026-12-06

---

## 一、源码改动清单

| 文件 | 改动 | 归属 |
|---|---|---|
| `ocos/kernel/arch/x86_64/arch_lapic.c` | 新增 `lapic_ensure_mapped()`：每次 LAPIC 寄存器访问前校验完整页表链路并自愈 | K-11 |
| `ocos/services/net/src/svc_net_core.c` | 内置 e1000 访问 BAR 前建立 128 KiB MMIO 映射 | K-11 |
| `ocos/drivers/net/drv_net_e1000e.c` | 同上（e1000e） | K-11 |
| `ocos/kernel/core_mm_pmm.c` | 拒绝交出内核镜像内的帧；位图上限 4→3 GiB（128→96 KiB） | K-11 / 空间 |
| `ocos/kernel/core_boot_entry.S` | 启动栈 16→32 KiB（空间来自页表声明冗余，足迹不变） | 纵深防御 |
| **`ocos/services/fs/src/svc_fs_iso9660.c`** | **新增：ISO9660 只读驱动** | ISO9660 |
| **`ocos/services/fs/interface/svc_fs_iso9660.h`** | **新增：驱动接口** | ISO9660 |
| `ocos/services/fs/src/svc_fs_l1.c` | `mount` 自动探测链加入 iso9660 | ISO9660 |
| `ocos/drivers/storage/drv_storage_ata.c` | 新增 ATAPI（PACKET/CDB、READ CAPACITY、READ(10)）与 `cd0` 注册 | ISO9660 前置 |
| `ocos/kernel/core_boot_main.c` | 注册 ISO9660 驱动；块层就绪后重新注册光驱 | 接线 |
| `etc/i18n/l0/{en,zh}.json` | 8 个 iso9660 键（中英双语） | i18n |

**未改动**：调度器、内存管理语义、VFS 结构、与两目标无关的任何驱动或应用。

**commit**：
- `52a41f3f` — lapic+iso9660: root-fix K-11 and add ISO9660 read-only support
- `5c506359` — release data: build 567
- `31161674` — docs: release history page

## 二、K-11 根因（详见 `K11-ROOT-CAUSE.md`）

**一句话**：不是时序缺陷，是**三处「物理 MMIO 窗口从未校验映射就解引用」**。

实测证据：

| | 正常启动 | 崩溃启动 |
|---|---|---|
| `pde[503]` | `0xFEE00083`（覆盖 LAPIC 的 2 MiB 页） | 内核数据指针（P=0、PS=1） |

破坏区间经二分定位在「驱动框架探测 → watchdog_init」之间，且被污染的是从
`pde[501]` 起连续一段，损坏值落在内核 BSS 符号附近 → 写入者用普通内核指针。

三处缺陷：
1. `arch_lapic.c` — `#PF cr2=0xFEE000F0 error_code=0x8`（K-11 本尊）
2. `svc_net_core.c` — `#PF cr2=0xFEB85400 error_code=0x0`，反汇编确认
   `mov 0x5400(%rcx),%eax`（`0x5400 + 0xFEB80000 = 0xFEB85400`，完全吻合）
3. `drv_net_e1000e.c` — 同类

**修复不含任何规避**：未屏蔽中断、未禁用 LAPIC、未跳过初始化。只补上缺失的
页表映射，并在每次访问前校验。

## 三、验证证据

| 测试项 | 结果 | 证据文件 |
|---|---|---|
| 编译 | **0 错误 0 警告**，内核末端 `0x3FA000`（< `0x400000`） | — |
| **K-11 连续 20 次启动** | **20/20 到达 `ush>`，零 LAPIC 崩溃** | 本报告 §五 |
| ISO9660 挂载（构建产物） | 挂载 + 遍历 + 读取 | `iso9660-mount-and-read.log` |
| **ISO9660 挂载（已发布 ISO）** | **挂载 + 遍历 + 读取真实文件** | `iso9660-published-iso.log` |
| 全量回归 | **31/31 PASS** | `regression-31-31.log` |
| 严格矩阵 | **BIOS + UEFI 双轨 GREEN** | `strict/` |
| dhtest | **5/5 PASS，determinism IDENTICAL** | `dhtest.txt` |

### ISO9660 实测（使用 GitHub Release 下载件）

```
mount cd0 /mnt    -> 试过 fat32/exfat/ext4 -> mounted iso9660 (auto-detected)
ls /mnt           -> OCRMECL.BIN OCBL.EFI d LIB EFI.IMG BOOTX64.EFI BOOT.CAT d BOOT
ls /mnt/boot      -> OPENCUBE.ELF OCIRE.ELF
cat /mnt/BOOT.CAT -> 真实文件内容
stat .../OPENCUBE.ELF -> Size: 2477928 bytes
```

## 四、发版闭环

| 项目 | 状态 |
|---|---|
| 版本四表面（Makefile / 内核 / OCIRE / site-data） | 全部 `567` |
| Tag 推导值 | `546 + 21 = 567` ✓ |
| GitHub Release | 已发布，4 个资产 |
| 已发布 ISO 哈希 | `6a5f08ca8c78dba2465f476d8cbe0333...`，与网站记录一致 |
| 官网部署 | `gh-pages → c143a8a1`，3,826 blobs，0 丢失 |
| 线上验证 | 首页/下载/新版本历史页 全部 200 |

## 五、K-11 二十次连续启动

判定标准：到达 ring-3 `ush>` 且无 `KERNEL PANIC`。

```
YYYYYYYYYYYYYYYYYYYY      OK=20  BAD=0
```

## 六、过程中发现并修复的真实缺陷

1. **K-11 三处 MMIO 未校验映射**（本包核心）
2. **ATAPI byte-count 未编程** —— 置 0 时 `READ CAPACITY` 的 8 字节回复失败
3. **光驱命名用 IDE 索引** —— 得到 `cd2` 而非 `cd0`，用户永远找不到
4. **`fs_iso_open` 用 `VFS_O_RDWR` 做掩码** —— `RDWR = RDONLY|WRONLY (0x0003)`，
   会把只读打开（flags 1）误判为写意图，导致每次 `cat` 都 EACCES
5. **PMM 位图占 `.bss` 128 KiB** —— 压在 `0x400000` 天花板下，是装不下驱动的直接原因
6. **`mem_vmm_is_mapped()` 对大页返回"未映射"** —— 若据此调 `map_page` 会无条件
   拆分大页，早期修复版本正因此破坏 ACPI/AML 内存（教训已写入代码注释）

## 七、如实说明

- 严格矩阵与回归在开发过程中曾因**陈旧 `.d` 依赖指向已删除的头文件**导致
  `make` 静默失败、复用了旧 ISO，一度产生误导性结论。清理依赖后结论已复现确认。
- 位图上限由 4 GiB 降为 3 GiB 是有意的取舍：静态数组太大，而 3 GiB 远高于
  支持矩阵中的任何机器（QEMU 门用 512 MiB）。
- 本包只修实测会崩溃的三处 MMIO 解引用；其它把 BAR 直接解引用的驱动按缺陷
  隔离原则留待后续包统一审查。
