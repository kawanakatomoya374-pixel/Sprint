/* Value formatting (SPEC 6.5, 6.6) and the buffered stdout. */
#include "value_int.h"

/* ---------------------------------------------------------------- */
/* formatting (SPEC 6.5, 6.6)                                        */
/* ---------------------------------------------------------------- */
void out_put(Out *o, const char *s, size_t n) {
    if (o->sink) o->sink(o->ud, s, n);
    else if (o->dst && o->len + n <= o->cap) memcpy(o->dst + o->len, s, n);
    o->len += n;
}

/* a * 10^p rounded to an integer, exactly (a >= 0, 0 <= p <= 18): 1, or 0 when it does not fit. A tie goes away from zero, or to the even one. */
__extension__ typedef unsigned __int128 U128;
static const uint64_t p10u[19] = {1U, 10U, 100U, 1000U, 10000U, 100000U, 1000000U, 10000000U, 100000000U, 1000000000U, 10000000000U, 100000000000U, 1000000000000U,
                                  10000000000000U, 100000000000000U, 1000000000000000U, 10000000000000000U, 100000000000000000U, 1000000000000000000U};
static int scaled(double a, int p, int away, uint64_t *q) {
    uint64_t b;
    if (!(a * (double)p10u[p] < 9e18)) return 0;
    memcpy(&b, &a, sizeof b);
    const int e = (int)(b >> 52 & 2047U);
    const U128 m = (U128)((b & ((UINT64_C(1) << 52) - 1U)) | (e ? UINT64_C(1) << 52 : 0U)) * p10u[p];
    const int sh = 1075 - (e ? e : 1);
    if (sh <= 0) { *q = (uint64_t)(m << -sh); return 1; }
    if (sh >= 120) { *q = 0U; return 1; }   /* m < 2^113 */
    const U128 half = (U128)1U << (sh - 1), rest = m & ((half << 1) - 1U);
    *q = (uint64_t)(m >> sh);
    if (rest > half || (rest == half && (away || (*q & 1U)))) ++*q;
    return 1;
}
/* q / 10^p with p decimals */
static size_t put_scaled(char *out, uint64_t q, int p) {
    char t[24];
    int n = 0;
    size_t k = 0;
    while (q != 0U || n <= p) { t[n++] = (char)('0' + (int)(q % 10U)); q /= 10U; }
    while (n > 0) {
        out[k++] = t[--n];
        if (n == p && p > 0) out[k++] = '.';
    }
    out[k] = 0;
    return k;
}
size_t fmt_fixed(char *out, double a, int p, int away) {
    uint64_t q;
    if (p < 0 || p > 17 || !(a >= 0.0) || !scaled(a, p, away, &q)) return 0;
    return put_scaled(out, q, p);
}
/* a >= 0 as %.*g with prec digits writes it (a tie: away from zero, as LuaJIT rounds); 0 = out of its range, or it needs an exponent */
size_t fmt_general(char *out, double a, int prec) {
    uint64_t q;
    int p;
    if (sp_feq(a, 0.0)) { out[0] = '0'; out[1] = 0; return 1; }
    if (prec < 1 || prec > 14 || !(a >= 1e-4 && a < (double)p10u[prec])) return 0;
    if (a >= 1.0) { p = prec - 1; while (p > 0 && a >= (double)p10u[prec - p]) p--; }
    else p = prec + (a >= 0.1 ? 0 : a >= 0.01 ? 1 : a >= 0.001 ? 2 : 3);
    if (!scaled(a, p, 1, &q)) return 0;
    if (q < p10u[prec - 1]) { if (p == 17 || !scaled(a, ++p, 1, &q)) return 0; }   /* 0.1 and the like as doubles are a little off */
    if (q < p10u[prec - 1] || q > p10u[prec] || (q == p10u[prec] && p == 0)) return 0;
    while (p > 0 && q % 10U == 0U) { q /= 10U; p--; }
    return put_scaled(out, q, p);
}

int sp_lua_numbers;
void fmt_float(double d, char *buf) {
    if (sp_lua_numbers && !isnan(d)) {
        if (d > -1e14 && d < 1e14 && sp_feq(d, floor(d)) && !(sp_feq(d, 0.0) && signbit(d))) { buf[sp_fmt_int(buf, (int64_t)d)] = 0; return; }
        const int neg = signbit(d) != 0;
        buf[0] = '-';
        if (sp_feq(d, 0.0) || fmt_general(buf + neg, fabs(d), 14) == 0U) (void)snprintf(buf, 40, "%.14g", d);
        return;
    }
    if (isnan(d)) { strcpy(buf, "nan"); return; }
    if (isinf(d)) { strcpy(buf, d < 0 ? "-inf" : "inf"); return; }
    if (sp_feq(d, 0.0)) { strcpy(buf, signbit(d) ? "-0.0" : "0.0"); return; }
    {   /* integral values and short decimals (m / 10^k, both exact doubles: the division is correctly rounded, so it round-trips) */
        static const double pw[9] = {1.0, 10.0, 100.0, 1000.0, 1e4, 1e5, 1e6, 1e7, 1e8};
        const double ad = fabs(d);
        if (ad >= 1e-4 && ad < 1e15) {
            for (int k = 0; k <= 8; k++) {
                const double m = ad * pw[k];
                if (m >= 1e15) break;   /* up to 15 digits: such a decimal is unique per double, so it is the shortest */
                uint64_t mi = (uint64_t)m;
                if (!sp_feq((double)mi, m) || !sp_feq((double)mi / pw[k], ad)) continue;
                int kk = k;
                while (kk > 0 && mi % 10U == 0U) { mi /= 10U; kk--; }
                char dg[24];
                const size_t nd = sp_fmt_int(dg, (int64_t)mi);
                size_t n = 0;
                if (d < 0) buf[n++] = '-';
                if (kk == 0) {
                    memcpy(buf + n, dg, nd); n += nd;
                    buf[n++] = '.'; buf[n++] = '0';
                } else if (nd > (size_t)kk) {
                    memcpy(buf + n, dg, nd - (size_t)kk); n += nd - (size_t)kk;
                    buf[n++] = '.';
                    memcpy(buf + n, dg + nd - (size_t)kk, (size_t)kk); n += (size_t)kk;
                } else {
                    buf[n++] = '0'; buf[n++] = '.';
                    for (size_t z = nd; z < (size_t)kk; z++) buf[n++] = '0';
                    memcpy(buf + n, dg, nd); n += nd;
                }
                buf[n] = 0;
                return;
            }
        }
    }
    {   /* the round trip is monotone in the precision: the shortest one by bisection */
        char t[352];
        int lo = 1, hi = 17;
        while (lo < hi) {
            const int mid = (lo + hi) / 2;
            snprintf(t, sizeof t, "%.*g", mid, d);
            if (sp_feq(strtod(t, NULL), d)) hi = mid; else lo = mid + 1;
        }
        snprintf(t, sizeof t, "%.*g", lo, d);
        memcpy(buf, t, 40); buf[39] = 0;
    }
    /* "%g" switches to exponent form as soon as the shortest digit string is
     * shorter than the exponent (100.0 -> "1e+02"); SPEC 6.6 wants 100.0, so
     * integral values below 1e16 are written in full. */
    const char *ex = strchr(buf, 'e');
    if (ex) {
        long x = strtol(ex + 1, NULL, 10);
        if (x >= 0 && x < 16) snprintf(buf, 40, "%lld", (long long)d);
    }
    if (!strchr(buf, '.') && !strchr(buf, 'e') && !strchr(buf, 'n')) strcat(buf, ".0");
}

static void put_repr_string(Out *o, SString *s) {
    out_put(o, "\"", 1);
    for (uint32_t i = 0; i < s->len; i++) {
        unsigned char c = (unsigned char)s->dp[i];
        char tmp[8];
        if (c == '"') out_put(o, "\\\"", 2);
        else if (c == '\\') out_put(o, "\\\\", 2);
        else if (c == '\n') out_put(o, "\\n", 2);
        else if (c == '\r') out_put(o, "\\r", 2);
        else if (c == '\t') out_put(o, "\\t", 2);
        else if (c < 0x20 || c == 0x7F) {
            snprintf(tmp, sizeof tmp, "\\x%02X", c);
            out_put(o, tmp, 4);
        } else out_put(o, (const char *)&c, 1);
    }
    out_put(o, "\"", 1);
}

/* Decimal formatting of an int64 into buf (>= 21 bytes, no terminator). Returns the length. */
size_t sp_fmt_int(char *buf, int64_t v) {
    static const char dig2[201] =
        "00010203040506070809101112131415161718192021222324252627282930313233343536373839"
        "40414243444546474849505152535455565758596061626364656667686970717273747576777879"
        "8081828384858687888990919293949596979899";
    uint64_t u = v < 0 ? (uint64_t)0 - (uint64_t)v : (uint64_t)v;
    size_t neg = v < 0 ? 1U : 0U, n = sp_udigits(u);
    char *e = buf + neg + n, *d = e;
    while (u >= 100) {
        size_t r = (size_t)(u % 100);
        u /= 100;
        d -= 2;
        d[0] = dig2[2 * r];
        d[1] = dig2[2 * r + 1];
    }
    if (u >= 10) {
        d -= 2;
        d[0] = dig2[2 * u];
        d[1] = dig2[2 * u + 1];
    } else {
        *--d = (char)('0' + (int)u);
    }
    if (neg) buf[0] = '-';
    return (size_t)(e - buf);
}

void fmt_value(VM *vm, SpValue v, int depth, int repr, Out *o) {
    char buf[96];
    switch (v.type) {
    case T_NIL: out_put(o, "nil", 3); break;
    case T_BOOL: v.as.b ? out_put(o, "true", 4) : out_put(o, "false", 5); break;
    case T_INT: { size_t n = sp_fmt_int(buf, v.as.i); out_put(o, buf, n); break; }
    case T_FLOAT: fmt_float(v.as.f, buf); out_put(o, buf, strlen(buf)); break;
    case T_STRING:
        if (repr) put_repr_string(o, AS_STR(v));
        else out_put(o, AS_STR(v)->dp, AS_STR(v)->len);
        break;
    case T_ARRAY: {
        SArray *a = AS_ARRAY(v);
        if (depth >= 8) { out_put(o, "[...]", 5); break; }
        out_put(o, "[", 1);
        for (int64_t i = 0; i < a->len; i++) {
            if (i) out_put(o, ", ", 2);
            fmt_value(vm, array_get(a, i), depth + 1, 1, o);
        }
        out_put(o, "]", 1);
        break;
    }
    case T_TABLE: {
        STable *t = AS_TABLE(v);
        if (depth >= 8) { out_put(o, "{...}", 5); break; }
        out_put(o, "{", 1);
        int64_t c = 0;
        SpValue k, val;
        int first = 1;
        while ((c = table_next(t, c, &k, &val)) >= 0) {
            if (!first) out_put(o, ", ", 2);
            first = 0;
            fmt_value(vm, k, depth + 1, 1, o);
            out_put(o, ": ", 2);
            fmt_value(vm, val, depth + 1, 1, o);
        }
        out_put(o, "}", 1);
        break;
    }
    case T_FUNCTION: {
        SFunc *f = AS_FUNC(v);
        const char *nm = f->nat ? f->nat->name : (f->proto && f->proto->name ? f->proto->name : NULL);
        int n = nm ? snprintf(buf, sizeof buf, "<function %s #%llu>", nm, (unsigned long long)f->h.id)
                   : snprintf(buf, sizeof buf, "<function #%llu>", (unsigned long long)f->h.id);
        out_put(o, buf, (size_t)n);
        break;
    }
    case T_ITERATOR: {
        int n = snprintf(buf, sizeof buf, "<iterator %s #%llu>", AS_ITER(v)->cls->kind, (unsigned long long)AS_ITER(v)->h.id);
        out_put(o, buf, (size_t)n);
        break;
    }
    case T_NATIVE: {
        int n = snprintf(buf, sizeof buf, "<native %s #%llu>", AS_NATIVE(v)->cls->name, (unsigned long long)AS_NATIVE(v)->h.id);
        out_put(o, buf, (size_t)n);
        break;
    }
    case T_COROUTINE: {
        int n = snprintf(buf, sizeof buf, "<coroutine #%llu>", (unsigned long long)AS_CO(v)->h.id);
        out_put(o, buf, (size_t)n);
        break;
    }
    case T_CLASS: {
        out_put(o, "<class ", 7);
        out_put(o, AS_CLASS(v)->name->dp, AS_CLASS(v)->name->len);
        out_put(o, ">", 1);
        break;
    }
    case T_INSTANCE: {
        SInstance *in = AS_INSTANCE(v);
        int n = snprintf(buf, sizeof buf, " #%llu>", (unsigned long long)in->h.id);
        out_put(o, "<", 1);
        out_put(o, in->cls->name->dp, in->cls->name->len);
        out_put(o, buf, (size_t)n);
        break;
    }
    case T_MODULE: {
        SModule *m = AS_MODULE(v);
        out_put(o, "<module ", 8);
        out_put(o, m->name->dp, m->name->len);
        out_put(o, ">", 1);
        break;
    }
    case T_ERROR: {
        SError *e = AS_ERROR(v);
        out_put(o, "<", 1);
        out_put(o, e->kind->dp, e->kind->len);
        out_put(o, ": ", 2);
        out_put(o, e->message->dp, e->message->len);
        out_put(o, ">", 1);
        break;
    }
    default: {
        int n = snprintf(buf, sizeof buf, "<%s #%llu>", type_name(v),
                         (unsigned long long)(v.as.o ? v.as.o->id : 0));
        out_put(o, buf, (size_t)n);
    }
    }
}

SString *vm_to_string(VM *vm, SpValue v) {
    if (v.type == T_STRING) return AS_STR(v);
    Out m = {0};
    fmt_value(vm, v, 0, 0, &m);
    SString *s = vm_alloc_string(vm, m.len);
    Out w = {0};
    w.dst = s->dp;
    w.cap = m.len;
    fmt_value(vm, v, 0, 0, &w);
    string_finish(s);
    return s;
}

/* ---------------------------------------------------------------- */
/* stdout buffer                                                     */
/* ---------------------------------------------------------------- */
void vm_out_flush(VM *vm) {
    if (vm->outlen) {
        if (vm->hwrite) (void)vm->hwrite(vm->hio_ud, 1, vm->outbuf, vm->outlen);
        else (void)fwrite(vm->outbuf, 1, vm->outlen, stdout);
        vm->outlen = 0;
    }
    if (!vm->hwrite) (void)fflush(stdout);
}

void vm_out_write(VM *vm, const char *s, size_t n) {
    while (n) {
        size_t room = vm->outcap - vm->outlen;
        if (room == 0) { vm_out_flush(vm); room = vm->outcap; }
        size_t k = n < room ? n : room;
        memcpy(vm->outbuf + vm->outlen, s, k);
        vm->outlen += k;
        s += k;
        n -= k;
    }
}
