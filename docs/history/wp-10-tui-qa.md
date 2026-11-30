---
title: "WP-10-tui-qa — WP-10-tui-qa"
---

# WP-10-tui-qa: WP-10-tui-qa

| | |
|---|---|
| **Version** | `WP-10-tui-qa` |
| **Date** | 2026-10-20 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-tui-qa |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-10-tui-qa: full QA sweep over the unified TUI desktop — 22 confirmed fixes across 9 groups, false positive withdrawn, every gate green.

### Fixes (groups A–I)
- **A** LSI SCRIPTS buffer 16→32 dwords (P1: 56-byte overflow landed in g_exfat_dir_ops); inbound TCP SACK finally mapped into rtx_sacked; DHCP server-id captured from the lease; ACPI _PTS passes the real state + S3 resume replays _WAK; IR SIR defers to an active Bluetooth H4 on COM2
- **B** mkfs.exfat sizes the FAT by fixed-point iteration (old 1-sector FAT overflowed into the cluster heap on &gt;191-sector volumes); fs_exfat FAT bounds; fsck BPB==512 gate + honest FAIL/SCAN-INCOMPLETE/PASS verdicts; GPT fixture CRCs
- **C** cn_add %-Ns width support; capacity carry at 1023.9→"1.1GiB"; test labels renumbered; the ~1400 lines of Chinese twin pages revived through language-aware dispatchers (desktop + tui-hw/net/sysinfo/drv + new Overview node); crash guard became a 4-deep stack
- **D+E** bt event-mask order (all-ones first); wifi test iterates the device table; poweroff/halt/reboot honest verdicts; ush cleanup; ld_so dlsym bounds; so_load rollback
- **F** crypto_x509 root-search dangling pointer (P1: stack-use-after-scope — modern real chains like ISRG Root YR→X1 crashed the TLS trust path; ASAN-reproduced, fixed and re-verified against live github.io/cloudflare chains)
- **G** version recompile trigger: version_gen.h regenerates on version change — incremental builds kept a stale release banner over new code
- **H** serial TUI input P2: the ESC-stash now flushes when the queue drains — after any Esc every subsequent plain key lagged one behind (reproduced live; tui-test 90→93)
- **I** Chinese-rendering screenshot gate: framebuffer pixel verification + zoomed crops + VLM-read of the glyphs

### New test assets
- `tools/wp10_tuiqa_apps_e2e.py` — 34-check deep-drive of all five desktop applications × BIOS/UEFI (Files ops through VFS verified by `ls`, real nano round-trip verified by `cat`, ring-3 ush contained, every control-panel branch, F2 live language toggle)
- `tools/wp10_tuiqa_shot.py` — 4-check framebuffer screenshot gate ×2 + zoomed PNGs

### Gates (this ISO)
make 0 errors 0 warnings · regression 28/28 · tui-test 93/93 · TUI E2E 37/37 ×2 · chinese E2E 21/21 ×2 · desktop-apps E2E 34/34 ×2 · screenshot gate 4/4 ×2 · host suite 18/0/1 (x509 google-chain fixture unreachable in the build sandbox — honest skip; github.io/cloudflare chains verified live) · dhtest 5/5 · priv_test #GP contained · SSH E2E 5/5 · HTTPS E2E 7/7

### Withdrawn / documented
- Withdrawn: l1_wp8cd `kill 128+SIGKILL` (repo-wide exit-code convention, not a defect)
- Documented: wireless RX has no verifiable path under QEMU (KNOWN_ISSUES 15.10)

SHA256: ISO `07288a6a3c9fe82c2ad5fe850f8a5d6065b1e78c7b4ae57f2feeb3c1efe312d3` · update.tar.gz `beab4328958beaf421aaba1a01ab82f686b86797fec5e652e0fc2ce1eccaa7a0`

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-tui-qa-src.zip` — 3,640,406 B
- `opencube-WP-10-tui-qa-update.tar.gz` — 1,020,034 B
- `opencube-WP-10-tui-qa.iso` — 12,236,800 B

---

[← 返回历史大区索引](./index)
