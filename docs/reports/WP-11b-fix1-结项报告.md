<!-- SPDX-License-Identifier: Apache-2.0 -->
# WP-11b-fix1（3.0.0-WP-11b-realtek-wired-nic-fix1）结项报告

- **日期**：2026-12-24
- **工作包**：WP-11b-realtek-wired-nic 的补充整改包 WP-11b-realtek-wired-nic-fix1
- **依据**：补充规约《Open Cube OS 补充整改包 WP-11b-realtek-wired-nic-fix1》（文档版本 2026-12-24，仅本地保存，见 §十三）
- **原则**：真实第一，拒绝造假；没跑的写"我没跑"，不确定的写"我不确定"
- **本报告只写实际执行过的结果。** 所有数字都来自证据目录里的原始日志；凡是推断的地方都写明"推断"，没有跑过的地方写"我没跑"。

---

## 一、结论一览

| 项 | 规约要求 | 结果 | 证据 |
|---|---|---|---|
| KI-WP11B-11 fork 停机 | 定位根因并修复，60 次启动 0 停机 | 根因是引导栈在 AML 递归最深时只剩 80 字节，定时器中断的帧压进了页目录；已修复；两次 60 次启动共 120 次启动、7020 次 fork、0 停机（其中 3 次启动没有程序，没有任何 fork 发生）；第二次 60 次启动单独满足 60 × 60、0 停机 | §三 |
| KI-WP11B-12 超时单位 | 统一单位，修复前后对比，协议联测 | 已修复；1023.96 → 100.01 tick/秒；ARP/ICMP/TCP 等待从 1/10 变为与注释一致 | §四 |
| KI-WP11B-15 包计数为 0 | ifconfig/netstat 与驱动计数一致 | 已修复，实测一致 | §五 |
| KI-WP11B-13（VLAN/校验和/TSO-LRO） | 补栈接口与驱动；可模拟的动态验证，其余环境限制 | 栈接口已补；RTL8139 C+ 在 QEMU 上动态验证通过；RTL8169 家族按手册实现，真机待验 | §六 |
| KI-WP11B-17（回归门禁抓出，本包新增） | 全量回归必须真实通过 | 根因定位并修复；4×16 MiB 门禁稳定通过 | §七 |
| KI-WP11B-14 SSH 全新卷 | 通过，或放宽预算并记录实际耗时 | WP-11b 的"预算问题"判断错误：客户机密钥生成有三处缺陷，一处就足以永不结束；全部修复，实测通过 | §八 |
| 环境限制正式记录 | 3 次尝试 + 源码合规 + 真机待验 + 写入 KNOWN_ISSUES | 三项齐全，全部仍是"真机待验"，无一写成"已通过" | §九 |
| CI 缺口 5d4d67893 | 查明并记录 | 已查明：与后续提交同一次推送，Actions 只为推送的队头提交建 run | §十 |
| 四组件编译 | 0 error 0 warning | `make all` 与三次强制重链接全部 0/0（构建 642） | §十一 |
| 回归 | 33/33 + 严格矩阵双绿 + dhtest | 四组件 0 error 0 warning；L1 33/33（默认网卡与 rtl8139 各一次）；BIOS+UEFI 双绿；`dhtest` 5/5；发版构建 `ALL GATES PASSED`。读深度回归的原始日志时发现 `g6_test` 的 T5 自 build 605 起一直失败，两道门禁的判定都不反映它（KI-WP11B-21，早于本包，没有修） | §十一 |
| 上层协议联测、吞吐 | 真实通过 | 64 MiB 与 4×16 MiB 逐字节 100%；DHCP / ARP / DNS / ICMP 通过；HTTP 3 次运行里 2 次打印了正文，1 次只收到首部（KI-WP11B-20，存量行为）；HTTPS 8/8；SSH 5/5 | §十一 |
| 发版闭环 | 版本、构建号、Tag、Release、官网、历史页、Docs、私密镜像 | 已完成：Tag 指向 `fffb87b1a`，Release `496320128` 四个资产的服务器摘要与本地一致，官网 / 历史页 / Docs / wiki 已发布，线上核对 `ALL MATCH`，CI 在 Tag 指向的提交上 `success`，私密镜像已同步。如实记录：本报告的草稿页在第一次站点发布时上线过；Tag 在 Release 创建之前移动过两次；第一次推送的七个提交只有队头有 CI run | §十二 |
| 手册 / Token / 规约本地化 | 不进任何仓库 | 规约、手册、Token 都只在本地；对象库扫描三个 Token 0 次命中；公开仓、已发布站点、Release 里没有手册文件名，没有规约正文 | §十三 |

## 二、源码改动清单与提交

| 提交 | 构建号 | 内容 |
|---|---|---|
| `8566bd65d` | 638 | 五项修复一次提交：KI-WP11B-11（引导栈接管）、KI-WP11B-12（tick 单位）、KI-WP11B-15（驱动包计数）、KI-WP11B-13（`svc_net_offload` 栈接口 + RTL8139 C+ + RTL8169 家族卸载 + `nic_offload` / `nic_vlan` 命令）、KI-WP11B-14 的第一轮处理（主机密钥路径、筛法素数搜索、门禁预算 3600 s、不再随卷附带固定密钥）；版本号改为 `3.0.0-WP-11b-realtek-wired-nic-fix1` |
| `7d6cc6f9a` | 639 | 源码合规检查发现并修正：RTL8168CP 两条 XID 表行与主线表互换（见 §九） |
| `04d1a2453` | 640 | 回归门禁抓出并修正：`net_tcp_frame_owned()` 端口写反（KI-WP11B-17，§七） |
| `e77d39fb1` | 641 | 客户机主机密钥生成永不结束：三处缺陷（KI-WP11B-14，§八） |
| `26764375b` | 642 | 仅注释：按实测改写密钥生成的开销说明。**§十一全部回归所用的构建** |
| `bf562a63c` | 643 | 文档与证据：KNOWN_ISSUES（KI-WP11B-18…21）、README 发布段落、`docs/data`、命令页与 `docs/root` 镜像、全量回归与发版构建的证据 |
| `bfeb8552b` | 644 | 官网数据与历史条目 |
| `dd7b99e82` | 645 | README 发布段落更正：谁发现了什么 |
| `c9de397c2` | 646 | 官网数据（源码包摘要） |
| `f1efa5802` | 647 | KNOWN_ISSUES 的 KI-12 表格改为引用证据树里那次运行 |
| `fffb87b1a` | 648 | 官网数据（源码包摘要）。**Tag 指向这里** |
| `fcd092bbb` | 649 | 历史深页、索引 `All 122 versions`、侧边栏 CURRENT |
| 本报告所在的提交 | 650 | 结项报告定稿与发版证据（Tag 之后；不改源码） |

构建号推导：`git rev-list --count HEAD + 21`（`Makefile`）。以上每一行的"构建号"都是该提交的 `rev-list --count` 加 21。

`26764375b` 只改了一条注释，不改任何指令；它与 `e77d39fb1` 的内核二进制除构建号横幅外相同，但回归仍然全部在 `26764375b` 的构建上重跑了一遍，不复用前一个构建的任何结果。

**规约的编号说明**：补充规约第三、4.4 节所称的"KI-WP11B-13（VLAN/校验和/TSO-LRO）"在 KNOWN_ISSUES.md 里一直是 **KI-WP11B-07**；KNOWN_ISSUES.md 自己的 KI-WP11B-13 是另一条（冷 ARP、丢包恢复、无程序的启动、被拒绝的连接）。本报告两处都按 KNOWN_ISSUES.md 的编号写，并在 KNOWN_ISSUES.md 的 KI-WP11B-07 开头注明了这一映射。

---

## 三、KI-WP11B-11：约 1/60 次启动在 fork 时停机

### 3.1 根因（水位、帧长、损坏现场都是实测的；两处推断单独标出）

**布局**（`ocos/kernel/core_boot_entry.S`）：`__boot_pd` 是 4 张 4 KiB 的页目录表（16 KiB，恒等映射 4 GiB），紧跟在它们上面的就是 32 KiB 的静态引导栈。第三张表（3–4 GiB 窗口，LAPIC 的映射在其中）的上沿正好是 `__boot_stack_bottom`，所以栈一越过底，写坏的就是这张表的尾部。

同一个位置早就出过同样的事：`core_boot_entry.S` 里 K-11 的注释记着 16 KiB 引导栈曾以 528 字节的余量冲进"PD 表 #3 的尾部"，当时的修法是把栈加倍到 32 KiB。这次是同一个机制在更深的调用深度下重现。

**水位**——修复前两次带探针的启动，数值相同（`evidence/wp-11b-fix1/ki11/stack-watermark/boot8.log.txt`、`boot9.log.txt`；下面是 boot9 的原样输出）：

```
[BOOTSTK] pre-pmm lowest=0x00000000003f29e0 used_of_stack=1568 headroom=31200
[PMMDBG] first alloc: frame=0x0000000000600000 rsp=0x00000000003f2d40 ra=0x000000000010cd31 __boot_stack_top=0x00000000003f3000 __end_of_kernel=0x00000000003f5000
[BOOTSTK] first-fork lowest=0x00000000003eb050 used_of_stack=32688 headroom=80 tick_min=0x00000000003eb940 tick_headroom=2368
```

PMM 初始化之前只用了 1568 字节；到第一次 fork，32 KiB 的栈用到了第 32688 字节，只剩 80 字节。同一次启动里定时器中断自己用到的最深位置是 0x3eb940，离栈底 2368 字节——定时器中断确实会在这片深水区里落地。

**谁用的栈**：`kmain` 在 PMM 和堆初始化之后调用 `aml_load_table_phys(acpi_dsdt_phys())`（`core_boot_main.c`），ACPI AML 解释器逐层嵌套执行方法。在构建 642 的内核 ELF 上量（`evidence/wp-11b-fix1/ki11/aml-frame-sizes-build642.txt`）：每嵌套一层方法 = `exec_one_term` 帧 1040 字节（6 个寄存器 + `sub $0x3d8`）+ `call_method` 帧 752 字节（6 个寄存器 + `sub $0x2b8`）+ `exec_range` 帧 32 字节 = **1824 字节**；`AML_MAX_CALL_DEPTH` 是 16，光嵌套最多就要 29184 字节，而栈一共 32768 字节。boot9 在第一次 fork 时对栈做了回溯：从探测窗口的深处起，连续 11 组地址、每组相隔恰好 1824 字节。

**命中时写坏了什么**——两次带 PMM 影子记账的仪表化启动各命中 1 次。符号是用产生该次命中的那张调试 ISO 里内核 ELF 自己的符号表查的（`evidence/wp-11b-fix1/ki11/hit-debug5-boot12-symbol-check.txt`、`hit-debug6-boot8-symbol-check.txt`，脚本 `fix1_ki11_symbol_check.py`）：

| 表项 | 在栈底之下 | 第 12 次启动（debug5） | 第 8 次启动（debug6） |
|---|---|---|---|
| `pd[493]` | 152 字节 | `core_sched_tick+0x2b` | `core_sched_tick+0x1eb` |
| `pd[499]` | 104 字节 | `arch_isr_common+0x27` | 没有报出 |
| `pd[504]` | 64 字节 | 引导栈里的地址（栈底 + 0x30f） | 引导栈里的地址（栈底 + 0x30f） |
| `pd[505]` | 56 字节 | 引导栈里的地址（栈底 + 0x317） | 引导栈里的地址（栈底 + 0x317） |

`core_sched_tick` 和 `arch_isr_common` 里的返回地址只可能来自定时器中断自己的调用帧。它们出现在栈底之下 104–152 字节处，也就是定时器中断路径的帧越过了栈底，压进了第三张页目录表的尾部。两次命中里都是 60 个 fork 每一个报出同样的表项（`pmm-shadow-debug5/forkloop-012.log.txt`、`pmm-shadow-debug6/forkloop-008.log.txt`）。

**推断（没有直接量到）**：

- 中断恰好落在最深点的那一瞬间。依据是两件实测的事叠在一起：最深点只剩 80 字节，而中断帧伸得到栈底之下 152 字节。
- LAPIC 自己的表项（第 503 项，栈底之下 72 字节）处在被写坏的区间里，却没有被报出来，应是内核之后重建了 LAPIC 映射（`arch_lapic.c`）。被报出来的那几项没有人重建，于是之后每一个用户地址空间复制到的都是这份目录；fork 的页表遍历把代码地址当成页表走，在 `copy_user_address_space()` 里取 #GP/#PF——正是 KI-WP11B-11 表格里的那几种形态（非规范地址 → #GP，规范但未映射 → #PF）。

**不是分配器的错**：两次带 PMM 影子记账的启动里（各 60 次启动，各命中 1 次：第 12 次与第 8 次启动），影子记账没有记到任何重复分配或不属于自己的释放。表里"主机上什么都没跑"的第 36 次启动不需要任何主机负载：在只剩 80 字节的情况下，一次中断落在最深点就足够。

**量过的范围**：以上水位是 QEMU 这一个机型上的。带水位探针的启动一共 3 次（修复前 2 次，数值相同；修复后 1 次），另有 2 次命中里的写坏位置相同。别的机型、别的固件（不同的 DSDT，嵌套深度可能不同）**我没有量过**。

### 3.2 修复

`mem_vmm_init()` 之后 `kmain` 立刻离开静态栈：向 PMM 要 128 KiB 作为新的内核栈，栈下方解除映射一页作为守护页，然后在新栈上进入 `kmain_late()` 继续（`arch_boot_run_on_stack`，新增 `ocos/kernel/arch/x86_64/arch_boot_stack.S`）。原来 `kmain` 的后半段原样成为 `kmain_late()`。

修复后同一次启动里的实测：静态栈最深用到 1344 字节；新栈上同一段 ACPI 递归用到 32576 字节，**还剩 94400 字节**。离溢出的距离从 80 字节变成 94 KiB。

### 3.3 验收：60 次启动 × 60 次 fork（构建 642）

两次循环，都在发布构建 642 上。每次启动发 60 条 `stats`——每一条启动一个 Ring-3 程序，也就是 shell 进程的一次 fork。每次启动的完整串口日志都保留，并且**逐条审计**（脚本 `fix1_fork_audit.py`，输出在各目录的 `audit.txt`）：

| 循环 | 启动 | 没有程序的启动 | 真正发生的 fork | 内核停机 | 丢失提示符 |
|---|---|---|---|---|---|
| 全量回归链里的那一次（`ki11/final-60boots/`） | 60 | 3（第 4、11 次 `L1 apps: 0 program(s)`；第 32 次 `NO MEDIUM`） | 3420 | 0 | 0 |
| 之后单独重跑的一次（`ki11/final-60boots-rerun/`） | 60 | 0 | 3600 | 0 | 0 |
| 合计 | 120 | 3 | 7020 | **0** | **0** |

规约要求的"60 次启动 × 60 次 fork、0 停机"**由第二次循环单独满足**：60 次启动、每次 60 次 fork、0 停机。第一次循环如实列出：3 次启动没有程序（KI-WP11B-13 第 3 条的已知启动异常，见 §十一.3），那 3 次里没有任何 fork 发生；其余 57 次每次 60 次。

`fix1_fork_loop.sh` 自己的汇总行对每次启动都写 `forks=60`——那个数是它的参数，不是数出来的。所以本报告的 fork 数是从串口日志里数出来的 `stats` 实际运行次数。

修复之前，同一套循环在不带修复的仪表化构建上是：debug5 56 次有程序的启动里 1 次命中（第 12 次启动，每个 fork 报出损坏的页目录表项），debug6 55 次里 1 次（第 8 次）；`KERNEL PANIC` 0 次——那两次调试构建在命中时打印诊断而不是停机。WP-11b 在它的构建上是 60 次里 1 次停机（第 36 次启动）。
### 3.4 没有声称的事

AML 解释器的递归深度没有改（仍是 16 层）。它在新栈上离任何界限都很远，但解释器没有被改成迭代实现。

---

## 四、KI-WP11B-12：网络超时计数单位

### 4.1 根因与修复

`core_timer_ticks()` 原来每来一次 RTC 周期中断（1024 Hz）加 1，而全树 182 处读它的代码都按 `OC_TIMER_HZ = 100` 换算。修复：tick 计数改为由毫秒计数推导（`g_tick_count = g_boot_ms / OC_TIMER_MS_PER_TICK`，PIT 路径与 RTC 路径同式），10 ms 一个 tick。RTC 的中断频率从此只是 `core_timer.c` 的内部细节。**没有任何预算常量被改动。**

### 4.2 修复前后对比（同一脚本、同一主机）

脚本 `evidence/wp-11b-fix1/scripts/fix1_tick_timing.py`：两台客户机经 socket netdev 相连；被测的是 A，B 用 QEMU monitor 的 `stop` 冻结，于是 A 的帧**没有任何应答**——这是真实的黑洞，不是模拟器捷径。耗时是命令发出到提示符返回的主机墙钟时间。

| 等的是什么 | 代码注释 | 修复前（`6d1ffd635`，build 637） | 修复后（构建 642） |
|---|---|---|---|
| 内核自己的计数器（`stats`） | 1 tick = 10 ms | 1023.96 tick/秒（0.98 ms/tick） | 100.01 tick/秒（10.00 ms/tick） |
| ICMP 回显等待，4 × 3000 ms | 每次 3 秒 | 1.26 秒 | 12.11 秒 |
| ARP 解析等待，4 × 300 tick | "3 seconds at 100Hz = 300 ticks" | 1.26 秒 | 13.03 秒 |
| TCP 连接等待，300 tick | "3 second timeout" | 0.33 秒 | 3.11 秒 |
| DHCP，3 × 800 ms | 墙钟毫秒 | 2.51 秒 | 2.69 秒 |

原样输出（修复后，构建 642；`evidence/wp-11b-fix1/ki12/tick-after.log.txt` 与同一目录的 `.out`）：

```
[B] starting
[B] boot complete
[B] $ ip 192.168.78.2 255.255.255.0 192.168.78.1   (wall 0.04 s)
IP set.
[A] starting
[A] boot complete
[A] $ ip 192.168.78.1 255.255.255.0 192.168.78.2   (wall 0.04 s)
IP set.
[A] $ ping 192.168.78.2   (wall 0.12 s)
PING 192.168.78.2 ...

  reply received

  reply received

  reply received

  reply received
check: warm ping answered 4x => yes
[A] $ stats   (wall 0.03 s)
ticks=135  ms=1356  IRQ0=0  IRQ1=0  soft=0  one=0
[B] frozen (monitor 'stop'): every frame from A now goes unanswered
[A] $ ping 192.168.78.2   (wall 12.11 s)
PING 192.168.78.2 ...

  timeout

  timeout

  timeout

  timeout
[A] $ ping 192.168.78.3   (wall 13.03 s)
PING 192.168.78.3 ...

  timeout

  timeout

  timeout

  timeout
[A] $ wget http://192.168.78.2/   (wall 3.11 s)
Connecting to 192.168.78.2:80/

connect failed
[A] $ dhcp   (wall 2.69 s)
Sending DHCP discover...

DHCP DISCOVER hex:

  00: 01 01 06 00 12 34 56 78 00 00 80 00 00 00 00 00 

  10: 00 00 00 00 00 00 00 00 00 00 00 00 52 54 00 0a 

  20: 0c 01 00 00 00 00 00 00 00 00 00 00 00 00 00 00 

  30: 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 

[dhcp] retransmitting DISCOVER...

[dhcp] retransmitting DISCOVER...

DHCP failed (timeout)
[A] $ stats   (wall 0.03 s)
ticks=3169  ms=31694  IRQ0=0  IRQ1=0  soft=0  one=0

== timer counters of the kernel itself
stats before: ticks=135 ms=1356 | after: ticks=3169 ms=31694
during the waits (ms): 30338 | ticks: 3034 | ms per tick: 10.00 | ticks per second: 100.01

== wall-clock durations on guest A (expected = the comment at 100 Hz)
ICMP echo wait, 4 x 3000 ms (frozen peer)                  wall= 12.11 s expected= 12.0 s ratio=1.01 [4]
ARP resolve wait, 4 x 300 ticks (no such host)             wall= 13.03 s expected= 12.0 s ratio=1.09 [4]
TCP connect wait, 300 ticks (frozen peer, ARP cached)      wall=  3.11 s expected=  3.0 s ratio=1.04 [connect failed]
DHCP, 3 x 800 ms wall-clock ms (no server)                 wall=  2.69 s expected=  2.4 s ratio=1.12 [True]

== SYN retransmissions of the connect (A's capture): 1 SYN frames
   SYN times since the first one: 0.000
```

原样输出（修复前）：

```
stats before: ticks=1376 ms=1343 | after= ticks=7529 ms=7352
during the waits (ms): 6009 | ticks: 6153 | ms per tick: 0.98 | ticks per second: 1023.96
ICMP echo wait, 4 x 3000 ms (frozen peer)                  wall=  1.26 s expected= 12.0 s ratio=0.11 [4]
ARP resolve wait, 4 x 300 ticks (no such host)             wall=  1.26 s expected= 12.0 s ratio=0.11 [4]
TCP connect wait, 300 ticks (frozen peer, ARP cached)      wall=  0.33 s expected=  3.0 s ratio=0.11 [connect failed]
DHCP, 3 x 800 ms wall-clock ms (no server)                 wall=  2.51 s expected=  2.4 s ratio=1.05 [True]
```

四行等待都与各自的注释一致（多出的 1%–9% 没有单独归因；ARP 那一行每次尝试多出约 0.25 秒）。DHCP 修复前后都对：它本来就用 `core_timer_now_ms()` 墙钟毫秒，这里作为对照。`[4]`、`[4]`、`[connect failed]`、`[True]` 是脚本对每项等待的判定。

### 4.3 冷 ARP 随之消失

KI-WP11B-13 第 1 条（"ARP 表里还没有对方时 `net_connect` 在预算内失败，要先 `ping` 一次"）的成因就是预算短了 10 倍。构建 642 上，先让 ARP 表项过期（`fix1_connect_stress.sh … cp`：模式切换会复位芯片并清空缓存）之后的连续连接：

模式 cp：先 `nic_offload on all` 切进 C+ 模式（复位芯片、清空 ARP 缓存），再连续两次连接，每次 1 MiB 逐字节校验；np 是非 Plus 模式下的对照组。构建 642，`evidence/wp-11b-fix1/ki12/`：

```
mode=cp boots=20 first-connect pass=19 fail=1 both-connects-clean pass=19 fail=1
mode=np boots=12 first-connect pass=11 fail=1 both-connects-clean pass=11 fail=1
mode=cp boots=20 first-connect pass=20 fail=0 both-connects-clean pass=20 fail=0
mode=np boots=12 first-connect pass=12 fail=0 both-connects-clean pass=12 fail=0
```

前两行是全量回归链里的结果，后两行是之后单独重跑的结果。两个 `fail` 都不是连接失败：cp 的第 13 次启动没有程序（`L1 apps: 0 program(s)`）、np 的第 7 次启动没有介质（`NO MEDIUM`），那两次什么连接都没有发起。真正发起过连接的启动：cp 39 次、np 23 次，**切换模式之后的第一次连接 62 次全部成功**，不需要先 `ping`。

单独重跑的原因要说明：链里的 np 循环跑到一半时，我自己为排查 q35 启动了两台诊断客户机，与它同时运行。那次循环的读数如实保留在上表，重跑的结果是干净的。

---

### 4.4 协议联测（修复后）

见 §十一.4。

---

## 五、KI-WP11B-15：ifconfig / netstat 包计数恒为 0

根因：`g_stats.rx_packets` / `tx_packets` 只在遗留的 virtio / e1000 路径里累加；注册驱动经 `driver_nic_send()` / `driver_nic_recv()` 收发，不经过那两处。

修复：在注册驱动的唯一出入口计数——`driver_nic_send()` 与 `driver_nic_send_offload()` 里 `net_stats_count_tx()`，`driver_nic_recv()` 与 `driver_nic_recv_offload()` 里 `net_stats_count_rx()`，驱动报错计入 TX errors。遗留路径保留自己的计数，没有重复计数。

实测（构建 642，rtl8139 模型；DHCP、DNS、1 次 ping、1 MiB TCP 传输之后。`evidence/wp-11b-fix1/ki15/`，原样输出）——先是驱动自己的状态行，再是两条命令：

```
rtl8139: pci=00:03.0 io=0xc000 link=up tx=1000 rx=742
rtl8139: rx_missed=0
offload: mode=non-plus (C+ off) caps=0x007f enabled=0x0000 tx(csum/tso/vlan)=0/0/0 rx(csum checked-bad/vlan)=0-0/0 rx-error-status=0
rtl8139:
  HWaddr 52:54:00:12:34:56
  inet 10.0.2.15
  mask 255.255.255.0
  gateway 10.0.2.2
  DNS 10.0.2.3
  link: UP
  RX packets: 742  TX packets: 1000
Network statistics:
  TX: 1000 packets, 60618 bytes
  RX: 742 packets, 1089932 bytes
  ARP requests: 0  replies: 2
  ICMP echo sent: 4  recv: 4
  TCP connections: 1
  TX errors (driver): 0
  UDP rx dropped (buffer full): 0
  IP frag reassembled: 0
  IP frag dropped: 0  evicted: 0
```

`tx=1000 rx=742` 与 `TX packets: 1000`、`RX packets: 742` 相等；接收字节数 1089932 = 1 MiB 数据 + 各帧首部。对端记录 `sent=1048576 complete`。`ARP requests: 0` 与实际（抓包里有 ARP 请求帧）不符——那是第三个更早的计数点，不在本包范围，没有动。

**同一份抓包上的一个非零退出码，如实记录**：`pcap_verify.py` 对这次抓包退出码为 1，`bad_l4=2`。被标出的两帧是客户机发出的 DNS 查询，UDP 校验和字段为 0——本树的 UDP 发送路径在没有开启校验和卸载时不带校验和（`svc_net_core.c` 里 `net_udp_send` 的注释写明了这一点；IPv4 的 UDP 允许这样，RFC 768）。这是 WP-11b 以来一直如此的行为，不是本包引入的，也不影响 KI-15 的读数；校验脚本没有把"0 = 无校验和"当作合法值。已记为 KI-WP11B-18，未修。

---

## 六、KI-WP11B-13（即 KNOWN_ISSUES 的 KI-WP11B-07）：VLAN、发送校验和卸载、TSO/LRO

### 6.1 网络栈接口（规约 七）

`ocos/services/net/interface/svc_net_offload.h`——只有声明，实现在 `ocos/services/net/src/svc_net_offload.c`。NAK 命名 `svc_<net>_<offload>`（大类_作用）。

- 能力位：TX VLAN tag、RX VLAN strip、TX 校验和 IP/TCP/UDP、RX 校验和判定、TSO、LRO。
- 每帧发送请求 `svc_net_offload_tx_t`：`vlan_tag`/`vlan_tci`、`csum_ip`/`csum_l4`（校验和字段里放伪首部和）、`tso`/`mss`。
- 每帧接收报告 `svc_net_offload_rx_t`：是否带标签及 TCI、校验和判定。
- VID 过滤表与统计计数。
- 驱动通过 `driver_nic_ops_ext_t` 的五个可选钩子参与；**设备不接手的部分一律由栈用软件补全**，所以无论哪条路径，上线帧都是完整、正确的。
- 受影响路径：ARP、DHCP、TCP、UDP、DNS 的发送都经 `eth_send_req()` / `net_ip_send_req()`；接收统一经 `net_poll()` → `svc_net_offload_recv()`。

新命令（L1 程序，各带 en/zh 文案）：`nic_offload`（status / on / off / tso-test / selftest）、`nic_vlan`（tag / filter）。

### 6.2 RTL8139：C+ 模式（QEMU 上动态验证）

QEMU 的 rtl8139 模型报告修订号 0x20，并且模拟 C+ 描述符模式——WP-11b 的 KI-WP11B-07 里"QEMU 不模拟 C+ 模式"这句话是错的，已更正。

寄存器与描述符（RTL8139C(L)+ 数据手册 Rev.1.6，A 级）：C+CR 的 RxVLAN / RxChkSum；Tx 描述符的 TAGC + VLAN_TAG、IPCS / TCPCS / UDPCS、LGSEN + MSS；Rx 状态描述符的 TAVA、PID、IPF/TCPF。只有显式 `nic_offload on ...` 才进入 C+ 模式，默认仍是非 Plus。

实测（构建 642，RTL8139 模型；`evidence/wp-11b-fix1/ki13/offload-cplus/`，串口日志原样节选）：

```
[offload] 802.1Q tag insert/extract => PASS
[offload] software completion of an offloaded TCP checksum => PASS
[offload] software completion of an offloaded UDP checksum => PASS
offload: set 0x0000001c -> enabled=0x0000001c (rtl8139)
offload: set 0xffffffff -> enabled=0x0000007f (rtl8139)
offload: tso-test mss=1460 bytes=8192 -> handed to the device as one large-send descriptor
offload: tso-test mss=512 bytes=4096 -> handed to the device as one large-send descriptor
offload: vlan tx tci=0x00000064 filter=off
rtl8139: pci=00:03.0 io=0xc000 link=up tx=1002 rx=752
offload: mode=c+ (descriptor rings) caps=0x007f enabled=0x007f tx(csum/tso/vlan)=992/2/4 rx(csum checked-bad/vlan)=0-0/0 rx-error-status=0
offload: tx hw vlan=4 csum=992 tso=2; sw vlan=0 csum-completed=0
```

线上帧（QEMU 在网卡上录下的抓包，`pcap_verify.py`）：

```
tso burst 1: segments=6 max_payload=1460
tso burst 2: segments=8 max_payload=512
kinds: arp=2 ip/tcp=1995 ip/udp=2 vlan0064-ip/icmp=4
frames=2003 bad_ip=0 bad_l4=0 vlan=4 tso_bursts=2 tso_segments=14 tso_seq_continuous=yes tso_max_payload=1460 vlan_tci=0064
```

读法：

- **TSO**：8192 字节交给设备的是一个 MSS 1460 的大包描述符，线上是 6 段、序列号连续；MSS 512 的那一个是 8 段。
- **发送校验和**：`tx(csum/tso/vlan)=992/2/4`——992 帧的校验和由设备算（包括那次 1 MiB 传输），抓包里 2003 帧没有一个坏校验和（`bad_ip=0 bad_l4=0`）。`on csum` 之后的那次 `dns` 的 UDP 校验和是有效的（KI-WP11B-18 说的"不带校验和"只发生在没有开启卸载的时候）。
- **VLAN 发送**：`nic_vlan tag 100` 之后的 4 个 ping 带标签上了线（`vlan=4`、`vlan_tci=0064`），应答超时是 QEMU 用户态网络丢弃带标签的帧（§6.6），不是驱动的问题。
- **接收判定**：`rx(csum checked-bad/vlan)=0-0/0`。QEMU 的 rtl8139 模型不写 PID / IPF / TCPF 这些状态位，驱动如实上报"没有判定"；接收侧的判定**没有在模拟器上得到验证**。
- `1 MiB` 传输在 `on csum` 之后与 `nic_offload off` 之后各通过一次（`byte verification 100% PASS`）。

`rtl8139` 的状态行在 C+ 模式下还会打印最近 8 次接收轮询的记录（描述符下标、动作、字节数、读到的状态字，`rx poll trace (oldest first)`）——排查真机用的，这次运行里 8 条都是"没有帧"（`act=0 len=0`）。

### 6.3 802.1Q 端到端：两台客户机

`evidence/wp-11b-fix1/scripts/fix1_vlan_two_vm.py`：两台客户机各带一块 rtl8139，经 socket netdev 直连（中间没有 slirp，一台网卡发出的就是另一台收到的），静态地址，两个不同的 MAC。构建 642 上跑三次（`evidence/wp-11b-fix1/ki13/vlan-two-guests/`），每次 13 步，三次的步骤行逐字相同：

```
E2E step: S0 baseline untagged ping A -> B                               => PASS
E2E step: S1 hardware tag VID 100 (A) + hardware strip (B)               => PASS
E2E step: S1 B counted the de-tagged frames (rx vlan hw >= 4)            => PASS
E2E step: S1 A counted hardware-tagged frames (tx hw vlan >= 4)          => PASS
E2E step: S2 B's VID filter (200 only) drops VID 100                     => PASS
E2E step: S2 B counted the filtered frames (filtered >= 4)               => PASS
E2E step: S3 B admits VID 100                                            => PASS
E2E step: S4 A's filter (100 only) drops B's VID 200 replies             => PASS
E2E step: S4 A counted the filtered frames (filtered >= 4)               => PASS
E2E step: S4 A admits VID 200                                            => PASS
E2E step: S5 software tag (A) + software strip (B), non-Plus             => PASS
E2E step: S5 A counted software-tagged frames (sw vlan >= 4)             => PASS
E2E step: S6 tags off, untagged ping again                                => PASS
E2E result: failed steps = 0
```

线上帧（两台各自的抓包）：`A arp untagged=1 A ip untagged=8 A ip vlan0064=24 B arp untagged=1 B ip untagged=16 B ip vlan00c8=12`——A 发出的带 VID 100（0x64）的帧、B 发出的带 VID 200（0xc8）的帧都在对方那侧的线上。

### 6.4 RTL8169/8168/8111/8125/8126：按手册实现，真机待验

两种描述符布局都实现了：RTL8169 数据手册（A 级）的 IPCS/UDPCS/TCPCS 与 LGSEN+MSS；8102E、8168C 及以后按主线驱动（B 级）的 IPv4/TCP/UDP 校验和位与"giant send IPv4"。每描述符一帧，所以大包分段受 MaxTxPacketSize 限制（8064 字节，8111E-VL 起 4992 字节）。接收侧去标签与校验和判定按 C+CR 回读如实上报。VID 过滤：两族手册里都没有这种寄存器，由栈完成。LRO：两族芯片都没有，能力位不声明。

QEMU 没有这些芯片的模型，环境限制记录见 §九，合规检查逐条见 `evidence/wp-11b-fix1/env-limit/source-compliance-check.txt`（这个家族是 K01–K22；文件里共 48 条，在最终树 `26764375b` 上重跑，`MISSING anchors: 0`）。**不是"已通过"**。

### 6.5 验证过程中发现并修掉的问题

1. `nic_vlan filter add <vid>` 从参数的错误位置取 VID，总是打印用法。
2. C+ 接收描述符的标签字在状态字之前读取。QEMU 的模型先写状态字、紧接着写标签字，于是有一帧已去标签的帧被报告成"无标签"，通过了 VID 过滤（两客户机测试 S4："四个回复里有一个通过"）。现在只在看到 OWN 位清零之后才读标签字。
3. 软件插入 VLAN 标签时覆盖了 EtherType 而没有把它后移。
4. 软件补全在错误的偏移上找 EtherType。
5. RTL8139 驱动把 PID=(0,0)（非 IP 帧）也算作"校验和有效"；现在只有 TCP/IP 与 UDP/IP 才带判定。

### 6.6 依赖的模拟器事实（不是缺陷）

QEMU 用户态网络会丢弃带 802.1Q 标签的帧，所以打了标签的客户机得不到主机的应答；两客户机测试因此改用 socket netdev。

---

## 七、KI-WP11B-17：全量回归抓出的缺陷——连接查找把端口写反了

WP-11b 的"五个已知问题"里没有这一条。它是本包的全量回归（§十一）在发布候选上**真实跑出来**的，所以单列一节。

### 7.1 现象

构建 639 上，4 流 × 16 MiB 门禁 `nic_thru 10.0.2.2 <端口> 16 4` 间歇失败：

```
nic_thru: stream N connect FAILED
```

N 是 1 或 2，从不是第 0 条流；`nic_thru` 在第一处失败处停下，这样的启动里一个字节都没有传。53 次启动里 3 次（5.7%）：回归链 14:33:53、复现循环 12 次里 1 次、带现场抓取的循环 40 次里 1 次；中间构建 637 上 13:32 还有 1 次同样的形态。本报告的早期草稿把它写成"一次没有复现的异常"——那是错的。

每次抓包都是同一幅画面：主机在 1 毫秒内应答了 SYN，客户机始终没有 ACK 这个 SYN-ACK，连接停在 SYN_SENT 直到 3 秒预算用完；对端（libslirp）要到约 6 秒后才重传 SYN-ACK。驱动计数与网络栈计数和线上的帧数完全一致（`rx` 把 SYN-ACK 也算在内，`rx_missed=0`，校验和错误、netfilter 丢弃、暂存计数全是 0）：帧送达了，却没有被套用到连接上。

### 7.2 根因（实测）

热路径里不打印、只累加计数的仪表化构建在主机 CPU 负载下 30 次启动里复现了 2 次。它的计数行读出来是：到达 SYN_SENT 连接的 SYN-ACK 3、因 `ack != our_seq` 被拒 1、连接超时 1、**被暂存的帧 0——大约 80 次仪表化启动里全是 0**。也就是说，SYN-ACK 是在 `net_tcp_connect()` 里"SYN 已发出"与 `our_seq += 1` 之间被处理的：那时 `our_seq` 还是 SYN 之前的值。这正是 KI-WP11B-08 里描述的第二种形态，WP-11b 写下的连接所有权机制本应堵住它。

它没有堵住，原因在 `net_tcp_frame_owned()`：它把报文的**源端口**读进 `dport_be`、**目的端口**读进 `sport_be`，然后按这个顺序传给 `net_tcp_find_conn(ip, local_port, remote_port)`——查的是一个"本地端口等于对端端口"的连接。任何入站报文都对不上，函数对每一帧都返回 0。于是中断轮询从不暂存任何帧；10 ms 定时轮询恰好落在 SYN 发出之后那几百微秒的记账窗口里时，就按 0x1000 而不是 0x1001 去核对 ACK，把它丢掉。概率就是窗口除以轮询周期：约 70 次连接 1 次（构建 639 上 212 次连接里 3 次），留存的 5 次命中没有一次是第 0 条流。

### 7.3 修复（`04d1a2453`）

两处改动，都在 WP-11b 写下的代码里：

1. 端口按 `net_tcp_handle_packet()` 的次序读取与传递：源端口是 `remote_port`，目的端口是 `local_port`。
2. 暂存只对中断轮询生效。线程上下文里遇到"连接被占用"，只可能是嵌套在占用者自己的发送序列里——`net_arp_resolve()` 在发送等 ARP 应答时会嵌套调用 `net_poll()`。若暂存在那里也生效（只修查找时会是这样），占用者会把自己连接的帧暂存起来、不读环就返回，排在它后面的 ARP 应答永远读不到：每次 ARP 缓存过期（300 秒）都会让解析超时 3 秒。这一条是在发布构建之前读代码发现的，没有留下失败记录。

### 7.4 验证

- **强制打开竞态窗口的 A/B**（调试补丁 v3：`net_tcp_connect()` 在 SYN 与 `our_seq += 1` 之间开着中断等 25 ms，于是真实的定时轮询会在窗口里遇到 SYN-ACK；此外什么都不强制）。修复前源码：3 次启动 3 次 `stream 0 connect FAILED`（计数：读到 1 个 SYN-ACK、暂存 0、拒绝 1）。修复后：3 次启动 3 次 `byte verification 100% PASS`（计数：4 个 SYN-ACK 全部被暂存、4 个全部在记账之后处理、拒绝 0）。`evidence/wp-11b-fix1/ki17/ab/`。
- **发布构建 642、带主机 CPU 负载、同一循环**（`evidence/wp-11b-fix1/ki17/after/final-build-load/`）：循环自己的判定是 `RESULT: iterations=30 fails=1`。29 次迭代 `PASS`，每一次都是 `0 connect-failed-lines`；第 21 次迭代是一次没有介质的启动（`root: NO MEDIUM`，`block devices: 0 registered`，KI-WP11B-13 第 3 条的已知启动异常），那一轮什么连接都没有发起。29 次真实运行里没有一次 `stream N connect FAILED`；带仪表的未修复构建在同一个循环里是 30 次里 2 次失败。
- **全量回归里的 4 流门禁**：见 §十一。

### 7.5 如实保留

- `net_tcp_connect()` 仍然只发一次 SYN、等 300 个 tick（KI-WP11B-08，存量行为）：真正丢失的 SYN-ACK 在预算内无法恢复。竞态关闭之后，没有这样的记录。
- 暂存路径自 WP-11b 写下以来第一次真正运行，所以全部回归在修复后的构建上重跑了一遍。
- 调试用仪表化构建的串口输出会改变时序，无负载时 30 次没有复现（按 5.7% 的失败率，30 次全过的概率是 17%），不能据此说"调试构建免疫"。

---

## 八、KI-WP11B-14：全新配置卷上的 SSH——真正的根因是密钥生成永不结束

### 8.1 WP-11b 的判断，和它为什么不对

WP-11b 把这条记为"环境 / 门禁预算"问题：TCG 下生成 RSA-2048 主机密钥很慢，600 秒的监听预算盖不住。它的唯一一次测量在"0 分 00 秒"处就停了，什么都证明不了；">300 秒"是一条注释，从来不是一个读数。

本包第一轮（`8566bd65d`）沿着这个判断做了三件事：监听预算放宽到 3600 秒、素数搜索加了筛法、客户机报告真实耗时。然后在构建 640 上，门禁打印了 67 分钟的 `generating per-installation host key`，预算 3600 秒用完，`[g11a] FAIL sshd-listen`（`evidence/wp-11b-fix1/ki14/before-build640-3600s-timeout.log.txt`）。**任何预算都盖不住它。**

### 8.2 三处缺陷（都在 `svc_net_sshd.c`，都和按安装生成密钥的代码一样老：BUG-0075，2026-10-06；任何一处单独就足以让它永不结束）

没有任何一次记录在案的运行在客户机里生成过主机密钥——成功行 `host key generation took ...` 从未出现在任何早期日志里。

1. **`be_shr1()` 往另一个方向移。** 它让每个字节接住低有效一侧邻字节的最高位：这是往字节 0 方向的倍增，往 bit 0 填进 0。于是密钥生成里每一个"除到奇数为止"的循环都永不结束——`rsa_probable_prime()` 里（p−1 永远是偶数）如此，`rsa_modinv_e65537()` 里也如此。带仪表的构建打印了 `MR test 1 start`，之后 6 分钟再无输出；在主机上用当时的函数复刻这个循环，100001 次移位之后仍在循环，换成真正的右移 5 次就结束。生成过程从来没有走到过一次 Miller-Rabin。
2. **`rsa_probable_prime()` 用 `be_inc()` 算"p−1"。** 指数成了 (p+1)/2^s，一个小于 p−1、没有任何费马恒等式能让它变成 1 的数：真素数永远通不过（主机复刻，在除法循环可用的前提下：12 个真素数 12 个被拒；改成 p−1 后 12 个全过）。
3. **`rsa_modinv_e65537()` 用的是二进制扩展欧几里得里"+模数、再减半"的那一步，它只对奇模数成立。** φ 是偶数。除法修好之后，它对每一对素数都给出错误的 d（主机复刻：200 对里 200 对错）。

它们是一个一个找出来的：门禁在跑的时候读函数；修掉一处，客户机仍然不结束，才找到下一处。每一处改动之前都先在主机上用代码的精确复刻确认过。

### 8.3 修复（`e77d39fb1`）

`be_shr1()` 真正减半；`be_dec()` 给出 p−1（`be_inc()` 没有别的调用者，已删除）；`rsa_modinv_e65537()` 先对 φ = 2^a·m 的奇部 m 求逆（二进制扩展欧几里得），再逐位提升到 d·e ≡ 1 (mod 2^a)；φ 能被 65537 整除的素数对重新取素数，而不是留下一把失败的密钥（概率约 1/32768）。

主机上的验证（把树里的函数原样编译到主机，`evidence/wp-11b-fix1/ki14/host-validation.txt`）：`be_shr1()` 对 2006 个 2048 位取值全部正确；新的求逆对 805 对素数（1024、256、40 位与极小的几对）全部正确，并正确拒绝 2 对 φ 能被 65537 整除的。提交 `e77d39fb1` 的说明里引用的是第一轮验证的数字（705 对、不含 1024 位），证据文件是扩展后的那一轮。

第一轮里保留的部分：素数搜索先用小于 65536 的全部素数筛一批 2048 个连续奇数，幸存者才进 Miller-Rabin；客户机报告真实耗时与测试次数；主机密钥路径是 `/etc`，旧的 `/config` 作为回退读取；门禁监听预算 3600 秒。

### 8.4 实测（构建 642）

`tools/ssh_g11a_e2e.py`，RTL8139 模型，**没有预置主机密钥的全新配置卷**。门禁原样输出（`evidence/wp-11b-fix1/regression/ssh-g11a-e2e-rtl8139-fresh-volume.log.txt`；`[sshd] client banner …` 一行是服务器的逐包记录，太长，这里不重复）：

```
[g11a] netdev model: rtl8139
[g11a] PASS ssh-auth
[g11a] PASS ssh-exec
[sshd] starting on port 22 (one session, then exit; Ctrl+C cancels wait)
[sshd] host key generation running in background (sshd-hkgen); Ctrl+C stops WAITING only
[sshd] generating per-installation host key (RSA-2048, one-time)...
[sshd] host key generation took 10570 ms, Miller-Rabin tests p/q: 29/33
[sshd] host key generated and saved to /etc/ssh_host_key
[sshd] host key: per-installation (0 authorized keys)
[sshd] listening on port 22 (serves one session then returns; Ctrl+C cancels the wait)
[g11a] fresh config volume: host key being generated, listening budget 3600 s
[g11a] guest keygen report: 10570 ms, Miller-Rabin tests p/q 29/33; waited 0 s of wall clock for the listener
[g11a] PASS sshd-listen
[g11a] PASS sshd-exec (client saw: 'Open Cube OS')
[sshd] connection from 10.0.2.2
[g11a] PASS sshd-capture-log
[g11a] ALL PASS
```

主机→客户机那一节的逐包记录里有完整的握手：`kex=curve25519`、`computing RSA signature (2048-bit modexp)...`、`NEWKEYS exchange OK`、`USERAUTH_SUCCESS sent`、`exec request: 'uname'`、`exec session complete`、`session finished cleanly`。5 项检查全部通过；整道门禁 21:11:03–21:19:31，8 分 28 秒，大头是客户机在 TCG 下做那一次 2048 位签名，不是密钥生成。

**耗时**：密钥生成 10570 ms（29 + 33 次 Miller-Rabin 测试）。修复后的第一次实测（第一个修好的构建，`fix1-ki14-after/keygenfix3-measure.log.txt`）是 4400 ms、14 + 23 次。两次的每轮成本不一样：4400 ms 那次约 67 轮、每轮 65 ms，这一次约 92 轮、每轮约 115 ms。**差异的原因我没有查明**。源码注释里写的 65 ms 是第一次实测的数。

`waited 0 s of wall clock for the listener` 的意思：监听是在 `sshd` 命令自己的等待（420 秒）之内出现的，单独的 3600 秒监听预算这次没有被用到。密钥已存到 `/etc/ssh_host_key`；下一次启动直接读它，不再生成。

### 8.5 如实保留

- 真机上同样的密钥生成是亚秒级——这是推断，**我没有在真机上跑过**。
- 两次实测的每轮成本不同（65 ms 与 115 ms），原因没有查明（见 8.4）。
- `svc_net_sshd.c` 里 NEW-01 的旧注释写着 "RSA-2048 generation takes >300 s under the TCG interpreter"。那是当时（密钥生成从不结束的年代）的估计，现在实测是 4–11 秒。本包**没有顺手改这条注释**，如实记录在这里，留给下一个工作包。
- 带预置密钥（`tools/host_keygen_etc.py`）的门禁照旧不经过任何生成就通过；WP-11a 的 5/5 与 WP-11b 的记录都是那样做的。

---

## 九、环境限制正式记录（规约 4.7）

每一项都做了三条不同路径的尝试，结果一律是客户机或模拟器的原样输出，保存在 `evidence/wp-11b-fix1/env-limit/`（路径 3 的两次启动都在构建 642 上）。**三项全部仍是"真机待验"，没有一项被写成"已通过"**。

### 9.1 MSI / MSI-X

| 路径 | 做法 | 原样结果 |
|---|---|---|
| 1 更换设备参数 | `qemu-system-x86_64 -L … -device rtl8169,netdev=n1`（rtl8168 / rtl8125 / rtl8126 / rtl810x 同样试过） | `qemu-system-x86_64 -L … -device rtl8169,netdev=n1: 'rtl8169' is not a valid device model name`，`exit=1`。`-device help` 里的 Realtek 模型只有一个：`name "rtl8139", bus PCI` |
| 2 用仅有的那个模型 | 在 `-device rtl8139` 上启动 ISO，读驱动自己的中断状态 | `rtl8139: irq=intx line=11`、`queues rx=1 tx=1 msix_vectors=0 rss=off`、`hw limits: 1 tx ring, 1 rx ring, no MSI/MSI-X, no RSS`——这颗芯片根本没有 MSI 能力，C+ 驱动的 MSI/MSI-X 分支进不去 |
| 3 更换总线配置 | PCIe 机型（q35）加一个通用 PCI 设备：`OC_EXTRA_QEMU_ARGS="-M q35 -device pci-testdev"`，再执行 `lspci`、`rtl8168`、`rtl8125`、`rtl8126`、`rtl810x`、`rtl8139`（构建 642） | `System  : QEMU Standard PC (Q35 + ICH9, 2009) (pc-q35-10.0)`；介质是 ICH9 的 AHCI 光驱 `sda`（`block devices: 1 registered`）；六条命令全部回答 `ush: command not found`——启动日志写着 `L1 apps: 316 program(s) on disk at /l1apps........ OK`，但 q35 上没有任何 L1 程序能启动（KI-WP11B-19；上一个发布版本的 ISO 同样如此）。**这条路径上看不到任何设备绑定的迹象**：真机待验（`env-limit/q35-pci-testdev-boot.log.txt`、`ki13-boot/q35-pci-testdev-boot-build634.log.txt`） |

### 9.2 多队列 / RSS

| 路径 | 做法 | 原样结果 |
|---|---|---|
| 1 更换设备参数 | 同 9.1 路径 1 | 同 9.1 路径 1 |
| 2 用仅有的那个模型 | rtl8139 | `queues rx=1 tx=1 … rss=off`：单队列芯片，没有多队列可跑 |
| 3 更换测试方法 | QEMU 里唯一的多队列网卡模型是 Intel 的 igb：`OC_NETDEV=igb`，执行 `lspci`、`igb`、`igb_test`（构建 642） | `pci 00:03.0 8086:10c9 … MSI-X(10)`；`igb: queues rx=4 tx=4 msix_vectors=10 irq=msix vec=30`；`igb: rss=on reta=128 keylen=40`；`igb_test` 三项 PASS。它证明的是本内核通用的队列 / RSS / MSI-X 框架在 Intel 的模型上能跑，RTL8168H / 8125 的寄存器它一个也没碰到：真机待验（`env-limit/igb-model-queues.log.txt`） |

### 9.3 非 RTL8139/8100 代际（RTL8169/8110、RTL8168/8111、RTL8125、RTL8126）

| 路径 | 做法 | 原样结果 |
|---|---|---|
| 1 更换设备参数 | 同 9.1 路径 1 | 同 9.1 路径 1 |
| 2 冒充 PCI ID | QEMU 没有能指定任意厂商/设备号的通用设备；`pci-testdev` 的 ID 是 1b36:0005，不是 Realtek | 见 9.1 路径 3 的同一份启动日志：`lspci` 自己也报 `command not found`（q35 上没有任何 L1 程序能启动），所以什么绑定也看不到 |
| 3 更换测试方法 | 改为逐条对照手册与 B 级依据的机械式源码检查（`fix1_compliance_check.py`：每一条同时在本树和参考来源里找行号，找不到就报 MISSING 并返回非 0）；另以 RTL8139 的 C+ 模式作为"最近的可在模拟器里跑的亲属"做动态测试，但 8139 上的结果不外推到别的芯片 | 48 条全部找到锚点，`MISSING anchors: 0`；XID 表 47 条与主线逐一相同、相对次序保持；主线注释掉的 8 条禁用项在本树里一条也没有 |

### 9.4 源码合规检查抓到并修掉的一处真实偏差

机械比对 XID 表时发现：RTL8168CP 的两条后继修订行与主线表互换了。主线里 XID `0x3c9` 是 VER_23 = `rtl_hw_start_8168cp_2`，掩码 `0x7c8` 的第二个 `0x3c8` 是 VER_24 = `rtl_hw_start_8168cp_3`（它另外写 DBG_REG 0x20）；本树的表把它们对调了，也就是说这两颗修订各自套用了对方的启动配置。已在 `7d6cc6f9a` 修正。只在真机上生效，真机待验。

### 9.5 源码合规证明怎么读

`evidence/wp-11b-fix1/env-limit/source-compliance-check.txt` 每行是：条款号、等级、主题、硬件事实、本树实现行、参考行号。A 级只给到手册的章节与文本行号，**手册原文不进入任何仓库**。等级分布：

- **A 级**（Realtek 数据手册）：RTL8169 DS Rev.1.21、RTL8111B/8168B 寄存器手册 Rev.1.0、RTL8139C(L)+ DS Rev.1.6
- **B 级**（Linux 主线 v6.12、厂商 r8168 / r8125 / r8126 源码）：芯片识别、初始化次序、8168C 之后的描述符布局、8125/8126 寄存器

没有任何 B 级依据被标成 A 级。RTL8125BP/D 与 RTL8126A 没有 A 级手册，只有 B 级或外推，照实标注。许可证隔离：没有复制任何 GPL 代码，只取寄存器级事实。

---

## 十、CI 缺口：5d4d67893 为什么没有 run

`build.yml` 的触发条件是 `push` 到 `main`。GitHub Actions 的 push 事件只为**这次推送的队头提交**建 run。

| 提交 | 提交时间（+08） | Actions run | run 创建时间（UTC） |
|---|---|---|---|
| `8c257b83a` | 07:36:46 | #270 success | 23:38:07（前一日） |
| `5d4d67893` | 07:53:02 | **没有** | — |
| `f5beb9490` | 08:06:20 | #271 success | 00:06:55 |
| `6d1ffd635` | 08:13:49 | #272 success | 00:18:30 |

`5d4d67893` 与 `f5beb9490` 是同一次推送到达 `main` 的：`f5beb9490` 的 run #271 在它提交后 35 秒创建，而 `5d4d67893` 自己从未成为推送的队头。结论：**push 未触发（不是队头），不是 CI 配置问题，也不是 API 查询口径问题**——它包含的改动已由包含它的后继提交的 run #271（success）覆盖。API 原始应答保存在 `evidence/wp-11b-fix1/ci-gap/`。无需修复。

---

## 十一、全量回归（构建 642）

全部在 `26764375b`（构建 642）上跑。被测 ISO 的 sha256 是 `64472c21bd9c37b42616212ce56c639347511014a8b227009bfdcca9b7be1c5d`，两次 `make iso` 逐字节相同（`cmp` 退出 0）。证据在 `evidence/wp-11b-fix1/` 的 `regression/`、`ki11/`、`ki12/`、`ki13/`、`ki15/`、`ki17/`、`env-limit/`。

### 11.1 逐项

| 门禁 | 结果 | 证据 |
|---|---|---|
| 四组件编译：`make all`，再对 OCBL、OCSE、OCIRE 各强制重链接一次 | 4 次 make 退出码都是 0，`error:` 与 `warning:` 的计数都是 0 | `regression/four-component-*` |
| 版本一致（严格矩阵自己打印的） | `kernel and OCIRE agree (3.0.0-WP-11b-realtek-wired-nic-fix1 build 642)` | `regression/strict-dual-track.log.txt` |
| L1 回归，默认网卡 | `33/33 OK` | `regression/l1-regression-33of33.log.txt` |
| L1 回归，rtl8139 | `33/33 OK` | `regression/l1-regression-33of33-rtl8139.log.txt` |
| 严格启动矩阵 | `BOTH TRACKS GREEN`（BIOS/SeaBIOS 与 UEFI/OVMF 两条轨道，`-cpu qemu64,enforce -machine vmport=off -boot strict=on`） | 同上 |
| 吞吐，单流 64 MiB | `byte verification 100% PASS`；对端 `sent=67108864 complete` | `regression/thru-single-64mib-*` |
| 吞吐，4 流 × 16 MiB | 4 条流各 `corrupt=0 PASS`，`TOTAL rx=67108864`；对端 4 条 `complete` | `regression/thru-4x16mib-*` |
| HTTPS E2E | 8 项全部 PASS | `regression/https-e2e-rtl8139-stdout.log.txt`、`https_kernel_*.log` |
| SSH，全新配置卷 | `ALL PASS`（5 项） | `regression/ssh-g11a-e2e-rtl8139-fresh-volume.log.txt` |
| `dhtest` | `5/5 correctness tests passed`；1024 位模幂 6920 ms、2048 位 23013 ms | `regression/dhtest-rtl8139.log.txt` |
| 4 流 × 16 MiB，带主机 CPU 负载，30 次 | 29 次 PASS，1 次是没有介质的启动（§七） | `ki17/after/final-build-load/` |
| 60 次启动 × 60 次 fork | 0 停机（§三.3） | `ki11/final-60boots*/` |
| tick 计时 | §四.2 | `ki12/` |
| C+ 卸载、两客户机 802.1Q | §六 | `ki13/` |
| 包计数 | §五 | `ki15/` |
| 环境限制三条路径 | §九 | `env-limit/` |
| 发版构建 `tools/build_release.sh 3.0.0-WP-11b-realtek-wired-nic-fix1 --deep` | `ALL GATES PASSED`，退出码 0：干净构建 0 个编译告警；可重现检查 `PASS - ELF byte-identical across two clean builds`；BIOS、UEFI 启动门禁 PASS；深度回归 `=== 31/31 checks passed, 0 failed ===`；WP-12 watchdog E2E `7/14 scenarios PASS (7 failed) - KNOWN STALE GATE`；版本一致 `3.0.0-WP-11b-realtek-wired-nic-fix1 build 642`。构建出来的 ISO 与本节所有门禁所用的 ISO 逐字节相同（sha256 `64472c21…7be1c5d`，内核 ELF `a96c7dae…`） | `release/release-build-deep-build642.log.txt`、`release/release-deep-regression-g6.txt` |
| 两道回归门禁的判定里没有的一项 | `g6_test` 自己的 T5 在深度回归的日志里是 `T5 FAIL … failed tests = 1`，两道门禁都判通过（§11.5，KI-WP11B-21） | `ki21/g6-t5-probe.log.txt` |

### 11.2 吞吐原样输出（rtl8139 模型，QEMU TCG）

```
nic_thru: cpu_ref verify 8388608 B mismatches=0 ticks=3
nic_thru: stream 0 seed=4660 rx=67108864 want=67108864 corrupt=0 PASS
nic_thru: TOTAL rx=67108864 bytes corrupt=0
nic_thru: rate_mib_per_s=16.000 (measured over the whole transfer)
nic_thru: byte verification 100% PASS
```

```
nic_thru: cpu_ref verify 8388608 B mismatches=0 ticks=4
nic_thru: stream 0 seed=4660 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: stream 1 seed=4661 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: stream 2 seed=4662 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: stream 3 seed=4663 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: TOTAL rx=67108864 bytes corrupt=0
nic_thru: rate_mib_per_s=16.000 (measured over the whole transfer)
nic_thru: byte verification 100% PASS
```

`rate_mib_per_s` 是客户机自己报的数，在 TCG 下没有参考意义，不作性能结论。门禁的判定是逐字节校验，不是速率。

### 11.3 启动异常：没有程序的启动

这是 KI-WP11B-13 第 3 条的存量启动异常，本包没有修。它影响上面每一张表里的"启动次数"，所以单独计数（脚本 `fix1_boot_census.py`，按启动日志里 L1 枚举那一行分类；`evidence/wp-11b-fix1/ki13-boot/`）：

| 构建 / 循环 | 到达 L1 枚举的启动 | 没有程序 |
|---|---|---|
| 发布构建 642，全量回归链内 | 136 | 6（4.4%）：fork 压力的第 4、11、32 次，连接压力的 cp 第 13 次、np 第 7 次，带负载 4 × 16 MiB 循环的第 21 次 |
| 发布构建 642，之后单独重跑（fork 60 次、连接压力 32 次、协议与 VLAN 重跑） | 96 | 0 |
| 带仪表的与中间构建（未修复的源码加调试输出，以及第一个修好的构建），全天 | 见下 | fork 循环 120 次里 7 次，第一个修好的构建 60 次里 1 次，下午的 4 × 16 MiB 循环 168 次里 2 次 |
| **上一个发布版本 634，同一循环、同一时段**（`ki13-boot/ab634-60boots/`） | 48 | 1（第 11 次，`L1 apps: 0`） |

两种形态：`root: NO MEDIUM`（没有注册任何块设备）和 `cd0` 已注册、iso9660 已挂载为根但 `L1 apps: 0 program(s)`。两种之下所有 L1 程序都是 `command not found`，下一次启动正常。

**它不是本包引入的**：上一个发布版本的 ISO 在同一时段的同一循环里同样出现（48 次里 1 次；那天上午 WP-11b 自己的 60 次循环是 0 次）。同一个 ISO 上各次循环的比例在 0% 到 4% 之间变化。根因没有查：启动日志与正常启动的差别只在驱动阶段之后——IDE 光驱没有被注册，而且是静默的，`ATA/IDE PIO driver (LBA28) ... OK` 照样打印。

**634 的那次循环是被我手动停掉的**：第 48 次启动踩中了 KI-WP11B-11 的停机（`*** EXCEPTION 13: #GP General Protection ***`，`rip=0x10bfa0`，第 4 次启动程序时）——KI-WP11B-11 在上一个版本的 ISO 上现场复现了一次。停机之后剩下的 56 条命令每条只会等满 60 秒超时，所以没有继续跑第 49–60 次；审计与计数都是前 48 次。同一循环下两个构建的对照：634 是 48 次启动 1 次停机，642 是 120 次启动 0 次停机。

### 11.4 协议联测（ARP / DHCP / DNS / ICMP / UDP / TCP / HTTP / HTTPS / SSH）

`tools/qemu_runner.py`，rtl8139 模型。全量回归链里跑了一次，之后又单独重跑了一次（`regression/proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt` 与 `-rerun.log.txt`）：

| 协议 | 命令 | 客户机输出 |
|---|---|---|
| ARP | `arp`（流量之前）、`netstat`（流量之后） | `ARP cache: (cache empty)`；之后 `10.0.2.3 -> 52:55:0a:00:02:03`、`10.0.2.2 -> 52:55:0a:00:02:02` |
| DHCP（UDP 67/68） | `dhcp` | `DHCP success: IP=10.0.2.15`、`mask=255.255.255.0`、`gateway=10.0.2.2`、`DNS=10.0.2.3` |
| DNS（UDP 53） | `dns example.com` | `A: 172.66.147.243` |
| ICMP | `ping 10.0.2.2` | `reply received` |
| TCP | 64 MiB、4 × 16 MiB 传输与下面的 HTTP / HTTPS / SSH | 见 11.1 |
| HTTP | `wget http://10.0.2.2:8899/` | `Connected.`；根文件系统只读，所以是 `cannot create file, printing to console:`，然后是 233 字节测试页的正文 |
| HTTPS | `tools/run_fix4_https_e2e.py` | 8/8 |
| SSH | `tools/ssh_g11a_e2e.py` | 5/5 |

UDP 这一行没有任何一条命令叫"udp"：仓库里没有这样的 L1 程序。UDP 在线上由 DHCP 与 DNS 两种报文证明——`ki15/ki15-counters.pcap.txt` 里 `ip/udp` 两帧（`ip=ok l4=BAD` 是 KI-WP11B-18 说的"不带校验和"），解码出来是 `10.0.2.15:1077 -> 10.0.2.3:53` 的查询与应答。

**HTTP 一项要读完整**：三次运行里，HTTP 交换都完成了（`Connected.`、首部收到），正文打印出来的是两次。全量回归链里的那一次只打印到 `cannot create file, printing to console:` 就没有下文：服务器把正文放在单独一段里发送，而 `wget` 的控制台回退只打印与首部同一段到达的正文（KI-WP11B-20，存量行为，没有改）。重跑那一次带着抓包：`GET` 与应答在线，`frames=9 bad_ip=0 bad_l4=0`，服务器日志 `127.0.0.1 - - [24/Dec/2026 22:07:17] "GET / HTTP/1.0" 200 -`（`regression/wget-rerun-*`）。

### 11.5 门禁判定没有反映的一项：`g6_test` 的 T5（KI-WP11B-21，早于本包，没有修）

读发版构建的深度回归原始输出时看到：

```
--- [run g6_test] ---
g6_test: T2 fork-mmap-inherit start
S0
S1
S2
SP
SC
g6_test: =PASS=
g6_test: T5 per-proc-cwd start
g6_test: T5 FAIL
g6_test: T1 exit0-reap start
...
g6_test: T6 dlopen count = 3957g6_test: =PASS=
g6_test: failed tests = 1g6_test: FAIL

=== 31/31 checks passed, 0 failed ===
```

- **从什么时候开始**：仓库里已提交的日志，2026-11-28 的发布回归是 `g6_test: failed tests = 0`（`evidence/wp-severe-fix-and-closure/release/regression-31.txt`）；从 build 605 起都是 `failed tests = 1`（`evidence/wp-10d-…/regression-l1-33of33-build605.txt`、WP-11a 的 614、WP-11b 的 634、本包的 639 与 642）。两个日期之间的日志仓库里没有，第一个失败的提交没有定位到。**早于本包，不是 fix1 引入的**；KNOWN_ISSUES 里原先没有它。
- **原因（发版 ISO 上一次带探针的启动，`evidence/wp-11b-fix1/ki21/g6-t5-probe.log.txt`）**：T5 先 `mkdir /tmp/g6a`、`mkdir /tmp/g6b`、`chdir /tmp/g6a`，`chdir` 失败就走 `t5_pfail`。只带光盘启动时 `mount` 打印 `VFS mount table: / iso9660 (dev=cd0)`，`ls /tmp` 为空，`mkdir /tmp/g6a` 回答 `mkdir: cannot create '/tmp/g6a'`（`mkdir /zz1` 同样）。两个 `mkdir` 静默失败，`chdir` 失败，测试在走到每进程 cwd 的检查之前就停了。2026-11-28 的日志里根是 ramfs（`vfs: mounted ramfs at /`）。
- **说明了什么、没说明什么**：其余六个子测试（T1、T2、T3、T4、T6、T7）是 `=PASS=`。BUG-0278 本身（cwd 按进程隔离）从 build 605 起既没有被这个测试证实，也没有被证伪——T5 根本没走到那一步。
- **门禁为什么是绿的**：`tools/run_fix4_regression.py` 第 25 项检查的模式是 `failed tests = 0|g6_test.*PASS|g6_test.*all.*pass|\bT7\b.*=PASS=|\b=PASS=`，别的子测试的任何一行 `=PASS=` 都满足它；`tools/l1_regression_ush.py` 按设计是存活性电池（`OK` = 命令找到、shell 仍应答、输出里没有 panic 文本），不读程序自己的判定。
- **没有做**：没有改 `g6_test.asm`，没有改挂载策略，没有收紧两道门禁的模式——根应该是可写的 ramfs（挂载策略的决定），还是测试应该换到存在的路径下去建目录，由用户决定（§十五.4）。

---

## 十二、发版闭环

### 12.1 版本、构建号、Tag

| 项 | 值 | 依据 |
|---|---|---|
| 版本 | `3.0.0-WP-11b-realtek-wired-nic-fix1` | 内核横幅与 OCIRE（发版构建打印 `version-parity: OK - kernel and OCIRE agree (3.0.0-WP-11b-realtek-wired-nic-fix1 build 642)`）、`website/assets/site-data.js`（`version` / `build: 642` / `date: "2026-12-24"`）、`update.json` 与 `update-v2.json`（顶层与 `public/` 各一份：`version`、`build: 642`、`package_sha256`）、`README.md` 与 `docs/zh/root/README.md` 的"当前发布"、`INTERFACES.md` 的标题——处处一致，没有别的 `3.0.0-WP-11b-…` 版本串 |
| 构建号 | 642 | `git rev-list --count HEAD = 621, +21 = 642`（被测提交 `26764375b`；偏移量取自 `Makefile`） |
| Tag | `v3.0.0-WP-11b-realtek-wired-nic-fix1`，附注 Tag，对象 `70cd9a378…`，指向 `fffb87b1a` | `release/release-push.log.txt`；Release 的 `published_at` 是 2026-12-24T15:57:18Z（23:57:18 +0800） |

**Tag 指向哪里、动过几次（如实）。** `fffb87b1a` 是文档与官网数据的提交；它的源码目录与被测提交逐字节相同（`git diff --stat 26764375b fffb87b1a -- ocos ocbl ocire ocse tools tests Makefile include interface ocrmecl etc .github` 为空）。与 WP-11b 相同的做法：Tag 指向带着发布文档的那个提交，结项报告与发版证据在 Tag 之后提交。Tag 在 Release 创建之前移动过两次：23:32 第一次指向 `bf562a63c`；README 发布段落的"两处缺陷都由回归抓出"写错、更正之后，23:39 指向 `c9de397c2`；KNOWN_ISSUES 的 KI-12 表格更正之后，23:55 指向 `fffb87b1a`。每移动一次都重新从 Tag 切源码包、重新生成官网数据（源码包的摘要只取决于内容：从 `f1efa5802` 与从 `fffb87b1a` 切出的逐字节相同，官网数据不在源码包里）。Release 创建之后 Tag 没有再动。Tag 的强制推送里遇到过连接超时（129 s）与一次 TLS 中断，重试后成功。

**推送时刻（`JGAL`，askpass，都在它 2026-12-25 11:36:31 UTC 到期之前）**：23:32:38 `main`（`6d1ffd635..bfeb8552b`，七个提交一次推送）与 Tag；23:37:47 `bfeb8552b..dd7b99e82`；23:39:03 Tag 强制更新；23:52:47 `c9de397c2..fffb87b1a`；23:55:35 Tag 强制更新；00:15 `fffb87b1a..fcd092bbb`。本报告所在的提交在这一切之后推送。

### 12.2 Release 与四个资产

Release id `496320128`，名称 `Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix1 (build 642)`，非草稿、非预发布，正文是 release note（英文正文加中文摘要）。四个资产的服务器端摘要与大小同本地文件一致（`release/release-gh-release-496320128.json.txt`、`release/release-assets-upload.txt`）：

| 资产 | 字节 | sha256 |
|---|---|---|
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix1.iso` | 10309632 | `64472c21bd9c37b42616212ce56c639347511014a8b227009bfdcca9b7be1c5d` |
| `ocse-3.0.0-WP-11b-realtek-wired-nic-fix1.iso` | 5326848 | `765df8f4c2979fad8885cf7e75fb3455eac7e14584e146047ccb4108667830ff` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix1-update.tar.gz` | 1215454 | `d3aae25a7d3ec41751d8643fe42dd30fe3a00121da240d7174c491b702f3f5c8` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix1-src.zip` | 17584419 | `d83d0caa4562bfc7957d5881cb75c56a05e50959ebbddee1cd7f0033adef8262` |

- ISO 就是 §十一全部回归与发版构建所用的那一个（摘要相同）。源码包是从 Tag 切出的（`src-zip: cutting from tag v3.0.0-WP-11b-realtek-wired-nic-fix1`）。
- **旧资产无残留**：`dist/` 里只有 fix1 的六个名字——四个发布名与 `OpenCubeOS-src-…-fix1.zip`、`OpenCubeOS-…-fix1-update.tar.gz`；上一个版本的产物在发版构建的 `make clean` 里被清掉。
- 上传脚本第一次运行时把 upload 地址里的 `{?name,label}` 模板留在了地址里，四个资产的上传都返回 400（`Multipart form data required`）；那时 Release 已经创建。脚本改成可续跑（先查已有的 Release 与已有资产）并去掉模板之后上传成功，没有产生第二个 Release。

### 12.3 官网、历史页、Docs

- 官网数据（`tools/update_website.sh`）：`site-data.js` 的四个资产名、大小、sha256；`history-data.js` 顶部新增本版本的中英两条；`update.json` / `update-v2.json`。
- Docs 历史深页 `docs/history/3-0-0-wp-11b-realtek-wired-nic-fix1.md`：`tools/gen_history_docs.py` 从 Releases API 逐字复制 Release 正文；历史索引新增一行，列表标题 `All 122 versions`（表里 122 行）；侧边栏 `CURRENT — 3.0.0-…-fix1`，WP-11b 一行列在下面。
- `README` / `INTERFACES.md` 里的源码行数是 **207,642**：这是提交树上的数（已提交的 `ocos/kernel/solib_data.h` 是 861 行；构建后重新生成的版本是 855 行）。此前几个版本公布的是在重新生成状态下统计的数，比在全新克隆上运行 README 的验证命令得到的少 6 行；本包公布的数与验证命令一致。
- 新增的两条 L1 命令 `nic_offload`、`nic_vlan` 有了命令页（中英各一），命令索引 334 → 336。

**两处早先就有的不一致，没有改，如实记录**：(1) 历史索引页上还有三个更早的计数——引言"共 119 页"、"页面构成（118 页）"、正文"共 118 页"——它们在 WP-11b 发布时就与列表（当时 121 行）不符；本包只按 WP-11b 的做法把列表标题加到 122。(2) 生成器这次还生成了 WP-10c-fix1、WP-10d、WP-11a 三个早先版本的页面，这三个版本至今没有历史页；这三页没有保留（不在本包范围）。

### 12.4 gh-pages 与线上核对

- 下载目录：四个资产作为 blob 写入 gh-pages 的 `downloads/`（`release/release-ghpages-downloads.txt`，`5603d46a897c -> a8e70580c2b7`）。
- 站点发布：`tools/publish_site.py`，不带 `--prune-stale`（`release/release-ghpages-publish.txt`）：1290 个文件 245.2 MB，树那一步 GitHub 三次报 Server Error / 超时之后成功；`verified: 3989 blobs, 3938 kept from base, 0 pruned`——WP-11b 修掉的"不剪除却删除"没有再发生，下载目录留在原地。gh-pages 头 `9673657bbffab6103deeb97f2bd35816a75927c0`。
- 线上核对（`fix1_final_online_check.py`，00:16 +0800，`release/release-online-check.txt`）：四个下载 URL 收到的字节与 `dist/` 里的文件逐字节相同；`site-data.js`、`history-data.js`、`update.json`、`update-v2.json` 与本地树相同；`/docs/`、历史索引、历史深页（带 `.html` 与不带）等 11 个地址全部 HTTP 200，Docs 的页面都带本版本串；Release API：四个资产摘要一致。`RESULT: ALL MATCH`。
- 截图五张（CI run 页、官网首页、下载页、Docs 历史索引、Docs 历史深页）在交付包的 `screenshots/` 里，不进仓库。
- **一处差错**：第一次站点发布把本报告**当时的工作区草稿**（带着占位符的未定稿）建进了 Docs 并发布了——`docs/reports/` 属于文档中心，而这个未跟踪文件当时就在那里。草稿页从发布完成（约 00:15）起在线上。本报告定稿所在的提交推送之后再发布一次站点，线上的才是定稿；那一次发布与核对的记录在最终回复里。

### 12.5 CI（`release/ci-run-*.txt`）

| 提交 | run | 结论 |
|---|---|---|
| `bfeb8552b`（第一次推送的队头：五个源码提交 + 文档证据 + 官网数据） | `51616109385` | `completed / success` |
| `dd7b99e82`（README 更正） | `51616492108` | `success` |
| `c9de397c2`（官网数据） | `51616690033` | `success` |
| `fffb87b1a`（**Tag 指向的提交**） | `51619424167` | `success`；作业 `3.0.0 build (0-warning gate)` 9 步全部 success，1m56s |
| `fcd092bbb`（历史页） | `51622806622` | `success` |

- 每个作业带 1 条 GitHub 的注记（`Node.js 20 is deprecated…`，运行器对 action 的提示，不是编译告警）；WP-11b 的 run `51465249380` 带着同一条。
- **缺口，如实**：第一次推送一次推了七个提交，Actions 只为队头建 run——与 §十 记录的 `5d4d67893` 是同一件事。五个源码提交（`8566bd65d`…`26764375b`）与 `bf562a63c` 没有各自的 run；Tag 指向的提交与之后每一次推送的队头都有，都是绿的。
- 本报告所在的提交的 run 在最终回复里。

### 12.6 wiki

`tools/sync_wiki.sh`（`release/release-wiki-sync.txt`）：83 个映射页，链接检查 578 条 0 死链，推送 166 页（中文正页 + `-EN`）。历史深页不在 wiki 的映射表里（wiki 是文档的精选视图，全量在文档中心）。

### 12.7 私密镜像

`release/release-private-mirror.txt`（地址已改写）：第一次同步被拒（non-fast-forward）——本地的远程跟踪引用还停在 WP-11b 上午记录的头，而镜像的 `main` 那天 08:19 又前进过一次；取回（4 次尝试，3 次 TLS 中断）之后在取回的头上重建：`ad1d21359 -> 5472d5f64`，即公开 `fcd092b`（`6d1ffd6..fcd092b`，12 个公开提交，462 个路径不同），提交里的 `oc-os/` 树与公开树相同（`103077fe…`）。本报告所在的提交推送之后再同步一次，那一次的记录在最终回复里。

---

## 十三、本地化：手册、Token、规约

规约要求：手册与 Token 不入库、不上传，不打印 Token 全文。下面每一条都是在收尾时用命令重新核对过的（只列文件名、权限、行数、摘要，不列内容）。

### 13.1 规约文件

| 位置 | 事实 |
|---|---|
| 本地 `/home/z/my-project/download/wp/WP-11b-realtek-wired-nic-fix1.md` | 322 行，14840 字节，权限 600，sha256 `e31b32dbdf0ec40283ef14200fe9533b6b0e076fdfeb2994d71d9a81ae2d8501`（与用户给出的值一致） |
| 同一文件的另两份本地副本 | `/home/z/projects/OpenCubeOS/download/wp/` 与 `/home/z/projects/OpenCubeOS/work/wp/`（工作区目录，不在任何仓库里） |
| 公开仓、私密仓、Release、CI、证据目录、本报告 | 没有规约正文；公开仓里与本包同名的文件只有四份公开报告（结项报告、存量驱动盘点、源码合规证明、手册与 B 级依据查证记录），都是 WP-11b 的交付物，不含规约正文 |

### 13.2 手册

- 只在本地 `/home/z/my-project/download/manuals/`：目录权限 700，`realtek/` 子目录 700，25 个文件全部权限 600（`find … ! -perm 600` 的结果为 0）。
- 进出仓库的只有章节号、条款号（如 RTL8169 手册的寄存器偏移、RTL8125 的 XID 表行列、PCI 规范的 MSI-X 表项号），没有手册正文，没有附带的头文件或示例代码（许可证隔离：驱动的寄存器定义全部自己写，值取自手册）。
- 没有把 B 级依据（手册本身、内核驱动的行为）写成 A 级官方手册；三处环境限制的依据等级在 KNOWN_ISSUES.md 里逐条写明。

### 13.3 Token

| 事实 | 核对方式 |
|---|---|
| 三个 Token 文件都在本地，权限 600 | `stat -c '%a %s %n'`：`600`、94 字节 × 3 |
| 报告与证据里只出现末 4 位（`FyqA`、`nWFk`、`JGAL`） | 本包所有证据文件由扫描脚本逐个查过（见 13.4） |
| 没有生成新 Token | 没有调用过任何生成或刷新接口；三个文件都是本包开始前就有的 |
| 没有交给子代理 | 本包没有使用子代理；推送、建 Release、发站点、同步镜像全部由主 AI 通过 `scripts/gh_rest.py` 与 askpass 脚本执行，脚本只从 `OCOS_TOKEN_FILE` 指向的文件读取，不回显 |
| `JGAL`（公开仓管理员权限）的到期时刻 | 2026-12-25 11:36:31 UTC；本包的全部推送都在它到期之前完成，到点之后没有再推送 |
| `FyqA` 不可用、`nWFk` 用于私密镜像 | 沿用 WP-11b 的记录，没有重试不可用的那个 |

### 13.4 提交内容与已发布内容的扫描

- 推送之前，用 `scan_objects_for_tokens.py` 对仓库对象库扫描三个 Token 的明文（脚本只输出命中数；对象库里的每一个对象）：三个 Token 各 **0 次命中**（`evidence/wp-11b-fix1/release/release-token-scan.txt`，`scanned_bytes=11183316331`，`git_exit=0`）。本报告所在的提交推送之后再扫一次，结果在最终回复里。
- 提交清单里按文件名查规约、手册、Token（`evidence/wp-11b-fix1/release/release-names-scan.txt`）：跟踪的文件加新证据文件共 4880 个名字里，与 24 份手册同名的 0 个；构建出的站点 3939 个文件名里 0 个；规约文件名 0 个；像 Token 的文件名 0 个；规约里 24 行 60 字以上的长行在公开文本（KNOWN_ISSUES、两份 README、两份 e2e 文档、本报告、release note、history-data.js、整个证据树）里逐字出现 0 行。
- 已发布站点的页面、下载目录、wiki 页、Release 正文与资产名，按 Token 明文与私密镜像名查过（`evidence/wp-11b-fix1/release/release-content-scan.txt`）：证据树与本报告（426 个文件）、构建出的站点（3939 个文件）、release note 与 Releases API 的两页应答里，三个 Token 明文 0 次命中，私密镜像名 0 个文件。wiki 的页面取自文档树，Release 的正文就是 release note。

### 13.5 需要说明的

- 手册的 B 级 / A 级判定与 48 条条款的核对记录在 `evidence/wp-11b-fix1/env-limit/`，只含条款号、寄存器偏移和我们自己的代码位置。
- 环境限制里"真机待验"的项，没有一项用手册的描述代替实测结论。

---

## 十四、证据索引

| 目录 / 文件 | 内容 |
|---|---|
| `evidence/wp-11b-fix1/scripts/` | 产出下列证据的脚本原样副本（含三个调试补丁脚本，文件头标明 TEMP-DEBUG） |
| `evidence/wp-11b-fix1/ki11/` | 引导栈水位探针的启动日志、两次 PMM 影子记账的命中启动、第一次命中的完整串口日志、两次 60 次 fork 验收的全部串口日志与逐条审计 |
| `evidence/wp-11b-fix1/ki12/` | tick 单位修复前后的串口日志与抓包、连接压力汇总 |
| `evidence/wp-11b-fix1/ki13/` | C+ 卸载实测（串口日志、抓包校验）、两客户机 802.1Q 端到端三次、无程序启动的两份日志 |
| `evidence/wp-11b-fix1/ki13-boot/` | q35 上没有程序启动的诊断日志、启动异常的计数文件 |
| `evidence/wp-11b-fix1/ki14/` | 3600 秒超时门禁日志、主机上的三份复刻验证、修复后的实测 |
| `evidence/wp-11b-fix1/ki15/` | 包计数 |
| `evidence/wp-11b-fix1/ki17/` | 修复前的失败现场（日志、抓包、监控器转储）、计数器仪表化循环、强制窗口 A/B、修复后的加载循环 |
| `evidence/wp-11b-fix1/env-limit/` | 设备探测、模型状态行、第三条路径的启动日志、源码合规检查 |
| `evidence/wp-11b-fix1/ci-gap/` | Actions API 原始应答 |
| `evidence/wp-11b-fix1/regression/` | 四组件编译、L1 回归、严格矩阵、吞吐、HTTPS、dhtest、协议联测 |
| `evidence/wp-11b-fix1/release/` | 发版闭环的各步记录：发版构建日志、深度回归的原始输出与其中 g6 一段、推送记录、Release 与资产、gh-pages 下载与站点发布、线上核对、CI run 记录 ×5、wiki、私密镜像（地址已改写）、Token / 名称 / 内容扫描 |
| `evidence/wp-11b-fix1/ki21/` | `g6_test` T5 的一次带探针的启动（KI-WP11B-21） |
| 交付包里的 `screenshots/`（不进仓库） | CI run 页、官网首页、下载页、Docs 历史索引、Docs 历史深页，各一张 |

---

## 十五、如实声明

### 15.1 没有修、如实记录的（都在 KNOWN_ISSUES.md 里）

| 编号 | 内容 | 为什么没修 |
|---|---|---|
| KI-WP11B-13 第 3 条 | 没有程序的启动：`NO MEDIUM` 或 `L1 apps: 0 program(s)` | 存量的启动路径（介质探测、L1 枚举），不在本包改动的代码里；根因没有查。§十一.3 的计数：本构建 232 次启动里 6 次，上一个版本的 ISO 在同一循环里 48 次里 1 次 |
| KI-WP11B-13 第 2 条 | 丢包时每过一个对端 RTO 才恢复一段 | QEMU 用户态网络不丢帧，只在真机上有意义：真机待验 |
| KI-WP11B-13 第 4 条 | 被对端拒绝的连接等满 3 秒才报失败 | 存量行为，没有改 |
| KI-WP11B-08 | `net_tcp_connect()` 只发一次 SYN | 存量行为；KI-17 的竞态关掉之后，没有丢 SYN-ACK 的记录 |
| KI-WP11B-18 | IPv4 UDP 报文不带校验和（没有开卸载时） | 协议允许（RFC 768）；改不改是下一个包的决定 |
| KI-WP11B-19 | q35 机型上没有任何 L1 程序能启动 | 属于 AHCI / `sda` 块设备与 ISO9660 读取路径；上一个发布版本同样如此 |
| KI-WP11B-20 | `wget` 的控制台回退只打印与首部同段到达的正文 | `net_cmd_wget()` 不在本包范围；联测里 HTTP 正文 3 次里 1 次没有打印 |
| KI-WP11B-06（环境限制三项） | MSI / MSI-X、多队列 + RSS、非 RTL8139 代际 | QEMU 没有；三条路径的尝试、源码合规、真机待验都齐了，**没有一项写成"已通过"** |
| KI-WP11B-21 | `g6_test` 的 T5（每进程 cwd）在只从光盘启动的每一次启动里都失败；两道回归门禁的判定都不反映 | 早于本包（build 605 起），本包收尾时发现；改测试还是改挂载策略、是否收紧门禁模式，是用户的决定（§十一.5） |

### 15.2 没有跑、没有量、写明是推断的

- **真机**：一次都没有跑过。所有"真机待验"都是字面意思。
- **KI-11**：溢出的那一瞬间没有被直接量到——依据是两件实测叠在一起（最深点只剩 80 字节；定时器中断路径的返回地址出现在栈底之下 104–152 字节处）。"LAPIC 表项是内核之后重建的"是推断。水位只在 QEMU 的这一个机型上量过（修复前 2 次、修复后 1 次）；别的机型与固件**我没有量过**。AML 解释器没有改成迭代实现。
- **KI-14**：真机上密钥生成的速度是推断；两次实测的每轮成本不同（65 ms 与 115 ms），原因没有查明；整道门禁的 8 分 28 秒里签名、等待各占多少，没有分解。
- **KI-12**：四行等待多出的 1%–9% 没有单独归因。
- **KI-13 / KI-07**：接收侧的校验和判定在 QEMU 上得不到验证（模型不写状态位）；C+ 卸载只在 rtl8139 上动态验证，不外推到别的芯片。
- **KI-17**：定时器轮询落在 SYN 与记账之间的那一瞬没有直接量到；机制靠强制窗口的 A/B 证明，结果靠负载循环证明。
- **KI-15**：`ARP requests: 0` 这个更早的计数点与实际不符，没有动。

### 15.3 过程中的差错，如实

- fork 压力循环脚本自己的汇总行把"没有程序的启动"也写成 `forks=60`（那个数是它的参数）。发现之后，所有 fork 数字都改为从串口日志逐条审计（`fix1_fork_audit.py`）；本报告里的数字是审计出来的，中间构建那一次如实写成 59 次有程序的启动。
- 连接压力的 np 循环跑到一半时，我自己启动了两台诊断客户机（排查 q35），与它同时运行。那次循环的读数保留，两个循环之后都单独重跑了一次。
- 上一个版本 ISO 的 A/B 循环在第 48 次启动踩中 KI-11 的停机之后被我手动停掉，第 49–60 次没有跑。
- 本报告的文件在一次编辑里被我截断过（第四节之后的内容丢失，磁盘上没有备份）。第五节之后的内容是按同一批证据重建的；所有数字仍然来自证据目录里的原始日志。
- 本报告定稿之前，它的**工作区草稿**（带占位符）被第一次站点发布建进了 Docs 并上线（§十二.4）；定稿所在的提交推送之后再发布一次站点。
- 历史页生成器这次重写了 111 个已有的历史页（那些页是早先写定的，不在它的保护名单里）：已用 `git checkout -- docs/history/` 恢复，只保留新的 fix1 一页。它同时为三个早先的版本生成了页面，这三页没有保留（§十二.3）。
- README 的发布段落与 KNOWN_ISSUES 的 KI-12 表格各写错过一次（"两处缺陷都由回归抓出"；表格引用了不在证据树里的一次测量、两个不存在的文件名，并把两个循环都写成 12 次启动），在 Tag 第一次推送之后才发现。为了不让发布树带着错的说法，Tag 在 Release 创建之前移动了两次。
- Release 上传脚本第一次运行在上传地址里留下了模板（四个资产都返回 400）；它和线上核对脚本第一次运行时暴露出没有试跑过的错误（缺 import、缺常量）。它们只在工作区、不进仓库，但说明我没有先试跑。
- 私密镜像的第一次同步被拒：本地的远程跟踪引用过期了。取回镜像的头之后重做。
- 证据整理脚本最初把 11 个二进制抓包文件复制进了证据树，还有一个空的汇总文件；提交之前改成文本渲染并删掉空文件。
- 2026-12-24 夜里到 github.com 的连接多次超时或 TLS 中断：Tag 推送、站点发布（树的提交重试 3 次）、镜像取回（4 次）都重试过；每一步都以实际应答为准，失败的尝试原样留在记录里。
- 三处早先写错的地方已更正并注明原处：WP-11b 的 KI-WP11B-07 里"QEMU 不模拟 C+ 模式"；WP-11b 对 KI-14 的"预算问题"判断；本报告早期草稿里"一次没有复现的异常"。

### 15.4 需要用户决定的事

1. **启动异常的频率**：同一个 ISO 上各次循环在 0% 到 4% 之间，回归链里是 4.4%。是否为此单开一个修复包、是否因此暂缓发布，由用户决定。
2. **UDP 校验和**：软件路径是否总是计算（每个报文多一趟遍历）。
3. **`wget` 的控制台回退**：是否改成把正文读完再打印。
4. **q35 上程序不加载**：是否修 AHCI / `sda` 上的程序读取；修好之前，UEFI（q35）启动门禁只能说明横幅出现了。
5. **两条过时的源码注释**：`svc_net_sshd.c` 里 NEW-01 的 ">300 s"；`core_boot_main.c` 里 KI-11 注释的 "in every boot"（实测是 2 次带探针的启动加 2 次命中）。是否在下一个小包里改成实测的表述。
6. **`g6_test` 的 T5 与两道门禁的判定**（KI-WP11B-21）：没有介质时根是否应回到可写的 ramfs，还是测试改到存在的路径下建目录；`run_fix4_regression.py` 第 25 项检查的模式是否收紧到要求 `failed tests = 0`（收紧后当前的发布构建会是 30/31）。
7. **历史索引页与三个早先版本的历史页**（§十二.3）：引言"共 119 页"、"页面构成（118 页）"、正文"共 118 页"与列表的 122 行互相对不上，是 WP-11b 之前就有的；WP-10c-fix1、WP-10d、WP-11a 三个版本没有历史页。是否统一这些计数、是否补这三页，由用户决定。
8. **`docs/zh/root/KNOWN_ISSUES.md`**：这份中文译本停在 2026-11-26，没有之后任何一条 KI（含 WP-11b 的与本包的）。是否续译，还是删掉这份译本只留英文滚动记录的镜像，由用户决定。

---

## 十六、结论

补充整改包 **WP-11b-realtek-wired-nic-fix1** 做完了：版本 `3.0.0-WP-11b-realtek-wired-nic-fix1`、构建 642、Tag 指向 `fffb87b1a`、Release `496320128`（四个资产，服务器摘要与本地一致）、官网 / 历史页 / Docs / wiki 已发布，CI 在 Tag 指向的提交上是绿的，私密镜像已同步到公开 `fcd092b`。

- **关掉的**：KI-WP11B-11（fork 停机，根因实测）、KI-WP11B-12（tick 单位）、KI-WP11B-15（包计数）、KI-WP11B-13 / 07（栈接口 + RTL8139 C+ 在 QEMU 上动态验证 + RTL8169 家族按手册实现，真机待验）、KI-WP11B-14（全新卷上的 SSH，三处密钥生成缺陷）、KI-WP11B-17（回归抓出的端口写反）、RTL8168CP XID 表的两行互换。
- **验收数字**：60 次启动 × 60 次 fork、0 停机（链里的另一次 60 次启动有 3 次没有程序，57 次 × 60，0 停机；上一个版本的 ISO 在同一循环里 48 次启动有 1 次停机）；L1 33/33（两次）、BIOS + UEFI 双绿、64 MiB 与 4 × 16 MiB 逐字节 100%、HTTPS 8/8、SSH 5/5、dhtest 5/5；发版构建 `ALL GATES PASSED`，构建出的 ISO 与被测 ISO 逐字节相同。
- **没有做、写成"真机待验"或"没有修"的**：§十五.1 的九项，环境限制三项，KI-WP11B-21。
- **过程中出的差错**：§十五.3，包括本报告的草稿页上线过、Tag 在 Release 创建之前移动过两次。
- **等用户决定的**：§十五.4 的八条。

提交，等用户确认。
