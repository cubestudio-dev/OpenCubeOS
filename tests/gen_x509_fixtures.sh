#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS - fixtures of tests/host_x509_test.c, live-captured.
#
# The X.509 host test validates REAL site certificate chains with the
# kernel's own parser and chain verifier.  For each site the certificate
# chain as served today is captured with `openssl s_client -showcerts`
# and stored as cert0.der .. cert2.der.  A site that cannot be reached from
# this host is reported; the test then skips that site.
#
# Usage: tests/gen_x509_fixtures.sh [dir]
#   dir  where the chains go (default /tmp/chain_fix, the test's default)
# Exit code: the number of sites that could not be captured.
set -uo pipefail

OUT="${1:-/tmp/chain_fix}"
SITES="cubestudio-dev.github.io www.google.com www.cloudflare.com"
missing=0
for site in $SITES; do
    work="$(mktemp -d /tmp/oc-chain.XXXXXX)"
    if ! echo | timeout 40 openssl s_client -connect "$site:443" -servername "$site" \
            -showcerts > "$work/chain.pem" 2>/dev/null; then
        echo "$site: not captured (openssl s_client did not connect)"
        missing=$((missing + 1)); rm -rf "$work"; continue
    fi
    n=$(command grep -c "BEGIN CERTIFICATE" "$work/chain.pem")
    if [ "$n" -lt 3 ]; then
        echo "$site: not captured ($n certificate(s) in the chain, 3 needed)"
        missing=$((missing + 1)); rm -rf "$work"; continue
    fi
    mkdir -p "$OUT/$site"
    i=0
    while [ "$i" -lt 3 ]; do
        awk -v n="$i" 'BEGIN { c = -1 } /BEGIN CERTIFICATE/ { c++ } c == n { print }' "$work/chain.pem" \
            | openssl x509 -outform DER -out "$OUT/$site/cert$i.der" 2>/dev/null
        i=$((i + 1))
    done
    echo "$site: captured $i certificates -> $OUT/$site/cert0.der .. cert2.der"
    rm -rf "$work"
done
exit "$missing"
