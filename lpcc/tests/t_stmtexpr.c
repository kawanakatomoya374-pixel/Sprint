#include <stdio.h>
#define MAX(a,b) ({ __typeof__(a) _a = (a); __typeof__(b) _b = (b); _a > _b ? _a : _b; })
#define SQ(x) ({ int t = (x); t * t; })
struct P { int a, b; };
static int cnt;
static int next(void) { return ++cnt; }
int f(int n) {
    int s = ({ int t = 0; for (int i = 0; i < n; i++) t += i; t; });
    int v = ({ if (n > 3) s += 100; else s += 1; s * 2; });
    double d = ({ double x = 1.5; x * 2; });
    struct P p = ({ struct P q = {n, n + 1}; q; });
    int e = 0; ({ ; });
    (void)e;
    ({ s++; });
    return s + v + (int)d + p.a + p.b;
}
int main(void) {
    int a = 3, b = 7;
    int sq = SQ(next());
    printf("%d %f %d %d\n", MAX(a, b), MAX(1.5, 0.5), sq, cnt);
    printf("%d %d\n", f(5), f(2));
    printf("%d %d\n", (int)sizeof(({ char c = 1; c; })), ({ int z = 4; z; }) + ({ 5; }));
    char *s = ({ char *q = "hi"; q; });
    printf("%s %d\n", s, 1);
    return 0;
}
