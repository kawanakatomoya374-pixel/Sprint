/* compress: the speed-critical parts of the archive tools (stdlib/archive.sp does the containers: gzip, tar, zip, xz).
 *
 *   compress.crc32(bytes, crc = 0) -> int        compress.adler32(bytes, a = 1) -> int        compress.crc64(bytes, crc = 0) -> int (the low 63 bits matter only as a checksum: use ==)
 *   compress.inflate(bytes, start = 0, max = 1 GiB) -> [typed.u8, end]   a raw deflate stream (RFC 1951); `end` is the index of the byte after it
 *   compress.deflate(bytes, level = 6) -> typed.u8                       a raw deflate stream: hash chains, lazy matching, dynamic Huffman blocks (level 0 = stored, 1..9)
 *   compress.to_text(bytes, start = 0, end = len) -> string               the bytes as a string, untouched
 *   compress.xz_decode(bytes, max = 1 GiB) -> typed.u8                   an .xz file: LZMA2 blocks, CRC32 / CRC64 / no check (other checks are skipped, other filters refused)
 */
#include "lib_int.h"

#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- checksums */
static uint32_t crc32_tab[256];
static uint64_t crc64_tab[256];
static int tabs_ready;

static void make_tabs(void) {
    if (tabs_ready) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        uint64_t d = i;
        for (int k = 0; k < 8; k++) {
            c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            d = (d & 1u) ? 0xC96C5795D7870F42ull ^ (d >> 1) : d >> 1;
        }
        crc32_tab[i] = c;
        crc64_tab[i] = d;
    }
    tabs_ready = 1;
}
static uint32_t crc32_update(uint32_t crc, const uint8_t *p, size_t n) {
    uint32_t c = ~crc;
    for (size_t i = 0; i < n; i++) c = crc32_tab[(c ^ p[i]) & 0xFFu] ^ (c >> 8);
    return ~c;
}
static uint64_t crc64_update(uint64_t crc, const uint8_t *p, size_t n) {
    uint64_t c = ~crc;
    for (size_t i = 0; i < n; i++) c = crc64_tab[(c ^ p[i]) & 0xFFu] ^ (c >> 8);
    return ~c;
}

/* the bytes of a string or typed.u8 */
static int get_bytes(VM *vm, SpValue v, const uint8_t **p, size_t *n, const char *who) {
    if (v.type == T_STRING) {
        *p = (const uint8_t *)AS_STR(v)->dp;
        *n = (size_t)AS_STR(v)->len;
        return 0;
    }
    if (typed_u8_data(v)) {
        *p = typed_u8_data(v);
        *n = (size_t)typed_len(v);
        return 0;
    }
    return vm_set_error(vm, E_TYPE, "%s takes a string or typed.u8 bytes", who);
}

static int z_crc32(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const uint8_t *p;
    size_t n;
    int64_t init = 0;
    if (get_bytes(vm, argv[0], &p, &n, "compress.crc32")) return 1;
    if (argc > 1 && need_int(vm, argv[1], "crc", &init)) return 1;
    make_tabs();
    *ret = v_int((int64_t)crc32_update((uint32_t)init, p, n));
    return 0;
}
static int z_adler32(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const uint8_t *p;
    size_t n;
    int64_t init = 1;
    if (get_bytes(vm, argv[0], &p, &n, "compress.adler32")) return 1;
    if (argc > 1 && need_int(vm, argv[1], "adler", &init)) return 1;
    uint32_t a = (uint32_t)init & 0xFFFFu, b = ((uint32_t)init >> 16) & 0xFFFFu;
    for (size_t i = 0; i < n; i++) {
        a = (a + p[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    *ret = v_int((int64_t)((b << 16) | a));
    return 0;
}
static int z_crc64(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const uint8_t *p;
    size_t n;
    int64_t init = 0;
    if (get_bytes(vm, argv[0], &p, &n, "compress.crc64")) return 1;
    if (argc > 1 && need_int(vm, argv[1], "crc", &init)) return 1;
    make_tabs();
    *ret = v_int((int64_t)(crc64_update((uint64_t)init, p, n) & 0x7FFFFFFFFFFFFFFFull));
    return 0;
}

/* ---------------------------------------------------------------- output buffer */
typedef struct {
    uint8_t *d;
    size_t len, cap, max;
    int err; /* 1 out of memory, 2 over the limit */
} ZOut;

static int out_room(ZOut *o, size_t more) {
    if (o->err) return 0;
    if (more > o->max - o->len) { o->err = 2; return 0; }
    size_t need = o->len + more;
    if (need > o->cap) {
        size_t nc = o->cap ? o->cap : 4096;
        while (nc < need) nc *= 2;
        if (nc > o->max) nc = o->max > need ? o->max : need;
        uint8_t *nd = realloc(o->d, nc);
        if (!nd) { o->err = 1; return 0; }
        o->d = nd;
        o->cap = nc;
    }
    return 1;
}
static void out_byte(ZOut *o, uint8_t b) {
    if (out_room(o, 1)) o->d[o->len++] = b;
}

/* ---------------------------------------------------------------- inflate */
typedef struct {
    const uint8_t *p;
    size_t n, pos;
    uint64_t buf;
    int cnt;
    int over; /* read past the end */
} BitIn;

static void bi_fill(BitIn *b) {
    while (b->cnt <= 56 && b->pos < b->n) {
        b->buf |= (uint64_t)b->p[b->pos++] << b->cnt;
        b->cnt += 8;
    }
}
static uint32_t bi_get(BitIn *b, int n) {
    if (n == 0) return 0;
    if (b->cnt < n) bi_fill(b);
    if (b->cnt < n) { b->over = 1; return 0; }
    uint32_t v = (uint32_t)(b->buf & ((1ull << n) - 1));
    b->buf >>= n;
    b->cnt -= n;
    return v;
}

typedef struct {
    uint16_t t[1 << 15];
    int bits;
} Huff;

static const uint16_t len_base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t len_ext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t dist_base[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t dist_ext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

/* a table for canonical codes: entry = symbol | length << 9, 0 = no such code. Returns 0, or 1 when the lengths do not make a usable code. */
static int huff_build(Huff *h, const uint8_t *lens, int n) {
    int count[16] = {0}, maxl = 0;
    for (int i = 0; i < n; i++) {
        count[lens[i]]++;
        if (lens[i] > maxl) maxl = lens[i];
    }
    count[0] = 0;
    if (maxl == 0) { h->bits = 1; h->t[0] = h->t[1] = 0; return 0; }
    int left = 1;
    for (int l = 1; l <= maxl; l++) {
        left <<= 1;
        left -= count[l];
        if (left < 0) return 1; /* over-subscribed */
    }
    uint32_t next[16];
    uint32_t code = 0;
    for (int l = 1; l <= 15; l++) {
        code = (code + (uint32_t)count[l - 1]) << 1;
        next[l] = code;
    }
    h->bits = maxl;
    memset(h->t, 0, sizeof(uint16_t) << maxl);
    for (int s = 0; s < n; s++) {
        int l = lens[s];
        if (!l) continue;
        uint32_t c = next[l]++, r = 0;
        for (int k = 0; k < l; k++) r |= ((c >> k) & 1u) << (l - 1 - k);
        uint16_t e = (uint16_t)(s | (l << 9));
        for (uint32_t i = r; i < (1u << maxl); i += 1u << l) h->t[i] = e;
    }
    return 0;
}
static int huff_sym(BitIn *b, const Huff *h) {
    if (b->cnt < h->bits) bi_fill(b);
    uint16_t e = h->t[b->buf & ((1u << h->bits) - 1)];
    int l = e >> 9;
    if (l == 0 || l > b->cnt) { b->over = 1; return -1; }
    b->buf >>= l;
    b->cnt -= l;
    return e & 511;
}

static Huff fixed_lit, fixed_dist;
static int fixed_ready;

/* inflates one stream; returns 0 or a message */
static const char *inflate_raw(BitIn *b, ZOut *o) {
    static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    Huff *lit = malloc(sizeof(Huff)), *dist = malloc(sizeof(Huff));
    if (!lit || !dist) { free(lit); free(dist); return "out of memory"; }
    const char *err = NULL;
    int last = 0;
    if (!fixed_ready) {
        uint8_t l[288];
        for (int i = 0; i < 144; i++) l[i] = 8;
        for (int i = 144; i < 256; i++) l[i] = 9;
        for (int i = 256; i < 280; i++) l[i] = 7;
        for (int i = 280; i < 288; i++) l[i] = 8;
        (void)huff_build(&fixed_lit, l, 288);
        uint8_t d[30];
        memset(d, 5, sizeof d);
        (void)huff_build(&fixed_dist, d, 30);
        fixed_ready = 1;
    }
    while (!last && !err) {
        last = (int)bi_get(b, 1);
        uint32_t type = bi_get(b, 2);
        const Huff *hl = &fixed_lit, *hd = &fixed_dist;
        if (type == 0) {
            b->buf >>= (b->cnt & 7);
            b->cnt -= b->cnt & 7;
            uint32_t len = bi_get(b, 16), nlen = bi_get(b, 16);
            if (b->over || (len ^ 0xFFFFu) != nlen) { err = "bad stored block"; break; }
            for (uint32_t i = 0; i < len; i++) {
                uint8_t c = (uint8_t)bi_get(b, 8);
                if (b->over) { err = "unexpected end of data"; break; }
                out_byte(o, c);
            }
            continue;
        }
        if (type == 3) { err = "bad block type"; break; }
        if (type == 2) {
            int nl = (int)bi_get(b, 5) + 257, nd = (int)bi_get(b, 5) + 1, nc = (int)bi_get(b, 4) + 4;
            uint8_t cl[19] = {0}, lens[320] = {0};
            for (int i = 0; i < nc; i++) cl[order[i]] = (uint8_t)bi_get(b, 3);
            Huff *ch = lit; /* the code-length code borrows the literal table */
            if (nl > 286 || nd > 30 || huff_build(ch, cl, 19)) { err = "bad dynamic block"; break; }
            int i = 0;
            while (i < nl + nd && !err) {
                int s = huff_sym(b, ch);
                if (s < 0) { err = "bad code lengths"; break; }
                if (s < 16) { lens[i++] = (uint8_t)s; continue; }
                int rep, val = 0;
                if (s == 16) {
                    if (i == 0) { err = "bad code lengths"; break; }
                    val = lens[i - 1];
                    rep = 3 + (int)bi_get(b, 2);
                } else if (s == 17) rep = 3 + (int)bi_get(b, 3);
                else rep = 11 + (int)bi_get(b, 7);
                if (i + rep > nl + nd) { err = "bad code lengths"; break; }
                while (rep--) lens[i++] = (uint8_t)val;
            }
            if (err) break;
            if (huff_build(lit, lens, nl) || huff_build(dist, lens + nl, nd)) { err = "bad Huffman code"; break; }
            hl = lit;
            hd = dist;
        }
        for (;;) {
            int s = huff_sym(b, hl);
            if (s < 0 || o->err) { err = b->over ? "unexpected end of data" : "bad Huffman code"; break; }
            if (s < 256) { out_byte(o, (uint8_t)s); continue; }
            if (s == 256) break;
            s -= 257;
            if (s >= 29) { err = "bad length code"; break; }
            size_t len = len_base[s] + bi_get(b, len_ext[s]);
            int ds = huff_sym(b, hd);
            if (ds < 0 || ds >= 30) { err = "bad distance code"; break; }
            size_t dd = dist_base[ds] + bi_get(b, dist_ext[ds]);
            if (dd > o->len) { err = "distance too far back"; break; }
            if (!out_room(o, len)) break;
            for (size_t k = 0; k < len; k++) o->d[o->len + k] = o->d[o->len + k - dd];
            o->len += len;
        }
    }
    if (!err && b->over) err = "unexpected end of data";
    free(lit);
    free(dist);
    return err;
}

static int64_t opt_int(VM *vm, int argc, SpValue *argv, int i, int64_t dflt, const char *what, int *bad) {
    int64_t v = dflt;
    if (argc > i && need_int(vm, argv[i], what, &v)) *bad = 1;
    return v;
}

static int z_inflate(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const uint8_t *p;
    size_t n;
    int bad = 0;
    if (get_bytes(vm, argv[0], &p, &n, "compress.inflate")) return 1;
    int64_t start = opt_int(vm, argc, argv, 1, 0, "start", &bad);
    int64_t max = opt_int(vm, argc, argv, 2, (int64_t)1 << 30, "max", &bad);
    if (bad) return 1;
    if (start < 0 || (uint64_t)start > n) return vm_set_error(vm, E_INDEX, "compress.inflate: start out of range");
    BitIn b = {p, n, (size_t)start, 0, 0, 0};
    ZOut o = {NULL, 0, 0, (size_t)max, 0};
    const char *err = inflate_raw(&b, &o);
    if (!err && o.err) err = o.err == 2 ? "output too large" : "out of memory";
    if (err) { free(o.d); return vm_set_error(vm, E_VALUE, "compress.inflate: %s", err); }
    size_t end = b.pos - (size_t)(b.cnt / 8); /* whole bytes still in the bit buffer were not used */
    SpValue pair[2];
    pair[0] = typed_u8_from(vm, o.d ? o.d : (const uint8_t *)"", o.len);
    free(o.d);
    pair[1] = v_int((int64_t)end);
    *ret = v_obj(T_ARRAY, array_from(vm, pair, 2));
    return 0;
}

/* ---------------------------------------------------------------- deflate */
typedef struct {
    ZOut *o;
    uint64_t buf;
    int cnt;
} BitOut;

static void bo_put(BitOut *b, uint32_t v, int n) {
    b->buf |= (uint64_t)v << b->cnt;
    b->cnt += n;
    while (b->cnt >= 8) {
        out_byte(b->o, (uint8_t)b->buf);
        b->buf >>= 8;
        b->cnt -= 8;
    }
}
static void bo_flush(BitOut *b) {
    if (b->cnt > 0) bo_put(b, 0, 8 - b->cnt);
}

/* code lengths (at most `limit` bits) for the frequencies: a Huffman tree, and when it is too deep the frequencies are halved and it is built again */
static void huff_lengths(const uint32_t *freq, int n, int limit, uint8_t *lens) {
    uint32_t f[320];
    for (int i = 0; i < n; i++) f[i] = freq[i];
    for (;;) {
        uint64_t w[640];
        int par[640], live[640], nlive = 0;
        for (int i = 0; i < n; i++) {
            lens[i] = 0;
            if (f[i]) { w[i] = f[i]; live[nlive++] = i; par[i] = -1; }
        }
        if (nlive == 0) return;
        if (nlive == 1) { lens[live[0]] = 1; return; }
        int total = n;
        while (nlive > 1) {
            int a = 0, bb = 1;
            if (w[live[bb]] < w[live[a]]) { a = 1; bb = 0; }
            for (int k = 2; k < nlive; k++) {
                if (w[live[k]] < w[live[a]]) { bb = a; a = k; }
                else if (w[live[k]] < w[live[bb]]) bb = k;
            }
            int na = live[a], nb = live[bb];
            w[total] = w[na] + w[nb];
            par[total] = -1;
            par[na] = par[nb] = total;
            int hi = a > bb ? a : bb, lo = a < bb ? a : bb;
            live[lo] = total++;
            live[hi] = live[--nlive];
        }
        int deep = 0;
        for (int i = 0; i < n; i++) {
            if (!f[i]) continue;
            int d = 0;
            for (int x = i; par[x] != -1; x = par[x]) d++;
            lens[i] = (uint8_t)d;
            if (d > limit) deep = 1;
        }
        if (!deep) return;
        for (int i = 0; i < n; i++)
            if (f[i]) f[i] = (f[i] + 1) / 2;
    }
}
static void huff_codes(const uint8_t *lens, int n, uint16_t *codes) {
    int count[16] = {0};
    for (int i = 0; i < n; i++) count[lens[i]]++;
    count[0] = 0;
    uint32_t next[16], code = 0;
    for (int l = 1; l <= 15; l++) {
        code = (code + (uint32_t)count[l - 1]) << 1;
        next[l] = code;
    }
    for (int s = 0; s < n; s++) {
        int l = lens[s];
        if (!l) { codes[s] = 0; continue; }
        uint32_t c = next[l]++, r = 0;
        for (int k = 0; k < l; k++) r |= ((c >> k) & 1u) << (l - 1 - k);
        codes[s] = (uint16_t)r;
    }
}

#define BLOCK_TOKENS 32768
typedef struct {
    uint16_t len[BLOCK_TOKENS]; /* 0 = a literal in dist */
    uint16_t dist[BLOCK_TOKENS];
    int n;
    size_t from; /* the first input byte of the block */
} Tokens;

static int len_sym(int len) {
    int s = 0;
    while (s < 28 && len_base[s + 1] <= len) s++;
    return s;
}
static int dist_sym(int d) {
    int s = 0;
    while (s < 29 && dist_base[s + 1] <= d) s++;
    return s;
}

static void emit_stored(BitOut *bo, const uint8_t *in, size_t from, size_t to, int last) {
    size_t at = from;
    do {
        size_t n = to - at > 65535 ? 65535 : to - at;
        int fin = last && at + n >= to;
        bo_put(bo, (uint32_t)fin, 1);
        bo_put(bo, 0, 2);
        bo_flush(bo);
        bo_put(bo, (uint32_t)n, 16);
        bo_put(bo, (uint32_t)n ^ 0xFFFFu, 16);
        for (size_t k = 0; k < n; k++) out_byte(bo->o, in[at + k]);
        at += n;
    } while (at < to);
}

static void emit_block(BitOut *bo, const Tokens *t, const uint8_t *in, size_t to, int last) {
    uint32_t lf[286] = {0}, df[30] = {0};
    for (int i = 0; i < t->n; i++) {
        if (t->len[i] == 0) lf[t->dist[i]]++;
        else { lf[257 + len_sym(t->len[i])]++; df[dist_sym(t->dist[i])]++; }
    }
    lf[256] = 1;
    uint8_t ll[286], dl[30];
    uint16_t lc[286], dc[30];
    huff_lengths(lf, 286, 15, ll);
    huff_lengths(df, 30, 15, dl);
    int nd = 30;
    while (nd > 1 && dl[nd - 1] == 0) nd--;
    int nl = 286;
    while (nl > 257 && ll[nl - 1] == 0) nl--;
    if (nd == 1 && dl[0] == 0) dl[0] = 1; /* a block with no matches still needs one distance code */
    huff_codes(ll, 286, lc);
    huff_codes(dl, 30, dc);
    /* the code lengths, run-length coded */
    uint8_t all[320], rl[320], rx[320];
    memcpy(all, ll, (size_t)nl);
    memcpy(all + nl, dl, (size_t)nd);
    int tot = nl + nd, nr = 0;
    for (int i = 0; i < tot;) {
        int v = all[i], run = 1;
        while (i + run < tot && all[i + run] == v) run++;
        int used = run;
        if (v == 0 && run >= 3) {
            if (run > 138) run = 138;
            used = run;
            if (run >= 11) { rl[nr] = 18; rx[nr++] = (uint8_t)(run - 11); }
            else { rl[nr] = 17; rx[nr++] = (uint8_t)(run - 3); }
        } else if (v != 0 && run >= 4) {
            rl[nr] = (uint8_t)v; rx[nr++] = 0;
            used = 1;
            int rep = run - 1;
            if (rep > 6) rep = 6;
            rl[nr] = 16; rx[nr++] = (uint8_t)(rep - 3);
            used = 1 + rep;
        } else {
            rl[nr] = (uint8_t)v; rx[nr++] = 0;
            used = 1;
        }
        i += used;
    }
    uint32_t cf[19] = {0};
    for (int i = 0; i < nr; i++) cf[rl[i]]++;
    uint8_t cl[19];
    uint16_t cc[19];
    huff_lengths(cf, 19, 7, cl);
    huff_codes(cl, 19, cc);
    static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    int ncl = 19;
    while (ncl > 4 && cl[order[ncl - 1]] == 0) ncl--;
    /* the size in bits of the dynamic block, against a stored one */
    uint64_t bits = 3 + 14 + 3 * (uint64_t)ncl;
    for (int i = 0; i < nr; i++) bits += (uint64_t)cl[rl[i]] + (uint64_t)(rl[i] == 16 ? 2 : rl[i] == 17 ? 3 : rl[i] == 18 ? 7 : 0);
    for (int i = 0; i < t->n; i++) {
        if (t->len[i] == 0) bits += ll[t->dist[i]];
        else {
            int ls = len_sym(t->len[i]), ds = dist_sym(t->dist[i]);
            bits += (uint64_t)ll[257 + ls] + len_ext[ls] + dl[ds] + dist_ext[ds];
        }
    }
    bits += ll[256];
    size_t raw = to - t->from;
    if (bits > (uint64_t)(raw + 5 * (raw / 65535 + 1)) * 8) {
        emit_stored(bo, in, t->from, to, last);
        return;
    }
    bo_put(bo, (uint32_t)last, 1);
    bo_put(bo, 2, 2);
    bo_put(bo, (uint32_t)(nl - 257), 5);
    bo_put(bo, (uint32_t)(nd - 1), 5);
    bo_put(bo, (uint32_t)(ncl - 4), 4);
    for (int i = 0; i < ncl; i++) bo_put(bo, cl[order[i]], 3);
    for (int i = 0; i < nr; i++) {
        bo_put(bo, cc[rl[i]], cl[rl[i]]);
        if (rl[i] == 16) bo_put(bo, rx[i], 2);
        else if (rl[i] == 17) bo_put(bo, rx[i], 3);
        else if (rl[i] == 18) bo_put(bo, rx[i], 7);
    }
    for (int i = 0; i < t->n; i++) {
        if (t->len[i] == 0) { bo_put(bo, lc[t->dist[i]], ll[t->dist[i]]); continue; }
        int ls = len_sym(t->len[i]), ds = dist_sym(t->dist[i]);
        bo_put(bo, lc[257 + ls], ll[257 + ls]);
        bo_put(bo, (uint32_t)(t->len[i] - len_base[ls]), len_ext[ls]);
        bo_put(bo, dc[ds], dl[ds]);
        bo_put(bo, (uint32_t)(t->dist[i] - dist_base[ds]), dist_ext[ds]);
    }
    bo_put(bo, lc[256], ll[256]);
}

#define HBITS 15
static uint32_t hash3(const uint8_t *p) { return (((uint32_t)p[0] << 10) ^ ((uint32_t)p[1] << 5) ^ p[2]) * 2654435761u >> (32 - HBITS); }

static int deflate_run(ZOut *o, const uint8_t *in, size_t n, int level) {
    BitOut bo = {o, 0, 0};
    if (level == 0) {
        emit_stored(&bo, in, 0, n, 1);
        bo_flush(&bo);
        return o->err;
    }
    int chain = level >= 9 ? 256 : level >= 7 ? 64 : level >= 5 ? 24 : level >= 3 ? 8 : 4;
    int lazy = level >= 4;
    int good = level >= 6 ? 32 : 16; /* stop looking once a match this long is found */
    int32_t *head = malloc(sizeof(int32_t) << HBITS), *prev = malloc(sizeof(int32_t) * 32768);
    Tokens *t = malloc(sizeof(Tokens));
    if (!head || !prev || !t) { free(head); free(prev); free(t); return 1; }
    for (int i = 0; i < (1 << HBITS); i++) head[i] = -1;
    t->n = 0;
    t->from = 0;
    size_t i = 0;
    int pend_len = 0, pend_dist = 0; /* a match found at i - 1 waiting to see if i has a better one */
    #define INSERT(pos) do { if ((pos) + 3 <= n) { uint32_t hh = hash3(in + (pos)); prev[(pos) & 32767] = head[hh]; head[hh] = (int32_t)(pos); } } while (0)
    while (i < n) {
        int bl = 0, bd = 0;
        if (i + 3 <= n) {
            uint32_t hh = hash3(in + i);
            int32_t c = head[hh];
            int tries = chain;
            size_t maxl = n - i > 258 ? 258 : n - i;
            while (c >= 0 && i - (size_t)c <= 32768 && tries--) {
                size_t l = 0;
                const uint8_t *a = in + c, *bp = in + i;
                if (bl < (int)maxl && a[bl] != bp[bl]) { /* cannot beat the best */ }
                else {
                    while (l < maxl && a[l] == bp[l]) l++;
                    if ((int)l > bl && l >= 3) { bl = (int)l; bd = (int)(i - (size_t)c); if (l >= (size_t)good || l == maxl) break; }
                }
                int32_t nx = prev[(size_t)c & 32767];
                if (nx >= c) break;
                c = nx;
            }
            if (bl == 3 && bd > 4096) bl = 0; /* a short match far away costs more than its literals */
        }
        if (pend_len) {
            if (bl > pend_len) { /* the match at i is better: the byte before it is a literal */
                t->len[t->n] = 0; t->dist[t->n++] = in[i - 1];
                pend_len = bl; pend_dist = bd;
                INSERT(i);
                i++;
            } else { /* take the pending match (it started at i - 1) */
                t->len[t->n] = (uint16_t)pend_len; t->dist[t->n++] = (uint16_t)pend_dist;
                size_t end = i - 1 + (size_t)pend_len;
                for (; i < end; i++) INSERT(i);
                pend_len = 0;
            }
        } else if (bl) {
            if (lazy && bl < good) { pend_len = bl; pend_dist = bd; INSERT(i); i++; }
            else {
                t->len[t->n] = (uint16_t)bl; t->dist[t->n++] = (uint16_t)bd;
                size_t end = i + (size_t)bl;
                for (; i < end; i++) INSERT(i);
            }
        } else {
            t->len[t->n] = 0; t->dist[t->n++] = in[i];
            INSERT(i);
            i++;
        }
        if (t->n >= BLOCK_TOKENS - 2 && !pend_len) {
            emit_block(&bo, t, in, i, 0);
            t->n = 0;
            t->from = i;
        }
        if (o->err) break;
    }
    if (pend_len) { t->len[t->n] = (uint16_t)pend_len; t->dist[t->n++] = (uint16_t)pend_dist; }
    #undef INSERT
    if (!o->err) emit_block(&bo, t, in, n, 1);
    bo_flush(&bo);
    free(head);
    free(prev);
    free(t);
    return o->err;
}

static int z_deflate(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const uint8_t *p;
    size_t n;
    int bad = 0;
    if (get_bytes(vm, argv[0], &p, &n, "compress.deflate")) return 1;
    int64_t level = opt_int(vm, argc, argv, 1, 6, "level", &bad);
    if (bad) return 1;
    if (level < 0 || level > 9) return vm_set_error(vm, E_VALUE, "compress.deflate: level must be 0 to 9");
    ZOut o = {NULL, 0, 0, (size_t)1 << 40, 0};
    if (deflate_run(&o, p, n, (int)level)) { free(o.d); return vm_set_error(vm, E_MEMORY, "compress.deflate: out of memory"); }
    *ret = typed_u8_from(vm, o.d ? o.d : (const uint8_t *)"", o.len);
    free(o.d);
    return 0;
}

/* ---------------------------------------------------------------- LZMA2 / xz */
typedef struct {
    const uint8_t *in;
    size_t pos, end;
    uint32_t range, code;
    int bad;
} RC;

static void rc_norm(RC *r) {
    if (r->range < (1u << 24)) {
        r->range <<= 8;
        uint32_t c = 0;
        if (r->pos < r->end) c = r->in[r->pos++];
        else r->bad = 1;
        r->code = (r->code << 8) | c;
    }
}
static int rc_init(RC *r, const uint8_t *in, size_t pos, size_t end) {
    r->in = in;
    r->pos = pos;
    r->end = end;
    r->bad = 0;
    if (end - pos < 5 || in[pos] != 0) return 1;
    r->code = ((uint32_t)in[pos + 1] << 24) | ((uint32_t)in[pos + 2] << 16) | ((uint32_t)in[pos + 3] << 8) | in[pos + 4];
    r->pos = pos + 5;
    r->range = 0xFFFFFFFFu;
    return 0;
}
static unsigned rc_bit(RC *r, uint16_t *p) {
    rc_norm(r);
    uint32_t bound = (r->range >> 11) * *p;
    if (r->code < bound) {
        r->range = bound;
        *p = (uint16_t)(*p + ((2048u - *p) >> 5));
        return 0;
    }
    r->range -= bound;
    r->code -= bound;
    *p = (uint16_t)(*p - (*p >> 5));
    return 1;
}
static uint32_t rc_direct(RC *r, int n) {
    uint32_t v = 0;
    while (n--) {
        rc_norm(r);
        r->range >>= 1;
        unsigned b = 0;
        if (r->code >= r->range) { r->code -= r->range; b = 1; }
        v = (v << 1) | b;
    }
    return v;
}
static unsigned rc_tree(RC *r, uint16_t *probs, int bits) {
    unsigned m = 1;
    for (int i = 0; i < bits; i++) m = (m << 1) + rc_bit(r, probs + m);
    return m - (1u << bits);
}
static unsigned rc_rtree(RC *r, uint16_t *probs, int bits) {
    unsigned m = 1, sym = 0;
    for (int i = 0; i < bits; i++) {
        unsigned b = rc_bit(r, probs + m);
        m = (m << 1) + b;
        sym |= b << i;
    }
    return sym;
}

typedef struct {
    uint16_t choice, choice2, low[16][8], mid[16][8], high[256];
} LenDec;

typedef struct {
    int lc, lp, pb;
    unsigned state;
    uint32_t rep[4];
    uint16_t is_match[12 << 4], is_rep[12], rep_g0[12], rep_g1[12], rep_g2[12], rep0_long[12 << 4];
    uint16_t slot[4][64], spec[115], align[16];
    LenDec len, rlen;
    uint16_t *lit;
} Lzma;

static void prob_fill(uint16_t *p, size_t n) {
    for (size_t i = 0; i < n; i++) p[i] = 1024;
}
static void len_init(LenDec *l) {
    l->choice = l->choice2 = 1024;
    prob_fill(&l->low[0][0], 16 * 8);
    prob_fill(&l->mid[0][0], 16 * 8);
    prob_fill(l->high, 256);
}
static void lzma_reset_state(Lzma *z) {
    z->state = 0;
    for (int i = 0; i < 4; i++) z->rep[i] = 0;
    prob_fill(z->is_match, 12 << 4); prob_fill(z->is_rep, 12); prob_fill(z->rep_g0, 12); prob_fill(z->rep_g1, 12); prob_fill(z->rep_g2, 12); prob_fill(z->rep0_long, 12 << 4);
    prob_fill(&z->slot[0][0], 4 * 64); prob_fill(z->spec, 115); prob_fill(z->align, 16);
    len_init(&z->len); len_init(&z->rlen);
    if (z->lit) prob_fill(z->lit, (size_t)0x300 << (z->lc + z->lp));
}
static unsigned len_decode(RC *r, LenDec *l, unsigned pos_state) {
    if (!rc_bit(r, &l->choice)) return rc_tree(r, l->low[pos_state], 3);
    if (!rc_bit(r, &l->choice2)) return 8 + rc_tree(r, l->mid[pos_state], 3);
    return 16 + rc_tree(r, l->high, 8);
}

/* decodes LZMA symbols into `o` until `target` bytes of it exist; dict_start is where this dictionary began */
static const char *lzma_chunk(Lzma *z, RC *r, ZOut *o, size_t target, size_t dict_start) {
    unsigned pbmask = (1u << z->pb) - 1, lpmask = (1u << z->lp) - 1;
    while (o->len < target) {
        if (r->bad) return "truncated LZMA data";
        size_t pos = o->len - dict_start;
        unsigned ps = (unsigned)pos & pbmask;
        if (!rc_bit(r, &z->is_match[(z->state << 4) + ps])) {
            unsigned prev = pos > 0 ? o->d[o->len - 1] : 0;
            uint16_t *probs = z->lit + (size_t)0x300 * ((((unsigned)pos & lpmask) << z->lc) + (prev >> (8 - z->lc)));
            unsigned sym = 1;
            if (z->state >= 7) {
                if (z->rep[0] >= pos) return "bad distance";
                unsigned mb = o->d[o->len - z->rep[0] - 1];
                do {
                    unsigned mbit = (mb >> 7) & 1;
                    mb <<= 1;
                    unsigned b = rc_bit(r, &probs[((1 + mbit) << 8) + sym]);
                    sym = (sym << 1) | b;
                    if (mbit != b) break;
                } while (sym < 0x100);
            }
            while (sym < 0x100) sym = (sym << 1) | rc_bit(r, &probs[sym]);
            if (!out_room(o, 1)) return "output limit";
            o->d[o->len++] = (uint8_t)sym;
            z->state = z->state < 4 ? 0 : z->state < 10 ? z->state - 3 : z->state - 6;
            continue;
        }
        unsigned len;
        if (rc_bit(r, &z->is_rep[z->state])) {
            if (pos == 0) return "bad distance";
            if (!rc_bit(r, &z->rep_g0[z->state])) {
                if (!rc_bit(r, &z->rep0_long[(z->state << 4) + ps])) {
                    if (z->rep[0] >= pos) return "bad distance";
                    z->state = z->state < 7 ? 9 : 11;
                    if (!out_room(o, 1)) return "output limit";
                    o->d[o->len] = o->d[o->len - z->rep[0] - 1];
                    o->len++;
                    continue;
                }
            } else {
                uint32_t dist;
                if (!rc_bit(r, &z->rep_g1[z->state])) dist = z->rep[1];
                else {
                    if (!rc_bit(r, &z->rep_g2[z->state])) dist = z->rep[2];
                    else { dist = z->rep[3]; z->rep[3] = z->rep[2]; }
                    z->rep[2] = z->rep[1];
                }
                z->rep[1] = z->rep[0];
                z->rep[0] = dist;
            }
            len = len_decode(r, &z->rlen, ps);
            z->state = z->state < 7 ? 8 : 11;
        } else {
            z->rep[3] = z->rep[2]; z->rep[2] = z->rep[1]; z->rep[1] = z->rep[0];
            len = len_decode(r, &z->len, ps);
            z->state = z->state < 7 ? 7 : 10;
            unsigned ls = len > 3 ? 3 : len;
            unsigned slot = rc_tree(r, z->slot[ls], 6);
            uint32_t dist;
            if (slot < 4) dist = slot;
            else {
                int nb = (int)(slot >> 1) - 1;
                dist = (2u | (slot & 1u)) << nb;
                if (slot < 14) dist += rc_rtree(r, z->spec + dist - slot, nb);
                else {
                    dist += rc_direct(r, nb - 4) << 4;
                    dist += rc_rtree(r, z->align, 4);
                }
            }
            if (dist == 0xFFFFFFFFu) return "unexpected end marker";
            z->rep[0] = dist;
        }
        len += 2;
        if (z->rep[0] >= pos) return "bad distance";
        if (o->len + len > target) return "match crosses the end of the chunk";
        if (!out_room(o, len)) return "output limit";
        size_t d = (size_t)z->rep[0] + 1;
        for (unsigned k = 0; k < len; k++) o->d[o->len + k] = o->d[o->len + k - d];
        o->len += len;
    }
    return r->bad ? "truncated LZMA data" : NULL;
}

/* the LZMA2 stream of one xz block, in[pos..end); returns a message or NULL */
static const char *lzma2_decode(const uint8_t *in, size_t pos, size_t end, size_t *after, ZOut *o) {
    Lzma z;
    memset(&z, 0, sizeof z);
    size_t dict_start = o->len;
    int have_props = 0, need_dict_reset = 1;
    const char *err = NULL;
    for (;;) {
        if (pos >= end) { err = "truncated LZMA2 data"; break; }
        unsigned c = in[pos++];
        if (c == 0) break;
        if (c == 1 || c == 2) {
            if (end - pos < 2) { err = "truncated LZMA2 data"; break; }
            size_t n = (((size_t)in[pos] << 8) | in[pos + 1]) + 1;
            pos += 2;
            if (c == 1) { dict_start = o->len; need_dict_reset = 0; }
            else if (need_dict_reset) { err = "LZMA2 data does not start with a dictionary reset"; break; }
            if (end - pos < n) { err = "truncated LZMA2 data"; break; }
            if (!out_room(o, n)) { err = "output limit"; break; }
            memcpy(o->d + o->len, in + pos, n);
            o->len += n;
            pos += n;
            continue;
        }
        if (c < 0x80) { err = "bad LZMA2 control byte"; break; }
        if (end - pos < 4) { err = "truncated LZMA2 data"; break; }
        size_t usize = (((size_t)(c & 0x1F) << 16) | ((size_t)in[pos] << 8) | in[pos + 1]) + 1;
        size_t psize = (((size_t)in[pos + 2] << 8) | in[pos + 3]) + 1;
        pos += 4;
        unsigned mode = (c >> 5) & 3;
        if (mode == 3) { dict_start = o->len; need_dict_reset = 0; }
        else if (need_dict_reset) { err = "LZMA2 data does not start with a dictionary reset"; break; }
        if (mode >= 2) {
            if (pos >= end) { err = "truncated LZMA2 data"; break; }
            unsigned pr = in[pos++];
            if (pr >= 9 * 5 * 5) { err = "bad LZMA properties"; break; }
            int lc = (int)(pr % 9), lp = (int)((pr / 9) % 5), pb = (int)(pr / 45);
            if (lc + lp > 4) { err = "unsupported LZMA properties"; break; }
            free(z.lit);
            z.lc = lc; z.lp = lp; z.pb = pb;
            z.lit = malloc(((size_t)0x300 << (lc + lp)) * sizeof(uint16_t));
            if (!z.lit) { err = "out of memory"; break; }
            have_props = 1;
        }
        if (!have_props) { err = "LZMA2 chunk without properties"; break; }
        if (mode >= 1) lzma_reset_state(&z);
        if (end - pos < psize) { err = "truncated LZMA2 data"; break; }
        RC r;
        if (rc_init(&r, in, pos, pos + psize)) { err = "bad LZMA data"; break; }
        err = lzma_chunk(&z, &r, o, o->len + usize, dict_start);
        if (err) break;
        pos += psize;
    }
    free(z.lit);
    *after = pos;
    return err;
}

static int vli(const uint8_t *in, size_t *pos, size_t end, uint64_t *v) {
    *v = 0;
    for (int i = 0; i < 9; i++) {
        if (*pos >= end) return 1;
        uint8_t b = in[(*pos)++];
        *v |= (uint64_t)(b & 0x7F) << (7 * i);
        if (!(b & 0x80)) return 0;
    }
    return 1;
}

static int z_xz_decode(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const uint8_t *in;
    size_t n;
    int bad = 0;
    if (get_bytes(vm, argv[0], &in, &n, "compress.xz_decode")) return 1;
    int64_t max = opt_int(vm, argc, argv, 1, (int64_t)1 << 30, "max", &bad);
    if (bad) return 1;
    make_tabs();
    ZOut o = {NULL, 0, 0, (size_t)max, 0};
    const char *err = NULL;
    size_t pos = 0;
    static const uint8_t magic[6] = {0xFD, '7', 'z', 'X', 'Z', 0};
    while (!err) {
        if (n - pos < 12 || memcmp(in + pos, magic, 6) != 0) { err = pos == 0 ? "not an xz file" : NULL; break; }
        int check = in[pos + 7] & 0x0F;
        if (crc32_update(0, in + pos + 6, 2) != ((uint32_t)in[pos + 8] | (uint32_t)in[pos + 9] << 8 | (uint32_t)in[pos + 10] << 16 | (uint32_t)in[pos + 11] << 24)) { err = "bad stream header"; break; }
        pos += 12;
        for (;;) {
            if (pos >= n) { err = "truncated xz data"; break; }
            if (in[pos] == 0) { /* the index: records, padding, CRC32; then the 12-byte footer */
                size_t p = pos + 1;
                uint64_t cnt;
                if (vli(in, &p, n, &cnt)) { err = "bad index"; break; }
                for (uint64_t i = 0; i < cnt && !err; i++) {
                    uint64_t a, b;
                    if (vli(in, &p, n, &a) || vli(in, &p, n, &b)) err = "bad index";
                }
                if (err) break;
                while (((p - pos) & 3) != 0) p++;
                p += 4;
                if (p + 12 > n) { err = "truncated xz data"; break; }
                pos = p + 12;
                break;
            }
            size_t hsize = ((size_t)in[pos] + 1) * 4;
            if (pos + hsize > n || hsize < 12) { err = "bad block header"; break; }
            const uint8_t *h = in + pos;
            if (crc32_update(0, h, hsize - 4) != ((uint32_t)h[hsize - 4] | (uint32_t)h[hsize - 3] << 8 | (uint32_t)h[hsize - 2] << 16 | (uint32_t)h[hsize - 1] << 24)) { err = "bad block header checksum"; break; }
            unsigned flags = h[1];
            size_t hp = 2, hend = hsize - 4;
            uint64_t v;
            if (flags & 0x40) { if (vli(h, &hp, hend, &v)) { err = "bad block header"; break; } }
            if (flags & 0x80) { if (vli(h, &hp, hend, &v)) { err = "bad block header"; break; } }
            if ((flags & 3) != 0) { err = "unsupported filter chain (only LZMA2)"; break; }
            uint64_t fid, psz;
            if (vli(h, &hp, hend, &fid) || vli(h, &hp, hend, &psz)) { err = "bad block header"; break; }
            if (fid != 0x21) { err = "unsupported filter (only LZMA2)"; break; }
            size_t block_start = pos;
            pos += hsize;
            size_t start = o.len, after = pos;
            err = lzma2_decode(in, pos, n, &after, &o);
            if (err) break;
            pos = after;
            while (((pos - block_start) & 3) != 0) pos++; /* block padding: header + compressed data is a multiple of four bytes */
            size_t csize = check == 0 ? 0 : check == 1 ? 4 : check == 4 ? 8 : check == 10 ? 32 : 0;
            if (check != 0 && check != 1 && check != 4 && check != 10) { err = "unsupported check"; break; }
            if (pos > n || n - pos < csize) { err = "truncated xz data"; break; }
            if (check == 1) {
                uint32_t want = (uint32_t)in[pos] | (uint32_t)in[pos + 1] << 8 | (uint32_t)in[pos + 2] << 16 | (uint32_t)in[pos + 3] << 24;
                if (crc32_update(0, o.d + start, o.len - start) != want) { err = "CRC32 mismatch"; break; }
            } else if (check == 4) {
                uint64_t want = 0;
                for (int k = 7; k >= 0; k--) want = (want << 8) | in[pos + (size_t)k];
                if (crc64_update(0, o.d + start, o.len - start) != want) { err = "CRC64 mismatch"; break; }
            }
            pos += csize;
        }
    }
    if (!err && o.err) err = o.err == 2 ? "output too large" : "out of memory";
    if (!err && o.len == 0 && n < 12) err = "not an xz file";
    if (err) { free(o.d); return vm_set_error(vm, E_VALUE, "compress.xz_decode: %s", err); }
    *ret = typed_u8_from(vm, o.d ? o.d : (const uint8_t *)"", o.len);
    free(o.d);
    return 0;
}

/* the bytes start..end as a string, untouched (file names in archives are UTF-8 as they are) */
static int z_to_text(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const uint8_t *p;
    size_t n;
    int bad = 0;
    if (get_bytes(vm, argv[0], &p, &n, "compress.to_text")) return 1;
    int64_t a = opt_int(vm, argc, argv, 1, 0, "start", &bad);
    int64_t b = opt_int(vm, argc, argv, 2, (int64_t)n, "end", &bad);
    if (bad) return 1;
    if (a < 0 || b < a || (uint64_t)b > n) return vm_set_error(vm, E_INDEX, "compress.to_text: range out of bounds");
    *ret = vstr(vm, (const char *)p + a, (size_t)(b - a));
    return 0;
}

const NativeDesc lib_compress_fns[] = {
    {"crc32", 1, 2, z_crc32}, {"adler32", 1, 2, z_adler32}, {"crc64", 1, 2, z_crc64}, {"inflate", 1, 3, z_inflate}, {"deflate", 1, 2, z_deflate},
    {"xz_decode", 1, 2, z_xz_decode}, {"to_text", 1, 3, z_to_text}, {NULL, 0, 0, NULL}};
