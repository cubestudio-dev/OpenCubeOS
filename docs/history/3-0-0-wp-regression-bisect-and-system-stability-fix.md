---
title: "v3.0.0-WP-regression-bisect-and-system-stability-fix — 3.0.0-WP-regression-bisect-and-system-stability-fix"
---

# v3.0.0-WP-regression-bisect-and-system-stability-fix: 3.0.0-WP-regression-bisect-and-system-stability-fix

| | |
|---|---|
| **Version** | `v3.0.0-WP-regression-bisect-and-system-stability-fix` |
| **Date** | 2026-11-29 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-regression-bisect-and-system-stability-fix |
| **Assets** | 4 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### Open Cube OS 3.0.0-WP-regression-bisect-and-system-stability-fix

The regression bisect and system stability package. Two defect classes closed at
root cause, one hardcoded limit removed for good, and the full project history
finally documented.

### The `help -a` panic: a split `sti`/`hlt` pair

`help` and `help -a` crashed with `#GP` at `iretq` roughly 2 times in 10, while
`uname -r`, `ls` and `help -w` never did. They are the only commands that page —
they block in `sys_read` waiting for PgDn.

The blocker was not the scheduler, the TSS or the interrupt frame:

```c
__asm__ volatile("sti");
__asm__ volatile("hlt");     /* two separate statements */
```

Splitting them lets the compiler place code between them. After `sti` the timer
IRQ can preempt: the scheduler switches the task out and back, and `hlt` then runs
with the syscall's stack context already swapped underneath it — which is exactly
the `SS=0` / wild `CS` fault at `iretq`.

Fused into the standard idle idiom:

```c
__asm__ volatile("sti; hlt" ::: "memory");
```

Enabling interrupts and sleeping become one atomic step. **Measured: `help -a`
50 consecutive runs, 0 panics** (the criterion asked for 20).

&gt; A note worth recording: the earlier `PAGER=off` experiments were invalid.
&gt; `sendkey P` does not shift, so `export PAGER=off` was typed as lowercase and the
&gt; variable was never set (the `env` dump showed `=off` — empty name). Every one of
&gt; those runs still took the paging path. Typing it as `shift-p` is what isolated
&gt; `sys_read` in the first place.

### Boot time: 6.9 s → 1.4 s

Measured from the serial transcript's own timestamps, first line to the `ush`
prompt. Per-stage instrumentation put **2055 ms of the 6.9 s in
`nic_svc_probe_all()` alone**.

Cause: `driver_pci_find_device` / `find_class` / `find_class_mask` each walked all
256 buses × 32 devices × 8 functions = 65,536 config reads, and every read is one
VM exit under QEMU/VMware. Nine NIC families probe in sequence and call those
helpers a dozen times over; `nic_probe_other` alone walked the bus for 1040 ms.

Buses that answer `0xFFFFFFFF` are now recorded as empty and skipped by every
later walker:

| | before | after |
|---|---|---|
| `nic_svc_probe_all` | 2055 ms | **10 ms** |
| `net_init` | 2120 ms | **31 ms** |
| boot to `ush>` | 6909 ms | **1416 ms** |

### OCBL printed every number as NUL on a disk boot

```
boot drive: 0x        stage1 CS: 0x
stack at 0x
[b2a] hd 0x80 LBA0:                 sig=
```

The surrounding text was fine, which made it look like a serial problem. It was
not — `od` on the transcript shows the bytes really are `\0`. `ocbl-install`
wrote a **truncated core**, so `.rodata` (the hex digit table among it) never
reached the disk and every digit lookup returned 0.

The cap was a hardcoded 40960 B in `ocse/ocse_inst.c` against an OCBL image that
is now 44544 B. This is the second time that constant bit: it was 32768 B until
WP06f, when the core outgrew it and the installed disk booted with **zero** serial
output at all. A fixed number cannot track a growing core, so the read now asks
the filesystem for the size and is bounded only by the real buffer.

Verified end to end — a fresh install reports `core 86 sectors` (it had been 79),
and the installed disk prints:

```
flavor: mbr  boot drive: 0x80  stage1 CS: 0x0000
stack at 0x0008D490
[b2a] hd 0x80 LBA0:FAFC31C08ED0BC00 sig=AA55
```

### Full history archive

The website's history page now covers the entire project — **98 entries** from
WP-01 (2026-09-17) to this release — paginated ten per page, each linking to its
own GitHub Release. The seven pre-release packages predate the first GitHub
Release (2026-09-28) and were reconstructed from the archaeology archive: each
ISO booted under QEMU 10.2.1 and screenshotted, each source tree diffed against
its predecessor.

The Docs center gains a **History** section with a page per package: what it
added, what it fixed, at least two real screenshots of that exact ISO, the
extension interfaces it introduced (numbered as the source numbers them), and its
known technical debt.

`CONTRIBUTING.md` now makes the history surfaces part of every release, with two
hard rules: screenshots must be real, and history may never be invented.

### Acceptance

| Gate | Result |
|---|---|
| `make all` | 0 errors / 0 warnings |
| Regression | 31/31 |
| Strict matrix | BOTH TRACKS GREEN |
| dhtest | 5/5 |
| `help -a` × 50 | 0 panics |
| Boot time | 1.4 s |
| OCBL disk-boot numbers | correct |
| History page | 98 entries, paginated, linked, unified footer |
| Docs history section | 7 archive pages, 2+ real screenshots each |

## 扩展接口

该 Release 的原始正文中提到了以下接口相关内容：

- extension interfaces it introduced (numbered as the source numbers them), and its

## Assets

- `ocse-3.0.0-WP-regression-bisect-and-system-stability-fix.iso` — 5,056,512 B
- `opencube-3.0.0-WP-regression-bisect-and-system-stability-fix-src.zip` — 7,565,449 B
- `opencube-3.0.0-WP-regression-bisect-and-system-stability-fix-update.tar.gz` — 1,439,458 B
- `opencube-3.0.0-WP-regression-bisect-and-system-stability-fix.iso` — 4,255,744 B

---

[← 返回历史大区索引](./index)
