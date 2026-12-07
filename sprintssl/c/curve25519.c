/* X25519 (RFC 7748) and Ed25519 (RFC 8032). Field arithmetic modulo 2^255 - 19 on five 51-bit limbs with 128-bit products (the "donna-c64" layout);
 * every operation on secret data is branch-free and index-free. */
#include <string.h>
#include "sslcore.h"

__extension__ typedef unsigned __int128 u128;
typedef uint64_t gf[5];
#define MASK51 0x7ffffffffffffULL
static const gf gf0 = {0, 0, 0, 0, 0}, gf1 = {1, 0, 0, 0, 0};
static const gf D = {0x34dca135978a3ULL, 0x1a8283b156ebdULL, 0x5e7a26001c029ULL, 0x739c663a03cbbULL, 0x52036cee2b6ffULL};
static const gf D2 = {0x69b9426b2f159ULL, 0x35050762add7aULL, 0x3cf44c0038052ULL, 0x6738cc7407977ULL, 0x2406d9dc56dffULL};
static const gf X = {0x62d608f25d51aULL, 0x412a4b4f6592aULL, 0x75b7171a4b31dULL, 0x1ff60527118feULL, 0x216936d3cd6e5ULL};
static const gf Y = {0x6666666666658ULL, 0x4ccccccccccccULL, 0x1999999999999ULL, 0x3333333333333ULL, 0x6666666666666ULL};
static const gf I = {0x61b274a0ea0b0ULL, 0xd5a5fc8f189dULL, 0x7ef5e9cbd0c60ULL, 0x78595a6804c9eULL, 0x2b8324804fc1dULL};
static const uint8_t ELL[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
                                0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};

static void set25519(gf r, const gf a) { memcpy(r, a, sizeof(gf)); }
static uint64_t ld64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}
static void unpack25519(gf o, const uint8_t *n) {          /* the top bit is ignored */
    o[0] = ld64(n) & MASK51;
    o[1] = (ld64(n + 6) >> 3) & MASK51;
    o[2] = (ld64(n + 12) >> 6) & MASK51;
    o[3] = (ld64(n + 19) >> 1) & MASK51;
    o[4] = (ld64(n + 24) >> 12) & MASK51;
}
static void carry(gf o) {
    uint64_t c;
    c = o[0] >> 51; o[0] &= MASK51; o[1] += c;
    c = o[1] >> 51; o[1] &= MASK51; o[2] += c;
    c = o[2] >> 51; o[2] &= MASK51; o[3] += c;
    c = o[3] >> 51; o[3] &= MASK51; o[4] += c;
    c = o[4] >> 51; o[4] &= MASK51; o[0] += c * 19;
}
static void fadd(gf o, const gf a, const gf b) { for (int i = 0; i < 5; i++) o[i] = a[i] + b[i]; }
static void fsub(gf o, const gf a, const gf b) {            /* a + 2p - b: limbs of the inputs stay below 2^52 */
    o[0] = a[0] + 0xfffffffffffdaULL - b[0];
    for (int i = 1; i < 5; i++) o[i] = a[i] + 0xffffffffffffeULL - b[i];
    carry(o);
}
static void fmul(gf o, const gf a, const gf b) {
    uint64_t b1_19 = b[1] * 19, b2_19 = b[2] * 19, b3_19 = b[3] * 19, b4_19 = b[4] * 19;
    u128 r0 = (u128)a[0] * b[0] + (u128)a[1] * b4_19 + (u128)a[2] * b3_19 + (u128)a[3] * b2_19 + (u128)a[4] * b1_19;
    u128 r1 = (u128)a[0] * b[1] + (u128)a[1] * b[0] + (u128)a[2] * b4_19 + (u128)a[3] * b3_19 + (u128)a[4] * b2_19;
    u128 r2 = (u128)a[0] * b[2] + (u128)a[1] * b[1] + (u128)a[2] * b[0] + (u128)a[3] * b4_19 + (u128)a[4] * b3_19;
    u128 r3 = (u128)a[0] * b[3] + (u128)a[1] * b[2] + (u128)a[2] * b[1] + (u128)a[3] * b[0] + (u128)a[4] * b4_19;
    u128 r4 = (u128)a[0] * b[4] + (u128)a[1] * b[3] + (u128)a[2] * b[2] + (u128)a[3] * b[1] + (u128)a[4] * b[0];
    uint64_t c;
    uint64_t t0 = (uint64_t)r0 & MASK51; c = (uint64_t)(r0 >> 51);
    r1 += c; uint64_t t1 = (uint64_t)r1 & MASK51; c = (uint64_t)(r1 >> 51);
    r2 += c; uint64_t t2 = (uint64_t)r2 & MASK51; c = (uint64_t)(r2 >> 51);
    r3 += c; uint64_t t3 = (uint64_t)r3 & MASK51; c = (uint64_t)(r3 >> 51);
    r4 += c; uint64_t t4 = (uint64_t)r4 & MASK51; c = (uint64_t)(r4 >> 51);
    t0 += c * 19; c = t0 >> 51; t0 &= MASK51; t1 += c;
    o[0] = t0; o[1] = t1; o[2] = t2; o[3] = t3; o[4] = t4;
}
static void fsq(gf o, const gf a) { fmul(o, a, a); }
static void fmul_small(gf o, const gf a, uint64_t k) {
    u128 t[5];
    for (int i = 0; i < 5; i++) t[i] = (u128)a[i] * k;
    uint64_t c = 0;
    for (int i = 0; i < 5; i++) {
        t[i] += c;
        o[i] = (uint64_t)t[i] & MASK51;
        c = (uint64_t)(t[i] >> 51);
    }
    o[0] += c * 19;
    carry(o);
}
static void sel25519(gf p, gf q, uint64_t b) {                 /* swap when b == 1 */
    uint64_t c = 0 - b;
    for (int i = 0; i < 5; i++) {
        uint64_t t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}
static void pack25519(uint8_t *o, const gf n) {
    gf t;
    set25519(t, n);
    carry(t); carry(t);
    uint64_t q = (t[0] + 19) >> 51;                          /* q = 1 when t >= p */
    q = (t[1] + q) >> 51; q = (t[2] + q) >> 51; q = (t[3] + q) >> 51; q = (t[4] + q) >> 51;
    t[0] += 19 * q;
    uint64_t c = t[0] >> 51; t[0] &= MASK51; t[1] += c;
    c = t[1] >> 51; t[1] &= MASK51; t[2] += c;
    c = t[2] >> 51; t[2] &= MASK51; t[3] += c;
    c = t[3] >> 51; t[3] &= MASK51; t[4] += c;
    t[4] &= MASK51;
    uint64_t w0 = t[0] | (t[1] << 51), w1 = (t[1] >> 13) | (t[2] << 38), w2 = (t[2] >> 26) | (t[3] << 25), w3 = (t[3] >> 39) | (t[4] << 12);
    uint64_t w[4] = {w0, w1, w2, w3};
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 8; j++) o[8 * i + j] = (uint8_t)(w[i] >> (8 * j));
}
static int neq25519(const gf a, const gf b) {
    uint8_t c[32], d[32];
    pack25519(c, a);
    pack25519(d, b);
    uint8_t x = 0;
    for (int i = 0; i < 32; i++) x |= (uint8_t)(c[i] ^ d[i]);
    return x != 0;
}
static uint8_t par25519(const gf a) {
    uint8_t d[32];
    pack25519(d, a);
    return d[0] & 1;
}
static void fsqn(gf o, const gf a, int n) {
    fsq(o, a);
    for (int i = 1; i < n; i++) fsq(o, o);
}
/* z^(2^250 - 1) and z^11 (shared by the inversion and the square root exponent) */
static void pow_250(gf t1, gf z11, const gf z) {
    gf t0, t2, t3;
    fsq(t0, z);
    fsqn(t1, t0, 2);
    fmul(t1, z, t1);                  /* z^9 */
    fmul(t0, t0, t1);                 /* z^11 */
    set25519(z11, t0);
    fsq(t2, t0);
    fmul(t1, t1, t2);                 /* 2^5 - 1 */
    fsqn(t2, t1, 5);  fmul(t1, t2, t1);          /* 2^10 - 1 */
    fsqn(t2, t1, 10); fmul(t2, t2, t1);          /* 2^20 - 1 */
    fsqn(t3, t2, 20); fmul(t2, t3, t2);          /* 2^40 - 1 */
    fsqn(t2, t2, 10); fmul(t1, t2, t1);          /* 2^50 - 1 */
    fsqn(t2, t1, 50); fmul(t2, t2, t1);          /* 2^100 - 1 */
    fsqn(t3, t2, 100); fmul(t2, t3, t2);         /* 2^200 - 1 */
    fsqn(t2, t2, 50); fmul(t1, t2, t1);          /* 2^250 - 1 */
}
static void inv25519(gf o, const gf i) {
    gf t, z11;
    pow_250(t, z11, i);
    fsqn(t, t, 5);
    fmul(o, t, z11);                  /* z^(2^255 - 21) */
}
static void pow2523(gf o, const gf i) {
    gf t, z11;
    pow_250(t, z11, i);
    fsqn(t, t, 2);
    fmul(o, t, i);                    /* z^(2^252 - 3) */
}

void ssl_x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]) {
    uint8_t z[32];
    gf x1, x2, z2, x3, z3, a, aa, b, bb, e, c, d, da, cb;
    memcpy(z, scalar, 32);
    z[31] = (uint8_t)((z[31] & 127) | 64);
    z[0] &= 248;
    unpack25519(x1, point);
    set25519(x2, gf1); set25519(z2, gf0); set25519(x3, x1); set25519(z3, gf1);
    uint64_t swap = 0;
    for (int i = 254; i >= 0; i--) {
        uint64_t k = (z[i >> 3] >> (i & 7)) & 1;
        swap ^= k;
        sel25519(x2, x3, swap); sel25519(z2, z3, swap);
        swap = k;
        fadd(a, x2, z2); fsq(aa, a);
        fsub(b, x2, z2); fsq(bb, b);
        fsub(e, aa, bb);
        fadd(c, x3, z3);
        fsub(d, x3, z3);
        fmul(da, d, a);
        fmul(cb, c, b);
        fadd(x3, da, cb); fsq(x3, x3);
        fsub(z3, da, cb); fsq(z3, z3); fmul(z3, z3, x1);
        fmul(x2, aa, bb);
        fmul_small(z2, e, 121665); fadd(z2, z2, aa); fmul(z2, z2, e);
    }
    sel25519(x2, x3, swap); sel25519(z2, z3, swap);
    inv25519(z2, z2);
    fmul(x2, x2, z2);
    pack25519(out, x2);
    memset(z, 0, sizeof z);
}
void ssl_x25519_base(uint8_t out[32], const uint8_t scalar[32]) {
    uint8_t nine[32] = {9};
    ssl_x25519(out, scalar, nine);
}

/* ---- Ed25519 ---- */
static void eadd(gf p[4], gf q[4]) {
    gf a, b, c, d, t, e, f, g, h;
    fsub(a, p[1], p[0]); fsub(t, q[1], q[0]); fmul(a, a, t);
    fadd(b, p[0], p[1]); fadd(t, q[0], q[1]); fmul(b, b, t);
    fmul(c, p[3], q[3]); fmul(c, c, D2);
    fmul(d, p[2], q[2]); fadd(d, d, d);
    fsub(e, b, a); fsub(f, d, c); fadd(g, d, c); fadd(h, b, a);
    fmul(p[0], e, f); fmul(p[1], h, g); fmul(p[2], g, f); fmul(p[3], e, h);
}
static void cswap(gf p[4], gf q[4], uint8_t b) {
    for (int i = 0; i < 4; i++) sel25519(p[i], q[i], b);
}
static void epack(uint8_t *r, gf p[4]) {
    gf tx, ty, zi;
    inv25519(zi, p[2]);
    fmul(tx, p[0], zi);
    fmul(ty, p[1], zi);
    pack25519(r, ty);
    r[31] ^= (uint8_t)(par25519(tx) << 7);
}
static void scalarmult(gf p[4], gf q[4], const uint8_t *s) {
    set25519(p[0], gf0); set25519(p[1], gf1); set25519(p[2], gf1); set25519(p[3], gf0);
    for (int i = 255; i >= 0; i--) {
        uint8_t b = (uint8_t)((s[i / 8] >> (i & 7)) & 1);
        cswap(p, q, b);
        eadd(q, p);
        eadd(p, p);
        cswap(p, q, b);
    }
}
static void scalarbase(gf p[4], const uint8_t *s) {
    gf q[4];
    set25519(q[0], X); set25519(q[1], Y); set25519(q[2], gf1); fmul(q[3], X, Y);
    scalarmult(p, q, s);
}
static void modL(uint8_t *r, int64_t x[64]) {
    int64_t carry;
    for (int i = 63; i >= 32; i--) {
        carry = 0;
        for (int j = i - 32; j < i - 12; j++) {
            x[j] += carry - 16 * x[i] * ELL[j - (i - 32)];
            carry = (x[j] + 128) >> 8;
            x[j] -= carry * 256;
        }
        x[i - 12] += carry;
        x[i] = 0;
    }
    carry = 0;
    for (int j = 0; j < 32; j++) {
        x[j] += carry - (x[31] >> 4) * ELL[j];
        carry = x[j] >> 8;
        x[j] &= 255;
    }
    for (int j = 0; j < 32; j++) x[j] -= carry * ELL[j];
    for (int i = 0; i < 32; i++) {
        x[i + 1] += x[i] >> 8;
        r[i] = (uint8_t)(x[i] & 255);
    }
}
static void reduce64(uint8_t r[64]) {
    int64_t x[64];
    for (int i = 0; i < 64; i++) x[i] = r[i];
    for (int i = 0; i < 64; i++) r[i] = 0;
    modL(r, x);
}
static void sha512_3(uint8_t out[64], const uint8_t *a, size_t al, const uint8_t *b, size_t bl, const uint8_t *c, size_t cl) {
    ssl_sha512_ctx h;
    ssl_sha512_init(&h, 0);
    ssl_sha512_update(&h, a, al);
    ssl_sha512_update(&h, b, bl);
    ssl_sha512_update(&h, c, cl);
    ssl_sha512_final(&h, out);
}

void ssl_ed25519_pub(uint8_t pub[32], const uint8_t seed[32]) {
    uint8_t d[64];
    gf p[4];
    ssl_hash(512, seed, 32, d);
    d[0] &= 248; d[31] &= 127; d[31] |= 64;
    scalarbase(p, d);
    epack(pub, p);
}
void ssl_ed25519_sign(uint8_t sig[64], const uint8_t *msg, size_t n, const uint8_t seed[32]) {
    uint8_t d[64], pub[32], r[64], h[64];
    gf p[4];
    ssl_hash(512, seed, 32, d);
    d[0] &= 248; d[31] &= 127; d[31] |= 64;
    scalarbase(p, d);
    epack(pub, p);
    sha512_3(r, d + 32, 32, msg, n, msg, 0);
    reduce64(r);
    scalarbase(p, r);
    epack(sig, p);
    sha512_3(h, sig, 32, pub, 32, msg, n);
    reduce64(h);
    int64_t x[64] = {0};
    for (int i = 0; i < 32; i++) x[i] = r[i];
    for (int i = 0; i < 32; i++)
        for (int j = 0; j < 32; j++) x[i + j] += (int64_t)h[i] * d[j];
    modL(sig + 32, x);
}
static int unpackneg(gf r[4], const uint8_t p[32]) {
    gf t, chk, num, den, den2, den4, den6;
    set25519(r[2], gf1);
    unpack25519(r[1], p);
    fsq(num, r[1]); fmul(den, num, D); fsub(num, num, r[2]); fadd(den, r[2], den);
    fsq(den2, den); fsq(den4, den2); fmul(den6, den4, den2);
    fmul(t, den6, num); fmul(t, t, den);
    pow2523(t, t);
    fmul(t, t, num); fmul(t, t, den); fmul(t, t, den); fmul(r[0], t, den);
    fsq(chk, r[0]); fmul(chk, chk, den);
    if (neq25519(chk, num)) fmul(r[0], r[0], I);
    fsq(chk, r[0]); fmul(chk, chk, den);
    if (neq25519(chk, num)) return -1;
    if (par25519(r[0]) == (p[31] >> 7)) fsub(r[0], gf0, r[0]);
    fmul(r[3], r[0], r[1]);
    return 0;
}
int ssl_ed25519_verify(const uint8_t sig[64], const uint8_t *msg, size_t n, const uint8_t pub[32]) {
    uint8_t t[32], h[64];
    gf p[4], q[4];
    /* S must be below the group order (RFC 8032 5.1.7) */
    int lt = 0;
    for (int i = 31; i >= 0; i--) {
        if (sig[32 + i] < ELL[i]) { lt = 1; break; }
        if (sig[32 + i] > ELL[i]) break;
    }
    if (!lt) return -1;
    if (unpackneg(q, pub)) return -1;
    sha512_3(h, sig, 32, pub, 32, msg, n);
    reduce64(h);
    scalarmult(p, q, h);
    scalarbase(q, sig + 32);
    eadd(p, q);
    epack(t, p);
    uint8_t d = 0;
    for (int i = 0; i < 32; i++) d |= (uint8_t)(t[i] ^ sig[i]);
    return d ? -1 : 0;
}
