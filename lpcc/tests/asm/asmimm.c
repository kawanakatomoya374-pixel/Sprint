/* "i" operands next to registers: every operand has a slot, the stack must balance */
#include <stdio.h>
int main(void) {
    int out = 0, in = 40;
    for (int k = 0; k < 3; k++) {
        __asm__ volatile(".intel_syntax\n mov eax, %1\n add eax, %2\n mov %0, eax" : "=r"(out) : "r"(in), "i"(2) : "rax");
        in = out;
    }
    printf("%d\n", out);
    return 0;
}
