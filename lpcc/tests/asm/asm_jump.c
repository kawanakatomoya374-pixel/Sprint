#include <stdio.h>
static long sum_to(long n) {
    long r;
    __asm__ volatile("xor %0, %0\n"
                     "mov rcx, %1\n"
                     "test rcx, rcx\n"
                     "jz done\n"
                     "again:\n"
                     "add %0, rcx\n"
                     "dec rcx\n"
                     "jnz again\n"
                     "done:" : "=r"(r) : "r"(n));
    return r;
}
static long pick(long a, long b) {
    long r;
    __asm__ volatile("mov %0, %1; cmp %1, %2; jge 1f; mov %0, %2; 1:" : "=r"(r) : "r"(a), "r"(b));
    return r;
}
static long down(long n) {
    long c = 0;
    __asm__ volatile("mov rax, %1; xor %0, %0; 2: add %0, 1; sub rax, 1; jg 2b; jmp 3f; mov %0, 999; 3:" : "=r"(c) : "r"(n) : "rax");
    return c;
}
int main(void) {
    printf("%ld %ld %ld %ld %ld %ld\n", sum_to(10), sum_to(0), pick(3, 9), pick(9, 3), down(5), down(1));
    return 0;
}
