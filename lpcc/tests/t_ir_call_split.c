/* values live across calls kept in caller-saved registers and saved around each call */
#include <stdio.h>
static long acc;
__attribute__((noinline)) long g(long x) { acc += x; return x * 3 + 1; }
__attribute__((noinline)) long f(long a, long b, long c, long d, long e, long h, int n) {
    long s = 0;
    for (int i = 0; i < n; i++) {
        s += g(i + a);
        s += a * b + c - d + (e ^ h) + i;
        s += g(s & 7) + a;
        a += 1; b = b * 3 + i; c ^= s;
        if (s > 1000000) s -= 999999;
    }
    return s + a + b + c + d + e + h;
}
int main(void) { long r = f(1, 2, 3, 4, 5, 6, 50); printf("%ld %ld\n", r, acc); return 0; }
