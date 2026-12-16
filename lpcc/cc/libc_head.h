#define __STDC__ 1
#define __STDC_VERSION__ 201112L
#define __STDC_HOSTED__ 1
#define __STDC_UTF_16__ 1
#define __STDC_UTF_32__ 1
#define __STDC_NO_COMPLEX__ 0
#define __LPCC__ 1
#define __x86_64__ 1
#define __linux__ 1
#define __CHAR_BIT__ 8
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
static int __put_num(unsigned long v, int base, int width, int zero, int neg, int upper);
typedef struct { int fd; } FILE;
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
int fgetc(FILE *f);
int getc(FILE *f);
char *fgets(char *buf, int n, FILE *f);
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

