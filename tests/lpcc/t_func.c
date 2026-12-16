#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
typedef int (*binop)(int, int);
int add(int a, int b) { return a + b; }
int mul(int a, int b) { return a * b; }
int apply(binop f, int a, int b) { return f(a, b); }
int fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }
long gcd(long a, long b) { return b ? gcd(b, a % b) : a; }
int table[4] = {1, 2, 3, 4};
const char *names[] = {"zero", "one", "two"};
int total(int n, ...) {
    va_list ap;
    int s = 0, i;
    va_start(ap, n);
    for (i = 0; i < n; i++) s += va_arg(ap, int);
    va_end(ap);
    return s;
}
int main(void) {
    binop ops[2];
    int *h;
    ops[0] = add; ops[1] = mul;
    printf("%d %d\n", apply(ops[0], 3, 4), apply(ops[1], 3, 4));
    printf("%d %ld\n", fact(10), gcd(1071, 462));
    printf("%s %s\n", names[1], names[2]);
    printf("%d\n", total(4, 1, 2, 3, 4));
    h = malloc(10 * sizeof(int));
    for (int i = 0; i < 10; i++) h[i] = i * i;
    printf("%d %d\n", h[9], table[3]);
    printf("%d %d\n", atoi("  -123"), abs(-7));
    return 0;
}
