/* Big numbers (32-bit limbs, Montgomery multiplication), RSA public operations, and the NIST curves P-256 and P-384 (ECDSA verification, ECDH).
 * Field arithmetic (mmul, fadd_, fsub_) is constant time. ECDH and public-key derivation (ssl_ecdh, ssl_ec_pub) use a fixed 4-bit window with the complete
 * addition formulas of Renes-Costello-Batina and a constant-time table scan, so no branch or memory index depends on the secret scalar.
 * ECDSA verification and RSA public operations only handle public values and keep the faster variable-time point multiplication. */
#include <string.h>
#include "sslcore.h"

#define MAXL 130
typedef struct {
    size_t n;
    uint32_t m[MAXL];
    uint32_t rr[MAXL];
    uint32_t n0;
    uint64_t n0_64;   /* -m^-1 mod 2^64, for the 64-bit limb path (even limb counts) */
} mont;
__extension__ typedef unsigned __int128 u128_t;

static int bn_load(uint32_t *r, size_t n, const uint8_t *b, size_t len) {
    while (len > 0 && *b == 0) { b++; len--; }
    if (len > 4 * n) return -1;
    memset(r, 0, n * 4);
    for (size_t i = 0; i < len; i++) r[i / 4] |= (uint32_t)b[len - 1 - i] << (8 * (i % 4));
    return 0;
}
/* fixed-length load for secrets: no skipping of leading zero bytes, so the work does not depend on the value */
static int bn_loadf(uint32_t *r, size_t n, const uint8_t *b, size_t len) {
    if (len > 4 * n) return -1;
    memset(r, 0, n * 4);
    for (size_t i = 0; i < len; i++) r[i / 4] |= (uint32_t)b[len - 1 - i] << (8 * (i % 4));
    return 0;
}
static void bn_store(uint8_t *out, size_t len, const uint32_t *a) {
    for (size_t i = 0; i < len; i++) out[len - 1 - i] = (uint8_t)(a[i / 4] >> (8 * (i % 4)));
}
static int bn_cmp(const uint32_t *a, const uint32_t *b, size_t n) {
    for (size_t i = n; i-- > 0;)
        if (a[i] != b[i]) return a[i] > b[i] ? 1 : -1;
    return 0;
}
static uint32_t bn_sub(uint32_t *r, const uint32_t *a, const uint32_t *b, size_t n) {
    uint64_t br = 0;
    for (size_t i = 0; i < n; i++) {
        uint64_t x = (uint64_t)a[i] - b[i] - br;
        r[i] = (uint32_t)x;
        br = (x >> 32) & 1;
    }
    return (uint32_t)br;
}
static uint32_t bn_add(uint32_t *r, const uint32_t *a, const uint32_t *b, size_t n) {
    uint64_t c = 0;
    for (size_t i = 0; i < n; i++) {
        uint64_t x = (uint64_t)a[i] + b[i] + c;
        r[i] = (uint32_t)x;
        c = x >> 32;
    }
    return (uint32_t)c;
}
/* if (top || o >= m) o -= m, without branching on the data */
static void ct_reduce(uint32_t *o, uint32_t top, const uint32_t *m, size_t n) {
    uint32_t d[MAXL];
    uint32_t br = bn_sub(d, o, m, n);
    uint32_t mask = 0 - (top | (br ^ 1));
    for (size_t i = 0; i < n; i++) o[i] = (d[i] & mask) | (o[i] & ~mask);
}
/* 1 when a >= b, without branching on the values */
static int ct_geq(const uint32_t *a, const uint32_t *b, size_t n) {
    uint64_t br = 0;
    for (size_t i = 0; i < n; i++) br = ((uint64_t)a[i] - b[i] - br) >> 63;
    return (int)(br ^ 1);
}
static int bn_iszero(const uint32_t *a, size_t n) {
    uint32_t x = 0;
    for (size_t i = 0; i < n; i++) x |= a[i];
    return x == 0;
}

static void mmul(const mont *mt, uint32_t *r, const uint32_t *a, const uint32_t *b);
#define mmul_n0 mmul
static int mont_init(mont *mt, const uint8_t *mod, size_t len) {
    while (len > 0 && *mod == 0) { mod++; len--; }
    if (len == 0 || (mod[len - 1] & 1) == 0) return -1;
    size_t n = (len + 3) / 4;
    if (n > 128) return -1;
    mt->n = n;
    memset(mt->m, 0, sizeof mt->m);
    bn_load(mt->m, n, mod, len);
    uint32_t inv = mt->m[0];
    for (int i = 0; i < 5; i++) inv *= 2 - mt->m[0] * inv;
    mt->n0 = 0 - inv;
    if ((n & 1) == 0) {
        uint64_t m0 = (uint64_t)mt->m[0] | ((uint64_t)mt->m[1] << 32), iv = m0;
        for (int i = 0; i < 6; i++) iv *= 2 - m0 * iv;
        mt->n0_64 = 0 - iv;
    }
    /* rr = 2^(64 n) mod m. Start from 2^(bits-1) (smaller than m), double up to R mod m = 2^(32 n) mod m (at most 32 steps), then double once more for the
       Montgomery form of 2 and square it up to the Montgomery form of 2^(32 n): about eleven multiplications instead of 64 n doublings. */
    uint32_t x[MAXL] = {0};
    size_t top = n * 32;
    while (top > 0 && ((mt->m[(top - 1) / 32] >> ((top - 1) % 32)) & 1) == 0) top--;
    x[(top - 1) / 32] = (uint32_t)1 << ((top - 1) % 32);
    for (size_t i = top - 1; i < 32 * n + 1; i++) {      /* 2^(top-1) -> 2^(32 n + 1): R mod m, then twice that */
        uint32_t c = bn_add(x, x, x, n);
        if (c || bn_cmp(x, mt->m, n) >= 0) bn_sub(x, x, mt->m, n);
        if (i + 1 == 32 * n) memcpy(mt->rr, x, n * 4);   /* R mod m: the Montgomery form of 1 */
    }
    uint32_t two[MAXL] = {0}, acc[MAXL] = {0};
    memcpy(two, x, n * 4);                               /* the Montgomery form of 2 */
    memcpy(acc, mt->rr, n * 4);                          /* the Montgomery form of 1 */
    size_t e = 32 * n;                                   /* 2^(32 n) = the square-and-multiply of 2 */
    for (int b = 63; b >= 0; b--) {
        if (((uint64_t)e >> b) == 0) continue;
        mmul_n0(mt, acc, acc, acc);
        if (((uint64_t)e >> b) & 1) mmul_n0(mt, acc, acc, two);
    }
    memset(mt->rr, 0, sizeof mt->rr);
    memcpy(mt->rr, acc, n * 4);
    return 0;
}
/* Montgomery product with 64-bit limbs (the same R = 2^(32 n), so the 32-bit representation is unchanged); n is even.
 * N (the limb count) is a compile-time constant in the specialised copies below, so the compiler unrolls the loops (P-256: 4, P-384: 6, RSA: 16 .. 64). */
static inline __attribute__((always_inline)) void mmul64_n(const mont *mt, uint32_t *r, const uint32_t *a32, const uint32_t *b32, size_t N) {
    uint64_t a[MAXL / 2], b[MAXL / 2], md[MAXL / 2], t[MAXL / 2 + 2] = {0};
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    memcpy(a, a32, N * 8); memcpy(b, b32, N * 8); memcpy(md, mt->m, N * 8);        /* two 32-bit limbs are one little-endian 64-bit limb */
#else
    for (size_t i = 0; i < N; i++) {
        a[i] = (uint64_t)a32[2 * i] | ((uint64_t)a32[2 * i + 1] << 32);
        b[i] = (uint64_t)b32[2 * i] | ((uint64_t)b32[2 * i + 1] << 32);
        md[i] = (uint64_t)mt->m[2 * i] | ((uint64_t)mt->m[2 * i + 1] << 32);
    }
#endif
    for (size_t i = 0; i < N; i++) {
        uint64_t c = 0;
        u128_t x;
        for (size_t j = 0; j < N; j++) {
            x = (u128_t)t[j] + (u128_t)a[j] * b[i] + c;
            t[j] = (uint64_t)x;
            c = (uint64_t)(x >> 64);
        }
        x = (u128_t)t[N] + c;
        t[N] = (uint64_t)x;
        t[N + 1] = (uint64_t)(x >> 64);
        uint64_t m = t[0] * mt->n0_64;
        x = (u128_t)t[0] + (u128_t)m * md[0];
        c = (uint64_t)(x >> 64);
        for (size_t j = 1; j < N; j++) {
            x = (u128_t)t[j] + (u128_t)m * md[j] + c;
            t[j - 1] = (uint64_t)x;
            c = (uint64_t)(x >> 64);
        }
        x = (u128_t)t[N] + c;
        t[N - 1] = (uint64_t)x;
        t[N] = t[N + 1] + (uint64_t)(x >> 64);
    }
    uint32_t o[MAXL];
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    memcpy(o, t, N * 8);
#else
    for (size_t i = 0; i < N; i++) { o[2 * i] = (uint32_t)t[i]; o[2 * i + 1] = (uint32_t)(t[i] >> 32); }
#endif
    ct_reduce(o, (uint32_t)t[N], mt->m, 2 * N);
    memcpy(r, o, N * 8);
}
static void mmul64(const mont *mt, uint32_t *r, const uint32_t *a, const uint32_t *b) {
    switch (mt->n / 2) {
    case 4: mmul64_n(mt, r, a, b, 4); break;
    case 6: mmul64_n(mt, r, a, b, 6); break;
    default: mmul64_n(mt, r, a, b, mt->n / 2); break;
    }
}
static void mmul(const mont *mt, uint32_t *r, const uint32_t *a, const uint32_t *b) {
    size_t n = mt->n;
    if ((n & 1) == 0) { mmul64(mt, r, a, b); return; }
    uint32_t t[MAXL + 2] = {0};
    for (size_t i = 0; i < n; i++) {
        uint64_t c = 0, x;
        for (size_t j = 0; j < n; j++) {
            x = (uint64_t)t[j] + (uint64_t)a[j] * b[i] + c;
            t[j] = (uint32_t)x;
            c = x >> 32;
        }
        x = (uint64_t)t[n] + c;
        t[n] = (uint32_t)x;
        t[n + 1] = (uint32_t)(x >> 32);
        uint32_t m = t[0] * mt->n0;
        x = (uint64_t)t[0] + (uint64_t)m * mt->m[0];
        c = x >> 32;
        for (size_t j = 1; j < n; j++) {
            x = (uint64_t)t[j] + (uint64_t)m * mt->m[j] + c;
            t[j - 1] = (uint32_t)x;
            c = x >> 32;
        }
        x = (uint64_t)t[n] + c;
        t[n - 1] = (uint32_t)x;
        t[n] = t[n + 1] + (uint32_t)(x >> 32);
    }
    ct_reduce(t, t[n], mt->m, n);
    memcpy(r, t, n * 4);
}
static void to_mont(const mont *mt, uint32_t *r, const uint32_t *a) { mmul(mt, r, a, mt->rr); }
static void from_mont(const mont *mt, uint32_t *r, const uint32_t *a) {
    uint32_t one[MAXL] = {0};
    one[0] = 1;
    mmul(mt, r, a, one);
}
/* r = a^e in the Montgomery domain; e is big-endian bytes */
static void mexp(const mont *mt, uint32_t *r, const uint32_t *a, const uint8_t *e, size_t el) {
    uint32_t acc[MAXL], one[MAXL] = {0};
    one[0] = 1;
    to_mont(mt, acc, one);
    for (size_t i = 0; i < el; i++)
        for (int b = 7; b >= 0; b--) {
            mmul(mt, acc, acc, acc);
            if ((e[i] >> b) & 1) mmul(mt, acc, acc, a);
        }
    memcpy(r, acc, mt->n * 4);
}

int ssl_rsa_public(const uint8_t *n, size_t nl, const uint8_t *e, size_t el, const uint8_t *in, size_t il, uint8_t *out) {
    mont mt;
    if (mont_init(&mt, n, nl)) return -1;
    uint32_t s[MAXL], sm[MAXL], r[MAXL];
    if (bn_load(s, mt.n, in, il) || bn_cmp(s, mt.m, mt.n) >= 0) return -1;
    to_mont(&mt, sm, s);
    mexp(&mt, r, sm, e, el);
    from_mont(&mt, r, r);
    bn_store(out, nl, r);
    return 0;
}

/* ---- elliptic curves y^2 = x^3 - 3x + b ---- */
typedef struct {
    size_t bytes, n;
    mont f, o;               /* arithmetic modulo p and modulo the group order */
    uint32_t b[12], gx[12], gy[12];     /* b, G in the p-Montgomery domain */
    uint8_t pm2[48], nm2[48];
    uint8_t nb[48];
} curve;
typedef struct {
    uint32_t x[12], y[12], z[12];       /* Jacobian, Montgomery domain; z = 0 is infinity */
} jpt;

static const char *P256_P = "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff";
static const char *P256_B = "5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b";
static const char *P256_N = "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551";
static const char *P256_GX = "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296";
static const char *P256_GY = "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5";
static const char *P384_P = "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000ffffffff";
static const char *P384_B = "b3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef";
static const char *P384_N = "ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973";
static const char *P384_GX = "aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7";
static const char *P384_GY = "3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f";

static void unhex(uint8_t *out, const char *h, size_t bytes) {
    for (size_t i = 0; i < bytes; i++) {
        uint8_t v = 0;
        for (int k = 0; k < 2; k++) {
            char c = h[2 * i + (size_t)k];
            v = (uint8_t)(v * 16 + (c <= '9' ? c - '0' : c - 'a' + 10));
        }
        out[i] = v;
    }
}
static int curve_init(curve *c, int id) {
    size_t bytes = id == 256 ? 32 : id == 384 ? 48 : 0;
    if (!bytes) return -1;
    c->bytes = bytes;
    c->n = bytes / 4;
    uint8_t p[48], n[48], t[48];
    unhex(p, id == 256 ? P256_P : P384_P, bytes);
    unhex(n, id == 256 ? P256_N : P384_N, bytes);
    memcpy(c->nb, n, bytes);
    if (mont_init(&c->f, p, bytes) || mont_init(&c->o, n, bytes)) return -1;
    uint32_t v[12];
    unhex(t, id == 256 ? P256_B : P384_B, bytes); bn_load(v, c->n, t, bytes); to_mont(&c->f, c->b, v);
    unhex(t, id == 256 ? P256_GX : P384_GX, bytes); bn_load(v, c->n, t, bytes); to_mont(&c->f, c->gx, v);
    unhex(t, id == 256 ? P256_GY : P384_GY, bytes); bn_load(v, c->n, t, bytes); to_mont(&c->f, c->gy, v);
    memcpy(c->pm2, p, bytes);
    memcpy(c->nm2, n, bytes);
    c->pm2[bytes - 1] = (uint8_t)(c->pm2[bytes - 1] - 2);      /* both end in ...ff or ...51 / ...73: no borrow */
    c->nm2[bytes - 1] = (uint8_t)(c->nm2[bytes - 1] - 2);
    return 0;
}

static void fadd_(const curve *c, uint32_t *r, const uint32_t *a, const uint32_t *b) {
    uint32_t car = bn_add(r, a, b, c->n);
    ct_reduce(r, car, c->f.m, c->n);
}
static void fsub_(const curve *c, uint32_t *r, const uint32_t *a, const uint32_t *b) {
    uint32_t mask = 0 - bn_sub(r, a, b, c->n);
    uint64_t cy = 0;
    for (size_t i = 0; i < c->n; i++) {
        uint64_t x = (uint64_t)r[i] + (c->f.m[i] & mask) + cy;
        r[i] = (uint32_t)x;
        cy = x >> 32;
    }
}
static void fmul_(const curve *c, uint32_t *r, const uint32_t *a, const uint32_t *b) { mmul(&c->f, r, a, b); }

static int jis_inf(const curve *c, const jpt *p) { return bn_iszero(p->z, c->n); }
static void jdouble(const curve *c, jpt *r, const jpt *p) {
    if (jis_inf(c, p) || bn_iszero(p->y, c->n)) { memset(r, 0, sizeof *r); return; }
    uint32_t delta[12], gamma[12], beta[12], alpha[12], t1[12], t2[12], x3[12], y3[12], z3[12];
    fmul_(c, delta, p->z, p->z);
    fmul_(c, gamma, p->y, p->y);
    fmul_(c, beta, p->x, gamma);
    fsub_(c, t1, p->x, delta);
    fadd_(c, t2, p->x, delta);
    fmul_(c, alpha, t1, t2);
    fadd_(c, t1, alpha, alpha);
    fadd_(c, alpha, t1, alpha);                      /* 3 (x - delta)(x + delta) */
    fmul_(c, x3, alpha, alpha);
    fadd_(c, t1, beta, beta); fadd_(c, t1, t1, t1);  /* 4 beta */
    fadd_(c, t2, t1, t1);                            /* 8 beta */
    fsub_(c, x3, x3, t2);
    fadd_(c, z3, p->y, p->z);
    fmul_(c, z3, z3, z3);
    fsub_(c, z3, z3, gamma);
    fsub_(c, z3, z3, delta);
    fsub_(c, t1, t1, x3);
    fmul_(c, y3, alpha, t1);
    fmul_(c, t2, gamma, gamma);
    fadd_(c, t2, t2, t2); fadd_(c, t2, t2, t2); fadd_(c, t2, t2, t2);   /* 8 gamma^2 */
    fsub_(c, y3, y3, t2);
    memcpy(r->x, x3, c->n * 4); memcpy(r->y, y3, c->n * 4); memcpy(r->z, z3, c->n * 4);
}
static void jadd(const curve *c, jpt *r, const jpt *p, const jpt *q) {
    if (jis_inf(c, p)) { *r = *q; return; }
    if (jis_inf(c, q)) { *r = *p; return; }
    uint32_t z1z1[12], z2z2[12], u1[12], u2[12], s1[12], s2[12], h[12], rr[12], hh[12], hhh[12], v[12], x3[12], y3[12], z3[12], t[12];
    fmul_(c, z1z1, p->z, p->z);
    fmul_(c, z2z2, q->z, q->z);
    fmul_(c, u1, p->x, z2z2);
    fmul_(c, u2, q->x, z1z1);
    fmul_(c, t, q->z, z2z2); fmul_(c, s1, p->y, t);
    fmul_(c, t, p->z, z1z1); fmul_(c, s2, q->y, t);
    fsub_(c, h, u2, u1);
    fsub_(c, rr, s2, s1);
    if (bn_iszero(h, c->n)) {
        if (bn_iszero(rr, c->n)) jdouble(c, r, p);
        else memset(r, 0, sizeof *r);
        return;
    }
    fmul_(c, hh, h, h);
    fmul_(c, hhh, h, hh);
    fmul_(c, v, u1, hh);
    fmul_(c, x3, rr, rr);
    fsub_(c, x3, x3, hhh);
    fsub_(c, x3, x3, v);
    fsub_(c, x3, x3, v);
    fsub_(c, t, v, x3);
    fmul_(c, y3, rr, t);
    fmul_(c, t, s1, hhh);
    fsub_(c, y3, y3, t);
    fmul_(c, z3, p->z, q->z);
    fmul_(c, z3, z3, h);
    memcpy(r->x, x3, c->n * 4); memcpy(r->y, y3, c->n * 4); memcpy(r->z, z3, c->n * 4);
}
static void jmul(const curve *c, jpt *r, const jpt *p, const uint8_t *k, size_t kl) {
    jpt acc;
    memset(&acc, 0, sizeof acc);
    for (size_t i = 0; i < kl; i++)
        for (int b = 7; b >= 0; b--) {
            jdouble(c, &acc, &acc);
            if ((k[i] >> b) & 1) jadd(c, &acc, &acc, p);
        }
    *r = acc;
}
static void jaffine(const curve *c, uint8_t *x, uint8_t *y, const jpt *p) {
    uint32_t zi[12], z2[12], z3[12], ax[12], ay[12];
    mexp(&c->f, zi, p->z, c->pm2, c->bytes);
    fmul_(c, z2, zi, zi);
    fmul_(c, z3, z2, zi);
    fmul_(c, ax, p->x, z2);
    fmul_(c, ay, p->y, z3);
    from_mont(&c->f, ax, ax);
    from_mont(&c->f, ay, ay);
    if (x) bn_store(x, c->bytes, ax);
    if (y) bn_store(y, c->bytes, ay);
}
/* load an uncompressed point and check it is on the curve */
static int jload(const curve *c, jpt *p, const uint8_t *pub, size_t pl) {
    if (pl != 1 + 2 * c->bytes || pub[0] != 4) return -1;
    uint32_t x[12], y[12];
    if (bn_load(x, c->n, pub + 1, c->bytes) || bn_load(y, c->n, pub + 1 + c->bytes, c->bytes)) return -1;
    if (bn_cmp(x, c->f.m, c->n) >= 0 || bn_cmp(y, c->f.m, c->n) >= 0) return -1;
    to_mont(&c->f, p->x, x);
    to_mont(&c->f, p->y, y);
    memcpy(p->z, c->f.rr, c->n * 4);
    uint32_t one[12] = {1};
    to_mont(&c->f, p->z, one);
    uint32_t l[12], r[12], t[12];
    fmul_(c, l, p->y, p->y);
    fmul_(c, r, p->x, p->x);
    fmul_(c, r, r, p->x);
    fadd_(c, t, p->x, p->x);
    fadd_(c, t, t, p->x);
    fsub_(c, r, r, t);
    fadd_(c, r, r, c->b);
    return bn_cmp(l, r, c->n) == 0 ? 0 : -1;
}

int ssl_ecdsa_verify(int curve_id, const uint8_t *pub, size_t pl, const uint8_t *hash, size_t hl, const uint8_t *r, size_t rl, const uint8_t *s, size_t sl) {
    curve c;
    if (curve_init(&c, curve_id)) return -1;
    size_t n = c.n;
    jpt q, g, a, b, sum;
    if (jload(&c, &q, pub, pl)) return -1;
    uint32_t rv[12], sv[12], zv[12], w[12], sm[12], u1[12], u2[12], zm[12], rm[12];
    if (bn_load(rv, n, r, rl) || bn_load(sv, n, s, sl)) return -1;
    if (bn_iszero(rv, n) || bn_iszero(sv, n) || bn_cmp(rv, c.o.m, n) >= 0 || bn_cmp(sv, c.o.m, n) >= 0) return -1;
    if (hl > c.bytes) hl = c.bytes;                      /* the leftmost bits of the hash */
    if (bn_load(zv, n, hash, hl)) return -1;
    to_mont(&c.o, sm, sv);
    mexp(&c.o, w, sm, c.nm2, c.bytes);                   /* s^-1 (Montgomery) */
    to_mont(&c.o, zm, zv);
    to_mont(&c.o, rm, rv);
    mmul(&c.o, u1, zm, w);
    mmul(&c.o, u2, rm, w);
    from_mont(&c.o, u1, u1);
    from_mont(&c.o, u2, u2);
    uint8_t u1b[48], u2b[48];
    bn_store(u1b, c.bytes, u1);
    bn_store(u2b, c.bytes, u2);
    memcpy(g.x, c.gx, n * 4); memcpy(g.y, c.gy, n * 4);
    uint32_t one[12] = {1};
    to_mont(&c.f, g.z, one);
    jmul(&c, &a, &g, u1b, c.bytes);
    jmul(&c, &b, &q, u2b, c.bytes);
    jadd(&c, &sum, &a, &b);
    if (jis_inf(&c, &sum)) return -1;
    uint8_t x[48];
    jaffine(&c, x, NULL, &sum);
    uint32_t xv[12];
    bn_load(xv, n, x, c.bytes);
    if (bn_cmp(xv, c.o.m, n) >= 0) bn_sub(xv, xv, c.o.m, n);
    return bn_cmp(xv, rv, n) == 0 ? 0 : -1;
}

/* ---- constant-time scalar multiplication (secret scalars) ---- */
/* Complete addition for a = -3 (Renes, Costello, Batina 2015, Algorithm 4): valid for every pair of points including P = Q and the point at infinity (0 : 1 : 0); points are projective (X : Y : Z). */
static void cadd(const curve *c, jpt *r, const jpt *p, const jpt *q) {
    uint32_t t0[12], t1[12], t2[12], t3[12], t4[12], x3[12], y3[12], z3[12];
    fmul_(c, t0, p->x, q->x); fmul_(c, t1, p->y, q->y); fmul_(c, t2, p->z, q->z);
    fadd_(c, t3, p->x, p->y); fadd_(c, t4, q->x, q->y); fmul_(c, t3, t3, t4);
    fadd_(c, t4, t0, t1); fsub_(c, t3, t3, t4);
    fadd_(c, t4, p->y, p->z); fadd_(c, x3, q->y, q->z); fmul_(c, t4, t4, x3);
    fadd_(c, x3, t1, t2); fsub_(c, t4, t4, x3);
    fadd_(c, x3, p->x, p->z); fadd_(c, y3, q->x, q->z); fmul_(c, x3, x3, y3);
    fadd_(c, y3, t0, t2); fsub_(c, y3, x3, y3);
    fmul_(c, z3, c->b, t2);
    fsub_(c, x3, y3, z3);
    fadd_(c, z3, x3, x3); fadd_(c, x3, x3, z3);
    fsub_(c, z3, t1, x3); fadd_(c, x3, t1, x3);
    fmul_(c, y3, c->b, y3);
    fadd_(c, t1, t2, t2); fadd_(c, t2, t1, t2);
    fsub_(c, y3, y3, t2); fsub_(c, y3, y3, t0);
    fadd_(c, t1, y3, y3); fadd_(c, y3, t1, y3);
    fadd_(c, t1, t0, t0); fadd_(c, t0, t1, t0);
    fsub_(c, t0, t0, t2);
    fmul_(c, t1, t4, y3); fmul_(c, t2, t0, y3);
    fmul_(c, y3, x3, z3); fadd_(c, y3, y3, t2);
    fmul_(c, x3, t3, x3); fsub_(c, x3, x3, t1);
    fmul_(c, z3, t4, z3); fmul_(c, t1, t3, t0); fadd_(c, z3, z3, t1);
    memcpy(r->x, x3, c->n * 4); memcpy(r->y, y3, c->n * 4); memcpy(r->z, z3, c->n * 4);
}
/* The only branch on a secret-derived value: "the result is the point at infinity" (an invalid scalar), which is not secret. ctgrind builds declassify it explicitly. */
#ifdef SSL_CTGRIND
#include <valgrind/memcheck.h>
#define DECLASSIFY(p, n) VALGRIND_MAKE_MEM_DEFINED(p, n)
#else
#define DECLASSIFY(p, n) ((void)0)
#endif
static void ssl_wipe(void *p, size_t n) {
    volatile uint8_t *v = (volatile uint8_t *)p;
    while (n--) *v++ = 0;
}
/* r = k * p for a big-endian secret scalar k of kl bytes: fixed 4-bit windows, every window does 4 doublings, one table scan and one addition */
static void jmul_ct(const curve *c, jpt *r, const jpt *p, const uint8_t *k, size_t kl) {
    jpt tab[16], acc, sel;
    uint32_t one[12] = {1};
    memset(&tab[0], 0, sizeof tab[0]);
    to_mont(&c->f, tab[0].y, one);                      /* infinity = (0 : 1 : 0) */
    tab[1] = *p;
    for (int i = 2; i < 16; i++) cadd(c, &tab[i], &tab[i - 1], p);
    acc = tab[0];
    for (size_t i = 0; i < 2 * kl; i++) {
        uint32_t w = (k[i / 2] >> (i % 2 == 0 ? 4 : 0)) & 15;
        for (int d = 0; d < 4; d++) cadd(c, &acc, &acc, &acc);
        memset(&sel, 0, sizeof sel);
        for (uint32_t j = 0; j < 16; j++) {
            uint32_t d = j ^ w, mask = ((d | (0 - d)) >> 31) - 1;     /* all ones iff j == w */
            for (size_t l = 0; l < c->n; l++) {
                sel.x[l] |= tab[j].x[l] & mask;
                sel.y[l] |= tab[j].y[l] & mask;
                sel.z[l] |= tab[j].z[l] & mask;
            }
        }
        cadd(c, &acc, &acc, &sel);
    }
    /* projective (X : Y : Z) -> Jacobian (X Z : Y Z^2 : Z), the form jaffine expects */
    fmul_(c, r->x, acc.x, acc.z);
    fmul_(c, sel.x, acc.z, acc.z);
    fmul_(c, r->y, acc.y, sel.x);
    memcpy(r->z, acc.z, c->n * 4);
    ssl_wipe(tab, sizeof tab);
    ssl_wipe(&sel, sizeof sel);
    ssl_wipe(&acc, sizeof acc);
}

/* ---- ECDSA signing (deterministic nonce, RFC 6979; all secret-dependent arithmetic is constant time) ---- */
static void o_add(const curve *c, uint32_t *r, const uint32_t *a, const uint32_t *b) {
    uint32_t car = bn_add(r, a, b, c->n);
    ct_reduce(r, car, c->o.m, c->n);
}
static void hmac_(int alg, const uint8_t *key, size_t kl, const uint8_t *a, size_t al, uint8_t b0, int has_b0, const uint8_t *x, size_t xl, const uint8_t *h, size_t hl, uint8_t *out) {
    uint8_t buf[48 + 1 + 48 + 48];
    size_t n = 0;
    memcpy(buf, a, al); n = al;
    if (has_b0) buf[n++] = b0;
    if (xl) { memcpy(buf + n, x, xl); n += xl; }
    if (hl) { memcpy(buf + n, h, hl); n += hl; }
    ssl_hmac(alg, key, kl, buf, n, out);
}
/* r, s: c->bytes each. hash: the message digest (any length). Returns 0, or -1 for a bad key. */
int ssl_ecdsa_sign(int curve_id, uint8_t *rout, uint8_t *sout, const uint8_t *priv, size_t pl, const uint8_t *hash, size_t hl) {
    curve c;
    if (curve_init(&c, curve_id) || pl != c.bytes) return -1;
    size_t n = c.n, q = c.bytes;
    int alg = curve_id == 256 ? 256 : 384;
    uint32_t dv[12], zv[12], kv[12];
    bn_loadf(dv, n, priv, q);
    int dbad = bn_iszero(dv, n) | ct_geq(dv, c.o.m, n);
    DECLASSIFY(&dbad, sizeof dbad);                        /* whether the key is in range is not secret */
    if (dbad) return -1;
    uint8_t h1[48] = {0}, h1o[48];
    size_t cl = hl < q ? hl : q;
    memcpy(h1 + (q - cl), hash, cl);                    /* bits2int: the leftmost qlen bytes, as a big-endian integer */
    uint32_t hv[12];
    bn_loadf(hv, n, h1, q);
    memcpy(zv, hv, n * 4);
    if (bn_cmp(hv, c.o.m, n) >= 0) bn_sub(hv, hv, c.o.m, n);
    bn_store(h1o, q, hv);                               /* bits2octets */
    uint8_t K[48], V[48], T[48];
    size_t vl = alg == 256 ? 32 : 48;
    memset(V, 1, vl); memset(K, 0, vl);
    hmac_(alg, K, vl, V, vl, 0, 1, priv, q, h1o, q, K);
    ssl_hmac(alg, K, vl, V, vl, V);
    hmac_(alg, K, vl, V, vl, 1, 1, priv, q, h1o, q, K);
    ssl_hmac(alg, K, vl, V, vl, V);
    int rc = -1;
    for (int attempt = 0; attempt < 64; attempt++) {
        size_t got = 0;
        while (got < q) {
            ssl_hmac(alg, K, vl, V, vl, V);
            size_t take = q - got < vl ? q - got : vl;
            memcpy(T + got, V, take);
            got += take;
        }
        bn_loadf(kv, n, T, q);
        int kok = !bn_iszero(kv, n) & !ct_geq(kv, c.o.m, n);      /* RFC 6979: rejecting an out-of-range candidate leaks nothing useful */
        DECLASSIFY(&kok, sizeof kok);
        if (kok) {
            uint8_t kb[48];
            memcpy(kb, T, q);
            jpt g, rp;
            memcpy(g.x, c.gx, n * 4); memcpy(g.y, c.gy, n * 4);
            uint32_t one[12] = {1};
            to_mont(&c.f, g.z, one);
            jmul_ct(&c, &rp, &g, kb, q);
            DECLASSIFY(rp.z, sizeof rp.z);
            uint8_t xb[48];
            int inf = jis_inf(&c, &rp);
            if (!inf) {
                jaffine(&c, xb, NULL, &rp);
                DECLASSIFY(xb, q);                               /* r is half of the public signature */
                uint32_t rv[12], rm[12], dm[12], km[12], zm[12], t[12], sm[12], kinv[12];
                bn_load(rv, n, xb, q);
                if (bn_cmp(rv, c.o.m, n) >= 0) bn_sub(rv, rv, c.o.m, n);
                int rok = !bn_iszero(rv, n);
                DECLASSIFY(&rok, sizeof rok);
                if (rok) {
                    to_mont(&c.o, km, kv);
                    to_mont(&c.o, dm, dv);
                    to_mont(&c.o, rm, rv);
                    uint32_t zr[12];
                    memcpy(zr, zv, n * 4);
                    to_mont(&c.o, zm, zr);
                    mexp(&c.o, kinv, km, c.nm2, q);
                    mmul(&c.o, t, rm, dm);                     /* r d */
                    o_add(&c, t, t, zm);                       /* z + r d */
                    mmul(&c.o, sm, kinv, t);
                    from_mont(&c.o, sm, sm);
                    int sok = !bn_iszero(sm, n);
                    DECLASSIFY(&sok, sizeof sok);
                    if (sok) {
                        bn_store(rout, q, rv);
                        bn_store(sout, q, sm);
                        rc = 0;
                    }
                }
            }
            memset(kb, 0, sizeof kb);
            if (rc == 0) break;
        }
        hmac_(alg, K, vl, V, vl, 0, 1, NULL, 0, NULL, 0, K);
        ssl_hmac(alg, K, vl, V, vl, V);
    }
    ssl_wipe(K, sizeof K); ssl_wipe(V, sizeof V); ssl_wipe(T, sizeof T); ssl_wipe(kv, sizeof kv); ssl_wipe(dv, sizeof dv);
    return rc;
}

int ssl_ec_pub(int curve_id, uint8_t *out, const uint8_t *priv, size_t vl) {
    curve c;
    if (curve_init(&c, curve_id) || vl != c.bytes) return -1;
    jpt g, r;
    memcpy(g.x, c.gx, c.n * 4); memcpy(g.y, c.gy, c.n * 4);
    uint32_t one[12] = {1};
    to_mont(&c.f, g.z, one);
    jmul_ct(&c, &r, &g, priv, vl);
    DECLASSIFY(r.z, sizeof r.z);
    if (jis_inf(&c, &r)) return -1;
    out[0] = 4;
    jaffine(&c, out + 1, out + 1 + c.bytes, &r);
    return 0;
}
int ssl_ecdh(int curve_id, uint8_t *out, const uint8_t *pub, size_t pl, const uint8_t *priv, size_t vl) {
    curve c;
    if (curve_init(&c, curve_id) || vl != c.bytes) return -1;
    jpt q, r;
    if (jload(&c, &q, pub, pl)) return -1;
    jmul_ct(&c, &r, &q, priv, vl);
    DECLASSIFY(r.z, sizeof r.z);
    if (jis_inf(&c, &r)) return -1;
    jaffine(&c, out, NULL, &r);
    return 0;
}
