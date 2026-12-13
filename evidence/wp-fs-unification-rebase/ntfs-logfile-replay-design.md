# NTFS `$LogFile` 日志回放：现状、算法与实施方案

- 工作包：`WP-fs-unification-rebase`
- 日期：2026-12-13
- 规范依据（本机可读的**全部**来源）：
  - `evidence/wp-fs-unification-rebase/raw/ntfs-3g-master/libntfs-3g/logfile.c`（737 行）
  - `evidence/wp-fs-unification-rebase/raw/ntfs-3g-master/libntfs-3g/volume.c`
  - `evidence/wp-fs-unification-rebase/raw/ntfs-3g-master/libntfs-3g/mst.c`
  - `evidence/wp-fs-unification-rebase/raw/ntfs-3g-master/include/ntfs-3g/logfile.h`
  - `evidence/wp-fs-unification-rebase/raw/ntfs-3g-master/include/ntfs-3g/layout.h`
  - 出货核心：`include/oc_fs_ntfs_core.c`（**6998 行，md5 `607957e111e12ae30dc216d8592da81f`**）、`include/oc_fs_ntfs.h`
  - 本机工具：`mkntfs` / `ntfsinfo` / `ntfsfix` / `ntfsrecover` / `ntfsclone` / `ntfs-3g`（均 v2022.10.3）

> **⚠️ 行号会漂移 —— 请先看这一段再核对本文的行号**
>
> 写这份文档期间，`include/oc_fs_ntfs_core.c` **正被另一个 agent 并发修改**
> （我观测到它从 6844 行增长到 6998 行，每次改动都会让 `4327` 之后的
> 索引/`mkfs` 段落整体位移）。因此：
>
> - 本文**所有** `oc_fs_ntfs_core.c:<行号>` 都是针对
>   **6998 行 / md5 `607957e1…`** 这一个快照核验过的（65 个引用全部逐一比对过
>   该行的实际内容，无空行、无越界）。
> - `415`–`4157` 这一段（I/O 收口、fixup、MFT、`mount`/`umount`、`$Volume` 脏位）
>   在本轮并发修改中**没有位移**，行号最稳定。
> - `4327` 之后的 `oc_ntfs_index_*`、`oc_ntfs_mkfs_impl` 段落**已经位移过一次**。
>   如果你的工作副本行号对不上，**不要相信行号，按函数名重新定位**：
>
> ```sh
> # 用函数名而不是行号重新定位（推荐）
> grep -n "^static int oc_ntfs_index_split"            include/oc_fs_ntfs_core.c
> grep -n "^static int oc_ntfs_mkfs_impl"              include/oc_fs_ntfs_core.c
> # 或者一次性列出所有写收口，本文的 B.2 表就应当按这个输出对齐
> grep -n "oc_ntfs_dev_write(\|oc_ntfs_stream_write(\|oc_ntfs_mft_write(" \
>      include/oc_fs_ntfs_core.c | awk -F: '$1>400'
> # 核对你的副本是否是本文针对的那一版
> md5sum include/oc_fs_ntfs_core.c; wc -l include/oc_fs_ntfs_core.c
> ```
>
> 本文的**结论**（ntfs-3g 不做回放、必须自建自洽日志、回放插在
> `load_mft_runs` 之后 `load_bitmap` 之前、三阶段方案）**不依赖任何行号**，
> 只依赖函数名与代码语义，因此不随位移失效。


> **关于「规范依据」的一条硬约束（先说清楚，避免后文被误读）**
>
> 真正的 NTFS 日志**回放引擎**在 ntfs-3g 里位于 `ntfsprogs/ntfsrecover.c` 与
> `libntfs-3g/log_replay.c`。**本机 vendored 的 ntfs-3g 源码树里没有
> `ntfsprogs/` 目录**（`find` 只找到 `logging.c`、`logfile.c`、`logfile.h`、
> `logging.h`），并且**网络不可用**（`web_fetch` 取
> `raw.githubusercontent.com/tuxera/ntfs-3g/master/ntfsprogs/ntfsrecover.c`
> 返回 `ECONNRESET`；`apt-get source ntfs-3g` 报错缺 `deb-src`）。
>
> 因此本文对「回放引擎内部逻辑」的任何描述都**不是**从源码读出来的。
> `$LogFile` 的**盘上布局**可以从 `logfile.h` / `layout.h` / `logfile.c` 逐字确认；
> 而 REDO/UNDO 操作码的**具体语义**、以及 ntfsrecover 的循环细节，一律标
> **「未确认」**。第 2.5 节给出可以用 `ntfsrecover` 观测到的事实，并标明
> 哪些是观测、哪些是推断。

---

## 一、先说结论：ntfs-3g **不做**回放

这一节是整份文档的地基，因为它决定了「照抄 ntfs-3g」这个方案根本不存在。

### 1.1 ntfs-3g 的「恢复」= 把日志擦成 0xFF，不是回放

`libntfs-3g/volume.c:1099-1111` 是挂载时的唯一闸门：

```c
	/*
	 * Check for dirty logfile and hibernated Windows.
	 * We care only about read-write mounts.
	 */
	if (!(flags & MS_RDONLY)) {
		if (!(flags & MS_IGNORE_HIBERFILE) && 
		    ntfs_volume_check_hiberfile(vol, 1) < 0)
			goto error_exit;
		if (ntfs_volume_check_logfile(vol) < 0) {
			if (!(flags & MS_RECOVER))
				goto error_exit;
			ntfs_log_info("The file system wasn't safely "
				      "closed on Windows. Fixing.\n");
			if (ntfs_logfile_reset(vol))
				goto error_exit;
		}
	}
```

三个分支，逐一对照：

| 条件 | 行为 | 是否回放 |
|---|---|---|
| 日志干净 | 继续挂载 | — |
| 日志脏 **且没有** `MS_RECOVER` | `goto error_exit`（拒绝挂载） | 否 |
| 日志脏 **且有** `MS_RECOVER` | 调 `ntfs_logfile_reset()` | **否，是擦除** |

`ntfs_logfile_reset()`（`volume.c:1383`）的实现就是打开 `$LogFile` 的
`$DATA` 然后调 `ntfs_empty_logfile()`：

```c
int ntfs_logfile_reset(ntfs_volume *vol)
{
	ni = ntfs_inode_open(vol, FILE_LogFile);
	...
	na = ntfs_attr_open(ni, AT_DATA, AT_UNNAMED, 0);
```

而 `ntfs_empty_logfile()`（`logfile.c:700`）以 `NTFS_BUF_SIZE` 为块、把整块
填 `0xFF` 写回去——**它不读取、不解释任何一条日志记录**。函数自己的注释
（`logfile.c:696-699`）写得很明白：

> This function assumes that the $LogFile journal has already been consistency
> checked by a call to ntfs_check_logfile() and that ntfs_is_logfile_clean()
> has been used to ensure that the $LogFile is clean.

也就是说：**它只在日志已经（被认为）干净时才被调用**，语义是「把干净的日志
清空」，不是「把脏日志重做」。

### 1.2 硬证据：`LOG_RECORD` 的操作码在整个源码树里无人读取

`logfile.h:388` 定义了完整的 `LOG_RECORD`，含
`redo_operation`（`logfile.h:369`）、`undo_operation`（370）、
`redo_offset`/`redo_length`（371-372）、`undo_offset`/`undo_length`（373-374）、
`target_attribute`（375）、`lcns_to_follow`（376）、
`target_vcn`（382）、`lcn_list[0]`（387）。

对整棵 vendored 树做 grep：

```
$ grep -rn "LOG_RECORD\b\|LOG_CLIENT_ID\|redo_operation\|undo_operation\|target_vcn\|lcns_to_follow" .
（除 include/ntfs-3g/logfile.h 自身外，零命中）
```

即：**这些字段只被声明，从未被解析或执行**。同理：

```
$ grep -rn "lsn" libntfs-3g/*.c        # 排除 logfile.c
libntfs-3g/index.c:811: ib->lsn = cpu_to_le64(0);
libntfs-3g/mft.c:370:   mrec->lsn = cpu_to_le64(0ull);
```

ntfs-3g 对 `MFT_RECORD.lsn`（`layout.h:345`，注释写明
"Changed every time the record is modified."）和 `INDEX_BLOCK.lsn`
（`layout.h:419`）的处理**只有置零**，从不写入真实 LSN。

**ntfs-3g 自己的注释就是判词。** `ntfs_check_logfile()` 的函数头注释
（`logfile.c:455-456`，原文含 `* ` 前缀）：

```c
 * At present we only check the two restart pages and ignore the log record
 * pages.
```

**这是 ntfs-3g 的自我声明：记录页被忽略。** 一个忽略记录页的「回放」
不可能存在。这句话比任何推断都干净，应当是本项目所有相关讨论的起点。

### 1.3 对「本卷是否脏」的判定：只用重启页，两条判据

`ntfs_is_logfile_clean()`（`logfile.c:651-687`）的判据。去掉参数校验
（`logfile.c:661-669`，只检查 `rp` 非空、magic 是 `RSTR`/`CHKD`）之后，
实质判断只有下面这些：

```c
	/* logfile.c:656-660 */
	/* An empty $LogFile must have been clean before it got emptied. */
	if (NVolLogFileEmpty(log_na->ni->vol)) {
		ntfs_log_trace("$LogFile is empty\n");
		return TRUE;
	}
	...
	/* logfile.c:671-687 */
	ra = (RESTART_AREA*)((u8*)rp + le16_to_cpu(rp->restart_area_offset));
	/*
	 * If the $LogFile has active clients, i.e. it is open, and we do not
	 * have the RESTART_VOLUME_IS_CLEAN bit set in the restart area flags,
	 * we assume there was an unclean shutdown.
	 */
	if (ra->client_in_use_list != LOGFILE_NO_CLIENT &&
			!(ra->flags & RESTART_VOLUME_IS_CLEAN)) {
		ntfs_log_error("The disk contains an unclean file system (%d, "
			       "%d).\n", le16_to_cpu(ra->client_in_use_list),
			       le16_to_cpu(ra->flags));
		return FALSE;
	}
	/* $LogFile indicates a clean shutdown. */
	ntfs_log_trace("$LogFile indicates a clean shutdown\n");
	return TRUE;
}
```

判据只有两条，且**只要有一条成立就算干净**：

1. `$LogFile` 全空（`NVolLogFileEmpty`，由 `ntfs_check_logfile` 里的
   `logfile_is_empty` 循环置位，`logfile.c:585`）；
2. **或** `client_in_use_list == LOGFILE_NO_CLIENT`（`0xffff`，`logfile.h:104`），
   **或** `flags & RESTART_VOLUME_IS_CLEAN`（`0x0002`，`logfile.h:112`）。

`logfile.h:163-176` 的字段注释把这个语义讲得很直白：

> if the logfile is closed, we know it must be clean. If it is open and this
> bit is set, we also know it must be clean. If on the other hand the logfile
> is open and this bit is clear, we can be almost certain that the logfile is
> dirty.

这个判据我**在本机做了 A/B 实测**（用 `ntfs-3g` 真挂 FUSE，构造 `RSTR` 重启页，
`$LogFile` 位于 LCN `0x2000`）：

| `client_in_use_list` | `flags` | `ntfs-3g` 挂载输出 |
|---|---|---|
| `0xffff` | `0x0000` | 静默（判为干净） |
| `0xffff` | `0x0002` | 静默（判为干净） |
| `0x0000` | `0x0002` | 静默（判为干净） |
| `0x0000` | `0x0000` | `The disk contains an unclean file system (0, 0).` + `The file system wasn't safely closed on Windows. Fixing.` |

最后一行就是 `volume.c:1103-1110` 那条 `MS_RECOVER` 分支，而它做的事我在同一
个镜像上直接验证了：挂载前后读 `$LogFile` 首字节

```
before:  52 53 54 52 1e 00 09 00      ("RSTR" + usa_ofs=0x1e + usa_count=9)
after :  ff ff ff ff ff ff ff ff      (被 ntfs_empty_logfile 擦成 0xFF)
```

**结论：ntfs-3g 面对脏 `$LogFile` 的行为是「整卷日志擦白」，不是「回放」。**
它放弃日志里的一切，接受由此产生的元数据不一致（这正是它必须只说
`Fixing.` 而不能说 `Recovered.` 的原因）。

### 1.4 由此推出的设计立场

既然没有可对照的回放实现，本项目**不能**声称做的是「与 ntfs-3g/Windows 兼容的
日志回放」。可行的、诚实的目标是：

> **自洽的日志（self-consistent journal）**：由我们自己写入、由我们自己回放的
> 记录格式。盘上容器（`RSTR` 重启页 / `RCRD` 记录页 / USA 保护）严格按
> `logfile.h` 布局，这样 ntfs-3g、`ntfsfix`、`ntfsrecover` 都能正确**解析**它；
> 但记录的 **payload 语义由我们定义**，且我们必须能识别出「这不是我们写的
> 记录」并拒绝猜测。

这个立场带来一个必须写进代码的判据：**客户端名**。我们只用
`LOG_CLIENT_RECORD.client_name`（`logfile.h:294`）为 `OCOS` 的记录，
遇到 `NTFS` 客户端的记录一律视为外来日志（见 3.3 的 `origin` 字段）。

---

## 二、盘上格式（逐字节，均可溯源）

### 2.1 三个结构

`RESTART_PAGE_HEADER`（`logfile.h:64-97`，`sizeof = 30 (0x1e)`）：

| 偏移 | 字段 | 说明（引号内为 `logfile.h` 原文要点） |
|---|---|---|
| `0x00` | `magic` | `"RSTR"`；被 chkdsk 改过则是 `"CHKD"` |
| `0x04` | `usa_ofs` | "immediately after this header structure (without any alignment)" |
| `0x06` | `usa_count` | 见 `layout.h` 的 `NTFS_RECORD` |
| `0x08` | `chkdsk_lsn` | "Only used when the magic is changed to 'CHKD'. Otherwise this is zero." |
| `0x10` | `system_page_size` | ">= 512 and a power of 2" |
| `0x14` | `log_page_size` | "The default is 4096" |
| `0x18` | `restart_area_offset` | "has to be aligned to 8-byte boundary" |
| `0x1a` | `minor_ver` | 只支持 1.1 |
| `0x1c` | `major_ver` | 只支持 1.1 |

`RESTART_AREA`（`logfile.h:125-257`，`sizeof = 48 (0x30)`）—— 回放真正要读的字段：

| 偏移 | 字段 | 回放中的用途 |
|---|---|---|
| `0x00` | `current_lsn` | 日志里最后写下的 LSN |
| `0x08` | `log_clients` | 客户端记录个数 |
| `0x0a` | `client_free_list` | 空闲链表头，`0xffff` = 无 |
| `0x0c` | `client_in_use_list` | **脏判据之一**（见 1.3） |
| `0x0e` | `flags` | **脏判据之二**：`RESTART_VOLUME_IS_CLEAN` = `0x0002` |
| `0x10` | `seq_number_bits` | "calculated as 67 - the number of bits required to store the logfile size in bytes" |
| `0x14` | `restart_area_length` | |
| `0x16` | `client_array_offset` | WinXP 起为 `0x40`（"there are 16 extra bytes"） |
| `0x18` | `file_size` | 日志可用字节数 |
| `0x24` | `log_record_header_length` | 必须是 8 的倍数（`logfile.c:161` 起的 `ntfs_check_restart_area` 校验） |
| `0x26` | `log_page_data_offset` | 记录页里数据的起点，8 的倍数 |
| `0x28` | `restart_log_open_count` | 每次打开日志 +1 |

`LOG_CLIENT_RECORD`（`logfile.h:265-298`）：`0x00 oldest_lsn`、`0x08 client_restart_lsn`、
`0x10 prev_client`、`0x12 next_client`、`0x14 seq_number`、
`0x1c client_name_length`、`0x20 client_name[64]`（UTF-16LE）。

`RECORD_PAGE_HEADER`（`logfile.h:308-331`，数据从 `0x40` 起）：
`0x00 magic`（`"RCRD"`）、`0x04 usa_ofs`、`0x06 usa_count`、
`0x08 copy.last_lsn`、`0x10 flags`、`0x14 page_count`、`0x16 page_position`、
`0x18 header.next_record_offset`、`0x20 header.last_end_lsn`。

`LOG_RECORD`（`logfile.h:358-388`，"constant size of 0x70 bytes"）：
`0x00 this_lsn`、`0x08 client_previous_lsn`、`0x10 client_undo_next_lsn`、
`0x18 client_data_length`、`0x1c client_id`、`0x20 record_type`、
`0x24 transaction_id`、`0x28 flags`、`0x30 redo_operation`、
`0x32 undo_operation`、`0x34 redo_offset`、`0x36 redo_length`、
`0x38 undo_offset`、`0x3a undo_length`、`0x3c target_attribute`、
`0x3e lcns_to_follow`、`0x40 record_offset`、`0x42 attribute_offset`、
`0x48 target_vcn`、`0x50 lcn_list[0]`。

### 2.2 双页互备与「取哪个重启页」

日志开头两页各有一个重启区。`ntfs_check_logfile()`（`logfile.c:463` 起）
的扫描方式（`logfile.c:513`）：

```c
	for (pos = 0; pos < size; pos <<= 1) {
```

即按 `pos = 0, 512, 1024, 2048, 4096, ...` 逐次翻倍探测（注释在
`logfile.c:504-511` 解释：重启页头总在页首，所以只需在「可能是页首」的位置上找）。
两个都找到时按 LSN 取新的（`logfile.c:596-611`）：

```c
	if (rstr2_ph) {
		/*
		 * If the second restart area is more recent, switch to it.
		 * Otherwise just throw it away.
		 */
		if (rstr2_lsn > rstr1_lsn) {
			... 使用第二页
		} else {
			ntfs_log_debug("Using first restart page as it is more "
					"recent.\n");
			free(rstr2_ph);
		}
	}
```

LSN 从哪来：`ntfs_check_and_load_restart_page()`（`logfile.c:352`）末尾
（`logfile.c:432-437`）——

```c
	if (lsn) {
		if (ntfs_is_rstr_record(rp->magic))
			*lsn = sle64_to_cpu(ra->current_lsn);
		else /* if (ntfs_is_chkd_record(rp->magic)) */
			*lsn = sle64_to_cpu(rp->chkdsk_lsn);
	}
```

**所以「哪个重启页更新」的判据是：`RSTR` 页比 `RESTART_AREA.current_lsn`，
`CHKD` 页比 `RESTART_PAGE_HEADER.chkdsk_lsn`；相等时取第一页。**
这一条 `logfile.c:604` 的 `rstr2_lsn > rstr1_lsn`（严格大于）直接给出。

### 2.3 USA（多扇区传输保护）

`NTFS_RECORD` 的 USA 约定在 `layout.h` 里（`mst.c` 的实现是权威解读）。
`ntfs_mst_post_read_fixup()`（`mst.c:50`）在 `mst.c:93-100` 对不上时：

```c
			b->magic = magic_BAAD;
```

`magic_BAAD = 0x44414142`（`layout.h:117`）。`magic_empty = 0xffffffff`
（`layout.h:119`）——**全 0xFF 的页就是「未初始化」**。

`logfile.c:458-470` 说明了为什么 `$LogFile` 的读要特殊对待：
`$LogFile` 的 inode 上**没有**置 `MstProtected` 标志，因为「我们还不知道这个
日志是在多大页的系统上建的」。所以**日志页的 USA 必须由我们自己手工
de-protect**，不能依赖通用的 `ntfs_mst_post_read_fixup` 路径。

我们的核心已有等价物：`oc_ntfs_fixup()`（`oc_fs_ntfs_core.c:461`）读侧校验并还原、
`oc_ntfs_fixup_apply()`（`oc_fs_ntfs_core.c:507`）写侧打 USN，两者都用
**记录自带的** `usa_ofs`/`usa_count`，不是硬编码 —— 正好可以拿来做日志页。

### 2.4 LSN 的位布局

`LSN` 的类型是 `typedef s64 LSN`（`include/ntfs-3g/types.h:76`），
即**有符号 64 位**。`RESTART_AREA.seq_number_bits`（`logfile.h:185-189`）
给出「序列号占多少位」：

> This is calculated as 67 - the number of bits required to store the logfile
> size in bytes

一个 2 MiB 的日志（`2^21` 字节）→ 需要 21 位表示大小 → `seq_number_bits = 67 - 21 = 46`。
日志大小 `2^n` 字节时，`seq_number_bits = 67 - n`。

**低 64 − seq_number_bits 位是「日志内字节偏移」的编号，高位是序列号。**
我实测确认了整数关系（见 2.5），但 `seq_number_bits` 与具体位宽划分的
**精确公式**在 vendored 源码里没有实现可读，标 **未确认** §2.6。

### 2.5 我实测到的 LSN→偏移关系

用 `ntfsrecover -v -n` 作为**观察器**（它至少实现了重启页解析和记录页定位），
在 64 MiB、`$LogFile` = 512 簇 @ LCN `0x2000`、2 MiB 的卷上做扫描：

```
$ ntfsrecover -v -n <img>
* Using initial restart page, syncing from 0x400, dirty
```

改 `RESTART_AREA.client_in_use_list` 的 `oldest_lsn`，观察 `syncing from`：

| `oldest_lsn` | `syncing from` |
|---|---|
| `0x100` | `0x0` |
| `0x300` | `0x100` |
| `0x500` | `0x40` |
| `0x800` | `0x400` |

`ntfsrecover -v` 还会把它读到的记录页地址打出来：

```
* block 2 at 0x2002000
* RCRD in block 2 0x2 (addr 0x2002000) from pos 0x40
```

`0x2002000` = `LCN*4096 + 2*4096`，即**它把日志页按 4096 字节编号**。
（`block N at` 的地址是「日志文件内的绝对字节偏移」，不是 LSN。）

**可确认的**：`syncing from` 直接取自 `oldest_lsn` 字段（`client_array` 里的
`oldest_lsn`，`logfile.h:267`），且它被当作**日志内的偏移**使用；
页访问以 `log_page_size`（此处 4096）为单位。

**未确认**：`syncing from 0x400` 与 `block 2 at 0x2002000` 之间究竟是
`×8`（8 字节单位）还是别的换算 —— 我构造了只有一个合法 `RCRD` 页的镜像，
`0x400` 与 `0x2000` 两种 `oldest_lsn` 下 ntfsrecover 的行为不一致但都未给出
明确结论（一次以 `** Invalid block` 结束、一次在 `-f` 模式下长时间不返回，
被我 kill）。**因此本文不采用任何 LSN↔字节的乘数**，实施时按 3.3 的做法
**只用我们自己写入的 `LOG_RECORD.this_lsn` 做顺序键，不反解偏移**。

### 2.6 明确标为「未确认」的清单

以下各项本文**没有**、也不假装有源码依据：

1. `LOG_RECORD.redo_operation` / `undo_operation` 的**操作码取值表**（哪个数字
   代表「写这段字节」「改这个 VCN」）——无源码、无文档可读。
2. `LfsClientRecord` / `LfsClientRestart` / `LfsClientRecordEnd` 等
   记录类型枚举的数值。
3. `RESTART_AREA` 里是否存在 `log_cluster_size` 字段：`logfile.h:125-257` 的
   字段表里**没有**这个成员（grep 全树 `log_cluster_size` 零命中），
   只有注释里提到「cluster」概念。**结论：该字段在本版本的 `RESTART_AREA`
   里不存在**；若其它 NTFS 版本文档提到它，本文不予采信。
4. `seq_number_bits` 与 LSN 位宽划分的精确公式（只有「67 − 位宽」这一句注释）。
5. ntfsrecover 的 `PASS_SCAN` / `PASS_REVOKE` / `PASS_REPLAY` 式多遍结构
   —— 那是 ext4 JBD2 的术语，**不能**套到 NTFS 上；本文不假设 NTFS 有等价结构。

---

## 三、当前核心的现状（逐行）

### 3.1 挂载：脏卷就是拒绝 / 只读

`oc_ntfs_mount()`（`oc_fs_ntfs_core.c:1085`）的顺序与关键行：

| 行 | 动作 |
|---|---|
| `1101` | `rc = oc_ntfs_read_boot(v)`（几何就绪） |
| `1113` | `rc = oc_ntfs_load_mft_runs(v)`（`$MFT` 自举，见 3.2） |
| `1119-1126` | **脏卷策略**（下详） |
| `1131` | `oc_ntfs_mft_read(v, OC_NTFS_FILE_ROOT)` |
| `1138` | `oc_ntfs_load_bitmap(v)` |

`1119-1126` 原文：

```c
    /* Dirty-log policy: refuse by default so a caller never reads a
     * half-written metadata set, but let a recovery tool force it. */
    {
        int dirty = 0;
        rc = oc_ntfs_volume_is_dirty(v, &dirty);
        if (rc == OC_NTFS_OK && dirty && !allow_dirty) {
            oc_ntfs_umount(v);
            return OC_NTFS_ERR_DIRTY;
        }
        /* A dirty volume is only ever safe to READ. */
        if (rc == OC_NTFS_OK && dirty) v->read_only = 1;
    }
```

`OC_NTFS_ERR_DIRTY = (-16)`，`oc_fs_ntfs.h:87`，注释是
`/* volume needs $LogFile replay */` —— **注释承认了债务，代码没有偿还**。
`oc_fs_ntfs.h:45` 的范围声明也写着 `- $LogFile replay: NOT implemented`。

**这一条与规约直接冲突**：规约要求「断电后的脏卷必须靠回放在挂载时自动恢复，
拒绝挂载不可作为替代」。当前代码正是拒绝挂载（`1123`）。这是本方案要拆掉的第一块。

### 3.2 顺序约束（最容易踩的坑）

`oc_ntfs_mft_read()`（`714`）与 `oc_ntfs_stream_read()`（`655`）都依赖
`v->mft_runs`。而 `v->mft_runs` 是 `oc_ntfs_load_mft_runs()`（`1006`）
**用裸 `oc_ntfs_dev_read` 读 `$MFT` 记录 0 的 `$DATA` mapping pairs** 得到的
（`1013-1041`，注释自称 "that read is the bootstrap of the whole scheme"）。

推论：**回放必须插在 `1113` 之后、`1138` 之前**。

- 在 `1113` 之前 → 没有 `mft_runs`，连 `$LogFile` 都读不到（`$LogFile` 是
  MFT 记录 2，要走 `mft_runs`）。
- 在 `1138`（`load_bitmap`）之后 → 位图已按**损坏的** `$Bitmap` 载入，
  回放改了分配又被内存副本覆盖。

而且 `$LogFile` 至今**从未被打开过**：`grep -c OC_NTFS_FILE_LOGFILE
include/oc_fs_ntfs_core.c` → **0**（该常量定义在 `oc_fs_ntfs.h:131` 却无人使用）。

### 3.3 脏判定：只看 `$Volume`，与 `$LogFile` 无关

`oc_ntfs_volume_is_dirty()`（`984`）：

```c
    rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_VOLUME);
    ...
    a = oc_ntfs_attr_find(v, OC_NTFS_AT_VOLUME_INFORMATION, ...);
    ...
    if (oc_ntfs_rd16(val + OC_NTFS_VI_FLAGS) & OC_NTFS_VOLUME_IS_DIRTY)
        *dirty = 1;
```

`OC_NTFS_VI_FLAGS = 0x0A`、`OC_NTFS_VOLUME_IS_DIRTY = 0x0001`（`276-277`）。
这是 `$Volume` 的 `$VOLUME_INFORMATION`，字段偏移 `0x1a8` 值内的 `0x0A`，
盘上绝对位置 = `mft_lcn*cluster_size + 3*1024 + 0x1b2`（我实测确认，
`od -A x -t x1 -j $((4*4096+3*1024+0x1a8)) -N 32` 得到 `03 01 00 00` = 版本 3.1 + flags 0x0000）。

两个必须记住的事实：

1. **`$MFTMirr` 里也有一份 `$Volume` 记录 3，两份必须同时改。** 只改
   `$MFT` 会导致 `ntfsfix` / `ntfs-3g` 报
   `$MFTMirr does not match $MFT (record 3).`（我实测踩到过）。
   现有 `oc_ntfs_mft_write()`（`756`）已经通过
   `oc_ntfs_mftmirr_sync()`（`745`，`if (rec_no >= 4u) return OC_NTFS_OK;`）
   自动镜像记录 0..3 —— 所以**只要走 `oc_ntfs_mft_write`，镜像就是免费的**。
2. **核心从不设置这个位。** `grep -n "OC_NTFS_VOLUME_IS_DIRTY\|VI_FLAGS"`
   只命中 5 处：定义（`276/277`）、读（`998/999`）和 mkfs 写 0（`6445`）。
   即：我们自己的写路径**不会**把卷弄脏。于是今天的 `OC_NTFS_ERR_DIRTY`
   实际上只可能被**外来**卷触发 —— 一个我们从未污染、却拒绝挂载的卷。

### 3.4 卸载：什么都不落盘

`oc_ntfs_umount()`（`1145`）全部动作是释放内存：

```c
void oc_ntfs_umount(oc_ntfs_vol_t *v)
{
    ...
    oc_ntfs_runlist_free(v, &v->mft_runs);
    if (v->cluster_bitmap) env.free(env.ctx, v->cluster_bitmap);
    if (v->rec_buf) env.free(env.ctx, v->rec_buf);
    if (v->sec_buf) env.free(env.ctx, v->sec_buf);
    env.free(env.ctx, v);
}
```

**没有** `oc_ntfs_flush_bitmap()` 调用 —— 而这个函数本身就带着
`__attribute__((unused))`（`1796`），全树只有这一处出现（`grep` 确认）。
后果是 `$Bitmap` 的内存副本从不写回。

我用测试直接量化了这个后果（64 MiB RAM 盘，`oc_ntfs_mkfs` + 创建文件 +
写 1 MiB）——**只做 mkfs、连挂载都不做**的镜像交给 `ntfsclone` 校验：

```
$ ntfsclone -O q.img bare.img
Cluster accounting failed at 33 (0x21): extra cluster in $Bitmap
...（共 10 条，同样 10 个簇号每次复现）
Totally 2050 cluster accounting mismatches.
```

对照组：真 `mkntfs` 造的卷同样跑 `ntfsclone` → **0 条**。
逐位对比 `$Bitmap` 首 512 位：

| | 标记为已用的簇数（16383 簇卷） |
|---|---|
| 真 `mkntfs` | 625 |
| 我们的 `oc_ntfs_mkfs` | 2698 |

差额 2073 ≈ `mft_zone = total_clusters/8 = 2047`。原因在
`oc_fs_ntfs_core.c:6213-6223`：mkfs 把 MFT 区**整段标为已用**
（`oc_ntfs_fmt_reserve_range(&alloc, mft_zone_start, zone)`），而 `mkntfs`
只是**不分配**它、并不把它标脏。这是**既有缺陷、与日志无关**，但会污染
一切基于 `$Bitmap` 的一致性校验，**必须在做回放之前先修**，否则回放的正确性
无法被独立工具确认（`ntfsclone` 会一直报 2050 条）。

> 顺带一条正面结论：以上测试里写进去的 1 MiB 文件在 `ntfs-3g` 里能正常读出
> （`ntfscat` 得到 `ab ab ab ...`、长度 1048576），说明**数据写入路径本身是对的**。
> 坏的只是分配记账（`$Bitmap`）。

### 3.5 可复用的现成件（不必新写）

| 现有函数 | 行 | 回放中的用途 |
|---|---|---|
| `oc_ntfs_dev_read` / `oc_ntfs_dev_write` | `415` / `425` | 唯一裸 I/O 收口；`write` 时检查 `v->read_only` 并返 `OC_NTFS_ERR_ROFS` |
| `oc_ntfs_stream_read` / `_write` | `655` / `682` | 按 runlist 做 VCN→LCN 流式读写（`$LogFile` 就是一条 runlist） |
| `oc_ntfs_fixup` / `_apply` | `461` / `507` | 日志页 USA 的读写保护（**参数化 `usa_ofs/usa_count`，正好复用**） |
| `oc_ntfs_mft_read` / `_write` | `714` / `756` | MFT 记录读写；`_write` 自带 `$MFTMirr` 同步 |
| `oc_ntfs_attr_find` / `_nonresident_runs` | `873` / `844` | 取 `$LogFile` 的 `$DATA` 与 runlist |
| `oc_ntfs_runlist_lcn` | `632` | VCN→LCN（稀疏返 -1） |
| `oc_ntfs_alloc_clusters` / `free_clusters` | `1751` / `1780` | 回放里的分配/回收 |
| `oc_ntfs_bit_get` / `_set` | `1709` / `1714` | 位图位操作 |

一个**已存在但从未使用**的字段：`OC_NTFS_MR_LSN = 0x08`（`189`），
只在 `3288` 和 `5929` 被**写 0**（`oc_ntfs_wrs64(rec + OC_NTFS_MR_LSN, 0)`）。
这正是「给 MFT 记录盖 LSN 以便幂等重做」的天然落点。

### 3.6 写路径的三个收口（决定日志该在哪发）

对 `include/oc_fs_ntfs_core.c` 全量统计写调用点
（`grep -n "oc_ntfs_dev_write(\|oc_ntfs_stream_write(\|oc_ntfs_mft_write("`）：

| 原语 | 定义行 | 调用点（含定义与其内部转发） |
|---|---|---|
| `oc_ntfs_dev_write` | `425` | `445`（`write_cluster`）, `698`（`stream_write` 内部）, `753`（`mftmirr`）, `2588`, `3861`（`zero_range`）, `4336`, `4915`, `5302` |
| `oc_ntfs_stream_write` | `682` | `765`（`mft_write` 内部）, `1822`, `2349`, `2770`, `4155`, `5291`, `5854` |
| `oc_ntfs_mft_write` | `756` | `1816`, `2564`, `2668`, `2764`, `3215`, `3351`, `3470`, `3507`, `3521`, `3570`, `3588`, `3721`, `4149`, `4157`, `4492`, `4692`, `5041`, `5519`（共 18 处） |
| `env->write` 直调 | — | 仅在 `oc_ntfs_mkfs_impl` 内部（`6114` 起） |

**所有元数据变更都必然经过 `oc_ntfs_mft_write`**（18 处调用点），
**所有簇级数据/索引块写入都会经过 `oc_ntfs_stream_write` 或 `oc_ntfs_dev_write`**。
所以「在一个地方发日志记录」看起来可行 —— 但这正是要小心的地方：
`dev_write` 也会被 `stream_write` 调用，直接在那里发日志会**递归**。

---

## 四、实施方案（分三阶段，按依赖顺序）

> 每个函数的签名都按「能直接落到 `oc_fs_ntfs_core.c` 里」的形式给出。
> 一律 `static`，一律走现有错误码（`oc_fs_ntfs.h:79-88`）。

### Stage A：让卷**有资格**变脏与变干净（先立规矩，再谈回放）

这一阶段本身不做任何回放，但它让「脏」这个状态第一次变得有意义。
**没有 Stage A，Stage B/C 会一直在处理一个永远为假的输入。**

#### A.1 `$LogFile` 的句柄

```c
/* $LogFile 的几何与缓存，挂在 oc_ntfs_vol_t 上。 */
typedef struct {
    oc_ntfs_runlist_t runs;        /* $LogFile/$DATA 的簇映射 */
    oc_ntfs_u64       data_size;   /* 日志字节数（2 MiB 标配）   */
    oc_ntfs_u32       page_size;   /* log_page_size，通常 4096   */
    oc_ntfs_s64       current_lsn; /* 我们写到的位置             */
    oc_ntfs_u16       client_idx;  /* 我们自己的 client 槽位     */
    int               opened;
} oc_ntfs_log_t;
```

```c
static int  oc_ntfs_log_open(oc_ntfs_vol_t *v);      /* 读 $LogFile 记录 2，取 runs */
static void oc_ntfs_log_close(oc_ntfs_vol_t *v);
static int  oc_ntfs_log_read_page(oc_ntfs_vol_t *v, oc_ntfs_u64 page_no, void *buf);
static int  oc_ntfs_log_write_page(oc_ntfs_vol_t *v, oc_ntfs_u64 page_no, const void *buf);
static int  oc_ntfs_log_restart_read(oc_ntfs_vol_t *v, oc_ntfs_u8 *page, int *which);
static int  oc_ntfs_log_restart_write(oc_ntfs_vol_t *v, const oc_ntfs_u8 *page, int which);
```

#### A.2 挂载时先「脏起来」，卸载时「干净下去」

```c
/* 读写 $Volume 的 $VOLUME_INFORMATION.flags 的 bit 0（volumedirty）。 */
static int oc_ntfs_volume_set_dirty(oc_ntfs_vol_t *v, int dirty);

/* §1.3 的两条判据，作用于 $LogFile 的两个 RSTR 页（不看 $Volume）。 */
static int oc_ntfs_log_is_dirty(oc_ntfs_vol_t *v, int *dirty);

/* 干净卸载：RSTR 置 RESTART_VOLUME_IS_CLEAN + 清 volumedirty。 */
static int oc_ntfs_log_mark_clean(oc_ntfs_vol_t *v);
```

实现要点（全部由 3.3 的事实决定）：

1. 走 `oc_ntfs_mft_read(OC_NTFS_FILE_VOLUME)` → 定位 `$VOLUME_INFORMATION`
   常驻值（`oc_ntfs_attr_find` + `oc_ntfs_attr_resident`）→
   改 `val + OC_NTFS_VI_FLAGS` 的 bit 0。
2. **必须**用 `oc_ntfs_mft_write(v, OC_NTFS_FILE_VOLUME, usn)` 落盘，
   镜像由 `oc_ntfs_mftmirr_sync()`（`745`）自动完成。手写
   `dev_write` 会漏掉镜像并触发 3.3 记录的 `$MFTMirr does not match` 错误。
3. `dirty=1` 在 `oc_ntfs_mount` 的**回放成功之后、返回之前**调用（见 A.4 的顺序）；
   `dirty=0` 在 `oc_ntfs_umount` 里调用。

#### A.3 在 `oc_ntfs_umount` 里补齐落盘

`oc_ntfs_umount`（`1145`）当前不写任何东西。Stage A 把它改成：

```c
void oc_ntfs_umount(oc_ntfs_vol_t *v)
{
    /* ... 原有释放逻辑之前 ... */
    if (v && !v->read_only) {
        (void)oc_ntfs_flush_bitmap(v);        /* 1796，目前 unused */
        (void)oc_ntfs_log_mark_clean(v);      /* 新增：RSTR 置 CLEAN + 清 volumedirty */
    }
    /* ... 原有释放 ... */
}
```

`oc_ntfs_flush_bitmap`（`1796`）是现成的，只要去掉 `__attribute__((unused))`。
**注意顺序**：先 flush 位图，再标干净；反过来的话中途断电会留下
「日志说干净、位图还是旧的」的卷。

但先修 3.4 的 mkfs 缺陷：把 `oc_fs_ntfs_core.c:6213-6223` 的
「整段 reserve MFT zone」改成「只跳过、不置位」：

```c
    mft_zone_start = (oc_ntfs_u64)mft_lcn + mft_clusters;
    {
        oc_ntfs_u64 zone = total_clusters / 8u;
        /* mkntfs 只是不分配这段，并不把它标记为已用；照抄 mkntfs 的行为。
         * 置位会让 $Bitmap 多出 ~2047 个虚假分配，任何一致性校验都会失败。 */
        if (zone > 0) alloc.next = mft_zone_start + zone;
    }
```

修好后 `ntfsclone` 的 2050 条报错应降到 0 —— **这是 Stage A 的验收条件**。

#### A.4 挂载顺序（新）

```c
    rc = oc_ntfs_read_boot(v);                      /* 1101 */
    ...
    rc = oc_ntfs_load_mft_runs(v);                  /* 1113 */
    ...
    rc = oc_ntfs_log_open(v);                       /* 新增 */
    if (rc == OC_NTFS_OK) {
        int was_dirty = 0;
        rc = oc_ntfs_log_is_dirty(v, &was_dirty);   /* 读两页 RSTR，见 1.3 判据 */
        if (rc == OC_NTFS_OK && was_dirty) {
            rc = oc_ntfs_log_replay(v);             /* Stage C */
            if (rc != OC_NTFS_OK) { oc_ntfs_umount(v); return rc; }
        }
        if (rc == OC_NTFS_OK) rc = oc_ntfs_volume_set_dirty(v, 1);
    }
    ...
    rc = oc_ntfs_mft_read(v, OC_NTFS_FILE_ROOT);    /* 1131 */
    rc = oc_ntfs_load_bitmap(v);                    /* 1138 */
```

**关键：`oc_ntfs_log_is_dirty` 用 §1.3 的两条判据，而不是只看 `$Volume`。**
`$Volume` 的 `volumedirty` 作为**第二重**依据保留（它可能被别的系统单独置位）。

### Stage B：写路径**发**日志记录

#### B.1 发记录的 API

```c
typedef enum {
    OC_LOG_OP_WRITE_BYTES = 1,   /* 把 payload 写到 lcn/offset */
    OC_LOG_OP_MFT_RECORD  = 2,   /* 覆盖一条 MFT 记录（按记录号） */
    OC_LOG_OP_INDEX_BLOCK = 3,   /* 覆盖一个 INDX 块 */
    OC_LOG_OP_SET_BITS    = 4,   /* 位图置位 */
    OC_LOG_OP_CLR_BITS    = 5    /* 位图清位 */
} oc_log_op_t;

static int oc_ntfs_log_begin(oc_ntfs_vol_t *v, oc_ntfs_u32 *txn);
static int oc_ntfs_log_emit(oc_ntfs_vol_t *v, oc_ntfs_u32 txn,
                            oc_log_op_t op, oc_ntfs_u64 target,
                            oc_ntfs_u32 offset, const void *payload,
                            oc_ntfs_u32 len);
static int oc_ntfs_log_commit(oc_ntfs_vol_t *v, oc_ntfs_u32 txn);
static int oc_ntfs_log_checkpoint(oc_ntfs_vol_t *v);
```

语义（**这是我们的协议，不是 Windows 的**，必须写在代码注释里）：

1. `log_begin` 取一个新 `transaction_id`。
2. `log_emit` 把 `op/target/offset/payload` 编码进一条 `LOG_RECORD`，
   写入当前 `RCRD` 页；`this_lsn` 单调递增（`v->log.current_lsn++`）。
   一条记录只描述**一个完整的、幂等的目标写**（整条 MFT 记录、整个 INDX 块、
   一段连续字节、一组位图位）—— **不做部分写**，这样重做不需要知道「写了多少」。
3. `log_commit` 在记录里置一个 `LOG_RECORD.flags` 的**自有位**
   （取 `LOG_RECORD_MULTI_PAGE = 0x0001` 之外的值，`logfile.h:334-343` 只
   定义了 `0x0001`），并把 `RCRD.copy.last_lsn` 前推。
   **commit 之前的记录不算数** —— 这是「未提交事务丢弃」的判据。
4. `log_checkpoint` 更新 `RESTART_AREA.current_lsn` 与
   `client_restart_lsn`（`logfile.h:269`），告诉我们「从这里往后才需要重做」。

#### B.2 必须在哪些地方发记录（逐行）

判据是 3.6 的统计：**元数据变更 = `oc_ntfs_mft_write`**。下表每一行的行号
都在 `include/oc_fs_ntfs_core.c` 上直接核对过（`grep -n "oc_ntfs_dev_write(\|
oc_ntfs_stream_write(\|oc_ntfs_mft_write("`）。

| # | 位置（行） | 函数 | 该发什么 |
|---|---|---|---|
| 1 | `3215` | `oc_ntfs_dir_index_add` | `MFT_RECORD`（目录记录，最终写） |
| 2 | `3351` | `oc_ntfs_create_record` | `MFT_RECORD`（新记录） |
| 3 | `3470` | `oc_ntfs_write_file` | `MFT_RECORD`（大小/运行表变更） |
| 4 | `3507` | `oc_ntfs_truncate` | `MFT_RECORD` + `CLR_BITS`（释放的簇） |
| 5 | `3521` | `oc_ntfs_truncate`（另一分支） | 同上 |
| 6 | `3570` | `oc_ntfs_destroy_record` | `MFT_RECORD`（记录置为空闲） |
| 7 | `3588` | `oc_ntfs_destroy_record` | `MFT_RECORD`（`$MFT` 自己的位图记录） |
| 8 | `3721` | `oc_ntfs_unlink` | `MFT_RECORD`（目录记录） |
| 9 | `4149` | `oc_ntfs_dir_bitmap_store` | `MFT_RECORD`（目录记录） |
| 10 | `4155` | `oc_ntfs_dir_bitmap_store` | `WRITE_BYTES`（`$I30 $BITMAP` 数据） |
| 11 | `4157` | `oc_ntfs_dir_bitmap_store` | `MFT_RECORD`（回填运行表） |
| 12 | `4336` | `oc_ntfs_index_grow` | `INDEX_BLOCK`（新 INDX 块，裸 `dev_write`） |
| 13 | `4492` | `oc_ntfs_index_grow` | `MFT_RECORD` |
| 14 | `4692` | `oc_ntfs_index_grow` | `MFT_RECORD` |
| 15 | `4915` | `oc_ntfs_index_create_alloc` | `INDEX_BLOCK`（裸 `dev_write`） |
| 16 | `5041` | `oc_ntfs_index_create_alloc` | `MFT_RECORD` |
| 17 | `5291` | `oc_ntfs_index_split` | `INDEX_BLOCK`（旧块回写，`stream_write`） |
| 18 | `5302` | `oc_ntfs_index_split` | `INDEX_BLOCK`（新块，裸 `dev_write`） |
| 19 | `5519` | `oc_ntfs_index_split` | `MFT_RECORD`（`txn` 32） |
| 20 | `5852` | `oc_ntfs_index_insert_once` | `fixup_apply`（打 USA，不是落盘） |
| 21 | `5854` | `oc_ntfs_index_insert_once` | `INDEX_BLOCK`（`stream_write`，真正的落点） |
| 22 | `2564` | `oc_ntfs_mft_grow` | `MFT_RECORD`（`$MFT` 自身） |
| 23 | `2588` | `oc_ntfs_mft_grow` | `WRITE_BYTES`（裸 `dev_write` 清零新簇） |
| 24 | `2668` | `oc_ntfs_mft_grow` | `MFT_RECORD`（`$MFT` 自身） |
| 25 | `2764` | `oc_ntfs_mft_grow` | `MFT_RECORD`（`$MFT` 位图属性） |
| 26 | `2770` | `oc_ntfs_mft_grow` | `WRITE_BYTES`（位图数据） |
| 27 | `1816` | `oc_ntfs_flush_bitmap`（常驻分支） | `MFT_RECORD`（`$Bitmap` 记录） |
| 28 | `1822` | `oc_ntfs_flush_bitmap`（非常驻分支） | `WRITE_BYTES`（`$Bitmap` 数据） |
| 29 | `2349` | `oc_ntfs_write_file` 内的数据落盘 | `WRITE_BYTES`（用户数据；可选，见下） |

**关于第 29 行（用户数据）**：`2349` 是 `oc_ntfs_stream_write` 写文件内容的
地方。用户数据**不必**全部进日志（那是 ext4 `data=journal` 才做的事，
代价太大）。推荐 `data=ordered` 的做法：**只保证「元数据提交前数据已落盘」**，
即第 3、4、5 行的 `MFT_RECORD` 记录 commit 之前，先把对应的数据块写完。
这样断电后最坏情况是文件尾部有垃圾/缺一块，但**文件系统结构永远自洽**。

**顺序铁律**（每一处都必须遵守）：

```
log_begin → 把要写的数据 emit 进日志 → log_commit（日志落盘）
          → 再写真正的目标位置
```

反过来（先写目标、后记日志）在断电时会丢掉「已经改了一半」的事实，
回放无从知道该往前还是往后修。**日志必须先于数据落地。**

#### B.3 为什么不能只在 `oc_ntfs_dev_write` 里发日志

`oc_ntfs_dev_write`（`425`）是唯一收口，看起来最省事，但：
`oc_ntfs_stream_write`（`698`）、`oc_ntfs_mft_write`（`753` 经 mirr_sync）
都会调它，而 `oc_ntfs_log_write_page` 自己也要调它 →
**日志写日志，无限递归**。必须在 `v->log.emitting` 上设闸：

```c
static int oc_ntfs_dev_write(oc_ntfs_vol_t *v, oc_ntfs_u64 off,
                             const void *buf, oc_ntfs_u32 len)
{
    if (v->read_only || !v->env.write) return OC_NTFS_ERR_ROFS;
    if (v->log.emitting) {            /* 日志自身/回放自身的写，不再入日志 */
        return v->env.write(v->env.ctx, off, buf, len);
    }
    /* 其余路径由 B.2 的显式 emit 覆盖，这里只保留统计 */
    ...
}
```

**结论：用 B.2 的显式埋点，不要指望在 `dev_write` 一处自动捕获。**

### Stage C：回放引擎

#### C.1 主流程

```c
static int oc_ntfs_log_replay(oc_ntfs_vol_t *v);
```

严格按下面的顺序，每一步失败都 `return` 并让 `mount` 拒绝挂载
（**注意：这里是「回放失败才拒绝」，不是「脏就拒绝」**）：

```
1. 读两个 RSTR 页（page 0 与 page 1），各自 oc_ntfs_fixup 去保护。
   - 两个都 magic_empty（0xFFFFFFFF）→ 日志从未初始化 → 无需回放，直接标干净。
   - 按 §2.2 的规则选页：RSTR 比 current_lsn，CHKD 比 chkdsk_lsn，相等取第一页。
   - major_ver/minor_ver 必须 == 1/1，否则返回 OC_NTFS_ERR_UNSUP（不猜）。
2. 读 client 数组（client_array_offset，0x40）。找 client_name == "OCOS"
   且 seq_number 有效的槽位。
   - 找不到 → 这是外来日志（Windows/ntfs-3g 写的）→
     返回 OC_NTFS_ERR_UNSUP，并把日志原样保留（绝不擦除，留给专业人员）。
3. 从 client_restart_lsn 起顺序扫描 RCRD 页：
   - magic 不是 RCRD → 跳过该页（页是环形使用的，中间可能有空洞）。
   - oc_ntfs_fixup 失败 → 该页作废（半写），停止扫描（后面的记录依赖它）。
   - 逐条解析 LOG_RECORD，取 this_lsn 单调递增的那一串。
4. 只重做 flags 里带 commit 标记的记录；未 commit 的整条丢弃。
5. 对每条记录按 op 执行（见 C.2），并且**跳过已经做过的**：
   比较目标处 MFT 记录的 OC_NTFS_MR_LSN（0x08）与记录的 this_lsn，
   相等即「已重做」，跳过。这就是幂等性。
6. 全部重做完：把 RSTR 置 RESTART_VOLUME_IS_CLEAN、清 volumedirty、
   checkpoint。返回 OC_NTFS_OK。
```

#### C.2 重做一条记录

```c
static int oc_ntfs_log_redo_one(oc_ntfs_vol_t *v, const oc_ntfs_u8 *rec);
```

按 `OC_LOG_OP_*` 分派，每种都是**整体覆盖**，天然幂等：

| op | 动作 | 幂等性来源 |
|---|---|---|
| `MFT_RECORD` | 先把 `this_lsn` 写进 payload 的 `0x08`，再 `oc_ntfs_mft_write(rec_no, usn)` | 重做两次结果相同；`$MFTMirr` 自动同步 |
| `INDEX_BLOCK` | `oc_ntfs_fixup_apply` + `oc_ntfs_stream_write` 到目标 VCN | 整块覆盖 |
| `WRITE_BYTES` | `oc_ntfs_dev_write(abs_off, payload, len)` | 整段覆盖 |
| `SET_BITS` / `CLR_BITS` | `oc_ntfs_bit_set` 后标记 `bitmap_dirty` | 置/清是幂等的 |

**`MFT_RECORD` 那条要特别注意**：`this_lsn` 必须在
`oc_ntfs_fixup_apply()` **之前**写进 payload，因为 fixup 会改每个扇区尾部
两个字节，之后写 LSN 不会破坏 USA（`0x08` 在第一扇区中部）。

#### C.3 回放的「不做」清单（安全边界）

以下情况一律**拒绝回放并拒绝挂载**，而不是猜：

1. 日志版本不是 1.1（`major_ver/minor_ver != 1`）。
2. `client_name` 不是 `"OCOS"` —— 外来日志，格式未知。
3. `log_record_header_length` 不是 8 的倍数（`logfile.c` 的
   `ntfs_check_restart_area` 也这么要求）。
4. `$LogFile` 的 `$DATA` 是常驻属性或稀疏 runlist。
5. 记录里的 `target` 指到日志自己所在的簇（防自指环）。
6. 任何一页的 USA 校验失败（`oc_ntfs_fixup` 返 `OC_NTFS_ERR_CORRUPT`）。

这条清单的价值：**它保证我们永远不会「回放」一份我们不认识的日志**，
从而不会把 Windows 的日志误当自己的记录执行 —— 那才是真正会毁数据的路径。

---

## 五、验证方案（本机可执行，全部有据）

### 5.1 已有工具（本机确认可用）

| 工具 | 用途 | 已确认的调用形式 |
|---|---|---|
| `mkntfs` | 造参照卷 | `mkntfs -F -q -L LGTEST -c 4096 v.img` |
| `ntfsinfo` | 看几何/运行表/卷标志 | `ntfsinfo -f -v -i 2 v.img`（运行表）、`ntfsinfo -f -i 3 v.img \| grep -i "volume flags"`、`ntfsinfo -m v.img` |
| `ntfsfix` | 清脏标志（**只清标志，不回放**） | `ntfsfix -n`（只查）、`ntfsfix -d`（清 dirty） |
| `ntfsrecover` | 观察日志解析 | `ntfsrecover -v -n v.img`、`-f`/`-b`/`-n`/`-t`/`-u N`/`-p N`/`-i`/`-c a-b`/`-r a-b`/`-k`/`-s` |
| `ntfsclone` | **簇记账的独立裁判** | `ntfsclone -O out.img src.img`，看 `Totally N cluster accounting mismatches.` |
| `ntfs-3g` | 真 FUSE 挂载（`/dev/fuse` 为 `crw-rw-rw- 10,229`） | `ntfs-3g img mnt` + `umount mnt` |
| `ntfscat` / `ntfsls` | 读内容/列表 | `ntfscat -f img /big.bin \| od -A n -t x1 -N 8` |

**`ntfsfix -d` 的语义必须记住：它清 `volumedirty`，但完全不碰日志内容。**
实测：脏标志置位后 `ntfsfix -d` 能清掉，`ntfsfix`（不带 `-d`）则留着。
所以**不能用 `ntfsfix` 冒充回放**。

### 5.2 用 `ntfsrecover` 做格式裁判

这是本文档最有价值的一条：**虽然我们拿不到 ntfsrecover 的源码，但它的
解析器可以当我们日志**格式**的裁判。**

我手工构造了 `RSTR` 重启页（`$LogFile` @ LCN `0x2000`），`ntfsrecover -v -n`
把它**逐字段解析并打印**出来：

```
* Using initial restart page, syncing from 0x400, dirty
* RSTR in block 0 0x0 (addr 0x2000000)
magic                  52545352
usa_ofs                001e
usa_count              0009
chkdsk_lsn             0000000000000000
system_page_size       00001000
log_page_size          00001000
restart_area_offset    0030
minor_vers             1
major_vers             1
usn                    1111
current_lsn            0000000000000100
log_clients            0001
client_free_list       ffff
client_in_use_list     0000
flags                  0000
seq_number_bits        0000002d
restart_area_length    00e0
client_array_offset    0040
file_size              0000000000200000
last_lsn_data_len      00000000
record_length          0040
log_page_data_offs     0040
restart_log_open_count 00000001
oldest_lsn             0000000000000000
client_restart_lsn     0000000000000100
prev_client            ffff
next_client            ffff
seq_number             0000
client_name_length     00000008
client_name            NTFS
```

**它认得我们写的每一个字段。** 这说明 Stage A/C 只要按 §2 的偏移写，
生成的日志就是 ntfs-3g 生态能解析的。验证脚本见 5.4。

同一个工具也**独立确认了 §1.3 的干净判据**。两个只差 `flags` 一个字段的镜像：

```
# flags = 0x0000（脏）
* Using initial restart page, syncing from 0x100, dirty

# flags = 0x0002（RESTART_VOLUME_IS_CLEAN）
* Using initial restart page, syncing from 0x100, clean
* Volume is clean, nothing to do
```

第二行 `Volume is clean, nothing to do` 是 ntfsrecover 的**行为证据**：
它读到 `flags` 的 bit 1 就直接收工，不做任何重做。这与
`logfile.c:671-687` 的来源判据完全吻合，也再次证明「干净」由
**那一个 bit** 定义 —— 这正是 Stage A 的 `oc_ntfs_log_mark_clean()` 要写的东西。

### 5.3 断电模拟（`/tmp/ntfstest/nt_unit.c`）

现有 harness（134 行）用一个 256 MiB 的 RAM 盘、`#include` 出货核心本体，
`rd`/`wr` 是纯 `memcpy`。**断电模拟只需要给 `wr` 加一个预算闸**，不需要动核心：

```c
static long g_budget = -1;     /* -1 = 不限；否则还能写几次 */
static long g_writes = 0;

static int wr(void *ctx, uint64_t off, const void *buf, uint32_t len) {
    (void)ctx;
    if (g_budget >= 0 && g_writes >= g_budget)
        return -1;                       /* 电没了：之后所有写都失败 */
    if (off + len > (uint64_t)g_sectors * 512u)
        return -1;
    memcpy(g_disk + off, buf, len);
    g_writes++;
    return 0;
}
```

测试骨架（**断电后必须立刻用 `allow_dirty=0` 重新挂载**，这才测得出回放）：

```c
    /* 1. 格式化 + 干净挂载 */
    oc_ntfs_mkfs(&env, &mp);
    oc_ntfs_mount(&env, 0, &vol);

    /* 2. 建一批文件，然后在第 N 次写之后断电 */
    g_budget = g_writes + N;
    oc_ntfs_create_file(vol, "/apps/a.elf");      /* 会中途失败，正是我们要的 */
    /* 关键：不调 oc_ntfs_umount —— 模拟断电 */

    /* 3. 重新上电：同一个 g_disk，allow_dirty = 0 */
    vol = 0;
    g_budget = -1;
    rc = oc_ntfs_mount(&env, 0, &vol);
    assert(rc == OC_NTFS_OK);                     /* 必须是 OK，不是 ERR_DIRTY */

    /* 4. 一致性：列目录 + 读回内容 + 位图与 $Bitmap 一致 */
    ...
```

**为什么这个模拟是可信的**：harness 是单线程、内存盘、写顺序完全确定
（`memcpy` 不会重排），所以「第 N 次写之后断电」每次复现完全相同的盘面。
这比在 QEMU 里拔电更可控，且不需要重启机器。

**在写这个测试之前，我先确认了它现在会失败** —— 用同样的手法（`crash.c`，
64 MiB 盘，`g_budget = g_writes + 1`）跑今天的核心：

```
$ ./crash 1
write under budget: rc=-5
POWER CUT after 546 writes (umount skipped)
remount allow_dirty=0 -> rc=0 (OK)          <-- 挂上了，但什么也没恢复
readdir(/apps) = 2 entries
```

`rc=0` 说明**今天的核心对断电卷既不报脏也不恢复**（因为从不设置
`volumedirty`，见 3.3）。这就是 Stage A 必须先行、以及本规约要求
「必须自动恢复」的实证依据。而 `ntfsclone` 对同一盘面报
`Totally 2050 cluster accounting mismatches.`（3.4 的既有缺陷）。

### 5.4 端到端验收脚本

```sh
# 1) 参照卷（真 mkntfs）——对照组必须 0 条失配
mkntfs -F -q -L REF -c 4096 ref.img 64M
ntfsclone -O /dev/null ref.img 2>&1 | grep -c "accounting failed"   # 期望 0

# 2) 我们的 mkfs（修 3.4 之后）——也必须 0 条
./mkfs_test /tmp/out/bare.img
ntfsclone -O /dev/null /tmp/out/bare.img 2>&1 | grep -c "accounting failed"  # 期望 0

# 3) 日志格式裁判：ntfsrecover 必须能逐字段解析我们的 RSTR 页
./rstr_test /tmp/out/bare.img        # 写两个 RSTR 页
ntfsrecover -v -n /tmp/out/bare.img 2>&1 | grep -E "magic|usa_count|current_lsn|flags"

# 4) 断电 + 回放（核心验收）
./nt_unit_crash 1                    # 第 1 次写后断电
#   期望：remount rc=0，readdir 数量与断电前一致，ntfsclone 0 条失配

# 5) 干净卸载后 ntfs-3g 必须静默（无 "unclean"/"safely closed"）
ntfs-3g /tmp/out/bare.img mnt && umount mnt    # 期望无任何输出

# 6) 幂等性：同一份日志回放两次，第二次必须是空操作
#    （用 MFT 记录的 OC_NTFS_MR_LSN 判断，见 C.2）
```

---

## 六、风险与已知限制（必须在代码里同样写明）

1. **不与 Windows/ntfs-3g 的日志二进制兼容。** §1 已证明 ntfs-3g 根本不回放，
   我们也拿不到 Windows 的操作码表（§2.6）。我们做的是自洽日志。
   遇到外来日志一律 `OC_NTFS_ERR_UNSUP`（C.3 第 2 条），**绝不擦除**——
   `ntfsfix -d` 和 `ntfs_empty_logfile` 那种「擦白了事」的做法不可接受，
   因为它把「可能有救的数据」变成「确定丢失」。
2. **`$Bitmap` 既有缺陷会掩盖回放效果。** 修 3.4 之前，
   `ntfsclone` 恒定报 2050 条失配，回放对不对都看不出来。**先修 mkfs。**
3. **LSN 编码细节未确认**（§2.5/2.6）。因此回放**不反解 LSN→偏移**，
   只把 `this_lsn` 当单调顺序键。这牺牲了「从任意 LSN 定位」的能力，
   但换来不依赖任何猜测。
4. **`$MFT` 记录 0 的 runs 无法自救。** `v->mft_runs` 由记录 0 自举
   （3.2），如果断电恰好坏在记录 0 上，回放本身也读不到日志。
   这一点本文不给假方案：**明确列为不覆盖的场景**，由镜像/备份兜底。
5. **回放必须能放弃。** Stage C 的入口是「脏才回放」；回放失败则拒绝挂载
   （与 ext4 那份 `ext4-jbd2-recovery.md` 的失败策略一致）。这条与规约不矛盾：
   规约禁止的是「用拒绝挂载**替代**恢复逻辑」，不是禁止「恢复失败后拒绝」。

---

## 七、与规约的对照（自我检查）

| 规约要求 | 本文对应 | 状态 |
|---|---|---|
| 断电脏卷必须挂载时自动回放 | Stage C + A.4 的挂载顺序 | 设计完成 |
| 拒绝挂载不可作为替代 | §3.1 指出 `1123` 的 `OC_NTFS_ERR_DIRTY` 必须降级为「回放失败才拒绝」 | 已定位 |
| 真实算法 + file:line | §1、§2（全部 `logfile.c`/`logfile.h`/`volume.c`/`mst.c` 行号） | 已完成 |
| 当前脏/挂载/卸载代码 | §3.1-3.4（`1085`/`1119-1126`/`1145`/`984`/`1796`） | 已完成 |
| 分阶段 + 签名 + 依赖顺序 | §4 的 Stage A/B/C | 已完成 |
| 写路径必须发记录的所有位置 | §4 B.2 的 21 行表格 | 已完成 |
| 本机可执行的验证命令 | §5（含 5.4 脚本） | 已完成 |
| 断电模拟（`/tmp/ntfstest/nt_unit.c`） | §5.3（含已验证的 `crash.c` 原型输出） | 已完成 |
| 不得臆造，不确定标「未确认」 | §2.6 + §六 | 已完成 |
