/* Zstandard decompression (RFC 8878), no dictionary support: for TLS certificate compression (RFC 8879). Frames, raw/RLE/compressed blocks,
 * Huffman literals (1 and 4 streams, treeless), FSE sequences (predefined, RLE, compressed, repeat). The content checksum is skipped (TLS has its own). */
#include <stdlib.h>
#include <string.h>
#include "sslcore.h"

typedef struct { uint8_t sym, nb; uint16_t base; } fse_ent;
typedef struct { fse_ent *t; int al; } fse_tab;     /* t has 1 << al entries */
typedef struct { const uint8_t *p; long pos; } rbits;  /* backward bit reader: pos = number of bits still unread */

static int hibit(uint32_t v) { int r = 0; while (v >>= 1) r++; return r; }

static int rb_init(rbits *b, const uint8_t *p, size_t n) {
    if (n == 0 || p[n - 1] == 0) return -1;
    b->p = p;
    b->pos = (long)(n - 1) * 8 + hibit(p[n - 1]);
    return 0;
}
/* the next n (<= 32) bits, the last-written bit being the most significant; bits before the start read as 0 */
static uint32_t rb_peek(const rbits *b, int n) {
    if (n == 0) return 0;
    uint64_t v = 0;
    long start = b->pos - n;
    for (int i = 0; i < n; i++) {
        long q = start + i;
        int bit = q < 0 ? 0 : (b->p[q >> 3] >> (q & 7)) & 1;
        v |= (uint64_t)bit << i;
    }
    return (uint32_t)v;
}
static uint32_t rb_read(rbits *b, int n) { uint32_t v = rb_peek(b, n); b->pos -= n; return v; }

/* forward LSB-first bit reader for the FSE table description */
static int build_fse(fse_tab *tab, const int16_t *norm, int nsym, int al) {
    int size = 1 << al;
    tab->t = malloc(sizeof(fse_ent) * (size_t)size);
    if (!tab->t) return -1;
    tab->al = al;
    uint16_t next[256];
    int high = size - 1;
    for (int s = 0; s < nsym; s++) {
        if (norm[s] == -1) { tab->t[high--].sym = (uint8_t)s; next[s] = 1; }
        else next[s] = (uint16_t)norm[s];
    }
    int step = (size >> 1) + (size >> 3) + 3, mask = size - 1, pos = 0;
    for (int s = 0; s < nsym; s++) {
        for (int i = 0; i < norm[s]; i++) {
            tab->t[pos].sym = (uint8_t)s;
            do pos = (pos + step) & mask; while (pos > high);
        }
    }
    if (pos != 0) { free(tab->t); tab->t = NULL; return -1; }
    for (int u = 0; u < size; u++) {
        uint8_t s = tab->t[u].sym;
        uint32_t ns = next[s]++;
        int nb = al - hibit(ns);
        tab->t[u].nb = (uint8_t)nb;
        tab->t[u].base = (uint16_t)((ns << nb) - (uint32_t)size);
    }
    return 0;
}

/* read an FSE table description; returns bytes used or -1 */
static long read_fse_desc(const uint8_t *p, size_t n, int maxsym, int maxal, int16_t *norm, int *nsym_out, int *al_out) {
    if (n < 1) return -1;
    uint64_t bits = 0; int have = 0; size_t idx = 0; long consumed = 0;
#define NEED_BITS(k) while (have < (k)) { bits |= (uint64_t)(idx < n ? p[idx] : 0) << have; idx++; have += 8; }
#define TAKE(k, out) do { NEED_BITS(k); (out) = (uint32_t)(bits & ((1u << (k)) - 1)); bits >>= (k); have -= (k); consumed += (k); } while (0)
    uint32_t v;
    TAKE(4, v);
    int al = (int)v + 5;
    if (al > maxal) return -1;
    int remaining = (1 << al) + 1, threshold = 1 << al, nb = al + 1, sym = 0, prev0 = 0;
    while (remaining > 1 && sym <= maxsym) {
        if (prev0) {
            for (;;) { TAKE(2, v); for (uint32_t i = 0; i < v && sym <= maxsym; i++) norm[sym++] = 0; if (v != 3) break; if (sym > maxsym) return -1; }
            if (sym > maxsym) break;
        }
        int max = 2 * threshold - 1 - remaining, count;
        NEED_BITS(nb);
        uint32_t low = (uint32_t)(bits & (uint32_t)(threshold - 1));
        if ((int)low < max) { count = (int)low; TAKE(nb - 1, v); }
        else { uint32_t full = (uint32_t)(bits & (uint32_t)(2 * threshold - 1)); count = (int)full; if (count >= threshold) count -= max; TAKE(nb, v); }
        count--;
        remaining -= count < 0 ? -count : count;
        if (sym > maxsym) return -1;
        norm[sym++] = (int16_t)count;
        prev0 = count == 0;
        while (remaining < threshold) { nb--; threshold >>= 1; }
    }
    if (remaining != 1) return -1;
    *nsym_out = sym;
    *al_out = al;
    return (consumed + 7) / 8;
#undef TAKE
#undef NEED_BITS
}

static const int16_t LL_DEF[36] = {4,3,2,2,2,2,2,2,2,2,2,2,2,1,1,1,2,2,2,2,2,2,2,2,2,3,2,1,1,1,1,1,-1,-1,-1,-1};
static const int16_t ML_DEF[53] = {1,4,3,2,2,2,2,2,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,-1,-1,-1,-1,-1,-1,-1};
static const int16_t OF_DEF[29] = {1,1,1,1,1,1,2,2,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,-1,-1,-1,-1,-1};
static const uint32_t LL_BASE[36] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,18,20,22,24,28,32,40,48,64,128,256,512,1024,2048,4096,8192,16384,32768,65536};
static const uint8_t LL_BITS[36] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,3,3,4,6,7,8,9,10,11,12,13,14,15,16};
static const uint32_t ML_BASE[53] = {3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,37,39,41,43,47,51,59,67,83,99,131,259,515,1027,2051,4099,8195,16387,32771,65539};
static const uint8_t ML_BITS[53] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,3,3,4,4,5,7,8,9,10,11,12,13,14,15,16};

typedef struct { uint8_t sym, nb; } huf_ent;
typedef struct { huf_ent *t; int bits; } huf_tab;

/* weights (w[i] for symbols 0..n-1, the last one implied) -> decoding table */
static int build_huf(huf_tab *h, uint8_t *w, int n) {
    uint32_t sum = 0;
    for (int i = 0; i < n; i++) if (w[i]) { if (w[i] > 11) return -1; sum += 1u << (w[i] - 1); }
    if (sum == 0) return -1;
    int top = hibit(sum) + 1;
    uint32_t pw = 1u << top, rest = pw - sum;
    if (rest == 0 || (rest & (rest - 1))) return -1;
    if (n >= 256) return -1;
    w[n] = (uint8_t)(hibit(rest) + 1);
    n++;
    if (top > 11) return -1;
    h->bits = top;
    h->t = malloc(sizeof(huf_ent) * ((size_t)1 << top));
    if (!h->t) return -1;
    uint32_t pos = 0;
    for (int wt = 1; wt <= top; wt++)
        for (int s = 0; s < n; s++)
            if (w[s] == wt) {
                uint32_t cnt = 1u << (wt - 1);
                for (uint32_t k = 0; k < cnt; k++) { h->t[pos + k].sym = (uint8_t)s; h->t[pos + k].nb = (uint8_t)(top + 1 - wt); }
                pos += cnt;
            }
    return pos == pw ? 0 : -1;
}

/* the Huffman tree description at p; returns the bytes used or -1 */
static long read_huf_tree(huf_tab *h, const uint8_t *p, size_t n) {
    uint8_t w[256 + 1] = {0};
    if (n < 1) return -1;
    int hb = p[0], nw;
    long used;
    if (hb >= 128) {
        nw = hb - 127;
        used = 1 + (nw + 1) / 2;
        if ((size_t)used > n) return -1;
        for (int i = 0; i < nw; i++) w[i] = (i & 1) ? (p[1 + i / 2] & 15) : (p[1 + i / 2] >> 4);
    } else {
        used = 1 + hb;
        if ((size_t)used > n || hb == 0) return -1;
        int16_t norm[256]; int nsym, al;
        long d = read_fse_desc(p + 1, (size_t)hb, 255, 6, norm, &nsym, &al);
        if (d < 0 || d > hb) return -1;
        fse_tab ft;
        if (build_fse(&ft, norm, nsym, al)) return -1;
        rbits b;
        if (rb_init(&b, p + 1 + d, (size_t)(hb - d))) { free(ft.t); return -1; }
        uint32_t s1 = rb_read(&b, al), s2 = rb_read(&b, al);
        nw = 0;
        for (;;) {
            if (nw >= 255) { free(ft.t); return -1; }
            fse_ent e = ft.t[s1];
            w[nw++] = e.sym;
            if (b.pos < e.nb) { /* out of bits: the other state's last symbol finishes the table */
                w[nw++] = ft.t[s2].sym; break;
            }
            s1 = e.base + rb_read(&b, e.nb);
            if (nw >= 255) { free(ft.t); return -1; }
            e = ft.t[s2];
            w[nw++] = e.sym;
            if (b.pos < e.nb) { w[nw++] = ft.t[s1].sym; break; }
            s2 = e.base + rb_read(&b, e.nb);
        }
        free(ft.t);
        if (nw > 255) return -1;
    }
    if (build_huf(h, w, nw)) return -1;
    return used;
}

static int huf_stream(const huf_tab *h, const uint8_t *p, size_t n, uint8_t *out, size_t cnt) {
    rbits b;
    if (rb_init(&b, p, n)) return -1;
    for (size_t i = 0; i < cnt; i++) {
        huf_ent e = h->t[rb_peek(&b, h->bits)];
        out[i] = e.sym;
        b.pos -= e.nb;
        if (b.pos < 0) return -1;
    }
    return b.pos == 0 ? 0 : -1;
}

typedef struct { uint8_t *p; size_t n, cap, max; } obuf;
static int ob_reserve(obuf *o, size_t extra) {
    if (o->n + extra > o->max) return -1;
    if (!o->p || o->n + extra > o->cap) {
        size_t nc = o->cap ? o->cap : 4096;
        while (nc < o->n + extra) nc *= 2;
        uint8_t *q = realloc(o->p, nc);
        if (!q) return -1;
        o->p = q; o->cap = nc;
    }
    return 0;
}

typedef struct { huf_tab huf; int have_huf; fse_tab ll, of, ml; int have[3]; uint32_t rep[3]; } zstate;

static void free_fse(fse_tab *t) { free(t->t); t->t = NULL; }

static int set_fse(zstate *z, int which, int mode, const uint8_t **pp, const uint8_t *end, int maxal, const int16_t *def, int ndef, int defal) {
    fse_tab *t = which == 0 ? &z->ll : which == 1 ? &z->of : &z->ml;
    int16_t norm[256];
    if (mode == 0) { free_fse(t); z->have[which] = 1; return build_fse(t, def, ndef, defal); }
    if (mode == 1) {
        if (*pp >= end) return -1;
        int s = **pp; (*pp)++;
        memset(norm, 0, sizeof norm);
        norm[s] = 1;
        free_fse(t);
        /* an RLE table: one symbol, zero bits */
        t->t = malloc(sizeof(fse_ent)); if (!t->t) return -1;
        t->al = 0; t->t[0].sym = (uint8_t)s; t->t[0].nb = 0; t->t[0].base = 0;
        z->have[which] = 1;
        return 0;
    }
    if (mode == 2) {
        int nsym, al;
        long d = read_fse_desc(*pp, (size_t)(end - *pp), which == 1 ? 31 : (which == 0 ? 35 : 52), maxal, norm, &nsym, &al);
        if (d < 0 || d > end - *pp) return -1;      /* never step past the end of the section */
        *pp += d;
        free_fse(t);
        z->have[which] = 1;
        return build_fse(t, norm, nsym, al);
    }
    return z->have[which] ? 0 : -1;   /* repeat */
}

/* the sequences section at p..end applied to the literals */
static int run_sequences(zstate *z, const uint8_t *p, const uint8_t *end, const uint8_t *lit, size_t litn, obuf *o, size_t frame_start) {
    size_t nseq, lp = 0;
    if (p >= end) return -1;
    if (p[0] < 128) { nseq = p[0]; p += 1; }
    else if (p[0] < 255) { if (end - p < 2) return -1; nseq = ((size_t)(p[0] - 128) << 8) + p[1]; p += 2; }
    else { if (end - p < 3) return -1; nseq = (size_t)p[1] + ((size_t)p[2] << 8) + 0x7f00; p += 3; }
    if (nseq == 0) {
        if (ob_reserve(o, litn)) return -1;
        memcpy(o->p + o->n, lit, litn); o->n += litn;
        return 0;
    }
    if (p >= end) return -1;
    int modes = *p++;
    if (set_fse(z, 0, (modes >> 6) & 3, &p, end, 9, LL_DEF, 36, 6)) return -1;
    if (set_fse(z, 1, (modes >> 4) & 3, &p, end, 8, OF_DEF, 29, 5)) return -1;
    if (set_fse(z, 2, (modes >> 2) & 3, &p, end, 9, ML_DEF, 53, 6)) return -1;
    rbits b;
    if (rb_init(&b, p, (size_t)(end - p))) return -1;
    uint32_t sl = rb_read(&b, z->ll.al), so = rb_read(&b, z->of.al), sm = rb_read(&b, z->ml.al);
    for (size_t i = 0; i < nseq; i++) {
        fse_ent eo = z->of.t[so], em = z->ml.t[sm], el = z->ll.t[sl];
        int oc = eo.sym;
        if (oc > 31 || em.sym > 52 || el.sym > 35) return -1;
        uint32_t offv = (1u << oc) + rb_read(&b, oc);
        uint32_t ml = ML_BASE[em.sym] + rb_read(&b, ML_BITS[em.sym]);
        uint32_t ll = LL_BASE[el.sym] + rb_read(&b, LL_BITS[el.sym]);
        if (b.pos < 0) return -1;
        uint32_t offset;
        if (offv > 3) { offset = offv - 3; z->rep[2] = z->rep[1]; z->rep[1] = z->rep[0]; z->rep[0] = offset; }
        else {
            int idx = (int)offv - 1 + (ll == 0);
            if (idx == 0) offset = z->rep[0];
            else if (idx == 1) { offset = z->rep[1]; z->rep[1] = z->rep[0]; z->rep[0] = offset; }
            else if (idx == 2) { offset = z->rep[2]; z->rep[2] = z->rep[1]; z->rep[1] = z->rep[0]; z->rep[0] = offset; }
            else { offset = z->rep[0] - 1; if (offset == 0) return -1; z->rep[2] = z->rep[1]; z->rep[1] = z->rep[0]; z->rep[0] = offset; }
        }
        if (lp + ll > litn) return -1;
        if (ob_reserve(o, (size_t)ll + ml)) return -1;
        memcpy(o->p + o->n, lit + lp, ll); o->n += ll; lp += ll;
        if (offset > o->n - frame_start) return -1;
        for (uint32_t k = 0; k < ml; k++) { o->p[o->n] = o->p[o->n - offset]; o->n++; }
        if (i + 1 < nseq) {
            sl = el.base + rb_read(&b, el.nb);
            sm = em.base + rb_read(&b, em.nb);
            so = eo.base + rb_read(&b, eo.nb);
            if (b.pos < 0) return -1;
        }
    }
    if (b.pos != 0) return -1;
    if (ob_reserve(o, litn - lp)) return -1;
    memcpy(o->p + o->n, lit + lp, litn - lp); o->n += litn - lp;
    return 0;
}

static int block_compressed(zstate *z, const uint8_t *p, size_t n, obuf *o, size_t frame_start) {
    const uint8_t *end = p + n;
    if (n < 1) return -1;
    int lt = p[0] & 3, sf = (p[0] >> 2) & 3;
    size_t regen, comp = 0, hdr;
    uint8_t *own = NULL;
    const uint8_t *lit;
    size_t litn;
    if (lt <= 1) {
        if (sf == 0 || sf == 2) { regen = p[0] >> 3; hdr = 1; }
        else if (sf == 1) { if (n < 2) return -1; regen = (size_t)(p[0] >> 4) | ((size_t)p[1] << 4); hdr = 2; }
        else { if (n < 3) return -1; regen = (size_t)(p[0] >> 4) | ((size_t)p[1] << 4) | ((size_t)p[2] << 12); hdr = 3; }
        if (lt == 0) { if (hdr + regen > n) return -1; lit = p + hdr; litn = regen; p += hdr + regen; }
        else {
            if (hdr + 1 > n) return -1;
            own = malloc(regen ? regen : 1);
            if (!own) return -1;
            memset(own, p[hdr], regen); lit = own; litn = regen; p += hdr + 1;
        }
    } else {
        int streams4 = sf != 0;
        unsigned lbits = sf <= 1 ? 10u : sf == 2 ? 14u : 18u;
        hdr = sf <= 1 ? 3 : sf == 2 ? 4 : 5;
        if (n < hdr) return -1;
        uint64_t v = 0;
        for (size_t i = 0; i < hdr; i++) v |= (uint64_t)p[i] << (8 * i);
        regen = (size_t)((v >> 4) & ((1u << lbits) - 1));
        comp = (size_t)((v >> (4 + lbits)) & ((1u << lbits) - 1));
        if (hdr + comp > n) return -1;
        const uint8_t *cp = p + hdr, *cend = cp + comp;
        if (lt == 2) {
            if (z->have_huf) { free(z->huf.t); z->huf.t = NULL; z->have_huf = 0; }
            long u = read_huf_tree(&z->huf, cp, comp);
            if (u < 0) return -1;
            z->have_huf = 1;
            cp += u;
        } else if (!z->have_huf) return -1;
        own = malloc(regen ? regen : 1);
        if (!own) return -1;
        litn = regen;
        lit = own;
        int bad = 0;
        if (!streams4) {
            bad = huf_stream(&z->huf, cp, (size_t)(cend - cp), own, regen);
        } else if (cend - cp < 6) bad = 1;
        else {
            size_t s1 = (size_t)cp[0] | ((size_t)cp[1] << 8), s2 = (size_t)cp[2] | ((size_t)cp[3] << 8), s3 = (size_t)cp[4] | ((size_t)cp[5] << 8);
            const uint8_t *sp = cp + 6;
            size_t rest = (size_t)(cend - sp);
            size_t seg = (regen + 3) / 4;
            if (s1 + s2 + s3 > rest || seg * 3 > regen) bad = 1;
            else {
                size_t s4 = rest - s1 - s2 - s3;
                bad = huf_stream(&z->huf, sp, s1, own, seg) || huf_stream(&z->huf, sp + s1, s2, own + seg, seg) ||
                      huf_stream(&z->huf, sp + s1 + s2, s3, own + 2 * seg, seg) || huf_stream(&z->huf, sp + s1 + s2 + s3, s4, own + 3 * seg, regen - 3 * seg);
            }
        }
        if (bad) { free(own); return -1; }
        p += hdr + comp;
    }
    int rc = run_sequences(z, p, end, lit, litn, o, frame_start);
    free(own);
    return rc;
}

int ssl_zstd_decompress(const uint8_t *in, size_t n, uint8_t **out, size_t *outn, size_t max) {
    obuf o = {NULL, 0, 0, max};
    zstate z;
    memset(&z, 0, sizeof z);
    size_t i = 0;
    int rc = -1, frames = 0;
    while (i < n) {
        if (n - i < 4) goto fail;
        uint32_t magic = (uint32_t)in[i] | ((uint32_t)in[i + 1] << 8) | ((uint32_t)in[i + 2] << 16) | ((uint32_t)in[i + 3] << 24);
        if ((magic & 0xfffffff0u) == 0x184d2a50u) {          /* skippable frame */
            if (n - i < 8) goto fail;
            size_t sz = (size_t)in[i + 4] | ((size_t)in[i + 5] << 8) | ((size_t)in[i + 6] << 16) | ((size_t)in[i + 7] << 24);
            if (sz > n - i - 8) goto fail;
            i += 8 + sz; continue;
        }
        if (magic != 0xfd2fb528u) goto fail;
        i += 4;
        if (i >= n) goto fail;
        int fhd = in[i++];
        int single = (fhd >> 5) & 1, fcs = fhd >> 6, did = fhd & 3, csum = (fhd >> 2) & 1;
        if (fhd & 8) goto fail;
        if (!single) { if (i >= n) goto fail; i++; }
        int dsz = did == 0 ? 0 : did == 1 ? 1 : did == 2 ? 2 : 4;
        if (n - i < (size_t)dsz) goto fail;
        for (int k = 0; k < dsz; k++) if (in[i + (size_t)k]) goto fail;     /* a dictionary: not supported */
        i += (size_t)dsz;
        int fsz = fcs == 0 ? (single ? 1 : 0) : fcs == 1 ? 2 : fcs == 2 ? 4 : 8;
        if (n - i < (size_t)fsz) goto fail;
        i += (size_t)fsz;
        z.rep[0] = 1; z.rep[1] = 4; z.rep[2] = 8;
        for (int k = 0; k < 3; k++) { free_fse(k == 0 ? &z.ll : k == 1 ? &z.of : &z.ml); z.have[k] = 0; }
        if (z.have_huf) { free(z.huf.t); z.huf.t = NULL; z.have_huf = 0; }
        size_t frame_start = o.n;
        for (;;) {
            if (n - i < 3) goto fail;
            uint32_t bh = (uint32_t)in[i] | ((uint32_t)in[i + 1] << 8) | ((uint32_t)in[i + 2] << 16);
            i += 3;
            int last = bh & 1, type = (bh >> 1) & 3;
            size_t bs = bh >> 3;
            if (bs > 131072) goto fail;
            if (type == 0) {
                if (bs > n - i || ob_reserve(&o, bs)) goto fail;
                memcpy(o.p + o.n, in + i, bs); o.n += bs; i += bs;
            } else if (type == 1) {
                if (i >= n || ob_reserve(&o, bs)) goto fail;
                memset(o.p + o.n, in[i], bs); o.n += bs; i += 1;
            } else if (type == 2) {
                if (bs > n - i) goto fail;
                if (block_compressed(&z, in + i, bs, &o, frame_start)) goto fail;
                i += bs;
            } else goto fail;
            if (last) break;
        }
        if (csum) { if (n - i < 4) goto fail; i += 4; }
        frames++;
    }
    if (!frames) goto fail;
    rc = 0;
    *out = o.p ? o.p : malloc(1);
    *outn = o.n;
    o.p = NULL;
fail:
    free(o.p);
    for (int k = 0; k < 3; k++) free_fse(k == 0 ? &z.ll : k == 1 ? &z.of : &z.ml);
    if (z.have_huf) free(z.huf.t);
    return rc;
}

/* ---- compression: greedy LZ77 (hash chains), raw literals, sequences coded with the predefined FSE tables ---- */
#define ZE_BLK 131072u
#define ZE_HB 14
typedef struct { uint8_t *p; size_t n; uint64_t acc; int na; } wbits;
static void wb_put(wbits *w, uint32_t v, int nb) {
    w->acc |= (uint64_t)(v & (nb >= 32 ? 0xFFFFFFFFu : ((1u << nb) - 1))) << w->na;
    w->na += nb;
    while (w->na >= 8) { w->p[w->n++] = (uint8_t)w->acc; w->acc >>= 8; w->na -= 8; }
}
static int fse_first(const fse_tab *t, int sym) {
    for (int u = 0; u < (1 << t->al); u++) if (t->t[u].sym == sym) return u;
    return -1;
}
/* the state for `sym` from which reading its bits can reach state ns; the bits to emit go to *bits, their count to *nb */
static int fse_prev(const fse_tab *t, int sym, int ns, uint32_t *bits, int *nb) {
    for (int u = 0; u < (1 << t->al); u++) {
        const fse_ent *e = &t->t[u];
        if (e->sym == sym && ns >= e->base && ns < e->base + (1 << e->nb)) { *bits = (uint32_t)(ns - e->base); *nb = e->nb; return u; }
    }
    return -1;
}
static int code_of(const uint32_t *base, int n, uint32_t v) { int c = 0; for (int i = 1; i < n; i++) if (base[i] <= v) c = i; return c; }

/* one block [bs, be) -> out (capacity >= 3*len + 64); returns the length, or 0 when it would not be smaller than the raw block */
static size_t ze_block(const uint8_t *in, size_t bs, size_t be, int32_t *head, int32_t *prev, uint8_t *out) {
    size_t len = be - bs, ns = 0, nl = 0;
    uint32_t *sl = malloc(sizeof(uint32_t) * 3 * (len / 4 + 2));
    uint8_t *lit = malloc(len + 1);
    if (!sl || !lit) { free(sl); free(lit); return 0; }
    uint32_t *sm = sl + (len / 4 + 2), *so = sm + (len / 4 + 2);
    size_t i = bs, l0 = bs;
    while (i + 4 <= be) {
        uint32_t v;
        memcpy(&v, in + i, 4);
        uint32_t h = (v * 2654435761u) >> (32 - ZE_HB);
        size_t best = 0, boff = 0;
        int32_t c = head[h];
        for (int d = 0; c >= 0 && d < 24; d++, c = prev[c]) {
            size_t m = 0, mx = be - i;
            while (m < mx && in[(size_t)c + m] == in[i + m]) m++;
            if (m > best) { best = m; boff = i - (size_t)c; }
        }
        prev[i] = head[h]; head[h] = (int32_t)i;
        if (best >= 4) {
            memcpy(lit + nl, in + l0, i - l0); nl += i - l0;
            sl[ns] = (uint32_t)(i - l0); sm[ns] = (uint32_t)best; so[ns] = (uint32_t)boff + 3; ns++;
            for (size_t j = i + 1; j < i + best && j + 4 <= be; j++) {
                memcpy(&v, in + j, 4);
                h = (v * 2654435761u) >> (32 - ZE_HB);
                prev[j] = head[h]; head[h] = (int32_t)j;
            }
            i += best; l0 = i;
        } else i++;
    }
    memcpy(lit + nl, in + l0, be - l0); nl += be - l0;
    size_t o = 0;
    if (nl < 32) out[o++] = (uint8_t)(nl << 3);
    else if (nl < 4096) { uint32_t hv = ((uint32_t)nl << 4) | 4; out[o++] = (uint8_t)hv; out[o++] = (uint8_t)(hv >> 8); }
    else { uint32_t hv = ((uint32_t)nl << 4) | 12; out[o++] = (uint8_t)hv; out[o++] = (uint8_t)(hv >> 8); out[o++] = (uint8_t)(hv >> 16); }
    memcpy(out + o, lit, nl); o += nl;
    if (ns < 128) out[o++] = (uint8_t)ns;
    else if (ns < 0x7F00) { out[o++] = (uint8_t)((ns >> 8) + 128); out[o++] = (uint8_t)ns; }
    else { out[o++] = 255; out[o++] = (uint8_t)(ns - 0x7F00); out[o++] = (uint8_t)((ns - 0x7F00) >> 8); }
    if (ns) {
        out[o++] = 0;       /* all three tables predefined */
        fse_tab TL = {0}, TO = {0}, TM = {0};
        if (build_fse(&TL, LL_DEF, 36, 6) || build_fse(&TO, OF_DEF, 29, 5) || build_fse(&TM, ML_DEF, 53, 6)) {
            free_fse(&TL); free_fse(&TO); free_fse(&TM); free(sl); free(lit); return 0;
        }
        wbits w = {out + o, 0, 0, 0};
        int stl = 0, sto = 0, stm = 0;
        for (size_t k = ns; k-- > 0;) {
            int lc = code_of(LL_BASE, 36, sl[k]), mc = code_of(ML_BASE, 53, sm[k]), oc = 0;
            while ((so[k] >> (oc + 1)) != 0) oc++;
            if (k == ns - 1) { stl = fse_first(&TL, lc); sto = fse_first(&TO, oc); stm = fse_first(&TM, mc); }
            wb_put(&w, sl[k] - LL_BASE[lc], LL_BITS[lc]);
            wb_put(&w, sm[k] - ML_BASE[mc], ML_BITS[mc]);
            wb_put(&w, so[k] - (1u << oc), oc);
            if (k > 0) {       /* the bits the decoder reads to go from sequence k-1's states to k's */
                int pl = code_of(LL_BASE, 36, sl[k - 1]), pm = code_of(ML_BASE, 53, sm[k - 1]), po = 0;
                while ((so[k - 1] >> (po + 1)) != 0) po++;
                uint32_t b = 0; int nb = 0;
                int u = fse_prev(&TO, po, sto, &b, &nb); wb_put(&w, b, nb); sto = u;
                u = fse_prev(&TM, pm, stm, &b, &nb); wb_put(&w, b, nb); stm = u;
                u = fse_prev(&TL, pl, stl, &b, &nb); wb_put(&w, b, nb); stl = u;
            }
        }
        wb_put(&w, (uint32_t)stm, 6); wb_put(&w, (uint32_t)sto, 5); wb_put(&w, (uint32_t)stl, 6);
        wb_put(&w, 1, 1);
        if (w.na > 0) w.p[w.n++] = (uint8_t)w.acc;
        o += w.n;
        free_fse(&TL); free_fse(&TO); free_fse(&TM);
    }
    free(sl); free(lit);
    return o;
}

int ssl_zstd_compress(const uint8_t *in, size_t n, uint8_t **out, size_t *outn) {
    if (n > (1u << 26)) return -1;
    size_t nblk = n ? (n + ZE_BLK - 1) / ZE_BLK : 1;
    uint8_t *o = malloc(n + 3 * nblk + 16), *tmp = malloc(3 * (n < ZE_BLK ? n : ZE_BLK) + 64);
    int32_t *head = malloc(sizeof(int32_t) << ZE_HB), *prev = malloc(sizeof(int32_t) * (n + 1));
    if (!o || !tmp || !head || !prev) { free(o); free(tmp); free(head); free(prev); return -1; }
    memset(head, 0xFF, sizeof(int32_t) << ZE_HB);
    size_t p = 0;
    o[p++] = 0x28; o[p++] = 0xB5; o[p++] = 0x2F; o[p++] = 0xFD;
    o[p++] = 0xA0;     /* single segment, 4-byte content size */
    for (int k = 0; k < 4; k++) o[p++] = (uint8_t)(n >> (8 * k));
    size_t bs = 0;
    do {
        size_t be = n - bs > ZE_BLK ? bs + ZE_BLK : n, len = be - bs;
        size_t cl = ze_block(in, bs, be, head, prev, tmp);
        int last = be == n;
        if (cl && cl < len) {
            uint32_t h = (uint32_t)last | (2u << 1) | ((uint32_t)cl << 3);
            o[p++] = (uint8_t)h; o[p++] = (uint8_t)(h >> 8); o[p++] = (uint8_t)(h >> 16);
            memcpy(o + p, tmp, cl); p += cl;
        } else {
            uint32_t h = (uint32_t)last | ((uint32_t)len << 3);
            o[p++] = (uint8_t)h; o[p++] = (uint8_t)(h >> 8); o[p++] = (uint8_t)(h >> 16);
            memcpy(o + p, in + bs, len); p += len;
        }
        bs = be;
    } while (bs < n);
    free(tmp); free(head); free(prev);
    *out = o; *outn = p;
    return 0;
}
