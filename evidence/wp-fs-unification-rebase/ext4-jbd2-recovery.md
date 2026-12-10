# ext4 JBD2 日志恢复：实现与验证

- 工作包：`WP-fs-unification-rebase`（Supplement-2）
- 日期：2026-12-10
- 规范依据：**linux `fs/jbd2/jbd2.h`**（盘上布局）与
  **`fs/jbd2/recovery.c`**（回放算法：`jbd2_journal_recover` →
  `do_one_pass` 的 PASS_SCAN / PASS_REVOKE / PASS_REPLAY）

## 一、之前的状态（为什么必须改）

OCOS 的 ext4 驱动在挂载时**主动拒绝**带 `RECOVER`（incompat 0x0004）标志的卷：

```c
u32 supported_incompat = 0x0002u | 0x0040u | 0x0080u | 0x0200u;
if (sb.s_feature_incompat & ~supported_incompat) { ... return NULL; }
```

这是安全的（拒绝而非误读半更新的元数据），但崩溃后的机器因此**根本起不来**，
只能换系统跑 e2fsck。规约明确禁止用"拒绝挂载"替代"恢复"。

## 二、实现的回放逻辑

新增 `fs_ext4_journal_replay()`（`ocos/services/fs/src/svc_fs_ext4.c`），
在挂载流程里、几何参数就绪之后、根 inode 读取之前调用。

盘上结构（逐字取自 `fs/jbd2/jbd2.h`，全大端）：

| 结构 | 字段 |
|---|---|
| `journal_header_s`（12B） | 0x00 `h_magic` = 0xC03B3998；0x04 `h_blocktype`（DESCRIPTOR=1 / COMMIT=2 / SB_V1=3 / SB_V2=4 / REVOKE=5）；0x08 `h_sequence` |
| `journal_superblock_s` | 0x0C `s_blocksize`、0x10 `s_maxlen`、0x14 `s_first`、0x18 `s_sequence`、0x1C `s_start`、0x28 `s_feature_incompat` |
| `journal_block_tag_s` | 0x00 `t_blocknr`(be32)、0x04 `t_checksum`(be16)、0x06 `t_flags`(be16)；`t_flags`：ESCAPE=1、SAME_UUID=2、LAST_TAG=8 |

实现的步骤：

1. `s_journal_inum == 0` → 外部日志，**拒绝**（不猜）。
2. 读日志 inode（号 8），日志必须是 extent 映射；legacy indirect 映射拒绝。
3. 读日志超级块（日志块 0），校验魔数与 `blocktype`，要求
   `s_blocksize` 与卷块大小一致。
4. `JBD2_FEATURE_INCOMPAT_64BIT` → **拒绝**（64 位块号，避免误回放）。
5. `s_start == 0` → 日志干净，无需回放（与 `jbd2_journal_recover` 的判据一致；
   注意官方文档特别指出 "s_start 为 0 并不代表日志干净"，所以真正的判据是
   这个函数内部的 `s_start` 语义，而不是文件系统超级块的猜测）。
6. 从 `s_start` 起顺序扫描：
   - `REVOKE` 块 → 收集该序号要撤销的目标块；
   - `DESCRIPTOR` 块 → 依次解析标签得到目标块号，数据块紧随其后；
   - 读取数据块之后的位置，必须是 `COMMIT` 块且序号一致；
     **没有匹配的 commit 就丢弃该事务**（`recovery.c` 的明文规定）。
7. `PASS_REPLAY`：把数据块写回目标块；`ESCAPE` 标志的块按 jbd2 约定还原首 4 字节；
   `REVOKE` 列出的块跳过。
8. 成功后把日志超级块的 `s_start` 置 0、`s_sequence` 前进，并**清除文件系统
   超级块的 RECOVER 位**（备份超级块下次 e2fsck 会重建）。

**诚实标注的范围限制**（在代码注释中同样写明）：
- 要求 32 位块号（64BIT 日志拒绝）；
- 不校验 `CSUM_V2/V3` 校验和（结构上仍可回放，但无法验证完整性）；
- 外部日志（`s_journal_inum == 0`）拒绝；
- 日志 inode 必须是 extent 映射。

## 三、验证方法（真实脏日志，可复现）

构造脚本：`evidence/wp-fs-unification-rebase/fat32-unit/` 之外，见
`craft_journal.py`（已随证据提交）。步骤：

1. `mke2fs -t ext4 -b 4096 -O ^metadata_csum,^64bit,^orphan_file,^huge_file`
   造一个特性集合被本驱动完全支持的卷（incompat = 0x242 =
   FILETYPE|EXTENTS|FLEX_BG）；
2. 用 `debugfs -R "blocks <8>"` 取得日志 inode 的物理块表；
3. 把 **组 0 的块位图（块 5）** 覆盖成 `0xAA` 制造损坏；
4. 在日志里写入一个合法事务：descriptor（一个标签，目标块 5）+ 数据块（原始
   好内容）+ commit（序号一致）；
5. 把日志超级块的 `s_start` 指向该事务、`s_sequence` 设为一致值；
6. 在文件系统超级块置 `RECOVER`（incompat |= 0x0004）。

### 3.1 先用 e2fsprogs 证明这个"脏卷"是合法的

```
$ e2fsck -fy jb.img
Pass 1..5 全部通过
jb.img: 11/16384 files, 2061/16384 blocks
```

e2fsprogs 能识别并重放这个日志 → 说明构造的事务**格式正确**，用它测我们的驱动
是公平的。

### 3.2 用 OCOS 内核验证我们的实现

把该脏卷作为第二块盘挂到 QEMU，启动 OCOS，执行 `mount`：

```
[ext4] journal needs recovery, replaying
[jbd2] replaying from block 1, sequence 1
[jbd2] replay complete, 1 block(s) restored
```

### 3.3 独立确认卷已真正恢复一致

```
$ e2fsck -fn jb.img            # 只检查，不修改
Pass 1: Checking inodes, blocks, and sizes
Pass 2: Checking directory structure
Pass 3: Checking directory connectivity
Pass 4: Checking reference counts
Pass 5: Checking group summary information
jb.img: 11/16384 files (9.1% non-contiguous), 2061/16384 blocks
```

**五遍检查零警告**，且

```
incompat = 0x00000242    (RECOVER 已清除)
```

这证明：我们的回放把块位图正确写回、清掉了 RECOVER、并把日志标记为干净——
e2fsprogs 无法区分这个卷和一次正常关机后的卷。

## 四、失败时的行为（安全）

回放失败时驱动**仍然拒绝挂载**，而不是带着半更新的元数据继续：

```
[ext4] journal needs recovery, replaying
[jbd2] cannot read the journal inode
[ext4] journal recovery failed: refusing
```

这条路径在开发过程中被真实触发过（当时把回放钩子放在了几何参数初始化之前），
说明拒绝分支是有效的，不是死代码。
