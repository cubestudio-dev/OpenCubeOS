# OCIRE 补齐 ext4 / exFAT 读写：实现与验证

- 工作包：`WP-fs-unification-rebase`（Supplement-2）
- 日期：2026-12-10
- 规范依据：**Microsoft exFAT File System Specification**
  （`https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification`，
  原文存于 `raw/exfat-spec.html`，已提取为 `raw/exfat-spec.txt`）

## 一、实现方式：复用而不复制

OCIRE 是独立内核（自有 include 树、自有链接脚本、无 VFS、无堆）。此前它只有
FAT 与 NTFS。补齐 ext4/exFAT 时**没有另写第五、第六份驱动**，而是：

- 新增 `ocire/shim/`：一组把 OCOS 原语名映射到 OCIRE 的头文件
  （`types.h`、`core_mm_heap.h`、`core_lib_string.h`、
  `core_console_screen.h`、`core_lib_i18n.h`、`svc_block_drivers.h`）；
- 新增 `ocire/ocire_fs_ext.c`：**原样 `#include`**
  `ocos/services/fs/src/svc_fs_exfat.c`、`svc_fs_ext4.c`、`svc_fs_ext4w.c`，
  并只实现驱动真正引用的三个 VFS 入口
  （`fs_vfs_alloc_node` / `fs_vfs_register_fs` / `fs_vfs_set_fs_case_insensitive`）；
- 内存用 1 MiB 静态竞技场（OCIRE 无堆）；
- 块层映射到 `ocire_ata_read/write`。

因此 ext4（**含 JBD2 回放**）与 exFAT 在两个内核里是**同一份实现**：在 OCOS 修的
bug 自动在恢复环境生效，这正是本工作包要建立的"跨组件文件系统契约"。

新增 shell 命令：`ext4check [n]`、`exfatcheck [n]`
（挂载 → 列根目录 → 创建文件 → 写入 → 重挂载确认条目已在盘上 → 读回比对）。

## 二、验证结果

### 2.1 ext4（OCIRE）

```
ocire> ext4check 0
disk index: 0
mounting ext4 volume
registered read write / registered read only
ext4: mounted as the root directory
root directory:
  lost+found/
  OCIRE_FS_T.TXT
  wrote bytes: 16
  read back: ocire-wrote-this
VERDICT: read/write OK
```

主机侧独立确认（`debugfs`，完全不经过我们的代码）：

```
$ debugfs -R "ls /" t_ext4.img
 2 (12) .   2 (12) ..   11 (20) lost+found   12 (4052) OCIRE_FS_T.TXT
$ debugfs -R "cat /OCIRE_FS_T.TXT" t_ext4.img
ocire-wrote-this
$ e2fsck -fn t_ext4.img
Pass 1..5 全部通过，零警告
 12/16384 files (8.3% non-contiguous), 2062/16384 blocks
```

### 2.2 exFAT（OCIRE）

卷由 OCOS 自己的 `mkfs.exfat` 格式化（主机无 exfat 工具可用）。

```
ocire> exfatcheck 0
exfat: mounted as the root directory
root directory:
  (empty)
  created and survived a remount
  wrote bytes: 16
  read back: ocire-wrote-this
VERDICT: read/write OK
```

主机侧按规范算法独立解析盘上字节：

```
name='OCIRE_FS_T.TXT' data_len=16 first_cluster=3
  NameHash stored=a2d7 calc=a2d7  OK
  SetCsum  stored=75ac calc=75ac  OK
  content='ocire-wrote-this'
```

## 三、过程中发现并修复的三个真实 exFAT 缺陷

exFAT 写入一开始失败（能挂载、能列目录，但 `lookup` 找不到自己刚创建的文件，且
每次运行都在目录里再留一份重复条目）。逐个定位：

### 缺陷 1：NameHash 的高字节算错

规范 7.6.4 与 Figure 4 原文：

> "The NameHash field shall contain a 2-byte hash (see Figure 4) of the
> up-cased file name... Implementations shall verify all NameHash matches with
> a comparison of the up-cased file name."
>
> ```c
> UInt16 NameHash(WCHAR *FileName, UCHAR NameLength) {
>   UCHAR *Buffer = (UCHAR *)FileName;
>   UInt16 NumberOfBytes = (UInt16)NameLength * 2;
>   UInt16 Hash = 0;
>   for (Index = 0; Index < NumberOfBytes; Index++) {
>     Hash = ((Hash&1) ? 0x8000 : 0) + (Hash>>1) + (UInt16)Buffer[Index];
>   }
>   return Hash;
> }
> ```

注意循环跑的是**字节**（UTF-16LE 的低字节、高字节依次），不是字符。原实现第二步
加的是 `(ch << 8) | (ch >> 8)`（字节交换），而不是高字节 `ch >> 8`；对 ASCII
名字高字节为 0，于是加进了 `ch << 8`。

**实测**：盘上存 `0x41cc`，按规范算法应为 `0xa2d7`。后果正是"驱动找不到自己写的
文件"（`find_in_dir` 校验 hash），于是 `create` 每次都当成新文件，目录里堆出
5 份同名条目。

### 缺陷 2：SetChecksum 从未计算

规范 6.3.3：SetChecksum 是覆盖**整个条目组**（主条目 + 全部次条目）的
rotate-right-and-add 校验和，跳过主条目偏移 2、3 两个字节自身。

原实现根本没有写这个字段（盘上一律 `0x0000`）。**实测**：存 `0x0000`，按规范应为
`0x354c`。任何符合规范的实现（Windows、任何检查工具）都会判定该条目组损坏——而
我们自己的读取器忽略该字段，所以这个缺陷一直没暴露。

### 缺陷 3：更新流条目后没有重算 SetChecksum

`fs_exfat_update_stream()` 在分配数据簇后修改 stream 条目的
`first_cluster` / `data_length`，但没有重算主条目的 SetChecksum。
**实测**：首次写入后存 `0x354c`，按规范应为 `0x75ac`。

修复方式：把校验和算法抽成 `fs_exfat_set_checksum()` 单一实现，两处都调用它——
"每次改动条目组都要重算"这件事因此不容易再被忘掉。

### 附带：OCIRE shim 自身的一个 bug

`oc_fs_strcasecmp()` 初版有一行"大写字母已经是大写"的分支实际执行了 `x -= 32`，
把 `'O'` 变成了 `'/'`。exFAT 的名字比较因此全部比对的是乱码字节。这个 bug 是在
盘上 NameHash/SetChecksum 都已正确、只剩比较这一环时才被逼出来的——它说明
"看起来像驱动 bug 的现象"也可能出在胶水层，必须用盘上字节而不是现象去判定。

## 四、诚实说明的限制

- OCIRE 的 ext4/exFAT 走的是与 OCOS 完全相同的驱动代码，因此两者的能力与限制
  完全一致（例如 ext4 的 JBD2 回放只支持 32 位块号、不校验 csum）。
- OCIRE 无堆，用 1 MiB 静态竞技场；`kfree` 为空操作，所以一次挂载会话内多次
  分配可能耗尽——目前每次命令都会重置竞技场。
- OCIRE 的 ATA 层只驱动传统 IDE 端口，因此测试盘必须以 IDE 方式挂载
  （`if=ide`）；挂在 AHCI 控制器下 OCIRE 看不到盘。
