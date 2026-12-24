/* The random number generator: HMAC-DRBG with SHA-256 (NIST SP 800-90A), reseeded from the platform on every request.
 * Entropy sources: getrandom() on Linux, getentropy() under WASI; RDRAND on x86 when the CPU has it (plus the time stamp counter, which is mixed in but never counted as entropy).
 * ssl_random() FAILS (returns -1) until a source worth at least 256 bits has been mixed in: it never silently falls back to a guessable state.
 * Where there is no hardware source (QEMU's default CPU has no RDRAND, SprintOS has no getrandom) the embedder must say so explicitly with
 * ssl_random_allow_weak(): the output is then only as unpredictable as the seeds given to ssl_random_seed(), which is acceptable for tests, not for production. */
#include <string.h>
#include "sslcore.h"
#if !defined(SP_OS) && !defined(SP_OS_USER) && defined(__linux__)
#if defined(__ANDROID__)
#include <unistd.h>
#include <sys/syscall.h>
/* bionic declares getrandom() only from API level 28; the system call is always there */
static ssize_t sp_getrandom(void *buf, size_t n, unsigned flags) { return (ssize_t)syscall(SYS_getrandom, buf, n, flags); }
#else
#include <sys/random.h>
#define sp_getrandom getrandom
#endif
#define HAVE_GETRANDOM 1
#elif defined(__wasi__)
#include <sys/types.h>
#include <sys/random.h>
#define sp_getrandom(p, n, f) (getentropy(p, n) == 0 ? (ssize_t)(n) : -1)
#define HAVE_GETRANDOM 1
#endif

static uint8_t drbg_k[32], drbg_v[32];
static int drbg_init, strong_seen, weak_ok;
static uint32_t reseed_counter;

#if defined(__x86_64__)
static uint64_t tsc(void) {
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}
static int have_rdrand(void) {
    uint32_t a = 1, b, c = 0, d;
    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
    return (c >> 30) & 1;
}
static int rdrand64(uint64_t *v) {
    unsigned char ok;
    for (int i = 0; i < 10; i++) {
        __asm__ volatile("rdrand %0; setc %1" : "=r"(*v), "=qm"(ok));
        if (ok) return 1;
    }
    return 0;
}
#endif


static void hmac_to(uint8_t out[32], const uint8_t *msg, size_t n) {   /* out = HMAC(K, msg); out may alias K or V */
    uint8_t t[32];
    ssl_hmac(256, drbg_k, 32, msg, n, t);
    memcpy(out, t, 32);
}
/* HMAC_DRBG_Update(provided_data), SP 800-90A 10.1.2.2 */
static void drbg_update(const uint8_t *d, size_t dl) {
    uint8_t zero = 0, one = 1;
    uint8_t buf[32 + 1 + 512];
    if (dl > 512) dl = 512;
    memcpy(buf, drbg_v, 32); buf[32] = zero; if (dl) memcpy(buf + 33, d, dl);   /* d is NULL when there is no extra input */
    hmac_to(drbg_k, buf, 33 + dl);
    hmac_to(drbg_v, drbg_v, 32);
    if (dl == 0) return;
    buf[32] = one;
    memcpy(buf, drbg_v, 32);
    hmac_to(drbg_k, buf, 33 + dl);
    hmac_to(drbg_v, drbg_v, 32);
}
static void drbg_boot(void) {
    if (drbg_init) return;
    memset(drbg_k, 0, 32);
    memset(drbg_v, 1, 32);
    drbg_init = 1;
}

void ssl_random_seed(const uint8_t *p, size_t n) {          /* additional input: mixed in, never counted as entropy */
    drbg_boot();
    while (n > 0) {
        size_t k = n < 256 ? n : 256;
        drbg_update(p, k);
        p += k; n -= k;
    }
}
void ssl_random_allow_weak(void) { weak_ok = 1; }
/* entropy gathered by the embedder (SprintOS: interrupt timing jitter): mixed in and counted; with 256 bits in all the generator counts as strongly seeded */
static int credited_bits;
void ssl_random_credit(const uint8_t *p, size_t n, int bits) {
    ssl_random_seed(p, n);
    if (bits > 0) credited_bits += bits > 1024 ? 1024 : bits;
    if (credited_bits >= 256) strong_seen = 1;
}

int ssl_random(uint8_t *out, size_t n) {
    drbg_boot();
    uint8_t e[64];
    size_t el = 0;
    int bits = 0;
#ifdef HAVE_GETRANDOM
    ssize_t got = sp_getrandom(e, 32, 0);
    if (got == 32) { el = 32; bits += 256; }
#endif
#if defined(__x86_64__)
    if (have_rdrand() && el + 32 <= sizeof e) {
        uint64_t r;
        int ok = 0;
        for (int i = 0; i < 4; i++)
            if (rdrand64(&r)) { memcpy(e + el, &r, 8); el += 8; ok++; }
        bits += ok * 64;
    }
    uint64_t t = tsc();
    if (el + 8 <= sizeof e) { memcpy(e + el, &t, 8); el += 8; }
#endif
    if (bits >= 256) strong_seen = 1;
    if (!strong_seen && !weak_ok) return -1;
    drbg_update(e, el);
    reseed_counter = 0;
    memset(e, 0, sizeof e);
    for (size_t off = 0; off < n; off += 32) {
        hmac_to(drbg_v, drbg_v, 32);
        size_t k = n - off < 32 ? n - off : 32;
        memcpy(out + off, drbg_v, k);
    }
    drbg_update(NULL, 0);                                  /* backtracking resistance: the state moves on */
    reseed_counter++;
    return 0;
}
