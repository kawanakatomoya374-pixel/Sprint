/* many live integers, calls with rotated arguments, signed / unsigned division, shifts, bit operations, big frames */
#include <stdio.h>
#include <string.h>
typedef unsigned long long u64; typedef long long i64;
static u64 seed = 88172645463325252ULL;
static u64 rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; }
static u64 mix6(u64 a, u64 b, u64 c, u64 d, u64 e, u64 f) { return a * 3 + (b ^ c) - (d | e) + (f << 7 | f >> 57); }
static u64 rot(u64 a, u64 b, u64 c, u64 d, u64 e, u64 f, int n) { return n ? rot(f, a, b, c, d, e, n - 1) + mix6(b, a, d, c, f, e) : mix6(a, b, c, d, e, f); }
static u64 pressure(u64 s) {
    u64 a = s + 1, b = s * 3, c = s ^ 0x55, d = s - 9, e = s >> 3, f = s << 5, g = ~s, h = s | 0x1000, i = s & 0xffff0000u, j = s % 1000003, k = s / 7, l = s + a, m = b + c, n = d + e, o = f + g, p = h + i;
    u64 q = j + k, r = l + m, t = n + o, u = p + q, v = r ^ t, w = u - v, x = a * b, y = c * d, z = e * f;
    for (int it = 0; it < 20; it++) {
        u64 r6 = mix6(a, b, c, d, e, f);
        a += b ^ r6; b += c; c += d; d += e; e += f; f += g; g += h; h += i; i += j; j += k; k += l; l += m; m += n; n += o; o += p; p += q; q += r; r += t; t += u; u += v; v += w; w += x; x += y; y += z; z += a;
    }
    return a ^ b ^ c ^ d ^ e ^ f ^ g ^ h ^ i ^ j ^ k ^ l ^ m ^ n ^ o ^ p ^ q ^ r ^ t ^ u ^ v ^ w ^ x ^ y ^ z;
}
static u64 sdivs(i64 x, int y) {
    int xi = (int)x;
    u64 h = 0;
    h = h * 31 + (u64)(x / 2) + (u64)(x / 8) * 3 + (u64)(xi / 16) * 5 + (u64)(x % 16) + (u64)(xi % 1024);
    h = h * 31 + (u64)(x / 7) + (u64)(x % 7) + (u64)(xi / 1000) + (u64)(xi % 1000) + (u64)((unsigned)xi / 10u) + (u64)((unsigned)xi % 8u);
    if (y) h = h * 31 + (u64)(x / y) + (u64)(x % y) + (u64)((u64)x / (unsigned)y) + (u64)((unsigned)xi % (unsigned)y);
    h = h * 31 + (u64)(x >> (y & 63)) + ((u64)x >> (y & 63)) + ((u64)x << (y & 63)) + (u64)(xi >> (y & 31)) + ((unsigned)xi >> 5) + (u64)(xi << 9);
    h = h * 31 + ((u64)x << 13 | (u64)x >> 51) + (unsigned)((unsigned)xi << (y & 31) | (unsigned)xi >> ((32 - y) & 31));
    h = h * 31 + (x < y) + (x <= y) * 2 + (x > -5) * 4 + (xi >= 4096) * 8 + ((u64)x < 100) * 16 + (xi == -1) * 32 + ((x & 5) != 0) * 64 + (xi < -4095) * 128;
    h = h * 31 + (signed char)x + (unsigned char)x + (short)x + (unsigned short)x + (i64)xi + (unsigned)x;
    h = h * 31 + __builtin_bswap32((unsigned)x) + __builtin_bswap64((u64)x) + __builtin_ctzll((u64)x | 8) + __builtin_clz((unsigned)x | 1) + __builtin_popcount((unsigned)x);
    h = h * 31 + (x & 0x00ff00ff00ff00ffULL) + (xi ^ 0x7ffffff0) + (x | 0x8000000000000000ULL) + (x + 4096) + (x - 123456789012LL) + (xi + 0x123000);
    return h;
}
static u64 mem(int n) {
    int a[3000]; short s[500]; signed char c[300]; u64 big[700];
    memset(big, 0, sizeof big);
    for (int i = 0; i < 3000; i++) a[i] = i * 2654435761u;
    for (int i = 0; i < 500; i++) s[i] = (short)a[i + n];
    for (int i = 0; i < 300; i++) c[i] = (signed char)a[i * 3];
    for (int i = 0; i < 700; i++) big[i] += (u64)a[i] + s[i % 500] + c[i % 300];
    u64 h = 0;
    for (int i = 699; i >= 0; i--) h = h * 1000003 + big[i] + a[2999 - i];
    return h;
}
static u64 add1(u64 x) { return x + 1; }
static u64 dbl(u64 x) { return x * 2; }
int main(void) {
    u64 h = 0, (*fp[2])(u64) = {add1, dbl};
    static const i64 edge[] = {0, 1, -1, 7, -7, 4095, -4096, 2147483647LL, -2147483648LL, 1234567890123LL, -98765432109876LL};
    for (int i = 0; i < 11; i++) for (int y = -3; y < 40; y += 3) h = h * 7 + sdivs(edge[i], y);
    printf("%llu\n", h);
    for (int i = 0; i < 3000; i++) { i64 x = (i64)rnd(); int y = (int)(rnd() % 100) + 1; h = h * 7 + sdivs(x, y); }
    printf("%llu\n", h);
    for (int i = 0; i < 50; i++) h = h * 11 + pressure(rnd()) + rot(1, 2, 3, i, 5, 6, i % 13) + fp[i & 1](h);
    printf("%llu %llu\n", h, mem(3));
    return 0;
}
