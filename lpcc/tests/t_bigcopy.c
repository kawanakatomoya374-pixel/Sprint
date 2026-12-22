#include <stdio.h>
#include <string.h>
struct Big { char tag; int a[75]; char tail[7]; short s; };      /* 307+ bytes, odd size */
struct Huge { long v[300]; char c; };
static struct Big mk(int k) { struct Big b; memset(&b, 0, sizeof b); b.tag = 'x'; for (int i = 0; i < 75; i++) b.a[i] = i * k; memcpy(b.tail, "abcdef", 7); b.s = (short)k; return b; }
int dup(struct Big *dst, struct Big *src) { *dst = *src; return dst->a[74] + dst->s + dst->tail[2]; }
int swap(struct Big *x, struct Big *y) { struct Big t = *x; *x = *y; *y = t; return x->a[10] - y->a[10]; }
int huge(struct Huge *p, struct Huge *q, int n) { int r = 0; for (int i = 0; i < n; i++) { *q = *p; r += (int)q->v[i + 5] + q->c; p->v[i + 5]++; } return r; }
int main(void) {
    struct Big a = mk(3), b = mk(5), c;
    struct Huge h, g;
    memset(&h, 1, sizeof h); h.v[7] = 99; h.c = 4;
    int r1 = dup(&c, &a);
    int r2 = dup(&a, &b);
    int r3 = swap(&a, &c);
    printf("%d %d %d\n", r1, r2, r3);
    printf("%d %d %d %c %s\n", c.a[74], a.s, b.a[3], a.tag, a.tail);
    printf("%d\n", huge(&h, &g, 5));
    return 0;
}
