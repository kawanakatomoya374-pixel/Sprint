/* spilled operands used directly as memory operands: add/sub/and/or/xor/imul/cmp, 32 and 64 bit */
#include <stdio.h>
__attribute__((noinline)) long h(long x) { return x ^ 0x5a; }
__attribute__((noinline)) long f(long a, long b, long c, long d, long e, long g, long m, long n, int p, int q, int r) {
    long s = h(a) + h(b) + h(c) + h(d) + h(e) + h(g) + h(m) + h(n);
    long t = a + b - c + (d & e) + (g | m) + (n ^ a) + a * b;
    int u = p + q - r + (p & q) + (q | r) + (r ^ p) + p * q;
    long cnt = 0;
    if (a < b) cnt++;
    if (c >= d) cnt += 2;
    if (p == q) cnt += 4;
    if (r != 7) cnt += 8;
    if (e > 300) cnt += 16;
    if (u < 100000) cnt += 32;
    return s + t + u + cnt + h(s);
}
int main(void) { printf("%ld %ld\n", f(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11), f(100, -2, 3000, 4, 500, 6, -7, 8, 9, 9, 7)); return 0; }
