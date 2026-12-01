#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
#
# Open Cube OS - the VMware-simulation acceptance bench.
#
# Why this exists
# ---------------
# Our only hardware is QEMU, but the field reports come from VMware.  A plain
# `qemu -cdrom ... -boot d` boots because QEMU is *forgiving*: it accepts the
# firmware IDT handoff, it keeps VGA legacy memory writable even though E820
# reports it reserved, and its IDE controller completes DMA that VMware's
# does not.  The field log (/root/vmware-2.log) shows what a stricter
# hypervisor does instead:
#
#   [b2a] hd 0x80 LBA0:FAFC31C08ED0BC00 sig=AA55      <- disk boot reached
#   [ocbl] CPU exception 8 (#DF double-fault) at rip=0x10F72
#                 - the IDT caught it; halting (no reset loop)
#
# rip 0x10F72 is `mov %cx,-0x2(%rax)` inside ocbl_vga_clear(): the first VGA
# write at 0xB8000.  On the VMware guest E820 reports only 0x0009F800 bytes of
# usable low memory, so 0xB8000 (753,664) sits in a reserved range.  This
# bench reproduces that shape so the fix is verified against the strict case,
# not the forgiving one.
#
# The parameters below mirror the guest's .vmx:
#   virtualHW.version = 21    -> q35 machine, PCIe root ports
#   ide0:0 / ide1:0           -> IDE disk + IDE cdrom (NOT ahci, NOT nvme)
#   hpet0.present = TRUE      -> HPET exposed through ACPI
#   coresPerSocket = 1        -> single vCPU
#   memsize = 256             -> 256 MB
#   ethernet0.virtualDev=e1000
#   svga.vramSize = 256 MB
#
# Deliberately NO -enable-kvm: KVM changes TSC and wall-clock behaviour, and
# the field symptom set includes a timing component (56 s of ATA retries).
#
# Usage:  make test-vmware-sim [SERIAL=<file>] [ISO=<path>] [EXTRA_QEMU_ARGS=...]

set -u

OC_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ISO="${ISO:-$OC_ROOT/build/opencube.iso}"
SERIAL="${SERIAL:-$OC_ROOT/build/vmware-sim-serial.log}"
TIMEOUT="${TIMEOUT:-90}"

if [ ! -f "$ISO" ]; then
    echo "test-vmware-sim: no ISO at $ISO - run 'make iso' first" >&2
    exit 2
fi

: > "$SERIAL"

echo "test-vmware-sim: image   = $ISO"
echo "test-vmware-sim: serial  = $SERIAL"
echo "test-vmware-sim: profile = q35 / IDE / HPET / 1 vCPU / 256MB / e1000"
echo "test-vmware-sim: (TCG only - no KVM, so TSC and timers behave like the guest)"

timeout "$TIMEOUT" qemu-system-x86_64 \
    -machine pc-q35-8.2 \
    -cpu Nehalem,-avx,-avx2,-bmi1,-bmi2,-fma \
    -smp 1 \
    -m 256 \
    -cdrom "$ISO" \
    -boot d \
    -no-reboot \
    -display none \
    -vga std \
    -global VGA.vgamem_mb=256 \
    -device ide-cd,drive=cd0,bus=ide.1 \
    -drive id=cd0,if=none,media=cdrom,readonly=on,file="$ISO" \
    -device ide-hd,drive=hd0,bus=ide.0 \
    -drive id=hd0,if=none,format=raw,file="$OC_ROOT/build/vmware-sim-disk.img" \
    -netdev user,id=n0 \
    -device e1000,netdev=n0 \
    -serial "file:$SERIAL" \
    -monitor none \
    ${EXTRA_QEMU_ARGS:-} \
    >/dev/null 2>&1
rc=$?

echo "test-vmware-sim: qemu exit = $rc (124 = timeout, which is the normal case)"
echo

# ---- verdict ---------------------------------------------------------------
pass=1
check() {  # check <label> <grep-pattern>
    if grep -qa "$2" "$SERIAL" 2>/dev/null; then
        echo "  PASS  $1"
    else
        echo "  FAIL  $1"
        pass=0
    fi
}
fail_if() {  # fail_if <label> <grep-pattern>
    if grep -qa "$2" "$SERIAL" 2>/dev/null; then
        echo "  FAIL  $1"
        pass=0
    else
        echo "  PASS  $1"
    fi
}

echo "test-vmware-sim: assertions"
check "OCRMECL stage1 reached"          "OCRMECL stage1 ok"
check "OCBL stage1 reached"             "OCBL stage1 ok"
check "OCBL long-mode C entry"          "long mode 64-bit C entry OK"
check "VGA text renderer initialised"   "Up/Down to select"
check "boot chain reached ush"          "ush>"
fail_if "no double-fault in OCBL"       "CPU exception 8 (#DF"
fail_if "no kernel panic"               "KERNEL PANIC"
echo

if [ "$pass" = "1" ]; then
    echo "test-vmware-sim: RESULT = PASS"
    exit 0
else
    echo "test-vmware-sim: RESULT = FAIL  (serial log: $SERIAL)"
    exit 1
fi
