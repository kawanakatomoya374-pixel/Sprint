#include <stdio.h>
#define A1(a) ((a) * 10)
#define A2(a, b) ((a) * 10 + (b))
#define IDX(_1, _2, NAME, ...) NAME
#define A(...) IDX(__VA_ARGS__, A2, A1, x)(__VA_ARGS__)
#define TWICE(f) f
#define SELF(x) x + SELF
static int (SELF)(int v) { return v + 100; }
int main(void) { printf("%d %d %d %d\n", A(3), A(3, 4), TWICE(A1)(7), SELF(1)(2)); return 0; }
