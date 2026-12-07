/* SHA-3 / SHAKE and ML-KEM-768 (FIPS 203). Secret-dependent work is branch-free; the only data-dependent loop is the rejection sampling of the public matrix. */
#include "sslcore.h"
#include <string.h>

static void wipe_(void *p, size_t n) { volatile uint8_t *v = p; while (n--) *v++ = 0; }
#define ssl_wipe wipe_

/* ---------- Keccak ---------- */
static const uint64_t RC[24] = {
    0x0000000000000001ULL, 0x0000000000008082ULL, 0x800000000000808aULL, 0x8000000080008000ULL, 0x000000000000808bULL, 0x0000000080000001ULL,
    0x8000000080008081ULL, 0x8000000000008009ULL, 0x000000000000008aULL, 0x0000000000000088ULL, 0x0000000080008009ULL, 0x000000008000000aULL,
    0x000000008000808bULL, 0x800000000000008bULL, 0x8000000000008089ULL, 0x8000000000008003ULL, 0x8000000000008002ULL, 0x8000000000000080ULL,
    0x000000000000800aULL, 0x800000008000000aULL, 0x8000000080008081ULL, 0x8000000000008080ULL, 0x0000000080000001ULL, 0x8000000080008008ULL};
static const int ROT[24] = {1, 3, 6, 10, 15, 21, 28, 36, 45, 55, 2, 14, 27, 41, 56, 8, 25, 43, 62, 18, 39, 61, 20, 44};
static const int PI[24] = {10, 7, 11, 17, 18, 3, 5, 16, 8, 21, 24, 4, 15, 23, 19, 13, 12, 2, 20, 14, 22, 9, 6, 1};
#define ROL64(x, n) (((x) << (n)) | ((x) >> (64 - (n))))

static void keccakf(uint64_t s[25]) {
    for (int r = 0; r < 24; r++) {
        uint64_t bc[5], t;
        _Pragma("GCC unroll 5") for (int i = 0; i < 5; i++) bc[i] = s[i] ^ s[i + 5] ^ s[i + 10] ^ s[i + 15] ^ s[i + 20];
        _Pragma("GCC unroll 5") for (int i = 0; i < 5; i++) {
            t = bc[(i + 4) % 5] ^ ROL64(bc[(i + 1) % 5], 1);
            _Pragma("GCC unroll 5") for (int j = 0; j < 25; j += 5) s[j + i] ^= t;
        }
        t = s[1];
        _Pragma("GCC unroll 24") for (int i = 0; i < 24; i++) {
            int j = PI[i];
            uint64_t b = s[j];
            s[j] = ROL64(t, ROT[i]);
            t = b;
        }
        _Pragma("GCC unroll 5") for (int j = 0; j < 25; j += 5) {
            _Pragma("GCC unroll 5") for (int i = 0; i < 5; i++) bc[i] = s[j + i];
            _Pragma("GCC unroll 5") for (int i = 0; i < 5; i++) s[j + i] ^= (~bc[(i + 1) % 5]) & bc[(i + 2) % 5];
        }
        s[0] ^= RC[r];
    }
}

typedef struct { uint64_t s[25]; size_t rate, pos; int squeezing; } sha3_ctx;
static void sha3_init(sha3_ctx *c, size_t rate) { memset(c, 0, sizeof *c); c->rate = rate; }
static void xor_byte(sha3_ctx *c, size_t i, uint8_t b) { c->s[i >> 3] ^= (uint64_t)b << (8 * (i & 7)); }
static void sha3_absorb(sha3_ctx *c, const uint8_t *in, size_t n) {
    for (size_t i = 0; i < n; i++) {
        xor_byte(c, c->pos++, in[i]);
        if (c->pos == c->rate) { keccakf(c->s); c->pos = 0; }
    }
}
static void sha3_finish(sha3_ctx *c, uint8_t pad) {
    xor_byte(c, c->pos, pad);
    xor_byte(c, c->rate - 1, 0x80);
    keccakf(c->s);
    c->pos = 0;
    c->squeezing = 1;
}
static void sha3_squeeze(sha3_ctx *c, uint8_t *out, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (c->pos == c->rate) { keccakf(c->s); c->pos = 0; }
        out[i] = (uint8_t)(c->s[c->pos >> 3] >> (8 * (c->pos & 7)));
        c->pos++;
    }
}
static void sha3(size_t rate, uint8_t pad, uint8_t *out, size_t outn, const uint8_t *a, size_t an, const uint8_t *b, size_t bn) {
    sha3_ctx c;
    sha3_init(&c, rate);
    sha3_absorb(&c, a, an);
    if (bn) sha3_absorb(&c, b, bn);
    sha3_finish(&c, pad);
    sha3_squeeze(&c, out, outn);
    ssl_wipe(&c, sizeof c);
}
void ssl_sha3_256(uint8_t out[32], const uint8_t *in, size_t n) { sha3(136, 0x06, out, 32, in, n, NULL, 0); }
void ssl_sha3_512(uint8_t out[64], const uint8_t *in, size_t n) { sha3(72, 0x06, out, 64, in, n, NULL, 0); }
void ssl_shake128(uint8_t *out, size_t outn, const uint8_t *in, size_t n) { sha3(168, 0x1f, out, outn, in, n, NULL, 0); }
void ssl_shake256(uint8_t *out, size_t outn, const uint8_t *in, size_t n) { sha3(136, 0x1f, out, outn, in, n, NULL, 0); }

/* ---------- ML-KEM-768 ---------- */
#define Q 3329
#define K 3
#define N 256
#define EK_LEN 1184
#define DKPKE_LEN 1152
#define CT_LEN 1088
typedef struct { int16_t c[N]; } poly;

static int16_t ZETA[128], GAMMA[128];
static int tables_ready;
static int brv7(int x) { int r = 0; for (int i = 0; i < 7; i++) r |= ((x >> i) & 1) << (6 - i); return r; }
static void tables(void) {
    if (tables_ready) return;
    int pw[256];
    pw[0] = 1;
    for (int i = 1; i < 256; i++) pw[i] = pw[i - 1] * 17 % Q;
    for (int i = 0; i < 128; i++) { ZETA[i] = (int16_t)pw[brv7(i)]; GAMMA[i] = (int16_t)pw[2 * brv7(i) + 1]; }
    tables_ready = 1;
}
static inline int16_t red(int32_t x) { return (int16_t)(x % Q); }          /* x >= 0 */
static inline int16_t modq(int32_t x) { return (int16_t)(((x % Q) + Q) % Q); }

static void ntt(poly *f) {
    int k = 1;
    for (int len = 128; len >= 2; len >>= 1)
        for (int start = 0; start < N; start += 2 * len) {
            int32_t z = ZETA[k++];
            for (int j = start; j < start + len; j++) {
                int16_t t = red(z * f->c[j + len]);
                f->c[j + len] = modq(f->c[j] - t);
                f->c[j] = red(f->c[j] + t);
            }
        }
}
static void intt(poly *f) {
    int k = 127;
    for (int len = 2; len <= 128; len <<= 1)
        for (int start = 0; start < N; start += 2 * len) {
            int32_t z = ZETA[k--];
            for (int j = start; j < start + len; j++) {
                int16_t t = f->c[j];
                f->c[j] = red(t + f->c[j + len]);
                f->c[j + len] = red(z * modq(f->c[j + len] - t));
            }
        }
    for (int i = 0; i < N; i++) f->c[i] = red(f->c[i] * 3303);
}
/* h += a * b (NTT domain) */
static void mul_acc(poly *h, const poly *a, const poly *b) {
    for (int i = 0; i < 128; i++) {
        int32_t a0 = a->c[2 * i], a1 = a->c[2 * i + 1], b0 = b->c[2 * i], b1 = b->c[2 * i + 1];
        int32_t c0 = a0 * b0 + red(a1 * b1) * GAMMA[i];
        int32_t c1 = a0 * b1 + a1 * b0;
        h->c[2 * i] = red(h->c[2 * i] + red(c0));
        h->c[2 * i + 1] = red(h->c[2 * i + 1] + red(c1));
    }
}
static void padd(poly *r, const poly *a) { for (int i = 0; i < N; i++) r->c[i] = red(r->c[i] + a->c[i]); }

/* the matrix entry A[i][j] from rho (FIPS 203 algorithm 7) */
static void sample_ntt(poly *p, const uint8_t rho[32], uint8_t j, uint8_t i) {
    sha3_ctx c;
    uint8_t seed[34];
    memcpy(seed, rho, 32);
    seed[32] = j; seed[33] = i;
    sha3_init(&c, 168);
    sha3_absorb(&c, seed, 34);
    sha3_finish(&c, 0x1f);
    int n = 0;
    while (n < N) {
        uint8_t b[3];
        sha3_squeeze(&c, b, 3);
        int d1 = b[0] | ((b[1] & 15) << 8), d2 = (b[1] >> 4) | (b[2] << 4);
        if (d1 < Q) p->c[n++] = (int16_t)d1;
        if (d2 < Q && n < N) p->c[n++] = (int16_t)d2;
    }
}
/* CBD with eta = 2 of SHAKE256(s || b) */
static void cbd_prf(poly *p, const uint8_t s[32], uint8_t b) {
    uint8_t in[33], buf[128];
    memcpy(in, s, 32);
    in[32] = b;
    ssl_shake256(buf, 128, in, 33);
    for (int i = 0; i < N / 2; i++) {
        uint8_t byte = buf[i];
        for (int h = 0; h < 2; h++) {
            int nib = (byte >> (4 * h)) & 15;
            int x = (nib & 1) + ((nib >> 1) & 1), y = ((nib >> 2) & 1) + ((nib >> 3) & 1);
            p->c[2 * i + h] = modq(x - y);
        }
    }
    ssl_wipe(buf, sizeof buf);
}
static void enc12(uint8_t *out, const poly *p) {
    for (int i = 0; i < N / 2; i++) {
        uint32_t a = (uint32_t)p->c[2 * i], b = (uint32_t)p->c[2 * i + 1];
        out[3 * i] = (uint8_t)a;
        out[3 * i + 1] = (uint8_t)((a >> 8) | (b << 4));
        out[3 * i + 2] = (uint8_t)(b >> 4);
    }
}
static int dec12(poly *p, const uint8_t *in) {                  /* returns 0 when every coefficient is below q */
    int bad = 0;
    for (int i = 0; i < N / 2; i++) {
        int a = in[3 * i] | ((in[3 * i + 1] & 15) << 8), b = (in[3 * i + 1] >> 4) | (in[3 * i + 2] << 4);
        bad |= (a >= Q) | (b >= Q);
        p->c[2 * i] = (int16_t)(a % Q);
        p->c[2 * i + 1] = (int16_t)(b % Q);
    }
    return bad;
}
static uint32_t compress(int x, int d) {                         /* round(x * 2^d / q) mod 2^d */
    uint32_t t = ((uint32_t)x << d) + 1664;
    return (t / Q) & ((1u << d) - 1);                             /* a constant divisor: compilers emit a multiplication */
}
static int decompress(uint32_t y, int d) { return (int)(((uint32_t)y * Q + (1u << (d - 1))) >> d); }
static void pack_bits(uint8_t *out, const poly *p, int d) {
    memset(out, 0, (size_t)(32 * d));
    for (int i = 0; i < N; i++) {
        uint32_t v = compress(p->c[i], d);
        for (int b = 0; b < d; b++) out[(i * d + b) >> 3] |= (uint8_t)(((v >> b) & 1) << ((i * d + b) & 7));
    }
}
static void unpack_bits(poly *p, const uint8_t *in, int d) {
    for (int i = 0; i < N; i++) {
        uint32_t v = 0;
        for (int b = 0; b < d; b++) v |= (uint32_t)((in[(i * d + b) >> 3] >> ((i * d + b) & 7)) & 1) << b;
        p->c[i] = (int16_t)decompress(v, d);
    }
}

static void kpke_encrypt(uint8_t ct[CT_LEN], const uint8_t ek[EK_LEN], const uint8_t m[32], const uint8_t r[32]) {
    poly that[K], y[K], u[K], e1, e2, v, mu, a;
    const uint8_t *rho = ek + 384 * K;
    uint8_t nn = 0;
    for (int i = 0; i < K; i++) dec12(&that[i], ek + 384 * i);
    for (int i = 0; i < K; i++) { cbd_prf(&y[i], r, nn++); ntt(&y[i]); }
    for (int i = 0; i < K; i++) {
        memset(&u[i], 0, sizeof u[i]);
        for (int j = 0; j < K; j++) { sample_ntt(&a, rho, (uint8_t)i, (uint8_t)j); mul_acc(&u[i], &a, &y[j]); }   /* A^T: entry (j,i) = sample(rho, i, j) */
        intt(&u[i]);
        cbd_prf(&e1, r, nn++);
        padd(&u[i], &e1);
    }
    cbd_prf(&e2, r, nn++);
    memset(&v, 0, sizeof v);
    for (int j = 0; j < K; j++) mul_acc(&v, &that[j], &y[j]);
    intt(&v);
    padd(&v, &e2);
    for (int i = 0; i < N; i++) mu.c[i] = (int16_t)(((m[i >> 3] >> (i & 7)) & 1) * 1665);
    padd(&v, &mu);
    for (int i = 0; i < K; i++) pack_bits(ct + 320 * i, &u[i], 10);
    pack_bits(ct + 320 * K, &v, 4);
    ssl_wipe(y, sizeof y); ssl_wipe(&mu, sizeof mu);
}
static void kpke_decrypt(uint8_t m[32], const uint8_t ct[CT_LEN], const uint8_t dk[DKPKE_LEN]) {
    poly u, s, w, v;
    memset(&w, 0, sizeof w);
    for (int i = 0; i < K; i++) {
        unpack_bits(&u, ct + 320 * i, 10);
        ntt(&u);
        dec12(&s, dk + 384 * i);
        mul_acc(&w, &s, &u);
    }
    intt(&w);
    unpack_bits(&v, ct + 320 * K, 4);
    memset(m, 0, 32);
    for (int i = 0; i < N; i++) {
        int d = modq(v.c[i] - w.c[i]);
        m[i >> 3] |= (uint8_t)(compress(d, 1) << (i & 7));
    }
    ssl_wipe(&s, sizeof s); ssl_wipe(&w, sizeof w);
}

void ssl_mlkem768_keygen(uint8_t ek[EK_LEN], uint8_t dk[2400], const uint8_t coins[64]) {
    tables();
    uint8_t in[33], g[64];
    memcpy(in, coins, 32);
    in[32] = K;
    ssl_sha3_512(g, in, 33);
    const uint8_t *rho = g, *sigma = g + 32;
    poly s[K], t, e, a;
    uint8_t nn = 0;
    for (int i = 0; i < K; i++) { cbd_prf(&s[i], sigma, nn++); ntt(&s[i]); }
    for (int i = 0; i < K; i++) {
        memset(&t, 0, sizeof t);
        for (int j = 0; j < K; j++) { sample_ntt(&a, rho, (uint8_t)j, (uint8_t)i); mul_acc(&t, &a, &s[j]); }
        cbd_prf(&e, sigma, nn++);
        ntt(&e);
        padd(&t, &e);
        enc12(ek + 384 * i, &t);
    }
    memcpy(ek + 384 * K, rho, 32);
    for (int i = 0; i < K; i++) enc12(dk + 384 * i, &s[i]);
    memcpy(dk + DKPKE_LEN, ek, EK_LEN);
    ssl_sha3_256(dk + DKPKE_LEN + EK_LEN, ek, EK_LEN);
    memcpy(dk + DKPKE_LEN + EK_LEN + 32, coins + 32, 32);
    ssl_wipe(s, sizeof s); ssl_wipe(g, sizeof g); ssl_wipe(&e, sizeof e);
}

int ssl_mlkem768_encaps(uint8_t ct[CT_LEN], uint8_t ss[32], const uint8_t ek[EK_LEN], const uint8_t m[32]) {
    tables();
    poly p;
    int bad = 0;
    for (int i = 0; i < K; i++) bad |= dec12(&p, ek + 384 * i);
    if (bad) return -1;
    uint8_t in[64], g[64];
    memcpy(in, m, 32);
    ssl_sha3_256(in + 32, ek, EK_LEN);
    ssl_sha3_512(g, in, 64);
    memcpy(ss, g, 32);
    kpke_encrypt(ct, ek, m, g + 32);
    ssl_wipe(g, sizeof g); ssl_wipe(in, sizeof in);
    return 0;
}

void ssl_mlkem768_decaps(uint8_t ss[32], const uint8_t ct[CT_LEN], const uint8_t dk[2400]) {
    tables();
    const uint8_t *ek = dk + DKPKE_LEN, *h = dk + DKPKE_LEN + EK_LEN, *z = h + 32;
    uint8_t m[32], in[64], g[64], ct2[CT_LEN], rej[32];
    kpke_decrypt(m, ct, dk);
    memcpy(in, m, 32);
    memcpy(in + 32, h, 32);
    ssl_sha3_512(g, in, 64);
    kpke_encrypt(ct2, ek, m, g + 32);
    uint8_t zc[32 + CT_LEN];
    memcpy(zc, z, 32);
    memcpy(zc + 32, ct, CT_LEN);
    ssl_shake256(rej, 32, zc, sizeof zc);
    uint8_t diff = 0;
    for (int i = 0; i < CT_LEN; i++) diff |= ct2[i] ^ ct[i];
    uint8_t mask = (uint8_t)(-(int)((((unsigned)diff) + 255) >> 8));       /* 0xff when the ciphertexts differ */
    for (int i = 0; i < 32; i++) ss[i] = (uint8_t)((g[i] & ~mask) | (rej[i] & mask));
    ssl_wipe(m, sizeof m); ssl_wipe(g, sizeof g); ssl_wipe(in, sizeof in);
}
