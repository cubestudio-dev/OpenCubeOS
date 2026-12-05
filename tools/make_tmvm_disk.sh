#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS 3.0.0-WP-happy-new-year-2027
# File: tools/make_tmvm_disk.sh
# Purpose: build the TM-VM (time machine) DATA DISK.
#
# The time machine executes REAL historical kernel binaries.  They cannot be
# compiled into the OS kernel image: the kernel must stay below the 0x400000
# identity-window guard and its .rodata headroom is only ~24 KiB, while the
# six payloads total ~4.2 MiB.  Spec 4.1.1 explicitly allows the historical
# binaries to be stored on disk, so they ship on this small FAT32 image under
# /lib/tmvm/, and tm-vm reads + sha256-verifies them at run time.
#
# The image is referenced by the release and mounted by the user:
#     mount fat32 ata0 /mnt        (or: fatmount ata0 /mnt)
#     tm-vm wp02
#
# Layout: one MBR partition, FAT32, ~32 MiB, files at /lib/tmvm/*.bin
# No loop devices and no root are needed (mtools writes the filesystem
# directly into the partition image).
#
# Usage: bash tools/make_tmvm_disk.sh [output-image]
#        default output: dist/tmvm-data.img
set -e

OC_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ASSETS="$OC_ROOT/ocos/l1apps/tm-vm/assets"
OUT="${1:-$OC_ROOT/dist/tmvm-data.img}"

for tool in mkfs.fat mcopy mdir; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "make_tmvm_disk: FATAL: $tool not found (install dosfstools + mtools)" >&2
        exit 1
    fi
done

if [ ! -d "$ASSETS" ]; then
    echo "make_tmvm_disk: FATAL: $ASSETS missing" >&2
    exit 1
fi

# ---- size: assets + 25% slack, rounded up to 1 MiB, minimum 16 MiB --------
BYTES=$(du -sb "$ASSETS" | cut -f1)
TOTAL=$(( BYTES + BYTES / 4 ))
MIN=$(( 16 * 1024 * 1024 ))
[ "$TOTAL" -lt "$MIN" ] && TOTAL=$MIN
TOTAL=$(( (TOTAL + 1048575) / 1048576 * 1048576 ))

echo "make_tmvm_disk: assets ${BYTES} bytes -> image ${TOTAL} bytes"

# ---- 1. the partition payload (a plain FAT32 filesystem) ------------------
PART=$(mktemp /tmp/tmvm_part.XXXXXX)
trap 'rm -f "$PART"' EXIT
truncate -s "$TOTAL" "$PART"

# A filesystem needs a valid-volume-id; pin it so two builds are identical.
mkfs.fat -F 32 -n "TMVM" -i 0f1e2d3c "$PART" >/dev/null

# ---- 2. populate /lib/tmvm ------------------------------------------------
export MTOOLS_SKIP_CHECK=1
mmd -i "$PART" ::lib 2>/dev/null || true
mmd -i "$PART" ::lib/tmvm 2>/dev/null || true

COUNT=0
for f in "$ASSETS"/*.bin; do
    [ -e "$f" ] || continue
    mcopy -i "$PART" "$f" "::lib/tmvm/$(basename "$f")"
    COUNT=$((COUNT + 1))
done
# the metadata (hashes, entry points, capability flags) ships alongside so the
# image is self-describing
for f in "$ASSETS"/*.json; do
    [ -e "$f" ] || continue
    mcopy -i "$PART" "$f" "::lib/tmvm/$(basename "$f")"
done

echo "make_tmvm_disk: copied ${COUNT} historical payload(s)"
mdir -i "$PART" ::lib/tmvm | tail -n +2 | head -20

# ---- 3. wrap it in an MBR image -------------------------------------------
# The image IS a bare filesystem usable via `fatmount`; a partition table is
# added so it also mounts on a normal desktop for inspection.
mkdir -p "$(dirname "$OUT")"
{
    # 1 MiB of alignment, then the filesystem
    dd if=/dev/zero bs=1M count=1 status=none
    cat "$PART"
} > "$OUT.tmp"

# MBR: one partition entry at LBA 2048 covering the filesystem, type 0x0C
python3 - "$OUT.tmp" <<'PYEOF'
import struct, sys
path = sys.argv[1]
size = 2048 + (__import__('os').path.getsize(path) - 1048576) // 512
with open(path, 'r+b') as f:
    mbr = bytearray(512)
    # partition 1 entry at offset 446
    p = bytearray(16)
    p[0] = 0x00              # bootable = no
    p[1:4] = bytes([0xFE, 0xFF, 0xFF])   # CHS start (dummy)
    p[4] = 0x0C              # FAT32 LBA
    p[5:8] = bytes([0xFE, 0xFF, 0xFF])
    p[8:12] = struct.pack('<I', 2048)
    p[12:16] = struct.pack('<I', size - 2048)
    mbr[446:462] = p
    mbr[510] = 0x55
    mbr[511] = 0xAA
    f.write(mbr)
PYEOF

mv -f "$OUT.tmp" "$OUT"
echo "make_tmvm_disk: $OUT ($(stat -c%s "$OUT") bytes)"
echo "make_tmvm_disk: sha256 $(sha256sum "$OUT" | cut -d' ' -f1)"
