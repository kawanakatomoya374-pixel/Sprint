#include <stdio.h>
extern int atoi(const char *);
static int cb(int x) { return x * 3 + 1; }
long f(int *p, int n) {
    int c = 0, a = 1, b = 2, d = 3, e = 4, g = 5, h = 6, m = 7, k = 8;
    long L = 0, M = 9;
    for (int i = 0; i < n; i++) {
        c++; a += p[i]; b ^= a; d += b; e -= d; g ^= e; h += g; m |= h & 255; k &= ~m | 7;
        L += i; M -= a; L ^= 1000000; M += 100000L * 100000;
        if (p[i] == 7) c += cb(i);
    }
    return c + a + b + d + e + g + h + m + k + L + M;
}
int main(void) {
    int p[50];
    for (int i = 0; i < 50; i++) p[i] = i % 9;
    printf("%ld\n%ld\n", f(p, 50), f(p, 3));
    return 0;
}
