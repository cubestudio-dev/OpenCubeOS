# 《存量文件系统盘点报告》— WP-fs-unification-rebase

- 工作包：`WP-fs-unification-rebase`
- 盘点日期：2026-12-10
- 基线 commit：`548ce196`（上游 `origin/main` 同步，工作树干净）
- 盘点人：Lead（亲自执行，非子代理代劳）
- 盘点方式：`grep` / `wc` / 逐文件通读源码，对照官方规范判定合规与缺失

---

## 一、盘点结论摘要

| 文件系统 | OCBL（引导） | OCSE（老内核 1.0.0） | OCOS（主系统 3.0.0） | OCIRE（恢复环境） |
|---|---|---|---|---|
| FAT12/16/32 | **只读，合规** | 读写完整 | 读写完整 | FAT12 只读 / FAT32 读写 |
| exFAT | 不支持 | 读写完整 | 读写完整 | **无** |
| ext4 | 不支持（按设计） | 只读驱动 + 独立写路径 | **只读** | **无** |
| NTFS | 不支持（按设计） | **无** | **无** | **无** |
| ISO9660 | 只读，合规 | 只读 | 只读 | 无 |

**总代码量**：本次盘点范围内文件系统相关源码 **12,902 行**（不含 ISO9660 的 OCOS 侧 795 行则 12,107 行）。

---

## 二、逐组件盘点

### 2.1 OCBL（引导加载器）— 866 行 `ocbl/common/ocbl_fs.c`

**职责定位**：按本包契约，OCBL **只需且必须**稳定读取 FAT 分区的内核文件。这是**正确的设计收敛**，不是缺陷。

**实测能力**：
- FAT12 / FAT16 / FAT32 只读，含 LFN 长文件名解析（`lfn_capture`，13 字节一组，校验 8.3 和），符合 FAT 规范
- ISO9660 只读（供光盘引导）
- FAT 表缓存机制（`fatc()`，单扇区缓存 + 卷基址校验 `g_fatc_vol` / `g_fatc_drv`）
- 簇链遍历有 EOC 边界与会话保护（`fat_eoc`）

**合规判定**：**合规，严禁改写**。只读是契约要求（引导器不写盘是安全特性）。本包唯一需要验证的是「能否稳定读出 FAT32 `/boot` 下的内核」——见测试计划 4.6。

**缺失**：无（按契约不应有写能力）。

---

### 2.2 OCSE（老内核，基于 1.0.0）— 文件系统 6,235 行 + 安装器/格式化

#### 2.2.1 FAT32 驱动 `ocse/fs/fs_fat32.c` — 1,897 行
- 读写完整：`write` / `create` / `mkdir` / `unlink` / `rename` 全部注册
- 与 OCOS 侧 `svc_fs_fat32.c`（1,898 行）**逐行对比仅 61 行差异**，差异全部是 `#include` 改名与 i18n 字符串包装（`l0_tr_`）。二者是同一实现的改名副本。

**合规判定**：**合规**。FAT32 规范实现完整（BPB 解析、簇链、目录项、LFN）。

#### 2.2.2 exFAT 驱动 `ocse/fs/fs_exfat.c` — 1,350 行
- 读写完整：`write` / `create` / `mkdir` / `unlink` / `rename` 全部注册
- **分配位图（Allocation Bitmap，EntryType 0x81）有完整维护**（`fs_exfat_bitmap_load` / `_set` / `_writeback`），注释明确指出「跳过它会导致盘上位图漂移」——这是 exFAT 规范的核心要求，说明实现者对规范有真实理解
- 目录项集合校验和（`set_checksum`）有处理

**合规判定**：**合规**，属于「已有且质量较高」的部分。

#### 2.2.3 ext4 驱动 `ocse/fs/fs_ext4.c` — 805 行
- **只读**。文件头声明 "READ-ONLY"
- 支持 extent tree 与 legacy indirect 两种块映射
- 目录项为 linked-list 格式（rec_len / name_len / file_type）
- 支持 64 位块组描述符

**缺失**：写能力（由独立模块补齐，见下）。

#### 2.2.4 ext4 写路径 `ocse/ocse_ext4w.c` — 1,184 行
- 在**同一套盘上结构**上实现变更操作：`write` / `create` / `mkdir` / `rmdir` / `unlink` / `rename`
- 盘上profile：4 KiB 块、**无日志**、extent tree（depth 1）、32 字节组描述符
- 分配策略：确定性 first-fit，便于安装可复现
- 明确声明的范围限制：legacy indirect inode 不可写；depth-1 leaf 满时明确报错；目录 rename 拒绝

**合规判定**：写路径**合规但不完整**——它只处理自己 `ocse_mkfs_ext4()` 创建的卷（无日志、无 64BIT 以外特性），不能挂载修复任意 Linux 产出的 ext4。对本包「OCSE 格式化后装系统」的场景**够用**，对「修复任意 ext4」不够。

#### 2.2.5 格式化 `ocse/ocse_mkfs.c` — 607 行
- `mkfs.fat32` / `mkfs.exfat` / `mkfs.ext4` 三件套
- ext4 是**真实卷**（WP-06b 实现）：4 KiB 块、无日志、组描述符、块位图 + inode 位图、inode 表、根 inode、lost+found，注释声明「可被我们的驱动与 Linux 双方读写」
- FAT32/exFAT 为基线实现
- 格式化后同步 MBR 分区类型字节（FAT32 LBA=0x0C，exFAT=0x07，ext=0x83）

**缺失（本包核心缺口）**：
1. **无 `mkfs.ntfs`**
2. **无 NTFS 驱动**（全库仅 4 处提及 `ntfs` 字样，全部是**探测/分类**代码，无任何读写实现）
3. **安装器硬性拒绝非 FAT32 目标**——`ocse/ocse_inst.c:361`：
   ```c
   ocse_fs_t fs = ocse_disk_probe_fs(dev);
   if (fs != OCSE_FS_FAT32) {
       ocse_out("install: FATAL - '"); ...
       return 3;
   }
   ```
   这意味着**即使格式化成 ext4/exFAT，安装器也直接 FATAL 退出**，「格式化 → 装系统 → 启动」链路当前根本走不通。

#### 2.2.6 NTFS 在 OCSE 中的现状
`ocse/ocse_disk.c` 有 NTFS **识别**能力（引导扇区偏移 0x03 匹配 `"NTFS    "`，MBR 类型 0x07），但仅用于「分类显示」，无任何挂载/读写代码。

---

### 2.3 OCOS（主系统 3.0.0）— 文件系统 7,614 行

#### 2.3.1 FAT32 `svc_fs_fat32.c` — 1,898 行
读写完整。**合规**。

#### 2.3.2 exFAT `svc_fs_exfat.c` — 1,351 行
读写完整，含分配位图维护（`BUG-0059` 修复记录）。**合规**。

#### 2.3.3 ext4 `svc_fs_ext4.c` — 954 行
- **全只读**。`write` / `mkdir` / `rmdir` / `unlink` / `rename` 全部 `return -1;  /* read-only */`
- 特性白名单：`FILETYPE 0x0002 | EXTENTS 0x0040 | 64BIT 0x0080 | FLEX_BG 0x0200`
- **主动拒绝带 RECOVER 标志（0x0004，脏日志）的卷**，注释原文：
  > 「Anything else changes the on-disk layout or needs journal replay / decryption this read-only driver cannot do (... RECOVER 0x0004 = dirty journal ...): refuse the mount with the offending bits.」

**缺失（本包核心缺口）**：
1. 无写能力
2. **无日志恢复（JBD2 replay）**——`s_journal_inum` / `s_journal_dev` 虽已解析进结构体，但从未用于回放

#### 2.3.4 ISO9660 `svc_fs_iso9660.c` — 795 行
只读（`file_ops.write = NULL` 等显式置空）。**合规**（光盘介质本就只读）。

#### 2.3.5 NTFS
**完全不存在**。`ocos/services/fs/` 下无任何 NTFS 文件，根挂载探测表 `FS_ROOT_PROBE_MAX 5` 中也没有 ntfs。

---

### 2.4 OCIRE（独立恢复环境）— 文件系统 1,195 行

#### 2.4.1 `ocire/ocire_fat.c` — 1,195 行
- FAT12：**只读**（设计如此，仅读自身恢复卷的启动内核/黄金镜像/日志）
- FAT32：**读写完整**，含覆写文件、创建文件（含 FAT 链分配）、创建目录、格式化卷（`ocire_fat_format`）
- LFN 支持（含 8.3 校验和验证，坏链回退短名）
- 独立于 OCOS 的 `fs_fat32.c` 实现（WP-01 规则要求）

**合规判定**：FAT 部分**合规**。

**缺失（本包核心缺口）**：
- **无 exFAT**
- **无 ext4**
- **无 NTFS**
- 即：OCIRE 作为「独立恢复环境」目前**只能修 FAT 卷**，而本包要求它「自带完整的 FAT/exFAT/ext4/NTFS 读写驱动」「能成功挂载不同类型的根分区」

---

## 三、配置路径 `/etc` 遗留盘点

### 3.1 现状：`/etc` 在 OCOS 中**已不是假目录**

`ocos/services/fs/src/svc_fs_config_backend.c` 头注释明确记录（`WP-vfs-real-root-and-l1-elf-loading 4.1` 已重构）：

> 「/etc is a directory of the REAL root now, not a separate FAT32 volume mounted over a ramfs fabrication.」

即 `/etc` 是真实根介质上的目录，配置写入真实盘。**这一层已合规**。

### 3.2 但本包要求改成非 `/etc` 路径

配置路径宏定义在 `ocos/kernel/core_lib_config.h:60-61`：

```c
#define OC_CONFIG_PATH        "/etc/opencube.conf"
#define OC_CONFIG_PATH_DIR    "/etc"
```

**引用面统计**：`OC_CONFIG_PATH` / `OC_CONFIG_FILE_MAX` 共 **50 处**引用，分布在：
- `ocos/kernel/core_lib_config.c` / `.h`（定义与核心读写）
- `ocos/services/fs/src/svc_fs_config_backend.c`（存储后端）
- `ocos/services/selfhost/src/svc_selfhost_cmds_config.c`（`config` 命令）
- `ocse/kernel/lib/lib_config.c` / `.h`（OCSE 侧独立实现）

此外还有大量**裸字符串** `/etc/...` 直接硬编码（非走宏）：

| 路径 | 位置 | 性质 |
|---|---|---|
| `/etc/opencube.conf` | `core_lib_config.h`、i18n 文案多处 | 本包要改的**主目标** |
| `/etc/lang` | `ocos/kernel/core_i18n_lang.c:41` | 语言文件目录 |
| `/etc/firmware/*.bin` | `drv_net_rtlwifi.c:318`、`drv_net_iwlwifi.c:285`、`drv_net_brcm.c:159-160,299`、`drv_net_ath.c:506,619` | 网卡固件 |
| `/etc/ssh_host_key` | `svc_net_sshd.c:78` | SSH 主机密钥 |
| `/etc/ssh_authorized_keys` | `svc_net_sshd.c:79` | SSH 授权密钥 |
| `/etc/ssh_client_key` | `svc_net_ssh.c:1237,1250` | SSH 客户端密钥 |
| `/etc/ssh_known_hosts` | `svc_net_ssh.c:619,697` | SSH 已知主机 |

**判定**：`/etc` 作为「假目录」的**机制性遗留已不存在**（VFS 真实化已完成），但**路径本身**仍需按本包要求迁移，且存在大量散落的裸字符串引用，必须统一收敛到单一宏定义，否则迁移会漏。

---

## 四、缺口汇总（本包待办清单）

### 4.1 必须新增（本包核心，亲自操刀）
| # | 缺口 | 落点 |
|---|---|---|
| G1 | NTFS 驱动（读+写） | OCSE / OCOS / OCIRE 三处 |
| G2 | `mkfs.ntfs` 格式化 | OCSE |
| G3 | OCSE 安装器支持非 FAT32 根分区 | `ocse/ocse_inst.c:361` |
| G4 | OCOS ext4 写能力 | `svc_fs_ext4.c`（5 个 stub） |
| G5 | OCOS ext4 JBD2 日志恢复 | `svc_fs_ext4.c` |
| G6 | OCIRE exFAT 驱动 | `ocire/` |
| G7 | OCIRE ext4 驱动 | `ocire/` |
| G8 | OCIRE NTFS 驱动 | `ocire/` |
| G9 | 配置路径迁移（`/etc` → 真实路径） | 50 处宏引用 + 8 类裸字符串 |
| G10 | 通用 FS 挂载/操作接口 + 格式化接口 | 跨组件统一 API |

### 4.2 严禁改写（已有且合规）
- `ocbl/common/ocbl_fs.c` — OCBL FAT 只读（契约要求）
- `ocos/services/fs/src/svc_fs_fat32.c` / `ocse/fs/fs_fat32.c` — FAT32 读写
- `ocos/services/fs/src/svc_fs_exfat.c` / `ocse/fs/fs_exfat.c` — exFAT 读写（含分配位图）
- `ocos/services/fs/src/svc_fs_iso9660.c` — ISO9660 只读
- `ocire/ocire_fat.c` — OCIRE FAT12/32
- `ocse/ocse_mkfs.c` 的 fat32/exfat/ext4 三条路径
- `ocse/ocse_ext4w.c` — OCSE ext4 写路径（够用，只需压测）
- `ocse/fs/fs_ext4.c` — OCSE ext4 只读驱动

---

## 五、盘点方法学声明

1. 本报告**全部结论来自对源码的实际阅读**，未使用推测。
2. 行数为 `wc -l` 实测值，非估算。
3. 「合规」判定依据为：是否按对应官方规范实现了该文件系统的核心盘上结构（BPB/FAT/目录项、exFAT 位图与目录项集、ext4 超级块/组描述符/inode/extent）。
4. 官方规范的逐条查证见同目录《官方规范查证记录》（`manual-ext4-exfat.md`、`manual-ntfs-ecma119.md`）。
5. 未进行任何代码修改即出具本报告——盘点先于实现。
