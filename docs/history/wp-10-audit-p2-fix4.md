---
title: "WP-10-AUDIT_P2-fix4 — WP-10-AUDIT_P2-fix4"
---

# WP-10-AUDIT_P2-fix4: WP-10-AUDIT_P2-fix4

| | |
|---|---|
| **Version** | `WP-10-AUDIT_P2-fix4` |
| **Date** | 2026-10-11 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-AUDIT_P2-fix4 |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

P2 fourth batch COMPLETE: all 55 items (audit items 160..214, BUG-0295..0349) fixed in 8 groups (G1..G8), every one with before/after code, compile output and a FAIL-before/PASS-after reproduction test.

Highlights: crypto fail-closed paths (ECDSA on-curve check, X25519 all-zero shared secret per RFC 8446, BN bounds before write, zeroed key material on allocation failure); HDA BDL encoding resolved against QEMU v10.0.2 source (dword2 = plain length, dword3 bit0 = IOC) with a runtime spec switch (config hda.bdl=spec) for real ICH silicon; AC97 stop resets the DMA engine via CR.RR (no more ring-tail replay or wedge); SB16 ISA-DMA 128 KiB-boundary + 16 MiB validation; ES1370 volume rewritten for the AK4531 codec (FreeBSD es137x.c reference); IRQ-registration failure no longer brings a device up; nano redraw rebuilt (one repaint + explicit cursor move); echo is a pure text command (quoted &gt; args no longer treated as redirection); sleep means delay (+2.1/+4.1 s measured); checkupdate false alarm fixed (numeric build id + git-describe descendant fallback, 4-scenario QEMU E2E); help -a 176 == 176 static registrations, two-way diff empty; dhtest completes 5/5.

The WP-10-AUDIT_P2-fix3 ISO was REBUILT AFTER its tag (the previously shipped one predated the tag and showed fix2b-24-g6ee810b in uname); the rebuilt fix3 ISO shows WP-10-AUDIT_P2-fix3 and replaced the fix3 Release assets and the site /downloads/ copies.

Gate: regression 28/28 (tools/run_fix4_regression.py) + SSH E2E 5/5 + HTTPS E2E 7/7 (tools/run_fix4_https_e2e.py) + dhtest 5/5 + cryptotest + fstest, 0 errors 0 warnings (-Werror). Boot verified on QEMU SeaBIOS (BIOS) and OVMF (UEFI), uname shows WP-10-AUDIT_P2-fix4 on both.

ISO sha256: 3fbb69a57e02441a62996d62ecdefa5ba21ea4ea3442f00e70e7f2c0ca4b852d (11,454,464 bytes)
SRC sha256: f696064951e48893eacedb52f4e320b3d90d8b330815917e6d917b0b22d823f8 (2,926,443 bytes)

Apache 2.0. cubestudio-dev &lt;cubestudio@qq.com&gt;

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-AUDIT_P2-fix4-src.zip` — 2,926,443 B
- `opencube-WP-10-AUDIT_P2-fix4.iso` — 11,454,464 B

---

[← 返回历史大区索引](./index)
