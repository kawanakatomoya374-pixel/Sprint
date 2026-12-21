#include <stdio.h>
#include <stdint.h>
/* shift pairs that are rotates, with the (a & 0xffffffff) mask OpenSSL uses; and hex literals are unsigned int */
#define ROT32(a,n) (((a)<<(n))|(((a)&0xffffffff)>>(32-(n))))
static uint32_t r1(uint32_t x) { return ROT32(x, 7) ^ ROT32(x, 18) ^ (x >> 3); }
static uint64_t r2(uint64_t x) { return (x << 13) | (x >> 51); }
static uint32_t r3(uint32_t x) { return (x >> 11) | (x << 21); }
static uint32_t r4(uint32_t x, int k) { return (x << 5) + (x >> 27) + k; }
static uint32_t r5(uint32_t x) { return (x << 5) | (x >> 26); }       /* not a rotate */
int main(void) {
    uint32_t s = 1; uint64_t t = 88172645463325252ULL;
    for (int i = 0; i < 100; i++) { s = r1(s) + r3(s * 3) + r4(s, i) + r5(s); t = r2(t) ^ s; }
    printf("%u %lu\n", s, t);
    long a = 0xffffffff, b = -1;
    printf("%d %d %d\n", a > 0, 0xffffffff > 0, (int)sizeof(0xffffffff));
    printf("%d\n", 0xffffffff < b);
    return 0;
}
