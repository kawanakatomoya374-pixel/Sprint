#include <stdio.h>
typedef unsigned long u64;
typedef unsigned int u32;
static u64 c1(u64 a, u64 b) { u64 t = a + b; return t < a; }
static u64 c2(u64 a, u64 b) { u64 t = a + b; return t < b; }
static u64 c3(u64 a, u64 b) { a += b; return a < b; }
static u64 c4(u64 a, u64 b) { b += a; return b < a; }
static u32 c5(u32 a, u32 b) { u32 t = a + b; return t < a; }
static u32 c6(u32 a, u32 b) { a += b; return a < b; }
static u64 c7(u64 a, u64 b) { u64 t = a + b; return t > a; }
static u64 c8(u64 a, u64 b) { u64 t = a + b; if (t < a) return 7; return 9; }
static u64 c9(u64 a, u64 b, u64 c) { u64 t = a + b; c = c + 1; return t < a ? c : 0; }
static u64 sum(const u64 *p, int n) { u64 s = 0, c = 0; for (int i = 0; i < n; i++) { s += p[i]; c += s < p[i]; } return s + c * 1000; }
static u64 a1(u64 a, u64 b, u64 s) { u64 t = a + b; s += t < a; return s; }
static u64 a2(u64 a, u64 b, u64 s) { u64 t = a + b; return (t < a) + s * 3; }
static u32 a3(u32 a, u32 b, u32 s) { u32 t = a + b; s += t < a; return s; }
static u64 a4(u64 a, u64 b, u64 s) { u64 t = a + b; u64 c = t < a; return s + c + c * 8; }
static u64 a5(u64 a, u64 b, u64 s, u64 u, u64 v, u64 w, u64 x, u64 y, u64 z) { u64 t = a + b; s += t < a; return s + u * v + w * x + y * z + t; }
static u64 m64(u64 x) { return (x & 0xffffffff) + ((x >> 32) & 0xffff) + (x & 0xff) + (x & -1) + (x | 0); }
int main(void) {
    u64 v[] = { 0, 1, 2, 0x7fffffffffffffffUL, 0x8000000000000000UL, 0xfffffffffffffffeUL, 0xffffffffffffffffUL, 0x80000000UL, 0xffffffffUL, 0x123456789abcdefUL };
    int n = 10;
    u64 acc = 0;
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) {
        u64 a = v[i], b = v[j];
        acc = acc * 31 + c1(a, b); acc = acc * 31 + c2(a, b); acc = acc * 31 + c3(a, b); acc = acc * 31 + c4(a, b);
        acc = acc * 31 + c5((u32)a, (u32)b); acc = acc * 31 + c6((u32)a, (u32)b); acc = acc * 31 + c7(a, b);
        acc = acc * 31 + c8(a, b); acc = acc * 31 + c9(a, b, 5);
    }
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) {
        u64 a = v[i], b = v[j];
        acc = acc * 31 + a1(a, b, 11); acc = acc * 31 + a2(a, b, 12); acc = acc * 31 + a3((u32)a, (u32)b, 13); acc = acc * 31 + a4(a, b, 14); acc = acc * 31 + a5(a, b, 15, 2, 3, 4, 5, 6, 7);
    }
    printf("%lu\n", acc);
    printf("%lu\n", sum(v, n));
    u64 m = 0;
    for (int i = 0; i < n; i++) m = m * 7 + m64(v[i]);
    printf("%lu\n", m);
    return 0;
}
