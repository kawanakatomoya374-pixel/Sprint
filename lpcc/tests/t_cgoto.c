/* computed goto: tables of labels, labels as values, loops made of indirect jumps */
#include <stdio.h>
#include <stddef.h>
static int run(const unsigned char *p, int x) {
    static const void *const t[] = {&&a, &&b, &&c, &&d};
#define N goto *t[*p++]
    N;
a:  x += 3; N;
b:  x *= 2; if (x > 1000) x %= 1000; N;
c:  { int i; for (i = 0; i < 3; i++) x ^= i; } N;
d:  return x;
}
static double fp(const char *s, double v) {            /* values of both kinds live over every jump */
    static void *t[256];
    int n = 0; double w = 1;
    if (!t[0]) { for (int i = 0; i < 256; i++) t[i] = &&other; t['+'] = &&add; t['*'] = &&mul; t[0] = &&end; }
    goto *t[(unsigned char)*s];
add: v += w; w += .5; n++; goto *t[(unsigned char)*++s];
mul: v *= w; n += 2; goto *t[(unsigned char)*++s];
other: w = -w; printf("%c%d ", *s, n); goto *t[(unsigned char)*++s];
end: return v + n;
}
static int rel(int k) {                                /* differences of labels */
    static const int off[] = { 0, 1, 2 };
    void *base[] = { &&x, &&y, &&z };
    ptrdiff_t d = (char *)base[off[k]] - (char *)&&x;
    goto *(void *)((char *)&&x + d);
x:  return 10;
y:  return 20;
z:  return 30;
}
static int cond(int k) { void *p = k > 1 && k < 5 ? &&in : &&out; if (p == &&in && k != 3) goto *p; if (k == 3) return -3; goto *p; in: return 1; out: return 0; }
int main(void) {
    static unsigned char q[3001];
    for (int i = 0; i < 3000; i++) q[i] = (i * 7 + i / 3) % 3;
    q[3000] = 3;
    long s = 0;
    for (int i = 0; i < 200; i++) s += run(q, i);
    void *z = &&e;
    goto *z;
f:  printf("f\n");
    printf("%.3f\n", fp("++*x+*y*", 2));
    printf("%d %d %d\n", rel(0), rel(1), rel(2));
    for (int k = 0; k < 7; k++) printf("%d ", cond(k));
    printf("\n");
    return 0;
e:  printf("%ld\n", s);
    z = &&f;
    goto *z;
}
