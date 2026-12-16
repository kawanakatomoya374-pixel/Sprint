#include <stdio.h>
struct P { int x, y; };
struct Q { long a, b, c; };
struct D { double x, y; };
struct M { int i; double d; };
struct S { char c; short s; };
struct P addp(struct P a, struct P b) { struct P r; r.x = a.x + b.x; r.y = a.y + b.y; return r; }
struct Q mkq(long a) { struct Q q; q.a = a; q.b = a * 2; q.c = a * 3; return q; }
long sumq(struct Q q, int k) { return q.a + q.b + q.c + k; }
struct D scale(struct D d, double f) { d.x *= f; d.y *= f; return d; }
double mdot(struct M m, struct D d) { return m.i * d.x + m.d * d.y; }
struct M mm(int i, double d) { struct M m; m.i = i; m.d = d; return m; }
int sm(struct S s) { return s.c + s.s; }
int many(struct P a, struct P b, struct P c, struct P d, struct P e, struct P f, struct P g) {
    return a.x + b.x + c.x + d.x + e.x + f.x + g.x + g.y;
}
int main(void) {
    struct P a = {1, 2}, b = {10, 20};
    struct P c = addp(a, b);
    printf("%d %d\n", c.x, c.y);
    struct Q q = mkq(5);
    printf("%ld %ld %ld %ld\n", q.a, q.b, q.c, sumq(q, 7));
    struct D d = {1.5, 2.5};
    struct D e = scale(d, 2.0);
    printf("%d %d\n", (int)(e.x * 10), (int)(e.y * 10));
    struct M m = mm(3, 0.5);
    printf("%d %d\n", m.i, (int)(mdot(m, d) * 100));
    struct S s = {3, 400};
    printf("%d\n", sm(s));
    printf("%d\n", many(a, b, c, a, b, c, b));
    printf("%d\n", addp(addp(a, b), mkq(1).a == 1 ? a : b).y);
    return 0;
}
