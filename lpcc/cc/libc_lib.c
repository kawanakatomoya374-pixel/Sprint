
//@ exit : 
void exit(int c) { __syscall(60, c, 0, 0); for (;;) ; }
//@ write : 
long write(int fd, const void *buf, size_t n) { return __syscall(1, fd, (long)buf, n); }
//@ read : 
long read(int fd, void *buf, size_t n) { return __syscall(0, fd, (long)buf, n); }
//@ strlen : 
size_t strlen(const char *s) { const char *p = s; while (*p) p++; return p - s; }
//@ putchar : write
int putchar(int c) { char ch = c; write(1, &ch, 1); return c; }
//@ puts : write strlen putchar
int puts(const char *s) { write(1, s, strlen(s)); putchar(10); return 0; }
//@ getchar : read
int getchar(void) { char c; if (read(0, &c, 1) != 1) return -1; return (unsigned char)c; }
//@ memcpy : 
void *memcpy(void *d, const void *s, size_t n) { char *a = d; const char *b = s; while (n--) *a++ = *b++; return d; }
//@ memmove : 
void *memmove(void *d, const void *s, size_t n) {
    char *a = d; const char *b = s;
    if (a < b) { while (n--) *a++ = *b++; } else { a += n; b += n; while (n--) *--a = *--b; }
    return d;
}
//@ memset : 
void *memset(void *d, int c, size_t n) { char *a = d; while (n--) *a++ = c; return d; }
//@ memcmp : 
int memcmp(const void *x, const void *y, size_t n) {
    const unsigned char *a = x, *b = y;
    while (n--) { if (*a != *b) return *a - *b; a++; b++; }
    return 0;
}
//@ strcmp : 
int strcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
//@ strncmp : 
int strncmp(const char *a, const char *b, size_t n) {
    while (n && *a && *a == *b) { a++; b++; n--; }
    if (n == 0) return 0;
    return (unsigned char)*a - (unsigned char)*b;
}
//@ strcpy : 
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) ; return r; }
//@ strcat : strcpy strlen
char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
//@ strchr : 
char *strchr(const char *s, int c) { while (*s) { if (*s == (char)c) return (char *)s; s++; } return c == 0 ? (char *)s : 0; }
//@ abs : 
int abs(int x) { return x < 0 ? -x : x; }
//@ isdigit : 
int isdigit(int c) { return c >= '0' && c <= '9'; }
//@ isspace : 
int isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
//@ atoi : isspace isdigit
int atoi(const char *s) {
    int n = 0, neg = 0;
    while (isspace(*s)) s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    while (isdigit(*s)) { n = n * 10 + (*s - '0'); s++; }
    return neg ? -n : n;
}
//@ malloc : 
static char *__brk_cur;
static char *__brk_end;
static void *__fl[80];              /* free blocks per size class */
static size_t __csz(int c) { return c < 64 ? 16 * (size_t)(c + 1) : (size_t)1024 << (c - 63); }
static int __cls(size_t n) {
    if (n <= 1024) return n ? (int)((n + 15) / 16) - 1 : 0;
    int c = 64; size_t s = 2048;
    while (s < n) { s <<= 1; c++; }
    return c;
}
void *malloc(size_t n) {
    if (n > ((size_t)1 << 20)) {                          /* big: its own mapping, header = {length, 1} */
        size_t len = (n + 16 + 4095) & ~4095UL;
        long m = __syscall6(9, 0, len, 3, 0x22, -1, 0);
        if (m < 0 && m > -4096) return 0;
        ((size_t *)m)[0] = len; ((size_t *)m)[1] = 1;
        return (char *)m + 16;
    }
    int c = __cls(n);
    if (__fl[c]) { void *p = __fl[c]; __fl[c] = *(void **)p; return p; }
    size_t need = 16 + __csz(c);
    if (__brk_cur == 0) { __brk_cur = (char *)__syscall(12, 0, 0, 0); __brk_end = __brk_cur; }
    if (__brk_cur + need > __brk_end) {
        size_t grow = (need + 262143) & ~262143UL;
        char *ne = (char *)__syscall(12, (long)(__brk_end + grow), 0, 0);
        if (ne != __brk_end + grow) return 0;
        __brk_end = ne;
    }
    char *p = __brk_cur;
    __brk_cur += need;
    ((size_t *)p)[0] = __csz(c); ((size_t *)p)[1] = 0;
    return p + 16;
}
//@ free : malloc
void free(void *p) {
    if (!p) return;
    size_t *h = (size_t *)((char *)p - 16);
    if (h[1] == 1) { __syscall(11, (long)h, h[0], 0); return; }
    if (h[1] == 2) { free((void *)h[0]); return; }
    int c = __cls(h[0]);
    *(void **)p = __fl[c]; __fl[c] = p;
}
//@ calloc : malloc memset
void *calloc(size_t a, size_t b) {
    if (b && a > (size_t)-1 / b) return 0;
    char *p = malloc(a * b);
    if (p && ((size_t *)p)[-1] != 1) memset(p, 0, a * b);
    return p;
}
//@ realloc : malloc free memcpy
void *realloc(void *p, size_t n) {
    if (!p) return malloc(n);
    if (n == 0) { free(p); return 0; }
    size_t *h = (size_t *)((char *)p - 16);
    size_t have = h[1] == 2 ? 0 : h[0] - (h[1] == 1 ? 16 : 0);
    if (h[1] == 2) { have = 0; }
    if (n <= have) return p;
    void *q = malloc(n);
    if (!q) return 0;
    memcpy(q, p, have ? have : n);
    free(p);
    return q;
}
//@ aligned_alloc : malloc
void *aligned_alloc(size_t al, size_t n) {
    if (al <= 16) return malloc(n);
    char *raw = malloc(n + al + 16);
    if (!raw) return 0;
    char *q = (char *)(((unsigned long)raw + 16 + al - 1) & ~(al - 1));
    ((size_t *)q)[-2] = (size_t)raw; ((size_t *)q)[-1] = 2;
    return q;
}
//@ posix_memalign : aligned_alloc
int posix_memalign(void **out, size_t al, size_t n) { void *p = aligned_alloc(al, n); if (!p) return 12; *out = p; return 0; }
//@ __oc : write
static char *__so;
static long __sn, __sc;
static int __ofd = 1;
static char __ob[512];
static int __on;
static void __oflush(void) { if (__on) { write(__ofd, __ob, __on); __on = 0; } }
static void __oc(int c) {
    if (__so) { if (__sn + 1 < __sc) __so[__sn] = c; __sn++; return; }
    if (__on == 512) __oflush();
    __ob[__on++] = c;
}
//@ __put_num : __oc
static int __put_num(unsigned long v, int base, int width, int zero, int neg, int upper) {
    char buf[24];
    int n = 0, count = 0;
    if (v == 0) buf[n++] = '0';
    while (v) { int d = v % base; buf[n++] = d < 10 ? '0' + d : (upper ? 'A' : 'a') + d - 10; v /= base; }
    if (neg) buf[n++] = '-';
    while (width > n) { __oc(zero ? '0' : ' '); width--; count++; }
    while (n) { __oc(buf[--n]); count++; }
    return count;
}
//@ __put_dbl : __oc
static int __dbl_digits(char *out, double v, int prec, int trim) {
    char ib[24];
    int n = 0, ni = 0, i;
    if (prec > 17) prec = 17;
    double r = 0.5;
    for (i = 0; i < prec; i++) r /= 10;
    v += r;
    unsigned long ip = (unsigned long)v;
    double fp = v - (double)ip;
    if (ip == 0) ib[ni++] = '0';
    while (ip) { ib[ni++] = '0' + ip % 10; ip /= 10; }
    while (ni) out[n++] = ib[--ni];
    if (prec > 0) {
        char fb[20];
        int nf = 0;
        for (i = 0; i < prec; i++) { fp *= 10; int d = (int)fp; fb[nf++] = '0' + d; fp -= d; }
        if (trim) while (nf > 0 && fb[nf - 1] == '0') nf--;
        if (nf > 0) { out[n++] = '.'; for (i = 0; i < nf; i++) out[n++] = fb[i]; }
    }
    return n;
}
static int __dbl_exp(char *out, double v, int prec, int trim, int upper) {
    int n = 0, i, x = 0;
    double t = v;
    if (t != 0) { while (t >= 10) { t /= 10; x++; } while (t < 1) { t *= 10; x--; } }
    double r = 0.5;
    for (i = 0; i < prec; i++) r /= 10;
    t += r;
    if (t >= 10) { t /= 10; x++; }
    int d = (int)t;
    out[n++] = '0' + d;
    t -= d;
    if (prec > 0) {
        char fb[20];
        int nf = 0;
        for (i = 0; i < prec && i < 17; i++) { t *= 10; d = (int)t; fb[nf++] = '0' + d; t -= d; }
        if (trim) while (nf > 0 && fb[nf - 1] == '0') nf--;
        if (nf > 0) { out[n++] = '.'; for (i = 0; i < nf; i++) out[n++] = fb[i]; }
    }
    out[n++] = upper ? 'E' : 'e';
    out[n++] = x < 0 ? '-' : '+';
    if (x < 0) x = -x;
    if (x >= 100) out[n++] = '0' + x / 100;
    out[n++] = '0' + (x / 10) % 10;
    out[n++] = '0' + x % 10;
    return n;
}
static int __put_dbl(double v, int prec, int width, int zero, int conv) {
    char out[400];
    int n = 0, i, count = 0, upper = 0;
    if (conv == 'E' || conv == 'G' || conv == 'F') { upper = 1; conv += 32; }
    if (prec < 0) prec = 6;
    if (v < 0) { out[n++] = '-'; v = -v; }
    if (v != v) { out[n++] = 'n'; out[n++] = 'a'; out[n++] = 'n'; zero = 0; }
    else if (v > 1.7976931348623157e308) { out[n++] = 'i'; out[n++] = 'n'; out[n++] = 'f'; zero = 0; }
    else if (conv == 'f') n += __dbl_digits(out + n, v, prec, 0);
    else if (conv == 'e') n += __dbl_exp(out + n, v, prec, 0, upper);
    else {
        int x = 0;
        double t = v;
        if (prec == 0) prec = 1;
        if (t != 0) { while (t >= 10) { t /= 10; x++; } while (t < 1) { t *= 10; x--; } }
        double rr = t;
        for (i = 1; i < prec; i++) rr *= 10;
        rr = (double)(unsigned long)(rr + 0.5);
        double lim = 1;
        for (i = 0; i < prec; i++) lim *= 10;
        if (rr >= lim) x++;
        if (x < -4 || x >= prec) n += __dbl_exp(out + n, v, prec - 1, 1, upper);
        else n += __dbl_digits(out + n, v, prec - 1 - x, 1);
    }
    int sign = out[0] == '-';
    if (zero && sign) { __oc('-'); count++; width--; for (i = 0; i + 1 < n; i++) out[i] = out[i + 1]; n--; }
    while (width > n) { __oc(zero ? '0' : ' '); width--; count++; }
    for (i = 0; i < n; i++) { __oc(out[i]); count++; }
    return count;
}
//@ __vfmt : __put_num __put_dbl __oc strlen isdigit
static int __vfmt(const char *fmt, va_list ap) {
    int count = 0;
    while (*fmt) {
        if (*fmt != '%') { __oc(*fmt++); count++; continue; }
        fmt++;
        int zero = 0, width = 0, lng = 0, left = 0, plus = 0;
        for (;;) {
            if (*fmt == '0') zero = 1;
            else if (*fmt == '-') left = 1;
            else if (*fmt == '+') plus = 1;
            else if (*fmt == ' ' || *fmt == '#') ;
            else break;
            fmt++;
        }
        if (*fmt == '*') { width = va_arg(ap, int); fmt++; if (width < 0) { left = 1; width = -width; } }
        while (isdigit(*fmt)) { width = width * 10 + (*fmt - '0'); fmt++; }
        int prec = -1;
        if (*fmt == '.') {
            fmt++; prec = 0;
            if (*fmt == '*') { prec = va_arg(ap, int); fmt++; }
            while (isdigit(*fmt)) { prec = prec * 10 + (*fmt - '0'); fmt++; }
        }
        while (*fmt == 'l' || *fmt == 'z' || *fmt == 'L' || *fmt == 'h' || *fmt == 'j' || *fmt == 't') { if (*fmt != 'h') lng = 1; fmt++; }
        char c = *fmt++;
        if (c == 0) break;
        if (c == '%') { __oc('%'); count++; continue; }
        char *saved = __so; long ssn = __sn, ssc = __sc;
        char tmp[420];
        int w = width;
        if (left) { __so = tmp; __sn = 0; __sc = sizeof tmp; width = 0; zero = 0; }
        int n = 0;
        if (c == 'f' || c == 'g' || c == 'F' || c == 'e' || c == 'E' || c == 'G') {
            double d = va_arg(ap, double);
            if (plus && d >= 0) { __oc('+'); n++; if (width > 0) width--; }
            n += __put_dbl(d, prec, width, zero, c);
        } else if (c == 'd' || c == 'i') {
            long v = lng ? va_arg(ap, long) : va_arg(ap, int);
            if (plus && v >= 0) { __oc('+'); n++; if (width > 0) width--; }
            n += __put_num(v < 0 ? -(unsigned long)v : v, 10, width, zero, v < 0, 0);
        } else if (c == 'u') {
            unsigned long v = lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
            n += __put_num(v, 10, width, zero, 0, 0);
        } else if (c == 'x' || c == 'X') {
            unsigned long v = lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
            n += __put_num(v, 16, width, zero, 0, c == 'X');
        } else if (c == 'o') {
            unsigned long v = lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
            n += __put_num(v, 8, width, zero, 0, 0);
        } else if (c == 'p') {
            unsigned long v = va_arg(ap, unsigned long);
            __oc('0'); __oc('x'); n += 2 + __put_num(v, 16, 0, 0, 0, 0);
        } else if (c == 'c') {
            int ch = va_arg(ap, int);
            while (width > 1) { __oc(' '); width--; n++; }
            __oc(ch); n++;
        } else if (c == 's') {
            const char *str = va_arg(ap, const char *);
            if (!str) str = "(null)";
            int len = strlen(str);
            if (prec >= 0 && prec < len) len = prec;
            while (width > len) { __oc(' '); width--; n++; }
            for (int k = 0; k < len; k++) __oc(str[k]);
            n += len;
        } else { __oc('%'); __oc(c); n += 2; }
        if (left) {
            long got = __sn < (long)sizeof tmp ? __sn : (long)sizeof tmp - 1;
            __so = saved; __sn = ssn; __sc = ssc;
            for (long k = 0; k < got; k++) __oc(tmp[k]);
            for (long k = got; k < w; k++) { __oc(' '); n++; }
        }
        count += n;
    }
    return count;
}
//@ vprintf : __vfmt __oflush
int vprintf(const char *fmt, va_list ap) { __ofd = 1; int r = __vfmt(fmt, ap); __oflush(); return r; }
//@ printf : vprintf
int printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    return vprintf(fmt, ap);
}
//@ __stdin : 
FILE __stdin = {0};
//@ __stdout : 
FILE __stdout = {1};
//@ __stderr : 
FILE __stderr = {2};
//@ vfprintf : __vfmt __oflush
int vfprintf(FILE *f, const char *fmt, va_list ap) { __ofd = f->fd; int r = __vfmt(fmt, ap); __oflush(); __ofd = 1; return r; }
//@ fprintf : vfprintf
int fprintf(FILE *f, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    return vfprintf(f, fmt, ap);
}
//@ vsnprintf : __vfmt
int vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    char *saved = __so; long ssn = __sn, ssc = __sc;
    __so = buf; __sn = 0; __sc = cap;
    int r = __vfmt(fmt, ap);
    if (cap > 0) buf[__sn < (long)cap ? __sn : (long)cap - 1] = 0;
    __so = saved; __sn = ssn; __sc = ssc;
    return r;
}
//@ snprintf : vsnprintf
int snprintf(char *buf, size_t cap, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    return vsnprintf(buf, cap, fmt, ap);
}
//@ sprintf : vsnprintf
int sprintf(char *buf, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    return vsnprintf(buf, 1000000000, fmt, ap);
}
//@ fputs : write strlen
int fputs(const char *s, FILE *f) { write(f->fd, s, strlen(s)); return 0; }
//@ fputc : write
int fputc(int c, FILE *f) { char ch = c; write(f->fd, &ch, 1); return c; }
//@ putc : fputc
int putc(int c, FILE *f) { return fputc(c, f); }
//@ fwrite : write
size_t fwrite(const void *p, size_t sz, size_t n, FILE *f) { write(f->fd, p, sz * n); return n; }
//@ fflush : 
int fflush(FILE *f) { return 0; }
//@ fgetc : read
int fgetc(FILE *f) { char c; if (read(f->fd, &c, 1) != 1) return -1; return (unsigned char)c; }
//@ getc : fgetc
int getc(FILE *f) { return fgetc(f); }
//@ fgets : fgetc
char *fgets(char *buf, int n, FILE *f) {
    int i = 0;
    while (i + 1 < n) { int c = fgetc(f); if (c < 0) break; buf[i++] = c; if (c == '\n') break; }
    if (i == 0) return 0;
    buf[i] = 0;
    return buf;
}
//@ strncpy : 
char *strncpy(char *d, const char *s, size_t n) { size_t i = 0; while (i < n && s[i]) { d[i] = s[i]; i++; } while (i < n) d[i++] = 0; return d; }
//@ strncat : strlen
char *strncat(char *d, const char *s, size_t n) { char *p = d + strlen(d); while (n-- && *s) *p++ = *s++; *p = 0; return d; }
//@ strrchr : 
char *strrchr(const char *s, int c) { const char *r = 0; for (;; s++) { if (*s == (char)c) r = s; if (!*s) break; } return (char *)r; }
//@ strstr : strlen strncmp
char *strstr(const char *h, const char *n) { size_t l = strlen(n); for (; *h; h++) if (!strncmp(h, n, l)) return (char *)h; return l ? 0 : (char *)h; }
//@ memchr : 
void *memchr(const void *s, int c, size_t n) { const unsigned char *p = s; while (n--) { if (*p == (unsigned char)c) return (void *)p; p++; } return 0; }
//@ strdup : malloc strlen memcpy
char *strdup(const char *s) { size_t n = strlen(s) + 1; char *p = malloc(n); memcpy(p, s, n); return p; }
//@ toupper : 
int toupper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
//@ tolower : 
int tolower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
//@ isalpha : 
int isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
//@ isalnum : isalpha isdigit
int isalnum(int c) { return isalpha(c) || isdigit(c); }
//@ isupper : 
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
//@ islower : 
int islower(int c) { return c >= 'a' && c <= 'z'; }
//@ isxdigit : 
int isxdigit(int c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
//@ isprint : 
int isprint(int c) { return c >= 32 && c < 127; }
//@ ispunct : isprint isalnum
int ispunct(int c) { return isprint(c) && c != ' ' && !isalnum(c); }
//@ labs : 
long labs(long x) { return x < 0 ? -x : x; }
//@ strtol : isalnum
long strtol(const char *s, char **end, int base) {
    long v = 0; int neg = 0;
    while (*s == ' ' || *s == '\t' || *s == '\n') s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { s += 2; base = 16; }
    else if (base == 0 && s[0] == '0') base = 8;
    else if (base == 0) base = 10;
    for (;; s++) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'z') d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'Z') d = *s - 'A' + 10;
        else break;
        if (d >= base) break;
        v = v * base + d;
    }
    if (end) *end = (char *)s;
    return neg ? -v : v;
}
//@ atol : strtol
long atol(const char *s) { return strtol(s, 0, 10); }
//@ __rand_state : 
static unsigned long __rs = 1;
//@ srand : __rand_state
void srand(unsigned int s) { __rs = s; }
//@ rand : __rand_state
int rand(void) { __rs = __rs * 6364136223846793005UL + 1442695040888963407UL; return (int)((__rs >> 33) & 0x7fffffff); }
//@ abort : exit
void abort(void) { exit(134); }
//@ __assert_fail : fprintf abort __stderr
void __assert_fail(const char *e, const char *file, int line) { fprintf(&__stderr, "%s:%d: assertion failed: %s\n", file, line, e); abort(); }
//@ qsort : memcpy
static void __qswap(char *a, char *b, size_t sz) { char t; while (sz--) { t = *a; *a++ = *b; *b++ = t; } }
void qsort(void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *)) {
    char *a = base;
    while (n > 1) {
        if (n < 12) {                                              /* insertion sort */
            for (size_t i = 1; i < n; i++) for (size_t j = i; j > 0 && cmp(a + (j - 1) * sz, a + j * sz) > 0; j--) __qswap(a + (j - 1) * sz, a + j * sz, sz);
            return;
        }
        __qswap(a, a + (n / 2) * sz, sz);                          /* pivot (the middle) to the front */
        size_t i = 1, j = n - 1;
        for (;;) {
            while (i <= j && cmp(a + i * sz, a) < 0) i++;
            while (i <= j && cmp(a + j * sz, a) > 0) j--;
            if (i >= j) break;
            __qswap(a + i * sz, a + j * sz, sz);
            i++; j--;
        }
        __qswap(a, a + j * sz, sz);
        if (j < n - j - 1) { qsort(a, j, sz, cmp); a += (j + 1) * sz; n -= j + 1; }
        else { qsort(a + (j + 1) * sz, n - j - 1, sz, cmp); n = j; }
    }
}
//@ __ub_fail : fprintf abort __stderr
void __ub_fail(int kind, int line) {
    const char *m = "undefined behavior";
    if (kind == 1) m = "signed integer overflow";
    else if (kind == 2) m = "division by zero";
    else if (kind == 3) m = "shift exponent out of range";
    else if (kind == 4) m = "null pointer dereference";
    else if (kind == 5) m = "array index out of bounds";
    fprintf(&__stderr, "lpcc: runtime error: %s (line %d)\n", m, line);
    abort();
}
//@ live_state : __syscall6 calloc
/* A block of memory that survives a reload (hot reload, lpcc.live_*): the host passes a memfd as file 3 and the block is mapped at a fixed address.
   Without a host it is plain zeroed memory. The block must not hold pointers into the program's code. */
void *live_state(size_t n) {
    n = (n + 4095) & ~4095UL;
    long r = __syscall(77, 3, n, 0);                       /* ftruncate(3, n): fails when there is no host */
    if (r == 0) {
        long m = __syscall6(9, 0x20000000, n, 3, 0x11, 3, 0);   /* mmap(0x20000000, n, PROT_READ|PROT_WRITE, MAP_SHARED|MAP_FIXED, 3, 0) */
        if (m == 0x20000000) return (void *)m;
    }
    return calloc(1, n);
}
//@ usleep : 
int usleep(unsigned int us) { long ts[2]; ts[0] = us / 1000000; ts[1] = (long)(us % 1000000) * 1000; __syscall(35, (long)ts, 0, 0); return 0; }
//@ sleep : usleep
unsigned int sleep(unsigned int s) { usleep(s * 1000000u); return 0; }
//@ __errno_location : 
static int __errno_v;
int *__errno_location(void) { return &__errno_v; }
//@ setlocale : 
char *setlocale(int cat, const char *loc) { return "C"; }
//@ localeconv : 
struct lconv { char *decimal_point; char *thousands_sep; char *grouping; char *int_curr_symbol; char *currency_symbol; char *mon_decimal_point; char *mon_thousands_sep; char *mon_grouping; char *positive_sign; char *negative_sign; char int_frac_digits; char frac_digits; char p_cs_precedes; char p_sep_by_space; char n_cs_precedes; char n_sep_by_space; char p_sign_posn; char n_sign_posn; char int_p_cs_precedes; char int_n_cs_precedes; char int_p_sep_by_space; char int_n_sep_by_space; char int_p_sign_posn; char int_n_sign_posn; };
struct lconv *localeconv(void) {
    static struct lconv l;
    l.decimal_point = "."; l.thousands_sep = ""; l.grouping = ""; l.int_curr_symbol = ""; l.currency_symbol = ""; l.mon_decimal_point = ""; l.mon_thousands_sep = ""; l.mon_grouping = ""; l.positive_sign = ""; l.negative_sign = "";
    l.int_frac_digits = l.frac_digits = l.p_cs_precedes = l.p_sep_by_space = l.n_cs_precedes = l.n_sep_by_space = l.p_sign_posn = l.n_sign_posn = 127;
    return &l;
}
//@ isblank : 
int isblank(int c) { return c == ' ' || c == '\t'; }
//@ iscntrl : 
int iscntrl(int c) { return (c >= 0 && c < 32) || c == 127; }
//@ isgraph : 
int isgraph(int c) { return c > 32 && c < 127; }
//@ isascii : 
int isascii(int c) { return c >= 0 && c < 128; }
//@ llabs : 
long long llabs(long long x) { return x < 0 ? -x : x; }
//@ imaxabs : 
long imaxabs(long x) { return x < 0 ? -x : x; }
//@ div : 
typedef struct { int quot, rem; } div_t;
div_t div(int a, int b) { div_t r; r.quot = a / b; r.rem = a % b; return r; }
//@ ldiv : 
typedef struct { long quot, rem; } ldiv_t;
ldiv_t ldiv(long a, long b) { ldiv_t r; r.quot = a / b; r.rem = a % b; return r; }
//@ lldiv : 
typedef struct { long long quot, rem; } lldiv_t;
lldiv_t lldiv(long long a, long long b) { lldiv_t r; r.quot = a / b; r.rem = a % b; return r; }
//@ imaxdiv : 
typedef struct { long quot, rem; } imaxdiv_t;
imaxdiv_t imaxdiv(long a, long b) { imaxdiv_t r; r.quot = a / b; r.rem = a % b; return r; }
//@ strtoull : isalnum __errno_location
unsigned long strtoull(const char *s, char **end, int base) {
    unsigned long v = 0; int neg = 0, any = 0, over = 0;
    const char *st = s;
    while (*s == ' ' || (*s >= 9 && *s <= 13)) s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X') && isalnum(s[2])) { s += 2; base = 16; }
    else if (base == 0 && s[0] == '0') base = 8;
    else if (base == 0) base = 10;
    for (;; s++) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'z') d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'Z') d = *s - 'A' + 10;
        else break;
        if (d >= base) break;
        any = 1;
        if (v > (0xFFFFFFFFFFFFFFFFUL - d) / base) over = 1;
        v = v * base + d;
    }
    if (end) *end = (char *)(any ? s : st);
    if (over) { *__errno_location() = 34; return 0xFFFFFFFFFFFFFFFFUL; }
    return neg ? -v : v;
}
//@ strtoul : strtoull
unsigned long strtoul(const char *s, char **end, int base) { return strtoull(s, end, base); }
//@ strtoumax : strtoull
unsigned long strtoumax(const char *s, char **end, int base) { return strtoull(s, end, base); }
//@ strtoll : strtoull
long long strtoll(const char *s, char **end, int base) {
    const char *p = s; int neg = 0;
    while (*p == ' ' || (*p >= 9 && *p <= 13)) p++;
    if (*p == '-') { neg = 1; p++; } else if (*p == '+') p++;
    unsigned long v = strtoull(p, end, base);
    if (end && *end == p) *end = (char *)s;
    if (!neg && v > 0x7FFFFFFFFFFFFFFFUL) { *__errno_location() = 34; return 0x7FFFFFFFFFFFFFFFL; }
    if (neg && v > 0x8000000000000000UL) { *__errno_location() = 34; return -0x7FFFFFFFFFFFFFFFL - 1; }
    return neg ? (long long)(0 - v) : (long long)v;
}
//@ strtoimax : strtoll
long strtoimax(const char *s, char **end, int base) { return strtoll(s, end, base); }
//@ atoll : strtoll
long long atoll(const char *s) { return strtoll(s, 0, 10); }
//@ strtod : isdigit isspace __errno_location
double strtod(const char *s, char **end) {
    static const double p10[] = {1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
    const char *st = s;
    while (isspace(*s)) s++;
    int neg = 0;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    double r;
    if ((s[0] == 'i' || s[0] == 'I') && (s[1] == 'n' || s[1] == 'N') && (s[2] == 'f' || s[2] == 'F')) {
        s += 3;
        if ((s[0] == 'i' || s[0] == 'I') && (s[1] == 'n' || s[1] == 'N') && (s[2] == 'i' || s[2] == 'I') && (s[3] == 't' || s[3] == 'T') && (s[4] == 'y' || s[4] == 'Y')) s += 5;
        union { double d; unsigned long u; } x; x.u = 0x7FF0000000000000UL;
        if (end) *end = (char *)s;
        return neg ? -x.d : x.d;
    }
    if ((s[0] == 'n' || s[0] == 'N') && (s[1] == 'a' || s[1] == 'A') && (s[2] == 'n' || s[2] == 'N')) {
        union { double d; unsigned long u; } x; x.u = 0x7FF8000000000000UL;
        if (end) *end = (char *)(s + 3);
        return x.d;
    }
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {                       /* hexadecimal floating constant */
        const char *q = s + 2; double m = 0; int any = 0, e2 = 0;
        while (1) { int d = *q >= '0' && *q <= '9' ? *q - '0' : (*q | 32) >= 'a' && (*q | 32) <= 'f' ? (*q | 32) - 'a' + 10 : -1; if (d < 0) break; m = m * 16 + d; any = 1; q++; }
        if (*q == '.') { q++; while (1) { int d = *q >= '0' && *q <= '9' ? *q - '0' : (*q | 32) >= 'a' && (*q | 32) <= 'f' ? (*q | 32) - 'a' + 10 : -1; if (d < 0) break; m = m * 16 + d; e2 -= 4; any = 1; q++; } }
        if (any) {
            if (*q == 'p' || *q == 'P') { int en = 0, es = 1; q++; if (*q == '-') { es = -1; q++; } else if (*q == '+') q++; while (isdigit(*q)) { en = en * 10 + (*q - '0'); q++; } e2 += es * en; }
            while (e2 > 0) { m *= 2; e2--; } while (e2 < 0) { m /= 2; e2++; }
            if (end) *end = (char *)q;
            return neg ? -m : m;
        }
    }
    unsigned long mant = 0; int nd = 0, ex = 0, any = 0, dropped = 0;
    while (isdigit(*s)) { any = 1; if (nd < 19) { mant = mant * 10 + (*s - '0'); if (mant) nd++; } else { ex++; if (*s != '0') dropped = 1; } s++; }
    if (*s == '.') { s++; while (isdigit(*s)) { any = 1; if (nd < 19) { mant = mant * 10 + (*s - '0'); if (mant) nd++; ex--; } else if (*s != '0') dropped = 1; if (nd < 19 && mant == 0) ex--; s++; } }
    if (!any) { if (end) *end = (char *)st; return 0; }
    if (*s == 'e' || *s == 'E') {
        const char *q = s + 1; int es = 1, en = 0, ed = 0;
        if (*q == '-') { es = -1; q++; } else if (*q == '+') q++;
        while (isdigit(*q)) { if (en < 100000) en = en * 10 + (*q - '0'); q++; ed = 1; }
        if (ed) { ex += es * en; s = q; }
    }
    (void)dropped;
    r = (double)mant;
    if (mant != 0) {
        while (ex > 0) { int k = ex > 22 ? 22 : ex; r *= p10[k]; ex -= k; if (r > 1.7e308) { union { double d; unsigned long u; } x; x.u = 0x7FF0000000000000UL; *__errno_location() = 34; r = x.d; break; } }
        while (ex < 0) { int k = -ex > 22 ? 22 : -ex; r /= p10[k]; ex += k; if (r == 0) { *__errno_location() = 34; break; } }
    }
    if (end) *end = (char *)s;
    return neg ? -r : r;
}
//@ atof : strtod
double atof(const char *s) { return strtod(s, 0); }
//@ strtof : strtod
float strtof(const char *s, char **end) { return (float)strtod(s, end); }
//@ strtold : strtod
double strtold(const char *s, char **end) { return strtod(s, end); }
//@ bsearch : 
void *bsearch(const void *key, const void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *)) {
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const char *e = (const char *)base + mid * sz;
        int c = cmp(key, e);
        if (c == 0) return (void *)e;
        if (c < 0) hi = mid; else lo = mid + 1;
    }
    return 0;
}
//@ _Exit : 
void _Exit(int c) { __syscall(231, c, 0, 0); for (;;) ; }
//@ atexit : 
static void (*__atx[32])(void);
static int __natx;
int atexit(void (*f)(void)) { if (__natx >= 32) return -1; __atx[__natx++] = f; return 0; }
//@ at_quick_exit : 
static void (*__aqx[32])(void);
static int __naqx;
int at_quick_exit(void (*f)(void)) { if (__naqx >= 32) return -1; __aqx[__naqx++] = f; return 0; }
//@ quick_exit : at_quick_exit _Exit
void quick_exit(int c) { while (__naqx > 0) __aqx[--__naqx](); _Exit(c); }
//@ getenv : 
extern char **__environ;
char *getenv(const char *name) {
    if (!__environ) return 0;
    size_t n = 0;
    while (name[n]) n++;
    for (char **e = __environ; *e; e++) {
        size_t i = 0;
        while (i < n && (*e)[i] == name[i]) i++;
        if (i == n && (*e)[n] == '=') return *e + n + 1;
    }
    return 0;
}
//@ system : 
int system(const char *cmd) {
    if (!cmd) return 1;
    long pid = __syscall(57, 0, 0, 0);                      /* fork */
    if (pid < 0) return -1;
    if (pid == 0) {
        const char *argv[4]; argv[0] = "sh"; argv[1] = "-c"; argv[2] = cmd; argv[3] = 0;
        extern char **__environ;
        __syscall(59, (long)"/bin/sh", (long)argv, (long)__environ);
        __syscall(60, 127, 0, 0);
    }
    int st = 0;
    __syscall6(61, pid, (long)&st, 0, 0, 0, 0);               /* wait4 */
    return st;
}
//@ strpbrk : 
char *strpbrk(const char *s, const char *set) { for (; *s; s++) for (const char *p = set; *p; p++) if (*s == *p) return (char *)s; return 0; }
//@ strspn : 
size_t strspn(const char *s, const char *set) { size_t n = 0; for (; s[n]; n++) { const char *p = set; while (*p && *p != s[n]) p++; if (!*p) break; } return n; }
//@ strcspn : 
size_t strcspn(const char *s, const char *set) { size_t n = 0; for (; s[n]; n++) for (const char *p = set; *p; p++) if (s[n] == *p) return n; return n; }
//@ strtok_r : strspn strcspn
char *strtok_r(char *s, const char *delim, char **save) {
    if (!s) s = *save;
    if (!s) return 0;
    s += strspn(s, delim);
    if (!*s) { *save = 0; return 0; }
    char *e = s + strcspn(s, delim);
    if (*e) { *e = 0; *save = e + 1; } else *save = 0;
    return s;
}
//@ strtok : strtok_r
char *strtok(char *s, const char *delim) { static char *sv; return strtok_r(s, delim, &sv); }
//@ strcoll : strcmp
int strcoll(const char *a, const char *b) { return strcmp(a, b); }
//@ strxfrm : strlen strcpy
size_t strxfrm(char *d, const char *s, size_t n) { size_t l = strlen(s); if (n) { if (l < n) strcpy(d, s); else { memcpy(d, s, n - 1); d[n - 1] = 0; } } return l; }
//@ strerror : 
char *strerror(int e) {
    switch (e) {
    case 0: return "Success"; case 1: return "Operation not permitted"; case 2: return "No such file or directory"; case 4: return "Interrupted system call";
    case 5: return "Input/output error"; case 9: return "Bad file descriptor"; case 11: return "Resource temporarily unavailable"; case 12: return "Cannot allocate memory";
    case 13: return "Permission denied"; case 17: return "File exists"; case 20: return "Not a directory"; case 21: return "Is a directory"; case 22: return "Invalid argument";
    case 24: return "Too many open files"; case 28: return "No space left on device"; case 32: return "Broken pipe"; case 33: return "Numerical argument out of domain";
    case 34: return "Numerical result out of range"; case 84: return "Invalid or incomplete multibyte or wide character";
    }
    return "Unknown error";
}
//@ strnlen : 
size_t strnlen(const char *s, size_t n) { size_t i = 0; while (i < n && s[i]) i++; return i; }
//@ strndup : malloc strnlen memcpy
char *strndup(const char *s, size_t n) { size_t l = strnlen(s, n); char *p = malloc(l + 1); if (!p) return 0; memcpy(p, s, l); p[l] = 0; return p; }
//@ strcasecmp : tolower
int strcasecmp(const char *a, const char *b) { while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; } return tolower((unsigned char)*a) - tolower((unsigned char)*b); }
//@ strncasecmp : tolower
int strncasecmp(const char *a, const char *b, size_t n) { while (n && *a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; n--; } return n ? tolower((unsigned char)*a) - tolower((unsigned char)*b) : 0; }
//@ memccpy : 
void *memccpy(void *d, const void *s, int c, size_t n) { char *a = d; const char *b = s; while (n--) { *a = *b++; if (*a++ == (char)c) return a; } return 0; }
//@ mblen : 
int mblen(const char *s, size_t n) { if (!s) return 0; unsigned char c = *s; if (!c) return 0; int l = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : -1; return l > (int)n ? -1 : l; }
//@ mbtowc : mblen
int mbtowc(int *w, const char *s, size_t n) {
    if (!s) return 0;
    int l = mblen(s, n);
    if (l <= 0) return l;
    unsigned char c = *s;
    int v = l == 1 ? c : l == 2 ? c & 0x1F : l == 3 ? c & 0x0F : c & 7;
    for (int i = 1; i < l; i++) v = (v << 6) | (s[i] & 0x3F);
    if (w) *w = v;
    return l;
}
//@ wctomb : 
int wctomb(char *s, int w) {
    if (!s) return 0;
    unsigned v = (unsigned)w;
    if (v < 0x80) { s[0] = (char)v; return 1; }
    if (v < 0x800) { s[0] = (char)(0xC0 | (v >> 6)); s[1] = (char)(0x80 | (v & 0x3F)); return 2; }
    if (v < 0x10000) { s[0] = (char)(0xE0 | (v >> 12)); s[1] = (char)(0x80 | ((v >> 6) & 0x3F)); s[2] = (char)(0x80 | (v & 0x3F)); return 3; }
    s[0] = (char)(0xF0 | (v >> 18)); s[1] = (char)(0x80 | ((v >> 12) & 0x3F)); s[2] = (char)(0x80 | ((v >> 6) & 0x3F)); s[3] = (char)(0x80 | (v & 0x3F)); return 4;
}
//@ mbstowcs : mbtowc
size_t mbstowcs(int *d, const char *s, size_t n) { size_t k = 0; while (1) { int w; int l = mbtowc(&w, s, 4); if (l < 0) return (size_t)-1; if (l == 0) { if (d && k < n) d[k] = 0; return k; } if (d) { if (k >= n) return k; d[k] = w; } k++; s += l; } }
//@ wcstombs : wctomb
size_t wcstombs(char *d, const int *s, size_t n) { size_t k = 0; char b[4]; while (1) { int l = wctomb(b, *s); if (*s == 0) { if (d && k < n) d[k] = 0; return k; } if (d) { if (k + l > n) return k; memcpy(d, b, l); d += l; } k += l; s++; } }
