#include <stdio.h>
struct F { unsigned a : 3; int b : 5; unsigned c : 1; unsigned d : 20; char e; int f : 7; };
struct G { int x : 4; int : 0; int y : 4; };
struct A { int id; union { int i; float f; }; struct { short lo, hi; }; };
union U { unsigned v; struct { unsigned x : 8, y : 8, z : 16; } p; };
int main(void) {
    struct F s = {0};
    s.a = 5; s.b = -3; s.c = 1; s.d = 123456; s.e = 'z'; s.f = -40;
    printf("%d %d %d %d %c %d\n", s.a, s.b, s.c, s.d, s.e, s.f);
    s.a += 4; s.b *= 2; s.d--; ++s.f; s.c ^= 1;
    printf("%d %d %d %d %d\n", s.a, s.b, s.c, s.d, s.f);
    printf("%d\n", (int)sizeof(struct F));
    s.b = 20;
    printf("%d\n", s.b);
    struct G g;
    g.x = 7; g.y = -2;
    printf("%d %d %d\n", g.x, g.y, (int)sizeof(struct G));
    struct A a;
    a.id = 1; a.i = 0x12345678; a.lo = 3; a.hi = 4;
    printf("%d %x %d %d %d\n", a.id, a.i, a.lo, a.hi, (int)sizeof a);
    union U u;
    u.v = 0x00ABCDEF;
    printf("%x %x %x\n", u.p.x, u.p.y, u.p.z);
    int n = s.a + s.b;
    printf("%d\n", n);
    return 0;
}
