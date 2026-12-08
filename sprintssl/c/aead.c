/* AES-128/256 (encryption only), GCM (SP 800-38D), ChaCha20 and Poly1305 (RFC 8439) */
#include <string.h>
#include "sslcore.h"

#ifdef SSL_CTGRIND
#include <valgrind/memcheck.h>
#define DECLASSIFY(p, n) VALGRIND_MAKE_MEM_DEFINED(p, n)   /* the accept / reject decision is public */
#else
#define DECLASSIFY(p, n) ((void)0)
#endif
/* ---- AES: bitsliced, table-free, constant time ----
 * Four blocks are processed at once: bit plane i is a 64-bit word whose lane (16 * block + position) holds bit i of that state byte. The S-box is
 * (the Boyar-Peralta boolean circuit on planes), so there is no secret-dependent table index or branch. This is the portable path; AES-NI is used when present. */
typedef uint64_t plane;
#define M16(v) ((uint64_t)(v) * 0x0001000100010001ULL)
/* S-box circuit: Boyar and Peralta, "A new combinational logic minimization technique with applications to cryptology" (113 gates), in the form used by
 * BearSSL's aes_ct64.c (Copyright (c) 2016 Thomas Pornin, MIT licence: see licenses/ in the Sprint tree). x0 is the high bit, x7 the low bit. */
static void bs_sbox(plane *q) {
	plane x0, x1, x2, x3, x4, x5, x6, x7;
	plane y1, y2, y3, y4, y5, y6, y7, y8, y9;
	plane y10, y11, y12, y13, y14, y15, y16, y17, y18, y19;
	plane y20, y21;
	plane z0, z1, z2, z3, z4, z5, z6, z7, z8, z9;
	plane z10, z11, z12, z13, z14, z15, z16, z17;
	plane t0, t1, t2, t3, t4, t5, t6, t7, t8, t9;
	plane t10, t11, t12, t13, t14, t15, t16, t17, t18, t19;
	plane t20, t21, t22, t23, t24, t25, t26, t27, t28, t29;
	plane t30, t31, t32, t33, t34, t35, t36, t37, t38, t39;
	plane t40, t41, t42, t43, t44, t45, t46, t47, t48, t49;
	plane t50, t51, t52, t53, t54, t55, t56, t57, t58, t59;
	plane t60, t61, t62, t63, t64, t65, t66, t67;
	plane s0, s1, s2, s3, s4, s5, s6, s7;

	x0 = q[7];
	x1 = q[6];
	x2 = q[5];
	x3 = q[4];
	x4 = q[3];
	x5 = q[2];
	x6 = q[1];
	x7 = q[0];

	/*
	 * Top linear transformation.
	 */
	y14 = x3 ^ x5;
	y13 = x0 ^ x6;
	y9 = x0 ^ x3;
	y8 = x0 ^ x5;
	t0 = x1 ^ x2;
	y1 = t0 ^ x7;
	y4 = y1 ^ x3;
	y12 = y13 ^ y14;
	y2 = y1 ^ x0;
	y5 = y1 ^ x6;
	y3 = y5 ^ y8;
	t1 = x4 ^ y12;
	y15 = t1 ^ x5;
	y20 = t1 ^ x1;
	y6 = y15 ^ x7;
	y10 = y15 ^ t0;
	y11 = y20 ^ y9;
	y7 = x7 ^ y11;
	y17 = y10 ^ y11;
	y19 = y10 ^ y8;
	y16 = t0 ^ y11;
	y21 = y13 ^ y16;
	y18 = x0 ^ y16;

	/*
	 * Non-linear section.
	 */
	t2 = y12 & y15;
	t3 = y3 & y6;
	t4 = t3 ^ t2;
	t5 = y4 & x7;
	t6 = t5 ^ t2;
	t7 = y13 & y16;
	t8 = y5 & y1;
	t9 = t8 ^ t7;
	t10 = y2 & y7;
	t11 = t10 ^ t7;
	t12 = y9 & y11;
	t13 = y14 & y17;
	t14 = t13 ^ t12;
	t15 = y8 & y10;
	t16 = t15 ^ t12;
	t17 = t4 ^ t14;
	t18 = t6 ^ t16;
	t19 = t9 ^ t14;
	t20 = t11 ^ t16;
	t21 = t17 ^ y20;
	t22 = t18 ^ y19;
	t23 = t19 ^ y21;
	t24 = t20 ^ y18;

	t25 = t21 ^ t22;
	t26 = t21 & t23;
	t27 = t24 ^ t26;
	t28 = t25 & t27;
	t29 = t28 ^ t22;
	t30 = t23 ^ t24;
	t31 = t22 ^ t26;
	t32 = t31 & t30;
	t33 = t32 ^ t24;
	t34 = t23 ^ t33;
	t35 = t27 ^ t33;
	t36 = t24 & t35;
	t37 = t36 ^ t34;
	t38 = t27 ^ t36;
	t39 = t29 & t38;
	t40 = t25 ^ t39;

	t41 = t40 ^ t37;
	t42 = t29 ^ t33;
	t43 = t29 ^ t40;
	t44 = t33 ^ t37;
	t45 = t42 ^ t41;
	z0 = t44 & y15;
	z1 = t37 & y6;
	z2 = t33 & x7;
	z3 = t43 & y16;
	z4 = t40 & y1;
	z5 = t29 & y7;
	z6 = t42 & y11;
	z7 = t45 & y17;
	z8 = t41 & y10;
	z9 = t44 & y12;
	z10 = t37 & y3;
	z11 = t33 & y4;
	z12 = t43 & y13;
	z13 = t40 & y5;
	z14 = t29 & y2;
	z15 = t42 & y9;
	z16 = t45 & y14;
	z17 = t41 & y8;

	/*
	 * Bottom linear transformation.
	 */
	t46 = z15 ^ z16;
	t47 = z10 ^ z11;
	t48 = z5 ^ z13;
	t49 = z9 ^ z10;
	t50 = z2 ^ z12;
	t51 = z2 ^ z5;
	t52 = z7 ^ z8;
	t53 = z0 ^ z3;
	t54 = z6 ^ z7;
	t55 = z16 ^ z17;
	t56 = z12 ^ t48;
	t57 = t50 ^ t53;
	t58 = z4 ^ t46;
	t59 = z3 ^ t54;
	t60 = t46 ^ t57;
	t61 = z14 ^ t57;
	t62 = t52 ^ t58;
	t63 = t49 ^ t58;
	t64 = z4 ^ t59;
	t65 = t61 ^ t62;
	t66 = z1 ^ t63;
	s0 = t59 ^ t63;
	s6 = t56 ^ ~t62;
	s7 = t48 ^ ~t60;
	t67 = t64 ^ t65;
	s3 = t53 ^ t66;
	s4 = t51 ^ t66;
	s5 = t47 ^ t65;
	s1 = t64 ^ ~s3;
	s2 = t55 ^ ~t67;

	q[7] = s0;
	q[6] = s1;
	q[5] = s2;
	q[4] = s3;
	q[3] = s4;
	q[2] = s5;
	q[1] = s6;
	q[0] = s7;
}
static uint64_t transpose8(uint64_t x) {                         /* 8x8 bit matrix: byte i bit j <-> byte j bit i */
    uint64_t t;
    t = (x ^ (x >> 7)) & 0x00AA00AA00AA00AAULL; x ^= t ^ (t << 7);
    t = (x ^ (x >> 14)) & 0x0000CCCC0000CCCCULL; x ^= t ^ (t << 14);
    t = (x ^ (x >> 28)) & 0x00000000F0F0F0F0ULL; x ^= t ^ (t << 28);
    return x;
}
static void bs_pack(plane *q, const uint8_t *in) {              /* 64 bytes -> 8 planes */
    for (int i = 0; i < 8; i++) q[i] = 0;
    for (int g = 0; g < 8; g++) {
        uint64_t w = 0;
        for (int j = 0; j < 8; j++) w |= (uint64_t)in[8 * g + j] << (8 * j);
        w = transpose8(w);
        for (int i = 0; i < 8; i++) q[i] |= ((w >> (8 * i)) & 0xff) << (8 * g);
    }
}
static void bs_unpack(uint8_t *out, const plane *q) {
    for (int g = 0; g < 8; g++) {
        uint64_t w = 0;
        for (int i = 0; i < 8; i++) w |= ((q[i] >> (8 * g)) & 0xff) << (8 * i);
        w = transpose8(w);
        for (int j = 0; j < 8; j++) out[8 * g + j] = (uint8_t)(w >> (8 * j));
    }
}
static plane rotr_groups(plane x, unsigned s) {                  /* inside every 16-lane block: new lane L = old lane (L + s) mod 16 */
    plane lo = M16((1u << (16 - s)) - 1);
    return ((x >> s) & lo) | ((x << (16 - s)) & ~lo);
}
static void bs_shiftrows(plane *q) {
    for (int i = 0; i < 8; i++) {
        plane x = q[i], r = x & M16(0x1111);
        for (unsigned rw = 1; rw < 4; rw++) r |= rotr_groups(x & M16(0x1111u << rw), 4 * rw);
        q[i] = r;
    }
}
static void bs_rot1(plane *r, const plane *a) {                  /* byte of row r+1 (the next row of the same column) */
    for (int i = 0; i < 8; i++) r[i] = ((a[i] >> 1) & M16(0x7777)) | ((a[i] << 3) & M16(0x8888));
}
static void bs_mixcolumns(plane *q) {
    plane r1[8], r2[8], r3[8], s[8], x[8];
    bs_rot1(r1, q); bs_rot1(r2, r1); bs_rot1(r3, r2);
    for (int i = 0; i < 8; i++) s[i] = q[i] ^ r1[i];
    x[0] = s[7]; x[1] = s[0] ^ s[7]; x[2] = s[1]; x[3] = s[2] ^ s[7]; x[4] = s[3] ^ s[7]; x[5] = s[4]; x[6] = s[5]; x[7] = s[6];   /* xtime */
    for (int i = 0; i < 8; i++) q[i] = x[i] ^ r1[i] ^ r2[i] ^ r3[i];
}
typedef struct {
    plane rk[15][8];       /* round keys replicated over the four block lanes */
    int rounds;
} aes_key;
static void bs_sub_bytes4(uint8_t b[4]) {                         /* S-box of four bytes (key schedule) */
    uint8_t buf[64] = {0};
    plane q[8];
    memcpy(buf, b, 4);
    bs_pack(q, buf);
    bs_sbox(q);
    bs_unpack(buf, q);
    memcpy(b, buf, 4);
}
static uint8_t xtime(uint8_t x) { return (uint8_t)((x << 1) ^ ((0 - (uint8_t)(x >> 7)) & 0x1b)); }
static int aes_setup(aes_key *k, const uint8_t *key, size_t kl) {
    if (kl != 16 && kl != 32) return -1;
    int nk = (int)(kl / 4);
    k->rounds = nk + 6;
    uint8_t w[60][4];
    memcpy(w, key, kl);
    uint8_t rcon = 1;
    for (int i = nk; i < 4 * (k->rounds + 1); i++) {
        uint8_t t[4];
        memcpy(t, w[i - 1], 4);
        if (i % nk == 0) {
            uint8_t a = t[0];
            t[0] = t[1]; t[1] = t[2]; t[2] = t[3]; t[3] = a;
            bs_sub_bytes4(t);
            t[0] ^= rcon;
            rcon = xtime(rcon);
        } else if (nk > 6 && i % nk == 4) {
            bs_sub_bytes4(t);
        }
        for (int j = 0; j < 4; j++) w[i][j] = (uint8_t)(w[i - nk][j] ^ t[j]);
    }
    for (int r = 0; r <= k->rounds; r++) {
        uint8_t rep[64];
        for (int l = 0; l < 64; l++) rep[l] = ((const uint8_t *)w)[16 * r + (l & 15)];
        bs_pack(k->rk[r], rep);
    }
    memset(w, 0, sizeof w);
    return 0;
}
/* four independent blocks (64 bytes) */
static void aes_encrypt4(const aes_key *k, const uint8_t in[64], uint8_t out[64]) {
    plane q[8];
    bs_pack(q, in);
    for (int i = 0; i < 8; i++) q[i] ^= k->rk[0][i];
    for (int r = 1; r <= k->rounds; r++) {
        bs_sbox(q);
        bs_shiftrows(q);
        if (r != k->rounds) bs_mixcolumns(q);
        for (int i = 0; i < 8; i++) q[i] ^= k->rk[r][i];
    }
    bs_unpack(out, q);
}
static void aes_encrypt(const aes_key *k, const uint8_t in[16], uint8_t out[16]) {
    uint8_t b[64] = {0}, o[64];
    memcpy(b, in, 16);
    aes_encrypt4(k, b, o);
    memcpy(out, o, 16);
}

/* ---- GCM ---- */
typedef struct {
    uint64_t hi, lo;
} u128;

static u128 gmul(u128 x, u128 h) { /* bitwise multiplication in GF(2^128), x and h as big-endian bit strings */
    u128 z = {0, 0}, v = h;
    for (int i = 0; i < 128; i++) {
        uint64_t bit = i < 64 ? (x.hi >> (63 - i)) & 1 : (x.lo >> (127 - i)) & 1;
        uint64_t m = (uint64_t)0 - bit;
        z.hi ^= v.hi & m; z.lo ^= v.lo & m;
        uint64_t lsb = v.lo & 1;
        v.lo = (v.lo >> 1) | (v.hi << 63);
        v.hi = (v.hi >> 1) ^ (((uint64_t)0 - lsb) & 0xe100000000000000ULL);
    }
    return z;
}
static u128 load128(const uint8_t *p) {
    u128 r = {0, 0};
    for (int i = 0; i < 8; i++) { r.hi = (r.hi << 8) | p[i]; r.lo = (r.lo << 8) | p[8 + i]; }
    return r;
}
static void store128(u128 v, uint8_t *p) {
    for (int i = 0; i < 8; i++) { p[i] = (uint8_t)(v.hi >> (56 - 8 * i)); p[8 + i] = (uint8_t)(v.lo >> (56 - 8 * i)); }
}

static void ghash_update(u128 *y, u128 h, const uint8_t *p, size_t n) {
    while (n > 0) {
        uint8_t b[16] = {0};
        size_t k = n < 16 ? n : 16;
        memcpy(b, p, k);
        u128 x = load128(b);
        y->hi ^= x.hi; y->lo ^= x.lo;
        *y = gmul(*y, h);
        p += k; n -= k;
    }
}

static void gcm_ctr(const aes_key *k, const uint8_t j0[16], const uint8_t *in, size_t n, uint8_t *out) {
    uint8_t ctr[16], blk[64], ks[64];
    memcpy(ctr, j0, 16);
    for (size_t off = 0; off < n; off += 64) {
        for (int b = 0; b < 4; b++) {
            for (int i = 15; i >= 12; i--)
                if (++ctr[i]) break;
            memcpy(blk + 16 * b, ctr, 16);
        }
        aes_encrypt4(k, blk, ks);
        size_t m = n - off < 64 ? n - off : 64;
        for (size_t i = 0; i < m; i++) out[off + i] = (uint8_t)(in[off + i] ^ ks[i]);
    }
    memset(ks, 0, sizeof ks);
}

static void gcm_tag(const aes_key *k, const uint8_t j0[16], u128 h, const uint8_t *aad, size_t al, const uint8_t *ct, size_t n, uint8_t tag[16]) {
    u128 y = {0, 0};
    ghash_update(&y, h, aad, al);
    ghash_update(&y, h, ct, n);
    uint8_t lens[16];
    uint64_t ab = (uint64_t)al * 8, cb = (uint64_t)n * 8;
    for (int i = 0; i < 8; i++) { lens[i] = (uint8_t)(ab >> (56 - 8 * i)); lens[8 + i] = (uint8_t)(cb >> (56 - 8 * i)); }
    ghash_update(&y, h, lens, 16);
    uint8_t s[16], e[16];
    store128(y, s);
    aes_encrypt(k, j0, e);
    for (int i = 0; i < 16; i++) tag[i] = (uint8_t)(s[i] ^ e[i]);
}

int ssl_aes_gcm_seal(const uint8_t *key, size_t kl, const uint8_t *nonce, const uint8_t *aad, size_t al, const uint8_t *pt, size_t n, uint8_t *out) {
#ifndef SSL_NO_ACCEL
    if (ssl_accel_aesgcm()) return ssl_accel_gcm(1, key, kl, nonce, aad, al, pt, n, out);
#endif
    aes_key k;
    if (aes_setup(&k, key, kl)) return -1;
    uint8_t zero[16] = {0}, hb[16], j0[16];
    aes_encrypt(&k, zero, hb);
    memcpy(j0, nonce, 12);
    j0[12] = 0; j0[13] = 0; j0[14] = 0; j0[15] = 1;
    gcm_ctr(&k, j0, pt, n, out);
    gcm_tag(&k, j0, load128(hb), aad, al, out, n, out + n);
    return 0;
}

int ssl_aes_gcm_open(const uint8_t *key, size_t kl, const uint8_t *nonce, const uint8_t *aad, size_t al, const uint8_t *ct, size_t n, uint8_t *out) {
#ifndef SSL_NO_ACCEL
    if (ssl_accel_aesgcm()) return ssl_accel_gcm(0, key, kl, nonce, aad, al, ct, n, out);
#endif
    aes_key k;
    if (n < 16 || aes_setup(&k, key, kl)) return -1;
    n -= 16;
    uint8_t zero[16] = {0}, hb[16], j0[16], tag[16];
    aes_encrypt(&k, zero, hb);
    memcpy(j0, nonce, 12);
    j0[12] = 0; j0[13] = 0; j0[14] = 0; j0[15] = 1;
    gcm_tag(&k, j0, load128(hb), aad, al, ct, n, tag);
    uint8_t d = 0;
    for (int i = 0; i < 16; i++) d |= (uint8_t)(tag[i] ^ ct[n + (size_t)i]);
    DECLASSIFY(&d, 1);
    if (d) return -1;
    gcm_ctr(&k, j0, ct, n, out);
    return 0;
}

/* ---- ChaCha20 ---- */
static uint32_t rol32(uint32_t x, unsigned n) { return (x << n) | (x >> (32u - n)); }
static uint32_t ld32le(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void st32le(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

#define QR(a, b, c, d) a += b; d ^= a; d = rol32(d, 16); c += d; b ^= c; b = rol32(b, 12); a += b; d ^= a; d = rol32(d, 8); c += d; b ^= c; b = rol32(b, 7)
static void chacha_block(const uint8_t key[32], uint32_t ctr, const uint8_t nonce[12], uint8_t out[64]) {
    uint32_t s[16] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574}, x[16];
    for (int i = 0; i < 8; i++) s[4 + i] = ld32le(key + 4 * i);
    s[12] = ctr;
    for (int i = 0; i < 3; i++) s[13 + i] = ld32le(nonce + 4 * i);
    memcpy(x, s, sizeof x);
    for (int i = 0; i < 10; i++) {
        QR(x[0], x[4], x[8], x[12]); QR(x[1], x[5], x[9], x[13]); QR(x[2], x[6], x[10], x[14]); QR(x[3], x[7], x[11], x[15]);
        QR(x[0], x[5], x[10], x[15]); QR(x[1], x[6], x[11], x[12]); QR(x[2], x[7], x[8], x[13]); QR(x[3], x[4], x[9], x[14]);
    }
    for (int i = 0; i < 16; i++) st32le(out + 4 * i, x[i] + s[i]);
}
static void chacha_xor(const uint8_t key[32], uint32_t ctr, const uint8_t nonce[12], const uint8_t *in, size_t n, uint8_t *out) {
    uint8_t b[64];
    size_t off = 0;
#ifndef SSL_NO_ACCEL
    if (ssl_accel_avx2()) {
        off = ssl_chacha_xor8(key, ctr, nonce, in, n, out);
        ctr += (uint32_t)(off / 64);
    }
    size_t o4 = ssl_chacha_xor4(key, ctr, nonce, in + off, n - off, out + off);
    off += o4;
    ctr += (uint32_t)(o4 / 64);
#endif
    for (; off < n; off += 64, ctr++) {
        chacha_block(key, ctr, nonce, b);
        size_t m = n - off < 64 ? n - off : 64;
        for (size_t i = 0; i < m; i++) out[off + i] = (uint8_t)(in[off + i] ^ b[i]);
    }
}

/* ---- Poly1305 (44-bit limbs, 64x64 -> 128 bit products) ---- */
__extension__ typedef unsigned __int128 poly_u128;
static uint64_t ld64le(const uint8_t *p) { return (uint64_t)ld32le(p) | ((uint64_t)ld32le(p + 4) << 32); }
#define M44 0xfffffffffffULL
#define M42 0x3ffffffffffULL

typedef struct { uint64_t r0, r1, r2, s1, s2, h0, h1, h2; } poly_state;

/* n whole 16-byte blocks (each with the 2^128 bit set) */
static void poly_blocks(poly_state *st, const uint8_t *p, size_t n) {
    uint64_t r0 = st->r0, r1 = st->r1, r2 = st->r2, s1 = st->s1, s2 = st->s2, h0 = st->h0, h1 = st->h1, h2 = st->h2;
    for (; n > 0; n--, p += 16) {
        uint64_t t0 = ld64le(p), t1 = ld64le(p + 8);
        h0 += t0 & M44;
        h1 += ((t0 >> 44) | (t1 << 20)) & M44;
        h2 += ((t1 >> 24) & M42) | (1ULL << 40);
        poly_u128 d0 = (poly_u128)h0 * r0 + (poly_u128)h1 * s2 + (poly_u128)h2 * s1;
        poly_u128 d1 = (poly_u128)h0 * r1 + (poly_u128)h1 * r0 + (poly_u128)h2 * s2;
        poly_u128 d2 = (poly_u128)h0 * r2 + (poly_u128)h1 * r1 + (poly_u128)h2 * r0;
        uint64_t c = (uint64_t)(d0 >> 44); h0 = (uint64_t)d0 & M44;
        d1 += c; c = (uint64_t)(d1 >> 44); h1 = (uint64_t)d1 & M44;
        d2 += c; c = (uint64_t)(d2 >> 42); h2 = (uint64_t)d2 & M42;
        h0 += c * 5; c = h0 >> 44; h0 &= M44; h1 += c;
    }
    st->h0 = h0; st->h1 = h1; st->h2 = h2;
}

/* a run of bytes, the last partial block zero padded (the AEAD construction pads each part to 16 bytes) */
static void poly_padded(poly_state *st, const uint8_t *p, size_t n) {
    poly_blocks(st, p, n / 16);
    p += (n / 16) * 16;
    n %= 16;
    if (n) {
        uint8_t last[16] = {0};
        memcpy(last, p, n);
        poly_blocks(st, last, 1);
    }
}

static void poly1305(const uint8_t key[32], const uint8_t *aad, size_t al, const uint8_t *ct, size_t cl, uint8_t tag[16]) {
    poly_state st = {0};
    uint64_t t0 = ld64le(key), t1 = ld64le(key + 8);
    st.r0 = t0 & 0xffc0fffffffULL;
    st.r1 = ((t0 >> 44) | (t1 << 20)) & 0xfffffc0ffffULL;
    st.r2 = (t1 >> 24) & 0x00ffffffc0fULL;
    st.s1 = st.r1 * 20;
    st.s2 = st.r2 * 20;
    poly_padded(&st, aad, al);
    poly_padded(&st, ct, cl);
    uint8_t lenblk[16];
    uint64_t a = al, c = cl;
    for (int i = 0; i < 8; i++) { lenblk[i] = (uint8_t)(a >> (8 * i)); lenblk[8 + i] = (uint8_t)(c >> (8 * i)); }
    poly_blocks(&st, lenblk, 1);
    uint64_t h0 = st.h0, h1 = st.h1, h2 = st.h2, g0, g1, g2, cc;
    cc = h1 >> 44; h1 &= M44; h2 += cc; cc = h2 >> 42; h2 &= M42; h0 += cc * 5; cc = h0 >> 44; h0 &= M44; h1 += cc;
    cc = h1 >> 44; h1 &= M44; h2 += cc; cc = h2 >> 42; h2 &= M42; h0 += cc * 5; cc = h0 >> 44; h0 &= M44; h1 += cc;
    g0 = h0 + 5; cc = g0 >> 44; g0 &= M44;
    g1 = h1 + cc; cc = g1 >> 44; g1 &= M44;
    g2 = h2 + cc - (1ULL << 42);
    uint64_t mask = (g2 >> 63) - 1;     /* all ones when h >= 2^130 - 5 */
    g0 &= mask; g1 &= mask; g2 &= mask;
    mask = ~mask;
    h0 = (h0 & mask) | g0; h1 = (h1 & mask) | g1; h2 = (h2 & mask) | g2;
    uint64_t f0 = h0 | (h1 << 44), f1 = (h1 >> 20) | (h2 << 24);
    uint64_t k0 = ld64le(key + 16), k1 = ld64le(key + 24);
    f0 += k0;
    f1 += k1 + (f0 < k0);
    for (int i = 0; i < 8; i++) { tag[i] = (uint8_t)(f0 >> (8 * i)); tag[8 + i] = (uint8_t)(f1 >> (8 * i)); }
}

static void poly_padded_tag(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t al, const uint8_t *ct, size_t n, uint8_t tag[16]) {
    uint8_t otk[64];
    chacha_block(key, 0, nonce, otk);
    poly1305(otk, aad, al, ct, n, tag);
}

void ssl_chacha_seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t al, const uint8_t *pt, size_t n, uint8_t *out) {
    chacha_xor(key, 1, nonce, pt, n, out);
    poly_padded_tag(key, nonce, aad, al, out, n, out + n);
}

int ssl_chacha_open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t al, const uint8_t *ct, size_t n, uint8_t *out) {
    if (n < 16) return -1;
    n -= 16;
    uint8_t tag[16], d = 0;
    poly_padded_tag(key, nonce, aad, al, ct, n, tag);
    for (int i = 0; i < 16; i++) d |= (uint8_t)(tag[i] ^ ct[n + (size_t)i]);
    DECLASSIFY(&d, 1);
    if (d) return -1;
    chacha_xor(key, 1, nonce, ct, n, out);
    return 0;
}

/* QUIC header protection (RFC 9001 5.4): the mask is one AES-ECB block, or one ChaCha20 block keyed by the sample (counter = first 4 bytes, little endian) */
int ssl_aes_block(const uint8_t *key, size_t kl, const uint8_t in[16], uint8_t out[16]) {
    aes_key k;
    if (aes_setup(&k, key, kl)) return -1;
    aes_encrypt(&k, in, out);
    return 0;
}
void ssl_chacha_hp(const uint8_t key[32], const uint8_t sample[16], uint8_t out[5]) {
    uint32_t ctr = (uint32_t)sample[0] | ((uint32_t)sample[1] << 8) | ((uint32_t)sample[2] << 16) | ((uint32_t)sample[3] << 24);
    uint8_t blk[64];
    chacha_block(key, ctr, sample + 4, blk);
    memcpy(out, blk, 5);
}
