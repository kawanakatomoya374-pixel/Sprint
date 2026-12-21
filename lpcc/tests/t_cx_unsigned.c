#include <stdio.h>
#include <stdint.h>
#include <limits.h>
/* constant expressions on unsigned 64-bit values (OpenSSL's stack.c: SIZE_MAX / sizeof(void *) < INT_MAX) */
static const int max_nodes = SIZE_MAX / sizeof(void *) < INT_MAX ? (int)(SIZE_MAX / sizeof(void *)) : INT_MAX;
static const int a = 18446744073709551615UL / 8 < 2147483647 ? 3 : 4;
static const int b = (~0UL >> 60) == 15;
static const long c = (long)(0xFFFFFFFFFFFFFFFFUL % 10);
static const int d = 0xFFFFFFFFFFFFFFFFUL > 1;
/* a parameter nobody reads must not share a register with a live one */
struct S { int a; void *b; int (*f)(int); long c; };
static int tw(int x) { return x * 2; }
static void g(void *p, void *q, int unused, struct S *s) { printf("%d %ld\n", s->f(s->a), s->c); }
static void (*volatile gp)(void *, void *, int, struct S *) = g;
int main(void) {
    struct S s = {21, 0, tw, 7};
    printf("%d %d %d %ld %d\n", max_nodes, a, b, c, d);
    gp(0, 0, 5, &s);
    return 0;
}
