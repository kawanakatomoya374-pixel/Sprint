#include <stdio.h>
#include <stdlib.h>
void mm(double *a, double *b, double *c, int n) {
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) {
            double s = 0;
            for (int k = 0; k < n; k++) s += a[i*n+k] * b[k*n+j];
            c[i*n+j] = s;
        }
}
void mm2(double *a, double *b, double *c, int n) {          /* the i-k-j form: the inner loop is an axpy */
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) c[i*n+j] = 0;
        for (int k = 0; k < n; k++) { double t = a[i*n+k]; for (int j = 0; j < n; j++) c[i*n+j] += t * b[k*n+j]; }
    }
}
int main(void) {
    int n = 120; double *a = malloc(n*n*8), *b = malloc(n*n*8), *c = malloc(n*n*8), *d = malloc(n*n*8);
    for (int i = 0; i < n*n; i++) { a[i] = i % 7; b[i] = i % 5 + 1; }
    mm(a, b, c, n); mm2(a, b, d, n);
    double s = 0, e = 0; for (int i = 0; i < n*n; i++) { s += c[i]; e += d[i]; }
    printf("%f %f\n", s, e);
    return 0;
}
