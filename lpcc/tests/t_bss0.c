#include <stdio.h>
int a[100000] = {0}; int b[10] = {}; long c = 0; static char d[300] = {0,}; struct S{int x,y;} s = {0};
int e[3] = {0, 1}, f = 5; double g = 0; double h[4] = {0};
int main(void){ printf("%d %d %ld %d %d %d %d %g %g\n", a[99999], b[9], c, d[299], s.y, e[1], f, g, h[3]); a[7]=1; return a[7]+e[1]; }
