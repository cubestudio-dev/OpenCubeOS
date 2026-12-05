/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-happy-new-year-2027
 * File: ocos/l1apps/tm-vm/tmvm_sha256.c
 * Purpose: SHA-256 (FIPS 180-4), used by the time machine to prove that the
 *          payload it is about to execute really is the historical release's
 *          binary.
 *
 * WHY THIS MATTERS: the whole claim of this feature is "this is the REAL
 * WP-01/WP-02 kernel".  A payload read off a disk could have been swapped,
 * truncated or corrupted; executing it would then be a lie.  Every load
 * therefore hashes the bytes and compares against the sha256 recorded in the
 * asset metadata (itself taken from the released ISO).  A mismatch aborts
 * with a named error instead of running something else.
 *
 * Self-contained: ring 3 links no libc, and the L1 surface exposes no hashing
 * call, so the digest lives here (the kernel's crypto service is L0 and is not
 * reachable from an application by design). */
#include "tmvm.h"

static const tm_u32 K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
    0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
    0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
    0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
    0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

typedef struct {
    tm_u32 h[8];
    tm_u64 len;          /* total bytes hashed */
    tm_u8  buf[64];
    tm_u32 fill;
} sha256_ctx;

static tm_u32 ror32(tm_u32 x, int n) { return (x >> n) | (x << (32 - n)); }

static void sha256_block(sha256_ctx *c, const tm_u8 *p)
{
    tm_u32 w[64];
    tm_u32 a, b, cc, d, e, f, g, h;
    int i;

    for (i = 0; i < 16; i++) {
        w[i] = ((tm_u32)p[i * 4] << 24) | ((tm_u32)p[i * 4 + 1] << 16) |
               ((tm_u32)p[i * 4 + 2] << 8) | (tm_u32)p[i * 4 + 3];
    }
    for (i = 16; i < 64; i++) {
        tm_u32 s0 = ror32(w[i - 15], 7) ^ ror32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        tm_u32 s1 = ror32(w[i - 2], 17) ^ ror32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3];
    e = c->h[4]; f = c->h[5]; g = c->h[6]; h = c->h[7];

    for (i = 0; i < 64; i++) {
        tm_u32 S1 = ror32(e, 6) ^ ror32(e, 11) ^ ror32(e, 25);
        tm_u32 ch = (e & f) ^ ((~e) & g);
        tm_u32 t1 = h + S1 + ch + K[i] + w[i];
        tm_u32 S0 = ror32(a, 2) ^ ror32(a, 13) ^ ror32(a, 22);
        tm_u32 maj = (a & b) ^ (a & cc) ^ (b & cc);
        tm_u32 t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = cc; cc = b; b = a; a = t1 + t2;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
    c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

static void sha256_init(sha256_ctx *c)
{
    c->h[0] = 0x6a09e667; c->h[1] = 0xbb67ae85;
    c->h[2] = 0x3c6ef372; c->h[3] = 0xa54ff53a;
    c->h[4] = 0x510e527f; c->h[5] = 0x9b05688c;
    c->h[6] = 0x1f83d9ab; c->h[7] = 0x5be0cd19;
    c->len = 0;
    c->fill = 0;
}

static void sha256_update(sha256_ctx *c, const tm_u8 *p, tm_u32 n)
{
    tm_u32 i;
    c->len += n;
    for (i = 0; i < n; i++) {
        c->buf[c->fill++] = p[i];
        if (c->fill == 64) {
            sha256_block(c, c->buf);
            c->fill = 0;
        }
    }
}

static void sha256_final(sha256_ctx *c, tm_u8 out[32])
{
    tm_u64 bits = c->len * 8;
    tm_u8 pad = 0x80;
    tm_u8 lenb[8];
    int i;

    sha256_update(c, &pad, 1);
    {
        tm_u8 zero = 0;
        while (c->fill != 56) sha256_update(c, &zero, 1);
    }
    for (i = 0; i < 8; i++) lenb[i] = (tm_u8)(bits >> (56 - 8 * i));
    sha256_update(c, lenb, 8);

    for (i = 0; i < 8; i++) {
        out[i * 4]     = (tm_u8)(c->h[i] >> 24);
        out[i * 4 + 1] = (tm_u8)(c->h[i] >> 16);
        out[i * 4 + 2] = (tm_u8)(c->h[i] >> 8);
        out[i * 4 + 3] = (tm_u8)(c->h[i]);
    }
}

/* Hash `data` and write the hex digest (65 bytes including the NUL). */
void tm_sha256_hex(const tm_u8 *data, tm_u32 len, char out[65])
{
    static const char *hex = "0123456789abcdef";
    sha256_ctx c;
    tm_u8 d[32];
    int i;

    sha256_init(&c);
    sha256_update(&c, data, len);
    sha256_final(&c, d);
    for (i = 0; i < 32; i++) {
        out[i * 2]     = hex[d[i] >> 4];
        out[i * 2 + 1] = hex[d[i] & 0xF];
    }
    out[64] = 0;
}
