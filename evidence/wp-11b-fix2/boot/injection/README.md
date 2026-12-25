# The dropped drive select: fault injection on the emulator (KI-WP11B-13 item 3, second shape)

What is shown here, and how it was produced. Every boot was classified from the guest's
own serial log; nothing below is concluded from reading the source alone.

## The question

The first release candidate (build 659) had one boot of 200 come up with `root: NO MEDIUM`
and no IDE message at all. The ATAPI probe of the optical drive answered "no packet device".
QEMU's own register trace of an injected boot shows the mechanism:

- a software reset (a write of 0x04 to the channel's Device Control register) is applied
  in a **bottom half of the emulator's main loop** (`ide_bus_perform_srst` in
  `hw/ide/core.c`, QEMU 10.0.13), while the control-register write itself sets BSY on both
  units of the channel at once;
- a task-file write - the drive-select register (Device/Head, 0x1F6 / 0x176) is one - is
  **dropped while the active unit has BSY or DRQ** (`ide_ioport_write` returns early);
- the probe of the empty slave returns at once (an empty unit's status reads clear) with
  the slave left selected; the next select of the master on that channel is then dropped
  and the probe reads the empty unit's own register values - not the ATAPI signature
  (0xFF / 0xFF on the cylinder registers in the traces below).

The two probes are 90-250 us apart. A host that runs the emulator's main-loop thread that
late is enough.

## The injection

`tools/evn_delay.c` is preloaded into QEMU (LD_PRELOAD): every eventfd write by which the
vCPU thread wakes the main loop (`aio_notify` -> `event_notifier_set`) is forwarded by a
helper thread only after `EVN_DELAY_US` microseconds, while the calling thread returns at
once. The virtual CPU is not slowed; a software reset of an IDE channel stays pending for
at least that long. That is the state of a host that wakes the emulator's main loop late.
Own code; nothing is taken from QEMU. It is an injection on the **emulator**, not a change
to the operating system, and it is not part of the product.

## The files

| file | content |
|---|---|
| `provenance.txt` | the two ISOs and their digests |
| `build659-matrix.txt` | one boot of the candidate's ISO per delay (0 = no injection) |
| `release-matrix.txt` | the same for the release ISO |
| `boots/<label>-<delay>us.serial.txt` | the guest's whole serial log of each matrix boot |
| `boots/<label>-<delay>us.stdout` | QEMU's stderr: the shim's own line (count of delayed writes) |
| `trace-build659-3000us.txt` | the kernel's probe sequence of a traced, injected boot of the candidate: the registers, the resets the main loop executed, condensed |
| `trace-release-300000us.txt` | the same for the release ISO: the select is written and read back until the unit answers with it |
| `trace-*.serial.txt` | the serial logs of the two traced boots |
| `trace-boots.txt` | how the two traced boots were classified |
| `tools/` | the sources of the shim, the matrix runner, the trace condenser and the driver (with the path of this sandbox in them) |

The candidate's ISO (`old659.iso`) was rebuilt from its commit `17b9f7c42` in a separate
worktree for these runs (sha256 `3d729d92...`; the candidate's own file had `b3394b34...` -
a different build directory gives different bytes). Both carry the same IDE code and the
banner "build 659". The release ISO is the one produced by `tools/build_release.sh` for
commit `8f8d3c2b1` (`8aa10745...`, banner "build 660").

## Reading the trace excerpts

Time is the emulator's own host clock (seconds.microseconds within the second). `wr`/`rd`
are the kernel's register writes and reads; `ide_reset` lines are resets **executed** by the
main loop (one per unit of a channel); `x<N>` counts consecutive equal lines (a status poll,
or a repeated select write with its read-back `wr ... / rd ... x<N>`).

In `trace-build659-3000us.txt`: the slave probe writes `0xf0` to 0x176 and a reset (`val
0x04`), the two status reads return 0x00 at once; 215 us later the master select (`val
0xe0` to 0x176) follows **with no `ide_reset` line in between** - the write was dropped -
and its status reads return 0x00 of the empty unit; the later ATAPI probe reads the
empty unit's Cylinder Low / High registers (0xFF / 0xFF there): not 0x14 / 0xEB, so
"no packet device", and no block device is registered.

In `trace-release-300000us.txt`: the master select reads back 0xF0 (the empty slave's
register: not taken); the write is repeated until the main loop's `ide_reset` lines appear
and the read-back is 0xE0; only then the reset is issued and the drive answers.

## Limits of this evidence

- The serial log of the natural boot 54 of the candidate is no longer available (see
  `../acceptance-200boots-sequential-build659.stdout-tail.txt`); the mechanism was found
  by the trace of an injected boot, not of that boot.
- The injection creates the state (a pending reset) deliberately; how often a real host
  produces it is not measured. The acceptance runs of the release ISO (200 consecutive
  boots, 200 under load) are recorded next to this directory.
- The commit message of `8f8d3c2b1` and a comment in the driver say the probe read
  "signature 0/0"; that was concluded from QEMU's read path for a channel without any
  drive. The traces here show 0xFF / 0xFF for the empty slave of a channel that has one.
  The mechanism and the fix are the same either way; the source comment is not corrected
  in this package (a code commit after the release build would change the build number).
- Real hardware does not apply a reset in a bottom half and does not drop a register write
  while busy; the confirmation by read-back has not been run on real hardware. A channel
  on which nothing answers (zero, or a floating bus) returns at once, and a device that
  would not echo the register is not lost: the probe goes on as before.
