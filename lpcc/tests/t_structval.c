#include <stdio.h>
typedef struct { int x, y; } P;                    /* 8 bytes, INTEGER */
typedef struct { long a, b; } L;                   /* 16 bytes, INTEGER INTEGER */
typedef struct { double x, y; } D;                 /* SSE SSE */
typedef struct { long n; double d; } M;            /* INTEGER SSE */
typedef struct { char c[3]; } T;                   /* 3 bytes */
typedef struct { long a, b, c, d; } Big;           /* MEMORY */
typedef struct { int v[5]; } F;                    /* 20 bytes, MEMORY */
static P mkp(int x, int y) { P p; p.x = x; p.y = y; return p; }
static int sump(P p) { return p.x * 10 + p.y; }
static L mkl(long a, long b) { L l = {a, b}; return l; }
static long sml(L l, long k) { return l.a * k + l.b; }
static D mkd(double x, double y) { D d = {x, y}; return d; }
static double sumd(D d) { return d.x * 2 + d.y; }
static M mkm(long n, double d) { M m; m.n = n; m.d = d; return m; }
static double sumM(M m) { return m.n + m.d; }
static T mkt(char a, char b, char c) { T t; t.c[0] = a; t.c[1] = b; t.c[2] = c; return t; }
static int sumt(T t) { return t.c[0] * 100 + t.c[1] * 10 + t.c[2]; }
static Big mkbig(long s) { Big b = {s, s + 1, s + 2, s + 3}; return b; }
static long sumbig(Big b) { return b.a + b.b * 2 + b.c * 3 + b.d * 4; }
static F mkf(int s) { F f; for (int i = 0; i < 5; i++) f.v[i] = s + i; return f; }
static int sumf(F f, int k) { int t = 0; for (int i = 0; i < 5; i++) t += f.v[i] * k; return t; }
static long many(long a, long b, long c, long d, long e, long f, long g, long h) { return a + 2*b + 3*c + 4*d + 5*e + 6*f + 7*g + 8*h; }
static long mixed(P p, double x, L l, Big bg, int k) { return p.x + p.y + (long)x + l.a + l.b + bg.d + k; }
int main(void) {
    P p = mkp(3, 4);
    printf("%d %d\n", sump(p), sump(mkp(5, 6)));
    L l = mkl(7, 8);
    printf("%ld %ld\n", sml(l, 3), sml(mkl(1, 2), 10));
    D d = mkd(1.5, 2.25);
    printf("%.2f %.2f\n", sumd(d), sumd(mkd(10, 1)));
    M m = mkm(5, 0.5);
    printf("%.2f %.2f\n", sumM(m), sumM(mkm(1, 1.25)));
    T t = mkt(1, 2, 3);
    printf("%d %d\n", sumt(t), sumt(mkt(4, 5, 6)));
    Big b = mkbig(10);
    printf("%ld %ld\n", sumbig(b), sumbig(mkbig(1)));
    F f = mkf(1);
    printf("%d %d\n", sumf(f, 2), sumf(mkf(10), 1));
    printf("%ld\n", many(1, 2, 3, 4, 5, 6, 7, 8));
    printf("%ld\n", mixed(p, 2.7, l, b, 100));
    P q = p; q.x = 99;
    P r = mkp(q.x, p.y);
    printf("%d %d %d %d\n", p.x, q.x, r.x, r.y);
    return 0;
}
