---
title: "WP-11-crash_recovery — WP-11-crash_recovery"
---

# WP-11-crash_recovery: WP-11-crash_recovery

| | |
|---|---|
| **Version** | `WP-11-crash_recovery` |
| **Date** | 2026-10-21 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-11-crash_recovery |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Crash recovery: the kernel no longer just dies.

- **Panic capture**: unified kernel_panic_frame - banner + 16-GPR register snapshot + call traceback, serial AND the red VGA console; L1 panic-handler chain (a handler claiming recovery resumes the frame); OC_ASSERT source.
- **Core dump**: oc_dump_hdr_t + register block + kernel-stack window; persisted to /var/crash/core.dump (ramfs or FAT32) or hex-dumped on serial with no filesystem; dumpinfo decodes the header.
- **Crash log**: 32-entry ring (vector/ring/err/rip/rsp/cr2/task/tid/pid + RTC), crashlog command + flush to /var/log/crash.log.
- **Recovery policy**: HALT safe loop or production REBOOT (8042 + 0xCF9) - QEMU-verified panic -&gt; reset -&gt; second boot.
- **Watchdog**: 1 s tick, boot-disarmed (documented decision), crashtest wd drives the real tick path.
- **Kernel-stack overflow**: guard pages on every kthread stack, scheduler rsp bounds check, KERNEL STACK OVERFLOW attribution with the task name (crashtest ovf).
- **Ring-3 SIGSEGV**: shared delivery primitive - a faulting process with a handler gets a real signal (3-delivery ping-pong guard, reset on exec); run sigsegv_test / stackovf / badapp.
- **TUI containment**: a real ring-0 fault inside a guarded TUI page longjmps back to the surviving desktop (Control Panel -&gt; Crash test).
- Commands: crashtest (panic/exc/pf/assert/wd/ovf/dump/policy) + dumpinfo; crashlog completed (224 -&gt; 226). L1 interfaces 138 -&gt; 146.

Acceptance (on this exact ISO): WP-11 E2E 14/14 (tools/wp11_crash_e2e.py), regression 28/28, dhtest, cryptotest, SSH E2E 5/5, HTTPS E2E 7/7, BIOS + UEFI boots, 0 errors / 0 warnings. Boundary stated honestly in KNOWN_ISSUES 15.13 (#DF path records no dump/log entry - destroyed-stack context).

ISO sha256 032dd175cc28b67d82bb5edf8623437d9202012e6191f86f6ce3bf4d77cf5890 (12,294,144 bytes)
SRC sha256 40a32924e4689c7f5e8694fd6a4cc2e0c283cdc572b674191a77de515411d9a4 (3,754,846 bytes)

## 扩展接口

该 Release 的原始正文中提到了以下接口相关内容：

- Commands: crashtest (panic/exc/pf/assert/wd/ovf/dump/policy) + dumpinfo; crashlog completed (224 -&gt; 226). L1 interfaces 138 -&gt; 146.

## Assets

- `opencube-WP-11-crash_recovery-src.zip` — 3,754,846 B
- `opencube-WP-11-crash_recovery.iso` — 12,294,144 B

---

[← 返回历史大区索引](./index)
