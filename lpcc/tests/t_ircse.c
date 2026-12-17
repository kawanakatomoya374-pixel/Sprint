#include <stdio.h>
/* two loads of the same cell in one block: the second becomes a copy of the first, which must stay alive for its other use */
struct S { long a, b; };
long f(struct S *p, int k) {
    long x = p->a;
    long y = p->a;
    if (k) return x + y * 3;
    return x - y + p->b;
}
int main(void) {
    struct S s = { 5, 7 };
    printf("%ld %ld\n", f(&s, 1), f(&s, 0));
    return 0;
}
