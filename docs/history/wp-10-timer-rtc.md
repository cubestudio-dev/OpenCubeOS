---
title: "WP-10-timer_rtc — WP-10-timer_rtc — time sources (CMOS RTC / HPET / ACPI PM timer / TSC)"
---

# WP-10-timer_rtc: WP-10-timer_rtc — time sources (CMOS RTC / HPET / ACPI PM timer / TSC)

| | |
|---|---|
| **Version** | `WP-10-timer_rtc` |
| **Date** | 2026-10-13 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-10-timer_rtc |
| **Assets** | 2 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

WP-10-timer_rtc (17th work package). Four time-source domains wired into the L0 kernel and live-verified in QEMU on BIOS (SeaBIOS) and UEFI (OVMF):

- CMOS RTC: status registers A/B/C/D (UIP/rate/PIE/AIE/UIE/BCD/24h/VRT + FADT century) + IRQ8 update-ended / periodic / alarm interrupt tests (rtc)
- HPET: ACPI table + MMIO driver, 64-bit counter, one-shot + periodic comparators on timer 1 via the LEG_RT legacy route to IRQ8 (hpet)
- ACPI PM timer: FADT PM_TMR_BLK, 24-bit-masked wrap arithmetic + 64-bit extension + PIT calibration + pmtimer.width config key (pmtimer)
- TSC: serialized rdtsc, invariant probe, PIT/HPET/PMTimer three-reference calibration + TSC-driven delay (tsc)

4 new shell commands (192 -&gt; 196, additions only; L1 numbering stays closed at 1-138).

Live-boot defects found and fixed by the gate (root causes in docs/EXTENSIONS_WP10-timer_rtc.md section 4): acpi_hpet_t lacked the SDT header and split the block ID into 6 bytes (first consumer ever); the PM-timer 24-bit wrap misread as a 3.6 s backward step; TSC-vs-HPET calibration spinning on a frozen counter; the HPET periodic deadline not scaling with the fire count.

Gates: build 0 errors 0 warnings (-Werror); regression 28/28 (command-count baseline 192 -&gt; 196 documented); batch E2E 29/29 BIOS + 29/29 UEFI; dhtest 5/5; SSH E2E 5/5; HTTPS E2E 7/7; BIOS + UEFI uname = WP-10-timer_rtc.

Assets (3-way identical: Release = site /downloads/ = local build):
- opencube-WP-10-timer_rtc.iso (11,579,392 B, sha256 4377112140a56e07c8e668c7e2a3d530a51aed570b40ceb8dad403c517aba32f)
- opencube-WP-10-timer_rtc-src.zip (2,839,187 B, sha256 04489327a25770fad50ca974bdc7e37ddca42a8bb41c6b004d490bfa6eb21430)

Update manifest + OTA package refreshed per docs/RELEASE_PACKAGING.md section 4 (build 167 = git rev-list --count WP-10-timer_rtc).

## 扩展接口

该 Release 的原始正文未提及新增扩展接口。

## Assets

- `opencube-WP-10-timer_rtc-src.zip` — 2,839,187 B
- `opencube-WP-10-timer_rtc.iso` — 11,579,392 B

---

[← 返回历史大区索引](./index)
