#include <stdio.h>
#include <stdarg.h>
double sq(double x) { return x * x; }
float half(float x) { return x / 2; }
double mix(int a, double b, long c, float d, double e, int f, double g, int h, double i, int j, double k) {
    return a + b + c + d + e + f + g + h + i + j + k;
}
double sum(int n, ...) {
    va_list ap;
    va_start(ap, n);
    double t = 0;
    int i;
    for (i = 0; i < n; i++) t += va_arg(ap, double);
    va_end(ap);
    return t;
}
double gd = 2.5;
float arr[3] = {1.5f, -2.25f, 4};
int main(void) {
    double a = 3.0, b = 4.5;
    float f = 1.25f;
    int i = 7;
    printf("%d\n", (int)(a * b * 100));
    printf("%d\n", (int)(sq(a) + sq(b)));
    printf("%d\n", (int)(half(f) * 1000));
    printf("%d\n", (int)(mix(1, 2.5, 3, 4.5f, 5.5, 6, 7.5, 8, 9.5, 10, 11.5) * 10));
    printf("%d\n", (int)sum(4, 1.5, 2.5, 3.0, 4.0));
    printf("%d\n", a < b);
    printf("%d %d %d\n", a > b, a <= 3.0, b >= 4.5);
    printf("%d\n", (int)(gd * 2 + arr[0] + arr[1] + arr[2]));
    a += 1; a *= 2; b -= 0.5; i += 2.9;
    printf("%d %d %d\n", (int)a, (int)b, i);
    a++; --b;
    printf("%d %d\n", (int)a, (int)b);
    printf("%d\n", (int)(i ? 1.5 : 2));
    printf("%d\n", (int)(-a));
    printf("%d\n", (long)3e9 / 1000);
    unsigned long big = 18446744073709551615UL;
    printf("%d\n", (int)((double)big / 1e18));
    printf("%d\n", a ? 1 : 0);
    printf("%d\n", (int)(10 / 4.0 * 100));
    printf("%f %.2f %8.3f %.0f\n", 3.14159, 2.5, -1.0625, 7.5);
    printf("%.3f\n", sq(1.1) + half(3));
    printf("%e %.2e %g %g %g %g\n", 12345.678, 0.000123, 0.0001, 100000.0, 1234567.0, 2.5);
    printf("%G %E %10.4g|\n", 1e-10, 5.0, 3.14159265);
    return 0;
}
