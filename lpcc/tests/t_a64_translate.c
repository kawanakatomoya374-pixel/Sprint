#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* what the AArch64 translator shortens: immediates in every form, indexed memory of each size, addresses of
 * external and local symbols, int to floating conversions, and flags that are (or are not) used afterwards */

static signed char c8[32]; static short s16[32]; static int i32[32]; static long long i64[32]; static float f32[32]; static double f64[32];
static double table[4] = {1.5, 2.5, 3.5, 4.5};
typedef int (*cmp_fn)(const char *, const char *);

__attribute__((noinline)) static long long imm(long long v, int w, double *out) {
    long long r = 0; unsigned u = w;
    r += v + 1; r += v - 1; r += v + 4096; r += v - 4096; r += v + 0x123000; r += v - 0x123000; r += v + 4097; r += v - 5000000;
    r += v & 0xff; r += v | 0xff00; r += v ^ 0x0f0f0f0f; r += v & -8; r += v & 5; r += u & 0x7fffffffu; r += u | 0x80000000u;
    if (v < -1) r += 2; if (v > -4096) r += 4; if (v == 4096) r += 8; if (u < 0x1000u) r += 16; if (w - 1 < -7) r += 32;
    if ((w & 0x10) != 0) r += 64; if ((v ^ 3) == 0) r += 128; if (w + 5 > 0) r += 256;
    *out = (double)w + (double)v + (float)u;
    return r;
}

__attribute__((noinline)) static double indexed(int n, double d) {
    for (int i = 0; i < n; i++) { c8[i] = i - 7; s16[i] = i * 100 - 900; i32[i] = i * 100000; i64[i] = (long long)i << 40; f32[i] = i * 0.5f; f64[i] = i * 0.25 + d; }
    double s = 0;
    for (int i = 1; i < n; i++) s += c8[i] + s16[i] + i32[i] + (double)i64[i] + f32[i] + f64[i] + (unsigned char)c8[i - 1] + (unsigned short)s16[i] + table[i & 3];
    return s;
}

/* "nothing unsigned is below zero": x86 compares with test, whose carry is always 0 */
__attribute__((noinline)) static double below_zero(unsigned u, unsigned long long q, double d) {
    unsigned zero = 0;
    int a = u < zero, b = u >= zero, c = q < zero, e = q >= zero;
    if (u < zero) d += 100;
    if (q >= zero) d += 1000;
    return d + a + 2 * b + 4 * c + 8 * e + (u < zero ? 16 : 32) + (q >= zero ? u : 7);
}

int main(int argc, char **argv) {
    static const long long in[] = {0, 1, -1, 3, 4096, -4096, 0x100000000LL, -77, 123456789};
    for (int i = 0; i < 9; i++) {
        double o;
        long long r = imm(in[i], (int)in[(i + 4) % 9], &o);
        printf("%lld %.1f\n", r, o);
    }
    printf("%.3f\n", indexed(argc + 31, argc * 0.125));
    for (int i = 0; i < 9; i++) printf("%.1f\n", below_zero((unsigned)in[i], (unsigned long long)in[i], i * 0.5));
    cmp_fn f = argc > 0 ? strcmp : NULL;
    fprintf(stdout, "%d\n", f("a", "b") < 0);
    return 0;
}
