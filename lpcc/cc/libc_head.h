#define __STDC__ 1
#define __STDC_VERSION__ 201112L
#define __STDC_HOSTED__ 1
#define __STDC_UTF_16__ 1
#define __STDC_UTF_32__ 1
#define __STDC_NO_COMPLEX__ 1
#define __LPCC__ 1
#define _Pragma(x)
#define alloca(n) __builtin_alloca(n)
#define __x86_64__ 1
#define __linux__ 1
#define __CHAR_BIT__ 8
#define __SIZEOF_INT128__ 16
typedef __int128 __int128_t;
typedef unsigned __int128 __uint128_t;
unsigned __int128 __udivti3(unsigned __int128, unsigned __int128);
unsigned __int128 __umodti3(unsigned __int128, unsigned __int128);
__int128 __divti3(__int128, __int128);
__int128 __modti3(__int128, __int128);
unsigned __int128 __ashlti3(unsigned __int128, int);
unsigned __int128 __lshrti3(unsigned __int128, int);
__int128 __ashrti3(__int128, int);
typedef unsigned long size_t;
typedef long ssize_t;
typedef long intptr_t;
typedef unsigned long uintptr_t;
typedef long va_list[3];
#define bool _Bool
#define NULL ((void *)0)
#define EOF (-1)
#define true 1
#define false 0
#define INT_MAX 2147483647
#define INT_MIN (-2147483647 - 1)
#define UINT_MAX 4294967295u
#define LONG_MAX 9223372036854775807
#define CHAR_BIT 8
long __syscall(long n, long a, long b, long c);
long __syscall6(long n, long a, long b, long c, long d, long e, long f);
void *live_state(size_t n);
int usleep(unsigned int us);
unsigned int sleep(unsigned int s);
void exit(int c);
long write(int fd, const void *buf, size_t n);
long read(int fd, void *buf, size_t n);
size_t strlen(const char *s);
int putchar(int c);
int puts(const char *s);
int getchar(void);
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *x, const void *y, size_t n);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strcpy(char *d, const char *s);
char *strcat(char *d, const char *s);
char *strchr(const char *s, int c);
int abs(int x);
int isdigit(int c);
int isspace(int c);
int atoi(const char *s);
void *malloc(size_t n);
void free(void *p);
void *calloc(size_t a, size_t b);
void *realloc(void *p, size_t n);
void *aligned_alloc(size_t al, size_t n);
int posix_memalign(void **out, size_t al, size_t n);
static int __put_num(unsigned long v, int base, int width, int zero, int neg, int upper);
static double __va_ld(va_list ap);
typedef struct { int fd; int flags; int ug; int rpos; int rlen; int wlen; char *buf; } FILE;
typedef long fpos_t;
#define BUFSIZ 4096
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define FILENAME_MAX 4096
#define FOPEN_MAX 16
#define L_tmpnam 20
#define TMP_MAX 238328
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2
#ifdef __LPCC_OBJ
extern FILE *stdin, *stdout, *stderr;
#else
extern FILE __stdin, __stdout, __stderr;
#define stdin (&__stdin)
#define stdout (&__stdout)
#define stderr (&__stderr)
#endif
int vprintf(const char *fmt, va_list ap);
int printf(const char *fmt, ...);
int vfprintf(FILE *f, const char *fmt, va_list ap);
int fprintf(FILE *f, const char *fmt, ...);
int vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap);
int snprintf(char *buf, size_t cap, const char *fmt, ...);
int sprintf(char *buf, const char *fmt, ...);
int fputs(const char *s, FILE *f);
int fputc(int c, FILE *f);
int putc(int c, FILE *f);
size_t fwrite(const void *p, size_t sz, size_t n, FILE *f);
int fflush(FILE *f);
int *__errno_location(void);
int fgetc(FILE *f);
int getc(FILE *f);
#define getc_unlocked(f) getc(f)
#define putc_unlocked(c, f) fputc(c, f)
#define flockfile(f) ((void)(f))
#define funlockfile(f) ((void)(f))
char *fgets(char *buf, int n, FILE *f);
FILE *fopen(const char *path, const char *mode);
int fseeko(FILE *f, long off, int whence);
long ftello(FILE *f);
FILE *freopen(const char *path, const char *mode, FILE *f);
FILE *fdopen(int fd, const char *mode);
int fclose(FILE *f);
size_t fread(void *p, size_t sz, size_t n, FILE *f);
int fseek(FILE *f, long off, int whence);
long ftell(FILE *f);
void rewind(FILE *f);
int fgetpos(FILE *f, fpos_t *pos);
int fsetpos(FILE *f, const fpos_t *pos);
int feof(FILE *f);
int ferror(FILE *f);
void clearerr(FILE *f);
int fileno(FILE *f);
int ungetc(int c, FILE *f);
int setvbuf(FILE *f, char *buf, int mode, size_t size);
void setbuf(FILE *f, char *buf);
int remove(const char *path);
int rename(const char *a, const char *b);
void perror(const char *s);
FILE *tmpfile(void);
char *tmpnam(char *s);
ssize_t getline(char **line, size_t *cap, FILE *f);
ssize_t getdelim(char **line, size_t *cap, int delim, FILE *f);
int putchar(int c);
int sscanf(const char *s, const char *fmt, ...);
int vsscanf(const char *s, const char *fmt, va_list ap);
int fscanf(FILE *f, const char *fmt, ...);
int vfscanf(FILE *f, const char *fmt, va_list ap);
int scanf(const char *fmt, ...);
int vscanf(const char *fmt, va_list ap);
char *strncpy(char *d, const char *s, size_t n);
char *strncat(char *d, const char *s, size_t n);
char *strrchr(const char *s, int c);
char *strstr(const char *h, const char *n);
void *memchr(const void *s, int c, size_t n);
char *strdup(const char *s);
int toupper(int c);
int tolower(int c);
int isalpha(int c);
int isalnum(int c);
int isupper(int c);
int islower(int c);
int isxdigit(int c);
int isprint(int c);
int ispunct(int c);
long labs(long x);
long strtol(const char *s, char **end, int base);
long atol(const char *s);
void srand(unsigned int s);
int rand(void);
void abort(void);
void __ub_fail(int kind, int line);
void __assert_fail(const char *e, const char *file, int line);
void qsort(void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *));
#define RAND_MAX 2147483647
#ifdef __LPCC_OBJ
#define assert(e) ((e) ? (void)0 : (fputs("assertion failed: " #e "\n", stderr), abort()))
#else
#define assert(e) ((e) ? (void)0 : __assert_fail(#e, __FILE__, __LINE__))
#endif
#define static_assert _Static_assert
typedef struct { _Alignas(16) char __c; } max_align_t;
#define alignas _Alignas
#define alignof _Alignof
#define noreturn _Noreturn
#define __alignas_is_defined 1
#define __alignof_is_defined 1
#define offsetof(t, m) ((size_t)&((t *)0)->m)
typedef signed char int8_t;
typedef short int16_t;
typedef int int32_t;
typedef long int64_t;
typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;
typedef unsigned long uint64_t;
typedef long intmax_t;
typedef unsigned long uintmax_t;
typedef long ptrdiff_t;
typedef int wchar_t;
typedef unsigned short char16_t;
typedef unsigned int char32_t;
typedef int atomic_int;
typedef unsigned int atomic_uint;
typedef long atomic_long;
typedef unsigned long atomic_ulong;
typedef long atomic_llong;
typedef unsigned long atomic_ullong;
typedef char atomic_char;
typedef short atomic_short;
typedef _Bool atomic_bool;
#define atomic_load(p) (*(p))
#define atomic_store(p, v) (*(p) = (v))
#define atomic_init(p, v) (*(p) = (v))
#define atomic_fetch_add(p, v) ((*(p) += (v)) - (v))
#define atomic_fetch_sub(p, v) ((*(p) -= (v)) + (v))
#define INT8_MAX 127
#define INT8_MIN (-128)
#define INT16_MAX 32767
#define INT16_MIN (-32768)
#define INT32_MAX 2147483647
#define INT32_MIN (-2147483647 - 1)
#define INT64_MAX 9223372036854775807L
#define INT64_MIN (-9223372036854775807L - 1)
#define UINT8_MAX 255
#define UINT16_MAX 65535
#define UINT32_MAX 4294967295u
#define UINT64_MAX 18446744073709551615UL
#define SIZE_MAX 18446744073709551615UL
#define INTPTR_MAX 9223372036854775807L
#define LONG_MIN (-9223372036854775807L - 1)
#define ULONG_MAX 18446744073709551615UL
#define LLONG_MAX 9223372036854775807L
#define LLONG_MIN (-9223372036854775807L - 1)
#define ULLONG_MAX 18446744073709551615UL
#define SHRT_MAX 32767
#define SHRT_MIN (-32768)
#define USHRT_MAX 65535
#define SCHAR_MAX 127
#define SCHAR_MIN (-128)
#define UCHAR_MAX 255
#define CHAR_MAX 127
#define CHAR_MIN (-128)
#define PRId8 "d"
#define PRId16 "d"
#define PRId32 "d"
#define PRId64 "ld"
#define PRIi64 "ld"
#define PRIu8 "u"
#define PRIu16 "u"
#define PRIu32 "u"
#define PRIu64 "lu"
#define PRIx32 "x"
#define PRIx64 "lx"
#define PRIX64 "lX"
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1

struct tm { int tm_sec; int tm_min; int tm_hour; int tm_mday; int tm_mon; int tm_year; int tm_wday; int tm_yday; int tm_isdst; long tm_gmtoff; const char *tm_zone; };
typedef void (*sighandler_t)(int);
typedef struct { unsigned long __bits[16]; } sigset_t;
struct sigaction { sighandler_t sa_handler; sigset_t sa_mask; int sa_flags; void (*sa_restorer)(void); };
typedef unsigned long thrd_t;
typedef int (*thrd_start_t)(void *);
typedef struct { int __s; int __t; int __owner; int __cnt; } mtx_t;
typedef struct { int __seq; } cnd_t;
typedef int once_flag;
typedef int tss_t;
typedef void (*tss_dtor_t)(void *);
typedef unsigned int wint_t;
typedef struct { int __c; int __n; } mbstate_t;
//# __builtin.h
#define __ATOMIC_RELAXED 0
#define __ATOMIC_CONSUME 1
#define __ATOMIC_ACQUIRE 2
#define __ATOMIC_RELEASE 3
#define __ATOMIC_ACQ_REL 4
#define __ATOMIC_SEQ_CST 5
#define __ATOMIC_RELAXED 0
#define __ATOMIC_CONSUME 1
#define __ATOMIC_ACQUIRE 2
#define __ATOMIC_RELEASE 3
#define __ATOMIC_ACQ_REL 4
#define __ATOMIC_SEQ_CST 5
#define __atomic_is_lock_free(n, p) ((n) <= 8)
#define __atomic_always_lock_free(n, p) ((n) <= 8)
#define __atomic_load(p, r, m) ((void)(*(r) = *(volatile __typeof__(*(p)) *)(p)))
#define __atomic_store(p, v, m) __atomic_store_n(p, *(v), m)
#define __atomic_exchange(p, v, r, m) ((void)(*(r) = __atomic_exchange_n(p, *(v), m)))
#define __atomic_compare_exchange(p, e, d, w, s, f) __atomic_compare_exchange_n(p, e, *(d), w, s, f)
#define __atomic_load_n(p, m) (*(volatile __typeof__(*(p)) *)(p))
#define __atomic_exchange_n(p, v, m) ({ __typeof__(*(p)) __x = (v); __asm__ volatile(".intel_syntax\nxchg [%1], %0" : "+r"(__x) : "r"(p) : "memory"); __x; })
#define __atomic_store_n(p, v, m) ((void)__atomic_exchange_n(p, v, m))
#define __atomic_fetch_add(p, v, m) ({ __typeof__(*(p)) __a = (v); __asm__ volatile(".intel_syntax\nlock; xadd [%1], %0" : "+r"(__a) : "r"(p) : "memory", "cc"); __a; })
#define __atomic_fetch_sub(p, v, m) __atomic_fetch_add(p, -(__typeof__(*(p)))(v), m)
#define __atomic_add_fetch(p, v, m) ({ __typeof__(*(p)) __d = (v); (__typeof__(*(p)))(__atomic_fetch_add(p, __d, m) + __d); })
#define __atomic_sub_fetch(p, v, m) ({ __typeof__(*(p)) __d = (v); (__typeof__(*(p)))(__atomic_fetch_sub(p, __d, m) - __d); })
#define __sync_val_compare_and_swap(p, o, n) ({ __typeof__(*(p)) __o = (o), __n = (n); __asm__ volatile(".intel_syntax\nlock; cmpxchg [%2], %1" : "+a"(__o) : "r"(__n), "r"(p) : "memory", "cc"); __o; })
#define __sync_bool_compare_and_swap(p, o, n) ({ __typeof__(*(p)) __w = (o); __sync_val_compare_and_swap(p, __w, n) == __w; })
#define __atomic_compare_exchange_n(p, e, d, w, s, f) ({ __typeof__(*(p)) *__e = (e); __typeof__(*(p)) __w = *__e, __g = __sync_val_compare_and_swap(p, __w, d); int __ok = __g == __w; if (!__ok) *__e = __g; __ok; })
#define __lp_fetch_op(p, v, op) ({ __typeof__(*(p)) __m = (v), __c = *(volatile __typeof__(*(p)) *)(p); for (;;) { __typeof__(*(p)) __s = __sync_val_compare_and_swap(p, __c, (__typeof__(*(p)))(__c op __m)); if (__s == __c) break; __c = __s; } __c; })
#define __atomic_fetch_or(p, v, m) __lp_fetch_op(p, v, |)
#define __atomic_fetch_and(p, v, m) __lp_fetch_op(p, v, &)
#define __atomic_fetch_xor(p, v, m) __lp_fetch_op(p, v, ^)
#define __atomic_or_fetch(p, v, m) ({ __typeof__(*(p)) __k = (v); (__typeof__(*(p)))(__lp_fetch_op(p, __k, |) | __k); })
#define __atomic_and_fetch(p, v, m) ({ __typeof__(*(p)) __k = (v); (__typeof__(*(p)))(__lp_fetch_op(p, __k, &) & __k); })
#define __sync_fetch_and_add(p, v) __atomic_fetch_add(p, v, 5)
#define __sync_fetch_and_sub(p, v) __atomic_fetch_sub(p, v, 5)
#define __sync_add_and_fetch(p, v) __atomic_add_fetch(p, v, 5)
#define __sync_sub_and_fetch(p, v) __atomic_sub_fetch(p, v, 5)
#define __sync_fetch_and_or(p, v) __lp_fetch_op(p, v, |)
#define __sync_fetch_and_and(p, v) __lp_fetch_op(p, v, &)
#define __sync_lock_test_and_set(p, v) __atomic_exchange_n(p, v, 2)
#define __sync_lock_release(p) ((void)(*(volatile __typeof__(*(p)) *)(p) = 0))
static void __sync_synchronize(void) { __asm__ volatile (".intel_syntax\nmfence"); }
#define __builtin_ia32_pause() __asm__ volatile(".intel_syntax\npause")
#define __builtin_expect(x, y) (x)
#define __builtin_unreachable() ((void)0)
#define __builtin_prefetch(...) ((void)0)
#define __builtin_trap() (*(volatile int *)0 = 0)
static int __builtin_ctz(unsigned x) { int n = 0; if (!(x & 0xffff)) { n += 16; x >>= 16; } if (!(x & 0xff)) { n += 8; x >>= 8; } if (!(x & 15)) { n += 4; x >>= 4; } if (!(x & 3)) { n += 2; x >>= 2; } return n + !(x & 1); }
static int __builtin_ctzll(unsigned long x) { return (unsigned)x ? __builtin_ctz((unsigned)x) : 32 + __builtin_ctz((unsigned)(x >> 32)); }
static int __builtin_clz(unsigned x) { int n = 0; if (!(x & 0xffff0000u)) { n += 16; x <<= 16; } if (!(x & 0xff000000u)) { n += 8; x <<= 8; } if (!(x & 0xf0000000u)) { n += 4; x <<= 4; } if (!(x & 0xc0000000u)) { n += 2; x <<= 2; } return n + !(x & 0x80000000u); }
static int __builtin_clzll(unsigned long x) { return (x >> 32) ? __builtin_clz((unsigned)(x >> 32)) : 32 + __builtin_clz((unsigned)x); }
static int __builtin_ffs(int x) { return x ? __builtin_ctz((unsigned)x) + 1 : 0; }
static int __builtin_popcount(unsigned x) { x -= x >> 1 & 0x55555555; x = (x & 0x33333333) + (x >> 2 & 0x33333333); return (int)(((x + (x >> 4)) & 0x0f0f0f0f) * 0x01010101 >> 24); }
static int __builtin_popcountl(unsigned long x) { x -= x >> 1 & 0x5555555555555555UL; x = (x & 0x3333333333333333UL) + (x >> 2 & 0x3333333333333333UL); return (int)(((x + (x >> 4)) & 0x0f0f0f0f0f0f0f0fUL) * 0x0101010101010101UL >> 56); }
static int __builtin_popcountll(unsigned long long x) { return __builtin_popcountl(x); }
static int __builtin_parity(unsigned x) { return __builtin_popcount(x) & 1; }
static int __builtin_parityl(unsigned long x) { return __builtin_popcountl(x) & 1; }
static int __builtin_parityll(unsigned long long x) { return __builtin_popcountll(x) & 1; }
static int __builtin_ffsl(long x) { return x ? __builtin_ctzll((unsigned long)x) + 1 : 0; }
static int __builtin_ffsll(long long x) { return x ? __builtin_ctzll((unsigned long)x) + 1 : 0; }
static int __builtin_clzl(unsigned long x) { return __builtin_clzll(x); }
static int __builtin_ctzl(unsigned long x) { return __builtin_ctzll(x); }
#define __builtin_add_overflow(a, b, r) (*(r) = (__typeof__(*(r)))((unsigned long long)(a) + (unsigned long long)(b)), sizeof(*(r)) < 8 ? (long long)*(r) != (long long)(a) + (long long)(b) : ((__typeof__(*(r)))-1 < 0 ? ((((long long)(a) ^ (long long)*(r)) & ((long long)(b) ^ (long long)*(r))) < 0) : ((unsigned long long)*(r) < (unsigned long long)(a))))
#define __builtin_sub_overflow(a, b, r) (*(r) = (__typeof__(*(r)))((unsigned long long)(a) - (unsigned long long)(b)), sizeof(*(r)) < 8 ? (long long)*(r) != (long long)(a) - (long long)(b) : ((__typeof__(*(r)))-1 < 0 ? ((((long long)(a) ^ (long long)(b)) & ((long long)(a) ^ (long long)*(r))) < 0) : ((unsigned long long)(a) < (unsigned long long)(b))))
#define __builtin_mul_overflow(a, b, r) (*(r) = (__typeof__(*(r)))((unsigned long long)(a) * (unsigned long long)(b)), sizeof(*(r)) < 8 ? (long long)*(r) != (long long)(a) * (long long)(b) : ((__typeof__(*(r)))-1 < 0 ? ((long long)(a) != 0 && ((long long)*(r) / (long long)(a) != (long long)(b) || ((long long)(a) == -1 && (long long)(b) < 0 && (long long)*(r) < 0))) : ((unsigned long long)(a) != 0 && (unsigned long long)*(r) / (unsigned long long)(a) != (unsigned long long)(b))))
void *memcpy(void *, const void *, unsigned long);
void *memmove(void *, const void *, unsigned long);
void *memset(void *, int, unsigned long);
int memcmp(const void *, const void *, unsigned long);
unsigned long strlen(const char *);
int strcmp(const char *, const char *);
char *strcpy(char *, const char *);
int abs(int);
long labs(long);
double fabs(double);
double sqrt(double);
#define __builtin_memcpy memcpy
#define __builtin_memmove memmove
#define __builtin_memset memset
#define __builtin_memcmp memcmp
#define __builtin_strlen strlen
#define __builtin_strcmp strcmp
#define __builtin_strcpy strcpy
#define __builtin_abs abs
#define __builtin_labs labs
#define __builtin_fabs fabs
#define __builtin_sqrt sqrt
#define __builtin_inf() (1.0 / 0.0)
#define __builtin_huge_val() (1.0 / 0.0)
#define __builtin_nan(s) (0.0 / 0.0)
static unsigned short __builtin_bswap16(unsigned short x) { return (unsigned short)((x >> 8) | (x << 8)); }
static unsigned __builtin_bswap32(unsigned x) { return (x >> 24) | ((x >> 8) & 0xff00) | ((x << 8) & 0xff0000) | (x << 24); }
static unsigned long __builtin_bswap64(unsigned long x) { return ((unsigned long)__builtin_bswap32((unsigned)x) << 32) | __builtin_bswap32((unsigned)(x >> 32)); }
//# complex.h
#include <math.h>
#define complex _Complex
#define _Complex_I (1.0fi)
#define I _Complex_I
#define CMPLX(x, y) ((double _Complex)(x) + _Complex_I * (double)(y))
#define CMPLXF(x, y) ((float _Complex)(x) + _Complex_I * (float)(y))
static double creal(double _Complex z) { return __real__ z; }
static double cimag(double _Complex z) { return __imag__ z; }
static float crealf(float _Complex z) { return __real__ z; }
static float cimagf(float _Complex z) { return __imag__ z; }
static double cabs(double _Complex z) { return hypot(__real__ z, __imag__ z); }
static float cabsf(float _Complex z) { return (float)hypot(__real__ z, __imag__ z); }
static double carg(double _Complex z) { return atan2(__imag__ z, __real__ z); }
static float cargf(float _Complex z) { return (float)atan2(__imag__ z, __real__ z); }
static double _Complex conj(double _Complex z) { double _Complex r; __real__ r = __real__ z; __imag__ r = -(__imag__ z); return r; }
static float _Complex conjf(float _Complex z) { float _Complex r; __real__ r = __real__ z; __imag__ r = -(__imag__ z); return r; }
static double _Complex cproj(double _Complex z) { return z; }
static double _Complex cexp(double _Complex z) { double e = exp(__real__ z); double _Complex r; __real__ r = e * cos(__imag__ z); __imag__ r = e * sin(__imag__ z); return r; }
static double _Complex clog(double _Complex z) { double _Complex r; __real__ r = log(cabs(z)); __imag__ r = carg(z); return r; }
static double _Complex csqrt(double _Complex z) {
    double x = __real__ z, y = __imag__ z;
    double _Complex r;
    if (x == 0 && y == 0) { __real__ r = 0; __imag__ r = y; return r; }
    double a = sqrt((hypot(x, y) + fabs(x)) / 2);
    if (x >= 0) { __real__ r = a; __imag__ r = y / (2 * a); }
    else { __real__ r = fabs(y) / (2 * a); __imag__ r = copysign(a, y); }
    return r;
}
static double _Complex cpow(double _Complex z, double _Complex w) { double _Complex r; if (__real__ z == 0 && __imag__ z == 0) { __real__ r = 0; __imag__ r = 0; return r; } return cexp(w * clog(z)); }
static double _Complex csin(double _Complex z) { double x = __real__ z, y = __imag__ z; double _Complex r; __real__ r = sin(x) * cosh(y); __imag__ r = cos(x) * sinh(y); return r; }
static double _Complex ccos(double _Complex z) { double x = __real__ z, y = __imag__ z; double _Complex r; __real__ r = cos(x) * cosh(y); __imag__ r = -(sin(x) * sinh(y)); return r; }
static double _Complex ctan(double _Complex z) { return csin(z) / ccos(z); }
static double _Complex csinh(double _Complex z) { double x = __real__ z, y = __imag__ z; double _Complex r; __real__ r = sinh(x) * cos(y); __imag__ r = cosh(x) * sin(y); return r; }
static double _Complex ccosh(double _Complex z) { double x = __real__ z, y = __imag__ z; double _Complex r; __real__ r = cosh(x) * cos(y); __imag__ r = sinh(x) * sin(y); return r; }
static double _Complex ctanh(double _Complex z) { return csinh(z) / ccosh(z); }
static float _Complex cexpf(float _Complex z) { return (float _Complex)cexp((double _Complex)z); }
static float _Complex csqrtf(float _Complex z) { return (float _Complex)csqrt((double _Complex)z); }
//# assert.h
#ifdef NDEBUG
#undef assert
#define assert(e) ((void)0)
#endif
//# errno.h
int *__errno_location(void);
#define errno (*__errno_location())
#define EPERM 1
#define ENOENT 2
#define ESRCH 3
#define EINTR 4
#define EIO 5
#define ENXIO 6
#define E2BIG 7
#define ENOEXEC 8
#define EBADF 9
#define ECHILD 10
#define EAGAIN 11
#define ENOMEM 12
#define EACCES 13
#define EFAULT 14
#define EBUSY 16
#define EEXIST 17
#define EXDEV 18
#define ENODEV 19
#define ENOTDIR 20
#define EISDIR 21
#define EINVAL 22
#define ENFILE 23
#define EMFILE 24
#define ENOTTY 25
#define EFBIG 27
#define ENOSPC 28
#define ESPIPE 29
#define EROFS 30
#define EMLINK 31
#define EPIPE 32
#define EDOM 33
#define ERANGE 34
#define EILSEQ 84
#define ENOTBLK 15
#define ETXTBSY 26
#define EDEADLK 35
#define ENAMETOOLONG 36
#define ENOLCK 37
#define ENOSYS 38
#define ENOTEMPTY 39
#define ELOOP 40
#define EWOULDBLOCK 11
#define ENOTSUP 95
#define EOPNOTSUPP 95
#define EOVERFLOW 75
#define EPROTO 71
#define ENOTSOCK 88
#define EADDRINUSE 98
#define ECONNRESET 104
#define ETIMEDOUT 110
#define ECONNREFUSED 111
#define EINPROGRESS 115
//# float.h
#define FLT_RADIX 2
#define FLT_MANT_DIG 24
#define DBL_MANT_DIG 53
#define LDBL_MANT_DIG 53
#define FLT_DIG 6
#define DBL_DIG 15
#define LDBL_DIG 15
#define DECIMAL_DIG 17
#define FLT_DECIMAL_DIG 9
#define DBL_DECIMAL_DIG 17
#define LDBL_DECIMAL_DIG 17
#define FLT_MIN_EXP (-125)
#define DBL_MIN_EXP (-1021)
#define LDBL_MIN_EXP (-1021)
#define FLT_MAX_EXP 128
#define DBL_MAX_EXP 1024
#define LDBL_MAX_EXP 1024
#define FLT_MIN_10_EXP (-37)
#define DBL_MIN_10_EXP (-307)
#define LDBL_MIN_10_EXP (-307)
#define FLT_MAX_10_EXP 38
#define DBL_MAX_10_EXP 308
#define LDBL_MAX_10_EXP 308
#define FLT_MAX 3.40282346638528859812e+38F
#define DBL_MAX 1.79769313486231570815e+308
#define LDBL_MAX 1.79769313486231570815e+308
#define FLT_MIN 1.17549435082228750797e-38F
#define DBL_MIN 2.22507385850720138309e-308
#define LDBL_MIN 2.22507385850720138309e-308
#define FLT_EPSILON 1.19209289550781250000e-7F
#define DBL_EPSILON 2.22044604925031308085e-16
#define LDBL_EPSILON 2.22044604925031308085e-16
#define FLT_TRUE_MIN 1.40129846432481707092e-45F
#define DBL_TRUE_MIN 4.94065645841246544177e-324
#define LDBL_TRUE_MIN 4.94065645841246544177e-324
#define FLT_HAS_SUBNORM 1
#define DBL_HAS_SUBNORM 1
#define LDBL_HAS_SUBNORM 1
#define FLT_EVAL_METHOD 0
#define FLT_ROUNDS 1
//# iso646.h
#define and &&
#define and_eq &=
#define bitand &
#define bitor |
#define compl ~
#define not !
#define not_eq !=
#define or ||
#define or_eq |=
#define xor ^
#define xor_eq ^=
//# inttypes.h
typedef signed char int_least8_t;
typedef short int_least16_t;
typedef int int_least32_t;
typedef long int_least64_t;
typedef unsigned char uint_least8_t;
typedef unsigned short uint_least16_t;
typedef unsigned int uint_least32_t;
typedef unsigned long uint_least64_t;
typedef signed char int_fast8_t;
typedef long int_fast16_t;
typedef long int_fast32_t;
typedef long int_fast64_t;
typedef unsigned char uint_fast8_t;
typedef unsigned long uint_fast16_t;
typedef unsigned long uint_fast32_t;
typedef unsigned long uint_fast64_t;
#define INT_LEAST8_MAX 127
#define INT_LEAST16_MAX 32767
#define INT_LEAST32_MAX 2147483647
#define INT_LEAST64_MAX 9223372036854775807L
#define UINT_LEAST8_MAX 255
#define UINT_LEAST16_MAX 65535
#define UINT_LEAST32_MAX 4294967295u
#define UINT_LEAST64_MAX 18446744073709551615UL
#define INT_FAST8_MAX 127
#define INT_FAST16_MAX 9223372036854775807L
#define INT_FAST32_MAX 9223372036854775807L
#define INT_FAST64_MAX 9223372036854775807L
#define UINT_FAST8_MAX 255
#define UINT_FAST16_MAX 18446744073709551615UL
#define UINT_FAST32_MAX 18446744073709551615UL
#define UINT_FAST64_MAX 18446744073709551615UL
#define INTMAX_MAX 9223372036854775807L
#define INTMAX_MIN (-9223372036854775807L - 1)
#define UINTMAX_MAX 18446744073709551615UL
#define INTPTR_MIN (-9223372036854775807L - 1)
#define UINTPTR_MAX 18446744073709551615UL
#define PTRDIFF_MAX 9223372036854775807L
#define PTRDIFF_MIN (-9223372036854775807L - 1)
#define SIG_ATOMIC_MAX 2147483647
#define SIG_ATOMIC_MIN (-2147483647 - 1)
#define WCHAR_MAX 2147483647
#define WCHAR_MIN (-2147483647 - 1)
#define WINT_MAX 4294967295u
#define WINT_MIN 0u
#define INT8_C(c) c
#define INT16_C(c) c
#define INT32_C(c) c
#define INT64_C(c) c##L
#define UINT8_C(c) c
#define UINT16_C(c) c
#define UINT32_C(c) c##u
#define UINT64_C(c) c##UL
#define INTMAX_C(c) c##L
#define UINTMAX_C(c) c##UL
#define PRIdLEAST8 "d"
#define PRIdLEAST16 "d"
#define PRIdLEAST32 "d"
#define PRIdLEAST64 "ld"
#define PRIdFAST8 "d"
#define PRIdFAST16 "ld"
#define PRIdFAST32 "ld"
#define PRIdFAST64 "ld"
#define PRIdMAX "ld"
#define PRIdPTR "ld"
#define PRIi8 "i"
#define PRIi16 "i"
#define PRIi32 "i"
#define PRIiMAX "ld"
#define PRIiPTR "ld"
#define PRIuMAX "lu"
#define PRIuPTR "lu"
#define PRIuLEAST8 "u"
#define PRIuLEAST16 "u"
#define PRIuLEAST32 "u"
#define PRIuLEAST64 "lu"
#define PRIuFAST8 "u"
#define PRIuFAST16 "lu"
#define PRIuFAST32 "lu"
#define PRIuFAST64 "lu"
#define PRIo8 "o"
#define PRIo16 "o"
#define PRIo32 "o"
#define PRIo64 "lo"
#define PRIoMAX "lo"
#define PRIx8 "x"
#define PRIx16 "x"
#define PRIxMAX "lx"
#define PRIxPTR "lx"
#define PRIX8 "X"
#define PRIX16 "X"
#define PRIX32 "X"
#define PRIXMAX "lX"
#define PRIXPTR "lX"
#define SCNd8 "hhd"
#define SCNd16 "hd"
#define SCNd32 "d"
#define SCNd64 "ld"
#define SCNdMAX "ld"
#define SCNdPTR "ld"
#define SCNi32 "i"
#define SCNi64 "li"
#define SCNu8 "hhu"
#define SCNu16 "hu"
#define SCNu32 "u"
#define SCNu64 "lu"
#define SCNuMAX "lu"
#define SCNo32 "o"
#define SCNo64 "lo"
#define SCNx32 "x"
#define SCNx64 "lx"
typedef struct { intmax_t quot, rem; } imaxdiv_t;
intmax_t imaxabs(intmax_t x);
imaxdiv_t imaxdiv(intmax_t a, intmax_t b);
intmax_t strtoimax(const char *s, char **end, int base);
uintmax_t strtoumax(const char *s, char **end, int base);
//# locale.h
#define LC_CTYPE 0
#define LC_NUMERIC 1
#define LC_TIME 2
#define LC_COLLATE 3
#define LC_MONETARY 4
#define LC_MESSAGES 5
#define LC_ALL 6
struct lconv { char *decimal_point; char *thousands_sep; char *grouping; char *int_curr_symbol; char *currency_symbol; char *mon_decimal_point; char *mon_thousands_sep; char *mon_grouping; char *positive_sign; char *negative_sign; char int_frac_digits; char frac_digits; char p_cs_precedes; char p_sep_by_space; char n_cs_precedes; char n_sep_by_space; char p_sign_posn; char n_sign_posn; char int_p_cs_precedes; char int_n_cs_precedes; char int_p_sep_by_space; char int_n_sep_by_space; char int_p_sign_posn; char int_n_sign_posn; };
char *setlocale(int cat, const char *loc);
struct lconv *localeconv(void);
//# stdlib.h
typedef struct { int quot, rem; } div_t;
typedef struct { long quot, rem; } ldiv_t;
typedef struct { long long quot, rem; } lldiv_t;
#define MB_CUR_MAX 4
long long llabs(long long x);
div_t div(int a, int b);
ldiv_t ldiv(long a, long b);
lldiv_t lldiv(long long a, long long b);
long long atoll(const char *s);
double atof(const char *s);
double strtod(const char *s, char **end);
float strtof(const char *s, char **end);
long double strtold(const char *s, char **end);
long long strtoll(const char *s, char **end, int base);
unsigned long strtoul(const char *s, char **end, int base);
unsigned long long strtoull(const char *s, char **end, int base);
void *bsearch(const void *key, const void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *));
int atexit(void (*f)(void));
int at_quick_exit(void (*f)(void));
void quick_exit(int c);
void _Exit(int c);
char *getenv(const char *name);
int mkstemp(char *tmpl);
FILE *popen(const char *cmd, const char *mode);
int pclose(FILE *f);
int system(const char *cmd);
int mblen(const char *s, size_t n);
int mbtowc(wchar_t *w, const char *s, size_t n);
int wctomb(char *s, wchar_t w);
size_t mbstowcs(wchar_t *d, const char *s, size_t n);
size_t wcstombs(char *d, const wchar_t *s, size_t n);
//# string.h
char *strpbrk(const char *s, const char *set);
size_t strspn(const char *s, const char *set);
size_t strcspn(const char *s, const char *set);
char *strtok(char *s, const char *delim);
char *strtok_r(char *s, const char *delim, char **save);
int strcoll(const char *a, const char *b);
size_t strxfrm(char *d, const char *s, size_t n);
char *strerror(int e);
size_t strnlen(const char *s, size_t n);
char *strndup(const char *s, size_t n);
int strcasecmp(const char *a, const char *b);
int strncasecmp(const char *a, const char *b, size_t n);
void *memccpy(void *d, const void *s, int c, size_t n);
//# ctype.h
int isblank(int c);
int iscntrl(int c);
int isgraph(int c);
int isascii(int c);
//# math.h
#define M_E 2.7182818284590452354
#define M_LOG2E 1.4426950408889634074
#define M_LOG10E 0.43429448190325182765
#define M_LN2 0.69314718055994530942
#define M_LN10 2.30258509299404568402
#define M_PI 3.14159265358979323846
#define M_PI_2 1.57079632679489661923
#define M_PI_4 0.78539816339744830962
#define M_1_PI 0.31830988618379067154
#define M_2_PI 0.63661977236758134308
#define M_2_SQRTPI 1.12837916709551257390
#define M_SQRT2 1.41421356237309504880
#define M_SQRT1_2 0.70710678118654752440
#define HUGE_VAL (1.0/0.0)
#define HUGE_VALF ((float)(1.0/0.0))
#define HUGE_VALL (1.0/0.0)
#define INFINITY ((float)(1.0/0.0))
#define NAN ((float)(0.0/0.0))
#define FP_NAN 0
#define FP_INFINITE 1
#define FP_ZERO 2
#define FP_SUBNORMAL 3
#define FP_NORMAL 4
#define FP_ILOGB0 (-2147483647-1)
#define FP_ILOGBNAN (-2147483647-1)
#define MATH_ERRNO 1
#define MATH_ERREXCEPT 2
#define math_errhandling 1
typedef float float_t;
typedef double double_t;
#define fpclassify(x) ((x) != (x) ? 0 : (x) - (x) != 0 ? 1 : (x) == 0 ? 2 : ((x) < 2.2250738585072014e-308 && (x) > -2.2250738585072014e-308) ? 3 : 4)
#define isnan(x) ((x) != (x))
#define isinf(x) ((x) == (x) && (x) - (x) != 0)
#define isfinite(x) ((x) - (x) == 0)
#define isnormal(x) (fpclassify(x) == 4)
#define signbit(x) (1.0 / ((x) == 0 ? (x) : ((x) < 0 ? -1.0 : 1.0)) < 0)
#define isgreater(a,b) ((a) > (b))
#define isgreaterequal(a,b) ((a) >= (b))
#define isless(a,b) ((a) < (b))
#define islessequal(a,b) ((a) <= (b))
#define islessgreater(a,b) ((a) < (b) || (a) > (b))
#define isunordered(a,b) ((a) != (a) || (b) != (b))
double sin(double);
float sinf(float);
long double sinl(long double);
double cos(double);
float cosf(float);
long double cosl(long double);
double tan(double);
float tanf(float);
long double tanl(long double);
double asin(double);
float asinf(float);
long double asinl(long double);
double acos(double);
float acosf(float);
long double acosl(long double);
double atan(double);
float atanf(float);
long double atanl(long double);
double sinh(double);
float sinhf(float);
long double sinhl(long double);
double cosh(double);
float coshf(float);
long double coshl(long double);
double tanh(double);
float tanhf(float);
long double tanhl(long double);
double asinh(double);
float asinhf(float);
long double asinhl(long double);
double acosh(double);
float acoshf(float);
long double acoshl(long double);
double atanh(double);
float atanhf(float);
long double atanhl(long double);
double exp(double);
float expf(float);
long double expl(long double);
double exp2(double);
float exp2f(float);
long double exp2l(long double);
double expm1(double);
float expm1f(float);
long double expm1l(long double);
double log(double);
float logf(float);
long double logl(long double);
double log2(double);
float log2f(float);
long double log2l(long double);
double log10(double);
float log10f(float);
long double log10l(long double);
double log1p(double);
float log1pf(float);
long double log1pl(long double);
double sqrt(double);
float sqrtf(float);
long double sqrtl(long double);
double cbrt(double);
float cbrtf(float);
long double cbrtl(long double);
double fabs(double);
float fabsf(float);
long double fabsl(long double);
double floor(double);
float floorf(float);
long double floorl(long double);
double ceil(double);
float ceilf(float);
long double ceill(long double);
double trunc(double);
float truncf(float);
long double truncl(long double);
double round(double);
float roundf(float);
long double roundl(long double);
double rint(double);
float rintf(float);
long double rintl(long double);
double nearbyint(double);
float nearbyintf(float);
long double nearbyintl(long double);
double logb(double);
float logbf(float);
long double logbl(long double);
double erf(double);
float erff(float);
long double erfl(long double);
double erfc(double);
float erfcf(float);
long double erfcl(long double);
double tgamma(double);
float tgammaf(float);
long double tgammal(long double);
double lgamma(double);
float lgammaf(float);
long double lgammal(long double);
double atan2(double, double);
float atan2f(float, float);
long double atan2l(long double, long double);
double pow(double, double);
float powf(float, float);
long double powl(long double, long double);
double fmod(double, double);
float fmodf(float, float);
long double fmodl(long double, long double);
double hypot(double, double);
float hypotf(float, float);
long double hypotl(long double, long double);
double fmin(double, double);
float fminf(float, float);
long double fminl(long double, long double);
double fmax(double, double);
float fmaxf(float, float);
long double fmaxl(long double, long double);
double fdim(double, double);
float fdimf(float, float);
long double fdiml(long double, long double);
double copysign(double, double);
float copysignf(float, float);
long double copysignl(long double, long double);
double remainder(double, double);
float remainderf(float, float);
long double remainderl(long double, long double);
double nextafter(double, double);
float nextafterf(float, float);
long double nextafterl(long double, long double);
double ldexp(double x, int e);
double frexp(double x, int *e);
double modf(double x, double *ip);
double scalbn(double x, int e);
double fma(double x, double y, double z);
long lround(double x);
long long llround(double x);
long lrint(double x);
long long llrint(double x);
int ilogb(double x);
double nan(const char *s);
float ldexpf(float x, int e);
float frexpf(float x, int *e);
float modff(float x, float *ip);
float scalbnf(float x, int e);
float fmaf(float x, float y, float z);
long lroundf(float x);
long long llroundf(float x);
long lrintf(float x);
long long llrintf(float x);
int ilogbf(float x);
float nanf(const char *s);
long double ldexpl(long double x, int e);
long double frexpl(long double x, int *e);
long double modfl(long double x, long double *ip);
long double scalbnl(long double x, int e);
long double fmal(long double x, long double y, long double z);
long lroundl(long double x);
long long llroundl(long double x);
long lrintl(long double x);
long long llrintl(long double x);
int ilogbl(long double x);
long double nanl(const char *s);
//# time.h
typedef long time_t;
typedef long clock_t;
typedef int clockid_t;
#define CLOCKS_PER_SEC 1000000
#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 1
#define CLOCK_PROCESS_CPUTIME_ID 2
#define TIME_UTC 1
struct timespec { time_t tv_sec; long tv_nsec; };
time_t time(time_t *t);
clock_t clock(void);
double difftime(time_t a, time_t b);
int clock_gettime(clockid_t id, struct timespec *ts);
int timespec_get(struct timespec *ts, int base);
int nanosleep(const struct timespec *req, struct timespec *rem);
struct tm *gmtime(const time_t *t);
struct tm *gmtime_r(const time_t *t, struct tm *out);
struct tm *localtime(const time_t *t);
struct tm *localtime_r(const time_t *t, struct tm *out);
time_t mktime(struct tm *tm);
time_t timegm(struct tm *tm);
size_t strftime(char *s, size_t max, const char *fmt, const struct tm *tm);
char *asctime(const struct tm *tm);
char *ctime(const time_t *t);
//# sys/types.h
typedef int pid_t;
typedef long off_t;
typedef long off64_t;
typedef unsigned int mode_t;
typedef unsigned int uid_t;
typedef unsigned int gid_t;
typedef unsigned long dev_t;
typedef unsigned long ino_t;
typedef unsigned long nlink_t;
typedef long blksize_t;
typedef long blkcnt_t;
//# sys/stat.h
#include <sys/types.h>
#include <time.h>
struct stat { dev_t st_dev; ino_t st_ino; nlink_t st_nlink; mode_t st_mode; uid_t st_uid; gid_t st_gid; int __pad0; dev_t st_rdev; off_t st_size; blksize_t st_blksize; blkcnt_t st_blocks; struct timespec st_atim; struct timespec st_mtim; struct timespec st_ctim; long __unused[3]; };
#define S_IFMT 0170000
#define S_IFDIR 0040000
#define S_IFCHR 0020000
#define S_IFBLK 0060000
#define S_IFREG 0100000
#define S_IFIFO 0010000
#define S_IFLNK 0120000
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#define S_ISLNK(m) (((m) & S_IFMT) == S_IFLNK)
#define S_ISCHR(m) (((m) & S_IFMT) == S_IFCHR)
#define S_ISBLK(m) (((m) & S_IFMT) == S_IFBLK)
#define S_ISFIFO(m) (((m) & S_IFMT) == S_IFIFO)
#define S_IRUSR 0400
#define S_IWUSR 0200
#define S_IXUSR 0100
#define S_IRWXU 0700
#define S_IRWXG 070
#define S_IRWXO 07
#define S_ISUID 04000
#define S_ISGID 02000
#define S_ISVTX 01000
#define S_IRGRP 040
#define S_IWGRP 020
#define S_IXGRP 010
#define S_IROTH 04
#define S_IWOTH 02
#define S_IXOTH 01
int stat(const char *path, struct stat *st);
int fstat(int fd, struct stat *st);
int lstat(const char *path, struct stat *st);
int mkdir(const char *path, mode_t mode);
int chmod(const char *path, mode_t mode);
int fchmod(int fd, mode_t mode);
mode_t umask(mode_t m);
#define st_atime st_atim.tv_sec
#define st_mtime st_mtim.tv_sec
#define st_ctime st_ctim.tv_sec
//# sys/ioctl.h
int ioctl(int fd, unsigned long req, ...);
#define FIONBIO 0x5421
#define FIONREAD 0x541B
//# unistd.h
#include <sys/types.h>
#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4
long read(int fd, void *buf, size_t n);
long write(int fd, const void *buf, size_t n);
int close(int fd);
long lseek(int fd, long off, int whence);
int unlink(const char *path);
int access(const char *path, int mode);
int getpid(void);
int isatty(int fd);
int dup(int fd);
int dup2(int a, int b);
char *getcwd(char *buf, size_t n);
int chdir(const char *path);
int fsync(int fd);
int fdatasync(int fd);
int ftruncate(int fd, off_t len);
ssize_t pread(int fd, void *buf, size_t n, off_t off);
ssize_t pwrite(int fd, const void *buf, size_t n, off_t off);
uid_t geteuid(void);
uid_t getuid(void);
gid_t getgid(void);
pid_t getpgrp(void);
pid_t setsid(void);
pid_t fork(void);
void _exit(int c);
int pipe(int fd[2]);
int setpgid(pid_t p, pid_t g);
uid_t geteuid(void);
gid_t getegid(void);
int fchown(int fd, uid_t u, gid_t g);
ssize_t readlink(const char *path, char *buf, size_t n);
int rmdir(const char *path);
long sysconf(int name);
#define _SC_PAGESIZE 30
#define _SC_PAGE_SIZE 30
int link(const char *a, const char *b);
int symlink(const char *a, const char *b);
//# fcntl.h
#include <sys/types.h>
struct flock { short l_type; short l_whence; off_t l_start; off_t l_len; pid_t l_pid; };
#define F_RDLCK 0
#define F_WRLCK 1
#define F_UNLCK 2
#define F_GETLK 5
#define F_SETLK 6
#define F_SETLKW 7
#define O_NOFOLLOW 0400000
#define O_SYNC 04010000
#define O_LARGEFILE 0
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 64
#define O_EXCL 128
#define O_TRUNC 512
#define O_APPEND 1024
#define O_NONBLOCK 2048
#define O_CLOEXEC 02000000
#define O_DIRECTORY 0200000
#define O_NOCTTY 0400
#define FD_CLOEXEC 1
#define F_GETFD 1
#define F_SETFD 2
#define F_GETFL 3
#define F_SETFL 4
int fcntl(int fd, int cmd, ...);
int open(const char *path, int flags, ...);
//# sys/mman.h
#define PROT_NONE 0
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#define MAP_SHARED 1
#define MAP_PRIVATE 2
#define MAP_FIXED 0x10
#define MAP_ANONYMOUS 0x20
#define MAP_ANON 0x20
#define MAP_32BIT 0x40
#define MAP_NORESERVE 0x4000
#define MAP_FAILED ((void *)-1)
#define MADV_DONTNEED 4
#define MREMAP_MAYMOVE 1
void *mmap(void *addr, size_t len, int prot, int flags, int fd, long off);
void *mremap(void *old, size_t oldlen, size_t newlen, int flags, ...);
#define MREMAP_MAYMOVE 1
int munmap(void *addr, size_t len);
int mprotect(void *addr, size_t len, int prot);
int madvise(void *addr, size_t len, int advice);
void *mremap(void *addr, size_t olen, size_t nlen, int flags, ...);
//# dlfcn.h
#define RTLD_LAZY 1
#define RTLD_NOW 2
#define RTLD_GLOBAL 0x100
#define RTLD_LOCAL 0
#define RTLD_DEFAULT ((void *)0)
void *dlopen(const char *name, int flags);
void *dlsym(void *h, const char *name);
int dlclose(void *h);
char *dlerror(void);
//# sys/wait.h
#define WNOHANG 1
#define WEXITSTATUS(s) (((s) & 0xff00) >> 8)
#define WTERMSIG(s) ((s) & 0x7f)
#define WIFEXITED(s) (WTERMSIG(s) == 0)
#define WIFSIGNALED(s) (((signed char)(((s) & 0x7f) + 1) >> 1) > 0)
#define WIFSTOPPED(s) (((s) & 0xff) == 0x7f)
int wait(int *status);
int waitpid(int pid, int *status, int options);
//# sys/time.h
struct timeval { long tv_sec; long tv_usec; };
struct itimerval { struct timeval it_interval; struct timeval it_value; };
#define ITIMER_REAL 0
#define ITIMER_VIRTUAL 1
#define ITIMER_PROF 2
int gettimeofday(struct timeval *tv, void *tz);
int utimes(const char *path, const struct timeval tv[2]);
int setitimer(int which, const struct itimerval *nv, struct itimerval *ov);
//# sys/resource.h
#include <sys/time.h>
struct rusage { struct timeval ru_utime; struct timeval ru_stime; long ru_maxrss; long ru_ixrss; long ru_idrss; long ru_isrss; long ru_minflt; long ru_majflt; long ru_nswap; long ru_inblock; long ru_oublock; long ru_msgsnd; long ru_msgrcv; long ru_nsignals; long ru_nvcsw; long ru_nivcsw; };
#define RUSAGE_SELF 0
#define RUSAGE_CHILDREN -1
int getrusage(int who, struct rusage *ru);
//# dirent.h
#include <sys/types.h>
typedef struct __dirstream DIR;
struct dirent { ino_t d_ino; off_t d_off; unsigned short d_reclen; unsigned char d_type; char d_name[256]; };
#define DT_UNKNOWN 0
#define DT_FIFO 1
#define DT_CHR 2
#define DT_DIR 4
#define DT_BLK 6
#define DT_REG 8
#define DT_LNK 10
DIR *opendir(const char *path);
struct dirent *readdir(DIR *d);
int closedir(DIR *d);
void rewinddir(DIR *d);
//# utime.h
#include <sys/types.h>
struct utimbuf { long actime; long modtime; };
int utime(const char *path, const struct utimbuf *t);
//# pwd.h
#include <sys/types.h>
struct passwd { char *pw_name; char *pw_passwd; uid_t pw_uid; gid_t pw_gid; char *pw_gecos; char *pw_dir; char *pw_shell; };
struct passwd *getpwuid(uid_t uid);
struct passwd *getpwnam(const char *name);
//# sys/select.h
#include <sys/types.h>
#include <time.h>
typedef struct { unsigned long fds_bits[16]; } fd_set;
#define FD_SETSIZE 1024
#define FD_SET(d, s) ((s)->fds_bits[(d) / 64] |= 1UL << ((d) % 64))
#define FD_CLR(d, s) ((s)->fds_bits[(d) / 64] &= ~(1UL << ((d) % 64)))
#define FD_ISSET(d, s) (((s)->fds_bits[(d) / 64] >> ((d) % 64)) & 1)
#define FD_ZERO(s) do { for (int __i = 0; __i < 16; __i++) (s)->fds_bits[__i] = 0; } while (0)
struct timeval;
int select(int n, fd_set *r, fd_set *w, fd_set *e, struct timeval *t);
//# sys/socket.h
#include <sys/types.h>
#include <sys/select.h>
typedef unsigned int socklen_t;
typedef unsigned short sa_family_t;
struct sockaddr { sa_family_t sa_family; char sa_data[14]; };
struct sockaddr_storage { sa_family_t ss_family; char __pad[126]; };
struct iovec { void *iov_base; size_t iov_len; };
struct msghdr { void *msg_name; socklen_t msg_namelen; struct iovec *msg_iov; size_t msg_iovlen; void *msg_control; size_t msg_controllen; int msg_flags; };
#define AF_UNSPEC 0
#define AF_UNIX 1
#define AF_LOCAL 1
#define AF_INET 2
#define AF_INET6 10
#define PF_UNSPEC 0
#define PF_INET 2
#define PF_INET6 10
#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define SOCK_RAW 3
#define SOCK_NONBLOCK 04000
#define SOCK_CLOEXEC 02000000
#define SOL_SOCKET 1
#define SO_REUSEADDR 2
#define SO_ERROR 4
#define SO_TYPE 3
#define SO_BROADCAST 6
#define SO_SNDBUF 7
#define SO_RCVBUF 8
#define SO_KEEPALIVE 9
#define SO_LINGER 13
struct linger { int l_onoff; int l_linger; };
#define SO_RCVTIMEO 20
#define SO_SNDTIMEO 21
#define SOMAXCONN 4096
#define MSG_PEEK 2
#define MSG_DONTWAIT 64
#define MSG_NOSIGNAL 0x4000
#define SHUT_RD 0
#define SHUT_WR 1
#define SHUT_RDWR 2
int socket(int domain, int type, int protocol);
int bind(int fd, const struct sockaddr *a, socklen_t l);
int listen(int fd, int backlog);
int accept(int fd, struct sockaddr *a, socklen_t *l);
int connect(int fd, const struct sockaddr *a, socklen_t l);
int getsockname(int fd, struct sockaddr *a, socklen_t *l);
int getpeername(int fd, struct sockaddr *a, socklen_t *l);
int getsockopt(int fd, int lvl, int name, void *v, socklen_t *l);
int setsockopt(int fd, int lvl, int name, const void *v, socklen_t l);
ssize_t send(int fd, const void *b, size_t n, int fl);
ssize_t recv(int fd, void *b, size_t n, int fl);
ssize_t sendto(int fd, const void *b, size_t n, int fl, const struct sockaddr *a, socklen_t l);
ssize_t recvfrom(int fd, void *b, size_t n, int fl, struct sockaddr *a, socklen_t *l);
ssize_t sendmsg(int fd, const struct msghdr *m, int fl);
ssize_t recvmsg(int fd, struct msghdr *m, int fl);
int shutdown(int fd, int how);
//# sys/un.h
#include <sys/socket.h>
struct sockaddr_un { sa_family_t sun_family; char sun_path[108]; };
//# netinet/in.h
#include <sys/socket.h>
#include <stdint.h>
typedef unsigned short in_port_t;
typedef unsigned int in_addr_t;
struct in_addr { in_addr_t s_addr; };
struct in6_addr { union { unsigned char __u6_addr8[16]; unsigned short __u6_addr16[8]; unsigned int __u6_addr32[4]; } __in6_u; };
#define s6_addr __in6_u.__u6_addr8
struct sockaddr_in { sa_family_t sin_family; in_port_t sin_port; struct in_addr sin_addr; unsigned char sin_zero[8]; };
struct sockaddr_in6 { sa_family_t sin6_family; in_port_t sin6_port; uint32_t sin6_flowinfo; struct in6_addr sin6_addr; uint32_t sin6_scope_id; };
#define INADDR_ANY ((in_addr_t)0)
#define INADDR_LOOPBACK ((in_addr_t)0x7f000001)
#define IPPROTO_IP 0
#define IPPROTO_TCP 6
#define IPPROTO_UDP 17
#define IPPROTO_IPV6 41
#define IPV6_V6ONLY 26
#define INET_ADDRSTRLEN 16
#define INET6_ADDRSTRLEN 46
uint32_t htonl(uint32_t x);
uint16_t htons(uint16_t x);
uint32_t ntohl(uint32_t x);
uint16_t ntohs(uint16_t x);
//# netinet/tcp.h
#define TCP_NODELAY 1
#define TCP_MAXSEG 2
#define TCP_CORK 3
#define TCP_KEEPIDLE 4
//# arpa/inet.h
#include <netinet/in.h>
int inet_pton(int af, const char *src, void *dst);
const char *inet_ntop(int af, const void *src, char *dst, socklen_t size);
in_addr_t inet_addr(const char *s);
char *inet_ntoa(struct in_addr in);
//# netdb.h
#include <sys/socket.h>
#include <netinet/in.h>
struct addrinfo { int ai_flags; int ai_family; int ai_socktype; int ai_protocol; socklen_t ai_addrlen; struct sockaddr *ai_addr; char *ai_canonname; struct addrinfo *ai_next; };
struct hostent { char *h_name; char **h_aliases; int h_addrtype; int h_length; char **h_addr_list; };
struct servent { char *s_name; char **s_aliases; int s_port; char *s_proto; };
#define h_addr h_addr_list[0]
#define AI_PASSIVE 1
#define AI_CANONNAME 2
#define AI_NUMERICHOST 4
#define AI_NUMERICSERV 0x400
#define NI_NUMERICHOST 1
#define NI_NUMERICSERV 2
#define NI_MAXHOST 1025
#define NI_MAXSERV 32
#define EAI_NONAME -2
#define EAI_AGAIN -3
#define EAI_FAIL -4
#define EAI_FAMILY -6
#define EAI_SOCKTYPE -7
#define EAI_SERVICE -8
#define EAI_MEMORY -10
#define EAI_SYSTEM -11
int getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **res);
void freeaddrinfo(struct addrinfo *res);
const char *gai_strerror(int e);
int getnameinfo(const struct sockaddr *a, socklen_t l, char *host, socklen_t hl, char *serv, socklen_t sl, int flags);
extern int *__h_errno_location(void);
#define h_errno (*__h_errno_location())
#define HOST_NOT_FOUND 1
#define TRY_AGAIN 2
#define NO_RECOVERY 3
#define NO_DATA 4
struct hostent *gethostbyname(const char *name);
struct servent *getservbyname(const char *name, const char *proto);
//# syslog.h
#define LOG_EMERG 0
#define LOG_ALERT 1
#define LOG_CRIT 2
#define LOG_ERR 3
#define LOG_WARNING 4
#define LOG_NOTICE 5
#define LOG_INFO 6
#define LOG_DEBUG 7
#define LOG_PID 1
#define LOG_CONS 2
#define LOG_USER 8
#define LOG_DAEMON 24
void openlog(const char *ident, int option, int facility);
void syslog(int pri, const char *fmt, ...);
void closelog(void);
//# poll.h
struct pollfd { int fd; short events; short revents; };
#define POLLIN 1
#define POLLPRI 2
#define POLLOUT 4
#define POLLERR 8
#define POLLHUP 16
#define POLLNVAL 32
int poll(struct pollfd *fds, unsigned long n, int timeout);
//# setjmp.h
typedef long jmp_buf[25];
typedef long sigjmp_buf[25];
int setjmp(jmp_buf env);
int _setjmp(jmp_buf env);
void longjmp(jmp_buf env, int val);
void _longjmp(jmp_buf env, int val);
#define sigsetjmp(e, s) setjmp(e)
#define siglongjmp(e, v) longjmp(e, v)
//# signal.h
typedef int sig_atomic_t;
typedef sighandler_t __sighandler_t;
#define SIG_DFL ((sighandler_t)0)
#define SIG_IGN ((sighandler_t)1)
#define SIG_ERR ((sighandler_t)-1)
#define SIGHUP 1
#define SIGINT 2
#define SIGQUIT 3
#define SIGILL 4
#define SIGTRAP 5
#define SIGABRT 6
#define SIGBUS 7
#define SIGFPE 8
#define SIGKILL 9
#define SIGUSR1 10
#define SIGSEGV 11
#define SIGUSR2 12
#define SIGPIPE 13
#define SIGALRM 14
#define SIGTERM 15
#define SIGCHLD 17
#define SIGPROF 27
#define SIGWINCH 28
#define SIGCONT 18
#define SIGSTOP 19
#define SA_RESTART 0x10000000
#define SA_NODEFER 0x40000000
#define SA_SIGINFO 4
sighandler_t signal(int sig, sighandler_t h);
int raise(int sig);
int sigaction(int sig, const struct sigaction *act, struct sigaction *old);
int sigemptyset(sigset_t *s);
int sigfillset(sigset_t *s);
int sigaddset(sigset_t *s, int sig);
int sigdelset(sigset_t *s, int sig);
int sigismember(const sigset_t *s, int sig);
int kill(int pid, int sig);
unsigned int alarm(unsigned int sec);
//# stdatomic.h
typedef enum { memory_order_relaxed, memory_order_consume, memory_order_acquire, memory_order_release, memory_order_acq_rel, memory_order_seq_cst } memory_order;
long __a_load(const void *p, int size);
long __a_rmw(int op, void *p, long v, int size);
int __a_cmpxchg(void *p, void *expected, long desired, int size);
void __a_fence(void);
#define ATOMIC_VAR_INIT(v) (v)
#define ATOMIC_BOOL_LOCK_FREE 2
#define ATOMIC_CHAR_LOCK_FREE 2
#define ATOMIC_SHORT_LOCK_FREE 2
#define ATOMIC_INT_LOCK_FREE 2
#define ATOMIC_LONG_LOCK_FREE 2
#define ATOMIC_LLONG_LOCK_FREE 2
#define ATOMIC_POINTER_LOCK_FREE 2
typedef _Atomic _Bool atomic_bool;
typedef _Atomic char atomic_char;
typedef _Atomic signed char atomic_schar;
typedef _Atomic unsigned char atomic_uchar;
typedef _Atomic short atomic_short;
typedef _Atomic unsigned short atomic_ushort;
typedef _Atomic int atomic_int;
typedef _Atomic unsigned int atomic_uint;
typedef _Atomic long atomic_long;
typedef _Atomic unsigned long atomic_ulong;
typedef _Atomic long long atomic_llong;
typedef _Atomic unsigned long long atomic_ullong;
typedef _Atomic long atomic_intptr_t;
typedef _Atomic unsigned long atomic_uintptr_t;
typedef _Atomic unsigned long atomic_size_t;
typedef _Atomic long atomic_ptrdiff_t;
typedef _Atomic long atomic_intmax_t;
typedef _Atomic unsigned long atomic_uintmax_t;
typedef struct { int __v; } atomic_flag;
#define ATOMIC_FLAG_INIT { 0 }
#define atomic_init(p, v) (*(p) = (v))
#define atomic_load(p) ((typeof(*(p)))__a_load((const void *)(p), sizeof(*(p))))
#define atomic_load_explicit(p, o) atomic_load(p)
#define atomic_store(p, v) ((void)__a_rmw(0, (void *)(p), (long)(v), sizeof(*(p))))
#define atomic_store_explicit(p, v, o) atomic_store(p, v)
#define atomic_exchange(p, v) ((typeof(*(p)))__a_rmw(0, (void *)(p), (long)(v), sizeof(*(p))))
#define atomic_exchange_explicit(p, v, o) atomic_exchange(p, v)
#define atomic_fetch_add(p, v) ((typeof(*(p)))__a_rmw(1, (void *)(p), (long)(v), sizeof(*(p))))
#define atomic_fetch_sub(p, v) ((typeof(*(p)))__a_rmw(2, (void *)(p), (long)(v), sizeof(*(p))))
#define atomic_fetch_or(p, v) ((typeof(*(p)))__a_rmw(3, (void *)(p), (long)(v), sizeof(*(p))))
#define atomic_fetch_xor(p, v) ((typeof(*(p)))__a_rmw(4, (void *)(p), (long)(v), sizeof(*(p))))
#define atomic_fetch_and(p, v) ((typeof(*(p)))__a_rmw(5, (void *)(p), (long)(v), sizeof(*(p))))
#define atomic_fetch_add_explicit(p, v, o) atomic_fetch_add(p, v)
#define atomic_fetch_sub_explicit(p, v, o) atomic_fetch_sub(p, v)
#define atomic_fetch_or_explicit(p, v, o) atomic_fetch_or(p, v)
#define atomic_fetch_xor_explicit(p, v, o) atomic_fetch_xor(p, v)
#define atomic_fetch_and_explicit(p, v, o) atomic_fetch_and(p, v)
#define atomic_compare_exchange_strong(p, e, d) __a_cmpxchg((void *)(p), (void *)(e), (long)(d), sizeof(*(p)))
#define atomic_compare_exchange_weak(p, e, d) atomic_compare_exchange_strong(p, e, d)
#define atomic_compare_exchange_strong_explicit(p, e, d, s, f) atomic_compare_exchange_strong(p, e, d)
#define atomic_compare_exchange_weak_explicit(p, e, d, s, f) atomic_compare_exchange_strong(p, e, d)
#define atomic_is_lock_free(p) 1
#define atomic_thread_fence(o) __a_fence()
#define atomic_signal_fence(o) ((void)0)
#define kill_dependency(x) (x)
#define atomic_flag_test_and_set(f) ((int)__a_rmw(0, (void *)&(f)->__v, 1, 4))
#define atomic_flag_test_and_set_explicit(f, o) atomic_flag_test_and_set(f)
#define atomic_flag_clear(f) ((void)__a_rmw(0, (void *)&(f)->__v, 0, 4))
#define atomic_flag_clear_explicit(f, o) atomic_flag_clear(f)
//# threads.h
#include <time.h>
#define thrd_success 0
#define thrd_busy 1
#define thrd_error 2
#define thrd_nomem 3
#define thrd_timedout 4
#define mtx_plain 0
#define mtx_recursive 1
#define mtx_timed 2
#define ONCE_FLAG_INIT 0
#define TSS_DTOR_ITERATIONS 4
#define thread_local _Thread_local
int thrd_create(thrd_t *t, thrd_start_t fn, void *arg);
int thrd_join(thrd_t t, int *res);
int thrd_detach(thrd_t t);
thrd_t thrd_current(void);
int thrd_equal(thrd_t a, thrd_t b);
void thrd_exit(int res);
void thrd_yield(void);
int thrd_sleep(const struct timespec *d, struct timespec *rem);
int mtx_init(mtx_t *m, int type);
int mtx_lock(mtx_t *m);
int mtx_trylock(mtx_t *m);
int mtx_timedlock(mtx_t *m, const struct timespec *ts);
int mtx_unlock(mtx_t *m);
void mtx_destroy(mtx_t *m);
int cnd_init(cnd_t *c);
int cnd_signal(cnd_t *c);
int cnd_broadcast(cnd_t *c);
int cnd_wait(cnd_t *c, mtx_t *m);
int cnd_timedwait(cnd_t *c, mtx_t *m, const struct timespec *ts);
void cnd_destroy(cnd_t *c);
void call_once(once_flag *f, void (*fn)(void));
int tss_create(tss_t *k, tss_dtor_t d);
void tss_delete(tss_t k);
void *tss_get(tss_t k);
int tss_set(tss_t k, void *v);
//# wchar.h
#define WEOF 0xffffffffu
#define WCHAR_MIN (-2147483647-1)
#define WCHAR_MAX 2147483647
wchar_t *wcscpy(wchar_t *d, const wchar_t *s);
wchar_t *wcsncpy(wchar_t *d, const wchar_t *s, size_t n);
wchar_t *wcscat(wchar_t *d, const wchar_t *s);
wchar_t *wcsncat(wchar_t *d, const wchar_t *s, size_t n);
size_t wcslen(const wchar_t *s);
int wcscmp(const wchar_t *a, const wchar_t *b);
int wcsncmp(const wchar_t *a, const wchar_t *b, size_t n);
wchar_t *wcschr(const wchar_t *s, wchar_t c);
wchar_t *wcsrchr(const wchar_t *s, wchar_t c);
wchar_t *wcsstr(const wchar_t *h, const wchar_t *n);
wchar_t *wmemcpy(wchar_t *d, const wchar_t *s, size_t n);
wchar_t *wmemmove(wchar_t *d, const wchar_t *s, size_t n);
wchar_t *wmemset(wchar_t *d, wchar_t c, size_t n);
int wmemcmp(const wchar_t *a, const wchar_t *b, size_t n);
wchar_t *wmemchr(const wchar_t *s, wchar_t c, size_t n);
wchar_t *wcsdup(const wchar_t *s);
long wcstol(const wchar_t *s, wchar_t **end, int base);
unsigned long wcstoul(const wchar_t *s, wchar_t **end, int base);
double wcstod(const wchar_t *s, wchar_t **end);
wint_t btowc(int c);
int wctob(wint_t c);
int mbsinit(const mbstate_t *ps);
size_t mbrlen(const char *s, size_t n, mbstate_t *ps);
size_t mbrtowc(wchar_t *pw, const char *s, size_t n, mbstate_t *ps);
size_t wcrtomb(char *s, wchar_t wc, mbstate_t *ps);
size_t mbsrtowcs(wchar_t *d, const char **src, size_t n, mbstate_t *ps);
size_t wcsrtombs(char *d, const wchar_t **src, size_t n, mbstate_t *ps);
wint_t fputwc(wchar_t c, FILE *f);
wint_t putwchar(wchar_t c);
wint_t fgetwc(FILE *f);
wint_t getwchar(void);
int fputws(const wchar_t *s, FILE *f);
//# wctype.h
#include <wchar.h>
typedef unsigned long wctype_t;
typedef int wctrans_t;
int iswalpha(wint_t c);
int iswdigit(wint_t c);
int iswalnum(wint_t c);
int iswspace(wint_t c);
int iswupper(wint_t c);
int iswlower(wint_t c);
int iswpunct(wint_t c);
int iswprint(wint_t c);
int iswgraph(wint_t c);
int iswcntrl(wint_t c);
int iswxdigit(wint_t c);
int iswblank(wint_t c);
wint_t towupper(wint_t c);
wint_t towlower(wint_t c);
//# uchar.h
size_t mbrtoc16(char16_t *pc, const char *s, size_t n, mbstate_t *ps);
size_t c16rtomb(char *s, char16_t c, mbstate_t *ps);
size_t mbrtoc32(char32_t *pc, const char *s, size_t n, mbstate_t *ps);
size_t c32rtomb(char *s, char32_t c, mbstate_t *ps);
