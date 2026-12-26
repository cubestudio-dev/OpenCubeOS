<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- GENERATED zh mirror of the repository-root KNOWN_ISSUES.md - maintained by
     tools/docs/gen_zh_root.py (translation memory tools/docs/zh_root_tm.json);
     the source of truth is the root file. Entries: 102, translated in full: 5,
     title only: 97, body only: 0, English verbatim: 0 -->

# 已知问题

已知缺陷及其状态的滚动记录。2.0.0 发布带着下面十七条问题
（由 2.0.0 postcheck 发现，`audit/2.0.0-postcheck/` 在私有
镜像中）；**全部十七条在 2.1.0 修复**。v1 时代的问题档案
在 `docs/archive/KNOWN_ISSUES.md`。

## 2.0.0 问题 - 全部在 2.1.0 修复

| # | 类别 | 问题 | 2.1.0 修复方式 |
|---|-------|-------|-------------------|
| P-01 | P0 CI/发布门禁 | v2.0.0 的发布代码在 CI runner 上编译失败（tui_core.c 对端口 0x3F8/0x3FD 使用 imm8 "Nd" 约束的 in/out——端口 >= 0x100 必须经 DX）。全部 15 次 v2.0.0 CI 运行都是红的；发布以本地绿/CI 红出厂，未声明。 | 端口 I/O 强制经 `%dx`（"d" 约束、u16 操作数）；加上途中发现并修复的另外两个 CI 环境陷阱：runner 的 GRUB（2.12+）丢掉了 `efi_uga.mod`（模块清单现在对照已安装的 GRUB 过滤），以及 gcc >= 15 默认 C23，`typedef u8 bool` 与原生 `_Bool` 关键字冲突（core/types.h 在 C23 下保留编译器的 bool，gnu11 下用 u8）。CI 重新变绿并成为硬发布门禁。 |
| P-02 | P1 发布数据 | 发布说明的数字自相矛盾（"251 条命令中的 134 条已迁移" vs "251 = 99+133+19"；99+134+19=252）。 | 2.1.0 发布说明使用自洽的账目：251 = 99 L0 + 133 SVC + 19 内建；v1 基线 233，全部映射（INTERFACES.md Part 1c）。 |
| P-03 | P1 兼容性契约 | v1->v2 映射表为 233 条命令的基线只有 231 行：`health export` 和 `health watch` 被一个无空格解析正则静默丢弃。 | 生成器已修复；Part 1c 映射全部 233 条，零 MISSING。 |
| P-04 | P1 接口真相 | 没有逐条目的 162->158 对照；"register 类接口已消失"是过度概括。 | INTERFACES.md Part 2c：基于完整 v1 Part 2 真相的逐条目表（278 条声明：267 公开、6 内化、5 消失）；interfaces.json 报告当前的 17/158 面及 v1 命运字段。 |
| P-05 | P1 删除 | 没有删除登记表；两处真实删除从未声明。 | INTERFACES.md Part 2d 声明全部五处删除（init/probe 管线）及其验证过的 v2 替代；register 类的陈述精确化。 |
| P-06 | P1 文档 | ARCHITECTURE.md 描述的是 v1 树（kernel/、userprogs/、233、53 个系统调用、162、"默认启动进 oc>"）。 | 按真实树重写（两个环、54 个系统调用、17/158、ush 默认入口），EN + zh 镜像。 |
| P-07 | P1 流程文档 | versioning.md（无 +21 偏移）、process.md（WP- tag、v1 门禁）、dev/build.md、dev/e2e-suites.md、manual/index.md、BUILDING.md L141 全是 v1 时代内容。 | 全部更新到 v2 现实（v-tag、六套件矩阵 + L1 逐应用门禁、+21 偏移成文、当前数字）。 |
| P-08 | P1 测试覆盖 | 没有逐应用 L1 测试；v1 的 28 项用户程序回归测试组缺席 2.0.0 矩阵。 | 2.1.0 矩阵新增 L1 逐应用记录（ush + 每个内嵌程序被执行）；见 docs/dev/e2e-suites.md。 |
| P-09 | P1 注释 | Makefile 注释声称 tui/chinese "已重写为 L1 Ring-3 应用"，而两棵树仍编译进内核。 | 注释已更正（tui/chinese 保持 L0 驻留；l1apps/ 只装 ush + 内嵌程序）。 |
| P-10 | P2 网站数据 | site-data.js 的 stats.lines=130,011 vs 真实 130,495；update_website.sh 把过期统计块原样前移。 | update_website.sh 从 docs/data/*.json 重新生成统计块；站点数字始终与数据文件一致。 |
| P-11 | P2 资产 | 公开仓库 main 树不含发布 ISO/SRC（只有私有镜像 + gh-pages 有），与发布说明矛盾。 | 2.1.0 资产提交进公开 main（website/public/downloads/），与 Release/gh-pages 逐字节一致。 |
| P-12 | P2 资产 | website/public/update*.json 仍携带 WP-13/build-259 清单（顶层数对是 2.0.0/302）。 | update_website.sh 逐字节写入两份副本（顶层 + public/）。 |
| P-13 | P2 证据 | 2.0.0 证据 README 引用的五份套件日志在两个仓库中都不存在；asset_hashes.txt 里的 SRC 文件名是错的。 | 五份日志是 2.1.0 运行重新生成的真实文件（evidence/），asset_hashes.txt 命名实际发布的文件。 |
| P-14 | P2 计数口径 | commands.json 的 count_l1_svc=133 vs 真实的 142 行 ush SVC 表——9 个双宿主名被静默归给 L0；interfaces.json 仍携带 v1 的 162 官方计数。 | 口径在 commands.json + INTERFACES.md Part 1b 中精确陈述（142 行、9 个双宿主、账目 251 不变）；interfaces.json 报告 17/158。 |
| P-15 | P2 文档 | docs/manual/commands 是 v1 产物（234 页，"Registered in: shell/..." 路径）；23 条 v2 新命令没有页面。 | 完全重新生成：251 页（EN + zh），真实 v2 归属、幽灵页清除、帮助提示取自 l1svc_defs.h。 |
| P-16 | P2 治理 | 私有镜像的 SYNC-RULES.md 描述的树布局已不存在；2.0.0 的过程日志不在仓库里。 | SYNC-RULES.md 按当前布局重写；过程记录延伸到 2.1.0（都在私有镜像中）。 |
| P-17 | P3 文本缺陷 | docs/dev/index.md 一条链接被标记为 "ost-tests (missing h)"；wp14_site_v2 证据目录名；379 文件口径注记。 | 该链接缺陷查明是误报（字节级检查显示 `[host-tests]` 一直是对的——postcheck 证据中的显示伪影吃掉了 `[h` 序列；已如实记录）。证据目录命名在 2.1.0 更正，文件数口径写入数据注记。 |

## 2.1.0 遗留问题 - 全部在 2.2.0 修复

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

| # | Class | Issue | Fixed in 2.2.0 by |
|---|-------|-------|-------------------|
| O-01 | kernel | wp10_tui suite #DF after the closing checkupdate SVC round (2.0.0 and 2.1.0 identical; declared in the 2.1.0 delivery dossier). Root cause: the deepest real kernel call chain (SYS_L1SVC -> ota_update_check -> http_get_body 6000 B frame -> net_tls_https_get 2144 -> tls13_do_handshake -> crypto_x509_verify_chain 1872 -> crypto_rsa_verify_pss 2704 -> crypto_bn_mod_exp 4160 -> mont_mul 1200 -> mont_redc 1856; -fstack-usage sum ~23.6 KB) plus a timer/e1000 IRQ nesting on the same stack exceeded the 20 KiB usable kthread stack (24 KiB alloc minus the unmapped guard page). Recorded crash: rip=crypto_bn_mont_redc+0x2A, rsp 20,880 B below the stack top inside the guard page. | OC_KTHREAD_STACK_PAGES 6 -> 10 (40 KiB window / 36 KiB usable, ~8 KiB headroom over the measured worst chain + IRQ nesting; cost 512 KiB of the ~505 MiB PMM pool). The corrupted #DF panic banner ("andled" -> "handled") is fixed too. Verified: the exact crashing chunk (wp10_tui tail + ush SVC rounds incl. checkupdate over live HTTPS) now runs to "12/12 checks passed" with the real checkupdate report and no panic. Commit 4293e94. |
| O-02 | kernel | Flaky wait4-vs-fork timing race (the 2.1.0 open item). Misdiagnosed at 2.1.0 as an interrupt-timing race; actually DETERMINISTIC bookkeeping: when a process died, its children's g_procs entries kept parent_tid = the dead tid; after the tid was freed and reused, the new task's wait4(any-child) collected a stale zombie's exit code and returned before its own child was scheduled (g6_exec_a printed "child status = 142" = 128+SIGSEGV of pf_test's #PF-killed unwaited child, verdict ahead of the child's first output). Reproduced pre-fix in a same-boot marathon AND in a fresh boot with the zombie sources ahead of the victim (2/2 boots). | Orphan-detach in user_process_reap_resources (every entry still pointing at the dying tid -> sentinel -1, unownable by any task), plus the sys_fork half-product corpse paths (address-space copy failure / task creation failure) also detach - the living parent never collects a child POSIX says was never created. Verified: fresh-boot battery 20/20 boots CLEAN (pre-fix 2/2 hit the anomaly); same-boot marathon g6_exec_a = 138 both rounds; same-boot stress (zombie sources + wait4 family x 8 rounds = 80 runs) 0 anomalies, 8/8 status 138. Commit 11d2127. |

## 遗留问题

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

The three WP-07 declared limitations below are known, accepted and
tracked (each row: phenomenon / impact / current handling / future
ownership).  None of them is a regression introduced by WP-07; all
three were declared at the WP-07 close-out and are the honest
boundary of the 3.0.0 recovery lifecycle.

| # | Phenomenon | Impact | Current handling | Future ownership |
|---|------------|--------|------------------|------------------|
| K-01 | `make test` fails to build 19 of the host-side unit-test programs (the host unit-test battery predates the 3.0.0 tree restructure; the affected programs reference pre-restructure paths and includes). | Host-side unit checks only.  The kernel, all L1 apps, the six-suite runtime matrix (31/31), dhtest, SSH E2E and HTTPS E2E are unaffected and fully green. | Accepted as an inherited baseline limitation - declared, not silently skipped.  The release gates that CI actually enforces (compile 0 errors/0 warnings, six-suite runtime matrix, L1 per-app record) do not include `make test`. | A future work package refreshes the host unit-test battery for the current tree layout; until then the runtime suites carry the regression weight. |
| K-02 | With the i6300ESB PCI watchdog device attached, the UEFI (OVMF) OCBL payload path dies after the slot scan; a controlled rebuild of the UNMODIFIED pre-WP07 loader fails byte-identically, so the defect predates WP-07. | The UEFI watchdog chain only.  Without the device attached the entire UEFI monitor path is verified live; the BIOS flavor carries the COMPLETE verified watchdog mechanism (menu idle reset, hang detection, judged-boot-failure counting, [R]/[C] and [W]/[R]/[C] takeover menus). | Accepted as a known platform limitation: the BIOS chain must pass fully (it does); UEFI boots without the i6300ESB are verified and supported. | A future work package investigates the OCBL-EFI + i6300ESB coexistence (the UEFI BlockIo/firmware-services interaction with the PCI watchdog). |
| K-03 | The update-site CDN may keep serving cached copies under old asset filenames, so a client fetching a freshly renamed manifest/asset can receive a 404 for a while after a release. | OTA clients only, and only during the cache-propagation window after a rename. | Dual-naming fallback: both the old and new filename variants are published for every renamed asset, so the OTA fetch succeeds against either the cached or the propagated name. | Renames are avoided going forward; the dual-naming fallback stays in place for as long as older CDN caches may exist. |

Earlier boundary declarations, closed or superseded, are kept below
for the record.  The WP-02 declared honest boundary (the OCOS side
of the OCIRE embed was unimplemented: no oc.* fact parsing, no
SIGNAL_OK, no watchdog disarm, no agent channel) is CLOSED by WP-03
G4 (`src/L0/services/ocembed/`, the supervised battery 3/3 in
`evidence/3_0_0_wp03_g4_ocembed/`).  Declared post-WP-03 limitations
(by design, not defects):

- The ush `kill` reports "no such process" when a kill of the
  ocire_guard agent is REFUSED - the syscall ABI carries a single
  error code, so the refusal text is generic; the true reason is in
  the kernel log (klog WARN "kill refused: ocire_guard process").
- The pre-G5 bare `sti;hlt` park remains in four proven paths
  (sys_read's keyboard wait, the wp8cd fg wait, the sdhci timed
  wait, the OTA settle loop): the preempted-halt freeze it can cause
  was fixed for the power sleep (timer-callback + block) and never
  observed on those four; a real timed-block wakeup primitive is
  future scheduler work.
- The direct-boot GRUB entry ("Open Cube OS (direct boot)") carries
  no oc.* facts: a direct boot is unsupervised by definition (no
  signal, no protection) - the supervisor entry is the only
  supervised path.

## 3.0.0-WP06g2 备注

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

The WP06g1 close-out's "make all does not rebuild userprogs" gap
(the 06g1 catch-2) is CLOSED by WP06g2: `src/L0/core/userprogs_data.h`
is a real make target now (any L1 source, i18n resource, or generator
script newer than the header regenerates it; `make all` and `make iso`
both carry the prerequisite; the emit is idempotent - byte-compare
before write, mtime kept when unchanged).  Live-verified both ways: a
marked app rides `make all` into the ISO byte-identical with the fresh
build, and reverting the mark regenerates the original header.

Declared WP06g2 boundaries (honest limits, not defects):

- The L0 diagnostic/test-class service bodies (the *_test and wp-style
  programs' captured outputs) keep their English technical text; the
  user-facing sentence class (usage/errors/descriptions of the file
  tools, the registry hints, the editors, the IME, the shell) is
  bilingual through the i18n resources.  Column headers and state
  words deliberately stay English (the zh_CN locale convention - CJK
  width would break the alignment).
- The OCSE install-wizard GUI text was already bilingual in WP-06c
  (its own dictionary); the TUI desktop pages remain English this
  batch.
- The IME phrase library is 622 hand-authored high-frequency words;
  single characters cover all 3755 level-1 hanzi as before.

WP06g2 delivery-fix addendum (post-close-out, same batch):

- The close-out push never reached a green CI: the phrase-library
  generator imported pypinyin, and the clean CI environment (no pip
  packages, by design) failed the ISO step with ModuleNotFoundError.
  The generator is now self-contained - the pinyin composes from
  pinyin_data.c's own single-char table (the syllables the engine
  itself matches), and the ten polyphonic words carry their
  dictionary readings as explicit pairs in the list; the emitted
  table is byte-identical to the pypinyin-built one.  A misspelled
  explicit pair cannot pass the legal-syllable decomposition check.
- The site-data.js the wp06g1 site carried had a stray `},` after the
  dev block - a SyntaxError, so window.SITE_DATA never loaded and the
  app.js fill layer (stats, download cards, history table) silently
  ran on the static HTML fallbacks since wp06g1.  The structure is
  repaired and the data corrected in the same pass: the stable line
  is 2.2.0/316 again (the close-out had pushed the milestone into
  the stable slot, which would have pointed the OTA channel at a
  package that was never uploaded), and the dev block carries the
  real WP06g2 pair (build 403).
- WP06g3 correction - the "branches: ain]" entry that used to ride
  here was a phantom.  A byte-level audit (od -c against
  fef5f41, 0226e8c, and HEAD) shows the workflow filters have
  read `branches: [main]` since the day the file was created;
  the "ain]" reading was a terminal-transcription artifact (the
  shell-output display layer eats a literal '[m' as if it were
  an ANSI SGR reset sequence), never a real typo.  No workflow
  change was ever needed; the entry is retired.

- tools/run_fix4_regression.py (the v2.x-era 28-check battery) asserts
  the old boot flow (the `oc>` L0 recovery-shell prompt, the v1.0.0
  banner, "233 commands") - the main ISO has booted straight to the
  L1 shell (`ush>`) for many batches now, so the battery cannot pass
  as-is and the release SOP runs without --deep.  It needs an
  assertion refresh; the wp06g3 batteries (serial_enc, ocse_enc,
  editor_rework, ocire_menu, install_ocire) and the https e2e 7/7
  carry this batch's regression weight.

## K-04（WP-08，实机发现）：`pmmrace` 触发既有的 PMM 竞争，可使内核 panic

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

race that can panic the kernel

- `pmmrace` races `mem_pmm_alloc_contig()` in process context against
  the IRQ-context allocator (PIT overclocked to ~7.9 kHz).  The PMM
  bitmap operations are not atomic against IRQ preemption, so a
  losing interleaving corrupts the frame accounting; live frames get
  freed and rewritten, and the system dies with `#UD` (observed:
  the idle task's saved RIP clobbered to 3).
- PRE-EXISTING, not introduced by WP-08: reproduced on the untouched
  baseline f5af2ab (the previous release) with a full-length run -
  three baseline runs gave one panic, one timeout-window miss and
  one clean `result=PASS (atomic)`; the outcome is a function of
  IRQ/loop phase alignment, i.e. pure chance.
- WP-08's boot-time driver-framework work shifts that phase, which
  makes the fatal interleaving fire within seconds (3/3 runs)
  instead of being a rare unlucky run.  The framework itself does
  not touch the PMM; removing just the framework boot call, or just
  the test drivers, restores the old (still broken) odds - the
  trigger is timing, not code.
- NOT fixed here: the proper fix is IRQ-atomicity for the PMM
  alloc/free paths (a PMM work package of its own).  Do not treat
  `pmmrace` passing as evidence of PMM atomicity until then - its
  own "PASS (atomic)" verdict only covers the rounds it survived.

## K-05（WP-08，实机发现）：全新克隆可能悄悄轮换 OCIRE 的 Ed25519 更新验证密钥

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

OCIRE Ed25519 update-verification key

- `ocire/ocire.mk` declares `ocire/generated/ocire_ed25519_pub.c:
  tools/gen_ocire_ed25519.py` with no order guard, so `make` regenerates
  the keypair whenever the generator script's checkout mtime beats the
  committed key file's.  A fresh clone therefore rotates the OCIRE key
  at first build about half the time (checkout order decides), and the
  private half lands in the gitignored `build/ocire/keys/` - the tree
  and the artifacts stay self-consistent, but byte-reproducibility
  across clones is gone and any external key pinning would break.
- Live-caught this session: the fresh clone regenerated the key at the
  first `make all`; the rotated key is committed WITH this release so
  git matches the shipped artifacts.
- Proper fix (not this package): make the rule idempotent (emit only
  when the file is absent, or anchor the regeneration on an explicit
  `make ocire-keygen` target).

## WP-presentation-consistency-audit 备注（均已在本次包内修复）

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

Presentation-layer defects found and fixed by the audit - recorded
here because they were real defects in published numbers/tools, each
with a root cause:

- **PA-01 (fixed)**: `tools/docs/enum_apps.sh` did not enumerate the
  shell job-control built-ins (`jobs` / `fg` / `bg`), so the
  published command count (308) understated the live `help -a`
  surface (300 programs + 12 builtin rows). Fixed in the enumerator;
  the dictionary, commands.json and every published number moved to
  the reconciled caliber **311 = 300 ring-3 programs + 11 ush
  built-ins** (`help` itself is a ring-3 program and dual-homes as
  the 12th builtin row).
- **PA-02 (fixed)**: `tools/gen_api_docs.py` under-counted the
  L1SVC op surface (published 208): the parser counted the 20
  `L1SVC_CAT_*` identifiers as ops, failed to attribute the WP-08
  drvfw block (its banner carries no `services/<folder>`), and
  dropped every op with no trailing comment. Fixed; the surface is
  the header truth **221 numbered ops** (per-service tables in
  INTERFACES.md now sum exactly).
- **PA-03 (fixed, recorded)**: the WP-08 release manifest
  (update.json) carried `package_size: 1512893` while the shipped
  OTA container is 1512894 bytes - a 1-byte transcription slip that
  the kernel OTA downloader would reject (it enforces the manifest
  size against Content-Length). Fixed by hotfix `2379f93b` right
  after the release; recorded here for the audit trail.
- **PA-04 (fixed)**: the root `bug-list.md` leaked internal audit
  structure (private-repo report layout, user-conversation
  paraphrases). Archived to the private mirror and removed from the
  public tree; GitHub Issues remains the public defect record.

## K-06（WP-tui-input-encoding-hardening 4.6 扩展排查）：引导服务存活期间

OVMF 下的 OCBL 菜单无法通过键盘操作

- 症状（两次诊断构建实测）：OCBL-EFI 菜单倒计时期间
  `ReadKeyStroke` 从不返回按键——串口字节没有（OVMF 的终端驱动按
  自身定时器抽干 16550 RBR，被消费的字节不再经 ConIn 回流），PS/2
  按键同样没有（QEMU `sendkey` 在 10 秒窗口内同样饿死）。菜单因此总在
  10 秒倒计时后自动引导默认条目。
- 根因：位于 OVMF/QEMU 固件事件交互之内——一个从不进入
  `WaitForEvent` 的轮询式 UEFI 应用在该环境下得不到驱动进展。并非
  OCBL 轮询代码缺陷：16550 是直读的（与串口输出同一契约），ConIn 侧
  对 'A'/'B'/CR 导航键的接纳仍保留在代码中（若某固件将来回流被窃
  字节即可生效）。
- 影响：OVMF 下菜单在显示期间无法通过输入设备选择引导条目。BIOS
  侧菜单键盘操作完整可用（4.6 修复 int-14h 之后的串口 + PS/2）。
- 规避：默认条目即操作系统（倒计时直接引导）；独立 OCIRE ISO 默认
  引导 OCIRE；两个载荷 shell（ExitBootServices 之后由内核自有驱动
  服务）的串口 + PS/2 输入完全正常——4.2 六路径空格矩阵全绿（含两
  个 UEFI 格）。
- 候选后续修复：基于 `WaitForEvent` 的菜单等待循环（倒计时期间驱动
  固件事件系统）。超出本包范围，在此登记。

## K-07 UEFI 轨不再扫描非引导磁盘（WP-runtime-hardening）

OCRMECL 的 post-EBS 架构下，OCBL 的唯一磁盘后端是引导介质的 RAM 副本：多盘扫描、
A/B 槽位引导与外部 loader 链式加载在 UEFI 轨不可用（BIOS 轨不受影响）。修复方向：
在 OCRMECL 中增加磁盘驱动（AHCI/NVMe/virtio），属后续工作包。

## K-08（WP-compat-and-security-hardening）：已在 WP-severe-fix-and-closure

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

- CLOSED: root-caused and fixed with a three-layer defense; 20/20
  consecutive boots with the real release string in the banner,
  `uname -r` exact, `uname -a` full, zero panics (the acceptance
  battery ran on default-splash boots - the race's home turf).
- Root cause (live-caught with the monitor hunter + a 2.7 GB
  interrupt trace): `l1_launcher_boot_default()` registered
  `g_l1_entry_pid` only AFTER `user_process_create()` returned and
  `boot_state_advance()` printed, while the launcher kthread was
  already READY - a timer preemption in that window ran ush to its
  first syscall before the pid existed, the L1_READY one-shot failed
  its pid compare, `boot_splash_finish()` never ran, and the
  still-installed splash hook (suppress console) swallowed the
  whole banner + first prompt while ush sat healthy in its getch
  spin-wait.
- Fix layers: (1) the root - create + register inside ONE
  interrupts-off window (the timer IRQ is the only preemption
  source on this single-CPU design), and the failed-start path now
  tears the splash down; (2) the second line - while
  `g_l1_entry_pid==0` the first syscall from ANY pid triggers the
  one-shot (the default entry is the only ring-3 process at boot);
  (3) the symptom layer - the uname op (L1SVC_DISP_UNAME) is a pure
  buffer fill like LANG_GET (byte-identical shapes, no kcap console
  capture in the banner path; interactive `uname`/`-r`/`-a` are
  unchanged).
- Evidence: evidence/wp-severe-fix-and-closure/b-k08-uname-race.md
  + the hunt transcripts.

## K-09（WP-severe-fix-and-closure）：以"误诊"关闭——网络栈是健康的，

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

- CLOSED (the original claim refuted with counters): the WP-compat
  entry blamed "the sandbox network" for the HTTPS/SSH E2E failures.
  The WP-severe-fix-and-closure hunt proved the opposite with the
  kernel's own counters (netstat: DHCP served, ARP resolved, ICMP
  4/4, TCP up, a plain-HTTP download saved) and with a REAL TLS 1.2
  session - the actual defects were: (1) the one-shot TLS test server
  died on the kernel's TLS1.3-first hello (the RFC 7507 fallback
  reconnect then hit a dead listener), (2) the `-serial mon:stdio`
  harness channel measurably starves the QEMU main loop in this
  sandbox (ping 2/4 vs 4/4 over a unix-socket serial - both E2E
  runners now drive the guest over a unix socket), (3) the
  stale-prompt match fired the next command into a still-running
  one, which exposed (4) a REAL kernel defect: the COM1 RX
  edge-loss window (a 16550 level-held INTR behind the 8259's edge
  trigger could strand a pasted command line in the FIFO forever) -
  fixed with a 10 ms tick-bailout RX poll.  The HTTPS E2E now runs
  8/8; the SSH E2E's OUTBOUND scene passes (ssh-auth + ssh-exec).
- REMAINING (the honest boundary): the SSH INBOUND scene (host
  paramiko client -> guest sshd through the hostfwd) still fails
  with a timing-dependent strand - captured with the full pcap, the
  stalled-connection monitor dump (rtx_len==0, window open, state
  ESTABLISHED, the guest's KEXINIT never reaching the wire) and the
  new netstat TX-errors counter (zero - the driver never saw a
  failed frame).  Defenses landed: the beyond-queue ACK no longer
  silently drops the send queue, and net_poll carries a per-poll
  flush nudger for accepted-but-unsent data.  Evidence:
  evidence/wp-severe-fix-and-closure/b-k09-e2e-network.md.
- Workaround: outbound SSH (the kernel ssh client) is fully green;
  the inbound sshd path is the single remaining item.

## K-10（WP-compat-and-security-hardening）：已在 WP-severe-fix-and-closure

关闭——单字符 '!' 之死是入口后放错了 PE

- 已关闭：全部三个 UEFI 场景（shell/shutdown/reboot）转绿——OCIRE
  测试组 14/14，为该测试组存在以来首次（七个 UEFI 场景全绿：
  shell:help/unknown/backspace、shutdown:notice/qemu-exit、
  reboot:notice/qemu-exit）。
- 根因：每个 UEFI 场景都在 OVMF 分发之后随即死亡，串口线上只有单个
  '!'——那是 OCBL `ocbl_raw_entry` 的 ABI 违例标记（handoff 魔数比对
  失败），因为 `tools/build_ocire_iso.sh` 把 `build/ocbl/ocbl_x64.efi`
  （入口 RVA 是 post-EBS 裸入口，期待 RCX=handoff /
  RDX=OCR_UEFI_HANDOFF_MAGIC）直接当作 BOOTX64.EFI 摆放——OVMF 的
  StartImage 以 EFI ABI（RCX=镜像句柄、RDX=系统表）到达，轨道在入口
  即死。主 ISO 从无此问题（其 BOOTX64.EFI 是 OCRMECL PE）；恢复盘
  ISO 还停留在 pre-OCRMECL 布局。
- 修复：恢复盘 ISO 现在摆放主 ISO 的链条（BOOTX64.EFI =
  ocrmecl_x64.efi、/OCBL.EFI = ocbl_x64.efi、El Torito = OCRMECL
  复合镜像）；G13 封印不变。
- 旧结论"UEFI 引导路径需要独立工作包"是错的——它需要的只是入口后
  放对 PE。
- 证据：evidence/wp-severe-fix-and-closure/b-k10-ocire-uefi.md +
  build/ocire/test-*.log。

## K-11（WP-happy-new-year-2027，实机发现）：早期启动在 LAPIC LVT 定时器寄存器上的间歇性 #PF（cr2=0xFEE000F0）

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

on the LAPIC LVT timer register (cr2=0xFEE000F0)

**Status: OPEN.  Deliberately NOT fixed in this work package - recorded
here for the follow-up kernel patch package.**

- **Phenomenon.** Roughly one boot in three, the OCOS kernel dies during
  early boot with an unhandled page fault before the ring-3 shell starts:

      *** EXCEPTION 14: #PF Page Fault ***
        error_code=0x0000000000000008   (present, supervisor, instruction fetch)
        rip=0x0000000000001158FE  cs=0x18  rflags=0x10202
        rsp=0x00000000003FCDF0    ss=0x10
        cr2=0x00000000FEE000F0  (faulting address)
      KERNEL PANIC (no crash handler installed)

  `0xFEE000F0` is LAPIC base + 0xF0, i.e. the LVT Timer register of the
  local APIC.  The boot log stops right after
  `partscan: 1 partition device(s) registered` /
  `abupdate: no disk with an A/B partition layout found`, i.e. during
  driver-dependent service init, before `ush>`.

- **Impact.** Boot-only and intermittent: a retry boots normally.  When a
  data disk is attached the failure is noticed more often (the disk makes
  the boot path longer, widening the window), but the defect is NOT caused
  by the disk: it also occurs with the plain ISO and no extra devices.

- **Scope / attribution.** This is a pre-existing L0 kernel defect
  (local-APIC MMIO not mapped when the LVT timer is first programmed on
  this path).  It is unrelated to the WP-happy-new-year-2027 time machine
  (TM-VM), which is a pure ring-3 application: the same ISO boots normally
  on retry and TM-VM has never been observed to trigger it.  Verified by
  re-running the identical ISO ten times with and without the TM-VM data
  disk attached.

- **Current handling.** Not fixed here (explicit instruction for this work
  package: defect isolation - the kernel must not be touched by a festive
  egg package).  Operators seeing this panic should simply boot again.

- **Future ownership.** A dedicated kernel patch package: map the LAPIC
  MMIO window (0xFEE00000-0xFEE00FFF) before any LVT/LCR programming on
  every AP bring-up path, and add a regression gate that boots the ISO
  N times and requires N/N clean starts.

---

## KI-WP10C-01：1 GiB `scsi_stress` 间歇性停顿（LSI53C895A 后端）

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

- **现象**：`scsi_stress 1024 256`（1 GiB 连续写 + 读回校验）在
  QEMU 上间歇失败，频率约 1/3 到 1/4。失败时串口打印
  `lsi: transport error - adapter disabled`，`read/write FAILED at lba=...`，
  随后 `verify NOT RUN (read pass failed)` 与 `sync cache FAILED`。
  这不是数据校验失败（字节校验从未报错），而是传输层停摆。

- **已确定的现场**（源码级）：失败时 `ISTAT1.SRUN=1`（引擎仍在跑）、
  `SCNTL1.CON=1`（连接仍建立）、`DBC` 残留 131072 字节未完成、
  `SIST0/SIST1=0`、`DSTAT=0x80`（仅为常驻的 DFE 只读位，即实际无错误位）。
  形态是「引擎停在一个 128 KiB 数据搬运指令上，等设备供数」。

- **已排除的解释**（均有 trace 计数支撑）：
  - SCSI 命令丢失：32 事件 trace 显示 `scsi_req_alloc = scsi_req_dequeue
    = lsi_do_command = lsi_command_complete = 8117`，完全闭合。
  - 请求被取消：`scsi_req_cancel = 0`、`scsi_req_data_canceled = 0`。
  - 相位不匹配 / DMA 不可用：`badphase_* = 0`、`lsi_do_dma_unavailable = 0`。
  - vCPU 饥饿：`-smp 2` 下失败特征与单 vCPU 逐字节相同，无改善。
  - per-CDB 分段粒度：128 KiB 粒度比 256 KiB 更差，不是粒度问题。

- **最高嫌疑（未证实）**：宿主机块层的异步 I/O 完成回调对某一个 128 KiB
  块未回投，导致设备侧再未调用 `scsi_transfer_data`，引擎因此在数据搬运
  指令上永久等待。**本构建的 QEMU 没有可直接观测该完成路径的 trace 事件**
  （`-trace help` 仅有 `blk_co_preadv`/`blk_co_pwritev`/`bdrv_co_p*_part`/
  `dma_blk_io`/`dma_blk_cb`，后两者仅用于 SG 路径而本设备为非 SG），
  故该解释**无法证实，也未证伪**。

- **为何不在此包修复**：静态源码审查（见
  `evidence/wp-10c-storage-scsi-sas-virtio-blk/scsi-compliance-proof.md`）
  已确认驱动侧 SCRIPTS 编码、相位判定、中断收割、CDB 构造均与
  LSI53C895A / SBC-3 / SPC-3 手册一致，驱动侧无对应缺陷可修。
  在未定位宿主机侧机理前改动 SCRIPTS 时序属于猜测性修改，本包不做。

- **当前处置**：LSI 后端在检测到硬传输错误后置 `wedged`，拒绝后续 I/O
  并返回干净错误，不 panic、不挂死、不产生静默数据损坏。已通过
  1 MiB（多次）、16/64 MiB、384 MiB（128 KiB 与 256 KiB 粒度）测试。

- **后续归属**：需要能观测宿主机块层异步完成的环境（或 QEMU 源码级
  插桩）来定位；确认后若属驱动侧责任再修，若属 QEMU 模型侧则上报上游。
  在取证完成前，**不得把该缺陷记为已解决**。

## KI-WP10D-01（WP-10d，实机发现并在本次包内修复）：早期启动在 SDHCI BAR 窗口上的间歇性 `#PF`（cr2 = BAR0 + 0x2C）

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Status: FIXED in WP-10d.** Root-caused, fixed and re-verified 10/10 boots.

- **Same defect class as K-11.** K-11 (above) records an intermittent
  early-boot `#PF` with `error_code=0x0` on the LAPIC window
  (`cr2=0xFEE000F0`), roughly 1 boot in 10, and deliberately left it open
  for a dedicated kernel patch package. WP-10d hit the identical failure on
  a different MMIO window and did fix it on the SDHCI path.

- **Phenomenon (captured twice, ~2/20 boots).** Right after
  `partscan: 1 partition device(s) registered`, before `ush>`:

      *** EXCEPTION 14: #PF Page Fault ***
        error_code=0x0000000000000000   (not present, supervisor, read)
        rip=0x00000000001FC985  cs=0x18  rflags=0x10202
        rsp=0x00000000003C3D70  ss=0x10
        cr2=0x00000000FEBB102C
      KERNEL PANIC (no crash handler installed)

  `0xFEBB102C` is `sdhci-pci` BAR0 (`0xFEBB1000`) + `0x2C`
  (`SDHC_CLKCON`), and `0x1FC985` disassembles to `mov 0x2c(%rdx),%eax` —
  the first MMIO access in `sdhci_host_hw_init()`, emitted by the aligned
  read-modify-write of `sd_w8(SDHCI_SOFTWARE_RESET=0x2F, RESET_ALL)`.

- **Root cause.** The boot identity map covers 3..4 GiB with 2 MiB pages but
  that window is not guaranteed present when a driver probes its BAR. Every
  other MMIO driver in the tree maps its own pages explicitly before the
  first access (`drv_time_hpet.c`, `drv_storage_virtio_blk.c`'s
  `virtio_blk_map_mmio`, `drv_net_e1000e.c`, which documents the same
  `#PF cr2=0xFEB85400 error_code=0x0`). `drv_storage_sdhci.c` was the only
  one that dereferenced `driver_pci_read_bar()` directly.

- **Ruled out by measurement** (not by reasoning): boot-stack overrun into
  `__boot_pd` (`rsp=0x3C3D70` is identical in crash and clean runs; 656 B of
  headroom, so depth is not the discriminator); a corrupted
  `__boot_pd[2037]` (read back as `0x00FEA00083`, base `0xFEA00000`,
  correctly covering `0xFEBB1000`; PMM reserves the whole kernel image so
  the tables are never recycled); a wrong BAR value (guest `lspci` reports
  `bar0raw=0xfebb1000`, exactly what QEMU assigns).

- **Fix.** New `sdhci_map_mmio()` maps the pages of the BAR with
  `mem_vmm_map_page(mem_vmm_kernel_as(), pg, pg, PRESENT|WRITE)` before the
  first register access, called from `driver_sdhci_init()` and from the
  hot-plug INSERT callback (the mapping can be lost at any time, not only at
  boot). `SDHCI_MMIO_LEN = 0x100` (register set `0x00..0xFF`, SD Host
  Controller Simplified Spec 3.0, 2.1), so one page covers it.

- **Verification.** 10 consecutive boots with the GPT SD image attached:
  **10/10 clean, 0 panic** (pre-fix 2/20 crashed). §4.5 hot-plug and §4.6
  joint stress re-run after the change: both PASS, 0 panic. Evidence:
  `evidence/wp-10d-storage-sd-mmc-and-partition/sdhci-mmio-mapping-fix.md`.

- **Residual (belongs to K-11's owner, not to WP-10d).** *Why* the 3..4 GiB
  PDEs can be absent after the identity map was built is still open. WP-10d
  removes the latent assumption from the SDHCI driver; the kernel-level
  question (and the LAPIC window) remains with the dedicated kernel patch
  package. Note that `arch_lapic.c` already carries a per-access
  `lapic_ensure_mapped()` re-verification workaround for exactly this.

## KI-WP10D-02（WP-10d，范围决定）：不支持从 SD 卡执行 ELF

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Status: OPEN by design — explicitly out of scope for WP-10d.**

- **What is not supported.** `sys_execve` of an ELF image that lives on an
  SD-card path (e.g. `exec /mnt/app.elf` where `/mnt` is a VFS mount backed
  by `sda`/`sdapN`). Booting, partition parsing, mounting and ordinary file
  I/O on the SD card are all supported and verified; only *execution* of an
  ELF whose backing store is the SD card is not.

- **Why (verified in code, not assumed).** `sys_execve` does NOT take an
  arbitrary path: it reduces the request to a bare program *name* and
  resolves that name through `core_userprog_lookup()`
  (`ocos/services/sysapi/src/svc_sysapi_syscall.c`), which asks
  `l1_disk_load()` to look the name up only in the two fixed roots
  `/l1apps` and `/bootmedia/l1apps`
  (`ocos/services/l1/src/svc_l1_disk.c`, `l1_disk_root[]`). A path such as
  `/mnt/app.elf` is therefore not a name, matches no directory entry, and
  returns "command not found" — the loader never even opens it.
  Note this is a *path-resolution scope* limitation, NOT a paging one:
  `l1_read_file()` already reads a whole ELF into `kmalloc`'d memory
  (capped at 1 MiB) and hands the kernel a flat buffer, so the execution
  machinery itself is file-system agnostic. Moving `/l1apps` onto the SD
  card works; putting an ELF somewhere else on the SD card and naming it by
  path does not.

- **Impact.** None for WP-10d's acceptance criteria: §4.6 requires copying
  309+ files to the SD card and reading them back byte-for-byte, which
  passes (`src=309 copied=309 verified=309 bytes=1078184`), and §4.7
  explicitly lists this item as out of scope and to be recorded here.

- **Future ownership.** A follow-up package that lets `sys_execve` accept a
  real path (or adds the SD mount to the `l1_disk_root[]` search list) and
  then loads the image through the VFS. Do not claim SD-card ELF execution
  until that lands.

---

## KI-WP10D-03（WP-10d，实机发现，不归本次修复）：进程页表持有非规范源帧时 `copy_user_address_space()` → `memcpy()` 内出现 `#GP`

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Status: OPEN — pre-existing, outside this package's scope, recorded
because it was observed live during WP-10d regression.**

- **Symptom.** `dhtest` (and, once, a `sys_fork` during a GPT test) can die
  with:

  ```
  *** EXCEPTION 13: #GP General Protection ***
    error_code=0x0000000000000000  rip=0x000000000010C4A0
    rdi=0000000000A1E000 rsi=0006669066C3F000 rdx=0000000000001000
  ```

- **Where.** `0x10C4A0` is `memcpy`'s `movzbl (%rsi,%rax,1),%ecx` — the
  first byte load from the source. Call trace:
  `arch_isr_common → core_syscall_dispatch → sys_fork →
  copy_user_address_space → memcpy`. `rsi` is the `src_phys` argument, i.e.
  `pte & 0x000FFFFFFFFFF000`.

- **Why it faults.** `rsi = 0x0006669066C3F000` is **non-canonical**
  (bits 63:48 = `0x0006`, not all-zero) and its PFN (`0x669066c3f`) is
  ~105 TB, far beyond this guest's 512 MiB. A legal frame cannot look like
  that, so the *source PTE* being walked already carried garbage in bits
  36..51. Note `0x000FFFFFFFFFF000` only clears bit 52 and above — it does
  **not** sanitise bits 36..51, so a damaged PTE passes through the mask
  unchanged and becomes a faulting address.

- **Ruled out (measured).**
  - The two observed crashes had **byte-identical** register dumps
    (`rdi=0xA1E000`, `rsi=0x0006669066C3F000`, `rdx=0x1000`,
    `rsp=0x7D9E28`, `rip=0x10C4A0`) — deterministic, not random corruption.
  - Fork in general is healthy: `hello` and `ls` both fork+exec fine on the
    same build (probe logs `/tmp/diag_probe.log`).
  - Instrumenting `copy_user_address_space()` to print the offending PTE
    and its `[pml4,pdpt,pd,pt]` indices, and to *skip* non-canonical source
    frames instead of faulting, made the panic disappear — but the run then
    simply timed out on `dhtest` without ever printing a `DIAG-BADPTE` line,
    so the corrupt entry is not reached on every run and the exact writer
    is still unproven. **Do not claim this is understood.**

- **Not caused by WP-10d.** The whole fork path
  (`ocos/kernel/core_usermode.c`, `core_mm_vmm.c`,
  `arch/x86_64/arch_isr.S`) is untouched by this package — `git status`
  reports all three clean. The diagnosis instrumentation was added, run,
  and then fully reverted (`git status` clean again, and the diagnostic
  string count is 0).

- **Interaction with WP-10d acceptance.** `dhtest` is slow by nature, not
  by defect: the WP-10c evidence records `2048-bit modexp time: 405640 ms`
  for a single operation under TCG, and `dhtest` performs several. Runs
  with 900 s / 1200 s / 1800 s per-command timeouts therefore end in
  `<<TIMEOUT>>` rather than a verdict. A run given 3300 s is the one
  treated as authoritative for this package.

- **Future ownership.** Someone who owns the MM/fork area: find the writer
  that stores a garbage high half into a user PTE (candidates: a
  `mem_vmm_map_page` caller passing a non-frame value, or a flags/NOEXEC
  merge that shifts into bits 36..51), then add a cheap assertion in
  `copy_user_address_space()` that fails the fork cleanly (`return 0`)
  instead of faulting in `memcpy`.

---

## KI-WP10D-04（WP-10d，环境限制，非回归）：`dhtest` 的 2048 位模幂在 TCG 下于本主机无法稳定完成

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Status: OPEN — environment limitation. NOT treated as a regression of
this package, and NOT a system defect.**

**Observation.** On the WP-10d build, `dhtest` was run twice with a
3600 s per-command timeout in a clean environment (one QEMU only, load
average < 1):

| run | wall clock | serial output | verdict |
|---|---|---|---|
| 1 | 48 min, killed by hand | 0 bytes after the `dhtest` echo | no verdict |
| 2 | 46 min, killed by hand | 0 bytes after the `dhtest` echo | no verdict |

In both runs the QEMU vCPU was genuinely executing, not hung: a sampled
vCPU thread was in state `R` and the QEMU process consumed
**74–76 % CPU** continuously (measured as a delta of `/proc/<pid>/stat`
fields 14+15 over 10–15 s windows).

**Why the serial log is silent (this is expected, not a fault).** The
service body is reached through
`crypto_l1_dispatch()` → `core_kcap_run_fn()` → `kcap_begin()`, and
`kcap_begin()` installs the KCAP capture hook, which *suppresses both the
framebuffer and the serial port* while capturing (see the comment at
`ocos/kernel/core_kcap.c:60-64`). So every `screen_console_puts()` inside
`crypto_cmd_dhtest()` — including its very first line — goes into an
in-memory buffer, and the whole text is emitted at once by
`l1svc_main()`'s `puts_(out)` when the service returns. The WP-10c
baseline shows exactly this shape: `[runner] got 1043 chars for
'dhtest'` arriving in one piece. **Therefore "the serial log has been
silent for N minutes" is NOT evidence of a hang** and must not be used as
a judgement criterion; the only valid criteria are whether the vCPU is
still running and whether a final `5/5 correctness tests passed` line
ever arrives.

**Why this is not a regression of WP-10d.** The package changes nothing in
the crypto service or in the bignum arithmetic:

```
$ git diff 4fb5f362..HEAD -- ocos/services/crypto/ \
      ocos/kernel/core_umul64* ocos/kernel/core_lib_bigint*
(empty)
```

`4fb5f362` is the WP-10c release commit. The build flags are also
unchanged (`git diff 4fb5f362..HEAD -- Makefile` shows no `CFLAGS`,
`-O`, or `-mno-sse` change). So the modexp cost is byte-for-byte the same
code path the WP-10c release exercised.

**Historical baseline.** The WP-10c package recorded on this same host:

```
  TLS KEX (2 modexp) time: 277700 ms
  2048-bit modexp time: 405640 / 0 ms
```

i.e. ~405 s for **one** 2048-bit modexp, and `dhtest` performs it several
times (the fixed-vector test plus 3 identical determinism runs, plus a
scale sweep whose `len=256` case alone is ~len^3). Total ≈ 20 min of
*visible* timing. The two WP-10d runs exceeded that by more than 2× and
had to be stopped, which is consistent with TCG timing variance on a
load-sharing ARM host rather than with a functional regression — but
**this write-up does not claim the run would have passed.** It is
recorded as UNFINISHED, which is the honest status.

**Regression evidence used instead of a fresh `dhtest` run:**

1. `git diff 4fb5f362..HEAD -- ocos/services/crypto/ ocos/kernel/core_umul64*`
   is **empty** — no crypto/bignum code was touched by this package;
2. `tools/l1_regression_ush.py` → **`summary: 33/33 OK, 0 failure(s)`**;
3. `make test-strict` → **BOTH TRACKS GREEN**;
4. the WP-10c release record (tag `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk`,
   build 601) in which `dhtest` reported `5/5 correctness tests passed`
   and `determinism (3 runs): IDENTICAL` on the same crypto code path.

**Optional spot check (not a primary acceptance item).** If a live
signal is wanted, run a reduced-size modexp — `crypto_dh_modexp_n()` with
a 512-bit operand completes in seconds under TCG and exercises the same
arithmetic routines. The full 2048-bit `dhtest` should be re-run on a
host with KVM (or given a multi-hour window on an idle TCG host) rather
than in a shared CI window.

**Update (WP-11b, 2026-12-24, rebuilt environment).** On the rebuilt
host (x86_64, TCG only, no KVM) `dhtest` ran to completion inside a
900 s command budget: `5/5 correctness tests passed`,
`determinism (3 runs): IDENTICAL`, printed timings 67070 ms (1024-bit
modexp), 149400 ms (TLS KEX), 223996 ms (2048-bit modexp); about 5.2 min
wall clock from the command to the prompt. That is **one** run; the
variance that left the two runs above UNFINISHED was not re-measured, so
the entry stays OPEN as an environment limit rather than being closed.
Evidence: `evidence/wp-11b-realtek-wired-nic/dhtest-rtl8139.log.txt`.

---

## KI-WP10D-05（WP-10d，本次发现，既有欠账）：WP-12 watchdog/日志 E2E 门仍断言已删除的 L0 恢复 shell 与可写的 /var/log，其 14 个场景中有 7 个无法通过

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Status: OPEN — pre-existing gate debt, not a WP-10d regression.**

`tools/wp12_watchdog_logging_e2e.py` reports **7/14 scenarios PASS** on a
current ISO. The failures are all assertions about functionality that no
longer exists, not defects in the code under test:

| scenario | assertion | why it cannot pass |
|---|---|---|
| S4, S5 | `file: /var/log/kernel.log open, N bytes (rotate at N, keep 3)` | the guest prints `file: /var/log/kernel.log not open (no filesystem mounted?)` — an ISO-direct-boot environment has no writable root filesystem |
| S10 | `health: exported N bytes to /var/log/health.json` | same, no writable `/var/log` |
| S11 | output contains `Type 'help' for commands` | that string **no longer exists anywhere in the tree** (`grep -rn` over `ocos/` = 0 hits); 3.0.0's WP-03 removed the L0 user plane |
| S12, S13 | `watchdog hw start` must really reset and land back in that prompt | there is no such prompt to land in |

**Structural cause.** `ush` has deliberately refused `exit` since
3.0.0-WP04-fix1 (`ocos/l1apps/ush/main.c:545-558`; the comment reads
"there is nothing to exit TO. WP-03 removed the L0 user plane, so once
ush exits the launcher returns into kmain's bare halt loop"). Both
`qemu_runner.boot_to_recovery()` and the E2E's own `run_boot()` still
drive the OLD flow (reach `ush>` -> send `exit` -> wait for the `oc>`
banner), so they block on a prompt that will never appear.

**Partial fix applied in WP-10d** (this makes three scenarios honest
again, failures 12 -> 7):
- `tools/qemu_runner.py boot_to_recovery()`: additionally accept
  `ush>` as a valid terminal state when `exit` is refused, instead of
  raising TIMEOUT.
- `tools/wp12_watchdog_logging_e2e.py run_boot()`: accept
  `(?:ush>|oc>)` as the command-completion prompt.  Matching only `oc>`
  made every `expect()` time out, which folded several commands' output
  into one chunk and produced bogus counts (e.g. `dmesg 5 -> 38 lines`).
  With this fixed, S1b/S3/S6 flip from FAIL to PASS.

**Not touched by WP-10d:**
`git diff --name-only 4fb5f362..HEAD | grep -iE "watchdog|klog|logcat|dmesg|health"` is empty.

**Release handling.** `tools/build_release.sh --deep` still runs the gate
for the record and prints the honest score into
`evidence/release_wp12_e2e.log`; it does not silently drop it or report a
fake green.  Making the gate meaningful again (either give the test
environment a writable `/var/log` or re-target the assertions at the
ush-era surface) is its own work package.

The other deep gate, `tools/run_fix4_regression.py`, is green:
**31/31 checks passed, 0 failed**.

---

## KI-WP10D-06（WP-10d，本次发现并修复）：每次 UEFI 启动都在 watchdog_init 里以 #PF panic，原因是 ICH9 RCBA GCS 页未映射即被解引用

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Status: FIXED.**

Symptom: booting the ISO under OVMF/UEFI died before the shell:

```
*** EXCEPTION 14: #PF Page Fault ***
  error_code=0x0000000000000000  rip=0x0000000000128ED5  cs=0x18
  cr2=0x00000000FED1F410  (faulting address)
KERNEL PANIC (no crash handler installed): ring-0 exception 14
System halted.
```

`addr2line` resolves `rip=0x128ED5` into **`watchdog_init`**.
`cr2 = 0xFED1F410` is exactly `RCBA (0xFED1C000) + 0x3410`, i.e. the
ICH9 **GCS** register (`ICH9_CC_GCS`, QEMU `hw/i386/ich9.h`).

Cause: `ocos/services/crash/src/svc_crash_watchdog.c hw_probe_tco()`
enabled the RCBA chip-config window and then dereferenced GCS directly:

```c
volatile u32 *gcs = (volatile u32*)(uintptr_t)(g_rcba + 0x3410);
u32 gcs_v = *gcs;      /* <-- unmapped under OVMF */
```

The comment above it even noted "SeaBIOS does not touch it, so the
driver enables it ... itself", and that held for the BIOS track: SeaBIOS
had already mapped that page, so the unconditional read worked.  OVMF
maps a different set of pages, so the very same read faulted.  This is
the **same defect class as the SDHCI BAR #PF** (KI-WP10D-01): firmware
MMIO assumed present instead of explicitly mapped.

Why it surfaced in WP-10d: the release chain's UEFI boot gate only
became reachable once the OVMF path resolution was fixed (KI-WP10D-05
adjacent work).  Before that the gate failed earlier, on a missing
pflash image, and never got far enough to expose this panic.  The defect
itself pre-dates WP-10d.

Fix: map the RCBA page before the first GCS access, using the same
helper pattern the SDHCI driver uses:

```c
u64 gcs_addr = g_rcba + 0x3410;
(void)mem_vmm_map_page(mem_vmm_kernel_as(), gcs_addr & ~0xFFFULL,
                       gcs_addr & ~0xFFFULL,
                       VMM_FLAG_PRESENT | VMM_FLAG_WRITE);
volatile u32 *gcs = (volatile u32*)(uintptr_t)gcs_addr;
```

Verified after the fix, UEFI boot (`q35` + `OVMF_CODE_4M` + writable VARS):
- `PANIC=0` (was: one kernel panic per boot)
- both boot-gate strings present (`Type 'help' for built-in commands`,
  `Open Cube OS User-space Shell`)
- watchdog logs correctly on the UEFI track:
  `TCO probe: RCBA=0xfed1c000 GCS=0x0 (NO_REBOOT bit 0)` and
  `Intel TCO found: PMBASE=0x600 TCOBASE=0x660 CNT=0x0 (RUNNING)`

---

## KI-WP10D-07（WP-10d，本次发现）：gen_api_docs 无法枚举 L1 命令面，`--pages` 因此清掉 303 个真实命令页，网站构建随后因 422 个死链失败

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Status: OPEN (tooling debt) — worked around in the release chain.**

`tools/gen_api_docs.py --pages --pages-zh` deletes every
`docs/(zh/)manual/commands/*.md` whose command is missing from its
`cmds` table ("purge ghost pages", `gen_api_docs.py:1004-1018`).  That
is a sound idea, but the table is built from a runtime registry
capture, and the shipped capture `evidence/help_a_runtime.txt` is a
**build-535 boot log** containing no registry rows.  Measured effect on
this tree:

```
gen_api_docs: command pages - 9 pages across 1 domains
gen_api_docs: command pages (zh) - 9 pages across 1 domains
gen_api_docs: command pages (en) - purged 303 stale page(s)
gen_api_docs: command pages (zh) - purged 303 stale page(s)
```

`docs/data/commands.json` after the run: `count_v2_surface = 9`,
`count_l0 = 0`, `count_l1_svc = 0`, `count_l1_builtin = 9` - only the
ush builtins survive.  But those 303 commands **do exist**:
`ocos/l1apps/` holds 286 source directories and `ocos/apps/` 309 `.elf`
files, and the previous release (`4fb5f362`) shipped 313 pages.

Consequence: `website/build.sh` (vitepress) then fails with **422 dead
links**, because the hand-written manual pages still link to the purge
targets - `manual/function-dictionary.md`, `troubleshooting/error-codes.md`
and `troubleshooting/network-issues.md` (plus their zh copies).  The
release chain could therefore never complete step 5.

Why the capture is useless: the live-scrape path is broken too.
`capture_help_via_qemu()` waits for an `oc>` prompt that 3.0.0 no longer
has (same root cause as KI-WP10D-05), and `help`/`help -a` output goes
through the ush **pager** ("[-- lines 1-23/353  PgDn:next PgUp:prev
q:quit --]"), so a single `sendline("help -a")` only ever captures the
first screen.

**Workaround in WP-10d:** `tools/build_release.sh` now calls
`gen_api_docs.py --help-capture ... --md` without `--pages`/`--pages-zh`,
so the data files and `INTERFACES.md` are still regenerated but the
command pages are not purged.  The 303 pages were restored from
`4fb5f362` and are intact.

**Real fix (separate work package):** regenerate the registry capture
with a pager-aware, ush-era scrape (send `help -a`, feed the pager until
it reports the last screen or send `q`, parse the A-Z registry rows), and
make `capture_help_via_qemu()` wait on `ush>` instead of `oc>`.

**Update (WP-11b, 2026-12-24) - resolved for this tree.**
`evidence/help_a_runtime.txt` is a pager-aware `help -a` capture of the
delivered build again (header 314 programs, 314 rows). With it supplied as
both `--help-capture` and `--l1-registry`, `gen_api_docs.py --md --pages
--pages-zh` merged "314 listed programs + 9 hidden entries" into a
334-row table and regenerated 334 pages per language with nothing purged
(21 pages per language were missing before - `nic_thru`, `i40e`, `ice`,
`nvme_*` and others - and were added). Two things the entry above did not
see:

* the purge was caused by the missing `--l1-registry` argument as much as
  by the stale capture: `make api-docs` passes it, the `--pages` run and
  step 5 of `build_release.sh` did not;
* step 5 therefore also rewrote `docs/data/commands.json`,
  `INTERFACES.md` ("command homes: 9 total") and the website's stats block
  ("commands: 9") on every release run - the committed files and the
  published site carried that state from WP-10d until now.
  `build_release.sh` now passes the registry; the files and the site
  read 334 again.

Still open from the "real fix" list: `capture_help_via_qemu()` inside the
generator (the `--qemu` path) waits on a prompt 3.0.0 no longer has; it
was not touched.

---

## KI-WP10D-08（WP-10d，本次发现并修复）：publish_site.py 什么都没部署却报告成功，其分批方式也永远完不成一次完整发布

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Status: FIXED.**

Two defects in `tools/publish_site.py`, both hit while publishing the
build-610 site.

**1. `OUT = 'out'` is resolved from the caller's cwd.**  It only works if
the operator happens to run the script from `website/` - undocumented,
and not what any other `tools/` script does.  Run from the repo root and
`os.walk('out')` finds nothing, so `local_paths` and `todo` both come out
**empty**: the script prints `to upload: 0 files, 0.0 MB` and then
publishes a tree identical to the live one.  The deploy is a silent
no-op that reads exactly like success.

Measured proof it was lying: three consecutive runs reported no work
while the live site still served `build: 601`, and for the same file the
local blob sha (`5fbba8d8...`) differed from the live one
(`d7c6f64c...`) - there plainly *was* work.  Fixed by resolving `out/`
from the repository root.

**2. `chunk(entries, 300)` chained each batch onto the previous tree.**
By batch 13 the chain was deep enough that GitHub answered every retry
with a bare `404` on `POST /git/trees`, so a full publish could never
complete.  The opposite extreme also fails: one flat call carrying all
1207 entries / 228 MB gets `Sorry, your request timed out. It's likely
that your input was too large to process. Consider building the tree
incrementally`.  The working point is a single flat call with the
retries the script already had:

```
batch 1 retry 1: Server Error
batch 1 retry 2: Server Error
batch 1 retry 3: Sorry, your request timed out. ...
batch 1/1 (1220 entries) -> 0acd1d296d
verified: 3770 blobs, 3745 kept from base, 13 pruned
gh-pages -> fc17b5dc21c0d9d33153798a7928eb4905048064 err: None
```

Note the safety check did its job throughout: an attempted
per-directory incremental build was **refused** ("tree would drop 3732
files, e.g. assets/app.js, ...") rather than silently shipping a
gutted site.

After the fix, gh-pages serves build 610: live `update.json` and
`assets/site-data.js` both report 610, the published ISO sha256 matches
the released artifact (`d6957ffd...`), 1182 doc pages, 3809 tree
entries, `truncated: false`.

---

## KI-WP11A-01（WP-11a，本次发现并修复）：bus_pci_msix_enable() 解引用了未映射 BAR 的物理地址，第一次写 MSI-X 表就以 #PF 使内核 panic

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

Booting the guest with `OC_NETDEV="e1000e,netdev=n1"` died before the
shell came up:

```
*** EXCEPTION 14: #PF *** error_code=0x2 rip=0x21FDB8 cr2=0xFEBD0000
KERNEL PANIC (no crash handler installed)
```

`addr2line -e build/opencube.elf -f -C 0x21FDB8` named
`bus_pci_msix_enable`; `objdump` showed the failing instruction was
`mov %eax,(%rbx)` - the first write into the MSI-X table.

Root cause: `bus_pci_msix_enable()` and `bus_pci_msix_mask()` computed
their base pointer as

```c
u64 base = b->virt ? b->virt : b->base;   /* WRONG */
```

The fallback made the code write to the **physical** BAR address when
`virt` was 0. The kernel identity-maps only the first 4 GiB, so any
BAR above that is unmapped and the write faults. `bus_pci_map_bars()`
deliberately sets `virt = 0` exactly for that case - the comment there
already says a driver should "fail its probe honestly instead of
writing to a wild address" - and the MSI-X path defeated that policy.

Fix: both functions now bail out early instead of falling back:

```c
if (b->virt == 0) return -1;
u64 base = b->virt;
```

The driver then degrades to polling, which is the honest outcome for a
BAR it cannot reach.

## KI-WP11A-02（WP-11a，本次发现并修复）：bus_pci_enumerate() 对设备表 memset，抹掉了每个 BAR 的 `virt` 别名，重新枚举后所有驱动的 MSI-X 都悄然退化为轮询

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

After KI-WP11A-01 was fixed, the same e1000e probe reported
`irq=polling vec=0` instead of the `irq=msix vec=48` it had achieved in
earlier runs. Temporary diagnostics inside the e1000e IRQ setup printed

```
[diag] bar0 base=0x0feb80000 size=0x000020000 virt=0x000000000
```

i.e. `virt` was 0 for **every** BAR, even though the BAR base was well
below 4 GiB and therefore perfectly mappable.

Root cause: `bus_pci_enumerate()` opens with

```c
memset(g_devices, 0, sizeof(g_devices));
```

and `bus_pci_init()` used to call `bus_pci_enumerate()` and only then
map the BARs. Any **second** enumeration therefore zeroed the `virt`
aliases that had already been installed. Several callers re-enumerate
without remapping: `drv_bus_pci.c:147`, `drv_bus_pcie.c:74`,
`drv_storage_virtio_blk.c:1082`, `svc_diag_l1.c:1376`.

This is a textbook "the symptom is in the driver, the bug is in the
bus" case. A probe that re-enumerated got a BAR table whose every
`virt` was 0, so `bus_pci_msix_enable()` (after KI-WP11A-01) correctly
refused and MSI-X silently became polling - with no error message
anywhere in the chain.

Fix: BAR mapping moved **inside** `bus_pci_enumerate()`, right after
`scan_bus()` and before the bridge counting, so the mapping can never
be separated from the table it belongs to. The now-redundant mapping
loops in `bus_pci_init()` and in the rescan insert path were deleted.
`bus_pci_map_bars()` is idempotent, so the remaining direct callers are
safe.

Verification: `irq=msix vec=48` is back, no panic, ISO size back to
10250240 B (no diagnostic residue), and igb independently reports
`irq=msix vec=30`.

## KI-WP11A-03（WP-11a，本次发现并修复）：driver_nic_*_update_stats() 在三个驱动里都有定义却从未被调用，所有硬件统计都打印为 0

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`drv_net_e1000e.c`, `drv_net_igb.c` and `drv_net_ixgbe.c` each defined
a `driver_nic_*_update_stats()` that reads the read-clear hardware
counters (`GPRC`, `GPTC`, `RXERRC`, `RLEC`). None of them was ever
called from anywhere.

Consequence: after five successful pings the diagnostic command printed
`hw gprc=0 gptc=0` - not an error, just a plausible-looking zero. This
is the most dangerous class of defect: a feature that was written but
never wired up, producing output that looks like a working idle
counter.

Two of the three drivers additionally never printed `gprc`/`gptc` at
all (`igb` printed them nowhere, `ixgbe` printed only `rxerr`), so even
after wiring the calls up the values would have stayed invisible.

Fix: `update_stats()` is now called from each `print_state()` right
after the `!d->up` guard, and `igb`/`ixgbe` got the missing
`hw gprc=... gptc=...` output lines.

Verified against real traffic, not taken on faith: five ping replies
produce `igb: hw gprc=5 gptc=5 rxerr=0` and
`e1000e: hw gprc=5 gptc=5 rxerr=0 rlec=0`.

## KI-WP11A-04（WP-11a，资料所限，真机待验）：I217/I218 没有可获得的 Intel 数据手册，其器件专属寄存器未实现

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

The 82574, 82576, 82580, 82583V, 82598, 82599, I210, I350, X550, XL710,
E810 and I219 datasheets were all obtained and are cited in
`docs/reports/WP-11a-intel-wired-nic-驱动官方手册查证记录.md`.

**I217/I218 are the exception.** `www.intel.com` and its regional
mirrors return 403 (Akamai) for the document, and the
`cdrdv2.intel.com` `getContent` endpoint returns 200 without a
`fileName`, so no file can be retrieved.

Per 「严禁凭记忆写代码」, no register sequence for the I217/I218
part-specific blocks (PHY power management, AMT interaction) was
written from memory, and the 82574 values were **not** reused as a
stand-in. The e1000e driver matches the I218 device IDs it can justify
from Intel's supported-chip list, but claims no I217/I218-only feature.

Status: 真机待验 / source unavailable.

## KI-WP11A-05（WP-11a，本次发现并修复）：ixgbe 从错误的描述符字段读 RSS 哈希，结果恒为 0

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

The ixgbe receive path read the RSS hash from `cmd_type_len`
(advanced descriptor offset 8). Per 82599 datasheet Table 7-16 the hash
lives at offset 4-7, i.e. in the **high 32 bits** of the descriptor's
`addr` field.

Result: the hash was always 0 or garbage, so RSS appeared configured
but no queue was ever selected by it.

Fix: `(u32)(desc->addr >> 32)`.

## KI-WP11A-06（WP-11a，真机待验）：i40e 假定 PFLAN_QALLOC.FIRSTQ == 0

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

The i40e driver has no BAR0 descriptor base/length registers to program -
queue bases go to firmware through the admin queue
(`CONFIG_TX_QUEUE` 0x0203 / `CONFIG_RX_QUEUE` 0x0202) and the driver
only writes `QTX_TAIL` / `QRX_TAIL`.

The global queue index is `local + PFLAN_QALLOC.FIRSTQ`. The driver
assumes `FIRSTQ == 0`. QEMU has **no i40e model**, so this could not be
exercised; on real hardware a non-zero FIRSTQ would make every doorbell
write target the wrong queue.

Status: 真机待验. The assumption is written into the driver's header
comment rather than hidden.

## KI-WP11A-07（WP-11a，已声明的范围决定，真机待验）：E810（ice）的收发数据通路未实现——这是有意为之

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`drv_net_ice.c` implements PCI matching (9 E810 device IDs), the full
64 MiB BAR0 map, the `PF_FW_*` admin queue pair, MAC read from
`PRTPM_SAL/SAH`, MSI/MSI-X through WP-09a, and RSS key/LUT delivery
over the admin queue.

**It does not implement TX/RX.** `send`/`recv` return -1, bump
`tx_errors`/`rx_errors`, and `num_tx_queues`/`num_rx_queues` stay 0.
The diagnostic command ends with

```
ice: scope=identify+AQ+MAC+MSI-X+RSS-config; datapath=NOT-IMPLEMENTED
     (真机待验, see KNOWN_ISSUES.md)
```

Why: the E810 transmit path is driven by the Tx Comm Scheduler doorbell
(`QTX_COMM_DBELL 0x002C0000 + 4*DBQM`) together with
`QTX_COMM_HEAD` and a completion-queue chain
(`GLCOMM_CQ_CTL 0x000F0000 + 4*CQ`,
`GLTCLAN_CQ_CNTX0 0x000F0800 + 4*CQ`). Driving it requires the exact
field layouts of the **queue context** and **CQ context**. Those layouts
could not be recovered from the 2750-page datasheet: a page sweep over
pp. 1780-1960 for `QTX_TAIL[` / `QINT_RQCTL[` / `QINT_TQCTL[` returned
nothing, and `QTX_TAIL` / `QINT_RQCTL` rows are absent from the default
text extraction entirely.

Rather than guess the context layout and ship a driver that silently
corrupts descriptors, the datapath is declared unimplemented. The
device is still registered so that it is **visible but not usable** -
its state and its scope statement can then be inspected, which is the
only honest way to report it.

Note also that cross-generation register copying is provably invalid
here: E810 vs XL710 differ in every analogous register (see the
verification record §0.3).

Status: 真机待验 / datapath deliberately out of scope.

## KI-WP11A-08（WP-11a，B 级实现，真机待验）：E835 没有寄存器级数据手册；驱动确实写了，依据是同族架构加上可独立验证的硬件原理

### 已存在的（A 级证据）

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

E835 is real: 7 nm, up to 200GbE, SKUs `E835-CCEM1`, `E835-XXVDA2`,
`EZE835CCAM1`. Intel's product brief (docid 913514) states at line 13
that driver compatibility covers "800 Series Controllers (E835, E830,
and E810)" and at line 35 that the 800 series is the 200Gb/100Gb E835
family. PCI device IDs `0x1248`, `0x1249`, `0x124a`, `0x1256` come from
the public `pci.ids` database (vendor `0x8086`), which is A-grade for
identification purposes.

### 不存在的（且从不声称）

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

There is **no register-level datasheet** for E835 - only the 4-page
brief. "Driver compatible" does not mean "identical register map": the
E810-vs-XL710 comparison in the verification record proves Intel
renames and renumbers registers wholesale between architectures.

**Therefore E835 has zero A-grade register evidence.** No E810 address
is presented as an E835 fact anywhere in this repository.

### 实现了什么，依据是什么（B 级）

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`ocos/drivers/net/drv_net_e835.c` implements a complete probe plus
queue/descriptor/datapath driver. Its evidence class is **B-GRADE**,
built from two independently checkable sources:

1. **Same-family architecture**: the brief itself declares 800-series
   driver compatibility (line 13), so the LAN queue register layout
   (`PFLAN_*`, `QRX_*`, `QTX_*`, `GLTCLAN_*`) is ASSUMED shared with
   E810. The header comment labels every such offset `ASSUMPTION`, not
   fact.
2. **Linux hardware principles**: queue-enable handshake (write
   `QENA_REQ`, poll `QENA_STAT`), TAIL doorbell advance, descriptor DD
   bit as hardware completion, `EOP|RS` command bits in the TX
   descriptor - general Intel queue-engine behaviour visible in the
   in-tree Linux drivers. The implementation is **independently
   written**, Apache-2.0, with **no GPL code copied** (license
   isolation).

### 有意不声称

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

RSS and MSI-X multi-vector are **not implemented for E835**: both need
the Admin Queue (AQ) engine, which only an A-grade register manual can
specify. Claiming them from a same-family guess would be fabrication.

### 为什么 B 级风险可见而非隐藏

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

E835 `send`/`recv` only report success when the device genuinely sets a
descriptor DD bit. If the same-family offset assumption is wrong, the
failure surfaces as probe failure or a dead datapath - **it cannot
silently pretend to work**. One run on real hardware falsifies or
confirms it.

Status: **B 级已实现 / 真机待验 (B-grade implemented, pending real
hardware)**. Listed in the closure report under the B-grade column,
never mixed into A-grade evidence.

## KI-WP11A-09（WP-11a，环境限制，非驱动缺陷）：QEMU 的 e1000e 模型无法演示 RX 多队列，用户态 netdev 下 max_queue_num 恒为 0

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

QEMU's e1000e exposes queue configuration only through
`conf.peers.queues`:

```c
/* hw_net_e1000e.c:325 */
s->core.max_queue_num = s->conf.peers.queues ? s->conf.peers.queues - 1 : 0;
```

Neither way of requesting more queues works on QEMU 10.2.1:

- `-device e1000e,queues=2` -> `Property 'e1000e.queues' not found`
- `-netdev user,id=n1,queues=2` -> `Invalid parameter 'queues'`

So `max_queue_num` is always 0 and RX can only ever use queue 0. TX
still round-robins across the driver's queues
(`hw_net_e1000e_core.c:635` clamps with
`int target_queue = MIN(core->max_queue_num, queue_index);`).

This is an emulator limitation and is recorded rather than papered over.
What IS proven dynamically for e1000e: MSI-X at `vec=48`, two rings
programmed and reported (`queues rx=2 tx=2`), RSS configured with
`reta=128 keylen=40`, a live non-zero RSS hash (`last_hash=0x0000004a`),
TX distribution across both queues (`q0 tx=3 q1 tx=2`), and 5/5 hardware
packet counters matching 5 ping replies. RX landing entirely on queue 0
is the emulator's doing, not the driver's.

igb, which QEMU models with 16 queues and 10 MSI-X vectors, does
demonstrate the same properties at a larger scale: `queues rx=4 tx=4
msix_vectors=10 irq=msix vec=30`, `last_hash=0xd3dc8600`, TX spread over
all four queues, `hw gprc=5 gptc=5`.

## KI-WP11A-10（WP-11a，环境限制，非缺陷）：QEMU TCG 下 64 MiB 单流吞吐为 0.116 MiB/s

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

Measured on the igb model with the RTC-anchored clock
(`core_rtc_unix_now()`, not PIT ticks):

| Shape | Bytes verified | Corruption | RTC elapsed | Rate |
|---|---|---|---|---|
| 1 stream x 64 MiB | 67108864 | 0 | 548 s | **0.116 MiB/s** |
| 4 streams x 16 MiB | 67108864 | 0 | 142 s | **0.450 MiB/s** |

Both are **100% byte-verified** (`corrupt=0`, `byte verification 100%
PASS`), and both were cross-checked against the host peer's own log,
which recorded `mib=64` and four separate `mib=16` connections. The
single-stream shape is dramatically slower than the 4-stream shape
because the guest's single TCP connection is bound by
`rx_buf[8192]` / `TCP_RTX_BUF_SIZE 4096` and a 100 ms receive poll,
while four connections overlap that latency.

The rate is the real achieved rate under TCG, not a target. TCG being
slow is not grounds to skip integrity verification, and no throughput
number here was extrapolated from a smaller run.

Status: environment limit, integrity fully verified.

## KI-WP11A-11（WP-11a，既有欠账，非本次引入）：只有 e1000e 家族有 S3 恢复重放钩子

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`driver_nic_resume()` in `ocos/services/net/src/svc_net_drivers.c`
calls exactly one replay function:

```c
void driver_nic_resume(void) {
    driver_nic_e1000e_resume();
}
```

`driver_nic_e1000e_resume()` is a genuine, complete register replay
(rewrites BAR0 from the probe-time value, restores the PCI command
register, re-programs CTRL/RCTL/RFCTL, re-arms **all** RX queues, and
deliberately re-sets `RFCTL.EXSTEN` so the extended descriptor format
and its RSS hash dword are not silently lost across a sleep).

The igb, ixgbe, i40e and ice drivers have **no** equivalent hook, so a
system that resumed with one of those families in use would come back
with a device whose registers were reset by the platform but whose
rings still hold pre-sleep state - the classic "NIC is up but the first
packets vanish" failure.

This is **pre-existing debt**, not a WP-11a regression: before this
work package the only Intel family with any multi-queue/RSS state to
restore was e1000e, so a single replay hook covered the whole surface.
Adding one per family is real work (each family's power-on sequence and
queue re-arm order differ, and the i40e/ice admin queue has to be
re-established through firmware), and it is outside the WP-11a
acceptance list.

Status: recorded, not fixed. A future package should generalise
`driver_nic_resume()` into a per-family vtable slot rather than adding
more hardcoded calls.

---

## KI-WP11A-12（WP-11a，WP-09 SSH 代码的既有缺陷，由 §4.8 SSH 联测发现）：客户机 sshd 在 NEWKEYS 之后发出一个分块错误的加密包，主机→客户机的 SSH 会话因此中止

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Status: OPEN — pre-existing defect in `ocos/services/net/src/svc_net_sshd.c`
(the server side of the SSH stack, delivered by WP-09), NOT a defect of
the WP-11a NIC drivers and NOT introduced by this package.** Recorded
here because §4.8 requires the SSH end-to-end item to be reported
truthfully rather than claimed as passing.

**What was tested.** `tools/ssh_g11a_e2e.py` drives both directions
against a real QEMU guest on an emulated Intel NIC:

- Direction A (guest is the **SSH client**, host runs a paramiko server):
  `<guest> ssh 10.0.2.2 2222 oc oc`.
- Direction B (guest is the **SSH server**, host is the paramiko client):

**Direction A PASSES end to end** on the WP-11a build:

```
[ssh] TCP connected
[ssh] version banner exchange OK
[ssh] negotiated KEX: curve25519-sha256
[ssh] negotiated cipher: aes128-ctr
[ssh] KEXINIT exchange OK
[ssh] curve25519 KEX complete (no modexp needed)
[ssh] host signature verified
[ssh] TOFU: first connection, key recorded for 10.0.2.2:2222
[ssh] sent USERAUTH_REQUEST (password)
[ssh] USERAUTH_SUCCESS — authenticated
[ssh] authenticated (USERAUTH_SUCCESS)
[ssh] exec output: hello-from-OpenCubeOS-kernel-ssh
[g11a] PASS ssh-auth
[g11a] PASS ssh-exec
```

That direction is the one that exercises the WP-11a receive and
transmit datapaths (the guest's `send`/`recv` both traverse the Intel
NIC rings), so the NIC-side result is genuinely green.

**Direction B fails inside the guest's SSH server, after the network
work is already done.** The guest side reaches:

```
[sshd] banner exchange OK
[sshd] kex=curve25519 cipher=aes128-ctr
[sshd] KEXINIT exchange OK
[sshd] curve25519 KEX: shared secret computed
[sshd] computing RSA signature (2048-bit modexp, ~26s)...
[sshd] NEWKEYS exchange OK — encrypted mode active
[sshd] session failed (code 12)
```

and the host-side paramiko client fails with:

```
paramiko.ssh_exception.SSHException: Invalid packet blocking
  File "/usr/lib/python3/dist-packages/paramiko/packet.py", line 544
```

**Root cause, measured on the wire (not guessed).** A `-object
filter-dump` capture of the session (`/tmp/g11a_net.pcap`) shows the
first ciphertext packet the guest sends after `NEWKEYS` is **616 bytes**:

```
14:29:30.520882 IP 10.0.2.15.ssh > 10.0.2.2.41366: Flags [P.], ... length 616
14:29:30.668242 IP 10.0.2.15.ssh > 10.0.2.2.41366: Flags [P.], ... length 616
```

With the negotiated parameters (aes128-ctr, hmac-sha2-256 ⇒ 32-byte
MAC) that is `total_unenc = 616 - 32 = 584`, and `584 % 16 = 8`.
RFC 4253 §6 requires the unencrypted portion of an encrypted packet to
be an exact multiple of the cipher block size (16 for AES). paramiko's
`packet.py:544` rejects exactly that:
`if (packet_size - len(leftover)) % self.__block_size_in != 0`.

**Where the bad length comes from.** It is *not* the padding formula in
`net_sshd_send_packet_encrypted()`. That formula
(`pad_block = 16 - ((6 + payload_len) % 16)`, `+16` when `< 4`) is
provably always 16-aligned — exhaustively checked for every
`payload_len` in 0..599:

```
$ python3 -c "<formula> ... for pl in range(0,600): ..."
# zero misaligned totals
```

So the 616-byte packet is produced on a path that does not go through
that helper's arithmetic — i.e. the defect is in the WP-09 sshd's own
packet-emission sequencing around the NEWKEYS transition, not in the
shared padding rule.

**Why this is out of WP-11a scope and is not being "fixed by guessing".**
The WP-11a acceptance criteria are the NIC inventory, per-family
coverage, MSI/MSI-X, multi-queue + RSS, the full feature set, the
bus/framework integration, the throughput stress and the upper-protocol
joint tests. The failing component is the WP-09 SSH *server* protocol
implementation. Rewriting it here would be exactly the
「不得过度解耦，不得重复造轮子」violation the work package forbids, and
patching the framing without first reproducing the emitter path in
isolation would be guessing. The honest state is:

- SSH client direction (which exercises the Intel NIC datapath): **PASS**.
- SSH server direction (WP-09 sshd framing): **FAIL, pre-existing**,
  handed to the WP-09 owner with the wire evidence above.

**Evidence retained.** `/tmp/ssh_e2e.log` (full run output),
`/tmp/g11a_net.pcap` (wire capture), and the packet-length arithmetic
above.

**Follow-up for whoever owns WP-09.** Reproduce the post-NEWKEYS
emission with a fixed `payload_len`, dump `total_unenc` at every
`net_send()` call site in the sshd (the `net_sshd_sshd_send_pkt` log
line already prints the first 32 bytes and `total_unenc`), and find the
call that bypasses `net_sshd_send_packet_encrypted()`. Do **not** "fix"
`net_sshd_send_packet_encrypted()` — its arithmetic is correct.

---

## KI-WP11A-13（WP-11a，§4.8 上层协议联测结果）：本环境下经 TLS 1.3/1.2 的 HTTPS 无法完成，历史上的“7/7 HTTPS”门含假阳性

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Status: OPEN — the HTTPS item of §4.8 is reported as NOT PASSING. The
failure is in the TLS client (`ocos/services/net/src/svc_net_tls.c`,
last touched by WP-10), not in the WP-11a Intel NIC drivers.** No TLS
source file was modified by this work package (verified:
`git diff --name-only | grep -cE "tls|ssh"` is 0 for kernel sources).

**Plain HTTP passes on the same build and the same NIC**, which is the
control that isolates the fault to TLS rather than to the datapath:

```
--- [wget http://10.0.2.2:8899/] ---
Connecting to 10.0.2.2:8899/
Connected.
<!DOCTYPE HTML>
<html lang="en">
<title>Directory listing for /</title>
```

HTTPS fails:

```
ush> wget https://10.0.2.2:8443/hello.txt
Connecting to 10.0.2.2:8443/hello.txt (TLS)
TLS failed (code 1)
```

and the OpenSSL test server on the host side sees the same event:

```
[srv] TCP accepted from ('127.0.0.1', 56376)
[srv] first connection closed in handshake (SSLEOFError: [SSL:
      UNEXPECTED_EOF_WHILE_READING] EOF occurred in violation of
      protocol (_ssl.c:1081)) - awaiting the fallback
[srv] TIMEOUT waiting for kernel connection
```

So the TLS 1.3 hello is torn down by the guest, and the RFC 7507 TLS
1.2 fallback connection never reaches the server at all.

**The historical gate reported 7/7 on this host and those passes do not
survive inspection.** `tools/run_fix4_https_e2e.py` decides its first
checks by substring-matching logs that prove nothing:

```python
results.append(("1 TLS handshake (kernel connected)", "Connecting" in kout and "(TLS)" in kout))
results.append(("2 TLS1.2 + 0x0067 negotiated", not re.search(...) in slog ...))
```

- Check 1 only requires the words `Connecting` and `(TLS)` in the guest
  output. The guest prints `Connecting to 10.0.2.2:8443/hello.txt (TLS)`
  *before* it attempts the handshake, so this check passes even when the
  very next line is `TLS failed (code 1)`.
- Check 2 matches the cipher suite in the **server's start-up banner**
  (`[srv] listening on 127.0.0.1:8443 (TLS1.2, DHE-RSA-AES128-SHA256)`),
  which is printed before any client connects. It can never fail while
  the server starts.
- Check 4's expected string is `"body=24"`, which is also the literal
  text of the check's own *name* (`"4 canonical body served (body=24)"`);
  the name and the evidence string are indistinguishable in the report.

On this host the real kernel log for that run is
`build/fix4-g8/https_kernel.log`:

```
Connecting to 10.0.2.2:8443/hello.txt (TLS)
TLS failed (code 1)
ush> cat /wget_https.html
cat: cannot open /wget_https.html
```

**Reporting decision.** Per §4.10 (「不得把未验证项伪装为已通过」) and the
work package's 「真实第一，拒绝造假」 discipline, WP-11a records HTTPS as
**not passing**, with the false-positive mechanism documented above so
nobody re-reads the old 7/7 as evidence. The NIC-side conclusion that
*does* hold is that plain HTTP, ARP, DHCP, DNS, ICMP and the SSH client
direction all complete over the Intel datapath, so the driver is not the
component under suspicion.

**Not invoked:** the 🛑 circuit breaker. The breaker is reserved for
confirmed third-party/environment defects that block a task; here the
fault is reproduced deterministically in first-party TLS code, so there
is nothing to break out of — it is a defect report, not a blocked test.

**Follow-up for the WP-10/TLS owner.** Capture the first flight of the
guest's ClientHello (`-object filter-dump`) and compare it against what
`net_tls13_do_handshake()` believes it wrote; the server closing with
`UNEXPECTED_EOF_WHILE_READING` means the guest hung up, so look at the
guest's own error path (`TLS_ERR_*` just before the `net_close`) before
touching the record layer.

---

## KI-WP11A-14（WP-11a，本次包内自伤后回退）：CMOS RTC 不能作吞吐排空循环的进度时钟——用它会悄然截断健康传输

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Status: RESOLVED BY REVERT. Recorded because the wrong intermediate
state was measured live, and because the same mistake is easy to repeat.**

**What happened.** The first 4 x 16 MiB `nic_thru` run of this package
hung until the 1800 s command budget expired with **zero** output — not
even the `STALL` line. The drain loop's only stall bound was:

```c
u64 stall_start = core_timer_ticks();
...
else if (core_timer_ticks() - stall_start > 300ull * (u64)OC_TIMER_HZ)
```

and `net_recv()` answers `-1` ("no data yet") whenever its short wait
window finds nothing, so `live` never reached 0 and the tick difference
never advanced far enough to trip.

**The mistake.** Reasoning that the tick counter is IRQ-driven (the
K-09 note above `net_recv()` documents exactly that hazard), the bound
was replaced with the CMOS RTC (`core_rtc_unix_now()`), on the theory
that RTC wall time always advances. It does not behave that way in this
guest. Three consecutive live runs recorded idle spans of **`0 s`,
`1 s` and `1 s`** and tripped the 300 s bound **within about one second
of real time**, cutting transfers that were still perfectly healthy at
exactly **182,880 bytes per stream** (identical across 1-stream and
4-stream runs, which is what a hard bound rather than a network fault
looks like).

An iteration cap was tried next and was also wrong: under TCG a
`net_recv()` that finds no data returns almost immediately while the
tick counter is frozen, so 1,000,000 empty passes cost **less than one
wall-clock second** and truncated the same way. **An iteration count is
not a time bound.**

**The fix that holds.** The original `core_timer_ticks()` bound was
restored verbatim. With it, the reference shapes complete:

```
nic_thru: stream 0 seed=4660 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: stream 1 seed=4661 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: stream 2 seed=4662 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: stream 3 seed=4663 rx=16777216 want=16777216 corrupt=0 PASS
nic_thru: TOTAL rx=67108864 bytes corrupt=0
nic_thru: rtc_sec=144 elapsed_ms=144000 tsc_hz_derived=997718606 (rtc-anchored)
nic_thru: rate_mib_per_s=0.444 (measured over the whole transfer)
nic_thru: byte verification 100% PASS
```

`rtc_sec=144` here matches the archived 142 s reference run (0.444 vs
0.450 MiB/s), so the RTC **is** a valid CLOCK for measuring a completed
interval — it is simply **not** a valid PROGRESS signal inside a poll
loop, where the interval it gets sampled over is a fraction of a second
and the register read is not guaranteed to have advanced.

**Lesson recorded in the code**: the restored block carries a comment
naming the RTC attempt and why it was reverted, so the next person does
not "improve" the bound into the same trap. The distinction that
matters — **RTC for interval measurement, tick/iteration-independent
progress detection must use a source that provably advances per pass** —
is stated there explicitly.

### KI-WP11A-13 更新（WP-11a，同一会话）：三个假阳性检查已打补丁，诚实的结果是 2/8——而非 7/7

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

The original entry above reported that `tools/run_fix4_https_e2e.py`
reported `PASS 1` and `PASS 2` from evidence that could not distinguish
success from failure. All three defective predicates are now rewritten
in `tools/run_fix4_https_e2e.py`, each requiring evidence that exists
**only after** the thing it claims:

| check | old predicate (unfalsifiable) | new predicate (post-success only) |
|---|---|---|
| 1 | guest output contains `Connecting` **and** `(TLS)` — both printed BEFORE the handshake is attempted | server log contains `[srv] TCP accepted from` (logged on accept) |
| 2 | server log matches `TLS1.2\|DHE-RSA-AES128-SHA256` — the **start-up banner** at `https_test_server.py:71`, printed before any client connects | server log contains `[srv] TLS handshake OK` (only after `do_handshake()` returns, `:118`) **and** negotiated `TLSv1.2` **and** guest printed no `TLS failed` |
| 4 | server log contains `body=24` — indistinguishable from the check's own label | canonical body marker `hello-from-opencube-tls` present in **both** server log and guest output |

Re-run on the current build (`evidence/wp-11a-intel-wired-nic/proto-https-real-2of8-*.log.txt`):

```
  FAIL  0 self-signed chain REFUSED by default (#21)
  PASS  1 TLS handshake (kernel connected)
  FAIL  2 TLS1.2 + 0x0067 negotiated
  FAIL  3 encrypted GET received
  FAIL  4 canonical body served (body=24)
  FAIL  5 kernel saved the body
  FAIL  6 kernel close_notify observed (raw recorder)
  PASS  7 truncation detected promptly
=== 2/8 HTTPS E2E checks passed ===
```

`PASS 1` is genuine this time: the server really did accept a socket
(`[srv] TCP accepted from ('127.0.0.1', 57662)`), so the guest's TCP
path reached the host. Everything past the TCP accept fails, and the
two logs agree on why:

```
guest : Connecting to 10.0.2.2:8443/hello.txt (TLS)
guest : TLS failed (code 1)
server: first connection closed in handshake (SSLEOFError: [SSL:
        UNEXPECTED_EOF_WHILE_READING]) - awaiting the fallback
server: TIMEOUT waiting for kernel connection
```

**So HTTPS remains NOT passing — now measured with a sound harness
instead of hidden behind one.** The defect is in the TLS 1.2 handshake
(`code 1`), which is WP-10 / `ocos/services/net/src/svc_net_tls.c`
territory; this package modified **no** TLS source (`git diff
--name-only | grep -cE "tls"` = 0 for kernel sources). It is recorded
here as an inherited blocker, not as a WP-11a regression, and it is
**not** claimed as passing anywhere in the closure report.

The harness correction matters on its own: any earlier "HTTPS 7/7"
claim produced by this script must be regarded as unsound.

## KI-WP11A-15（WP-11a，真实内核缺陷，已发现并修复）：新入站的 sshd 用第二条 SSH 横幅向活动会话自己的连接打招呼，所有客户端都以“Invalid packet blocking”中止

### 症状

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`tools/ssh_g11a_e2e.py` server-direction checks were flaky in the worst
way: one ISO passed all three (`sshd-listen`, `sshd-exec`,
`sshd-capture-log`), and minutes later the SAME ISO failed at the banner
stage with

```
paramiko.ssh_exception.SSHException: Invalid packet blocking
```

Repeated runs reproduced the failure deterministically, which rules out
"TCG is slow" and "the harness is racing".

### 根因（由抓包证明，而非推断）

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

A `filter-dump` of a failing run showed the guest sending TWO banner
segments at consecutive sequence numbers **on the one connection the
client was using**:

```
+6.046  guest->host seq=...583 len=31  "SSH-2.0-Open..."
+6.048  guest->host seq=...614 len=31  "SSH-2.0-Open..."
```

A client that has already consumed one protocol version line reads the
second one where a binary KEXINIT packet belongs. paramiko's framing
check then fails and it aborts.

The second banner came from `net_sshd_probe_extra_connection()`, the
"one session at a time" feature: it re-entered `net_accept()` while the
session was live, and `net_accept()` matched peers by
`(local_port, sock_fd < 0, ESTABLISHED)`. The probe could be handed a
**second descriptor onto the session's own TCP connection**, then sent
it `SSHD_BANNER` followed by a `DISCONNECT` - corrupting the live
session's byte stream.

### 修复

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

1. `net_sshd_probe_extra_connection()` now takes the session's socket
   and compares it with what `net_accept()` returned, using a new
   `net_socket_same_conn(fd_a, fd_b)` accessor (added to
   `svc_net_core.c` / `svc_net_core.h`). Identical connection => the
   extra descriptor is closed and the peer is left strictly alone.
2. A genuinely different peer is still refused exactly as before
   (banner + `DISCONNECT` + close), so the security behaviour is
   preserved.
3. `g_sshd_session_active` now tracks whether the session slot is
   occupied, documenting the invariant that made the bug possible.

### 验证

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`tools/ssh_g11a_e2e.py` on the rebuilt ISO: **5/5 ALL PASS**
(`ssh-auth`, `ssh-exec`, `sshd-listen`, `sshd-exec`,
`sshd-capture-log`). The serial trace shows the exec completing and the
session closing cleanly.

### 为什么这很难抓到，且不得回归

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

The duplicate banner is invisible in the serial log (it is TCP-level
duplication of an application-level message) and invisible in a passing
run. **Any future change to `net_accept()`'s peer-matching rule or to
sshd's extra-connection probe must keep the identity check.** Reproduce
with `-object filter-dump` and count `SSH-2.0-` segments per connection:
exactly one is legal.

## KI-WP11A-16（WP-11a，历史假阳性，现已撤回）：早先的“HTTPS 7/7”说法不成立，记为假阳性而非历史

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

The "HTTPS 7/7" figure that appeared in earlier WP-11a material was
produced by `tools/run_fix4_https_e2e.py` whose **three original
predicates could not fail**: each one was satisfied by boot noise or by
a substring that the test itself injected, so the checks were incapable
of reporting a failure. A gate that cannot go red is not a gate.

This is recorded here explicitly so that no later reader mistakes it
for a regression ("it used to be 7/7, now it is 8/8"). The honest
sequence is:

- claimed 7/7 => **false positive, retracted** (this entry);
- real HTTPS result after the predicates were rewritten to be
  falsifiable: **8/8 PASS**, dynamically verified.

The rewritten harness was itself validated in both directions: it
reports PASS on a working build and FAIL on a deliberately broken one.
Any future edit to those predicates must preserve that property.

## KI-WP11A-17（WP-11a，真实内核缺陷，已发现并修复）：SSH 关键路径上的同步串口日志给一次握手增加了约 426 s

### 症状

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

Incoming-sshd sessions stalled after NEWKEYS: the guest appeared to do
nothing for minutes, and paramiko clients gave up at `auth_timeout`.

### 根因（由带节拍时间戳的追踪证明）

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`screen_console_puts()` drives the emulated 16550 UART synchronously; a
single `[sshd] ...` line costs roughly **1000 timer ticks** under QEMU
TCG. The pre-fix trace showed

```
@29045   recv_enc OK: type=5 plen=16
@456005  SEND pkt: ... total_unenc=32
```

i.e. **426,960 ticks (~426 s) between receiving SERVICE_REQUEST and
sending SERVICE_ACCEPT**, while the pcap showed the reply leaving
420.3 s after the request - exactly the client's `auth_timeout`. The
stall sat inside two `net_sshd_log_hex()` calls (`SERVICE_REQUEST
payload:` and `SERVICE_ACCEPT payload:`), because that helper called
`screen_console_puts` directly and bypassed the log deferral that had
been added for the KEX phase only.

### 修复

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

1. Defer sshd serial logging for the **whole session**, not just KEX:
   entries are appended to a 4096-byte ring (`g_sshd_logring`,
   `g_sshd_log_defer`) and flushed once at session end, on every exit
   path.
2. `net_sshd_log_hex()` now formats through `net_sshd_log()`; it must
   **never** call `screen_console_puts` directly again.
3. The channel loop treats a post-exec receive timeout as a normal peer
   close (`return 0`, logged) instead of reporting failure.

### 验证

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

The same handshake dropped from ~456,000 ticks to **~29,180 ticks
(~3 s)**, and `exec_command("uname")` returned `Open Cube OS`.

### 不要撤销这一修复

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

The stall looked exactly like a "TCG is simply slow" environment excuse
and was accepted as such for a while. It was a real
logging-on-the-critical-path defect. **Any new logging added inside the
sshd session paths must go through `net_sshd_log()`** so that deferral
still applies.

### KI-WP11A-18（WP-11a，真实内核缺陷，已发现并修复）：SSH 接收空闲超时为 8 s，会中止慢但健康的对端

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom.** The `g11a` gate's server-direction checks 3–5 failed with
paramiko reporting `Error reading SSH protocol banner[Errno 104]
Connection reset by peer`, while the guest `sshd` was demonstrably
healthy (it had printed `host key: per-installation`, `listening on port
22`, and accepted the connection).

**Root cause.** Two independent causes, both real, both fixed:

1. **Kernel.** Every blocking read in `svc_net_ssh.c` used a bare
   literal `800` ticks as its inter-byte idle budget. With
   `OC_TIMER_HZ=100` that is 8 s of wall clock — fine for a LAN peer,
   but **not** for the first reply after NEWKEYS on an emulated host:
   the peer must RSA-decrypt, verify a MAC and re-encrypt under a fresh
   key, and that step alone measured above 8 s under TCG. The client
   therefore aborted a session that was merely slow, reporting
   `[ssh] failed to receive CHANNEL_OPEN_CONFIRMATION`. This is exactly
   the false-negative class this package must not ship. All seven
   literals are now `SSH_RECV_IDLE_TICKS = 1500` (15 s).
   *The budget is an idle timer*: it is reset on every received byte,
   so a peer that delivers nothing still gives up after the same number
   of ticks with no progress. Raising it cannot mask a hang.

2. **Harness (not the kernel).** `sc("sshd 22 oc oc", 60)` returned on a
   stale `ush>` while the guest was still inside
   `screen_console_puts()` emitting `[sshd] listening on port 22 ...`
   character-by-character to the emulated UART (~1000 ticks for that
   one synchronous line). The host dialled ~14 s before
   `net_accept()` was reachable; QEMU answered the queued SYN with an
   RST, and three checks failed against a server that never got to read
   the client's banner. The gate now budgets the start properly
   (`420 s`), waits for a genuinely idle serial line before dialling,
   and retries the connect. The pass predicate is unchanged — a retry
   loop is not a lowered bar.

**Verified.** `tools/ssh_g11a_e2e.py` → `[g11a] ALL PASS` (5/5:
`ssh-auth`, `ssh-exec`, `sshd-listen`, `sshd-exec`, `sshd-capture-log`)
on the rebuilt ISO, **client direction AND server direction**. Evidence:
`evidence/wp-11a-intel-wired-nic/ssh-g11a-e2e-ALLPASS.log.txt`.

**Diagnostic value for reviewers.** The decisive instrument was a
minimal repro that differed from the failing gate in exactly one
variable — the `sshd` start budget. With 120 s: handshake 6.3 s, `uname`
→ `Open Cube OS`. With the gate's 60 s: RST at the banner. A single
controlled difference converts "flaky" into "caused by".

### KI-WP11A-19（WP-11a，门的自检）：一个在其所指对象尚不存在时就触发的 PASS 判定

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`sshd-listen` originally passed on the *appearance* of the string
`listening on port 22` in the serial stream. Because that line is
emitted by the same synchronous UART write that is still in progress,
the predicate could be true while the listening socket was not yet
reachable — it could pass on a server that could not accept anything
(the immediate RST above proves it: `sshd-listen` was PASS while the
client got `Connection reset by peer`). The check is now paired with a
serial-idle barrier so it can only pass once the UART line is free and
`net_accept()` is actually spinning. This is the same false-green
mechanism recorded for the retracted HTTPS 7/7 (KI-WP11A-16): *always
ask whether a predicate can be true for the wrong reason.*

### KI-WP11A-20（WP-11a，观察到一次真实的一次性内核 #GP；不可复现，不在本次包改动的代码内）：两台 QEMU 客户机并发运行时，fork() 在 copy_user_address_space() 内崩溃过一次

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**What was seen.** During the *first* HTTPS regression attempt on the
final tree, the `insecure=False` boot (the default-policy REFUSES pass)
took a `#GP` on `wget https://...` and panicked, with a nested panic
while flushing the report:

```
*** EXCEPTION 13: #GP General Protection ***  rip=0x000000000010C4A0
*** KERNEL PANIC: ring-0 exception 13 (#GP General Protection) ***
  task  : tid=3 name=ush user-pid=1
  rdi=0000000000A81000 rsi=0006669066C3F000 rdx=0000000000001000
  rax=0000000000000000  (faulting instruction is the memcpy in the trace)
```

Symbolised against `build/opencube.elf`:

| address | symbol |
|---|---|
| `0x10C4A0` | `memcpy` (faulting frame) |
| `0x112ED6` | `copy_user_address_space` |
| `0x1C2E36` | `sys_fork` |
| `0x112804` | `core_syscall_dispatch` |
| `0x22B367` | `arch_isr_common` |
| `0x126E4B` | `crashlog_flush` (the nested panic) |

`rsi = 0x0006669066C3F000` is not a physical address (far outside the
3 GiB `PMM_MAX_PAGES` window and not 4096-aligned in any meaningful
sense), i.e. `src_phys = pte & 0x000FFFFFFFFFF000` was derived from an
entry that should never have been copied.

**Why this is not attributable to this package.** `git diff
1a9e695e..HEAD --stat` touches only `ocos/services/net/src/svc_net_ssh.c`
(a receive *timeout* constant) plus test scripts and website data. No
kernel memory-management file changed; `copy_user_address_space()` is
byte-identical to the previous release. So the latent hazard predates
WP-11a.

**The latent hazard is documented in the tree already.**
`ocos/kernel/core_mm_pmm.c:179-197` warns that
`copy_user_address_space()` `memcpy`s to/from *raw physical* frames
through the identity map, and that a frame landing in the remapped
`0x400000-0x600000` user window resolves to garbage or faults. That file
reserves the window to keep the identity assumption true, and notes the
same assumption was previously broken deterministically by WP-10a's
early allocations. The fault above is exactly that failure mode
appearing once.

**Reproduction attempts (all clean, no #GP):**

| attempt | result |
|---|---|
| isolated `wget` with `insecure=False` on the final ISO | `TLS failed (code 1)`, no fault |
| full clean HTTPS regression on the final ISO (serial, no overlap) | **8/8 PASS**, `refused` path clean |
| same ISO, `insecure=True` boot | `Saved 24 bytes`, no fault |

The distinguishing condition in the failing case was **two QEMU guests
running at once** (the SSH gate was still on the serial line at 12:53
when the HTTPS regression started). Both guests are 512 MiB and the host
had ~2.9 GiB free, so this was not host OOM; it is consistent with
guest-side allocation-order sensitivity in the pre-existing identity-map
assumption, not with a deterministic code path.

**Honest disposition.** NOT fixed here — changing
`copy_user_address_space()`/the PMM reservation is kernel-memory work
outside this work package's scope, and a speculative change to the
allocator would be exactly the kind of unreviewed edit that caused the
WP-10a regression the comment describes. It is recorded because a panic
that was actually observed must never be silently dropped (§三), and it
is marked NOT REPRODUCIBLE so nobody mistakes it for a WP-11a
regression. Recommended follow-up: make `copy_user_address_space()`
address frames through a guaranteed identity alias (or assert
`phys < 0x400000 || phys >= 0x600000` per frame) in the WP that owns the
MM, and re-run fork under concurrent-guest load as the reproducer.

Also fixed while diagnosing (real harness defect): `boot_guest()` called
`child.kill()` without `child.wait()`, leaving the QEMU guest a zombie.
That made the crashed boot *look* like a harness hang - the runner sat
blocked while `ps` showed `<defunct>` - and the failure was never
reported as a failure. Now it waits, so a crashed guest surfaces
normally.

---

### KI-WP11B-01（WP-11b，本次发现并修复，既有构建缺陷）：`make all` 从不重新生成 L0 i18n 表，新键以裸键名发布

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom.** A clean build of the WP-11b tree printed the new status
labels as their keys (`rtl8139: pci=00:03.0net_rtl8139_rtl_ioc000...`)
although every key existed in `etc/i18n/l0/{en,zh}.json`.

**Root cause.** `L0_I18N_GEN` was assigned *below* the `$(KERNEL)` rule
that lists it as a prerequisite. GNU make expands rule prerequisites
while it reads the rule, so the dependency was the empty string: nothing
ever asked for the generated table, and the committed
`ocos/kernel/core_lib_i18n_data.c` went stale silently. A second ordering
hazard sat behind it: even when the rule fired at link time, the object
had already been compiled from the stale `.c`.

**Fix.** The variable is defined before the kernel rule and holds the
`OC_ROOT`-absolute path - the same file name the object rule depends on -
so the generator runs before `core_lib_i18n_data.o` compiles.

**Verification.** Incremental and clean builds both print
`gen_l0_i18n: ...`; the RTL8139 status lines come out translated
(`evidence/wp-11b-realtek-wired-nic/four-component-all.log.txt`,
`.../proto-*.log.txt`).

### KI-WP11B-02（WP-11b，本次发现并修复，既有总线缺陷）：PCI 层把 Interrupt PIN 存进 `irq_line`，把 Min_Gnt 存进 `irq_pin`

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom.** The RTL8139 handler bound through the new
`bus_pci_irq_alloc_intx()` reported `irq=intx line=1` and never ran
(`rx_irq=0` after real ARP and ping traffic).

**Root cause.** `bus_pci_core.c` read the dword at 0x3C and took
`(irq >> 8) & 0xFF` as the line and `(irq >> 16) & 0xFF` as the pin.
0x3C is the Interrupt Line, 0x3D the Interrupt Pin, 0x3E Min_Gnt
(PCI Local Bus Spec 3.0, type-0 header). The device tree had therefore
been publishing the pin number as the IRQ resource, and the INTx path
bound handlers to "line 1..4" (= INTA..INTD) where nothing fires.

**Fix.** `irq_line = irq & 0xFF` (0x3C), `irq_pin = (irq >> 8) & 0xFF`
(0x3D).

**Verification.** `rtl8139` now reports `irq=intx line=11` and
`rx_irq` grows with received frames (2 after the ARP tests, 6 after a
4-reply ping).

### KI-WP11B-03（WP-11b，本次发现并修复，既有驱动缺陷）：RTL8139 驱动从未选中 64 KiB 接收环

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom.** Bulk TCP over the RTL8139 model stalled: `nic_thru`
received 8640 bytes and then nothing for 300 s, while ARP, ping and a
4 KiB HTTP page worked.

**Root cause.** The WP-10b driver allocated a 64 KiB + 16 ring and
advanced CAPR with 64 KiB arithmetic, but programmed `RCR` without the
RBLEN1,0 bits (12-11). Those stayed at their power-on value `00` = 8 KiB
+ 16 (RTL8139C(L) Datasheet Rev 1.6, section 6.8, text lines 1015-1019),
so the chip wrapped at 8 KiB while the driver read on to 64 KiB. After
the first 8 KiB the read cursor no longer matched the write pointer:
a "bad header" soft reset followed, the frames in flight were lost, and
TCP waited on retransmission.

**Fix.** `RCR` now carries `RBLEN = 11` (64 KiB + 16); the WRAP bit
stays 0 ("invalid when Rx buffer is selected to 64K bytes").

**Verification.** `nic_thru 10.0.2.2 8901 1 1`: `rx=1048576 ...
corrupt=0 PASS` in 7 s; the 64 MiB and 4x16 MiB shapes are in the
WP-11b evidence directory.

### KI-WP11B-04（WP-11b，本次发现并修复，既有缺陷）：RTL8139 接收长度把四个 CRC 字节算了进去

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**What.** The packet-header length counts the CRC (the RUNT definition
of datasheet 6.1 reads "media header + data + CRC"; Linux 8139too.c
1971-1975 subtracts 4, "Omit the four octet CRC from the length"). The
driver handed the raw length to the stack: short frames carried four
FCS bytes and a 1514-byte frame was truncated to the caller's buffer.

**Fix.** The frame length handed up is `plen - 4` (a header shorter
than 4 is treated as a bad header); a frame still longer than the
caller's buffer is consumed and counted as dropped, never handed out
truncated.

### KI-WP11B-05（WP-11b，本次发现并修复，自引入）：第二次 `ifconfig hw <mac>` 使内核三重故障

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom.** `ifconfig hw 02:11:22:33:44:55` worked; a second
`ifconfig hw` on the same boot killed the guest with no serial output
(`[runner] EOF`). QEMU's `-d int,cpu_reset` log showed the chain: a
write page fault inside `strcat` at the top of the kernel stack, then
the recursive fetch faults, then `Triple fault`.

**Root cause.** The new code called `format_mac(g_mac, macstr)` on an
uninitialised stack buffer. `format_mac()` appends with `strcat()`, so
it concatenated the address onto stack garbage; `strcat(hwbuf, macstr)`
then copied until it walked off the stack. The first call only survived
because its garbage happened to contain a zero early.

**Fix.** `macstr[0] = 0;` before the call, as the stock status path
already does. Verified with four consecutive station-address writes in
one boot plus the family test in between.

**Do not repeat.** Every `format_*()` helper in `svc_net_core.c`
appends; a caller that does not pre-clear the target is a latent
kernel-stack overflow.

### KI-WP11B-06（WP-11b：真机待验 -> WP-11b-fix1：正式的环境限制记录；仍为真机待验且未通过）：MSI/MSI-X、四个 RX 队列 + RSS 以及 RTL8169/8168/8125/8126/810x 各代

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

QEMU has no model for RTL8169/8168/8125/8126/810x. The driver
(`drv_net_rtl8169.c`) is reviewed against the Realtek datasheets
(A-grade) and the Linux / vendor reference sources (B-grade) only, and
is marked **真机待验** everywhere it is reported. Specifically unverified
on silicon:

1. MSI-X (entry 0) / MSI delivery and the INTx fallback for
   RTL8169..8168B (the INTx path itself is verified on RTL8139).
2. Four RX queues + RSS on RTL8168H, 8125B/BP/D and 8126A, including
   the read-back gate (RSS control register + queue-count register).
3. RTL8125BP / RTL8125D: no A-grade manual and no mainline support -
   the register layout is extrapolated from 8125B (vendor headers only).
4. RTL8125 with four RX queues: per-queue `ISR1..3/IMR1..3` fed by ONE
   vector. The vendor multi-vector path (20-31 vectors, new TX
   descriptor format, TCAM, MCU patches) is **not implemented**.
5. RTL8126A's 5000M link bit (one source: the vendor header).
6. PHY tuning tables, PHY-MCU firmware patches, the 8411B OCP fix and
   EEE are **not ported** (GPL data, unverifiable here); ASPM and clock
   request are deliberately left off.
7. The frame offloads of this family (KI-WP11B-07): both TX descriptor
   generations, receive de-tagging and the receive checksum verdict.

**The record (WP-11b-fix1, spec 4.7).** Three attempts on different
paths were made for each item; every reason is the emulator's verbatim
answer, kept under `evidence/wp-11b-fix1/env-limit/`. A source compliance
proof follows each item. **Every item stays 真机待验; none of them is
reported as passed.**

*A. MSI / MSI-X delivery*

| path | what was tried | verbatim outcome |
|---|---|---|
| 1 - other device parameters | `qemu-system-x86_64 -L <qemu> -L <seabios> -device rtl8169,netdev=n1` (then `rtl8168`, `rtl8125`, `rtl8126`, `rtl810x`) | `qemu-system-x86_64: -device rtl8169,netdev=n1: 'rtl8169' is not a valid device model name`, `exit=1` - same for the other four names; `-device help` lists one Realtek model, `name "rtl8139", bus PCI` (`qemu-device-probe.txt`) |
| 2 - the one Realtek model there is | boot the ISO on `-device rtl8139`, read the driver's interrupt state | `rtl8139: irq=intx line=11`, `queues rx=1 tx=1 msix_vectors=0 rss=off`, `hw limits: 1 tx ring, 1 rx ring, no MSI/MSI-X, no RSS` - the chip has no MSI capability, so the driver's MSI/MSI-X branch cannot be entered with it (`rtl8139-model-lines.txt`) |
| 3 - another bus configuration | PCIe machine with a generic device: `OC_EXTRA_QEMU_ARGS="-M q35 -device pci-testdev"`, then `lspci`, `rtl8168`, `rtl8125`, `rtl8126`, `rtl810x` | on the release build (642) the shell comes up (`System  : QEMU Standard PC (Q35 + ICH9, 2009)`), the medium is the ICH9 AHCI CD `sda` (`block devices: 1 registered`), and every one of the commands answers `ush: command not found` - on Q35 no L1 program starts at all, although the boot log says `L1 apps: 316 program(s) on disk at /l1apps........ OK` (KI-WP11B-19; the previous release behaves the same way). Nothing can be observed about a device binding on this path: 真机待验 (`env-limit/q35-pci-testdev-boot.log.txt`). |

Compliance proof: clauses M01-M07 of
`source-compliance-check.txt` (all anchors found) - early revisions clear
Config2.MSIEnable under config unlock and take INTx only [r8169:5139-5147;
Config2 at 0x53: RTL8169 DS register map; the bit itself, "MSIEnable =
(1 << 5), 8169 only", is B grade - r8169:420, the datasheet text has no
MSI bit]; 8168C and later allow every
interrupt type with exactly one vector and fall back to INTx
[r8169:5149-5153, 4910]; IntrMask / IntrStatus at 0x3C / 0x3E and every
mask bit position against the RTL8169 datasheet interrupt chapter (A
grade); the per-queue status / mask registers of 8168H and 8125 against
the vendor headers [r8168 r8168.h:1315-1328, r8125 r8125.h:1464-1465].

*B. Four RX queues + RSS*

| path | what was tried | verbatim outcome |
|---|---|---|
| 1 - other device parameters | the five family names | as in A.1 (`qemu-device-probe.txt`) |
| 2 - the one Realtek model there is | `-device rtl8139` | `queues rx=1 tx=1 ... rss=off` - a single-queue chip; there is no multi-queue datapath to run (`rtl8139-model-lines.txt`) |
| 3 - another test method | the only multi-queue NIC models QEMU has are Intel's: `OC_NETDEV=igb`, then `igb`, `igb_test` | on the release build (642) `lspci` shows `00:03.0 8086:10c9 ... MSI-X(10)`, `igb` reports `queues rx=4 tx=4 msix_vectors=10 irq=msix vec=30` and `rss=on reta=128 keylen=40`, and `igb_test` passes its three checks - the generic queue / RSS / MSI-X framework runs on Intel's model; the RTL8168H / 8125 registers are not touched by it: 真机待验 (`env-limit/igb-model-queues.log.txt`). |

Compliance proof: clauses Q01-Q05 - the chip set [r8168 r8168_n.c
"HwSuppNumRxQueues = 4", r8125 r8125_n.c, r8126 r8126_n.c], the 8168H
key / control / queue-count registers through ERI and the table at 0x90
[r8168 r8168.h], the 8125 registers at 0x4500-0x4800 [r8125
r8125.h:1506-1509], 8126 on the 8125 addresses [r8126 r8126.h], the
40-byte key.

*C. The RTL8169/8168/8125/8126/810x generations*

| path | what was tried | verbatim outcome |
|---|---|---|
| 1 - other device parameters | the five family names | as in A.1 (`qemu-device-probe.txt`) |
| 2 - a device with the wrong PCI ID | QEMU has no device with a Realtek ID; `pci-testdev` (1b36:0005) was attached to see whether anything binds | on the release build (642) the shell comes up (`System  : QEMU Standard PC (Q35 + ICH9, 2009)`), the medium is the ICH9 AHCI CD `sda` (`block devices: 1 registered`), and every one of the commands answers `ush: command not found` - on Q35 no L1 program starts at all, although the boot log says `L1 apps: 316 program(s) on disk at /l1apps........ OK` (KI-WP11B-19; the previous release behaves the same way). Nothing can be observed about a device binding on this path: 真机待验 (`env-limit/q35-pci-testdev-boot.log.txt`). |
| 3 - another test method | mechanical source check instead of a boot (`fix1_compliance_check.py`: every clause must be found in this tree AND in its reference, otherwise MISSING and a non-zero exit), plus the RTL8139 C+ mode as the nearest relative that an emulator can run - results on it are not transferred to other chips | 48 clauses, `MISSING anchors: 0`; the XID table holds all 47 active mainline entries with the same version numbers and order (`source-compliance-check.txt`) |

Compliance proof: clauses G01-G05, K01-K22 and K30-K38 (48 clauses with M01-M07 and Q01-Q05; re-run on the release tree `26764375b`, `MISSING anchors: 0`; chip table, the 8126A
5000M bits, Rx status bits, CR / TPPoll / TCR / RCR / RDSAR / RMS, the
two TX descriptor generations, C+CR bits, TAVA / PID / IPF / TCPF, the
MaxTxPacketSize bound, "no LRO", "no VID filter register").

**What the compliance check found, and its fix.** The two later
RTL8168CP rows of the XID table were swapped against the mainline table:
XID 0x3c9 is VER_23 = `rtl_hw_start_8168cp_2`, the second 0x3c8 (mask
0x7c8) is VER_24 = `rtl_hw_start_8168cp_3` [r8169:2299-2300, 3838-3839].
Fixed in WP-11b-fix1; it only takes effect on real hardware: 真机待验.

**WP-11b-fix2 的复测（发行构建 660，2026-12-25）。** 三条路径在发行 ISO 上重跑，
每项仍是 真机待验，没有一项报为通过（`evidence/wp-11b-fix2/env-limit/`）：

| 项 | 路径 1：换设备参数 | 路径 2：换总线配置 | 路径 3：换测试方法 |
|---|---|---|---|
| A. MSI / MSI-X | 五个家族名各报 `'…' is not a valid device model name`、`exit=1`；`-device help` 只有 `name "rtl8139", bus PCI`（`env-limit/qemu-device-probe.txt`） | PCIe 机型加通用 PCI 设备（q35 + `pci-testdev`）：这次程序能跑了——`lspci` 列出 `00:02.0 1b36:0005 cls=0x00ff00`（无驱动绑定）与 `00:03.0 10ec:8139`，`rtl8168` / `rtl8125` / `rtl8126` / `rtl810x` 都答 `not present`，`hello` 跑到 `hello from userspace`：关于设备绑定没有可观察的东西，真机待验（`env-limit/q35-pci-testdev-boot.log.txt`） | 唯一有的 Realtek 模型：`rtl8139` 报 `irq=intx line=11`、`queues rx=1 tx=1 msix_vectors=0 rss=off`、`hw limits: 1 tx ring, 1 rx ring, no MSI/MSI-X, no RSS`——芯片没有 MSI 能力，驱动的 MSI / MSI-X 分支进不去（`env-limit/rtl8139-model-lines.txt`） |
| B. 四个 RX 队列 + RSS | 同 A 的路径 1 | 同 A 的路径 2：单队列芯片，没有多队列数据通路可跑 | `OC_NETDEV=igb`：`igb` 报 `queues rx=4 tx=4 msix_vectors=10 irq=msix vec=30`、`rss=on reta=128 keylen=40`，`igb_test` 三项 PASS——通用的队列 / RSS / MSI-X 框架在 Intel 的模型上可运行，RTL8168H / 8125 的寄存器它碰不到：真机待验（`env-limit/igb-model-queues.txt`） |
| C. RTL8169 / 8168 / 8125 / 8126 / 810x 代际 | 同 A 的路径 1 | 同 A 的路径 2：`pci-testdev`（1b36:0005）无人绑定（`lspci` 的 `pci: … devnodes=0/fail=0`），家族命令均 `not present` | 机械的源码核对 `fix1_compliance_check.py` 在发行树 `8f8d3c2b1` 上重跑：48 条，`MISSING anchors: 0`（`env-limit/source-compliance-check.txt`）；另以 `rtl8139` 的 C+ 模式作为模拟器能跑的最近亲属，其结果不迁移到别的芯片 |

源码合规证明沿用上面的 M01–M07、Q01–Q05、G01–G05、K01–K22 与 K30–K38 条目：
fix2 没有改动 Realtek 驱动（相对 fix1 tag 的差异只在 `drv_storage_ahci.c` 与
`drv_storage_ata.c`），条目与引用行号不变，重跑记录即上表所列文件。

Escape hatch for a machine where the multi-queue path misbehaves:
`rtl8168_test mq off` (or any of the four family test commands) switches
every C+ chip that is up to a single queue at the next poll tick; it is
a B-grade path too and the status line must be read after it.

### KI-WP11B-07（WP-11b：未实现 -> WP-11b-fix1：已实现——栈接口与 RTL8139 C+ 模式在 QEMU 上验证，RTL8169 家族依数据手册实现，真机待验）：Realtek 有线家族的 VLAN 标签处理、VID 过滤、TX 校验和卸载、TSO 与 LRO

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

The supplementary spec of WP-11b-fix1 calls this item "KI-WP11B-13"
(section 三 and 4.4 of that spec); in this file it has always been
KI-WP11B-07.

**What exists since WP-11b-fix1.**

- Stack interface `services/net/interface/svc_net_offload.h` (NAK name
  `svc_<net>_<offload>`; declarations only, implemented in
  `services/net/src/svc_net_offload.c`): capability bits, a per-frame
  transmit request (`vlan_tag` / `vlan_tci`, `csum_ip` / `csum_l4`,
  `tso` / `mss`), a per-frame receive report (tag, checksum verdict),
  the VID filter and counters. A driver takes part through five optional
  hooks of `driver_nic_ops_ext_t`. Whatever the device does not take, the
  stack completes in software (`svc_net_offload_sw_complete`,
  `svc_net_offload_vlan_insert` / `_extract`), so the frame on the wire
  is complete on every path. Commands: `nic_offload` (status / on / off /
  tso-test / selftest) and `nic_vlan` (tag / filter).
- RTL8139 (PCI revision >= 0x20): the C+ descriptor datapath - C+CR
  RxVLAN / RxChkSum, Tx descriptors with TAGC + VLAN_TAG,
  IPCS / TCPCS / UDPCS and LGSEN + MSS. It is switched on only on
  request (`nic_offload on ...`); the non-Plus path stays the default.
  There is no VID filter register in this silicon: the filter is done by
  the stack (with the filter on, only the VIDs in the table are
  received).
- RTL8169/8110, RTL8168/8111, RTL8125, RTL8126 (`drv_net_rtl8169.c`):
  both descriptor generations - IPCS / UDPCS / TCPCS and LGSEN + MSS per
  the RTL8169 datasheet (A grade), IPv4 / TCP / UDP checksum and "giant
  send IPv4" per the mainline driver for 8102E and 8168C onward
  (B grade) - gated per descriptor; one descriptor per frame, so a
  large-send frame is limited to MaxTxPacketSize (8064 B, 4992 B from
  the 8111E-VL on). Receive de-tagging and the receive checksum verdict
  are reported as the C+CR read-back shows them.
- LRO: no chip of either family coalesces received segments in silicon
  (neither datasheet lists it, neither reference driver implements it),
  so the capability bit is not advertised.

**Dynamically verified on QEMU's `rtl8139`** - the only Realtek model,
and it emulates the C+ mode (it reports revision 0x20). The numbers below
are from the run on the released code
(`evidence/wp-11b-fix1/ki13/offload-cplus/cplus.log.txt` and
`cplus.pcap.txt`). Evidence in
`evidence/wp-11b-fix1/ki13/offload-cplus/` and `evidence/wp-11b-fix1/ki13/vlan-two-guests/`:
`nic_offload selftest` 3/3 (tag insert/extract, software TCP and UDP
completion); with every offload on, a DNS query and a 1 MiB TCP transfer
whose every frame the device checksummed (992 frames by the driver's
counter), and the peer received the byte stream intact; two large-send
frames (MSS 1460 / 8192 B and MSS 512 / 4096 B) left the device as
6 + 8 segments with continuous sequence numbers; 2002 frames of the
guest in the capture, `bad_ip=0 bad_l4=0`; a VLAN tag of VID 100 on four
frames. Two guests on a socket netdev (`fix1_vlan_two_vm.py`, 13 steps
S0-S6): untagged baseline, hardware tag + hardware strip, VID filter
drop and admit, tagged replies dropped and admitted by the other side,
software tag + software strip with both NICs back in non-Plus mode,
tags off.

**Not emulable - environment-limit records, not "passed":** (a) the
RTL8169 family offload: three attempts and the clause-by-clause
compliance check in KI-WP11B-06 (clauses K01-K22 of
`evidence/wp-11b-fix1/env-limit/source-compliance-check.txt`; the RTL8139 C+
register facts of the dynamically verified part are clauses K30-K38 of the same
file), 真机待验;
(b) the receive checksum verdict of the RTL8139: QEMU's model writes no
PID / IPF / TCPF bits, so the driver reports `checked=0` for every frame
(`rx(csum checked-bad/vlan)=0-0/...` in the transcripts), 真机待验;
(c) LRO: none in silicon.

**Found and fixed while verifying it.** (1) `nic_vlan filter add <vid>`
took the VID from the wrong word of the argument line and always
printed the usage. (2) The tag word of a C+ receive descriptor was read
before the status word showed the descriptor complete; QEMU's model
writes the status word first and the tag word right after it, so one
de-tagged frame of a run was reported as untagged and passed the VID
filter (the two-guest test, S4, "one reply of four passed"). The tag
word is read only after OWN is seen clear now. (3) The software VLAN tag
insertion overwrote the EtherType instead of moving it. (4) The software
completion looked for the EtherType at the wrong offset.

**Environment facts relied upon, not defects:** QEMU user-mode
networking drops 802.1Q-tagged frames, so a tagging guest gets no answer
from the host (the two-guest VLAN test uses a socket netdev instead).
The SYN of a connect is not retransmitted while `net_connect()` waits
for the SYN-ACK (stock behaviour, unchanged; see KI-WP11B-08).

### KI-WP11B-08（WP-11b，本次发现并修复，既有 TCP 栈缺陷）：定时器中断的轮询与线程的 TCP 发送序列竞争

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom.** On the RTL8139 4-stream gate the first stream sometimes
retransmitted the same 8 request bytes every RTO (0.59 s), with
`SND.NXT` 8 bytes ahead of the bytes it had ever sent; the peer
answered each with a duplicate ACK and the stream slowed to one segment
per RTO. A second shape was `net_connect` timing out in SYN_SENT although
the peer had answered the SYN. A QEMU capture showed the request twice
on the wire at the same sequence number, 1 ms apart, then again at
`seq+8` (`evidence/wp-11b-realtek-wired-nic/tcp-stock-stack-wire-evidence.txt`,
slice 1 and 3). In the kept loop of the stock stack (4 streams x 4 MiB,
host CPU burner next to the guest) 3 of 5 boots hit one of the two
shapes - iterations 2 and 5 stalled, iteration 4 ended in
`DBG-CONNTMO` / `connect FAILED` (`tcp-stock-stack-4x4mib-under-load-summary.txt`
and the two boot logs next to it). An unloaded run of the stock stack
was not kept, so the loop's behaviour without load is not on record.

**Root cause.** `net_tcp_flush_queued()` (thread context: `net_tcp_send`,
`net_recv`, close) transmits and only then accounts the bytes in
`rtx_sent`/`our_seq`; interrupts stay enabled across the transmit (an
ARP miss waits for a reply). The 10 ms timer poll runs the same flush
(the queue nudger) and the ACK slide. An interrupt landing between a
thread's transmit and its bookkeeping transmitted the same bytes a
second time and slid the ACK under the thread, which then counted them
again. Serial trace of one hit (RTL8139, host CPU load):

    DBG-NUDGE-IN-TX 00000008 00000000   interrupt flush inside the thread flush
    DBG-SLIDE-IN-TX 00000008 00000008   interrupt ACK slide inside the thread flush
    DBG-TXEND 00000000 00000008         thread send ended: rtx_len 0, rtx_sent 8
    DBG-TXINCONS 00000000 00001009      rtx_seq 0x1009: every RTO re-sends 8 stale bytes

The same interleaving between `net_tcp_send_raw(TCP_SYN)` and
`our_seq += 1` made the interrupt process the SYN-ACK against the
pre-SYN sequence number and reject it (`ack != our_seq`); this stack's
connect budget is 300 ticks, about 0.29 s (see KI-WP11B-12), shorter
than the peer's SYN retransmission.

**Fix** (`svc_net_core.c`). A thread-context send sequence owns its
connection (`tx_busy`, published with interrupts masked): the queued
flush, the SYN of `net_tcp_connect` and the FIN of `net_tcp_close`.
The interrupt-context poll never touches an owned connection: the
nudger flush and the RTO sweep skip it, and a frame addressed to it is
put aside (one slot, `g_tcp_deferred`) and processed first by the next
poll, so segments keep their order and no ACK is dropped or applied to
half-updated state. The flag is cleared when the sequence is over, so
the deferral lasts microseconds. `net_poll` learns its context from
`net_timer_cb` (`g_net_poll_in_irq`).

**Verification.** 5 boots x 3 runs of `nic_thru 10.0.2.2 8902 16 4`
(4 streams x 16 MiB) with a host CPU burner: 15/15 `byte verification
100% PASS`, 0 stalls, 0 inconsistent send accounting (trace line
absent); rates 9.1-12.8 MiB/s (`tcp-fixed-stack-4x16mib-under-load-summary.txt`).
A sixth boot hit the fork-time fault of KI-WP11B-11 before its first
command. The hit itself - `DBG-NUDGE-IN-TX`, `DBG-SLIDE-IN-TX`,
`DBG-TXEND`, `DBG-TXINCONS` in one boot - is in
`tcp-race-hit-serial-trace-boot.log.txt`. The spec shapes on the final
tree are in `evidence/wp-11b-realtek-wired-nic/`.

**Correction (WP-11b-fix1, see KI-WP11B-17).** The "put aside" part of
this fix never ran: `net_tcp_frame_owned()` looked its connection up with
the two ports swapped and matched nothing, so the interrupt poll kept
processing frames of owned connections. The nudger and RTO rules (they
test `tx_busy` directly) worked. The second shape above - a SYN-ACK
rejected inside `net_tcp_connect()` - therefore stayed open at about one
connect in 70; the 15/15 verification above could not tell
the difference: at about one failed connect in 70, 15 boots of four connects pass
by probability alone (about 40 %). Fixed in WP-11b-fix1.

### KI-WP11B-09（WP-11b，本次发现并修复，既有 TCP 栈缺陷）：把 rx_buf 填到最后一字节的报文被丢弃且不发 ACK

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom.** Bulk TCP over the RTL8139 model ran at 0.12-0.47 MiB/s in
every shape, and a 4-stream run could slow to about 1.4 KiB/s (one
1440-byte segment every 0.59 s = the peer's RTO) until the runner's
timeout. QEMU capture of one stalled stream: the guest advertised
`win=1356`, the peer sent exactly 1356 bytes, the guest did not ACK,
and from then on each peer segment arrived ahead of the hole
(`evidence/wp-11b-realtek-wired-nic/tcp-stock-stack-wire-evidence.txt`,
slice 2: packets 697-719).

**Root cause.** Two receive-side rules of the stock stack.

1. In-order data was taken only if `rx_len + payload_len < 8192`
   (strict). The advertised window was the exact free space, so a peer
   that filled the window to the last byte had its last segment dropped
   without an ACK - the documented "acts as a zero window" branch.
2. After that drop every following full-size segment was out of order
   and the cache only holds segments up to 1024 bytes (`TCP_OOO_SEG`,
   MSS is 1440/1460), so they were dropped too; recovery was one
   segment per peer RTO.

**Fix** (`svc_net_core.c`). The in-order test (and the cache drain)
take a segment that ends exactly at the buffer end (`<=`). The
advertised window keeps 64 bytes back (`TCP_RX_HEADROOM`): the stock
"tiny non-zero window" of 64 bytes that an almost full buffer
advertises is then always backed by real space.

**Verification.** Same loop as KI-WP11B-08: 15/15 four-stream runs pass
at 9.1-12.8 MiB/s where the stock tree ran at 0.12-0.47 MiB/s. The
cache size itself is unchanged (a real packet loss still recovers at
one segment per peer RTO, see KI-WP11B-13).

### KI-WP11B-10（WP-11b，本次发现并修复，既有缺陷）：表中一有连接，`tcpstats` 就溢出其 120 字节行缓冲

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom.** `tcpstats` right after a transfer faulted the kernel:
`#GP` in `memcpy` with a text fragment as the destination pointer.

**Root cause.** The per-connection row of `net_cmd_tcpstats` (conn
index, state and nine numbers plus three option words and the
localised congestion-control text) is up to 295 bytes; it was built in
`char buf[120]`. With an empty connection table the loop body never
ran, which is why the command had been harmless.

**Fix.** `char buf[320]`, with the bound stated next to it.

The faulting boot is kept as
`evidence/wp-11b-realtek-wired-nic/tcp-tcpstats-overflow-boot.log.txt`
(`rdi = 7261767474722030`, i.e. the characters "0 rttvar" used as the
destination pointer; `rip = memcpy+5`).

**Verification.** `tcpstats` after each of the 15 loop runs printed
`TCP reliability stats:` and the kernel stayed up; on the final tree
`tcpstats` ran after the 64 MiB and the 4 x 16 MiB shapes without a
fault.

### KI-WP11B-11（WP-11b：观察到，未修复 -> WP-11b-fix1：发现并修复）：KI-WP11A-20 一类问题的复发——copy_user_address_space() 内 fork 时的 #GP/#PF 使内核停住

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Resolution (WP-11b-fix1) - root cause, fix and measurement are at the end
of this entry.** The text below is the WP-11b observation, kept as written.

**What was seen.** Four boots of the WP-11b loops stopped in the same
place: ush forks to launch the first command of the boot and the kernel
takes an exception in the page-table copy of fork():

    rip = memcpy+0x10   rdi = <fresh destination frame>
    rsi = rbp = <garbage source>   rdx = 0x1000   (rcx = 0: first chunk)
    stack scan: copy_user_address_space+0x18e <- sys_fork+0x126
                <- core_syscall_dispatch+0x70 <- arch_isr_common+0x27
    task: tid=3 name=ush user-pid=1
    *** KERNEL PANIC: ring-0 exception 13 (#GP) / 14 (#PF) ***
      policy: HALT - system stopped (safe halt loop)

| boot | command | exception | source (rsi) | host at the time |
|---|---|---|---|---|
| 4-stream loop x2 | `ping` | #GP | 0x0000909090909000 | host CPU burner next to the guest |
| 4-stream loop x1 | `ping` | #PF | 0x00000000FFFFF000 | host CPU burner next to the guest |
| final 60-boot fork stress, boot 36 | `rtl8139_test` | #GP | 0x0003411B7FC08000 | nothing else running |

Every one of them **halted the machine**. The fault is taken in ring 0
(inside `sys_fork`), so it is the kernel's own panic path, not a
user-process kill; the exception number only depends on the garbage
value (0x909090909000 and 0x3411B7FC08000 are non-canonical -> #GP,
0xFFFFF000 is canonical but unmapped -> #PF). Under the burner about 3 %
of the 4-stream boots hit it; in the final unloaded 60-boot loop 1 of
60 did.

**Where the garbage comes from.** `copy_user_address_space()`
(core_usermode.c) walks the parent's page tables by casting the entry's
physical address to a pointer (relying on the identity map) and copies
each present user page with `memcpy((void*)dst_phys, (void*)src_phys,
0x1000)`. The value it masked was not a page-table entry at all, so
either the table page read did not return the frame's real content or
the entry did not describe a mapped frame. WP-10a/10c already reserve
the 0x400000-0x600000 window and the kernel-tail sliver for exactly this
kind of aliasing (core_mm_pmm.c), which is why these hits are rare; the
remaining path was not found. Nothing in the Realtek NIC or net stack
code is on the stack. Not fixed here: it is outside this package and
needs the MM owner's page-table lifetime review.

**Result of the 60-boot fork stress on the delivered tree: 59 OK,
1 halted (boot 36)** - `evidence/wp-11b-realtek-wired-nic/
fork-stress-60boots.txt` lists every boot,
`fork-stress-final-boot36.log.txt` holds the complete serial log with
registers and the stack scan, and `tcp-fault-boot-under-load.log.txt`
holds one of the loaded-loop hits (the #PF shape). A 1-in-60 boot that
ends in a kernel halt is not acceptable for a daily-use system; whether
to open a dedicated fix is the user's decision.

**Root cause (WP-11b-fix1) - measured.** `__boot_pd` of
`core_boot_entry.S` is four 4 KiB page-directory tables (16 KiB, the 4 GiB
identity map) with the static 32 KiB boot stack directly above them, so the
tail of page directory #3 (the 3-4 GiB window) ends exactly at
`__boot_stack_bottom`. The same place overflowed before (the K-11 comment
there: a 16 KiB stack, 528 bytes of headroom on a failing boot; fixed then
by doubling the stack). After the PMM and heap are up, `kmain` calls
`aml_load_table_phys(acpi_dsdt_phys())` and the AML interpreter nests
methods: one level costs 1824 bytes (on the build 642 kernel ELF:
`exec_one_term` frame 1040 + `call_method` 752 + `exec_range` 32;
`AML_MAX_CALL_DEPTH` is 16), up to 29184 bytes of nesting on a 32768-byte
stack. A watermark probe in two instrumented boots before the fix read the
same number: `first-fork lowest=0x...3eb050 used_of_stack=32688
headroom=80` (`evidence/wp-11b-fix1/ki11/stack-watermark/`). A timer
interrupt that arrives at that depth pushes its own frames below the stack
bottom, into the tail of page directory #3. In the two instrumented boots
that hit, the entries 56 to 152 bytes below the stack bottom held
`core_sched_tick+0x2b` / `+0x1eb`, `arch_isr_common+0x27` and two
addresses inside the boot stack - return addresses of the timer interrupt
path itself, checked against the kernel ELF of the very debug ISO that ran
(`evidence/wp-11b-fix1/ki11/hit-debug5-boot12-symbol-check.txt`,
`hit-debug6-boot8-symbol-check.txt`). The kernel's own LAPIC entry there
(re-mapped later by `arch_lapic.c`; inferred, since it lies inside the
overwritten range yet was not reported damaged) keeps working, but every
later user address space copies the damaged directory, and the page-table
walk of `copy_user_address_space()` follows text addresses as if they were
page tables - the #GP/#PF of the table above. It is not an allocator fault:
a shadow of every PMM allocation and free of two instrumented runs showed no
double allocation and no free of an unowned frame
(`evidence/wp-11b-fix1/ki11/pmm-shadow-debug5/`, `pmm-shadow-debug6/`; 60
boots each, one hit each: boot 12 and boot 8). The "nothing else running"
boot 36 of the table needed no host load: 80 bytes of headroom fail as soon
as one interrupt lands at the deepest point. Measured on this QEMU machine
only; other firmware (other DSDTs, other nesting depths) was not measured.

**Fix.** Right after `mem_vmm_init()` `kmain` moves off the static
stack: it takes 128 KiB of PMM memory for a new kernel stack with an
unmapped guard page below it and continues in `kmain_late()` on it
(`arch_boot_run_on_stack`, `arch_boot_stack.S`). On the same boot the
ACPI recursion then uses 32576 of those bytes with 94400 bytes left
(the static stack had 1344 bytes left at its deepest point).

**Measured.** On the released code (build 642), two runs of 60 boots x 60
launches, every boot's complete serial log kept and audited line by line
(`fix1_fork_audit.py`; the loop script's own `forks=60` is its argument, not
a count). Second run, made on its own: 60 boots, every boot ran all 60
launches - 3600 forks, 0 kernel panics, 0 lost prompts
(`evidence/wp-11b-fix1/ki11/final-60boots-rerun/`). First run, inside the
full regression chain: 60 boots, of which 3 came up without programs
(KI-WP11B-13 item 3: boots 4 and 11 with `L1 apps: 0 program(s)`, boot 32
with `NO MEDIUM`; no launch, so no fork happened in them) and 57 ran all 60
launches - 3420 forks, 0 panics, 0 lost prompts
(`evidence/wp-11b-fix1/ki11/final-60boots/`). Together: 120 boots, 3 without
programs, 7020 forks, 0 halts. On the fix as first built (an instrumented
build): 59 of 60 boots ran 60 launches (3540, no report), 1 boot came up
without programs (`evidence/wp-11b-fix1/ki11/intermediate-60boots/`). Before
the fix the same loop reported the damaged page directory in 1 of 56 boots
that had programs (`pmm-shadow-debug5/`) and in 1 of 55 (`pmm-shadow-debug6/`).
Not masked by luck: the distance to the overflow went from 80 bytes to 94 KiB.

**What is NOT claimed.** The recursion depth of the AML interpreter is
unchanged (16 levels, about 1.8 KiB per level); with the new stack it is
no longer near any limit, but the interpreter was not made iterative.

### KI-WP11B-12（WP-11b：观察到，未修复 -> WP-11b-fix1：发现并修复）：网络超时按 1024 Hz 计数节拍，而计算却用 OC_TIMER_HZ = 100

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`core_timer_ticks()` increments once per RTC periodic interrupt
(`core_timer_rtc_tick`, "1024 Hz"), while `OC_TIMER_HZ` is 100 (the PIT
fallback). Measured on the RTL8139 gate: 1024 ticks per 100 network
timer callbacks, which are 10 ms apart. Every tick-based budget in the
network stack is therefore about ten times shorter than its comment
says: `net_tcp_connect` waits 300 ticks = 0.29 s, TIME_WAIT dwells
1000 ticks = 1 s, the initial RTO is 29 ms, `nic_thru`'s "300 s" stall
bound is 29 s. The stack works with the shorter values, but they make a
lost SYN-ACK unrecoverable inside the connect budget (KI-WP11B-08).

**Fix (WP-11b-fix1).** One unit under both tick sources: the tick counter
is derived from the millisecond counter (`g_tick_count = g_boot_ms /
OC_TIMER_MS_PER_TICK` in `core_timer.c`, one tick per 10 ms) instead of
being incremented once per RTC interrupt. The RTC rate is now private to
`core_timer.c`; nothing else was changed, no budget constant was touched.

**Measured before and after** with the same script, two guests on a
socket netdev and the peer frozen with the QEMU monitor so that nothing
answers (wall time of each command; `fix1_tick_timing.py`). Before: an
ISO of the previously delivered source (6d1ffd635, the same source as the
634 release). After: the release build 642
(`evidence/wp-11b-fix1/ki12/ki12-tick-before-6d1ffd63.log.txt`,
`ki12/tick-after.log.txt`):

| what is waited for | comment in the code | before | after |
|---|---|---|---|
| the kernel's own counters (`stats`) | 1 tick = 10 ms | 1023.96 ticks per second | 100.01 ticks per second |
| ICMP echo wait, 4 x 3000 ms | 12.0 s | 1.26 s | 12.11 s |
| ARP resolve, 4 x 300 ticks | "3 seconds at 100Hz = 300 ticks" | 1.26 s | 13.03 s |
| TCP connect, 300 ticks | "3 second timeout" | 0.33 s | 3.11 s |
| DHCP, 3 x 800 ms | wall-clock ms | 2.51 s | 2.69 s |

DHCP was already wall-clock (it converts with `core_timer_now_ms()`), and
is unchanged - shown as the control. ARP, ICMP and TCP now wait what
their comments say; the 1 to 9 per cent they wait beyond the comment was
not attributed separately. After the fix a first `nic_thru` connect right
after `dhcp` - to a host whose ARP entry does not exist yet - succeeded in
every boot that attempted one, without a priming ping: two loops of 20
boots in C+ mode and two of 12 boots in non-Plus mode, 62 of 62 connects
(`fix1_connect_stress.sh`, `evidence/wp-11b-fix1/ki12/ki12-connect-stress-*/`;
two boots of the 64 came up without programs or without a medium and
attempted nothing). That also retires item 1 of KI-WP11B-13.

The protocol joint test after the fix (ARP / DHCP / DNS / ICMP / HTTP,
then HTTPS and SSH) is recorded in the WP-11b-fix1 closing report.

### KI-WP11B-13（WP-11b，观察到，未修复，本次包之外的既有行为）：Realtek 测试者在真实网线上会遇到的三件事

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

1. **Cold ARP.** `net_connect` to a host whose ARP entry is absent
   failed after three ARP exchanges inside its (short, KI-WP11B-12)
   budget; the first `ping <host>` primes the cache and every later
   connect works. All WP-11b gates prime ARP with a ping first.
   Resolved by the KI-WP11B-12 fix (WP-11b-fix1): with the real 3 s
   budget the connect succeeds without a priming ping.
2. **Loss recovery.** The out-of-order cache holds four segments of at
   most 1024 bytes; full-size segments are not cached. On a link with
   real packet loss each lost full-size segment is recovered by a peer
   RTO (about one segment per RTO). QEMU user networking loses no
   frames, so this only matters on hardware (真机待验).
3. **Boot without programs.** One boot of a 60-boot loop (earlier
   session) came up with `cd0` unregistered (`block devices: 0
   registered`, no L1 programs) and recovered on the next boot. The
   WP-11b-fix1 loops of 2026-12-24 (`fix1_boot_census.py`, boot logs of
   the release build 642: `evidence/wp-11b-fix1/ki13-boot/census-build642.txt`)
   show it in two shapes - `root: NO MEDIUM - mounted empty ramfs at /`
   (no block device registered) and `cd0` registered and the iso9660
   volume mounted as root but `L1 apps: 0 program(s) on disk at
   /l1apps` - and in both, `ush: command not found` for every L1 program
   while the next boot is normal:
   - release build 642, inside the regression chain: 6 of 136 boots
     (4.4 %): fork-stress boots 4, 11, 32; connect-stress boots cp 13 and
     np 7; iteration 21 of the loaded 4 x 16 MiB loop;
   - release build 642, the re-runs made afterwards with nothing else on
     the host: 0 of 96 boots (60-boot fork stress, 32 connect-stress
     boots, protocol and VLAN re-runs);
   - the instrumented and intermediate fix1 builds of the same day
     (unfixed source plus debug output, and the first fixed build): 7 of
     120 boots in the fork loops with the PMM shadow, 1 of 60 on the first
     fixed build, 2 of 168 in the 4 x 16 MiB loops of that afternoon;
   - **the previous release (build 634) in the same loop in the same
     time window** (`evidence/wp-11b-fix1/ki13-boot/ab634-60boots/`): 1 of
     48 boots (boot 11, `L1 apps: 0 program(s)`) - the loop was stopped
     by hand after boot 48, which took the KI-WP11B-11 halt; the WP-11b
     60-boot loop of the same morning had 0 of 60.
   So it is a stock boot defect that the previous release shows as well
   under these conditions, not something WP-11b-fix1 introduced; its
   frequency varied between 0 % and 4 % from loop to loop on the same
   ISO. Boot path (medium probe, L1 enumeration), not in code this
   package touched; root cause not searched here (the logs differ from a
   normal boot only after the driver stage: the IDE CD is not registered,
   silently - `ATA/IDE PIO driver (LBA28) ... OK` is printed either
   way). A boot like this counts as "not run" in any loop, never as a
   pass; the fork-stress counts above (`fix1_fork_audit.py`) exclude it
   from the launches.
4. **A refused connect waits the full budget.** `net_tcp_connect()` only
   checks for ESTABLISHED inside its 300-tick wait, so a peer that
   answers a SYN with RST is reported as `connect FAILED` after the whole
   3 s (0.29 s before the KI-WP11B-12 fix). Stock behaviour, not
   changed.

> **WP-11b-fix2 状态（2026-12-25）：第 2、3、4 项已修复。** 证据在
> `evidence/wp-11b-fix2/`。第 1 项仍以 fix1 的结论为准。
>
> 2. **丢包恢复。** 乱序缓存从“4 条、每条至多 1024 字节”改为 6 条整段
> （`TCP_OOO_MAX 6`、`TCP_OOO_SEG 1480`），整段 MSS 不再落到“只能等对端
> RTO”。实测：QEMU socket 网卡 + 本地可丢包对端，对端丢 3、9、20、100、
> 300、500、650 号数据段（共 7 / 719 段），传输 1 MiB 并逐字节校验。修复前
> （未提交的中间构建 10）对端重传 32 次、重复 ACK 45 次；修复后（中间构建
> 16）对端重传 8 次、重复 ACK 23 次；两次的逐字节校验都是 PASS（`tcp/summary.txt`、
> `tcp/peer-loss-old.log.txt`、`tcp/peer-loss-new.log.txt`）。发行构建 660 上
> 复测：丢 7 段、对端重传 7 次、校验 PASS（`release-chain/tcp-loss-guest.log.txt`）。
> 内核内另有模拟自检 `net_tcp_ooo_sim_test()`（乱序整段入缓存、缺口补齐后
> 按序交付）随 `tcpcc_test` 运行，在全量门禁里判定。丢包只由注入的对端产生：
> QEMU 的 user 网络不丢包，真机待验。
>
> 3. **启动没有程序：两个根因，都已修复。**
>    **(a) 等待在复位完成之前放弃。** 根因在 IDE / ATAPI 的状态等待：
> 探测和数据包命令的等待只按迭代次数（100000 次无间隔的端口读）或 100 ms
> 预算封顶。QEMU 在 bottom half 里执行对驱动的软件复位，宿主机过载时模拟器
> 整体得不到调度，等待在复位完成、扇区取出之前就放弃：光驱检不出
> （`root: NO MEDIUM`），或 `cd0` 已注册而 `/l1apps` 列表的一次读失败
> （`L1 apps: 0 program(s)`）。故障注入复现：把 ISO 的介质限速到 60 次读/秒
> （`-object throttle-group,x-iops-read=60`），fix1 发行 ISO 4 次启动 4 次没有
> 程序（100%）；带修复的中间构建在同一介质上 4 / 4 正常（`boot/boot-throttle-A-old-census.txt`、
> `boot/boot-throttle-B-fixed-census.txt`）。不加限速、只让 8 个并行循环压满宿主机
> 的两次复测都是 0 次（fix1 发行 ISO 120 次、带调试输出的未修构建 160 次：
> `boot/boot-stress-control-fix1-census.txt`、`boot/boot-repro-1-census.txt`）——
> 这个缺陷取决于宿主机被饿到什么程度，限速注入才能稳定复现。修复：所有 IDE
> 状态等待共用 2 s 墙钟预算（`ATA_WAIT_BUDGET_MS`），每次迭代先读状态再判
> 预算，状态口为全 1（空总线）或 0（空槽位）时立即返回，复位未完成的探测
> 重试 3 次，数据包命令里的四处等待用同一个函数；L1 目录列表读不出时整个
> 扫描重试 3 次（`L1_DISK_SCAN_ATTEMPTS`），读不出的目录按错误返回而不是空
> 目录，`L1 apps: 0 program(s)` 在启动日志里是 FAIL 行而不是 OK 行。
>
>    **(b) 模拟器丢弃了选盘写入（验收时抓到：形态是 `root: NO MEDIUM`，日志里
> 没有任何 IDE 报错行）。** 第一个候选发行构建（659）单循环连续启动 200 次，
> 第 54 次这样启动，其余 199 次与并行循环的 200 次正常。保留下来的记录只有
> 那次运行 stdout 的末尾（`boot/acceptance-200boots-sequential-build659.stdout-tail.txt`）：
> 普查文件和 200 份串口日志当时放在工作区之外的临时目录，被沙箱在复制之前
> 清掉，第 54 次启动自己的串口日志已经不在。机制是用 QEMU 自带的 IDE 寄存器
> 跟踪（`-d trace:ide_*`）看到的：软件复位由模拟器主循环的 bottom half 执行，
> 而控制寄存器写入会同步地把通道上两个单元都置成 BSY；任务文件寄存器写入——
> 选盘寄存器是其中之一——在活动单元带 BSY 或 DRQ 期间被直接丢弃（QEMU
> 10.0.13 `hw/ide/core.c`：`ide_ctrl_write`、`ide_ioport_write`）。探测空槽位
> 的从盘时状态读回 0、立即返回，从盘仍是选中的单元；紧接着对主盘的选盘写入
> 被丢弃，探测读到的是空单元的寄存器——柱面寄存器读回 0xFF/0xFF（全 1，
> 既不是 ATA 的 0/0，也不是 ATAPI 的 0x14/0xEB；本条原先照提交说明写成“签名 0/0”，
> WP-11b-fix3 按跟踪更正，见 KI-WP11B-35），判定“没有 ATAPI 设备”，
> 没有任何块设备注册。两次探测之间只有 90–250 µs，模拟器主循环线程被宿主机
> 晚调度这么久就够了。
>
>    故障注入复现：`boot/injection/tools/evn_delay.c`（LD_PRELOAD 进 QEMU，把主循环
> 的 eventfd 通知延后转发，vCPU 不受影响；说明见 `boot/injection/README.md`）。
> 通知延后 1500 us 到 300 ms 共 8 档：候选构建 659 的 ISO 在 8 档上启动为 NO-MEDIUM，不注入时正常；发行 ISO（构建 660）在 0 与 1500 us、3 ms、6 ms、15 ms、25 ms、50 ms、100 ms、300 ms 共 8 档全部正常、0 条重试输出（`boot/injection/build659-matrix.txt`、`boot/injection/release-matrix.txt`；候选的 ISO 由提交 `17b9f7c42` 在单独的 worktree 里重建，`boot/injection/provenance.txt`）。跟踪节选：`boot/injection/trace-build659-3000us.txt`（空从盘探测的复位之后、对主盘的选盘写入之前没有 bottom half 的复位，状态读回 0）、`boot/injection/trace-release-300000us.txt`（选盘写入读回 0xF0：写入并读回 29 次，直到 bottom half 的复位之后读回 0xE0，再发复位）。
>
>    修复：选盘写入后读回确认（`driver_block_ata_select()`，预算
> `ATA_SELECT_BUDGET_MS` = 20 ms）；读回为 0、或读回全 1 且状态口也全 1（空总线）
> 的通道立即返回；ATAPI 注册一遍找不到驱动器、且本遍有选盘未获确认时整遍
> 重试（最多 `ATAPI_REGISTER_ATTEMPTS` = 3 遍）。没有光驱的机器不多花时间：
> q35 的介质在 AHCI 上，ATAPI 注册一遍即结束；ATA 驱动那一行相对“启动链 2/4”
> 的时间，候选构建 23–29 ms、发行构建 23–25 ms（各 3 次启动），没有重试行
> （`boot/q35-ata-timing/summary.txt`）。真机行为未经测试：真实驱动器不会在
> 复位到一半时丢弃寄存器写入。
>
> **验收（发行 ISO，构建 660）。** 单循环连续启动 200 次：没有程序的启动 0 次、非正常的启动 0 次；另以 8 个并行循环、每循环 25 次压满宿主机再启动 200 次，同样 0 次。这 400 份串口日志每一份都带本版本的横幅（build 660）和 `L1 apps: 316 program(s)`，没有 panic 文本，没有一份需要目录扫描重试或复位重试；全部保留在 `boot/acceptance-200boots-sequential/` 与 `boot/acceptance-200boots-parallel/`。
> 如实说明：限速对照里的“修复后”是
> 未提交的中间构建（横幅仍写 fix1 build 651）；发行构建的结论以上面这些启动的
> 记录为准。
>
> 4. **被拒绝的连接不再等满预算。** `net_tcp_connect()` 在 SYN-SENT 收到 RST
> 立即返回 -1。实测 `nic_thru 10.0.2.2 9 1 1`（对端端口 9 无人监听，slirp 回
> RST）：命令墙钟约 7.3 s → 约 4.15 s，其中含运行器 4.0 s 的静默等待，即
> 约 3.3 s → 约 0.15 s（`tcp/refused-connect-before-build10.log.txt`、
> `tcp/refused-connect-after-build16.log.txt`）。另外，SYN 得不到应答时按
> 1 s 间隔重发、最多 3 次、序号不变（原来只发一次）：对端丢第 1 个 SYN，
> 旧实现连接失败，新实现第 2 个 SYN 被应答、传输通过（`tcp/summary.txt`）。

### KI-WP11B-14（WP-11b：一度当作环境与预算问题 -> WP-11b-fix1：发现并修复，是自 BUG-0075 起树内的真实缺陷）：每次安装的 SSH 主机密钥生成永不结束，SSH 端到端门在每个出厂全新的配置卷上都失败

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom (WP-11b).** In the final batch `tools/ssh_g11a_e2e.py` reported
`FAIL sshd-listen` and `FAIL sshd-exec` on the `rtl8139` model: the
guest printed

    [sshd] host key generation running in background (sshd-hkgen); Ctrl+C stops WAITING only
    [sshd] generating per-installation host key (RSA-2048, one-time)...

and never reached `[sshd] listening on port 22` inside the gate's
listen budget of 600 s. Evidence:
`evidence/wp-11b-realtek-wired-nic/ssh-g11a-e2e-rtl8139-fresh-volume.log.txt`.

**What WP-11b concluded, wrongly.** "An emulator-and-budget problem":
the keygen takes long under TCG and a 600 s budget cannot cover it. The
one measurement of WP-11b was stopped at 0 min 00 s and proves nothing
(`fresh-keygen-timing/`); the ">300 s" was a comment, never a reading.

**What WP-11b-fix1 found first (still wrong).** The listen budget was
raised to 3600 s and the prime search was given a sieve. The gate on
build 640 then printed `generating per-installation host key` for 67
minutes and `[g11a] FAIL sshd-listen` when the 3600 s were over
(`evidence/wp-11b-fix1/ki14/before-build640-3600s-timeout.log.txt`). No
budget would ever have covered it.

**Root cause (WP-11b-fix1).** Three defects in `svc_net_sshd.c`, all as
old as the per-installation keygen (BUG-0075, 2026-10-06), and each one
of them alone stops the generation for good. No run on record ever
generated a host key in the guest (the success line `host key generation
took ...` appears in no earlier log).

1. `be_shr1()` shifted the other way: towards the most significant byte,
   a doubling that puts a zero into bit 0. Every "halve until odd" loop
   of the keygen therefore ran forever - inside `rsa_probable_prime()`
   (p-1 is always even) and, had it ever got there, inside
   `rsa_modinv_e65537()`. An instrumented build printed `MR test 1
   start` and nothing else for six minutes; the host-side replica of the
   loop with the helper as it stood is still looping after 100001 shifts,
   with a real right shift it ends after 5.
2. `rsa_probable_prime()` computed "p-1" with `be_inc()`. With p+1 the
   exponent is (p+1)/2^s, a number below p-1 that no Fermat identity
   makes 1: a true prime never passes (host-side replica of the function
   once the halving loop works: 12 of 12 true primes rejected as the line
   stood, 12 of 12 accepted with p-1).
3. `rsa_modinv_e65537()` used the "+ modulus, then halve" step of the
   binary extended gcd, which is exact only for an odd modulus; phi is
   even. With the halving fixed it returns a wrong d for every pair
   (host-side replica: 200 of 200).

They were found one by one: by reading the function while the 3600 s gate
was running, and each next one only after the previous one was fixed and
the guest still did not finish. Every one was confirmed on the host with
an exact replica of the code before anything was changed.

**Fix (WP-11b-fix1).** `be_shr1()` halves; `be_dec()` gives p-1
(`be_inc()` had no other caller and is gone); `rsa_modinv_e65537()`
computes e^-1 modulo m, the odd part of phi = 2^a * m, by the binary
extended gcd and lifts it bit by bit to d*e = 1 (mod 2^a) (the C function
of the tree, compiled for the host from the source text: right for 805 of
805 prime pairs of 1024, 256 and 40 bits and the tiny ones, and refusing
the two pairs with 65537 | phi - `evidence/wp-11b-fix1/ki14/host-validation.txt`);
a pair whose phi is
divisible by 65537 gets new primes instead of a failed key. From the
earlier fix1 commit around it: the prime search sieves a batch of 2048
consecutive odd candidates against every prime below 65536 before any
Miller-Rabin round, the guest reports the real cost of the generation
(ms and the number of Miller-Rabin tests), the host key path is `/etc`
with the legacy `/config` read as fallback, and the gate's listen budget
is 3600 s.

**Measured (TCG, this host, no KVM).** On the release build (642), a factory-fresh config volume, RTL8139 model: `[sshd] host key generation took 10570 ms, Miller-Rabin tests p/q: 29/33`, then `listening on port 22`, and all five checks of `tools/ssh_g11a_e2e.py` PASS (ssh-auth, ssh-exec, sshd-listen, sshd-exec, sshd-capture-log; the whole gate 8 min 28 s, most of it the guest's one 2048-bit signature under TCG). A first measurement on the first fixed build read 4400 ms with 14/23 tests; the per-round cost differed between the two runs (about 65 ms vs about 115 ms per round) and the reason was not found. Evidence: `evidence/wp-11b-fix1/ki14/`. On real hardware the generation is expected to take well under a second - an inference, not measured.

**Also passing, unchanged.** With keys provisioned by the repository's
own tool `python3 tools/host_keygen_etc.py` (host-generated host key,
client identity and authorized_keys written into `build/etc.img
::/config/`), the guest reports `[sshd] host key: per-installation (1
authorized key)` at once and the gate passes without any generation
(WP-11a 5/5 and the WP-11b record were made that way).

### KI-WP11B-15（WP-11b：观察到，未修复 -> WP-11b-fix1：发现并修复）：`ifconfig` 与 `netstat` 的包计数在每个已注册 NIC 驱动上都停在 0

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom.** After DHCP, a DNS query, four pings and an HTTP download,
`ifconfig` on the `rtl8139` model printed `RX packets: 0  TX packets: 0`
while the driver itself had counted `tx=20 rx=17` (`rtl8139`). Evidence:
`evidence/wp-11b-realtek-wired-nic/proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt`.

**Why.** `g_stats.rx_packets` / `tx_packets` are incremented only in the
legacy paths (`net_virtio_recv`, `e1000_send` in `svc_net_core.c`). The
registered-driver path returns early from `eth_send()` through
`driver_nic_send()` and receives through `driver_nic_recv()` in
`net_poll()` without touching the counters, so every PCI NIC driver has
shown 0 / 0 since the drivers moved to the registry. The per-driver
counters (`rtl8139`, `rtl8168`, `e1000e` status commands) are real.

**Fix (WP-11b-fix1).** The two choke points through which every
registered driver moves frames now count: `net_stats_count_tx()` in
`driver_nic_send()` and `driver_nic_send_offload()`,
`net_stats_count_rx()` in `driver_nic_recv()` and
`driver_nic_recv_offload()`, and the driver's error returns are counted
as TX errors. The legacy virtio / e1000 helpers keep their own counting,
so nothing is counted twice.

**Measured (WP-11b-fix1, release build 642, `rtl8139` model, after DHCP, a DNS
query, a ping and a 1 MiB TCP transfer; `evidence/wp-11b-fix1/ki15/`).** The
driver's own status line and the two commands agree:

```
rtl8139: pci=00:03.0 io=0xc000 link=up tx=1000 rx=742
rtl8139: rx_missed=0
  RX packets: 742  TX packets: 1000
  TX: 1000 packets, 60618 bytes
  RX: 742 packets, 1089932 bytes
  TX errors (driver): 0
```

The peer (`thru_srv.py`) logged `sent=1048576 complete`. Still as before and
out of scope: `netstat` prints `ARP requests: 0` although ARP requests went
out - a third, older counter. One non-zero exit on the same capture is
recorded as it happened: `pcap_verify.py` exits 1 with `bad_l4=2` because the
two DNS queries the guest sent carry UDP checksum 0 (no checksum, which IPv4
UDP allows; see KI-WP11B-18). That is not a packet counter and not a
regression of this package.

> **WP-11b-fix2：ARP 请求计数已修。** `netstat` 的 ARP 请求数原来只在收到
> ARP 请求时递增，自己发出的请求不计。现在在两处发送点计数
> （`net_arp_request_async()` 与 `net_arp_resolve()` 的循环），接收路径上的那次
> 递增删除。发行构建 660 上，协议联测之后的 `netstat` 为
> `ARP requests: 2  replies: 2`（`evidence/wp-11b-fix2/release-chain/proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt`）。
> KI-WP11B-15 抓包里的 `bad_l4=2` 是 UDP 校验和为 0 的 DNS 查询，随 KI-WP11B-18
> 的修复消失。

### KI-WP11B-16（WP-11b，本次发现并修复，发布工具）：`publish_site.py` 删除了 gh-pages 的 `downloads/`，尽管并未给出 `--prune-stale`

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom.** The WP-11b site publish printed "WARNING: 60 stale paths on
gh-pages are absent from .../website/out; pass --prune-stale to remove
them" and then, in the same run, "60 pruned". The 60 paths were 47
hashed chunk files of the previous docs build and all 13 files of
`downloads/` - the live release assets (WP-10c-fix1, WP-11a and the four
WP-11b files that had been put there a few minutes earlier). `out/` never
contains `downloads/`, so every publish would have removed them; a
`curl` of the download URLs returned 404 for the minutes in between.

**Root cause.** The branch that prints the warning (`elif stale:`) did not
clear the `stale` list, and the loop that builds the tree entries adds a
deletion entry (`'sha': None`) for every item of that list, so an "add or
replace only" publish deleted the stale paths anyway. The tree-loss check
that guards the publish treats a path in `stale` as deliberately pruned,
so it raised no objection.

**Fix** (`tools/publish_site.py`): the warning branch sets `stale = []`.

**Recovery.** The 13 download files were restored from the previous
gh-pages head with their own blob shas (`gh_ghpages_restore.py --prefix
downloads/`, gh-pages `8c7e6f99` -> `5603d46a`); the four WP-11b files
and the older ones download again with HTTP 200 and the sha256 of the
local build (`evidence/wp-11b-realtek-wired-nic/release-online-roundtrip.txt`).
The 47 obsolete chunk files were left removed, which is what a rebuild is
supposed to do.

### KI-WP11B-17（WP-11b-fix1：由 fix1 回归发现，在此修复；缺陷随 WP-11b 引入）：`net_tcp_frame_owned()` 用交换过的端口查找连接，KI-WP11B-08 的帧延迟从未生效，SYN-ACK 竞争仍然存在

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom.** The fix1 regression gate `nic_thru 10.0.2.2 <port> 16 4`
(4 streams x 16 MiB, every byte verified) failed intermittently on the
release candidate `7d6cc6f9a` (build 639):

    nic_thru: stream N connect FAILED

N was 1 or 2, never the first stream; `nic_thru` stops at the first
failure, so no byte moved in such a boot. 3 of 53 boots: 14:33:53 in the
regression chain, 1 of 12 in a reproduction loop, 1 of 40 in a loop that
dumped the stack's state through the QEMU monitor; one more of the same
shape on the intermediate build 637 at 13:32 (report section 6.7 first
called it "one observation, not reproduced" - that was wrong, see below).
Every capture shows the same picture: the host answered the SYN within a
millisecond, the guest never ACKed that SYN-ACK, the connection stayed
SYN_SENT until the 3 s budget, and libslirp retransmits a SYN-ACK only
after about 6 s. Driver and stack counters equal the wire (`rx` counts
every frame including the SYN-ACK, `rx_missed=0`; bad-checksum,
netfilter-drop and deferral counters all 0): the frame was delivered and
then not applied. Evidence:
`evidence/wp-11b-fix1/ki17/before/` (boot logs, captures, monitor dumps).

**Root cause (measured).** Counter instrumentation without any serial
output in the hot paths, run under host CPU load, reproduced the failure
2 of 30 boots (`ki17/before/dbg2-load/`). Its rows read: SYN-ACK reaching
the TCP input on a SYN_SENT connection 3, rejected for `ack != our_seq` 1,
connect timeouts 1, **frames put aside 0 - in all about 80 instrumented
boots**. The SYN-ACK had been processed while `our_seq` was still the
pre-SYN value, inside `net_tcp_connect()` between the transmission of
the SYN and `our_seq += 1`: exactly the second shape of KI-WP11B-08,
which the ownership written there was supposed to close.

It did not close it, because `net_tcp_frame_owned()` read the segment's
source port into `dport_be` and its destination port into `sport_be` and
passed both to `net_tcp_find_conn(ip, local_port, remote_port)` in that
order: it asked for a connection whose local port is the peer's port. No
inbound segment can match that; the function returned 0 for every frame.
So the interrupt poll never put anything aside, and a 10 ms timer poll
landing in the few hundred microseconds between the SYN's transmission
and its bookkeeping processed the SYN-ACK against 0x1000 instead of
0x1001 and dropped it. The frequency follows from the window: about one
connect in 70 (3 of 212 connects on build 639), and never stream 0 in the
five kept hits.

**Fix (WP-11b-fix1, `svc_net_core.c`).** Two changes, both in the
WP-11b code:

1. The ports are read and passed the way `net_tcp_handle_packet()` does:
   source port = `remote_port`, destination port = `local_port`.
2. The deferral applies to the interrupt poll only. A thread-context poll
   that meets an owned connection is nested inside the owner's own
   sequence - `net_arp_resolve()` polls while the owner's transmit waits
   for the ARP reply. Had the deferral applied there too (the lookup fixed
   alone), the owner would put its own connection's frame aside, return
   without reading the ring, and never read the ARP reply queued behind
   it: the resolve would time out after 3 s at every ARP cache expiry
   (300 s) in a long session. This was found by reading the code before
   the release build, not by a failure on record.

**Verification.**

- Forced race window (debug patch v3, `evidence/wp-11b-fix1/scripts/`):
  `net_tcp_connect()` waits 25 ms with interrupts enabled between the SYN
  and `our_seq += 1`, so the real timer poll meets the SYN-ACK inside the
  window; nothing else is forced. Pre-fix source: 3 of 3 boots
  `stream 0 connect FAILED` (rows: 1 SYN-ACK read, 0 put aside, 1
  rejected). Fixed source: 3 of 3 `byte verification 100% PASS` (rows: 4
  SYN-ACKs put aside, 4 processed, 0 rejected) (`ki17/ab/`).
- Release candidate with the lookup fix, instrumented, host CPU load,
  same loop that failed 2 of 30 before: 30 of 30 PASS.
- Release build `26764375b` (build 642, the released code), host CPU load, the
  same loop: `RESULT: iterations=30 fails=1` - 29 iterations `PASS` with
  `0 connect-failed-lines`, and iteration 21 is a boot that came up with
  `root: NO MEDIUM` (`block devices: 0 registered`, KI-WP11B-13 item 3), so no
  connect was attempted in it
  (`evidence/wp-11b-fix1/ki17/after/final-build-load/`). Not one
  `stream N connect FAILED` in the 29 real runs; the unfixed instrumented
  build failed 2 of 30 in this loop.

**Not changed.** `net_tcp_connect()` still sends the SYN once and waits
300 ticks (KI-WP11B-08, stock behaviour): a SYN-ACK that is really lost is
not recovered inside the budget. With the race closed, no such case is on
record.

### KI-WP11B-18（WP-11b-fix1：观察到，未修复 -> WP-11b-fix2：已修复）：除非开启校验和卸载，IPv4 UDP 数据报离开客户机时没有校验和

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Observation.** `pcap_verify.py` on the KI-WP11B-15 capture of the release
build (642) exits 1 with `bad_l4=2`: the two DNS queries the guest sent
carry UDP checksum 0 (`evidence/wp-11b-fix1/ki15/ki15-counters.pcap.txt`).
The send path does it on purpose: `net_udp_send()` puts 0 into the checksum
field unless the active device computes the checksum in hardware, in which
case the field carries the pseudo-header sum for the device
(`svc_net_core.c`; the raw DHCP frames are sent without a checksum too).
The stack has sent UDP this way since before WP-11b. IPv4 allows it (RFC
768: "An all zero transmitted checksum value means that the transmitter
generated no checksum"); the receive side (BUG-0072) accepts 0 and
verifies every non-zero checksum.

**Effect.** A receiver that insists on a UDP checksum drops such a
datagram. The peers of the regression (QEMU's user-mode resolver and the
test servers) accept them, so every DNS lookup of the regression is
answered. The capture checker does not treat 0 as "no checksum", so a
capture of a boot without offload shows these frames as `bad_l4`; with
`nic_offload on csum` on a device that computes it, the frames carry a
valid checksum (`bad_l4=0` in `evidence/wp-11b-fix1/ki13/offload-cplus/`).

**Not fixed here.** Whether the software path should always compute the
UDP checksum (one pass over each datagram) is left for the next work
package; it is not a regression and it is not part of KI-WP11B-15.

**WP-11b-fix2：已修复——软件发送路径现在计算 UDP 校验和。** `net_udp_send()`
对每个 IPv4 UDP 数据报计算 RFC 768 校验和（伪首部 + UDP 长度 + 载荷，奇数
长度补一个零字节），不再发 0；接收端对非零校验和逐个验证、对错误校验和丢弃
（这一侧从 BUG-0072 起就有）。每次启动在系统内跑一遍自检
`net_udp_checksum_selftest()`（发送与接收两个方向都走上线路上用的同一组
函数），启动日志为 `udp checksum self-test: 14/14 PASS (RFC 768, send +
receive)`，全量门禁把它作为必过行。线上实测（发行构建 660，`rtl8139` 模型，
DHCP 与 DNS 查询抓包）：客户机发出的 UDP 帧 12 个，校验和有效 12、为 0 的 0、
错误 0，其中奇数长度 4 个；对端发来 12 个，有效 12（`evidence/wp-11b-fix2/release-chain/udp-frames.txt`、
`release-chain/udp-guest.pcap.txt`）。硬件校验和卸载开着时仍由设备计算，与之前相同。

### KI-WP11B-19（WP-11b-fix1：观察到，未修复 -> WP-11b-fix2：发现并修复；此前相同）：在 Q35 机器上没有 L1 程序启动——每个程序都“command not found”，尽管程序都列在磁盘上

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Symptom.** Release build 642 booted on `-M q35 -device pci-testdev` (the
third path of the environment-limit record above): `lspci`, `rtl8168`,
`rtl8125`, `rtl8126`, `rtl810x` and `rtl8139` all answer
`ush: command not found`, although the boot log says
`L1 apps: 316 program(s) on disk at /l1apps........ OK` and
`root: mounted iso9660 from sda at / (physical medium)`
(`evidence/wp-11b-fix1/env-limit/q35-pci-testdev-boot.log.txt`). The same
ISO runs every one of them on the default `pc` machine.

**Not a regression of this package.** The previous release (build 634)
booted the same way answers the same for `lspci`, `rtl8139` and `echo`, with
`L1 apps: 314 program(s) on disk at /l1apps........ OK`
(`evidence/wp-11b-fix1/ki13-boot/q35-pci-testdev-boot-build634.log.txt`).
The generic device is not the cause: without `pci-testdev`, plain `-M q35`,
build 642 answers the same for `lspci`, `echo` and `rtl8139`
(`evidence/wp-11b-fix1/ki13-boot/q35-no-testdev-boot-build642.log.txt`).

**What the logs show.** On Q35 the medium is the ICH9 AHCI CD, registered as
`sda` (`block devices: 1 registered`;
`ata_dma: no PCI IDE controller with BMDMA found - drives stay on PIO`); on
the `pc` machine it is the IDE CD `cd0` (`block devices: 2 registered`). The
directory scan of `/l1apps` succeeds and the shell comes up, but reading a
program file fails, so `l1_disk_load()` returns NULL and the shell reports
"command not found" (`ocos/services/l1/interface/svc_l1_disk.h`). The release
boot gates look for the shell banner only, which appears - so the UEFI (Q35)
boot gate passes on a system where no program can be started.

**Not fixed here.** Found while recording the environment-limit attempts; it
belongs to the AHCI / `sda` block path and the ISO9660 read path, not to the
Realtek work. Consequence as observed: the Q35 / UEFI configuration is not
usable beyond the shell built-ins.

**WP-11b-fix2：已找到根因并修复。** 根因是 `drv_storage_ahci.c` 里的两处缺陷，
各自单独就能让程序起不来：

1. **ATAPI 读不支持“不是整块数目的 512 字节扇区窗口”。** ISO9660 驱动按
   2048 字节整块读目录，所以启动时能列出全部 316 个程序；而大小不是 2048 的
   倍数的文件——光盘上每一个 ELF，例如 `echo`（1288 字节 = 3 个扇区）——
   被按窗口请求，读函数对这类请求直接返回 -1。调试构建的原样记录：
   `read rc total req 4294967295 0 1288`，随后
   `ush: command not found: echo`（`evidence/wp-11b-fix2/q35/q35-probe-3.log.txt`、
   `q35/q35-probe-4.log.txt`）。IDE ATAPI 路径一直是“读出所在块、再拷出窗口”，
   AHCI 路径现在做同样的转换：首尾的部分块经反弹缓冲，中间的整块一次读出。
2. **只修第 1 处之后，Q35 上命令不再报“找不到”，而是一个字节都不输出**
   （`evidence/wp-11b-fix2/q35/q35-probe-5-ahci-fix.log.txt`）。调试输出给出了原因：发出命令后
   的等待只看中断处理程序置起的 `irq_done`，超时按定时器 tick 计——而系统调用
   经中断门进入，带 IF=0（调试行 `IF=0 ticks 0`，`q35/q35-probe-8.log.txt`）；
   进程发起的读在中断重新打开之前收不到 MSI，tick 也不走，第一次传输就永远
   等下去。启动时的根挂载和 L1 扫描能成功，是因为那时中断是开着的。等待现在
   同时轮询命令槽（`PxCI` 位 0），由轮询拿到的完成照中断处理程序的方式确认
   `PxIS`，并以 TSC 墙钟为上限。`ahci_stress` 因此会看到“中断数 0 而轮询完成数
   非零”并如实报告（KI-WP11B-25）。

上述探测记录来自未提交的调试构建（横幅写 fix1 build 651，带调试输出）。发行
构建 660 上的实测：`-M q35` 上 L1 电池 33/33（严格判定，`evidence/wp-11b-fix2/release-chain/l1-strict-battery-q35.log.txt`）；
四轨严格矩阵 BIOS + UEFI × pc + q35 全绿，每轨都要求 `hello` 跑到自己的结论行、
`uname` 报出本版本、根介质已挂载、光盘上至少有一个程序（`release-chain/strict-four-track.log.txt`）；
环境限制记录的第 3 条路径（q35 + `pci-testdev`）上程序同样能起
（`env-limit/q35-pci-testdev-boot.log.txt`）。

**门禁补强。** `tools/boot_l1_gate.py` 取代只找两条横幅行的旧启动门禁。反向
验证：fix1 发行 ISO 在 q35 / UEFI 轨上于 `hello` 与 `uname` 两项判 FAIL，退出码 1
（`evidence/wp-11b-fix2/gates/boot-gate-negative-fix1-iso-q35.txt`）。

### KI-WP11B-20（WP-11b-fix1：观察到，未修复 -> WP-11b-fix2：已修复）：`wget` 的控制台回退只打印与头部一同到达的正文

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Observation.** In the protocol joint test of the final chain (release build
642) `wget http://10.0.2.2:8899/` printed `Connected.` and
`wget: cannot create file, printing to console:` and then nothing
(`evidence/wp-11b-fix1/regression/proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt`).
The same command printed the whole 233-byte test page in the two runs made
right afterwards (`evidence/wp-11b-fix1/regression/wget-rerun-wget.log.txt` with the
capture - GET, reply, `frames=9 bad_ip=0 bad_l4=0`, the server logged
`"GET / HTTP/1.0" 200 -` - and `regression/proto-arp-dhcp-dns-icmp-http-rtl8139-rerun.log.txt`).
That is 1 of 3 runs on 2026-12-24.

**Cause (read in `net_cmd_wget()`, `svc_net_core.c`).** The root is read-only,
so the save always takes the console fallback. The fallback prints
`body_received` bytes - the body bytes that came in the first `net_recv()`
together with the headers - and returns; the rest of the body (Phase 2) is
read only on the file path. When the server sends the body in a segment of
its own (python's `http.server` writes headers and body separately; whether
the two are coalesced on the wire depends on timing), `body_received` is 0
and nothing is printed although the HTTP exchange itself completed (the
headers were received and `Content-Length` parsed).

**Not fixed here.** Not a regression: `net_cmd_wget()` is not touched by
this package, and the same command printed its body in the WP-11b run. The
joint test's HTTP line therefore reads: headers received in 3 of 3 runs, body
printed in 2 of 3.

**WP-11b-fix2：已修复。** 两层原因，读代码加实测
（`evidence/wp-11b-fix2/wget/wget-fallback-before-fix-build12.log.txt`、`wget/wget-fallback-comparison.txt`）：

1. 回退路径只打印与首部同一段到达的 `body_received` 个字节就返回，Phase 2
   只在存盘路径上读。现在回退路径同样读到连接结束（空闲 30 s 为止），
   把正文逐字节送到控制台，并报告 `wget: printed N of M body bytes to the
   console`。
2. 只修第 1 层后正文仍然不全：`wget` 经 L1 文本桥调用，命令的控制台输出被
   截进一个 4096 字节的捕获缓冲区，超出的部分只做溢出标记——任何大于 4096
   字节的正文都会被截断（早于 fix1 的存量行为）。`core_kcap_passthrough()` 让
   命令把正文直接送往控制台与串口，捕获保持安装。存盘时若收到的字节数少于
   `Content-Length`，会明确报告未完整保存。

实测：一个 13685 字节、202 行的页面，回退路径 4 次运行都打印 `13685 of
13685`，打印出的正文与页面逐字节相同（`wget/wget-fallback-complete-run1.log.txt` 至
`run3`、`run4-stdio`）；发行构建 660 上再跑一次，页面换成发行构建生成的站点首页：
回退路径打印 `17943 of 17943`，打印出的正文与页面（17943 字节）逐字节相同，存盘路径 `Saved 17943 bytes to /tmp/index.html`，判定 PASS（`evidence/wp-11b-fix2/release-chain/wget-fallback-rtl8139.log.txt`、`release-chain/wget-fallback-rtl8139.verdict.txt`）。
附带变化：根文件系统只读时存盘路径现在落到可写的 `/tmp/index.html`
（`wget: the root is not writable, saving to /tmp/index.html`、`Saved 13685 bytes`），
控制台回退只在连 `/tmp` 里也建不出文件时才发生。

### KI-WP11B-21（WP-11b-fix1：观察到，未修复 -> WP-11b-fix2：发现并修复——系统提供 /tmp，各门读取真实判定，而构建 605-642 的绿并非真实）：`g6_test` T5（每进程 cwd，BUG-0278）在仅从光盘启动的每次启动中都失败，且两道回归门都不报告

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

**Observation.** The deep gate of the release build
(`tools/run_fix4_regression.py`, inside
`evidence/wp-11b-fix1/release/release-build-deep-build642.log.txt` at
`--- [run g6_test] ---`) prints `g6_test: T5 per-proc-cwd start`,
`g6_test: T5 FAIL` and ends `g6_test: failed tests = 1` / `g6_test: FAIL`,
in the same run that the gate reports as
`=== 31/31 checks passed, 0 failed ===`. The L1 battery
(`tools/l1_regression_ush.py`) logs the same lines and still records
`g6_test OK` and `33/33 OK`.

**Since when.** Committed logs in this tree: `g6_test: failed tests = 0`
in the 2026-11-28 release regression
(`evidence/wp-severe-fix-and-closure/release/regression-31.txt`), and
`failed tests = 1` from build 605 on
(`evidence/wp-10d-storage-sd-mmc-and-partition/regression-l1-33of33-build605.txt`,
then WP-11a build 614, WP-11b build 634 and the fix1 builds 639 and 642).
No log from between those two dates is in the tree, so the first failing
commit is not pinned.

**Cause (measured in one boot of the release ISO;
`evidence/wp-11b-fix1/ki21/g6-t5-probe.log.txt`,
`scripts/fix1_g6_t5_probe.py`).** T5 starts with `mkdir("/tmp/g6a")`,
`mkdir("/tmp/g6b")` and `chdir("/tmp/g6a")` and takes its `t5_pfail`
branch when the `chdir` fails. On a boot from the CD without a disk `mount`
prints `VFS mount table: / iso9660 (dev=cd0)`; `ls /tmp` lists nothing and
`mkdir /tmp/g6a` answers `mkdir: cannot create '/tmp/g6a'` (so does
`mkdir /zz1`). The two `mkdir` calls fail silently, the `chdir` fails and
the test stops before it reaches the per-process check. In the 2026-11-28
log the root was a ramfs (`vfs: mounted ramfs at /`).

**What this does and does not say.** The other six sub-tests (T1, T2, T3,
T4, T6, T7) print `=PASS=`. BUG-0278 itself - the cwd is per process - is
not verified by this test since build 605, in either direction: T5 never
reaches it. Whether the root should be writable again when no medium holds
a writable file system (a mount-policy decision), or the test should create
its directories under a path that exists, is not decided here. Nothing in
`g6_test.asm` or in the mount code is changed by this package.

**Why the gates are green.** The deep gate's check is
`("g6_test full chain pass", "run g6_test", r"failed tests = 0|g6_test.*PASS|g6_test.*all.*pass|\bT7\b.*=PASS=|\b=PASS=")`:
any `=PASS=` line of another sub-test satisfies it. The L1 battery is a
liveness battery by design (`OK` = the command was found, the shell still
answers, no panic text); it does not read a program's own verdict.

**WP-11b-fix2：修的是系统，并更正历史结论。**

**临时目录机制（接口）。** 新增 `fs_root_mount_tmp()`，声明在
`ocos/services/fs/interface/svc_fs_root.h`；启动流程在根挂载之后立刻调用它，
`/tmp` 在每一次启动上都可写：可写根上自带的 `/tmp` 直接使用；可写根上没有
就创建；只读根（iso9660）上在 `/tmp` 挂一个空的 ramfs——经普通的
`fs_vfs_mount()` 路径，挂载表里有真实条目，`mount` 命令列得出，不伪造目录树。
来源由 `fs_root_tmp_kind()` 报告，启动日志有对应的一行（发行 ISO 上为
`tmp: read-only root - empty ramfs mounted at /tmp`）。没有改测试去绕过它：
`g6_test` 的 T5 现在真的建得出它的目录并跑到按进程 cwd 的检查，
`g6_test` 打印 `failed tests = 0` 与 `g6_test: PASS`（`evidence/wp-11b-fix2/release-chain/deep-strict-gate-pc.log.txt`）。

**门禁判定（接口）。** L1 电池 `tools/l1_regression_ush.py` 改为 33 行严格期望
表：必须出现程序自己的最终结论行、禁止它的失败词、必须数出它应当产生的 kill
行；提示符没有回来（提前退出、静默挂死）按失败。全量门禁
`tools/run_fix4_regression.py` 每项是一对（必须出现, 不得出现）模式，增到 35 项
（新增：`/tmp` 策略行、UDP 校验和自检行、`uname` 报出本版本）。两者都能用
`--grade-log` 重判一份已有日志。电池判断“程序已结束”以提示符回来为准：第一版
按 3 s 静默判断，把 `g6_oom` 一次正常的运行判成 HUNG（它的 fork 阶段不输出
文字），已更正。

**历史结论更正：构建 605–642 的“回归绿”不反映程序的真实结果。** 用收紧后的
工具重判已提交的 fix1 发行日志（只重判，不改日志）：

- L1 电池：`evidence/wp-11b-fix1/regression/l1-regression-33of33.log.txt` 与
  `l1-regression-33of33-rtl8139.log.txt` 重判均为 **26 / 33**。不通过的 7 个：
  `mmap_multi`（每次都打印 `BAD child addr`）、`mprotect_test`（手工数错的字符串
  长度）、`pf_test`（`PF-A LEAKED` 是对并不存在的泄漏的误报，两个子进程的状态
  从未被读取）、`fdref_test`（`FDREF WFAIL` 是一次失败的文件创建）、`g6_oom`
  （从未跑到场景）、`g6_test`（T5）、`stackovf`（`STACKOVF-TEST DONE` 不看
  子进程的结局）。记录：`evidence/wp-11b-fix2/gates/regrade-fix1-release-battery-e1000-build642.txt`、
  `gates/regrade-fix1-release-battery-rtl8139log-build642.txt`。
- 全量门禁：`evidence/wp-11b-fix1/release/release-deep-regression-build642.log.txt`
  重判为 **30 / 34**。不通过的 4 项：没有可写的 `/tmp`、没有 UDP 自检行、
  `mmap_multi`、`g6_test`。记录：`evidence/wp-11b-fix2/gates/regrade-fix1-release-deep-build642.txt`。
- 这两份电池日志对应的是同一次运行：fix1 报告里“`rtl8139` 上 33/33”实际跑在
  QEMU 默认的 e1000 上（KI-WP11B-26）。

所以 fix1 报告与 Release 正文里的“L1 regression 33/33 … (a liveness battery:
every program ran and the shell answered)”只对电池当时判定的内容负责，不能理解为
这些程序都通过。这是对这一条历史结论的更正；fix1 其余各项实测不在此列。

**六个测试的修正。** 它们打印的结论与它们实际跑的东西不符，都是测试自身的
缺陷，期望结果没有放宽：`g6_oom`（15360 次单页 mmap 超过每进程 16 个区域的
表，从未跑到 fork 循环；改为一次 60 MiB 映射，inconclusive 退出码 2、准备
失败 1）、`pf_test`（A 阶段 mprotect 的是栈底页，BUG-0281 起被拒绝且未检查
返回值；改在 mmap 窗口最后一页上构造，父进程按 pid 等两个子进程并要求
状态 142）、`stackovf`（读子进程退出状态）、`mmap_multi`（子进程 mmap 的地址
期望与 BUG-0274 不符，父进程不看子进程状态；改为 parent + 4096、检查子进程
写与状态）、`mprotect_test`（字符串长度由字符串得出，失败路径退出码 1）、
`fdref_test`（暂存文件从介质根目录改到 `/tmp`）。

**收紧后的真实结果（发行构建 660）。** L1 电池 33/33（pc、q35、rtl8139 各
一次，严格判定）；全量门禁 35/35（e1000、rtl8139 各一次）。日志在
`evidence/wp-11b-fix2/release-chain/`。

### KI-WP11B-22（WP-11b-fix2：发现并修复，修复与进程表一样古老）：已死但未被 wait 的子进程被下一个进程覆盖，父进程的 wait4(pid) 返回 -1

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

严格判定 `pf_test` 时看到：父进程按 pid `wait4` 自己的子进程，4 次运行里 3 次
返回 -1、状态变量原样未动。原因：`sys_fork` 与 `user_process_create` 各自取
进程表里第一个 `!alive` 的槽位；子进程若在父进程来得及等待之前就退出（或者
父进程紧接着 fork 下一个），下一个进程把它覆盖掉，父进程的 `wait4(pid)` 找不到
这个 pid。修复：`user_process_alloc_slot()` 成为两条创建路径共用的唯一选槽
规则——一个“已死但未被等待”的子进程是父进程仍可能等待的僵尸，只要有空闲
槽位就不复用它；只有在表里只剩僵尸时才复用 pid 最小的那个（表有 16 个槽）。
修复后 `pf_test`、`stackovf` 打印两个子进程的状态 142 并通过；证据是它们在
`evidence/wp-11b-fix2/release-chain/` 各次电池与全量门禁里的结论行。

### KI-WP11B-23（WP-11b-fix2：在代码中观察到，未修复 -> WP-11b-fix3：发现并修复）：fork 复制 mmap 游标，却不复制父进程的 mmap 区域表

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`sys_fork` 自 BUG-0274 起把父进程的 `mmap_base` 与 `next_solib_addr` 一并复制给
子进程（子进程的地址空间是父进程的完整深拷贝），而 BUG-0281 的
`mmap_regions` 表没有复制：子进程的地址空间里有继承来的映射，表却是空的，
于是子进程对继承区域的 `munmap` / `mprotect` 会被“不属于本进程的区域”拒绝，
而新的 `mmap` 的游标又指向继承区域之后。读代码所得（`svc_sysapi_syscall.c`
的 fork 路径与 `mmap_regions_covered()`），本包没有为它写复现程序、没有改动它。
它在任何测试里都没有造成失败；对调用 `fork` 后再解除继承映射的程序有影响。
记录在此，不在本包范围内。

WP-11b-fix3：已修复。`sys_fork` 在复制两个游标之后，把父进程的 `mmap_regions`
表一并复制给子进程（`svc_sysapi_syscall.c`）：子进程的地址空间是父进程的深拷贝，
表所描述的每一页在子进程里都已映射，簿记随之复制才是 fork 的语义。验证：
`g6_test` 新增 T2（fork-mmap-inherit）——子进程对继承的页做 `mprotect` 再
`munmap`，父进程的页保持不变。修复前的内核上 `g6_test: T2 child FAIL mprotect on
inherited page`（`evidence/wp-11b-fix3/ki/ki23-before-g6.log`），修复后通过
（`ki/after-clean-verify.log`，同一启动里连续三次运行 `g6_test` 全部 PASS）。
新的 `exec` 仍从 `USER_MMAP_BASE` 与空表开始。

### KI-WP11B-24（WP-11b-fix2：发现；在发现处处理 -> WP-11b-fix3：修在等待处：每处有界等待同时受 TSC 墙钟界限约束）：系统调用在 IF=0 下运行，其中的 tick 计时有界等待永不完成

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`int 0x80` 的门是中断门（`arch_idt.c`，向量 0x80 的标志字 0xEE），入口清 IF；
分发链本身不重新打开中断，只有个别会阻塞的系统调用在执行前 `sti`（read、
wait 等，`svc_sysapi_syscall.c` 里按进入时的标志恢复）。实测：在进程发起的
AHCI 读里 RFLAGS.IF=0、定时器 tick 不走（`evidence/wp-11b-fix2/q35/q35-probe-8.log.txt`）。
后果：任何在系统调用上下文里、靠“中断处理程序置标志 + 定时器 tick 超时”的
设备等待，在中断重新打开之前既不完成也不超时。本包在找到它的地方（AHCI 发出
命令后的等待）改为同时轮询 `PxCI` 并以 TSC 墙钟为上限（KI-WP11B-19 第 2 点），
AHCI 压力测试随之如实报告（KI-WP11B-25）；经 L1SVC 调用的内建命令由
`sys_l1svc` 在分派前后 `sti` / `cli`，不受此影响。其余驱动的等待路径没有在
本包里逐一核对：我只核对了读到过、量到过的这一处，其它驱动“同样靠中断与
tick 超时”的等待我没有逐个排查——这一点是不确定的。

WP-11b-fix3：修在等待处，不改系统调用的进入方式。根因是：`int 0x80` 的门是中断门，
入口清 IF，分发链不重新打开中断，所以任何在系统调用里以“定时器 tick”计时的
有界等待（网络栈的 ARP 解析、ping、connect、recv/send 等待、DHCP、DNS 等十几处
循环），在回复不来时既不完成也不超时。修复：`driver_tsc_deadline_ms()`（TSC 墙钟
在屏蔽中断时照走），`svc_net_core.c` 里每一处有界等待在 tick 界限之外同时受 TSC
墙钟界限约束（14 处循环加 SYN 重发的 1 s 节拍）。复现与验证：`g6_test` 新增 T8——
子进程对一个沉默的主机做 TCP connect，必须在大约 3 s 的墙钟时间后返回 -1（用
rdtsc 在用户态对照 tick 计数器校准后测量）。修复前的内核上 connect 直到对端应答
才返回：`0.45 s → 74.95 s` 才回来（`ki/ki24-before-timed.log`），其间整个系统停住；
修复后三次为 2884 / 2885 / 2888 ms（`ki/ki24-after-tsc.log`；内核的 TSC 时钟与
tick 计数器在 QEMU TCG 下相差约百分之四，所以读数略低于 3 s；T8 的判定区间是
1500–6000 ms）。各处等待的 tick 界限
保留——tick 会走的地方（内核线程、经 `sys_l1svc` 的内建命令）行为不变。没有逐一
核对的范围如实说明：网络栈之外、系统调用上下文里的有界等待（其它驱动）我没有
逐一排查，只知道 AHCI 那一处在 fix2 已改为轮询 + TSC 上限。

本条的第一版修复是错的，如实记下：我先让分派器对不在名单上的系统调用在调用前
`sti`（开中断执行整个系统调用）。T8 通过了，但它把系统调用的函数体暴露给 tick
抢占，而这个内核的系统调用代码不是按可抢占写的。随后在发行构建的同类 ISO 上出现
了启动后 shell 不应答的间歇性挂死（提示符出现后键入 `hello` 没有任何回显，
`evidence/wp-11b-fix3/ki/boot-probe-policy-on.txt`：40 次启动 2 次；另有一次电池与
一次带 gdbstub 的探测各 1 次），而把该 `sti` 去掉的同一棵树 40 次启动 0 次
（`ki/boot-probe-policy-off.txt`）。该实验构建与 ISO 的 sha256 都记在文件里；两次
构建逐字节可复现（`8847acf6…`）。挂死的机制我没有查明（读任务表的尝试没成功，
`ki/hang-gdb.txt` 只有串口记录）；结论是：给系统调用体开中断在这个内核上不安全，
该版本已整体撤回，`core_usermode.c` 回到 fix2 的状态。

### KI-WP11B-25（WP-11b-fix2：在工具的判定中发现并修复）：`ahci_stress` 用在进程上下文中不会增长的 中断计数来判定中断路由

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`ahci_stress` 以“跑完一轮后 MSI 计数是否增加”来判定中断路由；它在进程里
运行，而系统调用带 IF=0（KI-WP11B-24），所以计数不会增加，判定会报“中断数为
0”。修复：等待路径记录由轮询拿到的完成数（`driver_block_ahci_total_polled()`），
`ahci_stress` 在“中断数为 0 且轮询完成数非 0”时如实报告这一事实，而不是
判为路由失败；中断数非 0 时的原有判定不变。新的报告行是 L0 i18n 串。

### KI-WP11B-26（WP-11b-fix2：对一条 fix1 记录的更正）：fix1 的“L1 33/33 on rtl8139”跑在 e1000 模型上

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

fix1 的结项报告与 Release 正文写有“L1 regression 33/33 OK on the default NIC
and on `rtl8139`”。当时 `tools/l1_regression_ush.py` 的 QEMU 参数里没有任何
netdev / device 选项，也不读 `OC_NETDEV`（fix1 tag 下的该文件里出现 0 次），所以
“rtl8139 那一次”跑在 QEMU 默认的 e1000 上；两份电池日志除了时间戳以外完全
相同。本包起电池读取 `OC_NETDEV` 并在第一行打印所用模型。更正后的结论：fix1
在 rtl8139 模型上没有跑过 L1 电池；fix2 在三个模型上各跑一次（33/33），模型
写在各自日志的第一行。

### KI-WP11B-27（WP-11b-fix2：发现并修复，比本次包更古老的真实内核缺陷）：地址空间拆除时释放了活跃的内核页表，因为 Accessed 位让它看起来像私有的

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

把 `g6_oom` 在同一次启动里跑第二遍，内核必然崩溃（构建 60 之前的树；
`evidence/wp-11b-fix2/kernel/g6oom-second-run-panic.log.txt`）：
`*** KERNEL PANIC: ring-0 exception 14 (#PF) *** err=0x2 rip=0x10C170 cr2=0x82BF000`。
带调试跟踪的构建给出了路径（`kernel/dbg-split3-trace.log.txt`）：

1. 每个内核线程栈的最低一页是守护页，为此内核地址空间里对应的 2 MiB 大页被
   拆成 4 KiB 页表（`core_sched.c`，`mem_vmm_split_huge_page()`），内核的
   `pd0[65]` 变成一个页表指针 X|0x7。
2. 之后创建的用户地址空间按值复制内核的 PD0，持有同一个页表指针 X|0x7。
3. 内核在这张表下访问过之后，硬件把内核那一份的 Accessed 位置起：
   X|0x27；而某个子进程的 CR3 从未经过这个区域，它那一份仍是 X|0x7。
4. 该子进程退出时 `mem_vmm_destroy_address_space()` 用“整值相等”区分“与内核
   共享”和“本进程私有”：X|0x7 != X|0x27，于是把内核正在用的页表帧交还给
   PMM（调试行 `DBG-FREE-WATCHED frame ... as, pd0[65] ... 137097223 / kern ...
   137097255`，即 0x82BF007 / 0x82BF027）。这个帧随后被当作页目录分配并清零，
   内核再经它访问时在 `memset` 里 #PF。

修复（`core_mm_vmm.c`）：`PDE_SAME_FRAME` 只比较帧地址和大页位，PD0、私有的
PDPT[1..3] 副本和形状判定三处都用它。验证：同一启动里 `g6_oom` 连跑 10 次全部
PASS、0 次 panic（`kernel/g6oom-x10-after-fix-build60.log.txt`），发行构建的
电池与全量门禁各跑若干遍无 panic。早于本包：fix1 的任何循环都不会在同一次
启动里把 fork 压力跑两遍。相关的一处只做了代码阅读、没有复现、没有改动：
用户地址空间仍与内核共享已拆分的页表，用户映射若落在内核已拆分的 2 MiB 区域
（例如 0x08000000 的 ld.so 表所在的区域里恰有内核栈），其页表项会写进内核的
活页表；一次 9 个程序的检查里空闲页数前后相同（未复现泄漏）。这一条没有
结论，记在这里供后续核查。

### KI-WP11B-28（WP-11b-fix2：观察到一次，不可复现 -> WP-11b-fix3：发现并修复：一次 yield 的孤儿竞争）：`sshd` 生成主机密钥后从未打印 `listening on port 22`，当时有三个孤儿客户机加载着宿主机

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

预检链的 SSH 门禁（构建 60 的 ISO，2026-12-25 13:15–13:33）里，客户机打印
`[sshd] host key generation took 35040 ms` 与
`host key generated and saved to /etc/ssh_host_key` 之后 17 分钟再无任何输出：
没有 `host key: per-installation`、没有 `listening on port 22`，客户机几乎不占
CPU（`evidence/wp-11b-fix2/ssh/ssh-g11a-stuck-after-keygen.log.txt`）。当时宿主机上有三个
本会话早先遗留的孤儿 QEMU 客户机各占约 45% CPU（见结项报告的过程差错）。之后
三次复现尝试都没有再出现：安静宿主机上同样命令序列（主机密钥 9.9 s 后监听）、
3 个占满 CPU 的宿主进程下（6.4 s 后监听）、3 个各自跑 `dhtest` 的客户机压着
宿主机时直接跑该门禁本身（密钥 16.0 s 后监听，门禁 ALL PASS）——记录在
`ssh/sshd-repro-quiet-host.log.txt`、`ssh/sshd-repro-3-cpu-hogs.log.txt`、
`ssh/ssh-g11a-under-3busyguests.log.txt`；发行构建 660 上门禁 5/5 通过。
原因我没有找到，也不确定它与宿主机负载是不是因果关系。

WP-11b-fix3：找到并修复了，是一次 `yield` 的孤儿竞争（`core_sched.c`）。把自己
重新排队和弹出下一个任务原来是两个 `cli` 窗口，中间开着中断：一个 tick 若恰好
落在任务弹出了自己的 tid 之后（READY、不在任何队列上），它看到的是“非 RUNNING
的 current”，不重新排队它就切换走了；此后该任务 READY 却不在任何队列上，再也不会
被调度，其他任务都阻塞之后机器就停在 `hlt` 上。fix2 观察到的那次正是这个形状：
`sshd` 轮询等自己的主机密钥（`net_poll` + `yield`，一次五个 tick），密钥生成后
再也没有打印 `listening`，而客户机几乎不占 CPU。屏蔽期间挂起的 tick 会在第一个
`sti` 处送达，也就是这个窗口的末尾；宿主机有负载时这很常见。修复：两步并成一个
`cli` 窗口（只有几步队列操作长），于是凡中断开着处不变量恒成立——current 要么
RUNNING（不在队列上），要么 READY 且已排队，要么 BLOCKED/EXITED。验证：每次启动
跑一次调度器自测 `core_sched_yield_selftest()`（在窗口里强制一个 tick，看任务是否
仍被调度；坏内核上耗 2 s 预算并报 FAIL，好内核上几毫秒）：回退修复的变体构建上
启动行 `scheduler yield self-test (forced tick after self-pop, task rescheduled).
FAIL`（`ki/ki28-before-boot-1/2/3.log`），修复后的构建上 `OK`（`ki/ki28-after-boot-1/2/3.log`、
`ki/ki28-after-g6.log`、`ki/after-clean-verify.log`）。回退变体的 ISO 没有提交，其
sha256 记在 `ki/ki28-before-iso.sha256`。fix2 那次日志（`ssh/ssh-g11a-stuck-after-keygen.log.txt`）
没有留下能区分“本竞争”与“宿主机负载”的调度器痕迹，所以“它就是当时那次”是推断
而不是证明；竞争本身、它的失败形态与它的修复都是实测的。

### KI-WP11B-29（WP-11b-fix2：收尾检查时发现，为本次发布修复；发行流程原不重新生成）：根文档的文档中心镜像此前未重新生成——站点的 Known issues、README 与 Interfaces 页还停在 fix1

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

`docs/root/KNOWN_ISSUES.md`、`README.md`、`INTERFACES.md` 等是根目录文档的生成
镜像（`tools/gen_api_docs.py --pages --md`，`docs/root/` 里每个文件的第一行写着
GENERATED mirror），站点的 Docs 中心与 wiki 读的是镜像，不是根文件。fix2 的文档
提交（`dfdad0e69`）更新了根文件，镜像却没有随之重新生成：`make api-docs` 只生成
数据文件，不带 `--pages`，所以镜像一步没有跑。结项阶段的线上核对
（`evidence/wp-11b-fix2/release/release-online-check.txt`）发现：站点的 Known
issues 页里没有任何 KI-WP11B-22…28 条目，README 页仍把 fix1 写成当前版本——
也就是官网上“KNOWN_ISSUES.md 已更新”这一条在发行建立后的一段时间里并不成立。

已重新生成（提交 `6e84d01cd`）：八个镜像、`docs/data/stats.json` 与 INTERFACES.md
的源码行数（208,723 → 208,729：`8f8d3c2b1` 的驱动修复加了六行，上一次生成早于
它）；命令页没有变化。站点重新发布后线上核对通过。

没有改的两点，如实：(1) 发行流程本身（`tools/build_release.sh`）不重新生成这些
镜像，靠人记得在文档改动之后跑 `--pages --md`；是否把它加进发行构建由用户决定
（结项报告 §15.4）。(2) 中文镜像 `docs/zh/root/KNOWN_ISSUES.md` 早于本包就长期
没有同步（其中 KI-WP11B 各条为 0），本包没有动它。

WP-11b-fix3 把两点都改掉了：(1) 镜像生成进了发行流程（`tools/build_release.sh`
第 5 步：`gen_api_docs.py … --md`、`gen_manifest.py`、`tools/docs/gen_zh_root.py`，
以及历史各面的生成器），`website/build.sh` 对生成物做 `--check`；流程根因——英文
镜像的同步挂在 `args.pages` 下、而发行流程不开 `--pages`——已修（见 KI-WP11B-36）。
(2) 中文镜像改由翻译记忆生成（`tools/docs/gen_zh_root.py` + `zh_root_tm.json`），
结构、顺序、数字与英文根文件不可能再不一致（见 KI-WP11B-36、KI-WP11B-41）。

### KI-WP11B-30（WP-11b-fix3，在 fix2 的证据中发现，在此修复）：`g6_test` 的 T5 在同一次启动里不能重跑

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

fix2 的工作里有一处我在日志中看到、记作“偶发、待查”而没有写进任何报告的现象：在
发行构建 660 的 ISO 上同一次启动里连续运行 `g6_test`，T5（每进程 cwd，BUG-0278）
第二次报 `T5 child FAIL` + `T5 parent FAIL`。按 KI-WP11B-21 的教训（先问测试自己
是否自洽）重看，它不是偶发：
第一次运行留下 `/tmp/g6b/sub1`、`/tmp/g6a/sub2` 与两个工作目录，第二次运行自己的
相对 `mkdir` 因目录已存在而失败。修复（`g6_test.asm`，KI-WP11B-30）：T5 开始时先
清掉上一次运行可能留下的目录，结束时只保留自己的工作目录。验证：修复前的日志里
第二次运行在 27.8 s 处失败（工作记录，未提交），修复后 `evidence/wp-11b-fix3/ki/after-clean-verify.log`
里同一启动连续三次运行 `g6_test`，T5 三次通过、24 个 `=PASS=`，0 个 FAIL。
“偶发”是一次测量假象，不是内核缺陷；它之所以拖到本包，是因为我在 fix2 没有把它
追到底，也没有如实记下来（记在这里，也算对那一处沉默的更正）。

### KI-WP11B-31（WP-11b-fix3，在本包的证据中发现，在此修复）：`hello` 不打印换行，`print_u64` 覆盖了自己的换行

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

两处都只影响输出格式，却让证据难读：(1) `hello.asm` 的长度是字面量 20，比
“20 个字符 + 换行”少一个字节，换行从不写出，下一个提示符接在同一行上——fix2 的每
一份串口日志里都能看到 `hello from userspaceush> `（发行构建 660 的 ISO：
`evidence/wp-11b-fix3/ki/ki31-before-rel660.log`）。现在长度是汇编期求出的
（`equ $ - msg`）。(2) `g6_test.asm` 的 `print_u64` 把数字从 `rsp+20` 开始写，
最后一位覆盖了刚放好的换行，每个数字都粘在下一行上（`T6 dlopen count =
3851g6_test: =PASS=`）。数字现在从 `rsp+19` 开始。修复后：`hello from userspace` 独占
一行，`T6 dlopen count = 3896` 后面换行（`ki/after-clean-verify.log`）。

### KI-WP11B-32（WP-11b-fix3，对 WP-11b-fix2 的记录；对后续包的规范）：提交 `96b998da5` 没有自己的 CI run——它是“无法核实”，不是已测

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

事实（`evidence/wp-11b-fix2/release/ci-granularity.txt`，GitHub API
`actions/runs?branch=main` 与本机 `git reflog show origin/main`）：fix2 的基点之后有
18 个提交，每次推送各推一个提交。平台为其余 17 个提交各建了一个 run，全部
`completed/success`；`96b998da5`（只改门禁工具脚本 `tools/l1_regression_ush.py`、
`tools/run_fix4_regression.py`、`tools/boot_l1_gate.py`、`tools/test_strict.sh`——
没有任何 CI 步骤会运行的文件）**没有以它为头的 run**，本机远端跟踪引用的 reflog 里
也没有它的条目，也就是没有任何一次成功的推送把跟踪引用移到这个提交上。那次推送
是否到达过远端、平台为什么没有建 run，**无法核实**——不把它当作平台的行为，也不把
这个提交当作“已测”。它的内容随后续提交进入了树，之后的 run（`b4525904c` 起）是在
包含它的树上跑的，但以它为头的状态没有单独验证过。fix2 的 Release 正文原先写的是
“那次推送平台没有建 run——这是平台的行为”，与上面的事实不符，已改正（只改正文，
资产与 Tag 不动；记录在 `release/release-body-patch-497265711.txt`）。

规范（后续每个包都遵守）：推送一次只推一个提交，两次推送之间至少间隔 60 s，上一次
推送返回后才推下一个；每次推送后用 API 确认以该提交为头的 run 已建立并记下它的
编号；没有 run 的提交必须标注“无法核实”，不得视为已测。fix2 自己没有做到间隔
（前六次推送相隔 5–10 s）。

本包自己的记录（`evidence/wp-11b-fix3/release/push-log.txt`、`ci-granularity.txt`）：
规则做到了一半，如实记下。五次提交推送各推一个提交（每次 `git push <sha>:refs/heads/main`，
上一次返回后才推下一次），相邻三次成功推送在本机 reflog 里相隔 67 s、180 s、77 s，
均不小于 60 s；每次推送后用 API 确认以该提交为头的 run 已建立并记下编号。
**例外：`153e60841` 没有自己的 run——“无法核实”，不视为已测。** 它那次推送在网络层
失败（`the remote end hung up unexpectedly`，git rc=1；随即查询远端仍是 `88462738b`，
那次推送没有任何东西到达），而当时用的推送脚本在失败后没有停下，继续推下一个提交：
第四次推送（`bc5cbb193`）一次带上了两个提交。已知的全部事实是：`bc5cbb193` 的 run
（51866850600，success）在包含它的树上运行；该提交只改文档、网站数据、证据、
KNOWN_ISSUES 与一个没有 CI 步骤调用的审计脚本（`tools/audit/verify_presentation.sh`）；
以它为头的状态没有单独验证过。已推送的历史不改写（把 main 退回去再逐个重推属于改写
已发布历史，需要维护者决定）；本机的推送脚本已改为失败即停。其余四个提交各有一个
run，均为 success：`50bd03910` 51866399874、`88462738b` 51866519867、`bc5cbb193`
51866850600、`968729169` 51866989865。变基之前对四个旧提交的推送全部被远端拒绝
（non-fast-forward），没有任何东西到达远端，也就不存在 run。

### KI-WP11B-33（WP-11b-fix3，已完成）：fix2 的启动验收串口日志移出仓库进入本地归档；索引保留

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

fix2 的两次启动验收（200 次连续启动，然后 8 个并行循环下 200 次）把 400 份串口
日志（5,179,129 字节）提交进了仓库（`evidence/wp-11b-fix2/boot/`）。本包把它们
移出工作树（`git rm`；不重写历史，blob 仍留在 fix2 tag 之前的提交里可达），逐启动
的分类仍在原来的两个 `census.txt` 里，索引是
`evidence/wp-11b-fix2/boot/acceptance-logs-ARCHIVE.md`（逐份的大小与 sha256）。
完整的一套原样（不压缩地逐字节）归档在 `wp-11b-fix2-boot-acceptance-logs.tar.gz`
（128,851 字节；sha256
`28d25ebb6b98734943e13d710f125903ee7d2ad2977fa6c747f2dd1964d727de`），位置是
WP-11b-fix3 的交付目录 `download/WP-11b-fix3/evidence-archive/`（交付机本地，不
发布）；旁边的 `.SHA256SUMS` 列出每一份日志的 sha256。归档时逐个成员回读并与树内
文件比对（0 处不一致）。往后的证据提交照此精简：提交结论行、摘要与索引，成批的
原始日志归档到交付目录并在索引里写明位置与校验值。

### KI-WP11B-34（WP-11b-fix3，已完成）：fix2 的故障注入工具已成为树内正式工具，并带用法文档

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

fix2 为找“启动后没有 L1 程序”的第二个根因（KI-WP11B-13 第 3 点：IDE 通道仍在
复位时模拟器丢弃了一次选盘写入）写了几个本地辅助工具，它们留在仓库之外，复现
不了。本包把它们提升为正式工具 `tools/boot_inject/`：`evn_delay.c`（`LD_PRELOAD`
垫片，延迟 QEMU 主循环的 eventfd 唤醒——“晚到的宿主机”）、`injection_matrix.sh`
（在构建 659 的未修树与修复后的树上各注入 8 个延迟，1.5 ms 到 300 ms）、
`injection_evidence.sh`、`trace_excerpt.py`，以及 `README.md`（注入的是什么、怎么
跑、读什么、它不是操作系统的改动、代码是自写的、没有取自 QEMU）。README 里的数字
是 fix2 那次矩阵的实测：未修的构建在全部 8 个延迟上 NO MEDIUM，修复后的构建在
全部延迟上正常启动（`evidence/wp-11b-fix2/boot/`）。往后的回归可以在任何构建上
重跑这个矩阵。

### KI-WP11B-35（WP-11b-fix3，对 fix2 措辞的更正）：被丢弃的选盘读回的是 0xFF/0xFF，而非“签名 0/0”

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

fix2 的提交说明 `8f8d3c2b1`、Release 正文与 KNOWN_ISSUES 的 KI-WP11B-13 第 3 点都
写成“探测读到空单元的寄存器：签名 0/0”。跟踪（`boot/injection/trace-build659-3000us.txt`）
里带驱动的那条通道两次选盘读回的都是柱面寄存器 0xFF/0xFF——全 1，既不是 ATA 的
0/0，也不是 ATAPI 的 0x14/0xEB；0/0 是一条完全没有驱动器的通道的回答（0x1f4/0x1f5）。
本包按跟踪更正了三处：驱动注释（`drv_storage_ata.c`）、本文件的 KI-WP11B-13 正文
（标明更正）、fix2 的 GitHub Release 正文（只改正文，资产与 Tag 不动；变更记录在
`evidence/wp-11b-fix3/release/release-body-patch-497265711.txt`），以及 fix2 的历史页
（`docs/history/3-0-0-wp-11b-realtek-wired-nic-fix2.md`；该 Release 没有中文页）里引用的同一句话。
根因、修复与验证不受影响。

### KI-WP11B-36（WP-11b-fix3，发现并修复——KI-WP11B-29 的流程根因）：镜像从未重新生成，因为发行流程从未跑过它

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

KI-WP11B-29 在 fix2 收尾时只处理了症状（手工重新生成一次镜像）。本包找到了流程
根因：`tools/gen_api_docs.py` 里英文镜像的同步写在 `if args.pages:` 之下，而发行
流程为了避免 KI-WP10D-07 的“清掉 303 个真实命令页”从不开 `--pages`——于是发行流程
里的每一次 `gen_api_docs.py` 都重新生成数据文件、却从不碰 `docs/root/`。修复：镜像
同步改在 `--md` 之下（发行流程本来带这个开关），`ROOT_DOCS` 加入 `MANIFEST.md`；
`tools/build_release.sh` 第 5 步依次跑 `gen_api_docs.py --md`、`gen_manifest.py`
（MANIFEST 的目录树、版本段与行数段改为生成，原先是 `src/L0/` 时代的旧树与
“275 programs / 158,934 lines”）、`tools/docs/gen_zh_root.py`（中文镜像）与历史各面
的生成器；`website/build.sh` 在同步文档之前对生成物做 `--check`（过期即退出 2）。
同一处的第二个缺陷：`gen_api_docs.py` 的运行时交叉核对按旧格式解析注册表清单的行
（“  名字  [标签]”且行尾无其它字符），而 fix1 起的实测清单每行带一句提示，于是只
匹配到 1 行、核对形同虚设（“capture lists 1”）；现在按实际行格式解析，
`capture lists 316 (declares 316); MISSING in v2: none`。

### KI-WP11B-37（WP-11b-fix3，发现并修复）：官网带着旧发行版本的静态数字

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

官网是手写的静态数字，随发行变化时没人改：首页 `313 registered; 8 hidden`（事实：
316 个注册表程序，隐藏 0），统计带 303 条命令（事实 327），架构页“20 services /
223 ops”（事实 239）与“38 drivers”，下载页一块写着 `2.2.0` 的“stable”面板实际
指向当前 Release，OCSE 卡片“4.9 MiB，最后切自 WP-l1apps-merge”，README “300
programs”。本包把数字改为数据驱动：`website/assets/site-data.js` 的 `stats` 与
`l1svc` 由 `tools/update_website.sh` 从 `build/fact-source.json` 写入，
`i18n.js` 的中英文案用 `{stats.*}` / `{svc.name}` 占位符（110 处），`app.js` 运行时
解析、`tools/site_resolve_stats.py` 构建时解析；五个门面页的静态回退文案与英文
词典对齐（48 处，无 JavaScript 的访问者与爬虫读到的也是同一组数字）。门：
`tools/audit/verify_website_facts.sh` 重建事实源并对站点数据、版本/构建号、门面源
文件、构建产物、两种语言的 Markdown 面、历史各面、词典与命令页、（`--online`）部署
后的站点逐项对账，写出对账表 `reconciliation.md`；有理由的例外登记在
`tools/audit/website_facts_allow.json`（10 条，各带上下文）。文档一侧同样的旧数字
（函数词典、接口词典、架构页、README 镜像等，两种语言）一并改正。对账表与逐项
结果在 `evidence/wp-11b-fix3/website/`。

### KI-WP11B-38（WP-11b-fix3，发现并修复）：三个 Release 没有历史页，手写的历史索引与事实不符

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

(1) WP-10c-fix1、WP-10d、WP-11a 三个已发布 Release 没有历史深度页（两种语言都
没有）；本包按同样的事实源补齐（`docs/history/` 与 `docs/zh/history/` 各三页：版本、
日期、Release 链接、逐字的 Release 正文、证据、带 API 摘要值的资产表；没有归档
截图的地方明说没有）。写 10c-fix1 那一页时发现的四处不一致记在 KI-WP11B-40。
(2) 历史索引是手写的：EN 索引三处各说一个数（“共 123 个版本”、“共 119
页”、“118 页”），而磁盘上有 126 页、Releases API 有 118 个已发布 Release（全部有
页）；侧边栏“December 2026 (11)”下面列着 12 条；
`current-release.md` 停在旧版本；站点的 `history-data.js` 缺 9 个已发布 Release、
有 3 个重复版本与 2 个错误日期。现在全部是生成的：`tools/audit/fetch_release_index.py`
（`docs/data/releases.json`）→ `tools/gen_history_data.py`（`history-data.js`，
每个已发布 Release 一行，最新在前）→ `docs/history/`、`docs/zh/history/` 的深度页 →
`tools/gen_history_index.py`（索引页、指针页、侧边栏模块）；两个 `--check` 都是门，
发行流程与 `website/build.sh` 都跑。

### KI-WP11B-39（WP-11b-fix3，对一份 fix2 报告的更正）：fix2 报告中关于 Token 事故的说法有误

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

fix2 结项报告（`docs/reports/WP-11b-fix2-结项报告.md` §九）关于 Token 的两句话不对：
它说推送期间被 `ps` 带参数抓到的是 Token 的“前约 20 个字符”，并说“它没有进入任何
文件”。本包核对后的事实：那次输出里的是一段 61 字符的 base64（解码 45 字节），
内容是 `x-access-token:` 加 Token 前 30 个字符——全部落在公开前缀（34 个字符）
之内；59 个字符的私密尾部在所有文件里都没有出现；这段输出落在本机会话的任务输出
文件里（不在任何仓库内）。本包在 fix2 报告里加了一段勘误（标明日期与更正内容），
不改原报告的其余文字。结论不变：私密部分没有进入任何仓库、任何远端。

处置（本包）：本机使用的两个推送辅助脚本（不在仓库内）不再把认证头放在 git 的命令行
上，改由该 git 进程的环境传入（`GIT_CONFIG_KEY_0` / `GIT_CONFIG_VALUE_0`，git ≥ 2.31）。
命令行参数对同一台机器上任何带参数的 `ps` 可见；环境变量只有同一用户（或 root）读
`/proc/<pid>/environ` 才看得到。本包的五次提交推送与标签推送都用改后的脚本，每次推送
只推一个提交、两次推送之间至少 65 s；推送进行期间不运行带参数的进程列表。

### KI-WP11B-40（WP-11b-fix3，写 10c-fix1 历史页时发现；不归本包改动）：WP-10c-fix1 的标签、Release 正文与资产互不一致

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

写 `docs/history/3-0-0-wp-10c-storage-scsi-sas-virtio-blk-fix1.md` 时对账发现：
(a) 标签指向的提交是资产源提交的父提交——资产是修复提交构建的，而标签打在它
之前；(b) Release 正文写的是 build 599 / 33 / 33，而资产的实际构建号是 601；
(c) 正文点名的六份运行日志从未提交进仓库，只有 `l1_reg_fix1.out`（33/33）在；
(d) 资产 `.iso.sha256` 与 ISO 实际的 sha256 一致（125 字节）。已发布的 Tag 与资产
不在本包范围内，我没有移动标签、没有改动那份 Release 的正文或资产——它们是已经
发布出去的东西；这里如实记录，由用户决定是否处理。那一页把这些按“发现时的原样”
写明了。

### KI-WP11B-41（WP-11b-fix3，未完成，如实写明）：中文各面仍然缺少的东西

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

如实记录、没有假装完成：(1) 历史：10 个已发布 Release 没有中文深度页（10a、10b、
fs-unification-rebase、vfs-real-root、legacy-tech-debt-cleanup、
lapic-and-iso9660-fix、happy-new-year-2027、11b、11b-fix1、11b-fix2；EN 索引页
列出这份清单，本包之后新增的 Release 都带两页）。(2) 已知问题：`docs/zh/root/KNOWN_ISSUES.md`
的 102 个条目都有中文标题；其中 33 条的源文本正文本身就是中文（KI-WP11B-22 起
的全部条目都在内），其余 64 条的正文是英文原文——每条上面有一行可见的标记
（“以下正文为英文原文”），生成器的报告逐文档计数（`evidence/presentation-audit/zh-mirror-report.txt`）。
根文档其余各页已全译（README 8/8、ARCHITECTURE 8/8、FAQ 9/9；BUILDING 14 条里
13 条、CONTRIBUTING 14 条里 13 条，各剩一条只有标题的容器条目：`## Linux` 与
`## Development flow`，它们的正文为空、子条目已全译）。正文翻译量大，
没有塞进本包；译文写进 `tools/docs/zh_root_tm.json`，不写进生成的镜像。

### KI-WP11B-42（WP-11b-fix3，未修复——一项已写明的范围决定）：用户地址空间仍与内核共享已拆分的页表

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

KI-WP11B-27 文末记下的一处，fix2 报告 §十五 列为未修项；本包逐项处理时的结论如下。
现象（读代码所得，KI-WP11B-27）：内核地址空间里，每个内核线程栈的守护页所在的
2 MiB 大页被拆成 4 KiB 页表（`core_sched.c`，`mem_vmm_split_huge_page()`）；之后创建的
用户地址空间按值复制内核的 PD0，与内核共用同一张页表。于是落在这样一个 2 MiB
区域内的用户映射，其页表项会写进内核正在使用的页表。fix2 没有复现任何故障：一次
9 个程序的检查里空闲页数前后相同。本包没有改动它，原因是范围与风险：要消除共享，
需要让每个用户地址空间对这些区域持有自己的页表副本，并在创建、exec、fork、销毁各
路径上同步——这是 VMM 的结构性改动，不是一次修复；在没有失败用例的情况下动它，
风险大于收益，也超出本补充包的范围（规格 4.3：“确实无法修复或属范围外的，说明
原因并记入 KNOWN_ISSUES.md”）。本包对它的全部诚实结论是：这是设计上的共享，已知，
没有在任何测试里造成过失败；本包没有新的测量，也没有新的结论。

### KI-WP11B-43（WP-11b-fix3，已发现并修复——口径改为匹配当前树里的生成数据块）：源码行数随上一次构建而变

<!-- 以下正文为英文原文：本条的中文译文尚未写入 tools/docs/zh_root_tm.json -->

发现过程：本包的发行构建（`tools/build_release.sh`）第 5 步写出的 `docs/data/stats.json`
是 208,906 行，而同一提交上手写的各处页面是 208,912 行。逐文件比对两棵树，唯一
不同的文件是 `ocos/kernel/solib_data.h`——内嵌共享库 libfoo.so 的字节数组，每次构建由
`tools/build_solib.py` 重写：仓库里的副本 861 行（库 13552 字节），发行工作树里重新
生成的副本 855 行（13456 字节）。也就是说，这个文件被算进了“源码行数”，而它的内容
取决于这棵树最近一次是怎么构建的。两次构建的库为何相差 96 字节，没有查
（环境里编译器与链接器路径不同是可能的原因）；把它排除之后，这个差异不再影响任何
数字。

再往下查：口径的注释写的是“生成的数据块不计入（字体、拼音、启动镜像数据文件是
机器生成的，不是手写源码）”，但排除模式用的还是目录重构之前的文件名——
`chinese_font_data` 匹配不到 `svc_font_chinese_data.c`，`l0_i18n_data` 匹配不到
`core_lib_i18n_data.c`。共有六个生成数据块一直在口径之内，合计 13,243 行：
`ocos/services/font/src/svc_font_chinese_data.c` 9582、`ocos/kernel/core_lib_i18n_data.c`
2403、`ocos/kernel/solib_data.h` 861、`ocos/kernel/core_console_font_data.c` 271、
`ocbl/efi/ocbl_font_data.c` 110、`ocos/kernel/core_i18n_lang_data.c` 16。README 写着
“不含生成的数据块”，而这 13,243 行生成数据一直算在里面——这句话此前并不成立。

修复：`tools/gen_api_docs.py` 的 `STAT_EXCLUDE` 改为匹配当前树里的名字（加上
`font_chinese_data`、`console_font_data`、`ocbl_font_data`、`lib_i18n_data`、
`i18n_lang_data`、`solib_data`）。两个手写的声明头（`core_boot_grubdata.h`、
`ocire/ocire_cn_font_data.h`）是源码，仍然计入。结果：**195,669 行、896 个文件**；
未构建的检出、构建之后的主树、发行工作树三处枚举相同（逐目录比对过）。`stats.json`
的说明字段改为由 `STAT_DIRS` 生成，并写出被排除的生成文件数（15：`generated/` 目录
里的加上按名字排除的）。README 及中文镜像、FAQ、文档索引、INTERFACES、MANIFEST、
网站数据都按这个数字更新；`tools/audit/verify_website_facts.sh` 新增 S 节，每次运行
都重新枚举，`stats.json` 与树不一致即 FAIL，核对时用树的数字而不是文件的数字。
更早的包（fix2 及以前的历史页、报告、发行说明）里的行数是用旧模式数的，含这
13,243 行；它们是当时的记录，没有回改。

顺带修掉的一个坑：不带 `--l1-registry` / `--help-capture` 运行 `tools/gen_api_docs.py`
会把 327 行的 `docs/data/commands.json` 覆盖成 9 行（本包里真发生过一次，从提交里
恢复）；现在生成器拒绝这种降级覆盖（`make api-docs` 与发行流程都带这两个参数）。
