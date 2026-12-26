# WP-11b-fix3（3.0.0-WP-11b-realtek-wired-nic-fix3）结项报告

规约：`WP-11b-realtek-wired-nic-fix3.md`（文档版本 2026-12-25，补充整改包；本地路径 `download/wp/`，mode 600，sha256 `4d65892596545f01f949dae42f2808890c6f36b44e80e0aa92b3c6015aaa4f19`，没有进入任何远程仓库）。被测的系统源码提交 `50bd03910`（内核、驱动、服务、ring-3 程序自该提交起到发行提交没有改动：`git diff 50bd03910 968729169 -- ocos ocbl ocire ocse include interface etc` 为空），发行提交 `968729169`（Tag `v3.0.0-WP-11b-realtek-wired-nic-fix3`，`git rev-list --count` = 656，+ 21 = **677**），ISO sha256 `5aad523d315edf7d5299adb53dc57dd11520e6a622e13279565a1176e43dad55`。报告写于 2026-12-26（UTC+8）。下面的每个数字都可以在 `evidence/wp-11b-fix3/` 或正文明示的命令输出里找到；找不到出处的写法没有采用。

## 一、结论一览

| 规约要求 | 结果 | 证据 |
|---|---|---|
| 4.3 KI-WP11B-24：系统调用里的有界等待 | 已修复，修在等待处：网络栈 14 处循环与 SYN 重发节拍同时受 TSC 墙钟约束。`g6_test` T8 从 74.95 s 变为 2884 / 2885 / 2888 ms | `evidence/wp-11b-fix3/ki/ki24-before-timed.log`、`ki24-after-tsc.log` |
| 4.3 KI-WP11B-23：fork 继承 mmap 区表 | 已修复。`g6_test` T2 在修复前的内核上报 `T2 child FAIL mprotect on inherited page`，修复后通过 | `ki/ki23-before-g6.log`、`ki/after-clean-verify.log` |
| 4.3 KI-WP11B-28：`sshd` 从不打印 `listening` | 找到并修复：`core_sched_yield` 的孤儿竞争；两步并成一个 `cli` 窗口，每次启动跑调度器自测（回退变体 FAIL，修复后 OK） | `ki/ki28-before-boot-1..3.log`、`ki/ki28-after-boot-1..3.log`、`ki28-before-iso.sha256` |
| 4.3 CI 粒度记录 | fix2 的 `96b998da5` 记为“无法核实”，后续规范已写入 KI-WP11B-32；本包自己的推送记录如实写在同一节与 `release/push-log.txt`、`release/ci-granularity.txt` | 见 §七、§九 |
| 4.3 证据体积 | fix2 的 400 份启动验收串口日志移出仓库，归档在交付目录（`download/WP-11b-fix3/evidence-archive/`，sha256 `28d25ebb…`），索引与归档说明留在 `evidence/wp-11b-fix2/boot/acceptance-logs-ARCHIVE.md`（KI-WP11B-33） | 见 §七 |
| 4.3 注入工具提升 | `tools/boot_inject/`（`evn_delay.c`、`injection_matrix.sh`、`injection_evidence.sh`、`trace_excerpt.py` 与 README）（KI-WP11B-34） | 提交 `88462738b` |
| 4.4 官网静态数字、历史索引、三个深度页 | 官网与文档的数字来自代码枚举，`tools/audit/verify_website_facts.sh` 对账；历史索引、历史行、指针页、侧栏改为生成；WP-10c-fix1、WP-10d、WP-11a 有了两种语言的深度页 | `evidence/website-facts/reconciliation.md`、`evidence/wp-11b-fix3/website/` |
| 4.4 Release 正文措辞 | fix2 的 Release 正文不再写“签名 0/0”，资产与 Tag 未动（KI-WP11B-35） | `release/release-body-patch-497265711.txt` |
| 4.3 中文镜像、镜像纳入发行流程 | `docs/zh/root/` 由根文件经翻译记忆生成；发行流程第 5 步生成镜像、MANIFEST 与历史面（KI-WP11B-29、-36） | `evidence/presentation-audit/zh-mirror-report.txt` |
| 4.5 四组件 `make all` 0 error 0 warning | 在打 Tag 的树上逐组件从零重建：`make all`、`ocbl-bios`、`ocse-elf`、`ocire-kernel` 各 0 error / 0 warning；重建的 ISO 与发行暂存的逐字节相同 | `release/four-component/`、`release/iso-rebuild-compare.txt` |
| 4.5 回归、吞吐、协议 | 见 §八，全部在发行 ISO 上通过 | `release-chain/` |
| 4.5 版本与构建号 | `3.0.0-WP-11b-realtek-wired-nic-fix3`，构建 677（656 + 21，推导），Tag 已推送 | `release/release-gh-release-497848140.json.txt` |
| 4.5 站点、历史、Docs、KNOWN_ISSUES、报告、私密镜像 | 见 §九 | 见 §九 |
| 十八 核心改动亲自操刀 | 内核、驱动、服务、工具、文档的改动全部由主 AI 直接完成；本包没有把任何核心改动交给子代理，也没有向子代理交付手册或 Token | — |

## 二、提交清单与 CI

| 提交 | 内容 | 以它为头的 CI run |
|---|---|---|
| `50bd03910` | 内核：KI-24 / KI-23 / KI-28，`g6_test`、`hello` | 51866399874 success |
| `88462738b` | 发行流程生成镜像与历史面；数字核对器；`tools/boot_inject/` | 51866519867 success |
| `153e60841` | 官网与文档的数字对账；三个历史深度页；中文镜像；KNOWN_ISSUES 23–42；400 份日志归档 | **没有**（无法核实，见 §九） |
| `bc5cbb193` | `release: version 3.0.0-WP-11b-realtek-wired-nic-fix3` | 51866850600 success（一次推送里的第二个提交） |
| `968729169` | README 镜像去掉状态通告；行数口径；事实源新鲜度门禁（Tag 所在提交） | 51866989865 success |
| `a921d045a` | 发行数据、历史行与深度页、发行证据 | 51868667136 success |
| 其后 | 本报告与线上核对证据 | 见 §九 |

基点是 `06cbe772a`（维护者在远端上放的第二个 README 提交；本包的提交变基到它之上）。

## 三、三项内核修复

### 3.1 KI-WP11B-24：系统调用里的有界等待按时结束

**现象与根因。** `int 0x80` 的门是中断门（`arch_idt.c`，向量 0x80 的标志字 0xEE），入口清 IF，分发链不重新打开中断。网络栈里十几处以定时器 tick 计时的有界等待（ARP 解析、ping、connect、recv/send、DHCP、DNS……）因此在回复不来时既不完成也不超时。本包新增 `g6_test` T8（子进程对沉默主机做 TCP connect，用户态用 rdtsc 对照 tick 计数器校准后测量）：修复前的内核上 connect 直到对端应答才返回，`0.45 s → 74.95 s`（`ki/ki24-before-timed.log`），其间整个系统停住。

**修复。** `driver_tsc_deadline_ms()`（`ocos/drivers/time/drv_time_tsc.{c,h}`）；`svc_net_core.c` 里每一处有界等待在 tick 界限之外同时受 TSC 墙钟界限约束（14 处循环加 SYN 重发的 1 s 节拍）。T8 三次返回 2884 / 2885 / 2888 ms（`ki/ki24-after-tsc.log`；QEMU TCG 下内核 TSC 与 tick 计数器相差约 4%，读数略低于 3 s，T8 的判定区间是 1500–6000 ms）。

**先试过、撤回的一版。** 第一次改在分发器上：对不阻塞的系统调用体前后 `sti`/`cli`。它让启动后的 shell 间歇性不再接受键入——探测 40 次里 2 次、55 次里 1 次（`ki/boot-probe-policy-on.txt`），策略关掉 0/40（`boot-probe-policy-off.txt`）。那次挂起的机理没有抓到：用 gdbstub 读客户机的尝试没有得到能区分两种假设的痕迹（`ki24-after-timed.log` 之后的调试记录没有形成结论）。这一版完全撤回，不在树里；最终构建的探测是 40/40（`ki/boot-probe-final.txt`，发行 ISO 上另有 40/40，见 §八）。

**没有做的。** 其它驱动的等待路径没有逐个核对（与 fix2 的声明相同，写在 KI-WP11B-24 里）。

### 3.2 KI-WP11B-23：fork 继承 mmap 区表

子进程地址空间是父进程的深拷贝，区表却是空的；对继承的页 `mprotect` / `munmap` 失败。`sys_fork` 在复制两个游标之后把父进程的 `mmap_regions` 一并复制（`svc_sysapi_syscall.c`）；新的 `exec` 仍从 `USER_MMAP_BASE` 与空表开始。`g6_test` T2（新增）：子进程对继承的页做 `mprotect` 再 `munmap`，父进程的页保持不变。

### 3.3 KI-WP11B-28：`yield` 的孤儿竞争

`core_sched_yield` 把自己重新排队和弹出下一个任务原来是两个 `cli` 窗口，中间开着中断：一个 tick 若恰好落在任务弹出了自己的 tid 之后（READY、不在任何队列上），它看到的是“非 RUNNING 的 current”，不重新排队它就切换走了；此后该任务再也不会被调度。屏蔽期间挂起的 tick 会在第一个 `sti` 处送达，正是这个窗口的末尾。修复：两步并成一个 `cli` 窗口；`core_sched_yield_selftest()` 每次启动在窗口里强制一个 tick（回退修复的变体构建上启动行报 `FAIL`，修复后 `OK`）。fix2 那次日志没有留下能区分“本竞争”与“宿主机负载”的调度器痕迹，“它就是当时那次”是推断而不是证明；竞争本身、失败形态与修复都是实测的（KI-WP11B-28）。

### 3.4 测试侧的两处（KI-WP11B-30、-31）

`g6_test` T5 现在先清掉上一次运行留下的目录（同一次启动连跑三次各 24 个 `=PASS=`、0 个 FAIL）；`hello` 的长度改为汇编期求出（`equ $ - msg`），`print_u64` 的数字从 `rsp+19` 开始写，换行不再被覆盖。

## 四、fix2 报告 §十五 各项的处置

| fix2 §十五 的项 | 本包处置 |
|---|---|
| 15.1 KI-WP11B-23 | 已修复（§3.2） |
| 15.1 KI-WP11B-24（其余驱动未逐一核对） | 网络栈的等待已修；其余驱动仍未逐一核对，如实保留在 KI-WP11B-24 |
| 15.1 KI-WP11B-28 | 已找到并修复（§3.3） |
| 15.1 用户地址空间与内核共享已拆分的页表 | 未修：VMM 的结构性改动，无失败用例；记为 KI-WP11B-42（范围决定） |
| 15.3 第 1 条：Token 的 base64 头出现在一次 `ps` 输出里 | 按 KI-WP11B-39 逐字界定（只含公开前缀，私密尾部不在任何文件里）；是否更换 Token 留给用户（§十、§十四） |
| 15.3 第 5 条：“签名 0/0” | 驱动注释在 `50bd03910` 改正；fix2 的 Release 正文已更正（KI-WP11B-35），资产与 Tag 未动 |
| 15.4 第 3 条：证据体积 | 400 份串口日志移出仓库，本地归档（KI-WP11B-33） |
| 15.4 第 4 条：注入工具 | `tools/boot_inject/`（KI-WP11B-34） |
| 15.4 第 5 条：站点历史数据的重复与旧计数 | 历史面改为生成，三处重复与错误日期随之消失（KI-WP11B-38） |
| 15.4 第 6 条：KI-23 / 24 / 28 是否立项 | 本包已立项处理（§三） |
| 15.4 第 7 条：三个 Release 没有深度页 | 已补两种语言的深度页（KI-WP11B-38）；写 10c-fix1 的页面时发现 Tag、正文与资产互不一致，记 KI-WP11B-40，留给维护者 |
| 15.4 第 8 条：镜像生成纳入发行流程、同步中文镜像 | 已做（KI-WP11B-29、-36） |

## 五、数据真实性：数字从哪里来

`tools/audit/verify_website_facts.sh`（`build_fact_source.sh` 重建事实源 `build/fact-source.json`，`verify_website_facts.py` 对账）把官网、构建后的站点、两种语言的文档、历史面与词典同事实源逐项对账：本包收尾时 **232 项检查（含线上），0 FAIL**（`evidence/website-facts/reconciliation.md` 是带 `--online` 的那一次运行写出的表）。

| 数字 | 事实源 | 值 |
|---|---|---|
| 版本 | `Makefile:102` `OC_RELEASE_VERSION` | `3.0.0-WP-11b-realtek-wired-nic-fix3` |
| 构建号 | `git rev-list --count` 在 Tag 所在提交 `968729169` = 656，+ `OC_KERNEL_BUILD_OFFSET`（21） | 677 |
| 命令 | `docs/data/commands.json`（`tools/docs/enum_apps.sh`；发行 ISO 上的 `help -a` 重新采集，与 `evidence/help_a_runtime.txt` 逐行相同，`release/help-a-release-677.txt`） | 327 = 316 个注册程序 + 12 个 ush 内建（`help` 只算一次） |
| 隐藏命令 | 同上 | 0 |
| L1SVC 操作 | `docs/data/interfaces.json` | 239 个 op / 20 个类别 |
| 系统调用 | `svc_sysapi_syscall.h` 的 `#define SYS_` | 54 |
| 驱动 | `OC_DRIVER_DECL` | 42 |
| 源码行数 | `docs/data/stats.json`（`tools/gen_api_docs.py` 的 `STAT_DIRS` / `STAT_EXCLUDE`） | **195,669 行 / 896 个文件** |
| 四个资产的大小与摘要 | `website/assets/site-data.js`（`tools/update_website.sh` 在发行构建里写出）与 Releases API | ISO `5aad523d…`、src `c7e9efeb…`、OTA `86ff6406…`、OCSE `d4265ad9…` |

**行数口径本身修了一处（KI-WP11B-43）。** 本包第一次写进提交的数字是 208,912（未推送，随后在 amend 里改正）。发行构建的日志里 `stats.json` 是 208,906，与手写各处不同；逐文件比对两棵树，唯一不同的是 `ocos/kernel/solib_data.h`——内嵌共享库 libfoo.so 的字节数组，每次构建重写，而它被算作源码。再往下查：口径注释写明“生成的数据块不计入（字体、拼音、启动镜像数据文件）”，但 `STAT_EXCLUDE` 用的还是目录重构之前的文件名，有六个生成数据块一直被算着，合计 13,243 行（`svc_font_chinese_data.c` 9582、`core_lib_i18n_data.c` 2403、`solib_data.h` 861、`core_console_font_data.c` 271、`ocbl/efi/ocbl_font_data.c` 110、`core_i18n_lang_data.c` 16）。README 的“不含生成的数据块”此前并不成立。排除模式改为匹配当前树里的名字之后是 195,669 行、896 个文件，未构建的检出、构建之后的主树、发行工作树三处枚举相同。更早各包（含 fix2）的行数是旧模式数的，那些记录没有回改。

**两道新门禁。** 核对器新增 S 节：每次运行都用生成器自己的 `extract_stats()` 重新枚举，`stats.json` 与树不一致即 FAIL，核对时用树的数字。`tools/gen_api_docs.py` 拒绝在没带 `--l1-registry` / `--help-capture` / `--qemu` 时把一份更全的 `commands.json` 覆盖成 9 行——本包里真发生过一次（`git checkout` 从提交恢复），现在生成器会拒绝。

**核对器自身在收尾时改了两处（都在发行提交之后）：** 构建号改在 Tag 所在提交推导（收尾提交跟在 Tag 后面，用 HEAD 推导会多出提交数）；线上检查对五个门面页只要求引用 `assets/site-data.js`（它们的数字与版本是运行时数据，不在静态 HTML 里），对 Docs 页仍要求页面里有当前版本串。

## 六、历史与镜像

- **历史面是生成的。** `tools/audit/fetch_release_index.py` 写 `docs/data/releases.json`（Releases API）；`tools/gen_history_data.py` 由它和 `docs/data/history-summaries.json` 写 `website/assets/history-data.js`；`tools/gen_history_index.py` 由页面文件写索引页、指针页与 Docs 侧栏。三个 `--check` 都是门禁（`website/build.sh` 也跑）。本包的 Release 是第一行（127 行 = 119 个已发布 Release + 1 个草稿 + 7 个考古行）。
- **索引页的格式与计数。** 手写的索引页此前在三个地方各说一个数（123 / 119 / 118 个页面），侧栏“December 2026 (11)”下有 12 项，指针页过期；这些都由生成消除了（KI-WP11B-38）。
- **三个 Release 的深度页。** WP-10c-fix1、WP-10d、WP-11a 各有英文与中文页，事实只取自 Releases API 的正文与资产、git 与仓库里的文件；没有为它们编造截图，页面写明没有留存截图。
- **中文镜像。** `tools/docs/gen_zh_root.py` + `tools/docs/zh_root_tm.json`：8 个根文档 193 个条目，56 条全译、137 条只有标题、0 条英文原文照录。KNOWN_ISSUES 的 102 个条目都有中文标题；其中 33 条的源文本正文本身是中文，其余 64 条的正文仍是英文，带可见标记（KI-WP11B-41，`evidence/presentation-audit/zh-mirror-report.txt`）。
- **README。** 维护者 2026-12-25 的提交 `06cbe772a` 把状态通告换成批注“这里不需要再加入状态信息，修改其他部分即可”；变基时保留了批注，英文镜像从根文件同步，中文镜像的译文里也去掉了通告。

## 七、发行流程的整改

- **KI-WP11B-32（CI 粒度）。** fix2 的 `96b998da5` 没有以它为头的 run，本机 reflog 也没有它的条目——它是否到达远端**无法核实**，不视为已测。规范：一次只推一个提交、间隔 ≥ 60 s、上一次返回后再推下一个、推送后用 API 确认 run 已建立并记下编号；没有 run 的提交必须标注“无法核实”。
- **本包自己的记录（如实）。** 六次提交推送各点名一个提交，相邻成功推送间隔 67 s、180 s、77 s、15 min（`release/ci-granularity.txt`）。**`153e60841` 没有自己的 run——无法核实。** 它那次推送在网络层失败（`the remote end hung up unexpectedly`，git rc=1；随即查询远端仍是 `88462738b`，没有任何东西到达），而当时的推送脚本在失败后没有停下，继续推下一个提交：`bc5cbb193` 那次推送带上了两个提交。已知的是 `bc5cbb193` 的 run（success）在包含它的树上运行，该提交没有改动 CI 会构建或运行的文件；以它为头的状态没有单独验证。已推送的历史不改写；推送脚本已改为失败即停。变基之前对四个旧提交的推送全部被远端拒绝，没有任何东西到达远端。
- **KI-WP11B-33（证据体积）。** fix2 的 400 份启动验收串口日志（5,179,129 字节）从树里移除，归档为 `wp-11b-fix2-boot-acceptance-logs.tar.gz`（128,851 字节，sha256 `28d25ebb6b98734943e13d710f125903ee7d2ad2977fa6c747f2dd1964d727de`；交付目录 `WP-11b-fix3/evidence-archive/`，附 `.SHA256SUMS`）；索引 `evidence/wp-11b-fix2/boot/acceptance-logs-ARCHIVE.md` 与两个逐次分类的 `census.txt` 留在原处。没有重写已提交的历史。本包新增的证据：发行链 34 个文件约 0.9 MiB，逐次启动的探测日志只留转录与第一次启动的日志。
- **KI-WP11B-34。** `tools/boot_inject/`：`evn_delay.c`、`injection_matrix.sh`、`injection_evidence.sh`、`trace_excerpt.py` 与 README（用法与复现步骤）。
- **KI-WP11B-35。** fix2 的 Release 正文里“签名 0/0”改为与跟踪一致的说法（`release/release-body-patch-497265711.txt`）；资产、Tag 与标题没有动。
- **KI-WP11B-29。** 根文档镜像与历史面在 `tools/build_release.sh` 第 5 步生成；`gen_api_docs.py --md` 现在同步英文镜像（此前它们绑在发行流程关掉的 `--pages` 上）。

## 八、全量回归（发行构建 677）

发行 ISO：`tools/build_release.sh 3.0.0-WP-11b-realtek-wired-nic-fix3`，**ALL GATES PASSED**（干净构建 0 warning、reproducible-check PASS、BIOS 与 UEFI 引导门禁 PASS——各跑了一个 L1 程序并在 `uname` 里认出发行版本、占位门禁 PASS）。该次调用没有带 `--deep`：深度门禁由下面的回归链在发行 ISO 上跑。

| 门禁 | 结果 | 日志（`evidence/wp-11b-fix3/`） |
|---|---|---|
| 四组件（打 Tag 的树上各自从零重建） | `make all`、`ocbl-bios`、`ocse-elf`、`ocire-kernel` 各 exit=0、error=0、warning=0；重建的 ISO 与暂存的发行 ISO sha256 相同 | `release/four-component/`、`release/iso-rebuild-compare.txt` |
| L1 电池（严格判定） | 33/33 ×3：pc、q35、`rtl8139` | `release-chain/l1-strict-battery-{pc,q35,rtl8139}.log.txt` |
| 严格启动矩阵 | pc + q35 × BIOS + UEFI 四轨 GREEN，每轨跑了 L1 程序 | `release-chain/strict-four-track.log.txt` |
| 全量门禁（严格） | 35/35 ×2：e1000、`rtl8139` | `release-chain/deep-strict-gate-{pc,rtl8139}.log` |
| 协议联测 | DHCP、ARP、DNS、ICMP、HTTP 通过；正文 17943/17943 字节 | `release-chain/proto-*.log.txt`、`wget-*.log.txt` |
| UDP 校验和 | 发 12 帧收 12 帧，全部有效，无校验和缺失，无坏帧（RFC 768） | `release-chain/udp-frames.txt` |
| 吞吐（`rtl8139`） | 64 MiB 单流、4 × 16 MiB，各 100% 字节校验，对端完整送出 | `release-chain/thru-*.log.txt` |
| HTTPS E2E | 8/8 | `release-chain/https-e2e-rtl8139-*.log.txt` |
| SSH E2E（全新配置卷） | 5/5 | `release-chain/ssh-g11a-e2e-rtl8139-fresh-volume.log.txt` |
| `dhtest` | 5/5（2048/3072 位） | `release-chain/dhtest-rtl8139.log.txt` |
| TCP | SYN 被丢弃时 0 次失败连接、1 次 PASS；7 段丢弃、7 段重传、校验通过 | `release-chain/tcp-*.log.txt` |
| 启动探测（发行 ISO） | 40 次启动 40 次正常：每次 `hello` 与 `uname -a`（写出发行版本） | `release/boot-probe-677.txt` |
| `help -a`（发行 ISO） | 与提交的清单逐行相同（316 个程序） | `release/help-a-release-677.txt` |

提交之前的同一套回归链在工作树的构建 670 上也全绿（`precommit/chain-precommit-summary.txt`）；那一轮四组件测量早于 TSC 改动，发行树上的测量是本节的这一组。

## 九、发版闭环

- **推送与 Tag。** 见 §七。Tag `v3.0.0-WP-11b-realtek-wired-nic-fix3`（带注释，指向 `968729169`）只推了一次，在上一次提交推送返回 21 s 之后（Tag 推送不触发 run）。
- **Release。** id **497848140**，`Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix3 (build 677)`，发布于 2026-12-25T23:58:33Z，非草稿、非预发布；四个资产，服务端摘要与本地文件逐一相等（`release/upload/`）。正文即 `scratch` 里那份发行说明：构建号推导、修了什么、验证了什么与没验证什么、发行构建上的门禁表、CI 一节（含 `153e60841` 的无法核实）、中文摘要、扩展接口、资产。
- **站点。** `website/build.sh` 之后 `tools/publish_site.py … --prune-stale`：gh-pages 提交 `7d20c3476b5a70034c2f05fca6580fb5a05c9268`（3912 个 blob，3634 个沿用，417 条过期路径清除——其中 `downloads/` 下 21 条是更早各 Release 的资产，站点上没有任何页面链接它们，GitHub Releases 上仍然可以取）；随后把四个资产与 ISO 的 `.sha256` 放进 `downloads/`（gh-pages `d3419250c3e5a62cc0ffe77452096b5bbc00d07e`）。GitHub Pages 构建于 2026-12-26T00:37:13Z 完成。
- **线上断言。** 部署完成后 `tools/audit/verify_website_facts.sh --online https://ocos.cubestudio.cn`：**232 项检查，0 FAIL**——五个门面页 HTTP 200 且引用 `assets/site-data.js`；Docs 首页、历史索引（英/中）HTTP 200 且带当前版本串；四个资产与 `.sha256` 端点 HTTP 200；**线上 ISO 的 sha256 与 `site-data.js` 相同（`5aad523d…`，哈希回环一致）**。
- **线上核对时发现并修掉的一处。** 首页与架构页有十处文字把 HTML 实体按字面显示（`100&nbsp;Hz`、`16&rarr;32&rarr;64-bit`）：本包的提交 `153e60841` 重写五个门面页的静态回退文本时把字典字符串又转义了一遍（`&nbsp;` 变成 `&amp;nbsp;`）；而且 `app.js` 用 `textContent` 写字典字符串，字典里的实体在运行时本来也会按字面显示——这一点早于本包。静态页回到单层实体，`app.js` 在写文本节点、占位符、alt 与标题之前先解码一次（`asText`）。构建后的页面里已没有 `&amp;nbsp;` 一类的双重转义；随本报告的提交再次发布站点之后，对线上页面与渲染结果做了复核（证据在随后的提交与交付目录里）。
- **报告提交之后进行的收尾**（它们的结果不可能写进本报告的这一次提交，证据在随后的提交 `evidence/wp-11b-fix3/online/` 与交付目录里）：含本报告页的最终线上核对（`scripts` 的 `fix3_final_online_check.py`：四个资产逐字节回环、站点数据文件、页面清单、Release 的摘要）、浏览器截图（首页、历史页、下载页、报告页）、wiki 同步（`tools/sync_wiki.sh`：83 个映射页、568 个链接 0 个死链是干跑的数字）、私密镜像同步（以最终公开提交的树为一个快照提交）。

## 十、Token 排查（只排查、不处理）

规约：只排查、不处理，不吊销、不生成、不更换。扫描工具 `tools/audit/token_trace_scan.py`（只读；输出里只有计数、对象 id 与路径，凭据形状的字面量只给长度与 last4）。两个时间点各扫一遍，范围相同：公开仓对象库（`git cat-file --batch-all-objects`，可达与不可达对象都算）加工作树、私密镜像裸仓的对象库、`download/`（Token 自己的目录排除）、本项目目录（Token 副本目录与 `.git/objects` 排除）、会话任务输出目录与会话配置目录。私密镜像的名字与地址在报告里脱敏。

| 范围 | 提交前（2026-12-25T15:13Z，`token-scan/report.txt`） | 收尾（2026-12-26T00:40–01:04Z，`token-scan/final/final-report.txt`） |
|---|---|---|
| 公开仓对象库 + 工作树 | 83,860 项 / 12,981 MiB：**Token 值不在** | 83,046 个对象、84,338 项 / 12,992 MiB：**Token 值不在** |
| 私密镜像对象库 | 22,178 个对象：**Token 值不在** | 22,901 项 / 2,362 MiB：**Token 值不在** |
| `download/`（排除 Token 目录） | 只在 Token 文件自身命中（经项目目录的同名路径进入范围） | 5,074 项：**不在** |
| 本项目目录（排除同上） | 同上 | 40,891 项 / 2,760 MiB：**不在** |
| 会话任务输出目录 | 模式命中（词 “Authorization”、一段 61 字符的 base64 字面量），Token 值不在 | 67 项：**不在**（任务输出目录在执行环境重启后只剩 67 个文件） |
| 会话配置目录 | 0 项 | 0 项 |

收尾这一次总计扫描 20,628,075,855 字节（19,672.5 MiB），结论行是 `KNOWN TOKEN VALUES FOUND: none (0 hit(s))`。两遍里公开仓与私密镜像的“模式命中对象”分别是 59 / 11 与 60 / 11 个，全部能从某个引用到达——命中的是文档、报告与脚本里的词 “Authorization” 和对请求头写法的文字描述（`shape=word`，或 27 个字符的“头的形式”字面量），不是任何 Token 的值。

**fix2 那次 `ps … args` 的界定（KI-WP11B-39，`token-scan/exposure-bound.txt`）。** 那次输出里的是 61 个 base64 字符，解码 45 字节：`x-access-token:` 加 Token 的前 30 个字符——全部落在 34 个字符的公开前缀之内；59 个字符的私密尾部在两遍扫描的全部范围里都没有出现。那段输出落在本机会话的任务输出文件里，不在任何仓库里。

**结论。** 按“Token 踪迹”的本义（Token 的值或可还原它的片段）：公开仓当前树与全历史、私密镜像、本地各目录里都**没有**；记录为**无踪迹**。唯一沾边的事实是上面那段公开前缀的 base64——它不构成可用的凭据，但它出现在过一次命令输出里，fix2 报告已就这一点建议用户考虑更换 Token（last4 W0F4）；是否更换由用户决定，本包不做任何处理。本包的推送、发布与 API 调用都只把 Token 放在请求头或 git 进程的环境变量里；两个本地推送辅助脚本已改为环境变量传入（KI-WP11B-39）。


## 十一、本地化

- 系统内字符串：本包新增的 L0 字符串（调度器自测那一行）有 en / zh 两份（`etc/i18n/l0/{en,zh}.json` 与 `core_lib_i18n_data.c`）；公开文档为简体中文并支持 i18n（本报告、发行说明的中文摘要、中文历史页、中文镜像）。
- 中文覆盖的缺口如实记在 KI-WP11B-41（见 §六）。
- 本地化与隐私扫描（`evidence/wp-11b-fix3/localization/`，2026-12-26T01:06Z，只输出计数）：已跟踪文件加新证据与本报告 5,061 个、84.7 MB，四个 Token 的明文命中 0、私密镜像名字 0；构建后的站点 3,913 个文件：0 / 0；发行说明与 Releases API 记录：0 / 0。名称扫描：24 份手册（本地，mode 600）的文件名在树（5,062 个文件）与站点（3,915 个）里相同的都是 0；规约文件名 0；形似 Token 的文件名 0；规约里 60 字符以上的 33 行在公开文本里逐字出现的 0 行。手册与规约没有上传到任何非本地位置。

## 十二、证据索引（`evidence/wp-11b-fix3/`）

| 目录 / 文件 | 内容 |
|---|---|
| `opening/` | 开工时的 Token 检查 |
| `ki/` | 三项内核修复的前后日志、两次探测、回退变体的 ISO sha256 |
| `precommit/` | 提交之前的四组件与回归链转录 |
| `website/` | 对账说明 |
| `token-scan/` | Token 踟迹扫描报告（已脱敏）、暴露范围界定（`exposure-bound.txt`）、自测 |
| `release/` | 推送日志、CI 粒度记录、四组件、ISO 重建比对、启动探测、`help -a`、截图记录、Release 记录与上传记录 |
| `release-chain/` | 发行 ISO 上的整条回归链 |
| `screenshots/` | 发行 ISO 的 BIOS / UEFI 截图（本版本的截图） |
| `evidence/website-facts/reconciliation.md` | 核对器的对账表 |
| `evidence/presentation-audit/` | 展示审计与中文镜像报告 |
| `release/upload/` | Release 497848140 的 API 记录、四个资产的上传与服务端摘要回读 |
| `online/` | 站点发布、`downloads/`、Pages 构建与第一次部署后的线上核对记录 |
| `token-scan/final/final-report.txt` | 收尾时的 Token 踪迹扫描（已脱敏） |
| `localization/` | 本地化与隐私扫描（计数） |

## 十三、如实声明

### 13.1 没有修、如实记录的

- KI-WP11B-24：其它驱动的等待路径没有逐一核对。
- 第一次修 KI-24 的那版（分发器开中断）造成的 shell 挂起没有根因；它已完全撤回。
- KI-WP11B-28：它就是 fix2 那一次——是推断。
- KI-WP11B-42：用户地址空间仍与内核共享已拆分的页表（范围决定）。
- KI-WP11B-40：WP-10c-fix1 的 Tag、Release 正文与资产互不一致，留给维护者。
- KI-WP11B-41：64 条已知问题的正文仍是英文，10 个已发布 Release 没有中文深度页。

### 13.2 只在 QEMU 上

所有动态验证都在 QEMU 上（pc、q35、`rtl8139`、e1000）；**真机一项都没有跑过**：MSI/MSI-X、多队列/RSS、四个 Realtek 代际都是源码级核对，真机待验。吞吐是 TCG 模拟下的实测。

### 13.3 过程中的差错

1. **行数数字先写错了一次。** 把 208,912 写进了提交（取自一份过期的 `stats.json`），发行构建的日志显示 208,906 之后才逐文件比对、找到口径的问题；两次 amend 都在推送之前，远端上只有改正后的 195,669（§五）。
2. **不带参数运行 `gen_api_docs.py`** 把 327 行的 `commands.json` 覆盖成 9 行；从提交恢复，并加了拒绝降级覆盖的检查。
3. **`153e60841` 没有自己的 CI run**：一次网络层失败的推送，加上一个失败后不停下的脚本（§七）。我停掉脚本时那次带两个提交的推送已经返回。
4. **Tag 推送距上一次提交推送只有 21 s**（规则针对提交；Tag 不触发 run），如实记录。
5. **执行环境在站点发布进行中重启了一次**：本地工作区成了新旧混合的状态——`.git` 回到约 85 分钟前（之后六个新提交的对象没了），一部分 scratch 文件与 `website/out`、`dist/` 回退；远端上的提交、Tag、Release 都完好。恢复：`git fetch` 取回已推送的提交并 `reset --hard` 到它，丢失的 scratch 文件按远端内容重建；被打断的那次发布在 gh-pages 上没有留下提交，重做了一遍。没有任何东西需要撤回。
6. **站点发布的 Token 文件。** `tools/publish_site.py` 从固定路径 `/tmp/.gh-token-pub` 读 Token；为发布我把 Token 文件链接到那个路径（软链接，不是复制），发布后删除。
7. **两次作废的发行构建。** 第一次在 `1038a45f0`（构建 674，变基之前的树）、第二次在 `9f02922a8`（构建 677，行数数字改正之前），都在推送之前作废；Tag 是本地重建的，远端上只有最终那一个。
8. **词典的示例**是在构建 670 的树上采集的（`tools/docs/cap_examples.py`，05:23–06:20 +0800）；该树与发行提交的系统源码逐字节相同（§开头的那条 diff），发行 ISO 上的 `help -a` 也与提交的清单逐行相同；没有在发行 ISO 上把 327 条示例重新执行一遍。
9. **fix3 的两页深度页**由脚本从 Release 记录、git 与证据文件写出，页面上每一个断言（Tag 提交的提交数、四个摘要、回归链的结论行）都由脚本核对；页面引用的“写本页时已跟踪的文件数”是那一刻的数目，收尾提交之后会多出线上核对的证据文件。
10. **私密镜像的名字**在本会话早先的工具输出里出现过 3 次（只在对话里；证据里已脱敏）。报告里不重复它。
11. **展示审计里的隐私词表扫描**有 4451 条历史命中（信息性；词表与扫描是早先包留下的）。
12. **门面页的实体被二次转义**（§九）：是我自己在 `153e60841` 里改静态回退文本时造成的，到线上核对才看见。
13. **草稿 Release。** 带认证的 Releases API 显示仓库里有 1 个草稿（`3.0.0-NAK`，历史行里一直有它）；本包没有创建或改动它。不带认证的查询看不到草稿，发行流程里那次 `fetch_release_index.py` 因此写出了 `draft: 0`——工具现在记录 `drafts_visible`。

### 13.4 没有跑的

- 没有在真机上跑任何东西（13.2）。
- 没有在发行 ISO 上重新执行词典的全部示例（13.3 第 8 条）。
- 线上核对的页面清单见 §九：用的是 HTTP 断言与下载回环，浏览器截图只做了首页与历史页（见证据）。

## 十四、需要用户决定的事

1. **是否更换公开仓的 Token**（last4 W0F4）：见 §十 的排查结果；本包按规约只排查、不处理。
2. KI-WP11B-40：是否更正 WP-10c-fix1 的 Tag / Release 正文 / 资产。
3. KI-WP11B-42：是否立项消除用户地址空间与内核共享的已拆分页表。
4. KI-WP11B-41：64 条已知问题的正文翻译、10 个 Release 的中文深度页。
5. 行数口径（KI-WP11B-43）：195,669 是按“生成数据块不计入”的原意重新枚举的结果；更早各包的数字含那 13,243 行，是否回改历史页由维护者决定。
6. 站点上清掉的 21 条旧版下载路径（更早各 Release 的资产）：是否恢复；GitHub Releases 上它们都在。
7. `3.0.0-NAK` 草稿 Release 是否保留。

## 十五、结论

规约点名的每一项都已处理或有记录：三项内核问题各以实测的根因修复，KI-WP11B-32 至 -43 记录了流程与数据方面的整改及仍未做到的部分；发行 `3.0.0-WP-11b-realtek-wired-nic-fix3`（构建 677）在 QEMU 的全部门禁上通过，四个资产在线且与本地逐字节相同，官网与文档的 232 项对账全过。真机待验的部分、无法核实的提交、未修的范围项与过程中的差错都写在上面。Token 的排查结果在 §十，是否更换由用户决定。
