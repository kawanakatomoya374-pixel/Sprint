/* c ? voidcall : voidcall in the IR path; constant expressions fold at build time */
#include <stdio.h>
static int n;
static void inc(void) { n += 1; }
static void dec(void) { n -= 1; }
#define MASK1(k, p) ((~((~(unsigned)0) << (k))) << (p))
__attribute__((noinline)) void f(int c) { c ? inc() : dec(); }
__attribute__((noinline)) unsigned g(void) { return MASK1(7, 3) ^ (3 | (1 << 4)) ^ (unsigned)(-8 >> 1); }
__attribute__((noinline)) long h(void) { return (1L << 40) + (0x7fffffff + 1L) * 3; }
int main(void) { f(1); f(1); f(0); printf("%d %u %ld\n", n, g(), h()); return 0; }
