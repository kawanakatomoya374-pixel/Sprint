#include <stdio.h>

/* -O1/-O2 bugs found by random testing: a 32-bit operation that was optimised away also lost the clearing
 * of the upper half (x * 1, x / 1), and an unsigned counter converted to long was stepped as if it could not wrap */

static unsigned long long times_one(unsigned q) {
    signed char c = q;
    long long v = (unsigned)c * (unsigned)(1 || 0);     /* 32-bit: the upper half is zero */
    return v;
}

static unsigned long long by_one(unsigned q) {
    unsigned long long h = 0;
    unsigned long long v = q / ((-1) < 0);
    h = h * 1000003 + v;
    return h;
}

static unsigned long long wrapping_counter(int s, int n) {
    unsigned long long sum = 0;
    unsigned u = (unsigned)s >> 1;                      /* 0x7fffffff for s = -1: (int)u turns negative in the loop */
    for (int it = 0; it < n; it++) {
        sum += sum * 3 + (unsigned long long)(int)u;
        u = u + 1u;
    }
    return sum;
}

static long long signed_counter(int n) {
    long long sum = 0;
    for (int i = -4; i < n; i++) sum = sum * 3 + (long long)i;
    return sum;
}

int main(void) {
    static const long long in[] = {0, 1, -1, 5, 100, -4097, 123456789, 0x123456789abLL, -77};
    for (int i = 0; i < 9; i++) {
        printf("%llx %llx %llx %lld\n", times_one((unsigned)in[i]), by_one((unsigned)in[i]),
               wrapping_counter((int)in[i], 100 + i), signed_counter((int)(in[i] & 15)));
    }
    return 0;
}
