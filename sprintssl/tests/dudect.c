/* dudect-style timing leak test (Reparaz, Balasch, Verbauwhede 2017): two input classes are measured in random interleaving with rdtsc, the samples are cropped
 * at a few percentiles and compared with Welch's t-test; |t| above ~10 (4.5 is the dudect threshold, but VMs are noisy) means the time depends on the class.
 *   cc -O2 -Isprintssl/c sprintssl/tests/dudect.c sprintssl/c/{bn,curve25519,hash,legacy,aead,accel,mlkem,random}.c -lm -o dudect && ./dudect [measurements] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <x86intrin.h>
#include "sslcore.h"

typedef struct { double n, m, m2; } welch;
static void w_push(welch *w, double x) { w->n++; double d = x - w->m; w->m += d / w->n; w->m2 += d * (x - w->m); }
static double w_t(const welch *a, const welch *b) {
    if (a->n < 2 || b->n < 2) return 0;
    double va = a->m2 / (a->n - 1), vb = b->m2 / (b->n - 1);
    double s = sqrt(va / a->n + vb / b->n);
    return s > 0 ? (a->m - b->m) / s : 0;
}
static uint64_t rs = 88172645463325252ULL;
static uint32_t rnd32(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 16); }
static void rbytes(uint8_t *p, size_t n) { for (size_t i = 0; i < n; i++) p[i] = (uint8_t)rnd32(); }

/* a test supplies prepare(class) (set up inputs for that class, outside the timed region) and run() (the timed call) */
typedef struct { const char *name; void (*prepare)(int cls); void (*run)(void); } test_t;

static int cmp_u64(const void *a, const void *b) { uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b; return x < y ? -1 : x > y; }
static double measure(const test_t *t, long n) {
    uint64_t *tm = malloc(sizeof(uint64_t) * (size_t)n * 1);
    uint8_t *cls = malloc((size_t)n);
    for (long i = 0; i < n; i++) {
        int c = (int)(rnd32() & 1);
        t->prepare(c);
        uint64_t a = __rdtsc();
        t->run();
        uint64_t b = __rdtsc();
        tm[i] = b - a; cls[i] = (uint8_t)c;
    }
    uint64_t *sorted = malloc(sizeof(uint64_t) * (size_t)n);
    memcpy(sorted, tm, sizeof(uint64_t) * (size_t)n);
    qsort(sorted, (size_t)n, sizeof(uint64_t), cmp_u64);
    double worst = 0;
    static const double pct[] = {1.0, 0.9, 0.75, 0.5};      /* crop at these percentiles (keep the fast tail: noise is mostly interrupts) */
    for (size_t k = 0; k < sizeof pct / sizeof pct[0]; k++) {
        uint64_t cut = sorted[(size_t)((double)(n - 1) * pct[k])];
        welch w[2] = {{0, 0, 0}, {0, 0, 0}};
        for (long i = 0; i < n; i++) if (tm[i] <= cut) w_push(&w[cls[i]], (double)tm[i]);
        double t2 = fabs(w_t(&w[0], &w[1]));
        if (t2 > worst) worst = t2;
    }
    free(tm); free(cls); free(sorted);
    return worst;
}

/* ---- the tests ---- */
static uint8_t g_key[32], g_pt[32], g_out[256];
static void prep_x25519(int c) { if (c) memset(g_key, 0x5a, 32); else rbytes(g_key, 32); memset(g_pt, 0, 32); g_pt[0] = 9; }
static void run_x25519(void) { ssl_x25519(g_out, g_key, g_pt); }

static uint8_t g_priv[32], g_peer[65];
static void prep_ecdh(int c) { if (c) { memset(g_priv, 0x4c, 32); } else { rbytes(g_priv, 32); g_priv[0] &= 0x7f; if (!g_priv[0]) g_priv[0] = 1; } }
static void run_ecdh(void) { ssl_ecdh(256, g_out, g_peer, 65, g_priv, 32); }

static uint8_t g_hash[32], g_sig_r[32], g_sig_s[32];
static void prep_ecdsa(int c) { if (c) { memset(g_priv, 0x4c, 32); } else { rbytes(g_priv, 32); g_priv[0] &= 0x7f; if (!g_priv[0]) g_priv[0] = 1; } rbytes(g_hash, 32); }
static void run_ecdsa(void) { ssl_ecdsa_sign(256, g_sig_r, g_sig_s, g_priv, 32, g_hash, 32); }

static uint8_t g_ek[1184], g_dk[2400], g_ct[1088], g_good[1088], g_ss[32];
static void prep_mlkem(int c) { if (c) memcpy(g_ct, g_good, 1088); else { memcpy(g_ct, g_good, 1088); g_ct[rnd32() % 1088] ^= 1 << (rnd32() & 7); } }
static void run_mlkem(void) { ssl_mlkem768_decaps(g_ss, g_ct, g_dk); }

static uint8_t g_chk[16 + 4096], g_gctout[4096];
static void prep_gcm(int c) { /* tag wrong in the first byte (class 0) or in the last byte (class 1) */
    uint8_t nonce[12] = {1}; uint8_t key[16] = {2}, pt[1024] = {3};
    ssl_aes_gcm_seal(key, 16, nonce, (const uint8_t *)"a", 1, pt, 1024, g_chk);
    g_chk[1024 + (c ? 15 : 0)] ^= 1; }
static void run_gcm(void) { uint8_t nonce[12] = {1}, key[16] = {2}; ssl_aes_gcm_open(key, 16, nonce, (const uint8_t *)"a", 1, g_chk, 1040, g_gctout); }

static void prep_chacha(int c) {
    uint8_t nonce[12] = {1}, key[32] = {2}, pt[1024] = {3};
    ssl_chacha_seal(key, nonce, (const uint8_t *)"a", 1, pt, 1024, g_chk);
    g_chk[1024 + (c ? 15 : 0)] ^= 1; }
static void run_chacha(void) { uint8_t nonce[12] = {1}, key[32] = {2}; ssl_chacha_open(key, nonce, (const uint8_t *)"a", 1, g_chk, 1040, g_gctout); }

/* CBC record: same plaintext length and padding length; class 0 = valid, class 1 = the MAC wrong (or the padding byte wrong): both are rejected */
static uint8_t g_rec[16 + 128], g_rout[256];
static int g_mode;
static void prep_cbc(int c) {
    uint8_t key[16] = {1}, mac[20] = {2}, iv[16] = {3}, hdr[13] = {0}, plain[112], full[13 + 48], pt[48] = {4};
    memcpy(plain, pt, 48);
    memcpy(full, hdr, 11); full[11] = 0; full[12] = 48; memcpy(full + 13, pt, 48);
    ssl_legacy_hmac(1, mac, 20, full, sizeof full, plain + 48);
    memset(plain + 68, 11, 12);          /* 12 bytes of padding value 11 */
    if (g_mode == 1) { if (c) plain[69 - 0] ^= 0x10; }                    /* class 1: a padding byte is wrong */
    else if (g_mode == 0) { if (c) plain[60 + 0] ^= 1; }                  /* class 1: MAC byte wrong */
    ssl_cbc_seal(key, 16, iv, plain, 80, g_rec); }
static void run_cbc(void) { uint8_t key[16] = {1}, mac[20] = {2}, iv[16] = {3}, hdr[13] = {0}; ssl_cbc_record_open(key, 16, mac, iv, hdr, 0, g_rec, 80, g_rout); }

int main(int argc, char **argv) {
    long n = argc > 1 ? atol(argv[1]) : 200000;
    {   /* fixtures */
        uint8_t coins[64], m[32];
        memset(coins, 0x21, 64); memset(m, 0x33, 32);
        ssl_mlkem768_keygen(g_ek, g_dk, coins);
        ssl_mlkem768_encaps(g_good, g_ss, g_ek, m);
        uint8_t one[32] = {0}; one[31] = 7;
        ssl_ec_pub(256, g_peer, one, 32);
    }
    test_t tests[] = {
        {"x25519 fixed vs random scalar", prep_x25519, run_x25519},
        {"ECDH P-256 fixed vs random scalar", prep_ecdh, run_ecdh},
        {"ECDSA P-256 sign, fixed vs random key", prep_ecdsa, run_ecdsa},
        {"ML-KEM-768 decaps, valid vs corrupted ciphertext", prep_mlkem, run_mlkem},
        {"AES-GCM open, tag wrong in the first vs last byte", prep_gcm, run_gcm},
        {"ChaCha20-Poly1305 open, tag wrong in the first vs last byte", prep_chacha, run_chacha},
        {"CBC record (SHA-1), valid vs wrong MAC", prep_cbc, run_cbc},
    };
    int leaks = 0;
    for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++) {
        g_mode = 0;
        double t = measure(&tests[i], n);
        printf("%-62s |t| = %6.2f  %s\n", tests[i].name, t, t > 10 ? "LEAK?" : "ok");
        if (t > 10) leaks++;
    }
    {   test_t tp = {"CBC record (SHA-1), valid vs wrong padding byte", prep_cbc, run_cbc};
        g_mode = 1;
        double t = measure(&tp, n);
        printf("%-62s |t| = %6.2f  %s\n", tp.name, t, t > 10 ? "LEAK?" : "ok");
        if (t > 10) leaks++;
    }
    printf("%d test(s) above the threshold\n", leaks);
    return 0;
}
