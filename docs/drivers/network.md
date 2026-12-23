<!-- SPDX-License-Identifier: Apache-2.0 -->
# NIC bring-up manual

## Families

| Driver | PCI IDs (family) | QEMU | Command | Test |
|--------|------------------|------|---------|------|
| e1000 | 8086:100e etc. | `-device e1000` (default) | `ifconfig` | `dhcptest` via dhcp |
| e1000e | 8086:10d3 etc. | `-device e1000e` | `e1000e` | `e1000e_test` |
| igb | 8086:1533 era | (passthrough) | `igb` | `igb_test` |
| ixgbe | 8086:10fb era | (passthrough) | `ixgbe` | `ixgbe_test` |
| rtl8139 | 10ec:8139 | `-device rtl8139` | `rtl8139` | `rtl8139_test` |
| rtl8169-family | 10ec:8168/8125/8126/810x | (real hw) | `rtl8168`/`rtl8125`/`rtl8126`/`rtl810x` | `*_test` |
| BCM57xx | 14e4:16xx era | (real hw) | `bcm57xx` | `bcm57xx_test` |

## Realtek wired families (3.0.0-WP-11b)

| Driver | Chips | PCI IDs | Commands | QEMU model |
|--------|-------|---------|----------|------------|
| `rtl8139` | RTL8139/8100 series, non-Plus mode | 10ec:8139, 10ec:8138, 1113:1211 | `rtl8139`, `rtl8139_test` | `-device rtl8139` (dynamically tested) |
| `rtl8168` | RTL8169/8110, RTL8168B..FP, RTL8111, RTL8101/8102E/8105E/8106E(S)/8107E, RTL8401/8402/8411 | 10ec:8169, 8168, 8167, 8161, 8162, 8129, 2502, 2600, 8137 + the mainline clones (1186:4300/4302, 1259:c107, 16ec:0116, 1737:1032, 10ff:8168, 0001:8168) | `rtl8168`, `rtl8168_test` | none (source-level review only, 真机待验) |
| `rtl8125` | RTL8125A/B/BP/D (2.5GbE) | 10ec:8125, 10ec:3000 | `rtl8125`, `rtl8125_test` | none (真机待验) |
| `rtl8126` | RTL8126A (5GbE) | 10ec:8126 | `rtl8126`, `rtl8126_test` | none (真机待验) |
| `rtl810x` | RTL810x Fast Ethernet | 10ec:8136, 10ec:8137 | `rtl810x`, `rtl810x_test` | none (真机待验) |

`rtl8168`, `rtl8125`, `rtl8126` and `rtl810x` are four ring-3 faces
of one C+ descriptor-ring driver (`ocos/drivers/net/drv_net_rtl8169.c`).

- Interrupts: every family is bound through the WP-09a bus layer
  (`bus_pci_irq_alloc` / `bus_pci_irq_alloc_intx`); the chip never
  decides the mode - the capability list does (MSI-X / MSI / INTx),
  and a failed binding is reported as `polling`, never as a working
  interrupt.  RTL8139 and RTL8169..8168B have INTx only.
- Queues: RTL8168H, RTL8125B/BP/D and RTL8126A bring their receive
  side up with four RX queues and RSS (40-byte key, 128-entry
  redirection table); everything else runs one queue.  When the
  chip does not read back the queue/RSS control registers the driver
  falls back to a single queue and says so in the status line.
- `ifconfig hw aa:bb:cc:dd:ee:ff` writes the station address
  through the active driver (read-back verified).
- `<rtl family>_test mq on|off` switches the queue layout of every
  RTL8168/8125/8126/810x chip that is up - the escape hatch for a
  machine where the multi-queue path misbehaves (it applies at the
  next poll tick).

**Hardware verification status**: only `rtl8139` has a QEMU model and
was tested dynamically.  Everything the C+ driver does - MSI/MSI-X
binding, four RX queues + RSS, checksum verdict, VLAN tag count,
tally counters, the 8125BP/D and 8126A register layouts - is
reviewed against the Realtek manuals and the Linux / vendor
reference sources only and is **真机待验** (pending real hardware).

## Bring-up order

1. `lspci` shows the NIC; the family init binds it.
2. `ifconfig` shows the interface + MAC; `nicstat` the counters.
3. `dhcp` (or static `ip`/`ifconfig` configuration).
4. `ping 10.0.2.2` then `dns example.com` then `wget <host>`.
5. Gates: `nic_rw_test`, `tcptest`, the SSH/HTTPS E2E.

## Loopback between two instances

Two QEMUs on a shared socket/udp multicast make a real two-node
network for the NIC tests - the `*_test` commands are written for
both single-node and peer scenarios.

## Sharp edges

- RX checksum chain: any NIC change reruns `tcpstats` + `tcptest`
  (the double-complement bug lived exactly there).
- Link state polling vs interrupts differs per family; the
  `link_status` op is the contract.
