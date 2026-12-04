---
title: 3.0.0-WP-regression-bisect-and-system-stability-fix
---

# 3.0.0-WP-regression-bisect-and-system-stability-fix

> **中文**：回归二分溯源与系统稳定性修复。
>
> **这不是当前版本。** 本页记录的是该里程碑本身；当前发布版本请见
> [3.0.0-WP-09b-peripheral-controllers-implementation](/history/3-0-0-wp-09b-peripheral-controllers-implementation)。
>
> **Not the current release.** This page records that milestone only. For the
> current release see
> [3.0.0-WP-09b-peripheral-controllers-implementation](/history/3-0-0-wp-09b-peripheral-controllers-implementation).

| | |
|---|---|
| **Version** | `3.0.0-WP-regression-bisect-and-system-stability-fix` |
| **Date** | 2026-11-29 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-regression-bisect-and-system-stability-fix |
| **Assets** | 4 (ISO, OCSE ISO, source zip, update tarball) |
| **Build number** | 539 |

## What this release added

- **Full project history archive**: 107 entries on the website, paginated, each
  linking to its own release.
- **Docs history section**: one page per version — this one included.
- **`CONTRIBUTING.md` release-history discipline**: the three history surfaces
  are now part of every release, with two hard rules (screenshots must be real,
  history may never be invented).

## What this release fixed

### The `help -a` panic

`help` and `help -a` crashed with `#GP` at `iretq` about 2 times in 10, while
`uname -r`, `ls` and `help -w` never did — they are the only commands that page,
blocking in `sys_read` waiting for PgDn. The blocker was not the scheduler, the
TSS or the interrupt frame:

```c
__asm__ volatile("sti");
__asm__ volatile("hlt");     /* two separate statements */
```

Splitting them lets the compiler place code between them. After `sti` the timer
IRQ can preempt, the scheduler switches the task out and back, and `hlt` then runs
with the syscall's stack context already swapped underneath it — exactly the
`SS=0` / wild `CS` fault at `iretq`. Fused into `asm volatile("sti; hlt" ::: "memory")`
it is **50/50 clean**.

### Boot time 6.9 s → 1.4 s

`driver_pci_find_device`/`find_class` walked all 256 buses × 32 devices ×
8 functions = 65,536 config reads per call, one VM exit each.
`nic_svc_probe_all()` alone spent 2055 ms. Buses that answer `0xFFFFFFFF` are now
recorded as empty and skipped:

| | before | after |
|---|---|---|
| `nic_svc_probe_all` | 2055 ms | 10 ms |
| `net_init` | 2120 ms | 31 ms |
| boot to `ush>` | 6909 ms | 1416 ms |

### OCBL printed every number as NUL on a disk boot

`ocbl-install` wrote a truncated boot core: a hardcoded 40960 B cap against a
44544 B image, so `.rodata` (the hex digit table among it) never reached the
disk. Every digit lookup returned 0 — text was fine, numbers were `\0`. The read
now asks the filesystem for the size. A fresh install reports `core 86 sectors`
(it had been 79).

## 扩展接口

本版本未新增 L1 扩展接口。它修复的是既有实现的缺陷，并扩大了发布与文档的
可追溯性。

## Known issues

- `help -a` paging relies on the fused `sti; hlt`; any future `sys_read` waiter
  must keep the pair atomic.
- The PCI empty-bus cache assumes no hotplug on legacy PCI (true here).

## 中文说明

本版本关闭了两个缺陷类别、消除了一个硬编码上限：`help -a` 的 Panic 根因是
`sys_read` 里被拆开的 `sti`/`hlt` 两条语句；启动耗时通过缓存空闲 PCI 总线从
6.9 秒降到 1.4 秒；OCSE 安装器不再截断引导核心（这正是硬盘引导时数字打印为
NUL 的原因）。

---

[← 返回历史大区索引](./index)
