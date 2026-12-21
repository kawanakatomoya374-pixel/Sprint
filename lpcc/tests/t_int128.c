#include <stdio.h>
/* __int128: arithmetic, comparison, shifts, division, calls, memory */
typedef unsigned __int128 u128;
typedef __int128 i128;
typedef unsigned long u64;
static u64 mulhi(u64 a, u64 b) { return (u64)(((u128)a * b) >> 64); }
static u64 mullo(u64 a, u64 b) { u128 t = (u128)a * b; return (u64)t; }
static void show(const char *s, u128 x) { printf("%s %016lx%016lx\n", s, (u64)(x >> 64), (u64)x); }
int main(void) {
    u64 a = 0xfedcba9876543210UL, b = 0x123456789abcdef1UL;
    printf("%lx %lx\n", mulhi(a, b), mullo(a, b));
    u128 x = ((u128)a << 64) | b, y = ((u128)b << 64) | a;
    show("add", x + y); show("sub", x - y); show("mul", x * y);
    show("and", x & y); show("or", x | y); show("xor", x ^ y);
    show("shl5", x << 5); show("shr70", x >> 70); show("shr3", x >> 3); show("shl64", x << 64); show("shl100", x << 100);
    printf("%d %d %d %d %d %d\n", x < y, x > y, x <= y, x >= y, x == y, x != y);
    i128 s = -(i128)a, t = (i128)b;
    printf("%d %d\n", s < t, s > t);
    show("sneg", (u128)s); show("sar3", (u128)(s >> 3)); show("sar90", (u128)(s >> 90));
    show("neg", -x); show("not", ~x);
    i128 acc = 0; for (int i = 0; i < 10; i++) { acc += (i128)i * a; acc -= 3; }
    show("acc", (u128)acc);
    u128 c = 5; c *= 7; c += a; c <<= 2; show("cmp", c);
    if (x) puts("nz"); if (!(x - x)) puts("zero");
    u64 lo = x; int small = (int)(x >> 100); printf("%lx %d\n", lo, small);
    static u128 g; g = x; g += 1; show("g", g);
    u128 arr[3]; arr[1] = x; arr[2] = arr[1] * 3; show("arr", arr[2]);
    return 0;
}
