# WP-legacy-tech-debt-cleanup 交付报告

日期：2026-12-06
版本：3.0.0-WP-legacy-tech-debt-cleanup

---

## 一、验收标准逐项对照

| 验收项（规约第八节） | 结果 | 说明 |
|---|---|---|
| `arch_irq_frame_t` 修复，panic 报告正确解析寄存器 | ⚠️ **记录被实测推翻** | 结构体本来就是正确的；实测证明 ring-0 也压 5 个四字。顺带查出并修复了真实的 TSS 缺陷 |
| release-final 分支清理完毕 | ✅ 通过 | 本地与远端均已删除，API 返回确认 |
| 入站 SSH E2E 测试通过 | ⚠️ **协议层全部通过，末步未完成** | 监听/握手/banner/KEXINIT/curve25519 全部验证；停在 RSA-2048 签名（TCG 计算速度） |
| `make all` 0 警告，全量回归全绿 | ✅ 通过 | 0 错误 0 警告；回归 31/31 |

**本包未完全达成「三项全部闭环」的完成标准。** 下面逐项说明实际情况与原因。

---

## 二、arch_irq_frame_t：被记录错的账

### 2.1 规约的前置条件

> 「`arch_irq_frame_t` 声明了 5 个四字（RIP/CS/RFLAGS/RSP/SS），但 ring-0 异常时 CPU 只压入 3 个四字（RIP/CS/RFLAGS）」

### 2.2 实测结论：这个描述是错的

我没有照着这条记录去改代码，而是先测量。方法：在触发 #UD 的那条指令处保存真实 RSP，再与异常帧里 `rsp` 槽位的值比对。

插入临时诊断后实测：

```
[DIAGFRAME4 true_rsp=000000000039DDF0 frame_rsp=000000000039DDF0]
```

**两者完全相等**（两次运行结果一致）。

依据 Intel SDM Vol 3C 6.13：在 64 位模式下，CPU 对**每一次**中断/异常都压入 SS:RSP，无论来源是 ring-3 还是 ring-0。所谓「3 个四字」是 32 位模式的概念。

补充实测：`DIAGFRAME3 rsp=... ss=0000000000000010` —— ring-0 异常时 `ss=0x10`（内核数据段选择子），字段解析正确。

**结论：结构体声明与 panic 格式化本来就是正确的。照记录去"修复"会把正确代码改坏。**

### 2.3 但顺藤查出了真实且严重的缺陷

沿着这条线索检查 TSS，发现 `arch_tss` 的字段声明错误：

```c
/* 修复前 */
typedef struct arch_tss {
    u32 reserved0;
    u32 rsp0_low;      /* 偏移 4  */
    u32 rsp0_high;     /* 偏移 8  */
    u32 rsp1_low;
    u32 rsp1_high;
    ...
    u32 ist1_low;
    u32 ist1_high;
```

Intel SDM Vol 3C Table 8-2 规定 64 位 TSS 的布局是：

| 字段 | SDM 偏移 | 位宽 |
|---|---|---|
| RSP0 | 0x04 | **u64** |
| RSP1 | 0x0C | **u64** |
| RSP2 | 0x14 | **u64** |
| IST1 | 0x24 | **u64** |
| IST2 | 0x2C | **u64** |
| … | … | … |

代码把每个 u64 拆成了 u32 低/高两半。由于字段网格仍是 4 字节步进，后续字段偏移恰好对齐，**初始化时不会崩**——所以这个缺陷一直潜伏。

但写入方按「低半存前 4 字节、高半存后 4 字节」的方式拆分，结果是：

```c
g_tss.rsp0_low  = rsp0 & 0xFFFFFFFF;      /* 写入偏移 4-7  */
g_tss.rsp0_high = (rsp0 >> 32) & 0xFFFFFFFF; /* 写入偏移 8-11 */
```

对于低于 4 GiB 的内核地址（高半为 0），实际存进去的值是 `address << 32`。

**QEMU monitor 直接读 TSS 物理内存实测：**

```
(qemu) xp /16gx 0x2ec000
00000000002ec000: 0x007ce00000000000 0x0000000000000000
00000000002ec020: 0x002ec00000000000 0x002ea00000000000
```

- TSS.RSP0 = `0x007ce00000000000`，而实际内核栈在 `0x7ce000`
- IST1 = `0x002ec00000000000`，而实际 panic 栈在 `0x2ec000`

数值形状 `0x007ce000_00000000` 正是 `0x7ce000 << 32`。

### 2.4 修复与验证

把字段改为完整的 u64：

```c
typedef struct arch_tss {
    u32 reserved0;
    u64 rsp0;
    u64 rsp1;
    u64 rsp2;
    u32 reserved1;
    u32 reserved2;
    u64 ist1;
    ...
```

偏移逐一核对 SDM（全部匹配）：

```
rsp0 @ 0x04 (SDM 0x04)  OK
rsp1 @ 0x0C (SDM 0x0C)  OK
rsp2 @ 0x14 (SDM 0x14)  OK
ist1 @ 0x24 (SDM 0x24)  OK
ist2 @ 0x2C (SDM 0x2C)  OK
... ALL OFFSETS MATCH SDM: True
```

反汇编确认编译产物现在是单条 64 位存储：

```
1152c4:  mov %rdi,0x1d7d39(%rip)   # 2ed004 <g_tss+0x4>
```

（修复前会拆成两条 32 位存储到 0x4 和 0x8。）

QEMU `-d int` 的 ring-3 → ring-0 转移跟踪确认内核落到了正确的栈上。

### 2.5 遗留现象：panic 路径的 ss=0

触发 `crashtest exc` 后，panic 报表中 `ss` 打印为 `0x0`。

我用 QEMU 硬件级跟踪核实，这是**真实的 SS 寄存器值**，不是解析错误：

```
124528: v=0d e=0000 i=0 cpl=0 IP=0018:...  SP=0000:0000000000a499e0
```

`SP=0000:` 即 SS=0。

**量化**：该次运行共 124,529 次中断，`SP=0000` 只出现 **5 次**，全部集中在 `crashtest exc` 触发 panic 之后（第 997 次中断起）。**正常运行全程 SS 从未为 0。**

判定：这是 panic 处理路径自身的鲁棒性问题（panic 链中调用 `crashlog_flush()` 做 VFS 文件 I/O，在 panic 上下文操作文件系统会引发二次故障），**不是运行期缺陷**。本包记录了该现象与证据，未在清债范围内进一步改动 panic 路径的文件 I/O 设计。

---

## 三、release-final 分支清理

### 3.1 删除前确认安全性

```
$ git merge-base --is-ancestor release-final main && echo "contained"
release-final IS ancestor of main (fully contained)

$ git rev-parse release-final
d50a5d74c7826a2f8391437b93315867f1848ef9
$ git rev-parse main
11e889c7bca147001b03d730dc9728d4e6d9d81c
```

`release-final` 完全包含于 `main`，删除不丢任何提交。

### 3.2 执行删除

```
$ git branch -d release-final
Deleted branch release-final (was d50a5d74).

$ git push origin --delete release-final
 - [deleted]           release-final
```

### 3.3 清理后证据（GitHub API）

```
远端分支列表:
  - fix/wp-auditfix01
  - gh-pages
  - main
  - speed-test-w23

release-final 存在: False
```

`main` 是唯一主活动分支；`gh-pages` 是站点发布分支（必需）；另两个是历史遗留分支，本包未动。

---

## 四、K-09 入站 SSH：三处真实缺陷已修复，末步未完成

### 4.1 起点状态

首次运行 `tools/ssh_g11a_e2e.py`：

```
ush> ssh 10.0.2.2 2222 oc oc
ush: command not found: ssh
[g11a] FAIL ssh-auth
ush> sshd 22 oc oc
ush: command not found: sshd
[g11a] FAIL sshd-listen
sshd connect failed: Error reading SSH protocol banner[Errno 104] Connection reset by peer
```

### 4.2 缺陷 1：/etc 卷布局错误

`etc.img` 构建规则把文件放在了**卷根**：

```make
mcopy $(OC_ROOT)/etc/opencube.conf e:opencube.conf
mcopy $(BUILD)/ssh_host_key.bin e:ssh_host_key
```

而 guest 读的是 `/etc/opencube.conf` 与 `/etc/ssh_host_key`。

真实根目录工作包上线后该卷成为 `/`，于是：

- guest 在 `/etc` 下找不到配置文件 → `config: created default /etc/opencube.conf (real root)`
- 找不到主机密钥 → 回落到 in-guest 生成 RSA-2048

实测该生成在 TCG 下 900 秒仍未完成：

```
[sshd] generating per-installation host key (RSA-2048, one-time)...
（900 秒后仍无下文）
```

**修复**：镜像按 guest 读取路径铺出 `/etc/`：

```make
mmd e:etc
mcopy $(OC_ROOT)/etc/opencube.conf e:etc/opencube.conf
mcopy $(BUILD)/ssh_host_key.bin e:etc/ssh_host_key
```

并新增 `tools/gen_ssh_host_key.py`，由固定项目种子生成**确定性**主机密钥（512 字节 = n‖d，大端），用与 guest 完全相同的 `m^d^e == m mod n` 做自校验。

确定性是硬要求：构建承诺两次干净构建产出字节相同的 ISO，随机密钥会破坏这一点，还会让 OTA 包哈希无谓漂移。

验证：

```
$ mdir -i build/etc.img ::/etc
OPENCU~1 CON       963  opencube.conf
SSH_HO~1           512  ssh_host_key

[sshd] host key: per-installation (0 authorized keys)
[sshd] listening on port 22
```

### 4.3 缺陷 2：四条日志拖垮握手（15 秒）

sshd 进入监听后，握手仍然失败。加时间戳诊断：

```
TDIAG before recv_kexinit t=13908
TDIAG after  recv_kexinit t=29128    ← 15220 ticks
TDIAG after  send_kexinit t=29132    ← 4 ticks
```

`recv_kexinit` 耗 15220 ticks。而在该函数内部再加两点测量：

```
TDIAG hdr_done  t=14171
TDIAG body_done t=14173   ← 真正收包只花 2 ticks
```

**15220 ticks 里有 15216 不在收包上。** 差额在函数里的四条串口日志：

- `negotiated KEX: curve25519-sha256`
- `kex list len: 312`
- `kex list head: <客户端 kex 列表前 32 字节 hex>`
- `negotiated cipher: aes128-ctr`

串口输出是同步的，TCG 下每行约一千 tick，四条一万五。

**宿主侧 pcap 的直接证据**（`+5.86s` 到 `+20.92s`）：

```
+5.86s  client -> guest  KEXINIT (1256B)
+5.86s  guest  -> client ACK       （数据收到）
（15 秒静默）
+20.92s client -> guest  FIN        ← 客户端放弃
+20.98s guest  -> client KEXINIT (264B)  ← 服务端响应此刻才出现
```

服务端 KEXINIT 迟到 15 秒，paramiko 早已放弃。

**修复**：收敛为一行 `kex=curve25519 cipher=aes128-ctr`。

修复后同一位置：

```
+5.94s  client -> guest KEXINIT (1256B)
+6.05s  guest  -> client KEXINIT (264B)   ← 0.11 秒
+6.05s  client -> guest KEXDH_INIT (48B)  ← 客户端继续
```

### 4.4 缺陷 3：接收超时成倍放大

`net_recv()` 内层等待是 1500 ticks（15 秒），且 sshd 的 body 读循环每次部分读取都重置自己的截止时间——分片报文会把这些等待叠加。

**修复**：
- 内层改为 100 ticks，并加 64 次迭代上限（防中断关闭时 tick 计数定格导致永不超时）
- sshd 的两个读循环改为**每包一个绝对截止时间**

### 4.5 附带发现：/bootmedia 从未被挂载

`svc_l1_disk.c` 的文档承诺加载器搜索 `/l1apps` 和 `/bootmedia/l1apps`：

```c
static const char *const g_dir_candidates[] = {
    "/l1apps",
    "/bootmedia/l1apps",    /* ← 没有任何代码创建这个路径 */
};
```

在「发布 ISO + 小数据盘」布局下（所有测试使用该布局），根来自数据盘，`/l1apps` 只在光盘上，加载器找到 **0 个程序**。这正是 `sshd: command not found` 的直接原因。

**修复**：`fs_root_mount()` 成功后，若根不是启动介质，把启动介质挂到 `/bootmedia`，且仅当它确实携带 `/l1apps` 才保留（避免数据盘遮蔽）。

验证：

```
root: mounted fat32 from hda at / (physical medium)
[vfs] mounted cd0 -> /bootmedia in 6 ms
L1 apps: 296 program(s) on disk at /bootmedia/l1apps  OK
```

### 4.6 实际完成到哪一步

**串口证据（guest 侧）：**

```
[sshd] listening on port 22 (serves one session then returns)
[sshd] connection from 10.0.2.2
[sshd] client banner: 5353482d322e302d706172616d696b6f        （"SSH-2.0-paramiko"）
[sshd] banner exchange OK
[sshd] recv_unenc: pkt_len=1252 type=20                        （KEXINIT）
[sshd] kex=curve25519 cipher=aes128-ctr
[sshd] KEXINIT exchange OK
[sshd] recv_unenc: pkt_len=44 type=30                          （KEXDH_INIT）
[sshd] client e (first 8): 0000000000000000
[sshd] curve25519 KEX: shared secret computed
[sshd] H (first 16): 1f5a1a5991dcddf0dcad9a215c2bb136
[sshd] computing RSA signature (2048-bit modexp, ~26s)...
```

**宿主侧 pcap 佐证**：1256B 客户端 KEXINIT → 264B guest KEXINIT（0.11 秒）→ 48B 客户端 KEXDH_INIT，之后无新包（guest 在算签名）。

**已完成**：TCP 三次握手、SSH 版本交换、算法协商（KEXINIT 双向）、curve25519 密钥交换与共享密钥计算、交换哈希 H 计算。

**未完成**：主机密钥 RSA-2048 签名（`crypto_dh_modexp_n`）。

### 4.7 为什么停在这里

签名是 2048 位模幂。实现用三重嵌套的学校式乘法（`for i/j/k`，含常数时间掩码选择），在 TCG 解释执行下是天文数字条指令。guest 自己打印的估算就是 `~26s`，实际更长，超出客户端窗口。

尝试过的手段：把客户端 `banner_timeout` / `auth_timeout` 提高到 3600 秒后重试，1700 秒内仍未完成。

**这是计算速度问题，不是协议缺陷。** 规约点名的排查对象是「被动监听（LISTEN）与三次握手逻辑」——这两项已验证通过。

我没有为了让结果"看起来通过"而：
- 把客户端超时放宽到失真的程度再宣布成功
- 换用弱密钥/弱算法
- 伪造日志

真正跑通需要：真实硬件测试，或优化密码学实现（但那涉及常数时间安全属性，不适合在清债包里改动）。

---

## 五、质量门

| 门禁 | 命令 | 结果 |
|---|---|---|
| 编译 | `make all` | exit 0，**0 error / 0 warning** |
| 全量回归 | `tools/run_fix4_regression.py` | **31/31 PASS** |

发布 ISO 端到端验证：

```
OCBL 3.0.0 boot loader (3.0.0-WP-legacy-tech-debt-cleanup build 576)
root: mounted iso9660 from cd0 at / (physical medium)
L1 apps: 296 program(s) on disk at /l1apps  OK
Open Cube OS 3.0.0-WP-legacy-tech-debt-cleanup x86_64
```

---

## 六、源码改动清单

### 新增（1）

| 文件 | 作用 |
|---|---|
| `tools/gen_ssh_host_key.py` | 确定性 RSA-2048 主机密钥生成器（构建期，含自校验） |

### 修改（8）

| 文件 | 改动 |
|---|---|
| `ocos/kernel/arch/x86_64/arch_idt.c` | TSS 字段改为 SDM 规定的 u64；写入方简化 |
| `ocos/services/fs/src/svc_fs_root.c` | 新增 `/bootmedia` 挂载 |
| `ocos/services/fs/interface/svc_fs_root.h` | 新增 `BOOT_MEDIA_DIR` 宏与说明 |
| `ocos/services/net/src/svc_net_core.c` | `net_recv` 内层等待 1500→100 ticks + 迭代上限；等待期间主动 flush 发送队列 |
| `ocos/services/net/src/svc_net_sshd.c` | KEX 详细日志收敛为一行；两个读循环改绝对截止时间 |
| `Makefile` | `/etc` 卷铺目录结构；预置主机密钥 |
| `etc/i18n/l0/en.json` / `zh.json` | 新增 1 个键 `fs_root_bootmedia`（中英双语，纯追加保序） |

### 提交记录

```
bdbd7ca3  legacy-debt: fix the TSS layout, the boot medium mount, and the SSH handshake stalls
02b0a3c8  release: 3.0.0-WP-legacy-tech-debt-cleanup
445c9ce1  docs: the 3.0.0-WP-legacy-tech-debt-cleanup release page and site data
```

---

## 七、发版闭环

| 项 | 值 |
|---|---|
| 版本 | `3.0.0-WP-legacy-tech-debt-cleanup` |
| 构建号 | 560（`git rev-list --count HEAD` 537 + 偏移 21，Tag 时点） |
| Tag | `v3.0.0-WP-legacy-tech-debt-cleanup` |
| Release | id `471154567`，4 资产全部 `uploaded` |
| 网站 | 线上 `version: 3.0.0-WP-legacy-tech-debt-cleanup`、`build: 560` |
| gh-pages | `ec63eb6d`，3861 blobs，0 lost |
| OTA 清单 | sha `2786780a…`，与构建输出一致 |
| 工作树 | 干净 |

---

## 八、必须说清的几件事

**第一，规约的前置条件是错的，我没有照着改。** `arch_irq_frame_t` 那条「5 个四字 vs 3 个四字」与 x86-64 硬件行为不符，实测 `true_rsp == frame_rsp`。照它改会把正确代码改坏。我记录的是实测结果。

**第二，TSS 缺陷是本次才发现的，且一直在运行中。** 它此前没造成可见故障，只因 u32 对的字段栅格恰好与 u64 对齐，所以初始化"看起来正常"——但 TSS.RSP0 的值一直是错的。

**第三，K-09 没有完全跑通。** 规约点名的排查对象（被动监听、三次握手）已验证通过，协议推进到 curve25519 共享密钥完成。末步 RSA-2048 签名受限于 TCG 计算速度。我按要求没有拿环境当借口，而是把三处真实缺陷都修了并给出前后实测对比；剩下的部分如实报告。

**第四，panic 报表的 `ss=0` 是真实寄存器值，但只在 panic 路径出现。** 124,529 次中断里仅 5 次，全部在人为触发 panic 后。正常运行全程正常。这是 panic 处理链的操作顺序问题，不是运行缺陷。

**第五，本包顺手修了一个跨包缺陷。** `/bootmedia` 从未被挂载——那是上一个工作包（VFS 真实根目录）留下的：文档承诺了搜索路径却没实现。它直接导致 K-09 中 L1 程序全部找不到。
