/* the string functions against byte-by-byte references: every alignment, short lengths, and strings that end right before an unmapped page */
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
static size_t r_len(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static int r_cmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
static char *r_chr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return 0; } }
static char *r_rchr(const char *s, int c) { char *r = 0; for (;; s++) { if (*s == (char)c) r = (char *)s; if (!*s) return r; } }
static char *r_str(const char *h, const char *n) { for (;; h++) { size_t i = 0; while (n[i] && h[i] == n[i]) i++; if (!n[i]) return (char *)h; if (!*h) return 0; } }
static size_t r_spn(const char *s, const char *t, int in) { size_t n = 0; while (s[n] && (r_chr(t, s[n]) != 0) == in) n++; return n; }
static int sgn(int x) { return (x > 0) - (x < 0); }
static unsigned rs = 12345;
static unsigned rnd(void) { rs = rs * 1103515245u + 12345u; return rs >> 8 & 0xffffff; }
static int bad;
#define CK(c, what) do { if (!(c)) { if (bad++ < 10) printf("bad %s (step %d)\n", what, step); } } while (0)
int main(void) {
    char *m = mmap(0, 6 * 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (m == MAP_FAILED) return 1;
    munmap(m + 2 * 4096, 4096); munmap(m + 5 * 4096, 4096);
    char *ea = m + 2 * 4096, *eb = m + 5 * 4096;        /* both ends have nothing mapped behind them */
    static char d[4096], q[4096];
    for (int step = 0; step < 20000; step++) {
        int big = step % 50 == 0, n = (int)(rnd() % (big ? 3000 : 90)), abc = 1 + (int)(rnd() % 4), gap = rnd() % 3 ? 0 : (int)(rnd() % 70), gb = rnd() % 2 ? gap : (int)(rnd() % 70);
        char *a = ea - gap - n - 1, *b = eb - gb - n - 1;
        for (int i = 0; i < n; i++) a[i] = b[i] = (char)(rnd() % 7 ? 'a' + rnd() % abc : 128 + rnd() % 100);
        a[n] = b[n] = 0;
        for (int i = 0; i < gap; i++) a[n + 1 + i] = 'a';
        if (n && rnd() % 2) b[rnd() % n] = (char)rnd();
        size_t lb = r_len(b);
        CK(strlen(a) == (size_t)n && strlen(b) == lb, "strlen");
        CK(sgn(strcmp(a, b)) == sgn(r_cmp(a, b)) && sgn(strcmp(b, a)) == sgn(r_cmp(b, a)), "strcmp");
        int k = 0; while (k < n + 1 && a[k] == b[k]) k++;
        CK(sgn(memcmp(a, b, n + 1)) == (k > n ? 0 : sgn((unsigned char)a[k] - (unsigned char)b[k])), "memcmp");
        CK(sgn(strncmp(a, b, n / 2)) == (k >= n / 2 || k > (int)lb ? 0 : sgn((unsigned char)a[k] - (unsigned char)b[k])), "strncmp");
        int c = rnd() % 5 ? 'a' + (int)(rnd() % 5) : (int)(rnd() % 256);
        CK(strchr(a, c) == r_chr(a, c), "strchr"); CK(strrchr(a, c) == r_rchr(a, c), "strrchr");
        char *w = r_chr(a, c); if (!w || !c) w = c ? 0 : a + n;
        CK(memchr(a, c, n + 1) == w, "memchr"); CK(memchr(a, 'Z', n + 1) == 0, "memchr none");
        size_t lim = rnd() % (n + 20); CK(strnlen(a, lim) == (lim < (size_t)n ? lim : (size_t)n), "strnlen");
        char nd[40]; int nl = (int)(rnd() % (big ? 30 : 6)), at = n > nl ? (int)(rnd() % (n - nl)) : 0;
        for (int i = 0; i < nl; i++) nd[i] = rnd() % 3 && n > nl ? a[at + i] : (char)('a' + rnd() % abc);
        nd[nl] = 0;
        CK(strstr(a, nd) == r_str(a, nd), "strstr");
        CK(strspn(a, nd) == r_spn(a, nd, 1) && strcspn(a, nd) == r_spn(a, nd, 0), "strspn");
        CK(strpbrk(a, nd) == (a[r_spn(a, nd, 0)] ? a + r_spn(a, nd, 0) : 0), "strpbrk");
        memset(d, 1, n + 60); CK(strcpy(d + 3, a) == d + 3 && !r_cmp(d + 3, a) && d[2] == 1 && d[n + 4] == 1, "strcpy");
        memset(q, 1, n + 60); size_t z = rnd() % (n + 30); strncpy(q + 1, a, z);
        for (size_t i = 0; i < z; i++) if (q[1 + i] != (i < (size_t)n ? a[i] : 0)) { CK(0, "strncpy"); break; }
        CK(q[1 + z] == 1, "strncpy end");
    }
    printf("bad %d\n", bad);
    return 0;
}
