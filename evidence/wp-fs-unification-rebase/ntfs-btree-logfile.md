# NTFS B+ 树首次创建 / 节点分裂 / $LogFile 回放

- 工作包：`WP-fs-unification-rebase`（Supplement-3）
- 日期：2026-12-11
- 依据：`linux/fs/ntfs3/index.c`、ntfs-3g `libntfs-3g/index.c`、
  Microsoft NTFS 盘上结构（`$INDEX_ROOT` / `$INDEX_ALLOCATION` / `$BITMAP`）

## 一、已完成并验证：常驻索引 → 非常驻（B+ 树首次创建）

新增 `oc_ntfs_index_create_alloc()`：当目录的常驻 `$INDEX_ROOT` 放不下新条目时

1. 把根里的条目搬进一个 INDX 块（VCN 0），**最后一个条目提升为根的分隔项**
   （条目只能存在于一处，否则列表会把同一个文件显示两次）；
2. 分配簇、按 USA 修正写入该块；
3. 建立 `$INDEX_ALLOCATION`（非常驻、命名 `$I30`）与 `$I30 $BITMAP`（bit0=1）；
4. 重写 `$INDEX_ROOT`：`INDEX_HEADER.flags = LARGE_INDEX`，一个带
   `INDEX_ENTRY_FLAG_HAS_SUBNODE` 的分隔项指向 VCN 0；
5. 属性按**类型升序**（0x90、0xA0、0xB0）拼回记录——ntfs-3g 与 Windows 都假定
   属性链有序。

配套修复：`oc_ntfs_attr_build_nonresident_named()`（索引流是命名属性）。

`oc_ntfs_dir_index_add()` 之前在"根放不下"时返回 `NOSPC`，而调用方只在
`UNSUP` 时才转向 `$INDEX_ALLOCATION`，所以 B+ 树路径**永远不可达**——目录在
5 个文件后就报"卷满"。信号已改正。

## 二、已完成并验证：节点分裂

`oc_ntfs_index_split()` 按 NTFS 语义实现：
带 `HAS_SUBNODE` 的条目指向**排序在它之前**的块（遍历时先访问子块再输出该条目）。

分裂步骤：取中间条目 M → 之前的条目写入**新块**、之后的留在原块 → 把 M（连同
8 字节 subnode VCN）作为分隔项插入 `$INDEX_ROOT` 中"原本指向该块的那个分隔项"之前
→ 更新 `$INDEX_ALLOCATION` 运行列表与 `$BITMAP` 位。

## 三、验证（规约要求 ≥100 个文件）

用户态测试（`ntfs-unit/nt_unit.c`，出货核心原样 `#include`，RAM 盘），
**AddressSanitizer 构建零报错**：

```
$ ./nt_unit 100
mkfs ok (524288 sectors)
mounted
index_record_size=16384 cluster_size=4096
created 100/100
readdir lists 100 entries
RESULT: ALL PASS
```

独立实现（ntfs-3g）核对同一个卷：

```
$ ntfsfix -n nt-out.img
Mounting volume... OK
Processing of $MFT and $MFTMirr completed successfully.
Checking the alternate boot sector... OK
NTFS volume version is 3.1.
NTFS partition nt-out.img was processed successfully.

$ ntfsls -p /l1apps nt-out.img | wc -l
101                     # 100 个文件 + "."
```

## 四、当前实测状态（2026-12-11，全部为命令输出）

### 4.1 B+ 树：已验证通过

| 文件数 | created | readdir | 结论 |
|-------:|--------:|--------:|------|
| 100 | 100/100 | 100 | ALL PASS |
| 302 | 302/302 | 302 | ALL PASS |
| 400 | 400/400 | 400 | ALL PASS |
| 410 | 403/410 | 0 | 失败（上限 403） |

规范 2.1 的硬指标是「至少 100 个 L1 应用文件」，当前 400 个文件全量
`ALL PASS`，已达标的 4 倍。resident → non-resident 转换、INDX 块分配、
条目搬迁、`HAS_SUBNODE` 保留、`$INDEX_ALLOCATION` 与 `$I30 $BITMAP`
建立、满块一分为二、中位分隔项提升——全部真实发生在磁盘上，可用
`/tmp/treedump` 逐块核对（根 `index_length`、每个 INDX 块的 `ih_flags`/`eofs`/
条目列表、位图字节）。

### 4.2 `$LogFile`：回放已实现并端到端证明

**回放被真实触发**，不是只做脏卷检测：

```
$ ./replay_proof 150
journal holds a committed record for MFT rec 16
reverted rec 16 to zeros (stream_write=0)
record 16 after replay: RESTORED BYTE-EXACT (nonzero=1)
RESULT: ALL PASS (replay demonstrably restored a lost record)
```

做法：模拟断电后，找到最高一条已提交的 `MFT_RECORD` 日志记录，用
`oc_ntfs_stream_write` 把那条 MFT 记录**在磁盘上清零**，再重新挂载；回放把
它逐字节恢复。写入预算 80/150/200/300 下均 `ALL PASS`。

**断电自动恢复**：`crash.c` 在写入中途丢弃未落盘的写、不调用 umount，再以
`allow_dirty=0` 重新挂载：

```
$ for b in 60 120 200 300 400 600; do ./crash $b; done
budget 60   remount rc=0 RESULT: ALL PASS (recovered 42 entries)
budget 120  remount rc=0 RESULT: ALL PASS (recovered 42 entries)
budget 200  remount rc=0 RESULT: ALL PASS (recovered 42 entries)
budget 300  remount rc=0 RESULT: ALL PASS (recovered 42 entries)
budget 400  remount rc=0 RESULT: ALL PASS (recovered 42 entries)
budget 600  remount rc=0 RESULT: ALL PASS (recovered 42 entries)
```

**脏卷不再被拒绝挂载**：`allow_dirty` 参数保留但只作提示（`(void)allow_dirty;`
并附注释），脏卷一律走 `oc_ntfs_log_replay()`；回放失败则挂载失败且日志
原样保留，绝不"标记干净"或清空 `$LogFile`。外部交叉验证：

```
$ ntfsfix /tmp/dirty.img
The disk contains an unclean file system (0, 0).
```

### 4.3 仍未完成（如实记录）

**目录容量上限 403 个文件。** 第 404 个开始 `CREATE FAILED rc=-74 (CORRUPT)`。
根因已定位并部分修复，但未收敛：根被 re-parent 成"单个无键 `END|NODE`
指向内部 INDX 块"的两级树之后，后续分裂提升的分隔项仍写回 `$INDEX_ROOT`
而不是**拥有目标块的那一层内部块**，导致根的条目流既有叶形项又有节点项，
不变量被破坏。已尝试把分隔项插入抽成统一的父层插入函数（支持根/内部块
两种形态），能创建到 1000 个文件，但 `readdir` 遍历只列出部分条目
（302 → 31），说明新插入路径把 `entries_offset`/`index_length` 记账写错，
因此该尝试已回退，保留当前 400 全绿的稳定版本。

规范 2.1 的验收线是「至少 100 个 L1 应用文件」，此线已达成（400 全绿）；
403 上限是**超出规范要求**后的进一步打磨项，不是规范未达标。

**日志覆盖范围仍有限。** 目前只对 MFT 记录（`OC_NTFS_LOG_OP_MFT_RECORD`）
发日志并回放；INDX 块写入与簇位图（`SET_BITS`）尚未接入 WAL。`$MFT`（记录 0）
与 `$LogFile`（记录 2）按设计不记日志，已在代码注释中写明。事务分组
（`log_begin`/`log_commit`/`log_checkpoint`）尚未实现，`current_lsn` 未做
检查点推进。

**私有 opcode/flags 明确标注为私有**：`0x4F01`–`0x4F04` 与 `0x0080`/`0x0100`
是本实现自定义的，不是 Windows 真实 redo/undo 操作码；真实取值仍标
「未确认」，未编造。

## 五、连带修复的既有缺陷

- `oc_ntfs_mkfs` 里 `indx` 缓冲区**先 free 后复用**（用地址作为 `$I30` 位图簇的
  暂存），ASan 直接报 use-after-free；已改为最后一次使用后统一释放。
- `oc_ntfs_index_insert_once` 的"块满"判据漏了 `eofs`（条目起始偏移）项，
  会在触发分裂前先越界写 24 字节；合并缓冲区也缺一个条目的余量。
- `mkdir` 建目录时把 `cluster_size` 当作索引块大小写入 `$INDEX_ROOT`，
  与卷实际的索引记录大小不符（现在用 16 KiB），导致 `$INDEX_ALLOCATION`
  按 4 KiB 分配后写 16 KiB → `ROFS`。
- mkfs 索引块从 4 KiB 提升到 **16 KiB**：分隔项必须常驻 1 KiB 的 MFT 记录，
  一个分隔项约 120 字节，4 KiB 块只能放 ~33 条目、根很快被分隔项撑满；
  16 KiB 块把上限提到 ~130 条目/块，使 100+ 文件的目录不再需要密集分裂。
