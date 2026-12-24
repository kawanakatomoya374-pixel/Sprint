#include <stdio.h>
/* outer-loop vectorization (matrix product shapes) and negation; odd sizes exercise the scalar remainder */
static double A[9][11], B[11][13], C[9][13], D[9][13];
static float FA[5][7], FB[7][9], FC[5][9];
void mm(int n, int m, int p) {
    for (int i = 0; i < n; i++) for (int j = 0; j < p; j++) { double s = 0; for (int k = 0; k < m; k++) s += A[i][k] * B[k][j]; C[i][j] = s; }
}
void mmf(int n, int m, int p) {
    for (int i = 0; i < n; i++) for (int j = 0; j < p; j++) { float s = 0; for (int k = 0; k < m; k++) s += FA[i][k] * FB[k][j]; FC[i][j] = s; }
}
void axpyrow(int n, int p) {
    for (int i = 0; i < n; i++) for (int j = 0; j < p; j++) { double s = C[i][j]; for (int k = 0; k < 3; k++) s = s * 0.5 + B[k][j]; D[i][j] = -s; }
}
void neg(double *c, double *a, int n) { for (int i = 0; i < n; i++) c[i] = -a[i]; }
void negf(float *c, float *a, int n) { for (int i = 0; i < n; i++) c[i] = -a[i] * 2.0f; }
int main(void) {
    for (int i = 0; i < 9; i++) for (int k = 0; k < 11; k++) A[i][k] = i * 0.5 + k - 3;
    for (int k = 0; k < 11; k++) for (int j = 0; j < 13; j++) B[k][j] = k - j * 0.25;
    for (int i = 0; i < 5; i++) for (int k = 0; k < 7; k++) FA[i][k] = i + k * 0.5f;
    for (int k = 0; k < 7; k++) for (int j = 0; j < 9; j++) FB[k][j] = k * 2 - j;
    double sum = 0; float na[20], nc[20] = {0}; double da[20], dc[20] = {0};
    for (int i = 0; i < 20; i++) { na[i] = i * 0.75f; da[i] = i - 4.5; }
    for (int n = 0; n <= 9; n += 3) for (int m = 0; m <= 11; m += 5) for (int p = 0; p <= 13; p++) {
        mm(n, m, p); axpyrow(n, p);
        for (int i = 0; i < 9; i++) for (int j = 0; j < 13; j++) sum += C[i][j] * (i + 1) + D[i][j] * (j + 2);
    }
    for (int n = 0; n <= 5; n++) for (int m = 0; m <= 7; m += 2) for (int p = 0; p <= 9; p++) {
        mmf(n, m, p);
        for (int i = 0; i < 5; i++) for (int j = 0; j < 9; j++) sum += FC[i][j] * (i + j + 1);
    }
    for (int n = 0; n <= 19; n++) { neg(dc, da, n); negf(nc, na, n); for (int i = 0; i < 20; i++) sum += dc[i] * (i + 1) + nc[i]; }
    printf("%.4f\n", sum);
    return 0;
}
