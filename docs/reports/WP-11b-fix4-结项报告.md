# WP-11b-fix4（3.0.0-WP-11b-realtek-wired-nic-fix4）结项报告

规约：`WP-11b-realtek-wired-nic-fix4.md`（文档版本 2026-12-26，补充整改包；本地路径 `download/wp/`，mode 600，sha256 `77f3de2ee7fca5234ae92697e808184d20d09f4e83c10037aad40b33abcd8328`，没有进入任何远程仓库）。被测的系统源码提交 `91924c834`（KI-42 的内核修复与 `vmkernelpt` 的检查；内核、驱动、服务、ring-3 程序自该提交起到发行提交没有改动：`git diff 91924c834 45d2af1e9 -- ocos ocbl ocire ocse include interface etc` 为空），发行提交 `45d2af1e9`（Tag `v3.0.0-WP-11b-realtek-wired-nic-fix4`，`git rev-list --count` = 667，+ 21 = **688**），ISO sha256 `3247cee3bf4d3e698c664e56ae8c5b1d7eb1cbdc7dedbb0ba8d2b253061885bf`。报告写于 2026-12-26（UTC+8），在最后一次站点发布与最终线上核对之前；随后的核对结果在 `evidence/wp-11b-fix4/online/` 的后续记录里（§九）。下面的每个数字都可以在 `evidence/wp-11b-fix4/` 或正文明示的命令输出里找到；找不到出处的写法没有采用。

## 一、结论一览

| 规格的验收项 | 结果 | 证据 |
|---|---|---|
| WP-10c-fix1 已按新命名立项、记录、标注，旧资产未修改 | 已立项：`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Reserved`；两种语言的深度页与摘要各有一条登记；本包前后两次 Releases API 快照逐字段比对无差异 | `evidence/wp-11b-fix4/wp10c-fix1/` |
| KI-42 已立项并完成评估与处理 | 已修复（`WP-11b-P0-42-…-Fixed`）：修复前内核页表里有 224 个 USER 叶项，ring-3 探测程序能读内核线程栈页；修复后为 0，读取触发缺页 | `evidence/wp-11b-fix4/ki42/` |
| KI-41 中文补齐完成，中英对照一致 | 已关闭：64 条英文正文全部译出；中文历史页 127 = 127；对照检查 ALL MATCH（发行提交时 203 个条目，收尾时 206 个） | `evidence/wp-11b-fix4/zh/` |
| 历史页全站行数统一 | 已统一且随事实源：先统一到 195,669 行 / 896 文件；发行构建重新枚举后全站为 195,834 行 / 896 文件；校验 ALL MATCH（266 页、149 个规模行、512 个摘要字段）。**与规格字面的 195,669 不同，见 §十二** | `evidence/wp-11b-fix4/caliber/` |
| 21 条旧下载路径恢复，历史下载区可达 | 已恢复到 `downloads/archive/<版本>/<资产>`（同一批 git 对象，21/21）；本版成为当前版本后上一版 fix3 的 5 个站点文件也移入，共 26 条路径 HEAD 全部 200；逐字节回环 21/21 与 Release 资产摘要相同，fix3 的 4 个资产流式下载后摘要相同 | `evidence/wp-11b-fix4/downloads/`、`online/` |
| 3.0.0-NAK 草稿保留并移入历史记录 | 保留、未删、资产未动；两种语言的深度页、历史索引与侧栏登记为草稿；KNOWN_ISSUES 第 53 条写明平台限制 | `evidence/wp-11b-fix4/nak-draft/` |
| 问题命名规范写入 NAK 文档，全部条目迁移，映射完整，无遗漏 | `docs/dev/naming-nak.md`“问题命名”一章（中英两版）；台账在发行提交时 127 条、收尾时 135 条（WP-11b-realtek-wired-nic-fix5 之后 `main` 上为 137 条：已修复 118、已关闭 10、真机待验 6、环境限制 3，无已立项（未修）条目），107 条带旧编号；`issue_ledger.py check` ALL MATCH | `evidence/wp-11b-fix4/ledger/` |
| 全量回归、协议联合、吞吐压测真实通过 | 提交前 15 步全部通过；发行构建 688 上四组件 0 error 0 warning、15 步全部通过 | `precommit*/`、`release-chain/` |
| 发版闭环完成，版本与构建号正确 | 3.0.0-WP-11b-realtek-wired-nic-fix4，构建 688（`git rev-list --count` 在发行提交 `45d2af1e9` 为 667，+ 21）；Tag 已推送；Release id 498172165，四个资产的服务端摘要与本地文件相等；站点第一次发布后线上核对 ALL MATCH | `evidence/wp-11b-fix4/release/`、`online/` |
| 手册/Token 本地化扫描通过；本补充规约未入库任何远程 | 四个 Token 明文命中 0（六个范围，20,005.3 MiB）、私密镜像名 0、手册文件名 0、规约逐行命中 0；规约文件名不在树与站点里 | `localization/`、`token-scan/` |

## 二、提交清单与 CI

基点 `df253a9be`（fix3 的收尾提交，`git rev-list --count` = 659；开工时工作树干净、HEAD 与它对应）。八个提交逐个推送（`git push <提交>:refs/heads/main`，间隔 67 至 98 s），每次推送一个工作流运行（`.github/workflows/build.yml`：`-Werror` 下 `make all`、产物校验、`make clean` 不留残留；CI 只编译、不启动）：

| # | 提交 | 内容 | 以它为头的 CI run |
|---|---|---|---|
| a | `91924c834` | KI-42：用户地址空间不再写内核页表；`vmkernelpt` 的 KI-42 检查 | 51916183616 success |
| b | `bfbbc22cf` | 问题台账与新命名、NAK 规范页、已知问题中文正文、中英对照检查 | 51916353548 success |
| c | `e22139105` | 历史页统一行数（195,669）、引用标记修复、中文历史页页页对应、WP-10c-fix1 登记、NAK 草稿 Release 的状态行 | 51916520179 success |
| d | `2d9ec2c40` | 历史下载区（21 条路径）与发布器；五个版本的历史行 ISO 链接指向归档副本 | 51916630452 success |
| e | `5fd64ffe0` | 台账第 51、52 条；提交前回归证据；提交前扫描 | 51916739101 success |
| f | `f2c49bfcf` | 版本号 3.0.0-WP-11b-realtek-wired-nic-fix4（Makefile、README 中英） | 51916856927 success |
| g | `61991b6af` | 事实源 195,834 行 / 896 文件；全站各面随之刷新；占位门禁豁免式的反引号 | 51916989631 success |
| h | `45d2af1e9` | 台账第 52 条说明里的路径写成代码片段（文档站把它当成未闭合标签）；**Tag 所在提交** | 51917103775 success |

**8 次全部 `success`**（2026-12-26 07:34 至 07:46 UTC）。第一次推送（07:26:20Z，八个提交一条命令）在 TLS 层失败（`GnuTLS recv error (-110)`，rc = 128），没有任何内容到达远端（随后经 API 读回，远端 `main` 仍是 `df253a9be`）；本仓库的传输改为 HTTP/1.1（`git config http.version HTTP/1.1`），提交改为逐个推送。记录：`release/push-log.txt`、`release/ci-runs.txt`、`release/ci-granularity.txt`。

Tag 之后的提交（均只含文档、证据与站点数据，系统源码没有改动）：`bcf75d657`（发行证据与 CI 记录、台账第 53 条、NAK 草稿在历史索引里的状态；CI run 51919739694 success）；承载本报告的提交及其后的线上核对提交，其推送与 CI 记录在 `release/push-log.txt` 与 `release/ci-granularity-final.txt`。

## 三、六项范围逐项

### 3.1 WP-10c-fix1 立项与记录（规格 4.2）

新编号 `WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Reserved`（旧编号 KI-WP11B-40），归属 WP-10c，由 WP-11b 发现。事实（本包复核，只读）：

- Releases API：Release id 480513342，标签 `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1`，正文是基础包的原文（构建 599、L1 30/33），五个资产却是构建 601。
- git：标签指向返工提交的父提交（`e17890d81`，返工为 `52a0f600d`）。
- 启动已发布的 ISO：引导器打印 `… fix1 build 601`，`uname -a` 同；下载的 ISO 的 sha256 与资产摘要相同（`evidence/wp-11b-fix4/wp10c-fix1/{release-api.txt,iso-sha256.txt,uname-asset.txt}`）。
- 结项报告与提交说明点名的六份日志从未提交，只有 `l1_reg_fix1.out` 在仓库里。

登记位置：`docs/history/` 与 `docs/zh/history/` 的 `3-0-0-wp-10c-…-fix1.md` 各一条登记项（写明上述复核事实），`docs/data/history-summaries.json` 的两种语言摘要各加一句。已发布的标签、正文、资产没有修改：本包开始与收尾各取一次 Releases 列表，按 id、标签、目标、标题、正文哈希、草稿/预发布/不可变标志、创建与发布时间、每个资产的 id/名称/大小/摘要/状态/时间逐字段比对（下载计数不比），结论行在 `evidence/wp-11b-fix4/wp10c-fix1/untouched-check.txt`。是否回溯，留给用户决定（§十二）。

### 3.2 KI-42 评估与处理（规格 4.3）

新编号 `WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed`（旧编号 KI-WP11B-42）。

- **形态。** 内核恒等映射起始于 2 MiB 大页；内核线程栈所在的区域在第一个用户进程出现之前就被拆成 4 KiB 页表。用户地址空间按值复制内核的 PD0，已拆分区域的那一项就是内核正在使用的页表的链接；`copy_user_address_space()` 手工搭子进程页表时又把复制出的叶项直接写进该链接所指的表。
- **修复前的测量（512 MiB）。** 默认启动后 0x600000–0x800000 与 0xA00000–0xC00000 已拆分；`p0leak` 把 brk 扩到 0x700000 后 `vmkernelpt` 报 `FAIL: KI-42 user map rewrote the kernel page table`、`FAIL: KI-42 kernel page table differs after user-AS destroy`，`kernel 4K tables checked: 7  USER leaves: 224`；本地构建的 ring-3 演示程序 `ki42poc`（未入库）对 0x601000 起调用 `mprotect`（返回 0）后读 0x603FC0 成功。
- **修复（`core_mm_vmm.c/.h`、`core_usermode.c`）。** 规则：非内核地址空间从不写入内核拥有的页表。创建型行走遇到内核链接的页目录或页表时先复制成自己的一帧并打上 `VMM_FLAG_PT_OWNER`；非创建型行走遇到未标记的 4 KiB 页表返回 NULL；`mem_vmm_map_page()` 为非内核地址空间写入的叶项带 `VMM_FLAG_PAGE_OWNER`，unmap / protect / 两个 is_mapped 只作用于带标记的叶项；`copy_user_address_space()` 改为经 `mem_vmm_map_page()` 映射；销毁路径只释放带标记的表与叶项。
- **修复后的测量。** `vmkernelpt` PASS（`KI-42 user map left the kernel page table unchanged`）；512 MiB 时 `checked: 5  USER leaves: 0`，1 GiB 时 `checked: 13  USER leaves: 0`；`ki42poc` 的读取触发 `#PF`（`cr2=0x603FC0`，进程被杀，内核继续）。`p0leak`、`vmtest`、`cr3test` PASS。
- **没有验证的。** 全部在 QEMU 上，没有真机。评估中的相邻发现记为第 44 条（P0，已修复：只看 PRESENT 位的三项操作）与第 45 条（已修复）至第 48 条（P3，已立项未修，没有测得失败用例；46 的入口是否可达未核实）。
- **新增输出只有英文（第 54 条，已立项未修）。** 本包给 `vmkernelpt` 加的十行输出不经 L0 翻译表——该服务用 `put()` 原样写文本，其余输出同样如此；内核修复新增的一行 klog 也与所有 klog 行一样是英文。让它们经过翻译表要改服务与内核并重新走发行构建；它们是开发者诊断命令的输出。

### 3.3 KI-41 中文补齐（规格 4.4）

`WP-11b-P2-41-chinese-surface-gaps-Fixed`（旧 KI-WP11B-41），由 fix3 的“未关闭”到本包“已关闭”。

- 已知问题：正文为英文的 64 条全部译出，译文在 `tools/docs/zh_root_tm.json`；六个中英混排的条目译出英文段落、保留原有中文段落；16 条被缩写的根文档条目（README 5、BUILDING 8、CONTRIBUTING 1、FAQ 1、ARCHITECTURE 1）按英文原文重译。镜像 `docs/zh/root/KNOWN_ISSUES.md` 在发行提交时有 112 个条目：77 条有译文、35 条源文本本身是中文、0 条仍是英文。
- 历史页：`docs/history/` 的 127 个页面在 `docs/zh/history/` 各有一个对应页面。`3-0-0-wp-11b-realtek-wired-nic{,-fix1,-fix2}.md` 由英文页译出（引用的 Release 正文原样保留，其后附 `### 中文全译`）；其余中文页正文本身已是中文。
- 对照检查 `tools/audit/zh_mirror_check.py`：逐条目比较层级、编号、状态词、代码片段、数字、列表项与表格行数、英文行文——ALL MATCH（`evidence/wp-11b-fix4/zh/zh-mirror-check.txt`：发行提交时 203 个条目；收尾提交加上第 53 至 60 条后 211 个：128 条全译、40 条只有标题、43 条源文本本身是中文）。
- 仍然缺的如实记录：INTERFACES.md 的 38 个条目有中文标题，正文是原样复制的 970 行标识符表与英文说明（翻译记忆声明它语言中立），记为 `WP-11b_WP-11b-fix4-P3-49-interfaces-md-bodies-remain-english-Reserved`。

### 3.4 历史页全站统一行数口径（规格 4.5）

- **统一。** 两种语言的历史页、3.0.0 的发行说明、历史摘要与站点历史数据（266 个页面、149 个“源码规模”行、508 个摘要字段）陈述同一个数字并带口径说明（生成的数据块不计入；数字取自事实源 `docs/data/stats.json`）；按旧口径计数的逐版本行数与净增数字已移除，485 对新旧陈述记在 `evidence/wp-11b-fix4/caliber/removed-figures.tsv`。统一时事实源是 195,669 行 / 896 文件。
- **数字跟随事实源。** KI-42 的修复给 `ocos/kernel` 加了 102 行、给 `ocos/services` 加了 63 行；发行构建重新枚举后 `stats.json` 是 **195,834 行 / 896 文件**。161 个历史文件（页面、发行说明、摘要）、站点的历史数据、README、FAQ、两种语言的文档索引与翻译记忆随之刷新（`tools/history_line_caliber.refresh_text`：只换数字，措辞与口径说明不变）；INTERFACES、MANIFEST 与根文档镜像由生成器重写。KNOWN_ISSUES 里 WP-11b-P2-43 保留 fix3 当时的 195,669 作为记录并写明 fix4 的数字；fix3 的结项报告没有回改。
- **校验。** `tools/audit/verify_history_line_caliber.py` 四节：A 事实源、B 与树的枚举一致、C 各面只陈述统一数字、D 规模行。刷新前 1 FAIL（B：事实源滞后于树），刷新后 ALL MATCH（`caliber/verify-before-the-release-build.txt`、`verify-after-the-release-build.txt`、`figure-refresh.txt`）；收尾时再次运行：ALL MATCH（266 个页面、149 个规模行、512 个摘要字段）。
- **同步的各面。** 官网首页与架构页的统计数字是运行时数据（`site-data.js`，发行构建写出）；README 镜像、文档索引、历史索引页、侧栏与指针页由发行流程重新生成。

### 3.5 恢复 21 条旧版下载路径（规格 4.6）

- **被清理的是什么。** fix3 收尾的站点发布（`--prune-stale`）把 `downloads/` 下 21 条路径当作过期清掉（`evidence/wp-11b-fix4/downloads/reference-audit.txt`）。
- **核对。** 21 条 = 20 条 Release 资产（WP-11b、fix1、fix2、WP-11a、WP-10c-fix1 各 4 条，名称与大小同 Release 资产一致）+ 1 条站点自己的文件（WP-10c-fix1 的 TM-VM 数据盘，`tools/update_website.sh` 生成，不是 Release 资产）。引用关系：仓内只有资产**名称**被引用（Releases 索引、两种语言的深度页、各包结项报告、发行证据），没有 `downloads/<资产>` 形式的站内路径；站点下载页的“历史版本”表对每一行链接 `downloads/opencube-<version>.iso`，六个版本（五个归档版本与 fix3）的 ISO 链接本包指向归档副本（`docs/data/history-summaries.json` 的 `iso_url`，`tools/gen_history_data.py` 透传）；仓外引用没有核对。
- **恢复。** 以同一批 git 对象（Git Data API，不重传、不改内容）写到 `downloads/archive/<版本>/<资产>`，gh-pages 提交 `f4392ae1e`，21/21 的对象 id 与大小同旧树相同；放在单独的历史下载区，不混入当前下载区。`tools/publish_site.py` 自此不把 `downloads/` 下的路径当过期（`WP-11b-P2-16-…-Fixed` 的依据更新）。
- **本版成为当前版本之后。** 上一版 fix3 的 5 个站点文件（4 个资产与 ISO 的 `.sha256`）以同一批对象从当前下载区移到 `downloads/archive/3.0.0-WP-11b-realtek-wired-nic-fix3/`（gh-pages 提交 `4b671a143`，5/5 对象 id 相同）；当前下载区只剩本版的 5 个文件。历史下载区现有 26 个文件、6 个版本。
- **页面。** 下载页“历史下载区”一节列出 26 行：版本、发行日期（GitHub Release 日期）、资产、大小、状态（“已被取代，作为历史保留”；WP-10c-fix1 一行另写“Release 正文与资产不一致”）、下载链接，中英两种语言；一节引言说明 21 个是当天放回的、5 个是本版成为当前版本时移入的（行与文案由脚本从事实文件写出，`evidence/wp-11b-fix4/downloads/`）。收尾时去掉中文词典里重复的一行 `dl.arch.sub`（提交 `2d9ec2c40` 留下的；第 57 条，已修复）。
- **线上。** 第一次部署之后（gh-pages `4b671a143`）：26 条归档路径 HEAD 全部 200；逐字节回环 21/21（20 个文件流式下载后的 sha256 等于 Release 资产摘要，数据盘的 git 对象 id 等于树里的对象 id；`downloads/loopback-1.txt`）；fix3 的 4 个资产流式下载后的 sha256 等于其 Release 资产摘要，`.sha256` 写的是 fix3 ISO 的摘要（`online/online-p1.txt`）；fix3 在当前下载区下的 5 条旧路径返回 404。
- **顺带发现。** “历史版本”表其余各行的 ISO 链接指向站点上不存在的路径（抽查三条为 404），记为 `WP-14_WP-11b-fix4-P3-52-history-table-iso-links-have-no-site-file-Reserved`，本包没有改。

### 3.6 3.0.0-NAK 草稿 Release（规格 4.7）

没有删除，四个资产没有修改。`docs/history/` 与 `docs/zh/history/` 的 `3-0-0-nak.md` 有状态行：草稿，Release id 445287333，标签 `v3.0.0-NAK`，创建于 2026-11-14T12:29:09Z，最后一次发布 2026-11-14T12:40:07Z，现为草稿，四个资产（`ocse-3.0.0-NAK.iso` 5,040,128 字节、`opencube-3.0.0-NAK.iso` 4,210,688 字节、`OpenCubeOS-3.0.0-NAK-update.tar.gz` 1,402,867 字节、`OpenCubeOS-src-3.0.0-NAK.zip` 6,088,727 字节）于 2026-11-14 13:30 UTC 上传，状态 `uploaded`，未改动。

- **历史索引里的登记。** 两个页面的标题行与 `history-summaries.json` 的标题字段在本版名称后写“草稿 Release，作为历史保留”，`tools/gen_history_index.py` 据此把它写进两种语言的历史索引、指针页与侧栏（Tag 之后的提交 `bcf75d657`）。
- **平台限制，按现有条件记录并在 KNOWN_ISSUES.md 说明（第 53 条，`WP-refactor-to-nak-architecture_WP-11b-fix4-P3-53-draft-release-not-publicly-visible-Reserved`）。** 2026-12-26 实测（`evidence/wp-11b-fix4/nak-draft/visibility.txt`）：不带凭据的 `GET /releases/tags/v3.0.0-NAK` 返回 404；不带凭据的 `GET /releases?per_page=100` 返回 100 条，其中草稿 0 条；不登录访问该标签页得到的是注释标签的页面（Release 正文短语 0 次、资产下载链接 0 条、被标记的提交 `b51f97219` 2 次）；Releases 列表页上指向它的链接 0 条；带所有者凭据按标签查询同样 404，带凭据的列表查询（100 条里草稿 1 条）返回该草稿。本站的页面是在带凭据的读取之后写的。
- **未修改的证明。** 本包前后两次 Releases API 快照的逐字段比对在 `evidence/wp-11b-fix4/nak-draft/untouched-check.txt`。

## 四、问题命名规范迁移（规格 4.8）

- **规则。** 写在 `docs/dev/naming-nak.md` 的“问题命名”一章（`docs/zh/dev/naming-nak.md` 为中文版），由开发者索引链接，`coding-style.md` 指向它：`WP-[所属]-P[0/1/2/3]-[编号]-[简述]-[状态]`；由别的工作包发现时 `WP-[所属]_WP-[发现]-P…`。状态词表（英中）：New、Fixed、Reserved、Unconfirmed、RealHW-Pending、Env-Limit、Open、Closed、Superseded。
- **编号规则的一处更正（收尾提交，第 58 条，已修复）。** 章里原先写“编号按所属/发现这一对里的发现顺序递增”，而第 51、52 条（归属分别是 WP-10-audit-p2-fix4 与 WP-14）沿用的是发现工作包的顺序号。规则文字改为按数据实际的用法：编号按**发现工作包**的发现顺序递增，与归属无关；校验器按“所属/发现”这一对检查不重复。
- **台账。** `docs/data/issue_ledger.json` 每行一条：编号、旧编号、所属、发现、等级、编号、简述、状态、状态依据（中英）。收尾时 135 条：发行提交时 127 条，之后加第 53 至 60 条（NAK 草稿的公开可见性、`vmkernelpt` 新增输出只有英文、三个发布工具把请求头当作 curl 的进程参数、下载页中文词典的重复键、编号规则的表述、占位门禁的一条豁免、历史页生成器的异常、旧文档里显示成字面星号的加粗标记；其中 56 至 59 已修复）。
- **旧编号保留。** 旧形式 `KI-WP<n><X>-<nn>`（WP-10c 1、WP-10d 8、WP-11a 20、WP-11b 43）、`K-nn`（11）、`P-nn`（17）、`O-nn`（2）、`PA-nn`（4）、标签 `06g1-catch-2`（1），共 107 行；旧编号写在行里和条目的状态行里，`tools/audit/issue_ledger.py resolve` 对新旧编号都应答。
- **接口（规格 §七）。** `python3 tools/audit/issue_ledger.py check | resolve <编号或其一部分> | table [--lang zh] | sync`。
- **全部问题记录核对表。**

| 按状态 | 条数 |
|---|---|
| Fixed（已修复） | 92 |
| Reserved（已立项未修） | 25 |
| Closed（已关闭） | 10 |
| RealHW-Pending（真机待验） | 6 |
| Env-Limit（环境限制） | 2 |

| 按等级 | 条数 |
|---|---|
| P0 / P1 / P2 / P3 | 16 / 44 / 39 / 36 |

单 WP 形式 111 条，双 WP 形式 24 条。状态逐条重新核实过：例如 K-01 的依据是本包实跑 `tools/run_host_tests.py`（17 过、1 构建失败、2 跳过，`registry/host-tests-make-test.txt`）；KI-WP11B-13 的四项自 fix2 起全部关闭；06g2 的两条边界因后来的 i18n 包而状态改变。本包新增十七条：44（P0，Fixed）、45（Fixed）、46、47、48（Reserved）、49（Reserved）、50（Fixed）、51、52、53、54、55（Reserved）、56（P2，Fixed）、57、58、59（Fixed）、60（Reserved）——每条都写明看到了什么、依据是什么。完整映射表见 `evidence/wp-11b-fix4/ledger/mapping-{en,zh}.txt`（迁移时的 126 条；其后新增的条目由 `issue_ledger.py table [--lang zh]` 即时给出）。

## 五、数据真实性：数字从哪里来

| 数字 | 事实源 | 值 |
|---|---|---|
| 版本 | `Makefile:102` `OC_RELEASE_VERSION` | `3.0.0-WP-11b-realtek-wired-nic-fix4` |
| 构建号 | `git rev-list --count` 在 Tag 所在提交 `45d2af1e9` = 667，+ `OC_KERNEL_BUILD_OFFSET`（21） | 688 |
| 源码行数 | `docs/data/stats.json`（`tools/gen_api_docs.py` 的 `STAT_DIRS` / `STAT_EXCLUDE`，发行构建第 5 步重新枚举） | 195,834 行 / 896 个文件 |
| 命令 | `docs/data/commands.json`（发行 ISO 上的 `help -a` 重新采集，与 `evidence/help_a_runtime.txt` 逐行相同，`release/help-a-release-688.txt`） | 327 |
| 台账 | `docs/data/issue_ledger.json`，`issue_ledger.py check` | 135 条 |
| 四个资产的大小与摘要 | `website/assets/site-data.js` 与 Releases API | ISO `3247cee3…`、src `083b1cee…`、OTA `fca78ca3…`、OCSE `7c77483f…` |

`tools/audit/verify_website_facts.sh`（`--online`）把官网、构建后的站点、两种语言的文档、历史面与词典同事实源逐项对账。第一次部署之后（gh-pages `4b671a143`，站点是 Tag 所在提交的构建）运行一次：233 项检查。线上一节（四个资产可达）通过；版本与构建号一节通过（`update.json`、`site-data.js` 与在发行提交推导的构建号一致：688）；历史面各检查通过（128 行、第一行是本版、侧栏链接都有页面）。9 项 FAIL 落在“构建后的站点”一节（工作树里的 `website/out` 还是早先的构建，与已改动的 `site-data.js`、门面页不同）与 `gen_manifest --check`（MANIFEST 的文件计数尚未重新生成）。重新构建站点与重新生成 MANIFEST 之后的对账在随后的提交里记录（`evidence/wp-11b-fix4/online/` 与 `evidence/website-facts/reconciliation.md`）。

## 六、全量回归

### 6.1 提交前（工作树的构建 680）

15 步全部通过，记录在 `evidence/wp-11b-fix4/precommit*/README.txt`：L1 电池 33/33（pc、q35、`rtl8139`）、严格矩阵四轨 GREEN、深度门禁 35/35（e1000、`rtl8139`）、协议联测（DHCP、ARP、DNS、ICMP、HTTP）、UDP 校验和收发各 12/12、64 MiB 与 4×16 MiB 100%、HTTPS 8/8、SSH 5/5、dhtest 5/5、TCP 丢 SYN 与丢段恢复。过程中的三处差错如实保留（§11.3）。

### 6.2 发行构建 688

发行 ISO 由 `tools/build_release.sh 3.0.0-WP-11b-realtek-wired-nic-fix4` 在 Tag 所在提交的干净工作树上构建：**ALL GATES PASSED**（干净构建 0 warning、reproducible-check PASS——两次干净构建的 ELF 逐字节相同、BIOS 与 UEFI 引导门禁 PASS——各跑了一个 L1 程序并在 `uname` 里认出发行版本、占位门禁 PASS、站点构建通过；整份日志里 `warning:` 0 行、`error:` 0 行，`release/build-release-45d2af1e9.txt`）。该次调用没有带 `--deep`：深度门禁由回归链在发行 ISO 上跑。

| 门禁 | 结果 | 日志（`evidence/wp-11b-fix4/`） |
|---|---|---|
| 四组件（打 Tag 的树上各自从零重建） | `make all`：exit 0、error 0、warning 0（755 行日志）；`ocbl-bios`：0 / 0（42 行）；`ocse-elf`：0 / 0（101 行）；`ocire-kernel`：0 / 0（34 行）；重建的 ISO 与发行暂存的 sha256 相同（`3247cee3…`） | `release/four-component/`、`release/iso-rebuild-compare.txt` |
| L1 电池（严格判定） | pc、q35、`rtl8139` 上各 **33/33，0 failure** | `release-chain/summary.txt` |
| 严格启动矩阵 | **BIOS + UEFI × pc + q35 四轨 GREEN**，每轨跑了 L1 程序 | 同上 |
| 深度门禁（严格） | e1000 与 `rtl8139` 上各 **35/35，0 failed** | `release-chain/deep-strict-gate-*.stdout.txt` |
| 协议联测 | DHCP、ARP、DNS、ICMP、HTTP（`wget` 回退：17943 字节正文逐字节等于页面，PASS） | `release-chain/` |
| UDP 校验和 | 发 12 帧（有效 12、无校验和 0、BAD 0）；收 12 帧（有效 12、BAD 0） | `release-chain/udp-frames.stdout.txt` |
| 吞吐（`rtl8139`） | 64 MiB 单流 **100% 字节校验**；4 × 16 MiB **100% 字节校验**；对端送完 1 条 / 4 条流 | `release-chain/thru*.log.txt` |
| HTTPS / SSH / dhtest | HTTPS **8/8**（exit 0）；SSH **5/5**（exit 0）；dhtest **5/5**（exit 0） | `release-chain/https_*`、`ssh-*`、`dhtest-*` |
| TCP | 丢 SYN：0 次失败连接、1 行 PASS（对端丢 1 个 SYN、应答 1 个）；丢段：1 行 PASS（丢 7 段、重发 8 段） | `release-chain/tcp-*` |
| 启动探测（发行 ISO） | **40 次启动 40 次正常**（`hello` 与 `uname -a`；每次 14 s） | `release/boot-probe-688.txt` |
| `help -a`（发行 ISO） | 与命令页和词典所依据的清单逐行相同（318 行；316 个注册程序） | `release/help-a-release-688.txt` |

回归链在 2026-12-26 14:33:22 至 15:11:01（UTC+8）跑完；HTTPS 一步用了约 17 分钟（运行器在测试服务器退出后把日志等待空转到截止时间，第 51 条）。汇总里的 `Terminated` 行是每步结束后被终止的后台对端进程，`BrokenPipeError` 回溯来自把抓包清单管给 `head` 时先关闭的管道；fix3 的汇总里同样存在，不是失败。

## 七、发版闭环

- **推送与 Tag。** 八个提交见 §二。Tag `v3.0.0-WP-11b-realtek-wired-nic-fix4`（带注释，对象 `613d86d96`，指向 `45d2af1e9`）只推了一次（07:51:56Z），经 API 读回：`refs/tags/…` 指向该 Tag 对象。推送之前查过：远端没有同名 Tag，也没有同名 Release（“旧 Tag/Release 按既有覆盖规则处理”一句没有对象）。
- **Release。** id **498172165**，`Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix4 (build 688)`，发布于 2026-12-26T07:52:24Z，非草稿、非预发布；四个资产 10,336,256 / 18,459,599 / 1,222,562 / 5,345,280 字节，服务端摘要与本地文件逐一相等（`release/upload/`）。正文即发行说明：构建号推导、六项各做了什么、验证了什么与没验证什么、发行构建上的门禁表、CI 一节（8 of 8、第一次推送的失败与处置）、中文摘要、扩展接口、资产。
- **站点，第一次发布（Tag 所在提交的构建）。** `tools/publish_site.py … --prune-stale` 的第一次运行在 10 分钟处被后台 shell 的时限停住（1761 个文件传到第 1450 个），gh-pages 头经 API 读回未变（`f4392ae1e`，没有留下半截）；重跑：gh-pages 提交 `838f80fca16642942d22bb05c17866ee95715068`（上传 1761 个文件、250.4 MB，清除 490 条过期路径——全部是 `docs/assets/` 下早先各次构建的带哈希脚本包，3977 个 blob 核对，3458 个沿用）。随后把本版的 4 个资产与 ISO 的 `.sha256` 放进 `downloads/`（gh-pages `4f01e6edfd`），再把上一版 fix3 的 5 个文件以同一批对象移进 `downloads/archive/…fix3/`（gh-pages `4b671a143d`）。GitHub Pages 对 `4b671a143` 的构建于 08:14:36Z 完成。
- **第一次部署后的线上核对（`online/online-p1.txt`，ALL MATCH）。** 当前下载区 5 个文件 HTTP 200，四个资产与本包暂存的逐字节相同，`.sha256` 写的是 ISO 的摘要；fix3 在当前下载区的 5 条旧路径 404；26 条归档路径 HEAD 全部 200；fix3 的 4 个资产流式下载的 sha256 等于其 Release 资产摘要；`assets/site-data.js`、`assets/history-data.js`、`update.json`、`update-v2.json` 与 Tag 所在提交的树逐字节相同；四个门面页 HTTP 200 并带各自的数据引用。
- **报告提交之后进行的收尾**（它们的结果不可能写进本报告的这一次提交，证据在随后的提交 `evidence/wp-11b-fix4/online/`、`token-scan/` 与交付目录里）：站点第二次发布（历史行、本版的两种语言深度页、26 行的下载区、本报告页）之后的最终对账与线上核对（含报告页与深度页、四个资产的逐字节回环、Release 的摘要、26 条归档路径）、浏览器截图、收尾时的 Token 踟迹扫描、wiki 同步、私密镜像同步（以最终公开提交的树为一个快照提交）。
- **第一次部署上的一处过渡状态。** 首页的启动截图在第一次部署时仍是 fix3 的两张：本版的截图是发行构建之后从发行 ISO 截的（`release/screenshots-688.txt`），随本报告所在的提交进入站点。

## 八、Token 排查（只排查、不处理）

规约：只排查、不处理，不吊销、不生成、不更换。可用性（`token-scan/token-check.txt`，2026-12-26T08:34:57Z，只输出 last4）：last4 W0F4（公开仓的 Token）与 last4 nWFk 对 `/user` 返回 200（有效期分别到 2027-03-25 与 2027-03-22）；W0F4 对公开仓有读写权限、对私密镜像 404，nWFk 对两者都有读写权限；last4 FyqA 与 last4 JGAL 返回 401（`Bad credentials`）。本包的推送、发布、站点发布与 API 调用只用 W0F4，私密镜像的同步用 nWFk。

踪迹扫描用 `tools/audit/token_trace_scan.py`（只读；输出里只有计数、对象 id 与路径，凭据形状的字面量只给长度与 last4）。Release 之后、收尾提交之前扫了一遍（08:19:47–08:38:47Z，`token-scan/report.txt`，私密镜像名字已脱敏）：

| 范围 | 项数 / 内容字节 | Token 值 |
|---|---|---|
| 公开仓对象库（可达与不可达都算）+ 工作树 | 85,165 项 / 13,641,115,203 字节；工作树 5,266 项 / 91,009,251 字节 | **不在** |
| 私密镜像裸仓对象库 | 22,901 项 / 2,476,717,931 字节 | **不在** |
| `download/`（排除 Token 自己的目录） | 5,145 项 / 1,586,175,920 字节 | **不在** |
| 本项目目录（排除 Token 副本目录与 `.git/objects`） | 42,632 项 / 3,179,289,176 字节 | **不在** |
| 会话任务输出目录 | 1,241 项 / 2,734,488 字节 | **不在** |
| 会话配置目录 | 0 项 | **不在** |

总计扫描 20,977,041,969 字节（20,005.3 MiB），结论行是 `KNOWN TOKEN VALUES FOUND: none (0 hit(s))`。

第二次部署之后又扫了一遍（09:19:04–09:38:40Z，`token-scan/final/final-report.txt`）：同样的六个范围——公开仓对象库 85,283 项 / 13,016.9 MiB、工作树 5,287 项、私密镜像 22,901 项 / 2,362.0 MiB、`download/` 5,145 项 / 1,512.7 MiB、本项目目录 42,541 项 / 3,040.5 MiB、会话任务输出目录 1,332 项，会话配置目录 0 项——总计 20,996,648,383 字节（20,024.0 MiB），结论行相同。各范围的“模式命中”（`pat-auth`：公开仓 66 处、私密镜像 14 处等）列出的形状都是 `word`（“Authorization”一词）、`code`（运行时拼装的请求头）或 27 个字符的“头的形式”字面量（fix2 报告与脚本里对写法的描述），不是任何 Token 的值；另有一处 9 字符的字面量形状命中在发布脚本的本机编译缓存里（被 `.gitignore` 忽略的 `tools/__pycache__/publish_site.cpython-312.pyc`），9 个字符不构成凭据，源码里的请求头是运行时拼装的。

**读扫描结果时发现并登记的一处（第 55 条，`WP-10d_WP-11b-fix4-P3-55-publish-tools-pass-token-on-curl-command-line-Reserved`）。** 仓库里有三个工具把 Authorization 请求头当作 curl 的进程参数传递：`tools/publish_site.py`（站点发布的每一次 API 调用——本包发布了两次，每次运行期间 Token 都在各个 curl 进程的参数表里）、`tools/github_release_wp08.sh` 的两处调用、`tools/gen_history_docs.py` 用法说明里的写法。同一主机的任何进程在运行期间都能读到它；本包在单用户的沙盒里运行，发布期间我没有用带参数的 `ps` 一类的命令（只用 `pgrep -c -f` 取进程数）。两个本地推送辅助脚本已在 fix3 改为经 git 进程的环境变量传入；这三个仓库内的工具没有改，已立项未修。

本包的推送与 API 调用都只把 Token 放在请求头或 git 进程的环境变量里（`GIT_CONFIG_*`）；为站点发布在 `/tmp/.gh-token-pub` 放了一份 Token 文件（mode 600，`tools/publish_site.py` 的固定读取路径），最后一次发布之后删除。

**结论。** 按“Token 踪迹”的本义：公开仓当前树与全历史、私密镜像、本地各目录里都**没有**；记录为**无踪迹**。两个凭据（last4 FyqA、JGAL）已不可用，是否更换或吊销由用户决定；本包没有处理。

## 九、本地化与扫描

- 系统内字符串：本包新增的系统字符串（`vmkernelpt` 的十行输出、一行 klog）只有英文，如实记为第 54 条（§3.2）；公开文档为简体中文并支持 i18n（本报告、发行说明的中文摘要、中文历史页、中文镜像）。
- 本地化与隐私扫描（`evidence/wp-11b-fix4/localization/`，提交每个收尾提交之前各跑一次，只输出计数）。最近一次（2026-12-26T09:39:26Z）：已跟踪文件加新证据与本报告 5,284 个，四个 Token 的明文命中 0、私密镜像名字 0；本地构建目录 3,949 个文件：0 / 0；发行说明与三份 Releases API 记录：0 / 0。为第二次与第三次发布构建的站点（发行工作树的 `website/out`，3,958 个文件）：0 / 0（`localization/site-build-scan.txt`）。名称扫描：24 份手册（本地，mode 600）的文件名在树（5,288 个文件）与站点（3,951 个）里相同的都是 0；规约文件名 0；形似 Token 的文件名 0；规约里 60 字符以上的 20 行在公开文本里逐字出现的 0 行。手册与规约没有上传到任何非本地位置。
- 交叉检查（收尾提交之前各跑一次）：台账 `check` ALL MATCH（135 条，旧编号全部有映射）；中英镜像 ALL MATCH（211 个条目）；行数口径 ALL MATCH（266 个页面、149 个规模行、512 个摘要字段）；历史数据 `--check` OK（128 行：120 个已发布 Release、1 个草稿、7 个考古行，第一行是本版）；占位门禁 PASS。

## 十、证据索引（`evidence/wp-11b-fix4/`）

| 目录 / 文件 | 内容 |
|---|---|
| `ki42/` | KI-42 修复前后的测量（512 MiB、1 GiB）、演示程序的源码、中途电池 |
| `ledger/` | 迁移后的台账校验、新旧编号映射表（中英） |
| `zh/` | 中英镜像对照检查的报告 |
| `caliber/` | 行数口径：刷新前的失败、刷新后的 ALL MATCH、数字刷新记录、移除的 485 对陈述、作废的发行构建日志头 |
| `downloads/` | 21 条路径的引用核对、第一次的线上 HEAD 检查、逐字节回环 |
| `registry/` | 宿主机测试电池的实跑记录（台账状态复核的依据） |
| `precommit/`、`precommit-r2/`、`precommit-r3/` | 提交前的回归链与三处差错的说明（`precommit/README.txt`） |
| `wp10c-fix1/` | Release 的 API 记录、ISO 的 sha256、已发布 ISO 的 `uname`；收尾时的未修改比对 |
| `nak-draft/` | 草稿 Release 的 API 记录与公开可见性实测；收尾时的未修改比对 |
| `release/` | 发行构建在三个提交上的记录、四组件、ISO 重建比对、版本一致性、启动探测、`help -a`、截图记录、推送日志、CI 记录与粒度记录、Tag 推送、Release 记录与资产上传 |
| `release-chain/` | 发行 ISO 上的整条回归链 |
| `screenshots/` | 发行 ISO 的 BIOS / UEFI 截图（本版本的截图） |
| `online/` | 站点发布、`downloads/` 写入与移动、Pages 构建、第一次部署后的线上核对；其后的最终核对 |
| `token-scan/` | Token 可用性检查（只 last4）、Release 之后的踪迹扫描（已脱敏） |
| `localization/` | 本地化与隐私扫描（计数） |
| `evidence/website-facts/reconciliation.md` | 核对器的对账表 |
| `evidence/presentation-audit/zh-mirror-report.txt` | 中文镜像生成器的报告 |

## 十一、如实声明

### 11.1 没有修、如实记录的

- 第 46、47、48 条（评估 KI-42 时从代码读出，没有测得失败用例；46 的入口是否可达未核实）、第 49 条（INTERFACES.md 参考表按声明不翻译）、第 51 条（HTTPS E2E 运行器的等待空转）、第 52 条（历史版本表的失效链接）、第 53 条（NAK 草稿对不登录的访客不可见）、第 54 条（`vmkernelpt` 新增输出只有英文）、第 55 条（三个发布工具把请求头当作 curl 的进程参数）、第 60 条（README 英文版与已知问题中文镜像里几处加粗标记在页面上显示成字面星号）：已立项，未修，不在六项之内或不在本版可改的范围里。
- WP-10c-fix1 的不一致（第 40 条）只立项与标注，已发布的标签、正文、资产没有动。
- 行数口径：规格字面是 195,669，本包发行树是 195,834，全站随事实源刷新（§十二）。

### 11.2 只在 QEMU 上

本包没有任何一项在真机上跑过。驱动的环境限制（MSI/MSI-X、多队列 + RSS、RTL8169/8168/8125/8126/810x 各代——QEMU 没有对应型号）仍为真机待验。KI-42 的修复只在 QEMU 的 pc 与 q35 上验证。

### 11.3 过程中的差错

1. **提交前回归的第一次运行失败。** 后台 shell 的 PATH 没带虚拟环境，也没带工具链的 bin：`pexpect`、`mformat` 都找不到，`make iso` 在镜像一步失败，多数步骤在 import 处失败（只有 `make test-strict` 给出 GREEN）。日志原样保留在 `precommit/run1-env-fail/`，不计入结果；带上环境重跑。
2. **把 HTTPS 步骤误判为挂起。** 第二次运行里该步的三次客座机通过都已成功，运行器在 `server_log_wait` 里空转到 500 s 截止；我在 13:01 看到没有客座机、进程处于运行态，就把它停了（离截止约四分钟）。该步在那次运行里既没通过也没失败；剩余四步在新目录重跑，全部通过。
3. **三个 L1 步骤起初跑在较早的镜像上。** `make iso` 失败后没有新镜像，`make test-strict` 才重建了它；两次构建只差内核 ELF 里嵌入的引导器核心映像（一次是干净构建重新生成的 `grub_boot_data.c`，一次是提交里的文件），源码没有变化。三个 L1 步骤在其余步骤所用的同一张镜像上重跑，33/33 ×3。
4. **发行构建跑了三次才过。** 第一次是我的环境错误（同一条 `export` 里引用了刚赋的变量，PATH 展开成了旧值，`nasm` 找不到）；第二次停在占位门禁（中文 coding-style 页引用未完成标记的那句，豁免式没有把反引号写成可选；第 59 条，已修复）；第三次停在文档站构建（台账第 52 条说明里没加反引号的 `downloads/opencube-<version>.iso` 被当成未闭合标签）。后两次各一个提交修掉，构建号因此从 686 到 687 再到 688——都是真实推导，不是手写。
5. **第一次推送失败。** 八个提交一条命令的推送在 TLS 层失败（§二）；远端没有任何变化，改为 HTTP/1.1 后逐个推送成功。
6. **站点发布的第一次运行被后台 shell 的 10 分钟时限停住**（§七）；gh-pages 上没有留下半截，重跑完成。
7. **私密镜像的名字进过两次会话输出。** 一次是我用一条粗糙的 `sed` 打印脱敏规则文件时；一次是收尾时打印 Token 检查脚本的开头，脚本里写着私密镜像的仓库名。两次都只在对话里，不在任何仓库、证据、Release 或日志文件里（扫描为 0 命中），也不写进本报告。
8. **译文由子代理起草。** 已知问题的中文译文里有一部分由子代理起草（草稿经 `fix4_zh_pair_check.py` 对照检查后由我整合；台账的状态依据、条目 40–42 与新增条目由我手写），子代理没有接触过 Token 与手册；中文内容以对照检查与我的逐条阅读为准。对照检查核对的是数字、编号、代码片段与结构，不是语义；哪一条译文有表述偏差，我不确定。
9. **下载页中文词典里 `dl.arch.sub` 重复写了一行**（提交 `2d9ec2c40`，第 57 条）；收尾时去掉重复并改写文案，词典 16 个 `dl.arch.*` 键现在各出现两次（英、中）。
10. **台账的八条新记录写在了收尾提交里。** 第 53 至 60 条是 Release 之后登记的，所以 Release 正文与发行提交的台账是 127 条，本报告与 `main` 上的台账是 135 条；发行说明写的是“本 Tag 所在提交时”的数目。
11. **深度页里的文件数。** 本版深度页引用的“写本页时已跟踪的文件数”是那一刻的数目，收尾提交之后会多出线上核对与最终扫描的证据文件。
12. **历史页生成器在发行提交里有异常（第 56 条）。** 提交 `e22139105` 修引用标记时把 `tools/gen_history_docs.py` 改成了对不以引用标记开头的每一行抛异常；它在该提交之后没有运行过，写本版深度页时才暴露。发行构建不经过它，Release 不受影响；收尾提交修掉并用 100 个 Release 的记录验证。
13. **本版中文深度页的一处加粗在页面上显示成了字面星号。** 摘要第一条的加粗以句号收尾、后面直接接汉字，CommonMark 不把它当作收尾定界符；第二次发布之后截图核对时才看见（英文页没有这个问题）。同一提交里把括号移到加粗之外，并第三次发布站点。同类问题在早于本包的两份文档里也有，记为第 60 条，没有改。

### 11.4 没有跑的、没有核对的

- 仓外对 21 条旧下载路径的引用没有核对。
- 第 46 条入口是否可达、第 47、48 条的失败用例都没有测。
- `## Linux` 与 `## Development flow` 两个容器条目正文为空，只有标题。
- 没有在真机上跑任何东西；没有把词典的 327 条示例在发行 ISO 上重新执行一遍。

## 十二、需要用户决定的事

1. **历史页行数冻结在哪一个数。** 规格写“全站统一使用 195,669 行 / 896 文件”。那是写规格时事实源的数字；KI-42 的修复加了 165 行源码，发行树枚举为 195,834。页面注明“数字为现行发行树的枚举结果，取自事实源”，所以本包让全站随事实源刷新到 195,834，页面与事实源从不互相矛盾。若要页面停在 195,669，页面就会与 `stats.json`、README 和树的枚举都不一致——需要你定：保持随事实源（现状），还是冻结在 195,669 并把口径说明改成“截至某日的数字”。
2. **WP-10c-fix1 的旧 Tag、正文与资产是否回溯**（第 40 条）：是改标签、改正文，还是保持现状。
3. **3.0.0-NAK 草稿 Release**（第 53 条）是发布还是保持草稿；保持草稿的话，不登录的访客在 GitHub 上看不到它，只有本站的历史页有记录。
4. **第 51、52 条**是否在后续包里修（HTTPS 运行器的等待空转约 17 分钟并占一个 CPU；历史版本表其余各行的 ISO 链接是 404）。
5. **第 54 条**：`vmkernelpt` 等诊断输出与 klog 是否纳入翻译表。
6. **INTERFACES.md 的中文正文**（第 49 条）是否翻译、如何翻译。
7. **第 55 条**：三个发布工具是否改成经 curl 的标准输入配置传递请求头。
8. **第 60 条**：README 英文版与已知问题中文镜像里显示成字面星号的几处加粗是否在后续包里修补。
9. **Token**：两个凭据（last4 FyqA、JGAL）对 API 返回 401，是否更换或吊销由你决定；本包没有处理。

## 十三、结论

规约点名的六项都已处理或有记录：WP-10c-fix1 按新命名立项并标注、旧资产未动；KI-42 以实测的根因修复并在发行构建上验证；64 条已知问题与 10 个中文深度页补齐、中英对照一致；历史页陈述同一个行数且随事实源；21 条下载路径在单独的历史下载区恢复并可下载；NAK 草稿保留并登记；问题命名迁移完成，135 条问题各有编号、旧编号映射保留。发行 `3.0.0-WP-11b-realtek-wired-nic-fix4`（构建 688）在 QEMU 的全部门禁上通过，四个资产在线且与本地逐字节相同，CI 8 of 8 成功。真机待验的部分、未修的各条、过程中的差错与需要你决定的事都写在上面。Token 的排查结果是无踪迹，是否更换由用户决定。
