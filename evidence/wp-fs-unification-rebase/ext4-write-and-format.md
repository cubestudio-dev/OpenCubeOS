# OCOS ext4 格式化与写能力 — WP-fs-unification-rebase

- 日期：2026-12-10
- 要求：补充规约 2.2「补齐 OCOS 的 ext4 写能力与日志恢复」

## 一、改动前是什么样（真实缺陷）

OCOS 的 `mkfs.ext4`（`svc_block_cmds.c`）是一个残缺实现，自己的提示就写着：

```
hdd (minimal — superblock only, no directory entries: ls will show an empty
volume; use mkfs.ext4 on the host for a full format)
```

它只写 512 字节超级块，且字段值与 OCOS 自己的读取器互相矛盾：

- 写 `s_log_block_size = 0`（声称 1024 字节块）却写 `s_blocks_per_group = 8192`
- 不写组描述符、位图、inode 表、根目录

**实测后果**：刚格式化完的卷，本内核自己都挂不上：

```
[vfs] mounting hdd -> /e (ext4)
ext4: group size too large (max 8 entries per block)
vfs_mount: fs mount failed
```

一个连自己都不能挂载的格式化器不叫格式化器。

同时 OCOS 的 ext4 **驱动全只读**：`write`/`mkdir`/`rmdir`/`unlink`/`rename`
五个入口全部 `return -1; /* read-only */`。

## 二、做了什么

### 2.1 写能力：移植 OCSE 已验证的实现

新增 `ocos/services/fs/src/svc_fs_ext4w.c`（1,213 行），移植自
`ocse/ocse_ext4w.c`。两侧读的是**同一套盘上结构**（都源自最初的
`fs_ext4.c`），因此只需改 include 命名。

为此把 ext4 盘上结构从 `svc_fs_ext4.c` 的私有定义**外置到**
`ocos/services/fs/interface/svc_fs_ext4.h`——两份副本是读写两半漂移的经典起点，
OCSE 侧（`ocse/fs/fs_ext4.h`）本来就是这么做的。

`svc_fs_ext4.c` 的 `fs_ext4_init()` 里加一行
`fs_ext4w_attach(&g_ext4_file_ops, &g_ext4_dir_ops);`，
用真实实现覆盖 5 个 stub。**读/寻址/关闭/stat/readdir/lookup 一行未动。**

### 2.2 格式化：替换残缺实现

新增 `ocos/services/block/src/svc_block_mkfs_ext4.c`（~400 行），
移植自 `ocse/ocse_mkfs.c` 中已验证的 `ocse_mkfs_ext4()`。
`blk_cmd_mkfs_ext4()` 改为调用 `blk_mkfs_ext4_full()`。

产出完整的 ext4 卷：4 KiB 块、extents + filetype + sparse_super + large_file、
32 字节组描述符、256 字节 inode、块位图 / inode 位图 / inode 表 / 根 inode / lost+found。

## 三、实测证据

### 3.1 OCOS 内核内完整生命周期

```
mkfs.ext4 hdd confirm
hdd (ext4: 4 KiB blocks, extents, root + lost+found)

mount hdd /e
vfs: mounted ext4 at /e
mounted ext4 (auto-detected) on /e

write /e/note.txt ocwrote-this-ext4     → 成功
mkdir /e/mydir                          → 成功

ls /e
d lost+found
- note.txt
d mydir
```

`lost+found` 的存在本身就证明这是完整 ext4（残缺版只有超级块）。

### 3.2 Linux 官方工具交叉验证（决定性）

**e2fsck 五遍检查全部通过，无任何 "Fix?" 提示：**

```
$ e2fsck -fn /tmp/e4z.img
Pass 1: Checking inodes, blocks, and sizes
Pass 2: Checking directory structure
Pass 3: Checking directory connectivity
Pass 4: Checking reference counts
Pass 5: Checking group summary information
ocos-root: 13/2048 files (0.0% non-contiguous), 136/32768 blocks
```

**Linux 内核挂载并读出 OCOS 写入的内容：**

```
$ mount -o loop,ro /tmp/e4z.img e4mnt
$ ls -la e4mnt/
drwx------  2 root root 4096 lost+found
drwxr-xr-x  2 root root 4096 mydir
-rw-r--r--  1 root root   18 note.txt

$ cat e4mnt/note.txt
ocwrote-this-ext4
```

## 四、过程中实测发现并修复的缺陷

移植后并未一次成功，以下是**只有跑真实工具才会暴露**的问题：

| # | 缺陷 | 现象 | 修复 |
|---|---|---|---|
| 1 | `lost+found` 目录的 `..` 项按 12 字节写 | **e2fsck: "directory corrupted"，直接 abort** | 最后一项 `rec_len` 撑到块尾 |
| 2 | 组 0 的 `bg_used_dirs_count = 1` | e2fsck: "Directories count wrong (1, counted=2)" | 改为 2（root + lost+found） |
| 3 | inode 位图尾部填充未置位 | e2fsck: "Padding at end of inode bitmap is not set" | `s_inodes_per_group` 起至块尾全置 1 |

修复后 e2fsck 从"abort"变成完全干净。

## 五、诚实声明

**已完成**：
- OCOS ext4 **写**能力（write/create/mkdir/rmdir/unlink/rename）
- OCOS ext4 **完整格式化**（e2fsck 零错误）
- Linux 内核挂载验证（内容一致）

**未完成（明确列出，不掩饰）**：
- **ext4 日志恢复（JBD2 replay）未实现**。`svc_fs_ext4.c` 仍在挂载时
  **主动拒绝**带 `RECOVER` 标志（0x0004）的卷——这是安全行为（拒绝而非误读），
  但不是规约要求的"日志恢复"。官方规范中也没有成文的恢复步骤，
  权威依据是内核 `fs/jbd2/recovery.c` 源码；实现它需要三遍扫描
  （PASS_SCAN → PASS_REVOKE → PASS_REPLAY）、descriptor 校验、
  revoke 表处理，工作量与一个独立工作包相当。
- 该移植的写路径**只处理自己格式化的卷**（无日志、无 bigalloc 等特性），
  不能修复任意 Linux 产出的 ext4。
- 未做 ext4 的端到端"OCSE 格式化 → OCOS 读写"跨组件测试（OCSE 侧 ext4
  格式化是既有能力，但本次未串联验证）。
