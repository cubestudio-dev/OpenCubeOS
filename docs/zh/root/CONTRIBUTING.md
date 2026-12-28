<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- GENERATED zh mirror of the repository-root CONTRIBUTING.md - maintained by
     tools/docs/gen_zh_root.py (translation memory tools/docs/zh_root_tm.json);
     the source of truth is the root file. Entries: 14, translated in full: 13,
     title only: 1, body only: 0, English verbatim: 0, source already Chinese: 0 -->

# 为 Open Cube OS 做贡献

感谢你有意贡献！Open Cube OS 是一个从零写起的 x86_64 内核，
每一类贡献——代码、文档、驱动上线、bug 报告——都受欢迎。

## 基本规则

1. **内核字符串是 ASCII 英文。** 系统自身打印的一切（命令
   名、提示符、启动消息、帮助文本）必须保持纯 ASCII。非
   ASCII 文本可以出现在用户数据和文档里，绝不进入内核可见
   的字符串。
2. **命令面只增不减。** 已发布的 ring-3 命令可以在内部重做，
   但其名字与总体行为必须保留；移除会破坏接口契约。新命令是
   `ocos/l1apps/` 下一个新的 ring-3 应用文件夹，带一个工作包标签
   （`tools/gen_userprogs.py` 的 `WP_TAGS`；见 `docs/l1/writing-apps.md`）。
3. **零警告。** 构建以 `-Wall -Wextra -Werror` 编译。引入
   警告的变更就是坏变更——在你的机器上是，在 CI 上也是。
4. **不要桩，不要假数据。** 若特性不完整，在代码和文档里
   明说——绝不掩饰。一个只做探测并报告"此机不支持"的驱动
   没问题；一个假装能工作的驱动不行。
5. **处处 Apache 2.0。** 每个新源文件以 SPDX 头开始：

   ```
   /* SPDX-License-Identifier: Apache-2.0 */
   /* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
   ```

## 开发流程

### 1. 把构建跑起来

遵循 [BUILDING.md](BUILDING.md)。Linux 上的短版本：

```
tools/build.sh iso      # kernel + bootable ISO
make test               # host-side unit tests
```

你需要 `gcc, nasm, grub-mkimage, xorriso, mtools, python3, zip`
（`tools/build.sh` 会检查并告诉你确切缺哪些，或用 `--install`
安装它们）。

### 2. 做你的修改

- 保持修改聚焦：每个拉取请求一个驱动、一个修复或一个文档
  章节。
- 每个内核源文件都携带 SPDX 头——保留它。
- 新命令：在 `ocos/l1apps/` 下加一个 ring-3 应用文件夹（一条命令 =
  一个应用 = 一个文件夹；`tools/gen_userprogs.py` 据此重新生成注册表
  与帮助行），并抬高等回归期望的命令计数下限
  （`tools/run_fix4_regression.py`）。

### 3. 推送前测试

最低门槛，全部要过：

```
make kernel             # 0 errors, 0 warnings (-Werror enforced)
make test               # host unit suite (tools/run_host_tests.py)
make iso                # hybrid BIOS+UEFI ISO builds
make reproducible-check # two clean builds -> byte-identical ELF
```

然后启动它：

```
make run-bios   # or: qemu-system-x86_64 -cdrom build/opencube.iso
make run-uefi   # OVMF path
```

若你的修改碰到下表所列内容，对应的深度测试同样必须跑：

| 你碰了…                  | 还要跑                                              |
|---------------------------------|-------------------------------------------------------|
| 存储 / 文件系统           | 客户机里的 `fstest`、`dhtest`                       |
| 加密 / TLS / SSH              | 客户机里的 `cryptotest`、HTTPS E2E                  |
| 看门狗 / klog / health        | `tools/wp12_watchdog_logging_e2e.py build/opencube.iso` |
| 完整启动路径              | 回归套件（`tools/run_fix4_regression.py`） |
| A/B 槽位或 OTA                | 客户机里的 `ab_partition_test`、OTA 安装测试    |

CI（`.github/workflows/build.yml`）在每个 PR 上运行构建、
打包、宿主机测试和可复现性门禁——合并前必须绿。

### 4. 提交风格

- 每个逻辑步骤一个提交；每条提交信息回答*什么*和
  *为什么*，而不只是*什么*。
- 用领域作前缀：`usb: ...`、`fs: fat32: ...`、`docs: ...`、
  `build: ...`。
- 若你修复了一个被跟踪的审计 bug，在信息里引用它的
  编号（`BUG-0136`）。

### 5. 拉取请求

1. 从 `main` 分叉或开分支。
2. 推送你的分支，向 `cubestudio-dev/OpenCubeOS` 开 PR。
3. 填写 PR 模板的核对清单：
   - [ ] 以 0 警告构建（`-Wall -Wextra -Werror`）
   - [ ] 宿主机测试通过（`make test`）
   - [ ] 在 QEMU 里启动过（BIOS 与 UEFI）
   - [ ] 相关深度测试通过（上表）
   - [ ] 文档已更新（`docs/` 下的手册页，L1 面变更时还有
         接口清单）
4. 预期会收到关于边界情形、DMA 界限和错误路径的评审
   意见——对内核代码来说这很正常。

## 版本号纪律（3.0.0 阶段）

**一个阶段，一个版本主干。** 在构成 3.0.0 阶段的 74 个工作包全部完成之前，发布版本固定为 `3.0.0-WP-<work-package-name>`。次要号和补丁号这两个组成部分**不会**自行变动：在本阶段，任何贡献者、任何单独行事的工作包，都不得调高补丁号、次要号或主号——主干始终是 `3.0.0`。工作包在后缀中署名；它从不抬高主干。

**Makefile 字面量是唯一的真实来源。** `Makefile` 中的 `OC_RELEASE_VERSION`（`Makefile:102`）是版本字符串的唯一权威——内核横幅、`uname`、OTA 清单和 ISO 都从它那里取值。编辑这个字面量是一种*发布动作*，而不是代码变更：它需要工作包授权，并且会把整棵代码树一并拖动。

**版本号存在于许多地方；变更必须触及所有这些地方。** 同一个字符串出现在 `Makefile`、`README.md`、`docs/release/`、`website/` 静态页面和 `website/assets/site-data.js`、`update.json` / `update-v2.json` 清单、git 标签名以及资产文件名（`.iso`、`-src.zip`、`-update.tar.gz`）中。只改动其中一处永远不算版本变更——版本变更是一次全仓库范围的对齐。验收是机械的：`git grep -n '<old-version>'` 必须不返回任何内容，已记录在案的非版本匹配（上游 npm 软件包版本、文档中的 IP 字面量、归档的证据文件名）除外。

**违规即发布事故。** 未经授权的版本跳跃会被当作一次发布事故来处理，而不是当作笔误。回滚流程是：在全仓库范围内替换该字符串、重新打标签、重新上传资产、重新部署 gh-pages——按此顺序进行，并在各步骤之间保持 `git grep` 检查通过。

参见 `docs/release/versioning.md`（版本号规则、构建号和兼容性承诺）。

### 发布历史纪律（每次发布必须执行）

**发布历史的各面没有说完成，发布就没有完成。** 到达每个构建产物
的版本号只是发布的一半；另一半是用户能找到并读到改了什么。发布历史
的各面是生成的，从不手工维护（WP-11b-fix3：手工维护的索引前后计数
不一、漏列了三个发布，还把一个十二月里的发布自行称作"当前"），而且
是发布本身的一部分：

1. **`docs/data/releases.json`**——Release 索引，由
   `tools/audit/fetch_release_index.py` 从 Releases API 写出：每个
   已发布 Release 及其日期与 URL。GitHub Release 一旦存在就运行它。
2. **`docs/data/history-summaries.json`**——该行的双语
   `title_en` / `title_zh` 与 `body_en` / `body_zh`（手写文字：摘要
   必须描述本次包实际改了什么，与其周围条目同一语体）。没有摘要的
   Release 会让生成器停下：没有自己的行，发布就不能出厂。
3. **`tools/gen_history_data.py`** 写出
   `website/assets/history-data.js`——每个已发布 Release 一行，最新
   在前，加上考古行（WP-01 … WP-07）；
   `tools/audit/verify_website_facts.sh` 以 `--check` 运行它，作为
   一道门。
4. **`docs/history/<version>.md` 与 `docs/zh/history/<version>.md`**——
   每个发布在两种语言里各一页：版本、日期、Release 链接、摘要、
   证据。`tools/gen_history_index.py` 从磁盘上的页面推导索引页、
   当前发布指针页与 Docs 侧边栏（`--check` 是同一道门）。
5. **GitHub Release 本身**——标签、标题与正文。网站与 Docs 页都
   链接到它，所以空的正文会让这些链接指向无用之物。

**截图必须真实。** 加到历史页的任何图片都是那个确切版本在运行的
一次截图（在 QEMU 下对 ISO `screendump`，或真机）。用更新的构建
冒充更旧的版本是伪造，与任何其他伪造证据同等对待。没有归档截图的
发布在其页面上明说，并改为引用其证据文件。

**绝不编造历史。** 版本号、日期、特性列表与截图都必须可追溯到某件
产物：一个 git 标签、一段 GitHub Release 正文、一个发布说明文件，
或一棵确实被检视过的源码树。WP-01 至 WP-07（2026-09-17 至
2026-09-23）早于第一个 GitHub Release，只存在于考古档案里；它们的
条目是通过启动每个 ISO 并比对每棵源码树重建的——这也是未来任何
空缺的标准。

**发布历史这一半的验收：**

- `python3 tools/gen_history_data.py --check` 与
  `python3 tools/gen_history_index.py --check` 都通过。
- 该发布的行是 `website/assets/history-data.js` 的第一行，其 `url`
  解析到一个真实的发布页。
- 该发布的 Docs 页在两种语言里都存在，并被生成的索引列出；历史页
  在第 1 页显示该条目，分页器仍能到达最后一页。
- 任何新的 Docs 页都带着它的证据：存在真实截图之处有真实截图，
  有逐字的 Release 正文、带已发布摘要值的资产表与扩展接口清单，
  一如相邻各页。

## 提交与推送纪律

这条适用于**每一个**任务，不只是发布任务。

**一次验证过的批量，一次推送。** 只有批量内*全部*任务完成并验证通过后，
才提交并推送。禁止边做边推，禁止推送半成品：一次推送即声明代码树能构建、
能启动、且门禁全绿。

**提交前以下各项必须全部成立：** `make all` 0 错误 0 警告、全量回归通过、
`git status` 无遗漏的生成物（版本戳、`docs/data/*.json`、生成的镜像文件）、
且没有仍在后台运行的构建或测试进程。

**双仓，一次推送。** 公开仓 `cubestudio-dev/OpenCubeOS` 与非公开归档仓仓
**同时**推送——一次推送覆盖两者。只到达其中一个仓的提交属于不完整交付。

**Author 身份是机器硬门。** git author 必须是
`cubestudio-dev <cubestudio@qq.com>`；`tools/build_release.sh`（`:44-45`）
以机械方式强制该身份，不符即构建失败。

**gh-pages 跟随推送。** 只在推送落地后才部署 gh-pages，并线上验证——
部署后的页面是交付的一部分，不是后续补充。

相关：`docs/dev/pr-workflow.md`（本批量纪律所依托的拉取请求门槛）。

## 报告 bug

开一个 issue，附上：

- 客户机里 `uname -a` 的构建标识、
- 确切的命令序列、
- 串口日志（`-serial file:log.txt` 是你的朋友）、
- 在 BIOS、UEFI 还是两者上复现。

安全敏感的报告：见 README 中的 `SECURITY` 注记——不要
开公开 issue；改为邮件联系维护者。

## 文档贡献

`docs/` 下的文档树是产品本身，不是事后补充。若你新增
一条命令或一个接口，对应的手册/参考页必须在同一个 PR 里
落地。参考页从真实代码树生成（`make api-docs`）——不要
手改生成的表。

## 许可

提交贡献即表示你同意它以 Apache 2.0 授权（仓库根的
`LICENSE` 文件），且版权行可以携带项目的持有者。

感谢你和我们一起构建 Open Cube OS。
