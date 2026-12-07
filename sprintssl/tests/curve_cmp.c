/* the 51-bit-limb curve25519.c against the previous TweetNaCl-style implementation (compiled with renamed symbols, see curve_test.sh) on random and edge inputs */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sslcore.h"
void old_x25519(uint8_t out[32], const uint8_t s[32], const uint8_t p[32]);
void old_ed_pub(uint8_t pub[32], const uint8_t seed[32]);
void old_ed_sign(uint8_t sig[64], const uint8_t *m, size_t n, const uint8_t seed[32]);
int old_ed_verify(const uint8_t sig[64], const uint8_t *m, size_t n, const uint8_t pub[32]);
static uint64_t st = 88172645463325252ULL;
static uint8_t rb(void) { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return (uint8_t)(st >> 24); }
int main(void) {
    int bad = 0, n = 0;
    for (int i = 0; i < 3000; i++) {
        uint8_t s[32], p[32], a[32], b[32];
        for (int j = 0; j < 32; j++) { s[j] = rb(); p[j] = rb(); }
        if (i % 7 == 0) memset(p, 0xff, 32);                 /* non-canonical / large coordinates */
        if (i % 11 == 0) { memset(p, 0, 32); p[0] = (uint8_t)(i % 3); }
        if (i % 13 == 0) { memset(p, 0xff, 32); p[0] = 0xed - (uint8_t)(i % 5); p[31] = 0x7f; }
        ssl_x25519(a, s, p); old_x25519(b, s, p);
        n++; if (memcmp(a, b, 32)) { bad++; printf("x25519 mismatch %d\n", i); }
    }
    for (int i = 0; i < 400; i++) {
        uint8_t seed[32], pa[32], pb[32], sa[64], sb[64], msg[300];
        for (int j = 0; j < 32; j++) seed[j] = rb();
        size_t ml = (size_t)(rb() % 200);
        for (size_t j = 0; j < ml; j++) msg[j] = rb();
        ssl_ed25519_pub(pa, seed); old_ed_pub(pb, seed);
        ssl_ed25519_sign(sa, msg, ml, seed); old_ed_sign(sb, msg, ml, seed);
        n += 2; if (memcmp(pa, pb, 32) || memcmp(sa, sb, 64)) { bad++; printf("ed25519 mismatch %d\n", i); }
        int v1 = ssl_ed25519_verify(sa, msg, ml, pa), v2 = old_ed_verify(sa, msg, ml, pa);
        sa[rb() % 64] ^= (uint8_t)(1 << (rb() % 8));
        int w1 = ssl_ed25519_verify(sa, msg, ml, pa), w2 = old_ed_verify(sa, msg, ml, pa);
        pa[rb() % 32] ^= (uint8_t)(1 << (rb() % 8));
        int z1 = ssl_ed25519_verify(sa, msg, ml, pa), z2 = old_ed_verify(sa, msg, ml, pa);
        n += 3; if (v1 != v2 || w1 != w2 || z1 != z2 || v1 != 0) { bad++; printf("ed25519 verify mismatch %d (%d %d %d / %d %d %d)\n", i, v1, w1, z1, v2, w2, z2); }
    }
    printf("curve_cmp: %d comparisons, %d mismatches\n", n, bad);
    return bad != 0;
}
