#include <stdio.h>
#include <string.h>
#include <alloca.h>
struct s { char *p; };
static long f(int n, long a, long b, long c) { return n + a * 100 + b * 10000 + c * 1000000; }
static int run(int n) {
    int local = n * 7;
    char *p = alloca(n + 1), *q[2];
    struct s st, *sp = &st;
    memset(p, 'a', n); p[n] = 0;
    q[n & 1] = alloca(40); strcpy(q[n & 1], "hello");
    sp->p = alloca(n); memset(sp->p, 'z', n);
    long r = f(local, 2, (long)strlen((char *)alloca(8 + 0 * n) == 0 ? "" : "abc"), 4);
    printf("%d %zu %s %c %ld %d\n", n, strlen(p), q[n & 1], sp->p[n - 1], r, local);
    return (int)strlen(p);
}
int main(void) { int s = 0; for (int i = 1; i < 2000; i += 333) s += run(i); printf("%d\n", s); return 0; }
