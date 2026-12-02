---
title: "v3.0.0-WP-all-drivers-datasheet-rebase — Full driver rebase against official hardware documentation"
---

# v3.0.0-WP-all-drivers-datasheet-rebase: Full driver rebase against official hardware documentation

## Version information

| | |
|---|---|
| **Version** | `v3.0.0-WP-all-drivers-datasheet-rebase` |
| **Date** | 2026-12-02 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-all-drivers-datasheet-rebase) |
| **Assets** | 4 (opencube ISO / OCSE medium / OTA package / source zip) |

## What was added

- PCI BAR space-type accessors: `driver_pci_bar_kind()` and `driver_pci_bar_raw()`, because
  `driver_pci_read_bar()` returns a masked address and cannot tell a caller whether the
  window is I/O or memory (PCI Local Bus Spec 3.0, 6.2.5.1).
- `make test-vmware-sim` and the functional verification harnesses used below.

## What was fixed

### e1000 device reset (8254x SDM, Intel 317453-006 Rev 4.0, §13.4.1)

CTRL.RST (bit 26) is self-clearing, resets the whole controller except PCI configuration
space, and requires the driver to wait about 1 µs before polling the bit or touching any
other register. The driver skipped the reset entirely. It now sets RST, waits, polls for
the self-clear with a bound, and re-asserts bus mastering.

### e1000 EEPROM handshake (Table 13-7)

START is bit 0 (self-clearing), DONE is bit 4 and hardware ignores writes to it.
The old code wrote bit 4 and polled bit 9 - a bit inside the ADDR field - so the handshake
could never complete and DATA was sampled mid-transfer. Now it writes START only and polls
DONE at bit 4.

### PCI BAR type validation across 11 drivers

AHCI (BAR5 memory - AHCI 1.3.1 §2.1.11), NVMe (BAR0 memory), SDHCI, EHCI, OHCI, iwlwifi,
rtlwifi, brcm, ath (reject or skip I/O-decoded BAR0), and the reverse direction for the
Bus-Master IDE port block (BAR4 must be I/O) and legacy virtio-blk (BAR0 must be I/O).

## Bench screenshots

![e1000 link up and ping reply](./3_0_0_WP_all_drivers_datasheet_rebase.png)

*e1000: `link: UP`, `ping 10.0.2.2` answering.*

![AHCI real LBA write/read roundtrip](./3_0_0_WP_all_drivers_datasheet_rebase-2.png)

*AHCI: real LBA write/read roundtrip and flush+raw verify, all PASS.*

> **Honest note**: these come from the QEMU bench, not from VMware hardware.

## Extension interfaces

No new L1 business interfaces. The additions are internal driver-layer accessors.

## Known technical debt

| Item | Status |
|---|---|
| 82574 datasheet | Not obtained - e1000e path unchanged |
| i8042 datasheet | Not obtained - PS/2 path unchanged |
| OCBL keyboard IRQ1 unmask | Needs real-hardware confirmation |
