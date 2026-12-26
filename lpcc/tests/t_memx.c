/* memcpy, memmove, memset and memcmp of constant sizes: expanded in place */
#include <stdio.h>
#include <string.h>
static unsigned char a[300], b[300];
static unsigned sum(const unsigned char *p, int n) { unsigned h = 7; for (int i = 0; i < n; i++) h = h * 31 + p[i]; return h; }
static void fill(void) { for (int i = 0; i < 300; i++) { a[i] = (unsigned char)(i * 7 + 3); b[i] = (unsigned char)(i * 13 + 200); } }
static int sgn(int x) { return (x > 0) - (x < 0); }
#define SIZES(M) M(1) M(2) M(3) M(4) M(5) M(6) M(7) M(8) M(9) M(10) M(11) M(12) M(13) M(14) M(15) M(16) M(17) M(20) M(23) M(24) M(25) M(31) M(32) M(33) M(40) M(47) M(48) M(63) M(64) M(65) M(100) M(127) M(128) M(129) M(200)
#define ONE(n) { \
    fill(); void *r = memcpy(a + 5, b + 3, n); printf("%d %u %d", n, sum(a, 300), r == a + 5); \
    fill(); r = memmove(a + 5, a + 3, n); printf(" %u %d", sum(a, 300), r == a + 5); \
    fill(); r = memmove(a + 3, a + 5, n); printf(" %u", sum(a, 300)); \
    fill(); r = memset(a + 9, 0, n); printf(" %u %d", sum(a, 300), r == a + 9); \
    fill(); memset(a + 9, 0x1c5, n); printf(" %u", sum(a, 300)); \
    fill(); memset(a + 9, b[n], n); printf(" %u", sum(a, 300)); \
    fill(); memcpy(b, a, 300); int c0 = memcmp(a, b, n), e0 = !memcmp(a + 1, b + 1, n); \
    b[n - 1] ^= 0x80; int c1 = sgn(memcmp(a, b, n)), c2 = sgn(memcmp(b, a, n)), e1 = memcmp(a, b, n) == 0; \
    b[0]++; int c3 = sgn(memcmp(a, b, n)); if (memcmp(a, b, n)) e1 += 2; b[n - 1] = a[n - 1]; b[0] = a[0]; b[n]++; \
    printf(" %d %d %d %d %d %d %d\n", c0, e0, c1, c2, e1, c3, memcmp(a, b, n) != 0); }
struct P { short x; char c; float f; long l[3]; };
static float bits(unsigned u) { float f; memcpy(&f, &u, sizeof f); return f; }
static unsigned long dbits(double d) { unsigned long u; memcpy(&u, &d, sizeof u); return u; }
static struct P mk(int i) { struct P p; memset(&p, 0, sizeof p); p.x = (short)i; p.f = (float)i / 2; p.l[1] = i * 3L; return p; }
static void cp(void *d, const void *s, unsigned long n) { memcpy(d, s, n); }
static int cmpn(const void *d, const void *s, unsigned long n) { return memcmp(d, s, n); }
int main(void) {
    SIZES(ONE)
    printf("%g %lx\n", bits(0x40490fdb), dbits(-1.5));
    struct P p = mk(9), q = mk(9), r; cp(&r, &p, sizeof r);
    printf("%d %d %g %ld %d %d\n", cmpn(&p, &q, sizeof p), r.x, r.f, r.l[1], p.c, sgn(cmpn("abcd", "abce", 4)));
    char s[8] = "xyzw"; memcpy(s + 1, s + 2, 2); printf("%s\n", s);
    printf("%d %d\n", memcmp("ab", "abc", 0), memcmp(a, a, 3));
    return 0;
}
