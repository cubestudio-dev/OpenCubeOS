---
title: WP-08a — Complete syscall set (process & IPC)
---

# WP-08a: Complete syscall set (process & IPC)

&gt; **中文**：完整系统调用集（进程与 IPC）—— 项目的第一个公开 Release。

| | |
|---|---|
| **Version** | `WP-08a` |
| **Date** | 2026-09-26 |
| **Tag commit** | `aca166d` |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-08a |
| **Screenshots** | real QEMU 10.2.1 runs, rebuilt from the `WP-08a` tag |

WP-08a was the **first public release** of Open Cube OS, and the first one to
ship a complete POSIX-shaped system call surface. Everything before it (WP-01
through WP-07) had been developed without published releases; this is where the
project opened its doors.

中文：WP-08a 是 Open Cube OS 的**第一个公开 Release**，也是第一个提供完整
POSIX 形态系统调用面的版本。此前的 WP-01 至 WP-07 都在无公开发布的情况下开发，
从这里开始项目对外开放。

## What this release added

- **Complete syscall set (40 calls)**: `fork`, `exec`, `wait`, `kill`, `signal`,
  `mmap`, `munmap`, `mprotect`, `brk`, `pipe`, `dup`, `dup2`, `sigaction`,
  `sigreturn`, `select`, `poll`, `chdir`, `getcwd`, `ioctl`, `getpid`, `getppid`,
  `exit`, `write`, `write_and_exit`, `open`, `close`, `stat`, `readdir`, `mkdir`,
  `rmdir`, `unlink`, `exit2`, `map_solib`, `read`, `write2`, `readline`, `getc`
- **8 L1 extension interfaces (items 33-40)**
- **7 user-mode test programs**: `hello`, `fork_test`, `exec_test`, `pipe_test`,
  `signal_test`, `select_test`, `mmap_test`
- Apache 2.0 license
- A 12-test regression suite (`WP-08-final` completes it)

## What this release fixed

The WP-08a source tree was squashed into the WP-08b Batch 6 commit, so the tag
points at the earliest available commit (`aca166d`) which carries the WP-08a
state **plus** all WP-08b Batch 6 audit fixes (P0/P1/P2/P3). Booting this tag
therefore reports `WP-08b ready` — that is expected and documented in the release
body, not a mismatch.

## Live screenshots

Both images are `screendump` captures of the **`WP-08a` tag rebuilt from source**
and booted under QEMU 10.2.1 on 2026-11-30 — not a newer build standing in.

![WP-08a boot log](./wp08a-boot.png)

*The boot log reaching `Open Cube OS WP-08b ready` with the `oc>` prompt.*

![WP-08a full command set](./wp08a-cmd.png)

*`help` on the WP-08a build: the complete command surface, including the
filesystem tools (`mkfs.fat32`/`mkfs.exfat`/`mkfs.ext4`, `mount`, `fsck`), the
network tools (`ifconfig`, `ip`, `route`, `ping`, `netstat`, `dhcp`, `dns`,
`wget`) and `ls pci`. This is what "complete syscall set" looks like from the
user's seat.*

## Foundation it laid

The syscall ABI introduced here is the direct ancestor of the 54 syscalls that
ship today. The `fork`/`exec`/`wait` trio, the signal model (`sigaction` +
`sigreturn`) and the `map_solib` dynamic-link hook all survive into the current
tree — later packages widened the surface, they did not replace it.

中文：此处引入的系统调用 ABI 是今天 54 个系统调用的直系祖先。
`fork`/`exec`/`wait` 三件套、信号模型（`sigaction` + `sigreturn`）以及
`map_solib` 动态链接钩子都延续到了当前代码树 —— 后续包只做加宽，没有替换。

## Extension interfaces introduced

- **Items 33-40** (8 new L1 extension points on top of WP-01..WP-07's 32).

## Known issues and technical debt

- The tag resolves to a post-squash commit, so a WP-08a checkout reports the
  WP-08b version string. Reconstructing the true pre-squash WP-08a tree would
  require the original zip, which is no longer attached to the release.
- `select`/`poll` exist but the underlying wait queue is still a simple
  sleep-list; no epoll-style scalable multiplexing.
- `map_solib` maps one fixed shared library; there is no general ELF `DT_NEEDED`
  loader until much later.
- No SMP: every syscall assumes a single CPU.

## 已知问题与技术债

- 该 tag 指向 squash 之后的 commit，因此检出 WP-08a 会显示 WP-08b 的版本串。
- `select`/`poll` 已有，但底层等待队列仍是简单睡眠链表，没有 epoll 式可扩展多路复用。
- `map_solib` 只映射一个固定共享库，通用 ELF `DT_NEEDED` 加载器要到更晚才有。
- 无 SMP：所有系统调用都假设单 CPU。
