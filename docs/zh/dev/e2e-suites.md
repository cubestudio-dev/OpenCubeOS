<!-- SPDX-License-Identifier: Apache-2.0 -->
# 端到端套件

为发布把关的深度测试。它们全部通过 pexpect 在串口控制台上
驱动一次真实的 QEMU 启动；下表是发布证据所引用的矩阵
（真实输出、声明的跳过计数）。CI 本身只做构建 —— 这些在
本地/发布时运行（`tools/build_release.sh --deep`）。

## 1. 验证矩阵

| # | 门禁 | 工具 | 必须打印的行 |
|---|------|------|------------------------|
| 1 | 宿主单元测试（`make test`） | `tools/run_host_tests.py` | 所有套件 PASS（SKIP-FIXTURE 已声明） |
| 2 | 完整回归 31/31 | `tools/run_fix4_regression.py` | `=== 31/31 checks passed` |
| 3 | SSH E2E | `tools/ssh_g11a_e2e.py` | `[g11a] ALL PASS`（5 项检查） |
| 4 | HTTPS E2E | `tools/run_fix4_https_e2e.py` | `=== 8/8 HTTPS E2E checks passed` |
| 5 | 看门狗/日志/健康 | `tools/wp12_watchdog_logging_e2e.py` | S1-S14 |
| 6 | TUI / 中文 / 桌面 | `tools/wp10_*.py` | 按套件 |
| 7 | mega 应用冒烟 | WP-l1apps-merge 冒烟脚本 | 21/21 |

## 2. 回归门禁 —— 全部 31 项检查

`tools/run_fix4_regression.py` 启动 ISO（512M、
`-serial mon:stdio`、e1000 user 网络、供帧缓冲断言使用的
HMP monitor unix socket），等待 `ush>`，运行 25 条命令，
然后检查。每个模式都限定在唯一一条命令的输出分节内
（BUG #64 修复：全日志匹配在结构上永远为真），并剥离回显
的命令行，使含名字的模式永远无法自欺满足。

**启动组（6）**

1. 屏幕帧缓冲存活（BUG #66）—— HMP 截屏，>= 2 种颜色 +
   可测的前景比例（仅看串口的门禁曾在死面板上通过）
2. 启动横幅就绪 —— `Open Cube OS User-space Shell \(3\.0\.0`
3. 启动提示 —— `Type 'help' for built-in commands`
4. 启动完成 OK —— `boot complete\.+ OK`
5. 异常自检 3/3
6. 命令数 >= 276 —— 从 `help -a` 注册表行动态统计
   （WP-l1apps-merge 树上实测 **284**）；接口冻结下限

**系统组（2）**

7. uname 当前树 —— 版本正则，含 WP-10/11/12/13/14 标记
8. crashlog 干净启动 —— `no exceptions recorded|0 entries|N entries`

**自检程序组（17）**

9. heaptest 通过 —— `\bPASS\b`
10. fstest 通过 —— `VFS self-test.*PASS`
11. cryptotest NIST 通过
12. l1test wp8b 加载器 14/14 —— `ext_wp8b selftest 14/14 - PASS`
13. l1test 作业步骤 PASS
14. l1test 总体 PASS
15. hello 输出
16. fork_test
17. exec_test
18. pipe_test
19. signal_test
20. select_test
21. mmap_test
22. mmap_multi
23. g7mmap（BUG-0281）
24. p3_test（优先级）
25. g6_test 全链 —— 异步汇总 `failed tests = 0`
    （单独等待 300 秒）

**动态链接组（5）**

26. dyn_hello —— `hello from dynamic program`
27. so_test —— `foo_add(2,3)=5`
28. dlsym_test —— `foo_add(7,8)=15`
29. pie_test —— `loaded at 0x...`
30. reloc_test —— `foo_add=30 foo_global=42 fp=300`

**安全组（1）**

31. p0leak 围栏通过 —— `all kernel-address probes fenced`

退出码 = 失败检查数；发布矩阵引用 31/31。

## 3. SSH E2E（5/5）—— tools/ssh_g11a_e2e.py

方向 A（客户机客户端 -> 宿主 :2222 上的
`tools/paramiko_sshd.py`）：

1. `ssh-auth` —— `[ssh] authenticated (USERAUTH_SUCCESS)`
2. `ssh-exec` —— `[ssh] exec output: hello-from-OpenCubeOS-kernel-ssh`

方向 B（客户机 `sshd 22 oc oc` <- 宿主 paramiko 客户端，
经 hostfwd tcp::2223-:22）：

3. `sshd-listen` —— `listening on port 22`
4. `sshd-exec` —— 客户端 `uname` 返回 `Open Cube OS`
5. `sshd-capture-log` —— `exec: captured N bytes of output`

固化在工具里的运维要点：

- TCG 下 RSA-2048 密钥生成 > 500 秒 —— 用
  `tools/host_keygen_etc.py` 把宿主密钥（n||d，各 256 字节，
  e=65537）预播种进 `build/etc.img`；加载器走"密钥已在
  磁盘上"的快速路径（`OC_ETC_IMG` 选择预播种镜像）。
- 宽裕的 paramiko 超时（横幅 420 秒）—— TCG 下每个握手
  阶段都要花几十秒。
- 在服务器测试之前用一个客户端方向的包预热 ARP 缓存
  （冷缓存 SYN-ACK 停滞）。

## 4. HTTPS E2E（8/8）—— tools/run_fix4_https_e2e.py

针对 `tools/https_test_server.py`（与内核客户端匹配的
单请求 OpenSSL 服务器：仅 TLS 1.2、0x0067
DHE-RSA-AES128-SHA256、1024 位 RFC 3526 DH、自签名；
`observe` 模式 = 原始字节 close_notify 记录器；`eof`
模式 = 硬关闭截断服务器）：

0. **自签名链默认被拒绝**（BUG #21 验收）——
   `config set tls.insecure 1` 是兼容性轮次所用的显式
   选择加入
1. TLS 握手 —— 内核日志 `Connecting ... (TLS)`
2. 协商出 TLS 1.2 + 密码套件 DHE-RSA-AES128-SHA256
   （0x0067）（服务器侧）
3. 收到加密的 `GET /hello.txt`（服务器侧）
4. 提供规范正文（`body=24`）
5. 内核保存了正文（`wget` + `cat /wget_https.html` 匹配）
6. 观察到内核 close_notify（原始字节记录器模式）
7. **截断守卫** —— 硬关闭服务器（`eof` 模式）让内核
   迅速失败（< 45 秒，错误文本）而不是挂起

证书/DH 夹具在运行中生成：openssl 自签名 RSA-2048 +
钉在 RFC 3526 1024 位 MODP 组上的 DH 参数（由服务器
自身的 `P_HEX` 以 ASN.1 构造）。

## 5. mega 应用冒烟（21/21）

阶段 A —— 经典分发字节兼容：`disk-tool lsblk`、
`net-tool ip`、`sound-tool sound`、`sysdiag health`、
`hwinfo uname`、`power sleep 1`、`files df`、
`update status`、`disk-tool direct lsblk`，以及未知 op
的用法行。

阶段 B —— 向导：每个应用的无参菜单都能渲染并在 `q`
上退出；`disk-tool` 经菜单键 1 + ENTER 暂停运行 lsblk；
`update` 真实走完步骤 1-2（网络检查、A/B 缺席处理）并
干净地返回 ush。

注意：树中没有提交 `tools/test_megaapps.py` —— 冒烟
装置以"WP-l1apps-merge 冒烟脚本"的名义被引用（发布说明
中引用 21/21）；复现该矩阵的维护者按上面的阶段 A/B
清单重新搭建它。

## 6. 宿主单元测试 —— tools/run_host_tests.py

各套件在宿主侧编译 L0 组件并运行：multiboot2 解析器
（ASAN）、加密（NIST AES/SHA/HMAC、RSA、X.509、AEAD）、
对照 RFC 8448 的 TLS 1.3 密钥调度、TCP 拥塞控制
（CUBIC）、block-512 门禁，以及各子系统电池（BT、WiFi、
相机、SCSI、IR、触摸板）。SKIP-FIXTURE 套件在 openssl
夹具存在时真实运行 —— 状态永远被声明。完整清单：
[host-tests.md](host-tests.md)。

## 7. 看门狗 / TUI / 中文套件

`tools/wp12_watchdog_logging_e2e.py` —— 14 个场景
S1-S14：klog 级别/开关、logcat 过滤器、dmesg 回放、
logctl、持久化 + 轮转 `.1` 链、全局过滤器、
**S12：Intel TCO 真实复位 + 第二次启动**（q35、
`-no-reboot`、发现、布防、饿死、断言第二次启动）、
**S13：ACPI WDAT**（用 `tools/make_wdat_table.py` 合成
但合法的 WDAT 表经 `-acpitable` 注入，驱动真实 q35 TCO
寄存器）、策略 kill、健康 JSON。

`tools/wp10_*.py` —— TUI/中文/桌面/芯片组/定时器/
无线/相机家族；人工验证者把抖动的检查作为隔离的全新
QEMU 场景重跑（QEMU 在 HMP 截屏后丢弃串口 RX 字节 ——
已用内核内 RX trace 验证；因此功能轮次从不截图）。

## 8. pexpect 机制与串口回显容忍

每个套件继承的共享模式（`tools/qemu_runner.py`）：

- `pexpect.spawn(QEMU, [...], encoding="latin-1", codec_errors="replace")` —— 用 latin-1 让每个字节都
  存活；正则之前剥离 NUL。
- 提示符正则 `(?:ush>|oc>)\s`（可用 `OC_PROMPT` 覆盖）；
  v2 流程适配器 `boot_to_recovery()` 在 `ush>` 处发送
  `exit` 以到达 `oc>` 恢复提示符。
- `strip_ansi()` 在匹配前移除 CSI 序列。
- **串口回显容忍** —— "ega]" 现象：当客户机回显输入的
  命令时，回显可能与同一命令的*输出*重叠，吃掉 `[tag]`
  括号的前导 `"e"`，因此 `gen_api_docs.py` 把 `[tag]`
  括号当作可选，而回归门禁把每个模式限定在其自己的命令
  分节并先剥离回显行。
- 串口链路无法承载的按键（方向键/Home/End）经 HMP
  monitor 的 `sendkey` 送入；指针输入经 QMP
  `input-send-event`（`-display none` + QEMU 10 上 HMP
  mouse_move 已失效）；截屏经 unix monitor socket 上的
  HMP `screendump`；控制字节必须原样到达时用 unix-socket
  chardev 走原始串口。
- 已知的抖动来源：QEMU 在 HMP 截屏后间歇性丢弃串口
  RX -> 功能轮次从不截图；抖动的检查被隔离重跑
  （`wp10_native_manual.py`）。

## 9. NIC 帧卸载与时钟单位（WP-11b-fix1）—— rtl8139 模型能验证的部分

QEMU 只有 `rtl8139` 这一个 Realtek 模型，而它模拟了 C+ 描述符模式
（QEMU 报告 PCI 修订号 0x20）：因此标签插入、发送校验和卸载与大包分段
可以在这一个芯片上动态验证。RTL8169/8168/8125/8126 家族的同类功能
只对照数据手册做了源码级审查（KNOWN_ISSUES.md 的 KI-WP11B-06 与
KI-WP11B-07）。

表中的脚本是 WP-11b-fix1 的工作脚本，随该包的证据归档，不在公开树里（“做法”一栏仍是每项检查的说明）。

| 检查项 | 做法 | 必须出现的输出行 |
|---|---|---|
| 软件补全与 802.1Q 辅助函数 | `nic_offload selftest`（一次启动，`OC_NETDEV=rtl8139`） | 三行 `=> PASS`（标签插入/剥离、TCP 补全、UDP 补全） |
| 发送校验和 + 分段 | `nic_offload on all`、`nic_offload tso-test`、`dns example.com`、`nic_thru`；在 netdev 上抓包（`-object filter-dump`），用 `wp-11b-fix1/scripts/pcap_verify.py`（已归档的证据） 校验 | `bad_ip=0 bad_l4=0`、`tso_seq_continuous=yes`，每一批的 `max_payload` 等于其 MSS |
| 接收轮询记录 | 流量之后执行 `rtl8139` | `rx poll trace` 行（下标、动作、长度、状态字） |
| 802.1Q 端到端 | `wp-11b-fix1/scripts/fix1_vlan_two_vm.py <iso> <out>`：两台客户机经 socket netdev 相连，静态地址，不同 MAC | `E2E step: ... => PASS` × 13（S0–S6：无标签基线、硬件打标签 + 硬件剥标签、VID 过滤丢弃与放行、带标签的回复、软件打标签 + 剥标签、关闭标签） |
| 模式切换后的首次连接 | `wp-11b-fix1/scripts/fix1_connect_stress.sh <iso> <boots> <out-dir> cp`（对照组 `np`） | 每次启动 `failed_connects=0` |
| 时钟单位 | `wp-11b-fix1/scripts/fix1_tick_timing.py <iso> <out>`：客户机 A 对一台被 monitor（`stop`）冻结的客户机，因而无人应答 | `ms per tick` 约为 10，ARP、ICMP、连接等待的实际耗时与注释一致 |
| fork 压力测试的审计 | 对 `fix1_accept_loop.sh` 的日志执行 `wp-11b-fix1/scripts/fix1_fork_audit.py <run-dir> [command] [out]` | 每次启动一行 `CLEAN`；最后两行是真正发生的启动次数与停机数 |
| 启动计数 | `wp-11b-fix1/scripts/fix1_boot_census.py <build> <目录或日志>... [out]` | `NORMAL / NO-MEDIUM / ZERO-PROGRAMS` 计数；没有程序的启动从不记为通过 |
| 4 × 16 MiB 门禁的判定 | `wp-11b-fix1/scripts/fix1_long_tests.sh <repo> <evidence> thru4`（对端 `thru_srv.py` 监听 8901） | 判定看日志，不看 runner 的退出码：客户机 `byte verification 100% PASS`、对端日志四行 `complete`、没有 `connect FAILED`（KI-WP11B-17） |

本网络栈的 `ping` 固定发 4 个回显；每个无应答耗 3 秒（100 Hz 下 300 个 tick）。

## 10. WP-11b-fix1 改变的运维要点

- `nic_offload on ...` 把 RTL8139 切到 C+ 数据通路（芯片会复位）；
  `nic_offload off` 回到非 Plus 通路。卸载默认关闭；设备没有接手的
  部分由网络栈用软件补全，所以无论哪条路径，上线帧都完全一致。
- `nic_vlan tag <vid>` 给所有发送帧打标签（给过 `nic_offload on vlan`
  时由硬件完成，否则由软件完成）。`nic_vlan filter on` 之后只接收
  已用 `nic_vlan filter add` 添加的 VID——请先添加；无标签帧从不被过滤。
- 线程在某连接的发送序列里时到达的 TCP 报文，由 10 ms 中断轮询暂存、
  下一次轮询再处理（KI-WP11B-17）。线程自己的嵌套轮询（发送里的
  ARP 解析）仍然读环，属于该连接的报文在那里直接处理；否则排在它
  后面的 ARP 应答永远读不到。
- 启动时打印 `NO MEDIUM` 或 `L1 apps: 0 program(s)` 的那次启动没有 L1
  程序（`ush: command not found`）：这是存量的启动异常（KI-WP11B-13
  第 3 条；2026-12-24：全量回归链内 136 次启动里 6 次，之后重跑的 96 次里
  0 次，上一个发布版本的 ISO 在同一循环的 48 次里 1 次）。对任何循环和
  门禁，这样的启动记为"未运行"：重新启动，并在记录里计数
  （`wp-11b-fix1/scripts/fix1_boot_census.py` (archived evidence)）。
- `wp-11b-fix1/scripts/fix1_fork_loop.sh`（已归档的证据） 对每次启动都打印
  `forks=<它的参数>`，没有程序的启动也不例外。引用 fork 压力测试的数字
  之前，先用 `wp-11b-fix1/scripts/fix1_fork_audit.py <run-dir>`
  数一遍。
- 协议联测的 HTTP 一行：根文件系统只读时 `wget` 总是回退到控制台，只
  打印与首部一起到达的正文（KI-WP11B-20）。服务器把正文放在单独一段里
  发送时，这一行到 `cannot create file, printing to console:` 就结束了，
  而交换本身是完成了的；给这一步留一份抓包（`OC_PCAP`），交换本身才有
  记录可查。
- `g6_test` 的 T5 在只从光盘启动的每一次启动里都失败（从 build 605 起，
  深度门禁的日志里都是 `g6_test: T5 FAIL` 与 `failed tests = 1`），而两道
  门禁都是绿的：第 25 项检查的模式把别的子测试的 `=PASS=` 行也算作通过，
  L1 电池是存活性电池。引用 31/31 或 33/33 之前，先读 g6 的汇总行
  （KI-WP11B-21；一次带探针的启动在
  `wp-11b-fix1/ki21/g6-t5-probe.log.txt`（已归档的证据）：根是光盘，
  `mkdir /tmp/g6a` 回答 `cannot create`）。
- q35 机型上没有任何 L1 程序能启动（KI-WP11B-19），那里的启动门禁只能
  检查 shell 的横幅。

## 11. 磁盘启动电池与程序介质（WP-11b-realtek-wired-nic-fix5）

有三个电池从磁盘启动系统并在其上运行 L1 程序。自 L1 ELF 加载重构以来程序都在发布介质上，因此每个电池都把 `build/opencube.iso` 作为程序介质随行（内核把它挂为根；仍由硬磁盘先启动）。在本包之前没有任何门禁运行它们，三个都已过期（台账第 72 条）；运行它们发现了四个内核缺陷（第 66 至 70 条）。

| 电池 | 工具 | 必须打印的行 | 证明的内容 |
|---|---|---|---|
| OCIRE 恢复（6 个用例） | `tools/run_wp07_tests.py` | `[wp07] 6/6 passed` | 在 GPT FAT32 卷上列出 ESP；伪造的更新签名被拒绝；已签名的包刷入槽 B 并置为待启动——测试盘的恢复内核以一次性公钥编译（`make OCIRE_ED25519_PUB=...`），不触碰已提交的锚点，结束后恢复项目密钥的构建；失效的槽 B 在下次启动时被放弃；两次启动失败后转入 OCIRE 并出现 [R]/[C] 菜单；失效的 S3 唤醒向量留下 SLEEP_ARMED 并带来 [W]/[R]/[C] 菜单 |
| OCIRE 监督启动（3 个用例） | `tools/run_ocire_supervised_tests.py` | `supervised battery: 3 passed, 0 failed` | 监督者把机器交给 OCOS、整盘写保护已武装、启动信号已写入、受保护的日志代理、kill 被拒绝、60 秒看门狗已解除、无监督启动时嵌入保持休眠而恢复盘因其锚点保持只读（`ocembed_early_protect()`，WP-compat-and-security-hardening B2）。它的盘上验证步骤（监督启动之后在恢复 shell 里运行 `syscheck` 与 `logread`）在双槽恢复盘上未结（台账第 73 条）：解决之前两个监督用例以 FAIL 结束 |
| A/B 更新链（10 个环节） | `tools/abchain_e2e.py` | `=== update full-chain: ALL PASS` | 从 A/B 盘启动槽 A、DHCP、只读介质上的 `config set`、显示 A/B 磁盘在位的 `update --status`、向导一路完成下载、SHA256、刷入槽 B 与设置启动标志、以包内核重启进入槽 B，以及对照磁盘镜像的两项逐字节核对 |

三个电池都需要先 `make all` 一次、一次只运行一个客户机，并各自重建测试盘（`build/ocire/*.img`、`build/abdisk.img`：约 1.3 GiB——空间紧张时删掉它们）。链电池从 TCP 端口 8008 上的夹具提供清单与包，并为包重建两次内核；其余两个需要 `build/ocbl/` 下的加载器二进制。
