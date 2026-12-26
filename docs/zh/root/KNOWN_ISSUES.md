<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- GENERATED zh mirror of the repository-root KNOWN_ISSUES.md - maintained by
     tools/docs/gen_zh_root.py (translation memory tools/docs/zh_root_tm.json);
     the source of truth is the root file. Entries: 120, translated in full: 77,
     title only: 0, body only: 0, English verbatim: 0, source already Chinese: 43 -->

# 已知问题

已知缺陷及其状态的滚动记录。2.0.0 发布带着下面十七条问题
（由 2.0.0 postcheck 发现，`audit/2.0.0-postcheck/` 在私有
镜像中）；**全部十七条在 2.1.0 修复**。v1 时代的问题档案
在 `docs/archive/KNOWN_ISSUES.md`。

## ## 问题台账 - 新命名下的全部问题

问题命名规范见 `docs/dev/naming-nak.md` 的“问题命名”一章。数据源是 `docs/data/issue_ledger.json`，`tools/audit/issue_ledger.py check` 校验，`resolve` 后跟旧编号、新编号或其一部分即可查询。状态是实时状态：取条目自身及其后被引用处的最新陈述，依据列写明出处；没有后续陈述的沿用条目最后写下的状态。状态随事实变化，全名随之变化，不含状态的前缀不变。

| 新编号 | 旧编号 | 等级 | 状态 | 所属 / 发现工作包 | 依据 |
|---|---|---|---|---|---|
| `WP-02-P1-01-ocire-embed-ocos-side-unimplemented-Fixed` | 无 | P1 | 已修复 | WP-02 / WP-02 | CLOSED by WP-03 G4 (supervised battery 3/3) |
| `WP-03-P3-01-kill-refusal-reports-generic-error-Reserved` | 无 | P3 | 已立项（未修） | WP-03 / WP-03 | declared post-WP-03 limitation (by design); no later change recorded |
| `WP-03-P2-02-bare-sti-hlt-park-in-four-paths-Reserved` | 无 | P2 | 已立项（未修） | WP-03 / WP-03 | declared post-WP-03 limitation; a timed-block wakeup primitive is future scheduler work |
| `WP-03-P3-03-direct-boot-entry-unsupervised-Closed` | 无 | P3 | 已关闭 | WP-03 / WP-03 | declared post-WP-03: a direct boot is unsupervised by definition |
| `WP-06g1-P2-01-make-all-does-not-rebuild-userprogs-Fixed` | 06g1-catch-2 | P2 | 已修复 | WP-06g1 / WP-06g1 | CLOSED by WP06g2: userprogs_data.h is a real make target |
| `WP-06g2-P1-01-pypinyin-import-breaks-clean-ci-Fixed` | 无 | P1 | 已修复 | WP-06g2 / WP-06g2 | delivery-fix addendum: the generator is self-contained |
| `WP-06g2-P1-02-site-data-stray-brace-syntax-error-Fixed` | 无 | P1 | 已修复 | WP-06g2 / WP-06g2 | delivery-fix addendum: structure repaired, stable line restored |
| `WP-06g2-P3-03-workflow-branch-filter-phantom-Closed` | 无 | P3 | 已关闭 | WP-06g2 / WP-06g2 | the "branches: ain]" entry was a terminal-transcription artifact; retired |
| `WP-06g2-P3-04-run-fix4-regression-stale-assertions-Reserved` | 无 | P3 | 已立项（未修） | WP-06g2 / WP-06g2 | the v2.x-era battery asserts the oc> boot flow; tools/run_fix4_regression.py still carries that assertion in the current tree (checked in WP-11b-fix4); it needs an assertion refresh |
| `WP-06g2-P3-05-l0-diag-bodies-keep-english-text-Fixed` | 无 | P3 | 已修复 | WP-06g2 / WP-06g2 | the WP-i18n-rebase-and-json-tool L0 resource (etc/i18n/l0/{en,zh}.json, 1195 keys incl. wp_* and diag_l1_*) carries the diagnostic/test-class text through l0_tr_() (checked in WP-11b-fix4); English column headers and state words are the zh_CN convention that stands |
| `WP-06g2-P3-06-tui-desktop-pages-remain-english-Fixed` | 无 | P3 | 已修复 | WP-06g2 / WP-06g2 | the desktop pages render through tui_tr(en, zh) pairs (svc_tui_dt_*.c, checked in WP-11b-fix4); the package that introduced them was not traced |
| `WP-06g2-P3-07-ime-phrase-library-622-words-Reserved` | 无 | P3 | 已立项（未修） | WP-06g2 / WP-06g2 | declared WP06g2 boundary; tools/ime_phrases.txt holds 622 entries (WP-11b-fix4 count) |
| `WP-07-P3-01-make-test-host-programs-do-not-build-Reserved` | K-01 | P3 | 已立项（未修） | WP-07 / WP-07 | declared at the WP-07 close-out; WP-11b-fix4 run of tools/run_host_tests.py (make test): 17 passed, 1 build-failed (host_scsi_test.c: undefined reference to driver_block_part_unregister_children), 2 skipped for fixtures |
| `WP-07-P2-02-uefi-payload-dies-with-i6300-watchdog-Reserved` | K-02 | P2 | 已立项（未修） | WP-07 / WP-07 | declared at the WP-07 close-out; carried over unchanged; predates WP-07 |
| `WP-07-P3-03-update-site-cdn-cached-assets-Reserved` | K-03 | P3 | 已立项（未修） | WP-07 / WP-07 | declared at the WP-07 close-out; carried over unchanged |
| `WP-08-P0-04-pmmrace-pmm-bitmap-irq-race-Reserved` | K-04 | P0 | 已立项（未修） | WP-08 / WP-08 | pre-existing PMM IRQ-atomicity; the WP-08 record names it a separate work package; no later fix recorded |
| `WP-08-P1-05-fresh-clone-rotates-ocire-key-Reserved` | K-05 | P1 | 已立项（未修） | WP-08 / WP-08 | ocire/ocire.mk still orders the key file only by the generator's mtime (checked in WP-11b-fix4); carried over |
| `WP-08_WP-presentation-consistency-audit-P0-03-wp08-release-manifest-package-size-off-by-one-Fixed` | PA-03 | P0 | 已修复 | WP-08 / WP-presentation-consistency-audit | hotfix 2379f93b |
| `WP-09_WP-11a-P1-12-sshd-misblocked-packet-after-newkeys-Fixed` | KI-WP11A-12 | P1 | 已修复 | WP-09 / WP-11a | pre-existing WP-09 sshd defect; FOUND+FIXED in WP-11a (KI-WP11A-15, -17, -18), server direction 5/5 |
| `WP-10_WP-11a-P1-13-https-tls-handshake-fails-false-positive-gate-Fixed` | KI-WP11A-13 | P1 | 已修复 | WP-10 / WP-11a | the TLS client was last touched by WP-10; FOUND+FIXED in WP-11a, final 8/8 PASS |
| `WP-10-audit-p2-fix4_WP-11b-fix4-P3-51-https-e2e-server-log-wait-spins-to-deadline-Reserved` | 无 | P3 | 已立项（未修） | WP-10-audit-p2-fix4 / WP-11b-fix4 | found while running the pre-commit regression of WP-11b-fix4: server_log_wait() of tools/run_fix4_https_e2e.py returns early only on the markers close_notify / client closed / FAIL; the test server prints none of them and exits, so the read of the exhausted pipe returns at once and the loop runs to its deadline - measured 400 s after the main pass and 500 s after the observe pass; the step took 16 min 45 s (8/8 checks PASS); the results are not affected; registered, not fixed: outside the six items of the package |
| `WP-10c-P2-01-scsi-stress-intermittent-stall-lsi-Reserved` | KI-WP10C-01 | P2 | 已立项（未修） | WP-10c / WP-10c | not fixed in WP-10c: needs an environment that observes the host block layer's async completion |
| `WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Reserved` | KI-WP11B-40 | P2 | 已立项（未修） | WP-10c / WP-11b | WP-10c-fix1 (rechecked in WP-11b-fix4: Releases API read-only, git, the published ISO booted): the tag points at the parent of the rework commit; the Release body is the base package's text (build 599, L1 30/33) while the assets are build 601; six logs named by the closing report and the commit message were never committed (only l1_reg_fix1.out); registered as Reserved, the published tag, body and assets were not touched |
| `WP-10d-P1-01-early-boot-pf-sdhci-bar-window-Fixed` | KI-WP10D-01 | P1 | 已修复 | WP-10d / WP-10d | FIXED in WP-10d, re-verified 10/10 boots |
| `WP-10d-P3-02-exec-elf-from-sd-card-unsupported-Reserved` | KI-WP10D-02 | P3 | 已立项（未修） | WP-10d / WP-10d | OPEN by design: explicitly out of scope for WP-10d |
| `WP-10d-P2-04-dhtest-2048-bit-modexp-under-tcg-Closed` | KI-WP10D-04 | P2 | 已关闭 | WP-10d / WP-10d | recorded as an environment limit; from WP-11b on dhtest completes 5/5 on this host (WP-11b and WP-11b-fix3 reports) |
| `WP-10d-P0-06-every-uefi-boot-panics-watchdog-init-Fixed` | KI-WP10D-06 | P0 | 已修复 | WP-10d / WP-10d | FIXED in WP-10d (ICH9 RCBA GCS page mapped) |
| `WP-10d-P2-07-gen-api-docs-purges-command-pages-Fixed` | KI-WP10D-07 | P2 | 已修复 | WP-10d / WP-10d | the release chain passes --l1-registry / --help-capture and the generator refuses the downgrade (KI-WP11B-36, KI-WP11B-43, WP-11b-fix3) |
| `WP-10d-P1-08-publish-site-deployed-nothing-Fixed` | KI-WP10D-08 | P1 | 已修复 | WP-10d / WP-10d | FIXED in WP-10d |
| `WP-10d_WP-11b-fix4-P3-55-publish-tools-pass-token-on-curl-command-line-Reserved` | 无 | P3 | 已立项（未修） | WP-10d / WP-11b-fix4 | found at the closing of the package while reading the token trace scan: three tools of the repository hand the Authorization header to curl as a process argument - tools/publish_site.py (every API call of a site publish, so the token is in the argument list of the curl process for the length of each call), tools/github_release_wp08.sh (two calls of the WP08 release helper, reading GITHUB_TOKEN) and the usage note of tools/gen_history_docs.py; any process of the same host can read it while it runs (a single-user sandbox in this package; the two local push helpers were moved to the git environment in fix3, old KI-WP11B-39); passing the header through curl's standard-input configuration instead is a change of the tools after the Release - Reserved |
| `WP-11a-P0-01-msix-enable-dereferences-unmapped-bar-Fixed` | KI-WP11A-01 | P0 | 已修复 | WP-11a / WP-11a | FOUND+FIXED in WP-11a |
| `WP-11a-P1-02-pci-enumerate-wipes-bar-virt-alias-Fixed` | KI-WP11A-02 | P1 | 已修复 | WP-11a / WP-11a | FOUND+FIXED in WP-11a |
| `WP-11a-P1-03-nic-update-stats-never-called-Fixed` | KI-WP11A-03 | P1 | 已修复 | WP-11a / WP-11a | FOUND+FIXED in WP-11a |
| `WP-11a-P2-04-i217-i218-no-datasheet-RealHW-Pending` | KI-WP11A-04 | P2 | 真机待验 | WP-11a / WP-11a | I217 implemented from the A-grade manual, I218 from the same family at B grade (WP-11a closing report) |
| `WP-11a-P1-05-ixgbe-rss-hash-wrong-field-Fixed` | KI-WP11A-05 | P1 | 已修复 | WP-11a / WP-11a | FOUND+FIXED in WP-11a |
| `WP-11a-P1-06-i40e-assumes-firstq-zero-RealHW-Pending` | KI-WP11A-06 | P1 | 真机待验 | WP-11a / WP-11a | FOUND+FIXED: the queue base is read at probe; real hardware pending (WP-11a closing report) |
| `WP-11a-P1-07-e810-ice-datapath-not-implemented-RealHW-Pending` | KI-WP11A-07 | P1 | 真机待验 | WP-11a / WP-11a | FOUND+FIXED: 1069 lines incl. TX/RX ring; real hardware pending (WP-11a closing report) |
| `WP-11a-P2-08-e835-no-register-datasheet-b-grade-RealHW-Pending` | KI-WP11A-08 | P2 | 真机待验 | WP-11a / WP-11a | B-grade implementation, 819 lines; real hardware pending |
| `WP-11a-P3-09-qemu-e1000e-no-rx-multiqueue-Env-Limit` | KI-WP11A-09 | P3 | 环境限制 | WP-11a / WP-11a | max_queue_num is always 0 under a user-mode netdev |
| `WP-11a-P2-10-tcg-throughput-0-116-mib-per-s-Env-Limit` | KI-WP11A-10 | P2 | 环境限制 | WP-11a / WP-11a | bounded by the upper TCP buffers and TCG |
| `WP-11a-P2-11-s3-resume-replay-only-e1000e-Fixed` | KI-WP11A-11 | P2 | 已修复 | WP-11a / WP-11a | FOUND+FIXED: ice/igb/ixgbe resume hooks added (WP-11a closing report) |
| `WP-11a-P2-14-rtc-as-drain-clock-truncated-transfers-Closed` | KI-WP11A-14 | P2 | 已关闭 | WP-11a / WP-11a | SELF-INFLICTED then RESOLVED BY REVERT |
| `WP-11a-P1-15-sshd-second-banner-on-live-session-Fixed` | KI-WP11A-15 | P1 | 已修复 | WP-11a / WP-11a | REAL kernel defect FOUND and FIXED |
| `WP-11a-P3-16-https-7of7-was-a-false-positive-Closed` | KI-WP11A-16 | P3 | 已关闭 | WP-11a / WP-11a | HISTORICAL FALSE POSITIVE, retracted; kept as the record of the mechanism |
| `WP-11a-P1-17-sync-serial-logging-on-ssh-path-Fixed` | KI-WP11A-17 | P1 | 已修复 | WP-11a / WP-11a | REAL kernel defect FOUND and FIXED (426 s -> 29,180 ticks) |
| `WP-11a-P1-18-ssh-receive-idle-timeout-8s-Fixed` | KI-WP11A-18 | P1 | 已修复 | WP-11a / WP-11a | REAL kernel defect FOUND and FIXED (SSH_RECV_IDLE_TICKS = 1500) |
| `WP-11a-P2-19-gate-pass-predicate-fires-early-Fixed` | KI-WP11A-19 | P2 | 已修复 | WP-11a / WP-11a | the check is paired with a serial-idle barrier |
| `WP-11b_WP-10d-P0-03-fork-gp-noncanonical-source-frame-Fixed` | KI-WP10D-03 | P0 | 已修复 | WP-11b / WP-10d | the fault class of KI-WP11A-20; removed by the KI-WP11B-11 fix in WP-11b-fix1 (7020 forks, 0 halts); not re-tested on its own |
| `WP-11b_WP-11a-P0-20-fork-gp-in-address-space-copy-Fixed` | KI-WP11A-20 | P0 | 已修复 | WP-11b / WP-11a | one-off #GP in WP-11a; the class was root-caused and removed in WP-11b-fix1 (KI-WP11B-11) |
| `WP-11b-P1-01-l0-i18n-table-not-regenerated-Fixed` | KI-WP11B-01 | P1 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b |
| `WP-11b-P1-02-pci-irq-line-and-pin-swapped-Fixed` | KI-WP11B-02 | P1 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b |
| `WP-11b-P1-03-rtl8139-64k-rx-ring-not-selected-Fixed` | KI-WP11B-03 | P1 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b |
| `WP-11b-P1-04-rtl8139-rx-length-includes-crc-Fixed` | KI-WP11B-04 | P1 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b |
| `WP-11b-P0-05-second-ifconfig-hw-triple-fault-Fixed` | KI-WP11B-05 | P0 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b (SELF-INTRODUCED) |
| `WP-11b-P2-06-msi-multiqueue-rss-realtek-real-hw-RealHW-Pending` | KI-WP11B-06 | P2 | 真机待验 | WP-11b / WP-11b | formal environment-limit record of WP-11b-fix1; still real hardware pending and not passed |
| `WP-11b-P1-07-vlan-offload-tso-lro-realtek-RealHW-Pending` | KI-WP11B-07 | P1 | 真机待验 | WP-11b / WP-11b | IMPLEMENTED in WP-11b-fix1; RTL8169 family from the datasheets, real hardware pending |
| `WP-11b-P1-08-tcp-timer-poll-races-send-Fixed` | KI-WP11B-08 | P1 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b |
| `WP-11b-P1-09-full-rx-buf-segment-dropped-no-ack-Fixed` | KI-WP11B-09 | P1 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b |
| `WP-11b-P1-10-tcpstats-line-buffer-overflow-Fixed` | KI-WP11B-10 | P1 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b |
| `WP-11b-P0-11-fork-gp-pf-recurrence-early-stack-overflow-Fixed` | KI-WP11B-11 | P0 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b-fix1: kernel stack moved off the static stack; 120 boots, 7020 forks, 0 halts |
| `WP-11b-P1-12-network-timeouts-tick-vs-hz-Fixed` | KI-WP11B-12 | P1 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b-fix1 |
| `WP-11b-P2-13-realtek-tester-real-wire-stock-behaviour-Fixed` | KI-WP11B-13 | P2 | 已修复 | WP-11b / WP-11b | all four items closed: item 1 by the KI-WP11B-12 fix (WP-11b-fix1); items 2, 3 and 4 fixed in WP-11b-fix2 (the entry's own fix2 status block) |
| `WP-11b-P1-14-ssh-host-key-generation-never-ends-Fixed` | KI-WP11B-14 | P1 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b-fix1 |
| `WP-11b-P1-15-ifconfig-netstat-packet-counters-Fixed` | KI-WP11B-15 | P1 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b-fix1 |
| `WP-11b-P2-16-publish-site-deletes-stale-paths-Fixed` | KI-WP11B-16 | P2 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b; since WP-11b-fix4 the publisher never treats a path under downloads/ as stale (the history download area downloads/archive/ must survive every publish) |
| `WP-11b-P1-17-nic-thru-4-stream-gate-first-stream-Fixed` | KI-WP11B-17 | P1 | 已修复 | WP-11b / WP-11b | FOUND by the fix1 regression, FIXED in WP-11b-fix1 |
| `WP-11b-P1-18-ipv4-udp-checksum-Fixed` | KI-WP11B-18 | P1 | 已修复 | WP-11b / WP-11b | FIXED in WP-11b-fix2 |
| `WP-11b-P0-19-q35-pci-testdev-boot-death-Fixed` | KI-WP11B-19 | P0 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b-fix2 |
| `WP-11b-P1-20-console-fallback-body-mojibake-Fixed` | KI-WP11B-20 | P1 | 已修复 | WP-11b / WP-11b | FIXED in WP-11b-fix2 |
| `WP-11b-P1-21-deep-gate-no-tmp-and-stale-verdicts-Fixed` | KI-WP11B-21 | P1 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b-fix2 (fs_root_mount_tmp) |
| `WP-11b-P1-22-process-table-pid-registration-Fixed` | KI-WP11B-22 | P1 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b-fix2 |
| `WP-11b-P2-23-fork-does-not-inherit-mmap-table-Fixed` | KI-WP11B-23 | P2 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in WP-11b-fix3 |
| `WP-11b-P1-24-syscall-bounded-waits-never-end-Fixed` | KI-WP11B-24 | P1 | 已修复 | WP-11b / WP-11b | handled where found; FIXED in WP-11b-fix3 |
| `WP-11b-P2-25-ahci-stress-verdict-Fixed` | KI-WP11B-25 | P2 | 已修复 | WP-11b / WP-11b | FOUND+FIXED in the tool's verdict (WP-11b-fix2) |
| `WP-11b-P3-26-fix1-l1-33of33-record-wrong-Closed` | KI-WP11B-26 | P3 | 已关闭 | WP-11b / WP-11b | CORRECTION of a fix1 record |
| `WP-11b-P0-27-destroy-frees-kernel-page-table-Fixed` | KI-WP11B-27 | P0 | 已修复 | WP-11b / WP-11b | FOUND and FIXED in WP-11b-fix2 (KI-WP11B-27 same-frame test) |
| `WP-11b-P1-28-sshd-no-listening-yield-orphan-race-Fixed` | KI-WP11B-28 | P1 | 已修复 | WP-11b / WP-11b | FOUND and FIXED in WP-11b-fix3 |
| `WP-11b-P2-29-mirrors-not-regenerated-Fixed` | KI-WP11B-29 | P2 | 已修复 | WP-11b / WP-11b | FOUND at the closing check, FIXED for this release; process root cause KI-WP11B-36 |
| `WP-11b-P2-30-g6-test-t5-not-rerunnable-Fixed` | KI-WP11B-30 | P2 | 已修复 | WP-11b / WP-11b | FIXED in WP-11b-fix3 |
| `WP-11b-P3-31-hello-and-print-u64-newline-Fixed` | KI-WP11B-31 | P3 | 已修复 | WP-11b / WP-11b | FIXED in WP-11b-fix3 |
| `WP-11b-P3-32-record-of-fix2-rule-for-later-packages-Closed` | KI-WP11B-32 | P3 | 已关闭 | WP-11b / WP-11b | RECORD of WP-11b-fix2; rule for later packages |
| `WP-11b-P3-33-boot-acceptance-logs-moved-to-delivery-Fixed` | KI-WP11B-33 | P3 | 已修复 | WP-11b / WP-11b | DONE in WP-11b-fix3 |
| `WP-11b-P3-34-fix2-fault-injection-tools-archived-Fixed` | KI-WP11B-34 | P3 | 已修复 | WP-11b / WP-11b | DONE in WP-11b-fix3 |
| `WP-11b-P3-35-fix2-dropped-select-wording-Closed` | KI-WP11B-35 | P3 | 已关闭 | WP-11b / WP-11b | CORRECTION of fix2 wording |
| `WP-11b-P2-36-website-static-numbers-Fixed` | KI-WP11B-36 | P2 | 已修复 | WP-11b / WP-11b | FOUND and FIXED in WP-11b-fix3 |
| `WP-11b-P2-37-website-stale-counts-Fixed` | KI-WP11B-37 | P2 | 已修复 | WP-11b / WP-11b | FOUND and FIXED in WP-11b-fix3 |
| `WP-11b-P2-38-three-releases-without-history-page-Fixed` | KI-WP11B-38 | P2 | 已修复 | WP-11b / WP-11b | FOUND and FIXED in WP-11b-fix3 |
| `WP-11b-P3-39-fix2-report-correction-Closed` | KI-WP11B-39 | P3 | 已关闭 | WP-11b / WP-11b | CORRECTION of a fix2 report |
| `WP-11b-P2-41-chinese-surface-gaps-Fixed` | KI-WP11B-41 | P2 | 已修复 | WP-11b / WP-11b | OPEN in WP-11b-fix3; CLOSED by WP-11b-fix4 (spec 4.4: the 64 issue bodies, the 10 history pages, the EN/ZH cross-check) |
| `WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed` | KI-WP11B-42 | P0 | 已修复 | WP-11b / WP-11b | NOT FIXED in WP-11b-fix3 (a scope decision); FOUND, measured and FIXED in WP-11b-fix4 (spec 4.3) |
| `WP-11b-P2-43-source-line-caliber-counts-generated-blobs-Fixed` | KI-WP11B-43 | P2 | 已修复 | WP-11b / WP-11b | FOUND and FIXED in WP-11b-fix3 |
| `WP-11b_WP-11b-fix4-P0-44-present-only-checks-count-kernel-leaves-Fixed` | 无 | P0 | 已修复 | WP-11b / WP-11b-fix4 | found while evaluating KI-WP11B-42; fixed by the same change set (owned-leaf rule in core_mm_vmm.c) |
| `WP-11b_WP-11b-fix4-P3-45-plain-diag-address-space-shares-kernel-pd-Fixed` | 无 | P3 | 已修复 | WP-11b / WP-11b-fix4 | read from the code while evaluating KI-WP11B-42; fixed by the same change set (cr3test PASS after) |
| `WP-11b_WP-11b-fix4-P3-46-core-syscall-write-dead-present-only-check-Reserved` | 无 | P3 | 已立项（未修） | WP-11b / WP-11b-fix4 | found while evaluating KI-WP11B-42; reachability of the entry not verified; unchanged |
| `WP-11b_WP-11b-fix4-P3-47-mprotect-below-window-reports-success-Reserved` | 无 | P3 | 已立项（未修） | WP-11b / WP-11b-fix4 | found while evaluating KI-WP11B-42; unchanged, no failing case measured |
| `WP-11b_WP-11b-fix4-P3-48-fork-skips-prot-none-pages-Reserved` | 无 | P3 | 已立项（未修） | WP-11b / WP-11b-fix4 | confirmed while evaluating KI-WP11B-42; the copy condition is unchanged |
| `WP-11b_WP-11b-fix4-P3-49-interfaces-md-bodies-remain-english-Reserved` | 无 | P3 | 已立项（未修） | WP-11b / WP-11b-fix4 | found while closing KI-WP11B-41: docs/zh/root/INTERFACES.md copies the 970 identifier-table rows and the English prose of INTERFACES.md verbatim (the translation memory declares the document language-neutral); no translation was written; whether the reference tables are to be translated is undecided |
| `WP-11b_WP-11b-fix4-P3-50-history-pages-quote-marker-escaped-Fixed` | 无 | P3 | 已修复 | WP-11b / WP-11b-fix4 | found while handling the 3.0.0-NAK history page: tools/gen_history_docs.py escaped the leading '> ' of quote lines into '&gt;' (89 files, 91 lines on docs/history and docs/zh/history); fixed in the generator (the quote marker is taken out before the escape and written back), the pages repaired |
| `WP-11b_WP-11b-fix4-P3-54-diag-vmkernelpt-output-not-localized-Reserved` | 无 | P3 | 已立项（未修） | WP-11b / WP-11b-fix4 | found at the closing of the package while checking the language rule (spec 19: every system string supports i18n): the ring-3 half of vmkernelpt (services/diag/src/svc_diag_l1.c) writes its lines with put(), which copies the text untranslated - as every line of that service does; the ten KI-42 lines this package added are English only and are in no translation table (etc/i18n/l0/en.json and zh.json hold 1,195 keys each, none of this service); the one klog line the kernel fix added (a VMM destroy that meets an untagged table is left in place) is English like every klog line; translating them means changing the service and the kernel after the Release - Reserved |
| `WP-11b_WP-11b-fix4-P2-56-history-docs-generator-raises-on-unquoted-line-Fixed` | 无 | P2 | 已修复 | WP-11b / WP-11b-fix4 | found at the closing of the package while writing this release's deep page: since the quote-marker repair of commit e22139105 (row 50) tools/gen_history_docs.py raised AttributeError in escape_angle_outside_code on every line that does not start with a blockquote marker - re.match(...).group(0) without a check for None - and a Release body's lines are not pre-quoted, so the generator could not write a page for any body; it had not been run since that commit (the deep pages of this package are written by a local script that calls the same function); fixed: the match result is checked and a line without a marker keeps an empty prefix; checked on lines that are plain, quoted, fenced and code-span, and by running the generator over 100 Releases to a scratch directory (exit 0, 100 pages, no line starting with a literal '&gt;') |
| `WP-11b_WP-11b-fix4-P3-57-download-dictionary-duplicate-key-Fixed` | 无 | P3 | 已修复 | WP-11b / WP-11b-fix4 | found at the closing of the package: commit 2d9ec2c40 wrote the text of the history download area into the Chinese dictionary of website/assets/i18n.js twice - two identical lines under the key dl.arch.sub (a duplicate key of an object literal: the page was shown from the second one, nothing looked wrong); the closing commit drops the duplicate line and states six earlier releases in the text; the 16 dl.arch.* keys now appear once in each dictionary |
| `WP-11b_WP-11b-fix4-P3-58-naming-rule-numbering-wording-Fixed` | 无 | P3 | 已修复 | WP-11b / WP-11b-fix4 | found at the closing of the package: the issue-naming chapter written in commit bfbbc22cf (docs/dev/)naming-nak.md and its Chinese page) said the number increases in the order of discovery within the pair of owner and finder, while the ledger numbers every issue in the order of discovery of the finding package - rows 51, 52 and 55 belong to WP-10-audit-p2-fix4, WP-14 and WP-10d and carry the next numbers of the sequence of WP-11b-fix4; the closing commit rewrites the rule as the data applies it (the validator checks a number per pair of owner and finder) |
| `WP-11b_WP-11b-fix4-P3-59-placeholder-exemption-code-span-Fixed` | 无 | P3 | 已修复 | WP-11b / WP-11b-fix4 | the exemption entry of WP-11b-fix2 (commit b4525904c) for the sentence of docs/zh/dev/coding-style.md did not match the page - the marker has been in a code span in that page since the tree was restored - and it stayed unseen because the gate looks at the files a release changed; this package touched the page (commit bfbbc22cf), it entered the scope and the first release build (at f2c49bfcf) stopped at the gate; commit 61991b6af made the backticks optional; the gate passes (8 sentences exempt) |
| `WP-11b_WP-11b-fix4-P3-60-bold-markers-render-literal-in-readme-and-known-issues-Reserved` | 无 | P3 | 已立项（未修） | WP-11b / WP-11b-fix4 | found at the closing of the package from a screenshot of the deployed Chinese deep page of this release (which carried one such marker of its own, repaired in the same closing commit): README.md (root, English; its mirror docs/root/README.md) - in the 'What it is' list a bold that opens on one source line and closes two lines later is broken because the second line starts with '+ ' and begins a new list item; the deployed page shows one pair of literal double asterisks (introduced by 153e60841 of WP-11b-fix3; the Chinese mirror shows none); docs/zh/root/KNOWN_ISSUES.md - four entries older than this package leave eight pairs of literal double asterisks on the deployed page (WP-happy-new-year-2027-P0-11: five lead-ins, WP-11a-P2-08: one, WP-10_WP-11a-P1-13: one, WP-11a-P2-14: one), the English root page none - a closing delimiter after a full stop or a bracket is followed directly by a letter, or a bold wraps code spans after a letter; counted on the deployed pages with the code spans removed and rendered block by block with markdown-it (CommonMark); repairing the older text means editing lines and their translation-memory strings - Reserved |
| `WP-12_WP-10d-P3-05-wp12-watchdog-e2e-gate-stale-Reserved` | KI-WP10D-05 | P3 | 已立项（未修） | WP-12 / WP-10d | pre-existing gate debt, 7 of 14 scenarios; no later update recorded |
| `WP-14_WP-11b-fix4-P3-52-history-table-iso-links-have-no-site-file-Reserved` | 无 | P3 | 已立项（未修） | WP-14 / WP-11b-fix4 | found in the reference audit of the 21 old download paths (spec 4.6): the ISO column of the 'Previous releases' table of the download page (website/assets/app.js) links `downloads/opencube-<version>.iso` for every row unless the row carries iso_url; only the current release and the six versions of the history download area have a file there (three sampled paths answer 404); those six carry iso_url to their archive copies since this package (measured 200 each; the sixth is the release before this one, whose site files moved to the archive when 3.0.0-WP-11b-realtek-wired-nic-fix4 became current); the fallback of the other rows is unchanged - outside the six items; Reserved |
| `WP-2.0.0-P0-01-v2-release-did-not-compile-on-ci-Fixed` | P-01 | P0 | 已修复 | WP-2.0.0 / WP-2.0.0 | all seventeen fixed in 2.1.0 (the table's own statement) |
| `WP-2.0.0-P1-02-release-note-numbers-contradict-Fixed` | P-02 | P1 | 已修复 | WP-2.0.0 / WP-2.0.0 | 2.1.0 release note uses the self-consistent ledger |
| `WP-2.0.0-P1-03-v1-to-v2-mapping-rows-missing-Fixed` | P-03 | P1 | 已修复 | WP-2.0.0 / WP-2.0.0 | Part 1c maps all 233 |
| `WP-2.0.0-P1-04-no-per-entry-interface-comparison-Fixed` | P-04 | P1 | 已修复 | WP-2.0.0 / WP-2.0.0 | INTERFACES.md Part 2c |
| `WP-2.0.0-P1-05-no-deletion-register-Fixed` | P-05 | P1 | 已修复 | WP-2.0.0 / WP-2.0.0 | INTERFACES.md Part 2d |
| `WP-2.0.0-P1-06-architecture-docs-described-v1-tree-Fixed` | P-06 | P1 | 已修复 | WP-2.0.0 / WP-2.0.0 | rewritten, EN + zh |
| `WP-2.0.0-P1-07-process-docs-stale-Fixed` | P-07 | P1 | 已修复 | WP-2.0.0 / WP-2.0.0 | all updated to the v2 reality |
| `WP-2.0.0-P1-08-no-per-app-l1-testing-Fixed` | P-08 | P1 | 已修复 | WP-2.0.0 / WP-2.0.0 | the 2.1.0 matrix adds the L1 per-app record |
| `WP-2.0.0-P1-09-makefile-comment-wrong-Fixed` | P-09 | P1 | 已修复 | WP-2.0.0 / WP-2.0.0 | comment corrected |
| `WP-2.0.0-P2-10-website-stats-stale-Fixed` | P-10 | P2 | 已修复 | WP-2.0.0 / WP-2.0.0 | update_website.sh regenerates the stats block |
| `WP-2.0.0-P2-11-main-tree-release-assets-missing-Fixed` | P-11 | P2 | 已修复 | WP-2.0.0 / WP-2.0.0 | 2.1.0 assets committed to the public main |
| `WP-2.0.0-P2-12-update-manifests-stale-Fixed` | P-12 | P2 | 已修复 | WP-2.0.0 / WP-2.0.0 | update_website.sh writes both copies |
| `WP-2.0.0-P2-13-evidence-logs-missing-Fixed` | P-13 | P2 | 已修复 | WP-2.0.0 / WP-2.0.0 | the five logs are real files of the 2.1.0 run |
| `WP-2.0.0-P2-14-command-count-caliber-Fixed` | P-14 | P2 | 已修复 | WP-2.0.0 / WP-2.0.0 | caliber stated in commands.json + INTERFACES.md |
| `WP-2.0.0-P2-15-manual-pages-stale-Fixed` | P-15 | P2 | 已修复 | WP-2.0.0 / WP-2.0.0 | 251 pages regenerated, EN + zh |
| `WP-2.0.0-P2-16-governance-docs-stale-Fixed` | P-16 | P2 | 已修复 | WP-2.0.0 / WP-2.0.0 | SYNC-RULES.md rewritten, WORK_LOG.md extended |
| `WP-2.0.0-P3-17-text-defects-Fixed` | P-17 | P3 | 已修复 | WP-2.0.0 / WP-2.0.0 | the link defect was a false positive; the rest corrected |
| `WP-2.1.0-P1-01-wp10-tui-suite-df-after-checkupdate-Fixed` | O-01 | P1 | 已修复 | WP-2.1.0 / WP-2.1.0 | fixed in 2.2.0 (kernel stack depth) |
| `WP-2.1.0-P1-02-wait4-fork-parent-tid-bookkeeping-Fixed` | O-02 | P1 | 已修复 | WP-2.1.0 / WP-2.1.0 | fixed in 2.2.0 (deterministic bookkeeping) |
| `WP-compat-and-security-hardening-P0-08-boot-banner-release-race-Fixed` | K-08 | P0 | 已修复 | WP-compat-and-security-hardening / WP-compat-and-security-hardening | CLOSED by construction in WP-severe-fix-and-closure: 20/20 boots |
| `WP-compat-and-security-hardening-P0-10-uefi-scene-single-bang-death-Fixed` | K-10 | P0 | 已修复 | WP-compat-and-security-hardening / WP-compat-and-security-hardening | CLOSED in WP-severe-fix-and-closure: the handoff magic check was the wrong PE behind the entry |
| `WP-happy-new-year-2027-P0-11-intermittent-early-boot-pf-lapic-window-Fixed` | K-11 | P0 | 已修复 | WP-happy-new-year-2027 / WP-happy-new-year-2027 | fixed in 3.0.0-WP-lapic-and-iso9660-fix (its page: "根除 K-11"; arch_lapic.c lapic_ensure_mapped) |
| `WP-presentation-consistency-audit-P2-01-enum-apps-misses-job-builtins-Fixed` | PA-01 | P2 | 已修复 | WP-presentation-consistency-audit / WP-presentation-consistency-audit | reconciled caliber 311 |
| `WP-presentation-consistency-audit-P2-02-gen-api-docs-undercounts-l1svc-ops-Fixed` | PA-02 | P2 | 已修复 | WP-presentation-consistency-audit / WP-presentation-consistency-audit | 221 numbered ops |
| `WP-presentation-consistency-audit-P2-04-bug-list-leaked-internal-structure-Fixed` | PA-04 | P2 | 已修复 | WP-presentation-consistency-audit / WP-presentation-consistency-audit | archived to the private mirror, removed from the public tree |
| `WP-refactor-to-nak-architecture_WP-11b-fix4-P3-53-draft-release-not-publicly-visible-Reserved` | 无 | P3 | 已立项（未修） | WP-refactor-to-nak-architecture / WP-11b-fix4 | recorded while closing the 3.0.0-NAK item (spec 4.7): the GitHub Release 445287333 (tag v3.0.0-NAK, four assets of 2026-11-14) is a draft and stays one - not deleted, its assets untouched; measured on 2026-12-26: the public API answers 404 by tag, the public list holds 0 drafts, the tag's page seen without a login shows the annotated tag and not the Release, the authenticated list returns the draft (evidence/wp-11b-fix4/nak-draft/visibility.txt); the site's history page and the history index state the status; whether the Release is published or stays a draft is the maintainer's decision - Reserved |
| `WP-runtime-hardening-and-experience-rebase-P2-07-uefi-track-no-nonboot-disk-scan-Reserved` | K-07 | P2 | 已立项（未修） | WP-runtime-hardening-and-experience-rebase / WP-runtime-hardening-and-experience-rebase | a disk driver in OCRMECL belongs to a future work package; carried over through 3.0.0-WP-boot-stack-vmware-and-nak-rebase |
| `WP-severe-fix-and-closure-P2-09-network-stack-blamed-misdiagnosis-Closed` | K-09 | P2 | 已关闭 | WP-severe-fix-and-closure / WP-severe-fix-and-closure | CLOSED as misdiagnosed: the network stack was healthy, the harness was not |
| `WP-tui-input-encoding-hardening-P2-06-ocbl-menu-no-keyboard-under-ovmf-Reserved` | K-06 | P2 | 已立项（未修） | WP-tui-input-encoding-hardening / WP-tui-input-encoding-hardening | no input source delivers while boot services are live; carried over through 3.0.0-WP-boot-stack-vmware-and-nak-rebase |

## 2.0.0 问题 - 全部在 2.1.0 修复

| # | 问题台账编号 | 类别 | 问题 | 2.1.0 修复方式 |
|---|---|---|---|---|
| P-01 | `WP-2.0.0-P0-01-v2-release-did-not-compile-on-ci-Fixed` |P0 CI/发布门禁 | v2.0.0 的发布代码在 CI runner 上编译失败（tui_core.c 对端口 0x3F8/0x3FD 使用 imm8 "Nd" 约束的 in/out——端口 >= 0x100 必须经 DX）。全部 15 次 v2.0.0 CI 运行都是红的；发布以本地绿/CI 红出厂，未声明。 | 端口 I/O 强制经 `%dx`（"d" 约束、u16 操作数）；加上途中发现并修复的另外两个 CI 环境陷阱：runner 的 GRUB（2.12+）丢掉了 `efi_uga.mod`（模块清单现在对照已安装的 GRUB 过滤），以及 gcc >= 15 默认 C23，`typedef u8 bool` 与原生 `_Bool` 关键字冲突（core/types.h 在 C23 下保留编译器的 bool，gnu11 下用 u8）。CI 重新变绿并成为硬发布门禁。 |
| P-02 | `WP-2.0.0-P1-02-release-note-numbers-contradict-Fixed` |P1 发布数据 | 发布说明的数字自相矛盾（"251 条命令中的 134 条已迁移" vs "251 = 99+133+19"；99+134+19=252）。 | 2.1.0 发布说明使用自洽的账目：251 = 99 L0 + 133 SVC + 19 内建；v1 基线 233，全部映射（INTERFACES.md Part 1c）。 |
| P-03 | `WP-2.0.0-P1-03-v1-to-v2-mapping-rows-missing-Fixed` |P1 兼容性契约 | v1->v2 映射表为 233 条命令的基线只有 231 行：`health export` 和 `health watch` 被一个无空格解析正则静默丢弃。 | 生成器已修复；Part 1c 映射全部 233 条，零 MISSING。 |
| P-04 | `WP-2.0.0-P1-04-no-per-entry-interface-comparison-Fixed` |P1 接口真相 | 没有逐条目的 162->158 对照；"register 类接口已消失"是过度概括。 | INTERFACES.md Part 2c：基于完整 v1 Part 2 真相的逐条目表（278 条声明：267 公开、6 内化、5 消失）；interfaces.json 报告当前的 17/158 面及 v1 命运字段。 |
| P-05 | `WP-2.0.0-P1-05-no-deletion-register-Fixed` |P1 删除 | 没有删除登记表；两处真实删除从未声明。 | INTERFACES.md Part 2d 声明全部五处删除（init/probe 管线）及其验证过的 v2 替代；register 类的陈述精确化。 |
| P-06 | `WP-2.0.0-P1-06-architecture-docs-described-v1-tree-Fixed` |P1 文档 | ARCHITECTURE.md 描述的是 v1 树（kernel/、userprogs/、233、53 个系统调用、162、"默认启动进 oc>"）。 | 按真实树重写（两个环、54 个系统调用、17/158、ush 默认入口），EN + zh 镜像。 |
| P-07 | `WP-2.0.0-P1-07-process-docs-stale-Fixed` |P1 流程文档 | versioning.md（无 +21 偏移）、process.md（WP- tag、v1 门禁）、dev/build.md、dev/e2e-suites.md、manual/index.md、BUILDING.md L141 全是 v1 时代内容。 | 全部更新到 v2 现实（v-tag、六套件矩阵 + L1 逐应用门禁、+21 偏移成文、当前数字）。 |
| P-08 | `WP-2.0.0-P1-08-no-per-app-l1-testing-Fixed` |P1 测试覆盖 | 没有逐应用 L1 测试；v1 的 28 项用户程序回归测试组缺席 2.0.0 矩阵。 | 2.1.0 矩阵新增 L1 逐应用记录（ush + 每个内嵌程序被执行）；见 docs/dev/e2e-suites.md。 |
| P-09 | `WP-2.0.0-P1-09-makefile-comment-wrong-Fixed` |P1 注释 | Makefile 注释声称 tui/chinese "已重写为 L1 Ring-3 应用"，而两棵树仍编译进内核。 | 注释已更正（tui/chinese 保持 L0 驻留；l1apps/ 只装 ush + 内嵌程序）。 |
| P-10 | `WP-2.0.0-P2-10-website-stats-stale-Fixed` |P2 网站数据 | site-data.js 的 stats.lines=130,011 vs 真实 130,495；update_website.sh 把过期统计块原样前移。 | update_website.sh 从 docs/data/*.json 重新生成统计块；站点数字始终与数据文件一致。 |
| P-11 | `WP-2.0.0-P2-11-main-tree-release-assets-missing-Fixed` |P2 资产 | 公开仓库 main 树不含发布 ISO/SRC（只有私有镜像 + gh-pages 有），与发布说明矛盾。 | 2.1.0 资产提交进公开 main（website/public/downloads/），与 Release/gh-pages 逐字节一致。 |
| P-12 | `WP-2.0.0-P2-12-update-manifests-stale-Fixed` |P2 资产 | website/public/update*.json 仍携带 WP-13/build-259 清单（顶层数对是 2.0.0/302）。 | update_website.sh 逐字节写入两份副本（顶层 + public/）。 |
| P-13 | `WP-2.0.0-P2-13-evidence-logs-missing-Fixed` |P2 证据 | 2.0.0 证据 README 引用的五份套件日志在两个仓库中都不存在；asset_hashes.txt 里的 SRC 文件名是错的。 | 五份日志是 2.1.0 运行重新生成的真实文件（evidence/），asset_hashes.txt 命名实际发布的文件。 |
| P-14 | `WP-2.0.0-P2-14-command-count-caliber-Fixed` |P2 计数口径 | commands.json 的 count_l1_svc=133 vs 真实的 142 行 ush SVC 表——9 个双宿主名被静默归给 L0；interfaces.json 仍携带 v1 的 162 官方计数。 | 口径在 commands.json + INTERFACES.md Part 1b 中精确陈述（142 行、9 个双宿主、账目 251 不变）；interfaces.json 报告 17/158。 |
| P-15 | `WP-2.0.0-P2-15-manual-pages-stale-Fixed` |P2 文档 | docs/manual/commands 是 v1 产物（234 页，"Registered in: shell/..." 路径）；23 条 v2 新命令没有页面。 | 完全重新生成：251 页（EN + zh），真实 v2 归属、幽灵页清除、帮助提示取自 l1svc_defs.h。 |
| P-16 | `WP-2.0.0-P2-16-governance-docs-stale-Fixed` |P2 治理 | 私有镜像的 SYNC-RULES.md 描述的树布局已不存在；2.0.0 的过程日志不在仓库里。 | SYNC-RULES.md 按当前布局重写；过程记录延伸到 2.1.0（都在私有镜像中）。 |
| P-17 | `WP-2.0.0-P3-17-text-defects-Fixed` |P3 文本缺陷 | docs/dev/index.md 一条链接被标记为 "ost-tests (missing h)"；wp14_site_v2 证据目录名；379 文件口径注记。 | 该链接缺陷查明是误报（字节级检查显示 `[host-tests]` 一直是对的——postcheck 证据中的显示伪影吃掉了 `[h` 序列；已如实记录）。证据目录命名在 2.1.0 更正，文件数口径写入数据注记。 |

## 2.1.0 遗留问题 - 全部在 2.2.0 修复

| # | 问题台账编号 | 类别 | 问题 | 2.2.0 修复方式 |
|---|---|---|---|---|
| O-01 | `WP-2.1.0-P1-01-wp10-tui-suite-df-after-checkupdate-Fixed` | 内核 | wp10_tui 套件在收尾的 checkupdate SVC 轮之后发生 #DF（2.0.0 与 2.1.0 表现相同；已在 2.1.0 交付档案中声明）。根因：最深的一条真实内核调用链（SYS_L1SVC -> ota_update_check -> http_get_body 6000 B 栈帧 -> net_tls_https_get 2144 -> tls13_do_handshake -> crypto_x509_verify_chain 1872 -> crypto_rsa_verify_pss 2704 -> crypto_bn_mod_exp 4160 -> mont_mul 1200 -> mont_redc 1856；-fstack-usage 合计 ~23.6 KB），再加上同一栈上定时器/e1000 中断的嵌套，超过了 20 KiB 的可用内核线程栈（24 KiB 分配减去未映射的守护页）。记录到的崩溃：rip=crypto_bn_mont_redc+0x2A，rsp 位于栈顶之下 20,880 B 处、落在守护页内。 | OC_KTHREAD_STACK_PAGES 6 -> 10（40 KiB 窗口 / 36 KiB 可用，相对实测到的最坏调用链 + 中断嵌套留有 ~8 KiB 余量；代价是 ~505 MiB PMM 池中的 512 KiB）。损坏的 #DF panic 横幅（"andled" -> "handled"）也已修复。验证：此前恰好崩溃的片段（wp10_tui 尾部 + ush 的 SVC 轮，含经真实 HTTPS 的 checkupdate）现在跑到 "12/12 checks passed"，带有真实的 checkupdate 报告且无 panic。提交 4293e94。 |
| O-02 | `WP-2.1.0-P1-02-wait4-fork-parent-tid-bookkeeping-Fixed` | 内核 | wait4 与 fork 之间偶发的时序竞态（2.1.0 的遗留项）。在 2.1.0 被误诊为中断时序竞态；实际上是确定性的簿记问题：进程死亡时，其子进程在 g_procs 中的条目仍保持 parent_tid = 那个已死的 tid；该 tid 被释放并复用之后，新任务的 wait4（任意子进程）会收走一个陈旧僵尸进程的退出码，并在自己的子进程被调度之前就返回（g6_exec_a 打印 "child status = 142" = 128+SIGSEGV，来自 pf_test 那个被 #PF 杀死且无人等待的子进程，判定抢在子进程的首个输出之前）。修复前在同一次启动的马拉松测试中、以及在僵尸来源排在该受害者之前的全新启动中都复现了（2/2 次启动）。 | 在 user_process_reap_resources 中做孤儿脱钩（每个仍指向濒死 tid 的条目 -> 哨兵 -1，任何任务都无法认领），另外 sys_fork 的半成品残留路径（地址空间拷贝失败 / 任务创建失败）同样脱钩——在世的父进程永远不会收走一个 POSIX 认定从未创建过的子进程。验证：全新启动测试组 20/20 次启动干净（修复前 2/2 命中异常）；同次启动马拉松两轮 g6_exec_a = 138；同次启动压力测试（僵尸来源 + wait4 家族 x 8 轮 = 80 次运行）0 异常，8/8 状态 138。提交 11d2127。 |

## 遗留问题

下列三项 WP-07 已声明的限制是已知的、已接受的，并且
有跟踪的（每一行：现象 / 影响 / 当前处理 / 后续
归属）。它们都不是 WP-07 引入的回归；这三项
都在 WP-07 收尾时声明，是 3.0.0 恢复生命周期的诚实
边界。

| # | 问题台账编号 | 现象 | 影响 | 当前处理 | 后续归属 |
|---|---|---|---|---|---|
| K-01 | `WP-07-P3-01-make-test-host-programs-do-not-build-Reserved` | `make test` 无法构建 19 个主机侧单元测试程序（主机单元测试组早于 3.0.0 的树重组；受影响的程序引用的是重组前的路径和头文件）。 | 仅影响主机侧单元检查。内核、全部 L1 应用、六套件运行时矩阵（31/31）、dhtest、SSH E2E 和 HTTPS E2E 均不受影响，全绿。 | 作为继承的基线限制予以接受——是声明过的，不是被静默跳过。CI 实际执行的发布门禁（编译 0 个错误/0 个警告、六套件运行时矩阵、L1 逐应用记录）不包含 `make test`。 | 未来的某个工作包会按当前树布局刷新主机单元测试组；在此之前，回归的分量由运行时套件承担。 |
| K-02 | `WP-07-P2-02-uefi-payload-dies-with-i6300-watchdog-Reserved` | 挂上 i6300ESB PCI watchdog 设备时，UEFI（OVMF）的 OCBL 载荷路径在槽位扫描之后死亡；对未经修改的 pre-WP07 加载器做受控重建，以逐字节相同的方式失败，因此该缺陷早于 WP-07。 | 仅影响 UEFI watchdog 链。不挂该设备时，整条 UEFI 监视路径已实测验证；BIOS 形态带有完整的、已验证的 watchdog 机制（菜单空闲复位、挂起检测、判定引导失败计数、[R]/[C] 与 [W]/[R]/[C] 接管菜单）。 | 作为已知的平台限制予以接受：BIOS 链必须完整通过（它确实通过）；不带 i6300ESB 的 UEFI 启动已经验证并受支持。 | 未来的某个工作包会调查 OCBL-EFI + i6300ESB 的共存问题（UEFI BlockIo/固件服务与 PCI watchdog 的交互）。 |
| K-03 | `WP-07-P3-03-update-site-cdn-cached-assets-Reserved` | 更新站点的 CDN 可能继续以旧的资产文件名提供缓存副本，因此客户端在获取刚改名的清单/资产时，可能在一次 Release 之后的一段时间内收到 404。 | 仅影响 OTA 客户端，且只在改名后的缓存传播窗口期内。 | 双命名回退：每个改过名的资产都同时发布旧、新两种文件名变体，因此无论命中缓存的还是已传播的名称，OTA 获取都会成功。 | 今后避免改名；只要较旧的 CDN 缓存还可能存在，双命名回退就保持不变。 |

更早的边界声明，无论已关闭还是已被取代，都保留在下面
作为记录。WP-02 声明的诚实边界（**`WP-02-P1-01-ocire-embed-ocos-side-unimplemented-Fixed`** - OCIRE 内嵌的 OCOS
一侧未实现：没有 oc.* 事实解析，没有
SIGNAL_OK，没有 watchdog 解除武装，没有 agent 通道）已由 WP-03
G4 关闭（`src/L0/services/ocembed/`，受监督测试组 3/3，见
`evidence/3_0_0_wp03_g4_ocembed/`）。声明的 WP-03 之后的限制
（属设计使然，并非缺陷）：

- **`WP-03-P3-01-kill-refusal-reports-generic-error-Reserved`**: ush 的 `kill` 在对 ocire_guard agent 的 kill 被
  拒绝时报告 "no such process"——系统调用 ABI 只带单一的
  错误码，所以拒绝文本是笼统的；真实原因在
  内核日志里（klog WARN "kill refused: ocire_guard process"）。
- **`WP-03-P2-02-bare-sti-hlt-park-in-four-paths-Reserved`**: G5 之前的裸 `sti;hlt` 停驻仍留在四条已证实的路径中
  （sys_read 的键盘等待、wp8cd 的 fg 等待、sdhci 的定时
  等待、OTA 的 settle 循环）：它可能引起的被抢占停机冻结
  已在电源睡眠上修复（定时器回调 + 阻塞），而在这四条
  路径上从未观察到；真正的定时阻塞唤醒原语属于
  未来的调度器工作。
- **`WP-03-P3-03-direct-boot-entry-unsupervised-Closed`**: 直接启动的 GRUB 条目（"Open Cube OS (direct boot)"）不携带
  任何 oc.* 事实：直接启动按定义就是无监督的（没有
  信号，没有保护）——监督者条目是唯一
  受监督的路径。

## 3.0.0-WP06g2 备注

WP06g1 收尾时的 "make all does not rebuild userprogs" 缺口（**`WP-06g1-P2-01-make-all-does-not-rebuild-userprogs-Fixed`**）
（即 06g1 的 catch-2）已由 WP06g2 关闭：`src/L0/core/userprogs_data.h`
现在是一个真实的 make 目标（任何比该头文件新的 L1 源码、i18n 资源或生成器
脚本都会重新生成它；`make all` 和 `make iso`
都带有这一先决条件；生成是幂等的——写入前逐字节比较，
未变时保留 mtime）。两个方向都已实测验证：
一个做了标记的应用经 `make all` 进入 ISO，与全新
构建逐字节一致，而撤销标记会重新生成原来的头文件。

WP06g2 声明的边界（诚实的限制，并非缺陷）：

- **`WP-06g2-P3-05-l0-diag-bodies-keep-english-text-Fixed`**: L0 诊断/测试类服务的正文（*_test 与 wp 风格
  程序捕获的输出）保留其英文技术文本；
  面向用户的句子类（文件工具的用法/错误/描述、
  注册表提示、编辑器、IME、shell）经 i18n 资源
  做到双语。列标题与状态
  词有意保持英文（zh_CN 语言环境的约定——CJK
  宽度会破坏对齐）。
- **`WP-06g2-P3-06-tui-desktop-pages-remain-english-Fixed`**: OCSE 安装向导的 GUI 文本在 WP-06c
  已是双语（用它自己的词典）；TUI 桌面页面在本
  批次仍为英文。
- **`WP-06g2-P3-07-ime-phrase-library-622-words-Reserved`**: IME 词组库是 622 个手工编写的高频词；
  单字照旧覆盖全部 3755 个 level-1 汉字。

WP06g2 交付修复补遗（收尾之后，同一批次）：

- **`WP-06g2-P1-01-pypinyin-import-breaks-clean-ci-Fixed`**: 收尾推送始终未能让 CI 变绿：词组库
  生成器 import 了 pypinyin，而干净的 CI 环境（按设计没有 pip
  包）在 ISO 步骤上以 ModuleNotFoundError 失败。
  生成器现在是自包含的——拼音由
  pinyin_data.c 自己的单字表合成（即引擎
  自身匹配的那些音节），十个多音字词以
  词典读音作为显式对放在列表里；生成出的
  表与用 pypinyin 构建的表逐字节一致。拼错的
  显式对无法通过合法音节分解检查。
- **`WP-06g2-P1-02-site-data-stray-brace-syntax-error-Fixed`**: wp06g1 站点携带的 site-data.js 在
  dev 块之后有一个多余的 `},`——这是 SyntaxError，于是 window.SITE_DATA 从未加载，而
  app.js 填充层（统计、下载卡片、历史表）自 wp06g1 起
  静默地跑在静态 HTML 回退上。结构
  已修复，数据也在同一遍中更正：stable 行
  重新是 2.2.0/316（收尾时曾把里程碑推进
  stable 槽位，那会让 OTA 通道指向一个
  从未上传的包），dev 块携带的是
  真实的 WP06g2 对（构建 403）。
- **`WP-06g2-P3-03-workflow-branch-filter-phantom-Closed`**: WP06g3 更正——以前挂在
  此处的 "branches: ain]" 条目是个幻影。一次字节级审计（用 od -c 对照
  fef5f41、0226e8c 和 HEAD）显示工作流的过滤器
  自文件创建那天起读的就是 `branches: [main]`；
  "ain]" 这一读法是终端转录伪影（
  shell 输出显示层把字面的 '[m' 当作
  ANSI SGR 复位序列吃掉了），从来不是真的笔误。从未
  需要过任何工作流改动；该条目已撤销。

- **`WP-06g2-P3-04-run-fix4-regression-stale-assertions-Reserved`**: tools/run_fix4_regression.py（v2.x 时代的 28 项检查测试组）断言的是
  旧的启动流程（`oc>` L0 恢复 shell 提示符、v1.0.0
  横幅、"233 commands"）——主 ISO 许多个批次以来一直直接启动到
  L1 shell（`ush>`），因此该测试组无法
  按现状通过，发布 SOP 也不带 --deep 运行。它需要
  刷新断言；wp06g3 的测试组（serial_enc、ocse_enc、
  editor_rework、ocire_menu、install_ocire）和 https e2e 7/7
  承担本批次的回归分量。

## WP-08-P0-04-pmmrace-pmm-bitmap-irq-race-Reserved（WP-08，实机发现）：`pmmrace` 触发既有的 PMM 竞争，可使内核 panic

> **问题台账：** `WP-08-P0-04-pmmrace-pmm-bitmap-irq-race-Reserved` | 旧编号：K-04 | 等级：P0 | 状态：已立项（未修） | 依据：PMM 的中断原子性属既有缺陷；WP-08 记录把它列为独立工作包；其后没有修复记录

竞态，可使内核 panic

- `pmmrace` 让进程上下文中的 `mem_pmm_alloc_contig()` 与
  IRQ 上下文的分配器竞争（PIT 超频到 ~7.9 kHz）。PMM
  位图操作在 IRQ 抢占面前不是原子的，因此不利的交错会
  破坏帧记账；在用的帧被
  释放并重写，系统以 `#UD` 死亡（观察到：
  空闲任务保存的 RIP 被改写为 3）。
- 既有缺陷，并非由 WP-08 引入：在未改动的
  基线 f5af2ab（上一个 Release）上以完整长度的运行复现——
  三次基线运行分别得到一次 panic、一次超时窗口未命中和
  一次干净的 `result=PASS (atomic)`；结果取决于
  IRQ/循环相位的对齐，也就是纯属运气。
- WP-08 的启动时驱动框架工作改变了这一相位，
  使致命的交错在几秒内触发（3/3 次运行），
  而不再是罕见的倒霉运行。框架本身
  不碰 PMM；只移除框架的启动调用，或只
  移除测试驱动，就恢复旧的（依然有问题的）概率——
  触发因素是时序，不是代码。
- 未在此修复：正确的修复是让 PMM
  的 alloc/free 路径具备 IRQ 原子性（一个独立的 PMM 工作包）。
  在那之前不要把 `pmmrace` 通过当作 PMM 原子性的
  证据——它自己的 "PASS (atomic)" 判定只覆盖它挺过来的那些轮次。

## WP-08-P1-05-fresh-clone-rotates-ocire-key-Reserved（WP-08，实机发现）：全新克隆可能悄悄轮换 OCIRE 的 Ed25519 更新验证密钥

> **问题台账：** `WP-08-P1-05-fresh-clone-rotates-ocire-key-Reserved` | 旧编号：K-05 | 等级：P1 | 状态：已立项（未修） | 依据：ocire/ocire.mk 仍只按生成器的 mtime 决定密钥文件的先后（WP-11b-fix4 核对）；未修

OCIRE Ed25519 更新验证密钥

- `ocire/ocire.mk` 声明了 `ocire/generated/ocire_ed25519_pub.c:
  tools/gen_ocire_ed25519.py`，没有顺序保护，因此只要生成器
  脚本的检出 mtime 晚于
  已提交密钥文件的，`make` 就重新生成
  密钥对。于是全新克隆在首次构建时约有一半的
  概率轮换 OCIRE 密钥（由检出顺序决定），而
  私钥那一半落在被 gitignore 的 `build/ocire/keys/` 里——源码树
  与产物保持自洽，但跨克隆的逐字节可复现性没有了，任何外部密钥固定都会失效。
- 本次会话实测发现：全新克隆在第一次
  `make all` 时就重新生成了密钥；轮换后的密钥随本次 Release
  一起提交，使 git 与出厂产物一致。
- 正确的修复（不在本包内）：让该规则幂等（只在
  文件缺失时生成，或把重新生成锚定在一个显式的
  `make ocire-keygen` 目标上）。

## WP-presentation-consistency-audit 备注（均已在本次包内修复）

由该审计发现并修复的表现层缺陷——记录
在此，是因为它们是已发布数字/工具中的真实缺陷，
每一个都有根因：

- **`WP-presentation-consistency-audit-P2-01-enum-apps-misses-job-builtins-Fixed`**（旧编号 PA-01）：`tools/docs/enum_apps.sh` 没有枚举
  shell 的作业控制内建命令（`jobs` / `fg` / `bg`），因此
  已发布的命令数（308）低估了实时的 `help -a`
  面（300 个程序 + 12 行内建）。枚举器已修复；
  词典、commands.json 和每一处已发布的数字都改为
  对账后的口径 **311 = 300 个 ring-3 程序 + 11 个 ush
  内建**（`help` 本身是 ring-3 程序，同时充当
  第 12 行内建）。
- **`WP-presentation-consistency-audit-P2-02-gen-api-docs-undercounts-l1svc-ops-Fixed`**（旧编号 PA-02）：`tools/gen_api_docs.py` 少算了
  L1SVC 操作面（发布的是 208）：解析器把 20 个
  `L1SVC_CAT_*` 标识符算作操作，没能归属 WP-08 的
  drvfw 块（其横幅不带 `services/<folder>`），并且
  丢掉了每个没有尾随注释的操作。已修复；该操作面
  就是头文件真相 **221 个编号操作**（INTERFACES.md 中
  的各服务表现在恰好求和一致）。
- **`WP-08_WP-presentation-consistency-audit-P0-03-wp08-release-manifest-package-size-off-by-one-Fixed`**（旧编号 PA-03）：WP-08 的 Release 清单
  （update.json）携带 `package_size: 1512893`，而出厂的
  OTA 容器是 1512894 字节——1 个字节的转录失误，
  内核 OTA 下载器会因此拒绝（它按 Content-Length
  核对清单大小）。Release 之后立即以热修复 `2379f93b` 修复；
  在此记录以留审计踪迹。
- **`WP-presentation-consistency-audit-P2-04-bug-list-leaked-internal-structure-Fixed`**（旧编号 PA-04）：根目录的 `bug-list.md` 泄露了内部审计
  结构（私有仓库的报告布局、用户对话的
  转述）。已归档到私有镜像并从公开
  树中移除；GitHub Issues 仍是公开的缺陷记录。

## WP-tui-input-encoding-hardening-P2-06-ocbl-menu-no-keyboard-under-ovmf-Reserved（WP-tui-input-encoding-hardening 4.6 扩展排查）：引导服务存活期间

> **问题台账：** `WP-tui-input-encoding-hardening-P2-06-ocbl-menu-no-keyboard-under-ovmf-Reserved` | 旧编号：K-06 | 等级：P2 | 状态：已立项（未修） | 依据：引导服务存活期间没有输入源；经 3.0.0-WP-boot-stack-vmware-and-nak-rebase 原样沿用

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

## WP-runtime-hardening-and-experience-rebase-P2-07-uefi-track-no-nonboot-disk-scan-Reserved UEFI 轨不再扫描非引导磁盘（WP-runtime-hardening）

> **问题台账：** `WP-runtime-hardening-and-experience-rebase-P2-07-uefi-track-no-nonboot-disk-scan-Reserved` | 旧编号：K-07 | 等级：P2 | 状态：已立项（未修） | 依据：OCRMECL 里的磁盘驱动属后续工作包；经 3.0.0-WP-boot-stack-vmware-and-nak-rebase 原样沿用

OCRMECL 的 post-EBS 架构下，OCBL 的唯一磁盘后端是引导介质的 RAM 副本：多盘扫描、
A/B 槽位引导与外部 loader 链式加载在 UEFI 轨不可用（BIOS 轨不受影响）。修复方向：
在 OCRMECL 中增加磁盘驱动（AHCI/NVMe/virtio），属后续工作包。

## WP-compat-and-security-hardening-P0-08-boot-banner-release-race-Fixed（WP-compat-and-security-hardening）：已在 WP-severe-fix-and-closure

> **问题台账：** `WP-compat-and-security-hardening-P0-08-boot-banner-release-race-Fixed` | 旧编号：K-08 | 等级：P0 | 状态：已修复 | 依据：在 WP-severe-fix-and-closure 按构造修复：20/20 次启动

- 已关闭：已查明根因并以三层防御修复；20/20
  次连续启动的横幅里都是真实的 Release 字符串，
  `uname -r` 精确、`uname -a` 完整，零 panic（验收
  测试组跑在默认开屏画面的启动上——正是该竞态的高发地）。
- 根因（用监视器猎手 + 一份 2.7 GB
  中断追踪实测抓到）：`l1_launcher_boot_default()` 直到
  `user_process_create()` 返回并且
  `boot_state_advance()` 打印之后才注册 `g_l1_entry_pid`，而启动器内核线程
  此时已经 READY——该窗口内的一次定时器抢占让 ush 跑到了它的
  第一次系统调用，那时 pid 还不存在，L1_READY 一次性触发
  的 pid 比对失败，`boot_splash_finish()` 从未运行，而
  仍安装着的开屏钩子（抑制控制台）吞掉了
  整个横幅 + 第一个提示符，此时 ush 正健康地待在它的 getch
  自旋等待里。
- 修复分层：（1）根——在同一个关中断窗口内完成创建 + 注册
  （定时器 IRQ 是这一单 CPU 设计中唯一的抢占
  来源），启动失败的路径现在
  会拆除开屏画面；（2）第二道线——只要
  `g_l1_entry_pid==0`，来自任何 pid 的第一次系统调用都会触发
  一次性触发（默认入口是启动时唯一的 ring-3 进程）；
  （3）症状层——uname 操作（L1SVC_DISP_UNAME）是纯粹的
  缓冲区填充，和 LANG_GET 一样（字节相同的形状，横幅
  路径中没有 kcap 控制台捕获；交互式的 `uname`/`-r`/`-a`
  不变）。
- 证据：evidence/wp-severe-fix-and-closure/b-k08-uname-race.md
  + 排查记录。

## WP-severe-fix-and-closure-P2-09-network-stack-blamed-misdiagnosis-Closed（WP-severe-fix-and-closure）：以"误诊"关闭——网络栈是健康的，

> **问题台账：** `WP-severe-fix-and-closure-P2-09-network-stack-blamed-misdiagnosis-Closed` | 旧编号：K-09 | 等级：P2 | 状态：已关闭 | 依据：以“误诊”关闭：网络栈是健康的，不健康的是测试台

- 已关闭（原先的说法被计数器推翻）：WP-compat
  条目把 HTTPS/SSH E2E 的失败归咎于 "the sandbox network"。
  WP-severe-fix-and-closure 的排查用内核
  自己的计数器（netstat：DHCP 已服务、ARP 已解析、ICMP
  4/4、TCP 起来了、一次纯 HTTP 下载已保存）和一次真实的 TLS 1.2
  会话证明了相反的情况——实际的缺陷是：（1）一次性 TLS 测试服务器
  死于内核的 TLS1.3 优先的 hello（RFC 7507 回退
  重连随后撞上一个已死的监听者），（2）`-serial mon:stdio`
  这一夹具通道在本沙箱中可测量地饿死 QEMU 主循环
  （ping 2/4 对比经 unix 套接字串口的 4/4——两个 E2E
  运行器现在都经 unix 套接字驱动客户机），（3）
  陈旧提示符匹配把下一条命令打进一个仍在运行的
  命令里，由此暴露了（4）一个真实的内核缺陷：COM1 RX
  边沿丢失窗口（8259 的边沿触发后面的 16550 电平保持 INTR
  可能把一条粘贴的命令行永远困在 FIFO 里）——
  已用 10 ms 的 tick 退出 RX 轮询修复。HTTPS E2E 现在
  跑到 8/8；SSH E2E 的出站场景通过（ssh-auth + ssh-exec）。
- 仍然存在（诚实的边界）：SSH 入站场景（主机
  paramiko 客户端 -> 经 hostfwd 到客户机 sshd）仍然因
  一个依赖时序的卡滞而失败——已用完整的 pcap、
  停滞连接的监视器转储（rtx_len==0，窗口打开，状态
  ESTABLISHED，客户机的 KEXINIT 从未到达线路）和
  新的 netstat TX 错误计数器（零——驱动从未看到
  失败的帧）捕获。已落地的防御：超出队列的 ACK 不再
  静默丢弃发送队列，并且 net_poll 带有一个逐次轮询的
  刷新推动器，用于已接受但未发送的数据。证据：
  evidence/wp-severe-fix-and-closure/b-k09-e2e-network.md。
- 变通办法：出站 SSH（内核 ssh 客户端）全绿；
  入站 sshd 路径是唯一剩余的项。

## WP-compat-and-security-hardening-P0-10-uefi-scene-single-bang-death-Fixed（WP-compat-and-security-hardening）：已在 WP-severe-fix-and-closure

> **问题台账：** `WP-compat-and-security-hardening-P0-10-uefi-scene-single-bang-death-Fixed` | 旧编号：K-10 | 等级：P0 | 状态：已修复 | 依据：在 WP-severe-fix-and-closure 修复：交接魔数检查读错了入口后面的 PE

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

## WP-happy-new-year-2027-P0-11-intermittent-early-boot-pf-lapic-window-Fixed（WP-happy-new-year-2027，实机发现）：早期启动在 LAPIC LVT 定时器寄存器上的间歇性 #PF（cr2=0xFEE000F0）

> **问题台账：** `WP-happy-new-year-2027-P0-11-intermittent-early-boot-pf-lapic-window-Fixed` | 旧编号：K-11 | 等级：P0 | 状态：已修复 | 依据：在 3.0.0-WP-lapic-and-iso9660-fix 修复（该页：“根除 K-11”；arch_lapic.c 的 lapic_ensure_mapped）

在 LAPIC LVT 定时器寄存器上（cr2=0xFEE000F0）

**状态：OPEN。有意不在本工作包内修复——记录
在此，留给后续的内核补丁包。**

- **现象。**大约每三次启动有一次，OCOS 内核在
  早期启动期间死于未处理的页错误，发生在 ring-3 shell 启动之前：

      *** EXCEPTION 14: #PF Page Fault ***
        error_code=0x0000000000000008   (present, supervisor, instruction fetch)
        rip=0x0000000000001158FE  cs=0x18  rflags=0x10202
        rsp=0x00000000003FCDF0    ss=0x10
        cr2=0x00000000FEE000F0  (faulting address)
      KERNEL PANIC (no crash handler installed)

  `0xFEE000F0` 是 LAPIC 基址 + 0xF0，即本地 APIC 的
  LVT 定时器寄存器。启动日志恰好停在
  `partscan: 1 partition device(s) registered` /
  `abupdate: no disk with an A/B partition layout found` 之后，也就是在
  依赖驱动的服务初始化期间，在 `ush>` 之前。

- **影响。**仅发生在启动时，且是间歇性的：重试即可正常启动。
  挂上数据盘时该失败更常被注意到（磁盘让
  启动路径更长，从而扩大了窗口），但该缺陷并不是
  由磁盘引起的：只带裸 ISO、不带额外设备时它同样出现。

- **范围 / 归属。**这是一个既有的 L0 内核缺陷
  （在这条路径上首次编程 LVT 定时器时本地 APIC 的 MMIO 尚未映射）。
  它与 WP-happy-new-year-2027 时间机器
  （TM-VM）无关，后者是纯粹的 ring-3 应用：同一个 ISO
  重试即可正常启动，而且从未观察到 TM-VM 触发它。已通过
  在挂与不挂 TM-VM 数据盘的两种情况下把这个同一的 ISO 重跑十次
  加以验证。

- **当前处理。**不在此修复（对本工作包的明确指示：
  缺陷隔离——内核不得被一个节日
  彩蛋包触碰）。看到这一 panic 的操作者只需再启动一次。

- **后续归属。**一个专门的内核补丁包：在每条 AP 启动路径上，
  于任何 LVT/LCR 编程之前映射 LAPIC
  MMIO 窗口（0xFEE00000-0xFEE00FFF），并增加一道回归门禁：把该 ISO
  启动 N 次并要求 N/N 次干净启动。

---

## WP-10c-P2-01-scsi-stress-intermittent-stall-lsi-Reserved：1 GiB `scsi_stress` 间歇性停顿（LSI53C895A 后端）

> **问题台账：** `WP-10c-P2-01-scsi-stress-intermittent-stall-lsi-Reserved` | 旧编号：KI-WP10C-01 | 等级：P2 | 状态：已立项（未修） | 依据：WP-10c 未修：需要一个能观察宿主块层异步完成的环境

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

## WP-10d-P1-01-early-boot-pf-sdhci-bar-window-Fixed（WP-10d，实机发现并在本次包内修复）：早期启动在 SDHCI BAR 窗口上的间歇性 `#PF`（cr2 = BAR0 + 0x2C）

> **问题台账：** `WP-10d-P1-01-early-boot-pf-sdhci-bar-window-Fixed` | 旧编号：KI-WP10D-01 | 等级：P1 | 状态：已修复 | 依据：在 WP-10d 修复，10/10 次启动复核

**状态：已在 WP-10d 修复。** 已查明根因、修复，并在 10/10 次启动中重新验证。

- **与 K-11 属同一类缺陷。** K-11（上文）记录了 LAPIC 窗口上的一次
  间歇性早期启动 `#PF`（`error_code=0x0`、
  `cr2=0xFEE000F0`），大约 10 次启动中出现 1 次，并有意留待专门的
  内核补丁包处理。WP-10d 在另一个 MMIO 窗口上遇到了完全相同的失败，
  并且确实在 SDHCI 路径上修复了它。

- **现象（捕获到两次，约 2/20 次启动）。** 紧接着
  `partscan: 1 partition device(s) registered` 之后、`ush>` 之前：

      *** EXCEPTION 14: #PF Page Fault ***
        error_code=0x0000000000000000   (not present, supervisor, read)
        rip=0x00000000001FC985  cs=0x18  rflags=0x10202
        rsp=0x00000000003C3D70  ss=0x10
        cr2=0x00000000FEBB102C
      KERNEL PANIC (no crash handler installed)

  `0xFEBB102C` 即 `sdhci-pci` 的 BAR0（`0xFEBB1000`）+ `0x2C`
  （`SDHC_CLKCON`），而 `0x1FC985` 反汇编为 `mov 0x2c(%rdx),%eax`——
  这是 `sdhci_host_hw_init()` 中的第一次 MMIO 访问，由
  `sd_w8(SDHCI_SOFTWARE_RESET=0x2F, RESET_ALL)` 的对齐读-改-写生成。

- **根因。** 启动恒等映射以 2 MiB 页覆盖 3..4 GiB，但
  当驱动探测其 BAR 时，该窗口并不保证存在。树中其余每一个
  MMIO 驱动都在首次访问之前显式映射自己的页（`drv_time_hpet.c`、
  `drv_storage_virtio_blk.c` 的
  `virtio_blk_map_mmio`、`drv_net_e1000e.c`，后者记录了同样的
  `#PF cr2=0xFEB85400 error_code=0x0`）。`drv_storage_sdhci.c` 是唯一一个
  直接解引用 `driver_pci_read_bar()` 的驱动。

- **经测量排除**（而非凭推理）：启动栈越界进入
  `__boot_pd`（`rsp=0x3C3D70` 在崩溃与干净的运行中完全相同；余量为 656 B，
  所以深度不是判别依据）；`__boot_pd[2037]` 损坏
  （回读为 `0x00FEA00083`，基址 `0xFEA00000`，
  正确覆盖 `0xFEBB1000`；PMM 保留整个内核镜像，
  所以这些表从不被回收）；BAR 值错误（客户机 `lspci` 报告
  `bar0raw=0xfebb1000`，正是 QEMU 分配的值）。

- **修复。** 新增的 `sdhci_map_mmio()` 在首次寄存器访问之前用
  `mem_vmm_map_page(mem_vmm_kernel_as(), pg, pg, PRESENT|WRITE)`
  映射该 BAR 的页，它由 `driver_sdhci_init()` 以及热插拔 INSERT 回调调用
  （映射可能在任意时刻丢失，不只在启动时）。`SDHCI_MMIO_LEN = 0x100`
  （寄存器组 `0x00..0xFF`，
  SD Host Controller Simplified Spec 3.0，2.1），所以一页即可覆盖。

- **验证。** 挂上 GPT SD 镜像连续启动 10 次：
  **10/10 干净，0 次 panic**（修复前 2/20 次崩溃）。变更之后重跑 §4.5 热插拔和 §4.6
  联合压力测试：均 PASS，0 次 panic。证据：
  `evidence/wp-10d-storage-sd-mmc-and-partition/sdhci-mmio-mapping-fix.md`。

- **遗留问题（归 K-11 的负责人，不归 WP-10d）。** 在恒等映射建立之后，3..4 GiB
  的 PDE *为什么*会缺失，这一点仍未解决。WP-10d
  从 SDHCI 驱动里移除了这一潜在假设；内核层面的
  问题（以及 LAPIC 窗口）仍归专门的内核补丁
  包处理。注意 `arch_lapic.c` 已经带着一个逐次访问的
  `lapic_ensure_mapped()` 重新验证变通，正是为此。

## WP-10d-P3-02-exec-elf-from-sd-card-unsupported-Reserved（WP-10d，范围决定）：不支持从 SD 卡执行 ELF

> **问题台账：** `WP-10d-P3-02-exec-elf-from-sd-card-unsupported-Reserved` | 旧编号：KI-WP10D-02 | 等级：P3 | 状态：已立项（未修） | 依据：按设计保留未修：明确不在 WP-10d 范围内

**状态：按设计保持未关闭——明确超出 WP-10d 的范围。**

- **不支持的内容。** 对位于 SD 卡路径上的 ELF 镜像执行 `sys_execve`
  （例如 `exec /mnt/app.elf`，其中 `/mnt` 是一个由
  `sda`/`sdapN` 支撑的 VFS 挂载）。SD 卡上的启动、分区解析、挂载以及普通文件
  I/O 都受支持并已验证；
  只有后备存储是 SD 卡的 ELF 的*执行*不受支持。

- **原因（已在代码中核实，而非假定）。** `sys_execve` 并不接受
  任意路径：它把请求归约为一个裸的程序*名*，并
  通过 `core_userprog_lookup()` 解析该名字
  （`ocos/services/sysapi/src/svc_sysapi_syscall.c`），后者要求
  `l1_disk_load()` 只在两个固定根目录
  `/l1apps` 和 `/bootmedia/l1apps`
  （`ocos/services/l1/src/svc_l1_disk.c`、`l1_disk_root[]`）中查找该名字。
  因此像 `/mnt/app.elf` 这样的路径不是一个名字，匹配不到任何目录项，
  并返回“command not found”——加载器甚至从不打开它。
  注意这是一个*路径解析范围*方面的限制，而不是分页方面的限制：
  `l1_read_file()` 已经把整个 ELF 读入 `kmalloc` 分配的内存
  （上限为 1 MiB）并把一个平坦缓冲区交给内核，所以执行
  机制本身与文件系统无关。把 `/l1apps` 移到 SD
  卡上可行；把一个 ELF 放在 SD 卡上别的地方并
  用路径来指名则不可行。

- **影响。** 对 WP-10d 的验收标准没有影响：§4.6 要求把
  309+ 个文件复制到 SD 卡上并逐字节读回，这是
  通过的（`src=309 copied=309 verified=309 bytes=1078184`），而 §4.7
  明确把本项列为超出范围并要求记录在此。

- **后续归属。** 一个让 `sys_execve` 接受真实
  路径（或把 SD 挂载加入 `l1_disk_root[]` 搜索列表）并
  随后经 VFS 加载镜像的后续工作包。在那落地之前，
  不要声称支持从 SD 卡执行 ELF。

---

## WP-11b_WP-10d-P0-03-fork-gp-noncanonical-source-frame-Fixed（WP-10d，实机发现，不归本次修复）：进程页表持有非规范源帧时 `copy_user_address_space()` → `memcpy()` 内出现 `#GP`

> **问题台账：** `WP-11b_WP-10d-P0-03-fork-gp-noncanonical-source-frame-Fixed` | 旧编号：KI-WP10D-03 | 等级：P0 | 状态：已修复 | 依据：与 KI-WP11A-20 同一故障类；由 WP-11b-fix1 的 KI-WP11B-11 修复消除（7020 次 fork，0 次停机）；未单独重测

**状态：未关闭——既有问题，超出本包范围，记录于此是因为
它在 WP-10d 回归期间被实机观测到。**

- **症状。** `dhtest`（以及，有一次，GPT 测试期间的一次 `sys_fork`）可能
  死于：

  ```
  *** EXCEPTION 13: #GP General Protection ***
    error_code=0x0000000000000000  rip=0x000000000010C4A0
    rdi=0000000000A1E000 rsi=0006669066C3F000 rdx=0000000000001000
  ```

- **位置。** `0x10C4A0` 是 `memcpy` 的 `movzbl (%rsi,%rax,1),%ecx`——
  从源地址加载第一个字节的指令。调用跟踪：
  `arch_isr_common → core_syscall_dispatch → sys_fork →
  copy_user_address_space → memcpy`。`rsi` 是 `src_phys` 参数，即
  `pte & 0x000FFFFFFFFFF000`。

- **为什么出错。** `rsi = 0x0006669066C3F000` 是**非规范的**
  （位 63:48 = `0x0006`，并非全零），其 PFN（`0x669066c3f`）为
  ~105 TB，远超本客户机的 512 MiB。合法的帧不可能是这个样子，所以
  正被遍历的*源 PTE* 的 36..51 位早已带着垃圾数据。注意
  `0x000FFFFFFFFFF000` 只清掉第 52 位及以上——它**不会**净化
  36..51 位，所以受损的 PTE 原样穿过该掩码，
  变成一个引发错误的地址。

- **已排除（实测）。**
  - 两次观测到的崩溃有着**逐字节相同**的寄存器转储
    （`rdi=0xA1E000`、`rsi=0x0006669066C3F000`、`rdx=0x1000`、
    `rsp=0x7D9E28`、`rip=0x10C4A0`）——是确定性的，不是随机损坏。
  - fork 总体上是健康的：`hello` 和 `ls` 在同一构建上
    都能正常 fork+exec（探测日志 `/tmp/diag_probe.log`）。
  - 给 `copy_user_address_space()` 插桩，让它打印有问题的 PTE
    及其 `[pml4,pdpt,pd,pt]` 索引，并*跳过*非规范的源
    帧而不是出错，这使 panic 消失了——但那次运行随后
    只是在 `dhtest` 上超时，从未打印任何 `DIAG-BADPTE` 行，
    所以损坏的表项并非每次运行都会被触及，确切的写入者
    仍未得到证实。**不要声称这个问题已经弄清楚。**

- **并非由 WP-10d 引起。** 整条 fork 路径
  （`ocos/kernel/core_usermode.c`、`core_mm_vmm.c`、
  `arch/x86_64/arch_isr.S`）未被本包改动——`git status`
  报告这三个文件全部干净。诊断插桩被加入、运行，
  随后被完全回退（`git status` 再次干净，
  诊断字符串计数为 0）。

- **与 WP-10d 验收的相互作用。** `dhtest` 慢是出于本性，
  而不是缺陷：WP-10c 的证据记录了在 TCG 下
  单次运算 `2048-bit modexp time: 405640 ms`，而 `dhtest` 要执行若干次。因此，
  采用每条命令 900 s / 1200 s / 1800 s 超时的运行最终以
  `<<TIMEOUT>>` 收场而不是一个判定结果。给予 3300 s 的那次运行
  是本包视为权威的那一次。

- **后续归属。** 由负责 MM/fork 领域的人来做：找到那个
  把垃圾数据写进用户 PTE 高半部分的写入者（候选：传入了非帧值的
  `mem_vmm_map_page` 调用者，或是移位进入 36..51 位的
  flags/NOEXEC 合并），然后在
  `copy_user_address_space()` 中加一个低成本的断言，干净地让 fork 失败（`return 0`），
  而不是在 `memcpy` 中出错。

---

## WP-10d-P2-04-dhtest-2048-bit-modexp-under-tcg-Closed（WP-10d，环境限制，非回归）：`dhtest` 的 2048 位模幂在 TCG 下于本主机无法稳定完成

> **问题台账：** `WP-10d-P2-04-dhtest-2048-bit-modexp-under-tcg-Closed` | 旧编号：KI-WP10D-04 | 等级：P2 | 状态：已关闭 | 依据：记为环境限制；自 WP-11b 起 dhtest 在本主机 5/5 完成（WP-11b 与 WP-11b-fix3 报告）

**状态：未关闭——环境限制。不视为本包的回归，
也不是系统缺陷。**

**观测。** 在 WP-10d 构建上，`dhtest` 以每条命令
3600 s 的超时在干净的环境中运行了两次（只有一个 QEMU，负载
均值 < 1）：

| 运行 | 墙钟时间 | 串口输出 | 判定 |
|---|---|---|---|
| 1 | 48 min，手动终止 | `dhtest` 回显之后 0 字节 | 无判定 |
| 2 | 46 min，手动终止 | `dhtest` 回显之后 0 字节 | 无判定 |

两次运行中 QEMU vCPU 都确实在执行，并没有挂起：被采样的
vCPU 线程处于 `R` 状态，QEMU 进程持续占用
**74–76 % CPU**（以 `/proc/<pid>/stat` 的
第 14+15 个字段在 10–15 s 窗口内的差值测得）。

**串口日志为何沉默（这是预期行为，不是故障）。** 服务体经
以下路径到达：
`crypto_l1_dispatch()` → `core_kcap_run_fn()` → `kcap_begin()`，而
`kcap_begin()` 会安装 KCAP 捕获钩子，该钩子在捕获期间*同时抑制帧缓冲
和串口*（见 `ocos/kernel/core_kcap.c:60-64` 处的注释）。所以
`crypto_cmd_dhtest()` 里的每一个 `screen_console_puts()`——
包括它的第一行在内——都写入一个
内存缓冲区，整段文本在服务返回时由
`l1svc_main()` 的 `puts_(out)` 一次性发出。WP-10c 的
基线显示的正是这种形态：`[runner] got 1043 chars for
'dhtest'` 整块到达。**因此“串口日志已经沉默了
N 分钟”并不是挂起的证据**，不得
用作判定标准；唯一有效的标准是 vCPU 是否
仍在运行，以及是否最终会有一行 `5/5 correctness tests passed`
到达。

**为什么这不是 WP-10d 的回归。** 本包没有改动
加密服务或大数算术中的任何东西：

```
$ git diff 4fb5f362..HEAD -- ocos/services/crypto/ \
      ocos/kernel/core_umul64* ocos/kernel/core_lib_bigint*
(empty)
```

`4fb5f362` 是 WP-10c Release 的提交。构建标志也
没有变化（`git diff 4fb5f362..HEAD -- Makefile` 显示 `CFLAGS`、
`-O` 或 `-mno-sse` 没有改动）。所以模幂开销所在的代码路径，与 WP-10c Release
当时执行的代码路径逐字节相同。

**历史基线。** WP-10c 包在同一主机上记录了：

```
  TLS KEX (2 modexp) time: 277700 ms
  2048-bit modexp time: 405640 / 0 ms
```

也就是说，**一次** 2048 位模幂约需 ~405 s，而 `dhtest` 要执行若干次
（固定向量测试加上 3 次相同的确定性运行，再加上一次
规模扫描，仅其 `len=256` 一例就是 ~len^3）。*可见*计时
总计 ≈ 20 min。WP-10d 的两次运行超过这一数值 2× 以上，不得不
被停止，这与负载共享的 ARM 主机上 TCG 的时序波动相符，而不是与
功能性回归相符——但
**这份记录并不声称该运行本会通过。** 它
被记为未完成，这是如实的状态。

**代替重新运行 `dhtest` 而采用的回归证据：**

1. `git diff 4fb5f362..HEAD -- ocos/services/crypto/ ocos/kernel/core_umul64*`
   为**空**——本包没有触碰任何 crypto/bignum 代码；
2. `tools/l1_regression_ush.py` → **`summary: 33/33 OK, 0 failure(s)`**；
3. `make test-strict` → **两条轨全绿**；
4. WP-10c Release 记录（Tag `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk`，
   构建 601），其中 `dhtest` 在同一 crypto 代码路径上报告了 `5/5 correctness tests passed`
   和 `determinism (3 runs): IDENTICAL`。

**可选的抽查（不是主要验收项）。** 如果想要
一个实况信号，就运行一次缩小规模的模幂——`crypto_dh_modexp_n()` 配合
512 位操作数在 TCG 下几秒内即可完成，并且执行的是同一批
算术例程。完整的 2048 位 `dhtest` 应当在配有 KVM 的
主机上重跑（或者在空闲的 TCG 主机上给一个多小时的时间窗），而不是
在共享的 CI 时间窗里。

**更新（WP-11b，2026-12-24，重建后的环境）。** 在重建的
主机上（x86_64，仅 TCG，无 KVM），`dhtest` 在
900 s 的命令预算内跑完了：`5/5 correctness tests passed`、
`determinism (3 runs): IDENTICAL`，打印的计时为 67070 ms（1024 位
模幂）、149400 ms（TLS KEX）、223996 ms（2048 位模幂）；从该命令到
提示符返回大约 5.2 min 墙钟时间。这只是**一次**运行；使上面两次运行
未完成的那种波动并没有被重新测量，所以
该条目作为环境限制保持未关闭，而不是被关闭。
证据：`evidence/wp-11b-realtek-wired-nic/dhtest-rtl8139.log.txt`。

---

## WP-12_WP-10d-P3-05-wp12-watchdog-e2e-gate-stale-Reserved（WP-10d，本次发现，既有欠账）：WP-12 watchdog/日志 E2E 门仍断言已删除的 L0 恢复 shell 与可写的 /var/log，其 14 个场景中有 7 个无法通过

> **问题台账：** `WP-12_WP-10d-P3-05-wp12-watchdog-e2e-gate-stale-Reserved` | 旧编号：KI-WP10D-05 | 等级：P3 | 状态：已立项（未修） | 依据：既有的门禁欠账，14 个场景里的 7 个；其后无更新记录

**状态：未关闭——既有的门禁欠账，不是 WP-10d 的回归。**

`tools/wp12_watchdog_logging_e2e.py` 在当前 ISO 上报告
**7/14 个场景 PASS**。这些失败全都是关于已不复存在的
功能的断言，而不是被测代码中的缺陷：

| 场景 | 断言 | 为什么无法通过 |
|---|---|---|
| S4、S5 | `file: /var/log/kernel.log open, N bytes (rotate at N, keep 3)` | 客户机打印 `file: /var/log/kernel.log not open (no filesystem mounted?)`——ISO 直接启动的环境没有可写的根文件系统 |
| S10 | `health: exported N bytes to /var/log/health.json` | 同上，没有可写的 `/var/log` |
| S11 | 输出包含 `Type 'help' for commands` | 该字符串**在树里的任何地方都不复存在**（对 `ocos/` 执行 `grep -rn` = 0 处命中）；3.0.0 的 WP-03 移除了 L0 用户面 |
| S12、S13 | `watchdog hw start` 必须真正复位并落回那个提示符 | 没有这样的提示符可以落入 |

**结构性原因。** 自 3.0.0-WP04-fix1 起，
`ush` 就有意拒绝 `exit`（`ocos/l1apps/ush/main.c:545-558`；注释写着
“there is nothing to exit TO. WP-03 removed the L0 user plane, so once
ush exits the launcher returns into kmain's bare halt loop”）。
`qemu_runner.boot_to_recovery()` 和 E2E 自己的 `run_boot()` 仍在
驱动旧的流程（到达 `ush>` -> 发送 `exit` -> 等待 `oc>`
横幅），所以它们阻塞在一个永远不会出现的提示符上。

**WP-10d 中应用的局部修复**（这让三个场景重新变得诚实，
失败数由 12 -> 7）：
- `tools/qemu_runner.py boot_to_recovery()`：在 `exit` 被拒绝时
  额外把 `ush>` 接受为有效的终止状态，而不是
  抛出 TIMEOUT。
- `tools/wp12_watchdog_logging_e2e.py run_boot()`：接受
  `(?:ush>|oc>)` 作为命令完成的提示符。只匹配 `oc>`
  会让每个 `expect()` 超时，从而把若干条命令的输出
  合并成一块并产生虚假的计数（例如 `dmesg 5 -> 38 lines`）。
  修好之后，S1b/S3/S6 由 FAIL 翻转为 PASS。

**WP-10d 未触及：**
`git diff --name-only 4fb5f362..HEAD | grep -iE "watchdog|klog|logcat|dmesg|health"` 为空。

**Release 处理。** `tools/build_release.sh --deep` 仍然为了留档而运行该门禁，
并把如实的分数打印到
`evidence/release_wp12_e2e.log`；它不会悄悄丢弃它，也不会报告
虚假的绿色。让该门禁重新有意义（给测试
环境一个可写的 `/var/log`，或把断言重新对准
ush 时代的界面）本身是一项独立的工作包。

另一项深度门禁 `tools/run_fix4_regression.py` 为绿：
**31/31 项检查通过，0 项失败**。

---

## WP-10d-P0-06-every-uefi-boot-panics-watchdog-init-Fixed（WP-10d，本次发现并修复）：每次 UEFI 启动都在 watchdog_init 里以 #PF panic，原因是 ICH9 RCBA GCS 页未映射即被解引用

> **问题台账：** `WP-10d-P0-06-every-uefi-boot-panics-watchdog-init-Fixed` | 旧编号：KI-WP10D-06 | 等级：P0 | 状态：已修复 | 依据：在 WP-10d 修复（ICH9 RCBA GCS 页已映射）

**状态：已修复。**

症状：在 OVMF/UEFI 下启动 ISO 时在进入 shell 之前就死掉：

```
*** EXCEPTION 14: #PF Page Fault ***
  error_code=0x0000000000000000  rip=0x0000000000128ED5  cs=0x18
  cr2=0x00000000FED1F410  (faulting address)
KERNEL PANIC (no crash handler installed): ring-0 exception 14
System halted.
```

`addr2line` 把 `rip=0x128ED5` 解析为 **`watchdog_init`**。
`cr2 = 0xFED1F410` 正是 `RCBA (0xFED1C000) + 0x3410`，即
ICH9 的 **GCS** 寄存器（`ICH9_CC_GCS`，QEMU 的 `hw/i386/ich9.h`）。

原因：`ocos/services/crash/src/svc_crash_watchdog.c hw_probe_tco()`
启用了 RCBA 芯片配置窗口，随后直接解引用 GCS：

```c
volatile u32 *gcs = (volatile u32*)(uintptr_t)(g_rcba + 0x3410);
u32 gcs_v = *gcs;      /* <-- unmapped under OVMF */
```

它上方的注释甚至已经指出“SeaBIOS does not touch it, so the
driver enables it ... itself”，而这在 BIOS 轨上确实成立：SeaBIOS
早已映射了该页，所以那次无条件读取可以工作。OVMF
映射的是另一组页，所以完全相同的读取出了错。这与
SDHCI BAR #PF 是**同一类缺陷**（KI-WP10D-01）：固件
MMIO 被当作已经存在，而不是被显式映射。

它为什么在 WP-10d 浮现：Release 链的 UEFI 启动门禁只在
OVMF 路径解析被修好之后才变得可达（与 KI-WP10D-05
相邻的工作）。在此之前，该门禁更早就失败了，败在
缺少 pflash 镜像上，从未走得足够远以暴露这个 panic。缺陷
本身早于 WP-10d。

修复：在首次访问 GCS 之前映射 RCBA 页，用的是与 SDHCI 驱动相同的
辅助函数模式：

```c
u64 gcs_addr = g_rcba + 0x3410;
(void)mem_vmm_map_page(mem_vmm_kernel_as(), gcs_addr & ~0xFFFULL,
                       gcs_addr & ~0xFFFULL,
                       VMM_FLAG_PRESENT | VMM_FLAG_WRITE);
volatile u32 *gcs = (volatile u32*)(uintptr_t)gcs_addr;
```

修复之后已验证，UEFI 启动（`q35` + `OVMF_CODE_4M` + 可写的 VARS）：
- `PANIC=0`（此前：每次启动一次内核 panic）
- 两个启动门禁字符串都存在（`Type 'help' for built-in commands`、
  `Open Cube OS User-space Shell`）
- watchdog 在 UEFI 轨上记录正确：
  `TCO probe: RCBA=0xfed1c000 GCS=0x0 (NO_REBOOT bit 0)` 和
  `Intel TCO found: PMBASE=0x600 TCOBASE=0x660 CNT=0x0 (RUNNING)`

---

## WP-10d-P2-07-gen-api-docs-purges-command-pages-Fixed（WP-10d，本次发现）：gen_api_docs 无法枚举 L1 命令面，`--pages` 因此清掉 303 个真实命令页，网站构建随后因 422 个死链失败

> **问题台账：** `WP-10d-P2-07-gen-api-docs-purges-command-pages-Fixed` | 旧编号：KI-WP10D-07 | 等级：P2 | 状态：已修复 | 依据：发行链传入 --l1-registry / --help-capture，生成器拒绝降级（KI-WP11B-36、KI-WP11B-43，WP-11b-fix3）

**状态：未关闭（工具欠账）——已在 Release 链中规避。**

`tools/gen_api_docs.py --pages --pages-zh` 会删除每一个
其命令不在 `cmds` 表中的
`docs/(zh/)manual/commands/*.md`（“purge ghost pages”，`gen_api_docs.py:1004-1018`）。
这是个合理的想法，但该表是由一次运行时注册表
捕获构建的，而随包发布的捕获 `evidence/help_a_runtime.txt` 是一份
**构建 535 的启动日志**，不含任何注册表行。在本树上的
实测效果：

```
gen_api_docs: command pages - 9 pages across 1 domains
gen_api_docs: command pages (zh) - 9 pages across 1 domains
gen_api_docs: command pages (en) - purged 303 stale page(s)
gen_api_docs: command pages (zh) - purged 303 stale page(s)
```

运行之后的 `docs/data/commands.json`：`count_v2_surface = 9`、
`count_l0 = 0`、`count_l1_svc = 0`、`count_l1_builtin = 9`——只有
ush 内建命令幸存。但那 303 条命令**确实存在**：
`ocos/l1apps/` 有 286 个源码目录，`ocos/apps/` 有 309 个 `.elf`
文件，而上一个 Release（`4fb5f362`）曾交付 313 个页面。

后果：`website/build.sh`（vitepress）随后因 **422 个死链**
而失败，因为手写的手册页面仍然链接到被清除的
目标——`manual/function-dictionary.md`、`troubleshooting/error-codes.md`
和 `troubleshooting/network-issues.md`（以及它们的 zh 副本）。因此
Release 链始终无法完成第 5 步。

为什么这份捕获没有用：实时抓取路径也是坏的。
`capture_help_via_qemu()` 等待的 `oc>` 提示符在 3.0.0 里已不复
存在（与 KI-WP10D-05 根因相同），而 `help`/`help -a` 的输出要经过
ush 的**分页器**（“[-- lines 1-23/353  PgDn:next PgUp:prev
q:quit --]”），所以单次 `sendline("help -a")` 只能捕获
第一屏。

**WP-10d 中的规避：** `tools/build_release.sh` 现在调用
`gen_api_docs.py --help-capture ... --md`，不带 `--pages`/`--pages-zh`，
所以数据文件和 `INTERFACES.md` 仍会重新生成，但
命令页不会被清除。这 303 个页面已从
`4fb5f362` 恢复并且完好。

**真正的修复（独立的工作包）：** 用一次
能感知分页器的、ush 时代的抓取重新生成注册表捕获（发送 `help -a`，持续喂给
分页器直到它报告最后一屏或发送 `q`，解析 A-Z 的注册表行），并
让 `capture_help_via_qemu()` 等待 `ush>` 而不是 `oc>`。

**更新（WP-11b，2026-12-24）——对这棵树已解决。**
`evidence/help_a_runtime.txt` 重新是一份对所交付
构建的分页器感知的 `help -a` 捕获（标头为 314 个程序，314 行）。把它同时作为
`--help-capture` 和 `--l1-registry` 提供后，`gen_api_docs.py --md --pages
--pages-zh` 把“314 listed programs + 9 hidden entries”合并进一张
334 行的表，并按每种语言重新生成 334 个页面，没有清除任何页面
（此前每种语言缺 21 个页面——`nic_thru`、`i40e`、`ice`、
`nvme_*` 等——这些已被补上）。上面这条记录没有
看到的两点：

* 清除的原因既在于缺少 `--l1-registry` 参数，也同样
  在于过期的捕获：`make api-docs` 传了这个参数，而 `--pages` 那次运行和
  `build_release.sh` 的第 5 步没有传；
* 因此第 5 步还在每次 Release 运行时改写了 `docs/data/commands.json`、
  `INTERFACES.md`（“command homes: 9 total”）以及网站的统计块
  （“commands: 9”）——已提交的文件和
  已发布的站点从 WP-10d 一直到此刻都带着这个状态。
  `build_release.sh` 现在传入注册表；这些文件和站点
  重新读到 334。

“真正的修复”清单中仍未解决的一项：生成器内部的 `capture_help_via_qemu()`
（`--qemu` 路径）仍在等待一个 3.0.0 已不再有的提示符；它
没有被触及。

---

## WP-10d-P1-08-publish-site-deployed-nothing-Fixed（WP-10d，本次发现并修复）：publish_site.py 什么都没部署却报告成功，其分批方式也永远完不成一次完整发布

> **问题台账：** `WP-10d-P1-08-publish-site-deployed-nothing-Fixed` | 旧编号：KI-WP10D-08 | 等级：P1 | 状态：已修复 | 依据：在 WP-10d 修复

**状态：已修复。**

`tools/publish_site.py` 中的两个缺陷，都是在发布
构建 610 的站点时遇到的。

**1. `OUT = 'out'` 是从调用者的 cwd 解析的。** 只有当
操作者恰好从 `website/` 运行该脚本时它才有效——这一点没有文档，
而且其他任何 `tools/` 脚本都不这样做。从仓库根目录运行时，
`os.walk('out')` 什么也找不到，所以 `local_paths` 和 `todo` 结果都为
**空的**：脚本打印 `to upload: 0 files, 0.0 MB`，然后
发布一棵与线上完全相同的树。这次部署是一次静默的
空操作，读起来与成功毫无区别。

实测证据表明它在撒谎：连续三次运行都报告没有工作，
而线上站点仍在提供 `build: 601`，并且对同一个文件，
本地的 blob sha（`5fbba8d8...`）与线上的
（`d7c6f64c...`）不同——显然*有*工作可做。通过从仓库根目录解析 `out/`
修复。

**2. `chunk(entries, 300)` 把每一批都链到前一棵树上。**
到第 13 批时，这条链已经足够深，GitHub 对每次重试都只用
一个裸 `404` 回应 `POST /git/trees`，所以完整的发布永远无法
完成。另一个极端同样失败：一次携带全部
1207 个条目 / 228 MB 的扁平调用得到 `Sorry, your request timed out. It's likely
that your input was too large to process. Consider building the tree
incrementally`。可行的工作点是单次扁平调用，
再加上脚本本来就有的重试：

```
batch 1 retry 1: Server Error
batch 1 retry 2: Server Error
batch 1 retry 3: Sorry, your request timed out. ...
batch 1/1 (1220 entries) -> 0acd1d296d
verified: 3770 blobs, 3745 kept from base, 13 pruned
gh-pages -> fc17b5dc21c0d9d33153798a7928eb4905048064 err: None
```

注意安全检查自始至终都在起作用：一次按目录增量构建的尝试
被**拒绝**了（“tree would drop 3732
files, e.g. assets/app.js, ...”），而不是静默地发布一个
被掏空的站点。

修复之后，gh-pages 提供构建 610：线上的 `update.json` 和
`assets/site-data.js` 都报告 610，已发布 ISO 的 sha256 与
已发布的产物（`d6957ffd...`）相符，1182 个文档页，3809 个树
条目，`truncated: false`。

---

## WP-11a-P0-01-msix-enable-dereferences-unmapped-bar-Fixed（WP-11a，本次发现并修复）：bus_pci_msix_enable() 解引用了未映射 BAR 的物理地址，第一次写 MSI-X 表就以 #PF 使内核 panic

> **问题台账：** `WP-11a-P0-01-msix-enable-dereferences-unmapped-bar-Fixed` | 旧编号：KI-WP11A-01 | 等级：P0 | 状态：已修复 | 依据：在 WP-11a 发现并修复

以 `OC_NETDEV="e1000e,netdev=n1"` 启动客户机，在
shell 起来之前就死了：

```
*** EXCEPTION 14: #PF *** error_code=0x2 rip=0x21FDB8 cr2=0xFEBD0000
KERNEL PANIC (no crash handler installed)
```

`addr2line -e build/opencube.elf -f -C 0x21FDB8` 指认了
`bus_pci_msix_enable`；`objdump` 显示出错的指令是
`mov %eax,(%rbx)`——对 MSI-X 表的第一次写。

根因：`bus_pci_msix_enable()` 和 `bus_pci_msix_mask()` 把
各自的基址指针计算为

```c
u64 base = b->virt ? b->virt : b->base;   /* WRONG */
```

这一回退使得代码在 `virt` 为 0 时写向 **物理** BAR 地址。
内核只对前 4 GiB 做恒等映射，因此任何
高于它的 BAR 都是未映射的，这次写就会出错。`bus_pci_map_bars()`
恰恰是为这种情况有意设 `virt = 0`——那里的注释
已经写明驱动应当 "fail its probe honestly instead of
writing to a wild address"——而 MSI-X 路径挫败了这一策略。

修复：两个函数现在都提前退出，而不是回退：

```c
if (b->virt == 0) return -1;
u64 base = b->virt;
```

驱动随后退化为轮询，对一个它够不到的
BAR 而言，这就是诚实的结果。

## WP-11a-P1-02-pci-enumerate-wipes-bar-virt-alias-Fixed（WP-11a，本次发现并修复）：bus_pci_enumerate() 对设备表 memset，抹掉了每个 BAR 的 `virt` 别名，重新枚举后所有驱动的 MSI-X 都悄然退化为轮询

> **问题台账：** `WP-11a-P1-02-pci-enumerate-wipes-bar-virt-alias-Fixed` | 旧编号：KI-WP11A-02 | 等级：P1 | 状态：已修复 | 依据：在 WP-11a 发现并修复

KI-WP11A-01 修复之后，同一个 e1000e 探测报告的是
`irq=polling vec=0`，而不是它早先各次运行中取得的 `irq=msix vec=48`。
e1000e 中断设置里的临时诊断打印出

```
[diag] bar0 base=0x0feb80000 size=0x000020000 virt=0x000000000
```

也就是说 **每一个** BAR 的 `virt` 都是 0，尽管 BAR 基址远
低于 4 GiB，因此完全可映射。

根因：`bus_pci_enumerate()` 开头是

```c
memset(g_devices, 0, sizeof(g_devices));
```

而 `bus_pci_init()` 过去是先调用 `bus_pci_enumerate()`，然后才
映射 BAR。因此任何 **第二次** 枚举都会把已经装好的 `virt`
别名清零。有若干调用者只重新枚举、不重新映射：
`drv_bus_pci.c:147`、`drv_bus_pcie.c:74`、
`drv_storage_virtio_blk.c:1082`、`svc_diag_l1.c:1376`。

这是一个教科书式的“症状在驱动，缺陷在总线”的
案例。重新枚举的探测拿到的是一张每个
`virt` 都是 0 的 BAR 表，于是 `bus_pci_msix_enable()`（KI-WP11A-01 之后）正确地
拒绝了，MSI-X 静默地变成了轮询——链路上任何地方
都没有错误消息。

修复：BAR 映射移到了 `bus_pci_enumerate()` **内部**，就在
`scan_bus()` 之后、桥计数之前，这样映射就永远不会
与它所属的表分离。`bus_pci_init()` 和重扫描插入路径中
如今多余的映射循环已删除。
`bus_pci_map_bars()` 是幂等的，所以余下的直接调用者
是安全的。

验证：`irq=msix vec=48` 回来了，没有 panic，ISO 大小回到
10250240 B（无诊断残留），igb 独立报告
`irq=msix vec=30`。

## WP-11a-P1-03-nic-update-stats-never-called-Fixed（WP-11a，本次发现并修复）：driver_nic_*_update_stats() 在三个驱动里都有定义却从未被调用，所有硬件统计都打印为 0

> **问题台账：** `WP-11a-P1-03-nic-update-stats-never-called-Fixed` | 旧编号：KI-WP11A-03 | 等级：P1 | 状态：已修复 | 依据：在 WP-11a 发现并修复

`drv_net_e1000e.c`、`drv_net_igb.c` 和 `drv_net_ixgbe.c` 各自定义了一个
`driver_nic_*_update_stats()`，它读取读清除的硬件
计数器（`GPRC`、`GPTC`、`RXERRC`、`RLEC`）。它们当中没有任何一个
曾在任何地方被调用。

后果：五次成功的 ping 之后，诊断命令打印的是
`hw gprc=0 gptc=0`——不是错误，只是一个看上去合理的零。这是
最危险的一类缺陷：一个写好了却
从未接线接通的功能，产生的输出看上去像一个正常工作的空闲
计数器。

三个驱动中还有两个从未打印过 `gprc`/`gptc`
（`igb` 在任何地方都没打印它们，`ixgbe` 只打印了 `rxerr`），因此即使
把调用接上之后，这些值也依然不可见。

修复：`update_stats()` 现在由每个 `print_state()` 调用，位置就在
`!d->up` 守卫之后，并且 `igb`/`ixgbe` 得到了缺失的
`hw gprc=... gptc=...` 输出行。

对照真实流量验证过，不是凭信任接受：五个 ping 回复产生
`igb: hw gprc=5 gptc=5 rxerr=0` 和
`e1000e: hw gprc=5 gptc=5 rxerr=0 rlec=0`。

## WP-11a-P2-04-i217-i218-no-datasheet-RealHW-Pending（WP-11a，资料所限，真机待验）：I217/I218 没有可获得的 Intel 数据手册，其器件专属寄存器未实现

> **问题台账：** `WP-11a-P2-04-i217-i218-no-datasheet-RealHW-Pending` | 旧编号：KI-WP11A-04 | 等级：P2 | 状态：真机待验 | 依据：I217 按 A 级手册实现，I218 按同家族以 B 级实现（WP-11a 结项报告）

82574、82576、82580、82583V、82598、82599、I210、I350、X550、XL710、E810 与 I219 的数据手册均已获得，并在 `docs/reports/WP-11a-intel-wired-nic-驱动官方手册查证记录.md` 中引用。

**I217/I218 是例外。** `www.intel.com` 及其区域镜像对该文档返回 403（Akamai），`cdrdv2.intel.com` 的 `getContent` 端点返回 200 但没有 `fileName`，因此取不到文件。

按「严禁凭记忆写代码」，I217/I218 器件专有模块（PHY 电源管理、AMT 交互）的寄存器序列没有凭记忆编写，82574 的数值也**没有**被当作替身沿用。e1000e 驱动匹配它能从 Intel 的支持芯片清单中给出依据的 I218 器件 ID，但不声称任何 I217/I218 独有的功能。

状态：真机待验 / 无法获得数据手册。

## WP-11a-P1-05-ixgbe-rss-hash-wrong-field-Fixed（WP-11a，本次发现并修复）：ixgbe 从错误的描述符字段读 RSS 哈希，结果恒为 0

> **问题台账：** `WP-11a-P1-05-ixgbe-rss-hash-wrong-field-Fixed` | 旧编号：KI-WP11A-05 | 等级：P1 | 状态：已修复 | 依据：在 WP-11a 发现并修复

ixgbe 接收路径从 `cmd_type_len` 读取 RSS 哈希
（高级描述符偏移 8）。按 82599 数据手册的表 7-16，哈希
位于偏移 4-7，即描述符
`addr` 字段的 **高 32 位**。

结果：哈希始终是 0 或垃圾值，于是 RSS 看上去已配置，
但从来没有队列被它选中。

修复：`(u32)(desc->addr >> 32)`。

## WP-11a-P1-06-i40e-assumes-firstq-zero-RealHW-Pending（WP-11a，真机待验）：i40e 假定 PFLAN_QALLOC.FIRSTQ == 0

> **问题台账：** `WP-11a-P1-06-i40e-assumes-firstq-zero-RealHW-Pending` | 旧编号：KI-WP11A-06 | 等级：P1 | 状态：真机待验 | 依据：发现并修复：队列基址在探测时读取；真机待验（WP-11a 结项报告）

i40e 驱动没有可编程的 BAR0 描述符基址/长度寄存器——队列基址经管理队列交给固件（`CONFIG_TX_QUEUE` 0x0203 / `CONFIG_RX_QUEUE` 0x0202），驱动只写 `QTX_TAIL` / `QRX_TAIL`。

全局队列索引是 `local + PFLAN_QALLOC.FIRSTQ`。驱动假定 `FIRSTQ == 0`。QEMU **没有 i40e 模型**，所以这一点无法演练；在真机上，非零的 FIRSTQ 会让每次门铃写敲到错误的队列上。

状态：真机待验。这一假定写在驱动头部的注释里，没有藏起来。

## WP-11a-P1-07-e810-ice-datapath-not-implemented-RealHW-Pending（WP-11a，已声明的范围决定，真机待验）：E810（ice）的收发数据通路未实现——这是有意为之

> **问题台账：** `WP-11a-P1-07-e810-ice-datapath-not-implemented-RealHW-Pending` | 旧编号：KI-WP11A-07 | 等级：P1 | 状态：真机待验 | 依据：发现并修复：1069 行，含 TX/RX 环；真机待验（WP-11a 结项报告）

`drv_net_ice.c` 实现了 PCI 匹配（9 个 E810 器件 ID）、完整的 64 MiB BAR0 映射、`PF_FW_*` 管理队列对、从 `PRTPM_SAL/SAH` 读取 MAC、经 WP-09a 的 MSI/MSI-X，以及经管理队列下发 RSS 密钥/LUT。

**它没有实现 TX/RX。** `send`/`recv` 返回 -1，`tx_errors`/`rx_errors` 递增，`num_tx_queues`/`num_rx_queues` 保持为 0。诊断命令的结尾是

```
ice: scope=identify+AQ+MAC+MSI-X+RSS-config; datapath=NOT-IMPLEMENTED
     (真机待验, see KNOWN_ISSUES.md)
```

原因：E810 的发送路径由 Tx Comm Scheduler 门铃（`QTX_COMM_DBELL 0x002C0000 + 4*DBQM`）连同 `QTX_COMM_HEAD` 和一条完成队列链（`GLCOMM_CQ_CTL 0x000F0000 + 4*CQ`、`GLTCLAN_CQ_CNTX0 0x000F0800 + 4*CQ`）驱动。驱动它需要**队列上下文**与 **CQ 上下文**的精确字段布局。这些布局没能从 2750 页的数据手册里还原出来：在第 1780–1960 页逐页检索 `QTX_TAIL[` / `QINT_RQCTL[` / `QINT_TQCTL[` 一无所获，默认的文本提取里也完全没有 `QTX_TAIL` / `QINT_RQCTL` 这两行。

与其猜一个上下文布局、交付一个会悄悄破坏描述符的驱动，数据路径被声明为未实现。器件仍然注册，于是它**可见但不可用**——这样它的状态和范围声明可以被检视，这是报告它的唯一诚实的方式。

另注：跨代复制寄存器在这里可以被证明是无效的：E810 与 XL710 的每一个对应寄存器都不同（见查证记录 §0.3）。

状态：真机待验 / 数据路径按声明不在范围内。

## WP-11a-P2-08-e835-no-register-datasheet-b-grade-RealHW-Pending（WP-11a，B 级实现，真机待验）：E835 没有寄存器级数据手册；驱动确实写了，依据是同族架构加上可独立验证的硬件原理

> **问题台账：** `WP-11a-P2-08-e835-no-register-datasheet-b-grade-RealHW-Pending` | 旧编号：KI-WP11A-08 | 等级：P2 | 状态：真机待验 | 依据：B 级实现，819 行；真机待验

### 已存在的（A 级证据）

E835 是真实存在的：7 nm，最高 200GbE，SKU 有 `E835-CCEM1`、`E835-XXVDA2`、
`EZE835CCAM1`。Intel 的产品简介（docid 913514）在第 13 行
声明驱动兼容性涵盖 "800 Series Controllers (E835, E830,
and E810)"，并在第 35 行声明 800 系列就是 200Gb/100Gb 的 E835
产品族。PCI 设备 ID `0x1248`、`0x1249`、`0x124a`、`0x1256` 来自
公开的 `pci.ids` 数据库（厂商 `0x8086`），就识别用途而言它是 A 级
证据。

### 不存在的（且从不声称）

E835 **没有寄存器级数据手册**——只有那份 4 页的
简介。“驱动兼容”并不意味着“相同的寄存器映射”：
验证记录中的 E810 与 XL710 对比证明 Intel
会在不同架构之间整体地重命名、重新编号寄存器。

**因此 E835 的 A 级寄存器证据为零。**本仓库中没有任何地方
把 E810 的地址当作 E835 的事实来陈述。

### 实现了什么，依据是什么（B 级）

`ocos/drivers/net/drv_net_e835.c` 实现了完整的探测，外加
队列/描述符/数据通路驱动。它的证据等级是 **B-GRADE**，
由两个可独立核查的来源构建而成：

1. **同族架构**：简介本身声明了 800 系列的
   驱动兼容性（第 13 行），因此 LAN 队列寄存器布局
   （`PFLAN_*`、`QRX_*`、`QTX_*`、`GLTCLAN_*`）被假定为与
   E810 共享。头文件注释把每一个这样的偏移都标注为 `ASSUMPTION`，而不是
   事实。
2. **Linux 硬件原理**：队列使能握手（写
   `QENA_REQ`、轮询 `QENA_STAT`）、TAIL 门铃推进、描述符 DD
   位作为硬件完成标志、TX
   描述符中的 `EOP|RS` 命令位——通用的 Intel 队列引擎行为，在
   树内 Linux 驱动中可见。实现是 **独立
   编写的**，采用 Apache-2.0，**没有复制任何 GPL 代码**（许可
   隔离）。

### 有意不声称

RSS 和 MSI-X 多向量 **未在 E835 上实现**：两者都需要
管理队列（AQ）引擎，而它只有 A 级寄存器手册才能
给出规定。凭同族推测去声称它们就是捏造。

### 为什么 B 级风险可见而非隐藏

E835 的 `send`/`recv` 只在器件真正置起某个描述符的 DD 位时才报告成功。如果按同家族推定的偏移是错的，失败会以探测失败或数据路径死掉的形式露出来——**它不可能悄悄地假装在工作**。在真机上跑一次就能证伪或证实它。

状态：**B 级已实现 / 真机待验**。在结项报告里列在 B 级一栏，从不混入 A 级证据。

## WP-11a-P3-09-qemu-e1000e-no-rx-multiqueue-Env-Limit（WP-11a，环境限制，非驱动缺陷）：QEMU 的 e1000e 模型无法演示 RX 多队列，用户态 netdev 下 max_queue_num 恒为 0

> **问题台账：** `WP-11a-P3-09-qemu-e1000e-no-rx-multiqueue-Env-Limit` | 旧编号：KI-WP11A-09 | 等级：P3 | 状态：环境限制 | 依据：用户态 netdev 下 max_queue_num 恒为 0

QEMU 的 e1000e 仅通过 `conf.peers.queues` 暴露队列配置：

```c
/* hw_net_e1000e.c:325 */
s->core.max_queue_num = s->conf.peers.queues ? s->conf.peers.queues - 1 : 0;
```

在 QEMU 10.2.1 上，请求更多队列的两种方式都不起作用：

- `-device e1000e,queues=2` -> `Property 'e1000e.queues' not found`
- `-netdev user,id=n1,queues=2` -> `Invalid parameter 'queues'`

因此 `max_queue_num` 始终为 0，RX 永远只能使用队列 0。TX 仍在驱动的各个队列之间轮转（`hw_net_e1000e_core.c:635` 用 `int target_queue = MIN(core->max_queue_num, queue_index);` 进行钳制）。

这是模拟器的一项限制，对其如实记录，而不是加以掩盖。对 e1000e 已动态证明的有：`vec=48` 的 MSI-X，两个环已完成编程并上报（`queues rx=2 tx=2`），RSS 已配置为 `reta=128 keylen=40`，存在实时的非零 RSS 哈希（`last_hash=0x0000004a`），TX 在两个队列上均有分发（`q0 tx=3 q1 tx=2`），以及 5/5 的硬件数据包计数器与 5 个 ping 应答相符。RX 完全落在队列 0 上是模拟器所致，而不是驱动的问题。

QEMU 将 igb 建模为 16 个队列和 10 个 MSI-X 向量，igb 确实以更大的规模演示了同样的特性：`queues rx=4 tx=4 msix_vectors=10 irq=msix vec=30`，`last_hash=0xd3dc8600`，TX 分布在全部四个队列上，`hw gprc=5 gptc=5`。

## WP-11a-P2-10-tcg-throughput-0-116-mib-per-s-Env-Limit（WP-11a，环境限制，非缺陷）：QEMU TCG 下 64 MiB 单流吞吐为 0.116 MiB/s

> **问题台账：** `WP-11a-P2-10-tcg-throughput-0-116-mib-per-s-Env-Limit` | 旧编号：KI-WP11A-10 | 等级：P2 | 状态：环境限制 | 依据：受上层 TCP 缓冲与 TCG 限制

在 igb 模型上使用以 RTC 为基准的时钟测量（`core_rtc_unix_now()`，而非 PIT 计数）：

| 形态 | 已校验字节数 | 损坏 | RTC 计时 | 速率 |
|---|---|---|---|---|
| 1 条流 x 64 MiB | 67108864 | 0 | 548 s | **0.116 MiB/s** |
| 4 条流 x 16 MiB | 67108864 | 0 | 142 s | **0.450 MiB/s** |

两者均为 **100% 字节校验通过**（`corrupt=0`，`byte verification 100% PASS`），并且都与主机对端自己的日志做了交叉核对，该日志记录了 `mib=64` 和四个独立的 `mib=16` 连接。单流形态比 4 流形态慢得多，因为客户机的单条 TCP 连接受限于 `rx_buf[8192]` / `TCP_RTX_BUF_SIZE 4096` 以及 100 ms 的接收轮询，而四条连接可以使这段延迟相互重叠。

该速率是在 TCG 下实际达到的速率，而不是目标值。TCG 速度慢不是跳过完整性校验的理由，这里的任何吞吐量数字都没有从更小规模的运行外推得出。

状态：环境限制，完整性已完全校验。

## WP-11a-P2-11-s3-resume-replay-only-e1000e-Fixed（WP-11a，既有欠账，非本次引入）：只有 e1000e 家族有 S3 恢复重放钩子

> **问题台账：** `WP-11a-P2-11-s3-resume-replay-only-e1000e-Fixed` | 旧编号：KI-WP11A-11 | 等级：P2 | 状态：已修复 | 依据：发现并修复：加入 ice/igb/ixgbe 的恢复重放钩子（WP-11a 结项报告）

`ocos/services/net/src/svc_net_drivers.c` 中的 `driver_nic_resume()` 只调用一个重放函数：

```c
void driver_nic_resume(void) {
    driver_nic_e1000e_resume();
}
```

`driver_nic_e1000e_resume()` 是一个真正完整的寄存器重放（用探测时的值重写 BAR0，恢复 PCI 命令寄存器，重新编程 CTRL/RCTL/RFCTL，重新武装**所有** RX 队列，并特意重新置位 `RFCTL.EXSTEN`，以使扩展描述符格式及其 RSS 哈希双字不会在一次睡眠过程中被悄悄丢失）。

igb、ixgbe、i40e 和 ice 驱动**没有**等效的钩子，因此在使用其中某个系列的情况下恢复的系统，返回时设备的寄存器已被平台复位，但其环仍保持着睡眠前的状态 —— 这就是典型的“网卡已启动，但最初的数据包消失”故障。

这是**既有债务**，而不是 WP-11a 回归：在本工作包之前，唯一拥有需要恢复的多队列/RSS 状态的 Intel 系列是 e1000e，因此单个重放钩子就覆盖了整个范围。为每个系列添加一个钩子是一项实际工作（各系列的上电时序和队列重新武装的顺序各不相同，并且 i40e/ice 的管理队列必须通过固件重新建立），而且这超出了 WP-11a 验收清单的范围。

状态：已记录，未修复。未来的工作包应将 `driver_nic_resume()` 泛化为按系列划分的虚函数表槽位，而不是继续添加硬编码的调用。

---

## WP-09_WP-11a-P1-12-sshd-misblocked-packet-after-newkeys-Fixed（WP-11a，WP-09 SSH 代码的既有缺陷，由 §4.8 SSH 联测发现）：客户机 sshd 在 NEWKEYS 之后发出一个分块错误的加密包，主机→客户机的 SSH 会话因此中止

> **问题台账：** `WP-09_WP-11a-P1-12-sshd-misblocked-packet-after-newkeys-Fixed` | 旧编号：KI-WP11A-12 | 等级：P1 | 状态：已修复 | 依据：WP-09 既有的 sshd 缺陷；在 WP-11a 发现并修复（KI-WP11A-15、-17、-18），服务器方向 5/5

**状态：OPEN — `ocos/services/net/src/svc_net_sshd.c` 中的既有缺陷（SSH 协议栈的服务端，由 WP-09 交付），不是 WP-11a 网卡驱动的缺陷，也不是本工作包引入的。** 在此记录，是因为 §4.8 要求如实报告 SSH 端到端项，而不是宣称其通过。

**测试内容。** `tools/ssh_g11a_e2e.py` 在模拟的 Intel 网卡上，针对真实的 QEMU 客户机驱动两个方向的测试：

- 方向 A（客户机是 **SSH 客户端**，主机运行 paramiko 服务端）：`<guest> ssh 10.0.2.2 2222 oc oc`。
- 方向 B（客户机是 **SSH 服务端**，主机是 paramiko 客户端）：

**方向 A 在 WP-11a 构建上端到端 PASS**：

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

该方向正是走 WP-11a 接收与发送数据路径的方向（客户机的 `send`/`recv` 都经由 Intel 网卡的环），所以网卡侧的结果确实是 green。

**方向 B 在客户机的 SSH 服务端内部失败，此时网络部分的工作已经完成。** 客户机一侧到达：

```
[sshd] banner exchange OK
[sshd] kex=curve25519 cipher=aes128-ctr
[sshd] KEXINIT exchange OK
[sshd] curve25519 KEX: shared secret computed
[sshd] computing RSA signature (2048-bit modexp, ~26s)...
[sshd] NEWKEYS exchange OK — encrypted mode active
[sshd] session failed (code 12)
```

而主机侧的 paramiko 客户端失败，报错为：

```
paramiko.ssh_exception.SSHException: Invalid packet blocking
  File "/usr/lib/python3/dist-packages/paramiko/packet.py", line 544
```

**根因，在线路上实测所得（并非猜测）。** 用 `-object
filter-dump` 抓取的会话数据（`/tmp/g11a_net.pcap`）显示，客户机在 `NEWKEYS` 之后发送的第一个密文包是 **616 字节**：

```
14:29:30.520882 IP 10.0.2.15.ssh > 10.0.2.2.41366: Flags [P.], ... length 616
14:29:30.668242 IP 10.0.2.15.ssh > 10.0.2.2.41366: Flags [P.], ... length 616
```

按协商出的参数（aes128-ctr、hmac-sha2-256 ⇒ 32 字节 MAC），即 `total_unenc = 616 - 32 = 584`，而 `584 % 16 = 8`。RFC 4253 §6 要求加密包的未加密部分必须是密码分组大小的整数倍（AES 为 16）。paramiko 的 `packet.py:544` 拒绝的正是这种情况：`if (packet_size - len(leftover)) % self.__block_size_in != 0`。

**错误的长度从何而来。** 它*不是* `net_sshd_send_packet_encrypted()` 中的填充公式。该公式（`pad_block = 16 - ((6 + payload_len) % 16)`，`+16` 为 `< 4` 时的取值）可以证明始终按 16 对齐——已对 0..599 内的每个 `payload_len` 穷举检验：

```
$ python3 -c "<formula> ... for pl in range(0,600): ..."
# zero misaligned totals
```

所以这个 616 字节的包是在一条不经过该辅助函数算术的路径上产生的——也就是说，缺陷出在 WP-09 sshd 自身在 NEWKEYS 切换前后的发包时序上，而不是出在共用的填充规则上。

**为什么这超出 WP-11a 的范围，以及为什么不“靠猜测来修”。** WP-11a 的验收标准是网卡清单、按系列覆盖、MSI/MSI-X、多队列 + RSS、完整特性集、总线/框架集成、吞吐压力测试和上层协议联测。出故障的组件是 WP-09 的 SSH *服务端*协议实现。在这里重写它恰恰就是工作包所禁止的「不得过度解耦，不得重复造轮子」违规，而不先孤立复现发出路径就直接修补成帧就是猜测。如实的状态是：

- SSH 客户端方向（该方向走的是 Intel 网卡数据路径）：**PASS**。
- SSH 服务端方向（WP-09 sshd 成帧）：**FAIL, pre-existing**，已连同上面的线路证据移交给 WP-09 的负责人。

**保留的证据。** `/tmp/ssh_e2e.log`（完整的运行输出）、`/tmp/g11a_net.pcap`（线路抓包），以及上面的包长算术。

**给 WP-09 负责人的后续事项。** 用固定的 `payload_len` 复现 NEWKEYS 之后的发包，在 sshd 中每个 `net_send()` 调用点转储 `total_unenc`（`net_sshd_sshd_send_pkt` 日志行已经打印前 32 字节和 `total_unenc`），找出绕过 `net_sshd_send_packet_encrypted()` 的那处调用。**不要**“修复” `net_sshd_send_packet_encrypted()`——它的算术是正确的。

---

## WP-10_WP-11a-P1-13-https-tls-handshake-fails-false-positive-gate-Fixed（WP-11a，§4.8 上层协议联测结果）：本环境下经 TLS 1.3/1.2 的 HTTPS 无法完成，历史上的“7/7 HTTPS”门含假阳性

> **问题台账：** `WP-10_WP-11a-P1-13-https-tls-handshake-fails-false-positive-gate-Fixed` | 旧编号：KI-WP11A-13 | 等级：P1 | 状态：已修复 | 依据：TLS 客户端最后一次改动在 WP-10；在 WP-11a 发现并修复，最终 8/8 PASS

**状态：OPEN — §4.8 的 HTTPS 项报告为 NOT PASSING。故障出在 TLS 客户端（`ocos/services/net/src/svc_net_tls.c`，最后由 WP-10 修改），而不在 WP-11a 的 Intel 网卡驱动中。** 本工作包没有修改任何 TLS 源文件（已验证：对内核源码而言 `git diff --name-only | grep -cE "tls|ssh"` 为 0）。

**明文 HTTP 在同一构建、同一网卡上通过**，这是把故障隔离到 TLS 而非数据路径的对照：

```
--- [wget http://10.0.2.2:8899/] ---
Connecting to 10.0.2.2:8899/
Connected.
<!DOCTYPE HTML>
<html lang="en">
<title>Directory listing for /</title>
```

HTTPS 失败：

```
ush> wget https://10.0.2.2:8443/hello.txt
Connecting to 10.0.2.2:8443/hello.txt (TLS)
TLS failed (code 1)
```

而主机侧的 OpenSSL 测试服务器看到的是同一事件：

```
[srv] TCP accepted from ('127.0.0.1', 56376)
[srv] first connection closed in handshake (SSLEOFError: [SSL:
      UNEXPECTED_EOF_WHILE_READING] EOF occurred in violation of
      protocol (_ssl.c:1081)) - awaiting the fallback
[srv] TIMEOUT waiting for kernel connection
```

所以 TLS 1.3 的 hello 是由客户机拆掉的，而 RFC 7507 的 TLS 1.2 回退连接根本没有到达服务器。

**历史上的门禁在这台主机上报告了 7/7，而这些通过经不起审视。** `tools/run_fix4_https_e2e.py` 靠对日志做子串匹配来判定它最初的几项检查，而这些日志什么也证明不了：

```python
results.append(("1 TLS handshake (kernel connected)", "Connecting" in kout and "(TLS)" in kout))
results.append(("2 TLS1.2 + 0x0067 negotiated", not re.search(...) in slog ...))
```

- 检查 1 只要求客户机输出中出现 `Connecting` 和 `(TLS)` 这两个词。客户机在尝试握手*之前*就打印 `Connecting to 10.0.2.2:8443/hello.txt (TLS)`，所以即使下一行就是 `TLS failed (code 1)`，这项检查也会通过。
- 检查 2 匹配的是**服务器启动横幅**中的密码套件（`[srv] listening on 127.0.0.1:8443 (TLS1.2, DHE-RSA-AES128-SHA256)`），该横幅在任何客户端连接之前就已打印。只要服务器能够启动，它就永远不会失败。
- 检查 4 的预期字符串是 `"body=24"`，这也是该检查自身*名称*的字面文本（`"4 canonical body served (body=24)"`）；在报告里，名称与证据字符串无法区分。

在这台主机上，那次运行的真实内核日志是 `build/fix4-g8/https_kernel.log`：

```
Connecting to 10.0.2.2:8443/hello.txt (TLS)
TLS failed (code 1)
ush> cat /wget_https.html
cat: cannot open /wget_https.html
```

**报告决定。** 依据 §4.10（「不得把未验证项伪装为已通过」）和工作包的「真实第一，拒绝造假」纪律，WP-11a 将 HTTPS 记为**未通过**，并在上文记录了误报机制，以免有人把旧的 7/7 重新当作证据。*确实*成立的网卡侧结论是：明文 HTTP、ARP、DHCP、DNS、ICMP 以及 SSH 客户端方向都能在 Intel 数据路径上完成，所以驱动并不是受怀疑的组件。

**未触发：**🛑 熔断器。熔断器只留给已确认的、会阻塞某项任务的第三方/环境缺陷；这里的故障是在第一方 TLS 代码中确定性地复现出来的，所以没有什么需要从中跳出——这是一份缺陷报告，而不是被阻塞的测试。

**给 WP-10/TLS 负责人的后续事项。** 抓取客户机 ClientHello 的第一个 flight（`-object filter-dump`），与 `net_tls13_do_handshake()` 认为自己写出的内容比对；服务器以 `UNEXPECTED_EOF_WHILE_READING` 关闭连接，意味着客户机挂断了，所以在动记录层之前，先看客户机自己的错误路径（`TLS_ERR_*`，紧挨着 `net_close` 之前）。

---

## WP-11a-P2-14-rtc-as-drain-clock-truncated-transfers-Closed（WP-11a，本次包内自伤后回退）：CMOS RTC 不能作吞吐排空循环的进度时钟——用它会悄然截断健康传输

> **问题台账：** `WP-11a-P2-14-rtc-as-drain-clock-truncated-transfers-Closed` | 旧编号：KI-WP11A-14 | 等级：P2 | 状态：已关闭 | 依据：自引入，随后以回退解决

**状态：已通过回退解决。之所以记录在案，是因为错误的中间状态曾被实机测量过，也因为同样的错误很容易重犯。**

**发生了什么。** 本工作包的第一次 4 x 16 MiB `nic_thru` 运行一直挂起，直到 1800 s 的命令时限耗尽，输出为**零** —— 连 `STALL` 行都没有。排空循环唯一的停滞上界是：

```c
u64 stall_start = core_timer_ticks();
...
else if (core_timer_ticks() - stall_start > 300ull * (u64)OC_TIMER_HZ)
```

而 `net_recv()` 在其短暂等待窗口内找不到数据时总是返回 `-1`（“尚无数据”），因此 `live` 从未到达 0，tick 差值也从未增长到足以触发它的程度。

**错误所在。** 基于 tick 计数器由 IRQ 驱动这一推断（`net_recv()` 上方的 K-09 注释恰好记录了这一风险），该上界被替换为 CMOS RTC（`core_rtc_unix_now()`），理由是 RTC 墙钟时间总是前进的。但在这个客户机中它并非如此。连续三次实机运行记录到的空闲时长为**`0 s`、`1 s` 和 `1 s`**，并在**大约一秒的真实时间**内触发了 300 s 的上界，把在恰好 **每条流 182,880 字节** 处仍然完全健康的传输截断了（1 流和 4 流运行中的数值相同，这正是硬性上界而非网络故障的表现）。

接下来尝试了迭代次数上限，它同样是错的：在 TCG 下，找不到数据的 `net_recv()` 几乎立即返回，而 tick 计数器是冻结的，因此 1,000,000 次空转耗时**不到一秒的墙钟时间**，并以同样的方式截断了传输。**迭代次数不是时间上界。**

**奏效的修复。** 原来的 `core_timer_ticks()` 上界被原样恢复。有了它，参考形态即可完成：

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

这里的 `rtc_sec=144` 与存档的 142 s 参考运行相符（0.444 对 0.450 MiB/s），因此 RTC **确实**是用于测量已完成区间的有效时钟（CLOCK） —— 它只是**不是**轮询循环内部的有效进度信号（PROGRESS），因为在轮询循环中，对它采样的区间只有一秒的一小部分，并且不保证寄存器读取值已经前进。

**代码中记录的教训**：恢复后的代码块带有一条注释，其中点名了 RTC 尝试及其被回退的原因，以免下一个人把这个上界“改进”成同样的陷阱。真正重要的区别 —— **RTC 用于区间测量，不依赖 tick/迭代的进度检测必须使用每次遍历都可证明会前进的源** —— 在那里有明确的说明。

### WP-10_WP-11a-P1-13-https-tls-handshake-fails-false-positive-gate-Fixed 更新（WP-11a，同一会话）：三个假阳性检查已打补丁，诚实的结果是 2/8——而非 7/7

> **问题台账：** `WP-10_WP-11a-P1-13-https-tls-handshake-fails-false-positive-gate-Fixed` | 旧编号：KI-WP11A-13 | 等级：P1 | 状态：已修复 | 依据：TLS 客户端最后一次改动在 WP-10；在 WP-11a 发现并修复，最终 8/8 PASS

上面的原始条目报告称，`tools/run_fix4_https_e2e.py` 依据无法区分成功与失败的证据报告了 `PASS 1` 和 `PASS 2`。所有三个有缺陷的断言现在都已在 `tools/run_fix4_https_e2e.py` 中重写，每个断言都要求其证据仅在它所声称的事情发生**之后**才存在：

| 检查项 | 旧断言（不可证伪） | 新断言（仅在成功之后） |
|---|---|---|
| 1 | 客户机输出包含 `Connecting` **且**包含 `(TLS)` —— 两者都在尝试握手之前打印 | 服务器日志包含 `[srv] TCP accepted from`（在 accept 时记录） |
| 2 | 服务器日志匹配 `TLS1.2\|DHE-RSA-AES128-SHA256` —— 位于 `https_test_server.py:71` 的**启动横幅**，在任何客户端连接之前打印 | 服务器日志包含 `[srv] TLS handshake OK`（仅在 `do_handshake()` 返回之后，`:118`）**且**协商到 `TLSv1.2` **且**客户机没有打印 `TLS failed` |
| 4 | 服务器日志包含 `body=24` —— 与检查项自身的标签无法区分 | 规范的正文标记 `hello-from-opencube-tls` 在服务器日志和客户机输出**两者**中均存在 |

在当前构建上重新运行（`evidence/wp-11a-intel-wired-nic/proto-https-real-2of8-*.log.txt`）：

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

这一次 `PASS 1` 是真实的：服务器确实接受了一个套接字（`[srv] TCP accepted from ('127.0.0.1', 57662)`），因此客户机的 TCP 路径到达了主机。TCP accept 之后的一切都失败了，并且两份日志对原因的说法一致：

```
guest : Connecting to 10.0.2.2:8443/hello.txt (TLS)
guest : TLS failed (code 1)
server: first connection closed in handshake (SSLEOFError: [SSL:
        UNEXPECTED_EOF_WHILE_READING]) - awaiting the fallback
server: TIMEOUT waiting for kernel connection
```

**因此 HTTPS 仍然未通过 —— 现在它是用一个健全的测试框架测得的，而不是被这样的框架所掩盖。** 缺陷出在 TLS 1.2 握手（`code 1`）上，这属于 WP-10 / `ocos/services/net/src/svc_net_tls.c` 的范围；本工作包没有修改**任何** TLS 源码（就内核源码而言，`git diff --name-only | grep -cE "tls"` = 0）。在此将其记录为继承的阻塞项，而不是 WP-11a 回归，并且在收尾报告的任何地方都**没有**声称它通过。

测试框架的这项修正是有独立意义的：由此脚本产生的任何早先的“HTTPS 7/7”说法都必须视为不健全的。

## WP-11a-P1-15-sshd-second-banner-on-live-session-Fixed（WP-11a，真实内核缺陷，已发现并修复）：新入站的 sshd 用第二条 SSH 横幅向活动会话自己的连接打招呼，所有客户端都以“Invalid packet blocking”中止

> **问题台账：** `WP-11a-P1-15-sshd-second-banner-on-live-session-Fixed` | 旧编号：KI-WP11A-15 | 等级：P1 | 状态：已修复 | 依据：真实的内核缺陷，发现并修复

### 症状

`tools/ssh_g11a_e2e.py` 的服务器方向检查以最糟糕的方式表现出不稳定：一个 ISO 通过了全部三项检查（`sshd-listen`、`sshd-exec`、`sshd-capture-log`），而几分钟之后，同一个 ISO 在横幅阶段失败，报出

```
paramiko.ssh_exception.SSHException: Invalid packet blocking
```

重复运行可以确定性地复现该失败，这就排除了“TCG 很慢”和“测试框架存在竞态”。

### 根因（由抓包证明，而非推断）

对一次失败运行的 `filter-dump` 显示，客户机以连续的序号发送了两个横幅报文段，并且是**在客户端正在使用的那一条连接上**：

```
+6.046  guest->host seq=...583 len=31  "SSH-2.0-Open..."
+6.048  guest->host seq=...614 len=31  "SSH-2.0-Open..."
```

已经消费了一行协议版本行的客户端，会在本应出现二进制 KEXINIT 数据包的位置读到第二行。paramiko 的分帧检查于是失败并中止。

第二个横幅来自 `net_sshd_probe_extra_connection()`，即“一次只允许一个会话”的特性：它在会话仍然存活时重新进入了 `net_accept()`，而 `net_accept()` 按 `(local_port, sock_fd < 0, ESTABLISHED)` 匹配对端。探测可能被交付一个**指向该会话自身 TCP 连接的第二个描述符**，随后向它发送 `SSHD_BANNER`，接着发送一个 `DISCONNECT` —— 从而破坏了存活会话的字节流。

### 修复

1. `net_sshd_probe_extra_connection()` 现在接收会话的套接字，并使用新的 `net_socket_same_conn(fd_a, fd_b)` 访问器（已添加到 `svc_net_core.c` / `svc_net_core.h`）将其与 `net_accept()` 的返回值进行比较。相同的连接 => 关闭多余的描述符，并完全不干预对端。
2. 真正不同的对端仍然会像以前一样被拒绝（横幅 + `DISCONNECT` + 关闭），因此安全行为得以保留。
3. `g_sshd_session_active` 现在跟踪会话槽是否被占用，并把使该 bug 成为可能的不变式记录了下来。

### 验证

在重新构建的 ISO 上运行 `tools/ssh_g11a_e2e.py`：**5/5 全部通过**（`ssh-auth`、`ssh-exec`、`sshd-listen`、`sshd-exec`、`sshd-capture-log`）。串口跟踪记录显示 exec 完成，并且会话干净地关闭。

### 为什么这很难抓到，且不得回归

重复的横幅在串口日志中不可见（它是应用层消息在 TCP 层面的重复），在一次通过的运行中也不可见。**今后对 `net_accept()` 的对端匹配规则或 sshd 的额外连接探测的任何修改，都必须保留这一身份检查。** 使用 `-object filter-dump` 复现，并统计每条连接上的 `SSH-2.0-` 报文段数量：恰好一个才是合法的。

## WP-11a-P3-16-https-7of7-was-a-false-positive-Closed（WP-11a，历史假阳性，现已撤回）：早先的“HTTPS 7/7”说法不成立，记为假阳性而非历史

> **问题台账：** `WP-11a-P3-16-https-7of7-was-a-false-positive-Closed` | 旧编号：KI-WP11A-16 | 等级：P3 | 状态：已关闭 | 依据：历史误报，已撤回；保留作为机理的记录

早先 WP-11a 材料中出现的“HTTPS 7/7”这一数字是由 `tools/run_fix4_https_e2e.py` 产生的，而该脚本的**三个原始断言不可能失败**：每一个都由启动噪声或由测试自身注入的子串所满足，因此这些检查无法报告失败。一个不会变红的门禁就不是门禁。

在此明确记录这一点，是为了让后来的读者不会把它误认为回归（“以前是 7/7，现在是 8/8”）。诚实的先后顺序是：

- 声称的 7/7 => **假阳性，已撤回**（本条目）；
- 断言被重写为可证伪之后的真实 HTTPS 结果：**8/8 PASS**，已动态验证。

重写后的测试框架本身也经过了双向验证：它在正常工作的构建上报告 PASS，在故意弄坏的构建上报告 FAIL。今后对这些断言的任何修改都必须保持这一性质。

## WP-11a-P1-17-sync-serial-logging-on-ssh-path-Fixed（WP-11a，真实内核缺陷，已发现并修复）：SSH 关键路径上的同步串口日志给一次握手增加了约 426 s

> **问题台账：** `WP-11a-P1-17-sync-serial-logging-on-ssh-path-Fixed` | 旧编号：KI-WP11A-17 | 等级：P1 | 状态：已修复 | 依据：真实的内核缺陷，发现并修复（426 s 降到 29,180 tick）

### 症状

入站的 sshd 会话在 NEWKEYS 之后停滞：客户机看起来几分钟内什么都没做，paramiko 客户端在 `auth_timeout` 处放弃。

### 根因（由带节拍时间戳的追踪证明）

`screen_console_puts()` 同步驱动模拟的 16550 UART；在 QEMU TCG 下，一行 `[sshd] ...` 大约耗费 **1000 个定时器 tick**。修复前的跟踪记录显示

```
@29045   recv_enc OK: type=5 plen=16
@456005  SEND pkt: ... total_unenc=32
```

即在接收到 SERVICE_REQUEST 与发出 SERVICE_ACCEPT 之间相隔 **426,960 个 tick（约 426 s）**，而 pcap 显示应答在请求发出 420.3 s 之后才离开 —— 这恰好等于客户端的 `auth_timeout`。停滞位于两次 `net_sshd_log_hex()` 调用（`SERVICE_REQUEST payload:` 和 `SERVICE_ACCEPT payload:`）内部，因为该辅助函数直接调用 `screen_console_puts`，绕过了此前仅为 KEX 阶段添加的日志延迟。

### 修复

1. 对**整个会话**而不只是 KEX 延迟 sshd 串口日志：日志条目被追加到一个 4096 字节的环（`g_sshd_logring`、`g_sshd_log_defer`）中，并在会话结束时沿每一条退出路径一次性刷出。
2. `net_sshd_log_hex()` 现在通过 `net_sshd_log()` 进行格式化；它**绝不能**再直接调用 `screen_console_puts`。
3. 通道循环把 exec 之后的接收超时当作正常的对端关闭处理（`return 0`，并记录日志），而不是报告失败。

### 验证

同一次握手从约 456,000 个 tick 降至**约 29,180 个 tick（约 3 s）**，并且 `exec_command("uname")` 返回了 `Open Cube OS`。

### 不要撤销这一修复

这个停滞看上去完全像是“TCG 只是很慢”这样的环境方面的借口，并且有一段时间也被如此接受。它是一个真实存在的、位于关键路径上的日志记录缺陷。**今后在 sshd 会话路径内新增的任何日志记录都必须经过 `net_sshd_log()`**，以使延迟机制仍然适用。

### WP-11a-P1-18-ssh-receive-idle-timeout-8s-Fixed（WP-11a，真实内核缺陷，已发现并修复）：SSH 接收空闲超时为 8 s，会中止慢但健康的对端

> **问题台账：** `WP-11a-P1-18-ssh-receive-idle-timeout-8s-Fixed` | 旧编号：KI-WP11A-18 | 等级：P1 | 状态：已修复 | 依据：真实的内核缺陷，发现并修复（SSH_RECV_IDLE_TICKS = 1500）

**现象。** `g11a` 门禁的服务器方向检查 3–5 失败，paramiko 报告 `Error reading SSH protocol banner[Errno 104] Connection reset by peer`，而客户机的 `sshd` 显然是健康的（它已打印 `host key: per-installation`、`listening on port 22`，并接受了连接）。

**根因。** 两个相互独立的原因，都是真实存在的，也都已修复：

1. **内核。** `svc_net_ssh.c` 中的每一个阻塞读都使用裸字面量 `800` 个 tick 作为其字节间空闲预算。在 `OC_TIMER_HZ=100` 的情况下，这相当于 8 s 的墙钟时间 —— 对于局域网对端没有问题，但对于仿真主机上 NEWKEYS 之后的第一个应答来说**并非如此**：对端必须进行 RSA 解密、验证 MAC，并在一个新密钥下重新加密，仅这一步在 TCG 下测得就超过 8 s。因此客户端中止了一个仅仅是很慢的会话，并报告 `[ssh] failed to receive CHANNEL_OPEN_CONFIRMATION`。这正是本工作包绝不能交付的假阴性类别。全部七处字面量现在都是 `SSH_RECV_IDLE_TICKS = 1500`（15 s）。
   *该预算是一个空闲计时器*：每收到一个字节它都会被重置，因此一个什么也不传送的对端仍然会在同样数量的 tick 之后因毫无进展而放弃。调大它不能掩盖挂起。

2. **测试框架（而非内核）。** `sc("sshd 22 oc oc", 60)` 在一个过时的 `ush>` 提示符上返回，而此时客户机仍在 `screen_console_puts()` 中，逐字符地向模拟 UART 输出 `[sshd] listening on port 22 ...`（仅那一行同步输出就约需 1000 个 tick）。主机在 `net_accept()` 变得可访问之前约 14 s 就已拨号；QEMU 用 RST 回应了排队中的 SYN，于是三项检查都对着一个从未有机会读取客户端横幅的服务器而失败。门禁现在为启动分配了合理的时限（`420 s`），在拨号之前等待串口线路真正空闲，并重试连接。通过的断言没有改变 —— 重试循环并不是降低了标准。

**已验证。** 在重新构建的 ISO 上，`tools/ssh_g11a_e2e.py` → `[g11a] ALL PASS`（5/5：`ssh-auth`、`ssh-exec`、`sshd-listen`、`sshd-exec`、`sshd-capture-log`），**客户机方向和服务器方向**均通过。证据：`evidence/wp-11a-intel-wired-nic/ssh-g11a-e2e-ALLPASS.log.txt`。

**对评审者的诊断价值。** 决定性的手段是一个最小复现，它与失败的门禁恰好只在一个变量上不同 —— `sshd` 的启动时限。取 120 s 时：握手 6.3 s，`uname` → `Open Cube OS`。取门禁的 60 s 时：在横幅处收到 RST。单一受控的差异把“不稳定”变成了“由特定原因造成”。

### WP-11a-P2-19-gate-pass-predicate-fires-early-Fixed（WP-11a，门的自检）：一个在其所指对象尚不存在时就触发的 PASS 判定

> **问题台账：** `WP-11a-P2-19-gate-pass-predicate-fires-early-Fixed` | 旧编号：KI-WP11A-19 | 等级：P2 | 状态：已修复 | 依据：检查与串口空闲屏障配对

`sshd-listen` 最初在串口流中*出现*字符串 `listening on port 22` 时即判定通过。由于这一行是由仍在进行中的同一次同步 UART 写操作输出的，因此该断言可能在监听套接字尚不可访问时就已经为真 —— 它可能在一个什么也接受不了的服务器上通过（上面提到的立即 RST 证明了这一点：`sshd-listen` 为 PASS，而客户端得到的是 `Connection reset by peer`）。现在该检查与一个串口空闲屏障配对，因此只有当 UART 线路空闲且 `net_accept()` 真正处于轮询中时才能通过。这与已撤回的 HTTPS 7/7（KI-WP11A-16）所记录的假绿机制相同：*务必追问一个断言是否可能因错误的原因而为真。*

### WP-11b_WP-11a-P0-20-fork-gp-in-address-space-copy-Fixed（WP-11a，观察到一次真实的一次性内核 #GP；不可复现，不在本次包改动的代码内）：两台 QEMU 客户机并发运行时，fork() 在 copy_user_address_space() 内崩溃过一次

> **问题台账：** `WP-11b_WP-11a-P0-20-fork-gp-in-address-space-copy-Fixed` | 旧编号：KI-WP11A-20 | 等级：P0 | 状态：已修复 | 依据：WP-11a 的一次性 #GP；该故障类已在 WP-11b-fix1 定位根因并消除（KI-WP11B-11）

**所见现象。** 在最终树上进行*首次* HTTPS 回归尝试时，`insecure=False` 启动（默认策略的 REFUSES 轮）遭遇了 `#GP`（发生在 `wget https://...` 上）并 panic，同时在刷新报告时出现嵌套 panic：

```
*** EXCEPTION 13: #GP General Protection ***  rip=0x000000000010C4A0
*** KERNEL PANIC: ring-0 exception 13 (#GP General Protection) ***
  task  : tid=3 name=ush user-pid=1
  rdi=0000000000A81000 rsi=0006669066C3F000 rdx=0000000000001000
  rax=0000000000000000  (faulting instruction is the memcpy in the trace)
```

对照 `build/opencube.elf` 做符号化后：

| 地址 | 符号 |
|---|---|
| `0x10C4A0` | `memcpy`（出错帧） |
| `0x112ED6` | `copy_user_address_space` |
| `0x1C2E36` | `sys_fork` |
| `0x112804` | `core_syscall_dispatch` |
| `0x22B367` | `arch_isr_common` |
| `0x126E4B` | `crashlog_flush`（嵌套 panic） |

`rsi = 0x0006669066C3F000` 不是一个物理地址（远在 3 GiB 的 `PMM_MAX_PAGES` 窗口之外，而且无论如何都谈不上 4096 对齐），也就是说 `src_phys = pte & 0x000FFFFFFFFFF000` 是从一个本不应被复制的表项推导出来的。

**为什么这不能归因于本包。** `git diff
1a9e695e..HEAD --stat` 只触及 `ocos/services/net/src/svc_net_ssh.c`（一个接收*超时*常量），外加测试脚本和网站数据。没有任何内核内存管理文件被改动；`copy_user_address_space()` 与上一个 Release 逐字节相同。所以这个潜在隐患早于 WP-11a。

**这个潜在隐患在树中已有记载。** `ocos/kernel/core_mm_pmm.c:179-197` 警告说，`copy_user_address_space()` 经由恒等映射向/从*裸物理*帧做 `memcpy`，并且落在被重映射的 `0x400000-0x600000` 用户窗口中的帧会解析为垃圾数据或者触发异常。该文件预留了这个窗口以保持恒等假设成立，并指出同一假设此前曾被 WP-10a 的早期分配确定性地打破过。上面这次异常正是该失效模式出现了一次。

**复现尝试（全部干净，没有 #GP）：**

| 尝试 | 结果 |
|---|---|
| 在最终 ISO 上单独运行 `wget`（`insecure=False`） | `TLS failed (code 1)`，无异常 |
| 在最终 ISO 上做完整、干净的 HTTPS 回归（串行，无重叠） | **8/8 PASS**，`refused` 路径干净 |
| 同一 ISO，`insecure=True` 启动 | `Saved 24 bytes`，无异常 |

失败情形中起区分作用的条件是**两个 QEMU 客户机同时在运行**（在 HTTPS 回归开始的 12:53，SSH 门禁仍挂在串行线上）。两台客户机都是 512 MiB，而主机尚有 ~2.9 GiB 空闲，所以这不是主机 OOM；这与既有恒等映射假设中对客户机侧分配顺序的敏感性相符，而不是与某条确定性代码路径相符。

**如实处置。** 此处并未修复——修改 `copy_user_address_space()`/PMM 预留属于内核内存方面的工作，超出本工作包的范围，而对分配器做一次投机性的改动，恰恰就是那条注释所描述的、曾引发 WP-10a 回归的那种未经审查的改动。之所以记录下来，是因为实际观察到的 panic 绝不能被悄悄丢弃（§三），并且它被标记为 NOT REPRODUCIBLE，以免有人把它误当成 WP-11a 回归。建议的后续工作：在负责 MM 的那个 WP 中，让 `copy_user_address_space()` 通过有保证的恒等别名来访问帧（或者逐帧断言 `phys < 0x400000 || phys >= 0x600000`），并在并发客户机负载下重跑 fork 作为复现手段。

诊断期间顺带修复的（真实的测试框架缺陷）：`boot_guest()` 调用了 `child.kill()` 却没有 `child.wait()`，使 QEMU 客户机变成僵尸进程。这使得崩溃的那次启动*看起来*像测试框架挂起——运行器一直阻塞着，而 `ps` 显示 `<defunct>`——失败也从未被报告为失败。现在它会等待了，所以崩溃的客户机会正常地暴露出来。

---

### WP-11b-P1-01-l0-i18n-table-not-regenerated-Fixed（WP-11b，本次发现并修复，既有构建缺陷）：`make all` 从不重新生成 L0 i18n 表，新键以裸键名发布

> **问题台账：** `WP-11b-P1-01-l0-i18n-table-not-regenerated-Fixed` | 旧编号：KI-WP11B-01 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b 发现并修复

**现象。** 对 WP-11b 代码树做一次干净构建时，新的状态标签被打印成了它们的键（`rtl8139: pci=00:03.0net_rtl8139_rtl_ioc000...`），尽管每个键都存在于 `etc/i18n/l0/{en,zh}.json` 中。

**根因。** `L0_I18N_GEN` 的赋值位于把它列为先决条件的 `$(KERNEL)` 规则*下方*。GNU make 在读取规则的时候就展开规则的先决条件，所以这个依赖是空字符串：从来没有任何东西请求过这张生成的表，已提交的 `ocos/kernel/core_lib_i18n_data.c` 就悄无声息地过时了。它背后还藏着第二个顺序隐患：即使该规则在链接时触发，目标文件也已经从过时的 `.c` 编译完了。

**修复。** 该变量定义在内核规则之前，并保存 `OC_ROOT` 绝对路径——与目标文件规则所依赖的是同一个文件名——因此生成器在 `core_lib_i18n_data.o` 编译之前运行。

**验证。** 增量构建和干净构建都会打印 `gen_l0_i18n: ...`；RTL8139 状态行输出为已翻译（`evidence/wp-11b-realtek-wired-nic/four-component-all.log.txt`、`.../proto-*.log.txt`）。

### WP-11b-P1-02-pci-irq-line-and-pin-swapped-Fixed（WP-11b，本次发现并修复，既有总线缺陷）：PCI 层把 Interrupt PIN 存进 `irq_line`，把 Min_Gnt 存进 `irq_pin`

> **问题台账：** `WP-11b-P1-02-pci-irq-line-and-pin-swapped-Fixed` | 旧编号：KI-WP11B-02 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b 发现并修复

**现象。** 经新的 `bus_pci_irq_alloc_intx()` 绑定的 RTL8139 处理函数报告 `irq=intx line=1`，并且从未运行过（在真实的 ARP 和 ping 流量之后 `rx_irq=0`）。

**根因。** `bus_pci_core.c` 读取 0x3C 处的 dword，把 `(irq >> 8) & 0xFF` 当作中断线，把 `(irq >> 16) & 0xFF` 当作中断引脚。0x3C 是 Interrupt Line，0x3D 是 Interrupt Pin，0x3E 是 Min_Gnt（PCI Local Bus Spec 3.0，type-0 头部）。因此设备树一直把引脚号当作 IRQ 资源发布，INTx 路径把处理函数绑定到 "line 1..4"（= INTA..INTD）上，而那里什么都不会触发。

**修复。** `irq_line = irq & 0xFF`（0x3C），`irq_pin = (irq >> 8) & 0xFF`（0x3D）。

**验证。** `rtl8139` 现在报告 `irq=intx line=11`，`rx_irq` 随接收到的帧增长（ARP 测试之后为 2，一次 4 个应答的 ping 之后为 6）。

### WP-11b-P1-03-rtl8139-64k-rx-ring-not-selected-Fixed（WP-11b，本次发现并修复，既有驱动缺陷）：RTL8139 驱动从未选中 64 KiB 接收环

> **问题台账：** `WP-11b-P1-03-rtl8139-64k-rx-ring-not-selected-Fixed` | 旧编号：KI-WP11B-03 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b 发现并修复

**现象。** 经 RTL8139 型号的大流量 TCP 停滞：`nic_thru` 收到 8640 字节后 300 s 内再无任何数据，而 ARP、ping 和一个 4 KiB 的 HTTP 页面都正常。

**根因。** WP-10b 的驱动分配了 64 KiB + 16 的环，并用 64 KiB 的算术推进 CAPR，但写 `RCR` 时没有带 RBLEN1,0 位（12-11）。这些位停留在上电值 `00` = 8 KiB + 16（RTL8139C(L) Datasheet Rev 1.6，第 6.8 节，正文第 1015-1019 行），于是芯片在 8 KiB 处回绕，而驱动一直读到 64 KiB。过了最初的 8 KiB 之后，读游标不再与写指针匹配：随后是一次 "bad header" 软复位，传输中的帧丢失，TCP 等待重传。

**修复。** `RCR` 现在带有 `RBLEN = 11`（64 KiB + 16）；WRAP 位保持为 0（"invalid when Rx buffer is selected to 64K bytes"）。

**验证。** `nic_thru 10.0.2.2 8901 1 1`：7 s 内 `rx=1048576 ... corrupt=0 PASS`；64 MiB 和 4x16 MiB 形态在 WP-11b 证据目录中。

### WP-11b-P1-04-rtl8139-rx-length-includes-crc-Fixed（WP-11b，本次发现并修复，既有缺陷）：RTL8139 接收长度把四个 CRC 字节算了进去

> **问题台账：** `WP-11b-P1-04-rtl8139-rx-length-includes-crc-Fixed` | 旧编号：KI-WP11B-04 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b 发现并修复

**问题所在。** 数据包头的长度把 CRC 也算了进去（数据手册 6.1 节的 RUNT 定义写作 "media header + data + CRC"；Linux 8139too.c 第 1971-1975 行减去 4，"Omit the four octet CRC from the length"）。驱动把原始长度交给了协议栈：短帧带着四个 FCS 字节，而 1514 字节的帧被截断到调用者的缓冲区。

**修复。** 向上交出的帧长度为 `plen - 4`（短于 4 的头部被当作坏头部）；仍长于调用者缓冲区的帧会被消费并计为丢弃，绝不截断后交出。

### WP-11b-P0-05-second-ifconfig-hw-triple-fault-Fixed（WP-11b，本次发现并修复，自引入）：第二次 `ifconfig hw <mac>` 使内核三重故障

> **问题台账：** `WP-11b-P0-05-second-ifconfig-hw-triple-fault-Fixed` | 旧编号：KI-WP11B-05 | 等级：P0 | 状态：已修复 | 依据：在 WP-11b 发现并修复（自引入）

**现象。** `ifconfig hw 02:11:22:33:44:55` 可以工作；同一次启动中第二次 `ifconfig hw` 会杀死客户机且没有串口输出（`[runner] EOF`）。QEMU 的 `-d int,cpu_reset` 日志显示了这条链：先是 `strcat` 内部发生在内核栈顶部的写页错误，然后是递归的取指错误，然后是 `Triple fault`。

**根因。** 新代码对一个未初始化的栈缓冲区调用 `format_mac(g_mac, macstr)`。`format_mac()` 用 `strcat()` 追加，所以它把地址拼接到了栈上的垃圾数据之后；随后 `strcat(hwbuf, macstr)` 一直复制，直到越出栈。第一次调用之所以挺过来，只是因为它的垃圾数据恰好较早地含有一个零。

**修复。** 在调用之前 `macstr[0] = 0;`，正如原有的状态路径已经在做的那样。已用同一次启动中连续四次站点地址写入、并在其间穿插 family 测试进行了验证。

**不要重蹈覆辙。** `svc_net_core.c` 中的每个 `format_*()` 辅助函数都是追加式的；不预先清零目标缓冲区的调用者是一个潜在的内核栈溢出。

### WP-11b-P2-06-msi-multiqueue-rss-realtek-real-hw-RealHW-Pending（WP-11b：真机待验 -> WP-11b-fix1：正式的环境限制记录；仍为真机待验且未通过）：MSI/MSI-X、四个 RX 队列 + RSS 以及 RTL8169/8168/8125/8126/810x 各代

> **问题台账：** `WP-11b-P2-06-msi-multiqueue-rss-realtek-real-hw-RealHW-Pending` | 旧编号：KI-WP11B-06 | 等级：P2 | 状态：真机待验 | 依据：WP-11b-fix1 的正式环境限制记录；仍为真机待验、未通过

QEMU 没有 RTL8169/8168/8125/8126/810x 的模型。驱动（`drv_net_rtl8169.c`）只对照 Realtek 数据手册（A 级）和 Linux / 厂商参考源码（B 级）做了审阅，并且在报告它的每一处都标为 **真机待验**。具体在芯片上未经验证的有：

1. MSI-X（表项 0）/ MSI 投递，以及 RTL8169..8168B 的 INTx 回退（INTx 路径本身已在 RTL8139 上验证）。
2. RTL8168H、8125B/BP/D 和 8126A 上的四个 RX 队列 + RSS，包括回读门禁（RSS 控制寄存器 + 队列数寄存器）。
3. RTL8125BP / RTL8125D：没有 A 级手册，也没有主线支持——寄存器布局是从 8125B 外推的（仅有厂商头文件）。
4. 带四个 RX 队列的 RTL8125：每队列的 `ISR1..3/IMR1..3` 都只由一个向量馈送。厂商的多向量路径（20-31 个向量、新的 TX 描述符格式、TCAM、MCU 补丁）**未实现**。
5. RTL8126A 的 5000M 链路位（只有一个来源：厂商头文件）。
6. PHY 调优表、PHY-MCU 固件补丁、8411B 的 OCP 修复和 EEE 均**未移植**（GPL 数据，在此无法验证）；ASPM 和时钟请求是有意保持关闭的。
7. 该家族的帧卸载（KI-WP11B-07）：两代 TX 描述符、接收去标签和接收校验和判定。

**记录（WP-11b-fix1，规范 4.7）。** 对每一项都在不同路径上做了三次尝试；每条理由都是模拟器的逐字回答，保存在 `evidence/wp-11b-fix1/env-limit/` 下。每项之后附有源码合规证明。**每一项仍是 真机待验；没有一项报为通过。**

*A. MSI / MSI-X 投递*

| 路径 | 尝试了什么 | 逐字结果 |
|---|---|---|
| 1 - 换设备参数 | `qemu-system-x86_64 -L <qemu> -L <seabios> -device rtl8169,netdev=n1`（然后是 `rtl8168`、`rtl8125`、`rtl8126`、`rtl810x`） | `qemu-system-x86_64: -device rtl8169,netdev=n1: 'rtl8169' is not a valid device model name`、`exit=1`——其余四个名字同样；`-device help` 只列出一个 Realtek 模型，`name "rtl8139", bus PCI`（`qemu-device-probe.txt`） |
| 2 - 现有的唯一 Realtek 模型 | 在 `-device rtl8139` 上启动 ISO，读取驱动的中断状态 | `rtl8139: irq=intx line=11`、`queues rx=1 tx=1 msix_vectors=0 rss=off`、`hw limits: 1 tx ring, 1 rx ring, no MSI/MSI-X, no RSS`——芯片没有 MSI 能力，所以用它是进不了驱动的 MSI/MSI-X 分支的（`rtl8139-model-lines.txt`） |
| 3 - 换总线配置 | 带一个通用设备的 PCIe 机型：`OC_EXTRA_QEMU_ARGS="-M q35 -device pci-testdev"`，然后是 `lspci`、`rtl8168`、`rtl8125`、`rtl8126`、`rtl810x` | 在发行构建 642 上 shell 能起来（`System  : QEMU Standard PC (Q35 + ICH9, 2009)`），介质是 ICH9 AHCI CD `sda`（`block devices: 1 registered`），而这些命令每一条都回答 `ush: command not found`——在 Q35 上根本没有 L1 程序启动，尽管启动日志说 `L1 apps: 316 program(s) on disk at /l1apps........ OK`（KI-WP11B-19；上一个 Release 的表现相同）。在这条路径上关于设备绑定什么也观察不到：真机待验（`env-limit/q35-pci-testdev-boot.log.txt`）。 |

合规证明：`source-compliance-check.txt` 的 M01-M07 条款（所有锚点均已找到）——早期修订版在配置解锁后清除 Config2.MSIEnable，只使用 INTx [r8169:5139-5147；0x53 处的 Config2：RTL8169 DS 寄存器图；该位本身，"MSIEnable = (1 << 5), 8169 only"，是 B 级——r8169:420，数据手册正文没有 MSI 位]；8168C 及之后的版本允许每一种中断类型且恰好只有一个向量，并回退到 INTx [r8169:5149-5153, 4910]；对照 RTL8169 数据手册的中断章节核对了位于 0x3C / 0x3E 的 IntrMask / IntrStatus 以及每一个掩码位的位置（A 级）；对照厂商头文件核对了 8168H 和 8125 的每队列状态 / 掩码寄存器 [r8168 r8168.h:1315-1328, r8125 r8125.h:1464-1465]。

*B. 四个 RX 队列 + RSS*

| 路径 | 尝试了什么 | 逐字结果 |
|---|---|---|
| 1 - 换设备参数 | 五个家族名 | 同 A.1（`qemu-device-probe.txt`） |
| 2 - 现有的唯一 Realtek 模型 | `-device rtl8139` | `queues rx=1 tx=1 ... rss=off`——单队列芯片；没有多队列数据通路可跑（`rtl8139-model-lines.txt`） |
| 3 - 换测试方法 | QEMU 仅有的多队列 NIC 模型都是 Intel 的：`OC_NETDEV=igb`，然后是 `igb`、`igb_test` | 在发行构建 642 上 `lspci` 显示 `00:03.0 8086:10c9 ... MSI-X(10)`，`igb` 报 `queues rx=4 tx=4 msix_vectors=10 irq=msix vec=30` 和 `rss=on reta=128 keylen=40`，`igb_test` 通过了它的三项检查——通用的队列 / RSS / MSI-X 框架在 Intel 的模型上可运行；RTL8168H / 8125 的寄存器它碰不到：真机待验（`env-limit/igb-model-queues.log.txt`）。 |

合规证明：Q01-Q05 条款——芯片集合 [r8168 r8168_n.c "HwSuppNumRxQueues = 4", r8125 r8125_n.c, r8126 r8126_n.c]，经由 ERI 的 8168H 密钥 / 控制 / 队列数寄存器以及 0x90 处的表 [r8168 r8168.h]，0x4500-0x4800 处的 8125 寄存器 [r8125 r8125.h:1506-1509]，位于 8125 地址上的 8126 [r8126 r8126.h]，40 字节密钥。

*C. RTL8169/8168/8125/8126/810x 代际*

| 路径 | 尝试了什么 | 逐字结果 |
|---|---|---|
| 1 - 换设备参数 | 五个家族名 | 同 A.1（`qemu-device-probe.txt`） |
| 2 - PCI ID 不对的设备 | QEMU 没有 Realtek ID 的设备；接上了 `pci-testdev`（1b36:0005）看是否会有东西绑定 | 在发行构建 642 上 shell 能起来（`System  : QEMU Standard PC (Q35 + ICH9, 2009)`），介质是 ICH9 AHCI CD `sda`（`block devices: 1 registered`），而这些命令每一条都回答 `ush: command not found`——在 Q35 上根本没有 L1 程序启动，尽管启动日志说 `L1 apps: 316 program(s) on disk at /l1apps........ OK`（KI-WP11B-19；上一个 Release 的表现相同）。在这条路径上关于设备绑定什么也观察不到：真机待验（`env-limit/q35-pci-testdev-boot.log.txt`）。 |
| 3 - 换测试方法 | 以机械的源码核对代替启动（`fix1_compliance_check.py`：每一条款都必须在本树中并且在其参考中被找到，否则记为 MISSING 并以非零状态退出），外加 RTL8139 的 C+ 模式（模拟器能运行的最近亲属）——在它上面得到的结果不迁移到别的芯片 | 共 48 条条款，`MISSING anchors: 0`；XID 表包含全部 47 条活跃的主线条目，版本号与顺序都相同（`source-compliance-check.txt`） |

合规证明：G01-G05、K01-K22 和 K30-K38 条款（连同 M01-M07 和 Q01-Q05 共 48 条；在发行树 `26764375b` 上重跑，`MISSING anchors: 0`；芯片表、8126A 的 5000M 位、Rx 状态位、CR / TPPoll / TCR / RCR / RDSAR / RMS、两代 TX 描述符、C+CR 位、TAVA / PID / IPF / TCPF、MaxTxPacketSize 上界、"no LRO"、"no VID filter register"）。

**合规检查发现了什么，以及其修复。** XID 表中靠后的两行 RTL8168CP 相对主线条目表是互换的：XID 0x3c9 是 VER_23 = `rtl_hw_start_8168cp_2`，第二个 0x3c8（掩码 0x7c8）是 VER_24 = `rtl_hw_start_8168cp_3` [r8169:2299-2300, 3838-3839]。已在 WP-11b-fix1 中修复；它只在真机上才生效：真机待验。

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

在多队列路径行为异常的机器上的逃生口：`rtl8168_test mq off`（或四个家族测试命令中的任意一个）会在下一个轮询时刻把每一颗已启用的 C+ 芯片切到单队列；它同样是一条 B 级路径，之后必须读取状态行。

### WP-11b-P1-07-vlan-offload-tso-lro-realtek-RealHW-Pending（WP-11b：未实现 -> WP-11b-fix1：已实现——栈接口与 RTL8139 C+ 模式在 QEMU 上验证，RTL8169 家族依数据手册实现，真机待验）：Realtek 有线家族的 VLAN 标签处理、VID 过滤、TX 校验和卸载、TSO 与 LRO

> **问题台账：** `WP-11b-P1-07-vlan-offload-tso-lro-realtek-RealHW-Pending` | 旧编号：KI-WP11B-07 | 等级：P1 | 状态：真机待验 | 依据：在 WP-11b-fix1 实现；RTL8169 家族依据数据手册，真机待验

WP-11b-fix1 的补充规范把这一项称为"KI-WP11B-13"（该规范的第三节和 4.4 节）；在本文件中它一直是 KI-WP11B-07。

**自 WP-11b-fix1 起已有的内容。**

- 栈接口 `services/net/interface/svc_net_offload.h`（NAK 名 `svc_<net>_<offload>`；仅有声明，实现在 `services/net/src/svc_net_offload.c`）：能力位、逐帧的发送请求（`vlan_tag` / `vlan_tci`、`csum_ip` / `csum_l4`、`tso` / `mss`）、逐帧的接收报告（标签、校验和判定）、VID 过滤器和计数器。驱动通过 `driver_nic_ops_ext_t` 的五个可选钩子参与。设备不接手的部分，由栈在软件中补全（`svc_net_offload_sw_complete`、`svc_net_offload_vlan_insert` / `_extract`），所以线路上的帧在每一条路径上都是完整的。命令：`nic_offload`（status / on / off / tso-test / selftest）和 `nic_vlan`（tag / filter）。
- RTL8139（PCI 修订版 >= 0x20）：C+ 描述符数据通路——C+CR RxVLAN / RxChkSum，带 TAGC + VLAN_TAG 的 Tx 描述符，IPCS / TCPCS / UDPCS 以及 LGSEN + MSS。它只在被请求时才开启（`nic_offload on ...`）；非 Plus 路径仍是默认。这颗硅片里没有 VID 过滤寄存器：过滤由栈来完成（过滤器打开时，只接收表中的那些 VID）。
- RTL8169/8110、RTL8168/8111、RTL8125、RTL8126（`drv_net_rtl8169.c`）：两代描述符——按 RTL8169 数据手册（A 级）的 IPCS / UDPCS / TCPCS 和 LGSEN + MSS，以及按主线驱动中面向 8102E 和 8168C 及之后版本的 IPv4 / TCP / UDP 校验和与"giant send IPv4"（B 级）——逐描述符门控；每帧一个描述符，所以大发送帧受限于 MaxTxPacketSize（8064 B，从 8111E-VL 起为 4992 B）。接收去标签和接收校验和判定按 C+CR 回读所显示的样子报告。
- LRO：两个家族中没有任何一颗芯片在硅片内合并收到的分段（两份数据手册都没有列出它，两个参考驱动也都没有实现它），所以能力位没有被通告。

**在 QEMU 的 `rtl8139` 上做了动态验证**——这是唯一的 Realtek 模型，而且它模拟 C+ 模式（它报告修订版 0x20）。下面的数字来自在已发行代码上的那次运行（`evidence/wp-11b-fix1/ki13/offload-cplus/cplus.log.txt` 和 `cplus.pcap.txt`）。证据在 `evidence/wp-11b-fix1/ki13/offload-cplus/` 和 `evidence/wp-11b-fix1/ki13/vlan-two-guests/` 中：`nic_offload selftest` 3/3（标签插入/提取，软件 TCP 和 UDP 补全）；在所有卸载都打开的情况下，一次 DNS 查询和一次 1 MiB 的 TCP 传输，其每一帧都由设备计算了校验和（按驱动的计数器为 992 帧），对端收到的字节流完好无损；两个大发送帧（MSS 1460 / 8192 B 和 MSS 512 / 4096 B）以 6 + 8 个段离开设备，序号连续；抓包中该客户机的帧有 2002 个，`bad_ip=0 bad_l4=0`；四帧上带有 VID 100 的 VLAN 标签。两个客户机挂在 socket netdev 上（`fix1_vlan_two_vm.py`，13 个步骤 S0-S6）：无标签基线、硬件标签 + 硬件剥离、VID 过滤的丢弃与放行、带标签的回包被另一边丢弃和放行、软件标签 + 软件剥离且两块 NIC 都回到非 Plus 模式、标签关闭。

**无法模拟——是环境受限记录，而不是“通过”：**（a）RTL8169 家族的卸载：三次尝试以及 KI-WP11B-06 中的逐条款合规检查（`evidence/wp-11b-fix1/env-limit/source-compliance-check.txt` 的 K01-K22 条款；动态验证部分的 RTL8139 C+ 寄存器事实是同一文件的 K30-K38 条款），真机待验；（b）RTL8139 的接收校验和判定：QEMU 的模型不写 PID / IPF / TCPF 位，所以驱动对每一帧都报告 `checked=0`（记录中的 `rx(csum checked-bad/vlan)=0-0/...`），真机待验；（c）LRO：硅片内没有。

**在验证过程中发现并修复的问题。**（1）`nic_vlan filter add <vid>` 从参数行的错误字中取 VID，并且总是打印用法。（2）C+ 接收描述符的标签字在状态字显示描述符完成之前就被读取；QEMU 的模型先写状态字、紧接着写标签字，所以一次运行中有一个已被去标签的帧被报告为无标签并通过了 VID 过滤器（双客户机测试，S4，"one reply of four passed"）。现在只在看到 OWN 已清零之后才读取标签字。（3）软件 VLAN 标签插入覆盖了 EtherType，而不是把它移走。（4）软件补全在错误的偏移处查找 EtherType。

**所依赖的环境事实，而非缺陷：** QEMU 的用户态网络会丢弃带 802.1Q 标签的帧，所以打标签的客户机从主机得不到应答（双客户机 VLAN 测试改用 socket netdev）。连接的 SYN 在 `net_connect()` 等待 SYN-ACK 期间不会重传（原有行为，未改动；见 KI-WP11B-08）。

### WP-11b-P1-08-tcp-timer-poll-races-send-Fixed（WP-11b，本次发现并修复，既有 TCP 栈缺陷）：定时器中断的轮询与线程的 TCP 发送序列竞争

> **问题台账：** `WP-11b-P1-08-tcp-timer-poll-races-send-Fixed` | 旧编号：KI-WP11B-08 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b 发现并修复

**现象。** 在 RTL8139 4 流门禁上，第一条流有时每个 RTO（0.59 s）都重传同样的 8 个请求字节，`SND.NXT` 比它实际发送过的字节超前 8 个字节；对端对每一次都回一个重复 ACK，这条流慢到每个 RTO 一个报文段。第二种形态是 `net_connect` 在 SYN_SENT 状态超时，尽管对端已经应答了 SYN。QEMU 抓包显示该请求以同一序号在线路上出现了两次，相隔 1 ms，之后又出现在 `seq+8`（`evidence/wp-11b-realtek-wired-nic/tcp-stock-stack-wire-evidence.txt`，片段 1 和 3）。在保留下来的原版协议栈循环（4 流 x 4 MiB，客户机旁运行着主机 CPU 负载程序）中，5 次启动里有 3 次命中两种形态之一——第 2 和第 5 轮迭代停滞，第 4 轮迭代以 `DBG-CONNTMO` / `connect FAILED` 结束（`tcp-stock-stack-4x4mib-under-load-summary.txt` 及其旁边的两份启动日志）。原版协议栈在无负载下的一次运行没有保留，所以该循环在无负载时的行为没有记录。

**根因。** `net_tcp_flush_queued()`（线程上下文：`net_tcp_send`、`net_recv`、close）先发送，之后才把字节数记入 `rtx_sent`/`our_seq`；发送期间中断保持开启（ARP 未命中时要等待应答）。10 ms 定时器轮询运行同样的冲刷（队列推动器）和 ACK 滑动。落在线程的发送与其记账之间的中断会把同样的字节再发送一次，并在该线程之下滑动 ACK，线程随后又把它们计了一次。一次命中（RTL8139，主机 CPU 负载）的串口跟踪：

    DBG-NUDGE-IN-TX 00000008 00000000   interrupt flush inside the thread flush
    DBG-SLIDE-IN-TX 00000008 00000008   interrupt ACK slide inside the thread flush
    DBG-TXEND 00000000 00000008         thread send ended: rtx_len 0, rtx_sent 8
    DBG-TXINCONS 00000000 00001009      rtx_seq 0x1009: every RTO re-sends 8 stale bytes

`net_tcp_send_raw(TCP_SYN)` 与 `our_seq += 1` 之间的同样交错，使中断按 SYN 之前的序号处理 SYN-ACK 并把它拒掉（`ack != our_seq`）；本协议栈的 connect 预算是 300 个 tick，约 0.29 s（见 KI-WP11B-12），比对端的 SYN 重传更短。

**修复**（`svc_net_core.c`）。线程上下文的发送序列持有它的连接（`tx_busy`，在中断屏蔽状态下发布）：队列冲刷、`net_tcp_connect` 的 SYN 和 `net_tcp_close` 的 FIN。中断上下文的轮询从不触碰已被持有的连接：推动器冲刷和 RTO 扫描都跳过它，发往它的帧会被搁置（一个槽位，`g_tcp_deferred`），并由下一次轮询最先处理，因此各报文段保持其顺序，没有 ACK 被丢弃或应用到只更新了一半的状态上。序列结束时该标志被清除，所以搁置只持续几微秒。`net_poll` 从 `net_timer_cb`（`g_net_poll_in_irq`）得知自己的上下文。

**验证。** 在主机 CPU 负载程序运行时，5 次启动 x 3 轮 `nic_thru 10.0.2.2 8902 16 4`（4 流 x 16 MiB）：15/15 `byte verification 100% PASS`，0 次停滞，0 次发送记账不一致（跟踪行缺席）；速率 9.1-12.8 MiB/s（`tcp-fixed-stack-4x16mib-under-load-summary.txt`）。第六次启动在其第一条命令之前就命中了 KI-WP11B-11 的 fork 时故障。命中本身——一次启动中的 `DBG-NUDGE-IN-TX`、`DBG-SLIDE-IN-TX`、`DBG-TXEND`、`DBG-TXINCONS`——在 `tcp-race-hit-serial-trace-boot.log.txt` 中。最终代码树上的规格形态在 `evidence/wp-11b-realtek-wired-nic/` 中。

**更正（WP-11b-fix1，见 KI-WP11B-17）。** 该修复中“搁置”的那部分从未运行：`net_tcp_frame_owned()` 查找连接时把两个端口弄反了，什么也匹配不上，所以中断轮询继续处理已被持有连接的帧。推动器和 RTO 规则（它们直接检测 `tx_busy`）是有效的。因此上面的第二种形态——在 `net_tcp_connect()` 内部被拒的 SYN-ACK——仍然存在，频率约为每 70 次 connect 一次；上面的 15/15 验证分辨不出这个差别：按大约每 70 次 connect 失败一次的频率，15 次启动、每次四次 connect 仅凭概率就能通过（约 40 %）。已在 WP-11b-fix1 修复。

### WP-11b-P1-09-full-rx-buf-segment-dropped-no-ack-Fixed（WP-11b，本次发现并修复，既有 TCP 栈缺陷）：把 rx_buf 填到最后一字节的报文被丢弃且不发 ACK

> **问题台账：** `WP-11b-P1-09-full-rx-buf-segment-dropped-no-ack-Fixed` | 旧编号：KI-WP11B-09 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b 发现并修复

**现象。** 经 RTL8139 型号的大流量 TCP 在每种形态下都只跑到 0.12-0.47 MiB/s，而一次 4 流运行可能慢到约 1.4 KiB/s（每 0.59 s 一个 1440 字节的报文段 = 对端的 RTO），直到运行器超时。一条停滞流的 QEMU 抓包：客户机通告 `win=1356`，对端恰好发送了 1356 字节，客户机没有 ACK，从那以后对端的每个报文段都落在空洞之前（`evidence/wp-11b-realtek-wired-nic/tcp-stock-stack-wire-evidence.txt`，片段 2：包 697-719）。

**根因。** 原版协议栈接收侧的两条规则。

1. 按序数据只有在 `rx_len + payload_len < 8192` 时才被接受（严格小于）。通告的窗口就是精确的剩余空间，所以把窗口填到最后一字节的对端，其最后一个报文段被丢弃且没有 ACK——即文档中记载的 "acts as a zero window" 分支。
2. 这次丢弃之后，后面每个满长报文段都是乱序的，而缓存只保存不超过 1024 字节的报文段（`TCP_OOO_SEG`，MSS 为 1440/1460），所以它们也被丢弃；恢复速度是对端每个 RTO 一个报文段。

**修复**（`svc_net_core.c`）。按序检测（以及缓存排空）现在接受恰好结束在缓冲区末尾的报文段（`<=`）。通告的窗口保留 64 字节的余量（`TCP_RX_HEADROOM`）：几乎全满的缓冲区所通告的原有的“64 字节微小非零窗口”，此后总是有真实空间支撑。

**验证。** 与 KI-WP11B-08 相同的循环：15/15 的四流运行通过，速率为 9.1-12.8 MiB/s，而原版代码树跑在 0.12-0.47 MiB/s。缓存大小本身未变（真实的丢包仍然按对端每个 RTO 一个报文段的速度恢复，见 KI-WP11B-13）。

### WP-11b-P1-10-tcpstats-line-buffer-overflow-Fixed（WP-11b，本次发现并修复，既有缺陷）：表中一有连接，`tcpstats` 就溢出其 120 字节行缓冲

> **问题台账：** `WP-11b-P1-10-tcpstats-line-buffer-overflow-Fixed` | 旧编号：KI-WP11B-10 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b 发现并修复

**现象。** 一次传输之后的 `tcpstats` 使内核出错：`memcpy` 中发生 `#GP`，目标指针是一段文本片段。

**根因。** `net_cmd_tcpstats` 的每连接行（连接索引、状态和九个数字，外加三个选项字以及本地化的拥塞控制文本）最长可达 295 字节；它是在 `char buf[120]` 里构造的。连接表为空时循环体从不执行，这就是该命令此前无害的原因。

**修复。** `char buf[320]`，并在其旁边写明了上界。

出故障的那次启动保存为 `evidence/wp-11b-realtek-wired-nic/tcp-tcpstats-overflow-boot.log.txt`（`rdi = 7261767474722030`，即字符 "0 rttvar" 被用作目标指针；`rip = memcpy+5`）。

**验证。** 15 轮循环的每一轮之后，`tcpstats` 都打印了 `TCP reliability stats:`，内核保持运行；在最终代码树上，`tcpstats` 在 64 MiB 和 4 x 16 MiB 形态之后运行，没有故障。

### WP-11b-P0-11-fork-gp-pf-recurrence-early-stack-overflow-Fixed（WP-11b：观察到，未修复 -> WP-11b-fix1：发现并修复）：`WP-11b_WP-11a-P0-20-fork-gp-in-address-space-copy-Fixed` 一类问题的复发——copy_user_address_space() 内 fork 时的 #GP/#PF 使内核停住

> **问题台账：** `WP-11b-P0-11-fork-gp-pf-recurrence-early-stack-overflow-Fixed` | 旧编号：KI-WP11B-11 | 等级：P0 | 状态：已修复 | 依据：在 WP-11b-fix1 发现并修复：内核栈移出静态栈；120 次启动、7020 次 fork、0 次停机

**处理结果（WP-11b-fix1）——根因、修复和测量结果在本条目末尾。** 以下文字是 WP-11b 的观察记录，按当时所写保留。

**观察到的情况。** WP-11b 循环的四次启动停在了同一处：ush fork 以启动本次启动的第一条命令，内核在 fork() 的页表复制中发生异常：

    rip = memcpy+0x10   rdi = <fresh destination frame>
    rsi = rbp = <garbage source>   rdx = 0x1000   (rcx = 0: first chunk)
    stack scan: copy_user_address_space+0x18e <- sys_fork+0x126
                <- core_syscall_dispatch+0x70 <- arch_isr_common+0x27
    task: tid=3 name=ush user-pid=1
    *** KERNEL PANIC: ring-0 exception 13 (#GP) / 14 (#PF) ***
      policy: HALT - system stopped (safe halt loop)

| 启动 | 命令 | 异常 | 源 (rsi) | 当时主机状态 |
|---|---|---|---|---|
| 4 流循环 x2 | `ping` | #GP | 0x0000909090909000 | 客户机旁运行着主机 CPU 负载程序 |
| 4 流循环 x1 | `ping` | #PF | 0x00000000FFFFF000 | 客户机旁运行着主机 CPU 负载程序 |
| 最终的 60 次启动 fork 压力测试，第 36 次启动 | `rtl8139_test` | #GP | 0x0003411B7FC08000 | 没有其他程序在运行 |

其中每一次都**使机器停机**。该故障发生在 ring 0（`sys_fork` 内部），所以走的是内核自己的 panic 路径，不是杀死用户进程；异常号只取决于垃圾值（0x909090909000 和 0x3411B7FC08000 是非规范地址 -> #GP，0xFFFFF000 是规范地址但未映射 -> #PF）。在负载程序运行时，约 3 % 的 4 流启动命中了它；在最终的无负载 60 次启动循环中，60 次里有 1 次命中。

**垃圾值的来源。** `copy_user_address_space()`（core_usermode.c）把页表项的物理地址强制转换成指针（依赖恒等映射）来遍历父进程的页表，并用 `memcpy((void*)dst_phys, (void*)src_phys, 0x1000)` 复制每个存在的用户页。它掩码取出的值根本不是一个页表项，所以要么是页表页的读取没有返回该帧的真实内容，要么是该页表项并没有描述一个已映射的帧。WP-10a/10c 已经为这种别名问题预留了 0x400000-0x600000 窗口和内核尾部的那一小片（core_mm_pmm.c），这就是这些命中很少发生的原因；剩下的那条路径没有找到。栈上没有任何 Realtek 网卡或网络栈代码。此处未修复：它在本包范围之外，需要 MM 负责人对页表生命周期进行审查。

**在交付的代码树上进行 60 次启动 fork 压力测试的结果：59 次正常，1 次停机（第 36 次启动）** - `evidence/wp-11b-realtek-wired-nic/fork-stress-60boots.txt` 列出了每一次启动，`fork-stress-final-boot36.log.txt` 保存了带寄存器和栈扫描的完整串口日志，`tcp-fault-boot-under-load.log.txt` 保存了带负载循环中的一次命中（#PF 形态）。60 次启动里出现 1 次以内核停机告终的启动，对一个日常使用的系统来说是不可接受的；是否开启一项专门的修复由用户决定。

**根因（WP-11b-fix1）——已测量。** `core_boot_entry.S` 的 `__boot_pd` 是四张 4 KiB 的页目录表（16 KiB，即 4 GiB 恒等映射），其上方紧挨着静态的 32 KiB 启动栈，所以页目录 #3（3-4 GiB 窗口）的尾部恰好结束在 `__boot_stack_bottom`。同一位置以前溢出过（那里的 K-11 注释：16 KiB 的栈，在一次失败的启动上余量为 528 字节；当时通过把栈加倍修复）。PMM 和堆就绪之后，`kmain` 调用 `aml_load_table_phys(acpi_dsdt_phys())`，AML 解释器对方法逐层嵌套：一层占用 1824 字节（在构建 642 的内核 ELF 上：`exec_one_term` 帧 1040 + `call_method` 752 + `exec_range` 32；`AML_MAX_CALL_DEPTH` 为 16），在一个 32768 字节的栈上最多嵌套 29184 字节。修复前两次插桩启动中的水位探针读到了同一个数：`first-fork lowest=0x...3eb050 used_of_stack=32688 headroom=80`（`evidence/wp-11b-fix1/ki11/stack-watermark/`）。在这一深度到来的定时器中断会把它自己的帧压到栈底之下，进入页目录 #3 的尾部。在命中的那两次插桩启动中，栈底之下 56 到 152 字节处的页表项保存的是 `core_sched_tick+0x2b` / `+0x1eb`、`arch_isr_common+0x27` 和两个启动栈内的地址——定时器中断路径自身的返回地址，已对照实际运行的那张 debug ISO 的内核 ELF 核实（`evidence/wp-11b-fix1/ki11/hit-debug5-boot12-symbol-check.txt`、`hit-debug6-boot8-symbol-check.txt`）。内核自己在这里的 LAPIC 项（之后由 `arch_lapic.c` 重新映射；这是推断，因为它位于被覆盖的范围内却没有被报告为损坏）仍在工作，但此后每个用户地址空间都复制这份已损坏的目录，`copy_user_address_space()` 的页表遍历就把文本地址当成页表来走——即上表中的 #GP/#PF。这不是分配器故障：对两次插桩运行中每一次 PMM 分配和释放所做的影子记录显示，没有重复分配，也没有释放不属于任何人的帧（`evidence/wp-11b-fix1/ki11/pmm-shadow-debug5/`、`pmm-shadow-debug6/`；各 60 次启动，各命中一次：第 12 次启动和第 8 次启动）。表中“没有其他程序在运行”的第 36 次启动不需要主机负载：80 字节的余量，只要有一个中断落在最深处就会失效。仅在这台 QEMU 机器上测量；其他固件（其他 DSDT、其他嵌套深度）没有测量。

**修复。** `mem_vmm_init()` 之后 `kmain` 立即离开静态栈：它从 PMM 内存中取 128 KiB 作为新的内核栈，其下方是一个未映射的保护页，并在该栈上于 `kmain_late()` 中继续运行（`arch_boot_run_on_stack`、`arch_boot_stack.S`）。在同一次启动中，ACPI 递归随后使用了这些字节中的 32576 个，还剩 94400 字节（静态栈在其最深处只剩 1344 字节）。

**测量结果。** 在已发布的代码（构建 642）上，做了两轮各 60 次启动 x 60 次 launch 的运行，每次启动的完整串口日志都保留下来并逐行审计（`fix1_fork_audit.py`；循环脚本自己的 `forks=60` 是它的参数，不是计数）。第二轮单独进行：60 次启动，每次启动都跑完了全部 60 次 launch——3600 次 fork，0 次内核 panic，0 个丢失的提示符（`evidence/wp-11b-fix1/ki11/final-60boots-rerun/`）。第一轮在完整的回归链内进行：60 次启动，其中 3 次启动后没有程序（KI-WP11B-13 第 3 项：第 4 和第 11 次启动带 `L1 apps: 0 program(s)`，第 32 次启动带 `NO MEDIUM`；没有 launch，所以其中没有发生 fork），57 次跑完了全部 60 次 launch——3420 次 fork，0 次 panic，0 个丢失的提示符（`evidence/wp-11b-fix1/ki11/final-60boots/`）。合计：120 次启动，3 次没有程序，7020 次 fork，0 次停机。在最初构建的修复版本（一个插桩构建）上：60 次启动中 59 次跑了 60 次 launch（3540，无报告），1 次启动后没有程序（`evidence/wp-11b-fix1/ki11/intermediate-60boots/`）。修复前，同一循环在有程序的 56 次启动中有 1 次报告了页目录损坏（`pmm-shadow-debug5/`），在 55 次中有 1 次（`pmm-shadow-debug6/`）。并非被运气掩盖：距溢出的距离从 80 字节变成了 94 KiB。

**未声称的内容。** AML 解释器的递归深度未变（16 层，每层约 1.8 KiB）；有了新栈之后它不再接近任何限制，但解释器没有被改成迭代式的。

### WP-11b-P1-12-network-timeouts-tick-vs-hz-Fixed（WP-11b：观察到，未修复 -> WP-11b-fix1：发现并修复）：网络超时按 1024 Hz 计数节拍，而计算却用 OC_TIMER_HZ = 100

> **问题台账：** `WP-11b-P1-12-network-timeouts-tick-vs-hz-Fixed` | 旧编号：KI-WP11B-12 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b-fix1 发现并修复

`core_timer_ticks()` 每个 RTC 周期中断递增一次（`core_timer_rtc_tick`，"1024 Hz"），而 `OC_TIMER_HZ` 是 100（PIT 回退）。在 RTL8139 门禁上测量：每 100 次网络定时器回调 1024 个 tick，回调之间相隔 10 ms。因此协议栈中每个基于 tick 的预算都比其注释所说的短约十倍：`net_tcp_connect` 等待 300 个 tick = 0.29 s，TIME_WAIT 停留 1000 个 tick = 1 s，初始 RTO 为 29 ms，`nic_thru` 的 "300 s" 停滞界限为 29 s。协议栈用这些较短的值也能工作，但它们使丢失的 SYN-ACK 在 connect 预算内无法恢复（KI-WP11B-08）。

**修复（WP-11b-fix1）。** 在两种 tick 源之下统一为一个单位：tick 计数器改为由毫秒计数器导出（`core_timer.c` 中的 `g_tick_count = g_boot_ms / OC_TIMER_MS_PER_TICK`，每 10 ms 一个 tick），而不是每个 RTC 中断递增一次。RTC 频率现在只在 `core_timer.c` 内部使用；其他什么都没有改，没有任何预算常量被触碰。

**修复前后的测量**用同一脚本进行：两个客户机在一个 socket netdev 上，并用 QEMU 监视器把对端冻结，使得没有任何应答（每条命令的挂钟时间；`fix1_tick_timing.py`）。修复前：先前交付的源码（6d1ffd635，与 Release 634 相同的源码）的一个 ISO。修复后：Release 构建 642（`evidence/wp-11b-fix1/ki12/ki12-tick-before-6d1ffd63.log.txt`、`ki12/tick-after.log.txt`）：

| 等待的对象 | 代码中的注释 | 之前 | 之后 |
|---|---|---|---|
| 内核自己的计数器（`stats`） | 1 tick = 10 ms | 1023.96 ticks per second | 100.01 ticks per second |
| ICMP echo 等待，4 x 3000 ms | 12.0 s | 1.26 s | 12.11 s |
| ARP 解析，4 x 300 ticks | "3 seconds at 100Hz = 300 ticks" | 1.26 s | 13.03 s |
| TCP connect，300 ticks | "3 second timeout" | 0.33 s | 3.11 s |
| DHCP，3 x 800 ms | wall-clock ms | 2.51 s | 2.69 s |

DHCP 本来就按挂钟时间计算（它用 `core_timer_now_ms()` 换算），没有变化——作为对照列出。ARP、ICMP 和 TCP 现在等待的时间与其注释一致；它们超出注释多等的那 1% 到 9% 没有单独归因。修复之后，紧跟在 `dhcp` 之后、在一个 ARP 表项尚不存在的主机上进行的第一次 `nic_thru` connect，在每一次尝试它的启动中都成功了，无需预热 ping：C+ 模式下两轮各 20 次启动，非 Plus 模式下两轮各 12 次启动，62 次 connect 中的 62 次（`fix1_connect_stress.sh`、`evidence/wp-11b-fix1/ki12/ki12-connect-stress-*/`；64 次启动中有两次启动后没有程序或没有介质，什么也没有尝试）。这也了结了 KI-WP11B-13 的第 1 项。

修复之后的协议联测（ARP / DHCP / DNS / ICMP / HTTP，随后是 HTTPS 和 SSH）记录在 WP-11b-fix1 结项报告中。

### WP-11b-P2-13-realtek-tester-real-wire-stock-behaviour-Fixed（WP-11b，观察到，未修复，本次包之外的既有行为）：Realtek 测试者在真实网线上会遇到的三件事

> **问题台账：** `WP-11b-P2-13-realtek-tester-real-wire-stock-behaviour-Fixed` | 旧编号：KI-WP11B-13 | 等级：P2 | 状态：已修复 | 依据：四项全部关闭：第 1 项由 KI-WP11B-12 的修复解决（WP-11b-fix1）；第 2、3、4 项在 WP-11b-fix2 修复（本条目的 fix2 状态块）

1. **冷 ARP。** `net_connect` 连到一个 ARP 表里没有条目的主机时，在它（很短的，KI-WP11B-12）的预算内经三次 ARP 交换后失败；第一次 `ping <host>` 预热了缓存，之后的每次连接都能成功。WP-11b 的所有门禁都先用 ping 预热 ARP。已由 KI-WP11B-12 的修复（WP-11b-fix1）解决：有了真实的 3 s 预算，不做预热 ping 连接也能成功。
2. **丢包恢复。** 乱序缓存容纳 4 条至多 1024 字节的段；整段不被缓存。在有真实丢包的链路上，每一条丢失的整段都要靠对端的 RTO 来恢复（每个 RTO 约恢复一条段）。QEMU 的 user 网络不丢帧，所以这只在硬件上才有影响（真机待验）。
3. **启动没有程序。** 60 次启动的循环（更早的会话）里有 1 次启动后 `cd0` 未注册（`block devices: 0
   registered`，没有 L1 程序），并在下一次启动恢复。2026-12-24 的各轮 WP-11b-fix1 循环（`fix1_boot_census.py`，发行构建 642 的启动日志：`evidence/wp-11b-fix1/ki13-boot/census-build642.txt`）显示它以两种形态出现——`root: NO MEDIUM - mounted empty ramfs at /`（没有注册任何块设备），以及 `cd0` 已注册、iso9660 卷已挂载为根、但 `L1 apps: 0 program(s) on disk at
   /l1apps`——两种形态下每个 L1 程序都是 `ush: command not found`，而下一次启动正常：
   - 发行构建 642，在回归链内：136 次启动中 6 次（4.4 %）：fork 压力的第 4、11、32 次启动；connect 压力的 cp 第 13 次与 np 第 7 次启动；带负载的 4 x 16 MiB 循环的第 21 轮；
   - 发行构建 642，之后在宿主机上没有其他任何东西时做的重跑：96 次启动中 0 次（60 次启动的 fork 压力、32 次 connect 压力启动、协议与 VLAN 的重跑）；
   - 同一天的带插桩的和中间的 fix1 构建（未修复的源码加上调试输出，以及第一个已修复的构建）：带 PMM 影子的 fork 循环里 120 次启动中 7 次，第一个已修复的构建上 60 次中 1 次，那天下午的 4 x 16 MiB 循环里 168 次中 2 次；
   - **上一个 Release（构建 634）在同一时间窗口里跑同一个循环**（`evidence/wp-11b-fix1/ki13-boot/ab634-60boots/`）：48 次启动中 1 次（第 11 次启动，`L1 apps: 0 program(s)`）——循环在第 48 次启动之后被手工停掉，那一次启动遇上了 KI-WP11B-11 的停机；同一天上午 WP-11b 的 60 次启动循环是 60 次中 0 次。
   所以这是一个存量的启动缺陷，上一个 Release 在同样的条件下也会出现，而不是 WP-11b-fix1 引入的东西；在同一个 ISO 上，它的出现频率随循环不同在 0 % 到 4 % 之间变化。启动路径（介质探测、L1 枚举），不在本工作包碰过的代码里；根因没有在这里追查（日志与正常启动的差别只在驱动阶段之后才出现：IDE 光驱没有被注册，而且是无声的——`ATA/IDE PIO driver (LBA28) ... OK` 两种情况下都会打印）。这样的一次启动在任何循环里都计为“未运行”，从不计为通过；上面 fork 压力的那几个计数（`fix1_fork_audit.py`）都把它排除在启动次数之外。
4. **被拒绝的连接会等满预算。** `net_tcp_connect()` 在它 300 tick 的等待里只检查 ESTABLISHED，所以对 SYN 回以 RST 的对端，要等满整个 3 s 之后才被报成 `connect FAILED`（在 KI-WP11B-12 修复之前是 0.29 s）。存量行为，未改动。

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

### WP-11b-P1-14-ssh-host-key-generation-never-ends-Fixed（WP-11b：一度当作环境与预算问题 -> WP-11b-fix1：发现并修复，是自 BUG-0075 起树内的真实缺陷）：每次安装的 SSH 主机密钥生成永不结束，SSH 端到端门在每个出厂全新的配置卷上都失败

> **问题台账：** `WP-11b-P1-14-ssh-host-key-generation-never-ends-Fixed` | 旧编号：KI-WP11B-14 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b-fix1 发现并修复

**现象（WP-11b）。** 在最后一批中，`tools/ssh_g11a_e2e.py` 在 `rtl8139` 型号上报告 `FAIL sshd-listen` 和 `FAIL sshd-exec`：客户机打印了

    [sshd] host key generation running in background (sshd-hkgen); Ctrl+C stops WAITING only
    [sshd] generating per-installation host key (RSA-2048, one-time)...

并且在门禁 600 s 的监听预算之内始终没有到达 `[sshd] listening on port 22`。证据：`evidence/wp-11b-realtek-wired-nic/ssh-g11a-e2e-rtl8139-fresh-volume.log.txt`。

**WP-11b 得出的（错误）结论。** “一个模拟器与预算问题”：在 TCG 下密钥生成很慢，600 s 的预算覆盖不了。WP-11b 仅有的那一次测量在 0 min 00 s 处被中止，什么也证明不了（`fresh-keygen-timing/`）；">300 s" 是一条注释，从来不是一次读数。

**WP-11b-fix1 最先发现的（仍然错误）。** 监听预算被提高到 3600 s，素数搜索被加上了筛法。在构建 640 上，门禁随后打印 `generating per-installation host key` 达 67 分钟，并在 3600 s 结束时打印 `[g11a] FAIL sshd-listen`（`evidence/wp-11b-fix1/ki14/before-build640-3600s-timeout.log.txt`）。任何预算都永远覆盖不了它。

**根因（WP-11b-fix1）。** `svc_net_sshd.c` 中的三处缺陷，都和每次安装的密钥生成一样古老（BUG-0075，2026-10-06），其中任何一处单独就足以让生成永远停下来。记录在案的运行中，从来没有哪一次在客户机里生成出主机密钥（成功行 `host key generation took ...` 不出现在任何更早的日志中）。

1. `be_shr1()` 朝另一个方向移位：朝最高有效字节移位，这是一次翻倍，会在位 0 放入一个零。因此密钥生成中每一个“折半直到为奇数”的循环都永远运行下去——在 `rsa_probable_prime()` 内部（p-1 总是偶数），而且假如它曾经走到那一步，也会在 `rsa_modinv_e65537()` 内部。一个插桩构建打印了 `MR test 1 start`，随后六分钟内再无其他输出；用当时那个样子的辅助函数在主机侧复刻这个循环，100001 次移位之后仍在循环，而用真正的右移则在 5 次之后结束。
2. `rsa_probable_prime()` 用 `be_inc()` 计算 "p-1"。用 p+1 时，指数是 (p+1)/2^s，一个小于 p-1 的数，没有任何费马恒等式能使它变成 1：真素数永远通不过（折半循环修好之后该函数在主机侧的复刻：在该行原样时 12 个真素数中有 12 个被拒，用 p-1 时 12 个中有 12 个被接受）。
3. `rsa_modinv_e65537()` 用的是二元扩展 gcd 中“加模数、再折半”的那一步，它只对奇数模数精确；phi 是偶数。折半修好之后，它对每一对素数都返回错误的 d（主机侧复刻：200 个中的 200 个）。

它们是一个接一个找到的：在 3600 s 门禁运行期间阅读该函数，而下一处只在前一处修复、客户机仍然没有完成之后才找到。每一处在改动任何东西之前，都先在主机上用代码的精确复刻做了确认。

**修复（WP-11b-fix1）。** `be_shr1()` 做折半；`be_dec()` 给出 p-1（`be_inc()` 没有其他调用者，已经移除）；`rsa_modinv_e65537()` 按二元扩展 gcd 计算 e^-1 模 m 的结果（m 是 phi = 2^a * m 的奇数部分），并把它逐位提升到 d*e = 1 (mod 2^a)（代码树中的这个 C 函数，由源码文本编译到主机上运行：对 1024、256 和 40 位的 805 对素数以及那些很小的素数对中的 805 对都正确，并拒绝 65537 | phi 的那两对——`evidence/wp-11b-fix1/ki14/host-validation.txt`）；phi 能被 65537 整除的素数对会得到新的素数，而不是一个失败的密钥。来自它周围更早的 fix1 提交：素数搜索在任意一轮 Miller-Rabin 之前，先把一批 2048 个连续的奇数候选对 65536 以下的每个素数过筛；客户机报告生成的真实开销（毫秒数和 Miller-Rabin 测试次数）；主机密钥路径是 `/etc`，传统的 `/config` 作为回退读取；门禁的监听预算是 3600 s。

**测量结果（TCG，本主机，无 KVM）。** 在 Release 构建（642）上，出厂全新的配置卷，RTL8139 型号：`[sshd] host key generation took 10570 ms, Miller-Rabin tests p/q: 29/33`，随后是 `listening on port 22`，`tools/ssh_g11a_e2e.py` 的五项检查全部 PASS（ssh-auth、ssh-exec、sshd-listen、sshd-exec、sshd-capture-log；整个门禁 8 min 28 s，其中大部分是客户机在 TCG 下的一次 2048 位签名）。在第一个修好的构建上的首次测量读数是 4400 ms、14/23 次测试；两次运行的每轮开销不同（每轮约 65 ms 对约 115 ms），原因没有找到。证据：`evidence/wp-11b-fix1/ki14/`。在真机上，生成预计远少于一秒——这是推断，未测量。

**同样通过，未改动。** 用仓库自己的工具 `python3 tools/host_keygen_etc.py` 配置好密钥之后（主机生成的主机密钥、客户端身份和 authorized_keys 写入 `build/etc.img::/config/`），客户机立刻报告 `[sshd] host key: per-installation (1 authorized key)`，门禁在没有任何生成的情况下通过（WP-11a 5/5 和 WP-11b 的记录就是这样做的）。

### WP-11b-P1-15-ifconfig-netstat-packet-counters-Fixed（WP-11b：观察到，未修复 -> WP-11b-fix1：发现并修复）：`ifconfig` 与 `netstat` 的包计数在每个已注册 NIC 驱动上都停在 0

> **问题台账：** `WP-11b-P1-15-ifconfig-netstat-packet-counters-Fixed` | 旧编号：KI-WP11B-15 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b-fix1 发现并修复

**症状。** 在 DHCP、一次 DNS 查询、四次 ping 和一次 HTTP 下载之后，`ifconfig` 在 `rtl8139` 型号上打印的是 `RX packets: 0  TX packets: 0`，而驱动自己已计数到 `tx=20 rx=17`（`rtl8139`）。证据：`evidence/wp-11b-realtek-wired-nic/proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt`。

**原因。** `g_stats.rx_packets` / `tx_packets` 只在遗留路径里递增（`net_virtio_recv`、`e1000_send`，在 `svc_net_core.c` 中）。已注册驱动的路径从 `eth_send()` 经 `driver_nic_send()` 提前返回，并经 `driver_nic_recv()` 在 `net_poll()` 中接收，全程不碰这些计数器，所以自驱动迁移到注册表以来，每个 PCI 网卡驱动显示的都是 0 / 0。各驱动自己的计数器（`rtl8139`、`rtl8168`、`e1000e` 的 status 命令）是真实的。

**修复（WP-11b-fix1）。** 每个已注册驱动搬送帧都要经过的两个必经点现在会计数：`net_stats_count_tx()` 位于 `driver_nic_send()` 和 `driver_nic_send_offload()` 中，`net_stats_count_rx()` 位于 `driver_nic_recv()` 和 `driver_nic_recv_offload()` 中，并且驱动的错误返回会被计为 TX 错误。遗留的 virtio / e1000 辅助函数保留它们自己的计数，所以没有任何东西被计数两次。

**实测（WP-11b-fix1，发行构建 642，`rtl8139` 型号，在 DHCP、一次 DNS 查询、一次 ping 和一次 1 MiB TCP 传输之后；`evidence/wp-11b-fix1/ki15/`）。** 驱动自己的状态行与这两条命令的结果一致：

```
rtl8139: pci=00:03.0 io=0xc000 link=up tx=1000 rx=742
rtl8139: rx_missed=0
  RX packets: 742  TX packets: 1000
  TX: 1000 packets, 60618 bytes
  RX: 742 packets, 1089932 bytes
  TX errors (driver): 0
```

对端（`thru_srv.py`）记录了 `sent=1048576 complete`。与之前一样、仍超出范围的是：`netstat` 打印 `ARP requests: 0`，尽管 ARP 请求已经发出——这是第三个更早的计数器。同一次抓包中有一处非零退出，照实记录如下：`pcap_verify.py` 以退出码 1 退出并报 `bad_l4=2`，因为客户机发出的两个 DNS 查询的 UDP 校验和为 0（即不设校验和，IPv4 的 UDP 允许这样做；见 KI-WP11B-18）。这不是包计数器，也不是本工作包的回归。

> **WP-11b-fix2：ARP 请求计数已修。** `netstat` 的 ARP 请求数原来只在收到
> ARP 请求时递增，自己发出的请求不计。现在在两处发送点计数
> （`net_arp_request_async()` 与 `net_arp_resolve()` 的循环），接收路径上的那次
> 递增删除。发行构建 660 上，协议联测之后的 `netstat` 为
> `ARP requests: 2  replies: 2`（`evidence/wp-11b-fix2/release-chain/proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt`）。
> KI-WP11B-15 抓包里的 `bad_l4=2` 是 UDP 校验和为 0 的 DNS 查询，随 KI-WP11B-18
> 的修复消失。

### WP-11b-P2-16-publish-site-deletes-stale-paths-Fixed（WP-11b，本次发现并修复，发布工具）：`publish_site.py` 删除了 gh-pages 的 `downloads/`，尽管并未给出 `--prune-stale`

> **问题台账：** `WP-11b-P2-16-publish-site-deletes-stale-paths-Fixed` | 旧编号：KI-WP11B-16 | 等级：P2 | 状态：已修复 | 依据：在 WP-11b 发现并修复；自 WP-11b-fix4 起发布器不再把 downloads/ 下的路径当作过期（历史下载区 downloads/archive/ 必须在每次发布后保留）

**现象。** WP-11b 站点发布打印了 "WARNING: 60 stale paths on gh-pages are absent from .../website/out; pass --prune-stale to remove them"，然后在同一次运行中打印了 "60 pruned"。这 60 个路径是上一个文档构建的 47 个带哈希的分块文件，以及 `downloads/` 的全部 13 个文件——线上的 Release 资产（WP-10c-fix1、WP-11a 以及几分钟前放进去的四个 WP-11b 文件）。`out/` 从不包含 `downloads/`，所以每次发布都会把它们删掉；在这中间的几分钟里，对这些下载 URL 的 `curl` 返回 404。

**根因。** 打印该警告的分支（`elif stale:`）没有清空 `stale` 列表，而构建树条目的循环为该列表中的每一项都添加一个删除条目（`'sha': None`），所以一次“只添加或替换”的发布仍然删除了这些过期路径。守卫发布的树丢失检查把 `stale` 中的路径当作有意修剪的，所以没有提出异议。

**修复**（`tools/publish_site.py`）：警告分支设置 `stale = []`。

**恢复。** 13 个下载文件用它们自己的 blob sha 从上一个 gh-pages 头恢复（`gh_ghpages_restore.py --prefix downloads/`，gh-pages `8c7e6f99` -> `5603d46a`）；四个 WP-11b 文件以及更早的那些文件重新可以下载，返回 HTTP 200，sha256 与本地构建一致（`evidence/wp-11b-realtek-wired-nic/release-online-roundtrip.txt`）。47 个过时的分块文件保持删除状态，这正是重新构建应当做的事。

### WP-11b-P1-17-nic-thru-4-stream-gate-first-stream-Fixed（WP-11b-fix1：由 fix1 回归发现，在此修复；缺陷随 WP-11b 引入）：`net_tcp_frame_owned()` 用交换过的端口查找连接，`WP-11b-P1-08-tcp-timer-poll-races-send-Fixed` 的帧延迟从未生效，SYN-ACK 竞争仍然存在

> **问题台账：** `WP-11b-P1-17-nic-thru-4-stream-gate-first-stream-Fixed` | 旧编号：KI-WP11B-17 | 等级：P1 | 状态：已修复 | 依据：由 fix1 回归发现，在 WP-11b-fix1 修复

**现象。** fix1 回归门禁 `nic_thru 10.0.2.2 <port> 16 4`（4 流 x 16 MiB，每个字节都校验）在 Release 候选 `7d6cc6f9a`（构建 639）上间歇性失败：

    nic_thru: stream N connect FAILED

N 为 1 或 2，从来不是第一条流；`nic_thru` 在第一次失败处停止，所以在这样的启动中没有字节被移动。53 次启动中有 3 次：回归链中的 14:33:53，复现循环中 12 次里的 1 次，在一个通过 QEMU 监视器转储协议栈状态的循环中 40 次里的 1 次；在中间构建 637 上 13:32 又有一次同样形态（报告 6.7 节最初称它为“一次观察，未复现”——那是错的，见下文）。每次抓包都显示同样的图景：主机在一毫秒内应答了 SYN，客户机从未对那个 SYN-ACK 发 ACK，连接一直停在 SYN_SENT 直到 3 s 的预算用完，而 libslirp 只在约 6 s 之后才重传 SYN-ACK。驱动和协议栈的计数器与线路上的一致（`rx` 对包括 SYN-ACK 在内的每一帧都计数，`rx_missed=0`；坏校验和、netfilter 丢弃和搁置的计数器全为 0）：帧已被交付，随后却没有被应用。证据：`evidence/wp-11b-fix1/ki17/before/`（启动日志、抓包、监视器转储）。

**根因（已测量）。** 在热路径中没有任何串口输出的计数器插桩，在主机 CPU 负载下运行，复现了该失败，30 次启动中有 2 次（`ki17/before/dbg2-load/`）。它记录的行是：在 SYN_SENT 连接上到达 TCP 输入的 SYN-ACK 3 次，因 `ack != our_seq` 被拒 1 次，connect 超时 1 次，**被搁置的帧 0——在全部约 80 次插桩启动中都是如此**。SYN-ACK 是在 `our_seq` 仍是 SYN 之前的值时被处理的，即 `net_tcp_connect()` 内部在 SYN 的发送与 `our_seq += 1` 之间：正是 KI-WP11B-08 的第二种形态，那里写入的持有机制本应把它关上。

它没有关上，因为 `net_tcp_frame_owned()` 把报文段的源端口读进 `dport_be`，把目的端口读进 `sport_be`，并按这个顺序把两者传给 `net_tcp_find_conn(ip, local_port, remote_port)`：它查找的是一个本地端口等于对端端口的连接。没有任何入站报文段能匹配它；该函数对每一帧都返回 0。所以中断轮询从未搁置任何东西，而一个落在 SYN 的发送与其记账之间那几百微秒内的 10 ms 定时器轮询，按 0x1000 而不是 0x1001 处理这个 SYN-ACK 并把它丢弃。频率由这个窗口决定：约每 70 次 connect 一次（构建 639 上 212 次 connect 中有 3 次），在保留下来的五次命中中从来没有流 0。

**修复（WP-11b-fix1，`svc_net_core.c`）。** 两处改动，都在 WP-11b 的代码中：

1. 端口的读取和传递方式与 `net_tcp_handle_packet()` 相同：源端口 = `remote_port`，目的端口 = `local_port`。
2. 搁置只适用于中断轮询。遇到已被持有连接的线程上下文轮询嵌套在持有者自己的序列之内——`net_arp_resolve()` 在持有者的发送等待 ARP 应答时进行轮询。假如搁置也适用于那里（只修查找），持有者就会把自己连接的帧搁置，不读环就返回，永远读不到排在它后面的 ARP 应答：在一次长会话中，每次 ARP 缓存过期（300 s）时解析都会在 3 s 后超时。这是在 Release 构建之前通过阅读代码发现的，不是由记录在案的某次失败发现的。

**验证。**

- 强制的竞争窗口（debug 补丁 v3，`evidence/wp-11b-fix1/scripts/`）：`net_tcp_connect()` 在 SYN 与 `our_seq += 1` 之间开中断等待 25 ms，使得真实的定时器轮询在窗口内遇上 SYN-ACK；没有强制任何别的东西。修复前的源码：3 次启动中 3 次 `stream 0 connect FAILED`（行：读到 1 个 SYN-ACK，搁置 0 个，拒绝 1 个）。修复后的源码：3 次中 3 次 `byte verification 100% PASS`（行：搁置 4 个 SYN-ACK，处理 4 个，拒绝 0 个）（`ki17/ab/`）。
- 带查找修复的 Release 候选，插桩，主机 CPU 负载，与此前 30 次中失败 2 次的同一循环：30 次中 30 次 PASS。
- Release 构建 `26764375b`（构建 642，已发布的代码），主机 CPU 负载，同一循环：`RESULT: iterations=30 fails=1` - 29 轮迭代 `PASS`，`0 connect-failed-lines`，而第 21 轮迭代是一次启动后带 `root: NO MEDIUM` 的启动（`block devices: 0 registered`，KI-WP11B-13 第 3 项），所以其中没有尝试任何 connect（`evidence/wp-11b-fix1/ki17/after/final-build-load/`）。在这 29 次真实运行中没有一次 `stream N connect FAILED`；未修复的插桩构建在同一循环中 30 次里失败了 2 次。

**未改动。** `net_tcp_connect()` 仍然只发送一次 SYN 并等待 300 个 tick（KI-WP11B-08，原有行为）：真正丢失的 SYN-ACK 在预算之内不会被恢复。竞争关上之后，没有这样的用例在记录中。

### WP-11b-P1-18-ipv4-udp-checksum-Fixed（WP-11b-fix1：观察到，未修复 -> WP-11b-fix2：已修复）：除非开启校验和卸载，IPv4 UDP 数据报离开客户机时没有校验和

> **问题台账：** `WP-11b-P1-18-ipv4-udp-checksum-Fixed` | 旧编号：KI-WP11B-18 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b-fix2 修复

**观察。** 对 发行构建（642）的 KI-WP11B-15 抓包运行 `pcap_verify.py`，它以退出码 1 退出并报出 `bad_l4=2`：客户机发出的两条 DNS 查询带的 UDP 校验和为 0（`evidence/wp-11b-fix1/ki15/ki15-counters.pcap.txt`）。发送路径是有意这样做的：除非当前设备在硬件里计算校验和，`net_udp_send()` 都往校验和字段里放 0；设备会计算时，该字段放的是供设备使用的伪首部和（`svc_net_core.c`；原始 DHCP 帧也是不带校验和发出的）。协议栈早在 WP-11b 之前就一直这样发送 UDP。IPv4 允许这样做（RFC 768：“全零的已发送校验和值表示发送方没有生成校验和”）；接收侧（BUG-0072）接受 0，并验证每一个非零校验和。

**影响。** 坚持要有 UDP 校验和的接收方会丢弃这样的数据报。回归里的对端（QEMU 的 user 模式解析器和各测试服务器）接受它们，所以回归里的每次 DNS 查询都得到了应答。抓包检查器不把 0 当作“无校验和”，所以未开卸载的一次启动的抓包会把这些帧显示为 `bad_l4`；在会计算校验和的设备上执行 `nic_offload on csum` 后，这些帧带有有效的校验和（`evidence/wp-11b-fix1/ki13/offload-cplus/` 里是 `bad_l4=0`）。

**此处未修复。** 软件路径是否应当总是计算 UDP 校验和（每个数据报多走一遍），留待下一个工作包；它不是回归，也不属于 KI-WP11B-15。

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

### WP-11b-P0-19-q35-pci-testdev-boot-death-Fixed（WP-11b-fix1：观察到，未修复 -> WP-11b-fix2：发现并修复；此前相同）：在 Q35 机器上没有 L1 程序启动——每个程序都“command not found”，尽管程序都列在磁盘上

> **问题台账：** `WP-11b-P0-19-q35-pci-testdev-boot-death-Fixed` | 旧编号：KI-WP11B-19 | 等级：P0 | 状态：已修复 | 依据：在 WP-11b-fix2 发现并修复

**症状。** 发行构建 642 在 `-M q35 -device pci-testdev` 上启动（上面环境限制记录的第 3 条路径）：`lspci`、`rtl8168`、`rtl8125`、`rtl8126`、`rtl810x` 与 `rtl8139` 全都回 `ush: command not found`，尽管启动日志写着 `L1 apps: 316 program(s) on disk at /l1apps........ OK` 和 `root: mounted iso9660 from sda at / (physical medium)`（`evidence/wp-11b-fix1/env-limit/q35-pci-testdev-boot.log.txt`）。同一个 ISO 在默认的 `pc` 机器上能运行其中的每一个。

**不是本工作包的回归。** 上一个 Release（构建 634）以同样方式启动时，对 `lspci`、`rtl8139` 与 `echo` 的应答相同，启动日志是 `L1 apps: 314 program(s) on disk at /l1apps........ OK`（`evidence/wp-11b-fix1/ki13-boot/q35-pci-testdev-boot-build634.log.txt`）。通用设备不是原因：不带 `pci-testdev`、只用 `-M q35` 时，构建 642 对 `lspci`、`echo` 与 `rtl8139` 的应答也一样（`evidence/wp-11b-fix1/ki13-boot/q35-no-testdev-boot-build642.log.txt`）。

**日志说明了什么。** 在 Q35 上介质是 ICH9 AHCI 光驱，注册为 `sda`（`block devices: 1 registered`；`ata_dma: no PCI IDE controller with BMDMA found - drives stay on PIO`）；在 `pc` 机器上它是 IDE 光驱 `cd0`（`block devices: 2 registered`）。`/l1apps` 的目录扫描成功，shell 也起来了，但读程序文件失败，于是 `l1_disk_load()` 返回 NULL，shell 报出 "command not found"（`ocos/services/l1/interface/svc_l1_disk.h`）。Release 启动门禁只查找 shell 横幅，而横幅是出现的——所以在没有任何程序能启动的系统上，UEFI（Q35）启动门禁照样通过。

**此处未修复。** 它是在记录环境限制的各次尝试时发现的；属于 AHCI / `sda` 块设备路径和 ISO9660 读路径，不属于 Realtek 那部分工作。观察到的后果：Q35 / UEFI 配置除了 shell 内建命令之外不可用。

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

### WP-11b-P1-20-console-fallback-body-mojibake-Fixed（WP-11b-fix1：观察到，未修复 -> WP-11b-fix2：已修复）：`wget` 的控制台回退只打印与头部一同到达的正文

> **问题台账：** `WP-11b-P1-20-console-fallback-body-mojibake-Fixed` | 旧编号：KI-WP11B-20 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b-fix2 修复

**观察。** 在最终链（发行构建 642）的协议联测里，`wget http://10.0.2.2:8899/` 打印了 `Connected.` 和 `wget: cannot create file, printing to console:`，之后什么也没有（`evidence/wp-11b-fix1/regression/proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt`）。同一条命令在紧接着做的两次运行里打印了整个 233 字节的测试页（`evidence/wp-11b-fix1/regression/wget-rerun-wget.log.txt`，连同抓包——GET、应答、`frames=9 bad_ip=0 bad_l4=0`，服务器记下 `"GET / HTTP/1.0" 200 -`——以及 `regression/proto-arp-dhcp-dns-icmp-http-rtl8139-rerun.log.txt`）。即 2026-12-24 的 3 次运行中的 1 次。

**原因（读自 `net_cmd_wget()`、`svc_net_core.c`）。** 根是只读的，所以保存总是走控制台回退。回退打印 `body_received` 个字节——即在第一次 `net_recv()` 中与首部一起到达的正文字节——然后返回；正文的其余部分（Phase 2）只在存盘路径上读。当服务器把正文放在单独的一段里发送时（python 的 `http.server` 把首部和正文分开写；两者在线路上是否合并取决于时序），`body_received` 为 0，于是尽管 HTTP 交换本身已经完成（首部已收到、`Content-Length` 已解析），也什么都不打印。

**此处未修复。** 不是回归：本工作包没有动 `net_cmd_wget()`，而且同一条命令在 WP-11b 的运行里打印了它的正文。所以联测的 HTTP 一行读作：3 次运行中 3 次收到首部，3 次中 2 次打印了正文。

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

### WP-11b-P1-21-deep-gate-no-tmp-and-stale-verdicts-Fixed（WP-11b-fix1：观察到，未修复 -> WP-11b-fix2：发现并修复——系统提供 /tmp，各门读取真实判定，而构建 605-642 的绿并非真实）：`g6_test` T5（每进程 cwd，BUG-0278）在仅从光盘启动的每次启动中都失败，且两道回归门都不报告

> **问题台账：** `WP-11b-P1-21-deep-gate-no-tmp-and-stale-verdicts-Fixed` | 旧编号：KI-WP11B-21 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b-fix2 发现并修复（fs_root_mount_tmp）

**观察。** 发行构建的全量门禁（`tools/run_fix4_regression.py`，在 `evidence/wp-11b-fix1/release/release-build-deep-build642.log.txt` 里的 `--- [run g6_test] ---` 处）打印 `g6_test: T5 per-proc-cwd start`、`g6_test: T5 FAIL`，并以 `g6_test: failed tests = 1` / `g6_test: FAIL` 结束，而门禁对同一次运行报告的是 `=== 31/31 checks passed, 0 failed ===`。L1 电池（`tools/l1_regression_ush.py`）记录了同样的行，却仍记下 `g6_test OK` 和 `33/33 OK`。

**从何时起。** 本代码树里已提交的日志：2026-11-28 的 Release 回归里是 `g6_test: failed tests = 0`（`evidence/wp-severe-fix-and-closure/release/regression-31.txt`），而从构建 605 起是 `failed tests = 1`（`evidence/wp-10d-storage-sd-mmc-and-partition/regression-l1-33of33-build605.txt`，随后是 WP-11a 构建 614、WP-11b 构建 634 以及 fix1 构建 639 与 642）。代码树里没有这两个日期之间的日志，所以第一个失败的提交未能确定。

**原因（在 Release ISO 的一次启动里测得；`evidence/wp-11b-fix1/ki21/g6-t5-probe.log.txt`、`scripts/fix1_g6_t5_probe.py`）。** T5 以 `mkdir("/tmp/g6a")`、`mkdir("/tmp/g6b")` 和 `chdir("/tmp/g6a")` 开始，并在 `chdir` 失败时走它的 `t5_pfail` 分支。在只从光盘启动、没有磁盘的启动上，`mount` 打印 `VFS mount table: / iso9660 (dev=cd0)`；`ls /tmp` 列不出任何东西，`mkdir /tmp/g6a` 回的是 `mkdir: cannot create '/tmp/g6a'`（`mkdir /zz1` 也一样）。两次 `mkdir` 调用无声地失败，`chdir` 失败，测试在走到每进程检查之前就停下了。在 2026-11-28 的日志里根是 ramfs（`vfs: mounted ramfs at /`）。

**这说明了什么、没说明什么。** 其余 6 个子测试（T1、T2、T3、T4、T6、T7）打印 `=PASS=`。BUG-0278 本身——cwd 是每进程各自的——自构建 605 起就没有被这个测试验证过，哪个方向都没有：T5 从未走到它。当没有任何介质持有可写文件系统时根是否应当重新可写（一个挂载策略决定），还是测试应当在一条已存在的路径下创建它的目录，这里不做决定。本工作包没有改动 `g6_test.asm` 或挂载代码里的任何东西。

**门禁为什么是绿的。** 全量门禁的检查是 `("g6_test full chain pass", "run g6_test", r"failed tests = 0|g6_test.*PASS|g6_test.*all.*pass|\bT7\b.*=PASS=|\b=PASS=")`：另一个子测试的任何一行 `=PASS=` 都能满足它。L1 电池按设计是存活检测电池（`OK` = 找到了命令、shell 仍会应答、没有 panic 文本）；它不读程序自己的判定。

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

### WP-11b-P1-22-process-table-pid-registration-Fixed（WP-11b-fix2：发现并修复，修复与进程表一样古老）：已死但未被 wait 的子进程被下一个进程覆盖，父进程的 wait4(pid) 返回 -1

> **问题台账：** `WP-11b-P1-22-process-table-pid-registration-Fixed` | 旧编号：KI-WP11B-22 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b-fix2 发现并修复

严格判定 `pf_test` 时看到：父进程按 pid `wait4` 自己的子进程，4 次运行里 3 次
返回 -1、状态变量原样未动。原因：`sys_fork` 与 `user_process_create` 各自取
进程表里第一个 `!alive` 的槽位；子进程若在父进程来得及等待之前就退出（或者
父进程紧接着 fork 下一个），下一个进程把它覆盖掉，父进程的 `wait4(pid)` 找不到
这个 pid。修复：`user_process_alloc_slot()` 成为两条创建路径共用的唯一选槽
规则——一个“已死但未被等待”的子进程是父进程仍可能等待的僵尸，只要有空闲
槽位就不复用它；只有在表里只剩僵尸时才复用 pid 最小的那个（表有 16 个槽）。
修复后 `pf_test`、`stackovf` 打印两个子进程的状态 142 并通过；证据是它们在
`evidence/wp-11b-fix2/release-chain/` 各次电池与全量门禁里的结论行。

### WP-11b-P2-23-fork-does-not-inherit-mmap-table-Fixed（WP-11b-fix2：在代码中观察到，未修复 -> WP-11b-fix3：发现并修复）：fork 复制 mmap 游标，却不复制父进程的 mmap 区域表

> **问题台账：** `WP-11b-P2-23-fork-does-not-inherit-mmap-table-Fixed` | 旧编号：KI-WP11B-23 | 等级：P2 | 状态：已修复 | 依据：在 WP-11b-fix3 发现并修复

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

### WP-11b-P1-24-syscall-bounded-waits-never-end-Fixed（WP-11b-fix2：发现；在发现处处理 -> WP-11b-fix3：修在等待处：每处有界等待同时受 TSC 墙钟界限约束）：系统调用在 IF=0 下运行，其中的 tick 计时有界等待永不完成

> **问题台账：** `WP-11b-P1-24-syscall-bounded-waits-never-end-Fixed` | 旧编号：KI-WP11B-24 | 等级：P1 | 状态：已修复 | 依据：在发现处处理；在 WP-11b-fix3 修复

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

### WP-11b-P2-25-ahci-stress-verdict-Fixed（WP-11b-fix2：在工具的判定中发现并修复）：`ahci_stress` 用在进程上下文中不会增长的 中断计数来判定中断路由

> **问题台账：** `WP-11b-P2-25-ahci-stress-verdict-Fixed` | 旧编号：KI-WP11B-25 | 等级：P2 | 状态：已修复 | 依据：在工具的判定里发现并修复（WP-11b-fix2）

`ahci_stress` 以“跑完一轮后 MSI 计数是否增加”来判定中断路由；它在进程里
运行，而系统调用带 IF=0（KI-WP11B-24），所以计数不会增加，判定会报“中断数为
0”。修复：等待路径记录由轮询拿到的完成数（`driver_block_ahci_total_polled()`），
`ahci_stress` 在“中断数为 0 且轮询完成数非 0”时如实报告这一事实，而不是
判为路由失败；中断数非 0 时的原有判定不变。新的报告行是 L0 i18n 串。

### WP-11b-P3-26-fix1-l1-33of33-record-wrong-Closed（WP-11b-fix2：对一条 fix1 记录的更正）：fix1 的“L1 33/33 on rtl8139”跑在 e1000 模型上

> **问题台账：** `WP-11b-P3-26-fix1-l1-33of33-record-wrong-Closed` | 旧编号：KI-WP11B-26 | 等级：P3 | 状态：已关闭 | 依据：对 fix1 记录的更正

fix1 的结项报告与 Release 正文写有“L1 regression 33/33 OK on the default NIC
and on `rtl8139`”。当时 `tools/l1_regression_ush.py` 的 QEMU 参数里没有任何
netdev / device 选项，也不读 `OC_NETDEV`（fix1 tag 下的该文件里出现 0 次），所以
“rtl8139 那一次”跑在 QEMU 默认的 e1000 上；两份电池日志除了时间戳以外完全
相同。本包起电池读取 `OC_NETDEV` 并在第一行打印所用模型。更正后的结论：fix1
在 rtl8139 模型上没有跑过 L1 电池；fix2 在三个模型上各跑一次（33/33），模型
写在各自日志的第一行。

### WP-11b-P0-27-destroy-frees-kernel-page-table-Fixed（WP-11b-fix2：发现并修复，比本次包更古老的真实内核缺陷）：地址空间拆除时释放了活跃的内核页表，因为 Accessed 位让它看起来像私有的

> **问题台账：** `WP-11b-P0-27-destroy-frees-kernel-page-table-Fixed` | 旧编号：KI-WP11B-27 | 等级：P0 | 状态：已修复 | 依据：在 WP-11b-fix2 发现并修复（KI-WP11B-27 的同帧判定）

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

### WP-11b-P1-28-sshd-no-listening-yield-orphan-race-Fixed（WP-11b-fix2：观察到一次，不可复现 -> WP-11b-fix3：发现并修复：一次 yield 的孤儿竞争）：`sshd` 生成主机密钥后从未打印 `listening on port 22`，当时有三个孤儿客户机加载着宿主机

> **问题台账：** `WP-11b-P1-28-sshd-no-listening-yield-orphan-race-Fixed` | 旧编号：KI-WP11B-28 | 等级：P1 | 状态：已修复 | 依据：在 WP-11b-fix3 发现并修复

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

### WP-11b-P2-29-mirrors-not-regenerated-Fixed（WP-11b-fix2：收尾检查时发现，为本次发布修复；发行流程原不重新生成）：根文档的文档中心镜像此前未重新生成——站点的 Known issues、README 与 Interfaces 页还停在 fix1

> **问题台账：** `WP-11b-P2-29-mirrors-not-regenerated-Fixed` | 旧编号：KI-WP11B-29 | 等级：P2 | 状态：已修复 | 依据：收尾检查时发现，为该次发行修复；流程根因是 KI-WP11B-36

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

### WP-11b-P2-30-g6-test-t5-not-rerunnable-Fixed（WP-11b-fix3，在 fix2 的证据中发现，在此修复）：`g6_test` 的 T5 在同一次启动里不能重跑

> **问题台账：** `WP-11b-P2-30-g6-test-t5-not-rerunnable-Fixed` | 旧编号：KI-WP11B-30 | 等级：P2 | 状态：已修复 | 依据：在 WP-11b-fix3 修复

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

### WP-11b-P3-31-hello-and-print-u64-newline-Fixed（WP-11b-fix3，在本包的证据中发现，在此修复）：`hello` 不打印换行，`print_u64` 覆盖了自己的换行

> **问题台账：** `WP-11b-P3-31-hello-and-print-u64-newline-Fixed` | 旧编号：KI-WP11B-31 | 等级：P3 | 状态：已修复 | 依据：在 WP-11b-fix3 修复

两处都只影响输出格式，却让证据难读：(1) `hello.asm` 的长度是字面量 20，比
“20 个字符 + 换行”少一个字节，换行从不写出，下一个提示符接在同一行上——fix2 的每
一份串口日志里都能看到 `hello from userspaceush> `（发行构建 660 的 ISO：
`evidence/wp-11b-fix3/ki/ki31-before-rel660.log`）。现在长度是汇编期求出的
（`equ $ - msg`）。(2) `g6_test.asm` 的 `print_u64` 把数字从 `rsp+20` 开始写，
最后一位覆盖了刚放好的换行，每个数字都粘在下一行上（`T6 dlopen count =
3851g6_test: =PASS=`）。数字现在从 `rsp+19` 开始。修复后：`hello from userspace` 独占
一行，`T6 dlopen count = 3896` 后面换行（`ki/after-clean-verify.log`）。

### WP-11b-P3-32-record-of-fix2-rule-for-later-packages-Closed（WP-11b-fix3，对 WP-11b-fix2 的记录；对后续包的规范）：提交 `96b998da5` 没有自己的 CI run——它是“无法核实”，不是已测

> **问题台账：** `WP-11b-P3-32-record-of-fix2-rule-for-later-packages-Closed` | 旧编号：KI-WP11B-32 | 等级：P3 | 状态：已关闭 | 依据：对 WP-11b-fix2 的记录；留给后续工作包的规则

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

### WP-11b-P3-33-boot-acceptance-logs-moved-to-delivery-Fixed（WP-11b-fix3，已完成）：fix2 的启动验收串口日志移出仓库进入本地归档；索引保留

> **问题台账：** `WP-11b-P3-33-boot-acceptance-logs-moved-to-delivery-Fixed` | 旧编号：KI-WP11B-33 | 等级：P3 | 状态：已修复 | 依据：在 WP-11b-fix3 完成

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

### WP-11b-P3-34-fix2-fault-injection-tools-archived-Fixed（WP-11b-fix3，已完成）：fix2 的故障注入工具已成为树内正式工具，并带用法文档

> **问题台账：** `WP-11b-P3-34-fix2-fault-injection-tools-archived-Fixed` | 旧编号：KI-WP11B-34 | 等级：P3 | 状态：已修复 | 依据：在 WP-11b-fix3 完成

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

### WP-11b-P3-35-fix2-dropped-select-wording-Closed（WP-11b-fix3，对 fix2 措辞的更正）：被丢弃的选盘读回的是 0xFF/0xFF，而非“签名 0/0”

> **问题台账：** `WP-11b-P3-35-fix2-dropped-select-wording-Closed` | 旧编号：KI-WP11B-35 | 等级：P3 | 状态：已关闭 | 依据：对 fix2 措辞的更正

fix2 的提交说明 `8f8d3c2b1`、Release 正文与 KNOWN_ISSUES 的 KI-WP11B-13 第 3 点都
写成“探测读到空单元的寄存器：签名 0/0”。跟踪（`boot/injection/trace-build659-3000us.txt`）
里带驱动的那条通道两次选盘读回的都是柱面寄存器 0xFF/0xFF——全 1，既不是 ATA 的
0/0，也不是 ATAPI 的 0x14/0xEB；0/0 是一条完全没有驱动器的通道的回答（0x1f4/0x1f5）。
本包按跟踪更正了三处：驱动注释（`drv_storage_ata.c`）、本文件的 KI-WP11B-13 正文
（标明更正）、fix2 的 GitHub Release 正文（只改正文，资产与 Tag 不动；变更记录在
`evidence/wp-11b-fix3/release/release-body-patch-497265711.txt`），以及 fix2 的历史页
（`docs/history/3-0-0-wp-11b-realtek-wired-nic-fix2.md`；该 Release 没有中文页）里引用的同一句话。
根因、修复与验证不受影响。

### WP-11b-P2-36-website-static-numbers-Fixed（WP-11b-fix3，发现并修复——`WP-11b-P2-29-mirrors-not-regenerated-Fixed` 的流程根因）：镜像从未重新生成，因为发行流程从未跑过它

> **问题台账：** `WP-11b-P2-36-website-static-numbers-Fixed` | 旧编号：KI-WP11B-36 | 等级：P2 | 状态：已修复 | 依据：在 WP-11b-fix3 发现并修复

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

### WP-11b-P2-37-website-stale-counts-Fixed（WP-11b-fix3，发现并修复）：官网带着旧发行版本的静态数字

> **问题台账：** `WP-11b-P2-37-website-stale-counts-Fixed` | 旧编号：KI-WP11B-37 | 等级：P2 | 状态：已修复 | 依据：在 WP-11b-fix3 发现并修复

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

### WP-11b-P2-38-three-releases-without-history-page-Fixed（WP-11b-fix3，发现并修复）：三个 Release 没有历史页，手写的历史索引与事实不符

> **问题台账：** `WP-11b-P2-38-three-releases-without-history-page-Fixed` | 旧编号：KI-WP11B-38 | 等级：P2 | 状态：已修复 | 依据：在 WP-11b-fix3 发现并修复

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

### WP-11b-P3-39-fix2-report-correction-Closed（WP-11b-fix3，对一份 fix2 报告的更正）：fix2 报告中关于 Token 事故的说法有误

> **问题台账：** `WP-11b-P3-39-fix2-report-correction-Closed` | 旧编号：KI-WP11B-39 | 等级：P3 | 状态：已关闭 | 依据：对 fix2 报告的更正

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

### WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Reserved（WP-11b-fix3：写 10c-fix1 深度页时发现 -> WP-11b-fix4：已立项，未改动）：WP-10c-fix1 的标签、Release 正文与资产互不一致

> **问题台账：** `WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Reserved` | 旧编号：KI-WP11B-40 | 等级：P2 | 状态：已立项（未修） | 依据：WP-10c-fix1（WP-11b-fix4 复核：Releases API 只读查询、git、启动已发布的 ISO）：标签指向返工提交的父提交；Release 正文是基础包的原文（构建 599、L1 30/33），资产是构建 601；结项报告与提交说明点名的六份日志从未提交（只有 l1_reg_fix1.out）；立项为未修，已发布的标签、正文与资产未改动

WP-11b-fix3 写 `docs/history/3-0-0-wp-10c-storage-scsi-sas-virtio-blk-fix1.md` 时对账发现；WP-11b-fix4（规格 4.2）立项，立项时按下述来源复核（2026-12-26：Releases API 只读查询、本地 git、公开的资产下载地址）。

- **标签指向返工提交的父提交。** `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1` 是 `e17890d81`（2026-12-13，基础包的一次站点数据提交，`git rev-list --count` 579）上的轻量标签；返工代码提交 `52a0f600d`（2026-12-14，“WP-10c fix1: ext4 multi-block write corruption (user DMA address) + L1 regression 33/33”，count 580，+ 21 = 601）是它的子提交。`-src.zip` 按约定从标签切出，因而不含返工提交。
- **Release 正文是基础包的原文。** 正文标题为 “Open Cube OS 3.0.0-WP-10c-storage-scsi-sas-virtio-blk”，验证一节写 “Verification (build 599)”、L1 电池 30/33，`uname` 串为 `3.0.0-WP-10c-storage-scsi-sas-virtio-blk build 599`（不带 `-fix1`）；正文没有提到返工。
- **资产。** Release `480513342`（2026-12-13T14:51:24Z 发布，非草稿）有 5 个资产，均在 2026-12-13 18:37 UTC 上传：`opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso`（10,176,512 字节，摘要 `5f1cc9c4…c9c4`）、`ocse-…-fix1.iso`（5,199,872 字节）、`…-fix1-update.tar.gz`（1,172,207 字节）、`…-fix1-src.zip`（17,060,349 字节）、`…-fix1.iso.sha256`（125 字节）。返工结项报告记录的 ISO sha256 与 ISO 资产的摘要相同，报告的版本串为 `3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1`、构建 601（深度页“Found while writing this page”一节）。
- **证据。** 返工的证据只有 `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out`（`summary: 33/33 OK, 0 failure(s)`）在仓库里；结项报告与提交说明点名的六份日志（`ext4_verify_3files.log`、`ext4_309apps_final.log`、`conc_run1.log`、`conc_run2.log`、`conc_legacy.log`、`ext4_ls.log`）从未提交。

本包没有移动标签、没有改动那份 Release 的正文或资产、没有重写历史提交。深度页（中英两版）与官网历史行已标注此项为“已立项、未修”。是否回溯（把标签移到返工提交、改正正文、补传证据）由用户决定。

### WP-11b-P2-41-chinese-surface-gaps-Fixed（WP-11b-fix3：记为未关闭 -> WP-11b-fix4：已关闭）：中文页面尚缺的内容

> **问题台账：** `WP-11b-P2-41-chinese-surface-gaps-Fixed` | 旧编号：KI-WP11B-41 | 等级：P2 | 状态：已修复 | 依据：在 WP-11b-fix3 记为未关闭；由 WP-11b-fix4 关闭（规格 4.4：64 条问题正文、10 个历史页、中英对照检查）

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

> **WP-11b-fix4 关闭记录（2026-12-26）**：(1) 三个 Release 的中文深度页已补齐——11b、11b-fix1、11b-fix2 由英文页译出（`docs/zh/history/`，引用的 Release 正文原样保留并附中文全译）；另七个（10a、10b、fs-unification-rebase、vfs-real-root、legacy-tech-debt-cleanup、lapic-and-iso9660-fix、happy-new-year-2027）的英文页正文已是中文，复制为中文页。`docs/history/` 的 129 个页面在 `docs/zh/history/` 各有一个对应页面。(2) `KNOWN_ISSUES.md` 里正文为英文的条目全部译出，译文在 `tools/docs/zh_root_tm.json`：镜像 112 个条目里 77 条有译文、35 条的源文本本身是中文、0 条仍是英文；六个中英混排的条目（`WP-11b-P2-13-…-Fixed`、`WP-11b-P1-15-…-Fixed`、`WP-11b-P1-18-…-Fixed`、`WP-11b-P0-19-…-Fixed`、`WP-11b-P1-20-…-Fixed`、`WP-11b-P1-21-…-Fixed`）译出英文段落、保留原有中文段落。(3) 生成器 `tools/docs/gen_zh_root.py` 现在识别已是中文的源正文（不再给它加“以下正文为英文原文”的标记），支持嵌套条目的键与台账状态行的中文形式；中英对照检查 `tools/audit/zh_mirror_check.py`（条目数量、编号、状态、内容）全部通过，证据在 `evidence/wp-11b-fix4/zh/`。(4) 根文档镜像里原先被缩写的 16 个条目（README 5、BUILDING 8、CONTRIBUTING 1、FAQ 1、ARCHITECTURE 1）按英文原文重译。(5) 仍然缺的：INTERFACES.md 的正文，记为 `WP-11b_WP-11b-fix4-P3-49-interfaces-md-bodies-remain-english-Reserved`。

### WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed（WP-11b-fix3：未修复，属范围决定 -> WP-11b-fix4：发现、实测、修复）：用户地址空间曾与内核共用拆分后的页表

> **问题台账：** `WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed` | 旧编号：KI-WP11B-42 | 等级：P0 | 状态：已修复 | 依据：在 WP-11b-fix3 作为范围决定记下未修；在 WP-11b-fix4 发现、实测并修复（规格 4.3）

KI-WP11B-27 文末记下的一处，fix2 报告 §十五 列为未修项。WP-11b-fix3 作为范围决定记下未修；WP-11b-fix4（规格 4.3）立项并处理，结论与证据如下。

**形态（读代码）。** 内核地址空间起始于 2 MiB 大页的恒等映射；每个按页粒度的内核操作（内核线程栈的守护页、设备窗口）把它所在区域的 PDE 换成指向 4 KiB 页表的指针。非内核地址空间从内核表项的拷贝起步：用户地址空间按值复制内核的 PD0（`create_user_address_space()`），于是已拆分区域的那一项就是内核正在使用的页表的链接。共享期间，进程在该区域内的 map、unmap、protect 都写进内核的页表；`copy_user_address_space()` 手工搭建子进程页表时，把复制出的叶项直接写进该链接所指的表。

**修复前的测量（512 MiB；未修复的内核 = fix3 源码加上 `vmkernelpt` 的检查与演示程序；`evidence/wp-11b-fix4/ki42/before-512m.txt`）。** 默认启动后、第一个用户进程出现之前，0x600000–0x800000 与 0xA00000–0xC00000 两个区域（内核线程栈所在）已经拆分。`p0leak` 把 brk 扩到 0x700000（同一区域）之后运行 `vmkernelpt`：`FAIL: KI-42 user map rewrote the kernel page table`、`FAIL: KI-42 kernel page table differs after user-AS destroy`、`KI-42 kernel 4K tables checked: 7  USER leaves: 224`。本地构建的环 3 演示程序 `ki42poc`（未入库）对 0x601000 起 0x3000 字节调用 `mprotect(…, PROT_READ|PROT_WRITE)`（返回 0）后读 0x603FC0–0x603FDF（内核线程栈顶以下 64 字节）：读返回，`ki42poc: read returned - the kthread stack page is readable from ring 3`。

**修复（`core_mm_vmm.c`、`core_mm_vmm.h`、`core_usermode.c`）。** 规则：非内核地址空间从不写入内核拥有的页表。

- 创建型行走遇到内核链接的页目录或页表（与内核同帧、未带 `VMM_FLAG_PT_OWNER`）时，先把它复制成自己的一帧并给链接打上该标记，内核的表项不动；非创建型行走遇到未标记的 4 KiB 页表返回 NULL——该表里没有本地址空间的叶项。
- `mem_vmm_map_page()` 为非内核地址空间写入的叶项带 `VMM_FLAG_PAGE_OWNER`；`mem_vmm_unmap_page()`、`mem_vmm_protect_page()`、`mem_vmm_is_mapped()` 与 `mem_vmm_is_mapped_user()` 在非内核地址空间里只作用于带标记的叶项。内核恒等映射的叶项在这些地址空间里仍然可见（内核在用户 CR3 上照旧解析恒等地址），对其拥有者只是只读快照。
- `copy_user_address_space()` 改为只沿 `src_pml4[0]` 逐表遍历，每个带 PRESENT 与 USER 的叶项经 `mem_vmm_map_page()` 写入子进程；分配失败按 BUG-0279 回滚（销毁子地址空间，返回 0）。
- `mem_vmm_destroy_address_space()`：PD0 里未带标记的表、PDPT[1..3] 里与内核同帧的页目录原地保留，前者打一条 klog WARN。
- `vmkernelpt`（`svc_diag_l1.c` 的 `diag_vmkernelpt`）加入 KI-42 检查：在用户地址空间映射一页前后比较内核页表，再遍历内核的全部 4 KiB 页表统计 USER 叶项。

**修复后的测量。** `vmkernelpt` PASS：`KI-42 user map left the kernel page table unchanged`；512 MiB 时 `KI-42 kernel 4K tables checked: 5  USER leaves: 0`，1 GiB 时 `… checked: 13  USER leaves: 0`（`evidence/wp-11b-fix4/ki42/after-512m.txt`、`after-1024m.txt`）。`ki42poc` 的 `mprotect` 返回 0，随后的读触发 `#PF`（`cr2=0x603FC0`），`[user] process killed by exception (vector=14), kernel continues`。`p0leak`、`vmtest`、`cr3test` PASS。发行构建上的 L1 电池 33/33、深度门禁 35/35（`evidence/wp-11b-fix4/`）；fork、mmap、mprotect、信号、共享库、PIE 与重定位程序逐项冒烟通过。

**没有验证的。** 全部测量都在 QEMU 上，没有真机。评估中发现的相邻问题记为 `WP-11b_WP-11b-fix4-P0-44-present-only-checks-count-kernel-leaves-Fixed` 与 `WP-11b_WP-11b-fix4-P3-45` 至 `…-P3-48` 四条。

### WP-11b-P2-43-source-line-caliber-counts-generated-blobs-Fixed（WP-11b-fix3，已发现并修复——口径改为匹配当前树里的生成数据块）：源码行数随上一次构建而变

> **问题台账：** `WP-11b-P2-43-source-line-caliber-counts-generated-blobs-Fixed` | 旧编号：KI-WP11B-43 | 等级：P2 | 状态：已修复 | 依据：在 WP-11b-fix3 发现并修复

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

WP-11b-fix4 补记：KI-42 的修复为 `core_mm_vmm.c`、`core_mm_vmm.h`、`core_usermode.c` 与
`svc_diag_l1.c` 新增了源码，发行构建重新枚举为 **195,834 行、896 个文件**（内核 +102、
服务 +63；`docs/data/stats.json`）。全站历史页、历史数据、文档索引与镜像上的统一数字随之由
195,669 刷新为 195,834，口径说明不变；`tools/audit/verify_history_line_caliber.py` 的四节
全部通过（`evidence/wp-11b-fix4/caliber/`）。

### WP-11b_WP-11b-fix4-P0-44-present-only-checks-count-kernel-leaves-Fixed: 只看 PRESENT 位的三项 VMM 操作把内核叶项当成本地址空间的映射

> **问题台账：** `WP-11b_WP-11b-fix4-P0-44-present-only-checks-count-kernel-leaves-Fixed` | 旧编号：无 | 等级：P0 | 状态：已修复 | 依据：评估 KI-WP11B-42 时发现；由同一改动集修复（`core_mm_vmm.c` 的自有叶项规则）

评估 `WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed` 时发现。`mem_vmm_is_mapped()`、`mem_vmm_unmap_page()` 与 `mem_vmm_protect_page()` 原先只看叶项的 PRESENT 位。非内核地址空间里看得见内核恒等映射的叶项（表项拷贝而来，已拆分区域直接链接内核的页表），于是落在内核链接的页表里的地址被当成本地址空间的映射：`is_mapped` 返回 1，`unmap` 清掉内核正在使用的页表项，`protect` 改写它。

调用处里按 PRESENT 判定的一处：`svc_sysapi_syscall.c` 静态 ELF 装载路径的 BSS 清零循环用 `mem_vmm_is_mapped()` 判断该页是否已有映射；同一文件的动态装载路径已改用 `mem_vmm_is_mapped_user()`，其注释写明了同一形态：拆分区域的 512 个 PRESENT-but-SUPERVISOR 子项让只看 PRESENT 的判定回答“已映射”，循环跳过分配，用户态首次写入即缺页。

修复（与 `WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed` 同一改动集）：非内核地址空间里这三项操作只作用于带 `VMM_FLAG_PAGE_OWNER` 的叶项（由 `mem_vmm_map_page()` 写入），`mem_vmm_is_mapped_user()` 同样要求该标记。

验证：`vmkernelpt` 在 512 MiB 与 1 GiB 下 PASS（内核 4 KiB 页表 USER 叶项 0）；L1 电池 33/33、深度门禁 35/35，其中 `reloc_test`、`pie_test`、`main_dyn`、`dyn_hello` 通过（`evidence/wp-11b-fix4/`）。BSS 起点恰好落在拆分区域页边界的静态 ELF 没有单独构造，该调用处修复前的故障形态与修复后的行为都没有单独测量。

### WP-11b_WP-11b-fix4-P3-45-plain-diag-address-space-shares-kernel-pd-Fixed: `mem_vmm_create_address_space()` 建出的普通地址空间与内核共用页目录

> **问题台账：** `WP-11b_WP-11b-fix4-P3-45-plain-diag-address-space-shares-kernel-pd-Fixed` | 旧编号：无 | 等级：P3 | 状态：已修复 | 依据：评估 KI-WP11B-42 时从代码读出；由同一改动集修复（`cr3test` 修复后 PASS）

评估 `WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed` 时从代码读出，故障形态未单独复现。`mem_vmm_create_address_space()` 建出的地址空间（diag 的 `vmtest`、`cr3test` 使用）：PML4[1..3] 直接是内核的表项，PDPT 是内核 PDPT 的逐项拷贝，页目录本身仍与内核共用，靠“约定只读”保证安全（函数注释：“PDs themselves remain shared and read-only by convention”）。在这个形状的地址空间上，一次带 create 的行走落在共用的页目录上时，新页表就建在内核的页目录页里，对内核和所有共用该页目录的地址空间可见；销毁路径只释放与内核 PDPT 不同的 PDPT 项之下的子树。`cr3test` 在 4 GiB 的映射就是一次这样的行走。

修复（与 `WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed` 同一改动集）：创建型行走遇到内核链接的 PDPT 项或页目录时先复制成自己的副本并打上 `VMM_FLAG_PT_OWNER`；非创建型行走遇到未标记的表返回 NULL；销毁时 PDPT[1..3] 里与内核同帧的页目录、PD0 里未标记的表原地保留（后者打一条 klog WARN）。修复后 `vmtest`、`cr3test` PASS（`evidence/wp-11b-fix4/ki42/after-512m.txt`）。

### WP-11b_WP-11b-fix4-P3-46-core-syscall-write-dead-present-only-check-Reserved: 内核自带的 `core_syscall_write()` 里的 PRESENT-only 检查

> **问题台账：** `WP-11b_WP-11b-fix4-P3-46-core-syscall-write-dead-present-only-check-Reserved` | 旧编号：无 | 等级：P3 | 状态：已立项（未修） | 依据：评估 KI-WP11B-42 时发现；入口是否可达未核实，未改动

评估 `WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed` 时发现，未改动。`core_usermode.c` 的 `core_syscall_write()` 与 `core_syscall_write_and_exit()`（`g_syscalls[1]`）在输出前用 `mem_vmm_is_mapped()` 逐页核对用户缓冲区，判定只看 PRESENT 位，与 `WP-11b_WP-11b-fix4-P0-44-present-only-checks-count-kernel-leaves-Fixed` 记录的三项操作是同一类。`WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed` 的改动之后，这两处检查在非内核地址空间里只对自有的叶项返回 1，与它们的用途一致。内核自带的这张系统调用表在当前树里是否仍被走到没有核实（L1 程序的系统调用由 sysapi 服务经 L1SVC 处理）；代码保持原样。

### WP-11b_WP-11b-fix4-P3-47-mprotect-below-window-reports-success-Reserved: 窗口以下的 mprotect 对未映射的页也返回成功

> **问题台账：** `WP-11b_WP-11b-fix4-P3-47-mprotect-below-window-reports-success-Reserved` | 旧编号：无 | 等级：P3 | 状态：已立项（未修） | 依据：评估 KI-WP11B-42 时发现；未改动，没有测得失败用例

评估 `WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed` 时读代码发现，未改动，没有测得失败用例。`sys_mem_mprotect()`（`svc_sysapi_syscall.c`）对窗口（`USER_MMAP_BASE` 以上）内的范围先核对 mmap 区表的覆盖，不在区表内则返回 -1；窗口以下的范围（brk、装载器与共享库的代码和数据，供 W^X 的 RELRO 过程使用）沿用历史行为：循环调用 `mem_vmm_protect_page()`，不看返回值，最后返回 0。范围里若有未映射的页，这些页没有被改保护，调用仍返回成功。

### WP-11b_WP-11b-fix4-P3-48-fork-skips-prot-none-pages-Reserved: fork 不复制 PROT_NONE 页

> **问题台账：** `WP-11b_WP-11b-fix4-P3-48-fork-skips-prot-none-pages-Reserved` | 旧编号：无 | 等级：P3 | 状态：已立项（未修） | 依据：评估 KI-WP11B-42 时确认；复制条件未改动

评估 `WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed` 时确认，未改动。`copy_user_address_space()` 只复制带 PRESENT 与 USER 两位的叶项；`PROT_NONE` 页按设计映射为 PRESENT 而不带 USER（`sys_mem_mprotect` 的注释），于是 fork 不复制它们：子进程在父进程的 PROT_NONE 页处没有映射，mmap 区表则随 KI-WP11B-23 的修复一并继承。父进程与子进程访问这些地址都触发缺页，结果相同；差别在子进程对该范围执行 munmap 或 mprotect 时操作的是不存在的页。没有改动复制条件，没有构造用例测量。

### WP-11b_WP-11b-fix4-P3-49-interfaces-md-bodies-remain-english-Reserved: INTERFACES.md 的中文镜像正文仍是英文

> **问题台账：** `WP-11b_WP-11b-fix4-P3-49-interfaces-md-bodies-remain-english-Reserved` | 旧编号：无 | 等级：P3 | 状态：已立项（未修） | 依据：关闭 KI-WP11B-41 时发现：`docs/zh/root/INTERFACES.md` 原样复制 INTERFACES.md 的 970 行标识符表与英文说明（翻译记忆把该文档声明为语言中立）；没有写译文；参考表是否翻译未定

关闭 `WP-11b-P2-41-chinese-surface-gaps-Fixed` 时发现。`tools/docs/zh_root_tm.json` 对 INTERFACES.md 声明 `verbatim_ok`（语言中立的标识符表：不加标记、只计数），生成器把正文原样复制：`docs/zh/root/INTERFACES.md` 的 38 个条目都有中文标题，正文是 INTERFACES.md 的 970 行表格与约 6.7 KB 的英文说明。本包没有为它写译文；`tools/audit/zh_mirror_check.py` 对该文档按声明放行。这份参考表是否翻译、表格里的说明文字如何处理，未决定。

### WP-11b_WP-11b-fix4-P3-50-history-pages-quote-marker-escaped-Fixed: 生成的历史页把引用行的标记写成了 "&gt;"

> **问题台账：** `WP-11b_WP-11b-fix4-P3-50-history-pages-quote-marker-escaped-Fixed` | 旧编号：无 | 等级：P3 | 状态：已修复 | 依据：处理 3.0.0-NAK 的历史页时发现：`tools/gen_history_docs.py` 把引用行行首的 `> ` 转义成 `&gt;`（`docs/history/` 与 `docs/zh/history/` 里 89 个文件、91 行）；已在生成器里修复（转义前取出引用标记，转义后写回），页面已修复

WP-11b-fix4 处理 3.0.0-NAK 的历史页时发现。`tools/gen_history_docs.py` 在写入页面前把正文里的 `<` 与 `>` 转义成 `&lt;` / `&gt;`（代码块与反引号内除外），引用行行首的 `> ` 也被转义，页面上显示为字面的 `&gt;`：`docs/history/` 与 `docs/zh/history/` 里 89 个文件、91 行。修复：转义前取出行首的引用标记、转义后原样写回（`tools/gen_history_docs.py`）；已有页面逐文件把行首的 `&gt;` 还原为 `>`（代码块内不动）。正文的其余转义不变。

### WP-10-audit-p2-fix4_WP-11b-fix4-P3-51-https-e2e-server-log-wait-spins-to-deadline-Reserved: HTTPS E2E 的服务器日志等待空转到截止时间

> **问题台账：** `WP-10-audit-p2-fix4_WP-11b-fix4-P3-51-https-e2e-server-log-wait-spins-to-deadline-Reserved` | 旧编号：无 | 等级：P3 | 状态：已立项（未修） | 依据：运行 WP-11b-fix4 的提交前回归时发现：`tools/run_fix4_https_e2e.py` 的 `server_log_wait()` 只在 `close_notify` / `client closed` / `FAIL` 三个标记出现时提前返回；测试服务器不打印它们就退出，管道读尽后读取立即返回，循环一直跑到截止时间——实测主通过之后 400 s、观测通过之后 500 s；该步耗时 16 分 45 秒（8/8 项通过）；结果不受影响；立项，未修：不在本包六项范围之内

运行 WP-11b-fix4 的提交前回归时发现。`tools/run_fix4_https_e2e.py` 的 `server_log_wait()` 只在服务器输出里出现 `close_notify`、`client closed`、`FAIL` 三个标记之一时提前返回；测试服务器（`tools/https_test_server.py`）服务一次连接后不打印这些标记就退出，管道读尽后 `os.read` 立即返回空字节串，循环一直跑到截止时间。提交前回归重跑的实测（`evidence/wp-11b-fix4/precommit-r2/https-server-log-wait-timing.txt`，按运行器自己写出的日志的修改时间计）：主通过的客座机日志写于 13:05:43，服务器日志写于 13:12:23，间隔 400 s，等于截止时间；观测通过的客座机日志写于 13:12:52，服务器日志写于 13:21:12，间隔 500 s，等于截止时间。整步 13:04:51 开始、13:21:36 结束，8/8 项通过。第一次运行在 13:01 被停在这一段等待里时，没有客座机在运行，等待进程处于运行态。该函数随文件在 WP-10-AUDIT_P2-fix4（提交 `b5c519e7f`）引入；400 s 与 500 s 的截止时间来自提交 `27b62af7c`（2026-12-18）。本包没有改动它：不在六项范围之内，状态为已立项（未修）。第一次回归链在 13:01 被停时曾被误判为挂起，剩余四步在新目录里重跑，见 `evidence/wp-11b-fix4/precommit/README.txt`。

### WP-14_WP-11b-fix4-P3-52-history-table-iso-links-have-no-site-file-Reserved: 下载页历史表的 ISO 链接指向站点上不存在的文件

> **问题台账：** `WP-14_WP-11b-fix4-P3-52-history-table-iso-links-have-no-site-file-Reserved` | 旧编号：无 | 等级：P3 | 状态：已立项（未修） | 依据：核对 21 条旧下载路径的引用关系时发现（规格 4.6）：下载页“历史版本”表的 ISO 列对每一行链接 `downloads/opencube-<version>.iso`（行带 `iso_url` 时用其值）；站点上只有当前版本与历史下载区的六个版本有对应文件（抽查三个路径为 404）；这六个版本自本包起带 `iso_url` 指向历史下载区的副本（逐个实测 200；第六个是本版之前的 fix3，其站点文件在 3.0.0-WP-11b-realtek-wired-nic-fix4 成为当前版本时移入历史下载区）；其余行的回退链接未改——不在六项范围之内；立项，未修

核对 21 条旧下载路径的引用关系时（规格 4.6）发现。下载页“历史版本”表（`website/assets/app.js` 的 `hist-body`）的 ISO 列对每一行链接 `downloads/opencube-<version>.iso`，条目带 `iso_url` 时用其值。站点上只有当前版本与历史下载区的六个版本有对应文件。实测（HEAD 请求，2026-12-26）：`downloads/opencube-3.0.0-WP-10d-storage-nvme.iso`、`downloads/opencube-3.0.0-WP-10a-storage-ata-ahci.iso`、`downloads/opencube-3.0.0-WP-lapic-and-iso9660-fix.iso` 返回 404；`downloads/archive/3.0.0-WP-11b-realtek-wired-nic-fix1/opencube-3.0.0-WP-11b-realtek-wired-nic-fix1.iso` 返回 200。`website/assets/history-data.js` 现有 128 行（第一行为当前版本），其中 6 行带 `iso_url`——本包为历史下载区的六个版本加上（`tools/gen_history_data.py` 透传 `iso_url`，值为 `downloads/archive/<version>/opencube-<version>.iso`；第六个是本版之前的 fix3，其站点文件在 fix4 成为当前版本时移入历史下载区）。`app.js` 里的这种链接写法来自提交 `d2f44c811`（2026-10-23，WP-14 的站点重写）。其余行的回退链接本包没有改：不在六项范围之内，状态为已立项（未修）。

### WP-refactor-to-nak-architecture_WP-11b-fix4-P3-53-draft-release-not-publicly-visible-Reserved: 3.0.0-NAK 的 Release 是草稿，公开渠道看不到

> **问题台账：** `WP-refactor-to-nak-architecture_WP-11b-fix4-P3-53-draft-release-not-publicly-visible-Reserved` | 旧编号：无 | 等级：P3 | 状态：已立项（未修） | 依据：处理 3.0.0-NAK 一项收尾时登记（规格 4.7）：GitHub Release 445287333（标签 `v3.0.0-NAK`，2026-11-14 的四个资产）是草稿并保持为草稿——没有删除，资产未动；2026-12-26 实测：公开 API 按标签查询为 404，公开列表里草稿为 0 条，不登录看到的标签页面是注释标签的页面而不是 Release，带凭据的列表查询返回该草稿（`evidence/wp-11b-fix4/nak-draft/visibility.txt`）；站点的历史页与历史索引写明状态；这个 Release 是发布还是保持草稿由维护者决定——已立项，未修

WP-11b-fix4 处理规格 4.7 时登记。GitHub Release `445287333`（标签 `v3.0.0-NAK`，名称 `3.0.0-NAK`，创建于 2026-11-14T12:29:09Z，最后一次发布于 2026-11-14T12:40:07Z，现为草稿）有四个资产：`ocse-3.0.0-NAK.iso`（5,040,128 字节）、`opencube-3.0.0-NAK.iso`（4,210,688 字节）、`OpenCubeOS-3.0.0-NAK-update.tar.gz`（1,402,867 字节）、`OpenCubeOS-src-3.0.0-NAK.zip`（6,088,727 字节），均在 2026-11-14 13:30 UTC 上传，状态为 `uploaded`。本包没有删除它，也没有改动它的资产；本包前后两次 Releases API 快照的逐字段比对在 `evidence/wp-11b-fix4/nak-draft/untouched-check.txt`。

2026-12-26 实测（`evidence/wp-11b-fix4/nak-draft/visibility.txt`）：不带凭据的 `GET /releases/tags/v3.0.0-NAK` 返回 404；不带凭据的 `GET /releases?per_page=100` 返回 100 条，其中草稿 0 条；不登录访问 `github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-NAK` 得到的是注释标签的页面（Release 正文短语 0 次、资产下载链接 0 条、被标记的提交 `b51f97219` 2 次），Releases 列表页上指向它的链接 0 条；带所有者凭据按标签查询同样 404，带凭据的列表查询（100 条里草稿 1 条）返回该草稿。

按现有条件记录：`docs/history/3-0-0-nak.md` 与 `docs/zh/history/3-0-0-nak.md` 的版本信息表有“状态”一行（草稿，id、创建时间、资产上传时间）；两个历史索引（`docs/history/index.md`、`docs/zh/history/index.md`）与侧栏在版本名后标注草稿。草稿保留还是发布由维护者决定；状态为已立项（未修）。

### WP-11b_WP-11b-fix4-P3-54-diag-vmkernelpt-output-not-localized-Reserved: `vmkernelpt` 的输出不经翻译表，本包新增的行只有英文

> **问题台账：** `WP-11b_WP-11b-fix4-P3-54-diag-vmkernelpt-output-not-localized-Reserved` | 旧编号：无 | 等级：P3 | 状态：已立项（未修） | 依据：本包收尾时核对语言要求时发现（规约 19：系统内所有字符串必须支持 i18n）：`vmkernelpt` 的 ring-3 半边（`services/diag/src/svc_diag_l1.c`）用 `put()` 写输出，原样拷贝文本、不经翻译——该服务的每一行都如此；本包新增的十行 KI-42 输出只有英文，不在任何翻译表里（`etc/i18n/l0/en.json` 与 `zh.json` 各 1,195 个键，没有这个服务的条目）；内核修复新增的一行 klog（销毁时遇到未标记的表，留在原处）与所有 klog 行一样是英文；翻译它们要在 Release 之后改服务与内核——立项，未修

WP-11b-fix4 收尾时核对“系统内所有字符串必须支持 i18n”时发现。`vmkernelpt` 的 ring-3 半边（`ocos/services/diag/src/svc_diag_l1.c`，`diag_vmkernelpt()`）用本文件的 `put()` 写输出——它只把文本拷进响应缓冲，不调用翻译函数；该服务的其余输出同样如此。`etc/i18n/l0/en.json` 与 `etc/i18n/l0/zh.json` 各有 1,195 个键，没有这个服务的任何一条。

本包在 KI-42 的检查里新增十行输出：七行 `FAIL: KI-42 …`（没有可用帧、`map_page` 失败、页未映射、内核页表被改写、`0x200000` 处的内核数据被改、地址空间销毁后内核页表不同、内核页表里有 USER 叶项）、一行 `KI-42 user map left the kernel page table unchanged`，以及 `kernel 4K tables checked` 与 `USER leaves` 两个计数的标签。它们只有英文。内核修复另新增一行 klog（`core_mm_vmm.c`：销毁地址空间时遇到未标记的页目录项，留在原处并告警），与所有 klog 行一样是英文。

让这些行经过翻译表需要改诊断服务与内核，并重新走发行构建；它们是开发者诊断命令的输出，不影响用户界面。状态为已立项（未修）。

### WP-10d_WP-11b-fix4-P3-55-publish-tools-pass-token-on-curl-command-line-Reserved: 三个发布工具把 Authorization 请求头当作 curl 的进程参数传递

> **问题台账：** `WP-10d_WP-11b-fix4-P3-55-publish-tools-pass-token-on-curl-command-line-Reserved` | 旧编号：无 | 等级：P3 | 状态：已立项（未修） | 依据：本包收尾时读 Token 踟迹扫描的结果发现：仓库里有三个工具把 Authorization 请求头当作 curl 的进程参数传递——`tools/publish_site.py`（站点发布的每一次 API 调用；每次调用期间 Token 都在 curl 进程的参数表里）、`tools/github_release_wp08.sh`（WP08 发布辅助脚本的两处调用，读 `GITHUB_TOKEN`）与 `tools/gen_history_docs.py` 的用法说明；运行期间同一主机的任何进程都能读到它（本包在单用户的沙盒里；两个本地推送辅助脚本已在 fix3 改为经 git 进程的环境变量传入，旧 KI-WP11B-39）；改成经 curl 的标准输入配置传递请求头是 Release 之后对工具的改动——立项，未修

WP-11b-fix4 收尾时读 Token 踟迹扫描的结果发现。仓库里有三处把请求头写进 curl 的命令行：

- `tools/publish_site.py`：`curl … -H 'Authorization: token ' + TOKEN`。站点发布的每一次 API 调用（读树、写 blob、建树、建提交、改引用、删除）都是一个 curl 进程，Token 在它的参数表里，直到该次调用返回。
- `tools/github_release_wp08.sh`：两处 `curl -H "Authorization: Bearer $GITHUB_TOKEN"`（WP08 的发布辅助脚本）。
- `tools/gen_history_docs.py`：文件头的用法说明里写着 `curl … -H "Authorization: token $T"`。

运行期间同一主机的任何进程都可以从进程参数表里读到请求头；本包在单用户的沙盒里运行，发布期间没有用带参数的 `ps` 一类的命令。两个本地推送辅助脚本在 fix3 已改为经 git 进程的环境变量传入（`GIT_CONFIG_*`，旧 KI-WP11B-39）；这三个仓库内的工具没有改。让请求头经 curl 的标准输入配置（`curl -K -`）或环境传递是对工具的改动，在 Release 之后做。状态为已立项（未修）。

### WP-11b_WP-11b-fix4-P2-56-history-docs-generator-raises-on-unquoted-line-Fixed: 历史页生成器对不以引用标记开头的每一行抛异常

> **问题台账：** `WP-11b_WP-11b-fix4-P2-56-history-docs-generator-raises-on-unquoted-line-Fixed` | 旧编号：无 | 等级：P2 | 状态：已修复 | 依据：本包收尾时写本版的深度页发现：自提交 e22139105 的引用标记修复（第 50 条）起，`tools/gen_history_docs.py` 在 `escape_angle_outside_code` 里对每一行不以引用标记开头的文本抛出 AttributeError——`re.match(...).group(0)` 没有判空——而 Release 正文的行并没有预先加引用前缀，所以生成器写不出任何一个正文的页面；该提交之后没有运行过它（本包的深度页由本地脚本写出，调用同一个函数）；已修复：判断匹配结果，没有标记的行前缀为空；用普通行、引用行、围栏行与代码片段行检查，并把 100 个 Release 生成到工作区临时目录（exit 0，100 页，没有以字面 “&gt;” 开头的行）

WP-11b-fix4 收尾时写本版的深度页发现。提交 `e22139105` 修掉引用标记被转义的缺陷（`WP-11b_WP-11b-fix4-P3-50-…-Fixed`）时，`tools/gen_history_docs.py` 的 `escape_angle_outside_code()` 改成了 `re.match(r'^((?:> ?)+)', line).group(0)`：不以 `>` 开头的行匹配不到，`re.match` 返回 None，`.group(0)` 抛 `AttributeError`。Release 正文的行在进入这个函数时并没有引用前缀，所以生成器对任何正文都在第一行异常退出。那次提交之后生成器没有运行过（本包的深度页由本地脚本写出；本地脚本调用同一个函数时暴露了这一点）。

修复（`tools/gen_history_docs.py`）：先判断匹配结果，没有引用标记的行前缀记为空串，其余逻辑不变。检查：普通行、引用行、围栏行与代码片段行各按预期（引用前缀原样保留，其余尖括号转义，围栏与代码片段内不动）；用 100 个 Release 的 API 记录生成到工作区临时目录，exit 0、写出 100 页、没有以字面 `&gt;` 开头的行。已跟踪的页面没有用生成器重写（它们是手写脚本写出的版本，与生成器的简版输出不同）。状态：已修复。

### WP-11b_WP-11b-fix4-P3-57-download-dictionary-duplicate-key-Fixed: 下载页中文词典把 `dl.arch.sub` 写了两遍

> **问题台账：** `WP-11b_WP-11b-fix4-P3-57-download-dictionary-duplicate-key-Fixed` | 旧编号：无 | 等级：P3 | 状态：已修复 | 依据：本包收尾时发现：提交 2d9ec2c40 把历史下载区的文案在 `website/assets/i18n.js` 的中文词典里写了两遍——`dl.arch.sub` 之下两行相同的内容（对象字面量里的重复键：页面用的是第二行，显示上没有异常）；收尾提交去掉重复的一行并把文案改为六个较早版本；16 个 `dl.arch.*` 键现在在每部词典里各出现一次

WP-11b-fix4 收尾时发现。提交 `2d9ec2c40` 写入历史下载区的文案时，`website/assets/i18n.js` 的中文词典里 `dl.arch.sub` 出现了两行相同的内容——对象字面量里的重复键，运行时后者生效，页面显示不受影响。收尾提交去掉重复的一行，并把文案更新为“六个较早版本”（本版成为当前版本后，上一版 fix3 的 5 个文件也移入历史下载区）；16 个 `dl.arch.*` 键现在在英文与中文词典里各出现一次。已修复。

### WP-11b_WP-11b-fix4-P3-58-naming-rule-numbering-wording-Fixed: 问题命名一章的编号规则表述与台账不符

> **问题台账：** `WP-11b_WP-11b-fix4-P3-58-naming-rule-numbering-wording-Fixed` | 旧编号：无 | 等级：P3 | 状态：已修复 | 依据：本包收尾时发现：提交 bfbbc22cf 写进 `docs/dev/naming-nak.md` 及其中文页的“问题命名”一章把编号写成“按所属/发现这一对里的发现顺序递增”，而台账对每个问题都是按发现工作包的发现顺序编号——第 51、52、55 条的归属分别是 WP-10-audit-p2-fix4、WP-14、WP-10d，编号沿用的是 WP-11b-fix4 序列里的下一个数；收尾提交把规则改写成数据实际的用法（校验器按“所属/发现”这一对检查编号不重复）

WP-11b-fix4 收尾时发现。提交 `bfbbc22cf` 写进 `docs/dev/naming-nak.md`（及中文页）的“问题命名”一章把 `编号` 写成“按所属/发现这一对里的发现顺序递增”。台账对每个问题都是按**发现工作包**的发现顺序编号：第 51、52、55 条的归属分别是 WP-10-audit-p2-fix4、WP-14、WP-10d，编号沿用的是发现工作包 WP-11b-fix4 序列里的下一个数（51、52、55），不是各自这一对里的第 1 个。收尾提交把规则文字改写成数据实际的用法：编号按发现工作包的发现顺序递增，与归属无关；跨补充整改包延续计数；编号不复用，校验器按“所属/发现”这一对检查不重复。规则本身没有变，变的是表述。已修复。

### WP-11b_WP-11b-fix4-P3-59-placeholder-exemption-code-span-Fixed: 占位门禁的一条豁免从来匹配不上页面

> **问题台账：** `WP-11b_WP-11b-fix4-P3-59-placeholder-exemption-code-span-Fixed` | 旧编号：无 | 等级：P3 | 状态：已修复 | 依据：WP-11b-fix2（提交 b4525904c）为 `docs/zh/dev/coding-style.md` 的一句话写的豁免条目从来匹配不上该页面——自代码树恢复起那句话里的标记就带着反引号——门禁只看发行改动过的文件，所以一直没显现；本包动了这个页面（提交 bfbbc22cf）之后它进入检查范围，第一次发行构建（在 f2c49bfcf）停在占位门禁；提交 61991b6af 把反引号写成可选；门禁通过（8 句豁免）

WP-11b-fix2（提交 `b4525904c`）为 `docs/zh/dev/coding-style.md` 里的一句写了一条豁免：前缀是“不写不带 BUG- 编号或工作包引用的”，后面接一个可选空格、`//` 与那个未完成标记词。页面里那句从代码树恢复起就把 `//` 与标记词一起写在反引号里，豁免式里的可选空格后面直接就是 `//`，中间多出的反引号使它匹配不上。门禁只检查发行改动过的文件，这句话所在的页面一直没有进入范围。本包在提交 `bfbbc22cf` 里动了这个页面，它进入范围：第一次发行构建（在 `f2c49bfcf`，`evidence/wp-11b-fix4/release/build-first-gate-fail.txt`）在第 6 步停在占位门禁。提交 `61991b6af` 把反引号写成可选，此后门禁通过（8 句豁免）。已修复。

### WP-11b_WP-11b-fix4-P3-60-bold-markers-render-literal-in-readme-and-known-issues-Reserved: 两份旧文档里的加粗标记在页面上显示成字面的 `**`

> **问题台账：** `WP-11b_WP-11b-fix4-P3-60-bold-markers-render-literal-in-readme-and-known-issues-Reserved` | 旧编号：无 | 等级：P3 | 状态：已立项（未修） | 依据：本包收尾时从本版中文深度页的截图发现（那一处是本包自己的页面，同一个收尾提交里已改掉）：README.md（根文件的英文版及其镜像 docs/root/README.md）的“站点是什么”一节里，一处加粗跨两行源文本、被以“+ ”开头的续行拆成了新的列表项，部署页面上留着一对字面的双星号（由 WP-11b-fix3 的提交 153e60841 引入；中文镜像里没有）；docs/zh/root/KNOWN_ISSUES.md 里四个早于本包的条目在部署页面上留下八对字面的双星号（WP-happy-new-year-2027-P0-11 五处小标题、WP-11a-P2-08 一处、WP-10_WP-11a-P1-13 一处、WP-11a-P2-14 一处），英文根页面没有——收尾的定界符前面是句号或括号、后面直接是字母，或加粗在字母后面包着代码片段；计数方法是去掉代码片段后在部署页面上数，并用 markdown-it（CommonMark）逐块渲染；修补旧文本要改那些行及其翻译记忆里的字符串——立项，未修
WP-11b-fix4 收尾时从本版中文深度页的截图发现（那一处是本包自己的页面，同一个收尾提交里已改掉）。CommonMark 的规则：收尾的双星号前面若是标点，后面必须跟空白或标点才算收尾定界符；中文句号或右括号之后直接接汉字的不算，页面上就显示成字面的星号。另一种情形是加粗的起点紧跟在字母后面、后面又紧接代码片段的反引号，起点不算左定界符。

- `README.md`（根文件的英文版及其镜像 `docs/root/README.md`）：“站点是什么”一节的列表里，以 `+ 12 ush built-ins` 开头的续行被当成新的列表项，一处跨行的加粗被拆开；部署页面上留着一对字面的双星号。由 WP-11b-fix3 的提交 `153e60841` 引入；中文镜像里没有。
- `docs/zh/root/KNOWN_ISSUES.md`：四个早于本包的条目在部署页面上留下八对字面的双星号——`WP-happy-new-year-2027-P0-11-…` 的五处小标题（现象、影响、范围 / 归属、当前处理、后续归属），`WP-11a-P2-08-…`（E835）一处，`WP-10_WP-11a-P1-13-…`（HTTPS）一处，`WP-11a-P2-14-…`（RTC）一处。英文根页面 `docs/root/KNOWN_ISSUES.html` 上没有。
- 计数方法：去掉代码片段后在部署页面上数，并用 markdown-it（CommonMark，与站点同一套定界符规则）逐块渲染核对；本包的条目与本包的页面都能正常渲染。

修补这些行（在收尾的定界符后面加空格，或把括号移到加粗之外）并同步翻译记忆里的字符串，是对早于本包的文本的改动；本包没有动。状态为已立项（未修）。
