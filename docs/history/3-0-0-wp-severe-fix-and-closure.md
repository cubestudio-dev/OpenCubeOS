---
title: "v3.0.0-WP-severe-fix-and-closure — 3.0.0-WP-severe-fix-and-closure"
---

# v3.0.0-WP-severe-fix-and-closure: 3.0.0-WP-severe-fix-and-closure

| | |
|---|---|
| **Version** | `v3.0.0-WP-severe-fix-and-closure` |
| **Date** | 2026-11-28 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-severe-fix-and-closure |
| **Assets** | 4 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Open Cube OS **3.0.0-WP-severe-fix-and-closure** — the compat-fix and version-rollback package.

The version stem is back where the 3.0.0 phase requires it (`3.0.0-WP-<package>`, no
self-authorized minor/patch jump), the BIOS track boots again under QEMU 10.2.1, the
real-network HTTPS/SSH E2E pass, and `ocos/interface/` is fully NAK-named.

### Version rollback
Every surface is back on `3.0.0-WP-severe-fix-and-closure`: `Makefile` (the single
source of truth), README, `docs/release/`, the four website manifests +
`site-data.js` + the three static pages + `i18n.js` (EN+ZH), and the two generated
version stamps. `git grep '3.0.1'` contains no version strings — the only matches are
the upstream npm `mitt`/`trim-lines` 3.0.1 in `website/package-lock.json` and two
archived evidence PNG filenames. The withdrawn `v3.0.1` tag and Release are deleted.
New rules landed in `CONTRIBUTING.md` (EN) and `docs/zh/root/CONTRIBUTING.md` (ZH):
**Version discipline (3.0.0 phase)** and **Commit and push discipline**.

### BIOS track abort — root-caused
QEMU 10.2.1 aborted (`serial_ioport_write: Assertion 'size == 1 && addr < 8'`) right
after OCBL stage1. OCRMECL handed over a 256-gate **16-byte** IDT at 0x2000, but stage1
still runs in **real mode**, where `int` reads **4-byte** IVT entries: `int 0x15`
(AX=2401, A20) resolved at `0x2000 + 0x15*4 = 0x2054` = gate 5's bytes 4..7 =
`{00 8E 00 00}` → far pointer `0000:8E00`. Live trace (`-d in_asm`) shows exactly that:
`0x7c51` → `0x8e00` → `0x0000` → `0xb80a0` (VGA text memory) with 2941 `#UD` checks;
`-d int,cpu` at `EIP=0x7c51` shows `EAX=0x2401, CS=0000, CR0.PE=0, IDT=00002000`. The
`#UD` storm then wrote a wide value to COM1 and tripped the 16550 assertion.
Fix: OCRMECL saves the firmware's real-mode IDTR and restores it in the move stub
before the far jump; stage1 arms OCRMECL's fault-guard IDT with a `LIDT` taken
immediately before the PE switch, keeping the original protection without extending
the wrong table format into real mode.

### Defects the fixed boot exposed
- **AML Alias / uninitialised dst**: `aml_store_value()` passed an uninitialised stack
  `acpi_value_t` to `aml_val_copy()`, whose first act is `aml_val_clear(dst)` →
  `kfree()` on stack garbage. That was the `#GP` right after kmain stage 1.
- **`sys_execve` bss loops trusted bare PRESENT**: splitting a 2 MiB kernel identity PDE
  installs PRESENT-but-SUPERVISOR child PTEs, so "already mapped" was answered for a
  page user mode can never touch; the loop skipped the real frame and the first user
  write faulted. That killed `run reloc_test` at `ld.so+0xDD3` (`R_X86_64_COPY` into the
  bss slot). Both loops now require USER+WRITE.
- **Embedded-solib VMA translation** in the wp8b loader: the flat-copied `.so` has
  `p_offset≠p_vaddr` for its RW segment, so table lookups landed 0x1000 off and `.data`
  symbols were rejected. The self-test also read stale hard-coded offsets
  (0x250/0x298 vs the real 0x2c0/0x308). `l1test` is now **14/14**.

### Real-network E2E (no more blaming the sandbox)
- **HTTPS E2E 8/8** with a true TLS 1.2 `DHE-RSA-AES128-SHA256` session: self-signed
  chain refused by default, opt-in accepted, encrypted GET, body=24 saved,
  `close_notify` observed, truncation caught promptly.
- **SSH E2E outbound PASS** (`ssh-auth` + `ssh-exec`, `USERAUTH_SUCCESS`).
- Kernel-side counters: DHCP success (10.0.2.15/24, gw 10.0.2.2, dns 10.0.2.3), ARP
  reply=1 with the gateway cached, ICMP 4/4, `TCP connections: 1`, TX/RX climbing,
  driver TX errors 0.

### interface NAK 0/10 → 10/10
`l1_api_surface.h`, `l1_api_syscall.h`, `l1_svc_ops.h`, `l1_fs_api.h`, `l1_i18n_api.h`,
`l1_i18n_res.h`, `l1_wizard_api.h`, `l1_editor_core.h`, `l1_diag_cmds.h`,
`l1_crt_entry.asm` (9 via `git mv`). 269 include sites rewritten with reference counts
byte-identical to the pre-rename measurement (256/221/16/10/9/4/3/1); zero
`ocos/{services,drivers,kernel}/…` paths reachable from `ocos/l1apps`.

### Also fixed
- `tools/build_release.sh` published a build id **21 lower** than the kernel it
  described (raw `rev-list --count` instead of count+offset). Because the update check
  compares build ids numerically, a release could look like a downgrade to a machine
  running it. The script now reads the offset from the `Makefile`; build = **532**.
- The OCSE installer kernel did not compile on gcc 15
  (`-Werror=unterminated-string-initialization` on a legal 16-char table). One-byte
  widening through the sanctioned vendored-edit channel.
- Test-tooling portability: 37 scripts assumed `OC_TOOLS` is a `dpkg -x` extraction root
  and built `/usr/usr/bin/...` on a system install, so every gate failed with "command
  not found" instead of running. `qemu_runner.py`, `run_fix4_regression.py`,
  `run_fix4_https_e2e.py`, `ssh_g11a_e2e.py` and `test_strict.sh` now detect the layout.
- `/NOSPLASH.TXT` diagnostics switch was dead twice over: the probe returned early on an
  unsettled monitor flag and demanded a 1-byte read of a marker staged empty. With the
  splash on, `boot complete ... OK` and `exception self-test: 3/3` never reach serial.

### Acceptance on the final bytes
| Gate | Result |
|---|---|
| `make all` | 0 errors, 0 warnings |
| Regression | **31/31** |
| Strict matrix | **BOTH TRACKS GREEN** (BIOS + UEFI, `-cpu qemu64,enforce -machine vmport=off -boot strict=on`) |
| `dhtest` | **10 PASS / 0 FAIL** (group14 vectors + 8..256-byte scale sweep; the "hang" was TCG modexp time — 126 s per 1024-bit op, 410 s for 2048-bit) |
| HTTPS E2E | **8/8** |
| SSH E2E outbound | **PASS** |
| `git grep '3.0.1'` | clean of version strings |

### Assets
| Asset | SHA256 |
|---|---|
| `opencube-3.0.0-WP-severe-fix-and-closure.iso` | `f4b20068346c9a972a38a755d3ddc807b8c9bece7914345fb5b8340312e98767` |
| `opencube-3.0.0-WP-severe-fix-and-closure-src.zip` | `0095e072e2caf9279d01f74a30284800217bd2d949289502e0c18bf3e705eb75` |
| `opencube-3.0.0-WP-severe-fix-and-closure-update.tar.gz` | `dbea89027315714dbbfd592d5f6ff2054f74f9cd4b7357030b676312321f3a25` |
| `ocse-3.0.0-WP-severe-fix-and-closure.iso` (dev channel) | `5a48e99982761664b60ae99565176197a0894eb16b3f44d1eb5eddf1b0709413` |

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `ocse-3.0.0-WP-severe-fix-and-closure.iso` — 5,046,272 B
- `opencube-3.0.0-WP-severe-fix-and-closure-src.zip` — 7,498,452 B
- `opencube-3.0.0-WP-severe-fix-and-closure-update.tar.gz` — 1,436,641 B
- `opencube-3.0.0-WP-severe-fix-and-closure.iso` — 4,251,648 B

---

[← 返回历史大区索引](./index)
