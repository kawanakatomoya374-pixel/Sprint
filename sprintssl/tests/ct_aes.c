/* ctgrind: AES-GCM (portable path) with secret key and plaintext marked undefined */
#include <valgrind/memcheck.h>
#include <stdio.h>
#include <string.h>
#include "sslcore.h"
int main(void) {
    uint8_t key[32], nonce[12] = {1, 2, 3}, pt[200], out[216], back[200];
    for (int kl = 16; kl <= 32; kl += 16) {
        memset(key, 0x42, 32); memset(pt, 0x17, sizeof pt);
        VALGRIND_MAKE_MEM_UNDEFINED(key, kl);
        VALGRIND_MAKE_MEM_UNDEFINED(pt, sizeof pt);
        int r = ssl_aes_gcm_seal(key, (size_t)kl, nonce, (const uint8_t *)"hdr", 3, pt, sizeof pt, out);
        VALGRIND_MAKE_MEM_DEFINED(out, sizeof out);          /* ciphertext and tag are public */
        int r2 = ssl_aes_gcm_open(key, (size_t)kl, nonce, (const uint8_t *)"hdr", 3, out, sizeof out, back);
        VALGRIND_MAKE_MEM_DEFINED(key, kl);
        VALGRIND_MAKE_MEM_DEFINED(back, sizeof back); VALGRIND_MAKE_MEM_DEFINED(pt, sizeof pt);
        printf("aes%d %d %d %d\n", kl * 8, r, r2, memcmp(back, pt, sizeof pt) == 0);
    }
    return 0;
}
