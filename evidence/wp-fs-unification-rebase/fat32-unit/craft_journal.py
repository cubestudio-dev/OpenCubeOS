#!/usr/bin/env python3
"""Craft a real JBD2 transaction that restores a deliberately corrupted block.

Used to test the OCOS ext4 journal replay: the primary group-0 block bitmap is
overwritten with 0xAA, then a valid single-tag transaction (descriptor + data +
commit) is written into the journal and the fs superblock is marked RECOVER.
e2fsck accepts and replays this exact image, which is what makes it a fair
test for our own replay code.
"""
import struct, subprocess, sys, os

IMG = sys.argv[1] if len(sys.argv) > 1 else '/tmp/jb.img'
TARGET = int(sys.argv[2]) if len(sys.argv) > 2 else 5
BS = 4096

subprocess.run(['rm','-f',IMG], check=True)
subprocess.run(['truncate','-s','64M',IMG], check=True)
subprocess.run(['mke2fs','-q','-t','ext4','-b','4096',
                '-O','^metadata_csum,^64bit,^orphan_file,^huge_file',IMG], check=True)

d = bytearray(open(IMG,'rb').read())
out = subprocess.run(['debugfs','-R','blocks <8>',IMG],
                     capture_output=True,text=True).stdout
jb = [int(x) for x in out.split()]
jsb_off = jb[0]*BS
jsb = bytes(d[jsb_off:jsb_off+BS])
first = struct.unpack_from('>I', jsb, 0x14)[0]
seq   = struct.unpack_from('>I', jsb, 0x18)[0] or 1

good = bytes(d[TARGET*BS:(TARGET+1)*BS])
d[TARGET*BS:(TARGET+1)*BS] = b'\xAA'*BS

pos = first
desc = bytearray(BS)
struct.pack_into('>I', desc, 0, 0xC03B3998)   # h_magic
struct.pack_into('>I', desc, 4, 1)            # JBD2_DESCRIPTOR_BLOCK
struct.pack_into('>I', desc, 8, seq)
struct.pack_into('>I', desc, 12, TARGET)      # t_blocknr
struct.pack_into('>H', desc, 16, 0)           # t_checksum
struct.pack_into('>H', desc, 18, 0x0008)      # LAST_TAG, uuid follows
desc[20:36] = b'\x00'*16
d[jb[pos]*BS:(jb[pos]+1)*BS] = desc
d[jb[pos+1]*BS:(jb[pos+1]+1)*BS] = good

commit = bytearray(BS)
struct.pack_into('>I', commit, 0, 0xC03B3998)
struct.pack_into('>I', commit, 4, 2)          # JBD2_COMMIT_BLOCK
struct.pack_into('>I', commit, 8, seq)
d[jb[pos+2]*BS:(jb[pos+2]+1)*BS] = commit

struct.pack_into('>I', d, jsb_off+0x1C, pos)  # s_start
struct.pack_into('>I', d, jsb_off+0x18, seq)  # s_sequence
inc = struct.unpack_from('<I', d, 1024+0x60)[0]
struct.pack_into('<I', d, 1024+0x60, inc | 0x4)   # EXT4_FEATURE_INCOMPAT_RECOVER
open(IMG,'wb').write(d)
print("crafted %s: target block %d, journal pos %d seq %d, incompat 0x%08x"
      % (IMG, TARGET, pos, seq, inc | 4))
