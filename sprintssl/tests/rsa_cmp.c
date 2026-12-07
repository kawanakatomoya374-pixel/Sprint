/* RSA CRT private operation driver: rsa_cmp n e p q dp dq qinv message (hex) -> prints the result; with -DSSL_CTGRIND the secret values are marked undefined for valgrind */
#include <stdio.h>
#include <string.h>
#ifdef SSL_CTGRIND
#include <valgrind/memcheck.h>
#endif
#include "sslcore.h"
static size_t hexin(const char *h, unsigned char *o) {
    size_t n = strlen(h) / 2;
    for (size_t i = 0; i < n; i++) { unsigned v; sscanf(h + 2 * i, "%2x", &v); o[i] = (unsigned char)v; }
    return n;
}
int main(int argc, char **argv) {
    unsigned char b[8][600], out[600];
    size_t l[8];
    if (argc != 9) return 2;
    for (int i = 0; i < 8; i++) l[i] = hexin(argv[i + 1], b[i]);
#ifdef SSL_CTGRIND
    for (int i = 2; i < 7; i++) VALGRIND_MAKE_MEM_UNDEFINED(b[i], l[i]);       /* p, q, dp, dq, qinv are secret */
#endif
    int r = ssl_rsa_private(b[0], l[0], b[1], l[1], b[2], l[2], b[3], l[3], b[4], l[4], b[5], l[5], b[6], l[6], b[7], l[7], out);
#ifdef SSL_CTGRIND
    VALGRIND_MAKE_MEM_DEFINED(&r, sizeof r);
#endif
    if (r) { puts("FAIL"); return 1; }
    for (size_t i = 0; i < l[0]; i++) printf("%02x", out[i]);
    puts("");
    return 0;
}
