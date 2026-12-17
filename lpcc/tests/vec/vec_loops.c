#include <stdio.h>
/* loops the auto-vectoriser (-mavx2) takes; the results must equal what scalar code gives, for every length and overlap */
float f[64], g[64], h[64]; int p[64], q[64], r[64]; unsigned u[64], v[64], w[64];
static void fadd(float *x, float *y, float *z, int n) { for (int i = 0; i < n; i++) x[i] = y[i] + z[i]; }
static void fsub(float *x, float *y, float *z, int n) { for (int i = 0; i < n; i++) { x[i] = y[i] - z[i]; } }
static void imul(int *x, int *y, int *z, int n) { for (int i = 0; i < n; i++) x[i] = y[i] * z[i]; }
static void uadd(unsigned *x, unsigned *y, unsigned *z, int n) { for (int i = 0; i < n; i++) x[i] = y[i] + z[i]; }
int main(void) {
    long sum = 0; double fs = 0;
    for (int n = 0; n <= 40; n++) {
        for (int i = 0; i < 64; i++) { f[i] = i * 1.5f; g[i] = 100 - i; p[i] = i * 3; q[i] = 7 - i; u[i] = 4000000000u + i; v[i] = i * 5; }
        fadd(h, f, g, n); fsub(h + 40 > h ? h : h, h, g, n); for (int i = 0; i < 64; i++) fs += h[i];
        imul(r, p, q, n); uadd(w, u, v, n);
        for (int i = 0; i < 64; i++) sum += r[i] + w[i];
        imul(p, p, q, n); for (int i = 0; i < 64; i++) sum += p[i];       /* x == y */
        for (int i = 0; i < 64; i++) p[i] = i;
        imul(p + 1, p, q, n < 30 ? n : 30);                                /* overlap by one element: scalar semantics */
        for (int i = 0; i < 64; i++) sum += p[i];
        for (int i = 0; i < 64; i++) p[i] = i;
        imul(p, p + 3, q, n < 30 ? n : 30);
        for (int i = 0; i < 64; i++) sum += p[i];
    }
    printf("%ld %.1f\n", sum, fs);
    return 0;
}
