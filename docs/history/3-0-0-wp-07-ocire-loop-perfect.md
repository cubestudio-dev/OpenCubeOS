---
title: "v3.0.0-WP-07-ocire-loop-perfect — 3.0.0-WP-07-ocire-loop-perfect"
---

# v3.0.0-WP-07-ocire-loop-perfect: 3.0.0-WP-07-ocire-loop-perfect

| | |
|---|---|
| **Version** | `v3.0.0-WP-07-ocire-loop-perfect` |
| **Date** | 2026-11-15 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-07-ocire-loop-perfect |
| **Assets** | 4 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Open Cube OS 3.0.0-WP-07-ocire-loop-perfect
============================================

The OCIRE recovery kernel now owns a complete lifecycle loop:
dual independent partitions, verified ESP updates, crash takeover
with interactive rollback, and S3 wake-failure handling.

### What is in this release

**Dual independent partitions (anti-brick by physical isolation)**
The recovery disk carries OCIRE-A (p1, LBA 2048) and OCIRE-B (p2,
LBA 133120) as two REAL 64 MiB FAT32 partitions, each holding a full
recovery environment. OCBL boots from the recovery disk itself and
picks the slot from the OCIREAB1 flags sector at LBA 1024; a try-slot
that fails to load falls back to the other slot in the same boot.

**Secure OTA (strictly manual)**
The new OCIRE `update` command reads
`\EFI\OpenCube\ocire-update.bin` + `.sig` from the real GPT ESP,
verifies the package against the built-in Ed25519 public key
(independent kernel-side implementation), refuses anything forged,
flashes the INACTIVE slot, SHA-256-verifies the read-back and arms
it. No network, no timers - it happens only because you typed it.
Host tooling: `tools/gen_ocire_ed25519.py` (keygen + sign, RFC 8032
reference arithmetic cross-checked against OpenSSL).

**Boot-failure takeover**
Two CONSECUTIVE judged boot failures (the 0x9B000 boot record's
counter) auto-boot OCIRE with the blocking menu:

    [R] Rollback to the previous OCOS version
    [C] Continue and try booting OCOS again

Proven live with /HANGAT=3 + the i6300ESB watchdog: the kernel
really hangs, the hardware really resets, OCBL really judges twice.

**S3/S0ix wake-failure takeover**
`power suspend` (new L1 surface) brackets the real ACPI S3 with the
SLEEP_ARMED flag. A reboot that finds the flag still set records
WAKE_FAILED and raises:

    [W] Wake from sleep failed.
    [R] Rollback to the previous OCOS version
    [C] Try to boot OCOS normally

Proven live: suspend, corrupt the 0x8000 wake trampoline, wake - the
machine resets with SLEEP_ARMED surviving, exactly the dead-wake
scenario.

**New shell surface**: `update`, `ls [slotA:|slotB:]`, `slots`
(EN+zh help).

### Downloads

| Asset | SHA-256 |
|---|---|
| OpenCubeOS-src-3.0.0-WP-07-ocire-loop-perfect.zip | `68df092ddf1d791ee1aa52079380d7df1a32fc7adf04669e06c6bc6479bac7d8` |
| OpenCubeOS-v3.0.0-WP-07.iso | `7f305232f9a0924c6189063fea6709c8443a7f558125301e75c9d0b608e62eb8` |
| OpenCubeOS-recovery-dualslot-v3.0.0-WP-07.img | `f4ceea8194b856c6238341c399e35c9a17113dd4b4171fc010be2109e6918de1` |
| wp07-evidence.zip | `3331281ce9f5a00c7672e812954df4047754b6d3634442e7ea3a9541a280b2c1` |

The recovery image boots as-is in QEMU:

    qemu-system-x86_64 -m 512 -drive file=OpenCubeOS-recovery-dualslot-v3.0.0-WP-07.img,if=ide,index=0,media=disk,format=raw -serial stdio

### Verification matrix (all live, transcripts in wp07-evidence.zip)

- `make all` - 0 errors, 0 warnings
- WP-07 E2E battery - 6/6 (FAT32 ESP mount, forged-signature
  refusal, dual-slot flash + read-back, dead-B fallback, two-failure
  [R]/[C] takeover, real-S3 [W]/[R]/[C] wake menu)
- Regression battery - 31/31
- SSH E2E - ALL PASS; HTTPS E2E - 8/8; dhtest - 5/5
- WP07a boot-state battery S1-S8 - PASS (updated to the two-failure
  routing semantics)
- OCIRE ISO battery - 14/14; dual-boot + isolation - 11/11
- Host Ed25519 vectors (RFC 8032 + tamper cases) - ALL PASS

### Known, declared

- The `make test` host harnesses build-fail on this sandbox since the
  tree restructure (baseline 8a0acc1 identical - stale path remaps in
  `tools/run_host_tests.py`, not a WP-07 regression).
- git smart-HTTP push still GnuTLS-resets here; releases ship through
  the api.github.com commit-replay channel (tree SHAs verified).

Apache 2.0. (c) 2026 cubestudio-dev &lt;cubestudio@qq.com&gt;

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `OpenCubeOS-recovery-dualslot-v3.0.0-WP-07.img` — 135,266,304 B
- `OpenCubeOS-src-3.0.0-WP-07-ocire-loop-perfect.zip` — 7,038,138 B
- `OpenCubeOS-v3.0.0-WP-07.iso` — 4,294,656 B
- `wp07-evidence.zip` — 123,803 B

---

[← 返回历史大区索引](./index)
