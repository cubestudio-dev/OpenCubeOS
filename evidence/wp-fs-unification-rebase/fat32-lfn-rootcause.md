# FAT32 目录容纳能力缺陷：根因与修复（含官方规范条文）

- 工作包：`WP-fs-unification-rebase`（Supplement-2 强制攻坚）
- 日期：2026-12-10
- 规范依据：**Microsoft Extensible Firmware Initiative FAT32 File System
  Specification, "FAT: General Overview of On-Disk Format", Version 1.03,
  December 6, 2000**（原文 PDF 存于 `raw/fat32-spec.pdf`，已提取为
  `raw/fat32-spec.txt`，共 2005 行）

## 一、发现问题的方法（规约 2.2：独立单元测试）

反复在 QEMU 里跑装盘既慢又无法观察内部状态，且诊断打点曾经"不输出"。因此建了
**纯用户态单元测试** `/tmp/fat32test/fat32_unit.c`：

- **原样 `#include` 真实的 `ocse/fs/fs_fat32.c`**，被测的是出货代码本身，不是副本；
- 只把内核设施替换为 stub：块 I/O → 内存盘、`kmalloc/kfree` → libc、
  控制台 → `printf`、VFS 注册 → 空实现；
- 卷由主机 `mkfs.vfat` 生成（已知正确实现），从而把"格式化"排除在变量之外；
- 用例：**50 个共享前缀的长文件名** + 3 个子目录 + 子目录内 5 个文件。

编译需 `-std=gnu11`：`ocse/kernel/types.h` 有 `typedef u8 bool`，在 C23 下
`bool` 是关键字，会冲突。

## 二、第一个缺陷：扩展块插错了函数（我自己引入的）

单元测试立刻显示 `created 50/50` 但 `re-looked-up 7/50`——创建成功、**按长名回查
只找到 7 个**。这否定了我此前"创建失败"的假设。

代码审查发现：此前一次锚点错误的编辑，把「目录簇链扩展」代码插进了
`fs_fat32_find_entry()`（**查找**函数）而不是 `fs_fat32_find_free_slots()`。
后果是：任何一次查找失败都会**分配新簇并伪造成功**——这既解释了"打点不输出"
（扩展发生在查找里，而我盯着创建路径），也会破坏目录。已删除该错位代码块。

## 三、第二个缺陷：目录扩展违反 FAT 规范（真正的根因）

7 个文件恰好填满簇 0（15/16 槽：每个长名文件需 2 个 LFN 槽 + 1 个 SFN 槽），
第 8 个文件触发扩展。扩展后簇链为 `2 → 3`，**但簇 2 的第 16 槽仍是 `0x00`**。

规范原文（第 23–24 页，`DIR_Name[0]` 一节）：

> "If DIR_Name[0] == 0x00, then the directory entry is free (same as for 0xE5),
> **and there are no allocated directory entries after this one** (all of the
> DIR_Name[0] bytes in all of the entries after this one are also set to 0)."
>
> "The special 0 value, rather than the 0xE5 value, indicates to FAT file system
> driver code that the rest of the entries in this directory do not need to be
> examined because they are all free."
>
> "If DIR_Name[0] == 0xE5, then the directory entry is free (there is no file or
> directory name in this entry)."

推论：链中间的 `0x00` 而其后（新簇中）存在已分配条目，是**规范违反**。任何
符合规范的读取者（我们的驱动、Windows、Linux vfat）都会在此停止，导致整个新簇
不可见——目录只报告 7 个文件，而实际写入 50 个。

**修复**（`fs_fat32_dir_seal_tail()`）：扩展新簇之前，把**旧簇**中所有 `0x00`
槽改写为 `0xE5`。它们仍然是空闲项，但不再声称"后面没有条目"，`0x00` 不变量
因此恢复：唯一的 `0x00` 出现在刚追加的空簇里。

## 四、第三个缺陷：子目录缺少 `.` 与 `..` 目录项

`fs_fat32_mkdir()` 分配并清零一个簇后直接创建父目录条目，**从未写入 `.` 和
`..`**。规范原文（第 24–25 页，"FAT Directory Structure"）：

> "If the directory is the root directory, you are done (there are no dot or
> dotdot entries in the root directory). If the directory is not the root
> directory, you need to create **two special entries in the first two 32-byte
> directory entries** of the directory..."
>
> "The DIR_FileSize field on both entries is set to 0... You now set
> DIR_FstClusLO and DIR_FstClusHI for the dot entry (the first entry) to the same
> values you put in those fields for the directory's directory entry... you set
> DIR_FstClusLO and DIR_FstClusHI for the dotdot entry (the second entry) to the
> first cluster number of the directory in which you just created the directory
> (value is 0 if this directory is the root directory even for FAT32 volumes)."

**实测后果**：Linux 把这样的目录显示为 `d?????????`，`losetup`+`mount` 后其内容
完全不可读——即使 302 个文件确实在盘上。装好的系统因此"有文件却没有命令"。

**修复**：在簇首写入 `.`（指向自身簇）与 `..`（指向父簇，父为根时写 0），
两者 `ATTR_DIRECTORY`、`DIR_FileSize = 0`。

## 五、验证（单元测试 + 独立实现）

用户态单元测试：

```
created 50/50 long-named files
re-looked-up 50/50 by long name
subdir work ok: 8 (3 dirs + 5 files expected: 8)
RESULT: ALL PASS
```

**Linux 官方 vfat 驱动的独立验证**（把内存盘落盘后挂载）：

```
$ mount -t vfat -o loop,ro disk-out.img /mnt
$ ls /mnt
... 50 个长文件名全部可见 ...
$ ls /mnt
boot  etc  l1apps
$ ls /mnt/l1apps
prog_00.elf prog_01.elf prog_02.elf prog_03.elf prog_04.elf
$ fsck.fat -n disk-out.img
... 58 files, 11/129022 clusters      (无错误)
```

## 六、修复在真实系统中的效果

修复前：装盘在解压第 8 个 L1 应用时失败
（`tar: archive error (5)`，即 `OC_TAR_ERR_SINK` 文件写入回调失败）。

修复后：**305 个条目全部解压成功**，装好的系统分区上
`/l1apps` 有 **302 个程序**，Linux 可直接读取。

## 七、顺带修正的其他真实缺陷

1. `ocse_main.c` 与 `ocse_inst.c` 各有一处**复用同一个 `fs_vfs_stat_t`** 连续
   stat 两个文件、随后打印，导致日志永远显示第二个文件（`OCBLMBR.BIN`）的大小
   （45056）冒充 tar 大小。这曾把真实的 tar 大小问题掩盖掉。
2. `autosetup` 未同步 `/boot` 分区的 MBR 类型字节（留成 0x83 = Linux 而非
   0x0C = FAT32 LBA）。
