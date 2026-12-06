#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
"""gen_ssh_host_key.py: emit the /etc volume's SSH host key.

WHY THIS EXISTS
  services/net/svc_net_sshd.c generates its RSA-2048 host key with a
  Miller-Rabin loop that runs INSIDE the guest.  On real hardware that
  is a one-off cost of a few seconds and the result is cached in
  /etc/ssh_host_key, so every later boot loads it instantly.  Under
  QEMU's TCG interpreter the same loop takes longer than any sane test
  window: measured 900 s without completing, which is why the K-09
  inbound-SSH gate always stalled at

      [sshd] generating per-installation host key (RSA-2048, one-time)...

  and the host's SSH client saw "Connection reset by peer" - the port
  was forwarded, but the guest had not reached listen() yet.

  The /etc volume is rebuilt for every test run, so the cached key never
  survived to the next one and the slow path ran every single time.

WHAT IT EMITS
  The exact format net_sshd_hostkey_load() expects: a 512-byte file of
  n (256 bytes, big-endian) followed by d (256 bytes, big-endian).  The
  public exponent is fixed at 65537 by the guest implementation.  The
  key is verified with the same check the guest runs
  (m^d^e == m mod n), so a broken key fails HERE, at build time,
  instead of turning into a confusing runtime "host key file corrupt".

DETERMINISM
  The key is derived from a fixed project seed, not from the clock: the
  build promises byte-identical ISOs from two clean runs, and a
  random-per-build key would break that (and churn the OTA hash).
  This is a TEST/DEMO host key for a fixed, published build - same
  trust model as any vendor-shipped default key.  A real installation
  replaces it by deleting /etc/ssh_host_key and letting the guest
  generate its own; that path is unchanged.

Usage: gen_ssh_host_key.py <output-path>
"""
import random
import sys

SEED = 0x4F435353_48444B31          # "OCSS HDK1" - fixed project seed
E = 65537


def is_probable_prime(n, k=24):
    if n < 2:
        return False
    for p in (2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37):
        if n % p == 0:
            return n == p
    d, r = n - 1, 0
    while d % 2 == 0:
        d //= 2
        r += 1
    for round_i in range(k):
        a = random.Random((SEED ^ (n & 0xFFFFFFFF)) + round_i).randrange(2, n - 1)
        x = pow(a, d, n)
        if x in (1, n - 1):
            continue
        for _ in range(r - 1):
            x = pow(x, 2, n)
            if x == n - 1:
                break
        else:
            return False
    return True


def gen_prime(rng, bits):
    while True:
        c = rng.getrandbits(bits) | (1 << (bits - 1)) | (1 << (bits - 2)) | 1
        if is_probable_prime(c):
            return c


def selftest(n, d):
    """The same check the guest runs before accepting a key."""
    for m in (2, 42, 123456789, n - 3):
        if pow(pow(m, d, n), E, n) != m % n:
            return False
    return True


def main():
    if len(sys.argv) != 2:
        print("usage: gen_ssh_host_key.py <output-path>", file=sys.stderr)
        sys.exit(1)
    out = sys.argv[1]

    rng = random.Random(SEED)
    p = gen_prime(rng, 1024)
    q = gen_prime(rng, 1024)
    while q == p:
        q = gen_prime(rng, 1024)
    n = p * q
    d = pow(E, -1, (p - 1) * (q - 1))

    if n.bit_length() != 2048:
        print(f"gen_ssh_host_key: FATAL: n is {n.bit_length()} bits, expected 2048",
              file=sys.stderr)
        sys.exit(1)
    if not selftest(n, d):
        print("gen_ssh_host_key: FATAL: self-test failed (m^d^e != m mod n)",
              file=sys.stderr)
        sys.exit(1)

    blob = n.to_bytes(256, "big") + d.to_bytes(256, "big")
    with open(out, "wb") as f:
        f.write(blob)
    print(f"gen_ssh_host_key: {out} (RSA-2048, n||d, {len(blob)} bytes, self-test PASS)")


if __name__ == "__main__":
    main()
