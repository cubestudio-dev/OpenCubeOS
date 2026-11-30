---
title: "v3.0.0-WP-l1apps-merge — 3.0.0-WP-l1apps-merge"
---

# v3.0.0-WP-l1apps-merge: 3.0.0-WP-l1apps-merge

| | |
|---|---|
| **Version** | `v3.0.0-WP-l1apps-merge` |
| **Date** | 2026-11-15 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-l1apps-merge |
| **Assets** | 4 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

The merged-app release: 200+ scattered commands gained an
intent-based front door, and the documentation was rewritten from
scratch for the era.

### The 8 merged mega-apps

`update`, `disk-tool`, `net-tool`, `sound-tool`, `files`, `sysdiag`,
`hwinfo`, `power` - each one app with three doors:

- **no arguments** - the intent wizard: single-key menus,
  auto-detection, cross-domain repair (the `update` wizard fixes a
  missing IP through DHCP and a missing A/B disk through
  `lsblk` + `abdisk` before it ever checks for updates), retype +
  bare-y double confirmation on every destructive path, fully
  bilingual (`lang zh` switches the whole wizard live).
- **`direct <op> [args]`** - explicit verbatim passthrough.
- **`<op> [args]`** - classic dispatch: the historical command
  spelling, byte-identical output.

Zero functionality loss: all 276 historical commands stay
registered (interface freeze; the regression gate enforces the
floor) - the registry now counts **284 programs** (+ the 12 ush
built-ins = 296 commands).

### What shipped

- `ocos/interface/wizard_lib.h` - the shared wizard primitives
  (L1SVC capture, anchor probing, READLINE asks, single-key menus,
  y/N confirms).
- 8 app folders under `ocos/l1apps/` (update replaced in place) +
  bilingual i18n resources for each.
- `help -w` grows the leading **mega** group (the 8 apps), l0 i18n
  keys for it.
- The update wizard's 5-step chain: network -&gt; A/B disk -&gt; DNS
  (host parsed from the live `config get update_url`) -&gt; check
  (up-to-date exits OK) -&gt; confirmed install + confirmed reboot.
- Guarded destructive paths: mkfs.*, abdisk, install, rm, the power
  actions (wizard only - classic/direct stay verbatim for scripts).

### Documentation, rewritten from scratch

- **User manual** (en + zh): the 8-app surface map, the new
  mega-apps guide, getting-started through the wizards, honest
  command surfaces everywhere (`ush>` prompt era, 284-command
  registry).
- **Developer set** (en + zh): the ring-3 app development guide -
  app anatomy, the L1SVC surface map with the output-anchor
  contract, the wizard library, a complete writing-an-app tutorial,
  service family pages rewritten for the ocos/ tree.
- **Maintainer set** (en + zh): troubleshooting through the
  mega-apps, the gh-pages website flow, this release's notes.
- Command reference pages regenerated from the live registry
  capture (292 pages, en + zh, the 8 mega-app pages included).
- `tools/gen_api_docs.py` modernized: current tree paths
  (ocos/l1apps), the WP06g2 registry row format (`name [tag]
  hint`), serial-echo tolerance, the v1 baseline fallback wired to
  `evidence/v1_command_list.txt`.

### Verification (all real runs on the release tree)

| Gate | Result |
|------|--------|
| `make all` (OC_RELEASE_VERSION=3.0.0-WP-l1apps-merge) | 0 errors, 0 warnings (baseline linker note only) |
| Full regression (`tools/run_fix4_regression.py`) | **31/31** (registry floor: measured 284) |
| SSH E2E (`tools/ssh_g11a_e2e.py`) | **5/5 ALL PASS** |
| HTTPS E2E (`tools/run_fix4_https_e2e.py`) | **8/8** |
| Mega-app smoke (classic dispatch + wizards) | **21/21** |

### Compatibility

- Every historical command name still resolves (freeze enforced).
- `update` with no arguments now opens the wizard; the historical
  bare-`update` online flow is `update direct` (or any argument
  shape, verbatim as before).
- Service output lines are unchanged - the English anchors the
  wizards and scripts probe (`"A/B disk: present"`, `"New version
  available."`, `"DHCP success: IP="`, `"DNS resolution failed"`,
  `"reboot required"`) are part of the contract.


### Website & docs center (close-out)

The documentation center at
[ocos.cubestudio.cn/docs](https://ocos.cubestudio.cn/docs/) is fully
rebuilt from the rewritten `docs/` tree through the restored
website pipeline - no more hand-edited HTML on gh-pages:

- `website/` build pipeline restored into the repo: `build.sh` +
  the VitePress source recovered from the pre-NAK snapshot and
  brought current for the mega-app era (sidebar: the mega-apps
  page, the ring-3 app guide with app-anatomy / wizard-library /
  writing-apps, the OCIRE page, the release-notes index,
  292-command labels; `ush>` era descriptions).
- **823 pages (en + zh)** - the encyclopedia rewrite: the four doc
  systems rebuilt from a full-repo scan with zero-omission depth.
  New: system map / full tree map / hidden-mechanisms compendium /
  private headers; L1SVC interface dictionary (all 208 ops) /
  syscall reference (54) / kernel data structures (verbatim C) /
  call chains / debug & crash handbook / hidden debug interfaces
  (93 test stubs) / writing services; build reference / guard
  scripts / CI gates / tool inventory (117) / disaster recovery;
  296-command function dictionary with hidden-parameter
  annotations / ush reference / error codes (61 errno + panics) /
  all-subsystem error catalog / silent failures. Superseded pages
  removed; link scans: 2678 md + 94704 built links, 0 broken.
- The OTA manual (en + zh) documents the update sources/mirrors
  (official + GitHub raw + jsDelivr, `config set update_url`) and
  the 4 KiB chunked downloader (`DL_CHUNK` /
  `ota_update_download`) - packages far larger than RAM work.
- Full-text search reindexed (CJK-aware tokenizer) and verified.

### Downloads

| Asset | Size | SHA256 |
|-------|------|--------|
| [opencube-3.0.0-WP-l1apps-merge.iso](https://github.com/cubestudio-dev/OpenCubeOS/releases/download/v3.0.0-WP-l1apps-merge/opencube-3.0.0-WP-l1apps-merge.iso) | 4,257,792 | `9ab557bd432c96f9f980747bef6e1d0afd9fa46415087670bd4c714c6c49147b` |
| [ocse-3.0.0-WP-l1apps-merge.iso](https://github.com/cubestudio-dev/OpenCubeOS/releases/download/v3.0.0-WP-l1apps-merge/ocse-3.0.0-WP-l1apps-merge.iso) | 5,089,280 | `9eddea98b437973684bade9861733a8b9909d3ac2980caa5f20d1fc18c17db8a` |
| [OpenCubeOS-src-3.0.0-WP-l1apps-merge.zip](https://github.com/cubestudio-dev/OpenCubeOS/releases/download/v3.0.0-WP-l1apps-merge/OpenCubeOS-src-3.0.0-WP-l1apps-merge.zip) | 6,249,871 | `d986f0b52c0e5585306e302005a8524a2cbbcb8d9011ce8d8ece34c1c9294de7` |
| [OpenCubeOS-3.0.0-WP-l1apps-merge-update.tar.gz](https://github.com/cubestudio-dev/OpenCubeOS/releases/download/v3.0.0-WP-l1apps-merge/OpenCubeOS-3.0.0-WP-l1apps-merge-update.tar.gz) | 1,453,162 | `ab0d3850c5633e3a832920b82c5e857868178310fe7bd73752e5850b65a1fe65` |

OTA install on an existing machine: `update direct` (or the wizard),
source `update.json` on the gh-pages channel (build 455).

### Deployment notes

- main: website pipeline restored (`website/` tree: `build.sh`,
  VitePress source, facade - CI reproducible).
- gh-pages: docs center rebuilt from the rewritten `docs/` tree
  through the restored pipeline; live at
  [ocos.cubestudio.cn/docs](https://ocos.cubestudio.cn/docs/).
- Release asset SHA256 verified three-way (local build = Release
  upload = GitHub digest).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `ocse-3.0.0-WP-l1apps-merge.iso` — 5,089,280 B
- `opencube-3.0.0-WP-l1apps-merge.iso` — 4,257,792 B
- `OpenCubeOS-3.0.0-WP-l1apps-merge-update.tar.gz` — 1,453,162 B
- `OpenCubeOS-src-3.0.0-WP-l1apps-merge.zip` — 6,249,871 B

---

[← 返回历史大区索引](./index)
