<!-- SPDX-License-Identifier: Apache-2.0 -->
# NAK 命名规范

3.0.0 的代码树是 NAK（network-application-kernel）架构：一个服务内核
（`ocos/`）与 ring-3 程序。命名遵循规则，使代码树自身就是分类法，
文档、接口页与问题台账都能从名字推导出来。本页汇集这些规则；每条规则
注明其完整陈述所在的位置；最后一章“问题命名”的规则只在此处陈述。

## 源码文件

按 2026-12-26 的代码树统计（逐目录 `ls`）。

- 内核：`ocos/kernel/core_<area>_<thing>.c` 与 `.h`
  （`core_lib_*` 15 个文件，`core_boot_*` 9 个，`core_mm_*` 6 个）；
  架构层在 `arch/`。
- 驱动：`ocos/drivers/<bus>/drv_<bus>_<device>.c`
  （`drv_net_*` 15 个 `.c` 文件，`drv_storage_*` 14 个，`drv_time_*` 4 个）；
  一个家族有多个器件时，在总线之后加上家族
  （`drv_storage_virtio_blk.c`、`drv_storage_scsi_lsi.c`、`drv_storage_ata_dma.c`）。
- 服务：`ocos/services/<name>/src/svc_<name>_<thing>.c`，服务的契约头文件在
  `ocos/services/<name>/interface/svc_<name>_<contract>.h`
  （`svc_net_core.c`、`svc_display_ime_engine.h`）。服务与驱动的 NAK 规则——
  一切都通过增加一个文件来扩展——以及注册宏，见
  [writing-services.md](writing-services.md)。
- ring-3 契约：`ocos/interface/l1_*.h`（`l1_api_syscall.h`、`l1_i18n.h`、
  `l1_svc.h`），清单见 [environment.md](environment.md)。
- ring-3 程序：`ocos/l1apps/<program>/`。

## 符号

函数为 `<module>_<verb>_<object>`（`driver_block_flush`、`klog_write`、
`mem_vmm_map_page`）；静态辅助函数留在文件内；全大写常量带模块前缀
（`OC_MB2_TAG_END`、`VMM_FLAG_PAGE_OWNER`、`SSH_RECV_IDLE_TICKS`）；表示
归属的标志位在名字里写明归属者（`VMM_FLAG_PT_OWNER`、`VMM_FLAG_PAGE_OWNER`）。
完整的一章是 [coding-style.md](coding-style.md) 的“命名”一节。

## 工作包、发行与证据

- 工作包命名为 `WP-<name>`（`WP-11b-realtek-wired-nic`）；工作包的补充整改包
  命名为 `<package>-fix<n>`（`WP-11b-realtek-wired-nic-fix4`）。
- 版本号为 `3.0.0-<package>`（`3.0.0-WP-11b-realtek-wired-nic-fix3`）；
  Tag 为 `v` 加版本号；Release 以版本号命名，资产命名为
  `opencube-<version>.iso`、`ocse-<version>.iso`、
  `opencube-<version>-update.tar.gz`、`opencube-<version>-src.zip`。
  版本规则见 [build.md](build.md) 与 `docs/release/versioning.md`。
- 证据放在 `evidence/<package>/`；结项报告为
  `docs/reports/<package>-结项报告.md`。
- L0 程序或服务里带编号的问题记为 `BUG-nnnn`（如源码里的 `BUG-0279`）；
  留给后续工作包的规则引用其编号。

## 问题命名

每一个记录过的问题——缺陷、声明的限制、环境限制、对不实陈述的记录、
真机待验的事项——都有一个编号。编号写作：

    WP-<所属>-P<等级>-<编号>-<简述>-<状态>              （由所属工作包发现）

    WP-<所属>_WP-<发现>-P<等级>-<编号>-<简述>-<状态>    （由别的工作包发现）

- `所属`——问题归属的工作包代号：记录里点明了引入或拥有该代码的工作包，
  用该工作包；否则用修复它的工作包；再否则用记录它的工作包。
- `发现`——发现该问题的工作包；只在它与所属不同时写出（双 WP 形式）。
- `等级`——`P0` 最高，`P1`、`P2`，`P3` 最低。
- `编号`——两位数字，按发现工作包的发现顺序递增，与问题归属哪个工作包无关
  （WP-11b 发现了 01 至 43，其 fix4 续用 44 至 60）；跨工作包的补充整改包延续计数。
  编号不复用；校验器按“所属 / 发现”这一对检查。
- `简述`——小写的简短描述，以连字符分隔；不随状态变化。
- `状态`——实时状态，取下表中的一个。事实变化时，状态部分随之变化，编号
  也随之变化；状态之前的部分从不变化，是稳定的键。

示例：`WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed`
（由 WP-11b 发现并归属 WP-11b）、
`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Fixed`
（归属 WP-10c，由 WP-11b 发现）。

### 状态词表

| 状态 | 含义 |
|---|---|
| New（新增） | 已记录，尚未评估 |
| Fixed（已修复） | 已修复；依据写明工作包与验证 |
| Reserved（已立项，未修） | 已立项，未修复；依据写明原因或阻碍 |
| Unconfirmed（未确认） | 已报告，未复现 |
| RealHW-Pending（真机待验） | 已实现，只在 QEMU 上验证，真机待验 |
| Env-Limit（环境限制） | 环境的限制（模拟器型号、宿主机），不是缺陷 |
| Open（未修） | 已知，未修，尚未立项 |
| Closed（已关闭） | 不经修复而关闭：误诊、撤回或属设计 |
| Superseded（已被取代） | 被另一个问题取代 |

### 台账是唯一的数据源

`docs/data/issue_ledger.json` 每个问题一行：编号、旧编号（从未有过旧编号的
记为 `-`）、所属、发现、等级、编号、简述、状态，以及状态依据的中英两种文本。
2026-12-29 时共 151 个问题：已修复 131 个，已关闭 10 个，真机待验 6 个，
环境限制 3 个，未修 1 个，没有已立项（未修）条目；P0 级 16 个，P1 级 49 个，P2 级 42 个，
P3 级 44 个；单 WP 形式 111 个，双 WP 形式 40 个。2026-12-26 时为已立项（未修）的 25 条
已在 3.0.0-WP-11b-realtek-wired-nic-fix5 闭合——24 条记为已修复、1 条记为环境限制——
并新增第 61 至 76 条。

`KNOWN_ISSUES.md` 由台账生成并对照台账校验：每个问题的条目以编号开头，
标题下有一行状态行；页首的台账表列出全部问题。工具为
`tools/audit/issue_ledger.py`：

    python3 tools/audit/issue_ledger.py check            # 数据、页面与翻译记忆一致
    python3 tools/audit/issue_ledger.py resolve <编号>    # 旧编号 -> 新编号，以及反向
    python3 tools/audit/issue_ledger.py table [--lang zh] # 台账表
    python3 tools/audit/issue_ledger.py sync              # 按数据重写页面与翻译记忆

### 旧编号保留

规则之前记录的问题在行里（`old_id`）和条目的状态行里保留旧编号；`resolve`
对两种编号都应答。旧形式有 `KI-WP<n><X>-<nn>`（WP-10c：1，WP-10d：8，
WP-11a：20，WP-11b：43）、`K-nn`（11）、`P-nn`（17）、`O-nn`（2）、
`PA-nn`（4）以及标签 `06g1-catch-2`（1）——149 行里的 107 行。
旧编号只作为历史写在正文里；条目用新编号称呼它的问题。

### 记录一个新问题

1. 在 `docs/data/issue_ledger.json` 里追加一行：取“所属 / 发现”这一对的
   下一个编号，写简述和当时的状态。
2. 在 `KNOWN_ISSUES.md` 里写条目：以编号开头的标题、状态行，然后是事实
   （看到了什么、测得的根因、做了什么、没有验证什么）。
3. 运行 `tools/audit/issue_ledger.py sync`，再运行 `check`；重建中文镜像
   （`tools/docs/gen_zh_root.py`）并运行 `tools/audit/zh_mirror_check.py`。
4. 之后事实变化时，改该行的状态与依据，改标题，再运行同样的命令。
   旧编号、等级、编号与简述保持不变。
