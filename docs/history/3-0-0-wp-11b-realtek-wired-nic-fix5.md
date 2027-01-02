---
title: "v3.0.0-WP-11b-realtek-wired-nic-fix5 — Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix5 (build 704)"
---

# v3.0.0-WP-11b-realtek-wired-nic-fix5: Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix5 (build 704)

| | |
|---|---|
| **Version** | `v3.0.0-WP-11b-realtek-wired-nic-fix5` |
| **Build** | **704** (derived: the tag commit `f7f8f2bca` has `git rev-list --count` 683, + 21 = 704; the Release name carries the same number) |
| **Date** | 2026-12-28 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-11b-realtek-wired-nic-fix5 |
| **Assets** | 4 (listed below with digests) |

## Summary

Fifth supplementary package of 3.0.0-WP-11b-realtek-wired-nic. Every item the earlier packages had left open is closed in this package or recorded with its evidence:

- **The watchdog relay is armed on BIOS and UEFI boots** (`WP-07-P2-02-uefi-payload-dies-with-i6300-watchdog-Fixed`, old K-02): the PCI bus is enumerated before the payload again (`bus_pci_early_init()`), and true-width configuration cycles go through the legacy CF8/CFC ports.
- **The update feed, the previous release's downloads and the host tests** (`WP-07-P3-03-…-Fixed`, `WP-07-P3-01-…-Fixed`): a cache-busting query on every update-feed fetch, `tools/archive_downloads.py` keeps the previous release in `downloads/archive/<version>/` for one cycle, and the host unit tests build and pass again (20 passed with the fixtures generated).
- **Kernel and loader fixes** (`WP-08-P0-04-…-Fixed`, `WP-tui-input-encoding-hardening-P2-06-…-Fixed`, `WP-runtime-hardening-and-experience-rebase-P2-07-…-Fixed`, `WP-10d-P3-02-…-Fixed`, rows 46, 47, 48): the PMM bitmap is IRQ-atomic in every writer, the OCBL menu takes keys under OVMF, the UEFI track lists and boots the other disks, `execve` loads from a mounted path, the user window is checked on every write path, and the bounded waits block on a timer.
- **WP-10c-fix1, a retro-correction** (`WP-10c_WP-11b-P2-40-…-Fixed`, old KI-WP11B-40): the tag moved to the rework commit `52a0f600d`, the Release body states the rework's facts (build 601, L1 33/33); the assets were not replaced.
- **The 3.0.0-NAK draft Release is deleted** (row 53); the history pages keep a note.
- **The release chain checks itself** (rows 62, 63, 64, 65): `tools/release_checks.py` records the source of the assets, checks the tag before anything is uploaded, checks that the evidence a report cites is committed and that the CI granularity record equals the workflow; `tools/build_release.sh` stops on a failing gate and on a trace of the working environment in the tree or in the built site. The public tree keeps the minimal release evidence; the complete logs are archived outside the repository.
- **Every recorded issue has one id** (`docs/dev/naming-nak.md`, chapter "Issue naming"): 149 issues in `docs/data/issue_ledger.json` at the release commit, 151 when this page was written (rows 75 and 76 - the download area tool's reference update and the site publish tool's prune - were found and fixed after the tag) - 131 Fixed, 10 Closed, 6 RealHW-Pending, 3 Env-Limit, 1 Open, no Reserved entry; 107 of them had an old id and keep it. `tools/audit/issue_ledger.py` validates the ledger and answers to the old ids and the new ones.
- **One line figure on every history surface**: it follows the fact source - 196,782 lines across 898 files (+948 lines, +2 files against the previous fact source, 3.0.0-WP-11b-realtek-wired-nic-fix4; `tools/audit/verify_history_line_caliber.py`: ALL MATCH).
- **The Chinese surfaces are complete**: the mirrors carry the figure and the code spans of their English pages (`tools/audit/zh_mirror_check.py`: ALL MATCH).
- **The download area tool** (row 75): `tools/archive_downloads.py` updated the page reference through a path the API answers 404; found on its first real runs at the release closing and fixed (the five archive copies of fix4 and the five dual-named copies written, gh-pages read back at the new commit).
- **The site publish tool prunes only when no cached page names the paths** (row 76): `tools/publish_site.py` with `--prune-stale` removed old hashed assets in the same deploy that replaced the pages that name them; found at the release closing on the fourth site publish and fixed (the prune runs only when the run uploads nothing and the `gh-pages` commit is at least 600 s old; otherwise the paths stay and the run says so).
- **The three disk-boot batteries run again** (rows 66 to 70, 72; row 73 open): with the release ISO as the program medium the OCIRE battery is 6/6 and the A/B update chain 10/10; the kernel defects they found are fixed - the A/B disk at boot, the config store on a read-only medium, the update check, the stalled optical drive, the sleep states of the AML interpreter; the supervised battery's on-disk verify step is open (row 73). The CI gates page of the site renders its content again (row 74).

**Verified on QEMU only**: `rtl8139` and `e1000` dynamically, the four-track matrix on pc and q35. Nothing of this package ran on real hardware. Not fixed, each with its record: the six items pending on real hardware, the three environment limits (KI-WP10C-01 and the two QEMU model limits) and ledger row 73.

## Gates on the release build

- `tools/build_release.sh --deep`: ALL GATES PASSED (clean build, reproducible check, BIOS + UEFI boot gates, deep gates, placeholder gate, boundary scans of the tree and of the built site, site build).
- Four components rebuilt from scratch on the tagged tree: `make all`, `ocbl-bios`, `ocse-elf`, `ocire-kernel`, 0 errors and 0 warnings each; the rebuilt ISO is byte-identical to the staged one.
- Regression chain on the release ISO (`evidence/wp-11b-realtek-wired-nic-fix5/release-regression.txt`): L1 battery 33/33 on pc, q35 and `rtl8139`; strict matrix, four tracks GREEN; full gate 35/35 on e1000 and on `rtl8139`; UDP checksum 12 of 12 each way; 64 MiB and 4 x 16 MiB throughput with 100% byte verification; HTTPS 8/8; SSH ALL PASS; `dhtest` 5/5; TCP SYN re-send and loss recovery; the WP-07 battery 6/6 and the A/B update chain ALL PASS; the supervised battery 1 passed and 2 failed on its open verify step (row 73).
- Boot probe on the release ISO: 40 boots, `hello` and `uname -a` on each.

## Release notes (verbatim from the GitHub Release)

> Copied unchanged from the Release named above; only the heading levels were demoted so that they nest under this page.

### Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix5

Build **704** (derived: `git rev-list --count HEAD` = 683 at the release commit `f7f8f2bca`, + 21; not hand-written).

Fifth supplementary package of 3.0.0-WP-11b-realtek-wired-nic. Every item the earlier packages had left open is closed in this package or recorded with its evidence (three environment limits, six items pending on real hardware and one open entry); the numbers below come from the records under `evidence/wp-11b-realtek-wired-nic-fix5/` (since this package the public tree carries the minimal release evidence; the complete logs are archived outside the repository). The closing report is `docs/reports/WP-11b-fix5-结项报告.md`.

### What was done

1. **The watchdog relay is armed on BIOS and UEFI boots (`WP-07-P2-02-uefi-payload-dies-with-i6300-watchdog-Fixed`, old K-02 - fixed).** The PCI bus was no longer enumerated before the payload (the call was dropped on 2026-12-04): with an i6300ESB attached, every recorded boot said "watchdog absent" and the machine reset after 41 s. `bus_pci_early_init()` now enumerates the bus at kmain step 1a-2, and true-width sub-dword configuration cycles go through the legacy CF8/CFC ports (the i6300ESB LOCK/ENABLE latch ignores an ECAM dword read-modify-write). pc and q35, SeaBIOS and OVMF, the watchdog attached: "watchdog 6300ESB (relay active)", L1 ready, no reset over 75 s on each track.
2. **The update feed, the previous release's downloads and the host tests (`WP-07-P3-03-update-site-cdn-cached-assets-Fixed`, old K-03; `WP-07-P3-01-make-test-host-programs-do-not-build-Fixed`, old K-01).** Measured on the live site: the feeds are cached for 600 s and the downloads for 4 h, and the old download paths of fix3 answered 404 - the "dual-naming fallback" of the WP-07 record had never been implemented. The client (`ota_update_url_fresh()`) appends a cache-busting query to every update-feed fetch; `tools/archive_downloads.py <previous> <current>` keeps the previous release's download names for one cycle and puts them under `downloads/archive/<version>/`. The host unit-test battery builds again: `tools/run_host_tests.py` reports 20 passed, 0 failed, 0 skipped after the fixtures are generated (`tests/gen_rsa_fixtures.sh`, `tests/gen_x509_fixtures.sh`; the X.509 test runs on the chains the host can capture) and 18 passed with the two fixture tests skipped on a tree without them; `host_scsi_test.c` compiles against the current tree.
3. **The PMM bitmap is IRQ-atomic in every writer (`WP-08-P0-04-pmmrace-pmm-bitmap-irq-race-Fixed`, old K-04).** `mem_pmm_reserve_region()` was the one unguarded writer; the race probe's own cleanup released 8 of its 400 pages per run. Three runs of `pmmrace` on one boot: 20000 rounds each, 0 torn allocations.
4. **The OCBL menu takes keys under OVMF (`WP-tui-input-encoding-hardening-P2-06-ocbl-menu-no-keyboard-under-ovmf-Fixed`, old K-06).** The EFI flavor polled the 16550 only; it now brings the PS/2 controller up itself and polls it before the serial line, the lane the BIOS flavor uses. With the QEMU monitor's `sendkey`: Down moves the highlight and stops the countdown, Down + Enter boots the second entry; the SeaBIOS control behaves the same.
5. **The UEFI track lists and boots the other disks (`WP-runtime-hardening-and-experience-rebase-P2-07-uefi-track-no-nonboot-disk-scan-Fixed`, old K-07).** The RAW flavor of OCBL drives the four legacy IDE slots after ExitBootServices (`ocbl/efi/ocbl_ide.c`: ATA PIO, IDENTIFY, LBA28); under OVMF with a second IDE disk the menu lists `OCOS: Open Cube OS (hd1 p1)` and boots OCIRE from that disk. Scope: AHCI, NVMe and virtio-blk disks have no driver in the loader after ExitBootServices (the kernel's storage layer drives no AHCI or NVMe either).
6. **`execve` from a mounted path and the WP-12 gate (`WP-10d-P3-02-exec-elf-from-sd-card-unsupported-Fixed`, old KI-WP10D-02; `WP-12_WP-10d-P3-05-wp12-watchdog-e2e-gate-stale-Fixed`, old KI-WP10D-05).** `l1_path_ok()` / `l1_path_load()` load an ELF through the VFS from an absolute path (8-slot cache); `sys_execve` passes the path through: `/tmp/dl2.elf` runs, `/tmp/../tmp/dl2.elf` is refused. The kernel mounts `/var/log` on a read-only root again, the gate's assertions follow the 3.0.0 user plane, and `tools/build_release.sh` runs the gate as one that stops the release: 14/14.
7. **Kernel hardening and bounded waits (rows 46, 47, 48; `WP-03-P2-02-bare-sti-hlt-park-in-four-paths-Fixed`, `WP-03-P3-01-kill-refusal-reports-generic-error-Fixed`).** `core_syscall_write` and `_and_exit` check the user window with `mem_vmm_is_mapped_user`; `sys_mem_mprotect` refuses a range that starts below the window; `fork` copies every present leaf of the parent, PROT_NONE pages included. The stdin read wait, the line reader of `SYS_READLINE` and the TUI console key wait block on a one-shot timer (`core_kthread_sleep_ms`) instead of a busy park; `kill` answers -OC_EPERM, -OC_ESRCH or -OC_EINVAL and prints the matching message in English and Chinese.
8. **Tool and document defects (rows 49, 51 to 55, 60, 61, 62 and the two WP-06g2 rows).** The prose bodies of `INTERFACES.md` are translated (23 units; the identifier tables stay verbatim by design); the HTTPS E2E runner waits for the server's end marks (8/8 in 97 s; it used to spin to a 500 s deadline); a history row without an ISO link renders no link; the 3.0.0-NAK draft Release is deleted (HTTP 204, read back 404; the pages keep a history note); `vmkernelpt` prints English and Chinese (22 L0 strings); the three publishing tools pass the credential through curl's standard-input configuration or the git environment, never on a command line; the literal bold markers of README and KNOWN_ISSUES render as bold again; the IME phrase library holds 1550 words (928 added); two ledger bodies that described a state the code had left were rewritten from the code; evidence a report cites is checked to be committed before a release (`tools/release_checks.py evidence`).
9. **WP-10c-fix1, a retro-correction (`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Fixed`, old KI-WP11B-40).** The tag `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1` was moved to the rework commit `52a0f600d` (the assets are that commit's build 601); the Release body was corrected to the rework's facts (build 601, L1 33/33) and read back equal; the published ISO was booted again (pc, BIOS and UEFI green; dhtest 5/5; on q35 the ISO shows KI-WP11B-19, which predates it). The assets were not replaced and no history commit was rewritten.
10. **The release chain checks itself (rows 63, 64, 65).** `tools/release_checks.py` records the source of the four assets at the gated build (`record`), checks the tag against it before anything is uploaded (`tag`: the tag's commit is the recorded commit, the tree was clean, the assets still hash to the recorded digests), checks that every evidence path a report cites is committed (`evidence`) and that the generated CI granularity record equals the workflow files (`ci`); `tools/build_release.sh` stops on a failing WP-12 gate, on a stale CI record and on a trace of the working environment in the tree or in the built site (`tools/audit/scan_privacy.sh`). The public scanner word list no longer carries the name of a non-public repository (it is passed as a local `--words` extension); the complete evidence tree (1516 files) moved to the archive, the public tree keeps nine record files, and the citations of the living documents name archived evidence as such. README states that the project is developed with AI assistance.
11. **One line figure, complete mirrors, a ledger with one open entry and no reserved entry.** The release tree enumerates to **196,782 lines / 898 files** (`docs/data/stats.json`; +948 lines and +2 files against fix4); every history surface states it and the note on each page names the growth against the previous fact source (`tools/audit/verify_history_line_caliber.py`: ALL MATCH). `docs/data/issue_ledger.json` holds **149 issues** as of this tag: 129 Fixed, 10 Closed, 6 RealHW-Pending, 3 Env-Limit, 1 Open and no Reserved entry (the open entry, row 73, is the recovery shell's diagnostics on the dual-slot recovery disk after a supervised boot); 107 had an old id and keep it. The Chinese mirrors: `tools/audit/zh_mirror_check.py` ALL MATCH, 226 entries (on `main` at the push of this Release).
12. **The three disk-boot batteries of the tree run again, and the kernel defects they found are fixed (rows 66 to 70, 72; row 73 open).** The OCIRE recovery battery, the OCIRE-supervised boot and the A/B update chain had not been run since the L1 programs moved to the release medium and were in no gate; with the release ISO attached as the program medium they run, and they found: the A/B update disk was never recognized at boot since the real-root rebase (the slot mounts need a writable parent: `abupdate: A/B disk found, slots mounted` again); on the read-only release medium no configuration could be read or set, so the update wizard stopped at its third step on every boot (reads fall back to the compiled defaults, a `config set` holds for the session and says so); the update check read an empty receive window as a timeout (the wizard's install step failed on every run); an optical drive whose reset stalled was left unregistered for the boot; and the AML interpreter loaded the DSDT with the operand stack the boot self-test left full, so no sleep state had been resolved since 2026-12-04 (`acpitest` PASS, S3 to S5 resolved, `power suspend` works again). Measured on the release tree: A/B chain 10/10 (`=== update full-chain: ALL PASS`: boot, DHCP, config, status, the wizard through the flash, the reboot into slot B with the package kernel, two byte proofs), OCIRE battery 6/6 (signed flash to slot B with a throwaway test key, anti-brick, two failed boots routing to OCIRE, the dead S3 wake vector menu), and the supervised battery's unsupervised case passes while its two supervised cases pass their embed checks and end on their on-disk verify step, which stays open (row 73); the battery's unsupervised case still expected the open whole-disk surface that WP-compat-and-security-hardening B2 closed on 2026-11-25; it expects the refusal since commit `3866967a2` on `main` after this tag (row 72). `docs/dev/e2e-suites.md` lists the three batteries. The same pass found the CI gates page of the site published without its content since 2026-11-15 (a GitHub Actions expression read as a Vue interpolation; row 74): the page renders again and `website/build.sh` stops on a render error of any page.

### What is verified and what is not

Everything was verified dynamically on QEMU only (`rtl8139`, `e1000`, and pc / q35 for the strict matrix). Nothing in this package was run on real hardware. Pending on real hardware (真机待验, each with a code review and its record): MSI / MSI-X and multi-queue + RSS on the RTL8169/8168/8125/8126 generations, the i40e FIRSTQ and queue-base path, the E810 `ice` datapath (implemented on the cited register descriptions; no E810 model exists in QEMU) and the non-RTL8139 generations. Environment limits: the SCSI stress stall of WP-10c (KI-WP10C-01) did not reproduce on the current host in 96 traced passes over 72 GB; the source review of the driver, the LSI53C895A model of QEMU 10.0.13 and the two model generations is recorded, and the item is marked 真机待验; the i40e and ice models and the E835 / I217 datasheets are not obtainable here. The official datasheets of E835 and I217 could not be fetched (product pages, briefs and third-party mirrors only); their entries say so.

### Gates on the release build (704)

| Gate | Result |
|---|---|
| Release build (`tools/build_release.sh --deep`) | **ALL GATES PASSED**: clean build; reproducible check PASS (the ELF byte-identical over two clean builds); BIOS + UEFI boot gates PASS (an L1 program run and the release named in `uname` on each); deep gates PASS (`p0leak` fence, WP-12 watchdog_logging E2E 14/14); release data (the CI granularity record equals the workflow file); placeholder gate PASS (362 files, 6 sentences exempt); boundary scan of the tree 0 hits; site build with no render error and a boundary scan of the built site with 0 hits |
| Four components, each rebuilt from scratch on the tagged tree | `make all`, `ocbl-bios`, `ocse-elf`, `ocire-kernel`: **0 errors, 0 warnings** each; the rebuilt ISO is byte-identical to the staged one |
| L1 battery (strict verdicts) | **33/33** on pc, on q35 and on `rtl8139` |
| Full regression gate (strict) | **35/35** on e1000 and on `rtl8139` |
| Strict start matrix | **BIOS + UEFI x pc + q35, all four tracks GREEN**, L1 program run on each |
| Throughput on `rtl8139` | 64 MiB single stream and 4 streams x 16 MiB, **100% byte verification** each; the peer served every stream completely |
| Upper protocols | DHCP (10.0.2.15), DNS (`example.com` answered), ICMP (4 replies), ARP (2 requests, 2 replies), HTTP (17943 bytes saved); **UDP checksum valid on 12 of 12 datagrams each way**; HTTPS **8/8**; SSH E2E **ALL PASS** (ssh-exec, sshd-listen, sshd-exec, sshd-capture-log); `dhtest` **5/5**; TCP: the SYN re-sent after a dropped SYN (0 failed connects) and loss recovery (7 segments dropped, 7 retransmitted) |
| Disk-boot batteries | WP-07 battery **6/6**; A/B update chain **ALL PASS** (10 links); supervised battery (the tool of `3866967a2`): the unsupervised case passes, the two supervised cases pass their embed checks and end on the verify step that is open (row 73); `pmmrace` three runs of 20000 rounds with 0 torn allocations; IME compose E2E PASS; host unit tests 20 passed, 0 failed, 0 skipped with the fixtures generated |
| Boot probe on the release ISO | **40 of 40** boots normal: `hello` and `uname -a` (naming the release) on each |
| `help -a` on the release ISO | identical, line for line, to the listing the command pages and the dictionaries were generated from (316 rows) |

### CI

Twelve commits after `537be083a`, each pushed on its own (`git push <commit>:refs/heads/main`), 67 to 99 s apart; one workflow run per push (`.github/workflows/build.yml`: `make all` under `-Werror`, artifact verification, `make clean`), **12 of 12 concluded `success`** - runs `52379542274`, `52379740637`, `52379936792`, `52380124791`, `52380316952`, `52381453837`, `52381642029`, `52381913705`, `52382117314`, `52382307184`, `52382496589`, `52382685094`, 20:30 to 20:51 UTC on 2026-12-28. The push of `ecc4cd2a4` failed twice at the TLS layer (`TLS library recv error (-110)`, rc = 128) before anything reached the remote (remote `main` read back through the API: still `b5018e98f`) and succeeded on the third attempt. CI builds; it does not boot - the boot and regression gates are the ones above, run on QEMU on the host of this package. The tag `v3.0.0-WP-11b-realtek-wired-nic-fix5` was pushed after the run of its commit `f7f8f2bca` had concluded `success`; `tools/release_checks.py tag` answers: the tag's commit is the recorded source of the four assets, clean tree, the four digests unchanged since the gated build. Records, on `main` after this tag: `evidence/wp-11b-realtek-wired-nic-fix5/release-chain.txt`.

### 中文摘要

3.0.0-WP-11b-realtek-wired-nic 的第五个补充整改包。此前的包留下的每一项在本包办结，或连同证据如实记录（环境限制 3 条、真机待验 6 条、未修 1 条）；数字来自 `evidence/wp-11b-realtek-wired-nic-fix5/` 下的记录（自本包起公开树只保留最小的发布证据，完整日志归档在仓库之外）。结项报告为 `docs/reports/WP-11b-fix5-结项报告.md`。

1. **BIOS 与 UEFI 启动下看门狗继电器都已上膛（`WP-07-P2-02-uefi-payload-dies-with-i6300-watchdog-Fixed`，旧 K-02，已修复）。** 有效载荷之前不再枚举 PCI 总线（该调用于 2026-12-04 被移除）：接上 i6300ESB 时，每一次记录在案的启动都写着“watchdog absent”，机器在 41 秒后复位。现在 `bus_pci_early_init()` 在 kmain 的第 1a-2 步枚举总线，真宽度的次双字配置访问一律走传统 CF8/CFC 端口（i6300ESB 的 LOCK/ENABLE 锁存忽略 ECAM 双字的读改写）。pc 与 q35、SeaBIOS 与 OVMF、接上看门狗：打印“watchdog 6300ESB (relay active)”，L1 就绪，每条轨道 75 秒内没有复位。
2. **更新源、上一版的下载件与宿主机测试（`WP-07-P3-03-update-site-cdn-cached-assets-Fixed`，旧 K-03；`WP-07-P3-01-make-test-host-programs-do-not-build-Fixed`，旧 K-01）。** 在线上实测：更新源缓存 600 秒、下载件缓存 4 小时，fix3 的旧下载路径返回 404——WP-07 记录里的“双命名回退”从未实现。客户端（`ota_update_url_fresh()`）给每次更新源取回加上防缓存查询；`tools/archive_downloads.py <上一版> <当前版>` 把上一版的下载名保留一个周期并放进 `downloads/archive/<版本>/`。宿主机单元测试电池重新可构建：生成夹具后（`tests/gen_rsa_fixtures.sh`、`tests/gen_x509_fixtures.sh`；X.509 测试在本机取到的证书链上运行）`tools/run_host_tests.py` 报告 20 通过、0 失败、0 跳过，没有夹具的树上为 18 通过、两个夹具测试跳过；`host_scsi_test.c` 能在当前树上编译。
3. **PMM 位图的每个写入者都在中断原子性下运行（`WP-08-P0-04-pmmrace-pmm-bitmap-irq-race-Fixed`，旧 K-04）。** `mem_pmm_reserve_region()` 是最后一个未加保护的写入者；竞争探针自己的清理每次只释放 400 页中的 8 页。同一次启动跑三轮 `pmmrace`：各 20000 轮，0 次撕裂分配。
4. **OCBL 菜单在 OVMF 下接受按键（`WP-tui-input-encoding-hardening-P2-06-ocbl-menu-no-keyboard-under-ovmf-Fixed`，旧 K-06）。** EFI 形态原先只轮询 16550；现在自行启动 PS/2 控制器并先于串口轮询它，与 BIOS 形态走同一条通路。以 QEMU 显示器的 `sendkey` 实测：Down 移动高亮并停止倒计时，Down + Enter 启动第二项；SeaBIOS 的对照行为相同。
5. **UEFI 轨道列出并启动其他磁盘（`WP-runtime-hardening-and-experience-rebase-P2-07-uefi-track-no-nonboot-disk-scan-Fixed`，旧 K-07）。** OCBL 的 RAW 形态在 ExitBootServices 之后驱动四个传统 IDE 槽位（`ocbl/efi/ocbl_ide.c`：ATA PIO、IDENTIFY、LBA28）；在带第二块 IDE 磁盘的 OVMF 下，菜单列出 `OCOS: Open Cube OS (hd1 p1)` 并从该磁盘启动 OCIRE。范围说明：AHCI、NVMe 与 virtio-blk 磁盘在 ExitBootServices 之后没有加载器驱动（内核的存储层同样不驱动 AHCI 或 NVMe）。
6. **从挂载路径 exec 与 WP-12 门禁（`WP-10d-P3-02-exec-elf-from-sd-card-unsupported-Fixed`，旧 KI-WP10D-02；`WP-12_WP-10d-P3-05-wp12-watchdog-e2e-gate-stale-Fixed`，旧 KI-WP10D-05）。** `l1_path_ok()` / `l1_path_load()` 经 VFS 按绝对路径加载 ELF（8 槽缓存）；`sys_execve` 透传路径：`/tmp/dl2.elf` 运行，`/tmp/../tmp/dl2.elf` 被拒绝。内核在只读根上重新挂载 `/var/log`，门禁的断言跟随 3.0.0 用户面，`tools/build_release.sh` 把它作为会终止发布的门禁运行：14/14。
7. **内核加固与有界等待（第 46、47、48 条；`WP-03-P2-02-bare-sti-hlt-park-in-four-paths-Fixed`、`WP-03-P3-01-kill-refusal-reports-generic-error-Fixed`）。** `core_syscall_write` 与 `_and_exit` 用 `mem_vmm_is_mapped_user` 检查用户窗口；`sys_mem_mprotect` 拒绝起点在窗口之下的范围；`fork` 复制父进程的每一个在位叶项，含 PROT_NONE 页。stdin 读等待、`SYS_READLINE` 行读取器与 TUI 控制台按键等待改为由单次定时器唤醒的阻塞（`core_kthread_sleep_ms`），不再是忙等待；`kill` 返回 -OC_EPERM、-OC_ESRCH 或 -OC_EINVAL，并以中英两种文字打印对应的消息。
8. **工具与文档缺陷（第 49、51 至 55、60、61、62 条与 WP-06g2 的两条）。** `INTERFACES.md` 的说明段落译出（23 个单元；标识符表按设计原样保留）；HTTPS E2E 运行器等待服务器的结束标记（97 秒内 8/8；过去空转到 500 秒的截止时间）；没有 ISO 链接的历史行不再渲染链接；3.0.0-NAK 草稿 Release 已删除（HTTP 204，回读 404；页面保留历史说明）；`vmkernelpt` 打印中英两种文字（22 条 L0 字符串）；三个发布工具经 curl 的标准输入配置或 git 环境传递凭据，从不放在命令行上；README 与 KNOWN_ISSUES 的字面加粗标记重新渲染为加粗；输入法词库现有 1550 条（新增 928 条）；两条台账正文在代码推进后已按代码重写；报告点名的证据在发布前被检查为已提交（`tools/release_checks.py evidence`）。
9. **WP-10c-fix1 的回溯更正（`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Fixed`，旧 KI-WP11B-40）。** 标签 `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1` 移到返工提交 `52a0f600d`（资产是该提交的构建 601）；Release 正文更正为返工后的事实（构建 601、L1 33/33）并回读一致；已发布的 ISO 再次启动（pc 的 BIOS 与 UEFI 双绿；dhtest 5/5；在 q35 上该 ISO 表现出早于它的 KI-WP11B-19）。资产未替换，没有重写历史提交。
10. **发布链自检（第 63、64、65 条）。** `tools/release_checks.py` 在通过门禁的构建上记录四个资产的来源（`record`），在上传任何内容之前对照它检查标签（`tag`：标签所指提交即记录的提交、树是干净的、资产仍与记录的摘要一致），检查报告点名的证据路径都已提交（`evidence`），并检查生成的 CI 粒度记录与工作流文件一致（`ci`）；`tools/build_release.sh` 在 WP-12 门禁失败、CI 记录过期、树或构建出的站点上出现工作环境痕迹时终止（`tools/audit/scan_privacy.sh`）。公开的扫描词表不再写着非公开归档仓的名字（它以本地 `--words` 扩展传入）；完整的证据树（1516 个文件）移入归档，公开树保留 9 个记录文件，在维护的文档里的引用写明是已归档的证据。README 写明该项目由 AI 辅助开发。
11. **一个行数、完整的镜像、有一条未修条目而没有已立项条目的台账。** 发行树枚举为 **196,782 行 / 898 个文件**（`docs/data/stats.json`；相对 fix4 净增 948 行、2 个文件）；每个历史面陈述同一个数字，每个页面上的说明写明相对上一版事实源的增量（`tools/audit/verify_history_line_caliber.py`：ALL MATCH）。`docs/data/issue_ledger.json` 在本 Tag 所在提交时共 **149 条**：已修复 129、已关闭 10、真机待验 6、环境限制 3、未修 1，没有已立项（未修）条目（未修的第 73 条是监督启动之后恢复 shell 在双槽恢复盘上的诊断）；其中 107 条有旧编号并保留。中文镜像：`tools/audit/zh_mirror_check.py` ALL MATCH，226 条（推送本 Release 时的 `main`）。
12. **树里的三个磁盘启动电池重新运行，它们发现的内核缺陷已修复（第 66 至 70、72 条；第 73 条未修）。** OCIRE 恢复电池、OCIRE 监督启动与 A/B 更新链自 L1 程序迁到发布介质以来没有再运行过，也不在任何门禁里；把发布 ISO 作为程序介质接上之后它们能跑，并发现：自真实根重构以来启动时从未识别出 A/B 更新磁盘（槽位挂载需要一个可写的父目录：重新出现 `abupdate: A/B disk found, slots mounted`）；只读发布介质上配置既读不到也设不了，更新向导每次启动都停在第三步（读取回退到编译默认值，`config set` 在会话内有效并如实说明）；更新检查把一次空的接收窗口当成超时（向导的安装步骤每次都失败）；复位停滞的光驱在这次启动里不再注册；AML 解释器带着开机自检留下的满操作数栈加载 DSDT，自 2026-12-04 起没有解析出任何睡眠状态（`acpitest` PASS，S3 至 S5 解析成功，`power suspend` 重新可用）。在发行树上实测：A/B 链 10/10（`=== update full-chain: ALL PASS`：启动、DHCP、配置、状态、向导直到刷写、以包内核重启进入槽 B、两项逐字节核对），OCIRE 电池 6/6（以一次性测试密钥签名刷写槽 B、防变砖、两次启动失败转入 OCIRE、失效 S3 唤醒向量的菜单），监督电池的无监督用例通过而两个监督用例的嵌入检查通过并止于其盘上验证步骤（未结，第 73 条）；电池的无监督用例在 Tag 所在提交上仍期待整盘表面开放（WP-compat-and-security-hardening B2 已于 2026-11-25 将其关闭）；自本 Tag 之后 `main` 上的提交 `3866967a2` 起期待拒绝（第 72 条）。`docs/dev/e2e-suites.md` 列出这三个电池。同一轮里还发现站点的 CI 门禁页自 2026-11-15 起发布时没有正文（GitHub Actions 表达式被当成 Vue 插值；第 74 条）：页面重新渲染出正文，`website/build.sh` 遇到任何页面的渲染错误即停。

**只在 QEMU 上验证**（`rtl8139`、`e1000`，严格矩阵另在 pc 与 q35 上）；本包没有任何一项在真机上跑过。真机待验（各附代码审阅与记录）：RTL8169/8168/8125/8126 各代的 MSI / MSI-X 与多队列 + RSS、i40e 的 FIRSTQ 与队列基址路径、E810 的 `ice` 数据通路（按所引寄存器描述实现；QEMU 没有 E810 型号）与非 RTL8139 各代。环境限制：WP-10c 的 SCSI 压力停顿（KI-WP10C-01）在当前主机上 96 次带跟踪的通过、共 72 GB 没有复现；驱动、QEMU 10.0.13 的 LSI53C895A 模型与两代模型的源码审阅已记录，该项标注真机待验；i40e 与 ice 的型号、E835 / I217 的数据手册在此无法获得。E835 与 I217 的官方数据手册没有取到（只有产品页、简介与第三方镜像）；对应条目如实写明。

**发行构建 704 上的门禁**

| 门禁 | 结果 |
|---|---|
| 发行构建（`tools/build_release.sh --deep`） | **ALL GATES PASSED**：干净构建；可复现检查 PASS（两次干净构建的 ELF 逐字节相同）；BIOS 与 UEFI 引导门禁 PASS（各跑了一个 L1 程序并在 `uname` 里认出发行版本）；深度门禁 PASS（`p0leak` 围栏、WP-12 看门狗日志 E2E 14/14）；发行数据（CI 粒度记录与工作流文件一致）；占位门禁 PASS（362 个文件，6 句豁免）；树的边界扫描 0 命中；站点构建无渲染错误，构建出的站点边界扫描 0 命中 |
| 四组件（打 Tag 的树上各自从零重建） | `make all`、`ocbl-bios`、`ocse-elf`、`ocire-kernel` 各 **0 error / 0 warning**；重建的 ISO 与暂存的发行 ISO 逐字节相同 |
| L1 电池（严格判定） | pc、q35、`rtl8139` 上各 **33/33** |
| 全量门禁（严格） | e1000 与 `rtl8139` 上各 **35/35** |
| 严格启动矩阵 | **BIOS + UEFI × pc + q35 四轨 GREEN**，每轨跑了 L1 程序 |
| 吞吐（`rtl8139`） | 64 MiB 单流、4 × 16 MiB，各 **100% 字节校验**；对端完整送出每一条流 |
| 上层协议 | DHCP（10.0.2.15）、DNS（`example.com` 有应答）、ICMP（4 个应答）、ARP（请求 2、应答 2）、HTTP（保存 17943 字节）；**UDP 校验和收发各 12/12 有效**；HTTPS **8/8**；SSH E2E **ALL PASS**（ssh-exec、sshd-listen、sshd-exec、sshd-capture-log）；`dhtest` **5/5**；TCP：丢弃 SYN 后重发（0 次失败连接）、丢段恢复（丢 7 段，重传 7） |
| 磁盘启动电池 | WP-07 电池 **6/6**；A/B 更新链 **ALL PASS**（10 个环节）；监督电池（`3866967a2` 的工具）：无监督用例通过，两个监督用例的嵌入检查通过并止于未结的验证步骤（第 73 条）；`pmmrace` 三轮各 20000 轮、0 次撕裂分配；输入法 E2E PASS；宿主机测试在生成夹具后 20 通过、0 失败、0 跳过 |
| 发行 ISO 上的启动探测 | **40 次启动 40 次正常**：每次 `hello` 与 `uname -a`（写出发行版本） |
| 发行 ISO 上的 `help -a` | 与命令页和词典所依据的清单逐行相同（316 行程序） |

**CI**：`537be083a` 之后的十二个提交逐个推送（`git push <提交>:refs/heads/main`），间隔 67 至 99 秒；每次推送触发一次工作流运行（`.github/workflows/build.yml`：`-Werror` 下 `make all`、产物校验、`make clean`），**12 次全部 `success`**——运行 `52379542274`、`52379740637`、`52379936792`、`52380124791`、`52380316952`、`52381453837`、`52381642029`、`52381913705`、`52382117314`、`52382307184`、`52382496589`、`52382685094`，2026-12-28 20:30 至 20:51 UTC。`ecc4cd2a4` 的推送两次在 TLS 层失败（`TLS library recv error (-110)`，rc = 128），没有任何内容到达远端（经 API 读回远端 `main` 仍是 `b5018e98f`），第三次成功。CI 只编译、不启动；启动与回归门禁即上表各项，在本包的主机上以 QEMU 运行。标签 `v3.0.0-WP-11b-realtek-wired-nic-fix5` 在其提交 `f7f8f2bca` 的运行结论为 `success` 之后推送；`tools/release_checks.py tag` 的应答：标签所指提交即记录的四个资产的来源、树干净、四个摘要自通过门禁的构建以来未变。记录随本 Tag 之后 `main` 上的提交入库：`evidence/wp-11b-realtek-wired-nic-fix5/release-chain.txt`。

### 新增接口

- `tools/release_checks.py`（`record` / `tag` / `evidence` / `ci [--write]`）：四个资产的来源记录、上传前的标签核对、报告点名的证据已入库的检查、CI 粒度记录与工作流文件的一致检查；`tools/build_release.sh` 在它们失败时终止。
- `tools/archive_downloads.py <上一版> <当前版>`：上一版的站点下载名在 `downloads/archive/<版本>/` 保留一个周期。
- `tools/audit/scan_privacy.sh` 的 `--words`（本地词表扩展，公开词表不再带任何非公开归档的名字）、`tools/audit/neutralize_boundary.py`、`tools/audit/verify_history_line_caliber.py` 与 `tools/history_line_caliber.py`（行数口径与相对上一版事实源的增量说明）。
- `ocire/ocire.mk` 的 `OCIRE_ED25519_PUB`：电池以一次性公钥编译恢复内核，不触碰已提交的锚点；`tools/make_esp_disk.sh` 按 HeaderSize 计算 GPT HeaderCRC32。
- 内核：`bus_pci_early_init()`（kmain 第 1a-2 步枚举 PCI 总线）、`core_kthread_sleep_ms()`（单次定时器阻塞）、`l1_path_ok()` / `l1_path_load()` 与经 VFS 的 `execve`、`lib_config_*` 的会话写入语义、`ota_update_url_fresh()`、L0 键 `selfhost_cmds_config_config_saved_session_only`、`AML_NS_MAX_NODES` 256 与 `AML_NS_MAX_VALUES` 128。
- `ocbl/efi/ocbl_ide.c`（RAW 形态在 ExitBootServices 之后驱动四个 IDE 槽位）与 EFI 形态的 PS/2 轮询。
- `tests/gen_rsa_fixtures.sh`、`tests/gen_x509_fixtures.sh`（宿主机测试的夹具）；`tools/ime_phrases.txt`（1550 条）；`docs/dev/e2e-suites.md` 第 11 节（三个磁盘启动电池）。

### Assets (4)

- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix5.iso` - bootable ISO (BIOS + UEFI) - 10,377,216 bytes - `86c793751760c14ca81058f521d9fc3b9d1846eda8f8c8a94b86e00ab2a6f613`
- `ocse-3.0.0-WP-11b-realtek-wired-nic-fix5.iso` - install-environment ISO - 5,335,040 bytes - `758f431da69bd8235be913dd7303458ef1bdf837f66bb152cf7934105458c40a`
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix5-update.tar.gz` - OTA update package - 1,238,995 bytes - `c2e4516969075ae7dee793c9bb79830252436cb6769401b56df9c1bbc6a7efb6`
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix5-src.zip` - deterministic source zip (cut from the tag) - 18,693,474 bytes - `9e754f6390d2123ddc787a3df9ebb3a641f644626712ba4094333cc021e0fe93`

The four digests are the digests of the gated build (`tools/release_checks.py record` and `tag`) and the digests the Releases API reports for the uploaded assets; SHA-256 of the ISO is on the download page.

## Evidence in this repository

- Closing report: `docs/reports/WP-11b-fix5-结项报告.md`.
- `evidence/wp-11b-realtek-wired-nic-fix5/` (the package's evidence; the complete transcripts, battery logs and boot captures are archived outside the repository):

  - `evidence/wp-11b-realtek-wired-nic-fix5/scsi-stall-reproduction.txt`
  - `evidence/wp-11b-realtek-wired-nic-fix5/fix-verification.txt`
  - `evidence/wp-11b-realtek-wired-nic-fix5/release-regression.txt`
  - `evidence/wp-11b-realtek-wired-nic-fix5/release-chain.txt`
  - `evidence/wp-11b-realtek-wired-nic-fix5/release-boundary-scan.txt`
  - `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/retro-correction-2026-12-28.txt`, `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/reverify-2026-12-28.txt` - the retro-correction of WP-10c-fix1 and the re-verification of its published ISO.
- `evidence/website-facts/reconciliation.md` - the fact reconciliation table of the verifier.

## Assets (Releases API, read on 2026-12-28)

| Asset | Size (bytes) | SHA-256 (Releases API `digest`) |
|---|---|---|
| `ocse-3.0.0-WP-11b-realtek-wired-nic-fix5.iso` | 5,335,040 | `758f431da69bd8235be913dd7303458ef1bdf837f66bb152cf7934105458c40a` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix5-src.zip` | 18,693,474 | `9e754f6390d2123ddc787a3df9ebb3a641f644626712ba4094333cc021e0fe93` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix5-update.tar.gz` | 1,238,995 | `c2e4516969075ae7dee793c9bb79830252436cb6769401b56df9c1bbc6a7efb6` |
| `opencube-3.0.0-WP-11b-realtek-wired-nic-fix5.iso` | 10,377,216 | `86c793751760c14ca81058f521d9fc3b9d1846eda8f8c8a94b86e00ab2a6f613` |

The ISO digest above is the digest of the staged asset the gates ran on.

---

[← Back to the complete version archive](./index)
