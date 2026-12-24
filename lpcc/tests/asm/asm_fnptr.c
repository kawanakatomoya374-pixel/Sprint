#include <stdio.h>
static int viaasm(void) { return 42; }
static int dead(void) { return 1; }
int main(void) {
    long r; void *f = (void *)viaasm;
    __asm__ volatile("call %1\n\tmov %0, rax" : "=r"(r) : "r"(f));
    printf("%ld\n", r);
    return 0;
}
