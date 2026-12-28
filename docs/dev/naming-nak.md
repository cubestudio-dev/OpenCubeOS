<!-- SPDX-License-Identifier: Apache-2.0 -->
# NAK naming conventions

The 3.0.0 tree is the NAK (network-application-kernel) architecture:
one service kernel (`ocos/`) under ring-3 programs.  Its names follow
rules so that the tree is its own taxonomy and the documentation, the
interface pages and the issue ledger can be derived from the names.
This page collects the rules.  Each rule names where it is stated in
full; the issue naming of the last chapter is stated here and nowhere
else.

## Source files

Counted in the tree of 2026-12-26 (`ls` per directory).

- Kernel: `ocos/kernel/core_<area>_<thing>.c` and `.h`
  (`core_lib_*` 15 files, `core_boot_*` 9, `core_mm_*` 6), `arch/`
  for the architecture layer.
- Drivers: `ocos/drivers/<bus>/drv_<bus>_<device>.c`
  (`drv_net_*` 15 `.c` files, `drv_storage_*` 14, `drv_time_*` 4); a
  driver that serves one of several devices of a family adds the family
  after the bus (`drv_storage_virtio_blk.c`, `drv_storage_scsi_lsi.c`,
  `drv_storage_ata_dma.c`).
- Services: `ocos/services/<name>/src/svc_<name>_<thing>.c` and the
  contract headers of a service under
  `ocos/services/<name>/interface/svc_<name>_<contract>.h`
  (`svc_net_core.c`, `svc_display_ime_engine.h`).  The NAK rule for
  services and drivers - everything is extensible by adding one file -
  and the registration macros are stated in
  [writing-services.md](writing-services.md).
- The ring-3 contract: `ocos/interface/l1_*.h` (`l1_api_syscall.h`,
  `l1_i18n.h`, `l1_svc.h`), listed in
  [environment.md](environment.md).
- Ring-3 programs: `ocos/l1apps/<program>/`.

## Symbols

`<module>_<verb>_<object>` for functions
(`driver_block_flush`, `klog_write`, `mem_vmm_map_page`), static
helpers stay file-local, all-caps constants carry a module prefix
(`OC_MB2_TAG_END`, `VMM_FLAG_PAGE_OWNER`, `SSH_RECV_IDLE_TICKS`), a
flag bit that an owner sets carries its owner in the name
(`VMM_FLAG_PT_OWNER`, `VMM_FLAG_PAGE_OWNER`).  The full chapter is the
"Naming" section of [coding-style.md](coding-style.md).

## Packages, releases and evidence

- A work package is named `WP-<name>` (`WP-11b-realtek-wired-nic`); a
  supplementary package of one is named `<package>-fix<n>`
  (`WP-11b-realtek-wired-nic-fix4`).
- A version is `3.0.0-<package>` (`3.0.0-WP-11b-realtek-wired-nic-fix3`);
  its tag is `v` + the version; the Release is named by the version and
  its assets are named `opencube-<version>.iso`,
  `ocse-<version>.iso`, `opencube-<version>-update.tar.gz`,
  `opencube-<version>-src.zip`.  The versioning rules are in
  [build.md](build.md) and `docs/release/versioning.md`.
- Evidence lives in `evidence/<package>/`; a closing report is
  `docs/reports/<package>-结项报告.md`.
- A problem that an L0 program or a service carries as a number is a
  `BUG-nnnn` (for example `BUG-0279` in the sources); a rule for later
  packages cites its number.

## Issue naming

Every issue ever recorded - a defect, a declared limit, an environment
limit, a record of a false claim, a pending real-hardware check - has
one id.  The id is written:

    WP-<owner>-P<level>-<number>-<slug>-<status>            (found by the owner)

    WP-<owner>_WP-<finder>-P<level>-<number>-<slug>-<status>  (found by another package)

- `owner` - the work-package code the issue belongs to: the package
  that introduced or owns the code when it is named in the record;
  else the package that fixed it; else the package that recorded it.
- `finder` - the package that found the issue; the field is written
  only when it differs from the owner (the double form).
- `level` - `P0` the highest, `P1`, `P2`, `P3` the lowest.
- `number` - two digits, in the order of discovery by the finding
  package, whoever owns the issue (WP-11b found 01 to 43, its fix4
  continued 44 to 60); the count continues across the supplementary
  packages of a package.  A number is never reused; the validator
  checks it per pair of owner and finder.
- `slug` - a short lower-case description with hyphens; it does not
  change.
- `status` - the real-time status, one of the vocabulary below.  When
  the facts change, the status part changes and the id with it; the
  part before the status never changes and is the stable key.

Examples: `WP-11b-P0-42-user-as-shares-kernel-split-page-tables-Fixed`
(owned and found by WP-11b),
`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Fixed`
(owned by WP-10c, found by WP-11b).

### The status vocabulary

| Status | Chinese | Meaning |
|---|---|---|
| New | 新增 | recorded, not yet evaluated |
| Fixed | 已修复 | fixed; the basis names the package and the verification |
| Reserved | 已立项（未修） | registered, not fixed; the basis names the reason or the blocker |
| Unconfirmed | 未确认 | reported, not reproduced |
| RealHW-Pending | 真机待验 | implemented, verified on QEMU only, pending on real hardware |
| Env-Limit | 环境限制 | a limit of the environment (an emulator model, the host), not a defect |
| Open | 未修 | known, unfixed, no registration yet |
| Closed | 已关闭 | closed without a fix: misdiagnosed, retracted, or by design |
| Superseded | 已被取代 | replaced by another issue |

### The ledger is the one data source

`docs/data/issue_ledger.json` holds one row per issue: the id, the
old id (`-` when it never had one), owner, finder, level, number, slug,
status and the basis of the status in English and Chinese.  On
2026-12-29 it holds 151 issues: 131 Fixed, 10 Closed, 6 RealHW-Pending,
3 Env-Limit, 1 Open and none Reserved; 16 at P0, 49 at P1, 42 at P2, 44 at P3;
111 in the single form and 40 in the double form.  The 25 entries that
were Reserved on 2026-12-26 were closed by
3.0.0-WP-11b-realtek-wired-nic-fix5 - 24 as Fixed and one as an
environment limit - and rows 61 to 76 were added.

`KNOWN_ISSUES.md` is generated from the ledger and validated against
it: every issue entry has a heading that starts with its id and a status
line under the heading; the ledger table at the top of the page lists
every issue.  The tool is `tools/audit/issue_ledger.py`:

    python3 tools/audit/issue_ledger.py check            # data, page and translation memory agree
    python3 tools/audit/issue_ledger.py resolve <id>      # old id -> new id, and the reverse
    python3 tools/audit/issue_ledger.py table [--lang zh] # the ledger table
    python3 tools/audit/issue_ledger.py sync              # rewrite the page and the memory from the data

### The old ids stay

An issue that was recorded before the rule keeps its old id in the row
(`old_id`) and in the status line of its entry; `resolve` answers to
both.  The old forms are `KI-WP<n><X>-<nn>` (WP-10c: 1, WP-10d: 8,
WP-11a: 20, WP-11b: 43), `K-nn` (11), `P-nn` (17), `O-nn` (2),
`PA-nn` (4) and the label `06g1-catch-2` (1) - 107 of the 149 rows.
The old id is written in a body only as history; the entry names its
issue by the new id.

### Recording a new issue

1. Append a row to `docs/data/issue_ledger.json` with the next number
   of its owner/finder pair, a slug and the status at the time.
2. Write the entry in `KNOWN_ISSUES.md`: a heading that starts with
   the id, the status line, then the facts (what was seen, the
   measured cause, what was done, what was not verified).
3. Run `tools/audit/issue_ledger.py sync`, then `check`; rebuild the
   Chinese mirrors (`tools/docs/gen_zh_root.py`) and run
   `tools/audit/zh_mirror_check.py`.
4. When the facts change later, change the row's status and basis,
   rename the heading, and run the same commands.  The old id, the
   level, the number and the slug stay as they are.
