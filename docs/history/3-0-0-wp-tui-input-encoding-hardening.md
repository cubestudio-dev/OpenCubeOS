---
title: "v3.0.0-WP-tui-input-encoding-hardening — v3.0.0-WP-tui-input-encoding-hardening"
---

# v3.0.0-WP-tui-input-encoding-hardening: v3.0.0-WP-tui-input-encoding-hardening

| | |
|---|---|
| **Version** | `v3.0.0-WP-tui-input-encoding-hardening` |
| **Date** | 2026-11-20 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-tui-input-encoding-hardening |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### TUI input and encoding hardening

The input/encoding/display hardening batch: five user-reported defects driven to root cause with reproduction evidence on every one, plus the full three-chain sweep behind them. Every fix follows the "standard discipline, no per-platform special-casing" rule.

### 1. TUI entry hiding (registered, unlisted)
The eight legacy TUI sub-launchers (`tui-test`, `tui-hw`, `tui-net`, `tui-sysinfo`, `tui-time`, `tui-drv`, `tui-sys`, `tui-ext`) stay registered and directly executable - only their LISTING is gone: `help` / `help -a` no longer show them, the desktop tree lost the Extensions lab mirror node. Reconciled calibers: 311 registered / 292 listed / 8 hidden (the presentation gates assert both). No code path was removed; the single fact source is the `k_hidden[]` table in `l1_tui_entry_filter.c`.

### 2. The OCIRE space capture
`lang zh` typed as `LANGZH`, every spaced command broken: the PS/2 scan-code decoder indexed a table one entry past its end - the space bar's make code (0x39) fell off and read adjacent memory as the ASCII mapping. Fixed at the table; the six-path matrix (OCIRE and OCOS x serial, PS/2, UEFI) is all green, `LANG ZH`, `LANG EN` and every spaced command included.

### 3. The cross-write UTF-8 TTY
The ush line editor echoed each key event as a one-byte write; a pasted or IME-committed CJK glyph arrives as 3-4 such writes and the console decoded each independently. The TTY now reassembles multi-byte sequences across writes (`core_tty_utf8.c`): receive and echo are byte-exact, `cat` of a UTF-8 file returns the exact sequence, backspace deletes a WHOLE character (the 2-cell wipe on the wire), the 80-cell wrap never splits a glyph, and advance is per-CHARACTER. VLM-read VGA screendumps + raw-byte hexdumps in the evidence. Not in scope (unchanged by design): input methods, a locale system, filename normalization.

### 4. Serial encoding direction (verdict, no code change)
Raw-byte captures of both serial paths: the kernel output is uniformly valid UTF-8, OCBL emits pure ASCII + standard ANSI CSI (the same sequences GRUB's serial menu emits), and the built-in `serial_encoding=gbk` tee converts correctly in both directions. The reported "COM1 garbled output" is the host terminal decoding - the reporter's Windows host runs codepage windows-936 (GBK) reading a UTF-8 stream. Registered, not a code defect.

### 5. The VMware triple-fault fix (five findings, four code fixes)
The delivered `vmware.log` (15 `Triple fault.` events, ~1.24 s per cycle) and boot serial were driven to a full reasoning chain (the verbatim quotes, the crash-phase mapping and the hypothesis matrix are in `evidence/.../vmware/vmware-reasoning.md`):

- **H1** - the OCBL 64-bit core never loaded an IDT: it inherited the firmware's real-mode IVT state, which misdecodes any vectoring in long mode. OCBL now builds its own 256-gate table; the real-mode trampoline swaps the vectoring discipline at every mode boundary. Proven deterministically without VMware: an NMI latched at a breakpoint in pure 64-bit OCBL code kills the pre-fix build and is absorbed by the fixed one.
- **H2** - the El Torito boot drive number is firmware-chosen (the reporter's VMware passes 0x9F, not 0xE0+): the scan never saw the boot CD. Gated on the El Torito flavor now.
- **H3** - the state monitor's EBDA guard read I/O ports instead of the BDA memory word, so it never fired. Fixed by reading the BDA in memory.
- **H4** - the page-table relocation for low-EBDA machines targeted the trampoline's own address and the return path hardcoded CR3. Relocation target moved with a single-source-of-truth publish; the forced-build matrix proves old vs new.
- Plus: CMOS register selects keep the NMI mask set, and the UEFI getkey accepts the CSI-arrow tails OVMF's ConIn can steal.

### 6. The extended sweep
Re-audit of the input/encoding/display chains on the final tree. The BIOS menu's serial keying was dead (the int 14h route never delivers under SeaBIOS) - now reading the 16550 directly, verified live. A regression of this very batch (installing our IDT under UEFI kills OVMF's interrupt-driven drivers) was caught and fixed before shipping - the IDT install is BIOS-flavor only. The OVMF menu input starvation is registered as K-06 with workarounds.

### Assets (SHA256)
| Asset | Size | SHA256 |
|-------|------|--------|
| opencube-3.0.0-WP-tui-input-encoding-hardening.iso | 4399104 | 9f24aaf3ba81ed59d32947ec15836b9143454410d56f8a462bba39c6808754e3 |
| opencube-3.0.0-WP-tui-input-encoding-hardening-src.zip | 7390174 | 4d973125083499c0155886dc8a4b21d326c1a6fe22b78f66f75c49fd83c9b803 |
| opencube-3.0.0-WP-tui-input-encoding-hardening-update.tar.gz | 1514237 | 60d5f7a359f62ff898f782dce8dc3e508783bc544c566f3f3eb0174a22d7fb66 |

The src zip is cut from the tagged tree (the exact source of the shipped binaries); the OTA container carries build-time stamps so its container bytes differ per cut while the payload (kernel ELF, byte-identical to the ISO's) and the manifest digest are stable.

### Test evidence (all on the release build)
- `make all`: 0 errors, 0 compile warnings (1 documented ld RWX note); reproducible-check PASS
- Regression 31/31 (command-count floor 292 - the listed caliber after the hiding); WP-08 gate: 43/43
- dhtest 5/5 + determinism; SSH E2E ALL PASS; HTTPS E2E 8/8
- verify_presentation: ALL CHECKS PASS (dictionary 311/292 calibers, fact source, privacy, exemptions)
- BIOS + UEFI boots of the shipped ISO: banner `3.0.0-WP-tui-input-encoding-hardening` build 478 + ring-3 `ush>` + boot complete
- The space matrix (six paths) and the UTF-8 chain (7/7) re-run green on the final tree
- Evidence: `evidence/wp-tui-input-encoding-hardening/` in the repo

### Known issues
- **K-06** the OCBL menu cannot be driven from the keyboard under OVMF while boot services are live (no input source delivers; the menu auto-boots the default entry after the 10 s countdown). The BIOS flavor's menu is fully keyable. Candidate future fix: a WaitForEvent-based menu loop.
- K-01/K-02/K-03/K-05 carry over unchanged (see KNOWN_ISSUES).

### Quick start
```
qemu-system-x86_64 -m 512M -cdrom opencube-3.0.0-WP-tui-input-encoding-hardening.iso -boot d \
  -display none -serial stdio
ush> lang zh
ush> cat /etc/motd
```

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-3.0.0-WP-tui-input-encoding-hardening-src.zip` — 7,390,174 B
- `opencube-3.0.0-WP-tui-input-encoding-hardening-update.tar.gz` — 1,514,237 B
- `opencube-3.0.0-WP-tui-input-encoding-hardening.iso` — 4,399,104 B

---

[← 返回历史大区索引](./index)
