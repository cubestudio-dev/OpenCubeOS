# WP-10d: intermittent early-boot `#PF` on the SDHCI BAR window — root cause and fix

## 1. Symptom (real crash, captured twice)

During early boot, right after `partscan: 1 partition device(s) registered`
and before `ush>`, the kernel died with an unhandled page fault:

```
*** EXCEPTION 14: #PF Page Fault ***
  error_code=0x0000000000000000   (not present, supervisor, read)
  rip=0x00000000001FC985  cs=0x18  rflags=0x10202
  rsp=0x00000000003C3D70  ss=0x10
  cr2=0x00000000FEBB102C  (faulting address)
KERNEL PANIC (no crash handler installed)
```

`0xFEBB102C` = `sdhci-pci` BAR0 (`0xFEBB1000`) + `0x2C` = `SDHC_CLKCON`
(clock control), and `0x1FC985` disassembles to `mov 0x2c(%rdx),%eax` — the
first MMIO access of `sdhci_host_hw_init()`, emitted by
`sd_w8(SDHCI_SOFTWARE_RESET = 0x2F, SDHCI_RESET_ALL = 0x01)` which is an
aligned read-modify-write of the 32-bit word at 0x2C.

A second, earlier crash on the same ISO showed the same class from the
other side of the MMIO window:

```
*** EXCEPTION 13: #GP ***  rip=0x10C4A0 (memcpy)
  call chain: sys_fork -> copy_user_address_space -> memcpy
```

## 2. Elimination (what it is NOT)

| Hypothesis | Test | Verdict |
|---|---|---|
| Boot stack overran into `__boot_pd` (the K-11 mechanism) | Instrumented `rsp` at `driver_sdhci_init` entry: `rsp=0x3C3D70`, identical in crash and clean runs; `__boot_stack_top=0x3C4000` leaves 656 B | **refuted** — depth is identical, so depth is not the discriminator |
| `__boot_pd[2037]` (the 2 MiB PDE covering `0xFEBB1000`) was overwritten by the heap | Instrumented read: `pd[2037]=0x00FEA00083` → base `0xFEA00000`, covers `0xFEA00000..0xFEC00000`, contains `0xFEBB1000`; PMM reserves `0x100000..__end_of_kernel(0x3C6000)`, so the tables are inside the reserved image and never reused | **refuted** — the entry is correct and cannot be recycled |
| Wrong/dirty BAR value | Guest `lspci`: `00:04.0 1b36:0007 cls=0x080501 bar0raw=0xfebb1000 base=0x00febb1000` | **refuted** — BAR is exactly what QEMU assigns |
| Repro rate | 20 boot runs on the same ISO/device | **2/20 crashed (~10 %)** — intermittent, matches "boot again and it works" |

## 3. Root cause

The kernel's boot identity map covers 3..4 GiB with 2 MiB pages, but that
window is **not guaranteed to be present when a driver probes its BAR**.
Drivers in this tree therefore map their own MMIO explicitly before the
first register access — `drv_time_hpet.c`, `drv_storage_virtio_blk.c`
(`virtio_blk_map_mmio`) and `drv_net_e1000e.c` all do. `drv_net_e1000e.c`
documents the identical failure:

> `#PF cr2=0xFEB85400 error_code=0x0` inside net_init because the kernel
> dereferenced the e1000 register file through an identity mapping that did
> not exist for that page - the same class of latent assumption that
> produced K-11 on the LAPIC window.

`drv_storage_sdhci.c` was the one MMIO driver that did **not** do this: it
took `driver_pci_read_bar()` and dereferenced it directly. On the ~10 % of
boots where the PDE for `0xFEBB1000` is not present, the first register
write faults — exactly as captured.

This is the **same defect class as K-11** (`KNOWN_ISSUES.md`, LAPIC window
`0xFEE00000`, `error_code=0x0`, ~1 boot in 10) and as the e1000e `#PF`;
`arch_lapic.c` already carries the K-11 workaround (`lapic_ensure_mapped()`
re-verifies and rebuilds the mapping before every register access).

## 4. Fix (Lead-written, in `drv_storage_sdhci.c`)

Added `sdhci_map_mmio()` and call it before the first register access on
both paths that bring a host up:

* `driver_sdhci_init()` — after `h->mmio = bar0`, before `sdhci_host_hw_init(h)`.
* `sdhci_hotplug_cb()` INSERT branch — before the `PRESENT_STATE` read that
  gates the callback (the BAR can lose its mapping at any time, not only at
  boot).

```c
static void sdhci_map_mmio(sdhci_host_t *h)
{
    u64 base = (u64)(uintptr_t)h->mmio;
    u64 pg;
    if (base == 0) return;
    for (pg = base & ~0xFFFULL; pg < ((base + SDHCI_MMIO_LEN + 0xFFFu) & ~0xFFFULL);
         pg += 0x1000ULL) {
        (void)mem_vmm_map_page(mem_vmm_kernel_as(), pg, pg,
                               VMM_FLAG_PRESENT | VMM_FLAG_WRITE);
    }
}
```

`SDHCI_MMIO_LEN = 0x100` — the SDHCI register set is `0x00..0xFF`
(SD Host Controller Simplified Specification 3.0, 2.1), so a single 4 KiB
page covers it. The identity mapping (vaddr == paddr) is correct because
the device's BAR is a guest-physical address inside the 3..4 GiB PCI hole.

## 5. Verification

| Check | Before fix | After fix |
|---|---|---|
| 10 consecutive boots, GPT SD image attached (`/tmp/sd_fix1..10.log`) | 2/20 crashed | **10/10 clean, 0 panic** |

Regression after the change:

* **§4.5 hot-plug** (`/tmp/sd_hp_after_fix.log`): boot `sda [sd] 131072 sectors`;
  `disk_rw_test sda` → `rw roundtrip ... => PASS` x2; `@eject` →
  `hotplug remove detected` + `card detached`; `lsblk` shows only `cd0`;
  `disk_rw_test sda` → `device lookup => FAIL (not found)` (safe, no panic);
  `@change` → `hotplug insert detected` + `sda [sd] 65536 sectors`;
  second `@eject` clean. `grep -cE "PANIC|EXCEPTION"` = **0**.
* **§4.6 joint stress** (`/tmp/sd_stress_after_fix.log`): `mkfs.ext4 sdap1 confirm`
  → `mount sdap1 /mnt` (4 ms) → `ext4_joint: src=309 copied=309 verified=309
  bytes=1078184` + `=PASS=` → `sync` → `umount`. `PANIC` count = **0**.
* **Build**: `make -j8 iso` exit 0, `grep -cE "error:|warning:"` = **0**.

## 6. Why not simply raise the K-11 item

K-11 in `KNOWN_ISSUES.md` is still marked OPEN and is attributed to the
LAPIC LVT programming path. This package does not claim to fix K-11
itself — it removes the *same latent assumption* from the SDHCI driver,
which is why the SD path no longer trips it. The underlying question
("why can the 3..4 GiB PDEs be absent after the identity map was built")
still belongs to the kernel patch package K-11 is assigned to, and is
recorded here so that package has the SDHCI evidence too.
