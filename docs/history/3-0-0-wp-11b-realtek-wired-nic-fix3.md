---
title: "v3.0.0-WP-11b-realtek-wired-nic-fix3 — Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix3 (build 677)"
---

# v3.0.0-WP-11b-realtek-wired-nic-fix3: Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix3 (build 677)

| | |
|---|---|
| **Version** | `v3.0.0-WP-11b-realtek-wired-nic-fix3` |
| **Build** | **677** (derived: the tag commit `968729169` has `git rev-list --count` 656, + 21 = 677; the Release name carries the same number) |
| **Date** | 2026-12-25 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-11b-realtek-wired-nic-fix3 |
| **Assets** | 4 (listed below with digests) |

## Summary

Third supplementary package of 3.0.0-WP-11b-realtek-wired-nic. It closes the three kernel items fix2 had recorded as open, each with a measured root cause:

- **A bounded wait inside a syscall ends on time (KI-WP11B-24).** A syscall runs with interrupts masked and the timer tick stands still inside it; `g6_test` T8 (a TCP connect to a host that never answers) returned after 74.95 s on the fix2 tree and returns after 2884-2888 ms now: every bounded wait of the network stack is also bounded by the TSC wall clock. Enabling interrupts around the syscall bodies was tried first and is not in the tree (the booted shell stopped taking typed input in 2 of 40 and 1 of 55 boots); the mechanism of that hang was not captured.
- **`fork` inherits the mmap region table (KI-WP11B-23)** (`g6_test` T2, new).
- **The `sshd` that never printed `listening` was a yield orphan race (KI-WP11B-28)**: the two queue steps of `core_sched_yield` are one `cli` window now, and a scheduler self-test runs at every boot.
- **Two test-side defects (KI-WP11B-30, -31)**: `g6_test` T5 is re-runnable within one boot; `hello` and `print_u64` print their newlines.

The website and the documents say what the code enumerates (KI-WP11B-36, -37, -43): 327 distinct commands (316 registry programs + 12 ush built-ins), 0 hidden, 239 L1SVC ops in 20 categories, 195,669 lines across 896 files - the line caliber had counted six generated blobs (13,243 lines) since a restructure. `tools/audit/verify_website_facts.sh` reconciles 218 checks against the enumeration. The history index, the website history rows and the Chinese mirrors of the root documents are generated (KI-WP11B-29, -36, -38); WP-10c-fix1, WP-10d and WP-11a have deep pages in both languages. The injection aids are in `tools/boot_inject/` (KI-WP11B-34); the 400 fix2 boot-acceptance serial logs left the tree for a local archive (KI-WP11B-33).

**Verified on QEMU only**: `rtl8139` dynamically, the four-track matrix on pc and q35. Every other Realtek family, MSI/MSI-X and the four-queue + RSS path are source-reviewed only and 真机待验; nothing of this package ran on real hardware. Stated and not fixed: KI-WP11B-41 (64 known-issue bodies and 10 Releases without a Chinese page), KI-WP11B-42 (shared split page tables, a scope decision), KI-WP11B-40 (the WP-10c-fix1 tag, the maintainer's to decide).

## Gates on the release build

- `tools/build_release.sh`: ALL GATES PASSED (clean build, reproducible check, BIOS + UEFI boot gates, placeholder gate).
- Four components rebuilt from scratch on the tagged tree: `make all`, `ocbl-bios`, `ocse-elf`, `ocire-kernel`, 0 errors and 0 warnings each; the rebuilt ISO is byte-identical to the staged one (`evidence/wp-11b-fix3/release/iso-rebuild-compare.txt`).
- Regression chain on the release ISO (`evidence/wp-11b-fix3/release-chain/summary.txt`): L1 battery 33/33 on pc, q35 and `rtl8139`; strict matrix, four tracks GREEN; full gate 35/35 on e1000 and on `rtl8139`; 64 MiB and 4 x 16 MiB throughput with 100% byte verification; HTTPS 8/8; SSH 5/5; `dhtest` 5/5.
- Boot probe on the release ISO: 40 boots, `hello` and `uname -a` on each (`evidence/wp-11b-fix3/release/boot-probe-677.txt`).

## Release notes (verbatim from the GitHub Release)

> Copied unchanged from the Release named above; only the heading levels were demoted so that they nest under this page.

### Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix3

Build **677** (derived: `git rev-list --count HEAD` = 656 at the release commit `968729169`, + 21; not hand-written).

Third supplementary package of 3.0.0-WP-11b-realtek-wired-nic. It closes the three kernel items fix2 had recorded as open, each with a measured root cause, and it makes the website and the documents say what the code enumerates. Every number below comes from the evidence under `evidence/wp-11b-fix3/`; the closing report with the root causes is `docs/reports/WP-11b-fix3-结项报告.md`.

### What was fixed, each with a measured root cause

1. **A bounded wait inside a syscall ends on time (KI-WP11B-24).** `int 0x80` is an interrupt gate: a syscall runs with interrupts masked and the timer tick stands still inside it, so the waits of the network stack that were bounded by ticks alone neither completed nor timed out while a reply did not come. `g6_test` T8 (new in this package: a TCP connect to a host that never answers, measured in user mode against the TSC) returned after **74.95 s** on the fix2 tree for a budget of about 3 s, with the whole system stalled meanwhile. Every bounded wait of the network stack (14 loops and the 1 s cadence of the SYN re-send) is also bounded by the TSC wall clock now (`driver_tsc_deadline_ms()`); T8 returns after **2884 / 2885 / 2888 ms** in three runs. Enabling interrupts around the syscall bodies was tried first and is not in the tree: with it the booted shell stopped taking typed input in 2 of 40 and 1 of 55 boots (0 of 40 without it; 40 of 40 normal on the final build). The mechanism of that hang was not captured; KNOWN_ISSUES.md records it as such.
2. **`fork` inherits the mmap region table (KI-WP11B-23).** The child's address space is a deep copy of the parent's, but its region table started empty, so `mprotect` / `munmap` on an inherited page failed (`g6_test: T2 child FAIL mprotect on inherited page`; T2 is new in this package). The table is copied with its cursors; a new `exec` still starts from `USER_MMAP_BASE` with an empty table.
3. **The `sshd` that never printed `listening` was a yield orphan race (KI-WP11B-28).** `core_sched_yield` re-queued the running task and popped the next one in two separate `cli` windows; a tick that landed between them saw a current task that was READY and on no queue, switched away from it, and the task was never scheduled again. The two steps are one window now, and a scheduler self-test runs at every boot (it forces a tick inside the window; on a build with the fix reverted it reports `FAIL`, on this build `OK`). That this race caused the fix2 observation is an inference: that log holds no scheduler trace that separates the race from host load; the race, its failure shape and its fix were measured.
4. **Two test-side defects (KI-WP11B-30, -31).** `g6_test` T5 was not re-runnable within one boot (its own `mkdir` failed on the directories the first run left behind); `hello` printed no newline and `print_u64` overwrote its own. `g6_test` now passes three times in a row in one boot (24 `=PASS=`, 0 FAIL each).
5. **The figures of the website and the documents come from the code enumeration (KI-WP11B-36, -37, -43).** 327 distinct commands (316 registry programs + 12 ush built-ins, `help` counted once), 0 hidden, 239 L1SVC ops in 20 categories, 195,669 lines across 896 files. The source-line figure needed a repair of its own: the caliber's exclusion pattern still named pre-restructure files, so six generated blobs (13,243 lines, among them the 9,582-line font table) were counted, and one of them is rewritten by every build, so the total differed between a built and an unbuilt tree. The stale static figures ("313 registered; 8 hidden", "303 commands") are gone; `tools/audit/verify_website_facts.sh` reconciles every figure of the website, the built site, the documents in both languages, the history and the dictionaries against the enumeration (218 checks, one of them re-enumerating the tree), and its failure stops the presentation audit.
6. **History and mirrors are generated (KI-WP11B-29, -36, -38).** The history index, the website's history rows, the pointer page and the Docs sidebar come from the Releases API; WP-10c-fix1, WP-10d and WP-11a have deep pages in both languages; the Chinese mirrors of the root documents are built from the root files through a translation memory (every entry titled; 64 known-issue bodies remain English under a visible marker, KI-WP11B-41). The release flow generates all of it (`tools/build_release.sh` step 5) and refuses a stale index.
7. **Release process.** The injection and reproduction aids are in `tools/boot_inject/` (KI-WP11B-34); the 400 fix2 boot-acceptance serial logs left the tree for a local archive, index kept (KI-WP11B-33); the CI granularity of fix2 is recorded and the rule for later packages written (KI-WP11B-32); the fix2 Release body no longer says "签名 0/0" - its assets and tag were not touched (KI-WP11B-35); the README carries the maintainer's note instead of a status notice.

### What is verified and what is not

Verified dynamically on QEMU's `rtl8139` model (and the four-track matrix on pc and q35). **Every other Realtek family, MSI/MSI-X delivery, the four-queue + RSS path are source-reviewed only and 真机待验 (pending verification on real hardware)**; nothing in this package was run on real hardware. The other drivers' wait paths were not checked one by one against KI-WP11B-24 (the network stack and the AHCI wait were). The first KI-24 attempt's hang has no root cause. User address spaces still share the kernel's split page tables (KI-WP11B-42, a stated scope decision). The WP-10c-fix1 tag, its Release body and its assets disagree (KI-WP11B-40); that is the maintainer's to decide. Ten published Releases still have no Chinese deep page (KI-WP11B-41).

### Gates on the release build (677)

| Gate | Result |
|---|---|
| Release build (`tools/build_release.sh`) | **ALL GATES PASSED**: clean build, reproducible check PASS (ELF byte-identical over two clean builds), BIOS + UEFI boot gates PASS (an L1 program run and the release in `uname` on each), placeholder gate PASS. Its `--deep` option was not used: the regression chain below ran the deep gates and everything else on the release ISO |
| Four components, each rebuilt from scratch on the tagged tree | `make all`, `ocbl-bios`, `ocse-elf`, `ocire-kernel`: **0 errors, 0 warnings** each; the rebuilt ISO is byte-identical to the staged one |
| L1 battery (strict verdicts) | **33/33** on pc, on q35 and on `rtl8139` |
| Full regression gate (strict) | **35/35** on e1000 and on `rtl8139` |
| Strict start matrix | **BIOS + UEFI x pc + q35, all four tracks GREEN**, L1 program run on each |
| Throughput on `rtl8139` | 64 MiB single stream and 4 streams x 16 MiB, **100% byte verification** each |
| Upper protocols | DHCP, ARP, DNS, ICMP, HTTP pass; HTTP body 17943 of 17943 bytes; **UDP checksum valid on 12 of 12 datagrams each way**; TCP: SYN re-send and loss recovery against the local lossy peer |
| HTTPS E2E | **8/8 PASS** |
| SSH E2E, factory-fresh config volume | **5/5 PASS** |
| `dhtest` | 5/5 |
| Boot probe on the release ISO | **40 of 40** boots normal: `hello` and `uname -a` (naming the release) on each |
| `help -a` on the release ISO | identical, line for line, to the listing the command pages and the dictionaries were generated from (316 programs) |

### CI

Every push command of this package pushed one commit (`git push <sha>:refs/heads/main`), the next push started only after the previous one had returned, and the three intervals between consecutive successful pushes were 67 s, 180 s and 77 s (the local reflog of the remote-tracking ref; the record is `evidence/wp-11b-fix3/release/ci-granularity.txt`). Five commits follow the base `06cbe772a`. **One of them has no run of its own: `153e60841` - it is 无法核实 (cannot be verified), not tested.** Its own push failed at the network level (`the remote end hung up unexpectedly`, git rc=1; the remote was asked at once and still held the previous commit, so nothing of that attempt reached it), and the push script of that time did not stop: the push of `bc5cbb193` carried both commits. What is shown: the run of `bc5cbb193` (51866850600, success) covers a tree that contains it, and the commit changed no file that CI builds or runs (documents, website data, evidence, KNOWN_ISSUES.md and one audit script no CI step calls); the state with that commit as its head was not verified separately. The pushed history is not rewritten; the script stops on a failed push now. The other four commits have a run each, all `success` when this Release was created: `50bd03910` 51866399874, `88462738b` 51866519867, `bc5cbb193` 51866850600, `968729169` 51866989865. Before the rebase onto the maintainer's two commits, four pushes of the pre-rebase commits were all rejected (non-fast-forward); nothing reached the remote and no run exists for them (the push log keeps that sequence). The tag was pushed once, 21 s after the last commit push had returned (a tag push starts no workflow run).

### 中文摘要

3.0.0-WP-11b-realtek-wired-nic 的第三个补充整改包。它把 fix2 记为未修的三项内核问题逐项修掉，每项都有实测的根因；并让官网与文档只说代码枚举出来的数字。下面的数字都来自 `evidence/wp-11b-fix3/`，根因分析见结项报告 `docs/reports/WP-11b-fix3-结项报告.md`。

1. **系统调用里的有界等待按时结束（KI-WP11B-24）。** `int 0x80` 是中断门：系统调用在屏蔽中断下运行，定时器 tick 在其中不走，网络栈里只以 tick 计时的等待在回复不来时既不完成也不超时。本包新增的 `g6_test` T8（对沉默主机做 TCP connect，用户态用 TSC 计时）在 fix2 的树上 **74.95 s** 才返回（预算约 3 s），其间整个系统停住。现在网络栈每一处有界等待（14 处循环加 SYN 重发的 1 s 节拍）同时受 TSC 墙钟约束；T8 三次返回时间为 **2884 / 2885 / 2888 ms**。先试过在系统调用体前后开中断，那次改动不在树里：开着它，启动后的 shell 在 40 次启动里有 2 次、55 次里有 1 次不再接受键入（关掉它 0/40；最终构建 40/40 正常）。那次挂起的机理没有抓到，KNOWN_ISSUES.md 如实写明。
2. **`fork` 继承 mmap 区表（KI-WP11B-23）。** 子进程地址空间是父进程的深拷贝，区表却是空的，对继承的页做 `mprotect` / `munmap` 会失败（`g6_test: T2 child FAIL mprotect on inherited page`，T2 为本包新增）。现在连同游标一起复制；新的 `exec` 仍从 `USER_MMAP_BASE` 与空表开始。
3. **`sshd` 从不打印 `listening` 是一次 `yield` 的孤儿竞争（KI-WP11B-28）。** 把自己重新排队和弹出下一个任务原是两个 `cli` 窗口，中间落下的一个 tick 看到“READY 却不在任何队列上”的 current，切换走后它再也不会被调度。两步现在是一个窗口，每次启动跑一次调度器自测。它就是 fix2 那一次——这是推断：那份日志没有能区分竞争与宿主机负载的调度器痕迹；竞争本身、失败形态与修复都是实测的。
4. **两处测试自身的缺陷（KI-WP11B-30、-31）。** `g6_test` T5 同一次启动里不能重跑；`hello` 不打印换行、`print_u64` 覆盖自己的换行。修复后 `g6_test` 同一次启动连跑三次，各 24 个 `=PASS=`、0 个 FAIL。
5. **官网与文档的数字来自代码枚举（KI-WP11B-36、-37、-43）。** 327 条命令（316 个注册程序 + 12 个 ush 内建，`help` 只算一次）、隐藏 0、239 个 L1SVC 操作、20 个类别、195,669 行、896 个文件。源码行数本身修了一处口径：排除模式写的还是重构前的文件名，六个生成数据块（13,243 行，含 9,582 行的字体表）被算了进去，其中一个每次构建都会重写，于是建过的树与没建过的树总数不同。过期的静态数字（“313 registered; 8 hidden”、“303 条命令”）已清除；`tools/audit/verify_website_facts.sh` 把官网、构建产物、两种语言的文档、历史页与词典的每个数字同枚举对账（218 项，其中一项重新枚举源码树），它不过，展示审计就不过。
6. **历史与镜像改为生成（KI-WP11B-29、-36、-38）。** 历史索引、官网历史行、指针页与 Docs 侧栏来自 Releases API；WP-10c-fix1、WP-10d、WP-11a 有了两种语言的深度页；根文档的中文镜像由根文件经翻译记忆生成（每条都有中文标题；64 条已知问题的正文仍是英文，带可见标记，KI-WP11B-41）。发行流程生成这些内容（`tools/build_release.sh` 第 5 步），索引过期即拒绝。
7. **发行流程。** 注入与复现工具进 `tools/boot_inject/`（KI-WP11B-34）；fix2 的 400 份启动验收串口日志移出仓库、保留索引（KI-WP11B-33）；fix2 的 CI 粒度记录在案、后续规范已写（KI-WP11B-32）；fix2 的 Release 正文不再写“签名 0/0”，资产与标签未动（KI-WP11B-35）；README 按维护者的批注不再放状态通告。

**CI**：本包每次推送只推一个提交，上一次返回后才推下一次，相邻成功推送的间隔为 67 s、180 s、77 s（记录在 `evidence/wp-11b-fix3/release/ci-granularity.txt`）。基点 `06cbe772a` 之后共五个提交。**其中 `153e60841` 没有自己的 run——无法核实，不视为已测。** 它那次推送在网络层失败（`the remote end hung up unexpectedly`，git rc=1；随即查询远端仍是上一个提交，那次推送没有任何东西到达），而当时的推送脚本没有停下：`bc5cbb193` 那次推送一次带上了两个提交。已知的是：`bc5cbb193` 的 run（51866850600，success）在包含它的树上运行，该提交没有改动 CI 会构建或运行的文件（文档、网站数据、证据、KNOWN_ISSUES 与一个没有 CI 步骤调用的审计脚本）；以它为头的状态没有单独验证过。已推送的历史不改写；脚本现在失败即停。其余四个提交各有一个 run，建本 Release 时均为 success：`50bd03910` 51866399874、`88462738b` 51866519867、`bc5cbb193` 51866850600、`968729169` 51866989865。变基到维护者那两个提交之前的四次推送全部被拒（non-fast-forward），没有任何东西到达远端，也就没有 run（推送日志保留了那一段）。Tag 只推了一次，在上一次提交推送返回 21 s 之后（Tag 推送不触发 run）。

**只在 QEMU 的 `rtl8139` 模型上做了动态验证**（四轨矩阵在 pc 与 q35 上）；其余 Realtek 家族、MSI/MSI-X、四队列 + RSS 只做了源码级核对，**真机待验**；本包没有任何一项在真机上跑过。其它驱动的等待路径没有针对 KI-WP11B-24 逐个核对（网络栈与 AHCI 的等待核对了）。第一次修 KI-24 的那版挂起没有根因。用户地址空间仍与内核共享已拆分的页表（KI-WP11B-42，已写明的范围决定）。WP-10c-fix1 的 tag、Release 正文与资产互不一致（KI-WP11B-40），留给维护者决定。10 个已发布 Release 仍没有中文深度页（KI-WP11B-41）。

### 扩展接口

- `driver_tsc_deadline_ms()`（`ocos/drivers/time/drv_time_tsc.h`）：以 TSC 墙钟判断等待是否到期，屏蔽中断时照走；供驱动与服务里的有界等待使用。
- `core_sched_yield_selftest()`（`ocos/kernel/core_sched.h`）：调度器自测，每次启动运行。
- 工具接口：`tools/audit/verify_website_facts.sh`（`--online <base-url>` 复核已部署站点）、`tools/audit/fetch_release_index.py`、`tools/gen_history_data.py` / `tools/gen_history_index.py`（各带 `--check` 门禁）、`tools/gen_manifest.py`（`--check`）、`tools/docs/gen_zh_root.py` + `tools/docs/zh_root_tm.json`、`tools/boot_inject/`（`evn_delay.c`、`injection_matrix.sh`、`injection_evidence.sh`、`trace_excerpt.py`）。
- `g6_test` 的 T2（fork-mmap-inherit）与 T8（connect 超时）两项新测试。

### Assets

- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix3.iso` - bootable ISO (BIOS + UEFI)
- `ocse-3.0.0-WP-11b-realtek-wired-nic-fix3.iso` - install-environment ISO
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix3-update.tar.gz` - OTA update package
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix3-src.zip` - deterministic source zip (cut from the tag)

SHA256 digests of the four assets are in the asset digests of this release and on the download page.

## Evidence in this repository

- `evidence/wp-11b-fix3/` (the package's evidence; the directory counts are the files tracked at the time this page was written):

  - `evidence/wp-11b-fix3/ki/` (6 files)
  - `evidence/wp-11b-fix3/opening/` (1 files)
  - `evidence/wp-11b-fix3/precommit/` (2 files)
  - `evidence/wp-11b-fix3/release/` (21 files)
  - `evidence/wp-11b-fix3/release-chain/` (31 files)
  - `evidence/wp-11b-fix3/token-scan/` (3 files)
  - `evidence/wp-11b-fix3/website/` (1 files)
  - `evidence/wp-11b-fix3/screenshots/` (2 files)
- `evidence/wp-11b-fix3/release/ci-granularity.txt` - the CI granularity record of this package: every push named one commit, the next push started not before 65 s after the previous one; the record shows that one commit, `153e60841`, has no run of its own (its own push failed at the network level and the next push carried it) - it is 无法核实, not tested.
- `evidence/wp-11b-fix3/token-scan/report.txt` - the token trace scan (counts and paths only).
- `evidence/website-facts/reconciliation.md` - the fact reconciliation table of the verifier.

## Assets (Releases API, read on 2026-12-26)

| Asset | Size (bytes) | SHA-256 (Releases API `digest`) |
|---|---|---|
| `ocse-3.0.0-WP-11b-realtek-wired-nic-fix3.iso` | 5,249,024 | `d4265ad9f30f75f5657dfb95194fab27df2611afc0c461a9844f27d2f95386b7` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix3-src.zip` | 18,143,185 | `c7e9efebab362e9b4937e68d9966cc22288d8178f31b8377f2e9919bb244f36d` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix3-update.tar.gz` | 1,220,316 | `86ff64060bcf25706f8d43035d13f0ad14f78e9d34590d90a384f0c021c6c8d6` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix3.iso` | 10,332,160 | `5aad523d315edf7d5299adb53dc57dd11520e6a622e13279565a1176e43dad55` |

The ISO digest above is the digest of the staged asset the gates ran on and of the ISO the screenshots were taken from (`evidence/wp-11b-fix3/release/iso-rebuild-compare.txt`).

## Screenshots

`evidence/wp-11b-fix3/screenshots/shot-bios-677.png` (BIOS boot) and `evidence/wp-11b-fix3/screenshots/shot-uefi-677.png` (UEFI boot): taken with `tools/audit/reshoot_boots.py` from the release ISO (SHA-256 above) - a capture of this exact version, not of another build.

---

[← Back to the complete version archive](./index)
