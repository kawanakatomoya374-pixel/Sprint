#include <stdio.h>
/* "=b" outputs and 32-bit clobber names, with live variables around the asm */
static unsigned leaf(void) { unsigned a, b, c; __asm__("cpuid" : "=a"(a), "=b"(b), "=c"(c) : "a"(0), "c"(0) : "edx"); return (b ^ c) != 0; }
static unsigned clob(unsigned n) { unsigned r; __asm__("cpuid" : "=a"(r) : "a"(n) : "ebx", "ecx", "edx"); return r != 0; }
int main(void) {
    long v1 = 11, v2 = 22, v3 = 33, v4 = 44, v5 = 55, v6 = 66;
    long s = 0;
    for (int i = 0; i < 5; i++) { s += leaf(); s += clob(0); s += v1 + v2 + v3 + v4 + v5 + v6; v1++; v6++; }
    printf("%ld %ld %ld\n", s, v1, v6);
    return 0;
}
