/* sound files: WAV, FLAC (plain or in Ogg), Ogg Vorbis and MPEG audio layer III, as 16-bit samples (8-bit WAV stays 8-bit) and with the frame
 * counts LÖVE's own decoders give. Everything reads from a private copy of the file; damaged data ends the sound, it never reads outside.
 *   dec_open(bytes, n, extension, &why) -> Dec*;  dec_read(d, out, bytes) -> bytes;  dec_seek(d, frame);  dec_drop(d) */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *b; size_t n; int refs; } Blob;
typedef enum { D_WAV, D_FLAC, D_VORBIS, D_MP3 } DKind;
typedef struct Vorbis Vorbis;
typedef struct Mp3 Mp3;
typedef struct Dec {
    int refs, kind, rate, ch, bits, eof;
    int64_t total, pos;                 /* frames; total is -1 when nothing says */
    Blob *blob;
    const uint8_t *d;                   /* what is read: the file, or for FLAC in Ogg its packets put together (own) */
    size_t n, at, first;
    uint8_t *own;
    int16_t *pend;                      /* decoded and not yet handed out: frames pend_at .. pend_n */
    int pend_n, pend_at, pend_cap;
    int64_t drop;                       /* frames to leave out before the next one handed out */
    int wavfmt;                         /* bytes a sample in the file; + 16 for floating point */
    int fbits, fmaxblock;               /* FLAC */
    int32_t *fbuf;
    Vorbis *v;
    Mp3 *m;
} Dec;

static uint32_t r16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t r32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int64_t r64(const uint8_t *p) { return (int64_t)((uint64_t)r32(p) | (uint64_t)r32(p + 4) << 32); }
static int pend_room(Dec *d, int frames) {
    if (frames <= d->pend_cap) return 1;
    int16_t *p = realloc(d->pend, (size_t)frames * (size_t)d->ch * sizeof *p);
    if (!p) return 0;
    d->pend = p;
    d->pend_cap = frames;
    return 1;
}

/* ---- WAV ---- */
static int wav_open(Dec *d) {
    const uint8_t *b = d->d;
    const size_t n = d->n;
    if (n < 44 || memcmp(b, "RIFF", 4) != 0 || memcmp(b + 8, "WAVE", 4) != 0) return 0;
    size_t at = 12, fmt = 0, size = 0;
    for (;;) {
        if (at + 8 > n) return 0;
        const size_t len = r32(b + at + 4);
        if (memcmp(b + at, "fmt ", 4) == 0 && !fmt) { fmt = at + 8; size = len; }
        else if (memcmp(b + at, "data", 4) == 0) {
            if (!fmt) return 0;
            d->first = at + 8;
            d->n = len < n - d->first ? d->first + len : n;
            d->total = (int64_t)len;
            break;
        }
        at += 8 + len;
        at += at & 1;
    }
    if (fmt + 16 > n || size < 16) return 0;
    uint32_t f = r16(b + fmt);
    const uint32_t bits = r16(b + fmt + 14);
    if (f == 0xfffe && size >= 26 && fmt + 26 <= n) f = r16(b + fmt + 24);
    d->ch = (int)r16(b + fmt + 2);
    d->rate = (int)(r32(b + fmt + 4) & 0x7fffffff);
    if (d->ch < 1 || d->ch > 2 || d->rate < 1) return 0;
    if (f == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) d->wavfmt = (int)bits / 8;
    else if (f == 3 && (bits == 32 || bits == 64)) d->wavfmt = 16 + (int)bits / 8;
    else return 0;
    d->bits = d->wavfmt == 1 ? 8 : 16;
    d->total /= d->ch * (d->wavfmt & 15);
    d->at = d->first;
    return 1;
}
static int wav_read(Dec *d, uint8_t *out, int bytes) {
    const int size = d->wavfmt & 15, to = d->bits / 8;
    size_t k = (size_t)(bytes / (to * d->ch)) * (size_t)d->ch;
    const size_t left = (d->n - d->at) / (size_t)(size * d->ch) * (size_t)d->ch;
    if (k > left) k = left;
    const uint8_t *s = d->d + d->at;
    if (size == to) memcpy(out, s, k * (size_t)size);
    else for (size_t i = 0; i < k; i++, s += size) {
        int16_t v;
        float f;
        double g;
        if (d->wavfmt == 3 || d->wavfmt == 4) v = (int16_t)r16(s + size - 2);
        else if (d->wavfmt == 20) { memcpy(&f, s, 4); f *= 32767.5f; v = (int16_t)(f >= 32768.0f ? 32767 : f >= -32768.0f ? (int)f : -32768); }
        else { memcpy(&g, s, 8); g *= 32767.5; v = (int16_t)(g >= 32768.0 ? 32767 : g >= -32768.0 ? (int)g : -32768); }
        memcpy(out + i * 2, &v, 2);
    }
    d->at += k * (size_t)size;
    return (int)k * to;
}

/* ---- FLAC ---- */
typedef struct { const uint8_t *b; size_t n; size_t pos; } Bits;       /* most significant bit first; pos in bits; past the end it reads zeros */
static uint32_t bits_get(Bits *s, int k) {
    if (k == 0) return 0;
    const size_t p = s->pos >> 3;
    uint64_t v = 0;
    if (p + 8 <= s->n) { for (int i = 0; i < 8; i++) v = v << 8 | s->b[p + (size_t)i]; }
    else for (size_t i = 0; i < 8; i++) v = v << 8 | (p + i < s->n ? s->b[p + i] : 0);
    v <<= s->pos & 7;
    s->pos += (size_t)k;
    return (uint32_t)(v >> (64 - k));
}
static int32_t bits_signed(Bits *s, int k) {
    if (k == 0) return 0;
    const uint32_t v = bits_get(s, k);
    return k == 32 ? (int32_t)v : (int32_t)(v << (32 - k)) >> (32 - k);
}
static uint32_t bits_unary(Bits *s) {
    uint32_t n = 0;
    while (s->pos < s->n * 8) {
        const uint32_t v = bits_get(s, 24);
        if (v == 0) { n += 24; continue; }
        const int z = __builtin_clz(v) - 8;
        s->pos -= (size_t)(23 - z);
        return n + (uint32_t)z;
    }
    return n;
}
static int flac_residual(Bits *s, int32_t *out, int n, int order) {
    const uint32_t how = bits_get(s, 2);
    if (how > 1) return 0;
    const int wide = how ? 5 : 4, parts = 1 << bits_get(s, 4);
    if (n % parts != 0 || n / parts < order) return 0;
    int i = order;
    for (int p = 0; p < parts; p++) {
        const int to = n / parts * (p + 1), k = (int)bits_get(s, wide);
        if (k == (1 << wide) - 1) {
            const int raw = (int)bits_get(s, 5);
            for (; i < to; i++) out[i] = bits_signed(s, raw);
        } else for (; i < to; i++) {
            const uint32_t q = bits_unary(s), v = q << k | bits_get(s, k);
            out[i] = (int32_t)(v >> 1) ^ -(int32_t)(v & 1);
        }
        if (s->pos > s->n * 8) return 0;
    }
    return 1;
}
static int flac_sub(Bits *s, int32_t *o, int n, int bits) {
    if (bits_get(s, 1)) return 0;
    const int kind = (int)bits_get(s, 6);
    int waste = 0;
    if (bits_get(s, 1)) waste = (int)bits_unary(s) + 1;
    bits -= waste;
    if (bits <= 0 || bits > 32) return 0;
    if (kind == 0) {
        const int32_t v = bits_signed(s, bits);
        for (int i = 0; i < n; i++) o[i] = v;
    } else if (kind == 1) for (int i = 0; i < n; i++) o[i] = bits_signed(s, bits);
    else if (kind >= 8 && kind <= 12) {
        const int order = kind - 8;
        if (order > n) return 0;
        for (int i = 0; i < order; i++) o[i] = bits_signed(s, bits);
        if (!flac_residual(s, o, n, order)) return 0;
        for (int i = order; i < n; i++) {
            const int64_t a = order > 0 ? o[i - 1] : 0, b = order > 1 ? o[i - 2] : 0, c = order > 2 ? o[i - 3] : 0, e = order > 3 ? o[i - 4] : 0;
            const int64_t p = order == 1 ? a : order == 2 ? 2 * a - b : order == 3 ? 3 * a - 3 * b + c : order == 4 ? 4 * a - 6 * b + 4 * c - e : 0;
            o[i] = (int32_t)((int64_t)o[i] + p);
        }
    } else if (kind >= 32) {
        const int order = kind - 31;
        if (order > n) return 0;
        for (int i = 0; i < order; i++) o[i] = bits_signed(s, bits);
        const int prec = (int)bits_get(s, 4) + 1, shift = bits_signed(s, 5);
        if (prec == 16 || shift < 0) return 0;
        int32_t c[32];
        for (int i = 0; i < order; i++) c[i] = bits_signed(s, prec);
        if (!flac_residual(s, o, n, order)) return 0;
        for (int i = order; i < n; i++) {
            int64_t p = 0;
            for (int j = 0; j < order; j++) p += (int64_t)c[j] * o[i - 1 - j];
            o[i] = (int32_t)((int64_t)o[i] + (p >> shift));
        }
    } else return 0;
    if (waste) for (int i = 0; i < n; i++) o[i] = (int32_t)((uint32_t)o[i] << waste);
    return s->pos <= s->n * 8;
}
static uint8_t flac_crc8(const uint8_t *b, size_t n) {
    uint32_t c = 0;
    for (size_t i = 0; i < n; i++) { c ^= b[i]; for (int k = 0; k < 8; k++) c = c & 0x80 ? (c << 1 ^ 0x07) & 255 : c << 1 & 255; }
    return (uint8_t)c;
}
/* the header of a frame at `at`: 0 when there is none, otherwise its length in bytes */
typedef struct { int n, assign, bits; int64_t start; } FlacHead;
static int flac_head(const Dec *d, size_t at, FlacHead *h) {
    if (at + 6 > d->n || d->d[at] != 0xff || (d->d[at + 1] & 0xfe) != 0xf8) return 0;
    Bits s = {d->d + at, d->n - at, 15};
    const int variable = (int)bits_get(&s, 1), size = (int)bits_get(&s, 4), rate = (int)bits_get(&s, 4);
    h->assign = (int)bits_get(&s, 4);
    static const uint8_t deep[8] = {0, 8, 12, 0, 16, 20, 24, 32};
    const int b = (int)bits_get(&s, 3);
    h->bits = b ? deep[b] : d->fbits;
    if (bits_get(&s, 1) || b == 3 || size == 0 || rate == 15 || h->assign > 10) return 0;
    uint64_t v = bits_get(&s, 8);
    int more = 0;
    if (v >= 0x80) {
        while (more < 7 && v & (0x80u >> more)) more++;
        if (more == 1) return 0;
        v &= 0x7fu >> more;
        more--;
    }
    for (int i = 0; i < more; i++) v = v << 6 | (bits_get(&s, 8) & 63);
    h->n = size == 1 ? 192 : size < 6 ? 576 << (size - 2) : size == 6 ? (int)bits_get(&s, 8) + 1 : size == 7 ? (int)bits_get(&s, 16) + 1 : 256 << (size - 8);
    if (rate == 12) (void)bits_get(&s, 8);
    else if (rate > 12) (void)bits_get(&s, 16);
    const size_t len = s.pos >> 3;
    if (at + len + 1 > d->n || flac_crc8(d->d + at, len) != d->d[at + len]) return 0;
    h->start = variable ? (int64_t)v : (int64_t)v * d->fmaxblock;
    return (int)len + 1;
}
static int flac_next(Dec *d) {
    for (; d->at + 6 < d->n; d->at++) {
        FlacHead h;
        const int len = flac_head(d, d->at, &h);
        if (!len) continue;
        const int ch = h.assign < 8 ? h.assign + 1 : 2;
        if (ch != d->ch || h.n > d->fmaxblock) continue;
        Bits s = {d->d, d->n, (d->at + (size_t)len) * 8};
        int32_t *o = d->fbuf;
        int ok = 1;
        for (int c = 0; c < ch && ok; c++) ok = flac_sub(&s, o + c * d->fmaxblock, h.n, h.bits + ((h.assign == 8 && c == 1) || (h.assign == 9 && c == 0) || (h.assign == 10 && c == 1)));
        if (!ok) continue;
        d->at = ((s.pos + 7) >> 3) + 2;
        if (d->at > d->n) d->at = d->n;
        int32_t *a = o, *b = o + d->fmaxblock;
        if (h.assign == 8) for (int i = 0; i < h.n; i++) b[i] = (int32_t)((uint32_t)a[i] - (uint32_t)b[i]);
        else if (h.assign == 9) for (int i = 0; i < h.n; i++) a[i] = (int32_t)((uint32_t)a[i] + (uint32_t)b[i]);
        else if (h.assign == 10) for (int i = 0; i < h.n; i++) {
            const int32_t side = b[i], mid = (int32_t)((uint32_t)a[i] << 1 | (side & 1));
            a[i] = (int32_t)((int64_t)mid + side) >> 1;
            b[i] = (int32_t)((int64_t)mid - side) >> 1;
        }
        const int up = 32 - h.bits;
        for (int c = 0; c < ch; c++) for (int i = 0; i < h.n; i++) d->pend[i * ch + c] = (int16_t)((int32_t)((uint32_t)o[c * d->fmaxblock + i] << up) >> 16);
        d->pend_at = 0;
        d->pend_n = h.n;
        return 1;
    }
    return 0;
}
static int flac_open(Dec *d) {
    const uint8_t *b = d->d;
    size_t at = 0;
    if (d->n > 10 && memcmp(b, "ID3", 3) == 0) at = 10 + ((size_t)(b[6] & 127) << 21 | (size_t)(b[7] & 127) << 14 | (size_t)(b[8] & 127) << 7 | (size_t)(b[9] & 127));
    if (at + 42 > d->n || memcmp(b + at, "fLaC", 4) != 0) return 0;
    at += 4;
    int seen = 0;
    for (int last = 0; !last;) {
        if (at + 4 > d->n) return 0;
        const uint8_t *h = b + at;
        const size_t len = (size_t)h[1] << 16 | (size_t)h[2] << 8 | h[3];
        last = h[0] >> 7;
        at += 4;
        if (len > d->n - at) return 0;
        if ((h[0] & 127) == 0 && len >= 34) {
            const uint8_t *s = b + at;
            d->fmaxblock = s[2] << 8 | s[3];
            d->rate = s[10] << 12 | s[11] << 4 | s[12] >> 4;
            d->ch = (s[12] >> 1 & 7) + 1;
            d->fbits = ((s[12] & 1) << 4 | s[13] >> 4) + 1;
            d->total = (int64_t)(s[13] & 15) << 32 | (int64_t)s[14] << 24 | (int64_t)s[15] << 16 | (int64_t)s[16] << 8 | s[17];
            seen = 1;
        }
        at += len;
    }
    if (!seen || d->rate == 0 || d->fmaxblock < 16) return 0;
    d->first = d->at = at;
    d->bits = 16;
    d->fbuf = malloc((size_t)d->fmaxblock * (size_t)d->ch * sizeof *d->fbuf);
    return d->fbuf && pend_room(d, d->fmaxblock);
}
/* the last frame that starts at or before `to`, found by halving; frames say where they start */
static void flac_seek(Dec *d, int64_t to) {
    size_t lo = d->first, hi = d->n;
    int64_t at = 0;
    while (hi - lo > 1) {
        const size_t mid = lo + (hi - lo) / 2;
        size_t p = mid;
        FlacHead h;
        while (p < hi && !flac_head(d, p, &h)) p++;
        if (p < hi && h.start <= to) { lo = p; at = h.start; }
        else hi = mid;
    }
    d->at = lo;
    d->drop = to - at;
}

/* ---- Ogg ---- */
typedef struct { size_t body; int nseg, flags; int64_t granule; const uint8_t *seg; size_t size; } Page;
static int page_at(const uint8_t *b, size_t n, size_t at, Page *p) {
    if (at + 27 > n || memcmp(b + at, "OggS", 4) != 0) return 0;
    p->flags = b[at + 5];
    p->granule = r64(b + at + 6);
    p->nseg = b[at + 26];
    p->seg = b + at + 27;
    p->body = at + 27 + (size_t)p->nseg;
    if (p->body > n) return 0;
    p->size = 0;
    for (int i = 0; i < p->nseg; i++) p->size += p->seg[i];
    return p->body + p->size <= n;
}
/* the packets of the first stream one after the other; returns 0 at the end. granule: that of the page when the packet is the last one that ends there, else -1 */
typedef struct { const uint8_t *b; size_t n, at; Page p; int seg, have; size_t off; uint32_t serial; uint8_t *join; size_t join_cap; int64_t page_start; } Ogg;
static int ogg_page(Ogg *o) {
    for (;;) {
        const size_t at = o->have ? o->p.body + o->p.size : o->at;
        size_t k = at;
        while (k + 27 <= o->n && !page_at(o->b, o->n, k, &o->p)) k++;
        if (k + 27 > o->n) { o->have = 0; o->at = o->n; return 0; }
        o->have = 1;
        o->at = k;
        o->seg = 0;
        o->off = o->p.body;
        if (r32(o->b + k + 14) == o->serial) return 1;
    }
}
static int ogg_packet(Ogg *o, const uint8_t **p, size_t *n, int64_t *granule, int *last) {
    size_t got = 0;
    int parts = 0;
    if (!o->have && !ogg_page(o)) return 0;
    for (;;) {
        while (o->seg >= o->p.nseg) if (!ogg_page(o)) return 0;
        if (parts == 0 && o->seg == 0 && o->p.flags & 1) {          /* the rest of a packet whose beginning was not seen */
            while (o->seg < o->p.nseg) { const int s = o->p.seg[o->seg++]; o->off += (size_t)s; if (s < 255) break; }
            if (o->seg >= o->p.nseg) continue;
        }
        const size_t start = o->off;
        int end = 0;
        while (o->seg < o->p.nseg && !end) { const int s = o->p.seg[o->seg++]; o->off += (size_t)s; end = s < 255; }
        const size_t len = o->off - start;
        if (end && parts == 0) { *p = o->b + start; *n = len; }
        else {
            if (got + len > o->join_cap) {
                const size_t cap = (got + len) * 2;
                uint8_t *j = realloc(o->join, cap);
                if (!j) return 0;
                o->join = j;
                o->join_cap = cap;
            }
            memcpy(o->join + got, o->b + start, len);
            got += len;
            parts++;
            if (!end) continue;
            *p = o->join;
            *n = got;
        }
        int more = 0;
        for (int i = o->seg; i < o->p.nseg; i++) more |= o->p.seg[i] < 255;
        *granule = more ? -1 : o->p.granule;
        *last = !more && (o->p.flags & 4) != 0;
        return 1;
    }
}
/* the first stream whose first packet begins with the given bytes */
static int ogg_begin(Ogg *o, const uint8_t *b, size_t n, const char *magic, size_t len) {
    memset(o, 0, sizeof *o);
    Page p;
    size_t at = 0;
    for (;;) {
        if (!page_at(b, n, at, &p) || !(p.flags & 2)) return 0;
        if (p.size >= len && memcmp(b + p.body, magic, len) == 0) break;
        at = p.body + p.size;
    }
    o->b = b;
    o->n = n;
    o->serial = r32(b + at + 14);
    return 1;
}
/* FLAC in Ogg: the same file without the pages */
static int ogg_flac(Dec *d) {
    Ogg o;
    const uint8_t *p;
    size_t n, len = 0;
    int64_t g;
    int last;
    if (!ogg_begin(&o, d->d, d->n, "\x7f" "FLAC", 5) || !ogg_packet(&o, &p, &n, &g, &last) || n < 51 || memcmp(p, "\x7f" "FLAC", 5) != 0) { free(o.join); return 0; }
    uint8_t *out = malloc(d->n);
    if (!out) { free(o.join); return 0; }
    memcpy(out, p + 9, n - 9);
    len = n - 9;
    int heads = 1;
    while (ogg_packet(&o, &p, &n, &g, &last)) {
        if (n == 0) continue;
        if (heads && p[0] == 0xff) heads = 0;
        if (len + n > d->n) break;
        memcpy(out + len, p, n);
        len += n;
        if (heads && p[0] & 0x80) heads = 0;
    }
    free(o.join);
    d->own = out;
    d->d = out;
    d->n = len;
    return flac_open(d);
}

/* ---- Vorbis ---- */
typedef struct { const uint8_t *b; size_t n, pos; } LBits;      /* least significant bit first */
static uint32_t lb_peek(const LBits *s, int k) {
    const size_t p = s->pos >> 3;
    uint64_t v = 0;
    if (p + 8 <= s->n) memcpy(&v, s->b + p, 8);
    else for (size_t i = 0; p + i < s->n; i++) v |= (uint64_t)s->b[p + i] << (8 * i);
    v >>= s->pos & 7;
    return k == 32 ? (uint32_t)v : (uint32_t)v & ((1u << k) - 1);
}
static uint32_t lb_get(LBits *s, int k) { const uint32_t v = k ? lb_peek(s, k) : 0; s->pos += (size_t)k; return v; }
static int lb_over(const LBits *s) { return s->pos > s->n * 8; }
#define VFAST 10
typedef struct { int dim, entries, nlong; int16_t *fast; uint32_t *code; int32_t *sym; uint8_t *len; float *vq; } Book;     /* code/sym/len: the longer codes, in order */
typedef struct { int parts, mult, range, nx, cls[32], cdim[16], csub[16], cmaster[16], csubb[16][8]; uint16_t x[67]; uint8_t order[67], lo[67], hi[67]; } Floor1;
typedef struct { int kind, begin, end, part, ncls, cbook; int16_t books[64][8]; } Residue;
typedef struct { int subs, steps, mag[256], ang[256]; uint8_t mux[256], fl[16], res[16]; } Mapping;
struct Vorbis {
    Ogg o;
    int size[2], nbook, nfloor, nres, nmap, nmode, mode_block[64], mode_map[64], prev_n, primed, started, headers;
    Book *book;
    Floor1 *fl;
    Residue *res;
    Mapping *map;
    float *win[2], *tw[2], *spec, *over, *tmp, inv[256];
    int *cls;
    int64_t gpos, first_g;                   /* position after the last block; that of the first sample */
    size_t data_at;                          /* the first page with sound */
};
static uint32_t rev32(uint32_t v) {
    v = (v >> 1 & 0x55555555u) | (v & 0x55555555u) << 1;
    v = (v >> 2 & 0x33333333u) | (v & 0x33333333u) << 2;
    v = (v >> 4 & 0x0f0f0f0fu) | (v & 0x0f0f0f0fu) << 4;
    return __builtin_bswap32(v);
}
static float vfloat(uint32_t v) {
    const double m = (double)(v & 0x1fffff);
    return (float)ldexp(v & 0x80000000u ? -m : m, (int)(v >> 21 & 0x3ff) - 788);
}
typedef struct { uint32_t code; int32_t sym; uint8_t len; } LongCode;
static int long_order(const void *a, const void *b) { const uint32_t x = ((const LongCode *)a)->code, y = ((const LongCode *)b)->code; return (x > y) - (x < y); }
static int book_read(LBits *s, Book *k) {
    if (lb_get(s, 24) != 0x564342) return 0;
    k->dim = (int)lb_get(s, 16);
    k->entries = (int)lb_get(s, 24);
    if (k->entries < 1 || (size_t)k->entries > s->n * 8 + 1) return 0;
    uint8_t *len = calloc((size_t)k->entries, 1);
    if (!len) return 0;
    int ok = 1;
    if (lb_get(s, 1)) {
        int l = (int)lb_get(s, 5) + 1, i = 0;
        while (i < k->entries && ok) {
            const int c = (int)lb_get(s, 32 - (k->entries - i == 0 ? 32 : __builtin_clz((unsigned)(k->entries - i))));
            ok = c <= k->entries - i && l <= 32 && !lb_over(s);
            if (ok) memset(len + i, l, (size_t)c);
            i += c;
            l++;
        }
    } else {
        const int sparse = (int)lb_get(s, 1);
        for (int i = 0; i < k->entries; i++) if (!sparse || lb_get(s, 1)) len[i] = (uint8_t)(lb_get(s, 5) + 1);
    }
    /* the codes: each entry gets the lowest one of its length that is free */
    uint32_t next[33] = {0};
    int used = 0, one = -1;
    k->fast = malloc(sizeof(int16_t) << VFAST);
    int longs = 0;
    for (int i = 0; i < k->entries; i++) { if (len[i]) { used++; one = i; } longs += len[i] > VFAST || i > 0x7ff; }
    LongCode *lc = malloc((size_t)(longs + 1) * sizeof *lc);
    ok = ok && k->fast && lc && used > 0 && !lb_over(s);
    if (ok) {
        for (int i = 0; i < 1 << VFAST; i++) k->fast[i] = -1;
        int n = 0;
        if (used == 1) for (int i = 0; i < 1 << VFAST; i++) { if (one < 0x800) k->fast[i] = (int16_t)(one << 4 | 1); }
        else for (int i = 0; i < k->entries && ok; i++) {
            const int l = len[i];
            if (!l) continue;
            uint32_t c = next[l];
            if (l < 32 && c >> l) { ok = 0; break; }
            for (int j = l; j > 0; j--) {
                if (next[j] & 1) { next[j] = j == 1 ? next[1] + 1 : next[j - 1] << 1; break; }
                next[j]++;
            }
            uint32_t e = c;
            for (int j = l + 1; j < 33; j++) {
                if (next[j] >> 1 != e) break;
                e = next[j];
                next[j] = next[j - 1] << 1;
            }
            const uint32_t left = l == 32 ? c : c << (32 - l);
            if (l <= VFAST && i < 0x800) for (uint32_t j = rev32(left); j < 1u << VFAST; j += 1u << l) k->fast[j] = (int16_t)(i << 4 | l);
            else if (n < longs) lc[n++] = (LongCode){left, i, (uint8_t)l};
            else ok = 0;
        }
        qsort(lc, (size_t)n, sizeof *lc, long_order);
        k->nlong = n;
        k->code = malloc((size_t)(n + 1) * sizeof *k->code);
        k->sym = malloc((size_t)(n + 1) * sizeof *k->sym);
        k->len = malloc((size_t)(n + 1));
        ok = ok && k->code && k->sym && k->len;
        if (ok) for (int i = 0; i < n; i++) { k->code[i] = lc[i].code; k->sym[i] = lc[i].sym; k->len[i] = lc[i].len; }
    }
    free(lc);
    const int lookup = (int)lb_get(s, 4);
    if (ok && lookup > 2) ok = 0;
    if (ok && lookup) {
        const float lo = vfloat(lb_get(s, 32)), step = vfloat(lb_get(s, 32));
        const int bits = (int)lb_get(s, 4) + 1, seq = (int)lb_get(s, 1);
        int64_t values;
        if (lookup == 1) {
            const double root = k->dim ? pow((double)k->entries, 1.0 / k->dim) : 0;
            values = (int64_t)root;
            for (;; values++) { double p = 1; for (int i = 0; i < k->dim; i++) p *= (double)(values + 1); if (p > k->entries || k->dim == 0) break; }
            for (; values > 0; values--) { double p = 1; for (int i = 0; i < k->dim; i++) p *= (double)values; if (p <= k->entries) break; }
        } else values = (int64_t)k->entries * k->dim;
        ok = values > 0 && (uint64_t)values * (uint64_t)bits <= s->n * 8 && (int64_t)k->entries * k->dim <= 1 << 24;
        uint32_t *m = ok ? malloc((size_t)values * sizeof *m) : NULL;
        k->vq = ok ? malloc((size_t)k->entries * (size_t)k->dim * sizeof *k->vq) : NULL;
        ok = ok && m && k->vq;
        if (ok) {
            for (int64_t i = 0; i < values; i++) m[i] = lb_get(s, bits);
            for (int e = 0; e < k->entries; e++) {
                float last = 0;
                int64_t div = 1;
                for (int j = 0; j < k->dim; j++) {
                    const int64_t at = lookup == 1 ? e / div % values : (int64_t)e * k->dim + j;
                    const float v = (float)m[at] * step + lo + last;
                    k->vq[(size_t)e * (size_t)k->dim + (size_t)j] = v;
                    if (seq) last = v;
                    if (lookup == 1) div *= values;
                    if (div > k->entries) div = (int64_t)k->entries + 1;
                }
            }
        }
        free(m);
    }
    free(len);
    return ok && !lb_over(s);
}
static int book_code(const Book *k, LBits *s) {
    const uint32_t v = lb_peek(s, 32);
    const int f = k->fast[v & ((1u << VFAST) - 1)];
    if (f >= 0) { s->pos += (size_t)(f & 15); return f >> 4; }
    const uint32_t c = rev32(v);
    int lo = 0, hi = k->nlong;
    while (hi - lo > 1) { const int m = (lo + hi) / 2; if (k->code[m] <= c) lo = m; else hi = m; }
    if (hi == 0) { s->pos = s->n * 8 + 1; return -1; }
    const int l = k->len[lo];
    if ((c ^ k->code[lo]) >> (32 - l)) { s->pos = s->n * 8 + 1; return -1; }
    s->pos += (size_t)l;
    return k->sym[lo];
}
static int ilog(uint32_t v) { return v ? 32 - __builtin_clz(v) : 0; }
static int vorbis_setup(Dec *d, Vorbis *v, const uint8_t *p, size_t n) {
    LBits s = {p, n, 56};
    if (n < 8 || memcmp(p, "\x05vorbis", 7) != 0) return 0;
    v->nbook = (int)lb_get(&s, 8) + 1;
    v->book = calloc((size_t)v->nbook, sizeof *v->book);
    if (!v->book) return 0;
    for (int i = 0; i < v->nbook; i++) if (!book_read(&s, &v->book[i])) return 0;
    for (int i = (int)lb_get(&s, 6) + 1; i > 0; i--) if (lb_get(&s, 16) != 0) return 0;
    v->nfloor = (int)lb_get(&s, 6) + 1;
    v->fl = calloc((size_t)v->nfloor, sizeof *v->fl);
    if (!v->fl) return 0;
    for (int i = 0; i < v->nfloor; i++) {
        Floor1 *f = &v->fl[i];
        if (lb_get(&s, 16) != 1) return 0;           /* floor 0: not written by any encoder in use */
        f->parts = (int)lb_get(&s, 5);
        int top = -1;
        for (int j = 0; j < f->parts; j++) { f->cls[j] = (int)lb_get(&s, 4); if (f->cls[j] > top) top = f->cls[j]; }
        for (int j = 0; j <= top; j++) {
            f->cdim[j] = (int)lb_get(&s, 3) + 1;
            f->csub[j] = (int)lb_get(&s, 2);
            if (f->csub[j]) { f->cmaster[j] = (int)lb_get(&s, 8); if (f->cmaster[j] >= v->nbook) return 0; }
            for (int q = 0; q < 1 << f->csub[j]; q++) { f->csubb[j][q] = (int)lb_get(&s, 8) - 1; if (f->csubb[j][q] >= v->nbook) return 0; }
        }
        f->mult = (int)lb_get(&s, 2) + 1;
        f->range = (int)lb_get(&s, 4);
        f->x[0] = 0;
        f->x[1] = (uint16_t)(1u << f->range);
        f->nx = 2;
        for (int j = 0; j < f->parts; j++) for (int q = 0; q < f->cdim[f->cls[j]]; q++) {
            if (f->nx >= 65) return 0;
            f->x[f->nx++] = (uint16_t)lb_get(&s, f->range);
        }
        for (int a = 0; a < f->nx; a++) {
            int k = a;
            for (; k > 0 && f->x[f->order[k - 1]] > f->x[a]; k--) f->order[k] = f->order[k - 1];
            f->order[k] = (uint8_t)a;
            int lo = 0, hi = 1;
            for (int b = 2; b < a; b++) {
                if (f->x[b] < f->x[a] && f->x[b] > f->x[lo]) lo = b;
                if (f->x[b] > f->x[a] && f->x[b] < f->x[hi]) hi = b;
            }
            f->lo[a] = (uint8_t)lo;
            f->hi[a] = (uint8_t)hi;
        }
        for (int a = 1; a < f->nx; a++) if (f->x[f->order[a]] == f->x[f->order[a - 1]]) return 0;
    }
    v->nres = (int)lb_get(&s, 6) + 1;
    v->res = calloc((size_t)v->nres, sizeof *v->res);
    if (!v->res) return 0;
    for (int i = 0; i < v->nres; i++) {
        Residue *r = &v->res[i];
        r->kind = (int)lb_get(&s, 16);
        if (r->kind > 2) return 0;
        r->begin = (int)lb_get(&s, 24);
        r->end = (int)lb_get(&s, 24);
        r->part = (int)lb_get(&s, 24) + 1;
        r->ncls = (int)lb_get(&s, 6) + 1;
        r->cbook = (int)lb_get(&s, 8);
        if (r->cbook >= v->nbook || v->book[r->cbook].dim < 1) return 0;
        int casc[64];
        for (int j = 0; j < r->ncls; j++) { casc[j] = (int)lb_get(&s, 3); if (lb_get(&s, 1)) casc[j] |= (int)lb_get(&s, 5) << 3; }
        for (int j = 0; j < r->ncls; j++) for (int q = 0; q < 8; q++) {
            r->books[j][q] = -1;
            if (casc[j] >> q & 1) {
                const int b = (int)lb_get(&s, 8);
                if (b >= v->nbook || !v->book[b].vq) return 0;
                r->books[j][q] = (int16_t)b;
            }
        }
    }
    v->nmap = (int)lb_get(&s, 6) + 1;
    v->map = calloc((size_t)v->nmap, sizeof *v->map);
    if (!v->map) return 0;
    for (int i = 0; i < v->nmap; i++) {
        Mapping *m = &v->map[i];
        if (lb_get(&s, 16) != 0) return 0;
        m->subs = lb_get(&s, 1) ? (int)lb_get(&s, 4) + 1 : 1;
        if (lb_get(&s, 1)) {
            m->steps = (int)lb_get(&s, 8) + 1;
            for (int j = 0; j < m->steps; j++) {
                m->mag[j] = (int)lb_get(&s, ilog((uint32_t)d->ch - 1));
                m->ang[j] = (int)lb_get(&s, ilog((uint32_t)d->ch - 1));
                if (m->mag[j] == m->ang[j] || m->mag[j] >= d->ch || m->ang[j] >= d->ch) return 0;
            }
        }
        if (lb_get(&s, 2) != 0) return 0;
        if (m->subs > 1) for (int j = 0; j < d->ch; j++) { m->mux[j] = (uint8_t)lb_get(&s, 4); if (m->mux[j] >= m->subs) return 0; }
        for (int j = 0; j < m->subs; j++) {
            (void)lb_get(&s, 8);
            m->fl[j] = (uint8_t)lb_get(&s, 8);
            m->res[j] = (uint8_t)lb_get(&s, 8);
            if (m->fl[j] >= v->nfloor || m->res[j] >= v->nres) return 0;
        }
    }
    v->nmode = (int)lb_get(&s, 6) + 1;
    for (int i = 0; i < v->nmode; i++) {
        v->mode_block[i] = (int)lb_get(&s, 1);
        if (lb_get(&s, 32) != 0) return 0;
        v->mode_map[i] = (int)lb_get(&s, 8);
        if (v->mode_map[i] >= v->nmap) return 0;
    }
    return lb_get(&s, 1) && !lb_over(&s);
}
static void vorbis_tables(Vorbis *v) {
    for (int w = 0; w < 2; w++) {
        const int n = v->size[w];
        for (int i = 0; i < n / 2; i++) { const double q = sin((i + 0.5) / n * 3.14159265358979323846); v->win[w][i] = (float)sin(3.14159265358979323846 / 2 * q * q); }
        /* n/4 turning factors for the way in, n/4 for the way out, n/8 for the transform between */
        for (int i = 0; i < n / 4; i++) {
            const double a = -2 * 3.14159265358979323846 * (i + 0.125) / n;
            v->tw[w][2 * i] = (float)cos(a);
            v->tw[w][2 * i + 1] = (float)sin(a);
        }
        float *t = v->tw[w] + n / 2;
        for (int i = 0; i < n / 8; i++) {
            const double a = -2 * 3.14159265358979323846 * i / (n / 4.0);
            t[2 * i] = (float)cos(a);
            t[2 * i + 1] = (float)sin(a);
        }
    }
    for (int i = 0; i < 256; i++) v->inv[i] = (float)pow(10.0, 7.0 * (i + 1) / 256.0 - 7.0);
}
/* the inverse cosine transform of n/2 numbers to n, through a complex transform of n/4 */
static void imdct(const float *x, float *out, float *z, int n, const float *tw) {
    const int q = n / 4;
    for (int k = 0; k < q; k++) {
        const float a = x[2 * k], b = x[n / 2 - 1 - 2 * k], c = tw[2 * k], s = tw[2 * k + 1];
        z[2 * k] = a * c - b * s;
        z[2 * k + 1] = a * s + b * c;
    }
    int bits = 0;
    while (1 << bits < q) bits++;
    for (int i = 0; i < q; i++) {
        const int j = bits ? (int)(rev32((uint32_t)i) >> (32 - bits)) : 0;
        if (j > i) { const float a = z[2 * i], b = z[2 * i + 1]; z[2 * i] = z[2 * j]; z[2 * i + 1] = z[2 * j + 1]; z[2 * j] = a; z[2 * j + 1] = b; }
    }
    const float *t = tw + n / 2;
    for (int len = 2; len <= q; len <<= 1) {
        const int h = len / 2, step = q / len;
        for (int i = 0; i < q; i += len) for (int j = 0; j < h; j++) {
            const float c = t[2 * j * step], s = t[2 * j * step + 1];
            float *a = z + 2 * (i + j), *b = a + 2 * h;
            const float re = b[0] * c - b[1] * s, im = b[0] * s + b[1] * c;
            b[0] = a[0] - re;
            b[1] = a[1] - im;
            a[0] += re;
            a[1] += im;
        }
    }
    /* turned back: y[2k] and y[n/2-1-2k] of the middle half, the rest by symmetry */
    const int half = n / 2;
    for (int k = 0; k < q; k++) {
        const float c = tw[2 * k], s = tw[2 * k + 1], re = z[2 * k] * c - z[2 * k + 1] * s, im = z[2 * k] * s + z[2 * k + 1] * c;
        const int a = 2 * k, b = half - 1 - 2 * k;
        /* middle half, position p of it, is out[n/4 + p] */
        out[q + a] = im;
        out[q + b] = -re;
    }
    for (int i = 0; i < q; i++) {
        out[i] = -out[half - 1 - i];
        out[n - 1 - i] = out[half + i];
    }
}
static int floor1_read(const Vorbis *v, const Floor1 *f, LBits *s, int *y) {
    static const int ranges[4] = {256, 128, 86, 64};
    if (!lb_get(s, 1)) return 0;
    const int range = ranges[f->mult - 1], bits = ilog((uint32_t)range - 1);
    y[0] = (int)lb_get(s, bits);
    y[1] = (int)lb_get(s, bits);
    int at = 2;
    for (int i = 0; i < f->parts; i++) {
        const int c = f->cls[i], sub = f->csub[c];
        int cv = sub ? book_code(&v->book[f->cmaster[c]], s) : 0;
        for (int j = 0; j < f->cdim[c]; j++) {
            const int b = f->csubb[c][cv & ((1 << sub) - 1)];
            cv >>= sub;
            y[at++] = b >= 0 ? book_code(&v->book[b], s) : 0;
        }
    }
    if (lb_over(s)) return 0;
    for (int i = 2; i < f->nx; i++) {
        const int lo = f->lo[i], hi = f->hi[i], ylo = y[lo] & 0x7fff, yhi = y[hi] & 0x7fff, adx = f->x[hi] - f->x[lo], dy = yhi - ylo;
        const int off = abs(dy) * (f->x[i] - f->x[lo]) / adx, pred = dy < 0 ? ylo - off : ylo + off;
        const int up = range - pred, room = (up < pred ? up : pred) * 2, val = y[i];
        if (val) {
            y[lo] &= 0x7fff;
            y[hi] &= 0x7fff;
            int o;
            if (val >= room) o = up > pred ? val - pred + pred : pred - val + up - 1;
            else o = val & 1 ? pred - (val + 1) / 2 : pred + val / 2;
            y[i] = o & 0x7fff;
        } else y[i] = pred | 0x8000;
    }
    return 1;
}
static void floor1_apply(const Vorbis *v, const Floor1 *f, const int *y, float *x, int n) {
    int lx = 0, ly = (y[0] & 0x7fff) * f->mult;
    for (int j = 1; j < f->nx; j++) {
        const int i = f->order[j];
        if (y[i] & 0x8000) continue;
        const int hx = f->x[i], hy = (y[i] & 0x7fff) * f->mult, dy = hy - ly, adx = hx - lx, base = dy / adx, ady = abs(dy) - abs(base) * adx, sy = dy < 0 ? base - 1 : base + 1;
        int yy = ly, err = 0;
        for (int k = lx; k < hx && k < n; k++) {
            x[k] *= v->inv[yy & 255];
            err += ady;
            if (err >= adx) { err -= adx; yy += sy; } else yy += base;
        }
        lx = hx;
        ly = hy;
    }
    for (int k = lx; k < n; k++) x[k] *= v->inv[ly & 255];
}
static void residue_read(Vorbis *v, const Residue *r, LBits *s, float **x, const int *skip, int nch, int n) {
    const Book *cb = &v->book[r->cbook];
    int len = n, count = nch;
    if (r->kind == 2) {
        int any = 0;
        for (int i = 0; i < nch; i++) any |= !skip[i];
        if (!any) return;
        len = n * nch;
        count = 1;
    }
    const int begin = r->begin < len ? r->begin : len, end = r->end < len ? r->end : len, parts = (end - begin) / r->part;
    if (parts <= 0) return;
    int *cls = v->cls;
    for (int pass = 0; pass < 8; pass++) for (int p = 0; p < parts;) {
        if (pass == 0) for (int c = 0; c < count; c++) if (r->kind == 2 || !skip[c]) {
            int t = book_code(cb, s);
            if (t < 0 || lb_over(s)) return;
            for (int i = cb->dim - 1; i >= 0; i--) { if (p + i < parts) cls[c * parts + p + i] = t % r->ncls; t /= r->ncls; }
        }
        for (int i = 0; i < cb->dim && p < parts; i++, p++) for (int c = 0; c < count; c++) if (r->kind == 2 || !skip[c]) {
            const int b = r->books[cls[c * parts + p]][pass];
            if (b < 0) continue;
            const Book *k = &v->book[b];
            const int dim = k->dim;
            int at = begin + p * r->part;
            const int stop = at + r->part;
            if (dim < 1) return;
            if (r->kind == 0) {
                const int step = r->part / dim;
                for (int j = 0; j < step; j++) {
                    const int e = book_code(k, s);
                    if (e < 0 || lb_over(s)) return;
                    for (int q = 0; q < dim; q++) x[c][at + j + q * step] += k->vq[e * dim + q];
                }
            } else if (r->kind == 1) while (at < stop) {
                const int e = book_code(k, s);
                if (e < 0 || lb_over(s)) return;
                for (int q = 0; q < dim && at < stop; q++) x[c][at++] += k->vq[e * dim + q];
            } else {
                int ch = at % nch, pos = at / nch;
                while (at < stop) {
                    const int e = book_code(k, s);
                    if (e < 0 || lb_over(s)) return;
                    const float *w = k->vq + e * dim;
                    for (int q = 0; q < dim && at < stop; q++, at++) { x[ch][pos] += w[q]; if (++ch == nch) { ch = 0; pos++; } }
                }
            }
        }
    }
}
/* one packet of sound; the finished samples go to pend. Returns 0 for a packet that is none */
static int vorbis_block(Dec *d, const uint8_t *p, size_t len) {
    Vorbis *v = d->v;
    LBits s = {p, len, 0};
    d->pend_at = d->pend_n = 0;
    if (len == 0 || lb_get(&s, 1)) return 0;
    const int mode = (int)lb_get(&s, ilog((uint32_t)v->nmode - 1));
    if (mode >= v->nmode) return 0;
    const int big = v->mode_block[mode], n = v->size[big], half = n / 2;
    int prev = 1, next = 1;
    if (big) { prev = (int)lb_get(&s, 1); next = (int)lb_get(&s, 1); }
    (void)next;
    const Mapping *m = &v->map[v->mode_map[mode]];
    const int stride = v->size[1] / 2;
    int y[8][68], none[8], skip[8];
    float *x[8];
    for (int c = 0; c < d->ch; c++) {
        x[c] = v->spec + c * stride;
        memset(x[c], 0, (size_t)half * sizeof(float));
        none[c] = skip[c] = !floor1_read(v, &v->fl[m->fl[m->mux[c]]], &s, y[c]);
    }
    for (int i = 0; i < m->steps; i++) if (!skip[m->mag[i]] || !skip[m->ang[i]]) skip[m->mag[i]] = skip[m->ang[i]] = 0;
    for (int k = 0; k < m->subs; k++) {
        float *sx[8];
        int sk[8], count = 0;
        for (int c = 0; c < d->ch; c++) if (m->mux[c] == k) { sx[count] = x[c]; sk[count++] = skip[c]; }
        if (count) residue_read(v, &v->res[m->res[k]], &s, sx, sk, count, half);
    }
    for (int i = m->steps - 1; i >= 0; i--) {
        float *a = x[m->mag[i]], *b = x[m->ang[i]];
        for (int j = 0; j < half; j++) {
            const float g = a[j], q = b[j];
            if (g > 0) { if (q > 0) b[j] = g - q; else { b[j] = g; a[j] = g + q; } }
            else if (q > 0) b[j] = g + q;
            else { b[j] = g; a[j] = g - q; }
        }
    }
    const int pn = v->prev_n, out = v->primed ? pn / 4 + n / 4 : 0;
    for (int c = 0; c < d->ch; c++) {
        float *t = v->tmp, *o = v->over + c * stride;
        if (none[c]) memset(t, 0, (size_t)n * sizeof(float));
        else {
            floor1_apply(v, &v->fl[m->fl[m->mux[c]]], y[c], x[c], half);
            imdct(x[c], t, t + n, n, v->tw[big]);
        }
        if (v->primed) {
            /* o holds the second half of the block before; the shorter of the two windows shapes the place where both sound */
            const int w = pn < n ? pn : n;
            const float *win = v->win[w == v->size[1] && v->size[0] != v->size[1] ? 1 : 0];
            const int from = pn / 4 - w / 4, new0 = n / 4 - w / 4;
            for (int i = 0; i < out; i++) {
                float f;
                if (i < from) f = o[i];
                else if (i < from + w / 2) f = o[i] * win[w / 2 - 1 - (i - from)] + t[new0 + i - from] * win[i - from];
                else f = t[new0 + i - from];
                f *= 32768.0f;
                d->pend[i * d->ch + c] = (int16_t)(f >= 32767.0f ? 32767 : f <= -32768.0f ? -32768 : (int)lrintf(f));
            }
        }
        memcpy(o, t + half, (size_t)half * sizeof(float));
    }
    (void)prev;
    d->pend_n = out;
    v->prev_n = n;
    v->primed = 1;
    return 1;
}
static void vorbis_free(Vorbis *v) {
    if (!v) return;
    for (int i = 0; v->book && i < v->nbook; i++) { free(v->book[i].fast); free(v->book[i].code); free(v->book[i].sym); free(v->book[i].len); free(v->book[i].vq); }
    for (int w = 0; w < 2; w++) { free(v->win[w]); free(v->tw[w]); }
    free(v->book); free(v->fl); free(v->res); free(v->map); free(v->spec); free(v->over); free(v->tmp); free(v->cls); free(v->o.join);
    free(v);
}
static int vorbis_next(Dec *d) {
    Vorbis *v = d->v;
    const uint8_t *p;
    size_t n;
    int64_t g;
    int last;
    while (ogg_packet(&v->o, &p, &n, &g, &last)) {
        (void)vorbis_block(d, p, n);
        const int64_t before = v->gpos;
        if (before >= 0) v->gpos += d->pend_n;
        if (g >= 0) {
            if (before < 0) {                       /* the first page says where the sound begins */
                v->started = 1;
                v->gpos = g;
            } else if (last && v->gpos > g) {       /* the last one, where it ends */
                const int64_t cut = v->gpos - g;
                d->pend_n = cut >= d->pend_n ? 0 : d->pend_n - (int)cut;
                v->gpos = g;
            } else v->gpos = g;
        }
        if (d->pend_n > 0) return 1;
    }
    return 0;
}
/* the number of samples a packet will give, from its first bits only */
static int vorbis_size(const Vorbis *v, const uint8_t *p, size_t n) {
    LBits s = {p, n, 0};
    if (n == 0 || lb_get(&s, 1)) return 0;
    const int mode = (int)lb_get(&s, ilog((uint32_t)v->nmode - 1));
    return mode < v->nmode ? v->size[v->mode_block[mode]] : 0;
}
static int vorbis_open(Dec *d) {
    Vorbis *v = d->v = calloc(1, sizeof *v);
    const uint8_t *p;
    size_t n;
    int64_t g;
    int last;
    if (!v || !ogg_begin(&v->o, d->d, d->n, "\x01vorbis", 7) || !ogg_packet(&v->o, &p, &n, &g, &last) || n < 30 || memcmp(p, "\x01vorbis", 7) != 0) return 0;
    d->ch = p[11];
    d->rate = (int)(r32(p + 12) & 0x7fffffff);
    v->size[0] = 1 << (p[28] & 15);
    v->size[1] = 1 << (p[28] >> 4);
    if (r32(p + 7) != 0 || d->ch < 1 || d->ch > 8 || d->rate < 1 || v->size[0] < 64 || v->size[1] > 8192 || v->size[0] > v->size[1]) return 0;
    d->bits = 16;
    if (!ogg_packet(&v->o, &p, &n, &g, &last) || !ogg_packet(&v->o, &p, &n, &g, &last) || !vorbis_setup(d, v, p, n)) return 0;
    const size_t big = (size_t)v->size[1], ch = (size_t)d->ch;
    v->spec = calloc(ch * big / 2, sizeof(float));
    v->over = calloc(ch * big / 2, sizeof(float));
    v->tmp = calloc(big * 2, sizeof(float));
    v->cls = calloc(ch * big + 256, sizeof(int));
    for (int w = 0; w < 2; w++) {
        v->win[w] = malloc((size_t)v->size[w] / 2 * sizeof(float));
        v->tw[w] = malloc((size_t)v->size[w] * sizeof(float));
        if (!v->win[w] || !v->tw[w]) return 0;
    }
    if (!v->spec || !v->over || !v->tmp || !v->cls || !pend_room(d, v->size[1])) return 0;
    vorbis_tables(v);
    v->data_at = v->o.p.body + v->o.p.size;          /* sound begins on a page of its own */
    v->gpos = -1;
    v->o.seg = v->o.p.nseg;
    /* where the first sample is: the first page's position less what its packets give */
    Ogg look = v->o;
    look.join = NULL;
    look.join_cap = 0;
    int64_t sum = 0;
    int before = 0;
    v->first_g = 0;
    while (ogg_packet(&look, &p, &n, &g, &last)) {
        const int k = vorbis_size(v, p, n);
        if (k) { if (before) sum += before / 4 + k / 4; before = k; }
        if (g >= 0) { v->first_g = last || g < sum ? 0 : g - sum; break; }
    }
    free(look.join);
    int64_t end = 0;
    for (size_t at = d->n < 27 ? 0 : d->n - 27; at + 1 > v->data_at; at--) {
        Page q;
        if (d->d[at] == 'O' && page_at(d->d, d->n, at, &q) && r32(d->d + at + 14) == v->o.serial && q.granule >= 0) { end = q.granule; break; }
        if (at == 0) break;
    }
    d->total = end - v->first_g;
    if (d->total < 0) d->total = 0;
    return 1;
}
/* goes to the page before the one `to` is on, decodes from there and leaves out what comes too early */
static void vorbis_seek(Dec *d, int64_t to) {
    Vorbis *v = d->v;
    size_t start = v->data_at;
    if (to > 0) {
        size_t lo = v->data_at, hi = d->n;           /* the last page that ends before `to`, with one packet to spare */
        while (hi - lo > 1) {
            const size_t mid = lo + (hi - lo) / 2;
            size_t p = mid;
            Page q;
            while (p < hi && !(page_at(d->d, d->n, p, &q) && r32(d->d + p + 14) == v->o.serial && q.granule >= 0)) p++;
            if (p < hi && q.granule - v->first_g + v->size[1] <= to) lo = p;
            else hi = mid;
        }
        start = lo;
    }
    v->o.have = 0;
    v->o.at = start;
    v->primed = 0;
    v->gpos = -1;
    d->drop = 0;
    if (start != v->data_at) {
        const uint8_t *p;
        size_t n;
        int64_t g;
        int last;
        while (ogg_packet(&v->o, &p, &n, &g, &last)) {       /* the packets that end on this page only prepare; the page says where they end */
            (void)vorbis_block(d, p, n);
            if (g >= 0) { v->gpos = g; break; }
        }
        d->pend_n = d->pend_at = 0;
        v->started = 1;
        d->drop = to - (v->gpos - v->first_g);
    } else d->drop = to;
}
#include "snd_mp3.inc"

/* ---- all of them ---- */
static void blob_drop(Blob *b) { if (b && --b->refs == 0) { free(b->b); free(b); } }
static void dec_drop(Dec *d) {
    if (!d || --d->refs > 0) return;
    blob_drop(d->blob);
    vorbis_free(d->v);
    mp3_free(d->m);
    free(d->own);
    free(d->pend);
    free(d->fbuf);
    free(d);
}
static Dec *dec_try(Blob *b, DKind kind) {
    Dec *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->refs = 1;
    d->kind = (int)kind;
    d->blob = b;
    b->refs++;
    d->d = b->b;
    d->n = b->n;
    d->total = -1;
    const int ok = kind == D_WAV ? wav_open(d) : kind == D_VORBIS ? vorbis_open(d) : kind == D_MP3 ? mp3_open(d) : flac_open(d) || ogg_flac(d);
    if (ok) return d;
    dec_drop(d);
    return NULL;
}
static void dec_seek(Dec *d, int64_t to) {
    if (to < 0) to = 0;
    d->pend_at = d->pend_n = 0;
    d->drop = 0;
    d->eof = 0;
    d->pos = to;
    if (d->kind == D_FLAC && to > d->total) to = d->total;
    if (d->kind == D_WAV) {
        const int64_t left = (int64_t)(d->n - d->first) / ((d->wavfmt & 15) * d->ch);
        d->at = d->first + (size_t)((to < left ? to : left) * (d->wavfmt & 15) * d->ch);
    } else if (d->kind == D_FLAC) flac_seek(d, to);
    else if (d->kind == D_VORBIS) vorbis_seek(d, to);
    else mp3_seek(d, to);
}
/* whole frames into out, at most `bytes`; fewer only at the end, and eof is set when the file has no more */
static int dec_read(Dec *d, void *out, int bytes) {
    if (d->kind == D_WAV) {
        const int k = wav_read(d, out, bytes);
        if (k < bytes) d->eof = 1;
        d->pos += k / (d->bits / 8 * d->ch);
        return k;
    }
    int want = bytes / (2 * d->ch), got = 0;
    int16_t *o = out;
    while (got < want) {
        if (d->pend_at >= d->pend_n && !(d->kind == D_FLAC ? flac_next(d) : d->kind == D_VORBIS ? vorbis_next(d) : mp3_next(d))) { d->eof = 1; break; }
        int k = d->pend_n - d->pend_at;
        if (d->drop > 0) {
            const int skip = d->drop < k ? (int)d->drop : k;
            d->drop -= skip;
            d->pend_at += skip;
            continue;
        }
        if (k > want - got) k = want - got;
        if (d->kind == D_VORBIS && k > d->total - d->pos - got) {       /* where the last page says it ends, also when that is the first page too */
            k = d->total - d->pos - got > 0 ? (int)(d->total - d->pos - got) : 0;
            if (k == 0) { d->eof = 1; break; }
        }
        memcpy(o + (size_t)got * (size_t)d->ch, d->pend + (size_t)d->pend_at * (size_t)d->ch, (size_t)k * (size_t)d->ch * 2);
        d->pend_at += k;
        got += k;
    }
    d->pos += got;
    return got * 2 * d->ch;
}
