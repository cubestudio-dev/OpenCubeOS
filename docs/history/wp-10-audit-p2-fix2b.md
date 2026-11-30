---
title: "WP-10-AUDIT_P2-fix2b — WP-10-AUDIT_P2-fix2b"
---

# WP-10-AUDIT_P2-fix2b: WP-10-AUDIT_P2-fix2b

| | |
|---|---|
| **Version** | `WP-10-AUDIT_P2-fix2b` |
| **Date** | 2026-10-09 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-AUDIT_P2-fix2b |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-10-AUDIT_P2-fix2b — embed-chain repair + full fix2 payload verification (mirrors private cf0e5f0..96f02fa).

- make userprogs reproduced the reported ERROR on the fix2 tree (userprog_libfoo block not found, Makefile:257 Error 1); the fix2 embed-chain claim did not hold.
- Three defects fixed: (1) libfoo.c routed through a dedicated solib leg (new tools/build_solib.py, -Wl,-soname,libfoo.so + DT_SONAME verification, regenerates l1/solib_data.h); (2) the six dynamic-link programs (dyn_hello/so_test/dlsym_test/pie_test/reloc_test/main_dyn) build as ET_DYN/PIE via new pie/pie-foo modes in build_c_userprog.py with hard e_type/PT_INTERP anti-downgrade gates; (3) libs/ld_so.c joined USERPROG_SRCS (the ld_so Makefile case was dead code); main_dyn embedded and mapped in both exec tables.
- Verified: make userprogs EXIT=0; QEMU six dyn progs PASS (main_dyn prints "main: foo_add(2,3)=5"); 21-command regression green (dhtest 10/10, cryptotest SHA-256+AES-128+HMAC, fstest p2 ALL PASS); SSH E2E 5/5; HTTPS E2E + CLOSE_NOTIFY_ASSERT PASS + eof no-hang; mkfs confirm gate dual-sided; banner WP-10-AUDIT_P2-fix2b; help Total: 176 commands; 101,150 lines.
- fix2 payload re-verified against the tree: 53/53 P2 items (BUG-0189..0241) + 4/4 findings + net_ssh.c header + command recount.

Assets (sha256):
- opencube-WP-10-AUDIT_P2-fix2b.iso: 6f5d7c2c63394dc261d5a2125d01aaccdfbf23b1f726869ac7001dc815d8a656
- opencube-WP-10-AUDIT_P2-fix2b-src.zip: bc2f00700fac9579e10b2188d3aed07d84ad30e4c969f574e9ccbe6bb54b9344

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-AUDIT_P2-fix2b-src.zip` — 2,537,869 B
- `opencube-WP-10-AUDIT_P2-fix2b.iso` — 11,433,984 B

---

[← 返回历史大区索引](./index)
