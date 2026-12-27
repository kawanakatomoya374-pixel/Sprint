/* Values, objects, strings, arrays, equality and ordering. */
#if defined(__linux__) && !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE   /* madvise */
#endif
#include "value_int.h"
#if !defined(__wasi__) && !defined(_WIN32)
#include <sys/mman.h>
#endif

/* ---------------------------------------------------------------- */
/* error names                                                       */
/* ---------------------------------------------------------------- */
static const struct { int code; const char *name; } kind_names[] = {
    {E_TYPE, "TypeError"}, {E_NAME, "NameError"}, {E_INDEX, "IndexError"},
    {E_KEY, "KeyError"}, {E_MATCH, "MatchError"}, {E_ARITH, "ArithmeticError"},
    {E_IMPORT, "ImportError"}, {E_IO, "IOError"}, {E_CONST, "ConstError"},
    {E_ASSERT, "AssertionError"}, {E_RUNTIME, "RuntimeError"}, {E_PARSE, "ParseError"},
    {E_PERM, "PermissionError"}, {E_LEX, "LexError"}, {E_VALUE, "ValueError"},
    {E_OVERRIDE, "OverrideError"}, {E_LOAD, "LoadError"}, {E_MEMORY, "MemoryError"},
    {E_TIMEOUT, "TimeoutError"}, {E_PANIC, "Panic"},
};

const char *err_kind_name(int code) {
    for (size_t i = 0; i < sizeof kind_names / sizeof kind_names[0]; i++)
        if (kind_names[i].code == code) return kind_names[i].name;
    return "Error";
}

/* kinds the program may construct with error(kind, ...) -- catchable runtime kinds only */
int err_kind_code(const char *name, size_t len) {
    for (size_t i = 0; i < sizeof kind_names / sizeof kind_names[0]; i++) {
        if (strlen(kind_names[i].name) == len && memcmp(kind_names[i].name, name, len) == 0) {
            switch (kind_names[i].code) {
            case E_TYPE: case E_NAME: case E_INDEX: case E_KEY: case E_MATCH: case E_ARITH:
            case E_IO: case E_ASSERT: case E_RUNTIME: case E_PERM: case E_VALUE:
                return kind_names[i].code;
            default:
                return -1; /* diagnostic / fatal kind: not constructible */
            }
        }
    }
    return 0; /* user-defined kind */
}

/* ---------------------------------------------------------------- */
/* memory                                                            */
/* ---------------------------------------------------------------- */
void limits_default(Limits *l) {
    memset(l, 0, sizeof *l);
    l->max_heap_bytes = 268435456ull;
    l->max_call_depth = 1024;
    l->max_operand_stack = 65536;
    l->max_handlers = 1024;
    l->max_trace_frames = 64;
    l->stdout_buffer_bytes = 65536;
    l->max_string_bytes = 67108864ull;
    l->max_array_length = 16777216ull;
    l->max_table_entries = 16777216ull;
    l->max_instructions = 0;
    l->max_defer_records = 1024;
    l->max_defer_values = 8192;
}

void *vm_mem(VM *vm, void *p, size_t old, size_t nw) {
    if (nw == 0) {
        free(p);
        vm->bytes -= old;
        return NULL;
    }
    if (nw > old && vm->bytes + (nw - old) > vm->lim.max_heap_bytes)
        vm_fatal(vm, RS_MEMORY, "heap limit exceeded (%llu bytes)", (unsigned long long)vm->lim.max_heap_bytes);
    void *q = realloc(p, nw);
    if (!q) vm_fatal(vm, RS_MEMORY, "out of memory");
    vm->bytes = vm->bytes - old + nw;
#ifdef MADV_HUGEPAGE
    /* A block of many megabytes (the entries of a table of millions) asks for huge pages: one page fault per 2 MB instead of 512.
     * The range is rounded outwards: a block of its own mapping is then advised as a whole, and realloc can still move it with
     * mremap (a mapping split in two cannot be). A refusal changes nothing. */
    if (nw >= ((size_t)4U << 20U) && nw > old) {
        const uintptr_t from = (uintptr_t)q & ~(uintptr_t)4095U, to = ((uintptr_t)q + nw + 4095U) & ~(uintptr_t)4095U;
        (void)madvise((void *)from, (size_t)(to - from), MADV_HUGEPAGE);
    }
#endif
    return q;
}

/* Small objects come from per-VM size-class pools (no malloc/free per object).
 * Chunks are only returned to the system in vm_free. */
enum { POOL_MAX = SP_POOL_MAX, POOL_CHUNK = 65536 };
static char pool_empty_sentinel;

void value_vm_init(VM *vm) {
    if (vm == NULL) return;
    /* Both pointers refer to the same real object, so the initial subtraction
     * in pool_alloc is defined and yields zero without a per-allocation NULL branch. */
    vm->pool_cur = &pool_empty_sentinel;
    vm->pool_end = &pool_empty_sentinel;
}

static void *pool_carve(VM *vm, size_t csz) {
    if ((size_t)(vm->pool_end - vm->pool_cur) < csz) {
        char *ch = malloc(POOL_CHUNK);
        if (!ch) vm_fatal(vm, RS_MEMORY, "out of memory");
        if (vm->npool_chunks == vm->cappool_chunks) {
            int nc = vm->cappool_chunks ? vm->cappool_chunks * 2 : 16;
            void **np = realloc(vm->pool_chunks, (size_t)nc * sizeof *np);
            if (!np) { free(ch); vm_fatal(vm, RS_MEMORY, "out of memory"); }
            vm->pool_chunks = np;
            vm->cappool_chunks = nc;
        }
        vm->pool_chunks[vm->npool_chunks++] = ch;
        vm->pool_cur = ch;
        vm->pool_end = ch + POOL_CHUNK;
    }
    void *const p = vm->pool_cur;
    vm->pool_cur += csz;
    return p;
}
static inline void *pool_alloc(VM *vm, size_t size) {
    const size_t c = (size + 15) >> 4;
    void **const list = size <= POOL_MAX ? &vm->pool_free[c] : &vm->pool_big[c - 17U];
    void *const p = *list;
    if (p) { *list = *(void **)p; return p; }
    return pool_carve(vm, c << 4);
}

/* zsize: how many leading bytes start out zeroed. The rest is left as the allocator returned it, for callers that
 * overwrite it completely right away (string payloads: zeroing them first doubled the cost of every concatenation). */
static void *new_obj_z(VM *vm, size_t size, size_t zsize, int type, int with_id) {
    Obj *o;
    if (size <= SP_POOL_BIG) {
        if (vm->bytes + size > vm->lim.max_heap_bytes)
            vm_fatal(vm, RS_MEMORY, "heap limit exceeded (%llu bytes)", (unsigned long long)vm->lim.max_heap_bytes);
        o = pool_alloc(vm, size);
        vm->bytes += size;
    } else {
        o = vm_mem(vm, NULL, 0, size);
    }
    memset(o, 0, zsize);
    o->type = (uint8_t)type;
    o->id = with_id ? ++vm->next_id : 0u;
    o->next = vm->objs;
    vm->objs = o;
    return o;
}
void *new_obj(VM *vm, size_t size, int type, int with_id) { return new_obj_z(vm, size, size, type, with_id); }

/* size of the object header block as allocated by new_obj */
static size_t obj_hdr_size(const Obj *o) {
    switch (o->type) {
    case T_STRING: return ((const SString *)o)->dp != ((const SString *)o)->idata ? offsetof(SString, idata) : offsetof(SString, idata) + ((const SString *)o)->len + 1;
    case T_ARRAY: return sizeof(SArray) + (size_t)((const SArray *)o)->h.icap * sizeof(SpValue);
    case T_TABLE: return sizeof(STable) + (size_t)((const STable *)o)->h.icap * sizeof(TEntry);
    case T_FUNCTION: return sizeof(SFunc) + (size_t)((const SFunc *)o)->h.icap * sizeof(SCell *);
    case T_CELL: return sizeof(SCell);
    case T_CLASS: return sizeof(SClass);
    case T_COROUTINE: return sizeof(SCoroutine);
    case T_INSTANCE: return offsetof(SInstance, slots) + (size_t)((const SInstance *)o)->nslots * sizeof(SpValue);
    case T_MODULE: return sizeof(SModule);
    case T_ITERATOR: return sizeof(SIterator);
    case T_ERROR: return sizeof(SError);
    case T_NATIVE: return sizeof(SNativeObj);
    default: return sizeof(Obj);
    }
}

void obj_release_block(VM *vm, Obj *o) {
    size_t hs = obj_hdr_size(o);
    if (hs <= POOL_MAX) {
        size_t c = (hs + 15) >> 4;
        *(void **)(void *)o = vm->pool_free[c];
        vm->pool_free[c] = o;
    } else if (hs <= SP_POOL_BIG) {
        const size_t c = ((hs + 15) >> 4) - 17U;
        *(void **)(void *)o = vm->pool_big[c];
        vm->pool_big[c] = o;
    } else {
        free(o);
    }
}

/* ---------------------------------------------------------------- */
/* strings                                                           */
/* ---------------------------------------------------------------- */
/* FNV-1a, byte at a time. A word-at-a-time version used fewer instructions but was measurably slower (~6%) on the
 * string-key benchmark: the hash runs right after the string bytes were written with narrow stores, and wide loads
 * over those stores cannot be store-forwarded. Do not "optimise" this without timing it (tools/bench/tbl.sp). */
uint32_t sp_hash_bytes(const char *s, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= (unsigned char)s[i];
        h *= 16777619u;
    }
    return h;
}

SString *vm_alloc_string(VM *vm, size_t len) {
    if (len > vm->lim.max_string_bytes)
        vm_fatal(vm, RS_MEMORY, "string length limit exceeded");
    SString *s = new_obj_z(vm, offsetof(SString, idata) + len + 1, offsetof(SString, idata), T_STRING, 0);
    s->len = (uint32_t)len;
    s->dp = s->idata;
    s->idata[len] = 0;
    return s;
}

const char *str_z(VM *vm, const SString *s) {
    if (s->dp == s->idata) return s->dp;
    return vm_new_string(vm, s->dp, s->len)->dp;
}

uint32_t str_hash_calc(const char *s, size_t n) {
    uint32_t h = sp_hash_bytes(s, n);
    return h ? h : 1;
}

uint32_t str_hash_slow(SString *s) {
    s->hash = str_hash_calc(s->dp, s->len);
    return s->hash;
}

void string_finish(SString *s) {
    if (s->len <= 48) (void)str_hash_slow(s);
    else s->hash = 0;
}

/* Short strings made from bytes (slices, literals, library results) are interned: equal contents share one object, so a table lookup
 * with such a key is a pointer compare and a loop that builds the same keys over and over allocates nothing. The table is weak
 * (intern_sweep, called by the GC after marking). Strings built in place (concatenation, formatting) are not interned. */
enum { INTERN_MAX = 16 };
#define IT_DEL ((SString *)(uintptr_t)1)
static inline size_t intern_slot(uint32_t h, size_t mask) { return (size_t)(h * 2654435761u >> 8) & mask; }
static void intern_grow(VM *vm) {
    size_t ncap = vm->icap ? vm->icap * 2 : 1024;
    if (vm->icount * 2 < vm->icap) ncap = vm->icap;                       /* mostly tombstones: rebuild at the same size */
    SString **nt = calloc(ncap, sizeof *nt);
    if (!nt) return;                                                       /* keep the old table: interning only gets slower */
    for (size_t i = 0; i < vm->icap; i++) {
        SString *e = vm->itab[i];
        if (!e || e == IT_DEL) continue;
        size_t j = intern_slot(e->hash, ncap - 1);
        while (nt[j]) j = (j + 1) & (ncap - 1);
        nt[j] = e;
    }
    free(vm->itab);
    vm->itab = nt;
    vm->icap = ncap;
    vm->itomb = 0;
}
void intern_sweep(VM *vm) {
    for (size_t i = 0; i < 256; i++) {
        SString *e = vm->ch1[i];
        if (e) { const unsigned c = e->h.marked & 3U; if (c == 0U || c == 5U - vm->gc_black) vm->ch1[i] = NULL; }
    }
    for (size_t i = 0; i < vm->icap; i++) {
        SString *e = vm->itab[i];
        if (e && e != IT_DEL) {                      /* dead: white (young) or still carrying the colour old objects had before a major collection's flip */
            const unsigned c = e->h.marked & 3U;
            if (c == 0U || c == 5U - vm->gc_black) { vm->itab[i] = IT_DEL; vm->icount--; vm->itomb++; }
        }
    }
}
/* Interning only pays when strings repeat (a slice used as a key again and again). A window of 1024 attempts with fewer than 40%
 * hits (a split() of distinct tokens) switches it off for the next 65536 strings, then it is sampled again. */
enum { IQ_WINDOW = 1024, IQ_MIN_HITS = 410, IQ_PAUSE = 65536 };
/* equal bytes of a short string (len <= INTERN_MAX): two overlapping word loads instead of a libc call */
static inline int intern_eq(const char *a, const char *b, size_t n) {
    if (n >= 8) {
        uint64_t x1, x2, y1, y2;
        memcpy(&x1, a, 8); memcpy(&y1, b, 8);
        memcpy(&x2, a + n - 8, 8); memcpy(&y2, b + n - 8, 8);
        return ((x1 ^ y1) | (x2 ^ y2)) == 0;
    }
    if (n >= 4) {
        uint32_t x1, x2, y1, y2;
        memcpy(&x1, a, 4); memcpy(&y1, b, 4);
        memcpy(&x2, a + n - 4, 4); memcpy(&y2, b + n - 4, 4);
        return ((x1 ^ y1) | (x2 ^ y2)) == 0;
    }
    for (size_t i = 0; i < n; i++) if (a[i] != b[i]) return 0;
    return 1;
}
static void intern_add(VM *vm, SString *s) {   /* a string that is not there yet; its hash is set */
    if ((vm->icount + vm->itomb + 1) * 2 > vm->icap) intern_grow(vm);
    if (vm->itab && (vm->icount + vm->itomb + 1) * 2 <= vm->icap) {
        const size_t mask = vm->icap - 1;
        size_t i = intern_slot(s->hash, mask);
        while (vm->itab[i] && vm->itab[i] != IT_DEL) i = (i + 1) & mask;
        if (vm->itab[i] == IT_DEL) vm->itomb--;
        vm->itab[i] = s;
        s->h.xt = 1U;   /* unique among the interned strings for as long as it lives (only dead entries leave the table) */
        vm->icount++;
        if (s->len == 1U) vm->ch1[(unsigned char)s->dp[0]] = s;
    }
}
SString *vm_new_string(VM *vm, const char *src, size_t len) {
    if (len == 1U) { SString *c1 = vm->ch1[(unsigned char)src[0]]; if (c1) { vm->iq_hit++; return c1; } }
    if (len <= INTERN_MAX && vm->iq_off == 0) {
        const uint32_t h = str_hash_calc(src, len);
        if (++vm->iq_n >= IQ_WINDOW) {
            if (vm->iq_hit < IQ_MIN_HITS) vm->iq_off = IQ_PAUSE;
            vm->iq_n = 0;
            vm->iq_hit = 0;
        }
        if (vm->itab) {
            const size_t mask = vm->icap - 1;
            for (size_t i = intern_slot(h, mask);; i = (i + 1) & mask) {
                SString *e = vm->itab[i];
                if (!e) break;
                if (e != IT_DEL && e->hash == h && e->len == len && intern_eq(e->dp, src, len)) { vm->iq_hit++; if (len == 1U) vm->ch1[(unsigned char)src[0]] = e; return e; }
            }
        }
        SString *s = vm_alloc_string(vm, len);
        if (len) memcpy(s->dp, src, len);
        s->hash = h;
        intern_add(vm, s);
        return s;
    }
    if (vm->iq_off) vm->iq_off--;
    SString *s = vm_alloc_string(vm, len);
    if (len) memcpy(s->dp, src, len);
    string_finish(s);
    return s;
}

/* A constant of a program: names of fields, methods and globals. These are always interned, longer ones too: a table filled by one module is
 * read by another under the same object, which is what compiled code compares. */
SpValue vm_perm_string(VM *vm, const char *src, size_t len) {
    if (len > INTERN_MAX * 4) return v_obj(T_STRING, vm_new_string(vm, src, len));
    const uint32_t h = str_hash_calc(src, len);
    if (vm->itab) {
        const size_t mask = vm->icap - 1;
        for (size_t i = intern_slot(h, mask);; i = (i + 1) & mask) {
            SString *e = vm->itab[i];
            if (!e) break;
            if (e != IT_DEL && e->hash == h && e->len == len && memcmp(e->dp, src, len) == 0) return v_obj(T_STRING, e);
        }
    }
    SString *s = vm_alloc_string(vm, len);
    if (len) memcpy(s->dp, src, len);
    s->hash = h;
    intern_add(vm, s);
    return v_obj(T_STRING, s);
}

/* ---------------------------------------------------------------- */
/* arrays                                                            */
/* ---------------------------------------------------------------- */
SArray *vm_new_array(VM *vm, int64_t cap) {
    if ((uint64_t)cap > vm->lim.max_array_length) vm_fatal(vm, RS_MEMORY, "array length limit exceeded");
    SArray *a;
    if (cap > 0 && cap <= 4) {   /* a small array keeps its elements in the same block: one allocation, no pointer chase */
        a = new_obj(vm, sizeof *a + (size_t)cap * sizeof(SpValue), T_ARRAY, 1);
        a->h.icap = (uint8_t)cap;
        a->data = (void *)(a + 1);
        a->cap = cap;
        return a;
    }
    a = new_obj(vm, sizeof *a, T_ARRAY, 1);
    if (cap > 0) {
        a->data = vm_mem(vm, NULL, 0, (size_t)cap * sizeof(SpValue));
        a->cap = cap;
    }
    return a;
}

SArray *vm_new_floats(VM *vm, const double *v, int n) {
    if (n < 1 || n > 8 || !SP_PACKED_ARRAYS) {
        SArray *b = vm_new_array(vm, n);
        for (int i = 0; i < n; i++) (void)array_push(vm, b, v_float(v[i]));
        return b;
    }
    SArray *a = new_obj(vm, sizeof *a + (size_t)n * sizeof(SpValue), T_ARRAY, 1);   /* (room for boxed ones, should it get other elements) */
    a->h.icap = (uint8_t)n;
    a->h.xt = (uint8_t)T_FLOAT;
    a->data = (void *)(a + 1);
    a->cap = a->len = n;
    memcpy(a->data, v, (size_t)n * sizeof *v);
    return a;
}

/* change the element size of the buffer (to packed or boxed) for `len` live elements; the array's xt is set by the caller afterwards */
static void array_relayout(VM *vm, SArray *a, int to_packed) {
    const size_t from = array_packed(a) ? sizeof(int64_t) : sizeof(SpValue), to = to_packed ? sizeof(int64_t) : sizeof(SpValue);
    if (from == to) return;
    if (a->data == NULL) return;
    if (!array_inline(a)) a->data = vm_mem(vm, a->data, (size_t)a->cap * from, (size_t)a->cap * (to > from ? to : from));   /* room for the bigger one while converting */
    if (to_packed) {
        const SpValue *src = (const SpValue *)a->data;
        int64_t *dst = (int64_t *)a->data;
        for (int64_t i = 0; i < a->len; i++) dst[i] = src[i].as.i;   /* ascending: dst[i] is at or before src[i] */
        if (!array_inline(a)) a->data = vm_mem(vm, a->data, (size_t)a->cap * sizeof(SpValue), (size_t)a->cap * sizeof(int64_t));
    } else {
        const int64_t *src = (const int64_t *)a->data;
        SpValue *dst = (SpValue *)a->data;
        const uint8_t t = a->h.xt;
        for (int64_t i = a->len - 1; i >= 0; i--) { const int64_t p = src[i]; dst[i].w = t; dst[i].as.i = p; }   /* descending: dst[i] lies at or after src[i] */
    }
}

void array_unpack(VM *vm, SArray *a) {
    if (!array_packed(a)) { a->h.xt = 0U; return; }
    array_relayout(vm, a, 0);
    a->h.xt = 0U;
}

int array_reserve(VM *vm, SArray *a, int64_t need) {
    if (need <= a->cap) return 0;
    if ((uint64_t)need > vm->lim.max_array_length) vm_fatal(vm, RS_MEMORY, "array length limit exceeded");
    int64_t nc = a->cap ? a->cap + a->cap / 2 : 4;
    if (nc < need) nc = need;
    const size_t es = array_esize(a);
    if (array_inline(a)) {   /* leaving the object block: the block keeps its (now unused) element space */
        void *ni = vm_mem(vm, NULL, 0, (size_t)nc * es);
        if (a->len > 0) memcpy(ni, a->data, (size_t)a->len * es);
        a->data = ni;
    } else {
        a->data = vm_mem(vm, a->data, (size_t)a->cap * es, (size_t)nc * es);
    }
    a->cap = nc;
    return 0;
}

/* the type note and layout after an element of type `t` joins the array (len is the length before it) */
static void array_adopt_type(VM *vm, SArray *a, uint8_t t) {
    if (a->len == 0) {
        const int want = SP_PACKED_ARRAYS && t >= (uint8_t)T_BOOL && t <= (uint8_t)T_FLOAT;
        if (want != array_packed(a)) array_relayout(vm, a, want);
        a->h.xt = t;
    } else if (a->h.xt != t) {
        if (array_packed(a)) array_unpack(vm, a);
        a->h.xt = 0U;
    }
}

int array_push(VM *vm, SArray *a, SpValue v) {
    if (a->len == 0 || a->h.xt != v.type) array_adopt_type(vm, a, (uint8_t)v.type);
    if (a->len == a->cap) array_reserve(vm, a, a->len + 1);
    if (array_packed(a)) ((int64_t *)a->data)[a->len] = v.type == T_BOOL ? (int64_t)(v.as.b != 0) : v.as.i;
    else { gc_wb(vm, &a->h, v); ((SpValue *)a->data)[a->len] = v; }
    a->len++;
    return 0;
}

void array_put(VM *vm, SArray *a, int64_t i, SpValue v) {
    if (a->h.xt != v.type) {
        if (array_packed(a)) array_unpack(vm, a);
        a->h.xt = 0U;
    }
    if (array_packed(a)) ((int64_t *)a->data)[i] = v.type == T_BOOL ? (int64_t)(v.as.b != 0) : v.as.i;
    else { gc_wb(vm, &a->h, v); ((SpValue *)a->data)[i] = v; }
}

/* a copy of a[s..e) that keeps the layout and the type note */
SArray *array_slice(VM *vm, const SArray *a, int64_t s, int64_t e) {
    const int64_t n = e - s;
    SArray *r = vm_new_array(vm, n);
    if (n <= 0) return r;
    if (array_packed(a)) { array_relayout(vm, r, 1); r->h.xt = a->h.xt; }
    else r->h.xt = a->h.xt;
    const size_t es = array_esize(a);
    memcpy(r->data, (const char *)a->data + (size_t)s * es, (size_t)n * es);
    r->len = n;
    return r;
}

/* the array of vals[0..n) in the state n pushes would leave it in (layout and element-type note), without the per-element work */
SArray *array_from(VM *vm, const SpValue *vals, int64_t n) {
    if (n > 0 && n <= 8) {   /* a small literal or rest array: one block, the header zeroed and the elements written once */
        SArray *sa = new_obj_z(vm, sizeof *sa + (size_t)n * sizeof(SpValue), sizeof *sa, T_ARRAY, 1);
        sa->h.icap = (uint8_t)n;
        sa->data = (void *)(sa + 1);
        sa->cap = n;
        sa->len = n;
        const uint8_t st = (uint8_t)vals[0].type;
        int64_t k = 1;
        while (k < n && (uint8_t)vals[k].type == st) k++;
        if (k < n) {
            memcpy(sa->data, vals, (size_t)n * sizeof(SpValue));
        } else if (SP_PACKED_ARRAYS && st >= (uint8_t)T_BOOL && st <= (uint8_t)T_FLOAT) {
            int64_t *d = (int64_t *)sa->data;
            if (st == (uint8_t)T_BOOL) for (k = 0; k < n; k++) d[k] = vals[k].as.b != 0;
            else for (k = 0; k < n; k++) d[k] = vals[k].as.i;
            sa->h.xt = st;
        } else {
            memcpy(sa->data, vals, (size_t)n * sizeof(SpValue));
            sa->h.xt = st;
        }
        return sa;
    }
    SArray *a = vm_new_array(vm, n);
    if (n <= 0) return a;
    const uint8_t t = (uint8_t)vals[0].type;
    int64_t i = 1;
    while (i < n && (uint8_t)vals[i].type == t) i++;
    if (i < n) {                                   /* mixed types: boxed, no note */
        memcpy(a->data, vals, (size_t)n * sizeof(SpValue));
        a->h.xt = 0U;
    } else if (SP_PACKED_ARRAYS && t >= (uint8_t)T_BOOL && t <= (uint8_t)T_FLOAT) {
        if (array_inline(a)) a->h.xt = t;              /* fresh and empty: the block's element space already holds n packed values, nothing to convert */
        else array_relayout(vm, a, 1);
        int64_t *d = (int64_t *)a->data;
        if (t == (uint8_t)T_BOOL) for (i = 0; i < n; i++) d[i] = vals[i].as.b != 0;
        else for (i = 0; i < n; i++) d[i] = vals[i].as.i;
        a->h.xt = t;
    } else {
        memcpy(a->data, vals, (size_t)n * sizeof(SpValue));
        a->h.xt = t;
    }
    a->len = n;
    return a;
}


/* ---------------------------------------------------------------- */
/* misc objects                                                      */
/* ---------------------------------------------------------------- */
SCell *vm_new_cell(VM *vm, SpValue v) {
    SCell *c = new_obj(vm, sizeof *c, T_CELL, 0);
    c->v = v;
    return c;
}

SFunc *vm_new_native(VM *vm, const NativeDesc *d) {
    SFunc *f = new_obj(vm, sizeof *f, T_FUNCTION, 1);
    f->nat = d;
    return f;
}

SModule *vm_new_module(VM *vm, const char *name) {
    SModule *m = new_obj(vm, sizeof *m, T_MODULE, 1);
    m->name = vm_new_string(vm, name, strlen(name));
    m->exports = vm_new_table(vm, 0);
    return m;
}

SClass *vm_new_class(VM *vm, SString *name, SClass *parent) {
    SClass *c = new_obj(vm, sizeof *c, T_CLASS, 1);
    static uint32_t next_cid;
    c->cid = next_cid++;
    c->name = name;
    c->parent = parent;
    c->fields = vm_new_table(vm, 4);
    c->methods = vm_new_table(vm, 4);
    return c;
}

SInstance *vm_new_instance(VM *vm, SClass *cls) {
    size_t n = (size_t)cls->nfields;
    SInstance *o = new_obj(vm, offsetof(SInstance, slots) + n * sizeof(SpValue), T_INSTANCE, 1);
    o->cls = cls;
    o->nslots = cls->nfields;
    return o;
}

SIterator *vm_new_iterator(VM *vm, const IterClass *cls, SpValue held, int64_t a, int64_t b, int64_t c) {
    SIterator *it = new_obj(vm, sizeof *it, T_ITERATOR, 1);
    it->cls = cls;
    it->held = held;
    it->a = a;
    it->b = b;
    it->c = c;
    return it;
}

/* A coroutine's stack block is mostly unused: a big one comes straight from the kernel (zero pages that cost nothing until touched)
 * instead of being memset, so a coroutine only occupies the memory it really uses. Accounting (max_heap_bytes) still counts the whole block.
 * Released blocks go to a small per-thread pool and are handed to the next coroutine of the same size without a syscall or a memset: the
 * collector and the interpreter only read the live part of a block (stack below sp, frames below nframes, handlers below nh, defer
 * records below ndr / ndv), and every such entry is written before it becomes live, so stale bytes in the rest are never observed. */
#define CO_MAP_MIN 32768U
#define CO_POOL_MAX 64
static _Thread_local struct { char *blk; size_t sz; } co_pool[CO_POOL_MAX];
static _Thread_local int co_pool_n;
static void co_block_really_free(char *blk, size_t sz) {
    if (sz < CO_MAP_MIN) free(blk);
#if defined(SP_NO_MMAP)
    else free(blk);
#else
    else (void)munmap(blk, sz);
#endif
}
static char *co_block_alloc(VM *vm, size_t sz) {
    char *blk;
    for (int i = co_pool_n - 1; i >= 0; i--) {
        if (co_pool[i].sz != sz) continue;
        if (vm->bytes + sz > vm->lim.max_heap_bytes)
            vm_fatal(vm, RS_MEMORY, "heap limit exceeded (%llu bytes)", (unsigned long long)vm->lim.max_heap_bytes);
        blk = co_pool[i].blk;
        co_pool[i] = co_pool[--co_pool_n];
        vm->bytes += sz;
        return blk;
    }
    if (sz < CO_MAP_MIN) {
        blk = vm_mem(vm, NULL, 0, sz);
        memset(blk, 0, sz);
        return blk;
    }
    if (vm->bytes + sz > vm->lim.max_heap_bytes)
        vm_fatal(vm, RS_MEMORY, "heap limit exceeded (%llu bytes)", (unsigned long long)vm->lim.max_heap_bytes);
#if defined(SP_NO_MMAP)
    void *m = calloc(1, sz); /* no mmap on WASI / Windows */
    if (!m) vm_fatal(vm, RS_MEMORY, "out of memory");
#else
    void *m = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (m == MAP_FAILED) vm_fatal(vm, RS_MEMORY, "out of memory");
#endif
    vm->bytes += sz;
    return (char *)m;
}
void co_block_free(char *blk, size_t sz) {
    if (blk == NULL) return;
    if (co_pool_n < CO_POOL_MAX) {
        co_pool[co_pool_n].blk = blk;
        co_pool[co_pool_n].sz = sz;
        co_pool_n++;
        return;
    }
    co_block_really_free(blk, sz);
}
/* give the pooled blocks back (vm_free) */
void co_block_pool_drain(void) {
    while (co_pool_n > 0) {
        co_pool_n--;
        co_block_really_free(co_pool[co_pool_n].blk, co_pool[co_pool_n].sz);
    }
}

/* the parts of a block for so many slots; blk NULL: the size only */
static size_t co_layout(char *blk, int64_t slots, ExecState *s) {
    const int64_t nf = slots / 8 > 16 ? slots / 8 : 16, nd = slots / 16 > 8 ? slots / 16 : 8,
                  nh = (slots / 16 > 16 ? slots / 16 : 16) + nd,   /* a `defer` in a function has a handler, too */
                  nv = slots / 4 > 32 ? slots / 4 : 32;
    if (blk) {
        s->stack = (SpValue *)(void *)blk;
        s->stack_end = s->stack + slots;
        s->frames = (Frame *)(void *)s->stack_end;
        s->max_frames = (int)nf;
        s->handlers = (Handler *)(void *)(s->frames + nf);
        s->hcap = (int)nh;
        s->drecs = (DeferRec *)(void *)(s->handlers + nh);
        s->drcap = (int)nd;
        s->dvals = (SpValue *)(void *)(s->drecs + nd);
        s->dvcap = (int)nv;
    }
    return (size_t)slots * sizeof(SpValue) + (size_t)nf * sizeof(Frame) + (size_t)nh * sizeof(Handler) + (size_t)nd * sizeof(DeferRec) + (size_t)nv * sizeof(SpValue);
}

SCoroutine *vm_new_coroutine(VM *vm, SFunc *fn, int64_t slots) {
    const size_t sz = co_layout(NULL, slots, NULL);
    SCoroutine *co = new_obj(vm, sizeof *co, T_COROUTINE, 1);
    co->fn = fn;
    char *blk = co_block_alloc(vm, sz);
    co->block = blk;
    co->block_size = sz;
    (void)co_layout(blk, slots, &co->st);
    co->st.sp = co->st.stack;
    co->err = v_nil();
    co->status = CO_SUSPENDED;
    return co;
}

int co_grow(VM *vm) {
    SCoroutine *co = vm->cur_co;
    const int64_t slots = vm->stack_end - vm->stack, more = slots * 4;
    if (!vm->lua || co == NULL || vm->native_depth != co->depth || slots >= 262144) return 0;   /* a native function's arguments may lie on the stack */
    const size_t sz = co_layout(NULL, more, NULL);
    if (vm->bytes + sz > vm->lim.max_heap_bytes) return 0;
    char *blk = co_block_alloc(vm, sz);
    ExecState o, n;
    exec_save(vm, &o);
    n = o;
    (void)co_layout(blk, more, &n);
    n.sp = n.stack + (o.sp - o.stack);
    memcpy(n.stack, o.stack, (size_t)(o.sp - o.stack) * sizeof(SpValue));
    for (int i = 0; i < o.nframes; i++) { n.frames[i] = o.frames[i]; n.frames[i].base = n.stack + (o.frames[i].base - o.stack); }
    for (int i = 0; i < o.nh; i++) { n.handlers[i] = o.handlers[i]; n.handlers[i].sp = n.stack + (o.handlers[i].sp - o.stack); }
    if (o.ndr) memcpy(n.drecs, o.drecs, (size_t)o.ndr * sizeof(DeferRec));
    if (o.ndv) memcpy(n.dvals, o.dvals, (size_t)o.ndv * sizeof(SpValue));
    exec_load(vm, &n);
    co_block_free(co->block, co->block_size);
    vm->bytes -= co->block_size;
    co->block = blk;
    co->block_size = sz;
    return 1;
}

/* what coroutine.resume gives a Lua program: true and the values */
SpValue lua_resumed(VM *vm, SpValue v) {
    const SpValue yes = v_bool(1);
    if (v.type == T_UNINIT) return v;   /* all of them are in VM.mv (l_coyield) */
    if (v.type != T_ARRAY) {
        const SpValue two[2] = {yes, v};
        return v_obj(T_ARRAY, array_from(vm, two, 2));
    }
    const SArray *a = AS_ARRAY(v);
    SArray *r = vm_new_array(vm, a->len + 1);
    (void)array_push(vm, r, yes);
    for (int64_t i = 0; i < a->len; i++) (void)array_push(vm, r, array_get(a, i));
    return v_obj(T_ARRAY, r);
}

static SCoroutine *co_leave(VM *vm) {
    SCoroutine *co = vm->cur_co;
    exec_save(vm, &co->st);
    if (co->nested) { co->nested = 0; vm->co_out = 1; }
    co->status = CO_SUSPENDED;
    if ((co->h.marked & 6U) == 2U) gc_remember(vm, &co->h);   /* an old coroutine's stack now holds values the collector has not seen */
    exec_load(vm, &co->caller);
    vm->cur_co = co->resumer;
    if (vm->cur_co) vm->cur_co->status = CO_RUNNING;
    return co;
}
/* the running coroutine yields v: its resumer goes on, with the value returned here. vm->lua_pass stops the coroutines around it as well,
 * out to one that was not resumed by a Lua program. */
SpValue co_suspend(VM *vm, SpValue v) {
    SCoroutine *co = co_leave(vm);
    if (v.type == T_ARRAY && v.as.o == vm->lua_pass) {
        while (co->lua_mode != 0U && vm->cur_co) {
            vm->cur_co->waiting = co;
            co = co_leave(vm);
        }
    }
    return co->lua_mode == 1U ? lua_resumed(vm, v) : v;
}

void vm_co_release(VM *vm, SCoroutine *co) {
    jit_co_drop(co);
    if (co->block) {
        co_block_free(co->block, co->block_size);
        vm->bytes -= co->block_size;
        co->block = NULL;
        co->block_size = 0;
    }
    memset(&co->st, 0, sizeof co->st);
}

void exec_save(const VM *vm, ExecState *st) {
    st->stack = vm->stack;
    st->stack_end = vm->stack_end;
    st->sp = vm->sp;
    st->frames = vm->frames;
    st->nframes = vm->nframes;
    st->max_frames = vm->max_frames;
    st->handlers = vm->handlers;
    st->nh = vm->nh;
    st->hcap = vm->hcap;
    st->drecs = vm->drecs;
    st->ndr = vm->ndr;
    st->drcap = vm->drcap;
    st->dvals = vm->dvals;
    st->ndv = vm->ndv;
    st->dvcap = vm->dvcap;
}

void exec_load(VM *vm, const ExecState *st) {
    vm->stack = st->stack;
    vm->stack_end = st->stack_end;
    vm->sp = st->sp;
    vm->frames = st->frames;
    vm->nframes = st->nframes;
    vm->max_frames = st->max_frames;
    vm->handlers = st->handlers;
    vm->nh = st->nh;
    vm->hcap = st->hcap;
    vm->drecs = st->drecs;
    vm->ndr = st->ndr;
    vm->drcap = st->drcap;
    vm->dvals = st->dvals;
    vm->ndv = st->ndv;
    vm->dvcap = st->dvcap;
}

void vm_add_root(VM *vm, SpValue v) {
    if (vm->nroots == vm->caproots) {
        vm->caproots = vm->caproots ? vm->caproots * 2 : 64;
        vm->roots = realloc(vm->roots, (size_t)vm->caproots * sizeof(SpValue));
        if (!vm->roots) exit(14);
    }
    vm->roots[vm->nroots++] = v;
}

/* closure creation lives in vm.c (needs frame access) */
SFunc *vm_new_closure_obj(VM *vm, Proto *p, int nup) {
    if (nup > 0 && nup <= 64) {   /* the upvalue pointers live in the object block (one allocation per closure) */
        SFunc *f = new_obj(vm, sizeof *f + (size_t)nup * sizeof(SCell *), T_FUNCTION, 1);
        f->proto = p;
        f->nup = nup;
        f->h.icap = (uint8_t)nup;
        f->up = (SCell **)(void *)(f + 1);
        return f;
    }
    SFunc *f = new_obj(vm, sizeof *f, T_FUNCTION, 1);
    f->proto = p;
    f->nup = nup;
    if (nup > 0) {
        f->up = vm_mem(vm, NULL, 0, (size_t)nup * sizeof(SCell *));
        memset(f->up, 0, (size_t)nup * sizeof(SCell *));
    }
    return f;
}

SNativeObj *vm_new_native_obj(VM *vm, const NativeClass *cls, size_t size) {
    void *data = vm_mem(vm, NULL, 0, size ? size : 1);
    memset(data, 0, size ? size : 1);
    SNativeObj *o = new_obj(vm, sizeof *o, T_NATIVE, 1);
    o->cls = cls;
    o->size = size ? size : 1;
    o->data = data;
    return o;
}

/* the same without clearing the data: for callers that write every byte before the object is visible (record encryption into its own result) */
SNativeObj *vm_new_native_obj_nz(VM *vm, const NativeClass *cls, size_t size) {
    void *data = vm_mem(vm, NULL, 0, size ? size : 1);
    SNativeObj *o = new_obj(vm, sizeof *o, T_NATIVE, 1);
    o->cls = cls;
    o->size = size ? size : 1;
    o->data = data;
    return o;
}

SError *vm_new_error_obj(VM *vm) { return new_obj(vm, sizeof(SError), T_ERROR, 1); }

/* ---------------------------------------------------------------- */
/* semantics                                                         */
/* ---------------------------------------------------------------- */
const char *type_name(SpValue v) {
    static const char *names[] = {"nil", "bool", "int", "float", "string", "array", "table",
                                  "function", "class", "instance", "module", "iterator",
                                  "coroutine", "error", "native", "cell", "uninit"};
    if (v.type == T_NATIVE && v.as.o != NULL) return AS_NATIVE(v)->cls->name;
    return v.type <= T_UNINIT ? names[v.type] : "?";
}

int num_cmp(SpValue a, SpValue b, int *unordered) {
    *unordered = 0;
    if (a.type == T_INT && b.type == T_INT)
        return a.as.i < b.as.i ? -1 : a.as.i > b.as.i;
    if (a.type == T_FLOAT && b.type == T_FLOAT) {
        if (isnan(a.as.f) || isnan(b.as.f)) { *unordered = 1; return 0; }
        return a.as.f < b.as.f ? -1 : a.as.f > b.as.f;
    }
    /* mixed: exact comparison */
    int swap = 0;
    int64_t i;
    double d;
    if (a.type == T_INT) { i = a.as.i; d = b.as.f; }
    else { i = b.as.i; d = a.as.f; swap = 1; }
    if (isnan(d)) { *unordered = 1; return 0; }
    int r; /* compare i with d */
    if (d >= 9223372036854775808.0) r = -1;
    else if (d < -9223372036854775808.0) r = 1;
    else {
        double fl = floor(d);
        int64_t fi = (int64_t)fl;
        if (i < fi) r = -1;
        else if (i > fi) r = 1;
        else r = (d > fl) ? -1 : 0;
    }
    return swap ? -r : r;
}

int value_eq(SpValue a, SpValue b) {
    if (IS_NUM(a) && IS_NUM(b)) {
        int un;
        int c = num_cmp(a, b, &un);
        return !un && c == 0;
    }
    if (a.type != b.type) return 0;
    switch (a.type) {
    case T_NIL: return 1;
    case T_BOOL: return a.as.b == b.as.b;
    case T_STRING: {
        SString *x = AS_STR(a), *y = AS_STR(b);
        return x == y || (x->len == y->len && str_hash(x) == str_hash(y) && memcmp(x->dp, y->dp, x->len) == 0);
    }
    default: return a.as.o == b.as.o;
    }
}
