#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS - WP-01..WP-04 build_iso.sh (GRUB release chain)
# Open Cube OS - 3.0.0-WP05 B5-7: the GRUB chain is REMOVED.  This is
# now the OCBL release ISO: the dual-firmware OCBL boot loader (BIOS
# stage1+core image + UEFI PE application) replaces grub-mkimage and
# the grub.cfg / grub-ab.cfg menus.  OCOS and OCIRE are booted by the
# OCBL six-class scanner - same ISO boots under SeaBIOS AND OVMF.
#
# The G13 determinism stack is unchanged (delegated to the OCBL
# packer): epoch-pinned timestamps everywhere, fixed GPT disk GUID,
# fixed ESP volume serial - two clean builds are byte-identical.
#
# Output: build/opencube.iso
set -e

OC_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# WP-all-drivers-datasheet-rebase: honour an inherited BUILD.
# This used to hard-code "$OC_ROOT/build", which silently ignores
# `make BUILD=/somewhere ...` - the kernel then compiled into the overridden
# directory while this script packed the OCBL/OCIRE binaries out of the
# default build/, mixing a fresh kernel with stale boot components (observed
# live: a 547 kernel inside an ISO built with a 546 OCBL). Now the override
# is respected, so every component of one ISO comes from one build tree.
BUILD="${BUILD:-$OC_ROOT/build}"
ISO_STAGE="$BUILD/iso-stage"

# prerequisites: the kernel ELF and BOTH OCBL flavors
if [ ! -f "$BUILD/opencube.elf" ]; then
    echo "[build_iso] FATAL: $BUILD/opencube.elf missing (make kernel)" >&2
    exit 1
fi
if [ ! -f "$BUILD/ocbl/ocbl_bios.bin" ] || \
   [ ! -f "$BUILD/ocbl/ocbl_x64.efi" ]; then
    echo "[build_iso] FATAL: OCBL images missing (make ocbl-bios ocbl-efi)" >&2
    exit 1
fi
# WP-runtime-hardening: the boot chain is OCRMECL -> OCBL now.  The
# BIOS El Torito image is the OCRMECL composite (it EMBEDS
# ocbl_bios.bin - the packer ocrmecl/bios/build_ocr_image.py appends
# it); the UEFI BOOTX64.EFI is the OCRMECL PE, and the OCBL PE rides
# the ISO9660 root as /OCBL.EFI for OCRMECL's LoadImage-from-buffer.
if [ ! -f "$BUILD/ocrmecl/ocrmecl_bios.bin" ] || \
   [ ! -f "$BUILD/ocrmecl/ocrmecl_x64.efi" ]; then
    echo "[build_iso] FATAL: OCRMECL images missing (make ocrmecl)" >&2
    exit 1
fi
# WP06g3-4.4: the recovery kernel rides the main ISO too - the OCBL
# scanner finds /boot/ocire.elf and offers "OCIRE recovery" in the
# boot menu straight from the install medium.
if [ ! -f "$BUILD/ocire/ocire.elf" ]; then
    echo "[build_iso] FATAL: $BUILD/ocire/ocire.elf missing (make ocire-kernel)" >&2
    exit 1
fi

echo "[build_iso] staging in $ISO_STAGE"
rm -rf "$ISO_STAGE"
mkdir -p "$ISO_STAGE/boot"

# --- 1. the kernel ELF (OCOS: the ISO registers as an OCOS entry
#        through the OCBL scanner's ISO9660 path) ---
cp "$BUILD/opencube.elf" "$ISO_STAGE/boot/opencube.elf"

# --- 1b. (WP06g3-4.4) the OCIRE recovery kernel: the OCBL scanner
#         picks up /boot/ocire.elf and the menu gains a recovery entry
#         on the medium itself (postmortem disaster 4: the recovery
#         environment was architecturally absent from every path) ---
cp "$BUILD/ocire/ocire.elf" "$ISO_STAGE/boot/ocire.elf"

# --- 2. the OCRMECL boot chain: composite (BIOS) + PE pair (UEFI) ---
cp "$BUILD/ocrmecl/ocrmecl_bios.bin" "$ISO_STAGE/OCRMECL.BIN"
cp "$BUILD/ocbl/ocbl_x64.efi" "$ISO_STAGE/OCBL.EFI"
cp "$BUILD/ocrmecl/ocrmecl_x64.efi" "$ISO_STAGE/BOOTX64.EFI"

# --- 2b. OC_ISO_NOSPLASH=1: stage the /NOSPLASH.TXT diagnostics switch.
#          The marker must be NON-EMPTY: OCBL's detector reads one byte
#          and treats "1 byte copied" as present, while a zero-byte file
#          is indistinguishable from a missing one (both return 0).  With
#          this switch on, the kernel boots with oc.splash=0, the classic
#          scrolling console log - required by the acceptance batteries
#          that assert on lines like "boot complete ... OK" and
#          "exception self-test: 3/3" (the splash otherwise captures
#          those lines into klog and the serial transcript never sees
#          them).  Off by default so shipped media keep the splash. ---
if [ "${OC_ISO_NOSPLASH:-0}" = "1" ]; then
    printf 'nosplash\n' > "$ISO_STAGE/NOSPLASH.TXT"
    echo "[build_iso] OC_ISO_NOSPLASH=1: staged /NOSPLASH.TXT (oc.splash=0)"
fi

# --- 2c. WP-happy-new-year-2027: the TM-VM historical kernels ride the
#          release medium under /lib/tmvm/.
#
#          The time machine executes REAL historical kernel binaries; they
#          cannot live in the kernel image (the 0x400000 identity-window
#          guard leaves ~24 KiB of .rodata while the six payloads total
#          4.2 MiB), so spec 4.1.1 puts them on disk.  Shipping them on the
#          ISO is what makes "boot the release medium, mount it, run tm-vm"
#          work out of the box.
#
#          Each file is copied verbatim; tm-vm re-hashes it against the
#          metadata before executing, so a corrupted medium is refused
#          rather than silently running the wrong bytes.
TM_ASSETS="$OC_ROOT/ocos/l1apps/tm-vm/assets"
if [ -d "$TM_ASSETS" ]; then
    mkdir -p "$ISO_STAGE/lib/tmvm"
    cp "$TM_ASSETS"/*.bin "$ISO_STAGE/lib/tmvm/"
    cp "$TM_ASSETS"/*.json "$ISO_STAGE/lib/tmvm/" 2>/dev/null || true
    TM_N=$(ls -1 "$ISO_STAGE/lib/tmvm"/*.bin 2>/dev/null | wc -l)
    echo "[build_iso] staged $TM_N TM-VM historical kernel(s) under /lib/tmvm"
else
    echo "[build_iso] WARNING: $TM_ASSETS missing - the ISO will not carry" \
         "the TM-VM historical kernels" >&2
fi

# --- 2d. WP-vfs-real-root-and-l1-elf-loading 4.2: the L1 applications
#          ride the medium under /l1apps as INDEPENDENT ELF files.
#
#          This is what makes the L1 set a file-system fact instead of a
#          kernel build fact: the loader lists /l1apps and runs what it
#          finds, so a user can delete /l1apps/ls.elf and the `ls`
#          command disappears, or copy a new ELF in and run it - no
#          kernel rebuild.  The files come from ocos/apps/, which
#          tools/gen_userprogs.py already emits as one standalone ELF
#          per application (298 of them).
#
#          Names are preserved exactly (lowercase, underscores) because
#          the ISO is packed with Rock Ridge (see the -R below), so the
#          medium carries /l1apps/update_check_test.elf rather than an
#          8.3 mangling of it.
L1APP_SRC="$OC_ROOT/ocos/apps"
if [ -d "$L1APP_SRC" ]; then
    mkdir -p "$ISO_STAGE/l1apps"
    L1_N=0
    for f in "$L1APP_SRC"/*.elf; do
        [ -e "$f" ] || continue
        cp "$f" "$ISO_STAGE/l1apps/"
        L1_N=$((L1_N + 1))
    done
    echo "[build_iso] staged $L1_N L1 application ELF(s) under /l1apps"
else
    echo "[build_iso] WARNING: $L1APP_SRC missing - the medium will carry" \
         "no /l1apps and the L1 set falls back to the embedded registry" >&2
fi

# --- 3. assemble: BIOS El Torito (the OCRMECL composite) + UEFI El
#        Torito (1 MiB ESP FAT with /EFI/BOOT/BOOTX64.EFI = OCRMECL),
#        G13 seals and all, through the same OCBL packer ---
python3 "$OC_ROOT/ocbl/build_test_iso.py" "$BUILD/opencube.iso" \
        "$ISO_STAGE" OCRMECL.BIN BOOTX64.EFI

echo "[build_iso] ISO: $BUILD/opencube.iso"
ls -la "$BUILD/opencube.iso"
