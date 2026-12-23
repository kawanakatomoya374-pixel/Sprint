/* asm whose clobbers leave fewer free registers than it has operands: rbp is used, and a memory input is read from the stack */
#include <stdio.h>
__attribute__((optimize("O2", "omit-frame-pointer"))) static void f(unsigned long *out, const unsigned long *a, const unsigned long *b, const unsigned long *c, unsigned long k) {
    __asm__ volatile(
        "movq 0(%[a]), %%rax\n\t"
        "addq 0(%[b]), %%rax\n\t"
        "addq 0(%[c]), %%rax\n\t"
        "addq %[k], %%rax\n\t"
        "movq %%rax, 0(%[out])\n\t"
        "movq $1, %%rbx\n\t movq $2, %%rdx\n\t movq $3, %%r8\n\t movq $4, %%r9\n\t movq $5, %%r10\n\t movq $6, %%r11\n\t"
        "movq $7, %%r12\n\t movq $8, %%r13\n\t movq $9, %%r14\n\t movq $10, %%r15\n\t"
        : "=m"(*(unsigned long (*)[1])out)
        : [a] "r"(a), [b] "r"(b), [c] "r"(c), [out] "r"(out), [k] "m"(k)
        : "rax", "rbx", "rdx", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15", "cc", "memory");
}
int main(void) {
    unsigned long a = 100, b = 20, c = 3, out = 0, sum = 0;
    for (unsigned long i = 0; i < 5; i++) { f(&out, &a, &b, &c, i * 1000); sum = sum * 3 + out; }
    printf("%lu\n", sum);
    return 0;
}
