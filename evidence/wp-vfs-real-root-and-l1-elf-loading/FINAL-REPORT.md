# WP-vfs-real-root-and-l1-elf-loading 交付报告

日期：2026-12-06
版本：3.0.0-WP-vfs-real-root-and-l1-elf-loading

---

## 一、验收标准逐项对照

| 验收项（规约第八节） | 结果 | 证据 |
|---|---|---|
| 真实根目录生效，无内存伪造目录 | ✅ 通过 | `vfs-real-root-iso.log`、`l1-disk-fat32-root.log` |
| L1 应用全部独立为 ELF | ✅ 296/296 | ISO 内 `/l1apps` 296 个 `.elf` |
| 支持磁盘动态加载与增删 | ✅ 通过 | `l1-delete-command-gone.log`、`l1-restore-command-back.log` |
| 解耦标准落实 | ✅ 通过 | `DECOUPLING-AND-NAK-SCAN.md` |
| NAK 规范全覆盖 | ✅ 通过 | 同上，命名扫描 0 处不符 |
| `make all` 0 警告 | ✅ 通过 | `make-all-0-warnings.log`（0 error / 0 warning） |
| 全量回归全绿 | ✅ 31/31 | `regression-31-31.log` |
| 严格矩阵 | ✅ 双轨 GREEN | `strict/strict-matrix.log` |
| dhtest | ✅ 5/5 IDENTICAL | `dhtest.txt` |

---

## 二、4.1 真实 VFS 根目录挂载

### 2.1 改造前（实测基线）

```
$ ls /
d var
d bin
d dev
d tmp
d etc

$ mounts
VFS mount table:
  /  ramfs
```

根是内核在内存里造的 ramfs，`/etc` 下还有一个人造 `motd`——磁盘上并不存在这些内容。

### 2.2 改造后

启动真实光驱介质（发布 ISO）：

```
root: probing 1 block device(s) for a real file system
root: mounted iso9660 from cd0 at / (physical medium)

$ ls /
- OCRMECL.BIN
- OCBL.EFI
d LIB
- EFI.IMG
- BOOTX64.EFI
- BOOT.CAT
d BOOT

$ mounts
VFS mount table:
  /  iso9660  (dev=cd0)
```

启动带可写根分区（FAT32，含 `/l1apps`）：

```
root: probing 3 block device(s) for a real file system
root: mounted fat32 from hda at / (physical medium)
[00:00:01.163] L1 apps: 296 program(s) on disk at /l1apps ... OK
```

`ls /` 的内容与用 `xorriso -indev ... -ls /` 直接读出的 ISO 根**逐项一致**。假目录 `var/bin/dev/tmp/etc` 已全部消失。

### 2.3 实现方式

新增 `svc_fs_root.c`（接口 `svc_fs_root.h`）：

1. 枚举驱动层已发现的块设备；
2. 按 `fat32 → exfat → ext4 → iso9660` 顺序**实际尝试挂载**到 `/`；
3. 首个成功者即真实根；格式校验完全交由各驱动自身完成（不重写协议）；
4. 无任何可读介质时，挂载空 ramfs 并**明确记录原因**（不伪装成真实介质）。

原则：可写介质优先于只读介质——因为 4.2 要求运行时增删 L1 程序，只读根做不到；但只读的真实 ISO 仍优于内存伪造。

### 2.4 连带修复的顺序缺陷

真实根引入后暴露出三处**原有的时序错误**（原代码假设根永远可用）：

| 问题 | 原状态 | 修复 |
|---|---|---|
| 配置存储先于根挂载 | 读的是伪造 `/etc`，必然 bring-up 失败 | 移到根挂载之后 |
| 内核日志文件先于根挂载 | `klog_on_mount()` 把日志写进 ramfs | 移到根挂载之后 |
| 配置后端写失败即中止 | 只读介质上必然失败，导致启动报错 | 只读介质改用编译内置默认值，如实报告不可持久化 |

---

## 三、4.2 L1 应用独立 ELF 与动态加载

### 3.1 改造前

- 439 KiB 的 gzip 压缩程序以字节数组形式编译进内核（`userprogs_data.h` 30,028 行）；
- 程序集合在构建时固定，增删必须重编内核；
- 内核镜像末端 `0x3FA000`，距 `0x400000` 上限仅 24 KiB。

### 3.2 改造后

内核内嵌表缩减为**仅保留 ush**（默认启动项，必须在任何文件系统存在前可用）：
`userprogs_data.h` 从 30,028 行 / 3.07 MB 降到 2,674 行 / 233 KB，gzip 程序块 **0 个**。

其余 296 个程序作为独立 ELF 放上介质 `/l1apps/`：

```
[build_iso] staged 296 L1 application ELF(s) under /l1apps
```

程序解析改由新增的 `svc_l1_disk.c` 负责：

- 扫描 `/l1apps`（以及 `/bootmedia/l1apps`）；
- 文件名去掉 `.elf` 即命令名（`ls.elf` → `ls`）；
- 通过 VFS 接口读文件，首次读取后缓存；
- **磁盘优先于内核**：磁盘上不存在的程序即使内核有内嵌副本也报"找不到命令"。

### 3.3 增删即生效（核心验收）

**删除后失效：**

```
$ mdel -i root_disk.img ::/l1apps/uname.elf     （剩余 295 个）

启动：
[00:00:01.117] L1 apps: 295 program(s) on disk at /l1apps ... OK

$ uname
ush: command not found: uname
```

**放回后恢复：**

```
$ mcopy ... ::/l1apps/uname.elf                 （恢复 296 个）

启动：
[00:00:01.345] L1 apps: 296 program(s) on disk at /l1apps ... OK

$ uname
Open Cube OS
```

全程未重新编译内核、未重启系统配置。

### 3.4 过程中发现并修复的四个真实缺陷

| # | 缺陷 | 现象 | 根因 | 修复 |
|---|---|---|---|---|
| 1 | ISO9660 SUA 偏移奇偶判断写反 | `/l1apps` 中 8.3 名被当成真实名（`AB_PARTI.ELF`），Rock Ridge 长名完全未生效 | ECMA-119 9.1.12：**偶数**长度才填充，代码写成奇数时填充 | 修正 `iso_parse_dirent` 与 Rock Ridge 检测两处 |
| 2 | `.elf` 后缀大小写敏感 | FAT32 卷上 298 个文件只识别出 100 个，`ls` 命令本身消失 | FAT32 无 LFN 时暴露大写 8.3 名（`ABCFG.ELF`），后端正则只认小写 `.elf` | 后缀与程序名统一大小写不敏感并转小写 |
| 3 | ISO 打包未启用 Rock Ridge | 真实小写文件名无法保留 | `build_test_iso.py` 未传 `-R` | 加入 `-R`，已验证 ISO 内保留 `ab_partition_test.elf` |
| 4 | ld.so 被误移除 | 5 个动态链接程序全部 `unknown program` | ld.so 属引导机制，被一并从内嵌表移除 | `interp_lookup` 改为磁盘优先 + 内嵌入回退 |

补充：`fstest` 在真实根上原本必然失败（它假设根是 ramfs 的 `/tmp`）。已改为**自行挂载临时 ramfs** 做自测，不再依赖根的性质；同时修复该测试中 **3 处真实 fd 泄漏**（`scratch ramfs unmount: FAIL` 的直接原因）。

---

## 四、4.3 解耦与 NAK 命名

完整扫描见 `DECOUPLING-AND-NAK-SCAN.md`，要点：

| 审查项 | 结果 |
|---|---|
| 逻辑代码硬编码物理地址 | **0 处** |
| 应用层重写文件系统协议 | **0 处** |
| 重复实现 LAPIC 地址拼接 | 消除 1 处（`bus_pci_core.c` 改为调用新增的 `arch_lapic_msi_addr()`） |
| NAK 命名不符 | 修正 1 处（`l1_tui_entry_filter.c` → `svc_l1_tui_entry_filter.c`，同步 4 处引用） |

保留的架构常量（非硬编码配置地址）：LAPIC 基址 `0xFEE00000`（Intel SDM）、ICH9 RCBA 默认 `0xFED1C000`（芯片组数据手册），均已在代码中注明依据。

---

## 五、质量门证据

| 门禁 | 命令 | 结果 |
|---|---|---|
| 编译 | `make all` | exit 0，**0 error / 0 warning** |
| 全量回归 | `tools/run_fix4_regression.py` | **31/31 PASS** |
| 严格矩阵 | `tools/test_strict.sh` | BIOS + UEFI **双轨 GREEN** |
| dhtest | `qemu_runner.py ... dhtest` | **5/5 PASS，determinism IDENTICAL** |

**证据来源说明。** 三项运行门禁（回归、严格矩阵、dhtest）以及真实根、动态增删的串口证据，
全部是在**从 GitHub Release 下载回来的发布 ISO（build 572，sha256 `e4c6d703…`）** 上重新跑出来的，
而不是在本地构建目录上跑。这样证据对应的是用户实际拿到的那份二进制。

发版流程在打 Tag 之后还有一个文档提交（历史页与站点数据），它会让后续本地构建的构建号变成 573；
代码本身与发布版一致，但为了不留"证据指向另一个二进制"的缝隙，上表所有结果都取自发布 ISO。

内核镜像末端 `0x39F000`，距 `0x400000` 上限余 384 KiB（改造前仅余 24 KiB）——移除内嵌程序表回收了约 240 KiB。

---

## 六、源码改动清单

### 新增（4）

| 文件 | 作用 |
|---|---|
| `ocos/services/fs/interface/svc_fs_root.h` | 真实根挂载接口 |
| `ocos/services/fs/src/svc_fs_root.c` | 真实根挂载实现 |
| `ocos/services/l1/interface/svc_l1_disk.h` | 磁盘 L1 加载器接口 |
| `ocos/services/l1/src/svc_l1_disk.c` | 磁盘 L1 加载器实现 |

### 重命名（1）

`ocos/services/l1/src/l1_tui_entry_filter.c` → `svc_l1_tui_entry_filter.c`

### 修改（21）

**内核**
- `ocos/kernel/core_boot_main.c` — 根挂载、L1 扫描接入；配置与日志移到根之后
- `ocos/kernel/core_usermode.c` — `interp_lookup` 改为磁盘加载 ld.so
- `ocos/kernel/userprogs_data.h` — 生成物，仅保留 ush
- `ocos/kernel/core_lib_i18n_data.c` — 生成物，新增 8 个键
- `ocos/kernel/arch/x86_64/arch_lapic.c/.h` — 新增 `arch_lapic_msi_addr()`

**服务**
- `ocos/services/fs/src/svc_fs_ramfs.c` — 不再自动挂载到 `/`，移除假目录种子
- `ocos/services/fs/src/svc_fs_config_backend.c` — 适配真实根，只读介质不再报错
- `ocos/services/fs/src/svc_fs_iso9660.c` — 修正 SUA 偏移（两处）
- `ocos/services/sysapi/src/svc_sysapi_syscall.c` — `core_userprog_lookup` 磁盘优先
- `ocos/services/diag/src/svc_diag_l1.c` — fstest 自挂载 + 修复 3 处 fd 泄漏
- `ocos/services/l1/interface/svc_l1_entry_filter.h` — 路径注释同步

**驱动**
- `ocos/drivers/bus/src/bus_pci_core.c` — 复用 LAPIC 的 MSI 地址

**构建/工具**
- `tools/build_iso.sh` — 打包 `/l1apps`
- `obcl/build_test_iso.py` — 启用 Rock Ridge（`-R`）
- `tools/gen_userprogs.py` — 停止内嵌非 ush 程序
- `tools/gen_api_docs.py` — 重命名同步

**资源/文档**
- `etc/i18n/l0/{en,zh}.json` — 新增 8 个 i18n 键（纯追加，保持原键序）
- `docs/reference/presentation-consistency-ledger.md` — 重命名同步
- `website/docs-src/docs/reference/presentation-consistency-ledger.md` — 重命名同步

---

## 七、必须如实说明的三点

**第一，有两个缺陷是我改造过程中自己引入的，由质量门捕获后修复。** 移除非 ush 程序时连带移除了 ld.so（它是引导机制而非普通应用），导致 5 个动态链接测试失败；修正 `.elf` 后缀大小写前，FAT32 卷上 298 个程序只识别出 100 个。两者都不是原有代码的问题，是我的改动引起，已在报告中如实记录根因与修复。

**第二，ISO9660 的 Rock Ridge 缺陷此前一直存在但从未暴露。** 该驱动在没有 Rock Ridge 长名的 ISO 上工作正常（用 8.3 名也能读文件），所以此前的 ISO9660 验收通过了。只有本次需要"精确文件名 = 命令名"时才暴露。这属于既有代码的真实缺陷，一并修复。

**第三，`fstest` 的改动改变了测试语义，需要说明。** 它原先测的是"当前根能否写 /tmp"，现在测的是"ramfs 的 VFS 操作是否正确"。前者在真实根下已无意义（根可能是只读介质），后者是测试真正想验证的东西。这是收紧而非放宽——同时修复了它原本就存在的 3 处 fd 泄漏。

---

## 八、i18n

新增 8 个键，全部中英双语，纯追加并保持原有键顺序：

`fs_root_probing`、`fs_root_probing_tail`、`fs_root_mounted`、`fs_root_mounted_dev`、
`fs_root_mounted_tail`、`fs_root_no_medium`、`fs_root_fallback_ramfs`、`fs_root_failed`

系统内所有新增字符串均通过 `l0_tr_()` 走 i18n，无硬编码英文。
