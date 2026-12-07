/* ML-KEM-768 driver for mlkem_test.py: "keygen <hex coins>", "encaps <hex ek> <hex m>", "decaps <hex ct> <hex dk>", "sha3 <fn> <hex>" */
#include "../c/sslcore.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static size_t unhex(const char *h, uint8_t *o) { size_t n = strlen(h) / 2; for (size_t i = 0; i < n; i++) { unsigned v; sscanf(h + 2 * i, "%2x", &v); o[i] = (uint8_t)v; } return n; }
static void phex(const uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) printf("%02x", b[i]); printf("\n"); }
int main(int argc, char **argv) {
    static uint8_t a[8000], b[8000], ek[1184], dk[2400], ct[1088], ss[32], out[512];
    if (!strcmp(argv[1], "keygen")) { unhex(argv[2], a); ssl_mlkem768_keygen(ek, dk, a); phex(ek, 1184); phex(dk, 2400); }
    else if (!strcmp(argv[1], "encaps")) { unhex(argv[2], a); unhex(argv[3], b); if (ssl_mlkem768_encaps(ct, ss, a, b)) { printf("bad\n"); return 0; } phex(ct, 1088); phex(ss, 32); }
    else if (!strcmp(argv[1], "decaps")) { unhex(argv[2], a); unhex(argv[3], b); ssl_mlkem768_decaps(ss, a, b); phex(ss, 32); }
    else if (!strcmp(argv[1], "sha3")) { size_t n = unhex(argv[3], a); if (!strcmp(argv[2], "256")) { ssl_sha3_256(out, a, n); phex(out, 32); } else if (!strcmp(argv[2], "512")) { ssl_sha3_512(out, a, n); phex(out, 64); } else if (!strcmp(argv[2], "shake128")) { ssl_shake128(out, 300, a, n); phex(out, 300); } else { ssl_shake256(out, 300, a, n); phex(out, 300); } }
    return 0;
}
