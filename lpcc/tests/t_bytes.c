/* integers put together from bytes and taken apart into bytes */
#include <stdio.h>
#include <string.h>
typedef unsigned u; typedef unsigned char b; typedef signed char sb; typedef unsigned long ul;
static b m[64], o[64];
static u be(const b *p) { return (u)p[0] << 24 | (u)p[1] << 16 | (u)p[2] << 8 | p[3]; }
static int bi(const b *p, int i) { return p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3]; }
static u le(const b *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u)p[3] << 24; }
static u mix(const b *p) { return p[0] | p[2] << 8 | p[1] << 16 | (u)p[3] << 24; }
static u gap(const b *p) { return p[0] | p[1] << 8 | (u)p[3] << 24; }
static u five(const b *p, u r) { return ((u)p[r] << 24 | p[r + 1] << 16 | p[r + 2] << 8 | p[r + 3]) + p[4]; }
static int s2(const b *p, u r) { return 256 * (sb)p[r] | p[r + 1]; }
static int l2(const b *p) { return (sb)p[1] * 256 | p[0]; }
static int u2(const b *p) { return p[0] << 8 | p[1]; }
static long s4(const b *p) { return (sb)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static ul b8(const b *p) { return (ul)p[0] << 56 | (ul)p[1] << 48 | (ul)p[2] << 40 | (ul)p[3] << 32 | (ul)p[4] << 24 | (ul)p[5] << 16 | (ul)p[6] << 8 | p[7]; }
static ul c8(const b *p) { ul x = be(p); u y = be(p + 4); return (x << 32) + y; }
static ul l8(const b *p) { return le(p) | (ul)le(p + 4) << 32; }
static ul four(const b *p) { return ((ul)p[0] << 24 | (ul)p[1] << 16 | (ul)p[2] << 8 | p[3]) * 3; }
static u walk(const b *p, int n) { u s = 0; while (n--) { s = s * 5 + (p[0] << 8 | p[1]); p += 2; } return s; }
static u moving(const b *p) { u x = *p++; x = x << 8 | *p++; x = x << 8 | *p++; return x << 8 | *p++; }
static u stores(b *p) { u x = p[0]; p[1] = 77; return x << 8 | p[1]; }
static u twice(const b *p) { u x = p[0] << 8; return (x | p[1]) + x; }
static u sums(const b *p) { return (u)p[0] * 256 + p[1] ^ p[2]; }
static void p2(b *p, u v) { p[0] = (b)(v >> 8); p[1] = (b)v; }
static void p4(b *p, u v) { p[0] = (b)(v >> 24); p[1] = (b)(v >> 16); p[2] = (b)(v >> 8); p[3] = (b)v; }
static void l4(b *p, u v) { p[0] = (b)v; p[1] = (b)(v >> 8); p[2] = (b)(v >> 16); p[3] = (b)(v >> 24); }
static void p8(b *p, ul v) { p[0] = v >> 56; p[1] = v >> 48; p[2] = v >> 40; p[3] = v >> 32; p[4] = v >> 24; p[5] = v >> 16; p[6] = v >> 8; p[7] = v; }
static void q8(b *p, ul v) { p4(p, (u)(v >> 32)); p4(p + 4, (u)v); }
static void s4x(b *p, int v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void half(b *p, u v) { p[0] = (b)(v >> 24); p[1] = (b)(v >> 16); p[2] = (b)(v >> 8); p[3] = (b)(v >> 8); }
static void ix(b *p, int i, u v) { p[2 * i] = (b)(v >> 8); p[2 * i + 1] = (b)v; }
static void step(b *p, u v, int n) { while (n--) { *p++ = (b)(v >> 8); *p++ = (b)v; v += 259; } }
static void alias(b *p, b *q) { u v = q[1]; p[0] = q[0]; p[1] = (b)v; v += p[0]; p[2] = (b)(v >> 8); v++; p[3] = (b)v; }
static void shrt(b *p, unsigned short v) { p[0] = v >> 8; p[1] = v & 255; }
static void same(b *p, u v) { p[0] = (b)v; p[0] = (b)(v >> 8); p[1] = (b)v; }
static void show(const char *n) { u h = 1; for (int i = 0; i < 64; i++) h = h * 31 + o[i]; printf("%s %08x\n", n, h); memset(o, 0, 64); }
int main(void) {
    for (int i = 0; i < 64; i++) m[i] = (b)(i * 37 + 130);
    for (int i = 0; i < 9; i++) {
        const b *p = m + i;
        printf("%x %x %x %x %x %x %d %d %d %ld %lx %lx %lx %lx %x %x %x %x\n", be(p), bi(p, i), le(p), mix(p), gap(p), five(p, i), s2(p, i), l2(p), u2(p), s4(p), b8(p), c8(p), l8(p), four(p), walk(p, 9), moving(p), twice(p), sums(p));
    }
    printf("%x\n", stores(m + 20));
    u v = 0x81fe3c97u; ul w = 0x8123456789abcdefUL;
    p2(o, v); show("p2"); p4(o + 1, v); show("p4"); l4(o + 2, v); show("l4"); p8(o + 3, w); show("p8"); q8(o + 4, w); show("q8");
    s4x(o, (int)v); show("s4x"); half(o, v); show("half"); ix(o, 5, v); show("ix"); step(o, v, 20); show("step"); alias(o + 1, m); show("alias");
    alias(o, o + 1); show("alias2"); shrt(o, (unsigned short)v); show("shrt"); same(o, v); show("same");
    return 0;
}
