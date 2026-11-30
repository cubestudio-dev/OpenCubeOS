---
title: "v3.0.0-WP-fix-critical-security — 3.0.0-WP-fix-critical-security"
---

# v3.0.0-WP-fix-critical-security: 3.0.0-WP-fix-critical-security

| | |
|---|---|
| **Version** | `v3.0.0-WP-fix-critical-security` |
| **Date** | 2026-11-13 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-fix-critical-security |
| **Assets** | 4 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### The security & critical-fix batch (40 P0/P1 defects closed)

All 40 selected P0/P1 items from the audit task list are fixed, each with pre/post evidence:

- **P0 AUD-2a-001**: ring-3 user-pointer validation fence (window bounds + USER-bit page walk + private PDPT[1..3]). Pre-fix, a brk-split supervisor sibling LEAKED kernel heap bytes to the console via sys_write; post-fix all probes return -1 (new `p0leak` regression probe).
- **Kernel core**: #3 task_states flags restore, #4 kthread guard pages (force-split + fail-loud; `crashtest ovf` now panics cleanly), #5 sys_kill reap race (12/12 kill/fork stress rounds), #6 exec-failure address-space leak, #7 execve double-buffer + dynamic PT_INTERP support (dyn_hello/so_test/dlsym_test/pie_test/reloc_test now genuinely run).
- **Network**: #21 TLS un-anchored chains REFUSED by default (`config set tls.insecure 1` opts in - HTTPS E2E 8/8), #22 DNS random txid + full response validation (poison self-test 4/4), #24 RTO-under-cli ARP deadlock (defer + async request), #142 MSS&gt;1480 silent data loss, #20 AML OpRegion bounds.
- **ush/apps**: #31/#32/#33 stack overflows (all bounded; 600-char alias crashed baseline, clean now), #34 editor refuses to save truncated buffers, #35 `write` actually writes, #36 cp/mv same-file guard.
- **Boot/recovery/gates**: #46 OCBL ELF overflow-safe bounds, #47 OCIRE reset-loop break, #63 fresh-log release boot gate, #64 per-section regression assertions (31/31 honest), #65 E2E exit codes, #66 framebuffer machine assertion.
- **Docs/website**: #90/#91/#92/#99/#102/#104/#107 version + asset alignment (SHA256 tables in release notes).
- **Freeze/GUI/installer**: #109/#112 both root mechanisms closed (preemption live, CPU alarm fires, watchdog KILL fires), #110/#130 sys_write2 UTF-8, #111 editor exit clear, #113 OCSE GUI click press-edge latch (REAL PS/2 click proven via QMP), #129 config dialect (aliases + twin-write), #143/#144/#145 OCSE partition/wizard safety.

### Test evidence

- `make all`: 0 errors; 1 pre-existing linker note (OCBL EFI RWX segment, identical on the baseline log)
- QEMU regression gate: **31/31** (incl. the P0 fence probe + the screen-content assertion)
- Host tests: 17 passed, 0 failed (2 openssl-fixture skips)
- HTTPS E2E: 8/8 (incl. default-refusal check) - DNS poison self-test 4/4 - DHCP OK
- kill/fork race stress: 12/12 - dhtest vectors PASS - cryptotest NIST PASS
- SSH E2E: guest-&gt;host auth+exec and host-&gt;guest exec proven (serial evidence in the work log)
- OCSE: T2 PASS, T4 GUI 8/8, T7 regression PASS, ocsecl_b2 fails: none

### Assets (SHA256)

| Asset | Size | SHA256 |
|-------|------|--------|
| opencube-3.0.0-WP-fix-critical-security.iso | 4216832 | efd2b9ae4a81f9b195fcd66a8c353f0f24f801873bdca9198613625641428d67 |
| ocse-3.0.0-WP-fix-critical-security.iso | 5048320 | 49e57a55fcc9f9dbe4ff788ec1b019ce2a6bb288e749ceb448a3b2ce289509c3 |
| OpenCubeOS-src-3.0.0-WP-fix-critical-security.zip | 6027453 | 10f16c94fcb7ce2ed7d11b325ac02de9f6e739727e5facd95253a83dfc38a8a2 |
| OpenCubeOS-3.0.0-WP-fix-critical-security-update.tar.gz | 1415802 | 41d21e16be837b03b891322209af3ffe4b78a9227e097b31ce87261536f56a62 |

Full per-item evidence: the private repo's TASK_LIST.md changelog and the commit messages (6d69e787, 89d76dd6, 62f1aab1, 0c6cb555, 0127fb1a, 49a63954).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `ocse-3.0.0-WP-fix-critical-security.iso` — 5,048,320 B
- `opencube-3.0.0-WP-fix-critical-security.iso` — 4,216,832 B
- `OpenCubeOS-3.0.0-WP-fix-critical-security-update.tar.gz` — 1,415,802 B
- `OpenCubeOS-src-3.0.0-WP-fix-critical-security.zip` — 6,027,453 B

---

[← 返回历史大区索引](./index)
