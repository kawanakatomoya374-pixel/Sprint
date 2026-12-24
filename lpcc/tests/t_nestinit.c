#include <stdio.h>
struct P { const char *k; unsigned t; void *d; unsigned long n, r; };
#define END { 0, 0, 0, 0, 0 }
struct Q { int a; struct { short x, y; } in; int b[3]; };
int use(struct P *p, int n) { int t = 0; for (int i = 0; i < n; i++) t += (int)p[i].t + (int)p[i].n + (p[i].k ? p[i].k[0] : 0); return t; }
int f(int z) {
    struct P ps[] = { END, END, { "kx", 3, 0, (unsigned long)z, 9 } };
    struct P q[4] = { { "a", 1, 0, 2, 3 }, END };
    struct Q c = { z, { 7, 8 }, { 1, 2 } };
    int m[2][3] = { { 1, 2, 3 }, { 4, 5 } };
    return use(ps, 3) + use(q, 4) + c.a + c.in.x + c.in.y + c.b[0] + c.b[1] + c.b[2] + m[0][2] + m[1][1] + m[1][2];
}
int main(void) { printf("%d %d\n", f(5), f(100)); return 0; }
