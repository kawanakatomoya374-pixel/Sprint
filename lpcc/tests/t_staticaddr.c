#include <stdio.h>
struct S { int a; long b[4]; char p[16]; char *s; struct { int q; int r; } in; };
static struct S g = {1, {2, 3, 4, 5}, "x", "str", {6, 7}};
struct U { union { struct { int *c; int d; } y; struct { long *z; } n; } data; int t; };
static struct U u[] = {{.t = 1, .data.y = {.c = &(g.a), .d = 2}}, {.data.n = {.z = (long *)&(g.b[1])}}};
static int *p = &(g.in.r);
static char **ps = &(g.s);
static const int th = 0.25 * 1000;
int main(void) { static int h = (1.5 * 3); printf("%d %d %ld %d %s %d %d\n", *u[0].data.y.c, u[0].data.y.d, *u[1].data.n.z, *p, *ps, th, h); return 0; }
