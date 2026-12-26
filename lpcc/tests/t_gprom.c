/* tests of globals kept in registers over a loop, jump threading, one load for c ? p->x : p->y, tail and self calls */
#include <stdio.h>
#include <string.h>
static struct { int a, b; long n; signed char c; unsigned char u; short s; unsigned short us; int t[16]; float f; double d; } G;
int cnt; static unsigned hist[8]; static const int ro = 7; long glong; static int pair[2];
static void run(int n, const unsigned char *p) {
    for (int i = 0; i < n; i++) { G.a += p[i]; G.b ^= G.a; G.n += G.b & 15; G.c += (char)i; G.u += 77; G.s -= 1234; G.us += 40000; G.f += 0.5f; G.d *= 1.25; if (G.c < 0) cnt++; if (cnt > 40) cnt = 0; hist[p[i] & 7]++; }
}
static void idx(int n) { for (int i = 0; i < n; i++) { G.t[i & 15] += G.b; G.b++; ((int *)&G)[i & 1] += 3; } }          /* the index reaches the scalars */
static void neg(int n) { int *q = G.t; for (int i = 0; i < n; i++) { G.a += 2; q[i - 100 + 100 - (i & 1)] = G.a; } }
static void ptr(int *p, int n) { for (int i = 0; i < n; i++) { cnt += i; *p += 2; } }
static int nest(int n, int m) { for (int i = 0; i < n; i++) { cnt++; for (int j = 0; j < m; j++) { glong += j; if ((j & 3) == 2) continue; pair[0]++; } pair[1] += pair[0]; } return cnt; }
static void whil(int k) { while (cnt < k) cnt += 3; do { glong--; cnt ^= 1; } while (glong > 100); }
static void maybe(int n, const int *w) { for (int i = 0; i < n; i++) if (w[i]) *(int *)&ro = i; }         /* never written when no w[i] is set: `ro` cannot be written at all */
static int early(int n, int k) { for (int i = 0; i < n; i++) { cnt += i; if (cnt > k) return i; } return -1; }
static int brk(int n, int k) { int i; for (i = 0; i < n; i++) { cnt += i; if (i == k) break; } return cnt * 100 + i; }
static int loc(int n) { int x = n, *p = &x, y[4] = {0}; for (int i = 0; i < n; i++) { x += i; y[i & 3] += x; } *p += y[2]; return x; }
typedef struct T { struct T *l, *r; int k; unsigned char c0, c1; short h0, h1; signed char s0, s1; } T;
static int find(T *t, int k) { int n = 0; while (t) { n++; if (t->k == k) return n; t = k < t->k ? t->l : t->r; } return -n; }
static int sel(T *t, int a, double d) { return (a ? t->c0 : t->c1) + (a > 3 ? t->h1 : t->h0) + (d < 2 ? t->s0 : t->s1) + (d == 5 ? t->h0 : t->h1); }
static int even(int n); static int odd(int n) { return n == 0 ? 0 : even(n - 1); } static int even(int n) { return n == 0 ? 1 : odd(n - 1); }
static int thr(int a, int b) { int r = 0, ok = 0; if (a > 3) ok = 1; if (b > a) ok = 2; if (ok) r += 5; if (ok == 2) r += b; if (!ok) r--; return r; }
int main(void) {
    unsigned char b[200];
    int w[3] = {0};
    for (int i = 0; i < 200; i++) b[i] = (unsigned char)(i * 37);
    G.d = 1;
    run(0, b); run(150, b); run(1, b);
    printf("%d %d %ld %d %d %d %d %.2f %.6g %d %u\n", G.a, G.b, G.n, G.c, G.u, G.s, G.us, G.f, G.d, cnt, hist[3]);
    idx(33); neg(9);
    for (int i = 0; i < 16; i++) printf("%d ", G.t[i]);
    printf("%d %d %ld\n", G.a, G.b, G.n);
    ptr(&cnt, 10); ptr(&w[1], 3); printf("%d %d\n", cnt, w[1]);
    w[1] = 0; maybe(3, w);
    int q = nest(5, 11); printf("%d %ld %d %d\n", q, glong, pair[0], pair[1]);
    whil(200); whil(3); printf("%d %ld\n", cnt, glong);
    q = early(100, 900); printf("%d ", q); q = brk(10, 5); printf("%d ", q); q = brk(3, 50); printf("%d %d\n", q, cnt);
    printf("%d %d\n", loc(17), loc(0));
    T t[7]; memset(t, 0, sizeof t);
    for (int i = 0; i < 7; i++) { t[i].k = i * 10; t[i].c0 = 200; t[i].c1 = 3; t[i].h0 = -5; t[i].h1 = 900; t[i].s0 = -100; t[i].s1 = 50; }
    t[3].l = &t[1]; t[3].r = &t[5]; t[1].l = &t[0]; t[1].r = &t[2]; t[5].l = &t[4]; t[5].r = &t[6];
    for (int k = -5; k < 70; k += 5) printf("%d ", find(&t[3], k));
    printf("\n%d %d %d %d %d\n", sel(t, 0, 1), sel(t, 1, 2), sel(t, 5, 5), sel(t, 4, 0.0 / (G.d - G.d)), even(100001));
    for (int i = 0; i < 6; i++) printf("%d ", thr(i, 5 - i));
    printf("\n");
    return 0;
}
