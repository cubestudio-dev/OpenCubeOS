# 3.0.0-WP-fs-unification-rebase

**发布日期**：2026-12-10
**工作包**：WP-fs-unification-rebase
**主题**：跨组件文件系统契约 — 一份 NTFS 三个内核、OCOS 的 ext4 写与完整格式化、配置真实落盘

---

## 这一版做了什么

上一版打通了 NVMe 的物理通道，但四个组件（OCBL、OCSE、OCOS、OCIRE）在文件系统上各说各话：OCSE 装不了非 FAT32 的根分区，OCOS 的 ext4 只能读、NTFS 根本不存在，OCIRE 只会修 FAT，配置还挂在 `/etc`。这一版把文件系统这件事**收成一份契约**。

### 1. 一份 NTFS 实现，编进三个内核

三个内核互不兼容：OCSE 是老 1.0.0 代码树，OCOS 是 3.0.0，OCIRE 是完全独立的恢复内核，谁都不能 include 谁的目录。

所以 NTFS 核心写成**与宿主解耦**的形式（`include/oc_fs_ntfs_core.c`，约 5000 行）：它通过注入的四个回调（读、写、分配、释放）跟宿主打交道，不依赖任何一个内核的块设备层。三个内核各自只写一个薄适配层：

| 内核 | 适配方式 | 规模 |
|---|---|---|
| OCSE 1.0.0 | VFS 驱动 + `mkfs.ntfs` 命令 | `ocse/fs/fs_ntfs.c` |
| OCOS 3.0.0 | VFS 驱动 + 根挂载探测 | `ocos/services/fs/src/svc_fs_ntfs.c` |
| OCIRE 独立内核 | 无 VFS、**无堆**（静态 arena） | `ocire/ocire_ntfs.c` |

核心里修一个 bug，三个内核同时修好——这才是「契约」，而不是三份会各自漂移的副本。

### 2. 真正的 mkfs.ntfs

不是占位。产出的卷包含：

- 引导扇区 + 备份引导扇区
- `$MFT` 与其余 11 个系统元文件
- `$UpCase`：从 973 条非恒等映射**重建**出完整的 65536 项大小写表
- `$AttrDef`：微软规范的 16 条属性定义
- `$Secure`：默认安全描述符按规范要求在偏移 0 和 0x40000 **各存一份**
- `$LogFile`：与 mkntfs 一致的全 0xFF 空白日志
- 根目录 `$I30` 索引放在 `$INDEX_ALLOCATION`，且**按排序规则**插入

### 3. OCOS 的 ext4：从只读到读写，从假格式化到真格式化

两个真实缺陷：

**格式化器不是格式化器。** 它只写 512 字节超级块，自己的输出就承认「minimal — superblock only」，而且字段值与 OCOS 自己的读取器冲突——刚格完的卷本内核都挂不上（`group size too large`）。

**驱动全只读。** write / mkdir / rmdir / unlink / rename 五个入口全是 `return -1`。

两者都用 OCSE 已验证的实现移植解决（OCSE 从 WP-06b 起就能产出 Linux 可挂载的 ext4）。为此把 ext4 结构体外置到接口头，让读写两半共用一份定义——两份副本正是漂移的起点。

### 4. 配置离开 `/etc`

配置从 `/etc/opencube.conf` 迁到 **`/config/opencube.conf`**。`/etc` 是 Unix 移植软件的地盘，放 Open Cube 自己的配置文件语义混乱。

关键发现：所有配置读写都经过 `OC_CONFIG_PATH` 一个宏，所以迁移的核心是改两处定义，而不是散落的 50 个调用点。老系统升级时自动把旧配置迁过去，不会看起来「设置丢了」。

### 5. OCSE 装盘不再限定 FAT32

`ocse_inst.c` 原本硬性拒绝一切非 FAT32 目标。这条限制的来源是「引导器只认 FAT」——但路线 B 已经把 `/boot` 放在独立的 FAT32 卷上了，系统卷只需要 OCSE 写得进、OCOS/OCIRE 读得出。改为能力测试：FAT32 / exFAT / ext4 / NTFS 都接受。

---

## 实测证据：四个独立读取者给出同一答案

同一个 NTFS 卷，由 OCSE 创建并写入 `written-by-ocse-ntfs`：

| 读取者 | 结果 |
|---|---|
| **OCSE** 内核内 | 写入 21 字节，`cat` 读回一致；umount 后重挂仍持久 |
| **OCOS** 内核 | 挂载为**真实根**（`root: / is a real ntfs medium`），`cat /hello.txt` 一致 |
| **OCIRE** 恢复内核 | `ntfscheck` 列出元数据集，读到文件内容一致 |
| **Linux ntfs-3g** | `ntfsfix` 全部检查 OK，`$MFT` 与 `$MFTMirr` 四条记录全 MATCH，`cat` 一致 |

四个读取者、三种内核架构、一个 Linux 驱动，读出完全相同的字节。这不是私有格式，是标准 NTFS 3.1。

ext4 侧同样对 Linux 验证：

```
$ e2fsck -fn ocOS 格式化的卷
Pass 1..5 全部通过，无任何 "Fix?" 提示
$ mount -o loop,ro && cat note.txt
ocwrote-this-ext4
```

---

## 只有真跑才会发现的缺陷

移植和实现过程中，用户态单元测试从未暴露以下问题，全部是「格式化一块盘、挂上去、让 Linux 工具检查」之后才出现的：

| 缺陷 | 后果 |
|---|---|
| 稀疏 run 污染累积 LCN 游标 | 任何含空洞的文件解码全错 |
| USA 偏移硬编码 48（FILE 头大小） | **所有非空目录无法读取**（INDX 头只有 40 字节） |
| `$INDEX_ROOT` 重建丢失 `$I30` 名字 | 目录创建瞬间即不可读 |
| 索引项未排序 | ntfs-3g 二分查找全部失败 |
| `bytes_per_sector == 0` 当除数 | 首次读引导扇区即 **#DE 除零 Panic** |
| VFS 节点 `mode = 0`、`fs_type = NULL` | 所有写入在到达驱动前被拒 |
| `$MFTMirr` 未随 `$MFT` 同步 | ntfs-3g 拒绝挂载 |
| MBR 类型把 NTFS 标成 ext (0x83) | 分区自称 Linux 文件系统 |
| `lost+found` 的 `..` 按 12 字节写 | e2fsck 报「directory corrupted」并直接 abort |
| 组描述符目录计数少算 lost+found | e2fsck 报「Directories count wrong」 |

---

## 已知未完成

诚实列出，不掩饰：

- **ext4 日志恢复（JBD2 replay）未实现**。驱动仍在挂载时拒绝带 `RECOVER` 标志的卷——这是安全的（拒绝而非误读），但不是要求中的「日志恢复」。官方规范没有成文恢复步骤，权威依据是内核 `fs/jbd2/recovery.c`，实现需三遍扫描 + 校验 + revoke 处理。
- **OCIRE 尚无 ext4 与 exFAT 驱动**，目前只支持 FAT 与 NTFS。
- **B+ 树节点分裂未实现**：INDX 块满时返回明确错误，不假成功。
- **`$LogFile` 回放未实现**：脏卷拒绝挂载。
- 移植的 ext4 写路径只处理自己格式化的卷，不能修复任意 Linux 产出的 ext4。
- 全部验证在 QEMU 下完成，**未上真机**。
