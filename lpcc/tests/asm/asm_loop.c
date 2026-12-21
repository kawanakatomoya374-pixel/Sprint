#include <stdio.h>
static long loop_sum(long n) {
    long r;
    __asm__ volatile("xor %0, %0; mov rcx, %1; jrcxz out; top: add %0, rcx; loop top; out:" : "=r"(r) : "r"(n) : "rcx");
    return r;
}
static long count_ne(long n) {          /* loopne stops when rcx hits 0 or the flag says equal */
    long r;
    __asm__ volatile("mov rcx, %1; xor %0, %0; 1: add %0, 1; cmp %0, 4; loopne 1b" : "=r"(r) : "r"(n) : "rcx");
    return r;
}
static long count_e(long n) {
    long r;
    __asm__ volatile("mov rcx, %1; xor %0, %0; 1: add %0, 1; cmp %0, 100; loope 1b" : "=r"(r) : "r"(n) : "rcx");
    return r;
}
static long ecx_zero(long n) {
    long r;
    __asm__ volatile("mov ecx, %1; mov %0, 11; jecxz 1f; mov %0, 22; 1:" : "=r"(r) : "r"(n) : "rcx");
    return r;
}
int main(void) {
    printf("%ld %ld %ld %ld %ld %ld %ld %ld\n", loop_sum(10), loop_sum(0), count_ne(10), count_ne(2), count_e(5), count_e(1), ecx_zero(0), ecx_zero(3));
    return 0;
}
