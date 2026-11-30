---
title: "v3.0.0-WP-fix-p2-p3-cleanup — 3.0.0-WP-fix-p2-p3-cleanup"
---

# v3.0.0-WP-fix-p2-p3-cleanup: 3.0.0-WP-fix-p2-p3-cleanup

| | |
|---|---|
| **Version** | `v3.0.0-WP-fix-p2-p3-cleanup` |
| **Date** | 2026-11-14 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-fix-p2-p3-cleanup |
| **Assets** | 4 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### The P2 cleanup batch (25 P2 defects closed across four batches)

Every selected P2 from the audit task list is fixed, each with pre/post evidence. The 39 GitHub [P1] issues were re-audited: all 39 map exactly to items already struck off in TASK_LIST.md -&gt; **P1 count is zero**.

### Batch A - syscall / pipe / ELF / watchdog / health (public 98d6157)
- **#8**: table-level ELF phdr validation gate `elf64_phdrs_check()` in BOTH exec paths (sys_execve + dynamic PT_INTERP loops); ld.so switch re-gates; load-window bounds. The five dyn-ELF programs pass the 31/31 gate through the new gate.
- **#9**: pipe data-plane race closed - avail check + copy + `read_pos` (and the writer mirror) are ONE cli-atomic window in sys_read / sys_write / sys_write2. p2test pipe probe: 100/100 data + 100/100 EOF.
- **NEW (found by the p2test probe)**: pipe slots were never released - `in_use` now clears when the last end closes; the 100-round probe (MAX_PIPES=32) proves slot reuse.
- **#10**: `user_process_kill(pid)` dead code deleted (dangerous semantics: AS destroyed before EXITED, no fd close, no parent wake).
- **#11**: watchdog WD_POLICY_KILL stale-tid guard (task state checked) + user processes reaped through `user_process_kill_by_tid`.
- **#12**: UTF-8-aware console chunking (`utf8_safe_chunk`) in sys_write/sys_write2 - a CJK glyph is never split across two cli windows. Serial 348/348 intact; VLM framebuffer A/B shows pre-fix glyph fragments vs post-fix uniform rendering.
- **#14**: `read(fd, buf, 0)` returns 0 immediately (POSIX). p2test read0: ret=0 in 0 ms (pre-fix blocked 8 s+).
- **#131**: kernel-health monitor feeds its OWN watchdog slot (registered + ARMED, PANIC 15 s); the system-heartbeat slot is no longer kernel-fed, so an L1 hang is detectable again (#112 root cause).

### Batch B - net stack (public 91919b27)
- **#25**: TCP window-scale shift clamped to &lt;= 14 (RFC 9293); the raw byte was stored unclamped and later used as a shift count (C UB / mod-32 on x86).
- **#26**: server-side handshake hardening - SYN_RCVD ISN from the stack DRBG (`crypto_random`) instead of the constant 1000, and the handshake-completing ACK must cover our SYN-ACK (mirror of the client-side BUG-0209 check).
- **#27**: legacy e1000 TX (QEMU default -device e1000 path) now fails honestly: DD-wait timeout or EC/LC status bits return -1 and count in the new `net_stats_t.tx_errors` field.
- **#28**: FIN-family linger bounded (60 s) - FIN_WAIT_1/FIN_WAIT_2/CLOSING/LAST_ACK no longer leak the 32-slot connection table; progress transitions refresh the deadline.
- **#30**: all five NIC drivers (rtl8169/igb/ixgbe/bcm57xx/e1000e) clamp RX DMA length to their buffer size and recycle the descriptor.

### Batch C - persistence / data safety (public 1709117f)
- **#52**: OCIRE mailbox carries ver + ones-complement checksum (carved from reserved, layout unchanged); reads reject illegal state enums and enforce the checksum; kernel writes and fresh recovery disks stamp ver=1.
- **#54**: `rmpart` gains the BUG-0239-style confirm gate (same data-loss class as mkfs); b2 battery extended with the refused-delete negative case.
- **#132**: the install chain lands everything DURABLY before the completion banner (step-9 flush in ocse_inst_install + ocbl-install flush); b5 battery boots the installed disk after a QEMU SIGKILL - boot core byte-identical.
- **#133**: OCBL FAT12 cross-sector entry reads update the shared cache label (`g_fatc_sec = sec+1`) - the stale label fed wrong-sector bytes into the next FAT chain walk.
- **#134**: OCBL page-table build reads the EBDA base from BDA 0x40E and relocates the 6-page table block when the fixed window would stomp a large EBDA (WP06f machine class).
- **#135**: `lang zh` under a ramfs config now reports honestly (仅内存生效) - persistent flag comes from the actual mount result.
- **#137**: OTA manifest generated from the package's actual members (the cp || true class of silent drops is gone); manifest==contents verified.
- **#138**: src-zip archives the version tag (with a loud dev-cut warning when the tag is absent) + tag-tree file intersection - the "assets re-cut from the tagged tree" promise holds.

### Batch D - Chinese UX / boundary (public 19b24bd7)
- **#40**: vi status bar builds through ONE bounded-append guard (VI_BAR_PUT); the mixed limits could push the NUL one byte past bar[192] and starved the line-number loops. Live: 66-char path + 201-line file renders the complete '1/201' and vi quits clean (structural hardening - the VFS caps path components at ~61 chars).
- **#42**: the eleven dead sub-0x100 ranges in ush's k_gb2312_narrow deleted; table invariant documented (64 ranges remain).
- **#53**: `ocbl_rtc_sleep_sec` bounded (~5M passes/s) - a frozen RTC no longer hangs the failure-notice page; the 8042 reset is reached.
- **#136**: ush help text language no longer frozen at first call - L1 i18n locale probed live per tr_(); help follows `lang` immediately.

### Test evidence (final verification, tag tree)

- `make all`: 0 errors; 1 pre-existing linker note (OCBL EFI RWX segment, identical on the baseline log)
- QEMU regression gate: **31/31** (incl. the five dyn-ELF programs through the #8 gate, the p0leak fence, cryptotest NIST)
- dhtest: **5/5 correctness tests passed** (Oakley Group 1 + group14 fixed-vector truth + determinism + KEX)
- SSH E2E: **5/5 ALL PASS** - guest-&gt;host auth+exec, host-&gt;guest sshd listen+exec (uname -&gt; "Open Cube OS") + capture log (host key loaded from /etc per BUG-0075)
- HTTPS E2E: **8/8** (self-signed refused by default, TLS1.2 handshake, encrypted GET, canonical body, saved body, close_notify, truncation detected) - exercises #25/#26/#28 paths over a real TCP+TLS link
- CI: all four batch commits green (build workflow)

### Assets (SHA256)

| Asset | Size | SHA256 |
|-------|------|--------|
| opencube-3.0.0-WP-fix-p2-p3-cleanup.iso | 4210688 | a4d587f2c82fbf6744739d5743a97f76770dd36bc8a1298c39a06bfcd9789a15 |
| ocse-3.0.0-WP-fix-p2-p3-cleanup.iso | 5040128 | 5214b39b04e071b79a06cadb467f35a94f58f735651ad0ad44f1d3618df0d21e |
| OpenCubeOS-src-3.0.0-WP-fix-p2-p3-cleanup.zip | 6029546 | 4d463a7144a2cdda66677fe66b08792a3df7585f4edeea916561a1534c005985 |
| OpenCubeOS-3.0.0-WP-fix-p2-p3-cleanup-update.tar.gz | 1402058 | e93f95332a46b3d81a3af0c33e494bb9caa8403969fea0c5a88869e30833cca5 |

Three-way SHA: local HEAD == origin/main == the public SHA recorded in the private mirror batch-D commit (19b24bd7).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `ocse-3.0.0-WP-fix-p2-p3-cleanup.iso` — 5,040,128 B
- `opencube-3.0.0-WP-fix-p2-p3-cleanup.iso` — 4,210,688 B
- `OpenCubeOS-3.0.0-WP-fix-p2-p3-cleanup-update.tar.gz` — 1,402,058 B
- `OpenCubeOS-src-3.0.0-WP-fix-p2-p3-cleanup.zip` — 6,029,546 B

---

[← 返回历史大区索引](./index)
