/* tests of volatile by statement: every access is made, the rest of the function is optimised */
#include <stdio.h>
#include <string.h>
typedef volatile int vint;
struct S { volatile int trap; int n; double d; vint arr[4]; };
static int plain, other;
static volatile int vg; vint vh; static volatile unsigned char vb[8];
static int f(struct S *s, int k) { int t = s->trap, r = 0; for (int i = 0; i < k; i++) { plain += i; r += plain; if (t) { r ^= 5; t = s->trap; } s->n += r; } return r + s->n; }
static double num(int tag, double x, long y, int *ok) { double n; int o = tag == 1 ? (n = x, 1) : tag == 2 ? (n = (double)y, 1) : 0; vg++; *ok = o; if (o) return n * 2; return -1; }
static int twice(void) { int a = vg; int b = vg; vg; (void)vh; vg = 1; vg = 1; vg = 2; return a + b + vg; }
static int loc(int n) { volatile int x = n; int y = 3, *p = &y; *p += x; x++; x++; *p += x; return y * 100 + x; }
static int arr(void) { volatile int a[4] = {1, 2, 3, 4}; int s = 0; for (int i = 0; i < 4; i++) { a[i] *= 2; s += a[i]; } vb[0] = 0x12; vb[1] = 0x34; return s + (vb[0] | vb[1] << 8); }
static void str(struct S *q) { *q = (struct S){ .trap = 7, .n = plain, .d = 1.5, .arr = {1, 2, vg, 4} }; q->arr[1]++; memset((void *)vb, 5, 4); }
static int wait_(volatile int *p, int n) { while (*p < n) (*p)++; do { other++; } while (other < 5); for (*p = 0; *p < 3; ++*p) other += 2; return *p + other; }
int main(void) {
    struct S s = { 1, 2, 3, {0} };
    int r = f(&s, 5); printf("%d %d %d\n", r, s.n, plain);
    s.trap = 0; r = f(&s, 5); printf("%d\n", r);
    int o; double d = num(1, 2.5, 7, &o); printf("%.1f %d ", d, o); d = num(2, 2.5, 7, &o); printf("%.1f %d ", d, o); d = num(3, 2.5, 7, &o); printf("%.1f %d %d\n", d, o, vg);
    r = twice(); printf("%d %d %d\n", r, loc(5), arr());
    str(&s); printf("%d %d %.1f %d %d %d %d\n", s.trap, s.n, s.d, s.arr[0], s.arr[1], s.arr[2], vb[3] + vb[4]);
    int w = 1; r = wait_(&w, 9); printf("%d %d %d\n", r, w, other);
    return 0;
}
