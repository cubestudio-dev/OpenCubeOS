---
title: "v3.0.0-WP-11b-realtek-wired-nic-fix4 — Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix4 (build 688)"
---

# v3.0.0-WP-11b-realtek-wired-nic-fix4: Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix4 (build 688)

| | |
|---|---|
| **Version** | `v3.0.0-WP-11b-realtek-wired-nic-fix4` |
| **Build** | **688** (derived: the tag commit `45d2af1e9` has `git rev-list --count` 667, + 21 = 688; the Release name carries the same number) |
| **Date** | 2026-12-26 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-11b-realtek-wired-nic-fix4 |
| **Assets** | 4 (listed below with digests) |

## Summary

Fourth supplementary package of 3.0.0-WP-11b-realtek-wired-nic. Six items, each closed or registered with the reason it is not:

- **A user address space no longer writes the kernel's page tables** (`WP-11b-P0-42-user-as-shares-kernel-split-page-tables`, old KI-WP11B-42). The regions that hold the kthread stacks are split into 4 KiB tables before the first user process exists, and a user address space began from copies of the kernel's entries: inside such a region every map, unmap and protect of a process landed in the kernel's own table (measured: 224 USER leaves in the kernel's tables after `brk` growth to 0x700000, and a ring-3 probe read a kthread stack page). Now a creating walk copies a kernel-linked table before it writes, leaves mapped for a non-kernel address space are tagged as owned by it, and `fork` maps the child's pages through `mem_vmm_map_page()`; `vmkernelpt` reports 0 USER leaves after the fix and the probe's read faults.
- **Every recorded issue has one id** (`docs/dev/naming-nak.md`, chapter "Issue naming"): `135` issues in `docs/data/issue_ledger.json` when this page was written (127 at the release commit; rows 53 to 60 were added on `main` after the Release) - 92 Fixed, 25 Reserved, 10 Closed, 6 RealHW-Pending, 2 Env-Limit; 151 issues since 3.0.0-WP-11b-realtek-wired-nic-fix5 (2026-12-28) - 131 Fixed, 10 Closed, 6 RealHW-Pending, 3 Env-Limit, 1 Open entry; 107 of them had an old id and keep it. `tools/audit/issue_ledger.py` validates the ledger and answers to the old ids and the new ones.
- **WP-10c-fix1 is registered** (`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Reserved`): the tag, the Release body and the assets disagree; nothing published was touched. Retro-corrected in 3.0.0-WP-11b-realtek-wired-nic-fix5 (`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Fixed`): the tag, the Release body and the evidence now agree; the assets were not replaced.
- **The Chinese surfaces are complete** (old KI-WP11B-41): the known-issue bodies are translated, every history page has a Chinese page, and `tools/audit/zh_mirror_check.py` compares them entry by entry.
- **One line figure on every history surface**: it follows the fact source - 195,669 when the package started, 195,834 lines across 896 files after the release build of this version enumerated the tree with the KI-42 fix, and 196,782 lines across 898 files since 3.0.0-WP-11b-realtek-wired-nic-fix5 (+948 lines, +2 files against the previous fact source; `tools/audit/verify_history_line_caliber.py`: ALL MATCH).
- **The 21 download paths that the site clean-up of 2026-12-26 had removed are back in a history download area** (`downloads/archive/<version>/<asset>`, the same git blobs).
- **The 3.0.0-NAK draft Release is kept** and registered on its deep page as a draft. Deleted in 3.0.0-WP-11b-realtek-wired-nic-fix5 (the deep pages keep the record).

**Verified on QEMU only**: `rtl8139` dynamically, the four-track matrix on pc and q35. Nothing of this package ran on real hardware; the environment limits of the driver stay 真机待验. Reserved and not fixed, each with its reason: ledger rows 46 to 49, 51 to 55 and 60, and row 40 (WP-10c-fix1 - the maintainer's decision). All of them are closed since 3.0.0-WP-11b-realtek-wired-nic-fix5; the one open entry since then is ledger row 73.

## Gates on the release build

- `tools/build_release.sh`: ALL GATES PASSED (clean build, reproducible check, BIOS + UEFI boot gates, placeholder gate, site build).
- Four components rebuilt from scratch on the tagged tree: `make all`, `ocbl-bios`, `ocse-elf`, `ocire-kernel`, 0 errors and 0 warnings each; the rebuilt ISO is byte-identical to the staged one (`evidence/wp-11b-fix4/release/iso-rebuild-compare.txt`).
- Regression chain on the release ISO (`evidence/wp-11b-fix4/release-chain/summary.txt`): L1 battery 33/33 on pc, q35 and `rtl8139`; strict matrix, four tracks GREEN; full gate 35/35 on e1000 and on `rtl8139`; UDP checksum 12 of 12 each way; 64 MiB and 4 x 16 MiB throughput with 100% byte verification; HTTPS 8/8; SSH 5/5; `dhtest` 5/5; TCP SYN re-send and loss recovery.
- Boot probe on the release ISO: 40 boots, `hello` and `uname -a` on each (`evidence/wp-11b-fix4/release/boot-probe-688.txt`).

## Release notes (from the GitHub Release body; only the line-count line carries the site-wide caliber note)

> Copied from the Release named above; only the line-count sentence differs from the Release body (it adds the figure of the current fact source after the figure the Release stated); only the heading levels were demoted so that they nest under this page.

### Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix4

Build **688** (derived: `git rev-list --count HEAD` = 667 at the release commit `45d2af1e9`, + 21; not hand-written).

Fourth supplementary package of 3.0.0-WP-11b-realtek-wired-nic. Six items; each is closed, or registered with the reason it is not, and every number below comes from the evidence under `evidence/wp-11b-fix4/`. The closing report is `docs/reports/WP-11b-fix4-结项报告.md`.

### What was done

1. **A user address space no longer writes the kernel's page tables (`WP-11b-P0-42-user-as-shares-kernel-split-page-tables`, old KI-WP11B-42 - fixed).** The regions that hold the kthread stacks are split into 4 KiB tables before the first user process exists, and a user address space began from copies of the kernel's entries: inside such a region every map, unmap and protect of a process landed in the kernel's own table. Measured on the unfixed kernel: `brk` growth to 0x700000 (the `p0leak` shape) left the kernel's tables with 224 USER leaves, and a ring-3 probe read a kthread stack page after an `mprotect` that returned 0. Now a creating walk copies a kernel-linked table before it writes, leaves mapped for a non-kernel address space are tagged as owned by it, unmap / protect / is_mapped act on tagged leaves only, and `fork` maps the child's pages through `mem_vmm_map_page()`. After: `vmkernelpt` reports the kernel tables unchanged and 0 USER leaves (5 tables checked at 512 MiB, 13 at 1 GiB); the probe's read faults. The adjacent findings of the evaluation are recorded as rows 44 to 48 (44 and 45 fixed by the same change set; 46, 47, 48 Reserved: no failing case measured).
2. **Every recorded issue has one id (`docs/dev/naming-nak.md`, chapter "Issue naming", in English and Chinese).** `WP-<owner>-P<0..3>-<nn>-<slug>-<status>`, and `WP-<owner>_WP-<finder>-…` when another package found it; the status is the real-time status. `docs/data/issue_ledger.json` holds **127 issues** as of this tag: 88 Fixed, 21 Reserved, 10 Closed, 6 RealHW-Pending, 2 Env-Limit; 151 issues since 3.0.0-WP-11b-realtek-wired-nic-fix5 - 131 Fixed, 10 Closed, 6 RealHW-Pending, 3 Env-Limit and 1 Open entry; 107 of them had an old id (KI-WP10C/10D/11A/11B, K, P, O, PA, 06g1-catch-2) and keep it in the row and in the status line; none was dropped. `tools/audit/issue_ledger.py` validates the ledger against the page and the translation memory (`check`), answers to an old id and to a new one (`resolve`), prints the table (`table`, `--lang zh`) and rewrites the page (`sync`). KNOWN_ISSUES.md carries a status line under every heading and ids in its tables and bullets; the statuses were re-verified one by one (the host-test battery is 17 pass / 1 build-failed / 2 skipped today; KI-WP11B-13 is fully fixed since fix2).
3. **WP-10c-fix1 is registered and nothing published was touched (`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Reserved`, old KI-WP11B-40).** Rechecked read-only: the tag points at the parent of the rework commit; the Release body is the base package's text (build 599, L1 30/33) while the five assets are build 601 (the published ISO boots and prints build 601; the downloaded ISO's sha256 equals the asset digest); six logs named by the closing report and the commit message were never committed. It is recorded on its deep page in both languages; the tag, the body and the assets were not modified - the Releases API snapshots taken before and after this package are compared field by field in `evidence/wp-11b-fix4/wp10c-fix1/untouched-check.txt`.
4. **The Chinese surfaces are complete (old KI-WP11B-41 - closed).** The 64 known-issue bodies that were English are translated in `tools/docs/zh_root_tm.json` (16 abbreviated root-document entries were retranslated from the English); the ten Releases without a Chinese deep page have one - three translated from the English page (WP-11b, fix1, fix2; the quoted Release body stays verbatim with a full Chinese rendering after it), seven whose English body is Chinese already copied; `docs/zh/history/` holds a page for every page of `docs/history/` (127 = 127). `tools/audit/zh_mirror_check.py` compares the mirrors entry by entry - count, ids, status words, code spans, numbers, item counts, English prose: **ALL MATCH, 203 entries**. INTERFACES.md stays verbatim by declaration (`WP-11b_WP-11b-fix4-P3-49`, Reserved).
5. **One line figure on every history surface.** 266 history pages in both languages, the release notes, the history summaries and the site's history rows state one figure with the caliber note (generated data blocks are not counted; the number is `docs/data/stats.json`); the per-release figures and net-growth numbers counted with the old caliber are removed (485 paired statements in `evidence/wp-11b-fix4/caliber/removed-figures.tsv`). The figure follows the fact source: it was unified to 195,669 (the tree when the package started) and, when the release build enumerated the tree with the KI-42 fix, every surface was refreshed to **195,834 lines / 896 files** (kernel +102, services +63); since 3.0.0-WP-11b-realtek-wired-nic-fix5 the fact source enumerates to **196,782 lines / 898 files** (+948 lines, +2 files against the previous fact source). `tools/audit/verify_history_line_caliber.py`: ALL MATCH. A quote-marker defect of the history generator was fixed on the way (`&gt;` at the start of 91 quoted lines on 89 pages; `WP-11b_WP-11b-fix4-P3-50`).
6. **The 21 download paths that the site clean-up of 2026-12-26 had removed are back in a history download area (`downloads/archive/<version>/<asset>`), not mixed into the current download area.** They are the same git blobs (21 of 21 blob ids and sizes equal; nothing was re-uploaded): 20 are Release assets of five Releases (WP-11b, fix1, fix2, WP-11a, WP-10c-fix1; names and sizes equal to the Release assets), one is the site's TM-VM data disk of WP-10c-fix1. Online: every path answers 200 and every file streams with the sha256 of its Release asset (byte loop-back, 21 of 21). The download page lists them with version, release date, size and status in English and Chinese; the publisher never treats a path under `downloads/` as stale again. The "Previous releases" table links the ISO of these five versions to the archived copy; the table's fallback for every other version points at a site path that does not exist - recorded as `WP-14_WP-11b-fix4-P3-52` (Reserved), not changed here.
7. **The 3.0.0-NAK draft Release is kept and registered.** Not deleted, its four assets not modified; its deep page in both languages carries the status (draft, Release id 445287333, created 2026-11-14, four assets uploaded the same day). The Releases API snapshots before and after this package are compared in `evidence/wp-11b-fix4/nak-draft/untouched-check.txt`. Anonymous visitors cannot see the Release on GitHub: the public API answers 404 by tag and its list holds no draft, and the tag's page shows the annotated tag, not the Release; the site's page records it (read with the owner's token - `evidence/wp-11b-fix4/nak-draft/visibility.txt`).

Two findings of the package itself are recorded and left as they are (Reserved, outside the six items): the HTTPS E2E runner's server-log wait runs to its deadline once the test server has exited (`WP-10-audit-p2-fix4_WP-11b-fix4-P3-51`; measured 400 s and 500 s), and the dead ISO links of the "Previous releases" table named above.

### What is verified and what is not

Everything was verified dynamically on QEMU only (`rtl8139`, and pc / q35 for the strict matrix). Nothing in this package was run on real hardware; the environment limits of the driver (MSI/MSI-X, multi-queue + RSS, the RTL8169/8168/8125/8126/810x generations - QEMU has no model) stay **真机待验 (pending on real hardware)**. Reserved and not fixed, each with its reason in the ledger: 46, 47 and 48 (read from the code while KI-42 was evaluated; no failing case measured; reachability of the 46 entry not verified), 49 (the reference tables of INTERFACES.md untranslated by declaration), 40 (WP-10c-fix1 - the maintainer's decision), 51 and 52. The old tag, the Release bodies and the assets of earlier Releases were not touched; whether to go back to them is the user's decision. The first pre-commit regression run failed in a shell without the virtual environment (its logs are kept, not counted); an https step was stopped by hand inside a wait that had not finished and rerun; three L1 steps that had booted an older image were rerun on the image every other step booted - all in `evidence/wp-11b-fix4/precommit/README.txt`.

### Gates on the release build (688)

| Gate | Result |
|---|---|
| Release build (`tools/build_release.sh`) | **ALL GATES PASSED**: clean build, reproducible check PASS (the ELF byte-identical over two clean builds), BIOS + UEFI boot gates PASS (an L1 program run and the release named in `uname` on each), placeholder gate PASS, site build. `--deep` was not used: the regression chain below ran the deep gates and everything else on the release ISO |
| Four components, each rebuilt from scratch on the tagged tree | `make all`, `ocbl-bios`, `ocse-elf`, `ocire-kernel`: **0 errors, 0 warnings** each; the rebuilt ISO is byte-identical to the staged one |
| L1 battery (strict verdicts) | **33/33** on pc, on q35 and on `rtl8139` |
| Full regression gate (strict) | **35/35** on e1000 and on `rtl8139` |
| Strict start matrix | **BIOS + UEFI x pc + q35, all four tracks GREEN**, L1 program run on each |
| Throughput on `rtl8139` | 64 MiB single stream and 4 streams x 16 MiB, **100% byte verification** each; the peer served every stream completely |
| Upper protocols | DHCP, ARP, DNS, ICMP, HTTP pass (17943 bytes); **UDP checksum valid on 12 of 12 datagrams each way**; HTTPS **8/8**; SSH **5/5** on a factory-fresh config volume; `dhtest` **5/5**; TCP: the SYN re-sent after a dropped SYN (0 failed connects) and loss recovery (7 segments dropped, 100% byte verification) |
| Boot probe on the release ISO | **40 of 40** boots normal: `hello` and `uname -a` (naming the release) on each |
| `help -a` on the release ISO | identical, line for line, to the listing the command pages and the dictionaries were generated from (316 programs) |

### CI

Eight commits after `df253a9be`, each pushed on its own (`git push <commit>:refs/heads/main`), 67 to 98 s apart; one workflow run per push (`.github/workflows/build.yml`: `make all` under `-Werror`, artifact verification, `make clean`), **8 of 8 concluded `success`** - runs `51916183616`, `51916353548`, `51916520179`, `51916630452`, `51916739101`, `51916856927`, `51916989631`, `51917103775`, 07:34 to 07:46 UTC on 2026-12-26. CI builds; it does not boot - the boot and regression gates are the ones above, run on QEMU in the test environment. The first push attempt (07:26:20Z, the eight commits in one command) failed at the TLS layer (`TLS recv error (-110)`, rc = 128) before anything reached the remote (remote `main` read back through the API right after: still `df253a9be`); the transport of this repository was switched to HTTP/1.1 (`git config http.version HTTP/1.1`) and the commits were pushed one per push. Records, in the repository on `main` after this tag: `evidence/wp-11b-fix4/release/push-log.txt`, `ci-runs.txt`, `ci-granularity.txt`.

### 中文摘要

3.0.0-WP-11b-realtek-wired-nic 的第四个补充整改包。六项，逐项办结或立项并写明原因；数字都来自 `evidence/wp-11b-fix4/`，结项报告为 `docs/reports/WP-11b-fix4-结项报告.md`。

1. **用户地址空间不再写内核的页表（`WP-11b-P0-42-user-as-shares-kernel-split-page-tables`，旧 KI-WP11B-42，已修复）。** 内核线程栈所在的区域在第一个用户进程出现之前就已拆成 4 KiB 页表，而用户地址空间从内核表项的拷贝起步：进程在该区域里的 map、unmap、protect 过去会写进内核自己的页表。未修复的内核上实测：`brk` 扩到 0x700000（`p0leak` 的形态）之后内核页表里有 224 个 USER 叶项；一个 ring-3 探测程序在 `mprotect` 返回 0 之后读到了内核线程栈页。现在：创建型行走写入前先复制内核链接的表；为非内核地址空间映射的叶项带归属标记，unmap / protect / is_mapped 只作用于带标记的叶项；`fork` 经 `mem_vmm_map_page()` 映射子进程的页。修复后 `vmkernelpt` 报告内核页表未变、USER 叶项为 0（512 MiB 时检查 5 张表，1 GiB 时 13 张）；探测程序的读取触发缺页。评估中的相邻发现记为第 44 至 48 条（44、45 由同一改动集修复；46、47、48 已立项未修，没有测得失败用例）。
2. **每个记录过的问题有一个编号（`docs/dev/naming-nak.md` 的“问题命名”一章，中英两版）。** `WP-<所属>-P<0..3>-<nn>-<简述>-<状态>`；由别的工作包发现时写作 `WP-<所属>_WP-<发现>-…`；状态为实时状态。`docs/data/issue_ledger.json` 共 **127 条**（本 Tag 所在提交时）：已修复 88、已立项 21、已关闭 10、真机待验 6、环境限制 2；自 3.0.0-WP-11b-realtek-wired-nic-fix5 起为 151 条：已修复 131、已关闭 10、真机待验 6、环境限制 3、未修 1；其中 107 条有旧编号（KI-WP10C/10D/11A/11B、K、P、O、PA、06g1-catch-2），旧编号保留在行里和状态行里；没有丢条目。`tools/audit/issue_ledger.py` 对照页面与翻译记忆校验台账（`check`），对新旧编号都能应答（`resolve`），打印映射表（`table`，`--lang zh`），重写页面（`sync`）。KNOWN_ISSUES.md 每个标题下有状态行、表格与条目带编号；状态逐条重新核实（宿主机测试电池今天为 17 过 / 1 构建失败 / 2 跳过；KI-WP11B-13 自 fix2 起已全部修复）。
3. **WP-10c-fix1 已立项，已发布的内容没有动（`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Reserved`，旧 KI-WP11B-40）。** 只读复核：标签指向返工提交的父提交；Release 正文是基础包的原文（构建 599、L1 30/33），五个资产却是构建 601（已发布的 ISO 能启动并打印 build 601；下载的 ISO 的 sha256 与资产摘要相同）；结项报告与提交说明点名的六份日志从未提交。它记录在两种语言的深度页上；标签、正文、资产未修改——本包前后两次 Releases API 快照逐字段比对见 `evidence/wp-11b-fix4/wp10c-fix1/untouched-check.txt`。
4. **中文面补齐（旧 KI-WP11B-41，已关闭）。** 64 条为英文的已知问题正文译入 `tools/docs/zh_root_tm.json`（16 条被缩写的根文档条目按英文原文重译）；10 个没有中文深度页的 Release 有了页面——三个由英文页译出（WP-11b、fix1、fix2；引用的 Release 正文原样保留，其后附完整中文译文），七个英文正文已是中文的直接复制；`docs/zh/history/` 与 `docs/history/` 页页对应（127 = 127）。`tools/audit/zh_mirror_check.py` 逐条对照——数量、编号、状态词、代码片段、数字、列表项、英文行文：**ALL MATCH，203 条**。INTERFACES.md 按声明原样保留（`WP-11b_WP-11b-fix4-P3-49`，已立项未修）。
5. **每个历史面陈述同一个行数。** 两种语言的 266 个历史页、发行说明、历史摘要与站点历史行陈述同一个数字并带口径说明（生成的数据块不计入；数字取自 `docs/data/stats.json`）；按旧口径计数的逐版本行数与净增数字已移除（485 对陈述见 `evidence/wp-11b-fix4/caliber/removed-figures.tsv`）。数字跟随事实源：先统一到 195,669（本包开始时的代码树），发行构建对含 KI-42 修复的树重新枚举后，各面刷新为 **195,834 行 / 896 个文件**（内核 +102、服务 +63）；自 3.0.0-WP-11b-realtek-wired-nic-fix5 起事实源枚举为 **196,782 行 / 898 个文件**（相对上一版事实源净增 948 行、2 个文件）。`tools/audit/verify_history_line_caliber.py`：ALL MATCH。顺带修掉历史页生成器的一处引用标记缺陷（89 个页面 91 行行首的 `&gt;`；`WP-11b_WP-11b-fix4-P3-50`）。
6. **2026-12-26 站点清理时移除的 21 条下载路径，在单独的历史下载区恢复（`downloads/archive/<version>/<asset>`），不混入当前下载区。** 它们是同一批 git 对象（21 条的对象 id 与大小全部相同；没有重传）：其中 20 条是五个 Release 的资产（WP-11b、fix1、fix2、WP-11a、WP-10c-fix1；名称与大小同 Release 资产一致），1 条是 WP-10c-fix1 的站点 TM-VM 数据盘。线上：每条路径返回 200，每个文件流式下载后的 sha256 与其 Release 资产相同（逐字节回环，21/21）。下载页以中英两种语言列出版本、发行日期、大小与状态；发布器不再把 `downloads/` 下的路径当作过期。“历史版本”表对这五个版本的 ISO 链接到历史下载区的副本；其余版本的回退链接指向站点上不存在的路径——记为 `WP-14_WP-11b-fix4-P3-52`（已立项未修），本包没有改。
7. **3.0.0-NAK 草稿 Release 保留并登记。** 没有删除，四个资产未修改；两种语言的深度页写明状态（草稿，Release id 445287333，创建于 2026-11-14，当日上传四个资产）。本包前后两次 Releases API 快照比对见 `evidence/wp-11b-fix4/nak-draft/untouched-check.txt`。匿名访客在 GitHub 上看不到这个 Release：公开 API 按标签查询为 404、列表里没有草稿，标签页面显示的是注释标签而不是 Release；本站页面作了记录（读取用的是所有者的 Token——`evidence/wp-11b-fix4/nak-draft/visibility.txt`）。

本包自身的两项发现已记录、保持原状（已立项未修，不在六项之内）：HTTPS E2E 运行器在测试服务器退出后把等待空转到截止时间（`WP-10-audit-p2-fix4_WP-11b-fix4-P3-51`；实测 400 s 与 500 s），以及上面点名的“历史版本”表的失效 ISO 链接。

**只在 QEMU 上验证**（`rtl8139`，严格矩阵另在 pc 与 q35 上）；本包没有任何一项在真机上跑过；驱动的环境限制（MSI/MSI-X、多队列 + RSS、RTL8169/8168/8125/8126/810x 各代——QEMU 没有对应型号）仍为**真机待验**。已立项未修、各有原因：46、47、48（评估 KI-42 时从代码读出，没有测得失败用例；46 的入口是否可达未核实）、49（INTERFACES.md 的参考表按声明不翻译）、40（WP-10c-fix1，留给维护者决定）、51 与 52。更早各 Release 的旧 Tag、正文与资产没有动；是否回溯由用户决定。提交前回归的第一次运行在缺少虚拟环境的 shell 里失败（日志保留，不计入结果）；一个 https 步骤在一段尚未结束的等待里被人工停下后重跑；三个 L1 步骤曾启动较早的镜像，已在其余步骤所用的同一张镜像上重跑——都记在 `evidence/wp-11b-fix4/precommit/README.txt`。

**发行构建 688 上的门禁**

| 门禁 | 结果 |
|---|---|
| 发行构建（`tools/build_release.sh`） | **ALL GATES PASSED**：干净构建、可复现检查 PASS（两次干净构建的 ELF 逐字节相同）、BIOS 与 UEFI 引导门禁 PASS（各跑了一个 L1 程序并在 `uname` 里认出发行版本）、占位门禁 PASS、站点构建。没有带 `--deep`：深度门禁与其余各步由下面的回归链在发行 ISO 上跑 |
| 四组件（打 Tag 的树上各自从零重建） | `make all`、`ocbl-bios`、`ocse-elf`、`ocire-kernel` 各 **0 error / 0 warning**；重建的 ISO 与暂存的发行 ISO 逐字节相同 |
| L1 电池（严格判定） | pc、q35、`rtl8139` 上各 **33/33** |
| 全量门禁（严格） | e1000 与 `rtl8139` 上各 **35/35** |
| 严格启动矩阵 | **BIOS + UEFI × pc + q35 四轨 GREEN**，每轨跑了 L1 程序 |
| 吞吐（`rtl8139`） | 64 MiB 单流、4 × 16 MiB，各 **100% 字节校验**；对端完整送出每一条流 |
| 上层协议 | DHCP、ARP、DNS、ICMP、HTTP 通过（17943 字节）；**UDP 校验和收发各 12/12 有效**；HTTPS **8/8**；全新配置卷上的 SSH **5/5**；`dhtest` **5/5**；TCP：丢弃 SYN 后重发（0 次失败连接）、丢段恢复（丢 7 段，100% 字节校验） |
| 发行 ISO 上的启动探测 | **40 次启动 40 次正常**：每次 `hello` 与 `uname -a`（写出发行版本） |
| 发行 ISO 上的 `help -a` | 与命令页和词典所依据的清单逐行相同（316 个程序） |

**CI**：`df253a9be` 之后的八个提交逐个推送（`git push <提交>:refs/heads/main`），间隔 67 至 98 s；每次推送触发一次工作流运行（`.github/workflows/build.yml`：`-Werror` 下 `make all`、产物校验、`make clean` 不留残留），**8 次全部 `success`**——运行 `51916183616`、`51916353548`、`51916520179`、`51916630452`、`51916739101`、`51916856927`、`51916989631`、`51917103775`，2026-12-26 07:34 至 07:46 UTC。CI 只编译、不启动；启动与回归门禁即上表各项，在测试环境的 QEMU 上运行。第一次推送（07:26:20Z，八个提交一条命令）在 TLS 层失败（`TLS recv error (-110)`，rc = 128），没有任何内容到达远端（随后经 API 读回，远端 `main` 仍是 `df253a9be`）；本仓库的传输改为 HTTP/1.1（`git config http.version HTTP/1.1`），提交改为逐个推送。记录随本 Tag 之后 `main` 上的提交入库：`evidence/wp-11b-fix4/release/push-log.txt`、`ci-runs.txt`、`ci-granularity.txt`。

### 扩展接口

- `tools/audit/issue_ledger.py`（`check` / `resolve` / `table [--lang zh]` / `sync`）与数据源 `docs/data/issue_ledger.json`：旧编号到新编号的查询与校验（规格 §七）。
- 历史下载区路由：`downloads/archive/<version>/<asset>`（gh-pages 上 21 条，Git Data API 以同一批对象写入；`tools/publish_site.py` 不把 `downloads/` 下的路径当过期）；列表在下载页 `#arch-table`；`downloads/…` 的引用经 `docs/data/history-summaries.json` 的 `iso_url` 字段由 `tools/gen_history_data.py` 透传。
- 历史页行数口径校验：`tools/audit/verify_history_line_caliber.py`（A 事实源、B 与树的枚举一致、C/D 各面只陈述统一数字）；`tools/history_line_caliber.py`（`figure` / `unify_text` / `refresh_text`）。
- 中英对照检查：`tools/audit/zh_mirror_check.py`。
- `vmkernelpt`（`svc_diag_l1.c`）的 KI-42 检查。

### Assets

- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix4.iso` - bootable ISO (BIOS + UEFI)
- `ocse-3.0.0-WP-11b-realtek-wired-nic-fix4.iso` - install-environment ISO
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix4-update.tar.gz` - OTA update package
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix4-src.zip` - deterministic source zip (cut from the tag)

SHA256 digests of the four assets are in the asset digests of this release and on the download page.

## Evidence in this repository

- Closing report: `docs/reports/WP-11b-fix4-结项报告.md`.
- `evidence/wp-11b-fix4/` (the package's evidence; the directory counts are the files tracked at the time this page was written):

  - `evidence/wp-11b-fix4/ki42/` (10 files)
  - `evidence/wp-11b-fix4/ledger/` (3 files)
  - `evidence/wp-11b-fix4/zh/` (2 files)
  - `evidence/wp-11b-fix4/caliber/` (5 files)
  - `evidence/wp-11b-fix4/downloads/` (3 files)
  - `evidence/wp-11b-fix4/wp10c-fix1/` (5 files)
  - `evidence/wp-11b-fix4/nak-draft/` (4 files)
  - `evidence/wp-11b-fix4/registry/` (1 files)
  - `evidence/wp-11b-fix4/precommit/` (49 files)
  - `evidence/wp-11b-fix4/precommit-r2/` (20 files)
  - `evidence/wp-11b-fix4/precommit-r3/` (8 files)
  - `evidence/wp-11b-fix4/release/` (24 files)
  - `evidence/wp-11b-fix4/release-chain/` (38 files)
  - `evidence/wp-11b-fix4/localization/` (3 files)
  - `evidence/wp-11b-fix4/token-scan/` (3 files)
  - `evidence/wp-11b-fix4/online/` (15 files)
  - `evidence/wp-11b-fix4/screenshots/` (2 files)
- `evidence/wp-11b-fix4/release/ci-granularity.txt` - the CI granularity record of this package (one commit per push, at least 60 s apart).
- `evidence/wp-11b-fix4/token-scan/report.txt` - the token trace scan (counts and paths only).
- `evidence/website-facts/reconciliation.md` - the fact reconciliation table of the verifier.

## Assets (Releases API, read on 2026-12-26)

| Asset | Size (bytes) | SHA-256 (Releases API `digest`) |
|---|---|---|
| `ocse-3.0.0-WP-11b-realtek-wired-nic-fix4.iso` | 5,345,280 | `7c77483ffe365f08776e1b397c41e5c154608fc4f0f6f424b752f4b2df00efc4` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix4-src.zip` | 18,459,599 | `083b1cee39e37d00f8b85b78bf3c0af73b77294dfbf417cf5d62f8d005ba4ad7` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix4-update.tar.gz` | 1,222,562 | `fca78ca368a01ffedf4fb08eff7b438a58199ffcd55837a8298d5ecee8c366f0` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix4.iso` | 10,336,256 | `3247cee3bf4d3e698c664e56ae8c5b1d7eb1cbdc7dedbb0ba8d2b253061885bf` |

The ISO digest above is the digest of the staged asset the gates ran on and of the ISO the screenshots were taken from (`evidence/wp-11b-fix4/release/iso-rebuild-compare.txt`).

## Screenshots

`evidence/wp-11b-fix4/screenshots/shot-bios-688.png` (BIOS boot) and `evidence/wp-11b-fix4/screenshots/shot-uefi-688.png` (UEFI boot): taken with `tools/audit/reshoot_boots.py` from the release ISO (SHA-256 above) - a capture of this exact version, not of another build.

---

[← Back to the complete version archive](./index)
