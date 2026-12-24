/* a goto to a loop head must not skip hoisted code; typeof(expr) over IR locals */
#include <stdio.h>
struct S { int n; short b[4]; };
static int sink(int *p, int k) { *p += k; return *p; }
__attribute__((noinline)) int g(int c, struct S *q) {
    int acc = 0, i = 0, m;
    __typeof__(q->b[1]) t = (__typeof__(q->b[1]))7;
    if (c) goto head;                 /* enters at the head, past any preheader */
    acc = 1;
head:
    m = 0;
    while (i < 5) {
        acc += sink(&m, i + t) + (int)sizeof(__typeof__(q->b));
        i++;
    }
    return acc;
}
int main(void) { struct S s = {1, {1, 2, 3, 4}}; printf("%d %d\n", g(0, &s), g(1, &s)); return 0; }
