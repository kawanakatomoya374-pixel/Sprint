#include <stdio.h>
#include <stdint.h>
static inline uint64_t mul128(uint64_t a, uint64_t b, uint64_t *hi) { uint64_t lo; __asm__("mulq %3" : "=a"(lo), "=d"(*hi) : "a"(a), "rm"(b) : "cc"); return lo; }
static unsigned char bytes[64];
int main(void) {
    uint64_t hi, lo = mul128(0x123456789abcdefULL, 0xfedcba987654321ULL, &hi);
    printf("%llx %llx\n", (unsigned long long)hi, (unsigned long long)lo);
    int a = 5, b = 7;
    __asm__ volatile("addl %1, %0\n\tshll $2, %0" : "+r"(a) : "r"(b) : "cc");
    long x = 100; long arr[4] = {10, 20, 30, 40}; long i = 2, v;
    __asm__("movq 8(%1,%2,8), %0; addq $-3, %0" : "=&r"(v) : "r"(arr), "r"(i));
    __asm__ volatile("addq %1, (%0)" : : "r"(&x), "r"(v) : "memory");
    unsigned u = 0x80f1, z, sx, bsr, pc;
    __asm__("movzbl %b1, %0" : "=r"(z) : "q"(u));
    __asm__("movswl %w1, %0" : "=r"(sx) : "r"(u));
    __asm__("bsrl %1, %0" : "=r"(bsr) : "r"(u));
    __asm__("popcntl %1, %0" : "=r"(pc) : "r"(u));
    void *d = bytes; unsigned long n = 10;
    __asm__ volatile("cld; rep stosb" : "+D"(d), "+c"(n) : "a"(65) : "memory");
    long cnt = 0;
    __asm__ volatile("xorq %%rax, %%rax\n1:\n\tincq %%rax\n\tcmpq $10, %%rax\n\tjl 1b\n\tmovq %%rax, %0" : "=r"(cnt) : : "rax");
    unsigned char zf; int w = 3, e = 3, nw = 9;
    __asm__ volatile("lock; cmpxchgl %3, %1\n\tsete %0" : "=q"(zf), "+m"(w), "+a"(e) : "r"(nw) : "memory", "cc");
    __asm__ volatile("rep; nop");
    __asm__ __volatile__("mfence" ::: "memory");
    uint32_t bs = 0x01020304; __asm__("bswapl %0" : "+r"(bs));
    printf("%d %ld %ld %u %d %u %u %s %ld %d %d %x %lu\n", a, v, x, z, (int)sx, bsr, pc, (char *)bytes, cnt, zf, w, bs, n);
    return 0;
}
