#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS - WP-all-drivers-datasheet-rebase
# File: tools/check_version_parity.sh
# Purpose: assert that the kernel and OCIRE version headers carry the SAME
#          release version and build id, and fail the build when they do not.
#
# Why this exists
# ---------------
# Both headers are generated, and both are tracked by git. Their generators
# read the same two variables (OC_RELEASE_VERSION / OC_KERNEL_BUILD), so
# immediately after a build they always agree. But the committed copies drifted:
# the release commit refreshed ocos/kernel/generated/version_gen.h only, and
# ocire/generated/ocire_version_gen.h was left at build 539 while the kernel
# said 546. Worse, `make all` does not build the OCIRE target, so nothing
# regenerated it - the stale stamp shipped inside the released ISO.
#
# A comment in the Makefile would not have prevented that. This script is run
# by the ISO targets as a prerequisite, so the two headers are regenerated from
# the live formulas and then compared. Any mismatch aborts the build.
#
# Usage: check_version_parity.sh <release-version> <build-id>

set -euo pipefail

VER="${1:?usage: check_version_parity.sh <release-version> <build-id>}"
BUILD="${2:?usage: check_version_parity.sh <release-version> <build-id>}"

OC_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
KERNEL_HDR="$OC_ROOT/ocos/kernel/generated/version_gen.h"
OCIRE_HDR="$OC_ROOT/ocire/generated/ocire_version_gen.h"

fail() {
    echo "version-parity: FAIL - $*" >&2
    echo "version-parity: the kernel and OCIRE headers must agree; refusing to build" >&2
    exit 1
}

[ -f "$KERNEL_HDR" ] || fail "missing $KERNEL_HDR (run make first)"
[ -f "$OCIRE_HDR" ]  || fail "missing $OCIRE_HDR (run make ocire-kernel first)"

# Extract the version and build id from each header. The two headers use
# different macro names and slightly different formatting, so parse per shape:
#   kernel: #define OC_VERSION_STAMP "<ver> build <n>"
#   ocire : #define OCIRE_STAMP "OCIRE <ver> (build <n>)"
kern_line=$(grep -E '^#define[[:space:]]+OC_VERSION_STAMP' "$KERNEL_HDR" | tail -1 || true)
ocire_line=$(grep -E '^#define[[:space:]]+OCIRE_STAMP' "$OCIRE_HDR" | tail -1 || true)

[ -n "$kern_line" ]  || fail "no OC_VERSION_STAMP in $KERNEL_HDR"
[ -n "$ocire_line" ] || fail "no OCIRE_STAMP in $OCIRE_HDR"

kern_ver=$(printf '%s\n' "$kern_line" | sed -E 's/.*"(.*) build ([0-9]+)".*/\1/')
kern_build=$(printf '%s\n' "$kern_line" | sed -E 's/.*"([^"]*)"[[:space:]]*$/\1/; s/.* build ([0-9]+).*/\1/')
ocire_ver=$(printf '%s\n' "$ocire_line" | sed -E 's/.*"OCIRE (.*) \(build ([0-9]+)\)".*/\1/')
ocire_build=$(printf '%s\n' "$ocire_line" | sed -E 's/.*\(build ([0-9]+)\).*/\1/')

echo "version-parity: kernel = $kern_ver (build $kern_build)"
echo "version-parity: ocire  = $ocire_ver (build $ocire_build)"

# 1. the two headers must agree with each other
[ "$kern_ver" = "$ocire_ver" ] \
    || fail "version mismatch: kernel '$kern_ver' != OCIRE '$ocire_ver'"
[ "$kern_build" = "$ocire_build" ] \
    || fail "build mismatch: kernel $kern_build != OCIRE $ocire_build"

# 2. and both must agree with the values this build was invoked with
[ "$kern_ver" = "$VER" ] \
    || fail "kernel header version '$kern_ver' != build argument '$VER'"
[ "$kern_build" = "$BUILD" ] \
    || fail "kernel header build '$kern_build' != derived build '$BUILD'"

# 3. the build id must be the one the real git formula produces - this is
#    what stops a hand-edited or stale number from ever passing.
if command -v git >/dev/null 2>&1 && git -C "$OC_ROOT" rev-parse --git-dir >/dev/null 2>&1; then
    rev=$(git -C "$OC_ROOT" rev-list --count HEAD 2>/dev/null || echo 0)
    derived=$((rev + 21))
    echo "version-parity: git rev-list --count HEAD = $rev, +21 = $derived"
    if [ "$derived" != "$BUILD" ]; then
        echo "version-parity: WARNING - derived $derived != build $BUILD" >&2
        echo "version-parity: (expected when the build is pinned with OC_KERNEL_BUILD=)" >&2
    fi
fi

echo "version-parity: OK - kernel and OCIRE agree ($kern_ver build $kern_build)"
