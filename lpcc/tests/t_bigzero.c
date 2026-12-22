#include <stdio.h>
#include <string.h>
struct F { unsigned a : 3; int b : 5; unsigned c : 9; const char *p; unsigned d : 1; long n; };
int big(int k) {
    int x1 = k + 1, x2 = k + 2, x3 = k + 3, x4 = k + 4, x5 = k + 5, x6 = k + 6, x7 = k + 7, x8 = k + 8;
    char host[1025] = "";
    char odd[1031] = "ab";
    int arr[300] = { 1, 2, 3 };
    int s = 0;
    for (int i = 0; i < 1025; i++) s += host[i];
    for (int i = 0; i < 1031; i++) s += odd[i];
    for (int i = 0; i < 300; i++) s += arr[i];
    return s + x1 + x2 * x3 + x4 * x5 + x6 * x7 + x8;
}
int bits(int k) {
    struct F f = { 0, };
    struct F g = { 5, -3, k, "q", 1, 77 };
    return (int)(f.a + f.c + f.n) + (int)g.a * 1000000 + g.b * 10000 + (int)g.c * 10 + g.p[0] + (int)g.d + (int)g.n;
}
int main(void) {
    char junk[4096];
    memset(junk, 7, sizeof junk);
    int a = big(10);
    int b = bits(300);
    printf("%d %d %d\n", a, b, junk[100]);
    return 0;
}
