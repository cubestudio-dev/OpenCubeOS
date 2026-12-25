# WP-11b-fix2（3.0.0-WP-11b-realtek-wired-nic-fix2）结项报告

规约：`WP-11b-realtek-wired-nic-fix2.md`（文档版本 2026-12-25，补充整改包）。被测代码提交 `8f8d3c2b1`，发行构建 **660**，ISO sha256 `8aa10745e365fbdfaf88a4f39792e8c0c1788dddd530808ae59ad8e1c44b42c5`。证据都在 `evidence/wp-11b-fix2/` 下（下文路径相对它）。第一个候选构建 659 的证据单列在 `superseded-build659/`。

## 一、结论一览

| 规约要求 | 结果 | 证据 |
|---|---|---|
| 4.2 KI-WP11B-21：系统提供 `/tmp`，门禁读真实结论 | 完成。`fs_root_mount_tmp()` 每次启动由启动流程调用；电池与全量门禁按严格结论判定。重判 fix1 发行日志：电池 26/33、全量 30/34 | `gates/regrade-fix1-release-deep-build642.txt`、`gates/` |
| 4.3 启动无程序：≥200 次连续启动，无程序 0 次 | 发行 ISO：连续启动 200 次，无程序 0 次、非正常 0 次；另在 8 个并行循环下 200 次，0 次。串口日志全部保留 | `boot/acceptance-200boots-sequential/`、`boot/acceptance-200boots-parallel/` |
| 4.3 的根因（两个） | 等待在复位完成之前放弃（限速注入 4/4 复现）；模拟器丢弃选盘写入（QEMU 寄存器跟踪 + 通知延迟注入：候选构建 8 档里 8 档 NO-MEDIUM，发行 ISO 全部正常） | `boot/boot-throttle-*-census.txt`、`boot/injection/` |
| 4.4 q35 L1 启动 + UEFI 门禁补强 | q35 上 L1 电池 33/33；四轨严格矩阵全绿；`tools/boot_l1_gate.py` 验证 L1 程序运行，对 fix1 ISO 判 FAIL（反向验证） | `release-chain/l1-strict-battery-q35.log.txt`、`release-chain/strict-four-track.log.txt`、`gates/boot-gate-negative-fix1-iso-q35.txt` |
| 4.5 UDP 校验和、wget 正文、其余 §十五 项 | UDP 双向校验和（线上 12/12 有效）；wget 回退打印全文 17943/17943；ARP 计数、TCP 丢包恢复 / SYN 重发 / 被拒绝连接均已修 | `release-chain/udp-frames.txt`、`release-chain/wget-fallback-rtl8139.verdict.txt`、`tcp/`、`release-chain/` |
| 4.6 三项环境限制正式记录 | 三项各 3 条路径尝试 + 源码合规证明（0 条 MISSING）+ 真机待验，写入 KNOWN_ISSUES.md | `env-limit/`、`superseded-build659/README.md` |
| 4.7 占位内容门禁；CI 粒度；Tag | 发行构建与站点发布前各一道门禁（反向自测 + 正向运行）；每条推送命令只含一个提交：建立 Release 时共 11 个提交，10 个有自己的 run 且全部通过，1 个没有 run、且无法证明是单独到达的（§九）；Tag 只打一次、未移动 | `placeholder-gate/`、`release/ci-granularity.txt`、`release/release-push.log.txt` |
| 4.8 四组件 0 error 0 warning | 四个目标逐个实测，每个 make exit 0、error 0、warning 0（§10.0） | `release-chain/four-component-summary.txt`、`release-chain/four-component-*.log.txt` |
| 4.8 回归、严格矩阵、dhtest | 电池 33/33 ×3；全量门禁 35/35 ×2；BIOS + UEFI × pc + q35 全绿；dhtest 5/5 | `release-chain/summary.txt`、`release-chain/l1-strict-battery-*.log.txt`、`release-chain/strict-four-track.log.txt` |
| 4.8 吞吐 | 64 MiB 单流与 4 × 16 MiB，逐字节校验 100% | `release-chain/thru-single-64mib-rtl8139.log.txt`、`release-chain/thru-4x16mib-rtl8139.log.txt` |
| 4.8 协议联合 | ARP / DHCP / DNS / ICMP / UDP / TCP / HTTP 通过；HTTPS 8/8；SSH 5/5 | `release-chain/` |
| 4.8 发版闭环 | Release 497265711（四个资产与本地摘要一致）、gh-pages 下载件、站点发布、历史深度页、Docs 侧栏：完成。wiki、线上核对、私密镜像同步在本报告提交之后执行，结论见交付说明；记录的所在见 §11.4 | `release/` |
| 4.8 本地化扫描 | Token 明文 0 命中、私密镜像名 0、手册文件名 0、规约原文 0 行；Token 只输出 last4 | `release/release-content-scan.txt`、`release/release-names-scan.txt` |

**没有达成的、需要用户决定的**：见 §十五。

## 二、源码改动清单与提交

相对 fix1 之后的基线 `3043a0776`：被测代码提交 `8f8d3c2b1` 为止共九个提交，源码范围 `git diff --stat 3043a0776 8f8d3c2b1` 是 **33 个文件，+2985 / −504 行**（`ocos/` 22、`tools/` 8、`etc/i18n/` 2、`Makefile` 1）。每条推送命令只含一个提交；到 Release 建立时共 11 个提交，其中 10 个有自己的 CI run，1 个没有、且无法证明是单独到达的（§九）。

| 提交 | 内容 |
|---|---|
| `bdfc0b1a4` | fix2 改动涉及的 L0 字符串（en / zh），重新生成 `core_lib_i18n_data.c` |
| `771d1d88a` | 页表归属按帧比较；进程槽位不复用“已死未被等待”的子进程（KI-WP11B-27、KI-WP11B-22） |
| `bdb478e35` | `wget` 打印全文；TCP 丢包恢复、SYN 重发、被拒绝的连接；UDP 校验和；ARP 计数（KI-WP11B-20、KI-WP11B-13、KI-WP11B-18、KI-WP11B-15） |
| `f2138f589` | 启动无程序（第一根因）、Q35 无程序、`/tmp`（KI-WP11B-13 第 3 项、KI-WP11B-19、KI-WP11B-21） |
| `ee1b35649` | 六个 L1 测试按它们本来的意图断言（KI-WP11B-21） |
| `96b998da5` | 读真实结论的门禁工具（`tools/l1_regression_ush.py`、`tools/run_fix4_regression.py`、`tools/boot_l1_gate.py`、`tools/test_strict.sh`）；没有以它为头的 CI run（§九） |
| `b4525904c` | 发布前占位内容门禁（`tools/check_placeholders.py`、`tools/placeholder_allow.txt`，接入 `tools/build_release.sh` 与 `tools/publish_site.py`） |
| `17b9f7c42` | 版本推进到 3.0.0-WP-11b-realtek-wired-nic-fix2（第一个候选构建 659） |
| `8f8d3c2b1` | 选盘写入读回确认（启动无程序的第二个根因）；**被测代码提交，发行构建 660 由它构建** |
| `dfdad0e69` | 证据 853 个文件、KNOWN_ISSUES 条目、README ×2、INTERFACES、站点数据；**Tag 指向这个提交** |
| `7f9dfe11c` | 站点资产数据（从 Tag 切出的源码包的摘要）、`release/cut-from-tag.log.txt` |

`8f8d3c2b1` 之后的提交只含文档、KNOWN_ISSUES、证据与站点数据（编译路径的 diff 为空）；Tag 指向其中一个（`dfdad0e69`），其源码目录与 `8f8d3c2b1` 逐字节相同（`release/version-consistency.txt` 第 7 项）。本报告与历史深度页是下一个提交。核心源码（`/tmp` 机制、门禁判定、两处启动修复、UDP 校验和、`wget`、环境限制记录、发布脚本加固）全部由本会话亲自修改，没有交给子代理。

## 三、KI-WP11B-21：`/tmp` 与门禁判定；历史结论更正

**临时目录机制（扩展接口）。** `fs_root_mount_tmp()`（声明在 `ocos/services/fs/interface/svc_fs_root.h`）由启动流程在根挂载之后立刻调用：可写根上已有的 `/tmp` 直接使用，没有就创建；只读根（iso9660）上在 `/tmp` 挂一个空的 ramfs——经普通的 `fs_vfs_mount()` 路径，挂载表里有真实条目。来源由 `fs_root_tmp_kind()` 报告。没有改测试去绕过它：`g6_test` 的 T5 现在真的建得出目录并跑到检查，打印 `failed tests = 0` 与 `g6_test: PASS`。

**门禁判定（扩展接口）。** L1 电池 `tools/l1_regression_ush.py`：33 行严格期望表——必须出现程序自己的最终结论行、禁止它的失败词、数出它应当产生的 kill 行；提示符不回来按失败。全量门禁 `tools/run_fix4_regression.py`：每项是一对（必须出现, 不得出现），共 35 项。两者都能用 `--grade-log` 重判一份已有日志。启动门禁 `tools/boot_l1_gate.py` 验证 `ush>` 可达、一个 L1 程序跑到结论、根介质已挂载、`uname` 报出本版本。

**历史结论更正：构建 605–642 的“回归绿”在 KI-WP11B-21 项上失真。** 用收紧后的工具重判已提交的 fix1 发行日志（只重判，不改日志）：

- L1 电池：`evidence/wp-11b-fix1/regression/l1-regression-33of33.log.txt` 与 `…-rtl8139.log.txt` 重判均为 **26 / 33**（`gates/regrade-fix1-release-battery-e1000-build642.txt`、`gates/regrade-fix1-release-battery-rtl8139log-build642.txt`）。不通过的 7 个：`mmap_multi`、`mprotect_test`、`pf_test`、`fdref_test`、`g6_oom`、`g6_test`（T5）、`stackovf`。
- 全量门禁：`evidence/wp-11b-fix1/release/release-deep-regression-build642.log.txt` 重判为 **30 / 34**（`gates/regrade-fix1-release-deep-build642.txt`）。不通过的 4 项：没有可写的 `/tmp`、没有 UDP 自检行、`mmap_multi`、`g6_test`。
- 这两份电池日志是同一次运行：fix1 的“`rtl8139` 上 33/33”跑在 QEMU 默认的 e1000 上（KI-WP11B-26）。

所以 fix1 报告与 Release 正文里的“L1 regression 33/33”只对电池当时判定的内容负责，不能理解为这些程序都通过。这是对这一条历史结论的更正；fix1 其余各项实测不在此列。

**六个测试的修正**（结论与实际所跑不符，都是测试自身的缺陷，期望结果没有放宽）：`g6_oom`、`pf_test`、`stackovf`、`mmap_multi`、`mprotect_test`、`fdref_test`——各自的缺陷与改法见 KNOWN_ISSUES.md 的 KI-WP11B-21。

**收紧后的真实结果（构建 660）。** L1 电池 33/33（e1000、q35、rtl8139 各一次，日志第一行写明网卡模型）；全量门禁 35/35（e1000、rtl8139 各一次）。门禁不是只会变绿：同一条工具在重判 fix1 日志时给出 26/33 与 30/34，对 fix1 的 ISO 给出启动门禁 FAIL。

## 四、启动无程序（KI-WP11B-13 第 3 项）：两个根因

### 4.1 第一个根因：等待在复位完成之前放弃

fix1 的循环在宿主机负载下 2–4% 的启动没有块设备或 `L1 apps: 0 program(s)`。IDE / ATAPI 的状态等待只按迭代次数或 100 ms 预算封顶，而 QEMU 在 bottom half 里执行软件复位。故障注入（把 ISO 的介质限速到 60 次读/秒）：fix1 发行 ISO 4 次启动 4 次没有程序，带修复的构建 4 / 4 正常（`boot/boot-throttle-A-old-census.txt`、`boot/boot-throttle-B-fixed-census.txt`）。修复：所有 IDE 等待共用 2 s 墙钟预算，空槽位立即返回，复位未完成的探测重试 3 次，L1 目录列表读不出时整个扫描重试 3 次。

### 4.2 第二个根因：模拟器丢弃了选盘写入（验收时抓到）

第一个候选发行构建（659）在安静主机上单循环连续启动 200 次，**第 54 次以 `root: NO MEDIUM` 启动**，日志里没有任何 IDE 报错行（保留下来的记录：`boot/acceptance-200boots-sequential-build659.stdout-tail.txt`——普查文件与 200 份串口日志当时放在工作区之外的临时目录，被沙箱清掉，第 54 次启动自己的串口日志已经不在；见 §十五）。

用 QEMU 自带的 IDE 寄存器跟踪（`-d trace:ide_*`）看到的机制：软件复位由模拟器主循环的 bottom half 执行，而控制寄存器写入会同步地把通道上两个单元都置成 BSY；任务文件寄存器写入——选盘寄存器是其中之一——在活动单元带 BSY 或 DRQ 期间被直接丢弃（QEMU 10.0.13 `hw/ide/core.c`：`ide_ctrl_write`、`ide_ioport_write`）。探测空槽位的从盘时状态读回 0、立即返回，从盘仍是选中的单元；紧接着对主盘的选盘写入被丢弃，探测读到的是空单元自己的寄存器值——不是 ATAPI 签名，判定“没有 ATAPI 设备”，没有任何块设备注册。两次探测之间只有 90–250 µs。

**故障注入复现**（`boot/injection/README.md`）：`evn_delay.c` 以 LD_PRELOAD 进 QEMU，把主循环的 eventfd 通知延后转发，vCPU 不受影响。通知延后 1.5 ms–300 ms 共 8 档：候选构建 659 的 ISO **8 档全部启动为 NO-MEDIUM**，不注入时正常；发行 ISO（660）在 0 与同样 8 档**全部正常**、0 条重试输出（`boot/injection/build659-matrix.txt`、`boot/injection/release-matrix.txt`）。跟踪节选：`boot/injection/trace-build659-3000us.txt`（从盘探测的复位之后、主盘选盘写入之前没有 bottom half 的复位）、`boot/injection/trace-release-300000us.txt`（选盘写入读回 0xF0，写入并读回 29 次直到复位之后读回 0xE0）。

**修复**（`8f8d3c2b1`）：`driver_block_ata_select()` 在选盘写入后读回确认（预算 20 ms）；读回为 0、或读回全 1 且状态口也全 1 的通道立即返回；ATAPI 注册一遍找不到驱动器且本遍有选盘未获确认时整遍重试（最多 3 遍）。没有光驱的机器不多花时间：q35 的介质在 AHCI 上，ATAPI 注册一遍即结束，ATA 驱动那一行相对“启动链 2/4”的时间在候选构建上是 23–29 ms、本构建 23–25 ms（各 3 次启动），没有重试行（`boot/q35-ata-timing/summary.txt`）。

### 4.3 验收（发行 ISO，构建 660）

单循环连续启动 200 次（安静宿主机，每次约 12.8 s，18:28–19:11 共 2593 s，发行 ISO sha256 `8aa10745…`）：没有程序的启动 0 次、非正常的启动 0 次。另以 8 个并行循环、每循环 25 次压满宿主机再启动 200 次：同样 0 次。这 400 份串口日志每一份都带本版本的横幅（build 660）与 `L1 apps: 316 program(s)`，根介质都是 `cd0` 上的 iso9660，没有 panic 文本，没有一份需要目录扫描重试或选盘重试（0 条 `atapi:` 行）。全部保留在 `boot/acceptance-200boots-sequential/`（`census.txt` + 200 份）与 `boot/acceptance-200boots-parallel/`。

### 4.4 没有声称的事

- 注入制造的是“复位悬而未决”这个状态；真实宿主机把它制造出来的频率没有测量（候选构建的 200 次里看到 1 次）。
- 选盘读回确认针对的是 QEMU 10.0.13 里看到的行为，**没有在真机上跑过**。真实驱动器不在复位到一半时丢弃寄存器写入；一个不回显选盘寄存器的设备没有被见过，那样的设备每次探测多等 20 ms 预算后照旧继续判定，不会被丢掉。

## 五、q35 无 L1 程序（KI-WP11B-19）与 UEFI 门禁补强

两处缺陷都在 `drv_storage_ahci.c`，各自单独就能让程序起不来：

1. ATAPI 读不支持“不是整块数目的 512 字节扇区窗口”。光盘上每一个 ELF（例如 `echo`，1288 字节）被按窗口请求，读函数直接返回 -1（`read rc total req 4294967295 0 1288`，随后 `ush: command not found: echo`——`q35/q35-probe-3.log.txt`、`q35-probe-4.log.txt`）。现在首尾的部分块经反弹缓冲。
2. 命令后的等待只看中断标志，而系统调用带 IF=0，在进程里永远等不到（调试行 `IF=0 ticks 0`，`q35/q35-probe-8.log.txt`）；只修第 1 处之后命令一个字节都不输出（`q35/q35-probe-5-ahci-fix.log.txt`）。等待现在同时轮询命令槽，以 TSC 墙钟为上限。

构建 660 上：`-M q35` 的 L1 电池 33/33（`release-chain/l1-strict-battery-q35.log.txt`）；四轨严格矩阵 BIOS + UEFI × pc + q35 全绿，每轨要求 `hello` 跑到结论行、`uname` 报出本版本（`release-chain/strict-four-track.log.txt`）。门禁补强的反向验证：`tools/boot_l1_gate.py` 对 fix1 发行 ISO 在 q35 / UEFI 轨上于 `hello` 与 `uname` 两项判 FAIL，退出码 1（`gates/boot-gate-negative-fix1-iso-q35.txt`）。探测记录来自未提交的调试构建（横幅写 fix1 build 651）。

## 六、UDP 校验和、`wget` 正文及其余 §十五 项

| 项 | 结果 | 证据 |
|---|---|---|
| UDP 校验和（KI-WP11B-18） | `net_udp_send()` 对每个 IPv4 数据报计算 RFC 768 校验和，接收端验证；启动自检 14/14。线上（rtl8139，DHCP + DNS 抓包）：客户机发出 12 个帧，有效 12、为 0 的 0、错误 0，其中奇数长度 4 个；对端发来 12 个，有效 12 | `release-chain/udp-frames.txt`、`release-chain/udp-guest.pcap.txt` |
| `wget` 回退正文（KI-WP11B-20） | 两层原因：回退路径只打印首段；L1 文本桥把输出截在 4096 字节。构建 660 上回退路径打印 `17943 of 17943`，与页面逐字节相同；存盘路径 `Saved 17943 bytes to /tmp/index.html` | `release-chain/wget-fallback-rtl8139.verdict.txt` |
| ARP 请求计数（KI-WP11B-15） | 协议联测后 `ARP requests: 2  replies: 2` | `release-chain/proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt` |
| TCP 丢包恢复（KI-WP11B-13 第 2 项） | 对端丢 7 个数据段：对端重传 7 次，1 MiB 逐字节校验 PASS | `release-chain/tcp-loss-guest.log.txt`、`tcp-loss-peer.log.txt` |
| SYN 重发（第 2 项） | 对端丢第 1 个 SYN：第 2 个 SYN 被应答，传输 PASS（修复前连接失败：`tcp/guest-syn-old.log.txt`） | `release-chain/tcp-syn-drop-guest.log.txt`、`tcp/summary.txt` |
| 被拒绝的连接（第 4 项） | `net_tcp_connect()` 在 SYN-SENT 收到 RST 立即返回 -1：约 3.3 s → 约 0.15 s | `tcp/refused-connect-before-build10.log.txt`、`tcp/refused-connect-after-build16.log.txt` |
| 范围外、未修 | KI-WP11B-23（fork 不继承 mmap 区域表）、KI-WP11B-24（系统调用带 IF=0，只在找到它的地方处理）、KI-WP11B-28（`sshd` 一次未监听，未复现） | KNOWN_ISSUES.md |

## 七、收紧门禁抓到的内核缺陷

- **KI-WP11B-27**：同一次启动里第二次 `g6_oom` 必然内核崩溃——地址空间销毁按整值比较页目录项，硬件置起的 Accessed 位让内核正在用的页表看起来是进程私有的，帧被交还 PMM（`kernel/g6oom-second-run-panic.log.txt`、`kernel/dbg-split3-trace.log.txt`）。`PDE_SAME_FRAME` 只比较帧地址与大页位。验证：同一启动里 `g6_oom` 连跑 10 次 PASS、0 次 panic（`kernel/g6oom-x10-after-fix-build60.log.txt`）。
- **KI-WP11B-22**：已死但未被等待的子进程被下一个进程覆盖，父进程的 `wait4(pid)` 返回 -1（`pf_test` 4 次里 3 次）。`user_process_alloc_slot()` 成为唯一的选槽规则。
- **KI-WP11B-25**：`ahci_stress` 以“中断计数是否增加”判定路由，而进程里的中断计数不会增加；改为如实报告轮询完成数。
- **KI-WP11B-26**：fix1 的“rtl8139 上 L1 33/33”跑在 e1000 上（§三）。

## 八、环境限制正式记录（规约 4.6）

| 项 | 路径 1：设备参数 | 路径 2：总线配置 | 路径 3：测试方法 | 结论 |
|---|---|---|---|---|
| MSI / MSI-X | 这个 QEMU 认识的 Realtek 模型只有 `rtl8139`（`-device help` 原样输出，`env-limit/qemu-device-probe.txt`）；RTL8169/8168/8125/8126/810x 逐个报未知设备 | `rtl8139` 模型报 `msi=not capable`（`env-limit/rtl8139-model-lines.txt`）；8139 芯片本身没有 MSI 能力 | 以 `igb`（Intel，QEMU 唯一带 MSI-X 的多队列模型）跑 `igb_test`：通用的 MSI-X / 队列框架在它上面可运行（`env-limit/igb-model-boot.log.txt`），RTL 的寄存器它碰不到 | 源码级核对；真机待验 |
| 多队列 / RSS | 同上 | 同上：单队列芯片，没有多队列数据通路可跑 | `OC_NETDEV=igb`：`queues rx=4 tx=4`、`rss=on`，`igb_test` PASS（`env-limit/igb-model-queues.txt`） | 同上 |
| RTL8169 / 8168 / 8125 / 8126 / 810x 代际 | 同上 | q35 + `pci-testdev`：无人绑定，家族命令均 `not present`（`env-limit/q35-pci-testdev-boot.log.txt`） | 机械的源码核对 `fix2_compliance_check.py` 在发行树 `8f8d3c2b1` 上重跑：48 条，`MISSING anchors: 0`（`env-limit/source-compliance-check.txt`） | 同上 |

三项的尝试在发行 ISO 上重测；A 级依据只有手册的行号，不复制手册文字；B 级（Linux 主线 / 厂商源码）只取寄存器级事实，不复制代码。全部写入 KNOWN_ISSUES.md 的 KI-WP11B-06。

## 九、占位内容门禁、CI 触发粒度、Tag（规约 4.7）

**占位内容门禁。** `tools/check_placeholders.py`：句子级扫描（TODO、FIXME、TBD、DRAFT、`（待定）`、草稿标记等），范围是核心文档集加 `--since <上一个 Tag>` 的改动。它接在两处：`tools/build_release.sh` 的第 6 步（站点构建之前，命中即退出 1）和 `tools/publish_site.py` 的上传之前（对将要发布的页面）。证据：反向自测——带标记的样本被判出、不含标记的发行文档 PASS（`placeholder-gate/selftest-negative.txt`、`placeholder-gate/positive-release-documents.txt`）；发行构建的日志里是 `placeholder check: PASS - no marker in 314 file(s) (3 sentence(s) exempt by placeholder_allow.txt)`（3 条豁免是 fix1 报告里引用的“草稿页”字样，列在 `tools/placeholder_allow.txt`；本报告自己的三句也登记在那里——它们说的是门禁扫描什么、并引用被豁免的句子，每次运行都会被报告出来）。

**门禁在发布流程里真实拦过一次。** 本报告页面上线之前的那次发布：`tools/publish_site.py` 对将要上传的页面运行门禁，判 FAIL（1242 个页面里 1 行），拒绝发布——一个字节都没有上传（`release/release-ghpages-publish-refused.txt`）。被判出的那一行就是本报告里描述门禁扫描范围的那句话：那个带括号的中文标记在 Markdown 里带着代码括号，渲染成 HTML 之后括号没了，与豁免条目对不上。这是豁免条目写得比句子窄，不是占位内容；把那一条改成同时匹配源文件与渲染后的写法（反引号可有可无）之后，门禁对 1247 个页面 PASS（8 条豁免），发布才重新进行。

**CI 触发粒度。** 基线 `3043a0776` 之后到建立 Release 时共 11 个提交（收尾提交在后面，最终数字见 `release/ci-granularity.txt`）。每条推送命令只推一个提交（`git push <sha>:refs/heads/main`），上一次返回之后才开始下一条。两点如实说明：

1. 推送之间**没有**做到每次间隔 60 s：前五次推送相隔 5–10 s，`96b998da5` 之后的两次相隔 4 s，只有后来的几次相隔几分钟到几小时（中间是工作）。平台对每一次推送各建了一个 run，“只有队头有 run”的情形没有在这些提交上出现——这是查询到的结果，不是设计出来的结果。
2. `96b998da5`（只改门禁工具脚本，没有任何 CI 步骤运行的文件）**没有以它为头的 run**；本地的远端跟踪引用记录（`git reflog show origin/main`）里也没有它的条目，而一次经具名远端成功返回的推送会留下条目。那次推送的输出没有保存，当时记下的“返回 0、约五分钟”与没有条目对不上。所以它是否单独到达远端**无法证明**；如果它是随下一次推送一起到的，那就是一次推了两个提交、只有队头有 run——正是 4.7 要避免的情形。它的文件在下一个 run（`b4525904c`，success）的树里和之后每一个绿的 run 里。

以上两列（API 的 run、reflog 的条目）并排在 `release/ci-granularity.txt` 里，由脚本从 API 与 git 生成；每个 run 另有 `release/release-ci-run-<id>.txt`。队头 run 覆盖最终提交：每个收尾提交推送后都记录它自己的 run，记录随下一个提交入库，最后一个提交的 run 记录在交付目录里（§11.4）。

Release 正文里原先写的是“`96b998da5` 那次推送平台没有建 run——这是平台的行为”，与上面的事实不符；发现后改正了 Release 正文（只改正文，资产与 Tag 不动；记录在 `release/release-body-patch-497265711.txt`），发行说明的同一句一并改正。另有一次推送失败：`8f8d3c2b1` 的第一次推送被对端重置（`Recv failure: Connection reset by peer`，git rc=128，没有任何东西到达远端，没有条目），同一个提交约四分钟后重推成功并得到 run。报告提交 `cc7b8cf5a` 的第一次推送连接 github.com 超时（131 s，git rc=128，没有任何东西到达远端，没有条目），约一分钟后重推成功。

**Tag。** `v3.0.0-WP-11b-realtek-wired-nic-fix2` 只创建一次：附注标签对象 `386424bdc827706e2828213fd5e332b0e882c5f0`，指向 `dfdad0e69`（文档、证据与站点数据的提交），标签对象创建于 2026-12-25T11:36:03Z，在 `dfdad0e69` 推送（11:35:51Z）之后、Release 创建（11:43:02Z）之前推送，输出是 `* [new tag]`（`release/release-push.log.txt` 的 tag 一段）；API 读回的远端对象与本地相同。Release 创建之后没有移动过，之前也不存在同名的 Tag 或 Release——这个版本是第一次切出，没有需要覆盖的旧 Tag / Release；候选构建 659 没有 Tag、没有 Release，不残留。`git diff --stat 8f8d3c2b1..dfdad0e69 -- ocos ocbl ocire ocse tools tests include Makefile` 为空：Tag 的树与被测代码提交在所有编译路径上逐字节相同（`release/version-consistency.txt` 第 7 项）。Tag 之后的提交（含本报告）不改 Tag。

## 十、全量回归与协议联测（构建 660）

### 10.0 四组件编译（逐组件实测）

`make all` 之外，四个组件各自的目标单独实测（先删产物、强制重链接再数）：提交 `8f8d3c2b1` 的树，2026-12-25 19:23（UTC+8），每个 make 的 exit 码与 `error:` / `warning:` 行数由脚本从日志里数出来（`release-chain/four-component-summary.txt`）。

| 目标 | 组件 | exit | error | warning | 日志 |
|---|---|---|---|---|---|
| `make all` | 全流水线（用户程序 → 内核 → OCBL ISO → 源码包 → OTA 包） | 0 | 0 | 0 | `release-chain/four-component-all.log.txt`（756 行） |
| `make ocbl-bios` | OCBL | 0 | 0 | 0 | `release-chain/four-component-ocbl-bios.log.txt`（18 行） |
| `make ocse-elf` | OCSE | 0 | 0 | 0 | `release-chain/four-component-ocse-elf.log.txt`（105 行） |
| `make ocire-kernel` | OCIRE / 内核 | 0 | 0 | 0 | `release-chain/four-component-ocire-kernel.log.txt`（8 行） |

构建号：这次 `make all` 在 `8f8d3c2b1` 上得出构建 660，与发行构建相同。

### 10.1 逐项（`release-chain/summary.txt`）

| 步骤 | 结果 |
|---|---|
| L1 电池（严格判定） | pc 33/33、q35 33/33、rtl8139 33/33 |
| 严格矩阵 | `ALL FOUR TRACKS GREEN`（pc + q35，BIOS + UEFI），每轨跑了一个 L1 程序 |
| 全量门禁（严格） | e1000 35/35、rtl8139 35/35 |
| 协议联测 | DHCP / ARP / DNS / ICMP / HTTP 通过；`ARP requests: 2 replies: 2` |
| UDP | 线上 12/12（双向）有效 |
| `wget` 回退 | 17943 / 17943，PASS |
| 吞吐 | 单流 64 MiB：`byte verification 100% PASS`，对端 1 流完整；4 × 16 MiB：PASS，对端 4 流完整 |
| HTTPS E2E | 8/8（含自签链默认被拒、截断被及时检出） |
| SSH E2E（全新配置卷） | `[g11a] ALL PASS`（5 项）；主机密钥生成 19360 ms |
| dhtest | 5/5 |
| TCP | SYN 丢弃 1 次、应答 1 次，传输 PASS；丢 7 段，对端重传 7 次，传输 PASS |

### 10.2 吞吐原样输出（rtl8139 模型，QEMU TCG）

单流（`thru-single-64mib-rtl8139.log.txt`）：

```
nic_thru: stream 0 seed=4660 rx=67108864 want=67108864 corrupt=0 PASS
nic_thru: rtc_sec=5 elapsed_ms=5000 tsc_hz_derived=3013006952 (rtc-anchored)
nic_thru: rate_mib_per_s=12.800 (measured over the whole transfer)
nic_thru: note: QEMU TCG is far slower than hardware; the rate above is the real achieved rate, not a target.
nic_thru: byte verification 100% PASS
```

四流（`thru-4x16mib-rtl8139.log.txt`）：四条流各 `rx=16777216 want=16777216 corrupt=0 PASS`，合计 67108864 字节，`byte verification 100% PASS`。速率是 TCG 模拟下的实测值，不代表硬件。

### 10.3 启动验收

见 §四。

## 十一、发版闭环

本节只写报告提交之前已经发生的事；之后才能做的步骤见 §11.4。

### 11.1 Release

`v3.0.0-WP-11b-realtek-wired-nic-fix2` 的 Release：id **497265711**，名称 `Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix2 (build 660)`，2026-12-25T11:43:02Z 创建，非草稿。四个资产，服务端 sha256 与本地 `dist/` 的文件逐一相同（`release/release-assets-upload.txt` 四行 MATCHES-LOCAL；API 转储 `release/release-gh-release-497265711.json.txt`）：

| 资产 | 字节 | sha256 |
|---|---|---|
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix2.iso` | 10330112 | `8aa10745e365fbdfaf88a4f39792e8c0c1788dddd530808ae59ad8e1c44b42c5` |
| `ocse-3.0.0-WP-11b-realtek-wired-nic-fix2.iso` | 5324800 | `c18bc9131bbc5a10ccd771e97244d43ed326c3067cb904b6bc2f6f8e06e4f728` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix2-update.tar.gz` | 1220971 | `a9c7fc9162ac6c99b80fbeb6bb4cddd81c46dc6479fc4bc258af01d8e45414fe` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix2-src.zip` | 17683052 | `2d88d26e4a5cc345fa23cdba6f4148a51ad4b70ab50f870dca171c4c82a3a74b` |

源码包从 Tag 切出（`release/cut-from-tag.log.txt`）。Release 正文在创建后改正过三处（CI 一段；注入计数“8 档里 7 档”应为 8 档全部，英文正文与中文摘要各一句），都是只改正文，资产与 Tag 不动（`release/release-body-patch-497265711.txt`）。

### 11.2 官网下载件与站点

四个资产以 blob 传到 gh-pages 的 `downloads/`（`release/release-ghpages-downloads.txt`：gh-pages 头 `05b77971121e -> 7e7498d050f8d82cdaae2489c4c7ada485751e96`）。站点数据（`website/assets/site-data.js`、`update.json`、`update-v2.json` 与 `public/` 副本）带着同一组摘要与构建号 660，提交 `7f9dfe11c`。站点构建 `website/build.sh` 46.78 s（`release/release-site-build.txt`）。发布用 `tools/publish_site.py`，不带 `--prune-stale`（与 fix1 相同）：上传之前占位内容门禁 PASS（1240 个文件，5 条豁免，豁免项是 coding-style 页的 TODO 示例与 fix1 报告里引用的“草稿页”字样）；按 blob 哈希与线上树比对后上传 1252 个文件 244.5 MB，0 个删除；gh-pages 头 `7e7498d050 -> 7523830d7aa477579c01ed6d5ffe277a46ed8e6a`（`release/release-ghpages-publish.txt`）。

### 11.3 历史深度页与 Docs 侧栏

`docs/history/3-0-0-wp-11b-realtek-wired-nic-fix2.md` 由 `tools/gen_history_docs.py` 从改正后的 Release body 逐字生成（标题降一级，不改一字；同一生成器对 fix1 页面的输出与已提交的页面逐字节相同，以此确认机制一致）。`docs/history/index.md` 的版本表增一行、标题改为 `All 123 versions`（表行数 123），CURRENT 行指向本版本；Docs 侧栏（`website/docs-src/.vitepress/config.mts`）的 CURRENT 指向本页，fix1 的页列在其下。占位内容门禁对新页 PASS。

### 11.4 报告提交之后才能做的收尾（线上核对、wiki、私密镜像、CI 记录）

这几步只能在本报告提交之后做：线上要核对的是含本报告的站点，镜像要镜像的是含收尾记录的最终提交。所以本报告里**没有它们的结果**。它们的记录分两处：

- 随收尾提交入库（站点发布之后只提交证据文件不需要再发布站点——站点不含 `evidence/`）：最终站点构建与发布 `release/release-site-build-final.txt`、`release/release-ghpages-publish-final.txt`；线上核对（只读一遍：四个下载件与 `dist/` 逐字节相同——ISO 回环一致、站点数据文件与本地相同、带版本的页面 HTTP 200、Release 的资产摘要）`release/release-online-check.txt`；wiki 同步（`tools/sync_wiki.sh`）`release/release-wiki-sync.txt`；CI run 记录 `release/release-ci-run-<id>.txt` 与最终的 `release/ci-granularity.txt`；中间几次站点发布与核对的记录带 `-report`、`-mirrors` 后缀，Pages 的部署记录在 `release/release-ghpages-deployments.txt`；
- 只在交付目录 `/home/z/projects/OpenCubeOS/download/WP-11b-fix2/closing-records/`：最后一个提交自己的 CI run（它的记录入库需要再一个提交）与私密镜像同步（它是最后一步，镜像之后再提交会让镜像再次落后）。

结论在交付说明里。

### 11.5 文档镜像没有随文档重新生成（线上核对时发现）

`docs/root/KNOWN_ISSUES.md`、`README.md`、`INTERFACES.md` 是根目录文档的生成镜像（`tools/gen_api_docs.py --pages --md`），站点的 Docs 页读的是镜像。本包的文档提交更新了根文件，镜像没有重新生成（`make api-docs` 只生成数据，不带 `--pages`）：第一次线上核对时，站点的 Known issues 页没有任何 KI-WP11B-22…28 条目，README 页仍把 fix1 写成当前版本。已重新生成（提交 `6e84d01cd`；顺带更正了 INTERFACES.md 与 `docs/data/stats.json` 的源码行数 208,723 → 208,729——`8f8d3c2b1` 的驱动修复加的六行），站点重新发布。记在 KNOWN_ISSUES.md 的 KI-WP11B-29。发行流程本身不生成镜像，是否加进去由用户决定（§15.4）。

## 十二、本地化：手册、Token、规约

**规约。** 只保存在本地：`/home/z/my-project/download/wp/WP-11b-realtek-wired-nic-fix2.md`（mode 600，15343 字节，sha256 `2cd8df565d719129b851a153fb280c2a190e08856c406ec1b6b1ff559f82702e`，写本报告时复核相同）与工作区未跟踪目录 `/home/z/projects/OpenCubeOS/work/wp/`（同一摘要）。它不入库、不推送：规约里 60 字符以上的 28 行在公开文本（KNOWN_ISSUES、README ×2、e2e 文档 ×2、结项报告、发行说明、`history-data.js`、`evidence/wp-11b-fix2/**`）里逐字命中 0（`release/release-names-scan.txt`）。

**手册。** `/home/z/my-project/download/manuals` 下 24 个文件，全部 mode 600；仓库跟踪文件、证据、报告与站点构建产物里与手册文件同名的文件 0 个。手册只以行号被引用为 A 级依据，手册文字没有被复制进任何文件。

**Token。** 四个文件，只以 last4 称呼：`W0F4`（公开仓推送、Release、gh-pages）、`nWFk`（私密镜像）、`JGAL`（已过期，本包未用）、`FyqA`（本包未用）。明文在跟踪文件 + 证据 + 报告与站点构建产物里命中 0，私密镜像名 0（文件数见 `release/release-content-scan.txt`）。本报告写就后两份扫描重跑一次，随本报告提交。没有生成任何新 Token；Token 只出现在请求头里，输出只带 last4。与 Token 有关的差错见 §15.3。

## 十三、证据索引

| 目录 / 文件 | 内容 |
|---|---|
| `release-release-build-8f8d3c2b1.log.txt` | 发行构建的完整日志（`tools/build_release.sh --deep`）；在本目录顶层 |
| `release-chain/four-component-*.log.txt`、`release-chain/four-component-summary.txt` | 四组件逐组件编译证明 |
| `release/version-consistency.txt` | 版本四处一致与构建号推导 |
| `release-chain/` | 回归与协议链的全部日志（`summary.txt` 是批次的汇总） |
| `boot/acceptance-200boots-{sequential,parallel}/` | 启动验收的普查文件与全部串口日志 |
| `boot/boot-throttle-*`、`boot-stress-control-*`、`boot-repro-1-*` | 第一个根因的故障注入与对照 |
| `boot/injection/` | 第二个根因的注入矩阵、跟踪节选、工具源码与说明 |
| `boot/acceptance-200boots-sequential-build659.stdout-tail.txt` | 候选构建那次验收留下的记录 |
| `superseded-build659/` | 第一个候选构建（659）的证据与说明 |
| `gates/` | fix1 日志的重判；fix1 ISO 的启动门禁反向验证 |
| `q35/` | q35 探测 1–8（调试构建） |
| `kernel/` | KI-WP11B-27 的 panic、跟踪与修复后 10 次运行 |
| `tcp/`、`udp/`、`wget/`、`ssh/` | 中间构建上的逐项对照 |
| `env-limit/` | 三项环境限制的重测与源码合规检查 |
| `placeholder-gate/` | 占位内容门禁的反向自测与正向运行 |
| `release/ci-granularity.txt`、`release/release-ci-run-*.txt` | CI 触发粒度（API 的 run 与 reflog 的条目并排）与各 run 的记录 |
| `release/release-content-scan.txt`、`release/release-names-scan.txt` | Token / 手册 / 私密名 / 规约扫描 |
| `release/release-push.log.txt` | 本包每次推送的输出（逐次推送、Tag 推送；私密镜像地址已抹去） |
| `release/release-gh-release-497265711.json.txt`、`release/release-body-patch-497265711.txt` | Release 的 API 转储与正文更正记录 |
| 其余 `release/*.txt` | 发版闭环各步的记录（资产上传、gh-pages、站点构建与发布、线上核对、wiki；私密镜像的记录只在交付目录） |

## 十四、回归绿截图

截图不进仓库，放在交付目录 `/home/z/projects/OpenCubeOS/download/WP-11b-fix2/screenshots/`。

- `guest-console-g6_test-release660.png`（写本报告时已存在）：发行 ISO（sha256 `8aa10745…`）在 QEMU 上的客人机画面，`uname` 报 `3.0.0-WP-11b-realtek-wired-nic-fix2`，`g6_test` 七项 `=PASS=`，末行 `failed tests = 0 g6_test: PASS`；同一份串口输出在同目录的 `.serial.txt`。这是一张真实画面，不是门禁数字的替代——门禁的数字在 §十。
- 站点与 CI 页面的截图在最后一次站点发布之后采集：Actions 上最终提交的 run、官网首页 / 下载页 / 历史页、Docs 历史索引与本版本深度页。写本报告时这些页面的最终版本还没有上线，这些截图尚未采集；采集后的清单在同目录的 `README.txt`。

## 十五、如实声明

### 15.1 没有修、如实记录的（都在 KNOWN_ISSUES.md）

- KI-WP11B-23：fork 不继承 mmap 区域表（读代码所得，没有写复现程序）。
- KI-WP11B-24：系统调用带 IF=0——只在找到它的地方（AHCI 等待）处理；其余驱动的等待路径**没有逐一核对**，这一点不确定。
- KI-WP11B-28：`sshd` 在三个孤儿客户机压着宿主机时，生成主机密钥后 17 分钟没有打印 `listening`；之后三次复现尝试（安静宿主机、3 个占满 CPU 的宿主进程、3 个各自跑 `dhtest` 的客户机）都没有再出现。原因没有找到。
- KI-WP11B-27 文末的一处：用户地址空间仍与内核共享已拆分的页表——用户映射若落在内核已拆分的 2 MiB 区域，其页表项会写进内核的活页表；一次 9 个程序的检查里空闲页数前后相同（未复现泄漏），没有结论。

### 15.2 没有跑、没有量、写明是推断的

- 所有动态验证都在 QEMU 上（pc、q35、`rtl8139`、`igb`）；**真机一项都没有跑过**：MSI/MSI-X、多队列/RSS、四个 Realtek 代际都是源码级核对，真机待验。
- 选盘读回确认只在 QEMU 10.0.13 上验证；它的行为在真实硬件与别的模拟器上没有测。
- 候选构建的 200 次里出现 1 次的那个状态，真实宿主机把它制造出来的频率没有测量；注入制造的是状态本身。
- 吞吐速率是 TCG 模拟下的实测，不代表硬件。

### 15.3 过程中的差错，如实

1. **公开仓 Token 的 base64 形式出现在一次命令输出里。** 推送循环期间我执行了带参数的进程列表（`ps … args`），工具输出里显示出一条 git 命令行，其中带着推送用的 `AUTHORIZATION: basic` 头的 base64 形式——那串 base64 解码后是 `x-access-token:<Token>`，所以公开仓 Token（last4 `W0F4`）在对话输出里出现过它的一部分或全部。我记得看到的是被截断的前约 20 个字符（解码后是登录名与 Token 的公开前缀，不含私密部分），但那次输出现在无法复查，我不能保证这个记忆无误，所以按最坏情况——整串——对待。它没有进入任何文件、仓库、CI、Release 或证据（扫描为零命中，§十二）。此后推送进行中不再列出进程参数。是否更换该 Token 由用户决定（§15.4）；我的建议是更换。
2. **三个孤儿客户机。** 本会话早先遗留的三个 QEMU 客户机各占约 45% CPU 达两小时，拖慢了当时的门禁（一次 SSH 门禁因此等了 20 分钟，KI-WP11B-28）；已清理，长测试脚本现在发现任何客户机在跑就拒绝启动。
3. **工作区之外的临时目录被沙箱清空。** 候选构建 659 的验收记录（普查文件与 200 份串口日志，含第 54 次启动的日志）、QEMU 源码副本、调试 ISO 与私密镜像地址的副本当时都放在 `/tmp/render` 下，2026-12-25 17:19（UTC+8）被清掉。留下来的只有那次运行 stdout 的末尾。此后临时文件都放在工作区内。候选的 ISO 由其提交在单独的 worktree 里重建，摘要与原文件不同（构建目录不同），行为相同。
4. **第一个候选构建被替换。** 构建 659 通过了发版构建的全部门禁与整条回归链，却在 200 次连续启动里有 1 次没有介质；它没有被 Tag、没有发布。其证据保留在 `superseded-build659/`。
5. **`8f8d3c2b1` 的提交说明与驱动里的一处注释写“签名 0/0”。** 那是按 QEMU 读路径对一个没有任何驱动器的通道推出来的；跟踪显示有驱动器的通道上，空从盘的柱面寄存器读回 0xFF / 0xFF。机制与修复不受影响，但措辞不准确；没有在发布构建之后再加代码提交去改它（会改变构建号）。
6. **推送。** `8f8d3c2b1` 第一次推送被对端重置（git rc=128，没有任何东西到达远端），同一个提交约四分钟后重推成功；`96b998da5` 没有以它为头的 CI run，那次推送是否到达远端无法证明（§九）。
7. **中间构建的横幅。** 调试与中间构建的横幅写的是“fix1 build 651”（未提交的树）；`tcp/`、`wget/`、`udp/`、`q35/` 里的对照来自它们。
8. **几个在提交之前就改掉的自身差错**（都没有进入任何提交）：选盘确认的第一版在读回不匹配时直接判“没有驱动器”；ATAPI 整遍重试的第一版让没有光驱的机器（q35）每次启动多花 40 ms；电池工具的第一版按 3 s 静默判断程序结束，把 `g6_oom` 一次正常的运行判成 HUNG；KNOWN_ISSUES 草稿里对第二个根因曾写过一句没有依据的猜测（“早先一次传输留下的状态”），看到跟踪之后换成了实测机制；本地启动循环脚本加前缀选项时把 QEMU 写了两遍，在取任何证据之前就已改掉。
9. **fix1 报告里的失真**（由本包更正，§三）：电池“33/33”与“rtl8139 上 33/33”。
10. **CI 记录与 Release 正文里的两处说法被改正。** `ci-granularity.txt` 在证据提交（`dfdad0e69`）里的版本写着“每次推送后间隔至少 60 s”，与本机 reflog 不符（前六次推送相隔几秒）；Release 正文把 `96b998da5` 没有 run 说成“平台的行为”，而它是否单独到达远端无法证明。改正：记录文件按 API 与 reflog 两列重写（随本报告提交），Release 正文只改正文。Release 正文另有一处数字错了：注入矩阵是“8 档全部 NO-MEDIUM”，正文写成“8 档里 7 档”，已改正。
11. **历史页生成器的一次误操作（没有进入任何提交）。** 为生成历史深度页，我先把 `tools/gen_history_docs.py` 直接跑在 `docs/history/` 上，它在工作树里改写了 112 个手写的深度页（生成器输出比手写页内容少）。在提交之前从 git 恢复，改为生成到工作区临时目录、只拷贝本版本的一页。
12. **站点发布脚本的 Token 文件。** `tools/publish_site.py` 从固定路径 `/tmp/.gh-token-pub` 读 Token；那个文件随 `/tmp` 下的目录被沙箱清掉了。为了发布，我把公开仓 Token 文件复制回那个路径（mode 600，只在沙箱本地）。
13. **发行之后的一次多余重建。** 文档提交之后跑了 `make ota`，它在 `build/` 里重新生成了内核与 ISO，构建号是 661（比发行多一个提交）；那个 OTA 包（摘要 `fd74c3ad…`）与那个 ISO 没有被用于 Release，`build/opencube.iso` 已从 `dist` 恢复为发行 ISO，`build/opencube.elf` 仍是 661 的产物（没有用到）。Release 的四个资产都是 17:25（UTC+8）以构建 660 构建的那一批。
14. **发布被门禁拒绝一次、发布被我停掉一次、一次推送连接超时。** 本报告提交之后的站点发布被占位内容门禁拒绝（§九：豁免条目比句子窄），改正后重来；随后的一次发布在读完远端树之后被我停掉（为了让报告的这一段补充先上线），没有上传任何东西，gh-pages 头没有变；报告提交的第一次推送连接 github.com 超时（131 s，git rc=128，没有任何东西到达远端），约一分钟后重推成功。
15. **文档镜像没有随文档重新生成。** 见 §11.5：到结项的线上核对才看到站点的 Docs 页还是 fix1 的内容。从第一次站点发布到镜像更正上线之间，官网的 Known issues / README / Interfaces 页没有本包的更新，而 Release 与下载件已经在线。

### 15.4 需要用户决定的事

1. **是否更换公开仓的 Token**（last4 `W0F4`）：推送用的 Authorization 头的 base64 形式在一次命令输出里出现过（§15.3 第 1 条；我记得是被截断的前约 20 个字符，但不能复查，按最坏情况对待）。本地文件与扫描都没有泄漏，但按最小暴露原则应由用户决定；我的建议是吊销重发。本包没有生成任何新 Token，也不会自行吊销。
2. **是否用一个后续提交更正 `8f8d3c2b1` 里的“签名 0/0”措辞**（§15.3 第 5 条）：只是一处注释，不影响本发行。
3. **证据与验收日志进仓库的体积**：`evidence/wp-11b-fix2/` 含两次验收的 400 份串口日志与注入矩阵，全部进仓库（Tag 的树里有它们；从 Tag 切出的源码包不含 `evidence/` 目录）；若用户希望精简，可以只留普查与异常日志。
4. **注入工具（`boot/injection/tools/evn_delay.c` 等）是否提升为 `tools/` 里的正式工具**；现在只作为证据的一部分。
5. **两处早于本包、没有改的站点数据不一致**：`website/assets/history-data.js` 里 `3.0.0-WP-01`、`3.0.0-WP-04`、`3.0.0-WP-regression-bisect-and-system-stability-fix` 各出现两条；历史索引页上几个更早的计数（fix1 报告 §12.3 已记录）。本包没有顺手修改。
6. **KI-WP11B-23、KI-WP11B-24 的其余驱动、KI-WP11B-28** 是否立项处理。
7. **三个 Release 没有历史深度页、也不在历史索引表里**：`v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1`、`v3.0.0-WP-10d-storage-sd-mmc-and-partition`、`v3.0.0-WP-11a-intel-wired-nic`（Releases API 共 119 个 Release）。早于本包，没有顺手补；是否补由用户决定。
8. **是否把镜像生成加进发行流程**（在 `tools/build_release.sh` 或 `make all` 的文档一步里跑 `gen_api_docs.py --pages --md`，KI-WP11B-29），以及是否同步长期没有维护的中文镜像 `docs/zh/root/KNOWN_ISSUES.md`。

## 十六、结论

对照验收标准（规约 §八），逐条如实：

| 验收标准 | 状态 |
|---|---|
| KI-WP11B-21 修复：临时目录机制生效，门禁能捕获真实结果；收紧后回归真实结果写入报告 | 达成（§三）。电池 33/33、全量门禁 35/35 是收紧后的真实结果；重判 fix1 日志得 26/33、30/34，已如实写入 |
| 启动无程序修复：200 次启动 0 次无程序 | 达成（§四）：连续 200 次 0 次，另 200 次在负载下 0 次，两个根因各有复现与修复证据 |
| q35 L1 启动修复；UEFI 门禁补强 | 达成（§五） |
| UDP 校验和、wget 回退正文及 §十五 未修项逐项处理 | 达成（§六）；未修的三项已记录在 KNOWN_ISSUES.md |
| 三项环境限制正式记录齐全 | 达成（§八） |
| 发布前占位符检查、CI 触发粒度记录完成 | 占位内容门禁达成；CI 记录完成，但记录的内容里有一条推送（`96b998da5`）无法证明是单独到达的、前六次推送相隔几秒——这是没有完全做到的地方，不是记录的缺口 |
| 全量回归、协议联合、吞吐压测真实通过 | 达成（§十），全部在 QEMU 上 |
| 发版闭环完成或 Token 受限项如实记录；版本与构建号正确 | Release / Tag / 下载件 / 站点 / 历史页 / Docs 已完成；wiki、线上核对、私密镜像在本报告提交之后执行，结论在交付说明里。版本四处一致，构建号 660 = 639 + 21 |
| 手册/Token 本地化扫描通过；本补充规约未入库任何远程 | 达成（§十二） |

没有达成的、需要用户决定的，都在 §十五。本包里没有一项在真机上跑过；三项环境限制标了真机待验。

**提交最终报告，等待用户确认。**

## 勘误与后续（WP-11b-fix3，2026-12-26 核对后追加）

本报告的正文保持原样。以下是 WP-11b-fix3 核对时发现的差错与本包的处理，逐条对应
上面的条目（对应的 KNOWN_ISSUES 条目写在括号里）：

1. **§15.3 第 1 条与 §15.4 第 1 条关于 Token 的两句话不对。** 原文说那次 `ps … args`
   输出里是“被截断的前约 20 个字符”，并说“它没有进入任何文件”。核对后的事实
   （KI-WP11B-39）：那段输出留在本机会话的任务输出文件里，是一段 61 字符的
   base64，解码为 45 字节——`x-access-token:` 加公开仓 Token（last4 `W0F4`）的前
   30 个字符，全部落在 34 个字符的公开前缀之内；59 个字符的私密尾部在所有文件里
   都没有出现（`evidence/wp-11b-fix3/token-scan/exposure-bound.txt`）。该文件在本机
   临时目录，不在任何仓库、远端、CI、Release 或证据里。结论不变——私密部分没有
   泄漏；是否更换该 Token 仍由用户决定。
2. **§15.3 第 5 条与 §15.4 第 2 条（“签名 0/0”）已更正**（KI-WP11B-35）：跟踪显示
   带驱动器的通道上空从盘的柱面寄存器读回 0xFF/0xFF。驱动注释、KNOWN_ISSUES、
   fix2 的 Release 正文（只改正文，资产与 Tag 不动，变更记录
   `evidence/wp-11b-fix3/release/release-body-patch-497265711.txt`）与 fix2 历史页里的
   这句话都已改正。
3. **§15.4 第 3 条（证据体积）已处理**（KI-WP11B-33）：400 份串口日志移出仓库，
   原样归档到交付目录，索引与普查文件保留。
4. **§15.3 第 6 条的 `96b998da5`** 保留为“无法核实”（KI-WP11B-32）。
5. **§15.1 里“没有修”的三项（KI-WP11B-23、-24、-28）已在 fix3 修复**，各有根因与
   实测证据。另有一处本报告没有提到的现象——`g6_test` T5 在同一次启动里第二次运行
   失败——在 fix3 查明是测试不能重跑，不是内核缺陷（KI-WP11B-30）。
