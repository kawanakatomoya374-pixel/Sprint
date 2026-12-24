#include <stdio.h>
static int viaasm(void) { return 42; }
static int dead(void) { return 1; }
int counter = 5;
long arr[4] = {10, 20, 30, 40};
static int sc = 7;
int main(void) {
    long r, c, a, l, s;
    __asm__ volatile("call viaasm\n\tmov %0, rax" : "=r"(r));
    __asm__ volatile("mov eax, dword ptr [rip + counter]; add eax, 1; mov dword ptr [rip + counter], eax");
    __asm__ volatile("mov %0, qword ptr [rip + arr + 16]" : "=r"(a));
    __asm__ volatile("lea %0, [rip + arr]" : "=r"(l));
    __asm__ volatile("mov eax, sc; mov %0, rax" : "=r"(s));
    __asm__ volatile("mov dword ptr [rip + counter], 100");
    __asm__ volatile("add dword ptr counter[rip], 3");
    c = counter;
    printf("%ld %ld %ld %d %ld\n", r, a, l == (long)arr, (int)c, s);
    return 0;
}
