#include <stdio.h>
long f8(long a, long b, long c, long d, long e, long f, long g, long h) {
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h;
}
int g9(int a, int b, int c, int d, int e, int f, int g, int h, int i) { return a - b + c - d + e - f + g - h + i; }
typedef int (*fp9)(int, int, int, int, int, int, int, int, int);
int main(void) {
    fp9 p = g9;
    printf("%ld\n", f8(1, 2, 3, 4, 5, 6, 7, 8));
    printf("%d\n", g9(1, 2, 3, 4, 5, 6, 7, 8, 9));
    printf("%d\n", p(9, 8, 7, 6, 5, 4, 3, 2, 1));
    printf("%d %d %d %d %d %d %d %d\n", 1, 2, 3, 4, 5, 6, 7, 8);
    return 0;
}
