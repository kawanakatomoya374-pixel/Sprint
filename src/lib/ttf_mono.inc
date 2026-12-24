/* A glyph in two colours: which pixels a TrueType rasterizer sets, with its drop-out control. The rules (and their order) are those of FreeType's
 * ftraster.c, so that the pictures are the same: contours are cut into parts that only rise or only fall, each with its x on every line; the lines
 * are filled between a rising and a falling part; what is thinner than a pixel is decided by the drop-out mode; and all once more with x and y
 * exchanged. Included by ttf.inc. */
typedef struct { int64_t x, y; } Pl;
typedef struct { int64_t x; int link, next; size_t at; int up, drop, over_top, over_bottom, height, start, wait; } Part;
typedef struct {
    int bits, prec, half, scale, step, jitter;
    int64_t *v; size_t nv, cap;      /* the x of every line, part after part */
    Part *part; int np, cpart;
    int cur, first_of, npart, state, fresh, joint, drop, bad;
    int64_t lx, ly, miny, maxy;
    int *turn; int nturn, cturn;
    uint8_t *px; int w, h, flip;
} Mono;
static int64_t mo_floor(const Mono *m, int64_t x) { return x & -(int64_t)m->prec; }
static int64_t mo_ceil(const Mono *m, int64_t x) { return (x + m->prec - 1) & -(int64_t)m->prec; }
static int mo_over_bottom(const Mono *m, int64_t y) { return mo_ceil(m, y) - y >= m->half; }
static int mo_over_top(const Mono *m, int64_t y) { return y - mo_floor(m, y) >= m->half; }
static int mo_room(Mono *m, size_t n) {
    if (m->nv + n <= m->cap) return 0;
    size_t c = m->cap ? m->cap * 2 : 1024;
    while (c < m->nv + n) c *= 2;
    int64_t *q = realloc(m->v, c * sizeof *q);
    if (!q) return m->bad = 1;
    m->v = q; m->cap = c;
    return 0;
}
static int mo_part(Mono *m) {      /* a new empty part at the end */
    if (m->np == m->cpart) {
        const int c = m->cpart ? m->cpart * 2 : 32;
        Part *q = realloc(m->part, (size_t)c * sizeof *q);
        if (!q) { m->bad = 1; return -1; }
        m->part = q; m->cpart = c;
    }
    m->part[m->np] = (Part){.link = -1, .next = -1, .at = m->nv};
    return m->np++;
}
static int mo_begin(Mono *m, int up, int over) {
    if (m->cur < 0 && (m->cur = mo_part(m)) < 0) return 1;
    m->part[m->cur] = (Part){.link = -1, .next = -1, .at = m->nv, .drop = m->drop, .up = up, .over_bottom = up && over, .over_top = !up && over};
    if (m->first_of < 0) m->first_of = m->cur;
    m->state = up ? 1 : -1; m->fresh = 1; m->joint = 0;
    return 0;
}
static int mo_end(Mono *m, int over) {
    if (m->cur < 0) return 0;
    Part *p = &m->part[m->cur];
    if (m->nv < p->at) return 1;
    const int h = (int)(m->nv - p->at);
    if (h > 0) {
        p->height = h;
        if (over) { if (p->up) p->over_top = 1; else p->over_bottom = 1; }
        const int old = m->cur;
        if ((m->cur = mo_part(m)) < 0) return 1;
        m->part[old].next = m->cur;
        m->npart++;
    }
    m->joint = 0;
    return 0;
}
static int mo_rise(Mono *m, int64_t x1, int64_t y1, int64_t x2, int64_t y2, int64_t miny, int64_t maxy) {
    int64_t dx = x2 - x1;
    const int64_t dy = y2 - y1;
    if (dy <= 0 || y2 < miny || y1 > maxy) return 0;
    int64_t e1, e2;
    int f1, f2;
    if (y1 < miny) { x1 += mul_div(dx, miny - y1, dy); e1 = miny >> m->bits; f1 = 0; } else { e1 = y1 >> m->bits; f1 = (int)(y1 & (m->prec - 1)); }
    if (y2 > maxy) { e2 = maxy >> m->bits; f2 = 0; } else { e2 = y2 >> m->bits; f2 = (int)(y2 & (m->prec - 1)); }
    if (f1 > 0) { if (e1 == e2) return 0; x1 += mul_div(dx, m->prec - f1, dy); e1++; }
    else if (m->joint) { m->nv--; m->joint = 0; }
    m->joint = f2 == 0;
    if (m->fresh) { m->part[m->cur].start = (int)e1; m->fresh = 0; }
    int64_t n = e2 - e1 + 1;
    if (n <= 0) return 0;
    if (mo_room(m, (size_t)n)) return 1;
    int64_t ix, rx, ax = -dy;
    if (dx > 0) { ix = m->prec * dx / dy; rx = m->prec * dx % dy; dx = 1; } else { ix = -(m->prec * -dx / dy); rx = m->prec * -dx % dy; dx = -1; }
    for (; n > 0; n--) { m->v[m->nv++] = x1; x1 += ix; ax += rx; if (ax >= 0) { ax -= dy; x1 += dx; } }
    return 0;
}
static int mo_line(Mono *m, int64_t x, int64_t y) {
    const int64_t ly = m->ly;
    if (m->state >= 0 && y < ly) { if ((m->state && mo_end(m, mo_over_top(m, ly))) || mo_begin(m, 0, mo_over_top(m, ly))) return 1; }
    else if (m->state <= 0 && y > ly) { if ((m->state && mo_end(m, mo_over_bottom(m, ly))) || mo_begin(m, 1, mo_over_bottom(m, ly))) return 1; }
    if (m->state > 0) { if (mo_rise(m, m->lx, ly, x, y, m->miny, m->maxy)) return 1; }
    else if (m->state < 0) {
        const int fresh = m->fresh;
        if (mo_rise(m, m->lx, -ly, x, -y, -m->maxy, -m->miny)) return 1;
        if (fresh && !m->fresh) m->part[m->cur].start = -m->part[m->cur].start;
    }
    m->lx = x; m->ly = y;
    return 0;
}
static void mo_split(Pl *b, int deg) {
    if (deg == 2) {
        int64_t p, q;
        b[4] = b[2];
        p = b[0].x + b[1].x; q = b[1].x + b[2].x; b[3].x = q >> 1; b[2].x = (p + q) >> 2; b[1].x = p >> 1;
        p = b[0].y + b[1].y; q = b[1].y + b[2].y; b[3].y = q >> 1; b[2].y = (p + q) >> 2; b[1].y = p >> 1;
        return;
    }
    int64_t p, q, r;
    b[6] = b[3];
    p = b[0].x + b[1].x; q = b[1].x + b[2].x; r = b[2].x + b[3].x; b[5].x = r >> 1; r += q; b[4].x = r >> 2; b[1].x = p >> 1; p += q; b[2].x = p >> 2; b[3].x = (p + r) >> 3;
    p = b[0].y + b[1].y; q = b[1].y + b[2].y; r = b[2].y + b[3].y; b[5].y = r >> 1; r += q; b[4].y = r >> 2; b[1].y = p >> 1; p += q; b[2].y = p >> 2; b[3].y = (p + r) >> 3;
}
#define MO_ARCS (3 * 32 + 8)
static int mo_bez(Mono *m, int deg, const Pl *from, int down) {      /* a curve that only rises (or only falls) */
    Pl arcs[MO_ARCS];
    const int64_t miny = down ? -m->maxy : m->miny, maxy = down ? -m->miny : m->maxy;
    int k = 0;
    for (int i = 0; i <= deg; i++) arcs[i] = (Pl){from[i].x, down ? -from[i].y : from[i].y};
    int64_t y1 = arcs[deg].y, y2 = arcs[0].y;
    if (y2 < miny || y1 > maxy) return 0;
    int64_t e2 = mo_floor(m, y2), e0 = miny, e;
    if (e2 > maxy) e2 = maxy;
    if (y1 < miny) e = miny;
    else {
        e = e0 = mo_ceil(m, y1);
        if ((y1 & (m->prec - 1)) == 0) {
            if (m->joint) { m->nv--; m->joint = 0; }
            if (mo_room(m, 1)) return 1;
            m->v[m->nv++] = arcs[deg].x;
            e += m->prec;
        }
    }
    if (m->fresh) { m->part[m->cur].start = (int)(e0 >> m->bits); if (down) m->part[m->cur].start = -m->part[m->cur].start; m->fresh = 0; }
    if (e2 < e) return 0;
    if (mo_room(m, (size_t)((e2 - e) >> m->bits) + 2)) return 1;
    do {
        Pl *a = arcs + k;
        m->joint = 0;
        y2 = a[0].y;
        if (y2 > e) {
            y1 = a[deg].y;
            if (y2 - y1 >= m->step && k + 2 * deg < MO_ARCS) { mo_split(a, deg); k += deg; }
            else { m->v[m->nv++] = a[deg].x + (a[0].x - a[deg].x) * (e - y1) / (y2 - y1); k -= deg; e += m->prec; }
        } else {
            if (y2 == e) { m->joint = 1; m->v[m->nv++] = a[0].x; e += m->prec; }
            k -= deg;
        }
    } while (k >= 0 && e <= e2);
    return 0;
}
static int mo_curve(Mono *m, int deg, const Pl *pt) {      /* pt: the control points and the end */
    Pl arcs[MO_ARCS];
    int k = 0;
    arcs[deg] = (Pl){m->lx, m->ly};
    for (int i = 0; i < deg; i++) arcs[deg - 1 - i] = pt[i];
    do {
        Pl *a = arcs + k;
        const int64_t ys = a[deg].y, ye = a[0].y, lo = ys < ye ? ys : ye, hi = ys < ye ? ye : ys;
        int out = 0;
        for (int i = 1; i < deg; i++) if (a[i].y < lo || a[i].y > hi) out = 1;
        if (out && k + 2 * deg < MO_ARCS) { mo_split(a, deg); k += deg; continue; }
        if (ys != ye) {
            const int up = ys < ye;
            if (m->state != (up ? 1 : -1)) {
                const int o = up ? mo_over_bottom(m, ys) : mo_over_top(m, ys);
                if ((m->state && mo_end(m, o)) || mo_begin(m, up, o)) return 1;
            }
            if (mo_bez(m, deg, a, !up)) return 1;
        }
        k -= deg;
    } while (k >= 0);
    m->lx = pt[deg - 1].x; m->ly = pt[deg - 1].y;
    return 0;
}
static Pl mo_pt(const Mono *m, Pt p) {
    const Pl q = {(int64_t)p.x * m->scale - m->half, (int64_t)p.y * m->scale - m->half};
    return m->flip ? (Pl){q.y, q.x} : q;
}
static int mo_contour(Mono *m, const Outline *o, int first, int last) {
    Pl st = mo_pt(m, o->p[first]);
    const Pl en = mo_pt(m, o->p[last]);
    int i = first + 1, stop = last;
    if (o->tags[first] & 4) m->drop = o->tags[first] >> 5;
    if (!(o->tags[first] & 3)) {
        if ((o->tags[last] & 3) == 1) { st = en; stop--; } else { st.x = (st.x + en.x) / 2; st.y = (st.y + en.y) / 2; }
        i = first;
    }
    m->lx = st.x; m->ly = st.y;
    while (i <= stop) {
        const int t = o->tags[i] & 3;
        Pl c[3];
        if (t == 1) { c[0] = mo_pt(m, o->p[i++]); if (mo_line(m, c[0].x, c[0].y)) return 1; continue; }
        if (t == 0) {
            c[0] = mo_pt(m, o->p[i++]);
            for (;;) {
                if (i > stop) { c[1] = st; return mo_curve(m, 2, c); }
                const Pl q = mo_pt(m, o->p[i]);
                if ((o->tags[i++] & 3) == 1) { c[1] = q; if (mo_curve(m, 2, c)) return 1; break; }
                c[1] = (Pl){(c[0].x + q.x) / 2, (c[0].y + q.y) / 2};
                if (mo_curve(m, 2, c)) return 1;
                c[0] = q;
            }
            continue;
        }
        if (i + 1 > stop) return 1;
        c[0] = mo_pt(m, o->p[i]); c[1] = mo_pt(m, o->p[i + 1]);
        if (i + 2 > stop) { c[2] = st; return mo_curve(m, 3, c); }
        c[2] = mo_pt(m, o->p[i + 2]);
        i += 3;
        if (mo_curve(m, 3, c)) return 1;
    }
    return mo_line(m, st.x, st.y);
}
static int mo_turn(Mono *m, int y) {
    int i = 0;
    while (i < m->nturn && m->turn[i] < y) i++;
    if (i < m->nturn && m->turn[i] == y) return 0;
    if (m->nturn == m->cturn) {
        const int c = m->cturn ? m->cturn * 2 : 32;
        int *q = realloc(m->turn, (size_t)c * sizeof *q);
        if (!q) return m->bad = 1;
        m->turn = q; m->cturn = c;
    }
    memmove(m->turn + i + 1, m->turn + i, (size_t)(m->nturn - i) * sizeof *m->turn);
    m->turn[i] = y; m->nturn++;
    return 0;
}
static void mo_insert(Mono *m, int *list, int p) {
    while (*list >= 0 && m->part[p].x >= m->part[*list].x) list = &m->part[*list].link;
    m->part[p].link = *list; *list = p;
}
static void mo_remove(Mono *m, int *list, int p) {
    while (*list >= 0) { if (*list == p) { *list = m->part[p].link; return; } list = &m->part[*list].link; }
}
static void mo_sort(Mono *m, int *list) {      /* the next x of every part, and the parts in their order */
    for (int i = *list; i >= 0; i = m->part[i].link) { Part *p = &m->part[i]; p->x = m->v[p->at]; if (p->up) p->at++; else p->at--; p->height--; }
    int done = -1;
    for (int i = *list; i >= 0; ) { const int n = m->part[i].link; m->part[i].link = -1; mo_insert(m, &done, i); i = n; }
    *list = done;
}
static uint8_t *mo_at(const Mono *m, int64_t e, int y) { return m->flip ? m->px + (m->h - 1 - e) * m->w + y : m->px + (int64_t)(m->h - 1 - y) * m->w + e; }
static void mo_span(const Mono *m, int y, int64_t x1, int64_t x2, const Part *left) {
    int64_t e1 = mo_ceil(m, x1), e2 = mo_floor(m, x2);
    if (m->flip) {
        if (e1 == x1 && (e1 >>= m->bits) >= 0 && e1 < m->h) *mo_at(m, e1, y) = 255;
        if (e2 == x2 && (e2 >>= m->bits) >= 0 && e2 < m->h) *mo_at(m, e2, y) = 255;
        return;
    }
    if (left->drop != 2 && x2 - x1 - m->prec <= m->jitter && e1 != x1 && e2 != x2) e2 = e1;
    e1 >>= m->bits; e2 >>= m->bits;
    if (e2 < 0 || e1 >= m->w) return;
    if (e1 < 0) e1 = 0;
    if (e2 >= m->w) e2 = m->w - 1;
    if (e2 >= e1) memset(mo_at(m, e1, y), 255, (size_t)(e2 - e1 + 1));
}
static void mo_drop(const Mono *m, int y, int li, int ri) {
    const Part *l = &m->part[li], *r = &m->part[ri];
    const int64_t x1 = l->x, x2 = r->x, n = m->flip ? m->h : m->w;
    int64_t e1 = mo_ceil(m, x1), px = e1;
    const int64_t e2 = mo_floor(m, x2);
    if (e1 > e2) {
        if (e1 != e2 + m->prec) return;
        const int64_t smart = mo_floor(m, (x1 + x2 + m->prec * 63 / 64) >> 1);
        switch (l->drop) {
        case 0: px = e2; break;
        case 4: px = smart; break;
        case 1: case 5:
            if (l->next == ri && l->height <= 0 && !(l->over_top && x2 - x1 >= m->half)) return;
            if (r->next == li && l->start == y && !(l->over_bottom && x2 - x1 >= m->half)) return;
            px = l->drop == 1 ? e2 : smart;
            break;
        default: return;
        }
        if (px < 0) px = e1; else if ((px >> m->bits) >= n) px = e2;
        e1 = (px == e1 ? e2 : e1) >> m->bits;
        if (e1 >= 0 && e1 < n && *mo_at(m, e1, y)) return;
    }
    px >>= m->bits;
    if (px >= 0 && px < n) *mo_at(m, px, y) = 255;
}
static void mo_sweep(Mono *m, int n) {
    int wait = -1, left = -1, right = -1, lo = 0;
    for (int i = 0; i < n; i++) { Part *p = &m->part[i]; p->wait = 0; if (i == 0 || p->start < lo) lo = p->start; }
    for (int i = 0; i < n; i++) { m->part[i].x = 0; mo_insert(m, &wait, i); }
    for (int i = 0; i < n; i++) m->part[i].wait = m->part[i].start - lo;
    int y = lo, t = 0, h = 0;
    if (m->nturn > 0 && m->turn[0] == lo) t = 1;
    const int64_t prec = m->prec;
    for (; t < m->nturn; t++) {
        for (int i = wait; i >= 0; ) {
            const int q = m->part[i].link;
            m->part[i].wait -= h;
            if (m->part[i].wait == 0) { mo_remove(m, &wait, i); mo_insert(m, m->part[i].up ? &left : &right, i); }
            i = q;
        }
        mo_sort(m, &left); mo_sort(m, &right);
        h = m->turn[t] - y;
        while (y < m->turn[t]) {
            int drops = 0;
            for (int l = left, r = right; l >= 0 && r >= 0; l = m->part[l].link, r = m->part[r].link) {
                Part *a = &m->part[l], *b = &m->part[r];
                const int64_t x1 = a->x < b->x ? a->x : b->x, x2 = a->x < b->x ? b->x : a->x, e1 = mo_floor(m, x1), e2 = mo_ceil(m, x2);
                if (x2 - x1 <= prec && e1 != x1 && e2 != x2 && (e1 > e2 || e2 == e1 + prec)) {
                    if (a->drop != 2) { a->x = x1; b->x = x2; a->wait = 1; drops++; }
                } else mo_span(m, y, x1, x2, a);
            }
            if (drops) for (int l = left, r = right; l >= 0 && r >= 0; l = m->part[l].link, r = m->part[r].link) if (m->part[l].wait) { m->part[l].wait = 0; mo_drop(m, y, l, r); }
            if (++y < m->turn[t]) { mo_sort(m, &left); mo_sort(m, &right); }
        }
        for (int i = left; i >= 0; ) { const int q = m->part[i].link; if (m->part[i].height == 0) mo_remove(m, &left, i); i = q; }
        for (int i = right; i >= 0; ) { const int q = m->part[i].link; if (m->part[i].height == 0) mo_remove(m, &right, i); i = q; }
    }
}
static int mo_pass(Mono *m, const Outline *o, int flip, int high) {
    m->flip = flip;
    m->bits = high ? 12 : 6; m->step = high ? 256 : 32; m->jitter = high ? 30 : 2;
    m->prec = 1 << m->bits; m->half = m->prec >> 1; m->scale = m->prec >> 6;
    m->miny = 0; m->maxy = (int64_t)((flip ? m->w : m->h) - 1) * m->prec;
    m->nv = 0; m->np = 0; m->cur = -1; m->npart = 0; m->nturn = 0; m->joint = m->fresh = 0;
    int first = 0;
    for (int c = 0; c < o->nc; c++) {
        const int last = o->ends[c];
        if (last >= o->n) break;
        m->state = 0; m->first_of = -1;
        if (last < first) continue;
        if (mo_contour(m, o, first, last)) return 1;
        first = last + 1;
        if (m->cur < 0) continue;
        const int same = m->first_of >= 0 && m->part[m->first_of].up == m->part[m->cur].up;
        if ((m->ly & (m->prec - 1)) == 0 && m->ly >= m->miny && m->ly <= m->maxy && same) m->nv--;
        const int was = m->cur;
        if (m->nv < m->part[was].at) return 1;
        const int o_ = m->nv != m->part[was].at && m->part[was].up ? mo_over_top(m, m->ly) : mo_over_bottom(m, m->ly);
        if (mo_end(m, o_)) return 1;
        if (m->first_of >= 0) m->part[was].next = m->first_of;
    }
    const int n = m->npart;
    if (n < 2) return 0;      /* one part alone encloses nothing */
    for (int i = 0; i < n; i++) {
        Part *p = &m->part[i];
        int bottom = p->start, top = p->start + p->height - 1;
        if (!p->up) { bottom = p->start - p->height + 1; top = p->start; p->start = bottom; p->at += (size_t)(p->height - 1); }
        if (mo_turn(m, bottom) || mo_turn(m, top + 1)) return 1;
    }
    mo_sweep(m, n);
    return 0;
}
/* 0 = done, 1 = damaged glyph, 2 = no memory */
static int mono_glyph(const Sized *s, Outline *o, Glyph *out) {
    int32_t x0 = o->p[0].x, x1 = x0, y0 = o->p[0].y, y1 = y0;
    for (int i = 1; i < o->n; i++) { const Pt q = o->p[i]; if (q.x < x0) x0 = q.x; if (q.x > x1) x1 = q.x; if (q.y < y0) y0 = q.y; if (q.y > y1) y1 = q.y; }
    if (x0 < -(1 << 24) || x1 > 1 << 24 || y0 < -(1 << 24) || y1 > 1 << 24) return 1;
    int xa = (x0 + 31) >> 6, xb = (x1 + 32) >> 6, ya = (y0 + 31) >> 6, yb = (y1 + 32) >> 6;
    if (xa == xb) { if (((x0 + 31) & 63) - 31 + ((x1 + 32) & 63) - 32 < 0) xa--; else xb++; }
    if (ya == yb) { if (((y0 + 31) & 63) - 31 + ((y1 + 32) & 63) - 32 < 0) ya--; else yb++; }
    const int w = xb - xa, h = yb - ya;
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192) return w > 8192 || h > 8192;
    out->left = xa; out->top = yb;
    for (int i = 0; i < o->n; i++) { o->p[i].x -= xa * 64; o->p[i].y -= ya * 64; }
    Mono m = {0};
    m.w = w; m.h = h;
    m.px = calloc((size_t)w, (size_t)h);
    if (!m.px) return 2;
    m.drop = 1;
    if (s->hinted) m.drop = !s->scan ? 2 : s->scan_type == 0 ? 0 : s->scan_type == 1 ? 1 : s->scan_type == 4 ? 4 : s->scan_type == 5 ? 5 : 2;
    const int high = s->ppem < 24;
    int e = mo_pass(&m, o, 0, high);
    if (!e) e = mo_pass(&m, o, 1, high);
    free(m.v); free(m.part); free(m.turn);
    if (m.bad) { free(m.px); return 2; }
    out->px = m.px; out->w = w; out->h = h;
    return 0;
}
