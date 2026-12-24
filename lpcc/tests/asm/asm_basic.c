#include <stdio.h>
int add3(int a, int b) {
    int r;
    asm("mov %0, %1; add %0, %2" : "=r"(r) : "r"(a), "r"(b));
    return r;
}
long swap_add(long x, long y) {
    asm volatile("xchg %0, %1; add %0, 1" : "+r"(x), "+r"(y));
    return x * 10 + y;
}
int main(void) {
    int z = 5, v;
    printf("%d\n", add3(40, 2));
    printf("%ld\n", swap_add(3, 4));
    asm("mov %0, 77" : "=a"(v));
    printf("%d\n", v);
    asm("lea %0, [%1 + %1*4]" : "=r"(z) : "r"(z));
    printf("%d\n", z);
    long t;
    asm("imul %0, %1, 7" : "=r"(t) : "r"(6L));
    printf("%ld\n", t);
    asm("cpuid" : "=a"(v) : "a"(0) : "rbx", "rcx", "rdx");
    printf("%d\n", v > 0);
    int w = 9;
    asm("add dword %0, 5" : "+m"(w));
    printf("%d\n", w);
    return 0;
}
