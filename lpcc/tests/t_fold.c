#include <stdio.h>
#define N (4 * 8 + 2)
enum { A = 3, B = A * 2 };
int main(void) {
    int x = 17, i;
    unsigned u = 100;
    long big = 1L << 40;
    char buf[N * 2];
    printf("%d %d %d %d\n", 2 * 3 + 4, 100 / 7, 100 % 7, -5 / 2);
    printf("%d %d %d\n", 1 << 4, 0xff & 0x3c, 7 ^ 2 | 8);
    printf("%d %d %d %d\n", 3 < 4, 4 < 3, 5 == 5, 5 != 5);
    printf("%d %d %d\n", (int)sizeof(buf), (int)sizeof(int) * 3, B + A);
    printf("%d %d %d\n", x * 8, x * 16 + 1, x * 3);
    printf("%u %u %u\n", u / 4, u % 8, u * 4);
    printf("%d %d\n", -x * 2, ~x + 1);
    printf("%ld %ld\n", big * 2, big / 4);
    printf("%d %d\n", -(-2147483647 - 1) + 0 > 0, 2147483647 + 1 < 0);
    printf("%u %d\n", 4294967295u + 1, (int)(3000000000u * 2));
    for (i = 0; i < 3 * 2; i++) if (i * 2 == 4) printf("hit %d\n", i);
    printf("%d\n", -x - -3);
    return 0;
}
