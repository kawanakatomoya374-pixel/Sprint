/* tests of x % 2^n, shifts and rotates by a variable, division */
#include <stdio.h>
#include <limits.h>
static int f(int x) { return (x % 8 == 0) + 2 * (x % 2 == 1) + 4 * (x % 2 == -1) + 8 * (x % 4 != 0) + 16 * (x % 16 == 5) + 32 * !(x % 4) + 64 * (x % 4 == 4) + (x % 32 ? 128 : 0); }
static int g(long x) { int r = 0; if (x % 8 == 0) r = 1; if (x % 2) r += 2; if (x % 4 == 1) r += 4; if (!(x % 1024)) r += 8; return r; }
static int h(int x) { int y = x % 4; x = 3; return (y == 0) + x; }
static unsigned rl(unsigned x, int n) { return x << n | x >> (32 - n); }
static unsigned rr(unsigned x, unsigned n) { return x >> n | x << (32 - n); }
static unsigned rm(unsigned x, unsigned n) { return x << (n & 31) | x >> (-n & 31); }
static unsigned long rl8(unsigned long x, int n) { return x << n | x >> (64 - n); }
static unsigned no(unsigned x, int n) { return x << n | x >> (31 - n); }
static int gcd(int a, int b) { while (b) { int t = a % b; a = b; b = t; } return a; }
static long mix(long a, long b, int s) { return (a / b << s) + (a % b >> s) + (100 - a) - ((unsigned long)a / (unsigned long)(b * b + 1) << (s & 7)); }
static int all(int a, int b, int c, int d, int e, int n) { return (a << n) + (b >> n) + c / (d | 1) + d % (e | 1) + (e << c % 5) + (7 - n); }
int main(void) {
    unsigned s = 0;
    int v[] = {0, 1, -1, 2, -2, 4, -4, 5, -5, 8, 21, -21, 37, 1024, -1024, INT_MAX, INT_MIN, INT_MIN + 1};
    for (int i = 0; i < 18; i++) printf("%d:%d,%d,%d ", v[i], f(v[i]), g(v[i] * 3L), h(v[i]));
    for (int n = 1; n < 31; n++) s = s * 31 + rl(s + 0x12345678u, n) + rr(s ^ 0x9abcdef0u, (unsigned)n) + rm(s, (unsigned)n) + (unsigned)rl8(s * 0x100000001UL, n) + no(s, n);
    printf("\n%x %x %x\n", s, rm(s, 0), rm(s, 32));
    printf("%d %d %ld %ld %d\n", gcd(461952, 116298), gcd(-48, 36), mix(1234567, -89, 3), mix(-99999, 7, 1), all(9, -77, 1234, 10, 3, 4));
    return 0;
}
