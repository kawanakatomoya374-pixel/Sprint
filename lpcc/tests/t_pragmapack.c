#include <stdio.h>
#include <stddef.h>
struct a { char c; int i; long l; };
#pragma pack(1)
struct b { char c; int i; long l; };
#pragma pack(2)
struct c { char c; int i; long l; };
#pragma pack()
struct d { char c; int i; };
#pragma pack(push, 1)
struct e { char c; long l; };
#pragma pack(push, 4)
struct f { char c; long l; };
#pragma pack(pop)
struct g { short s; long l; };
#pragma pack(pop)
struct h { short s; long l; };
#define N 3
int main(void) {
    struct b v[N];
    for (int k = 0; k < N; k++) { v[k].c = k; v[k].i = 10 * k; v[k].l = 100 * k; }
#define S(t) printf("%zu %zu; ", sizeof(struct t), _Alignof(struct t))
    S(a); S(b); S(c); S(d); S(e); S(f); S(g); S(h);
    printf("\n%zu %zu %d %d %ld\n", offsetof(struct b, l), offsetof(struct f, l), v[2].c, v[2].i, v[2].l);
    return 0;
}
