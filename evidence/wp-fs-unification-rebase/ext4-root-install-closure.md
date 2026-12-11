# 非 FAT32 根分区装盘闭环：ext4 全程实测

- 工作包：`WP-fs-unification-rebase`（Supplement-2 驳回项 1）
- 日期：2026-12-11
- 要求：把**目标根分区格式化为 NTFS 或 ext4**，跑通
  OCSE 写入 → OCBL 引导 → OCOS 启动的完整闭环

## 一、结论

**已跑通，根分区是 ext4（MBR 类型 0x83），不是 FAT32。**

```
install: route B (separate FAT32 /boot + system volume)
install: system volume filesystem: ext4
install: system volume for the boot loader: sdap2
  ... 305 个条目全部解压 ...
Installation complete.
```

重启后（串口日志原文，见 `ext4-root-boot.log`）：

```
[scan] root hint from /boot/ocos-root.txt
[vfs] mounting sdap2 -> / (ext4)
vfs: mounted ext4 at /
root: mounted ext4 from sdap2 at / (physical medium)
[00:00:01.900] root: / is a real ext4 medium..................... OK
[00:00:02.302] L1 apps: 302 program(s) on disk at /l1apps........ OK
    l1 launcher: booting 'ush' (ring 3, 27944 bytes)
Open Cube OS User-space Shell (3.0.0-WP-fs-unification-rebase)
Type 'help' for built-in commands.
ush> help
[完整内建命令表输出]
```

- `/boot` 分区仍是 FAT32（OCBL 契约只读 FAT），系统卷是 **ext4**；
- `/l1apps` 有 **302** 个程序；
- `ush` 本身（27944 字节）就是**从 ext4 读出来的**，证明读路径可用；
- 内建命令 `help` 正常输出。

## 二、为此修掉的两个真实缺陷

ext4 装盘第一次尝试在**第 212 个条目**处失败（`tar: archive error (5)`），
而根因与 FAT32 那次完全无关。

用用户态测试（原样 `#include` 出货驱动 + RAM 盘）复现，精确到第 163 个文件：

### 缺陷 A：目录条目校验被 `(u8)` 截断

```c
de->name_len <= (u8)(de->rec_len - 8)   /* 错 */
```

`rec_len` 是 16 位，`(u8)` 强转把任何超过 263 字节的记录截断。
目录块的**最后一个条目**通常用 rec_len 覆盖到块尾（接近 4096），
于是 `(3592 - 8) mod 256 = 0`，条件 `17 <= 0` 为假 → 该条目被当作非法跳过。

后果极隐蔽：条目在盘上完全正确、`readdir` 能列出、但 `lookup` 找不到；
只有当 `(rec_len-8) mod 256 < name_len` 时才触发，所以表现为"写到某个随机
数量后失败"。装盘时 sink 回调因 lookup 失败而返回错误。

修复：改用 `(u32)de->name_len <= (u32)de->rec_len - 8u`。
OCOS 与 OCSE 两份 ext4 读驱动都有此缺陷，已同时修复。

### 缺陷 B：目录扩块后 `i_blocks` 不增长

`e4w_dir_add()` 追加目录块时从未设置 `*out_alloc`，调用方的
`e4w_inode_sync(ctx, pino, alloc=0)` 因此不给 `i_blocks` 记账。
数据完全正确，但 e2fsck 报：

```
Inode 12, i_blocks is 8, should be 24.  Fix? no
```

（302 个文件让目录长到 3 个块 = 24 个 512 字节扇区。）

修复：追加路径末尾 `*out_alloc = 1;`。

## 三、验证

用户态测试（`/tmp/e4test/e4_unit.c`，出货驱动原样编入）：

```
created 302/302
RESULT: ALL PASS
$ e2fsck -fn ext4-out.img
Pass 1..5 全部通过，零警告
```

真实装盘产物（主机 e2fsprogs 独立核对，完全不经过我们的代码）：

```
$ debugfs -R "ls /l1apps" e4p2.img | grep -c elf
302
$ debugfs -R "ls /" e4p2.img        # 顶层
l1apps  config  boot
$ e2fsck -fn e4p2.img
319/2048 files (0.3% non-contiguous), 1172/25344 blocks
```

分区表：`part1 type=0x0c`（FAT32 /boot）、`part2 type=0x83`（ext4 系统卷）。

## 四、附注：ring-3 应用的输出不走串口

`ush` 的内建命令（`help`）在串口可见；registry 里的 ring-3 应用（`ls`、`echo`）
运行时输出走 VGA 控制台，因此在 `-display none -serial stdio` 的抓取里看不到。
这是**既有行为**：早前 FAT32 根分区的同样测试里 `ls` 也没有串口输出，与文件系统
无关（何况 `ush` 本身就是从 ext4 加载成功的）。
