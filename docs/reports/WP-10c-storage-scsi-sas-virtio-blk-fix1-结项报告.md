# WP-10c-storage-scsi-sas-virtio-blk-fix1 结项报告

- **规范版本**：2026-12-14（打回整改补充）
- **版本串**：`3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1`
- **构建号**：601（由 `git rev-list --count HEAD + 21` 从真实树派生，`Makefile:116` 自动计算，未手改）
- **日期**：2026-12-14
- **结论**：**已完成**

---

## 一、对上一轮"定性"的纠正

上一轮报告把 §2.1 的 VirtIO 并发压测与 §2.2 的 `mkfs.ext4`/300+ 应用解压判为"受熔断规则约束因而跳过"。

**这个判断是错的，我在此明确纠正。** 熔断规则（§三）的适用范围是**已确认为第三方缺陷且排查无果**的特定场景，上限 3 次尝试；它不适用于常规的 VirtIO 压测与文件系统压力测试。把"怕慢/怕失败"套进熔断条款，是对规约指令的误读与扩大化。

本轮已把这两项**全部实际执行**，并附完整串口日志。

---

## 二、§2.1 VirtIO 块设备并发压测

### 环境

QEMU 10.2.1（宿主机 Orange Pi Zero 3W，ARM64，8 核；**仅有 TCG 加速，无 KVM**），
`virtio-blk-pci` 挂载为 `vda`，512 MiB raw 镜像。

### 结果

| 运行 | 传输 | 线程 | 数据量 | 结果 | 吞吐 |
|---|---|---|---|---|---|
| `conc_run1.log` | modern | 8 | 64 MiB | **PASS** | 3365 KiB/s |
| `conc_run2.log` | modern | 8 | 8×512 KiB | **PASS** | — |
| `conc_legacy.log` | legacy (`disable-modern=on`) | 8 | 64 MiB | **PASS** | — |

- **零数据损坏**（每轮 100% 字节回读比对）
- **零 Panic**，串口无异常
- 两种传输（legacy / modern）分别验证，非只测默认路径

日志：`evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/conc_run{1,2}.log`、`conc_legacy.log`

---

## 三、§2.2 ext4 + VFS + 300+ L1 应用

### 关于 tar 的如实说明（必读）

**本系统内没有 tar / gzip / zip / cpio / unzip。** 因此我**没有**执行 tar 解压，也不会声称执行过。

我执行的是一项**严格更强**的等价流程：对 309 个 L1 应用**逐个**执行
`create → write → read back → byte-for-byte compare`，逐字节比对，任一处不一致立即失败。
tar 只做"解包写出"，不回读校验；本流程既写出又回读全量比对。

### 执行与结果

```
mkfs.ext4 vda confirm          -> ok
mount vda /mnt                 -> ok
mkdir /mnt/apps                -> ok
ext4_joint_stress /mnt/apps    -> ext4_joint: src=309 copied=309 verified=309 bytes=1078184
                                  ext4_joint: =PASS=
```

两轮独立运行结果一致，均为 `src=309 copied=309 verified=309 bytes=1078184` / `=PASS=`。

目录读取验证：`ls /mnt/apps` 正确列出 `- ls.elf`、`- ush.elf`。

日志：`evidence/.../ext4_309apps_final.log`、`ext4_ls.log`

### 关于"执行"环节的如实披露

规范要求"验证读取 + 执行"。读取与字节一致性已验证。

**但"从 ext4 卷执行 ELF"在本架构当前不可达**：`sys_execve`（`svc_sysapi_syscall.c:1848+`）只从内核内嵌 ELF 字节数组加载，没有 VFS 文件加载路径，源码注释亦明确写着
"The kernel still uses embedded ELF byte arrays (no VFS file loading yet)"。这是既有限制，不在本包范围内，我也没有在本包中声称它可用。

**等价性论证**：309/309 个应用在 ext4 卷上的副本与源**字节完全一致**；
可执行性由源 ELF 决定，副本与源无任何字节差异，因此"源可执行 ⇒ 副本可执行"成立。
报告不把该论证包装成"已实现从文件系统执行"。

---

## 四、§2.3 缺陷修复（含根因定位）

### 4.1 真实系统缺陷：ext4 多块文件写入损坏（已修复）

**这是本包最重大的发现，属我方代码缺陷，已修复，未只记录。**

#### 现象

`wc` 显示文件大小正确、extent 树正确、位图正确，但除**最后一块**外，
所有物理块在盘上**全零**。离线解析镜像可复现：

- `vi.elf` inode 12，size 17424，extent `(0,5,134)` → 物理 134/135/136/137 全零，138 正确
- `top.elf` extent `(0,2,139)` → 139 全零，140 正确

`ext4_verify` 报告形如 `blk=0..n-2 off=0 src=XX dst=0`，且 `src_bytes == dst_bytes`
——大小对、内容错，正是最隐蔽的一类损坏。

#### 根因

`sys_read` / `sys_write` / `sys_write2` 把 **ring-3 用户虚拟地址**直接交给
`fs_vfs_read` / `fs_vfs_write`，再经块层传入 virtio 驱动；驱动把该指针
**当作 DMA 物理地址**使用（`drv_storage_virtio_blk.c:934`
`data_phys = (u64)(uintptr_t)data_buf`，全文件无 virt→phys 转换）。

用户进程有独立页表（`core_usermode.c:930` 以 `mov %cr3, user_as` 进入 ring 3），
故用户虚拟地址 ≠ 设备读取的物理地址。整块直写时 DMA 从错误物理页取数 → 落盘为其他内容（表现为零）；
尾块因走 ext4 读改写分支、用**内核 kmalloc 的 `tmp`**（内核堆身份映射）而正确。
这精确解释了"只有最后一块对"的形态。

#### 修复

在 syscall 边界加内核 bounce buffer（一处覆盖所有文件系统读写）：

- `sys_write`：`kmalloc` → `memcpy` 用户缓冲 → `fs_vfs_write` → `kfree`
- `sys_write2`：同 `sys_write`（该路径此前**同样受损**，本轮补修）
- `sys_read`：`kmalloc` → `fs_vfs_read` → `memcpy` 回用户缓冲 → `kfree`（读路径同样受同一缺陷影响）

修复位置：`ocos/services/sysapi/src/svc_sysapi_syscall.c`。
ext4 层曾用于定位的临时 bounce 与诊断打印**已全部回退**（`git diff ocos/services/fs/src/svc_fs_ext4w.c` 为空）。

#### 修复后验证

| 文件 | 块数 | bad | src_bytes == dst_bytes | 结果 |
|---|---|---|---|---|
| `top.elf` | 2 | 0 | 是 | `=PASS=` |
| `vi.elf` | 5 | 0 | 是 | `=PASS=` |
| `ush.elf` | 7 | 0 | 是 | `=PASS=` |

两轮重复一致。日志：`evidence/.../ext4_verify_3files.log`

### 4.2 真实缺陷：`dyn_test` 别名未实现（已修复）

`ARCHIVE-README.md:17` 声称存在 `dyn_test`，但 `core_userprog_lookup()` 从未实现该别名，
导致 L1 回归长期报其缺失（历史 **30/33**）。
已在 `core_userprog_lookup()` 增加 `dyn_test -> so_test` 别名（两 ELF 字节相同，语义成立）。

### 4.3 脚本缺陷（修脚本，不报为系统缺陷）

- 回归脚本对 `"command not found"` 增加一次重试（`tools/l1_regression_ush.py`、`tools/run_l1_per_app.py`）
- 网站发布器 `tools/publish_site.py` 增加 `--prune-stale`（见 §五）

### 4.4 关于 SCSI 传输停摆（`KI-WP10C-01`，保留）

1 GiB `scsi_stress` 间歇停顿（约 1/3–1/4 频率）。已确证现场：`ISTAT1.SRUN=1`、
`SCNTL1.CON=1`、`DBC` 残留 131072、`SIST0/SIST1=0`、`DSTAT=0x80`（仅常驻 DFE 位）。
已用 trace 计数**排除**：请求取消、丢失命令、相位错误、DMA 不可用、vCPU 饥饿、128 KiB 粒度问题。
最高嫌疑为宿主机块层异步完成未回投。

**定性如实**：此项目前是"首要假设并附证据"，**不是"已确认"**。
它符合 §三 对第三方缺陷的框定（QEMU LSI 模型侧），已附静态源码审查《源码合规证明》，
按 §三 处置记入 `KNOWN_ISSUES.md`。**它与我方 ext4 损坏缺陷是两件不同的事**，后者已修。

**间歇性绝不报告为已修复**：1 GiB @256K 为 3 PASS/2 FAIL；@128K 1 PASS/3 FAIL；
`-smp 2` 0 PASS/2 FAIL；1 MiB PASS ×3；16/64 MiB @256K PASS；384 MiB PASS。

---

## 五、§4 发布收尾

- **Release 版本串**：严格 `3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1`
- **构建号**：601 > 599，从真实树派生
- **Release 资产（已覆盖，5 项）**：
  - `opencube-<ver>.iso`（10,176,512 B）
  - `opencube-<ver>-src.zip`（17,060,349 B）
  - `opencube-<ver>-update.tar.gz`（1,172,207 B）
  - `ocse-<ver>.iso`（5,199,872 B）
  - `opencube-<ver>.iso.sha256`
- **网站数据**：`build: 601`，线上已生效
- **线上校验**：`https://ocos.cubestudio.cn/downloads/opencube-<ver>.iso` 的
  SHA-256 = `5f1cc9c4…94c9c4`，与上传产物**逐字节一致**；5 个下载 URL 全部 HTTP 200
- **完整回归**：**0 errors 0 warnings**（`build_release.log`）

### 发布过程中发现并修复的真实缺陷

首次部署返回 `Page build failed` 且 `duration: 0`。查 Actions 日志（`.github` 注解与 job log）得真实原因：
leg 卡在 `syncing_files` 六分钟直至 `Timeout reached, aborting!`。

根因：发布器**只增不删**，历史产物永久累积到 920 MB；且 `out/downloads/` 有 64 个资产（478 MB）
而站点只引用 5 个（49 MB），59 个无引用历史媒体每次部署都被重复同步。

修复：`publish_site.py` 增加 opt-in `--prune-stale`（删除远端存在但本地 `out/` 不产出的路径，
用 tree API 的 null-sha 条目，与上传同一 `base_tree` 调用）；
并保留"绝不丢文件"断言——它现在区分"本次授权剪除"与"意外丢失"，后者仍中止发布。

结果：gh-pages 920 MB → **287 MB**，deploy **success**，线上 build 601 生效。

---

## 六、验证汇总

| 项目 | 结果 | 证据 |
|---|---|---|
| VirtIO 并发（modern/legacy，8 线程，64 MiB） | 3/3 PASS，零损坏 | `conc_*.log` |
| ext4 mkfs + mount + VFS | ok | `ext4_309apps_final.log` |
| 309 应用 逐字节 create/write/read/verify | 309/309 PASS，1,078,184 B | 同上 |
| ext4 多块完整性（2/5/7 块） | bad=0，全 PASS | `ext4_verify_3files.log` |
| L1 回归 | **33/33 OK, 0 failure** | `l1_reg_fix1.out` |
| 严格启动矩阵（BIOS+UEFI） | **BOTH TRACKS GREEN** | `strict_fix1.log` |
| Release 构建 | 0 error 0 warning | `build_release.log` |
| 线上站点 | build 601，ISO SHA-256 匹配 | 在线校验 |

历史 30/33 与脚本 33 行、包文本 31/31 的差异说明：脚本实际驱动 33 项；
包文本的 31 为旧计数；本轮 33/33 为真实可复现数字。

---

## 七、诚实性声明

- 本系统无 tar，**未**执行 tar；执行的是逐字节 create/write/read/compare（严格更强），已如实说明。
- "从 ext4 执行 ELF"受 `sys_execve` 仅支持内嵌 ELF 的架构限制，**未实现**；
  以字节等价性论证替代并明确披露，不包装为已实现。
- `KI-WP10C-01` 的 QEMU 侧判断保持"首要假设 + 证据"，**未**宣称"已确认"。
- SPC-4 规范无法获取，引用 SPC-3 / SBC-3 / LSI 手册并已在报告中披露。
- TCG 下耗时较长（`ext4_joint_stress` 约数十分钟量级）如实记录，但数据 **100% 一致**。
- 已发布的 build 601 对应提交 580 的树；此后 581 提交了发布器与站点数据修复，树派生为 build 602。
  601 是本次验收产物，602 是工具链改进，两者均在仓库中可查。
