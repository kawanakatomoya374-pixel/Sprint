#include <stdio.h>
typedef unsigned __int128 u128; typedef __int128 i128;
int main(int argc, char **argv) {
    unsigned long u = 18446744073709551615UL - argc;
    double d = (double)u; float f = (float)u;
    printf("%.1f %.1f\n", d, f);
    u128 a = 1; int n = argc + 69;
    a <<= n; a = a + (a >> (n - 60));
    printf("%llu %llu\n", (unsigned long long)(a >> 64), (unsigned long long)a);
    i128 b = -5; b++; ++b; b--;
    printf("%d\n", (int)b);
    u128 c = a; c++; c--; --c;
    printf("%llu\n", (unsigned long long)(c >> 64));
    i128 s = (i128)-1 << (argc + 3); s >>= argc + 1;
    printf("%lld\n", (long long)s);
    return 0;
}
