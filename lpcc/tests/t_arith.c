#include <stdio.h>
int main(void) {
    int a = 17, b = 5;
    unsigned u = 4000000000u;
    long l = 1L << 40;
    char c = 200;
    unsigned char uc = 200;
    short s = -3;
    printf("%d %d %d %d %d\n", a + b, a - b, a * b, a / b, a % b);
    printf("%d %d %d\n", -a / b, -a % b, a / -b);
    printf("%u %u\n", u + 500000000u, u / 3u);
    printf("%ld %ld\n", l, l >> 3);
    printf("%d %d %d\n", c, uc, s);
    printf("%d %d %d %d\n", a & b, a | b, a ^ b, ~a);
    printf("%d %d %d\n", a << 3, a >> 2, -a >> 1);
    printf("%d %d %d\n", a < b, a > b, a <= 17);
    printf("%d %d %d\n", a >= 18, a == 17, a != 17);
    printf("%d %d %d\n", !a, !0, a && b);
    printf("%d\n", (a > b) ? 100 : 200);
    printf("%d\n", (unsigned char)(a * 20));
    printf("%d\n", (char)130);
    printf("%u\n", (unsigned)-1);
    printf("%d\n", -1 < 0u);
    a += 3; a -= 1; a *= 2; a /= 3; a %= 7; a <<= 2; a >>= 1; a |= 8; a &= 12; a ^= 5;
    printf("%d\n", a);
    int i = 5;
    printf("%d ", i++); printf("%d ", ++i); printf("%d ", i--); printf("%d\n", --i);
    return 0;
}
