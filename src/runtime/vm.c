/* Layer 6: the interpreter (SPEC 17): arithmetic, indexing, the dispatch loop. No C recursion for Sprint calls. */
#include "vm_int.h"
#include "value_int.h"
#include "vm/internal.h"


static const ICEnt *ic_fill(VM *vm, ICEnt *e, const SClass *k, const SString *name);

/* ---------------------------------------------------------------- */
/* arithmetic                                                        */
/* ---------------------------------------------------------------- */
static const char *op_sym(int op) {
    switch (op) {
    case OP_ADD: return "+"; case OP_SUB: return "-"; case OP_MUL: return "*";
    case OP_DIV: return "/"; case OP_FLOOR_DIV: return "//"; case OP_MOD: return "%";
    case OP_POW: return "**"; case OP_BAND: return "&"; case OP_BOR: return "|";
    case OP_BXOR: return "^"; case OP_SHL: return "<<"; case OP_SHR: return ">>";
    default: return "?";
    }
}

static int add_ovf(int64_t x, int64_t y, int64_t *r) {
#if defined(__GNUC__)
    return __builtin_add_overflow(x, y, r);
#else
    uint64_t u = (uint64_t)x + (uint64_t)y;
    *r = (int64_t)u;
    return (((x ^ *r) & (y ^ *r)) < 0);
#endif
}
static int sub_ovf(int64_t x, int64_t y, int64_t *r) {
#if defined(__GNUC__)
    return __builtin_sub_overflow(x, y, r);
#else
    uint64_t u = (uint64_t)x - (uint64_t)y;
    *r = (int64_t)u;
    return (((x ^ y) & (x ^ *r)) < 0);
#endif
}
static int mul_ovf(int64_t x, int64_t y, int64_t *r) {
#if defined(__GNUC__)
    return __builtin_mul_overflow(x, y, r);
#else
    if (x == 0 || y == 0) { *r = 0; return 0; }
    if ((x == -1 && y == INT64_MIN) || (y == -1 && x == INT64_MIN)) { *r = INT64_MIN; return 1; }
    *r = (int64_t)((uint64_t)x * (uint64_t)y);
    return (x != -1 && *r / x != y) || (x == -1 && *r != -y);
#endif
}

static double tof(SpValue v) { return v.type == T_INT ? (double)v.as.i : v.as.f; }

static int ipow(int64_t b, int64_t e, int64_t *out) {
    int64_t r = 1;
    while (e > 0) {
        if (e & 1) { if (mul_ovf(r, b, &r)) return 1; }
        e >>= 1;
        if (e > 0 && mul_ovf(b, b, &b)) return 1;
    }
    *out = r;
    return 0;
}

/* operator hooks of instances: a class may define __index(self, k), __setindex(self, k, v) and the arithmetic operators __add, __sub,
 * __mul, __div, __floordiv, __mod, __pow (with the reflected __radd ... when only the right operand is an instance). They are only
 * consulted where the operation would otherwise fail, so the fast paths are untouched. Returns -1 when nothing handled it. */
static int inst_call(VM *vm, SpValue o, const char *name, int nargs, const SpValue *args, SpValue *out) {
    if (o.type != T_INSTANCE) return -1;
    SpValue fn;
    SString *hs = vm_new_string(vm, name, strlen(name));
    if (!table_get_sstr(AS_INSTANCE(o)->cls->methods, hs, &fn)) return -1;
    SpValue av[3] = { o, args[0], nargs > 1 ? args[1] : v_nil() };
    SpValue r = v_nil();
    int rc = vm_call(vm, fn, nargs + 1, av, &r);
    if (!rc && out) *out = r;
    return rc;
}

/* the method that `x op y` (x[y], x[y] = z) calls for an instance x of class k (a Sprint function), or NULL */
SFunc *class_op_hook(const SClass *k, int op) {
    const char *n = op == OP_ADD ? "__add" : op == OP_SUB ? "__sub" : op == OP_MUL ? "__mul" : op == OP_DIV ? "__div" :
                    op == OP_FLOOR_DIV ? "__floordiv" : op == OP_MOD ? "__mod" : op == OP_POW ? "__pow" : op == OP_GET_INDEX ? "__index" : op == OP_SET_INDEX ? "__setindex" : NULL;
    const size_t l = n ? strlen(n) : 0;
    for (int64_t i = 0; n && i < k->methods->nent; i++) {
        const SpValue key = k->methods->ents[i].key, m = k->methods->ents[i].val;
        if (key.type == T_STRING && AS_STR(key)->len == l && memcmp(AS_STR(key)->dp, n, l) == 0)
            return m.type == T_FUNCTION && AS_FUNC(m)->proto ? AS_FUNC(m) : NULL;
    }
    return NULL;
}

static int inst_binop(VM *vm, int op, SpValue a, SpValue b, SpValue *out) {
    const char *n, *rn;
    switch (op) {
    case OP_ADD: n = "__add"; rn = "__radd"; break;
    case OP_SUB: n = "__sub"; rn = "__rsub"; break;
    case OP_MUL: n = "__mul"; rn = "__rmul"; break;
    case OP_DIV: n = "__div"; rn = "__rdiv"; break;
    case OP_FLOOR_DIV: n = "__floordiv"; rn = "__rfloordiv"; break;
    case OP_MOD: n = "__mod"; rn = "__rmod"; break;
    case OP_POW: n = "__pow"; rn = "__rpow"; break;
    default: return -1;
    }
    int rc = inst_call(vm, a, n, 1, &b, out);
    if (rc >= 0) return rc;
    return inst_call(vm, b, rn, 1, &a, out);
}

/* a % b of two floats (b is not 0): the sign of b. Lua programs get LuaJIT's a - floor(a / b) * b, rounding and all. */
double num_fmod(int lua, double x, double y) {
    if (lua) return x - floor(x / y) * y;
    double r = fmod(x, y);
    if (!sp_feq(r, 0.0) && ((r < 0) != (y < 0))) r += y;
    return r;
}
static int arith(VM *vm, int op, SpValue a, SpValue b, SpValue *out) {
    if (a.type == T_INT && b.type == T_INT) {
        int64_t x = a.as.i, y = b.as.i, r;
        switch (op) {
        case OP_ADD: if (add_ovf(x, y, &r)) return vm->lua ? lua_arith(vm, op, a, b, out) : vm_set_error(vm, E_ARITH, "integer overflow in +"); *out = v_int(r); return 0;
        case OP_SUB: if (sub_ovf(x, y, &r)) return vm->lua ? lua_arith(vm, op, a, b, out) : vm_set_error(vm, E_ARITH, "integer overflow in -"); *out = v_int(r); return 0;
        case OP_MUL: if (mul_ovf(x, y, &r)) return vm->lua ? lua_arith(vm, op, a, b, out) : vm_set_error(vm, E_ARITH, "integer overflow in *"); *out = v_int(r); return 0;
        case OP_DIV:
            if (y == 0) return vm->lua ? lua_arith(vm, op, a, b, out) : vm_set_error(vm, E_ARITH, "division by zero");
            *out = v_float((double)x / (double)y);
            return 0;
        case OP_FLOOR_DIV:
            if (y == 0) return vm->lua ? lua_arith(vm, op, a, b, out) : vm_set_error(vm, E_ARITH, "division by zero");
            if (x == INT64_MIN && y == -1) return vm_set_error(vm, E_ARITH, "integer overflow in //");
            r = x / y;
            if ((x % y != 0) && ((x < 0) != (y < 0))) r--;
            *out = v_int(r);
            return 0;
        case OP_MOD:
            if (y == 0) return vm->lua ? lua_arith(vm, op, a, b, out) : vm_set_error(vm, E_ARITH, "modulo by zero");
            if (y == -1) { *out = v_int(0); return 0; }
            if (((uint64_t)x | (uint64_t)y) >> 32 == 0) { *out = v_int((int64_t)((uint32_t)x % (uint32_t)y)); return 0; }
            r = x % y;
            if (r != 0 && ((r < 0) != (y < 0))) r += y;
            *out = v_int(r);
            return 0;
        case OP_POW:
            if (y >= 0) {
                if (ipow(x, y, &r)) return vm->lua ? lua_arith(vm, op, a, b, out) : vm_set_error(vm, E_ARITH, "integer overflow in **");
                *out = v_int(r);
            } else {
                if (x == 0) return vm->lua ? lua_arith(vm, op, a, b, out) : vm_set_error(vm, E_ARITH, "zero raised to a negative power");
                *out = v_float(pow((double)x, (double)y));
            }
            return 0;
        default: break;
        }
    }
    if (IS_NUM(a) && IS_NUM(b)) {
        double x = tof(a), y = tof(b);
        switch (op) {
        case OP_ADD: *out = v_float(x + y); return 0;
        case OP_SUB: *out = v_float(x - y); return 0;
        case OP_MUL: *out = v_float(x * y); return 0;
        case OP_DIV:
            if (sp_feq(y, 0.0)) return vm->lua ? lua_arith(vm, op, a, b, out) : vm_set_error(vm, E_ARITH, "division by zero");
            *out = v_float(x / y);
            return 0;
        case OP_FLOOR_DIV:
            if (sp_feq(y, 0.0)) return vm->lua ? lua_arith(vm, op, a, b, out) : vm_set_error(vm, E_ARITH, "division by zero");
            *out = v_float(floor(x / y));
            return 0;
        case OP_MOD: {
            if (sp_feq(y, 0.0)) return vm->lua ? lua_arith(vm, op, a, b, out) : vm_set_error(vm, E_ARITH, "modulo by zero");
            *out = v_float(num_fmod(vm->lua != 0, x, y));
            return 0;
        }
        case OP_POW: *out = v_float(pow(x, y)); return 0;
        default: break;
        }
    }
    if (vm->lua && ((a.type == T_TABLE && AS_TABLE(a)->meta) || (b.type == T_TABLE && AS_TABLE(b)->meta) || a.type == T_STRING || b.type == T_STRING || a.type == T_NIL || b.type == T_NIL)) return lua_arith(vm, op, a, b, out);
    if (op == OP_ADD && a.type == T_TABLE && b.type == T_TABLE) {   /* s + t: a new table, t's entries win */
        STable *x = AS_TABLE(a), *y = AS_TABLE(b);
        STable *r = vm_new_table(vm, table_count(x) + table_count(y));
        SpValue k, v;
        int64_t cur = 0;
        if (r == NULL) return vm_set_error(vm, E_RUNTIME, "out of memory");
        *out = v_obj(T_TABLE, r);
        while ((cur = table_next(x, cur, &k, &v)) >= 0)
            if (table_set(vm, r, k, v)) return 1;
        cur = 0;
        while ((cur = table_next(y, cur, &k, &v)) >= 0)
            if (table_set(vm, r, k, v)) return 1;
        return 0;
    }
    if (op == OP_ADD && a.type == T_ARRAY && b.type == T_ARRAY) {   /* xs + ys: a new array */
        SArray *x = AS_ARRAY(a), *y = AS_ARRAY(b);
        SArray *r = vm_new_array(vm, x->len + y->len);
        if (r == NULL) return vm_set_error(vm, E_RUNTIME, "out of memory");
        *out = v_obj(T_ARRAY, r);
        for (int64_t k = 0; k < x->len; k++) (void)array_push(vm, r, array_get(x, k));
        for (int64_t k = 0; k < y->len; k++) (void)array_push(vm, r, array_get(y, k));
        return 0;
    }
    if (op == OP_MUL && ((a.type == T_STRING && b.type == T_INT) || (a.type == T_INT && b.type == T_STRING))) {   /* "ab" * 3: repetition */
        SString *str = AS_STR(a.type == T_STRING ? a : b);
        int64_t cnt = a.type == T_INT ? a.as.i : b.as.i;
        if (cnt < 0) cnt = 0;
        if ((uint64_t)cnt * (uint64_t)str->len > (uint64_t)1 << 30) return vm_set_error(vm, E_VALUE, "string repeat result too large");
        size_t n = (size_t)cnt * str->len;
        char *buf = (char *)malloc(n + 1U);
        if (buf == NULL) return vm_set_error(vm, E_RUNTIME, "out of memory");
        for (int64_t k = 0; k < cnt; k++) memcpy(buf + (size_t)k * str->len, str->dp, str->len);
        *out = v_obj(T_STRING, vm_new_string(vm, buf, n));
        free(buf);
        return 0;
    }
    if (a.type == T_INSTANCE || b.type == T_INSTANCE) {
        int rc = inst_binop(vm, op, a, b, out);
        if (rc >= 0) return rc;
    }
    if (vm->lua) return lua_arith(vm, op, a, b, out);
    return vm_set_error(vm, E_TYPE, "unsupported operand types for %s: %s and %s", op_sym(op),
                        type_name(a), type_name(b));
}

static int bitop(VM *vm, int op, SpValue a, SpValue b, SpValue *out) {
    if (a.type != T_INT || b.type != T_INT)
        return vm_set_error(vm, E_TYPE, "unsupported operand types for %s: %s and %s", op_sym(op),
                            type_name(a), type_name(b));
    int64_t x = a.as.i, y = b.as.i;
    switch (op) {
    case OP_BAND: *out = v_int(x & y); return 0;
    case OP_BOR: *out = v_int(x | y); return 0;
    case OP_BXOR: *out = v_int(x ^ y); return 0;
    case OP_SHL:
        if (y < 0) return vm_set_error(vm, E_VALUE, "negative shift count");
        *out = v_int(y >= 64 ? 0 : (int64_t)((uint64_t)x << y));
        return 0;
    default: /* OP_SHR */
        if (y < 0) return vm_set_error(vm, E_VALUE, "negative shift count");
        if (y >= 64) *out = v_int(x < 0 ? -1 : 0);
        else *out = v_int(x < 0 ? ~((~x) >> y) : (x >> y));
        return 0;
    }
}

/* returns -1,0,1 or sets error and returns 2 */
static int compare(VM *vm, SpValue a, SpValue b, int *unordered) {
    *unordered = 0;
    if (IS_NUM(a) && IS_NUM(b)) return num_cmp(a, b, unordered);
    if (a.type == T_STRING && b.type == T_STRING) {
        SString *x = AS_STR(a), *y = AS_STR(b);
        size_t n = x->len < y->len ? x->len : y->len;
        int c = memcmp(x->dp, y->dp, n);
        if (c != 0) return c < 0 ? -1 : 1;
        return x->len < y->len ? -1 : x->len > y->len;
    }
    (void)vm_set_error(vm, E_TYPE, "cannot compare %s with %s", type_name(a), type_name(b));
    return 2;
}

/* ---------------------------------------------------------------- */
/* indexing and members                                              */
/* ---------------------------------------------------------------- */
static int get_index(VM *vm, SpValue o, SpValue k, SpValue *out) {
    if (vm->lua && (o.type != T_TABLE || k.type == T_NIL) && (o.type == T_NIL || k.type == T_STRING || k.type == T_NIL)) {
        const int rc = lua_index(vm, o, k, out);
        if (rc >= 0) return rc;
    }
    switch (o.type) {
    case T_ARRAY: {
        if (k.type != T_INT) return vm_set_error(vm, E_TYPE, "array index must be int, not %s", type_name(k));
        SArray *a = AS_ARRAY(o);
        if (k.as.i < 0 || k.as.i >= a->len)
            return vm_set_error(vm, E_INDEX, "array index %lld out of range (length %lld)", (long long)k.as.i, (long long)a->len);
        *out = array_get(a, k.as.i);
        return 0;
    }
    case T_STRING: {
        if (k.type != T_INT) return vm_set_error(vm, E_TYPE, "string index must be int, not %s", type_name(k));
        SString *s = AS_STR(o);
        if (k.as.i < 0 || k.as.i >= (int64_t)s->len)
            return vm_set_error(vm, E_INDEX, "string index %lld out of range (length %u)", (long long)k.as.i, s->len);
        *out = v_int((unsigned char)s->dp[k.as.i]);
        return 0;
    }
    case T_TABLE: return table_get(vm, AS_TABLE(o), k, out, NULL);
    case T_NATIVE:
        if (typed_is(o)) return typed_get(vm, o, k, out);
        return vm_set_error(vm, E_TYPE, "'%s' object is not subscriptable", type_name(o));
    case T_INSTANCE: {
        if (ffi_view_index(vm, AS_INSTANCE(o), k, out)) return 0;
        int rc = inst_call(vm, o, "__index", 1, &k, out);
        if (rc >= 0) return rc;
        return vm_set_error(vm, E_TYPE, "'%s' object is not subscriptable", type_name(o));
    }
    default: return vm_set_error(vm, E_TYPE, "'%s' object is not subscriptable", type_name(o));
    }
}

static int set_index(VM *vm, SpValue o, SpValue k, SpValue v) {
    if (vm->lua && (o.type == T_NIL || o.type == T_STRING || o.type == T_BOOL || o.type == T_FUNCTION || k.type == T_NIL)) return lua_setindex_error(vm, o, k);
    switch (o.type) {
    case T_ARRAY: {
        if (k.type != T_INT) return vm_set_error(vm, E_TYPE, "array index must be int, not %s", type_name(k));
        SArray *a = AS_ARRAY(o);
        if (k.as.i < 0 || k.as.i >= a->len)
            return vm_set_error(vm, E_INDEX, "array index %lld out of range (length %lld)", (long long)k.as.i, (long long)a->len);
        array_set(vm, a, k.as.i, v);
        return 0;
    }
    case T_TABLE: return table_set(vm, AS_TABLE(o), k, v);
    case T_STRING: return vm_set_error(vm, E_TYPE, "strings are immutable");
    case T_NATIVE:
        if (typed_is(o)) return typed_set(vm, o, k, v);
        return vm_set_error(vm, E_TYPE, "'%s' object does not support item assignment", type_name(o));
    case T_INSTANCE: {
        if (ffi_view_setindex(vm, AS_INSTANCE(o), k, v)) return 0;
        SpValue kv[2] = { k, v };
        int rc = inst_call(vm, o, "__setindex", 2, kv, NULL);
        if (rc >= 0) return rc;
        return vm_set_error(vm, E_TYPE, "'%s' object does not support item assignment", type_name(o));
    }
    default: return vm_set_error(vm, E_TYPE, "'%s' object does not support item assignment", type_name(o));
    }
}

int proto_cfast_init(Proto *p) {
    const long need = (long)p->nlocals + p->max_stack + 8;
    const int plain = p->nparams == p->nrequired && !p->has_rest && p->ndefaults == 0 && p->nparams < 250 && need <= 0xFFFF;
    p->cneed = plain ? (uint16_t)need : 0U;
    p->cfast = plain ? (uint16_t)(p->nparams + 2) : 1U;
    return p->cfast;
}

void named_hex(char out[16], uint64_t v) {
    for (int i = 15; i >= 0; i--, v >>= 4) out[i] = "0123456789abcdef"[v & 15U];
}

int named_match(Proto *p, const SString *spec, int argc) {
    if (p->has_rest || argc + 1 > p->nparams || argc + 1 < p->nrequired || p->nconsts == 0 || p->consts[0].type != T_STRING || spec->len < (size_t)argc) return 0;
    const SString *names = AS_STR(p->consts[0]);   /* the compiler adds it before any other constant */
    const char *s = spec->dp + argc;
    size_t left = spec->len - (size_t)argc;
    if (names->len < 2 || names->dp[0] != 1 || left < names->len || memcmp(s, names->dp, names->len) != 0) return 0;
    s += names->len;
    left -= names->len;
    for (int i = 0; i < argc && left > 0; i++) {
        if (spec->dp[i] != 'd') continue;
        const int di = i + 1 - p->nrequired;
        if (di < 0 || !proto_const_defaults(p)) return 0;
        const SpValue v = p->defk[di];
        const char tag = *s++;
        left--;
        if (tag == ND_INT || tag == ND_FLOAT || tag == ND_STR) {
            char want[16];
            uint64_t bits;
            if (v.type != (tag == ND_INT ? T_INT : tag == ND_FLOAT ? T_FLOAT : T_STRING)) return 0;
            if (tag == ND_STR) bits = AS_STR(v)->len;
            else memcpy(&bits, &v.as, sizeof bits);
            named_hex(want, bits);
            if (left < sizeof want || memcmp(s, want, sizeof want) != 0) return 0;
            s += sizeof want;
            left -= sizeof want;
            if (tag == ND_STR) {
                if (left < bits || memcmp(s, AS_STR(v)->dp, bits) != 0) return 0;
                s += bits;
                left -= bits;
            }
        } else if (!(tag == ND_NIL && v.type == T_NIL) && !(tag == ND_TRUE && v.type == T_BOOL && v.as.b) && !(tag == ND_FALSE && v.type == T_BOOL && !v.as.b)) return 0;
    }
    return left == 0;
}

int proto_const_defaults(Proto *p) {
    if (p->defk_state) return p->defk_state == 1;
    p->defk_state = 2;
    if (p->has_rest || p->ndefaults <= 0 || !p->default_pcs) return 0;
    const uint8_t *code = p->ocode ? p->ocode : p->code;
    SpValue *dk = malloc(sizeof *dk * (size_t)p->ndefaults);
    if (!dk) return 0;
    for (int i = 0; i < p->ndefaults; i++) {
        uint32_t pc = p->default_pcs[i];
        const uint32_t end = p->default_pcs[i + 1];
        if (pc >= end || end > p->code_len) goto no;
        SpValue v;
        switch (code[pc]) {
        case OP_SMALLINT: v = v_int((int16_t)(uint16_t)((unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8))); pc += 3; break;
        case OP_CONST: { const unsigned k = (unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8); if ((int)k >= p->nconsts) goto no; v = p->consts[k]; pc += 3; break; }
        case OP_NIL: v = v_nil(); pc += 1; break;
        case OP_TRUE: v = v_bool(1); pc += 1; break;
        case OP_FALSE: v = v_bool(0); pc += 1; break;
        default: goto no;
        }
        if (pc + 3 != end || code[pc] != OP_STORE_LOCAL) goto no;   /* exactly: literal; STORE_LOCAL slot */
        dk[i] = v;
    }
    p->defk = dk;
    p->defk_state = 1;
    return 1;
no:
    free(dk);
    return 0;
}

static inline const ICEnt *ic_find(VM *vm, const SClass *k, const SString *name) {
    ICEnt *e = &vm->ic[(((uintptr_t)k >> 4) ^ ((uintptr_t)name >> 4) ^ str_hash_peek(name)) & (IC_SIZE - 1)];
    if (e->cls == k && e->name == name) return e;
    return ic_fill(vm, e, k, name);
}

static const ICEnt *ic_fill(VM *vm, ICEnt *e, const SClass *k, const SString *name) {
    (void)vm;
    SpValue sv;
    if (table_get_sstr(k->fields, name, &sv)) { e->kind = 1; e->slot = sv.as.i; e->fn = v_nil(); }
    else if (table_get_sstr(k->methods, name, &sv)) { e->kind = 2; e->slot = 0; e->fn = sv; }
    else return NULL;
    e->cls = k;
    e->name = name;
    return e;
}

/* equality with the cheap string cases inline (same object / different length) */
#define EQ_SLOW(a, b) (((a).type == T_STRING && (b).type == T_STRING) ? (AS_STR(a) == AS_STR(b) || (AS_STR(a)->len == AS_STR(b)->len && value_eq((a), (b)))) : value_eq((a), (b)))

/* table lookup through the member cache; 0 when the key is absent */
static inline int mc_get(VM *vm, const STable *t, const SString *name, SpValue *out) {
    MCEnt *e = &vm->mc[(((uintptr_t)t >> 4) ^ ((uintptr_t)name >> 4)) & (MC_SIZE - 1)];
    if (e->t == t && e->name == name && e->idx < t->nent) {
        const TEntry *te = &t->ents[e->idx];
        if (te->key.type == T_STRING && AS_STR(te->key) == e->ks) { *out = te->val; return 1; }
    }
    int64_t i = table_find_sstr(t, name);
    if (i < 0) return 0;
    e->t = t;
    e->name = name;
    e->ks = AS_STR(t->ents[i].key);
    e->idx = i;
    *out = t->ents[i].val;
    return 1;
}

/* attribute hooks: an instance whose class defines __get(self, name) / __set(self, name, v) handles members it has no field or method for */
static int hook_member(VM *vm, SInstance *in, const char *hn, size_t hl, SpValue o, SString *name, SpValue v, int is_set, SpValue *out) {
    SString *hs = vm_new_string(vm, hn, hl);
    SpValue fn;
    if (!table_get_sstr(in->cls->methods, hs, &fn)) return 0;
    SpValue args[3] = { o, v_obj(T_STRING, name), v };
    SpValue r = v_nil();
    vm->hook_rc = vm_call(vm, fn, is_set ? 3 : 2, args, &r);
    if (!is_set && !vm->hook_rc) *out = r;
    return 1;
}

static int get_member(VM *vm, SpValue o, SString *name, SpValue *out) {
    switch (o.type) {
    case T_TABLE:
        if (!mc_get(vm, AS_TABLE(o), name, out)) *out = v_nil();
        return 0;
    case T_MODULE:
        if (!mc_get(vm, AS_MODULE(o)->exports, name, out))
            return vm_set_error(vm, E_NAME, "module '%s' has no export '%s'", AS_MODULE(o)->name->dp, name->dp);
        return 0;
    case T_ERROR: {
        SError *e = AS_ERROR(o);
        const char *n = name->dp;
        if (strcmp(n, "kind") == 0) *out = v_obj(T_STRING, e->kind);
        else if (strcmp(n, "code") == 0) *out = v_int(e->code);
        else if (strcmp(n, "message") == 0) *out = v_obj(T_STRING, e->message);
        else if (strcmp(n, "cause") == 0) *out = e->cause;
        else if (strcmp(n, "data") == 0) *out = e->data;
        else if (strcmp(n, "suppressed") == 0) *out = e->suppressed;
        else if (strcmp(n, "file") == 0) *out = v_obj(T_STRING, e->file);
        else if (strcmp(n, "line") == 0) *out = v_int(e->line);
        else if (strcmp(n, "column") == 0) *out = v_int(e->col);
        else if (strcmp(n, "trace") == 0) *out = v_obj(T_STRING, error_trace(vm, e));
        else return vm_set_error(vm, E_NAME, "error has no field '%s'", n);
        return 0;
    }
    case T_INSTANCE: {
        SInstance *in = AS_INSTANCE(o);
        const ICEnt *ce = ic_find(vm, in->cls, name);
        if (ce) { *out = ce->kind == 1 ? in->slots[ce->slot] : ce->fn; return 0; }
        if (ffi_view_member(vm, in, name, out)) return 0;
        if (hook_member(vm, in, "__get", 5, o, name, v_nil(), 0, out)) return vm->hook_rc;
        return vm_set_error(vm, E_NAME, "'%s' instance has no field or method '%s'", in->cls->name->dp, name->dp);
    }
    case T_CLASS: {
        SClass *k = AS_CLASS(o);
        const ICEnt *ce = ic_find(vm, k, name);
        if (ce && ce->kind == 2) { *out = ce->fn; return 0; }
        return vm_set_error(vm, E_NAME, "class '%s' has no method '%s'", k->name->dp, name->dp);
    }
    case T_ARRAY: case T_STRING:
        if (sp_invoke_method_exists(o.type, name->dp, name->len))
            return vm_set_error(vm, E_TYPE, "method '%s' of %s must be called (no bound methods)", name->dp, type_name(o));
        return vm_set_error(vm, E_NAME, "'%s' has no member '%s'", type_name(o), name->dp);
    default:
        return vm_set_error(vm, E_TYPE, "'%s' object has no members", type_name(o));
    }
}

static int set_member(VM *vm, SpValue o, SString *name, SpValue v) {
    switch (o.type) {
    case T_TABLE: return table_set(vm, AS_TABLE(o), v_obj(T_STRING, name), v);
    case T_MODULE: return vm_set_error(vm, E_CONST, "cannot assign to module member '%s'", name->dp);
    case T_ERROR: return vm_set_error(vm, E_TYPE, "error values are immutable");
    case T_INSTANCE: {
        SInstance *in = AS_INSTANCE(o);
        const ICEnt *ce = ic_find(vm, in->cls, name);
        if (ce && ce->kind == 1) { gc_wb(vm, &in->h, v); in->slots[ce->slot] = v; return 0; }
        if (ce)
            return vm_set_error(vm, E_TYPE, "cannot assign to method '%s'", name->dp);
        if (ffi_view_setmember(vm, in, name, v)) return 0;
        if (hook_member(vm, in, "__set", 5, o, name, v, 1, NULL)) return vm->hook_rc;
        return vm_set_error(vm, E_NAME, "'%s' instance has no field '%s'", in->cls->name->dp, name->dp);
    }
    case T_CLASS: return vm_set_error(vm, E_TYPE, "cannot assign to a class member");
    default: return vm_set_error(vm, E_TYPE, "'%s' object does not support member assignment", type_name(o));
    }
}

/* ---------------------------------------------------------------- */
/* interpreter                                                       */
/* ---------------------------------------------------------------- */
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static unsigned rd16(const uint8_t *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }


static SpValue take_pending(VM *vm) {
    if (vm->pend_obj.type != T_NIL) {
        SpValue ev = vm->pend_obj;
        vm->pend_obj = v_nil();
        return ev;
    }
    const char *kn = err_kind_name(vm->pend_code);
    SError *e = vm_new_error(vm, vm->pend_code, kn, strlen(kn), vm->pend_msg, strlen(vm->pend_msg));
    return v_obj(T_ERROR, e);
}

static int uncatchable(const SError *e) { return e->code == E_PANIC || e->code == E_CLOSE; }

/* SPEC 12.4.3: a deferred call failed with e2 while e1 was propagating. */
static SpValue combine_errors(VM *vm, SpValue e1, SpValue e2) {
    SError *a = AS_ERROR(e1), *b = AS_ERROR(e2);
    if (uncatchable(b)) return e2;
    if (uncatchable(a)) return e1;
    if (a->suppressed.type == T_NIL) { gc_wb(vm, &a->h, e2); a->suppressed = e2; }
    return e1;
}

/* Validate a defer target at registration time (arity included), so that
 * running it later cannot fail in call setup. */
static int check_callable(VM *vm, const SpValue *fv, int nargs) {
    if (fv->type != T_FUNCTION) return vm_set_error(vm, E_TYPE, "'%s' object is not callable", type_name(*fv));
    const SFunc *f = AS_FUNC(*fv);
    if (f->nat) {
        const NativeDesc *d = f->nat;
        if (nargs < d->min_args || (d->max_args >= 0 && nargs > d->max_args))
            return vm_set_error(vm, E_TYPE, "%s() called with wrong number of arguments (%d)", d->name, nargs);
        return 0;
    }
    const Proto *p = f->proto;
    if (nargs < p->nrequired || (!p->has_rest && nargs > p->nparams))
        return vm_set_error(vm, E_TYPE, "%s() called with wrong number of arguments (%d)", p->name ? p->name : "<anonymous>", nargs);
    return 0;
}

static void defer_register(VM *vm, SpValue *vals, int nvals, SString *method) {
    if (vm->ndr >= vm->drcap || vm->ndv + nvals > vm->dvcap)
        vm_fatal(vm, RS_MEMORY, "defer limit exceeded");
    for (int i = 0; i < nvals; i++) vm->dvals[vm->ndv + i] = vals[i];
    vm->ndv += nvals;
    vm->drecs[vm->ndr].nvals = nvals;
    vm->drecs[vm->ndr].method = method;
    vm->ndr++;
}

/* number of decimal characters sp_fmt_int would produce */
static size_t int_len(int64_t v) {
    uint64_t u = v < 0 ? (uint64_t)0 - (uint64_t)v : (uint64_t)v;
    return sp_udigits(u) + (v < 0 ? 1U : 0U);
}

/* CONCAT fast path: every operand is a string or an int. Returns the new string, or NULL if not applicable. */
/* Long results of a concatenation share one growing buffer (see SString in sp.h): `s = s .. x` writes x behind the bytes s already
 * owns and returns a new header over the longer prefix, so repeated appends cost O(len(x)) instead of O(len(s)).  The buffer is a
 * hidden string: len = capacity, hash = bytes in use.  A second append to the same older prefix finds the bytes after it taken
 * (used != len) and copies, so strings stay immutable. */
enum { SHARE_MIN = 1024 };
static SString *alloc_shared_header(VM *vm, char *dp, size_t len) {
    SString *r = new_obj(vm, offsetof(SString, idata), T_STRING, 0);
    r->len = (uint32_t)len;
    r->dp = dp;
    return r;
}
static void put_parts(char *d, const SpValue *ops, unsigned from, unsigned n) {
    for (unsigned i = from; i < n; i++) {
        if (ops[i].type == T_STRING) {
            const SString *x = AS_STR(ops[i]);
            memcpy(d, x->dp, x->len);
            d += x->len;
        } else {
            d += sp_fmt_int(d, ops[i].as.i);
        }
    }
}
static SString *concat_fast(VM *vm, const SpValue *ops, unsigned n) {
    size_t total = 0;
    for (unsigned i = 0; i < n; i++) {
        if (ops[i].type == T_STRING) total += AS_STR(ops[i])->len;
        else if (ops[i].type == T_INT) total += int_len(ops[i].as.i);
        else return NULL;
    }
    if (total > vm->lim.max_string_bytes) vm_fatal(vm, RS_MEMORY, "string length limit exceeded");
    if (total >= SHARE_MIN && ops[0].type == T_STRING && AS_STR(ops[0])->len >= SHARE_MIN / 2) {
        const SString *a = AS_STR(ops[0]);
        SString *own = a->dp != a->idata ? (SString *)(void *)(a->dp - offsetof(SString, idata)) : NULL;
        if (own != NULL && own->hash == a->len && (size_t)own->len >= total) {   /* the bytes behind `a` are free: extend in place */
            put_parts(own->idata + a->len, ops, 1, n);
            own->hash = (uint32_t)total;
            own->idata[total] = 0;
            return alloc_shared_header(vm, own->idata, total);
        }
        {   /* a new buffer with room to grow */
            size_t cap = total + total / 2 + 64;
            SString *nb;
            if (cap > vm->lim.max_string_bytes) cap = vm->lim.max_string_bytes;
            if (cap < total) cap = total;
            nb = new_obj(vm, offsetof(SString, idata) + cap + 1, T_STRING, 0);
            nb->len = (uint32_t)cap;
            nb->dp = nb->idata;
            memcpy(nb->idata, a->dp, a->len);
            put_parts(nb->idata + a->len, ops, 1, n);
            nb->hash = (uint32_t)total;
            nb->idata[total] = 0;
            nb->idata[cap] = 0;
            return alloc_shared_header(vm, nb->idata, total);
        }
    }
    {
        SString *r = vm_alloc_string(vm, total);
        put_parts(r->dp, ops, 0, n);
        r->hash = 0;   /* hashed on first use as a key (str_hash): most concatenation results never are */
        return r;
    }
}

/* Lua's `..` of short strings and small integers in one go: NULL when it is not that */
SString *vm_concat_short(VM *vm, const SpValue *ops, unsigned n) {
    size_t total = 0;
    for (unsigned i = 0; i < n; i++) {
        if (ops[i].type == T_STRING) total += AS_STR(ops[i])->len;
        else if (ops[i].type == T_INT && ops[i].as.i > -INT64_C(100000000000000) && ops[i].as.i < INT64_C(100000000000000)) total += int_len(ops[i].as.i);
        else return NULL;
    }
    if (total >= SHARE_MIN) return NULL;
    SString *const r = vm_alloc_string(vm, total);
    char *d = r->idata;
    for (unsigned i = 0; i < n; i++) {
        if (ops[i].type != T_STRING) { d += sp_fmt_int(d, ops[i].as.i); continue; }
        const SString *const x = AS_STR(ops[i]);
        const size_t len = x->len;
        const char *const s = x->dp;
        if (len == 1U) *d = *s;
        else if (len >= 8U && len <= 16U) {
            uint64_t a, b;
            memcpy(&a, s, 8U); memcpy(&b, s + len - 8U, 8U);
            memcpy(d, &a, 8U); memcpy(d + len - 8U, &b, 8U);
        } else memcpy(d, s, len);
        d += len;
    }
    return r;
}
/* for the JIT: the same fast path (strings and ints only; NULL otherwise) */
SString *vm_concat_fast(VM *vm, const SpValue *ops, unsigned n) { return concat_fast(vm, ops, n); }

/* The step budget is handed to run_loop in chunks so that an asynchronous
 * sp_interrupt() is noticed without any per-instruction flag test. */
enum { TICK_CHUNK = 1 << 20 };
static uint64_t tick_refill(VM *vm) {
    if (vm->interrupted) vm_fatal(vm, RS_INTERRUPT, "interrupted");
    if (vm->deadline_s > 0) {
        struct timespec ts;
        (void)SP_WALLCLOCK(ts);
        if ((double)ts.tv_sec + (double)ts.tv_nsec / 1e9 > vm->deadline_s)
            vm_fatal(vm, RS_TIMEOUT, "runtime limit exceeded");
    }
    if (vm->ibank == 0) vm_fatal(vm, RS_TIMEOUT, "instruction limit exceeded");
    uint64_t chunk = vm->ibank < TICK_CHUNK ? vm->ibank : TICK_CHUNK;
    if (vm->ibank != UINT64_MAX) vm->ibank -= chunk;
    return chunk - 1;
}

/* Execution-path recorder for TraceJIT. It records one actually executed iteration after a backward edge is
 * observed, including bytecodes executed in callees, then passes supported traces to the verified SSA compiler.
 * Unsupported paths are discarded and continue through the interpreter/region JIT unchanged. Keep storage off
 * the normal path. */
/* The interpreter exists in two compiled variants (vm_loop.inc): the plain one pays nothing for TraceJIT path recording, and
 * the recording one logs every executed instruction. A loop recording starts and ends at a back edge, between two
 * instructions; there the running variant saves its state into the VM frame and returns RS_SW_RECORD / RS_SW_NORMAL, and this
 * wrapper continues the same frame in the other variant. */
/* Array each/map/filter/any/all/find/reduce run as Sprint code (stdlib/_hof.sp) so the JIT can compile them; this finds the module slots
 * of the __hof_* functions once the program is loaded. A program that does not call them has no _hof module and keeps the natives. */
static const char *const hof_names[7] = {"each", "map", "filter", "any", "all", "find", "reduce"};
void vm_hof_init(VM *vm) {
    int slot[7];
    uint32_t bloom = 0;
    if (!vm->prog) return;
    for (int k = 0; k < 7; k++) {
        char want[24];
        (void)snprintf(want, sizeof want, "__hof_%s", hof_names[k]);
        slot[k] = -1;
        for (int i = 0; i < vm->prog->nslots; i++)
            if (vm->prog->slot_names[i] && strcmp(vm->prog->slot_names[i], want) == 0) { slot[k] = i; break; }
        if (slot[k] < 0) { vm->hof_bloom = 0; return; }
        bloom |= 1U << (str_hash_calc(hof_names[k], strlen(hof_names[k])) & 31U);
    }
    for (int k = 0; k < 7; k++) vm->hof_slot[k] = slot[k];
    vm->hof_bloom = bloom;
}
/* the index of the redirected method `mname` called with nargs arguments, or -1 */
static int hof_find(const SString *mname, int nargs) {
    for (int k = 0; k < 7; k++)
        if (mname->len == strlen(hof_names[k]) && memcmp(mname->dp, hof_names[k], mname->len) == 0)
            return nargs == (k == 6 ? 2 : 1) ? k : -1;
    return -1;
}

/* the rarely used interpreter state that must survive a switch between the two variants */
typedef struct RunCold { int nargs, call_kind, defer_mode; SpValue call_uev, ev, defer_ev; } RunCold;

#define RUN_LOOP_NAME run_loop_plain
#define RUN_LOOP_RECORDING 0
#include "vm_loop.inc"
#undef RUN_LOOP_NAME
#undef RUN_LOOP_RECORDING
#define RUN_LOOP_NAME run_loop_rec
#define RUN_LOOP_RECORDING 1
#include "vm_loop.inc"
#undef RUN_LOOP_NAME
#undef RUN_LOOP_RECORDING

static RunStatus run_loop(VM *vm) {
    /* run_loop is re-entered for every vm_call (sort comparators, map/filter callbacks...), and getenv is a linear scan of
     * the environment: read the two switches once. The values are idempotent, so a racing first call is harmless. */
    static int env_state = -1; /* -1 unread, else bit0 = print recorded paths, bit1 = TraceJIT on */
    int es = env_state;
    if (es < 0) {
        const char *te = getenv("SPRINT_TRACE_RECORD"), *tj = getenv("SPRINT_TRACE_JIT");
        /* TraceJIT is on unless SPRINT_TRACE_JIT=0 */
        es = (te && te[0] && te[0] != '0' ? 1 : 0) | (tj && tj[0] == '0' ? 0 : 2);
        env_state = es;
    }
    const int trace_jit_enabled = SP_JIT_TRACE && vm->jit_on && (es & 2);
    const int trace_record_enabled = es & 1;
    const int co = vm->sw_kind == SW_RESUME;   /* for vm_co_run */
    VMTraceCapture *trace_cap = NULL; /* created lazily by the variants at the first loop back edge */
    RunCold cold;
    cold.nargs = 0; cold.call_kind = FK_NORMAL; cold.defer_mode = FK_NORMAL;
    cold.call_uev = v_nil(); cold.ev = v_nil(); cold.defer_ev = v_nil();
    RunStatus st;
    int recording = 0;
    for (;;) {
        st = recording ? run_loop_rec(vm, &trace_cap, &cold, trace_jit_enabled, trace_record_enabled)
                       : run_loop_plain(vm, &trace_cap, &cold, trace_jit_enabled, trace_record_enabled);
        if (st == RS_SW_RECORD) recording = 1;
        else if (st == RS_SW_NORMAL) recording = 0;
        else break;
    }
    if (trace_cap) {
        /* a loop whose turns end in a yield is never seen whole: do not begin to record it at every resume */
        if (co && trace_cap->active && !trace_cap->is_side) proto_trace_reject((Proto *)(uintptr_t)trace_cap->root, trace_cap->header);
        vm_trace_capture_end(trace_cap);
    }
    return st;
}

/* Compiled code resumes a coroutine: a native function has just named it (vm->sw_*). It runs in an interpreter loop of its own until it stops or
 * ends; *out is what the resumer gets. 0: it ended with an error, which is in its err now. */
int lua_mv_wanted(const VM *vm, const Frame *f) {
    int next = 0;
    while (f->kind == FK_NORMAL && f > vm->frames) {   /* `return f()` hands on what f gave */
        next = *(--f)->pc;
        if (next != OP_RETURN) break;
    }
    return next == OP_POP || (next >= OP_Q_ONE && next <= OP_Q_MV4);
}
int vm_co_run(VM *vm, SpValue *out) {
    void *const rsp = vm->jit_rsp;
    const int fmax = vm->jit_fmax;
    Frame *const flim = vm->jit_flim;
    vm->sw_co->nested = 1;
    vm->native_depth++;
    SCoroutine *const co = vm->sw_co;
    RunStatus st;
    if (co->jr != NULL && !co->closing) {   /* it stopped in compiled code, and most likely stops there again: what the interpreter does at do_resume, without it */
        const SpValue v = co->lua_mode == 0U || vm->sw_n == 0 ? v_obj(T_ARRAY, vm->lua_none) : vm->sw_val;
        vm->sw_kind = SW_NONE;
        vm->sw_val = v_nil();
        exec_save(vm, &co->caller);
        co->resumer = vm->cur_co;
        if (vm->cur_co) vm->cur_co->status = CO_NORMAL;
        vm->cur_co = co;
        co->status = CO_RUNNING;
        exec_load(vm, &co->st);
        co->depth = vm->native_depth;
        if (jit_co_resume(vm, co, v) == JIT_YIELDED) { vm->co_out = 0; st = RS_OK; }
        else st = run_loop(vm);
    } else st = run_loop(vm);
    vm->native_depth--;
    vm->jit_rsp = rsp;
    vm->jit_fmax = fmax;
    vm->jit_flim = flim;
    if (st != RS_OK) return 0;
    *out = vm->bret;
    return 1;
}


/* ---------------------------------------------------------------- */
/* program start                                                     */
/* ---------------------------------------------------------------- */
#if SP_JIT
/* A callback that a native calls many times in a row (array.map / filter / reduce / sort): the checks vm_call makes on every call
 * (is it a plain function with exactly argc parameters, no rest / defaults) are made once; each call then only builds the frame and
 * runs the compiled unit. The unit is read again every call (it can be dropped), and anything unusual goes through vm_call. */
void vm_call_prep(VM *vm, SpValue fnv, int argc, VmCallPrep *cp) {
    cp->fn = fnv;
    cp->ok = 0;
    if (fnv.type != T_FUNCTION || !vm->jit_on) return;
    const Proto *jp = AS_FUNC(fnv)->proto;
    if (jp && argc == jp->nparams && argc == jp->nrequired && !jp->has_rest && jp->ndefaults == 0) cp->ok = 1;
}

int vm_call_prepped(VM *vm, const VmCallPrep *cp, int argc, const SpValue *argv, SpValue *ret) {
    if (cp->ok) {
        SFunc *jf = AS_FUNC(cp->fn);
        Proto *jp = jf->proto;
        JitUnit *ju = jp->junit;
        if (ju && vm->native_depth < vm->max_reentry && vm->nframes < vm->max_frames) {
            SpValue *fv = vm->sp;
            SpValue *nb = fv + 1;
            if ((char *)nb + ju->need + 8 * sizeof(SpValue) <= (char *)vm->stack_end) {
                fv[0] = cp->fn;
                for (int i = 0; i < argc; i++) nb[i] = argv[i];
                for (int i = argc; i < jp->nlocals; i++) nb[i] = v_nil();
                const int depth = vm->nframes;
                Frame *nf = &vm->frames[vm->nframes++];
                nf->fn = jf;
                nf->base = nb;
                nf->kind = FK_NORMAL;
                nf->dbase = vm->ndr;
                nf->uev = v_nil();
                nf->pc = jp->code;
                vm->sp = nb + jp->nlocals;
                vm->native_depth++;
                jit_run(vm, ju, nb);
                vm->native_depth--;
                if (vm->nframes == depth) {
                    *ret = fv[0];
                    vm->sp = fv;
                    return 0;
                }
                vm->frames[depth].kind = FK_BOUNDARY;
                vm->native_depth++;
                RunStatus jst = run_loop(vm);
                vm->native_depth--;
                vm->sp = fv;
                if (jst == RS_OK) {
                    *ret = vm->bret;
                    vm->bret = v_nil();
                    return 0;
                }
                return 1;
            }
        }
    }
    return vm_call(vm, cp->fn, argc, argv, ret);
}
#else
void vm_call_prep(VM *vm, SpValue fnv, int argc, VmCallPrep *cp) { (void)vm; (void)argc; cp->fn = fnv; cp->ok = 0; }
int vm_call_prepped(VM *vm, const VmCallPrep *cp, int argc, const SpValue *argv, SpValue *ret) { return vm_call(vm, cp->fn, argc, argv, ret); }
#endif

/* Call a Sprint value from a native (SPEC 20.5). The only C recursion in the
 * VM; bounded by max_native_reentry. Returns 1 with the error pending. */
static int vm_call_exact(VM *vm, SpValue fnv, int argc, const SpValue *argv, SpValue *ret);
/* Lua's rules for a call: missing arguments are nil, surplus ones are dropped, a table may have __call. The arguments are laid out anew on the
 * operand stack, where the GC sees them. */
static int vm_call_lua(VM *vm, SpValue fnv, int argc, const SpValue *argv, SpValue *ret) {
    SpValue callee = fnv;
    const int obj = fnv.type != T_FUNCTION && fnv.type != T_CLASS;
    if (obj && lua_callee(vm, &callee)) return 1;
    if (callee.type == T_CLASS) callee = v_obj(T_FUNCTION, AS_CLASS(callee)->ctor);
    int n = argc + obj, want = n;
    if (callee.type == T_FUNCTION) {
        const SFunc *f = AS_FUNC(callee);
        if (f->nat) { if (f->nat->max_args >= 0 && n > f->nat->max_args) want = f->nat->max_args; }
        else if (n < f->proto->nrequired) want = f->proto->nrequired;
        else if (!f->proto->has_rest && n > f->proto->nparams) want = f->proto->nparams;
    }
    if (!obj && want <= n) return vm_call_exact(vm, callee, want, argv, ret);
    SpValue *a = vm->sp;
    if (a + want + n + 16 > vm->stack_end) vm_fatal(vm, RS_MEMORY, "operand stack overflow");
    for (int i = 0; i < want; i++) a[i] = i >= n ? v_nil() : obj && i == 0 ? fnv : argv[i - obj];
    vm->sp = a + want;
    const int rc = vm_call_exact(vm, callee, want, a, ret);
    vm->sp = a;
    return rc;
}
int vm_call(VM *vm, SpValue fnv, int argc, const SpValue *argv, SpValue *ret) {
    if (__builtin_expect(vm->in_pure, 0)) return 1;   /* a native called by compiled code (jh_nat): refused, the interpreter makes the call again */
    return vm->lua ? vm_call_lua(vm, fnv, argc, argv, ret) : vm_call_exact(vm, fnv, argc, argv, ret);
}
static int vm_call_exact(VM *vm, SpValue fnv, int argc, const SpValue *argv, SpValue *ret) {
#if SP_JIT
    /* a callback (array.map(f), sort comparators, ...) whose function has compiled code runs it directly instead of entering the interpreter
     * loop. The frame is an ordinary one while the code runs (its return stores the result in the callee slot fv[0]); when the code leaves
     * for the interpreter, the frame becomes the boundary frame and run_loop finishes the call as usual. */
    if (fnv.type == T_FUNCTION && vm->jit_on) {
        SFunc *jf = AS_FUNC(fnv);
        Proto *jp = jf->proto;
        JitUnit *ju = jp ? jp->junit : NULL;
        if (ju && argc == jp->nparams && argc == jp->nrequired && !jp->has_rest && jp->ndefaults == 0 && vm->native_depth < vm->max_reentry &&
            vm->nframes < vm->max_frames) {
            SpValue *fv = vm->sp;
            SpValue *nb = fv + 1;
            if ((char *)nb + ju->need + 8 * sizeof(SpValue) <= (char *)vm->stack_end) {
                fv[0] = fnv;
                for (int i = 0; i < argc; i++) nb[i] = argv[i];
                for (int i = argc; i < jp->nlocals; i++) nb[i] = v_nil();
                const int depth = vm->nframes;
                Frame *nf = &vm->frames[vm->nframes++];
                nf->fn = jf;
                nf->base = nb;
                nf->kind = FK_NORMAL;
                nf->dbase = vm->ndr;
                nf->uev = v_nil();
                nf->pc = jp->code;
                vm->sp = nb + jp->nlocals;
                vm->native_depth++;
                jit_run(vm, ju, nb);
                vm->native_depth--;
                if (vm->nframes == depth) {   /* returned */
                    *ret = fv[0];
                    vm->sp = fv;
                    return 0;
                }
                vm->frames[depth].kind = FK_BOUNDARY;
                vm->native_depth++;
                RunStatus jst = run_loop(vm);
                vm->native_depth--;
                vm->sp = fv;
                if (jst == RS_OK) {
                    *ret = vm->bret;
                    vm->bret = v_nil();
                    return 0;
                }
                return 1;
            }
        }
    }
#endif
    if (fnv.type == T_CLASS) fnv = v_obj(T_FUNCTION, AS_CLASS(fnv)->ctor);
    if (check_callable(vm, &fnv, argc)) return 1;
    if (vm->lua && (vm->native_depth >= vm->max_reentry || vm->nframes >= vm->max_frames || vm->sp + argc + 1024 > vm->stack_end)) return vm_set_error(vm, E_RUNTIME, "stack overflow");
    if (vm->native_depth >= vm->max_reentry) vm_fatal(vm, RS_MEMORY, "native re-entry limit exceeded");
    SpValue *fv = vm->sp;
    if (fv + argc + 8 > vm->stack_end) vm_fatal(vm, RS_MEMORY, "operand stack overflow");
    fv[0] = fnv;
    for (int i = 0; i < argc; i++) fv[1 + i] = argv[i];
    SFunc *f = AS_FUNC(fnv);
    if (f->nat) {
        vm->sp = fv + argc + 1;
        int r = f->nat->fn(vm, argc, fv + 1, ret);
        vm->sp = fv;
        if (r == 3) {   /* the function in *ret is to be called with the same arguments */
            const SpValue h = *ret, a2[2] = {argc > 0 ? fv[1] : v_nil(), argc > 1 ? fv[2] : v_nil()};
            *ret = v_nil();
            return vm_call(vm, h, argc < 2 ? argc : 2, a2, ret);
        }
        if (r == 2) {
            vm->sw_kind = SW_NONE;
            return vm_set_error(vm, E_RUNTIME, "coroutines cannot be switched from a native callback");
        }
        return r;
    }
    Proto *p = f->proto;
    if (vm->nframes >= vm->max_frames) vm_fatal(vm, RS_MEMORY, "call depth limit exceeded (%d)", vm->max_frames);
    SpValue *nb = fv + 1;
    if (nb + p->nlocals + p->max_stack + 8 > vm->stack_end) vm_fatal(vm, RS_MEMORY, "operand stack limit exceeded");
    int filled = argc < p->nparams ? argc : p->nparams;
    SArray *ra = NULL;
    if (p->has_rest) {   /* the extra arguments are collected before the slots they sit in are cleared */
        int extra = argc > p->nparams ? argc - p->nparams : 0;
        ra = vm_new_array(vm, extra);
        for (int i = 0; i < extra; i++) (void)array_push(vm, ra, nb[p->nparams + i]);
    }
    for (int i = filled; i < p->nlocals; i++) nb[i] = v_nil();
    if (ra != NULL) nb[p->nparams] = v_obj(T_ARRAY, ra);
    Frame *nf = &vm->frames[vm->nframes++];
    nf->fn = f;
    nf->base = nb;
    nf->kind = FK_BOUNDARY;
    nf->dbase = vm->ndr;
    nf->uev = v_nil();
    uint32_t entry = 0;
    if (p->ndefaults > 0) {
        int k = argc - p->nrequired;
        if (k > p->ndefaults) k = p->ndefaults;
        entry = p->default_pcs[k];
    }
    nf->pc = p->code + entry;
    vm->sp = nb + p->nlocals;
#if SP_JIT
    if (vm->jit_on && !p->junit && argc == p->nparams && !p->has_rest && p->ndefaults == 0) {   /* a callback that keeps being called gets compiled (the fast path above runs it next time) */
        if (p->jcall > 1) p->jcall--;
        else (void)jit_call_hot(vm, f, nb);
    }
#endif
    vm->native_depth++;
    RunStatus st = run_loop(vm);
    vm->native_depth--;
    vm->sp = fv;
    if (st == RS_OK) {
        *ret = vm->bret;
        vm->bret = v_nil();
        return 0;
    }
    return 1;
}

static uint64_t prog_limit_left(const VM *vm) { return vm->lim.max_instructions ? vm->lim.max_instructions : UINT64_MAX; }

static void run_link_range(VM *vm, Program *prog, int from) {
    for (int i = from; i < prog->nlinks; i++) {
        const Link *l = &prog->links[i];
        if (l->kind == LINK_PRELUDE)
            vm->links[i] = lib_prelude_value(vm, lib_prelude_index(l->member, strlen(l->member)));
        else if (l->kind == LINK_MOD_VALUE)
            vm->links[i] = lib_module_value(vm, l->module);
        else {
            int found = 0;
            vm->links[i] = lib_module_export(vm, l->module, l->member, &found);
        }
    }
}

/* Modules compiled while the program runs (Lua chunks). The arrays compiled code points into were given room for them at the start. */
int vm_run_new_modules(VM *vm, Program *prog, int first_mod, int first_proto, int first_link, int first_slot) {
    if (prog->nslots > vm->slots_have || prog->nlinks > vm->links_have)
        return vm_set_error(vm, E_RUNTIME, "too many module variables for a program that loads modules while it runs");
    for (int i = first_slot; i < prog->nslots; i++) vm->slots[i] = v_uninit();
    for (int i = first_link; i < prog->nlinks; i++) vm->links[i] = v_nil();
    if (!vm->no_quicken) for (int i = first_proto; i < prog->nprotos; i++) vm_proto_quicken(prog->protos[i]);
    run_link_range(vm, prog, first_link);
    const int last_mod = prog->nmods;
    vm->mods_run = last_mod;   /* they run here, not in the main loop */
    for (int mi = first_mod; mi < last_mod; mi++) {
        SpValue r = v_nil();
        if (vm_call(vm, v_obj(T_FUNCTION, vm_new_closure_obj(vm, prog->protos[prog->mods[mi].entry_proto], 0)), 0, NULL, &r)) return 1;
    }
    return 0;
}

static RunStatus run_module(VM *vm, Program *prog, int mi) {
    Proto *entry = prog->protos[prog->mods[mi].entry_proto];
    SFunc *f = vm_new_closure_obj(vm, entry, 0);
    vm->stack[0] = v_obj(T_FUNCTION, f);
    SpValue *base = vm->stack + 1;
    for (int i = 0; i < entry->nlocals; i++) base[i] = v_nil();
    vm->sp = base + entry->nlocals;
    vm->nframes = 1;
    vm->frames[0].fn = f;
    vm->frames[0].base = base;
    vm->frames[0].pc = entry->code;
    vm->frames[0].kind = FK_NORMAL;
    vm->frames[0].dbase = 0;
    vm->frames[0].uev = v_nil();
    vm->ndr = 0;
    vm->ndv = 0;
    vm->nh = 0;
    return run_loop(vm);
}

RunStatus vm_run_program(VM *vm, Program *prog, int argc, char **argv) {
    unsigned trace_depth_base = vm_trace_capture_mark();
    vm->prog = prog;
    vm_hof_init(vm);
    vm->prog_argc = argc;
    vm->prog_argv = argv;
    int extra = 0;   /* a program that can load modules while it runs gets room for them (untouched pages cost nothing) */
    for (int i = 0; i < prog->nlinks && !extra; i++) if (prog->links[i].module && strcmp(prog->links[i].module, "_lua") == 0) extra = SP_EXTRA_SLOTS;
    vm->slots = malloc(sizeof(SpValue) * ((size_t)(prog->nslots ? prog->nslots : 1) + (size_t)extra));
    vm->links = malloc(sizeof(SpValue) * ((size_t)(prog->nlinks ? prog->nlinks : 1) + (size_t)extra));
    vm->slots_have = prog->nslots + extra;
    vm->links_have = prog->nlinks + extra;
    if (!vm->slots || !vm->links) return RS_MEMORY;
    for (int i = 0; i < prog->nslots; i++) vm->slots[i] = v_uninit();
    for (int i = 0; i < prog->nlinks; i++) vm->links[i] = v_nil();

    if (!vm->no_quicken) prog_quicken(prog);
    vm->ibank = prog_limit_left(vm);
    vm->ileft = 0;
    vm->fatal_armed = 1;
    if (setjmp(vm->fatal_jb) == 0) {
        run_link_range(vm, prog, 0);
        vm->result = RS_OK;
        const int nmods = prog->nmods;   /* modules loaded on the way run where they are loaded */
        for (int mi = 0; mi < nmods && vm->result == RS_OK; mi++) { const RunStatus mrs = run_module(vm, prog, mi); vm->result = (RunStatusInt)mrs; }
    } else {
        vm->result = vm->fatal_status;
    }
    vm->fatal_armed = 0;
    vm_trace_capture_restore(trace_depth_base); /* discard recorder frames skipped by a fatal longjmp */
    vm_out_flush(vm);
    return (RunStatus)vm->result;
}

/* REPL: the program grows between calls. Module slots and links are extended in place
 * (values already stored keep their indices) and only the new modules are run. */
RunStatus vm_run_chunk(VM *vm, Program *prog) {
    unsigned trace_depth_base = vm_trace_capture_mark();
    vm->prog = prog;
    vm_hof_init(vm);
    if (prog->nslots > vm->slots_have || !vm->slots) {
        SpValue *ns = realloc(vm->slots, sizeof(SpValue) * (size_t)(prog->nslots ? prog->nslots : 1));
        if (!ns) return RS_MEMORY;
        vm->slots = ns;
        for (int i = vm->slots_have; i < prog->nslots; i++) vm->slots[i] = v_uninit();
        vm->slots_have = prog->nslots;
    }
    int old_links = vm->links_have;
    if (prog->nlinks > vm->links_have || !vm->links) {
        SpValue *nl = realloc(vm->links, sizeof(SpValue) * (size_t)(prog->nlinks ? prog->nlinks : 1));
        if (!nl) return RS_MEMORY;
        vm->links = nl;
        for (int i = vm->links_have; i < prog->nlinks; i++) vm->links[i] = v_nil();
        vm->links_have = prog->nlinks;
    }
    if (!vm->no_quicken)
        for (int i = vm->protos_quick; i < prog->nprotos; i++) vm_proto_quicken(prog->protos[i]);
    vm->protos_quick = prog->nprotos;
    vm->ibank = prog_limit_left(vm);
    vm->ileft = 0;
    vm->fatal_armed = 1;
    if (setjmp(vm->fatal_jb) == 0) {
        run_link_range(vm, prog, old_links);
        vm->result = RS_OK;
        while (vm->mods_run < prog->nmods && vm->result == RS_OK) {
            int mi = vm->mods_run++;
            { const RunStatus mrs = run_module(vm, prog, mi); vm->result = (RunStatusInt)mrs; }
        }
    } else {
        vm->result = vm->fatal_status;
    }
    vm->mods_run = prog->nmods;
    vm->fatal_armed = 0;
    vm_trace_capture_restore(trace_depth_base); /* discard recorder frames skipped by a fatal longjmp */
    vm_out_flush(vm);
    return (RunStatus)vm->result;
}

void vm_print_uncaught(VM *vm, int use_json) {
    if (vm->result == RS_PANIC) {
        (void)fprintf(stderr, "panic: %s\n", vm->fatal_msg);
        return;
    }
    if (vm->result == RS_MEMORY || vm->result == RS_TIMEOUT) {
        (void)fprintf(stderr, "%s: %s\n", vm->result == RS_MEMORY ? "MemoryError" : "TimeoutError", vm->fatal_msg);
        return;
    }
    if (vm->uncaught.type != T_ERROR) return;
    SError *e = AS_ERROR(vm->uncaught);
    if (use_json) {
        (void)fprintf(stderr,
                      "{\"severity\":\"error\",\"kind\":\"%s\",\"code\":%d,\"message\":\"%s\",\"file\":\"%s\",\"line\":%d,\"column\":%d}\n",
                      e->kind->dp, e->code, e->message->dp, e->file->dp, e->line, e->col);
        return;
    }
    (void)fprintf(stderr, "error[%s]: %s\n  --> %s:%d:%d\ntrace (most recent call last):\n%s", e->kind->dp,
                  e->message->dp, e->file->dp, e->line, e->col, error_trace(vm, e)->dp);
}
