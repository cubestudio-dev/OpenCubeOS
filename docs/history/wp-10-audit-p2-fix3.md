---
title: "WP-10-AUDIT_P2-fix3 — WP-10-AUDIT_P2-fix3"
---

# WP-10-AUDIT_P2-fix3: WP-10-AUDIT_P2-fix3

| | |
|---|---|
| **Version** | `WP-10-AUDIT_P2-fix3` |
| **Date** | 2026-10-10 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-AUDIT_P2-fix3 |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

P2 third batch COMPLETE: all 53 items (audit items 107..159, BUG-0242..0294) fixed in 9 groups (G1..G9) + the kernel #UD root-cause fix (sys_fork never set the child rsp0; TSS kept the parent stack top and the two kernel stacks crossed).

**ISO/SRC REBUILT AFTER THE TAG (2026-10-11)**: the previously shipped assets were built BEFORE this tag was created, so `uname` showed the stale string fix2b-24-g6ee810b. The rebuilt assets are byte-different but functionally identical code (same 68eb624 tree); uname now shows WP-10-AUDIT_P2-fix3 (verified on QEMU SeaBIOS and OVMF).

ISO sha256 (rebuilt): f1f3fe85820b4e4f04e82e02f4c4f915735bf58bf9ccbf3af9defd76f0fb4686 (11,446,272 bytes)
SRC sha256 (rebuilt): 60fc5de5e3e3d492e468762af72f9f21dc54e52e6bcf1cd28aedd26e09019199 (2,893,669 bytes)

Apache 2.0. cubestudio-dev &lt;cubestudio@qq.com&gt;

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-AUDIT_P2-fix3-src.zip` — 2,893,669 B
- `opencube-WP-10-AUDIT_P2-fix3.iso` — 11,446,272 B

---

[← 返回历史大区索引](./index)
