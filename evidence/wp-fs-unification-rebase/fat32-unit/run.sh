#!/bin/bash
set -e
cd /tmp/fat32test
rm -f disk.img
truncate -s 64M disk.img
mkfs.vfat -F 32 -s 1 disk.img > /dev/null
gcc -O0 -g -w -std=gnu11 -I/tmp/fat32test/stub \
    -I/root/ocwork/work/ocse/kernel \
    -I/root/ocwork/work/ocse/fs \
    -I/root/ocwork/work/ocse/kernel/lib \
    -I/root/ocwork/work/ocse/kernel/mem \
    -o fat32_unit fat32_unit.c
./fat32_unit
