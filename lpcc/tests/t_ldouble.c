#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

struct S { char c; long double v; int tail; };
static long double g1 = 2.5L;
static long double garr[3] = {1.0L, 2.5, 3};
static struct S gs = {1, 7.25L, 9};

static long double twice(long double a) { return a * 2; }
static long double addmix(int n, long double a, double b, long double c) { return a + b + c + n; }
static double tod(long double a) { return (double)a; }

static long double vsum(int n, ...) {
    va_list ap;
    va_start(ap, n);
    long double s = 0;
    for (int i = 0; i < n; i++) s += va_arg(ap, long double);
    va_end(ap);
    return s;
}

int main(void) {
    long double a = 1.5L, b = 2, c;
    c = a + b;
    printf("%d %d %d\n", (int)sizeof(long double), (int)sizeof(struct S), (int)((char *)&gs.v - (char *)&gs));
    printf("%f\n", (double)c);
    printf("%Lf\n", c);
    printf("%.3Lf %Lg\n", c * 3, a / b);
    c += 10; c -= 1; c *= 2; c /= 4;
    printf("%Lf\n", c);
    c++; ++c; c--;
    printf("%Lf\n", c);
    printf("%d %d %d\n", a < b, a == 1.5, b != 2);
    printf("%Lf %Lf %Lf\n", g1, garr[1], garr[2]);
    printf("%Lf %d\n", gs.v, gs.tail);
    printf("%Lf\n", twice(21.0L));
    printf("%Lf\n", addmix(1, 2.0L, 3.0, 4.5L));
    printf("%f\n", tod(9.75L));
    printf("%Lf\n", vsum(3, 1.0L, 2.0L, 3.5L));
    long double *p = garr;
    p[0] = p[1] + p[2];
    printf("%Lf\n", garr[0]);
    long double d = a;           /* copy */
    printf("%Lf\n", d);
    int i = (int)(a * 4);
    long l = (long)b;
    printf("%d %ld\n", i, l);
    long double e = (long double)7 / 2;
    printf("%Lf\n", e);
    printf("%Lf\n", a > b ? a : b);
    return 0;
}
