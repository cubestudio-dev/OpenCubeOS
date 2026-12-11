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

## 四、仍未完成（如实记录）

**跨块规模（>1 个 INDX 块，如 302 个文件）仍会失败。** 现象：创建到第 136 个
（正好是 16 KiB 块满）时分裂后目录记录被写坏，随后 `mft_read` 报 `CORRUPT`，
`readdir` 返回 0 条。缺陷定位在分裂的**记录拼接**：新的 `$INDEX_ROOT`
（多一个分隔项）+ 重建的 `$INDEX_ALLOCATION`/`$BITMAP` 一起拼回 1 KiB MFT 记录时
超出了可用空间，拼接循环 `break` 提前退出，导致属性缺失。

已知可行的两条收敛路径（下一步）：
1. 分裂时把"根分隔项全部搬入一个内部 INDX 块"，根只留 1 个分隔项（深度 2），
   这样根的大小恒定、永不溢出；
2. 或先扩容 MFT 记录（`$MFT` 记录大小 1024 → 4096）给根留出空间。

**`$LogFile` 回放未实现**（`$LogFile` 是 NTFS 的 LFS：RSTR 重启区、日志记录页
+USA、LSN、redo/undo、事务表、脏页表），当前仍以 `OC_NTFS_ERR_DIRTY` 拒绝脏卷。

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
