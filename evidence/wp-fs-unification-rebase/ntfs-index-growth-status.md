# NTFS 目录索引（B+ 树）与 $LogFile：当前确切状态

- 工作包：`WP-fs-unification-rebase`（Supplement-2 驳回项 3）
- 日期：2026-12-11
- **结论：未完成。** 本文记录已经定位到的确切缺陷位置，不掩饰。

## 一、已修复：B+ 树的触发信号

`oc_ntfs_dir_index_add()`（常驻 `$INDEX_ROOT` 插入路径）在根装不下时返回
`OC_NTFS_ERR_NOSPC`，而它的两个调用方（`oc_ntfs_create_file` / `oc_ntfs_mkdir`）
只在收到 `OC_NTFS_ERR_UNSUP` 时才转向 `$INDEX_ALLOCATION`（B+ 树）路径：

```c
rc = oc_ntfs_dir_index_add(...);
if (rc == OC_NTFS_ERR_UNSUP)                 /* ← 只有 UNSUP 才走树 */
    rc = oc_ntfs_alloc_index_add(...);
```

于是 B+ 树路径**永远不可达**，目录在 5–6 个文件后就以"卷满"失败。
已改为在"根放不下"的三种情形返回 `UNSUP`。

## 二、未完成：首次创建 `$INDEX_ALLOCATION`

改成 `UNSUP` 之后，`oc_ntfs_alloc_index_add()` → `oc_ntfs_index_insert_once()`
在开头判断：

```c
rc = oc_ntfs_dir_alloc_info(v, dir_rec, &alloc_rl, &has_alloc, ...);
if (!has_alloc) return OC_NTFS_ERR_UNSUP;   /* caller handles small index */
```

也就是说：**"目录还没有 `$INDEX_ALLOCATION`" 这条路径本身没有实现**。
已经存在 `oc_ntfs_index_grow()`，但它只负责在分配**已存在**时追加一个 INDX 块；
把常驻索引**首次转成 B+ 树**（分配 1 个 INDX 块、把根里的条目搬进去、根只留一个
带 `HAS_SUBNODE` 的分隔项）这一步缺失。

用用户态测试复现（`/tmp/ntfstest/nt_unit.c`，出货核心原样编入）：

```
mkfs ok (524288 sectors)
mounted
$Bitmap: 8192 bytes, used=8840 free=56696      ← 卷空间充足
CREATE FAILED at #5 (/l1apps/prog_005_test.elf) rc=-95   ← UNSUP
created 5/302
readdir lists 5 entries
```

`rc=-95` 即 `OC_NTFS_ERR_UNSUP`，与上面的代码路径完全对应。

## 三、未开始：`$LogFile` 回放

`$LogFile` 是 NTFS 的日志文件服务（LFS），与 ext4 的 JBD2 完全不同的格式：
重启区（RSTR 记录，首尾各一份）、日志记录页与 USA 修正、LSN、
redo/undo 记录、事务表、脏页表。当前实现仍是：

```c
if (rc == OC_NTFS_OK && dirty && !allow_dirty) {
    oc_ntfs_umount(v);
    return OC_NTFS_ERR_DIRTY;      /* 拒绝挂载 */
}
```

这属于"拒绝"而非"恢复"，规约明确不接受。

## 四、影响面说明

- **装盘闭环不受影响**：规约允许 NTFS **或** ext4，已用 ext4 完整跑通
  （见 `ext4-root-install-closure.md`）。
- 受影响的是"NTFS 目录能放多少个文件"：目前上限是一个 MFT 记录里
  `$INDEX_ROOT` 装得下的条目数（约 5–6 个长名文件）。

## 五、要把这两项做完，还需要什么

1. `oc_ntfs_index_create_allocation()`：分配 1 个 INDX 块 → 把常驻条目搬入 →
   重建 `$INDEX_ROOT`（单分隔项 + HAS_SUBNODE）→ 生成 `$INDEX_ALLOCATION`
   与 `$I30 $BITMAP` → 写回目录记录。之后 `oc_ntfs_index_grow()` 的追加逻辑
   即可接管，节点"分裂"表现为"追加叶子 + 父级分隔项"，查找按叶子全扫。
2. `oc_ntfs_logfile_replay()`：解析 RSTR 重启区 → 顺序读日志记录页 →
   校验 USA → 收集 redo 记录 → 按 LSN 应用到 `$MFT` 等元数据块 →
   清 `$Volume` 的 dirty 标志。
3. 验证手段已具备：`ntfsfix` / `ntfs-3g` 可作独立裁判；脏卷可用
   `kill -9` 一个正在写的 ntfs-3g 挂载来制造。
