/* a name declared volatile in one place does not take the others along; a volatile object keeps every access */
#include <stdio.h>
static volatile int flag;
struct S { int a; volatile int b; void (*f)(volatile int *a); };
static void clr(volatile int *p, int n) { while (n--) *p++ = 0; }
static volatile int *where(int k) { return &flag + k; }
static int plain(const unsigned char *p, int x) { int y = p[0] + p[0]; return y * x + p[0]; }
static int spin(void) { int n = 0; flag = 3; while (flag) { n++; flag = flag - 1; } return n; }
static int viaptr(struct S *s) { s->a = 1; s->b = 2; s->b = 3; return s->a + s->b; }
int main(void) {
    int v[4] = {1, 2, 3, 4};
    unsigned char c[2] = {7, 9};
    volatile int loc = 5;
    struct S s = {0};
    clr(v, 3);
    *where(0) = 9;
    loc += flag;
    printf("%d %d %d %d %d %d\n", v[2], v[3], loc, plain(c, 3), spin(), viaptr(&s));
    return 0;
}
