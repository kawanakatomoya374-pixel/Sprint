#include <stdio.h>
int fill(int n) {
    int a[n];
    int i, t = 0;
    for (i = 0; i < n; i++) a[i] = i * i;
    for (i = 0; i < n; i++) t += a[i];
    return t + (int)sizeof(a);
}
int main(void) {
    int k;
    long tot = 0;
    for (k = 1; k < 2000; k++) { char buf[k * 100]; buf[0] = 1; buf[k * 100 - 1] = 2; tot += buf[0] + buf[k * 100 - 1]; }
    printf("%d %d %ld\n", fill(10), fill(3), tot);
    int m = 5;
    double d[m];
    d[0] = 1.5; d[4] = 2.5;
    printf("%d\n", (int)(d[0] + d[4]));
    return 0;
}
