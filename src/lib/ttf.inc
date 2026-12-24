/* TrueType and CFF outlines at a pixel size: tables, the bytecode of TrueType fonts, and pictures of glyphs in 256 levels of grey.
 * It gives what FreeType's usual rendering gives (hinting that moves points only up and down), which is what LÖVE shows. No VM here, so that
 * tools/ttf_check.c can hold it against FreeType itself. The including file has <stdint.h> <stdlib.h> <string.h> <math.h>. */

typedef struct { int32_t x, y; } Pt;
typedef struct { uint32_t at, len; } Tab;
typedef struct Font {
    const uint8_t *d;
    size_t n;
    Tab head, hhea, maxp, hmtx, cmap, loca, glyf, kern, cvt, fpgm, prep, cff, os2, vhea, vmtx, hdmx, post;
    int units, nglyphs, nhm, long_loca, flags;
    int asc, desc, gap, maxadv;
    uint32_t cmap_at;
    int cmap_fmt, symbol;
    int max_twilight, max_storage, max_fdefs, max_idefs, max_stack;
    /* CFF */
    uint32_t chars, gsubr, lsubr[256], fdsel;
    int nfd, cid, matrix_bad;
} Font;
typedef struct { const uint8_t *p; uint32_t len; uint8_t on; } Code;
typedef struct { uint32_t at; uint32_t end; uint8_t range, on; } Def;
typedef struct {
    int32_t rp[3], loop, min_dist, cut_in, sw_cut, sw_val;
    int32_t px, py, dx, dy, fx, fy;      /* projection, dual projection and freedom vectors, 2.14 */
    int round, auto_flip, delta_base, delta_shift, instruct, scan, scan_type, gep[3];
} GS;
typedef struct { Pt *org, *cur, *orus; uint8_t *tags; uint16_t *ends; int n, nc; } Zone;
typedef struct Sized {
    const Font *f;
    int ppem, hinted, mode;
    int32_t scale;
    int32_t *cvt, *storage, *gcvt, *gstorage;      /* the last two: a glyph's own copies */
    int ncvt, nstorage;
    Def *fdefs, *idefs;
    int nf, ni;
    GS gs;
    Pt *tw[3];
    uint8_t *twtag;
    /* running */
    int32_t *stack;
    int nstack;
    Code range[3];
    int scan, scan_type;      /* of the glyph that ran last */
    int own_cvt, own_storage;      /* a glyph has written to them; its parts share what it wrote */
} Sized;
static int is_zero(double v) { return fpclassify(v) == FP_ZERO; }
enum { TTF_NORMAL, TTF_LIGHT, TTF_MONO, TTF_NONE };
#define TOUCH_X 8
#define TOUCH_Y 16

static int32_t mul_fix(int32_t a, int32_t b) { int64_t r = (int64_t)a * b; r += 0x8000 + (r >> 63); return (int32_t)(r >> 16); }
static int32_t mul_div(int64_t a, int64_t b, int64_t c) {
    int s = 1;
    if (a < 0) { a = -a; s = -s; }
    if (b < 0) { b = -b; s = -s; }
    if (c < 0) { c = -c; s = -s; }
    const int64_t r = c > 0 ? (a * b + (c >> 1)) / c : 0x7FFFFFFF;
    return (int32_t)(s < 0 ? -r : r);
}
static int32_t mul_div_down(int64_t a, int64_t b, int64_t c) {
    int s = 1;
    if (a < 0) { a = -a; s = -s; }
    if (b < 0) { b = -b; s = -s; }
    if (c < 0) { c = -c; s = -s; }
    const int64_t r = c > 0 ? a * b / c : 0x7FFFFFFF;
    return (int32_t)(s < 0 ? -r : r);
}
static int32_t div_fix(int64_t a, int64_t b) {
    int s = 1;
    if (a < 0) { a = -a; s = -s; }
    if (b < 0) { b = -b; s = -s; }
    const int64_t q = b > 0 ? ((a << 16) + (b >> 1)) / b : 0x7FFFFFFF;
    return (int32_t)(s < 0 ? -q : q);
}
static int32_t mul14(int32_t a, int32_t b) { int64_t r = (int64_t)a * b; r += 0x2000 + (r >> 63); return (int32_t)(r >> 14); }
static int32_t dot14(int32_t ax, int32_t ay, int32_t bx, int32_t by) { int64_t r = (int64_t)ax * bx + (int64_t)ay * by; r += 0x2000 + (r >> 63); return (int32_t)(r >> 14); }
static int32_t add32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
static int32_t sub32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)b); }

/* ---- tables; everything read is checked against the end of the file ---- */
static unsigned ru8(const Font *f, size_t at) { return at < f->n ? f->d[at] : 0; }
static unsigned ru16(const Font *f, size_t at) { return at + 2 <= f->n ? (unsigned)(f->d[at] << 8 | f->d[at + 1]) : 0; }
static int rs16(const Font *f, size_t at) { const unsigned v = ru16(f, at); return v & 0x8000 ? (int)v - 65536 : (int)v; }
static uint32_t ru32(const Font *f, size_t at) { return (uint32_t)ru16(f, at) << 16 | ru16(f, at + 2); }

static int cff_open(Font *f);
/* 0 = fine, else why not */
static const char *font_open(Font *f, const uint8_t *d, size_t n, int index) {
    memset(f, 0, sizeof *f);
    f->d = d; f->n = n;
    if (n < 12) return "not a font";
    size_t base = 0;
    if (ru32(f, 0) == 0x74746366u) { if (index < 0 || (uint32_t)index >= ru32(f, 8)) return "no such face in the collection"; base = ru32(f, 12 + 4 * (size_t)index); }
    const uint32_t tag = ru32(f, base);
    if (tag != 0x00010000u && tag != 0x74727565u && tag != 0x4f54544fu) return "not a TrueType or OpenType font";
    static const char names[17][5] = {"head", "hhea", "maxp", "hmtx", "cmap", "loca", "glyf", "kern", "cvt ", "fpgm", "prep", "CFF ", "OS/2", "vhea", "vmtx", "hdmx", "post"};
    Tab *t[17] = {&f->head, &f->hhea, &f->maxp, &f->hmtx, &f->cmap, &f->loca, &f->glyf, &f->kern, &f->cvt, &f->fpgm, &f->prep, &f->cff, &f->os2, &f->vhea, &f->vmtx, &f->hdmx, &f->post};
    for (unsigned i = 0, k = ru16(f, base + 4); i < k; i++) {
        const size_t at = base + 12 + 16 * (size_t)i;
        if (at + 16 > n) break;
        const uint32_t o = ru32(f, at + 8);
        uint32_t len = ru32(f, at + 12);
        if (o >= n) continue;
        if (len > n - o) len = (uint32_t)(n - o);
        for (int j = 0; j < 17; j++) if (memcmp(d + at, names[j], 4) == 0) { t[j]->at = o; t[j]->len = len; }
    }
    if (f->head.len < 54 || f->hhea.len < 36 || f->maxp.len < 6) return "the font lacks a table";
    f->units = (int)ru16(f, f->head.at + 18);
    f->flags = (int)ru16(f, f->head.at + 16);
    if (f->units < 16 || f->units > 16384) return "damaged font";
    f->long_loca = ru16(f, f->head.at + 50) != 0;
    f->nglyphs = (int)ru16(f, f->maxp.at + 4);
    f->asc = rs16(f, f->hhea.at + 4); f->desc = rs16(f, f->hhea.at + 6); f->gap = rs16(f, f->hhea.at + 8); f->maxadv = (int)ru16(f, f->hhea.at + 10);
    if (f->os2.len >= 78 && (ru16(f, f->os2.at + 62) & 128)) { f->asc = rs16(f, f->os2.at + 68); f->desc = rs16(f, f->os2.at + 70); f->gap = rs16(f, f->os2.at + 72); }      /* USE_TYPO_METRICS */
    else if (!f->asc && !f->desc && f->os2.len >= 78) {
        f->asc = rs16(f, f->os2.at + 68); f->desc = rs16(f, f->os2.at + 70); f->gap = rs16(f, f->os2.at + 72);
        if (!f->asc && !f->desc) { f->asc = rs16(f, f->os2.at + 74); f->desc = -rs16(f, f->os2.at + 76); f->gap = 0; }
    }
    f->nhm = (int)ru16(f, f->hhea.at + 34);
    if (f->maxp.len >= 32) {
        f->max_twilight = (int)ru16(f, f->maxp.at + 16); f->max_storage = (int)ru16(f, f->maxp.at + 18); f->max_fdefs = (int)ru16(f, f->maxp.at + 20);
        f->max_idefs = (int)ru16(f, f->maxp.at + 22); f->max_stack = (int)ru16(f, f->maxp.at + 24);
        if (f->max_fdefs < 64) f->max_fdefs = 64;
    }
    if (f->cff.len) { if (!cff_open(f)) return "damaged CFF table"; }
    else if (!f->loca.len || !f->glyf.len) return "the font has no outlines";
    /* the best Unicode map: one with all of it first, then the 16-bit ones, then symbols */
    int best = 0;
    for (unsigned i = 0, k = ru16(f, f->cmap.at + 2); f->cmap.len && i < k; i++) {
        const size_t e = f->cmap.at + 4 + 8 * (size_t)i;
        const unsigned pf = ru16(f, e), en = ru16(f, e + 2);
        const uint32_t at = f->cmap.at + ru32(f, e + 4);
        const int fmt = (int)ru16(f, at);
        if (fmt != 0 && fmt != 4 && fmt != 6 && fmt != 10 && fmt != 12 && fmt != 13) continue;
        int s = 0;
        if ((pf == 3 && en == 10) || (pf == 0 && (en == 4 || en == 6))) s = 5;
        else if (pf == 3 && en == 1) s = 4;
        else if (pf == 0) s = 3;
        else if (pf == 3 && en == 0) s = 2;
        else if (pf == 1 && en == 0) s = 1;
        if (s >= best && s > 0) { best = s; f->cmap_at = at; f->cmap_fmt = fmt; f->symbol = s == 2; }
    }
    if (!best) f->cmap_fmt = -1;
    return NULL;
}
static int cmap_look(const Font *f, uint32_t c) {
    const size_t a = f->cmap_at;
    switch (f->cmap_fmt) {
        case 0: return c < 256 ? (int)ru8(f, a + 6 + c) : 0;
        case 4: {
            if (c > 0xFFFF) return 0;
            const unsigned n = ru16(f, a + 6) / 2;
            unsigned lo = 0, hi = n;
            while (lo < hi) { const unsigned m = (lo + hi) / 2; if (ru16(f, a + 14 + 2 * (size_t)m) < c) lo = m + 1; else hi = m; }
            if (lo >= n) return 0;
            const size_t s = a + 16 + 2 * (size_t)n;
            const unsigned st = ru16(f, s + 2 * (size_t)lo);
            if (c < st) return 0;
            const unsigned delta = ru16(f, s + 2 * (size_t)n + 2 * (size_t)lo);
            const size_t ra = s + 4 * (size_t)n + 2 * (size_t)lo;
            const unsigned ro = ru16(f, ra);
            if (!ro) return (int)((c + delta) & 0xFFFF);
            if (ro == 0xFFFF) return 0;
            const unsigned g = ru16(f, ra + ro + 2 * (size_t)(c - st));
            return g ? (int)((g + delta) & 0xFFFF) : 0;
        }
        case 6: { const unsigned st = ru16(f, a + 6), k = ru16(f, a + 8); return c >= st && c - st < k ? (int)ru16(f, a + 10 + 2 * (size_t)(c - st)) : 0; }
        case 10: { const uint32_t st = ru32(f, a + 12), k = ru32(f, a + 16); return c >= st && c - st < k ? (int)ru16(f, a + 20 + 2 * (size_t)(c - st)) : 0; }
        case 12: case 13: {
            uint32_t lo = 0, hi = ru32(f, a + 12);
            if (hi > f->n / 12) hi = (uint32_t)(f->n / 12);
            while (lo < hi) {
                const uint32_t m = (lo + hi) / 2;
                const size_t e = a + 16 + 12 * (size_t)m;
                if (c < ru32(f, e)) hi = m;
                else if (c > ru32(f, e + 4)) lo = m + 1;
                else return (int)(ru32(f, e + 8) + (f->cmap_fmt == 12 ? c - ru32(f, e) : 0));
            }
            return 0;
        }
        default: return 0;
    }
}
static int font_index(const Font *f, uint32_t c) {
    int g = cmap_look(f, c);
    if (!g && f->symbol && c < 256) g = cmap_look(f, 0xF000 | c);
    return g > 0 && g < f->nglyphs ? g : 0;
}
static int font_kern(const Font *f, int a, int b) {      /* font units */
    if (!f->kern.len || ru16(f, f->kern.at) != 0) return 0;
    size_t p = f->kern.at + 4;
    int sum = 0;
    for (unsigned t = 0, k = ru16(f, f->kern.at + 2); t < k && t < 32; t++) {
        const unsigned len = ru16(f, p + 2), cov = ru16(f, p + 4);
        const size_t end = p + len;
        if ((cov & 3) == 1 && cov >> 8 == 0) {      /* horizontal, not minimum values */
            unsigned lo = 0, hi = ru16(f, p + 6);
            const uint32_t key = (uint32_t)a << 16 | (uint32_t)b;
            while (lo < hi) {
                const unsigned m = (lo + hi) / 2;
                const size_t e = p + 14 + 6 * (size_t)m;
                const uint32_t v = e + 6 <= f->n ? ru32(f, e) : 0xFFFFFFFFu;
                if (v == key) { const int q = rs16(f, e + 4); sum = cov & 8 ? q : sum + q; break; }
                if (v < key) lo = m + 1; else hi = m;
            }
        }
        p = end;
    }
    return sum;
}
static void metrics_of(const Font *f, int g, int *adv, int *lsb) {
    const int n = f->nhm;
    *adv = *lsb = 0;
    if (n <= 0) return;
    const size_t at = f->hmtx.at, end = at + f->hmtx.len;
    if (g < n) { const size_t e = at + 4 * (size_t)g; if (e + 4 <= end) { *adv = (int)ru16(f, e); *lsb = rs16(f, e + 2); } return; }
    if (at + 4 * (size_t)n <= end) *adv = (int)ru16(f, at + 4 * (size_t)(n - 1));
    const size_t e = at + 4 * (size_t)n + 2 * (size_t)(g - n);
    if (e + 2 <= end) *lsb = rs16(f, e);
}

static void vmetrics_of(const Font *f, int g, int ymax, int *top, int *high) {      /* the origin and the advance of vertical text */
    const int n = f->vhea.len >= 36 ? (int)ru16(f, f->vhea.at + 34) : 0;
    if (n > 0 && f->vmtx.len >= 4) {
        const size_t at = f->vmtx.at, end = at + f->vmtx.len, e = at + 4 * (size_t)(g < n ? g : n - 1), b = g < n ? e + 2 : at + 4 * (size_t)n + 2 * (size_t)(g - n);
        *high = e + 2 <= end ? (int)ru16(f, e) : 0;
        *top = ymax + (b + 2 <= end ? rs16(f, b) : 0);
    } else if (f->os2.len >= 72) { *top = rs16(f, f->os2.at + 68); *high = *top - rs16(f, f->os2.at + 70); }
    else { *top = rs16(f, f->hhea.at + 4); *high = *top - rs16(f, f->hhea.at + 6); }
}

/* ---- the bytecode interpreter ---- */
typedef struct {
    Sized *s;
    GS gs;
    Zone tw, pts, *z[3];
    int32_t *cvt, *storage;
    int32_t dotp;      /* freedom . projection */
    int compat, iupx, iupy, composite, range0, glyph;
    int32_t period, phase, threshold;
    int32_t mscale;      /* 1.0 for a composite glyph: its outline is already scaled */
    long fuel;
} Run;

static int32_t project(const Run *r, int32_t x, int32_t y) { return r->gs.px == 0x4000 ? x : r->gs.py == 0x4000 ? y : dot14(x, y, r->gs.px, r->gs.py); }
static int32_t dualproj(const Run *r, int32_t x, int32_t y) { return r->gs.dx == 0x4000 ? x : r->gs.dy == 0x4000 ? y : dot14(x, y, r->gs.dx, r->gs.dy); }
static void vectors(Run *r) {
    int64_t d = r->gs.fx == 0x4000 ? r->gs.px : r->gs.fy == 0x4000 ? r->gs.py : ((int64_t)r->gs.px * r->gs.fx + (int64_t)r->gs.py * r->gs.fy) >> 14;
    if (d < 0x400 && d > -0x400) d = 0x4000;
    r->dotp = (int32_t)d;
}
static void move(Run *r, Zone *z, int p, int32_t d) {
    if (r->gs.fx) { if (!r->compat) z->cur[p].x = add32(z->cur[p].x, mul_div(d, r->gs.fx, r->dotp)); z->tags[p] |= TOUCH_X; }
    if (r->gs.fy) { if (!(r->compat && r->iupx && r->iupy)) z->cur[p].y = add32(z->cur[p].y, mul_div(d, r->gs.fy, r->dotp)); z->tags[p] |= TOUCH_Y; }
}
static void move2(Run *r, int p, int32_t dx, int32_t dy, int touch) {
    Zone *z = r->z[2];
    if (r->gs.fx) { if (!r->compat) z->cur[p].x = add32(z->cur[p].x, dx); if (touch) z->tags[p] |= TOUCH_X; }
    if (r->gs.fy) { if (!(r->compat && r->iupx && r->iupy)) z->cur[p].y = add32(z->cur[p].y, dy); if (touch) z->tags[p] |= TOUCH_Y; }
}
static int32_t rnd(const Run *r, int32_t d) {
    int64_t v, x = d;
    const int neg = d < 0;
    if (neg) x = -x;
    switch (r->gs.round) {
        case 0: v = ((x) & -64) + 32; break;                                 /* half grid */
        case 1: v = (x + 32) & -64; break;                                   /* grid */
        case 2: v = (x + 16) & -32; break;                                   /* double grid */
        case 3: v = x & -64; break;                                          /* down */
        case 4: v = (x + 63) & -64; break;                                   /* up */
        case 5: return d;                                                    /* off */
        case 6: v = ((x - r->phase + r->threshold) & -(int64_t)r->period) + r->phase; if (v < 0) v = r->phase; break;
        default: v = (x - r->phase + r->threshold) / r->period * r->period + r->phase; if (v < 0) v = r->phase; break;
    }
    return (int32_t)(neg ? -v : v);
}
static void super_round(Run *r, int32_t grid, int32_t sel) {
    int32_t p = grid, ph, th;
    switch (sel & 0xC0) { case 0: p = grid / 2; break; case 0x80: p = grid * 2; break; default: break; }
    switch (sel & 0x30) { case 0: ph = 0; break; case 0x10: ph = p / 4; break; case 0x20: ph = p / 2; break; default: ph = p * 3 / 4; break; }
    th = (sel & 15) == 0 ? p - 1 : ((sel & 15) - 4) * p / 8;
    r->period = p >> 8; r->phase = ph >> 8; r->threshold = th >> 8;
    if (r->period <= 0) r->period = 1;
}
static void unit_vec(int32_t x, int32_t y, int32_t *ox, int32_t *oy) {
    if (!x && !y) return;
    const double l = hypot((double)x, (double)y);
    *ox = (int32_t)(lrint((double)x / l * 65536.0) / 4); *oy = (int32_t)(lrint((double)y / l * 65536.0) / 4);
}
static void iup_shift(Pt *org, Pt *cur, int y, int p1, int p2, int p) {
    const int32_t d = y ? sub32(cur[p].y, org[p].y) : sub32(cur[p].x, org[p].x);
    if (d) for (int i = p1; i <= p2; i++) if (i != p) { if (y) cur[i].y = add32(cur[i].y, d); else cur[i].x = add32(cur[i].x, d); }
}
#define CO(a, i) (y ? (a)[i].y : (a)[i].x)
static void iup_between(const Zone *z, int y, int p1, int p2, int r1, int r2) {
    if (p1 > p2) return;
    int32_t u1 = CO(z->orus, r1), u2 = CO(z->orus, r2);
    if (u1 > u2) { const int32_t t = u1; u1 = u2; u2 = t; const int q = r1; r1 = r2; r2 = q; }
    const int32_t o1 = CO(z->org, r1), o2 = CO(z->org, r2), c1 = CO(z->cur, r1), c2 = CO(z->cur, r2), d1 = sub32(c1, o1), d2 = sub32(c2, o2);
    const int flat = c1 == c2 || u1 == u2;
    const int32_t scale = flat ? 0 : div_fix((int64_t)c2 - c1, (int64_t)u2 - u1);
    for (int i = p1; i <= p2; i++) {
        int32_t v = CO(z->org, i);
        if (v <= o1) v = add32(v, d1); else if (v >= o2) v = add32(v, d2); else v = flat ? c1 : add32(c1, mul_fix(sub32(CO(z->orus, i), u1), scale));
        if (y) z->cur[i].y = v; else z->cur[i].x = v;
    }
}
static void iup(const Zone *z, int y) {
    const uint8_t mask = y ? TOUCH_Y : TOUCH_X;
    int p = 0;
    for (int c = 0; c < z->nc; c++) {
        int end = z->ends[c];
        const int first = p;
        if (end >= z->n) end = z->n - 1;
        while (p <= end && !(z->tags[p] & mask)) p++;
        if (p <= end) {
            const int t0 = p;
            int t = p++;
            while (p <= end) { if (z->tags[p] & mask) { iup_between(z, y, t + 1, p - 1, t, p); t = p; } p++; }
            if (t == t0) iup_shift(z->org, z->cur, y, first, end, t);
            else { iup_between(z, y, t + 1, end, t, t0); if (t0 > 0) iup_between(z, y, first, t0 - 1, t, t0); }
        }
        p = end + 1;
    }
}
#undef CO
static const uint8_t *code_at(const Sized *s, int range, uint32_t *len) { *len = s->range[range].len; return s->range[range].p; }
static int skip_len(const uint8_t *p, uint32_t ip, uint32_t n) {      /* the length of the instruction at ip, 0 when it runs over the end */
    const int op = p[ip];
    uint32_t l = 1;
    if (op == 0x40) { if (ip + 1 >= n) return 0; l = 2u + p[ip + 1]; }
    else if (op == 0x41) { if (ip + 1 >= n) return 0; l = 2u + 2u * p[ip + 1]; }
    else if (op >= 0xB0 && op <= 0xB7) l = 2u + (uint32_t)(op - 0xB0);
    else if (op >= 0xB8 && op <= 0xBF) l = 3u + 2u * (uint32_t)(op - 0xB8);
    return ip + l <= n ? (int)l : 0;
}
static int32_t *cvt_for_write(Run *r) {
    Sized *s = r->s;
    if (r->range0 == 2 && r->cvt != s->gcvt) { memcpy(s->gcvt, r->cvt, (size_t)s->ncvt * sizeof *s->gcvt); r->cvt = s->gcvt; s->own_cvt = 1; }
    return r->cvt;
}
/* range: 0 font program, 1 cvt program, 2 glyph. 0 = done */
static int run(Run *r, int range) {
    Sized *s = r->s;
    struct { int range; uint32_t ip; int left; const Def *def; } calls[32];
    int nc = 0, sp = 0;
    int32_t *st = s->stack;
    uint32_t len, ip = 0;
    const uint8_t *p = code_at(s, range, &len);
    r->range0 = range;
    r->fuel = 1000000;
    r->compat = r->s->mode != TTF_MONO && !(r->gs.instruct & 4);
    r->iupx = r->iupy = 0;
    vectors(r);
#define POP() (st[--sp])
#define NEED(k) do { if (sp < (k)) return 1; } while (0)
#define PUSH(v) do { if (sp >= s->nstack) return 1; st[sp++] = (v); } while (0)
#define OK(zn, i) ((i) >= 0 && (i) < (zn)->n)
#define TW(k) (r->gs.gep[k] == 0)
    while (ip < len) {
        if (--r->fuel < 0) return 1;
        const int op = p[ip];
        const int l = skip_len(p, ip, len);
        if (!l) return 1;
        uint32_t next = ip + (uint32_t)l;
        if (op >= 0xB0) {
            if (op <= 0xB7) { for (int i = 1; i < l; i++) PUSH(p[ip + (uint32_t)i]); }
            else if (op <= 0xBF) { for (int i = 1; i < l; i += 2) PUSH((int16_t)(p[ip + (uint32_t)i] << 8 | p[ip + (uint32_t)i + 1])); }
            else if (op <= 0xDF) {      /* MDRP */
                NEED(1);
                const int q = POP(), r0 = r->gs.rp[0];
                Zone *a = r->z[1], *b = r->z[0];
                if (!OK(a, q) || !OK(b, r0)) goto on;
                int32_t od, d;
                if (TW(0) || TW(1)) od = dualproj(r, sub32(a->org[q].x, b->org[r0].x), sub32(a->org[q].y, b->org[r0].y));
                else od = mul_fix(dualproj(r, sub32(a->orus[q].x, b->orus[r0].x), sub32(a->orus[q].y, b->orus[r0].y)), r->mscale);
                if (abs(sub32(od, r->gs.sw_val)) < r->gs.sw_cut) od = od >= 0 ? r->gs.sw_val : -r->gs.sw_val;
                d = op & 4 ? rnd(r, od) : od;
                if (op & 8) { if (od >= 0) { if (d < r->gs.min_dist) d = r->gs.min_dist; } else if (d > -r->gs.min_dist) d = -r->gs.min_dist; }
                move(r, a, q, sub32(d, project(r, sub32(a->cur[q].x, b->cur[r0].x), sub32(a->cur[q].y, b->cur[r0].y))));
                r->gs.rp[1] = r0; r->gs.rp[2] = q;
                if (op & 16) r->gs.rp[0] = q;
            } else {      /* MIRP */
                NEED(2);
                const int32_t ci = POP();
                const int q = POP(), r0 = r->gs.rp[0];
                Zone *a = r->z[1], *b = r->z[0];
                if (!OK(a, q) || !OK(b, r0) || ci < -1 || ci >= s->ncvt) goto on;
                int32_t cd = ci < 0 ? 0 : r->cvt[ci];
                if (abs(sub32(cd, r->gs.sw_val)) < r->gs.sw_cut) cd = cd >= 0 ? r->gs.sw_val : -r->gs.sw_val;
                if (TW(1)) { a->org[q].x = add32(b->org[r0].x, mul14(cd, r->gs.fx)); a->org[q].y = add32(b->org[r0].y, mul14(cd, r->gs.fy)); a->cur[q] = a->org[q]; }
                const int32_t od = dualproj(r, sub32(a->org[q].x, b->org[r0].x), sub32(a->org[q].y, b->org[r0].y));
                const int32_t cur = project(r, sub32(a->cur[q].x, b->cur[r0].x), sub32(a->cur[q].y, b->cur[r0].y));
                if (r->gs.auto_flip && (od ^ cd) < 0) cd = -cd;
                int32_t d = cd;
                if (op & 4) { if (r->gs.gep[0] == r->gs.gep[1] && abs(sub32(cd, od)) > r->gs.cut_in) cd = od; d = rnd(r, cd); }
                if (op & 8) { if (od >= 0) { if (d < r->gs.min_dist) d = r->gs.min_dist; } else if (d > -r->gs.min_dist) d = -r->gs.min_dist; }
                move(r, a, q, sub32(d, cur));
                r->gs.rp[1] = r0; r->gs.rp[2] = q;
                if (op & 16) r->gs.rp[0] = q;
            }
            goto on;
        }
        switch (op) {
            case 0: case 1: r->gs.px = r->gs.dx = r->gs.fx = op ? 0x4000 : 0; r->gs.py = r->gs.dy = r->gs.fy = op ? 0 : 0x4000; vectors(r); break;
            case 2: case 3: r->gs.px = r->gs.dx = op & 1 ? 0x4000 : 0; r->gs.py = r->gs.dy = op & 1 ? 0 : 0x4000; vectors(r); break;
            case 4: case 5: r->gs.fx = op & 1 ? 0x4000 : 0; r->gs.fy = op & 1 ? 0 : 0x4000; vectors(r); break;
            case 6: case 7: case 8: case 9: {
                NEED(2);
                const int a = POP(), b = POP();      /* a: in zone 2's place, b: in zone 1's */
                if (!OK(r->z[2], a) || !OK(r->z[1], b)) break;
                int32_t x = sub32(r->z[1]->cur[b].x, r->z[2]->cur[a].x), y = sub32(r->z[1]->cur[b].y, r->z[2]->cur[a].y);
                int turn = op & 1;
                if (!x && !y) { x = 0x4000; turn = 0; }
                if (turn) { const int32_t t = y; y = x; x = -t; }
                if (op < 8) { unit_vec(x, y, &r->gs.px, &r->gs.py); r->gs.dx = r->gs.px; r->gs.dy = r->gs.py; } else unit_vec(x, y, &r->gs.fx, &r->gs.fy);
                vectors(r);
                break;
            }
            case 0x0A: case 0x0B: {
                NEED(2);
                const int32_t y = (int16_t)POP(), x = (int16_t)POP();
                if (op == 0x0A) { unit_vec(x, y, &r->gs.px, &r->gs.py); r->gs.dx = r->gs.px; r->gs.dy = r->gs.py; } else unit_vec(x, y, &r->gs.fx, &r->gs.fy);
                vectors(r);
                break;
            }
            case 0x0C: { const int32_t x = r->gs.px, y = r->gs.py; PUSH(x); PUSH(y); break; }
            case 0x0D: { const int32_t x = r->gs.fx, y = r->gs.fy; PUSH(x); PUSH(y); break; }
            case 0x0E: r->gs.fx = r->gs.px; r->gs.fy = r->gs.py; vectors(r); break;
            case 0x0F: {      /* ISECT */
                NEED(5);
                const int b1 = POP(), b0 = POP(), a1 = POP(), a0 = POP(), q = POP();
                if (!OK(r->z[2], q) || !OK(r->z[0], b0) || !OK(r->z[0], b1) || !OK(r->z[1], a0) || !OK(r->z[1], a1)) break;
                const Pt B0 = r->z[0]->cur[b0], B1 = r->z[0]->cur[b1], A0 = r->z[1]->cur[a0], A1 = r->z[1]->cur[a1];
                const int64_t dbx = (int64_t)B1.x - B0.x, dby = (int64_t)B1.y - B0.y, dax = (int64_t)A1.x - A0.x, day = (int64_t)A1.y - A0.y, dx = (int64_t)B0.x - A0.x, dy = (int64_t)B0.y - A0.y;
                const int64_t dis = (int64_t)mul_div(dax, -dby, 64) + mul_div(day, dbx, 64), dot = (int64_t)mul_div(dax, dbx, 64) + mul_div(day, dby, 64);
                Pt o;
                if (19 * llabs(dis) > llabs(dot)) {
                    const int64_t v = (int64_t)mul_div(dx, -dby, 64) + mul_div(dy, dbx, 64);
                    o.x = add32(A0.x, mul_div(v, dax, dis)); o.y = add32(A0.y, mul_div(v, day, dis));
                } else { o.x = (int32_t)(((int64_t)A0.x + A1.x + B0.x + B1.x) / 4); o.y = (int32_t)(((int64_t)A0.y + A1.y + B0.y + B1.y) / 4); }
                r->z[2]->cur[q] = o;
                r->z[2]->tags[q] |= TOUCH_X | TOUCH_Y;
                break;
            }
            case 0x10: case 0x11: case 0x12: NEED(1); r->gs.rp[op - 0x10] = POP(); break;
            case 0x13: case 0x14: case 0x15: case 0x16: {
                NEED(1);
                const int v = POP();
                if (v != 0 && v != 1) return 1;
                for (int k = 0; k < 3; k++) if (op == 0x16 || op - 0x13 == k) { r->gs.gep[k] = v; r->z[k] = v ? &r->pts : &r->tw; }
                break;
            }
            case 0x17: { NEED(1); const int32_t v = POP(); if (v < 0) return 1; r->gs.loop = v > 0xFFFF ? 0xFFFF : v; break; }
            case 0x18: r->gs.round = 1; break;
            case 0x19: r->gs.round = 0; break;
            case 0x1A: NEED(1); r->gs.min_dist = POP(); break;
            case 0x1B: case 0x58: {      /* ELSE; IF */
                int depth = 1;
                if (op == 0x58) { NEED(1); if (POP()) break; }
                for (;;) {
                    if (next >= len) return 1;
                    const int o = p[next], k = skip_len(p, next, len);
                    if (!k) return 1;
                    next += (uint32_t)k;
                    if (o == 0x58) depth++;
                    else if (o == 0x59) { if (--depth == 0) break; }
                    else if (o == 0x1B && depth == 1 && op == 0x58) break;
                }
                break;
            }
            case 0x59: break;
            case 0x1C: case 0x78: case 0x79: {
                int go = 1;
                NEED(op == 0x1C ? 1 : 2);
                if (op != 0x1C) go = (POP() != 0) == (op == 0x78);
                const int32_t d = POP();
                if (go) {
                    const int64_t to = (int64_t)ip + d;
                    if (d == 0 || to < 0 || to > len) return 1;
                    next = (uint32_t)to;
                }
                break;
            }
            case 0x1D: NEED(1); r->gs.cut_in = POP(); break;
            case 0x1E: NEED(1); r->gs.sw_cut = POP(); break;
            case 0x1F: NEED(1); r->gs.sw_val = mul_fix(POP(), s->scale); break;
            case 0x20: { NEED(1); const int32_t v = st[sp - 1]; PUSH(v); break; }
            case 0x21: NEED(1); sp--; break;
            case 0x22: sp = 0; break;
            case 0x23: { NEED(2); const int32_t v = st[sp - 1]; st[sp - 1] = st[sp - 2]; st[sp - 2] = v; break; }
            case 0x24: { const int32_t v = sp; PUSH(v); break; }
            case 0x25: { NEED(1); const int32_t k = POP(); if (k <= 0 || k > sp) { PUSH(0); break; } const int32_t v = st[sp - k]; PUSH(v); break; }
            case 0x26: { NEED(1); const int32_t k = POP(); if (k <= 0 || k > sp) break; const int32_t v = st[sp - k]; memmove(&st[sp - k], &st[sp - k + 1], (size_t)(k - 1) * sizeof *st); st[sp - 1] = v; break; }
            case 0x27: {
                NEED(2);
                const int b = POP(), a = POP();
                if (!OK(r->z[1], a) || !OK(r->z[0], b)) break;
                const int32_t d = project(r, sub32(r->z[0]->cur[b].x, r->z[1]->cur[a].x), sub32(r->z[0]->cur[b].y, r->z[1]->cur[a].y)) / 2;
                move(r, r->z[1], a, d); move(r, r->z[0], b, -d);
                break;
            }
            case 0x29: { NEED(1); const int a = POP(); if (OK(r->z[0], a)) { if (r->gs.fx) r->z[0]->tags[a] &= (uint8_t)~TOUCH_X; if (r->gs.fy) r->z[0]->tags[a] &= (uint8_t)~TOUCH_Y; } break; }
            case 0x2A: case 0x2B: {
                NEED(op == 0x2A ? 2 : 1);
                const int32_t k = POP(), many = op == 0x2A ? POP() : 1;
                const Def *d = NULL;
                for (int i = 0; i < s->nf; i++) if (s->fdefs[i].at && (int32_t)s->fdefs[i].on == 1 && i == k) d = &s->fdefs[i];
                if (!d) return 1;
                if (many <= 0) break;
                if (nc >= 32) return 1;
                calls[nc].range = range; calls[nc].ip = next; calls[nc].left = many; calls[nc].def = d; nc++;
                range = d->range; p = code_at(s, range, &len); next = d->at;
                break;
            }
            case 0x2C: case 0x89: {      /* FDEF, IDEF */
                NEED(1);
                const int32_t k = POP();
                Def *d = NULL;
                if (range == 2 || r->range0 == 2) return 1;
                if (op == 0x2C) { if (k < 0 || k >= s->f->max_fdefs) return 1; d = &s->fdefs[k]; if (k >= s->nf) s->nf = k + 1; }
                else { if (k < 0 || k > 255) return 1; d = &s->idefs[k]; }
                d->at = next; d->range = (uint8_t)range; d->on = 1;
                for (;;) {
                    if (next >= len) return 1;
                    const int o = p[next], n = skip_len(p, next, len);
                    if (!n || o == 0x89 || o == 0x2C) return 1;
                    next += (uint32_t)n;
                    if (o == 0x2D) break;
                }
                d->end = next;
                break;
            }
            case 0x2D:
                if (nc == 0) return 1;
                if (--calls[nc - 1].left > 0) next = calls[nc - 1].def->at;
                else { nc--; range = calls[nc].range; p = code_at(s, range, &len); next = calls[nc].ip; }
                break;
            case 0x2E: case 0x2F: {      /* MDAP */
                NEED(1);
                const int q = POP();
                Zone *z = r->z[0];
                if (!OK(z, q)) break;
                int32_t d = 0;
                if (op & 1) { const int32_t c = project(r, z->cur[q].x, z->cur[q].y); d = sub32(rnd(r, c), c); }
                move(r, z, q, d);
                r->gs.rp[0] = r->gs.rp[1] = q;
                break;
            }
            case 0x30: case 0x31:
                if (r->compat) { if (r->iupx && r->iupy) break; if (op & 1) r->iupx = 1; else r->iupy = 1; }
                if (r->pts.nc) iup(&r->pts, !(op & 1));
                break;
            case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37: {      /* SHP SHC SHZ */
                Zone *z = op & 1 ? r->z[0] : r->z[1];
                const int ref = op & 1 ? r->gs.rp[1] : r->gs.rp[2];
                int32_t dx = 0, dy = 0;
                const int fine = OK(z, ref);
                if (fine) {
                    const int32_t d = project(r, sub32(z->cur[ref].x, z->org[ref].x), sub32(z->cur[ref].y, z->org[ref].y));
                    dx = mul_div(d, r->gs.fx, r->dotp); dy = mul_div(d, r->gs.fy, r->dotp);
                }
                if (op < 0x34) {
                    while (r->gs.loop > 0) { NEED(1); const int q = POP(); if (fine && OK(r->z[2], q)) move2(r, q, dx, dy, 1); r->gs.loop--; }
                    r->gs.loop = 1;
                    break;
                }
                NEED(1);
                const int k = POP();
                if (!fine) break;
                int from = 0, to;
                if (op < 0x36) {
                    if (k < 0 || k >= (TW(2) ? 1 : r->z[2]->nc)) break;
                    if (k) from = r->z[2]->ends[k - 1] + 1;
                    to = TW(2) ? r->z[2]->n : r->z[2]->ends[k] + 1;
                } else { if (k < 0 || k >= 2) break; to = TW(2) ? r->z[2]->n : r->z[2]->nc > 0 ? r->z[2]->ends[r->z[2]->nc - 1] + 1 : 0; }
                for (int i = from; i < to && i < r->z[2]->n; i++) if (!(z->cur == r->z[2]->cur && ref == i)) move2(r, i, dx, dy, op < 0x36);
                break;
            }
            case 0x38: {      /* SHPIX */
                NEED(1);
                const int32_t a = POP(), dx = mul14(a, r->gs.fx), dy = mul14(a, r->gs.fy);
                const int tw = TW(0) || TW(1) || TW(2);
                while (r->gs.loop > 0) {
                    NEED(1);
                    const int q = POP();
                    if (OK(r->z[2], q)) {
                        if (!r->compat) move2(r, q, dx, dy, 1);
                        else if (tw || (!(r->iupx && r->iupy) && ((r->composite && r->gs.fy) || (r->z[2]->tags[q] & TOUCH_Y)))) move2(r, q, 0, dy, 1);
                    }
                    r->gs.loop--;
                }
                r->gs.loop = 1;
                break;
            }
            case 0x39: {      /* IP */
                const int tw = TW(0) || TW(1) || TW(2), r1 = r->gs.rp[1], r2 = r->gs.rp[2];
                if (!OK(r->z[0], r1)) { sp -= r->gs.loop; if (sp < 0) return 1; r->gs.loop = 1; break; }
                const Pt base = tw ? r->z[0]->org[r1] : r->z[0]->orus[r1], cb = r->z[0]->cur[r1];
                int32_t oldr = 0, curr = 0;
                if (OK(r->z[1], r2)) {
                    const Pt e = tw ? r->z[1]->org[r2] : r->z[1]->orus[r2], c = r->z[1]->cur[r2];
                    oldr = dualproj(r, sub32(e.x, base.x), sub32(e.y, base.y));
                    curr = project(r, sub32(c.x, cb.x), sub32(c.y, cb.y));
                }
                while (r->gs.loop > 0) {
                    NEED(1);
                    const int q = POP();
                    r->gs.loop--;
                    if (!OK(r->z[2], q)) continue;
                    const Pt e = tw ? r->z[2]->org[q] : r->z[2]->orus[q], c = r->z[2]->cur[q];
                    const int32_t od = dualproj(r, sub32(e.x, base.x), sub32(e.y, base.y)), cd = project(r, sub32(c.x, cb.x), sub32(c.y, cb.y));
                    int32_t nd = 0;
                    if (od) nd = oldr ? mul_div(od, curr, oldr) : tw ? od : mul_fix(od, r->mscale);
                    move(r, r->z[2], q, sub32(nd, cd));
                }
                r->gs.loop = 1;
                break;
            }
            case 0x3A: case 0x3B: {      /* MSIRP */
                NEED(2);
                const int32_t d = POP();
                const int q = POP(), r0 = r->gs.rp[0];
                Zone *a = r->z[1], *b = r->z[0];
                if (!OK(a, q) || !OK(b, r0)) break;
                if (TW(1)) {
                    a->org[q] = b->org[r0];
                    if (r->gs.fx) a->org[q].x = add32(a->org[q].x, mul_div(d, r->gs.fx, r->dotp));
                    if (r->gs.fy) a->org[q].y = add32(a->org[q].y, mul_div(d, r->gs.fy, r->dotp));
                    a->cur[q] = a->org[q];
                }
                move(r, a, q, sub32(d, project(r, sub32(a->cur[q].x, b->cur[r0].x), sub32(a->cur[q].y, b->cur[r0].y))));
                r->gs.rp[1] = r0; r->gs.rp[2] = q;
                if (op & 1) r->gs.rp[0] = q;
                break;
            }
            case 0x3C: {      /* ALIGNRP */
                const int r0 = r->gs.rp[0], fine = OK(r->z[0], r0);
                while (r->gs.loop > 0) {
                    NEED(1);
                    const int q = POP();
                    if (fine && OK(r->z[1], q)) move(r, r->z[1], q, -project(r, sub32(r->z[1]->cur[q].x, r->z[0]->cur[r0].x), sub32(r->z[1]->cur[q].y, r->z[0]->cur[r0].y)));
                    r->gs.loop--;
                }
                r->gs.loop = 1;
                break;
            }
            case 0x3D: r->gs.round = 2; break;
            case 0x3E: case 0x3F: {      /* MIAP */
                NEED(2);
                const int32_t ci = POP();
                const int q = POP();
                Zone *z = r->z[0];
                if (!OK(z, q) || ci < 0 || ci >= s->ncvt) break;
                int32_t d = r->cvt[ci];
                if (TW(0)) { z->org[q].x = mul14(d, r->gs.fx); z->org[q].y = mul14(d, r->gs.fy); z->cur[q] = z->org[q]; }
                const int32_t o = project(r, z->cur[q].x, z->cur[q].y);
                if (op & 1) { if (abs(sub32(d, o)) > r->gs.cut_in) d = o; d = rnd(r, d); }
                move(r, z, q, sub32(d, o));
                r->gs.rp[0] = r->gs.rp[1] = q;
                break;
            }
            case 0x40: for (int i = 2; i < l; i++) PUSH(p[ip + (uint32_t)i]); break;
            case 0x41: for (int i = 2; i < l; i += 2) PUSH((int16_t)(p[ip + (uint32_t)i] << 8 | p[ip + (uint32_t)i + 1])); break;
            case 0x42: {
                NEED(2);
                const int32_t v = POP(), k = POP();
                if (k < 0 || k >= s->nstorage) break;
                if (r->range0 == 2 && r->storage != s->gstorage) { memcpy(s->gstorage, r->storage, (size_t)s->nstorage * sizeof *s->gstorage); r->storage = s->gstorage; s->own_storage = 1; }
                r->storage[k] = v;
                break;
            }
            case 0x43: NEED(1); st[sp - 1] = st[sp - 1] >= 0 && st[sp - 1] < s->nstorage ? r->storage[st[sp - 1]] : 0; break;
            case 0x44: case 0x70: { NEED(2); const int32_t v = POP(), k = POP(); if (k >= 0 && k < s->ncvt) cvt_for_write(r)[k] = op == 0x44 ? v : mul_fix(v, s->scale); break; }
            case 0x45: NEED(1); st[sp - 1] = st[sp - 1] >= 0 && st[sp - 1] < s->ncvt ? r->cvt[st[sp - 1]] : 0; break;
            case 0x46: case 0x47: {
                NEED(1);
                const int q = st[sp - 1];
                const Zone *z = r->z[2];
                st[sp - 1] = !OK(z, q) ? 0 : op & 1 ? dualproj(r, z->org[q].x, z->org[q].y) : project(r, z->cur[q].x, z->cur[q].y);
                break;
            }
            case 0x48: {
                NEED(2);
                const int32_t v = POP();
                const int q = POP();
                Zone *z = r->z[2];
                if (!OK(z, q)) break;
                move(r, z, q, sub32(v, project(r, z->cur[q].x, z->cur[q].y)));
                if (TW(2)) z->org[q] = z->cur[q];
                break;
            }
            case 0x49: case 0x4A: {      /* MD */
                NEED(2);
                const int k = POP(), q = POP();
                const Zone *a = r->z[0], *b = r->z[1];
                int32_t d = 0;
                if (OK(a, q) && OK(b, k)) {
                    if (op & 1) d = project(r, sub32(a->cur[q].x, b->cur[k].x), sub32(a->cur[q].y, b->cur[k].y));
                    else if (TW(0) || TW(1)) d = dualproj(r, sub32(a->org[q].x, b->org[k].x), sub32(a->org[q].y, b->org[k].y));
                    else d = mul_fix(dualproj(r, sub32(a->orus[q].x, b->orus[k].x), sub32(a->orus[q].y, b->orus[k].y)), r->mscale);
                }
                PUSH(d);
                break;
            }
            case 0x4B: PUSH(s->ppem); break;
            case 0x4C: PUSH(s->ppem * 64); break;
            case 0x4D: r->gs.auto_flip = 1; break;
            case 0x4E: r->gs.auto_flip = 0; break;
            case 0x4F: return 1;
#define BIN(e) { NEED(2); const int32_t b = POP(), a = POP(); PUSH(e); break; }
            case 0x50: BIN(a < b) case 0x51: BIN(a <= b) case 0x52: BIN(a > b) case 0x53: BIN(a >= b) case 0x54: BIN(a == b) case 0x55: BIN(a != b)
            case 0x5A: BIN(a && b) case 0x5B: BIN(a || b) case 0x60: BIN(add32(a, b)) case 0x61: BIN(sub32(a, b)) case 0x63: BIN(mul_div(a, b, 64))
            case 0x8B: BIN(a > b ? a : b) case 0x8C: BIN(a < b ? a : b)
            case 0x62: { NEED(2); const int32_t b = POP(), a = POP(); if (!b) return 1; PUSH(mul_div_down(a, 64, b)); break; }
            case 0x56: case 0x57: NEED(1); st[sp - 1] = ((rnd(r, st[sp - 1]) & 127) == 64) == (op == 0x56); break;
            case 0x5C: NEED(1); st[sp - 1] = !st[sp - 1]; break;
            case 0x5D: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: {      /* DELTAP, DELTAC */
                NEED(1);
                const int32_t many = POP();
                const int onp = op == 0x5D || op == 0x71 || op == 0x72;
                for (int32_t i = 0; i < many; i++) {
                    if (sp < 2) { sp = 0; break; }
                    const int32_t a = POP(), b = POP();
                    if (onp ? !OK(r->z[0], a) : (a < 0 || a >= s->ncvt)) continue;
                    int32_t c = (b & 0xF0) >> 4;
                    if (op == 0x71 || op == 0x74) c += 16; else if (op == 0x72 || op == 0x75) c += 32;
                    if (c + r->gs.delta_base != s->ppem) continue;
                    int32_t v = (b & 15) - 8;
                    if (v >= 0) v++;
                    v *= 1 << (6 - r->gs.delta_shift);
                    if (!onp) { int32_t *w = cvt_for_write(r); w[a] = add32(w[a], v); }
                    else if (!r->compat || (!(r->iupx && r->iupy) && ((r->composite && r->gs.fy) || (r->z[0]->tags[a] & TOUCH_Y)))) move(r, r->z[0], a, v);
                }
                break;
            }
            case 0x5E: NEED(1); r->gs.delta_base = (uint16_t)POP(); break;
            case 0x5F: { NEED(1); const int32_t v = POP(); if (v < 0 || v > 6) return 1; r->gs.delta_shift = v; break; }
            case 0x64: NEED(1); if (st[sp - 1] < 0) st[sp - 1] = sub32(0, st[sp - 1]); break;
            case 0x65: NEED(1); st[sp - 1] = sub32(0, st[sp - 1]); break;
            case 0x66: NEED(1); st[sp - 1] &= -64; break;
            case 0x67: NEED(1); st[sp - 1] = add32(st[sp - 1], 63) & -64; break;
            case 0x68: case 0x69: case 0x6A: case 0x6B: NEED(1); st[sp - 1] = rnd(r, st[sp - 1]); break;
            case 0x6C: case 0x6D: case 0x6E: case 0x6F: NEED(1); break;
            case 0x76: NEED(1); r->gs.round = 6; super_round(r, 0x4000, POP()); break;
            case 0x77: NEED(1); r->gs.round = 7; super_round(r, 0x2D41, POP()); break;
            case 0x7A: r->gs.round = 5; break;
            case 0x7C: r->gs.round = 4; break;
            case 0x7D: r->gs.round = 3; break;
            case 0x7E: case 0x7F: NEED(1); sp--; break;
            case 0x80: {      /* FLIPPT */
                const int off = r->compat && r->iupx && r->iupy;
                while (r->gs.loop > 0) { NEED(1); const int q = POP(); if (!off && OK(&r->pts, q)) r->pts.tags[q] ^= 1; r->gs.loop--; }
                r->gs.loop = 1;
                break;
            }
            case 0x81: case 0x82: {
                NEED(2);
                const int hi = POP(), lo = POP();
                if ((r->compat && r->iupx && r->iupy) || !OK(&r->pts, hi) || !OK(&r->pts, lo)) break;
                for (int i = lo; i <= hi; i++) { if (op == 0x81) r->pts.tags[i] |= 1; else r->pts.tags[i] &= (uint8_t)~1; }
                break;
            }
            case 0x85: {      /* SCANCTRL */
                NEED(1);
                const int v = POP(), a = v & 255;
                if (a == 255) r->gs.scan = 1;
                else if (a == 0) r->gs.scan = 0;
                else { if ((v & 0x100) && s->ppem <= a) r->gs.scan = 1; if ((v & 0x800) && s->ppem > a) r->gs.scan = 0; }
                break;
            }
            case 0x8D: NEED(1); sp--; if (st[sp] >= 0) r->gs.scan_type = st[sp] & 0xFFFF; break;
            case 0x86: case 0x87: {      /* SDPVTL */
                NEED(2);
                const int a = POP(), b = POP();
                if (!OK(r->z[2], a) || !OK(r->z[1], b)) break;
                int turn = op & 1;
                int32_t x = sub32(r->z[1]->org[b].x, r->z[2]->org[a].x), y = sub32(r->z[1]->org[b].y, r->z[2]->org[a].y);
                if (!x && !y) { x = 0x4000; turn = 0; }
                if (turn) { const int32_t t = y; y = x; x = -t; }
                unit_vec(x, y, &r->gs.dx, &r->gs.dy);
                x = sub32(r->z[1]->cur[b].x, r->z[2]->cur[a].x); y = sub32(r->z[1]->cur[b].y, r->z[2]->cur[a].y);
                if (!x && !y) { x = 0x4000; turn = 0; }
                if (turn) { const int32_t t = y; y = x; x = -t; }
                unit_vec(x, y, &r->gs.px, &r->gs.py);
                vectors(r);
                break;
            }
            case 0x88: {      /* GETINFO */
                NEED(1);
                const int32_t q = st[sp - 1];
                st[sp - 1] = s->mode == TTF_MONO ? (q & 1 ? 40 : 0) : (q & 1 ? 40 : 0) | (q & 64 ? 1 << 13 : 0) | (q & 1024 ? 1 << 17 : 0) | (q & 2048 ? 1 << 18 : 0) | (q & 4096 ? 1 << 19 : 0);
                break;
            }
            case 0x8A: { NEED(3); const int32_t a = st[sp - 1], b = st[sp - 2], c = st[sp - 3]; st[sp - 1] = c; st[sp - 2] = a; st[sp - 3] = b; break; }
            case 0x8E: {      /* INSTCTRL */
                NEED(2);
                const int32_t k = POP(), v = POP();
                if (k < 1 || k > 3) break;
                const int bit = 1 << (k - 1);
                if (v != 0 && v != bit) { if (!(k == 3 && v == 4)) break; }
                if (r->range0 == 1) r->gs.instruct = (r->gs.instruct & ~bit) | v;
                else if (r->range0 == 2 && k == 3) r->compat = v != 4;
                break;
            }
            default: {
                const Def *d = &s->idefs[op];
                if (!d->on) return 1;
                if (nc >= 32) return 1;
                calls[nc].range = range; calls[nc].ip = next; calls[nc].left = 1; calls[nc].def = d; nc++;
                range = d->range; p = code_at(s, range, &len); next = d->at;
                break;
            }
        }
on:
        ip = next;
        if (ip == len && nc > 0) return 1;
    }
    return 0;
#undef POP
#undef NEED
#undef PUSH
#undef OK
#undef TW
#undef BIN
}
static const GS gs0 = {{0, 0, 0}, 1, 64, 68, 0, 0, 0x4000, 0, 0x4000, 0, 0x4000, 0, 1, 1, 9, 3, 0, 0, 0, {1, 1, 1}};
static void run_start(Run *r, Sized *s) {
    memset(r, 0, sizeof *r);
    r->s = s; r->gs = s->gs; r->cvt = s->own_cvt ? s->gcvt : s->cvt; r->storage = s->own_storage ? s->gstorage : s->storage; r->mscale = s->scale;
    r->tw.org = s->tw[0]; r->tw.cur = s->tw[1]; r->tw.orus = s->tw[2]; r->tw.tags = s->twtag; r->tw.n = s->f->max_twilight + 4;
    r->z[0] = r->z[1] = r->z[2] = &r->pts;
    r->period = 64;
}
static void sized_free(Sized *s) {
    free(s->cvt); free(s->gcvt); free(s->storage); free(s->gstorage); free(s->fdefs); free(s->idefs); free(s->stack); free(s->twtag);
    for (int i = 0; i < 3; i++) free(s->tw[i]);
    memset(s, 0, sizeof *s);
}
/* 0 = done, 1 = no memory */
static int sized_open(Sized *s, const Font *f, int ppem, int mode) {
    memset(s, 0, sizeof *s);
    s->f = f; s->ppem = ppem; s->mode = mode;
    s->scale = div_fix((int64_t)ppem * 64, f->units);
    s->gs = gs0;
    if (mode == TTF_NONE || f->cff.len || (!f->fpgm.len && !f->prep.len && !f->cvt.len && f->maxp.len < 32)) return 0;
    const size_t tw = (size_t)f->max_twilight + 4;
    s->ncvt = (int)(f->cvt.len / 2); s->nstorage = f->max_storage; s->nstack = f->max_stack + 32;
    s->cvt = calloc((size_t)s->ncvt + 1, sizeof *s->cvt); s->gcvt = calloc((size_t)s->ncvt + 1, sizeof *s->cvt);
    s->storage = calloc((size_t)s->nstorage + 1, sizeof *s->cvt); s->gstorage = calloc((size_t)s->nstorage + 1, sizeof *s->cvt);
    s->fdefs = calloc((size_t)f->max_fdefs + 1, sizeof *s->fdefs); s->idefs = calloc(256, sizeof *s->idefs);
    s->stack = calloc((size_t)s->nstack, sizeof *s->stack); s->twtag = calloc(tw, 1);
    for (int i = 0; i < 3; i++) s->tw[i] = calloc(tw, sizeof(Pt));
    if (!s->cvt || !s->gcvt || !s->storage || !s->gstorage || !s->fdefs || !s->idefs || !s->stack || !s->twtag || !s->tw[0] || !s->tw[1] || !s->tw[2]) { sized_free(s); return 1; }
    s->range[0] = (Code){f->d + f->fpgm.at, f->fpgm.len, 1}; s->range[1] = (Code){f->d + f->prep.at, f->prep.len, 1};
    Run r;
    run_start(&r, s);
    int bad = f->fpgm.len ? run(&r, 0) : 0;
    for (int i = 0; i < s->ncvt; i++) s->cvt[i] = mul_fix(rs16(f, f->cvt.at + 2 * (size_t)i) * 64, s->scale >> 6);
    if (!bad && f->prep.len) {
        run_start(&r, s);
        bad = run(&r, 1);
        GS g = r.gs;      /* what the cvt program leaves for the glyphs, but for these */
        g.px = g.dx = g.fx = 0x4000; g.py = g.dy = g.fy = 0;
        g.rp[0] = g.rp[1] = g.rp[2] = 0; g.gep[0] = g.gep[1] = g.gep[2] = 1; g.loop = 1;
        s->gs = g;
    }
    s->hinted = !bad;
    return 0;
}

/* ---- outlines ---- */
typedef struct { Pt *p, *orus, *org; uint8_t *tags; uint16_t *ends; int n, nc, cap, ccap, bad, overlap; } Outline;      /* tags: 1 on the curve; 2: control point of a cubic */
static int grow(Outline *o, int n, int nc) {
    if (o->n + n + 8 > o->cap) {
        const int c = (o->n + n + 8) * 2;
        if (c > 400000) { o->bad = 1; return 1; }
        Pt *a = realloc(o->p, (size_t)c * sizeof *a); if (a) o->p = a;
        Pt *b = realloc(o->orus, (size_t)c * sizeof *b); if (b) o->orus = b;
        Pt *d = realloc(o->org, (size_t)c * sizeof *d); if (d) o->org = d;
        uint8_t *t = realloc(o->tags, (size_t)c); if (t) o->tags = t;
        if (!a || !b || !d || !t) { o->bad = 2; return 1; }
        o->cap = c;
    }
    if (o->nc + nc + 2 > o->ccap) {
        const int c = (o->nc + nc + 2) * 2;
        uint16_t *e = realloc(o->ends, (size_t)c * sizeof *e);
        if (!e) { o->bad = 2; return 1; }
        o->ends = e; o->ccap = c;
    }
    return 0;
}
static void outline_free(Outline *o) { free(o->p); free(o->orus); free(o->org); free(o->tags); free(o->ends); memset(o, 0, sizeof *o); }
typedef struct { Pt pp[4]; int adv, compat; } Phantom;
/* the four phantom points follow the outline's own at `n` */
static void hint(Sized *s, Outline *o, int start, int cstart, Phantom *ph, const uint8_t *code, uint32_t ncode, int composite) {
    const int n = o->n - start;
    Pt *cur = o->p + start;
    for (int i = 0; i < 4; i++) { cur[n + i] = ph->pp[i]; o->tags[o->n + i] = 0; }
    if (ncode) memcpy(o->org + start, cur, ((size_t)n + 4) * sizeof(Pt));
    cur[n].x = (cur[n].x + 32) & -64; cur[n + 1].x = (cur[n + 1].x + 32) & -64; cur[n + 2].y = (cur[n + 2].y + 32) & -64; cur[n + 3].y = (cur[n + 3].y + 32) & -64;
    { const GS *g = s->gs.instruct & 2 ? &gs0 : &s->gs; s->scan = g->scan; s->scan_type = g->scan_type; }
    if (!ncode || (s->gs.instruct & 1)) return;
    s->range[2] = (Code){code, ncode, 1};
    Run r;
    run_start(&r, s);
    if (s->gs.instruct & 2) { const int k = r.gs.instruct; r.gs = gs0; r.gs.instruct = k; }
    if (composite) { r.mscale = 0x10000; memcpy(o->orus + start, cur, ((size_t)n + 4) * sizeof(Pt)); }
    r.composite = composite;
    uint16_t ends[1];
    r.pts = (Zone){o->org + start, cur, o->orus + start, o->tags + start, o->ends + cstart, n + 4, o->nc - cstart};
    (void)ends;
    if (start) for (int i = cstart; i < o->nc; i++) o->ends[i] = (uint16_t)(o->ends[i] - start);
    (void)run(&r, 2);
    s->scan = r.gs.scan; s->scan_type = r.gs.scan_type;
    o->tags[start] = (uint8_t)(o->tags[start] | r.gs.scan_type << 5 | 4);
    if (start) for (int i = cstart; i < o->nc; i++) o->ends[i] = (uint16_t)(o->ends[i] + start);
    ph->compat = r.compat;
    if (!r.compat) for (int i = 0; i < 4; i++) ph->pp[i] = cur[n + i];
}
static void load_tt(Sized *s, Outline *o, int g, Phantom *ph, int depth, int *budget) {
    const Font *f = s->f;
    int adv = 0, lsb = 0;
    if (g < 0 || g >= f->nglyphs || depth > 8 || --*budget < 0) { o->bad = 1; return; }
    metrics_of(f, g, &adv, &lsb);
    size_t a, b;
    if (f->long_loca) { a = ru32(f, f->loca.at + 4 * (size_t)g); b = 4 * (size_t)g + 8 <= f->loca.len ? ru32(f, f->loca.at + 4 * (size_t)g + 4) : f->glyf.len; }
    else { a = 2 * (size_t)ru16(f, f->loca.at + 2 * (size_t)g); b = 2 * (size_t)g + 4 <= f->loca.len ? 2 * (size_t)ru16(f, f->loca.at + 2 * (size_t)g + 2) : f->glyf.len; }
    if (b > f->glyf.len) b = f->glyf.len;
    int xmin = 0, ymax = 0, nc = 0, top = 0, high = 0;
    size_t p = 0, end = 0;
    if (a < b && b - a >= 10) { p = f->glyf.at + a; end = f->glyf.at + b; nc = rs16(f, p); xmin = rs16(f, p + 2); ymax = rs16(f, p + 8); p += 10; }
    vmetrics_of(f, g, ymax, &top, &high);
    ph->pp[0] = (Pt){xmin - lsb, 0}; ph->pp[1] = (Pt){xmin - lsb + adv, 0};
    ph->pp[2] = (Pt){s->mode == TTF_MONO ? 0 : adv / 2, top}; ph->pp[3] = (Pt){ph->pp[2].x, top - high};
    ph->adv = adv; ph->compat = 1;
    Pt un[4];
    memcpy(un, ph->pp, sizeof un);
    for (int i = 0; i < 4; i++) { ph->pp[i].x = mul_fix(ph->pp[i].x, s->scale); ph->pp[i].y = mul_fix(ph->pp[i].y, s->scale); }
    if (!p || nc == 0) return;
    const int start = o->n, cstart = o->nc;
    if (nc > 0) {
        int last = -1;
        if (grow(o, 0, nc)) return;
        for (int i = 0; i < nc; i++) { const int e = (int)ru16(f, p); p += 2; if (e <= last && i > 0 && e != last) { o->bad = 1; return; } last = e; o->ends[o->nc + i] = (uint16_t)(start + e); }
        const int n = last + 1;
        const unsigned ni = ru16(f, p);
        p += 2;
        const uint8_t *code = f->d + (p < f->n ? p : 0);
        if (p + ni > end || n <= 0 || start + n > 65000) { o->bad = 1; return; }
        p += ni;
        if (grow(o, n, 0)) return;
        uint8_t *t = o->tags + start;
        for (int i = 0; i < n; ) {
            if (p >= end) { o->bad = 1; return; }
            const uint8_t v = f->d[p++];
            int k = 1;
            if (v & 8) { if (p >= end) { o->bad = 1; return; } k += f->d[p++]; }
            while (k-- > 0 && i < n) t[i++] = v;
        }
        int32_t x = 0, y = 0;
        for (int i = 0; i < n; i++) { if (t[i] & 2) { const int d = (int)(p < end ? f->d[p] : 0); p++; x += t[i] & 16 ? d : -d; } else if (!(t[i] & 16)) { x += p + 2 <= end ? rs16(f, p) : 0; p += 2; } o->p[start + i].x = x; }
        for (int i = 0; i < n; i++) { if (t[i] & 4) { const int d = (int)(p < end ? f->d[p] : 0); p++; y += t[i] & 32 ? d : -d; } else if (!(t[i] & 32)) { y += p + 2 <= end ? rs16(f, p) : 0; p += 2; } o->p[start + i].y = y; }
        if (t[0] & 0x40) o->overlap = 1;
        for (int i = 0; i < n; i++) t[i] &= 1;
        memcpy(o->orus + start, o->p + start, (size_t)n * sizeof(Pt));
        memcpy(o->orus + start + n, un, sizeof un);
        for (int i = start; i < start + n; i++) { o->p[i].x = mul_fix(o->p[i].x, s->scale); o->p[i].y = mul_fix(o->p[i].y, s->scale); }
        o->n += n; o->nc += nc;
        if (s->hinted) hint(s, o, start, cstart, ph, code, ni, 0);
        return;
    }
    unsigned fl = 0x20;
    int instr = 0;
    while (fl & 0x20) {
        if (p + 4 > end) { o->bad = 1; return; }
        fl = ru16(f, p);
        const int sub = (int)ru16(f, p + 2);
        int a1, a2;
        p += 4;
        if (fl & 1) { if (fl & 2) { a1 = rs16(f, p); a2 = rs16(f, p + 2); } else { a1 = (int)ru16(f, p); a2 = (int)ru16(f, p + 2); } p += 4; }
        else { if (fl & 2) { a1 = (int8_t)ru8(f, p); a2 = (int8_t)ru8(f, p + 1); } else { a1 = (int)ru8(f, p); a2 = (int)ru8(f, p + 1); } p += 2; }
        int32_t xx = 0x10000, xy = 0, yx = 0, yy = 0x10000;
        if (fl & 8) { xx = yy = rs16(f, p) * 4; p += 2; }
        else if (fl & 0x40) { xx = rs16(f, p) * 4; yy = rs16(f, p + 2) * 4; p += 4; }
        else if (fl & 0x80) { xx = rs16(f, p) * 4; yx = rs16(f, p + 2) * 4; xy = rs16(f, p + 4) * 4; yy = rs16(f, p + 6) * 4; p += 8; }
        const int from = o->n;
        Phantom sp = {0};
        load_tt(s, o, sub, &sp, depth + 1, budget);
        if (o->bad) return;
        if (fl & 0x200) { *ph = sp; }
        const int scaled = (fl & (8 | 0x40 | 0x80)) != 0;
        if (scaled) for (int i = from; i < o->n; i++) { const Pt q = o->p[i]; o->p[i].x = add32(mul_fix(q.x, xx), mul_fix(q.y, xy)); o->p[i].y = add32(mul_fix(q.x, yx), mul_fix(q.y, yy)); }
        int32_t x, y;
        if (!(fl & 2)) {
            const int k = start + a1, m = from + a2;
            if (k >= from || m >= o->n) { o->bad = 1; return; }
            x = sub32(o->p[k].x, o->p[m].x); y = sub32(o->p[k].y, o->p[m].y);
        } else {
            x = a1; y = a2;
            if (scaled && (fl & 0x800)) { x = mul_fix(x, (int32_t)lrint(hypot(xx, xy))); y = mul_fix(y, (int32_t)lrint(hypot(yy, yx))); }
            x = mul_fix(x, s->scale); y = mul_fix(y, s->scale);
            if ((fl & 4) && s->hinted) y = (y + 32) & -64;
        }
        if (x || y) for (int i = from; i < o->n; i++) { o->p[i].x = add32(o->p[i].x, x); o->p[i].y = add32(o->p[i].y, y); }
        if (fl & 0x100) instr = 1;
        if (fl & 0x400) o->overlap = 1;
    }
    if (instr && s->hinted && o->n > start && p + 2 <= end) {
        const unsigned ni = ru16(f, p);
        p += 2;
        if (p + ni > end || grow(o, 4, 0)) return;
        for (int i = start; i < o->n; i++) o->tags[i] = (uint8_t)(o->tags[i] & 0xE7);
        hint(s, o, start, cstart, ph, f->d + p, ni, 1);
    }
}

/* ---- CFF ---- */
typedef struct { uint32_t at, end; } Span;
static uint32_t cff_off(const Font *f, size_t at, int sz) { uint32_t v = 0; for (int i = 0; i < sz; i++) v = v << 8 | ru8(f, at + (size_t)i); return v; }
static uint32_t index_end(const Font *f, uint32_t at) {
    const unsigned n = ru16(f, at);
    if (!n) return at + 2;
    const int sz = (int)ru8(f, at + 2);
    return at + 2 + (n + 1) * (uint32_t)sz + cff_off(f, at + 3 + (size_t)n * (size_t)sz, sz);
}
static Span index_get(const Font *f, uint32_t at, unsigned i) {
    const unsigned n = ru16(f, at);
    const int sz = (int)ru8(f, at + 2);
    Span s = {0, 0};
    if (i >= n || sz < 1 || sz > 4) return s;
    const uint32_t base = at + 2 + (n + 1) * (uint32_t)sz;
    s.at = base + cff_off(f, at + 3 + (size_t)i * (size_t)sz, sz); s.end = base + cff_off(f, at + 3 + (size_t)(i + 1) * (size_t)sz, sz);
    if (s.end > f->n || s.at > s.end) s.at = s.end = 0;
    return s;
}
/* the operands of `key` in a dictionary; how many */
static int dict_get(const Font *f, Span d, int key, double *v, int max) {
    double st[48];
    int n = 0;
    for (size_t p = d.at; p < d.end; ) {
        const int b = f->d[p];
        if (b <= 21) {
            int k = b;
            p++;
            if (b == 12) k = 1200 + (int)ru8(f, p++);
            if (k == key) { if (n > max) n = max; memcpy(v, st, (size_t)n * sizeof *v); return n; }
            n = 0;
            continue;
        }
        double x = 0;
        if (b == 28) { x = rs16(f, p + 1); p += 3; }
        else if (b == 29) { x = (int32_t)ru32(f, p + 1); p += 5; }
        else if (b == 30) {
            char t[64];
            int k = 0, end = 0;
            p++;
            while (!end && p < d.end) { const int c = f->d[p++]; for (int h = 4; h >= 0 && !end; h -= 4) { const int q = c >> h & 15; if (q == 15) end = 1; else if (k < 60) { if (q < 10) t[k++] = (char)('0' + q); else if (q == 10) t[k++] = '.'; else if (q == 11) t[k++] = 'E'; else if (q == 12) { t[k++] = 'E'; t[k++] = '-'; } else if (q == 14) t[k++] = '-'; } } }
            t[k] = 0;
            x = strtod(t, NULL);
        } else if (b <= 246) { x = b - 139; p++; }
        else if (b <= 250) { x = (b - 247) * 256 + (int)ru8(f, p + 1) + 108; p += 2; }
        else if (b <= 254) { x = -(b - 251) * 256 - (int)ru8(f, p + 1) - 108; p += 2; }
        else p++;
        if (n < 48) st[n++] = x;
    }
    return -1;
}
static uint32_t local_subrs(const Font *f, Span d) {
    double v[2];
    if (dict_get(f, d, 18, v, 2) != 2) return 0;
    const uint32_t at = f->cff.at + (uint32_t)v[1];
    const Span pr = {at, at + (uint32_t)v[0]};
    if (pr.end > f->n || pr.at > pr.end || dict_get(f, pr, 19, v, 1) != 1) return 0;
    return at + (uint32_t)v[0];
}
static int cff_open(Font *f) {
    const uint32_t b = f->cff.at, names = b + ru8(f, b + 2), tops = index_end(f, names);
    const Span top = index_get(f, tops, 0);
    double v[8];
    if (!top.at) return 0;
    f->gsubr = index_end(f, index_end(f, tops));
    if (dict_get(f, top, 17, v, 1) != 1 || v[0] <= 0 || v[0] >= f->cff.len) return 0;
    f->chars = b + (uint32_t)v[0];
    const int n = (int)ru16(f, f->chars);
    if (n < f->nglyphs || !f->nglyphs) f->nglyphs = n;
    f->cid = dict_get(f, top, 1230, v, 3) >= 0;
    if (f->cid) {
        if (dict_get(f, top, 1236, v, 1) != 1) return 0;
        const uint32_t fda = b + (uint32_t)v[0];
        f->nfd = (int)ru16(f, fda);
        if (f->nfd > 256) f->nfd = 256;
        for (int i = 0; i < f->nfd; i++) f->lsubr[i] = local_subrs(f, index_get(f, fda, (unsigned)i));
        if (dict_get(f, top, 1237, v, 1) == 1) f->fdsel = b + (uint32_t)v[0];
    } else f->lsubr[0] = local_subrs(f, top);
    return 1;
}
typedef struct { const Font *f; Outline *o; double st[64], x, y, scale; int n, hints, open, width, steps; uint32_t lsub; double tr[32]; } Cs;
static void cs_pt(Cs *c, double dx, double dy, int tag) {
    c->x += dx; c->y += dy;
    if (grow(c->o, 1, 0)) return;
    c->o->p[c->o->n] = (Pt){(int32_t)lrint(c->x * c->scale), (int32_t)lrint(c->y * c->scale)};
    c->o->tags[c->o->n++] = (uint8_t)tag;
}
static void cs_close(Cs *c) {
    if (!c->open) return;
    c->open = 0;
    Outline *o = c->o;
    const int first = o->nc ? o->ends[o->nc - 1] + 1 : 0;
    if (o->n - 1 > first && o->tags[o->n - 1] == 1 && o->p[o->n - 1].x == o->p[first].x && o->p[o->n - 1].y == o->p[first].y) o->n--;
    if (o->n <= first || grow(o, 0, 1)) { o->n = first; return; }
    o->ends[o->nc++] = (uint16_t)(o->n - 1);
}
static void cs_move(Cs *c, double dx, double dy) { cs_close(c); c->open = 1; cs_pt(c, dx, dy, 1); }
static void cs_curve(Cs *c, const double *v) { cs_pt(c, v[0], v[1], 2); cs_pt(c, v[2], v[3], 2); cs_pt(c, v[4], v[5], 1); }
static int cs_run(Cs *c, Span s, int depth) {      /* 1: the glyph has ended */
    const Font *f = c->f;
    size_t p = s.at;
    double *st = c->st;
    if (depth > 12) return 1;
    while (p < s.end) {
        if (++c->steps > 200000 || c->o->bad) return 1;
        const int b = f->d[p++];
        if (b >= 32 || b == 28) {
            double x;
            if (b == 28) { x = rs16(f, p); p += 2; }
            else if (b <= 246) x = b - 139;
            else if (b <= 250) x = (b - 247) * 256 + (int)ru8(f, p++) + 108;
            else if (b <= 254) x = -(b - 251) * 256 - (int)ru8(f, p++) - 108;
            else { x = (double)(int32_t)ru32(f, p) / 65536.0; p += 4; }
            if (c->n < 64) st[c->n++] = x;
            continue;
        }
        int n = c->n, i = 0;
        c->n = 0;
        switch (b) {
            case 1: case 3: case 18: case 23: c->hints += n / 2; c->width = 1; break;
            case 19: case 20: c->hints += n / 2; c->width = 1; p += (size_t)(c->hints + 7) / 8; break;
            case 21: if (n >= 2) cs_move(c, st[n - 2], st[n - 1]); c->width = 1; break;
            case 22: if (n >= 1) cs_move(c, st[n - 1], 0); c->width = 1; break;
            case 4: if (n >= 1) cs_move(c, 0, st[n - 1]); c->width = 1; break;
            case 5: for (; i + 1 < n; i += 2) cs_pt(c, st[i], st[i + 1], 1); break;
            case 6: case 7: for (int h = b == 6; i < n; i++, h = !h) { if (h) cs_pt(c, st[i], 0, 1); else cs_pt(c, 0, st[i], 1); } break;
            case 8: for (; i + 5 < n; i += 6) cs_curve(c, st + i); break;
            case 24: for (; i + 7 < n; i += 6) cs_curve(c, st + i); if (i + 1 < n) cs_pt(c, st[i], st[i + 1], 1); break;
            case 25: for (; i + 7 < n; i += 2) cs_pt(c, st[i], st[i + 1], 1); if (i + 5 < n) cs_curve(c, st + i); break;
            case 26: { double e = 0; if (n & 1) e = st[i++]; for (; i + 3 < n; i += 4) { const double v[6] = {e, st[i], st[i + 1], st[i + 2], 0, st[i + 3]}; cs_curve(c, v); e = 0; } break; }
            case 27: { double e = 0; if (n & 1) e = st[i++]; for (; i + 3 < n; i += 4) { const double v[6] = {st[i], e, st[i + 1], st[i + 2], st[i + 3], 0}; cs_curve(c, v); e = 0; } break; }
            case 30: case 31:
                for (int h = b == 31; i + 3 < n; i += 4, h = !h) {
                    const double e = n - i == 5 ? st[i + 4] : 0;
                    if (h) { const double v[6] = {st[i], 0, st[i + 1], st[i + 2], e, st[i + 3]}; cs_curve(c, v); } else { const double v[6] = {0, st[i], st[i + 1], st[i + 2], st[i + 3], e}; cs_curve(c, v); }
                }
                break;
            case 10: case 29: {
                const uint32_t ix = b == 10 ? c->lsub : f->gsubr;
                if (n < 1 || !ix) return 1;
                const int k = (int)ru16(f, ix), bias = k < 1240 ? 107 : k < 33900 ? 1131 : 32768;
                c->n = n - 1;
                const Span q = index_get(f, ix, (unsigned)((int)st[n - 1] + bias));
                if (!q.at) return 1;
                if (cs_run(c, q, depth + 1)) return 1;
                break;
            }
            case 11: c->n = n; return 0;
            case 14: cs_close(c); return 1;
            case 12: {
                const int e = (int)ru8(f, p++);
                switch (e) {
                    case 34: if (n >= 7) { const double v[12] = {st[0], 0, st[1], st[2], st[3], 0, st[4], 0, st[5], -st[2], st[6], 0}; cs_curve(c, v); cs_curve(c, v + 6); } break;
                    case 35: if (n >= 12) { cs_curve(c, st); cs_curve(c, st + 6); } break;
                    case 36: if (n >= 9) { const double v[12] = {st[0], st[1], st[2], st[3], st[4], 0, st[5], 0, st[6], st[7], st[8], -(st[1] + st[3] + st[7])}; cs_curve(c, v); cs_curve(c, v + 6); } break;
                    case 37: if (n >= 11) {
                        double dx = 0, dy = 0, v[12];
                        for (int k = 0; k < 10; k += 2) { dx += st[k]; dy += st[k + 1]; }
                        memcpy(v, st, 10 * sizeof *v);
                        if (fabs(dx) > fabs(dy)) { v[10] = st[10]; v[11] = -dy; } else { v[10] = -dx; v[11] = st[10]; }
                        cs_curve(c, v); cs_curve(c, v + 6);
                    } break;
#define AR(k, e1) if (n >= (k)) { const double a = st[n - (k)], q = (k) > 1 ? st[n - 1] : 0; (void)a; (void)q; st[n - (k)] = (e1); c->n = n - (k) + 1; } break;
                    case 3: AR(2, !is_zero(a) && !is_zero(q)) case 4: AR(2, !is_zero(a) || !is_zero(q)) case 5: AR(1, is_zero(a)) case 9: AR(1, fabs(a)) case 10: AR(2, a + q) case 11: AR(2, a - q)
                    case 12: AR(2, !is_zero(q) ? a / q : 0) case 14: AR(1, -a) case 15: AR(2, is_zero(a - q)) case 24: AR(2, a * q) case 26: AR(1, sqrt(fabs(a)))
#undef AR
                    case 18: c->n = n > 0 ? n - 1 : 0; break;
                    case 20: if (n >= 2) { const int k = (int)st[n - 1]; if (k >= 0 && k < 32) c->tr[k] = st[n - 2]; c->n = n - 2; } break;
                    case 21: if (n >= 1) { const int k = (int)st[n - 1]; st[n - 1] = k >= 0 && k < 32 ? c->tr[k] : 0; c->n = n; } break;
                    case 22: if (n >= 4) { st[n - 4] = st[n - 2] <= st[n - 1] ? st[n - 4] : st[n - 3]; c->n = n - 3; } break;
                    case 27: if (n >= 1 && n < 64) { st[n] = st[n - 1]; c->n = n + 1; } break;
                    case 28: if (n >= 2) { const double t = st[n - 1]; st[n - 1] = st[n - 2]; st[n - 2] = t; c->n = n; } break;
                    default: break;
                }
                break;
            }
            default: break;
        }
    }
    return 0;
}
static int cff_fd(const Font *f, int g) {
    const uint32_t s = f->fdsel;
    if (!f->cid || !s) return 0;
    if (ru8(f, s) == 0) return (int)ru8(f, s + 1 + (size_t)g);
    for (unsigned i = 0, n = ru16(f, s + 1); i < n; i++) if ((unsigned)g >= ru16(f, s + 3 + 3 * (size_t)i) && (unsigned)g < ru16(f, s + 6 + 3 * (size_t)i)) return (int)ru8(f, s + 5 + 3 * (size_t)i);
    return 0;
}

/* ---- a picture: the exact area under the outline ---- */
typedef struct { int w, h, left, top, adv; uint8_t *px; } Glyph;      /* px: one byte a pixel, malloc'ed, NULL when empty */
typedef struct { int *area, *cover; int w, h; int64_t x, y; } Ras;      /* 24.8, y up */
static void ras_cell(Ras *r, int64_t ex, int64_t ey, int cover, int area) {
    if (ey < 0 || ey >= r->h || ex >= r->w) return;
    if (ex < 0) { ex = 0; area = 0; }
    const size_t k = (size_t)ey * (size_t)(r->w + 1) + (size_t)ex;
    r->cover[k] += cover; r->area[k] += area;
}
static void ras_row(Ras *r, int64_t ey, int64_t x1, int64_t y1, int64_t x2, int64_t y2) {      /* within one row; y: 0..256 */
    if (y1 == y2) return;
    int64_t e1 = x1 >> 8, f1 = x1 & 255;
    const int64_t e2 = x2 >> 8, f2 = x2 & 255;
    if (e1 == e2) { ras_cell(r, e1, ey, (int)(y2 - y1), (int)((f1 + f2) * (y2 - y1))); return; }
    const int step = x2 > x1 ? 1 : -1;
    const int64_t dx = x2 - x1, dy = y2 - y1, ax = dx < 0 ? -dx : dx;
    int64_t y = y1, edge = step > 0 ? 256 : 0;
    int64_t done = step > 0 ? 256 - f1 : f1;      /* how far along x */
    while (e1 != e2) {
        const int64_t num = dy * done, q = y1 + (num >= 0 ? num / ax : -((-num + ax - 1) / ax));
        ras_cell(r, e1, ey, (int)(q - y), (int)((f1 + edge) * (q - y)));
        y = q; e1 += step; f1 = 256 - edge; done += 256;
    }
    ras_cell(r, e2, ey, (int)(y2 - y), (int)((f1 + f2) * (y2 - y)));
}
static void ras_line(Ras *r, int64_t x, int64_t y) {
    const int64_t x1 = r->x, y1 = r->y, dx = x - x1, dy = y - y1;
    r->x = x; r->y = y;
    int64_t e = y1 >> 8;
    const int64_t e2 = y >> 8;
    if (dy == 0) return;
    if (e == e2) { ras_row(r, e, x1, y1 & 255, x, y & 255); return; }
    const int up = dy > 0;
    const int64_t ay = up ? dy : -dy;
    int64_t px = x1, py = y1 & 255, done = up ? 256 - py : py;
    while (e != e2) {
        const int64_t num = dx * done, q = x1 + (num >= 0 ? num / ay : -((-num + ay - 1) / ay));
        ras_row(r, e, px, py, q, up ? 256 : 0);
        px = q; py = up ? 0 : 256; e += up ? 1 : -1; done += 256;
    }
    ras_row(r, e2, px, py, x, y & 255);
}
static void ras_conic(Ras *r, Pt c, Pt t) {
    const int64_t x1 = (int64_t)c.x * 4, y1 = (int64_t)c.y * 4, x2 = (int64_t)t.x * 4, y2 = (int64_t)t.y * 4;
    const int64_t bx = x1 - r->x, by = y1 - r->y, ax = x2 - x1 - bx, ay = y2 - y1 - by;
    int64_t d = llabs(ax) > llabs(ay) ? llabs(ax) : llabs(ay);
    if (d <= 64) { ras_line(r, x2, y2); return; }
    int s = 0;
    do { d >>= 2; s++; } while (d > 64);
    int64_t rx = ax * ((int64_t)1 << (33 - 2 * s)), ry = ay * ((int64_t)1 << (33 - 2 * s));
    int64_t qx = bx * ((int64_t)1 << (33 - s)) + rx / 2, qy = by * ((int64_t)1 << (33 - s)) + ry / 2, px = r->x * ((int64_t)1 << 32), py = r->y * ((int64_t)1 << 32);
    for (int k = 1 << s; k > 0; k--) { px += qx; py += qy; qx += rx; qy += ry; ras_line(r, px >> 32, py >> 32); }
}
static void ras_cubic(Ras *r, Pt a, Pt b, Pt t) {
    int64_t bez[33 * 3 + 4][2];
    int k = 0;
    bez[0][0] = (int64_t)t.x * 4; bez[0][1] = (int64_t)t.y * 4; bez[1][0] = (int64_t)b.x * 4; bez[1][1] = (int64_t)b.y * 4; bez[2][0] = (int64_t)a.x * 4; bez[2][1] = (int64_t)a.y * 4; bez[3][0] = r->x; bez[3][1] = r->y;
    for (;;) {
        int64_t (*c)[2] = bez + k;
        int split = 0;
        for (int i = 0; i < 2; i++) if (llabs(2 * c[0][i] - 3 * c[1][i] + c[3][i]) > 128 || llabs(c[0][i] - 3 * c[2][i] + 2 * c[3][i]) > 128) split = 1;
        if (split && k + 6 < 33 * 3) {
            for (int i = 0; i < 2; i++) {
                int64_t p, q, u;
                c[6][i] = c[3][i];
                p = c[0][i] + c[1][i]; q = c[1][i] + c[2][i]; u = c[2][i] + c[3][i];
                c[5][i] = u >> 1; u += q; c[4][i] = u >> 2; c[1][i] = p >> 1; p += q; c[2][i] = p >> 2; c[3][i] = (p + u) >> 3;
            }
            k += 3;
            continue;
        }
        ras_line(r, c[0][0], c[0][1]);
        if (k == 0) return;
        k -= 3;
    }
}
#include "ttf_mono.inc"
static int device_width(const Font *f, int ppem, int g) {      /* the advance the font's hdmx table gives, or -1 */
    if (f->hdmx.len < 8) return -1;
    const unsigned k = ru16(f, f->hdmx.at + 2);
    uint32_t sz = ru32(f, f->hdmx.at + 4);
    if (sz >= 0xFFFF0000u) sz &= 0xFFFF;
    if (k > 255 || sz != (((uint32_t)f->nglyphs + 5) & ~3u)) return -1;
    for (unsigned i = 0; i < k; i++) {
        const size_t at = 8 + (size_t)i * sz;
        if (at + sz > f->hdmx.len) break;
        if ((int)ru8(f, f->hdmx.at + at) == ppem) return (int)ru8(f, f->hdmx.at + at + 2 + (size_t)g);
    }
    return -1;
}
/* 0 = done, 1 = damaged glyph, 2 = no memory */
static int font_glyph(Sized *s, int g, Glyph *out) {
    const Font *f = s->f;
    Outline o = {0};
    memset(out, 0, sizeof *out);
    int adv = 0, lsb = 0;
    if (f->cff.len) {
        metrics_of(f, g, &adv, &lsb);
        static const Span none = {0, 0};
        const Span q = g >= 0 && g < f->nglyphs ? index_get(f, f->chars, (unsigned)g) : none;
        Cs *c = calloc(1, sizeof *c);
        if (!c) return 2;
        c->f = f; c->o = &o; c->scale = (double)s->ppem * 64.0 / f->units;
        const int fd = cff_fd(f, g);
        c->lsub = fd < 256 ? f->lsubr[fd] : 0;
        if (q.at) (void)cs_run(c, q, 0);
        cs_close(c);
        free(c);
        out->adv = s->mode == TTF_NONE ? mul_fix(adv, s->scale) >> 6 : (mul_fix(adv, s->scale) + 32) >> 6;
    } else {
        Phantom ph = {0};
        int budget = 200;
        s->own_cvt = s->own_storage = 0;
        load_tt(s, &o, g, &ph, 0, &budget);
        if (o.bad) { const int b = o.bad; outline_free(&o); return b; }
        if (ph.pp[0].x) for (int i = 0; i < o.n; i++) o.p[i].x = sub32(o.p[i].x, ph.pp[0].x);
        const int wide = sub32(ph.pp[1].x, ph.pp[0].x);
        out->adv = s->mode == TTF_NONE ? wide >> 6 : (wide + 32) >> 6;
        if (s->hinted && !(s->mode != TTF_MONO && !(s->gs.instruct & 4)) && !(f->post.len >= 16 && ru32(f, f->post.at + 12))) { const int w = device_width(f, s->ppem, g); if (w >= 0) out->adv = w; }
    }
    if (o.bad) { const int b = o.bad; outline_free(&o); return b; }
    if (!o.n || !o.nc) {
        outline_free(&o);
        if (s->mode == TTF_MONO) { out->px = calloc(1, 1); if (!out->px) return 2; out->w = out->h = out->top = 1; }      /* one empty pixel */
        return 0;
    }
    if (s->mode == TTF_MONO) { const int e = mono_glyph(s, &o, out); outline_free(&o); return e; }
    for (int i = 0; i < o.n; i++) o.tags[i] &= 3;
    int32_t x0 = o.p[0].x, x1 = x0, y0 = o.p[0].y, y1 = y0;
    for (int i = 1; i < o.n; i++) { const Pt q = o.p[i]; if (q.x < x0) x0 = q.x; if (q.x > x1) x1 = q.x; if (q.y < y0) y0 = q.y; if (q.y > y1) y1 = q.y; }
    if (x0 < -(1 << 24) || x1 > 1 << 24 || y0 < -(1 << 24) || y1 > 1 << 24) { outline_free(&o); return 1; }
    x0 &= -64; y0 &= -64; x1 = (x1 + 63) & -64; y1 = (y1 + 63) & -64;
    const int w = (x1 - x0) >> 6, h = (y1 - y0) >> 6;
    out->left = x0 >> 6; out->top = y1 >> 6;
    if (w <= 0 || h <= 0) { outline_free(&o); return 0; }
    if (w > 8192 || h > 8192) { outline_free(&o); return 1; }
    Ras r = {0};
    const int k = o.overlap && w * h < 1 << 20 ? 4 : 1;      /* outlines that overlap themselves are drawn four times as large, and made smaller */
    r.w = w * k; r.h = h * k;
    const size_t cells = ((size_t)r.w + 1) * (size_t)r.h;
    r.area = calloc(cells, sizeof *r.area); r.cover = calloc(cells, sizeof *r.cover);
    out->px = malloc((size_t)w * (size_t)h);
    if (!r.area || !r.cover || !out->px) { free(r.area); free(r.cover); free(out->px); out->px = NULL; outline_free(&o); return 2; }
    for (int i = 0; i < o.n; i++) { o.p[i].x = (o.p[i].x - x0) * k; o.p[i].y = (o.p[i].y - y0) * k; }      /* from the picture's corner */
    int first = 0;
    for (int c = 0; c < o.nc; c++) {
        const int last = o.ends[c];
        if (last >= o.n) break;
        if (last - first >= 1) {
            Pt st = o.p[first];
            int i = first + 1, stop = last;
            if (!o.tags[first]) {      /* the contour starts off the curve */
                if (o.tags[last] == 1) { st = o.p[last]; stop = last - 1; i = first; }
                else { st = (Pt){(o.p[first].x + o.p[last].x) / 2, (o.p[first].y + o.p[last].y) / 2}; i = first; }
            }
            r.x = (int64_t)st.x * 4; r.y = (int64_t)st.y * 4;
            int closed = 0;
            while (i <= stop) {
                const int t = o.tags[i];
                if (t == 1) { ras_line(&r, (int64_t)o.p[i].x * 4, (int64_t)o.p[i].y * 4); i++; }
                else if (t == 0) {
                    Pt ctl = o.p[i++];
                    for (;;) {
                        if (i > stop) { ras_conic(&r, ctl, st); closed = 1; break; }
                        const Pt q = o.p[i++];
                        if (o.tags[i - 1] == 1) { ras_conic(&r, ctl, q); break; }
                        const Pt m = {(ctl.x + q.x) / 2, (ctl.y + q.y) / 2};
                        ras_conic(&r, ctl, m);
                        ctl = q;
                    }
                } else {
                    if (i + 1 > stop) break;
                    const Pt a = o.p[i], b = o.p[i + 1];
                    if (i + 2 <= stop) { ras_cubic(&r, a, b, o.p[i + 2]); i += 3; } else { ras_cubic(&r, a, b, st); closed = 1; i = stop + 1; }
                }
            }
            if (!closed) ras_line(&r, (int64_t)st.x * 4, (int64_t)st.y * 4);
        }
        first = last + 1;
    }
    memset(out->px, 0, (size_t)w * (size_t)h);
    for (int y = 0; y < r.h; y++) {
        const size_t row = (size_t)y * (size_t)(r.w + 1);
        int cover = 0;
        uint8_t *d = out->px + (size_t)(h - 1 - y / k) * (size_t)w;
        for (int x = 0; x < r.w; x++) {
            cover += r.cover[row + (size_t)x] * 512;
            int a = (cover - r.area[row + (size_t)x]) >> 9;
            if (a < 0) a = ~a;
            if (a > 255) a = 255;
            if (k == 1) { d[x] = (uint8_t)a; continue; }
            const int sum = d[x / 4] + (a + 8) / 16;
            d[x / 4] = (uint8_t)(sum - (sum >> 8));
        }
    }
    free(r.area); free(r.cover);
    out->w = w; out->h = h;
    outline_free(&o);
    return 0;
}
static int32_t px26(const Font *f, const Sized *s, int v) { (void)f; return mul_fix(v, s->scale); }
/* kerning in pixels, as FreeType fits it to the grid */
static int kern_px(const Font *f, const Sized *s, int a, int b) {
    int32_t v = mul_fix(font_kern(f, a, b), s->scale);
    if (s->ppem < 25) v = mul_div(v, s->ppem, 25);
    return ((v + 32) & -64) / 64;
}
