---
title: "v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 — 3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1"
---

# v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1: 3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1

| | |
|---|---|
| **Version** | `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1` |
| **Build** | **601 for the assets** (code commit `52a0f600d`: `git rev-list --count` 580, + 21). The tag points at that commit since 2026-12-28; from 2026-12-13 to 2026-12-28 it pointed at the parent `e17890d81`. See "Found, and retro-corrected". |
| **Date** | 2026-12-13 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 |
| **Assets** | 5 (listed below with digests) |

## Summary

A storage package: a real LSI53C895A SCSI initiator backend driven by SCRIPTS programs that the adapter itself executes, VirtIO block on **both** the Modern and the Legacy transports, and a clause-by-clause audit of the pre-existing storage drivers against the official manuals (SBC-3 / SPC-3 / VIRTIO 1.2 / LSI53C895A). Three real defects were found and fixed: the READ CAPACITY(16) CDB field misplacement (`ALLOCATION LENGTH` written into CDB bytes 6..9), no capacity bound in the block hooks, and 64-bit VirtIO queue-address registers written in one 64-bit store. One issue is stated as a hypothesis, not a fix: 1 GiB `scsi_stress` stalls intermittently, and the driver fails closed.

The rework (build 601, commit `52a0f600d`) fixed a real defect of the system itself: `sys_read`, `sys_write` and `sys_write2` handed the ring-3 user buffer to the file system, and the ext4 write path passed it to the block layer, which hands it to the device as a DMA **physical** address. Every full-block write therefore DMA-read the wrong physical page while file size and extent metadata stayed correct. The three syscalls now copy through kernel bounce buffers, which covers every file system at once. The documented `dyn_test` -> `so_test` alias was implemented, and the L1 battery reads 33/33 (`evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out`).

## Found in WP-11b-fix4 (2026-12-26), retro-corrected in WP-11b-fix5 (2026-12-28)

State found on 2026-12-26 and recorded there as a reserved issue (`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree`, old id KI-WP11B-40):

- The tag pointed at `e17890d81`, a site-data commit of the base package (`git rev-list --count` 579) and the parent of the rework commit. The published ISO prints `3.0.0-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 build 601`.
- The Release notes carried the text of the base package: "Verification (build 599)", an L1 battery of 30/33, and a `uname` string without `-fix1`.
- Of the evidence named by the closing report and the commit message of the rework only one file was in the repository, `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out`.

Changes made on 2026-12-28 under the retro-correction authorization of WP-11b-fix5, for this release only:

- The tag moved from `e17890d81` to `52a0f600d`, the commit the assets were built from. Basis: the build number the published ISO prints (count 580 + 21) and the source archive, which equals the archive cut from the tree of `52a0f600d` byte for byte (cut from `e17890d81` it differs in three files and twenty entries).
- The Release notes now state build 601, the two fixes of the rework, the verification table with its records, the known issues of this build with the releases that fixed them, the tag, the five assets and a dated record.
- The five assets were not changed; none was re-uploaded.
- `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/reverify-2026-12-28.txt` holds the results of the same checks, run on 2026-12-28 on the published ISO: ext4 three-file verify bad=0, 309 programs copied and verified, VirtIO concurrency 3/3 PASS, strict boot matrix pc machine BIOS and UEFI GREEN, `dhtest` 5/5. `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/retro-correction-2026-12-28.txt` holds the before and after record of the tag and of the Release.
- The closing report carries a dated erratum.

Two defects of build 601 were met by the re-verification; both predate the release that fixed them:

- About one boot in sixty halts at the first `fork` with a #GP in `copy_user_address_space` (met once in eight boots). `WP-11b-P0-11-fork-gp-pf-recurrence-early-stack-overflow`, fixed in 3.0.0-WP-11b-realtek-wired-nic-fix1.
- On the q35 machine every L1 program answers "command not found"; the two q35 tracks of the strict matrix are RED on this build. `WP-11b-P0-19-q35-pci-testdev-boot-death`, fixed in 3.0.0-WP-11b-realtek-wired-nic-fix2.

## Release notes (verbatim from the GitHub Release)

> Copied unchanged on 2026-12-28 from the Release named above, after the retro-correction of the same day; only the heading levels were demoted so that they nest under this page.

### Open Cube OS 3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1

Storage release: a real LSI53C895A SCSI initiator backend, VirtIO block on **both** the Modern and Legacy transports, and a clause-by-clause audit of every pre-existing storage driver against the official manuals. Build 601 is the rework of the base package on top of these.

#### SCSI / LSI53C895A — real SCRIPTS, not a shim

The SCSI path is driven by SCRIPTS programs executed by the adapter itself:
SELECT+ATN, MESSAGE OUT, COMMAND, DATA, STATUS, MESSAGE IN, then disconnect
and a separate reselection script for the completion handshake. Instruction
encodings follow the LSI53C895A manual (Table 5.1/5.2/5.4). A zero-length
Block Move is never emitted — the manual makes `DBC=0x000000` an
unconditional Illegal Instruction (`DSTAT.IID`).

This targets the 2010-era controllers the work package called for, with
`-device lsi` (the QEMU default `lsi53c895a`) as the reference part.

#### VirtIO block — Legacy is not optional

- **Modern**: PCI capability walk (COMMON / NOTIFY / ISR / DEVICE),
  feature-bit negotiation, split-virtqueue setup and teardown, `DRIVER_OK`
  verification with `FAILED` on refusal.
- **Legacy**: I/O-port BAR0 config access, PFN-based queue setup,
  transitional device ID `0x1001`, native-endian config.

Both transports are exercised at GB scale with byte-exact verification.

#### Three defects of the base package, fixed

1. **READ CAPACITY(16) CDB field misplacement.** `ALLOCATION LENGTH` was
   written into CDB bytes 6..9, which SBC-3 Table 64 defines as `LOGICAL BLOCK
   ADDRESS` bits 39:8, and bytes 10..13 were zeroed. Both tests now compare
   all 16 CDB bytes.
2. **No capacity bound in the block hooks.** An out-of-range LBA became a
   transport error at the device instead of a driver rejection. The SCSI
   and VirtIO hooks use an overflow-safe gate
   (`lba >= sectors || count > sectors - lba`).
3. **64-bit VirtIO queue address registers written in one 64-bit store.**
   VIRTIO 1.2 §4.1.3.1 requires 32-bit wide accesses for 64-bit fields. The
   accessors are two 32-bit accesses each.

#### Two defects fixed by the rework (build 601)

1. **Multi-block file writes stored zeros.** `sys_write`, `sys_write2` and
   `sys_read` handed the ring-3 user buffer to the file system, and the ext4
   write path passed it to the block device as a DMA **physical** address. A
   user process runs on its own page tables, so every full block of a
   multi-block write was taken from the wrong physical page; only the
   sub-block tail was correct. The three system calls now copy through a
   kernel bounce buffer, which covers ext4, FAT32, exFAT, NTFS and ISO9660 at
   once.
2. **`dyn_test` resolved to nothing.** `core_userprog_lookup()` implements the
   documented `dyn_test` -> `so_test` alias. The L1 regression battery reads
   33/33.

#### Audit deliverables

- `inventory-report.md` — pre-existing driver review against SBC-3 / SPC-3 /
  VIRTIO 1.2 / LSI53C895A, with the compliance matrix.
- `manual-verification.md` — every quoted clause with its source line. SPC-4
  is T10-member-only and is **not** cited as a requirement; SPC-3 and the
  Seagate SCSI command reference stand in, and the report says so.
- `scsi-compliance-proof.md` — the static proof that register operations and
  the state machine match the manuals, with its explicit boundary: it proves
  source/manual agreement and nothing about host behaviour.

#### Known issue — stated as a hypothesis, not a fix

1 GiB `scsi_stress` stalls intermittently. The SCSI command layer is complete
(8117/8117 requests closed, zero cancellations, zero phase mismatches), the
SCRIPTS engine is parked on a data move with `DBC` still pending, and the
adapter asserts no interrupt. The unproven leading explanation is a missing
host block-layer aio completion that this QEMU build offers no trace event
for. The driver fails closed (adapter disabled, clean error, no panic, no
silent corruption). Detail in `KNOWN_ISSUES.md`
(`WP-10c-P2-01-scsi-stress-intermittent-stall-lsi-Reserved`) and in
`evidence/wp-10c-storage-scsi-sas-virtio-blk/scsi-compliance-proof.md`.

#### Known issues of build 601, fixed in later releases

- About one boot in sixty halts at the first `fork` with a #GP in
  `copy_user_address_space` (met once in eight boots of the re-verification
  below). Fixed in 3.0.0-WP-11b-realtek-wired-nic-fix1
  (`WP-11b-P0-11-fork-gp-pf-recurrence-early-stack-overflow-Fixed`).
- On the q35 machine every L1 program answers "command not found"; the two
  q35 tracks of the strict boot matrix are RED on this build. Fixed in
  3.0.0-WP-11b-realtek-wired-nic-fix2
  (`WP-11b-P0-19-q35-pci-testdev-boot-death-Fixed`).

#### Verification of build 601

| Check | Result | Record |
|---|---|---|
| L1 regression battery | 33/33 OK, 0 failure | `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out` |
| ext4 multi-block write: `top.elf` (2 blocks), `vi.elf` (5), `ush.elf` (7) | bad=0, byte-identical | `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/reverify-2026-12-28.txt` |
| 309 L1 programs copied onto an ext4 volume and read back | 309 copied, 309 verified | same file |
| VirtIO block, 8 threads: 64 MiB and 4 MiB modern, 64 MiB legacy | 3/3 PASS, zero corruption | same file |
| Strict boot matrix, pc machine, BIOS and UEFI (`-cpu qemu64,enforce -machine vmport=off -boot strict=on`) | both GREEN; `hello` and `uname` ran | same file |
| `dhtest` | 5/5 correctness tests passed | same file |
| Clean build of commit `52a0f600d` (`make all`, 2026-12-28) | 0 errors, 0 warnings | same file |

Every row of the table except the L1 battery was measured on 2026-12-28 on the
published ISO named below. The L1 battery record was written at the rework.

The closing report of the rework
(`docs/reports/WP-10c-storage-scsi-sas-virtio-blk-fix1-结项报告.md`) names
eight serial logs that were never committed to the repository: `conc_run1.log`,
`conc_run2.log`, `conc_legacy.log`, `ext4_309apps_final.log`, `ext4_ls.log`,
`ext4_verify_3files.log`, `strict_fix1.log` and `build_release.log`. The
records in the table are the evidence in the repository.

#### Tag and assets

Tag `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1` points at commit
`52a0f600d`, the commit the assets were built from (`git rev-list --count`
580, + 21 = 601). The source archive equals the archive cut from the tree of
that commit (byte-identical rebuild, 2026-12-28).

| Asset | Bytes | SHA-256 |
|---|---|---|
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso` | 10,176,512 | `5f1cc9c44944daa2cce17cdc0bbdfe67f0e7425c1acb6b27dd5f364d1594c9c4` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1-src.zip` | 17,060,349 | `e49c5f2852e65b37b2612299ee8b1b6ecb01f84e21d12ce2bc01726d1368beba` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1-update.tar.gz` | 1,172,207 | `8ccb56198b47ea5b22ce7a80bcdf8be123716658d5b38788042336ca3d88bb9e` |
| `ocse-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso` | 5,199,872 | `820a8f0dc7f6fe67fb6e416a437e0b1cc3d56e4297bb8e5db14be3cb4c832c8d` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso.sha256` | 125 | `70851068c9a7a4e5b0a357660a69ffbf7d46a25f03fcafb2e0dc7f61a0ee167f` |

#### Retro-correction record (2026-12-28)

- The tag pointed at `e17890d81` until 2026-12-28. That commit is the parent
  of the rework commit (a site-data commit of the base package,
  `git rev-list --count` 579). The tag moved to `52a0f600d`.
- These notes carried the text of the base package until 2026-12-28: build
  599, an L1 battery of 30/33, and a `uname` string without `-fix1`.
- The five assets are the ones uploaded on 2026-12-13. None was re-uploaded.
- The closing report and the history page carry the same record.

#### New L1 commands

`scsi_stress`, `virtio_blk_stress`, `virtio_blk_conc`, `ext4_verify`,
`ext4_joint_stress` — all with en/zh i18n.

#### Upgrade

Use the update tarball, or boot the ISO. The boot loader reports
`3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 build 601`; `uname -a`
reports `Open Cube OS 3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 x86_64`.

## Evidence in this repository

- Closing report of the rework, with its erratum of 2026-12-28: `docs/reports/WP-10c-storage-scsi-sas-virtio-blk-fix1-结项报告.md` (build 601, dated 2026-12-14).
- `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/` (3 files):

  - `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out`
  - `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/reverify-2026-12-28.txt`
  - `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/retro-correction-2026-12-28.txt`

- Audit deliverables of the base package, named in the Release notes, under `evidence/wp-10c-storage-scsi-sas-virtio-blk/`: `inventory-report.md`, `manual-verification.md`, `scsi-compliance-proof.md`.

## Assets (Releases API, read on 2026-12-28)

| Asset | Size (bytes) | SHA-256 (Releases API `digest`) |
|---|---|---|
| `ocse-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso` | 5,199,872 | `820a8f0dc7f6fe67fb6e416a437e0b1cc3d56e4297bb8e5db14be3cb4c832c8d` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1-src.zip` | 17,060,349 | `e49c5f2852e65b37b2612299ee8b1b6ecb01f84e21d12ce2bc01726d1368beba` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1-update.tar.gz` | 1,172,207 | `8ccb56198b47ea5b22ce7a80bcdf8be123716658d5b38788042336ca3d88bb9e` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso` | 10,176,512 | `5f1cc9c44944daa2cce17cdc0bbdfe67f0e7425c1acb6b27dd5f364d1594c9c4` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso.sha256` | 125 | `70851068c9a7a4e5b0a357660a69ffbf7d46a25f03fcafb2e0dc7f61a0ee167f` |

The five assets are the ones uploaded on 2026-12-13; the retro-correction changed neither their content nor their upload. The 125-byte `.iso.sha256` asset names the ISO digest of the table in its first line.

## Screenshots

None. No screenshot was captured or archived for this release; this page references the evidence files instead of substituting a picture from another build.

---

[← Back to the complete version archive](./index)
