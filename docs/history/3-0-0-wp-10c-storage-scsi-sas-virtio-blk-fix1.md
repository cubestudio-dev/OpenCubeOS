---
title: "v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 — 3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1"
---

# v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1: 3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1

| | |
|---|---|
| **Version** | `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1` |
| **Build** | **601 for the assets** (code commit `52a0f600d`: `git rev-list --count` 580, + 21; the closing report's ISO SHA-256 equals the digest of the Release's ISO asset). The tag points at `e17890d81`, the parent of that commit. The Release body names build 599 - see "Found while writing this page". |
| **Date** | 2026-12-13 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 |
| **Assets** | 5 (listed below with digests) |

## Summary

A storage package: a real LSI53C895A SCSI initiator backend driven by SCRIPTS programs that the adapter itself executes, VirtIO block on **both** the Modern and the Legacy transports, and a clause-by-clause audit of the pre-existing storage drivers against the official manuals (SBC-3 / SPC-3 / VIRTIO 1.2 / LSI53C895A). Three real defects were found and fixed: the READ CAPACITY(16) CDB field misplacement (`ALLOCATION LENGTH` written into CDB bytes 6..9), no capacity bound in the block hooks, and 64-bit VirtIO queue-address registers written in one 64-bit store. One issue is stated as a hypothesis, not a fix: 1 GiB `scsi_stress` stalls intermittently, and the driver fails closed. Three L1 commands were added: `scsi_stress`, `virtio_blk_stress`, `virtio_blk_conc`.

The rework (build 601, commit `52a0f600d`) fixed a real defect of the system itself: `sys_read`, `sys_write` and `sys_write2` handed the ring-3 user buffer to the file system, and the ext4 write path passed it to the block layer, which hands it to the device as a DMA **physical** address. Every full-block write therefore DMA-read the wrong physical page while file size and extent metadata stayed correct. The three syscalls now copy through kernel bounce buffers, which covers every file system at once. The documented `dyn_test` -> `so_test` alias was implemented, and the L1 battery reads 33/33 (`evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out`).

## Found while writing this page (2026-12-26), stated as found

- The Release body below is the text of the **base** package: it says "Verification (build 599)", an L1 battery of 30/33, and a `uname` string of `3.0.0-WP-10c-storage-scsi-sas-virtio-blk build 599` (without `-fix1`).
- The five current assets were uploaded on 2026-12-13 18:37 UTC (API `created_at`), and the closing report of the rework `docs/reports/WP-10c-storage-scsi-sas-virtio-blk-fix1-结项报告.md` is dated 2026-12-14: version string `3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1`, **build 601**, and the ISO SHA-256 that the report records equals the digest of the ISO asset today.
- **The tag does not point at the source of its own assets.** `v3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1` is a lightweight tag on `e17890d81` (a site-data commit of the base package, `git rev-list --count` 579), which is the **parent** of the fix1 code commit `52a0f600d` (count 580; + 21 = 601). The site data at the tagged commit still names build 599 and a different ISO digest (`92faf15a…`).
- Only one evidence file of the rework is in the repository, `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out` (ends with `summary: 33/33 OK, 0 failure(s)`; the Release body's 30/33 belongs to build 599). The logs that the closing report and the commit message name - `ext4_verify_3files.log`, `ext4_309apps_final.log`, `conc_run1.log`, `conc_run2.log`, `conc_legacy.log`, `ext4_ls.log` - were never committed.
- Neither the tag nor the Release body was changed while writing this page. Both findings are recorded in `KNOWN_ISSUES.md` (`WP-10c_WP-11b-P2-40-wp10c-fix1-tag-release-assets-disagree-Reserved`, old id KI-WP11B-40) and left for the maintainer to decide on.
- Registered in WP-11b-fix4 (2026-12-26) as reserved, not fixed. The facts above were rechecked there: the Releases API (read-only), git, and the published ISO - booted, `OCBL 3.0.0 boot loader (3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1 build 601)`, `uname -a` naming `3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1`; its SHA-256 equals the digest of the asset (`evidence/wp-11b-fix4/wp10c-fix1/`). The tag, the Release body and the assets were not touched; whether to move the tag, correct the body or add the evidence is the maintainer's decision.

## Release notes (verbatim from the GitHub Release)

> Copied unchanged on 2026-12-26 from the Release named above; only the heading levels were demoted so that they nest under this page.

### Open Cube OS 3.0.0-WP-10c-storage-scsi-sas-virtio-blk

Storage release: a real LSI53C895A SCSI initiator backend, VirtIO block on
**both** the Modern and Legacy transports, and a clause-by-clause audit of
every pre-existing storage driver against the official manuals.

### SCSI / LSI53C895A — real SCRIPTS, not a shim

The SCSI path is driven by SCRIPTS programs executed by the adapter itself:
SELECT+ATN, MESSAGE OUT, COMMAND, DATA, STATUS, MESSAGE IN, then disconnect
and a separate reselection script for the completion handshake. Instruction
encodings follow the LSI53C895A manual (Table 5.1/5.2/5.4). A zero-length
Block Move is never emitted — the manual makes `DBC=0x000000` an
unconditional Illegal Instruction (`DSTAT.IID`).

This targets the 2010-era controllers the work package called for, with
`-device lsi` (the QEMU default `lsi53c895a`) as the reference part.

### VirtIO block — Legacy is not optional

- **Modern**: PCI capability walk (COMMON / NOTIFY / ISR / DEVICE),
  feature-bit negotiation, split-virtqueue setup and teardown, `DRIVER_OK`
  verification with `FAILED` on refusal.
- **Legacy**: I/O-port BAR0 config access, PFN-based queue setup,
  transitional device ID `0x1001`, native-endian config.

Both transports are exercised at GB scale with byte-exact verification.

### Three real defects found and fixed

1. **READ CAPACITY(16) CDB field misplacement.** `ALLOCATION LENGTH` was
   written into CDB bytes 6..9, which SBC-3 Table 64 defines as `LOGICAL BLOCK
   ADDRESS` bits 39:8, and bytes 10..13 were zeroed. A device would have seen
   `LBA=32` with an allocation length of `0`. Latent only because no &gt;2 TiB
   test disk was available; the two tests that should have caught it asserted
   the buggy byte layout instead, so both now compare all 16 CDB bytes.
2. **No capacity bound in the block hooks.** An out-of-range LBA became a
   transport error at the device instead of a driver rejection. Both the SCSI
   and VirtIO hooks now use an overflow-safe gate
   (`lba >= sectors || count > sectors - lba`).
3. **64-bit VirtIO queue address registers written in one 64-bit store.**
   VIRTIO 1.2 §4.1.3.1 requires 32-bit wide accesses for 64-bit fields; the
   MAY clause only permits accessing the halves independently. The accessors
   are now two 32-bit accesses each, and the single-shot forms are gone.

### Known issue — stated as a hypothesis, not a fix

1 GiB `scsi_stress` stalls intermittently. What is provable: the SCSI command
layer is complete (8117/8117 requests closed, zero cancellations, zero phase
mismatches), the SCRIPTS engine is parked on a data move with `DBC` still
pending, and the adapter asserts no interrupt. The leading — **unproven** —
explanation is a missing host block-layer aio completion that this QEMU build
offers no trace event for. The driver fails closed (adapter disabled, clean
error, no panic, no silent corruption). Full detail in `KNOWN_ISSUES.md`
and `evidence/wp-10c-storage-scsi-sas-virtio-blk/scsi-compliance-proof.md`.

### Audit deliverables

- `inventory-report.md` — pre-existing driver review against SBC-3 / SPC-3 /
  VIRTIO 1.2 / LSI53C895A, with the compliance matrix.
- `manual-verification.md` — every quoted clause with its source line. SPC-4
  is T10-member-only and is **not** cited as a requirement; SPC-3 and the
  Seagate SCSI command reference stand in, and the report says so.
- `scsi-compliance-proof.md` — the static proof that register operations and
  the state machine match the manuals, with its explicit boundary: it proves
  source/manual agreement and nothing about host behaviour.

### Verification (build 599)

| Check | Result |
|---|---|
| `make -j8 all` clean rebuild | 0 errors, 0 warnings |
| L1 regression battery | 30/33 — identical to historical baselines (`dyn_test`/`test_min`/`test_bss` have no source directory in any release) |
| Strict matrix | BIOS **and** UEFI both GREEN under `-cpu qemu64,enforce -machine vmport=off -boot strict=on` |
| `dhtest` | all derived-secret and hash-length checks PASS |
| VirtIO block | Modern **and** Legacy, GB scale, byte-exact verify |

### New L1 commands

`scsi_stress`, `virtio_blk_stress`, `virtio_blk_conc` — all with en/zh i18n.

### Upgrade

Use the update tarball, or boot the ISO. The version string reported by
`uname` and the boot loader is `3.0.0-WP-10c-storage-scsi-sas-virtio-blk
build 599`.

## Evidence in this repository

- Closing report of the rework: `docs/reports/WP-10c-storage-scsi-sas-virtio-blk-fix1-结项报告.md` (build 601, dated 2026-12-14).
- `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/` (1 file):

  - `evidence/wp-10c-storage-scsi-sas-virtio-blk-fix1/l1_reg_fix1.out`

- Audit deliverables of the base package, named in the Release body, under `evidence/wp-10c-storage-scsi-sas-virtio-blk/`: `inventory-report.md`, `manual-verification.md`, `scsi-compliance-proof.md`.

## Assets (Releases API, read on 2026-12-26)

| Asset | Size (bytes) | SHA-256 (Releases API `digest`) |
|---|---|---|
| `ocse-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso` | 5,199,872 | `820a8f0dc7f6fe67fb6e416a437e0b1cc3d56e4297bb8e5db14be3cb4c832c8d` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1-src.zip` | 17,060,349 | `e49c5f2852e65b37b2612299ee8b1b6ecb01f84e21d12ce2bc01726d1368beba` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1-update.tar.gz` | 1,172,207 | `8ccb56198b47ea5b22ce7a80bcdf8be123716658d5b38788042336ca3d88bb9e` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso` | 10,176,512 | `5f1cc9c44944daa2cce17cdc0bbdfe67f0e7425c1acb6b27dd5f364d1594c9c4` |
| `opencube-3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.iso.sha256` | 125 | `70851068c9a7a4e5b0a357660a69ffbf7d46a25f03fcafb2e0dc7f61a0ee167f` |

The 125-byte `.iso.sha256` asset was downloaded on 2026-12-26: its first 64 characters equal the ISO digest above, and the file's own SHA-256 equals its API digest.

## Screenshots

None. No screenshot was captured or archived for this release; this page references the evidence files instead of substituting a picture from another build.

---

[← Back to the complete version archive](./index)

