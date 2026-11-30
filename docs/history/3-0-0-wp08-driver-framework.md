---
title: "v3.0.0-WP08-driver-framework — v3.0.0-WP08-driver-framework"
---

# v3.0.0-WP08-driver-framework: v3.0.0-WP08-driver-framework

| | |
|---|---|
| **Version** | `v3.0.0-WP08-driver-framework` |
| **Date** | 2026-11-19 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP08-driver-framework |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### The driver framework

The L0 driver-framework batch: six capabilities that turn "add a driver by adding a file" from a naming convention into an enforced engineering standard - metadata, a device tree, power hooks, hotplug events, failure isolation and a deterministic init order. The legacy `OC_DRIVER_DECL` path is untouched and coexists.

### New interfaces
- `OC_DRIVER_INFO_DECL` + `.oc_drvi` linker section - metadata registration (core_drv_meta.h)
- `oc_devtree_*` - the device tree without ACPI: register/unregister/find/walkers (core_devtree.h)
- `oc_pm_notify` - driver-level power hooks, children-first suspend / reverse resume (core_pm_hook.h)
- `oc_hotplug_post/drain/subscribe` - IRQ-safe event queue with delivery stats (core_hotplug.h)
- `oc_drv_fail_note/count/at/clear` - failure isolation ledger (core_drv_isolation.h)
- `oc_drvfw_boot/bind/unbind/reload` - registry operations (core_drv_registry.h)
- `svc_diag_drvfw_dispatch` - the diag surface (services/diag)
- `l1_diag_drv_cmd/dev_cmd/...` - the shared ring-3 command layer (ocos/interface/l1_diag_cmds.h)

### New shell commands (16)
`drv` and `dev` umbrellas plus the standalone twins (`drv_list` .. `drv_help`, `dev_tree` .. `dev_help`) - byte-identical output, registered, enumerated and in the application dictionary (now 308 entries in both languages).

### Assets (SHA256)
| Asset | Size | SHA256 |
|-------|------|--------|
| opencube-3.0.0-WP08-driver-framework.iso | 4397056 | d559b8acfebc6ff3cbbe81d3c1c6ccfe8a9bc812718a716400e5730f4645d1fd |
| opencube-3.0.0-WP08-driver-framework-src.zip | 7303991 | c6508483392cde3e698aeb6e92eb5549a99c82472faa67e92e4ab16e005f4c10 |
| opencube-3.0.0-WP08-driver-framework-update.tar.gz | 1512894 | 34e054e35c016ee12329f341ad918a2ee24ef948562adf9cd2f1a338e4d7c104 |

The ISO is proven bit-identical across two independent hosts/toolchains; the src zip is cut from the tagged tree (the exact source of the shipped binaries); the OTA container carries build-time stamps so its container bytes differ per cut while the payload (kernel ELF, byte-identical to the ISO's) and the manifest digest are stable.

### Test evidence (all re-run PASS on the published set)
- WP-08 QEMU acceptance gate: 43/43; host unit test: 54/54
- Regression 31/31; SSH E2E 5/5; HTTPS E2E 8/8; dhtest full PASS
- BIOS + UEFI boot banners (build 477); dictionary gate 308 = registry = enumeration = EN = zh
- Evidence: `evidence/wp08-driver-framework/` in the repo (incl. the rebuild-reproducibility record)

### Known issues
- **K-04** `pmmrace` can panic the kernel (pre-existing, root-caused; PMM IRQ-atomicity is a separate work package)
- **K-05** a fresh clone can rotate the OCIRE key; the anchored keypair's private half is lost with the original build host - no release asset depends on it, the next `gen` rotation re-anchors

### Quick start
```
qemu-system-x86_64 -m 512M -cdrom opencube-3.0.0-WP08-driver-framework.iso -boot d \
  -display none -serial stdio
ush> drv list
ush> dev tree
```

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-3.0.0-WP08-driver-framework-src.zip` — 7,303,991 B
- `opencube-3.0.0-WP08-driver-framework-update.tar.gz` — 1,512,894 B
- `opencube-3.0.0-WP08-driver-framework.iso` — 4,397,056 B

---

[← 返回历史大区索引](./index)
