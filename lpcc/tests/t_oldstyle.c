#include <stdio.h>
typedef unsigned long size_type;
static int add();
static int add(a, b, p)
    int a;
    char *p, b;
{
    return a + b + p[0];
}
double half(x) float x; { return x / 2; }
long sum(n, v) size_type n; long v[]; { long s = 0; while (n) s += v[--n]; return s; }
int implicit(a, b) { return a - b; }
int main(void) { long v[3] = {1, 2, 3}; char s[] = "A"; printf("%d %g %ld %d\n", add(1, 2, s), half(5.0f), sum((size_type)3, v), implicit(9, 4)); return 0; }
