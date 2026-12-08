/* ctgrind (valgrind memcheck): secrets marked undefined, any branch or address that depends on them is reported.
 * Covers RSA-CRT private operation, ChaCha20-Poly1305, ML-KEM-768 decapsulation, AES-GCM / AES-CBC with AES-NI (whatever the CPU runs) and the CBC record check. */
#include <valgrind/memcheck.h>
#include <stdio.h>
#include <string.h>
#include "sslcore.h"
#include "ct_rsa_key.h"       /* generated: RSA_N, RSA_E, RSA_P, RSA_Q, RSA_DP, RSA_DQ, RSA_QI (byte arrays) */

#define SECRET(p, n) VALGRIND_MAKE_MEM_UNDEFINED(p, n)
#define PUBLIC(p, n) VALGRIND_MAKE_MEM_DEFINED(p, n)

int main(void) {
    {   /* RSA: the private exponent parts are secret; the input and the signature are public */
        uint8_t in[sizeof RSA_N], out[sizeof RSA_N];
        memset(in, 0, sizeof in); in[sizeof in - 1] = 7; in[sizeof in - 2] = 0x31;
        uint8_t p[sizeof RSA_P], q[sizeof RSA_Q], dp[sizeof RSA_DP], dq[sizeof RSA_DQ], qi[sizeof RSA_QI];
        memcpy(p, RSA_P, sizeof p); memcpy(q, RSA_Q, sizeof q); memcpy(dp, RSA_DP, sizeof dp); memcpy(dq, RSA_DQ, sizeof dq); memcpy(qi, RSA_QI, sizeof qi);
        SECRET(p, sizeof p); SECRET(q, sizeof q); SECRET(dp, sizeof dp); SECRET(dq, sizeof dq); SECRET(qi, sizeof qi);
        int r = ssl_rsa_private(RSA_N, sizeof RSA_N, RSA_E, sizeof RSA_E, p, sizeof p, q, sizeof q, dp, sizeof dp, dq, sizeof dq, qi, sizeof qi, in, sizeof in, out);
        PUBLIC(out, sizeof out); PUBLIC(&r, sizeof r);
        PUBLIC(p, sizeof p); PUBLIC(q, sizeof q); PUBLIC(dp, sizeof dp); PUBLIC(dq, sizeof dq); PUBLIC(qi, sizeof qi);
        printf("rsa private %d\n", r);
    }
    {   /* ChaCha20-Poly1305: key and plaintext secret; the ciphertext/tag public; open's verdict public */
        uint8_t key[32], nonce[12] = {5}, pt[300], ct[316], back[300];
        memset(key, 0x42, 32); memset(pt, 0x17, sizeof pt);
        SECRET(key, 32); SECRET(pt, sizeof pt);
        ssl_chacha_seal(key, nonce, (const uint8_t *)"hdr", 3, pt, sizeof pt, ct);
        PUBLIC(ct, sizeof ct);
        int r = ssl_chacha_open(key, nonce, (const uint8_t *)"hdr", 3, ct, sizeof ct, back);
        PUBLIC(&r, sizeof r); PUBLIC(back, sizeof back); PUBLIC(key, 32); PUBLIC(pt, sizeof pt);
        printf("chacha-poly %d\n", r);
    }
    {   /* ML-KEM-768 decapsulation with a secret key (the implicit-rejection compare must not branch) */
        uint8_t ek[1184], dk[2400], ct[1088], ss[32], ss2[32], coins[64], m[32];
        memset(coins, 0x21, 64); memset(m, 0x33, 32);
        ssl_mlkem768_keygen(ek, dk, coins);
        ssl_mlkem768_encaps(ct, ss, ek, m);
        for (int bad = 0; bad < 2; bad++) {
            if (bad) ct[5] ^= 1;
            SECRET(dk, 1152); SECRET(dk + 2368, 32);      /* s and the rejection secret z; ek and H(ek) inside dk are public */
            ssl_mlkem768_decaps(ss2, ct, dk);
            PUBLIC(ss2, 32); PUBLIC(dk, 1152); PUBLIC(dk + 2368, 32);
            printf("mlkem decaps %s\n", bad ? "(corrupted ct)" : "");
        }
    }
    {   /* AES-GCM and AES-CBC (the AES-NI paths when the CPU has them) */
        uint8_t key[32], nonce[12] = {1, 2, 3}, pt[200], out[216], back[200], iv[16] = {9}, cb[208], cb2[208];
        for (int kl = 16; kl <= 32; kl += 16) {
            memset(key, 0x42, 32); memset(pt, 0x17, sizeof pt);
            SECRET(key, (size_t)kl); SECRET(pt, sizeof pt);
            ssl_aes_gcm_seal(key, (size_t)kl, nonce, (const uint8_t *)"hdr", 3, pt, sizeof pt, out);
            PUBLIC(out, sizeof out);
            int r = ssl_aes_gcm_open(key, (size_t)kl, nonce, (const uint8_t *)"hdr", 3, out, sizeof out, back);
            PUBLIC(&r, sizeof r); PUBLIC(back, sizeof back);
            memset(pt, 0x17, sizeof pt); SECRET(pt, 192);
            ssl_cbc_seal(key, (size_t)kl, iv, pt, 192, cb);
            PUBLIC(cb, 192);
            ssl_cbc_open(key, (size_t)kl, iv, cb, 192, cb2);
            PUBLIC(cb2, 192); PUBLIC(key, (size_t)kl); PUBLIC(pt, 192);
            printf("aes%d gcm %d cbc\n", kl * 8, r);
        }
    }
    {   /* CBC record check: the encryption key and the MAC key are secret, the plaintext after decryption is secret until the verdict */
        uint8_t key[16], mac[20], iv[16] = {1}, hdr[13] = {0}, pt[48], out[64];
        memset(key, 0x11, 16); memset(mac, 0x22, 20); memset(pt, 0x44, 48);
        /* build a valid record with our own primitives: plaintext || MAC || padding */
        uint8_t plain[48 + 20 + 12], full[13 + 48];
        memcpy(plain, pt, 48);
        memcpy(full, hdr, 11); full[11] = 0; full[12] = 48; memcpy(full + 13, pt, 48);
        ssl_legacy_hmac(1, mac, 20, full, sizeof full, plain + 48);
        memset(plain + 68, 11, 12);
        uint8_t ct[96];
        ssl_cbc_seal(key, 16, iv, plain, 80, ct);
        SECRET(key, 16); SECRET(mac, 20);
        long r = ssl_cbc_record_open(key, 16, mac, iv, hdr, 0, ct, 80, out);
        PUBLIC(&r, sizeof r); PUBLIC(out, sizeof out);
        ct[79] ^= 1;      /* now a record with bad padding / MAC */
        long r2 = ssl_cbc_record_open(key, 16, mac, iv, hdr, 0, ct, 80, out);
        PUBLIC(&r2, sizeof r2); PUBLIC(key, 16); PUBLIC(mac, 20);
        printf("cbc record %ld %ld\n", r, r2);
    }
    return 0;
}
