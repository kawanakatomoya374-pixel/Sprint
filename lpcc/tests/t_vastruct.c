#include <stdio.h>
#include <stdarg.h>
struct P { long a, b; };
struct B { long a, b, c; };
long f(int n, ...) {
    va_list ap;
    va_start(ap, n);
    long t = 0;
    int i;
    for (i = 0; i < n; i++) {
        struct P p = va_arg(ap, struct P);
        struct B b = va_arg(ap, struct B);
        t += p.a * 100 + p.b + b.a + b.b + b.c;
    }
    va_end(ap);
    return t;
}
int main(void) {
    struct P p = {1, 2}, q = {3, 4};
    struct B b = {10, 20, 30}, c = {1, 1, 1};
    printf("%ld\n", f(2, p, b, q, c));
    return 0;
}
