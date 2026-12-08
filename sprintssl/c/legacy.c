/* The primitives of the opt-in TLS 1.0/1.1 support: MD5, SHA-1, HMAC over them, and AES-CBC with the TLS record check (RFC 2246, 4346, 5246 6.2.3.2).
 * AES here is byte-wise and constant time (no table index depends on data: the S-box is computed as a GF(2^8) inversion), so it is slow; it only
 * serves the legacy suites. */
#include <stdlib.h>
#include <string.h>
#include "sslcore.h"
#ifdef SSL_CTGRIND
#include <valgrind/memcheck.h>
#define DECLASSIFY(p, n) VALGRIND_MAKE_MEM_DEFINED(p, n)
#else
#define DECLASSIFY(p, n) ((void)0)
#endif

static uint32_t rol32(uint32_t x, unsigned n) { return (x << n) | (x >> (32u - n)); }

typedef struct { uint32_t h[5]; uint64_t len; uint8_t buf[64]; } sha1_ctx;
typedef struct { uint32_t h[4]; uint64_t len; uint8_t buf[64]; } md5_ctx;

static void sha1_block(uint32_t h[5], const uint8_t *p) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) w[i] = ((uint32_t)p[4 * i] << 24) | ((uint32_t)p[4 * i + 1] << 16) | ((uint32_t)p[4 * i + 2] << 8) | p[4 * i + 3];
    for (int i = 16; i < 80; i++) w[i] = rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) { f = (b & c) | (~b & d); k = 0x5a827999; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdc; }
        else { f = b ^ c ^ d; k = 0xca62c1d6; }
        uint32_t t = rol32(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol32(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

static const uint32_t MD5K[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122,
    0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8, 0x21e1cde6, 0xc33707d6,
    0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60,
    0xbebfbc70, 0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665, 0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039,
    0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
static const uint8_t MD5S[16] = {7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21};

static void md5_block(uint32_t h[4], const uint8_t *p) {
    uint32_t m[16];
    for (int i = 0; i < 16; i++) m[i] = (uint32_t)p[4 * i] | ((uint32_t)p[4 * i + 1] << 8) | ((uint32_t)p[4 * i + 2] << 16) | ((uint32_t)p[4 * i + 3] << 24);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    for (int i = 0; i < 64; i++) {
        uint32_t f; int g;
        if (i < 16) { f = (b & c) | (~b & d); g = i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
        else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
        else { f = c ^ (b | ~d); g = (7 * i) & 15; }
        uint32_t t = d; d = c; c = b;
        b = b + rol32(a + f + MD5K[i] + m[g], MD5S[(i >> 4) * 4 + (i & 3)]);
        a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
}

/* one engine for both: md5 selects the block function, the padding and the byte order */
typedef struct { int md5; uint32_t h[5]; uint64_t len; uint8_t buf[64]; } mdctx;
static void md_init(mdctx *c, int md5) {
    memset(c, 0, sizeof *c);
    c->md5 = md5;
    if (md5) { c->h[0] = 0x67452301; c->h[1] = 0xefcdab89; c->h[2] = 0x98badcfe; c->h[3] = 0x10325476; }
    else { c->h[0] = 0x67452301; c->h[1] = 0xefcdab89; c->h[2] = 0x98badcfe; c->h[3] = 0x10325476; c->h[4] = 0xc3d2e1f0; }
}
static void md_block(mdctx *c, const uint8_t *p) { if (c->md5) md5_block(c->h, p); else sha1_block(c->h, p); }
static void md_update(mdctx *c, const uint8_t *p, size_t n) {
    size_t fill = (size_t)(c->len & 63);
    c->len += n;
    if (fill) {
        size_t take = 64 - fill < n ? 64 - fill : n;
        memcpy(c->buf + fill, p, take); p += take; n -= take;
        if (fill + take < 64) return;
        md_block(c, c->buf);
    }
    while (n >= 64) { md_block(c, p); p += 64; n -= 64; }
    if (n) memcpy(c->buf, p, n);
}
static void md_final(mdctx *c, uint8_t *out) {
    uint64_t bits = c->len << 3;
    uint8_t pad[72] = {0x80};
    size_t fill = (size_t)(c->len & 63);
    size_t padn = (fill < 56 ? 56 : 120) - fill;
    for (int i = 0; i < 8; i++) pad[padn + (size_t)i] = c->md5 ? (uint8_t)(bits >> (8 * i)) : (uint8_t)(bits >> (56 - 8 * i));
    md_update(c, pad, padn + 8);
    int words = c->md5 ? 4 : 5;
    for (int i = 0; i < words; i++)
        for (int j = 0; j < 4; j++) out[4 * i + j] = c->md5 ? (uint8_t)(c->h[i] >> (8 * j)) : (uint8_t)(c->h[i] >> (24 - 8 * j));
}

int ssl_legacy_hash_len(int alg) { return alg == 1 ? 20 : alg == 5 ? 16 : 0; }
int ssl_legacy_hash(int alg, const uint8_t *p, size_t n, uint8_t *out) {
    if (alg != 1 && alg != 5) return -1;
    mdctx c;
    md_init(&c, alg == 5); md_update(&c, p, n); md_final(&c, out);
    return 0;
}
int ssl_legacy_hmac(int alg, const uint8_t *key, size_t kl, const uint8_t *msg, size_t ml, uint8_t *out) {
    if (alg != 1 && alg != 5) return -1;
    int hl = ssl_legacy_hash_len(alg);
    uint8_t k[64] = {0}, pad[64], inner[20];
    if (kl > 64) ssl_legacy_hash(alg, key, kl, k); else if (kl) memcpy(k, key, kl);
    mdctx c;
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x36;
    md_init(&c, alg == 5); md_update(&c, pad, 64); md_update(&c, msg, ml); md_final(&c, inner);
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x5c;
    md_init(&c, alg == 5); md_update(&c, pad, 64); md_update(&c, inner, (size_t)hl); md_final(&c, out);
    return 0;
}

/* ---- AES, byte-wise and constant time ---- */
static uint8_t xt(uint8_t x) { return (uint8_t)((x << 1) ^ (uint8_t)(0x1b & (0 - (x >> 7)))); }
static uint8_t gm(uint8_t a, uint8_t b) {
    uint8_t r = 0;
    for (int i = 0; i < 8; i++) { r ^= (uint8_t)(a & (0 - (b & 1))); a = xt(a); b >>= 1; }
    return r;
}
static uint8_t ginv(uint8_t x) { /* x^254 */
    uint8_t x2 = gm(x, x), x4 = gm(x2, x2), x8 = gm(x4, x4), x16 = gm(x8, x8), x32 = gm(x16, x16), x64 = gm(x32, x32), x128 = gm(x64, x64);
    return gm(gm(gm(x2, x4), gm(x8, x16)), gm(gm(x32, x64), x128));
}
static uint8_t rotl8(uint8_t x, int n) { return (uint8_t)((x << n) | (x >> (8 - n))); }
static uint8_t sbox(uint8_t x) { uint8_t i = ginv(x); return (uint8_t)(i ^ rotl8(i, 1) ^ rotl8(i, 2) ^ rotl8(i, 3) ^ rotl8(i, 4) ^ 0x63); }
static uint8_t isbox(uint8_t y) { uint8_t t = (uint8_t)(rotl8(y, 1) ^ rotl8(y, 3) ^ rotl8(y, 6) ^ 0x05); return ginv(t); }

typedef struct { uint8_t rk[15][16]; int nr; } laes;
static int laes_setup(laes *a, const uint8_t *key, size_t kl) {
    if (kl != 16 && kl != 32) return -1;
    int nk = (int)kl / 4, nr = nk + 6, total = 4 * (nr + 1);
    uint8_t w[60][4];
    for (int i = 0; i < nk; i++) memcpy(w[i], key + 4 * i, 4);
    uint8_t rc = 1;
    for (int i = nk; i < total; i++) {
        uint8_t t[4];
        memcpy(t, w[i - 1], 4);
        if (i % nk == 0) {
            uint8_t u = t[0];
            t[0] = (uint8_t)(sbox(t[1]) ^ rc); t[1] = sbox(t[2]); t[2] = sbox(t[3]); t[3] = sbox(u);
            rc = xt(rc);
        } else if (nk > 6 && i % nk == 4) {
            for (int j = 0; j < 4; j++) t[j] = sbox(t[j]);
        }
        for (int j = 0; j < 4; j++) w[i][j] = (uint8_t)(w[i - nk][j] ^ t[j]);
    }
    for (int r = 0; r <= nr; r++) for (int c = 0; c < 4; c++) memcpy(a->rk[r] + 4 * c, w[4 * r + c], 4);
    a->nr = nr;
    return 0;
}
static void laes_enc(const laes *a, const uint8_t in[16], uint8_t out[16]) {
    uint8_t s[16], t[16];
    for (int i = 0; i < 16; i++) s[i] = (uint8_t)(in[i] ^ a->rk[0][i]);
    for (int r = 1; r <= a->nr; r++) {
        for (int c = 0; c < 4; c++) for (int j = 0; j < 4; j++) t[4 * c + j] = sbox(s[4 * ((c + j) & 3) + j]);   /* SubBytes + ShiftRows */
        if (r < a->nr) {
            for (int c = 0; c < 4; c++) {
                uint8_t *p = t + 4 * c, p0 = p[0], p1 = p[1], p2 = p[2], p3 = p[3];
                s[4 * c] = (uint8_t)(xt(p0) ^ (xt(p1) ^ p1) ^ p2 ^ p3);
                s[4 * c + 1] = (uint8_t)(p0 ^ xt(p1) ^ (xt(p2) ^ p2) ^ p3);
                s[4 * c + 2] = (uint8_t)(p0 ^ p1 ^ xt(p2) ^ (xt(p3) ^ p3));
                s[4 * c + 3] = (uint8_t)((xt(p0) ^ p0) ^ p1 ^ p2 ^ xt(p3));
            }
        } else memcpy(s, t, 16);
        for (int i = 0; i < 16; i++) s[i] ^= a->rk[r][i];
    }
    memcpy(out, s, 16);
}
static void laes_dec(const laes *a, const uint8_t in[16], uint8_t out[16]) {
    uint8_t s[16], t[16];
    for (int i = 0; i < 16; i++) s[i] = (uint8_t)(in[i] ^ a->rk[a->nr][i]);
    for (int r = a->nr - 1; r >= 0; r--) {
        for (int c = 0; c < 4; c++) for (int j = 0; j < 4; j++) t[4 * ((c + j) & 3) + j] = isbox(s[4 * c + j]);   /* InvShiftRows + InvSubBytes */
        for (int i = 0; i < 16; i++) t[i] ^= a->rk[r][i];
        if (r > 0) {
            for (int c = 0; c < 4; c++) {
                uint8_t *p = t + 4 * c, p0 = p[0], p1 = p[1], p2 = p[2], p3 = p[3];
                s[4 * c] = (uint8_t)(gm(p0, 14) ^ gm(p1, 11) ^ gm(p2, 13) ^ gm(p3, 9));
                s[4 * c + 1] = (uint8_t)(gm(p0, 9) ^ gm(p1, 14) ^ gm(p2, 11) ^ gm(p3, 13));
                s[4 * c + 2] = (uint8_t)(gm(p0, 13) ^ gm(p1, 9) ^ gm(p2, 14) ^ gm(p3, 11));
                s[4 * c + 3] = (uint8_t)(gm(p0, 11) ^ gm(p1, 13) ^ gm(p2, 9) ^ gm(p3, 14));
            }
        } else memcpy(s, t, 16);
    }
    memcpy(out, s, 16);
}

int ssl_cbc_seal(const uint8_t *key, size_t kl, const uint8_t iv[16], const uint8_t *in, size_t n, uint8_t *out) {
    laes a;
    if (n % 16) return -1;
    if (ssl_accel_aesgcm() && ssl_accel_cbc(1, key, kl, iv, in, n, out) == 0) return 0;
    if (laes_setup(&a, key, kl)) return -1;
    uint8_t prev[16], x[16];
    memcpy(prev, iv, 16);
    for (size_t o = 0; o < n; o += 16) {
        for (int i = 0; i < 16; i++) x[i] = (uint8_t)(in[o + (size_t)i] ^ prev[i]);
        laes_enc(&a, x, out + o);
        memcpy(prev, out + o, 16);
    }
    return 0;
}
int ssl_cbc_open(const uint8_t *key, size_t kl, const uint8_t iv[16], const uint8_t *in, size_t n, uint8_t *out) {
    laes a;
    if (n % 16) return -1;
    if (ssl_accel_aesgcm() && ssl_accel_cbc(0, key, kl, iv, in, n, out) == 0) return 0;
    if (laes_setup(&a, key, kl)) return -1;
    uint8_t prev[16], x[16], cur[16];
    memcpy(prev, iv, 16);
    for (size_t o = 0; o < n; o += 16) {
        memcpy(cur, in + o, 16);
        laes_dec(&a, cur, x);
        for (int i = 0; i < 16; i++) out[o + (size_t)i] = (uint8_t)(x[i] ^ prev[i]);
        memcpy(prev, cur, 16);
    }
    return 0;
}

/* One CBC record (MAC-then-encrypt, HMAC-SHA1). hdr13 = seq(8) type(1) version(2) length(2, ignored: it is rebuilt). ct holds the explicit IV first when
 * explicit_iv is set (TLS 1.1+), else iv is the chained one. Bad padding is treated as no padding so the MAC still runs and both failures give the same
 * answer (BearSSL's approach); the residual timing difference is the hash-length one of Lucky13. Returns the plaintext length or -1. */
long ssl_cbc_record_open(const uint8_t *key, size_t kl, const uint8_t *mac_key, const uint8_t iv[16], const uint8_t hdr13[13], int explicit_iv, const uint8_t *ct, size_t n, uint8_t *out) {
    size_t skip = explicit_iv ? 16 : 0;
    if (n < skip + 16 || (n - skip) % 16 || n > 16384 + 2048) return -1;
    uint8_t *pt = malloc(n);
    if (!pt) return -1;
    if (ssl_cbc_open(key, kl, explicit_iv ? ct : iv, ct + skip, n - skip, pt)) { free(pt); return -1; }
    size_t m = n - skip;
    uint8_t padv = pt[m - 1];
    size_t padn = (size_t)padv + 1;
    int good = padn + 20 <= m;
    /* the padding bytes must all equal padv; check them all regardless */
    uint8_t bad = 0;
    for (size_t i = 0; i < 256 && i < m; i++) {
        uint8_t inpad = (uint8_t)(0 - (uint8_t)(i < padn));
        bad |= (uint8_t)(inpad & (pt[m - 1 - i] ^ padv));
    }
    good &= (int)(((unsigned)bad - 1u) >> 31) & 1;      /* bad == 0 */
    padn &= (size_t)0 - (size_t)good;                    /* no padding is assumed when it was not valid */
    /* Known residual (Lucky13): the padding length decides how many bytes the MAC hashes, so it is observable through the number of SHA-1 blocks.
     * Declassified here so that ctgrind checks everything else (keys, the MAC comparison, the plaintext) and the leak stays one deliberate line. */
    DECLASSIFY(&padn, sizeof padn);
    if (m < padn + 20) { free(pt); return -1; }
    size_t plen = m - padn - 20;
    uint8_t *buf = malloc(13 + plen);
    if (!buf) { free(pt); return -1; }
    memcpy(buf, hdr13, 11);
    buf[11] = (uint8_t)(plen >> 8); buf[12] = (uint8_t)plen;
    memcpy(buf + 13, pt, plen);
    uint8_t mac[20];
    ssl_legacy_hmac(1, mac_key, 20, buf, 13 + plen, mac);
    uint8_t diff = 0;
    for (int i = 0; i < 20; i++) diff |= (uint8_t)(mac[i] ^ pt[plen + (size_t)i]);
    int accept = (int)(((unsigned)diff - 1u) >> 31) & good;     /* diff == 0 and good */
    DECLASSIFY(&accept, sizeof accept);                         /* the accept / reject decision is public */
    long r = accept ? (long)plen : -1;
    memcpy(out, pt, plen);       /* always, so that accepted and rejected records take the same time; out is only meaningful when r >= 0 */
    free(buf); free(pt);
    return r;
}
