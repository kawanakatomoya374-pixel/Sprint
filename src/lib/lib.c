/* Standard library core: argument helpers, the prelude and the builtin module registry (SPEC 15). */
#include "lib_int.h"

/* ---------------------------------------------------------------- */
/* argument helpers                                                  */
/* ---------------------------------------------------------------- */
int sp_same(SpValue a, SpValue b) {
    if (a.type != b.type) return 0;
    switch (a.type) {
    case T_NIL: return 1;
    case T_BOOL: return a.as.b == b.as.b;
    case T_INT: return a.as.i == b.as.i;
    case T_FLOAT: return memcmp(&a.as.f, &b.as.f, sizeof a.as.f) == 0;
    default: return a.as.o == b.as.o;
    }
}

int need_int(VM *vm, SpValue v, const char *what, int64_t *out) {
    if (v.type != T_INT) return vm_set_error(vm, E_TYPE, "%s must be int, not %s", what, type_name(v));
    *out = v.as.i;
    return 0;
}
int need_str(VM *vm, SpValue v, const char *what) {
    if (v.type != T_STRING) return vm_set_error(vm, E_TYPE, "%s must be string, not %s", what, type_name(v));
    return 0;
}
int need_num(VM *vm, SpValue v, const char *what, double *out) {
    if (v.type == T_INT) *out = (double)v.as.i;
    else if (v.type == T_FLOAT) *out = v.as.f;
    else if (vm->lua) return lua_need_num(vm, v, what, out);
    else return vm_set_error(vm, E_TYPE, "%s must be a number, not %s", what, type_name(v));
    return 0;
}
SpValue vstr(VM *vm, const char *s, size_t n) { return v_obj(T_STRING, vm_new_string(vm, s, n)); }

#if defined(__SSE2__)
#include <emmintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#endif
int find_bytes(const char *h, size_t hl, const char *nd, size_t nl, size_t start) {
    if (nl == 0) return start <= hl ? (int)start : -1;
    if (hl < nl || start > hl - nl) return -1;
    if (nl == 1) {
        const char *q = (const char *)memchr(h + start, nd[0], hl - start);
        return q ? (int)(q - h) : -1;
    }
    size_t i = start;
#if defined(__SSE2__)
    {   /* two needle bytes (the ones that are rarest in text) are compared at 16 positions at once; only the positions where both match are verified */
        size_t p1 = 0, p2 = nl - 1;
        unsigned r1 = 1000U, r2 = 1000U;
        for (size_t k = 0; k < nl && k < 32; k++) {
            const unsigned char ch = (unsigned char)nd[k];
            const unsigned rk = ch == ' ' ? 250U : (ch >= 'a' && ch <= 'z') ? 200U : (ch >= '0' && ch <= '9') ? 150U : (ch >= 'A' && ch <= 'Z') ? 100U : 30U;
            if (rk < r1) { r2 = r1; p2 = p1; r1 = rk; p1 = k; }
            else if (rk < r2) { r2 = rk; p2 = k; }
        }
        if (p1 == p2) p2 = p1 == 0 ? nl - 1 : 0;
        const __m128i f = _mm_set1_epi8(nd[p1]), l = _mm_set1_epi8(nd[p2]);
        const size_t last = hl - nl;   /* the highest start position */
        while (i + 16 <= last + 1) {
            const __m128i a = _mm_loadu_si128((const __m128i *)(const void *)(h + i + p1));
            const __m128i b = _mm_loadu_si128((const __m128i *)(const void *)(h + i + p2));
            unsigned m = (unsigned)_mm_movemask_epi8(_mm_and_si128(_mm_cmpeq_epi8(a, f), _mm_cmpeq_epi8(b, l)));
            while (m) {
                const unsigned k = (unsigned)__builtin_ctz(m);
                if (memcmp(h + i + k, nd, nl) == 0) return (int)(i + k);
                m &= m - 1U;
            }
            i += 16;
        }
    }
#elif defined(__ARM_NEON)
    {   /* the same scan with NEON: a 4-bit-per-byte match mask */
        size_t p1 = 0, p2 = nl - 1;
        unsigned r1 = 1000U, r2 = 1000U;
        for (size_t k = 0; k < nl && k < 32; k++) {
            const unsigned char ch = (unsigned char)nd[k];
            const unsigned rk = ch == ' ' ? 250U : (ch >= 'a' && ch <= 'z') ? 200U : (ch >= '0' && ch <= '9') ? 150U : (ch >= 'A' && ch <= 'Z') ? 100U : 30U;
            if (rk < r1) { r2 = r1; p2 = p1; r1 = rk; p1 = k; }
            else if (rk < r2) { r2 = rk; p2 = k; }
        }
        if (p1 == p2) p2 = p1 == 0 ? nl - 1 : 0;
        const uint8x16_t f = vdupq_n_u8((uint8_t)nd[p1]), l = vdupq_n_u8((uint8_t)nd[p2]);
        const size_t last = hl - nl;
        while (i + 16 <= last + 1) {
            const uint8x16_t a = vld1q_u8((const uint8_t *)(h + i + p1));
            const uint8x16_t b = vld1q_u8((const uint8_t *)(h + i + p2));
            const uint8x16_t x = vandq_u8(vceqq_u8(a, f), vceqq_u8(b, l));
            uint64_t m = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(x), 4)), 0);
            while (m) {
                const unsigned k = (unsigned)__builtin_ctzll(m) >> 2;
                if (memcmp(h + i + k, nd, nl) == 0) return (int)(i + k);
                m &= ~(0xFULL << (k * 4U));
            }
            i += 16;
        }
    }
#endif
    for (; i + nl <= hl; i++)
        if (h[i] == nd[0] && memcmp(h + i, nd, nl) == 0) return (int)i;
    return -1;
}

/* ---------------------------------------------------------------- */
/* prelude                                                           */
/* ---------------------------------------------------------------- */
void sink_stdout(void *ud, const char *s, size_t n) { vm_out_write((VM *)ud, s, n); }

static int n_print(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)ret;
    if (!(vm->caps & CAP_STDIO_WRITE)) return vm_set_error(vm, E_PERM, "stdout is not permitted");
    Out o = {0};
    o.sink = sink_stdout;
    o.ud = vm;
    for (int i = 0; i < argc; i++) {
        if (i) out_put(&o, " ", 1);
        fmt_value(vm, argv[i], 0, 0, &o);
    }
    out_put(&o, "\n", 1);
    return 0;
}

static int n_len(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    switch (argv[0].type) {
    case T_STRING: *ret = v_int(AS_STR(argv[0])->len); return 0;
    case T_ARRAY: *ret = v_int(AS_ARRAY(argv[0])->len); return 0;
    case T_TABLE: *ret = v_int(table_count(AS_TABLE(argv[0]))); return 0;
    case T_NATIVE:
        if (typed_is(argv[0])) { *ret = v_int(typed_len(argv[0])); return 0; }
        return vm_set_error(vm, E_TYPE, "object of type '%s' has no len()", type_name(argv[0]));
    case T_INSTANCE: {
        /* a class may define __len(self) */
        SpValue fn;
        SString *hs = vm_new_string(vm, "__len", 5);
        if (table_get_sstr(AS_INSTANCE(argv[0])->cls->methods, hs, &fn)) {
            SpValue r = v_nil();
            if (vm_call(vm, fn, 1, argv, &r)) return 1;
            if (r.type != T_INT) return vm_set_error(vm, E_TYPE, "__len must return an int");
            *ret = r;
            return 0;
        }
        return vm_set_error(vm, E_TYPE, "object of type '%s' has no len()", type_name(argv[0]));
    }
    default: return vm_set_error(vm, E_TYPE, "object of type '%s' has no len()", type_name(argv[0]));
    }
}

static int n_type(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    *ret = v_obj(T_STRING, vm->type_names[argv[0].type]);
    return 0;
}

static int n_to_string(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    *ret = v_obj(T_STRING, vm_to_string(vm, argv[0]));
    return 0;
}

static int parse_int_text(const char *s, size_t n, int64_t *out) {
    {   /* the common case: an optional '-' and 1..18 plain decimal digits (cannot overflow); anything else takes the general path */
        size_t j = n > 0 && s[0] == '-' ? 1 : 0;
        if (n > j && n - j <= 18) {
            int64_t v = 0;
            size_t k = j;
            for (; k < n; k++) {
                unsigned d = (unsigned)(unsigned char)s[k] - '0';
                if (d > 9) break;
                v = v * 10 + (int64_t)d;
            }
            if (k == n) { *out = j ? -v : v; return 1; }
        }
    }
    size_t i = 0;
    int neg = 0;
    if (i < n && (s[i] == '+' || s[i] == '-')) { neg = s[i] == '-'; i++; }
    unsigned base = 10;
    if (i + 1 < n && s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X')) { base = 16; i += 2; }
    else if (i + 1 < n && s[i] == '0' && (s[i + 1] == 'b' || s[i + 1] == 'B')) { base = 2; i += 2; }
    else if (i + 1 < n && s[i] == '0' && (s[i + 1] == 'o' || s[i + 1] == 'O')) { base = 8; i += 2; }
    if (i >= n) return 0;
    uint64_t v = 0;
    int digits = 0, last_us = 0;
    for (; i < n; i++) {
        char c = s[i];
        if (c == '_') {
            if (!digits || last_us) return 0;
            last_us = 1;
            continue;
        }
        unsigned d;
        if (c >= '0' && c <= '9') d = (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (unsigned)(c - 'a') + 10u;
        else if (c >= 'A' && c <= 'F') d = (unsigned)(c - 'A') + 10u;
        else return 0;
        if (d >= base) return 0;
        if (v > (UINT64_MAX - d) / base) return 0;
        v = v * base + d;
        digits++;
        last_us = 0;
    }
    if (!digits || last_us) return 0;
    if (neg) {
        if (v > (uint64_t)INT64_MAX + 1u) return 0;
        *out = v == (uint64_t)INT64_MAX + 1u ? INT64_MIN : -(int64_t)v;
    } else {
        if (v > (uint64_t)INT64_MAX) return 0;
        *out = (int64_t)v;
    }
    return 1;
}

/* A plain decimal number ([+-]digits[.digits][e[+-]digits]) whose digits make an integer below 2^53 and whose power of ten is exact: one multiplication or
 * division then rounds correctly, as strtod would. 0: another kind of text, or not that simple. */
int sp_dec_num(const char *s, size_t n, double *out) {
    static const double pw[23] = {1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
    const char *p = s, *const end = s + n, *first;
    const int neg = p < end && *p == '-';
    uint64_t m = 0U;
    long e10 = 0;
    ptrdiff_t nd;
    if (p < end && (*p == '-' || *p == '+')) p++;
    first = p;
    while (p < end && (unsigned)(*p - '0') < 10U) m = m * 10U + (uint64_t)(*p++ - '0');
    nd = p - first;
    if (p < end && *p == '.') {
        const char *const f = ++p;
        while (p < end && (unsigned)(*p - '0') < 10U) m = m * 10U + (uint64_t)(*p++ - '0');
        nd += p - f;
        e10 = -(long)(p - f);
    }
    if (nd < 1 || nd > 18 || m > (UINT64_C(1) << 53)) return 0;
    if (p < end && (*p == 'e' || *p == 'E')) {
        int x = 0, ng;
        p++;
        ng = p < end && *p == '-';
        if (p < end && (*p == '-' || *p == '+')) p++;
        if (p >= end || end - p > 3) return 0;
        while (p < end && (unsigned)(*p - '0') < 10U) x = x * 10 + (*p++ - '0');
        e10 += ng ? -x : x;
    }
    if (p != end || e10 < -22 || e10 > 22) return 0;
    const double d = e10 < 0 ? (double)m / pw[-e10] : (double)m * pw[e10];
    *out = neg ? -d : d;
    return 1;
}
int sp_parse_int_text(const char *s, size_t n, int64_t *out) { return parse_int_text(s, n, out); }   /* the JIT's to_int helper */

static int n_to_int(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    SpValue v = argv[0];
    if (v.type == T_INT) { *ret = v; return 0; }
    if (v.type == T_FLOAT) {
        double f = v.as.f;
        if (isnan(f) || isinf(f) || f >= 9223372036854775808.0 || f < -9223372036854775808.0)
            return vm_set_error(vm, E_VALUE, "cannot convert float to int: out of range");
        *ret = v_int((int64_t)f);
        return 0;
    }
    if (v.type == T_STRING) {
        int64_t r;
        if (!parse_int_text(AS_STR(v)->dp, AS_STR(v)->len, &r))
            return vm_set_error(vm, E_VALUE, "invalid integer literal: \"%s\"", AS_STR(v)->dp);
        *ret = v_int(r);
        return 0;
    }
    return vm_set_error(vm, E_TYPE, "to_int() argument must be int, float or string, not %s", type_name(v));
}

static int n_to_float(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    SpValue v = argv[0];
    if (v.type == T_INT) { *ret = v_float((double)v.as.i); return 0; }
    if (v.type == T_FLOAT) { *ret = v; return 0; }
    if (v.type == T_STRING) {
        const SString *s = AS_STR(v);
        if (s->len == 3U && memcmp(s->dp, "inf", 3) == 0) { *ret = v_float((double)INFINITY); return 0; }
        if (s->len == 4U && memcmp(s->dp, "-inf", 4) == 0) { *ret = v_float(-(double)INFINITY); return 0; }
        if (s->len == 3U && memcmp(s->dp, "nan", 3) == 0) { *ret = v_float((double)NAN); return 0; }
        char buf[128];
        size_t bl = 0;
        int ok = s->len > 0 && s->len < sizeof buf;
        for (size_t i = 0; ok && i < s->len; i++) {
            char c = s->dp[i];
            if (c == '_') continue;
            if (!((c >= '0' && c <= '9') || c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-')) ok = 0;
            else buf[bl++] = c;
        }
        if (ok) {
            buf[bl] = 0;
            char *end;
            double d;
            if (sp_dec_num(buf, bl, &d)) { *ret = v_float(d); return 0; }
            d = strtod(buf, &end);
            if (bl > 0 && *end == 0 && !isinf(d)) { *ret = v_float(d); return 0; }
        }
        return vm_set_error(vm, E_VALUE, "invalid float literal: \"%s\"", s->dp);
    }
    return vm_set_error(vm, E_TYPE, "to_float() argument must be int, float or string, not %s", type_name(v));
}

static int range_next(VM *vm, SIterator *it, SpValue out[2]) {
    (void)vm;
    int64_t cur = it->a, stop = it->b, step = it->c;
    if (step > 0 ? cur >= stop : cur <= stop) return 1;
    out[0] = v_int(cur);
    int64_t nx;
    if (__builtin_add_overflow(cur, step, &nx)) nx = stop; /* past the int range: terminate */
    it->a = nx;
    return 0;
}
static const IterClass range_class = {"range", 1, range_next};

/* `x in range(...)`: does the range still yield x? Returns 0 (not a range / not an int), else 1 with *out set. */
int range_has(SpValue it, SpValue x, int *out) {
    if (it.type != T_ITERATOR || AS_ITER(it)->cls != &range_class) return 0;
    if (!IS_INT(x)) { *out = 0; return 1; }
    const SIterator *r = AS_ITER(it);
    int64_t cur = r->a, stop = r->b, step = r->c, v = x.as.i;
    if (step > 0 ? (v < cur || v >= stop) : (v > cur || v <= stop)) { *out = 0; return 1; }
    *out = ((step > 0 ? (uint64_t)v - (uint64_t)cur : (uint64_t)cur - (uint64_t)v) % (step > 0 ? (uint64_t)step : (uint64_t)0 - (uint64_t)step)) == 0;
    return 1;
}

static int n_range(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    int64_t v[3] = {0, 0, 1};
    if (argc == 1) {
        if (need_int(vm, argv[0], "range stop", &v[1])) return 1;
    } else {
        if (need_int(vm, argv[0], "range start", &v[0]) || need_int(vm, argv[1], "range stop", &v[1])) return 1;
        if (argc == 3 && need_int(vm, argv[2], "range step", &v[2])) return 1;
    }
    if (v[2] == 0) return vm_set_error(vm, E_VALUE, "range() step must not be zero");
    *ret = v_obj(T_ITERATOR, vm_new_iterator(vm, &range_class, v_nil(), v[0], v[1], v[2]));
    return 0;
}


/* enumerate(xs, start = 0): (index, element) pairs of an array, the keys of a table, or the values of another iterator, counting from start.
 * held = the source, a = the position in it (a table's cursor), b = the next number. */
static int enumerate_next(VM *vm, SIterator *it, SpValue out[2]) {
    SpValue src = it->held;
    SpValue v = v_nil();
    if (src.type == T_ARRAY) {
        if (it->a >= AS_ARRAY(src)->len) return 1;
        v = array_get(AS_ARRAY(src), it->a++);
    } else if (src.type == T_TABLE) {
        SpValue k, val;
        int64_t c = table_next(AS_TABLE(src), it->a, &k, &val);
        if (c < 0) return 1;
        it->a = c;
        v = k;
    } else {
        SpValue o2[2];
        SIterator *in = AS_ITER(src);
        if (in->cls->next(vm, in, o2)) return 1;
        v = o2[0];
    }
    out[0] = v_int(it->b++);
    out[1] = v;
    return 0;
}
static const IterClass enumerate_class = {"enumerate", 2, enumerate_next};
const IterClass *enumerate_iter_class(void) { return &enumerate_class; }

static int n_enumerate(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    int64_t start = 0;
    if (argv[0].type != T_ARRAY && argv[0].type != T_TABLE && !(argv[0].type == T_ITERATOR && AS_ITER(argv[0])->cls->arity == 1))
        return vm_set_error(vm, E_TYPE, "enumerate() needs an array, a table or a range, not %s", type_name(argv[0]));
    if (argc == 2 && need_int(vm, argv[1], "enumerate start", &start)) return 1;
    *ret = v_obj(T_ITERATOR, vm_new_iterator(vm, &enumerate_class, argv[0], 0, start, 0));
    return 0;
}

static int n_error(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    if (need_str(vm, argv[0], "error kind") || need_str(vm, argv[1], "error message")) return 1;
    SString *k = AS_STR(argv[0]);
    int code = err_kind_code(k->dp, k->len);
    if (code < 0) return vm_set_error(vm, E_VALUE, "'%s' is not a constructible error kind", k->dp);
    if (code == 0) {
        code = E_USER;
        if (k->len == 0 || !(isalpha((unsigned char)k->dp[0]) || k->dp[0] == '_'))
            return vm_set_error(vm, E_VALUE, "error kind must be an identifier");
    }
    SpValue cause = argc > 2 ? argv[2] : v_nil();
    if (cause.type != T_NIL && cause.type != T_ERROR) return vm_set_error(vm, E_TYPE, "error cause must be an error or nil");
    SError *e = vm_make_error(vm, code, k, AS_STR(argv[1]));
    e->cause = cause;
    if (argc > 3) e->data = argv[3];
    *ret = v_obj(T_ERROR, e);
    return 0;
}

static int n_error_trace(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_ERROR) return vm_set_error(vm, E_TYPE, "error_trace() argument must be an error");
    *ret = v_obj(T_STRING, error_trace(vm, AS_ERROR(argv[0])));
    return 0;
}

/* `$inrange(v, lo, hi)`: the test of a `lo..hi` match pattern; false (not an error) for values of another kind. */
static int n_inrange(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)vm; (void)argc;
    SpValue v = argv[0], lo = argv[1], hi = argv[2];
    int ok = 0;
    if (IS_INT(v) && IS_INT(lo) && IS_INT(hi)) {
        ok = v.as.i >= lo.as.i && v.as.i <= hi.as.i;
    } else if (IS_NUM(v) && IS_NUM(lo) && IS_NUM(hi)) {
        double x = IS_INT(v) ? (double)v.as.i : v.as.f;
        double a = IS_INT(lo) ? (double)lo.as.i : lo.as.f;
        double b = IS_INT(hi) ? (double)hi.as.i : hi.as.f;
        ok = x >= a && x <= b;
    } else if (IS_STR(v) && IS_STR(lo) && IS_STR(hi)) {
        SString *x = AS_STR(v), *a = AS_STR(lo), *b = AS_STR(hi);
        size_t n1 = x->len < a->len ? x->len : a->len, n2 = x->len < b->len ? x->len : b->len;
        int c1 = memcmp(x->dp, a->dp, n1), c2 = memcmp(x->dp, b->dp, n2);
        int ge = c1 != 0 ? c1 > 0 : x->len >= a->len;
        int le = c2 != 0 ? c2 < 0 : x->len <= b->len;
        ok = ge && le;
    }
    *ret = v_bool(ok);
    return 0;
}

int n_has(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_TABLE) return vm_set_error(vm, E_TYPE, "has() requires a table, not %s", type_name(argv[0]));
    SpValue out;
    int found = 0;
    if (table_get(vm, AS_TABLE(argv[0]), argv[1], &out, &found)) return 1;
    *ret = v_bool(found);
    return 0;
}

static int n_delete(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_TABLE) return vm_set_error(vm, E_TYPE, "delete() requires a table, not %s", type_name(argv[0]));
    SpValue out;
    if (table_get(vm, AS_TABLE(argv[0]), argv[1], &out, NULL)) return 1;
    if (table_set(vm, AS_TABLE(argv[0]), argv[1], v_nil())) return 1;
    *ret = out;
    return 0;
}

/* `{a, ...rest}`: a copy of the table without the listed keys */
static int n_tomit(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    if (argv[0].type != T_TABLE) return vm_set_error(vm, E_TYPE, "cannot destructure %s with a table pattern", type_name(argv[0]));
    STable *t = AS_TABLE(argv[0]);
    STable *n = vm_new_table(vm, table_count(t));
    SpValue k, v;
    int64_t c = 0;
    while ((c = table_next(t, c, &k, &v)) >= 0) {
        int skip = 0;
        for (int i = 1; i < argc; i++) if (value_eq(k, argv[i])) { skip = 1; break; }
        if (!skip && table_set(vm, n, k, v)) return 1;
    }
    *ret = v_obj(T_TABLE, n);
    return 0;
}

static int deep_eq(VM *vm, SpValue a, SpValue b, int depth, int *res) {
    if (depth > 256) return vm_set_error(vm, E_VALUE, "deep_equal: nesting too deep (or cyclic structure)");
    if (a.type == T_ARRAY && b.type == T_ARRAY) {
        SArray *x = AS_ARRAY(a), *y = AS_ARRAY(b);
        if (x == y) { *res = 1; return 0; }
        if (x->len != y->len) { *res = 0; return 0; }
        for (int64_t i = 0; i < x->len; i++) {
            if (deep_eq(vm, array_get(x, i), array_get(y, i), depth + 1, res)) return 1;
            if (!*res) return 0;
        }
        *res = 1;
        return 0;
    }
    if (a.type == T_TABLE && b.type == T_TABLE) {
        STable *x = AS_TABLE(a), *y = AS_TABLE(b);
        if (x == y) { *res = 1; return 0; }
        if (table_count(x) != table_count(y)) { *res = 0; return 0; }
        SpValue k, v, w;
        int64_t c = 0;
        while ((c = table_next(x, c, &k, &v)) >= 0) {
            int found = 0;
            if (table_get(vm, y, k, &w, &found)) return 1;
            if (!found) { *res = 0; return 0; }
            if (deep_eq(vm, v, w, depth + 1, res)) return 1;
            if (!*res) return 0;
        }
        *res = 1;
        return 0;
    }
    *res = value_eq(a, b);
    return 0;
}

static int n_deep_equal(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int r = 0;
    if (deep_eq(vm, argv[0], argv[1], 0, &r)) return 1;
    *ret = v_bool(r);
    return 0;
}

static int n_classof(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)vm; (void)argc;
    *ret = argv[0].type == T_INSTANCE ? v_obj(T_CLASS, AS_INSTANCE(argv[0])->cls) : v_nil();
    return 0;
}
static int n_class_name(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_CLASS) return vm_set_error(vm, E_TYPE, "class_name() requires a class, not %s", type_name(argv[0]));
    *ret = v_obj(T_STRING, AS_CLASS(argv[0])->name);
    return 0;
}
static int n_is_instance(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[1].type != T_CLASS) return vm_set_error(vm, E_TYPE, "is_instance() requires a class, not %s", type_name(argv[1]));
    int r = 0;
    if (argv[0].type == T_INSTANCE)
        for (const SClass *k = AS_INSTANCE(argv[0])->cls; k; k = k->parent)
            if (k == AS_CLASS(argv[1])) { r = 1; break; }
    *ret = v_bool(r);
    return 0;
}


/* named arguments: $ncall(target, method name | nil, [positional], {name: value}). The callee's parameter names are the string constant
 * "\x01 name \x02 name \x02 ..." the compiler adds to every function; the arguments are put in parameter order and the call is made. A skipped
 * optional parameter takes its default when that is a literal. */
static const char *pnames_of(const Proto *p, size_t *len) {
    for (int i = p->nconsts - 1; i >= 0; i--)
        if (p->consts[i].type == T_STRING && AS_STR(p->consts[i])->len >= 2 && AS_STR(p->consts[i])->dp[0] == 1) {
            *len = AS_STR(p->consts[i])->len;
            return AS_STR(p->consts[i])->dp;
        }
    return NULL;
}

static int n_ncall(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    SpValue target = argv[0], fn = target, selfv = v_nil();
    int off = 0;   /* parameters before the caller's first one: `self` of a method or a constructor */
    if (argv[2].type != T_ARRAY || argv[3].type != T_TABLE) return vm_set_error(vm, E_TYPE, "bad named call");
    SArray *pos = AS_ARRAY(argv[2]);
    STable *named = AS_TABLE(argv[3]);
    if (argv[1].type == T_STRING) {
        SString *mn = AS_STR(argv[1]);
        SpValue m;
        if (target.type == T_INSTANCE) {
            if (table_get_sstr(AS_INSTANCE(target)->cls->methods, mn, &m)) { fn = m; selfv = target; off = 1; }
            else return vm_set_error(vm, E_TYPE, "'%s' has no method '%s' (named arguments need a method or a function)", type_name(target), mn->dp);
        } else if (target.type == T_MODULE && table_get_sstr(AS_MODULE(target)->exports, mn, &m)) fn = m;
        else if (target.type == T_TABLE && table_get_sstr(AS_TABLE(target), mn, &m)) fn = m;
        else return vm_set_error(vm, E_TYPE, "cannot call '%s' of %s with named arguments", mn->dp, type_name(target));
    }
    SpValue callee = fn;
    if (fn.type == T_CLASS) {
        SpValue init;
        SString *iname = vm_new_string(vm, "init", 4);
        if (!table_get_sstr(AS_CLASS(fn)->methods, iname, &init) || init.type != T_FUNCTION) return vm_set_error(vm, E_TYPE, "class '%s' has no init: named arguments need parameters", AS_CLASS(fn)->name->dp);
        fn = init;
        off = 1;
    }
    if (fn.type != T_FUNCTION || AS_FUNC(fn)->proto == NULL) return vm_set_error(vm, E_TYPE, "named arguments need a Sprint function, not %s", type_name(fn));
    Proto *p = AS_FUNC(fn)->proto;
    size_t nl = 0;
    const char *names = pnames_of(p, &nl);
    if (names == NULL && p->nparams > 0) return vm_set_error(vm, E_TYPE, "this function has no parameter names");
    int np = p->nparams - off;
    if (np < 0) np = 0;
    if (pos->len > np && !p->has_rest) return vm_set_error(vm, E_TYPE, "too many positional arguments");
    SpValue *av = malloc(sizeof *av * (size_t)(np + (int)pos->len + 1));
    unsigned char *have = calloc((size_t)np + 1U, 1U);
    if (!av || !have) { free(av); free(have); return vm_set_error(vm, E_RUNTIME, "out of memory"); }
    int rc = 0, top = (int)pos->len < np ? (int)pos->len : np;
    for (int i = 0; i < (int)pos->len; i++) { av[i] = array_get(pos, i); if (i < np) have[i] = 1; }
    top = (int)pos->len;
    SpValue k, v;
    int64_t cur = 0;
    while ((cur = table_next(named, cur, &k, &v)) >= 0) {
        int idx = -1;
        const char *q = names + 1;   /* after the \x01 */
        for (int i = 0; i < p->nparams && (size_t)(q - names) < nl; i++) {
            const char *e = memchr(q, 2, nl - (size_t)(q - names));
            if (e == NULL) break;
            if (i >= off && (size_t)(e - q) == AS_STR(k)->len && memcmp(q, AS_STR(k)->dp, AS_STR(k)->len) == 0) { idx = i - off; break; }
            q = e + 1;
        }
        if (idx < 0) { rc = vm_set_error(vm, E_TYPE, "unexpected named argument '%s'", AS_STR(k)->dp); goto done; }
        if (have[idx]) { rc = vm_set_error(vm, E_TYPE, "argument '%s' given twice", AS_STR(k)->dp); goto done; }
        av[idx] = v;
        have[idx] = 1;
        if (idx + 1 > top) top = idx + 1;
    }
    for (int i = 0; i < top && i < np; i++) {
        if (have[i]) continue;
        const int gi = i + off;
        if (gi < p->nrequired) {
            const char *q = names + 1;
            for (int j = 0; j < gi; j++) q = (const char *)memchr(q, 2, nl - (size_t)(q - names)) + 1;
            const char *e = (const char *)memchr(q, 2, nl - (size_t)(q - names));
            rc = vm_set_error(vm, E_TYPE, "missing argument '%.*s'", (int)(e - q), q);
            goto done;
        }
        if (!proto_const_defaults(p)) { rc = vm_set_error(vm, E_TYPE, "cannot skip parameter %d: its default is not a literal", gi + 1 - off); goto done; }
        av[i] = p->defk[gi - p->nrequired];
    }
    if (off == 1 && selfv.type != T_NIL) {   /* a method call: the receiver goes first */
        SpValue *full = malloc(sizeof *full * (size_t)(top + 1));
        if (!full) { rc = vm_set_error(vm, E_RUNTIME, "out of memory"); goto done; }
        full[0] = selfv;
        for (int i = 0; i < top; i++) full[i + 1] = av[i];
        rc = vm_call(vm, fn, top + 1, full, ret);
        free(full);
    } else {
        rc = vm_call(vm, callee, top, av, ret);
    }
done:
    free(av);
    free(have);
    return rc;
}

/* INVOKE_NAMED on a receiver whose method has other parameters than the call was laid out for: undo the layout and make the call as $ncall does.
 * argv is the receiver and its arguments; the four stack slots after them are scratch (nil on entry). */
int lib_named_slow(VM *vm, SString *name, const SString *spec, int argc, SpValue *argv, SpValue *ret) {
    SpValue *t = argv + argc + 1;
    const char *q = spec->dp + argc, *end = spec->dp + spec->len;
    t[0] = argv[0];
    t[1] = v_obj(T_STRING, name);
    SArray *pos = array_from(vm, argv + 1, 0);
    t[2] = v_obj(T_ARRAY, pos);
    STable *named = vm_new_table(vm, 4);
    t[3] = v_obj(T_TABLE, named);
    if (spec->len >= (size_t)argc && q < end) q++;   /* the \x01 */
    for (int i = -1; i < argc; i++) {       /* -1: self */
        const char *e = q < end ? memchr(q, 2, (size_t)(end - q)) : NULL;
        if (e == NULL) return vm_set_error(vm, E_RUNTIME, "corrupt bytecode: INVOKE_NAMED");
        const char mark = i < 0 ? 'd' : spec->dp[i];
        if (mark == 'n') {
            if (table_set(vm, named, v_obj(T_STRING, vm_new_string(vm, q, (size_t)(e - q))), argv[i + 1])) return 1;
        } else if (mark != 'd') (void)array_push(vm, pos, argv[i + 1]);
        q = e + 1;
    }
    return n_ncall(vm, 4, t, ret);
}

static const NativeDesc prelude_fns[] = {
    {"print", 0, -1, n_print},       {"len", 1, 1, n_len},
    {"type", 1, 1, n_type},          {"to_string", 1, 1, n_to_string},
    {"to_int", 1, 1, n_to_int},      {"to_float", 1, 1, n_to_float},
    {"range", 1, 3, n_range},        {"enumerate", 1, 2, n_enumerate},        {"error", 2, 4, n_error},
    {"error_trace", 1, 1, n_error_trace}, {"has", 2, 2, n_has},
    {"delete", 2, 2, n_delete},      {"deep_equal", 2, 2, n_deep_equal},
    {"classof", 1, 1, n_classof},    {"class_name", 1, 1, n_class_name},
    {"is_instance", 2, 2, n_is_instance},
    {"$tomit", 1, -1, n_tomit},
    {"$ncall", 4, 4, n_ncall},
    {"$len", 1, 1, n_len}, {"$inrange", 3, 3, n_inrange}, {"$is", 2, 2, n_is_instance}, {"$has", 2, 2, n_has}, /* destructuring defaults; unshadowable */
    {"$in", 2, 2, n_in}, /* target of `x in c`; not an identifier, so only the parser can name it */
    {NULL, 0, 0, NULL}};

int lib_prelude_index(const char *name, size_t len) {
    for (int i = 0; prelude_fns[i].name; i++)
        if (prelude_fns[i].name[0] == name[0] && strlen(prelude_fns[i].name) == len && memcmp(prelude_fns[i].name, name, len) == 0) return i;
    return -1;
}
const NativeDesc *lib_prelude_desc(int idx) { return &prelude_fns[idx]; }
SpValue lib_prelude_value(VM *vm, int idx) { return vm->roots[idx]; }


/* ---------------------------------------------------------------- */
/* module registry                                                   */
/* ---------------------------------------------------------------- */
static const ModConst no_consts[] = {{NULL, 0, 0, 0}};
static const ModConst sys_consts[] = {{"args", 2, 0, 0}, {"platform", 2, 0, 0}, {"version", 2, 0, 0}, {NULL, 0, 0, 0}};
static const ModDesc modules[] = {
    {"math", math_fns, math_consts}, {"str", str_fns, no_consts}, {"table", table_fns, no_consts},
    {"io", io_fns, no_consts}, {"sys", sys_fns, sys_consts}, {"time", time_fns, no_consts},
    {"gc", gc_fns, no_consts}, {"coroutine", co_fns, no_consts},
    {"json", lib_json_fns, no_consts}, {"gfx", lib_gfx_fns, no_consts}, {"_love", lib_love_fns, no_consts}, {"_phys", lib_phys_fns, no_consts}, {"_ldata", lib_ldata_fns, no_consts}, {"_gl", lib_gl_fns, no_consts}, {"_ttf", lib_ttf_fns, no_consts}, {"_snd", lib_snd_fns, no_consts}, {"_joy", lib_joy_fns, no_consts}, {"_lua", lib_lua_fns, no_consts}, {"random", lib_random_fns, no_consts}, {"fs", lib_fs_fns, no_consts}, {"_ffi", lib_ffi_fns, no_consts}, {"_x11", lib_x11_fns, no_consts}, {"_win32", lib_win32_fns, no_consts}, {"_android", lib_android_fns, no_consts}, {"typed", lib_typed_fns, no_consts}, {"hash", lib_hash_fns, no_consts}, {"sslcore", lib_sslcore_fns, no_consts}, {"lpcc", lib_lpcc_fns, no_consts}, {"vt", lib_vt_fns, no_consts}, {"compress", lib_compress_fns, no_consts}, {NULL, NULL, NULL}};

const ModDesc *lib_find_module(const VM *vm, const char *name, size_t len) {
    for (int i = 0; modules[i].name; i++)
        if (strlen(modules[i].name) == len && memcmp(modules[i].name, name, len) == 0) return &modules[i];
    if (vm)
        for (int i = 0; i < vm->nhmods; i++)
            if (strlen(vm->hmods[i]->name) == len && memcmp(vm->hmods[i]->name, name, len) == 0) return &vm->hmods[i]->md;
    return NULL;
}

int lib_module_has(const ModDesc *m, const char *member, size_t len) {
    for (const NativeDesc *f = m->fns; f->name; f++)
        if (strlen(f->name) == len && memcmp(f->name, member, len) == 0) return 1;
    for (const ModConst *c = m->consts; c->name; c++)
        if (strlen(c->name) == len && memcmp(c->name, member, len) == 0) return 1;
    return 0;
}

SpValue lib_module_value(VM *vm, const char *name) {
    for (int i = 0; i < vm->nroots; i++)
        if (vm->roots[i].type == T_MODULE && strcmp(AS_MODULE(vm->roots[i])->name->dp, name) == 0)
            return vm->roots[i];
    const ModDesc *d = lib_find_module(vm, name, strlen(name));
    SModule *m = vm_new_module(vm, name);
    SpValue mv = v_obj(T_MODULE, m);
    vm_add_root(vm, mv);
    for (const NativeDesc *f = d->fns; f->name; f++)
        table_set_str(vm, m->exports, f->name, strlen(f->name), v_obj(T_FUNCTION, vm_new_native(vm, f)));
    for (const ModConst *c = d->consts; c->name; c++) {
        SpValue v;
        if (c->kind == 0) v = v_int(c->i);
        else if (c->kind == 1) v = v_float(c->f);
        else if (strcmp(name, "sys") == 0 && strcmp(c->name, "args") == 0) {
            SArray *a = vm_new_array(vm, vm->prog_argc);
            for (int i = 0; i < vm->prog_argc; i++) (void)array_push(vm, a, vstr(vm, vm->prog_argv[i], strlen(vm->prog_argv[i])));
            v = v_obj(T_ARRAY, a);
        } else if (strcmp(c->name, "platform") == 0) {
#if defined(__ANDROID__)
            v = vm->deterministic ? vstr(vm, "other", 5) : vstr(vm, "android", 7);
#elif defined(__linux__)
            v = vstr(vm, vm->deterministic ? "other" : "linux", 5);
#elif defined(__APPLE__)
            v = vstr(vm, vm->deterministic ? "other" : "macos", 5);
#elif defined(_WIN32)
            v = vm->deterministic ? vstr(vm, "other", 5) : vstr(vm, "windows", 7);
#else
            v = vstr(vm, "other", 5);
#endif
        } else {
            v = vstr(vm, SPRINT_VERSION, sizeof SPRINT_VERSION - 1U);
        }
        table_set_str(vm, m->exports, c->name, strlen(c->name), v);
    }
    return mv;
}

SpValue lib_module_export(VM *vm, const char *module, const char *member, int *found) {
    SpValue mv = lib_module_value(vm, module);
    SpValue out = v_nil();
    *found = table_get_str(AS_MODULE(mv)->exports, member, strlen(member), &out);
    return out;
}

void lib_init(VM *vm) {
    for (int i = 0; prelude_fns[i].name; i++) vm_add_root(vm, v_obj(T_FUNCTION, vm_new_native(vm, &prelude_fns[i])));
}
