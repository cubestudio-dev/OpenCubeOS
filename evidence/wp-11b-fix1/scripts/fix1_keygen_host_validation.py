#!/usr/bin/env python3
"""WP-11b-fix1 (KI-WP11B-14): host-side replicas of the guest's host-key
generation code, before and after the fix.

Nothing here touches the token or any manual.  Three parts:

1. the "halve until odd" loop of rsa_probable_prime() / rsa_modinv_e65537()
   with be_shr1() as it stood (shift towards byte 0) and as it is now;
2. the Miller-Rabin test with "pm1 = p + 1" (be_inc, as it stood) and with
   "pm1 = p - 1" (be_dec) on true primes;
3. the C functions as they are in the tree, compiled for the host from the
   source text (gcc): be_shr1() against integer halving and
   rsa_modinv_e65537() against (d * e) % phi == 1 on random prime pairs.

Usage: fix1_keygen_host_validation.py <repo-root> <out-file>
"""
import os
import random
import subprocess
import sys

REPO, OUT = sys.argv[1], sys.argv[2]
SRC = os.path.join(REPO, "ocos/services/net/src/svc_net_sshd.c")
lines = []


def say(s=""):
    lines.append(s)
    print(s)


# ---------------------------------------------------------------- 1
def shr_as_it_stood(a):
    """be_shr1() before the fix: each byte takes the top bit of its less
    significant neighbour (a doubling towards byte 0)."""
    n = len(a); b = list(a)
    for i in range(n - 1):
        b[i] = ((b[i] << 1) | (b[i + 1] >> 7)) & 0xFF
    b[n - 1] = (b[n - 1] << 1) & 0xFF
    return b


def shr_as_now(a):
    """be_shr1() after the fix: a[i] = (a[i] >> 1) | bit0(a[i-1]) << 7."""
    n = len(a); b = list(a)
    for i in range(n - 1, 0, -1):
        b[i] = ((b[i] >> 1) | ((b[i - 1] & 1) << 7)) & 0xFF
    b[0] >>= 1
    return b


def halving_loop(pm1, shr, limit=100000):
    r = list(pm1); s = 0
    while not (r[-1] & 1):
        r = shr(r); s += 1
        if s > limit:
            return "still looping after %d shifts, r = %s" % (s, bytes(r).hex())
    return "ended after %d shifts, r = %s" % (s, bytes(r).hex())


say("1) the halving loop of rsa_probable_prime() on p-1 of an odd p (always even)")
pm1 = (0x1234567890ABCDE0).to_bytes(16, "big")
say("   helper as it stood : " + halving_loop(pm1, shr_as_it_stood))
say("   helper as it is now : " + halving_loop(pm1, shr_as_now))

# ---------------------------------------------------------------- 2
BASES = [2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 49]


def mr(p, pm1):
    s = (pm1 & -pm1).bit_length() - 1
    r = pm1 >> s
    for b in BASES:
        y = pow(b, r, p)
        if y == 1 or y == pm1:
            continue
        hit = False
        for t in range(1, s):
            y = (y * y) % p
            if y == pm1:
                hit = True; break
            if y == 1:
                return 0
        if not hit:
            return 0
    return 1


def prime(bits):
    while True:
        c = random.getrandbits(bits) | (1 << (bits - 1)) | (1 << (bits - 2)) | 1
        if all(c % q for q in (3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37)):
            if all(pow(b, c - 1, c) == 1 for b in BASES[:8]):
                return c


random.seed(20261224)
rej_inc = acc_dec = 0
for _ in range(12):
    p = prime(256)
    rej_inc += 1 - mr(p, p + 1)
    acc_dec += mr(p, p - 1)
say("2) the Miller-Rabin test of rsa_probable_prime() on 12 true primes")
say("   pm1 = p+1 (be_inc, as it stood): %d of 12 rejected" % rej_inc)
say("   pm1 = p-1 (be_dec, as it is now): %d of 12 accepted" % acc_dec)

# ---------------------------------------------------------------- 3
src = open(SRC, encoding="utf-8").read()
i = src.index("/* ---- byte-array helpers (big-endian, fixed width) ---- */")
j = src.index("/* Verify (n, d) is a functional RSA pair:")
body = src[i:j]
helpers = body[:body.index("/* Miller-Rabin probable-prime test for an odd big-endian candidate.")]
inv = body[body.index("/* d = e^{-1} mod phi for e = 65537"):]
PRE = "#include <stdio.h>\n#include <string.h>\n#include <stdint.h>\n#include <stdlib.h>\n" \
      "typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef unsigned long usize;\n"
tmp = os.path.dirname(os.path.abspath(OUT))
shr_c = os.path.join(tmp, "fix1_shr_host.c"); shr_bin = shr_bin = shr_c[:-2]
inv_c = os.path.join(tmp, "fix1_modinv_host.c"); inv_bin = inv_c[:-2]
shr_fn = src[src.index("static void be_shr1(u8 *a, int len) {"):]
shr_fn = shr_fn[:shr_fn.index("\n}\n") + 3]
open(shr_c, "w").write(PRE + shr_fn + """
int main(void) { u8 a[256]; char line[520];
  while (fgets(line, sizeof(line), stdin)) {
    for (int i = 0; i < 256; i++) { unsigned v; sscanf(line + 2*i, "%2x", &v); a[i] = (u8)v; }
    be_shr1(a, 256);
    for (int i = 0; i < 256; i++) printf("%02x", a[i]);
    printf("\\n"); }
  return 0; }
""")
open(inv_c, "w").write(PRE + helpers + inv + """
int main(void) { char line[600]; u8 phi[256], d[256];
  while (fgets(line, sizeof(line), stdin)) {
    int n = (int)strlen(line);
    while (n && (line[n-1] == '\\n' || line[n-1] == '\\r')) line[--n] = 0;
    if (n != 512) { printf("BADLEN\\n"); fflush(stdout); continue; }
    for (int i = 0; i < 256; i++) { unsigned v; sscanf(line + 2*i, "%2x", &v); phi[i] = (u8)v; }
    if (rsa_modinv_e65537(phi, 256, d) != 0) { printf("NOINV\\n"); fflush(stdout); continue; }
    for (int i = 0; i < 256; i++) printf("%02x", d[i]);
    printf("\\n"); fflush(stdout); }
  return 0; }
""")
for c, b in ((shr_c, shr_bin), (inv_c, inv_bin)):
    r = subprocess.run(["gcc", "-O1", "-o", b, c], capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit("host compile failed: " + r.stderr[:400])
random.seed(3)
vals = [random.getrandbits(2048) & ~1 for _ in range(2000)] + [2, 4, 8, 512, 1 << 2047, 0xF90C0]
out = subprocess.run([shr_bin], input="".join("%0512x\n" % v for v in vals), capture_output=True, text=True).stdout.split()
wrong = sum(1 for v, r in zip(vals, out) if int(r, 16) != v >> 1)
say("3) the C functions of the tree, compiled for the host (gcc -O1) from the source text")
say("   be_shr1(): %d values of 2048 bits (incl. 2, 4, 8, 512, 2^2047, 0xF90C0): wrong = %d" % (len(vals), wrong))


def isprime(n):
    if n < 2:
        return False
    for p in (2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37):
        if n % p == 0:
            return n == p
    d, s = n - 1, 0
    while d % 2 == 0:
        d //= 2; s += 1
    for a in (2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37):
        x = pow(a, d, n)
        if x in (1, n - 1):
            continue
        for _ in range(s - 1):
            x = x * x % n
            if x == n - 1:
                break
        else:
            return False
    return True


def quick_prime(n):
    """generation of the 1024-bit test primes: trial division + bases 2 and 3"""
    for q in (3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37):
        if n % q == 0:
            return False
    return all(pow(a, n - 1, n) == 1 for a in (2, 3))


random.seed(77)
cases = []
for i in range(100):                     # 1024-bit: the size of the host key primes
    p = random.getrandbits(1024) | 1 | (3 << 1022); q = random.getrandbits(1024) | 1 | (3 << 1022)
    while not quick_prime(p):
        p += 2
    while not quick_prime(q):
        q += 2
    cases.append((p, q))
for i in range(704):
    if i < 400:
        p = random.getrandbits(256) | 1 | (3 << 254); q = random.getrandbits(256) | 1 | (3 << 254)
    elif i < 700:
        p = random.getrandbits(40) | 1 | (3 << 38); q = random.getrandbits(40) | 1 | (3 << 38)
    elif i == 700:
        p, q = 3, 5
    elif i == 701:
        p, q = 3, 257
    else:
        p, q = 5, 7
    while not isprime(p):
        p += 2
    while not isprime(q):
        q += 2
    cases.append((p, q))
x = 65537 * 2 + 1
while not isprime(x):
    x += 2 * 65537
y = x + 2 * 65537
while not isprime(y):
    y += 2 * 65537
cases += [(x, 1009), (x, y), (2, 3)]       # 65537 | phi: no inverse exists
out = subprocess.run([inv_bin], input="".join("%0512x\n" % ((p - 1) * (q - 1)) for p, q in cases),
                     capture_output=True, text=True).stdout.split()
ok = bad = refused = 0
for (p, q), d in zip(cases, out):
    phi = (p - 1) * (q - 1)
    if d == "NOINV":
        if (p - 1) % 65537 == 0 or (q - 1) % 65537 == 0 or phi == 0:
            refused += 1
        else:
            bad += 1
        continue
    d = int(d, 16)
    if (d * 65537) % phi == 1 and 0 <= d < phi:
        ok += 1
    else:
        bad += 1
say("   rsa_modinv_e65537(): %d prime pairs (1024-bit, 256-bit, 40-bit, tiny, and two with 65537 | phi):" % len(cases))
say("      d*e == 1 (mod phi) and 0 <= d < phi: %d | wrong: %d | correctly refused: %d" % (ok, bad, refused))
open(OUT, "w", encoding="utf-8").write("\n".join(lines) + "\n")
