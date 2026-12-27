/* lpcc.c: LPCC in C.  The same one-pass design as lpcc/sp/lpcc.sp (no syntax tree, x86-64 machine code is emitted while the parser reads,
 * values live in rax, SysV ABI), but running natively: this is what makes it as fast as TCC.
 *   cc -O2 -o lpcc lpcc/cc/lpcc.c        lpcc prog.c -o prog [-c] [-Idir]
 * Not supported here (use the Sprint version lpcc/tools/lpcc_asm.sp): inline asm. */
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdint.h>
#include <stdarg.h>
#include <setjmp.h>
#ifdef __linux__
#include <sys/mman.h>
#endif
#include <sys/stat.h>

typedef int64_t i64;
typedef uint64_t u64;
typedef uint8_t u8;
typedef uint32_t u32;

/* ---------------------------------------------------------------- memory and errors */
#define VEC(T) struct { T *a; int n, cap; }
#define VPUSH(v, x) do { if ((v).n == (v).cap) { (v).cap = (v).cap ? (v).cap + ((v).cap >> 1) + 8 : 16; (v).a = realloc((v).a, (size_t)(v).cap * sizeof(*(v).a)); if (!(v).a) abort(); } (v).a[(v).n++] = (x); } while (0)

/* give the memory of an array prefix that has been consumed back to the system (only whole pages inside the array) */
static void release_prefix(const void *base, size_t total, size_t used) {
#if defined(__linux__) && defined(MADV_DONTNEED)
    uintptr_t b = (uintptr_t)base, a = (b + 4095) & ~(uintptr_t)4095, e = (b + used) & ~(uintptr_t)4095;
    if (total < 65536 || e <= a || e > b + total) return;
    madvise((void *)a, (size_t)(e - a), MADV_DONTNEED);
#else
    (void)base; (void)total; (void)used;
#endif
}

static char *xstrdup(const char *s) {
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (!p) abort();
    return memcpy(p, s, n);
}

static void *xalloc(size_t n) {
    static char *cur;
    static size_t left;
    n = (n + 15) & ~(size_t)15;
    if (n > left) {
        size_t sz = n > (1u << 20) ? n : (1u << 20);
        cur = calloc(1, sz);
        if (!cur) { fprintf(stderr, "lpcc: out of memory\n"); exit(1); }
        left = sz;
    }
    void *p = cur;
    cur += n;
    left -= n;
    return p;
}

static jmp_buf err_jmp;
static jmp_buf *ir_err_jb;               /* set while the IR builder runs: an error there only means "not for the IR path" */
static char err_msg[512];
static const char *cur_file = "";
static void fail(int line, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = line > 0 ? snprintf(err_msg, sizeof err_msg, "line %d: ", line) : 0;
    vsnprintf(err_msg + n, sizeof err_msg - (size_t)n, fmt, ap);
    va_end(ap);
    if (ir_err_jb) { if (getenv("LPCC_IR_STAT")) { fprintf(stderr, "ir err %s\n", err_msg); } longjmp(*ir_err_jb, 1); }
    longjmp(err_jmp, 1);
}

/* ---------------------------------------------------------------- identifiers (interned; they also carry the macro, the symbol binding and the label) */
typedef struct Macro Macro;
typedef struct Sym Sym;
typedef struct Type Type;
typedef struct Id Id;
struct Id {
    const char *s;
    int len;
    unsigned h;
    int kw;                 /* keyword code, 0 for a plain name */
    Macro *macro;
    Sym *sym;
    Type *tag;
    Id *flab, *glab;        /* "f_name", "g_name" */
    int nuse;               /* how often the program names it (see ir_once) */
    int ltype;              /* label: 0 undefined, 1 text, 2 data, 3 string, 4 .bss */
    i64 loff;
    int lstatic;
    int a64agg;                     /* -target aarch64: a function with a struct parameter or result */
    int a64asm;                     /* ... a function with inline assembly, which only matters if it is kept */
    int xcls;               /* name class, set when interned: 1 __attribute, 2 setjmp-like (IR), 4 typeof, 8 setjmp/longjmp/vfork, 16 __int128_t */
    int lal, lmark, fmark, fidx;
    int linl, lextern;      /* function: defined with plain `inline` (no external definition by itself), and whether a declaration gives it one (no `inline`, or extern) */         /* object alignment, and whether anything refers to it (unreferenced static data is dropped) */
    int bi, inl, vol;            /* a function the IR builder knows (ir_builtin); of a function label: 1 + index of its inline template */
    int chunk;              /* 1 + index of the built-in library function of this name */
    int fn_serial, cnt, noreg, hot, dotted;   /* per function: how often the name is used, and whether its address is taken (register variables) */
    const char *asmname;    /* GNU asm label: the symbol this declaration links to */
    int lweak;              /* __attribute__((weak)): a weak symbol in an object */
    Id *next;
};
static Id **idtab;
static unsigned idcap, idcnt;

static unsigned hash_str(const char *s, int n) {
    unsigned h = 2166136261u;
    for (int i = 0; i < n; i++) h = (h ^ (u8)s[i]) * 16777619u;
    return h;
}
static int name_cls(const char *s) {
    static const struct { const char *n; int c; } tb[] = {{"__attribute__", 1}, {"__attribute", 1}, {"setjmp", 2 | 8}, {"_setjmp", 2 | 8}, {"sigsetjmp", 2}, {"__sigsetjmp", 2}, {"vfork", 2 | 8}, {"longjmp", 8},
        {"typeof", 4}, {"__typeof__", 4}, {"__typeof", 4}, {"__int128_t", 16}, {"__uint128_t", 16}};
    if (s[0] != '_' && s[0] != 's' && s[0] != 'v' && s[0] != 'l' && s[0] != 't') return 0;
    for (size_t i = 0; i < sizeof tb / sizeof *tb; i++) if (!strcmp(s, tb[i].n)) return tb[i].c;
    return 0;
}
static Id *intern_h(const char *s, int n, unsigned h) {
    if (!idtab) { idcap = 4096; idtab = calloc(idcap, sizeof(Id *)); }
    for (Id *e = idtab[h & (idcap - 1)]; e; e = e->next)
        if (e->h == h && e->len == n && memcmp(e->s, s, (size_t)n) == 0) return e;
    Id *e = xalloc(sizeof(Id));
    char *c = xalloc((size_t)n + 1);
    memcpy(c, s, (size_t)n);
    e->s = c; e->len = n; e->h = h; e->xcls = name_cls(c);
    if (++idcnt > idcap) {
        unsigned nc = idcap * 2;
        Id **nt = calloc(nc, sizeof(Id *));
        for (unsigned i = 0; i < idcap; i++)
            for (Id *x = idtab[i], *nx; x; x = nx) { nx = x->next; x->next = nt[x->h & (nc - 1)]; nt[x->h & (nc - 1)] = x; }
        free(idtab); idtab = nt; idcap = nc;
    }
    e->next = idtab[h & (idcap - 1)];
    idtab[h & (idcap - 1)] = e;
    return e;
}
static Id *intern(const char *s, int n) { return intern_h(s, n, hash_str(s, n)); }
static Id *intern_s(const char *s) { return intern(s, (int)strlen(s)); }
static Id *prefixed(const char *pre, Id *id) {
    char buf[512];
    int n = snprintf(buf, sizeof buf, "%s%s", pre, id->s);
    return intern(buf, n);
}
static Id *lab_f(Id *id) { return id->flab ? id->flab : (id->flab = prefixed("f_", id)); }
static Id *lab_g(Id *id) { return id->glab ? id->glab : (id->glab = prefixed("g_", id)); }

enum { KW_NONE, KW_AUTO, KW_BREAK, KW_CASE, KW_CHAR, KW_CONST, KW_CONTINUE, KW_DEFAULT, KW_DO, KW_DOUBLE, KW_ELSE, KW_ENUM, KW_EXTERN, KW_FLOAT, KW_FOR, KW_GOTO,
       KW_IF, KW_INLINE, KW_INT, KW_LONG, KW_REGISTER, KW_RESTRICT, KW_RETURN, KW_SHORT, KW_SIGNED, KW_SIZEOF, KW_STATIC, KW_STRUCT, KW_SWITCH, KW_TYPEDEF,
       KW_UNION, KW_UNSIGNED, KW_VOID, KW_VOLATILE, KW_WHILE, KW_BOOL, KW_STATIC_ASSERT, KW_NORETURN, KW_THREAD_LOCAL, KW_ALIGNAS, KW_ALIGNOF, KW_ATOMIC,
       KW_GENERIC, KW_ASM, KW_DEFINED, KW_INT128, KW_COMPLEX, KW_REAL, KW_IMAG };
static const char *const KWNAMES[] = {"", "auto", "break", "case", "char", "const", "continue", "default", "do", "double", "else", "enum", "extern", "float", "for", "goto",
       "if", "inline", "int", "long", "register", "restrict", "return", "short", "signed", "sizeof", "static", "struct", "switch", "typedef",
       "union", "unsigned", "void", "volatile", "while", "_Bool", "_Static_assert", "_Noreturn", "_Thread_local", "_Alignas", "_Alignof", "_Atomic",
       "_Generic", "asm", "defined", "__int128", "_Complex", "__real__", "__imag__"};
/* words that start a declaration */
static int is_type_kw(int k) {
    switch (k) {
    case KW_CHAR: case KW_CONST: case KW_DOUBLE: case KW_ENUM: case KW_EXTERN: case KW_FLOAT: case KW_INLINE: case KW_INT: case KW_LONG: case KW_REGISTER:
    case KW_RESTRICT: case KW_SHORT: case KW_SIGNED: case KW_STATIC: case KW_STRUCT: case KW_TYPEDEF: case KW_UNION: case KW_UNSIGNED: case KW_VOID:
    case KW_VOLATILE: case KW_BOOL: case KW_STATIC_ASSERT: case KW_NORETURN: case KW_THREAD_LOCAL: case KW_ALIGNAS: case KW_ATOMIC: case KW_AUTO: case KW_INT128: case KW_COMPLEX:
        return 1;
    }
    return 0;
}
static Id *ID_main, *ID_va_start, *ID_va_arg, *ID_va_end, *ID_va_args, *ID_line, *ID_file, *ID_volatile2, *ID_inline2, *ID_asm2, *ID_asm3, *ID_default, *ID_bcp, *ID_btc, *ID_alloca;
static Id *lab_f(Id *n);
static void init_ids(void) {
    for (int i = 1; i < (int)(sizeof KWNAMES / sizeof *KWNAMES); i++) intern_s(KWNAMES[i])->kw = i;
    ID_main = intern_s("main"); ID_alloca = intern_s("__builtin_alloca"); ID_bcp = intern_s("__builtin_constant_p"); ID_btc = intern_s("__builtin_types_compatible_p"); ID_va_start = intern_s("va_start"); ID_va_arg = intern_s("va_arg"); ID_va_end = intern_s("va_end");
    ID_va_args = intern_s("__VA_ARGS__"); ID_line = intern_s("__LINE__"); ID_file = intern_s("__FILE__");
    intern_s("__alignof__")->kw = intern_s("_Alignof")->kw; intern_s("__alignof")->kw = intern_s("_Alignof")->kw;
    intern_s("__asm__")->kw = KW_ASM; intern_s("__asm")->kw = KW_ASM;
    intern_s("__thread")->kw = intern_s("_Thread_local")->kw; intern_s("__inline__")->kw = KW_INLINE; intern_s("__inline")->kw = KW_INLINE;
    intern_s("__volatile__")->kw = KW_VOLATILE; intern_s("__restrict")->kw = KW_RESTRICT; intern_s("__restrict__")->kw = KW_RESTRICT;
    ID_default = intern_s("default");
    static const struct { const char *n; int b; } bi[] = {{"__builtin_ctz", 1}, {"__builtin_ctzl", 2}, {"__builtin_ctzll", 2}, {"__ctz64", 2}, {"__builtin_clz", 3}, {"__builtin_clzl", 4}, {"__builtin_clzll", 4},
        {"__builtin_bswap32", 5}, {"__builtin_bswap64", 6}, {"__sqrt", 20}, {"fabs", 22}, {"fabsf", 23}, {"__builtin_fabs", 22}, {"__builtin_fabsf", 23}, {"__floor", 24}, {"__ceil", 25}, {"__trunc", 26}, {"__rint", 27}};
    for (size_t i = 0; i < sizeof bi / sizeof *bi; i++) intern_s(bi[i].n)->bi = bi[i].b;
    lab_f(intern_s("memcpy"))->bi = 40; lab_f(intern_s("memmove"))->bi = 41; lab_f(intern_s("memset"))->bi = 42; lab_f(intern_s("memcmp"))->bi = 43;       /* ir_memx */
}

/* ---------------------------------------------------------------- tokens */
enum { T_EOF, T_ID, T_NUM, T_FLT, T_STR, T_P };
#define P1(a) ((int)(a))
#define P2(a, b) ((int)(a) | ((int)(b) << 8))
#define P3(a, b, c) ((int)(a) | ((int)(b) << 8) | ((int)(c) << 16))
typedef struct {
    u8 k : 3, bol : 1, sp : 1, un : 1, lg : 1, f : 1;     /* the length of a string is kept in front of its characters (TLEN) */
    u8 im;                                                 /* a floating constant with the GNU imaginary suffix (1.5i, 2.0fj); a name: not to be macro-expanded */
    int line;
    union { Id *id; i64 v; double d; u8 *s; int p; } u;
} Tok;
#define TLEN(t) (((int *)(t)->u.s)[-1])
#define TSTR_NEW(n) ((u8 *)((int *)xalloc((size_t)(n) + 1 + 8) + 2))        /* room for the length in front, 8 keeps the alignment */
#define TLEN_SET(p, n) (((int *)(p))[-1] = (n))
#define STRW(t) ((t)->lg ? ((t)->un ? 4 : 2) : 1)
typedef VEC(Tok) TokVec;

static unsigned char cty[256];          /* 1 identifier start, 2 digit: filled on first use */
static void cty_init(void) { for (int c = 0; c < 256; c++) cty[c] = (unsigned char)(((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80 ? 1 : 0) | (c >= '0' && c <= '9' ? 2 : 0)); cty[0] |= 4; }
#define is_idst(c) (cty[(unsigned char)(c)] & 1)
#define is_dig(c) (cty[(unsigned char)(c)] & 2)
static int is_hexd(int c) { return is_dig(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
static int hexv(int c) { return is_dig(c) ? c - '0' : (c | 32) - 'a' + 10; }

static int esc_wide, esc_ucn;        /* esc_wide: keep the whole value of \x and octal escapes; esc_ucn is set by \u and \U */
static int esc_seq(const u8 *s, size_t n, size_t *i) {
    int c = s[*i];
    esc_ucn = 0;
    if ((c == 'u' || c == 'U') && is_hexd(s[*i + 1])) {
        int v = 0, k = 0, want = c == 'u' ? 4 : 8;
        (*i)++;
        while (*i < n && k < want && is_hexd(s[*i])) { v = v * 16 + hexv(s[*i]); (*i)++; k++; }
        esc_ucn = 1;
        return v;
    }
    switch (c) {
    case 'n': (*i)++; return 10;
    case 't': (*i)++; return 9;
    case 'r': (*i)++; return 13;
    case 'a': (*i)++; return 7;
    case 'b': (*i)++; return 8;
    case 'f': (*i)++; return 12;
    case 'v': (*i)++; return 11;
    case 'e': (*i)++; return 27;
    }
    if (c >= '0' && c <= '7') {
        int v = 0, k = 0;
        while (*i < n && k < 3 && s[*i] >= '0' && s[*i] <= '7') { v = v * 8 + (s[*i] - '0'); (*i)++; k++; }
        return esc_wide ? v : v & 255;
    }
    if (c == 'x') {
        int v = 0;
        (*i)++;
        while (*i < n && is_hexd(s[*i])) { v = v * 16 + hexv(s[*i]); (*i)++; }
        return esc_wide ? v : v & 255;
    }
    (*i)++;
    return c;
}


int lpcc_line_bias;                    /* lines of -D prelude in front of the user's file: they do not count */
static int lex_bias;
static void lex(const char *src, size_t n, TokVec *out) {
    if (!(cty[0] & 4)) cty_init();
    u8 *s = malloc(n + 4);
    memcpy(s, src, n);
    s[n] = s[n + 1] = s[n + 2] = s[n + 3] = 0;
    size_t i = 0;
    int line = 1 - lex_bias, bol = 1, sp = 0;
    lex_bias = 0;
    while (i < n) {
        int c = s[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') { sp = 1; do i++; while (s[i] == ' '); continue; }
        if (c == '\n') { line++; bol = 1; sp = 0; i++; continue; }
        Tok t;
        memset(&t, 0, sizeof t);
        t.line = line; t.bol = (u8)bol; t.sp = (u8)sp;
        int pw = 0;                          /* width of a u8 / u / U / L prefix: 0 none, 1 u8, 2 u, 4 U and L */
        if ((c == 'u' || c == 'U' || c == 'L') && (s[i + 1] == '"' || s[i + 1] == '\'')) { pw = c == 'u' ? 2 : 4; i++; c = s[i]; }
        else if (c == 'u' && s[i + 1] == '8' && s[i + 2] == '"') { pw = 1; i += 2; c = s[i]; }
        if (!pw && is_idst(c)) {
            size_t st = i++;
            unsigned h = (2166136261u ^ (u8)c) * 16777619u;     /* the hash of intern(), taken while the name is scanned */
            while (cty[s[i]] & 3) { h = (h ^ s[i]) * 16777619u; i++; }
            t.k = T_ID;
            t.u.id = intern_h((const char *)s + st, (int)(i - st), h);
        } else if (c == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X') && !is_hexd(s[i + 2])) {    /* a bare `0x` (left side of `0x##digits`) */
            t.k = T_ID; t.u.id = intern((const char *)s + i, 2); i += 2;
        } else if (is_dig(c) || (c == '.' && is_dig(s[i + 1]))) {
            size_t ns = i;
            u64 v = 0;
            int isfloat = 0;
            int hex = (c == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X'));
            if (c == '0' && (s[i + 1] == 'b' || s[i + 1] == 'B') && (s[i + 2] == '0' || s[i + 2] == '1')) {      /* 0b101 (GNU, C23) */
                i += 2; while (s[i] == '0' || s[i] == '1') { v = v * 2 + (u64)(s[i] - '0'); i++; }
            } else
            if (hex) {
                i += 2; while (is_hexd(s[i])) { v = v * 16 + (u64)hexv(s[i]); i++; }
                if (s[i] == '.' || s[i] == 'p' || s[i] == 'P') {       /* hexadecimal floating constant */
                    if (s[i] == '.') { i++; while (is_hexd(s[i])) i++; }
                    if (s[i] == 'p' || s[i] == 'P') { i++; if (s[i] == '+' || s[i] == '-') i++; while (is_dig(s[i])) i++; }
                    char buf[128];
                    size_t len = i - ns;
                    if (len >= sizeof buf) len = sizeof buf - 1;
                    memcpy(buf, s + ns, len);
                    buf[len] = 0;
                    t.k = T_FLT; t.u.d = strtod(buf, NULL);
                    if (s[i] == 'f' || s[i] == 'F') { t.f = 1; i++; }
                    else if (s[i] == 'l' || s[i] == 'L') { t.lg = 1; i++; }
                    if ((s[i] == 'i' || s[i] == 'j') && !is_idst(s[i + 1]) && !is_dig(s[i + 1])) { t.im = 1; i++; }
                    isfloat = 1;
                }
            }
            else if (c == '0') { while (is_dig(s[i])) { v = v * 8 + (u64)(s[i] - '0'); i++; } }
            else { while (is_dig(s[i])) { v = v * 10 + (u64)(s[i] - '0'); i++; } }
            if (!hex && (s[i] == '.' || s[i] == 'e' || s[i] == 'E')) {
                isfloat = 1;
                if (s[i] == '.') i++;
                while (is_dig(s[i])) i++;
                if (s[i] == 'e' || s[i] == 'E') {
                    i++; if (s[i] == '+' || s[i] == '-') i++;
                    if (!is_dig(s[i])) {          /* 2e, 4e, ...: no exponent, a pp-number that is only good for ## (2e as a hex digit pair) */
                        while (is_idst(s[i]) || is_dig(s[i])) i++;
                        t.k = T_ID; t.u.id = intern((const char *)s + ns, (int)(i - ns));
                        goto num_done;
                    }
                    while (is_dig(s[i])) i++;
                }
                char buf[128];
                size_t len = i - ns;
                if (len >= sizeof buf) len = sizeof buf - 1;
                memcpy(buf, s + ns, len);
                buf[len] = 0;
                t.k = T_FLT;
                t.u.d = strtod(buf, NULL);
                if ((s[i] == 'i' || s[i] == 'j') && !is_idst(s[i + 1]) && !is_dig(s[i + 1])) { t.im = 1; i++; }       /* 1.5i, 1.5if */
                if (s[i] == 'f' || s[i] == 'F') { t.f = 1; i++; }
                else if (s[i] == 'l' || s[i] == 'L') { t.lg = 1; i++; }
                if ((s[i] == 'i' || s[i] == 'j') && !is_idst(s[i + 1]) && !is_dig(s[i + 1])) { t.im = 1; i++; }       /* 1.5fi */
            }
            if (!isfloat && (s[i] == 'i' || s[i] == 'j') && !is_idst(s[i + 1]) && !is_dig(s[i + 1])) {      /* 2i: an imaginary integer constant */
                t.k = T_FLT; t.u.d = (double)v; t.im = 1; i++;
                isfloat = 1;
            }
            if (!isfloat) {
                int un = 0, lg = 0;
                while (s[i] == 'u' || s[i] == 'U' || s[i] == 'l' || s[i] == 'L') { if (s[i] == 'u' || s[i] == 'U') un = 1; else lg = 1; i++; }
                int lgf = lg || v > (un ? 0xffffffffu : 2147483647u);      /* 4000000000u is an unsigned int */
                if (c == '0' && !lg && v > 2147483647u && v <= 0xffffffffu) { un = 1; lgf = 0; }     /* 0xffffffff is an unsigned int (C11 6.4.4.1) */
                if (v > 0x7fffffffffffffffULL) { un = 1; lgf = 1; }
                t.k = T_NUM; t.u.v = (i64)v; t.un = (u8)un; t.lg = (u8)lgf;
                if (is_idst(s[i])) {          /* a pp-number that is no number (764a296c): kept as one name, it only makes sense as an operand of ## */
                    while (is_idst(s[i]) || is_dig(s[i])) i++;
                    t.k = T_ID; t.u.id = intern((const char *)s + ns, (int)(i - ns));
                }
            }
          num_done: ;
        } else if (c == '\\' && s[i + 1] == '\n') {
            line++; i += 2; continue;
        } else if (c == '/' && s[i + 1] == '*') {
            i += 2;
            for (;;) {                                 /* jump from '*' to '*', counting the newlines in between */
                const u8 *q = memchr(s + i, '*', n - i);
                size_t e = q ? (size_t)(q - s) : n;
                for (const u8 *p = memchr(s + i, '\n', e - i); p; p = memchr(p + 1, '\n', (size_t)(s + e - p - 1))) line++;
                i = e;
                if (i >= n || s[i + 1] == '/') break;
                i++;
            }
            i += 2; sp = 1; continue;
        } else if (c == '/' && s[i + 1] == '/') {
            while (i < n && s[i] != '\n') i++;
            continue;
        } else if (c == '"') {
            size_t st = ++i;
            u8 *buf = xalloc(1);
            int cnt = 0;
            (void)st;
            /* the length is not known before the escapes are read: collect in a temporary */
            static u32 *tmp; static size_t tcap;
            if (tcap < n + 1) { tmp = realloc(tmp, (n + 1) * sizeof *tmp); tcap = n + 1; }
            esc_wide = pw > 1;
            while (i < n && s[i] != '"') {
                if (s[i] == '\\') {
                    size_t j = i + 1; int v = esc_seq(s, n, &j); i = j;
                    if (esc_ucn && pw <= 1) {                 /* \u in a narrow string: UTF-8 */
                        if (v < 0x80) tmp[cnt++] = (u32)v;
                        else if (v < 0x800) { tmp[cnt++] = 0xC0 | (v >> 6); tmp[cnt++] = 0x80 | (v & 63); }
                        else if (v < 0x10000) { tmp[cnt++] = 0xE0 | (v >> 12); tmp[cnt++] = 0x80 | ((v >> 6) & 63); tmp[cnt++] = 0x80 | (v & 63); }
                        else { tmp[cnt++] = 0xF0 | (v >> 18); tmp[cnt++] = 0x80 | ((v >> 12) & 63); tmp[cnt++] = 0x80 | ((v >> 6) & 63); tmp[cnt++] = 0x80 | (v & 63); }
                    } else if (pw == 2 && (u32)v > 0xFFFF) { tmp[cnt++] = 0xD800 + (((u32)v - 0x10000) >> 10); tmp[cnt++] = 0xDC00 + (((u32)v - 0x10000) & 0x3FF); }
                    else tmp[cnt++] = (u32)v;
                } else if (pw > 1 && s[i] >= 0x80) {          /* UTF-8 source character in a wide string */
                    u32 cp = s[i]; int extra = cp >= 0xF0 ? 3 : cp >= 0xE0 ? 2 : 1;
                    cp &= extra == 3 ? 7 : extra == 2 ? 15 : 31; i++;
                    while (extra-- > 0 && (s[i] & 0xC0) == 0x80) cp = (cp << 6) | (s[i++] & 63);
                    if (pw == 2 && cp > 0xFFFF) { tmp[cnt++] = 0xD800 + ((cp - 0x10000) >> 10); tmp[cnt++] = 0xDC00 + ((cp - 0x10000) & 0x3FF); }
                    else tmp[cnt++] = cp;
                } else tmp[cnt++] = s[i++];
            }
            esc_wide = 0;
            i++;
            if (pw > 1) {                  /* wide string: every character becomes pw bytes */
                buf = TSTR_NEW(cnt * pw);
                for (int q = 0; q < cnt; q++) for (int z = 0; z < pw; z++) buf[q * pw + z] = (u8)(tmp[q] >> (8 * z));
                t.k = T_STR; t.u.s = buf; TLEN_SET(buf, cnt * pw); t.lg = 1; t.un = pw == 4;
            } else {
                buf = TSTR_NEW(cnt);
                for (int q = 0; q < cnt; q++) buf[q] = (u8)tmp[q];
                t.k = T_STR; t.u.s = buf; TLEN_SET(buf, cnt);
            }
        } else if (c == '\'') {
            size_t q0 = i++;
            i64 v;
            esc_wide = pw > 1;
            if (s[i] == '\\') { size_t j = i + 1; v = esc_seq(s, n, &j); i = j; }
            else if (pw > 1 && s[i] >= 0x80) {
                u32 cp = s[i]; int extra = cp >= 0xF0 ? 3 : cp >= 0xE0 ? 2 : 1;
                cp &= extra == 3 ? 7 : extra == 2 ? 15 : 31; i++;
                while (extra-- > 0 && (s[i] & 0xC0) == 0x80) cp = (cp << 6) | (s[i++] & 63);
                v = cp;
            }
            else v = s[i++];
            esc_wide = 0;
            if (i >= n || s[i] != '\'') { t.k = T_P; t.u.p = P1('\''); i = q0 + 1; }        /* a lone apostrophe: fine in a skipped group, a syntax error anywhere else */
            else { i++; t.k = T_NUM; t.u.v = v; }
        } else {
            int plen = 1;
            int c1 = s[i + 1], c2 = s[i + 2];
            switch (c) {
            case '<': if (c1 == '<') plen = c2 == '=' ? 3 : 2; else if (c1 == '=') plen = 2; break;
            case '>': if (c1 == '>') plen = c2 == '=' ? 3 : 2; else if (c1 == '=') plen = 2; break;
            case '.': if (c1 == '.' && c2 == '.') plen = 3; break;
            case '-': if (c1 == '>' || c1 == '-' || c1 == '=') plen = 2; break;
            case '+': if (c1 == '+' || c1 == '=') plen = 2; break;
            case '&': if (c1 == '&' || c1 == '=') plen = 2; break;
            case '|': if (c1 == '|' || c1 == '=') plen = 2; break;
            case '=': case '!': case '*': case '/': case '%': case '^': if (c1 == '=') plen = 2; break;
            case '#': if (c1 == '#') plen = 2; break;
            }
            t.k = T_P;
            t.u.p = plen == 1 ? P1(c) : plen == 2 ? P2(c, c1) : P3(c, c1, c2);
            i += (size_t)plen;
        }
        VPUSH(*out, t);
        bol = 0;
        sp = 0;
    }
    Tok e;
    memset(&e, 0, sizeof e);
    e.k = T_EOF; e.line = line; e.bol = 1;
    VPUSH(*out, e);
    free(s);
}

/* ---------------------------------------------------------------- preprocessor */
struct Macro {
    int fn;                 /* function-like */
    int np;
    Id *params[32];
    int va;
    Tok *body;
    int nbody;
    int special;            /* 1 __LINE__, 2 __FILE__ */
};

typedef struct { char *s; int n, cap; } Str;
static void sadd(Str *b, const char *p, int n) {
    if (b->n + n + 1 > b->cap) { b->cap = (b->n + n + 1) * 2; b->s = realloc(b->s, (size_t)b->cap); }
    memcpy(b->s + b->n, p, (size_t)n);
    b->n += n;
    b->s[b->n] = 0;
}

static void tok_spell(const Tok *t, Str *b) {
    char tmp[64];
    switch (t->k) {
    case T_ID: sadd(b, t->u.id->s, t->u.id->len); break;
    case T_NUM: sadd(b, tmp, snprintf(tmp, sizeof tmp, "%lld", (long long)t->u.v)); break;
    case T_FLT: sadd(b, tmp, snprintf(tmp, sizeof tmp, "%.17g", t->u.d)); break;
    case T_STR:
        sadd(b, "\"", 1);
        for (int i = 0; i < TLEN(t); i++) {
            if (t->u.s[i] == '"' || t->u.s[i] == '\\') sadd(b, "\\", 1);
            sadd(b, (const char *)t->u.s + i, 1);
        }
        sadd(b, "\"", 1);
        break;
    case T_P:
        tmp[0] = (char)(t->u.p & 255); tmp[1] = (char)((t->u.p >> 8) & 255); tmp[2] = (char)((t->u.p >> 16) & 255);
        sadd(b, tmp, tmp[2] ? 3 : tmp[1] ? 2 : 1);
        break;
    }
}

static int is_pp(const Tok *t, int p) { return t->k == T_P && t->u.p == p; }
static Tok mk_tok(int k, int line, int sp) {
    Tok t;
    memset(&t, 0, sizeof t);
    t.k = (u8)k; t.line = line; t.sp = (u8)sp;
    return t;
}

static Tok stringify(const Tok *a, int n, int line) {
    Str b = {0};
    for (int k = 0; k < n; k++) {
        if (k > 0 && a[k].sp) sadd(&b, " ", 1);
        tok_spell(&a[k], &b);
    }
    Tok t = mk_tok(T_STR, line, 0);
    t.u.s = TSTR_NEW(b.n);
    if (b.n) memcpy(t.u.s, b.s, (size_t)b.n);
    TLEN_SET(t.u.s, b.n);
    free(b.s);
    return t;
}

static int param_index(Macro *m, Id *id) {
    if (!m->fn) return -1;
    for (int i = 0; i < m->np; i++) if (m->params[i] == id) return i;
    if (m->va && id == ID_va_args) return m->np;
    return -1;
}

/* the tokens of parameter h (the variable arguments for h == np), unexpanded */
static void arg_tokens(Macro *m, TokVec *args, int nargs, int h, int line, TokVec *res) {
    if (h < m->np) {
        if (h < nargs) for (int i = 0; i < args[h].n; i++) VPUSH(*res, args[h].a[i]);
        return;
    }
    for (int k = m->np; k < nargs; k++) {
        if (k > m->np) { Tok c = mk_tok(T_P, line, 0); c.u.p = P1(','); VPUSH(*res, c); }
        for (int i = 0; i < args[k].n; i++) VPUSH(*res, args[k].a[i]);
    }
}

static void expand(const Tok *in, int n, TokVec *out, Id **hide, int nh);

static Tok copy_tok(const Tok *b, int line) {
    Tok t = *b;
    t.line = line; t.bol = 0;
    return t;
}

static void subst(Macro *m, TokVec *args, int nargs, int line, Id **hide, int nh, TokVec *body) {
    const Tok *mb = m->body;
    int n = m->nbody, k = 0;
    while (k < n) {
        const Tok *b = &mb[k];
        if (m->fn && is_pp(b, P1('#')) && k + 1 < n && mb[k + 1].k == T_ID && param_index(m, mb[k + 1].u.id) >= 0) {
            TokVec raw = {0};
            arg_tokens(m, args, nargs, param_index(m, mb[k + 1].u.id), line, &raw);
            VPUSH(*body, stringify(raw.a, raw.n, line));
            free(raw.a);
            k += 2;
            continue;
        }
        if (is_pp(b, P2('#', '#')) && body->n > 0 && k + 1 < n) {
            const Tok *r = &mb[k + 1];
            int h = r->k == T_ID ? param_index(m, r->u.id) : -1;
            TokVec rt = {0};
            if (h >= 0) arg_tokens(m, args, nargs, h, line, &rt);
            else VPUSH(rt, copy_tok(r, line));
            Tok left = body->a[--body->n];
            int lcomma = is_pp(&left, P1(','));
            if (rt.n == 0) {
                if (!(lcomma && h == m->np && h >= 0)) VPUSH(*body, left);
                free(rt.a);
                k += 2;
                continue;
            }
            if (lcomma && h == m->np && h >= 0) {
                VPUSH(*body, left);
                for (int q = 0; q < rt.n; q++) VPUSH(*body, rt.a[q]);
                free(rt.a);
                k += 2;
                continue;
            }
            Str sb = {0};
            tok_spell(&left, &sb);
            tok_spell(&rt.a[0], &sb);
            /* a chain a ## b ## c is joined in one go (a number token is spelled by value, so it must not be re-read in between) */
            while (rt.n == 1 && k + 3 < n && is_pp(&mb[k + 2], P2('#', '#'))) {
                const Tok *r2 = &mb[k + 3];
                int h2 = r2->k == T_ID ? param_index(m, r2->u.id) : -1;
                TokVec t2 = {0};
                if (h2 >= 0) arg_tokens(m, args, nargs, h2, line, &t2);
                else VPUSH(t2, copy_tok(r2, line));
                if (t2.n == 0) { free(t2.a); k += 2; continue; }
                tok_spell(&t2.a[0], &sb);
                int more = t2.n > 1;
                for (int q = 1; q < t2.n; q++) VPUSH(rt, t2.a[q]);
                free(t2.a);
                k += 2;
                if (more) break;
            }
            TokVec pasted = {0};
            lex(sb.s, (size_t)sb.n, &pasted);
            for (int q = 0; q < pasted.n - 1; q++) VPUSH(*body, copy_tok(&pasted.a[q], line));
            for (int q = 1; q < rt.n; q++) VPUSH(*body, rt.a[q]);
            free(sb.s); free(pasted.a); free(rt.a);
            k += 2;
            continue;
        }
        int h = b->k == T_ID ? param_index(m, b->u.id) : -1;
        if (h >= 0) {
            TokVec raw = {0};
            arg_tokens(m, args, nargs, h, line, &raw);
            if (k + 1 < n && is_pp(&mb[k + 1], P2('#', '#'))) {
                if (raw.n == 0) { free(raw.a); k += 2; continue; }
                for (int q = 0; q < raw.n; q++) VPUSH(*body, raw.a[q]);
            } else {
                int at = body->n;
                expand(raw.a, raw.n, body, hide, nh);
                if (body->n > at) body->a[at].sp = b->sp;
            }
            free(raw.a);
        } else {
            VPUSH(*body, copy_tok(b, line));
        }
        k++;
    }
}

static int expand_depth;
static void expand(const Tok *in, int n, TokVec *out, Id **hide, int nh) {
    if (++expand_depth > 200) fail(n > 0 ? in[0].line : 0, "macro expansion nested too deeply");
    for (int i = 0; i < n;) {
        const Tok *t = &in[i];
        Id *id;
        if (t->k == T_ID && (id = t->u.id)->macro && !t->im) {
            int hidden = 0;
            for (int q = 0; q < nh; q++) if (hide[q] == id) hidden = 1;
            if (hidden) {      /* a macro's own name in its expansion is never expanded again, wherever it goes (C11 6.10.3.4) */
                Tok x = *t; x.im = 1;
                VPUSH(*out, x); i++; continue;
            }
            if (!hidden) {
                Macro *m = id->macro;
                int line = t->line;
                Id *h2[nh + 1];
                for (int q = 0; q < nh; q++) h2[q] = hide[q];
                h2[nh] = id;
                if (!m->fn) {
                    if (m->special == 1) { Tok x = mk_tok(T_NUM, line, t->sp); x.u.v = line; VPUSH(*out, x); i++; continue; }
                    if (m->special == 2) {
                        Tok x = mk_tok(T_STR, line, t->sp);
                        int fl = (int)strlen(cur_file);
                        x.u.s = TSTR_NEW(fl);
                        memcpy(x.u.s, cur_file, (size_t)fl);
                        TLEN_SET(x.u.s, fl);
                        VPUSH(*out, x); i++; continue;
                    }
                    TokVec body = {0};
                    int at = out->n;
                    subst(m, NULL, 0, line, hide, nh, &body);
                    /* the body ends in a function-like macro name and `(` follows: rescan them together */
                    if (body.n > 0 && body.a[body.n - 1].k == T_ID && body.a[body.n - 1].u.id->macro && body.a[body.n - 1].u.id->macro->fn &&
                        i + 1 < n && is_pp(&in[i + 1], P1('('))) {
                        int q = i + 1, dp = 0;
                        for (; q < n; q++) {
                            VPUSH(body, in[q]);
                            if (is_pp(&in[q], P1('('))) dp++;
                            else if (is_pp(&in[q], P1(')')) && --dp == 0) break;
                        }
                        expand(body.a, body.n, out, h2, nh + 1);
                        if (out->n > at) out->a[at].sp = t->sp;
                        free(body.a);
                        i = q + 1;
                        continue;
                    }
                    expand(body.a, body.n, out, h2, nh + 1);
                    if (out->n > at) out->a[at].sp = t->sp;
                    free(body.a);
                    i++;
                    continue;
                }
                if (i + 1 < n && is_pp(&in[i + 1], P1('('))) {
                    int j = i + 2, depth = 1, nargs = 1;
                    TokVec args[64];
                    memset(args, 0, sizeof args);
                    while (j < n) {
                        const Tok *a = &in[j];
                        if (is_pp(a, P1('('))) depth++;
                        else if (is_pp(a, P1(')'))) { depth--; if (depth == 0) break; }
                        if (is_pp(a, P1(',')) && depth == 1) {
                            if (nargs >= 64) fail(line, "too many macro arguments");
                            nargs++;
                        } else VPUSH(args[nargs - 1], *a);
                        j++;
                    }
                    if (m->np == 0 && nargs == 1 && args[0].n == 0) nargs = 0;
                    if (nargs < m->np || (nargs > m->np && !m->va)) fail(line, "macro %s got the wrong number of arguments", id->s);
                    TokVec body = {0};
                    subst(m, args, nargs, line, hide, nh, &body);
                    int at = out->n;
                    expand(body.a, body.n, out, h2, nh + 1);
                    if (out->n > at) out->a[at].sp = t->sp;
                    free(body.a);
                    for (int q = 0; q < 64; q++) free(args[q].a);
                    i = j + 1;
                    /* the expansion ends in a function-like macro name and `(` follows: PICK(..)(..) */
                    while (out->n > at && i < n && is_pp(&in[i], P1('(')) && out->a[out->n - 1].k == T_ID && out->a[out->n - 1].u.id->macro && out->a[out->n - 1].u.id->macro->fn) {
                        Id *last = out->a[out->n - 1].u.id;
                        int hid = 0;
                        for (int q = 0; q <= nh; q++) if (h2[q] == last) hid = 1;
                        if (hid) break;
                        TokVec again = {0};
                        VPUSH(again, out->a[--out->n]);
                        int q = i, dp = 0;
                        for (; q < n; q++) {
                            VPUSH(again, in[q]);
                            if (is_pp(&in[q], P1('('))) dp++;
                            else if (is_pp(&in[q], P1(')')) && --dp == 0) break;
                        }
                        expand(again.a, again.n, out, h2, nh + 1);
                        free(again.a);
                        i = q + 1;
                    }
                    continue;
                }
            }
        }
        VPUSH(*out, *t);
        i++;
    }
    expand_depth--;
}

/* ---------------------------------------------------------------- types */
enum { K_VOID, K_CHAR, K_SHORT, K_INT, K_LONG, K_FLOAT, K_DOUBLE, K_PTR, K_ARR, K_FUNC, K_STRUCT };
typedef struct Member Member;
struct Member { Id *name; Type *ty; int off, bf; };
struct Type {
    int k, c;               /* c: 1 integer, 2 floating, 0 other */
    int sz, al, un;
    Type *b;                /* pointer / array element */
    i64 n;                  /* array length (-1 unknown, -4 variable) */
    int vtp;
    Type *ret; Type **params; Id **pnames; int np, va, proto;
    Member *mem; int nmem, done, isunion;
    int bw, bs;             /* bit-field width and shift */
    int isb;                /* _Bool: conversions to it give 0 or 1 */
    int deftp;              /* token index of the { that defined this struct (a re-read of the same text, or a definition in a block, starts a new type) */
    int dynoff;             /* a variable-length array type: the frame slot that holds its size in bytes */
    Type *ptrto;
    int isld;               /* long double: 16 bytes of x87 data; values are computed as double (see tLDV) */
    int cx;                 /* _Complex: 1 float, 2 double (a struct of the real and imaginary parts: they are passed and returned like one) */
    int cxno, cxd;          /* see cx_in_type */
};
static Type tVOID = {K_VOID, 0, 1, 1, 0}, tCHAR = {K_CHAR, 1, 1, 1, 0}, tUCHAR = {K_CHAR, 1, 1, 1, 1}, tSHORT = {K_SHORT, 1, 2, 2, 0}, tUSHORT = {K_SHORT, 1, 2, 2, 1},
    tINT = {K_INT, 1, 4, 4, 0}, tUINT = {K_INT, 1, 4, 4, 1}, tLONG = {K_LONG, 1, 8, 8, 0}, tULONG = {K_LONG, 1, 8, 8, 1},
    tFLOAT = {K_FLOAT, 2, 4, 4, 0}, tDOUBLE = {K_DOUBLE, 2, 8, 8, 0};
static Type tLDV = {K_DOUBLE, 2, 8, 8, 0};      /* the value of a long double: a double that remembers where it came from */
static Type tI128 = {K_LONG, 1, 16, 16, 0}, tU128 = {K_LONG, 1, 16, 16, 1};   /* __int128: a 16-byte integer; only the IR builder computes with it (see lpcc_ir.inc) */
#define IS128(t) ((t)->c == 1 && (t)->sz == 16)
#define IS_AGG(t) ((t)->k == K_STRUCT || IS128(t))      /* passed and returned like a 16-byte struct of two integers */
static Type tBOOL = {.k = K_CHAR, .c = 1, .sz = 1, .al = 1, .un = 1, .isb = 1};

static Type *ptr_to(Type *t) {
    if (t->ptrto) return t->ptrto;
    Type *p = xalloc(sizeof(Type));
    p->k = K_PTR; p->c = 0; p->sz = 8; p->al = 8; p->un = 1; p->b = t;
    t->ptrto = p;
    return p;
}
static Type *arr_of(Type *t, i64 n) {
    Type *a = xalloc(sizeof(Type));
    a->k = K_ARR; a->c = 0; a->sz = n >= 0 ? (int)(t->sz * n) : 0; a->al = t->al; a->b = t; a->n = n;
    return a;
}
static Type *promote(Type *t) { return t->c == 1 && t->sz < 4 ? &tINT : t; }
static Type *arith(Type *a, Type *b) {
    a = promote(a); b = promote(b);
    if (a->sz > b->sz) return a;
    if (b->sz > a->sz) return b;
    return a->un ? a : b;
}
static int align_up(int n, int a) { return (n + a - 1) / a * a; }
static int imax(int a, int b) { return a > b ? a : b; }
static int imin(int a, int b) { return a < b ? a : b; }

/* ---------------------------------------------------------------- symbols and parser state */
enum { SK_LOCAL, SK_GLOBAL, SK_FUNC, SK_CONST, SK_TYPEDEF, SK_VLA, SK_REG, SK_XREG, SK_ALN, SK_VREG };
struct Sym { int kind; Type *ty; int off, szoff, reg; i64 val; Id *label; Sym *prev; Id *id; int pre; };
static int xreg_slot[16], xreg_used;
static int vreg_free = 0xfff0, vreg_used;   /* xmm4..xmm15 that can hold a 16-byte vector local right now / that have a save slot */
static int vreg_slot[16];
static int xreg_free;         /* xmm14 and xmm15 that can hold a float local right now */
static int reg_free;          /* callee-saved registers (rbx r12-r15) that can hold a local variable right now */
static VEC(Sym *) symstack;
static VEC(int) scope_mark;
static VEC(int) scope_vla;
static void push_scope(void) { VPUSH(scope_mark, symstack.n); VPUSH(scope_vla, 0); }
static Sym *sym_free;                 /* symbols of closed scopes, reused by the next declarations */
static void pop_scope(void) {
    int m = scope_mark.a[--scope_mark.n];
    scope_vla.n--;
    while (symstack.n > m) { Sym *s = symstack.a[--symstack.n]; s->id->sym = s->prev; if (s->kind == SK_REG) reg_free |= 1 << s->reg; else if (s->kind == SK_XREG) xreg_free |= 1 << s->reg; else if (s->kind == SK_VREG) vreg_free |= 1 << s->reg; s->prev = sym_free; sym_free = s; }
}
static Sym *declare(Id *id, int kind, Type *ty) {
    Sym *s;
    if (sym_free) { s = sym_free; sym_free = s->prev; memset(s, 0, sizeof *s); }
    else s = xalloc(sizeof(Sym));
    s->kind = kind; s->ty = ty; s->id = id; s->prev = id->sym;
    id->sym = s;
    VPUSH(symstack, s);
    return s;
}

static Tok *toks;
static int ntoks, tp;
static int cur_line(void) { return toks[tp < ntoks ? tp : ntoks - 1].line; }
int lpcc_hosted;                        /* -hosted: system headers instead of the built-in library (objects only) */
#ifdef __aarch64__
int lpcc_arm64 = 1;       /* built for AArch64, it compiles for AArch64 */
#else
int lpcc_arm64;
#endif                         /* -target aarch64: the finished x86-64 of every function is rewritten (lpcc_arm64.inc) */
int lpcc_pie;                           /* -pie: a position independent executable (ET_DYN; the pointers in the data are relocated by a stub at the entry) */
int lpcc_san;                           /* -fsanitize=undefined: checks for overflow, division by zero, bad shifts, null pointers and array bounds */
enum { CC_O = 0, CC_NO = 1 };
enum { UB_OVERFLOW = 1, UB_DIV0, UB_SHIFT, UB_NULL, UB_INDEX };
static void san_ok(int cc, int kind);
static void san_nonnull(int reg);
static void san_overflow(Type *ct);
static void err(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char buf[400];
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    fail(cur_line(), "%s", buf);
}
static int is_p(int p) { return toks[tp].k == T_P && toks[tp].u.p == p; }
static int is_kw(int kw) { return toks[tp].k == T_ID && toks[tp].u.id->kw == kw; }
static int accept(int p) { if (is_p(p)) { tp++; return 1; } return 0; }
static void expect(int p) {
    if (!is_p(p)) {
        char c[4] = {(char)(p & 255), (char)((p >> 8) & 255), (char)((p >> 16) & 255), 0};
        err("expected '%s'", c);
    }
    tp++;
}
static Id *ident(void) {
    if (toks[tp].k != T_ID) err("expected a name");
    return toks[tp++].u.id;
}

/* ---------------------------------------------------------------- code buffer, labels, data */
static u8 *code;
static int clen, ccap;
static void B(int x) {
    if (clen == ccap) { ccap = ccap ? ccap * 2 : 1 << 16; code = realloc(code, (size_t)ccap); if (!code) abort(); }
    code[clen++] = (u8)x;
}
static void B4(i64 x) { B((int)(x & 255)); B((int)((x >> 8) & 255)); B((int)((x >> 16) & 255)); B((int)((x >> 24) & 255)); }
static int cpos(void) { return clen; }

static u8 *dbytes, *sbytes;
static int dlen, dcap, slen, scap;
static int dreal;                       /* dbytes[0, dreal) hold bytes; [dreal, dlen) are zeros that exist only as a length (a huge array with a few values costs no memory) */
static void dgrow(i64 n) {
    if (n <= dcap) return;
    while (dcap < n) dcap = dcap ? dcap * 2 : 4096;
    dbytes = realloc(dbytes, (size_t)dcap);
    if (!dbytes) abort();
}
static void dmat(i64 n) { if (n > dreal) { dgrow(n); memset(dbytes + dreal, 0, (size_t)(n - dreal)); dreal = (int)n; } }
static void dB(int x) {
    if (dlen >= dreal) { if (!x) { dlen++; return; } dmat(dlen); }
    dgrow(dlen + 1);
    dbytes[dlen++] = (u8)x;
    if (dlen > dreal) dreal = dlen;
}
static void sB(int x) {
    if (slen == scap) { scap = scap ? scap * 2 : 4096; sbytes = realloc(sbytes, (size_t)scap); }
    sbytes[slen++] = (u8)x;
}
static VEC(int) fixl;           /* pairs: position, label */
static VEC(int) labpos;
static VEC(Id *) deflabels;     /* every label with a definition (for the object file) */
static int lbl_count;

static int nl(void) { VPUSH(labpos, -1); return labpos.n - 1; }
static int last_lab = -1;
static void lab(int l) {
    int n = fixl.n;
    if (n >= 2 && fixl.a[n - 1] == l && fixl.a[n - 2] == clen - 4 && last_lab != clen && clen >= 5 && code[clen - 5] == 0xE9) {
        clen -= 5; fixl.n -= 2;           /* a jump to the very next instruction */
    }
    labpos.a[l] = cpos(); last_lab = cpos();
}
static void def_label(Id *id, int type, i64 off) {
    if (!id->ltype) VPUSH(deflabels, id);
    id->ltype = type; id->loff = off;
}

enum { RAX = 0, RCX = 1, RDX = 2, RBX = 3, RSP = 4, RBP = 5, RSI = 6, RDI = 7, R8 = 8, R9 = 9, R10 = 10, R11 = 11 };

typedef struct { int pos; Id *lab; int kind; i64 off; } Fix;       /* kind 0 call (rel32), 2 lea rip-relative; for data: absolute 64-bit + off */
static VEC(Fix) fixs, dfix;
static int m_tail;                      /* bytes of an immediate that follow the memory operand (rip is taken after them) */
static Id *m_sym;                       /* when set, the memory operand is [rip + m_sym + disp] */
static int m_idx = -1, m_sc = 1;        /* when set, the memory operand is [base + m_idx*m_sc + disp] */
static void rexop(int w, int reg, int rm, int force) {
    int v = (w ? 8 : 0) | (reg >= 8 ? 4 : 0) | (rm >= 8 ? 1 : 0) | (m_idx >= 8 ? 2 : 0);
    if (v || force) B(0x40 | v);
}
static void rr(int w, int op, int reg, int rm) {
    int rv = (w ? 8 : 0) | (reg >= 8 ? 4 : 0) | (rm >= 8 ? 1 : 0);
    if (rv) B(0x40 | rv);
    if (op > 255) B(op >> 8);
    B(op & 255);
    B(0xC0 | ((reg & 7) << 3) | (rm & 7));
}
static void modrm_tail(int reg, int base, i64 disp) {
    int mod;
    if (m_sym) { B(((reg & 7) << 3) | 5); Fix f = {cpos(), m_sym, 3, disp - m_tail}; VPUSH(fixs, f); B4(0); return; }
    if (disp == 0 && (base & 7) != 5) mod = 0;
    else if (disp >= -128 && disp <= 127) mod = 1;
    else mod = 2;
    if (m_idx >= 0) {
        B((mod << 6) | ((reg & 7) << 3) | 4);
        B(((m_sc == 8 ? 3 : m_sc == 4 ? 2 : m_sc == 2 ? 1 : 0) << 6) | ((m_idx & 7) << 3) | (base & 7));
    } else {
        B((mod << 6) | ((reg & 7) << 3) | (base & 7));
        if ((base & 7) == 4) B(0x24);
    }
    if (mod == 1) B((int)(disp & 255));
    else if (mod == 2) B4(disp);
}
static void rm_mem(int w, int op, int reg, int base, i64 disp) {
    int rv = (w ? 8 : 0) | (reg >= 8 ? 4 : 0) | (base >= 8 ? 1 : 0) | (m_idx >= 8 ? 2 : 0);
    if (rv) B(0x40 | rv);
    if (op > 255) B(op >> 8);
    B(op & 255);
    modrm_tail(reg, base, disp);
}
static int zext_end = -1;               /* a mov eax,eax (32-bit zero extension) ends here */
static int movi_end = -1, movi_reg;     /* a "mov r32, imm" of a non-negative int constant ends here */
static i64 movi_val;
static void i_mov_ri(int r, i64 imm) {
    if (imm >= 0 && imm <= 0xffffffffLL) {
        if (imm <= 0x7fffffffLL) { movi_reg = r; movi_val = imm; movi_end = cpos() + 5 + (r >= 8); }
        if (r >= 8) B(0x41);
        B(0xB8 + (r & 7));
        B4(imm);
    } else if (imm >= -2147483648LL && imm < 0) {
        rexop(1, 0, r, 0);
        B(0xC7);
        B(0xC0 | (r & 7));
        B4(imm);
    } else {
        B(0x48 | (r >= 8 ? 1 : 0));
        B(0xB8 + (r & 7));
        B4(imm);
        B4(imm >> 32);
    }
}
static void i_mov_rr(int d, int s) { rr(1, 0x89, s, d); }
enum { LD_Q, LD_D, LD_SD, LD_BZ, LD_BS, LD_WZ, LD_WS };
static int sld_end = -1, sld_pos, sld_reg, sld_base, sld_kind, sld_idx, sld_sc;      /* a sign-extending load just emitted (so a zero extension can replace it) */
static i64 sld_disp;
static void i_ld(int r, int base, i64 disp, int kind) {
    sld_pos = clen; sld_reg = r; sld_base = base; sld_disp = disp; sld_kind = kind; sld_idx = m_idx; sld_sc = m_sc;
    switch (kind) {
    case LD_Q: rm_mem(1, 0x8B, r, base, disp); break;
    case LD_D: rm_mem(0, 0x8B, r, base, disp); break;
    case LD_SD: rm_mem(1, 0x63, r, base, disp); break;
    case LD_BZ: rm_mem(0, 0x0FB6, r, base, disp); break;
    case LD_BS: rm_mem(1, 0x0FBE, r, base, disp); break;
    case LD_WZ: rm_mem(0, 0x0FB7, r, base, disp); break;
    default: rm_mem(1, 0x0FBF, r, base, disp); break;
    }
    sld_end = (kind == LD_BS || kind == LD_WS || kind == LD_SD) ? clen : -1;
}
static void i_st(int base, i64 disp, int r, int size) {
    if (size == 1) { rexop(0, r, base, r >= 4); B(0x88); modrm_tail(r, base, disp); }
    else if (size == 2) { B(0x66); rm_mem(0, 0x89, r, base, disp); }
    else if (size == 4) rm_mem(0, 0x89, r, base, disp);
    else rm_mem(1, 0x89, r, base, disp);
}
static void i_lea(int r, int base, i64 disp) { rm_mem(1, 0x8D, r, base, disp); }
static int sdepth;          /* 8-byte slots pushed on top of the frame right now (the stack is 16-byte aligned at depth 0, so calls know whether they must pad) */
static void i_push(int r) { if (r >= 8) B(0x41); B(0x50 + (r & 7)); sdepth++; }
static void i_pop(int r) { if (r >= 8) B(0x41); B(0x58 + (r & 7)); sdepth--; }
enum { A_ADD, A_OR, A_AND, A_SUB, A_XOR, A_CMP };
static const int ALU_OPS[] = {0x01, 0x09, 0x21, 0x29, 0x31, 0x39};
static const int ALU_EXT[] = {0, 1, 4, 5, 6, 7};
static void i_alu_ri(int op, int r, i64 imm);
static void load_ty(Type *t, int dst, int base, i64 disp);
static int ldr_pos = -1, ldr_end = -2, ldr_reg;
static int ad_end = -1, ad_start, ad_base, ad_idx, ad_sc;      /* rax = [ad_base + ad_idx*ad_sc + ad_disp] was just computed (code from ad_start) */
static i64 ad_disp;
static int ad_post;                 /* ... and the base register was advanced by this much afterwards (p++) */
static Type *sop_ty;
static int sop_off;
static int sop_end = -1, sop_kind, sop_r;   /* tail `mov rcx, imm|reg` of a simple operand */
static i64 sop_imm;
static int sop_pos;
static void i_alu(int op, int d, int s) {
    if (d == RAX && s == RCX && sop_end == clen && sop_kind && !(sop_kind == 3 && !(op == A_CMP && ldr_end == sop_pos))) {
        sop_end = -1;
        clen = sop_pos;
        if (op == A_CMP && ldr_end == sop_pos && sop_kind == 3) {   /* drop the copy of the register */
            clen = ldr_pos; ldr_end = -2;
            load_ty(sop_ty, RCX, RBP, sop_off);
            rr(1, ALU_OPS[op], RCX, ldr_reg);
            return;
        }
        if (op == A_CMP && ldr_end == sop_pos) {      /* mov rax, reg; cmp rax, x  ->  cmp reg, x */
            clen = ldr_pos; ldr_end = -2;
            if (sop_kind == 1) { i_alu_ri(op, ldr_reg, sop_imm); return; }
            rr(1, ALU_OPS[op], sop_r, ldr_reg);
            return;
        }
        if (sop_kind == 1) { i_alu_ri(op, RAX, sop_imm); return; }
        s = sop_r;
    }
    rr(1, ALU_OPS[op], s, d);
}
static void i_alu_ri(int op, int r, i64 imm) {
    rexop(1, 0, r, 0);
    if (imm >= -128 && imm <= 127) { B(0x83); B(0xC0 | (ALU_EXT[op] << 3) | (r & 7)); B((int)(imm & 255)); }
    else { B(0x81); B(0xC0 | (ALU_EXT[op] << 3) | (r & 7)); B4(imm); }
}
static void i_imul(int d, int s) { rr(1, 0x0FAF, d, s); }
static void i_imul_ri(int d, int s, i64 imm) { rr(1, 0x69, d, s); B4(imm); }
static void i_imul_ri32(int d, int s, i64 imm) { rr(0, 0x69, d, s); B4(imm); }      /* 32-bit: the upper half of the result is zero */
static void i_imul32(int d, int s) { rr(0, 0x0FAF, d, s); }
static int mul32;
enum { S_SHL = 4, S_SHR = 5, S_SAR = 7 };
static void i_shift_imm(int kind, int r, int n) { rexop(1, 0, r, 0); B(0xC1); B(0xC0 | (kind << 3) | (r & 7)); B(n); }
static void i_shift(int kind) { B(0x48); B(0xD3); B(0xC0 | (kind << 3)); }
enum { U_NOT = 2, U_NEG = 3, U_DIV = 6, U_IDIV = 7 };
static void i_unary(int kind, int r) { rexop(1, 0, r, 0); B(0xF7); B(0xC0 | (kind << 3) | (r & 7)); }
static void i_cqo(void) { B(0x48); B(0x99); }
static void i_test_rax(void) { B(0x48); B(0x85); B(0xC0); }
enum { CC_E = 4, CC_NE = 5, CC_B = 2, CC_AE = 3, CC_BE = 6, CC_A = 7, CC_L = 12, CC_GE = 13, CC_LE = 14, CC_G = 15 };
static int cc_inv(int cc) { return cc ^ 1; }
static int set_cc, set_pos = -1, set_end = -1;
static void i_setcc(int cc) { B(0x0F); B(0x90 + cc); B(0xC0); set_cc = cc; set_pos = cpos(); }
static void i_movzx_al(void) { B(0x0F); B(0xB6); B(0xC0); set_end = set_pos == cpos() - 3 ? cpos() : -1; }
static void i_jcc(int cc, int l) { B(0x0F); B(0x80 + cc); VPUSH(fixl, cpos()); VPUSH(fixl, l); B4(0); }
static void i_jmp(int l) { B(0xE9); VPUSH(fixl, cpos()); VPUSH(fixl, l); B4(0); }
static void i_jz(int l) {
    if (cpos() == set_end && last_lab != set_end) { clen -= 6; i_jcc(cc_inv(set_cc), l); return; }
    i_test_rax(); i_jcc(CC_E, l);
}
static void i_jnz(int l) {
    if (cpos() == set_end && last_lab != set_end) { clen -= 6; i_jcc(set_cc, l); return; }
    i_test_rax(); i_jcc(CC_NE, l);
}
static void i_zero_eax(void) { B(0x31); B(0xC0); }
static void i_syscall(void) { B(0x0F); B(0x05); }
static void i_ret(void) { B(0xC3); }
enum { REP_MOVSB, REP_STOSB };
static void i_rep(int kind) { B(0xF3); B(kind == REP_MOVSB ? 0xA4 : 0xAA); }
/* copy sz bytes from [rsi] to [rdi] (rcx and xmm0 are scratch).  rep movsb costs tens of cycles just to start, far more under a
   hypervisor, so a short block is moved in the open: 16 bytes at a time, then what is left. */
static void i_ld(int r, int base, i64 disp, int kind);
static void i_st(int base, i64 disp, int r, int size);
static void rm_mem(int w, int op, int reg, int base, i64 disp);
static void i_mov_ri(int r, i64 v);
static void i_copy(i64 sz) {
    if (sz > 256) { i_mov_ri(RCX, sz); i_rep(REP_MOVSB); return; }
    i64 o = 0;
    for (; sz - o >= 16; o += 16) { B(0xF3); rm_mem(0, 0x0F6F, 0, RSI, o); B(0xF3); rm_mem(0, 0x0F7F, 0, RDI, o); }      /* movdqu */
    if (sz - o >= 8) { i_ld(RCX, RSI, o, LD_Q); i_st(RDI, o, RCX, 8); o += 8; }
    if (sz - o >= 4) { i_ld(RCX, RSI, o, LD_D); i_st(RDI, o, RCX, 4); o += 4; }
    if (sz - o >= 2) { i_ld(RCX, RSI, o, LD_WZ); i_st(RDI, o, RCX, 2); o += 2; }
    if (sz - o >= 1) { i_ld(RCX, RSI, o, LD_BZ); i_st(RDI, o, RCX, 1); }
}
static void i_ext(int bits, int un, int r) {
    if (un && sld_end == cpos() && sld_reg == r && last_lab != cpos() && ((bits == 8 && sld_kind == LD_BS && code[sld_pos + 1] == 0x0F && code[sld_pos + 2] == 0xBE) || (bits == 16 && sld_kind == LD_WS && code[sld_pos + 1] == 0x0F && code[sld_pos + 2] == 0xBF) || (bits == 32 && sld_kind == LD_SD && code[sld_pos + 1] == 0x63))) {
        int k = bits == 8 ? LD_BZ : bits == 16 ? LD_WZ : LD_D, mi = m_idx, ms = m_sc;
        clen = sld_pos; sld_end = -1;
        m_idx = sld_idx; m_sc = sld_sc;
        i_ld(r, sld_base, sld_disp, k);
        m_idx = mi; m_sc = ms;
        return;
    }
    if (bits == 8) rr(!un, un ? 0x0FB6 : 0x0FBE, r, r);
    else if (bits == 16) rr(!un, un ? 0x0FB7 : 0x0FBF, r, r);
    else if (movi_end == cpos() && movi_reg == r && last_lab != cpos()) return;   /* a small constant is already extended */
    else if (un) { rr(0, 0x89, r, r); if (r == RAX) zext_end = cpos(); }
    else rr(1, 0x63, r, r);
}
static void i_call_sym(Id *name) { B(0xE8); Fix f = {cpos(), name, 0, 0}; VPUSH(fixs, f); B4(0); }
static void i_jmp_sym(Id *name) { B(0xE9); Fix f = {cpos(), name, 0, 0}; VPUSH(fixs, f); B4(0); }
static int getenv_notail(void) { static int v = -1; if (v < 0) v = getenv("LPCC_NOTAIL") != NULL; return v; }
static void i_call_r(int r) { if (r >= 8) B(0x41); B(0xFF); B(0xD0 | (r & 7)); }
static void i_mov_sym(int r, Id *name) {
    rexop(1, r, 0, 0); B(0x8D); B(((r & 7) << 3) | 5);
    Fix f = {cpos(), name, 2, 0}; VPUSH(fixs, f); B4(0);
}
static void put32(u8 *a, int pos, i64 v) { a[pos] = (u8)v; a[pos + 1] = (u8)(v >> 8); a[pos + 2] = (u8)(v >> 16); a[pos + 3] = (u8)(v >> 24); }
static void end_function(void) {
    int jbase = 0;
    for (int i = 0; i < fixl.n; i += 2) {
        int pos = fixl.a[i], target;
        if (pos & 0x20000000) { jbase = pos & 0x1fffffff; continue; }       /* jump table: entries are relative to its start */
        int rel = pos & 0x40000000;
        pos &= 0x1fffffff;
        target = labpos.a[fixl.a[i + 1]];
        if (target < 0) fail(0, "a label is used but never defined (goto?)");
        put32(code, pos, rel ? target - jbase : target - (pos + 4));
    }
    fixl.n = 0;
}

static i64 bsslen;                                      /* zero-initialised objects live in .bss: no bytes in the file, none held while compiling */
typedef struct { Id *id; i64 off; } Obj;
typedef VEC(Obj) IdVec;
static IdVec dobj, sobj, bobj;                     /* every data, string and .bss object in address order */
static int dmaxal = 16, bmaxal = 16;                    /* the largest alignment asked of the data and .bss sections (up to a page) */
static void bss_def(Id *name, int al, i64 sz) { if (al > bmaxal) bmaxal = al; bsslen = (bsslen + al - 1) / al * al; def_label(name, 4, bsslen); name->lal = al; { Obj o = {name, bsslen}; VPUSH(bobj, o); } bsslen += sz; }
static void dlabel(Id *name, int al) { if (al > dmaxal) dmaxal = al > 4096 ? 4096 : al; while (dlen % al) dlen++; def_label(name, 2, dlen); name->lal = al; { Obj o = {name, name->loff}; VPUSH(dobj, o); } }
static void dzero(i64 n) { dlen += (int)n; }
static void dext(int n) { if (dlen < n) dlen = n; }
static void dput(int pos, i64 v, int size) {
    dext(pos + size);
    dmat(pos + size);
    for (int i = 0; i < size; i++) dbytes[pos + i] = (u8)(v >> (8 * i));
}

/* ---------------------------------------------------------------- floating point (values are IEEE bit patterns in rax) */
static i64 f64_bits(double x) { i64 r; memcpy(&r, &x, 8); return r; }
static i64 f32_bits(double x) { float f = (float)x; uint32_t r; memcpy(&r, &f, 4); return r; }
static void sse(int pre, int op, int x, int y, int w) {
    if (pre) B(pre);
    rexop(w, x, y, 0);
    B(0x0F); B(op);
    B(0xC0 | ((x & 7) << 3) | (y & 7));
}
static void to_x(int x, int r, int dbl) { sse(0x66, 0x6E, x, r, dbl); }
static void from_x(int r, int x, int dbl) { sse(0x66, 0x7E, x, r, dbl); }

/* ---------------------------------------------------------------- constant expressions (#if and C constants: one evaluator over toks / tp) */
typedef struct { i64 v; Id *lbl; int un; int ps; } CV;      /* ps: size of the object a label address points to (what `+ n` scales by; 0 means 1) */   /* un: an unsigned 64-bit value (size_t, ~0UL ...) */
static int cx_mode;
static Type *type_name(void);
static Type *typeof_expr_type(void);
static int type_start_at(int i);
static int is_type_start(void);
static Type *expr_type_unary(void);
static Id *new_str(const u8 *s, int n);

static i64 cx_num(CV v) {
    if (v.lbl) err("not an integer constant");
    return v.v;
}
static CV cvn(i64 v) { CV c = {v, NULL, 0}; return c; }
static CV cvu(i64 v, int un) { CV c = {v, NULL, un}; return c; }
static CV cx_cond(void);
static Id *goto_tid(Id *name);
static int goto_label(Id *name);
static Member *find_member_opt(Type *st, Id *name, int *off);

static int ty_same(Type *a, Type *b);
static int is_assign_op(int p);
/* __builtin_constant_p(e) and __builtin_types_compatible_p(t1, t2): tp is at the '(' ; the result is an int constant (e is not evaluated) */
static int builtin_pred(int which) {
    expect(P1('('));
    if (which == 2) {
        Type *a = type_name();
        expect(P1(','));
        Type *b = type_name();
        expect(P1(')'));
        return ty_same(a, b) && (a->k != K_STRUCT || a == b) && a->sz == b->sz;
    }
    int d = 0, ok = 1;
    for (;; tp++) {
        Tok *x = &toks[tp];
        if (x->k == T_EOF) err("unterminated __builtin_constant_p");
        if (x->k == T_P) {
            int p = x->u.p;
            if (p == P1('(')) { if (tp > 0 && toks[tp - 1].k == T_ID && !toks[tp - 1].u.id->kw) ok = 0; d++; continue; }
            if (p == P1(')')) { if (d == 0) break; d--; continue; }
            if (is_assign_op(p) || p == P2('+', '+') || p == P2('-', '-') || p == P1('{')) ok = 0;
        } else if (x->k == T_ID) {
            Id *id = x->u.id;
            if (!id->kw && !(id->sym && (id->sym->kind == SK_CONST || id->sym->kind == SK_TYPEDEF))) ok = 0;
        }
    }
    tp++;
    return ok;
}
static CV cx_cond(void);
/* the operand of & in a static initializer: a global name, possibly in parentheses, then [i] and .member */
static CV cx_lvalue(Type **pcur) {
    CV c;
    Type *cur;
    if (is_p(P1('('))) {
        tp++;
        c = cx_lvalue(&cur);
        if (!is_p(P1(')'))) err("not a constant address");
        tp++;
    } else {
        Tok *n = &toks[tp++];
        Sym *s = n->k == T_ID ? n->u.id->sym : NULL;
        if (!s || s->kind == SK_LOCAL) err("not a constant address");
        c = (CV){0, s->label, 0, 0};
        cur = s->ty;
    }
    while (is_p(P1('[')) || is_p(P1('.'))) {          /* &arr[3], &obj.member, &arr[2].member */
        if (is_p(P1('['))) {
            if (cur->k != K_ARR) err("not a constant address");
            tp++;
            CV ix = cx_cond();
            c.v += cx_num(ix) * cur->b->sz;
            cur = cur->b;
            if (!is_p(P1(']'))) err("expected ']'");
            tp++;
        } else {
            tp++;
            int mo;
            Member *mm = cur->k == K_STRUCT && toks[tp].k == T_ID ? find_member_opt(cur, toks[tp].u.id, &mo) : NULL;
            if (!mm) err("not a constant address");
            c.v += mo; cur = mm->ty; tp++;
        }
    }
    *pcur = cur;
    return c;
}
static CV cx_primary(void) {
    Tok *t = &toks[tp++];
    if (t->k == T_ID && (t->u.id == ID_bcp || t->u.id == ID_btc)) return cvu(builtin_pred(t->u.id == ID_bcp ? 1 : 2), 0);
    if (t->k == T_NUM) return cvu(t->u.v, (t->un && t->lg) || t->u.v < 0);
    if (t->k == T_STR && cx_mode) {
        /* adjacent literals are joined */
        int total = TLEN(t);
        u8 *buf = malloc((size_t)total + 8);
        memcpy(buf, t->u.s, (size_t)total);
        while (toks[tp].k == T_STR) {
            buf = realloc(buf, (size_t)(total + TLEN(&toks[tp]) + 1));
            memcpy(buf + total, toks[tp].u.s, (size_t)TLEN(&toks[tp]));
            total += TLEN(&toks[tp]);
            tp++;
        }
        Id *l = new_str(buf, total);
        free(buf);
        CV c = {0, l, 0};
        return c;
    }
    if (t->k == T_P) {
        switch (t->u.p) {
        case P1('('):
            if (cx_mode && is_type_start()) {
                Type *ty = type_name();
                expect(P1(')'));
                CV v = cx_primary();
                if (v.lbl) { if (ty->k == K_PTR) v.ps = ty->b->sz > 0 ? ty->b->sz : 1; return v; }
                if (ty->k == K_PTR) v.ps = ty->b->sz > 0 ? ty->b->sz : 1; else v.ps = 0;
                if (ty->c == 1 && ty->sz < 8) {
                    u64 m = 1ULL << (ty->sz * 8), x = (u64)v.v & (m - 1);
                    v.v = (!ty->un && x >= m / 2) ? (i64)x - (i64)m : (i64)x;
                }
                if (ty->c == 1) v.un = ty->un && ty->sz == 8;
                return v;
            } else {
                CV v = cx_cond();
                if (is_p(P1(')'))) tp++;
                return v;
            }
        case P1('!'): return cvn(cx_num(cx_primary()) == 0);
        case P1('-'): { CV v = cx_primary(); return cvu((i64)(0 - (u64)cx_num(v)), v.un); }
        case P1('+'): return cx_primary();
        case P1('~'): { CV v = cx_primary(); return cvu(~cx_num(v), v.un); }
        case P2('&', '&'): {                                  /* &&label: the address of a label (GNU computed goto) */
            if (!cx_mode || toks[tp].k != T_ID) err("not a constant address");
            CV c = {0, goto_tid(toks[tp++].u.id), 0, 1};
            return c;
        }
        case P1('&'):
            if (cx_mode && is_p(P1('(')) && toks[tp + 1].k == T_P && toks[tp + 1].u.p == P1('(')) {
                /* &((T *)0)->m.n[2]: the offsetof idiom is a constant */
                int sv = tp;
                tp += 2;
                if (is_type_start()) {
                    Type *pt = type_name();
                    if (is_p(P1(')')) && toks[tp + 1].k == T_NUM && toks[tp + 1].u.v == 0 && toks[tp + 2].k == T_P && (toks[tp + 2].u.p == P1(')') || toks[tp + 2].u.p == P1('[')) &&
                        toks[tp + 3].k == T_P && toks[tp + 3].u.p == P2('-', '>') && pt->k == K_PTR && pt->b->k == K_STRUCT) {
                        tp += 3;
                        Type *cur = pt->b;
                        i64 off = 0;
                        int ok = 1;
                        while (ok && (is_p(P2('-', '>')) || is_p(P1('.')) || is_p(P1('[')))) {
                            if (is_p(P1('['))) {
                                tp++;
                                if (cur->k != K_ARR) { ok = 0; break; }
                                CV ix = cx_cond();
                                off += cx_num(ix) * cur->b->sz;
                                cur = cur->b;
                                if (!is_p(P1(']'))) { ok = 0; break; }
                                tp++;
                                continue;
                            }
                            tp++;
                            if (toks[tp].k != T_ID || cur->k != K_STRUCT) { ok = 0; break; }
                            int mo;
                            Member *mm = find_member_opt(cur, toks[tp].u.id, &mo);
                            if (!mm) { ok = 0; break; }
                            off += mo; cur = mm->ty; tp++;
                        }
                        if (ok) return cvn(off);
                    }
                }
                tp = sv;
            }
            if (cx_mode) {
                Type *cur;
                CV c = cx_lvalue(&cur);
                c.ps = cur->sz > 0 ? cur->sz : 1;
                return c;
            }
            break;
        }
    }
    if (t->k == T_ID) {
        Id *id = t->u.id;
        if (cx_mode) {
            if (id->kw == KW_SIZEOF) {
                Type *ty;
                if (is_p(P1('(')) && type_start_at(tp + 1)) { tp++; ty = type_name(); expect(P1(')')); }
                else ty = expr_type_unary();
                return cvu(ty->sz, 1);
            }
            if (id->kw == KW_ALIGNOF) {
                expect(P1('('));
                Type *ty = type_name();
                expect(P1(')'));
                return cvu(ty->al, 1);
            }
            Sym *s = id->sym;
            if (!s) err("'%s' is not a constant", id->s);
            if (s->kind == SK_CONST) return cvn(s->val);
            if (s->kind == SK_GLOBAL || s->kind == SK_FUNC) {
                CV c = {0, s->label, 0, 1};
                Type *cur = s->ty;
                if (s->kind == SK_GLOBAL && cur->k == K_ARR) c.ps = cur->b->sz > 0 ? cur->b->sz : 1;
                if (s->kind == SK_GLOBAL && cur->k == K_ARR && (is_p(P1('[')) || is_p(P1('.')))) {      /* tab[1], tab[1][2].arr: an array that decays to an address */
                    while (is_p(P1('[')) || is_p(P1('.'))) {
                        if (is_p(P1('['))) {
                            if (cur->k != K_ARR) err("not a constant address");
                            tp++;
                            CV ix = cx_cond();
                            c.v += cx_num(ix) * cur->b->sz;
                            cur = cur->b;
                            if (!is_p(P1(']'))) err("expected ']'");
                            tp++;
                        } else {
                            tp++;
                            int mo;
                            Member *mm = cur->k == K_STRUCT && toks[tp].k == T_ID ? find_member_opt(cur, toks[tp].u.id, &mo) : NULL;
                            if (!mm) err("not a constant address");
                            c.v += mo; cur = mm->ty; tp++;
                        }
                    }
                    if (cur->k != K_ARR) err("'%s' is not a constant", id->s);
                    c.ps = cur->b->sz > 0 ? cur->b->sz : 1;
                }
                return c;
            }
            err("'%s' is not a constant", id->s);
        }
        return cvn(0);          /* an unknown identifier is 0 in #if */
    }
    if (cx_mode) err("not a constant expression");
    return cvn(0);
}

static const int CX_LEVELS[][5] = {{P2('|', '|')}, {P2('&', '&')}, {P1('|')}, {P1('^')}, {P1('&')}, {P2('=', '='), P2('!', '=')},
    {P1('<'), P1('>'), P2('<', '='), P2('>', '=')}, {P2('<', '<'), P2('>', '>')}, {P1('+'), P1('-')}, {P1('*'), P1('/'), P1('%')}};
#define NLEVELS 10
static CV cx_bin(int level) {
    if (level >= NLEVELS) return cx_primary();
    CV l = cx_bin(level + 1);
    for (;;) {
        if (toks[tp].k != T_P) break;
        int op = toks[tp].u.p, found = 0;
        for (int k = 0; k < 5 && CX_LEVELS[level][k]; k++) if (CX_LEVELS[level][k] == op) found = 1;
        if (!found) break;
        tp++;
        CV r = cx_bin(level + 1);
        if (op == P1('+') || op == P1('-')) {
            int sg = op == P1('+') ? 1 : -1;
            if (l.lbl) { l.v += sg * cx_num(r) * (l.ps > 0 ? l.ps : 1); continue; }
            if (r.lbl) { if (sg < 0) err("not a constant expression"); r.v += l.v * (r.ps > 0 ? r.ps : 1); l = r; continue; }
            if (l.ps > 0 && r.ps > 0) {                 /* pointer - pointer: a count of elements */
                if (sg > 0) err("not a constant expression");
                l.v = (i64)((u64)l.v - (u64)r.v) / l.ps; l.ps = 0; l.un = 0;
                continue;
            }
            if (r.ps > 0) { if (sg < 0) err("not a constant expression"); l.v = (i64)((u64)l.v * (u64)r.ps + (u64)r.v); l.ps = r.ps; l.un |= r.un; continue; }
            l.v = (i64)((u64)l.v + (u64)(sg * r.v) * (u64)(l.ps > 0 ? l.ps : 1)); l.un |= r.un;
            continue;
        }
        i64 a = cx_num(l), b = cx_num(r), v;
        int un = l.un || r.un;
        switch (op) {
        case P2('|', '|'): v = a != 0 || b != 0; break;
        case P2('&', '&'): v = a != 0 && b != 0; break;
        case P1('|'): v = a | b; break;
        case P1('^'): v = a ^ b; break;
        case P1('&'): v = a & b; break;
        case P2('=', '='): v = a == b; break;
        case P2('!', '='): v = a != b; break;
        case P1('<'): v = un ? (u64)a < (u64)b : a < b; break;
        case P1('>'): v = un ? (u64)a > (u64)b : a > b; break;
        case P2('<', '='): v = un ? (u64)a <= (u64)b : a <= b; break;
        case P2('>', '='): v = un ? (u64)a >= (u64)b : a >= b; break;
        case P2('<', '<'): v = (i64)((u64)a << (b & 63)); break;
        case P2('>', '>'): v = un && l.un ? (i64)((u64)a >> (b & 63)) : a >> (b & 63); break;
        case P1('*'): v = (i64)((u64)a * (u64)b); break;
        case P1('/'): if (b == 0) { if (cx_mode) err("division by zero in a constant"); v = 0; } else v = un ? (i64)((u64)a / (u64)b) : (b == -1) ? (i64)(0 - (u64)a) : a / b; break;
        default: if (b == 0) { if (cx_mode) err("division by zero in a constant"); v = 0; } else v = un ? (i64)((u64)a % (u64)b) : (b == -1) ? 0 : a % b; break;
        }
        l = cvu(v, un && op != P1('<') && op != P1('>') && op != P2('<', '=') && op != P2('>', '=') && op != P2('=', '=') && op != P2('!', '=') && op != P2('|', '|') && op != P2('&', '&'));
    }
    return l;
}
static CV cx_cond(void) {
    CV c = cx_bin(0);
    if (is_p(P1('?'))) {
        tp++;
        CV a = cx_cond();
        if (is_p(P1(':'))) tp++;
        CV b = cx_cond();
        return cx_num(c) != 0 ? a : b;
    }
    return c;
}
static CV const_expr(void) {
    cx_mode = 1;
    CV v = cx_cond();
    cx_mode = 0;
    return v;
}
static i64 const_int(void) { return cx_num(const_expr()); }

/* ---------------------------------------------------------------- the preprocessor driver */
static VEC(const char *) inc_dirs;
static int inc_depth;
static TokVec pp_out;

static i64 pp_eval(Tok *rest, int n, int line) {
    TokVec pre = {0}, ex = {0};
    for (int i = 0; i < n;) {
        Tok *t = &rest[i];
        if (t->k == T_ID && t->u.id->kw == KW_DEFINED) {
            Id *name = NULL;
            if (i + 1 < n && is_pp(&rest[i + 1], P1('('))) { if (i + 2 < n && rest[i + 2].k == T_ID) name = rest[i + 2].u.id; i += 4; }
            else { if (i + 1 < n && rest[i + 1].k == T_ID) name = rest[i + 1].u.id; i += 2; }
            Tok r = mk_tok(T_NUM, line, 0);
            r.u.v = name && name->macro ? 1 : 0;
            VPUSH(pre, r);
            continue;
        }
        VPUSH(pre, *t);
        i++;
    }
    expand(pre.a, pre.n, &ex, NULL, 0);
    Tok e = mk_tok(T_EOF, line, 0);
    VPUSH(ex, e);
    Tok *st = toks; int sn = ntoks, sp = tp;
    toks = ex.a; ntoks = ex.n; tp = 0;
    int save = cx_mode;
    cx_mode = 0;
    CV v = cx_cond();
    cx_mode = save;
    toks = st; ntoks = sn; tp = sp;
    free(pre.a); free(ex.a);
    return v.v;
}

int (*lpcc_read_hook)(const char *path);     /* the Sprint module checks its sandbox here */
static char *read_raw(const char *path, size_t *len) {      /* the bytes as they are (#embed) */
    if (lpcc_read_hook && !lpcc_read_hook(path)) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)n + 1);
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    buf[got] = 0;
    *len = got;
    return buf;
}
static char *read_file(const char *path, size_t *len) {      /* a source text */
    char *buf = read_raw(path, len);
    if (!buf) return NULL;
    size_t got = *len;
    if (memchr(buf, '\r', got)) {          /* CRLF line ends: a backslash before them still joins the lines */
        size_t w = 0;
        for (size_t r = 0; r < got; r++) if (buf[r] != '\r' || r + 1 >= got || buf[r + 1] != '\n') buf[w++] = buf[r];
        got = w;
    }
    buf[got] = 0;
    *len = got;
    return buf;
}

static VEC(Id *) defined_ids;
static void pp_define(Tok *rest, int n, int line) {
    if (n == 0 || rest[0].k != T_ID) fail(line, "#define needs a name");
    Macro *m = xalloc(sizeof(Macro));
    int k = 1;
    if (n > 1 && is_pp(&rest[1], P1('(')) && !rest[1].sp) {
        m->fn = 1;
        k = 2;
        while (k < n && !is_pp(&rest[k], P1(')'))) {
            if (rest[k].k == T_ID) { if (m->np >= 32) fail(line, "too many macro parameters"); m->params[m->np++] = rest[k].u.id; }
            else if (is_pp(&rest[k], P3('.', '.', '.'))) m->va = 1;
            k++;
        }
        k++;
    }
    m->nbody = n > k ? n - k : 0;
    m->body = xalloc((size_t)(m->nbody ? m->nbody : 1) * sizeof(Tok));
    if (m->nbody) memcpy(m->body, rest + k, (size_t)m->nbody * sizeof(Tok));
    rest[0].u.id->macro = m;
    VPUSH(defined_ids, rest[0].u.id);
}

typedef struct { int taken, active, parent; } Cond;
static const char *hosted_header(const char *n);
static const char *builtin_header(const char *name, size_t *len);
static int is_intrin_header(const char *n);
static const char *hosted_header(const char *n);
/* #pragma once: the headers that said so are read as empty the next time */
static const char *pp_path;
static VEC(char *) once_files;
static int is_once(const char *path) {
    for (int i = 0; i < once_files.n; i++) if (!strcmp(once_files.a[i], path)) return 1;
    return 0;
}
/* #pragma pack: the value in force is recorded per token (pp_pk), a struct reads it at its '{' */
typedef struct { int at, val; } PackChg;
static VEC(PackChg) pk_chg;
static VEC(int) pk_stack;
static int pk_cur;
static u8 *pp_pk;
static void pragma_pack(const Tok *t, int n) {
    if (n < 3 || t[0].k != T_ID || strcmp(t[0].u.id->s, "pack") || !is_pp(&t[1], P1('('))) return;      /* other pragmas are ignored */
    int push = 0, pop = 0, val = -1;
    for (int i = 2; i < n && !is_pp(&t[i], P1(')')); i++) {
        if (t[i].k == T_ID && !strcmp(t[i].u.id->s, "push")) push = 1;
        else if (t[i].k == T_ID && !strcmp(t[i].u.id->s, "pop")) pop = 1;
        else if (t[i].k == T_NUM) val = (int)t[i].u.v;
    }
    if (push) VPUSH(pk_stack, pk_cur);
    if (pop) pk_cur = pk_stack.n ? pk_stack.a[--pk_stack.n] : 0;
    if (val >= 0) pk_cur = val <= 16 ? val : 0;
    else if (!push && !pop) pk_cur = 0;                  /* #pragma pack() */
    PackChg c = {pp_out.n, pk_cur};
    VPUSH(pk_chg, c);
}
static void pp_file(Tok *in, int nin, const char *dir) {
    VEC(Cond) stack = {0};
    int active = 1;
    int i = 0;
    int rs = 0;           /* start of the run of tokens that is waiting to be macro expanded (-1: inactive) */
#define FLUSH(upto) do { if (active && rs >= 0 && (upto) > rs) expand(in + rs, (upto) - rs, &pp_out, NULL, 0); } while (0)
    int rel_mark = 0, pd = 0;
    while (i < nin) {
        Tok *t = &in[i];
        if (t->k == T_EOF) break;
        if (inc_depth == 0 && i - rel_mark > 16384) {      /* the consumed part of the program's own tokens is not needed any more */
            int upto = rs >= 0 && rs < i ? rs : i;
            release_prefix(in, (size_t)nin * sizeof(Tok), (size_t)upto * sizeof(Tok));
            rel_mark = i;
        }
        if (t->bol && is_pp(t, P1('#'))) {
            int j = i + 1;
            while (j < nin && !in[j].bol) j++;
            FLUSH(i);
            Tok *d = &in[i + 1];
            int dn = j - i - 1;
            const char *name = dn > 0 && d[0].k == T_ID ? d[0].u.id->s : "";
            Tok *rest = d + 1;
            int rn = dn > 0 ? dn - 1 : 0;
            int line = t->line;
            if (!strcmp(name, "if") || !strcmp(name, "ifdef") || !strcmp(name, "ifndef")) {
                int v = 0;
                if (active) {
                    if (name[2] == 0) v = pp_eval(rest, rn, line) != 0;
                    else if (!strcmp(name, "ifdef")) v = rn > 0 && rest[0].k == T_ID && rest[0].u.id->macro;
                    else v = rn > 0 && rest[0].k == T_ID && !rest[0].u.id->macro;
                }
                Cond c = {v, active && v, active};
                VPUSH(stack, c);
                active = active && v;
            } else if (!strcmp(name, "elif")) {
                if (!stack.n) fail(line, "#elif without #if");
                Cond *top = &stack.a[stack.n - 1];
                if (top->taken || !top->parent) active = 0;
                else { int v = pp_eval(rest, rn, line) != 0; top->taken = v; active = v; }
            } else if (!strcmp(name, "else")) {
                if (!stack.n) fail(line, "#else without #if");
                Cond *top = &stack.a[stack.n - 1];
                active = top->parent && !top->taken;
                top->taken = 1;
            } else if (!strcmp(name, "endif")) {
                if (!stack.n) fail(line, "#endif without #if");
                active = stack.a[--stack.n].parent;
            } else if (active) {
                if (!strcmp(name, "define")) pp_define(rest, rn, line);
                else if (!strcmp(name, "undef")) { if (rn > 0 && rest[0].k == T_ID) { rest[0].u.id->macro = NULL; VPUSH(defined_ids, rest[0].u.id); } }
                else if (!strcmp(name, "include_next") && lpcc_hosted) {
                    /* the headers that chain to the compiler's own are replaced by hosted_header() */
                }
                else if (!strcmp(name, "include")) {
                    TokVec inc = {0};               /* #include MACRO: expand, then read the result */
                    if (rn > 0 && rest[0].k == T_ID) { expand(rest, rn, &inc, NULL, 0); rest = inc.a; rn = inc.n; }
                    if (rn > 0 && rest[0].k == T_P && rest[0].u.p == P1('<')) {          /* <name>: a file in an -I directory, else a built-in header */
                        char hn[128];
                        int hl = 0;
                        for (int k = 1; k < rn && !(rest[k].k == T_P && rest[k].u.p == P1('>')); k++) {
                            if (rest[k].k == T_ID && hl + rest[k].u.id->len < 120) { memcpy(hn + hl, rest[k].u.id->s, (size_t)rest[k].u.id->len); hl += rest[k].u.id->len; }
                            else if (rest[k].k == T_P && hl < 120 && (rest[k].u.p == P1('.') || rest[k].u.p == P1('/') || rest[k].u.p == P1('-') || rest[k].u.p == P1('+'))) hn[hl++] = (char)rest[k].u.p;
                            else if ((rest[k].k == T_NUM || rest[k].k == T_FLT) && hl < 100) hl += snprintf(hn + hl, 16, rest[k].k == T_NUM ? "%.0f" : "%.0f.", rest[k].k == T_NUM ? (double)rest[k].u.v : rest[k].u.d);      /* gnu/stubs-64.h */
                        }
                        hn[hl] = 0;
                        char *text = NULL;
                        size_t tl = 0;
                        char full[2048];
                        full[0] = 0;
                        { const char *h = lpcc_hosted ? hosted_header(hn) : NULL; if (h) { tl = strlen(h); text = xstrdup(h); } }
                        /* the system's intrinsic headers are written for gcc's vector types: always LPCC's own */
                        for (int q = 0; q < inc_dirs.n && !text && !is_intrin_header(hn); q++) { snprintf(full, sizeof full, "%s/%s", inc_dirs.a[q], hn); text = read_file(full, &tl); }
                        if (text && is_once(full)) { free(text); text = NULL; }
                        else if (text) {
                            TokVec it = {0};
                            lex(text, tl, &it);
                            free(text);
                            inc_depth++;
                            char *hdir = xstrdup(full);              /* "file" in this header is looked for beside it */
                            char *hsl = strrchr(hdir, '/');
                            if (hsl) *hsl = 0; else *hdir = 0;
                            const char *up = pp_path;
                            pp_path = xstrdup(full);
                            pp_file(it.a, it.n, lpcc_hosted && hosted_header(hn) ? "" : hdir);
                            pp_path = up;
                            inc_depth--;
                        } else {
                            size_t bl;
                            const char *bt = builtin_header(hn, &bl);
                            if (bt) {
                                TokVec it = {0};
                                lex(bt, bl, &it);
                                if (strcmp(hn, "complex.h")) for (int k = 0; k < it.n; k++) it.a[k].line = 0;          /* declarations in a built-in header are not uses of the library (complex.h defines functions that use it) */
                                inc_depth++;
                                pp_file(it.a, it.n, "");
                                inc_depth--;
                            } else if (lpcc_hosted && strcmp(hn, "__builtin.h")) { char m[160]; snprintf(m, sizeof m, "header <%s> not found", hn); fail(line, m); }
                        }
                    } else if (rn > 0 && rest[0].k == T_STR) {
                        if (inc_depth > 40) fail(line, "#include nested too deeply");
                        char path[1024];
                        snprintf(path, sizeof path, "%.*s", TLEN(&rest[0]), (const char *)rest[0].u.s);
                        char *text = NULL;
                        size_t tl = 0;
                        char full[2048];
                        for (int q = -1; q < inc_dirs.n && !text; q++) {
                            const char *dd = q < 0 ? dir : inc_dirs.a[q];
                            if (path[0] == '/' || !dd || !*dd) snprintf(full, sizeof full, "%s", path);
                            else snprintf(full, sizeof full, "%s/%s", dd, path);
                            text = read_file(full, &tl);
                        }
                        if (!text && lpcc_hosted) { const char *h = hosted_header(path); if (h) { tl = strlen(h); text = xstrdup(h); } }
                        if (!text) fail(line, "cannot open #include \"%s\"", path);
                        if (is_once(full)) { free(text); text = xstrdup(""); tl = 0; }
                        TokVec it = {0};
                        lex(text, tl, &it);
                        free(text);
                        char *ndir = xstrdup(full);
                        char *sl = strrchr(ndir, '/');
                        if (sl) *sl = 0; else { free(ndir); ndir = xstrdup(""); }
                        inc_depth++;
                        const char *up = pp_path;
                        pp_path = xstrdup(full);
                        pp_file(it.a, it.n, ndir);
                        pp_path = up;
                        inc_depth--;
                        /* the tokens of the included file are kept alive: their strings live in the arena, the vector itself too */
                    }
                } else if (!strcmp(name, "embed")) {                  /* C23 #embed "file": the bytes of a file (an image, say) as a comma-separated list */
                    if (!(rn > 0 && rest[0].k == T_STR)) fail(line, "#embed needs a \"file\"");
                    char path[1024], full[2048];
                    snprintf(path, sizeof path, "%.*s", TLEN(&rest[0]), (const char *)rest[0].u.s);
                    char *text = NULL;
                    size_t tl = 0;
                    for (int q = -1; q < inc_dirs.n && !text; q++) {
                        const char *dd = q < 0 ? dir : inc_dirs.a[q];
                        if (path[0] == '/' || !dd || !*dd) snprintf(full, sizeof full, "%s", path);
                        else snprintf(full, sizeof full, "%s/%s", dd, path);
                        text = read_raw(full, &tl);
                    }
                    if (!text) fail(line, "cannot open #embed \"%s\"", path);
                    for (size_t k = 0; k < tl; k++) {
                        if (k) { Tok c = mk_tok(T_P, line, 0); c.u.p = P1(','); VPUSH(pp_out, c); }
                        Tok n = mk_tok(T_NUM, line, 0);
                        n.u.v = (u8)text[k];
                        VPUSH(pp_out, n);
                    }
                    free(text);
                } else if (!strcmp(name, "error")) fail(line, "#error");
                else if (!strcmp(name, "line") || !strcmp(name, "warning") || !*name) { }
                else if (!strcmp(name, "pragma")) {
                    if (rn >= 1 && rest[0].k == T_ID && !strcmp(rest[0].u.id->s, "once") && pp_path) VPUSH(once_files, xstrdup(pp_path));
                    else pragma_pack(rest, rn);
                }
                else fail(line, "unknown directive #%s", name);
            }
            i = j;
            rs = active ? j : -1;
            pd = 0;
            continue;
        }
        if (t->k == T_P) {            /* a long run is expanded in pieces, cut where no macro call can be open (outside parentheses) */
            int pp = t->u.p;
            if (pp == P1('(')) pd++;
            else if (pp == P1(')')) pd--;
            else if (pd == 0 && (pp == P1(';') || pp == P1('}')) && active && rs >= 0 && i + 1 - rs > 4096) { FLUSH(i + 1); rs = i + 1; }
        }
        i++;
    }
    FLUSH(i);
    if (stack.n) fail(0, "unterminated #if");
    free(stack.a);
}

/* __attribute__((aligned(N))) is dropped from the token stream, but its N is kept: pp_al[i] = log2(N)+1 for the token that came right before it */
static u8 *pp_al;       /* low six bits: the alignment; PP_WEAK, PP_PACKED: the attributes */
#define PP_WEAK 0x40
#define PP_PACKED 0x80
#define PP_ALN(x) ((x) & 0x3f)
static void attr_aligned(const Tok *a, int from, int to, int at) {   /* tokens from..to are the ( ... ) of an attribute */
    for (int i = from; i < to; i++) {
        if (a[i].k != T_ID) continue;
        const char *n = a[i].u.id->s;
        if (!strcmp(n, "weak") || !strcmp(n, "__weak__")) { pp_al[at] |= PP_WEAK; continue; }
        if (!strcmp(n, "packed") || !strcmp(n, "__packed__")) { pp_al[at] |= PP_PACKED; continue; }
        if (strcmp(n, "aligned") && strcmp(n, "__aligned__")) continue;
        i64 v = 16;
        if (i + 2 < to && is_pp(&a[i + 1], P1('(')) && a[i + 2].k == T_NUM) v = a[i + 2].u.v;
        int l = 0;
        while (l < 13 && ((i64)1 << l) < v) l++;
        if (v > 0 && v <= 4096 && PP_ALN(pp_al[at]) < l + 1) pp_al[at] = (u8)((pp_al[at] & (PP_WEAK | PP_PACKED)) | (l + 1));
    }
}
/* the alignment asked for by attributes in the tokens [from, to) and the one just in front of them */
static int attr_align_of(int from, int to) {
    int r = 0;
    if (!pp_al) return 0;
    if (from > 0) from--;
    for (int i = from; i < to && i < ntoks; i++) if (PP_ALN(pp_al[i]) && (1 << (PP_ALN(pp_al[i]) - 1)) > r) r = 1 << (PP_ALN(pp_al[i]) - 1);
    return r;
}
static int attr_raw(int from, int to) {    /* the alignment attached to the tokens [from, to) */
    int r = 0;
    if (!pp_al) return 0;
    for (int i = from < 0 ? 0 : from; i < to && i < ntoks; i++) if (PP_ALN(pp_al[i]) && (1 << (PP_ALN(pp_al[i]) - 1)) > r) r = 1 << (PP_ALN(pp_al[i]) - 1);
    return r;
}
static int attr_weak(int from, int to) {
    if (!pp_al) return 0;
    for (int i = from > 0 ? from - 1 : 0; i < to && i < ntoks; i++) if (pp_al[i] & PP_WEAK) return 1;
    return 0;
}
static int attr_packed(int from, int to) {    /* packed attached to the tokens [from, to) */
    if (!pp_al) return 0;
    for (int i = from < 0 ? 0 : from; i < to && i < ntoks; i++) if (pp_al[i] & PP_PACKED) return 1;
    return 0;
}
static void preprocess(TokVec *raw, const char *dir) {
    pp_out.n = 0;
    pk_chg.n = 0; pk_stack.n = 0; pk_cur = 0;
    pp_file(raw->a, raw->n, dir);
    free(pp_al); pp_al = NULL;
    free(pp_pk); pp_pk = pk_chg.n ? calloc((size_t)pp_out.n + 2, 1) : NULL;
    int pkn = 0, pkv = 0;
    /* GNU attributes carry no meaning for the code LPCC makes: drop `__attribute__((...))` */
    int w = 0;
    for (int r = 0; r < pp_out.n; r++) {
        const Tok *t = &pp_out.a[r];
        while (pkn < pk_chg.n && pk_chg.a[pkn].at <= r) pkv = pk_chg.a[pkn++].val;
        if (t->k == T_ID && (t->u.id->xcls & 1) && r + 1 < pp_out.n && is_pp(&pp_out.a[r + 1], P1('('))) {
            int d = 0, q = r + 1;
            for (; q < pp_out.n; q++) {
                if (is_pp(&pp_out.a[q], P1('('))) d++;
                else if (is_pp(&pp_out.a[q], P1(')')) && --d == 0) break;
            }
            if (!pp_al) pp_al = calloc((size_t)pp_out.n + 2, 1);
            if (w > 0) attr_aligned(pp_out.a, r + 2, q, w - 1); else attr_aligned(pp_out.a, r + 2, q, 0);
            r = q;
            continue;
        }
        if (pp_pk) pp_pk[w] = (u8)pkv;
        pp_out.a[w++] = *t;
    }
    pp_out.n = w;
    Tok e = mk_tok(T_EOF, 0, 0);
    e.bol = 1;
    VPUSH(pp_out, e);
}

/* ---------------------------------------------------------------- declarations */
typedef struct { Id *name; Type *ret; int lret, vgp, vfp, vst, hret; } Fn;
static Fn *cur_fn;
static int nstr;

static Id *new_str(const u8 *s, int n) {
    Id *l = xalloc(sizeof(Id));
    l->ltype = 3; l->loff = slen; l->lal = 1;
    { Obj o = {l, l->loff}; VPUSH(sobj, o); }
    for (int i = 0; i < n; i++) sB(s[i]);
    sB(0);
    return l;
}

static int is_typeof_id(Id *id) { return (id->xcls & 4) != 0; }
static int type_start_at(int i) {
    Tok *t = &toks[i];
    if (t->k != T_ID) return 0;
    if (is_type_kw(t->u.id->kw) || is_typeof_id(t->u.id)) return 1;
    return t->u.id->sym && t->u.id->sym->kind == SK_TYPEDEF;
}
static int is_type_start(void) { return type_start_at(tp); }

static void skip_parens(void) {
    expect(P1('('));
    int d = 1;
    while (d > 0) {
        if (toks[tp].k == T_EOF) err("missing ')'");
        if (is_p(P1('('))) d++;
        else if (is_p(P1(')'))) d--;
        tp++;
    }
}

typedef struct { Id *name; Type *ty; } Decl;
static Decl declarator(Type *base);
static Type *struct_spec(int is_union);
static Type *enum_spec(void);

/* declspec: the type; *storage gets KW_STATIC, KW_EXTERN, KW_TYPEDEF or 0 */
static int spec_align;      /* _Alignas of the declaration just parsed */
static int spec_inline;     /* `inline` seen in it */
static Type *cx_type(int dbl);
static Type *ld_type(void);
/* types do not record `volatile`: every name in the rest of such a declaration is marked, and a function that mentions a marked name keeps all its loads and stores */
static int in_params;                   /* parsing a parameter list: an array dimension that is not a constant is a run-time one */
static int vol_par;                     /* in the declarations of parameters */
static int in_body;                     /* inside a function definition */
static VEC(Id *) vol_tmp;               /* marks that end with the next function: parameters and local variables */
static void mark_volatile(int t) {
    int depth = 0, pd = 0, local = vol_par || in_body, args = 0;     /* args: the depth of a parameter list inside the declaration */
    for (; toks[t].k != T_EOF; t++) {
        Tok *k = &toks[t];
        if (k->k == T_ID) { Id *id = k->u.id; if (!id->kw && !(id->sym && id->sym->kind == SK_TYPEDEF)) { if (!local && !args) id->vol = 1; else if (!id->vol) { id->vol = 2; VPUSH(vol_tmp, id); } } }
        else if (k->k == T_P) {
            if (k->u.p == P1(';') && !depth) return;
            if (k->u.p == P1('(')) { pd++; if (!args && ((toks[t - 1].k == T_ID && !toks[t - 1].u.id->kw) || (toks[t - 1].k == T_P && toks[t - 1].u.p == P1(')')))) args = pd; }
            if (k->u.p == P1(')')) { if (args == pd) args = 0; if (--pd < 0 && vol_par) return; }
            if (k->u.p == P1(',') && !pd && !depth && vol_par) return;
            if (k->u.p == P1('{')) { if (!depth && toks[t - 1].k == T_P && toks[t - 1].u.p == P1(')')) return; depth++; }
            if (k->u.p == P1('}') && --depth < 0) return;
        }
    }
}
static Type *declspec(int *storage) {
    spec_align = 0; spec_inline = 0;
    int cplx = 0;
    int sign = 0, size = 0, seen = 0;   /* sign 1 signed 2 unsigned; size 1 short 2 long 3 long long */
    Type *base = NULL;
    *storage = 0;
    for (;;) {
        Tok *t = &toks[tp];
        if (t->k != T_ID) break;
        Id *id = t->u.id;
        switch (id->kw) {
        case KW_STATIC: case KW_EXTERN: case KW_TYPEDEF: *storage = id->kw; tp++; continue;
        case KW_ATOMIC:
            tp++;
            if (is_p(P1('(')) && !seen) { tp++; base = type_name(); expect(P1(')')); seen = 1; }     /* _Atomic(T): atomic operations go through <stdatomic.h> */
            continue;
        case KW_INLINE: spec_inline = 1; tp++; continue;
        case KW_VOLATILE: mark_volatile(tp + 1); tp++; continue;
        case KW_CONST: case KW_REGISTER: case KW_AUTO: case KW_RESTRICT: case KW_NORETURN: case KW_THREAD_LOCAL:
            tp++; continue;
        case KW_ALIGNAS: {
            tp++;
            expect(P1('('));
            int al;
            if (type_start_at(tp)) al = type_name()->al; else al = (int)const_int();
            expect(P1(')'));
            if (al > spec_align) spec_align = al;
            continue;
        }
        case KW_SIGNED: sign = 1; seen = 1; tp++; continue;
        case KW_UNSIGNED: sign = 2; seen = 1; tp++; continue;
        case KW_SHORT: size = 1; seen = 1; tp++; continue;
        case KW_LONG: size = size == 0 ? 2 : 3; seen = 1; tp++; continue;
        case KW_VOID: base = &tVOID; seen = 1; tp++; continue;
        case KW_CHAR: base = &tCHAR; seen = 1; tp++; continue;
        case KW_INT: base = &tINT; seen = 1; tp++; continue;
        case KW_INT128: base = &tI128; seen = 1; tp++; continue;
        case KW_COMPLEX: cplx = 1; seen = 1; tp++; continue;
        case KW_BOOL: base = &tBOOL; seen = 1; tp++; continue;
        case KW_FLOAT: base = &tFLOAT; seen = 1; tp++; continue;
        case KW_DOUBLE: base = &tDOUBLE; seen = 1; tp++; continue;
        case KW_STRUCT: case KW_UNION: tp++; base = struct_spec(id->kw == KW_UNION); seen = 1; continue;
        case KW_ENUM: tp++; base = enum_spec(); seen = 1; continue;
        }
        if (!seen && id->sym && id->sym->kind == SK_TYPEDEF) { base = id->sym->ty; seen = 1; tp++; continue; }
        if (!seen && is_typeof_id(id)) {
            tp++; expect(P1('('));
            if (type_start_at(tp)) base = type_name();
            else base = typeof_expr_type();
            expect(P1(')')); seen = 1; continue;
        }
        break;
    }
    if (!seen) err("expected a type");
    if (cplx) {
        if (base == &tFLOAT) return cx_type(0);
        if (!base || base == &tDOUBLE) return cx_type(1);
        err("_Complex needs float or double");
    }
    Type *ty = base;
    if (base == &tI128) return sign == 2 ? &tU128 : &tI128;
    if (size == 1) ty = sign == 2 ? &tUSHORT : &tSHORT;
    else if (size >= 2 && base == &tDOUBLE) ty = ld_type();
    else if (size >= 2) ty = sign == 2 ? &tULONG : &tLONG;
    else if (!base || base == &tINT || base == &tCHAR) {
        if (base == &tCHAR) ty = sign == 2 ? &tUCHAR : &tCHAR;
        else ty = sign == 2 ? &tUINT : &tINT;
    }
    return ty;
}

static Member *find_member_opt(Type *st, Id *name, int *off) {
    for (int i = 0; i < st->nmem; i++) {
        Member *m = &st->mem[i];
        if (m->name == name) { *off = m->off; return m; }
        if (!m->name && m->ty->k == K_STRUCT) {
            int o2;
            Member *r = find_member_opt(m->ty, name, &o2);
            if (r) { *off = m->off + o2; return r; }
        }
    }
    return NULL;
}

static void add_member(Type *st, Id *name, Type *ty, int off, int bf) {
    st->mem = realloc(st->mem, (size_t)(st->nmem + 1) * sizeof(Member));
    st->mem[st->nmem].name = name; st->mem[st->nmem].ty = ty; st->mem[st->nmem].off = off; st->mem[st->nmem].bf = bf;
    st->nmem++;
}

static int cx_seen;
/* long double: sizeof 16, alignment 16, the x87 80-bit format in memory (the layout and the calling convention of GCC);
   every load converts it to a double and every store converts back, so the arithmetic has the precision of a double */
static Type *ld_type(void) {
    static Type *t;
    if (t) return t;
    t = xalloc(sizeof(Type));
    t->k = K_STRUCT; t->c = 0; t->sz = 16; t->al = 16; t->done = 1; t->isld = 1;
    cx_seen = 1;
    return t;
}
static Type *cx_type(int dbl) {
    static Type *cache[2];
    if (cache[dbl]) return cache[dbl];
    Type *t = xalloc(sizeof(Type)), *e = dbl ? &tDOUBLE : &tFLOAT;
    t->k = K_STRUCT; t->c = 0; t->sz = e->sz * 2; t->al = e->sz; t->done = 1; t->cx = dbl ? 2 : 1;
    add_member(t, intern_s("__re"), e, 0, 0);
    add_member(t, intern_s("__im"), e, e->sz, 0);
    cx_seen = 1;
    return cache[dbl] = t;
}

/* does the type mention a complex number (the IR backend does not compute with them)? */
static int cx_gen = 1;          /* counts the structs completed so far: a "no" that met an incomplete one is remembered until the next one */
static int cx_open;
static int cx_walk(Type *t, int depth);
static int cx_in_type(Type *t, int depth) {
    if (!t || depth >= 4) return 0;
    if (t->cxno && depth >= t->cxd) { if (t->cxno < 0) return 0; if (t->cxno == cx_gen) { cx_open = 1; return 0; } }
    int open = cx_open;
    cx_open = 0;
    if (cx_walk(t, depth)) return 1;
    t->cxno = cx_open ? cx_gen : -1; t->cxd = depth;
    cx_open |= open;
    return 0;
}
static int cx_walk(Type *t, int depth) {
    while (t && depth < 4) {
        if (t->cx || t->isld) return 1;
        if (t->k == K_PTR || t->k == K_ARR) { t = t->b; continue; }
        if (t->k == K_FUNC) {
            if (cx_in_type(t->ret, depth + 1)) return 1;
            for (int i = 0; i < t->np; i++) if (cx_in_type(t->params[i], depth + 1)) return 1;
            return 0;
        }
        if (t->k == K_STRUCT) { if (!t->done) cx_open = 1; for (int i = 0; i < t->nmem; i++) if (cx_in_type(t->mem[i].ty, depth + 1)) return 1; }
        return 0;
    }
    return 0;
}

static Type *struct_spec(int is_union) {
    Id *tag = NULL;
    int sattr = attr_raw(tp - 1, tp);       /* struct __attribute__((aligned(N))) tag { } */
    int packed = attr_packed(tp - 1, tp);
    if (toks[tp].k == T_ID) tag = toks[tp++].u.id;
    Type *st = NULL;
    if (tag && tag->tag && !(tag->tag->done && is_p(P1('{')) && (tag->tag->deftp == tp || scope_mark.n > 1))) st = tag->tag;
    else {
        st = xalloc(sizeof(Type));
        st->k = K_STRUCT; st->c = 0; st->al = 1; st->isunion = is_union;
        if (tag) tag->tag = st;
    }
    if (accept(P1('{'))) {
        if (st->done) err("redefinition of struct %s", tag ? tag->s : "");
        st->deftp = tp - 1;
        int off = 0, bo = 0, al = 1;
        int pack = pp_pk ? pp_pk[tp - 1] : 0;             /* #pragma pack(n): no member is aligned to more than n */
        if (pp_al && !packed)                  /* struct { ... } __attribute__((packed)): the members are laid out knowing it */
            for (int k = tp, d = 0; toks[k].k != T_EOF; k++) {
                if (toks[k].k != T_P) continue;
                if (toks[k].u.p == P1('{')) d++;
                else if (toks[k].u.p == P1('}') && d-- == 0) { packed = attr_packed(k, k + 1); break; }
            }
        while (!is_p(P1('}'))) {
            int storage;
            int mstart = tp;
            Type *base = declspec(&storage);
            int msa = spec_align;
            if (is_p(P1(';'))) {
                if (base->k != K_STRUCT) err("a member needs a name");
                int a2 = packed ? 1 : pack && pack < base->al ? pack : base->al;
                if (is_union) { add_member(st, NULL, base, 0, 0); off = imax(off, base->sz); }
                else {
                    bo = align_up((bo + 7) / 8, a2) * 8;
                    add_member(st, NULL, base, bo / 8, 0);
                    bo += base->sz * 8;
                }
                al = imax(al, a2);
            }
            while (!is_p(P1(';'))) {
                Decl d = declarator(base);
                int w = -1;
                if (accept(P1(':'))) w = (int)const_int();
                if (!d.name && w < 0) err("a member needs a name");
                int a = imax(packed || attr_packed(mstart, tp) ? 1 : d.ty->al, imax(msa, attr_raw(mstart, tp)));
                if (pack && a > pack) a = pack;
                Type *ut = d.ty;
                if (w >= 0) {
                    int u = ut->sz * 8;
                    if (w > u) err("bit-field wider than its type");
                    Type *bt = xalloc(sizeof(Type));
                    *bt = *ut;
                    bt->ptrto = NULL; bt->bw = w;
                    if (is_union) {
                        bt->bs = 0;
                        if (d.name) add_member(st, d.name, bt, 0, 1);
                        off = imax(off, ut->sz);
                    } else if (w == 0) bo = align_up(bo, u);
                    else {
                        if (bo / u != (bo + w - 1) / u) bo = align_up(bo, u);
                        int uoff = (bo / u) * ut->sz;
                        bt->bs = bo - uoff * 8;
                        if (d.name) add_member(st, d.name, bt, uoff, 1);
                        bo += w;
                    }
                    if (w > 0) al = imax(al, a);
                } else {
                    if (is_union) { add_member(st, d.name, d.ty, 0, 0); off = imax(off, d.ty->sz); }
                    else {
                        bo = align_up((bo + 7) / 8, a) * 8;
                        add_member(st, d.name, d.ty, bo / 8, 0);
                        bo += d.ty->sz * 8;
                    }
                    al = imax(al, a);
                }
                if (!accept(P1(','))) break;
            }
            expect(P1(';'));
        }
        if (!is_union) off = (bo + 7) / 8;
        expect(P1('}'));
        al = imax(al, imax(sattr, attr_raw(tp - 1, tp)));
        st->sz = align_up(off, al);
        st->al = al;
        st->done = 1;
        cx_gen++;
    }
    return st;
}

static Type *enum_spec(void) {
    if (toks[tp].k == T_ID) tp++;
    if (accept(P1('{'))) {
        i64 v = 0;
        while (!is_p(P1('}'))) {
            Id *name = ident();
            if (accept(P1('='))) v = const_int();
            Sym *s = declare(name, SK_CONST, &tINT);
            s->val = v;
            v++;
            if (!accept(P1(','))) break;
        }
        expect(P1('}'));
    }
    return &tINT;
}

static Type *decl_suffix(Type *ty);
static Decl declarator(Type *base) {
    while (is_p(P1('*'))) {
        tp++;
        base = ptr_to(base);
        while (is_kw(KW_CONST) || is_kw(KW_VOLATILE) || is_kw(KW_RESTRICT)) { if (is_kw(KW_VOLATILE)) mark_volatile(tp + 1); tp++; }
    }
    int paren_name = 0;                 /* `(name)`: a parenthesised declarator name (lua.h: `lua_State *(lua_newstate) (...)`); a typedef name there is a parameter list instead */
    if (is_p(P1('(')) && toks[tp + 1].k == T_ID && !is_type_kw(toks[tp + 1].u.id->kw) && toks[tp + 2].k == T_P && (toks[tp + 2].u.p == P1(')') || toks[tp + 2].u.p == P1('[')) &&
        !(toks[tp + 1].u.id->sym && toks[tp + 1].u.id->sym->kind == SK_TYPEDEF)) paren_name = 1;
    if (is_p(P1('(')) && ((toks[tp + 1].k == T_P && (toks[tp + 1].u.p == P1('*') || toks[tp + 1].u.p == P1('('))) || paren_name)) {
        int save = tp;
        tp++;
        int depth = 1;
        while (depth > 0) {
            if (toks[tp].k == T_EOF) err("missing ')'");
            if (is_p(P1('('))) depth++;
            else if (is_p(P1(')'))) depth--;
            tp++;
        }
        Type *ty = decl_suffix(base);
        int endp = tp;
        tp = save + 1;
        Decl r = declarator(ty);
        expect(P1(')'));
        tp = endp;
        return r;
    }
    Decl d = {NULL, NULL};
    if (toks[tp].k == T_ID && !is_type_kw(toks[tp].u.id->kw)) d.name = toks[tp++].u.id;
    d.ty = decl_suffix(base);
    return d;
}

static int is_vla_dim(void) {
    int k = tp, depth = 0;
    while (!(toks[k].k == T_P && toks[k].u.p == P1(']') && depth == 0)) {
        Tok *t = &toks[k];
        if (t->k == T_EOF) return 0;
        if (t->k == T_ID && t->u.id->kw == KW_SIZEOF && toks[k + 1].k == T_P && toks[k + 1].u.p == P1('(')) {
            /* sizeof(x) of an object whose size is fixed is a constant even when x is a local (sizeof(a)/sizeof(a[0])) */
            int e = k + 1, pd = 0, dyn = 0;
            for (; toks[e].k != T_EOF; e++) {
                if (toks[e].k == T_P && toks[e].u.p == P1('(')) pd++;
                else if (toks[e].k == T_P && toks[e].u.p == P1(')') && --pd == 0) break;
                else if (toks[e].k == T_ID) { Sym *sy = toks[e].u.id->sym; if (sy && (sy->kind == SK_VLA || (sy->ty && (sy->ty->vtp || sy->ty->dynoff)))) dyn = 1; }
            }
            if (dyn) return 1;
            k = e + 1;
            continue;
        }
        if (t->k == T_P && (t->u.p == P1('[') || t->u.p == P1('('))) depth++;
        else if (t->k == T_P && (t->u.p == P1(']') || t->u.p == P1(')'))) depth--;
        else if (t->k == T_ID && t->u.id->kw != KW_SIZEOF) {
            Sym *sy = t->u.id->sym;
            if (sy && (sy->kind == SK_LOCAL || sy->kind == SK_GLOBAL || sy->kind == SK_VLA || sy->kind == SK_ALN || sy->kind == SK_REG)) return 1;
        }
        k++;
    }
    return 0;
}

static int dim_not_const(void) {
    for (int k = tp; toks[k].k != T_EOF && !(toks[k].k == T_P && toks[k].u.p == P1(']')); k++)
        if (toks[k].k == T_ID && toks[k].u.id->kw != KW_SIZEOF && !(toks[k].u.id->sym && (toks[k].u.id->sym->kind == SK_CONST || toks[k].u.id->sym->kind == SK_TYPEDEF))) return 1;
    return 0;
}
static Type *decl_suffix(Type *ty) {
    if (is_p(P1('['))) {
        i64 dims[16];
        int vtps[16], nd = 0;
        while (accept(P1('['))) {
            if (nd >= 16) err("too many dimensions");
            vtps[nd] = 0;
            if (is_p(P1(']'))) dims[nd] = -1;
            else if ((cur_fn && is_vla_dim()) || (in_params && dim_not_const())) {
                dims[nd] = -4;
                vtps[nd] = tp;
                while (!is_p(P1(']'))) tp++;
            } else if ((dims[nd] = const_int()) < 0) err("an array size is negative");
            nd++;
            expect(P1(']'));
        }
        for (int i = nd - 1; i >= 0; i--) {
            ty = arr_of(ty, dims[i]);
            if (dims[i] == -4) ty->vtp = vtps[i];
        }
        return ty;
    }
    if (is_p(P1('('))) {
        tp++;
        Type *ft = xalloc(sizeof(Type));
        ft->k = K_FUNC; ft->c = 0; ft->sz = 1; ft->al = 1; ft->ret = ty;
        VEC(Type *) ps = {0};
        VEC(Id *) ns = {0};
        if (is_kw(KW_VOID) && toks[tp + 1].k == T_P && toks[tp + 1].u.p == P1(')')) { tp++; ft->proto = 1; }
        else if (toks[tp].k == T_ID && !toks[tp].u.id->kw && !is_type_start() && toks[tp + 1].k == T_P && (toks[tp + 1].u.p == P1(',') || toks[tp + 1].u.p == P1(')'))) {
            /* an old-style definition: f(a, b) int a; char *b; { ... } (a name without a declaration is an int) */
            ft->proto = 1;
            do {
                if (toks[tp].k != T_ID) err("a parameter name is expected");
                Type *it = &tINT;
                VPUSH(ps, it); VPUSH(ns, toks[tp].u.id); tp++;
            } while (accept(P1(',')));
            expect(P1(')'));
            while (is_type_start()) {
                int storage;
                Type *b = declspec(&storage);
                do {
                    in_params++;
                    Decl d = declarator(b);
                    in_params--;
                    Type *pt = d.ty;
                    if (pt->k == K_ARR) pt = ptr_to(pt->b);
                    else if (pt->k == K_FUNC) pt = ptr_to(pt);
                    else if (pt->k == K_FLOAT && !pt->cx) pt = &tDOUBLE;     /* the caller promotes */
                    int q = 0;
                    while (q < ns.n && ns.a[q] != d.name) q++;
                    if (q == ns.n) err("a declaration for a name that is not a parameter");
                    ps.a[q] = pt;
                } while (accept(P1(',')));
                expect(P1(';'));
            }
            ft->params = ps.a; ft->pnames = ns.a; ft->np = ps.n;
            return ft;
        }
        else if (!is_p(P1(')'))) {
            ft->proto = 1;
            for (;;) {
                if (accept(P3('.', '.', '.'))) { ft->va = 1; break; }
                int storage;
                vol_par++;
                Type *b = declspec(&storage);
                in_params++;
                Decl d = declarator(b);
                in_params--;
                vol_par--;
                Type *pt = d.ty;
                if (pt->k == K_ARR) pt = ptr_to(pt->b);
                else if (pt->k == K_FUNC) pt = ptr_to(pt);
                VPUSH(ps, pt);
                VPUSH(ns, d.name);
                if (!accept(P1(','))) break;
            }
        }
        expect(P1(')'));
        ft->params = ps.a; ft->pnames = ns.a; ft->np = ps.n;
        return ft;
    }
    return ty;
}

static Type *type_name(void) {
    int storage;
    Type *b = declspec(&storage);
    return declarator(b).ty;
}

/* ---------------------------------------------------------------- code generation helpers */
typedef struct { Type *ty; int lv; Id *label; int reg; } V;       /* lv: 0 value, 1 lvalue (address in rax), 2 bit-field, 3 local (just addressed by a lea), 4 register variable, 5 float value in an xmm register, 6 float register variable (xmm14/xmm15) */
static V mkv(Type *t, int lv) { V v = {t, lv, NULL, 0}; return v; }

static int frame, vla_last;
static int lit_start, lit_end = -1, sop_start, last_lea_start, last_lea_end = -1, last_lea_off;
static i64 lit_val, sop_val;
static Type *lit_ty;
static int sop_lit;

static void load_ty(Type *t, int dst, int base, i64 disp) {
    switch (t->k) {
    case K_CHAR: i_ld(dst, base, disp, t->un ? LD_BZ : LD_BS); break;
    case K_SHORT: i_ld(dst, base, disp, t->un ? LD_WZ : LD_WS); break;
    case K_INT: i_ld(dst, base, disp, t->un ? LD_D : LD_SD); break;
    case K_FLOAT: i_ld(dst, base, disp, LD_D); break;
    default: i_ld(dst, base, disp, LD_Q); break;
    }
}
static void store_ty(Type *t, int r) { i_st(r, 0, RAX, t->sz == 1 ? 1 : t->sz == 2 ? 2 : t->sz == 4 ? 4 : 8); }

static void conv(Type *a, Type *b) {
    if (IS128(a) || IS128(b)) err("__int128 is only supported in functions the IR backend takes (not -O0, -fno-ir, or a construct it gives up on)");
    if (b->isb) {
        if (a->isb || !(a->c == 1 || a->c == 2 || a->k == K_PTR)) return;
        if (a->c == 2) i_shift_imm(S_SHL, RAX, a->k == K_DOUBLE ? 1 : 33);     /* drop the sign bit: -0.0 is false too */
        i_test_rax();
        i_setcc(CC_NE);
        i_movzx_al();
        return;
    }
    if (b->c == 2) {
        int dbl = b->k == K_DOUBLE;
        if (a->c == 2) {
            if (a->k != b->k) {
                to_x(0, RAX, a->k == K_DOUBLE);
                sse(a->k == K_FLOAT ? 0xF3 : 0xF2, 0x5A, 0, 0, 0);
                from_x(RAX, 0, dbl);
            }
        } else if (a->c == 1) {
            if (a->un && a->sz == 8) {
                int lneg = nl(), lend = nl();
                i_test_rax();
                i_jcc(CC_L, lneg);
                sse(dbl ? 0xF2 : 0xF3, 0x2A, 0, RAX, 1);
                i_jmp(lend);
                lab(lneg);
                i_mov_rr(RCX, RAX);
                i_shift_imm(S_SHR, RAX, 1);
                i_alu_ri(A_AND, RCX, 1);
                i_alu(A_OR, RAX, RCX);
                sse(dbl ? 0xF2 : 0xF3, 0x2A, 0, RAX, 1);
                sse(dbl ? 0xF2 : 0xF3, 0x58, 0, 0, 0);
                lab(lend);
            } else sse(dbl ? 0xF2 : 0xF3, 0x2A, 0, RAX, 1);
            from_x(RAX, 0, dbl);
        }
        return;
    }
    if (a->c == 2 && b->c == 1) {
        to_x(0, RAX, a->k == K_DOUBLE);
        sse(a->k == K_DOUBLE ? 0xF2 : 0xF3, 0x2C, RAX, 0, 1);
        a = &tLONG;
    }
    if (b->c != 1) return;
    if (b->sz > a->sz && (a->un || !b->un || b->sz == 8)) return;         /* a negative signed char as an unsigned short needs its upper bits cleared */
    if (b->sz == a->sz && b->un == a->un) return;
    if (b->sz == 1) i_ext(8, b->un, RAX);
    else if (b->sz == 2) i_ext(16, b->un, RAX);
    else if (b->sz == 4) i_ext(32, b->un, RAX);
}

static void emit_lit(i64 v, Type *ty) {
    lit_start = clen;
    i_mov_ri(RAX, v);
    lit_end = cpos();
    lit_val = v; lit_ty = ty;
}

/* v as a value of the integer type t (0 when it cannot be represented here) */
static int wrap_to(i64 v, Type *t, i64 *out) {
    if (t->sz == 4) {
        i64 x = v & 0xffffffffLL;
        if (!t->un && x >= 2147483648LL) x -= 4294967296LL;
        *out = x;
        return 1;
    }
    if (t->sz == 8 && t->un && v < 0) return 0;
    *out = v;
    return 1;
}
static i64 absl(i64 a) { return a < 0 ? -a : a; }

static int fold(int op, i64 av, Type *at, i64 bv, Type *bt, i64 *rv, Type **rty) {
    const i64 LIM = 4611686018427387904LL;
    if (av > LIM || av < -LIM || bv > LIM || bv < -LIM) return 0;
    i64 x, y, r;
    if (op == P2('<', '<') || op == P2('>', '>')) {
        Type *rt = promote(at);
        if (!wrap_to(av, rt, &x) || bv < 0 || bv > 31) return 0;
        i64 res = op == P2('<', '<') ? (i64)((u64)x << bv) : x >> bv;
        if (op == P2('<', '<') && !wrap_to(res, rt, &res)) return 0;
        *rv = res; *rty = rt;
        return 1;
    }
    Type *ct = arith(at, bt);
    if (!wrap_to(av, ct, &x) || !wrap_to(bv, ct, &y)) return 0;
    switch (op) {
    case P1('+'): r = x + y; break;
    case P1('-'): r = x - y; break;
    case P1('*'): if (absl(x) > 2147483647 || absl(y) > 2147483647) return 0; r = x * y; break;
    case P1('/'): if (y == 0) return 0; r = x / y; break;
    case P1('%'): if (y == 0) return 0; r = x % y; break;
    case P1('&'): r = x & y; break;
    case P1('|'): r = x | y; break;
    case P1('^'): r = x ^ y; break;
    case P2('=', '='): *rv = x == y; *rty = &tINT; return 1;
    case P2('!', '='): *rv = x != y; *rty = &tINT; return 1;
    case P1('<'): *rv = x < y; *rty = &tINT; return 1;
    case P1('>'): *rv = x > y; *rty = &tINT; return 1;
    case P2('<', '='): *rv = x <= y; *rty = &tINT; return 1;
    case P2('>', '='): *rv = x >= y; *rty = &tINT; return 1;
    default: return 0;
    }
    if (!wrap_to(r, ct, &r)) return 0;
    *rv = r; *rty = ct;
    return 1;
}

static void norm(Type *t) { if (t->sz == 4 && t->c == 1) i_ext(32, t->un, RAX); }

/* store rax into the bit-field of type t whose unit is at [rdx]; leaves the stored (truncated) value in rax */
static void bf_store(Type *t) {
    i64 mask = (t->bw >= 64) ? -1 : (1LL << t->bw) - 1;
    i_mov_rr(RCX, RAX);
    i_mov_ri(R8, mask);
    i_alu(A_AND, RAX, R8);
    if (t->bs > 0) i_shift_imm(S_SHL, RAX, t->bs);
    i_ld(R9, RDX, 0, t->sz == 1 ? LD_BZ : t->sz == 2 ? LD_WZ : t->sz == 4 ? LD_D : LD_Q);
    i_mov_ri(R10, ~(mask << t->bs));
    i_alu(A_AND, R9, R10);
    i_alu(A_OR, R9, RAX);
    i_st(RDX, 0, R9, t->sz);
    i_mov_rr(RAX, RCX);
    i_shift_imm(S_SHL, RAX, 64 - t->bw);
    i_shift_imm(t->un ? S_SHR : S_SAR, RAX, 64 - t->bw);
}

/* long double: the x87 stack is used only inside these sequences (the red zone below rsp is the staging area) */
static void ld_load_rax(void) {         /* the 80-bit value at [rax] becomes the double bits in rax */
    B(0xDB); B(0x28);                   /* fld tbyte [rax] */
    B(0xDD); B(0x5C); B(0x24); B(0xF8); /* fstp qword [rsp-8] */
    i_ld(RAX, RSP, -8, LD_Q);
}
static void ld_push_x87(void) {         /* the double bits in rax go to st0 */
    i_st(RSP, -8, RAX, 8);
    B(0xDD); B(0x44); B(0x24); B(0xF8); /* fld qword [rsp-8] */
}
static void ld_store_rdx(void) {        /* the double bits in rax are stored as 80 bits at [rdx] */
    ld_push_x87();
    B(0xDB); B(0x3A);                   /* fstp tbyte [rdx] */
}
/* ---- 16-byte vector locals in registers ----
   A struct { T __lpv[N]; } of 16 bytes whose address is never taken lives in one of xmm4..xmm15 (SK_VREG, V.lv 8).  The __lp_v_*
   builtins leave their result in xmm1 (V.lv 9).  Anyone else who needs the value gets a copy in memory (vec_to_mem, from ld()).
   Calls clobber the registers, so the live ones are stored around them; a function with asm keeps everything in memory anyway. */
static int alloc(int size, int al);
static Type *vec_ty;
static int is_vec(Type *t) { return t->k == K_STRUCT && t->sz == 16 && t->nmem == 1 && t->mem[0].name && !strcmp(t->mem[0].name->s, "__lpv"); }
static void vmov(int x, int y) { if (x != y) sse(0x66, 0x6F, x, y, 0); }
static void vmem(int op, int x, int base, i64 disp) { B(0xF3); rm_mem(0, 0x0F00 | op, x, base, disp); }      /* movdqu: op 0x6F load, 0x7F store */
static V vec_to_mem(V v) {
    int off = alloc(16, 16);
    vmem(0x7F, v.lv == 8 ? v.reg : 1, RBP, off);
    i_lea(RAX, RBP, off);
    return mkv(v.ty, 1);
}
static void vregs_around(int op) {      /* op 0x7F: save the live vector registers, 0x6F: bring them back */
    for (int r = 4; r <= 15; r++) if (!(vreg_free & (1 << r))) vmem(op, r, RBP, vreg_slot[r]);
}
static V vec_builtin(const char *f);
static void vec_into(V v, int x);
static int try_vreg(Id *name);
static V ld(V v) {
    if (v.lv == 8 || v.lv == 9) return vec_to_mem(v);
    Type *t = v.ty;
    if (t->isld && v.lv) { ld_load_rax(); return mkv(&tLDV, 0); }
    if (IS128(t)) err("__int128 is only supported in functions the IR backend takes (not -O0, -fno-ir, or a construct it gives up on)");
    if (t->k == K_ARR) return mkv(ptr_to(t->b), 0);
    if (t->k == K_FUNC) return mkv(ptr_to(t), 0);
    if (t->k == K_STRUCT) return v;
    if (!v.lv) return v;
    if (v.lv == 5) { from_x(RAX, v.reg, t->k == K_DOUBLE); return mkv(t, 0); }       /* value kept in an xmm register by the floating point fast path */
    if (v.lv == 6) { from_x(RAX, v.reg, t->k == K_DOUBLE); return mkv(t, 0); }
    if (v.lv == 4) { ldr_pos = clen; i_mov_rr(RAX, v.reg); ldr_end = clen; ldr_reg = v.reg; return mkv(t, 0); }
    if (v.lv == 3 && cpos() == last_lea_end) {
        clen = last_lea_start;
        load_ty(t, RAX, RBP, last_lea_off);
        return mkv(t, 0);
    }
    if (v.lv == 1 && !lpcc_san && last_lab != cpos()) {         /* the address was just computed from registers: load from it directly */
        if (ad_end == cpos()) {
            clen = ad_start; ad_end = -1; ldr_end = -2;
            m_idx = ad_idx; m_sc = ad_sc;
            if (ad_post) { i_alu_ri(A_ADD, ad_base, ad_post); load_ty(t, RAX, ad_base, ad_disp - ad_post); }     /* advance first: the load stays the last instruction */
            else load_ty(t, RAX, ad_base, ad_disp);
            m_idx = -1;
            return mkv(t, 0);
        }
        if (ldr_end == cpos()) {
            clen = ldr_pos; ldr_end = -2;
            load_ty(t, RAX, ldr_reg, 0);
            return mkv(t, 0);
        }
    }
    san_nonnull(RAX);
    load_ty(t, RAX, RAX, 0);
    if (v.lv == 2) {
        i_shift_imm(S_SHL, RAX, 64 - t->bs - t->bw);
        i_shift_imm(t->un ? S_SHR : S_SAR, RAX, 64 - t->bw);
        return mkv((t->sz <= 4 && (!t->un || t->bw < 32)) ? &tINT : t, 0);
    }
    return mkv(t, 0);
}


/* ---- floating point expressions kept in xmm8..xmm15 (no calls inside; xmm0/xmm1 stay free for the slow path) */
static int xdepth;
#define XB 8
static void xmem(Type *t, int op, int x, int base, i64 disp) { B(t->k == K_DOUBLE ? 0xF2 : 0xF3); rm_mem(0, op, x, base, disp); }     /* op 0x0F10 load, 0x0F11 store */
static int fx_ok(Type *t) { if (vreg_free != 0xfff0) return 0;   /* the fast path computes in xmm8..xmm15, which vector locals own */
    return (t->c == 2 && t != &tLDV) || (t->c == 1 && t->k != K_PTR && !(t->sz == 8 && t->un)); }
/* loads a floating or integer value into xmm x as type want (float or double) */
static void fx_leaf(V v, int x, Type *want) {
    Type *t = v.ty;
    if (v.lv == 5 || v.lv == 6) { if (v.reg != x) sse(0, 0x28, x, v.reg, 0); }
    else if (t->c == 1) {
        v = ld(v);
        sse(want->k == K_DOUBLE ? 0xF2 : 0xF3, 0x2A, x, RAX, 1);
        return;
    } else if (v.lv == 3 && cpos() == last_lea_end) { clen = last_lea_start; xmem(t, 0x0F10, x, RBP, last_lea_off); }
    else if (v.lv == 1 && last_lab != cpos() && ad_end == cpos()) {
        clen = ad_start; ad_end = -1; ldr_end = -2;
        m_idx = ad_idx; m_sc = ad_sc;
        xmem(t, 0x0F10, x, ad_base, ad_disp);
        m_idx = -1;
        if (ad_post) i_alu_ri(A_ADD, ad_base, ad_post);
    } else if (v.lv == 1 && last_lab != cpos() && ldr_end == cpos()) { clen = ldr_pos; ldr_end = -2; xmem(t, 0x0F10, x, ldr_reg, 0); }
    else if (v.lv == 1) xmem(t, 0x0F10, x, RAX, 0);
    else { v = ld(v); to_x(x, RAX, t->k == K_DOUBLE); }
    if (t->k != want->k) sse(t->k == K_FLOAT ? 0xF3 : 0xF2, 0x5A, x, x, 0);       /* cvtss2sd / cvtsd2ss */
}

static void san_ok(int cc, int kind) {        /* continue when condition cc holds, otherwise report the undefined behaviour and stop */
    int ok = nl();
    i_jcc(cc, ok);
    i_mov_ri(RDI, kind);
    i_mov_ri(RSI, cur_line());
    i_call_sym(lab_f(intern_s("__ub_fail")));
    lab(ok);
}
static void san_overflow(Type *ct) {          /* right after a signed + - * */
    if (ct->sz == 4) { i_mov_rr(RDX, RAX); i_ext(32, 0, RDX); i_alu(A_CMP, RDX, RAX); san_ok(CC_E, UB_OVERFLOW); }
    else san_ok(CC_NO, UB_OVERFLOW);
}
static void san_nonnull(int reg) {
    if (!lpcc_san) return;
    rexop(1, reg, reg, 0); B(0x85); B(0xC0 | ((reg & 7) << 3) | (reg & 7));      /* test reg, reg */
    san_ok(CC_NE, UB_NULL);
}

static int alloc(int size, int al) {
    frame = align_up(frame + size, al);
    return -frame;
}

static void snapshot_restore(int c, int fl, int fs) {
    clen = c;
    /* the discarded code left peephole records behind; a later position may coincide with their end */
    ad_end = -1; ldr_end = -2; last_lea_end = -1; lit_end = -1; sop_end = -1; set_end = -1; movi_end = -1; zext_end = -1; sld_end = -1;
    fixl.n = fl;
    fixs.n = fs;
}

/* ---------------------------------------------------------------- expressions */
static V expr(void);
static V assign(void);
static V cx_assign(V l, int op);
static V ternary(void);
static V binary(int minp);
static V cast_expr(void);
static V unary(void);
static V postfix(V *v0);
static V primary(void);
static V call(V fv);
static int init_count(const Type *ty);
static void init_local(Type *ty, int off);

static Type *expr_type_unary(void) {
    int c = clen, fl = fixl.n, fs = fixs.n;
    V v = unary();
    snapshot_restore(c, fl, fs);
    return v.ty;
}

static V expr(void) {
    V v = assign();
    while (is_p(P1(','))) {
        tp++;
        ld(v);
        v = assign();
    }
    return v;
}

static Type *ir_typeof(void);
static Type *typeof_expr_type(void) {
    if (ir_err_jb) return ir_typeof();
    int c = clen, fl = fixl.n, fs = fixs.n;
    V v = expr();
    snapshot_restore(c, fl, fs);
    return v.ty;
}

static int base_op(int p) {          /* "+=" -> '+', "<<=" -> "<<" */
    if (p > 0xffff) return p & 0xffff;
    return p & 255;
}
static int is_assign_op(int p) {
    switch (p) {
    case P1('='): case P2('+', '='): case P2('-', '='): case P2('*', '='): case P2('/', '='): case P2('%', '='): case P2('&', '='): case P2('|', '='): case P2('^', '='):
    case P3('<', '<', '='): case P3('>', '>', '='):
        return 1;
    }
    return 0;
}
static int discard_at = -1, stmt_tok = -1;
static V binop_regs(int op, V a, V b);
static int need_fix(Type *ft, Type *ct);
static void i_cmp_cc(int cc);
static int xr;
static int is_end_tok(int p);
static int rhs_clean(void);
static int simple_operand(int prec, V *out);

static int chain_ok(int from, int to) {      /* tokens [from, to) are  name(.name | ->name | [expr])*  : an lvalue that is a whole statement's target */
    if (from < 0 || from >= to) return 0;
    int bd = 0;
    for (int k = from; k < to; k++) {
        Tok *x = &toks[k];
        if (x->k == T_P && x->u.p == P1('[')) bd++;
        else if (x->k == T_P && x->u.p == P1(']')) bd--;
        else if (bd == 0 && !((x->k == T_ID && !x->u.id->kw) || (x->k == T_P && (x->u.p == P1('.') || x->u.p == P2('-', '>'))))) return 0;
    }
    return bd == 0;
}
static int fx_basic(int op) { int b = base_op(op); return b == P1('+') || b == P1('-') || b == P1('*') || b == P1('/'); }
static void fx_op(Type *t, int op, int x, int y) { sse(t->k == K_DOUBLE ? 0xF2 : 0xF3, op == P1('+') ? 0x58 : op == P1('-') ? 0x5C : op == P1('*') ? 0x59 : 0x5E, x, y, 0); }
static V assign(void) {
    V l = ternary();
    Tok *t = &toks[tp];
    if (t->k == T_P && is_assign_op(t->u.p)) {
        tp++;
        if (!l.lv) err("the left side of an assignment must be an lvalue");
        int op = t->u.p;
        if (l.ty->k == K_ARR || l.ty->k == K_FUNC) err("cannot assign to an array or function");
        if (l.ty->cx) return cx_assign(l, op);
        if (l.ty->isld) {
            i_push(RAX);
            V r0 = assign();
            if (op == P1('=') && r0.ty->isld && r0.lv) {       /* a copy keeps all 80 bits */
                B(0xDB); B(0x28);
                i_pop(RDX);
                B(0xDB); B(0x3A);
                i_mov_rr(RAX, RDX);
                return mkv(l.ty, 1);
            }
            V r = ld(r0);
            conv(r.ty, &tDOUBLE);
            if (op != P1('=')) {
                i_mov_rr(RCX, RAX);
                i_ld(RAX, RSP, 0, LD_Q);
                ld_load_rax();
                V res = binop_regs(base_op(op), mkv(&tLDV, 0), mkv(&tDOUBLE, 0));
                conv(res.ty, &tDOUBLE);
            }
            i_pop(RDX);
            ld_store_rdx();
            i_mov_rr(RAX, RDX);
            return mkv(l.ty, 1);
        }
        if (l.lv == 8) {
            V r = assign();
            if (op != P1('=')) err("only plain assignment to a vector variable");
            vec_into(r, l.reg);
            return l;
        }
        if (l.lv == 6) {
            int R = l.reg, dbl = l.ty->k == K_DOUBLE;
            int stmt_lhs = tp - 2 == stmt_tok;
            V r0 = assign();
            if (fx_ok(r0.ty) && (op == P1('=') || fx_basic(op))) {
                if (op == P1('=')) fx_leaf(r0, R, l.ty);
                else {
                    int y = XB + xdepth;
                    if ((r0.lv == 5 || r0.lv == 6) && r0.ty->k == l.ty->k) y = r0.reg; else fx_leaf(r0, y, l.ty);
                    fx_op(l.ty, base_op(op), R, y);
                }
                if (!(stmt_lhs && (is_p(P1(';')) || tp == discard_at))) from_x(RAX, R, dbl);
                return mkv(l.ty, 0);
            }
            V r = ld(r0);
            if (op == P1('=')) { conv(r.ty, l.ty); to_x(R, RAX, dbl); return mkv(l.ty, 0); }
            i_mov_rr(RCX, RAX);
            from_x(RAX, R, dbl);
            V res = binop_regs(base_op(op), mkv(l.ty, 0), r);
            conv(res.ty, l.ty);
            to_x(R, RAX, dbl);
            return mkv(l.ty, 0);
        }
        if (l.lv == 4) {
            int reg = l.reg;
            if (op == P1('=')) {
                int was_stmt = tp - 2 == stmt_tok;
                V r = ld(assign());
                conv(r.ty, l.ty);
                int unused = was_stmt && (is_p(P1(';')) || tp == discard_at) && last_lab != cpos();
                if (unused && l.ty->c == 1 && movi_end == cpos() && movi_reg == RAX) { clen -= 5; i_mov_ri(reg, movi_val); }                 /* mov reg32, imm */
                else if (unused && l.ty->sz == 4 && l.ty->un && zext_end == cpos()) { clen -= 2; if (reg >= 8) B(0x41); B(0x89); B(0xC0 | (reg & 7)); }   /* mov reg32, eax */
                else i_mov_rr(reg, RAX);
                return mkv(l.ty, 0);
            }
            int bop = base_op(op);
            if ((bop == P1('+') || bop == P1('-') || bop == P1('&') || bop == P1('|') || bop == P1('^'))
                && l.ty->c == 1 && l.ty->k != K_PTR && (l.ty->sz == 4 || l.ty->sz == 8)) {
                V sb2;
                int imm_ok = 0, was_stmt = tp - 2 == stmt_tok;
                if (toks[tp].k == T_NUM && toks[tp + 1].k == T_P && is_end_tok(toks[tp + 1].u.p) && toks[tp + 1].u.p != P1('?') && toks[tp].u.v >= 0 && toks[tp].u.v <= 0x7fffffff) imm_ok = 1;
                if (imm_ok) {
                    i64 iv = toks[tp].u.v; tp++;
                    i_alu_ri(bop == P1('+') ? A_ADD : bop == P1('-') ? A_SUB : bop == P1('&') ? A_AND : bop == P1('|') ? A_OR : A_XOR, reg, iv);
                    if (l.ty->sz == 4) i_ext(32, l.ty->un, reg);
                    if (!(was_stmt && (is_p(P1(';')) || tp == discard_at))) i_mov_rr(RAX, reg);
                    return mkv(l.ty, 0);
                }
                (void)sb2;
                V r2 = ld(assign());
                if (r2.ty->c == 1 && r2.ty->k != K_PTR) {
                    int srcr = RAX;
                    if (ldr_end == cpos() && last_lab != cpos() && ldr_reg != reg && r2.ty->sz == l.ty->sz) { clen = ldr_pos; ldr_end = -2; srcr = ldr_reg; }
                    i_alu(bop == P1('+') ? A_ADD : bop == P1('-') ? A_SUB : bop == P1('&') ? A_AND : bop == P1('|') ? A_OR : A_XOR, reg, srcr);
                    if (l.ty->sz == 4) i_ext(32, l.ty->un, reg);
                    if (!(was_stmt && (is_p(P1(';')) || tp == discard_at))) i_mov_rr(RAX, reg);
                    return mkv(l.ty, 0);
                }
                i_mov_rr(RCX, RAX);
                i_mov_rr(RAX, reg);
                V res = binop_regs(bop, mkv(l.ty, 0), r2);
                conv(res.ty, l.ty);
                i_mov_rr(reg, RAX);
                return mkv(l.ty, 0);
            }
            i_mov_rr(RAX, reg);
            V r, sb;
            if (simple_operand(0, &sb)) r = sb;
            else if (xr < 3 && rhs_clean()) {
                int xreg = 8 + xr;
                i_mov_rr(xreg, RAX); xr++;
                r = ld(assign());
                xr--;
                i_mov_rr(RCX, RAX); i_mov_rr(RAX, xreg);
            }
            else { i_push(RAX); r = ld(assign()); i_mov_rr(RCX, RAX); i_pop(RAX); }
            V res = binop_regs(base_op(op), mkv(l.ty, 0), r);
            conv(res.ty, l.ty);
            i_mov_rr(reg, RAX);
            return mkv(l.ty, 0);
        }
        if (l.lv == 2) {
            Type *bt = l.ty;
            i_push(RAX);
            if (op != P1('=')) {
                V cur = ld(l);
                i_push(RAX);
                V r2 = ld(assign());
                i_mov_rr(RCX, RAX);
                i_pop(RAX);
                V res2 = binop_regs(base_op(op), cur, r2);
                conv(res2.ty, bt);
            } else {
                V r3 = ld(assign());
                conv(r3.ty, bt);
            }
            i_pop(RDX);
            bf_store(bt);
            return mkv((bt->sz <= 4 && (!bt->un || bt->bw < 32)) ? &tINT : bt, 0);
        }
        if (l.lv == 3 && cpos() == last_lea_end && l.ty->k != K_STRUCT && l.ty->k != K_ARR) {
            int off = last_lea_off;       /* a plain local: address it from rbp directly */
            clen = last_lea_start;
            int sz = l.ty->sz == 1 ? 1 : l.ty->sz == 2 ? 2 : l.ty->sz == 4 ? 4 : 8;
            int stmt_lhs = l.ty->c == 2 && chain_ok(stmt_tok, tp - 1);
            V r0 = assign();
            if (!lpcc_san && l.ty->c == 2 && fx_ok(r0.ty) && (op == P1('=') ? r0.lv == 5 : fx_basic(op))) {
                int xr_ = XB + xdepth, xres = xr_;
                fx_leaf(r0, xr_, l.ty);
                if (op != P1('=')) { xres = xr_ + 1; xmem(l.ty, 0x0F10, xres, RBP, off); fx_op(l.ty, base_op(op), xres, xr_); }
                xmem(l.ty, 0x0F11, xres, RBP, off);
                if (!(stmt_lhs && (is_p(P1(';')) || tp == discard_at))) from_x(RAX, xres, l.ty->k == K_DOUBLE);
                return mkv(l.ty, 0);
            }
            if (op == P1('=')) {
                V r = ld(r0);
                conv(r.ty, l.ty);
            } else {
                V r = ld(r0);
                i_mov_rr(RCX, RAX);
                load_ty(l.ty, RAX, RBP, off);
                V res = binop_regs(base_op(op), mkv(l.ty, 0), r);
                conv(res.ty, l.ty);
            }
            i_st(RBP, off, RAX, sz);
            return mkv(l.ty, 0);
        }
        if (l.lv == 1 && !lpcc_san && last_lab != cpos() && l.ty->k != K_STRUCT && l.ty->k != K_ARR && l.ty->k != K_FUNC
            && ((ad_end == cpos() && !ad_post && (ad_base == RBX || ad_base >= 12) && (ad_idx < 0 || ad_idx == RBX || ad_idx >= 12))
                || (ldr_end == cpos() && (ldr_reg == RBX || ldr_reg >= 12)))) {
            /* the address is [reg + reg*s + disp] of registers that stay put: no need to save it, store straight to it */
            int base, idx = -1, sc = 1;
            i64 disp = 0;
            int stmt_lhs_b = l.ty->c == 2 && chain_ok(stmt_tok, tp - 1);
            if (ad_end == cpos()) { base = ad_base; idx = ad_idx; sc = ad_sc; disp = ad_disp; clen = ad_start; ldr_end = -2; }
            else { base = ldr_reg; clen = ldr_pos; }
            int sz = l.ty->sz == 1 ? 1 : l.ty->sz == 2 ? 2 : l.ty->sz == 4 ? 4 : 8;
            ad_end = -1; ldr_end = -2;
            if (op == P1('=')) {
                int unused = tp - 1 > stmt_tok && chain_ok(stmt_tok, tp - 1);
                if (unused && l.ty->c == 1 && toks[tp].k == T_NUM && toks[tp].u.v >= 0 && toks[tp].u.v <= 0x7fffffff && toks[tp + 1].k == T_P && is_end_tok(toks[tp + 1].u.p) && toks[tp + 1].u.p != P1('?')) {
                    i64 iv = toks[tp++].u.v;
                    m_idx = idx; m_sc = sc;
                    if (sz == 2) B(0x66);
                    rm_mem(sz == 8, sz == 1 ? 0xC6 : 0xC7, 0, base, disp);
                    m_idx = -1;
                    if (sz == 1) B((int)(iv & 255)); else if (sz == 2) { B((int)(iv & 255)); B((int)((iv >> 8) & 255)); } else B4(iv);
                    return mkv(l.ty, 0);
                }
                V r0 = assign();
                if (l.ty->c == 2 && r0.lv == 5 && fx_ok(r0.ty)) {
                    fx_leaf(r0, XB + xdepth, l.ty);
                    m_idx = idx; m_sc = sc;
                    xmem(l.ty, 0x0F11, XB + xdepth, base, disp);
                    m_idx = -1;
                    if (!(unused && (is_p(P1(';')) || tp == discard_at))) from_x(RAX, XB + xdepth, l.ty->k == K_DOUBLE);
                    return mkv(l.ty, 0);
                }
                V r = ld(r0);
                conv(r.ty, l.ty);
                m_idx = idx; m_sc = sc;
                i_st(base, disp, RAX, sz);
                m_idx = -1;
                return mkv(l.ty, 0);
            }
            V r0 = assign();
            if (l.ty->c == 2 && fx_ok(r0.ty) && fx_basic(op)) {
                int xr_ = XB + xdepth, xc = xr_ + 1;
                fx_leaf(r0, xr_, l.ty);
                m_idx = idx; m_sc = sc;
                xmem(l.ty, 0x0F10, xc, base, disp);
                m_idx = -1;
                fx_op(l.ty, base_op(op), xc, xr_);
                m_idx = idx; m_sc = sc;
                xmem(l.ty, 0x0F11, xc, base, disp);
                m_idx = -1;
                if (!(stmt_lhs_b && (is_p(P1(';')) || tp == discard_at))) from_x(RAX, xc, l.ty->k == K_DOUBLE);
                return mkv(l.ty, 0);
            }
            V r = ld(r0);
            i_mov_rr(RCX, RAX);
            m_idx = idx; m_sc = sc;
            load_ty(l.ty, RAX, base, disp);
            m_idx = -1;
            V res = binop_regs(base_op(op), mkv(l.ty, 0), r);
            conv(res.ty, l.ty);
            m_idx = idx; m_sc = sc;
            i_st(base, disp, RAX, sz);
            m_idx = -1;
            return mkv(l.ty, 0);
        }
        if (op == P1('=')) {
            i_push(RAX);
            V r0 = assign();
            if (!lpcc_san && l.ty->c == 2 && r0.lv == 5 && fx_ok(r0.ty)) {
                fx_leaf(r0, XB + xdepth, l.ty);
                i_pop(RDX);
                xmem(l.ty, 0x0F11, XB + xdepth, RDX, 0);
                from_x(RAX, XB + xdepth, l.ty->k == K_DOUBLE);
                return mkv(l.ty, 0);
            }
            if ((r0.lv == 8 || r0.lv == 9) && is_vec(l.ty)) {      /* register to memory, without a copy in between */
                i_pop(RAX);
                vmem(0x7F, r0.lv == 8 ? r0.reg : 1, RAX, 0);
                return mkv(l.ty, 1);
            }
            V r = ld(r0);
            if (l.ty->k == K_STRUCT) {
                i_mov_rr(RSI, RAX);
                i_pop(RDI);
                i_mov_rr(RDX, RDI);
                i_copy(l.ty->sz);
                i_mov_rr(RAX, RDX);
                return mkv(l.ty, 1);
            }
            conv(r.ty, l.ty);
            i_pop(RDX);
            san_nonnull(RDX);
            store_ty(l.ty, RDX);
            return mkv(l.ty, 0);
        }
        if (!lpcc_san && l.ty->c == 2 && fx_basic(op)) {
            i_push(RAX);
            V r0 = assign();
            if (fx_ok(r0.ty)) {
                int xr_ = XB + xdepth, xc = xr_ + 1;
                fx_leaf(r0, xr_, l.ty);
                i_pop(RDX);
                xmem(l.ty, 0x0F10, xc, RDX, 0);
                fx_op(l.ty, base_op(op), xc, xr_);
                xmem(l.ty, 0x0F11, xc, RDX, 0);
                from_x(RAX, xc, l.ty->k == K_DOUBLE);
                return mkv(l.ty, 0);
            }
            V r = ld(r0);
            i_mov_rr(RCX, RAX);
            i_pop(RDX);
            load_ty(l.ty, RAX, RDX, 0);
            i_push(RDX);
            V res = binop_regs(base_op(op), mkv(l.ty, 0), r);
            conv(res.ty, l.ty);
            i_pop(RDX);
            store_ty(l.ty, RDX);
            return mkv(l.ty, 0);
        }
        i_push(RAX);
        load_ty(l.ty, RAX, RAX, 0);
        i_push(RAX);
        V r = ld(assign());
        i_mov_rr(RCX, RAX);
        i_pop(RAX);
        V res = binop_regs(base_op(op), mkv(l.ty, 0), r);
        conv(res.ty, l.ty);
        i_pop(RDX);
        san_nonnull(RDX);
        store_ty(l.ty, RDX);
        return mkv(l.ty, 0);
    }
    return l;
}

static int amp_label(int t) {               /* is the && at t the address of a label (nothing it could join stands before it)? */
    const Tok *k = &toks[t - 1];
    if (k->k == T_P && k->u.p == P1(')')) {             /* after a cast it is a label too */
        int d = 0, q = t - 1;
        for (; q > 0; q--) if (toks[q].k == T_P) { if (toks[q].u.p == P1(')')) d++; else if (toks[q].u.p == P1('(') && --d == 0) break; }
        return type_start_at(q + 1) && toks[t + 1].k == T_ID && !(q > 0 && toks[q - 1].k == T_ID && toks[q - 1].u.id->kw == KW_SIZEOF);
    }
    return k->k == T_P ? k->u.p != P1(')') && k->u.p != P1(']') && k->u.p != P1('}') && k->u.p != P2('+', '+') && k->u.p != P2('-', '-') : k->k == T_ID && k->u.id->kw == KW_RETURN;
}
/* a condition: jump to lf when it is false, fall through when true. A plain && chain or || chain jumps directly instead of making a 0/1 value. */
static void cond_jf(int lf) {
    int pd = 0, nand = 0, nor = 0, other = 0;
    for (int k = tp; toks[k].k != T_EOF; k++) {
        Tok *t = &toks[k];
        if (t->k != T_P) continue;
        int p = t->u.p;
        if (p == P1('(') || p == P1('[') || p == P1('{')) pd++;
        else if (p == P1(')') || p == P1(']') || p == P1('}')) { if (pd == 0) break; pd--; }
        else if (pd == 0) {
            if (p == P1(';')) break;
            if (p == P2('&', '&')) nand += amp_label(k) ? 0 : 1;
            else if (p == P2('|', '|')) nor++;
            else if (p == P1(',') || p == P1('?') || is_assign_op(p)) other++;
        }
    }
    if (other || (nand && nor) || (!nand && !nor)) { ld(expr()); i_jz(lf); return; }
    if (nand) {
        for (int i = 0; i <= nand; i++) {
            ld(binary(3));
            i_jz(lf);
            if (i < nand) tp++;                     /* && */
        }
    } else {
        int lt = nl();
        for (int i = 0; i <= nor; i++) {
            ld(binary(2));
            if (i < nor) { i_jnz(lt); tp++; } else i_jz(lf);
        }
        lab(lt);
    }
}
/* the same for a loop test at the bottom: jump to lt when true, fall through when false */
static void cond_jt(int lt) {
    int pd = 0, nand = 0, nor = 0, other = 0;
    for (int k = tp; toks[k].k != T_EOF; k++) {
        Tok *t = &toks[k];
        if (t->k != T_P) continue;
        int p = t->u.p;
        if (p == P1('(') || p == P1('[') || p == P1('{')) pd++;
        else if (p == P1(')') || p == P1(']') || p == P1('}')) { if (pd == 0) break; pd--; }
        else if (pd == 0) {
            if (p == P1(';')) break;
            if (p == P2('&', '&')) nand += amp_label(k) ? 0 : 1;
            else if (p == P2('|', '|')) nor++;
            else if (p == P1(',') || p == P1('?') || is_assign_op(p)) other++;
        }
    }
    if (other || (nand && nor) || (!nand && !nor)) { ld(expr()); i_jnz(lt); return; }
    if (nand) {
        int lf = nl();
        for (int i = 0; i <= nand; i++) {
            ld(binary(3));
            if (i < nand) { i_jz(lf); tp++; } else i_jnz(lt);
        }
        lab(lf);
    } else {
        for (int i = 0; i <= nor; i++) {
            ld(binary(2));
            i_jnz(lt);
            if (i < nor) tp++;
        }
    }
}
static V ternary(void) {
    V c = binary(1);
    if (is_p(P1('?'))) {
        tp++;
        ld(c);
        int le = nl(), lend = nl();
        i_jz(le);
        V a = ld(expr());
        int lca = nl();
        i_jmp(lca);
        expect(P1(':'));
        lab(le);
        V b = ld(ternary());
        Type *rt;
        if (a.ty->c == 2 || b.ty->c == 2) rt = (a.ty == &tLDV || b.ty == &tLDV) ? &tLDV : (a.ty->k == K_DOUBLE || b.ty->k == K_DOUBLE) ? &tDOUBLE : &tFLOAT;
        else if (a.ty->c == 1 && b.ty->c == 1) rt = arith(a.ty, b.ty);
        else rt = a.ty->k == K_PTR ? a.ty : b.ty;
        conv(b.ty, rt);
        i_jmp(lend);
        lab(lca);
        conv(a.ty, rt);
        lab(lend);
        return mkv(rt, 0);
    }
    return c;
}

static int prec_of(const Tok *t) {
    if (t->k != T_P) return 0;
    switch (t->u.p) {
    case P2('|', '|'): return 1;
    case P2('&', '&'): return 2;
    case P1('|'): return 3;
    case P1('^'): return 4;
    case P1('&'): return 5;
    case P2('=', '='): case P2('!', '='): return 6;
    case P1('<'): case P1('>'): case P2('<', '='): case P2('>', '='): return 7;
    case P2('<', '<'): case P2('>', '>'): return 8;
    case P1('+'): case P1('-'): return 9;
    case P1('*'): case P1('/'): case P1('%'): return 10;
    }
    return 0;
}
static int is_end_tok(int p) {
    return p == P1(')') || p == P1(';') || p == P1(',') || p == P1(']') || p == P1('}') || p == P1(':') || p == P1('?');
}

static void fix_operands(Type *a, Type *b, Type *ct);

/* the right operand of a binary operator when it is a constant or a plain local variable and nothing binds tighter after it: it goes straight into rcx */
/* ( constant expression ) or - number: the index after it, or 0 */
static int const_group(void) {
    Tok *t = &toks[tp];
    if (t->k != T_P) return 0;
    if (t->u.p == P1('-')) return toks[tp + 1].k == T_NUM && !toks[tp + 1].lg && !toks[tp + 1].un ? tp + 2 : 0;
    if (t->u.p != P1('(')) return 0;
    int pd = 0;
    for (int k = tp; toks[k].k != T_EOF; k++) {
        Tok *x = &toks[k];
        if (x->k == T_NUM) { if (x->lg || x->un) return 0; continue; }         /* only int: the constant evaluator does not keep the type */
        if (x->k == T_ID) { if (x->u.id->sym && x->u.id->sym->kind == SK_CONST) continue; return 0; }
        if (x->k != T_P) return 0;
        switch (x->u.p) {
        case P1('('): pd++; break;
        case P1(')'): if (--pd == 0) return k + 1; break;
        case P1('+'): case P1('-'): case P1('*'): case P1('/'): case P1('%'): case P1('&'): case P1('|'): case P1('^'): case P1('~'): case P2('<', '<'): case P2('>', '>'): break;
        default: return 0;
        }
    }
    return 0;
}
static int simple_operand(int prec, V *out) {
    int ge = const_group();
    if (ge) {
        Tok *n2 = &toks[ge];
        if (n2->k != T_P) return 0;
        if (!is_end_tok(n2->u.p) || (prec == 0 && n2->u.p == P1('?'))) { int np = prec_of(n2); if (!np || np > prec) return 0; }
        Tok sv = toks[ge];
        toks[ge].k = T_EOF;                 /* the constant expression stops at the group's end */
        i64 v = (int)cx_num(const_expr());
        toks[ge] = sv;
        if (tp != ge) return 0;
        sop_lit = 0;
        sop_start = clen; sop_pos = clen;
        i_mov_ri(RCX, v);
        sop_end = clen; sop_kind = (v >= 0 && v <= 0x7fffffff) ? 1 : 0; sop_imm = v;
        sop_lit = 1; sop_val = v;
        *out = mkv(&tINT, 0);
        return 1;
    }
    Tok *t = &toks[tp], *nx = &toks[tp + 1];
    if (nx->k != T_P) return 0;
    if (!is_end_tok(nx->u.p) || (prec == 0 && nx->u.p == P1('?'))) {      /* `x op= v ? a : b`: the operand is the whole conditional */
        int np = prec_of(nx);
        if (!np || np > prec) return 0;
    }
    sop_lit = 0;
    if (t->k == T_NUM) {
        tp++;
        sop_start = clen;
        sop_pos = clen;
        i_mov_ri(RCX, t->u.v);
        sop_end = clen; sop_kind = (t->u.v >= 0 && t->u.v <= 0x7fffffff) ? 1 : 0; sop_imm = t->u.v;
        sop_lit = 1;
        sop_val = t->u.v;
        *out = mkv(t->lg ? (t->un ? &tULONG : &tLONG) : (t->un ? &tUINT : &tINT), 0);
        return 1;
    }
    if (t->k == T_ID) {
        Sym *sy = t->u.id->sym;
        if (sy && sy->kind == SK_REG) {
            tp++;
            sop_pos = clen;
            i_mov_rr(RCX, sy->reg);
            sop_end = clen; sop_kind = 2; sop_r = sy->reg;
            *out = mkv(sy->ty, 0);
            return 1;
        }
        if (sy && sy->kind == SK_LOCAL && sy->ty->k != K_ARR && sy->ty->k != K_STRUCT && sy->ty->k != K_FUNC) {
            tp++;
            sop_pos = clen;
            load_ty(sy->ty, RCX, RBP, sy->off);
            sop_end = clen; sop_kind = 3; sop_ty = sy->ty; sop_off = sy->off;
            *out = mkv(sy->ty, 0);
            return 1;
        }
    }
    return 0;
}

/* the operand about to be parsed has no call, assignment or ++/--: r8-r10 survive it */
static int rhs_clean(void) {
    int d = 0, pd = 0;
    for (int i = tp; i < tp + 48; i++) {
        Tok *t = &toks[i];
        if (t->k == T_EOF) return 0;
        if (t->k != T_P) continue;
        int p = t->u.p;
        if (p == P1('(')) {            /* a call has an operand or a ) in front of the parenthesis; a cast or a grouping does not */
            if (i > tp && ((toks[i - 1].k == T_ID && !toks[i - 1].u.id->kw) || (toks[i - 1].k == T_P && (toks[i - 1].u.p == P1(')') || toks[i - 1].u.p == P1(']'))))) return 0;
            pd++;
            continue;
        }
        if (p == P2('+', '+') || p == P2('-', '-')) {       /* ++/-- of a register variable touches nothing else */
            Tok *o = i > tp && toks[i - 1].k == T_ID ? &toks[i - 1] : toks[i + 1].k == T_ID ? &toks[i + 1] : 0;
            if (o && o->u.id->sym && o->u.id->sym->kind == SK_REG && !(o == &toks[i - 1] && i - 1 > tp && toks[i - 2].k == T_P && (toks[i - 2].u.p == P1('.') || toks[i - 2].u.p == P2('-', '>')))) continue;
            return 0;
        }
        if (is_assign_op(p)) return 0;
        if (p == P1('[')) d++;
        else if (p == P1(']')) { if (d == 0) return 1; d--; }
        else if (p == P1(')') && pd > 0) pd--;
        else if (p == P1(')') || p == P1('}') || p == P1(';') || p == P1(',')) { if (d == 0 && pd == 0) return 1; }
    }
    return 0;
}

/* ---------------------------------------------------------------- complex numbers
   A complex value is an address (V.lv 1) of its two parts. Arithmetic runs on a pair of doubles in frame slots, one part at a time through the ordinary double
   operators (no calls: r8-r10 and the xmm temporaries of the expressions around it stay intact). */
static void cx_part(int op, int sa, int sb, int sd) {
    i_ld(RAX, RBP, sa, LD_Q); i_ld(RCX, RBP, sb, LD_Q);
    binop_regs(op, mkv(&tDOUBLE, 0), mkv(&tDOUBLE, 0));
    i_st(RBP, sd, RAX, 8);
}
/* the value v (an address for a complex, else a scalar), in rax, becomes the double pair at frame offset dst */
static void cx_to_pair(V v, int dst) {
    if (v.ty->cx) {
        i_mov_rr(R11, RAX);
        for (int q = 0; q < 2; q++) {
            if (v.ty->cx == 2) i_ld(RAX, R11, 8 * q, LD_Q);
            else { i_ld(RAX, R11, 4 * q, LD_D); conv(&tFLOAT, &tDOUBLE); }
            i_st(RBP, dst + 8 * q, RAX, 8);
        }
    } else {
        if (v.ty->c != 1 && v.ty->c != 2) err("invalid operand of a complex operator");
        conv(v.ty, &tDOUBLE);
        i_st(RBP, dst, RAX, 8);
        i_mov_ri(RAX, 0);
        i_st(RBP, dst + 8, RAX, 8);
    }
}
static V cx_from_pair(int src, Type *rt) {
    if (rt->cx == 2) { i_lea(RAX, RBP, src); return mkv(rt, 1); }
    int out = alloc(8, 8);
    for (int q = 0; q < 2; q++) {
        i_ld(RAX, RBP, src + 8 * q, LD_Q);
        conv(&tDOUBLE, &tFLOAT);
        i_st(RBP, out + 4 * q, RAX, 4);
    }
    i_lea(RAX, RBP, out);
    return mkv(rt, 1);
}
static int cx_isdbl(Type *t) { return t->cx == 2 || t->k == K_DOUBLE; }
/* left in rax, right in rcx */
static V cx_binop(int op, V a, V b) {
    int sa = alloc(8, 8), sb = alloc(8, 8), A = alloc(16, 8), B_ = alloc(16, 8), R = alloc(16, 8), T = alloc(16, 8), D = alloc(8, 8);
    i_st(RBP, sa, RAX, 8); i_st(RBP, sb, RCX, 8);
    i_ld(RAX, RBP, sa, LD_Q); cx_to_pair(a, A);
    i_ld(RAX, RBP, sb, LD_Q); cx_to_pair(b, B_);
    Type *rt = cx_type(cx_isdbl(a.ty) || cx_isdbl(b.ty));
    if (op == P2('=', '=') || op == P2('!', '=')) {
        cx_part(P2('=', '='), A, B_, R);
        cx_part(P2('=', '='), A + 8, B_ + 8, R + 8);
        i_ld(RAX, RBP, R, LD_Q); i_ld(RCX, RBP, R + 8, LD_Q);
        i_alu(A_AND, RAX, RCX);
        if (op == P2('!', '=')) i_alu_ri(A_XOR, RAX, 1);
        return mkv(&tINT, 0);
    }
    if (op == P1('+') || op == P1('-')) { cx_part(op, A, B_, R); cx_part(op, A + 8, B_ + 8, R + 8); }
    else if (op == P1('*')) {
        cx_part(P1('*'), A, B_, T); cx_part(P1('*'), A + 8, B_ + 8, T + 8); cx_part(P1('-'), T, T + 8, R);
        cx_part(P1('*'), A, B_ + 8, T); cx_part(P1('*'), A + 8, B_, T + 8); cx_part(P1('+'), T, T + 8, R + 8);
    } else if (op == P1('/')) {            /* (a+bi)/(c+di) = ((ac+bd) + (bc-ad)i) / (c*c+d*d) */
        cx_part(P1('*'), B_, B_, T); cx_part(P1('*'), B_ + 8, B_ + 8, T + 8); cx_part(P1('+'), T, T + 8, D);
        cx_part(P1('*'), A, B_, T); cx_part(P1('*'), A + 8, B_ + 8, T + 8); cx_part(P1('+'), T, T + 8, T); cx_part(P1('/'), T, D, R);
        cx_part(P1('*'), A + 8, B_, T); cx_part(P1('*'), A, B_ + 8, T + 8); cx_part(P1('-'), T, T + 8, T); cx_part(P1('/'), T, D, R + 8);
    } else err("invalid operands to a complex operator");
    return cx_from_pair(R, rt);
}
static V cx_assign(V l, int op) {
    Type *lt = l.ty;
    int sl = alloc(8, 8), P = alloc(16, 8);
    i_st(RBP, sl, RAX, 8);
    V r = ld(assign());
    if (op == P1('=')) cx_to_pair(r, P);
    else {
        i_mov_rr(RCX, RAX);
        i_ld(RAX, RBP, sl, LD_Q);
        V res = cx_binop(base_op(op), mkv(lt, 1), r);
        cx_to_pair(res, P);
    }
    for (int q = 0; q < 2; q++) {
        i_ld(RAX, RBP, P + 8 * q, LD_Q);
        if (lt->cx == 1) conv(&tDOUBLE, &tFLOAT);
        i_ld(R11, RBP, sl, LD_Q);
        i_st(R11, (lt->cx == 1 ? 4 : 8) * q, RAX, lt->cx == 1 ? 4 : 8);
    }
    i_ld(RAX, RBP, sl, LD_Q);
    return mkv(lt, 1);
}
/* the value v (in rax) as a value of type to, when either side is complex */
static V cx_convert(V v, Type *to) {
    int P = alloc(16, 8);
    cx_to_pair(v, P);
    if (to->cx) return cx_from_pair(P, to);
    i_ld(RAX, RBP, P, LD_Q);                   /* complex to real: the real part */
    conv(&tDOUBLE, to);
    return mkv(to, 0);
}

static V binary(int minp) {
    V l = cast_expr();
    for (;;) {
        Tok *t = &toks[tp];
        int prec = prec_of(t);
        if (!prec || prec < minp) break;
        int op = t->u.p;
        tp++;
        if (op == P2('&', '&') || op == P2('|', '|')) {
            ld(l);
            int lend = nl(), lshort = nl();
            if (op == P2('&', '&')) i_jz(lshort); else i_jnz(lshort);
            ld(binary(prec + 1));
            i_test_rax();
            i_setcc(CC_NE);
            i_movzx_al();
            i_jmp(lend);
            lab(lshort);
            i_mov_ri(RAX, op == P2('&', '&') ? 0 : 1);
            lab(lend);
            l = mkv(&tINT, 0);
            continue;
        }
        if (!lpcc_san && l.ty->c == 2 && xdepth < 4 && (op == P1('+') || op == P1('-') || op == P1('*') || op == P1('/')) && rhs_clean()) {
            int xl = XB + xdepth;
            Type *lt = l.ty;
            fx_leaf(l, xl, lt);
            xdepth++;
            V r = binary(prec + 1);
            xdepth--;
            if (fx_ok(r.ty)) {
                Type *ct = (lt->k == K_DOUBLE || (r.ty->c == 2 && r.ty->k == K_DOUBLE)) ? &tDOUBLE : &tFLOAT;
                if (ct->k != lt->k) sse(0xF3, 0x5A, xl, xl, 0);                         /* left float -> double */
                int yr = xl + 1;
                if ((r.lv == 5 || r.lv == 6) && r.ty->k == ct->k) yr = r.reg; else fx_leaf(r, yr, ct);
                fx_op(ct, op, xl, yr);
                l = mkv(ct, 5); l.reg = xl;
                continue;
            }
            V rv = ld(r);
            i_mov_rr(RCX, RAX);
            from_x(RAX, xl, lt->k == K_DOUBLE);
            l = binop_regs(op, mkv(lt, 0), rv);
            continue;
        }
        V a = ld(l);
        int lhs_lit = cpos() == lit_end && a.ty->c == 1;
        int l_start = lit_start;
        i64 l_val = lit_val;
        V sb;
        if (simple_operand(prec, &sb)) {
            if (sop_lit && sb.ty->c == 1 && a.ty->c == 1) {
                if (lhs_lit) {
                    i64 fv; Type *ft;
                    if (fold(op, l_val, a.ty, sop_val, sb.ty, &fv, &ft)) {
                        clen = l_start;
                        sop_end = -1;          /* the record of the discarded operand must not match a later position */
                        emit_lit(fv, ft);
                        l = mkv(ft, 0);
                        continue;
                    }
                } else if (op == P1('*') || ((op == P1('/') || op == P1('%')) && arith(a.ty, sb.ty)->un)) {
                    int k = 0;
                    while (((i64)1 << k) < sop_val && k < 40) k++;
                    if (sop_val > 1 && ((i64)1 << k) == sop_val && k < 31) {
                        clen = sop_start;
                        sop_end = -1;
                        Type *sct = arith(a.ty, sb.ty);
                        fix_operands(a.ty, sb.ty, sct);
                        if (op == P1('*')) { i_shift_imm(S_SHL, RAX, k); norm(sct); }
                        else if (op == P1('/')) i_shift_imm(S_SHR, RAX, k);
                        else i_alu_ri(A_AND, RAX, sop_val - 1);
                        l = mkv(sct, 0);
                        continue;
                    }
                }
            }
            l = binop_regs(op, a, sb);
            continue;
        }
        int xreg = xr < 3 && rhs_clean() ? 8 + xr : -1;
        if (xreg >= 0) {
            i_mov_rr(xreg, RAX);
            xr++;
            V b = ld(binary(prec + 1));
            xr--;
            if (!lpcc_san && a.ty->c == 1 && b.ty->c == 1 && a.ty->k != K_PTR && b.ty->k != K_PTR
                && (op == P1('+') || op == P1('-') || op == P1('*') || op == P1('&') || op == P1('|') || op == P1('^')
                    || op == P2('=', '=') || op == P2('!', '=') || op == P1('<') || op == P1('>') || op == P2('<', '=') || op == P2('>', '='))) {
                /* left in xreg, right in rax: operate without shuffling them into rax/rcx */
                Type *ct = arith(a.ty, b.ty);
                if (ct->sz == 4) {
                    if (need_fix(b.ty, ct)) i_ext(32, ct->un, RAX);
                    if (need_fix(a.ty, ct)) i_ext(32, ct->un, xreg);
                }
                if (op == P1('+')) rr(1, 0x01, xreg, RAX);
                else if (op == P1('*')) i_imul(RAX, xreg);
                else if (op == P1('&')) rr(1, 0x21, xreg, RAX);
                else if (op == P1('|')) rr(1, 0x09, xreg, RAX);
                else if (op == P1('^')) rr(1, 0x31, xreg, RAX);
                else if (op == P1('-')) { rr(1, 0x29, RAX, xreg); i_mov_rr(RAX, xreg); }
                else {
                    rr(1, 0x39, RAX, xreg);                 /* cmp xreg, rax */
                    int un = ct->un, cc;
                    switch (op) {
                    case P2('=', '='): cc = CC_E; break;
                    case P2('!', '='): cc = CC_NE; break;
                    case P1('<'): cc = un ? CC_B : CC_L; break;
                    case P1('>'): cc = un ? CC_A : CC_G; break;
                    case P2('<', '='): cc = un ? CC_BE : CC_LE; break;
                    default: cc = un ? CC_AE : CC_GE; break;
                    }
                    i_cmp_cc(cc);
                    l = mkv(&tINT, 0);
                    continue;
                }
                if (!(ct->sz == 4 && !ct->un && (op == P1('+') || op == P1('-') || op == P1('*'))) && !(op == P1('&') || op == P1('|') || op == P1('^')))
                    norm(ct);
                l = mkv(ct, 0);
                continue;
            }
            i_mov_rr(RCX, RAX);
            i_mov_rr(RAX, xreg);
            l = binop_regs(op, a, b);
            continue;
        }
        i_push(RAX);
        V b = ld(binary(prec + 1));
        i_mov_rr(RCX, RAX);
        i_pop(RAX);
        l = binop_regs(op, a, b);
    }
    return l;
}

static void i_cmp_cc(int cc) { i_setcc(cc); i_movzx_al(); }

/* left in rax, right in rcx, both rvalues; returns the result descriptor */
static V cx_binop(int op, V a, V b);
static V binop_regs(int op, V a, V b) {
    if (a.ty->cx || b.ty->cx) return cx_binop(op, a, b);
    int pa = a.ty->k == K_PTR, pb = b.ty->k == K_PTR;
    if ((op == P1('+') || op == P1('-')) && (pa || pb)) {
        if (pa && pb) {
            if (op == P1('+')) err("cannot add two pointers");
            i_alu(A_SUB, RAX, RCX);
            int sz = a.ty->b->sz;
            if (sz > 1) { i_cqo(); i_mov_ri(RCX, sz); i_unary(U_IDIV, RCX); }
            return mkv(&tLONG, 0);
        }
        if (pa) {
            int sz = a.ty->b->sz;
            if (sz > 1) i_imul_ri(RCX, RCX, sz);
            i_alu(op == P1('+') ? A_ADD : A_SUB, RAX, RCX);
            return mkv(a.ty, 0);
        }
        int sz = b.ty->b->sz;
        if (sz > 1) i_imul_ri(RAX, RAX, sz);
        i_alu(A_ADD, RAX, RCX);
        return mkv(b.ty, 0);
    }
    if ((a.ty->c == 2 || b.ty->c == 2) && !pa && !pb) {
        if (!(a.ty->c == 2 || a.ty->c == 1) || !(b.ty->c == 2 || b.ty->c == 1)) err("invalid operands to an operator");
        Type *fct = (a.ty->k == K_DOUBLE || b.ty->k == K_DOUBLE) ? &tDOUBLE : &tFLOAT;
        int dbl = fct->k == K_DOUBLE;
        conv(a.ty, fct);
        if (b.ty->k != fct->k) {
            i_mov_rr(RDX, RAX);
            i_mov_rr(RAX, RCX);
            conv(b.ty, fct);
            i_mov_rr(RCX, RAX);
            i_mov_rr(RAX, RDX);
        }
        to_x(0, RAX, dbl);
        to_x(1, RCX, dbl);
        int pre = dbl ? 0x66 : 0;
        if (op == P1('+') || op == P1('-') || op == P1('*') || op == P1('/')) {
            int o = op == P1('+') ? 0x58 : op == P1('-') ? 0x5C : op == P1('*') ? 0x59 : 0x5E;
            sse(dbl ? 0xF2 : 0xF3, o, 0, 1, 0);
            from_x(RAX, 0, dbl);
            return mkv((a.ty == &tLDV || b.ty == &tLDV) ? &tLDV : fct, 0);
        }
        if (op == P2('=', '=') || op == P2('!', '=')) {
            sse(pre, 0x2E, 0, 1, 0); i_setcc(op == P2('=', '=') ? CC_E : CC_NE);
            if (op == P2('=', '=')) { B(0x41); B(0x0F); B(0x9B); B(0xC3); B(0x44); B(0x20); B(0xD8); }       /* setnp r11b; and al, r11b: unordered is not equal */
            else { B(0x41); B(0x0F); B(0x9A); B(0xC3); B(0x44); B(0x08); B(0xD8); }                           /* setp r11b; or al, r11b */
        }
        else if (op == P1('<') || op == P2('<', '=')) { sse(pre, 0x2E, 1, 0, 0); i_setcc(op == P1('<') ? CC_A : CC_AE); }
        else if (op == P1('>') || op == P2('>', '=')) { sse(pre, 0x2E, 0, 1, 0); i_setcc(op == P1('>') ? CC_A : CC_AE); }
        else err("invalid operands to an operator");
        i_movzx_al();
        return mkv(&tINT, 0);
    }
    if (op == P2('=', '=') || op == P2('!', '=') || op == P1('<') || op == P1('>') || op == P2('<', '=') || op == P2('>', '=')) {
        Type *ct;
        if (pa || pb) ct = &tULONG;
        else { ct = arith(a.ty, b.ty); fix_operands(a.ty, b.ty, ct); }
        i_alu(A_CMP, RAX, RCX);
        int un = ct->un, cc;
        switch (op) {
        case P2('=', '='): cc = CC_E; break;
        case P2('!', '='): cc = CC_NE; break;
        case P1('<'): cc = un ? CC_B : CC_L; break;
        case P1('>'): cc = un ? CC_A : CC_G; break;
        case P2('<', '='): cc = un ? CC_BE : CC_LE; break;
        default: cc = un ? CC_AE : CC_GE; break;
        }
        i_cmp_cc(cc);
        return mkv(&tINT, 0);
    }
    if (a.ty->c != 1 || b.ty->c != 1) err("invalid operands to an operator");
    if (op == P2('<', '<') || op == P2('>', '>')) {
        Type *rt = promote(a.ty);
        conv(a.ty, rt);
        if (lpcc_san) { i_alu_ri(A_CMP, RCX, rt->sz * 8); san_ok(CC_B, UB_SHIFT); }
        if (op == P2('<', '<')) i_shift(S_SHL); else i_shift(rt->un ? S_SHR : S_SAR);
        norm(rt);
        return mkv(rt, 0);
    }
    Type *ct = arith(a.ty, b.ty);
    fix_operands(a.ty, b.ty, ct);
    switch (op) {
    case P1('+'): i_alu(A_ADD, RAX, RCX); if (lpcc_san && !ct->un) san_overflow(ct); break;
    case P1('-'): i_alu(A_SUB, RAX, RCX); if (lpcc_san && !ct->un) san_overflow(ct); break;
    case P1('*'): {
        int m32 = ct->sz == 4 && ct->un && !lpcc_san;      /* unsigned 32-bit: the 32-bit imul already zero extends */
        mul32 = m32;
        if (movi_end == cpos() && movi_reg == RCX && last_lab != cpos()) {
            clen -= 5;
            if (ldr_end == cpos() && last_lab != cpos()) { clen = ldr_pos; ldr_end = -2; if (m32) i_imul_ri32(RAX, ldr_reg, movi_val); else i_imul_ri(RAX, ldr_reg, movi_val); }   /* imul rax, reg, imm */
            else if (m32) i_imul_ri32(RAX, RAX, movi_val); else i_imul_ri(RAX, RAX, movi_val);
        }
        else if (sop_end == cpos() && sop_kind == 2 && last_lab != cpos()) { clen = sop_pos; sop_end = -1; if (m32) i_imul32(RAX, sop_r); else i_imul(RAX, sop_r); }
        else if (m32) i_imul32(RAX, RCX); else i_imul(RAX, RCX);
        if (lpcc_san && !ct->un) san_overflow(ct);
        break;
    }
    case P1('/'): case P1('%'):
        if (lpcc_san) { i_alu_ri(A_CMP, RCX, 0); san_ok(CC_NE, UB_DIV0); }
        if (ct->sz == 4) {                  /* 32-bit division is much cheaper than 64-bit */
            if (ct->un) rr(0, 0x31, RDX, RDX); else B(0x99);
            B(0xF7); B(0xC0 | ((ct->un ? U_DIV : U_IDIV) << 3) | RCX);
        }
        else if (ct->un) { rr(0, 0x31, RDX, RDX); i_unary(U_DIV, RCX); }
        else { i_cqo(); i_unary(U_IDIV, RCX); }
        if (op == P1('%')) i_mov_rr(RAX, RDX);
        break;
    case P1('&'): i_alu(A_AND, RAX, RCX); break;
    case P1('|'): i_alu(A_OR, RAX, RCX); break;
    case P1('^'): i_alu(A_XOR, RAX, RCX); break;
    default: err("unknown operator");
    }
    /* signed int + - * may not overflow (UB), and the bit/div operators keep a normalized value normalized */
    if (op == P1('*') && mul32) { mul32 = 0; return mkv(ct, 0); }
    if (!(ct->sz == 4 && (!ct->un && (op == P1('+') || op == P1('-') || op == P1('*'))) && !lpcc_san)
        && !(op == P1('&') || op == P1('|') || op == P1('^') || ((op == P1('/') || op == P1('%')) && ct->sz == 8)))
        norm(ct);
    return mkv(ct, 0);
}

static int need_fix(Type *ft, Type *ct) {
    if (ft->sz > 4) return 1;
    if (ft->sz == 4) return ft->un != ct->un;
    return ct->un && !ft->un;
}
static void fix_operands(Type *a, Type *b, Type *ct) {
    if (ct->sz != 4) return;
    if (need_fix(a, ct)) i_ext(32, ct->un, RAX);
    if (need_fix(b, ct)) i_ext(32, ct->un, RCX);
}

static Type *vla_type_dummy;

static V cast_expr(void) {
    Tok *ct = &toks[tp];
    if (ct->k == T_P && ct->u.p == P1('(') && type_start_at(tp + 1)) {
        tp++;
        Type *ty = type_name();
        expect(P1(')'));
        if (is_p(P1('{'))) {
            /* compound literal: an unnamed object in the frame */
            if (ty->k == K_ARR && ty->n < 0) ty = arr_of(ty->b, init_count(ty));
            int off = alloc(imax(ty->sz, 1), ty->al);
            i_lea(RDI, RBP, off);
            i_zero_eax();
            i_mov_ri(RCX, ty->sz);
            i_rep(REP_STOSB);
            init_local(ty, off);
            i_lea(RAX, RBP, off);
            V cl = mkv(ty, 1);
            return postfix(&cl);
        }
        V v = ld(cast_expr());
        if (ty->k == K_VOID) return mkv(&tVOID, 0);
        if ((ty->cx || v.ty->cx) && (ty->cx || ty->c == 1 || ty->c == 2)) return cx_convert(v, ty);
        if (ty->isld) {
            if (v.ty->c != 1 && v.ty->c != 2) err("cannot cast to long double");
            conv(v.ty, &tDOUBLE);
            return mkv(&tLDV, 0);
        }
        if (ty->c == 1 || ty->c == 2) {
            if (v.ty->k == K_STRUCT) err("cannot cast a struct");
            conv(v.ty, ty);
        }
        return mkv(ty, 0);
    }
    return unary();
}

static V incdec(V a, int plus, int post) {
    if (!a.lv) err("++ and -- need an lvalue");
    if (a.ty->isld) {
        i_push(RAX);
        ld_load_rax();
        i_push(RAX);
        i_mov_ri(RCX, f64_bits(1.0));
        V res = binop_regs(plus ? P1('+') : P1('-'), mkv(&tLDV, 0), mkv(&tDOUBLE, 0));
        conv(res.ty, &tDOUBLE);
        i_ld(RDX, RSP, 8, LD_Q);
        ld_store_rdx();
        if (post) i_pop(RAX); else i_pop(RCX);
        i_pop(RCX);
        return mkv(&tLDV, 0);
    }
    int step = a.ty->k == K_PTR ? a.ty->b->sz : 1;
    if (a.lv == 6) {
        int R = a.reg, dbl = a.ty->k == K_DOUBLE;
        if (post) from_x(RAX, R, dbl);
        i_mov_ri(RCX, dbl ? f64_bits(1.0) : f32_bits(1.0));
        to_x(0, RCX, dbl);
        fx_op(a.ty, plus ? P1('+') : P1('-'), R, 0);
        if (!post) from_x(RAX, R, dbl);
        return mkv(a.ty, 0);
    }
    if (a.lv == 4) {
        int reg = a.reg;
        int unused = post && tp - 2 == stmt_tok && (is_p(P1(';')) || tp == discard_at);
        if (unused && a.ty->sz == 8) {
            i_alu_ri(plus ? A_ADD : A_SUB, reg, step);
        } else if (unused && a.ty->k != K_PTR && a.ty->sz == 4) {
            i_alu_ri(plus ? A_ADD : A_SUB, reg, step);
            if (a.ty->un) i_ext(32, 1, reg);       /* signed int overflow is undefined */
        } else if (a.ty->sz == 8) {
            int st0 = clen;
            if (post) i_mov_rr(RAX, reg);
            i_alu_ri(plus ? A_ADD : A_SUB, reg, step);
            if (!post) i_mov_rr(RAX, reg);
            if (post && a.ty->k == K_PTR && !lpcc_san) { ad_start = st0; ad_base = reg; ad_idx = -1; ad_sc = 1; ad_disp = 0; ad_post = plus ? step : -step; ad_end = clen; }
        } else {
            i_mov_rr(RAX, reg);
            if (post) i_mov_rr(RDX, RAX);
            i_alu_ri(plus ? A_ADD : A_SUB, RAX, step);
            i_ext(a.ty->sz * 8, a.ty->un, RAX);
            i_mov_rr(reg, RAX);
            if (post) i_mov_rr(RAX, RDX);
        }
        return mkv(a.ty, 0);
    }
    int chain_stmt = 0;                 /* the whole statement is  name(.name | ->name | [expr])*  ++;  so the old value is not needed */
    if (post && (a.lv == 1 || a.lv == 3) && (is_p(P1(';')) || tp == discard_at) && stmt_tok >= 0 && stmt_tok < tp - 1) {
        int bd = 0, okc = 1;
        for (int k = stmt_tok; k < tp - 1 && okc; k++) {
            Tok *x = &toks[k];
            if (x->k == T_P && x->u.p == P1('[')) bd++;
            else if (x->k == T_P && x->u.p == P1(']')) bd--;
            else if (bd == 0 && !((x->k == T_ID && !x->u.id->kw) || (x->k == T_P && (x->u.p == P1('.') || x->u.p == P2('-', '>'))))) okc = 0;
        }
        chain_stmt = okc && bd == 0;
    }
    if (post && (tp - 2 == stmt_tok || chain_stmt) && (is_p(P1(';')) || tp == discard_at) && (a.lv == 1 || a.lv == 3) && a.ty->c == 1 && (a.ty->sz == 4 || a.ty->sz == 8) && step <= 127) {
        int d = plus ? 0 : 5, w = a.ty->sz == 8;      /* statement  x++;  on memory: add/sub [x], step */
        if (a.lv == 3 && cpos() == last_lea_end) { clen = last_lea_start; rm_mem(w, 0x83, d, RBP, last_lea_off); }
        else { if (w) B(0x48); B(0x83); B((d << 3)); }
        if (!(a.lv == 3 && cpos() != last_lea_end && 0)) B(step);
        return mkv(a.ty, 0);
    }
    i_mov_rr(RDX, RAX);
    if (a.lv == 2) {
        Type *bt = a.ty;
        ld(a);
        if (post) i_mov_rr(RSI, RAX);
        i_alu_ri(plus ? A_ADD : A_SUB, RAX, 1);
        bf_store(bt);
        if (post) i_mov_rr(RAX, RSI);
        return mkv(&tINT, 0);
    }
    load_ty(a.ty, RAX, RAX, 0);
    if (post) i_mov_rr(R8, RAX);
    if (a.ty->c == 2) {
        int dbl = a.ty->k == K_DOUBLE;
        to_x(0, RAX, dbl);
        i_mov_ri(RCX, dbl ? f64_bits(1.0) : f32_bits(1.0));
        to_x(1, RCX, dbl);
        sse(dbl ? 0xF2 : 0xF3, plus ? 0x58 : 0x5C, 0, 1, 0);
        from_x(RAX, 0, dbl);
    } else { i_alu_ri(plus ? A_ADD : A_SUB, RAX, step); if (!post && a.ty->c == 1 && (a.ty->sz < 4 || (a.ty->sz == 4 && a.ty->un))) i_ext(a.ty->sz * 8, a.ty->un, RAX); }   /* ++c on a narrow object yields the wrapped value */
    store_ty(a.ty, RDX);
    if (post) i_mov_rr(RAX, R8);
    return mkv(a.ty, 0);
}

static V unary(void) {
    Tok *t = &toks[tp];
    if (t->k == T_ID && (t->u.id->kw == KW_REAL || t->u.id->kw == KW_IMAG)) {       /* GNU __real__ x, __imag__ x: lvalues for a complex */
        int im = t->u.id->kw == KW_IMAG;
        tp++;
        V a = cast_expr();
        if (a.ty->cx) {
            Type *e = a.ty->cx == 2 ? &tDOUBLE : &tFLOAT;
            if (im) i_alu_ri(A_ADD, RAX, e->sz);
            return mkv(e, 1);
        }
        a = ld(a);
        if (a.ty->c != 1 && a.ty->c != 2) err("__real__ and __imag__ need a number");
        if (im) { i_mov_ri(RAX, 0); if (a.ty->c == 2) return mkv(a.ty, 0); return mkv(&tINT, 0); }
        return a;
    }
    if (t->k == T_P) {
        int v = t->u.p;
        if (v == P1('-') || v == P1('+') || v == P1('~') || v == P1('!')) {
            tp++;
            V a = ld(cast_expr());
            if (a.ty->cx) {
                if (v == P1('+')) return a;
                if (v != P1('-')) err("invalid operand of a complex operator");
                i_mov_rr(RCX, RAX);
                i_mov_ri(RAX, 0);
                return cx_binop(P1('-'), mkv(&tINT, 0), a);
            }
            if (v == P1('-') && a.ty->c == 2) {
                i_mov_ri(RCX, a.ty->k == K_DOUBLE ? (i64)0x8000000000000000ULL : 2147483648LL);
                i_alu(A_XOR, RAX, RCX);
                return mkv(a.ty, 0);
            }
            if ((v == P1('-') || v == P1('~')) && cpos() == lit_end && a.ty->c == 1) {
                Type *rt0 = promote(a.ty);
                i64 fv;
                if (wrap_to(v == P1('-') ? -lit_val : ~lit_val, rt0, &fv)) {
                    clen = lit_start;
                    sop_end = -1;
                    emit_lit(fv, rt0);
                    return mkv(rt0, 0);
                }
            }
            if (v == P1('-')) { i_unary(U_NEG, RAX); Type *rt = promote(a.ty); norm(rt); return mkv(rt, 0); }
            if (v == P1('~')) { i_unary(U_NOT, RAX); Type *rt = promote(a.ty); norm(rt); return mkv(rt, 0); }
            if (v == P1('!')) { i_test_rax(); i_setcc(CC_E); i_movzx_al(); return mkv(&tINT, 0); }
            return mkv(promote(a.ty), 0);
        }
        if (v == P1('*')) {
            tp++;
            V a = ld(cast_expr());
            if (a.ty->k != K_PTR) err("cannot dereference a non-pointer");
            return mkv(a.ty->b, 1);
        }
        if (v == P2('&', '&')) {                              /* &&label */
            tp++;
            Id *name = ident();
            rexop(1, RAX, 0, 0); B(0x8D); B(0x05); VPUSH(fixl, cpos()); VPUSH(fixl, goto_label(name)); B4(0);    /* lea rax, [rip + label] */
            return mkv(ptr_to(&tVOID), 0);
        }
        if (v == P1('&')) {
            tp++;
            V a = cast_expr();
            if (!a.lv || a.lv == 2 || a.lv == 4 || a.lv >= 5) err("cannot take the address of a value (lv %d, near %s)", a.lv, toks[tp - 1].k == T_ID ? toks[tp - 1].u.id->s : "?");
            return mkv(ptr_to(a.ty), 0);
        }
        if (v == P2('+', '+') || v == P2('-', '-')) {
            tp++;
            V a = unary();
            return incdec(a, v == P2('+', '+'), 0);
        }
    }
    if (t->k == T_ID && t->u.id->kw == KW_ALIGNOF) {
        tp++;
        expect(P1('('));
        Type *ty = type_name();
        expect(P1(')'));
        emit_lit(ty->al, &tULONG);
        return mkv(&tULONG, 0);
    }
    if (t->k == T_ID && t->u.id->kw == KW_SIZEOF) {
        tp++;
        Type *ty;
        if (is_p(P1('(')) && type_start_at(tp + 1)) { tp++; ty = type_name(); expect(P1(')')); }
        else {
            vla_last = 0;
            ty = expr_type_unary();
            if (ty->dynoff) { i_ld(RAX, RBP, ty->dynoff, LD_Q); return mkv(&tULONG, 0); }
            if (vla_last != 0 && ty->k == K_ARR) {
                i_ld(RAX, RBP, vla_last, LD_Q);
                return mkv(&tULONG, 0);
            }
        }
        emit_lit(ty->sz, &tULONG);
        return mkv(&tULONG, 0);
    }
    return postfix(NULL);
}

static void i_lea_sib(int d, int base, int idx, int scale) {     /* lea d, [base + idx*scale] */
    ad_start = clen; ad_base = base; ad_idx = idx; ad_sc = scale; ad_disp = 0; ad_post = 0;
    B(0x48 | (d >= 8 ? 4 : 0) | (idx >= 8 ? 2 : 0) | (base >= 8 ? 1 : 0));
    B(0x8D);
    int ss = scale == 8 ? 3 : scale == 4 ? 2 : scale == 2 ? 1 : 0, z = (base & 7) == 5;
    B((z ? 0x40 : 0) | ((d & 7) << 3) | 4);
    B((ss << 6) | ((idx & 7) << 3) | (base & 7));
    if (z) B(0);
    ad_end = clen;
}
static void addr_add(i64 off) {         /* rax += off after an address: member offset */
    if (off <= 0) return;
    int rec = ad_end == cpos() && last_lab != cpos() && !ad_post;
    int rl = ldr_end == cpos() && last_lab != cpos();
    int rs = ldr_pos, rg = ldr_reg;
    i_alu_ri(A_ADD, RAX, off);
    if (rec) { ad_disp += off; ad_end = cpos(); }
    else if (rl) { ad_start = rs; ad_base = rg; ad_idx = -1; ad_sc = 1; ad_disp = off; ad_post = 0; ad_end = cpos(); }
}
static V postfix(V *v0) {
    V v = v0 ? *v0 : primary();
    for (;;) {
        Tok *pt = &toks[tp];
        if (pt->k != T_P) break;
        int pv = pt->u.p;
        if (pv == P1('[')) {
            tp++;
            int bound = v.ty->k == K_ARR ? v.ty->n : -1;
            int esz;
            if (v.lv == 4 && v.ty->k == K_PTR && ((esz = v.ty->b->sz) == 1 || esz == 2 || esz == 4 || esz == 8) && !lpcc_san) {
                int br = v.reg;                         /* base in a register: index into rax, then lea */
                ld(expr());
                expect(P1(']'));
                if (ldr_end == cpos() && last_lab != cpos() && ldr_reg != RAX) { clen = ldr_pos; ldr_end = -2; i_lea_sib(RAX, br, ldr_reg, esz); }
                else i_lea_sib(RAX, br, RAX, esz);
                v = mkv(v.ty->b, 1);
                continue;
            }
            V a = ld(v);
            if (a.ty->k != K_PTR) err("subscripted value is not an array or pointer");
            if (!lpcc_san && ((esz = a.ty->b->sz) == 1 || esz == 2 || esz == 4 || esz == 8) && toks[tp].k == T_ID && toks[tp + 1].k == T_P && toks[tp + 1].u.p == P1(']')
                && toks[tp].u.id->sym && toks[tp].u.id->sym->kind == SK_REG && toks[tp].u.id->sym->ty->c == 1 && toks[tp].u.id->sym->ty->sz >= 4) {
                int ir = toks[tp].u.id->sym->reg;       /* index in a register: lea rax, [rax + idx*size] */
                tp += 2;
                i_lea_sib(RAX, RAX, ir, esz);
                v = mkv(a.ty->b, 1);
                continue;
            }
            int xreg = !lpcc_san && xr < 3 && rhs_clean() ? 8 + xr : -1;      /* the base waits in r8-r10 instead of on the stack */
            if (xreg >= 0) { i_mov_rr(xreg, RAX); xr++; } else i_push(RAX);
            ld(expr());
            expect(P1(']'));
            if (xreg >= 0) xr--;
            if (lpcc_san && bound > 0) { i_alu_ri(A_CMP, RAX, bound); san_ok(CC_B, UB_INDEX); }
            int sz = a.ty->b->sz;
            if (xreg >= 0 && !a.ty->b->dynoff && (sz == 1 || sz == 2 || sz == 4 || sz == 8)) i_lea_sib(RAX, xreg, RAX, sz);
            else {
                if (a.ty->b->dynoff) { i_ld(RCX, RBP, a.ty->b->dynoff, LD_Q); i_imul(RAX, RCX); }
                else if (sz > 1) i_imul_ri(RAX, RAX, sz);
                if (xreg >= 0) rr(1, 0x01, xreg, RAX);
                else { i_pop(RCX); i_alu(A_ADD, RAX, RCX); }
            }
            v = mkv(a.ty->b, 1);
        } else if (pv == P1('(')) {
            tp++;
            v = call(v);
        } else if (pv == P1('.')) {
            tp++;
            Id *name = ident();
            if (v.ty->k != K_STRUCT) err("request for member '%s' in something that is not a struct", name->s);
            int off;
            Member *m = find_member_opt(v.ty, name, &off);
            if (!m) err("no member '%s'", name->s);
            addr_add(off);
            v = mkv(m->ty, m->bf ? 2 : 1);
        } else if (pv == P2('-', '>')) {
            tp++;
            Id *name = ident();
            V a = ld(v);
            if (a.ty->k != K_PTR || a.ty->b->k != K_STRUCT) err("-> needs a pointer to a struct");
            int off;
            Member *m = find_member_opt(a.ty->b, name, &off);
            if (!m) err("no member '%s'", name->s);
            addr_add(off);
            v = mkv(m->ty, m->bf ? 2 : 1);
        } else if (pv == P2('+', '+') || pv == P2('-', '-')) {
            tp++;
            v = incdec(v, pv == P2('+', '+'), 1);
        } else break;
    }
    return v;
}

/* ---- System V argument classification */
static const int ARG_REGS[6] = {7, 6, 2, 1, 8, 9};
static void leaf_cls(Type *ty, int base, int *cls, int ncls) {
    if (IS128(ty)) {
        if (base / 8 + 1 < ncls) cls[base / 8] = cls[base / 8 + 1] = 1;
    } else if (ty->k == K_STRUCT) {
        for (int i = 0; i < ty->nmem; i++) leaf_cls(ty->mem[i].ty, base + ty->mem[i].off, cls, ncls);
    } else if (ty->k == K_ARR) {
        for (i64 i = 0; i < ty->n; i++) leaf_cls(ty->b, base + (int)i * ty->b->sz, cls, ncls);
    } else {
        int j = base / 8, c = ty->c == 2 ? 2 : 1;
        if (j < ncls && (cls[j] == 0 || (cls[j] == 2 && c == 1))) cls[j] = c;
    }
}
/* the class of every eightbyte (1 integer, 2 sse); returns their number, -1 when the struct goes to memory */
static int struct_classes(Type *ty, int *cls) {
    if (ty->sz > 16 || ty->isld) return -1;
    int n = (ty->sz + 7) / 8;
    cls[0] = cls[1] = 0;
    leaf_cls(ty, 0, cls, n);
    return n;
}

typedef struct { Type *t; int nregs, rkind[2], rno[2], m, mem, soff; } Item;
typedef struct { Item *items; int ni, nx, ns; } Plan;
static Plan abi_plan(Type **types, int n, int ni0) {
    Plan p;
    p.items = xalloc((size_t)(n ? n : 1) * sizeof(Item));
    int ni = ni0, nx = 0, ns = 0;
    for (int i = 0; i < n; i++) {
        Type *t = types[i];
        Item *it = &p.items[i];
        it->t = t; it->m = 1;
        if (IS_AGG(t)) {
            it->m = (t->sz + 7) / 8;
            int cls[2];
            int nc = struct_classes(t, cls);
            if (nc < 0) it->mem = 1;
            else {
                int need_x = 0;
                for (int c = 0; c < nc; c++) if (cls[c] == 2) need_x++;
                if (ni + (nc - need_x) <= 6 && nx + need_x <= 8) {
                    for (int c = 0; c < nc; c++) {
                        if (cls[c] == 2) { it->rkind[it->nregs] = 1; it->rno[it->nregs++] = nx++; }
                        else { it->rkind[it->nregs] = 0; it->rno[it->nregs++] = ni++; }
                    }
                } else it->mem = 1;
            }
        } else if (t->c == 2) {
            if (nx < 8) { it->rkind[0] = 1; it->rno[0] = nx++; it->nregs = 1; }
            else it->mem = 1;
        } else if (ni < 6) { it->rkind[0] = 0; it->rno[0] = ni++; it->nregs = 1; }
        else it->mem = 1;
        if (it->mem) { if (t->isld && (ns & 1)) ns++; it->soff = ns; ns += it->m; }
    }
    p.ni = ni; p.nx = nx; p.ns = ns;
    return p;
}

/* -target aarch64: x86 puts the 7th and 8th integer argument on the stack, AAPCS64 in x6 and x7; how many slots that is */
static int a64_regslots(const Plan *p, int n) {
    int any_f = 0, any_i = 0;
    for (int i = 0; i < n; i++) if (p->items[i].mem) { if (p->items[i].t->c == 2) any_f = 1; else any_i = 1; }
    if (any_f && any_i) err("aarch64: floating and integer arguments both on the stack are not supported yet");
    return any_f ? 0 : p->ns < 2 ? p->ns : 2;
}

/* can an expression naming something of this type yield a long double? Its code uses rdx, where an argument may already sit */
static int has_ld(const Type *t, int depth) {
    if (!t || depth > 3) return 0;
    if (t->isld) return 1;
    if (t->k == K_STRUCT) { for (int i = 0; i < t->nmem; i++) if (has_ld(t->mem[i].ty, depth + 1)) return 1; return 0; }
    return has_ld(t->b, depth + 1) || (t->k == K_FUNC && has_ld(t->ret, depth + 1));
}
static V call(V fv) {
    Type *ft;
    Id *direct = NULL;
    int T = 0, d_entry = sdepth;
    if (fv.ty->k == K_FUNC) {
        ft = fv.ty;
        direct = fv.label;
        int nf = fixs.n;
        if (nf > 0 && fixs.a[nf - 1].pos == cpos() - 4 && fixs.a[nf - 1].lab == direct && fixs.a[nf - 1].kind == 2) {
            fixs.n--;
            clen -= 7;
        } else if (!direct) { i_push(RAX); T = 1; }
    } else {
        V p = ld(fv);
        if (p.ty->k != K_PTR || p.ty->b->k != K_FUNC) err("called object is not a function");
        ft = p.ty->b;
        i_push(RAX);
        T = 1;
    }
    int n = 0, pushend = -1;
    Type *atys[256];
    int bases[256];
    char done[256];                          /* the argument is already in its register */
    int simple_args = direct != NULL && !lpcc_san && !(ft->ret->k == K_STRUCT && ft->ret->sz > 16), ni_so = 0, broke = 0;
    if (simple_args) {                       /* no call, division, shift, ++ or assignment in the arguments: evaluating one cannot disturb rdi, rsi, rdx */
        int pd = 0;
        for (int k = tp; simple_args; k++) {
            Tok *x = &toks[k];
            if (x->k == T_EOF) { simple_args = 0; break; }
            if (x->k == T_NUM || x->k == T_STR) continue;
            if (x->k == T_ID) { if (x->u.id->kw || (toks[k + 1].k == T_P && toks[k + 1].u.p == P1('('))) simple_args = 0; else if (x->u.id->sym && has_ld(x->u.id->sym->ty, 0)) simple_args = 0; continue; }
            if (x->k != T_P) { simple_args = 0; break; }
            int q = x->u.p;
            if (q == P1('(')) { if (k > tp && ((toks[k - 1].k == T_ID && !toks[k - 1].u.id->kw) || (toks[k - 1].k == T_P && (toks[k - 1].u.p == P1(')') || toks[k - 1].u.p == P1(']'))))) simple_args = 0; pd++; continue; }
            if (q == P1(')')) { if (pd == 0) break; pd--; continue; }
            switch (q) {
            case P1(','): case P1('+'): case P1('-'): case P1('*'): case P1('&'): case P1('|'): case P1('^'): case P1('['): case P1(']'): case P1('.'): case P2('-', '>'):
            case P1('~'): case P1('!'): case P1('<'): case P1('>'): case P2('<', '='): case P2('>', '='): case P2('=', '='): case P2('!', '='): case P2('&', '&'): case P2('|', '|'): case P1('?'): case P1(':'):
                break;
            default: simple_args = 0;
            }
        }
    }
    if (!is_p(P1(')'))) {
        for (;;) {
            if (n >= 256) err("too many arguments");
            V a = ld(assign());
            if (n < ft->np && (ft->params[n]->cx || a.ty->cx) && ft->params[n] != a.ty && (ft->params[n]->cx || ft->params[n]->c == 1 || ft->params[n]->c == 2)) a = cx_convert(a, ft->params[n]);
            if ((n < ft->np ? ft->params[n]->isld : a.ty == &tLDV) && !a.ty->isld) {       /* a long double goes in memory as 80 bits */
                if (a.ty->c != 1 && a.ty->c != 2) err("invalid argument for a long double parameter");
                int held[6], nheld = 0;              /* earlier arguments may already sit in argument registers: rdx is used here */
                for (int q = 0, so = 0; q < n && so < 6; q++) if (atys[q]->c != 2 && atys[q]->k != K_STRUCT) { if (done[q]) held[nheld++] = so; so++; }
                for (int q = 0; q < nheld; q++) i_push(ARG_REGS[held[q]]);
                conv(a.ty, &tDOUBLE);
                int tmp = alloc(16, 16);
                i_lea(RDX, RBP, tmp);
                ld_store_rdx();
                i_mov_rr(RAX, RDX);
                for (int q = nheld - 1; q >= 0; q--) i_pop(ARG_REGS[held[q]]);
                a = mkv(ld_type(), 1);
            }
            Type *at = a.ty;
            if (at->k == K_STRUCT) {
                int m = (at->sz + 7) / 8;
                if (m > 0) {
                    sdepth += m;
                    i_alu_ri(A_SUB, RSP, 8 * m);
                    int anyd = 0;
                    for (int q = 0; q < n; q++) if (done[q]) anyd = 1;
                    if (anyd) {             /* arguments already sit in rdi/rsi/rdx: copy without rep movsb */
                        int off = 0;
                        for (; off + 8 <= at->sz; off += 8) { i_ld(R11, RAX, off, LD_Q); i_st(RSP, off, R11, 8); }
                        if (off + 4 <= at->sz) { i_ld(R11, RAX, off, LD_D); i_st(RSP, off, R11, 4); off += 4; }
                        if (off + 2 <= at->sz) { i_ld(R11, RAX, off, LD_WZ); i_st(RSP, off, R11, 2); off += 2; }
                        if (off + 1 <= at->sz) { i_ld(R11, RAX, off, LD_BZ); i_st(RSP, off, R11, 1); }
                    } else {
                        i_mov_rr(RSI, RAX);
                        i_mov_rr(RDI, RSP);
                        i_copy(at->sz);
                    }
                }
                bases[n] = T;
                T += m;
            } else {
                if (n < ft->np) {
                    if (ft->params[n]->c == 1 || ft->params[n]->c == 2) { conv(a.ty, ft->params[n]); at = ft->params[n]; }
                } else if (at->k == K_FLOAT) { conv(at, &tDOUBLE); at = &tDOUBLE; }
                int rn = -1;
                if (simple_args && !broke && at->c != 2 && at->k != K_STRUCT && ni_so < 6) {
                    int lastarg = !is_p(P1(','));
                    if (ni_so <= 2 || lastarg) rn = ni_so;
                }
                if (at->c != 2 && at->k != K_STRUCT) ni_so++;
                if (rn >= 0) { i_mov_rr(ARG_REGS[rn], RAX); done[n] = 1; bases[n] = T; }
                else { i_push(RAX); pushend = clen; bases[n] = T; T++; done[n] = 0; }
            }
            if (at->k == K_STRUCT) { broke = 1; done[n] = 0; }
            atys[n++] = at;
            if (!accept(P1(','))) break;
        }
    }
    if (ft->proto && (n < ft->np || (n > ft->np && !ft->va))) err("wrong number of arguments (%d, the function takes %d)", n, ft->np);
    expect(P1(')'));
    Type *rt = ft->ret;
    int hid = 0, rtmp = 0;
    if (rt->k == K_STRUCT) {
        rtmp = alloc(imax(rt->sz, 16), 8);
        if (rt->sz > 16) hid = 1;
    }
    Plan plan = abi_plan(atys, n, hid);
    int anymem = 0, fast = direct && T == n && n > 0;
    for (int k = 0; k < n; k++) if (done[k]) fast = 0;
    for (int k = 0; k < n; k++) {
        Item *it = &plan.items[k];
        if (it->mem) anymem = 1;
        if (it->mem || it->nregs != 1 || it->rkind[0] != 0 || atys[k]->k == K_STRUCT) fast = 0;
    }
    if (fast && pushend != clen) fast = 0;
    if (fast) {
        clen--; sdepth--; T--;                /* the last argument stays in rax */
        i_mov_rr(ARG_REGS[plan.items[n - 1].rno[0]], RAX);
        for (int k = n - 2; k >= 0; k--) { i_pop(ARG_REGS[plan.items[k].rno[0]]); T--; }
        n = 0;
    }
    vregs_around(0x7F);                     /* before the argument registers: they include xmm4..xmm7 */
    for (int k = 0; k < n; k++) {
        Item *it = &plan.items[k];
        int low = 8 * (T - bases[k] - it->m);
        if (it->mem || done[k]) continue;
        for (int j = 0; j < it->nregs; j++) {
            if (it->rkind[j] == 1) { B(0xF2); rm_mem(0, 0x0F10, it->rno[j], RSP, low + 8 * j); }
            else i_ld(ARG_REGS[it->rno[j]], RSP, low + 8 * j, LD_Q);
        }
    }
    if (!direct) i_ld(R10, RSP, 8 * (T - 1), LD_Q);
    if (hid) i_lea(RDI, RBP, rtmp);
    if (anymem) i_mov_rr(R11, RSP);
    int pad = (sdepth + plan.ns) & 1;       /* the stack is 16-byte aligned at depth 0 */
    if (pad) i_alu_ri(A_SUB, RSP, 8);
    for (int q = n - 1; q >= 0; q--) {
        Item *it = &plan.items[q];
        if (it->mem) {
            int low = 8 * (T - bases[q] - it->m);
            for (int j = it->m - 1; j >= 0; j--) { i_ld(RAX, R11, low + 8 * j, LD_Q); i_push(RAX); }
        }
    }
    if (!(ft->proto && !ft->va)) i_mov_ri(RAX, plan.nx);
    int xlive = xreg_used & ~xreg_free & ((1 << 14) | (1 << 15));
    for (int r = 14; r <= 15; r++) if (xlive & (1 << r)) { B(0xF2); rm_mem(0, 0x0F11, r, RBP, xreg_slot[r]); }       /* the call clobbers every xmm register */
    if (lpcc_arm64 && plan.ns) { B(0x0F); B(0x1F); B(0x80); B(plan.ns); B(a64_regslots(&plan, n)); B(0); B(0); }     /* a nop that tells the rewrite */
    if (direct) i_call_sym(direct); else i_call_r(R10);
    vregs_around(0x6F);
    for (int r = 14; r <= 15; r++) if (xlive & (1 << r)) { B(0xF2); rm_mem(0, 0x0F10, r, RBP, xreg_slot[r]); }
    if (T + plan.ns + pad) i_alu_ri(A_ADD, RSP, 8 * (T + plan.ns + pad));
    sdepth = d_entry;
    if (rt->c == 1) { if (rt->sz == 4) norm(rt); else conv(&tLONG, rt); }
    else if (rt->c == 2) from_x(RAX, 0, rt->k == K_DOUBLE);
    else if (rt->isld) {
        B(0xDD); B(0x5C); B(0x24); B(0xF8);             /* fstp qword [rsp-8] */
        i_ld(RAX, RSP, -8, LD_Q);
        return mkv(&tLDV, 0);
    }
    else if (rt->k == K_STRUCT) {
        if (rt->sz <= 16) {
            int ri = 0, rx = 0, cls[2];
            int nc = struct_classes(rt, cls);
            for (int j = 0; j < nc; j++) {
                if (cls[j] == 2) { B(0xF2); rm_mem(0, 0x0F11, rx, RBP, rtmp + 8 * j); rx++; }
                else { i_st(RBP, rtmp + 8 * j, ri == 0 ? RAX : RDX, 8); ri++; }
            }
        }
        i_lea(RAX, RBP, rtmp);
        return mkv(rt, 1);
    }
    return mkv(rt, 0);
}

/* ---- _Generic, _Static_assert */
static int ty_same(Type *a, Type *b) {
    if (a->k != b->k || a->un != b->un) return 0;
    if (a->k == K_PTR || a->k == K_ARR) return ty_same(a->b, b->b);
    if (a->k == K_STRUCT) return a == b;
    return 1;
}
static void skip_assoc(void) {
    int d = 0;
    for (;;) {
        if (toks[tp].k == T_EOF) err("unterminated _Generic");
        if (d == 0 && (is_p(P1(',')) || is_p(P1(')')))) return;
        if (is_p(P1('(')) || is_p(P1('[')) || is_p(P1('{'))) d++;
        else if (is_p(P1(')')) || is_p(P1(']')) || is_p(P1('}'))) d--;
        tp++;
    }
}
static V generic_select(void) {
    tp++;
    expect(P1('('));
    int c = clen, fl = fixl.n, fs = fixs.n;
    V cv = assign();
    snapshot_restore(c, fl, fs);
    Type *ct = cv.ty;
    if (ct->k == K_ARR) ct = ptr_to(ct->b);
    expect(P1(','));
    int chosen = -1, dflt = -1;
    for (;;) {
        int isd = 0, ok = 0;
        if (toks[tp].k == T_ID && toks[tp].u.id == ID_default) { tp++; isd = 1; }
        else ok = ty_same(ct, type_name());
        expect(P1(':'));
        if (isd) dflt = tp;
        else if (ok && chosen < 0) chosen = tp;
        skip_assoc();
        if (!accept(P1(','))) break;
    }
    int endp = tp;
    if (chosen < 0) chosen = dflt;
    if (chosen < 0) err("_Generic: no association matches");
    tp = chosen;
    V v = assign();
    tp = endp;
    expect(P1(')'));
    return v;
}
static void static_assert_decl(void) {
    tp++;
    expect(P1('('));
    i64 v = const_int();
    char msg[256] = "static assertion failed";
    if (accept(P1(','))) {
        int n = snprintf(msg, sizeof msg, "static assertion failed: ");
        while (toks[tp].k == T_STR) {
            for (int i = 0; i < TLEN(&toks[tp]) && n < 250; i++) msg[n++] = (char)toks[tp].u.s[i];
            tp++;
        }
        msg[n] = 0;
    }
    expect(P1(')'));
    expect(P1(';'));
    if (v == 0) err("%s", msg);
}

static Id *goto_labels_find(Id *name);

static V stmt_expr(void);
static V primary(void) {
    Tok *t = &toks[tp];
    if (t->k == T_ID && t->u.id->kw == KW_GENERIC) return generic_select();
    if (t->k == T_ID && (t->u.id == ID_bcp || t->u.id == ID_btc)) {
        tp++;
        int r = builtin_pred(t->u.id == ID_bcp ? 1 : 2);
        i_mov_ri(RAX, r);
        return mkv(&tINT, 0);
    }
    if (t->k == T_NUM) {
        tp++;
        Type *nty = t->lg ? (t->un ? &tULONG : &tLONG) : (t->un ? &tUINT : &tINT);
        emit_lit(t->u.v, nty);
        return mkv(nty, 0);
    }
    if (t->k == T_FLT && t->im) {                   /* an imaginary constant: 0 + d*i */
        tp++;
        int P = alloc(16, 8);
        i_mov_ri(RAX, 0);
        i_st(RBP, P, RAX, 8);
        i_mov_ri(RAX, f64_bits(t->u.d));
        i_st(RBP, P + 8, RAX, 8);
        return cx_from_pair(P, cx_type(!t->f));
    }
    if (t->k == T_FLT) {
        tp++;
        if (t->f) { i_mov_ri(RAX, f32_bits(t->u.d)); return mkv(&tFLOAT, 0); }
        i_mov_ri(RAX, f64_bits(t->u.d));
        return mkv(t->lg ? &tLDV : &tDOUBLE, 0);
    }
    if (t->k == T_STR) {
        int total = 0;
        for (int k = tp; toks[k].k == T_STR; k++) total += TLEN(&toks[k]);
        u8 *buf = malloc((size_t)total + 8);
        int n = 0;
        while (toks[tp].k == T_STR) { memcpy(buf + n, toks[tp].u.s, (size_t)TLEN(&toks[tp])); n += TLEN(&toks[tp]); tp++; }
        int w = STRW(&toks[tp - 1]);
        if (w > 1) { memset(buf + n, 0, (size_t)w - 1); n += w - 1; }
        Id *l = new_str(buf, n);
        free(buf);
        i_mov_sym(RAX, l);
        if (w > 1) return mkv(arr_of(w == 2 ? &tUSHORT : &tINT, (n + 1) / w), 1);
        return mkv(arr_of(&tCHAR, n + 1), 1);
    }
    if (t->k == T_P && t->u.p == P1('(')) {
        tp++;
        if (is_p(P1('{'))) { V v = stmt_expr(); expect(P1(')')); return v; }       /* ({ statements; value; }) */
        V v = expr();
        expect(P1(')'));
        return v;
    }
    if (t->k == T_ID) {
        Id *id = t->u.id;
        if (id == ID_alloca && toks[tp + 1].k == T_P && toks[tp + 1].u.p == P1('(')) {
            tp += 2;
            V n = ld(assign());
            conv(n.ty, &tLONG);
            expect(P1(')'));
            i_alu_ri(A_ADD, RAX, 15);
            i_alu_ri(A_AND, RAX, -16);
            i_mov_rr(RCX, RSP);
            i_alu(A_SUB, RSP, RAX);
            /* temporaries an enclosing expression has pushed move down to the new top; the block lies above them */
            for (int k = 0; k < sdepth; k++) { i_ld(RDX, RCX, 8 * k, LD_Q); i_st(RSP, 8 * k, RDX, 8); }
            i_lea(RAX, RSP, 8 * sdepth);
            return mkv(ptr_to(&tVOID), 0);
        }
        if (id == ID_va_start) {
            tp++;
            expect(P1('('));
            ld(assign());
            expect(P1(','));
            ident();
            expect(P1(')'));
            i_mov_rr(RDX, RAX);
            rm_mem(0, 0xC7, 0, RDX, 0); B4(8 * cur_fn->vgp);
            rm_mem(0, 0xC7, 0, RDX, 4); B4(48 + 16 * cur_fn->vfp);
            i_lea(RAX, RBP, 16 + 8 * cur_fn->vst);
            i_st(RDX, 8, RAX, 8);
            i_lea(RAX, RBP, -184);
            i_st(RDX, 16, RAX, 8);
            return mkv(&tVOID, 0);
        }
        if (id == ID_va_arg) {
            tp++;
            expect(P1('('));
            ld(assign());
            expect(P1(','));
            Type *ty = type_name();
            expect(P1(')'));
            int fp = ty->c == 2, vm = 1, vlim = 0;
            if (ty->k == K_STRUCT) {
                vm = (ty->sz + 7) / 8;
                int cls[2];
                int nc = struct_classes(ty, cls);
                if (nc >= 0) {
                    vlim = 56 - 8 * vm;
                    int ngp = 0, nfp = 0;
                    for (int c = 0; c < nc; c++) { if (cls[c] == 2) nfp++; else ngp++; }
                    if (nfp) {                    /* the eightbytes come from the integer and the sse save areas: gather them into a temporary */
                        int tmp = alloc(16, 8), lov2 = nl(), ldn2 = nl();
                        i_mov_rr(RDX, RAX);
                        if (ngp) { i_ld(RCX, RDX, 0, LD_D); rexop(0, 0, RCX, 0); B(0x81); B(0xF9); B4(48 - 8 * ngp); i_jcc(CC_A, lov2); }
                        if (nfp) { i_ld(RCX, RDX, 4, LD_D); rexop(0, 0, RCX, 0); B(0x81); B(0xF9); B4(176 - 16 * nfp); i_jcc(CC_A, lov2); }
                        for (int c = 0; c < nc; c++) {
                            int off = cls[c] == 2 ? 4 : 0;
                            i_ld(RCX, RDX, off, LD_D);
                            i_ld(RAX, RDX, 16, LD_Q);
                            i_alu(A_ADD, RAX, RCX);
                            i_ld(RAX, RAX, 0, LD_Q);
                            i_st(RBP, tmp + 8 * c, RAX, 8);
                            i_alu_ri(A_ADD, RCX, cls[c] == 2 ? 16 : 8);
                            i_st(RDX, off, RCX, 4);
                        }
                        i_lea(RAX, RBP, tmp);
                        i_jmp(ldn2);
                        lab(lov2);
                        i_ld(RAX, RDX, 8, LD_Q);
                        i_lea(RCX, RAX, 8 * vm);
                        i_st(RDX, 8, RCX, 8);
                        lab(ldn2);
                        return mkv(ty, 1);
                    }
                }
            }
            int lov = nl(), ldone = nl();
            i_mov_rr(RDX, RAX);
            i_ld(RCX, RDX, fp ? 4 : 0, LD_D);
            rexop(0, 0, RCX, 0);
            B(0x81); B(0xF9);
            B4(fp ? 176 : (ty->k == K_STRUCT ? vlim : 48));
            i_jcc(CC_AE, lov);
            i_ld(RAX, RDX, 16, LD_Q);
            i_alu(A_ADD, RAX, RCX);
            i_alu_ri(A_ADD, RCX, fp ? 16 : 8 * vm);
            i_st(RDX, fp ? 4 : 0, RCX, 4);
            i_jmp(ldone);
            lab(lov);
            i_ld(RAX, RDX, 8, LD_Q);
            if (ty->isld) { i_alu_ri(A_ADD, RAX, 15); i_alu_ri(A_AND, RAX, -16); }
            i_lea(RCX, RAX, 8 * vm);
            i_st(RDX, 8, RCX, 8);
            lab(ldone);
            return mkv(ty, 1);
        }
        if (id == ID_va_end) {
            tp++;
            expect(P1('('));
            assign();
            expect(P1(')'));
            return mkv(&tVOID, 0);
        }
        tp++;
        Sym *s = id->sym;
        if (!s && !strncmp(id->s, "__lp_v_", 7)) return vec_builtin(id->s + 7);
        if (!s && cur_fn && (!strcmp(id->s, "__func__") || !strcmp(id->s, "__FUNCTION__") || !strcmp(id->s, "__PRETTY_FUNCTION__"))) {
            const char *fnm = cur_fn->name ? cur_fn->name->s : "";
            Id *l = new_str((u8 *)fnm, (int)strlen(fnm));
            i_mov_sym(RAX, l);
            return mkv(arr_of(&tCHAR, (int)strlen(fnm) + 1), 1);
        }
        if (!s) err("'%s' is not declared", id->s);
        switch (s->kind) {
        case SK_LOCAL: {
            last_lea_start = clen;
            i_lea(RAX, RBP, s->off);
            last_lea_end = cpos();
            last_lea_off = s->off;
            return mkv(s->ty, 3);
        }
        case SK_REG: { V v = mkv(s->ty, 4); v.reg = s->reg; return v; }
        case SK_XREG: { V v = mkv(s->ty, 6); v.reg = s->reg; return v; }
        case SK_VREG: { V v = mkv(s->ty, 8); v.reg = s->reg; return v; }
        case SK_GLOBAL: i_mov_sym(RAX, s->label); return mkv(s->ty, 1);
        case SK_VLA: i_ld(RAX, RBP, s->off, LD_Q); vla_last = s->szoff; return mkv(s->ty, 1);
        case SK_ALN: i_ld(RAX, RBP, s->off, LD_Q); return mkv(s->ty, 1);      /* an over-aligned local: its address was computed at the declaration */
        case SK_FUNC: { i_mov_sym(RAX, s->label); V v = mkv(s->ty, 1); v.label = s->label; return v; }
        case SK_CONST: emit_lit(s->val, &tINT); return mkv(&tINT, 0);
        }
        err("'%s' is a type", id->s);
    }
    err("unexpected token");
    return mkv(&tINT, 0);
}

/* ---------------------------------------------------------------- initializers */
/* the number of elements of an initializer list of an array whose size is not written (tp is at the '{' or the string); tp is left unchanged */
/* char a[] = {"text"}: the string of a character (or wide character) array may stand in braces (C11 6.7.9p14) */
static int braced_string(const Type *ty) {
    if (!is_p(P1('{')) || toks[tp + 1].k != T_STR || !ty->b) return 0;
    if (STRW(&toks[tp + 1]) > 1 ? ty->b->sz != STRW(&toks[tp + 1]) : ty->b->k != K_CHAR) return 0;
    int k = tp + 1;
    while (toks[k].k == T_STR) k++;
    if (toks[k].k == T_P && toks[k].u.p == P1(',')) k++;
    return toks[k].k == T_P && toks[k].u.p == P1('}');
}
static int init_count(const Type *ty) {
    int save = tp, n = 0;
    if (ty && braced_string(ty)) tp++;
    if (toks[tp].k == T_STR) {
        int w = STRW(&toks[tp]);
        while (toks[tp].k == T_STR) { n += TLEN(&toks[tp]); tp++; }
        tp = save;
        return n / w + 1;
    }
    expect(P1('{'));
    int depth = 0, i = 0, mx = 0, any = 0;
    while (!(is_p(P1('}')) && depth == 0)) {
        if (toks[tp].k == T_EOF) err("missing '}'");
        if (is_p(P1('{')) || is_p(P1('(')) || is_p(P1('['))) {
            if (depth == 0 && is_p(P1('[')) && toks[tp + 1].k == T_NUM && toks[tp + 2].k == T_P && toks[tp + 2].u.p == P1(']')) {
                i = (int)toks[tp + 1].u.v;
                tp += 3;
                any = 1;
                continue;
            }
            depth++;
            any = 1;
        } else if (is_p(P1('}')) || is_p(P1(')')) || is_p(P1(']'))) depth--;
        else if (is_p(P1(',')) && depth == 0) { i++; if (i > mx) mx = i; any = 0; }
        else if (depth == 0) any = 1;
        tp++;
    }
    if (any) { i++; if (i > mx) mx = i; }
    tp = save;
    return mx;
}

typedef struct { Type *ty; int off, idx; } Desig;
static int desig_hi = -1;          /* last index of a `[a ... b]` designator just read, else -1 */
static int desig_range_ok;         /* set by the array initializer loops, which repeat the value */
static Desig desig_target(Type *ty, int base) {
    Desig d;
    int range_ok = desig_range_ok;
    desig_range_ok = 0;
    desig_hi = -1;
    if (is_p(P1('['))) {
        if (ty->k != K_ARR) err("array designator for a non-array");
        tp++;
        int i = (int)const_int();
        if (accept(P3('.', '.', '.'))) {
            desig_hi = (int)const_int();
            if (!range_ok || desig_hi < i) err("unsupported range designator");
        }
        expect(P1(']'));
        d.ty = ty->b; d.off = base + i * ty->b->sz; d.idx = i;
        return d;
    }
    expect(P1('.'));
    if (ty->k != K_STRUCT) err("member designator for a non-struct");
    Id *name = ident();
    int k = 0;
    while (k < ty->nmem && ty->mem[k].name != name) k++;
    if (k >= ty->nmem) err("no member '%s'", name->s);
    d.ty = ty->mem[k].ty; d.off = base + ty->mem[k].off; d.idx = k;
    return d;
}

static int init_elide_ok(void) {   /* an initializer that is not a brace list and not a possible aggregate value: braces are elided */
    Tok *t = &toks[tp];
    if (t->k == T_NUM || t->k == T_FLT || t->k == T_STR) return 1;
    return t->k == T_P && (t->u.p == P1('-') || t->u.p == P1('+') || t->u.p == P1('~') || t->u.p == P1('!'));
}
static void init_desig_local(Type *ty, int off);
static void init_local(Type *ty, int off) {
    if (ty->k == K_ARR) {
        if (braced_string(ty)) { tp++; init_local(ty, off); accept(P1(',')); expect(P1('}')); return; }
        if (toks[tp].k == T_STR && STRW(&toks[tp]) > 1 && ty->b->sz == STRW(&toks[tp])) {         /* wchar_t w[] = L"..." */
            int w = STRW(&toks[tp]);
            VEC(u8) bytes = {0};
            while (toks[tp].k == T_STR) { for (int i = 0; i < TLEN(&toks[tp]); i++) VPUSH(bytes, toks[tp].u.s[i]); tp++; }
            for (int z = 0; z < w; z++) VPUSH(bytes, 0);
            int units = bytes.n / w, n = ty->n >= 0 ? (int)ty->n : units;
            for (int i = 0; i < imin(n, units); i++) {
                u32 v = 0; for (int z = 0; z < w; z++) v |= (u32)bytes.a[i * w + z] << (8 * z);
                if (w == 2) B(0x66);
                rm_mem(0, 0xC7, 0, RBP, off + i * w);
                if (w == 2) { B(v & 255); B(v >> 8); } else B4(v);
            }
            free(bytes.a);
            return;
        }
        if (toks[tp].k == T_STR && ty->b->k == K_CHAR) {
            VEC(u8) bytes = {0};
            while (toks[tp].k == T_STR) { for (int i = 0; i < TLEN(&toks[tp]); i++) VPUSH(bytes, toks[tp].u.s[i]); tp++; }
            VPUSH(bytes, 0);
            int n = ty->n >= 0 ? (int)ty->n : bytes.n;
            for (int i = 0; i < imin(n, bytes.n); i++) { rm_mem(0, 0xC6, 0, RBP, off + i); B(bytes.a[i]); }
            free(bytes.a);
            return;
        }
        if (!is_p(P1('{')) && init_elide_ok() && ty->n > 0) {
            for (int i = 0; i < ty->n; i++) {
                init_local(ty->b, off + i * ty->b->sz);
                if (i + 1 < ty->n && is_p(P1(',')) && !(toks[tp + 1].k == T_P && toks[tp + 1].u.p == P1('}'))) tp++; else break;
            }
            return;
        }
        expect(P1('{'));
        int i = 0;
        while (!is_p(P1('}'))) {
            if (is_p(P1('['))) {
                desig_range_ok = 1;
                Desig d = desig_target(ty, off);
                i = d.idx;
                int hi = desig_hi < 0 ? i : desig_hi, val = tp;
                if (ty->n >= 0 && hi >= ty->n) err("designator out of range");
                for (int q = d.off; ; q += ty->b->sz, i++) {     /* a range repeats the value */
                    tp = val;
                    if (is_p(P1('[')) || is_p(P1('.'))) init_desig_local(d.ty, q);
                    else { expect(P1('=')); init_local(d.ty, q); }
                    if (i >= hi) break;
                }
            } else {
                if (ty->n >= 0 && i >= ty->n) err("too many initializers");
                init_local(ty->b, off + i * ty->b->sz);
            }
            i++;
            if (!accept(P1(','))) break;
        }
        expect(P1('}'));
        return;
    }
    if (ty->isld) {                                 /* a long double starts like a scalar */
        int br = accept(P1('{'));
        V r0 = assign();
        if (r0.ty->isld && r0.lv) { B(0xDB); B(0x28); i_lea(RDX, RBP, off); B(0xDB); B(0x3A); }
        else {
            V v = ld(r0);
            if (v.ty->c != 1 && v.ty->c != 2) err("invalid initializer for a long double");
            conv(v.ty, &tDOUBLE);
            i_lea(RDX, RBP, off);
            ld_store_rdx();
        }
        if (br) { while (accept(P1(',')) && !is_p(P1('}'))) assign(); expect(P1('}')); }
        return;
    }
    if (ty->cx) {                                   /* a complex starts like a scalar: its value (a real or a complex), with or without braces */
        int br = accept(P1('{'));
        V v = ld(assign());
        int P = alloc(16, 8), es = ty->cx == 2 ? 8 : 4;
        cx_to_pair(v, P);
        for (int q = 0; q < 2; q++) {
            i_ld(RAX, RBP, P + 8 * q, LD_Q);
            if (ty->cx == 1) conv(&tDOUBLE, &tFLOAT);
            i_st(RBP, off + es * q, RAX, es);
        }
        if (br) { while (accept(P1(',')) && !is_p(P1('}'))) assign(); expect(P1('}')); }       /* GCC: more elements than one are excess (a warning) */
        return;
    }
    if (ty->k == K_STRUCT) {
        if (!is_p(P1('{')) && init_elide_ok()) {
            for (int i = 0; i < ty->nmem; i++) {
                init_local(ty->mem[i].ty, off + ty->mem[i].off);
                if (ty->isunion) break;
                if (i + 1 < ty->nmem && is_p(P1(',')) && !(toks[tp + 1].k == T_P && toks[tp + 1].u.p == P1('}'))) tp++; else break;
            }
            return;
        }
        if (!is_p(P1('{'))) {
            ld(assign());
            i_mov_rr(RSI, RAX);
            i_lea(RDI, RBP, off);
            i_copy(ty->sz);
            return;
        }
        expect(P1('{'));
        int i = 0;
        while (!is_p(P1('}'))) {
            if (is_p(P1('.'))) {
                Desig d = desig_target(ty, off);
                i = d.idx;
                if (is_p(P1('[')) || is_p(P1('.'))) init_desig_local(d.ty, d.off);
                else { expect(P1('=')); init_local(d.ty, d.off); }
            } else {
                if (i >= ty->nmem) err("too many initializers");
                Member *m = &ty->mem[i];
                init_local(m->ty, off + m->off);
            }
            i++;
            if (ty->isunion || !accept(P1(','))) { accept(P1(',')); break; }
        }
        expect(P1('}'));
        return;
    }
    if (accept(P1('{'))) {
        init_local(ty, off);
        accept(P1(','));
        expect(P1('}'));
        return;
    }
    V v = ld(assign());
    conv(v.ty, ty);
    if (ty->bw > 0) { i_lea(RDX, RBP, off); bf_store(ty); return; }       /* a bit-field: merge into its unit */
    i_st(RBP, off, RAX, ty->sz);
}
static void init_desig_local(Type *ty, int off) {
    Desig d = desig_target(ty, off);
    if (is_p(P1('[')) || is_p(P1('.'))) init_desig_local(d.ty, d.off);
    else { expect(P1('=')); init_local(d.ty, d.off); }
}

/* a floating constant expression in a static initializer: + - * / ( ) unary signs, casts, numbers, integer constants */
static double fc_add(void);
static double fc_prim(void) {
    if (accept(P1('-'))) return -fc_prim();
    if (accept(P1('+'))) return fc_prim();
    if (is_p(P1('(')) && !type_start_at(tp + 1)) { tp++; double v = fc_add(); expect(P1(')')); return v; }
    if (is_p(P1('(')) && type_start_at(tp + 1)) {
        tp++; Type *ct = type_name(); expect(P1(')'));
        double v = fc_prim();
        if (ct->k == K_FLOAT) v = (double)(float)v;
        else if (ct->c == 1) v = (double)(i64)v;
        return v;
    }
    Tok *ft = &toks[tp];
    if (ft->k == T_FLT) { tp++; return ft->u.d; }
    if (ft->k == T_NUM) { tp++; return (double)ft->u.v; }
    return (double)cx_num(cx_primary());
}
static double fc_mul(void) {
    double v = fc_prim();
    for (;;) {
        if (accept(P1('*'))) v *= fc_prim();
        else if (accept(P1('/'))) v /= fc_prim();
        else return v;
    }
}
static double fc_add(void) {
    double v = fc_mul();
    for (;;) {
        if (accept(P1('+'))) v += fc_mul();
        else if (accept(P1('-'))) v -= fc_mul();
        else return v;
    }
}
/* a constant complex expression: sums and products of real and imaginary constants, as in 1.0 + 2.0*I */
static void cc_add(double *re, double *im);
static void cc_prim(double *re, double *im) {
    if (accept(P1('-'))) { cc_prim(re, im); *re = -*re; *im = -*im; return; }
    if (accept(P1('+'))) { cc_prim(re, im); return; }
    if (is_p(P1('(')) && !type_start_at(tp + 1)) { tp++; cc_add(re, im); expect(P1(')')); return; }
    if (is_p(P1('(')) && type_start_at(tp + 1)) { tp++; type_name(); expect(P1(')')); cc_prim(re, im); return; }
    if (toks[tp].k == T_FLT && toks[tp].im) { *re = 0; *im = toks[tp++].u.d; return; }
    *re = fc_prim(); *im = 0;
}
static void cc_mul(double *re, double *im) {
    cc_prim(re, im);
    for (;;) {
        double b, d;
        if (accept(P1('*'))) { cc_prim(&b, &d); double r2 = *re * b - *im * d; *im = *re * d + *im * b; *re = r2; }
        else if (accept(P1('/'))) { cc_prim(&b, &d); double den = b * b + d * d, r2 = (*re * b + *im * d) / den; *im = (*im * b - *re * d) / den; *re = r2; }
        else return;
    }
}
static void cc_add(double *re, double *im) {
    cc_mul(re, im);
    for (;;) {
        double b, d;
        if (accept(P1('+'))) { cc_mul(&b, &d); *re += b; *im += d; }
        else if (accept(P1('-'))) { cc_mul(&b, &d); *re -= b; *im -= d; }
        else return;
    }
}
static void init_data(Type *ty, int pos);
static void init_desig_data(Type *ty, int pos) {
    Desig d = desig_target(ty, pos);
    if (is_p(P1('[')) || is_p(P1('.'))) init_desig_data(d.ty, d.off);
    else { expect(P1('=')); init_data(d.ty, d.off); }
}
static void init_data_top(Type *ty) {
    int start = dlen;
    init_data(ty, start);
    dext(start + imax(ty->sz, 1));
}
/* define a global object: `= init` follows when has_init; an all-zero object without addresses moves to .bss */
static void data_object(Id *label, Type *ty, int has_init, int extra_al) {
    int al = imax(imax(ty->al, extra_al), 1), sz = imax(ty->sz, 1);
    if (!has_init && al <= 4096) { bss_def(label, al, sz); return; }
    if (has_init && al <= 4096) {                         /* `= {0}`, `= {}` and `= 0`: straight to .bss, no bytes made first */
        int q = tp, br = toks[q].k == T_P && toks[q].u.p == '{';
        if (br) q++;
        int nelem = 0;
        if (toks[q].k == T_NUM && toks[q].u.v == 0 && !toks[q].lg) q++, nelem = 1;
        else if (!br) q = -1;
        if (q >= 0 && br && toks[q].k == T_P && toks[q].u.p == ',') q++;
        if (q >= 0 && br) { if (toks[q].k == T_P && toks[q].u.p == '}') q++; else q = -1; }
        if (q >= 0 && toks[q].k == T_P && (toks[q].u.p == ';' || toks[q].u.p == ',')) {
            if (ty->k == K_ARR && ty->n < 0) {      /* `T a[] = {0};`: the initializer gives the length */
                ty->n = nelem; ty->sz = nelem * ty->b->sz; sz = imax(ty->sz, 1);
            }
            tp = q; bss_def(label, al, sz); return;
        }
    }
    dlabel(label, al);
    if (!has_init) { dzero(sz); return; }
    int start = dlen, nf = dfix.n;
    init_data_top(ty);
    if (al <= 4096 && dfix.n == nf && dlen == start + sz) {
        int z = 1;
        for (int i = start; i < dlen && i < dreal && z; i++) if (dbytes[i]) z = 0;
        if (z) { dlen = start; if (dreal > dlen) dreal = dlen; dobj.n--; bss_def(label, al, sz); }
    }
}
static void init_data(Type *ty, int pos) {
    if (ty->k == K_ARR) {
        if (braced_string(ty)) { tp++; init_data(ty, pos); accept(P1(',')); expect(P1('}')); return; }
        if (toks[tp].k == T_STR && STRW(&toks[tp]) > 1 && ty->b->sz == STRW(&toks[tp])) {
            int w = STRW(&toks[tp]);
            VEC(u8) bytes = {0};
            while (toks[tp].k == T_STR) { for (int i = 0; i < TLEN(&toks[tp]); i++) VPUSH(bytes, toks[tp].u.s[i]); tp++; }
            for (int z = 0; z < w; z++) VPUSH(bytes, 0);
            int units = bytes.n / w, n = ty->n >= 0 ? (int)ty->n : units;
            for (int i = 0; i < n; i++) {
                u32 v = 0; if (i < units) for (int z = 0; z < w; z++) v |= (u32)bytes.a[i * w + z] << (8 * z);
                dput(pos + i * w, v, w);
            }
            if (ty->n < 0) { ty->n = n; ty->sz = n * w; }
            free(bytes.a);
            return;
        }
        if (toks[tp].k == T_STR && ty->b->k == K_CHAR) {
            VEC(u8) bytes = {0};
            while (toks[tp].k == T_STR) { for (int i = 0; i < TLEN(&toks[tp]); i++) VPUSH(bytes, toks[tp].u.s[i]); tp++; }
            VPUSH(bytes, 0);
            int n = ty->n >= 0 ? (int)ty->n : bytes.n;
            for (int i = 0; i < n; i++) dput(pos + i, i < bytes.n ? bytes.a[i] : 0, 1);
            if (ty->n < 0) { ty->n = n; ty->sz = n; }
            free(bytes.a);
            return;
        }
        expect(P1('{'));
        int i = 0, mx = 0;
        while (!is_p(P1('}'))) {
            if (is_p(P1('['))) {
                desig_range_ok = 1;
                Desig d = desig_target(ty, pos);
                i = d.idx;
                int hi = desig_hi < 0 ? i : desig_hi, val = tp;
                for (int q = d.off; ; q += ty->b->sz, i++) {     /* a range repeats the value */
                    tp = val;
                    if (is_p(P1('[')) || is_p(P1('.'))) init_desig_data(d.ty, q);
                    else { expect(P1('=')); init_data(d.ty, q); }
                    if (i >= hi) break;
                }
            } else {
                if (ty->n >= 0 && i >= ty->n) err("too many initializers");
                init_data(ty->b, pos + i * ty->b->sz);
            }
            i++;
            if (i > mx) mx = i;
            if (!accept(P1(','))) break;
        }
        expect(P1('}'));
        if (ty->n < 0) { ty->n = mx; ty->sz = mx * ty->b->sz; }
        dext(pos + ty->sz);
        return;
    }
    if (ty->isld) {
        int br = accept(P1('{'));
        double dv = fc_add();
        u64 b = f64_bits(dv), m = b & 0xFFFFFFFFFFFFFULL;
        int ex = (int)((b >> 52) & 0x7FF), sg = (int)(b >> 63);
        u64 mant = 0; int e80 = 0;
        if (ex == 0x7FF) { e80 = 0x7FFF; mant = (1ULL << 63) | (m << 11); }
        else if (ex == 0) {
            if (m) { int sh = 0; while (!(m & (1ULL << 52))) { m <<= 1; sh++; } e80 = 1 - 1023 + 16383 - sh; mant = m << 11; }
        } else { e80 = ex - 1023 + 16383; mant = (1ULL << 63) | (m << 11); }
        dput(pos, (i64)mant, 8);
        dput(pos + 8, e80 | (sg << 15), 2);
        dext(pos + 16);
        if (br) { while (accept(P1(',')) && !is_p(P1('}'))) fc_add(); expect(P1('}')); }
        return;
    }
    if (ty->cx) {
        int br = accept(P1('{'));
        double fv, fi;
        cc_add(&fv, &fi);
        if (ty->cx == 2) { dput(pos, f64_bits(fv), 8); dput(pos + 8, f64_bits(fi), 8); } else { dput(pos, f32_bits(fv), 4); dput(pos + 4, f32_bits(fi), 4); }
        dext(pos + ty->sz);
        if (br) { while (accept(P1(',')) && !is_p(P1('}'))) fc_add(); expect(P1('}')); }
        return;
    }
    if (ty->k == K_STRUCT) {
        expect(P1('{'));
        int i = 0;
        while (!is_p(P1('}'))) {
            if (is_p(P1('.'))) {
                Desig d = desig_target(ty, pos);
                i = d.idx;
                if (is_p(P1('[')) || is_p(P1('.'))) init_desig_data(d.ty, d.off);
                else { expect(P1('=')); init_data(d.ty, d.off); }
            } else {
                if (i >= ty->nmem) err("too many initializers");
                Member *m = &ty->mem[i];
                init_data(m->ty, pos + m->off);
            }
            i++;
            if (ty->isunion || !accept(P1(','))) { accept(P1(',')); break; }
        }
        expect(P1('}'));
        dext(pos + ty->sz);
        return;
    }
    if (accept(P1('{'))) {
        init_data(ty, pos);
        accept(P1(','));
        expect(P1('}'));
        return;
    }
    if (ty->c == 2) {
        double fv = fc_add();
        if (ty->k == K_DOUBLE) dput(pos, f64_bits(fv), 8);
        else dput(pos, f32_bits(fv), 4);
        return;
    }
    int flt = 0;                        /* static int n = 0.25*100;  the constant is computed in floating point */
    if (ty->c == 1)
        for (int k = tp, d = 0; toks[k].k != T_EOF; k++) {
            if (toks[k].k == T_FLT) { flt = 1; break; }
            if (toks[k].k != T_P) continue;
            int u = toks[k].u.p;
            if (u == P1('(') || u == P1('[') || u == P1('{')) d++;
            else if (u == P1(')') || u == P1(']') || u == P1('}')) { if (--d < 0) break; }
            else if (!d && (u == P1(',') || u == P1(';'))) break;
        }
    CV v = flt ? cvu((i64)fc_add(), 0) : const_expr();
    if (v.lbl) {
        Fix f = {pos, v.lbl, 0, v.v};
        VPUSH(dfix, f);
        dext(pos + 8);
        return;
    }
    if (ty->bw > 0) {                                   /* a bit-field: merge into the bytes of its unit that are already there */
        u64 old = 0, mask = ty->bw >= 64 ? ~0ULL : (1ULL << ty->bw) - 1;
        dext(pos + ty->sz);
        for (int k = 0; k < ty->sz; k++) old |= (u64)(pos + k < dreal ? dbytes[pos + k] : 0) << (8 * k);
        old = (old & ~(mask << ty->bs)) | (((u64)v.v & mask) << ty->bs);
        dput(pos, (i64)old, ty->sz);
        return;
    }
    if (IS128(ty)) { dput(pos, v.v, 8); dput(pos + 8, ty->un || !v.un ? (v.v < 0 && !ty->un && !v.un ? -1 : 0) : 0, 8); return; }      /* the high half is the sign of the 64-bit constant */
    dput(pos, v.v, ty->sz);
}


/* ---------------------------------------------------------------- inline assembly: a small Intel-syntax x86-64 assembler */
typedef struct { int kind, reg, size; int base, index, scale; i64 disp; Id *sym; int rip; char ln[24]; } AOp;   /* kind: 1 register, 2 immediate, 3 memory, 4 a bare symbol; rip: [rip + sym + disp] */
static const char *const R64N[] = {"rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15"};
static const char *const R32N[] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi", "r8d", "r9d", "r10d", "r11d", "r12d", "r13d", "r14d", "r15d"};
static const char *const R16N[] = {"ax", "cx", "dx", "bx", "sp", "bp", "si", "di", "r8w", "r9w", "r10w", "r11w", "r12w", "r13w", "r14w", "r15w"};
static const char *const R8N[] = {"al", "cl", "dl", "bl", "spl", "bpl", "sil", "dil", "r8b", "r9b", "r10b", "r11b", "r12b", "r13b", "r14b", "r15b"};
static int asm_line;
static void aerr(const char *what, const char *tx) { fail(asm_line, "asm: %s: %s", what, tx); }
static int reg_lookup(const char *w, int *size) {
    if ((w[0] == 'x' || w[0] == 'y') && w[1] == 'm' && w[2] == 'm' && w[3] >= '0' && w[3] <= '9') {
        int n = atoi(w + 3);
        if (n < 16 && (w[4] == 0 || (w[4] >= '0' && w[4] <= '9' && w[5] == 0))) { *size = w[0] == 'x' ? 16 : 32; return n; }
    }
    for (int i = 0; i < 16; i++) {
        if (!strcmp(w, R64N[i])) { *size = 8; return i; }
        if (!strcmp(w, R32N[i])) { *size = 4; return i; }
        if (!strcmp(w, R16N[i])) { *size = 2; return i; }
        if (!strcmp(w, R8N[i])) { *size = 1; return i; }
    }
    return -1;
}
static const char *askip(const char *p) { while (*p == ' ' || *p == '\t') p++; return p; }
static const char *a_number(const char *p, i64 *v) {
    char *e;
    *v = (i64)strtoull(p, &e, 0);
    return e;
}
static int a_word(const char **pp, char *buf, int cap) {
    const char *p = askip(*pp);
    int n = 0;
    while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_') { if (n < cap - 1) buf[n++] = (char)((*p >= 'A' && *p <= 'Z') ? *p + 32 : *p); p++; }
    buf[n] = 0;
    *pp = p;
    return n;
}
static int a_ident_len(const char *p);
/* labels inside one asm statement:  name:  and the numeric 1: with 1f / 1b; jumps to them are always rel32 and patched when the statement ends */
typedef struct { char name[32]; int pos; } ALab;
typedef struct { int pos, nd, rel8; char name[32]; } AFix;
static char ashort[64];             /* jump number i is emitted in its short form (decided by relaxation) */
static ALab alabs[64]; static AFix afixs[64]; static int nalabs, nafixs;
static const char *asm_text;
static int a_is_label(const char *p, int n) {          /* is  name  defined as a label by the statement being assembled? */
    for (const char *t = asm_text; t && *t; t++) {
        if ((t == asm_text || t[-1] == '\n' || t[-1] == ';' || t[-1] == ' ' || t[-1] == '\t') && !strncmp(t, p, (size_t)n) && !a_ident_len(t + n)) {
            const char *q = t + n;
            while (*q == ' ' || *q == '\t') q++;
            if (*q == ':') return 1;
        }
    }
    return 0;
}
static void a_label_def(const char *name, int n) {
    if (nalabs >= 64 || n >= 32) aerr("too many labels", name);
    memcpy(alabs[nalabs].name, name, (size_t)n); alabs[nalabs].name[n] = 0; alabs[nalabs++].pos = cpos();
}
static void a_jump_local(const char *name, int rel8) {  /* the rel32 (or rel8) field is at the end of what was just emitted */
    if (nafixs >= 64) aerr("too many jumps", name);
    AFix *f = &afixs[nafixs++];
    f->pos = cpos(); f->nd = nalabs; f->rel8 = rel8;
    { size_t l = strlen(name); if (l > 31) l = 31; memcpy(f->name, name, l); f->name[l] = 0; }
    if (rel8) B(0); else B4(0);
}
static int a_patch_labels(int final) {                  /* final = 0: only look for long jumps that would fit a rel8; returns how many */
    int again = 0;
    for (int i = 0; i < nafixs; i++) {
        AFix *f = &afixs[i];
        int len = (int)strlen(f->name), dir = f->name[len - 1];
        char key[32];
        int isnum = f->name[0] >= '0' && f->name[0] <= '9' && (dir == 'f' || dir == 'b');
        memcpy(key, f->name, (size_t)len + 1);
        if (isnum) key[len - 1] = 0;
        int t = -1;
        if (isnum && dir == 'b') { for (int k = f->nd - 1; k >= 0; k--) if (!strcmp(alabs[k].name, key)) { t = k; break; } }
        else if (isnum) { for (int k = f->nd; k < nalabs; k++) if (!strcmp(alabs[k].name, key)) { t = k; break; } }
        else for (int k = 0; k < nalabs; k++) if (!strcmp(alabs[k].name, key)) { t = k; break; }
        if (t < 0) aerr("undefined label", f->name);
        if (!final) {
            int d = alabs[t].pos - (f->pos + 4);
            if (!f->rel8 && i < 64 && !ashort[i] && d >= -120 && d <= 120) { ashort[i] = 1; again++; }
            continue;
        }
        if (f->rel8) {
            int d = alabs[t].pos - (f->pos + 1);
            if (d < -128 || d > 127) aerr("jump out of range (rel8)", f->name);
            code[f->pos] = (u8)d;
        } else put32(code, f->pos, alabs[t].pos - (f->pos + 4));
    }
    if (final) nalabs = nafixs = 0;
    return again;
}
/* a symbol named in inline asm: a function or a global the C code knows, else a function of that name */
static Id *a_symbol(const char *s, int n) {
    Id *id = intern(s, n);
    Sym *sy = id->sym;
    if (sy && (sy->kind == SK_FUNC || sy->kind == SK_GLOBAL)) return sy->label;
    if (sy) aerr("not a function or global variable", id->s);
    return lab_f(id);
}
static int a_ident_len(const char *p) {
    int n = 0;
    while ((p[n] >= 'a' && p[n] <= 'z') || (p[n] >= 'A' && p[n] <= 'Z') || (p[n] >= '0' && p[n] <= '9') || p[n] == '_' || p[n] == '.' || p[n] == '$') n++;
    return n;
}
static void a_operand(const char **pp, AOp *o, int *szhint) {
    const char *p = askip(*pp);
    char w[32];
    memset(o, 0, sizeof *o);
    o->base = o->index = -1; o->scale = 1;
    *szhint = 0;
    for (;;) {                          /* size keywords: byte / word / dword / qword [ptr] */
        const char *q = p;
        if (!a_word(&q, w, sizeof w)) break;
        int sz = !strcmp(w, "byte") ? 1 : !strcmp(w, "word") ? 2 : !strcmp(w, "dword") ? 4 : !strcmp(w, "qword") ? 8 : 0;
        if (!sz) break;
        *szhint = sz;
        p = askip(q);
        q = p;
        if (a_word(&q, w, sizeof w) && !strcmp(w, "ptr")) p = askip(q);
    }
    if (*p == '[') {
        p++;
        o->kind = 3;
        int sign = 1;
        for (;;) {
            p = askip(p);
            if (*p == ']') { p++; break; }
            if (*p == '+') { sign = 1; p++; continue; }
            if (*p == '-') { sign = -1; p++; continue; }
            if ((*p >= '0' && *p <= '9')) { i64 v; p = a_number(p, &v); p = askip(p); if (*p == '*') { /* scale first: 4*rax */ p++; p = askip(p); const char *q = p; int sz; a_word(&q, w, sizeof w); int r = reg_lookup(w, &sz); if (r < 0) aerr("bad index", w); o->index = r; o->scale = (int)v; p = q; } else o->disp += sign * v; sign = 1; continue; }
            const char *q = p;
            if (!a_word(&q, w, sizeof w)) aerr("bad address", p);
            int sz, r = reg_lookup(w, &sz);
            if (r < 0 && !strcmp(w, "rip")) { o->rip = 1; p = askip(q); sign = 1; continue; }
            if (r < 0) {                                        /* [rip + symbol + 8] */
                int n = a_ident_len(p);
                if (!n || o->sym) aerr("unknown register in address", w);
                o->sym = a_symbol(p, n);
                p = askip(p + n); sign = 1; continue;
            }
            p = askip(q);
            if (*p == '*') { p++; i64 v; p = a_number(askip(p), &v); o->index = r; o->scale = (int)v; }
            else if (o->base < 0) o->base = r; else if (o->index < 0) o->index = r; else aerr("too many registers in address", p);
            sign = 1;
        }
        if (o->sym && !o->rip) aerr("a symbol in an address needs rip", p);
        if (o->rip && o->base >= 0) aerr("rip cannot be combined with a register", p);
        *pp = p;
        return;
    }
    if ((*p >= '0' && *p <= '9') || *p == '-' || *p == '+') {
        i64 v; int neg = 0;
        if (*p == '-') { neg = 1; p++; } else if (*p == '+') p++;
        const char *st = p;
        p = a_number(p, &v);
        if (!neg && st[0] >= '0' && st[0] <= '9' && !(st[1] == 'x' || st[1] == 'X') && (*p == 'f' || *p == 'b') && !a_ident_len(p + 1) && p - st < 20) {     /* 1f, 1b: the next or the previous  1:  */
            memcpy(o->ln, st, (size_t)(p - st + 1)); o->ln[p - st + 1] = 0;
            o->kind = 4; *pp = p + 1;
            return;
        }
        o->kind = 2; o->disp = neg ? -v : v;
        *pp = p;
        return;
    }
    const char *q = p;
    if (!a_word(&q, w, sizeof w)) aerr("bad operand", p);
    int sz, r = reg_lookup(w, &sz);
    if (r < 0) {                                                /* a symbol: sym, or sym[rip] */
        int n = a_ident_len(p);
        if (!n) aerr("unknown register", w);
        if (a_is_label(p, n)) { memcpy(o->ln, p, (size_t)(n < 23 ? n : 23)); o->ln[n < 23 ? n : 23] = 0; o->kind = 4; *pp = askip(p + n); return; }
        o->kind = 4; o->sym = a_symbol(p, n);
        p = askip(p + n);
        if (*p == '[') {
            const char *t = askip(p + 1); char rw[8]; const char *t2 = t;
            if (a_word(&t2, rw, sizeof rw) && !strcmp(rw, "rip") && *askip(t2) == ']') { o->kind = 3; o->rip = 1; p = askip(t2) + 1; }
        }
        *pp = p;
        return;
    }
    o->kind = 1; o->reg = r; o->size = sz;
    *pp = q;
}
static void a_rex(int w, int reg, int rm, int idx, int force) {
    int v = (w ? 8 : 0) | (reg >= 8 ? 4 : 0) | (idx >= 8 ? 2 : 0) | (rm >= 8 ? 1 : 0);
    if (v || force) B(0x40 | v);
}
static void a_modrm_tail(int reg, const AOp *rm);
/* prefixes + opcode + modrm (+ sib, disp) for  op reg, rm   (rm a register or memory operand) */
static void a_modrm(int size, int op, int reg, const AOp *rm, int byte_regs) {
    int force = byte_regs && ((size == 1 && reg >= 4 && reg < 8 && 0) || 0);
    (void)force;
    if (size == 2) B(0x66);
    int rmr = rm->kind == 1 ? rm->reg : rm->base;
    int need_rex_byte = 0;
    if (size == 1 && ((rm->kind == 1 && rm->reg >= 4 && rm->reg < 8) || (reg >= 4 && reg < 8 && byte_regs))) need_rex_byte = 1;
    a_rex(size == 8, reg, rmr < 0 ? 0 : rmr, rm->kind == 3 ? rm->index : 0, need_rex_byte);
    if (op > 255) B(op >> 8);
    B(op & 255);
    a_modrm_tail(reg, rm);
}
static void a_modrm_tail(int reg, const AOp *rm) {
    if (rm->kind == 1) { B(0xC0 | ((reg & 7) << 3) | (rm->reg & 7)); return; }
    i64 d = rm->disp;
    if (rm->rip) {
        B(((reg & 7) << 3) | 5);
        if (rm->sym) { Fix f = {cpos(), rm->sym, 3, d}; VPUSH(fixs, f); B4(0); }
        else B4(d);
        return;
    }
    if (rm->base < 0 && rm->index < 0) { B(((reg & 7) << 3) | 4); B(0x25); B4(d); return; }
    if (rm->index >= 0 || (rm->base & 7) == 4 || rm->base < 0) {
        int mod = rm->base < 0 ? 0 : (d == 0 && (rm->base & 7) != 5) ? 0 : (d >= -128 && d <= 127) ? 1 : 2;
        B((mod << 6) | ((reg & 7) << 3) | 4);
        int ss = rm->scale == 8 ? 3 : rm->scale == 4 ? 2 : rm->scale == 2 ? 1 : 0;
        B((ss << 6) | (((rm->index < 0 ? 4 : rm->index) & 7) << 3) | ((rm->base < 0 ? 5 : rm->base) & 7));
        if (rm->base < 0) B4(d); else if (mod == 1) B((int)(d & 255)); else if (mod == 2) B4(d);
        return;
    }
    modrm_tail(reg, rm->base, d);
}
static int cc_of(const char *s) {
    static const char *const nm[] = {"o", "no", "b", "ae", "e", "ne", "be", "a", "s", "ns", "p", "np", "l", "ge", "le", "g"};
    static const char *const al[] = {"", "", "c", "nb", "z", "nz", "na", "nbe", "", "", "pe", "po", "nge", "nl", "ng", "nle"};
    for (int i = 0; i < 16; i++) if (!strcmp(s, nm[i]) || (*al[i] && !strcmp(s, al[i]))) return i;
    return -1;
}

/* ---- AVX / AVX2 (VEX encoding) ---- */
enum { VX3 = 1, VXIMM = 2, VXREV = 4, VXL1 = 8 };
static const struct { const char *nm; unsigned char pp, map, op, w, fl, st; } VXT[] = {
    {"vmovups", 0, 1, 0x10, 0, 0, 0x11}, {"vmovupd", 1, 1, 0x10, 0, 0, 0x11}, {"vmovaps", 0, 1, 0x28, 0, 0, 0x29}, {"vmovapd", 1, 1, 0x28, 0, 0, 0x29},
    {"vmovdqu", 2, 1, 0x6F, 0, 0, 0x7F}, {"vmovdqa", 1, 1, 0x6F, 0, 0, 0x7F}, {"vmovntdq", 1, 1, 0xE7, 0, VXREV, 0}, {"vmovntps", 0, 1, 0x2B, 0, VXREV, 0},
    {"vaddps", 0, 1, 0x58, 0, VX3, 0}, {"vaddpd", 1, 1, 0x58, 0, VX3, 0}, {"vaddss", 2, 1, 0x58, 0, VX3, 0}, {"vaddsd", 3, 1, 0x58, 0, VX3, 0},
    {"vsubps", 0, 1, 0x5C, 0, VX3, 0}, {"vsubpd", 1, 1, 0x5C, 0, VX3, 0}, {"vsubss", 2, 1, 0x5C, 0, VX3, 0}, {"vsubsd", 3, 1, 0x5C, 0, VX3, 0},
    {"vmulps", 0, 1, 0x59, 0, VX3, 0}, {"vmulpd", 1, 1, 0x59, 0, VX3, 0}, {"vmulss", 2, 1, 0x59, 0, VX3, 0}, {"vmulsd", 3, 1, 0x59, 0, VX3, 0},
    {"vdivps", 0, 1, 0x5E, 0, VX3, 0}, {"vdivpd", 1, 1, 0x5E, 0, VX3, 0}, {"vdivss", 2, 1, 0x5E, 0, VX3, 0}, {"vdivsd", 3, 1, 0x5E, 0, VX3, 0},
    {"vmaxps", 0, 1, 0x5F, 0, VX3, 0}, {"vmaxpd", 1, 1, 0x5F, 0, VX3, 0}, {"vminps", 0, 1, 0x5D, 0, VX3, 0}, {"vminpd", 1, 1, 0x5D, 0, VX3, 0},
    {"vandps", 0, 1, 0x54, 0, VX3, 0}, {"vandpd", 1, 1, 0x54, 0, VX3, 0}, {"vorps", 0, 1, 0x56, 0, VX3, 0}, {"vxorps", 0, 1, 0x57, 0, VX3, 0}, {"vxorpd", 1, 1, 0x57, 0, VX3, 0},
    {"vsqrtps", 0, 1, 0x51, 0, 0, 0}, {"vsqrtpd", 1, 1, 0x51, 0, 0, 0}, {"vhaddps", 3, 1, 0x7C, 0, VX3, 0}, {"vhaddpd", 1, 1, 0x7C, 0, VX3, 0},
    {"vpaddb", 1, 1, 0xFC, 0, VX3, 0}, {"vpaddw", 1, 1, 0xFD, 0, VX3, 0}, {"vpaddd", 1, 1, 0xFE, 0, VX3, 0}, {"vpaddq", 1, 1, 0xD4, 0, VX3, 0},
    {"vpsubb", 1, 1, 0xF8, 0, VX3, 0}, {"vpsubw", 1, 1, 0xF9, 0, VX3, 0}, {"vpsubd", 1, 1, 0xFA, 0, VX3, 0}, {"vpsubq", 1, 1, 0xFB, 0, VX3, 0},
    {"vpmulld", 1, 2, 0x40, 0, VX3, 0}, {"vpmullw", 1, 1, 0xD5, 0, VX3, 0}, {"vpmuludq", 1, 1, 0xF4, 0, VX3, 0},
    {"vpand", 1, 1, 0xDB, 0, VX3, 0}, {"vpandn", 1, 1, 0xDF, 0, VX3, 0}, {"vpor", 1, 1, 0xEB, 0, VX3, 0}, {"vpxor", 1, 1, 0xEF, 0, VX3, 0},
    {"vpmaxsd", 1, 2, 0x3D, 0, VX3, 0}, {"vpminsd", 1, 2, 0x39, 0, VX3, 0}, {"vpmaxud", 1, 2, 0x3F, 0, VX3, 0}, {"vpminud", 1, 2, 0x3B, 0, VX3, 0}, {"vpminub", 1, 1, 0xDA, 0, VX3, 0},
    {"vpcmpeqb", 1, 1, 0x74, 0, VX3, 0}, {"vpcmpeqw", 1, 1, 0x75, 0, VX3, 0}, {"vpcmpeqd", 1, 1, 0x76, 0, VX3, 0}, {"vpcmpgtd", 1, 1, 0x66, 0, VX3, 0},
    {"vpunpckldq", 1, 1, 0x62, 0, VX3, 0}, {"vpunpckhdq", 1, 1, 0x6A, 0, VX3, 0}, {"vpshufb", 1, 2, 0x00, 0, VX3, 0}, {"vpermd", 1, 2, 0x36, 0, VX3, 0}, {"vpermps", 1, 2, 0x16, 0, VX3, 0},
    {"vbroadcastss", 1, 2, 0x18, 0, 0, 0}, {"vbroadcastsd", 1, 2, 0x19, 0, 0, 0}, {"vpbroadcastd", 1, 2, 0x58, 0, 0, 0}, {"vpbroadcastq", 1, 2, 0x59, 0, 0, 0}, {"vpbroadcastb", 1, 2, 0x78, 0, 0, 0}, {"vpbroadcastw", 1, 2, 0x79, 0, 0, 0},
    {"vfmadd231ps", 1, 2, 0xB8, 0, VX3, 0}, {"vfmadd231pd", 1, 2, 0xB8, 1, VX3, 0}, {"vfmadd213ps", 1, 2, 0xA8, 0, VX3, 0}, {"vfmadd132ps", 1, 2, 0x98, 0, VX3, 0},
    {"vfmadd231ss", 1, 2, 0xB9, 0, VX3, 0}, {"vfmadd231sd", 1, 2, 0xB9, 1, VX3, 0}, {"vfnmadd231ps", 1, 2, 0xBC, 0, VX3, 0},
    {"vextractf128", 1, 3, 0x19, 0, VXREV | VXIMM | VXL1, 0}, {"vextracti128", 1, 3, 0x39, 0, VXREV | VXIMM | VXL1, 0},
    {"vinsertf128", 1, 3, 0x18, 0, VX3 | VXIMM | VXL1, 0}, {"vinserti128", 1, 3, 0x38, 0, VX3 | VXIMM | VXL1, 0},
    {"vpermq", 1, 3, 0x00, 1, VXIMM | VXL1, 0}, {"vpermpd", 1, 3, 0x01, 1, VXIMM | VXL1, 0}, {"vperm2f128", 1, 3, 0x06, 0, VX3 | VXIMM | VXL1, 0}, {"vperm2i128", 1, 3, 0x46, 0, VX3 | VXIMM | VXL1, 0},
    {"vpshufd", 1, 1, 0x70, 0, VXIMM, 0}, {"vshufps", 0, 1, 0xC6, 0, VX3 | VXIMM, 0}, {"vblendps", 1, 3, 0x0C, 0, VX3 | VXIMM, 0}, {"vpblendd", 1, 3, 0x02, 0, VX3 | VXIMM, 0},
    {"vroundps", 1, 3, 0x08, 0, VXIMM, 0}, {"vcmpps", 0, 1, 0xC2, 0, VX3 | VXIMM, 0}, {"vpalignr", 1, 3, 0x0F, 0, VX3 | VXIMM, 0},
    {"vpunpcklqdq", 1, 1, 0x6C, 0, VX3, 0}, {"vpunpckhqdq", 1, 1, 0x6D, 0, VX3, 0}, {"vmovmskps", 0, 1, 0x50, 0, 0, 0}, {"vpmovmskb", 1, 1, 0xD7, 0, 0, 0},
    {"vcvtdq2ps", 0, 1, 0x5B, 0, 0, 0}, {"vcvtps2dq", 1, 1, 0x5B, 0, 0, 0}, {"vcvttps2dq", 2, 1, 0x5B, 0, 0, 0},
};
static void a_vex(int pp, int map, int w, int l, int reg, int vvvv, const AOp *rm) {
    int rmr = rm->kind == 1 ? rm->reg : rm->base, idx = rm->kind == 3 ? rm->index : 0;
    int r = reg >= 8, x = idx >= 8, b = rmr >= 8;
    if (map == 1 && !w && !x && !b) { B(0xC5); B(((r ? 0 : 1) << 7) | ((~vvvv & 15) << 3) | (l << 2) | pp); }
    else { B(0xC4); B(((r ? 0 : 1) << 7) | ((x ? 0 : 1) << 6) | ((b ? 0 : 1) << 5) | map); B((w << 7) | ((~vvvv & 15) << 3) | (l << 2) | pp); }
}
static int asm_vex(const char *m, AOp *o, int n) {
    if (n == 3 && o[2].kind == 2) {             /* shift by an immediate: VEX.vvvv is the destination, /ext selects the shift */
        static const struct { const char *nm; unsigned char op, ext; } sh[] = {{"vpsrlw",0x71,2},{"vpsraw",0x71,4},{"vpsllw",0x71,6},{"vpsrld",0x72,2},{"vpsrad",0x72,4},{"vpslld",0x72,6},{"vpsrlq",0x73,2},{"vpsllq",0x73,6}};
        for (size_t i = 0; i < sizeof sh / sizeof *sh; i++) if (!strcmp(m, sh[i].nm)) {
            if (o[0].kind != 1 || o[1].kind != 1) aerr("bad operands", m);
            a_vex(1, 1, 0, o[0].size == 32, sh[i].ext, o[0].reg, &o[1]); B(sh[i].op); a_modrm_tail(sh[i].ext, &o[1]); B((int)(o[2].disp & 255));
            return 1;
        }
    }
    int t = -1;
    for (size_t i = 0; i < sizeof VXT / sizeof *VXT; i++) if (!strcmp(m, VXT[i].nm)) { t = (int)i; break; }
    if (t < 0) return 0;
    int fl = VXT[t].fl, imm = 0;
    if (fl & VXIMM) { if (n < 2 || o[n - 1].kind != 2) aerr("immediate expected", m); imm = (int)(o[n - 1].disp & 255); n--; }
    int l = (fl & VXL1) ? 1 : 0;
    for (int i = 0; i < n; i++) if (o[i].kind == 1 && o[i].size == 32) l = 1;
    if (!strcmp(m, "vmovmskps") || !strcmp(m, "vpmovmskb")) {          /* gpr, vec */
        if (n != 2 || o[0].kind != 1 || o[1].kind != 1) aerr("bad operands", m);
        a_vex(VXT[t].pp, VXT[t].map, 0, l, o[0].reg, 0, &o[1]);
        B(VXT[t].op); a_modrm_tail(o[0].reg, &o[1]);
        return 1;
    }
    if (fl & VXREV) {                                   /* rm = o[0] (dest), reg = o[1] */
        if (n != 2 || o[1].kind != 1) aerr("bad operands", m);
        a_vex(VXT[t].pp, VXT[t].map, VXT[t].w, l, o[1].reg, 0, &o[0]);
        B(VXT[t].op); a_modrm_tail(o[1].reg, &o[0]);
    } else if (fl & VX3) {
        if (n == 2 && !(fl & VXIMM) && o[0].kind == 1) { o[2] = o[1]; o[1] = o[0]; n = 3; }   /* "vaddps ymm0, [m]" */
        if (n != 3 || o[0].kind != 1 || o[1].kind != 1 || o[2].kind == 2) aerr("three operands expected", m);
        a_vex(VXT[t].pp, VXT[t].map, VXT[t].w, l, o[0].reg, o[1].reg, &o[2]);
        B(VXT[t].op); a_modrm_tail(o[0].reg, &o[2]);
    } else if (n == 2 && o[0].kind == 3 && VXT[t].st) {          /* store form */
        if (o[1].kind != 1) aerr("bad operands", m);
        a_vex(VXT[t].pp, VXT[t].map, VXT[t].w, l, o[1].reg, 0, &o[0]);
        B(VXT[t].st); a_modrm_tail(o[1].reg, &o[0]);
    } else {
        if (n != 2 || o[0].kind != 1 || o[1].kind == 2) aerr("two operands expected", m);
        a_vex(VXT[t].pp, VXT[t].map, VXT[t].w, l, o[0].reg, 0, &o[1]);
        B(VXT[t].op); a_modrm_tail(o[0].reg, &o[1]);
    }
    if (fl & VXIMM) B(imm);
    return 1;
}
/* ---- the SSE / SSSE3 / SSE4 / AES / SHA / PCLMUL instructions on xmm registers: prefix 0F [38|3A] op /r [ib] ---- */
static const struct { const char *nm; unsigned char pre, map, op, imm; } SSET[] = {
    {"paddb",0x66,1,0xFC,0},{"paddw",0x66,1,0xFD,0},{"paddd",0x66,1,0xFE,0},{"paddq",0x66,1,0xD4,0},{"psubb",0x66,1,0xF8,0},{"psubw",0x66,1,0xF9,0},{"psubd",0x66,1,0xFA,0},{"psubq",0x66,1,0xFB,0},
    {"paddusb",0x66,1,0xDC,0},{"paddsw",0x66,1,0xED,0},{"psubusb",0x66,1,0xD8,0},{"pmullw",0x66,1,0xD5,0},{"pmulld",0x66,2,0x40,0},{"pmulhuw",0x66,1,0xE4,0},{"pmuludq",0x66,1,0xF4,0},{"pmaddwd",0x66,1,0xF5,0},
    {"pmaddubsw",0x66,2,0x04,0},{"psadbw",0x66,1,0xF6,0},{"pavgb",0x66,1,0xE0,0},{"pcmpeqb",0x66,1,0x74,0},{"pcmpeqw",0x66,1,0x75,0},{"pcmpeqd",0x66,1,0x76,0},{"pcmpgtb",0x66,1,0x64,0},{"pcmpgtw",0x66,1,0x65,0},{"pcmpgtd",0x66,1,0x66,0},
    {"pminub",0x66,1,0xDA,0},{"pmaxub",0x66,1,0xDE,0},{"pminsw",0x66,1,0xEA,0},{"pmaxsw",0x66,1,0xEE,0},{"pminsd",0x66,2,0x39,0},{"pmaxsd",0x66,2,0x3D,0},{"pminud",0x66,2,0x3B,0},{"pmaxud",0x66,2,0x3F,0},
    {"punpcklbw",0x66,1,0x60,0},{"punpcklwd",0x66,1,0x61,0},{"punpckldq",0x66,1,0x62,0},{"punpcklqdq",0x66,1,0x6C,0},{"punpckhbw",0x66,1,0x68,0},{"punpckhwd",0x66,1,0x69,0},{"punpckhdq",0x66,1,0x6A,0},{"punpckhqdq",0x66,1,0x6D,0},
    {"packsswb",0x66,1,0x63,0},{"packssdw",0x66,1,0x6B,0},{"packuswb",0x66,1,0x67,0},{"packusdw",0x66,2,0x2B,0},{"pshufb",0x66,2,0x00,0},{"pabsd",0x66,2,0x1E,0},
    {"pxor",0x66,1,0xEF,0},{"por",0x66,1,0xEB,0},{"pand",0x66,1,0xDB,0},{"pandn",0x66,1,0xDF,0},
    {"aesenc",0x66,2,0xDC,0},{"aesenclast",0x66,2,0xDD,0},{"aesdec",0x66,2,0xDE,0},{"aesdeclast",0x66,2,0xDF,0},{"aesimc",0x66,2,0xDB,0},{"aeskeygenassist",0x66,3,0xDF,1},
    {"sha1nexte",0,2,0xC8,0},{"sha1msg1",0,2,0xC9,0},{"sha1msg2",0,2,0xCA,0},{"sha256rnds2",0,2,0xCB,0},{"sha256msg1",0,2,0xCC,0},{"sha256msg2",0,2,0xCD,0},{"sha1rnds4",0,3,0xCC,1},
    {"pshufd",0x66,1,0x70,1},{"pshuflw",0xF2,1,0x70,1},{"pshufhw",0xF3,1,0x70,1},{"pclmulqdq",0x66,3,0x44,1},{"palignr",0x66,3,0x0F,1},{"pblendw",0x66,3,0x0E,1},
    {"addps",0,1,0x58,0},{"addpd",0x66,1,0x58,0},{"subps",0,1,0x5C,0},{"subpd",0x66,1,0x5C,0},{"mulps",0,1,0x59,0},{"mulpd",0x66,1,0x59,0},{"divps",0,1,0x5E,0},{"divpd",0x66,1,0x5E,0},
    {"minps",0,1,0x5D,0},{"minpd",0x66,1,0x5D,0},{"maxps",0,1,0x5F,0},{"maxpd",0x66,1,0x5F,0},{"andps",0,1,0x54,0},{"andpd",0x66,1,0x54,0},{"orps",0,1,0x56,0},{"orpd",0x66,1,0x56,0},
    {"xorps",0,1,0x57,0},{"xorpd",0x66,1,0x57,0},{"andnps",0,1,0x55,0},{"andnpd",0x66,1,0x55,0},{"sqrtps",0,1,0x51,0},{"sqrtpd",0x66,1,0x51,0},
    {"movdqu",0xF3,1,0x6F,0},{"movdqa",0x66,1,0x6F,0},{"movups",0,1,0x10,0},{"movaps",0,1,0x28,0},{"pmovmskb",0x66,1,0xD7,0},
};
/* shifts by an immediate: 66 0F op /ext ib */
static const struct { const char *nm; unsigned char op, ext; } SSESH[] = {
    {"psrlw",0x71,2},{"psraw",0x71,4},{"psllw",0x71,6},{"psrld",0x72,2},{"psrad",0x72,4},{"pslld",0x72,6},{"psrlq",0x73,2},{"psrldq",0x73,3},{"psllq",0x73,6},{"pslldq",0x73,7},
};
static void sse_bytes(int pre, int map, int op, int reg, const AOp *rm) {
    int rmr = rm->kind == 1 ? rm->reg : rm->base, idx = rm->kind == 3 ? rm->index : 0;
    if (pre) B(pre);
    int rex = (reg >= 8) << 2 | (idx >= 8) << 1 | (rmr >= 8);
    if (rex) B(0x40 | rex);
    B(0x0F);
    if (map == 2) B(0x38); else if (map == 3) B(0x3A);
    B(op);
    a_modrm_tail(reg, rm);
}
static int asm_sse(const char *m, AOp *o, int n) {
    int x = 0;
    for (int i = 0; i < n; i++) if (o[i].kind == 1 && o[i].size == 16) x = 1;
    if (!x) return 0;
    if (n == 2 && (!strcmp(m, "movd") || !strcmp(m, "movq"))) {        /* between an xmm register and a general register or memory */
        int to = o[0].kind == 1 && o[0].size == 16, q = m[3] == 'q';
        const AOp *v = &o[!to], *g = &o[to];
        if (v->kind != 1 || v->size != 16 || g->kind == 2) aerr("bad operands", m);
        if (g->kind == 1 && g->size == 16) { if (!q) aerr("bad operands", m); sse_bytes(0xF3, 1, 0x7E, v->reg, g); return 1; }
        if (q && g->kind == 3) { sse_bytes(to ? 0xF3 : 0x66, 1, to ? 0x7E : 0xD6, v->reg, g); return 1; }
        if (g->kind == 1 && g->size != (q ? 8 : 4)) aerr("bad operand size", m);
        int rmr = g->kind == 1 ? g->reg : g->base, idx = g->kind == 3 ? g->index : 0, rex = q << 3 | (v->reg >= 8) << 2 | (idx >= 8) << 1 | (rmr >= 8);
        B(0x66); if (rex) B(0x40 | rex);
        B(0x0F); B(to ? 0x6E : 0x7E);
        a_modrm_tail(v->reg, g);
        return 1;
    }
    if (n == 2 && o[1].kind == 2) for (size_t i = 0; i < sizeof SSESH / sizeof *SSESH; i++) if (!strcmp(m, SSESH[i].nm)) {
        sse_bytes(0x66, 1, SSESH[i].op, SSESH[i].ext, &o[0]); B((int)(o[1].disp & 255)); return 1;
    }
    for (size_t i = 0; i < sizeof SSET / sizeof *SSET; i++) if (!strcmp(m, SSET[i].nm)) {
        if (SSET[i].imm && (n != 3 || o[2].kind != 2)) aerr("immediate expected", m);
        if (!SSET[i].imm && n != 2) aerr("two operands expected", m);
        if (n >= 2 && o[0].kind == 3) {      /* a store */
            int st = !strcmp(m, "movdqu") || !strcmp(m, "movdqa") ? 0x7F : !strcmp(m, "movups") ? 0x11 : !strcmp(m, "movaps") ? 0x29 : -1;
            if (st < 0 || o[1].kind != 1) aerr("bad operands", m);
            sse_bytes(SSET[i].pre, 1, st, o[1].reg, &o[0]);
            return 1;
        }
        if (o[0].kind != 1 || o[1].kind == 2) aerr("bad operands", m);
        sse_bytes(SSET[i].pre, SSET[i].map, SSET[i].op, o[0].reg, &o[1]);
        if (SSET[i].imm) B((int)(o[2].disp & 255));
        return 1;
    }
    return 0;
}
/* __lp_v_load(p), __lp_v_store(p, v) and __lp_v_<mnemonic>(a [, b] [, imm]) for every instruction of SSET / SSESH: the value is a
   copy of a with the instruction applied, as gcc's intrinsic would give it.  Result in xmm1. */
static void vec_into(V v, int x) {
    if (v.lv == 8) vmov(x, v.reg);
    else if (v.lv == 9) vmov(x, 1);
    else {
        if (!is_vec(v.ty)) err("a vector value is needed here");
        v = ld(v);
        vmem(0x6F, x, RAX, 0);
    }
}
static int vec_simple(void) {       /* the next argument is one variable: evaluating it touches no xmm register */
    return toks[tp].k == T_ID && toks[tp].u.id->sym && toks[tp + 1].k == T_P && (toks[tp + 1].u.p == P1(',') || toks[tp + 1].u.p == P1(')'));
}
/* Does the argument that starts here make no call?  Then xmm3 survives its evaluation. */
static int vec_no_call(void) {
    int d = 0;
    for (int k = tp; toks[k].k != T_EOF; k++) {
        if (toks[k].k == T_ID && (toks[k].u.id->kw == KW_ASM || (toks[k + 1].k == T_P && toks[k + 1].u.p == P1('(') && strncmp(toks[k].u.id->s, "__lp_v_", 7)))) return 0;
        if (toks[k].k != T_P) continue;
        int c = toks[k].u.p;
        if ((c == P1(')') || c == P1(']')) && toks[k + 1].k == T_P && toks[k + 1].u.p == P1('(')) return 0;
        if (c == P1('(') || c == P1('[') || c == P1('{')) d++;
        else if (c == P1(')') || c == P1(']') || c == P1('}')) { if (!d--) return 1; }
        else if (c == P1(',') && !d) return 1;
    }
    return 0;
}
static int vec_held;            /* xmm3 holds the first operand of an enclosing builtin */
static V vec_result(Type *t) { V v = mkv(t, 9); v.reg = 1; return v; }
static V vec_builtin(const char *f) {
    expect(P1('('));
    if (!strcmp(f, "load")) {
        V pv = ld(assign()); expect(P1(')'));
        if (pv.ty->k == K_PTR && is_vec(pv.ty->b)) vec_ty = pv.ty->b;         /* <immintrin.h> says which type it loads */
        if (!vec_ty) err("__lp_v_load: declare a vector variable first");
        vmem(0x6F, 1, RAX, 0);
        return vec_result(vec_ty);
    }
    if (!strcmp(f, "store")) {
        ld(assign()); i_push(RAX); expect(P1(','));
        vec_into(assign(), 1); expect(P1(')'));
        i_pop(RAX);
        vmem(0x7F, 1, RAX, 0);
        return mkv(&tVOID, 0);
    }
    int t = -1, sh = -1;
    for (size_t i = 0; i < sizeof SSET / sizeof *SSET; i++) if (!strcmp(f, SSET[i].nm)) t = (int)i;
    for (size_t i = 0; i < sizeof SSESH / sizeof *SSESH; i++) if (!strcmp(f, SSESH[i].nm)) sh = (int)i;
    if (t < 0 && sh < 0) err("unknown vector builtin __lp_v_%s", f);
    int unary = t >= 0 && (!strcmp(f, "pshufd") || !strcmp(f, "pshuflw") || !strcmp(f, "pshufhw") || !strcmp(f, "aeskeygenassist") || !strcmp(f, "aesimc") || !strcmp(f, "pabsd") || !strncmp(f, "sqrt", 4));
    V a = assign();
    Type *ty = a.ty;
    AOp o;
    memset(&o, 0, sizeof o);
    o.kind = 1; o.size = 16; o.reg = 1;
    if (sh >= 0) {                              /* shift by an immediate */
        vec_into(a, 1);
        expect(P1(','));
        i64 n = const_int(); expect(P1(')'));
        sse_bytes(0x66, 1, SSESH[sh].op, SSESH[sh].ext, &o); B((int)(n & 255));
        return vec_result(ty);
    }
    if (unary) {
        if (a.lv == 8) o.reg = a.reg; else vec_into(a, 1);
        i64 n = 0;
        if (SSET[t].imm) { expect(P1(',')); n = const_int(); }
        expect(P1(')'));
        sse_bytes(SSET[t].pre, SSET[t].map, SSET[t].op, 1, &o);
        if (SSET[t].imm) B((int)(n & 255));
        return vec_result(ty);
    }
    expect(P1(','));
    int slot = 0, held = 0, outer = vec_held;
    if (a.lv != 8) {
        vec_into(a, 1);
        if (!vec_simple()) {                    /* the second operand may use xmm1: keep the first one elsewhere */
            if (!vec_held && strcmp(f, "sha256rnds2") && vec_no_call()) { vmov(3, 1); held = vec_held = 1; }
            else { slot = alloc(16, 16); vmem(0x7F, 1, RBP, slot); }
        }
    }
    V b = assign();
    int k = 0, kslot = 0;
    if (b.lv == 8) o.reg = b.reg; else { vec_into(b, 2); o.reg = 2; }
    i64 n = 0;
    if (!strcmp(f, "sha256rnds2")) {            /* a third vector, implicitly xmm0 */
        expect(P1(','));
        if (o.reg == 2) { kslot = alloc(16, 16); vmem(0x7F, 2, RBP, kslot); }
        vec_into(assign(), 0); k = 1;
        if (kslot) vmem(0x6F, 2, RBP, kslot);
    } else if (SSET[t].imm) { expect(P1(',')); n = const_int(); }
    expect(P1(')'));
    (void)k;
    if (a.lv == 8) vmov(1, a.reg); else if (slot) vmem(0x6F, 1, RBP, slot); else if (held) vmov(1, 3);
    vec_held = outer;
    sse_bytes(SSET[t].pre, SSET[t].map, SSET[t].op, 1, &o);
    if (SSET[t].imm) B((int)(n & 255));
    return vec_result(ty);
}
static void asm_insn_x(const char *line) {
    const char *p = askip(line);
    { int ln = a_ident_len(p); if (ln) { const char *q = askip(p + ln); if (*q == ':') { a_label_def(p, ln); p = askip(q + 1); } } }
    char m[32];
    if (!a_word(&p, m, sizeof m)) return;
    if (!strcmp(m, "lock")) { B(0xF0); asm_insn_x(p); return; }
    if (!strcmp(m, "rep") || !strcmp(m, "repe") || !strcmp(m, "repz") || !strcmp(m, "repne") || !strcmp(m, "repnz")) { B(!strncmp(m, "repn", 4) ? 0xF2 : 0xF3); asm_insn_x(p); return; }
    AOp o[4];                                        /* four: VEX dst, src1, src2, imm8 */
    int hint[4] = {0}, n = 0;
    p = askip(p);
    while (*p && n < 4) {
        a_operand(&p, &o[n], &hint[n]);
        n++;
        p = askip(p);
        if (*p == ',') p++; else break;
    }
    p = askip(p);
    if (*p && *p != '#') aerr("junk after operands", p);
    { static const struct { const char *nm; int op, p67; } lp[] = {{"loop", 0xE2, 0}, {"loope", 0xE1, 0}, {"loopz", 0xE1, 0}, {"loopne", 0xE0, 0}, {"loopnz", 0xE0, 0}, {"jrcxz", 0xE3, 0}, {"jecxz", 0xE3, 1}};
      for (size_t i = 0; i < sizeof lp / sizeof *lp; i++) if (!strcmp(m, lp[i].nm)) {
          if (n != 1 || o[0].kind != 4 || !o[0].ln[0]) aerr("a label in this asm statement expected", m);
          if (lp[i].p67) B(0x67);
          B(lp[i].op);
          a_jump_local(o[0].ln, 1);
          return;
      } }
    if (m[0] == 'j' && n == 1 && o[0].kind == 4 && (!strcmp(m, "jmp") || cc_of(m + 1) >= 0)) {
        int cc = strcmp(m, "jmp") ? cc_of(m + 1) : -1;
        if (o[0].ln[0] && nafixs < 64 && ashort[nafixs]) { B(cc < 0 ? 0xEB : 0x70 + cc); a_jump_local(o[0].ln, 1); return; }
        if (cc < 0) B(0xE9); else { B(0x0F); B(0x80 + cc); }
        if (o[0].ln[0]) a_jump_local(o[0].ln, 0);
        else { Fix f = {cpos(), o[0].sym, 0, 0}; VPUSH(fixs, f); B4(0); }
        return;
    }
    if (strcmp(m, "call") && strcmp(m, "jmp")) for (int i = 0; i < n; i++) if (o[i].kind == 4) { o[i].kind = 3; o[i].rip = 1; }     /* mov eax, counter  reads the variable */
    /* no-operand instructions */
    struct { const char *nm; int op, len; } fixed[] = {{"movsb", 0xA4, 1}, {"movsq", 0x48A5, 2}, {"stosb", 0xAA, 1}, {"stosd", 0xAB, 1}, {"stosq", 0x48AB, 2}, {"movsd", 0xA5, 1}, {"cmpsb", 0xA6, 1}, {"scasb", 0xAE, 1}, {"pushfq", 0x9C, 1}, {"popfq", 0x9D, 1}, {"nop", 0x90, 1}, {"ret", 0xC3, 1}, {"syscall", 0x0F05, 2}, {"cpuid", 0x0FA2, 2}, {"xgetbv", 0x0F01D0, 3}, {"rdtsc", 0x0F31, 2}, {"pause", 0xF390, 2}, {"mfence", 0x0FAEF0, 3},
        {"lfence", 0x0FAEE8, 3}, {"sfence", 0x0FAEF8, 3}, {"cqo", 0x4899, 2}, {"cdq", 0x99, 1}, {"cdqe", 0x4898, 2}, {"int3", 0xCC, 1}, {"hlt", 0xF4, 1}, {"leave", 0xC9, 1}, {"ud2", 0x0F0B, 2}, {"cld", 0xFC, 1}, {"std", 0xFD, 1}, {"vzeroupper", 0xC5F877, 3}, {"vzeroall", 0xC5FC77, 3}};
    if (n == 0) {
        for (size_t i = 0; i < sizeof fixed / sizeof *fixed; i++) if (!strcmp(m, fixed[i].nm)) { for (int k = fixed[i].len - 1; k >= 0; k--) B((fixed[i].op >> (8 * k)) & 255); return; }
        aerr("unknown instruction", m);
    }
    if (m[0] == 'v' && asm_vex(m, o, n)) return;
    if (asm_sse(m, o, n)) return;
    int size = 0;                                   /* the operand size: from a register, else from the keyword */
    for (int i = 0; i < n; i++) if (o[i].kind == 1) { size = o[i].size; break; }
    if (!size) for (int i = 0; i < n; i++) if (hint[i]) size = hint[i];
    static const char *const alu[] = {"add", "or", "adc", "sbb", "and", "sub", "xor", "cmp"};
    for (int k = 0; k < 8; k++) if (!strcmp(m, alu[k])) {
        if (n != 2) aerr("two operands expected", m);
        if (o[0].kind == 3 && !size) aerr("operand size unknown", m);
        if (o[1].kind == 2) {
            if (!size) size = 8;
            if (size == 1) { a_modrm(1, 0x80, k, &o[0], 0); B((int)(o[1].disp & 255)); }
            else if (o[1].disp >= -128 && o[1].disp <= 127) { a_modrm(size, 0x83, k, &o[0], 0); B((int)(o[1].disp & 255)); }
            else { a_modrm(size, 0x81, k, &o[0], 0); if (size == 2) { B((int)(o[1].disp & 255)); B((int)((o[1].disp >> 8) & 255)); } else B4(o[1].disp); }
        } else if (o[1].kind == 1) a_modrm(size, k * 8 + (size == 1 ? 0 : 1), o[1].reg, &o[0], 1);
        else if (o[0].kind == 1) a_modrm(size, k * 8 + (size == 1 ? 2 : 3), o[0].reg, &o[1], 1);
        else aerr("bad operands", m);
        return;
    }
    if (!strcmp(m, "mov")) {
        if (n != 2) aerr("two operands expected", m);
        if (o[1].kind == 2 && o[0].kind == 1) {
            int sz = o[0].size, r = o[0].reg;
            if (sz == 8 && (o[1].disp < -2147483648LL || o[1].disp > 4294967295LL)) { B(0x48 | (r >= 8)); B(0xB8 + (r & 7)); B4(o[1].disp); B4(o[1].disp >> 32); }
            else if (sz == 8 && o[1].disp < 0) { a_modrm(8, 0xC7, 0, &o[0], 0); B4(o[1].disp); }
            else if (sz == 1) { a_rex(0, 0, r, 0, r >= 4 && r < 8); B(0xB0 + (r & 7)); B((int)(o[1].disp & 255)); }
            else { if (sz == 2) B(0x66); a_rex(0, 0, r, 0, 0); B(0xB8 + (r & 7)); if (sz == 2) { B((int)(o[1].disp & 255)); B((int)((o[1].disp >> 8) & 255)); } else B4(o[1].disp); }
        } else if (o[1].kind == 2) {
            if (!size) aerr("operand size unknown", m);
            a_modrm(size, size == 1 ? 0xC6 : 0xC7, 0, &o[0], 0);
            if (size == 1) B((int)(o[1].disp & 255)); else if (size == 2) { B((int)(o[1].disp & 255)); B((int)((o[1].disp >> 8) & 255)); } else B4(o[1].disp);
        } else if (o[1].kind == 1) a_modrm(size, size == 1 ? 0x88 : 0x89, o[1].reg, &o[0], 1);
        else if (o[0].kind == 1) a_modrm(size, size == 1 ? 0x8A : 0x8B, o[0].reg, &o[1], 1);
        else aerr("bad operands", m);
        return;
    }
    if (!strcmp(m, "test")) {
        if (n != 2) aerr("two operands expected", m);
        if (o[1].kind == 2) { a_modrm(size, size == 1 ? 0xF6 : 0xF7, 0, &o[0], 0); if (size == 1) B((int)(o[1].disp & 255)); else B4(o[1].disp); }
        else a_modrm(size, size == 1 ? 0x84 : 0x85, o[1].reg, &o[0], 1);
        return;
    }
    {
        static const struct { const char *nm; int op, f3; } scan[] = {{"bsf", 0x0FBC, 0}, {"bsr", 0x0FBD, 0}, {"tzcnt", 0x0FBC, 1}, {"lzcnt", 0x0FBD, 1}, {"popcnt", 0x0FB8, 1}};
        for (size_t k = 0; k < sizeof scan / sizeof *scan; k++) if (!strcmp(m, scan[k].nm)) {
            if (n != 2 || o[0].kind != 1) aerr("bad operands", m);
            if (scan[k].f3) B(0xF3);
            a_modrm(size, scan[k].op, o[0].reg, &o[1], 0);
            return;
        }
        static const char *const bits[] = {"bt", "bts", "btr", "btc"};
        for (int k = 0; k < 4; k++) if (!strcmp(m, bits[k])) {
            if (n != 2) aerr("two operands expected", m);
            if (o[1].kind == 2) { a_modrm(size, 0x0FBA, 4 + k, &o[0], 0); B((int)(o[1].disp & 255)); }
            else a_modrm(size, 0x0FA3 + 8 * k, o[1].reg, &o[0], 0);
            return;
        }
    }
    if (!strcmp(m, "rdrand") || !strcmp(m, "rdseed")) { a_modrm(size, 0x0FC7, m[2] == 'r' ? 6 : 7, &o[0], 0); return; }
    if (!strcmp(m, "adcx") || !strcmp(m, "adox")) {          /* 66 / F3 REX.W 0F 38 F6 /r */
        if (n != 2 || o[0].kind != 1) aerr("bad operands", m);
        B(m[2] == 'c' ? 0x66 : 0xF3);
        int rmr = o[1].kind == 1 ? o[1].reg : o[1].base;
        a_rex(size == 8, o[0].reg, rmr < 0 ? 0 : rmr, o[1].kind == 3 ? o[1].index : 0, 0);
        B(0x0F); B(0x38); B(0xF6);
        a_modrm_tail(o[0].reg, &o[1]);
        return;
    }
    if (!strcmp(m, "mulx")) {                                /* BMI2: mulx hi, lo, r/m */
        if (n != 3 || o[0].kind != 1 || o[1].kind != 1) aerr("bad operands", m);
        a_vex(3, 2, size == 8, 0, o[0].reg, o[1].reg, &o[2]);
        B(0xF6);
        a_modrm_tail(o[0].reg, &o[2]);
        return;
    }
    if (!strcmp(m, "xadd") || !strcmp(m, "cmpxchg")) {
        if (n != 2 || o[1].kind != 1) aerr("bad operands", m);
        a_modrm(size, (m[0] == 'x' ? 0x0FC0 : 0x0FB0) + (size != 1), o[1].reg, &o[0], 1);
        return;
    }
    if (!strcmp(m, "xchg")) { a_modrm(size, size == 1 ? 0x86 : 0x87, o[1].kind == 1 ? o[1].reg : o[0].reg, o[1].kind == 1 ? &o[0] : &o[1], 1); return; }
    if (!strcmp(m, "lea")) { a_modrm(8, 0x8D, o[0].reg, &o[1], 0); return; }
    if (!strcmp(m, "imul")) {
        if (n == 1) { a_modrm(size, size == 1 ? 0xF6 : 0xF7, 5, &o[0], 0); return; }
        if (n == 2) { a_modrm(size, 0x0FAF, o[0].reg, &o[1], 0); return; }
        if (o[2].disp >= -128 && o[2].disp <= 127) { a_modrm(size, 0x6B, o[0].reg, &o[1], 0); B((int)(o[2].disp & 255)); }
        else { a_modrm(size, 0x69, o[0].reg, &o[1], 0); B4(o[2].disp); }
        return;
    }
    static const struct { const char *nm; int ext; } grp[] = {{"not", 2}, {"neg", 3}, {"mul", 4}, {"div", 6}, {"idiv", 7}};
    for (size_t k = 0; k < sizeof grp / sizeof *grp; k++) if (!strcmp(m, grp[k].nm)) { a_modrm(size, size == 1 ? 0xF6 : 0xF7, grp[k].ext, &o[0], 0); return; }
    if (!strcmp(m, "inc") || !strcmp(m, "dec")) { a_modrm(size, size == 1 ? 0xFE : 0xFF, m[0] == 'd' ? 1 : 0, &o[0], 0); return; }
    static const struct { const char *nm; int ext; } sh[] = {{"rol", 0}, {"ror", 1}, {"shl", 4}, {"sal", 4}, {"shr", 5}, {"sar", 7}};
    for (size_t k = 0; k < sizeof sh / sizeof *sh; k++) if (!strcmp(m, sh[k].nm)) {
        if (n == 1) a_modrm(size, size == 1 ? 0xD0 : 0xD1, sh[k].ext, &o[0], 0);
        else if (o[1].kind == 2) { a_modrm(size, size == 1 ? 0xC0 : 0xC1, sh[k].ext, &o[0], 0); B((int)(o[1].disp & 255)); }
        else a_modrm(size, size == 1 ? 0xD2 : 0xD3, sh[k].ext, &o[0], 0);   /* by cl */
        return;
    }
    if (!strcmp(m, "push") || !strcmp(m, "pop")) {
        int pu = m[1] == 'u';
        if (o[0].kind == 1) { if (o[0].reg >= 8) B(0x41); B((pu ? 0x50 : 0x58) + (o[0].reg & 7)); }
        else if (o[0].kind == 2 && pu) { B(0x68); B4(o[0].disp); }
        else { a_modrm(4, pu ? 0xFF : 0x8F, pu ? 6 : 0, &o[0], 0); }
        return;
    }
    if (!strcmp(m, "movzx") || !strcmp(m, "movsx")) {
        int src = o[1].kind == 1 ? o[1].size : hint[1] ? hint[1] : 1;
        int zx = m[3] == 'z';
        a_modrm(o[0].size, (zx ? 0x0FB6 : 0x0FBE) + (src == 2), o[0].reg, &o[1], 1);
        return;
    }
    if (!strcmp(m, "movsxd")) { a_modrm(8, 0x63, o[0].reg, &o[1], 0); return; }
    if (!strcmp(m, "bswap")) { a_rex(o[0].size == 8, 0, o[0].reg, 0, 0); B(0x0F); B(0xC8 + (o[0].reg & 7)); return; }
    if (!strncmp(m, "set", 3) && cc_of(m + 3) >= 0) { a_modrm(1, 0x0F90 + cc_of(m + 3), 0, &o[0], 0); return; }
    if (!strncmp(m, "cmov", 4) && cc_of(m + 4) >= 0) { a_modrm(size, 0x0F40 + cc_of(m + 4), o[0].reg, &o[1], 0); return; }
    if ((!strcmp(m, "jmp") || !strcmp(m, "call")) && o[0].kind == 4) { B(m[0] == 'j' ? 0xE9 : 0xE8); Fix f = {cpos(), o[0].sym, 0, 0}; VPUSH(fixs, f); B4(0); return; }
    if (!strcmp(m, "jmp") || !strcmp(m, "call")) { a_modrm(4, 0xFF, m[0] == 'j' ? 4 : 2, &o[0], 0); return; }
    aerr("unknown instruction", m);
}
static void asm_insn(const char *line) {
    int nf = fixs.n, c0 = clen;
    asm_insn_x(line);
    for (int i = nf; i < fixs.n; i++) {                 /* [rip + sym]: the displacement is relative to the end of the instruction, an immediate may follow it */
        Fix *f = &fixs.a[i];
        if (f->kind == 3 && f->pos >= c0) f->off -= clen - (f->pos + 4);
    }
}
static void asm_assemble(const char *text, int line) {
    asm_line = line;
    asm_text = text;
    memset(ashort, 0, sizeof ashort);
    int c0 = clen, f0 = fixs.n;
    for (int pass = 0;; pass++) {
        nalabs = nafixs = 0;
        char buf[512];
        const char *p = text;
        while (*p) {
            int n = 0;
            while (*p && *p != '\n' && *p != ';') { if (n < (int)sizeof buf - 1) buf[n++] = *p; p++; }
            buf[n] = 0;
            if (*p) p++;
            asm_insn(buf);
        }
        if (nafixs && pass < 4 && a_patch_labels(0)) { clen = c0; fixs.n = f0; continue; }       /* jumps that fit a rel8: assemble again with them short */
        break;
    }
    a_patch_labels(1);
    asm_text = NULL;
}

/* AT&T syntax (what gcc reads): rewritten line by line into the Intel syntax of the assembler above */
static int att_known(const char *m) {
    static const char *const k[] = {"mov", "add", "or", "adc", "sbb", "and", "sub", "xor", "cmp", "test", "inc", "dec", "neg", "not", "mul", "imul", "div", "idiv", "shl", "sal", "shr", "sar", "rol", "ror",
                                    "lea", "xchg", "xadd", "cmpxchg", "push", "pop", "bsf", "bsr", "bt", "bts", "btr", "btc", "bswap", "popcnt", "lzcnt", "tzcnt", "call", "jmp", "ret", "nop", "adcx", "adox", "mulx", "rdrand", "rdseed"};
    for (size_t i = 0; i < sizeof k / sizeof *k; i++) if (!strcmp(m, k[i])) return 1;
    return 0;
}
static const char *const ATT_SZ[] = {"", "byte ", "word ", "", "dword ", "", "", "", "qword "};
/* one operand: %rax -> rax, $5 -> 5, 8(%rax,%rcx,4) -> [rax+rcx*4+8], name(%rip) -> [rip+name], name -> [name] (not a jump target) */
static void att_operand(const char *s, int n, int sz, int jump, Str *out) {
    while (n && (*s == ' ' || *s == '\t')) s++, n--;
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) n--;
    if (n && *s == '*') { s++; n--; jump = 0; }
    if (n && *s == '$') { sadd(out, s + 1, n - 1); return; }
    if (n && *s == '%') { sadd(out, s + 1, n - 1); return; }
    int par = -1;
    for (int i = 0; i < n; i++) if (s[i] == '(') { par = i; break; }
    if (par < 0 && jump) { sadd(out, s, n); return; }
    if (sz >= 0 && sz <= 8) sadd(out, ATT_SZ[sz], (int)strlen(ATT_SZ[sz]));
    sadd(out, "[", 1);
    int have = 0;
    if (par >= 0) {
        const char *q = s + par + 1, *end = s + n - 1;
        for (int part = 0; q <= end && part < 3; part++) {
            const char *c = q;
            while (c < end && *c != ',') c++;
            const char *a = q, *b = c;
            while (a < b && (*a == ' ' || *a == '%')) a++;
            while (b > a && b[-1] == ' ') b--;
            if (b > a) {
                if (part == 2) { sadd(out, "*", 1); sadd(out, a, (int)(b - a)); }
                else { if (have) sadd(out, "+", 1); sadd(out, a, (int)(b - a)); have = 1; }
            }
            q = c + 1;
        }
    } else par = n;
    if (par > 0) {
        if (have && *s != '-') sadd(out, "+", 1);
        sadd(out, s, par);
    }
    sadd(out, "]", 1);
}
static void att_line(const char *l, int n, Str *out) {
    while (n && (*l == ' ' || *l == '\t' || *l == '\r')) l++, n--;
    for (int i = 0; i < n; i++) if (l[i] == '#') { n = i; break; }
    int k = 0;
    while (k < n && l[k] != ' ' && l[k] != '\t') k++;
    if (k && l[k - 1] == ':') {                       /* a label, maybe with an instruction behind it */
        sadd(out, l, k); sadd(out, "\n", 1);
        att_line(l + k, n - k, out);
        return;
    }
    if (!k) return;
    char m[32];
    snprintf(m, sizeof m, "%.*s", k < 31 ? k : 31, l);
    if (!strcmp(m, "lock") || !strncmp(m, "rep", 3)) {
        const char *r = l + k;
        int rn = n - k;
        while (rn && (*r == ' ' || *r == '\t')) r++, rn--;
        if (!strcmp(m, "rep") && rn >= 3 && !strncmp(r, "nop", 3)) { sadd(out, "pause\n", 6); return; }
        sadd(out, m, (int)strlen(m));
        if (rn) { sadd(out, " ", 1); att_line(r, rn, out); } else sadd(out, "\n", 1);
        return;
    }
    /* operands, split at the commas outside parentheses */
    const char *op[4];
    int len[4], no = 0, d = 0, st = k;
    for (int i = k; i <= n && no < 4; i++) {
        if (i < n && l[i] == '(') d++;
        else if (i < n && l[i] == ')') d--;
        else if (i == n || (l[i] == ',' && !d)) {
            int blank = 1;
            for (int j = st; j < i; j++) if (l[j] != ' ' && l[j] != '\t') blank = 0;
            if (!blank) { op[no] = l + st; len[no] = i - st; no++; }
            st = i + 1;
        }
    }
    int sz = -1, srcsz = -1, ln = (int)strlen(m);
    char last = m[ln - 1];
    int lsz = last == 'b' ? 1 : last == 'w' ? 2 : last == 'l' ? 4 : last == 'q' ? 8 : -1;
    if ((!strncmp(m, "movz", 4) || !strncmp(m, "movs", 4)) && ln == 6 && lsz > 0 && no == 2 && (m[4] == 'b' || m[4] == 'w' || m[4] == 'l')) {
        srcsz = m[4] == 'b' ? 1 : m[4] == 'w' ? 2 : 4;
        sz = lsz;
        strcpy(m, srcsz == 4 ? "movsxd" : m[3] == 'z' ? "movzx" : "movsx");
    } else if (!strcmp(m, "stosl")) strcpy(m, "stosd");
    else if (!strcmp(m, "movsl")) strcpy(m, "movsd");
    else if (lsz > 0 && !att_known(m)) {
        char base[32];
        snprintf(base, sizeof base, "%.*s", ln - 1, m);
        if (att_known(base) || (!strncmp(base, "cmov", 4) && cc_of(base + 4) >= 0 && cc_of(m + 4) < 0)) { strcpy(m, base); sz = lsz; }
    }
    int jump = m[0] == 'j' || !strcmp(m, "call") || !strncmp(m, "loop", 4);
    sadd(out, m, (int)strlen(m));
    for (int i = no - 1; i >= 0; i--) {
        sadd(out, i == no - 1 ? " " : ", ", i == no - 1 ? 1 : 2);
        att_operand(op[i], len[i], srcsz >= 0 ? (i == 0 ? srcsz : sz) : sz, jump, out);
    }
    sadd(out, "\n", 1);
}
static void att_to_intel(const char *t, Str *out) {
    while (*t) {
        int n = 0;
        while (t[n] && t[n] != '\n' && t[n] != ';') n++;
        att_line(t, n, out);
        t += n;
        if (*t) t++;
    }
}

/* asm [volatile] ("template" : outputs : inputs : clobbers);  Intel syntax; %0 %1 or %[name] name the operands */
typedef struct { Id *name; char con[16]; int out, reg, off, mem, hasimm, stk; i64 imm; Type *ty; } AsmOp;
static void asm_string(Str *b) {
    if (toks[tp].k != T_STR) err("a string literal is expected");
    while (toks[tp].k == T_STR) { sadd(b, (const char *)toks[tp].u.s, TLEN(&toks[tp])); tp++; }
}
static const char *regname_sz(int r, int sz) { return sz >= 8 ? R64N[r] : sz == 4 ? R32N[r] : sz == 2 ? R16N[r] : R8N[r]; }
static int a64_asm_seen;
static void inline_asm(void) {
    a64_asm_seen = 1;
    tp++;
    while (is_kw(KW_VOLATILE) || is_kw(KW_INLINE)) tp++;
    expect(P1('('));
    Str tmpl = {0};
    asm_string(&tmpl);
    AsmOp ops[32];
    int nops = 0, nout = 0;
    Str clob[16];
    int nclob = 0, basic = !is_p(P1(':'));       /* no operand sections: a '%' is a plain character */
    for (int sect = 1; accept(P1(':')); sect++) {
        while (!is_p(P1(':')) && !is_p(P1(')'))) {
            if (sect == 3) { memset(&clob[nclob], 0, sizeof(Str)); asm_string(&clob[nclob++]); }
            else {
                if (nops >= 32) err("too many asm operands");
                AsmOp *o = &ops[nops];
                memset(o, 0, sizeof *o);
                o->reg = -1;
                if (accept(P1('['))) { o->name = ident(); expect(P1(']')); }
                Str con = {0};
                asm_string(&con);
                snprintf(o->con, sizeof o->con, "%.15s", con.s);
                free(con.s);
                expect(P1('('));
                o->out = sect == 1;
                if (sect == 1) {
                    V v = assign();
                    if (!v.lv || v.lv == 2) err("an asm output must be a plain lvalue");
                    i_push(RAX);
                    o->ty = v.ty;
                    nout++;
                } else if (strchr(o->con, 'i') && !strchr(o->con, 'r') && !strchr(o->con, 'g')) {
                    o->hasimm = 1; o->imm = const_int(); o->ty = &tLONG;
                    i_push(RAX);                      /* a slot like every other operand's: the offsets and the clean-up count on it */
                } else {
                    V v = assign();
                    if (strchr(o->con, 'm') && !strchr(o->con, 'r') && !strchr(o->con, 'g') && (v.lv == 1 || v.lv == 3)) o->ty = v.ty;     /* a memory input: rax is the object's address */
                    else {
                        if (strchr(o->con, 'm') && !strchr(o->con, 'r') && !strchr(o->con, 'g')) err("an asm memory operand must be a plain lvalue");
                        v = ld(v);
                        o->ty = v.ty;
                    }
                    i_push(RAX);
                }
                expect(P1(')'));
                nops++;
            }
            if (!accept(P1(','))) break;
        }
    }
    expect(P1(')'));
    expect(P1(';'));
    /* registers: fixed ones first, then a pool without the fixed and clobbered ones */
    int used[16] = {0};
    used[11] = used[4] = used[5] = 1;      /* rbp (5) is handed out only as the very last resort */
    int cr[16] = {0};                  /* the registers the clobber list names, at any width */
    for (int c = 0; c < nclob; c++) for (int r = 0; r < 16; r++) if (!strcmp(clob[c].s, R64N[r]) || !strcmp(clob[c].s, R32N[r]) || !strcmp(clob[c].s, R16N[r]) || !strcmp(clob[c].s, R8N[r])) used[r] = cr[r] = 1;
    for (int i = 0; i < nops; i++) {
        AsmOp *o = &ops[i];
        o->mem = strchr(o->con, 'm') && !strchr(o->con, 'r') && !strchr(o->con, 'g');
        for (char *c = o->con; *c; c++) {
            int r = *c == 'a' ? 0 : *c == 'c' ? 1 : *c == 'd' ? 2 : *c == 'S' ? 6 : *c == 'D' ? 7 : *c == 'b' ? 3 : -1;
            if (r >= 0) { o->reg = r; used[r] = 1; }
        }
    }
    /* a memory operand the template never names (`"=m"(*p)` only tells the compiler what is written) needs no register */
    for (int i = 0; i < nops; i++) {
        AsmOp *o = &ops[i];
        if (!o->mem || basic) continue;
        int named = 0;
        for (int k = 0; k + 1 < tmpl.n && !named; k++) {
            if (tmpl.s[k] != '%') continue;
            int j = k + 1;
            if (tmpl.s[j] == '%') { k++; continue; }
            if (tmpl.s[j] && strchr("bwkqhcPz", tmpl.s[j]) && j + 1 < tmpl.n && (tmpl.s[j + 1] == '[' || (tmpl.s[j + 1] >= '0' && tmpl.s[j + 1] <= '9'))) j++;
            if (tmpl.s[j] == '[') { char *e = strchr(tmpl.s + j, ']'); if (e && o->name && intern(tmpl.s + j + 1, (int)(e - (tmpl.s + j + 1))) == o->name) named = 1; }
            else if (tmpl.s[j] - '0' == i) named = 1;
        }
        if (!named) { o->stk = 2; o->reg = 4; }
    }
    static const int pool[] = {8, 9, 10, 6, 7, 1, 2, 0, 12, 13, 14, 15, 3, 5};   /* the last six are saved around the asm; rbp last: nothing in the template is addressed through the frame */
    for (int pass = 0; pass < 2; pass++)          /* input-only memory operands last: they can do without a register */
        for (int i = 0; i < nops; i++) {
            AsmOp *o = &ops[i];
            if (o->reg >= 0 || o->hasimm || (o->con[0] >= '0' && o->con[0] <= '9') || pass != (o->mem && !o->out)) continue;
            int pick = -1;
            for (int k = 0; k < (int)(sizeof pool / sizeof *pool) && pick < 0; k++) if (!used[pool[k]] || (pool[k] == 5 && !cr[5])) pick = pool[k];
            if (pick < 0 && pass) {               /* no register left: the value is copied into the operand's own stack slot */
                int z = o->ty->k == K_PTR ? 8 : o->ty->sz;
                if (z == 1 || z == 2 || z == 4 || z == 8) { o->stk = 1; o->reg = 4; continue; }
            }
            if (pick < 0) err("asm: out of registers");
            o->reg = pick; used[pick] = 1; if (pick == 5) cr[5] = 2;
            if (pick == 3 || pick == 5 || pick >= 12) cr[pick] = 1;
        }
    for (int i = 0; i < nops; i++) if (ops[i].con[0] >= '0' && ops[i].con[0] <= '9') ops[i].reg = ops[ops[i].con[0] - '0'].reg;
    int saved[6], nsaved = 0;
    for (int i = 0; i < nops; i++) if (ops[i].reg == 3) cr[3] = 1;
    {
        static const int cs[] = {3, 5, 12, 13, 14, 15};
        for (int k = 0; k < 6; k++) if (cr[cs[k]]) saved[nsaved++] = cs[k];
    }
    for (int i = 0; i < nops; i++) ops[i].off = 8 * (nops - 1 - i);
    for (int i = 0; i < nsaved; i++) i_push(saved[i]);
    int sh = 8 * nsaved;
    for (int i = 0; i < nops; i++) {
        AsmOp *o = &ops[i];
        if (o->hasimm || o->stk == 2) continue;
        if (o->stk) {
            int z = o->ty->k == K_PTR ? 8 : o->ty->sz;
            i_ld(R11, RSP, o->off + sh, LD_Q); load_ty(o->ty, R11, R11, 0); i_st(RSP, o->off + sh, R11, z);
            continue;
        }
        if (o->out && !o->mem) {
            if (strchr(o->con, '+') || !strchr(o->con, '=')) { i_ld(R11, RSP, o->off + sh, LD_Q); load_ty(o->ty, o->reg, R11, 0); }
        } else i_ld(o->reg, RSP, o->off + sh, LD_Q);
    }
    Str text = {0};
    int att = lpcc_hosted && !(tmpl.s && !strncmp(tmpl.s, ".intel_syntax", 13));
    int first = tmpl.s && !strncmp(tmpl.s, ".intel_syntax", 13) ? 14 : 0;
    for (int k = first; k < tmpl.n;) {
        char ch = tmpl.s[k];
        if (ch == '%' && !basic) {
            if (tmpl.s[k + 1] == '%') { sadd(&text, "%", 1); k += 2; continue; }
            int idx = -1, mod = 0;
            if (tmpl.s[k + 1] && strchr("bwkqhcPz", tmpl.s[k + 1]) && (tmpl.s[k + 2] == '[' || (tmpl.s[k + 2] >= '0' && tmpl.s[k + 2] <= '9'))) { mod = tmpl.s[k + 1]; k++; }
            if (tmpl.s[k + 1] == '[') {
                char *e = strchr(tmpl.s + k, ']');
                Id *nm = intern(tmpl.s + k + 2, (int)(e - (tmpl.s + k + 2)));
                for (int q = 0; q < nops; q++) if (ops[q].name == nm) idx = q;
                k = (int)(e - tmpl.s) + 1;
            } else { idx = tmpl.s[k + 1] - '0'; k += 2; }
            if (idx < 0 || idx >= nops) err("asm: bad operand reference");
            AsmOp *o = &ops[idx];
            char tmp[64];
            int osz = mod == 'b' ? 1 : mod == 'w' ? 2 : mod == 'k' ? 4 : mod == 'q' ? 8 : o->ty->k == K_PTR ? 8 : o->ty->sz;
            if (o->hasimm) sadd(&text, tmp, snprintf(tmp, sizeof tmp, "%s%lld", att && mod != 'c' && mod != 'P' ? "$" : "", (long long)o->imm));
            else if (o->stk) sadd(&text, tmp, snprintf(tmp, sizeof tmp, att ? "%d(%%rsp)" : "[rsp+%d]", o->off + sh));
            else if (o->mem) sadd(&text, tmp, snprintf(tmp, sizeof tmp, att ? "(%%%s)" : "[%s]", R64N[o->reg]));
            else {
                const char *rn = regname_sz(o->reg, osz);
                if (mod == 'h') { static const char *const hi[] = {"ah", "ch", "dh", "bh"}; if (o->reg > 3) err("asm: no high byte for that register"); rn = hi[o->reg]; }
                if (att) sadd(&text, "%", 1);
                sadd(&text, rn, (int)strlen(rn));
            }
        } else { sadd(&text, &ch, 1); k++; }
    }
    if (att) {
        Str in = {0};
        att_to_intel(text.s ? text.s : "", &in);
        asm_assemble(in.s ? in.s : "", cur_line());
        free(in.s);
    } else asm_assemble(text.s ? text.s : "", cur_line());
    for (int i = 0; i < nops; i++) {
        AsmOp *o = &ops[i];
        if (o->out && !o->mem) { i_ld(R11, RSP, o->off + sh, LD_Q); i_st(R11, 0, o->reg, o->ty->k == K_PTR ? 8 : o->ty->sz); }
    }
    for (int i = nsaved - 1; i >= 0; i--) i_pop(saved[i]);
    i_alu_ri(A_ADD, RSP, 8 * nops);
    sdepth -= nops;
    free(tmpl.s); free(text.s);
    for (int c = 0; c < nclob; c++) free(clob[c].s);
}

/* ---------------------------------------------------------------- statements */
typedef struct { i64 val; int lab; i64 hi; int range; } Case;
typedef struct { VEC(Case) cases; int dflt; } Switch;
static VEC(int) brk_l, cnt_l;
static VEC(Switch *) case_l;
typedef struct { Id *id; int lab; Id *tid; int defpos; } GotoL;      /* tid: a code label for &&name in a constant; defpos: where the label was defined (-1 not yet) */
static VEC(GotoL) gotos;
static int goto_serial;
static GotoL *goto_find(Id *name) {
    for (int i = 0; i < gotos.n; i++) if (gotos.a[i].id == name) return &gotos.a[i];
    GotoL g = {name, nl(), NULL, -1};
    VPUSH(gotos, g);
    return &gotos.a[gotos.n - 1];
}
static int goto_label(Id *name) { return goto_find(name)->lab; }
static Id *goto_tid(Id *name) {
    GotoL *g = goto_find(name);
    if (!g->tid) {
        char buf[200];
        memcpy(buf, "Lg", 2);
        int n = snprintf(buf + 2, sizeof buf - 2, "%d_", goto_serial++);
        size_t l = (size_t)name->len < 150 ? (size_t)name->len : 150;
        memcpy(buf + 2 + n, name->s, l); buf[2 + n + l] = 0;
        g->tid = intern_s(buf);
        if (g->defpos >= 0) def_label(g->tid, 1, g->defpos);
    }
    return g->tid;
}
static void goto_defined(Id *name) {
    GotoL *g = goto_find(name);
    g->defpos = cpos();
    if (g->tid) def_label(g->tid, 1, g->defpos);
}

static void statement(void);
static void local_decl(void);
static int try_reg(Id *name, Type *ty, int min);
static int try_xreg(Id *name, Type *ty, int min);
/* does the statement at tp start as an expression statement? (not a block, a keyword statement, a label or a declaration) */
static int stmt_is_expr(void) {
    Tok *t = &toks[tp];
    if (t->k == T_P) return t->u.p != P1('{') && t->u.p != P1(';');
    if (t->k != T_ID) return 1;
    switch (t->u.id->kw) {
    case KW_ASM: case KW_IF: case KW_WHILE: case KW_DO: case KW_FOR: case KW_RETURN: case KW_BREAK: case KW_CONTINUE: case KW_GOTO: case KW_SWITCH: case KW_CASE: case KW_DEFAULT: return 0;
    }
    Tok *pk = &toks[tp + 1];
    if (pk->k == T_P && pk->u.p == P1(':') && !is_type_kw(t->u.id->kw)) return 0;
    return !is_type_start();
}
/* GNU statement expression: tp is at the '{'; the value is the last statement when that is an expression statement, else void */
static V stmt_expr(void) {
    tp++;
    push_scope();
    V res = mkv(&tVOID, 0);
    while (!is_p(P1('}'))) {
        if (toks[tp].k == T_EOF) err("missing '}'");
        if (stmt_is_expr()) {
            stmt_tok = tp;
            V v = ld(expr());
            expect(P1(';'));
            res = is_p(P1('}')) ? v : mkv(&tVOID, 0);
        } else { statement(); res = mkv(&tVOID, 0); }
    }
    expect(P1('}'));
    int sv = scope_vla.a[scope_vla.n - 1];
    if (sv) i_ld(RSP, RBP, sv, LD_Q);
    pop_scope();
    return res;
}
static void block_items(void) {
    push_scope();
    while (!is_p(P1('}'))) {
        if (toks[tp].k == T_EOF) err("missing '}'");
        statement();
    }
    expect(P1('}'));
    int sv = scope_vla.a[scope_vla.n - 1];
    if (sv) i_ld(RSP, RBP, sv, LD_Q);
    pop_scope();
}

/* a type with run-time dimensions: evaluate them now (the expressions are re-read from their tokens) and keep each sub-array's size in a frame slot.
   Returns the type to use; *dyn says whether the result has a run-time size, which is then in rax. */
static int vla_has(Type *t) { return t->k == K_ARR && (t->n == -4 || vla_has(t->b)); }
static Type *vla_resolve(Type *t, int *dyn) {
    if (t->k != K_ARR || !vla_has(t)) { *dyn = 0; return t; }
    int d;
    Type *in = vla_resolve(t->b, &d);
    int islot = 0;
    if (d) { islot = alloc(8, 8); i_st(RBP, islot, RAX, 8); }
    if (t->n == -4) {
        int sv = tp;
        tp = t->vtp;
        ld(expr());
        tp = sv;
    } else i_mov_ri(RAX, t->n);
    if (d) { i_ld(RCX, RBP, islot, LD_Q); i_imul(RAX, RCX); }
    else if (in->sz != 1) i_imul_ri(RAX, RAX, in->sz);
    int slot = alloc(8, 8);
    i_st(RBP, slot, RAX, 8);
    Type *nt = xalloc(sizeof(Type));
    nt->k = K_ARR; nt->al = in->al; nt->b = in; nt->n = -4; nt->dynoff = slot;
    *dyn = 1;
    return nt;
}
static void local_decl(void) {
    if (is_kw(KW_STATIC_ASSERT)) { static_assert_decl(); return; }
    int storage;
    int dstart = tp;
    Type *base = declspec(&storage);
    int decl_align = spec_align;
    if (accept(P1(';'))) return;
    for (;;) {
        Decl d = declarator(base);
        { int aa = attr_align_of(dstart, tp); if (aa > decl_align) decl_align = aa; }
        if (!d.name) err("a declaration needs a name");
        if (storage == KW_TYPEDEF) declare(d.name, SK_TYPEDEF, d.ty);
        else if (d.ty->k == K_FUNC) { Sym *s = declare(d.name, SK_FUNC, d.ty); s->label = lab_f(d.name); }
        else if (storage == KW_EXTERN) { Sym *s = declare(d.name, SK_GLOBAL, d.ty); s->label = lab_g(d.name); }
        else if (storage == KW_STATIC) {
            char nm[512];
            int n = snprintf(nm, sizeof nm, "g_%s_%s_%d", cur_fn->name->s, d.name->s, ++nstr);
            Id *label = intern(nm, n);
            label->lstatic = 1;
            Sym *s = declare(d.name, SK_GLOBAL, d.ty);
            s->label = label;
            data_object(label, d.ty, accept(P1('=')), decl_align);
        } else if (vla_has(d.ty)) {
            int *sv = &scope_vla.a[scope_vla.n - 1];
            if (!*sv) { int o = alloc(8, 8); i_st(RBP, o, RSP, 8); *sv = o; }
            int dyn;
            Type *vt = vla_resolve(d.ty, &dyn);
            int szs = vt->dynoff;
            i_alu_ri(A_ADD, RAX, 15);
            i_alu_ri(A_AND, RAX, -16);
            i_alu(A_SUB, RSP, RAX);
            int ps = alloc(8, 8);
            i_st(RBP, ps, RSP, 8);
            Sym *s = declare(d.name, SK_VLA, arr_of(vt->b, 0));
            s->off = ps; s->szoff = szs;
        } else {
            Type *ty = d.ty;
            if (is_p(P1('=')) && ty->k == K_ARR && ty->n < 0) {
                tp++;
                ty = arr_of(ty->b, init_count(ty));
                tp--;
            }
            if (is_vec(ty)) vec_ty = ty;
            int vg = is_vec(ty) && !(is_p(P1('=')) && toks[tp + 1].k == T_P && toks[tp + 1].u.p == P1('{')) ? try_vreg(d.name) : -1;
            if (vg >= 0) {
                Sym *rs = declare(d.name, SK_VREG, ty);
                rs->reg = vg;
                if (accept(P1('='))) vec_into(assign(), vg);
                if (!accept(P1(','))) break;
                continue;
            }
            int xg = ty->c == 2 ? try_xreg(d.name, ty, 4) : -1;
            if (xg >= 0) {
                Sym *rs = declare(d.name, SK_XREG, ty);
                rs->reg = xg;
                if (accept(P1('='))) {
                    V v = ld(assign());
                    conv(v.ty, ty);
                    to_x(xg, RAX, ty->k == K_DOUBLE);
                }
                if (!accept(P1(','))) break;
                continue;
            }
            int rg = (ty->c == 1 || ty->k == K_PTR) ? try_reg(d.name, ty, 3) : -1;
            if (rg >= 0) {
                Sym *rs = declare(d.name, SK_REG, ty);
                rs->reg = rg;
                if (accept(P1('='))) {
                    int br = accept(P1('{'));
                    V v = ld(assign());
                    conv(v.ty, ty);
                    i_mov_rr(rg, RAX);
                    if (br) { accept(P1(',')); expect(P1('}')); }
                }
                if (!accept(P1(','))) break;
                continue;
            }
            if (imax(ty->al, decl_align) > 16 && ty->sz > 0 && ty->k != K_FUNC) {
                /* the frame is only 16-byte aligned: reserve size + al - 1 bytes and keep the aligned address in a slot */
                int al = imax(ty->al, decl_align);
                if (al > 4096) al = 4096;
                int area = alloc(ty->sz + al - 1, 16);
                int ps = alloc(8, 8);
                i_lea(RAX, RBP, area);
                i_alu_ri(A_ADD, RAX, al - 1);
                i_alu_ri(A_AND, RAX, -(i64)al);
                i_st(RBP, ps, RAX, LD_Q);
                Sym *s = declare(d.name, SK_ALN, ty);
                s->off = ps;
                if (accept(P1('='))) {
                    int tmp = alloc(ty->sz, 16);
                    if (ty->k == K_ARR || ty->k == K_STRUCT) {
                        if (is_p(P1('{')) || toks[tp].k == T_STR) {
                            i_lea(RDI, RBP, tmp);
                            i_zero_eax();
                            i_mov_ri(RCX, ty->sz);
                            i_rep(REP_STOSB);
                        }
                    }
                    init_local(ty, tmp);
                    i_lea(RSI, RBP, tmp);
                    i_ld(RDI, RBP, ps, LD_Q);
                    i_copy(ty->sz);
                }
                if (!accept(P1(','))) break;
                continue;
            }
            int off = alloc(imax(ty->sz, 1), imax(ty->al, decl_align));
            Sym *s = declare(d.name, SK_LOCAL, ty);
            s->off = off;
            if (accept(P1('='))) {
                if (ty->k == K_ARR || ty->k == K_STRUCT) {
                    if (is_p(P1('{')) || toks[tp].k == T_STR) {
                        i_lea(RDI, RBP, off);
                        i_zero_eax();
                        i_mov_ri(RCX, ty->sz);
                        i_rep(REP_STOSB);
                    }
                }
                init_local(ty, off);
            }
        }
        if (!accept(P1(','))) break;
    }
    expect(P1(';'));
}

static void skip_pragma_op(void);
extern int lpcc_vec, lpcc_opt, lpcc_noir, lpcc_novec;
/* ---- simple-loop auto-vectorisation (-mavx2):  for (int i = 0; i < n; i++) x[i] = y[i] op z[i];   (float/int arrays or pointers, op + - *)
   Emitted as a prelude in front of the ordinary scalar loop: 8 elements per step while they fit, a run-time check that x does not partially
   overlap y or z, then the scalar loop finishes the rest (and does everything when the check fails). */
typedef struct { int itok, ntok, xt, yt, zt, op; Type *et; } VecLoop;
static Type *vec_elem(int t) {
    if (toks[t].k != T_ID || !toks[t].u.id->sym) return 0;
    Sym *sy = toks[t].u.id->sym;
    if (sy->kind != SK_LOCAL && sy->kind != SK_GLOBAL && sy->kind != SK_REG) return 0;
    Type *ty = sy->ty;
    if (ty->k != K_PTR && ty->k != K_ARR) return 0;
    ty = ty->b;
    return (ty->k == K_FLOAT || ty->k == K_INT) ? ty : 0;
}
static int vec_match(int p, VecLoop *v) {
#define VP(i, c) (toks[p + (i)].k == T_P && toks[p + (i)].u.p == (c))
    if (!(toks[p].k == T_ID && toks[p].u.id->kw == KW_INT && toks[p + 1].k == T_ID)) return 0;
    Id *iv = toks[p + 1].u.id;
    if (!VP(2, P1('=')) || toks[p + 3].k != T_NUM || toks[p + 3].u.v != 0 || !VP(4, P1(';'))) return 0;
    if (toks[p + 5].k != T_ID || toks[p + 5].u.id != iv || !VP(6, P1('<'))) return 0;
    if (!(toks[p + 7].k == T_NUM || (toks[p + 7].k == T_ID && toks[p + 7].u.id->sym && toks[p + 7].u.id->sym->ty->k == K_INT && toks[p + 7].u.id != iv))) return 0;
    if (!VP(8, P1(';')) || toks[p + 9].k != T_ID || toks[p + 9].u.id != iv || !VP(10, P2('+', '+')) || !VP(11, P1(')'))) return 0;
    int q = p + 12, br = 0;
    if (toks[q].k == T_P && toks[q].u.p == P1('{')) { br = 1; q++; }
    int at[3] = {q, q + 5, q + 10};
    for (int k = 0; k < 3; k++) {
        int a = at[k];
        if (toks[a].k != T_ID || toks[a].u.id == iv || toks[a + 2].k != T_ID || toks[a + 2].u.id != iv) return 0;
        if (!(toks[a + 1].k == T_P && toks[a + 1].u.p == P1('[') && toks[a + 3].k == T_P && toks[a + 3].u.p == P1(']'))) return 0;
    }
    if (!(toks[q + 4].k == T_P && toks[q + 4].u.p == P1('='))) return 0;
    int op = toks[q + 9].k == T_P ? toks[q + 9].u.p : 0;
    if (op != P1('+') && op != P1('-') && op != P1('*')) return 0;
    if (!(toks[q + 14].k == T_P && toks[q + 14].u.p == P1(';'))) return 0;
    if (br && !(toks[q + 15].k == T_P && toks[q + 15].u.p == P1('}'))) return 0;
    Type *ex = vec_elem(q), *ey = vec_elem(q + 5), *ez = vec_elem(q + 10);
    if (!ex || !ey || !ez || ex->k != ey->k || ex->k != ez->k || ex->un != ey->un || ex->un != ez->un) return 0;
    v->itok = p + 1; v->ntok = p + 7; v->xt = q; v->yt = q + 5; v->zt = q + 10; v->op = op; v->et = ex;
#undef VP
    return 1;
}
static void asm_seq(const char *t) {
    char buf[128];
    while (*t) {
        int n = 0;
        while (*t && *t != ';' && n < 120) buf[n++] = *t++;
        buf[n] = 0;
        if (*t == ';') t++;
        asm_insn(buf);
    }
}
static void vec_operand(int t, int reg) {
    int sv = tp;
    tp = t;
    ld(primary());
    tp = sv;
    if (reg != RAX) i_mov_rr(reg, RAX);
}
static void vec_emit(const VecLoop *v) {
    Sym *si = toks[v->itok].u.id->sym;
    int lscalar = nl(), lloop = nl(), lend = nl(), ly = nl(), lz = nl();
    vec_operand(v->xt, RSI); vec_operand(v->yt, RDI); vec_operand(v->zt, RDX); vec_operand(v->ntok, RCX);
    /* x must equal y / z exactly or lie at least 32 bytes away from it; otherwise the scalar loop runs everything */
    asm_seq("mov rax, rsi; sub rax, rdi");
    i_jcc(4, ly);
    asm_seq("add rax, 31; cmp rax, 62");
    i_jcc(6, lscalar);
    lab(ly);
    asm_seq("mov rax, rsi; sub rax, rdx");
    i_jcc(4, lz);
    asm_seq("add rax, 31; cmp rax, 62");
    i_jcc(6, lscalar);
    lab(lz);
    asm_seq("xor eax, eax");
    lab(lloop);
    asm_seq("lea r8, [rax + 8]; cmp r8, rcx");
    i_jcc(15, lend);
    int fl = v->et->k == K_FLOAT;
    const char *nm = v->op == P1('+') ? (fl ? "vaddps" : "vpaddd") : v->op == P1('-') ? (fl ? "vsubps" : "vpsubd") : (fl ? "vmulps" : "vpmulld");
    char ins[96];
    asm_seq(fl ? "vmovups ymm0, [rdi + rax*4]" : "vmovdqu ymm0, [rdi + rax*4]");
    snprintf(ins, sizeof ins, "%s ymm0, ymm0, [rdx + rax*4]", nm);
    asm_seq(ins);
    asm_seq(fl ? "vmovups [rsi + rax*4], ymm0" : "vmovdqu [rsi + rax*4], ymm0");
    asm_seq("mov rax, r8");
    i_jmp(lloop);
    lab(lend);
    if (si->kind == SK_REG) i_mov_rr(si->reg, RAX); else i_st(RBP, si->off, RAX, 4);
    asm_seq("vzeroupper");
    lab(lscalar);
}

static void statement(void) {
    skip_pragma_op();
    Tok *t = &toks[tp];
    if (t->k == T_P) {
        if (t->u.p == P1('{')) { tp++; block_items(); return; }
        if (t->u.p == P1(';')) { tp++; return; }
    }
    if (t->k == T_ID) {
        int kw = t->u.id->kw;
        switch (kw) {
        case KW_ASM: inline_asm(); return;
        case KW_IF: {
            tp++;
            expect(P1('('));
            int lelse = nl();
            cond_jf(lelse);
            expect(P1(')'));
            statement();
            if (is_kw(KW_ELSE)) {
                tp++;
                int lend = nl();
                i_jmp(lend);
                lab(lelse);
                statement();
                lab(lend);
            } else lab(lelse);
            return;
        }
        case KW_WHILE: {
            tp++;
            expect(P1('('));
            int cs = tp, pd = 0;                    /* the test is emitted after the body (one jump per iteration) */
            for (; toks[tp].k != T_EOF; tp++) {
                if (toks[tp].k != T_P) continue;
                if (toks[tp].u.p == P1('(')) pd++;
                else if (toks[tp].u.p == P1(')')) { if (pd == 0) break; pd--; }
            }
            expect(P1(')'));
            int lbody = nl(), lcond = nl(), lend = nl();
            i_jmp(lcond);
            lab(lbody);
            VPUSH(brk_l, lend); VPUSH(cnt_l, lcond);
            statement();
            brk_l.n--; cnt_l.n--;
            int after = tp;
            lab(lcond);
            tp = cs;
            cond_jt(lbody);
            tp = after;
            lab(lend);
            return;
        }
        case KW_DO: {
            tp++;
            int ltop = nl(), lcont = nl(), lend = nl();
            lab(ltop);
            VPUSH(brk_l, lend); VPUSH(cnt_l, lcont);
            statement();
            brk_l.n--; cnt_l.n--;
            lab(lcont);
            if (!is_kw(KW_WHILE)) err("expected 'while'");
            tp++;
            expect(P1('('));
            ld(expr());
            expect(P1(')'));
            expect(P1(';'));
            i_jnz(ltop);
            lab(lend);
            return;
        }
        case KW_FOR: {
            tp++;
            expect(P1('('));
            push_scope();
            VecLoop vl;
            int vec = lpcc_vec && lpcc_opt && !lpcc_san && vec_match(tp, &vl);
            if (!is_p(P1(';'))) {
                if (is_type_start()) { local_decl(); if (vec) vec_emit(&vl); }
                else { ld(expr()); expect(P1(';')); }
            } else tp++;
            int ltest = nl(), lstep = nl(), lend = nl(), lbody = nl();
            int cs = tp, has_cond = !is_p(P1(';'));
            for (; toks[tp].k != T_EOF && !is_p(P1(';')); tp++) {         /* skip the test: it is emitted after the body */
                if (toks[tp].k == T_P && (toks[tp].u.p == P1('(') || toks[tp].u.p == P1('['))) {
                    int dd = 0;
                    for (; toks[tp].k != T_EOF; tp++) {
                        if (toks[tp].k != T_P) continue;
                        if (toks[tp].u.p == P1('(') || toks[tp].u.p == P1('[')) dd++;
                        else if (toks[tp].u.p == P1(')') || toks[tp].u.p == P1(']')) { if (--dd == 0) break; }
                    }
                }
            }
            expect(P1(';'));
            if (has_cond) i_jmp(ltest);
            lab(lbody);
            int upd = tp, has_upd = !is_p(P1(')'));
            {
                int dd = 0;
                for (; toks[tp].k != T_EOF; tp++) {
                    if (toks[tp].k != T_P) continue;
                    int pp = toks[tp].u.p;
                    if (pp == P1('(') || pp == P1('[') || pp == P1('{')) dd++;
                    else if (pp == P1(')') || pp == P1(']') || pp == P1('}')) { if (dd == 0) break; dd--; }
                }
            }
            int upd_end = tp;
            expect(P1(')'));
            VPUSH(brk_l, lend); VPUSH(cnt_l, lstep);
            statement();
            brk_l.n--; cnt_l.n--;
            int after = tp;
            lab(lstep);
            if (has_upd) {
                tp = upd;
                discard_at = upd_end;
                stmt_tok = tp;
                ld(expr());
                tp = after;
            }
            lab(ltest);
            if (has_cond) { int sv = tp; tp = cs; cond_jt(lbody); tp = sv; } else i_jmp(lbody);
            lab(lend);
            pop_scope();
            return;
        }
        case KW_RETURN: {
            tp++;
            if (!is_p(P1(';'))) {
                V r = ld(expr());
                Type *rs = cur_fn->ret;
                if ((rs->cx || r.ty->cx) && rs != r.ty && (rs->cx || rs->c == 1 || rs->c == 2)) r = cx_convert(r, rs);
                if (rs->isld) {
                    if (r.ty->c != 1 && r.ty->c != 2) err("invalid return value for a long double function");
                    conv(r.ty, &tDOUBLE);
                    ld_push_x87();
                    expect(P1(';'));
                    i_jmp(cur_fn->lret);
                    return;
                }
                if (rs->k == K_STRUCT) {
                    if (rs->sz > 16) {
                        i_mov_rr(RSI, RAX);
                        i_ld(RDI, RBP, cur_fn->hret, LD_Q);
                        i_copy(rs->sz);
                        i_ld(RAX, RBP, cur_fn->hret, LD_Q);
                    } else {
                        i_mov_rr(RCX, RAX);
                        int ri = 0, rx = 0, cls[2];
                        int nc = struct_classes(rs, cls);
                        for (int j = 0; j < nc; j++) {
                            if (cls[j] == 2) { B(0xF2); rm_mem(0, 0x0F10, rx, RCX, 8 * j); rx++; }
                            else { i_ld(ri == 0 ? RAX : RDX, RCX, 8 * j, LD_Q); ri++; }
                        }
                    }
                }
                conv(r.ty, rs);
                if (rs->c == 2) to_x(0, RAX, rs->k == K_DOUBLE);
            }
            expect(P1(';'));
            i_jmp(cur_fn->lret);
            return;
        }
        case KW_BREAK:
            tp++; expect(P1(';'));
            if (!brk_l.n) err("break outside a loop or switch");
            i_jmp(brk_l.a[brk_l.n - 1]);
            return;
        case KW_CONTINUE:
            tp++; expect(P1(';'));
            if (!cnt_l.n) err("continue outside a loop");
            i_jmp(cnt_l.a[cnt_l.n - 1]);
            return;
        case KW_GOTO: {
            tp++;
            if (is_p(P1('*'))) {                              /* goto *expr; */
                tp++;
                ld(cast_expr());
                expect(P1(';'));
                B(0xFF); B(0xE0);                             /* jmp rax */
                return;
            }
            Id *name = ident();
            expect(P1(';'));
            i_jmp(goto_label(name));
            return;
        }
        case KW_SWITCH: {
            tp++;
            expect(P1('('));
            ld(expr());
            expect(P1(')'));
            int slot = alloc(8, 8);
            i_st(RBP, slot, RAX, 8);
            int ltest = nl(), lend = nl();
            i_jmp(ltest);
            Switch *sw = xalloc(sizeof(Switch));
            sw->dflt = -1;
            VPUSH(case_l, sw); VPUSH(brk_l, lend);
            statement();
            brk_l.n--; case_l.n--;
            i_jmp(lend);
            lab(ltest);
            i_ld(RAX, RBP, slot, LD_Q);
            {   /* dense cases: a jump table */
                int n = sw->cases.n, anyr = 0;
                i64 mn = 0, mx = 0;
                for (int i = 0; i < n; i++) {
                    if (sw->cases.a[i].range) anyr = 1;
                    if (i == 0 || sw->cases.a[i].val < mn) mn = sw->cases.a[i].val;
                    if (i == 0 || sw->cases.a[i].val > mx) mx = sw->cases.a[i].val;
                }
                if (!anyr && n >= 5 && mx - mn < 4000 && mx - mn + 1 <= 3 * (i64)n + 8 && lpcc_opt >= 1 && !lpcc_arm64) {
                    int span = (int)(mx - mn + 1), ltab = nl(), ldef = sw->dflt >= 0 ? sw->dflt : lend;
                    i_mov_rr(RCX, RAX);
                    if (mn) i_alu_ri(A_SUB, RCX, mn);
                    i_alu_ri(A_CMP, RCX, span - 1);
                    i_jcc(CC_A, ldef);
                    B(0x48); B(0x8D); B(0x15); VPUSH(fixl, cpos()); VPUSH(fixl, ltab); B4(0);       /* lea rdx, [rip + table] */
                    B(0x48); B(0x8D); B(0x14); B(0x8A);                                              /* lea rdx, [rdx + rcx*4] */
                    B(0x48); B(0x63); B(0x0A);                                                       /* movsxd rcx, [rdx] */
                    B(0x48); B(0x8D); B(0x52); B(0x04);                                              /* lea rdx, [rdx + 4] */
                    B(0x48); B(0x01); B(0xD1);                                                       /* add rcx, rdx */
                    B(0xFF); B(0xE1);                                                                /* jmp rcx */
                    lab(ltab);
                    for (int v = 0; v < span; v++) {
                        int target = ldef;
                        for (int i = 0; i < n; i++) if (sw->cases.a[i].val == mn + v) { target = sw->cases.a[i].lab; break; }
                        VPUSH(fixl, cpos()); VPUSH(fixl, target); B4(0);
                    }
                    lab(lend);
                    return;
                }
            }
            for (int i = 0; i < sw->cases.n; i++) {
                if (sw->cases.a[i].range) {
                    i_mov_rr(RCX, RAX);
                    i_alu_ri(A_SUB, RCX, sw->cases.a[i].val);
                    i_alu_ri(A_CMP, RCX, sw->cases.a[i].hi - sw->cases.a[i].val);
                    i_jcc(CC_BE, sw->cases.a[i].lab);
                    continue;
                }
                i_alu_ri(A_CMP, RAX, sw->cases.a[i].val);
                i_jcc(CC_E, sw->cases.a[i].lab);
            }
            i_jmp(sw->dflt >= 0 ? sw->dflt : lend);
            lab(lend);
            return;
        }
        case KW_CASE: {
            tp++;
            i64 val = const_int(), hi = val;
            int range = 0;
            if (is_p(P3('.', '.', '.'))) { tp++; hi = const_int(); range = 1; }      /* case lo ... hi: (GNU) */
            expect(P1(':'));
            if (!case_l.n) err("case outside a switch");
            int l = nl();
            Case c = {val, l, hi, range};
            Switch *sw = case_l.a[case_l.n - 1];
            for (int i = 0; i < sw->cases.n; i++) if (val <= sw->cases.a[i].hi && hi >= sw->cases.a[i].val) err("duplicate case value");
            VPUSH(case_l.a[case_l.n - 1]->cases, c);
            lab(l);
            statement();
            return;
        }
        case KW_DEFAULT: {
            tp++;
            expect(P1(':'));
            if (!case_l.n) err("default outside a switch");
            int l = nl();
            case_l.a[case_l.n - 1]->dflt = l;
            lab(l);
            statement();
            return;
        }
        }
        Tok *pk = &toks[tp + 1];
        if (pk->k == T_P && pk->u.p == P1(':') && !is_type_kw(kw)) {
            tp += 2;
            lab(goto_label(t->u.id));
            goto_defined(t->u.id);
            statement();
            return;
        }
        if (is_type_start()) { local_decl(); return; }
    }
    stmt_tok = tp;
    ld(expr());
    expect(P1(';'));
}

/* ---------------------------------------------------------------- top level */
/* ---- register variables: the scalar locals that are used most (and never have their address taken) live in rbx / r12-r15 */

int lpcc_vec;
int lpcc_noir, lpcc_novec;            /* -fno-ir: every function takes the one-pass path; -fno-vec: no SSE vectoriser */
int lpcc_opt = 1;                       /* 0: no register variables (-O0), 1: everything (-O1, the default) */
/* call frame information for the object file (.eh_frame): where each function starts, whether it has an rbp frame, where it saves callee-saved registers */
typedef struct { int start, frame, cfa, nsv; u8 reg[16]; int off[16]; int push, sub; } CfiFn;       /* push: the registers were pushed, then `sub rsp` of sub bytes of code */
static VEC(CfiFn) cfi_fns;
static void cfi_begin(int pos, int frame) { CfiFn f; memset(&f, 0, sizeof f); f.start = pos; f.frame = frame; VPUSH(cfi_fns, f); }
static void cfi_nofp(int cfa) { if (cfi_fns.n) cfi_fns.a[cfi_fns.n - 1].cfa = cfa; }
static void cfi_push(int sub) { if (cfi_fns.n) { cfi_fns.a[cfi_fns.n - 1].push = 1; cfi_fns.a[cfi_fns.n - 1].sub = sub; } }
static void cfi_save(int reg, int off) { if (cfi_fns.n && cfi_fns.a[cfi_fns.n - 1].nsv < 16) { CfiFn *f = &cfi_fns.a[cfi_fns.n - 1]; f->reg[f->nsv] = (u8)reg; f->off[f->nsv++] = off; } }
static int fn_serial, fn_noregs, reg_used;
static int reg_slot[16];
static void prescan_function(void) {      /* tp is at the '{' of the body */
    fn_serial++;
    fn_noregs = lpcc_opt < 1 || lpcc_san;
    int depth = 0, nloop = 0, lend[8];
    static VEC(Id *) seen;
    seen.n = 0;
    for (int k = tp; toks[k].k != T_EOF; k++) {
        Tok *t = &toks[k];
        while (nloop > 0 && k > lend[nloop - 1]) nloop--;
        if (t->k == T_P) {
            if (t->u.p == P1('{')) depth++;
            else if (t->u.p == P1('}') && --depth == 0) break;
        } else if (t->k == T_ID) {
            Id *id = t->u.id;
            if (id->fn_serial != fn_serial) { id->fn_serial = fn_serial; id->cnt = 0; id->noreg = 0; id->hot = 0; id->dotted = 0; VPUSH(seen, id); }
            if (toks[k + 1].k == T_P && toks[k + 1].u.p == P1('.')) id->dotted = 1;       /* a member is used: the object stays in memory */
            id->cnt += 1 << (3 * (nloop > 3 ? 3 : nloop));      /* uses inside loops weigh more */
            if (k > 0 && toks[k - 1].k == T_P && toks[k - 1].u.p == P1('&')) {
                int nx = toks[k + 1].k == T_P ? toks[k + 1].u.p : 0;
                if (nx != P1('[') && nx != P1('.') && nx != P2('-', '>')) id->noreg = 1;   /* &a[i], &p->x do not take the address of a */
            } else if (k > 1 && toks[k - 1].k == T_P && toks[k - 1].u.p == P1('(') && toks[k + 1].k == T_P && toks[k + 1].u.p == P1(')')) {
                int j = k - 1;                                  /* &(a), &((a)): a macro argument in parentheses */
                while (j > 0 && toks[j].k == T_P && toks[j].u.p == P1('(')) j--;
                if (toks[j].k == T_P && toks[j].u.p == P1('&') && j > 0 && toks[j - 1].k == T_P && toks[j - 1].u.p != P1(']')) id->noreg = 1;
            }
            if (id->kw == KW_ASM || (id->xcls & 8)) fn_noregs = 1;
            if ((id->kw == KW_FOR || id->kw == KW_WHILE || id->kw == KW_DO) && nloop < 8) {
                int e = k + 1;
                if (id->kw != KW_DO) {                      /* header: up to the matching ) */
                    int pd = 0;
                    for (; toks[e].k != T_EOF; e++) {
                        if (toks[e].k != T_P) continue;
                        if (toks[e].u.p == P1('(')) pd++;
                        else if (toks[e].u.p == P1(')') && --pd == 0) break;
                    }
                    e++;
                }
                if (toks[e].k == T_P && toks[e].u.p == P1('{')) {          /* body: up to the matching } */
                    int bd = 0;
                    for (; toks[e].k != T_EOF; e++) {
                        if (toks[e].k != T_P) continue;
                        if (toks[e].u.p == P1('{')) bd++;
                        else if (toks[e].u.p == P1('}') && --bd == 0) break;
                    }
                } else {                                                    /* one statement: up to the next ; (a rough end) */
                    int pd = 0;
                    for (; toks[e].k != T_EOF; e++) {
                        if (toks[e].k != T_P) continue;
                        if (toks[e].u.p == P1('(') || toks[e].u.p == P1('{')) pd++;
                        else if (toks[e].u.p == P1(')') || toks[e].u.p == P1('}')) pd--;
                        else if (toks[e].u.p == P1(';') && pd <= 0) break;
                    }
                }
                lend[nloop++] = e;
            }
        }
    }
    /* the 10 most used names may take a register (first come, first served among them) */
    for (int r = 0; r < 10; r++) {
        Id *best = 0;
        for (int i = 0; i < seen.n; i++) { Id *id = seen.a[i]; if (!id->hot && !id->noreg && id->cnt >= 2 && (!best || id->cnt > best->cnt)) best = id; }
        if (!best) break;
        best->hot = 1;
    }
    reg_free = (1 << RBX) | (1 << 12) | (1 << 13) | (1 << 14) | (1 << 15);
    reg_used = 0;
    xreg_free = (1 << 14) | (1 << 15);
    xreg_used = 0;
    vreg_free = 0xfff0;
    vreg_used = 0;
}
static int try_xreg(Id *name, Type *ty, int min) {
    if (fn_noregs || !name || ty->c != 2) return -1;
    if (name->fn_serial != fn_serial || name->noreg || !name->hot || name->cnt < min) return -1;
    for (int r = 15; r >= 14; r--) if (xreg_free & (1 << r) && vreg_free & (1 << r)) {
        xreg_free &= ~(1 << r);
        if (!(xreg_used & (1 << r))) { xreg_used |= 1 << r; xreg_slot[r] = alloc(8, 8); }
        return r;
    }
    return -1;
}
static int try_vreg(Id *name) {
    if (fn_noregs || !name || name->fn_serial != fn_serial || name->noreg || name->dotted) return -1;
    for (int r = 4; r <= 15; r++) if (vreg_free & (1 << r) && !(r >= 14 && !(xreg_free & (1 << r)))) {
        vreg_free &= ~(1 << r);
        if (!(vreg_used & (1 << r))) { vreg_used |= 1 << r; vreg_slot[r] = alloc(16, 16); }
        return r;
    }
    return -1;
}
static int try_reg(Id *name, Type *ty, int min) {
    if (fn_noregs || !name || !(ty->c == 1 || ty->k == K_PTR)) return -1;
    if (name->fn_serial != fn_serial || name->noreg || !name->hot || name->cnt < min) return -1;
    static const int order[] = {RBX, 12, 13, 14, 15};
    for (int i = 0; i < 5; i++) {
        int r = order[i];
        if (reg_free & (1 << r)) {
            reg_free &= ~(1 << r);
            if (!(reg_used & (1 << r))) { reg_used |= 1 << r; reg_slot[r] = alloc(8, 8); }
            return r;
        }
    }
    return -1;
}
/* make room for n bytes at position at: the code after it moves, and so do the jumps and labels that point there */
static int fn_lab0, fn_fixs0;           /* labels and symbol fixups before these belong to earlier functions */
static void insert_code(int at, const u8 *b, int n) {
    for (int i = 0; i < n; i++) B(0);
    memmove(code + at + n, code + at, (size_t)(clen - n - at));
    memcpy(code + at, b, (size_t)n);
    for (int i = 0; i < fixl.n; i += 2) if ((fixl.a[i] & 0x1fffffff) >= at) fixl.a[i] += n;
    for (int i = fn_fixs0; i < fixs.n; i++) if (fixs.a[i].pos >= at) fixs.a[i].pos += n;
    for (int i = fn_lab0; i < labpos.n; i++) if (labpos.a[i] >= at) labpos.a[i] += n;
    for (int i = 0; i < gotos.n; i++) if (gotos.a[i].defpos >= at) { gotos.a[i].defpos += n; if (gotos.a[i].tid) gotos.a[i].tid->loff += n; }
}

#include "lpcc_ir.inc"
#include "lpcc_arm64.inc"
#include "lpcc_irarm64.inc"
static int na_done(Id *name, int storage) {          /* the function is compiled: put its AArch64 where ir_function puts x86-64 */
    na_function();
    na_free();
    ir_err_jb = NULL;
    Id *flab = lab_f(name);
    fn_fixs0 = fixs.n;
    def_label(flab, 1, cpos());
    if (storage == KW_STATIC) flab->lstatic = 1;
    int start = clen;
    for (int i = 0; i < aout.n; i++) B(aout.p[i]);
    for (int i = 0; i < afix.n; i++) { Fix f = afix.a[i]; f.pos += start; VPUSH(fixs, f); }
    for (int i = 0; i < ir_n; i++) free(ir_a[i].args);
    free(ir_snap); ir_snap = NULL;
    fixl.n = 0;
    na_used = 1;
    return 1;
}
static void function_body_x(Id *name, Type *ft, Id **pnames, int storage) {
    gotos.n = 0;
    if (ir_function(name, ft, pnames, storage)) {
        if (lpcc_arm64 && !na_used) a64_function((int)lab_f(name)->loff, 0, 0);
        return;
    }
    fn_lab0 = labpos.n; fn_fixs0 = fixs.n; a64_asm_seen = 0;
    Fn fn = {name, ft->ret, nl(), 0, 0, 0, 0};
    cur_fn = &fn;
    sdepth = 0;
    prescan_function();
    for (int i = 0; i < gotos.n; i++) { gotos.a[i].lab = nl(); gotos.a[i].defpos = -1; }        /* labels named by data the IR attempt has written already */
    frame = 8;
    push_scope();
    Id *flab = lab_f(name);
    def_label(flab, 1, cpos());
    if (storage == KW_STATIC) flab->lstatic = 1;
    cfi_begin(clen, 1);
    i_push(RBP);
    sdepth = 0;
    i_mov_rr(RBP, RSP);
    B(0x48); B(0x81); B(0xEC);
    int patch = clen;
    B4(0);
    frame = 8;
    int hid = (ft->ret->k == K_STRUCT && ft->ret->sz > 16) ? 1 : 0;
    Plan plan = abi_plan(ft->params, ft->np, hid);
    fn.vgp = plan.ni; fn.vfp = plan.nx; fn.vst = plan.ns;
    int a64_ns = lpcc_arm64 ? plan.ns : 0, a64_rn = a64_ns ? a64_regslots(&plan, ft->np) : 0;
    if (lpcc_arm64 && ft->va) { a64_rn = 2; a64_ns = plan.ns + 64; }          /* the unnamed arguments that went on the stack */
    if (ft->va) {
        frame = 184;
        for (int j = 0; j < 6; j++) i_st(RBP, -184 + 8 * j, ARG_REGS[j], 8);
        for (int j = 0; j < 8; j++) { B(0xF2); rm_mem(0, 0x0F11, j, RBP, -136 + 16 * j); }
    }
    if (hid) { fn.hret = alloc(8, 8); i_st(RBP, fn.hret, RDI, 8); }
    for (int i = 0; i < ft->np; i++) {
        Item *it = &plan.items[i];
        int off;
        Type *pty = ft->params[i];
        int rg = (!it->mem && it->nregs == 1 && it->rkind[0] == 0) || (it->mem && it->m == 1 && pty->k != K_STRUCT && pty->c != 2) ? try_reg(pnames[i], pty, 2) : -1;
        if (rg >= 0 && pty->k != K_STRUCT && pty->c != 2) {
            if (it->mem) load_ty(pty, rg, RBP, 16 + 8 * it->soff);
            else {
                i_mov_rr(rg, ARG_REGS[it->rno[0]]);
                if (pty->k == K_CHAR) i_ext(8, pty->un, rg);
                else if (pty->k == K_SHORT) i_ext(16, pty->un, rg);
                else if (pty->k == K_INT) i_ext(32, pty->un, rg);
            }
            Sym *s = declare(pnames[i], SK_REG, pty);
            s->reg = rg;
            continue;
        }
        if (rg >= 0) reg_free |= 1 << rg;
        if (it->mem) off = 16 + 8 * it->soff;
        else {
            off = alloc(8 * it->m, 8);
            for (int j = 0; j < it->nregs; j++) {
                if (it->rkind[j] == 1) { B(0xF2); rm_mem(0, 0x0F11, it->rno[j], RBP, off + 8 * j); }
                else i_st(RBP, off + 8 * j, ARG_REGS[it->rno[j]], 8);
            }
        }
        if (pnames[i]) { Sym *s = declare(pnames[i], SK_LOCAL, ft->params[i]); s->off = off; }
    }
    for (int i = 0; i < ft->np; i++) {                  /* int a[n][m] parameters: the inner dimensions are run-time values */
        Type *pt = ft->params[i];
        if (!pnames[i] || pt->k != K_PTR || !vla_has(pt->b) || !pnames[i]->sym) continue;
        int dyn;
        Type *rt = vla_resolve(pt->b, &dyn);
        pnames[i]->sym->ty = ptr_to(rt);
    }
    brk_l.n = cnt_l.n = case_l.n = 0;
    expect(P1('{'));
    block_items();
    pop_scope();
    if (sdepth != 0) err("internal error: unbalanced stack in %s", name->s);
    if (name == ID_main) i_zero_eax();
    lab(fn.lret);
    for (int r = 0; r < 16; r++) if (reg_used & (1 << r)) i_ld(r, RBP, reg_slot[r], LD_Q);
    i_mov_rr(RSP, RBP);
    i_pop(RBP);
    i_ret();
    int fsz = align_up(frame, 16);
    put32(code, patch, fsz);
    if (reg_used) {                       /* save the registers that hold variables, right after the frame is made */
        int st = clen;
        for (int r = 0; r < 16; r++) if (reg_used & (1 << r)) { i_st(RBP, reg_slot[r], r, 8); cfi_save(r, reg_slot[r]); }
        u8 tmp[64];
        int n = clen - st;
        memcpy(tmp, code + st, (size_t)n);
        clen = st;
        insert_code(patch + 4, tmp, n);
    }
    cur_fn = NULL;
    if (lpcc_arm64) {
        if (a64_asm_seen) {                  /* x86 assembly means nothing here: trap, and refuse at the end if anything keeps it */
            clen = (int)flab->loff; fixs.n = fn_fixs0; fixl.n = 0; flab->a64asm = 1;
            B4(0xD4200000);
        } else a64_function((int)flab->loff, a64_ns, a64_rn);
    }
    else end_function();
}

static void skip_pragma_op(void) {      /* _Pragma("...") is accepted and ignored */
    while (toks[tp].k == T_ID && !strcmp(toks[tp].u.id->s, "_Pragma")) { tp++; expect(P1('(')); while (toks[tp].k == T_STR) tp++; expect(P1(')')); }
}
/* the code of every static function, in emission order: the ones nothing refers to are cut out before the link (prune_code) */
typedef struct { Id *id; int s, e; } FRng;
static VEC(FRng) frng;
static void function_body(Id *name, Type *ft, Id **pnames, int storage) {
    int s0 = clen;
    in_body = 1;
    function_body_x(name, ft, pnames, storage);
    in_body = 0;
    for (int i = 0; i < vol_tmp.n; i++) if (vol_tmp.a[i]->vol == 2) vol_tmp.a[i]->vol = 0;
    vol_tmp.n = 0;
    Id *l = lab_f(name);
    if ((l->lstatic || l->linl) && l->ltype == 1 && l->loff >= s0 && l->loff < clen) { FRng r = {l, s0, clen}; VPUSH(frng, r); }
}
/* the clear cases of incompatible declarations (C11 6.7p4); anything doubtful counts as the same */
static int same_type(const Type *a, const Type *b, int depth) {
    if (a == b || depth > 6) return 1;
    if (a->k != b->k) return 0;
    switch (a->k) {
    case K_CHAR: case K_SHORT: case K_INT: case K_LONG: return a->sz == b->sz && (a->k == K_CHAR || a->un == b->un);
    case K_PTR: case K_ARR: return same_type(a->b, b->b, depth + 1);
    case K_FUNC:
        if (!same_type(a->ret, b->ret, depth + 1)) return 0;
        if (!a->proto || !b->proto) return 1;
        if (a->np != b->np || a->va != b->va) return 0;
        for (int i = 0; i < a->np; i++) if (!same_type(a->params[i], b->params[i], depth + 1)) return 0;
        return 1;
    default: return 1;
    }
}
/* `__asm__("...");` at file scope (-hosted only): the text is kept for the driver, which assembles it with the system's assembler */
char *lpcc_file_asm;
static int file_asm_len;
static void file_asm(void) {
    tp++;
    while (toks[tp].k == T_ID && (toks[tp].u.id->kw == KW_VOLATILE)) tp++;
    expect(P1('('));
    if (!lpcc_hosted) err("asm at file scope needs -hosted");
    while (toks[tp].k == T_STR) {
        int l = TLEN(&toks[tp]);
        lpcc_file_asm = realloc(lpcc_file_asm, (size_t)(file_asm_len + l + 2));
        if (!lpcc_file_asm) err("out of memory");
        memcpy(lpcc_file_asm + file_asm_len, toks[tp].u.s, (size_t)l);
        file_asm_len += l; tp++;
    }
    expect(P1(')'));
    expect(P1(';'));
    if (lpcc_file_asm) { lpcc_file_asm[file_asm_len++] = '\n'; lpcc_file_asm[file_asm_len] = 0; }
}
static void external_decl(void) {
    skip_pragma_op();
    if (toks[tp].k == T_EOF) return;
    if (is_p(P1(';'))) { tp++; return; }          /* a stray ; at file scope (GNU allows it) */
    if (is_kw(KW_ASM)) { file_asm(); return; }
    if (is_kw(KW_STATIC_ASSERT)) { static_assert_decl(); return; }
    int storage;
    int dstart = tp;
    Type *base = declspec(&storage);
    int file_align = spec_align, file_inl = spec_inline;
    if (accept(P1(';'))) return;
    for (;;) {
        Decl d = declarator(base);
        { int aa = attr_align_of(dstart, tp); if (aa > file_align) file_align = aa; }
        if (d.name && attr_weak(dstart, tp + 1)) (d.ty->k == K_FUNC ? lab_f(d.name) : lab_g(d.name))->lweak = 1;
        if (toks[tp].k == T_ID && toks[tp].u.id->kw == KW_ASM && d.name) {      /* int f(void) __asm__("name"); */
            tp++;
            expect(P1('('));
            char nm[256];
            int nl_ = 0;
            while (toks[tp].k == T_STR) { int l = TLEN(&toks[tp]); if (nl_ + l >= (int)sizeof nm) fail(toks[tp].line, "asm label too long"); memcpy(nm + nl_, toks[tp].u.s, (size_t)l); nl_ += l; tp++; }
            expect(P1(')'));
            nm[nl_] = 0;
            (d.ty->k == K_FUNC ? lab_f(d.name) : lab_g(d.name))->asmname = xstrdup(nm);
        }
        if (!d.name) err("a declaration needs a name");
        if (storage == KW_TYPEDEF) declare(d.name, SK_TYPEDEF, d.ty);
        else if (d.ty->k == K_FUNC) {
            if (lpcc_arm64 && d.ty->k == K_FUNC) {          /* for the link check: structs cross to other compilers' code differently */
                int agg = d.ty->ret->k == K_STRUCT;
                for (int a = 0; a < d.ty->np; a++) if (d.ty->params[a]->k == K_STRUCT) agg = 1;
                if (agg) lab_f(d.name)->a64agg = 1;
            }
            if (lpcc_hosted && d.name->sym && d.name->sym->kind == SK_FUNC && !d.name->sym->pre && !same_type(d.name->sym->ty, d.ty, 0)) err("conflicting types for '%s'", d.name->s);
            Sym *s = declare(d.name, SK_FUNC, d.ty);
            s->pre = !toks[tp].line;     /* from a built-in header (line 0): a program may declare these as it likes, as with gcc's built-ins */
            s->label = lab_f(d.name);
            if (storage != KW_STATIC && storage != KW_TYPEDEF) { if (!file_inl || storage == KW_EXTERN) s->label->lextern = 1; else s->label->linl = 1; }
            if (storage == KW_STATIC) s->label->lstatic = 1;        /* a later declaration without 'static' keeps the internal linkage (C11 6.2.2) */
            if (is_p(P1('{'))) { function_body(d.name, d.ty, d.ty->pnames, storage); return; }
        } else {
            Id *label = lab_g(d.name);
            Type *ty = d.ty;
            Sym *s;
            if (storage == KW_EXTERN) { s = declare(d.name, SK_GLOBAL, ty); s->label = label; }
            else {
                if (storage == KW_STATIC) label->lstatic = 1;
                s = declare(d.name, SK_GLOBAL, ty);
                s->label = label;
                int hi = accept(P1('='));
                if (!hi && ty->k == K_ARR && ty->n < 0) err("array size missing");
                data_object(label, ty, hi, file_align);
            }
        }
        if (!accept(P1(','))) break;
    }
    expect(P1(';'));
}

/* ---------------------------------------------------------------- built-in C library (compiled lazily, per function) */
#include "prelude.inc"


/* built-in headers: sections of libc_head.h that start with a line  //# name.h  (the text before the first one is always compiled) */
static unsigned char hdr_done[64];
static int is_intrin_header(const char *n) {
    size_t l = strlen(n);
    return l > 8 && !strcmp(n + l - 8, "intrin.h") && strcmp(n, "cpuid.h");
}
static const char *builtin_header(const char *name, size_t *len) {
    if (is_intrin_header(name)) name = "immintrin.h";    /* emmintrin.h, wmmintrin.h, x86intrin.h ...: one header holds them all */
    static const char *const alias[][2] = {{"tgmath.h", "math.h"}, {"stdint.h", "inttypes.h"}, {"cstdint", "inttypes.h"}};
    for (size_t i = 0; i < sizeof alias / sizeof *alias; i++) if (!strcmp(name, alias[i][0])) name = alias[i][1];
    const char *p = PRELUDE_HEAD;
    int idx = 0;
    while ((p = strstr(p, "\n//# ")) != NULL) {
        p += 5;
        const char *e = strchr(p, '\n');
        size_t nl_ = (size_t)(e - p);
        const char *nx = strstr(e, "\n//# ");
        if (nl_ == strlen(name) && !memcmp(p, name, nl_)) {
            if (hdr_done[idx]) return NULL;
            hdr_done[idx] = 1;
            *len = (size_t)((nx ? nx + 1 : PRELUDE_HEAD + strlen(PRELUDE_HEAD)) - (e + 1));
            return e + 1;
        }
        idx++;
        p = e;
    }
    return NULL;
}
/* ---- hosted mode (-hosted, with -c): the C library's own headers are read from /usr/include; only what a compiler itself
 * must supply is built in */
static const char *const hosted_pre =
    "typedef long __builtin_va_list[3];\n"
    "#define __extension__\n"
    "#define _Pragma(x)\n"
    "#define __USER_LABEL_PREFIX__\n"
    "#define __GNUC_PATCHLEVEL__ 0\n"
    "#define __unix__ 1\n"
    "#define __unix 1\n"
    "#define __gnu_linux__ 1\n"
    "#define __linux 1\n"
    "#define __ELF__ 1\n"
    "#define __LP64__ 1\n"
    "#define _LP64 1\n"
    "#define __x86_64 1\n"
    "#define __amd64__ 1\n"
    "#define __SIZEOF_SHORT__ 2\n"
    "#define __SIZEOF_INT__ 4\n"
    "#define __SIZEOF_LONG__ 8\n"
    "#define __SIZEOF_LONG_LONG__ 8\n"
    "#define __SIZEOF_POINTER__ 8\n"
    "#define __SIZEOF_SIZE_T__ 8\n"
    "#define __SIZEOF_FLOAT__ 4\n"
    "#define __SIZEOF_DOUBLE__ 8\n"
    "#define __ORDER_LITTLE_ENDIAN__ 1234\n"
    "#define __ORDER_BIG_ENDIAN__ 4321\n"
    "#define __BYTE_ORDER__ 1234\n"
    "#define __SIZE_TYPE__ unsigned long\n"
    "#define __PTRDIFF_TYPE__ long\n"
    "#define __INT_MAX__ 2147483647\n"
    "#define __LONG_MAX__ 9223372036854775807L\n"
    "#define __SIZE_MAX__ 18446744073709551615UL\n"
    "#define __const const\n"
    "#define __signed__ signed\n"
    "static int __builtin_signbit(double x) { union { double d; unsigned long u; } v; v.d = x; return (int)(v.u >> 63); }\n"
    "static int __builtin_signbitf(float x) { union { float f; unsigned u; } v; v.f = x; return (int)(v.u >> 31); }\n"
    "#define __builtin_signbitl(x) __builtin_signbit((double)(x))\n"
    "#define __builtin___clear_cache(a, b) ((void)(a), (void)(b))\n"
    "#define __builtin_frame_address(n) __extension__({ void *fp_; __asm__ volatile (\".intel_syntax\\n mov %0, rbp\" : \"=r\"(fp_)); fp_; })\n"
    "static int __lpcc_cpu_supports(const char *n) {\n"
    "    unsigned a, b, c, d, c1, d1, b7 = 0;\n"
    "    __asm__ volatile (\".intel_syntax\\n cpuid\" : \"=a\"(a), \"=b\"(b), \"=c\"(c), \"=d\"(d) : \"a\"(0), \"c\"(0));\n"
    "    unsigned max = a;\n"
    "    __asm__ volatile (\".intel_syntax\\n cpuid\" : \"=a\"(a), \"=b\"(b), \"=c\"(c1), \"=d\"(d1) : \"a\"(1), \"c\"(0));\n"
    "    if (max >= 7) { __asm__ volatile (\".intel_syntax\\n cpuid\" : \"=a\"(a), \"=b\"(b7), \"=c\"(c), \"=d\"(d) : \"a\"(7), \"c\"(0)); }\n"
    "    int ymm = 0;\n"
    "    if (c1 & (1u << 27)) { unsigned lo, hi; __asm__ volatile (\".intel_syntax\\n mov ecx, 0\\n xgetbv\" : \"=a\"(lo), \"=d\"(hi) : : \"rcx\"); ymm = (lo & 6) == 6; }\n"
    "    static const struct { const char *nm; int reg, bit, avx; } f[] = {\n"
    "        {\"sse2\", 1, 26, 0}, {\"sse3\", 0, 0, 0}, {\"ssse3\", 0, 9, 0}, {\"sse4.1\", 0, 19, 0}, {\"sse4.2\", 0, 20, 0}, {\"popcnt\", 0, 23, 0}, {\"aes\", 0, 25, 0}, {\"pclmul\", 0, 1, 0},\n"
    "        {\"avx\", 0, 28, 1}, {\"fma\", 0, 12, 1}, {\"avx2\", 2, 5, 1}, {\"bmi\", 2, 3, 0}, {\"bmi2\", 2, 8, 0}, {\"adx\", 2, 19, 0}, {\"sha\", 2, 29, 0}};\n"
    "    for (int i = 0; i < (int)(sizeof f / sizeof *f); i++) {\n"
    "        const char *p = f[i].nm, *q = n;\n"
    "        while (*p && *p == *q) p++, q++;\n"
    "        if (*p || *q) continue;\n"
    "        unsigned r = f[i].reg == 0 ? c1 : f[i].reg == 1 ? d1 : b7;\n"
    "        return (r >> f[i].bit & 1) && (!f[i].avx || ymm);\n"
    "    }\n"
    "    return 0;\n"
    "}\n"
    "#define __builtin_cpu_init() ((void)0)\n"
    "#define __builtin_cpu_supports(n) __lpcc_cpu_supports(n)\n"
    "#define __builtin_va_start va_start\n"
    "#define __builtin_va_end va_end\n"
    "#define __builtin_va_arg va_arg\n"
    "#define __builtin_va_copy(d, s) ((d)[0] = (s)[0], (d)[1] = (s)[1], (d)[2] = (s)[2])\n"
    "#define __builtin_offsetof(t, m) ((unsigned long)&((t *)0)->m)\n"
    "#define __builtin_inf() (1.0 / 0.0)\n"
    "#define __builtin_inff() (1.0f / 0.0f)\n"
    "#define __builtin_huge_val() (1.0 / 0.0)\n"
    "#define __builtin_huge_valf() (1.0f / 0.0f)\n"
    "#define __builtin_nan(x) (0.0 / 0.0)\n"
    "#define __builtin_nanf(x) (0.0f / 0.0f)\n"
    "static unsigned short __builtin_bswap16(unsigned short x) { return (unsigned short)((x >> 8) | (x << 8)); }\n"
    "static unsigned __builtin_bswap32(unsigned x) { return (x >> 24) | ((x >> 8) & 0xff00) | ((x << 8) & 0xff0000) | (x << 24); }\n"
    "static unsigned long __builtin_bswap64(unsigned long x) { return ((unsigned long)__builtin_bswap32((unsigned)x) << 32) | __builtin_bswap32((unsigned)(x >> 32)); }\n";
static const char *hosted_header(const char *n) {
    static const char *const tab[][2] = {
        {"stddef.h", "#ifndef __LPCC_STDDEF\n#define __LPCC_STDDEF\ntypedef unsigned long size_t;\ntypedef long ptrdiff_t;\ntypedef int wchar_t;\ntypedef struct { _Alignas(16) char __c; } max_align_t;\n#define offsetof(t, m) ((size_t)&((t *)0)->m)\n#endif\n#ifndef NULL\n#define NULL ((void *)0)\n#endif\n"},
        {"stdarg.h", "#ifndef __LPCC_STDARG\n#define __LPCC_STDARG\ntypedef __builtin_va_list __gnuc_va_list;\n#define __GNUC_VA_LIST 1\n#ifndef __need___va_list\ntypedef __builtin_va_list va_list;\n#define va_copy(d, s) __builtin_va_copy(d, s)\n#define __va_copy(d, s) __builtin_va_copy(d, s)\n#endif\n#endif\n#if !defined __need___va_list && !defined __LPCC_VALIST\n#define __LPCC_VALIST\ntypedef __builtin_va_list va_list;\n#define va_copy(d, s) __builtin_va_copy(d, s)\n#define __va_copy(d, s) __builtin_va_copy(d, s)\n#endif\n#undef __need___va_list\n"},
        {"float.h", "#define FLT_RADIX 2\n#define FLT_ROUNDS 1\n#define FLT_EVAL_METHOD 0\n#define DECIMAL_DIG 21\n#define FLT_MANT_DIG 24\n#define DBL_MANT_DIG 53\n#define LDBL_MANT_DIG 64\n#define FLT_DIG 6\n#define DBL_DIG 15\n#define LDBL_DIG 18\n#define FLT_DECIMAL_DIG 9\n#define DBL_DECIMAL_DIG 17\n#define LDBL_DECIMAL_DIG 21\n#define FLT_MIN_EXP (-125)\n#define DBL_MIN_EXP (-1021)\n#define LDBL_MIN_EXP (-16381)\n#define FLT_MAX_EXP 128\n#define DBL_MAX_EXP 1024\n#define LDBL_MAX_EXP 16384\n#define FLT_MIN_10_EXP (-37)\n#define DBL_MIN_10_EXP (-307)\n#define LDBL_MIN_10_EXP (-4931)\n#define FLT_MAX_10_EXP 38\n#define DBL_MAX_10_EXP 308\n#define LDBL_MAX_10_EXP 4932\n#define FLT_MAX 3.40282346638528859812e+38F\n#define DBL_MAX 1.79769313486231570815e+308\n#define LDBL_MAX 1.18973149535723176502e+4932L\n#define FLT_MIN 1.17549435082228750797e-38F\n#define DBL_MIN 2.22507385850720138309e-308\n#define LDBL_MIN 3.36210314311209350626e-4932L\n#define FLT_EPSILON 1.19209289550781250000e-7F\n#define DBL_EPSILON 2.22044604925031308085e-16\n#define LDBL_EPSILON 1.08420217248550443401e-19L\n"},
        {"stdatomic.h", "#ifndef __LPCC_STDATOMIC\n#define __LPCC_STDATOMIC\n#include <stddef.h>\n#include <stdint.h>\ntypedef enum { memory_order_relaxed, memory_order_consume, memory_order_acquire, memory_order_release, memory_order_acq_rel, memory_order_seq_cst } memory_order;\ntypedef _Bool atomic_bool; typedef char atomic_char; typedef signed char atomic_schar; typedef unsigned char atomic_uchar;\ntypedef short atomic_short; typedef unsigned short atomic_ushort; typedef int atomic_int; typedef unsigned int atomic_uint;\ntypedef long atomic_long; typedef unsigned long atomic_ulong; typedef long long atomic_llong; typedef unsigned long long atomic_ullong;\ntypedef unsigned long atomic_size_t; typedef long atomic_ssize_t; typedef long atomic_intptr_t; typedef unsigned long atomic_uintptr_t; typedef long atomic_ptrdiff_t;\ntypedef struct { unsigned char __f; } atomic_flag;\n#define ATOMIC_VAR_INIT(v) (v)\n#define ATOMIC_FLAG_INIT {0}\n#define atomic_init(p, v) ((void)(*(p) = (v)))\n#define atomic_load_explicit(p, m) __atomic_load_n(p, m)\n#define atomic_load(p) __atomic_load_n(p, 5)\n#define atomic_store_explicit(p, v, m) __atomic_store_n(p, v, m)\n#define atomic_store(p, v) __atomic_store_n(p, v, 5)\n#define atomic_exchange(p, v) __atomic_exchange_n(p, v, 5)\n#define atomic_exchange_explicit(p, v, m) __atomic_exchange_n(p, v, m)\n#define atomic_compare_exchange_strong(p, e, d) __atomic_compare_exchange_n(p, e, d, 0, 5, 5)\n#define atomic_compare_exchange_weak(p, e, d) __atomic_compare_exchange_n(p, e, d, 1, 5, 5)\n#define atomic_compare_exchange_strong_explicit(p, e, d, s, f) __atomic_compare_exchange_n(p, e, d, 0, s, f)\n#define atomic_compare_exchange_weak_explicit(p, e, d, s, f) __atomic_compare_exchange_n(p, e, d, 1, s, f)\n#define atomic_fetch_add(p, v) __atomic_fetch_add(p, v, 5)\n#define atomic_fetch_add_explicit(p, v, m) __atomic_fetch_add(p, v, m)\n#define atomic_fetch_sub(p, v) __atomic_fetch_sub(p, v, 5)\n#define atomic_fetch_sub_explicit(p, v, m) __atomic_fetch_sub(p, v, m)\n#define atomic_fetch_or(p, v) __atomic_fetch_or(p, v, 5)\n#define atomic_fetch_or_explicit(p, v, m) __atomic_fetch_or(p, v, m)\n#define atomic_fetch_and(p, v) __atomic_fetch_and(p, v, 5)\n#define atomic_fetch_and_explicit(p, v, m) __atomic_fetch_and(p, v, m)\n#define atomic_fetch_xor(p, v) __atomic_fetch_xor(p, v, 5)\n#define atomic_fetch_xor_explicit(p, v, m) __atomic_fetch_xor(p, v, m)\n#define atomic_flag_test_and_set(p) ((_Bool)__atomic_exchange_n(&(p)->__f, 1, 5))\n#define atomic_flag_test_and_set_explicit(p, m) atomic_flag_test_and_set(p)\n#define atomic_flag_clear(p) __atomic_store_n(&(p)->__f, 0, 5)\n#define atomic_flag_clear_explicit(p, m) atomic_flag_clear(p)\n#define atomic_thread_fence(m) __sync_synchronize()\n#define atomic_signal_fence(m) ((void)0)\n#endif\n"},
        {"stdbool.h", "#define bool _Bool\n#define true 1\n#define false 0\n#define __bool_true_false_are_defined 1\n"},
        {"stdalign.h", "#define alignas _Alignas\n#define alignof _Alignof\n#define __alignas_is_defined 1\n#define __alignof_is_defined 1\n"},
        {"stdnoreturn.h", "#define noreturn _Noreturn\n"},
        {"limits.h", "#ifndef __LPCC_LIMITS\n#define __LPCC_LIMITS\n#define CHAR_BIT 8\n#define SCHAR_MIN (-128)\n#define SCHAR_MAX 127\n#define UCHAR_MAX 255\n#define CHAR_MIN (-128)\n#define CHAR_MAX 127\n#define MB_LEN_MAX 16\n#define SHRT_MIN (-32768)\n#define SHRT_MAX 32767\n#define USHRT_MAX 65535\n#define INT_MIN (-2147483647 - 1)\n#define INT_MAX 2147483647\n#define UINT_MAX 4294967295u\n#define LONG_MIN (-9223372036854775807L - 1)\n#define LONG_MAX 9223372036854775807L\n#define ULONG_MAX 18446744073709551615UL\n#define LLONG_MIN (-9223372036854775807LL - 1)\n#define LLONG_MAX 9223372036854775807LL\n#define ULLONG_MAX 18446744073709551615ULL\n#define SSIZE_MAX LONG_MAX\n#include <linux/limits.h>\n#ifndef __ANDROID__\n#include <bits/posix1_lim.h>\n#include <bits/posix2_lim.h>\n#endif\n#define IOV_MAX 1024\n#endif\n"},
    };
    for (size_t i = 0; i < sizeof tab / sizeof *tab; i++) if (!strcmp(n, tab[i][0])) return tab[i][1];
    return NULL;
}
static void compile_text(const char *src, size_t n) {
    TokVec raw = {0};
    lex(src, n, &raw);
    TokVec saved = pp_out;
    memset(&pp_out, 0, sizeof pp_out);
    preprocess(&raw, "");
    free(raw.a);
    toks = pp_out.a; ntoks = pp_out.n; tp = 0;
    while (toks[tp].k != T_EOF) external_decl();
    free(pp_out.a);
    pp_out = saved;
}

typedef struct { Id *id; Id *deps[8]; int ndeps; const char *src; size_t len; int done; } Chunk;
static VEC(Chunk) chunks;
static VEC(int) want;
static void parse_chunks(void) {
    const char *p = PRELUDE_LIB;
    const char *end = p + strlen(p);
    while ((p = strstr(p, "//@ ")) != NULL) {
        const char *hs = p + 4;
        const char *he = strchr(hs, '\n');
        Chunk c;
        memset(&c, 0, sizeof c);
        const char *colon = strstr(hs, " : ");
        c.id = intern(hs, (int)(colon - hs));
        const char *d = colon + 3;
        while (d < he) {
            while (d < he && *d == ' ') d++;
            const char *e = d;
            while (e < he && *e != ' ') e++;
            if (e > d) c.deps[c.ndeps++] = intern(d, (int)(e - d));
            d = e;
        }
        c.src = he + 1;
        const char *nx = strstr(c.src, "\n//@ ");
        c.len = (size_t)((nx ? nx : end) - c.src);
        VPUSH(chunks, c);
        p = nx ? nx + 1 : end;
    }
}
static int find_chunk(Id *id) {
    for (int i = 0; i < chunks.n; i++) if (chunks.a[i].id == id) return i;
    return -1;
}
static void need_chunk(int i) {
    if (chunks.a[i].done) return;
    chunks.a[i].done = 1;
    for (int d = 0; d < chunks.a[i].ndeps; d++) { int j = find_chunk(chunks.a[i].deps[d]); if (j >= 0) need_chunk(j); }
    VPUSH(want, i);
}
static void compile_lib(Tok *user, int n) {
    parse_chunks();
    for (int c = 0; c < chunks.n; c++) chunks.a[c].id->chunk = c + 1;
    char *used = calloc((size_t)chunks.n + 1, 1);
    for (int i = 0; i < n; i++) if (user[i].k == T_ID && user[i].line && user[i].u.id->chunk) used[user[i].u.id->chunk - 1] = 1;
    for (int i = 0; i < n; i++) if (user[i].k == T_ID && user[i].line && (user[i].u.id->kw == KW_INT128 || (user[i].u.id->xcls & 16))) {
        static const char *const hf[] = {"__udivti3", "__umodti3", "__divti3", "__modti3", "__ashlti3", "__lshrti3", "__ashrti3"};      /* 16-byte division and variable shifts are runtime calls */
        for (int q = 0; q < 7; q++) { Id *h = intern_s(hf[q]); if (h->chunk) used[h->chunk - 1] = 1; }
        break;
    }
    if (lpcc_san) { Id *uf = intern_s("__ub_fail"); if (uf->chunk) used[uf->chunk - 1] = 1; }
    for (int c = 0; c < chunks.n; c++) if (used[c]) need_chunk(c);
    free(used);
    for (int i = 0; i < want.n; i++) compile_text(chunks.a[want.a[i]].src, chunks.a[want.a[i]].len);
}

/* ---------------------------------------------------------------- driver and linker */
static void entry_code(void) {
    def_label(intern_s("_start"), 1, cpos());
    i_ld(RDI, RSP, 0, LD_Q);
    i_lea(RSI, RSP, 8);
    B(0x48); B(0x8D); B(0x54); B(0xFE); B(0x08);                /* lea rdx, [rsi + rdi*8 + 8]: envp */
    i_mov_sym(RAX, lab_g(intern_s("__environ")));
    i_st(RAX, 0, RDX, 8);
    i_call_sym(lab_f(ID_main));
    i_mov_rr(RDI, RAX);
    i_call_sym(lab_f(intern_s("__fini")));                     /* runs atexit handlers when the program uses them */
    dlabel(lab_g(intern_s("__environ")), 8); dzero(8);
    def_label(lab_f(intern_s("__syscall")), 1, cpos());
    i_mov_rr(RAX, RDI);
    i_mov_rr(RDI, RSI);
    i_mov_rr(RSI, RDX);
    i_mov_rr(RDX, RCX);
    i_syscall();
    i_ret();
    {   /* math helpers on SSE4.1: double f(double) in xmm0 */
        static const struct { const char *n; u8 op, imm; } mf[] = {{"__sqrt", 0, 0}, {"__floor", 0x0B, 9}, {"__ceil", 0x0B, 10}, {"__trunc", 0x0B, 11}, {"__rint", 0x0B, 4}};
        for (int i = 0; i < 5; i++) {
            def_label(lab_f(intern_s(mf[i].n)), 1, cpos());
            if (!mf[i].op) { B(0xF2); B(0x0F); B(0x51); B(0xC0); }       /* sqrtsd xmm0, xmm0 */
            else { B(0x66); B(0x0F); B(0x3A); B(mf[i].op); B(0xC0); B(mf[i].imm); }   /* roundsd xmm0, xmm0, imm */
            i_ret();
        }
    }
    {   /* setjmp / longjmp (jmp_buf: rbx rbp r12-r15 rsp rip) and the signal return trampoline */
        static const u8 sj[] = {0x48,0x89,0x1F, 0x48,0x89,0x6F,0x08, 0x4C,0x89,0x67,0x10, 0x4C,0x89,0x6F,0x18, 0x4C,0x89,0x77,0x20, 0x4C,0x89,0x7F,0x28,
                                0x48,0x8D,0x54,0x24,0x08, 0x48,0x89,0x57,0x30, 0x48,0x8B,0x14,0x24, 0x48,0x89,0x57,0x38, 0x31,0xC0, 0xC3};
        static const u8 lj[] = {0x89,0xF0, 0x85,0xC0, 0x75,0x02, 0xFF,0xC0, 0x48,0x8B,0x1F, 0x48,0x8B,0x6F,0x08, 0x4C,0x8B,0x67,0x10, 0x4C,0x8B,0x6F,0x18,
                                0x4C,0x8B,0x77,0x20, 0x4C,0x8B,0x7F,0x28, 0x48,0x8B,0x67,0x30, 0xFF,0x67,0x38};
        static const u8 sr[] = {0xB8,0x0F,0,0,0, 0x0F,0x05};
        def_label(lab_f(intern_s("setjmp")), 1, cpos()); def_label(lab_f(intern_s("_setjmp")), 1, cpos());
        for (size_t i = 0; i < sizeof sj; i++) B(sj[i]);
        def_label(lab_f(intern_s("longjmp")), 1, cpos()); def_label(lab_f(intern_s("_longjmp")), 1, cpos());
        for (size_t i = 0; i < sizeof lj; i++) B(lj[i]);
        def_label(lab_f(intern_s("__sigreturn")), 1, cpos());
        for (size_t i = 0; i < sizeof sr; i++) B(sr[i]);
    }
    {   /* compare-and-swap primitives for <stdatomic.h>: long __casN(void *p, long expected, long desired) returns the old value */
        static const u8 c8[] = {0x48,0x89,0xF0, 0xF0,0x48,0x0F,0xB1,0x17, 0xC3};
        static const u8 c4[] = {0x89,0xF0, 0xF0,0x0F,0xB1,0x17, 0xC3};
        static const u8 c2[] = {0x89,0xF0, 0x66,0xF0,0x0F,0xB1,0x17, 0x0F,0xB7,0xC0, 0xC3};
        static const u8 c1[] = {0x89,0xF0, 0xF0,0x0F,0xB0,0x17, 0x0F,0xB6,0xC0, 0xC3};
        static const u8 mf[] = {0x0F,0xAE,0xF0, 0xC3};
        def_label(lab_f(intern_s("__cas8")), 1, cpos()); for (size_t i = 0; i < sizeof c8; i++) B(c8[i]);
        def_label(lab_f(intern_s("__cas4")), 1, cpos()); for (size_t i = 0; i < sizeof c4; i++) B(c4[i]);
        def_label(lab_f(intern_s("__cas2")), 1, cpos()); for (size_t i = 0; i < sizeof c2; i++) B(c2[i]);
        def_label(lab_f(intern_s("__cas1")), 1, cpos()); for (size_t i = 0; i < sizeof c1; i++) B(c1[i]);
        def_label(lab_f(intern_s("__a_fence")), 1, cpos()); for (size_t i = 0; i < sizeof mf; i++) B(mf[i]);
    }
    {   /* long __clone(fn, stack_top, arg, tid_ptr): starts a thread that runs fn(arg) and exits with its result */
        static const u8 cl[] = {
            0x48,0x83,0xEE,0x10,                 /* sub rsi, 16 */
            0x48,0x89,0x3E,                      /* mov [rsi], rdi */
            0x48,0x89,0x56,0x08,                 /* mov [rsi+8], rdx */
            0x49,0x89,0xCA,                      /* mov r10, rcx */
            0xBF,0x00,0x0F,0x35,0x00,            /* mov edi, 0x350F00 (VM FS FILES SIGHAND THREAD SYSVSEM PARENT_SETTID CHILD_CLEARTID) */
            0x48,0x89,0xCA,                      /* mov rdx, rcx: ptid */
            0x4D,0x31,0xC0,                      /* xor r8, r8 */
            0xB8,0x38,0x00,0x00,0x00,            /* mov eax, 56 */
            0x0F,0x05,                           /* syscall */
            0x85,0xC0,                           /* test eax, eax */
            0x74,0x01,                           /* jz child */
            0xC3,                                /* ret */
            0x31,0xED,                           /* child: xor ebp, ebp */
            0x58,                                /* pop rax */
            0x5F,                                /* pop rdi */
            0xFF,0xD0,                           /* call rax */
            0x89,0xC7,                           /* mov edi, eax */
            0xB8,0x3C,0x00,0x00,0x00,            /* mov eax, 60 */
            0x0F,0x05};                          /* syscall */
        def_label(lab_f(intern_s("__clone")), 1, cpos()); for (size_t i = 0; i < sizeof cl; i++) B(cl[i]);
    }
    def_label(lab_f(intern_s("__syscall6")), 1, cpos());       /* n, a, b, c, d, e, f: the system call number and six arguments */
    i_mov_rr(RAX, RDI);
    i_mov_rr(RDI, RSI);
    i_mov_rr(RSI, RDX);
    i_mov_rr(RDX, RCX);
    i_mov_rr(R10, R8);
    i_mov_rr(R8, R9);
    i_ld(R9, RSP, 8, LD_Q);
    i_syscall();
    i_ret();
}

typedef VEC(u8) Bytes;
static void le(Bytes *b, u64 v, int n) { for (int i = 0; i < n; i++) VPUSH(*b, (u8)(v >> (8 * i))); }
static const char *label_name(Id *l) { return l->asmname ? l->asmname : l->s + 2; }

static i64 bss_base_;
static i64 sym_addr(Id *l, i64 code_base, i64 data_base, i64 str_base) {
    if (l->ltype == 1) return code_base + l->loff;
    if (l->ltype == 2) return data_base + l->loff;
    if (l->ltype == 4) return bss_base_ + l->loff;
    return str_base + l->loff;
}

typedef struct { i64 g0, g1; } Gap;
static int cmp_int(const void *a, const void *b) { int x = *(const int *)a, y = *(const int *)b; return x < y ? -1 : x > y; }
/* page-aligned runs of zeros inside the data (not its end) that are big enough to be left out of the file: the kernel zero-fills them */
static int find_gaps(Gap *g, int max) {
    int *dp = malloc(sizeof(int) * (size_t)(dfix.n + 1));
    for (int k = 0; k < dfix.n; k++) dp[k] = dfix.a[k].pos;
    qsort(dp, (size_t)dfix.n, sizeof(int), cmp_int);
    i64 lim = dreal < dlen ? dreal : dlen, i = 0;
    int ng = 0, k = 0;
    while (i < lim && ng < max) {
        while (k < dfix.n && dp[k] + 8 <= i) k++;
        if (k < dfix.n && dp[k] <= i) { i = dp[k] + 8; continue; }
        if (dbytes[i]) { i++; continue; }
        i64 st = i, lim2 = k < dfix.n && dp[k] < lim ? dp[k] : lim;
        while (i < lim2 && !dbytes[i]) i++;
        if (i >= lim) break;                                  /* the zeros that end the data cost nothing anyway */
        i64 g0 = (st + 4095) / 4096 * 4096, g1 = i / 4096 * 4096;
        if (g1 - g0 >= 16384) { g[ng].g0 = g0; g[ng].g1 = g1; ng++; }
    }
    free(dp);
    return ng;
}

static u8 *link_exe(size_t *outn) {
    const i64 base = lpcc_pie ? 0 : 0x400000;
    Gap gaps[32];
    int ng = find_gaps(gaps, 32);
    int hdr = 64 + 56 * (1 + ng);
    i64 code_base = base + hdr;
    int stub_at = align_up(clen, 16);
    int data_off = stub_at + (lpcc_pie ? align_up(64 + 8 * (dfix.n + 1), 16) : 0);
    i64 data_base = code_base + data_off;
    int str_len = align_up(slen, 16);                 /* code, strings, data, .bss: the zeros that end the data need no bytes in the file */
    i64 str_base = data_base;
    data_base += str_len;
    data_base = (data_base + dmaxal - 1) / dmaxal * dmaxal;
    if (ng) data_base = (data_base + 4095) / 4096 * 4096;     /* data pieces start on pages, so the zero gaps between them can be left out */
    bss_base_ = (data_base + dlen + bmaxal - 1) / bmaxal * bmaxal;
    for (int i = 0; i < fixs.n; i++) {
        Fix *f = &fixs.a[i];
        if (!f->lab->ltype) fail(0, "undefined symbol '%s'", label_name(f->lab));
        put32(code, f->pos, sym_addr(f->lab, code_base, data_base, str_base) + (f->kind == 3 ? f->off : 0) - (code_base + f->pos + 4));
    }
    for (int i = 0; i < dfix.n; i++) {
        Fix *f = &dfix.a[i];
        if (!f->lab->ltype) fail(0, "undefined symbol '%s'", label_name(f->lab));
        i64 ad = sym_addr(f->lab, code_base, data_base, str_base) + f->off;
        dmat(f->pos + 8);
        for (int k = 0; k < 8; k++) dbytes[f->pos + k] = (u8)(ad >> (8 * k));
    }
    int dfile = dreal < dlen ? dreal : dlen;
    while (dfile > 0 && !dbytes[dfile - 1]) dfile--;
    i64 dfoff = data_base - base;                      /* the file offset of the data's first piece */
    i64 pfo[33], pstart[33], pend[33];                 /* piece j: data [pstart, pend) at file offset pfo */
    for (int j = 0; j <= ng; j++) {
        pstart[j] = j ? gaps[j - 1].g1 : 0;
        pend[j] = j < ng ? gaps[j].g0 : dfile;
        if (j == 0) pfo[j] = dfoff; else pfo[j] = (pfo[j - 1] + (pend[j - 1] - pstart[j - 1]) + 4095) / 4096 * 4096;
    }
    i64 filesz = ng ? pfo[ng] + (pend[ng] - pstart[ng]) : dfoff + dfile;
    Bytes h = {0};
    static const u8 ident[16] = {0x7f, 0x45, 0x4c, 0x46, 2, 1, 1};
    for (int i = 0; i < 16; i++) VPUSH(h, ident[i]);
    Id *st = intern_s("_start");
    le(&h, lpcc_pie ? 3 : 2, 2); le(&h, 0x3e, 2); le(&h, 1, 4); le(&h, (u64)(lpcc_pie ? code_base + stub_at : code_base + st->loff), 8); le(&h, 64, 8); le(&h, 0, 8); le(&h, 0, 4);
    le(&h, 64, 2); le(&h, 56, 2); le(&h, (u64)(1 + ng), 2); le(&h, 64, 2); le(&h, 0, 2); le(&h, 0, 2);
    i64 total = bss_base_ - base + bsslen;
    for (int j = 0; j <= ng; j++) {
        i64 off = j ? pfo[j] : 0, va = j ? data_base + pstart[j] : base;
        i64 fsz = j ? pend[j] - pstart[j] : (ng ? pfo[0] + pend[0] : filesz);
        i64 msz = j < ng ? data_base + pstart[j + 1] - va : base + total - va;
        if (!ng) { fsz = filesz; msz = total; }
        le(&h, 1, 4); le(&h, 7, 4); le(&h, (u64)off, 8); le(&h, (u64)va, 8); le(&h, (u64)va, 8); le(&h, (u64)fsz, 8); le(&h, (u64)msz, 8); le(&h, 0x1000, 8);
    }
    u8 *elf = calloc(1, (size_t)filesz);
    memcpy(elf, h.a, (size_t)h.n);
    memcpy(elf + hdr, code, (size_t)clen);
    if (slen) memcpy(elf + hdr + data_off, sbytes, (size_t)slen);
    if (lpcc_pie) {                                    /* the entry stub: base = where we are - where we were linked; every pointer slot in the table gets the base added */
        u8 *p = elf + hdr + stub_at;
        static const u8 code0[44] = {0x4C, 0x8D, 0x1D, 0, 0, 0, 0,  0x49, 0x81, 0xEB, 0, 0, 0, 0,  0x48, 0x8D, 0x35, 43, 0, 0, 0,
            0x48, 0x8B, 0x06,  0x48, 0x85, 0xC0,  0x74, 0x0A,  0x4D, 0x01, 0x1C, 0x03,  0x48, 0x83, 0xC6, 0x08,  0xEB, 0xEE,  0xE9, 0, 0, 0, 0};
        memcpy(p, code0, sizeof code0);
        put32(p, 10, code_base + stub_at + 7);
        put32(p, 40, code_base + st->loff - (code_base + stub_at + 44));
        for (int i = 0; i < dfix.n; i++) {
            u64 va = (u64)(data_base + dfix.a[i].pos);
            for (int k = 0; k < 8; k++) p[64 + 8 * i + k] = (u8)(va >> (8 * k));
        }
    }
    for (int j = 0; j <= ng; j++) if (pend[j] > pstart[j]) memcpy(elf + pfo[j], dbytes + pstart[j], (size_t)(pend[j] - pstart[j]));
    free(h.a);
    *outn = (size_t)filesz;
    return elf;
}

static int cmp_labels(const void *a, const void *b) { return strcmp((*(Id *const *)a)->s, (*(Id *const *)b)->s); }

typedef struct { i64 off; i64 sym; int type; i64 add; } Rel;
typedef struct { int name; int info, shndx; i64 value; } SymRec;

static int add_str(Bytes *tab, const char *s) {
    int o = tab->n;
    for (const char *p = s; *p; p++) VPUSH(*tab, (u8)*p);
    VPUSH(*tab, 0);
    return o;
}


/* drop static data, strings and .bss objects that nothing refers to (also the copies an abandoned IR attempt left behind) */
static int obj_owner(IdVec *ob, i64 pos) {
    int lo = 0, hi = ob->n - 1, r = -1;
    while (lo <= hi) { int m = (lo + hi) / 2; if (ob->a[m].off <= pos) { r = m; lo = m + 1; } else hi = m - 1; }
    return r;
}
/* an entry is live when its label still names this very spot (a tentative definition made twice leaves a stale entry) */
static int obj_live(Obj *o) { return o->id->loff == o->off && o->id->ltype; }
static void prune_sect(IdVec *ob, u8 *bytes, i64 *plen, int isdata, int tail_last) {
    int n = ob->n;
    if (!n) return;
    i64 rl = isdata ? dreal : *plen;             /* the bytes past rl are zeros that were never stored */
    i64 *delta = malloc(sizeof(i64) * (size_t)n);
    i64 cur = ob->a[0].off, realend = 0;
    int m = -1;                                  /* with tail_last: the object with the longest run of trailing zeros goes last, where the zeros need no bytes in the file */
    i64 mtz = 4095;
    if (tail_last) for (int i = 0; i < n; i++) {
        Obj *o = &ob->a[i];
        if (!obj_live(o) || !o->id->lmark) continue;
        i64 s = o->off, e = i + 1 < n ? ob->a[i + 1].off : *plen, r = e < rl ? e : rl, z = e - r;
        if (r < s) r = s, z = e - s;
        while (r > s && !bytes[r - 1]) { r--; z++; }
        if (z > mtz) { mtz = z; m = i; }
    }
    u8 *held = NULL; i64 hlen = 0, hhead = 0;
    for (int i = 0; i < n; i++) {
        Obj *o = &ob->a[i];
        i64 s = o->off, e = i + 1 < n ? ob->a[i + 1].off : *plen;
        delta[i] = 0;
        if (!obj_live(o)) { o->id = NULL; continue; }
        if (!o->id->lmark) { o->id->ltype = 0; o->id = NULL; continue; }
        i64 cp = (e < rl ? e : rl) - s;           /* the stored part of this object */
        if (cp < 0) cp = 0;
        if (i == m) {
            hlen = e - s; hhead = hlen - mtz; if (hhead > cp) hhead = cp;
            held = malloc((size_t)(hhead ? hhead : 1)); memcpy(held, bytes + s, (size_t)hhead);
            continue;
        }
        i64 nl = (cur + o->id->lal - 1) / o->id->lal * o->id->lal;
        if (bytes) {
            if (isdata) dgrow(nl + cp);
            bytes = isdata ? dbytes : bytes;
            if (cur < rl) memset(bytes + cur, 0, (size_t)((nl < rl ? nl : rl) - cur));
            memmove(bytes + nl, bytes + s, (size_t)cp);
            if (nl + cp < rl) memset(bytes + nl + cp, 0, (size_t)((nl + e - s < rl ? nl + e - s : rl) - (nl + cp)));
            if (cp && nl + cp > realend) realend = nl + cp;
        }
        delta[i] = nl - s; o->id->loff = nl; cur = nl + (e - s);
    }
    if (m >= 0) {
        Obj *o = &ob->a[m];
        i64 s = o->off, nl = (cur + o->id->lal - 1) / o->id->lal * o->id->lal;
        dgrow(nl + hhead); bytes = dbytes;
        if (cur < rl) memset(bytes + cur, 0, (size_t)((nl < rl ? nl : rl) - cur));
        memcpy(bytes + nl, held, (size_t)hhead);
        if (nl + hhead < rl) memset(bytes + nl + hhead, 0, (size_t)((nl + hlen < rl ? nl + hlen : rl) - (nl + hhead)));
        if (hhead && nl + hhead > realend) realend = nl + hhead;
        delta[m] = nl - s; o->id->loff = nl; cur = nl + hlen;
        free(held);
    }
    if (isdata) {
        int w = 0;
        for (int i = 0; i < dfix.n; i++) {
            Fix f = dfix.a[i];
            int o = obj_owner(ob, f.pos);
            if (o < 0) { dfix.a[w++] = f; continue; }
            if (!ob->a[o].id) continue;
            f.pos += (int)delta[o]; dfix.a[w++] = f;
        }
        dfix.n = w;
        dreal = (int)(realend < cur ? realend : cur);
    }
    *plen = cur;
    free(delta);
}
/* static functions that nothing reaches (from a non-static function, from data, or from a static function that is itself reached) lose their code */
static int frng_owner(int pos) {
    int lo = 0, hi = frng.n - 1;
    while (lo <= hi) { int m = (lo + hi) / 2; if (pos < frng.a[m].s) hi = m - 1; else if (pos >= frng.a[m].e) lo = m + 1; else return m; }
    return -1;
}
static int cmp_fix_pos(const void *a, const void *b) { int x = fixs.a[*(const int *)a].pos, y = fixs.a[*(const int *)b].pos; return x < y ? -1 : x > y; }
static int *cut_pre;          /* cut_pre[i]: bytes removed by the first i cuts */
static int cut_shift(const int *cs, const int *ce, int nc, int p) {      /* bytes removed in front of position p */
    int r = 0;
    int lo = 0, hi = nc - 1;
    while (lo <= hi) { int m = (lo + hi) / 2; if (ce[m] <= p) lo = m + 1; else hi = m - 1; }
    (void)cs; (void)ce;
    r = cut_pre[lo];
    return r;
}
static void prune_code(void) {
    if (!frng.n || getenv("LPCC_NOPRUNE")) return;
    for (int i = 1; i < frng.n; i++) if (frng.a[i].s < frng.a[i - 1].e) return;          /* ranges must be in order */
    for (int i = 0; i < frng.n; i++) { frng.a[i].id->fmark = 0; frng.a[i].id->fidx = i + 1; }
    int nf = fixs.n;
    int *ix = malloc(sizeof(int) * (size_t)(nf + 1));
    for (int i = 0; i < nf; i++) ix[i] = i;
    qsort(ix, (size_t)nf, sizeof(int), cmp_fix_pos);
    int *lo = malloc(sizeof(int) * (size_t)frng.n * 2), *hi = lo + frng.n;
    for (int i = 0; i < frng.n; i++) lo[i] = hi[i] = -1;
    for (int k = 0; k < nf; k++) {
        Fix *f = &fixs.a[ix[k]];
        int o = frng_owner(f->pos);
        if (o < 0) f->lab->fmark = 1;
        else { if (lo[o] < 0) lo[o] = k; hi[o] = k + 1; }
    }
    for (int i = 0; i < dfix.n; i++) dfix.a[i].lab->fmark = 1;
    for (int i = 0; i < frng.n; i++) if (!frng.a[i].id->lstatic && frng.a[i].id->lextern) frng.a[i].id->fmark = 1;     /* an inline function that also has an external definition is an entry point */
    VEC(int) work = {0};
    for (int i = 0; i < frng.n; i++) if (frng.a[i].id->fmark) VPUSH(work, i);
    while (work.n) {
        int o = work.a[--work.n];
        if (lo[o] < 0) continue;
        for (int k = lo[o]; k < hi[o]; k++) {
            Id *t = fixs.a[ix[k]].lab;
            if (!t->fmark) { t->fmark = 1; if (t->fidx) VPUSH(work, t->fidx - 1); }
        }
    }
    free(work.a); free(lo); free(ix);
    int nc = 0;
    int *cs = malloc(sizeof(int) * (size_t)frng.n * 2), *ce = cs + frng.n;
    for (int i = 0; i < frng.n; i++) if (!frng.a[i].id->fmark) { cs[nc] = frng.a[i].s; ce[nc] = frng.a[i].e; nc++; }
    free(cut_pre); cut_pre = malloc(sizeof(int) * ((size_t)nc + 1));
    cut_pre[0] = 0;
    for (int i = 0; i < nc; i++) cut_pre[i + 1] = cut_pre[i] + ce[i] - cs[i];
    if (nc) {
        int w = 0, r = 0;
        for (int i = 0; i < nc; i++) { memmove(code + w, code + r, (size_t)(cs[i] - r)); w += cs[i] - r; r = ce[i]; }
        memmove(code + w, code + r, (size_t)(clen - r));
        w += clen - r;
        int fw = 0;
        for (int i = 0; i < fixs.n; i++) {
            Fix f = fixs.a[i];
            if (frng_owner(f.pos) >= 0 && !frng.a[frng_owner(f.pos)].id->fmark) continue;
            f.pos -= cut_shift(cs, ce, nc, f.pos);
            fixs.a[fw++] = f;
        }
        fixs.n = fw;
        for (int i = 0; i < deflabels.n; i++) {
            Id *l = deflabels.a[i];
            if (l->ltype != 1) continue;
            if (l->fidx && !l->fmark) { l->ltype = 0; continue; }
            l->loff -= cut_shift(cs, ce, nc, (int)l->loff);
        }
        int cw = 0;
        for (int i = 0; i < cfi_fns.n; i++) {
            CfiFn f = cfi_fns.a[i];
            int o = frng_owner(f.start);
            if (o >= 0 && !frng.a[o].id->fmark) continue;
            f.start -= cut_shift(cs, ce, nc, f.start);
            cfi_fns.a[cw++] = f;
        }
        cfi_fns.n = cw;
        clen = w;
    }
    free(cs);
}

static void prune_data(int tail_last) {
    if (getenv("LPCC_NOPRUNE")) return;
    for (int i = 0; i < fixs.n; i++) fixs.a[i].lab->lmark = 1;
    IdVec *sets[3] = {&dobj, &sobj, &bobj};
    for (int k = 0; k < 3; k++) for (int i = 0; i < sets[k]->n; i++) { Id *l = sets[k]->a[i].id; if (k != 1 && !l->lstatic) l->lmark = 1; }
    for (int ch = 1; ch;) {
        ch = 0;
        for (int i = 0; i < dfix.n; i++) {
            int o = obj_owner(&dobj, dfix.a[i].pos);
            if (o >= 0 && obj_live(&dobj.a[o]) && dobj.a[o].id->lmark && !dfix.a[i].lab->lmark) { dfix.a[i].lab->lmark = 1; ch = 1; }
        }
    }
    i64 dl = dlen, sl = slen;
    prune_sect(&dobj, dbytes, &dl, 1, tail_last); dlen = (int)dl;
    prune_sect(&sobj, sbytes, &sl, 0, 0); slen = (int)sl;
    prune_sect(&bobj, NULL, &bsslen, 0, 0);
}

static int cmp_i64(const void *a, const void *b) { i64 x = *(const i64 *)a, y = *(const i64 *)b; return x < y ? -1 : x > y; }
static u8 *link_obj(size_t *outn) {
    int str_off = align_up(dlen, 16);                  /* .data = the data, padding, then the strings; written straight into the output (the zeros of a huge array stay untouched pages) */
    int ndata = str_off + slen;
    Bytes strtab = {0};
    VPUSH(strtab, 0);
    VEC(Id *) order = {0};
    for (int i = 0; i < deflabels.n; i++) {
        Id *l = deflabels.a[i];
        if (l->s[0] && l->s[1] == '_' && (l->s[0] == 'f' || l->s[0] == 'g') && l->ltype) VPUSH(order, l);
    }
    qsort(order.a, (size_t)order.n, sizeof(Id *), cmp_labels);
    VEC(SymRec) recs = {0};
    int nloc;
    for (int i = 0; i < order.n; i++) {
        Id *l = order.a[i];
        if (!l->lstatic) continue;
        SymRec r = {add_str(&strtab, label_name(l)), l->ltype == 1 ? 2 : 1, l->ltype == 1 ? 1 : l->ltype == 4 ? 11 : 2, l->loff};
        VPUSH(recs, r);
    }
    nloc = 4 + recs.n;
    for (int i = 0; i < order.n; i++) {
        Id *l = order.a[i];
        if (l->lstatic) continue;
        SymRec r = {add_str(&strtab, label_name(l)), l->lweak ? (l->ltype == 1 ? 0x22 : 0x21) : l->ltype == 1 ? 0x12 : 0x11, l->ltype == 1 ? 1 : l->ltype == 4 ? 11 : 2, l->loff};
        VPUSH(recs, r);
    }
    /* undefined symbols get a record on first use: remember them by label */
    for (int i = 0; lpcc_arm64 && i < order.n; i++)
        if (order.a[i]->ltype == 1 && order.a[i]->a64asm) fail(0, "aarch64: inline assembly (in '%s') is not supported yet", label_name(order.a[i]));
    VEC(Id *) undef = {0};
    VEC(Rel) rt = {0}, rd = {0};
    for (int i = 0; i < fixs.n; i++) {
        Fix *f = &fixs.a[i];
        Id *l = f->lab;
        if (lpcc_arm64) {                  /* 10: bl; 11: adrp + add of an address */
            int sec = l->ltype == 1 ? 1 : l->ltype == 4 ? 3 : 2;
            i64 add = l->ltype == 1 || l->ltype == 2 || l->ltype == 4 ? l->loff : str_off + l->loff;
            int sym = sec;
            if (!l->ltype) {
                if (l->a64agg) fail(0, "aarch64: '%s' takes or returns a struct and is not defined in this file (not supported yet)", label_name(l));
                if (!strncmp(label_name(l), "v", 1) && (strstr(label_name(l), "printf") || strstr(label_name(l), "scanf"))) fail(0, "aarch64: '%s' takes a va_list, which is not supported yet", label_name(l));
                int idx = -1;
                for (int k = 0; k < undef.n; k++) if (undef.a[k] == l) idx = k;
                if (idx < 0) { VPUSH(undef, l); idx = undef.n - 1; }
                sym = -1 - idx; add = 0;
            }
            if (f->kind == 10) { Rel r = {f->pos, sym, 283, add}; VPUSH(rt, r); }
            else {
                Rel hi = {f->pos, sym, l->ltype ? 275 : 311, add}, lo = {f->pos + 4, sym, l->ltype ? 277 : 312, add};
                if (!l->ltype) put32(code, f->pos + 4, 0xF9400000u | (code[f->pos] & 31) * 33u);        /* ldr r, [r]: through the GOT, r as the adrp has it */
                VPUSH(rt, hi); VPUSH(rt, lo);
            }
        } else if (l->ltype) {
            if (l->ltype == 1) put32(code, f->pos, l->loff - (f->pos + 4));
            else { Rel r = {f->pos, l->ltype == 4 ? 3 : 2, 2, (l->ltype == 2 || l->ltype == 4 ? l->loff : str_off + l->loff) - 4 + (f->kind == 3 ? f->off : 0)}; VPUSH(rt, r); }
        } else {
            int idx = -1;
            for (int k = 0; k < undef.n; k++) if (undef.a[k] == l) idx = k;
            if (idx < 0) { VPUSH(undef, l); idx = undef.n - 1; }
            if (f->kind == 0) { Rel r = {f->pos, -1 - idx, 4, -4}; VPUSH(rt, r); }
            else { code[f->pos - 2] = 0x8B; Rel r = {f->pos, -1 - idx, 42, -4}; VPUSH(rt, r); }
        }
    }
    for (int i = 0; i < dfix.n; i++) {
        Fix *f = &dfix.a[i];
        Id *l = f->lab;
        if (l->ltype == 1) { Rel r = {f->pos, 1, lpcc_arm64 ? 257 : 1, l->loff + f->off}; VPUSH(rd, r); }
        else if (l->ltype) { Rel r = {f->pos, l->ltype == 4 ? 3 : 2, lpcc_arm64 ? 257 : 1, (l->ltype == 2 || l->ltype == 4 ? l->loff : str_off + l->loff) + f->off}; VPUSH(rd, r); }
        else {
            int idx = -1;
            for (int k = 0; k < undef.n; k++) if (undef.a[k] == l) idx = k;
            if (idx < 0) { VPUSH(undef, l); idx = undef.n - 1; }
            Rel r = {f->pos, -1 - idx, lpcc_arm64 ? 257 : 1, f->off};
            VPUSH(rd, r);
        }
    }
    int first_undef = 4 + recs.n;
    for (int k = 0; k < undef.n; k++) {
        SymRec r = {add_str(&strtab, label_name(undef.a[k])), (u8)(undef.a[k]->lweak ? 0x20 : 0x10), 0, 0};
        VPUSH(recs, r);
    }
    Bytes symtab = {0};
    for (int k = 0; k < 24; k++) VPUSH(symtab, 0);
    for (int sx = 0; sx < 3; sx++) { int sec = sx < 2 ? sx + 1 : 11; le(&symtab, 0, 4); le(&symtab, 3, 1); le(&symtab, 0, 1); le(&symtab, (u64)sec, 2); le(&symtab, 0, 8); le(&symtab, 0, 8); }
    i64 *fstart = malloc(sizeof(i64) * (size_t)(recs.n ? recs.n : 1));
    int nfs = 0;
    for (int k = 0; k < recs.n; k++) if ((recs.a[k].info & 15) == 2 && recs.a[k].shndx == 1) fstart[nfs++] = (i64)recs.a[k].value;
    qsort(fstart, (size_t)nfs, sizeof(i64), cmp_i64);
    for (int k = 0; k < recs.n; k++) {
        SymRec *r = &recs.a[k];
        le(&symtab, (u64)r->name, 4); le(&symtab, (u64)r->info, 1); le(&symtab, 0, 1); le(&symtab, (u64)r->shndx, 2); le(&symtab, (u64)r->value, 8);
        u64 sz = 0;
        if ((r->info & 15) == 2 && r->shndx == 1) {           /* a function ends where the next one starts */
            i64 end = clen;
            int lo = 0, hi = nfs;                           /* first function start above this one (fstart is sorted) */
            while (lo < hi) { int mid = (lo + hi) / 2; if (fstart[mid] > r->value) hi = mid; else lo = mid + 1; }
            if (lo < nfs && fstart[lo] < end) end = fstart[lo];
            sz = (u64)(end - r->value);
        }
        le(&symtab, sz, 8);
    }
    free(fstart);
    Bytes rela_t = {0}, rela_d = {0};
    for (int k = 0; k < rt.n; k++) {
        Rel *r = &rt.a[k];
        i64 sym = r->sym < 0 ? first_undef + (-1 - r->sym) : r->sym;
        le(&rela_t, (u64)r->off, 8); le(&rela_t, ((u64)sym << 32) | (u64)r->type, 8); le(&rela_t, (u64)r->add, 8);
    }
    for (int k = 0; k < rd.n; k++) {
        Rel *r = &rd.a[k];
        i64 sym = r->sym < 0 ? first_undef + (-1 - r->sym) : r->sym;
        le(&rela_d, (u64)r->off, 8); le(&rela_d, ((u64)sym << 32) | (u64)r->type, 8); le(&rela_d, (u64)r->add, 8);
    }
    /* .eh_frame: one CIE, one FDE per function (the pc is relative to .text, patched by a PC32 relocation) */
    Bytes eh = {0}, rela_e = {0};
    VEC(Rel) rela_e_rel = {0};
    {
        static const u8 dwreg[16] = {0, 2, 1, 3, 7, 6, 4, 5, 8, 9, 10, 11, 12, 13, 14, 15};
        le(&eh, 0, 4);                                  /* length, patched */
        le(&eh, 0, 4); VPUSH(eh, 1); VPUSH(eh, 'z'); VPUSH(eh, 'R'); VPUSH(eh, 0);
        VPUSH(eh, 1); VPUSH(eh, 0x78); VPUSH(eh, 16); VPUSH(eh, 1); VPUSH(eh, 0x1b);
        VPUSH(eh, 0x0c); VPUSH(eh, 7); VPUSH(eh, 8); VPUSH(eh, 0x90); VPUSH(eh, 1);
        while (eh.n % 8) VPUSH(eh, 0);
        put32(eh.a, 0, eh.n - 4);
        for (int i = 0; i < cfi_fns.n; i++) {
            CfiFn *f = &cfi_fns.a[i];
            int end = i + 1 < cfi_fns.n ? cfi_fns.a[i + 1].start : (int)clen;
            int fs = eh.n;
            le(&eh, 0, 4); le(&eh, (u64)(fs + 4), 4);   /* length (patched), CIE pointer */
            { Rel r = {eh.n, 1, 2, f->start}; VPUSH(rela_e_rel, r); }
            le(&eh, 0, 4); le(&eh, (u64)(end - f->start), 4);
            VPUSH(eh, 0);                               /* augmentation data length */
            if (f->frame) {
                if (f->push) {
                    for (int k = 0; k < f->nsv; k++) { VPUSH(eh, (u8)(f->reg[k] >= 8 ? 0x42 : 0x41)); VPUSH(eh, 0x0e); VPUSH(eh, (u8)(16 + 8 * k)); VPUSH(eh, (u8)(0x80 | dwreg[f->reg[k]])); VPUSH(eh, (u8)(2 + k)); }
                    if (f->sub) { VPUSH(eh, (u8)(0x40 | f->sub)); VPUSH(eh, 0x0e); int c = f->cfa; do { u8 b = c & 127; c >>= 7; VPUSH(eh, c ? b | 128 : b); } while (c); }
                }
                else if (f->cfa) { VPUSH(eh, 0x47); VPUSH(eh, 0x0e); { int c = f->cfa; do { u8 b = c & 127; c >>= 7; VPUSH(eh, c ? b | 128 : b); } while (c); } }
                else {
                VPUSH(eh, 0x41); VPUSH(eh, 0x0e); VPUSH(eh, 16); VPUSH(eh, 0x86); VPUSH(eh, 2);
                VPUSH(eh, 0x43); VPUSH(eh, 0x0d); VPUSH(eh, 6);
                }
                for (int k = 0; k < f->nsv && !f->push; k++) { VPUSH(eh, (u8)(0x80 | dwreg[f->reg[k]])); VPUSH(eh, (u8)((16 - f->off[k]) / 8)); }
            }
            while ((eh.n - fs) % 8) VPUSH(eh, 0);
            put32(eh.a, fs, eh.n - fs - 4);
        }
        le(&eh, 0, 4);
        for (int k = 0; k < rela_e_rel.n; k++) { Rel *r = &rela_e_rel.a[k]; le(&rela_e, (u64)r->off, 8); le(&rela_e, ((u64)r->sym << 32) | (u64)r->type, 8); le(&rela_e, (u64)r->add, 8); }
    }
    if (lpcc_arm64) { eh.n = 0; rela_e.n = 0; }          /* no unwind tables yet */
    Bytes shstr = {0};
    VPUSH(shstr, 0);
    int n_text = add_str(&shstr, ".text"), n_data = add_str(&shstr, ".data"), n_note = add_str(&shstr, ".note.GNU-stack"), n_rt = add_str(&shstr, ".rela.text"),
        n_rd = add_str(&shstr, ".rela.data"), n_sym = add_str(&shstr, ".symtab"), n_str = add_str(&shstr, ".strtab"), n_shs = add_str(&shstr, ".shstrtab"), n_eh = add_str(&shstr, ".eh_frame"), n_reh = add_str(&shstr, ".rela.eh_frame"), n_bss = add_str(&shstr, ".bss");
    struct { const u8 *p; int n; int al; int off; } parts[9] = {
        {code, clen, 16, 0}, {NULL, ndata, 16, 0}, {rela_t.a, rela_t.n, 8, 0}, {rela_d.a, rela_d.n, 8, 0}, {symtab.a, symtab.n, 8, 0}, {strtab.a, strtab.n, 1, 0}, {shstr.a, shstr.n, 1, 0}, {eh.a, eh.n, 8, 0}, {rela_e.a, rela_e.n, 8, 0}};
    int pos = 64;
    for (int k = 0; k < 9; k++) { pos = align_up(pos, parts[k].al); parts[k].off = pos; pos += parts[k].n; }
    pos = align_up(pos, 8);
    int shoff = pos;
    Bytes sh = {0};
    for (int k = 0; k < 64; k++) VPUSH(sh, 0);
#define SH(name, ty, flags, off, size, link, info, al, ent) do { le(&sh, (u64)(name), 4); le(&sh, (u64)(ty), 4); le(&sh, (u64)(flags), 8); le(&sh, 0, 8); le(&sh, (u64)(off), 8); \
        le(&sh, (u64)(size), 8); le(&sh, (u64)(link), 4); le(&sh, (u64)(info), 4); le(&sh, (u64)(al), 8); le(&sh, (u64)(ent), 8); } while (0)
    SH(n_text, 1, 6, parts[0].off, parts[0].n, 0, 0, 16, 0);
    SH(n_data, 1, 3, parts[1].off, parts[1].n, 0, 0, dmaxal, 0);
    SH(n_note, 1, 0, pos, 0, 0, 0, 1, 0);
    SH(n_rt, 4, 0x40, parts[2].off, parts[2].n, 6, 1, 8, 24);
    SH(n_rd, 4, 0x40, parts[3].off, parts[3].n, 6, 2, 8, 24);
    SH(n_sym, 2, 0, parts[4].off, parts[4].n, 7, nloc, 8, 24);
    SH(n_str, 3, 0, parts[5].off, parts[5].n, 0, 0, 1, 0);
    SH(n_shs, 3, 0, parts[6].off, parts[6].n, 0, 0, 1, 0);
    SH(n_eh, 1, 2, parts[7].off, parts[7].n, 0, 0, 8, 0);
    SH(n_reh, 4, 0x40, parts[8].off, parts[8].n, 6, 9, 8, 24);
    SH(n_bss, 8, 3, pos, bsslen, 0, 0, bmaxal, 0);
    Bytes hd = {0};
    static const u8 ident[16] = {0x7f, 0x45, 0x4c, 0x46, 2, 1, 1};
    for (int i = 0; i < 16; i++) VPUSH(hd, ident[i]);
    le(&hd, 1, 2); le(&hd, lpcc_arm64 ? 183 : 0x3e, 2); le(&hd, 1, 4); le(&hd, 0, 8); le(&hd, 0, 8); le(&hd, (u64)shoff, 8); le(&hd, 0, 4);
    le(&hd, 64, 2); le(&hd, 0, 2); le(&hd, 0, 2); le(&hd, 64, 2); le(&hd, 12, 2); le(&hd, 8, 2);
    size_t total = (size_t)shoff + (size_t)sh.n;
    u8 *out = calloc(1, total);
    memcpy(out, hd.a, (size_t)hd.n);
    for (int k = 0; k < 9; k++) if (parts[k].n && parts[k].p) memcpy(out + parts[k].off, parts[k].p, (size_t)parts[k].n);
    if (dreal) memcpy(out + parts[1].off, dbytes, (size_t)dreal);
    if (slen) memcpy(out + parts[1].off + str_off, sbytes, (size_t)slen);
    memcpy(out + shoff, sh.a, (size_t)sh.n);
    *outn = total;
    return out;
}

typedef struct { u8 *data; size_t n; int code_size; } Result;

static void reset_macros(void) {
    Macro *ml = xalloc(sizeof(Macro)), *mf = xalloc(sizeof(Macro));
    ml->special = 1; mf->special = 2;
    ID_line->macro = ml; ID_file->macro = mf;
}

static int compile(const char *src, size_t n, const char *name, int obj, Result *res) {
    ir_inl_reset();
    if (setjmp(err_jmp)) return 1;
    init_ids();
    cur_file = name;
    reset_macros();
    scope_mark.n = 0; scope_vla.n = 0; symstack.n = 0;
    cfi_fns.n = 0; vol_tmp.n = 0; in_body = in_params = vol_par = 0;
    push_scope();
    if (lpcc_arm64) {
        if (!obj) fail(0, "aarch64: only object files (-c) for now; link with clang");
        lpcc_novec = 1; lpcc_vec = 0;
    }
    if (!obj) entry_code();
    if (obj) { lpcc_san = 0; compile_text("#define __LPCC_OBJ 1\n", 21); }
    {
        time_t now = time(NULL);
        struct tm tmv;
        char dl[96];
#ifdef _WIN32
        (void)gmtime_s(&tmv, &now);
#else
        gmtime_r(&now, &tmv);
#endif
        static const char *const mon[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        int dn = snprintf(dl, sizeof dl, "#define __DATE__ \"%s %2d %d\"\n#define __TIME__ \"%02d:%02d:%02d\"\n", mon[tmv.tm_mon], tmv.tm_mday, tmv.tm_year + 1900, tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
        compile_text(dl, (size_t)dn);
    }
    memset(hdr_done, 0, sizeof hdr_done);
    if (lpcc_hosted) {
        const char *sec = strstr(PRELUDE_HEAD, "typedef unsigned long size_t;");       /* the predefined macros and __int128 helpers */
        compile_text(PRELUDE_HEAD, sec ? (size_t)(sec - PRELUDE_HEAD) : 0);
        compile_text(hosted_pre, strlen(hosted_pre));
    } else { const char *sec = strstr(PRELUDE_HEAD, "\n//# "); compile_text(PRELUDE_HEAD, sec ? (size_t)(sec - PRELUDE_HEAD) + 1 : strlen(PRELUDE_HEAD)); }
    if (lpcc_arm64) { const char *a = "#undef __x86_64__\n#undef __x86_64\n#undef __amd64__\n#define __aarch64__ 1\n#define __ANDROID__ 1\n#define __ANDROID_API__ 28\n#define _Nonnull\n#define _Nullable\n#define _Null_unspecified\n"; compile_text(a, strlen(a)); }
    int head_macros = defined_ids.n;
    /* the user's file */
    TokVec raw = {0};
    lex_bias = lpcc_line_bias;
    lex(src, n, &raw);
    char *dir = xstrdup(name);
    char *sl = strrchr(dir, '/');
    if (sl) *sl = 0; else dir[0] = 0;
    raw.a = realloc(raw.a, (size_t)(raw.n ? raw.n : 1) * sizeof(Tok));
    if (!pp_out.a) { pp_out.cap = raw.n + (raw.n >> 2) + 64; pp_out.a = malloc((size_t)pp_out.cap * sizeof(Tok)); if (!pp_out.a) abort(); }   /* address space only: untouched pages cost nothing */
    preprocess(&raw, dir);
    free(raw.a);
    u8 *user_al = pp_al; pp_al = NULL;
    u8 *user_pk = pp_pk; pp_pk = NULL;
    pp_out.a = realloc(pp_out.a, (size_t)(pp_out.n ? pp_out.n : 1) * sizeof(Tok));
    Tok *user = pp_out.a;
    int nuser = pp_out.n;
    memset(&pp_out, 0, sizeof pp_out);
    /* the library is compiled without the program's macros */
    int nd = defined_ids.n - head_macros;
    /* the state at the end of the file is restored afterwards */
    Macro **final = malloc(sizeof(Macro *) * (size_t)(nd ? nd : 1));
    for (int i = 0; i < nd; i++) final[i] = defined_ids.a[head_macros + i]->macro;
    for (int i = 0; i < nd; i++) defined_ids.a[head_macros + i]->macro = NULL;
    if (!obj) compile_lib(user, nuser);
    for (int i = 0; i < nd; i++) defined_ids.a[head_macros + i]->macro = final[i];
    toks = user; ntoks = nuser; tp = 0; pp_al = user_al; pp_pk = user_pk;
    {
        int rel_mark = 0;
        size_t tbytes = (size_t)ntoks * sizeof(Tok);
        while (toks[tp].k != T_EOF) {
            external_decl();
            if (tp - rel_mark > 16384) { release_prefix(toks, tbytes, (size_t)tp * sizeof(Tok)); rel_mark = tp; }
        }
    }
    if (!obj && !ID_main->flab) fail(0, "no main function");
    if (!obj && !lab_f(ID_main)->ltype) fail(0, "no main function");
    res->code_size = clen;
    if (!obj && !lab_f(intern_s("__fini"))->ltype) {            /* no atexit: __fini is just exit_group */
        def_label(lab_f(intern_s("__fini")), 1, cpos());
        i_mov_ri(RAX, 231); i_syscall();
    }
    prune_code();
    res->code_size = clen;
    prune_data(!obj);
    res->data = obj ? link_obj(&res->n) : link_exe(&res->n);
    free(final);
    return 0;
}

/* The text as compile() wants it: CRLF line ends become LF (so a backslash before them still joins the lines), and a source that
 * names a GCC builtin gets <__builtin.h> without -D__GNUC__.  Both the command line and the Sprint module come through here. */
static char *ready_source(const char *src, size_t *n) {
    static const char *const nm[] = {"__builtin_", "__atomic_", "__sync_"};
    const char *inc = "#" "include <__builtin.h>\n";
    size_t il = strlen(inc), w = 0, got = *n;
    char *buf = malloc(il + got + 64);
    char *b = buf + il;
    if (!memchr(src, '\r', got)) { memcpy(b, src, got); w = got; }
    else for (size_t r = 0; r < got; r++) if (src[r] != '\r' || r + 1 >= got || src[r + 1] != '\n') b[w++] = src[r];
    int need = 0;
    for (int k = 0; k < 3 && !need; k++) {
        size_t l = strlen(nm[k]);
        const char *p = b, *e = b + w;
        for (const char *q; !need && p + l <= e && (q = memchr(p, '_', (size_t)(e - p))) != NULL; p = q + 1) if (q + l <= e && !memcmp(q, nm[k], l)) need = 1;   /* every name starts with '_': skip the rest cheaply */
    }
    if (need) { memcpy(buf, inc, il); lpcc_line_bias++; }   /* a second include is a no-op */
    else { memmove(buf, b, w); il = 0; }
    memset(buf + il + w, 0, 8);
    *n = il + w;
    return buf;
}

/* for the Sprint module: one compilation (the caller runs it in a child process, the state is static) */
int lpcc_compile_buf(const char *src, size_t n, const char *name, int obj, const char *dirs, unsigned char **out, size_t *outn, int *code_size, char *errbuf, size_t errcap) {
    Result res;
    if (dirs) {
        const char *p = dirs;
        while (*p) {
            const char *e = strchr(p, ':');
            size_t l = e ? (size_t)(e - p) : strlen(p);
            char *d = malloc(l + 1);
            memcpy(d, p, l);
            d[l] = 0;
            VPUSH(inc_dirs, d);
            p += l + (e ? 1 : 0);
        }
    }
    char *ready = ready_source(src, &n);
    int bad = compile(ready, n, name, obj, &res);
    free(ready);
    if (bad) { snprintf(errbuf, errcap, "%s", err_msg); return 1; }
    *out = res.data; *outn = res.n; *code_size = res.code_size;
    return 0;
}
