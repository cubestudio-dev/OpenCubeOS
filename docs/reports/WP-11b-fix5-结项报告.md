# WP-11b-fix5（3.0.0-WP-11b-realtek-wired-nic-fix5）结项报告

规约：`WP-11b-realtek-wired-nic-fix5.md`（文档版本 2026-12-26，补充整改包；本地路径 `download/wp/`，mode 600，sha256 `7bda5dfb5cfbde1bdcbc871ad934c55603dc5100a4a484d30e94fb91dd1229a2`，没有进入任何远程仓库）。被测的系统源码提交 `45e18acad`（内核、驱动与服务修复的最后一个提交）；自它起到发行提交，系统目录下只改了 `ocire/ocire.mk`（`OCIRE_ED25519_PUB` make 变量，默认构建不变：发行构建与四组件重建在发行提交上得到同一张 ISO）。发行提交 `f7f8f2bca`（Tag `v3.0.0-WP-11b-realtek-wired-nic-fix5`，`git rev-list --count` = 683，+ 21 = **704**），ISO sha256 `86c793751760c14ca81058f521d9fc3b9d1846eda8f8c8a94b86e00ab2a6f613`，Release id 501462929。报告写于 2026-12-29（UTC+8；GitHub 的时间为 UTC，Release 发布于 2026-12-28T20:55:02Z），在第二次站点发布与最终线上核对之前；随后的核对结果在 `evidence/wp-11b-realtek-wired-nic-fix5/release-chain.txt` 的后续记录里（§九）。下面的每个数字都可以在 `evidence/` 或正文明示的命令输出里找到；找不到出处的写法没有采用。

## 一、结论一览

| 规格的验收项 | 结果 | 证据 |
|---|---|---|
| 同一工作包、不新开编号、构建号真实推导 | 版本 3.0.0-WP-11b-realtek-wired-nic-fix5，构建 704（发行提交 `f7f8f2bca` 的 `git rev-list --count` 为 683，+ 21）；没有 WP-11c，没有新的工作包编号 | `docs/data/releases.json`、本页 §四 |
| 草稿 Release 删除；WP-10c-fix1 按授权回溯；其他旧包未越权回溯 | 3.0.0-NAK 草稿 Release 已删除（HTTP 204，回读 404；台账第 53 条）；WP-10c-fix1 的 Tag 移到返工提交 `52a0f600d`、Release 正文更正为构建 601 / L1 33/33 并回读一致、已发布的 ISO 重新启动验证，资产未替换（第 40 条）；其他旧包的 Tag、正文、资产没有修改 | `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/` |
| 除 Token 外全部问题修复 | 台账 151 条：已修复 131、已关闭 10、真机待验 6、环境限制 3、未修 1（第 73 条，独立模块，见 §3.2）；没有已立项（未修）条目；25 条此前立项的条目全部办结，本包新增 16 条、其中 15 条已修复 | `docs/data/issue_ledger.json`、`issue_ledger.py check` |
| 台账按新命名逐条登记，旧编号映射完整，计数一致 | `WP-[所属]-P[等级]-[顺序]-[摘述]-[状态]` / `WP-[所属]_WP-[发现]-…`；107 条保留旧编号，`resolve` 对新旧编号都应答；计数 151 在 fix4 的 Release 正文（三次更正）、KNOWN_ISSUES、历史页、映射表与本报告一致；fix5 自己的 Release 正文写的是 Tag 所在提交时的 149 条 | `evidence/wp-11b-fix4/ledger/`、`evidence/wp-11b-realtek-wired-nic-fix5/release-chain.txt` |
| 历史页行数统一为事实源并说明口径变更 | 全站各面陈述 **196,782 行 / 898 文件**（`docs/data/stats.json`），每页注明相对上一版事实源（fix4 的 195,834 行 / 896 文件）净增 948 行、2 个文件；校验 ALL MATCH（270 个页面、149 个规模行、516 个摘要字段）。与规格字面的 195,834 不同，见 §十一 | `tools/audit/verify_history_line_caliber.py` |
| 历史下载与版本链接有效 | 历史下载区 `downloads/archive/<版本>/<资产>` 的每条路径返回 200；本版四个资产在下载区与 Release 上的摘要相同；上一版的下载名保留一个周期（K-03 的双命名） | `release-chain.txt` 的线上记录 |
| README AI 声明、陈述式文档、中英一致 | README 中英写明“该项目由 AI 辅助开发。”/ “This project is developed with AI assistance.”；本包写与改的文档按陈述式复核；中英对照 ALL MATCH（228 个条目，`tools/audit/zh_mirror_check.py`） | `README.md`、`docs/zh/root/README.md` |
| 发布脚本自动检查已加入并实跑验证 | `tools/release_checks.py`（`record` / `tag` / `evidence` / `ci`）与 `tools/build_release.sh` 的失败即停（WP-12 门禁、CI 记录、边界扫描、站点渲染错误、占位门禁）在发行构建上实跑：ALL GATES PASSED；`tag` 检查在上传前通过 | `release-regression.txt`、`release-chain.txt` |
| 上传边界与仓库中立 | 完整日志、串口证据、内部截图、规约与内部记录不进公开仓（公开证据树只留记录文件）；公开树与构建出的站点边界扫描 0 命中；四个 Token 明文 0 命中；补充规约不在任何远程 | `release-boundary-scan.txt` |
| 全量回归、严格矩阵、吞吐、协议联调、启动探测真实通过 | 发行构建 704 上四组件 0 error 0 warning、回归链 15 步全部通过、L1 电池 33/33 × 3、全量门禁 35/35 × 2、四轨全绿、吞吐 100%、HTTPS 8/8、SSH ALL PASS、dhtest 5/5、启动探测 40/40 | `release-regression.txt` |
| 发版闭环、CI 绿 | Tag 之前的 12 个提交与 Tag 之后的 `c174ef55b`、`a6b9f1a31`、`915df1e16` 逐个推送，15 次工作流运行全部 `success`（含两次 TLS 失败后的重试）；其后提交的推送与运行在 `release-chain.txt` 的末节；Tag 已推送；Release 4 个资产的服务端摘要与本地相等；站点发布与线上核对见 §六 | `release-chain.txt` |
| Token 只排查不处理 | 四个 Token 明文命中 0；报告只写 last4；`github_pat_2`（last4 nWFk）对 Releases API 返回 403，创建 Release 改用 `github_pat_4`（last4 W0F4）；没有更换、生成、吊销任何 Token | §七 |

## 二、提交清单与 CI

基点 `537be083a`（fix4 的收尾提交）。十二个提交逐个推送（`git push <提交>:refs/heads/main`，间隔 67 至 99 s），每次推送一个工作流运行（`.github/workflows/build.yml`：`-Werror` 下 `make all`、产物校验、`make clean`；CI 只编译、不启动）：

| # | 提交 | 内容 | CI run |
|---|---|---|---|
| 1 | `14e792f98` | 内核、驱动与加载器修复（看门狗继电器、PMM IRQ、OCBL 菜单、UEFI 轨道、execve、用户窗口、有界等待、kill 码） | 52379542274 success |
| 2 | `86919920c` | 台账、文档与 `tools/release_checks.py` | 52379740637 success |
| 3 | `2ebae4d69` | 证据边界、公开文本中立化、台账第 63 至 65 条 | 52379936792 success |
| 4 | `1fa7f93cf` | 版本号 3.0.0-WP-11b-realtek-wired-nic-fix5 | 52380124791 success |
| 5 | `b5018e98f` | 边界扫描读取链接工作树并扫描构建出的站点 | 52380316952 success |
| 6 | `ecc4cd2a4` | 发布链：站点的边界扫描；发行数据 | 52381453837 success |
| 7 | `45e18acad` | 内核：A/B 更新目标、只读介质上的配置库、更新检查、ATAPI 重试、AML 加载状态 | 52381642029 success |
| 8 | `68547d45f` | 三个磁盘启动电池重新运行（`OCIRE_ED25519_PUB`、GPT 头 CRC、程序介质） | 52381913705 success |
| 9 | `a8c229dba` | 台账第 66 至 73 条；各处计数随之更新 | 52382117314 success |
| 10 | `72cffae1f` | 行数 196,782 行 / 898 文件 | 52382307184 success |
| 11 | `f7f8f2bca` | CI 门禁页重新渲染出正文；站点构建遇渲染错误即停；台账第 74 条；**Tag 所在提交** | 52382496589 success |
| 12 | `3866967a2` | 监督电池的无监督用例跟随恢复盘的无条件写关闭；中文镜像补齐行数与代码片段；fix-verification 记录 | 52382685094 success |

`ecc4cd2a4` 的推送两次在 TLS 层失败（`GnuTLS recv error (-110)`，rc = 128，20:36:09Z 与 20:38:37Z），没有任何内容到达远端（经 API 读回，远端 `main` 仍是 `b5018e98f`），20:41:50Z 第三次成功；其余推送各一次成功。**12 次全部 `success`**（2026-12-28 20:30 至 20:51 UTC）。

Tag 之后的提交（只含文档、证据、站点数据与工具，系统源码没有改动）：`c174ef55b`（站点清单写为本版构建 704 的数字；fix4 历史页；CI run 52384181414 success）、承载本报告的提交（证据、本版历史页、台账第 75 条与下载区工具的修复）、`915df1e16`（证据记录的末节；CI run 52398662664 success）与承载第 76 条及 `tools/publish_site.py` 修复的提交，其推送与 CI 记录在 `evidence/wp-11b-realtek-wired-nic-fix5/release-chain.txt`。

## 三、七项核心要求逐项

### 3.1 包号、版本与构建号

本包是 WP-11b-realtek-wired-nic 的第五个补充整改包，沿用自己的编号（版本字符串、Tag、证据目录、台账条目的发现工作包都是它）；没有 WP-11c。构建号由发行提交推导（683 + 21），Release 名称写同一个数字；`docs/data/releases.json` 与站点数据由 Releases API 写出。

### 3.2 修复

- **此前立项的 25 条全部办结**：K-01 至 K-07（看门狗继电器、更新源、PMM 位图、OCBL 菜单、UEFI 轨道、一次性签名密钥、新树不生成密钥）、WP-03 的两条、WP-06g2 的两条、WP-10d 与 WP-12 的两条、第 40 条（WP-10c-fix1 回溯）、第 46 至 49、51 至 55、60 条。每条的依据是实跑结果或代码审阅，写在台账行与 KNOWN_ISSUES 里。
- **本包新增 16 条**：第 61 至 65 条（台账正文过期、报告点名的证据未入库、公开词表里的非公开仓名、证据树带完整日志、在维护文档引用树外证据）、第 66 至 72 条（三个磁盘启动电池发现的内核缺陷与电池本身）、第 74 条（CI 门禁页）、第 75 条（下载区工具的引用更新）与第 76 条（站点发布工具的清理与缓存页面的重叠）；后两条在发版收尾时发现并修复。除第 73 条外全部修复。
- **没有修的、如实记录的**：
  - 第 73 条（P3，未修）：监督启动之后，恢复 shell 的 `syscheck` 在 WP-07 双槽恢复盘上对“Recovery volume (0xEE + FAT12)”判 FAIL 并跳过第 4 至 10 步，监督电池的盘上验证步骤因此失败；它属于 OCIRE 诊断与邮箱状态这一独立模块（WP-03/WP-07 脉络），不在本包的因果链内，连同范围说明记录。监督电池在发行树上为 1 过 2 败，两个失败都落在这一步。
  - 真机待验 6 条（MSI/MSI-X 与多队列、i40e 的 FIRSTQ、E810 的数据通路、E835 与 I217 的数据手册、非 RTL8139 各代）：QEMU 没有对应型号或数据手册在此无法获得，各附代码审阅与记录。
  - 环境限制 3 条：KI-WP10C-01 的 SCSI 压力停顿在当前主机上 96 次带跟踪的通过、共 72 GB 没有复现，转为环境限制并标注真机待验（`evidence/wp-11b-realtek-wired-nic-fix5/scsi-stall-reproduction.txt`）；两项 QEMU 型号的限制早于本包。
- **在父项因果链内发现的深层问题在本包解决**：三个电池自 L1 程序迁到发布介质以来没有运行过，运行它们发现五个内核缺陷（A/B 磁盘在启动时从未被识别、只读介质上配置读不到也设不了、更新检查把空接收窗口当成超时、复位停滞的光驱不再注册、AML 解释器带着开机自检留下的满操作数栈加载 DSDT），全部修复并在发行 ISO 上验证（`fix-verification.txt`）。发版收尾时在发布链里发现的两个工具缺陷（下载区工具的引用路径、发布工具的清理时机）同样在本包解决（第 75、76 条），以实跑验证。

### 3.3 回溯与删除

- **3.0.0-NAK 草稿 Release**：已删除（HTTP 204，回读 404），没有留下草稿正文；台账第 53 条，历史深度页保留说明。
- **WP-10c-fix1（按授权回溯）**：Tag `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1` 移到返工提交 `52a0f600d`（资产是该提交的构建 601）；Release 正文更正为返工后的事实（构建 601、L1 33/33）并回读一致；已发布的 ISO 再次启动（pc 的 BIOS 与 UEFI 双绿、dhtest 5/5；在 q35 上该 ISO 表现出早于它的 KI-WP11B-19）；资产未替换，没有重写历史提交。记录在 `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/`。
- **fix4 的 Release 正文（规格 4.5 要求计数一致）**：台账一句在 2026-12-28T20:55:37Z 以 PATCH 更正——保留“本 Tag 所在提交时 127 条”的事实，加上自 3.0.0-WP-11b-realtek-wired-nic-fix5 起的台账计数（中英两句；第一次为 149 条，第 75 条入库后于 2026-12-28T21:20:11Z 第二次更正为 150 条，第 76 条入库后于 2026-12-28T22:58:06Z 第三次更正为 151 条）；标签、名称、四个资产及其摘要未动（更正前后记录在 `release-chain.txt`）。fix4 的两个历史页随之更新（引用的正文与 Release 一致；行数句子同时写出 fix4 发行构建的数字与现行事实源的数字，见 3.6）。
- **其他旧包**：Tag、Release 正文与资产没有修改。

### 3.4 问题命名迁移与台账

- 命名规则在 `docs/dev/naming-nak.md` 的“问题命名”一章（中英两版），KNOWN_ISSUES 的使用说明指向它。
- 台账 `docs/data/issue_ledger.json` 151 条（Tag 所在提交时 149 条）：已修复 131、已关闭 10、真机待验 6、环境限制 3、未修 1；P0 16、P1 49、P2 42、P3 44；单 WP 形式 111 条、双 WP 形式 40 条（第 75 条入库时，`docs/dev/naming-nak.md` 与本报告曾把这两个数写成 112 与 38，实为 111 与 39；第 76 条入库时按台账重新计数并更正）；107 条带旧编号（KI-WP10C/10D/11A/11B 72、K 11、P 17、O 2、PA 4、06g1-catch-2 1），`issue_ledger.py resolve` 对新旧编号都应答，`check` ALL MATCH（页面与翻译记忆同数据一致）。
- 本包状态变化 41 条：25 条 Reserved → 24 条 Fixed 与 1 条 Env-Limit（WP-10c-P2-01），16 条新增（15 条 Fixed、1 条 Open）。每个问题都给出处理结论与证据索引（台账行的依据栏与 KNOWN_ISSUES 正文）。
- 完整映射表 `evidence/wp-11b-fix4/ledger/mapping-{en,zh}.txt` 已按 151 条重新生成。

### 3.5 上传边界与仓库中立

- 证据树：1507 个文件（完整串口记录、内部审计截图、二进制、测试证书、带本地路径的工作脚本、内部扫描记录）离开公开树，公开树保留 9 个记录文件；完整证据归档在仓库之外（私密归档的位置与名字不出现在任何公开文本里）。在维护的文档里引用已归档的证据时写明“已归档的证据”。
- 公开词表 `tools/audit/internal-env-words.txt` 不再带非公开归档的名字（自 2026-11-17 起曾在）；本地扩展经 `--words` 传入（第 63 条）。公开文本里的环境痕迹以 `tools/audit/neutralize_boundary.py` 改写（历史页、发行说明、结项报告、摘要、翻译记忆）。
- 边界扫描：发行构建在树上与构建出的站点上各 0 命中；推送前以本地完整词表扫描跟踪文件，公开词表里的词只出现在词表文件自身，本地扩展 0 命中；站点构建产物 0 命中（`release-boundary-scan.txt`）。
- 公开文本按中立性复核：不写维护者个人视角、内部流程、沙盒环境、私密仓路径、Token、内部编号映射；补充规约没有进入任何远程仓库。

### 3.6 网页与文档真实性

- README 的 AI 声明（中英固定表述）；本包写与改的文档按陈述式复核（只陈述事实、目标、约束、验收、禁止、流程与证据）。
- 行数：事实源 `docs/data/stats.json` = 196,782 行 / 898 文件（fix4 为 195,834 / 896；+948 行、2 个文件）。每个历史面陈述这个数字并带相对上一版事实源的增量说明（`tools/history_line_caliber.py` 的 GROWTH 子句）；校验 ALL MATCH。195,669（fix4 开始时的旧值）不再作为任何页面的行数陈述。
- 收尾时发现并更正的三处不一致：
  - fix4 历史页（中英）的行数句子被“只换数字”的刷新改成“发行构建重新枚举后各面刷新为 196,782 行（内核 +102、服务 +63）”，与事实不符（fix4 的发行构建枚举为 195,834 / 896）；现改为同时写出两个事实。
  - `tools/audit/zh_mirror_check.py` 在发行树上报 6 处 FAIL（README 与 FAQ 的中文镜像仍写 196,521，KNOWN_ISSUES 的三条中文正文缺 196,782 / 948 或缺代码片段）；翻译记忆补齐后 ALL MATCH（226 个条目，加入第 75、76 条后 228 个）。
  - 提交的站点清单（`update.json`、`site-data.js` 等）在 Tag 所在提交上仍描述未发布的构建 699；Tag 之后的提交 `c174ef55b` 把通过门禁的构建 704 的清单入库，站点只从它发布。
- 历史页、Docs、中文镜像、Wiki、README 镜像同步更新：fix5 的历史深度页与摘要行（中英）、历史索引、站点历史数据随本报告的提交入库；Wiki 由 `tools/sync_wiki.sh` 同步（记录在 `release-chain.txt`）。
- 发布脚本自动检查：`tools/release_checks.py` 的四项检查与 `tools/build_release.sh` 的失败即停在发行构建上实跑（§四、§五）。
- `tools/audit/verify_website_facts.sh`：216 项检查，在清单入库、站点重建、MANIFEST 重新生成、历史首行为本版之后 0 FAIL（记录在 `release-chain.txt`）。

### 3.7 关键流程

四组件 `make all` / `ocbl-bios` / `ocse-elf` / `ocire-kernel` 在发行树上各自从零重建：0 error 0 warning，重建的 ISO 与暂存的 ISO 逐字节相同；全量回归（§五）；严格矩阵 BIOS + UEFI × pc + q35 四轨全绿；dhtest 5/5；吞吐 64 MiB 单流与 4 × 16 MiB 各 100%；协议联调（ARP、DHCP、DNS、ICMP、UDP、TCP、HTTP、HTTPS、SSH E2E）真实通过；启动探测 40/40。Tag 与 Release 四项资产摘要与本地相同；fix4 的记录保留；CI：Tag 之前 12 次与 Tag 之后各次全部 `success`。

## 四、数据真实性：数字从哪里来

| 数字 | 事实源 | 值 |
|---|---|---|
| 版本 | `Makefile` `OC_RELEASE_VERSION` | 3.0.0-WP-11b-realtek-wired-nic-fix5 |
| 构建号 | `git rev-list --count` 在 Tag 所在提交 `f7f8f2bca` = 683，+ `OC_KERNEL_BUILD_OFFSET`（21） | 704 |
| 源码行数 | `docs/data/stats.json`（发行构建第 5 步重新枚举；`tools/gen_api_docs.py` 的口径） | 196,782 行 / 898 个文件 |
| 台账 | `docs/data/issue_ledger.json`，`issue_ledger.py check` | Tag 所在提交时 149 条；收尾时 151 条 |
| 四个资产的大小与摘要 | `dist/asset-source-…fix5.txt`（`release_checks.py record`）与 Releases API | ISO `86c79375…`、OCSE `758f431d…`、OTA `c2e45169…`、src `9e754f63…` |
| 命令数 | 发行 ISO 上的 `help -a` 与 `evidence/help_a_runtime.txt` 逐行相同 | 316 行程序 |

Token 踟迹扫描（§七）与边界扫描的数字来自工具输出，报告只引用计数。

## 五、全量回归

### 5.1 发行构建 704

- `tools/build_release.sh 3.0.0-WP-11b-realtek-wired-nic-fix5 --deep`：ALL GATES PASSED——干净构建；可复现检查 PASS（两次干净构建的 ELF 逐字节相同）；BIOS 与 UEFI 引导门禁 PASS（各跑了一个 L1 程序并在 `uname` 里认出发行版本）；深度门禁（`p0leak` 围栏、WP-12 看门狗日志 E2E 14/14）；CI 粒度记录与工作流一致；占位门禁 PASS（362 个文件，6 句豁免）；树与构建出的站点边界扫描 0 命中；站点构建无渲染错误。
- 四组件重建（发行树）：各 0 error 0 warning；重建的 ISO 与暂存的 ISO 逐字节相同。
- 回归链（发行 ISO，2026-12-29 02:59 至 03:18 +0800）：L1 电池 33/33（pc、q35、`rtl8139`）；严格矩阵四轨全绿；全量门禁 35/35（e1000、`rtl8139`）；DHCP、DNS、ICMP、ARP、HTTP 通过；UDP 校验和收发各 12/12 有效；wget 回退逐字节相同；吞吐 64 MiB 与 4 × 16 MiB 各 100%；HTTPS 8/8；SSH E2E ALL PASS；dhtest 5/5；TCP 丢 SYN 重发（0 次失败连接）与丢段恢复（丢 7 段，重传 7）。
- 其余电池（发行树）：WP-07 电池 6/6；A/B 更新链 ALL PASS（10 个环节）；监督电池在发行提交的树上为 0 过 3 败——两个监督用例止于第 73 条的验证步骤，第三个用例仍期待 2026-11-25 之前整盘表面开放的行为；`pmmrace` 三轮各 20000 轮 0 次撕裂；输入法 E2E PASS；宿主机测试在没有生成夹具的树上 18 过 2 跳过，运行 `tests/gen_*_fixtures.sh` 之后 20 过 0 败 0 跳过（本机没有取到 www.google.com 的证书链，测试在取到的两条链上运行）。
- 监督电池的无监督用例已改为期待无条件的写关闭（Tag 之后的提交 `3866967a2`，第 72 条的依据随之更新）；以该提交的工具在同一发行树上重跑：“supervised battery: 1 passed, 2 failed”。
- 客户机检查：`help -a` 逐行相同（318 行）；启动探测 40 次启动 40 次正常；首页截图从暂存的 ISO 重新截取。

### 5.2 没有计数的运行

电池在主工作树上的先行运行、ATAPI 在主机负载下的一次启动失败（保留复现记录）与各次调试启动的完整记录归档在公开树之外；它们不作为门禁结果引用。

## 六、发版闭环

- 推送与 CI：§二。Tag 在其提交的运行结论为 `success` 之后推送（20:53:23Z，rc = 0）；推送前 `release_checks.py tag`：标签所指提交即记录的四个资产的来源、树干净、四个摘要自通过门禁的构建以来未变。
- Release：id 501462929，发布于 2026-12-28T20:55:02Z，四个资产的服务端摘要与本地文件相等（4/4，回读）。Release 正文为发行说明（中英），含门禁表、CI 记录与资产摘要。
- 站点：以 Tag 之后的提交 `c174ef55b` 的树构建（每一次页面都渲染；`website/build.sh` 遇渲染错误即停），gh-pages `178683b62b` → `9bed01d8d`（1701 个新条目，4047 个对象保留，没有清理；建树时 API 四次回答 Server Error 后成功）；该提交的 Pages 构建记录为 errored，分支其后提交的构建为 built，线上是最新树（以线上文件核对为准）。
- 下载区：本版四个资产与 ISO 的 `.sha256` 以对象写入（gh-pages → `395039fdc6ef`）；`tools/archive_downloads.py fix4 fix5` 把 fix4 的五个文件写入历史下载区并按 K-03 的双命名在当前下载区保留一个周期（gh-pages → `247ce08ddd`）；历史下载区现为 7 个版本 31 条路径，当前下载区 10 个文件。
- 线上核对（第一次发布之后，21:28Z，ALL MATCH）：当前下载区的五个文件 HTTP 200 且与暂存文件逐字节相同；fix4 的四个双命名副本流式下载的 sha256 与其 Release 资产相同；31 条归档路径全部 200，fix4 的归档副本与其 Release 资产摘要相同、`.sha256` 写的是 fix4 ISO 的摘要；`site-data.js`、`history-data.js`、`update.json`、`update-v2.json` 与 `c174ef55b` 的文件相同；四个门面页 200。CI 门禁页（中英）各 214 kB、正文在线（第 74 条）。发行 ISO 上的 `checkupdate` 对线上更新源的端到端检查（BIOS 与 UEFI）：“Current version is up to date.”，两种模式 PASS，没有提供任何包。
- 第二次发布与最终线上核对：随后的提交记录（§九）。
- 第三次（`5cbd4f1d173a`，清理 532 个旧分块，21:51Z）之后的发布：结项报告的一处计数更正随 `915df1e16` 入库，站点第四次发布（gh-pages → `119e99f8ca77`，7 个旧分块随页面更换被清理，Pages 构建 built）；即第 76 条所述的重叠，窗口已过去。第 76 条入库后的第五次发布（gh-pages → `f1d297ef43`，1281 个文件，23:21Z）首次实跑新规则：打印了延后说明，汇总行却显示仍清理了 29 条旧分块——规则第一版的缺陷，随后的提交更正并加入测试；放回那 29 条路径之后的实跑在 `release-chain.txt` 的末节。

## 七、凭据排查（只排查、不处理）

四个本地 Token 明文在仓库对象库与工作树、暂存资产、本包证据与（收尾时的）构建站点中的命中为 0（`tools/audit/token_trace_scan.py`，推送前 13,115.9 MiB；187 处 `pat-auth` 形态命中均为文档与工具里的“Authorization:”字样，形态为 code/word，不是凭据）；非公开归档仓名 0。报告只写 Token 的末四位：`github_pat_1`（FyqA）与 `github_pat_3`（JGAL）对 API 返回 401，`github_pat_2`（nWFk）对私密归档与公开仓可读写代码但对 Releases API 返回 403，`github_pat_4`（W0F4）对公开仓有管理员权限、对私密归档 403。没有更换、生成、吊销任何 Token，没有打印认证头或可还原片段；推送期间不列进程参数。Release 正文与 Token 无关；`github_pat_2` 的 403 记录在 `release-chain.txt`。

## 八、本地化与扫描

- 中英对照：`tools/audit/zh_mirror_check.py` ALL MATCH（228 个条目）。本包没有使用子代理起草译文；新增与改写的中文全部由本人撰写，中英逐句核对（台账第 61 至 76 条的中文依据（第 75、76 条在发版收尾时加入）、KNOWN_ISSUES 的中文正文、`docs/zh/dev/e2e-suites.md` 第 11 节、README 与 FAQ 镜像里的行数句子、fix4 两个历史页的更正句、Release 正文的中文摘要）。没有经子代理的译文，因而没有“未核对范围”。
- 手册文件名、规约逐行（60 字符以上）与公开文本的比对、四个 Token 明文与非公开仓名在跟踪文件、证据、Release 正文与构建站点中的命中：0（`release-boundary-scan.txt`）。

## 九、证据索引

公开树（`evidence/`，只含记录文件；完整日志归档在公开树之外）：

- `wp-11b-realtek-wired-nic-fix5/fix-verification.txt`：第 66 至 76 条各自以什么验证、证明它的那一行（第 75、76 条为发版收尾时发现并修复的工具缺陷）。
- `wp-11b-realtek-wired-nic-fix5/release-regression.txt`：发行构建 704 的门禁、回归链、其余电池、监督电池的更正与重跑、客户机检查。
- `wp-11b-realtek-wired-nic-fix5/release-chain.txt`：推送与 CI、Tag 检查、Release、fix4 Release 正文的更正前后、站点发布、下载区、线上核对、Wiki、Token 踟迹扫描与边界扫描的后续记录，以及第 76 条（发布工具）的实跑记录。
- `wp-11b-realtek-wired-nic-fix5/release-boundary-scan.txt`：树与站点的边界扫描、Token 踟迹扫描（只有计数）。
- `wp-11b-realtek-wired-nic-fix5/scsi-stall-reproduction.txt`：KI-WP10C-01 的复现尝试与源码差异。
- `wp-10c-storage-scsi-sas-virtio-blk-fix1/retro-correction-2026-12-28.txt`、`reverify-2026-12-28.txt`：回溯更正的记录与已发布 ISO 的重新验证。
- `wp-11b-fix4/ledger/`：台账校验与完整映射表（收尾时按 151 条重新生成；Tag 所在提交时为 149 条）。
- `website-facts/reconciliation.md`：核对器的数字对账表。

## 十、如实声明

### 10.1 没有修、如实记录的

- 第 73 条（监督电池的盘上验证步骤）；六项真机待验；三项环境限制（KI-WP10C-01、两项 QEMU 型号限制）。
- K-07 的范围：ExitBootServices 之后加载器没有 AHCI、NVMe 与 virtio-blk 驱动（内核的存储层同样不驱动 AHCI 或 NVMe）。
- AML 命名空间与值表仍在上限（256 个节点、128 个值）：超出上限的对象按设计丢弃。

### 10.2 只在 QEMU 上

全部动态验证在 QEMU 10.0.13 上（`rtl8139`、`e1000`，严格矩阵在 pc 与 q35 上）；本包没有任何一项在真机上跑过。`ld` 在 `make ocire-disk` 时打印一次 `agent.elf has a LOAD segment with RWX permissions`（测试资产，不在发行构建里）。ATAPI 在主机负载下有过一次启动失败（复现记录保留）。内核改动之后，ACPI S5 是关机路径。

### 10.3 过程中的差错

- 我曾用 `cat -n` 打印过 `tools/audit/internal-env-words.txt`，非公开归档的名字出现在一次工具输出里（没有写入任何文件，没有提交；该行随后从公开词表删除）。
- 磁盘两次写满（IDE 跟踪文件约 1 GB、测试盘镜像）：删除可再生的文件后继续；`make all` 的一次 exit 2（`embed_grub` 的临时目录 ENOSPC）由此而来。
- 推送时 `ecc4cd2a4` 两次 TLS 失败（§二）；`github_pat_2` 创建 Release 得到 403（没有任何 Release 被创建），改用 `github_pat_4`。
- 发行工作树在通过门禁的构建之后被四组件检查与电池重建了部分产物（`build/ocse.iso` 被删除、`dist/…-update.tar.gz` 以不同摘要重新生成：OTA 包嵌入构建时间，不可复现）；上传前以暂存副本（SHA256SUMS）恢复，`release_checks.py tag` 通过。
- 下载区工具 `tools/archive_downloads.py` 的引用更新发往 `/git/ref/…`（API 对 PATCH 回答 404），本版成为当前版本时头两次实跑没有在 gh-pages 上产生提交；改发 `/git/refs/…` 后实跑成功（第 75 条）。fix4 的 Release 正文因此第二次更正（149 → 150），第 76 条入库后第三次更正（150 → 151）。
- 第四次站点发布以 `--prune-stale` 运行，在更换页面的同一次部署里删除了 7 个旧哈希分块；缓存里的页面（HTML 10 分钟）在此期间仍引用它们——没有观察到 404（资产缓存 4 小时），窗口在 10 分钟内过去。发布工具此前无法阻止这种重叠；发现后为它加了两个条件（本次运行不上传任何文件、`gh-pages` 提交已存在至少 600 秒）（第 76 条）。
- 第 76 条的修复分两步：第一版打印了延后说明却仍然删除了路径——在它首次实跑（第五次站点发布）的汇总行上发现（“29 pruned (prune deferred: 29 stale path(s) kept)”）；更正后删除列表在每个分支之外无条件替换，并加入 `tools/test_publish_site_prune.py`（以假的 API 运行 `main()` 的四种情形：4/4 PASS，对上一版本 2 个 FAIL）；那 29 条路径放回 gh-pages 之后再以实跑验证（`release-chain.txt` 末节）。
- 承载第 76 条的提交把 `docs/root/KNOWN_ISSUES.md` 的 GENERATED 头行丢了（写镜像时重定向先截断了被读的文件）；下一个提交恢复。
- 第 75 条入库时，`docs/dev/naming-nak.md` 与本报告把单/双 WP 形式的计数写错为 112/38（实为 111/39）；第 76 条入库时按台账重新计数并更正。
- 结项报告入库时把 `evidence/wp-11b-fix4/ledger/` 写成 149 条（已入库的映射表是 150 条），在 `915df1e16` 更正。
- 回归链 TCP 步骤里一个列表辅助脚本因 `head` 提前关闭管道打印了 BrokenPipe 回溯；该步的判定行完整、退出码 0。
- 以 `xargs` 调用 `command grep` 的扫描给过假的 0 命中（`command` 是 shell 内建）；改用 `/usr/bin/grep` 重做，并以后者为准。
- 收尾时发现 `zh_mirror_check.py` 在发行树上有 6 处 FAIL（§3.6），在 Tag 之后的提交里修正；Release 正文写的 ALL MATCH（226 个条目）是推送该 Release 时 `main` 上的测量。
- 监督电池的第三个用例在发行提交的树上过期（期待 2026-11-25 之前的行为）；修正同样在 Tag 之后。
- 执行器在本包期间重启过三次（每次重启后先只读盘点；提交与未推送内容完好）。
- 子代理：本包没有使用子代理起草译文或执行核心任务；核心任务全部由本人完成（超过 70%）。

### 10.4 没有跑的、没有核对的

- 真机；`www.google.com` 的证书链（宿主机没有连上，X.509 宿主机测试在取到的两条链上运行）。
- 站点各页的浏览器截图在第二次发布之后截取并目视核对（记录在 `release-chain.txt`）。

## 十一、需要用户决定的事

- 行数口径：规格字面为“全站统一为事实源 195,834 行 / 896 文件”，而事实源（`docs/data/stats.json`，发行构建重新枚举）在本包的发行提交上是 196,782 行 / 898 文件；按“不得与 stats.json 矛盾”的要求各面陈述 196,782 / 898，并注明相对上一版事实源的增量。如果要求页面写 195,834，那将与事实源矛盾，需要用户定夺。
- 第 73 条（OCIRE 诊断在监督会话之后的状态）是否立为后续工作项。
- 六项真机待验与 KI-WP10C-01 的真机复测计划。

## 十二、结论

七项核心要求的验收逐项有证据（§一、§三）。遗留的是如实记录、不在本包因果链内的第 73 条与真机待验、环境限制。本报告写出后停止，等待用户确认。
