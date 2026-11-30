---
title: "wp-audit-01-p1fix3 — WP-AUDIT-01-p1fix3"
---

# wp-audit-01-p1fix3: WP-AUDIT-01-p1fix3

| | |
|---|---|
| **Version** | `wp-audit-01-p1fix3` |
| **Date** | 2026-10-06 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp-audit-01-p1fix3 |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

Open Cube OS WP-AUDIT-01-p1fix3 — remaining 31 P1 audit fixes (BUG-0104..0135; BUG-0106 verified as already fixed by the p1fix2 PRNG rework).

Highlights: A/B update targets the non-booted slot; OTA integer/stack hardening; constant-time EC scalar multiplication and modexp (timing side channels closed; NIST + truth-vector regression green); GPT/NVMe/ATA bounds; write-back cache no longer silently drops data; umount / is now protected with busy detection; sshd blocking accept is Ctrl+C-cancellable (0.1 s); scheduler 100 ms interactive ceiling under CPU load; a real modal vi (NORMAL/INSERT/:w/:q/:wq/:q!); NIC probe dead-code fixes, honest send failures, datasheet-correct ixgbe descriptors, rtl8169 TX EOR, bcm57xx TX reclaim + RX submission (code level per datasheet); virtio-snd capability parsing fixed; HDA volume actually works.

Assets: opencube-wp-audit-01-p1fix3.iso (sha256 8fe3d496...), opencube-wp-audit-01-p1fix3-src.zip (sha256 fe2b45b4..., 2.7 MB). Apache 2.0.

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-wp-audit-01-p1fix3-src.zip` — 2,704,013 B
- `opencube-wp-audit-01-p1fix3.iso` — 11,378,688 B

---

[← 返回历史大区索引](./index)
