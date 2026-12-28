#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS - fixtures of tests/host_rsa_test.c, generated with openssl.
#
# The RSA host test verifies openssl-made signatures with the kernel's own
# verify code (crypto_rsa_verify_pkcs1 / crypto_rsa_verify_pss in
# ocos/services/crypto).  It needs six files; until this script they were
# made by hand on one host and the test reported SKIP-FIXTURE everywhere
# else.  Nothing here is secret: the private key is thrown away.
#
# Usage: tests/gen_rsa_fixtures.sh [dir] [bits]
#   dir   where the six files go (default /tmp/rsa_fix, the test's default)
#   bits  RSA modulus size (default 2048; the test's buffers take up to 4608)
set -euo pipefail

OUT="${1:-/tmp/rsa_fix}"
BITS="${2:-2048}"
WORK="$(mktemp -d /tmp/oc-rsa-fix.XXXXXX)"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$OUT"

openssl genrsa -out "$WORK/key.pem" "$BITS" 2>/dev/null

# n.bin / e.bin: modulus and public exponent, big-endian, unsigned
python3 -I - "$WORK/key.pem" "$OUT" "$BITS" <<'PY'
import re, subprocess, sys
key, out, bits = sys.argv[1:4]
text = subprocess.run(["openssl", "rsa", "-in", key, "-text", "-noout"],
                      capture_output=True, text=True, check=True).stdout
# the modulus block: every line after "modulus:" that holds hex byte pairs
# (the last byte of a line has no trailing colon)
h = ""
for line in text.split("modulus:", 1)[1].splitlines()[1:]:
    if not re.fullmatch(r"\s*((?:[0-9a-fA-F]{2}:?)+\s*)", line):
        break
    h += re.sub(r"[^0-9a-fA-F]", "", line)
n = int(h, 16)
e = int(re.search(r"publicExponent:\s*(\d+)", text).group(1))
# the verify code takes the modulus length in bytes as the RSA length k, so the
# modulus is written with every byte of the key size (a leading zero byte kept)
nb = n.to_bytes(int(bits) // 8, "big")
eb = e.to_bytes((e.bit_length() + 7) // 8, "big")
open(out + "/n.bin", "wb").write(nb)
open(out + "/e.bin", "wb").write(eb)
print("n.bin %d bytes, e.bin %d bytes" % (len(nb), len(eb)))
PY

printf 'Open Cube OS host RSA verify fixture: PKCS#1 v1.5\n' > "$WORK/msg1.bin"
printf 'Open Cube OS host RSA verify fixture: PSS with a 32-byte salt\n' > "$WORK/msg2.bin"

# PKCS#1 v1.5: digest, signature (openssl dgst -sign pads v1.5 by default)
openssl dgst -sha256 -binary -out "$OUT/hash.bin" "$WORK/msg1.bin"
openssl dgst -sha256 -sign "$WORK/key.pem" -out "$OUT/sig_pkcs1.bin" "$WORK/msg1.bin"

# RSASSA-PSS with a 32-byte salt (pkeyutl signs the digest and takes the
# padding controls; `dgst -sigopt padding_mode:...` is rejected by OpenSSL 3)
openssl dgst -sha256 -binary -out "$OUT/hash_pss.bin" "$WORK/msg2.bin"
openssl pkeyutl -sign -inkey "$WORK/key.pem" -pkeyopt digest:sha256 \
    -pkeyopt rsa_padding_mode:pss -pkeyopt rsa_pss_saltlen:32 \
    -in "$OUT/hash_pss.bin" -out "$OUT/sig_pss.bin"

ls -l "$OUT/n.bin" "$OUT/e.bin" "$OUT/hash.bin" "$OUT/sig_pkcs1.bin" \
      "$OUT/hash_pss.bin" "$OUT/sig_pss.bin" | awk '{ print $5, $NF }'
echo "fixtures written to $OUT (private key discarded)"
