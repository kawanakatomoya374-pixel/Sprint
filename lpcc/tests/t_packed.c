#include <stdio.h>
#include <stddef.h>
struct a { char c; int i; long l; } __attribute__((packed));
struct __attribute__((__packed__)) b { short n; short m; char f; char buf[]; };
typedef struct { unsigned u; long v; } __attribute__((packed)) ev;
struct c { char x; int y __attribute__((packed)); short z; };
struct d { char c; struct a in; } __attribute__((packed, aligned(4)));
struct e { char c; int i; };
int main(void) {
    ev v[3];
    for (int k = 0; k < 3; k++) { v[k].u = k; v[k].v = 100 + k; }
    struct a x = {1, 2, 3}, *p = &x;
    p->i += 5;
    printf("%zu %zu %zu %zu %zu %zu\n", sizeof(struct a), sizeof(struct b), sizeof(ev), sizeof(struct c), sizeof(struct d), sizeof(struct e));
    printf("%zu %zu %zu %zu %zu\n", offsetof(struct a, l), offsetof(struct b, buf), offsetof(ev, v), offsetof(struct c, z), offsetof(struct d, in));
    printf("%d %d %ld %u %ld\n", x.c, p->i, x.l, v[2].u, v[2].v);
    return 0;
}
