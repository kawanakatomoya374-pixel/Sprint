#include <stdio.h>
/* elementwise loops that the IR vectorizer turns into SSE: results must equal the scalar semantics, including overlapping arrays */
static double GA[37], GB[37], GC[37];
static float FA[41], FB[41], FC[41];
void add(double *c, double *a, double *b, int n) { for (int i = 0; i < n; i++) c[i] = a[i] + b[i]; }
void sub(double *c, double *a, double *b, int n) { for (int i = 0; i < n; i++) c[i] = a[i] - b[i]; }
void fmuladd(double *c, double *a, double *b, int n) { for (int i = 0; i < n; i++) c[i] = a[i] * b[i] + a[i]; }
void scale(float *c, float *a, float k, int n) { for (int i = 0; i < n; i++) c[i] = a[i] * k; }
void divf(float *c, float *a, float *b, int n) { for (int i = 0; i < n; i++) c[i] = a[i] / b[i]; }
void axpy(double *y, double *x, double a, int n) { for (int i = 0; i < n; i++) y[i] = y[i] + a * x[i]; }
void copy(double *c, double *a, int n) { for (int i = 0; i < n; i++) c[i] = a[i]; }
void two(double *c, double *d, double *a, int n) { for (int i = 0; i < n; i++) { c[i] = a[i] * 2.0; d[i] = a[i] + 1.5; } }
void globals(int n) { for (int i = 0; i < n; i++) GC[i] = GA[i] * GB[i] - GA[i]; }
void fglobals(int n) { for (int i = 0; i < n; i++) FC[i] = FA[i] + FB[i] * 0.5f; }
int main(void) {
    double a[64], b[64], c[64], d[64];
    float fa[64], fb[64], fc[64];
    for (int i = 0; i < 64; i++) { a[i] = i * 1.25 + 1; b[i] = 100 - i * 0.5; c[i] = -i; d[i] = 0; fa[i] = i * 0.75f + 1; fb[i] = 3 + i; fc[i] = 0; }
    for (int i = 0; i < 37; i++) { GA[i] = i + 0.5; GB[i] = 2 - i * 0.25; }
    for (int i = 0; i < 41; i++) { FA[i] = i * 0.5f; FB[i] = 1 + i; }
    double sum = 0;
    for (int n = 0; n <= 17; n++) {
        add(c, a, b, n); for (int i = 0; i < 20; i++) sum += c[i] * (i + 1);
        sub(c, a, b, n); for (int i = 0; i < 20; i++) sum += c[i] * (i + 2);
        fmuladd(c, a, b, n); for (int i = 0; i < 20; i++) sum += c[i] * (i + 3);
        scale(fc, fa, 1.5f, n); for (int i = 0; i < 20; i++) sum += fc[i] * (i + 1);
        divf(fc, fa, fb, n); for (int i = 0; i < 20; i++) sum += fc[i] * (i + 1);
        copy(d, a, n); for (int i = 0; i < 20; i++) sum += d[i] * (i + 1);
        two(c, d, a, n); for (int i = 0; i < 20; i++) sum += c[i] * d[i];
        globals(n); fglobals(n);
        for (int i = 0; i < 20; i++) sum += GC[i] * (i + 1) + FC[i];
    }
    /* in place and shifted overlap */
    for (int i = 0; i < 64; i++) c[i] = i + 1;
    add(c, c, c, 33); axpy(c, c + 1, 0.5, 20); axpy(c + 1, c, 0.5, 20); copy(c + 1, c, 30); copy(c, c + 1, 30);
    for (int i = 0; i < 40; i++) sum += c[i] * (i + 1);
    for (int i = 0; i < 64; i++) c[i] = i * 0.5;
    axpy(c, a, 2.0, 21); for (int i = 0; i < 25; i++) sum += c[i];
    printf("%.6f\n", sum);
    for (int i = 0; i < 12; i++) printf("%g ", c[i]);
    printf("\n");
    return 0;
}
