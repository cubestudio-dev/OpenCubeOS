#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Local aid for the WP-11b-fix1 KI-WP11B-11 investigation (not project code).
# Boots an ISO several times and issues <n> fork commands per boot, keeping
# the full serial log of every boot.  Prints one summary line per boot with
# the number of FORKDBG reports, of kernel panics and of lost prompts.
#
# Usage: fix1_fork_loop.sh <iso> <boots> <forks-per-boot> <out-dir> [command]
set -u
ISO="${1:?iso}"; BOOTS="${2:?boots}"; N="${3:?forks per boot}"; OUT="${4:?out dir}"
CMD="${5:-stats}"
mkdir -p "$OUT"
export OC_TOOLS=/home/z/my-project/download/toolchain
export PATH="$OC_TOOLS/usr/bin:$PATH"
export LD_LIBRARY_PATH="$OC_TOOLS/usr/lib/x86_64-linux-gnu:$OC_TOOLS/lib/x86_64-linux-gnu"
export PYTHONPATH=/home/z/my-project/download/pydeps
export OC_CMD_TIMEOUT=60
CMDS=()
for ((i = 0; i < N; i++)); do CMDS+=("$CMD"); done
for ((b = 1; b <= BOOTS; b++)); do
    LOG="$OUT/forkloop-$(printf '%03d' "$b").log.txt"
    taskset -c "${FIX1_PIN_CPU:-0-1}" python3 /home/z/projects/OpenCubeOS/scripts/qemu_runner_alt.py "$ISO" "${CMDS[@]}" > "$LOG" 2>&1
    rc=$?
    dbg=$(grep -c "FORKDBG" "$LOG")
    pan=$(grep -c "KERNEL PANIC" "$LOG")
    to=$(grep -c "runner\] TIMEOUT\|runner\] EOF" "$LOG")
    printf 'boot %3d: exit=%d forks=%d FORKDBG lines=%d panics=%d lost-prompts=%d\n' \
        "$b" "$rc" "$N" "$dbg" "$pan" "$to"
done
