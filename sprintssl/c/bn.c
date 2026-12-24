/* Big numbers (32-bit limbs, Montgomery multiplication), RSA public operations, and the NIST curves P-256 and P-384 (ECDSA verification, ECDH).
 * Field arithmetic (mmul, fadd_, fsub_) is constant time. ECDH and public-key derivation (ssl_ecdh, ssl_ec_pub) use a fixed 4-bit window with the complete
 * addition formulas of Renes-Costello-Batina and a constant-time table scan, so no branch or memory index depends on the secret scalar.
 * ECDSA verification and RSA public operations only handle public values and keep the faster variable-time point multiplication. */
#include <string.h>
#if defined(__x86_64__) && defined(__clang__)
#include <cpuid.h>
#endif
#include "sslcore.h"

/* ctgrind builds (-DSSL_CTGRIND) declassify the few values that are public by construction: "the result is the point at infinity", signatures, parity of a prime */
#ifdef SSL_CTGRIND
#include <valgrind/memcheck.h>
#define DECLASSIFY(p, n) VALGRIND_MAKE_MEM_DEFINED(p, n)
#else
#define DECLASSIFY(p, n) ((void)0)
#endif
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
static void ssl_wipe_(void *p, size_t n) {
    volatile uint8_t *v = (volatile uint8_t *)p;
    while (n--) *v++ = 0;
}
static int bn_iszero(const uint32_t *a, size_t n) {
    uint32_t x = 0;
    for (size_t i = 0; i < n; i++) x |= a[i];
    return x == 0;
}

static void mmul(const mont *mt, uint32_t *r, const uint32_t *a, const uint32_t *b);
#define mmul_n0 mmul
static int mont_init_(mont *mt, const uint8_t *mod, size_t len, size_t minn) {
    while (len > 0 && *mod == 0) { mod++; len--; }
    if (len == 0 || (mod[len - 1] & 1) == 0) return -1;
    size_t n = (len + 3) / 4;
    if (n < minn) n = minn;                                 /* P-521 needs an even limb count (18) for the 64-bit code */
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
/* Montgomery setup for a secret modulus (an RSA prime): no branch on its value; R^2 by 64 n constant-time doublings; the length is public and is used as given */
#define mont_init(mt, mod, len) mont_init_(mt, mod, len, 0)
static int mont_init_ct(mont *mt, const uint8_t *mod, size_t len) {
    size_t n = (len + 3) / 4;
    if (len == 0 || n > 128) return -1;
    mt->n = n;
    memset(mt->m, 0, sizeof mt->m);
    bn_loadf(mt->m, n, mod, len);
    uint32_t odd = mt->m[0] & 1;
    DECLASSIFY(&odd, sizeof odd);
    if (!odd) return -1;
    uint32_t inv = mt->m[0];
    for (int i = 0; i < 5; i++) inv *= 2 - mt->m[0] * inv;
    mt->n0 = 0 - inv;
    if ((n & 1) == 0) {
        uint64_t m0 = (uint64_t)mt->m[0] | ((uint64_t)mt->m[1] << 32), iv = m0;
        for (int i = 0; i < 6; i++) iv *= 2 - m0 * iv;
        mt->n0_64 = 0 - iv;
    }
    uint32_t x[MAXL] = {0};
    x[0] = 1;
    for (size_t i = 0; i < 64 * n; i++) {
        uint32_t top = x[n - 1] >> 31;
        for (size_t j = n; j-- > 1;) x[j] = (x[j] << 1) | (x[j - 1] >> 31);
        x[0] <<= 1;
        ct_reduce(x, top, mt->m, n);
    }
    memset(mt->rr, 0, sizeof mt->rr);
    memcpy(mt->rr, x, n * 4);
    return 0;
}
/* Montgomery product with 64-bit limbs (the same R = 2^(32 n), so the 32-bit representation is unchanged); n is even.
 * N (the limb count) is a compile-time constant in the specialised copies below, so the compiler unrolls the loops (P-256: 4, P-384: 6, RSA: 16 .. 64). */
static inline __attribute__((always_inline)) void mmul64_n(const mont *mt, uint32_t *r, const uint32_t *a32, const uint32_t *b32, size_t N, uint64_t *sc) {
    uint64_t *a = sc, *b = sc + N, *md = sc + 2 * N, *t = sc + 3 * N, *d = sc + 5 * N + 2;
    _Pragma("GCC unroll 8") for (size_t i = 0; i < N + 2; i++) t[i] = 0;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    memcpy(a, a32, N * 8); memcpy(b, b32, N * 8); memcpy(md, mt->m, N * 8);        /* two 32-bit limbs are one little-endian 64-bit limb */
#else
    _Pragma("GCC unroll 8") for (size_t i = 0; i < N; i++) {
        a[i] = (uint64_t)a32[2 * i] | ((uint64_t)a32[2 * i + 1] << 32);
        b[i] = (uint64_t)b32[2 * i] | ((uint64_t)b32[2 * i + 1] << 32);
        md[i] = (uint64_t)mt->m[2 * i] | ((uint64_t)mt->m[2 * i + 1] << 32);
    }
#endif
    _Pragma("GCC unroll 8") for (size_t i = 0; i < N; i++) {
        uint64_t c = 0;
        u128_t x;
        _Pragma("GCC unroll 8") for (size_t j = 0; j < N; j++) {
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
        _Pragma("GCC unroll 8") for (size_t j = 1; j < N; j++) {
            x = (u128_t)t[j] + (u128_t)m * md[j] + c;
            t[j - 1] = (uint64_t)x;
            c = (uint64_t)(x >> 64);
        }
        x = (u128_t)t[N] + c;
        t[N - 1] = (uint64_t)x;
        t[N] = t[N + 1] + (uint64_t)(x >> 64);
    }
    /* conditional final subtraction (t < 2 m): 64-bit limbs, no branch */
    uint64_t br = 0;
    _Pragma("GCC unroll 8") for (size_t i = 0; i < N; i++) { u128_t x = (u128_t)t[i] - md[i] - br; d[i] = (uint64_t)x; br = (uint64_t)(x >> 64) & 1; }
    uint64_t mask = 0 - (t[N] | (br ^ 1));
    _Pragma("GCC unroll 8") for (size_t i = 0; i < N; i++) t[i] = (d[i] & mask) | (t[i] & ~mask);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    memcpy(r, t, N * 8);
#else
    _Pragma("GCC unroll 8") for (size_t i = 0; i < N; i++) { r[2 * i] = (uint32_t)t[i]; r[2 * i + 1] = (uint32_t)(t[i] >> 32); }
#endif
}
static void mmul64(const mont *mt, uint32_t *r, const uint32_t *a, const uint32_t *b) {
    switch (mt->n / 2) {
    case 4: { uint64_t sc[6 * 4 + 2]; mmul64_n(mt, r, a, b, 4, sc); break; }
    case 6: { uint64_t sc[6 * 6 + 2]; mmul64_n(mt, r, a, b, 6, sc); break; }
    default: { uint64_t sc[6 * (MAXL / 2) + 2]; mmul64_n(mt, r, a, b, mt->n / 2, sc); break; }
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

/* ---- RSA private operation (CRT), constant time in the secret values ---- */
/* r = x mod m for an xn-limb x, without branching on the value: shift in one bit at a time, each step a constant-time conditional subtraction */
static void bn_mod_big(uint32_t *r, const uint32_t *x, size_t xn, const mont *mt) {
    size_t n = mt->n;
    memset(r, 0, n * 4);
    for (size_t i = xn * 32; i-- > 0;) {
        uint32_t bit = (x[i / 32] >> (i % 32)) & 1, top = r[n - 1] >> 31;
        for (size_t j = n; j-- > 1;) r[j] = (r[j] << 1) | (r[j - 1] >> 31);
        r[0] = (r[0] << 1) | bit;
        ct_reduce(r, top, mt->m, n);
    }
}
/* r = a^e in the Montgomery domain for a secret big-endian exponent of el bytes: fixed 4-bit windows, every window does four squarings and one multiplication by a
 * table entry selected with a full scan */
static void mexp_ct(const mont *mt, uint32_t *r, const uint32_t *a, const uint8_t *e, size_t el) {
    uint32_t tab[16][MAXL], acc[MAXL], sel[MAXL], one[MAXL] = {0};
    size_t n = mt->n;
    one[0] = 1;
    to_mont(mt, tab[0], one);
    memcpy(tab[1], a, n * 4);
    for (int i = 2; i < 16; i++) mmul(mt, tab[i], tab[i - 1], a);
    memcpy(acc, tab[0], n * 4);
    for (size_t i = 0; i < 2 * el; i++) {
        uint32_t w = (e[i / 2] >> (i % 2 == 0 ? 4 : 0)) & 15;
        for (int d = 0; d < 4; d++) mmul(mt, acc, acc, acc);
        memset(sel, 0, n * 4);
        for (uint32_t j = 0; j < 16; j++) {
            uint32_t d = j ^ w, mask = ((d | (0 - d)) >> 31) - 1;
            for (size_t l = 0; l < n; l++) sel[l] |= tab[j][l] & mask;
        }
        mmul(mt, acc, acc, sel);
    }
    memcpy(r, acc, n * 4);
    ssl_wipe_(tab, sizeof tab); ssl_wipe_(sel, sizeof sel); ssl_wipe_(acc, sizeof acc);
}
/* one half of the CRT: out = (c mod p)^d mod p, plain (not Montgomery) */
static int crt_half(uint32_t *out, const uint32_t *c, size_t cn, const mont *mtp, size_t pl, const uint8_t *d, size_t dl) {
    const mont *mt = mtp;
    uint8_t eb[512] = {0};
    if (dl > pl) return -1;
    memcpy(eb + (pl - dl), d, dl);                       /* fixed length: the length of the prime is public */
    uint32_t cr[MAXL], cm[MAXL], rm[MAXL];
    bn_mod_big(cr, c, cn, mt);
    to_mont(mt, cm, cr);
    mexp_ct(mt, rm, cm, eb, pl);
    from_mont(mt, out, rm);
    ssl_wipe_(eb, sizeof eb); ssl_wipe_(cr, sizeof cr); ssl_wipe_(cm, sizeof cm); ssl_wipe_(rm, sizeof rm);
    return 0;
}
int ssl_rsa_private(const uint8_t *n, size_t nl, const uint8_t *e, size_t el, const uint8_t *p, size_t pl, const uint8_t *q, size_t ql,
                    const uint8_t *dp, size_t dpl, const uint8_t *dq, size_t dql, const uint8_t *qinv, size_t qil, const uint8_t *in, size_t il, uint8_t *out) {
    while (nl > 0 && *n == 0) { n++; nl--; }
    if (il != nl || pl < 16 || ql < 16 || pl > 256 || ql > 256 || nl > 512) return -1;
    mont mp, mq;
    if (mont_init_ct(&mp, p, pl) || mont_init_ct(&mq, q, ql)) return -1;
    uint32_t c[MAXL], m1[MAXL], m2[MAXL], m2p[MAXL], diff[MAXL], qi[MAXL], qim[MAXL], h[MAXL], prod[2 * MAXL + 2];
    size_t cn = (il + 3) / 4;
    if (bn_load(c, cn, in, il)) return -1;
    if (crt_half(m1, c, cn, &mp, pl, dp, dpl) || crt_half(m2, c, cn, &mq, ql, dq, dql)) return -1;
    bn_mod_big(m2p, m2, mq.n, &mp);                      /* m2 mod p */
    uint32_t br = bn_sub(diff, m1, m2p, mp.n);           /* m1 - m2 mod p */
    uint32_t mask = 0 - br;
    uint64_t cy = 0;
    for (size_t i = 0; i < mp.n; i++) { uint64_t x = (uint64_t)diff[i] + (mp.m[i] & mask) + cy; diff[i] = (uint32_t)x; cy = x >> 32; }
    if (bn_loadf(qi, (qil + 3) / 4, qinv, qil)) return -1;
    {
        uint32_t qr[MAXL];
        bn_mod_big(qr, qi, (qil + 3) / 4, &mp);
        to_mont(&mp, qim, qr);
        ssl_wipe_(qr, sizeof qr);
    }
    mmul(&mp, h, qim, diff);                             /* h = qinv (m1 - m2) mod p, plain */
    memset(prod, 0, sizeof prod);
    for (size_t i = 0; i < mp.n; i++) {                  /* prod = h q */
        uint64_t carry = 0;
        for (size_t j = 0; j < mq.n; j++) {
            uint64_t x = (uint64_t)prod[i + j] + (uint64_t)h[i] * mq.m[j] + carry;
            prod[i + j] = (uint32_t)x;
            carry = x >> 32;
        }
        prod[i + mq.n] = (uint32_t)carry;
    }
    cy = 0;
    for (size_t i = 0; i < mp.n + mq.n; i++) {           /* + m2 */
        uint64_t x = (uint64_t)prod[i] + (i < mq.n ? m2[i] : 0) + cy;
        prod[i] = (uint32_t)x;
        cy = x >> 32;
    }
    bn_store(out, nl, prod);
    DECLASSIFY(out, nl);                                 /* the signature is public */
    int rc = 0;
    {                                                    /* fault check: never release a result that does not verify under the public key */
        uint8_t chk[512];
        if (nl > sizeof chk || ssl_rsa_public(n, nl, e, el, out, nl, chk) || memcmp(chk, in, nl) != 0) rc = -1;
    }
    ssl_wipe_(m1, sizeof m1); ssl_wipe_(m2, sizeof m2); ssl_wipe_(m2p, sizeof m2p); ssl_wipe_(diff, sizeof diff); ssl_wipe_(h, sizeof h); ssl_wipe_(prod, sizeof prod);
    ssl_wipe_(qi, sizeof qi); ssl_wipe_(qim, sizeof qim);
    if (rc) memset(out, 0, nl);
    return rc;
}

/* ---- elliptic curves y^2 = x^3 - 3x + b ---- */
/* Field elements are little-endian 64-bit limbs in the Montgomery domain (N = 4 for P-256, 6 for P-384, only the first N used). Points are projective (X : Y : Z) with the
 * complete addition and doubling formulas of Renes-Costello-Batina 2015, valid for every input (including equal points and infinity = (0 : 1 : 0)) with no case split. */
typedef uint64_t fe[9];
typedef struct {
    size_t bytes, ibytes, n, N; /* wire byte length (32, 48, 66), internal width (32, 48, 72), 32-bit limbs, 64-bit limbs */
    int qbits;                /* bit length of the group order */
    mont f, o;                /* arithmetic modulo p and modulo the group order (32-bit generic code, used for the few non-curve operations) */
    fe p, rr, one, b, gx, gy; /* modulus, R^2, Montgomery one, b and G (Montgomery) */
    uint64_t n0;              /* -p^-1 mod 2^64 */
    uint8_t pm2[72], nm2[72];
    uint8_t nb[72];
    int id;
} curve;
typedef struct { fe x, y, z; } jpt;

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
static const char *P521_P = "01ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff";
static const char *P521_B = "0051953eb9618e1c9a1f929a21a0b68540eea2da725b99b315f3b8b489918ef109e156193951ec7e937b1652c0bd3bb1bf073573df883d2c34f1ef451fd46b503f00";
static const char *P521_N = "01fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffa51868783bf2f966b7fcc0148f709a5d03bb5c9b8899c47aebb6fb71e91386409";
static const char *P521_GX = "00c6858e06b70404e9cd9e3ecb662395b4429c648139053fb521f828af606b4d3dbaa14b5e77efe75928fe1dc127a2ffa8de3348b3c1856a429bf97e7e31c2e5bd66";
static const char *P521_GY = "011839296a789a3bc0045c8a5fb42c7d1bd998f54449579b446817afbd17273e662c97ee72995ef42640c550b9013fad0761353c7086a272c24088be94769fd16650";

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
static void fe_from32(fe r, const uint32_t *a, size_t n32) {
    memset(r, 0, sizeof(fe));
    for (size_t i = 0; i < n32; i++) r[i / 2] |= (uint64_t)a[i] << (32 * (i & 1));
}

/* Montgomery product, add and subtract for N limbs; N is a compile-time constant in the P-256 / P-384 copies so the loops unroll */
static inline __attribute__((always_inline)) void fmul_n(const curve *c, uint64_t *r, const uint64_t *a, const uint64_t *b, const size_t N) {
    uint64_t t[11] = {0};
    const uint64_t *md = c->p;
    for (size_t i = 0; i < N; i++) {
        uint64_t cy = 0;
        u128_t x;
        uint64_t bi = b[i];
        _Pragma("GCC unroll 9") for (size_t j = 0; j < N; j++) {
            x = (u128_t)t[j] + (u128_t)a[j] * bi + cy;
            t[j] = (uint64_t)x;
            cy = (uint64_t)(x >> 64);
        }
        x = (u128_t)t[N] + cy;
        t[N] = (uint64_t)x;
        t[N + 1] = (uint64_t)(x >> 64);
        uint64_t m = t[0] * c->n0;
        x = (u128_t)t[0] + (u128_t)m * md[0];
        cy = (uint64_t)(x >> 64);
        _Pragma("GCC unroll 9") for (size_t j = 1; j < N; j++) {
            x = (u128_t)t[j] + (u128_t)m * md[j] + cy;
            t[j - 1] = (uint64_t)x;
            cy = (uint64_t)(x >> 64);
        }
        x = (u128_t)t[N] + cy;
        t[N - 1] = (uint64_t)x;
        t[N] = t[N + 1] + (uint64_t)(x >> 64);
    }
    uint64_t d[9], br = 0;
    _Pragma("GCC unroll 9") for (size_t i = 0; i < N; i++) { u128_t x = (u128_t)t[i] - md[i] - br; d[i] = (uint64_t)x; br = (uint64_t)(x >> 64) & 1; }
    uint64_t mask = 0 - (t[N] | (br ^ 1));
    _Pragma("GCC unroll 9") for (size_t i = 0; i < N; i++) r[i] = (d[i] & mask) | (t[i] & ~mask);
}
static inline __attribute__((always_inline)) void fadd_n(const curve *c, uint64_t *r, const uint64_t *a, const uint64_t *b, const size_t N) {
    uint64_t s[9], d[9];
    u128_t cy = 0;
    _Pragma("GCC unroll 9") for (size_t i = 0; i < N; i++) { cy += (u128_t)a[i] + b[i]; s[i] = (uint64_t)cy; cy >>= 64; }
    uint64_t top = (uint64_t)cy, br = 0;
    _Pragma("GCC unroll 9") for (size_t i = 0; i < N; i++) { u128_t x = (u128_t)s[i] - c->p[i] - br; d[i] = (uint64_t)x; br = (uint64_t)(x >> 64) & 1; }
    uint64_t mask = 0 - (top | (br ^ 1));
    _Pragma("GCC unroll 9") for (size_t i = 0; i < N; i++) r[i] = (d[i] & mask) | (s[i] & ~mask);
}
static inline __attribute__((always_inline)) void fsub_n(const curve *c, uint64_t *r, const uint64_t *a, const uint64_t *b, const size_t N) {
    uint64_t s[9], br = 0;
    _Pragma("GCC unroll 9") for (size_t i = 0; i < N; i++) { u128_t x = (u128_t)a[i] - b[i] - br; s[i] = (uint64_t)x; br = (uint64_t)(x >> 64) & 1; }
    uint64_t mask = 0 - br;
    u128_t cy = 0;
    _Pragma("GCC unroll 9") for (size_t i = 0; i < N; i++) { cy += (u128_t)s[i] + (c->p[i] & mask); r[i] = (uint64_t)cy; cy >>= 64; }
}
/* the ADX cores name almost every register: without optimisation, or with AddressSanitizer keeping the frame pointer, the compiler cannot place their operands */
#if defined(__x86_64__) && defined(__GNUC__) && !defined(SSL_NO_ADX) && !defined(__SANITIZE_ADDRESS__) && !defined(__NO_INLINE__)
#include "bn_adx.inc"
static int adx_state = -1;                                    /* 1: MULX + ADCX/ADOX available (BMI2, ADX) */
static inline int have_adx(void) {
    if (__builtin_expect(adx_state < 0, 0)) {
#if defined(__clang__)      /* clang's __builtin_cpu_supports does not know "adx" */
        unsigned a, b, c, d;
        adx_state = __get_cpuid_count(7, 0, &a, &b, &c, &d) && ((b >> 8) & 1) && ((b >> 19) & 1);      /* BMI2, ADX */
#else
        __builtin_cpu_init(); adx_state = __builtin_cpu_supports("bmi2") && __builtin_cpu_supports("adx");
#endif
    }
    return adx_state;
}
static inline __attribute__((always_inline)) void fmul_adx_n(const curve *c, uint64_t *r, const uint64_t *a, const uint64_t *b, const size_t N) {
    uint64_t t[7];
    if (N == 4) mont_adx4(t, a, b, c->p, c->n0); else mont_adx6(t, a, b, c->p, c->n0);
    const uint64_t *md = c->p;
    uint64_t d[6], br = 0;
    _Pragma("GCC unroll 6") for (size_t i = 0; i < N; i++) { u128_t x = (u128_t)t[i] - md[i] - br; d[i] = (uint64_t)x; br = (uint64_t)(x >> 64) & 1; }
    uint64_t mask = 0 - (t[N] | (br ^ 1));
    _Pragma("GCC unroll 6") for (size_t i = 0; i < N; i++) r[i] = (d[i] & mask) | (t[i] & ~mask);
}
static inline void fmul_(const curve *c, uint64_t *r, const uint64_t *a, const uint64_t *b) {
    if (c->N == 4) { if (have_adx()) fmul_adx_n(c, r, a, b, 4); else fmul_n(c, r, a, b, 4); }
    else if (c->N == 6) { if (have_adx()) fmul_adx_n(c, r, a, b, 6); else fmul_n(c, r, a, b, 6); }
    else fmul_n(c, r, a, b, 9);
}
#else
static inline void fmul_(const curve *c, uint64_t *r, const uint64_t *a, const uint64_t *b) { if (c->N == 4) fmul_n(c, r, a, b, 4); else if (c->N == 6) fmul_n(c, r, a, b, 6); else fmul_n(c, r, a, b, 9); }
#endif
static inline void fadd_(const curve *c, uint64_t *r, const uint64_t *a, const uint64_t *b) { if (c->N == 4) fadd_n(c, r, a, b, 4); else if (c->N == 6) fadd_n(c, r, a, b, 6); else fadd_n(c, r, a, b, 9); }
static inline void fsub_(const curve *c, uint64_t *r, const uint64_t *a, const uint64_t *b) { if (c->N == 4) fsub_n(c, r, a, b, 4); else if (c->N == 6) fsub_n(c, r, a, b, 6); else fsub_n(c, r, a, b, 9); }
static void fto_mont(const curve *c, fe r, const fe a) { fmul_(c, r, a, c->rr); }
static void ffrom_mont(const curve *c, fe r, const fe a) { fe one = {1}; fmul_(c, r, a, one); }
static int fe_iszero(const curve *c, const fe a) {
    uint64_t x = 0;
    for (size_t i = 0; i < c->N; i++) x |= a[i];
    return x == 0;
}
static void fe_store(const curve *c, uint8_t *out, const fe a) {      /* big-endian, c->bytes */
    for (size_t i = 0; i < c->bytes; i++) out[c->bytes - 1 - i] = (uint8_t)(a[i / 8] >> (8 * (i % 8)));
}
static int fe_load(const curve *c, fe r, const uint8_t *in) {          /* big-endian; -1 when >= p */
    memset(r, 0, sizeof(fe));
    for (size_t i = 0; i < c->bytes; i++) r[i / 8] |= (uint64_t)in[c->bytes - 1 - i] << (8 * (i % 8));
    uint64_t br = 0;
    for (size_t i = 0; i < c->N; i++) { u128_t x = (u128_t)r[i] - c->p[i] - br; br = (uint64_t)(x >> 64) & 1; }
    return br ? 0 : -1;
}
static void finv(const curve *c, fe r, const fe a) {                  /* a^(p-2), the exponent is public */
    fe acc;
    memcpy(acc, c->one, sizeof acc);
    for (size_t i = 0; i < c->bytes; i++)
        for (int b = 7; b >= 0; b--) {
            fmul_(c, acc, acc, acc);
            if ((c->pm2[i] >> b) & 1) fmul_(c, acc, acc, a);
        }
    memcpy(r, acc, sizeof acc);
}
static const char *cp(int id, int k) {                                  /* k: 0 p, 1 n, 2 b, 3 gx, 4 gy */
    const char *tab[3][5] = {{P256_P, P256_N, P256_B, P256_GX, P256_GY}, {P384_P, P384_N, P384_B, P384_GX, P384_GY}, {P521_P, P521_N, P521_B, P521_GX, P521_GY}};
    return tab[id == 256 ? 0 : id == 384 ? 1 : 2][k];
}
static int curve_init(curve *c, int id) {
    size_t bytes = id == 256 ? 32 : id == 384 ? 48 : id == 521 ? 66 : 0;
    if (!bytes) return -1;
    size_t ib = (bytes + 7) / 8 * 8, pad = ib - bytes;
    c->id = id;
    c->bytes = bytes;
    c->ibytes = ib;
    c->qbits = id;
    c->n = ib / 4;
    c->N = ib / 8;
    uint8_t p[72] = {0}, n[72] = {0}, t[72] = {0};
    unhex(p + pad, cp(id, 0), bytes);
    unhex(n + pad, cp(id, 1), bytes);
    memcpy(c->nb, n + pad, bytes);
    if (mont_init_(&c->f, p, ib, c->n) || mont_init_(&c->o, n, ib, c->n)) return -1;
    fe_from32(c->p, c->f.m, c->n);
    fe_from32(c->rr, c->f.rr, c->n);
    c->n0 = c->f.n0_64;
    uint32_t v[18];
    uint64_t one64[9] = {1};
    fe w;
    fto_mont(c, c->one, one64);
    for (int k = 2; k < 5; k++) {
        memset(t, 0, sizeof t);
        unhex(t + pad, cp(id, k), bytes);
        bn_load(v, c->n, t, ib);
        fe_from32(w, v, c->n);
        fto_mont(c, k == 2 ? c->b : k == 3 ? c->gx : c->gy, w);
    }
    memcpy(c->pm2, p + pad, bytes);
    memcpy(c->nm2, n + pad, bytes);
    c->pm2[bytes - 1] = (uint8_t)(c->pm2[bytes - 1] - 2);      /* p ends in ...ff, n in ...51 / ...73 / ...09: no borrow */
    c->nm2[bytes - 1] = (uint8_t)(c->nm2[bytes - 1] - 2);
    return 0;
}

static int jis_inf(const curve *c, const jpt *p) { return fe_iszero(c, p->z); }
static void jset_inf(const curve *c, jpt *p) { memset(p, 0, sizeof *p); memcpy(p->y, c->one, sizeof(fe)); }
static void jset_g(const curve *c, jpt *p) { memset(p, 0, sizeof *p); memcpy(p->x, c->gx, sizeof(fe)); memcpy(p->y, c->gy, sizeof(fe)); memcpy(p->z, c->one, sizeof(fe)); }

/* Complete addition for a = -3 (RCB 2015, Algorithm 4) */
static void cadd(const curve *c, jpt *r, const jpt *p, const jpt *q) {
    fe t0, t1, t2, t3, t4, x3, y3, z3;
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
    memcpy(r->x, x3, sizeof(fe)); memcpy(r->y, y3, sizeof(fe)); memcpy(r->z, z3, sizeof(fe));
}
/* Complete doubling for a = -3 (RCB 2015, Algorithm 6): 8 multiplications */
static void cdbl(const curve *c, jpt *r, const jpt *p) {
    fe t0, t1, t2, t3, x3, y3, z3;
    fmul_(c, t0, p->x, p->x); fmul_(c, t1, p->y, p->y); fmul_(c, t2, p->z, p->z);
    fmul_(c, t3, p->x, p->y); fadd_(c, t3, t3, t3);
    fmul_(c, z3, p->x, p->z); fadd_(c, z3, z3, z3);
    fmul_(c, y3, c->b, t2); fsub_(c, y3, y3, z3);
    fadd_(c, x3, y3, y3); fadd_(c, y3, x3, y3);
    fsub_(c, x3, t1, y3); fadd_(c, y3, t1, y3);
    fmul_(c, y3, x3, y3); fmul_(c, x3, x3, t3);
    fadd_(c, t3, t2, t2); fadd_(c, t2, t2, t3);
    fmul_(c, z3, c->b, z3);
    fsub_(c, z3, z3, t2); fsub_(c, z3, z3, t0);
    fadd_(c, t3, z3, z3); fadd_(c, z3, z3, t3);
    fadd_(c, t3, t0, t0); fadd_(c, t0, t3, t0);
    fsub_(c, t0, t0, t2);
    fmul_(c, t0, t0, z3); fadd_(c, y3, y3, t0);
    fmul_(c, t0, p->y, p->z); fadd_(c, t0, t0, t0);
    fmul_(c, z3, t0, z3); fsub_(c, x3, x3, z3);
    fmul_(c, z3, t0, t1); fadd_(c, z3, z3, z3); fadd_(c, z3, z3, z3);
    memcpy(r->x, x3, sizeof(fe)); memcpy(r->y, y3, sizeof(fe)); memcpy(r->z, z3, sizeof(fe));
}
/* affine coordinates, big-endian; the point must not be at infinity */
static void jaffine(const curve *c, uint8_t *x, uint8_t *y, const jpt *p) {
    fe zi, ax, ay;
    finv(c, zi, p->z);
    fmul_(c, ax, p->x, zi);
    ffrom_mont(c, ax, ax);
    if (x) fe_store(c, x, ax);
    if (y) { fmul_(c, ay, p->y, zi); ffrom_mont(c, ay, ay); fe_store(c, y, ay); }
}
/* load an uncompressed point and check it is on the curve */
static int jload(const curve *c, jpt *p, const uint8_t *pub, size_t pl) {
    if (pl != 1 + 2 * c->bytes || pub[0] != 4) return -1;
    fe x, y;
    if (fe_load(c, x, pub + 1) || fe_load(c, y, pub + 1 + c->bytes)) return -1;
    fto_mont(c, p->x, x);
    fto_mont(c, p->y, y);
    memcpy(p->z, c->one, sizeof(fe));
    fe l, r, t;
    fmul_(c, l, p->y, p->y);
    fmul_(c, r, p->x, p->x);
    fmul_(c, r, r, p->x);
    fadd_(c, t, p->x, p->x);
    fadd_(c, t, t, p->x);
    fsub_(c, r, r, t);
    fadd_(c, r, r, c->b);
    uint64_t d = 0;
    for (size_t i = 0; i < c->N; i++) d |= l[i] ^ r[i];
    return d == 0 ? 0 : -1;
}

#define ssl_wipe ssl_wipe_
static void jsel(const curve *c, jpt *sel, const jpt *tab, uint32_t w, uint32_t count) {      /* sel = tab[w], scanning every entry */
    memset(sel, 0, sizeof *sel);
    for (uint32_t j = 0; j < count; j++) {
        uint64_t d = j ^ w, mask = ((d | (0 - d)) >> 63) - 1;     /* all ones iff j == w */
        for (size_t l = 0; l < c->N; l++) {
            sel->x[l] |= tab[j].x[l] & mask;
            sel->y[l] |= tab[j].y[l] & mask;
            sel->z[l] |= tab[j].z[l] & mask;
        }
    }
}
static uint32_t nibble(const uint8_t *k, size_t kl, size_t i) {          /* window i counted from the least significant end */
    return (k[kl - 1 - i / 2] >> (4 * (i & 1))) & 15;
}
/* r = k * p for a big-endian secret scalar k of kl bytes: fixed 4-bit windows, every window does 4 doublings, one table scan and one addition */
static void jmul_ct(const curve *c, jpt *r, const jpt *p, const uint8_t *k, size_t kl) {
    jpt tab[16], acc, sel;
    jset_inf(c, &tab[0]);
    tab[1] = *p;
    for (int i = 2; i < 16; i += 2) { cdbl(c, &tab[i], &tab[i / 2]); cadd(c, &tab[i + 1], &tab[i], p); }
    acc = tab[0];
    for (size_t i = 2 * kl; i-- > 0;) {
        if (i != 2 * kl - 1) for (int d = 0; d < 4; d++) cdbl(c, &acc, &acc);
        jsel(c, &sel, tab, nibble(k, kl, i), 16);
        cadd(c, &acc, &acc, &sel);
    }
    *r = acc;
    ssl_wipe(tab, sizeof tab);
    ssl_wipe(&sel, sizeof sel);
    ssl_wipe(&acc, sizeof acc);
}

/* Fixed-base comb for G: tab[i][j] = j * 16^i * G (j = 0 is infinity), built on first use (the table is public data) */
static int g_ready[3];
static jpt g_t256[64][16], g_t384[96][16], g_t521[132][16];
static jpt (*gtable(const curve *c))[16] {
    int w = c->id == 256 ? 0 : c->id == 384 ? 1 : 2;
    jpt (*t)[16] = w == 0 ? g_t256 : w == 1 ? g_t384 : g_t521;
    if (__atomic_load_n(&g_ready[w], __ATOMIC_ACQUIRE)) return t;
    size_t W = 2 * c->bytes;
    jpt base;
    jset_g(c, &base);
    for (size_t i = 0; i < W; i++) {
        jset_inf(c, &t[i][0]);
        t[i][1] = base;
        for (int j = 2; j < 16; j += 2) { cdbl(c, &t[i][j], &t[i][j / 2]); cadd(c, &t[i][j + 1], &t[i][j], &base); }
        for (int d = 0; d < 4; d++) cdbl(c, &base, &base);
    }
    __atomic_store_n(&g_ready[w], 1, __ATOMIC_RELEASE);
    return t;
}
/* r = k * G, constant time */
static void gmul_ct(const curve *c, jpt *r, const uint8_t *k, size_t kl) {
    jpt (*g)[16] = gtable(c);
    jpt acc, sel;
    jset_inf(c, &acc);
    for (size_t i = 0; i < 2 * kl; i++) {
        jsel(c, &sel, g[i], nibble(k, kl, i), 16);
        cadd(c, &acc, &acc, &sel);
    }
    *r = acc;
    ssl_wipe(&sel, sizeof sel);
    ssl_wipe(&acc, sizeof acc);
}

int ssl_ecdsa_verify(int curve_id, const uint8_t *pub, size_t pl, const uint8_t *hash, size_t hl, const uint8_t *r, size_t rl, const uint8_t *s, size_t sl) {
    curve c;
    if (curve_init(&c, curve_id)) return -1;
    size_t n = c.n;
    jpt q, a, b;
    if (jload(&c, &q, pub, pl)) return -1;
    uint32_t rv[18], sv[18], zv[18], w[18], sm[18], u1[18], u2[18], zm[18], rm[18];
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
    uint8_t u1b[72], u2b[72];
    bn_store(u1b, c.bytes, u1);
    bn_store(u2b, c.bytes, u2);
    gmul_ct(&c, &a, u1b, c.bytes);
    jmul_ct(&c, &b, &q, u2b, c.bytes);
    cadd(&c, &a, &a, &b);
    if (jis_inf(&c, &a)) return -1;
    /* x(a)/z == r (mod n)  <=>  X == r Z (mod p), or X == (r + n) Z when r + n < p */
    fe rf, cand, t;
    fe_from32(rf, rv, n);
    fto_mont(&c, cand, rf);
    fmul_(&c, t, cand, a.z);
    uint64_t d = 0;
    for (size_t i = 0; i < c.N; i++) d |= t[i] ^ a.x[i];
    if (d == 0) return 0;
    uint32_t nv[18];
    memcpy(nv, c.o.m, n * 4);
    if (bn_add(nv, nv, rv, n)) return -1;                /* r + n overflowed: it cannot equal an x coordinate */
    if (bn_cmp(nv, c.f.m, n) >= 0) return -1;
    fe_from32(rf, nv, n);
    fto_mont(&c, cand, rf);
    fmul_(&c, t, cand, a.z);
    d = 0;
    for (size_t i = 0; i < c.N; i++) d |= t[i] ^ a.x[i];
    return d == 0 ? 0 : -1;
}

/* ---- ECDSA signing (deterministic nonce, RFC 6979; all secret-dependent arithmetic is constant time) ---- */
static void o_add(const curve *c, uint32_t *r, const uint32_t *a, const uint32_t *b) {
    uint32_t car = bn_add(r, a, b, c->n);
    ct_reduce(r, car, c->o.m, c->n);
}
static void hmac_(int alg, const uint8_t *key, size_t kl, const uint8_t *a, size_t al, uint8_t b0, int has_b0, const uint8_t *x, size_t xl, const uint8_t *h, size_t hl, uint8_t *out) {
    uint8_t buf[72 + 1 + 72 + 72];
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
    int alg = curve_id == 256 ? 256 : curve_id == 384 ? 384 : 512;
    uint32_t dv[18], zv[18], kv[18];
    bn_loadf(dv, n, priv, q);
    int dbad = bn_iszero(dv, n) | ct_geq(dv, c.o.m, n);
    DECLASSIFY(&dbad, sizeof dbad);                        /* whether the key is in range is not secret */
    if (dbad) return -1;
    uint8_t h1[72] = {0}, h1o[72];
    size_t cl = hl < q ? hl : q;
    memcpy(h1 + (q - cl), hash, cl);                    /* bits2int: the leftmost qlen bytes, as a big-endian integer */
    uint32_t hv[18];
    bn_loadf(hv, n, h1, q);
    memcpy(zv, hv, n * 4);
    if (bn_cmp(hv, c.o.m, n) >= 0) bn_sub(hv, hv, c.o.m, n);
    bn_store(h1o, q, hv);                               /* bits2octets */
    uint8_t K[72], V[72], T[72];
    size_t vl = (size_t)alg / 8;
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
        {   /* bits2int: keep the leftmost qbits of the 8q generated bits (7 bits dropped for P-521) */
            unsigned sh = (unsigned)(8 * q - (size_t)c.qbits);
            if (sh) for (size_t i = 0; i < n; i++) kv[i] = (kv[i] >> sh) | (i + 1 < n ? kv[i + 1] << (32 - sh) : 0);
        }
        int kok = !bn_iszero(kv, n) & !ct_geq(kv, c.o.m, n);      /* RFC 6979: rejecting an out-of-range candidate leaks nothing useful */
        DECLASSIFY(&kok, sizeof kok);
        if (kok) {
            uint8_t kb[72];
            bn_store(kb, q, kv);
            jpt rp;
            gmul_ct(&c, &rp, kb, q);
            DECLASSIFY(rp.z, sizeof rp.z);
            uint8_t xb[72];
            int inf = jis_inf(&c, &rp);
            if (!inf) {
                jaffine(&c, xb, NULL, &rp);
                DECLASSIFY(xb, q);                               /* r is half of the public signature */
                uint32_t rv[18], rm[18], dm[18], km[18], zm[18], t[18], sm[18], kinv[18];
                bn_load(rv, n, xb, q);
                if (bn_cmp(rv, c.o.m, n) >= 0) bn_sub(rv, rv, c.o.m, n);
                int rok = !bn_iszero(rv, n);
                DECLASSIFY(&rok, sizeof rok);
                if (rok) {
                    to_mont(&c.o, km, kv);
                    to_mont(&c.o, dm, dv);
                    to_mont(&c.o, rm, rv);
                    uint32_t zr[18];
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
    jpt r;
    gmul_ct(&c, &r, priv, vl);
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
