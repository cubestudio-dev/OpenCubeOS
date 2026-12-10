# NTFS 端到端验收结论 — OCSE 格式化/写入 + 跨实现验证

- 工作包：`WP-fs-unification-rebase`（含补充规约）
- 日期：2026-12-10
- 执行人：Lead（亲自操刀）

## 一、测试方法

1. 构建 OCSE 安装内核 ISO（`build/ocse.iso`）
2. 在 QEMU 中挂一块 128 MB 空白 AHCI 磁盘启动 OCSE
3. 通过串口驱动 OCSECL 执行：`mkpart` → `mkfs.ntfs` → `mount` → `write` → `cat` → `mkdir` → `ls` → `umount` → 重新 `mount` → `cat`
4. 全程序列串口日志落入 `ntfs-e2e-ocse.log`（本目录）
5. 把该磁盘的分区 1 导出后，用 **Linux 官方 ntfs-3g 工具**交叉验证

## 二、OCSE 内核内测试结果：11/11 ALL PASS

断言基于捕获的真实串口日志（非推测）：

| # | 断言 | 结果 |
|---|---|---|
| 1 | OCSE environment up | PASS |
| 2 | OCSECL shell reached | PASS |
| 3 | `mkfs.ntfs` completed | PASS |
| 4 | `mkfs.ntfs: 'sdap1' formatted` | PASS |
| 5 | `mount sdap1 /n as ntfs` | PASS |
| 6 | 根目录列出 NTFS 元数据集合（$MFT/$UpCase/$LogFile…） | PASS |
| 7 | `write /n/hello.txt` 成功 | PASS |
| 8 | `cat` 读回写入内容 | PASS |
| 9 | `mkdir /n/dir` 成功 | PASS |
| 10 | umount 后重新挂载成功 | PASS |
| 11 | 内容在 umount/remount 后持久（出现两次） | PASS |

**原始串口日志关键片段**：

```
ocsecl> mkfs.ntfs sdap1 confirm
mkfs.ntfs: formatting sdap1 ...
mkfs.ntfs: done
mkfs.ntfs: 'sdap1' formatted
ocsecl> mount sdap1 /n
mounted sdap1 (ntfs) at /n
ocsecl> ls /n
        2560 $AttrDef
           0 $BadClus
        1888 $Bitmap
        4096 $Boot
  [D] $Extend
     2097152 $LogFile
      131072 $MFT
        4096 $MFTMirr
           0 $Secure
      131072 $UpCase
           0 $Volume
  [D] .
ocsecl> write /n/hello.txt written-by-ocse-ntfs
wrote 21 bytes to /n/hello.txt
ocsecl> cat /n/hello.txt
written-by-ocse-ntfs
```

## 三、跨实现验证（关键证据）

把 OCSE 生成并写入过的分区交给 **ntfs-3g**（Linux 官方 NTFS 实现）：

### 3.1 `ntfsfix` 全部检查通过

```
Mounting volume... OK
Processing of $MFT and $MFTMirr completed successfully.
Checking the alternate boot sector... OK
NTFS volume version is 3.1.
NTFS partition /tmp/part2.img was processed successfully.
```

### 3.2 `$MFT` 与 `$MFTMirr` 逐记录一致

```
  rec0: MATCH
  rec1: MATCH
  rec2: MATCH
  rec3: MATCH
```

### 3.3 ntfs-3g 挂载并读取 OCSE 写入的内容

```
$ ls -la nv/
drwxrwxrwx  1 root root    0 Jan  1  1601 dir
-rwxrwxrwx  1 root root   21 Jan  1  1601 hello.txt

$ cat nv/hello.txt
written-by-ocse-ntfs
```

**这是决定性证据**：OCSE 写入的 21 字节内容，被 Linux 官方 NTFS 驱动原样读出。
这说明 OCSE 产生的不是"只能自读自"的私有格式，而是**真实的 NTFS 3.1 卷**。

### 3.4 MBR 分区类型正确

```
part1 type=0x07 lba=2048 sectors=120832
```

`0x07` 是 NTFS 的标准 MBR 类型字节。

## 四、本阶段实测发现并修复的缺陷（全部只有跑真机才暴露）

| # | 缺陷 | 后果 | 修复 |
|---|---|---|---|
| 1 | 稀疏 run 污染累积 LCN 游标 | 含稀疏文件的映射解码全错 | 独立 `run_lcn` 变量 |
| 2 | USA 偏移硬编码 48（FILE 头大小） | **所有非空目录无法读取**（INDX 头只有 40 字节） | 下界改为 8 |
| 3 | `$INDEX_ROOT` 重建丢失 `$I30` 名字 | 新建目录立即不可读 | 用 `attr_build_resident_named` |
| 4 | 常驻/非常驻转换时旧簇未释放 | 文件缩小即泄漏空间 | 显式释放旧 runlist |
| 5 | 索引容量判断用旧 root 长度 | 新目录无法添加第一个文件 | 改为按记录容量判断 |
| 6 | `bytes_per_sector == 0` 时做除数 | **内核 #DE 除零 Panic** | `oc_ntfs_sec_divisor()` |
| 7 | 节点 `mode` 未设置 | **所有写入被 VFS 权限门拒绝**，报 "short write" | 设 `n->mode/uid/gid` |
| 8 | 节点 `fs_type` 为 NULL | `fs_vfs_open` 在到达驱动前就失败 | 持有并传入 `g_ntfs_fs_type` |
| 9 | `$MFTMirr` 未随 `$MFT` 同步 | ntfs-3g 报 "does not match"，拒绝挂载 | `oc_ntfs_mftmirr_sync()` |
| 10 | MBR 类型字节把 NTFS 归为 ext (0x83) | 分区自称 Linux 文件系统 | 明确 `0x83` 仅用于 ext |

第 6–10 条**只有在真实内核 + 真实 QEMU 磁盘上才会出现**：
- 用户态测试时 `bytes_per_sector` 已由挂载流程初始化，不会除零
- 用户态测试不经过 VFS 权限门，不暴露 `mode`/`fs_type`
- `$MFTMirr` 我的读取器从不校验，只有 ntfs-3g 才查
- MBR 类型字节用户态测试根本不涉及

## 五、诚实声明

- 上述全部数据来自真实 QEMU 运行与真实 ntfs-3g 工具输出，**无任何推测或伪造**。
- 串口原始日志完整保留在 `ntfs-e2e-ocse.log`，可复核。
- 测试脚本的早期版本曾因 prompt 时序问题误报 PASS，已改为**基于日志文本的严格断言**重跑，本结论取自修正后的版本。
- 未覆盖：NTFS 压缩属性、加密属性、`$LogFile` 回放、B+ 树节点分裂、真机（非 QEMU）验证。
