/* Module _lua: what Lua code translated to Sprint needs from the runtime (metatables, Lua's coercions and error texts, its string
 * patterns, table functions, 32-bit operations) and the loader for modules compiled while the program runs.
 *
 * Lua tables are Sprint tables; STable.meta holds the metatable. Several values travel as a Sprint array (Lua values are never arrays).
 * Natives here may be called by compiled code, which repeats the call in the interpreter when it fails: whatever needs Sprint code to
 * run (a metamethod, a comparison function) refuses with `in_pure` set, before anything has been changed. */
#include "lib_int.h"
#include <fenv.h>
#include <math.h>

enum { MM_INDEX, MM_NEWINDEX, MM_CALL, MM_CONCAT, MM_UNM, MM_LT, MM_LE, MM_EQ, MM_TOSTRING, MM_LEN, MM_ADD, MM_SUB, MM_MUL, MM_DIV, MM_IDIV, MM_MOD, MM_POW, MM_METATABLE, MM_NAME, MM_N };
static const char *const mm_text[MM_N] = {"__index", "__newindex", "__call", "__concat", "__unm", "__lt", "__le", "__eq", "__tostring", "__len",
                                          "__add", "__sub", "__mul", "__div", "__idiv", "__mod", "__pow", "__metatable", "__name"};

static SpValue mm(const VM *vm, SpValue o, int which) {
    if (o.type != T_TABLE || !AS_TABLE(o)->meta || !vm->lua_names[which]) return v_nil();
    const STable *m = AS_TABLE(o)->meta;
    const int64_t e = table_find_sstr(m, vm->lua_names[which]);
    return e >= 0 ? m->ents[e].val : v_nil();
}
static int is_str(SpValue v) { return v.type == T_STRING; }
static int is_num(SpValue v) { return v.type == T_INT || v.type == T_FLOAT; }
static double dbl(SpValue v) { return v.type == T_INT ? (double)v.as.i : v.as.f; }
static const char *lname(SpValue v) {
    switch (v.type) {
    case T_NIL: case T_UNINIT: return "nil";
    case T_BOOL: return "boolean";
    case T_INT: case T_FLOAT: return "number";
    case T_STRING: return "string";
    case T_TABLE: case T_ARRAY: return "table";
    case T_FUNCTION: case T_CLASS: return "function";
    case T_COROUTINE: return "thread";
    default: return "userdata";
    }
}
/* the first of several values; what a call yields where one value is wanted */
static SpValue one(SpValue v) {
    if (v.type != T_ARRAY) return v;
    return AS_ARRAY(v)->len ? array_get(AS_ARRAY(v), 0) : v_nil();
}
static int call1(VM *vm, SpValue f, int n, const SpValue *a, SpValue *out) {
    if (vm->in_pure) return 1;
    SpValue r = v_nil();
    if (f.type == T_TABLE) {
        SpValue b[4];
        SpValue c = f;
        if (n > 3) return vm_set_error(vm, E_TYPE, "attempt to call a table value");
        if (lua_callee(vm, &c)) return 1;
        b[0] = f;
        for (int i = 0; i < n; i++) b[i + 1] = a[i];
        if (vm_call(vm, c, n + 1, b, &r)) return 1;
    } else if (vm_call(vm, f, n, a, &r)) return 1;
    if (out) *out = one(r);
    return 0;
}
static int truthy(SpValue v) { return !(v.type == T_NIL || (v.type == T_BOOL && !v.as.b)); }

/* ---- numbers and text ------------------------------------------------------------------------------------------------- */
static size_t num_text(SpValue v, char *buf) {
    if (v.type == T_INT) {
        if (v.as.i >= 100000000000000 || v.as.i <= -100000000000000) return (size_t)snprintf(buf, 40, "%.14g", (double)v.as.i);   /* as LuaJIT prints it */
        const size_t n = sp_fmt_int(buf, v.as.i);
        buf[n] = 0;
        return n;
    }
    fmt_float(v.as.f, buf);
    return strlen(buf);
}
static SpValue num_str(VM *vm, SpValue v) {
    SP_NOINIT char b[96];
    const size_t n = num_text(v, b);
    return vstr(vm, b, n);
}
/* the number a text spells, as Lua reads it (surrounding blanks allowed, 0x for hexadecimal); 0 = none */
static int text_num_long(const char *s, size_t n, SpValue *out);
/* an exponent of 2^20 or more, which LuaJIT takes for no number */
static int exp_huge(const char *s, size_t n) {
    size_t q = n;
    int64_t v = 0;
    while (q > 0 && (unsigned)(s[q - 1U] - '0') < 10U) q--;
    if (n - q < 7U) return 0;
    for (size_t i = q; i < n; i++) if (v < 1048576) v = v * 10 + (s[i] - '0');
    if (q > 0 && (s[q - 1U] == '+' || s[q - 1U] == '-')) q--;
    if (v < 1048576 || q == 0) return 0;
    if (s[q - 1U] == 'p' || s[q - 1U] == 'P') return 1;
    return (s[q - 1U] == 'e' || s[q - 1U] == 'E') && memchr(s, 'x', n) == NULL && memchr(s, 'X', n) == NULL;
}
static int text_num(const char *s, size_t n, SpValue *out) {
    SP_NOINIT char b[80];
    while (n && isspace((unsigned char)*s)) { s++; n--; }
    while (n && isspace((unsigned char)s[n - 1])) n--;
    if (n == 0) return 0;
    if (n >= sizeof b) return text_num_long(s, n, out);
    {   /* the usual texts: a few digits, a plain decimal */
        const size_t k = s[0] == '-';
        size_t q = k;
        int64_t v = 0;
        double d;
        if (n - k <= 18U) while (q < n && (unsigned)(s[q] - '0') < 10U) v = v * 10 + (s[q++] - '0');
        if (q == n && n > k) { *out = k && v == 0 ? v_float(-0.0) : v_int(k ? -v : v); return 1; }
        if (q < n && s[q] == '.' && n - k <= 16U && q > k) {   /* both numbers are exact, so their quotient is the right one */
            static const double p10[] = {1, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16};
            const size_t dot = q++;
            while (q < n && (unsigned)(s[q] - '0') < 10U) v = v * 10 + (s[q++] - '0');
            if (q == n) { d = (double)v / p10[n - dot - 1U]; *out = v_float(k ? -d : d); return 1; }
        }
        if (exp_huge(s, n)) return 0;
        if (sp_dec_num(s, n, &d)) { *out = v_float(d); return 1; }
    }
    memcpy(b, s, n);
    b[n] = 0;
    size_t i = b[0] == '-' || b[0] == '+';
    if (b[i] == '0' && (b[i + 1] == 'x' || b[i + 1] == 'X')) {
        const size_t h = i + 2;
        if (strspn(b + h, "0123456789abcdefABCDEF") == n - h && n - h >= 1 && n - h <= 15) {
            const int64_t v = strtoll(b + h, NULL, 16);
            *out = v_int(b[0] == '-' ? -v : v);
            return 1;
        }
    } else {
        const size_t d = strspn(b + i, "0123456789");
        if (d == n - i && d >= 1 && d <= 18) { *out = v_int(strtoll(b, NULL, 10)); return 1; }
        for (size_t k = i; k < n; k++) if (!strchr("0123456789.eE+-", b[k])) return 0;   /* no "inf", "nan" */
    }
    char *end;
    const double v = strtod(b, &end);
    if (end == b || *end) return 0;
    *out = v_float(v);
    return 1;
}
/* more digits than anyone writes: only a plain decimal number is taken */
static int text_num_long(const char *s, size_t n, SpValue *out) {
    if (exp_huge(s, n)) return 0;
    for (size_t k = 0; k < n; k++) if (s[k] == 0 || !strchr("0123456789.eE+-", s[k])) return 0;
    char *const b = malloc(n + 1), *end;
    if (!b) return 0;
    memcpy(b, s, n);
    b[n] = 0;
    const double v = strtod(b, &end);
    if (end != b + n) { free(b); return 0; }
    free(b);
    *out = v_float(v);
    return 1;
}
static int to_num(SpValue v, SpValue *out) {
    if (is_num(v)) { *out = v; return 1; }
    return is_str(v) && text_num(AS_STR(v)->dp, AS_STR(v)->len, out);
}
int lua_number(SpValue v, double *out) {
    SpValue n;
    if (!to_num(v, &n)) return 0;
    *out = n.type == T_INT ? (double)n.as.i : n.as.f;
    return 1;
}
/* a double as an integer when it is one that fits */
static int dbl_int(double d, int64_t *out) {
    if (!(d >= -9223372036854775808.0 && d < 9223372036854775808.0)) return 0;
    *out = (int64_t)d;
    return 1;
}
static SpValue none(void) { SpValue v = v_nil(); v.type = T_UNINIT; return v; }     /* an argument that was not given */
static int badarg(VM *vm, const char *fn, int i, const char *want, SpValue got) {
    return vm_set_error(vm, E_TYPE, "bad argument #%d to '%s' (%s expected, got %s)", i, fn, want, got.type == T_UNINIT ? "no value" : lname(got));
}
static int arg_int(VM *vm, const char *fn, int argc, const SpValue *argv, int i, int64_t *out) {
    SpValue v = v_nil();
    if (i >= argc || !to_num(argv[i], &v)) return badarg(vm, fn, i + 1, "number", i < argc ? argv[i] : none());
    if (v.type == T_INT) { *out = v.as.i; return 0; }
    if (!dbl_int(v.as.f, out)) *out = v.as.f > 0 ? INT64_MAX : INT64_MIN;
    return 0;
}
static int opt_int(VM *vm, const char *fn, int argc, const SpValue *argv, int i, int64_t dflt, int64_t *out) {
    if (i >= argc || argv[i].type == T_NIL) { *out = dflt; return 0; }
    return arg_int(vm, fn, argc, argv, i, out);
}
/* a string argument; numbers are spelled out */
static int arg_str(VM *vm, const char *fn, int argc, SpValue *argv, int i, SString **out) {
    if (i < argc && is_num(argv[i])) argv[i] = num_str(vm, argv[i]);
    if (i >= argc || !is_str(argv[i])) return badarg(vm, fn, i + 1, "string", i < argc ? argv[i] : none());
    *out = AS_STR(argv[i]);
    return 0;
}

/* ---- the VM's hooks (sp.h) -------------------------------------------------------------------------------------------- */
static int mm_op(int op) {
    return op == OP_EQ ? MM_EQ : op == OP_CALL ? MM_CALL : op == OP_NEG ? MM_UNM : op == OP_ADD ? MM_ADD : op == OP_SUB ? MM_SUB : op == OP_MUL ? MM_MUL : op == OP_DIV ? MM_DIV : op == OP_FLOOR_DIV ? MM_IDIV : op == OP_MOD ? MM_MOD : MM_POW;
}
const SString *lua_op_name(const VM *vm, int op) { return vm->lua_names[mm_op(op)]; }
/* the Lua function behind `a op b` when the VM can call it with a frame of its own (it gives one value), or NULL */
SFunc *lua_op_hook(const VM *vm, int op, SpValue a, SpValue b) {
    SpValue h = mm(vm, a, mm_op(op));
    if (h.type == T_NIL) h = mm(vm, b, mm_op(op));
    if (h.type != T_FUNCTION || AS_FUNC(h)->nat != NULL || AS_FUNC(h)->proto->lua < 2) return NULL;
    return AS_FUNC(h);
}
int lua_arith(VM *vm, int op, SpValue a, SpValue b, SpValue *out) {
    SpValue x, y;
    if (to_num(a, &x) && to_num(b, &y)) {
        const double p = dbl(x), q = dbl(y);
        double r;
        if (x.type == T_INT && y.type == T_INT && (is_str(a) || is_str(b))) {
            int64_t i;
            if (op == OP_ADD && !__builtin_add_overflow(x.as.i, y.as.i, &i)) { *out = v_int(i); return 0; }
            if (op == OP_SUB && !__builtin_sub_overflow(x.as.i, y.as.i, &i)) { *out = v_int(i); return 0; }
            if (op == OP_MUL && !__builtin_mul_overflow(x.as.i, y.as.i, &i)) { *out = v_int(i); return 0; }
        }
        switch (op) {
        case OP_ADD: r = p + q; break;
        case OP_SUB: r = p - q; break;
        case OP_MUL: r = p * q; break;
        case OP_DIV: r = p / q; break;
        case OP_FLOOR_DIV: r = floor(p / q); break;
        case OP_MOD: r = p - floor(p / q) * q; break;
        default: r = pow(p, q); break;
        }
        *out = v_float(r);
        return 0;
    }
    const int m = mm_op(op);
    SpValue h = mm(vm, a, m);
    if (h.type == T_NIL) h = mm(vm, b, m);
    if (h.type != T_NIL) {
        const SpValue av[2] = {a, b};
        return call1(vm, h, 2, av, out);
    }
    return vm_set_error(vm, E_TYPE, "attempt to perform arithmetic on a %s value", lname(to_num(a, &x) ? b : a));
}
int lua_neg(VM *vm, SpValue a, SpValue *out) {
    SpValue x;
    if (to_num(a, &x)) { *out = x.type == T_INT ? v_int(-x.as.i) : v_float(-x.as.f); return 0; }
    const SpValue h = mm(vm, a, MM_UNM);
    if (h.type != T_NIL) return call1(vm, h, 1, &a, out);
    return vm_set_error(vm, E_TYPE, "attempt to perform arithmetic on a %s value", lname(a));
}
/* op (OP_LT, OP_LE, OP_GT, OP_GE) for operands that are not both numbers or both strings: 0, 1; 2 = error pending */
int lua_order(VM *vm, int op, SpValue a, SpValue b) {
    SpValue x[2] = {a, b}, r = v_nil();
    if (op == OP_GT || op == OP_GE) { x[0] = b; x[1] = a; }
    SpValue h = mm(vm, x[0], op == OP_LT || op == OP_GT ? MM_LT : MM_LE);
    if (h.type == T_NIL) h = mm(vm, x[1], op == OP_LT || op == OP_GT ? MM_LT : MM_LE);
    if (h.type != T_NIL) return call1(vm, h, 2, x, &r) ? 2 : truthy(r);
    if (op == OP_LE || op == OP_GE) {       /* no __le: not (b < a) */
        const SpValue y[2] = {x[1], x[0]};
        h = mm(vm, y[0], MM_LT);
        if (h.type == T_NIL) h = mm(vm, y[1], MM_LT);
        if (h.type != T_NIL) return call1(vm, h, 2, y, &r) ? 2 : !truthy(r);
    }
    if (strcmp(lname(x[0]), lname(x[1])) == 0) (void)vm_set_error(vm, E_TYPE, "attempt to compare two %s values", lname(a));
    else (void)vm_set_error(vm, E_TYPE, "attempt to compare %s with %s", lname(x[0]), lname(x[1]));
    return 2;
}
static const char *key_text(SpValue k, char *b, size_t cap) {
    if (is_str(k)) (void)snprintf(b, cap, " (key '%.*s')", (int)(AS_STR(k)->len > 60 ? 60 : AS_STR(k)->len), AS_STR(k)->dp);
    else if (k.type == T_INT) (void)snprintf(b, cap, " (index %lld)", (long long)k.as.i);
    else b[0] = 0;
    return b;
}
/* the methods of a host object's class as a table, which is also what getmetatable gives (its __index is itself): Lua code may add to it */
static STable *native_methods(VM *vm, const NativeClass *c) {
    const SpValue key = v_int((int64_t)(uintptr_t)c);
    int64_t e;
    if (!vm->lua_native) vm->lua_native = vm_new_table(vm, 8);
    if ((e = table_find_int(vm->lua_native, key.as.i)) >= 0) return AS_TABLE(vm->lua_native->ents[e].val);
    STable *t = vm_new_table(vm, 0);
    const SpValue tv = v_obj(T_TABLE, t);
    if (table_set_raw(vm, vm->lua_native, key, tv)) return NULL;
    for (const NativeDesc *d = c->methods; d && d->name; d++) {
        const SpValue f = v_obj(T_FUNCTION, vm_new_native(vm, d));
        *vm->sp++ = f;
        table_set_str(vm, t, d->name, strlen(d->name), f);
        vm->sp--;
    }
    return table_set_raw(vm, t, v_obj(T_STRING, vm->lua_names[MM_INDEX]), tv) ? NULL : t;
}
/* where the method k of an object of the host is kept; NULL: not found there (or not looked up yet) */
const SpValue *lua_method_peek(VM *vm, SpValue o, const SString *k) {
    const STable *t = NULL;
    int64_t e;
    if (is_str(o)) t = vm->lua_str;
    else if (o.type == T_NATIVE && vm->lua_native) {
        const NativeClass *c = AS_NATIVE(o)->cls;
        if (vm->lua_ncls == c) t = vm->lua_ntab;
        else if ((e = table_find_int(vm->lua_native, (int64_t)(uintptr_t)c)) >= 0) { t = AS_TABLE(vm->lua_native->ents[e].val); vm->lua_ncls = c; vm->lua_ntab = t; }
    } else if (o.type == T_INSTANCE) {
        t = AS_INSTANCE(o)->cls->methods;
        e = table_find_sstr(t, vm->lua_names[MM_INDEX]);
        if (e >= 0 && t->ents[e].val.type == T_FUNCTION) return NULL;
    }
    if (!t || (e = table_find_sstr(t, k)) < 0 || t->ents[e].val.type == T_NIL) return NULL;
    return &t->ents[e].val;
}
/* o[k] for an o that is no table. -1 = leave it to Sprint's own rules */
int lua_index(VM *vm, SpValue o, SpValue k, SpValue *out) {
    SP_NOINIT char b[96];
    if (is_str(o)) {
        if (!vm->lua_str) return -1;
        return table_get(vm, vm->lua_str, k, out, NULL);
    }
    if (o.type == T_INSTANCE) {   /* obj:method() on an object of the host program: the method itself, which takes the object */
        const SClass *c = AS_INSTANCE(o)->cls;
        SpValue sv;
        const int64_t own = table_find_sstr(c->methods, vm->lua_names[MM_INDEX]);
        if (!is_str(k) || (own >= 0 && c->methods->ents[own].val.type == T_FUNCTION)) return -1;
        if (table_get_sstr(c->methods, AS_STR(k), out)) return 0;
        if (table_get_sstr(c->fields, AS_STR(k), &sv)) { *out = AS_INSTANCE(o)->slots[sv.as.i]; return 0; }
        *out = v_nil();
        return 0;
    }
    if (o.type == T_NATIVE) {
        const SpValue *m = is_str(k) ? lua_method_peek(vm, o, AS_STR(k)) : NULL;
        if (m) { *out = *m; return 0; }
        STable *t = native_methods(vm, AS_NATIVE(o)->cls);
        return t ? table_get(vm, t, k, out, NULL) : 1;
    }
    if (o.type == T_TABLE) { *out = v_nil(); return 0; }   /* t[nil] */
    if (o.type == T_NIL || o.type == T_BOOL || is_num(o) || o.type == T_FUNCTION)
        return vm_set_error(vm, E_TYPE, "attempt to index a %s value%s", lname(o), key_text(k, b, sizeof b));
    return -1;
}
int lua_setindex_error(VM *vm, SpValue o, SpValue k) {
    SP_NOINIT char b[96];
    if (o.type == T_TABLE) return vm_set_error(vm, E_TYPE, "table index is nil");
    return vm_set_error(vm, E_TYPE, "attempt to index a %s value%s", lname(o), key_text(k, b, sizeof b));
}
int lua_callee(VM *vm, SpValue *fv) {
    const SpValue h = mm(vm, *fv, MM_CALL);
    if (h.type == T_FUNCTION) { *fv = h; return 0; }
    return vm_set_error(vm, E_TYPE, "attempt to call a %s value", lname(*fv));
}
/* the Lua function behind the call of a table, or NULL */
SFunc *lua_call_hook(const VM *vm, SpValue o) {
    const SpValue h = mm(vm, o, MM_CALL);
    return h.type == T_FUNCTION && AS_FUNC(h)->nat == NULL ? AS_FUNC(h) : NULL;
}
/* t[k] = v where k is absent and t has a metatable. 0 = done, 1 = error (or it takes Sprint code), -1 = store it as usual */
const SFunc *lua_newindex_fn(VM *vm, SpValue *o, SpValue k) {
    SpValue t = *o;
    if (k.type != T_STRING && k.type != T_INT) return NULL;
    for (int depth = 0; depth < 8 && t.type == T_TABLE && AS_TABLE(t)->meta != NULL; depth++) {
        const SpValue h = mm(vm, t, MM_NEWINDEX);
        if (h.type == T_NIL || (k.type == T_STRING ? table_find_sstr(AS_TABLE(t), AS_STR(k)) : table_find_int(AS_TABLE(t), k.as.i)) >= 0) return NULL;
        if (h.type == T_FUNCTION) {
            const Proto *const p = AS_FUNC(h)->proto;
            if (p == NULL || p->nparams != 3 || p->nrequired != 3 || p->has_rest) return NULL;
            *o = t;
            return AS_FUNC(h);
        }
        t = h;
    }
    return NULL;
}
int lua_newindex(VM *vm, SpValue o, SpValue k, SpValue v) {
    for (int depth = 0; depth < 100; depth++) {
        if (o.type == T_TABLE) {
            STable *t = AS_TABLE(o);
            SpValue r;
            int found = 0;
            const SpValue h = mm(vm, o, MM_NEWINDEX);
            if (h.type == T_NIL) { if (depth == 0) return -1; return table_set_raw(vm, t, k, v); }
            if (table_get(vm, t, k, &r, &found)) return 1;
            if (found) return table_set_raw(vm, t, k, v);
            if (h.type == T_FUNCTION) {
                const SpValue av[3] = {o, k, v};
                return call1(vm, h, 3, av, NULL);
            }
            o = h;
        } else return lua_setindex_error(vm, o, k);
    }
    return vm_set_error(vm, E_RUNTIME, "loop in __newindex");
}

/* ---- tables ----------------------------------------------------------------------------------------------------------- */
/* miss(t, k): t[k] when the table itself has no such key */
/* framed: the answer 3 is understood (see l_eq); argv is then what the function is to be called with */
static int miss_in(VM *vm, SpValue *argv, SpValue *ret, int framed) {
    if (__builtin_expect(vm->late_err, 0)) { vm->late_err = 0; return 1; }   /* this very call ran in compiled code (jh_luacall) */
    SpValue o = argv[0];
    for (int depth = 0; depth < 100; depth++) {
        if (o.type != T_TABLE) {
            const int rc = lua_index(vm, o, argv[1], ret);
            if (rc >= 0) return rc;
            return vm_set_error(vm, E_TYPE, "attempt to index a %s value", lname(o));
        }
        if (!AS_TABLE(o)->meta) { *ret = v_nil(); return 0; }
        const SpValue h = mm(vm, o, MM_INDEX);
        if (h.type == T_NIL) { *ret = v_nil(); return 0; }
        if (h.type == T_FUNCTION) {
            const Proto *const hp = AS_FUNC(h)->proto;
            if (framed && hp != NULL && hp->lua >= 2U && hp->nparams == 2 && hp->nrequired == 2 && !hp->has_rest) { argv[0] = o; *ret = h; return 3; }
            const SpValue av[2] = {o, argv[1]};
            return call1(vm, h, 2, av, ret);
        }
        o = h;
        if (o.type == T_TABLE) {
            if (argv[1].type == T_NIL) { *ret = v_nil(); return 0; }
            int found = 0;
            if (table_get(vm, AS_TABLE(o), argv[1], ret, &found)) return 1;
            if (found) return 0;
        }
    }
    return vm_set_error(vm, E_RUNTIME, "loop in __index");
}
static int l_miss(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; return miss_in(vm, argv, ret, 1); }
/* #t: the last entry is nearly always the last element; otherwise search for a border */
static int64_t tlen_holes(STable *t) {
    while (t->nent > 0 && t->ents[t->nent - 1].key.type == T_NIL) t->nent--;
    if (t->nent == 0) return 0;
    const SpValue lk = t->ents[t->nent - 1].key;
    /* of the borders of a list with holes, the end: where entries were taken out (they still count in nent), and where the first ones went (a queue)
     * or never were, as long as more than half of the list is there -- which is when LuaJIT keeps it in the array part */
    if (lk.type == T_INT && lk.as.i > 0 && (lk.as.i <= t->nent || lk.as.i / 2 < t->count) && table_find_int(t, lk.as.i + 1) < 0 &&
        (lk.as.i <= t->nent || t->nent > t->count || t->run != 0U)) return lk.as.i;
    if (table_find_int(t, 1) < 0) return 0;
    int64_t lo = 1, hi = 2;
    while (table_find_int(t, hi) >= 0) { lo = hi; hi *= 2; }
    while (hi - lo > 1) { const int64_t m = lo + (hi - lo) / 2; if (table_find_int(t, m) >= 0) lo = m; else hi = m; }
    return lo;
}
static inline int64_t tlen(STable *t) {
    t = SP_INTS(t);
    return t->run == 2U ? t->nent : tlen_holes(t);   /* a list without holes: 1, 2, ... */
}
static int arg_tab(VM *vm, const char *fn, int argc, const SpValue *argv, int i, STable **out) {
    if (i >= argc || argv[i].type != T_TABLE) return badarg(vm, fn, i + 1, "table", i < argc ? argv[i] : none());
    *out = AS_TABLE(argv[i]);
    return 0;
}
static SpValue geti(const STable *t, int64_t i) {
    t = SP_INTS(t);
    const int64_t e = table_find_int(t, i);
    return e >= 0 ? t->ents[e].val : v_nil();
}
static int seti(VM *vm, STable *t, int64_t i, SpValue v) { return table_set_raw(vm, t, v_int(i), v); }
static int l_len(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (is_str(argv[0])) { *ret = v_int((int64_t)AS_STR(argv[0])->len); return 0; }
    if (argv[0].type != T_TABLE) return vm_set_error(vm, E_TYPE, "attempt to get length of a %s value", lname(argv[0]));
    *ret = v_int(tlen(AS_TABLE(argv[0])));
    return 0;
}
/* the entry of t[p] when t[p] .. t[n] lie in entries that follow each other (so their values can be moved without a search), or -1 */
static int64_t block(const STable *t, int64_t p, int64_t n) {   /* (t: SP_INTS of the table) */
    const int64_t e = p <= n ? table_find_int(t, p) : -1;
    if (e < 0 || n - p >= t->nent - e) return -1;
    if (!table_run(t) && t->run == 0U) for (int64_t i = p + 1; i <= n; i++) { const TEntry *q = &t->ents[e + (i - p)]; if (q->key.type != T_INT || q->key.as.i != i) return -1; }
    return e;
}
static int l_insert(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)ret;
    STable *t;
    if (arg_tab(vm, "insert", argc, argv, 0, &t)) return 1;
    t = SP_INTS(t);
    const int64_t n = tlen(t);
    if (argc == 2 && n == t->nent && n < t->cap && n > 0 && t->run == 2U && argv[1].type != T_NIL) {   /* one more place in a list that has room */
        gc_wb(vm, &t->h, argv[1]);
        t->ents[n].key = v_int(n + 1);
        t->ents[n].val = argv[1];
        t->nent++; t->count++; t->version++;
        return 0;
    }
    if (argc == 2) return argv[1].type == T_NIL ? 0 : seti(vm, t, n + 1, argv[1]);
    if (argc != 3) return vm_set_error(vm, E_TYPE, "wrong number of arguments to 'insert'");
    int64_t p;
    if (arg_int(vm, "insert", argc, argv, 1, &p)) return 1;
    if (p > n + 1 || p < -1000) return seti(vm, t, p, argv[2]);
    if (p >= 1 && p < n) {   /* the last element makes the room; then values move, which are in the table already (nothing for the collector to note) */
        if (seti(vm, t, n + 1, geti(t, n))) return 1;
        t = SP_INTS(t);
        const int64_t e = block(t, p, n);
        if (e >= 0) for (int64_t i = n - p; i > 0; i--) t->ents[e + i].val = t->ents[e + i - 1].val;
        else for (int64_t i = n - 1; i >= p; i--) if (seti(vm, t, i + 1, geti(t, i))) return 1;
        return seti(vm, t, p, argv[2]);
    }
    for (int64_t i = n; i >= p; i--) if (seti(vm, t, i + 1, geti(t, i))) return 1;
    return seti(vm, t, p, argv[2]);
}
static int l_remove(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    STable *t;
    if (arg_tab(vm, "remove", argc, argv, 0, &t)) return 1;
    t = SP_INTS(t);
    const int64_t n = tlen(t);
    int64_t p;
    if (argc == 1 && n > 0 && n == t->nent && t->run == 2U) {   /* the last one of a list */
        TEntry *const e = &t->ents[n - 1];
        *ret = e->val;
        e->key = e->val = v_nil();
        if (--t->nent == 0) t->run = 0U;
        t->count--; t->version++;
        return 0;
    }
    if (opt_int(vm, "remove", argc, argv, 1, n, &p)) return 1;
    if (p < 1 || p > n) return 0;   /* not a position of the list: nothing happens (as in Lua 5.1 and LuaJIT) */
    *ret = geti(t, p);
    const int64_t e = block(t, p, n);
    if (e >= 0) for (int64_t i = 0; i < n - p; i++) t->ents[e + i].val = t->ents[e + i + 1].val;
    else for (int64_t i = p; i < n; i++) if (seti(vm, t, i, geti(t, i + 1))) return 1;
    return seti(vm, t, n, v_nil());
}
/* The n results of a function: a list, or in VM.mv when the caller asked for that (ask: what mv_asked gave, which each function of lua_many calls first) */
static int mv_asked(VM *vm) { const int a = vm->mv_ask; vm->mv_ask = 0; return a; }
static SpValue give(VM *vm, const SpValue *v, int64_t n, int ask) {
    if (!ask || n > 4) return v_obj(T_ARRAY, array_from(vm, v, n));
    for (int64_t i = 0; i < 4; i++) vm->mv[i] = i < n ? v[i] : v_nil();
    return (SpValue){.type = T_UNINIT, .as.i = n};
}
static int l_unpack(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const int ask = mv_asked(vm);
    STable *t;
    int64_t i, j;
    if (arg_tab(vm, "unpack", argc, argv, 0, &t) || opt_int(vm, "unpack", argc, argv, 1, 1, &i)) return 1;
    if (opt_int(vm, "unpack", argc, argv, 2, argc > 2 && argv[2].type != T_NIL ? 0 : tlen(t), &j)) return 1;
    if (j >= i && (uint64_t)j - (uint64_t)i >= 100000U) return vm_set_error(vm, E_VALUE, "too many results to unpack");
    t = SP_INTS(t);
    if (j >= i && j - i < 16) {
        SP_NOINIT SpValue b[16];
        const int64_t n = j - i + 1, at = t->run != 0U && t->run != SP_RUN_FAR ? i + 1 - (int64_t)t->run : -1;
        if (at >= 0 && at + n <= t->nent) for (int64_t k = 0; k < n; k++) b[k] = t->ents[at + k].val;
        else for (int64_t k = 0; k < n; k++) b[k] = geti(t, i + k);
        *ret = give(vm, b, n, ask);
        return 0;
    }
    SArray *a = vm_new_array(vm, j >= i ? j - i + 1 : 0);
    for (int64_t k = i; k <= j; k++) if (array_push(vm, a, geti(t, k))) return 1;
    *ret = v_obj(T_ARRAY, a);
    return 0;
}
/* ext(t, first, vals): the values become t[first], t[first + 1], ...; t */
static int l_ext(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    STable *t;
    int64_t i;
    if (arg_tab(vm, "ext", argc, argv, 0, &t) || arg_int(vm, "ext", argc, argv, 1, &i)) return 1;
    *ret = argv[0];
    if (argv[2].type != T_ARRAY) return argv[2].type == T_NIL ? 0 : seti(vm, t, i, argv[2]);
    const SArray *a = AS_ARRAY(argv[2]);
    if (table_fill_list(vm, t, i, a)) return 0;
    for (int64_t k = 0; k < a->len; k++) { const SpValue v = array_get(a, k); if (v.type != T_NIL && seti(vm, t, i + k, v)) return 1; }
    return 0;
}
/* join(a, b, ...): the entries of the later tables are added to the first (a long table constructor in pieces) */
static int l_join(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    STable *t;
    if (arg_tab(vm, "join", argc, argv, 0, &t)) return 1;
    for (int i = 1; i < argc; i++) {
        STable *u;
        SpValue k, v;
        int64_t c = 0;
        if (arg_tab(vm, "join", argc, argv, i, &u)) return 1;
        while ((c = table_next(u, c, &k, &v)) >= 0) if (table_set_raw(vm, t, k, v)) return 1;
    }
    *ret = argv[0];
    return 0;
}
/* arr(t): t[1..#t] as a Sprint array; an array stays as it is */
static int l_arr(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    if (argv[0].type != T_TABLE) { *ret = argv[0]; return 0; }
    return l_unpack(vm, argc > 1 ? 1 : argc, argv, ret);
}
static int l_mv(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    (void)vm;
    *ret = argv[0];   /* one value stays what it is: Lua code spreads it as the last argument */
    return 0;
}
static int l_vals(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    *ret = argv[0].type == T_ARRAY ? argv[0] : v_obj(T_ARRAY, array_from(vm, argv, 1));
    return 0;
}
static int l_one(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)vm; (void)argc; *ret = one(argv[0]); return 0; }
/* nth(v, i): the i-th (from 0) of the values a call gave */
/* L.ok(r): what pcall gives for a function that returned r: true and its value or values */
static int l_ok(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const int ask = mv_asked(vm);
    SpValue b[16];
    (void)argc;
    b[0] = v_bool(1);
    if (argv[0].type != T_ARRAY) { b[1] = argv[0]; *ret = give(vm, b, 2, ask); return 0; }
    SArray *const a = AS_ARRAY(argv[0]);
    const int64_t n = a->len < 15 ? a->len : 15;
    for (int64_t i = 0; i < n; i++) b[i + 1] = array_get(a, i);
    if (n < 4) { *ret = give(vm, b, n + 1, ask); return 0; }
    SArray *const to = array_from(vm, b, n + 1);
    *ret = v_obj(T_ARRAY, to);
    for (int64_t i = n; i < a->len; i++) array_push(vm, to, array_get(a, i));
    return 0;
}
static int l_nth(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)vm; (void)argc;
    const int64_t i = argv[1].type == T_INT ? argv[1].as.i : 0;
    if (argv[0].type != T_ARRAY) *ret = i == 0 ? argv[0] : v_nil();
    else *ret = i >= 0 && i < AS_ARRAY(argv[0])->len ? array_get(AS_ARRAY(argv[0]), i) : v_nil();
    return 0;
}
int lua_mv_module(VM *vm, SpValue m) {
    SpValue f;
    if (m.type != T_MODULE) return 0;
    if (AS_MODULE(m) == vm->mv_mod) return 1;
    if (!table_get_str(AS_MODULE(m)->exports, "nth", 3, &f) || f.type != T_FUNCTION || AS_FUNC(f)->nat == NULL || AS_FUNC(f)->nat->fn != l_nth) return 0;
    vm->mv_mod = AS_MODULE(m);
    return 1;
}
static int l_select(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const SArray *a = AS_ARRAY(argv[1]);
    if (argv[1].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "select needs an array");
    if (is_str(argv[0]) && AS_STR(argv[0])->len == 1 && AS_STR(argv[0])->dp[0] == '#') { *ret = v_int(a->len); return 0; }
    int64_t n;
    if (arg_int(vm, "select", argc, argv, 0, &n)) return 1;
    if (n < 0) n += a->len + 1;
    if (n < 1) return vm_set_error(vm, E_VALUE, "bad argument #1 to 'select' (index out of range)");
    *ret = v_obj(T_ARRAY, array_slice(vm, a, n - 1 > a->len ? a->len : n - 1, a->len));
    return 0;
}
/* pick(v, n): (select(n, ...)), one value and no new array */
static int l_pick(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    int64_t n;
    if (argv[0].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "pick needs an array");
    const int64_t len = AS_ARRAY(argv[0])->len;
    if (argv[1].type == T_INT) n = argv[1].as.i;
    else {
        SpValue a[2] = {argv[1], argv[0]};
        if (is_str(argv[1]) && AS_STR(argv[1])->len == 1 && AS_STR(argv[1])->dp[0] == '#') { *ret = v_int(len); return 0; }
        if (arg_int(vm, "select", argc, a, 0, &n)) return 1;
    }
    if (n < 0) n += len + 1;
    if (n < 1) return vm_set_error(vm, E_VALUE, "bad argument #1 to 'select' (index out of range)");
    *ret = n <= len ? array_get(AS_ARRAY(argv[0]), n - 1) : v_nil();
    return 0;
}
static int l_concat(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    STable *t;
    SString *sep = NULL;
    int64_t i, j;
    size_t total = 0;
    SP_NOINIT char b[96];
    if (arg_tab(vm, "concat", argc, argv, 0, &t)) return 1;
    if (argc > 1 && argv[1].type != T_NIL && arg_str(vm, "concat", argc, argv, 1, &sep)) return 1;
    if (opt_int(vm, "concat", argc, argv, 2, 1, &i)) return 1;
    if (opt_int(vm, "concat", argc, argv, 3, argc > 3 && argv[3].type != T_NIL ? 0 : tlen(t), &j)) return 1;
    for (int64_t k = i; k <= j; k++) {
        const SpValue v = geti(t, k);
        if (is_str(v)) total += AS_STR(v)->len;
        else if (is_num(v)) total += num_text(v, b);
        else return vm_set_error(vm, E_TYPE, "invalid value (%s) at index %lld in table for 'concat'", lname(v), (long long)k);
        if (sep && k < j) total += sep->len;
    }
    if (total > vm->lim.max_string_bytes) return vm_set_error(vm, E_VALUE, "resulting string too large");
    SString *s = vm_alloc_string(vm, total);
    char *p = s->dp;
    for (int64_t k = i; k <= j; k++) {
        const SpValue v = geti(t, k);
        if (is_str(v)) { memcpy(p, AS_STR(v)->dp, AS_STR(v)->len); p += AS_STR(v)->len; }
        else { const size_t n = num_text(v, b); memcpy(p, b, n); p += n; }
        if (sep && k < j) { memcpy(p, sep->dp, sep->len); p += sep->len; }
    }
    string_finish(s);
    *ret = v_obj(T_STRING, s);
    return 0;
}
/* a < b as Lua orders them; -1 = error */
static int less(VM *vm, SpValue a, SpValue b) {
    if (a.type == T_INT && b.type == T_INT) return a.as.i < b.as.i;
    if (is_num(a) && is_num(b)) return dbl(a) < dbl(b);
    if (is_str(a) && is_str(b)) {
        const SString *x = AS_STR(a), *y = AS_STR(b);
        const int c = memcmp(x->dp, y->dp, x->len < y->len ? x->len : y->len);
        return c != 0 ? c < 0 : x->len < y->len;
    }
    const int c = lua_order(vm, OP_LT, a, b);
    return c == 2 ? -1 : c;
}
/* The comparison functions games write for sort: `return a < b`, `return a.k < b.k`, `return a[2] > b[2]`. Such a function is read from its
 * code, and then two values are compared here without a call. Only where the call would do exactly that: both values are there without a
 * metamethod and are two integers, two floats or two strings. Any other pair is given to the function. */
typedef struct { int kind; const SString *name; int64_t idx; int greater; } SortBy;   /* kind 0: not of this form; 1: the value; 2: a field; 3: an index */

static uint32_t sort_operand(const Proto *p, const uint8_t *c, uint32_t pc, int param, SortBy *s) {   /* the place behind it, 0: another form */
    if (pc + 3U > p->code_len || c[pc] != OP_LOAD_LOCAL || c[pc + 1] != param || c[pc + 2] != 0) return 0;
    pc += 3U;
    if (pc + 3U > p->code_len) return 0;
    SortBy got = { 1, NULL, 0, 0 };
    if (c[pc] == OP_CONST || c[pc] == OP_SMALLINT) {
        const int v = c[pc + 1] | (c[pc + 2] << 8);
        if (c[pc] == OP_SMALLINT) { got.kind = 3; got.idx = (int16_t)v; }
        else {
            if (v >= p->nconsts || !is_str(p->consts[v])) return 0;
            got.kind = 2; got.name = AS_STR(p->consts[v]);
        }
        pc += 3U;
        if (pc + 1U > p->code_len || c[pc] != OP_GET_INDEX) return 0;
        pc += 1U;
        /* `t[k]`, and when that is nil a call of __index: a value that is there never takes that way */
        if (pc + 8U <= p->code_len && c[pc] == OP_DUP && c[pc + 1] == OP_NIL && c[pc + 2] == OP_NE && c[pc + 3] == OP_JUMP_IF_TRUE) {
            uint32_t off;
            memcpy(&off, c + pc + 4, 4);
            if (off > p->code_len) return 0;
            pc += 8U + off;
        }
    }
    if (param == 0) *s = got;
    else if (got.kind != s->kind || got.idx != s->idx || (got.kind == 2 && got.name != s->name && !(got.name->len == s->name->len && memcmp(got.name->dp, s->name->dp, got.name->len) == 0))) return 0;
    return pc;
}

static SortBy sort_by(SpValue cmp) {
    SortBy s = { 0, NULL, 0, 0 };
    const Proto *p = cmp.type == T_FUNCTION ? AS_FUNC(cmp)->proto : NULL;
    if (!p || p->nparams != 2 || p->has_rest || p->ndefaults != 0) return s;
    const uint8_t *c = p->ocode ? p->ocode : p->code;
    uint32_t pc = sort_operand(p, c, 0, 0, &s);
    if (pc) pc = sort_operand(p, c, pc, 1, &s);
    if (!pc || pc + 2U > p->code_len || (c[pc] != OP_LT && c[pc] != OP_GT) || c[pc + 1] != OP_RETURN) { s.kind = 0; return s; }
    s.greater = c[pc] == OP_GT;
    return s;
}

static int sort_value(const SortBy *s, SpValue v, SpValue *out) {   /* 0: not there without a metamethod */
    if (s->kind == 1) { *out = v; return 1; }
    if (v.type != T_TABLE) return 0;
    const STable *t = AS_TABLE(v);
    int64_t at;
    if (s->kind == 2) at = table_find_name(t, s->name);
    else { t = SP_INTS(t); at = table_find_int(t, s->idx); }
    if (at < 0) return 0;
    *out = t->ents[at].val;
    return out->type != T_NIL;
}

static int l_sort(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)ret;
    STable *t;
    if (arg_tab(vm, "sort", argc, argv, 0, &t)) return 1;
    t = SP_INTS(t);
    const SpValue cmp = argc > 1 ? argv[1] : v_nil();
    if (cmp.type != T_NIL && cmp.type != T_FUNCTION) return badarg(vm, "sort", 2, "function", cmp);
    if (vm->in_pure && cmp.type != T_NIL) return 1;
    const int64_t n = tlen(t);
    if (n < 2) return 0;
    /* a merge sort: it needs no consistent order function to stay within its bounds */
    SpValue *a = malloc(sizeof *a * (size_t)n * 2U);
    if (!a) return vm_set_error(vm, E_MEMORY, "out of memory");
    SpValue *b = a + n;
    int64_t *at = malloc(sizeof *at * (size_t)n);
    if (!at) { free(a); return vm_set_error(vm, E_MEMORY, "out of memory"); }
    for (int64_t i = 0; i < n; i++) { at[i] = table_find_int(t, i + 1); a[i] = at[i] >= 0 ? t->ents[at[i]].val : v_nil(); }
    if (cmp.type != T_NIL) {   /* the comparison function may change t: keep the values alive on the operand stack */
        SArray *keep = array_from(vm, a, n);
        if (array_push(vm, keep, argv[0])) { free(a); free(at); return 1; }
        argv[0] = v_obj(T_ARRAY, keep);
    }
    const uint64_t ver = t->version;
    VmCallPrep cp;
    vm_call_prep(vm, cmp, 2, &cp);
    const SortBy by = sort_by(cmp);
    int failed = 0;
    for (int64_t w = 1; w < n && !failed; w *= 2) {
        for (int64_t l = 0; l < n && !failed; l += 2 * w) {
            const int64_t m = l + w < n ? l + w : n, r = l + 2 * w < n ? l + 2 * w : n;
            int64_t i = l, j = m, k = l;
            while (i < m && j < r) {
                int lt;   /* the right one goes first only if it is smaller: equal elements keep their order */
                SpValue x, y;
                if (cmp.type == T_NIL) lt = less(vm, a[j], a[i]);
                else if (by.kind != 0 && sort_value(&by, a[j], &x) && sort_value(&by, a[i], &y) && x.type == y.type && (x.type == T_INT || x.type == T_FLOAT || is_str(x)))
                    lt = by.greater ? less(vm, y, x) : less(vm, x, y);
                else {
                    const SpValue av[2] = {a[j], a[i]};
                    SpValue res = v_nil();
                    lt = vm_call_prepped(vm, &cp, 2, av, &res) ? -1 : truthy(one(res));
                }
                if (lt < 0) { failed = 1; break; }
                if (lt) b[k++] = a[j++];
                else b[k++] = a[i++];
            }
            while (i < m) b[k++] = a[i++];
            while (j < r) b[k++] = a[j++];
        }
        SpValue *x = a; a = b; b = x;
    }
    if (!failed) for (int64_t i = 0; i < n && !failed; i++) {
        if (t->version == ver && at[i] >= 0) { gc_wb(vm, &t->h, a[i]); t->ents[at[i]].val = a[i]; }
        else failed = seti(vm, t, i + 1, a[i]);
    }
    free(a < b ? a : b);
    free(at);
    return failed;
}
static int is_int_key(SpValue k) { int64_t i; return k.type == T_INT || (k.type == T_FLOAT && dbl_int(k.as.f, &i)); }
/* next(t[, k]) -> [key, value] or nil. The place of the last answer is kept: the key may have been removed meanwhile */
/* next(t, k): the key and the value behind k in kv, two nils at the end; not 0: an error */
int lua_next_kv(VM *vm, int argc, SpValue *argv, SpValue *kv) {
    STable *t;
    int64_t c = 0;
    if (arg_tab(vm, "next", argc, argv, 0, &t)) return 1;
    t->h.xt = 1U;
    if (t->list != NULL) t->list->h.xt = 1U;
    if (argc > 1 && argv[1].type != T_NIL) {
        {   /* nearly always: the key the last next() of this table gave, and an entry behind it */
            const int in_names = vm->lua_nc >= SP_NEXT_NAMES;
            const STable *const u = t->list != NULL && !in_names ? t->list : t;
            const int64_t at = in_names ? vm->lua_nc - SP_NEXT_NAMES : vm->lua_nc;
            if (at > 0 && at < u->nent && u->ents[at].key.type != T_NIL && u->ents[at - 1].key.type == argv[1].type && u->ents[at - 1].key.as.i == argv[1].as.i && argv[1].type != T_FLOAT &&
                (t->list != NULL || !in_names)) {
                vm->lua_nk = kv[0] = u->ents[at].key;
                kv[1] = u->ents[at].val;
                vm->lua_nc++;
                return 0;
            }
        }
        if (t->list != NULL) {   /* the same with positions of table_next: the list's, then the names' */
            const int64_t in_list = vm->lua_nc < SP_NEXT_NAMES;
            const STable *const u = in_list ? t->list : t;
            const int64_t at = in_list ? vm->lua_nc : vm->lua_nc - SP_NEXT_NAMES, base = in_list ? 0 : SP_NEXT_NAMES;
            const int64_t q = at > 0 && at <= u->nent ? at - 1 : -1;
            if (q >= 0 && sp_same(u->ents[q].key, argv[1])) c = q + 1 + base;
            else if ((c = table_find_any(vm, t, argv[1]) + 1) == 0) {
                if (!sp_same(vm->lua_nk, argv[1])) return vm_set_error(vm, E_KEY, "invalid key to 'next'");
                if (q >= 0 && u->ents[q].key.type != T_NIL) return vm_set_error(vm, E_KEY, "invalid key to 'next'");
                if (q < 0 && !(at > u->nent)) return vm_set_error(vm, E_KEY, "invalid key to 'next'");
                c = q >= 0 ? q + 1 + base : in_list ? SP_NEXT_NAMES : SP_NEXT_NAMES + t->nent;
            } else if (!is_int_key(argv[1])) c += SP_NEXT_NAMES;
            goto from;
        }
        const int64_t e = vm->lua_nc > 0 && vm->lua_nc <= t->nent ? vm->lua_nc - 1 : -1;
        if (e >= 0 && sp_same(t->ents[e].key, argv[1])) c = e + 1;
        else if ((c = table_find_any(vm, t, argv[1]) + 1) == 0) {
            if (!sp_same(vm->lua_nk, argv[1])) return vm_set_error(vm, E_KEY, "invalid key to 'next'");
            if (e < 0 || t->ents[e].key.type != T_NIL) {
                if (vm->lua_nc > t->nent) { kv[0] = kv[1] = v_nil(); return 0; }
                return vm_set_error(vm, E_KEY, "invalid key to 'next'");
            }
            c = e + 1;
        }
    }
from:
    c = table_next(t, c, &kv[0], &kv[1]);
    if (c < 0) { kv[0] = kv[1] = v_nil(); return 0; }
    vm->lua_nc = c;
    vm->lua_nk = kv[0];
    return 0;
}
static int l_next(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const int ask = mv_asked(vm);
    SpValue kv[2];
    if (lua_next_kv(vm, argc, argv, kv)) return 1;
    *ret = kv[0].type == T_NIL ? v_nil() : give(vm, kv, 2, ask);
    return 0;
}
static int it_pairs(VM *vm, SIterator *it, SpValue out[2]) {
    (void)vm;
    const int64_t c = table_next(AS_TABLE(it->held), it->a, &out[0], &out[1]);
    if (c < 0) return 1;
    it->a = c;
    return 0;
}
static int it_ipairs(VM *vm, SIterator *it, SpValue out[2]) {
    (void)vm;
    const STable *t = SP_INTS(AS_TABLE(it->held));
    const int64_t i = ++it->a;
    int64_t e = it->b;   /* the elements usually follow each other */
    if (!(e < t->nent && t->ents[e].key.type == T_INT && t->ents[e].key.as.i == i)) e = table_find_int(t, i);
    if (e < 0) return 1;
    it->b = e + 1;
    out[0] = v_int(i);
    out[1] = t->ents[e].val;
    return 0;
}
static const IterClass pairs_class = {"pairs", 2, it_pairs}, ipairs_class = {"ipairs", 2, it_ipairs};
int64_t lua_for_state(const SIterator *it) {
    if (it->a != 0 || it->done || it->held.type != T_TABLE) return 0;
    return it->cls == &pairs_class ? (AS_TABLE(it->held)->list != NULL ? LUA_FOR_PAIRS_LIST : LUA_FOR_PAIRS) : it->cls == &ipairs_class ? LUA_FOR_IPAIRS : 0;
}
SpValue lua_for_table(const SIterator *it, int64_t state) { return state == LUA_FOR_IPAIRS ? v_obj(T_TABLE, SP_INTS(AS_TABLE(it->held))) : it->held; }
int lua_ipairs_at(const STable *t, int64_t cur, SpValue *k, SpValue *v) {
    t = SP_INTS(t);
    int64_t e = cur;   /* the elements usually are the first entries, in order */
    if (!(e < t->nent && t->ents[e].key.type == T_INT && t->ents[e].key.as.i == cur + 1)) e = table_find_int(t, cur + 1);
    if (e < 0) return 0;
    *k = v_int(cur + 1);
    *v = t->ents[e].val;
    return 1;
}
static int l_pairs(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    STable *t;
    if (arg_tab(vm, "for iterator", argc, argv, 0, &t)) return 1;
    t->h.xt = 1U;   /* positions in it are held from here on (table.c t_drop_first) */
    if (t->list != NULL) t->list->h.xt = 1U;
    *ret = v_obj(T_ITERATOR, vm_new_iterator(vm, &pairs_class, argv[0], 0, 0, 0));
    return 0;
}
static int l_ipairs(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    STable *t;
    if (arg_tab(vm, "ipairs", argc, argv, 0, &t)) return 1;
    *ret = v_obj(T_ITERATOR, vm_new_iterator(vm, &ipairs_class, argv[0], 0, 0, 0));
    return 0;
}
/* the function ipairs() gives: inext(t, i) -> [i + 1, t[i + 1]] or nil */
static int l_inext(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const int ask = mv_asked(vm);
    STable *t;
    if (arg_tab(vm, "ipairs", argc, argv, 0, &t)) return 1;
    int64_t i;
    if (argv[1].type == T_INT) i = argv[1].as.i;
    else if (argv[1].type == T_FLOAT && !(argv[1].as.f > floor(argv[1].as.f)) && fabs(argv[1].as.f) < 9007199254740992.0) i = (int64_t)argv[1].as.f;
    else return vm_set_error(vm, E_TYPE, "bad argument #2 to 'ipairs' (number expected)");
    i = (int64_t)((uint64_t)i + 1U);
    t = SP_INTS(t);
    const int64_t e = table_find_int(t, i);
    if (e < 0) return 0;
    const SpValue kv[2] = {v_int(i), t->ents[e].val};
    *ret = give(vm, kv, 2, ask);
    return 0;
}
/* f, s, c of a `for` as an iterator when they are what pairs(s) or ipairs(s) gives, else nil */
static int l_known(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_FUNCTION || argv[1].type != T_TABLE || AS_FUNC(argv[0])->nat == NULL) return 0;
    const NativeFn fn = AS_FUNC(argv[0])->nat->fn;
    if (fn == l_next && argv[2].type == T_NIL) return l_pairs(vm, 1, argv + 1, ret);
    if (fn == l_inext && argv[2].type == T_INT && argv[2].as.i == 0) return l_ipairs(vm, 1, argv + 1, ret);
    return 0;
}
int lua_for_native(const NativeDesc *nd) { return nd->fn == l_pairs ? 1 : nd->fn == l_ipairs ? 2 : 0; }
static int l_rawget(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    STable *t;
    if (arg_tab(vm, "rawget", argc, argv, 0, &t)) return 1;
    if (argv[1].type == T_NIL) return 0;
    return table_get(vm, t, argv[1], ret, NULL);
}
static int l_rawset(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    STable *t;
    if (arg_tab(vm, "rawset", argc, argv, 0, &t)) return 1;
    *ret = argv[0];
    if (argv[1].type == T_NIL) return lua_setindex_error(vm, argv[0], argv[1]);
    return table_set_raw(vm, t, argv[1], argv[2]);
}
static int l_rawequal(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)vm; (void)argc; *ret = v_bool(value_eq(argv[0], argv[1])); return 0; }
static int l_eq(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (value_eq(argv[0], argv[1])) { *ret = v_bool(1); return 0; }
    *ret = v_bool(0);
    if (argv[0].type != T_TABLE || argv[1].type != T_TABLE || !AS_TABLE(argv[0])->meta || !AS_TABLE(argv[1])->meta) return 0;
    const SpValue h = mm(vm, argv[0], MM_EQ), g = mm(vm, argv[1], MM_EQ);
    if (h.type == T_NIL || !value_eq(h, g)) return 0;
    if (h.type == T_FUNCTION && AS_FUNC(h)->proto != NULL && AS_FUNC(h)->proto->lua == 3) { *ret = h; return 3; }   /* the caller makes the call f(a, b): a frame of the interpreter's loop, which traces see */
    SpValue r = v_nil();
    if (call1(vm, h, 2, argv, &r)) return 1;
    *ret = v_bool(truthy(r));
    return 0;
}
static int l_setmeta(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    STable *t;
    if (arg_tab(vm, "setmetatable", argc, argv, 0, &t)) return 1;
    if (argv[1].type != T_NIL && argv[1].type != T_TABLE) return badarg(vm, "setmetatable", 2, "nil or table", argv[1]);
    if (mm(vm, argv[0], MM_METATABLE).type != T_NIL) return vm_set_error(vm, E_RUNTIME, "cannot change a protected metatable");
    if (argv[1].type == T_TABLE) gc_wb(vm, &t->h, argv[1]);
    t->meta = argv[1].type == T_TABLE ? AS_TABLE(argv[1]) : NULL;
    *ret = argv[0];
    return 0;
}
static int l_getmeta(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (is_str(argv[0]) && vm->lua_str) {
        STable *m = vm_new_table(vm, 1);
        *ret = v_obj(T_TABLE, m);
        return table_set(vm, m, v_obj(T_STRING, vm->lua_names[MM_INDEX]), v_obj(T_TABLE, vm->lua_str));
    }
    if (argv[0].type == T_NATIVE) {
        STable *m = native_methods(vm, AS_NATIVE(argv[0])->cls);
        if (m) *ret = v_obj(T_TABLE, m);
        return !m;
    }
    if (argv[0].type == T_INSTANCE) {      /* an object of the host program: its class's methods, which Lua code may replace */
        STable *m = AS_INSTANCE(argv[0])->cls->methods;
        const SpValue k = v_obj(T_STRING, vm->lua_names[MM_INDEX]);
        *ret = v_obj(T_TABLE, m);
        return table_find_sstr(m, AS_STR(k)) >= 0 ? 0 : table_set_raw(vm, m, k, *ret);
    }
    if (argv[0].type != T_TABLE || !AS_TABLE(argv[0])->meta) return 0;
    const SpValue p = mm(vm, argv[0], MM_METATABLE);
    *ret = p.type != T_NIL ? p : v_obj(T_TABLE, AS_TABLE(argv[0])->meta);
    return 0;
}

/* ---- basic functions -------------------------------------------------------------------------------------------------- */
static int l_type(VM *vm, int argc, SpValue *argv, SpValue *ret) {   /* (every call would make a new text otherwise) */
    (void)argc;
    if (!vm->lua_types) vm->lua_types = vm_new_array(vm, 0);
    while (vm->lua_types->len <= (int64_t)T_UNINIT) {   /* the names by the number of the type */
        const char *const n = lname((SpValue){.type = (SpType)vm->lua_types->len});
        if (array_push(vm, vm->lua_types, vstr(vm, n, strlen(n)))) return 1;
    }
    const int64_t i = (int64_t)argv[0].type;
    *ret = i <= (int64_t)T_UNINIT ? array_get(vm->lua_types, i) : v_nil();
    return 0;
}
static int tostr(VM *vm, SpValue v, SpValue *ret) {
    SP_NOINIT char b[160];
    if (is_str(v)) { *ret = v; return 0; }
    if (is_num(v)) { *ret = num_str(vm, v); return 0; }
    const SpValue h = mm(vm, v, MM_TOSTRING);
    if (h.type != T_NIL) {
        if (call1(vm, h, 1, &v, ret)) return 1;
        if (is_num(*ret)) *ret = num_str(vm, *ret);
        return is_str(*ret) ? 0 : vm_set_error(vm, E_TYPE, "'tostring' must return a string to 'print'");
    }
    int n;
    switch (v.type) {
    case T_NIL: case T_UNINIT: n = snprintf(b, sizeof b, "nil"); break;
    case T_BOOL: *ret = v.as.b ? vstr(vm, "true", 4) : vstr(vm, "false", 5); return 0;
    case T_FUNCTION: n = snprintf(b, sizeof b, "function: %s0x%08x", AS_FUNC(v)->nat ? "builtin: " : "", v.as.o->id); break;
    case T_INSTANCE: n = snprintf(b, sizeof b, "%.100s: 0x%08x", AS_INSTANCE(v)->cls->name->dp, v.as.o->id); break;
    case T_NATIVE: n = snprintf(b, sizeof b, "%.100s: 0x%08x", AS_NATIVE(v)->cls->name, v.as.o->id); break;
    default: n = snprintf(b, sizeof b, "%s: 0x%08x", lname(v), v.as.o->id); break;
    }
    *ret = vstr(vm, b, (size_t)n);
    return 0;
}
static int l_tostring(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; return tostr(vm, argv[0], ret); }
static int l_tonumber(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    int64_t base;
    if (opt_int(vm, "tonumber", argc, argv, 1, 10, &base)) return 1;
    SpValue r = v_nil();
    if (base == 10) {
        if (to_num(argv[0], &r)) { *ret = r; vm->num_hist = vm->num_hist << 1 | (r.type == T_FLOAT); }
        return 0;
    }
    SString *s;
    if (arg_str(vm, "tonumber", argc, argv, 0, &s)) return 1;
    if (base == 16 && s->len > 0 && s->len <= 13) {   /* plain hexadecimal digits */
        int64_t h = 0;
        uint32_t q = 0;
        for (; q < s->len; q++) {
            const unsigned ch = (unsigned char)s->dp[q], d = ch - '0' < 10U ? ch - '0' : (ch | 32U) - 'a' < 6U ? (ch | 32U) - 'a' + 10U : 16U;
            if (d > 15U) break;
            h = h * 16 + (int64_t)d;
        }
        if (q == s->len) { *ret = v_int(h); return 0; }
    }
    if (base < 2 || base > 36) return vm_set_error(vm, E_VALUE, "bad argument #2 to 'tonumber' (base out of range)");
    size_t i = 0, n = s->len;
    while (i < n && isspace((unsigned char)s->dp[i])) i++;
    while (n > i && isspace((unsigned char)s->dp[n - 1])) n--;
    const int neg = i < n && s->dp[i] == '-';
    i += (size_t)neg;
    if (base == 16 && n - i > 2 && s->dp[i] == '0' && (s->dp[i + 1] | 32) == 'x') i += 2;
    if (i >= n) return 0;
    double v = 0;
    for (; i < n; i++) {
        const int ch = tolower((unsigned char)s->dp[i]);
        const int d = isdigit(ch) ? ch - '0' : isalpha(ch) ? ch - 'a' + 10 : 99;
        if (d >= base) return 0;
        v = v * (double)base + d;
    }
    if (neg) v = -v;
    int64_t iv;
    *ret = fabs(v) < 9e15 && dbl_int(v, &iv) ? v_int(iv) : v_float(v);
    return 0;
}
/* cat(a, b, ...): a .. b .. ... */
static int is_text(SpValue v) { return is_str(v) || is_num(v); }
static int l_cat(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    int plain = 1;
    for (int i = 0; i < argc; i++) {
        if (argv[i].type == T_FLOAT || (argv[i].type == T_INT && (argv[i].as.i >= 100000000000000 || argv[i].as.i <= -100000000000000))) argv[i] = num_str(vm, argv[i]);
        else if (argv[i].type != T_STRING && argv[i].type != T_INT) plain = 0;
    }
    if (plain) {
        SString *f = vm_concat_fast(vm, argv, (unsigned)argc);
        if (f) { *ret = v_obj(T_STRING, f); return 0; }
        size_t n = 0;
        for (int i = 0; i < argc; i++) { if (argv[i].type == T_INT) argv[i] = num_str(vm, argv[i]); n += AS_STR(argv[i])->len; }
        if (n > vm->lim.max_string_bytes) return vm_set_error(vm, E_VALUE, "string length overflow");
        f = vm_alloc_string(vm, n);
        char *p = f->dp;
        for (int i = 0; i < argc; i++) { memcpy(p, AS_STR(argv[i])->dp, AS_STR(argv[i])->len); p += AS_STR(argv[i])->len; }
        string_finish(f);
        *ret = v_obj(T_STRING, f);
        return 0;
    }
    SpValue acc = argv[argc - 1];
    for (int i = argc - 2; i >= 0; i--) {
        SpValue p[2] = {argv[i], acc};
        if (is_text(p[0]) && is_text(p[1])) { if (l_cat(vm, 2, p, &acc)) return 1; continue; }
        SpValue h = mm(vm, p[0], MM_CONCAT);
        if (h.type == T_NIL) h = mm(vm, p[1], MM_CONCAT);
        if (h.type == T_NIL) return vm_set_error(vm, E_TYPE, "attempt to concatenate a %s value", lname(is_text(p[0]) ? p[1] : p[0]));
        if (call1(vm, h, 2, p, &acc)) return 1;
        argv[i] = acc;   /* on the stack: safe from the collector */
    }
    *ret = acc;
    return 0;
}
/* fail(value, level): Lua's error() */
static int l_fail(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)ret;
    if (vm->in_pure) return 1;
    int64_t level;
    SpValue v = argc > 0 ? argv[0] : v_nil(), msg = v;
    if (opt_int(vm, "error", argc, argv, 1, 1, &level)) return 1;
    if (is_text(v)) {
        char b[400];
        const char *file;
        int line;
        if (is_num(v)) v = num_str(vm, v);
        if (level > 0 && vm_where(vm, (int)(level > 1000 ? 1000 : level), &file, &line) && line > 0 && strncmp(file, "<std>", 5) != 0) {
            SpValue p[2] = {vstr(vm, b, (size_t)snprintf(b, sizeof b, "%.300s:%d: ", file, line)), v};
            if (l_cat(vm, 2, p, &v)) return 1;
        }
        msg = v;
    } else if (v.type == T_NIL) msg = vstr(vm, "nil", 3);
    else if (tostr(vm, v, &msg)) return 1;
    SError *e = vm_make_error(vm, E_USER, AS_STR(vstr(vm, "LuaError", 8)), AS_STR(msg));
    e->data = v;
    vm->pend_obj = v_obj(T_ERROR, e);
    return 1;
}
/* "file:line: " of the innermost frame that is not in Sprint's own library, "" when there is none */
static size_t trace_place(VM *vm, SError *e, char *b, size_t cap, int *direct) {
    *direct = 0;
    const SString *tr = error_trace(vm, e);
    const char *t = tr->dp, *end = t + tr->len;
    while (end > t) {
        const char *s = end - 1;   /* at the newline of the last line */
        while (s > t && s[-1] != '\n') s--;
        const char *q = s;
        while (q < end && *q == ' ') q++;
        /* called by pcall itself, not by Lua code: a C function's error has no place in Lua */
        if (end - q > 21 && memcmp(q, "<std>/lua.sp:", 13) == 0 && (memcmp(end - 12, " in b_pcall\n", 12) == 0 || memcmp(end - 13, " in b_xpcall\n", 13) == 0)) { *direct = 1; return 0; }
        if (end - q > 5 && memcmp(q, "<std>", 5) != 0 && *q != '.') {   /* path:line:col in name */
            const char *z = q;
            while (z < end && !(z[0] == ':' && isdigit((unsigned char)z[1]))) z++;
            const char *y = z + 1;
            while (y < end && isdigit((unsigned char)*y)) y++;
            const size_t n = (size_t)(y - q);
            if (y >= end || n + 2U >= cap) return 0;
            memcpy(b, q, n);
            memcpy(b + n, ": ", 2);
            return n + 2U;
        }
        end = s;
    }
    return 0;
}
/* what a library function wants of its arguments, for the message about one that is missing: s string, n number, t table, f function,
 * r string/function/table, m nil or table, v anything */
static const char *wants(const char *fn, size_t n, int i) {
    static const char *const list[] = {"sub snn", "byte s", "upper s", "lower s", "reverse s", "len s", "rep sn", "find ss", "match ss", "gmatch ss", "gsub ssr", "format s",
        "insert tn", "remove t", "concat t", "sort t", "maxn t", "getn t", "foreach tf", "foreachi tf", "unpack t", "pairs t", "ipairs t", "next t", "rawget tv", "rawset tvv",
        "rawequal vv", "setmetatable tm", "fmod nn", "atan2 nn", "pow nn", "ldexp nn", "ifloor n", "iceil n", "lshift nn", "rshift nn", "arshift nn", "rol nn", "ror nn",
        "band n", "bor n", "bxor n", "bnot n", "tobit n", "bswap n", "tohex n", "codepoint s", "u8len s", "u8codepoint s", "u8offset sn", "abs n", "sqrt n", "sin n", "cos n",
        "tan n", "asin n", "acos n", "atan n", "exp n", "log n", "log10 n", "sinh n", "cosh n", "tanh n", "frexp n", "modf n", "max n", "min n", "deg n", "rad n", "random n"};
    for (size_t k = 0; k < sizeof list / sizeof *list; k++) {
        const size_t m = strcspn(list[k], " ");
        if (m != n || memcmp(list[k], fn, n) != 0) continue;
        if (i < 1 || (size_t)i > strlen(list[k] + m + 1)) break;
        switch (list[k][m + (size_t)i]) {
        case 's': return "string expected, got no value"; case 'n': return "number expected, got no value"; case 't': return "table expected, got no value";
        case 'f': return "function expected, got no value"; case 'r': return "string/function/table expected"; case 'm': return "nil or table expected";
        default: return "value expected";
        }
    }
    return "value expected";
}
/* a number for the math module: strings that spell one will do */
int lua_need_num(VM *vm, SpValue v, const char *what, double *out) {
    SpValue x;
    if (to_num(v, &x)) { *out = dbl(x); return 0; }
    return vm_set_error(vm, E_TYPE, "bad argument #1 to '%.*s' (number expected, got %s)", (int)strcspn(what, "("), what, lname(v));
}
/* errval(e): the Lua value a caught error carries */
static int l_errval(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_ERROR) { *ret = argv[0]; return 0; }
    SError *const e = AS_ERROR(argv[0]);
    if (e->kind->len == 8 && memcmp(e->kind->dp, "LuaError", 8) == 0 && (e->data.type != T_NIL || (e->message->len == 3 && memcmp(e->message->dp, "nil", 3) == 0))) {
        *ret = e->data;
        return 0;
    }
    if (e->kind->dp[0] == 'P' || (e->kind->len == 9 && memcmp(e->kind->dp, "LuaSyntax", 9) == 0)) { *ret = v_obj(T_STRING, e->message); return 0; }   /* names its place */
    char b[400] = "";
    SpValue p[2] = {v_nil(), v_obj(T_STRING, e->message)};
    int direct;
    p[0] = vstr(vm, b, trace_place(vm, e, b, sizeof b, &direct));
    const char *t = e->message->dp, *few = strstr(t, "() takes "), *had = few ? strstr(few, " but ") : NULL;
    if (few && had && few - t < 40 && (strstr(had, " were given") || strstr(had, " was given"))) {      /* a missing argument, said as Lua does */
        char m[180];
        p[1] = vstr(vm, m, (size_t)snprintf(m, sizeof m, "bad argument #%d to '%.*s' (%s)", atoi(had + 5) + 1, (int)(few - t) & 63, t, wants(t, (size_t)(few - t), atoi(had + 5) + 1)));
        t = AS_STR(p[1])->dp;
    }
    const char *q = strstr(t, " to '"), *z = q ? strstr(q + 5, "' (") : NULL;
    if (direct && z && strncmp(t, "bad argument #", 14) == 0 && z - q < 60 && q - t < 24) {      /* pcall gives the function no name */
        char in[70];      /* a method that names itself (not a module's function, which has another name inside): then the object counts too */
        snprintf(in, sizeof in, " in %.*s\n", (int)(z - q - 5) & 63, q + 5);
        const SpValue head = vstr(vm, b, (size_t)snprintf(b, sizeof b, "bad argument #%d to '?", atoi(t + 14) + (strstr(error_trace(vm, e)->dp, in) != NULL)));
        p[1] = vstr(vm, z, strlen(z));
        p[0] = head;
    }
    return l_cat(vm, 2, p, ret);
}
/* ---- coroutines: the switches themselves are made by the interpreter (vm_loop.inc) */
static int co_args(VM *vm, int argc, const SpValue *argv) {   /* the values that travel with a switch */
    vm->sw_n = argc == 1 && argv[0].type != T_NIL && argv[0].type != T_ARRAY ? 1 : argc == 0 ? 0 : -1;
    vm->sw_val = vm->sw_n == 1 ? argv[0] : argc == 0 ? v_nil() : v_obj(T_ARRAY, array_from(vm, argv, argc));
    return 2;
}
static const char *co_stopped(const SCoroutine *co) {
    return co->status == CO_SUSPENDED ? NULL : co->status == CO_DEAD ? "cannot resume dead coroutine" : "cannot resume running coroutine";
}
static void co_switch(VM *vm, SCoroutine *co, int mode) {
    co->resume_for = 0;
    co->ask = 0;
    co->lua_mode = (uint8_t)mode;
    vm->sw_co = co;
    vm->sw_kind = SW_RESUME;
}
/* cocreate(f): a coroutine that runs f, or nil when f takes its arguments in a way only a call sees to (a native function, defaults) */
static int l_cocreate(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (!vm->lua_none) vm->lua_none = vm_new_array(vm, 0);
    if (argv[0].type != T_FUNCTION || AS_FUNC(argv[0])->nat || AS_FUNC(argv[0])->proto->ndefaults != 0) return 0;
    *ret = v_obj(T_COROUTINE, vm_new_coroutine(vm, AS_FUNC(argv[0]), 4096));
    return 0;
}
static int l_costatus(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    if (argc < 1 || argv[0].type != T_COROUTINE) return vm_set_error(vm, E_TYPE, "bad argument #1 to 'status' (coroutine expected)");
    const int st = AS_CO(argv[0])->status;
    *ret = v_obj(T_STRING, vm->co_status_names[st >= CO_SUSPENDED && st <= CO_DEAD ? st : CO_DEAD]);
    return 0;
}
/* coroutine.resume(co, ...) */
static int l_coresume(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const int ask = mv_asked(vm);
    if (argv[0].type != T_COROUTINE) return vm_set_error(vm, E_TYPE, "bad argument #1 to 'resume' (coroutine expected)");
    const char *m = co_stopped(AS_CO(argv[0]));
    if (m) {
        const SpValue r[2] = {v_bool(0), vstr(vm, m, strlen(m))};
        *ret = v_obj(T_ARRAY, array_from(vm, r, 2));
        return 0;
    }
    co_switch(vm, AS_CO(argv[0]), 1);
    AS_CO(argv[0])->ask = (uint8_t)ask;
    return co_args(vm, argc - 1, argv + 1);
}
/* the error e that ended a coroutine, as the function of coroutine.wrap raises it: a text gets the place of that function's caller in front */
SpValue lua_wrap_error(VM *vm, SpValue e) {
    const char *file;
    int line;
    char b[400];
    SpValue v = v_nil();
    if (e.type != T_ERROR || AS_ERROR(e)->code == E_PANIC) return e;
    lua_errval(vm, e, &v);
    int level = 2;   /* 1 is the function of coroutine.wrap */
    while (level <= vm->nframes && *vm->frames[vm->nframes - level].pc == OP_RETURN) level++;   /* return f(): in Lua a tail call, whose function is gone */
    if (v.type != T_STRING || !vm_where(vm, level, &file, &line) || line <= 0 || strncmp(file, "<std>", 5) == 0) return e;
    SpValue t[2] = {vstr(vm, b, (size_t)snprintf(b, sizeof b, "%.300s:%d: ", file, line)), v};
    if (l_cat(vm, 2, t, &v)) return e;
    SError *n = vm_make_error(vm, E_USER, AS_STR(vstr(vm, "LuaError", 8)), AS_STR(v));
    n->data = v;
    return v_obj(T_ERROR, n);
}
/* wrapped(f): f is the function coroutine.wrap makes, `func(...a): L.cogo(co, a)`; compiled code that calls it resumes the coroutine at once */
static int l_wrapped(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type == T_FUNCTION && AS_FUNC(argv[0])->proto != NULL) vm->lua_wrap = AS_FUNC(argv[0])->proto;
    *ret = argv[0];
    return 0;
}
int lua_wrap_go(VM *vm, SpValue co, int argc, const SpValue *argv, int ask) {
    if (co.type != T_COROUTINE || AS_CO(co)->status != CO_SUSPENDED || AS_CO(co)->err.type != T_NIL) return 0;
    co_switch(vm, AS_CO(co), 2);
    AS_CO(co)->ask = (uint8_t)ask;
    (void)co_args(vm, argc, argv);
    return 1;
}
/* cogo(co, values): what the function of coroutine.wrap does */
static int l_cogo(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)mv_asked(vm);
    (void)argc;
    if (AS_CO(argv[0])->err.type != T_NIL) {   /* compiled code ran it and it failed: the error belongs here */
        vm->pend_obj = lua_wrap_error(vm, AS_CO(argv[0])->err);
        AS_CO(argv[0])->err = v_nil();
        return 1;
    }
    const char *m = co_stopped(AS_CO(argv[0]));
    if (m) {
        SpValue a[2] = {vstr(vm, m, strlen(m)), v_int(0)};
        (void)l_fail(vm, 2, a, ret);
        vm->pend_obj = lua_wrap_error(vm, vm->pend_obj);
        return 1;
    }
    co_switch(vm, AS_CO(argv[0]), 2);
    vm->sw_val = argv[1];
    vm->sw_n = -1;
    return 2;
}
/* coroutine.yield(...) */
static int l_coyield(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    if (!vm->cur_co) {
        SpValue a[2] = {vstr(vm, "attempt to yield across C-call boundary", 39), v_int(0)};
        return l_fail(vm, 2, a, ret);
    }
    SCoroutine *const co = vm->cur_co;
    const int lead = co->lua_mode == 1U;   /* the true of coroutine.resume */
    if (co->ask && co->lua_mode != 0U && argc > 0 && argc + lead >= 2 && argc + lead <= 4) {   /* (one value needs no list) */
        SpValue v[4] = {v_bool(1), v_nil(), v_nil(), v_nil()};
        for (int i = 0; i < argc; i++) v[i + lead] = argv[i];
        co->ask = 0;
        vm->sw_val = give(vm, v, argc + lead, 1);
        vm->sw_kind = SW_YIELD;
        return 2;
    }
    (void)co_args(vm, argc, argv);
    if (vm->sw_n == 0) { if (!vm->lua_none) vm->lua_none = vm_new_array(vm, 0); vm->sw_val = v_obj(T_ARRAY, vm->lua_none); }
    vm->sw_kind = SW_YIELD;
    return 2;
}
/* copass(v): what a coroutine yields to stop everything around it as well */
static int l_copass(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    vm->lua_pass = argv[0].type == T_ARRAY ? argv[0].as.o : NULL;
    return 0;
}
void lua_errval(VM *vm, SpValue e, SpValue *out) { if (l_errval(vm, 1, &e, out)) *out = v_nil(); }
/* where(level) -> "file:line:" of a caller */
static int l_where(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    int64_t level;
    const char *file;
    int line;
    if (vm->in_pure) return 1;
    if (opt_int(vm, "where", argc, argv, 0, 1, &level)) return 1;
    if (level < 1 || level > 1000 || !vm_where(vm, (int)level, &file, &line)) return 0;
    const SpValue r[2] = {vstr(vm, file, strlen(file)), v_int(line)};
    *ret = v_obj(T_ARRAY, array_from(vm, r, 2));
    return 0;
}

/* ---- numbers ---------------------------------------------------------------------------------------------------------- */
static int round_to(VM *vm, const char *fn, int argc, const SpValue *argv, SpValue *ret, double (*f)(double)) {
    SpValue x = v_nil();
    int64_t i;
    if (argc < 1 || !to_num(argv[0], &x)) return badarg(vm, fn, 1, "number", argc < 1 ? none() : argv[0]);
    if (x.type == T_INT) { *ret = x; return 0; }
    const double d = f(x.as.f);
    *ret = dbl_int(d, &i) ? v_int(i) : v_float(d);
    return 0;
}
static int l_floor(VM *vm, int argc, SpValue *argv, SpValue *ret) { return round_to(vm, "floor", argc, argv, ret, floor); }
static int l_ceil(VM *vm, int argc, SpValue *argv, SpValue *ret) { return round_to(vm, "ceil", argc, argv, ret, ceil); }
static uint64_t xorshift(uint64_t x) { x ^= x >> 12; x ^= x << 25; return x ^ (x >> 27); }
static void rng_make(LuaRng *g) {   /* the next 64 numbers */
    if (g->love) {
        uint64_t x = g->u[0];
        g->at[(g->made >> 6) & 3] = x;
        for (int n = 0; n < 64; n++) {
            union { uint64_t i; double d; } v;
            x = xorshift(x);
            v.i = (UINT64_C(0x3FF) << 52) | ((x * UINT64_C(2685821657736338717)) >> 12);
            g->ring[g->made++ & 255] = v.d - 1.0;
        }
        g->u[0] = x;
        return;
    }
    static const uint8_t K[4] = {63, 58, 55, 47}, Q[4] = {31, 19, 24, 21}, C[4] = {18, 28, 7, 8};
    for (int n = 0; n < 64; n++) {
        union { uint64_t i; double d; } v;
        uint64_t r = 0;
        for (int i = 0; i < 4; i++) {
            uint64_t z = g->u[i];
            z = (((z << Q[i]) ^ z) >> (K[i] - C[i])) ^ ((z & (UINT64_MAX << (64 - K[i]))) << C[i]);
            r ^= z;
            g->u[i] = z;
        }
        v.i = (r & UINT64_C(0xfffffffffffff)) | UINT64_C(0x3ff0000000000000);
        g->ring[g->made++ & 255] = v.d - 1.0;
    }
}
double lua_rng_at(int64_t rng, int64_t pos) {
    LuaRng *const g = (LuaRng *)(uintptr_t)rng;
    while (pos >= g->made) rng_make(g);
    return g->ring[pos & 255];
}
static void rng_seed(LuaRng *g, double d) {
    uint32_t r = 0x11090601U;   /* 64-k[i] as four 8 bit constants */
    for (int i = 0; i < 4; i++) {
        union { uint64_t i; double d; } v;
        const uint32_t m = 1U << (r & 255U);
        r >>= 8;
        v.d = d = d * 3.14159265358979323846 + 2.7182818284590452354;
        if (v.i < m) v.i += m;
        g->u[i] = v.i;
    }
    g->made = 0;
    rng_make(g);
    g->pos = 10;
}
static int l_random(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    LuaRng *const g = &vm->lua_rng;
    if (g->made == 0) rng_seed(g, 0.0);
    if (lua_random_in(vm, lua_rng_at((int64_t)(uintptr_t)g, g->pos), argc, argv, ret)) return 1;
    g->pos++;
    return 0;
}
int lua_random_in(VM *vm, double d, int argc, const SpValue *argv, SpValue *ret) {
    SpValue a, b;
    if (argc > 0 && !to_num(argv[0], &a)) return badarg(vm, "random", 1, "number", argv[0]);
    if (argc > 1 && !to_num(argv[1], &b)) return badarg(vm, "random", 2, "number", argv[1]);
    if (argc == 0) { *ret = v_float(d); return 0; }
    d = argc == 1 ? floor(d * dbl(a)) + 1.0 : floor(d * (dbl(b) - dbl(a) + 1.0)) + dbl(a);
    *ret = d >= -9007199254740992.0 && d <= 9007199254740992.0 && !(floor(d) < d) ? v_int((int64_t)d) : v_float(d);
    return 0;
}
uint64_t love_rng_state(VM *vm, const uint64_t *set) {
    LuaRng *const g = &vm->love_rng;
    if (set != NULL) { g->love = 1; g->u[0] = *set; g->pos = g->made = 0; rng_make(g); return *set; }
    if (g->pos == g->made) return g->u[0];
    uint64_t x = g->at[(g->pos >> 6) & 3];
    for (int64_t i = g->pos & 63; i > 0; i--) x = xorshift(x);
    return x;
}
/* love.math.random: a nil is an argument that is not there */
int love_random(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    LuaRng *const g = &vm->love_rng;
    const uint64_t first = 1U;
    while (argc > 0 && argv[argc - 1].type == T_NIL) argc--;
    if (g->made == 0) (void)love_rng_state(vm, &first);
    if (lua_random_in(vm, lua_rng_at((int64_t)(uintptr_t)g, g->pos), argc, argv, ret)) return 1;
    g->pos++;
    return 0;
}
LuaRng *lua_rng_of(VM *vm, const NativeDesc *d) {
    LuaRng *const g = d->fn == l_random ? &vm->lua_rng : d->fn == love_random ? &vm->love_rng : NULL;
    return g != NULL && g->made != 0 ? g : NULL;
}
static int l_randomseed(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SpValue a;
    if (argc < 1 || !to_num(argv[0], &a)) return badarg(vm, "randomseed", 1, "number", argc < 1 ? none() : argv[0]);
    rng_seed(&vm->lua_rng, dbl(a));
    *ret = v_nil();
    return 0;
}
static int l_fmod(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SpValue x, y;
    if (argc < 2 || !to_num(argv[0], &x) || !to_num(argv[1], &y)) return badarg(vm, "fmod", argc < 1 || !is_num(argv[0]) ? 1 : 2, "number", argc < 1 ? none() : argc < 2 ? (is_num(argv[0]) ? none() : argv[0]) : is_num(argv[0]) ? argv[1] : argv[0]);
    if (x.type == T_INT && y.type == T_INT && y.as.i != 0 && y.as.i != -1) *ret = v_int(x.as.i % y.as.i);
    else *ret = v_float(fmod(dbl(x), dbl(y)));
    return 0;
}
/* ---- the math library, for calls that give it something other than plain numbers, or that take it as a value ------------- */
static int nums(VM *vm, const char *fn, int argc, const SpValue *argv, int n, double *x) {
    for (int i = 0; i < n; i++) {
        SpValue v;
        if (i >= argc || !to_num(argv[i], &v)) return badarg(vm, fn, i + 1, "number", i < argc ? argv[i] : none());
        x[i] = dbl(v);
    }
    return 0;
}
#define LMATH(NAME, N, EXPR) static int l_m##NAME(VM *vm, int argc, SpValue *argv, SpValue *ret) { \
    double x[N]; if (nums(vm, #NAME, argc, argv, N, x)) return 1; *ret = v_float(EXPR); return 0; }
LMATH(abs_, 1, fabs(x[0])) LMATH(sqrt, 1, sqrt(x[0])) LMATH(sin, 1, sin(x[0])) LMATH(cos, 1, cos(x[0])) LMATH(tan, 1, tan(x[0])) LMATH(asin, 1, asin(x[0]))
LMATH(acos, 1, acos(x[0])) LMATH(atan, 1, atan(x[0])) LMATH(exp, 1, exp(x[0])) LMATH(log10, 1, log10(x[0])) LMATH(sinh, 1, sinh(x[0])) LMATH(cosh, 1, cosh(x[0]))
LMATH(tanh, 1, tanh(x[0])) LMATH(atan2, 2, atan2(x[0], x[1])) LMATH(deg, 1, x[0] * (180.0 / 3.14159265358979323846)) LMATH(rad, 1, x[0] * (3.14159265358979323846 / 180.0))
static int l_mabs(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    if (argc > 0 && argv[0].type == T_INT && argv[0].as.i != INT64_MIN) { *ret = v_int(argv[0].as.i < 0 ? -argv[0].as.i : argv[0].as.i); return 0; }
    if (argc < 1 || (!is_num(argv[0]) && !is_str(argv[0]))) return badarg(vm, "abs", 1, "number", argc < 1 ? none() : argv[0]);
    return l_mabs_(vm, argc, argv, ret);
}
static int l_mlog(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    double x[2];
    if (nums(vm, "log", argc, argv, argc > 1 && argv[1].type != T_NIL ? 2 : 1, x)) return 1;
    *ret = v_float(argc < 2 || argv[1].type == T_NIL ? log(x[0]) : log2(x[0]) / log2(x[1]));
    return 0;
}
static int l_mpow(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    double x[2];
    if (nums(vm, "pow", argc, argv, 2, x)) return 1;
    return lua_arith(vm, OP_POW, v_float(x[0]), v_float(x[1]), ret);
}
static int l_mldexp(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    double x[2];
    if (nums(vm, "ldexp", argc, argv, 2, x)) return 1;
    *ret = v_float(ldexp(x[0], x[1] > 9999 ? 9999 : x[1] > -9999 ? (int)x[1] : isnan(x[1]) ? 0 : -9999));
    return 0;
}
static int l_mfrexp(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const int ask = mv_asked(vm);
    double x[1];
    int e = 0;
    if (nums(vm, "frexp", argc, argv, 1, x)) return 1;
    const SpValue r[2] = {v_float(isfinite(x[0]) ? frexp(x[0], &e) : x[0]), v_int(e)};
    *ret = give(vm, r, 2, ask);
    return 0;
}
static int l_mmodf(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const int ask = mv_asked(vm);
    double x[1];
    int64_t i;
    if (nums(vm, "modf", argc, argv, 1, x)) return 1;
    const double t = trunc(x[0]);
    const SpValue r[2] = {dbl_int(t, &i) ? v_int(i) : v_float(t), v_float(isinf(x[0]) ? copysign(0.0, x[0]) : copysign(x[0] - t, x[0]))};
    *ret = give(vm, r, 2, ask);
    return 0;
}
/* max (which = 1) or min of the arguments; a NaN gives way to what follows it, as in LuaJIT */
int lua_pick(VM *vm, int argc, SpValue *argv, SpValue *ret, int which) {
    SpValue best = v_nil(), v;
    if (argc < 1) return badarg(vm, which ? "max" : "min", 1, "number", none());
    for (int i = 0; i < argc; i++) {
        if (!to_num(argv[i], &v)) return badarg(vm, which ? "max" : "min", i + 1, "number", argv[i]);
        if (i == 0 || !(best.type == T_INT && v.type == T_INT ? (which ? best.as.i > v.as.i : best.as.i < v.as.i) : which ? dbl(best) > dbl(v) : dbl(best) < dbl(v))) best = v;
    }
    *ret = best;
    return 0;
}
static int l_mmax(VM *vm, int argc, SpValue *argv, SpValue *ret) { return lua_pick(vm, argc, argv, ret, 1); }
static int l_mmin(VM *vm, int argc, SpValue *argv, SpValue *ret) { return lua_pick(vm, argc, argv, ret, 0); }
static int l_slen(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SString *s;
    if (arg_str(vm, "len", argc, argv, 0, &s)) return 1;
    *ret = v_int((int64_t)s->len);
    return 0;
}

/* 32-bit operations of LuaJIT's bit library */
static int b32(VM *vm, const char *fn, int argc, const SpValue *argv, int i, uint32_t *out) {
    SpValue v = v_nil();
    if (i >= argc || !to_num(argv[i], &v)) return badarg(vm, fn, i + 1, "number", i < argc ? argv[i] : none());
    if (v.type == T_INT) *out = (uint32_t)(uint64_t)v.as.i;
    else {
        const double d = nearbyint(v.as.f), r = isfinite(d) ? fmod(d, 4294967296.0) : 0.0;
        *out = (uint32_t)(uint64_t)(int64_t)r;
    }
    return 0;
}
static SpValue i32(uint32_t v) { return v_int((int64_t)(int32_t)v); }
static int bitn(VM *vm, const char *fn, int argc, const SpValue *argv, SpValue *ret) {
    uint32_t r, x;
    if (b32(vm, fn, argc, argv, 0, &r)) return 1;
    for (int i = 1; i < argc; i++) {
        if (b32(vm, fn, argc, argv, i, &x)) return 1;
        if (fn[1] == 'a') r &= x; else if (fn[1] == 'o') r |= x; else r ^= x;
    }
    *ret = i32(r);
    return 0;
}
static int l_band(VM *vm, int argc, SpValue *argv, SpValue *ret) { return bitn(vm, "band", argc, argv, ret); }
static int l_bor(VM *vm, int argc, SpValue *argv, SpValue *ret) { return bitn(vm, "bor", argc, argv, ret); }
static int l_bxor(VM *vm, int argc, SpValue *argv, SpValue *ret) { return bitn(vm, "bxor", argc, argv, ret); }
static int l_bnot(VM *vm, int argc, SpValue *argv, SpValue *ret) { uint32_t x; if (b32(vm, "bnot", argc, argv, 0, &x)) return 1; *ret = i32(~x); return 0; }
static int l_tobit(VM *vm, int argc, SpValue *argv, SpValue *ret) { uint32_t x; if (b32(vm, "tobit", argc, argv, 0, &x)) return 1; *ret = i32(x); return 0; }
static int l_bswap(VM *vm, int argc, SpValue *argv, SpValue *ret) { uint32_t x; if (b32(vm, "bswap", argc, argv, 0, &x)) return 1; *ret = i32(__builtin_bswap32(x)); return 0; }
static int shift(VM *vm, const char *fn, int argc, const SpValue *argv, SpValue *ret) {
    uint32_t x, n;
    if (b32(vm, fn, argc, argv, 0, &x) || b32(vm, fn, argc, argv, 1, &n)) return 1;
    n &= 31U;
    if (fn[0] == 'l') x <<= n;
    else if (fn[0] == 'a') x = (uint32_t)((int32_t)x >> n);
    else if (fn[1] == 's') x >>= n;
    else if (fn[2] == 'l') x = n ? (x << n) | (x >> (32U - n)) : x;
    else x = n ? (x >> n) | (x << (32U - n)) : x;
    *ret = i32(x);
    return 0;
}
static int l_lshift(VM *vm, int argc, SpValue *argv, SpValue *ret) { return shift(vm, "lshift", argc, argv, ret); }
static int l_rshift(VM *vm, int argc, SpValue *argv, SpValue *ret) { return shift(vm, "rshift", argc, argv, ret); }
static int l_arshift(VM *vm, int argc, SpValue *argv, SpValue *ret) { return shift(vm, "arshift", argc, argv, ret); }
static int l_rol(VM *vm, int argc, SpValue *argv, SpValue *ret) { return shift(vm, "rol", argc, argv, ret); }
static int l_ror(VM *vm, int argc, SpValue *argv, SpValue *ret) { return shift(vm, "ror", argc, argv, ret); }
static int l_tohex(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    uint32_t x;
    int64_t n;
    char b[16];
    if (b32(vm, "tohex", argc, argv, 0, &x) || opt_int(vm, "tohex", argc, argv, 1, 8, &n)) return 1;
    const int up = n < 0;
    if (up) n = -n;
    if (n > 8 || n < 0) n = 8;
    (void)snprintf(b, sizeof b, up ? "%08X" : "%08x", x);
    *ret = vstr(vm, b + 8 - n, (size_t)n);
    return 0;
}

/* ---- strings ---------------------------------------------------------------------------------------------------------- */
typedef struct Buf { char *p; size_t n, cap; int bad; char *own; } Buf;   /* own: the place on the C stack it starts in, or NULL */
static void put(Buf *b, const char *s, size_t n) {
    if (b->bad) return;
    if (b->n + n > b->cap) {
        size_t c = b->cap ? b->cap * 2U : 256U;
        while (c < b->n + n) c *= 2U;
        char *q = realloc(b->p == b->own ? NULL : b->p, c);
        if (!q) { b->bad = 1; return; }
        if (b->p == b->own && b->n) memcpy(q, b->own, b->n);
        b->p = q;
        b->cap = c;
    }
    if (n) memcpy(b->p + b->n, s, n);
    b->n += n;
}
static int finish(VM *vm, Buf *b, SpValue *ret) {
    const int bad = b->bad || b->n > vm->lim.max_string_bytes;
    if (!bad) *ret = vstr(vm, b->p ? b->p : "", b->n);
    if (b->p != b->own) free(b->p);
    return bad ? vm_set_error(vm, E_MEMORY, "resulting string too large") : 0;
}
/* Lua's positions: negative ones count from the end */
static size_t range(int64_t i, int64_t j, size_t len, size_t *first) {
    const int64_t n = (int64_t)len;
    if (i < 0) { i += n + 1; if (i < 1) i = 1; } else if (i == 0) i = 1;
    if (j < 0) j += n + 1; else if (j > n) j = n;
    if (i > j) { *first = 0; return 0; }
    *first = (size_t)(i - 1);
    return (size_t)(j - i + 1);
}
/* the 256 texts of one byte */
SArray *lua_chars(VM *vm) {
    if (vm->lua_ch == NULL) {
        SP_NOINIT SpValue v[256];
        for (int i = 0; i < 256; i++) v[i] = v_nil();
        SArray *const t = array_from(vm, v, 256);
        vm->lua_ch = t;   /* (keeps it alive) */
        for (int i = 0; i < 256; i++) { const char ch = (char)i; array_set(vm, t, i, vstr(vm, &ch, 1)); }
    }
    return vm->lua_ch;
}
static int l_sub(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    if (argc == 3 && argv[0].type == T_STRING && argv[1].type == T_INT && argv[2].type == T_INT && argv[1].as.i > 0 && argv[2].as.i >= argv[1].as.i) {   /* the usual case */
        const SString *const o = AS_STR(argv[0]);
        const uint64_t a = (uint64_t)argv[1].as.i - 1U, e = (uint64_t)argv[2].as.i;
        if (e <= o->len) {
            if (e - a == 1U && !vm->lua_ch) (void)lua_chars(vm);
            *ret = e - a == o->len ? argv[0] : vstr(vm, o->dp + a, (size_t)(e - a));
            return 0;
        }
    }
    SString *s;
    int64_t i, j;
    size_t a;
    if (arg_str(vm, "sub", argc, argv, 0, &s) || opt_int(vm, "sub", argc, argv, 1, 1, &i) || opt_int(vm, "sub", argc, argv, 2, -1, &j)) return 1;
    const size_t n = range(i, j, s->len, &a);
    *ret = n == s->len ? argv[0] : vstr(vm, s->dp + a, n);
    return 0;
}
static int l_byte(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const int ask = mv_asked(vm);
    SString *s;
    int64_t i, j;
    size_t a;
    if (arg_str(vm, "byte", argc, argv, 0, &s) || opt_int(vm, "byte", argc, argv, 1, 1, &i) || opt_int(vm, "byte", argc, argv, 2, i, &j)) return 1;
    const size_t n = range(i, j, s->len, &a);
    if (n == 1) { *ret = v_int((unsigned char)s->dp[a]); return 0; }
    if (n >= 1U && n <= 4U) {
        SpValue v[4];
        for (size_t k = 0; k < n; k++) v[k] = v_int((unsigned char)s->dp[a + k]);
        *ret = give(vm, v, (int64_t)n, ask);
        return 0;
    }
    SArray *r = vm_new_array(vm, (int64_t)n);
    for (size_t k = 0; k < n; k++) if (array_push(vm, r, v_int((unsigned char)s->dp[a + k]))) return 1;
    *ret = v_obj(T_ARRAY, r);
    return 0;
}
static int l_char(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SP_NOINIT char b[256];
    for (int i = 0; i < argc; i++) {
        int64_t c;
        if (arg_int(vm, "char", argc, argv, i, &c)) return 1;
        if (c < 0 || c > 255 || i >= (int)sizeof b) return vm_set_error(vm, E_VALUE, "bad argument #%d to 'char' (invalid value)", i + 1);
        b[i] = (char)c;
    }
    *ret = vstr(vm, b, (size_t)argc);
    return 0;
}
static int mapped(VM *vm, const char *fn, int argc, SpValue *argv, SpValue *ret) {
    SString *s;
    if (arg_str(vm, fn, argc, argv, 0, &s)) return 1;
    SString *r = vm_alloc_string(vm, s->len);
    const uint32_t n = s->len;
    const unsigned char *const a = (const unsigned char *)s->dp;
    unsigned char *const b = (unsigned char *)r->dp;
    if (fn[0] == 'r') for (uint32_t i = 0; i < n; i++) b[n - 1U - i] = a[i];
    else {
        const unsigned from = fn[0] == 'u' ? 'a' : 'A';   /* only the letters of ASCII */
        uint32_t i = 0;
        for (; i + 8U <= n; i += 8U) {   /* eight at a time: the top bit of each byte tells whether it is one of the 26 (bytes from 128 on are not) */
            uint64_t w;
            memcpy(&w, a + i, 8U);
            const uint64_t ones = UINT64_C(0x0101010101010101), low = w & (0x7fU * ones);
            const uint64_t in = (low + (128U - from) * ones) & ~(low + (128U - from - 26U) * ones) & ~w & (0x80U * ones);
            w ^= in >> 2;
            memcpy(b + i, &w, 8U);
        }
        for (; i < n; i++) b[i] = (unsigned char)(a[i] ^ (((unsigned)a[i] - from < 26U) << 5));
    }
    string_finish(r);
    *ret = v_obj(T_STRING, r);
    return 0;
}
static int l_upper(VM *vm, int argc, SpValue *argv, SpValue *ret) { return mapped(vm, "upper", argc, argv, ret); }
static int l_lower(VM *vm, int argc, SpValue *argv, SpValue *ret) { return mapped(vm, "lower", argc, argv, ret); }
static int l_reverse(VM *vm, int argc, SpValue *argv, SpValue *ret) { return mapped(vm, "reverse", argc, argv, ret); }
static int l_rep(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SString *s, *sep = NULL;
    int64_t n;
    if (arg_str(vm, "rep", argc, argv, 0, &s) || arg_int(vm, "rep", argc, argv, 1, &n)) return 1;
    if (argc > 2 && argv[2].type != T_NIL && arg_str(vm, "rep", argc, argv, 2, &sep)) return 1;
    const size_t unit = (size_t)s->len + (sep ? sep->len : 0U);
    if (n <= 0 || unit == 0) { *ret = vstr(vm, "", 0); return 0; }
    if ((uint64_t)n > vm->lim.max_string_bytes / unit) return vm_set_error(vm, E_VALUE, "resulting string too large");
    SString *r = vm_alloc_string(vm, unit * (size_t)n - (sep ? sep->len : 0U));
    char *p = r->dp;
    for (int64_t i = 0; i < n; i++) {
        memcpy(p, s->dp, s->len); p += s->len;
        if (sep && i + 1 < n) { memcpy(p, sep->dp, sep->len); p += sep->len; }
    }
    string_finish(r);
    *ret = v_obj(T_STRING, r);
    return 0;
}
/* hex("41ff"): the bytes; text(bytes...) for constants that are no UTF-8 */
static int l_hex(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SString *s;
    if (arg_str(vm, "hex", argc, argv, 0, &s)) return 1;
    SString *r = vm_alloc_string(vm, s->len / 2U);
    for (uint32_t i = 0; i + 1U < s->len; i += 2U) {
        const char h[3] = {s->dp[i], s->dp[i + 1U], 0};
        r->dp[i / 2U] = (char)strtol(h, NULL, 16);
    }
    string_finish(r);
    *ret = v_obj(T_STRING, r);
    return 0;
}

/* Lua patterns: a backtracking matcher over byte strings (own implementation of the documented behaviour) */
enum { MAXCAP = 32, MAXDEPTH = 200, CAP_OPEN = -1, CAP_POS = -2 };
typedef struct M {
    VM *vm;
    const char *s, *se, *pe;
    int ncap, depth, err;
    const char *cs[MAXCAP];
    ptrdiff_t cl[MAXCAP];
} M;
static const char *perr(M *m, const char *msg) { if (!m->err) { m->err = 1; (void)vm_set_error(m->vm, E_VALUE, *msg == 'i' || *msg == 'u' || msg[strlen(msg) - 1U] == 'n' ? "%s" : "malformed pattern (%s)", msg); } return NULL; }
/* the end of the single-character class that starts at p */
static const char *cls_end(M *m, const char *p) {
    const char c = *p++;
    if (c == '%') return p >= m->pe ? perr(m, "ends with '%'") : p + 1;
    if (c != '[') return p;
    if (p < m->pe && *p == '^') p++;
    do {
        if (p >= m->pe) return perr(m, "missing ']'");
        if (*p++ == '%') { if (p >= m->pe) return perr(m, "missing ']'"); p++; }
    } while (p >= m->pe || *p != ']');
    return p + 1;
}
static int in_class(unsigned char c, unsigned char k) {
    int r;
    switch (tolower(k)) {
    case 'a': r = isalpha(c) != 0; break;
    case 'c': r = iscntrl(c) != 0; break;
    case 'd': r = isdigit(c) != 0; break;
    case 'g': r = isgraph(c) != 0; break;
    case 'l': r = islower(c) != 0; break;
    case 'p': r = ispunct(c) != 0; break;
    case 's': r = isspace(c) != 0; break;
    case 'u': r = isupper(c) != 0; break;
    case 'w': r = isalnum(c) != 0; break;
    case 'x': r = isxdigit(c) != 0; break;
    case 'z': r = c == 0; break;
    default: return k == c;
    }
    return isupper(k) ? !r : r;
}
static int in_set(unsigned char c, const char *p, const char *last) {   /* p at '[', last at ']' */
    int want = 1;
    if (p[1] == '^') { want = 0; p++; }
    while (++p < last) {
        if (*p == '%') { p++; if (in_class(c, (unsigned char)*p)) return want; }
        else if (p[1] == '-' && p + 2 < last) { p += 2; if ((unsigned char)p[-2] <= c && c <= (unsigned char)*p) return want; }
        else if ((unsigned char)*p == c) return want;
    }
    return !want;
}
static int single(const M *m, const char *s, const char *p, const char *ep) {
    if (s >= m->se) return 0;
    const unsigned char c = (unsigned char)*s;
    switch (*p) {
    case '.': return 1;
    case '%': return in_class(c, (unsigned char)p[1]);
    case '[': return in_set(c, p, ep - 1);
    default: return (unsigned char)*p == c;
    }
}
static const char *match(M *m, const char *s, const char *p) {
    if (++m->depth > MAXDEPTH) { m->depth--; if (!m->err) { m->err = 1; (void)vm_set_error(m->vm, E_VALUE, "pattern too complex"); } return NULL; }
    const char *res = NULL;
    for (;;) {
        if (p >= m->pe) { res = s; break; }
        if (*p == '(') {
            if (m->ncap >= MAXCAP) { (void)perr(m, "too many captures"); break; }
            const int pos = p + 1 < m->pe && p[1] == ')';
            m->cs[m->ncap] = s;
            m->cl[m->ncap] = pos ? CAP_POS : CAP_OPEN;
            m->ncap++;
            res = match(m, s, p + (pos ? 2 : 1));
            if (!res) m->ncap--;
            break;
        }
        if (*p == ')') {
            int l = m->ncap - 1;
            while (l >= 0 && m->cl[l] != CAP_OPEN) l--;
            if (l < 0) { (void)perr(m, "invalid pattern capture"); break; }
            m->cl[l] = s - m->cs[l];
            res = match(m, s, p + 1);
            if (!res) m->cl[l] = CAP_OPEN;
            break;
        }
        if (*p == '$' && p + 1 == m->pe) { res = s == m->se ? s : NULL; break; }
        if (*p == '%' && p + 1 < m->pe) {
            if (p[1] == 'b') {
                if (p + 3 >= m->pe) { (void)perr(m, "unbalanced pattern"); break; }
                if (s >= m->se || *s != p[2]) break;
                const char b = p[2], e = p[3];
                int cont = 1;
                const char *q = s + 1;
                for (; q < m->se; q++) {
                    if (*q == e) { if (--cont == 0) break; }
                    else if (*q == b) cont++;
                }
                if (q >= m->se) break;
                s = q + 1;
                p += 4;
                continue;
            }
            if (p[1] == 'f') {
                p += 2;
                if (p >= m->pe || *p != '[') { (void)perr(m, "missing '[' after '%f' in pattern"); break; }
                const char *ep = cls_end(m, p);
                if (!ep) break;
                const unsigned char prev = s == m->s ? 0 : (unsigned char)s[-1], cur = s < m->se ? (unsigned char)*s : 0;
                if (in_set(prev, p, ep - 1) || !in_set(cur, p, ep - 1)) break;
                p = ep;
                continue;
            }
            if (isdigit((unsigned char)p[1])) {
                const int l = p[1] - '1';
                if (l < 0 || l >= m->ncap || m->cl[l] == CAP_OPEN) { (void)perr(m, "invalid capture index"); break; }
                const size_t n = (size_t)m->cl[l];   /* (a position is no text: too long for any) */
                if ((size_t)(m->se - s) < n || memcmp(m->cs[l], s, n) != 0) break;
                s += n;
                p += 2;
                continue;
            }
        }
        const char *ep = cls_end(m, p);
        if (!ep) break;
        const char q = ep < m->pe ? *ep : 0;
        if (q == '?') {
            if (single(m, s, p, ep) && (res = match(m, s + 1, ep + 1)) != NULL) break;
            if (m->err) break;
            p = ep + 1;
            continue;
        }
        if (q == '*' || q == '+') {
            ptrdiff_t i = 0;
            while (single(m, s + i, p, ep)) i++;
            for (const ptrdiff_t lo = q == '+'; i >= lo; i--) if ((res = match(m, s + i, ep + 1)) != NULL || m->err) break;
            break;
        }
        if (q == '-') {
            for (;;) {
                if ((res = match(m, s, ep + 1)) != NULL || m->err) break;
                if (!single(m, s, p, ep)) break;
                s++;
            }
            break;
        }
        if (!single(m, s, p, ep)) break;
        s++;
        p = ep;
    }
    m->depth--;
    return res;
}
/* A pattern that is used again and again is translated once: its classes become bits of one table, a repetition that never has to give anything back
 * is taken in one go, and the texts it can begin with are known. Whatever is wrong or unusual about a pattern stays with match() above. */
enum { PC_END, PC_ONE, PC_CH, PC_OPT, PC_REP, PC_ALL, PC_LAZY, PC_OPEN, PC_POS, PC_CLOSE, PC_EOS, PC_BAL, PC_FRONT, PC_BACK, PC_ITEMS = 40, PC_SLOTS = 64, PC_WARM = 3 };
typedef struct { uint8_t op, a, b, lo; uint32_t set; } PItem;   /* PC_REP: lo = the fewest turns; PC_ALL: the same without giving back */
typedef struct {
    uint32_t len;
    int state, ncap;       /* state: how often it was seen, -1 = left to match(), INT_MAX = translated */
    int first;             /* the only byte it can begin with, -1 = one of the set `begin`, -2 = nothing is known */
    uint32_t begin;
    PItem it[PC_ITEMS];
    uint32_t bits[256];
    char text[64];
} PProg;
static _Thread_local PProg *pc_slot[PC_SLOTS];

/* what must come next at item i: a set, 0 = the end or nothing certain (*end: the end of the text or of the pattern) */
static uint32_t pc_next(const PItem *it, int *end) {
    *end = 0;
    while (it->op == PC_OPEN || it->op == PC_POS || it->op == PC_CLOSE) it++;
    if (it->op == PC_END || it->op == PC_EOS) *end = 1;
    return it->op == PC_ONE || it->op == PC_CH || (it->op == PC_REP && it->lo) ? it->set : 0U;
}
static int pc_translate(PProg *g, VM *vm, const char *p, size_t len) {
    M m;
    int n = 0, nset = 0, open[MAXCAP], nopen = 0, closed[MAXCAP] = {0};
    const char *const pe = p + len;
    memset(&m, 0, offsetof(M, cs));
    m.vm = vm;
    m.pe = pe;
    memset(g->bits, 0, sizeof g->bits);
    g->ncap = 0;
    while (p < pe) {
        if (n >= PC_ITEMS - 1) return 0;
        PItem *t = &g->it[n++];
        *t = (PItem){PC_END, 0, 0, 0, 0};
        if (*p == '(') {
            const int pos = p + 1 < pe && p[1] == ')';
            if (g->ncap >= MAXCAP) return 0;
            t->op = pos ? PC_POS : PC_OPEN;
            t->a = (uint8_t)g->ncap++;
            if (pos) closed[t->a] = 1; else open[nopen++] = t->a;
            p += pos ? 2 : 1;
            continue;
        }
        if (*p == ')') {
            if (nopen == 0) return 0;
            t->op = PC_CLOSE;
            t->a = (uint8_t)open[--nopen];
            closed[t->a] = 1;
            p++;
            continue;
        }
        if (*p == '$' && p + 1 == pe) { t->op = PC_EOS; p++; continue; }
        if (*p == '%' && p + 1 < pe) {
            if (p[1] == 'b') {
                if (p + 3 >= pe) return 0;
                t->op = PC_BAL; t->a = (uint8_t)p[2]; t->b = (uint8_t)p[3];
                p += 4;
                continue;
            }
            if (isdigit((unsigned char)p[1])) {
                const int l = p[1] - '1';
                if (l < 0 || l >= g->ncap || !closed[l]) return 0;
                t->op = PC_BACK; t->a = (uint8_t)l;
                p += 2;
                continue;
            }
        }
        const int front = *p == '%' && p + 1 < pe && p[1] == 'f';
        if (front) { p += 2; if (p >= pe || *p != '[') return 0; }
        /* one class: well formed when cls_end() would find its end */
        const char *ep = p + 1;
        if (*p == '%') { if (ep >= pe) return 0; ep++; }
        else if (*p == '[') {
            if (ep < pe && *ep == '^') ep++;
            do {
                if (ep >= pe) return 0;
                if (*ep++ == '%') { if (ep >= pe) return 0; ep++; }
            } while (ep >= pe || *ep != ']');
            ep++;
        }
        if (nset >= 32) return 0;
        t->set = 1U << nset++;
        for (int c = 0; c < 256; c++) {
            const char ch = (char)c;
            m.se = &ch + 1;
            if (front ? in_set((unsigned char)c, p, ep - 1) : single(&m, &ch, p, ep)) g->bits[c] |= t->set;
        }
        const char q = ep < pe ? *ep : 0;
        if (front) t->op = PC_FRONT;
        else if (q == '?') { t->op = PC_OPT; ep++; }
        else if (q == '*' || q == '+') { t->op = PC_REP; t->lo = q == '+'; ep++; }
        else if (q == '-') { t->op = PC_LAZY; ep++; }
        else if (*p != '.' && *p != '%' && *p != '[') { t->op = PC_CH; t->a = (uint8_t)*p; }
        else t->op = PC_ONE;
        p = ep;
    }
    if (nopen != 0) return 0;
    g->it[n] = (PItem){PC_END, 0, 0, 0, 0};
    for (int i = 0; i < n; i++) {
        PItem *t = &g->it[i];
        if (t->op != PC_REP) continue;
        int end;
        const uint32_t nx = pc_next(t + 1, &end);
        int both = !end && nx == 0U;
        for (int c = 0; c < 256 && nx; c++) if ((g->bits[c] & t->set) && (g->bits[c] & nx)) both = 1;
        if (!both) t->op = PC_ALL;
    }
    int end;
    const PItem *f = g->it;
    g->begin = pc_next(f, &end);
    while (f->op == PC_OPEN || f->op == PC_POS) f++;
    if (f->op == PC_ALL && f->lo) g->begin = f->set;
    g->first = f->op == PC_CH || f->op == PC_BAL ? f->a : g->begin ? -1 : -2;
    return 1;
}
/* the translation of a pattern met more than a few times, else NULL */
static const PProg *pc_get(VM *vm, const SString *p) {
    if (p->len == 0 || p->len > sizeof ((PProg *)0)->text) return NULL;
    const unsigned char *t = (const unsigned char *)p->dp;
    PProg **sl = &pc_slot[(p->len * 7U + t[0] * 5U + t[p->len / 2U] * 11U + t[p->len - 1U] * 3U) % PC_SLOTS], *g = *sl;
    if (!g) {
        g = *sl = malloc(sizeof *g);
        if (!g) return NULL;
        g->len = 0;
    }
    if (g->len != p->len || memcmp(g->text, t, p->len) != 0) {
        g->len = p->len;
        memcpy(g->text, t, p->len);
        g->state = 1;
        return NULL;
    }
    if (g->state == INT_MAX) return g;
    if (g->state < 0 || ++g->state <= PC_WARM) return NULL;
    g->state = pc_translate(g, vm, p->dp + (t[0] == '^'), p->len - (t[0] == '^')) ? INT_MAX : -1;   /* (the callers see to a ^) */
    return g->state < 0 ? NULL : g;
}
static const char *pc_match(M *m, const PProg *g, const char *s, const PItem *it) {
    const uint32_t *const bits = g->bits;
    const char *const se = m->se;
#define PC_IN(q) (bits[(unsigned char)*(q)] & it->set)
    for (;; it++) {
        switch (it->op) {
        case PC_END: return s;
        case PC_CH: if (s >= se || (uint8_t)*s != it->a) return NULL; s++; break;
        case PC_ONE: if (s >= se || !PC_IN(s)) return NULL; s++; break;
        case PC_OPT:
            if (s < se && PC_IN(s)) {
                const char *r = pc_match(m, g, s + 1, it + 1);
                if (r) return r;
            }
            break;
        case PC_ALL: {
            const char *const s0 = s;
            while (s < se && PC_IN(s)) s++;
            if (s == s0 && it->lo) return NULL;
            break;
        }
        case PC_REP: {
            const char *q = s;
            while (q < se && PC_IN(q)) q++;
            for (const char *const lo = s + it->lo; q >= lo; q--) {
                const char *r = pc_match(m, g, q, it + 1);
                if (r) return r;
            }
            return NULL;
        }
        case PC_LAZY:
            for (;; s++) {
                const char *r = pc_match(m, g, s, it + 1);
                if (r) return r;
                if (s >= se || !PC_IN(s)) return NULL;
            }
        case PC_OPEN: m->cs[it->a] = s; m->cl[it->a] = CAP_OPEN; break;
        case PC_POS: m->cs[it->a] = s; m->cl[it->a] = CAP_POS; break;
        case PC_CLOSE: m->cl[it->a] = s - m->cs[it->a]; break;
        case PC_EOS: return s == se ? s : NULL;
        case PC_BAL: {
            if (s >= se || (uint8_t)*s != it->a) return NULL;
            int cont = 1;
            for (s++; s < se; s++) {
                if ((uint8_t)*s == it->b) { if (--cont == 0) break; }
                else if ((uint8_t)*s == it->a) cont++;
            }
            if (s >= se) return NULL;
            s++;
            break;
        }
        case PC_FRONT:
            if ((bits[s == m->s ? 0 : (unsigned char)s[-1]] & it->set) || !(bits[s < se ? (unsigned char)*s : 0] & it->set)) return NULL;
            break;
        case PC_BACK: {
            const size_t n = (size_t)m->cl[it->a];
            if ((size_t)(se - s) < n || memcmp(m->cs[it->a], s, n) != 0) return NULL;
            s += n;
            break;
        }
        default: return NULL;
        }
    }
#undef PC_IN
}
/* the first match at q or later (only at q: anchor; the pattern without its ^ begins at pp), *at = where it begins; NULL: none, or an error (m->err) */
static const char *search(M *m, const PProg *g, const char *q, const char *pp, int anchor, const char **at) {
    if (!g) {
        do {
            m->ncap = 0;
            const char *e = match(m, q, pp);
            if (e || m->err) { *at = q; return e; }
        } while (q++ < m->se && !anchor);
        return NULL;
    }
    m->ncap = g->ncap;
    if (anchor) { *at = q; return pc_match(m, g, q, g->it); }
    for (;; q++) {
        if (g->first >= 0) {
            if (q >= m->se || (q = memchr(q, g->first, (size_t)(m->se - q))) == NULL) return NULL;
        } else if (g->first == -1) {
            while (q < m->se && !(g->bits[(unsigned char)*q] & g->begin)) q++;
            if (q >= m->se) return NULL;
        }
        const char *e = pc_match(m, g, q, g->it);
        if (e) { *at = q; return e; }
        if (q >= m->se) return NULL;
    }
}
static int cap_val(M *m, int i, const char *s, const char *e, SpValue *out) {
    if (i >= m->ncap) {
        if (i != 0) { (void)perr(m, "invalid capture index"); return 1; }
        *out = vstr(m->vm, s, (size_t)(e - s));
        return 0;
    }
    if (m->cl[i] == CAP_POS) { *out = v_int(m->cs[i] - m->s + 1); return 0; }
    if (m->cl[i] == CAP_OPEN) { (void)perr(m, "unfinished capture"); return 1; }
    *out = vstr(m->vm, m->cs[i], (size_t)m->cl[i]);
    return 0;
}
/* every capture (the whole match when there is none); one value stands alone */
static int caps(M *m, const char *s, const char *e, SArray *a, SpValue *ret, int ask) {
    const int n = m->ncap ? m->ncap : 1;
    if (!a && n == 1) return cap_val(m, 0, s, e, ret);
    if (!a && n <= 4) {
        SpValue v[4] = {v_nil(), v_nil(), v_nil(), v_nil()};
        for (int i = 0; i < n; i++) if (cap_val(m, i, s, e, &v[i])) return 1;
        *ret = give(m->vm, v, n, ask);
        return 0;
    }
    if (!a) a = vm_new_array(m->vm, n);
    for (int i = 0; i < n; i++) {
        SpValue v = v_nil();
        if (cap_val(m, i, s, e, &v) || array_push(m->vm, a, v)) return 1;
    }
    *ret = v_obj(T_ARRAY, a);
    return 0;
}
static void m_init(M *m, VM *vm, const SString *s, const SString *p) {
    memset(m, 0, offsetof(M, cs));
    m->vm = vm;
    m->s = s->dp;
    m->se = s->dp + s->len;
    m->pe = p->dp + p->len;
}
/* the plain text of a pattern without magic characters can be looked for as it is */
static int find_plain(const SString *p) {
    for (uint32_t i = 0; i < p->len; i++) if (p->dp[i] == 0 || strchr("^$*+?.([-%", p->dp[i])) return p->dp[i] == 0;
    return 1;
}
int64_t lua_find_pair(VM *vm, int argc, SpValue *argv) {
    int64_t init;
    if (argc < 2 || !is_str(argv[0]) || !is_str(argv[1]) || opt_int(vm, "find", argc, argv, 2, 1, &init)) return -1;
    const SString *const s = AS_STR(argv[0]), *const p = AS_STR(argv[1]);
    if (s->len >= INT32_MAX) return -1;
    if (init < 0) init += (int64_t)s->len + 1;
    if (init < 1) init = 1;
    if (init > (int64_t)s->len + 1) init = (int64_t)s->len + 1;
    if ((argc > 3 && truthy(argv[3])) || find_plain(p)) {
        const int at = find_bytes(s->dp, s->len, p->dp, p->len, (size_t)(init - 1));
        return at < 0 ? 0 : (int64_t)(at + 1) << 32 | (at + (int64_t)p->len);
    }
    SP_NOINIT M m;
    m_init(&m, vm, s, p);
    const char *pp = p->dp, *q = s->dp + init - 1;
    const int anchor = p->len && *pp == '^';
    pp += anchor;
    const char *const e = search(&m, pc_get(vm, AS_STR(argv[1])), q, pp, anchor, &q);
    if (m.err) return -1;
    if (!e) return 0;
    return m.ncap != 0 ? -1 : (int64_t)(q - s->dp + 1) << 32 | (int64_t)(e - s->dp);
}
int64_t lua_match_into(VM *vm, const SpValue *argv, int next, SpValue *res, int max) {
    if (!is_str(argv[0]) || !is_str(argv[1]) || argv[2].type != T_INT) return -1;
    SString *const s = AS_STR(argv[0]), *const p = AS_STR(argv[1]);
    int64_t init = argv[2].as.i;
    if (!next) {
        if (init < 0) init += (int64_t)s->len + 1;
        if (init < 1) init = 1;
        if (init > (int64_t)s->len + 1) init = (int64_t)s->len + 1;
        init--;
    }
    if (next) res[max] = v_int((int64_t)s->len + 1);
    if (init < 0 || init > (int64_t)s->len) return next && init >= 0 ? 0 : -1;
    SP_NOINIT M m;
    m_init(&m, vm, s, p);
    const char *pp = p->dp, *q = s->dp + init;
    const int caret = p->len && *pp == '^', anchor = caret && !next;
    pp += anchor;
    const char *const e = search(&m, caret && next ? NULL : pc_get(vm, p), q, pp, anchor, &q);
    if (m.err) return -1;
    if (!e) return 0;
    const int n = m.ncap ? m.ncap : 1;
    if (n > max) return -1;
    for (int i = 0; i < n; i++) { res[i] = v_nil(); if (cap_val(&m, i, q, e, &res[i]) || res[i].type != T_STRING) return -1; }
    if (next) res[max] = v_int(e - s->dp + (e == q));
    return n;
}
static int find_or_match(VM *vm, const char *fn, int argc, SpValue *argv, SpValue *ret, int find) {
    const int ask = mv_asked(vm);
    SString *s, *p;
    int64_t init;
    if (arg_str(vm, fn, argc, argv, 0, &s) || arg_str(vm, fn, argc, argv, 1, &p) || opt_int(vm, fn, argc, argv, 2, 1, &init)) return 1;
    if (init < 0) init += (int64_t)s->len + 1;
    if (init < 1) init = 1;
    if (init > (int64_t)s->len + 1) init = (int64_t)s->len + 1;
    if (find && ((argc > 3 && truthy(argv[3])) || !memchr(p->dp, '%', p->len))) {
        int plain = argc > 3 && truthy(argv[3]);
        if (!plain) { plain = 1; for (uint32_t i = 0; i < p->len; i++) if (strchr("^$*+?.([-", p->dp[i])) plain = 0; }
        if (plain) {
            const int at = find_bytes(s->dp, s->len, p->dp, p->len, (size_t)(init - 1));
            if (at < 0) return 0;
            const SpValue r[2] = {v_int(at + 1), v_int(at + (int64_t)p->len)};
            *ret = give(vm, r, 2, ask);
            return 0;
        }
    }
    SP_NOINIT M m;
    m_init(&m, vm, s, p);
    const char *pp = p->dp, *q = s->dp + init - 1;
    const int anchor = p->len && *pp == '^';
    pp += anchor;
    const char *const e = search(&m, pc_get(vm, p), q, pp, anchor, &q);
    if (m.err) return 1;
    if (!e) return 0;
    if (!find) return caps(&m, q, e, NULL, ret, ask);
    SpValue r[4] = {v_int(q - s->dp + 1), v_int(e - s->dp), v_nil(), v_nil()};
    if (m.ncap > 2) return caps(&m, q, e, array_from(vm, r, 2), ret, 0);
    for (int i = 0; i < m.ncap; i++) if (cap_val(&m, i, q, e, &r[2 + i])) return 1;
    *ret = give(vm, r, 2 + m.ncap, ask);
    return 0;
}
/* scan(text, pos, line, [kinds, values, lines], names) -> [pos, line]: the plain tokens from pos on - names, keywords, operators, decimal integers, strings
 * without an escape, comments to the end of the line - go to the three lists. It stops at anything else, which the lexer in luafront.sp takes.
 * names: every name, keyword and operator met so far, as [kind, text] */
static int l_scan(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_STRING || argv[1].type != T_INT || argv[2].type != T_INT || argv[3].type != T_ARRAY || argv[4].type != T_TABLE || AS_ARRAY(argv[3])->len != 3)
        return vm_set_error(vm, E_TYPE, "scan: bad argument");
    const SString *src = AS_STR(argv[0]);
    const char *const s = src->dp;
    const int64_t n = (int64_t)src->len;
    int64_t i = argv[1].as.i, line = argv[2].as.i;
    SArray *out[3];
    for (int k = 0; k < 3; k++) {
        const SpValue o = array_get(AS_ARRAY(argv[3]), k);
        if (o.type != T_ARRAY) return vm_set_error(vm, E_TYPE, "scan: bad argument");
        out[k] = AS_ARRAY(o);
    }
    STable *const names = AS_TABLE(argv[4]);
    SpValue kname = v_nil(), knum = v_nil(), kstr = v_nil();
    if (!table_get_str(names, " name", 5, &kname) || !table_get_str(names, " num", 4, &knum) || !table_get_str(names, " str", 4, &kstr)) return vm_set_error(vm, E_TYPE, "scan: bad argument");
    while (i >= 0 && i < n) {
        const unsigned char c = (unsigned char)s[i];
        int64_t e = i + 1;
        if (c == '\n') { line++; i++; continue; }
        if (c == ' ' || (c >= 9 && c <= 13)) { i++; continue; }
        const unsigned char d = e < n ? (unsigned char)s[e] : 0;
        SpValue kind = kname, val = v_nil();
        if (isalpha(c) || c == '_') {
            while (e < n && (isalnum((unsigned char)s[e]) || s[e] == '_')) e++;
            if (e < n && (unsigned char)s[e] >= 128) break;
            if (table_get_str(names, s + i, (size_t)(e - i), &val)) kind = val.type == T_STRING ? kname : val;
            if (val.type != T_STRING) {
                const int word = val.type != T_NIL;
                val = v_obj(T_STRING, vm_new_string(vm, s + i, (size_t)(e - i)));
                if (word) kind = val; else (void)table_set(vm, names, val, val);
            }
        } else if (isdigit(c)) {
            while (e < n && isdigit((unsigned char)s[e])) e++;
            if (e - i > 15 || (e < n && (isalnum((unsigned char)s[e]) || s[e] == '.' || s[e] == '_' || (unsigned char)s[e] >= 128)) || (c == '0' && e - i > 1)) break;
            kind = knum;
            val = v_obj(T_STRING, vm_new_string(vm, s + i, (size_t)(e - i)));
        } else if (c == '"' || c == '\'') {
            while (e < n && s[e] != (char)c && s[e] != '\\' && s[e] != '\n') e++;
            if (e >= n || s[e] != (char)c) break;
            kind = kstr;
            val = v_obj(T_STRING, vm_new_string(vm, s + i + 1, (size_t)(e - i - 1)));
            e++;
        } else {
            if (c == '-' && d == '-') {
                if (i + 2 < n && s[i + 2] == '[') break;
                const char *q = memchr(s + i, '\n', (size_t)(n - i));
                i = q ? q - s : n;
                continue;
            }
            if (c >= 128 || !strchr("+-*/%^#=<>~(){}[];:,.", c) || c == 0) break;
            if (c == '[' && (d == '[' || d == '=')) break;
            if (c == '.' && isdigit(d)) break;
            if (c == '.' && d == '.') e = i + 2 < n && s[i + 2] == '.' ? i + 3 : i + 2;
            else if ((c == '=' || c == '~' || c == '<' || c == '>') && d == '=') e++;
            else if (c == ':' && d == ':') e++;
            else if (c == '~') break;
            if (!table_get_str(names, s + i, (size_t)(e - i), &val) || val.type != T_STRING) {
                val = v_obj(T_STRING, vm_new_string(vm, s + i, (size_t)(e - i)));
                (void)table_set(vm, names, val, val);
            }
            kind = val;
        }
        array_push(vm, out[0], kind);
        array_push(vm, out[1], val);
        array_push(vm, out[2], v_int(line));
        i = e;
    }
    const SpValue r[2] = {v_int(i), v_int(line)};
    *ret = v_obj(T_ARRAY, array_from(vm, r, 2));
    return 0;
}
static int l_find(VM *vm, int argc, SpValue *argv, SpValue *ret) { return find_or_match(vm, "find", argc, argv, ret, 1); }
static int l_match(VM *vm, int argc, SpValue *argv, SpValue *ret) { return find_or_match(vm, "match", argc, argv, ret, 0); }
/* gnext([s, pattern, position]) -> the next match of gmatch, nil at the end */
/* gstate(s, p): what gnext goes on from, nil when one of them is no text */
static int l_gstate(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (!is_text(argv[0]) || !is_text(argv[1])) return 0;
    SpValue v[3] = {argv[0], argv[1], v_int(0)};
    for (int i = 0; i < 2; i++) if (is_num(v[i])) v[i] = num_str(vm, v[i]);
    *ret = v_obj(T_ARRAY, array_from(vm, v, 3));
    return 0;
}
static int l_gnext(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    SArray *st = AS_ARRAY(argv[0]);
    if (argv[0].type != T_ARRAY || st->len != 3) return vm_set_error(vm, E_TYPE, "gnext needs a state");
    SpValue v[2] = {array_get(st, 0), array_get(st, 1)};
    const SpValue pos = array_get(st, 2);
    SString *s, *p;
    if (arg_str(vm, "gmatch", 2, v, 0, &s) || arg_str(vm, "gmatch", 2, v, 1, &p)) return 1;
    SP_NOINIT M m;
    m_init(&m, vm, s, p);
    const char *q = s->dp + pos.as.i;
    if (q <= m.se) {
        const char *const e = search(&m, p->len && p->dp[0] == '^' ? NULL : pc_get(vm, p), q, p->dp, 0, &q);   /* a ^ is a character here */
        if (m.err) return 1;
        if (e) {
            if (caps(&m, q, e, NULL, ret, 0)) return 1;
            array_set(vm, st, 2, v_int(e - s->dp + (e == q)));
            return 0;
        }
    }
    array_set(vm, st, 2, v_int((int64_t)s->len + 1));
    return 0;
}
static int l_gsub(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const int ask = mv_asked(vm);
    if (__builtin_expect(vm->late_err, 0)) { vm->late_err = 0; return 1; }   /* this very call ran in compiled code (jh_luacall) */
    SString *s, *p, *r = NULL;
    int64_t max, n = 0;
    if (arg_str(vm, "gsub", argc, argv, 0, &s) || arg_str(vm, "gsub", argc, argv, 1, &p) || opt_int(vm, "gsub", argc, argv, 3, INT64_MAX, &max)) return 1;
    const SpValue by = argc > 2 ? argv[2] : v_nil();
    if (by.type != T_TABLE && by.type != T_FUNCTION && arg_str(vm, "gsub", argc, argv, 2, &r)) return badarg(vm, "gsub", 3, "string/function/table", by);
    if (by.type == T_FUNCTION && vm->in_pure) return 1;
    SP_NOINIT char room[256];
    Buf b = {.p = room, .cap = sizeof room, .own = room};
    SpValue res[2] = {v_nil(), v_nil()};
    SP_NOINIT M m;
    m_init(&m, vm, s, p);
    const char *pp = p->dp, *q = s->dp;
    const int anchor = p->len && *pp == '^';
    pp += anchor;
    const int whole = r != NULL && !memchr(r->dp, '%', r->len);   /* the replacement is put as it is */
    while (n < max) {
        const char *q0 = q, *e = search(&m, pc_get(vm, p), q, pp, anchor, &q);   /* (a function called for a match may use other patterns) */
        if (m.err) goto fail;
        if (!e) { q = q0; break; }
        if (q > q0) put(&b, q0, (size_t)(q - q0));
        {
            n++;
            SpValue v = v_nil();
            if (whole) put(&b, r->dp, r->len);
            else if (r) {
                for (uint32_t i = 0; i < r->len; i++) {
                    if (r->dp[i] != '%') { put(&b, r->dp + i, 1); continue; }
                    i++;
                    const char c = i < r->len ? r->dp[i] : 0;
                    if (c == '0') put(&b, q, (size_t)(e - q));
                    else if (isdigit((unsigned char)c)) {
                        if (cap_val(&m, c - '1', q, e, &v)) goto fail;
                        if (is_num(v)) v = num_str(vm, v);
                        put(&b, AS_STR(v)->dp, AS_STR(v)->len);
                    } else if (c == '%') put(&b, "%", 1);
                    else if (i < r->len) put(&b, &c, 1);
                }
            } else {
                if (by.type == T_TABLE) {
                    SpValue k[2] = {by, v_nil()};
                    if (cap_val(&m, 0, q, e, &k[1])) goto fail;
                    int found = 0;
                    if (table_get(vm, AS_TABLE(by), k[1], &v, &found) || (!found && miss_in(vm, k, &v, 0))) goto fail;
                } else {
                    SP_NOINIT SpValue av[MAXCAP];
                    const int nc = m.ncap ? m.ncap : 1;
                    for (int i = 0; i < nc; i++) if (cap_val(&m, i, q, e, &av[i])) goto fail;
                    if (vm_call(vm, by, nc, av, &v)) goto fail;   /* the string and the pattern are arguments: they stay alive and never move */
                    v = one(v);
                }
                if (!truthy(v)) put(&b, q, (size_t)(e - q));
                else if (is_text(v)) {
                    SP_NOINIT char nb[96];
                    if (is_str(v)) put(&b, AS_STR(v)->dp, AS_STR(v)->len);
                    else put(&b, nb, num_text(v, nb));
                } else { (void)vm_set_error(vm, E_TYPE, "invalid replacement value (a %s)", lname(v)); goto fail; }
            }
        }
        if (e > q) q = e;
        else if (q < m.se) { put(&b, q, 1); q++; }
        else break;
        if (anchor) break;
    }
    if (q < m.se) put(&b, q, (size_t)(m.se - q));
    res[1] = v_int(n);
    if (finish(vm, &b, &res[0])) return 1;
    *ret = give(vm, res, 2, ask);
    return 0;
fail:
    if (b.p != b.own) free(b.p);
    return 1;
}
static double pow10_of(int n) {
    static const double t[23] = {1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
    return t[n];
}
/* LuaJIT rounds a number that lies exactly between two texts away from zero, C's printf to the even digit: such a number, a hair larger */
static double off_tie(double v, const char *spec, char c, int *up) {
    const char *dot = strchr(spec, '.');
    int p = dot ? atoi(dot + 1) : 6;
    const double a = fabs(v);
    const int fixed = c == 'f' || c == 'F';
    if (!isfinite(v) || a <= 0.0) return v;
    if (!fixed) {
        if (c == 'g' || c == 'G') p = p > 0 ? p - 1 : 0;
        else if (c != 'e' && c != 'E') return v;
    }
    const double size = floor(log10(a));
    const int shift = fixed ? p : p - (int)size;
    if (shift >= -22 && shift <= 22) {      /* most are nowhere near */
        const double y = shift >= 0 ? a * pow10_of(shift) : a / pow10_of(-shift), r = y - floor(y);
        if (y < 1e14 && (r < 0.49 || r > 0.51)) return v;
    }
    SP_NOINIT char b[560];
    const int more = 30, n = snprintf(b, sizeof b, fixed ? "%.*f" : "%.*e", (p & 127) + more, a);
    if (n <= 0 || n >= (int)sizeof b) return v;
    const char *e = fixed ? NULL : strchr(b, 'e'), *t = (e ? e : b + n) - more;
    if (t[0] != '5' || strspn(t + 1, "0") < (size_t)more - 1) return v;
    const double w = nextafter(a, INFINITY), step = fixed ? pow(10.0, -p) : pow(10.0, size - p);
    if (w - a < step * 0.4) return v > 0.0 ? w : -w;
    *up = 1;      /* the next number is too far away: printf itself is to round up */
    return v;
}
/* the plain cases of %d and %.nf at s (behind the %): how many characters of the format were used, 0 = none of them */
static uint32_t fmt_plain(Buf *b, const char *s, uint32_t n, SpValue v) {
    int left = 0, zero = 0, sign = 0, w = 0, p = -1;
    uint32_t i = 0;
    char t[48];
    size_t k = 0;
    for (; i < n; i++) {
        if (s[i] == '-') left = 1;
        else if (s[i] == '0') zero = 1;
        else if (s[i] == '+') sign = '+';
        else if (s[i] == ' ') sign = sign ? sign : ' ';
        else break;
    }
    for (int d = 0; i < n && isdigit((unsigned char)s[i]); i++) { w = w * 10 + (s[i] - '0'); if (++d > 2) return 0; }
    if (i < n && s[i] == '.') {
        int d = 0;
        for (i++, p = 0; i < n && isdigit((unsigned char)s[i]); i++) { p = p * 10 + (s[i] - '0'); if (++d > 2) return 0; }
    }
    if (i >= n || i > 11) return 0;
    if (s[i] == 'd') {
        if (p >= 0) return 0;
        int64_t iv;
        if (v.type == T_INT) iv = v.as.i;
        else if (v.type != T_FLOAT || !dbl_int(v.as.f, &iv)) return 0;
        if (iv < 0) sign = '-';
        if (iv == INT64_MIN) return 0;
        k = sp_fmt_int(t, iv < 0 ? -iv : iv);
    } else if (s[i] == 'x' || s[i] == 'X') {
        if (p >= 0 || sign || v.type != T_INT) return 0;
        const char *const dg = s[i] == 'x' ? "0123456789abcdef" : "0123456789ABCDEF";
        uint64_t u = (uint64_t)v.as.i;
        k = 1;
        for (uint64_t q = u >> 4; q != 0U; q >>= 4) k++;
        for (size_t j = k; j-- > 0; u >>= 4) t[j] = dg[u & 15U];
    } else if (s[i] == 'f') {
        if (v.type != T_INT && v.type != T_FLOAT) return 0;
        const double d = dbl(v);
        if (signbit(d)) sign = '-';
        k = fmt_fixed(t, fabs(d), p < 0 ? 6 : p, 1);
        if (k == 0) return 0;
    } else if (s[i] == 'g') {
        if (v.type != T_INT && v.type != T_FLOAT) return 0;
        const double d = dbl(v);
        if (signbit(d)) sign = '-';
        k = fmt_general(t, fabs(d), p < 0 ? 6 : p == 0 ? 1 : p);
        if (k == 0) return 0;
    } else return 0;
    const size_t have = k + (sign != 0), pad = (size_t)w > have ? (size_t)w - have : 0;
    static const char blanks[] = "                                                                                                    ",
                      zeros[] = "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
    const char sc = (char)sign;
    if (pad && !left && !zero) put(b, blanks, pad);
    if (sign) put(b, &sc, 1);
    if (pad && !left && zero) put(b, zeros, pad);
    put(b, t, k);
    if (pad && left) put(b, blanks, pad);
    return i + 1U;
}
static int l_format(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SString *f;
    if (arg_str(vm, "format", argc, argv, 0, &f)) return 1;
    SP_NOINIT char room[256];
    Buf b = {.p = room, .cap = sizeof room, .own = room};
    int a = 0;
    for (uint32_t i = 0; i < f->len; i++) {
        if (f->dp[i] != '%') {
            uint32_t j = i;
            while (j < f->len && f->dp[j] != '%') j++;
            put(&b, f->dp + i, j - i);
            i = j - 1U;
            continue;
        }
        if (++i >= f->len) { (void)vm_set_error(vm, E_VALUE, "invalid option '%%' to 'format'"); goto fail; }
        if (f->dp[i] == '%') { put(&b, "%", 1); continue; }
        if (f->dp[i] == 's' && a + 1 < argc && is_str(argv[a + 1])) { a++; put(&b, AS_STR(argv[a])->dp, AS_STR(argv[a])->len); continue; }
        if (a + 1 < argc) {
            const uint32_t used = fmt_plain(&b, f->dp + i, f->len - i, argv[a + 1]);
            if (used != 0U) { a++; i += used - 1U; continue; }
        }
        char spec[40], out[512];
        size_t sn = 1;
        spec[0] = '%';
        while (i < f->len && strchr("-+ #0123456789.", f->dp[i]) && f->dp[i] && sn < 12) spec[sn++] = f->dp[i++];
        const char c = i < f->len ? f->dp[i] : 0;
        int digits = 0, w = 0;   /* at most two digits of width and of precision, as in Lua: the result fits */
        for (size_t k = 1; k < sn; k++) { if (isdigit((unsigned char)spec[k]) && (digits || spec[k] != '0' || w)) digits++; else digits = 0; if (digits > w) w = digits; }
        if (w > 2) { (void)vm_set_error(vm, E_VALUE, "invalid format (width or precision too long)"); goto fail; }
        a++;
        const SpValue v = a < argc ? argv[a] : v_nil();
        if (a >= argc) { (void)vm_set_error(vm, E_TYPE, "bad argument #%d to 'format' (no value)", a + 1); goto fail; }
        SpValue x = v_nil();
        int n = 0;
        switch (c) {
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': case 'c': {
            int64_t iv = 0;
            if (!to_num(v, &x)) { (void)badarg(vm, "format", a + 1, "number", v); goto fail; }
            if (x.type == T_INT) iv = x.as.i;
            else if (!dbl_int(x.as.f, &iv)) iv = INT64_MIN;
            if (c == 'c') { const char ch = (char)iv; put(&b, &ch, 1); break; }
            spec[sn++] = 'l'; spec[sn++] = 'l'; spec[sn++] = c; spec[sn] = 0;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
            n = snprintf(out, sizeof out, spec, (long long)iv);
            put(&b, out, (size_t)n);
            break;
        }
        case 'e': case 'E': case 'f': case 'F': case 'g': case 'G': case 'a': case 'A':
            if (!to_num(v, &x)) { (void)badarg(vm, "format", a + 1, "number", v); goto fail; }
            spec[sn++] = c; spec[sn] = 0;
            {
                int up = 0;
                const double d = off_tie(dbl(x), spec, c, &up);
#ifdef FE_UPWARD
                if (up) (void)fesetround(d > 0.0 ? FE_UPWARD : FE_DOWNWARD);
                n = snprintf(out, sizeof out, spec, d);
                if (up) (void)fesetround(FE_TONEAREST);
#else   /* WebAssembly has one rounding mode: the next number away from zero is past the tie */
                n = snprintf(out, sizeof out, spec, up ? nextafter(d, d > 0.0 ? HUGE_VAL : -HUGE_VAL) : d);
#endif
            }
            put(&b, out, (size_t)n);
            break;
        case 's': {
            SpValue t = v_nil();
            if (tostr(vm, v, &t)) goto fail;
            const SString *ts = AS_STR(t);
            if (sn == 1 || (ts->len >= 100 && !memchr(spec, '.', sn))) { put(&b, ts->dp, ts->len); break; }
            SP_NOINIT char tb[512];
            const size_t tl = ts->len < sizeof tb - 1 ? ts->len : sizeof tb - 1;
            memcpy(tb, ts->dp, tl);
            tb[tl] = 0;
            spec[sn++] = 's'; spec[sn] = 0;
            n = snprintf(out, sizeof out, spec, tb);
#pragma GCC diagnostic pop
            put(&b, out, (size_t)n < sizeof out ? (size_t)n : sizeof out - 1);
            break;
        }
        case 'q': {
            SpValue t = v_nil();
            if (tostr(vm, v, &t)) goto fail;
            put(&b, "\"", 1);
            for (uint32_t k = 0; k < AS_STR(t)->len; k++) {
                const char ch = AS_STR(t)->dp[k];
                if (ch == '"' || ch == '\\' || ch == '\n') put(&b, "\\", 1);
                if (ch != '\n' && ((unsigned char)ch < 32 || ch == 127)) {      /* as LuaJIT writes them */
                    const int digit = k + 1 < AS_STR(t)->len && isdigit((unsigned char)AS_STR(t)->dp[k + 1]);
                    char d[8];
                    put(&b, d, (size_t)snprintf(d, sizeof d, digit ? "\\%03d" : "\\%d", ch));
                } else put(&b, &ch, 1);
            }
            put(&b, "\"", 1);
            break;
        }
        default: (void)vm_set_error(vm, E_VALUE, "invalid option '%%%c' to 'format'", c ? c : ' '); goto fail;
        }
    }
    return finish(vm, &b, ret);
fail:
    if (b.p != b.own) free(b.p);
    return 1;
}

/* ---- modules compiled while the program runs ---------------------------------------------------------------------------- */
/* enable(strings): Lua code runs from now on; `strings` holds the methods of string values */
static int l_enable(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    STable *t;
    if (arg_tab(vm, "enable", argc, argv, 0, &t)) return 1;
    for (int i = 0; i < MM_N; i++) if (!vm->lua_names[i]) vm->lua_names[i] = AS_STR(vm_perm_string(vm, mm_text[i], strlen(mm_text[i])));
    vm->lua = 1;
    vm->lua_str = t;
    sp_lua_numbers = 1;
    if (!vm->lua_globals) vm->lua_globals = vm_new_table(vm, 0);
    *ret = v_obj(T_TABLE, vm->lua_globals);
    return 0;
}
static int l_globals(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)argv;
    if (!vm->lua_globals) return vm_set_error(vm, E_RUNTIME, "Lua is not enabled");
    *ret = v_obj(T_TABLE, vm->lua_globals);
    return 0;
}
/* ---- the utf8 library of Lua 5.3 -------------------------------------------------------------------------------------- */
/* the character at s (n bytes left): its length, 0 if it is malformed */
static int64_t u8_read(const uint8_t *s, int64_t n, int64_t *cp) {
    static const uint32_t least[] = {0, 0, 0x80, 0x800, 0x10000};
    const int len = s[0] < 0x80 ? 1 : s[0] < 0xC0 ? 0 : s[0] < 0xE0 ? 2 : s[0] < 0xF0 ? 3 : s[0] < 0xF8 ? 4 : 0;
    if (!len || len > n) return 0;
    uint32_t c = len == 1 ? s[0] : s[0] & (0x7FU >> len);
    for (int k = 1; k < len; k++) {
        if ((s[k] & 0xC0) != 0x80) return 0;
        c = c << 6 | (s[k] & 0x3FU);
    }
    if (c < least[len] || c > 0x10FFFF) return 0;
    *cp = c;
    return len;
}
static int u8_cont(const SString *s, int64_t i) { return i < (int64_t)s->len && ((uint8_t)s->dp[i] & 0xC0) == 0x80; }
static int u8_int(VM *vm, const char *fn, int argc, SpValue *argv, int i, int64_t dflt, int needed, int64_t *out) {
    SpValue v = i < argc ? argv[i] : v_nil(), r = v_nil();
    if (v.type == T_NIL && !needed) { *out = dflt; return 0; }
    if (is_str(v)) { if (l_tonumber(vm, 1, &v, &r)) return 1; v = r.type == T_NIL ? v : r; }
    if (!is_num(v)) return badarg(vm, fn, i + 1, "number", v);
    *out = v.type == T_INT ? v.as.i : v.as.f > -9e18 && v.as.f < 9e18 ? (int64_t)v.as.f : 0;
    return 0;
}
static int u8_str(VM *vm, const char *fn, SpValue *argv, SString **out) {
    if (is_num(argv[0])) argv[0] = num_str(vm, argv[0]);
    if (!is_str(argv[0])) return badarg(vm, fn, 1, "string", argv[0]);
    *out = AS_STR(argv[0]);
    return 0;
}
static int64_t u8_pos(int64_t p, int64_t n) { return p >= 0 ? p : -p > n ? 0 : n + p + 1; }
static int u8_bad(VM *vm, const char *fn, int i, const char *what) { return vm_set_error(vm, E_RUNTIME, "bad argument #%d to '%s' (%s)", i, fn, what); }
static int l_u8len(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SString *s;
    int64_t i, j, n = 0, cp;
    if (u8_str(vm, "len", argv, &s) || u8_int(vm, "len", argc, argv, 1, 1, 0, &i) || u8_int(vm, "len", argc, argv, 2, -1, 0, &j)) return 1;
    const int64_t len = (int64_t)s->len;
    i = u8_pos(i, len); j = u8_pos(j, len);
    if (i < 1 || i - 1 > len) return u8_bad(vm, "len", 2, "initial position out of string");
    if (j > len) return u8_bad(vm, "len", 3, "final position out of string");
    for (i--; i < j; n++) {
        const int64_t k = u8_read((const uint8_t *)s->dp + i, len - i, &cp);
        if (!k) {
            SArray *a = vm_new_array(vm, 2);
            *ret = v_obj(T_ARRAY, a);
            return array_push(vm, a, v_nil()) || array_push(vm, a, v_int(i + 1));
        }
        i += k;
    }
    *ret = v_int(n);
    return 0;
}
static int l_u8codepoint(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SString *s;
    int64_t i, j, cp = 0;
    if (u8_str(vm, "codepoint", argv, &s) || u8_int(vm, "codepoint", argc, argv, 1, 1, 0, &i)) return 1;
    const int64_t len = (int64_t)s->len;
    i = u8_pos(i, len);
    if (u8_int(vm, "codepoint", argc, argv, 2, i, 0, &j)) return 1;
    j = u8_pos(j, len);
    if (i < 1) return u8_bad(vm, "codepoint", 2, "out of range");
    if (j > len) return u8_bad(vm, "codepoint", 3, "out of range");
    SArray *a = NULL;
    if (i != j) { a = vm_new_array(vm, 4); *ret = v_obj(T_ARRAY, a); }
    for (i--; i < j;) {
        const int64_t k = u8_read((const uint8_t *)s->dp + i, len - i, &cp);
        if (!k) return vm_set_error(vm, E_RUNTIME, "invalid UTF-8 code");
        i += k;
        if (!a) *ret = v_int(cp);
        else if (array_push(vm, a, v_int(cp))) return 1;
    }
    return 0;
}
static int l_u8char(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    char small[64] = {0}, *b = argc <= 16 ? small : malloc((size_t)argc * 4U);
    size_t n = 0;
    if (!b) return vm_set_error(vm, E_MEMORY, "out of memory");
    for (int i = 0; i < argc; i++) {
        int64_t c;
        const int bad = u8_int(vm, "char", argc, argv, i, 0, 1, &c);
        if (bad || c < 0 || c > 0x10FFFF) {
            if (b != small) free(b);
            return bad ? 1 : u8_bad(vm, "char", i + 1, "value out of range");
        }
        if (c < 0x80) b[n++] = (char)c;
        else {
            const int k = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
            b[n++] = (char)((0xF00 >> k & 0xFF) | (c >> (6 * (k - 1))));
            for (int q = k - 2; q >= 0; q--) b[n++] = (char)(0x80 | (c >> (6 * q) & 0x3F));
        }
    }
    *ret = vstr(vm, b, n);
    if (b != small) free(b);
    return 0;
}
static int l_u8offset(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SString *s;
    int64_t n, i;
    if (u8_str(vm, "offset", argv, &s) || u8_int(vm, "offset", argc, argv, 1, 0, 1, &n)) return 1;
    const int64_t len = (int64_t)s->len;
    if (u8_int(vm, "offset", argc, argv, 2, n >= 0 ? 1 : len + 1, 0, &i)) return 1;
    i = u8_pos(i, len);
    if (i < 1 || i - 1 > len) return u8_bad(vm, "offset", 3, "position out of range");
    i--;
    if (n == 0) while (i > 0 && u8_cont(s, i)) i--;
    else {
        if (u8_cont(s, i)) return vm_set_error(vm, E_RUNTIME, "initial position is a continuation byte");
        for (; n < 0 && i > 0; n++) do i--; while (i > 0 && u8_cont(s, i));
        if (n > 0) for (n--; n > 0 && i < len; n--) do i++; while (u8_cont(s, i));
    }
    *ret = n == 0 ? v_int(i + 1) : v_nil();
    return 0;
}
/* the step of `for p, c in utf8.codes(s)` */
static int l_u8next(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SString *s;
    int64_t i, cp = 0;
    if (u8_str(vm, "codes", argv, &s) || u8_int(vm, "codes", argc, argv, 1, 0, 0, &i)) return 1;
    const int64_t len = (int64_t)s->len;
    if (i > 0) while (u8_cont(s, i)) i++;
    if (i < 0) i = 0;
    if (i >= len) return 0;
    const int64_t k = u8_read((const uint8_t *)s->dp + i, len - i, &cp);
    if (!k || u8_cont(s, i + k)) return vm_set_error(vm, E_RUNTIME, "invalid UTF-8 code");
    SArray *a = vm_new_array(vm, 2);
    *ret = v_obj(T_ARRAY, a);
    return array_push(vm, a, v_int(i + 1)) || array_push(vm, a, v_int(cp));
}
static int l_put(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; (void)ret; vm->lua_put = argv[0]; return 0; }

__attribute__((noinline)) static int guarded(Front *F, VM *vm, char *src, size_t n, const char *name, const char *path) {
    if (setjmp(F->jb) == 0) { load_extra_module(F, vm, vm->prog, src, n, name, path); return 0; }
    return 1;
}
/* load(source, module name, file name for traces, lines): compiles Sprint source and runs it; what it handed to put().
 * lines[i] is the line of the original file that generated line i + 1 came from */
static int l_load(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (vm->in_pure) return 1;
    if (!is_str(argv[0]) || !is_str(argv[1]) || !is_str(argv[2]) || argv[3].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "load(source, name, path, lines)");
    Program *pg = vm->prog;
    const SString *s = AS_STR(argv[0]);
    char name[128], path[256];
    const SString *ns = AS_STR(argv[1]), *ps = AS_STR(argv[2]);
    if (ns->len >= sizeof name || ps->len >= sizeof path) return vm_set_error(vm, E_VALUE, "load: name too long");
    memcpy(name, ns->dp, ns->len);
    name[ns->len] = 0;
    memcpy(path, ps->dp, ps->len);
    path[ps->len] = 0;
    char *src = malloc((size_t)s->len + 1U);
    if (!src) return vm_set_error(vm, E_MEMORY, "out of memory");
    memcpy(src, s->dp, s->len);
    src[s->len] = 0;
    const int m0 = pg->nmods, p0 = pg->nprotos, l0 = pg->nlinks, s0 = pg->nslots;
    Front F;
    memset(&F, 0, sizeof F);
    const SArray *map = AS_ARRAY(argv[3]);
    if (guarded(&F, vm, src, s->len, name, path)) {
        front_done(&F);
        const int l = F.diag.line;
        const SpValue v = l >= 1 && l <= map->len ? array_get(map, l - 1) : v_int(l);
        return vm_set_error(vm, E_PARSE, "%s:%lld: %.300s", path, (long long)(v.type == T_INT ? v.as.i : l), F.diag.msg);
    }
    front_done(&F);
    for (int i = p0; i < pg->nprotos; i++) {
        Proto *p = pg->protos[i];
        if (pg->mods[p->mod].entry_proto != i && strcmp(pg->mods[p->mod].name, name) != 0) continue;   /* a Sprint module the code imported */
        const size_t nl = p->name ? strlen(p->name) : 0U;
        p->lua = nl > 2U && strcmp(p->name + nl - 2U, "_m") == 0 ? 1 : nl > 2U && strcmp(p->name + nl - 2U, "_b") == 0 ? 3 : 2;   /* 2: it returns one value, never a list of several; 3: true or false */
        for (int k = 0; k < p->nlines; k++) {
            const int l = p->lines[k].line;
            if (l >= 1 && l <= map->len && array_get(map, l - 1).type == T_INT) { p->lines[k].line = (int)array_get(map, l - 1).as.i; p->lines[k].col = 1; }
        }
    }
    vm->lua_put = v_nil();
    if (vm_run_new_modules(vm, pg, m0, p0, l0, s0)) return 1;
    *ret = vm->lua_put;
    vm->lua_put = v_nil();
    return 0;
}

const NativeDesc lib_lua_fns[] = {
    /* compiled code may call everything up to `sort`: a failing call has changed nothing */
    {"miss", 2, 2, l_miss}, {"one", 1, 1, l_one}, {"cat", 1, -1, l_cat}, {"eq", 2, 2, l_eq}, {"size", 1, 1, l_len}, {"nth", 2, 2, l_nth}, {"mv", 1, 1, l_mv}, {"vals", 1, 1, l_vals}, {"ok", 1, 1, l_ok},
    {"insert", 2, 3, l_insert}, {"remove", 1, 2, l_remove}, {"unpack", 1, 3, l_unpack}, {"concat", 1, 4, l_concat},
    {"ext", 3, 3, l_ext}, {"join", 1, -1, l_join}, {"arr", 1, 1, l_arr}, {"select", 2, 2, l_select}, {"pick", 2, 2, l_pick}, 
    {"next", 1, 2, l_next}, {"inext", 2, 2, l_inext}, {"known", 3, 3, l_known}, {"pairs", 1, 1, l_pairs}, {"ipairs", 1, 1, l_ipairs},
    {"rawget", 2, 2, l_rawget}, {"rawset", 3, 3, l_rawset}, {"rawequal", 2, 2, l_rawequal}, {"setmetatable", 2, 2, l_setmeta}, {"getmetatable", 1, 1, l_getmeta},
    {"type", 1, 1, l_type}, {"tostring", 1, 1, l_tostring}, {"tonumber", 1, 2, l_tonumber}, {"errval", 1, 1, l_errval},
    {"ifloor", 1, 1, l_floor}, {"iceil", 1, 1, l_ceil}, {"fmod", 2, 2, l_fmod}, {"random", 0, -1, l_random}, {"randomseed", 0, -1, l_randomseed},
    {"band", 1, -1, l_band}, {"bor", 1, -1, l_bor}, {"bxor", 1, -1, l_bxor}, {"bnot", 1, 1, l_bnot}, {"tobit", 1, 1, l_tobit}, {"bswap", 1, 1, l_bswap},
    {"lshift", 2, 2, l_lshift}, {"rshift", 2, 2, l_rshift}, {"arshift", 2, 2, l_arshift}, {"rol", 2, 2, l_rol}, {"ror", 2, 2, l_ror}, {"tohex", 1, 2, l_tohex},
    {"sub", 2, 3, l_sub}, {"byte", 1, 3, l_byte}, {"char", 0, -1, l_char}, {"upper", 1, 1, l_upper}, {"lower", 1, 1, l_lower}, {"reverse", 1, 1, l_reverse},
    {"rep", 2, 3, l_rep}, {"scan", 5, 5, l_scan}, {"hex", 1, 1, l_hex}, {"find", 2, 4, l_find}, {"match", 2, 3, l_match}, {"gnext", 1, 1, l_gnext}, {"gstate", 2, 2, l_gstate}, {"gsub", 3, 4, l_gsub}, {"format", 1, -1, l_format},
    {"abs", 0, -1, l_mabs}, {"sqrt", 0, -1, l_msqrt}, {"sin", 0, -1, l_msin}, {"cos", 0, -1, l_mcos}, {"tan", 0, -1, l_mtan}, {"asin", 0, -1, l_masin}, {"acos", 0, -1, l_macos}, {"atan", 0, -1, l_matan}, {"exp", 0, -1, l_mexp}, {"log", 0, -1, l_mlog}, {"log10", 0, -1, l_mlog10}, {"sinh", 0, -1, l_msinh}, {"cosh", 0, -1, l_mcosh}, {"tanh", 0, -1, l_mtanh}, {"atan2", 0, -1, l_matan2}, {"deg", 0, -1, l_mdeg}, {"rad", 0, -1, l_mrad}, {"pow", 0, -1, l_mpow}, {"ldexp", 0, -1, l_mldexp}, {"frexp", 0, -1, l_mfrexp}, {"modf", 0, -1, l_mmodf}, {"max", 0, -1, l_mmax}, {"min", 0, -1, l_mmin}, {"len", 0, -1, l_slen},
    {"u8len", 1, 3, l_u8len}, {"u8codepoint", 1, 3, l_u8codepoint}, {"u8char", 0, -1, l_u8char}, {"u8offset", 1, 3, l_u8offset}, {"u8next", 1, 2, l_u8next},
    {"cocreate", 1, 1, l_cocreate}, {"costatus", 0, 1, l_costatus}, {"sort", 1, 2, l_sort},
    {"resume", 1, -1, l_coresume}, {"yield", 0, -1, l_coyield}, {"cogo", 2, 2, l_cogo}, {"wrapped", 1, 1, l_wrapped}, {"copass", 1, 1, l_copass},
    {"fail", 0, 2, l_fail}, {"where", 0, 1, l_where}, {"enable", 1, 1, l_enable}, {"globals", 0, 0, l_globals}, {"put", 1, 1, l_put}, {"load", 4, 4, l_load},
    {NULL, 0, 0, NULL}};
int lua_pure_native(const NativeDesc *d) {
    if (d < lib_lua_fns || d >= lib_lua_fns + sizeof lib_lua_fns / sizeof *lib_lua_fns) return 0;
    static ptrdiff_t end;   /* (compiled code asks at every call of a function it does not know) */
    if (end == 0) { ptrdiff_t n = 0; while (lib_lua_fns[n].fn != l_sort) n++; end = n + 1; }
    return d - lib_lua_fns < end;
}
int lua_co_yields(const NativeDesc *d) { return d->fn == l_coyield; }
int lua_co_native(const NativeDesc *d) { return d->fn == l_coresume || d->fn == l_cogo; }
int lua_trace_native(const NativeDesc *d) {
    static const struct { NativeFn fn; int as; } known[] = {
        {l_ext, 28}, {l_getmeta, 29}, {l_one, 1}, {l_len, 2}, {l_floor, 3}, {l_miss, 4}, {l_nth, 5}, {l_byte, 6}, {l_sub, 7}, {l_ipairs, 8}, {l_char, -1}, {l_band, 10}, {l_bor, 11}, {l_bxor, 12}, {l_lshift, 13}, {l_rshift, 14}, {l_arshift, 15},
        {l_rol, 16}, {l_ror, 17}, {l_bnot, 18}, {l_tobit, 19}, {l_setmeta, 20}, {l_mv, 21}, {l_eq, 22}, {l_pick, 23}, {l_insert, 24}, {l_type, 25}, {l_cat, -2}, {l_next, 26}, {l_random, -3}, {love_random, -3}, {l_rawget, 27}};
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) if (d->fn == known[i].fn) return known[i].as;
    return 0;
}
int lua_calls_back(const NativeDesc *d, int argc, const SpValue *argv) { return d->fn == l_gsub && argc > 2 && (argv == NULL || argv[2].type == T_FUNCTION); }
int lua_many(const NativeDesc *d) {
    static const NativeFn fns[] = {l_find, l_match, l_gsub, l_byte, l_next, l_unpack, l_mmodf, l_mfrexp, l_inext, l_ok, l_coresume};
    for (size_t i = 0; i < sizeof fns / sizeof fns[0]; i++) if (d->fn == fns[i]) return 1;
    return 0;
}
int lua_text_native(const NativeDesc *d) {
    static const struct { NativeFn fn; int as; } known[] = {{l_cat, 2}, {l_tostring, 5}, {l_format, 3}, {l_find, 4}, {l_match, 6}, {l_gnext, 7}, {l_tonumber, 8}, {l_sub, 1}, {l_upper, 1}, {l_lower, 1}, {l_reverse, 1}, {l_rep, 1}, {l_char, 1}};
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) if (d->fn == known[i].fn) return known[i].as;
    return 0;
}
int64_t lua_table_len(STable *t) { return tlen(t); }
