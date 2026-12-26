/* a constant right operand in brackets or with a sign keeps its type (long, unsigned); found by csmith (seed 2702) */
#include <stdio.h>
#include <stdint.h>
enum { E = 5, BIG = -7 };
static int f1(unsigned x) { return x < -8L; }
static int f2(unsigned x) { return x > (-8L); }
static long f3(unsigned x) { return x + -8L; }
static long f4(int x) { return x + (4000000000u + 1000000000u); }
static int f5(int x) { return x < (3u); }
static int f6(int x) { return x == (1 << 30); }
static long f7(int x) { return x * (2L * 1500000000); }
static int f8(int x) { return x < -8; }
static int f9(unsigned x) { return x < (E + BIG); }
static unsigned long f10(int x) { return x / (~0u); }
static int via_goto(unsigned x) {                /* the one-pass generator, whatever the optimiser does */
    void *t[2] = { &&a, &&b };
    goto *t[(x = 4294967287UL) < (-8L)];
a:  return 1;
b:  return 2;
}
static unsigned short us;
static int g1(signed char c) { return 0xB792L > (us = c); }                    /* csmith seed 3395 */
static long g2(signed char c) { unsigned u; long r = (u = c); return r; }
static long g3(short c) { return (long)(unsigned)c + (unsigned short)(signed char)c; }
static long g4(short c) { void *t[1] = { &&a }; unsigned u; goto *t[0]; a: return (u = c) + 1L; }
static int g5(short *p) { short s = p[0]; int hi = 89; struct { int a, b; } v = { s, hi }, w = v; return w.a + w.b; }
static unsigned wrap = 4294967295u, down;
static int g6(void) { void *t[1] = { &&a }; unsigned l = 4294967295u, m = 0, *p = &wrap, *q = &down; goto *t[0]; a:      /* csmith seed 3806 */
    return (0 < (0 | ++l)) + 2 * (0 < (0 | ++*p)) + 4 * (--m == 4294967295L) + 8 * ((long)--*q == 4294967295L); }
int main(void) {
    printf("%d\n", g6());
    short neg[2] = { -2, 5 };
    printf("%d %ld %ld %ld %d\n", g1(-6), g2(-6), g3(-3), g4(-3), g5(neg));
    printf("%d %d %d %d\n", f1(4294967287u), f2(4294967287u), f1(0), f2(0));
    printf("%ld %ld %ld\n", f3(3), f3(4294967287u), f4(7));
    printf("%d %d %d %ld\n", f5(-1), f5(2), f6(1 << 30), f7(5));
    printf("%d %d %d %d\n", f8(-9), f8(9), f9(3), f9(4294967295u));
    printf("%lu %d\n", f10(-1), via_goto(0));
    return 0;
}
