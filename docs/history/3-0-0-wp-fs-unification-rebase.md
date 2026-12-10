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

## 追加攻坚（Supplement-2）：三项必做项的完成情况

补充规约点名的三件事，逐项说明结果：

### 1. 整机装盘启动闭环 —— 完成

此前装盘在解压第 8 个 L1 应用时失败。根因**不是** NTFS，而是 FAT32 目录：

- **目录簇扩展违反了 FAT 规范**（规范 v1.03 第 23–24 页 `DIR_Name[0]` 一节）：
  「`0x00` 表示该条目空闲，**且其后所有条目也空闲**」。目录扩展由「找不到
  num_lfn+1 个连续空闲槽」触发，可能留下尾部的 `0x00`；任何符合规范的读取者
  遇到它就认为目录结束，于是刚追加的簇里写的东西全部不可见——目录只报 7 个
  文件，实际写了 50 个。修复：扩展前把旧簇中的 `0x00` 改写为 `0xE5`
  （`fs_fat32_dir_seal_tail`）。
- **`mkdir` 从不写 `.` 与 `..`**（规范第 24–25 页要求每个非根目录的前两个
  32 字节槽必须放置这两个特殊条目）。缺失时 Linux 显示 `d?????????`，内容完全
  不可读——即使 302 个文件确实在盘上。
- 另外修复了 `ocse_main.c` / `ocse_inst.c` 各一处**复用同一个 `fs_vfs_stat_t`**
  连续 stat 两个文件再打印的缺陷：日志永远把 `OCBLMBR.BIN` 的 45056 字节当成
  tar 的大小显示，掩盖了真实问题。

修复后：**305 个条目全部解压成功**，系统分区 `/l1apps` 有 **302 个程序**；
重启后 OCBL → OCOS 挂载真实根、`L1 apps: 302 program(s) on disk at /l1apps`、
进入 `ush>` 并可用。

路由 B 的根卷选择改为标准引导契约：安装器写 `/boot/ocos-root.txt` 指名系统卷，
OCBL 读取（仍只读 FAT）后以 `ocos.root=<device>` 传入内核命令行，OCOS 据此挂载。
因为在没有任何挂载之前无法「探测」其他卷，而 `/` 一旦挂上就不能替换。

### 2. ext4 JBD2 日志恢复 —— 完成

按 `fs/jbd2/recovery.c` 与 `fs/jbd2/jbd2.h` 实现 `fs_ext4_journal_replay()`：
从 `s_start` 扫描 descriptor 块、解析块标签、**必须有匹配的 commit 才认该事务**
（`recovery.c` 明文规定没有 commit 的事务在回放时丢弃）、处理 REVOKE 与
ESCAPE 块、把数据块写回目标位置，最后把日志标记干净并清除超级块的 RECOVER 位。

验证用**真实脏日志**：手工在日志里构造一个合法事务（descriptor + 数据 + commit），
把超级块置 RECOVER，并事先把组 0 的块位图覆盖成 `0xAA`。先用 e2fsprogs 证明
这个脏卷合法（`e2fsck -fy` 能识别并重放），再用 OCOS 内核验证我们的实现：

```
[ext4] journal needs recovery, replaying
[jbd2] replaying from block 1, sequence 1
[jbd2] replay complete, 1 block(s) restored
```

之后 `e2fsck -fn` **五遍全通过、零警告**，RECOVER 位已清除——e2fsprogs 无法区分
这个卷和一次正常关机后的卷。

### 3. OCIRE 的 ext4 / exFAT 驱动 —— 完成

没有另写两份驱动，而是新增 `ocire/shim/` 把 OCOS 的原语名映射到 OCIRE，
然后**原样 `#include`** `svc_fs_exfat.c`、`svc_fs_ext4.c`、`svc_fs_ext4w.c`，
只实现驱动真正引用的三个 VFS 入口。ext4 因此连 JBD2 回放一起带进恢复环境。
新增 `ext4check <n>` / `exfatcheck <n>` 命令（挂载 → 列目录 → 创建 → 写入 →
重挂载确认落盘 → 读回比对）。

过程中查出并修复了共享 exFAT 驱动的**三个真实缺陷**（全部对照 Microsoft exFAT
File System Specification 原文判定，不凭记忆）：

| 缺陷 | 规范依据 | 实测盘上值 vs 规范算法 |
|---|---|---|
| NameHash 高字节加错（加的是字节交换而非 `ch>>8`） | 7.6.4 + Figure 4（对 UTF-16LE 的**字节**迭代） | `0x41cc` vs `0xa2d7` |
| SetChecksum 从未计算 | 6.3.3（覆盖整个条目组，跳过自身两字节） | `0x0000` vs `0x354c` |
| 更新 stream 条目后未重算 SetChecksum | 同上 | `0x354c` vs `0x75ac` |

第一个缺陷的直接后果就是「驱动找不到自己刚写的文件」：`create` 每次都当新文件，
目录里堆出 5 份同名条目。

验证：ext4 用 `debugfs` 读回 `ocire-wrote-this` 且 `e2fsck -fn` 五遍通过；
exFAT 按规范算法独立解析盘上字节，NameHash `a2d7==a2d7`、SetChecksum
`75ac==75ac`、内容 `ocire-wrote-this`。

---

## 已知未完成

诚实列出，不掩饰：

- **NTFS 的 `$LogFile` 回放仍未实现**：脏的 NTFS 卷拒绝挂载（安全，但不是恢复）。
- **NTFS B+ 树节点分裂未实现**：INDX 块满时返回明确错误，不假成功。
- **JBD2 回放的范围限制**：只支持 32 位块号（64BIT 日志拒绝）、不校验
  `CSUM_V2/V3`、外部日志拒绝、日志 inode 必须是 extent 映射。
- 移植的 ext4 写路径只处理自己格式化的卷，不能修复任意 Linux 产出的 ext4。
- OCIRE 的 ATA 层只驱动传统 IDE 端口，因此测试盘必须以 `if=ide` 挂载。
- 全部验证在 QEMU 下完成，**未上真机**。
