---
title: History — the complete version archive
---

# History: the complete version archive

> **版本历史大区**：从 WP-01 到当前发布的完整档案，每一个版本都有实机截图与接口说明。

Open Cube OS started on **2026-09-17** as a 10-file kernel that could paint text on
a framebuffer, and reached a self-installing, networked, multi-filesystem system.
This section documents every one of those steps — not from memory, but from the
artifacts themselves.

## Where the data comes from

Two independent sources, both verifiable:

| Range | Source | How it was recovered |
|---|---|---|
| **WP-01 … WP-07** (2026-09-17 → 2026-09-23) | User-supplied archaeology archive (7 ISOs + 7 source zips) | Each ISO booted under QEMU 10.2.1 and screenshotted; module trees diffed version-to-version; every README's "this release" section read |
| **WP-08a → today** (99 tags) | GitHub Releases API | Tag, name and body taken verbatim from the API; each entry links to its own release page |

Neither range was reconstructed from guesswork. WP-01 to WP-07 predate the first
GitHub Release, **WP-08a on 2026-09-26** — exactly why the archive had to be
supplied as files. WP-08a itself is documented below because it is the point
where the project went public.

## The seven archived packages

Each page contains: what was added, what was fixed, at least two real screenshots
of that exact ISO running, the foundation it laid, the extension interfaces it
introduced, and its known technical debt.

| Package | Date | Theme |
|---|---|---|
| [WP-01](./WP-01) | 2026-09-17 | Boot, framebuffer and text rendering |
| [WP-02](./WP-02) | 2026-09-18 | Interrupts, timer and keyboard |
| [WP-03](./WP-03) | 2026-09-18 | Physical memory, virtual memory and the kernel heap |
| [WP-04](./WP-04) | 2026-09-19 | Preemptive scheduler, sync primitives and ring-3 userspace |
| [WP-05](./WP-05) | 2026-09-20 | ATA, FAT32, VFS and ramfs |
| [WP-06](./WP-06) | 2026-09-21 | Network stack and PCI enumeration |
| [WP-07](./WP-07) | 2026-09-23 | Block cache, exFAT, ext4, NVMe and partition tables |
| [WP-08a](./WP-08a) | 2026-09-26 | **First public release** — complete syscall set (process & IPC) |

## The interface count over time

The extension API grew in numbered steps, each one recorded in the source's own
`ext_wpN.h` header:

| After | Interfaces | Notes |
|---|---|---|
| WP-01 | 4 | framebuffer, renderer, font engine, console hook |
| WP-02 | 10 | + IRQ, timer, keyboard, exception, console input (x2) |
| WP-03 | 14 | + PMM, VMM, heap, shell command registration |
| WP-06 | 26 | + scheduler/sync/usermode surface, VFS, socket API |
| WP-07 | 32 | + block device, partition table, disk cache |

## After the archaeology

From 2026-09-28 the project published a GitHub Release for every change. The
website's release history at `/history.html` lists all 98 entries with
pagination and a direct link to each release page; this Docs section exists to
give the seven pre-release packages the same depth of documentation.

## 中文说明

本大区覆盖从 2026-09-17 的 WP-01 到当前的完整版本演进。WP-01 至 WP-07 早于
GitHub 的第一次 Release（2026-09-28 的 `WP-08-p2-2`），因此需要从用户提供的
归档包中还原 —— 每个 ISO 都在 QEMU 10.2.1 下实际启动并截图，模块树逐版本对比，
README 的"本版本"章节逐条核对。没有任何一条数据是凭印象写的。

每个版本页面包含：新增内容、修复内容、**该版本 ISO 的两张实机截图**、打下的
基础、引入的扩展接口，以及已知技术债。
