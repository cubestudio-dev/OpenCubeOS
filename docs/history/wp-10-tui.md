---
title: "WP-10-tui — WP-10-tui"
---

# WP-10-tui: WP-10-tui

| | |
|---|---|
| **Version** | `WP-10-tui` |
| **Date** | 2026-10-15 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-tui |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-10-tui — the 20th work package: a terminal user interface (TUI) enters L0.

**tui/** (12 files): two real render backends (framebuffer character console + ANSI COM1 serial terminal, 16-color palette + 256-color nearest-entry map), window system, text/attributes, input (OC_KEY mapping + a real ANSI CSI decoder + SGR mouse + touchpad path), panels (pointer-slot z-order), menus, forms. Applications: hardware configuration (11 domains through the live driver query APIs, 9 config keys persisted to /etc/opencube.conf), wireless network (WiFi scan/list/connect through the real STA state machine + Bluetooth through the real HCI stack), system information (overview/processes/log ring/monitor/power/update/time/help). Five shell commands: tui / tui-test / tui-hw / tui-net / tui-sysinfo (208 -&gt; 213, additions only). Ring3 socket API: SYS 103-109 (syscalls 46 -&gt; 53). docs/EXTENSIONS_WP10-tui.md: 59-interface contract.

The same tree dispositions all 12 handover suspicions (WiFi-&gt;driver_nic bridge wl0 + net_poll draining every present framework NIC, the resident USB poll thread, OTA signature verification tracked, fs/_raw bypass documented, access_ok_str bounded, fork/MAX_TASKS documented, real SB16/UAC1 volume, make test host suite, 174 File: headers, P3 ledger KNOWN_ISSUES 15.1).

Gates: 0 errors 0 warnings (-Werror); TUI E2E 32/32 BIOS + 32/32 UEFI; full regression 28/28; dhtest 5/5; SSH E2E 5/5; HTTPS E2E 7/7; host suite 17 PASS / 0 FAIL / 2 SKIP-FIXTURE. 121,890 lines of source.

SHA256:
- opencube-WP-10-tui.iso: 163c38089a0c5e42e3ead78f97acda249f851916b57cbf8791ef5c843d1ba323
- opencube-WP-10-tui-src.zip: 2a5877f5fe97e4d94a9987e29f5cd59bef4c52ab5b9e62a8625486b012554ecb

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-tui-src.zip` — 3,427,456 B
- `opencube-WP-10-tui.iso` — 11,749,376 B

---

[← 返回历史大区索引](./index)
