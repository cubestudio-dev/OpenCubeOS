# ext4 / exFAT 官方规范查证记录

> 用途：Open Cube OS 文件系统统一层（wp-fs-unification-rebase）的规范依据。
> 方法：**全部结论来自实际下载的官方文档/官方源码**，逐条附原文摘录与来源。
> 查不到的条目一律写"**未查到**"，不做推断性补全。

## 0. 本次查证使用的文档快照（可复现）

| 文档 | URL | 版本/日期 | 本地副本 |
|---|---|---|---|
| ext4 Data Structures and Algorithms（内核官方文档） | https://docs.kernel.org/filesystems/ext4/index.html | Linux **7.4.0-rc6**（页面 "The Linux Kernel 7.4.0-rc6"） | `raw/ext4-*.html` |
| ext4 同上（ext4.wiki.kernel.org 旧版，作为交叉核对） | https://ext4.wiki.kernel.org/index.php/Ext4_Disk_Layout | 页面标题 "Ext4 Disk Layout"（无版本号） | `raw/ext4-wiki-layout.html` |
| exFAT File System Specification（Microsoft Learn 官方） | https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification | exFAT **Revision 1.00 Basic Specification**，第七版 26-Aug-2019，页面 Last updated 2025-07-10 | `raw/exfat-spec.html` |
| jbd2 恢复实现（内核源码，用于"官方算法步骤"） | https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/jbd2/recovery.c | 同 7.4.0-rc6 树 | `raw/recovery.c` |

抽取方式：`html → 去脚本/样式 → 表格单元格以 `|` 结尾 → 文本`（脚本见 `raw/totxt.py`、`raw/tables.py`）。
**下文"来源"中的 `L<数字>` 指该 URL 页面经上述方式抽取后的纯文本行号**，同时给出章节号与锚点，便于任何人在同一 URL 上用同一方式复现定位。表格内容由 `raw/gen_tables.py` 直接从 HTML `<table>` 生成，未手工转录。

> **抽取失真声明（必读）**：exFAT 规范页面在 HTML 中用 `<sup>` 标记指数，纯文本抽取后会"压平"，例如 `2^32 − 11` 会变成 `232- 11`、`2^BytesPerSectorShift` 会变成 `2BytesPerSectorShift`、`2^24 − 2` 会变成 `224- 2`。本记录中的**公式一律按数学原意写成 `2^n` 形式**（这是唯一正确的解读，可通过对照同段落的 `DataLength / (2SectorsPerClusterShift* 2BytesPerSectorShift)` 等上下文确认），但**摘录行内的原始字符保持抽取后的原样**，以便读者用相同方法复现定位。引用原文时如需逐字精确，请回到 HTML 页面（`<sup>` 处）核对。


---

# A. ext4 规范

## A.1 总述与文档结构

### A-01 ext4 官方文档的章节划分（查证范围界定）
**结论**：内核官方 ext4 文档分为 1–4 章：1 About this Book、2 High Level Design、3 Global Structures、4 Dynamic Structures。超级块在 3.1，块组描述符在 3.2，位图在 3.3，inode table 在 3.4，MMP 3.5，**日志（jbd2）在 3.6**，orphan file 3.7；inode 结构在 4.1，`inode.i_block` 内容（含 extent tree）在 4.2，目录项在 4.3，扩展属性在 4.4。
**原文摘录**：
> "3.1. Super Block … 3.2. Block Group Descriptors … 3.3. Block and inode Bitmaps … 3.4. Inode Table … 3.5. Multiple Mount Protection … 3.6. Journal (jbd2) … 3.7. Orphan file … 4.1. Index Nodes … 4.2. The Contents of inode.i_block … 4.3. Directory Entries … 4.4. Extended Attributes"
**来源**：https://docs.kernel.org/filesystems/ext4/index.html — 目录区，L120–L168

---

## A.2 超级块（Superblock）

### A-02 超级块总述
**结论**：超级块记录块数、inode 数、支持的特性、维护信息等。若 `sparse_super` 置位，冗余副本只保存在组号 0 或 3/5/7 的幂的块组；否则所有块组都有副本。超级块校验和覆盖包含 FS UUID 在内的整个超级块结构。
**原文摘录**：
> "The superblock records various information about the enclosing filesystem, such as block counts, inode counts, supported features, maintenance information, and more. / If the sparse_super feature flag is set, redundant copies of the superblock and group descriptors are kept only in the groups whose group number is either 0 or a power of 3, 5, or 7. If the flag is not set, redundant copies are kept in all groups. / The superblock checksum is calculated against the superblock structure, which includes the FS UUID."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block （§3.1）— L110–L120

### A-03 超级块完整偏移表（`struct ext4_super_block`）
**结论**：超级块共 **1024 字节**，起始于卷内偏移 1024。下表由官方 HTML 表格直接生成，`Offset` 列即字段在超级块内的字节偏移：

| Offset | Size | Name | Description |
|---|---|---|---|
| 0x0 | __le32 | s_inodes_count | Total inode count. |
| 0x4 | __le32 | s_blocks_count_lo | Total block count. |
| 0x8 | __le32 | s_r_blocks_count_lo | This number of blocks can only be allocated by the super-user. |
| 0xC | __le32 | s_free_blocks_count_lo | Free block count. |
| 0x10 | __le32 | s_free_inodes_count | Free inode count. |
| 0x14 | __le32 | s_first_data_block | First data block. This must be at least 1 for 1k-block filesystems and is typically 0 for all other block sizes. |
| 0x18 | __le32 | s_log_block_size | Block size is 2 ^ (10 + s_log_block_size). |
| 0x1C | __le32 | s_log_cluster_size | Cluster size is 2 ^ (10 + s_log_cluster_size) blocks if bigalloc is enabled. Otherwise s_log_cluster_size must equal s_log_block_size. |
| 0x20 | __le32 | s_blocks_per_group | Blocks per group. |
| 0x24 | __le32 | s_clusters_per_group | Clusters per group, if bigalloc is enabled. Otherwise s_clusters_per_group must equal s_blocks_per_group. |
| 0x28 | __le32 | s_inodes_per_group | Inodes per group. |
| 0x2C | __le32 | s_mtime | Mount time, in seconds since the epoch. |
| 0x30 | __le32 | s_wtime | Write time, in seconds since the epoch. |
| 0x34 | __le16 | s_mnt_count | Number of mounts since the last fsck. |
| 0x36 | __le16 | s_max_mnt_count | Number of mounts beyond which a fsck is needed. |
| 0x38 | __le16 | s_magic | Magic signature, 0xEF53 |
| 0x3A | __le16 | s_state | File system state. See super_state for more info. |
| 0x3C | __le16 | s_errors | Behaviour when detecting errors. See super_errors for more info. |
| 0x3E | __le16 | s_minor_rev_level | Minor revision level. |
| 0x40 | __le32 | s_lastcheck | Time of last check, in seconds since the epoch. |
| 0x44 | __le32 | s_checkinterval | Maximum time between checks, in seconds. |
| 0x48 | __le32 | s_creator_os | Creator OS. See the table super_creator for more info. |
| 0x4C | __le32 | s_rev_level | Revision level. See the table super_revision for more info. |
| 0x50 | __le16 | s_def_resuid | Default uid for reserved blocks. |
| 0x52 | __le16 | s_def_resgid | Default gid for reserved blocks. |
| 0x54 | __le32 | s_first_ino | First non-reserved inode. |
| 0x58 | __le16 | s_inode_size | Size of inode structure, in bytes. |
| 0x5A | __le16 | s_block_group_nr | Block group # of this superblock. |
| 0x5C | __le32 | s_feature_compat | Compatible feature set flags. Kernel can still read/write this fs even if it doesn’t understand a flag; fsck should not do that. |
| 0x60 | __le32 | s_feature_incompat | Incompatible feature set. If the kernel or fsck doesn’t understand one of these bits, it should stop. |
| 0x64 | __le32 | s_feature_ro_compat | Readonly-compatible feature set. If the kernel doesn’t understand one of these bits, it can still mount read-only. |
| 0x68 | __u8 | s_uuid[16] | 128-bit UUID for volume. |
| 0x78 | char | s_volume_name[16] | Volume label. |
| 0x88 | char | s_last_mounted[64] | Directory where filesystem was last mounted. |
| 0xC8 | __le32 | s_algorithm_usage_bitmap | For compression (Not used in e2fsprogs/Linux) |
| 0xCC | __u8 | s_prealloc_blocks | #. of blocks to try to preallocate for ... files? (Not used in e2fsprogs/Linux) |
| 0xCD | __u8 | s_prealloc_dir_blocks | #. of blocks to preallocate for directories. (Not used in e2fsprogs/Linux) |
| 0xCE | __le16 | s_reserved_gdt_blocks | Number of reserved GDT entries for future filesystem expansion. |
| 0xD0 | __u8 | s_journal_uuid[16] | UUID of journal superblock |
| 0xE0 | __le32 | s_journal_inum | inode number of journal file. |
| 0xE4 | __le32 | s_journal_dev | Device number of journal file, if the external journal feature flag is set. |
| 0xE8 | __le32 | s_last_orphan | Start of list of orphaned inodes to delete. |
| 0xEC | __le32 | s_hash_seed[4] | HTREE hash seed. |
| 0xFC | __u8 | s_def_hash_version | Default hash algorithm to use for directory hashes. |
| 0xFD | __u8 | s_jnl_backup_type | If this value is 0 or EXT3_JNL_BACKUP_BLOCKS (1), then the s_jnl_blocks field contains a duplicate copy of the inode’s i_block[] array and i_size. |
| 0xFE | __le16 | s_desc_size | Size of group descriptors, in bytes, if the 64bit incompat feature flag is set. |
| 0x100 | __le32 | s_default_mount_opts | Default mount options. |
| 0x104 | __le32 | s_first_meta_bg | First metablock block group, if the meta_bg feature is enabled. |
| 0x108 | __le32 | s_mkfs_time | When the filesystem was created, in seconds since the epoch. |
| 0x10C | __le32 | s_jnl_blocks[17] | Backup copy of the journal inode’s i_block[] array in the first 15 elements and i_size_high and i_size in the 16th and 17th elements, respectively. |
| 0x150 | __le32 | s_blocks_count_hi | High 32-bits of the block count. |
| 0x154 | __le32 | s_r_blocks_count_hi | High 32-bits of the reserved block count. |
| 0x158 | __le32 | s_free_blocks_count_hi | High 32-bits of the free block count. |
| 0x15C | __le16 | s_min_extra_isize | All inodes have at least # bytes. |
| 0x15E | __le16 | s_want_extra_isize | New inodes should reserve # bytes. |
| 0x160 | __le32 | s_flags | Miscellaneous flags. |
| 0x164 | __le16 | s_raid_stride | RAID stride. |
| 0x166 | __le16 | s_mmp_interval | #. seconds to wait in multi-mount prevention (MMP) checking. |
| 0x168 | __le64 | s_mmp_block | Block # for multi-mount protection data. |
| 0x170 | __le32 | s_raid_stripe_width | RAID stripe width. |
| 0x174 | __u8 | s_log_groups_per_flex | Size of a flexible block group is 2 ^ s_log_groups_per_flex. |
| 0x175 | __u8 | s_checksum_type | Metadata checksum algorithm type. The only valid value is 1 (crc32c). |
| 0x176 | __u8 | s_encryption_level | Versioning level for encryption. |
| 0x177 | __u8 | s_reserved_pad | Padding to next 32bits. |
| 0x178 | __le64 | s_kbytes_written | Number of KiB written to this filesystem over its lifetime. |
| 0x180 | __le32 | s_snapshot_inum | inode number of active snapshot. (Not used in e2fsprogs/Linux.) |
| 0x184 | __le32 | s_snapshot_id | Sequential ID of active snapshot. (Not used in e2fsprogs/Linux.) |
| 0x188 | __le64 | s_snapshot_r_blocks_count | Number of blocks reserved for active snapshot’s future use. (Not used in e2fsprogs/Linux.) |
| 0x190 | __le32 | s_snapshot_list | inode number of the head of the on-disk snapshot list. (Not used in e2fsprogs/Linux.) |
| 0x194 | __le32 | s_error_count | Number of errors seen. |
| 0x198 | __le32 | s_first_error_time | First time an error happened, in seconds since the epoch. |
| 0x19C | __le32 | s_first_error_ino | inode involved in first error. |
| 0x1A0 | __le64 | s_first_error_block | Number of block involved of first error. |
| 0x1A8 | __u8 | s_first_error_func[32] | Name of function where the error happened. |
| 0x1C8 | __le32 | s_first_error_line | Line number where error happened. |
| 0x1CC | __le32 | s_last_error_time | Time of most recent error, in seconds since the epoch. |
| 0x1D0 | __le32 | s_last_error_ino | inode involved in most recent error. |
| 0x1D4 | __le32 | s_last_error_line | Line number where most recent error happened. |
| 0x1D8 | __le64 | s_last_error_block | Number of block involved in most recent error. |
| 0x1E0 | __u8 | s_last_error_func[32] | Name of function where the most recent error happened. |
| 0x200 | __u8 | s_mount_opts[64] | ASCIIZ string of mount options. |
| 0x240 | __le32 | s_usr_quota_inum | Inode number of user quota file. |
| 0x244 | __le32 | s_grp_quota_inum | Inode number of group quota file. |
| 0x248 | __le32 | s_overhead_blocks | Overhead blocks/clusters in fs. (Huh? This field is always zero, which means that the kernel calculates it dynamically.) |
| 0x24C | __le32 | s_backup_bgs[2] | Block groups containing superblock backups (if sparse_super2) |
| 0x254 | __u8 | s_encrypt_algos[4] | Encryption algorithms in use. |
| 0x258 | __u8 | s_encrypt_pw_salt[16] | Salt for the string2key algorithm for encryption. |
| 0x268 | __le32 | s_lpf_ino | Inode number of lost+found |
| 0x26C | __le32 | s_prj_quota_inum | Inode that tracks project quotas. |
| 0x270 | __le32 | s_checksum_seed | Checksum seed used for metadata_csum calculations. This value is crc32c(~0, $orig_fs_uuid). |
| 0x274 | __u8 | s_wtime_hi | Upper 8 bits of the s_wtime field. |
| 0x275 | __u8 | s_mtime_hi | Upper 8 bits of the s_mtime field. |
| 0x276 | __u8 | s_mkfs_time_hi | Upper 8 bits of the s_mkfs_time field. |
| 0x277 | __u8 | s_lastcheck_hi | Upper 8 bits of the s_lastcheck field. |
| 0x278 | __u8 | s_first_error_time_hi | Upper 8 bits of the s_first_error_time field. |
| 0x279 | __u8 | s_last_error_time_hi | Upper 8 bits of the s_last_error_time field. |
| 0x27A | __u8 | s_first_error_errcode | (空) |
| 0x27B | __u8 | s_last_error_errcode | (空) |
| 0x27C | __le16 | s_encoding | Filename charset encoding. |
| 0x27E | __le16 | s_encoding_flags | Filename charset encoding flags. |
| 0x280 | __le32 | s_orphan_file_inum | Orphan file inode number. |
| 0x284 | __le32 | s_reserved[94] | Padding to the end of the block. |
| 0x3FC | __le32 | s_checksum | Superblock checksum. |

**原文摘录**：
> "Total size of the superblock is 1024 bytes."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block （§3.1，表 `struct ext4_super_block`，84 行字段）— 表体 L135–L1001；"Total size" 在 L1453

### A-04 `s_inodes_count`（0x0）
**结论**：文件系统内 inode 总数，`__le32`，偏移 0x0，大小 4 字节。
**原文摘录**：
> "0x0 | __le32 | s_inodes_count | Total inode count."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — §3.1 表首行，L137

### A-05 `s_blocks_count_lo`（0x4）
**结论**：文件系统总块数（低 32 位），`__le32`，偏移 0x4；高 32 位在 `s_blocks_count_hi`（0x150）。64bit 特性下两者拼成 64 位块数。
**原文摘录**：
> "0x4 | __le32 | s_blocks_count_lo | Total block count."
> "0x150 | __le32 | s_blocks_count_hi | High 32-bits of the block count."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — L145（lo）、L570–L574（hi）

### A-06 `s_first_data_block`（0x14）
**结论**：第一个数据块号，`__le32`。**1KiB 块大小时必须 ≥ 1**，其他块大小时通常为 0。其作用是：块组 g 的首块号 = `g * s_blocks_per_group + s_first_data_block`；且 `s_first_data_block` 之前的块全部计入 overhead。内核启动检查还会拒绝 `s_first_data_block==0 && s_log_block_size==0 && cluster_ratio==1` 的几何。
**原文摘录**：
> "0x14 | __le32 | s_first_data_block | First data block. This must be at least 1 for 1k-block filesystems and is typically 0 for all other block sizes."
> （内核源码）"return group_no * (ext4_fsblk_t)EXT4_BLOCKS_PER_GROUP(sb) + le32_to_cpu(EXT4_SB(sb)->s_es->s_first_data_block);"
> （内核源码）"All of the blocks before first_data_block are overhead / overhead = EXT4_B2C(sbi, le32_to_cpu(es->s_first_data_block));"
**来源**：
- https://docs.kernel.org/filesystems/ext4/super.html#super-block — L177
- https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/ext4.h — `ext4_group_first_block_no()`，L2773–L2778
- https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/super.c — `ext4_calculate_overhead()`，L4361–L4363；geometry 检查 L4972–L4979

### A-07 `s_log_block_size`（0x18）
**结论**：块大小 = `2^(10 + s_log_block_size)` 字节。即取值 0→1KiB、1→2KiB、2→4KiB…… 规范只给出这个幂公式，未在同一行给出取值表；块大小范围由 §2.1 给出（1KiB–64KiB）。
**原文摘录**：
> "0x18 | __le32 | s_log_block_size | Block size is 2 ^ (10 + s_log_block_size)."
> "A block is a group of sectors between 1KiB and 64KiB, and the number of sectors must be an integral power of 2."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — L186；块大小范围见 https://docs.kernel.org/filesystems/ext4/blocks.html §2.1 — L110

### A-08 `s_log_cluster_size`（0x1C）
**结论**：簇大小。**仅当启用 bigalloc 时**，簇大小 = `2^(10 + s_log_cluster_size)` 个块；否则必须等于 `s_log_block_size`。组描述符侧对应 `s_clusters_per_group`，bigalloc 未启用时必须等于 `s_blocks_per_group`。
**原文摘录**：
> "0x1C | __le32 | s_log_cluster_size | Cluster size is 2 ^ (10 + s_log_cluster_size) blocks if bigalloc is enabled. Otherwise s_log_cluster_size must equal s_log_block_size."
> "0x24 | __le32 | s_clusters_per_group | Clusters per group, if bigalloc is enabled. Otherwise s_clusters_per_group must equal s_blocks_per_group."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — L194、L211

### A-09 `s_blocks_per_group`（0x20）
**结论**：每块组的块数，`__le32`。位图大小由此决定：一个块组最多 `8 * 块字节数` 个块。官方 §2.1 给出各块大小下的实际上限（1KiB→8192，4KiB→32768，64KiB→524288）。
**原文摘录**：
> "0x20 | __le32 | s_blocks_per_group | Blocks per group."
> "As with most bitmaps, one bit represents the usage status of one data block or inode table entry. This implies a block group size of 8 * number_of_bytes_in_a_logical_block."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — L203；位图语义见 https://docs.kernel.org/filesystems/ext4/bitmaps.html §3.3 — L120

### A-10 `s_inodes_per_group`（0x28）
**结论**：每块组 inode 数，`__le32`。inode 定位公式：`bg = (inode_num - 1) / s_inodes_per_group`，组内索引 `index = (inode_num - 1) % s_inodes_per_group`，字节偏移 `offset = index * s_inode_size`；不存在 inode 0。
**原文摘录**：
> "0x28 | __le32 | s_inodes_per_group | Inodes per group."
> "bg = (inode_num - 1) / sb->s_inodes_per_group. The particular inode can be found within the block group’s inode table at index = (inode_num - 1) % sb->s_inodes_per_group. To get the byte address within the inode table, use offset = index * sb->s_inode_size."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — L220；https://docs.kernel.org/filesystems/ext4/inodes.html#finding-an-inode （§4.1.2）— L842–L850

### A-11 `s_magic`（0x38）
**结论**：魔数 `0xEF53`，`__le16`，偏移 0x38。这是 ext2/3/4 共用的超级块魔数（e2fsprogs 中符号名 `EXT2_SUPER_MAGIC`）。
**原文摘录**：
> "0x38 | __le16 | s_magic | Magic signature, 0xEF53"
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — L260；符号名交叉核对：https://git.kernel.org/pub/scm/fs/ext2/e2fsprogs.git/plain/lib/ext2fs/ext2_fs.h L81–L83 `#define EXT2_SUPER_MAGIC 0xEF53`

### A-12 `s_state`（0x3A）
**结论**：文件系统状态，`__le16`，是下列值的组合：`0x0001` 已干净卸载、`0x0002` 检测到错误、`0x0004` 正在恢复孤儿 inode。
**原文摘录**：
> "The superblock state is some combination of the following: 0x0001 Cleanly umounted / 0x0002 Errors detected / 0x0004 Orphans being recovered"
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-state — L1004–L1016

### A-13 `s_feature_compat`（0x5C）
**结论**：兼容特性集，`__le32`，偏移 0x5C。语义：内核即使不认识某位仍可读写该 fs（fsck 不应如此）。完整取值表见 **A-54**。
**原文摘录**：
> "0x5C | __le32 | s_feature_compat | Compatible feature set flags. Kernel can still read/write this fs even if it doesn’t understand a flag; fsck should not do that. See the super_compat table for more info."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-compat — L375

### A-14 `s_feature_incompat`（0x60）
**结论**：不兼容特性集，`__le32`，偏移 0x60。语义：内核或 fsck 不认识任一位就**必须停止**（拒绝挂载）。完整取值表见 **A-55**。
**原文摘录**：
> "0x60 | __le32 | s_feature_incompat | Incompatible feature set. If the kernel or fsck doesn’t understand one of these bits, it should stop. See the super_incompat table for more info."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-incompat — L385

### A-15 `s_feature_ro_compat`（0x64）
**结论**：只读兼容特性集，`__le32`，偏移 0x64。语义：内核不认识任一位时仍可**只读**挂载。完整取值表见 **A-56**。
**原文摘录**：
> "0x64 | __le32 | s_feature_ro_compat | Readonly-compatible feature set. If the kernel doesn’t understand one of these bits, it can still mount read-only. See the super_rocompat table for more info."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-rocompat — L395

### A-16 `s_desc_size`（0xFE）
**结论**：组描述符大小（字节），`__le16`，偏移 0xFE，**仅当 64bit 不兼容特性置位时有效**。它是解析组描述符表时每条记录跨度的依据，也是判断是否存在 0x20–0x3F 扩展字段的条件（`s_desc_size > 32`）。
**原文摘录**：
> "0xFE | __le16 | s_desc_size | Size of group descriptors, in bytes, if the 64bit incompat feature flag is set."
> "These fields only exist if the 64bit feature is enabled and s_desc_size > 32."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — L529；https://docs.kernel.org/filesystems/ext4/group_descr.html#block-group-descriptors （§3.2）— L259

### A-17 `s_journal_inum`（0xE0）
**结论**：日志文件的 inode 号，`__le32`。**内置日志**时使用；使用**外置日志**时该字段应为 0 且 `s_journal_uuid` 置位。
**原文摘录**：
> "0xE0 | __le32 | s_journal_inum | inode number of journal file."
> "In this case, on the filesystem device, s_journal_inum should be zero and s_journal_uuid should be set."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — L477；https://docs.kernel.org/filesystems/ext4/journal.html#external-journal （§3.6.2）— L185–L186

### A-18 `s_journal_dev`（0xE4）
**结论**：日志文件所在设备号，`__le32`，**仅当外置日志（`INCOMPAT_JOURNAL_DEV`）特性置位时有意义**。
**原文摘录**：
> "0xE4 | __le32 | s_journal_dev | Device number of journal file, if the external journal feature flag is set."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — L485

### A-19 `s_last_orphan`（0xE8）
**结论**：待删除孤儿 inode 链表头，`__le32`。链表中下一个节点存放在前一个 inode 的 `i_dtime` 字段（`dtime` 被复用）；为 0 表示链表结束。**该字段非 0 本身就是需要恢复的信号之一**（见 A-67"何时需要回放"）。
**原文摘录**：
> "0xE8 | __le32 | s_last_orphan | Start of list of orphaned inodes to delete."
> "The superblock field s_last_orphan points to the first inode in the orphan list; dtime is then the number of the next orphaned inode, or zero if there are no more orphans."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — L494；https://docs.kernel.org/filesystems/ext4/inodes.html#inode-timestamps （§4.1.3）— L862–L865

### A-20 `s_checksum`（0x3FC）与 `s_checksum_seed`（0x270）
**结论**：`s_checksum` 在超级块最后 4 字节（0x3FC），覆盖"校验和字段之前的整个超级块"。`s_checksum_seed` 是 metadata_csum 用的种子，其值定义为 `crc32c(~0, $orig_fs_uuid)`，仅在 `INCOMPAT_CSUM_SEED` 置位时被采用。
**原文摘录**：
> "0x3FC | __le32 | s_checksum | Superblock checksum."
> "0x270 | __le32 | s_checksum_seed | Checksum seed used for metadata_csum calculations. This value is crc32c(~0, $orig_fs_uuid)."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — L1000、L899

### A-21 超级块状态/错误策略/创建者/修订版本的取值表
**结论**：`s_state`：0x1 干净卸载、0x2 检出错误、0x4 恢复孤儿；`s_errors`：1 Continue、2 Remount read-only、3 Panic；`s_creator_os`：0 Linux、1 Hurd、2 Masix、3 FreeBSD、4 Lites；`s_rev_level`：0 原始格式、1 v2 动态 inode 大小（`EXT4_DYNAMIC_REV` 指 rev ≥ 1）。
**原文摘录**：
> "The superblock error policy is one of the following: 1 Continue / 2 Remount read-only / 3 Panic"
> "The superblock revision is one of the following: 0 Original format / 1 v2 format w/ dynamic inode sizes … Note that EXT4_DYNAMIC_REV refers to a revision 1 or newer filesystem."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-errors — L1018–L1080

---

## A.3 块组描述符（Group Descriptor）

### A-22 组描述符总述与位置
**结论**：每个块组对应一个描述符；标准布局是每个块组各存一份完整的组描述符表副本，除非 `sparse_super` 置位。**唯一的固定位置结构是超级块和组描述符表**，位图与 inode 表位置由描述符自身记录（可以浮动），flex_bg 正是利用这一点把多个组的位图/inode 表集中到 flex 组的第一个组；meta_bg 则把单个描述符块放到 meta 组的第 1、第 2、最后组的开头。
**原文摘录**：
> "Each block group on the filesystem has one of these descriptors associated with it. … The standard configuration is for each block group to contain a full copy of the block group descriptor table unless the sparse_super feature flag is set."
> "Notice how the group descriptor records the location of both bitmaps and the inode table (i.e. they can float). This means that within a block group, the only data structures with fixed locations are the superblock and the group descriptor table."
**来源**：https://docs.kernel.org/filesystems/ext4/group_descr.html#block-group-descriptors （§3.2）— L110–L125

### A-23 32 字节 vs 64 字节描述符
**结论**：ext2/ext3 及**未启用 64bit 特性**的 ext4 中，组描述符只有 **32 字节**，止于 `bg_checksum`（0x1E，2 字节，即结束于 0x20）。启用 **64bit** 特性后扩展为**至少 64 字节**（实际大小由超级块 `s_desc_size` 记录）。扩展字段（0x20–0x3F）**仅在 `s_desc_size > 32` 时存在**。
**原文摘录**：
> "In ext2, ext3, and ext4 (when the 64bit feature is not enabled), the block group descriptor was only 32 bytes long and therefore ends at bg_checksum. On an ext4 filesystem with the 64bit feature enabled, the block group descriptor expands to at least the 64 bytes described below; the size is stored in the superblock."
**来源**：https://docs.kernel.org/filesystems/ext4/group_descr.html#block-group-descriptors — L131–L136

### A-24 组描述符完整偏移表（含 64bit 扩展字段）
**结论**：`struct ext4_group_desc` 偏移表如下。0x0–0x1F 为 32 字节基线；0x20–0x3F 为 64bit 扩展：

| Offset | Size | Name | Description |
|---|---|---|---|
| 0x0 | __le32 | bg_block_bitmap_lo | Lower 32-bits of location of block bitmap. |
| 0x4 | __le32 | bg_inode_bitmap_lo | Lower 32-bits of location of inode bitmap. |
| 0x8 | __le32 | bg_inode_table_lo | Lower 32-bits of location of inode table. |
| 0xC | __le16 | bg_free_blocks_count_lo | Lower 16-bits of free block count. |
| 0xE | __le16 | bg_free_inodes_count_lo | Lower 16-bits of free inode count. |
| 0x10 | __le16 | bg_used_dirs_count_lo | Lower 16-bits of directory count. |
| 0x12 | __le16 | bg_flags | Block group flags. See the bgflags table below. |
| 0x14 | __le32 | bg_exclude_bitmap_lo | Lower 32-bits of location of snapshot exclusion bitmap. |
| 0x18 | __le16 | bg_block_bitmap_csum_lo | Lower 16-bits of the block bitmap checksum. |
| 0x1A | __le16 | bg_inode_bitmap_csum_lo | Lower 16-bits of the inode bitmap checksum. |
| 0x1C | __le16 | bg_itable_unused_lo | Lower 16-bits of unused inode count. If set, we needn’t scan past the (sb.s_inodes_per_group - gdt.bg_itable_unused) th entry in the inode table for this group. |
| 0x1E | __le16 | bg_checksum | Group descriptor checksum; crc16(sb_uuid+group_num+bg_desc) if the RO_COMPAT_GDT_CSUM feature is set, or crc32c(sb_uuid+group_num+bg_desc) & 0xFFFF if the RO_COMPAT_METADATA_CSUM feature is set. |
| 0x20 | __le32 | bg_block_bitmap_hi | Upper 32-bits of location of block bitmap. |
| 0x24 | __le32 | bg_inode_bitmap_hi | Upper 32-bits of location of inodes bitmap. |
| 0x28 | __le32 | bg_inode_table_hi | Upper 32-bits of location of inodes table. |
| 0x2C | __le16 | bg_free_blocks_count_hi | Upper 16-bits of free block count. |
| 0x2E | __le16 | bg_free_inodes_count_hi | Upper 16-bits of free inode count. |
| 0x30 | __le16 | bg_used_dirs_count_hi | Upper 16-bits of directory count. |
| 0x32 | __le16 | bg_itable_unused_hi | Upper 16-bits of unused inode count. |
| 0x34 | __le32 | bg_exclude_bitmap_hi | Upper 32-bits of location of snapshot exclusion bitmap. |
| 0x38 | __le16 | bg_block_bitmap_csum_hi | Upper 16-bits of the block bitmap checksum. |
| 0x3A | __le16 | bg_inode_bitmap_csum_hi | Upper 16-bits of the inode bitmap checksum. |
| 0x3C | __u32 | bg_reserved | Padding to 64 bytes. |

**原文摘录**：
> "The block group descriptor is laid out in struct ext4_group_desc."
> "These fields only exist if the 64bit feature is enabled and s_desc_size > 32."
**来源**：https://docs.kernel.org/filesystems/ext4/group_descr.html#block-group-descriptors — 表体 L146–L349；分界说明 L259

### A-25 `bg_flags` 块组标志
**结论**：`bg_flags`（0x12，`__le16`）取值：`0x1` inode 表与位图未初始化（`EXT4_BG_INODE_UNINIT`）、`0x2` 块位图未初始化（`EXT4_BG_BLOCK_UNINIT`）、`0x4` inode 表已清零（`EXT4_BG_INODE_ZEROED`）。
**原文摘录**：
> "Block group flags can be any combination of the following: 0x1 inode table and bitmap are not initialized (EXT4_BG_INODE_UNINIT). 0x2 block bitmap is not initialized (EXT4_BG_BLOCK_UNINIT). 0x4 inode table is zeroed (EXT4_BG_INODE_ZEROED)."
**来源**：https://docs.kernel.org/filesystems/ext4/group_descr.html#block-group-descriptors — L351–L362

---

## A.4 Inode 结构

### A-26 inode 表与 inode 定位
**结论**：inode 表是 `struct ext4_inode` 的线性数组，大小足够容纳 `s_inode_size * s_inodes_per_group` 字节。组内 inode 的定位公式见 A-10。**不存在 inode 0**。
**原文摘录**：
> "The inode table is a linear array of struct ext4_inode. The table is sized to have enough blocks to store at least sb.s_inode_size * sb.s_inodes_per_group bytes. … There is no inode 0."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html#index-nodes （§4.1）— L122–L130

### A-27 inode 尺寸与 `i_extra_isize`
**结论**：ext2/ext3 的 inode 固定 **128 字节**（`EXT2_GOOD_OLD_INODE_SIZE`）；ext4 可在格式化时分配更大的 on-disk inode，记录尺寸在 `s_inode_size`。`i_extra_isize` 记录 `struct ext4_inode` 超出 128 字节的实际使用量。默认 inode 记录为 256 字节，截至 2019-08 inode 结构为 160 字节（`i_extra_isize = 32`）。访问 128 字节之后的字段必须先确认落在 `i_extra_isize` 之内。
**原文摘录**：
> "In ext2 and ext3, the inode structure size was fixed at 128 bytes (EXT2_GOOD_OLD_INODE_SIZE) … Starting with ext4, it is possible to allocate a larger on-disk inode at format time … The number of bytes actually used by struct ext4_inode beyond the original 128-byte ext2 inode is recorded in the i_extra_isize field for each inode … By default, ext4 inode records are 256 bytes, and (as of August 2019) the inode structure is 160 bytes (i_extra_isize = 32)."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html#inode-size （§4.1.1）— L822–L841

### A-28 inode 完整偏移表（`struct ext4_inode`）
**结论**：`struct ext4_inode` 偏移表如下（0x0–0x7F 为 ext2 原始 128 字节区，0x80 起为 ext4 扩展区）：

| Offset | Size | Name | Description |
|---|---|---|---|
| 0x0 | __le16 | i_mode | File mode. See the table i_mode below. |
| 0x2 | __le16 | i_uid | Lower 16-bits of Owner UID. |
| 0x4 | __le32 | i_size_lo | Lower 32-bits of size in bytes. |
| 0x8 | __le32 | i_atime | Last access time, in seconds since the epoch. |
| 0xC | __le32 | i_ctime | Last inode change time, in seconds since the epoch. |
| 0x10 | __le32 | i_mtime | Last data modification time, in seconds since the epoch. |
| 0x14 | __le32 | i_dtime | Deletion Time, in seconds since the epoch. |
| 0x18 | __le16 | i_gid | Lower 16-bits of GID. |
| 0x1A | __le16 | i_links_count | Hard link count. |
| 0x1C | __le32 | i_blocks_lo | Lower 32-bits of “block” count. |
| 0x20 | __le32 | i_flags | Inode flags. See the table i_flags below. |
| 0x24 | 4 bytes | i_osd1 | See the table i_osd1 for more details. |
| 0x28 | 60 bytes | i_block[EXT4_N_BLOCKS=15] | Block map or extent tree. See the section “The Contents of inode.i_block”. |
| 0x64 | __le32 | i_generation | File version (for NFS). |
| 0x68 | __le32 | i_file_acl_lo | Lower 32-bits of extended attribute block. |
| 0x6C | __le32 | i_size_high / i_dir_acl | Upper 32-bits of file/directory size. |
| 0x70 | __le32 | i_obso_faddr | (Obsolete) fragment address. |
| 0x74 | 12 bytes | i_osd2 | See the table i_osd2 for more details. |
| 0x80 | __le16 | i_extra_isize | Size of this inode - 128. |
| 0x82 | __le16 | i_checksum_hi | Upper 16-bits of the inode checksum. |
| 0x84 | __le32 | i_ctime_extra | Extra change time bits. This provides sub-second precision. |
| 0x88 | __le32 | i_mtime_extra | Extra modification time bits. This provides sub-second precision. |
| 0x8C | __le32 | i_atime_extra | Extra access time bits. This provides sub-second precision. |
| 0x90 | __le32 | i_crtime | File creation time, in seconds since the epoch. |
| 0x94 | __le32 | i_crtime_extra | Extra file creation time bits. This provides sub-second precision. |
| 0x98 | __le32 | i_version_hi | Upper 32-bits for version number. |
| 0x9C | __le32 | i_projid | Project ID. |

**原文摘录**：
> "The inode table entry is laid out in struct ext4_inode."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html#index-nodes （§4.1）— 表体 L133–L383

### A-29 `i_mode`（0x0）与文件类型
**结论**：`i_mode` 为 `__le16`，是权限位与**互斥**文件类型的组合。类型值：`0x1000` S_IFIFO、`0x2000` S_IFCHR、`0x4000` S_IFDIR、`0x6000` S_IFBLK、`0x8000` S_IFREG、`0xA000` S_IFLNK、`0xC000` S_IFSOCK。权限位：0x1 S_IXOTH、0x2 S_IWOTH、0x4 S_IROTH、0x8 S_IXGRP、0x10 S_IWGRP、0x20 S_IRGRP、0x40 S_IXUSR、0x80 S_IWUSR、0x100 S_IRUSR、0x200 S_ISVTX、0x400 S_ISGID、0x800 S_ISUID。
**原文摘录**：
> "These are mutually-exclusive file types: 0x1000 S_IFIFO (FIFO) / 0x2000 S_IFCHR (Character device) / 0x4000 S_IFDIR (Directory) / 0x6000 S_IFBLK (Block device) / 0x8000 S_IFREG (Regular file) / 0xA000 S_IFLNK (Symbolic link) / 0xC000 S_IFSOCK (Socket)"
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html — L385–L466（i_mode 表）

### A-30 `i_uid`（0x2）与 UID/GID 高位
**结论**：`i_uid` 只存 UID 低 16 位（`__le16`，0x2）；高 16 位存放在 `i_osd2` 的 `l_i_uid_high`（inode 内偏移 0x74+4 = **0x78**，`__le16`）。GID 同理：`i_gid`（0x18）存低 16 位，`l_i_gid_high`（0x74+6 = **0x7A**）存高 16 位。
**原文摘录**：
> "0x2 | __le16 | i_uid | Lower 16-bits of Owner UID."
> "0x4 | __le16 | l_i_uid_high | Upper 16-bits of the Owner UID." / "0x6 | __le16 | l_i_gid_high | Upper 16-bits of the GID."（`osd2` 内部偏移，osd2 起点 0x74）
> "0x18 | __le16 | i_gid | Lower 16-bits of GID."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html — L155–L160（i_uid）、L207（i_gid）、osd2 表 L699–L732

### A-31 `i_size_lo` / `i_size_high`
**结论**：文件大小低 32 位在 `i_size_lo`（0x4，`__le32`），高 32 位在 `i_size_high`（0x6C，`__le32`）；ext2/3 中 0x6C 名为 `i_dir_acl`，通常为 0 且未使用。两者拼成 64 位大小。
**原文摘录**：
> "0x4 | __le32 | i_size_lo | Lower 32-bits of size in bytes."
> "0x6C | __le32 | i_size_high / i_dir_acl | Upper 32-bits of file/directory size. In ext2/3 this field was named i_dir_acl, though it was usually set to zero and never used."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html — L163、L290

### A-32 时间戳 `i_atime` / `i_ctime` / `i_mtime`（及 `dtime`、`crtime`）
**结论**：`i_atime` 0x8、`i_ctime` 0xC、`i_mtime` 0x10、`i_dtime` 0x14，均为 `__le32` 的"epoch 秒"。创建时间 `i_crtime` 在 0x90。四者在低 128 字节内为 32 位有符号整数（2038 年 1 月溢出）；若 inode 尺寸大于 128 且 `i_extra_isize` 覆盖相应 `i_[cma]time_extra`，则 ctime/atime/mtime 扩展为 64 位：**extra 字段低 2 位作 34 位秒扩展，高 30 位作纳秒精度**，可支撑到 2446 年 5 月；`dtime` 未扩展。
**原文摘录**：
> "Four timestamps are recorded in the lower 128 bytes of the inode structure -- inode change time (ctime), access time (atime), data modification time (mtime), and deletion time (dtime). The four fields are 32-bit signed integers that represent seconds since the Unix epoch (1970-01-01 00:00:00 GMT), which means that the fields will overflow in January 2038."
> "…the lower two bits are used to extend the 32-bit seconds field to be 34 bit wide; the upper 30 bits are used to provide nanosecond timestamp accuracy. Therefore, timestamps should not overflow until May 2446. dtime was not widened."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html#inode-timestamps （§4.1.3）— L854–L890

### A-33 `i_links_count`（0x1A）
**结论**：硬链接计数，`__le16`。ext4 通常不允许超过 65000 个硬链接，因此目录中子目录数不超过 64998（子目录的 `..` 与自身的 `.` 各算一个硬链接）。启用 `DIR_NLINK` 特性后，超过 64998 时该字段置 1 表示"链接数未知"。
**原文摘录**：
> "0x1A | __le16 | i_links_count | Hard link count. Normally, ext4 does not permit an inode to have more than 65,000 hard links. This applies to files as well as directories, which means that there cannot be more than 64,998 subdirectories in a directory … With the DIR_NLINK feature enabled, ext4 supports more than 64,998 subdirectories by setting this field to 1 to indicate that the number of hard links is not known."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html — L219–L232

### A-34 `i_blocks_lo`（0x1C）与块计数语义
**结论**：`i_blocks_lo` 为 `__le32`，语义取决于特性：未启用 `huge_file` 时表示 **512 字节块数**；启用 `huge_file` 且 `i_flags` 未置 `EXT4_HUGE_FILE_FL` 时表示 `i_blocks_lo + (i_blocks_hi << 32)` 个 **512 字节块**；启用 `huge_file` 且置了 `EXT4_HUGE_FILE_FL` 时表示 `(i_blocks_lo + i_blocks_hi << 32)` 个**文件系统块**。高 16 位在 `l_i_blocks_high`（0x74+0 = **0x74**）。
**原文摘录**：
> "0x1C | __le32 | i_blocks_lo | Lower 32-bits of “block” count. If the huge_file feature flag is not set on the filesystem, the file consumes i_blocks_lo 512-byte blocks on disk. If huge_file is set and EXT4_HUGE_FILE_FL is NOT set in inode.i_flags, then the file consumes i_blocks_lo + (i_blocks_hi << 32) 512-byte blocks on disk. If huge_file is set and EXT4_HUGE_FILE_FL IS set in inode.i_flags, then this file consumes (i_blocks_lo + i_blocks_hi << 32) filesystem blocks on disk."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html — L233–L247；`l_i_blocks_high` 见 osd2 表 L691–L694

### A-35 `i_flags`（0x20）与 `EXT4_EXTENTS_FL`
**结论**：`i_flags` 为 `__le32`，偏移 0x20。**extent 使用与否由 `0x80000`（`EXT4_EXTENTS_FL`）决定**。其他关键位：`0x8` SYNC、`0x10` IMMUTABLE、`0x20` APPEND、`0x80` NOATIME、`0x800` ENCRYPT、`0x1000` INDEX（htree）、`0x4000` JOURNAL_DATA、`0x20000` TOPDIR、`0x40000` HUGE_FILE、`0x100000` VERITY、`0x200000` EA_INODE、`0x10000000` INLINE_DATA、`0x20000000` PROJINHERIT、`0x40000000` CASEFOLD。
**原文摘录**：
> "0x20000 | Top of directory hierarchy (EXT4_TOPDIR_FL)." / "0x40000 | This is a huge file (EXT4_HUGE_FILE_FL)." / "0x80000 | Inode uses extents (EXT4_EXTENTS_FL)." / "0x10000000 | Inode has inline data (EXT4_INLINE_DATA_FL)."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html#index-nodes — 表体 L469–L590

### A-36 `i_block[15]`（0x28，60 字节）
**结论**：`i_block` 是 60 字节数组（15 个 `__le32`），偏移 0x28，用于 **块映射或 extent 树根节点**（具体含义取决于 inode 类型与 `EXT4_EXTENTS_FL`）。extent 模式下，根节点头 `ext4_extent_header` 占 12 字节，其后可容纳 4 个 12 字节 extent 项（12 + 4×12 = 60），因此**前 4 个 extent 无需额外元数据块**。
**原文摘录**：
> "0x28 | 60 bytes | i_block[EXT4_N_BLOCKS=15] | Block map or extent tree. See the section “The Contents of inode.i_block”."
> "The root node of the extent tree is stored in inode.i_block, which allows for the first four extents to be recorded without the use of extra metadata blocks."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html — L264；https://docs.kernel.org/filesystems/ext4/ifork.html#extent-tree （§4.2.3）— L226–L231

### A-37 `i_generation`（0x64）
**结论**：文件版本号（供 NFS 使用），`__le32`，偏移 0x64。它同时是 inode 校验和、目录块校验和、extent 块校验和的输入之一。
**原文摘录**：
> "0x64 | __le32 | i_generation | File version (for NFS)."
> "The inode checksum is calculated against the FS UUID, the inode number, and the inode structure itself."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html — L272、L130

### A-38 `i_file_acl_lo`（0x68）与 `i_file_acl_high`
**结论**：扩展属性（历史上是 ACL）所在块的块号低 32 位，`__le32`，偏移 0x68；高 16 位在 `l_i_file_acl_high`（0x74+2 = **0x76**，`__le16`）。
**原文摘录**：
> "0x68 | __le32 | i_file_acl_lo | Lower 32-bits of extended attribute block. ACLs are of course one of many possible extended attributes; I think the name of this field is a result of the first use of extended attributes being for ACLs."
> "0x2 | __le16 | l_i_file_acl_high | Upper 16-bits of the extended attribute block (historically, the file ACL location)."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html — L280；osd2 表 L699–L717

### A-39 `i_extra_isize`（0x80）与 `i_checksum_lo`
**结论**：`i_extra_isize`（0x80，`__le16`）= inode 尺寸 − 128，即原始 ext2 inode 之后的扩展字段（含本字段自身）占用的字节数。inode 校验和低 16 位在 `l_i_checksum_lo`（0x74+8 = **0x7C**，`__le16`），高 16 位在 `i_checksum_hi`（0x82）。
**原文摘录**：
> "0x80 | __le16 | i_extra_isize | Size of this inode - 128. Alternately, the size of the extended inode fields beyond the original ext2 inode, including this field."
> "0x8 | __le16 | l_i_checksum_lo | Lower 16-bits of the inode checksum."
> "0x82 | __le16 | i_checksum_hi | Upper 16-bits of the inode checksum."
**来源**：https://docs.kernel.org/filesystems/ext4/inodes.html — L315、L324、osd2 表 L722–L726

---

## A.5 Extent Tree

### A-40 extent 树总述与 depth 语义
**结论**：extent 树每个节点以 `struct ext4_extent_header` 开头。若 `eh_depth > 0` 为**内部节点**，头后是 `eh_entries` 个 `struct ext4_extent_idx`，每个索引项指向下一层的块；若 `eh_depth == 0` 为**叶节点**，头后是 `eh_entries` 个 `struct ext4_extent`，直接指向文件数据块。**根节点存于 `inode.i_block`**。使用 extent 的前提是 inode 置了 `EXT4_EXTENTS_FL`（0x80000）。
**原文摘录**：
> "Extents are arranged as a tree. Each node of the tree begins with a struct ext4_extent_header. If the node is an interior node (eh.eh_depth > 0), the header is followed by eh.eh_entries instances of struct ext4_extent_idx … If the node is a leaf node (eh.eh_depth == 0), then the header is followed by eh.eh_entries instances of struct ext4_extent … The root node of the extent tree is stored in inode.i_block."
> "The inode must have the extents flag (0x80000) flag set for this feature to be in use."
**来源**：https://docs.kernel.org/filesystems/ext4/ifork.html#extent-tree （§4.2.3）— L207–L233

### A-41 `struct ext4_extent_header`（12 字节）
**结论**：位于每个 extent 节点起始处，12 字节：

| Offset | Size | Name | Description |
|---|---|---|---|
| 0x0 | __le16 | eh_magic | Magic number, 0xF30A. |
| 0x2 | __le16 | eh_entries | Number of valid entries following the header. |
| 0x4 | __le16 | eh_max | Maximum number of entries that could follow the header. |
| 0x6 | __le16 | eh_depth | Depth of this extent node in the extent tree. 0 = this extent node points to data blocks; otherwise, this extent node points to other extent nodes. |
| 0x8 | __le32 | eh_generation | Generation of the tree. (Used by Lustre, but not standard ext4). |

**原文摘录**：
> "The extent tree header is recorded in struct ext4_extent_header, which is 12 bytes long"
**来源**：https://docs.kernel.org/filesystems/ext4/ifork.html#extent-tree — L228–L281（表体 L236–L281）

### A-42 `struct ext4_extent_idx`（内部节点，12 字节）
**结论**：索引节点项 12 字节：`ei_block`（0x0，`__le32`，本索引项覆盖的起始文件块）、`ei_leaf_lo`（0x4，`__le32`，下层节点块号低 32 位）、`ei_leaf_hi`（0x8，`__le16`，高 16 位）、`ei_unused`（0xA，`__u16`）。
**原文摘录**：
> "Internal nodes of the extent tree, also known as index nodes, are recorded as struct ext4_extent_idx, and are 12 bytes long"
> "0x0 | __le32 | ei_block | This index node covers file blocks from ‘block’ onward."
> "0x4 | __le32 | ei_leaf_lo | Lower 32-bits of the block number of the extent node that is the next level lower in the tree."
> "0x8 | __le16 | ei_leaf_hi | Upper 16-bits of the previous field."
> "0xA | __u16 | ei_unused | (空)"
**来源**：https://docs.kernel.org/filesystems/ext4/ifork.html#extent-tree — L283–L324

### A-43 `struct ext4_extent`（叶节点，12 字节）与 `ee_len` 语义
**结论**：叶项 12 字节：`ee_block`（0x0，`__le32`，起始文件块号）、`ee_len`（0x4，`__le16`，覆盖块数）、`ee_start_hi`（0x6，`__le16`，物理块号高 16 位）、`ee_start_lo`（0x8，`__le32`，物理块号低 32 位）。`ee_len` 语义：**≤ 32768 为已初始化 extent**（最大长度 32768 块）；**> 32768 为未初始化 extent，实际长度 = ee_len − 32768**（最大 32767 块）。
**原文摘录**：
> "0x4 | __le16 | ee_len | Number of blocks covered by extent. If the value of this field is <= 32768, the extent is initialized. If the value of the field is > 32768, the extent is uninitialized and the actual extent length is ee_len - 32768. Therefore, the maximum length of a initialized extent is 32768 blocks, and the maximum length of an uninitialized extent is 32767."
**来源**：https://docs.kernel.org/filesystems/ext4/ifork.html#extent-tree — L326–L374

### A-44 extent 最大深度 = 5
**结论**：extent 树**最多 5 层深**。文档给出的推导：逻辑块号最多 2^32，满足 `4*(((blocksize - 12)/12)^n) >= 2^32` 的最小 n 为 5。内核头文件亦定义 `EXT4_MAX_EXTENT_DEPTH 5`。另外，未初始化 extent 的最大长度常量为 `EXT_UNWRITTEN_MAX_LEN = 2^15 − 1`，已初始化为 `EXT_INIT_MAX_LEN = 2^15`。
**原文摘录**：
> "0x6 | __le16 | eh_depth | Depth of this extent node in the extent tree. 0 = this extent node points to data blocks; otherwise, this extent node points to other extent nodes. The extent tree can be at most 5 levels deep: a logical block number can be at most 2^32, and the smallest n that satisfies 4*(((blocksize - 12)/12)^n) >= 2^32 is 5."
> （内核源码）"#define EXT4_MAX_EXTENT_DEPTH 5" / "#define EXT_INIT_MAX_LEN (1UL << 15)" / "#define EXT_UNWRITTEN_MAX_LEN (EXT_INIT_MAX_LEN - 1)"
**来源**：https://docs.kernel.org/filesystems/ext4/ifork.html#extent-tree — L267–L278；https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/ext4_extents.h — L87、L149–L150

### A-45 extent 魔数数值（0xF30A）——"EE_MAGIC / EI_MAGIC"的查证结果
**结论**：官方文档只给出**一个**魔数 `eh_magic = 0xF30A`（`__le16`），**没有**分别定义 `EE_MAGIC`/`EI_MAGIC`。内核源码中的符号名是 `EXT4_EXT_MAGIC`（`cpu_to_le16(0xf30a)`）；e2fsprogs 中为 `EXT3_EXT_MAGIC`（`0xf30a`）。**任务中提到的 `EE_MAGIC`、`EI_MAGIC` 这两个具体符号名：未查到**（在内核 7.4.0-rc6 的 `fs/ext4/ext4_extents.h`、`fs/ext4/ext4.h`、e2fsprogs `lib/ext2fs/ext3_extents.h`、`lib/ext2fs/ext2_fs.h` 中均无此二符号；官方文档中亦无）。
**原文摘录**：
> "0x0 | __le16 | eh_magic | Magic number, 0xF30A."
> （内核源码）"#define EXT4_EXT_MAGIC cpu_to_le16(0xf30a)"
> （e2fsprogs 源码）"#define EXT3_EXT_MAGIC 0xf30a"
**来源**：https://docs.kernel.org/filesystems/ext4/ifork.html#extent-tree — L243–L245；https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/ext4_extents.h — L86；https://git.kernel.org/pub/scm/fs/ext2/e2fsprogs.git/plain/lib/ext2fs/ext3_extents.h — L66

### A-46 `struct ext4_extent_tail`（4 字节，extent 块校验和）
**结论**：extent 树**数据块**（非 inode 内根节点）末尾放置 4 字节 `ext4_extent_tail`，其中 `eb_checksum` 为 `crc32c(uuid+inum+igeneration+extentblock)`。校验和覆盖"整个 extent 块直到但不包含校验和自己的部分"。inode 内的 4 个 extent **不需要**校验和（inode 本身已被校验）。
**原文摘录**：
> "Prior to the introduction of metadata checksums, the extent header + extent entries always left at least 4 bytes of unallocated space at the end of each extent tree data block (because (2^x % 12) >= 4). Therefore, the 32-bit checksum is inserted into this space. The 4 extents in the inode do not need checksumming, since the inode is already checksummed. The checksum is calculated against the FS UUID, the inode number, the inode generation, and the entire extent block leading up to (but not including) the checksum itself."
> "0x0 | __le32 | eb_checksum | Checksum of the extent block, crc32c(uuid+inum+igeneration+extentblock)"
**来源**：https://docs.kernel.org/filesystems/ext4/ifork.html#extent-tree — L376–L400

### A-47 inline data 与 i_block
**结论**：若文件系统启用 inline data 特性且 inode 置了相应标志，**文件数据的前 60 字节**可以直接存放在 `i_block` 中。
**原文摘录**：
> "If the inline data feature is enabled for the filesystem and the flag is set for the inode, it is possible that the first 60 bytes of the file data are stored here."
**来源**：https://docs.kernel.org/filesystems/ext4/ifork.html#inline-data （§4.2.4）— L404–L407

---

## A.6 目录项（Directory Entry）

### A-48 `ext4_dir_entry_2` 结构与偏移
**结论**：默认目录项格式是 `ext4_dir_entry_2`（除非 `filetype` 特性未置位，此时用旧的 `ext4_dir_entry`）。`ext4_dir_entry_2` **最长 263 字节**，但实际长度必须读 `rec_len`。字段：`inode`（0x0，`__le32`）、`rec_len`（0x4，`__le16`）、`name_len`（0x6，**`__u8`**）、`file_type`（0x7，**`__u8`**）、`name[EXT4_NAME_LEN]`（0x8 起）。旧格式 `ext4_dir_entry` 的 `name_len` 是 `__le16`（0x6），无 `file_type` 字段。**`rec_len` 必须是 4 的倍数**（旧格式明确说明；新格式只说"Length of this directory entry"）。
**原文摘录**：
> "Since file names cannot be longer than 255 bytes, the new directory entry format shortens the name_len field and uses the space for a file type flag … This format is ext4_dir_entry_2, which is at most 263 bytes long, though on disk you’ll need to reference dirent.rec_len to know for sure."
> "0x4 | __le16 | rec_len | Length of this directory entry. Must be a multiple of 4."（`ext4_dir_entry`）
**来源**：https://docs.kernel.org/filesystems/ext4/directory.html#linear-classic-directories （§4.3.1）— `ext4_dir_entry` 表 L146–L175；`ext4_dir_entry_2` 表 L180–L232

### A-49 `file_type` 取值表
**结论**：`file_type`（`__u8`，偏移 0x7）取值：0x0 Unknown、0x1 Regular file、0x2 Directory、0x3 Character device file、0x4 Block device file、0x5 FIFO、0x6 Socket、0x7 Symbolic link。
**原文摘录**：
> "The directory file type is one of the following values: 0x0 Unknown. 0x1 Regular file. 0x2 Directory. 0x3 Character device file. 0x4 Block device file. 0x5 FIFO. 0x6 Socket. 0x7 Symbolic link."
**来源**：https://docs.kernel.org/filesystems/ext4/directory.html#linear-classic-directories — L234–L252

### A-50 目录项的线性组织与"跨块不切分"
**结论**：目录是"一系列数据块，每块内含一个线性目录项数组"。**目录项不跨块切分**；每块中最后一项的 `rec_len` 一直延伸到块尾。整个目录的结束由文件结束表示。**`inode == 0` 表示该项未使用**。
**原文摘录**：
> "By default, each directory lists its entries in an “almost-linear” array. I write “almost” because it’s not a linear array in the memory sense because directory entries are not split across filesystem blocks. … The end of each per-block array is signified by reaching the end of the block; the last entry in the block has a record length that takes it all the way to the end of the block. … Unused directory entries are signified by inode = 0."
**来源**：https://docs.kernel.org/filesystems/ext4/directory.html#linear-classic-directories — L120–L134

### A-51 目录块校验和伪项 `ext4_dir_entry_tail`
**结论**：为给经典目录块加校验和，在每个叶块末尾放一个**伪 `ext4_dir_entry`**（12 字节）：`det_reserved_zero1`（0x0，`__le32`，必须为 0）、`det_rec_len`（0x4，`__le16`，必须为 **12**）、`det_reserved_zero2`（0x6，`__u8`，必须为 0）、`det_reserved_ft`（0x7，`__u8`，必须为 **0xDE**）、`det_checksum`（0x8，`__le32`）。校验和覆盖 **FS UUID（或 csum seed）+ 目录 inode 号 + 目录 inode generation + 直到伪项之前** 的整个目录项块。
**原文摘录**：
> "In order to add checksums to these classic directory blocks, a phony struct ext4_dir_entry is placed at the end of each leaf block to hold the checksum. The directory entry is 12 bytes long. The inode number and name_len fields are set to zero to fool old software into ignoring an apparently empty directory entry, and the checksum is stored in the place where the name normally goes."
> "The leaf directory block checksum is calculated against the FS UUID (or the checksum seed, if that feature is enabled for the fs), the directory’s inode number, the directory’s inode generation number, and the entire directory entry block up to (but not including) the fake directory entry."
**来源**：https://docs.kernel.org/filesystems/ext4/directory.html#linear-classic-directories — L322–L364

### A-52 加密/大小写折叠目录的扩展项 `ext4_extended_dir_entry_2`
**结论**：为同时支持加密与 casefold 目录，在 `ext4_dir_entry_2` 的 `name` 之后追加 `ext4_extended_dir_entry_2`（`hash` 0x0 `__le32`、`minor_hash` 0x4 `__le32`），但 `.` 与 `..` 两项保持不变。该扩展计入 `rec_len`，带扩展的目录项最长 **271 字节**。
**原文摘录**：
> "To support directories that are both encrypted and casefolded directories, we must also include hash information in the directory entry. We append ext4_extended_dir_entry_2 to ext4_dir_entry_2 except for the entries for dot and dotdot, which are kept the same. The structure follows immediately after name and is included in the size listed by rec_len If a directory entry uses this extension, it may be up to 271 bytes."
**来源**：https://docs.kernel.org/filesystems/ext4/directory.html#linear-classic-directories — L256–L276

### A-53 htree 目录（`EXT4_INDEX_FL`）
**结论**：若 inode 置 `EXT4_INDEX_FL`（0x1000），该目录使用哈希 B 树（htree）。为兼容 ext2 的线性扫描，内部节点伪装成占满整块的"空"目录项（`inode = 0`）。树根总在目录的第一个数据块，`'.'` 与 `'..'` 按 ext2 惯例放在该块开头，作为两个 `ext4_dir_entry_2` 存放、不进入树；其余部分为树元数据与 hash→block 映射。`indirect_levels` 非零时表示还有内部层。条目哈希实际为 31 位（最低位清零），但哈希冲突拆分时内部节点上最低位可置 1。
**原文摘录**：
> "A linear array of directory entries isn’t great for performance, so a new feature was added to ext3 to provide a faster (but peculiar) balanced tree keyed off a hash of the directory entry name. If the EXT4_INDEX_FL (0x1000) flag is set in the inode, this directory uses a hashed btree (htree) to organize and find directory entries."
> "The actual hash value for an entry name is only 31 bits, the least-significant bit is set to 0."
**来源**：https://docs.kernel.org/filesystems/ext4/directory.html#hash-tree-directories （§4.3.2）— L366–L420

---

## A.7 特性标志位完整列表

### A-54 `compat` 特性完整列表
**结论**：`s_feature_compat`（0x5C）完整定义：

| Value | Description |
|---|---|
| 0x1 | Directory preallocation (COMPAT_DIR_PREALLOC). |
| 0x2 | “imagic inodes”. Not clear from the code what this does (COMPAT_IMAGIC_INODES). |
| 0x4 | Has a journal (COMPAT_HAS_JOURNAL). |
| 0x8 | Supports extended attributes (COMPAT_EXT_ATTR). |
| 0x10 | Has reserved GDT blocks for filesystem expansion (COMPAT_RESIZE_INODE). Requires RO_COMPAT_SPARSE_SUPER. |
| 0x20 | Has directory indices (COMPAT_DIR_INDEX). |
| 0x40 | “Lazy BG”. Not in Linux kernel, seems to have been for uninitialized block groups? (COMPAT_LAZY_BG) |
| 0x80 | “Exclude inode”. Not used. (COMPAT_EXCLUDE_INODE). |
| 0x100 | “Exclude bitmap”. Seems to be used to indicate the presence of snapshot-related exclude bitmaps? Not defined in kernel or used in e2fsprogs (COMPAT_EXCLUDE_BITMAP). |
| 0x200 | Sparse Super Block, v2. If this flag is set, the SB field s_backup_bgs points to the two block groups that contain backup superblocks (COMPAT_SPARSE_SUPER2). |
| 0x400 | Fast commits supported. … If fast commit blocks are present in the journal, JBD2 incompat feature (JBD2_FEATURE_INCOMPAT_FAST_COMMIT) gets set (COMPAT_FAST_COMMIT). |
| 0x1000 | Orphan file allocated. This is the special file for more efficient tracking of unlinked but still open inodes. |

**原文摘录**：
> "The superblock compatible features field is a combination of any of the following: 0x1 Directory preallocation (COMPAT_DIR_PREALLOC). … 0x1000 Orphan file allocated. …"
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-compat — 表体 L1082–L1150

### A-55 `incompat` 特性完整列表（含任务点名的 6 个位）
**结论**：`s_feature_incompat`（0x60）完整定义如下。任务点名的位逐一确认：**RECOVER = 0x4**、**JOURNAL_DEV = 0x8**、**EXTENTS = 0x40**、**64BIT = 0x80**、**FLEX_BG = 0x200**、**META_BG = 0x10**、**INLINE_DATA = 0x8000**、**ENCRYPT = 0x10000** —— **全部与官方文档一致**（任务给出的数值无误）。

| Value | Description |
|---|---|
| 0x1 | Compression (INCOMPAT_COMPRESSION). |
| 0x2 | Directory entries record the file type. See ext4_dir_entry_2 below (INCOMPAT_FILETYPE). |
| 0x4 | Filesystem needs recovery (INCOMPAT_RECOVER). |
| 0x8 | Filesystem has a separate journal device (INCOMPAT_JOURNAL_DEV). |
| 0x10 | Meta block groups. See the earlier discussion of this feature (INCOMPAT_META_BG). |
| 0x40 | Files in this filesystem use extents (INCOMPAT_EXTENTS). |
| 0x80 | Enable a filesystem size of 2^64 blocks (INCOMPAT_64BIT). |
| 0x100 | Multiple mount protection (INCOMPAT_MMP). |
| 0x200 | Flexible block groups. See the earlier discussion of this feature (INCOMPAT_FLEX_BG). |
| 0x400 | Inodes can be used to store large extended attribute values (INCOMPAT_EA_INODE). |
| 0x1000 | Data in directory entry (INCOMPAT_DIRDATA). (Not implemented?) |
| 0x2000 | Metadata checksum seed is stored in the superblock. … (INCOMPAT_CSUM_SEED). |
| 0x4000 | Large directory >2GB or 3-level htree (INCOMPAT_LARGEDIR). … maximum htree depth of 3. |
| 0x8000 | Data in inode (INCOMPAT_INLINE_DATA). |
| 0x10000 | Encrypted inodes can be present. (INCOMPAT_ENCRYPT). |
| 0x20000 | Directories can be marked case-insensitive. (INCOMPAT_CASEFOLD). |

**原文摘录**：
> "0x4 | Filesystem needs recovery (INCOMPAT_RECOVER)."
> "0x8 | Filesystem has a separate journal device (INCOMPAT_JOURNAL_DEV)."
> "0x10 | Meta block groups. See the earlier discussion of this feature (INCOMPAT_META_BG)."
> "0x40 | Files in this filesystem use extents (INCOMPAT_EXTENTS)."
> "0x80 | Enable a filesystem size of 2^64 blocks (INCOMPAT_64BIT)."
> "0x200 | Flexible block groups. See the earlier discussion of this feature (INCOMPAT_FLEX_BG)."
> "0x8000 | Data in inode (INCOMPAT_INLINE_DATA)."
> "0x10000 | Encrypted inodes can be present. (INCOMPAT_ENCRYPT)."
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-incompat — 表体 L1152–L1231

### A-56 `ro_compat` 特性完整列表
**结论**：`s_feature_ro_compat`（0x64）完整定义：

| Value | Description |
|---|---|
| 0x1 | Sparse superblocks. See the earlier discussion of this feature (RO_COMPAT_SPARSE_SUPER). |
| 0x2 | This filesystem has been used to store a file greater than 2GiB (RO_COMPAT_LARGE_FILE). |
| 0x4 | Not used in kernel or e2fsprogs (RO_COMPAT_BTREE_DIR). |
| 0x8 | This filesystem has files whose sizes are represented in units of logical blocks, not 512-byte sectors. … (RO_COMPAT_HUGE_FILE) |
| 0x10 | Group descriptors have checksums. … (RO_COMPAT_GDT_CSUM). |
| 0x20 | Indicates that the old ext3 32,000 subdirectory limit no longer applies (RO_COMPAT_DIR_NLINK). … |
| 0x40 | Indicates that large inodes exist on this filesystem (RO_COMPAT_EXTRA_ISIZE). |
| 0x80 | This filesystem has a snapshot (RO_COMPAT_HAS_SNAPSHOT). |
| 0x100 | Quota (RO_COMPAT_QUOTA). |
| 0x200 | This filesystem supports “bigalloc”, which means that file extents are tracked in units of clusters (of blocks) instead of blocks (RO_COMPAT_BIGALLOC). |
| 0x400 | This filesystem supports metadata checksumming. (RO_COMPAT_METADATA_CSUM; implies RO_COMPAT_GDT_CSUM, though GDT_CSUM must not be set) |
| 0x800 | Filesystem supports replicas. This feature is neither in the kernel nor e2fsprogs. (RO_COMPAT_REPLICA) |
| 0x1000 | Read-only filesystem image; the kernel will not mount this image read-write and most tools will refuse to write to the image. (RO_COMPAT_READONLY) |
| 0x2000 | Filesystem tracks project quotas. (RO_COMPAT_PROJECT) |
| 0x8000 | Verity inodes may be present on the filesystem. (RO_COMPAT_VERITY) |
| 0x10000 | Indicates orphan file may have valid orphan entries and thus we need to clean them up when mounting the filesystem (RO_COMPAT_ORPHAN_PRESENT). |

**原文摘录**：
> "The superblock read-only compatible features field is a combination of any of the following: 0x1 Sparse superblocks. … 0x10000 Indicates orphan file may have valid orphan entries …"
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-rocompat — 表体 L1233–L1310

---

## A.8 日志（JBD2）格式与恢复算法

> 说明：内核官方 ext4 文档（`journal.html` §3.6）给出**磁盘格式**；**恢复（replay）的逐步算法**在该文档中**没有**成文的步骤列表（文档只给了一句"无 commit 记录或校验和不符则该事务在 replay 时被丢弃"）。因此本节的算法步骤以**内核官方源码 `fs/jbd2/recovery.c` + `fs/jbd2/journal.c` + `include/linux/jbd2.h`**（同一 7.4.0-rc6 树）为原文依据，并明确区分两类来源。

### A-57 日志总体布局
**结论**：日志格式为：`Superblock` → `descriptor_block (data_blocks | revocation_block) [更多 data 或 revocations]` → `commit_block` → `[更多事务…]`。**一个事务以 descriptor+若干 data 块、或以 revocation 列表开始，总是以 commit 结束**；若无 commit 记录（或校验和不符），该事务在 replay 时被丢弃。日志内嵌于 ext4 时通常是 **inode 8**，且该 inode 的前 68 字节被复制到 ext4 超级块。
**原文摘录**：
> "Generally speaking, the journal has this format: Superblock / descriptor_block (data_blocks or revocation_block) [more data or revocations] commmit_block [more transactions...]"
> "Notice that a transaction begins with either a descriptor and some data, or a block revocation list. A finished transaction always ends with a commit. If there is no commit record (or the checksums don’t match), the transaction will be discarded during replay."
> "The journal inode is typically inode 8. The first 68 bytes of the journal inode are replicated in the ext4 superblock."
**来源**：https://docs.kernel.org/filesystems/ext4/journal.html#layout （§3.6.1）— L160–L176；inode 8 见 L146–L150

### A-58 JBD2 字节序（重要实现约束）
**结论**：**jbd2 的所有字段都以大端序（big-endian）写盘，与 ext4 相反**（ext4 用 `__le*`，jbd2 用 `__be*`）。
**原文摘录**：
> "All fields in jbd2 are written to disk in big-endian order. This is the opposite of ext4."
**来源**：https://docs.kernel.org/filesystems/ext4/journal.html — L152–L153

### A-59 通用块头 `journal_header_s`（12 字节）与块类型
**结论**：日志中**每个块**都以 12 字节公共头开始：`h_magic`（0x0，`__be32`，= **0xC03B3998**）、`h_blocktype`（0x4，`__be32`）、`h_sequence`（0x8，`__be32`，事务 ID）。块类型值：**1 = Descriptor**、**2 = Commit**、**3 = Superblock v1**、**4 = Superblock v2**、**5 = Revoke**。
**原文摘录**：
> "Every block in the journal starts with a common 12-byte header struct journal_header_s: 0x0 __be32 h_magic jbd2 magic number, 0xC03B3998. 0x4 __be32 h_blocktype Description of what this block contains."
> "1 Descriptor. … 2 Block commit record. … 3 Journal superblock, v1. 4 Journal superblock, v2. 5 Block revocation records. This speeds up recovery by enabling the journal to skip writing blocks that were subsequently rewritten."
**来源**：https://docs.kernel.org/filesystems/ext4/journal.html#block-header （§3.6.3）— L203–L250；常量名 `JBD2_MAGIC_NUMBER 0xc03b3998U` 见 jbd2.h L109

### A-60 日志超级块 `journal_superblock_s` 偏移表
**结论**：日志超级块 **1024 字节**：

| Offset | Type | Name | Description |
|---|---|---|---|
| 0x0 | journal_header_t (12 bytes) | s_header | Common header identifying this as a superblock. |
| 0xC | __be32 | s_blocksize | Journal device block size. |
| 0x10 | __be32 | s_maxlen | Total number of blocks in this journal. |
| 0x14 | __be32 | s_first | First block of log information. |
| 0x18 | __be32 | s_sequence | First commit ID expected in log. |
| 0x1C | __be32 | s_start | Block number of the start of log. Contrary to the comments, this field being zero does not imply that the journal is clean! |
| 0x20 | __be32 | s_errno | Error value, as set by jbd2_journal_abort(). |
| 0x24 | __be32 | s_feature_compat | Compatible feature set. See the table jbd2_compat below. |
| 0x28 | __be32 | s_feature_incompat | Incompatible feature set. See the table jbd2_incompat below. |
| 0x2C | __be32 | s_feature_ro_compat | Read-only compatible feature set. There aren’t any of these currently. |
| 0x30 | __u8 | s_uuid[16] | 128-bit uuid for journal. This is compared against the copy in the ext4 super block at mount time. |
| 0x40 | __be32 | s_nr_users | Number of file systems sharing this journal. |
| 0x44 | __be32 | s_dynsuper | Location of dynamic super block copy. (Not used?) |
| 0x48 | __be32 | s_max_transaction | Limit of journal blocks per transaction. (Not used?) |
| 0x4C | __be32 | s_max_trans_data | Limit of data blocks per transaction. (Not used?) |
| 0x50 | __u8 | s_checksum_type | Checksum algorithm used for the journal. |
| 0x51 | __u8[3] | s_padding2 | (空) |
| 0x54 | __be32 | s_num_fc_blocks | Number of fast commit blocks in the journal. |
| 0x58 | __be32 | s_head | Block number of the head (first unused block) of the journal, only up-to-date when the journal is empty. |
| 0x5C | __u32 | s_padding[40] | (空) |
| 0xFC | __be32 | s_checksum | Checksum of the entire superblock, with this field set to zero. |
| 0x100 | __u8 | s_users[16*48] | ids of all file systems sharing the log. |

**原文摘录**：
> "The journal superblock is recorded as struct journal_superblock_s, which is 1024 bytes long"
**来源**：https://docs.kernel.org/filesystems/ext4/journal.html#super-block （§3.6.4）— L268–L400；与 `include/linux/jbd2.h` L223–L274 的 `journal_superblock_s` 结构逐字段一致

### A-61 jbd2 特性标志
**结论**：`s_feature_compat`：`0x1` 日志对数据块维护校验和（`JBD2_FEATURE_COMPAT_CHECKSUM`，即"checksum v1"）。`s_feature_incompat`：`0x1` 含 revoke 记录（REVOKE）、`0x2` 支持 64 位块号（64BIT）、`0x4` 异步提交（ASYNC_COMMIT）、`0x8` **checksum v2**（每个日志元数据块各有校验和，descriptor 的 tag 中包含各数据块校验和）、`0x10` **checksum v3**（同 v2，但 tag 尺寸固定，与块号大小无关）、`0x20` 含 fast commit 块。v1/v2/v3 三者互斥。
**原文摘录**：
> "0x8 This journal uses v2 of the checksum on-disk format. Each journal metadata block gets its own checksum, and the block tags in the descriptor table contain checksums for each of the data blocks in the journal. (JBD2_FEATURE_INCOMPAT_CSUM_V2)"
> "0x10 This journal uses v3 of the checksum on-disk format. This is the same as v2, but the journal block tag size is fixed regardless of the size of block numbers. (JBD2_FEATURE_INCOMPAT_CSUM_V3)"
> （jbd2.h 注释）"Checksum v1, v2, and v3 are mutually exclusive features."
**来源**：https://docs.kernel.org/filesystems/ext4/journal.html#jbd2-incompat — jbd2_compat/jbd2_incompat 表；https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/include/linux/jbd2.h — L161–L167（commit_header 注释）、L276–L283（特性宏）

### A-62 校验和类型码
**结论**：`s_checksum_type` 取值：1 = CRC32、2 = MD5、3 = SHA1、**4 = CRC32C**。ext4 实际使用 CRC32C。
**原文摘录**：
> "Journal checksum type codes are one of the following. crc32 or crc32c are the most likely choices. 1 CRC32 / 2 MD5 / 3 SHA1 / 4 CRC32C"
**来源**：https://docs.kernel.org/filesystems/ext4/journal.html#jbd2-checksum-type — 表；宏定义 `JBD2_CRC32C_CHKSUM 4` 见 jbd2.h L141

### A-63 Descriptor Block 与 block tag 格式
**结论**：Descriptor 块是"一组 journal block tag 的数组"，描述其后各数据块最终应写到磁盘的哪个位置。**至少消耗 36 字节但占满整块**。0x0 为公共头（open coded），0xC 起为 tag 数组。

tag 有两种格式：
- **CSUM_V3 置位** → `journal_block_tag3_s`，**16 或 32 字节**：`t_blocknr`(0x0,`__be32`) / `t_flags`(0x4,`__be32`) / `t_blocknr_high`(0x8,`__be32`) / `t_checksum`(0xC,`__be32`) / 可选 `uuid[16]`(0x8 或 0xC)
- **V3 未置位** → `journal_block_tag_s`，**8/12/24/28 字节**：`t_blocknr`(0x0,`__be32`) / `t_checksum`(0x4,**`__be16`**，只存低 16 位) / `t_flags`(0x6,`__be16`) / 可选 `t_blocknr_high`(0x8,`__be32`) / 可选 `uuid[16]`

tag flags：`0x1` ESCAPE（磁盘块前 4 字节恰好等于 jbd2 魔数，故被转义）、`0x2` SAME_UUID（与前一 tag 同 UUID，省略 uuid 字段）、`0x4` DELETED、`0x8` LAST_TAG（本 descriptor 块最后一个 tag）。
**原文摘录**：
> "The descriptor block contains an array of journal block tags that describe the final locations of the data blocks that follow in the journal. Descriptor blocks are open-coded instead of being completely described by a data structure, but here is the block structure anyway. Descriptor blocks consume at least 36 bytes, but use a full block"
> "0xC __be32 t_checksum Checksum of the journal UUID, the sequence number, and the data block. This field appears to be open coded. It always comes at the end of the tag, after t_checksum. This field is not present if the “same UUID” flag is set."（uuid 字段）
> "0x1 On-disk block is escaped. The first four bytes of the data block just happened to match the jbd2 magic number. 0x2 This block has the same UUID as previous, therefore the UUID field is omitted. 0x4 The data block was deleted by the transaction. (Not used?) 0x8 This is the last tag in this descriptor block."
**来源**：https://docs.kernel.org/filesystems/ext4/journal.html#descriptor-block （§3.6.5）— L539–L746；`journal_block_tag3_s`/`journal_block_tag_s` 结构见 jbd2.h L182–L197

### A-64 Descriptor / Revoke 块的尾部校验和 `jbd2_journal_block_tail`
**结论**：若置了 CSUM_V2 或 CSUM_V3，descriptor 块（以及 revoke 块）**末尾 4 字节**为 `jbd2_journal_block_tail.t_checksum`（`__be32`），值为"**日志 UUID + 该块（校验和字段置 0）**"的校验和。
**原文摘录**：
> "If JBD2_FEATURE_INCOMPAT_CSUM_V2 or JBD2_FEATURE_INCOMPAT_CSUM_V3 are set, the end of the block is a struct jbd2_journal_block_tail, which looks like this: 0x0 __be32 t_checksum Checksum of the journal UUID + the descriptor block, with this field set to zero."
**来源**：https://docs.kernel.org/filesystems/ext4/journal.html#descriptor-block — L742–L746

### A-65 Data Block、Revocation Block、Commit Block
**结论**：
- **Data Block**：通常原样写入日志；但若块的前 4 字节等于 jbd2 魔数，则这 4 字节被替换为 0，并在 descriptor tag 中置"escaped"标志。
- **Revocation Block**：`jbd2_journal_revoke_header_s`，**至少 16 字节但占满整块**：`r_header`（0x0，journal_header_t）、`r_count`（0xC，`__be32`，本块已用字节数）、`blocks[0]`（0x10 起，块号数组）。每项 **8 字节（支持 64 位块号时）或 4 字节**。用途：**阻止回放更早事务中的某个块**（典型场景：某元数据块被释放后又重分配为文件数据块，若不 revoke，回放旧日志会破坏数据）。注意官方特别强调：revoke **不是**用来表达"这个日志块被另一个日志块取代"；任何块被加入事务都会移除该块所有已有的 revoke 记录。
- **Commit Block**：`struct commit_header`，**32 字节但仍占满整块**：`h_magic/h_blocktype/h_sequence`(open coded, 0x0–0xB)、`h_chksum_type`(0xC,`u8`)、`h_chksum_size`(0xD,`u8`)、`h_padding[2]`(0xE)、`h_chksum[8]`(0x10,`__be32[8]`=32 字节)、`h_commit_sec`(0x30,`__be64`)、`h_commit_nsec`(0x38,`__be32`)。语义：commit 块是"哨兵"，表示事务已完整写入日志；**一旦 commit 块到达日志，该事务的数据才可以写到最终位置**。
**原文摘录**：
> "In general, the data blocks being written to disk through the journal are written verbatim into the journal file after the descriptor block. However, if the first four bytes of the block match the jbd2 magic number then those four bytes are replaced with zeroes and the “escaped” flag is set in the descriptor block tag."
> "A revocation block is used to prevent replay of a block in an earlier transaction. This is used to mark blocks that were journalled at one time but are no longer journalled. Typically this happens if a metadata block is freed and re-allocated as a file data block; in this case, a journal replay after the file block was written to disk will cause corruption."
> "NOTE: This mechanism is NOT used to express “this journal block is superseded by this other journal block”, as the author (djwong) mistakenly thought. Any block being added to a transaction will cause the removal of all existing revocation records for that block."
> "The commit block is a sentry that indicates that a transaction has been completely written to the journal. Once this commit block reaches the journal, the data stored with this transaction can be written to their final locations on disk."
**来源**：https://docs.kernel.org/filesystems/ext4/journal.html#data-block （§3.6.6）L747–L753；#revocation-block （§3.6.7）L755–L828；#commit-block （§3.6.8）L830–L900

### A-66 何时需要回放：两级判定（ext4 超级块 + 日志 s_start）
**结论**：需要回放由**两层**信号决定：
1. **ext4 层**：挂载时 `needs_recovery = (s_last_orphan != 0 || orphan_present 特性 || INCOMPAT_RECOVER 特性)`。其中 `INCOMPAT_RECOVER`（**0x4**）就是"Filesystem needs recovery"。若设备是只读的，则强制 `needs_recovery = 0`。
2. **jbd2 层**：真正决定是否 replay 的是日志超级块的 **`s_start`（当前日志头块号）**。内核注释明确指出：**`s_start` 当且仅当日志被干净卸载时为 0**，此时**无需恢复**，直接把事务序号设为 `s_sequence + 1`、`j_head = s_head` 后返回。
   注意官方文档对 `s_start` 有一句重要"纠偏"：**字段为 0 并不意味着日志干净**（文档表述与内核实现注释存在张力，实现时应以内核 `j_tail` 语义为准）。
**原文摘录**：
> （ext4 内核源码）"needs_recovery = (es->s_last_orphan != 0 || ext4_has_feature_orphan_present(sb) || ext4_has_feature_journal_needs_recovery(sb));"
> （jbd2 内核源码）"The journal superblock's s_start field (the current log head) is always zero if, and only if, the journal was cleanly unmounted. We use its in-memory version j_tail here because jbd2_journal_wipe() could have updated it without updating journal superblock."
> （jbd2 内核源码）"if (!journal->j_tail) { … jbd2_debug(1, "No recovery required, …"); journal->j_transaction_sequence = be32_to_cpu(sb->s_sequence) + 1; journal->j_head = be32_to_cpu(sb->s_head); return 0; }"
> （官方文档）"Block number of the start of log. Contrary to the comments, this field being zero does not imply that the journal is clean!"
**来源**：
- https://docs.kernel.org/filesystems/ext4/journal.html#super-block — L333–L336（s_start 字段说明）
- https://docs.kernel.org/filesystems/ext4/super.html#super-incompat — L1170（RECOVER 0x4）
- https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/super.c — `ext4_fill_super()` L5609–L5612；只读清零 L5631–L5632
- https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/jbd2/recovery.c — L288–L302

### A-67 恢复算法：三遍扫描（官方源码的正式描述）
**结论**：`jbd2_journal_recover()` **分三遍**完成：
- **PASS_SCAN（第一遍）**：找到日志的**终点**（`info->end_transaction` / `info->head_block`）。
- **PASS_REVOKE（第二遍）**：收集所有 revoke 块，建立 revoke 表。
- **PASS_REPLAY（第三遍）**：回放日志中**所有未被 revoke 的块**。

三遍顺序执行（任一遍出错则后续遍不执行）。恢复结束后：`j_transaction_sequence = ++info.end_transaction`（**把日志重启到下一个事务 ID，从而作废日志中所有现存 commit 记录**）、`j_head = info.head_block`，随后清空 revoke 表、`sync_blockdev()` 落盘，若 `JBD2_BARRIER` 置位再 `blkdev_issue_flush()`。
**原文摘录**：
> "The primary function for recovering the log contents when mounting a journaled device. / Recovery is done in three passes. In the first pass, we look for the end of the log. In the second, we assemble the list of revoke blocks. In the third and final pass, we replay any un-revoked blocks in the log."
> "err = do_one_pass(journal, &info, PASS_SCAN); if (!err) err = do_one_pass(journal, &info, PASS_REVOKE); if (!err) err = do_one_pass(journal, &info, PASS_REPLAY);"
> "/* Restart the log at the next transaction ID, thus invalidating any existing commit records in the log. */ journal->j_transaction_sequence = ++info.end_transaction; journal->j_head = info.head_block;"
**来源**：https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/jbd2/recovery.c — L271–L344（L277–L281 为三遍说明，L306–L310 为调用，L318–L320 为重启日志）

### A-68 恢复算法第 1 步：初始化扫描位置
**结论**：每次 pass 开始时，从日志超级块取两个值作为游标：`next_commit_ID = s_sequence`（期望的第一个事务 ID）、`next_log_block = s_start`（日志起始块号）；并令 `head_block = next_log_block`。PASS_SCAN 时记录 `info->start_transaction`。之后逐块推进，**块号回绕由 `wrap()` 处理**（日志是环形区域）。
**原文摘录**：
> "sb = journal->j_superblock; next_commit_ID = be32_to_cpu(sb->s_sequence); next_log_block = be32_to_cpu(sb->s_start); head_block = next_log_block; first_commit_ID = next_commit_ID; if (pass == PASS_SCAN) info->start_transaction = first_commit_ID;"
> "next_log_block++; wrap(journal, next_log_block);"
**来源**：recovery.c — L610–L616（游标初始化）、L676–L677（++ 与 wrap）

### A-69 恢复算法第 2 步：顺序扫描与"何时停止"
**结论**：扫描循环的判定顺序固定，**任一条件不满足即 `break`（结束扫描）**：
1. 若 `pass != PASS_SCAN` 且 `tid_geq(next_commit_ID, info->end_transaction)` → 停止（非扫描遍只处理已确定范围内的事务）。
2. `jread()` 读入 `next_log_block` 处的一整块。
3. **魔数检查**：若 `h_magic != 0xC03B3998` → **break**（不是日志块，日志到此为止）。
4. **事务号检查**：若 `h_sequence != next_commit_ID` → **break**（旧/未来的块，日志结束）。
5. 通过则按 `h_blocktype` 分派到 DESCRIPTOR / COMMIT / REVOKE，其他类型 → `goto done`。
   扫描自然结束（`done`）时，PASS_SCAN 会把 `info->end_transaction = next_commit_ID`、`info->head_block = head_block`；非扫描遍若结束位置与 SCAN 不一致，报 `JBD2: recovery pass %d ended at transaction %u, expected %u` 并置 `-EIO`。
**原文摘录**：
> "tmp = (journal_header_t *)bh->b_data; if (tmp->h_magic != cpu_to_be32(JBD2_MAGIC_NUMBER)) break;"
> "blocktype = be32_to_cpu(tmp->h_blocktype); sequence = be32_to_cpu(tmp->h_sequence); … if (sequence != next_commit_ID) break;
> "default: jbd2_debug(3, "Unrecognised magic %d, end of scan.\n", blocktype); goto done;"
> "if (pass == PASS_SCAN) { if (!info->end_transaction) info->end_transaction = next_commit_ID; if (!info->head_block) info->head_block = head_block; } else { /* It's really bad news if different passes end up at different places (but possible due to IO errors). */ if (info->end_transaction != next_commit_ID) { printk(KERN_ERR "JBD2: recovery pass %d ended at transaction %u, expected %u\n", pass, next_commit_ID, info->end_transaction); if (!success) success = -EIO; } }"
**来源**：recovery.c — L686–L700（魔数与序号检查）、L884–L900（default 分支）、L900–L938（done 标签与一致性校验）

### A-70 恢复算法第 3 步：descriptor 块的校验和验证
**结论**：进入 `JBD2_DESCRIPTOR_BLOCK` 分支后**第一件事是验证该 descriptor 块的校验和**（`jbd2_descriptor_block_csum_verify()`：把块尾 `t_checksum` 置 0，对整块做 crc32c，再与提供的值比较；若 jbd2 未启用 csum v2/v3，该函数直接返回 1 表示通过）。
- **PASS_SCAN 阶段校验失败**：不立即报错（"PASS_SCAN can see stale blocks due to lazy journal init"），而是置 `need_check_commit_time = true` 继续扫描，留待 commit 块的时间戳判定。
- **非 PASS_SCAN 阶段校验失败**：打印 `JBD2: Invalid checksum recovering block %lu in log` 并**直接失败**（`-EFSBADCRC`）。
**原文摘录**：
> "/* Verify checksum first */ if (!jbd2_descriptor_block_csum_verify(journal, bh->b_data)) { /* PASS_SCAN can see stale blocks due to lazy journal init. Don't error out on those yet. */ if (pass != PASS_SCAN) { pr_err("JBD2: Invalid checksum recovering block %lu in log\n", next_log_block); err = -EFSBADCRC; goto failed; } need_check_commit_time = true; jbd2_debug(1, "invalid descriptor block found in %lu\n", next_log_block); }"
> "provided = tail->t_checksum; tail->t_checksum = 0; calculated = jbd2_chksum(j->j_csum_seed, buf, j->j_blocksize); tail->t_checksum = provided; return provided == cpu_to_be32(calculated);"
**来源**：recovery.c — L704–L717（调用与错误处理）、L175–L190（`jbd2_descriptor_block_csum_verify`）

### A-71 恢复算法第 4 步：PASS_SCAN 中跳过数据块 / 计算事务校验和
**结论**：在非 REPLAY 阶段遇到 descriptor：
- 若 `pass == PASS_SCAN` 且启用了 v1 checksum（`jbd2_has_feature_checksum`）且尚未确定 `end_transaction`，则调用 `calc_chksums()` 累加数据块的 crc32 到 `crc32_sum`，然后 `continue`。
- 否则用 `count_tags()` 数出本 descriptor 后面跟了多少个数据块，`next_log_block += count_tags(...)` 直接**跳过**这些数据块（SCAN/REVOKE 阶段不读写数据块）。
**原文摘录**：
> "if (pass != PASS_REPLAY) { if (pass == PASS_SCAN && jbd2_has_feature_checksum(journal) && !info->end_transaction) { if (calc_chksums(journal, bh, &next_log_block, &crc32_sum)) break; continue; } next_log_block += count_tags(journal, bh); wrap(journal, next_log_block); continue; }"
**来源**：recovery.c — L726–L741

### A-72 恢复算法第 5 步：应用 descriptor 记录的数据块（`jbd2_do_replay`）
**结论**：PASS_REPLAY 中，从 descriptor 块 0xC 处开始**逐个 tag** 处理，循环条件是 `tagp - bh->b_data + tag_bytes <= j_blocksize - descr_csum_size`（即不越过块尾校验和区）。对每个 tag：
1. `memcpy(&tag, tagp, sizeof(tag))` 取出 tag，读 `flags = be16_to_cpu(tag.t_flags)`。
2. `io_block = (*next_log_block)++`，`wrap()`，`jread()` 读出日志中的数据块。
3. 由 `read_tag_block()` 得到目标块号 `blocknr`。
4. **revoke 检查**：若 `jbd2_journal_test_revoke(journal, blocknr, next_commit_ID)` 为真 → 跳过写入，`++info->nr_revoke_hits`，`goto skip_write`。
5. **数据块校验和检查**：`jbd2_block_tag_csum_verify()`，算法为 `csum32 = crc32c(seed, seq_be32)` 再 `csum32 = crc32c(csum32, data_block)`；v3 比较完整 32 位 `t_checksum`，v2 只比较低 16 位。失败则 `-EFSBADCRC`、打印 `JBD2: Invalid checksum recovering data block ...`、`goto skip_write`。
6. **写入**：`__getblk(j_fs_dev, blocknr, blocksize)` 取目标缓冲区，`memcpy` 覆盖，**若 `flags & JBD2_FLAG_ESCAPE` 则把前 4 字节写回 `JBD2_MAGIC_NUMBER`**，`set_buffer_uptodate` + `mark_buffer_dirty`，`++info->nr_replays`。
7. 推进：`tagp += tag_bytes`；**若未置 `JBD2_FLAG_SAME_UUID` 则 `tagp += 16`**（跳过 tag 内嵌的 UUID）；**若置 `JBD2_FLAG_LAST_TAG` 则 break**。
   注意：即使发生 IO 错误或校验失败，也**继续处理后续 tag**（"Recover what we can, but report failure at the end"），最终返回错误码。
**原文摘录**：
> "tagp = &bh->b_data[sizeof(journal_header_t)]; while (tagp - bh->b_data + tag_bytes <= journal->j_blocksize - descr_csum_size) { … flags = be16_to_cpu(tag.t_flags); io_block = (*next_log_block)++; wrap(journal, *next_log_block); err = jread(&obh, journal, io_block);"
> "/* If the block has been revoked, then we're all done here. */ if (jbd2_journal_test_revoke(journal, blocknr, next_commit_ID)) { brelse(obh); ++info->nr_revoke_hits; goto skip_write; }"
> "if (!jbd2_block_tag_csum_verify(journal, &tag, (journal_block_tag3_t *)tagp, obh->b_data, next_commit_ID)) { … ret = -EFSBADCRC; pr_err("JBD2: Invalid checksum recovering data block %llu in journal block %lu\n", blocknr, io_block); goto skip_write; }"
> "memcpy(nbh->b_data, obh->b_data, journal->j_blocksize); if (flags & JBD2_FLAG_ESCAPE) { *((__be32 *)nbh->b_data) = cpu_to_be32(JBD2_MAGIC_NUMBER); } … mark_buffer_dirty(nbh); … ++info->nr_replays;"
> "skip_write: tagp += tag_bytes; if (!(flags & JBD2_FLAG_SAME_UUID)) tagp += 16; if (flags & JBD2_FLAG_LAST_TAG) break;"
**来源**：recovery.c — L490–L583（`jbd2_do_replay` 全文）；tag 校验和见 L459–L475

### A-73 恢复算法第 6 步：revoke 记录的处理
**结论**：`JBD2_REVOKE_BLOCK` 分支：**只有 PASS_SCAN 与 PASS_REVOKE 会处理**（PASS_REPLAY 直接 `continue` 跳过）。PASS_SCAN 中先用 `jbd2_descriptor_block_csum_verify()` 校验该 revoke 块，失败则置 `need_check_commit_time = true`（留待 commit 时间戳判定）。随后 `scan_revoke_records()`：
- 从 `r_count`（`__be32`）取本块已用字节数 `rcount`；若 `rcount > j_blocksize - csum_size` 返回 `-EINVAL`。
- 记录宽度 `record_len`：**若 jbd2 置了 64BIT 特性则为 8，否则为 4**。
- **PASS_SCAN 只统计数量**（`info->nr_revokes += (max - offset) / record_len`）后返回，不建表。
- **PASS_REVOKE 才真正建表**：逐条读块号（4 或 8 字节大端），调用 `jbd2_journal_set_revoke(journal, blocknr, sequence)` 记入 revoke 表。
  revoke 表容量规划：若 `info->nr_revokes > JOURNAL_REVOKE_DEFAULT_HASH * 16`，在 PASS_REVOKE 开始时按"平均链长 8、上限 1M 项"重建哈希表，以避免"恶意文件系统"造成超长链。
**原文摘录**：
> "case JBD2_REVOKE_BLOCK: /* If we aren't in the SCAN or REVOKE pass, then we can just skip over this block. */ if (pass != PASS_REVOKE && pass != PASS_SCAN) continue;"
> "header = (jbd2_journal_revoke_header_t *) bh->b_data; offset = sizeof(jbd2_journal_revoke_header_t); rcount = be32_to_cpu(header->r_count); if (jbd2_journal_has_csum_v2or3(journal)) csum_size = sizeof(struct jbd2_journal_block_tail); if (rcount > journal->j_blocksize - csum_size) return -EINVAL; max = rcount; if (jbd2_has_feature_64bit(journal)) record_len = 8; if (pass == PASS_SCAN) { info->nr_revokes += (max - offset) / record_len; return 0; } while (offset + record_len <= max) { … blocknr = be32_to_cpu(*(__be32 *)(bh->b_data+offset)) … err = jbd2_journal_set_revoke(journal, blocknr, sequence); }"
> "/* Aim for average chain length of 8, limit at 1M entries to avoid problems with malicious filesystems. */ hash_size = min(roundup_pow_of_two(info->nr_revokes / 8), 1U << 20);"
**来源**：recovery.c — L880–L899（分支）、L954–L996（`scan_revoke_records`）、L622–L633（哈希表扩容）

### A-74 恢复算法第 7 步：commit 块处理与"何时写 commit"
**结论**：分两种 pass：
- **非 PASS_SCAN（REVOKE / REPLAY）**：遇到 commit 只做 `next_commit_ID++` 然后 `continue`（即"这个事务到此结束，进入下一个事务"）。
- **PASS_SCAN**：commit 携带 `h_commit_sec` 时间戳，用于区分"中断的 commit"与"日志损坏"：
  - 若此前因校验和失败置了 `need_check_commit_time`：**若 `commit_time >= last_trans_commit_time` → 判定为真实损坏，`-EFSBADCRC` 失败**；**若 `commit_time < last_trans_commit_time` → 认为是陈旧数据（stale），`goto ignore_crc_mismatch` 并以成功结束恢复**（"It likely does not belong to same journal, just end this recovery with success."）。
  - 若启用了 checksum：取 `h_chksum[0]`；已确定 `end_transaction` 时按失败处理；否则用 `jbd2_commit_block_csum_verify()` 校验（`h_chksum[0]` 置 0 后对整块 crc32c），失败再尝试 `jbd2_commit_block_csum_verify_partial()`（只复制 `commit_header` 长度、其余补零再算），仍失败则 `chksum_error:` —— 若 `commit_time < last_trans_commit_time` 则忽略，否则置 `info->end_transaction = next_commit_ID`、`head_block`，且若未启用 async_commit 则 `journal->j_failed_commit = next_commit_ID` 并 break。
  - 校验通过（`chksum_ok`）：更新 `last_trans_commit_time = commit_time`、**`head_block = next_log_block`**、`next_commit_ID++`、`continue`。

**关键结论（"何时写 commit"）**：**恢复过程本身不写 commit 块**。commit 块只在**正常提交事务时由 `journal_submit_commit_record()` 写入**，且**写入时机在该事务的数据块已全部提交到日志之后**（写完后才允许把数据搬到最终位置）。恢复完成后只是把日志超级块推进到下一个事务 ID（A-67），从而使旧 commit 记录全部失效——而不是去写新 commit。
**原文摘录**：
> "case JBD2_COMMIT_BLOCK: if (pass != PASS_SCAN) { next_commit_ID++; continue; }"
> "if (need_check_commit_time) { if (commit_time >= last_trans_commit_time) { pr_err("JBD2: Invalid checksum found in transaction %u\n", next_commit_ID); err = -EFSBADCRC; goto failed; } ignore_crc_mismatch: … goto done; }"
> "chksum_ok: last_trans_commit_time = commit_time; head_block = next_log_block; next_commit_ID++; continue;"
> （commit.c）"static int journal_submit_commit_record(...) { … bh = jbd2_journal_get_descriptor_buffer(commit_transaction, JBD2_COMMIT_BLOCK); … tmp = (struct commit_header *)bh->b_data; ktime_get_coarse_real_ts64(&now); tmp->h_commit_sec = cpu_to_be64(now.tv_sec); tmp->h_commit_nsec = cpu_to_be32(now.tv_nsec); … jbd2_commit_block_csum_set(journal, bh);"
**来源**：recovery.c — L758–L879（COMMIT 分支）；https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/jbd2/commit.c — `journal_submit_commit_record()` L114–L148

### A-75 恢复完成后的收尾（必须落盘）
**结论**：恢复函数在返回前依次执行：`jbd2_journal_clear_revoke()` 清 revoke 表 → 释放临时 revoke 表 → `sync_blockdev(journal->j_fs_dev)` → `jbd2_check_fs_dev_write_error()` → 若置 `JBD2_BARRIER` 则 `blkdev_issue_flush()`。**这些步骤保证回放写入的数据真正到达持久介质**（官方注释："Make sure all replayed data is on permanent storage"）。
**原文摘录**：
> "jbd2_journal_clear_revoke(journal); … err2 = sync_blockdev(journal->j_fs_dev); … err2 = jbd2_check_fs_dev_write_error(journal); … /* Make sure all replayed data is on permanent storage */ if (journal->j_flags & JBD2_BARRIER) { err2 = blkdev_issue_flush(journal->j_fs_dev); … }"
**来源**：recovery.c — L325–L344

### A-76 ext4 挂载后的"恢复完成"标记
**结论**：ext4 在 `needs_recovery` 为真并完成回放后，调用 `ext4_mark_recovery_complete()` 清除 `INCOMPAT_RECOVER` 标志并打印 `recovery complete`。这就是"日志已回放"的持久化标记，下次挂载便不再回放。
**原文摘录**：
> "ext4_superblock_csum_set(sb); if (needs_recovery) { ext4_msg(sb, KERN_INFO, "recovery complete"); err = ext4_mark_recovery_complete(sb, es); if (err) goto failed_mount9; }"
**来源**：https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/super.c — L5828–L5835；`ext4_clear_feature_journal_needs_recovery()` 见 L1392

### A-77 Fast commit（快速提交）——格式要点
**结论**：fast commit 区被组织为 **TLV 日志**，每个 TLV 以 `struct ext4_fc_tl`（tag + 整个字段长度）开头，后接变长的 tag 专属值。支持 tag：`HEAD`（存这批 fast commit 应在其后应用的 TID）、`ADD_RANGE`（给 inode 加 extent）、`DEL_RANGE`（删逻辑区间）、`CREAT`/`LINK`/`UNLINK`（目录项操作，存父 inode 号、inode 号、目录项）、`PAD`、`TAIL`（标记一次 fast commit 结束，存 commit 的 TID 与该 fast commit 的 CRC）。**fast commit 的 replay 是幂等的**：其设计原则是"存操作的结果而非操作过程"，因此重放可以安全地重复执行。
**原文摘录**：
> "Fast commit area is organized as a log of tag length values. Each TLV has a struct ext4_fc_tl in the beginning which stores the tag and the length of the entire field. It is followed by variable length tag specific value."
> "Fast commits tags are idempotent in nature provided the recovery code follows certain rules. The guiding principle that the commit path follows while committing is that it stores the result of a particular operation instead of storing the procedure."
**来源**：https://docs.kernel.org/filesystems/ext4/journal.html#fast-commits （§3.6.9）L900–L960；#fast-commit-replay-idempotence （§3.6.10）L960–L1030

### A-78 Journal checkpoint
**结论**：checkpoint 保证所有事务及其 buffer 都提交到磁盘；进行中的事务会被等待并纳入 checkpoint。它被用于文件系统关键更新内部（包括**日志恢复**、resize、释放 `journal_t`）。用户态可通过 ioctl `EXT4_IOC_CHECKPOINT` 触发，支持 `DRY_RUN`、`DISCARD`、`ZEROOUT` 三个标志（后两者互斥）。
**原文摘录**：
> "Checkpointing the journal ensures all transactions and their associated buffers are submitted to the disk. In-progress transactions are waited upon and included in the checkpoint. Checkpointing is used internally during critical updates to the filesystem including journal recovery, filesystem resizing, and freeing of the journal_t structure."
**来源**：https://docs.kernel.org/filesystems/ext4/journal.html#journal-checkpoint （§3.6.11）— L1030–L1076

---

## A.9 块分配与位图

### A-79 块位图与 inode 位图的组织
**结论**：**数据块位图**记录块组内数据块的使用情况；**inode 位图**记录 inode 表中哪些条目在用。位图中**一位对应一个数据块或一个 inode 表条目**，由此推出"块组大小 = 8 × 逻辑块字节数"（即每块最多描述 8×块大小 个对象）。位图本身各占用**一个块**。块组中位图与 inode 表的位置由组描述符的 `bg_block_bitmap_*` / `bg_inode_bitmap_*` / `bg_inode_table_*` 给出，并非固定。
**原文摘录**：
> "The data block bitmap tracks the usage of data blocks within the block group. / The inode bitmap records which entries in the inode table are in use. / As with most bitmaps, one bit represents the usage status of one data block or inode table entry. This implies a block group size of 8 * number_of_bytes_in_a_logical_block."
**来源**：https://docs.kernel.org/filesystems/ext4/bitmaps.html#block-and-inode-bitmaps （§3.3）— L110–L120

### A-80 `BLOCK_UNINIT` 的语义陷阱（实现必须注意）
**结论**：若某块组置了 `BLOCK_UNINIT`，内核与 e2fsprogs 会**假装块位图全为 0**（即组内所有块都空闲）。但**这不代表真的没有块在用**——若启用了 `meta_bg`，位图与组描述符本身就位于该组内。官方明确警告：`ext2fs_test_block_bitmap2()` 对这些位置会返回 '0'，导致令人困惑的 debugfs 输出。**统一层做空间统计时不能直接信任 BLOCK_UNINIT 组的位图**。
**原文摘录**：
> "NOTE: If BLOCK_UNINIT is set for a given block group, various parts of the kernel and e2fsprogs code pretends that the block bitmap contains zeros (i.e. all blocks in the group are free). However, it is not necessarily the case that no blocks are in use -- if meta_bg is set, the bitmaps and group descriptor live inside the group. Unfortunately, ext2fs_test_block_bitmap2() will return ‘0’ for those locations, which produces confusing debugfs output."
**来源**：https://docs.kernel.org/filesystems/ext4/bitmaps.html#block-and-inode-bitmaps — L122–L130

### A-81 块组内部布局（含 group 0 的 1024 字节填充）
**结论**：标准块组布局顺序为：`Group 0 Padding (1024 字节)` → `ext4 Super Block (1 块)` → `Group Descriptors (多块)` → `Reserved GDT Blocks (多块)` → `Data Block Bitmap (1 块)` → `inode Bitmap (1 块)` → `inode Table (多块)` → `Data Blocks`。
**group 0 特例**：前 **1024 字节不使用**（留给 x86 引导扇区等）；超级块从偏移 1024 开始，即"通常的块 0"。**若块大小恰为 1024，则块 0 被标记为已用、超级块进入块 1**。其他块组没有这个 padding。
**原文摘录**：
> "For the special case of block group 0, the first 1024 bytes are unused, to allow for the installation of x86 boot sectors and other oddities. The superblock will start at offset 1024 bytes, whichever block that happens to be (usually 0). However, if for some reason the block size = 1024, then block 0 is marked in use and the superblock goes in block 1. For all other block groups, there is no padding."
**来源**：https://docs.kernel.org/filesystems/ext4/blockgroup.html#layout （§2.2.1）— L110–L130

### A-82 `s_first_data_block` 在分配中的作用（小结）
**结论**：`s_first_data_block` 有两个作用：(1) 作为**块组首块号的偏移**：`group_first_block = group_no * blocks_per_group + s_first_data_block`；(2) 界定 **overhead**：该值之前的块全部算作文件系统开销、不可分配。1KiB 块时必须为 1（因为块 0 被引导区占据），更大块时通常为 0。内核还会用 `(s_blocks_count - s_first_data_block + blocks_per_group - 1) / blocks_per_group` 计算块组数。
**原文摘录**：
> "First data block. This must be at least 1 for 1k-block filesystems and is typically 0 for all other block sizes."
> （内核源码）"blocks_count = (ext4_blocks_count(es) - le32_to_cpu(es->s_first_data_block) + EXT4_BLOCKS_PER_GROUP(sb) - 1); do_div(blocks_count, EXT4_BLOCKS_PER_GROUP(sb));"
**来源**：https://docs.kernel.org/filesystems/ext4/super.html#super-block — L177；https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/super.c — L4979–L4984；ext4.h L2772–L2777

### A-83 分配策略（多块分配 / 延迟分配 / 局部性）
**结论**：ext4 用三种手段对抗碎片：(1) **多块分配器**——新文件创建时投机性预留 8KiB，文件关闭时释放未用的投机预留；(2) **延迟分配**——推迟决定磁盘位置到脏 buffer 回写时（commit 超时、`sync()` 或内存不足时才落定）；(3) 保持数据局部性。目标是在 SSD 上增大单次传输、减少请求数，并尽量把写集中在单个擦除块上。
**原文摘录**：
> "The first tool that ext4 uses to combat fragmentation is the multi-block allocator. When a file is first created, the block allocator speculatively allocates 8KiB of disk space to the file on the assumption that the space will get written soon. When the file is closed, the unused speculative allocations are of course freed … A second related trick that ext4 uses is delayed allocation."
**来源**：https://docs.kernel.org/filesystems/ext4/allocators.html#block-and-inode-allocation-policy （§2.4）— L110–L140

### A-84 flex_bg 与 meta_bg 对布局的影响
**结论**：`flex_bg` 把若干块组绑成一个逻辑块组：flex 组第一个块组中依次放宽块组的**块位图、inode 位图、inode 表**，从而把元数据集中、并让大文件更连续。flex 组的块组数 = `2 ^ s_log_groups_per_flex`。**超级块与组描述符的备份副本始终位于块组开头，即使启用了 flex_bg**。
`meta_bg` 则把一个"元块组"（4KB 块时含 64 个块组）的组描述符集中到该元组的**第 1、第 2、最后**个块组的开头（紧跟超级块，若有），无论 sparse_super 如何设置。`flex_bg` 与 `meta_bg` 并不互斥。
**原文摘录**：
> "In a flex_bg, several block groups are tied together as one logical block group; the bitmap spaces and the inode table space in the first block group of the flex_bg are expanded to include the bitmaps and inode tables of all other block groups in the flex_bg. … Backup copies of the superblock and group descriptors are always at the beginning of block groups, even if flex_bg is enabled. The number of block groups that make up a flex_bg is given by 2 ^ sb.s_log_groups_per_flex."
> "The change in the filesystem format replaces the current scheme where the superblock is followed by a variable-length set of block group descriptors. Instead, a single block group descriptor block is placed at the beginning of the first, second, and last block groups in a meta-block group (immediately after the superblock, if that group has one), regardless of the sparse_super feature."
**来源**：https://docs.kernel.org/filesystems/ext4/blockgroup.html#flexible-block-groups （§2.2.2）L132–L154；#meta-block-groups （§2.2.3）L156–L200

### A-85 32 位 / 64 位文件系统的容量上限
**结论**：未启用 64bit 时块数与 inode 数上限均为 2^32；启用 64bit 后块数上限 2^64（inode 数仍为 2^32）。**块组大小上限**：1KiB→8192 块/组（8MiB）、2KiB→16384（32MiB）、4KiB→32768（128MiB）、64KiB→524288（32GiB）。**重要限制**：不使用 extent 的文件必须位于文件系统前 2^32 块内；使用 extent 的文件必须位于前 2^48 块内。
**原文摘录**：
> "Note: Files not using extents (i.e. files using block maps) must be placed within the first 2^32 blocks of a filesystem. Files with extents must be placed within the first 2^48 blocks of a filesystem. It’s not clear what happens with larger filesystems."
> "Block Group Size 8MiB 32MiB 128MiB 32GiB"
**来源**：https://docs.kernel.org/filesystems/ext4/blocks.html#blocks （§2.1）— 32 位表 L118–L160、64 位表 L162–L200、注释 L202–L206

---

## A.10 校验和（checksum）机制

### A-86 metadata_csum 总述与算法
**结论**：2012 年初起 ext4/jbd2 的主要数据结构都加了元数据校验和，对应特性标志 `metadata_csum`。算法由超级块指示，**截至 2012 年 10 月唯一支持的算法是 crc32c**（`s_checksum_type` 唯一合法值 1）。部分结构空间不够放 32 位，只存**低 16 位**；启用 64bit 特性后结构变大，多数结构可存完整 32 位。
**原文摘录**：
> "Starting in early 2012, metadata checksums were added to all major ext4 and jbd2 data structures. The associated feature flag is metadata_csum. The desired checksum algorithm is indicated in the superblock, though as of October 2012 the only supported algorithm is crc32c. Some data structures did not have space to fit a full 32-bit checksum, so only the lower 16 bits are stored."
**来源**：https://docs.kernel.org/filesystems/ext4/checksums.html#checksums （§2.5）— L108–L122

### A-87 各类元数据的校验和输入（官方总表）
**结论**：官方给出如下"输入要素"表：

| Metadata | Length | Ingredients |
|---|---|---|
| Superblock | __le32 | The entire superblock up to the checksum field. The UUID lives inside the superblock. |
| MMP | __le32 | UUID + the entire MMP block up to the checksum field. |
| Extended Attributes | __le32 | UUID + the entire extended attribute block. The checksum field is set to zero. |
| Directory Entries | __le32 | UUID + inode number + inode generation + the directory block up to the fake entry enclosing the checksum field. |
| HTREE Nodes | __le32 | UUID + inode number + inode generation + all valid extents + HTREE tail. The checksum field is set to zero. |
| Extents | __le32 | UUID + inode number + inode generation + the entire extent block up to the checksum field. |
| Bitmaps | __le32 or __le16 | UUID + the entire bitmap. Checksums are stored in the group descriptor, and truncated if the group descriptor size is 32 bytes (i.e. ^64bit) |
| Inodes | __le32 | UUID + inode number + inode generation + the entire inode. The checksum field is set to zero. Each inode has its own checksum. |
| Group Descriptors | __le16 | If metadata_csum, then UUID + group number + the entire descriptor; else if gdt_csum, then crc16(UUID + group number + the entire descriptor). In all cases, only the lower 16 bits are stored. |

**原文摘录**：
> "The following table describes the data elements that go into each type of checksum. The checksum function is whatever the superblock describes (crc32c as of October 2013) unless noted otherwise."
**来源**：https://docs.kernel.org/filesystems/ext4/checksums.html#checksums — 表体 L124–L190

### A-88 种子（seed）规则：`s_csum_seed` 的两种来源
**结论**：所有 ext4 元数据校验和的**初始 seed** 统一为 `sbi->s_csum_seed`，其取值为：
- 若启用 `INCOMPAT_CSUM_SEED` 特性 → 直接取超级块 `s_checksum_seed`（0x270）的值；
- 否则（启用 `metadata_csum` 或 `ea_inode`）→ **`s_csum_seed = crc32c(~0, s_uuid, 16)`**，即对 16 字节 UUID 以初值 `~0` 求 crc32c。

这也解释了 `s_checksum_seed` 的定义式 `crc32c(~0, $orig_fs_uuid)`。
**原文摘录**：
> （内核源码）"/* Precompute checksum seed for all metadata */ if (ext4_has_feature_csum_seed(sb)) sbi->s_csum_seed = le32_to_cpu(es->s_checksum_seed); else if (ext4_has_feature_metadata_csum(sb) || ext4_has_feature_ea_inode(sb)) sbi->s_csum_seed = ext4_chksum(~0, es->s_uuid, sizeof(es->s_uuid));"
> （内核源码）"static inline u32 ext4_chksum(u32 crc, const void *address, unsigned int length) { return crc32c(crc, address, length); }"
> （文档）"0x270 | __le32 | s_checksum_seed | Checksum seed used for metadata_csum calculations. This value is crc32c(~0, $orig_fs_uuid)."
**来源**：https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/super.c — `ext4_init_metadata_csum()` L4813–L4821；https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/ext4.h — `ext4_chksum()` L2691–L2694；https://docs.kernel.org/filesystems/ext4/super.html#super-block — L899

### A-89 超级块校验和算法
**结论**：`ext4_superblock_csum()`：以 **`~0`**（**不是** s_csum_seed）为初值，对超级块**从起始到 `s_checksum` 字段之前**（`offsetof(struct ext4_super_block, s_checksum)` = **0x3FC**）的字节求 crc32c。即 seed 固定为 `~0`，不使用 UUID 派生的 seed（因为 UUID 就在被校验的数据内）。
**原文摘录**：
> "__le32 ext4_superblock_csum(struct ext4_super_block *es) { int offset = offsetof(struct ext4_super_block, s_checksum); __u32 csum; csum = ext4_chksum(~0, (char *)es, offset); return cpu_to_le32(csum); }"
**来源**：https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/super.c — L334–L341

### A-90 组描述符校验和算法（含 crc16 与 crc32c 两条路径）
**结论**：
- **metadata_csum 路径**：`csum32 = crc32c(s_csum_seed, le_group_u32)` → `crc32c(csum32, gdp[0 .. 0x1E))` → `crc32c(.., dummy_csum=0x0000, 2)` → 若 `offset < s_desc_size` 再 `crc32c(.., gdp[0x20 .. s_desc_size))`；结果取**低 16 位**存入 `bg_checksum`。注意 `bg_checksum` 位置**被填入 2 字节 0** 参与运算（而不是跳过）。
- **gdt_csum 路径（旧）**：`crc16(sb_uuid + group_num + bg_desc)`，其中 **`bg_checksum` 字段被跳过**。
  官方文档对此的表述："crc16(sb_uuid+group_num+bg_desc) if the RO_COMPAT_GDT_CSUM feature is set, or crc32c(sb_uuid+group_num+bg_desc) & 0xFFFF if RO_COMPAT_METADATA_CSUM is set. The bg_checksum field in bg_desc is skipped when calculating crc16 checksum, and **set to zero if crc32c checksum is used**."
**原文摘录**：
> "csum32 = ext4_chksum(sbi->s_csum_seed, (__u8 *)&le_group, sizeof(le_group)); csum32 = ext4_chksum(csum32, (__u8 *)gdp, offset); csum32 = ext4_chksum(csum32, (__u8 *)&dummy_csum, sizeof(dummy_csum)); offset += sizeof(dummy_csum); if (offset < sbi->s_desc_size) csum32 = ext4_chksum(csum32, (__u8 *)gdp + offset, sbi->s_desc_size - offset); crc = csum32 & 0xFFFF;"
**来源**：https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/super.c — `ext4_group_desc_csum()` L3350–L3375；文档表述见 https://docs.kernel.org/filesystems/ext4/group_descr.html#block-group-descriptors L250–L262

### A-91 inode 校验和算法（低位在 osd2，高位在 0x82）
**结论**：inode 校验和的 **seed 是"两级派生"**：先 `csum = crc32c(s_csum_seed, le32(inode_number))`，再 `i_csum_seed = crc32c(csum, i_generation)`。之后 `ext4_inode_csum()`：
- 对 `raw[0 .. 0x7C)`（`i_checksum_lo` 之前）求 crc32c；
- 追加 2 字节 **0x0000**（充当 `i_checksum_lo`）；
- 继续对 `raw[0x7E .. 128)`；
- 若 inode 尺寸 > 128：对 `raw[128 .. 0x82)` 求 crc，若 `i_checksum_hi` 落在 `i_extra_isize` 内则追加 2 字节 0，再从 0x84 续算到 inode 末尾。
- **校验时**：`i_checksum_lo` 为低 16 位，`i_checksum_hi` 为高 16 位；若 inode 尺寸不大于 128 或 `i_checksum_hi` 不在范围内，则把计算值 `& 0xFFFF` 只比低 16 位。
- **前提**：仅当 `s_creator_os == EXT4_OS_LINUX` 且启用 metadata_csum 时才校验。
**原文摘录**：
> "csum = ext4_chksum(ei->i_csum_seed, (__u8 *)raw, offset); csum = ext4_chksum(csum, (__u8 *)&dummy_csum, csum_size); offset += csum_size; csum = ext4_chksum(csum, (__u8 *)raw + offset, EXT4_GOOD_OLD_INODE_SIZE - offset);"
> "csum = ext4_chksum(sbi->s_csum_seed, (__u8 *)&inum, sizeof(inum)); ei->i_csum_seed = ext4_chksum(csum, (__u8 *)&gen, sizeof(gen));"
> "provided = le16_to_cpu(raw->i_checksum_lo); calculated = ext4_inode_csum(inode, raw, ei); if (EXT4_INODE_SIZE(...) > EXT4_GOOD_OLD_INODE_SIZE && EXT4_FITS_IN_INODE(raw, ei, i_checksum_hi)) provided |= ((__u32)le16_to_cpu(raw->i_checksum_hi)) << 16; else calculated &= 0xFFFF; return provided == calculated;"
**来源**：https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/inode.c — `ext4_inode_csum()` L62–L90、`ext4_inode_csum_verify()` L92–L111、seed 派生 L6408–L6416

### A-92 目录块校验和算法
**结论**：`ext4_dirblock_csum()` 直接使用 inode 派生好的 `ei->i_csum_seed`（= `crc32c(crc32c(s_csum_seed, inum), igen)`），对**从目录块起始到伪项 `ext4_dir_entry_tail` 之前**的 `size` 字节求 crc32c。注意目录块**没有**把伪项内的校验和字段置零再算——而是**直接把校验和排除在长度之外**。
**原文摘录**：
> "static __le32 ext4_dirblock_csum(struct inode *inode, void *dirent, int size) { struct ext4_inode_info *ei = EXT4_I(inode); __u32 csum; csum = ext4_chksum(ei->i_csum_seed, (__u8 *)dirent, size); return cpu_to_le32(csum); }"
**来源**：https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/namei.c — L263–L270；校验失败报错 `Directory block failed checksum` 见 L189–L198

### A-93 extent 块校验和算法
**结论**：`ext4_extent_block_csum()` 同样使用 `ei->i_csum_seed`，对**从 extent 节点头开始、长度 = `EXT4_EXTENT_TAIL_OFFSET(eh)`** 的字节求 crc32c。其中
`EXT4_EXTENT_TAIL_OFFSET(hdr) = sizeof(ext4_extent_header) + sizeof(ext4_extent) * eh_max` —— 即**按 `eh_max`（容量）而非 `eh_entries`（实际条目数）** 计算尾部偏移，因此校验和位置是块内固定位置（12 + 12×eh_max），与条目是否填满无关。
**原文摘录**：
> "static __le32 ext4_extent_block_csum(struct inode *inode, struct ext4_extent_header *eh) { struct ext4_inode_info *ei = EXT4_I(inode); __u32 csum; csum = ext4_chksum(ei->i_csum_seed, (__u8 *)eh, EXT4_EXTENT_TAIL_OFFSET(eh)); return cpu_to_le32(csum); }"
> "#define EXT4_EXTENT_TAIL_OFFSET(hdr) (sizeof(struct ext4_extent_header) + (sizeof(struct ext4_extent) * le16_to_cpu((hdr)->eh_max)))"
**来源**：https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/extents.c — L48–L57；https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/ext4_extents.h — L89–L98

### A-94 位图校验和算法（块位图 / inode 位图）
**结论**：
- **inode 位图**：`sz = s_inodes_per_group >> 3`（**字节数**），`csum = crc32c(s_csum_seed, bh->b_data, sz)`。`bg_inode_bitmap_csum_lo` 存低 16 位；若 `s_desc_size >= EXT4_BG_INODE_BITMAP_CSUM_HI_END`（即 64 字节描述符）则 `bg_inode_bitmap_csum_hi` 存高 16 位，否则只比低 16 位。
- **块位图**：`sz = clusters_per_group / 8`（**注意是簇数除以 8，bigalloc 下与块数不同**），算法同上，高位存 `bg_block_bitmap_csum_hi`。
  两者都**不使用 `le_group`、不使用 inode 号**，只以 `s_csum_seed` 为初值对位图字节求 crc32c。
**原文摘录**：
> "sz = EXT4_INODES_PER_GROUP(sb) >> 3; provided = le16_to_cpu(gdp->bg_inode_bitmap_csum_lo); calculated = ext4_chksum(sbi->s_csum_seed, (__u8 *)bh->b_data, sz); if (sbi->s_desc_size >= EXT4_BG_INODE_BITMAP_CSUM_HI_END) { hi = le16_to_cpu(gdp->bg_inode_bitmap_csum_hi); provided |= (hi << 16); } else calculated &= 0xFFFF;"
> "int sz = EXT4_CLUSTERS_PER_GROUP(sb) / 8; … provided = le16_to_cpu(gdp->bg_block_bitmap_csum_lo); calculated = ext4_chksum(sbi->s_csum_seed, (__u8 *)bh->b_data, sz);"
**来源**：https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/ext4/bitmap.c — `ext4_inode_bitmap_csum_verify()` L19–L39、`ext4_block_bitmap_csum_verify()` L63–L84

### A-95 jbd2 的校验和（superblock / descriptor / commit / tag）
**结论**：
- **jbd2 超级块**：`jbd2_superblock_csum()` 把 `s_checksum` **临时置 0**，对**整个 1024 字节**超级块求 crc32c，初值 **`~0`**（注意：**不是** UUID 派生 seed）。此处的"UUID +"关系在文档里写作 "Checksum of the entire superblock, with this field set to zero."
- **descriptor / revoke 块尾**：`jbd2_descriptor_block_csum_set()` 把尾部 `t_checksum` 置 0，对**整块** `j_blocksize` 求 crc32c，seed 为 **`j_csum_seed`**。
- **`j_csum_seed` 的派生**：`j_csum_seed = crc32c(~0, sb->s_uuid, 16)`（在启用 csum v2/v3 时预先计算）。
- **数据块 tag 校验和**：`csum32 = crc32c(j_csum_seed, be32(sequence))`，再 `csum32 = crc32c(csum32, data_block, blocksize)`；v3 比较 32 位 `t_checksum`，v2 比较低 16 位。
- **commit 块**：`jbd2_commit_block_csum_verify()` 把 `h_chksum[0]` 置 0，以 `j_csum_seed` 对**整块** `j_blocksize` 求 crc32c。
- **v1（COMPAT_CHECKSUM）**：`h_chksum[0]` 是"已写入该事务的所有块的 crc32"（`calc_chksums` 用 `crc32_be`，初值 `~0` 累积）。
**原文摘录**：
> "old_csum = sb->s_checksum; sb->s_checksum = 0; csum = jbd2_chksum(~0, (char *)sb, sizeof(journal_superblock_t)); sb->s_checksum = old_csum;"
> "tail->t_checksum = 0; csum = jbd2_chksum(j->j_csum_seed, bh->b_data, j->j_blocksize); tail->t_checksum = cpu_to_be32(csum);"
> "journal->j_csum_seed = jbd2_chksum(~0, sb->s_uuid, sizeof(sb->s_uuid));"
> "seq = cpu_to_be32(sequence); csum32 = jbd2_chksum(j->j_csum_seed, (__u8 *)&seq, sizeof(seq)); csum32 = jbd2_chksum(csum32, buf, j->j_blocksize); if (jbd2_has_feature_csum3(j)) return tag3->t_checksum == cpu_to_be32(csum32); else return tag->t_checksum == cpu_to_be16(csum32);"
> "provided = h->h_chksum[0]; h->h_chksum[0] = 0; calculated = jbd2_chksum(j->j_csum_seed, buf, j->j_blocksize); h->h_chksum[0] = provided; return provided == cpu_to_be32(calculated);"
**来源**：
- https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/jbd2/journal.c — `jbd2_superblock_csum()` L118–L130、`jbd2_descriptor_block_csum_set()` L1008–L1021、seed L1520–L1522
- https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/fs/jbd2/recovery.c — `jbd2_commit_block_csum_verify()` L430–L446、`jbd2_block_tag_csum_verify()` L469–L486、`jbd2_descriptor_block_csum_verify()` L175–L190
- https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/include/linux/jbd2.h — `jbd2_chksum()` L1799

---

# B. exFAT 规范（Microsoft 官方）

> 来源统一为 Microsoft Learn 官方页面：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification
> 文档定位：**exFAT Revision 1.00 File System Basic Specification**（第七版，2019-08-26；页面 Last updated 2025-07-10）。
> 通用约定（§1.4）：字段**无符号**、默认**小端序**、十六进制以 `h` 后缀表示、字符串**不需要** NUL 结尾。

## B.1 卷结构与引导区

### B-01 exFAT 卷的四大区域（Table 3）
**结论**：卷由 4 个 region 组成：**Main Boot Region**（扇区 0–11）、**Backup Boot Region**（扇区 12–23）、**FAT Region**（从 `FatOffset` 开始，含 1–2 个 FAT）、**Data Region**（含 Cluster Heap 与 Excess Space）。Main Boot Region 内部：Main Boot Sector(0,1 扇区)、Main Extended Boot Sectors(1,8)、Main OEM Parameters(9,1)、Main Reserved(10,1)、Main Boot Checksum(11,1)；Backup 对应为 12、13–20、21、22、23。
**原文摘录**：
> "A volume is the set of all file system structures and data space necessary to store and retrieve user data. All exFAT volumes contain four regions"
> "Main Boot Sector | 0 | 1 … Main Extended Boot Sectors | 1 | 8 … Main OEM Parameters | 9 | 1 … Main Reserved | 10 | 1 … Main Boot Checksum | 11 | 1 … Backup Boot Sector | 12 | 1 … Backup Extended Boot Sectors | 13 | 8 … Backup OEM Parameters | 21 | 1 … Backup Reserved | 22 | 1 … Backup Boot Checksum | 23 | 1"
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#2-volume-structure （§2，Table 3）— L185–L300

### B-02 Main Boot Sector 完整字段偏移表（Table 4，512 字节）
**结论**：Main 与 Backup Boot Sector **结构相同**：

| Field Name | Offset (byte) | Size (bytes) | Comments |
|---|---|---|---|
| JumpBoot | 0 | 3 | mandatory；§3.1.1 |
| FileSystemName | 3 | 8 | mandatory；§3.1.2 |
| MustBeZero | 11 | 53 | mandatory；§3.1.3 |
| PartitionOffset | 64 | 8 | mandatory；§3.1.4 |
| VolumeLength | 72 | 8 | mandatory；§3.1.5 |
| FatOffset | 80 | 4 | mandatory；§3.1.6 |
| FatLength | 84 | 4 | mandatory；§3.1.7 |
| ClusterHeapOffset | 88 | 4 | mandatory；§3.1.8 |
| ClusterCount | 92 | 4 | mandatory；§3.1.9 |
| FirstClusterOfRootDirectory | 96 | 4 | mandatory；§3.1.10 |
| VolumeSerialNumber | 100 | 4 | mandatory；§3.1.11 |
| FileSystemRevision | 104 | 2 | mandatory；§3.1.12 |
| VolumeFlags | 106 | 2 | mandatory；§3.1.13 |
| BytesPerSectorShift | 108 | 1 | mandatory；§3.1.14 |
| SectorsPerClusterShift | 109 | 1 | mandatory；§3.1.15 |
| NumberOfFats | 110 | 1 | mandatory；§3.1.16 |
| DriveSelect | 111 | 1 | mandatory；§3.1.17 |
| PercentInUse | 112 | 1 | mandatory；§3.1.18 |
| Reserved | 113 | 7 | mandatory，保留 |
| BootCode | 120 | 390 | mandatory；§3.1.19 |
| BootSignature | 510 | 2 | mandatory；§3.1.20 |
| ExcessSpace | 512 | 2^BytesPerSectorShift − 512 | mandatory，内容未定义 |

**原文摘录**：
> "The Main Boot Sector contains code for boot-strapping from an exFAT volume and fundamental exFAT parameters which describe the volume structure (see Table 4)."
> "The Backup Boot Sector is a backup of the Main Boot Sector and has the same structure (see Table 4)."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#31-main-and-backup-boot-sector-sub-regions （§3.1，Table 4）— L314–L446

### B-03 Backup Boot Sector 的使用规则
**结论**：Backup Boot Sector 是 Main 的备份，用于 Main Boot Region 不一致时的恢复；除极少见情况（如更新引导指令）外**不应修改**。使用任一 Boot Sector 前，**必须**先验证其 Boot Checksum 并确认所有字段在合法范围内。**Backup Boot Sector 的 `VolumeFlags` 与 `PercentInUse` 必须当作陈旧值（stale）**。
**原文摘录**：
> "The Backup Boot region is a backup of the Main Boot region. It aids recovery of the exFAT volume in the event of the Main Boot region being in an inconsistent state. Except under infrequent circumstances, such as updating boot-strapping instructions, implementations should not modify the contents of the Backup Boot region."
> "Prior to using the contents of either the Main or Backup Boot Sector, implementations shall verify their contents by validating their respective Boot Checksum and ensuring all their fields are within their valid value range."
> "The Backup Boot Sector may aid recovery operations; however, implementations shall treat the contents of the VolumeFlags and PercentInUse fields as stale."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#3-main-and-backup-boot-regions （§3）— L302–L324

### B-04 Extended Boot Sectors / OEM Parameters / Reserved
**结论**：Main/Backup Extended Boot Sectors 各 **8 个扇区**，每扇区结构为 `ExtendedBootCode`（偏移 0，长度 `2^BytesPerSectorShift − 4`）+ `ExtendedBootSignature`（偏移 `2^BytesPerSectorShift − 4`，4 字节）。OEM Parameters 占 **1 个扇区**，含 `Parameters[0..9]`（每个 48 字节，偏移 0、48、…、432）+ `Reserved`（480 起）。Main Reserved / Backup Reserved 各 1 扇区，内容保留。
**原文摘录**：
> "ExtendedBootCode | 0 | 2BytesPerSectorShift – 4 … ExtendedBootSignature | 2BytesPerSectorShift – 4 | 4"
> "Parameters[0] | 0 | 48 … Parameters[9] | 432 | 48 … Reserved | 480 | 2BytesPerSectorShift – 480"
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#32-main-and-backup-extended-boot-sectors-sub-regions （§3.2，Table 6）— L711–L756；#33-main-and-backup-oem-parameters-sub-regions （§3.3）— L758–L995

### B-05 各字段的取值约束（关键）
**结论**：
- `JumpBoot` 合法值：`EBh 76h 90h`（低字节到高字节）。
- `FileSystemName` 合法值：ASCII **`"EXFAT "`，含 3 个尾随空格**（共 8 字节）。
- `MustBeZero` 合法值：**0**（对应 FAT12/16/32 打包 BPB 所占的字节范围，防止老实现误挂载）。
- `BootSignature` 合法值：**`AA55h`**；其他值使该 Boot Sector 无效。
- `BytesPerSectorShift`：**9–12**（512–4096 字节/扇区）。
- `SectorsPerClusterShift`：**0 到 25 − BytesPerSectorShift**（簇最大 32MB）。
- `NumberOfFats`：**1 或 2**（2 仅对 TexFAT 有效）。
- `PercentInUse`：**0–100**，或 **`FFh`** 表示不可用。
- `PartitionOffset` 为 0 时表示**忽略**该字段。
- `FileSystemRevision`：高字节主版本、低字节次版本；本规范描述 **1.00**；实现**应**挂载主版本为 1 的卷，**不应**挂载其他主版本。
**原文摘录**：
> "The valid value for this field is, in ASCII characters, "EXFAT ", which includes three trailing white spaces."
> "The valid value for this field is 0, which helps to prevent FAT12/16/32 implementations from mistakenly mounting an exFAT volume."
> "The valid value for this field is AA55h. Any other value in this field invalidates its respective Boot Sector."
> "At least 9 (sector size of 512 bytes) … At most 12 (sector size of 4096 bytes)"
> "At least 0 (1 sector per cluster) … At most 25 - BytesPerSectorShift, which evaluates to a cluster size of 32MB"
**来源**：§3.1.1 L449、§3.1.2 L455、§3.1.3 L461、§3.1.20 L705、§3.1.14 L651、§3.1.15 L661、§3.1.16 L671、§3.1.18 L687、§3.1.4 L467、§3.1.12 L545 — 同一 URL，锚点 `#311-jumpboot-field` 等

### B-06 `VolumeFlags`（偏移 106，2 字节）与四个标志位
**结论**：`VolumeFlags` 位域：`ActiveFat`（bit0，1 位）、`VolumeDirty`（bit1）、`MediaFailure`（bit2）、`ClearToZero`（bit3）、`Reserved`（bit4 起 12 位）。**该字段不参与 Boot Checksum**。
- `ActiveFat`：0 = First FAT/First Allocation Bitmap 有效；1 = Second FAT/Second Allocation Bitmap 有效（仅 `NumberOfFats == 2` 时可能）。
- `VolumeDirty`：0 = 可能一致；1 = 可能不一致。挂载时若为 1，只有能修复不一致的实现才可以清 0，且必须在确认一致之后。
- `MediaFailure`：1 表示介质报告过读写失败。
- `ClearToZero`：1 表示实现**必须**在修改任何文件系统结构/目录/文件**之前**先把它清 0。
**原文摘录**：
> "ActiveFat | 0 | 1 … VolumeDirty | 1 | 1 … MediaFailure | 2 | 1 … ClearToZero | 3 | 1 … Reserved | 4 | 12"
> "Implementations shall not include this field when computing its respective Main Boot or Backup Boot region checksum."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#3113-volumeflags-field （§3.1.13，Table 5）— L559–L650

---

## B.2 FAT 表与簇链遍历

### B-07 FAT 结构（Table 11）与簇链语义
**结论**：FAT 是"簇索引的单向链表"。除前两个表项外，**每个 FAT 表项恰好对应一个簇**。`FatEntry[0]`（偏移 0，4 字节）：首字节是介质类型（**应为 F8h**），其余 3 字节为 FFh。`FatEntry[1]`（偏移 4）：仅因历史原因存在，合法值 **`FFFFFFFFh`**，实现应初始化但**不应**解释其内容。`FatEntry[2]`（偏移 8）对应 Cluster Heap 的第一个簇；`FatEntry[ClusterCount+1]` 对应最后一个簇，偏移 `(ClusterCount+1)*4`。**`ClusterCount + 1` 永不超过 `FFFFFFF6h`**。
**原文摘录**：
> "A FAT shall describe cluster chains in the Cluster Heap (see Table 11). A cluster chain is a series of clusters which provides space for recording the contents of files, directories, and other file system structures. A FAT represents a cluster chain as a singly-linked list of cluster indices. With the exception of the first two entries, every entry in a FAT represents exactly one cluster."
> "FatEntry[ClusterCount+1] | (ClusterCount + 1) * 4 | 4 … ClusterCount + 1 can never exceed FFFFFFF6h."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#4-file-allocation-table-region （§4，Table 11）— L1029–L1105；#411-fatentry0-field L1107、#412-fatentry1-field L1113

### B-08 FAT 表项取值规则（簇链遍历的终止/跳转条件）
**结论**：`FatEntry[2..ClusterCount+1]` 的合法值：
- **2 到 ClusterCount+1（含）**：指向该簇链中的**下一个** FatEntry；且不得指向链中位于它之前（preceding）的表项（即禁止回边/环）。
- **恰好 `FFFFFFF7h`**：该簇标记为 **"bad"**。
- **恰好 `FFFFFFFFh`**：该簇是簇链的**最后一个簇**；这是任何簇链末项的**唯一**合法值。

重要：**exFAT 的簇分配状态不由 FAT 表示，而由 Allocation Bitmap 表示**（这是与 FAT12/16/32 的关键区别）。
**原文摘录**：
> "The valid range of values for these fields shall be: Between 2 and ClusterCount + 1, inclusively, which points to the next FatEntry in the given cluster chain; the given FatEntry shall not point to any FatEntry which precedes it in the given cluster chain / Exactly FFFFFFF7h, which marks the given FatEntry's corresponding cluster as "bad" / Exactly FFFFFFFFh, which marks the given FatEntry's corresponding cluster as the last cluster of a cluster chain; this is the only valid value for the last FatEntry of any given cluster chain"
> "In an exFAT volume, an Allocation Bitmap (see Section 7.1.5) maintains the record of the allocation state of all clusters. This is a significant difference from exFAT's predecessors (FAT12, FAT16, and FAT32), in which a FAT maintained a record of the allocation state of all clusters in the Cluster Heap."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#413-fatentry2--fatentryclustercount1-fields （§4.1.3）— L1119–L1131；Allocation Bitmap 说明见 §5.1 L1135–L1145

### B-09 `NoFatChain` 标志：连续分配时**不得**遍历 FAT
**结论**：`NoFatChain` 位决定是否使用 FAT：
- `0`：对应 FAT 表项**有效**，实现**必须**解释它们（正常链表遍历）。
- `1`：分配是**一段连续的簇**；对应 FAT 表项**无效**，实现**不得**解释它们；可用公式 `DataLength / (2^SectorsPerClusterShift * 2^BytesPerSectorShift)` **向上取整**直接算出簇数。
  约束：若 `AllocationPossible == 0`，或 `AllocationPossible == 1` 且 `FirstCluster == 0`，则 `NoFatChain` 只能为 0。若 `NoFatChain == 1`，则 `FirstCluster` 必须指向合法簇，且 `DataLength` 不得为 0。
**原文摘录**：
> "NoFatChain … 0, which means the corresponding FAT entries for the allocation's cluster chain are valid and implementations shall interpret them … 1, which means the associated allocation is one contiguous series of clusters; the corresponding FAT entries for the clusters are invalid and implementations shall not interpret them; implementations may use the following equation to calculate the size of the associated allocation: DataLength / (2SectorsPerClusterShift* 2BytesPerSectorShift) rounded up to the nearest integer"
> "If the NoFatChain bit is 1 then FirstCluster must point to a valid cluster in the cluster heap." / "If the NoFatChain bit is 1 then DataLength must not be zero. If the FirstCluster field is zero, then DataLength must also be zero."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#6342-nofatchain-field （§6.3.4.2）— L1598–L1608；§6.3.5/6.3.6 L1610–L1624；§6.4.2.2 L1742–L1744

### B-10 根目录**始终**使用簇链（即使其它对象用 NoFatChain）
**结论**：根目录**总是**由 active FAT 中的簇链描述，等价于 `NoFatChain == 0`；其数据长度**总是**通过加载簇链得出。实现应尽量把根目录首簇放在 Allocation Bitmap 与 Up-case Table 之后的第一个非坏簇。`FirstClusterOfRootDirectory` 合法范围：**2 到 ClusterCount + 1**。
**原文摘录**：
> "The root directory shall always be described with a cluster chain in the active FAT, as if the root directory were described with a directory entry with the GeneralPrimaryFlags field's NoFatChain flag (see section 6.3.4.2) equal to zero. The data length of the root directory shall always be determined by loading the cluster chain."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#3110-firstclusterofrootdirectory-field （§3.1.10）— L529–L537

---

## B.3 目录项（Directory Entry）

### B-11 目录结构：32 字节目录项数组
**结论**：目录是**一串 32 字节的 DirectoryEntry**，`N = 目录所在簇链的字节数 / 32`。一个或多个目录项组成**目录项集（directory entry set）**，描述一个完整对象（文件系统结构、子目录或文件）。
**原文摘录**：
> "Each directory consists of a series of directory entries (see Table 13). One or more directory entries combine into a directory entry set which describes something of interest, such as a file system structure, sub-directory, or file."
> "N, the number of DirectoryEntry fields, is the size, in bytes, of the cluster chain which contains the given directory, divided by the size of a DirectoryEntry field, 32 bytes."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#6-directory-structure （§6，Table 13）— L1196–L1257

### B-12 通用目录项模板（Table 14）
**结论**：所有目录项都派生自该模板，**只有 Microsoft 定义的结构合法**（除 §7.8/§7.9 的 vendor 结构外，exFAT 不允许制造商自定义目录项）：

| Field Name | Offset (byte) | Size (byte) |
|---|---|---|
| EntryType | 0 | 1 |
| CustomDefined | 1 | 19 |
| FirstCluster | 20 | 4 |
| DataLength | 24 | 8 |

**原文摘录**：
> "The Generic DirectoryEntry template provides the base definition for directory entries (see Table 14). All directory entry structures derive from this template and only Microsoft-defined directory entry structures are valid (exFAT does not have provisions for manufacturer-defined directory entry structures except as defined in Section 7.8 and Section 7.9)."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#62-generic-directoryentry-template （§6.2，Table 14）— L1259–L1294

### B-13 `EntryType` 的三种取值模式（bit7 = InUse）
**结论**：`EntryType`（偏移 0，1 字节）有三种模式：
- **`00h`**：**目录结束标记**；该目录项其余字段全部是保留字段；**其后所有目录项也都是结束标记**；结束标记**只在目录项集之外有效**；实现可以按需覆盖它。
- **`01h`–`7Fh`**：**未使用目录项**标记；其余字段未定义；**只在目录项集之外有效**；实现可按需覆盖。该范围对应 `InUse = 0`。
- **`81h`–`FFh`**：**常规目录项**；由 EntryType 内容（Table 15）决定其余布局；**只有这个范围在目录项集内部有效**。对应 `InUse = 1`。
- **`80h` 是无效值**（目的：防止误改 InUse 位而意外把项变成结束标记）。

**原文摘录**：
> "00h, which is an end-of-directory marker … All subsequent directory entries in the given directory also are end-of-directory markers … Between 01h and 7Fh inclusively, which is an unused-directory-entry marker … Between 81h and FFh inclusively, which is a regular directory entry … To prevent modifications to the InUse field (see Section 6.2.1.4) erroneously resulting in an end-of-directory marker, the value 80h is invalid."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#621-entrytype-field （§6.2.1）— L1296–L1328

### B-14 `EntryType` 位域：TypeCode(5) / TypeImportance(1) / TypeCategory(1) / InUse(1)
**结论**：`EntryType` 的位分配（Table 15）：

| Field | Offset (bit) | Size (bits) | 含义 |
|---|---|---|---|
| TypeCode | 0 | 5 | 具体类型码；若 TypeImportance 与 TypeCategory 都为 0，则 TypeCode 的 0 值无效 |
| TypeImportance | 5 | 1 | 0 = **critical**；1 = **benign** |
| TypeCategory | 6 | 1 | 0 = **primary**；1 = **secondary** |
| InUse | 7 | 1 | 0 = 未使用；1 = 常规目录项 |

由 bit 组合可推出（**注意：这个 hex 推导是我基于 §6.2.1 位定义得出的，规范正文只给 TypeCode/TypeImportance/TypeCategory 的十进制值，未直接给各目录项的最终 EntryType 十六进制值**）：`InUse=1` 使 bit7=1，即 0x80 基址；primary/secondary 由 bit6 区分；critical/benign 由 bit5 区分。
**原文摘录**：
> "TypeCode | 0 | 5 … TypeImportance | 5 | 1 … TypeCategory | 6 | 1 … InUse | 7 | 1"
> "0, which means the given directory entry is critical … 1, which means the given directory entry is benign"
> "0, which means the given directory entry is primary … 1, which means the given directory entry is secondary"
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#621-entrytype-field （§6.2.1，Table 15）— L1330–L1398

### B-15 各目录项类型的 TypeCode / TypeImportance / TypeCategory 官方取值
**结论**：规范在每节的 "TypeCode Field" 段落给出 TypeCode 的合法值，并在 TypeImportance 段落给出 0（critical）或 1（benign）。逐项摘录：

| 目录项 | 类别（§7 列表） | TypeCode | TypeImportance | 章节 |
|---|---|---|---|---|
| Allocation Bitmap | Critical primary | **1** | **0** | §7.1.1.1 / §7.1.1.2 |
| Up-case Table | Critical primary | **2** | **0** | §7.2.1.1 / §7.2.1.2 |
| Volume Label | Critical primary | **3** | **0** | §7.3.1.1 / §7.3.1.2 |
| File | Critical primary | **5** | **0** | §7.4.1.1 / §7.4.1.2 |
| Volume GUID | Benign primary | **0** | **1** | §7.5.1.1 / §7.5.1.2 |
| Stream Extension | Critical secondary | **0** | **0** | §7.6.1.1 / §7.6.1.2 |
| File Name | Critical secondary | **1** | **0** | §7.7.1.1 / §7.7.1.2 |
| Vendor Extension | Benign secondary | **0** | **1** | §7.8.1.1 / §7.8.1.2 |
| Vendor Allocation | Benign secondary | **1** | **1** | §7.9.1.1 / §7.9.1.2 |
| TexFAT Padding | Benign primary | **1** | **1** | §7.10 |

**原文摘录**：
> "For an Allocation Bitmap directory entry, the valid value for this field is 1."
> "For the Up-case Table directory entry, the valid value for this field is 2."
> "For the Volume Label directory entry, the valid value for this field is 3."
> "For a File directory entry, the valid value for this field is 5."
> "For the Volume GUID directory entry, the valid value for this field is 0." / "For the Volume GUID directory entry, the valid value for this field is 1."（TypeImportance）
> "For the Stream Extension directory entry, the valid value for this field is 0."
> "For the File Name directory entry, the valid value for this field is 1."
> "For the Vendor Extension directory entry, the valid value for this field is 0." / "…TypeImportance … is 1."
> "For the Vendor Allocation directory entry, the valid value for this field is 1." / "…TypeImportance … is 1."
> "This specification … does not define the TexFAT Padding directory entry. However, its type code is 1 and its type importance is 1."
**来源**：同一 URL — §7.1.1.1 L1842、§7.1.1.2 L1848；§7.2.1.1 L2038、§7.2.1.2 L2044；§7.3.1.1 L5990、§7.3.1.2 L5996；§7.4.1.1 L6115、§7.4.1.2 L6121；§7.5.1.1 L6510、§7.5.1.2 L6516；§7.6.1.1 L6631、§7.6.1.2 L6637；§7.7.1.1 L6761、§7.7.1.2 L6767；§7.8.1.1 L6955、§7.8.1.2 L6961；§7.9.1.1 L7052、§7.9.1.2 L7058；§7.10 L7098–L7100

### B-16 目录项类型总清单（§7 开头官方分类）
**结论**：Revision 1.00 定义的目录项按四类列出：
- **Critical primary**：Allocation Bitmap (§7.1)、Up-case Table (§7.2)、Volume Label (§7.3)、File (§7.4)
- **Benign primary**：Volume GUID (§7.5)、TexFAT Padding (§7.10)
- **Critical secondary**：Stream Extension (§7.6)、File Name (§7.7)
- **Benign secondary**：Vendor Extension (§7.8)、Vendor Allocation (§7.9)
**原文摘录**：
> "Revision 1.00 of the exFAT file system defines the following directory entries: Critical primary — Allocation Bitmap (Section 7.1), Up-case Table (Section 7.2), Volume Label (Section 7.3), File (Section 7.4); Benign primary — Volume GUID (Section 7.5), TexFAT Padding (Section 7.10); Critical secondary — Stream Extension (Section 7.6), File Name (Section 7.7); Benign secondary — Vendor Extension (Section 7.8), Vendor Allocation (Section 7.9)"
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#7-directory-entry-definitions （§7 引言）— L1758–L1788

### B-17 通用 primary 模板（Table 16）
**结论**：primary 目录项必须是一个目录项集的**第一个**项：

| Field Name | Offset (byte) | Size (byte) |
|---|---|---|
| EntryType | 0 | 1 |
| SecondaryCount | 1 | 1 |
| SetChecksum | 2 | 2 |
| GeneralPrimaryFlags | 4 | 2 |
| CustomDefined | 6 | 14 |
| FirstCluster | 20 | 4 |
| DataLength | 24 | 8 |

`SecondaryCount` 取值 0–255（0 表示该 primary 是集合中唯一的项）。`GeneralPrimaryFlags` 位域：`AllocationPossible`(bit0)、`NoFatChain`(bit1)、`CustomDefined`(bit2 起 14 位)。
**原文摘录**：
> "The first directory entry in a directory entry set shall be a primary directory entry. All subsequent directory entries, if any, in the directory entry set shall be secondary directory entries"
> "The SecondaryCount field shall describe the number of secondary directory entries which immediately follow the given primary directory entry."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#63-generic-primary-directoryentry-template （§6.3，Table 16）— L1423–L1524

### B-18 通用 secondary 模板（Table 18）
**结论**：

| Field Name | Offset (byte) | Size (byte) |
|---|---|---|
| EntryType | 0 | 1 |
| GeneralSecondaryFlags | 1 | 1 |
| CustomDefined | 2 | 18 |
| FirstCluster | 20 | 4 |
| DataLength | 24 | 8 |

`GeneralSecondaryFlags` 位域：`AllocationPossible`(bit0)、`NoFatChain`(bit1)、`CustomDefined`(bit2 起 6 位)。
**原文摘录**：
> "AllocationPossible | 0 | 1 … NoFatChain | 1 | 1 … CustomDefined | 2 | 6"
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#64-generic-secondary-directoryentry-template （§6.4，Table 18/19）— L1626–L1756

### B-19 File 目录项（§7.4，Table 27）
**结论**：File 是 **critical primary**；**任何目录**可含 0 个或多个。**有效条件：必须紧跟恰好 1 个 Stream Extension，且至少 1 个 File Name**。

| Field Name | Offset | Size |
|---|---|---|
| EntryType | 0 | 1 |
| SecondaryCount | 1 | 1 |
| SetChecksum | 2 | 2 |
| FileAttributes | 4 | 2 |
| Reserved1 | 6 | 2 |
| CreateTimestamp | 8 | 4 |
| LastModifiedTimestamp | 12 | 4 |
| LastAccessedTimestamp | 16 | 4 |
| Create10msIncrement | 20 | 1 |
| LastModified10msIncrement | 21 | 1 |
| CreateUtcOffset | 22 | 1 |
| LastModifiedUtcOffset | 23 | 1 |
| LastAccessedUtcOffset | 24 | 1 |
| Reserved2 | 25 | 7 |

`FileAttributes`（Table 28）位域：`ReadOnly`(bit0)、`Hidden`(bit1)、`System`(bit2)、`Reserved1`(bit3)、`Directory`(bit4)、`Archive`(bit5)、`Reserved2`(bit6 起 10 位)，前三位与 Directory/Archive 均"符合 MS-DOS 定义"。
**原文摘录**：
> "File directory entries describe files and directories. They are critical primary directory entries and any directory may contain zero or more File directory entries (see Table 27). For a File directory entry to be valid, exactly one Stream Extension directory entry and at least one File Name directory entry must immediately follow the File directory entry"
> "ReadOnly | 0 | 1 … Hidden | 1 | 1 … System | 2 | 1 … Reserved1 | 3 | 1 … Directory | 4 | 1 … Archive | 5 | 1 … Reserved2 | 6 | 10"
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#74-file-directory-entry （§7.4，Table 27/28）— L6020–L6190

### B-20 Stream Extension 目录项（§7.6，Table 33）
**结论**：**critical secondary**，File 目录项集中**恰好 1 个**，且**必须紧跟 File 目录项**：

| Field Name | Offset | Size |
|---|---|---|
| EntryType | 0 | 1 |
| GeneralSecondaryFlags | 1 | 1 |
| Reserved1 | 2 | 1 |
| NameLength | 3 | 1 |
| NameHash | 4 | 2 |
| Reserved2 | 6 | 2 |
| ValidDataLength | 8 | 8 |
| Reserved3 | 16 | 4 |
| FirstCluster | 20 | 4 |
| DataLength | 24 | 8 |

关键语义：`NameLength`（1–255，是后续 File Name 目录项**合计**的 Unicode 字符数，且决定 File Name 目录项的个数）；`ValidDataLength` 描述"用户数据已写到流的多远处"，**该值之后到 DataLength 之间的介质内容是未定义的，读取必须返回 0**；若描述目录，则 `ValidDataLength` 只能等于 `DataLength`，且目录的 `DataLength` 上限为 **256MB**。
**原文摘录**：
> "The Stream Extension directory entry is a critical secondary directory entry in File directory entry sets … The valid number of Stream Extension directory entries in a File directory entry set is 1. Further, this directory entry is valid only if it immediately follows the File directory entry."
> "On the storage media, the data between the valid data length and the data length of the data stream is undefined. Implementations shall return zeroes for read operations beyond the valid data length."
> "If the corresponding File directory entry describes a directory, then the only valid value for this field is equal to the value of the DataLength field."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#76-stream-extension-directory-entry （§7.6，Table 33）— L6556–L6718

### B-21 File Name 目录项（§7.7，Table 34）
**结论**：**critical secondary**；结构仅为 `EntryType`(0,1) + `GeneralSecondaryFlags`(1,1) + `FileName`(2,**30 字节** = 15 个 UTF-16 字符)。多个 File Name 目录项的 `FileName` **按顺序拼接**构成完整文件名。由于每项 15 字符、最多 **17** 个 File Name 项，**最大文件名长度 255 字符**。`AllocationPossible` 对 File Name 项**必须为 0**。未使用的 FileName 字符**应**填 `0000h`。
**原文摘录**：
> "The FileName field shall contain a Unicode string, which is a portion of the file name. In the order File Name directory entries exist in a File directory entry set, FileName fields concatenate to form the file name for the File directory entry set. Given the length of the FileName field, 15 characters, and the maximum number of File Name directory entries, 17, the maximum length of the final, concatenated file name is 255."
> "For the File Name directory entry, the valid value for this field is 0."（AllocationPossible）
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#77-file-name-directory-entry （§7.7，Table 34）— L6719–L6904

### B-22 Volume Label 目录项（§7.3，Table 26）
**结论**：**critical primary**，根目录中**有效个数为 0 到 1**：

| Field Name | Offset | Size |
|---|---|---|
| EntryType | 0 | 1 |
| CharacterCount | 1 | 1 |
| VolumeLabel | 2 | 22 |
| Reserved | 24 | 8 |

（`VolumeLabel` 22 字节 = 11 个 UTF-16 字符）
**原文摘录**：
> "The Volume Label is a Unicode string which enables end users to distinguish their storage volumes. In the exFAT file system, the Volume Label exists as a critical primary directory entry in the root directory (see Table 26). The valid number of Volume Label directory entries ranges from 0 to 1."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#73-volume-label-directory-entry （§7.3，Table 26）— L5945–L6018

### B-23 Volume GUID 目录项（§7.5，Table 32）
**结论**：**benign primary**，根目录中有效个数 0–1：

| Field Name | Offset | Size |
|---|---|---|
| EntryType | 0 | 1 |
| SecondaryCount | 1 | 1 |
| SetChecksum | 2 | 2 |
| GeneralPrimaryFlags | 4 | 2 |
| VolumeGuid | 6 | 16 |
| Reserved | 22 | 10 |

**原文摘录**：
> "The Volume GUID directory entry contains a GUID which enables implementations to uniquely and programmatically distinguish volumes. The Volume GUID exists as a benign primary directory entry in the root directory (see Table 32). The valid number of Volume GUID directory entries ranges from 0 to 1."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#75-volume-guid-directory-entry （§7.5，Table 32）— L6455–L6554

### B-24 Vendor Extension / Vendor Allocation（§7.8 / §7.9）
**结论**：两者都是 **benign secondary**。Vendor Extension（Table 36）：`EntryType`(0,1)、`GeneralSecondaryFlags`(1,1)、`VendorGuid`(2,**16**)、`VendorDefined`(18,2)、`FirstCluster`(20,4)、`DataLength`(24,8)。Vendor Allocation 结构见 §7.9（Table 37 为 GUID 字节布局）。TypeCode 分别为 **0** 与 **1**，TypeImportance 均为 **1**。
**原文摘录**：
> "For the Vendor Extension directory entry, the valid value for this field is 0." / "For the Vendor Allocation directory entry, the valid value for this field is 1."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#78-vendor-extension-directory-entry （§7.8）— L6906–L6991；#79-vendor-allocation-directory-entry （§7.9）— L6993–L7096

---

## B.4 分配位图（Allocation Bitmap）

### B-25 位图的位置：根目录中的 critical primary 目录项
**结论**：Allocation Bitmap **位于 Cluster Heap 中**，并由**根目录**中的一个 **critical primary** 目录项描述（Table 20）：

| Field Name | Offset | Size |
|---|---|---|
| EntryType | 0 | 1 |
| BitmapFlags | 1 | 1 |
| Reserved | 2 | 18 |
| FirstCluster | 20 | 4 |
| DataLength | 24 | 8 |

位图的**有效目录项个数由 `NumberOfFats` 决定**：`NumberOfFats == 1` → 恰好 1 个（且必须描述 First Allocation Bitmap）；`NumberOfFats == 2` → 恰好 2 个（一个 First、一个 Second）。
`BitmapFlags` 位域：`BitmapIdentifier`(bit0)、`Reserved`(bit1 起 7 位)；`BitmapIdentifier` 0 = First、1 = Second（仅 NumberOfFats==2 时可能）。**First Bitmap 与 First FAT 配套，Second Bitmap 与 Second FAT 配套**；由 `ActiveFat` 决定哪套生效。
**原文摘录**：
> "In the exFAT file system, a FAT does not describe the allocation state of clusters; rather, an Allocation Bitmap does. Allocation Bitmaps exist in the Cluster Heap (see Section 7.1.5) and have corresponding critical primary directory entries in the root directory (see Table 20)."
> "The NumberOfFats field determines the number of valid Allocation Bitmap directory entries in the root directory."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#71-allocation-bitmap-directory-entry （§7.1，Table 20/21）— L1790–L1903

### B-26 位图语义：一位一簇，**最低位在前**
**结论**：位图中每一位表示对应簇是否可分配。位图**从最低簇号到最高簇号**表示：`BitmapEntry[2]` 对应 Cluster Heap 的第一个簇，`BitmapEntry[ClusterCount+1]` 对应最后一个簇（**簇号从 2 开始**，出于历史原因）。**位图的第一个位是第一个字节的最低位（LSB）**。取值：**0 = 可分配**；**1 = 不可分配**（可能已被分配，或 active FAT 标记为 bad）。位图末尾超出 `ClusterCount` 的部分（长度 `DataLength*8 − ClusterCount` 位）是**保留**的。
**原文摘录**：
> "An Allocation Bitmap records the allocation state of the clusters in the Cluster Heap. Each bit in an Allocation Bitmap indicates whether its corresponding cluster is available for allocation or not. / An Allocation Bitmap represents clusters from lowest to highest index (see Table 22). For historical reasons, the first cluster has index 2."
> "Note: The first bit in the bitmap is the lowest-order bit of the first byte."
> "0, which describes the corresponding cluster as available for allocation / 1, which describes the corresponding cluster as not available for allocation (a cluster allocation may already consume the corresponding cluster or the active FAT may describe the corresponding cluster as bad)"
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#715-allocation-bitmap （§7.1.5，Table 22）— L1905–L1980

---

## B.5 簇堆 / Data Region 布局与计算公式

### B-27 Cluster Heap 组织与簇号起点 = 2
**结论**：Cluster Heap 结构极简：**每连续 `2^SectorsPerClusterShift` 个扇区构成一个簇**。**Cluster Heap 的第一个簇索引是 2**，直接对应 `FatEntry[2]`。`Cluster[2]` 起始扇区 = `ClusterHeapOffset`；`Cluster[ClusterCount+1]` 起始扇区 = `ClusterHeapOffset + (ClusterCount − 1) * 2^SectorsPerClusterShift`。
**原文摘录**：
> "The Cluster Heap's structure is very simple (see Table 12); each consecutive series of sectors describes one cluster, as the SectorsPerClusterShift field defines. Importantly, the first cluster of the Cluster Heap has index two, which directly corresponds to the index of FatEntry[2]."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#51-cluster-heap-sub-region （§5.1，Table 12）— L1135–L1194

### B-28 `ClusterCount` 计算公式（官方原式）
**结论**：`ClusterCount` 合法值取以下两者的**较小值**：
1. `(VolumeLength − ClusterHeapOffset) / 2^SectorsPerClusterShift`，**向下取整** —— 即从 Cluster Heap 起点到卷尾能容纳的簇数；
2. `2^32 − 11` —— 一个 FAT 能描述的最大簇数。

由此派生：`FatLength` 至少为 `(ClusterCount + 2) * 2^2 / 2^BytesPerSectorShift` 向上取整（保证 FAT 有足够表项）。规范**建议** Cluster Heap 不超过 `2^24 − 2` 个簇，但实现**必须**能处理最多 `2^32 − 11` 个簇。
**原文摘录**：
> "The valid value for this field shall be the lesser of the following: (VolumeLength - ClusterHeapOffset) / 2SectorsPerClusterShift rounded down to the nearest integer, which is exactly the number of clusters which can fit between the beginning of the Cluster Heap and the end of the volume / 2^32 - 11, which is the maximum number of clusters a FAT can describe"
> "This specification recommends no more than 2^24 - 2 clusters in the Cluster Heap. However, implementations shall be able to handle volumes with up to 2^32 - 11 clusters in the Cluster Heap."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#319-clustercount-field （§3.1.9）— L517–L527

### B-29 `FatLength` / `FatOffset` / `ClusterHeapOffset` 约束（官方原式）
**结论**：
- `FatOffset`：**≥ 24**（Main+Backup Boot 区占用），**≤ ClusterHeapOffset − FatLength*NumberOfFats**。
- `FatLength`：**≥ (ClusterCount + 2) * 2^2 / 2^BytesPerSectorShift 向上取整**；**≤ (ClusterHeapOffset − FatOffset) / NumberOfFats 向下取整**。
- `ClusterHeapOffset`：**≥ FatOffset + FatLength*NumberOfFats**；**≤ min(2^32 − 1, VolumeLength − ClusterCount * 2^SectorsPerClusterShift)**。
- `VolumeLength`：**≥ 2^20 / 2^BytesPerSectorShift**（最小 1MB）；**≤ 2^64 − 1**；但若 Excess Space 为 0，则上限为 `ClusterHeapOffset + (2^32 − 11) * 2^SectorsPerClusterShift`。
**原文摘录**：
> "The valid range of values for this field shall be: At least (ClusterCount + 2) * 2^2/ 2^BytesPerSectorShift rounded up to the nearest integer … At most (ClusterHeapOffset - FatOffset) / NumberOfFats rounded down to the nearest integer"
> "At least FatOffset + FatLength * NumberOfFats … At most 2^32- 1 or VolumeLength - (ClusterCount * 2SectorsPerClusterShift), whichever calculation is less"
**来源**：§3.1.6 L485–L493、§3.1.7 L495–L505、§3.1.8 L507–L515、§3.1.5 L473–L483 — 同一 URL

### B-30 Data Region 的完整扇区账目（Table 3 的公式部分）
**结论**：Data Region 由 `Cluster Heap Alignment`（从 `FatOffset + FatLength*NumberOfFats` 开始，长度 `ClusterHeapOffset − (…)`，内容未定义）+ `Cluster Heap`（从 `ClusterHeapOffset` 开始，长度 `ClusterCount * 2^SectorsPerClusterShift`）+ `Excess Space`（从 `ClusterHeapOffset + ClusterCount*2^SectorsPerClusterShift` 开始，长度 `VolumeLength − (…)`，内容未定义）组成。同理 FAT Region = `FAT Alignment`（扇区 24 到 `FatOffset`）+ `First FAT` + `Second FAT`（`FatLength * (NumberOfFats − 1)`）。
**原文摘录**：
> "Cluster Heap Alignment | FatOffset + FatLength * NumberOfFats | ClusterHeapOffset – (FatOffset + FatLength * NumberOfFats) … Cluster Heap | ClusterHeapOffset | ClusterCount * 2SectorsPerClusterShift … Excess Space | ClusterHeapOffset + ClusterCount * 2SectorsPerClusterShift | VolumeLength – (ClusterHeapOffset + ClusterCount * 2SectorsPerClusterShift)"
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#2-volume-structure （§2，Table 3）— L259–L300

### B-31 文件系统容量限制（§9）
**结论**：扇区 512–4096 字节；簇 1 扇区–32MB；**Cluster Heap 下限 = `2 + NumberOfFats` 个簇**（即 3 或 4 个簇：根目录 + 位图 + up-case 表，加第二个位图）；**上限 = `2^32 − 11` 簇**；**卷下限 1MB**、上限 `2^64 − 1` 扇区（约 64ZB），但**推荐**上限约 512TB；**目录上限 256MB**（最多 8,388,608 个目录项；按最小 3 项目录项集算可容纳 2,796,202 个文件）。
**原文摘录**：
> "The lower Cluster Heap size limit is a function of the lower size limit of each of the basic file system structures which reside in the Cluster Heap. … Therefore, the lower limit is: 2 + NumberOfFats clusters, which evaluates to either 3 or 4 clusters"
> "The DataLength field of the Stream Extension directory entry defines the lower and upper directory size limits (lower limit: 0 bytes; upper limit: 256MB). This means a directory may host up to 8,388,608 directory entries (each directory entry consumes 32 bytes). Given the smallest possible File directory entry set, three directory entries, a directory may host up to 2,796,202 files."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#9-file-system-limits （§9.1–§9.5）— L7158–L7184

---

## B.6 校验和：三个算法的精确实现

### B-32 三个校验和算法的共同形式（旋转 + 加字节）
**结论**：exFAT 的三处校验和（Boot、EntrySet、Table）都是**同一个位运算模板**，仅**位宽**与**跳过规则**不同：
```
Checksum = ((Checksum & 1) ? (1 << (N-1)) : 0) + (Checksum >> 1) + byte
```
即：若当前校验和的**最低位为 1**，右移后把**最高位（第 N−1 位）置 1**（相当于 1 位循环右移），然后**加上**当前字节。**不是 XOR，不是 CRC 多项式除法**——规范中没有给出"多项式"，只有一个 1 位循环右移加字节的累加。初始值恒为 **0**。**注意"加"是普通无符号加法（会进位），不是异或。**

### B-33 Boot Sector 校验和（精确算法 + 跳过偏移）
**结论**：Boot Checksum 子区域存放**4 字节校验和的重复模式**，填满整个子区域（1 个扇区）。**计算范围 = 该 Boot Region 的全部 11 个扇区**（`BytesPerSector * 11` 字节），**但跳过 3 个字节：索引 106、107（`VolumeFlags` 的 2 字节）与 112（`PercentInUse` 的 1 字节）**。位宽 **32 位**。官方 C 代码：
```
UInt32 BootChecksum(UCHAR *Sectors, USHORT BytesPerSector)
{
    UInt32 NumberOfBytes = (UInt32)BytesPerSector * 11;
    UInt32 Checksum = 0;
    UInt32 Index;
    for (Index = 0; Index < NumberOfBytes; Index++)
    {
        if ((Index == 106) || (Index == 107) || (Index == 112))
        {
            continue;
        }
        Checksum = ((Checksum&1) ? 0x80000000 : 0) + (Checksum>>1) + (UInt32)Sectors[Index];
    }
    return Checksum;
}
```
注意：官方同时说明，实现可以在**不更新 Boot Checksum** 的情况下单独更新 `VolumeFlags`/`PercentInUse`——因为校验和**特意排除了这两个字段**。
**原文摘录**：
> "The Main and Backup Boot Checksums each contain a repeating pattern of the four-byte checksum of the contents of all other sub-regions in their respective Boot regions. The checksum calculation shall not include the VolumeFlags and PercentInUse fields in their respective Boot Sector (see Figure 1). The repeating pattern of the four-byte checksum fills its respective Boot Checksum sub-region from the beginning to the end of the sub-region."
> "However, implementations may update either the VolumeFlags or PercentInUse fields without updating their respective Boot Checksum (the checksum specifically excludes these two fields)."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#34-main-and-backup-boot-checksum-sub-regions （§3.4，Figure 1）— L997–L1027

### B-34 目录项集校验和 `SetChecksum`（精确算法 + 跳过偏移）
**结论**：`SetChecksum` 覆盖**整个目录项集**（主项 + 全部次项），**但排除 `SetChecksum` 字段自身的 2 字节**。位宽 **16 位**。官方 C 代码：
```
UInt16 EntrySetChecksum(UCHAR *Entries, UCHAR SecondaryCount)
{
    UInt16 NumberOfBytes = ((UInt16)SecondaryCount + 1) * 32;
    UInt16 Checksum = 0;
    UInt16 Index;
    for (Index = 0; Index < NumberOfBytes; Index++)
    {
        if ((Index == 2) || (Index == 3))
        {
            continue;
        }
        Checksum = ((Checksum&1) ? 0x8000 : 0) + (Checksum>>1) + (UInt16)Entries[Index];
    }
    return Checksum;
}
```
即字节范围 `[(SecondaryCount + 1) * 32]`，**跳过索引 2 和 3**（`SetChecksum` 位于 primary 的偏移 2–3）。**实现必须先验证该字段有效，才能使用该集合中任何其他目录项**。
**原文摘录**：
> "The SetChecksum field shall contain the checksum of all directory entries in the given directory entry set. However, the checksum excludes this field (see Figure 2). Implementations shall verify the contents of this field are valid prior to using any other directory entry in the given directory entry set."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#633-setchecksum-field （§6.3.3，Figure 2）— L1525–L1552

### B-35 Up-case Table 校验和 `TableChecksum`（精确算法）
**结论**：`TableChecksum` 覆盖 **up-case table 的 `DataLength` 个字节**（无跳过），位宽 **32 位**，初值 0。官方 C 代码：
```
UInt32 TableChecksum(UCHAR *Table, UInt64 DataLength)
{
    UInt32 Checksum = 0;
    UInt64 Index;
    for (Index = 0; Index < DataLength; Index++)
    {
        Checksum = ((Checksum&1) ? 0x80000000 : 0) + (Checksum>>1) + (UInt32)Table[Index];
    }
    return Checksum;
}
```
说明：`TableChecksum` 的值**始终与实际存放在卷上的形式一致**——up-case table 可能是**压缩**或**未压缩**格式，两种都**必须**能解释；格式化时**应**写入压缩格式，此时 `TableChecksum` 的参考值为 **`E619D30Dh`**。
**原文摘录**：
> "The TableChecksum field contains the checksum of the Up-case Table (which the FirstCluster and DataLength fields describe). Implementations shall verify the contents of this field are valid prior to using the Up-case Table."
> "The value of the TableChecksum field always conforms to how the up-case table exists on the volume, which may be in either compressed or uncompressed format."
> "When formatting a volume, implementations should record the recommended up-case table in compressed format (see Table 25), for which the value of the TableChecksum field is E619D30Dh."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#722-tablechecksum-field （§7.2.2，Figure 3）— L2054–L2076；压缩格式与 `E619D30Dh` 见 L2277–L2282

### B-36 `NameHash` 校验和（第 4 个同族算法，16 位）
**结论**：`NameHash` 也是同一模板：对**已 up-case 的文件名**的 `NameLength * 2` 个**字节**（UTF-16 的小端字节序列）以 **16 位**宽度累加。**注意它对"字节"迭代而不是"字符"迭代**，因此 `NumberOfBytes = NameLength * 2`。`NameHash` 只能**确定性地证明不匹配**；实现**必须**用 up-case 后的文件名再做一次比较来确认匹配。
**原文摘录**：
> "The NameHash field shall contain a 2-byte hash (see Figure 4) of the up-cased file name. … Importantly, the NameHash provides a sure verification of a mismatch. Implementations shall verify all NameHash matches with a comparison of the up-cased file name."
> "UCHAR * Buffer = (UCHAR *)FileName; UInt16 NumberOfBytes = (UInt16)NameLength * 2; UInt16 Hash = 0; … Hash = ((Hash&1) ? 0x8000 : 0) + (Hash>>1) + (UInt16)Buffer[Index];"
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#764-namehash-field （§7.6.4，Figure 4）— L6673–L6696

---

## B.7 时间戳格式

### B-37 Timestamp 位域（Table 29，32 位 = 2 秒精度）
**结论**：Timestamp 字段是 **32 位**的本地日期时间，**2 秒精度**：

| Field Name | Offset (bit) | Size (bits) | 取值 |
|---|---|---|---|
| DoubleSeconds | 0 | 5 | 0–29（代表 0–58 秒，**2 秒倍数**） |
| Minute | 5 | 6 | 0–59 |
| Hour | 11 | 5 | 0–23 |
| Day | 16 | 5 | 1 – 当月最后一天 |
| Month | 21 | 4 | 1–12 |
| Year | 25 | 7 | **相对 1980 年**：0 = 1980，127 = 2107 |

与 DOS/FAT 时间戳布局一致（秒/2 在最低 5 位、分 6 位、时 5 位、日 5 位、月 4 位、年 7 位），**但没有单独的"秒"位**，只有 2 秒粒度的 `DoubleSeconds`。
**原文摘录**：
> "Timestamp fields describe both local date and time, down to a two-second resolution (see Table 29)."
> "DoubleSeconds | 0 | 5 … Minute | 5 | 6 … Hour | 11 | 5 … Day | 16 | 5 … Month | 21 | 4 … Year | 25 | 7"
> "The Year field shall describe the year portion of the Timestamp field, relative to the year 1980. This field represents the year 1980 with the value 0 and the year 2107 with the value 127."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#748-timestamp-fields （§7.4.8，Table 29）— L6219–L6320

### B-38 `10msIncrement`（亚秒精度）与 `UtcOffset`
**结论**：
- **`10msIncrement`**（1 字节）：为对应 Timestamp 提供额外的 10 毫秒精度，取值 **0–199**（代表 0–1990 毫秒）。它**补充**在 2 秒粒度的 Timestamp 之上。
- **`UtcOffset`**（1 字节，Table 30）：`OffsetFromUtc`（bit0 起 **7 位**，**有符号**，单位 15 分钟）+ `OffsetValid`（bit7，1 位）。
  - `OffsetFromUtc` 编码：`00h` = UTC、`01h` = UTC+00:15、…、`3Fh` = UTC+15:45；`7Fh` = **−1** = UTC−00:15（即 `7Fh` 及以下为负偏移，以补码表示 7 位有符号数）。
  - `OffsetValid = 0` 表示偏移无效（此时 `OffsetFromUtc` 应为 `00h`），实现**必须**按"与当前本地时间相同的 UTC 偏移"处理该 Timestamp 与 `10msIncrement`；`OffsetValid = 1` 表示有效。
**原文摘录**：
> "10msIncrement fields shall provide additional time resolution to their corresponding Timestamp fields in ten-millisecond multiples. … At least 0, which represents 0 milliseconds / At most 199, which represents 1990 milliseconds"
> "OffsetFromUtc | 0 | 7 … OffsetValid | 7 | 1"
> "3Fh | 63 | Local date and time is UTC + 15:45 … 00h | 0 | Local date and time is UTC … 7Fh | -1 | Local date and time is UTC – 00:15"
> "If this field contains the value 0, then implementations shall treat the Timestamp and 10msIncrement fields as having the same UTC offset as the current local date and time."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#749-10msincrement-fields （§7.4.9）L6322–L6330；#7410-utcoffset-fields （§7.4.10，Table 30）L6332–L6453

### B-39 三组时间戳的字段组合
**结论**：File 目录项存三组时间：**创建**（`CreateTimestamp` 0x8 + `Create10msIncrement` 0x14 + `CreateUtcOffset` 0x16）、**最后修改**（`LastModifiedTimestamp` 0xC + `LastModified10msIncrement` 0x15 + `LastModifiedUtcOffset` 0x17）、**最后访问**（`LastAccessedTimestamp` 0x10 + `LastAccessedUtcOffset` 0x18，**无 10msIncrement**）。创建时间字段**必须**在创建目录项集时设置。
**原文摘录**：
> "In combination, the CreateTimestamp and CreateTime10msIncrement fields shall describe the local date and time the given file/directory was created. The CreateUtcOffset field describes the offset of local date and time from UTC. Implementations shall set these fields upon creation of the given directory entry set."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#745-createtimestamp-create10msincrement-and-createutcoffset-fields （§7.4.5）— L6191–L6196

---

## B.8 文件删除、簇分配与释放的官方流程

### B-40 创建/修改时的推荐写顺序（官方明确规定）
**结论**：创建新目录项或修改簇分配时，**应**按此顺序：
1. 置 `VolumeDirty = 1`
2. 按需更新 **active FAT**
3. 更新 **active Allocation Bitmap**
4. 按需创建或更新**目录项**
5. 若第一步之前 `VolumeDirty` 为 0，则清 `VolumeDirty = 0`
**原文摘录**：
> "When creating new directory entries or modifying cluster allocations, implementations should generally follow this writing order: Set the value of the VolumeDirty field to 1 / Update the active FAT, if necessary / Update the active Allocation Bitmap / Create or update the directory entry, if necessary / Clear the value of the VolumeDirty field to 0, if its value prior to the first step was 0"
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#81-recommended-write-ordering （§8.1）— L7104–L7116

### B-41 删除 / 释放簇时的推荐写顺序（**与创建顺序不同！**）
**结论**：删除目录项或释放簇分配时，**应**按此顺序（注意：**目录项先删、再改 FAT、最后改位图**——与创建顺序的第 2/3/4 步**相反**）：
1. 置 `VolumeDirty = 1`
2. **删除或更新目录项**（按需）
3. 按需更新 **active FAT**
4. 更新 **active Allocation Bitmap**
5. 若第一步之前 `VolumeDirty` 为 0，则清 `VolumeDirty = 0`

> ⚠ **以下为本记录的工程推断，非规范原文**：这个"先删目录项"的顺序使得即使在第 2 步之后崩溃，文件已不可见，其簇虽仍标记为占用但不会造成数据损坏（只泄漏空间，可由检查工具回收）；反之若先释放簇再删目录项，崩溃会产生"目录项指向已释放簇"的危险状态。**规范本身并未给出这段因果解释**，只规定了写顺序。
**原文摘录**：
> "When deleting directory entries or freeing cluster allocations, implementations should follow this writing order: Set the value of the VolumeDirty field to 1 / Delete or update the directory entry, if necessary / Update the active FAT, if necessary / Update the active Allocation Bitmap / Clear the value of the VolumeDirty field to 0, if its value prior to the first step was 0"
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#81-recommended-write-ordering （§8.1）— L7118–L7128

### B-42 删除目录/目录项集时必须释放的簇（含无法识别的项）
**结论**：删除时的强制性规则：
- **不认识的 benign primary 项**：平时**不得**修改其内容或其簇分配；**但在删除目录时（且仅在删除目录时）**，实现**必须**删除这些项并**释放其全部簇分配**。
- **不认识的 critical secondary 项**：其存在使**整个目录项集**变成"不可识别"。删除这类集合时，**必须**释放这些项关联的全部簇分配；若该集合描述的是目录，实现**可以**进入、枚举、删除其中项、或移动到其他目录，但**不得**修改（除删除外）、不得新建、不得打开（除遍历枚举外）。
- **不认识的 benign secondary 项**：应被忽略；删除目录项集时，**必须**释放其关联的全部簇分配。
**原文摘录**：
> "Implementations shall not modify unrecognized benign primary directory entries or their associated cluster allocations. However, when deleting a directory, and only when deleting a directory, implementations shall delete unrecognized benign primary directory entries and free all associated cluster allocations, if any."
> "The presence of one or more unrecognized critical secondary directory entries in a directory entry set renders the entire directory entry set unrecognized. When deleting a directory entry set which contains one or more unrecognized critical secondary directory entries, implementations shall free all cluster allocations, if any, associated with unrecognized critical secondary directory entries."
> "When deleting a directory entry set, implementations shall free all cluster allocations, if any, associated with unrecognized benign secondary directory entries."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#82-implications-of-unrecognized-directory-entries （§8.2）— L7130–L7156

### B-43 卷一致性判定的官方口径（VolumeDirty 的完整规则）
**结论**：`VolumeDirty = 1` 表示"卷**可能**处于不一致状态"。语义要点：
- 实现遇到**自己无法解决**的元数据不一致时，**应**置 1。
- 挂载时若发现为 1，**只有能够修复不一致的实现**才可以清 0，且**必须在确认文件系统一致之后**才清。
- 挂载时若发现为 0，实现**应**在更新元数据**之前**置 1、**之后**清 0（与 §8.1 的推荐写顺序呼应）。
  注意这里规范用的是 "probably"（可能），因此**不能**把 `VolumeDirty == 0` 当作"绝对一致"的证明。
**原文摘录**：
> "The VolumeDirty field shall describe whether the volume is dirty or not, as follows: 0, which means the volume is probably in a consistent state / 1, which means the volume is probably in an inconsistent state"
> "If, upon mounting a volume, the value of this field is 1, only implementations which resolve file system metadata inconsistencies may clear the value of this field to 0. Such implementations shall only clear the value of this field to 0 after ensuring the file system is in a consistent state."
**来源**：https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification#31132-volumedirty-field （§3.1.13.2）— L613–L624

---

# C. 未查到的条目（明确声明）

以下内容**在本次实际下载的官方文档中未查到**，或官方文档只给出部分信息。按要求**不做推测性补全**：

| 编号 | 条目 | 状态 |
|---|---|---|
| N-1 | ext4 的 `EE_MAGIC` / `EI_MAGIC` 这两个**具体符号名** | **未查到**。官方文档只定义单一 `eh_magic = 0xF30A`；内核 7.4.0-rc6 的 `fs/ext4/ext4_extents.h` 只有 `EXT4_EXT_MAGIC`（0xf30a）、`fs/ext4/ext4.h` 无此名；e2fsprogs `lib/ext2fs/ext3_extents.h` 只有 `EXT3_EXT_MAGIC`（0xf30a）、`lib/ext2fs/ext2_fs.h` 无此名。**不排除该名称来自其他实现（如某些教学/第三方代码），但不在官方规范与官方源码中。** |
| N-2 | ext4 日志（JBD2）**恢复算法的成文步骤列表** | **官方 ext4 文档（§3.6）中未查到**。该章只描述磁盘格式与"无 commit/校验和不符则丢弃该事务"一句。恢复步骤的权威依据是**内核源码** `fs/jbd2/recovery.c` 的 `jbd2_journal_recover()` / `do_one_pass()` / `jbd2_do_replay()` / `scan_revoke_records()`，本记录 A-67…A-76 即据此逐行摘录。**若要求"官方规范文本"层面的步骤，答案是：无此文档。** |
| N-3 | ext4 `s_log_block_size` / `s_log_cluster_size` 的**取值→大小对照表** | **文档中未给表**，只给幂公式 `2^(10 + s_log_block_size)`。块大小范围（1KiB–64KiB）在 §2.1 单独给出。本记录未自行编造对照表。 |
| N-4 | ext4 `metadata_csum` 下 **`s_checksum_type` 的其他算法** | 官方明确"**唯一合法值 1（crc32c）**"，因此**不存在**其他算法可选。这不是"未查到"，而是"官方规定只有一种"。 |
| N-5 | exFAT 各目录项的**最终 EntryType 十六进制值**（如 `0x85`、`0xC0`、`0xC1`、`0x81`、`0x82`、`0x83`、`0xA0`、`0xE0`、`0xE1`） | **规范正文未直接给出这些 hex 值**。规范只给 `TypeCode`/`TypeImportance`/`TypeCategory`/`InUse` 的**位域与十进制取值**（§6.2.1，Table 15），由位组合可推导出 hex（本记录 B-15 已给出逐项 TypeCode/TypeImportance）。**Linux 内核 `fs/exfat/exfat_raw.h` 中的 `EXFAT_BITMAP 0x81`、`EXFAT_UPCASE 0x82`、`EXFAT_VOLUME 0x83`、`EXFAT_FILE 0x85`、`EXFAT_GUID 0xA0`、`EXFAT_STREAM 0xC0`、`EXFAT_NAME 0xC1`、`EXFAT_VENDOR_EXT 0xE0`、`EXFAT_VENDOR_ALLOC 0xE1` 与位域推导完全吻合**，但这是**驱动实现**而非规范原文，故仅作交叉验证、不作为"规范原文"引用。 |
| N-6 | exFAT 校验和的**多项式** | **规范中不存在多项式**。三个校验和（Boot/EntrySet/Table）均为"1 位循环右移 + 无符号加字节"的累加，初值 0，无生成多项式。任务描述中的"含多项式"与官方实现不符，**以官方 C 代码为准**（B-33/B-34/B-35 给出原文代码）。 |
| N-7 | exFAT 规范的**PDF/DOCX 官方下载链接** | **未查到**。Microsoft Learn 页面为 HTML 单页全文（本记录即基于该页），页面内未见指向 PDF/DOCX 的下载链接。 |
| N-8 | exFAT 的 **"文件删除"独立章节** | **规范没有独立的"删除文件"流程章节**。删除相关规则分散在 §8.1（推荐写顺序）与 §8.2（不可识别目录项的处理）；**簇分配/释放的具体算法（如何选簇、如何维护位图）规范未规定**，只规定位图语义（§7.1.5）与写顺序（§8.1）。本记录 B-40…B-43 即全部可查证内容，**未编造分配算法**。 |
| N-9 | ext4 **inode 校验和在 `s_creator_os != Linux` 时的行为** | 官方文档只说"against the FS UUID, the inode number, and the inode structure"；内核实现**额外要求** `s_creator_os == EXT4_OS_LINUX` 才校验（`ext4_inode_csum_verify()` 首行）。文档未说明非 Linux 创建者的处理方式，**故不推断**。 |

---

# D. 统计

## D.1 条目数（机读校验）

| 类别 | 数量 | 编号范围 |
|---|---|---|
| A 部分（ext4） | **95** | A-01 … A-95，连续无缺号 |
| B 部分（exFAT） | **43** | B-01 … B-43，连续无缺号 |
| **合计（查证到的条目）** | **138** | — |
| C 部分（未查到清单） | **9** | N-1 … N-9 |

计数方式（可复现）：`grep -c '^### A-' manual-ext4-exfat.md` → 95；`grep -c '^### B-' manual-ext4-exfat.md` → 43；`grep -c '^### ' manual-ext4-exfat.md` → 138。

## D.2 未能查到的条目（9 条）

N-1 ～ N-9，详见 C 部分表格。其中**三条是对原始任务假设的直接纠正**，实现时必须注意：

| 编号 | 原始任务假设 | 官方实际情况 |
|---|---|---|
| **N-2** | ext4 文档中应有"恢复（replay）的官方算法步骤" | **ext4 官方文档没有成文的恢复步骤**。§3.6 只讲磁盘格式。权威依据是内核源码 `fs/jbd2/recovery.c`（本记录 A-66…A-76 逐行摘录其算法）。 |
| **N-5** | exFAT EntryType 有官方 hex 编码表 | **规范只给位域**（TypeCode 5 位 / TypeImportance / TypeCategory / InUse）与十进制 TypeCode，**不给 hex 值**。hex 需由位组合推导；内核 `fs/exfat/exfat_raw.h` 的 `0x85/0xC0/0xC1/0x81/0x82/0x83/0xA0/0xE0/0xE1` 与推导吻合，但那是驱动实现、非规范原文。 |
| **N-6** | exFAT 校验和"含多项式" | **规范中没有任何多项式**。Boot / EntrySet / Table 三个校验和都是"最低位为 1 则右移后置最高位，再**无符号加**当前字节"的 1 位循环右移累加，初值 0。任务描述的"多项式、旋转"中，**旋转存在、多项式不存在**。 |

## D.3 编号说明

编号采用"A-01…A-95 / B-01…B-43"连续编号，**无重复、无空号**。文档内所有交叉引用（如"A-67"、"B-15"）均指向实际存在的条目。
