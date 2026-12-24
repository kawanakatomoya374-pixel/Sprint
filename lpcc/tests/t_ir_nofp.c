#include <stdio.h>
static long g8(long a, long b, long c, long d, long e, long f, long g, long h, long i) { return a + 2*b + 3*c + 4*d + 5*e + 6*f + 7*g + 8*h + 9*i; }
static long id(long x) { return x; }
long many(long n, long a, long b, long c, long d, long e, long f, long g, long h) {
    long s = 0, p = a, q = b, r = c, t = d, u = e, w = f, x = g;
    for (long i = 0; i < n; i++) {
        s += g8(p, q, r, t, u, w, x, h, i) + id(i);
        p += q; q += r; r += t; t += u; u += w; w += x; x += i;
    }
    return s + p + q + r + t + u + w + x;
}
long sum9(long a, long b, long c, long d, long e, long f, long g, long h, long i) { long arr[4] = {a, i, h, g}; return arr[0] + arr[1] * id(arr[2]) + arr[3] + b + c + d + e + f; }
int main(void) {
    printf("%ld\n", many(20, 1, 2, 3, 4, 5, 6, 7, 8));
    printf("%ld\n", sum9(1, 2, 3, 4, 5, 6, 7, 8, 9));
    return 0;
}
