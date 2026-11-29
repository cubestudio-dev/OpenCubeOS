/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - the 3.0.0-phase release history, one row per git tag.
 *
 * SOURCE OF TRUTH (nothing here is invented):
 *   git tag | grep '^v3\.0\.0-WP'                     - the tag list
 *   git log -1 --date=short --format='%ad' <tag>      - the date
 *   git cat-file -p <tag>  (annotated tags)           - the summary basis
 *   git log -1 --format='%s%n%n%b' <tag> (lightweight) - the summary basis
 *
 * Every `version` below is the tag name with the leading "v" dropped, so a
 * reader can `git show v<version>` and land on the exact commit.  The
 * en/zh sentences paraphrase THAT tag's own annotation / commit message
 * (or, where the tag line is a one-word record, the release-notes file the
 * tag carries); the date is that tag's commit author date.
 *
 * Sorted newest-first.  REGENERATE after adding a release - the count and
 * the CURRENT badge are derived from this array.
 */
window.OC_HISTORY = [
  {
    version: "3.0.0-WP-severe-fix-and-closure",
    date: "2026-11-28",
    en: "Severe fixes and closure: the five field-reported defects closed at root cause (VMware boot crawl, the K-08 uname banner race, the K-09 E2E misdiagnosis, the K-10 OCIRE UEFI single-'!' death, the broken update chain) plus two regressions the battery caught live - and the 3.0.1 version excursion reverted to the frozen 3.0.0 phase line.",
    zh: "严重修复与收口：现场报告的五项严重缺陷全部根因化关闭（VMware 启动龟速、K-08 uname 横幅竞态、K-09 E2E 误诊、K-10 OCIRE UEFI 单字符 '!' 死、update 全链路断裂），另加本包实测新抓的两个回归；并把上一包擅自抬到 3.0.1 的版本号回滚到冻结的 3.0.0 阶段线。"
  },
  {
    version: "3.0.0-WP-boot-stack-vmware-and-nak-rebase",
    date: "2026-11-23",
    en: "Boot stack under VMware: three-version handoff provenance report, the structural fix for VMware's triple fault (QEMU-nanny dependency removed, observability restored), the full NAK naming rebase of the OCRMECL/OCBL chain (pure rename, zero behaviour change), and the strict two-track matrix.",
    zh: "引导栈专项：三版本寄存器与硬件状态移交对比报告、VMware 三重故障的结构性修复（去除 QEMU 保姆依赖、恢复可观测性）、OCRMECL/OCBL 引导链的 NAK 命名全量落地（纯改名，零业务逻辑变更），以及严格测试矩阵双轨验证。"
  },
  {
    version: "3.0.0-WP-runtime-hardening-and-experience-rebase",
    date: "2026-11-21",
    en: "Four-stage infrastructure rebase: the OCRMECL boot stack on both firmware tracks, the i18n/encoding system (MSG_ID resource tables plus the L1 get_text and serial-probe ops), app and front-end fault tolerance, then a full regression release - all four stages green or the package is rejected.",
    zh: "四阶段基建重构：OCRMECL 双固件轨启动栈、i18n 与编码体系（MSG_ID 资源表 + L1 的 get_text / serial-probe 操作）、应用与前端容错，最后全量回归发版——任一阶段失败全包不予验收。"
  },
  {
    version: "3.0.0-WP-tui-input-encoding-hardening",
    date: "2026-11-20",
    en: "TUI input and encoding hardening: five user-reported defects driven to root cause with reproduction evidence (the TUI entry hiding that keeps the eight sub-launchers registered but unlisted, the OCIRE space capture scan-code overrun, and the rest), plus the full three-chain sweep behind them.",
    zh: "TUI 输入与编码加固：五个用户报告的缺陷全部带复现证据根因化（TUI 入口隐藏——八个子启动器保持注册但不列出、OCIRE 空格捕获的扫描码越界等），另加其后的三条链全量清扫。"
  },
  {
    version: "3.0.0-WP08-driver-framework",
    date: "2026-11-18",
    en: "The L0 driver framework: metadata, a device tree, power hooks, hotplug events, failure isolation and a deterministic init order turn \"add a driver by adding a file\" from a naming convention into an enforced engineering standard - right-sized afterwards to fit CI's 4 MB identity-window boundary.",
    zh: "L0 驱动框架：元数据、设备树、电源钩子、热插拔事件、故障隔离与确定性初始化顺序，把“加个文件就加个驱动”从命名约定变成强制的工程标准；随后按 CI 的 4 MB 标识窗边界把池容量调整到位。"
  },
  {
    version: "3.0.0-WP-fix-residual-defects",
    date: "2026-11-18",
    en: "Residual defect sweep: the awk deadlock, the tui-hw page-name fix and the ci-gates rendering fix, with the site data and evidence regenerated for the release.",
    zh: "残余缺陷清扫：awk 死锁、tui-hw 页面名修复与 ci-gates 渲染修复，并同步重新生成发布站点数据与证据。"
  },
  {
    version: "3.0.0-WP-l1apps-merge",
    date: "2026-11-15",
    en: "The merged-app release: 200+ scattered commands gained an intent-based front door through 8 mega-apps (update, disk-tool, net-tool, sound-tool, files, sysdiag, hwinfo, power), and the documentation was rewritten from scratch for the era - including the Chinese mirrors.",
    zh: "合并应用发布：200 多条散落命令通过 8 个 mega-app（update、disk-tool、net-tool、sound-tool、files、sysdiag、hwinfo、power）获得基于意图的统一入口，文档也随新时代从零重写——含全部中文镜像。"
  },
  {
    version: "3.0.0-WP-07-ocire-loop-perfect",
    date: "2026-11-15",
    en: "OCIRE lifecycle closed loop: the recovery disk becomes two independent FAT32 partitions with Ed25519-signed OTA flashing the inactive slot, anti-brick A/B fallback driven by OCBL itself, judged-failure takeover menus, and a new power-suspend L1 op - the recovery disk stays opaque to the running system.",
    zh: "OCIRE 生命周期闭环：恢复盘改为两个独立 FAT32 分区，Ed25519 签名 OTA 刷写非活动槽，由 OCBL 自身驱动的防砖 A/B 回退、判定失败接管菜单，以及新增的 power suspend L1 操作——恢复盘对运行中的系统保持不透明。"
  },
  {
    version: "3.0.0-WP-fix-p2-p3-cleanup",
    date: "2026-11-14",
    en: "P2/P3 cleanup: 25 P2 defects fixed across four batches (syscall/pipe/ELF validation, network stack hardening, persistence and data safety, Chinese UX) with the P1 audit at zero confirmed.",
    zh: "P2/P3 清理：四批共修复 25 个 P2 缺陷（系统调用/管道/ELF 校验、网络栈加固、持久化与数据安全、中文界面），P1 审计确认归零。"
  },
  {
    version: "3.0.0-WP-fix-critical-security",
    date: "2026-11-13",
    en: "Critical security batch: 40 P0/P1 defect fixes across the kernel security fence, network hardening, ush and app safety, boot/recovery gates, docs/website alignment and OCSE installer safety.",
    zh: "关键安全批次：40 个 P0/P1 缺陷修复，覆盖内核安全围栏、网络加固、ush 与应用安全、引导/恢复门禁、文档与站点对齐、OCSE 安装器安全。"
  },
  {
    version: "3.0.0-WP06g3",
    date: "2026-11-05",
    en: "The real-hardware fix batch: disk probing for RAID/RST with serial logs, the serial_encoding utf8|gbk switch, the VMware stack/EBDA guard, OCIRE reachable on every path, editor Chinese UI with IME preedit, OCSE/OCIRE encoding repair and the kernel-window diet.",
    zh: "实机修复批次：RAID/RST 磁盘探测与串口日志、serial_encoding 的 utf8|gbk 切换、VMware 栈/EBDA 防护、OCIRE 在每条路径上可达、编辑器中文界面与 IME 预编辑、OCSE/OCIRE 编码修复、内核窗口瘦身。"
  },
  {
    version: "3.0.0-WP06g2",
    date: "2026-11-05",
    en: "CI fix and site-data repair: the phrase generator became self-contained after the pypinyin import broke the clean CI environment at the delivery push, and a stray brace that had made site-data.js a SyntaxError since WP06g1 was fixed - so the page data layer executed for the first time.",
    zh: "CI 修复与站点数据修复：pypinyin 依赖在交付推送时打挂了干净 CI 环境的 ISO 步骤，短语生成器改为自包含；同时修掉 WP06g1 起一个多余的括号导致 site-data.js 语法错误、页面数据层从未真正执行的问题。"
  },
  {
    version: "3.0.0-WP06g1",
    date: "2026-11-04",
    en: "Banner bump plus the encoding-fix battery: the reproducible pixel proof that a pasted four-hanzi line rendered as twelve 8px Latin-1 blocks, the post-fix verification batteries, and a host-side font-library audit over all 6763 hanzi and 682 symbols.",
    zh: "版本横幅更新，并加入编码修复测试组：可复现的像素证明（粘贴四个汉字被渲染成十二个 8px Latin-1 方块）、修复后验证组，以及覆盖全部 6763 个汉字与 682 个符号的主机侧字体库审计。"
  },
  {
    version: "3.0.0-WP06f",
    date: "2026-11-04",
    en: "The system_fix batch: the OCSE installer flicker, the clipped Chinese glyphs, the VMware menu-countdown CPU shutdown, GUI/OCSECL parity and the standard pointer sprite - plus the ocbl-install 32 KiB image cap that had truncated the installed core.",
    zh: "system_fix 批次：OCSE 安装器闪烁、中文笔画被裁、VMware 菜单倒计时 CPU 关机、GUI 与 OCSECL 等价、标准指针精灵——另修掉 ocbl-install 的 32 KiB 镜像上限曾截断已安装内核的问题。"
  },
  {
    version: "3.0.0-WP-07a",
    date: "2026-11-04",
    en: "Delivery records: the final artifact hashes aligned to the delivery commit after a full clean rebuild, with the s4c failure chain re-verified live on the build-379 images.",
    zh: "交付记录：全量干净重建后把最终产物哈希对齐到交付提交，并在 build-379 镜像上实机重验 s4c 失败链。"
  },
  {
    version: "3.0.0-WP-06c",
    date: "2026-11-03",
    en: "The GUI install wizard: nine steps where every mutation is a real OCSECL command (no simulation), a widget toolkit with a Tab ring and a three-source pointer pump, 88/88 on the w6 battery across English and Chinese journeys - and five kernel bugs the work live-caught.",
    zh: "图形安装向导：九个步骤，每一步改动都是真实的 OCSECL 命令（无模拟），控件工具箱含 Tab 环与三来源指针泵，w6 电池 88/88 覆盖中英两条旅程——并实机抓到五个内核缺陷。"
  },
  {
    version: "3.0.0-WP-04",
    date: "2026-10-29",
    en: "The L1 migration: every command of the v2.2.0 baseline now runs from ring 3 as one command = one app = one folder, while L0 becomes a pure service kernel - version literal 3.0.0-WP04, build 348, byte-identical across two clean builds with BIOS and UEFI gates green.",
    zh: "L1 迁移：v2.2.0 基线的每条命令都以“一条命令 = 一个应用 = 一个目录”的形式跑到 ring 3，L0 成为纯服务内核——版本字面量 3.0.0-WP04、构建 348，两次干净构建字节一致，BIOS 与 UEFI 门禁双绿。"
  },
  {
    version: "3.0.0-WP-01",
    date: "2026-10-26",
    en: "OCIRE core milestone: the independent recovery kernel boots from a standalone ISO and a GRUB dual-boot menu, runs its minimal shell (help/shutdown/reboot), and the OCOS partition isolation is measured - a development milestone on the way to 3.0.0.",
    zh: "OCIRE 核心里程碑：独立恢复内核可从独立 ISO 与 GRUB 双启菜单启动，跑起最小 shell（help/shutdown/reboot），并完成 OCOS 分区隔离测量——通往 3.0.0 的开发里程碑。"
  }
];
