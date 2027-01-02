# WP-11c-wired-nics-other（3.0.0-WP-11c-wired-nics-other）结项报告

规约：`WP-11c-wired-nics-other.md`（文档版本 2026-12-29；本地路径 `download/wp/`，mode 600，23935 字节，sha256 `68175731461caac9c7b48348eb98a0f4c7574e7a84343beef634d8322bfe143a`；归档在非公开仓库；没有进入任何远程公开仓库——文件名不在公开仓的任何提交里，其 49 个 24 字以上的片段在公开文本中出现 0 次，版本名 `3.0.0-WP-11c-wired-nics-other` 除外）。最后一次改动系统源码的提交 `0ac9da245`；发行提交 `cd8d1c1a8`（Tag `v3.0.0-WP-11c-wired-nics-other`，`git rev-list --count` = 694，+ 21 = **715**），ISO sha256 `6e3c16e089be0edecd0de963d5884c725e4842867a5cdbe088e9dfac2216b0bb`。本报告用简体中文写成；公开仓中的其余文档为英文或中英镜像。

## 一、结论一览

| 规格的验收项 | 结果 | 证据 |
|---|---|---|
| 同一工作包、不新开编号、构建号真实推导、四处一致 | 版本 3.0.0-WP-11c-wired-nics-other，构建 715（发行提交的 `git rev-list --count` 为 694，+ 21）；内核横幅、安装器、更新清单与官网写同一个版本与构建号（`tools/check_version_parity.sh`、`update.json`）；没有 WP-11d，没有新的工作包编号 | `evidence/wp-11c-wired-nics-other/release-build.txt`、`release-chain.txt` |
| 四大厂商全部芯片族覆盖；存量四原则落实；逐族盘点 | Broadcom（tg3、bnx2、bnx2x）、Qualcomm Atheros（atl1、atl1c、atl1e、alx）、Marvell（sky2）与 Aquantia（atlantic）、ASIX（AX88772 / AX88179）逐族盘点并裁决；合规存量（tg3 数据通路）复用并补齐，不合规存量（`other` 驱动里的占位分支）解耦重构，基线没有的家族新建。**例外如实申报：bnx2x 只做到识别、固件文件校验与只读共享内存阶段，数据通路没有实现**（台账第 83 条，未修） | `docs/reports/WP-11c-wired-nics-other-存量驱动盘点报告.md`；§3.2、§10.1 |
| 手册依据合规：A 级优先，B 级记录 A 级尝试过程与原因 | tg3 的 MSI / MSI-X 以 Broadcom《BCM57785 Family Programmer's Guide》为据（A 级）；ASIX AX88179 的硬件层以其数据手册为据（A 级，不含寄存器编程模型）；其余家族逐个记录了 A 级的搜索渠道、查询与结果，均不可得，采用 B 级（Linux 6.12.124 驱动的硬件事实），逐条带 `file:line`，标注真机待验；没有把 B 级写成 A 级 | `…-驱动官方手册与B级依据查证记录.md` |
| 无 QEMU 模型的芯片族：源码审查、源码合规证明、Linux 驱动对比、真机待验 | 九个家族逐项对照寄存器、位域、初始化顺序与状态机；13 个驱动文件 Apache-2.0 头、0 处 GPL 字样、0 处硬编码指针地址；对比记录逐项列出一致与不一致及其依据 | `…-源码合规证明.md`、`…-Linux驱动对比记录.md`；台账第 78、79、80、84、86、88 条（真机待验）、第 91 条（环境限制） |
| MSI/MSI-X、多队列/RSS 按芯片实际能力实现；不支持的注明不适用 | tg3、alx、bnx2（单向量）、atlantic 经 WP-09a 总线层申请 MSI-X / MSI 并带 INTx 回退；atlantic 在 MSI-X 下运行 4 个 ring pair 并编程 RSS（哈希键、64 项重定向表）；bnx2 多向量 RSS、alx / atl1e 的 RSS 导向、bnx2 的 SerDes 型号没有实现，登记为未修（第 81、82、90 条）；atl1 没有 RSS 寄存器，注明不适用。全部为源码级审查，真机待验 | `…-源码合规证明.md`；台账 |
| 全功能实现；网络栈联合与吞吐压测对可模拟设备真实通过 | 可模拟网卡（`e1000`、`rtl8139`）上 DHCP、ARP、DNS、ICMP、UDP（抓取帧校验和全部有效）、TCP、HTTP、HTTPS 8/8、SSH ALL PASS；单流 64 MiB 与 4 × 16 MiB 字节校验各 100%。本包没有修改任何测试脚本；回归链第一次运行时严格矩阵与 SSH 套件在环境问题下如实报告 RED 与非零退出（没有假 PASS），其余步骤的 PASS 行取自脚本的实际检查输出 | `evidence/wp-11c-wired-nics-other/release-regression.txt` |
| 总线与框架对接正确；ASIX 接口预留 | 七个 PCI 家族经 `drv_net_wp11c.c` 复用 WP-09a 的 PCI / MSI 接口并以 `OC_DRIVER_DECL` 注册到 WP-08；ASIX 驱动做到设备逻辑层，传输接口按 NAK 规范预留给 WP-14 的 USB 栈 | `ocos/drivers/net/drv_net_wp11c.[ch]`、`drv_net_asix.c`；盘点报告第 7 节 |
| 父项因果链内深层问题在本包解决 | 发布链上的三处缺陷在本包发现并修复：fix5 收尾文档带 15 处边界保留词（第 92 条）、站点边界扫描没有扫描任何文件（第 93 条）、下载页历史下载表在 fix5 发版时没有重新生成（第 94 条） | `KNOWN_ISSUES.md`；§3.7 |
| 问题台账按新命名完整登记，旧编号映射完整，状态多样一致 | 台账 169 条：已修复 135、已关闭 10、真机待验 12、环境限制 4、未修 8；本包新增 18 条（第 77 至 94 条）；`issue_ledger.py check` ALL MATCH | `docs/data/issue_ledger.json`、`KNOWN_ISSUES.md` |
| 全量回归 33/33 + 严格矩阵双绿 + dhtest 合规 | 发行 ISO（构建 715）上 L1 电池 33/33 × 3（pc、q35、rtl8139）、严格矩阵四轨全绿、全量门禁 35/35 × 2、dhtest 5/5；四组件 0 error 0 warning | `release-regression.txt`、`release-build.txt` |
| 上传边界与仓库中立 | 公开仓只有代码、公开文档与记录文件；手册、完整日志、串口证据、控制台截图、规约与内部记录只在本地与非公开仓库；公开树边界扫描 0 命中，构建出的站点 3790 个文件 0 命中；两枚凭据的值在 15,010 MiB 的扫描对象中出现 0 次 | `release-boundary-scan.txt`、`release-chain.txt` 第 8、9 节 |
| 发版闭环、CI 绿 | Tag 之前的四个提交与 Tag 之后的一个提交逐个推送，五次工作流运行全部 `success`；Tag、Release（4 个资产的服务端摘要与本地相等）、官网、历史页、Docs、Wiki 均已更新；非公开仓库镜像在收尾时同步（记录在 `release-chain.txt` 第 10 节）；线上核对见 §六 | `release-chain.txt` |
| Token 只排查不处理 | 两枚凭据的值命中 0；报告只写尾号；没有更换、生成、吊销任何凭据 | §七 |

## 二、提交清单与 CI

| 提交 | 内容 | 工作流运行 |
|---|---|---|
| `0ac9da245` | 九个家族的驱动与共用子层（`drv_net_wp11c.[ch]`、`drv_net_dma.h`），tg3 补齐，`other` 驱动的占位分支删除，四份记录，台账第 77 至 91 条，Intel 与 Realtek 有线网卡驱动改以 `-Os` 编译 | 53349825268 success |
| `2a7c6aade` | 版本号 3.0.0-WP-11c-wired-nics-other | 53349946265 success |
| `f2ce13b10` | fix5 收尾文档的边界措辞（第 92 条） | 53350074196 success |
| `cd8d1c1a8` | 发行数据；站点边界扫描修复（第 93 条）——Tag 所在提交 | 53350200681 success |
| `a6e1c93f7` | 官网与历史数据、本版历史页 | 53351506572 success |
| 承载本报告的提交 | 结项报告、公开记录文件、台账第 94 条、下载页历史下载表、历史页收尾节 | 见 `release-chain.txt` 第 10 节 |

每个提交单独推送，间隔不少于 65 秒；作者均为 `cubestudio-dev <cubestudio@qq.com>`。Tag 之后的提交只含文档、站点数据、证据记录与工具，`0ac9da245` 之后系统源码没有改动，四个资产即 Tag 所在提交上的构建。

## 三、核心要求逐项

### 3.1 包号、版本与构建号

构建号由 `git rev-list --count HEAD` + `OC_KERNEL_BUILD_OFFSET`（21）推导：发行提交 694 + 21 = 715，大于 704。发行资产来源记录（`dist/asset-source-3.0.0-WP-11c-wired-nics-other.txt`）写明提交 `cd8d1c1a8`、工作树干净、构建 715。`tools/release_checks.py record` 在干净的发行提交上运行，`tag` 检查在推送 Tag 之前通过。

### 3.2 存量四原则与芯片族覆盖

| 厂商 | 家族 | 基线 | 本包结果 | 依据等级 | 真机待验 / 未修 |
|---|---|---|---|---|---|
| Broadcom | tg3（BCM57xx / 58xx / 59xx） | 数据通路已有 | 57 项 PCI 标识、MSI / MSI-X（经总线层）、INTx 回退与所有权检查、队列与中断查询接口 | A 级（BCM57785 家族手册）；早期型号 B 级 | 第 78 条 |
| Broadcom | bnx2（BCM5706 / 5708 / 5709 铜口） | 无 | 新驱动；固件文件从 `/config/firmware/` 读取 | B 级 | 第 80 条；SerDes 型号第 81 条、多向量 RSS 第 82 条未修 |
| Broadcom | bnx2x（BCM5771x / 578xx） | 无 | 识别、固件文件校验、只读共享内存阶段（bootcode、固件版本、MAC、链路状态）；**数据通路未实现** | B 级 | 第 83 条（未修） |
| Qualcomm Atheros | atl1 / atl1c / atl1e / alx | 占位分支 | 四个独立驱动 | B 级 | 第 79 条；alx / atl1e 的 RSS 导向第 90 条未修 |
| Marvell | sky2（Yukon-2，43 个标识） | 占位分支 | 新驱动 | B 级 | 第 84 条；LED / AFE 修正第 85 条未修；11AB:4320（第一代 Yukon）不在家族清单内，第 89 条 |
| Aquantia | atlantic（AQC1xx） | 无 | 新驱动；MSI-X 下 4 个 ring pair + RSS | B 级 | 第 86 条；A0 / AQC113 及之后 / 固件 1.x 第 87 条 |
| ASIX | AX88772 / AX88179（USB） | 无 | 源码级实现，传输接口预留给 WP-14 | AX88179 硬件层 A 级，其余 B 级 | 第 88 条 |

驱动源码规模（行）：bcm57xx 1305、bnx2 1146、bnx2x 185、atl1 807、atl1c 941、atl1e 819、alx 1120、sky2 966、atlantic 690、asix 315、wp11c 116 + 头文件 53。QEMU 10.0.13 对这些芯片都没有设备模型（第 91 条，环境限制），因此没有一款在模拟器里跑过数据通路。

### 3.3 手册依据（A 级 / B 级）

A 级手册两份：Broadcom《BCM57785 Family Programmer's Guide》57785-PG106-R（第 217 页 MSI-X 向量模式、第 522 页 MSI 模式寄存器，用于 tg3 的消息中断）与 ASIX《AX88179 Datasheet》v1.3.1（引脚、EEPROM / eFuse 映射，用于硬件层；不含寄存器级编程模型）。两份手册归档在非公开仓库，不入公开仓。其余家族的 A 级尝试逐个记录了日期、搜索渠道、查询词与结果（只命中用户指南、厂商支持页与经销商页面，没有寄存器级手册），然后才采用 B 级。B 级依据是 Linux 6.12.124 驱动源码中的硬件事实（寄存器地址、位域、初始化顺序、固件文件名），每条带 `file:line`；没有复制任何 GPL 代码（源码合规证明的机械检查：13 个文件 Apache-2.0 头、0 处 GPL 字样）。

### 3.4 MSI/MSI-X 与多队列/RSS

中断申请统一在 `wp11c_irq_setup`：有 MSI-X 能力时申请一个 MSI-X 向量，否则申请 MSI，两者都失败时回退到 INTx；tg3 的消息中断模式寄存器按手册编程（MSI 与 MSI-X 同样置位 one-shot 禁止位；只有多向量时才置多向量位），INTx 模式下处理函数先查所有权位再应答。atlantic 的 RSS：RSS 控制寄存器设为 8 个流量类、2 位索引，写入哈希键（40 字节，按字交换字节序）与 64 项重定向表，再把 4 个 ring pair 映射到队列；发送按队列轮转，接收按队列轮转收取。以上均为源码级审查，真机待验。bnx2 在参考驱动里的多环 RSS、alx / atl1e 的 RSS 密钥寄存器没有编程（第 82、90 条）；atl1 没有 RSS 寄存器，注明不适用。

### 3.5 总线、框架对接与 ASIX 接口预留

七个 PCI 家族共用 `drv_net_wp11c.c`（BAR0 映射、PCI 使能、设备查找、中断申请、注册横幅），不重复实现总线层已有的能力；DMA 内存分配在 `drv_net_dma.h`（4 GiB 边界检查）。所有驱动以 `OC_DRIVER_DECL` 注册到 WP-08，向网络栈提供标准收发接口，并提供队列/RSS 与中断模式的查询接口（供诊断与压测）。ASIX 驱动实现厂商请求封装、PHY 访问、收发头编解码，传输函数由 USB 栈提供（WP-14），接口按 NAK 规范命名；在没有 USB 栈的树里编译通过，探测时如实报告等待传输层。

### 3.6 父项因果链内的深层问题

- 第 92 条：fix5 的结项报告、历史页与发布链记录带有 15 处边界扫描保留词（凭据文件名前缀、环境词语、库名），在发版构建运行扫描时发现，措辞已中立化。
- 第 93 条：站点边界扫描（`tools/audit/scan_internal_env.sh --root website/out`）扫描了 0 个文件——被 `.gitignore` 忽略的构建目录整体进入了忽略清单；已修复为只在扫描根即仓库根时使用忽略清单，本版站点 3790 个文件 0 命中。
- 第 94 条：下载页的历史下载表在 fix5 发版时没有重新生成（表列 6 个版本 26 行，历史下载区实际 7 个版本 31 条路径）；本版按 gh-pages 树与 Releases 列表重新生成（36 行，原 26 行不变），副标题改为陈述规则。
- 本包自己的过程缺陷（§10.3）都在包内修正，没有带入发行提交。

### 3.7 问题台账

台账数据源 `docs/data/issue_ledger.json`，命名 `WP-[所属]-P[等级]-[序号]-[摘述]-[状态]`（在后续包发现的写作 `WP-[所属]_WP-[发现]-…`）；旧编号映射由 `issue_ledger.py resolve` 对新旧编号都应答；`issue_ledger.py check`：ALL MATCH - 169 issues (135 fixed, 34 open, reserved, closed or limited)。本包 18 条：第 77 条（`other` 驱动占位分支注册为可用网卡，已修复）、第 78、79、80、84、86、88 条（六个家族真机待验）、第 81、82、83、85、87、89、90 条（未修）、第 91 条（环境限制）、第 92、93、94 条（发布链缺陷，已修复）。

### 3.8 上传边界与仓库中立

公开仓：代码、公开文档、记录文件（`evidence/wp-11c-wired-nics-other/` 四个文本文件，只记事实与数字）。不入公开仓：两份手册、完整日志（发行构建 2.4 MB、`make all` 2.1 MB 等）、串口证据、抓取帧、两张控制台截图、规约、内部记录——它们在本机证据目录与非公开仓库。公开树与构建站点的边界扫描 0 命中（§八）。规约文件名不在公开仓任何提交中。

### 3.9 网页与文档真实性

历史页（中英）、历史索引、当前版本页、站点历史数据、`README` 与中文镜像、`INTERFACES.md`、`MANIFEST.md` 由数据文件重新生成或对照数据文件核对，没有手抄的数字；`gen_history_data --check` OK（130 行）。README 中英保留“该项目由 AI 辅助开发”声明。中英镜像 `zh_mirror_check.py` ALL MATCH（247 个条目）。

### 3.10 子代理参与

子代理只做了资料整理：sky2、atlantic 两个家族的寄存器事实清单，以及 bnx2x 的事实清单（667 行，逐条带 `file:line` 引用）。全部驱动代码、四份记录、本报告与发布链操作由执行本包的会话完成；子代理没有接触任何凭据。本包没有使用子代理做译文抽查；中文镜像由翻译记忆生成并经 `zh_mirror_check.py` 机械核对，新写的第 94 条中文由执行会话自译。子代理的调用次数没有逐次记录，这里只陈述可核对的内容。

### 3.11 关键流程

- 中断：探测 → 读取 MSI / MSI-X 能力 → `wp11c_irq_setup`（MSI-X → MSI → INTx）→ 驱动自己的消息中断寄存器编程 → 处理函数（INTx 先查所有权）。
- atlantic 多队列：复位 → MAC 从 eFuse 读取 → `aq_rss_set` 写哈希键与重定向表 → 环映射 → 每队列收发 → 轮转调度。
- bnx2：探测 → 固件文件校验 → 从 `/config/firmware/` 读取固件 → 芯片复位与环初始化（SerDes 型号在探测时拒绝）。
- bnx2x：探测 → 固件文件校验 → 读取共享内存（MCP 状态、bootcode、固件版本、MAC、链路状态）→ 如实报告数据通路未实现。

## 四、数据真实性：数字从哪里来

| 数字 | 来源 |
|---|---|
| 构建 715 | `git rev-list --count` 于 `cd8d1c1a8` = 694，Makefile 偏移 21 |
| 四个资产的字节数与 sha256 | 本地文件计算；与 Release 的服务端摘要、下载区逐字节比对 |
| 回归 33/33、35/35、四轨、8/8、5/5 | 各脚本的输出行（`release-regression.txt`） |
| 吞吐 100% | `nic_thru` 每流 `rx = want, corrupt = 0` |
| 行数 203,991 / 文件 910 | 发行提交的 `docs/data/stats.json`（收尾提交的数字见重新生成后的同一文件） |
| 台账 169 = 135 + 10 + 12 + 4 + 8 | `issue_ledger.py check` |
| 扫描 15,010 MiB、0 次 | `tools/audit/token_trace_scan.py` 的汇总行 |
| 站点扫描 3790 个文件、0 命中 | `tools/audit/scan_internal_env.sh` 的汇总行 |

## 五、全量回归

发行介质 `opencube-3.0.0-WP-11c-wired-nics-other.iso`（构建 715）上：

- L1 电池 33/33：pc、q35、rtl8139 各一次。
- 严格矩阵：pc + q35、BIOS + UEFI 四轨全绿，每轨运行一个 L1 程序。
- 全量门禁 35/35：e1000 与 rtl8139 各一次。
- 协议（rtl8139）：DHCP、ARP、DNS、ICMP、HTTP（wget 保存 17960 字节）、TCP 统计；抓取帧 `frames=5 bad_ip=0 bad_l4=0`。
- 吞吐：单流 64 MiB `rx=67108864 want=67108864 corrupt=0`；4 × 16 MiB 每流 `corrupt=0`。
- HTTPS 8/8、SSH 五项检查 ALL PASS、dhtest 5/5。
- 四组件从头重建 0 error 0 warning。

发行构建脚本的那次运行：前四道门禁通过，在第 5 步发布数据处因历史数据检查过期停止（EXIT=1），其余步骤逐项运行并记录；在收尾提交上的从头到尾完整运行记录在 `evidence/wp-11c-wired-nics-other/release-chain.txt` 第 10 节。详细事实见 `release-build.txt` 与 `release-regression.txt`。

## 六、发版闭环

- 推送与 CI：§二。推送 Tag 之前 `release_checks.py tag` 通过。
- Tag：`v3.0.0-WP-11c-wired-nics-other` → `cd8d1c1a8`，2027-01-02T20:04:22Z 推送；注解对象 `9237b1b0`。
- Release：id 508022588，发布于 2027-01-02T20:04:35Z，四个资产的服务端摘要与本地文件相等（4/4，回读）。正文为发行说明（中英）。
- 官网：以 `a6e1c93f7` 的树发布，gh-pages `02b45d64e` → `382c164e1`（1309 个条目，4010 个对象保留，没有清理；建树时接口两次回答 Server Error 后成功）；Pages 构建运行 53353197453 success；线上站点写明本版本与构建 715。收尾提交的发布与最终线上核对记录在 `release-chain.txt` 第 10 节。
- 下载区：本版四个资产与 ISO 的 `.sha256` 以对象写入（gh-pages `d492362d0`）；`tools/archive_downloads.py` 把 fix5 的五个文件写入历史下载区并按双命名在当前区保留一个周期（gh-pages `17be99772`）；历史区现为 8 个版本 36 条路径，当前区 10 个文件。
- 线上核对（第一次发布之后，2027-01-02T20:37:59Z）：远端 HEAD 与本地相同；Tag 所指提交的运行 success；下载区四个资产 HTTP 200 且与暂存文件逐字节相同；校验文件与生成文件相同；`update.json` 两份副本逐字节相同，线上四个数据文件与树中文件相同；`site-data.js` 的数字（327 条命令、20 个类别、239 个 L1SVC 操作、127 项接口声明、203,991 行、910 个文件）与 `docs/data/*.json` 一致；36 条历史下载路径全部 200；Wiki 仓库头 `384c90b59`。
- ISO 回环：发行 ISO 在 QEMU 中启动（BIOS 与 UEFI），`checkupdate` 对线上更新源回答 `Current version is up to date.`，两种模式 PASS，没有提供任何包。
- Wiki：`tools/sync_wiki.sh` 推送 166 页（83 × 中英），578 条站内链接 0 死链。
- 非公开仓库镜像：收尾时同步（`release-chain.txt` 第 10 节）。

## 七、凭据排查（只排查、不处理）

- 两枚凭据的值在公开仓对象库与工作树（96,051 + 3,821 项）、构建产物（8 项）与本机证据目录（32 项）中出现 0 次，扫描内容共 15,010 MiB；报告只写尾号（公开仓 W0F4，非公开仓库 nWFk）。
- 凭据只经文件与请求头传递，从不出现在命令行与输出里；发布工具之一（`tools/publish_site.py`）从一个固定的临时路径读取凭据，运行前后由本会话以权限 600 的副本放入与删除。
- 推送与排查过程中没有打印认证头或完整凭据值。fix5 报告记录的凭据相关事项保持原状；本包没有更换、生成、吊销任何凭据。

## 八、本地化与扫描

- 公开文档为英文并以翻译记忆生成中文镜像：`zh_mirror_check.py` ALL MATCH（247 个条目，247 个条目逐条比对编号、状态与内容）。
- 边界扫描：公开树 `tools/audit/scan_privacy.sh` 0 命中；构建站点 `tools/audit/scan_internal_env.sh` 3790 个文件 0 命中（发行树）；收尾树与收尾站点的扫描结果见 `release-boundary-scan.txt`。
- 凭据痕迹扫描的工具列出的命中都是关键字形状（文档与工具源码中的命令形状、扫描器自己的模式）；其中 3 处“字面量”形状是旧版 fix5 结项报告里“bearer”之后的 9 个汉字（27 字节），已核实不是凭据。

## 九、证据索引

公开仓（记录文件）：

- `evidence/wp-11c-wired-nics-other/README.md` — 目录说明。
- `evidence/wp-11c-wired-nics-other/release-build.txt` — 发行提交、门禁、四组件重建、版本一致性。
- `evidence/wp-11c-wired-nics-other/release-regression.txt` — 发行 ISO 上的回归链、协议、吞吐、ISO 回环。
- `evidence/wp-11c-wired-nics-other/release-chain.txt` — 推送与 CI、Tag、Release、官网、下载区、线上核对、Wiki、凭据痕迹扫描、边界扫描、收尾。
- `evidence/wp-11c-wired-nics-other/release-boundary-scan.txt` — 边界扫描记录。
- `docs/reports/WP-11c-wired-nics-other-存量驱动盘点报告.md`、`…-驱动官方手册与B级依据查证记录.md`、`…-源码合规证明.md`、`…-Linux驱动对比记录.md`。
- `docs/history/3-0-0-wp-11c-wired-nics-other.md` 与 `docs/zh/history/3-0-0-wp-11c-wired-nics-other.md`。

本机与非公开仓库（不入公开仓）：发行构建与各组件的完整日志、回归链各步的完整日志、抓取帧 `guest_net.pcap`、串口证据、两张控制台截图（BIOS 与 UEFI）、两份手册、规约、事实清单、本包的本地辅助脚本。

## 十、如实声明

### 10.1 没有实现的

- **bnx2x 的数据通路**（第 83 条）：BCM5771x / 578xx 的收发需要固件文件的初始化操作解释器、ILT/CDU 表与 SPQ/EQ 的 ramrod 流程，参考驱动的这一部分规模远超本包其余家族之和；本包实现了识别、固件文件校验与只读共享内存阶段，并写明可行性与工作量记录。这是“全部芯片族覆盖”一项的例外，需要用户决定（§十一）。
- bnx2 的 SerDes 型号（第 81 条）与多向量 RSS（第 82 条）；alx / atl1e 的 RSS 导向（第 90 条）；sky2 按芯片的 LED / AFE 修正（第 85 条）；atlantic 对 A0 / AQC113 及之后 / 固件 1.x 板卡的支持（第 87 条）；ASIX 的 USB 传输（第 88 条，等 WP-14）；Marvell 11AB:4320 不在家族清单内（第 89 条）。

### 10.2 只在 QEMU 上

本包新增的全部驱动代码没有在真实硬件上运行过，也没有在模拟器里运行过（没有设备模型）；MSI / MSI-X 与 RSS 的实现是源码级审查。网络栈与吞吐套件只在可模拟的 Intel 与 Realtek 网卡上运行。吞吐工具打印的速率（16.0 与 21.3 MiB/s）是 TCG 模拟器下的实测值，不代表硬件。

### 10.3 过程中的差错（均已修正）

1. 发行构建脚本在第 5 步停止（历史数据检查过期），脚本没有在发行提交上从头到尾再跑一遍；在收尾提交上补跑了完整的一次（`release-chain.txt` 第 10 节）。
2. 推送辅助脚本第一次推送 Tag 之后的提交时把过滤器的退出码当成 git 的退出码（打印 rc=0，实际连接被 TLS 库接收错误中断）；脚本的下一行“CI: NO RUN”暴露了这一点，脚本已改正并重推成功。
3. Release 上传辅助脚本第一次给资产拼接上传地址时多加了主机名（HTTP 404）；改正后续传，Release 没有重建。
4. 写下载区的本地辅助脚本在 dry-run 模式下已经把五个 blob 发送出去（未被任何树引用）；脚本的 dry-run 已改为不发送任何内容。这五个对象就是公开的发行资产。
5. 回归链第一次运行时严格矩阵因固件目录参数错误全部 RED、SSH 套件因缺少 Python 依赖立即退出；两者都是环境问题，修正后逐项重跑通过。
6. 以脚本批量编辑时改坏了 tg3 的一行宏定义（已修复）；atlantic 的单播过滤数量写成 38（按寄存器上限改为 33）；合规证明里有几处引用没有逐一核对函数名与路径（已换成核对过的）。
7. 第一次截图时输入了不存在的命令（`l1 hello`），画面留下一行“command not found”，已用正确命令重拍。
8. 下载页历史下载表的缺口（第 94 条）是 fix5 发版时留下的，在本包发现并修复。

### 10.4 没有跑的、没有核对的

- 没有真机；没有 bnx2 / bnx2x 的固件文件（参考驱动同样要求外部固件），因此 bnx2 连“加载固件”这一步也只在源码层面成立。
- 发行 ISO 上的 `help -a` 现场采集比对与多次启动探测（fix5 做过的两项附加检查）本包没有做。
- 子代理的调用次数没有逐次记录；§3.10 只陈述可核对的内容。
- 第 94 条修复后的下载页在承载本报告的提交发布之前没有在线核对；最终核对记录在 `release-chain.txt` 第 10 节。

## 十一、需要用户决定的事

1. **bnx2x 数据通路**：是否立项后续工作包实现（可行性与工作量记录在《源码合规证明》第 8 节与本机的事实清单），还是接受本版只做到识别与只读阶段。
2. **bnx2 多向量 RSS 与 SerDes 型号、alx / atl1e 的 RSS 导向**：是否在后续包补齐。
3. **真机验证**：六个家族（tg3、bnx2、Atheros 四款、sky2、atlantic、ASIX）需要真实硬件；请指明可用的硬件与验证安排。
4. **下载区写入工具**：本版写入下载区的是本地辅助脚本；是否把它整理为项目工具（与 `tools/archive_downloads.py` 配套），以免下次发版再写一次。
5. **发布构建脚本**：是否在第 5 步的历史数据检查过期时给出更明确的提示（本包在此停止过一次）。

## 十二、结论

WP-11c-wired-nics-other 的交付物已入库并发布：九个家族的驱动源码、四份逐族记录、公开证据记录、结项报告；版本 3.0.0-WP-11c-wired-nics-other（构建 715）的 Tag、Release、官网、历史页、Docs 与 Wiki 已更新并通过线上核对；全量回归在发行 ISO 上真实通过；上传边界与凭据排查合规。没有做到的是 bnx2x 的数据通路与本节之外列出的未修项，以及所有新家族的真机验证——这些都在台账中如实登记，等待用户决定。
