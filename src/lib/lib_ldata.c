/* _ldata: what love.data needs in C: digests, base64 and hex, LZ4 blocks, and Lua 5.3's string.pack family. Bytes come as strings (taken as
 * they are, UTF-8 or not) or typed.u8 arrays and are given back as typed.u8. */
#include "sp.h"
#include <math.h>
#include <limits.h>

typedef struct { const uint8_t *p; size_t n; } Bytes;
static int bytes_of(VM *vm, SpValue v, Bytes *b) {
    if (v.type == T_STRING) { b->p = (const uint8_t *)AS_STR(v)->dp; b->n = (size_t)AS_STR(v)->len; return 0; }
    if (typed_is(v) && typed_kind(v) == TK_U8) { b->p = typed_u8_data(v); b->n = (size_t)typed_len(v); return 0; }
    return vm_set_error(vm, E_TYPE, "expected a string or bytes, not %s", type_name(v));
}
typedef struct { uint8_t *d; size_t n, cap; int bad; } Buf;
static uint8_t *room(Buf *b, size_t k) {
    if (b->n + k > b->cap) {
        size_t c = b->cap ? b->cap * 2 : 64;
        while (c < b->n + k) c *= 2;
        uint8_t *q = realloc(b->d, c);
        if (!q) { b->bad = 1; return NULL; }
        b->d = q; b->cap = c;
    }
    return b->d + b->n;
}
static void put(Buf *b, const void *p, size_t k) {
    uint8_t *q = room(b, k);
    if (q) { if (k) memcpy(q, p, k); b->n += k; }
}
static void put1(Buf *b, int c) { const uint8_t u = (uint8_t)c; put(b, &u, 1); }
static int give(VM *vm, Buf *b, SpValue *ret) {
    const int bad = b->bad;
    if (!bad) *ret = typed_u8_from(vm, b->d ? b->d : (const uint8_t *)"", b->n);
    free(b->d);
    return bad ? vm_set_error(vm, E_MEMORY, "out of memory") : 0;
}

/* ---- digests ---- */
static const uint64_t k512[80] = {
    UINT64_C(0x428a2f98d728ae22), UINT64_C(0x7137449123ef65cd), UINT64_C(0xb5c0fbcfec4d3b2f), UINT64_C(0xe9b5dba58189dbbc), UINT64_C(0x3956c25bf348b538),
    UINT64_C(0x59f111f1b605d019), UINT64_C(0x923f82a4af194f9b), UINT64_C(0xab1c5ed5da6d8118), UINT64_C(0xd807aa98a3030242), UINT64_C(0x12835b0145706fbe),
    UINT64_C(0x243185be4ee4b28c), UINT64_C(0x550c7dc3d5ffb4e2), UINT64_C(0x72be5d74f27b896f), UINT64_C(0x80deb1fe3b1696b1), UINT64_C(0x9bdc06a725c71235),
    UINT64_C(0xc19bf174cf692694), UINT64_C(0xe49b69c19ef14ad2), UINT64_C(0xefbe4786384f25e3), UINT64_C(0x0fc19dc68b8cd5b5), UINT64_C(0x240ca1cc77ac9c65),
    UINT64_C(0x2de92c6f592b0275), UINT64_C(0x4a7484aa6ea6e483), UINT64_C(0x5cb0a9dcbd41fbd4), UINT64_C(0x76f988da831153b5), UINT64_C(0x983e5152ee66dfab),
    UINT64_C(0xa831c66d2db43210), UINT64_C(0xb00327c898fb213f), UINT64_C(0xbf597fc7beef0ee4), UINT64_C(0xc6e00bf33da88fc2), UINT64_C(0xd5a79147930aa725),
    UINT64_C(0x06ca6351e003826f), UINT64_C(0x142929670a0e6e70), UINT64_C(0x27b70a8546d22ffc), UINT64_C(0x2e1b21385c26c926), UINT64_C(0x4d2c6dfc5ac42aed),
    UINT64_C(0x53380d139d95b3df), UINT64_C(0x650a73548baf63de), UINT64_C(0x766a0abb3c77b2a8), UINT64_C(0x81c2c92e47edaee6), UINT64_C(0x92722c851482353b),
    UINT64_C(0xa2bfe8a14cf10364), UINT64_C(0xa81a664bbc423001), UINT64_C(0xc24b8b70d0f89791), UINT64_C(0xc76c51a30654be30), UINT64_C(0xd192e819d6ef5218),
    UINT64_C(0xd69906245565a910), UINT64_C(0xf40e35855771202a), UINT64_C(0x106aa07032bbd1b8), UINT64_C(0x19a4c116b8d2d0c8), UINT64_C(0x1e376c085141ab53),
    UINT64_C(0x2748774cdf8eeb99), UINT64_C(0x34b0bcb5e19b48a8), UINT64_C(0x391c0cb3c5c95a63), UINT64_C(0x4ed8aa4ae3418acb), UINT64_C(0x5b9cca4f7763e373),
    UINT64_C(0x682e6ff3d6b2b8a3), UINT64_C(0x748f82ee5defb2fc), UINT64_C(0x78a5636f43172f60), UINT64_C(0x84c87814a1f0ab72), UINT64_C(0x8cc702081a6439ec),
    UINT64_C(0x90befffa23631e28), UINT64_C(0xa4506cebde82bde9), UINT64_C(0xbef9a3f7b2c67915), UINT64_C(0xc67178f2e372532b), UINT64_C(0xca273eceea26619c),
    UINT64_C(0xd186b8c721c0c207), UINT64_C(0xeada7dd6cde0eb1e), UINT64_C(0xf57d4f7fee6ed178), UINT64_C(0x06f067aa72176fba), UINT64_C(0x0a637dc5a2c898a6),
    UINT64_C(0x113f9804bef90dae), UINT64_C(0x1b710b35131c471b), UINT64_C(0x28db77f523047d84), UINT64_C(0x32caab7b40c72493), UINT64_C(0x3c9ebe0a15c9bebc),
    UINT64_C(0x431d67c49c100d4c), UINT64_C(0x4cc5d4becb3e42b6), UINT64_C(0x597f299cfc657e2a), UINT64_C(0x5fcb6fab3ad6faec), UINT64_C(0x6c44198c4a475817),
};
static const uint64_t h512[8] = {
    UINT64_C(0x6a09e667f3bcc908), UINT64_C(0xbb67ae8584caa73b), UINT64_C(0x3c6ef372fe94f82b), UINT64_C(0xa54ff53a5f1d36f1), UINT64_C(0x510e527fade682d1),
    UINT64_C(0x9b05688c2b3e6c1f), UINT64_C(0x1f83d9abfb41bd6b), UINT64_C(0x5be0cd19137e2179),
};
static const uint64_t h384[8] = {
    UINT64_C(0xcbbb9d5dc1059ed8), UINT64_C(0x629a292a367cd507), UINT64_C(0x9159015a3070dd17), UINT64_C(0x152fecd8f70e5939), UINT64_C(0x67332667ffc00b31),
    UINT64_C(0x8eb44a8768581511), UINT64_C(0xdb0c2e0d64f98fa7), UINT64_C(0x47b5481dbefa4fa4),
};
#define ROL(x, n) ((x) << (n) | (x) >> (32 - (n)))
#define ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))
#define ROR6(x, n) ((x) >> (n) | (x) << (64 - (n)))
/* the message with its padding, block after block; big: the length is stored big-endian, in 16 bytes when the block has 128 */
typedef void (*BlockFn)(void *st, const uint8_t *b);
static void blocks(void *st, BlockFn f, size_t bs, int big, const uint8_t *p, size_t n) {
    uint8_t last[256] = {0};
    size_t i = 0;
    for (; i + bs <= n; i += bs) f(st, p + i);
    const size_t r = n - i, lenb = bs / 8, tot = r + 1 + lenb <= bs ? bs : 2 * bs;
    if (r) memcpy(last, p + i, r);
    last[r] = 0x80;
    for (int k = 0; k < 8; k++) last[big ? tot - 1 - (size_t)k : tot - 8 + (size_t)k] = (uint8_t)(((uint64_t)n * 8) >> (8 * k));
    if (big && bs == 128) last[tot - 9] = (uint8_t)((uint64_t)n >> 61);
    for (i = 0; i < tot; i += bs) f(st, last + i);
}
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]; }
static void md5_block(void *v, const uint8_t *b) {
    static const uint8_t sh[16] = {7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21};
    static uint32_t k[64];
    if (!k[0]) for (int i = 63; i >= 0; i--) k[i] = (uint32_t)(fabs(sin(i + 1.0)) * 4294967296.0);
    uint32_t *s = v, a = s[0], x = s[1], c = s[2], d = s[3];
    for (int i = 0; i < 64; i++) {
        uint32_t f; int g;
        if (i < 16) { f = (x & c) | (~x & d); g = i; }
        else if (i < 32) { f = (d & x) | (~d & c); g = (5 * i + 1) & 15; }
        else if (i < 48) { f = x ^ c ^ d; g = (3 * i + 5) & 15; }
        else { f = c ^ (x | ~d); g = (7 * i) & 15; }
        f += a + k[i] + le32(b + 4 * g);
        a = d; d = c; c = x;
        const int r = sh[(i >> 4) * 4 + (i & 3)];
        x += ROL(f, r);
    }
    s[0] += a; s[1] += x; s[2] += c; s[3] += d;
}
static void sha1_block(void *v, const uint8_t *b) {
    uint32_t *s = v, w[80], a = s[0], x = s[1], c = s[2], d = s[3], e = s[4];
    for (int i = 0; i < 16; i++) w[i] = be32(b + 4 * i);
    for (int i = 16; i < 80; i++) { const uint32_t t = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]; w[i] = ROL(t, 1); }
    for (int i = 0; i < 80; i++) {
        const uint32_t f = i < 20 ? ((x & c) | (~x & d)) + 0x5a827999u : i < 40 ? (x ^ c ^ d) + 0x6ed9eba1u
            : i < 60 ? ((x & c) | (x & d) | (c & d)) + 0x8f1bbcdcu : (x ^ c ^ d) + 0xca62c1d6u;
        const uint32_t t = ROL(a, 5) + f + e + w[i];
        e = d; d = c; c = ROL(x, 30); x = a; a = t;
    }
    s[0] += a; s[1] += x; s[2] += c; s[3] += d; s[4] += e;
}
static void sha2_block(void *v, const uint8_t *b) {
    uint32_t *s = v, w[64], h[8];
    memcpy(h, s, sizeof h);
    for (int i = 0; i < 16; i++) w[i] = be32(b + 4 * i);
    for (int i = 16; i < 64; i++) {
        const uint32_t p = w[i - 15], q = w[i - 2];
        w[i] = w[i - 16] + w[i - 7] + (ROR(p, 7) ^ ROR(p, 18) ^ p >> 3) + (ROR(q, 17) ^ ROR(q, 19) ^ q >> 10);
    }
    for (int i = 0; i < 64; i++) {      /* the constants are the upper halves of SHA-512's */
        const uint32_t t = h[7] + (ROR(h[4], 6) ^ ROR(h[4], 11) ^ ROR(h[4], 25)) + ((h[4] & h[5]) ^ (~h[4] & h[6])) + (uint32_t)(k512[i] >> 32) + w[i];
        const uint32_t u = (ROR(h[0], 2) ^ ROR(h[0], 13) ^ ROR(h[0], 22)) + ((h[0] & h[1]) ^ (h[0] & h[2]) ^ (h[1] & h[2]));
        memmove(h + 1, h, 7 * sizeof h[0]);
        h[4] += t; h[0] = t + u;
    }
    for (int i = 0; i < 8; i++) s[i] += h[i];
}
static void sha5_block(void *v, const uint8_t *b) {
    uint64_t *s = v, w[80], h[8];
    memcpy(h, s, sizeof h);
    for (int i = 0; i < 16; i++) w[i] = (uint64_t)be32(b + 8 * i) << 32 | be32(b + 8 * i + 4);
    for (int i = 16; i < 80; i++) {
        const uint64_t p = w[i - 15], q = w[i - 2];
        w[i] = w[i - 16] + w[i - 7] + (ROR6(p, 1) ^ ROR6(p, 8) ^ p >> 7) + (ROR6(q, 19) ^ ROR6(q, 61) ^ q >> 6);
    }
    for (int i = 0; i < 80; i++) {
        const uint64_t t = h[7] + (ROR6(h[4], 14) ^ ROR6(h[4], 18) ^ ROR6(h[4], 41)) + ((h[4] & h[5]) ^ (~h[4] & h[6])) + k512[i] + w[i];
        const uint64_t u = (ROR6(h[0], 28) ^ ROR6(h[0], 34) ^ ROR6(h[0], 39)) + ((h[0] & h[1]) ^ (h[0] & h[2]) ^ (h[1] & h[2]));
        memmove(h + 1, h, 7 * sizeof h[0]);
        h[4] += t; h[0] = t + u;
    }
    for (int i = 0; i < 8; i++) s[i] += h[i];
}
/* hash(name, bytes) -> the digest's bytes, or nil when there is no such function */
static int d_hash(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Bytes b;
    uint8_t out[64];
    size_t n = 0;
    if (argv[0].type != T_STRING) return vm_set_error(vm, E_TYPE, "expected a string, not %s", type_name(argv[0]));
    if (bytes_of(vm, argv[1], &b)) return 1;
    const char *f = AS_STR(argv[0])->dp;
    if (!strcmp(f, "md5")) {
        uint32_t s[4] = {0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u};
        blocks(s, md5_block, 64, 0, b.p, b.n);
        for (n = 0; n < 16; n++) out[n] = (uint8_t)(s[n / 4] >> (8 * (n & 3)));
    } else if (!strcmp(f, "sha1")) {
        uint32_t s[5] = {0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u};
        blocks(s, sha1_block, 64, 1, b.p, b.n);
        for (n = 0; n < 20; n++) out[n] = (uint8_t)(s[n / 4] >> (24 - 8 * (n & 3)));
    } else if (!strcmp(f, "sha224") || !strcmp(f, "sha256")) {
        const int full = f[3] == '2' && f[4] == '5';
        uint32_t s[8];
        for (int i = 0; i < 8; i++) s[i] = full ? (uint32_t)(h512[i] >> 32) : (uint32_t)h384[i];
        blocks(s, sha2_block, 64, 1, b.p, b.n);
        for (n = 0; n < (full ? 32U : 28U); n++) out[n] = (uint8_t)(s[n / 4] >> (24 - 8 * (n & 3)));
    } else if (!strcmp(f, "sha384") || !strcmp(f, "sha512")) {
        const int full = f[3] == '5';
        uint64_t s[8];
        memcpy(s, full ? h512 : h384, sizeof s);
        blocks(s, sha5_block, 128, 1, b.p, b.n);
        for (n = 0; n < (full ? 64U : 48U); n++) out[n] = (uint8_t)(s[n / 8] >> (56 - 8 * (n & 7)));
    } else return 0;
    *ret = typed_u8_from(vm, out, n);
    return 0;
}

/* ---- text encodings, with the behaviour LÖVE's own have on odd input ---- */
/* encode(hex?, bytes, line length) */
static int d_encode(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Bytes b;
    Buf o = {0};
    if (bytes_of(vm, argv[1], &b)) return 1;
    if (sp_truthy(argv[0])) {
        uint8_t *q = room(&o, b.n * 2);
        for (size_t i = 0; q && i < b.n; i++) { q[2 * i] = (uint8_t)"0123456789abcdef"[b.p[i] >> 4]; q[2 * i + 1] = (uint8_t)"0123456789abcdef"[b.p[i] & 15]; }
        if (q) o.n = b.n * 2;
        return give(vm, &o, ret);
    }
    static const char d[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const int64_t want = argv[2].type == T_INT ? argv[2].as.i : 0;
    const size_t line = want <= 0 ? SIZE_MAX : (size_t)want, quads = (b.n + 2) / 3 * 4, all = quads + quads / line;
    size_t groups = 0;
    for (size_t i = 0; i < b.n;) {
        const size_t k = b.n - i < 3 ? b.n - i : 3;
        const uint32_t v = (uint32_t)b.p[i] << 16 | (k > 1 ? (uint32_t)b.p[i + 1] << 8 : 0) | (k > 2 ? b.p[i + 2] : 0);
        const uint8_t q[4] = {(uint8_t)d[v >> 18], (uint8_t)d[v >> 12 & 63], (uint8_t)(k > 1 ? d[v >> 6 & 63] : '='), (uint8_t)(k > 2 ? d[v & 63] : '=')};
        put(&o, q, all - o.n < 4 ? all - o.n : 4);
        i += k;
        groups++;
        if (groups >= line / 4 || i >= b.n) { if (o.n < all) put1(&o, '\n'); groups = 0; }
    }
    return give(vm, &o, ret);
}
static int nib(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 0; }
static int d_decode(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Bytes b;
    Buf o = {0};
    if (bytes_of(vm, argv[1], &b)) return 1;
    if (sp_truthy(argv[0])) {
        if (b.n >= 2 && b.p[0] == '0' && (b.p[1] == 'x' || b.p[1] == 'X')) { b.p += 2; b.n -= 2; }
        for (size_t i = 0; i < b.n; i += 2) put1(&o, nib(b.p[i]) << 4 | (i + 1 < b.n ? nib(b.p[i + 1]) : 0));
        return give(vm, &o, ret);
    }
    uint32_t v = 0;
    int k = 0;
    for (size_t i = 0; i < b.n; i++) {
        const int c = b.p[i];
        const int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (d < 0) continue;
        v = v << 6 | (uint32_t)d;
        if (++k == 4) { put1(&o, (int)(v >> 16)); put1(&o, (int)(v >> 8)); put1(&o, (int)v); k = 0; v = 0; }
    }
    if (k == 2) put1(&o, (int)(v >> 4));
    else if (k == 3) { put1(&o, (int)(v >> 10)); put1(&o, (int)(v >> 2)); }
    return give(vm, &o, ret);
}

/* ---- LZ4 blocks behind their length in 4 bytes, as love.data stores them ---- */
static void lz_len(Buf *o, size_t n) { while (n >= 255) { put1(o, 255); n -= 255; } put1(o, (int)n); }
static int d_lz4(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Bytes b;
    Buf o = {0};
    if (bytes_of(vm, argv[0], &b)) return 1;
    if (b.n > 0x7E000000u) return vm_set_error(vm, E_VALUE, "Data is too large for LZ4 compressor.");
    const uint8_t *s = b.p;
    const int tries = argv[1].type == T_INT && argv[1].as.i > 8 ? 256 : 8;      /* how many earlier places are compared */
    int32_t *head = malloc(65536 * sizeof *head), *prev = malloc(65536 * sizeof *prev);
    if (!head || !prev) { free(head); free(prev); return vm_set_error(vm, E_MEMORY, "out of memory"); }
    memset(head, 0xff, 65536 * sizeof *head);
    const uint8_t h[4] = {(uint8_t)b.n, (uint8_t)(b.n >> 8), (uint8_t)(b.n >> 16), (uint8_t)(b.n >> 24)};
    put(&o, h, 4);
    size_t at = 0, lit = 0;
    const size_t stop = b.n < 13 ? 0 : b.n - 12;      /* the last match starts at least 12 bytes before the end, the last 5 bytes are literals */
#define LZ_HASH(p) ((le32(p) * 2654435761u) >> 16)
#define LZ_NOTE(i) do { const uint32_t hh = LZ_HASH(s + (i)); prev[(i) & 65535] = head[hh]; head[hh] = (int32_t)(i); } while (0)
    while (at < stop) {
        size_t best = 0, from = 0;
        int32_t c = head[LZ_HASH(s + at)];
        for (int t = tries; t > 0 && c >= 0 && at - (size_t)c <= 65535; t--) {
            size_t k = 0;
            const size_t lim = b.n - 5 - at;
            while (k < lim && s[(size_t)c + k] == s[at + k]) k++;
            if (k > best) { best = k; from = (size_t)c; }
            const int32_t e = prev[c & 65535];
            if (e >= c) break;
            c = e;
        }
        LZ_NOTE(at);
        if (best < 4) { at++; continue; }
        const size_t nl = at - lit, ml = best - 4;
        put1(&o, (int)((nl < 15 ? nl : 15) << 4 | (ml < 15 ? ml : 15)));
        if (nl >= 15) lz_len(&o, nl - 15);
        put(&o, s + lit, nl);
        put1(&o, (int)((at - from) & 255)); put1(&o, (int)((at - from) >> 8));
        if (ml >= 15) lz_len(&o, ml - 15);
        for (size_t k = 1; k < best && at + k < stop; k++) LZ_NOTE(at + k);
        at += best;
        lit = at;
    }
    const size_t nl = b.n - lit;
    put1(&o, (int)((nl < 15 ? nl : 15) << 4));
    if (nl >= 15) lz_len(&o, nl - 15);
    put(&o, s + lit, nl);
    free(head); free(prev);
    return give(vm, &o, ret);
}
static int d_unlz4(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Bytes b;
    if (bytes_of(vm, argv[0], &b)) return 1;
    if (b.n < 4) return vm_set_error(vm, E_VALUE, "Invalid LZ4-compressed data size.");
    const size_t want = le32(b.p);
    const uint8_t *p = b.p + 4, *e = b.p + b.n;
    size_t n = 0;
    if (want / 255 > b.n) return vm_set_error(vm, E_VALUE, "Could not decompress LZ4-compressed data.");      /* more than any input of this length gives */
    uint8_t *o = malloc(want ? want : 1);
    if (!o) return vm_set_error(vm, E_MEMORY, "Out of memory.");
    while (p < e) {
        const int t = *p++;
        size_t k = (size_t)t >> 4;
        if (k == 15) { int c; do { if (p >= e) goto bad; c = *p++; k += (size_t)c; } while (c == 255); }
        if (k > (size_t)(e - p) || k > want - n) goto bad;
        if (k) memcpy(o + n, p, k);
        n += k; p += k;
        if (p == e) break;
        if (e - p < 2) goto bad;
        const size_t d = (size_t)p[0] | (size_t)p[1] << 8;
        p += 2;
        k = (size_t)t & 15;
        if (k == 15) { int c; do { if (p >= e) goto bad; c = *p++; k += (size_t)c; } while (c == 255); }
        k += 4;
        if (d == 0 || d > n || k > want - n) goto bad;
        for (size_t i = 0; i < k; i++, n++) o[n] = o[n - d];
    }
    *ret = typed_u8_from(vm, o, n);
    free(o);
    return 0;
bad:
    free(o);
    return vm_set_error(vm, E_VALUE, "Could not decompress LZ4-compressed data.");
}

/* ---- string.pack, string.unpack and string.packsize of Lua 5.3 ---- */
enum { K_INT, K_UINT, K_FLOAT, K_CHAR, K_STR, K_ZSTR, K_PAD, K_ALIGN, K_NOP };
typedef struct { VM *vm; const char *f; int little, maxalign, err; } Fmt;
static int digits(Fmt *h, int df) {
    if (!(*h->f >= '0' && *h->f <= '9')) return df;
    int a = 0;
    do a = a * 10 + (*h->f++ - '0'); while (*h->f >= '0' && *h->f <= '9' && a <= (INT_MAX - 9) / 10);
    return a;
}
static int int_size(Fmt *h, int df) {
    const int n = digits(h, df);
    if (n > 16 || n <= 0) { h->err = vm_set_error(h->vm, E_VALUE, "integral size (%d) out of limits [1,16]", n); return 1; }
    return n;
}
static int option(Fmt *h, int *size) {
    const int c = *h->f++;
    *size = 0;
    switch (c) {
        case 'b': *size = 1; return K_INT;
        case 'B': *size = 1; return K_UINT;
        case 'h': *size = 2; return K_INT;
        case 'H': *size = 2; return K_UINT;
        case 'l': case 'j': *size = 8; return K_INT;
        case 'L': case 'J': case 'T': *size = 8; return K_UINT;
        case 'f': *size = 4; return K_FLOAT;
        case 'd': case 'n': *size = 8; return K_FLOAT;
        case 'i': *size = int_size(h, 4); return K_INT;
        case 'I': *size = int_size(h, 4); return K_UINT;
        case 's': *size = int_size(h, 8); return K_STR;
        case 'c':
            *size = digits(h, -1);
            if (*size == -1) { *size = 0; h->err = vm_set_error(h->vm, E_VALUE, "missing size for format option 'c'"); }
            return K_CHAR;
        case 'z': return K_ZSTR;
        case 'x': *size = 1; return K_PAD;
        case 'X': return K_ALIGN;
        case ' ': break;
        case '<': case '=': h->little = 1; break;
        case '>': h->little = 0; break;
        case '!': h->maxalign = int_size(h, 8); break;
        default: h->err = vm_set_error(h->vm, E_VALUE, "invalid format option '%c'", c);
    }
    return K_NOP;
}
static int details(Fmt *h, size_t total, int *size, int *pad) {
    const int o = option(h, size);
    int al = *size;
    if (o == K_ALIGN && !h->err && (*h->f == 0 || option(h, &al) == K_CHAR || al == 0) && !h->err)
        h->err = vm_set_error(h->vm, E_VALUE, "bad argument #1 to 'pack' (invalid next option for option 'X')");
    *pad = 0;
    if (h->err || al <= 1 || o == K_CHAR) return o;
    if (al > h->maxalign) al = h->maxalign;
    if ((al & (al - 1)) != 0) h->err = vm_set_error(h->vm, E_VALUE, "bad argument #1 to 'pack' (format asks for alignment not power of 2)");
    else *pad = (al - (int)(total & (size_t)(al - 1))) & (al - 1);
    return o;
}
static int fmt_init(VM *vm, Fmt *h, SpValue f) {
    if (f.type != T_STRING) return vm_set_error(vm, E_TYPE, "expected a format string, not %s", type_name(f));
    *h = (Fmt){vm, AS_STR(f)->dp, 1, 1, 0};
    return 0;
}
static void pack_int(Buf *b, uint64_t n, int little, int size, int neg) {
    uint8_t *q = room(b, (size_t)size);
    if (!q) return;
    for (int i = 0; i < size; i++) q[little ? i : size - 1 - i] = (uint8_t)(i < 8 ? n >> (8 * i) : neg ? 255U : 0U);
    b->n += (size_t)size;
}
/* pack(format, values) -> bytes */
static int d_pack(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Fmt h = {0};
    Buf b = {0};
    size_t total = 0;
    int64_t at = 0;
    int rc = 0;
    if (fmt_init(vm, &h, argv[0])) return 1;
    if (argv[1].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "pack needs the values as an array");
    const SArray *a = AS_ARRAY(argv[1]);
    while (*h.f && !rc) {
        int size, pad;
        const int o = details(&h, total, &size, &pad);
        if (h.err) { rc = 1; break; }
        total += (size_t)pad + (size_t)size;
        while (pad-- > 0) put1(&b, 0);
        if (o >= K_PAD) { if (o == K_PAD) put1(&b, 0); continue; }
        const SpValue v = at < a->len ? array_get(a, at) : v_nil();
        const int arg = (int)++at + 2;
        if (o <= K_FLOAT) {
            double d = 0;
            int64_t n = 0;
            if (v.type == T_INT) { n = v.as.i; d = (double)n; }
            else if (v.type == T_FLOAT) { d = v.as.f; n = d >= -9223372036854775808.0 && d < 9223372036854775808.0 ? (int64_t)d : INT64_MIN; }
            else {
                char *e = NULL;
                if (v.type == T_STRING && AS_STR(v)->len) d = strtod(AS_STR(v)->dp, &e);
                if (!e || *e) { rc = vm_set_error(vm, E_TYPE, "bad argument #%d to 'pack' (number expected, got %s)", arg, type_name(v)); break; }
                n = d >= -9223372036854775808.0 && d < 9223372036854775808.0 ? (int64_t)d : INT64_MIN;
            }
            if (o == K_FLOAT) {
                uint64_t u = 0;
                if (size == 4) { const float f = (float)d; uint32_t w; memcpy(&w, &f, 4); u = w; } else memcpy(&u, &d, 8);
                pack_int(&b, u, h.little, size, 0);
                continue;
            }
            if (size < 8) {
                const int64_t lim = (int64_t)1 << (size * 8 - (o == K_INT));
                if (o == K_INT ? !(-lim <= n && n < lim) : (uint64_t)n >= (uint64_t)lim) { rc = vm_set_error(vm, E_VALUE, "bad argument #%d to 'pack' (%s overflow)", arg, o == K_INT ? "integer" : "unsigned"); break; }
            }
            pack_int(&b, (uint64_t)n, h.little, size, o == K_INT && n < 0);
            continue;
        }
        Bytes s;
        char num[40];
        if (v.type == T_INT || v.type == T_FLOAT) {
            s.n = (size_t)(v.type == T_INT ? snprintf(num, sizeof num, "%lld", (long long)v.as.i) : snprintf(num, sizeof num, "%.14g", v.as.f));
            s.p = (const uint8_t *)num;
        } else if (v.type == T_NIL || bytes_of(vm, v, &s)) { rc = vm_set_error(vm, E_TYPE, "bad argument #%d to 'pack' (string expected, got %s)", arg, type_name(v)); break; }
        if (o == K_CHAR) {
            if (s.n > (size_t)size) { rc = vm_set_error(vm, E_VALUE, "bad argument #%d to 'pack' (string longer than given size)", arg); break; }
            put(&b, s.p, s.n);
            for (size_t k = s.n; k < (size_t)size && !b.bad; k++) put1(&b, 0);
        } else if (o == K_STR) {
            if (size < 8 && (uint64_t)s.n >= (uint64_t)1 << (size * 8)) { rc = vm_set_error(vm, E_VALUE, "bad argument #%d to 'pack' (string length does not fit in given size)", arg); break; }
            pack_int(&b, s.n, h.little, size, 0);
            put(&b, s.p, s.n);
            total += s.n;
        } else {
            if (memchr(s.p, 0, s.n)) { rc = vm_set_error(vm, E_VALUE, "bad argument #%d to 'pack' (string contains zeros)", arg); break; }
            put(&b, s.p, s.n);
            put1(&b, 0);
            total += s.n + 1;
        }
    }
    if (rc) { free(b.d); return 1; }
    return give(vm, &b, ret);
}
static int d_packsize(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Fmt h = {0};
    size_t total = 0;
    if (fmt_init(vm, &h, argv[0])) return 1;
    while (*h.f) {
        int size, pad;
        const int o = details(&h, total, &size, &pad);
        if (h.err) return 1;
        if (total > (size_t)INT_MAX - (size_t)size - (size_t)pad) return vm_set_error(vm, E_VALUE, "bad argument #1 to 'getPackedSize' (format result too large)");
        total += (size_t)size + (size_t)pad;
        if (o == K_STR || o == K_ZSTR) return vm_set_error(vm, E_VALUE, "bad argument #1 to 'getPackedSize' (variable-length format)");
    }
    *ret = v_int((int64_t)total);
    return 0;
}
/* unpack(format, bytes, position from 1) -> the values and the position after them */
static int d_unpack(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Fmt h = {0};
    Bytes b;
    if (fmt_init(vm, &h, argv[0]) || bytes_of(vm, argv[1], &b)) return 1;
    int64_t pos = argv[2].type == T_INT ? argv[2].as.i : argv[2].type == T_FLOAT ? (int64_t)argv[2].as.f : 1;
    if (pos < 0) pos = (uint64_t)-pos > b.n ? 0 : (int64_t)b.n + pos + 1;
    size_t at = (size_t)pos - 1;
    if (at > b.n) return vm_set_error(vm, E_VALUE, "bad argument #3 to 'unpack' (initial position out of string)");
    SArray *out = vm_new_array(vm, 0);
    *ret = v_obj(T_ARRAY, out);
    if (vm->sp + 8 > vm->stack_end) return vm_set_error(vm, E_RUNTIME, "stack overflow");
    *vm->sp++ = *ret;
    int rc = 0;
    while (*h.f && !rc) {
        int size, pad;
        const int o = details(&h, at, &size, &pad);
        if (h.err) { rc = 1; break; }
        if (at > b.n || (size_t)pad + (size_t)size > b.n - at) { rc = vm_set_error(vm, E_VALUE, "bad argument #2 to 'unpack' (data string too short)"); break; }
        at += (size_t)pad;
        const uint8_t *p = b.p + at;
        at += (size_t)size;
        if (o >= K_PAD) continue;
        SpValue v = v_nil();
        if (o <= K_FLOAT || o == K_STR) {
            uint64_t u = 0;
            for (int i = (size <= 8 ? size : 8) - 1; i >= 0; i--) u = u << 8 | p[h.little ? i : size - 1 - i];
            if (o == K_FLOAT) {
                if (size == 4) { const uint32_t w = (uint32_t)u; float f; memcpy(&f, &w, 4); v = v_float(f); } else { double d; memcpy(&d, &u, 8); v = v_float(d); }
            } else {
                if (size < 8 && o == K_INT) { const uint64_t m = (uint64_t)1 << (size * 8 - 1); u = (u ^ m) - m; }
                for (int i = 8; i < size; i++) if (p[h.little ? i : size - 1 - i] != (o == K_INT && (int64_t)u < 0 ? 255 : 0)) rc = 1;
                if (rc) { rc = vm_set_error(vm, E_VALUE, "%d-byte integer does not fit into Lua Integer", size); break; }
                if (o == K_STR) {
                    if (u > b.n - at) { rc = vm_set_error(vm, E_VALUE, "bad argument #2 to 'unpack' (data string too short)"); break; }
                    v = v_obj(T_STRING, vm_new_string(vm, (const char *)b.p + at, (size_t)u));
                    at += (size_t)u;
                } else {
                    const int64_t n = (int64_t)u;
                    v = vm->lua && (n > INT64_C(9007199254740992) || n < -INT64_C(9007199254740992)) ? v_float((double)n) : v_int(n);
                }
            }
        } else if (o == K_CHAR) v = v_obj(T_STRING, vm_new_string(vm, (const char *)p, (size_t)size));
        else {
            const uint8_t *z = at < b.n ? memchr(b.p + at, 0, b.n - at) : NULL;
            const size_t k = z ? (size_t)(z - b.p) - at : b.n - at;      /* (an unterminated string ends where the data does) */
            v = v_obj(T_STRING, vm_new_string(vm, (const char *)b.p + at, k));
            at += k + 1;
        }
        rc = array_push(vm, out, v);
    }
    if (!rc) rc = array_push(vm, out, v_int((int64_t)at + 1));
    vm->sp--;
    return rc;
}

/* bytes(string or bytes) -> a new typed.u8;  text(bytes[, start, end]) -> a string of exactly these bytes */
static int d_bytes(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Bytes b;
    if (bytes_of(vm, argv[0], &b)) return 1;
    *ret = typed_u8_new_nz(vm, b.n);
    if (ret->type != T_NATIVE) return vm_set_error(vm, E_MEMORY, "out of memory");
    if (b.n) memcpy(typed_u8_data(*ret), b.p, b.n);
    return 0;
}
static int d_text(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    Bytes b;
    if (bytes_of(vm, argv[0], &b)) return 1;
    const int64_t s = argc > 1 && argv[1].type == T_INT ? argv[1].as.i : 0, e = argc > 2 && argv[2].type == T_INT ? argv[2].as.i : (int64_t)b.n;
    if (s < 0 || e < s || (uint64_t)e > b.n) return vm_set_error(vm, E_INDEX, "range out of bounds");
    *ret = v_obj(T_STRING, vm_new_string(vm, (const char *)b.p + s, (size_t)(e - s)));
    return 0;
}

/* concat([bytes, ...]) */
static int d_concat(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Buf o = {0};
    Bytes b;
    if (argv[0].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "expected an array, not %s", type_name(argv[0]));
    for (int64_t i = 0; i < AS_ARRAY(argv[0])->len; i++) {
        if (bytes_of(vm, array_get(AS_ARRAY(argv[0]), i), &b)) { free(o.d); return 1; }
        put(&o, b.p, b.n);
    }
    return give(vm, &o, ret);
}

const NativeDesc lib_ldata_fns[] = {
    {"concat", 1, 1, d_concat},
    {"bytes", 1, 1, d_bytes}, {"text", 1, 3, d_text}, {"hash", 2, 2, d_hash}, {"encode", 3, 3, d_encode}, {"decode", 2, 2, d_decode}, {"lz4", 2, 2, d_lz4},
    {"unlz4", 1, 1, d_unlz4}, {"pack", 2, 2, d_pack}, {"packsize", 1, 1, d_packsize}, {"unpack", 3, 3, d_unpack}, {NULL, 0, 0, NULL}};
