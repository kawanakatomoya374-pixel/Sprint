#include <stdio.h>
/* integer SIMD: elementwise ops, in-place, overlap, and sum/dot reductions */
static int GI[50], GJ[50], GK[50];
void iadd(int *c, int *a, int *b, int n) { for (int i = 0; i < n; i++) c[i] = a[i] + b[i]; }
void isub(int *c, int *a, int *b, int n) { for (int i = 0; i < n; i++) c[i] = a[i] - b[i]; }
void imul(int *c, int *a, int *b, int n) { for (int i = 0; i < n; i++) c[i] = a[i] * b[i]; }
void imuk(int *c, int *a, int k, int n) { for (int i = 0; i < n; i++) c[i] = a[i] * k + 7; }
void ibit(int *c, int *a, int *b, int n) { for (int i = 0; i < n; i++) c[i] = (a[i] & b[i]) | (a[i] ^ 0x55); }
void ladd(long *c, long *a, long *b, int n) { for (int i = 0; i < n; i++) c[i] = a[i] + b[i] - 3; }
int isum(int *a, int n) { int s = 0; for (int i = 0; i < n; i++) s += a[i]; return s; }
int idot(int *a, int *b, int n) { int s = 0; for (int i = 0; i < n; i++) s += a[i] * b[i]; return s; }
long lsum(long *a, int n) { long s = 5; for (int i = 0; i < n; i++) s += a[i]; return s; }
long ldot(long *a, long *b, int n) { long s = 0; for (int i = 0; i < n; i++) s += a[i] + b[i]; return s; }
void gl(int n) { for (int i = 0; i < n; i++) GK[i] = GI[i] * GJ[i] - GI[i]; }
int main(void) {
    int a[80], b[80], c[80]; long la[80], lb[80], lc[80];
    for (int i = 0; i < 80; i++) { a[i] = i * 123457 - 40000; b[i] = 99999 - i * 31; c[i] = i; la[i] = (long)i * 1234567890123L - 5; lb[i] = 77 - (long)i * 3000000000L; lc[i] = 0; }
    for (int i = 0; i < 50; i++) { GI[i] = i * 3 - 7; GJ[i] = 1000 - i; }
    long sum = 0;
    for (int n = 0; n <= 19; n++) {
        iadd(c, a, b, n); sum += isum(c, 25) * 3 + isum(c, n);
        isub(c, a, b, n); sum += isum(c, 25);
        imul(c, a, b, n); sum += isum(c, 25) + idot(a, b, n);
        imuk(c, a, -3, n); sum += isum(c, 25);
        ibit(c, a, b, n); sum += isum(c, 25);
        ladd(lc, la, lb, n); sum += lsum(lc, 22) + ldot(la, lb, n);
        gl(n); sum += isum(GK, 25);
    }
    for (int i = 0; i < 80; i++) c[i] = i + 1;
    iadd(c, c, c, 33); iadd(c + 1, c, c, 20); iadd(c, c + 1, c + 2, 30); isub(c + 3, c, c + 5, 30);
    for (int i = 0; i < 50; i++) sum += (long)c[i] * (i + 1);
    printf("%ld\n", sum);
    return 0;
}
