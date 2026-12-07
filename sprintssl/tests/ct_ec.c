/* ctgrind-style check: the secret scalar is marked undefined; valgrind reports any branch or address that depends on it */
#include <valgrind/memcheck.h>
#include <stdio.h>
#include <string.h>
#include "sslcore.h"
int main(void) {
    static const uint8_t peer256[] = {0};
    uint8_t priv[66], pub[133], sh[66], peer[133];
    for (int id = 256; id <= 521; id = id == 256 ? 384 : 521 + (id == 521) * 100) {
        size_t L = (size_t)(id + 7) / 8;
        memset(priv, 0x5a, L); priv[0] = id == 521 ? 0x01 : 0x31; priv[L - 1] = 0x77;
        if (ssl_ec_pub(id, peer, priv, L)) return 1;         /* a valid peer point (public) */
        memset(priv, 0xa3, L); priv[0] = id == 521 ? 0x01 : 0x4c;
        VALGRIND_MAKE_MEM_UNDEFINED(priv, L);
        int r1 = ssl_ec_pub(id, pub, priv, L);
        int r2 = ssl_ecdh(id, sh, peer, 1 + 2 * L, priv, L);
        VALGRIND_MAKE_MEM_DEFINED(priv, L); VALGRIND_MAKE_MEM_DEFINED(&r1, sizeof r1); VALGRIND_MAKE_MEM_DEFINED(&r2, sizeof r2);
        VALGRIND_MAKE_MEM_DEFINED(sh, L); VALGRIND_MAKE_MEM_DEFINED(pub, 1 + 2 * L);   /* outputs are public */
        printf("P-%d %d %d\n", id, r1, r2);
    }
    {   /* ECDSA signing: secret key marked undefined, signature public */
        uint8_t d[66], h[64] = {9, 8, 7}, r[66], sg[66];
        for (int k = 0; k < 2; k++) {
            size_t L = k ? 66 : 32;
            int id = k ? 521 : 256;
            memset(d, 0x6b, L); d[0] = k ? 0x01 : 0x21;
            VALGRIND_MAKE_MEM_UNDEFINED(d, L);
            int rc = ssl_ecdsa_sign(id, r, sg, d, L, h, k ? 64 : 32);
            VALGRIND_MAKE_MEM_DEFINED(d, L); VALGRIND_MAKE_MEM_DEFINED(r, L); VALGRIND_MAKE_MEM_DEFINED(sg, L); VALGRIND_MAKE_MEM_DEFINED(&rc, sizeof rc);
            printf("ecdsa sign P-%d %d\n", id, rc);
        }
    }
    {   /* X25519 / Ed25519: secret scalar / seed undefined */
        uint8_t k[32], pt[32] = {9}, out[32], seed[32], sig[64], pub[32], msg[5] = {1, 2, 3, 4, 5};
        memset(k, 0x55, 32); memset(seed, 0x33, 32);
        VALGRIND_MAKE_MEM_UNDEFINED(k, 32);
        ssl_x25519(out, k, pt);
        VALGRIND_MAKE_MEM_DEFINED(out, 32); VALGRIND_MAKE_MEM_DEFINED(k, 32);
        VALGRIND_MAKE_MEM_UNDEFINED(seed, 32);
        ssl_ed25519_pub(pub, seed);
        ssl_ed25519_sign(sig, msg, sizeof msg, seed);
        VALGRIND_MAKE_MEM_DEFINED(pub, 32); VALGRIND_MAKE_MEM_DEFINED(sig, 64); VALGRIND_MAKE_MEM_DEFINED(seed, 32);
        printf("x25519 / ed25519 done\n");
    }
    (void)peer256;
    return 0;
}
