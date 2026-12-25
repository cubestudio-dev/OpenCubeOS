<!-- SPDX-License-Identifier: Apache-2.0 -->
# Boot fault injection on the emulator (`tools/boot_inject/`)

Fault injection for the boot path, applied to **QEMU, not to the operating
system**. It was written for WP-11b-fix2 as a set of local aids to find the
second root cause of "boot with no L1 programs" (KI-WP11B-13, item 3: the
emulator dropped a drive-select write while an IDE channel was still
resetting) and promoted to `tools/` in WP-11b-fix3 (KI-WP11B-34) so that the
reproduction can be rerun on any later build.

## What is injected

QEMU applies a software reset of an IDE channel in a bottom half of its main
loop and wakes that main loop through an eventfd (an 8-byte `write()` from
the thread that scheduled the bottom half). `evn_delay.c` is an
`LD_PRELOAD` shim: every such eventfd write is forwarded only after
`EVN_DELAY_US` microseconds by a helper thread, while the calling thread
returns at once. The virtual CPU is not slowed down; the reset just stays
pending for at least that long. That is the state of a loaded host which
wakes the emulator's main loop thread late. The shim prints one line to
stderr at exit: how many writes it delayed and how many it dropped (queue
full). Own code; nothing is taken from QEMU.

On a build without the fix (before `8f8d3c2b1`), a pending reset makes the
probe of the empty slave return at once with the slave left selected; the
next select of the master is dropped and the probe reads the empty unit's
registers (`0xFF/0xFF`), so no ATAPI device and no block device is
registered: `root: NO MEDIUM`. The fixed build confirms every select by
read-back and boots normally at every delay.

## Requirements

- Linux, a host C compiler (`cc`, gcc or clang), the QEMU toolchain used by
  this project (`$OC_TOOLS/usr/bin/qemu-system-x86_64`, default root
  `$HOME/opt/extract`). The shim is built on demand from `evn_delay.c`.
- No other QEMU may be running: the scripts refuse to start while any
  `qemu-system-x86_64` is alive, because a loaded host changes the very
  timing these boots measure.

## Usage

```sh
# one boot of an ISO per notification delay (microseconds; 0 = no injection)
tools/boot_inject/injection_matrix.sh <iso> <label> <out-dir> 0 1500 3000 6000 15000 25000 50000 100000 300000

# the full evidence set of a fix: matrices of a before ISO and of the ISO under
# test, plus one traced boot of each with the register sequence condensed
tools/boot_inject/injection_evidence.sh <before-iso> <test-iso> <evidence-dir> [all|traces] [before-label] [test-label]

# condense a QEMU IDE trace (-d trace:ide_* -D <file> -msg timestamp=on)
tools/boot_inject/trace_excerpt.py <trace-file> <out-file> [<max-lines>]
```

Environment: `OC_TOOLS` (toolchain root), `EVN_SHIM` (an existing
`evn-delay.so`), `BOOT_WAIT` (seconds per boot, default 30: the boot menu
counts down for about 10 s before the kernel starts),
`TRACE_DELAYS="before test"` (traced delays, default `3000 300000`).

## Output and how to read it

`<out-dir>/<label>-matrix.txt`, one line per boot, classified from the
guest's own serial log:

```
0         NORMAL       L1 apps: 316 program(s) o block devices: 2         pass-retry-lines=0
1500      NO-MEDIUM    L1 apps: the program directory could  block devices: 0         pass-retry-lines=0 evn-delay: 2340 eventfd writes forwarded late by 1500 us (0 dropped: queue full)
```

`NORMAL` = the prompt was reached; `NO-MEDIUM` = `root: NO MEDIUM` in the
log; `NO-PROMPT` = neither within the wait (a boot that was not given
enough time, or a real hang - check the `.serial.txt` next to it).
`pass-retry-lines` counts `atapi: no drive found` lines. The whole serial
log of every boot is kept (`<label>-<delay>.serial.txt`).

The evidence directory of `injection_evidence.sh` holds `provenance.txt`
(sha256 of both ISOs), the two matrices, `boots/`, and for the traced boots
`trace-boots.txt` plus the condensed register sequence `trace-<label>-<delay>us.txt`
(about 7 KB; the raw trace is about 300 MB per boot and is deleted).

To reproduce the recorded result of WP-11b-fix2, run
`injection_evidence.sh` with an ISO built from `17b9f7c42` (before the fix)
and the fix2 release ISO: the before matrix shows `NO-MEDIUM` at all 8
injected delays, the release matrix `NORMAL` at all of them
(`evidence/wp-11b-fix2/boot/injection/`).

## Limits

- The injection creates the state (a pending reset) deliberately; how often
  a real host produces it is not measured.
- Real hardware applies no reset in a bottom half and drops no register
  write; the confirmation by read-back has not been run on real hardware.
- The numbers in the shim's line depend on the QEMU version and the host;
  only the classification is reproducible.
