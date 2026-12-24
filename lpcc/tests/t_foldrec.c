/* a folded constant (1 << 19) must leave nothing behind that a later instruction at the same code offset picks up */
#include <stdio.h>
#define K (1<<19)
struct n { unsigned int flags; unsigned char nonce[8]; };
static void h(unsigned *a) { (void)a; }
static void h3(char *a, unsigned *b, char *c) { (void)a; (void)b; (void)c; }
static unsigned f(struct n *p, int v, ...) {          /* variadic: not compiled through the IR */
    char x[4];
    h(&p->flags); p->flags &= ~(unsigned int)K;
    if (v) return 0;
    h3(x, &p->flags, x); p->flags &= ~(unsigned)(1 << 19);
    return p->flags;
}
int main(void) { struct n a = {0x98286, {0}}; printf("%x\n", f(&a, 0)); return 0; }
