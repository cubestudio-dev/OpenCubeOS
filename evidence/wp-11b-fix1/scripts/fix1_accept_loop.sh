#!/bin/bash
# WP-11b-fix1 (KI-WP11B-11) acceptance: <boots> boots x 60 forks on the fixed ISO.
# Usage: fix1_accept_loop.sh <iso> <boots> <out-dir-name>
export OC_TOOLS=/home/z/my-project/download/toolchain
export PATH=$OC_TOOLS/usr/bin:$PATH
export LD_LIBRARY_PATH=$OC_TOOLS/usr/lib/x86_64-linux-gnu:$OC_TOOLS/usr/lib/x86_64-linux-gnu:$OC_TOOLS/lib/x86_64-linux-gnu
export PYTHONPATH=/home/z/my-project/download/pydeps
cd /home/z/projects/OpenCubeOS
mkdir -p "download/evidence/$3"
bash scripts/fix1_fork_loop.sh "$1" "$2" 60 "download/evidence/$3" > "download/evidence/$3/loop.txt" 2>&1
echo "loop exit=$?" >> "download/evidence/$3/loop.txt"
