/* Array methods and method lookup (SPEC 8). */
#include "lib_int.h"

/* ---------------------------------------------------------------- */
/* array methods                                                     */
/* ---------------------------------------------------------------- */
static int am_append(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; (void)ret; return array_push(vm, AS_ARRAY(argv[0]), argv[1]); }
static int am_extend(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    if (argv[1].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "extend() requires an array");
    SArray *a = AS_ARRAY(argv[0]), *b = AS_ARRAY(argv[1]);
    int64_t n = b->len;
    array_reserve(vm, a, a->len + n);
    if (n > 0 && a->len > 0 && array_packed(a) && array_packed(b) && a->h.xt == b->h.xt) {   /* same packed element type: one copy (a.extend(a) too: the source is the old half) */
        memcpy((char *)a->data + (size_t)a->len * sizeof(int64_t), b->data, (size_t)n * sizeof(int64_t));
        a->len += n;
        return 0;
    }
    for (int64_t i = 0; i < n; i++) (void)array_push(vm, a, array_get(b, i));   /* n was read first: a.extend(a) adds the old elements once */
    return 0;
}
static int am_insert(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    int64_t i;
    if (need_int(vm, argv[1], "index", &i)) return 1;
    SArray *a = AS_ARRAY(argv[0]);
    if (i < 0 || i > a->len) return vm_set_error(vm, E_INDEX, "insert() index out of range");
    (void)array_push(vm, a, argv[2]);   /* the new element at the end settles type, layout and room ... */
    {   /* ... then it moves to its place */
        const size_t es = array_esize(a);
        char *d = (char *)a->data;
        memmove(d + (size_t)(i + 1) * es, d + (size_t)i * es, (size_t)(a->len - 1 - i) * es);
        array_set(vm, a, i, argv[2]);
    }
    return 0;
}
static int am_pop(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    SArray *a = AS_ARRAY(argv[0]);
    if (a->len == 0) return vm_set_error(vm, E_INDEX, "pop() from an empty array");
    *ret = array_get(a, a->len - 1);
    a->len--;
    return 0;
}
static int am_remove_at(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t i;
    if (need_int(vm, argv[1], "index", &i)) return 1;
    SArray *a = AS_ARRAY(argv[0]);
    if (i < 0 || i >= a->len) return vm_set_error(vm, E_INDEX, "remove_at() index out of range");
    *ret = array_get(a, i);
    memmove((char *)a->data + (size_t)i * array_esize(a), (char *)a->data + (size_t)(i + 1) * array_esize(a), (size_t)(a->len - i - 1) * array_esize(a));
    a->len--;
    return 0;
}
static int am_clear(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)vm; (void)argc; (void)ret; AS_ARRAY(argv[0])->len = 0; return 0; }
static int am_reserve(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    int64_t n;
    if (need_int(vm, argv[1], "capacity", &n)) return 1;
    if (n < 0) return vm_set_error(vm, E_VALUE, "capacity must not be negative");
    array_reserve(vm, AS_ARRAY(argv[0]), n);
    return 0;
}
static int am_capacity(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)vm; (void)argc; *ret = v_int(AS_ARRAY(argv[0])->cap); return 0; }
static int am_slice(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SArray *a = AS_ARRAY(argv[0]);
    int64_t s, e = a->len;
    if (need_int(vm, argv[1], "start", &s)) return 1;
    if (argc > 2 && need_int(vm, argv[2], "end", &e)) return 1;
    if (s < 0 || e < 0 || s > a->len || e > a->len) return vm_set_error(vm, E_INDEX, "slice out of range for array of length %lld", (long long)a->len);
    if (s > e) return vm_set_error(vm, E_VALUE, "slice start is after end");
    *ret = v_obj(T_ARRAY, array_slice(vm, a, s, e));
    return 0;
}
static int am_copy(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    SArray *a = AS_ARRAY(argv[0]);
    *ret = v_obj(T_ARRAY, array_slice(vm, a, 0, a->len));
    return 0;
}
static int am_index_of(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)vm; (void)argc;
    const SArray *a = AS_ARRAY(argv[0]);
    const SpValue key = argv[1];
    const int64_t n = a->len;
    *ret = v_int(-1);
    if (array_packed(a) && ((a->h.xt == (uint8_t)T_INT && key.type == T_INT) || (a->h.xt == (uint8_t)T_FLOAT && key.type == T_FLOAT))) {
        /* an int array searched for an int, a float array for a float: compare the 8-byte payloads (float == is the language's equality, NaN never matches) */
        if (key.type == T_INT) {
            const int64_t *d = (const int64_t *)a->data;
            for (int64_t i = 0; i < n; i++) if (d[i] == key.as.i) { *ret = v_int(i); break; }
        } else {
            const double *d = (const double *)a->data;
            for (int64_t i = 0; i < n; i++) {
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wfloat-equal"
#endif
                if (d[i] == key.as.f) { *ret = v_int(i); break; }
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
            }
        }
        return 0;
    }
    if (!array_packed(a) && key.type == T_STRING) {   /* strings: pointer, length, cached hash, then bytes */
        const SString *k = AS_STR(key);
        const SpValue *d = (const SpValue *)a->data;
        for (int64_t i = 0; i < n; i++) {
            if (d[i].type != T_STRING) continue;
            const SString *e = AS_STR(d[i]);
            if (e == k || (e->len == k->len && (!e->hash || !k->hash || e->hash == k->hash) && memcmp(e->dp, k->dp, k->len) == 0)) { *ret = v_int(i); break; }
        }
        return 0;
    }
    for (int64_t i = 0; i < n; i++) if (value_eq(array_get(a, i), key)) { *ret = v_int(i); break; }
    return 0;
}
static int am_contains(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SpValue r;
    (void)am_index_of(vm, argc, argv, &r);
    *ret = v_bool(r.as.i >= 0);
    return 0;
}
/* x in c: element of an array, substring of a string, key of a table (SPEC 7.12) */
int n_in(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    SpValue a[2] = {argv[1], argv[0]};
    switch (argv[1].type) {
    case T_ARRAY: return am_contains(vm, 2, a, ret);
    case T_STRING: return sm_contains(vm, 2, a, ret);
    case T_TABLE: return n_has(vm, 2, a, ret);
    case T_ITERATOR: {
        int has = 0;
        if (range_has(argv[1], argv[0], &has)) { *ret = v_bool(has); return 0; }
        return vm_set_error(vm, E_TYPE, "'in' requires an array, string, table or range, not iterator");
    }
    default: return vm_set_error(vm, E_TYPE, "'in' requires an array, string or table, not %s", type_name(argv[1]));
    }
}
static int am_reverse(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)vm; (void)argc; (void)ret;
    SArray *a = AS_ARRAY(argv[0]);
    if (array_packed(a)) {
        int64_t *d = (int64_t *)a->data;
        for (int64_t i = 0, j = a->len - 1; i < j; i++, j--) { const int64_t t = d[i]; d[i] = d[j]; d[j] = t; }
    } else {
        SpValue *d = (SpValue *)a->data;
        for (int64_t i = 0, j = a->len - 1; i < j; i++, j--) { const SpValue t = d[i]; d[i] = d[j]; d[j] = t; }
    }
    return 0;
}
static int am_join(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (need_str(vm, argv[1], "separator")) return 1;
    return arr_join(vm, AS_ARRAY(argv[0]), AS_STR(argv[1]), ret);
}

static int sort_less(VM *vm, SpValue cmp, const VmCallPrep *cp, SpValue a, SpValue b, int *less) {
    if (cmp.type != T_NIL) {
        SpValue args[2] = {a, b};
        SpValue r;
        if (vm_call_prepped(vm, cp, 2, args, &r)) return 1;
        *less = TRUTHY(r);
        return 0;
    }
    int c, un = 0;
    if (IS_NUM(a) && IS_NUM(b)) c = num_cmp(a, b, &un);
    else if (a.type == T_STRING && b.type == T_STRING) {
        SString *x = AS_STR(a), *y = AS_STR(b);
        size_t n = x->len < y->len ? x->len : y->len;
        c = memcmp(x->dp, y->dp, n);
        if (c == 0) c = x->len < y->len ? -1 : x->len > y->len;
    } else {
        return vm_set_error(vm, E_TYPE, "cannot sort %s with %s", type_name(a), type_name(b));
    }
    if (un) return vm_set_error(vm, E_TYPE, "cannot sort NaN");
    *less = c < 0;
    return 0;
}

/* Arrays of plain ints sort in place on a temporary key array (equal ints are indistinguishable, so stability is moot):
 * introsort -- median-of-three quicksort, insertion sort for small ranges, heapsort when the recursion gets deep. */
static void keys_heapsort(int64_t *a, int64_t n) {
    for (int64_t s = n / 2 - 1; s >= 0; s--) {
        int64_t i = s;
        for (;;) {
            int64_t l = 2 * i + 1, m = i;
            if (l < n && a[l] > a[m]) m = l;
            if (l + 1 < n && a[l + 1] > a[m]) m = l + 1;
            if (m == i) break;
            int64_t t = a[i]; a[i] = a[m]; a[m] = t;
            i = m;
        }
    }
    for (int64_t e = n - 1; e > 0; e--) {
        int64_t t = a[0]; a[0] = a[e]; a[e] = t;
        int64_t i = 0;
        for (;;) {
            int64_t l = 2 * i + 1, m = i;
            if (l < e && a[l] > a[m]) m = l;
            if (l + 1 < e && a[l + 1] > a[m]) m = l + 1;
            if (m == i) break;
            int64_t u = a[i]; a[i] = a[m]; a[m] = u;
            i = m;
        }
    }
}

static void keys_sort(int64_t *a, int64_t n) {
    typedef struct { int64_t lo, hi; int d; } Rng;
    Rng stk[96];
    int sp = 0, d0 = 0;
    for (int64_t m = n; m > 1; m >>= 1) d0 += 2;
    stk[sp++] = (Rng){0, n - 1, d0};
    while (sp) {
        Rng r = stk[--sp];
        int64_t lo = r.lo, hi = r.hi;
        int d = r.d;
        while (hi - lo > 16) {
            if (d-- == 0) { keys_heapsort(a + lo, hi - lo + 1); hi = lo; break; }
            int64_t x = a[lo], y = a[lo + (hi - lo) / 2], z = a[hi], t;
            if (x > y) { t = x; x = y; y = t; }
            if (y > z) { t = y; y = z; z = t; }
            if (x > y) { t = x; x = y; y = t; }
            int64_t i = lo, j = hi;
            while (i <= j) {
                while (a[i] < y) i++;
                while (a[j] > y) j--;
                if (i <= j) { t = a[i]; a[i] = a[j]; a[j] = t; i++; j--; }
            }
            if (j - lo < hi - i) { stk[sp++] = (Rng){i, hi, d}; hi = j; }
            else { stk[sp++] = (Rng){lo, j, d}; lo = i; }
        }
        for (int64_t i = lo + 1; i <= hi; i++) {
            int64_t v = a[i], j = i - 1;
            while (j >= lo && a[j] > v) { a[j + 1] = a[j]; j--; }
            a[j + 1] = v;
        }
    }
}

/* give an array's storage back at once (the temporaries of sort would otherwise stay until the next collection) */
static void arr_release(VM *vm, SArray *x) {
    if (array_inline(x)) x->data = NULL;   /* the elements live in the object block: nothing to give back */
    else x->data = vm_mem(vm, x->data, (size_t)x->cap * array_esize(x), 0);
    x->cap = 0;
    x->len = 0;
}

/* Stable merge sort on a work copy; the temporary arrays sit on the operand stack so that the GC sees them while cmp
 * runs. A comparison function is user code, which may change the array: that case keeps a snapshot to detect it. */
static int am_sort(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)ret;
    SpValue cmp = argc > 1 ? argv[1] : v_nil();
    if (cmp.type != T_NIL && cmp.type != T_FUNCTION && cmp.type != T_CLASS)
        return vm_set_error(vm, E_TYPE, "sort() comparison must be a function, not %s", type_name(cmp));
    SArray *a = AS_ARRAY(argv[0]);
    int64_t n = a->len;
    if (n < 2) return 0;
    if (cmp.type == T_NIL) {
        int64_t i = 0;
        if (array_packed(a) && a->h.xt == (uint8_t)T_INT) { keys_sort((int64_t *)a->data, n); return 0; }   /* packed ints: sorted where they are */
        while (i < n && array_get(a, i).type == T_INT) i++;
        if (i == n) {
            int64_t *keys = vm_mem(vm, NULL, 0, (size_t)n * sizeof *keys);
            for (i = 0; i < n; i++) keys[i] = array_get(a, i).as.i;
            keys_sort(keys, n);
            for (i = 0; i < n; i++) array_set(vm, a, i, v_int(keys[i]));
            (void)vm_mem(vm, keys, (size_t)n * sizeof *keys, 0);
            return 0;
        }
    }
    if (cmp.type == T_FUNCTION && vm->jit_on && AS_FUNC(cmp)->proto != NULL && AS_FUNC(cmp)->nat == NULL) {
        /* a comparison that is a leaf integer predicate (`func(x, y): x > y`) over an array of ints: the same merge sort on plain ints, calling the compiled
         * predicate directly. A call it cannot answer (an overflow) abandons this attempt and the general path below sorts as before (the predicate has no side effects). */
        Proto *cp = AS_FUNC(cmp)->proto;
        int64_t i = 0;
        while (i < n && array_get(a, i).type == T_INT) i++;
        if (i == n && cp->nparams == 2 && cp->nrequired == 2 && !cp->has_rest && cp->ndefaults == 0) {
            if (!cp->leaf_tried) { cp->leaf_tried = 1; cp->leaf = jit_leaf_compile(vm, cp); }
            if (cp->leaf != NULL && jit_leaf_is_bool(cp->leaf)) {
                typedef struct { int64_t v, redo; } LeafRet;
                void *lfp = jit_leaf_fn(cp->leaf);
                LeafRet (*lf)(int64_t, int64_t, int64_t) = (LeafRet (*)(int64_t, int64_t, int64_t))(uintptr_t)lfp;
                int64_t *src = vm_mem(vm, NULL, 0, (size_t)n * sizeof *src), *dst = vm_mem(vm, NULL, 0, (size_t)n * sizeof *dst);
                int ok = 1;
                for (i = 0; i < n; i++) src[i] = array_get(a, i).as.i;
                for (int64_t w = 1; w < n && ok; w *= 2) {
                    for (int64_t lo = 0; lo < n && ok; lo += 2 * w) {
                        const int64_t mid = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n;
                        int64_t x = lo, y = mid, k = lo;
                        while (x < mid && y < hi) {
                            const LeafRet r = lf(src[y], src[x], 0);
                            if (r.redo) { ok = 0; break; }
                            dst[k++] = r.v ? src[y++] : src[x++];
                        }
                        if (!ok) break;
                        while (x < mid) dst[k++] = src[x++];
                        while (y < hi) dst[k++] = src[y++];
                    }
                    int64_t *t = src; src = dst; dst = t;
                }
                if (ok) for (i = 0; i < n; i++) array_set(vm, a, i, v_int(src[i]));
                (void)vm_mem(vm, src, (size_t)n * sizeof *src, 0);
                (void)vm_mem(vm, dst, (size_t)n * sizeof *dst, 0);
                if (ok) return 0;
            }
        }
    }
    int user = cmp.type != T_NIL;
    SpValue *base = vm->sp;
    SArray *snap = user ? vm_new_array(vm, n) : NULL, *work = vm_new_array(vm, n), *scratch = vm_new_array(vm, n);
    int nroot = 0;
    if (user) base[nroot++] = v_obj(T_ARRAY, snap);
    base[nroot++] = v_obj(T_ARRAY, work);
    base[nroot++] = v_obj(T_ARRAY, scratch);
    vm->sp = base + nroot;
    for (int64_t i = 0; i < n; i++) array_boxed(work)[i] = array_get(a, i);
    if (user) for (int64_t i = 0; i < n; i++) array_boxed(snap)[i] = array_get(a, i);
    if (user) snap->len = n;
    work->len = scratch->len = n;
    int err = 0;
    VmCallPrep cp;
    vm_call_prep(vm, cmp, 2, &cp);
    SpValue *src = array_boxed(work), *dst = array_boxed(scratch);
    for (int64_t w = 1; w < n && !err; w *= 2) {
        for (int64_t lo = 0; lo < n && !err; lo += 2 * w) {
            int64_t mid = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n;
            int64_t i = lo, j = mid, k = lo;
            while (i < mid && j < hi && !err) {
                int less = 0;
                if (sort_less(vm, cmp, &cp, src[j], src[i], &less)) { err = 1; break; }
                dst[k++] = less ? src[j++] : src[i++];
            }
            if (err) break;
            while (i < mid) dst[k++] = src[i++];
            while (j < hi) dst[k++] = src[j++];
        }
        SpValue *t = src; src = dst; dst = t;
    }
    vm->sp = base;
    if (err) return 1;
    int changed = a->len != n;
    for (int64_t i = 0; user && !changed && i < n; i++)
        if (!sp_same(array_get(a, i), array_boxed(snap)[i])) changed = 1;
    if (changed) return vm_set_error(vm, E_RUNTIME, "array was modified during sort()");
    for (int64_t i = 0; i < n; i++) array_set(vm, a, i, src[i]);
    arr_release(vm, work);
    arr_release(vm, scratch);
    if (user) arr_release(vm, snap);
    return 0;
}

/* Higher-order methods. The callback is user code (SPEC App. B); the array is
 * re-checked against its current length on every step, like `for`. */
enum { H_EACH, H_MAP, H_FILTER, H_ANY, H_ALL, H_FIND, H_REDUCE };

static int hof(VM *vm, SpValue *argv, SpValue *ret, int mode) {
    SpValue fn = argv[1];
    if (fn.type != T_FUNCTION && fn.type != T_CLASS)
        return vm_set_error(vm, E_TYPE, "callback must be a function, not %s", type_name(fn));
    SArray *a = AS_ARRAY(argv[0]);
    SpValue *base = vm->sp;
    SArray *out = NULL;
    if (mode == H_MAP || mode == H_FILTER) {
        out = vm_new_array(vm, mode == H_MAP ? a->len : 4);
        base[0] = v_obj(T_ARRAY, out);
        vm->sp = base + 1;
    }
    SpValue acc = mode == H_REDUCE ? argv[2] : v_nil();
    if (mode == H_REDUCE) {
        base[0] = acc; /* keep the accumulator rooted */
        vm->sp = base + 1;
    }
    *ret = v_nil();
    if (mode == H_ANY) *ret = v_bool(0);
    if (mode == H_ALL) *ret = v_bool(1);
    int err = 0;
    VmCallPrep cp;
    vm_call_prep(vm, fn, mode == H_REDUCE ? 2 : 1, &cp);
    for (int64_t i = 0; i < a->len && !err; i++) {
        SpValue item = array_get(a, i), args[2], r;
        int n = 1;
        args[0] = item;
        if (mode == H_REDUCE) { args[0] = acc; args[1] = item; n = 2; }
        if (vm_call_prepped(vm, &cp, n, args, &r)) { err = 1; break; }
        switch (mode) {
        case H_EACH: break;
        case H_MAP: err = array_push(vm, out, r); break;
        case H_FILTER: if (sp_truthy(r)) err = array_push(vm, out, item); break;
        case H_ANY: if (sp_truthy(r)) { *ret = v_bool(1); i = a->len; } break;
        case H_ALL: if (!sp_truthy(r)) { *ret = v_bool(0); i = a->len; } break;
        case H_FIND: if (sp_truthy(r)) { *ret = item; i = a->len; } break;
        case H_REDUCE: acc = r; base[0] = acc; break;
        default: break;
        }
    }
    vm->sp = base;
    if (err) return 1;
    if (mode == H_MAP || mode == H_FILTER) *ret = v_obj(T_ARRAY, out);
    if (mode == H_REDUCE) *ret = acc;
    return 0;
}
static int am_each(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; return hof(vm, argv, ret, H_EACH); }
static int am_map(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; return hof(vm, argv, ret, H_MAP); }
static int am_filter(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; return hof(vm, argv, ret, H_FILTER); }
static int am_any(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; return hof(vm, argv, ret, H_ANY); }
static int am_all(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; return hof(vm, argv, ret, H_ALL); }
static int am_find(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; return hof(vm, argv, ret, H_FIND); }
static int am_reduce(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; return hof(vm, argv, ret, H_REDUCE); }

static const NativeDesc array_methods[] = {
    {"each", 2, 2, am_each}, {"map", 2, 2, am_map}, {"filter", 2, 2, am_filter},
    {"any", 2, 2, am_any}, {"all", 2, 2, am_all}, {"find", 2, 2, am_find}, {"reduce", 3, 3, am_reduce},
    {"append", 2, 2, am_append}, {"extend", 2, 2, am_extend}, {"insert", 3, 3, am_insert},
    {"pop", 1, 1, am_pop}, {"remove_at", 2, 2, am_remove_at}, {"clear", 1, 1, am_clear},
    {"reserve", 2, 2, am_reserve}, {"capacity", 1, 1, am_capacity}, {"slice", 2, 3, am_slice},
    {"copy", 1, 1, am_copy}, {"index_of", 2, 2, am_index_of}, {"contains", 2, 2, am_contains},
    {"reverse", 1, 1, am_reverse}, {"join", 2, 2, am_join}, {"sort", 1, 2, am_sort},
    {NULL, 0, 0, NULL}};

/* Open-addressing tables over the method name hash, built on first use. */
enum { MT_SIZE = 128 };
static const NativeDesc *mtab[2][MT_SIZE];
static atomic_int mtab_state; /* 0 = unbuilt, 1 = building, 2 = ready (thread-safe lazy init) */

static void mtab_build(void) {
    int exp = 0;
    if (!atomic_compare_exchange_strong(&mtab_state, &exp, 1)) {
        while (atomic_load_explicit(&mtab_state, memory_order_acquire) != 2) { /* another VM thread is building */ }
        return;
    }
    for (int t = 0; t < 2; t++) {
        const NativeDesc *tbl = t == 0 ? array_methods : string_methods;
        for (const NativeDesc *d = tbl; d->name; d++) {
            uint32_t i = sp_hash_bytes(d->name, strlen(d->name)) & (MT_SIZE - 1);
            while (mtab[t][i]) i = (i + 1) & (MT_SIZE - 1);
            mtab[t][i] = d;
        }
    }
    atomic_store_explicit(&mtab_state, 2, memory_order_release);
}

static const NativeDesc *find_method(int type, const char *name, size_t len, uint32_t hash) {
    if (atomic_load_explicit(&mtab_state, memory_order_acquire) != 2) mtab_build();
    const NativeDesc *const *tab = mtab[type == T_ARRAY ? 0 : 1];
    for (uint32_t i = hash & (MT_SIZE - 1); tab[i]; i = (i + 1) & (MT_SIZE - 1))
        if (strncmp(tab[i]->name, name, len) == 0 && tab[i]->name[len] == 0) return tab[i];
    return NULL;
}

int sp_invoke_method_exists(int type, const char *name, size_t len) { return find_method(type, name, len, sp_hash_bytes(name, len)) != NULL; }

int lib_invoke_builtin_method_s(VM *vm, SpValue recv, const SString *name, int argc, SpValue *argv, SpValue *ret, int *found) {
    const NativeClass *ncls = recv.type == T_NATIVE ? AS_NATIVE(recv)->cls : NULL;
    size_t slot = (((uintptr_t)name >> 4) ^ ((uintptr_t)ncls >> 4) ^ (size_t)recv.type) & 255u;
    struct MCacheEnt *e = &vm->mcache[slot];
    const NativeDesc *d;
    if (e->name == name && e->ncls == ncls && e->type == recv.type) {
        d = e->d;
    } else {
        d = NULL;
        if (ncls) {
            for (const NativeDesc *m = ncls->methods; m && m->name; m++)
                if (strncmp(m->name, name->dp, name->len) == 0 && m->name[name->len] == 0) { d = m; break; }
        } else {
            d = find_method(recv.type, name->dp, name->len, str_hash_peek(name));
        }
        if (d) { e->name = name; e->ncls = ncls; e->type = recv.type; e->d = d; }
    }
    *found = d != NULL;
    if (!d) return 0;
    if (argc < d->min_args || (d->max_args >= 0 && argc > d->max_args))
        return vm_set_error(vm, E_TYPE, "%s.%s() called with %d argument%s", type_name(recv), d->name, argc - 1, argc - 1 == 1 ? "" : "s");
    return d->fn(vm, argc, argv, ret);
}

int lib_invoke_builtin_method(VM *vm, SpValue recv, const char *name, size_t len, uint32_t hash, int argc,
                              SpValue *argv, SpValue *ret, int *found) {
    const NativeDesc *d = NULL;
    if (recv.type == T_NATIVE) {
        for (const NativeDesc *m = AS_NATIVE(recv)->cls->methods; m && m->name; m++)
            if (strncmp(m->name, name, len) == 0 && m->name[len] == 0) { d = m; break; }
    } else {
        d = find_method(recv.type, name, len, hash);
    }
    *found = d != NULL;
    if (!d) return 0;
    if (argc < d->min_args || (d->max_args >= 0 && argc > d->max_args))
        return vm_set_error(vm, E_TYPE, "%s.%s() called with %d argument%s", type_name(recv), d->name, argc - 1, argc - 1 == 1 ? "" : "s");
    return d->fn(vm, argc, argv, ret);
}

/* the array methods that run no Sprint code (the JIT calls these through a helper); NULL for any other name */
const NativeDesc *lib_array_plain_method(const SString *name) {
    static const char *const ok[] = {"insert", "remove_at", "clear", "capacity", "slice", "copy", "index_of", "contains", "reverse", "reserve", "extend", NULL};
    if (!name) return NULL;
    for (const char *const *q = ok; *q; q++) {
        const size_t n = strlen(*q);
        if (n != name->len || memcmp(*q, name->dp, n) != 0) continue;
        for (const NativeDesc *d = array_methods; d->name; d++) if (strcmp(d->name, *q) == 0) return d;
    }
    return NULL;
}
