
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
void *malloc(size_t n) {
    if (__brk_cur == 0) { __brk_cur = (char *)__syscall(12, 0, 0, 0); __brk_end = __brk_cur; }
    n = (n + 15) & ~15;
    if (__brk_cur + n > __brk_end) {
        size_t grow = (n + 65535) & ~65535;
        __brk_end = (char *)__syscall(12, (long)(__brk_end + grow), 0, 0);
    }
    char *p = __brk_cur;
    __brk_cur += n;
    return p;
}
//@ free : 
void free(void *p) { }
//@ calloc : malloc memset
void *calloc(size_t a, size_t b) { char *p = malloc(a * b); memset(p, 0, a * b); return p; }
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
void qsort(void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *)) {
    char *a = base; char tmp[256];
    for (size_t i = 1; i < n; i++) {
        size_t j = i;
        while (j > 0 && cmp(a + (j - 1) * sz, a + j * sz) > 0) {
            for (size_t o = 0; o < sz; o += sizeof tmp) {
                size_t m = sz - o < sizeof tmp ? sz - o : sizeof tmp;
                memcpy(tmp, a + j * sz + o, m); memcpy(a + j * sz + o, a + (j - 1) * sz + o, m); memcpy(a + (j - 1) * sz + o, tmp, m);
            }
            j--;
        }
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
