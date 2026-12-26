/* Ordered tables (insertion-ordered open hashing, SPEC 8.4). */
#include "value_int.h"

/* ---------------------------------------------------------------- */
/* tables                                                            */
/* ---------------------------------------------------------------- */
static uint64_t mix64(uint64_t x) {
    x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ull;
    x ^= x >> 27; x *= 0x94d049bb133111ebull;
    x ^= x >> 31;
    return x;
}

/* integer keys: one multiply, the high half folded into the low bits that pick the slot */
static inline uint64_t hash_int(int64_t i) {
    uint64_t h = (uint64_t)i * 0x9e3779b97f4a7c15ull;
    return h ^ (h >> 32);
}

static uint64_t hash_value(SpValue k) {
    switch (k.type) {
    case T_INT: return hash_int(k.as.i);
    case T_FLOAT: { uint64_t b; memcpy(&b, &k.as.f, 8); return mix64(b); }
    case T_BOOL: return k.as.b ? 0x9e3779b97f4a7c15ull : 0x7f4a7c159e3779b9ull;
    case T_STRING: return mix64(str_hash(AS_STR(k)));
    default: return mix64(k.as.o->id * 0x9e3779b97f4a7c15ull);
    }
}

static int key_eq(SpValue a, SpValue b) {
    if (a.type != b.type) return 0;
    switch (a.type) {
    case T_INT: return a.as.i == b.as.i;
    case T_FLOAT: return sp_feq(a.as.f, b.as.f);
    case T_BOOL: return a.as.b == b.as.b;
    case T_STRING: {
        SString *x = AS_STR(a), *y = AS_STR(b);
        return x == y || (x->len == y->len && str_hash(x) == str_hash(y) && memcmp(x->dp, y->dp, x->len) == 0);
    }
    default: return a.as.o == b.as.o;
    }
}

/* normalise a key for lookup; returns 0 ok, 1 error (pending) */
static int norm_key(VM *vm, SpValue *k) {
    if (k->type == T_NIL) return vm_set_error(vm, E_TYPE, "table key cannot be nil");
    if (k->type == T_FLOAT) {
        double f = k->as.f;
        if (isnan(f)) return vm_set_error(vm, E_VALUE, vm->lua ? "table index is NaN" : "table key cannot be NaN");
        if (sp_feq(f, floor(f)) && f >= -9223372036854775808.0 && f < 9223372036854775808.0)
            *k = v_int((int64_t)f);
    }
    return 0;
}

static void t_rebuild(VM *vm, STable *t, int64_t newcap);
STable *vm_new_table(VM *vm, int64_t cap) {
    if (cap > 0 && cap <= 4) {   /* small literal: the entries live in the same block (no second allocation, nothing to free separately) */
        STable *t = new_obj(vm, sizeof *t + (size_t)cap * sizeof(TEntry), T_TABLE, 1);
        t->h.icap = (uint8_t)cap;
        t->ents = (TEntry *)(void *)(t + 1);
        t->cap = cap;
        return t;
    }
    STable *t = new_obj(vm, sizeof *t, T_TABLE, 1);
    if (cap > 0) t_rebuild(vm, t, cap);   /* exactly the entries a literal holds */
    return t;
}

/* A table of at most TABLE_SMALL entries has no hash index: its entries are scanned (cheaper than hashing, and the index array is saved) */
#define TABLE_SMALL SP_TABLE_SMALL
/* A bigger table without an index is a run: no entry is dead and entry e holds the integer key ents[0].key + e, so a position is computed
 * instead of searched. The first change that breaks the run gives the table its index (t_index); a table with an index keeps it. */
static inline int t_run(const STable *t) { return table_run(t); }
static inline uint32_t run_mark(int64_t first) { return first >= 0 && first <= 100 ? (uint32_t)first + 1U : first <= INT64_MAX - INT32_MAX ? SP_RUN_FAR : 0U; }
static void t_note(STable *t) {   /* sets t->run: the first entry is another one, or the table another kind of table */
    const TEntry *const e = t->ents;
    t->run = 0U;
    if (t->idx != NULL || t->nent <= 0 || e[0].key.type != T_INT) return;
    if (!t_run(t)) for (int64_t i = 1; i < t->nent; i++) if (e[i].key.type != T_INT || e[i].key.as.i != e[0].key.as.i + i) return;
    t->run = run_mark(e[0].key.as.i);
}
/* A run that loses its first entry stays one: the entries begin one place later (a queue). While there is no index, idxcap counts the places
 * skipped at the front; h.xt != 0: a Lua traversal holds a position in the table, its entries stay where they are. */
static void t_unslide(STable *t) {
    const int64_t d = t->idx == NULL ? (int64_t)t->idxcap : 0;
    if (d == 0) return;
    memmove(t->ents - d, t->ents, (size_t)t->nent * sizeof(TEntry));
    t->ents -= d;
    t->cap += d;
    t->idxcap = 0;
}
static int t_drop_first(STable *t) {
    if (t->h.xt != 0U || t->h.icap != 0U) return 0;   /* (entries inside the table's own block stay where they are) */
    if (t->cap - 1 <= SP_TABLE_SMALL) { t_unslide(t); if (t->cap - 1 <= SP_TABLE_SMALL) return 0; }
    t->ents++;
    t->cap--;
    t->idxcap++;
    t->nent--;
    t->count--;
    t->version++;
    t->run = t->run <= 100U ? t->run + 1U : SP_RUN_FAR;
    return 1;
}
static int64_t t_find(const STable *t, SpValue k, uint64_t h, int64_t *slot_out) {
    if (!t->idx) {
        if (t_run(t)) {   /* an integer key comes here when it was written as a float */
            const uint64_t d = k.type == T_INT && t->nent > 0 ? (uint64_t)k.as.i - (uint64_t)t->ents[0].key.as.i : UINT64_MAX;
            return d < (uint64_t)t->nent ? (int64_t)d : -1;
        }
        for (int64_t e = 0; e < t->nent; e++) if (key_eq(t->ents[e].key, k)) return e;
        return -1;
    }
    uint64_t mask = (uint64_t)t->idxcap - 1;
    uint64_t i = h & mask;
    for (;;) {
        const int32_t e = t->idx[i];
        if (e == -1) return -1;
        if (e >= 0 && key_eq(t->ents[e].key, k)) {
            if (slot_out) *slot_out = (int64_t)i;
            return e;
        }
        i = (i + 1) & mask;
    }
}

/* String-key lookup avoids the generic key_eq path. In particular, long strings
 * can have an uncached hash: compute it once for the probe and compare stored
 * strings by cached hash/length/bytes instead of hashing them again per probe. */
/* equality of two byte strings of the same length n: a short key is compared with two overlapping loads instead of a memcmp call */
static inline int key_bytes_eq(const char *a, const char *b, size_t n) {
    if (n >= 4 && n <= 8) {
        uint32_t a0, a1, b0, b1;
        memcpy(&a0, a, 4);
        memcpy(&b0, b, 4);
        memcpy(&a1, a + n - 4, 4);
        memcpy(&b1, b + n - 4, 4);
        return a0 == b0 && a1 == b1;
    }
    if (n >= 2 && n < 4) {
        uint16_t a0, a1, b0, b1;
        memcpy(&a0, a, 2);
        memcpy(&b0, b, 2);
        memcpy(&a1, a + n - 2, 2);
        memcpy(&b1, b + n - 2, 2);
        return a0 == b0 && a1 == b1;
    }
    if (n == 1) return a[0] == b[0];
    if (n == 0) return 1;
    return memcmp(a, b, n) == 0;
}

static int64_t t_find_sstr(const STable *t, const SString *key, uint32_t h32,
                           int64_t *slot_out, uint64_t *hash_out) {
    if (!t->idx) {
        if (hash_out) *hash_out = mix64(h32);
        if (t_run(t)) return -1;
        for (int64_t e = 0; e < t->nent; e++) {
            const TEntry *te = &t->ents[e];
            if (te->key.type != T_STRING) continue;
            const SString *ks = AS_STR(te->key);
            if (ks == key || ((ks->hash == h32 || !ks->hash) && ks->len == key->len && key_bytes_eq(ks->dp, key->dp, key->len))) return e;
        }
        return -1;
    }
    const uint64_t h = mix64(h32);
    if (hash_out) *hash_out = h;
    uint64_t mask = (uint64_t)t->idxcap - 1;
    uint64_t i = h & mask;
    for (;;) {
        const int32_t e = t->idx[i];
        if (e == -1) return -1;
        if (e >= 0) {
            const TEntry *te = &t->ents[e];
            if (te->key.type == T_STRING) {
                const SString *ks = AS_STR(te->key);
                if (ks == key || ((ks->hash == h32 || !ks->hash) &&
                                  ks->len == key->len &&
                                  key_bytes_eq(ks->dp, key->dp, key->len))) {
                    if (slot_out) *slot_out = (int64_t)i;
                    return e;
                }
            }
        }
        i = (i + 1) & mask;
    }
}

/* lookup of an integer key: no generic equality call */
static inline int64_t t_find_int(const STable *t, int64_t k, uint64_t h, int64_t *slot_out) {
    if (!t->idx) {
        if (t_run(t)) {
            if (t->nent == 0) return -1;
            const uint64_t d = (uint64_t)k - (uint64_t)t->ents[0].key.as.i;
            return d < (uint64_t)t->nent ? (int64_t)d : -1;
        }
        if (t->run != 0U) { const uint64_t d = (uint64_t)k - (uint64_t)t->ents[0].key.as.i; return d < (uint64_t)t->nent ? (int64_t)d : -1; }
        for (int64_t e = 0; e < t->nent; e++) if (t->ents[e].key.type == T_INT && t->ents[e].key.as.i == k) return e;
        return -1;
    }
    const uint64_t mask = (uint64_t)t->idxcap - 1;
    uint64_t i = h & mask;
    for (;;) {
        const int32_t e = t->idx[i];
        if (e == -1) return -1;
        if (e >= 0) {
            const TEntry *te = &t->ents[e];
            if (te->key.type == T_INT && te->key.as.i == k) {
                if (slot_out) *slot_out = (int64_t)i;
                return e;
            }
        }
        i = (i + 1) & mask;
    }
}

static void t_idx_insert_h(STable *t, int32_t e, uint64_t h) {
    uint64_t mask = (uint64_t)t->idxcap - 1;
    uint64_t i = h & mask;
    while (t->idx[i] >= 0) i = (i + 1) & mask;
    if (t->idx[i] == -1) t->iused++;
    t->idx[i] = e;
}
/* the entry at this place of the index is taken out: a search stops here when nothing comes behind it, else it has to go on */
static void t_idx_drop(STable *t, uint64_t i) {
    const uint64_t mask = (uint64_t)t->idxcap - 1;
    if (t->idx[(i + 1) & mask] != -1) { t->idx[i] = -2; return; }
    do { t->idx[i] = -1; t->iused--; i = (i - 1) & mask; } while (t->idx[i] == -2);
}
/* the last entries are dead: their places are used again (unless a traversal holds a position in the table) */
static inline void t_trim(STable *t) {
    if (t->h.xt == 0U) while (t->nent > 0 && t->ents[t->nent - 1].key.type == T_NIL) t->nent--;
}

static void t_idx_insert(STable *t, int32_t e) {
    t_idx_insert_h(t, e, hash_value(t->ents[e].key));
}

static int64_t t_icap(int64_t cap) {
    int64_t icap = 8;
    while (icap < cap * 2) icap <<= 1;
    return icap;
}
static void t_index_fill(STable *t) {
    for (int64_t i = 0; i < (int64_t)t->idxcap; i++) t->idx[i] = -1;
    t->iused = 0U;
    for (int64_t i = 0; i < t->nent; i++) if (t->ents[i].key.type != T_NIL) t_idx_insert(t, (int32_t)i);
}
/* a run gets its index */
static void t_index(VM *vm, STable *t) {
    t_unslide(t);
    const int64_t icap = t_icap(t->cap);
    t->idx = vm_mem(vm, NULL, 0, (size_t)icap * sizeof(int32_t));
    t->idxcap = (uint32_t)icap;
    t->run = 0U;
    t_index_fill(t);
}
#if SP_JIT_X86
/* A Lua table with names and a list t[1 .. n] beyond a handful of entries (an object that is a stack, an array with its length in `n`): the entries
 * with integer keys go to a table of their own, which is a run and stays as fast as a list alone; the names stay. Only done when the integer keys are
 * such a list now; from then on every integer key goes there (SP_INTS), whatever becomes of the list. Compiled code of this machine knows about it. */
static int t_split_at(VM *vm, STable *t, int64_t least) {
    int64_t n = 0, first = 0;
    if (!vm->lua || t->list != NULL || t->nent <= least) return 0;
    for (int64_t i = 0; i < t->nent; i++) {
        if (t->ents[i].key.type != T_INT) continue;
        if (n == 0) { first = t->ents[i].key.as.i; if (first < 0 || first > 1) return 0; }
        else if (t->ents[i].key.as.i != first + n) return 0;
        n++;
    }
    const int64_t names = t->count - n;
    if (n < least || names <= 0) return 0;
    STable *const l = vm_new_table(vm, n * 2 > 16 ? n * 2 : 16);
    const int64_t cap = names < 4 ? 4 : names <= TABLE_SMALL ? TABLE_SMALL : names * 2;
    TEntry *const ne = vm_mem(vm, NULL, 0, (size_t)cap * sizeof(TEntry));
    int64_t a = 0, b = 0;
    for (int64_t i = 0; i < t->nent; i++) {
        if (t->ents[i].key.type == T_NIL) continue;
        if (t->ents[i].key.type == T_INT) l->ents[a++] = t->ents[i]; else ne[b++] = t->ents[i];
    }
    l->nent = l->count = n;
    l->run = run_mark(first);
    l->h.xt = t->h.xt;
    t_unslide(t);
    if (!table_inline(t)) vm_mem(vm, t->ents, (size_t)t->cap * sizeof(TEntry), 0);
    if (t->idx) vm_mem(vm, t->idx, (size_t)t->idxcap * sizeof(int32_t), 0);
    t->ents = ne;
    t->cap = cap;
    t->nent = t->count = names;
    t->idx = NULL;
    t->idxcap = 0U;
    t->run = 0U;
    t->version++;
    if (cap > TABLE_SMALL) t_index(vm, t);
    t->list = l;
    gc_wb(vm, &t->h, v_obj(T_TABLE, l));
    return 1;
}
static int t_split(VM *vm, STable *t) { return t_split_at(vm, t, 4); }
/* a loop that is being compiled puts entries behind t[1] .. t[n] of a small table with names: now, so that the code knows the list. Only when the names come
 * first: they keep their places. */
int table_split_early(VM *vm, STable *t) {
    int64_t e = 0;
    while (e < t->nent && t->ents[e].key.type == T_STRING) e++;
    for (int64_t i = e; i < t->nent; i++) if (t->ents[i].key.type != T_INT) return 0;
    return t->nent <= TABLE_SMALL && t_split_at(vm, t, 1);
}
/* the same for a long run that gets a name */
static int t_split_run(VM *vm, STable *t) {
    if (!vm->lua || t->list != NULL || t->nent < 4 || t->run == 0U || t->ents[0].key.as.i < 0) return 0;
    STable *const l = vm_new_table(vm, 0);
    l->ents = t->ents; l->cap = t->cap; l->nent = t->nent; l->count = t->count; l->idxcap = t->idxcap; l->run = t->run; l->h.xt = t->h.xt; l->version = t->version;
    t->ents = NULL; t->cap = 0; t->nent = 0; t->count = 0; t->idxcap = 0U; t->run = 0U;
    t->ents = vm_mem(vm, NULL, 0, 4U * sizeof(TEntry));
    t->cap = 4;
    t->version++;
    t->list = l;
    gc_wb(vm, &t->h, v_obj(T_TABLE, l));
    return 1;
}
#else
static int t_split(VM *vm, STable *t) { (void)vm; (void)t; return 0; }
static int t_split_run(VM *vm, STable *t) { (void)vm; (void)t; return 0; }
#endif
static int t_is_run(const TEntry *e, int64_t n) {   /* (dead entries do not count: the caller drops them) */
    while (n > 0 && e->key.type == T_NIL) { e++; n--; }
    if (n > 0 && (e[0].key.type != T_INT || e[0].key.as.i > INT64_MAX - INT32_MAX)) return 0;
    for (int64_t i = 1, next = n > 0 ? e[0].key.as.i + 1 : 0; i < n; i++) {
        if (e[i].key.type == T_NIL) continue;
        if (e[i].key.type != T_INT || e[i].key.as.i != next) return 0;
        next++;
    }
    return 1;
}
/* Lua: the key before the first of a run (t[0] after t[1 .. n], a list filled from its end): the order of a table's entries means nothing there, so
 * the entry goes in front and the table stays a run. Places are kept free at the front, as many as half the entries: the cost stays constant. */
static TEntry *t_new_front(VM *vm, STable *t, int64_t key) {
    if (t->idxcap != 0U) {
        t->ents--;
        t->cap++;
        t->idxcap--;
    } else if (!t_run(t) || t->h.icap != 0U || key == 0) {
        memmove(t->ents + 1, t->ents, (size_t)t->nent * sizeof(TEntry));
    } else {
        const int64_t slack = t->nent / 2 + 8, total = t->cap + slack;
        if ((uint64_t)total > vm->lim.max_table_entries || total > INT64_C(1) << 30) vm_fatal(vm, RS_MEMORY, "table size limit exceeded");
        t->ents = vm_mem(vm, t->ents, (size_t)t->cap * sizeof(TEntry), (size_t)total * sizeof(TEntry));
        memmove(t->ents + slack, t->ents, (size_t)t->nent * sizeof(TEntry));
        t->ents += slack - 1;
        t->idxcap = (uint32_t)(slack - 1);
        t->cap++;
    }
    t->run = run_mark(key);
    return t->ents;
}
/* the place for a new entry with this key (known to be absent) */
static TEntry *t_new_entry(VM *vm, STable **tp, SpValue key) {
    STable *t = *tp;
    if (t->nent == t->cap && t->cap * 2 > TABLE_SMALL && !t_run(t) && t_split(vm, t) && key.type == T_INT) *tp = t = t->list;
    if (t->nent == t->cap && t->idx == NULL && (int64_t)t->idxcap * 2 >= t->nent && t->idxcap != 0) t_unslide(t);   /* a queue goes round in its place */
    if (t->nent == t->cap) {
        t_unslide(t);
        int64_t nc = t->count * 2 > t->cap ? (t->cap ? t->cap * 2 : 4) : (t->cap ? t->cap : 4);
        t_rebuild(vm, t, nc);
    }
    if (t->idx && t->iused > t->idxcap / 4U * 3U) t_index_fill(t);   /* mostly places where entries were taken out: a search has to find an end */
    if (key.type == T_INT && vm->lua && t->run != 0U && t->idx == NULL && t->nent != 0 && t->nent == t->count && t->h.xt == 0U && key.as.i >= 0 && key.as.i == t->ents[0].key.as.i - 1)
        return t_new_front(vm, t, key.as.i);
    if (t_run(t) && key.type != T_INT) (void)t_split_run(vm, t);
    if (t_run(t) && !(key.type == T_INT && (t->nent ? key.as.i == t->ents[0].key.as.i + t->nent : key.as.i <= INT64_MAX - INT32_MAX))) t_index(vm, t);
    if (t->run != 0U && !(key.type == T_INT && key.as.i == t->ents[0].key.as.i + t->nent)) t->run = 0U;
    return &t->ents[t->nent];
}

static void t_rebuild(VM *vm, STable *t, int64_t newcap) {
    t_unslide(t);
    t->h.xt = 0U;
    if ((uint64_t)newcap > vm->lim.max_table_entries || newcap > INT64_C(1) << 30) vm_fatal(vm, RS_MEMORY, "table size limit exceeded");
    int64_t icap = 0;
    if (newcap > TABLE_SMALL) icap = t_icap(newcap);
    const int run = icap && !t->idx && (t_run(t) || t_is_run(t->ents, t->nent));
    if (run) icap = 0;
    int64_t n = 0;
    if (t->ents && newcap == t->cap && t->nent != t->count && icap == (int64_t)t->idxcap) {
        /* only dead entries to drop: compact the entry array and refill the index where they are (no allocation) */
        for (int64_t i = 0; i < t->nent; i++)
            if (t->ents[i].key.type != T_NIL) { if (n != i) t->ents[n] = t->ents[i]; n++; }
        t->nent = n;
        if (t->idx) t_index_fill(t);
        t_note(t);
        return;
    }
    int32_t *ni = icap ? vm_mem(vm, NULL, 0, (size_t)icap * sizeof(int32_t)) : NULL;
    if (t->ents && t->nent == t->count && newcap >= t->cap && !table_inline(t)) {
        /* no dead entries: grow the entry array where it is (no second copy of a big table alive at once) */
        t->ents = vm_mem(vm, t->ents, (size_t)t->cap * sizeof(TEntry), (size_t)newcap * sizeof(TEntry));
        n = t->nent;
    } else {
        TEntry *ne = vm_mem(vm, NULL, 0, (size_t)newcap * sizeof(TEntry));
        for (int64_t i = 0; i < t->nent; i++)
            if (t->ents[i].key.type != T_NIL) ne[n++] = t->ents[i];
        if (t->ents && !table_inline(t)) vm_mem(vm, t->ents, (size_t)t->cap * sizeof(TEntry), 0);
        t->ents = ne;
    }
    if (t->idx) vm_mem(vm, t->idx, (size_t)t->idxcap * sizeof(int32_t), 0);
    t->cap = newcap;
    t->nent = n;
    t->idx = ni;
    t->idxcap = (uint32_t)icap;
    if (ni) t_index_fill(t);
    t_note(t);
}

int table_reserve(VM *vm, STable *t, int64_t n) {
    if (n < t->count) n = t->count;
    if (n > t->cap || !t->ents) t_rebuild(vm, t, n < 4 ? 4 : n);
    return 0;
}

int table_fill_list(VM *vm, STable *t, int64_t first, const SArray *a) {
    const int64_t n = a->len;
    if (n <= 0 || n > INT32_MAX / 4 || t->list != NULL || t->nent != 0 || t->idx != NULL || t->idxcap != 0U || t->run != 0U || t->h.xt != 0U || first < 0 || first > INT32_MAX) return 0;
    for (int64_t k = 0; k < n; k++) if (array_get(a, k).type == T_NIL) return 0;
    if (n > t->cap || !t->ents) t_rebuild(vm, t, n < 4 ? 4 : n);
    TEntry *const e = t->ents;
    for (int64_t k = 0; k < n; k++) {
        const SpValue v = array_get(a, k);
        gc_wb(vm, &t->h, v);
        e[k].key = v_int(first + k);
        e[k].val = v;
    }
    t->nent = t->count = n;
    t->version++;
    t->run = run_mark(first);
    return 1;
}

int table_get(VM *vm, STable *t, SpValue key, SpValue *out, int *found) {
    int64_t e;
    if (key.type == T_INT) {
    as_int:
        t = SP_INTS(t);
        e = t_find_int(t, key.as.i, hash_int(key.as.i), NULL);
        if (e >= 0) { *out = t->ents[e].val; if (found) *found = 1; }
        else { *out = v_nil(); if (found) *found = 0; }
        return 0;
    }
    if (norm_key(vm, &key)) return 1;
    if (key.type == T_STRING) {
        SString *s = AS_STR(key);
        e = t_find_sstr(t, s, str_hash(s), NULL, NULL);
    } else if (key.type == T_INT) {
        goto as_int;
    } else {
        e = t_find(t, key, hash_value(key), NULL);
    }
    if (e >= 0) { *out = t->ents[e].val; if (found) *found = 1; }
    else { *out = v_nil(); if (found) *found = 0; }
    return 0;
}

/* the entry index of an integer key, or -1 (the JIT's table helpers) */
int64_t table_find_int(const STable *t, int64_t k) { return t_find_int(SP_INTS(t), k, hash_int(k), NULL); }

/* Same as table_get_str for a key that is already an SString. */
int table_get_sstr(const STable *t, const SString *key, SpValue *out) {
    int64_t e = t_find_sstr(t, key, str_hash_peek(key), NULL, NULL);
    if (e < 0) return 0;
    if (out) *out = t->ents[e].val;
    return 1;
}
static inline int64_t find_sstr_(const STable *t, const SString *key) {
    if (key->hash != 0U && !(t->names & SP_NAME_BIT(key->hash))) return -1;   /* no key with such a hash was ever put in */
    /* most keys come from the program's text: the entry holds the very string object (interned; a string made a moment ago is in no table yet) */
    if (key->h.xt) {
        if (!t->idx) {
            if (!t_run(t)) for (const TEntry *te = t->ents, *const end = te + t->nent; te < end; te++) if (te->key.as.o == &key->h && te->key.type == T_STRING) return te - t->ents;
        } else if (key->hash) {
            const uint64_t mask = (uint64_t)t->idxcap - 1;
            for (uint64_t i = mix64(key->hash) & mask;; i = (i + 1) & mask) {
                const int32_t e = t->idx[i];
                if (e == -1) break;
                if (e >= 0 && t->ents[e].key.as.o == &key->h && t->ents[e].key.type == T_STRING) return e;
            }
        }
    }
    return t_find_sstr(t, key, str_hash_peek(key), NULL, NULL);
}
_Thread_local uint32_t table_name_at[1024];
int64_t table_seek_sstr(const STable *t, const SString *key) {
    const int64_t ix = find_sstr_(t, key);
    if (ix >= 0) table_name_at[((uintptr_t)key >> 4 ^ (uintptr_t)key >> 14) & 1023U] = (uint32_t)ix;
    return ix;
}
int64_t table_find_sstr(const STable *t, const SString *key) { return table_find_name(t, key); }
int table_get_str(STable *t, const char *s, size_t len, SpValue *out) {
    if (!t->idx) {
        if (t_run(t)) return 0;
        for (int64_t e = 0; e < t->nent; e++) {
            SpValue k = t->ents[e].key;
            if (k.type == T_STRING && AS_STR(k)->len == len && memcmp(AS_STR(k)->dp, s, len) == 0) { if (out) *out = t->ents[e].val; return 1; }
        }
        return 0;
    }
    uint32_t h32 = str_hash_calc(s, len);
    uint64_t h = mix64(h32);
    uint64_t mask = (uint64_t)t->idxcap - 1;
    uint64_t i = h & mask;
    for (;;) {
        int32_t e = t->idx[i];
        if (e == -1) return 0;
        if (e >= 0) {
            SpValue k = t->ents[e].key;
            if (k.type == T_STRING && (AS_STR(k)->hash == h32 || !AS_STR(k)->hash) && AS_STR(k)->len == len &&
                memcmp(AS_STR(k)->dp, s, len) == 0) {
                if (out) *out = t->ents[e].val;
                return 1;
            }
        }
        i = (i + 1) & mask;
    }
}

int table_set(VM *vm, STable *t, SpValue key, SpValue val) {
    if (t->meta && vm->lua && key.type != T_NIL) {   /* __newindex */
        SpValue o;
        int found = 0;
        if (table_get(vm, t, key, &o, &found)) return 1;
        if (!found) { const int rc = lua_newindex(vm, v_obj(T_TABLE, t), key, val); if (rc >= 0) return rc; }
    }
    return table_set_raw(vm, t, key, val);
}
int64_t table_find_any(VM *vm, STable *t, SpValue key) {
    if (norm_key(vm, &key)) return -1;
    if (key.type == T_INT) return t_find_int(SP_INTS(t), key.as.i, hash_int(key.as.i), NULL);
    if (key.type == T_STRING) return table_find_sstr(t, AS_STR(key));
    return t_find(t, key, hash_value(key), NULL);
}
/* the entry of a key that is a float without an integer value, a bool or an object (compared by identity), or -1. `hint`: the entry to try first. */
int64_t table_find_other(const STable *t, SpValue k, int64_t hint) {
    if ((uint64_t)hint < (uint64_t)t->nent && t->ents[hint].key.type == k.type && t->ents[hint].key.as.i == k.as.i) return hint;
    if (!t->idx) {
        if (t_run(t)) return -1;
        for (int64_t e = 0; e < t->nent; e++) if (t->ents[e].key.type == k.type && t->ents[e].key.as.i == k.as.i) return e;
        return -1;
    }
    const uint64_t mask = (uint64_t)t->idxcap - 1;
    for (uint64_t i = hash_value(k) & mask;; i = (i + 1) & mask) {
        const int32_t e = t->idx[i];
        if (e == -1) return -1;
        if (e >= 0 && t->ents[e].key.type == k.type && t->ents[e].key.as.i == k.as.i) return e;
    }
}
int table_set_raw(VM *vm, STable *t, SpValue key, SpValue val) {
    int64_t slot = -1;
    uint64_t h;
    int64_t e;
    if (key.type == T_INT) {
    as_int:
        if (val.type != T_NIL) return !table_put_int(vm, t, key.as.i, val);
        t = SP_INTS(t);
        h = hash_int(key.as.i);
        e = t_find_int(t, key.as.i, h, &slot);
    } else if (norm_key(vm, &key)) {
        return 1;
    } else if (key.type == T_STRING) {
        SString *s = AS_STR(key);
        e = t_find_sstr(t, s, str_hash(s), &slot, &h);
        if (e < 0 && val.type != T_NIL) t->names |= SP_NAME_BIT(str_hash(s));
    } else if (key.type == T_INT) {
        goto as_int;
    } else {
        h = hash_value(key);
        e = t_find(t, key, h, &slot);
    }
    if (val.type == T_NIL) { /* delete */
        if (e >= 0) {
            if (t_run(t) || t->run != 0U) {
                if (e == t->nent - 1) { if (--t->nent == 0) t->run = 0U; }   /* off its end: still a run */
                else if (e == 0 && t_drop_first(t)) return 0;
                else if (!t_run(t)) t->run = 0U;   /* a small one: its entries are scanned from now on */
                else { t_index(vm, t); e = t_find_int(t, key.as.i, h, &slot); }
            }
            t->ents[e].key = v_nil();
            t->ents[e].val = v_nil();
            if (--t->count == 0 && t->idx == NULL && t->idxcap == 0) t->nent = 0;   /* emptied: the next entry is the first one again */
            if (t->idx) { t_idx_drop(t, (uint64_t)slot); if (e == t->nent - 1) t_trim(t); }
            t->version++;
        }
        return 0;
    }
    gc_wb(vm, &t->h, key);
    gc_wb(vm, &t->h, val);
    if (e >= 0) { t->ents[e].val = val; return 0; }
    TEntry *const te = t_new_entry(vm, &t, key);
    te->key = key;
    te->val = val;
    if (t->idx) t_idx_insert_h(t, (int32_t)t->nent, h);
    if (t->nent++ == 0 && t->ents[0].key.type == T_INT) t_note(t);
    t->count++;
    t->version++;
    return 0;
}

int table_put_int(VM *vm, STable *t, int64_t key, SpValue val) {
    t = SP_INTS(t);
    const uint64_t h = hash_int(key);
    if (t->idx != NULL) {
        const uint64_t mask = (uint64_t)t->idxcap - 1;
        uint64_t i = h & mask, at = UINT64_MAX;   /* the first free place on the way */
        for (;; i = (i + 1) & mask) {
            const int32_t e = t->idx[i];
            if (e >= 0) {
                TEntry *const te = &t->ents[e];
                if (te->key.type == T_INT && te->key.as.i == key) { gc_wb(vm, &t->h, val); te->val = val; return 1; }
            } else {
                if (at == UINT64_MAX) at = i;
                if (e == -1) break;
            }
        }
        if (t->nent < t->cap && t->iused <= t->idxcap / 4U * 3U && t->run == 0U) {
            TEntry *const te = &t->ents[t->nent];
            gc_wb(vm, &t->h, val);
            te->key = v_int(key);
            te->val = val;
            if (t->idx[at] == -1) t->iused++;
            t->idx[at] = (int32_t)t->nent++;
            t->count++;
            t->version++;
            return 1;
        }
    } else {
        const int64_t e = t_find_int(t, key, h, NULL);
        if (e >= 0) { gc_wb(vm, &t->h, val); t->ents[e].val = val; return 1; }
    }
    table_insert_int_absent(vm, t, key, val);
    return 1;
}
/* t[key] = nil for an integer key: the same as table_set without the generic key dispatch */
void table_delete_int(VM *vm, STable *t, int64_t key) {
    int64_t slot = -1;
    t = SP_INTS(t);
    if (t->run != 0U && t->nent > 1 && t->ents[0].key.as.i == key && t_drop_first(t)) return;   /* a queue */
    int64_t e = t_find_int(t, key, hash_int(key), &slot);
    if (e < 0) return;
    if (t_run(t) || t->run != 0U) {
        if (e == t->nent - 1) { if (--t->nent == 0) t->run = 0U; }
        else if (e == 0 && t_drop_first(t)) return;
        else if (!t_run(t)) t->run = 0U;
        else { t_index(vm, t); e = t_find_int(t, key, hash_int(key), &slot); }
    }
    t->ents[e].key = v_nil();
    t->ents[e].val = v_nil();
    if (t->idx) { t_idx_drop(t, (uint64_t)slot); if (e == t->nent - 1) t_trim(t); }
    t->count--;
    t->version++;
}

/* t[key] = nil for a string of a small table; 0: not one of those, nothing was done */
int table_delete_small(STable *t, const SString *key) {
    if (t->idx != NULL || t->run != 0U || t->idxcap != 0 || t->nent > TABLE_SMALL) return 0;
    for (int64_t e = 0; e < t->nent; e++) {
        if (t->ents[e].key.type != T_STRING || AS_STR(t->ents[e].key) != key) continue;
        t->ents[e].key = v_nil();
        t->ents[e].val = v_nil();
        t->version++;
        if (--t->count == 0) t->nent = 0;
        return 1;
    }
    return 0;
}

/* the tail of table_set for a new integer key: the JIT's helper has just searched for it and found nothing */
void table_insert_int_absent(VM *vm, STable *t, int64_t key, SpValue val) {
    const SpValue k = v_int(key);
    t = SP_INTS(t);
    TEntry *const te = t_new_entry(vm, &t, k);
    gc_wb(vm, &t->h, val);
    te->key = k;
    te->val = val;
    if (t->idx) t_idx_insert_h(t, (int32_t)t->nent, hash_int(key));
    if (t->nent++ == 0 && t->ents[0].key.type == T_INT) t_note(t);
    t->count++;
    t->version++;
}

/* the same for a string key */
void table_insert_sstr_absent(VM *vm, STable *t, SString *key, SpValue val) {
    const SpValue k = v_obj(T_STRING, key);
    const uint32_t h32 = str_hash(key);
    t->names |= SP_NAME_BIT(h32);
    gc_wb(vm, &t->h, k);
    gc_wb(vm, &t->h, val);
    TEntry *const te = t_new_entry(vm, &t, k);
    te->key = k;
    te->val = val;
    if (t->idx) t_idx_insert_h(t, (int32_t)t->nent, mix64(h32));
    if (t->nent++ == 0 && t->ents[0].key.type == T_INT) t_note(t);
    t->count++;
    t->version++;
}

/* the pairs of a table literal (n <= TABLE_SMALL, a fresh table of capacity n): entries are appended directly, a repeated key overwrites
 * the earlier value. Returns 1 when a key needs the general path (nil, a float), 0 when done. */
static int table_init_run(STable *t, const SpValue *kv, unsigned n) {   /* {1: a, 2: b, ...} of any length: a run is filled in place */
    if (!t_run(t) || t->cap < (int64_t)n || t->nent != 0 || kv[0].type != T_INT || kv[0].as.i > INT64_MAX - INT32_MAX) return 1;
    const int64_t k0 = kv[0].as.i;
    TEntry *const e = t->ents;
    for (unsigned i = 0; i < n; i++) {
        if (kv[2 * i].type != T_INT || kv[2 * i].as.i != k0 + (int64_t)i || kv[2 * i + 1].type == T_NIL) return 1;
        e[i].key = kv[2 * i];
        e[i].val = kv[2 * i + 1];
    }
    t->nent = n;
    t->count = n;
    t->version += n;
    t_note(t);
    return 0;
}
int table_init_small(STable *t, const SpValue *kv, unsigned n) {
    if (n > TABLE_SMALL) return table_init_run(t, kv, n);
    if (t->cap > TABLE_SMALL || t->idx != NULL || t->cap < (int64_t)n || t->nent != 0) return 1;
    int up = 1;   /* the keys were i, i + 1, ... so far: the next of them is new */
    for (unsigned i = 0; i < n; i++) {
        const SpValue k = kv[2 * i], v = kv[2 * i + 1];
        int64_t e;
        if (k.type == T_NIL || k.type == T_FLOAT || v.type == T_NIL) return 1;
        up = up && k.type == T_INT && (i == 0U || (k.as.i > kv[0].as.i && k.as.i - kv[0].as.i == (int64_t)i));
        for (e = up ? t->nent : 0; e < t->nent; e++) {
            const SpValue ek = t->ents[e].key;
            if (ek.type != k.type) continue;
            if (k.type == T_STRING) {
                const SString *x = AS_STR(ek), *y = AS_STR(k);
                if (x == y || (x->len == y->len && memcmp(x->dp, y->dp, x->len) == 0)) break;
            } else if (key_eq(ek, k)) break;
        }
        if (e < t->nent) { t->ents[e].val = v; continue; }
        if (k.type == T_STRING) t->names |= SP_NAME_BIT(str_hash(AS_STR(k)));
        t->ents[t->nent].key = k;
        t->ents[t->nent].val = v;
        t->nent++;
        t->count++;
        t->version++;
    }
    t_note(t);
    return 0;
}

/* table_init_small for keys the caller knows are distinct strings or integers (a literal's constant keys): no duplicate scan. The caller sets
 * t->run when they are a run of at most TABLE_SMALL. */
int table_init_distinct(STable *t, const SpValue *kv, unsigned n) {
    if (n > TABLE_SMALL) return table_init_run(t, kv, n);
    if (t->cap > TABLE_SMALL || t->idx != NULL || t->cap < (int64_t)n || t->nent != 0) return 1;
    for (unsigned i = 0; i < n; i++) if (kv[2 * i + 1].type == T_NIL) return 1;
    for (unsigned i = 0; i < n; i++) {
        t->ents[i].key = kv[2 * i];
        t->ents[i].val = kv[2 * i + 1];
        if (kv[2 * i].type == T_STRING) t->names |= SP_NAME_BIT(str_hash(AS_STR(kv[2 * i])));
    }
    t->nent = (int64_t)n;
    t->count = (int64_t)n;
    t->version += n;
    return 0;
}

void table_set_str(VM *vm, STable *t, const char *s, size_t len, SpValue v) {
    SpValue k = v_obj(T_STRING, vm_new_string(vm, s, len));
    table_set(vm, t, k, v);
}

/* cursor iteration over live entries; returns next cursor or -1 at end */
int64_t table_next(STable *t, int64_t cursor, SpValue *k, SpValue *v) {
    if (t->list != NULL) {   /* the list first */
        if (cursor < SP_NEXT_NAMES) {
            const int64_t c = table_next(t->list, cursor, k, v);
            if (c >= 0) return c;
            cursor = SP_NEXT_NAMES;
        }
        for (cursor -= SP_NEXT_NAMES; cursor < t->nent; cursor++) {
            if (t->ents[cursor].key.type == T_NIL) continue;
            if (k) *k = t->ents[cursor].key;
            if (v) *v = t->ents[cursor].val;
            return cursor + 1 + SP_NEXT_NAMES;
        }
        return -1;
    }
    while (cursor < t->nent) {
        if (t->ents[cursor].key.type != T_NIL) {
            if (k) *k = t->ents[cursor].key;
            if (v) *v = t->ents[cursor].val;
            return cursor + 1;
        }
        cursor++;
    }
    return -1;
}
