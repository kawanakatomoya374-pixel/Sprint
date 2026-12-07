/* line protocol for wycheproof_test.py:
 *   ecdh <curve> <privhex> <pubhex>         -> shared secret hex, or ERR
 *   open <keyhex> <ivhex> <aadhex> <cthex>  -> plaintext hex, or ERR   (ct includes the 16-byte tag)
 *   seal <keyhex> <ivhex> <aadhex> <pthex>  -> ciphertext||tag hex
 *   x25519 - <privhex> <pubhex>             -> shared hex, or ERR (all-zero result)
 *   edverify <pkhex> <msghex|-> <sighex>    -> OK or ERR
 *   ecverify <curve> <pubhex> <digesthex>:<rhex>:<shex> -> OK or ERR */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sslcore.h"
static size_t unhex(uint8_t *o, const char *h) { if (!strcmp(h, "-")) return 0; size_t n = strlen(h) / 2; for (size_t i = 0; i < n; i++) { unsigned v; sscanf(h + 2 * i, "%2x", &v); o[i] = (uint8_t)v; } return n; }
static void phex(const uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) printf("%02x", b[i]); printf("\n"); }
int main(void) {
    static char op[16], a[8192], b[8192], c[8192], d[8192];
    static uint8_t A[4096], B[4096], C[4096], D[4096], O[8192];
    while (scanf("%15s %8191s %8191s %8191s %8191s", op, a, b, c, d) == 5) {
        if (!strcmp(op, "x25519")) {
            unhex(A, c); unhex(B, d);
            ssl_x25519(O, A, B);
            uint8_t z = 0; for (int i = 0; i < 32; i++) z |= O[i];
            if (!z) puts("ERR"); else phex(O, 32);
        } else if (!strcmp(op, "edverify")) {
            size_t pl = unhex(A, a), ml = unhex(B, b), sl = unhex(C, c);
            puts(pl == 32 && sl == 64 && ssl_ed25519_verify(C, B, ml, A) == 0 ? "OK" : "ERR");
        } else if (!strcmp(op, "ecverify")) {
            char *c1 = strchr(d, ':'), *c2 = c1 ? strchr(c1 + 1, ':') : NULL;
            if (!c2) { puts("ERR"); continue; }
            *c1 = 0; *c2 = 0;
            size_t pl = unhex(A, c), hl = unhex(B, d), rl = unhex(C, c1 + 1), sl = unhex(D, c2 + 1);
            puts(ssl_ecdsa_verify(atoi(b), A, pl, B, hl, C, rl, D, sl) == 0 ? "OK" : "ERR");
        } else if (!strcmp(op, "ecdh")) {
            size_t pl = unhex(B, c), ql = unhex(C, d);
            if (ssl_ecdh(atoi(b), O, C, ql, B, pl)) puts("ERR"); else phex(O, pl);
        } else {
            size_t kl = unhex(A, a), il = unhex(B, b), al = unhex(C, c), n = unhex(D, d);
            if (il != 12) { puts("ERR"); continue; }
            if (!strcmp(op, "open")) { if (ssl_aes_gcm_open(A, kl, B, C, al, D, n, O)) puts("ERR"); else phex(O, n - 16); }
            else { if (ssl_aes_gcm_seal(A, kl, B, C, al, D, n, O)) puts("ERR"); else phex(O, n + 16); }
        }
    }
    return 0;
}
