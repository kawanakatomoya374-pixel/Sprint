#include <stdio.h>
int main(void) {
    long a = 0x1122334455667788, b = 0, c = 0, d = 0; int e = 0, f = 0; long m[4] = {0, 0, 0, 0};
    __asm__ volatile(".intel_syntax\n movq xmm1, rax\n movq rcx, xmm1\n movd edx, xmm1\n movd xmm9, edx\n movq r9, xmm9\n mov rsi, r9\n"
        : "=c"(b), "=d"(c), "=S"(d) : "a"(a) : "xmm1", "xmm9", "r9");
    printf("%lx %lx %lx\n", b, c & 0xffffffff, d);
    __asm__ volatile(".intel_syntax\n movq xmm2, [rdi]\n movq xmm10, xmm2\n movq [rsi], xmm10\n movd [rsi+8], xmm2\n movd xmm3, [rdi+4]\n movq [rsi+16], xmm3\n"
        :: "D"(&a), "S"(m) : "xmm2", "xmm3", "xmm10", "memory");
    printf("%lx %lx %lx %lx\n", m[0], m[1], m[2], m[3]);
    return e + f;
}
