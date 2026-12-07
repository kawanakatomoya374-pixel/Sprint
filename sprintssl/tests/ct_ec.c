/* ctgrind-style check: the secret scalar is marked undefined; valgrind reports any branch or address that depends on it */
#include <valgrind/memcheck.h>
#include <stdio.h>
#include <string.h>
#include "sslcore.h"
int main(void) {
    static const uint8_t peer256[] = {0};
    uint8_t priv[48], pub[97], sh[48], peer[97];
    for (int id = 256; id <= 384; id += 128) {
        size_t L = id / 8;
        memset(priv, 0x5a, L); priv[0] = 0x31; priv[L - 1] = 0x77;
        if (ssl_ec_pub(id, peer, priv, L)) return 1;         /* a valid peer point (public) */
        memset(priv, 0xa3, L); priv[0] = 0x4c;
        VALGRIND_MAKE_MEM_UNDEFINED(priv, L);
        int r1 = ssl_ec_pub(id, pub, priv, L);
        int r2 = ssl_ecdh(id, sh, peer, 1 + 2 * L, priv, L);
        VALGRIND_MAKE_MEM_DEFINED(priv, L); VALGRIND_MAKE_MEM_DEFINED(&r1, sizeof r1); VALGRIND_MAKE_MEM_DEFINED(&r2, sizeof r2);
        VALGRIND_MAKE_MEM_DEFINED(sh, L); VALGRIND_MAKE_MEM_DEFINED(pub, 1 + 2 * L);   /* outputs are public */
        printf("P-%d %d %d\n", id, r1, r2);
    }
    {   /* ECDSA signing: secret key marked undefined, signature public */
        uint8_t d[32], h[32] = {9, 8, 7}, r[32], sg[32];
        memset(d, 0x6b, 32); d[0] = 0x21;
        VALGRIND_MAKE_MEM_UNDEFINED(d, 32);
        int rc = ssl_ecdsa_sign(256, r, sg, d, 32, h, 32);
        VALGRIND_MAKE_MEM_DEFINED(d, 32); VALGRIND_MAKE_MEM_DEFINED(r, 32); VALGRIND_MAKE_MEM_DEFINED(sg, 32); VALGRIND_MAKE_MEM_DEFINED(&rc, sizeof rc);
        printf("ecdsa sign %d\n", rc);
    }
    (void)peer256;
    return 0;
}
