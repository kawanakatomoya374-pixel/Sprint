#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <float.h>
typedef struct { long double x; int k; } P;
P mk(long double x, int k) { P p; p.x = x; p.k = k; return p; }
int main(void) {
    long double v = strtold("12.5", 0);
    printf("%Lf %Lf %Lf\n", v, sqrtl(v * v), fabsl(-v));
    P p = mk(3.25L, 7);
    printf("%Lf %d %d\n", p.x, p.k, (int)_Alignof(long double));
    long double arr[4]; for (int i = 0; i < 4; i++) arr[i] = i * 0.5L;
    long double s = 0; for (int i = 0; i < 4; i++) s += arr[i];
    printf("%Lg %Le\n", s, s);
    printf("%d\n", (int)sizeof(arr));
    return 0;
}
