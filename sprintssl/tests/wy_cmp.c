/* line protocol for wycheproof_test.py:
 *   ecdh <curve> <privhex> <pubhex>         -> shared secret hex, or ERR
 *   open <keyhex> <ivhex> <aadhex> <cthex>  -> plaintext hex, or ERR   (ct includes the 16-byte tag)
 *   seal <keyhex> <ivhex> <aadhex> <pthex>  -> ciphertext||tag hex */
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
        if (!strcmp(op, "ecdh")) {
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
