/* gfx, second part (included by lib_gfx.c): drawing with a transformation, transparency and blend modes.
 *
 * The integer calls above draw opaque or uniformly transparent pixels at integer places. The calls here take numbers of either kind,
 * carry them through the canvas' matrix, colour, line and blend settings and rasterise the result: a pixel belongs to a shape when its
 * centre does (or, for smooth lines and outline fonts, in proportion to the area covered). The top byte of a pixel is its alpha: 0 for
 * everything the integer calls draw, kept up to date here, and never looked at when a canvas is shown or saved as an opaque picture.
 * An image is a canvas too, with straight (not premultiplied) alpha. */
#include <math.h>

/* ---------------------------------------------------------------- */
/* blending                                                          */
/* ---------------------------------------------------------------- */

static inline uint32_t lane3(uint32_t r, uint32_t g, uint32_t b, uint32_t a) { return a << 24 | r << 16 | g << 8 | b; }
static inline uint32_t sat255(uint32_t v) { return v > 255 ? 255 : v; }
static uint32_t blend2(uint32_t d, uint32_t s, int mode) {
    const uint32_t sa = s >> 24, da = d >> 24;
    uint32_t sc[3] = {(s >> 16) & 255, (s >> 8) & 255, s & 255}, dc[3] = {(d >> 16) & 255, (d >> 8) & 255, d & 255};
    uint32_t oa = da;
    switch (mode) {
    case BL_ALPHA:
        for (int i = 0; i < 3; i++) dc[i] = div255r(sc[i] * sa + dc[i] * (255 - sa));
        oa = div255r(255 * sa + da * (255 - sa));
        break;
    case BL_ALPHA_PM:
        for (int i = 0; i < 3; i++) dc[i] = sat255(sc[i] + div255r(dc[i] * (255 - sa)));
        oa = sat255(sa + div255r(da * (255 - sa)));
        break;
    case BL_ADD: for (int i = 0; i < 3; i++) dc[i] = sat255(dc[i] + div255r(sc[i] * sa)); break;
    case BL_ADD_PM: for (int i = 0; i < 3; i++) dc[i] = sat255(dc[i] + sc[i]); break;
    case BL_SUB: for (int i = 0; i < 3; i++) { const uint32_t v = div255r(sc[i] * sa); dc[i] = dc[i] > v ? dc[i] - v : 0; } break;
    case BL_SUB_PM: for (int i = 0; i < 3; i++) dc[i] = dc[i] > sc[i] ? dc[i] - sc[i] : 0; break;
    case BL_MUL: for (int i = 0; i < 3; i++) dc[i] = div255r(dc[i] * sc[i]); oa = div255r(da * sa); break;
    case BL_REPLACE: for (int i = 0; i < 3; i++) dc[i] = div255r(sc[i] * sa); oa = sa; break;
    case BL_REPLACE_PM: return s;
    case BL_SCREEN: for (int i = 0; i < 3; i++) dc[i] = sat255(sc[i] + div255r(dc[i] * (255 - sc[i]))); oa = sat255(sa + div255r(da * (255 - sa))); break;
    case BL_SCREEN_AM: for (int i = 0; i < 3; i++) dc[i] = sat255(div255r(sc[i] * sa) + div255r(dc[i] * (255 - sc[i]))); oa = sat255(sa + div255r(da * (255 - sa))); break;
    case BL_LIGHTEN: for (int i = 0; i < 3; i++) dc[i] = dc[i] > sc[i] ? dc[i] : sc[i]; oa = da > sa ? da : sa; break;
    case BL_DARKEN: for (int i = 0; i < 3; i++) dc[i] = dc[i] < sc[i] ? dc[i] : sc[i]; oa = da < sa ? da : sa; break;
    default: break;
    }
    return lane3(dc[0], dc[1], dc[2], oa);
}

/* n pixels of one colour (straight alpha) */
static void span_fill2(uint32_t *d, uint32_t s, int64_t n, int mode) {
    const uint32_t a = s >> 24;
    int64_t i = 0;
    if (n <= 0) return;
    if (mode == BL_ALPHA) {
        if (a == 0) return;
        if (a == 255) { fill32(d, s, (size_t)n); return; }
#if defined(__SSE2__)
        {
            const __m128i zero = _mm_setzero_si128(), mul = _mm_set1_epi16((short)0x8081), ia = _mm_set1_epi16((short)(255 - a));
            const __m128i ca = _mm_mullo_epi16(_mm_unpacklo_epi8(_mm_set1_epi32((int)(s | 0xFF000000u)), zero), _mm_set1_epi16((short)a));
            const __m128i bias = _mm_add_epi16(ca, _mm_set1_epi16(127));
            for (; i + 4 <= n; i += 4) {
                const __m128i v = _mm_loadu_si128((const __m128i *)(const void *)&d[i]);
                __m128i lo = _mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(v, zero), ia), bias);
                __m128i hi = _mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(v, zero), ia), bias);
                lo = _mm_srli_epi16(_mm_mulhi_epu16(lo, mul), 7);
                hi = _mm_srli_epi16(_mm_mulhi_epu16(hi, mul), 7);
                _mm_storeu_si128((__m128i *)(void *)&d[i], _mm_packus_epi16(lo, hi));
            }
        }
#endif
    }
    for (; i < n; i++) d[i] = blend2(d[i], s, mode);
}
/* n pixels, each with its own colour and alpha */
static void span_src2(uint32_t *d, const uint32_t *s, int64_t n, int mode) {
    int64_t i = 0;
    if (mode == BL_ALPHA) {
#if defined(__SSE2__)
        const __m128i zero = _mm_setzero_si128(), mul = _mm_set1_epi16((short)0x8081), top = _mm_set1_epi32((int)0xFF000000u);
        const __m128i full = _mm_set1_epi16(255), half = _mm_set1_epi16(127);
        for (; i + 4 <= n; i += 4) {
            const __m128i vs = _mm_loadu_si128((const __m128i *)(const void *)&s[i]);
            const __m128i al = _mm_and_si128(vs, top);
            __m128i vd, so, slo, shi, alo, ahi, lo, hi;
            if (_mm_movemask_epi8(_mm_cmpeq_epi32(al, zero)) == 0xFFFF) continue;
            if (_mm_movemask_epi8(_mm_cmpeq_epi32(al, top)) == 0xFFFF) { _mm_storeu_si128((__m128i *)(void *)&d[i], vs); continue; }
            vd = _mm_loadu_si128((const __m128i *)(const void *)&d[i]);
            so = _mm_or_si128(vs, top);
            slo = _mm_unpacklo_epi8(vs, zero); shi = _mm_unpackhi_epi8(vs, zero);
            alo = _mm_shufflehi_epi16(_mm_shufflelo_epi16(slo, 0xFF), 0xFF);
            ahi = _mm_shufflehi_epi16(_mm_shufflelo_epi16(shi, 0xFF), 0xFF);
            lo = _mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(so, zero), alo), _mm_mullo_epi16(_mm_unpacklo_epi8(vd, zero), _mm_sub_epi16(full, alo)));
            hi = _mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(so, zero), ahi), _mm_mullo_epi16(_mm_unpackhi_epi8(vd, zero), _mm_sub_epi16(full, ahi)));
            lo = _mm_srli_epi16(_mm_mulhi_epu16(_mm_add_epi16(lo, half), mul), 7);
            hi = _mm_srli_epi16(_mm_mulhi_epu16(_mm_add_epi16(hi, half), mul), 7);
            _mm_storeu_si128((__m128i *)(void *)&d[i], _mm_packus_epi16(lo, hi));
        }
#endif
        for (; i < n; i++) {
            const uint32_t a = s[i] >> 24;
            if (a == 255) d[i] = s[i];
            else if (a != 0) d[i] = blend2(d[i], s[i], BL_ALPHA);
        }
        return;
    }
    for (; i < n; i++) d[i] = blend2(d[i], s[i], mode);
}
/* the colour with its alpha scaled by a coverage 0..255; modes that ignore alpha scale the colour too */
static inline uint32_t with_cov(uint32_t s, uint32_t cov, int mode) {
    uint32_t a = div255r((s >> 24) * cov);
    if (mode == BL_ALPHA_PM || mode == BL_ADD_PM || mode == BL_SUB_PM || mode == BL_SCREEN || mode == BL_LIGHTEN || mode == BL_REPLACE_PM)
        return lane3(div255r(((s >> 16) & 255) * cov), div255r(((s >> 8) & 255) * cov), div255r((s & 255) * cov), a);
    return a << 24 | (s & 0xFFFFFFu);
}

/* ---------------------------------------------------------------- */
/* paths                                                             */
/* ---------------------------------------------------------------- */
static inline int64_t i_sat(double r) { return r > 9e18 ? INT64_MAX / 2 : r < -9e18 ? INT64_MIN / 2 : isnan(r) ? 0 : (int64_t)r; }
static inline int64_t i_floor(double v) { return i_sat(floor(v)); }
static inline int64_t i_ceil(double v) { return i_sat(ceil(v)); }
static inline int64_t step2(int64_t v, int64_t d) { return (int64_t)((uint64_t)v + (uint64_t)d); }   /* may wrap: the result is clamped */
typedef struct Pt2 { double x, y; } Pt2;
typedef struct Edge2 { double x0, y0, x1, y1, k; int dir; } Edge2;   /* y0 < y1; k = dx / dy; dir: +1 when the contour runs down */
typedef struct Path2 {
    Edge2 *e; size_t n, cap;
    Pt2 *p; size_t np, pcap;          /* points of a shape being put together, in the caller's coordinates */
    double *cross; size_t ccap;       /* crossings of one row (x, direction) */
    float *cov; size_t vcap;          /* coverage of one row */
    uint32_t *row; size_t rcap;       /* pixels of one row of an image */
    int oom;
} Path2;
static _Thread_local Path2 g_path;

static int grow(void *pp, size_t *cap, size_t need, size_t size) {
    void *cur, *q;
    size_t nc = *cap ? *cap : 64;
    if (need <= *cap) return 1;
    while (nc < need) nc *= 2;
    memcpy(&cur, pp, sizeof cur);
    q = realloc(cur, nc * size);
    if (!q) { g_path.oom = 1; return 0; }
    memcpy(pp, &q, sizeof q);
    *cap = nc;
    return 1;
}
static void pt_add(double x, double y) {
    Path2 *P = &g_path;
    if (!grow(&P->p, &P->pcap, P->np + 1, sizeof *P->p)) return;
    P->p[P->np].x = x; P->p[P->np].y = y;
    P->np++;
}
static inline double lim2(double v) { return v > 1e7 ? 1e7 : v < -1e7 ? -1e7 : isnan(v) ? 0.0 : v; }   /* far outside any canvas; not a number: 0 */
/* one closed contour through the canvas' matrix */
static void contour(const Canvas *c, const Pt2 *p, size_t n, int force_dir) {
    Path2 *P = &g_path;
    const double *m = c->m;
    double area = 0.0;
    int flip = 0;
    if (n < 2 || !grow(&P->e, &P->cap, P->n + n, sizeof *P->e)) return;
    if (force_dir) {   /* pieces of one stroke must all turn the same way, so that they add up */
        for (size_t i = 0; i < n; i++) { const Pt2 *a = &p[i], *b = &p[(i + 1) % n]; area += a->x * b->y - b->x * a->y; }
        flip = area < 0.0;
    }
    for (size_t i = 0; i < n; i++) {
        const Pt2 *a = &p[i], *b = &p[(i + 1) % n];
        double ax = lim2(m[0] * a->x + m[2] * a->y + m[4]), ay = lim2(m[1] * a->x + m[3] * a->y + m[5]);
        double bx = lim2(m[0] * b->x + m[2] * b->y + m[4]), by = lim2(m[1] * b->x + m[3] * b->y + m[5]);
        Edge2 *e;
        int dir = flip ? -1 : 1;
        if (!(ay < by) && !(by < ay)) continue;
        if (by < ay) { double t = ax; ax = bx; bx = t; t = ay; ay = by; by = t; dir = -dir; }
        e = &P->e[P->n++];
        e->x0 = ax; e->y0 = ay; e->x1 = bx; e->y1 = by; e->k = (bx - ax) / (by - ay); e->dir = dir;
    }
}
/* where an edge is at height y (y0 <= y <= y1): never outside its ends, however flat it is */
static inline double edge_x(const Edge2 *e, double y) {
    const double lo = e->x0 < e->x1 ? e->x0 : e->x1, hi = e->x0 < e->x1 ? e->x1 : e->x0, v = e->x0 + (y - e->y0) * e->k;
    return v >= lo ? (v <= hi ? v : hi) : lo;
}
static int edge_cmp(const void *a, const void *b) {
    const double x = ((const Edge2 *)a)->y0, y = ((const Edge2 *)b)->y0;
    return x < y ? -1 : x > y;
}
/* fill what the contours enclose: rule 1 = non-zero winding, 0 = even-odd. aa: by area covered */
static void path_fill(Canvas *c, uint32_t col, int rule, int aa) {
    Path2 *P = &g_path;
    const size_t n = P->n;
    double ymax = -1e30;
    size_t first = 0;
    int64_t y0, y1;
    P->n = 0;
    if (n == 0 || P->oom || c->cx0 >= c->cx1 || c->cy0 >= c->cy1) return;
    if (n > 2) qsort(P->e, n, sizeof *P->e, edge_cmp);
    else if (n == 2 && P->e[1].y0 < P->e[0].y0) { Edge2 t = P->e[0]; P->e[0] = P->e[1]; P->e[1] = t; }
    for (size_t i = 0; i < n; i++) if (P->e[i].y1 > ymax) ymax = P->e[i].y1;
    y0 = i_floor(P->e[0].y0); y1 = i_ceil(ymax);
    if (y0 < c->cy0) y0 = c->cy0;
    if (y1 > c->cy1) y1 = c->cy1;
    if (!grow(&P->cross, &P->ccap, 2 * n + 2, sizeof *P->cross)) return;
    if (aa && !grow(&P->cov, &P->vcap, (size_t)(c->cx1 - c->cx0) + 3, sizeof *P->cov)) return;
    if (aa) memset(P->cov, 0, ((size_t)(c->cx1 - c->cx0) + 3) * sizeof *P->cov);
    for (int64_t y = y0; y < y1; y++) {
        uint32_t *row = &c->px[(size_t)y * (size_t)c->w];
        while (first < n && P->e[first].y1 <= (double)y) first++;   /* finished edges at the front */
        if (!aa) {
            const double yc = (double)y + 0.5;
            size_t k = 0;
            for (size_t i = first; i < n && P->e[i].y0 <= yc; i++) {
                const Edge2 *e = &P->e[i];
                double x;
                size_t j;
                if (yc >= e->y1) continue;
                x = edge_x(e, yc);
                for (j = k; j > 0 && P->cross[2 * (j - 1)] > x; j--) { P->cross[2 * j] = P->cross[2 * j - 2]; P->cross[2 * j + 1] = P->cross[2 * j - 1]; }
                P->cross[2 * j] = x; P->cross[2 * j + 1] = e->dir;
                k++;
            }
            for (size_t i = 0; i + 1 < k;) {
                double a = P->cross[2 * i], b;
                int64_t xa, xb;
                if (rule) {
                    double w = P->cross[2 * i + 1];
                    size_t j = i + 1;
                    while (j < k) { w += P->cross[2 * j + 1]; if (w > -0.5 && w < 0.5) break; j++; }
                    if (j >= k) break;
                    b = P->cross[2 * j];
                    i = j + 1;
                } else { b = P->cross[2 * i + 2]; i += 2; }
                xa = i_ceil(a - 0.5); xb = i_ceil(b - 0.5);
                if (xa < c->cx0) xa = c->cx0;
                if (xb > c->cx1) xb = c->cx1;
                if (xa < xb) span_fill2(&row[xa], col, xb - xa, c->blend);
            }
        } else {   /* signed area of every edge in this row, summed from the left (as font rasterisers do) */
            float *cov = P->cov;
            const double lo = c->cx0, hi = c->cx1;
            int64_t minx = c->cx1, maxx = c->cx0 - 1;
            double acc = 0.0;
            for (size_t i = first; i < n && P->e[i].y0 < (double)(y + 1); i++) {
                const Edge2 *e = &P->e[i];
                double ya = e->y0 > (double)y ? e->y0 : (double)y, yb = e->y1 < (double)(y + 1) ? e->y1 : (double)(y + 1);
                double xa, xb, h, l, r;
                int64_t il, ir;
                if (ya >= yb) continue;
                xa = edge_x(e, ya); xb = edge_x(e, yb);
                h = (yb - ya) * e->dir;
                l = xa < xb ? xa : xb; r = xa < xb ? xb : xa;
                if (l < lo) l = lo;
                if (r < lo) r = lo;
                if (l > hi) l = hi;
                if (r > hi) r = hi;
                il = i_floor(l); ir = i_floor(r);
                if (il < minx) minx = il;
                if (ir + 1 > maxx) maxx = ir + 1;
                if (il == ir) {
                    const double f = (l + r) * 0.5 - (double)il;   /* the part of the cell left of the edge */
                    cov[il - c->cx0] += (float)(h * (1.0 - f));
                    cov[il - c->cx0 + 1] += (float)(h * f);
                } else {
                    const double inv = h / (r - l);
                    for (int64_t x = il; x <= ir; x++) {
                        const double a = (double)x > l ? (double)x : l, b = (double)(x + 1) < r ? (double)(x + 1) : r;
                        const double dh = inv * (b - a), f = (a + b) * 0.5 - (double)x;
                        cov[x - c->cx0] += (float)(dh * (1.0 - f));
                        cov[x - c->cx0 + 1] += (float)(dh * f);
                    }
                }
            }
            for (int64_t x = minx; x <= maxx && x <= c->cx1 + 1; x++) {
                double v;
                uint32_t q;
                acc += (double)cov[x - c->cx0];
                cov[x - c->cx0] = 0.0f;
                if (x >= c->cx1) continue;
                v = acc < 0.0 ? -acc : acc;
                q = v >= 1.0 ? 255 : (uint32_t)(v * 255.0 + 0.5);
                if (q == 255 && x < maxx) {   /* a run of fully covered pixels */
                    int64_t e = x + 1;
                    while (e < maxx && e < c->cx1 && cov[e - c->cx0] > -1e-6f && cov[e - c->cx0] < 1e-6f) { cov[e - c->cx0] = 0.0f; e++; }
                    span_fill2(&row[x], col, e - x, c->blend);
                    x = e - 1;
                } else if (q != 0) row[x] = blend2(row[x], with_cov(col, q, c->blend), c->blend);
            }
        }
    }
}
/* the outline of a run of points as polygons: one quadrilateral a segment and one piece a joint */
static void path_stroke(const Canvas *c, const Pt2 *p, size_t n, double width, int closed, int join) {
    const double hw = width * 0.5;
    size_t segs;
    if (n >= 2 && closed && fabs(p[0].x - p[n - 1].x) < 1e-9 && fabs(p[0].y - p[n - 1].y) < 1e-9) n--;
    if (n < 2) return;
    segs = closed && n > 2 ? n : n - 1;
    for (size_t i = 0; i < segs; i++) {
        const Pt2 a = p[i], b = p[(i + 1) % n];
        double dx = b.x - a.x, dy = b.y - a.y, len = sqrt(dx * dx + dy * dy), nx, ny;
        Pt2 q[5];
        if (len < 1e-12) continue;
        nx = -dy / len * hw; ny = dx / len * hw;
        q[0].x = a.x + nx; q[0].y = a.y + ny; q[1].x = b.x + nx; q[1].y = b.y + ny;
        q[2].x = b.x - nx; q[2].y = b.y - ny; q[3].x = a.x - nx; q[3].y = a.y - ny;
        contour(c, q, 4, 1);
        if (join != 0 && (i + 1 < segs || (closed && n > 2))) {
            const Pt2 d = p[(i + 2) % n];
            double ex = d.x - b.x, ey = d.y - b.y, el = sqrt(ex * ex + ey * ey), mx, my, cr, s;
            if (el < 1e-12) continue;
            mx = -ey / el * hw; my = ex / el * hw;
            cr = dx * ey - dy * ex;                     /* which side the gap is on */
            if (fabs(cr) < 1e-9 * len * el) continue;
            s = cr > 0.0 ? -1.0 : 1.0;
            q[0] = b;
            q[1].x = b.x + s * nx; q[1].y = b.y + s * ny;
            q[2].x = b.x + s * mx; q[2].y = b.y + s * my;
            if (join == 2) {
                const double tx = nx + mx, ty = ny + my, tl = tx * tx + ty * ty;   /* the miter's tip: along the sum of the normals */
                if (tl > hw * hw * 0.16) {
                    const double f = 2.0 * hw * hw / tl;
                    q[3] = q[2];
                    q[2].x = b.x + s * tx * f; q[2].y = b.y + s * ty * f;
                    contour(c, q, 4, 1);
                    continue;
                }
            }
            contour(c, q, 3, 1);
        }
    }
}

/* ---------------------------------------------------------------- */
/* images                                                            */
/* ---------------------------------------------------------------- */
static inline uint32_t tint2(uint32_t s, uint32_t t) {
    return lane3(div255r(((s >> 16) & 255) * ((t >> 16) & 255)), div255r(((s >> 8) & 255) * ((t >> 8) & 255)), div255r((s & 255) * (t & 255)), div255r((s >> 24) * (t >> 24)));
}
static inline uint32_t mix4(uint32_t p, uint32_t q, uint32_t r, uint32_t s, uint32_t fx, uint32_t fy) {   /* fx, fy in 0..256 */
    const uint32_t w11 = fx * fy, w10 = fx * 256 - w11, w01 = fy * 256 - w11, w00 = 65536 - w11 - w10 - w01;
    uint32_t o = 0;
    for (int sh = 0; sh < 32; sh += 8)
        o |= (uint32_t)(((uint64_t)((p >> sh) & 255) * w00 + (uint64_t)((q >> sh) & 255) * w10 + (uint64_t)((r >> sh) & 255) * w01 + (uint64_t)((s >> sh) & 255) * w11 + 32768) >> 16) << sh;
    return o;
}
/* interpolating straight alpha: a transparent neighbour lends its transparency, not its colour */
static uint32_t sample_lin(const Canvas *s, double u, double v) {
    const double uu = u - 0.5, vv = v - 0.5, fu = floor(uu), fv = floor(vv);
    const uint32_t fx = (uint32_t)((uu - fu) * 256.0 + 0.5), fy = (uint32_t)((vv - fv) * 256.0 + 0.5);
    int64_t x0 = (int64_t)fu, y0 = (int64_t)fv, x1 = x0 + 1, y1 = y0 + 1;
    uint32_t p, q, r, t;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x0 >= s->w) x0 = s->w - 1;
    if (x1 >= s->w) x1 = s->w - 1;
    if (y0 >= s->h) y0 = s->h - 1;
    if (y1 >= s->h) y1 = s->h - 1;
    p = s->px[(size_t)y0 * (size_t)s->w + (size_t)x0]; q = s->px[(size_t)y0 * (size_t)s->w + (size_t)x1];
    r = s->px[(size_t)y1 * (size_t)s->w + (size_t)x0]; t = s->px[(size_t)y1 * (size_t)s->w + (size_t)x1];
    if (p == q && p == r && p == t) return p;
    return mix4(p, q, r, t, fx, fy);
}
/* the part [qx, qx + qw) x [qy, qy + qh) of s, whose top left corner the matrix t puts somewhere on c; coloured by col */
static void image2(Canvas *c, const Canvas *s, const double *t, double qx, double qy, double qw, double qh, uint32_t col, int linear) {
    const double det = t[0] * t[3] - t[1] * t[2];
    double bx0 = 1e30, by0 = 1e30, bx1 = -1e30, by1 = -1e30, ia, ib, ic, id;
    int64_t x0, x1, y0, y1;
    const int plain = col == 0xFFFFFFFFu;
    Path2 *P = &g_path;
    if (!(fabs(det) > 1e-12) || !(qw > 0.0) || !(qh > 0.0) || (col >> 24) == 0) return;
    for (int i = 0; i < 4; i++) {
        const double x = (i & 1) ? qw : 0.0, y = (i & 2) ? qh : 0.0;
        const double X = t[0] * x + t[2] * y + t[4], Y = t[1] * x + t[3] * y + t[5];
        if (X < bx0) bx0 = X;
        if (X > bx1) bx1 = X;
        if (Y < by0) by0 = Y;
        if (Y > by1) by1 = Y;
    }
    bx0 = lim2(bx0); by0 = lim2(by0); bx1 = lim2(bx1); by1 = lim2(by1);
    x0 = i_ceil(bx0 - 0.5); x1 = i_ceil(bx1 - 0.5); y0 = i_ceil(by0 - 0.5); y1 = i_ceil(by1 - 0.5);
    if (x0 < c->cx0) x0 = c->cx0;
    if (y0 < c->cy0) y0 = c->cy0;
    if (x1 > c->cx1) x1 = c->cx1;
    if (y1 > c->cy1) y1 = c->cy1;
    if (x0 >= x1 || y0 >= y1 || !grow(&P->row, &P->rcap, (size_t)(x1 - x0), sizeof *P->row)) return;
    ia = t[3] / det; ic = -t[2] / det; ib = -t[1] / det; id = t[0] / det;   /* the inverse: u = ia X + ic Y, v = ib X + id Y */
    {   /* unscaled at a whole-pixel place: rows are copied as they are */
        const double ox = t[4] - qx, oy = t[5] - qy;
        if (fabs(ox) < 1e7 && fabs(oy) < 1e7 && sp_feq(t[0], 1.0) && sp_feq(t[3], 1.0) && sp_feq(t[1], 0.0) && sp_feq(t[2], 0.0) && sp_feq(ox, floor(ox)) && sp_feq(oy, floor(oy)) &&
            sp_feq(qx, floor(qx)) && sp_feq(qy, floor(qy))) {
            const int64_t dx = (int64_t)ox, dy = (int64_t)oy;
            if (x0 < dx) x0 = dx;
            if (y0 < dy) y0 = dy;
            if (x1 > dx + s->w) x1 = dx + s->w;
            if (y1 > dy + s->h) y1 = dy + s->h;
            if (x0 >= x1) return;
            for (int64_t y = y0; y < y1; y++) {
                const uint32_t *q = &s->px[(size_t)(y - dy) * (size_t)s->w + (size_t)(x0 - dx)];
                if (!plain || s == c) { for (int64_t i = 0; i < x1 - x0; i++) P->row[i] = plain ? q[i] : tint2(q[i], col); q = P->row; }
                span_src2(&c->px[(size_t)y * (size_t)c->w + (size_t)x0], q, x1 - x0, c->blend);
            }
            return;
        }
    }
    for (int64_t y = y0; y < y1; y++) {
        const double Y = (double)y + 0.5 - t[5];
        const double u0 = ia * (0.5 - t[4]) + ic * Y, v0 = ib * (0.5 - t[4]) + id * Y;   /* at column 0 */
        double lo = (double)x0, hi = (double)x1 - 1.0;
        int64_t xa, xb, n;
        /* 0 <= u0 + ia x < qw and 0 <= v0 + ib x < qh */
        const double off[2] = {u0, v0}, k[2] = {ia, ib}, lim[2] = {qw, qh};
        int out = 0;
        for (int e = 0; e < 2; e++) {
            if (fabs(k[e]) < 1e-15) { if (off[e] < 0.0 || off[e] >= lim[e]) out = 1; }
            else {
                double p = -off[e] / k[e], q = (lim[e] - off[e]) / k[e];
                if (p > q) { const double w = p; p = q; q = w; }
                if (p > lo) lo = p;
                if (q < hi) hi = q;
            }
        }
        if (out || lo > hi) continue;
        xa = i_ceil(lim2(lo) - 1e-9); xb = i_floor(lim2(hi) + 1e-9) + 1;
        if (xa < x0) xa = x0;
        if (xb > x1) xb = x1;
        n = xb - xa;
        if (n <= 0) continue;
        if (linear) {
            double u = qx + u0 + ia * (double)xa, v = qy + v0 + ib * (double)xa;
            for (int64_t i = 0; i < n; i++, u += ia, v += ib) P->row[i] = sample_lin(s, lim2(u), lim2(v));
        } else {   /* nearest: 32.32 fixed point; the ends are held inside the part */
            const double umax = lim2(qx + qw), vmax = lim2(qy + qh);
            const int64_t uhi = (umax > s->w ? s->w : i_ceil(umax)) - 1, vhi = (vmax > s->h ? s->h : i_ceil(vmax)) - 1;
            const int64_t ulo = qx < 0.0 ? 0 : i_floor(lim2(qx)), vlo = qy < 0.0 ? 0 : i_floor(lim2(qy));
            int64_t u = i_floor(lim2(qx + u0 + ia * (double)xa) * 4294967296.0), v = i_floor(lim2(qy + v0 + ib * (double)xa) * 4294967296.0);
            const int64_t du = (int64_t)(lim2(ia) * 4294967296.0), dv = (int64_t)(lim2(ib) * 4294967296.0);
            if (uhi < ulo || vhi < vlo) continue;
            if (dv == 0) {
                int64_t sy = v >> 32;
                const uint32_t *q;
                sy = sy < vlo ? vlo : sy > vhi ? vhi : sy;
                q = &s->px[(size_t)sy * (size_t)s->w];
                for (int64_t i = 0; i < n; i++, u = step2(u, du)) { int64_t sx = u >> 32; sx = sx < ulo ? ulo : sx > uhi ? uhi : sx; P->row[i] = q[sx]; }
            } else {
                for (int64_t i = 0; i < n; i++, u = step2(u, du), v = step2(v, dv)) {
                    int64_t sx = u >> 32, sy = v >> 32;
                    sx = sx < ulo ? ulo : sx > uhi ? uhi : sx;
                    sy = sy < vlo ? vlo : sy > vhi ? vhi : sy;
                    P->row[i] = s->px[(size_t)sy * (size_t)s->w + (size_t)sx];
                }
            }
        }
        if (!plain) for (int64_t i = 0; i < n; i++) P->row[i] = tint2(P->row[i], col);
        span_src2(&c->px[(size_t)y * (size_t)c->w + (size_t)xa], P->row, n, c->blend);
    }
}
/* love-style placement: out = m * translate(x, y) * rotate(r) * scale(sx, sy) * shear(kx, ky) * translate(-ox, -oy) */
static void place2(const double *m, const double *a, double *out) {
    const double cs = sp_feq(a[2], 0.0) ? 1.0 : cos(a[2]), sn = sp_feq(a[2], 0.0) ? 0.0 : sin(a[2]), sx = a[3], sy = a[4], ox = a[5], oy = a[6], kx = a[7], ky = a[8];
    const double l0 = cs * sx - ky * sn * sy, l1 = sn * sx + ky * cs * sy, l2 = kx * cs * sx - sn * sy, l3 = kx * sn * sx + cs * sy;
    const double l4 = a[0] - ox * l0 - oy * l2, l5 = a[1] - ox * l1 - oy * l3;
    out[0] = m[0] * l0 + m[2] * l1; out[1] = m[1] * l0 + m[3] * l1;
    out[2] = m[0] * l2 + m[2] * l3; out[3] = m[1] * l2 + m[3] * l3;
    out[4] = m[0] * l4 + m[2] * l5 + m[4]; out[5] = m[1] * l4 + m[3] * l5 + m[5];
}

/* ---------------------------------------------------------------- */
/* methods                                                           */
/* ---------------------------------------------------------------- */
static int a_num(VM *vm, SpValue v, const char *what, double *out) {
    if (v.type == T_INT) *out = (double)v.as.i;
    else if (v.type == T_FLOAT) *out = v.as.f;
    else if (!vm->lua || !lua_number(v, out)) return vm_set_error(vm, E_TYPE, "%s must be a number, not %s", what, type_name(v));
    if (!isfinite(*out)) return vm_set_error(vm, E_VALUE, "%s must be a finite number", what);
    return 0;
}
static int oom2(VM *vm) {
    if (!g_path.oom) return 0;
    g_path.oom = 0;
    return vm_set_error(vm, E_MEMORY, "out of memory");
}
static uint32_t unit255(double v) { return v <= 0.0 ? 0 : v >= 1.0 ? 255 : (uint32_t)(v * 255.0 + 0.5); }
static int a_rgba(VM *vm, SpValue *argv, uint32_t *out) {
    double v[4];
    for (int i = 0; i < 4; i++) if (a_num(vm, argv[i], "colour component", &v[i])) return 1;
    *out = lane3(unit255(v[0]), unit255(v[1]), unit255(v[2]), unit255(v[3]));
    return 0;
}
void canvas_tint(Canvas *c, const double *v) { c->col = lane3(unit255(v[0]), unit255(v[1]), unit255(v[2]), unit255(v[3])); }
/* set_color(r, g, b, a): 0..1 each, for the calls of this part */
static int cm_set_color(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; (void)ret; SELF(); return a_rgba(vm, argv + 1, &c->col); }
static int cm_clear_rgba(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    SELF();
    uint32_t v;
    if (a_rgba(vm, argv + 1, &v)) return 1;
    fill32(c->px, v, (size_t)c->w * (size_t)c->h);
    return 0;
}
static int cm_set_matrix(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    SELF();
    double m[6];
    for (int i = 0; i < 6; i++) if (a_num(vm, argv[1 + i], "matrix element", &m[i])) return 1;
    memcpy(c->m, m, sizeof m);
    return 0;
}
const char *const blend_names[BL_COUNT] = {"alpha", "alpha_pm", "add", "add_pm", "subtract", "subtract_pm", "multiply", "replace", "replace_pm", "screen", "lighten", "darken", "screen_am"};
static int cm_set_blend(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    SELF();
    if (argv[1].type == T_STRING)
        for (int i = 0; i < BL_COUNT; i++) if (strcmp(AS_STR(argv[1])->dp, blend_names[i]) == 0) { c->blend = i; return 0; }
    return vm_set_error(vm, E_VALUE, "unknown blend mode");
}
/* set_line(width, join: 0 none, 1 bevel, 2 miter, smooth) */
static int cm_set_line(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    SELF();
    double w;
    int64_t j = 0;
    if (a_num(vm, argv[1], "width", &w) || a_int(vm, argv[2], "join", &j)) return 1;
    c->lw = w < 0.0 ? 0.0 : w;
    c->join = j == 1 ? 1 : j == 2 ? 2 : 0;
    c->smooth = sp_truthy(argv[3]);
    return 0;
}
static int cm_set_linear(VM *vm, int argc, SpValue *argv, SpValue *ret) { 
    (void)argc; (void)ret;
    PEEK(0); if (c->gpu) canvas_sync(c, 2);
    c->linear = sp_truthy(argv[1]);
    c->samp.min = c->samp.mag = c->linear ? 0 : 1;
    return 0;
}
int sampler_args(VM *vm, SpValue *argv, Sampler *out) {
    int64_t v[7] = {0};
    double bias = 0.0;
    for (int i = 0; i < 7; i++) if (a_int(vm, argv[i], "sampler setting", &v[i])) return 1;
    if (a_num(vm, argv[7], "bias", &bias)) return 1;
    *out = (Sampler){(uint8_t)(v[0] & 1), (uint8_t)(v[1] & 1), (uint8_t)(v[2] & 3), {(uint8_t)(v[3] & 3), (uint8_t)(v[4] & 3), (uint8_t)(v[5] & 3)}, (uint8_t)(v[6] & 15), (float)bias};
    return 0;
}
/* set_sampler(min, mag, mip, wrap x, wrap y, wrap z, compare, bias): how this canvas is read as a texture (image() looks at the filter only) */
static int cm_set_sampler(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    PEEK(0); if (c->gpu) canvas_sync(c, 2);
    if (sampler_args(vm, argv + 1, &c->samp)) return 1;
    c->linear = c->samp.mag == 0;
    return 0;
}

static void points_done(Canvas *c, int fill, int closed) {
    Path2 *P = &g_path;
    P->n = 0;
    if (!P->oom) {
        if (fill) { contour(c, P->p, P->np, 0); path_fill(c, c->col, 0, 0); }
        else { path_stroke(c, P->p, P->np, c->lw, closed, c->join); path_fill(c, c->col, 1, c->smooth); }
    }
    P->np = 0;
}
/* poly(fill, points [x, y, ...], closed) */
static int cm_poly(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    SELF();
    const SArray *a;
    if (argv[2].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "points must be an array of numbers, not %s", type_name(argv[2]));
    a = AS_ARRAY(argv[2]);
    if (a->len > 2000000) return vm_set_error(vm, E_VALUE, "too many points");
    g_path.np = 0;
    for (int64_t i = 0; i + 1 < a->len; i += 2) {
        double x, y;
        if (a_num(vm, array_get(a, i), "coordinate", &x) || a_num(vm, array_get(a, i + 1), "coordinate", &y)) { g_path.np = 0; return 1; }
        pt_add(x, y);
    }
    points_done(c, sp_truthy(argv[1]), sp_truthy(argv[3]));
    return oom2(vm);
}
static void arc_pts(double cx, double cy, double rx, double ry, double a0, double a1, int n) {
    for (int i = 0; i <= n; i++) { const double t = a0 + (a1 - a0) * i / n; pt_add(cx + rx * cos(t), cy + ry * sin(t)); }
}
static int arc_steps(const Canvas *c, double r, double part) {   /* so that a chord stays within about a tenth of a pixel of the arc */
    const double *m = c->m, s = sqrt(fabs(m[0] * m[3] - m[1] * m[2]));
    double n = ceil(part * 3.6 * sqrt(fabs(r) * (s > 0.01 ? s : 0.01)) * 2.0);
    return n < 4.0 ? 4 : n > 720.0 ? 720 : (int)n;
}
/* shape(fill, kind, a, b, c, d, e, f): kind 0 = rectangle x, y, w, h, corner radii rx, ry; 1 = ellipse cx, cy, rx, ry;
 * 2 = arc cx, cy, r, from, to, form (0 pie, 1 open, 2 closed by a chord) */
static int cm_shape(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    SELF();
    const double pi = 3.14159265358979323846;
    const int fill = sp_truthy(argv[1]);
    int64_t kind = 0;
    double v[6];
    if (a_int(vm, argv[2], "kind", &kind)) return 1;
    for (int i = 0; i < 6; i++) if (a_num(vm, argv[3 + i], "argument", &v[i])) return 1;
    g_path.np = 0;
    if (kind == 0) {
        const double x = v[0], y = v[1], w = v[2], h = v[3];
        double rx = fabs(v[4]), ry = fabs(v[5]);
        if (rx <= 0.0 || ry <= 0.0) {
            if (fill && sp_feq(c->m[1], 0.0) && sp_feq(c->m[2], 0.0)) {   /* upright: spans at once */
                double xa = lim2(c->m[0] * x + c->m[4]), xb = lim2(c->m[0] * (x + w) + c->m[4]), ya = lim2(c->m[3] * y + c->m[5]), yb = lim2(c->m[3] * (y + h) + c->m[5]);
                int64_t x0, x1, y0, y1;
                if (xa > xb) { const double t = xa; xa = xb; xb = t; }
                if (ya > yb) { const double t = ya; ya = yb; yb = t; }
                x0 = i_ceil(xa - 0.5); x1 = i_ceil(xb - 0.5); y0 = i_ceil(ya - 0.5); y1 = i_ceil(yb - 0.5);
                if (x0 < c->cx0) x0 = c->cx0;
                if (y0 < c->cy0) y0 = c->cy0;
                if (x1 > c->cx1) x1 = c->cx1;
                if (y1 > c->cy1) y1 = c->cy1;
                for (int64_t yy = y0; yy < y1; yy++) span_fill2(&c->px[(size_t)yy * (size_t)c->w + (size_t)x0], c->col, x1 - x0, c->blend);
                return 0;
            }
            pt_add(x, y); pt_add(x + w, y); pt_add(x + w, y + h); pt_add(x, y + h);
        } else {
            int n;
            if (rx > fabs(w) * 0.5) rx = fabs(w) * 0.5;
            if (ry > fabs(h) * 0.5) ry = fabs(h) * 0.5;
            n = arc_steps(c, rx > ry ? rx : ry, 0.25);
            arc_pts(x + rx, y + ry, rx, ry, pi, 1.5 * pi, n);
            arc_pts(x + w - rx, y + ry, rx, ry, 1.5 * pi, 2.0 * pi, n);
            arc_pts(x + w - rx, y + h - ry, rx, ry, 0.0, 0.5 * pi, n);
            arc_pts(x + rx, y + h - ry, rx, ry, 0.5 * pi, pi, n);
        }
        points_done(c, fill, 1);
    } else if (kind == 1) {
        arc_pts(v[0], v[1], v[2], v[3], 0.0, 2.0 * pi, arc_steps(c, fabs(v[2]) > fabs(v[3]) ? v[2] : v[3], 1.0));
        points_done(c, fill, 1);
    } else if (kind == 2) {
        double span = v[4] - v[3];
        const int form = v[5] > 0.5 && v[5] < 2.5 ? (int)v[5] : 0;
        if (span > 2.0 * pi) span = 2.0 * pi;
        if (span < -2.0 * pi) span = -2.0 * pi;
        if (fabs(span) < 1e-12) return 0;
        if (form == 0 && fabs(span) < 2.0 * pi - 1e-9) pt_add(v[0], v[1]);
        arc_pts(v[0], v[1], v[2], v[2], v[3], v[3] + span, arc_steps(c, v[2], fabs(span) / (2.0 * pi)));
        points_done(c, fill, form != 1);
    } else return vm_set_error(vm, E_VALUE, "unknown shape");
    return oom2(vm);
}
/* points([x, y, ...], size): squares of size x size pixels centred on the transformed places */
static int cm_points(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    SELF();
    double size;
    const SArray *a;
    if (argv[1].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "points must be an array of numbers, not %s", type_name(argv[1]));
    if (a_num(vm, argv[2], "size", &size)) return 1;
    a = AS_ARRAY(argv[1]);
    for (int64_t i = 0; i + 1 < a->len; i += 2) {
        double x, y, X, Y;
        int64_t x0, x1, y0, y1;
        if (a_num(vm, array_get(a, i), "coordinate", &x) || a_num(vm, array_get(a, i + 1), "coordinate", &y)) return 1;
        X = lim2(c->m[0] * x + c->m[2] * y + c->m[4]); Y = lim2(c->m[1] * x + c->m[3] * y + c->m[5]);
        if (size <= 1.0) { x0 = i_floor(X); y0 = i_floor(Y); x1 = x0 + 1; y1 = y0 + 1; }
        else { x0 = i_ceil(X - size * 0.5 - 0.5); x1 = i_ceil(lim2(X + size * 0.5) - 0.5); y0 = i_ceil(Y - size * 0.5 - 0.5); y1 = i_ceil(lim2(Y + size * 0.5) - 0.5); }
        if (x0 < c->cx0) x0 = c->cx0;
        if (y0 < c->cy0) y0 = c->cy0;
        if (x1 > c->cx1) x1 = c->cx1;
        if (y1 > c->cy1) y1 = c->cy1;
        if (x0 < x1) for (int64_t yy = y0; yy < y1; yy++) span_fill2(&c->px[(size_t)yy * (size_t)c->w + (size_t)x0], c->col, x1 - x0, c->blend);
    }
    return 0;
}
/* image(src, x, y, r, sx, sy, ox, oy, kx, ky, qx, qy, qw, qh): src turned, scaled and sheared about (ox, oy), which lands on (x, y) */
static int cm_image(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    SELF();
    double v[13], t[6];
    const Canvas *s = self_canvas(vm, argv[1]);
    if (!s) return 1;
    for (int i = 0; i < 13; i++) if (a_num(vm, argv[2 + i], "argument", &v[i])) return 1;
    place2(c->m, v, t);
    image2(c, s, t, v[9], v[10], v[11], v[12], c->col, s->linear);
    return oom2(vm);
}
/* images(src, data, n): n images from a flat array of 17 numbers each: the 13 of image() and a colour (0..1) that multiplies the current one.
 * images(src, data, n, nil, true): with a border of one pixel of src around each, as text is drawn (its edges are smooth when it is turned) */
static int is_zero2(double v) { return fpclassify(v) == FP_ZERO; }
static int cm_images(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)ret;
    SELF();
    const int border = argc > 5 && sp_truthy(argv[5]);
    const Canvas *s = self_canvas(vm, argv[1]);
    const SArray *a;
    int64_t n = 0;
    if (!s) return 1;
    if (argv[2].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "data must be an array of numbers, not %s", type_name(argv[2]));
    if (a_int(vm, argv[3], "n", &n)) return 1;
    a = AS_ARRAY(argv[2]);
    if (n < 0 || n > a->len / 17) return vm_set_error(vm, E_VALUE, "data holds %lld images, not %lld", (long long)(a->len / 17), (long long)n);
    for (int64_t k = 0; k < n; k++) {
        double v[17], t[6];
        uint32_t q;
        for (int i = 0; i < 17; i++) if (a_num(vm, array_get(a, k * 17 + i), "element", &v[i])) return 1;
        q = lane3(unit255(v[13]), unit255(v[14]), unit255(v[15]), unit255(v[16]));
        place2(c->m, v, t);
        if (border && !(is_zero2(t[0] - 1) && is_zero2(t[3] - 1) && is_zero2(t[1]) && is_zero2(t[2]) && is_zero2(t[4] - floor(t[4])) && is_zero2(t[5] - floor(t[5])))) {
            t[4] -= t[0] + t[2]; t[5] -= t[1] + t[3];
            v[9] -= 1; v[10] -= 1; v[11] += 2; v[12] += 2;
        }
        image2(c, s, t, v[9], v[10], v[11], v[12], q == 0xFFFFFFFFu ? c->col : tint2(q, c->col), s->linear);
    }
    return oom2(vm);
}
/* mesh(src or nil, vertices, indices): triangles from three indices each; a vertex is 8 numbers: x, y, u, v (0..1), r, g, b, a (0..1) */
static int cm_mesh(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    SELF();
    const Canvas *s = NULL;
    const SArray *va, *ia;
    if (argv[1].type != T_NIL && !(s = self_canvas(vm, argv[1]))) return 1;
    if (argv[2].type != T_ARRAY || argv[3].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "mesh needs arrays of vertices and indices");
    va = AS_ARRAY(argv[2]); ia = AS_ARRAY(argv[3]);
    for (int64_t t = 0; t + 2 < ia->len; t += 3) {
        double q[3][8], X[3], Y[3], area, ymin, ymax;
        int64_t y0, y1;
        for (int k = 0; k < 3; k++) {
            int64_t at = 0;
            if (a_int(vm, array_get(ia, t + k), "index", &at)) return 1;
            if (at < 0 || at >= va->len / 8) return vm_set_error(vm, E_INDEX, "vertex %lld of %lld", (long long)at, (long long)(va->len / 8));
            for (int i = 0; i < 8; i++) if (a_num(vm, array_get(va, at * 8 + i), "vertex element", &q[k][i])) return 1;
            X[k] = lim2(c->m[0] * q[k][0] + c->m[2] * q[k][1] + c->m[4]);
            Y[k] = lim2(c->m[1] * q[k][0] + c->m[3] * q[k][1] + c->m[5]);
        }
        area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
        if (fabs(area) < 1e-9) continue;
        ymin = fmin(Y[0], fmin(Y[1], Y[2])); ymax = fmax(Y[0], fmax(Y[1], Y[2]));
        y0 = i_ceil(ymin - 0.5); y1 = i_ceil(ymax - 0.5);
        if (y0 < c->cy0) y0 = c->cy0;
        if (y1 > c->cy1) y1 = c->cy1;
        for (int64_t y = y0; y < y1; y++) {
            const double yc = (double)y + 0.5;
            double xs[3];
            int n = 0;
            int64_t xa, xb;
            for (int k = 0; k < 3; k++) {   /* the two sides this row crosses */
                const int j = (k + 1) % 3;
                if ((Y[k] <= yc) != (Y[j] <= yc)) xs[n++] = X[k] + (yc - Y[k]) * (X[j] - X[k]) / (Y[j] - Y[k]);
            }
            if (n < 2) continue;
            if (xs[0] > xs[1]) { const double w = xs[0]; xs[0] = xs[1]; xs[1] = w; }
            xa = i_ceil(lim2(xs[0]) - 0.5); xb = i_ceil(lim2(xs[1]) - 0.5);
            if (xa < c->cx0) xa = c->cx0;
            if (xb > c->cx1) xb = c->cx1;
            for (int64_t x = xa; x < xb; x++) {
                const double px = (double)x + 0.5;
                const double b1 = ((px - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (yc - Y[0])) / area;
                const double b2 = ((X[1] - X[0]) * (yc - Y[0]) - (px - X[0]) * (Y[1] - Y[0])) / area, b0 = 1.0 - b1 - b2;
                uint32_t o, *d = &c->px[(size_t)y * (size_t)c->w + (size_t)x];
                double v[8];
                for (int i = 2; i < 8; i++) v[i] = b0 * q[0][i] + b1 * q[1][i] + b2 * q[2][i];
                o = tint2(lane3(unit255(v[4]), unit255(v[5]), unit255(v[6]), unit255(v[7])), c->col);
                if (s) {
                    if (s->linear) o = tint2(sample_lin(s, lim2(v[2] * s->w), lim2(v[3] * s->h)), o);
                    else {
                        int64_t sx = i_floor(lim2(v[2] * s->w)), sy = i_floor(lim2(v[3] * s->h));
                        sx = sx < 0 ? 0 : sx >= s->w ? s->w - 1 : sx;
                        sy = sy < 0 ? 0 : sy >= s->h ? s->h - 1 : sy;
                        o = tint2(s->px[(size_t)sy * (size_t)s->w + (size_t)sx], o);
                    }
                }
                *d = blend2(*d, o, c->blend);
            }
        }
    }
    return 0;
}
/* argb(x, y) / set_argb(x, y, v): a pixel with its alpha in the top byte */
static int cm_argb(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SELF(); COORD(1, "x", x); COORD(2, "y", y);
    if (x < 0 || y < 0 || x >= c->w || y >= c->h) return vm_set_error(vm, E_INDEX, "pixel (%d, %d) outside the %dx%d canvas", x, y, c->w, c->h);
    if (argc > 3) {
        int64_t v = 0;
        if (a_int(vm, argv[3], "colour", &v)) return 1;
        c->px[(size_t)y * (size_t)c->w + (size_t)x] = (uint32_t)v;
        return 0;
    }
    *ret = v_int(c->px[(size_t)y * (size_t)c->w + (size_t)x]);
    return 0;
}
/* pixel(x, y): [r, g, b, a] from 0 to 1; pixel(x, y, r, g, b, a) sets one: true. nil: outside, or arguments of another kind (nothing done) */
static int cm_pixel4(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SELF();
    double at[2], v[4] = {0.0, 0.0, 0.0, 1.0};
    for (int i = 0; i < 2; i++) {
        if (argv[1 + i].type != T_INT && argv[1 + i].type != T_FLOAT) return 0;
        at[i] = argv[1 + i].type == T_INT ? (double)argv[1 + i].as.i : argv[1 + i].as.f;
    }
    if (!(at[0] >= 0.0) || !(at[1] >= 0.0) || at[0] >= c->w || at[1] >= c->h) return 0;
    uint32_t *const p = &c->px[(size_t)at[1] * (size_t)c->w + (size_t)at[0]];
    if (argc > 3) {
        for (int i = 0; i < 4 && 3 + i < argc; i++) {
            const SpValue a = argv[3 + i];
            if (a.type == T_INT) v[i] = (double)a.as.i;
            else if (a.type == T_FLOAT) v[i] = a.as.f;
            else if (a.type != T_NIL || i == 0) return 0;
        }
        *p = lane3(unit255(v[0]), unit255(v[1]), unit255(v[2]), unit255(v[3]));
        *ret = v_bool(1);
        return 0;
    }
    const uint32_t q = *p;
    SArray *const a = vm_new_array(vm, 4);
    *ret = v_obj(T_ARRAY, a);
    return array_push(vm, a, v_float((double)(q >> 16 & 255U) / 255.0)) || array_push(vm, a, v_float((double)(q >> 8 & 255U) / 255.0)) || array_push(vm, a, v_float((double)(q & 255U) / 255.0)) ||
           array_push(vm, a, v_float((double)(q >> 24) / 255.0));
}
/* rgba(): the pixels as a typed.u8 of R, G, B, A */
static int cm_rgba(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    PEEK(1);
    const size_t n = (size_t)c->w * (size_t)c->h;
    SpValue v = typed_u8_new_nz(vm, n * 4);
    unsigned char *b = typed_u8_data(v);
    for (size_t i = 0; i < n; i++) { const uint32_t p = c->px[i]; b[4 * i] = (unsigned char)(p >> 16); b[4 * i + 1] = (unsigned char)(p >> 8); b[4 * i + 2] = (unsigned char)p; b[4 * i + 3] = (unsigned char)(p >> 24); }
    *ret = v;
    return 0;
}

/* outline(font, at, a, b, c, d, e, f): add the contours of a simple TrueType glyph (the bytes at `at` in a typed.u8) to the path being
 * collected, its points through x' = a x + c y + e, y' = b x + d y + f. fill_path(smooth) draws and forgets the path. */
static int cm_outline(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    SELF();
    const unsigned char *b = typed_u8_data(argv[1]);
    int64_t at = 0;
    double m[6];
    Pt2 *pt = NULL;
    unsigned char *on = NULL;
    size_t size, q, np, i;
    int nc, bad = 1;
    if (!b) return vm_set_error(vm, E_TYPE, "font must be a typed.u8, not %s", type_name(argv[1]));
    if (a_int(vm, argv[2], "offset", &at)) return 1;
    for (int k = 0; k < 6; k++) if (a_num(vm, argv[3 + k], "matrix element", &m[k])) return 1;
    size = (size_t)typed_len(argv[1]);
    if (at < 0 || (size_t)at + 10 > size) return vm_set_error(vm, E_VALUE, "damaged font outline");
    q = (size_t)at;
#define BE16(o) ((int)(int16_t)((unsigned)b[o] << 8 | b[(o) + 1]))
    nc = BE16(q);
    if (nc <= 0) return nc == 0 ? 0 : vm_set_error(vm, E_VALUE, "not a simple glyph");
    q += 10;
    if (q + 2 * (size_t)nc + 2 > size) return vm_set_error(vm, E_VALUE, "damaged font outline");
    np = ((size_t)b[q + 2 * (size_t)nc - 2] << 8 | b[q + 2 * (size_t)nc - 1]) + 1;
    {
        const size_t ends = q;
        size_t start = 0;
        double v = 0.0;
        q += 2 * (size_t)nc;
        q += 2 + ((size_t)b[q] << 8 | b[q + 1]);
        pt = malloc(np * sizeof *pt);
        on = malloc(np);
        if (!pt || !on) { free(pt); free(on); return vm_set_error(vm, E_MEMORY, "out of memory"); }
        for (i = 0; i < np;) {   /* flags */
            unsigned char f;
            int rep = 1;
            if (q + 1 >= size) goto out;
            f = b[q++];
            if (f & 8) rep += b[q++];
            while (rep-- > 0 && i < np) on[i++] = f;
        }
        for (i = 0; i < np; i++) {
            if (on[i] & 2) { if (q >= size) goto out; v += (on[i] & 16) ? b[q] : -(double)b[q]; q++; }
            else if (!(on[i] & 16)) { if (q + 2 > size) goto out; v += BE16(q); q += 2; }
            pt[i].x = v;
        }
        v = 0.0;
        for (i = 0; i < np; i++) {
            if (on[i] & 4) { if (q >= size) goto out; v += (on[i] & 32) ? b[q] : -(double)b[q]; q++; }
            else if (!(on[i] & 32)) { if (q + 2 > size) goto out; v += BE16(q); q += 2; }
            pt[i].y = v;
        }
        for (i = 0; i < np; i++) { const double x = pt[i].x, y = pt[i].y; pt[i].x = m[0] * x + m[2] * y + m[4]; pt[i].y = m[1] * x + m[3] * y + m[5]; }
        for (int k = 0; k < nc; k++) {
            const size_t end = (size_t)b[ends + 2 * (size_t)k] << 8 | b[ends + 2 * (size_t)k + 1];
            size_t n;
            Pt2 cur, first;
            if (end >= np || end < start) goto out;
            n = end - start + 1;
            g_path.np = 0;
            if (n >= 2) {   /* begin at a point on the curve, made up between two control points when the first is not */
                const Pt2 *P = &pt[start];
                const unsigned char *O = &on[start];
                size_t j0 = 0;
                if (O[0] & 1) { first = P[0]; j0 = 1; }
                else if (O[n - 1] & 1) first = P[n - 1];
                else { first.x = (P[0].x + P[n - 1].x) * 0.5; first.y = (P[0].y + P[n - 1].y) * 0.5; }
                cur = first;
                pt_add(cur.x, cur.y);
                for (size_t j = j0; j < n; j++) {
                    if (O[j] & 1) { cur = P[j]; pt_add(cur.x, cur.y); }
                    else {
                        const Pt2 k1 = P[j];
                        Pt2 e;
                        double dd;
                        int steps;
                        if (j + 1 < n) { e = P[j + 1]; if (!(O[j + 1] & 1)) { e.x = (k1.x + e.x) * 0.5; e.y = (k1.y + e.y) * 0.5; } }
                        else e = first;
                        dd = fabs(cur.x - 2.0 * k1.x + e.x) + fabs(cur.y - 2.0 * k1.y + e.y);
                        steps = 1 + (int)i_ceil(sqrt((dd < 1e6 ? dd : 1e6) * 2.0));
                        if (steps > 64) steps = 64;
                        for (int t = 1; t <= steps; t++) {
                            const double u = (double)t / steps, w = 1.0 - u;
                            pt_add(w * w * cur.x + 2.0 * w * u * k1.x + u * u * e.x, w * w * cur.y + 2.0 * w * u * k1.y + u * u * e.y);
                        }
                        cur = e;
                    }
                }
                contour(c, g_path.p, g_path.np, 0);
            }
            start = end + 1;
        }
        bad = 0;
    }
#undef BE16
out:
    free(pt);
    free(on);
    g_path.np = 0;
    if (bad) { g_path.n = 0; return vm_set_error(vm, E_VALUE, "damaged font outline"); }
    return oom2(vm);
}
static int cm_fill_path(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    SELF();
    path_fill(c, c->col, 1, sp_truthy(argv[1]));
    return oom2(vm);
}
/* stamp(x, y, text, scale): the built-in font in the current colour and alpha, upright at a whole-pixel place */
static int cm_stamp(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    SELF(); COORD(1, "x", x); COORD(2, "y", y);
    int scale;
    if (argv[3].type != T_STRING) return vm_set_error(vm, E_TYPE, "text must be a string, not %s", type_name(argv[3]));
    if (text_scale(vm, argc, argv, 4, &scale)) return 1;
    draw_text(c, x, y, AS_STR(argv[3]), c->col, scale);
    return 0;
}
/* image_canvas(rgba bytes, w, h): a canvas with these pixels, alpha included */
static int g_from_rgba(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    const unsigned char *b = typed_u8_data(argv[0]);
    SpValue cv = v_nil();
    Canvas *c;
    size_t n;
    if (!b) return vm_set_error(vm, E_TYPE, "pixels must be a typed.u8, not %s", type_name(argv[0]));
    if (g_canvas(vm, 2, argv + 1, &cv)) return 1;
    c = (Canvas *)AS_NATIVE(cv)->data;
    n = (size_t)c->w * (size_t)c->h;
    if ((size_t)typed_len(argv[0]) < n * 4) return vm_set_error(vm, E_VALUE, "pixels hold %lld bytes, %dx%d needs %zu", (long long)typed_len(argv[0]), c->w, c->h, n * 4);
    for (size_t i = 0; i < n; i++) c->px[i] = lane3(b[4 * i], b[4 * i + 1], b[4 * i + 2], b[4 * i + 3]);
    *ret = cv;
    return 0;
}
