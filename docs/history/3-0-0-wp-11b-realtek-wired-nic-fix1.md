---
title: "v3.0.0-WP-11b-realtek-wired-nic-fix1 — Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix1 (build 642)"
---

# v3.0.0-WP-11b-realtek-wired-nic-fix1: Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix1 (build 642)

| | |
|---|---|
| **Version** | `v3.0.0-WP-11b-realtek-wired-nic-fix1` |
| **Date** | 2026-12-24 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-11b-realtek-wired-nic-fix1 |
| **Assets** | 4 |

> 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### Open Cube OS 3.0.0-WP-11b-realtek-wired-nic-fix1

Build **642** (derived from `git rev-list --count HEAD + 21`, not hand-written).

Supplementary package of 3.0.0-WP-11b-realtek-wired-nic: it closes that release's five known issues, the swapped port lookup its own regression caught, and two swapped XID rows the source-compliance check found. Every number below comes from the evidence under `evidence/wp-11b-fix1/`; the closing report with the root causes is `docs/reports/WP-11b-fix1-结项报告.md`.

### Seven items, each with a measured root cause

1. **KI-WP11B-11 - about one boot in sixty halted in `fork`.** The 32 KiB static boot stack of `core_boot_entry.S` sits directly above the boot page directories. Under the ACPI interpreter's method recursion (1824 bytes per nested level) it reaches 32688 of its 32768 bytes in every instrumented boot - 80 bytes of headroom - and a timer interrupt arriving at that depth pushes its own frames below the stack bottom into page directory #3. In the two instrumented boots that hit, the entries 104 to 152 bytes below the stack bottom held `core_sched_tick+0x2b` and `arch_isr_common+0x27` - return addresses of the timer interrupt path itself. Every later user address space copied the damaged directory, and `fork()`'s page-table walk followed text addresses as if they were page tables. Fix: right after the PMM is up, `kmain` moves to a 128 KiB stack with a guard page below it (`arch_boot_run_on_stack`, `kmain_late()`); the same recursion then leaves 94400 bytes. Not the allocator: two instrumented runs with a shadow of every PMM allocation and free showed no double allocation and no free of an unowned frame.
2. **KI-WP11B-12 - network timeouts counted 1024 Hz ticks against 100 Hz budgets.** `core_timer_ticks()` counted RTC periodic interrupts at 1024 Hz while every tick-based budget computes with `OC_TIMER_HZ = 100`: the stock budgets were ten times shorter than their comments. Ticks are now derived from the millisecond counter (10 ms each, on the PIT and the RTC path alike). Measured against a frozen peer: 1023.96 -&gt; 100.01 ticks per second; ICMP echo wait 1.26 s -&gt; 12.11 s (comment 12.0); ARP resolve 1.26 s -&gt; 13.03 s (12.0); TCP connect 0.33 s -&gt; 3.11 s (3.0); DHCP unchanged (wall-clock ms, the control). No budget constant was changed. The cold-ARP connect of KI-WP11B-13 item 1 disappears with it: 62 of 62 first connects after a NIC mode switch succeeded without a priming ping.
3. **KI-WP11B-15 - `ifconfig` / `netstat` packet counters stayed 0.** The counters were kept on the legacy virtio / e1000 paths only. Registered drivers now count at their choke points (`driver_nic_send*`, `driver_nic_recv*`), driver errors as TX errors. After DHCP, DNS, a ping and a 1 MiB transfer the driver reads `tx=1000 rx=742` and the commands print `TX packets: 1000`, `RX packets: 742`.
4. **KI-WP11B-07 (the supplement's KI-WP11B-13) - VLAN, TX checksum offload, TSO/LRO.** New stack interface `ocos/services/net/interface/svc_net_offload.h` (capability bits, a per-frame TX request and RX report, a VID filter, statistics). Drivers take part through five optional hooks of `driver_nic_ops_ext_t`; whatever the device does not take is completed in software, so the frame on the wire is correct on every path. The RTL8139 C+ mode is emulated by QEMU (revision 0x20) and was verified dynamically: TSO (8192 bytes -&gt; 6 segments at MSS 1460, 4096 -&gt; 8 at MSS 512, sequence numbers continuous), hardware checksums (2003 frames on the wire, none bad), VLAN tag 100 on the wire. A two-guest 802.1Q test over a socket netdev passes all 13 steps three times (hardware tag + strip, VID filters in both directions, software tag + strip). New L1 commands `nic_offload` and `nic_vlan` (316 ring-3 programs now). The RTL8169/8168/8111/8125/8126 families are implemented from the datasheets and source-checked clause by clause (48 clauses, every anchor found); no QEMU model exists for them.
5. **KI-WP11B-14 - SSH on a factory-fresh volume.** WP-11b took it for a TCG budget problem. The real cause: the guest's per-installation host key generation never finished, in any recorded run since BUG-0075 - three defects in the big-integer helpers of `svc_net_sshd.c`, each alone fatal. `be_shr1()` shifted towards byte 0 (every "halve until odd" loop was endless); `rsa_probable_prime()` tested p+1 instead of p-1 (true primes never passed); `rsa_modinv_e65537()` used a step that holds for odd moduli only (phi is even). All three fixed and validated on the host against the compiled functions (805 prime pairs correct, 2 correctly refused). Measured in the guest on build 642: `host key generation took 10570 ms, Miller-Rabin tests p/q: 29/33`, then `listening on port 22` and all five gate checks PASS. The first fix of this package raised the listen budget to 3600 s; that run still timed out after 67 minutes - no budget covers a computation that never ends.
6. **KI-WP11B-17 - found by the fix1 regression, fixed here (the defect came in with WP-11b).** `net_tcp_frame_owned()` read a segment's ports into each other's variable, so the connection-ownership lookup never matched and the frame deferral of KI-WP11B-08 never ran. A 10 ms poll landing between the transmission of a SYN and `our_seq += 1` processed the SYN-ACK against the pre-SYN value and dropped it: `nic_thru: stream N connect FAILED` in about 5 per cent of boots of the 4-stream gate. Ports in the right order, and the deferral limited to the interrupt poll. Forced-window A/B: 3 of 3 boots fail before, 3 of 3 pass after; on the release build under host CPU load 29 real runs of the 4 x 16 MiB gate all pass.
7. **Two rows of the RTL8168CP XID table were swapped against the mainline table - found by the source-compliance check, fixed here.** The mechanical comparison of the table (every clause located in this tree and in its reference source) found XID `0x3c9` mapped to `rtl_hw_start_8168cp_3` where the mainline table has VER_23 = `rtl_hw_start_8168cp_2`, and the second `0x3c8` under mask `0x7c8` the other way round: two chip revisions each ran the other's start configuration. Corrected; it takes effect on real hardware only (no QEMU model).

### What is verified and what is not

Verified dynamically on QEMU's `rtl8139` model only: everything in the gates table. **Every other Realtek family, MSI/MSI-X delivery, the four-queue + RSS path, and the receive checksum verdict (QEMU writes no status bits) are source-reviewed only and 真机待验 (pending verification on real hardware).** For each of them three attempts on different paths are recorded in KNOWN_ISSUES.md with the emulator's verbatim answer. The RTL8168CP XID table had two rows swapped against the mainline table; fixed here (takes effect on real hardware only).

### Gates on the release build (642)

| Gate | Result |
|---|---|
| Four-component build (`make all` + three forced relinks) | **0 errors 0 warnings** |
| L1 regression | **33/33 OK** on the default NIC and on `rtl8139` (a liveness battery: every program ran and the shell answered) |
| Strict start matrix | **BIOS + UEFI both GREEN** |
| Throughput on `rtl8139` | 64 MiB single stream and 4 streams x 16 MiB, **100% byte verification** each |
| HTTPS E2E | **8/8 PASS** |
| SSH E2E, factory-fresh config volume | **5/5 PASS**, host key generated in the guest |
| `dhtest` | 5/5 |
| Upper protocols | DHCP, ARP, DNS (UDP 53), ICMP pass; HTTP: headers received in 3 of 3 runs, body printed in 2 of 3 (KI-WP11B-20) |
| First connect after a NIC mode switch | 62 of 62 (cold ARP, no priming ping) |
| 4 x 16 MiB under host CPU load | 29 runs PASS, 1 boot without a medium |
| 60-boot fork stress | **60 boots x 60 launches, 0 halts**; a second run inside the regression chain: 57 of 60 boots, 3420 launches, 0 halts (3 boots had no programs) |
| Same loop on the previous release (634) | 48 boots: **1 halt** (KI-WP11B-11 reproduced), 1 boot without programs |
| Release build (`tools/build_release.sh --deep`) | **ALL GATES PASSED**, exit 0: clean build with 0 compiler warnings, reproducible check PASS (ELF byte-identical across two clean builds), BIOS + UEFI boot gates PASS, deep regression `31/31 checks passed`, WP-12 watchdog E2E 7/14 KNOWN STALE GATE. The ISO it built is byte-identical to the one every gate above ran on (sha256 `64472c21…7be1c5d`). The deep gate's own log carries `g6_test: failed tests = 1`, which its verdict does not reflect (KI-WP11B-21) |

### Recorded, not fixed (all in KNOWN_ISSUES.md)

- **KI-WP11B-18**: IPv4 UDP datagrams leave without a checksum unless checksum offload is on (allowed by RFC 768; stock).
- **KI-WP11B-19**: on the Q35 machine no L1 program starts ("command not found" for every program although 316 are listed); the previous release behaves the same, and the UEFI boot gate only looks for the shell banner.
- **KI-WP11B-20**: `wget`'s console fallback prints only the body bytes that arrived together with the headers.
- **KI-WP11B-13 items 3 and 4** (stock, unchanged): a boot sometimes comes up without programs (`NO MEDIUM` or `L1 apps: 0`) - 6 of 232 boots of this build on 2026-12-24, 1 of 48 of the previous release in the same loop, 0 of 96 in the re-runs - and a refused connect waits the full 3 s.
- **KI-WP11B-08**: `net_tcp_connect()` still sends the SYN once.
- **KI-WP11B-21** (older than this package, found while reading the release build's gate log): `g6_test`'s T5 (per-process cwd, BUG-0278) fails on every boot from the CD alone - `failed tests = 1` in committed logs since build 605, `failed tests = 0` on 2026-11-28 - and neither regression gate reports it: the deep gate's check accepts any `=PASS=` line of another sub-test, and the L1 battery is a liveness battery. Measured in one boot: the root is the read-only CD (`/ iso9660`), so `mkdir /tmp/g6a` answers `cannot create` and the test stops before its per-process check. BUG-0278 is therefore unverified by this test since build 605, in either direction.

### 中文摘要

补充整改包，关掉 3.0.0-WP-11b 的五个已知问题、它自己的全量回归抓出的一处缺陷，以及源码合规检查抓到的两行互换的 XID 表行，每一项都有实测的根因：

1. **KI-WP11B-11，约每 60 次启动有 1 次在 `fork` 时停机**：32 KiB 静态引导栈在 ACPI 解释器递归最深时只剩 80 字节，定时器中断的帧压进了第三张页目录表；`kmain` 在 PMM 起来后迁移到带守护页的 128 KiB 新栈。120 次启动、7020 次 fork、0 停机；同一循环在上一个版本的 ISO 上 48 次启动 1 次停机。
2. **KI-WP11B-12，超时单位**：按 1024 Hz 计 tick、按 100 Hz 算预算，所有预算比注释短 10 倍；现在 10 ms 一个 tick，没有改任何预算常量。冷 ARP 连接随之消失（62/62）。
3. **KI-WP11B-15，包计数恒为 0**：现在在驱动出入口计数，与驱动自己的计数相等。
4. **KI-WP11B-07（补充规约的 KI-WP11B-13）**：网络栈卸载接口 `svc_net_offload.h`、RTL8139 的 C+ 模式（QEMU 上动态验证：TSO、校验和、VLAN 标签、两客户机 802.1Q 13 步 × 3 次）、RTL8169 家族（逐条源码核对 48 条；QEMU 没有模型，**真机待验**）。新命令 `nic_offload`、`nic_vlan`。
5. **KI-WP11B-14，全新卷上的 SSH**：真正的根因是客户机主机密钥生成永不结束（大整数辅助函数里三处缺陷），全部修复；实测生成 10570 ms 后 `listening on port 22`，门禁 5/5。
6. **KI-WP11B-17，回归抓出**：连接归属查找把端口写反，4 流吞吐门禁约 5% 的启动失败；修复后带主机负载 29 次真实运行全部通过。
7. **RTL8168CP 的 XID 表里两行与主线表互换——源码合规检查抓到，已修正。** 机械比对时发现 XID `0x3c9` 对应 `rtl_hw_start_8168cp_3`，而主线表是 VER_23 = `rtl_hw_start_8168cp_2`，掩码 `0x7c8` 下的第二个 `0x3c8` 反过来：两颗修订各自套用了对方的启动配置。已修正；只在真机上生效（QEMU 没有模型）。

**只验证了 QEMU 有的 rtl8139 模型**；其余 Realtek 家族、MSI/MSI-X、多队列 RSS 与接收校验和判定只做了源码级核对，**真机待验**。

如实记录、未修：KI-WP11B-21（`g6_test` 的 T5 在只从光盘启动时每次都失败，自 build 605 起，两道门禁都没反映；本包发现的，早于本包）、KI-WP11B-18（UDP 不带校验和，协议允许）、KI-WP11B-19（q35 上没有程序能启动，上一版同样如此）、KI-WP11B-20（`wget` 控制台回退只打印与首部同段到达的正文）、KI-WP11B-13 第 3/4 条（偶尔启动没有程序：本构建 232 次启动里 6 次；被拒绝的连接等满 3 秒）。

### Assets

- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix1.iso` - bootable ISO (BIOS + UEFI)
- `ocse-3.0.0-WP-11b-realtek-wired-nic-fix1.iso` - install-environment ISO
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix1-update.tar.gz` - OTA update package
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix1-src.zip` - deterministic source zip

SHA256 digests of the four assets are in the asset digests of this release and on the download page.

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `ocse-3.0.0-WP-11b-realtek-wired-nic-fix1.iso` — 5,326,848 B
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix1-src.zip` — 17,584,419 B
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix1-update.tar.gz` — 1,215,454 B
- `opencube-3.0.0-WP-11b-realtek-wired-nic-fix1.iso` — 10,309,632 B

---

[← 返回历史大区索引](./index)
