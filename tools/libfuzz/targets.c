/* libFuzzer targets for the C code of sprintssl (coverage-guided, ASan + UBSan):
 *   clang -g -O1 -fsanitize=fuzzer,address,undefined -DTARGET_brotli_dec -Isprintssl/c tools/libfuzz/targets.c sprintssl/c/<all but sslcore_sp>.c -o fuzz_brotli_dec  (sslcore_sp.c excluded: it needs the VM)
 *   ./fuzz_brotli_dec CORPUS_DIR -max_total_time=60
 * or all of them: sh tools/libfuzz/run.sh [SECONDS]. A target "fails" by crashing, tripping a sanitizer, or breaking a stated property (round trips abort()). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "sslcore.h"

#define MAXOUT (1 << 22)

#if defined(TARGET_brotli_dec)
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) { uint8_t *o; size_t on; if (!ssl_brotli_decompress(d, n, &o, &on, MAXOUT)) free(o); return 0; }
#elif defined(TARGET_zstd_dec)
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) { uint8_t *o; size_t on; if (!ssl_zstd_decompress(d, n, &o, &on, MAXOUT)) free(o); return 0; }
#elif defined(TARGET_zlib_dec)
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) { uint8_t *o; size_t on; if (!ssl_zlib_inflate(d, n, &o, &on, MAXOUT)) free(o); return 0; }
#elif defined(TARGET_brotli_rt) || defined(TARGET_zstd_rt)
/* encoder then our own decoder must give the input back (and a reference decoder agrees, see tools/libfuzz/run.sh) */
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
    uint8_t *z = NULL, *b = NULL; size_t zn = 0, bn = 0;
    if (n > (1 << 18)) return 0;
#ifdef TARGET_brotli_rt
    if (ssl_brotli_compress(d, n, &z, &zn)) abort();
    if (ssl_brotli_decompress(z, zn, &b, &bn, MAXOUT)) abort();
#else
    if (ssl_zstd_compress(d, n, &z, &zn)) abort();
    if (ssl_zstd_decompress(z, zn, &b, &bn, MAXOUT)) abort();
#endif
    if (bn != n || (n && memcmp(b, d, n))) abort();
    free(z); free(b);
    return 0;
}
#elif defined(TARGET_cbc_record)
/* key(16) mac(20) iv(16) hdr(13) flags(1) then the record */
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
    if (n < 66 + 16) return 0;
    uint8_t out[20000];
    size_t ct = n - 66;
    if (ct > 16384 + 2048) return 0;
    long r = ssl_cbc_record_open(d, 16, d + 16, d + 36, d + 52, d[65] & 1, d + 66, ct, out);
    if (r > (long)ct) abort();
    return 0;
}
#elif defined(TARGET_aead_open)
/* random sealed data must be refused or opened without touching memory it does not own; and a genuine seal always opens */
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
    if (n < 45 || n > 5000) return 0;
    uint8_t out[5100], back[5100];
    const uint8_t *key = d, *nonce = d + 32; size_t al = d[44] % 16; if (45 + al > n) return 0;
    const uint8_t *aad = d + 45, *pt = d + 45 + al; size_t pn = n - 45 - al;
    for (int k = 0; k < 2; k++) {
        if (k ? ssl_aes_gcm_seal(key, 16, nonce, aad, al, pt, pn, out) : (ssl_chacha_seal(key, nonce, aad, al, pt, pn, out), 0)) abort();
        int r = k ? ssl_aes_gcm_open(key, 16, nonce, aad, al, out, pn + 16, back) : ssl_chacha_open(key, nonce, aad, al, out, pn + 16, back);
        if (r || (pn && memcmp(back, pt, pn))) abort();
        out[pn + 15] ^= 1;
        if ((k ? ssl_aes_gcm_open(key, 16, nonce, aad, al, out, pn + 16, back) : ssl_chacha_open(key, nonce, aad, al, out, pn + 16, back)) == 0) abort();
    }
    uint8_t junk[5100];
    (void)ssl_aes_gcm_open(key, 32, nonce, aad, al, d, n, junk);
    (void)ssl_chacha_open(key, nonce, aad, al, d, n, junk);
    return 0;
}
#elif defined(TARGET_mlkem)
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
    static uint8_t ek[1184], dk[2400], ct[1088], ss[32], ss2[32];
    static int init;
    if (!init) { uint8_t coins[64] = {1}; ssl_mlkem768_keygen(ek, dk, coins); init = 1; }
    uint8_t c2[1088], e2[1184], m[32] = {0};
    memset(c2, 0, sizeof c2); memset(e2, 0, sizeof e2);
    memcpy(c2, d, n < 1088 ? n : 1088);
    ssl_mlkem768_decaps(ss, c2, dk);                              /* any ciphertext decapsulates (implicit rejection) */
    if (n > 1088) { memcpy(e2, d + 1088, n - 1088 < 1184 ? n - 1088 : 1184); (void)ssl_mlkem768_encaps(ct, ss2, e2, m); }
    return 0;
}
#elif defined(TARGET_ec)
/* curve selector, then public point / scalar / hash / signature taken from the input */
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
    if (n < 8) return 0;
    static const int ids[3] = {256, 384, 521};
    int id = ids[d[0] % 3];
    size_t L = (size_t)(id + 7) / 8;
    uint8_t out[140], r[70], s[70];
    d++; n--;
    if (n >= 1 + 2 * L) { (void)ssl_ecdh(id, out, d, 1 + 2 * L, d + 1 + 2 * L < d + n ? d + 1 + 2 * L : d, n - (1 + 2 * L) >= L ? L : 0); }
    if (n >= 1 + 2 * L + 4 * L && id != 521) (void)ssl_ecdsa_verify(id, d, 1 + 2 * L, d + 1 + 2 * L, L, d + 1 + 3 * L, L, d + 1 + 4 * L, L);
    if (n >= 2 * L) { (void)ssl_ecdsa_sign(id, r, s, d, L, d + L, n - L > 64 ? 64 : n - L); (void)ssl_ec_pub(id, out, d, L); }
    return 0;
}
#elif defined(TARGET_ed_rsa_x)
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
    uint8_t out[300];
    if (n >= 128) {
        (void)ssl_ed25519_verify(d, d + 64, n - 128 > 64 ? 64 : n - 128, d + 96 < d + n ? d + 64 : d);
        ssl_x25519(out, d, d + 32);
        ssl_x25519_base(out, d);
        ssl_ed25519_sign(out, d + 64, n - 64 > 32 ? 32 : n - 64, d);
    }
    if (n >= 8) {      /* RSA public op with a fuzzed modulus, exponent and input */
        size_t nl = 1 + d[0] % 64, el = 1 + d[1] % 4;
        if (2 + nl + el + nl <= n) (void)ssl_rsa_public(d + 2, nl, d + 2 + nl, el, d + 2 + nl + el, nl, out);
    }
    return 0;
}
#else
#error "define one TARGET_..."
#endif
