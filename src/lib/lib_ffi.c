/* _ffi: foreign function interface primitives (SPEC 15.15).
 *
 * Lets Sprint code call C functions (and C++ functions exported with extern "C") in shared
 * libraries, read and write raw memory, and pass Sprint functions to C as callbacks. The Sprint
 * module `ffi` (stdlib/ffi.sp) builds the friendly API (cdef, structs, arrays) on top of these.
 *
 * Without libffi, calls use the register calling convention of the two supported ABIs
 * (System V x86-64 and AAPCS64): up to 6 integer/pointer and 8 floating-point arguments, which
 * travel in registers independently of each other, so one variadic-prototype cast covers every
 * non-struct signature. Everything here requires the `ffi` capability and is unsafe by nature:
 * a wrong prototype or address crashes the process. It is never available in deterministic mode. */
#define _POSIX_C_SOURCE 200809L
#include "sp.h"
#if !defined(__wasi__) && !defined(_WIN32)
#include <dlfcn.h>
#endif
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#if !defined(__wasi__) && !defined(_WIN32)
#include <sys/mman.h>
#endif
#include <unistd.h>

/* ---- type codes ------------------------------------------------------------------ */
typedef int CType;
enum { C_VOID, C_I8, C_U8, C_I16, C_U16, C_I32, C_U32, C_I64, C_U64, C_F32, C_F64, C_PTR, C_STR, C_BAD, C_STRUCT, C_F80 };

static CType parse_type(const char *s, size_t n) {
    static const struct { const char *name; CType t; } tab[] = {
        {"v", C_VOID}, {"i8", C_I8}, {"u8", C_U8}, {"i16", C_I16}, {"u16", C_U16}, {"i32", C_I32}, {"u32", C_U32},
        {"i64", C_I64}, {"u64", C_U64}, {"f32", C_F32}, {"f64", C_F64}, {"p", C_PTR}, {"s", C_STR}, {"f80", C_F80}};
    for (size_t i = 0; i < sizeof tab / sizeof tab[0]; i++)
        if (strlen(tab[i].name) == n && memcmp(tab[i].name, s, n) == 0) return tab[i].t;
    return C_BAD;
}
static int f_tcode(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)vm; (void)argc;
    *ret = v_int(argv[0].type == T_STRING ? (int64_t)parse_type(AS_STR(argv[0])->dp, AS_STR(argv[0])->len) : (int64_t)C_BAD);
    return 0;
}

#if defined(__wasi__) || defined(_WIN32)
/* WebAssembly and (for now) Windows have neither dlopen nor executable memory: the ffi module is present but every call reports that. */
static int ffi_unsupported(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)argv; (void)ret;
    if (!(vm->caps & CAP_FFI) || vm->deterministic)
        return vm_set_error(vm, E_PERM, "ffi is not permitted (run with --allow-ffi; it is never available with --deterministic)");
    return vm_set_error(vm, E_RUNTIME, "ffi is not supported on this platform");
}
static int asm_unsupported(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)argv; (void)ret;
    if (!(vm->caps & CAP_ASM) || vm->deterministic)
        return vm_set_error(vm, E_PERM, "asm is not permitted (run with --allow-asm; it is never available with --deterministic)");
    return vm_set_error(vm, E_RUNTIME, "asm is not supported on this platform");
}
int ffi_jit_safe(const NativeDesc *d) { (void)d; return 0; }
int ffi_jit_info(const NativeDesc *d, FfiJit *out) { (void)d; (void)out; return 0; }
int ffi_view_index(VM *vm, SInstance *in, SpValue k, SpValue *out) { (void)vm; (void)in; (void)k; (void)out; return 0; }
int ffi_view_setindex(VM *vm, SInstance *in, SpValue k, SpValue v) { (void)vm; (void)in; (void)k; (void)v; return 0; }
int ffi_view_member(VM *vm, SInstance *in, SString *name, SpValue *out) { (void)vm; (void)in; (void)name; (void)out; return 0; }
int ffi_view_setmember(VM *vm, SInstance *in, SString *name, SpValue v) { (void)vm; (void)in; (void)name; (void)v; return 0; }
int ffi_view_info(const SInstance *in, FfiViewInfo *out) { (void)in; (void)out; return 0; }
int ffi_view_class(const SClass *k) { (void)k; return 0; }
int ffi_view_field(const FfiViewInfo *fi, const SString *name, int64_t *off, int64_t *tc) { (void)fi; (void)name; (void)off; (void)tc; return 0; }
static int f_noop(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)vm; (void)argc; (void)argv; *ret = v_nil(); return 0; }
/* the ffi and asm modules ask when they are imported; an assembler that only produces bytes works everywhere */
static int f_abi_none(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)argv;
    *ret = v_obj(T_STRING, vm_new_string(vm, "none", 4));
    return 0;
}
const NativeDesc lib_ffi_fns[] = {
    {"register_views", 4, 4, f_noop}, {"tcode", 1, 1, f_tcode},
    {"open", 1, 1, ffi_unsupported}, {"sym", 2, 2, ffi_unsupported}, {"call", 3, 3, ffi_unsupported},
    {"alloc", 1, 1, ffi_unsupported}, {"peek", 2, 2, ffi_unsupported}, {"poke", 3, 3, ffi_unsupported},
    {"string_at", 1, 2, ffi_unsupported}, {"copy_in", 2, 2, ffi_unsupported}, {"callback", 2, 2, ffi_unsupported},
    {"release_callback", 1, 1, ffi_unsupported}, {"abi", 0, 0, f_abi_none}, {"prep", 2, 2, ffi_unsupported},
    {"asm", 2, 2, asm_unsupported}, {"gc_guard", 2, 2, ffi_unsupported}, {"gc_pending", 0, 0, ffi_unsupported}, {"copy", 3, 3, ffi_unsupported}, {"fill", 3, 3, ffi_unsupported}, {"errno", 0, 0, ffi_unsupported}, {"set_errno", 1, 1, ffi_unsupported}, {NULL, 0, 0, NULL}};
#else

#define FFI_STRUCT_BY_VALUE 1
#if defined(__x86_64__) || defined(__aarch64__)
#define FFI_SUPPORTED 1
#else
#define FFI_SUPPORTED 0
#endif

enum { MAX_INT_ARGS = 6, MAX_FP_ARGS = 8, MAX_ARGS = 32, MAX_STACK_WORDS = 16 };


static int is_fp(CType t) { return t == C_F32 || t == C_F64; }

/* long double: the x87 80-bit extended type (16 bytes in memory), x86-64 only. Passed on the stack, returned in st(0).
 * Sprint floats are doubles, so values are rounded to double on the way in and out. */
#if defined(__x86_64__)
#define FFI_F80 1
#define FFI_LDSZ 10   /* the significant bytes of the x87 extended value */
#elif defined(__aarch64__)
#define FFI_F80 1     /* AAPCS64 long double is IEEE binary128: 16 bytes, one q register */
#define FFI_LDSZ 16
#else
#define FFI_F80 0
#define FFI_LDSZ 16
#endif

static size_t type_size(CType t) {
    switch (t) {
    case C_I8: case C_U8: return 1;
    case C_F80: return 16;
    case C_I16: case C_U16: return 2;
    case C_I32: case C_U32: case C_F32: return 4;
    default: return 8;
    }
}

/* A struct passed by value (System V x86-64): "S<size><class>..." with one class letter per eightbyte (at most 16 bytes),
 * I = INTEGER, D = SSE; "S<size>M" is the MEMORY class (larger structs: copied to the stack). The argument is the struct's address. */
typedef struct SInfo {
    int size;
    int ncls;
    int mem;    /* MEMORY class (larger than 16 bytes): passed on the stack, the whole struct */
    char cls[2];
    int hfa;    /* AAPCS64 homogeneous floating-point aggregate ("S<size>H<n><f|d>"): n members (1..4), each in its own vector register */
    int hd;     /* ... of doubles (else floats) */
} SInfo;

typedef struct Sig {
    CType ret;
    SInfo rinfo;
    CType args[MAX_ARGS];
    SInfo ainfo[MAX_ARGS];
    int nargs;
    int variadic;
} Sig;

static int parse_struct_type(const char *s, size_t n, SInfo *out) {
    if (n < 3 || s[0] != 'S') return 0;
    size_t i = 1;
    int size = 0;
    while (i < n && s[i] >= '0' && s[i] <= '9') { size = size * 10 + (s[i] - '0'); i++; }
    if (size < 1 || i == n) return 0;
    out->size = size;
    out->ncls = 0;
    out->mem = 0;
    out->hfa = 0;
    out->hd = 0;
    if (s[i] == 'M' && i + 1 == n) { out->mem = 1; return 1; }
    if (s[i] == 'H') {
#if !defined(__aarch64__)
        return 0;
#endif
        /* AArch64 HFA: "H<n><f|d>" */
        if (i + 3 != n || s[i + 1] < '1' || s[i + 1] > '4' || (s[i + 2] != 'f' && s[i + 2] != 'd')) return 0;
        out->hfa = s[i + 1] - '0';
        out->hd = s[i + 2] == 'd';
        return size == out->hfa * (out->hd ? 8 : 4);
    }
    if (size > 16) return 0;
    for (; i < n; i++) {
        if ((s[i] != 'I' && s[i] != 'D') || out->ncls == 2) return 0;
        out->cls[out->ncls++] = s[i];
    }
    return out->ncls == (size + 7) / 8;
}

/* "ret:arg,arg,...": e.g. "f64:f64,f64", "i32:s,...", "v:" */
static int parse_sig(VM *vm, const SString *s, Sig *out) {
    const char *p = s->dp, *end = s->dp + s->len;
    const char *colon = memchr(p, ':', s->len);
    if (!colon) return vm_set_error(vm, E_VALUE, "bad ffi signature '%s' (expected \"ret:arg,arg\")", s->dp);
    out->ret = parse_type(p, (size_t)(colon - p));
    out->nargs = 0;
    out->variadic = 0;
    if (out->ret == C_BAD && parse_struct_type(p, (size_t)(colon - p), &out->rinfo)) out->ret = C_STRUCT;
    if (out->ret == C_BAD) return vm_set_error(vm, E_VALUE, "bad ffi return type in '%s'", s->dp);
    if (out->ret == C_STRUCT && !FFI_STRUCT_BY_VALUE) return vm_set_error(vm, E_RUNTIME, "structs by value need the System V x86-64 ABI");
    p = colon + 1;
    while (p < end) {
        const char *comma = memchr(p, ',', (size_t)(end - p));
        const char *e = comma ? comma : end;
        if (e - p == 3 && memcmp(p, "...", 3) == 0) {
            out->variadic = 1;
        } else {
            CType t = parse_type(p, (size_t)(e - p));
            if (t == C_BAD && out->nargs < MAX_ARGS && parse_struct_type(p, (size_t)(e - p), &out->ainfo[out->nargs])) {
                t = C_STRUCT;
                if (!FFI_STRUCT_BY_VALUE) return vm_set_error(vm, E_RUNTIME, "structs by value need the System V x86-64 ABI");
            }
            if (t == C_BAD || t == C_VOID || out->variadic) return vm_set_error(vm, E_VALUE, "bad ffi argument type in '%s'", s->dp);
            if (out->nargs == MAX_ARGS) return vm_set_error(vm, E_VALUE, "too many ffi parameters");
            out->args[out->nargs++] = t;
        }
        p = comma ? comma + 1 : end;
    }
    return 0;
}

/* ---- capability ------------------------------------------------------------------ */
static int need_cap(VM *vm) {
    if (!FFI_SUPPORTED) return vm_set_error(vm, E_RUNTIME, "ffi is not supported on this platform (x86-64 and AArch64 only)");
    if (!(vm->caps & CAP_FFI) || vm->deterministic)
        return vm_set_error(vm, E_PERM, "ffi is not permitted (run with --allow-ffi; it is never available with --deterministic)");
    return 0;
}

/* ---- buffers --------------------------------------------------------------------- */
typedef struct CBuf {
    size_t n;
    unsigned char b[];
} CBuf;
static const NativeClass cbuf_class;
static const NativeClass clib_class;

static CBuf *self_buf(VM *vm, SpValue v) {
    if (v.type != T_NATIVE || AS_NATIVE(v)->cls != &cbuf_class) {
        (void)vm_set_error(vm, E_TYPE, "expected an ffi buffer, not %s", type_name(v));
        return NULL;
    }
    return (CBuf *)AS_NATIVE(v)->data;
}

static int a_int64(VM *vm, SpValue v, const char *what, int64_t *out) {
    if (v.type != T_INT) return vm_set_error(vm, E_TYPE, "%s must be an int, not %s", what, type_name(v));
    *out = v.as.i;
    return 0;
}

static int a_type(VM *vm, SpValue v, CType *out) {
    if (v.type != T_STRING) return vm_set_error(vm, E_TYPE, "type must be a string like \"i32\", not %s", type_name(v));
    *out = parse_type(AS_STR(v)->dp, AS_STR(v)->len);
    if (*out == C_BAD || *out == C_VOID || *out == C_STR) return vm_set_error(vm, E_VALUE, "bad memory type '%s'", AS_STR(v)->dp);
    return 0;
}

/* load / store a scalar of type t at p (memcpy: any alignment) */
static SpValue load_scalar(CType t, const void *p) {
    switch (t) {
    case C_I8: { int8_t x; memcpy(&x, p, 1); return v_int(x); }
    case C_U8: { uint8_t x; memcpy(&x, p, 1); return v_int(x); }
    case C_I16: { int16_t x; memcpy(&x, p, 2); return v_int(x); }
    case C_U16: { uint16_t x; memcpy(&x, p, 2); return v_int(x); }
    case C_I32: { int32_t x; memcpy(&x, p, 4); return v_int(x); }
    case C_U32: { uint32_t x; memcpy(&x, p, 4); return v_int(x); }
    case C_F32: { float x; memcpy(&x, p, 4); return v_float((double)x); }
    case C_F64: { double x; memcpy(&x, p, 8); return v_float(x); }
#if FFI_F80
    case C_F80: { long double x = 0; memcpy(&x, p, FFI_LDSZ); return v_float((double)x); }
#endif
    default: { int64_t x; memcpy(&x, p, 8); return v_int(x); }
    }
}

static int store_scalar(VM *vm, CType t, void *p, SpValue v) {
    if (t == C_F80) {
#if FFI_F80
        long double x;
        if (v.type == T_FLOAT) x = (long double)v.as.f;
        else if (v.type == T_INT) x = (long double)v.as.i;
        else return vm_set_error(vm, E_TYPE, "expected a number, not %s", type_name(v));
        memset(p, 0, 16);
        memcpy(p, &x, FFI_LDSZ);
        return 0;
#else
        return vm_set_error(vm, E_RUNTIME, "long double needs x86-64");
#endif
    }
    if (is_fp(t)) {
        double d;
        if (v.type == T_FLOAT) d = v.as.f;
        else if (v.type == T_INT) d = (double)v.as.i;
        else return vm_set_error(vm, E_TYPE, "expected a number, not %s", type_name(v));
        if (t == C_F32) { float f = (float)d; memcpy(p, &f, 4); }
        else memcpy(p, &d, 8);
        return 0;
    }
    int64_t i;
    if (v.type == T_INT) i = v.as.i;
    else if (v.type == T_BOOL) i = v.as.b ? 1 : 0;
    else if (v.type == T_NIL && t == C_PTR) i = 0;
    else return vm_set_error(vm, E_TYPE, "expected an int, not %s", type_name(v));
    switch (type_size(t)) {
    case 1: { uint8_t x = (uint8_t)i; memcpy(p, &x, 1); break; }
    case 2: { uint16_t x = (uint16_t)i; memcpy(p, &x, 2); break; }
    case 4: { uint32_t x = (uint32_t)i; memcpy(p, &x, 4); break; }
    default: memcpy(p, &i, 8); break;
    }
    return 0;
}

static int cb_alloc(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (need_cap(vm)) return 1;
    int64_t n = 0;
    if (a_int64(vm, argv[0], "size", &n)) return 1;
    if (n < 0 || n > ((int64_t)1 << 30)) return vm_set_error(vm, E_VALUE, "buffer size must be 0..2^30");
    SNativeObj *o = vm_new_native_obj(vm, &cbuf_class, sizeof(CBuf) + (size_t)n + 1);
    CBuf *b = (CBuf *)o->data;
    b->n = (size_t)n;
    memset(b->b, 0, (size_t)n + 1);
    *ret = v_obj(T_NATIVE, o);
    return 0;
}

static int bm_ptr(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    CBuf *b = self_buf(vm, argv[0]);
    if (!b) return 1;
    *ret = v_int((int64_t)(uintptr_t)b->b);
    return 0;
}
static int bm_size(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    CBuf *b = self_buf(vm, argv[0]);
    if (!b) return 1;
    *ret = v_int((int64_t)b->n);
    return 0;
}
static int buf_range(VM *vm, CBuf *b, int64_t off, size_t len) {
    if (off < 0 || (uint64_t)off > b->n || len > b->n - (size_t)off)
        return vm_set_error(vm, E_INDEX, "ffi buffer access at %lld (%zu bytes) is outside the %zu-byte buffer", (long long)off, len, b->n);
    return 0;
}
static int bm_get(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    CBuf *b = self_buf(vm, argv[0]);
    CType t;
    int64_t off = 0;
    if (!b || a_type(vm, argv[1], &t) || a_int64(vm, argv[2], "offset", &off) || buf_range(vm, b, off, type_size(t))) return 1;
    *ret = load_scalar(t, b->b + off);
    return 0;
}
static int bm_set(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    CBuf *b = self_buf(vm, argv[0]);
    CType t;
    int64_t off = 0;
    if (!b || a_type(vm, argv[1], &t) || a_int64(vm, argv[2], "offset", &off) || buf_range(vm, b, off, type_size(t))) return 1;
    return store_scalar(vm, t, b->b + off, argv[3]);
}
static int bm_str(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    CBuf *b = self_buf(vm, argv[0]);
    int64_t off = 0, n = -1;
    if (!b) return 1;
    if (argc > 1 && a_int64(vm, argv[1], "offset", &off)) return 1;
    if (argc > 2 && a_int64(vm, argv[2], "length", &n)) return 1;
    if (off < 0 || (uint64_t)off > b->n) return vm_set_error(vm, E_INDEX, "ffi buffer offset out of range");
    size_t avail = b->n - (size_t)off;
    size_t len;
    if (n < 0) { len = 0; while (len < avail && b->b[off + (int64_t)len]) len++; }
    else { if ((uint64_t)n > avail) return vm_set_error(vm, E_INDEX, "ffi buffer read out of range"); len = (size_t)n; }
    *ret = v_obj(T_STRING, vm_new_string(vm, (const char *)b->b + off, len));
    return 0;
}
static int bm_put(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    CBuf *b = self_buf(vm, argv[0]);
    int64_t off = 0;
    if (!b || a_int64(vm, argv[1], "offset", &off)) return 1;
    if (argv[2].type != T_STRING) return vm_set_error(vm, E_TYPE, "put expects a string, not %s", type_name(argv[2]));
    if (buf_range(vm, b, off, AS_STR(argv[2])->len)) return 1;
    memcpy(b->b + off, AS_STR(argv[2])->dp, AS_STR(argv[2])->len);
    return 0;
}
static const NativeDesc cbuf_methods[] = {
    {"ptr", 1, 1, bm_ptr}, {"size", 1, 1, bm_size}, {"get", 3, 3, bm_get}, {"set", 4, 4, bm_set},
    {"str", 1, 3, bm_str}, {"put", 3, 3, bm_put}, {NULL, 0, 0, NULL}};
static const NativeClass cbuf_class = {"ffi_buffer", cbuf_methods, NULL, NULL};

/* ---- raw memory ------------------------------------------------------------------ */
static int a_addr(VM *vm, SpValue v, void **out) {
    int64_t a = 0;
    if (a_int64(vm, v, "address", &a)) return 1;
    if (a == 0) return vm_set_error(vm, E_VALUE, "null pointer");
    *out = (void *)(uintptr_t)a;
    return 0;
}
static int f_peek(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    void *p;
    CType t;
    if (need_cap(vm) || a_addr(vm, argv[0], &p) || a_type(vm, argv[1], &t)) return 1;
    *ret = load_scalar(t, p);
    return 0;
}
static int f_poke(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    void *p;
    CType t;
    if (need_cap(vm) || a_addr(vm, argv[0], &p) || a_type(vm, argv[1], &t)) return 1;
    return store_scalar(vm, t, p, argv[2]);
}
/* string_at(addr, n = -1): n bytes, or up to the NUL terminator */
static int f_string_at(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    void *p;
    int64_t n = -1;
    if (need_cap(vm) || a_addr(vm, argv[0], &p)) return 1;
    if (argc > 1 && a_int64(vm, argv[1], "length", &n)) return 1;
    size_t len = n < 0 ? strlen((const char *)p) : (size_t)n;
    *ret = v_obj(T_STRING, vm_new_string(vm, (const char *)p, len));
    return 0;
}
static int f_copy_in(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    void *p;
    if (need_cap(vm) || a_addr(vm, argv[0], &p)) return 1;
    if (argv[1].type != T_STRING) return vm_set_error(vm, E_TYPE, "copy_in expects a string, not %s", type_name(argv[1]));
    memcpy(p, AS_STR(argv[1])->dp, AS_STR(argv[1])->len);
    return 0;
}

/* ---- libraries and symbols ------------------------------------------------------- */
static int f_open(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (need_cap(vm)) return 1;
    const char *path = NULL;
    if (argv[0].type == T_STRING) path = str_z(vm, AS_STR(argv[0]));
    else if (argv[0].type != T_NIL) return vm_set_error(vm, E_TYPE, "library name must be a string or nil, not %s", type_name(argv[0]));
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        const char *why = dlerror();
        return vm_set_error(vm, E_IO, "cannot load library '%s': %s", path ? path : "(main program)", why ? why : "unknown error");
    }
    SNativeObj *o = vm_new_native_obj(vm, &clib_class, sizeof h);
    memcpy(o->data, &h, sizeof h);
    *ret = v_obj(T_NATIVE, o);
    return 0;
}
static int f_sym(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (need_cap(vm)) return 1;
    if (argv[0].type != T_NATIVE || AS_NATIVE(argv[0])->cls != &clib_class) return vm_set_error(vm, E_TYPE, "expected a library from ffi.open, not %s", type_name(argv[0]));
    if (argv[1].type != T_STRING) return vm_set_error(vm, E_TYPE, "symbol name must be a string, not %s", type_name(argv[1]));
    void *h;
    memcpy(&h, AS_NATIVE(argv[0])->data, sizeof h);
    void *s = dlsym(h, str_z(vm, AS_STR(argv[1])));
    if (!s) return vm_set_error(vm, E_NAME, "symbol '%s' not found in the library", AS_STR(argv[1])->dp);
    *ret = v_int((int64_t)(uintptr_t)s);
    return 0;
}
static const NativeClass clib_class = {"ffi_library", NULL, NULL, NULL};

/* ---- callbacks (C calls Sprint) -------------------------------------------------- */
/* Callback slots live in pages: each page owns one page of generated entry stubs (64 bytes each) and the slots they stand for.
 * A stub stores its slot number in g_cb_cur and jumps to the common C entry (cb_entry_i / cb_entry_d, by return kind), so the
 * number of live callbacks is bounded only by CB_MAX. The stub memory is writable while it is generated and executable
 * (never both) afterwards; a released slot is reused with its stub unchanged. */
enum { CB_STUB = 64, CB_PER_PAGE = 64, CB_MAX_PAGES = 64 };
enum { CB_I, CB_D, CB_II, CB_DD, CB_ID, CB_DI, CB_LD };
typedef struct CbSlot {
    VM *vm;
    SpValue fn;
    Sig sig;
    int used;
    int sret;                     /* returns a struct through a hidden pointer (first integer argument) */
} CbSlot;
typedef struct CbPage {
    uint8_t *code;
    int fp;                       /* the entry kind: CB_I, CB_D, or a two-eightbyte struct (CB_II, CB_DD, CB_ID, CB_DI) */
    CbSlot slots[CB_PER_PAGE];
} CbPage;
static CbPage *g_cb_pages[CB_MAX_PAGES];
static int g_cb_npages;
static volatile uint32_t g_cb_cur;   /* set by the stub just before it jumps to the entry, read first thing there */
static int g_cb_failed;  /* a callback raised: the error stays pending in the VM until the outer call returns */

static CbSlot *cb_slot_of(uint32_t k) { return &g_cb_pages[k / CB_PER_PAGE]->slots[k % CB_PER_PAGE]; }
#if !defined(__aarch64__)
static void cb_collect(CbSlot *s, const int64_t *ia, const double *da, const int64_t *stk, SpValue *out, int *nout) {
    int ni = s->sret ? 1 : 0, nd = 0, ns = 0, n = 0;
    for (int i = 0; i < s->sig.nargs && n < MAX_ARGS; i++) {
        CType t = s->sig.args[i];
        if (t == C_STRUCT) {
            /* a struct by value arrives as a string of its bytes (ffi.sp wraps it as a struct) */
            const SInfo *si = &s->sig.ainfo[i];
            unsigned char buf[16 * MAX_STACK_WORDS];
            memset(buf, 0, sizeof buf);
            int need_i = 0, need_d = 0;
            for (int k = 0; k < si->ncls; k++) { if (si->cls[k] == 'D') need_d++; else need_i++; }
            if (si->mem || ni + need_i > MAX_INT_ARGS || nd + need_d > MAX_FP_ARGS) {
                int words = (si->size + 7) / 8;
                if (stk) memcpy(buf, &stk[ns], (size_t)si->size);
                ns += words;
            } else {
                for (int k = 0; k < si->ncls; k++) {
                    if (si->cls[k] == 'D') memcpy(buf + 8 * k, &da[nd++], 8);
                    else memcpy(buf + 8 * k, &ia[ni++], 8);
                }
            }
            out[n++] = v_obj(T_STRING, vm_new_string(s->vm, (const char *)buf, (size_t)si->size));
            continue;
        }
        if (t == C_F80) {
            /* 16 bytes on the stack, 16-byte aligned (the stack words start 16-aligned) */
#if FFI_F80
            if (ns & 1) ns++;
            long double x = 0;
            if (stk) memcpy(&x, &stk[ns], FFI_LDSZ);
            ns += 2;
            out[n++] = v_float((double)x);
#endif
            continue;
        }
        if (is_fp(t)) {
            double d = 0;
            if (nd < MAX_FP_ARGS) d = da[nd];
            else if (stk) memcpy(&d, &stk[ns++], 8);
            nd++;
            if (t == C_F32) { float f; memcpy(&f, &d, 4); out[n++] = v_float((double)f); }
            else out[n++] = v_float(d);
        } else {
            int64_t x = 0;
            if (ni < MAX_INT_ARGS) x = ia[ni];
            else if (stk) x = stk[ns++];
            ni++;
            switch (t) {
            case C_I8: out[n++] = v_int((int8_t)x); break;
            case C_U8: out[n++] = v_int((uint8_t)x); break;
            case C_I16: out[n++] = v_int((int16_t)x); break;
            case C_U16: out[n++] = v_int((uint16_t)x); break;
            case C_I32: out[n++] = v_int((int32_t)x); break;
            case C_U32: out[n++] = v_int((uint32_t)x); break;
            case C_STR: out[n++] = x ? v_obj(T_STRING, vm_new_string(s->vm, (const char *)(uintptr_t)x, strlen((const char *)(uintptr_t)x))) : v_nil(); break;
            default: out[n++] = v_int(x); break;
            }
        }
    }
    *nout = n;
}

/* a callback returning a struct hands back its bytes (a string of at least the struct's size) */
static int cb_struct_ret(CbSlot *s, const SpValue *r, unsigned char out[16]) {
    memset(out, 0, 16);
    if (r->type != T_STRING || (int)AS_STR(*r)->len < s->sig.rinfo.size) {
        (void)vm_set_error(s->vm, E_TYPE, "ffi callback must return the %d bytes of its struct", s->sig.rinfo.size);
        g_cb_failed = 1;
        return 1;
    }
    memcpy(out, AS_STR(*r)->dp, (size_t)(s->sig.rinfo.size < 16 ? s->sig.rinfo.size : 16));
    return 0;
}
static int64_t cb_run_i(CbSlot *s, const int64_t *ia, const double *da, const int64_t *stk) {
    if (!s->used || g_cb_failed) return 0;
    SpValue args[MAX_ARGS], r = v_nil();
    int n = 0;
    cb_collect(s, ia, da, stk, args, &n);
    if (vm_call(s->vm, s->fn, n, args, &r)) { g_cb_failed = 1; return 0; }
    if (s->sig.ret == C_STRUCT) {
        unsigned char b[16];
        if (s->sret) {
            if (r.type != T_STRING || (int)AS_STR(r)->len < s->sig.rinfo.size) { (void)vm_set_error(s->vm, E_TYPE, "ffi callback must return the %d bytes of its struct", s->sig.rinfo.size); g_cb_failed = 1; return 0; }
            memcpy((void *)(uintptr_t)ia[0], AS_STR(r)->dp, (size_t)s->sig.rinfo.size);
            return ia[0];
        }
        int64_t x = 0;
        if (cb_struct_ret(s, &r, b)) return 0;
        memcpy(&x, b, 8);
        return x;
    }
    if (s->sig.ret == C_VOID) return 0;
    if (r.type == T_INT) return r.as.i;
    if (r.type == T_BOOL) return r.as.b ? 1 : 0;
    if (r.type == T_NIL) return 0;
    (void)vm_set_error(s->vm, E_TYPE, "ffi callback must return an int, not %s", type_name(r));
    g_cb_failed = 1;
    return 0;
}
static double cb_run_d(CbSlot *s, const int64_t *ia, const double *da, const int64_t *stk) {
    if (!s->used || g_cb_failed) return 0;
    SpValue args[MAX_ARGS], r = v_nil();
    int n = 0;
    cb_collect(s, ia, da, stk, args, &n);
    if (vm_call(s->vm, s->fn, n, args, &r)) { g_cb_failed = 1; return 0; }
    double d = 0;
    if (s->sig.ret == C_STRUCT) {
        unsigned char b[16];
        if (cb_struct_ret(s, &r, b)) return 0;
        memcpy(&d, b, 8);
        return d;
    }
    if (r.type == T_FLOAT) d = r.as.f;
    else if (r.type == T_INT) d = (double)r.as.i;
    else { (void)vm_set_error(s->vm, E_TYPE, "ffi callback must return a number, not %s", type_name(r)); g_cb_failed = 1; return 0; }
    if (s->sig.ret == C_F32) { float f = (float)d; uint64_t bits = 0; memcpy(&bits, &f, 4); memcpy(&d, &bits, 8); }
    return d;
}

/* the caller's stack arguments (those beyond the six integer / eight floating-point registers): at rbp+16 in a function with a frame */
#if defined(__x86_64__)
#define CB_STACK_ARGS() ((const int64_t *)(const void *)((const char *)__builtin_frame_address(0) + 16))
#else
#define CB_STACK_ARGS() ((const int64_t *)NULL)
#endif
static int64_t cb_entry_i(int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4, int64_t a5, double d0, double d1, double d2, double d3, double d4, double d5, double d6, double d7) {
    CbSlot *sl = cb_slot_of(g_cb_cur);
    const int64_t ia[6] = {a0, a1, a2, a3, a4, a5}; const double da[8] = {d0, d1, d2, d3, d4, d5, d6, d7};
    return cb_run_i(sl, ia, da, CB_STACK_ARGS());
}
static double cb_entry_d(int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4, int64_t a5, double d0, double d1, double d2, double d3, double d4, double d5, double d6, double d7) {
    CbSlot *sl = cb_slot_of(g_cb_cur);
    const int64_t ia[6] = {a0, a1, a2, a3, a4, a5}; const double da[8] = {d0, d1, d2, d3, d4, d5, d6, d7};
    return cb_run_d(sl, ia, da, CB_STACK_ARGS());
}

/* structs of two eightbytes come back in rax:rdx, xmm0:xmm1 or a mix: one entry per register class pair */
typedef struct { int64_t a, b; } CbII;
typedef struct { double a, b; } CbDD;
typedef struct { int64_t a; double b; } CbID;
typedef struct { double a; int64_t b; } CbDI;
#if FFI_F80
static long double cb_entry_ld(int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4, int64_t a5, double d0, double d1, double d2, double d3, double d4, double d5, double d6, double d7) {
    CbSlot *sl = cb_slot_of(g_cb_cur);
    const int64_t ia[6] = {a0, a1, a2, a3, a4, a5}; const double da[8] = {d0, d1, d2, d3, d4, d5, d6, d7};
    return (long double)cb_run_d(sl, ia, da, CB_STACK_ARGS());
}
#endif
static void cb_run_2(CbSlot *s, const int64_t *ia, const double *da, const int64_t *stk, unsigned char out[16]) {
    memset(out, 0, 16);
    if (!s->used || g_cb_failed) return;
    SpValue args[MAX_ARGS], r = v_nil();
    int n = 0;
    cb_collect(s, ia, da, stk, args, &n);
    if (vm_call(s->vm, s->fn, n, args, &r)) { g_cb_failed = 1; return; }
    (void)cb_struct_ret(s, &r, out);
}
#define CB_ENTRY2(NAME, T) \
static T NAME(int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4, int64_t a5, double d0, double d1, double d2, double d3, double d4, double d5, double d6, double d7) { \
    CbSlot *sl = cb_slot_of(g_cb_cur); \
    const int64_t ia[6] = {a0, a1, a2, a3, a4, a5}; const double da[8] = {d0, d1, d2, d3, d4, d5, d6, d7}; \
    unsigned char b[16]; T r; \
    cb_run_2(sl, ia, da, CB_STACK_ARGS(), b); \
    memcpy(&r, b, sizeof r); \
    return r; \
}
CB_ENTRY2(cb_entry_ii, CbII)
CB_ENTRY2(cb_entry_dd, CbDD)
CB_ENTRY2(cb_entry_id, CbID)
CB_ENTRY2(cb_entry_di, CbDI)

#endif /* !__aarch64__ */

#if defined(__aarch64__)
/* ---- AAPCS64 call and callback trampolines ------------------------------------------------------------------------
 * One frame describes every register the procedure call standard uses: x0..x7 and x8 (the struct-return pointer), the low halves
 * of v0..v7, then the results (x0, x1, v0..v3) and the stack words of a call. sp_ffi_call_a64 loads the frame into the registers,
 * copies the stack words and calls; sp_cb_tramp_a64 is the common entry of every callback stub: it saves the registers into a frame,
 * runs cb_dispatch_a64 and returns what the dispatcher left in the result slots. Both are plain assembly so that structs,
 * homogeneous float aggregates and stack arguments behave exactly as the standard says, whatever the C compiler would do. */
typedef struct A64Frame {
    uint64_t x[9];          /*   0 */
    uint64_t d[8];          /*  72 */
    uint64_t rx[2];         /* 136 */
    uint64_t rd[4];         /* 152 */
    const uint64_t *stk;    /* 184 */
    uint64_t nstk;          /* 192 */
    uint64_t dh[8];         /* 200: the upper halves of v0..v7 (a long double fills a whole q register) */
    uint64_t rdh[4];        /* 264 */
} A64Frame;                 /* 296 bytes */
_Static_assert(offsetof(A64Frame, d) == 72 && offsetof(A64Frame, rx) == 136 && offsetof(A64Frame, rd) == 152 &&
               offsetof(A64Frame, stk) == 184 && offsetof(A64Frame, nstk) == 192 && offsetof(A64Frame, dh) == 200 && offsetof(A64Frame, rdh) == 264, "A64Frame layout is known to the assembly below");
void sp_ffi_call_a64(void *fn, A64Frame *f);
void sp_cb_tramp_a64(void);
void sp_cb_dispatch_a64(A64Frame *fr, const uint64_t *stk);
__asm__(
    ".text\n"
    ".p2align 4\n"
    ".globl sp_ffi_call_a64\n"
    ".hidden sp_ffi_call_a64\n"
    ".type sp_ffi_call_a64, %function\n"
    "sp_ffi_call_a64:\n"
    "    stp x29, x30, [sp, #-32]!\n"
    "    mov x29, sp\n"
    "    stp x19, x20, [sp, #16]\n"
    "    mov x19, x1\n"
    "    mov x16, x0\n"
    "    ldr x2, [x19, #192]\n"
    "    ldr x3, [x19, #184]\n"
    "    add x4, x2, #1\n"
    "    and x4, x4, #-2\n"
    "    sub sp, sp, x4, lsl #3\n"
    "    mov x5, sp\n"
    "    cbz x2, 2f\n"
    "1:  ldr x6, [x3], #8\n"
    "    str x6, [x5], #8\n"
    "    subs x2, x2, #1\n"
    "    b.ne 1b\n"
    "2:  ldp d0, d1, [x19, #72]\n"
    "    ldp d2, d3, [x19, #88]\n"
    "    ldp d4, d5, [x19, #104]\n"
    "    ldp d6, d7, [x19, #120]\n"
    "    add x9, x19, #200\n"
    "    ld1 {v0.d}[1], [x9], #8\n"
    "    ld1 {v1.d}[1], [x9], #8\n"
    "    ld1 {v2.d}[1], [x9], #8\n"
    "    ld1 {v3.d}[1], [x9], #8\n"
    "    ld1 {v4.d}[1], [x9], #8\n"
    "    ld1 {v5.d}[1], [x9], #8\n"
    "    ld1 {v6.d}[1], [x9], #8\n"
    "    ld1 {v7.d}[1], [x9], #8\n"
    "    ldp x0, x1, [x19, #0]\n"
    "    ldp x2, x3, [x19, #16]\n"
    "    ldp x4, x5, [x19, #32]\n"
    "    ldp x6, x7, [x19, #48]\n"
    "    ldr x8, [x19, #64]\n"
    "    blr x16\n"
    "    stp x0, x1, [x19, #136]\n"
    "    stp d0, d1, [x19, #152]\n"
    "    stp d2, d3, [x19, #168]\n"
    "    add x9, x19, #264\n"
    "    st1 {v0.d}[1], [x9], #8\n"
    "    st1 {v1.d}[1], [x9], #8\n"
    "    st1 {v2.d}[1], [x9], #8\n"
    "    st1 {v3.d}[1], [x9], #8\n"
    "    mov sp, x29\n"
    "    ldp x19, x20, [sp, #16]\n"
    "    ldp x29, x30, [sp], #32\n"
    "    ret\n"
    ".size sp_ffi_call_a64, .-sp_ffi_call_a64\n"
    ".p2align 4\n"
    ".globl sp_cb_tramp_a64\n"
    ".hidden sp_cb_tramp_a64\n"
    ".type sp_cb_tramp_a64, %function\n"
    "sp_cb_tramp_a64:\n"
    "    stp x29, x30, [sp, #-16]!\n"
    "    mov x29, sp\n"
    "    sub sp, sp, #304\n"
    "    stp x0, x1, [sp, #0]\n"
    "    stp x2, x3, [sp, #16]\n"
    "    stp x4, x5, [sp, #32]\n"
    "    stp x6, x7, [sp, #48]\n"
    "    str x8, [sp, #64]\n"
    "    stp d0, d1, [sp, #72]\n"
    "    stp d2, d3, [sp, #88]\n"
    "    stp d4, d5, [sp, #104]\n"
    "    stp d6, d7, [sp, #120]\n"
    "    stp xzr, xzr, [sp, #136]\n"
    "    stp xzr, xzr, [sp, #152]\n"
    "    stp xzr, xzr, [sp, #168]\n"
    "    add x9, sp, #200\n"
    "    st1 {v0.d}[1], [x9], #8\n"
    "    st1 {v1.d}[1], [x9], #8\n"
    "    st1 {v2.d}[1], [x9], #8\n"
    "    st1 {v3.d}[1], [x9], #8\n"
    "    st1 {v4.d}[1], [x9], #8\n"
    "    st1 {v5.d}[1], [x9], #8\n"
    "    st1 {v6.d}[1], [x9], #8\n"
    "    st1 {v7.d}[1], [x9], #8\n"
    "    stp xzr, xzr, [sp, #264]\n"
    "    stp xzr, xzr, [sp, #280]\n"
    "    mov x0, sp\n"
    "    add x1, x29, #16\n"
    "    bl sp_cb_dispatch_a64\n"
    "    ldp x0, x1, [sp, #136]\n"
    "    ldp d0, d1, [sp, #152]\n"
    "    ldp d2, d3, [sp, #168]\n"
    "    add x9, sp, #264\n"
    "    ld1 {v0.d}[1], [x9], #8\n"
    "    ld1 {v1.d}[1], [x9], #8\n"
    "    ld1 {v2.d}[1], [x9], #8\n"
    "    ld1 {v3.d}[1], [x9], #8\n"
    "    mov sp, x29\n"
    "    ldp x29, x30, [sp], #16\n"
    "    ret\n"
    ".size sp_cb_tramp_a64, .-sp_cb_tramp_a64\n");

enum { A64_MAX_STACK = 64, A64_MAX_CBSTRUCT = 1024 };

/* the bytes of a struct argument arrive as a string; place the result of a callback into the frame */
void sp_cb_dispatch_a64(A64Frame *fr, const uint64_t *stk) {
    CbSlot *s = cb_slot_of(g_cb_cur);
    if (!s->used || g_cb_failed) return;
    SpValue args[MAX_ARGS], r = v_nil();
    int n = 0, ng = 0, nv = 0, ns = 0;
    for (int i = 0; i < s->sig.nargs && n < MAX_ARGS; i++) {
        CType t = s->sig.args[i];
        if (t == C_STRUCT) {
            const SInfo *si = &s->sig.ainfo[i];
            unsigned char buf[A64_MAX_CBSTRUCT];
            memset(buf, 0, sizeof buf);
            if (si->hfa) {
                int esz = si->hd ? 8 : 4;
                if (nv + si->hfa <= 8) { for (int k = 0; k < si->hfa; k++) memcpy(buf + k * esz, &fr->d[nv++], (size_t)esz); }
                else { nv = 8; memcpy(buf, &stk[ns], (size_t)si->size); ns += (si->size + 7) / 8; }
            } else if (si->mem) {
                const unsigned char *p = (const unsigned char *)(uintptr_t)(ng < 8 ? fr->x[ng++] : stk[ns++]);
                if (p) memcpy(buf, p, (size_t)si->size);
            } else {
                int words = (si->size + 7) / 8;
                if (ng + words <= 8) { for (int k = 0; k < words; k++) memcpy(buf + 8 * k, &fr->x[ng++], 8); }
                else { ng = 8; memcpy(buf, &stk[ns], (size_t)si->size); ns += words; }
            }
            args[n++] = v_obj(T_STRING, vm_new_string(s->vm, (const char *)buf, (size_t)si->size));
            continue;
        }
        if (t == C_F80) {
            long double x = 0;
            uint64_t w[2] = {0, 0};
            if (nv < 8) { w[0] = fr->d[nv]; w[1] = fr->dh[nv]; nv++; }
            else { if (ns & 1) ns++; w[0] = stk[ns]; w[1] = stk[ns + 1]; ns += 2; }
            memcpy(&x, w, 16);
            args[n++] = v_float((double)x);
            continue;
        }
        if (is_fp(t)) {
            uint64_t bits = nv < 8 ? fr->d[nv] : stk[ns++];
            nv++;
            if (t == C_F32) { float f; memcpy(&f, &bits, 4); args[n++] = v_float((double)f); }
            else { double d; memcpy(&d, &bits, 8); args[n++] = v_float(d); }
        } else {
            int64_t x = ng < 8 ? (int64_t)fr->x[ng] : (int64_t)stk[ns++];
            ng++;
            switch (t) {
            case C_I8: args[n++] = v_int((int8_t)x); break;
            case C_U8: args[n++] = v_int((uint8_t)x); break;
            case C_I16: args[n++] = v_int((int16_t)x); break;
            case C_U16: args[n++] = v_int((uint16_t)x); break;
            case C_I32: args[n++] = v_int((int32_t)x); break;
            case C_U32: args[n++] = v_int((uint32_t)x); break;
            case C_STR: args[n++] = x ? v_obj(T_STRING, vm_new_string(s->vm, (const char *)(uintptr_t)x, strlen((const char *)(uintptr_t)x))) : v_nil(); break;
            default: args[n++] = v_int(x); break;
            }
        }
    }
    if (vm_call(s->vm, s->fn, n, args, &r)) { g_cb_failed = 1; return; }
    if (s->sig.ret == C_STRUCT) {
        const SInfo *ri = &s->sig.rinfo;
        if (r.type != T_STRING || (int)AS_STR(r)->len < ri->size) {
            (void)vm_set_error(s->vm, E_TYPE, "ffi callback must return the %d bytes of its struct", ri->size);
            g_cb_failed = 1;
            return;
        }
        const unsigned char *b = (const unsigned char *)AS_STR(r)->dp;
        if (ri->hfa) { int esz = ri->hd ? 8 : 4; for (int k = 0; k < ri->hfa; k++) memcpy(&fr->rd[k], b + k * esz, (size_t)esz); }
        else if (ri->mem) { memcpy((void *)(uintptr_t)fr->x[8], b, (size_t)ri->size); fr->rx[0] = fr->x[8]; }
        else memcpy(fr->rx, b, (size_t)ri->size);
        return;
    }
    if (s->sig.ret == C_VOID) return;
    if (s->sig.ret == C_F80) {
        long double x = 0;
        uint64_t w[2];
        if (r.type == T_FLOAT) x = (long double)r.as.f;
        else if (r.type == T_INT) x = (long double)r.as.i;
        else { (void)vm_set_error(s->vm, E_TYPE, "ffi callback must return a number, not %s", type_name(r)); g_cb_failed = 1; return; }
        memcpy(w, &x, 16);
        fr->rd[0] = w[0];
        fr->rdh[0] = w[1];
        return;
    }
    if (is_fp(s->sig.ret)) {
        double d = 0;
        if (r.type == T_FLOAT) d = r.as.f;
        else if (r.type == T_INT) d = (double)r.as.i;
        else { (void)vm_set_error(s->vm, E_TYPE, "ffi callback must return a number, not %s", type_name(r)); g_cb_failed = 1; return; }
        if (s->sig.ret == C_F32) { float f = (float)d; uint64_t bits = 0; memcpy(&bits, &f, 4); fr->rd[0] = bits; }
        else memcpy(&fr->rd[0], &d, 8);
        return;
    }
    if (r.type == T_INT) fr->rx[0] = (uint64_t)r.as.i;
    else if (r.type == T_BOOL) fr->rx[0] = r.as.b ? 1 : 0;
    else if (r.type != T_NIL) { (void)vm_set_error(s->vm, E_TYPE, "ffi callback must return an int, not %s", type_name(r)); g_cb_failed = 1; }
}
#endif /* __aarch64__ */

static void cb_emit_stub(uint8_t *at, uint32_t idx, uintptr_t cur, uintptr_t entry) {
#if defined(__x86_64__)
    static const uint8_t endbr[4] = {0xf3, 0x0f, 0x1e, 0xfa};
    memcpy(at, endbr, 4); at += 4;
    *at++ = 0x48; *at++ = 0xb8; memcpy(at, &cur, 8); at += 8;      /* movabs rax, &g_cb_cur */
    *at++ = 0xc7; *at++ = 0x00; memcpy(at, &idx, 4); at += 4;      /* mov dword [rax], idx */
    *at++ = 0x48; *at++ = 0xb8; memcpy(at, &entry, 8); at += 8;    /* movabs rax, entry */
    *at++ = 0xff; *at++ = 0xe0;                                    /* jmp rax */
#else
    uint32_t w[11];   /* 4 + 1 + 1 + 4 words, then br */
    int n = 0;
    for (int h = 0; h < 4; h++) w[n++] = (h == 0 ? 0xd2800000u : 0xf2800000u | ((uint32_t)h << 21)) | ((uint32_t)((cur >> (16 * h)) & 0xffffu) << 5) | 16u;
    w[n++] = 0x52800000u | (idx << 5) | 17u;                       /* movz w17, #idx */
    w[n++] = 0xb9000200u | 17u;                                    /* str w17, [x16] */
    for (int h = 0; h < 4; h++) w[n++] = (h == 0 ? 0xd2800000u : 0xf2800000u | ((uint32_t)h << 21)) | ((uint32_t)((entry >> (16 * h)) & 0xffffu) << 5) | 16u;
    w[n++] = 0xd61f0200u;                                          /* br x16 */
    memcpy(at, w, (size_t)n * 4);
#endif
}

static CbPage *cb_new_page(int fp) {
    if (g_cb_npages >= CB_MAX_PAGES) return NULL;
    size_t page = (size_t)sysconf(_SC_PAGESIZE);
    if (page < (size_t)CB_STUB * CB_PER_PAGE) return NULL;
    CbPage *pg = (CbPage *)calloc(1, sizeof *pg);
    if (!pg) return NULL;
    void *mem = mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) { free(pg); return NULL; }
    uintptr_t entry;
#if defined(__aarch64__)
    entry = (uintptr_t)(void (*)(void))sp_cb_tramp_a64;
    (void)fp;
#else
#define CB_ENTRY_ADDR(R, FN) { R (*f)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, double, double, double, double, double, double, double, double) = FN; memcpy(&entry, &f, sizeof entry); }
    switch (fp) {
    case CB_D: CB_ENTRY_ADDR(double, cb_entry_d) break;
#if FFI_F80
    case CB_LD: CB_ENTRY_ADDR(long double, cb_entry_ld) break;
#endif
    case CB_II: CB_ENTRY_ADDR(CbII, cb_entry_ii) break;
    case CB_DD: CB_ENTRY_ADDR(CbDD, cb_entry_dd) break;
    case CB_ID: CB_ENTRY_ADDR(CbID, cb_entry_id) break;
    case CB_DI: CB_ENTRY_ADDR(CbDI, cb_entry_di) break;
    default: CB_ENTRY_ADDR(int64_t, cb_entry_i) break;
    }
#undef CB_ENTRY_ADDR
#endif
    uintptr_t cur = (uintptr_t)&g_cb_cur;
    uint8_t *code = (uint8_t *)mem;
    for (int i = 0; i < CB_PER_PAGE; i++) cb_emit_stub(code + (size_t)i * CB_STUB, (uint32_t)(g_cb_npages * CB_PER_PAGE + i), cur, entry);
#if defined(__aarch64__)
    __builtin___clear_cache((char *)mem, (char *)mem + CB_STUB * CB_PER_PAGE);
#endif
    if (mprotect(mem, page, PROT_READ | PROT_EXEC) != 0) { munmap(mem, page); free(pg); return NULL; }
    pg->code = code;
    pg->fp = fp;
    g_cb_pages[g_cb_npages++] = pg;
    return pg;
}

/* callback(fn, sig) -> address. The caller keeps `fn` alive (ffi.sp stores it). */
static int f_callback(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (need_cap(vm)) return 1;
    if (argv[0].type != T_FUNCTION) return vm_set_error(vm, E_TYPE, "callback must be a function, not %s", type_name(argv[0]));
    if (argv[1].type != T_STRING) return vm_set_error(vm, E_TYPE, "signature must be a string");
    Sig sig;
    if (parse_sig(vm, AS_STR(argv[1]), &sig)) return 1;
    int ni = 0, nd = 0, kind = CB_I, sret = 0, nx = 0;
#if defined(__aarch64__)
    /* the AAPCS64 trampoline handles every signature: registers, stack arguments, structs and homogeneous float aggregates */
    if (sig.variadic) return vm_set_error(vm, E_VALUE, "callbacks cannot be variadic");
    if (sig.ret == C_STRUCT && sig.rinfo.size > A64_MAX_CBSTRUCT) return vm_set_error(vm, E_VALUE, "callback struct too large");
    for (int i = 0; i < sig.nargs; i++) {
        if (sig.args[i] == C_STRUCT && sig.ainfo[i].size > A64_MAX_CBSTRUCT) return vm_set_error(vm, E_VALUE, "callback struct too large");
    }
    (void)ni; (void)nd; (void)nx; (void)sret; (void)kind;
    kind = CB_I;
#else
    if (sig.ret == C_STRUCT) {
        const SInfo *ri = &sig.rinfo;
        if (!FFI_STRUCT_BY_VALUE) return vm_set_error(vm, E_VALUE, "callbacks with structs by value need the System V x86-64 ABI");
        if (ri->mem) { sret = 1; ni++; }
        else if (ri->ncls == 1) kind = ri->cls[0] == 'D' ? CB_D : CB_I;
        else kind = ri->cls[0] == 'I' ? (ri->cls[1] == 'I' ? CB_II : CB_ID) : (ri->cls[1] == 'I' ? CB_DI : CB_DD);
    } else if (sig.ret == C_F80) {
        if (!FFI_F80) return vm_set_error(vm, E_VALUE, "long double needs x86-64");
        kind = CB_LD;
    } else if (is_fp(sig.ret)) kind = CB_D;
    for (int i = 0; i < sig.nargs; i++) {
        if (sig.args[i] == C_F80) { if (!FFI_F80) return vm_set_error(vm, E_VALUE, "long double needs x86-64"); nx += 2; continue; }
        if (sig.args[i] == C_STRUCT) {
            const SInfo *si = &sig.ainfo[i];
            if (!FFI_STRUCT_BY_VALUE) return vm_set_error(vm, E_VALUE, "callbacks with structs by value need the System V x86-64 ABI");
            int need_i = 0, need_d = 0;
            for (int k = 0; k < si->ncls; k++) { if (si->cls[k] == 'D') need_d++; else need_i++; }
            if (si->mem || ni + need_i > MAX_INT_ARGS || nd + need_d > MAX_FP_ARGS) { ni += 0; continue; }
            ni += need_i; nd += need_d;
            continue;
        }
        if (is_fp(sig.args[i])) nd++; else ni++;
    }
#endif
#if defined(__x86_64__)
    /* System V: what does not fit the registers is read from the caller's stack (see CB_STACK_ARGS) */
    if (sig.variadic || (ni > MAX_INT_ARGS ? ni - MAX_INT_ARGS : 0) + (nd > MAX_FP_ARGS ? nd - MAX_FP_ARGS : 0) + nx > MAX_STACK_WORDS) return vm_set_error(vm, E_VALUE, "callback signature too large (more than %d stack parameters, no varargs)", MAX_STACK_WORDS);
#endif
    int fp = kind;
    for (int round = 0; round < 2; round++) {
        for (int pi = 0; pi < g_cb_npages; pi++) {
            CbPage *pg = g_cb_pages[pi];
            if (pg->fp != fp) continue;
            for (int k = 0; k < CB_PER_PAGE; k++) {
                if (pg->slots[k].used) continue;
                pg->slots[k].vm = vm;
                pg->slots[k].fn = argv[0];
                pg->slots[k].sig = sig;
                pg->slots[k].used = 1;
                pg->slots[k].sret = sret;
                *ret = v_int((int64_t)(uintptr_t)(pg->code + (size_t)k * CB_STUB));
                return 0;
            }
        }
        if (round == 0 && !cb_new_page(fp)) break;
    }
    return vm_set_error(vm, E_RUNTIME, "no free ffi callback slots (at most %d; release some)", CB_MAX_PAGES * CB_PER_PAGE);
}
static int f_release_callback(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    if (need_cap(vm)) return 1;
    int64_t a = 0;
    if (a_int64(vm, argv[0], "address", &a)) return 1;
    for (int pi = 0; pi < g_cb_npages; pi++) {
        CbPage *pg = g_cb_pages[pi];
        uintptr_t base = (uintptr_t)pg->code, x = (uintptr_t)a;
        if (x >= base && x < base + (uintptr_t)CB_STUB * CB_PER_PAGE && (x - base) % CB_STUB == 0) { pg->slots[(x - base) / CB_STUB].used = 0; return 0; }
    }
    return vm_set_error(vm, E_VALUE, "not an ffi callback address");
}


/* ---- fast paths for ffi views --------------------------------------------------------------------------------------------
 * a[i], a[i] = v on Arr / Ptr and s.x, s.x = v on Struct run here, in the interpreter's slow path for instances, instead of calling the
 * Sprint methods (__index -> get -> at -> peek). The classes register themselves (register_views) and are recognised by pointer; the
 * slot numbers come from their field tables. Only plain numeric elements and fields are handled; anything else (bit-fields, strings,
 * arrays and structs inside structs, type errors, range errors) returns 0 and takes the ordinary Sprint path, which also reports errors. */
static const SClass *g_vc_arr, *g_vc_st, *g_vc_ptr;
static int vs_arr_base, vs_arr_tc, vs_arr_esize, vs_arr_n;
static int vs_ptr_base, vs_ptr_tc, vs_ptr_esize;
static int vs_st_base, vs_st_fast;

static int view_slot(VM *vm, const SClass *k, const char *name, int *out) {
    SpValue v;
    if (!table_get_sstr(k->fields, vm_new_string(vm, name, strlen(name)), &v) || v.type != T_INT) return 1;
    *out = (int)v.as.i;
    return 0;
}
static int f_register_views(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    *ret = v_nil();
    for (int i = 0; i < 4; i++) if (argv[i].type != T_CLASS) return vm_set_error(vm, E_TYPE, "register_views takes classes");
    const SClass *a = AS_CLASS(argv[0]), *st = AS_CLASS(argv[1]), *pt = AS_CLASS(argv[2]);
    g_vc_arr = g_vc_st = g_vc_ptr = NULL;
    if (view_slot(vm, a, "base", &vs_arr_base) || view_slot(vm, a, "tc", &vs_arr_tc) || view_slot(vm, a, "esize", &vs_arr_esize) || view_slot(vm, a, "n", &vs_arr_n) ||
        view_slot(vm, pt, "base", &vs_ptr_base) || view_slot(vm, pt, "tc", &vs_ptr_tc) || view_slot(vm, pt, "esize", &vs_ptr_esize) ||
        view_slot(vm, st, "base", &vs_st_base) || view_slot(vm, st, "fast", &vs_st_fast)) return 0;
    g_vc_arr = a; g_vc_st = st; g_vc_ptr = pt;
    return 0;
}
static int view_ok(const VM *vm) { return (vm->caps & CAP_FFI) && !vm->deterministic; }
static int view_numeric(int64_t t) { return t >= C_I8 && t <= C_PTR; }
static int view_get(int64_t t, const unsigned char *p, SpValue *out) { if (!view_numeric(t)) return 0; *out = load_scalar((CType)t, p); return 1; }
static int view_set(int64_t t, unsigned char *p, SpValue v) {
    if (!view_numeric(t)) return 0;
    if (t == C_F32) { float f; if (v.type == T_FLOAT) f = (float)v.as.f; else if (v.type == T_INT) f = (float)v.as.i; else return 0; memcpy(p, &f, 4); return 1; }
    if (t == C_F64) { double d; if (v.type == T_FLOAT) d = v.as.f; else if (v.type == T_INT) d = (double)v.as.i; else return 0; memcpy(p, &d, 8); return 1; }
    int64_t x;
    if (v.type == T_INT) x = v.as.i;
    else if (v.type == T_NIL && t == C_PTR) x = 0;
    else return 0;
    switch (t) {
    case C_I8: case C_U8: memcpy(p, &x, 1); break;
    case C_I16: case C_U16: memcpy(p, &x, 2); break;
    case C_I32: case C_U32: memcpy(p, &x, 4); break;
    default: memcpy(p, &x, 8); break;
    }
    return 1;
}
int ffi_view_class(const SClass *k) { return k == g_vc_arr || k == g_vc_st || k == g_vc_ptr; }
int ffi_view_index(VM *vm, SInstance *in, SpValue k, SpValue *out) {
    if (k.type != T_INT || !view_ok(vm)) return 0;
    if (in->cls == g_vc_arr) {
        int64_t i = k.as.i, n = in->slots[vs_arr_n].as.i;
        if (i < 0 || i >= n || in->slots[vs_arr_base].type != T_INT) return 0;
        return view_get(in->slots[vs_arr_tc].as.i, (const unsigned char *)(uintptr_t)(in->slots[vs_arr_base].as.i + i * in->slots[vs_arr_esize].as.i), out);
    }
    if (in->cls == g_vc_ptr) {
        int64_t base = in->slots[vs_ptr_base].as.i;
        if (base == 0 || in->slots[vs_ptr_tc].type != T_INT) return 0;
        return view_get(in->slots[vs_ptr_tc].as.i, (const unsigned char *)(uintptr_t)(base + k.as.i * in->slots[vs_ptr_esize].as.i), out);
    }
    return 0;
}
int ffi_view_setindex(VM *vm, SInstance *in, SpValue k, SpValue v) {
    if (k.type != T_INT || !view_ok(vm)) return 0;
    if (in->cls == g_vc_arr) {
        int64_t i = k.as.i, n = in->slots[vs_arr_n].as.i;
        if (i < 0 || i >= n || in->slots[vs_arr_base].type != T_INT) return 0;
        return view_set(in->slots[vs_arr_tc].as.i, (unsigned char *)(uintptr_t)(in->slots[vs_arr_base].as.i + i * in->slots[vs_arr_esize].as.i), v);
    }
    if (in->cls == g_vc_ptr) {
        int64_t base = in->slots[vs_ptr_base].as.i;
        if (base == 0 || in->slots[vs_ptr_tc].type != T_INT) return 0;
        return view_set(in->slots[vs_ptr_tc].as.i, (unsigned char *)(uintptr_t)(base + k.as.i * in->slots[vs_ptr_esize].as.i), v);
    }
    return 0;
}
static int struct_field(const SInstance *in, const SString *name, int64_t *addr, int64_t *tc) {
    if (in->cls != g_vc_st || in->slots[vs_st_fast].type != T_TABLE || in->slots[vs_st_base].type != T_INT) return 0;
    SpValue f;
    if (!table_get_sstr(AS_TABLE(in->slots[vs_st_fast]), name, &f) || f.type != T_INT) return 0;
    *addr = in->slots[vs_st_base].as.i + (f.as.i & 0xffffffff);
    *tc = f.as.i >> 32;
    return 1;
}
int ffi_view_member(VM *vm, SInstance *in, SString *name, SpValue *out) {
    int64_t a, t;
    if (!view_ok(vm) || !struct_field(in, name, &a, &t)) return 0;
    return view_get(t, (const unsigned char *)(uintptr_t)a, out);
}
int ffi_view_setmember(VM *vm, SInstance *in, SString *name, SpValue v) {
    int64_t a, t;
    if (!view_ok(vm) || !struct_field(in, name, &a, &t)) return 0;
    return view_set(t, (unsigned char *)(uintptr_t)a, v);
}
#define SLOT_OFF(i) ((uint32_t)(offsetof(SInstance, slots) + (size_t)(i) * sizeof(SpValue)))
int ffi_view_info(const SInstance *in, FfiViewInfo *out) {
    memset(out, 0, sizeof *out);
    if (in->cls == g_vc_arr && in->slots[vs_arr_base].type == T_INT && in->slots[vs_arr_tc].type == T_INT && in->slots[vs_arr_esize].type == T_INT && in->slots[vs_arr_n].type == T_INT) {
        out->kind = 1;
        out->base_off = SLOT_OFF(vs_arr_base); out->n_off = SLOT_OFF(vs_arr_n); out->esize_off = SLOT_OFF(vs_arr_esize); out->tc_off = SLOT_OFF(vs_arr_tc);
        out->tc = in->slots[vs_arr_tc].as.i; out->esize = in->slots[vs_arr_esize].as.i;
        return view_numeric(out->tc);
    }
    if (in->cls == g_vc_ptr && in->slots[vs_ptr_base].type == T_INT && in->slots[vs_ptr_tc].type == T_INT && in->slots[vs_ptr_esize].type == T_INT) {
        out->kind = 2;
        out->base_off = SLOT_OFF(vs_ptr_base); out->esize_off = SLOT_OFF(vs_ptr_esize); out->tc_off = SLOT_OFF(vs_ptr_tc);
        out->tc = in->slots[vs_ptr_tc].as.i; out->esize = in->slots[vs_ptr_esize].as.i;
        return view_numeric(out->tc);
    }
    if (in->cls == g_vc_st && in->slots[vs_st_base].type == T_INT && in->slots[vs_st_fast].type == T_TABLE) {
        out->kind = 3;
        out->base_off = SLOT_OFF(vs_st_base); out->fast_off = SLOT_OFF(vs_st_fast);
        out->fast = AS_TABLE(in->slots[vs_st_fast]);
        return 1;
    }
    return 0;
}
int ffi_view_field(const FfiViewInfo *fi, const SString *name, int64_t *off, int64_t *tc) {
    SpValue f;
    if (fi->kind != 3 || !table_get_sstr((const STable *)fi->fast, name, &f) || f.type != T_INT) return 0;
    *off = f.as.i & 0xffffffff;
    *tc = f.as.i >> 32;
    return view_numeric(*tc);
}

/* ---- calls ----------------------------------------------------------------------- */
typedef int64_t (*FnI)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, ...);
typedef double (*FnD)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, ...);

/* the register arguments, and with stack words the same followed by 16 more words (extra stack arguments are harmless to the callee) */
#define CALL_ARGS_R ia[0], ia[1], ia[2], ia[3], ia[4], ia[5], da[0], da[1], da[2], da[3], da[4], da[5], da[6], da[7]
#define CALL_ARGS_S CALL_ARGS_R, sw[0], sw[1], sw[2], sw[3], sw[4], sw[5], sw[6], sw[7], sw[8], sw[9], sw[10], sw[11], sw[12], sw[13], sw[14], sw[15]

/* call(address, sig, args_array) */
static int do_call(VM *vm, int64_t addr, const Sig *psig, const SpValue *items, int64_t nargs, SpValue *ret);

static int f_call(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (need_cap(vm)) return 1;
    int64_t addr = 0;
    if (a_int64(vm, argv[0], "address", &addr)) return 1;
    if (addr == 0) return vm_set_error(vm, E_VALUE, "null function pointer");
    if (argv[1].type != T_STRING) return vm_set_error(vm, E_TYPE, "signature must be a string");
    if (argv[2].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "arguments must be an array");
    Sig sig;
    if (parse_sig(vm, AS_STR(argv[1]), &sig)) return 1;
    array_unpack(vm, AS_ARRAY(argv[2]));   /* the call reads boxed values */
    return do_call(vm, addr, &sig, array_boxed(AS_ARRAY(argv[2])), AS_ARRAY(argv[2])->len, ret);
}

/* The call itself, shared by f_call (signature parsed per call) and prepared functions (parsed once, see prep). */
#if defined(__x86_64__)
static int do_call(VM *vm, int64_t addr, const Sig *psig, const SpValue *items, int64_t nargs, SpValue *ret) {
    if (nargs < psig->nargs || (!psig->variadic && nargs > psig->nargs))
        return vm_set_error(vm, E_TYPE, "ffi call expects %s%d argument%s, got %lld", psig->variadic ? "at least " : "", psig->nargs, psig->nargs == 1 ? "" : "s", (long long)nargs);
    if (nargs > MAX_ARGS) return vm_set_error(vm, E_VALUE, "too many ffi arguments");
    int64_t ia[MAX_INT_ARGS] = {0};
    double da[MAX_FP_ARGS] = {0};
    int64_t sw[MAX_STACK_WORDS] = {0}; /* arguments that do not fit the registers, in order */
    int ni = 0, nd = 0, ns = 0;
    for (int i = 0; i < (int)nargs; i++) {
        SpValue v = items[i];
        CType t;
        if (i < psig->nargs) t = psig->args[i];
        else t = v.type == T_FLOAT ? C_F64 : v.type == T_STRING ? C_STR : C_I64; /* variadic extras: default promotions */
        if (t == C_STRUCT) {
            const SInfo *si = &psig->ainfo[i];
            if (v.type != T_INT || v.as.i == 0) return vm_set_error(vm, E_TYPE, "argument %d: a struct by value needs the address of the struct", i + 1);
            const unsigned char *src = (const unsigned char *)(uintptr_t)v.as.i;
            int need_i = 0, need_d = 0;
            for (int k = 0; k < si->ncls; k++) { if (si->cls[k] == 'D') need_d++; else need_i++; }
            if (si->mem || ni + need_i > MAX_INT_ARGS || nd + need_d > MAX_FP_ARGS) {
                /* MEMORY class, or not enough registers left for every eightbyte: the whole struct goes on the stack */
                int words = (si->size + 7) / 8;
                if (ns + words > MAX_STACK_WORDS) return vm_set_error(vm, E_VALUE, "ffi arguments do not fit (more than %d stack words)", MAX_STACK_WORDS);
                memcpy(&sw[ns], src, (size_t)si->size);
                ns += words;
                continue;
            }
            for (int k = 0; k < si->ncls; k++) {
                size_t chunk = (size_t)(si->size - 8 * k) < 8 ? (size_t)(si->size - 8 * k) : 8;
                uint64_t w = 0;
                memcpy(&w, src + 8 * k, chunk);
                if (si->cls[k] == 'D') memcpy(&da[nd++], &w, 8);
                else ia[ni++] = (int64_t)w;
            }
            continue;
        }
        if (t == C_F80) {
            /* class X87: 16 bytes on the stack, 16-byte aligned */
            if (ns & 1) ns++;
            if (ns + 2 > MAX_STACK_WORDS) return vm_set_error(vm, E_VALUE, "ffi arguments do not fit (more than %d stack words)", MAX_STACK_WORDS);
            if (store_scalar(vm, C_F80, &sw[ns], v)) return 1;
            ns += 2;
            continue;
        }
        if (is_fp(t)) {
            uint64_t bits = 0;
            if (store_scalar(vm, t, &bits, v)) return 1;
            if (nd == MAX_FP_ARGS) {
                if (ns == MAX_STACK_WORDS) return vm_set_error(vm, E_VALUE, "too many ffi arguments");
                memcpy(&sw[ns++], &bits, 8);
            } else memcpy(&da[nd++], &bits, 8);
            continue;
        }
        int64_t x = 0;
        if (t == C_STR || t == C_PTR) {
            if (v.type == T_STRING) { const char *zp = str_z(vm, AS_STR(v)); x = (int64_t)(uintptr_t)zp; }
            else if (v.type == T_NATIVE && AS_NATIVE(v)->cls == &cbuf_class) x = (int64_t)(uintptr_t)((CBuf *)AS_NATIVE(v)->data)->b;
            else if (v.type == T_NIL) x = 0;
            else if (v.type == T_INT) x = v.as.i;
            else return vm_set_error(vm, E_TYPE, "argument %d: expected a pointer (int, string, buffer or nil), not %s", i + 1, type_name(v));
        } else {
            uint64_t bits = 0;
            if (store_scalar(vm, C_I64, &bits, v)) return 1;
            x = (int64_t)bits;
        }
        if (ni == MAX_INT_ARGS) {
            if (ns == MAX_STACK_WORDS) return vm_set_error(vm, E_VALUE, "too many ffi arguments");
            sw[ns++] = x;
        } else ia[ni++] = x;
    }
    void *fp = (void *)(uintptr_t)addr;
    int saved = g_cb_failed;
    g_cb_failed = 0;
    int64_t ri = 0;
    double rd = 0;
    unsigned char sret[16] = {0};
    if (psig->ret == C_STRUCT) {
#if FFI_STRUCT_BY_VALUE
        const SInfo *si = &psig->rinfo;
        typedef struct { int64_t a, b; } RII;
        typedef struct { double a, b; } RDD;
        typedef struct { int64_t a; double b; } RID;
        typedef struct { double a; int64_t b; } RDI;
        typedef RII (*FnII)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, ...);
        typedef RDD (*FnDD)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, ...);
        typedef RID (*FnID)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, ...);
        typedef RDI (*FnDI)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, ...);
        if (si->ncls == 1 && si->cls[0] == 'I') {
            FnI f; memcpy(&f, &fp, sizeof f);
            int64_t r = (ns ? f(CALL_ARGS_S) : f(CALL_ARGS_R));
            memcpy(sret, &r, 8);
        } else if (si->ncls == 1) {
            FnD f; memcpy(&f, &fp, sizeof f);
            double r = (ns ? f(CALL_ARGS_S) : f(CALL_ARGS_R));
            memcpy(sret, &r, 8);
        } else if (si->cls[0] == 'I' && si->cls[1] == 'I') {
            FnII f; memcpy(&f, &fp, sizeof f);
            RII r = (ns ? f(CALL_ARGS_S) : f(CALL_ARGS_R));
            memcpy(sret, &r, 16);
        } else if (si->cls[0] == 'D' && si->cls[1] == 'D') {
            FnDD f; memcpy(&f, &fp, sizeof f);
            RDD r = (ns ? f(CALL_ARGS_S) : f(CALL_ARGS_R));
            memcpy(sret, &r, 16);
        } else if (si->cls[0] == 'I') {
            FnID f; memcpy(&f, &fp, sizeof f);
            RID r = (ns ? f(CALL_ARGS_S) : f(CALL_ARGS_R));
            memcpy(sret, &r, 16);
        } else {
            FnDI f; memcpy(&f, &fp, sizeof f);
            RDI r = (ns ? f(CALL_ARGS_S) : f(CALL_ARGS_R));
            memcpy(sret, &r, 16);
        }
#endif
    } else if (psig->ret == C_F80) {
#if FFI_F80
        typedef long double (*FnLD)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, ...);
        FnLD f;
        memcpy(&f, &fp, sizeof f);
        rd = (double)(ns ? f(CALL_ARGS_S) : f(CALL_ARGS_R));
#endif
    } else if (is_fp(psig->ret)) {
        FnD f;
        memcpy(&f, &fp, sizeof f);
        rd = (ns ? f(CALL_ARGS_S) : f(CALL_ARGS_R));
    } else {
        FnI f;
        memcpy(&f, &fp, sizeof f);
        ri = (ns ? f(CALL_ARGS_S) : f(CALL_ARGS_R));
    }
    int failed = g_cb_failed;
    g_cb_failed = saved;
    if (failed) return 1; /* the callback's error is already pending */
    switch (psig->ret) {
    case C_STRUCT: *ret = v_obj(T_STRING, vm_new_string(vm, (const char *)sret, (size_t)psig->rinfo.size)); break;
    case C_VOID: *ret = v_nil(); break;
    case C_F32: { uint64_t bits; memcpy(&bits, &rd, 8); uint32_t lo = (uint32_t)bits; float f; memcpy(&f, &lo, 4); *ret = v_float((double)f); break; }
    case C_F64: case C_F80: *ret = v_float(rd); break;
    case C_I8: *ret = v_int((int8_t)ri); break;
    case C_U8: *ret = v_int((uint8_t)ri); break;
    case C_I16: *ret = v_int((int16_t)ri); break;
    case C_U16: *ret = v_int((uint16_t)ri); break;
    case C_I32: *ret = v_int((int32_t)ri); break;
    case C_U32: *ret = v_int((uint32_t)ri); break;
    case C_STR: *ret = ri ? v_obj(T_STRING, vm_new_string(vm, (const char *)(uintptr_t)ri, strlen((const char *)(uintptr_t)ri))) : v_nil(); break;
    default: *ret = v_int(ri); break;
    }
    return 0;
}
#else /* __aarch64__ */
/* AAPCS64: x0..x7 / v0..v7 (floats and doubles in the low bits), then 8-byte stack slots. A struct of up to 16 bytes goes in
 * consecutive x registers (or entirely onto the stack once they run out); a homogeneous float aggregate takes one vector register per
 * member; a larger struct is copied and its address passed. A struct result comes back in x0:x1, v0..v3, or through x8. */
static int do_call(VM *vm, int64_t addr, const Sig *psig, const SpValue *items, int64_t nargs, SpValue *ret) {
    if (nargs < psig->nargs || (!psig->variadic && nargs > psig->nargs))
        return vm_set_error(vm, E_TYPE, "ffi call expects %s%d argument%s, got %lld", psig->variadic ? "at least " : "", psig->nargs, psig->nargs == 1 ? "" : "s", (long long)nargs);
    if (nargs > MAX_ARGS) return vm_set_error(vm, E_VALUE, "too many ffi arguments");
    A64Frame fr;
    memset(&fr, 0, sizeof fr);
    uint64_t sw[A64_MAX_STACK] = {0};
    void *tmp[MAX_ARGS + 1];
    int nt = 0, ng = 0, nv = 0, ns = 0, rc = 0;
#define A64_ERR(...) do { rc = vm_set_error(vm, __VA_ARGS__); goto done; } while (0)
    for (int i = 0; i < (int)nargs; i++) {
        SpValue v = items[i];
        CType t;
        if (i < psig->nargs) t = psig->args[i];
        else t = v.type == T_FLOAT ? C_F64 : v.type == T_STRING ? C_STR : C_I64; /* variadic extras: default promotions */
        if (t == C_STRUCT) {
            const SInfo *si = &psig->ainfo[i];
            if (v.type != T_INT || v.as.i == 0) A64_ERR(E_TYPE, "argument %d: a struct by value needs the address of the struct", i + 1);
            const unsigned char *src = (const unsigned char *)(uintptr_t)v.as.i;
            int words = (si->size + 7) / 8;
            if (si->hfa) {
                int esz = si->hd ? 8 : 4;
                if (nv + si->hfa <= 8) {
                    for (int k = 0; k < si->hfa; k++) { uint64_t w = 0; memcpy(&w, src + k * esz, (size_t)esz); fr.d[nv++] = w; }
                    continue;
                }
                nv = 8;
            } else if (si->mem) {
                void *cp = malloc((size_t)si->size);
                if (!cp) A64_ERR(E_RUNTIME, "out of memory");
                tmp[nt++] = cp;
                memcpy(cp, src, (size_t)si->size);
                if (ng < 8) fr.x[ng++] = (uint64_t)(uintptr_t)cp;
                else {
                    if (ns + 1 > A64_MAX_STACK) A64_ERR(E_VALUE, "ffi arguments do not fit (more than %d stack words)", A64_MAX_STACK);
                    sw[ns++] = (uint64_t)(uintptr_t)cp;
                }
                continue;
            } else if (ng + words <= 8) {
                for (int k = 0; k < words; k++) {
                    size_t chunk = (size_t)(si->size - 8 * k) < 8 ? (size_t)(si->size - 8 * k) : 8;
                    uint64_t w = 0;
                    memcpy(&w, src + 8 * k, chunk);
                    fr.x[ng++] = w;
                }
                continue;
            } else ng = 8;
            /* no registers left for it: the whole struct on the stack */
            if (ns + words > A64_MAX_STACK) A64_ERR(E_VALUE, "ffi arguments do not fit (more than %d stack words)", A64_MAX_STACK);
            memcpy(&sw[ns], src, (size_t)si->size);
            ns += words;
            continue;
        }
        if (t == C_F80) {
            long double x;
            uint64_t w[2];
            if (v.type == T_FLOAT) x = (long double)v.as.f;
            else if (v.type == T_INT) x = (long double)v.as.i;
            else A64_ERR(E_TYPE, "expected a number, not %s", type_name(v));
            memcpy(w, &x, 16);
            if (nv < 8) { fr.d[nv] = w[0]; fr.dh[nv] = w[1]; nv++; }
            else {
                if (ns & 1) ns++;
                if (ns + 2 > A64_MAX_STACK) A64_ERR(E_VALUE, "ffi arguments do not fit (more than %d stack words)", A64_MAX_STACK);
                sw[ns++] = w[0];
                sw[ns++] = w[1];
            }
            continue;
        }
        if (is_fp(t)) {
            uint64_t bits = 0;
            if (store_scalar(vm, t, &bits, v)) { rc = 1; goto done; }
            if (nv < 8) fr.d[nv++] = bits;
            else {
                if (ns == A64_MAX_STACK) A64_ERR(E_VALUE, "too many ffi arguments");
                sw[ns++] = bits;
            }
            continue;
        }
        int64_t x = 0;
        if (t == C_STR || t == C_PTR) {
            if (v.type == T_STRING) { const char *zp = str_z(vm, AS_STR(v)); x = (int64_t)(uintptr_t)zp; }
            else if (v.type == T_NATIVE && AS_NATIVE(v)->cls == &cbuf_class) x = (int64_t)(uintptr_t)((CBuf *)AS_NATIVE(v)->data)->b;
            else if (v.type == T_NIL) x = 0;
            else if (v.type == T_INT) x = v.as.i;
            else A64_ERR(E_TYPE, "argument %d: expected a pointer (int, string, buffer or nil), not %s", i + 1, type_name(v));
        } else {
            uint64_t bits = 0;
            if (store_scalar(vm, C_I64, &bits, v)) { rc = 1; goto done; }
            x = (int64_t)bits;
        }
        if (ng < 8) fr.x[ng++] = (uint64_t)x;
        else {
            if (ns == A64_MAX_STACK) A64_ERR(E_VALUE, "too many ffi arguments");
            sw[ns++] = (uint64_t)x;
        }
    }
    fr.stk = sw;
    fr.nstk = (uint64_t)ns;
    void *sbuf = NULL;
    if (psig->ret == C_STRUCT && !psig->rinfo.hfa && psig->rinfo.mem) {
        sbuf = malloc((size_t)psig->rinfo.size);
        if (!sbuf) A64_ERR(E_RUNTIME, "out of memory");
        tmp[nt++] = sbuf;
        fr.x[8] = (uint64_t)(uintptr_t)sbuf;
    }
    int saved = g_cb_failed;
    g_cb_failed = 0;
    sp_ffi_call_a64((void *)(uintptr_t)addr, &fr);
    int failed = g_cb_failed;
    g_cb_failed = saved;
    if (failed) { rc = 1; goto done; } /* the callback's error is already pending */
    {
        int64_t ri = (int64_t)fr.rx[0];
        double rd;
        memcpy(&rd, &fr.rd[0], 8);
        switch (psig->ret) {
        case C_STRUCT: {
            const SInfo *si = &psig->rinfo;
            unsigned char out[32];
            memset(out, 0, sizeof out);
            if (si->hfa) { int esz = si->hd ? 8 : 4; for (int k = 0; k < si->hfa; k++) memcpy(out + k * esz, &fr.rd[k], (size_t)esz); }
            else if (si->mem) { *ret = v_obj(T_STRING, vm_new_string(vm, (const char *)sbuf, (size_t)si->size)); goto done; }
            else memcpy(out, fr.rx, (size_t)si->size);
            *ret = v_obj(T_STRING, vm_new_string(vm, (const char *)out, (size_t)si->size));
            break;
        }
        case C_VOID: *ret = v_nil(); break;
        case C_F32: { uint32_t lo = (uint32_t)fr.rd[0]; float f; memcpy(&f, &lo, 4); *ret = v_float((double)f); break; }
        case C_F64: *ret = v_float(rd); break;
        case C_F80: { long double x = 0; uint64_t w[2] = {fr.rd[0], fr.rdh[0]}; memcpy(&x, w, 16); *ret = v_float((double)x); break; }
        case C_I8: *ret = v_int((int8_t)ri); break;
        case C_U8: *ret = v_int((uint8_t)ri); break;
        case C_I16: *ret = v_int((int16_t)ri); break;
        case C_U16: *ret = v_int((uint16_t)ri); break;
        case C_I32: *ret = v_int((int32_t)ri); break;
        case C_U32: *ret = v_int((uint32_t)ri); break;
        case C_STR: *ret = ri ? v_obj(T_STRING, vm_new_string(vm, (const char *)(uintptr_t)ri, strlen((const char *)(uintptr_t)ri))) : v_nil(); break;
        default: *ret = v_int(ri); break;
        }
    }
done:
    for (int k = 0; k < nt; k++) free(tmp[k]);
#undef A64_ERR
    return rc;
}
#endif /* __x86_64__ / __aarch64__ */

/* ---- ffi.gc: finalizers --------------------------------------------------------------------------------------
 * gc_guard(id, address) makes a small native object that the Sprint side stores in the guarded view. When the GC frees it (the view
 * died) its release hook only queues {id, address}: no Sprint code may run during a sweep. ffi.collect() (called by ffi.new / ffi.gc
 * and available to programs) takes the queue with gc_pending() and runs the registered finalizers. */
typedef struct GcGuard { int64_t id, addr; } GcGuard;
static int64_t *g_gcq;
static size_t g_gcq_n, g_gcq_cap;
static void gc_guard_release(void *self) {
    const GcGuard *g = (const GcGuard *)self;
    if (g_gcq_n + 2 > g_gcq_cap) {
        size_t nc = g_gcq_cap ? g_gcq_cap * 2 : 64;
        int64_t *nq = realloc(g_gcq, nc * sizeof *nq);
        if (!nq) return;
        g_gcq = nq;
        g_gcq_cap = nc;
    }
    g_gcq[g_gcq_n++] = g->id;
    g_gcq[g_gcq_n++] = g->addr;
}
static const NativeClass gc_guard_class = {"ffi_gc", NULL, gc_guard_release, NULL};
static int f_gc_guard(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t id = 0, addr = 0;
    if (need_cap(vm) || a_int64(vm, argv[0], "id", &id) || a_int64(vm, argv[1], "address", &addr)) return 1;
    SNativeObj *o = vm_new_native_obj(vm, &gc_guard_class, sizeof(GcGuard));
    GcGuard *g = (GcGuard *)o->data;
    g->id = id;
    g->addr = addr;
    *ret = v_obj(T_NATIVE, o);
    return 0;
}
/* gc_pending() -> [id, address, id, address, ...] and empties the queue */
static int f_gc_pending(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)argv;
    SArray *a = vm_new_array(vm, (int64_t)g_gcq_n);
    for (size_t i = 0; i < g_gcq_n; i++) array_push(vm, a, v_int(g_gcq[i]));
    g_gcq_n = 0;
    *ret = v_obj(T_ARRAY, a);
    return 0;
}

/* copy(dst, src, n) / fill(dst, byte, n) / errno() / set_errno(v): memcpy, memset and the C library's errno */
static int f_copy(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    void *d, *sr;
    int64_t n = 0;
    if (need_cap(vm) || a_addr(vm, argv[0], &d) || a_addr(vm, argv[1], &sr) || a_int64(vm, argv[2], "length", &n)) return 1;
    if (n < 0) return vm_set_error(vm, E_VALUE, "length must be >= 0");
    memmove(d, sr, (size_t)n);
    return 0;
}
static int f_fill(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    void *d;
    int64_t b = 0, n = 0;
    if (need_cap(vm) || a_addr(vm, argv[0], &d) || a_int64(vm, argv[1], "byte", &b) || a_int64(vm, argv[2], "length", &n)) return 1;
    if (n < 0) return vm_set_error(vm, E_VALUE, "length must be >= 0");
    memset(d, (int)(b & 255), (size_t)n);
    return 0;
}
static int f_errno(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)argv;
    if (need_cap(vm)) return 1;
    *ret = v_int(errno);
    return 0;
}
static int f_set_errno(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    int64_t v = 0;
    if (need_cap(vm) || a_int64(vm, argv[0], "errno", &v)) return 1;
    errno = (int)v;
    return 0;
}

static int f_abi(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)argv;
#if defined(__x86_64__)
    *ret = v_obj(T_STRING, vm_new_string(vm, "x86_64", 6));
#elif defined(__aarch64__)
    *ret = v_obj(T_STRING, vm_new_string(vm, "aarch64", 7));
#else
    *ret = v_obj(T_STRING, vm_new_string(vm, "none", 4));
#endif
    return 0;
}

/* ---- prepared functions ------------------------------------------------------------
 * prep(address, sig) parses the signature once and returns a native function that calls the address directly: no Sprint
 * wrapper, no argument array, no per-call parse. The descriptor is the function's NativeDesc (d is the first member), found
 * again through argv[-1], the callee slot every native call site leaves below its arguments. Descriptors are cached by
 * (address, signature), so repeatedly preparing the same function allocates nothing. */
typedef struct PrepFn {
    NativeDesc d; /* must stay first */
    int64_t addr;
    Sig sig;
    char *key;
    int jit_ok; /* numeric-only signature: see ffi_jit_safe */
} PrepFn;
static PrepFn **g_prep;
static size_t g_nprep, g_capprep;

/* Numeric-only signatures (jit_ok) take this short path: arguments of the expected kind are moved straight into the
 * register arrays; anything unexpected (a wrong count or type, an out-of-range float for an int...) goes to do_call, which
 * reports it with the usual message. */
static int prep_invoke(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const PrepFn *p = (const PrepFn *)(const void *)AS_FUNC(argv[-1])->nat;
    if (need_cap(vm)) return 1;
    const Sig *sg = &p->sig;
    if (p->jit_ok && argc == sg->nargs) {
        int64_t ia[MAX_INT_ARGS] = {0};
        double da[MAX_FP_ARGS] = {0};
        int ni = 0, nd = 0, ok = 1;
        for (int i = 0; i < argc && ok; i++) {
            const SpValue v = argv[i];
            switch (sg->args[i]) {
            case C_F64:
                if (nd == MAX_FP_ARGS) ok = 0;
                else if (v.type == T_FLOAT) da[nd++] = v.as.f;
                else if (v.type == T_INT) da[nd++] = (double)v.as.i;
                else ok = 0;
                break;
            case C_I64: case C_U64:
                if (ni == MAX_INT_ARGS || v.type != T_INT) ok = 0;
                else ia[ni++] = v.as.i;
                break;
            default: ok = 0; break; /* narrower ints and float: the general converter */
            }
        }
        if (ok) {
            void *fp = (void *)(uintptr_t)p->addr;
            int saved = g_cb_failed;
            g_cb_failed = 0;
            int64_t ri = 0;
            double rd = 0;
            const int fpret = is_fp(sg->ret);
            if (fpret) { FnD f; memcpy(&f, &fp, sizeof f); rd = f(CALL_ARGS_R); }
            else { FnI f; memcpy(&f, &fp, sizeof f); ri = f(CALL_ARGS_R); }
            const int failed = g_cb_failed;
            g_cb_failed = saved;
            if (failed) return 1;
            switch (sg->ret) {
            case C_F64: *ret = v_float(rd); return 0;
            case C_I64: case C_U64: *ret = v_int(ri); return 0;
            case C_I32: *ret = v_int((int32_t)ri); return 0;
            case C_VOID: *ret = v_nil(); return 0;
            default: break;
            }
            /* other return kinds: finish through the shared conversion below */
            switch (sg->ret) {
            case C_F32: { uint64_t bits; memcpy(&bits, &rd, 8); uint32_t lo = (uint32_t)bits; float f; memcpy(&f, &lo, 4); *ret = v_float((double)f); return 0; }
            case C_I8: *ret = v_int((int8_t)ri); return 0;
            case C_U8: *ret = v_int((uint8_t)ri); return 0;
            case C_I16: *ret = v_int((int16_t)ri); return 0;
            case C_U16: *ret = v_int((uint16_t)ri); return 0;
            case C_U32: *ret = v_int((uint32_t)ri); return 0;
            default: *ret = v_int(ri); return 0;
            }
        }
    }
    return do_call(vm, p->addr, sg, argv, argc, ret);
}

/* May compiled code call this native directly? Only for numeric-only signatures: every error is raised while the arguments
 * are converted, before the foreign function runs (so the interpreter can safely repeat the call to report it), nothing
 * is allocated (no GC while the compiled frame is unsynchronised) and C cannot re-enter Sprint (no pointer arguments, so
 * no callback address can be passed). */
int ffi_jit_safe(const NativeDesc *d) {
    return d->fn == prep_invoke && ((const PrepFn *)(const void *)d)->jit_ok;
}

int ffi_jit_info(const NativeDesc *d, FfiJit *out) { return ffi_jit_info_f(d, out, 0); }
/* f32 != 0: float arguments are described too (class 'f'); a caller that cannot convert them leaves it 0 */
int ffi_jit_info_f(const NativeDesc *d, FfiJit *out, int f32) {
    if (!ffi_jit_safe(d)) return 0;
    const PrepFn *p = (const PrepFn *)(const void *)d;
    int ni = 0, nd = 0;
    for (int i = 0; i < p->sig.nargs; i++) {
        switch (p->sig.args[i]) {
        case C_F64: out->cls[i] = 'd'; nd++; break;
        case C_F32: if (!f32) return 0; out->cls[i] = 'f'; nd++; break;
        case C_I64: case C_U64: out->cls[i] = 'i'; ni++; break;
        case C_I32: case C_U32: out->cls[i] = 'i'; ni++; break;   /* the callee reads the low 32 bits only (SysV): the 64-bit register passes as is */
        default: return 0;
        }
    }
    if (ni > MAX_INT_ARGS || nd > MAX_FP_ARGS) return 0;
    switch (p->sig.ret) {
    case C_VOID: out->ret = FFJ_VOID; break;
    case C_F64: out->ret = FFJ_F64; break;
    case C_F32: out->ret = FFJ_F32; break;
    case C_I64: case C_U64: out->ret = FFJ_I64; break;
    case C_I32: out->ret = FFJ_I32; break;
    case C_U32: out->ret = FFJ_U32; break;
    case C_I16: out->ret = FFJ_I16; break;
    case C_U16: out->ret = FFJ_U16; break;
    case C_I8: out->ret = FFJ_I8; break;
    case C_U8: out->ret = FFJ_U8; break;
    default: return 0;
    }
    out->fn = (void *)(uintptr_t)p->addr;
    out->nargs = p->sig.nargs;
    return 1;
}

static int make_prepared(VM *vm, int64_t addr, const SString *sigs, SpValue *ret, int share) {
    Sig sig;
    if (parse_sig(vm, sigs, &sig)) return 1;
    PrepFn *p = NULL;
    if (share)
        for (size_t i = 0; i < g_nprep; i++)
            if (g_prep[i]->addr == addr && strlen(g_prep[i]->key) == sigs->len && memcmp(g_prep[i]->key, sigs->dp, sigs->len) == 0) { p = g_prep[i]; break; }
    if (!p) {
        p = calloc(1, sizeof *p);
        char *key = malloc(sigs->len + 1);
        if (!p || !key) { free(p); free(key); return vm_set_error(vm, E_MEMORY, "out of memory"); }
        memcpy(key, sigs->dp, sigs->len);
        key[sigs->len] = 0;
        /* argument counts are checked by do_call so that the messages stay those of the unprepared path */
        p->d = (NativeDesc){"ffi function", 0, -1, prep_invoke};
        p->addr = addr;
        p->sig = sig;
        p->key = key;
        p->jit_ok = !sig.variadic && sig.ret != C_STRUCT && sig.ret != C_STR && sig.ret != C_F80;
        for (int i = 0; i < sig.nargs; i++)
            if (sig.args[i] == C_PTR || sig.args[i] == C_STR || sig.args[i] == C_STRUCT || sig.args[i] == C_F80) p->jit_ok = 0;
        if (share) {
            if (g_nprep == g_capprep) {
                size_t nc = g_capprep ? g_capprep * 2 : 16;
                PrepFn **np = realloc(g_prep, nc * sizeof *np);
                if (!np) { free(key); free(p); return vm_set_error(vm, E_MEMORY, "out of memory"); }
                g_prep = np;
                g_capprep = nc;
            }
            g_prep[g_nprep++] = p;
        }
    }
    *ret = v_obj(T_FUNCTION, vm_new_native(vm, &p->d));
    return 0;
}

static int f_prep(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (need_cap(vm)) return 1;
    int64_t addr = 0;
    if (a_int64(vm, argv[0], "address", &addr)) return 1;
    if (addr == 0) return vm_set_error(vm, E_VALUE, "null function pointer");
    if (argv[1].type != T_STRING) return vm_set_error(vm, E_TYPE, "signature must be a string");
    return make_prepared(vm, addr, AS_STR(argv[1]), ret, 1);
}

/* asm(code, sig): machine code of the host ISA, run as a C-ABI function. Needs the separate `asm` capability: running
 * arbitrary machine code is a stronger grant than calling symbols that already exist. The code is copied into its own
 * mapping that is writable while it is filled and executable (never both) afterwards; mappings live until the process
 * ends, and the total is capped. */
static size_t g_asm_total;
static int f_asm(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (!FFI_SUPPORTED) return vm_set_error(vm, E_RUNTIME, "asm is not supported on this platform (x86-64 and AArch64 only)");
    if (!(vm->caps & CAP_ASM) || vm->deterministic)
        return vm_set_error(vm, E_PERM, "asm is not permitted (run with --allow-asm; it is never available with --deterministic)");
    if (argv[1].type != T_STRING) return vm_set_error(vm, E_TYPE, "signature must be a string");
    /* the code is a string of bytes or an array of ints 0..255 */
    size_t len = 0;
    if (argv[0].type == T_STRING) len = AS_STR(argv[0])->len;
    else if (argv[0].type == T_ARRAY) {
        const SArray *ca = AS_ARRAY(argv[0]);
        for (int64_t i = 0; i < ca->len; i++)
            if (array_get(ca, i).type != T_INT || array_get(ca, i).as.i < 0 || array_get(ca, i).as.i > 255)
                return vm_set_error(vm, E_VALUE, "machine code array element %lld is not a byte (0..255)", (long long)i);
        len = (size_t)ca->len;
    } else return vm_set_error(vm, E_TYPE, "machine code must be a string or an array of bytes, not %s", type_name(argv[0]));
    if (len == 0) return vm_set_error(vm, E_VALUE, "machine code is empty");
    size_t page = (size_t)sysconf(_SC_PAGESIZE), size = (len + page - 1) / page * page;
    if (size > ((size_t)1 << 20) || g_asm_total + size > ((size_t)64 << 20)) return vm_set_error(vm, E_VALUE, "too much machine code");
    void *mem = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) return vm_set_error(vm, E_MEMORY, "cannot map memory for machine code");
    if (argv[0].type == T_STRING) memcpy(mem, AS_STR(argv[0])->dp, len);
    else for (size_t i = 0; i < len; i++) ((unsigned char *)mem)[i] = (unsigned char)array_get(AS_ARRAY(argv[0]), (int64_t)i).as.i;
#if defined(__aarch64__)
    __builtin___clear_cache((char *)mem, (char *)mem + len);
#endif
    if (mprotect(mem, size, PROT_READ | PROT_EXEC) != 0) { munmap(mem, size); return vm_set_error(vm, E_MEMORY, "cannot make machine code executable"); }
    g_asm_total += size;
    return make_prepared(vm, (int64_t)(uintptr_t)mem, AS_STR(argv[1]), ret, 0);
}

const NativeDesc lib_ffi_fns[] = {
    {"register_views", 4, 4, f_register_views}, {"tcode", 1, 1, f_tcode},
    {"open", 1, 1, f_open}, {"sym", 2, 2, f_sym}, {"call", 3, 3, f_call}, {"alloc", 1, 1, cb_alloc},
    {"peek", 2, 2, f_peek}, {"poke", 3, 3, f_poke}, {"string_at", 1, 2, f_string_at}, {"copy_in", 2, 2, f_copy_in},
    {"callback", 2, 2, f_callback}, {"release_callback", 1, 1, f_release_callback}, {"abi", 0, 0, f_abi},
    {"prep", 2, 2, f_prep}, {"asm", 2, 2, f_asm}, {"gc_guard", 2, 2, f_gc_guard}, {"gc_pending", 0, 0, f_gc_pending}, {"copy", 3, 3, f_copy}, {"fill", 3, 3, f_fill}, {"errno", 0, 0, f_errno}, {"set_errno", 1, 1, f_set_errno},
    {NULL, 0, 0, NULL}};
#endif /* !(__wasi__ || _WIN32) */
