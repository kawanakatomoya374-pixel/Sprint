/* reads "curve privhex peerpubhex" lines, prints "pubhex sharedhex" (see ec_ct_test.py) */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "sslcore.h"
static size_t unhex(uint8_t *o, const char *h) { size_t n = strlen(h) / 2; for (size_t i = 0; i < n; i++) { unsigned v; sscanf(h + 2 * i, "%2x", &v); o[i] = (uint8_t)v; } return n; }
static void phex(const uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) printf("%02x", b[i]); }
int main(void) {
    char cv[16], a[400], b[400];
    while (scanf("%15s %399s %399s", cv, a, b) == 3) {
        int id = atoi(cv);
        uint8_t priv[48], peer[200], pub[100], sh[48];
        size_t pl = unhex(priv, a), ql = unhex(peer, b);
        int r1 = ssl_ec_pub(id, pub, priv, pl);
        int r2 = ssl_ecdh(id, sh, peer, ql, priv, pl);
        if (r1) printf("ERR "); else phex(pub, 1 + 2 * pl);
        printf(" ");
        if (r2) printf("ERR"); else phex(sh, pl);
        printf("\n");
    }
    return 0;
}
