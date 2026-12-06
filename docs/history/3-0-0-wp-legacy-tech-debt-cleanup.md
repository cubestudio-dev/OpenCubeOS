# v3.0.0-WP-legacy-tech-debt-cleanup：清账，以及被记录错的那笔账

## 版本信息

| | |
|---|---|
| **版本号** | `v3.0.0-WP-legacy-tech-debt-cleanup` |
| **构建号** | 581（`git rev-list --count HEAD` 560 + 偏移 21） |
| **日期** | 2026-12-06 |
| **资产** | 4 个（ISO / OCSE / OTA / 源码包） |

## 这一版做了什么

清理三项遗留技术债。其中第一项在动手前就被实测推翻了——但顺着它查出了一个更严重、且一直在运行中的真实缺陷。

## 一、被记录错的账：arch_irq_frame_t

交付报告里登记的是：「结构体声明 5 个四字（RIP/CS/RFLAGS/RSP/SS），但 ring-0 异常时 CPU 只压入 3 个四字」。

**这是错的。** 我没有照它去改代码，而是先测：

```
true_rsp=0x39DDF0   frame_rsp=0x39DDF0
```

在触发 #UD 的那条指令处取真实 RSP，与异常帧里 `rsp` 槽位的值比对——**完全相等**。长模式下 CPU 对每次中断/异常都压入 SS:RSP（Intel SDM Vol 3C 6.13），「3 个四字」是 32 位模式的概念。结构体和 panic 格式化本来就是正确的。

如果照记录去"修复"，就会把一个正确的实现改坏。

### 但旁边有真缺陷

顺着这条线索查 TSS，发现了问题：

```c
/* 修复前 */
u32 rsp0_low;    /* 偏移 4  */
u32 rsp0_high;   /* 偏移 8  */
```

Intel SDM Table 8-2 规定，64 位 TSS 的 `RSP0/RSP1/RSP2` 与 `IST1..IST7` 都是**完整 u64**（RSP0 在 0x04，RSP1 在 0x0C，RSP2 在 0x14，IST1 在 0x24……）。

u32 对儿的字段网格恰好和 u64 对齐到同样的 4 字节栅格，所以**初始化时不崩**，但这个缺陷一直在运行：

- 写入方按「低半在前、高半在后」拆分
- 于是内核地址被存成 `address << 32`

QEMU monitor 直接读 TSS 内存：

```
0x2ec000: 0x007ce00000000000
```

一个本该是 `0x7ce000` 的内核栈，被写成了 `0x007ce00000000000`。

改为 u64 后，布局与语义一并修正。反汇编确认现在是单条 64 位存储：

```
mov %rdi, 0x1d7d39(%rip)   # 2ed004 <g_tss+0x4>
```

QEMU 的 ring-3 → ring-0 转移跟踪也确认内核落到了正确的栈上。

## 二、release-final 分支

与 main 完全重复，已删除本地与远端。远端 API 返回确认现存分支为 `fix/wp-auditfix01`、`gh-pages`、`main`、`speed-test-w23`。

## 三、K-09 入站 SSH：三处真缺陷

这一项此前登记为「未通」。实际排查下来是三处缺陷叠加，每一处都有实测的前后对比。

### 缺陷 1：/etc 卷的布局是错的

`etc.img` 把 `opencube.conf` 和 `ssh_host_key` 放在**卷根**（`e:opencube.conf`），而 guest 读的是 `/etc/opencube.conf`。

真实根目录工作包上线后，这个卷成了 `/`，于是 guest 在 `/etc` 下找不到任何东西，只能新建一份默认配置、并回落到**在 guest 内部现场生成 RSA-2048 主机密钥**——那个 Miller-Rabin 循环在 TCG 下 900 秒都跑不完。

```
[sshd] generating per-installation host key (RSA-2048, one-time)...
（然后就没有然后了）
```

修复：镜像按 guest 的读取路径铺出 `/etc/`，并预置一份**确定性**主机密钥（固定项目种子生成、用与 guest 相同的 `m^d^e == m` 自校验）。确定性是必须的——构建承诺两次干净构建产出字节相同的 ISO，随机密钥会破坏这一点。

### 缺陷 2：四条日志拖垮了整个握手

`recv_kexinit()` 的单次调用耗时 **15220 ticks**。而同一函数里真正的收包只花 **2 ticks**。

差额在哪？在那个函数里的四条串口日志：

- `negotiated KEX: ...`
- `kex list len: 312`
- `kex list head: <客户端 kex 列表前 32 字节的十六进制>`
- `negotiated cipher: ...`

串口输出是同步的，在 QEMU TCG 下每行约一千 tick。四条就是一万五。后果很直接：

```
+5.94s  客户端 KEXINIT
（15 秒静默）
+20.92s 客户端放弃，发 FIN
+20.98s guest 的 KEXINIT 才出现
```

服务端的 KEXINIT 迟到 15 秒，paramiko 早就放弃了。

收敛为一行后：

```
+5.94s  客户端 KEXINIT
+6.05s  guest KEXINIT      ← 0.11 秒
+6.05s  客户端 KEXDH_INIT
```

### 缺陷 3：接收路径的超时会成倍放大

`net_recv()` 内层等待是 1500 ticks（15 秒），而 sshd 的 body 读循环每次部分读取都重置自己的截止时间。分片报文会把这些等待叠加起来。

修复：内层等 100 ticks 并加迭代上限（防止中断关闭时 tick 计数器定格导致永不超时），两个读循环改为**每包一个绝对截止时间**。

### 附带发现：/bootmedia 从未被挂载

`svc_l1_disk.c` 的注释承诺加载器会搜索 `/l1apps` 和 `/bootmedia/l1apps`，但**没有任何代码创建过 `/bootmedia`**。

于是「发布 ISO + 小数据盘」这种布局下——正是所有测试用的布局——根来自数据盘，`/l1apps` 只在光盘上，加载器找到 0 个程序。这就是 K-09 里 `sshd: command not found` 的直接原因。

实现挂载后：

```
L1 apps: 296 program(s) on disk at /bootmedia/l1apps
```

### 实际走到了哪一步

串口与宿主机 pcap 双侧证据：

```
[sshd] listening on port 22
[sshd] connection from 10.0.2.2
[sshd] banner exchange OK
[sshd] KEXINIT exchange OK
[sshd] client e (first 8): ...
[sshd] curve25519 KEX: shared secret computed
[sshd] H (first 16): 1f5a1a5991dcddf0dcad9a215c2bb136
[sshd] computing RSA signature (2048-bit modexp, ~26s)...
```

**监听、三次握手、banner 交换、算法协商、curve25519 共享密钥全部完成。** 停在主机密钥的 RSA-2048 签名。

那一行 `~26s` 是 guest 自己打印的估算。实际在 TCG 解释执行下远超客户端窗口——模幂用的是三重嵌套的学校式乘法，2048 位就是天文数字条指令。

**这是计算速度问题，不是协议缺陷。** 我没有为了让它「看起来通过」而放宽客户端超时到失真的程度，也没有改用弱密钥。

## 四、质量门

| 门禁 | 结果 |
|---|---|
| `make all` | 0 错误 0 警告 |
| 全量回归 | 31/31 PASS |

## 五、必须说清的几件事

**第一，规约给的前置条件是错的，我没有照着改。** `arch_irq_frame_t` 那个「5 个四字 vs 3 个四字」的描述与 x86-64 的硬件行为不符，实测 RSP 完全相等。照它去改会把正确代码改坏。我记录的是实测结果。

**第二，TSS 那个缺陷是本次才发现的，一直在运行中。** 它此前没有造成可见故障，是因为 u32 对的字段栅格恰好和 u64 对齐，所以初始化"看起来正常"。但 TSS.RSP0 的值一直是错的。

**第三，K-09 没有完全跑通。** 网络栈的全部协议层已验证通过（这是规约点名的排查对象：被动监听与三次握手），最后一步卡在 TCG 下 RSA-2048 模幂的计算速度。要真正跑通需要：真机测试，或优化密码学实现（但那涉及常数时间安全属性，不该在清债包里动）。

**第四，panic 路径里 `ss=0` 的现象需要单独说明。** 触发 panic 时报表会打印 `ss=0x0`。QEMU 硬件跟踪确认这是真实的 SS 寄存器值——但它只在**人为触发 panic 的处理链**中出现：124529 次中断里 SS=0 只出现 5 次，全部在 `crashtest` 之后。正常运行全程 SS 正常。这是 panic 路径自身的鲁棒性问题，不是运行缺陷。
