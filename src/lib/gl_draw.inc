/* The renderer (included by lib_gl.c): state, geometry as LÖVE makes it, clipping, rasterisation, tests and blending. */
enum { MAX_TARGETS = 8, MAX_ATTR = 24, VMAX = 4 + 64 + 1 };
typedef struct Target { Canvas *c; Tex *t; size_t at; int z, l; } Target;      /* z, l: layer and level */
typedef struct Ren {
    SpValue hold[MAX_TARGETS + 3];      /* the targets, the depth/stencil buffer, the shader, the main texture */
    Target tg[MAX_TARGETS];
    int nt, w, h, window;
    Tex *ds;
    size_t ds_at;
    int ds_z, ds_l;
    int use_depth, use_stencil;
    float color[4], m[16];              /* column by column */
    int affine;                         /* the matrix only moves things in the plane */
    int blend, join, smooth;
    float lw;
    int cx0, cy0, cx1, cy1;
    int st_cmp, st_ref, st_op;          /* st_op: 0 = test only, 1 replace, 2 increment, 3 decrement, 4 increment wrap, 5 decrement wrap, 6 invert */
    int dcmp, dwrite, mask, cull, cw, wire;
    /* geometry being made: per vertex a place (x, y), a texture place (u, v, layer) and a colour */
    float *pos, *uv, *col;
    uint32_t *idx;
    int nv, ni, capv, capi, oom;
    float *vout;
    size_t capout;
    long draws;
    SNativeObj *self;
} Ren;

static const NativeClass ren_class;
static void ren_forget(const Ren *R);
static void ren_release(void *self) { Ren *R = self; ren_forget(R); free(R->pos); free(R->uv); free(R->col); free(R->idx); free(R->vout); memset(R, 0, sizeof *R); }
static void ren_trace(VM *vm, SNativeObj *o) { const Ren *R = o->data; for (int i = 0; i < MAX_TARGETS + 3; i++) gc_mark(vm, R->hold[i]); }
static int g_renderer(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)argv;
    if (srgb_table[255] == 0.0f) for (int i = 0; i < 256; i++) srgb_table[i] = from_srgb((float)i / 255.0f);
    SNativeObj *o = vm_new_native_obj(vm, &ren_class, sizeof(Ren));
    Ren *R = o->data;
    R->self = o;
    for (int i = 0; i < MAX_TARGETS + 3; i++) R->hold[i] = v_nil();
    for (int i = 0; i < 4; i++) { R->color[i] = 1.0f; R->m[5 * i] = 1.0f; }
    R->affine = 1; R->lw = 1.0f; R->smooth = 1; R->join = 2; R->mask = 15; R->st_cmp = R->dcmp = CMP_ALWAYS;
    *ret = v_obj(T_NATIVE, o);
    return 0;
}
#define REN() Ren *R; (void)argc; (void)ret; (void)&R; if (argv[0].type != T_NATIVE || AS_NATIVE(argv[0])->cls != &ren_class) return vm_set_error(vm, E_TYPE, "expected a renderer, not %s", type_name(argv[0])); R = AS_NATIVE(argv[0])->data
static void hold(VM *vm, SpValue self, int i, SpValue v) { ((Ren *)AS_NATIVE(self)->data)->hold[i] = v; gc_wb(vm, &AS_NATIVE(self)->h, v); }

/* ---- pixels ---- */
static void blend_px(int mode, const float *s, float *d) {
    const float sa = s[3], k = mode == BL_ALPHA || mode == BL_ADD || mode == BL_SUB || mode == BL_REPLACE || mode == BL_SCREEN_AM ? sa : 1.0f;
    switch (mode) {
        case BL_ALPHA: case BL_ALPHA_PM: for (int i = 0; i < 3; i++) d[i] = s[i] * k + d[i] * (1.0f - sa); d[3] = sa + d[3] * (1.0f - sa); break;
        case BL_ADD: case BL_ADD_PM: for (int i = 0; i < 3; i++) d[i] += s[i] * k; break;
        case BL_SUB: case BL_SUB_PM: for (int i = 0; i < 3; i++) d[i] -= s[i] * k; break;
        case BL_MUL: for (int i = 0; i < 4; i++) d[i] *= s[i]; break;
        case BL_SCREEN: case BL_SCREEN_AM: for (int i = 0; i < 3; i++) d[i] = s[i] * k + d[i] * (1.0f - s[i]); d[3] = sa + d[3] * (1.0f - sa); break;
        case BL_LIGHTEN: for (int i = 0; i < 4; i++) d[i] = d[i] > s[i] ? d[i] : s[i]; break;
        case BL_DARKEN: for (int i = 0; i < 4; i++) d[i] = d[i] < s[i] ? d[i] : s[i]; break;
        default: for (int i = 0; i < 3; i++) d[i] = s[i] * k; d[3] = sa; break;
    }
}
static void write_block(const Ren *R, const Target *t, int bx, int by, uint64_t mask, const Cell (*c)[LANES]) {
    const int all = R->mask == 15, unormal = !t->t || t->t->fmt <= F_RGB10A2 || (t->t->fmt >= F_R16 && t->t->fmt <= F_RGBA16);
    const int fast = !t->t && all && (R->blend == BL_ALPHA || R->blend == BL_REPLACE_PM || R->blend == BL_ALPHA_PM);
    while (mask) {
        const int i = __builtin_ctzll(mask);
        mask &= mask - 1;
        const size_t at = t->at + (size_t)(by + (i >> 3)) * (size_t)R->w + (size_t)(bx + (i & 7));
        float s[4] = {c[0][i].f, c[1][i].f, c[2][i].f, c[3][i].f}, d[4], n[4];
        if (unormal) for (int k = 0; k < 4; k++) s[k] = clamp01(s[k]);
        if (fast && (R->blend == BL_REPLACE_PM || s[3] >= 1.0f)) { t->c->px[at] = argb_of(s); continue; }
        if (t->c) argb_to(t->c->px[at], d); else tex_get(t->t, at, d);
        const int srgb = t->t && t->t->fmt == F_SRGBA8;
        if (srgb) for (int k = 0; k < 3; k++) d[k] = from_srgb(d[k]);
        memcpy(n, d, sizeof n);
        blend_px(R->blend, s, n);
        if (!all) for (int k = 0; k < 4; k++) if (!(R->mask >> k & 1)) n[k] = d[k];
        if (srgb) for (int k = 0; k < 3; k++) n[k] = to_srgb(clamp01(n[k]));
        if (t->c) t->c->px[at] = argb_of(n); else tex_put(t->t, at, n);
    }
}
/* the stencil and depth tests, and what they write: the lanes that pass */
static uint64_t tests(const Ren *R, int bx, int by, uint64_t mask, const float *z) {
    const int st = R->ds && (R->st_op || R->st_cmp != CMP_ALWAYS), dp = R->ds && (R->dcmp != CMP_ALWAYS || R->dwrite);
    if (!st && !dp) return mask;
    for (uint64_t m = mask; m; m &= m - 1) {
        const int i = __builtin_ctzll(m);
        const size_t at = R->ds_at + (size_t)(by + (i >> 3)) * (size_t)R->w + (size_t)(bx + (i & 7));
        if (st && !R->st_op && !compare(R->st_cmp, (float)R->ds->s[at], (float)R->st_ref)) { mask &= ~(1ull << i); continue; }
        if (dp) {
            const float d = clamp01(z[i]);
            if (!compare(R->dcmp, d, R->ds->z[at])) { mask &= ~(1ull << i); continue; }
            if (R->dwrite) R->ds->z[at] = d;
        }
        if (R->st_op) {
            uint8_t *s = &R->ds->s[at];
            switch (R->st_op) {
                case 1: *s = (uint8_t)R->st_ref; break;
                case 2: if (*s < 255) (*s)++; break;
                case 3: if (*s > 0) (*s)--; break;
                case 4: (*s)++; break;
                case 5: (*s)--; break;
                default: *s = (uint8_t)~*s; break;
            }
        }
    }
    return mask;
}

/* ---- one draw: what stays the same for all its triangles ---- */
typedef struct Draw {
    Ren *R;
    Shader *sh;
    Stage *ps;
    int nin, map[64], reg[64], flat[64];
    int writes_colour, multi;
    Bind vb, pb;
    Samp vs_samp[64], ps_samp[64];
    Cell plain[10][LANES];      /* without a pixel shader: inputs u, v, layer, r, g, b, a */
    int dim, front;
} Draw;
typedef struct Vtx { double x, y; float z, iw; const float *v; } Vtx;
typedef struct Plane { double c, dx, dy; } Plane;

static const float lane_x[LANES] = {0,1,2,3,4,5,6,7,0,1,2,3,4,5,6,7,0,1,2,3,4,5,6,7,0,1,2,3,4,5,6,7,0,1,2,3,4,5,6,7,0,1,2,3,4,5,6,7,0,1,2,3,4,5,6,7,0,1,2,3,4,5,6,7};
static const float lane_y[LANES] = {0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,2,2,2,2,2,2,2,2,3,3,3,3,3,3,3,3,4,4,4,4,4,4,4,4,5,5,5,5,5,5,5,5,6,6,6,6,6,6,6,6,7,7,7,7,7,7,7,7};
static void spread(Cell *o, const Plane *p, double x, double y) {
    const float c = (float)(p->c + p->dx * x + p->dy * y), dx = (float)p->dx, dy = (float)p->dy;
    LOOP_HINT for (int i = 0; i < LANES; i++) o[i].f = c + lane_x[i] * dx + lane_y[i] * dy;
}
/* the pixels `mask` of the block at (bx, by); pl: planes of z, 1/w and the inputs; persp: the inputs were divided by w */
static void shade(Draw *D, int bx, int by, uint64_t mask, const Plane *pl, int persp, const float *flat) {
    Ren *R = D->R;
    Stage *g = D->ps;
    Cell z[LANES], iw[LANES], w[LANES];
    const double x = bx + 0.5, y = by + 0.5;
    const int need_z = R->ds && (R->dcmp != CMP_ALWAYS || R->dwrite), late = g && (g->discards || g->writes_depth);
    if (need_z || g) spread(z, &pl[0], x, y);
    if (!late) { mask = tests(R, bx, by, mask, &z[0].f); if (!mask) return; }
    if (!D->writes_colour && !late) return;
    if (persp) { spread(iw, &pl[1], x, y); for (int i = 0; i < LANES; i++) w[i].f = 1.0f / iw[i].f; }
    for (int k = 0; k < D->nin; k++) {
        Cell *o = g ? g->r[D->reg[k]] : D->plain[k];
        if (D->flat[k] || D->map[k] < 0) { Cell v; v.f = D->map[k] < 0 ? 0.0f : flat[D->map[k]]; for (int i = 0; i < LANES; i++) o[i] = v; continue; }
        spread(o, &pl[2 + k], x, y);
        if (persp) LOOP_HINT for (int i = 0; i < LANES; i++) o[i].f *= w[i].f;
    }
    if (!g) {
        Cell c[4][LANES];
        const Samp *s = D->ps_samp;
        if (s->dim == 0 && s->px && !s->srgb && s->lv == &s->one && s->s.min == s->s.mag) sample_plain(s, D->plain[0], D->plain[1], s->s.min, c);
        else {
            const Ins o = {O_TEX, 4, 0, 3, 0, 0, s->dim << TX_DIM};
            Cell r[8][LANES];
            memcpy(r[0], D->plain[0], sizeof *r); memcpy(r[1], D->plain[1], sizeof *r); memcpy(r[2], D->plain[2], sizeof *r);
            r[3][0].i = 0;
            tex_op(&o, r, &D->pb);
            memcpy(c, r[4], sizeof c);
        }
        for (int k = 0; k < 4; k++) LOOP_HINT for (int i = 0; i < LANES; i++) c[k][i].f *= D->plain[3 + k][i].f;
        for (int t = 0; t < R->nt; t++) write_block(R, &R->tg[t], bx, by, mask, (const Cell (*)[LANES])c);
        return;
    }
    Cell (*r)[LANES] = g->r;
    const float ys = R->window ? -1.0f : 1.0f, yo = R->window ? (float)R->h : 0.0f;
    uint64_t quads = mask;      /* whole groups of 2 x 2, for the derivatives */
    quads |= (quads & 0x5555555555555555ull) << 1 | (quads & 0xAAAAAAAAAAAAAAAAull) >> 1;
    quads |= (quads & 0x00FF00FF00FF00FFull) << 8 | (quads & 0xFF00FF00FF00FF00ull) >> 8;
    for (int i = 0; i < LANES; i++) {
        r[0][i].i = -(int32_t)(quads >> i & 1);
        r[g->disc][i].i = 0;
        r[g->fragcoord][i].f = (float)bx + 0.5f + lane_x[i];
        r[g->fragcoord + 1][i].f = ((float)by + 0.5f + lane_y[i]) * ys + yo;
        r[g->fragcoord + 2][i] = z[i];
        r[g->fragcoord + 3][i].f = persp ? iw[i].f : (float)pl[1].c;
        r[g->facing][i].i = D->front;
    }
    memset(r[g->fragout[0]], 0, 32 * sizeof *r);
    if (g->writes_depth) memcpy(r[g->fragdepth], z, sizeof z);
    D->pb.fuel = 1L << 20;
    run_code(g->main, r, &D->pb);
    if (late) {
        for (int i = 0; i < LANES; i++) if (r[g->disc][i].i) mask &= ~(1ull << i);
        mask = tests(R, bx, by, mask, g->writes_depth ? &r[g->fragdepth][0].f : &z[0].f);
        if (!mask || !D->writes_colour) return;
    }
    for (int t = 0; t < R->nt; t++) write_block(R, &R->tg[t], bx, by, mask, (const Cell (*)[LANES])&r[g->fragout[D->multi ? t : 0]]);
}

/* ---- triangles in pixel coordinates ---- */
static Plane plane(const double *X, const double *Y, double area, double a, double b, double c) {
    Plane p;
    p.dx = ((b - a) * (Y[2] - Y[0]) - (c - a) * (Y[1] - Y[0])) / area;
    p.dy = ((c - a) * (X[1] - X[0]) - (b - a) * (X[2] - X[0])) / area;
    p.c = a - p.dx * X[0] - p.dy * Y[0];
    return p;
}
static void raster(Draw *D, const Vtx *a, const Vtx *b, const Vtx *c, const float *flat) {
    Ren *R = D->R;
    int64_t ex[3], ey[3];
    double X[3], Y[3];
    const Vtx *v[3] = {a, b, c};
    for (int i = 0; i < 3; i++) { if (!isfinite(v[i]->x) || !isfinite(v[i]->y)) return; ex[i] = llrint(v[i]->x * 256.0); ey[i] = llrint(v[i]->y * 256.0); }
    int64_t area = (ex[1] - ex[0]) * (ey[2] - ey[0]) - (ex[2] - ex[0]) * (ey[1] - ey[0]);
    if (area == 0) return;
    D->front = -(int)((area < 0) != (R->cw != 0));      /* counterclockwise as one sees it: negative here, where y goes down */
    if (R->cull == 1 ? !D->front : R->cull == 2 && D->front) return;      /* 1: the back is culled, 2: the front */
    if (area < 0) {
        const int64_t t = ex[1], u = ey[1];
        ex[1] = ex[2]; ex[2] = t; ey[1] = ey[2]; ey[2] = u;
        v[1] = c; v[2] = b;
        area = -area;
    }
    int64_t x0 = ex[0], x1 = ex[0], y0 = ey[0], y1 = ey[0];
    for (int i = 1; i < 3; i++) { if (ex[i] < x0) x0 = ex[i]; if (ex[i] > x1) x1 = ex[i]; if (ey[i] < y0) y0 = ey[i]; if (ey[i] > y1) y1 = ey[i]; }
    x0 = (x0 + 127) >> 8; x1 = (x1 + 128) >> 8; y0 = (y0 + 127) >> 8; y1 = (y1 + 128) >> 8;      /* pixels whose centres may lie inside: [x0, x1) */
    if (x0 < R->cx0) x0 = R->cx0;
    if (y0 < R->cy0) y0 = R->cy0;
    if (x1 > R->cx1) x1 = R->cx1;
    if (y1 > R->cy1) y1 = R->cy1;
    if (x0 >= x1 || y0 >= y1) return;
    for (int i = 0; i < 3; i++) { X[i] = (double)ex[i] / 256.0; Y[i] = (double)ey[i] / 256.0; }
    const double fa = (double)area / 65536.0;
    const float w0 = v[0]->iw, w1 = v[1]->iw, w2 = v[2]->iw;
    const int persp = w0 != w1 || w0 != w2;
    Plane pl[2 + 64];
    pl[0] = plane(X, Y, fa, (double)v[0]->z, (double)v[1]->z, (double)v[2]->z);
    if (persp) pl[1] = plane(X, Y, fa, (double)w0, (double)w1, (double)w2); else pl[1] = (Plane){(double)w0, 0, 0};
    for (int k = 0; k < D->nin; k++) {
        const int m = D->map[k];
        if (m < 0) continue;
        double p = (double)v[0]->v[m], q = (double)v[1]->v[m], r = (double)v[2]->v[m];
        if (persp) { p *= (double)w0; q *= (double)w1; r *= (double)w2; }
        pl[2 + k] = plane(X, Y, fa, p, q, r);
    }
    int64_t E[3], sx[3], sy[3];      /* the three edges at the centre of pixel (0, 0), and their steps */
    for (int i = 0; i < 3; i++) {
        const int j = (i + 1) % 3;
        const int64_t dx = ex[j] - ex[i], dy = ey[j] - ey[i];
        sx[i] = -dy * 256; sy[i] = dx * 256;
        E[i] = dx * (128 - ey[i]) - dy * (128 - ex[i]) - !(dy < 0 || (dy == 0 && dx > 0));
    }
    for (int64_t by = y0 & ~7; by < y1; by += 8) for (int64_t bx = x0 & ~7; bx < x1; bx += 8) {
        int64_t e[3];
        int in = 1, out = 0;
        for (int i = 0; i < 3; i++) {
            e[i] = E[i] + bx * sx[i] + by * sy[i];
            const int64_t lo = (sx[i] < 0 ? 7 * sx[i] : 0) + (sy[i] < 0 ? 7 * sy[i] : 0), hi = (sx[i] > 0 ? 7 * sx[i] : 0) + (sy[i] > 0 ? 7 * sy[i] : 0);
            if (e[i] + hi < 0) out = 1;
            if (e[i] + lo < 0) in = 0;
        }
        if (out) continue;
        uint64_t m = ~0ull;
        if (!in) {
            m = 0;
            for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) {
                const int64_t p = (e[0] + i * sx[0] + j * sy[0]) | (e[1] + i * sx[1] + j * sy[1]) | (e[2] + i * sx[2] + j * sy[2]);
                m |= (uint64_t)(p >= 0) << (8 * j + i);
            }
        }
        if (bx < x0 || bx + 8 > x1) { uint64_t row = 0; for (int i = 0; i < 8; i++) if (bx + i >= x0 && bx + i < x1) row |= 1u << i; m &= row * 0x0101010101010101ull; }
        if (by < y0 || by + 8 > y1) for (int j = 0; j < 8; j++) if (by + j < y0 || by + j >= y1) m &= ~(0xFFull << (8 * j));
        if (m) shade(D, (int)bx, (int)by, m, pl, persp, flat);
    }
}
static void to_window(const Ren *R, const float *c, Vtx *o) {
    const double iw = 1.0 / (double)c[3];
    o->x = ((double)c[0] * iw * 0.5 + 0.5) * R->w;
    o->y = (R->window ? 0.5 - (double)c[1] * iw * 0.5 : (double)c[1] * iw * 0.5 + 0.5) * R->h;
    o->z = (float)((double)c[2] * iw * 0.5 + 0.5);
    o->iw = (float)iw;
    o->v = c;
}
static void quad_px(Draw *D, const Vtx *v, double x0, double y0, double x1, double y1, double x2, double y2, double x3, double y3) {
    Vtx q[4] = {v[0], v[0], v[1], v[1]};
    if (D->R->window) { const double e = 1.0 / 256; y0 += e; y1 += e; y2 += e; y3 += e; }      /* a window's rows count from its bottom: so do ties */
    q[0].x = x0; q[0].y = y0; q[1].x = x1; q[1].y = y1; q[2].x = x2; q[2].y = y2; q[3].x = x3; q[3].y = y3;
    raster(D, &q[0], &q[1], &q[2], v[1].v);
    raster(D, &q[0], &q[2], &q[3], v[1].v);
}
static void wire(Draw *D, const Vtx *a, const Vtx *b) {      /* one pixel wide */
    const double dx = b->x - a->x, dy = b->y - a->y;
    const Vtx v[2] = {*a, *b};
    if (fabs(dx) >= fabs(dy)) quad_px(D, v, a->x, a->y - 0.5, a->x, a->y + 0.5, b->x, b->y + 0.5, b->x, b->y - 0.5);
    else quad_px(D, v, a->x - 0.5, a->y, a->x + 0.5, a->y, b->x + 0.5, b->y, b->x - 0.5, b->y);
}
static float side(const float *c, int p) {      /* how far a vertex is inside of clipping plane p */
    switch (p) {
        case 0: return c[3] - 1e-6f; case 1: return c[2] + c[3]; case 2: return c[3] - c[2];
        case 3: return 64.0f * c[3] - c[0]; case 4: return 64.0f * c[3] + c[0]; case 5: return 64.0f * c[3] - c[1]; default: return 64.0f * c[3] + c[1];
    }
}
static void triangle(Draw *D, const float *a, const float *b, const float *c, int stride) {
    const Ren *R = D->R;
    Vtx v[3];
    int cut = 0;
    for (int p = 0; p < 7; p++) {
        const int x = side(a, p) < 0.0f, y = side(b, p) < 0.0f, z = side(c, p) < 0.0f;
        if (x && y && z) return;
        if (x || y || z) cut |= 1 << p;
    }
    if (!cut) {
        if (!(a[3] > 0.0f && b[3] > 0.0f && c[3] > 0.0f)) return;      /* not numbers */
        to_window(R, a, &v[0]); to_window(R, b, &v[1]); to_window(R, c, &v[2]);
        if (R->wire) { D->front = -1; wire(D, &v[0], &v[1]); wire(D, &v[1], &v[2]); wire(D, &v[2], &v[0]); }
        else raster(D, &v[0], &v[1], &v[2], c);
        return;
    }
    float buf[2][12][VMAX];
    int n = 3, k = 0;
    memcpy(buf[0][0], a, (size_t)stride * sizeof *a); memcpy(buf[0][1], b, (size_t)stride * sizeof *a); memcpy(buf[0][2], c, (size_t)stride * sizeof *a);
    for (int p = 0; p < 7; p++) if (cut >> p & 1) {
        int m = 0;
        for (int i = 0; i < n; i++) {
            const float *s = buf[k][i], *t = buf[k][(i + 1) % n];
            const float ds = side(s, p), dt = side(t, p);
            if (ds >= 0.0f && m < 12) memcpy(buf[!k][m++], s, (size_t)stride * sizeof *s);
            if ((ds >= 0.0f) != (dt >= 0.0f) && m < 12) { const float f = ds / (ds - dt); for (int j = 0; j < stride; j++) buf[!k][m][j] = s[j] + (t[j] - s[j]) * f; m++; }
        }
        k = !k; n = m;
        if (n < 3) return;
    }
    Vtx p[12];
    for (int i = 0; i < n; i++) to_window(R, buf[k][i], &p[i]);
    if (R->wire) { D->front = -1; for (int i = 0; i < n; i++) wire(D, &p[i], &p[(i + 1) % n]); return; }
    for (int i = 2; i < n; i++) raster(D, &p[0], &p[i - 1], &p[i], c);
}

/* ---- a draw call ---- */
/* base: where the numbers begin that p points into, n: how many there are; buf: they are kept in this buffer */
typedef struct Attr { const char *name; const float *p; int stride, comps, step; const float *base; size_t n; GBuf *buf; } Attr;
static void mat_mul(const float *a, const float *b, float *o) {
    float r[16];
    for (int c = 0; c < 4; c++) for (int i = 0; i < 4; i++) { float s = 0.0f; for (int k = 0; k < 4; k++) s += a[k * 4 + i] * b[c * 4 + k]; r[c * 4 + i] = s; }
    memcpy(o, r, sizeof r);
}
static void fetch(const Attr *a, int v, int inst, float *o) {
    o[0] = o[1] = o[2] = 0.0f; o[3] = 1.0f;
    if (!a) return;
    const float *p = a->p + (size_t)(a->step ? inst : v) * (size_t)a->stride;
    for (int i = 0; i < a->comps; i++) o[i] = p[i];
}
/* what LÖVE tells every program */
typedef struct Base { float model[16], proj[16], mvp[16], normal[9], screen[4]; } Base;
static void make_base(const Ren *R, const float *model, Base *b) {
    float *proj = b->proj, *n = b->normal;
    memset(b, 0, sizeof *b);
    memcpy(b->model, model, sizeof b->model);
    proj[0] = 2.0f / (float)R->w; proj[5] = (R->window ? -2.0f : 2.0f) / (float)R->h; proj[10] = -0.1f; proj[15] = 1.0f;
    proj[12] = -1.0f; proj[13] = R->window ? 1.0f : -1.0f;
    mat_mul(proj, model, b->mvp);
    {   /* the inverse of the upper 3 x 3, transposed */
        const float *m = model;
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
            const int i1 = (i + 1) % 3, i2 = (i + 2) % 3, j1 = (j + 1) % 3, j2 = (j + 2) % 3;
            n[i * 3 + j] = m[i1 * 4 + j1] * m[i2 * 4 + j2] - m[i1 * 4 + j2] * m[i2 * 4 + j1];
        }
        const float det = m[0] * n[0] + m[1] * n[1] + m[2] * n[2];
        for (int i = 0; i < 9; i++) n[i] /= det;
    }
    b->screen[0] = (float)R->w; b->screen[1] = (float)R->h; b->screen[2] = R->window ? -1.0f : 1.0f; b->screen[3] = R->window ? (float)R->h : 0.0f;
}
static void stage_ready(Stage *g, const Ren *R, const float *model, Samp *samp, Bind *b, const SpValue *tex, SpValue main_tex) {
    Base k_;
    Cell c[16];
    make_base(R, model, &k_);
#define TELL(reg, from) do { memcpy(c, from, sizeof(from)); uni_set(g, reg, c, (int)(sizeof(from) / sizeof *(from))); } while (0)
    TELL(g->u_model, k_.model); TELL(g->u_proj, k_.proj); TELL(g->u_mvp, k_.mvp); TELL(g->u_normal, k_.normal); TELL(g->u_screen, k_.screen);
#undef TELL
    for (int i = 0; i < g->nslots; i++) samp_of(tex[i], &samp[i]);
    const int k = uni_find(g, "MainTex");
    if (k >= 0) samp_of(main_tex, &samp[g->uni[k].slot]);
    b->s = samp; b->ysign = R->window ? -1.0f : 1.0f; b->fuel = 1L << 20;
    if (g->dirty) { run_code(g->pre, g->r, b); g->dirty = 0; }
}
#include "gpu.inc"
/* prim: 0 triangles, 1 points; idx NULL: the vertices in order; ib: idx is of this buffer */
static int draw(VM *vm, Ren *R, int prim, int nv, const Attr *at, int nat, const uint32_t *idx, GBuf *ib, int ni, int instances, const float *model, const float *constant, SpValue main_tex, float size) {
    static _Thread_local Draw *D;
    if (!R->nt && !R->ds) return vm_set_error(vm, E_VALUE, "the renderer has no target");
    if (nv <= 0) return 0;
    if (G.on) return gpu_draw(vm, R, prim, nv, at, nat, idx, ib, ni, instances, model, constant, main_tex, size);
    if (!D && !(D = calloc(1, sizeof *D))) return no_memory(vm);
    Shader *sh = sh_peek(R->hold[MAX_TARGETS + 1]);
    Stage *vs = sh ? sh->vs : NULL, *ps = sh ? sh->ps : NULL;
    R->draws++;
    D->R = R; D->sh = sh; D->ps = ps;
    D->writes_colour = R->mask != 0 && !R->st_op && R->nt > 0;
    D->multi = ps && ps->multi;
    if (vs) stage_ready(vs, R, model, D->vs_samp, &D->vb, sh->tex[0], main_tex);
    if (ps) stage_ready(ps, R, model, D->ps_samp, &D->pb, sh->tex[1], main_tex);
    else { samp_of(main_tex, &D->ps_samp[0]); D->pb.s = D->ps_samp; D->pb.ysign = 1.0f; }
    D->nin = 0;
    if (ps) for (int i = 0; i < ps->nin; i++) for (int j = 0; j < ps->in[i].size; j++) { D->map[D->nin] = sh->map[D->nin]; D->reg[D->nin] = ps->in[i].reg + j; D->flat[D->nin++] = ps->in[i].flat; }
    else {
        int uv = 4, col = 8, off = 4;
        if (vs) for (int j = 0; j < vs->nout; j++) { if (strcmp(vs->out[j].name, "VaryingTexCoord") == 0) uv = off; if (strcmp(vs->out[j].name, "VaryingColor") == 0) col = off; off += vs->out[j].size; }
        for (int j = 0; j < 7; j++) { D->map[j] = j < 3 ? uv + j : col + j - 3; D->flat[j] = 0; }
        D->nin = 7;
    }
    int stride = 12;
    if (vs) { stride = 4; for (int j = 0; j < vs->nout; j++) stride += vs->out[j].size; if (stride > 4 + 64) return vm_set_error(vm, E_VALUE, "too many varyings"); }
    const size_t need = (size_t)nv * (size_t)(stride + 1);
    if (need > R->capout) { free(R->vout); R->vout = malloc(need * sizeof *R->vout); R->capout = R->vout ? need : 0; if (!R->vout) return no_memory(vm); }
    const Attr *bpos = NULL, *buv = NULL, *bcol = NULL;
    for (int i = 0; i < nat; i++) { if (strcmp(at[i].name, "VertexPosition") == 0) bpos = &at[i]; else if (strcmp(at[i].name, "VertexTexCoord") == 0) buv = &at[i]; else if (strcmp(at[i].name, "VertexColor") == 0) bcol = &at[i]; }
    float proj[16] = {0}, mvp[16];
    proj[0] = 2.0f / (float)R->w; proj[5] = (R->window ? -2.0f : 2.0f) / (float)R->h; proj[10] = -0.1f; proj[15] = 1.0f; proj[12] = -1.0f; proj[13] = R->window ? 1.0f : -1.0f;
    mat_mul(proj, model, mvp);
    float *psz = R->vout + (size_t)nv * (size_t)stride;      /* point sizes */
    for (int inst = 0; inst < instances; inst++) {
        if (!vs) for (int i = 0; i < nv; i++) {
            float p[4], *o = R->vout + (size_t)i * 12;
            fetch(bpos, i, inst, p);
            for (int k = 0; k < 4; k++) o[k] = mvp[k] * p[0] + mvp[4 + k] * p[1] + mvp[8 + k] * p[2] + mvp[12 + k] * p[3];
            fetch(buv, i, inst, o + 4);
            if (bcol) fetch(bcol, i, inst, o + 8); else o[8] = o[9] = o[10] = o[11] = 1.0f;
            for (int k = 0; k < 4; k++) o[8 + k] *= constant[k];
            psz[i] = size;
        } else for (int from = 0; from < nv; from += LANES) {
            const int n = nv - from < LANES ? nv - from : LANES;
            Cell (*r)[LANES] = vs->r;
            for (int k = 0; k < vs->nin; k++) {
                const GLink *in = &vs->in[k];
                const Attr *a = NULL;
                for (int j = 0; j < nat; j++) if (strcmp(at[j].name, in->name) == 0) a = &at[j];
                const int cc = strcmp(in->name, "ConstantColor") == 0, white = !a && strcmp(in->name, "VertexColor") == 0;
                for (int i = 0; i < n; i++) {
                    float p[4];
                    if (cc) memcpy(p, constant, sizeof p); else if (white) p[0] = p[1] = p[2] = p[3] = 1.0f; else fetch(a, from + i, inst, p);
                    for (int j = 0; j < in->size && j < 4; j++) if (in->flat) r[in->reg + j][i].i = (int32_t)p[j]; else r[in->reg + j][i].f = p[j];
                }
            }
            for (int i = 0; i < LANES; i++) { r[0][i].i = -(i < n); r[vs->disc][i].i = 0; r[vs->vid][i].i = from + i; r[vs->iid][i].i = inst; r[vs->psize][i].f = size; }
            D->vb.fuel = 1L << 20;
            run_code(vs->main, r, &D->vb);
            for (int i = 0; i < n; i++) {
                float *o = R->vout + (size_t)(from + i) * (size_t)stride;
                for (int k = 0; k < 4; k++) *o++ = r[vs->pos + k][i].f;
                for (int k = 0; k < vs->nout; k++) for (int j = 0; j < vs->out[k].size; j++) *o++ = r[vs->out[k].reg + j][i].f;
                psz[from + i] = r[vs->psize][i].f;
            }
        }
        const int count = idx ? ni : nv;
#define AT(i) (R->vout + (size_t)(idx ? (int)idx[i] : (i)) * (size_t)stride)
        if (prim == 1) for (int i = 0; i < count; i++) {
            const float *p = AT(i);
            Vtx v[2];
            const float s = psz[idx ? (int)idx[i] : i];
            if (!(p[3] > 0.0f) || p[2] < -p[3] || p[2] > p[3]) continue;
            to_window(R, p, &v[0]);
            v[1] = v[0];
            double x0 = v[0].x - (double)s * 0.5, y0 = v[0].y - (double)s * 0.5, x1 = x0 + (double)s, y1 = y0 + (double)s;
            if (s <= 1.0f) { x0 = floor(v[0].x); y0 = floor(v[0].y); x1 = x0 + 1.0; y1 = y0 + 1.0; }
            const int cull = R->cull;
            R->cull = 0;
            quad_px(D, v, x0, y0, x0, y1, x1, y1, x1, y0);
            R->cull = cull;
        } else for (int i = 0; i + 2 < count; i += 3) triangle(D, AT(i), AT(i + 1), AT(i + 2), stride);
#undef AT
    }
    return 0;
}

/* ---- geometry ---- */
static int room(Ren *R, int v, int i) {
    if (R->oom) return 0;
    if (R->nv + v > R->capv) {
        const int c = (R->nv + v) * 2 + 64;
        float *a = realloc(R->pos, (size_t)c * 2 * sizeof *a), *b, *d;
        if (a) R->pos = a;
        b = realloc(R->uv, (size_t)c * 3 * sizeof *b);
        if (b) R->uv = b;
        d = realloc(R->col, (size_t)c * 4 * sizeof *d);
        if (d) R->col = d;
        if (!a || !b || !d) { R->oom = 1; return 0; }
        R->capv = c;
    }
    if (R->ni + i > R->capi) {
        const int c = (R->ni + i) * 2 + 64;
        uint32_t *a = realloc(R->idx, (size_t)c * sizeof *a);
        if (!a) { R->oom = 1; return 0; }
        R->idx = a; R->capi = c;
    }
    return 1;
}
static inline float down(float x) { const int i = (int)x; return (float)(i - (x < (float)i)); }      /* floorf of what is no large number */
static void vert(Ren *R, float x, float y, float u, float v, float l, const float *c) {
    if (!room(R, 1, 0)) return;
    const size_t n = (size_t)R->nv++;
    R->pos[2 * n] = x; R->pos[2 * n + 1] = y;
    R->uv[3 * n] = u; R->uv[3 * n + 1] = v; R->uv[3 * n + 2] = l;
    for (int i = 0; i < 4; i++) R->col[4 * n + (size_t)i] = down(clamp01(c[i]) * 255.0f + 0.5f) / 255.0f;
}
static void tri3(Ren *R, int a, int b, int c) { if (!room(R, 0, 3)) return; R->idx[R->ni++] = (uint32_t)a; R->idx[R->ni++] = (uint32_t)b; R->idx[R->ni++] = (uint32_t)c; }
/* what was collected, through the matrix: LÖVE does this before the shader sees the vertices, whose own matrix is then the identity */
static int flush(VM *vm, Ren *R, int prim, SpValue tex, float size) {
    static const float one[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, white[4] = {1, 1, 1, 1};
    const int nv = R->nv, ni = R->ni;
    R->nv = R->ni = 0;
    if (R->oom) { R->oom = 0; return no_memory(vm); }
    if (nv == 0) return 0;
    const float *m = R->m;
    Attr at[3] = {{"VertexPosition", R->pos, 2, 2, 0, NULL, 0, NULL}, {"VertexColor", R->col, 4, 4, 0, NULL, 0, NULL}, {"VertexTexCoord", R->uv, 3, 3, 0, NULL, 0, NULL}};
    float *deep = NULL;
    if (R->affine) for (int i = 0; i < nv; i++) { const float x = R->pos[2 * i], y = R->pos[2 * i + 1]; R->pos[2 * i] = m[0] * x + m[4] * y + m[12]; R->pos[2 * i + 1] = m[1] * x + m[5] * y + m[13]; }
    else {
        if (!(deep = malloc((size_t)nv * 3 * sizeof *deep))) return no_memory(vm);
        for (int i = 0; i < nv; i++) {
            const float x = R->pos[2 * i], y = R->pos[2 * i + 1];
            for (int k = 0; k < 3; k++) deep[3 * i + k] = m[k] * x + m[4 + k] * y + m[12 + k];
        }
        at[0].p = deep; at[0].stride = at[0].comps = 3;
    }
    const int bad = G.on ? !R->nt && !R->ds ? vm_set_error(vm, E_VALUE, "the renderer has no target") : gpu_add(vm, R, prim, nv, deep, ni, tex, size)
        : draw(vm, R, prim, nv, at, tex.type == T_NIL ? 2 : 3, prim ? NULL : R->idx, NULL, ni, 1, one, white, tex, size);
    free(deep);
    return bad;
}
typedef struct P2 { float x, y; } P2;
static float scale_of(const Ren *R) { return (hypotf(R->m[0], R->m[1]) + hypotf(R->m[4], R->m[5])) * 0.5f; }
static int circle_points(const Ren *R, float rx, float ry) { const float n = sqrtf((rx + ry) / 2.0f * 20.0f * scale_of(R)); return n > 8.0f ? n < 20000.0f ? (int)n : 20000 : 8; }
static float cross2(P2 a, P2 b) { return a.x * b.y - a.y * b.x; }
static P2 normal2(P2 a, float k) { return (P2){-a.y * k, a.x * k}; }
static P2 unit2(P2 a, float k) { const float l = hypotf(a.x, a.y); return l > 0.0f ? (P2){a.x * k / l, a.y * k / l} : a; }
/* a line of the given width with LÖVE's joins (src/modules/graphics/Polyline.cpp): two vertices a corner, and for smooth lines a rim one pixel
 * wide that fades out. Returns 0 when there is no memory. */
typedef struct Line { P2 *at, *off; int n, cap; } Line;
static void line_put(Line *l, P2 p, P2 o) {
    if (l->n == l->cap) return;      /* (made large enough) */
    l->at[l->n] = p; l->off[l->n++] = o;
}
static P2 neg2(P2 a) { return (P2){-a.x, -a.y}; }
static void line_edge(Line *l, int join, P2 *seg, float *len, P2 *nor, P2 a, P2 b, float hw) {
    const P2 s = {b.x - a.x, b.y - a.y};
    const float sl = hypotf(s.x, s.y);
    if (join == 0) {
        line_put(l, a, *nor); line_put(l, a, neg2(*nor));
        *seg = s; *len = sl; *nor = normal2(s, hw / sl);
        line_put(l, a, *nor); line_put(l, a, neg2(*nor));
        return;
    }
    if (sl == 0.0f) return;
    const P2 sn = normal2(s, hw / sl);
    const float det = cross2(*seg, s);
    if (fabsf(det) / (*len * sl) < 0.05f) {      /* going on, or back */
        line_put(l, a, *nor); line_put(l, a, neg2(*nor));
        if (seg->x * s.x + seg->y * s.y < 0.0f) { line_put(l, a, neg2(*nor)); line_put(l, a, *nor); }
    } else {
        const float k = cross2((P2){sn.x - nor->x, sn.y - nor->y}, s) / det;
        const P2 d = {nor->x + seg->x * k, nor->y + seg->y * k};
        if (join == 2) { line_put(l, a, d); line_put(l, a, neg2(d)); }
        else if (det > 0.0f) { line_put(l, a, d); line_put(l, a, neg2(*nor)); line_put(l, a, d); line_put(l, a, neg2(sn)); }
        else { line_put(l, a, *nor); line_put(l, a, neg2(d)); line_put(l, a, sn); line_put(l, a, neg2(d)); }
    }
    *seg = s; *len = sl; *nor = sn;
}
static void strip(Ren *R, const P2 *p, int n, int rim) {
    const int b = R->nv;
    float c[4];
    memcpy(c, R->color, sizeof c);
    for (int i = 0; i < n; i++) { c[3] = rim && (i & 1) ? 0.0f : R->color[3]; vert(R, p[i].x, p[i].y, 0, 0, 0, c); }
    for (int i = 2; i < n; i++) if (i & 1) tri3(R, b + i - 1, b + i - 2, b + i); else tri3(R, b + i - 2, b + i - 1, b + i);
}
static void quads4(Ren *R, const P2 *p, int n, int rim) {
    float c[4];
    memcpy(c, R->color, sizeof c);
    for (int i = 0; i + 3 < n; i += 4) {
        const int b = R->nv;
        for (int k = 0; k < 4; k++) { c[3] = rim && k > 1 ? 0.0f : R->color[3]; vert(R, p[i + k].x, p[i + k].y, 0, 0, 0, c); }
        tri3(R, b, b + 1, b + 2); tri3(R, b + 2, b + 1, b + 3);
    }
}
static void polyline(Ren *R, const P2 *p, int n) {
    if (n < 2) return;
    const float px = 1.0f / fmaxf(scale_of(R), 1e-6f);
    const int smooth = R->smooth, join = R->join;
    const float hw = R->lw * 0.5f - (smooth ? px * 0.3f : 0.0f);
    const int loops = p[0].x == p[n - 1].x && p[0].y == p[n - 1].y;
    Line l = {NULL, NULL, 0, 4 * n + 8};
    P2 *mem2 = malloc((size_t)l.cap * 14 * sizeof *mem2);
    if (!mem2) { R->oom = 1; return; }
    l.at = mem2; l.off = mem2 + l.cap;
    P2 *v = mem2 + 2 * (size_t)l.cap, *o = v + l.cap;
    P2 seg = loops ? (P2){p[0].x - p[n - 2].x, p[0].y - p[n - 2].y} : (P2){p[1].x - p[0].x, p[1].y - p[0].y};
    float len = hypotf(seg.x, seg.y);
    P2 nor = normal2(seg, hw / len);
    for (int i = 0; i + 1 < n; i++) line_edge(&l, join, &seg, &len, &nor, p[i], p[i + 1], hw);
    line_edge(&l, join, &seg, &len, &nor, p[n - 1], loops ? p[1] : (P2){p[n - 1].x + seg.x, p[n - 1].y + seg.y}, hw);
    int c = l.n, k = 0;
    for (int i = 0; i < c; i++) v[i] = (P2){l.at[i].x + l.off[i].x, l.at[i].y + l.off[i].y};
    if (join == 0) {
        if (smooth) for (int i = 2; i + 3 < c; i += 4) {
            const P2 s = unit2((P2){v[i].x - v[i + 2].x, v[i].y - v[i + 2].y}, px), t = unit2((P2){v[i].x - v[i + 1].x, v[i].y - v[i + 1].y}, px);
            const P2 q0 = {v[i].x + s.x + t.x, v[i].y + s.y + t.y}, q1 = {v[i + 1].x + s.x - t.x, v[i + 1].y + s.y - t.y};
            const P2 q3 = {v[i + 3].x - s.x - t.x, v[i + 3].y - s.y - t.y}, q2 = {v[i + 2].x - s.x + t.x, v[i + 2].y - s.y + t.y};
            const P2 r[16] = {v[i], v[i + 1], q0, q1, v[i + 1], v[i + 3], q1, q3, v[i + 3], v[i + 2], q3, q2, v[i + 2], v[i], q2, q0};
            memcpy(o + k, r, sizeof r);
            k += 16;
        }
        quads4(R, v + 2, c - 4, 0);
        quads4(R, o, k, 1);
    } else {
        if (smooth && c > 3) {
            for (int i = 0; i + 1 < c; i += 2) { const P2 u = unit2(l.off[i], px); o[i] = v[i]; o[i + 1] = (P2){v[i].x + u.x, v[i].y + u.y}; }
            for (int i = 0; i + 1 < c; i += 2) { const int j = c - i - 1; const P2 u = unit2(l.off[j], px); o[c + i] = v[j]; o[c + i + 1] = (P2){v[j].x + u.x, v[j].y + u.y}; }
            k = 2 * c;
            if (!loops) {
                k += 2;
                P2 s = unit2((P2){o[1].x - o[3].x, o[1].y - o[3].y}, px);
                o[1].x += s.x; o[1].y += s.y; o[k - 3].x += s.x; o[k - 3].y += s.y;
                s = unit2((P2){o[c - 1].x - o[c - 3].x, o[c - 1].y - o[c - 3].y}, px);
                o[c - 1].x += s.x; o[c - 1].y += s.y; o[c + 1].x += s.x; o[c + 1].y += s.y;
                o[k - 2] = o[0]; o[k - 1] = o[1];
            }
        }
        strip(R, v, c, 0);
        strip(R, o, k, 1);
    }
    free(mem2);
}
static void fan(Ren *R, const P2 *p, int n) {
    const int b = R->nv;
    for (int i = 0; i < n; i++) vert(R, p[i].x, p[i].y, 0, 0, 0, R->color);
    for (int i = 2; i < n; i++) tri3(R, b, b + i - 1, b + i);
}

/* ---- methods ---- */
static int nums(VM *vm, const SpValue *a, int n, float *o) { for (int i = 0; i < n; i++) { double d = 0.0; if (arg_num(vm, a[i], &d)) return 1; o[i] = (float)d; } return 0; }
/* a part of the state: when it changes, what was collected for the graphics card is drawn first */
#define SET(field, v) do { const int v_ = (v); if (R->field != v_) { gpu_settle(); R->field = v_; G.dirty = 1; } } while (0)
static int rm_set_color(VM *vm, int argc, SpValue *argv, SpValue *ret) { REN(); if (nums(vm, argv + 1, 4, R->color)) return 1; for (int i = 0; i < 4; i++) R->color[i] = clamp01(R->color[i]); return 0; }
static int rm_set_matrix(VM *vm, int argc, SpValue *argv, SpValue *ret) {      /* 6 numbers as for a canvas, or all 16, column by column */
    REN();
    float m[16];
    if (argc == 17) { if (nums(vm, argv + 1, 16, R->m)) return 1; R->affine = 0; return 0; }
    if (argc != 7) return vm_set_error(vm, E_TYPE, "set_matrix takes 6 or 16 numbers");
    if (nums(vm, argv + 1, 6, m)) return 1;
    memset(R->m, 0, sizeof R->m);
    R->m[0] = m[0]; R->m[1] = m[1]; R->m[4] = m[2]; R->m[5] = m[3]; R->m[12] = m[4]; R->m[13] = m[5]; R->m[10] = R->m[15] = 1.0f;
    R->affine = 1;
    return 0;
}
int ren_set(SpValue v, const double *m, const double *col) {
    if (v.type != T_NATIVE || AS_NATIVE(v)->cls != &ren_class) return 0;
    Ren *R = AS_NATIVE(v)->data;
    if (m) {
        memset(R->m, 0, sizeof R->m);
        R->m[0] = (float)m[0]; R->m[1] = (float)m[1]; R->m[4] = (float)m[2]; R->m[5] = (float)m[3]; R->m[12] = (float)m[4]; R->m[13] = (float)m[5]; R->m[10] = R->m[15] = 1.0f;
        R->affine = 1;
    }
    if (col) for (int i = 0; i < 4; i++) R->color[i] = clamp01((float)col[i]);
    return 1;
}
static int rm_set_blend(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    REN();
    if (argv[1].type == T_STRING) for (int i = 0; i < BL_COUNT; i++) if (strcmp(AS_STR(argv[1])->dp, blend_names[i]) == 0) { SET(blend, i); return 0; }
    return vm_set_error(vm, E_VALUE, "unknown blend mode");
}
static int rm_set_line(VM *vm, int argc, SpValue *argv, SpValue *ret) { REN(); if (nums(vm, argv + 1, 1, &R->lw) || arg_int(vm, argv[2], 0, 2, &R->join)) return 1; R->smooth = sp_truthy(argv[3]); return 0; }
static int rm_set_clip(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    REN();
    int v[4];
    for (int i = 0; i < 4; i++) if (arg_int(vm, argv[1 + i], -(1 << 28), 1 << 28, &v[i])) return 1;
    SET(cx0, v[0] < 0 ? 0 : v[0]); SET(cy0, v[1] < 0 ? 0 : v[1]);
    SET(cx1, v[0] + v[2] > R->w ? R->w : v[0] + v[2]); SET(cy1, v[1] + v[3] > R->h ? R->h : v[1] + v[3]);
    return 0;
}
static int rm_clear_clip(VM *vm, int argc, SpValue *argv, SpValue *ret) { REN(); SET(cx0, 0); SET(cy0, 0); SET(cx1, R->w); SET(cy1, R->h); return 0; }
/* target(list of [picture, layer, level], depth/stencil picture or nil, layer, level, is it the window?) */
static int rm_target(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    REN();
    if (argv[1].type != T_ARRAY || AS_ARRAY(argv[1])->len > MAX_TARGETS) return vm_set_error(vm, E_TYPE, "targets must be an array of at most %d", MAX_TARGETS);
    const SArray *a = AS_ARRAY(argv[1]);
    int w = 0, h = 0;
    Target tg[MAX_TARGETS];
    for (int i = 0; i < a->len; i++) {
        const SpValue e = array_get(a, i);
        Area r;
        if (e.type != T_ARRAY || AS_ARRAY(e)->len != 3) return vm_set_error(vm, E_TYPE, "a target is [picture, layer, level]");
        if (area(vm, array_get(AS_ARRAY(e), 0), array_get(AS_ARRAY(e), 1), array_get(AS_ARRAY(e), 2), &r)) return 1;
        if (r.t && r.t->store == ST_DEPTH) return vm_set_error(vm, E_VALUE, "a depth buffer cannot hold colours");
        if (i && (r.w != w || r.h != h)) return vm_set_error(vm, E_VALUE, "all targets must have the same size");
        w = r.w; h = r.h;
        tg[i] = (Target){r.c, r.t, r.at, r.z, r.l};
    }
    Area d = {NULL, NULL, w, h, 0, 0, 0};
    if (argv[2].type != T_NIL) {
        if (area(vm, argv[2], argv[3], argv[4], &d)) return 1;
        if (!d.t || d.t->store != ST_DEPTH || (a->len && (d.w != w || d.h != h))) return vm_set_error(vm, E_VALUE, "the depth/stencil buffer does not fit the targets");
    }
    gpu_settle();
    G.dirty = G.moved = 1;
    for (int i = 0; i < MAX_TARGETS; i++) hold(vm, argv[0], i, i < a->len ? array_get(AS_ARRAY(array_get(a, i)), 0) : v_nil());
    hold(vm, argv[0], MAX_TARGETS, argv[2]);
    memcpy(R->tg, tg, (size_t)a->len * sizeof *tg);
    R->nt = (int)a->len;
    R->ds = d.t; R->ds_at = d.at; R->ds_z = d.z; R->ds_l = d.l;
    R->w = d.w; R->h = d.h;
    R->window = sp_truthy(argv[5]);
    R->cx0 = R->cy0 = 0; R->cx1 = R->w; R->cy1 = R->h;
    return 0;
}
static int cmp_arg(VM *vm, SpValue v, int *out) { return arg_int(vm, v, CMP_LESS, CMP_NEVER, out); }
static int rm_set_stencil(VM *vm, int argc, SpValue *argv, SpValue *ret) {      /* set_stencil(comparison, value, operation) */
    REN();
    int c, ref, op;
    if (cmp_arg(vm, argv[1], &c) || arg_int(vm, argv[2], -(1 << 30), 1 << 30, &ref) || arg_int(vm, argv[3], 0, 6, &op)) return 1;
    SET(st_cmp, c); SET(st_ref, ref); SET(st_op, op);
    return 0;
}
static int rm_set_depth(VM *vm, int argc, SpValue *argv, SpValue *ret) { REN(); int c; if (cmp_arg(vm, argv[1], &c)) return 1; SET(dcmp, c); SET(dwrite, sp_truthy(argv[2])); return 0; }
/* set_raster(colour mask as bits, cull: 0 none 1 back 2 front, clockwise is the front, wireframe) */
static int rm_set_raster(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    REN();
    int m, c;
    if (arg_int(vm, argv[1], 0, 15, &m) || arg_int(vm, argv[2], 0, 2, &c)) return 1;
    SET(mask, m); SET(cull, c); SET(cw, sp_truthy(argv[3])); SET(wire, sp_truthy(argv[4]));
    return 0;
}
static int rm_set_shader(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    REN();
    if (argv[1].type != T_NIL && !sh_peek(argv[1])) return vm_set_error(vm, E_TYPE, "expected a shader, not %s", type_name(argv[1]));
    if (sh_peek(R->hold[MAX_TARGETS + 1]) != sh_peek(argv[1])) gpu_settle();
    hold(vm, argv[0], MAX_TARGETS + 1, argv[1]);
    return 0;
}
/* clear(target or -1 for all, [r, g, b, a] or nil, stencil or nil, depth or nil): inside the clip box */
static int rm_clear(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    REN();
    int which = 0, st = 0;
    float c[4], z = 0.0f;
    if (arg_int(vm, argv[1], -1, MAX_TARGETS - 1, &which)) return 1;
    if (argv[2].type != T_NIL) {
        if (argv[2].type != T_ARRAY || AS_ARRAY(argv[2])->len < 4) return vm_set_error(vm, E_TYPE, "a colour is [r, g, b, a]");
        for (int i = 0; i < 4; i++) { const SpValue v = array_get(AS_ARRAY(argv[2]), i); if (nums(vm, &v, 1, &c[i])) return 1; }
    }
    if (G.on) {
        const int s = argv[3].type != T_NIL, d = argv[4].type != T_NIL;
        if ((s && arg_int(vm, argv[3], -(1 << 30), 1 << 30, &st)) || (d && nums(vm, &argv[4], 1, &z))) return 1;
        z = clamp01(z);
        return R->nt || R->ds ? gpu_clear(vm, R, which, argv[2].type != T_NIL ? c : NULL, s ? &st : NULL, d ? &z : NULL) : 0;
    }
    if (argv[2].type != T_NIL) {
        for (int t = 0; t < R->nt; t++) {
            if (which >= 0 && t != which) continue;
            const Target *g = &R->tg[t];
            float e[4];
            memcpy(e, c, sizeof e);
            if (g->t && g->t->fmt == F_SRGBA8) for (int k = 0; k < 3; k++) e[k] = to_srgb(clamp01(e[k]));
            for (int y = R->cy0; y < R->cy1; y++) for (int x = R->cx0; x < R->cx1; x++) {
                const size_t at = g->at + (size_t)y * (size_t)R->w + (size_t)x;
                float v[4], o[4];
                memcpy(v, e, sizeof v);
                if (R->mask != 15) { if (g->c) argb_to(g->c->px[at], o); else tex_get(g->t, at, o); for (int k = 0; k < 4; k++) if (!(R->mask >> k & 1)) v[k] = o[k]; }
                if (g->c) g->c->px[at] = argb_of(v); else tex_put(g->t, at, v);
            }
        }
    }
    if (R->ds) {
        const int s = argv[3].type != T_NIL, d = argv[4].type != T_NIL;
        if ((s && arg_int(vm, argv[3], -(1 << 30), 1 << 30, &st)) || (d && nums(vm, &argv[4], 1, &z))) return 1;
        for (int y = R->cy0; y < R->cy1; y++) for (int x = R->cx0; x < R->cx1; x++) {
            const size_t at = R->ds_at + (size_t)y * (size_t)R->w + (size_t)x;
            if (s) R->ds->s[at] = (uint8_t)st;
            if (d) R->ds->z[at] = clamp01(z);
        }
    }
    return 0;
}
static int rm_clear_rgba(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    SArray *a = vm_new_array(vm, 4);
    *ret = v_obj(T_ARRAY, a);
    for (int i = 0; i < 4; i++) if (array_push(vm, a, argv[1 + i])) return 1;
    SpValue v[5] = {argv[0], v_int(-1), *ret, v_nil(), v_nil()}, none = v_nil();
    const int bad = rm_clear(vm, 5, v, &none);
    *ret = none;
    return bad;
}
static int outline_or_fan(VM *vm, Ren *R, int fill, const P2 *p, int n) { if (fill) fan(R, p, n); else polyline(R, p, n); return flush(vm, R, 0, v_nil(), 1.0f); }
static int rm_poly(VM *vm, int argc, SpValue *argv, SpValue *ret) {      /* poly(fill, [x, y, ...], closed) */
    REN();
    if (argv[2].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "points must be an array of numbers, not %s", type_name(argv[2]));
    const SArray *a = AS_ARRAY(argv[2]);
    int n = (int)(a->len / 2);
    const int fill = sp_truthy(argv[1]);
    if (a->len > 2000000) return vm_set_error(vm, E_VALUE, "too many points");
    if (n < 2) return 0;
    P2 *p = malloc(((size_t)n + 1) * sizeof *p);
    if (!p) return no_memory(vm);
    for (int i = 0; i < n; i++) { const SpValue v[2] = {array_get(a, 2 * i), array_get(a, 2 * i + 1)}; if (nums(vm, v, 2, &p[i].x)) { free(p); return 1; } }
    if (!fill && sp_truthy(argv[3])) { p[n] = p[0]; n++; }
    const int bad = outline_or_fan(vm, R, fill, p, n);
    free(p);
    return bad;
}
/* shape(fill, kind, a, b, c, d, e, f[, segments]): as the canvas' */
static int rm_shape(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    REN();
    const float pi = 3.14159265358979f;
    const int fill = sp_truthy(argv[1]);
    int kind = 0, seg = 0, n = 0;
    float v[6];
    if (arg_int(vm, argv[2], 0, 2, &kind) || nums(vm, argv + 3, 6, v) || (argc > 9 && argv[9].type != T_NIL && arg_int(vm, argv[9], 0, 100000, &seg))) return 1;
    static P2 *p;      /* kept: asking the system for so much memory for every shape costs more than drawing it */
    if (!p && !(p = malloc(120000 * sizeof *p))) return no_memory(vm);
    const float x = v[0], y = v[1];
    if (kind == 0) {
        const float w = v[2], h = v[3];
        float rx = v[4], ry = v[5];
        if (rx <= 0.0f || ry <= 0.0f) { const P2 q[5] = {{x, y}, {x, y + h}, {x + w, y + h}, {x + w, y}, {x, y}}; memcpy(p, q, sizeof q); n = 5; }
        else {
            int s = seg > 0 ? seg : circle_points(R, fminf(rx, fabsf(w / 2)), fminf(ry, fabsf(h / 2)));
            if (w >= 0.02f) rx = fminf(rx, w / 2.0f - 0.01f);
            if (h >= 0.02f) ry = fminf(ry, h / 2.0f - 0.01f);
            s = s / 4 > 1 ? s / 4 : 1;
            const float half = pi / 2, step = half / ((float)s + 1.0f);
            for (int k = 0; k < 4; k++) {      /* the four corners */
                float t = (float)k * half;
                for (int i = 0; i <= s + 2; i++, t += step) {
                    P2 *q = &p[k * (s + 2) + i];
                    q->x = k == 0 || k == 3 ? x + rx * (1 - cosf(t)) : x + w - rx * (1 + cosf(t));
                    q->y = k < 2 ? y + ry * (1 - sinf(t)) : y + h - ry * (1 + sinf(t));
                }
            }
            n = 4 * (s + 2) + 1;
            p[n - 1] = p[0];
        }
    } else {
        float a0 = 0.0f, a1 = 2 * pi;
        int form = -1, s = seg;
        if (kind == 2) {
            a0 = v[3]; a1 = v[4]; form = (int)v[5];
            if (a0 == a1) return 0;
            if (s <= 0) { float k = (float)circle_points(R, v[2], v[2]); const float an = fabsf(a0 - a1); if (an < 2 * pi) k *= an / (2 * pi); s = (int)(k + 0.5f); }
            if (s <= 0) return 0;
            if (fabsf(a0 - a1) >= 2 * pi) { form = -1; a0 = 0.0f; a1 = 2 * pi; }
        }
        const float rx = v[2], ry = kind == 2 ? v[2] : v[3];
        if (form < 0) {
            if (s <= 0) s = seg ? 1 : circle_points(R, rx, ry);
            float t = 0.0f;
            if (fill) p[n++] = (P2){x, y};
            const int f = n;
            for (int i = 0; i < s; i++, t += 2 * pi / (float)s) p[n++] = (P2){x + rx * cosf(t), y + ry * sinf(t)};
            p[n++] = p[f];
        } else {
            const float step = (a1 - a0) / (float)s;
            if (!fill && form == 2 && fabsf(a0 - a1) < 4 * pi / 180) form = 1;
            if (fill && form == 1) form = 2;
            if (form == 0) p[n++] = (P2){x, y};
            const int f = 0;
            float t = a0;
            for (int i = 0; i <= s; i++, t += step) p[n++] = (P2){x + rx * cosf(t), y + ry * sinf(t)};
            if (form != 1) p[n++] = p[f];
        }
    }
    const int bad = outline_or_fan(vm, R, fill, p, n);
    return bad;
}
static int rm_points(VM *vm, int argc, SpValue *argv, SpValue *ret) {      /* points([x, y, ...], size) */
    REN();
    float size = 1.0f;
    if (argv[1].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "points must be an array of numbers, not %s", type_name(argv[1]));
    const SArray *a = AS_ARRAY(argv[1]);
    if (nums(vm, &argv[2], 1, &size)) return 1;
    for (int64_t i = 0; i + 1 < a->len; i += 2) { const SpValue v[2] = {array_get(a, i), array_get(a, i + 1)}; float p[2]; if (nums(vm, v, 2, p)) { R->nv = R->ni = 0; return 1; } vert(R, p[0], p[1], 0, 0, 0, R->color); }
    return flush(vm, R, 1, v_nil(), size);
}
/* a picture put in place: v = x, y, r, sx, sy, ox, oy, kx, ky, then the part qx, qy, qw, qh of a picture of rw x rh */
static void put_quad(Ren *R, const float *v, float rw, float rh, float layer, const float *c) {
    const float cs = cosf(v[2]), sn = sinf(v[2]), sx = v[3], sy = v[4], kx = v[7], ky = v[8];
    const float a = cs * sx - ky * sn * sy, b = sn * sx + ky * cs * sy, d = kx * cs * sx - sn * sy, e = kx * sn * sx + cs * sy;
    const float x = v[0] - v[5] * a - v[6] * d, y = v[1] - v[5] * b - v[6] * e;
    const float w = v[11], h = v[12], u0 = v[9] / rw, v0 = v[10] / rh, u1 = (v[9] + w) / rw, v1 = (v[10] + h) / rh;
    const int n = R->nv;
    vert(R, x, y, u0, v0, layer, c); vert(R, d * h + x, e * h + y, u0, v1, layer, c); vert(R, a * w + x, b * w + y, u1, v0, layer, c); vert(R, a * w + d * h + x, b * w + e * h + y, u1, v1, layer, c);
    tri3(R, n, n + 1, n + 2); tri3(R, n + 2, n + 1, n + 3);
}
/* the same for the graphics card when it only joins what is being collected (as most pictures do): the vertices go straight there. 0: it does not */
static int put_quad_on(const Ren *R, const float *v, float rw, float rh, float layer, const float *col, SpValue tex) {
    if (!G.on || G.nv == 0 || G.R != R || G.prim != 0 || !R->affine || G.tex == NULL || G.nv > 60000 || G.nv + 4 > G.capv || G.ni + 6 > G.capi || R->nv != 0 || R->oom) return 0;
    if (tex.type != T_NATIVE || (AS_NATIVE(tex)->data != (void *)G.tex->c && AS_NATIVE(tex)->data != (void *)G.tex->t)) return 0;
    const int turned = v[2] < 0.0f || v[2] > 0.0f || v[2] != v[2];
    const float cs = turned ? cosf(v[2]) : 1.0f, sn = turned ? sinf(v[2]) : 0.0f, sx = v[3], sy = v[4], kx = v[7], ky = v[8], *const m = R->m;
    const float a = cs * sx - ky * sn * sy, b = sn * sx + ky * cs * sy, d = kx * cs * sx - sn * sy, e = kx * sn * sx + cs * sy;
    const float x = v[0] - v[5] * a - v[6] * d, y = v[1] - v[5] * b - v[6] * e;
    const float w = v[11], h = v[12], u0 = v[9] / rw, v0 = v[10] / rh, u1 = (v[9] + w) / rw, v1 = (v[10] + h) / rh;
    const float px[4] = {x, d * h + x, a * w + x, a * w + d * h + x}, py[4] = {y, e * h + y, b * w + y, b * w + e * h + y};
    uint8_t c[4];
    for (int i = 0; i < 4; i++) c[i] = (uint8_t)(clamp01(col[i]) * 255.0f + 0.5f);
    BVert *o = G.v + G.nv;
    for (int i = 0; i < 4; i++, o++) {
        o->x = m[0] * px[i] + m[4] * py[i] + m[12]; o->y = m[1] * px[i] + m[5] * py[i] + m[13]; o->z = 0.0f;
        o->u = i > 1 ? u1 : u0; o->v = i & 1 ? v1 : v0; o->l = layer;
        memcpy(o->c, c, 4);
    }
    uint32_t *const k = G.i + G.ni, n = (uint32_t)G.nv;
    k[0] = n; k[1] = n + 1; k[2] = n + 2; k[3] = n + 2; k[4] = n + 1; k[5] = n + 3;
    G.nv += 4; G.ni += 6;
    return 1;
}
static int size_of(VM *vm, SpValue o, float *w, float *h) {
    const Canvas *c = canvas_raw(o);
    const Tex *t = tex_peek(o);
    if (!c && !t) return vm_set_error(vm, E_TYPE, "expected a picture, not %s", type_name(o));
    *w = (float)(c ? c->w : t->w); *h = (float)(c ? c->h : t->h);
    return 0;
}
/* image(src, 13 numbers[, reference width, height, layer]) */
static int rm_image(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    REN();
    float v[13], q[3] = {1, 1, 0};
    if (size_of(vm, argv[1], &q[0], &q[1]) || nums(vm, argv + 2, 13, v)) return 1;
    if (argc > 15 && argc < 18) return vm_set_error(vm, E_TYPE, "image takes 14 or 17 arguments");
    if (argc > 15 && nums(vm, argv + 15, 3, q)) return 1;
    if (put_quad_on(R, v, q[0], q[1], q[2], R->color, argv[1])) return 0;
    put_quad(R, v, q[0], q[1], q[2], R->color);
    return flush(vm, R, 0, argv[1], 1.0f);
}
/* images(src, data, n[, extra or nil: for every image reference width, height, layer[, as text]]): as the canvas'. The matrix and the colour
 * reach the shader, as they do with LÖVE's sprite batches */
static int rm_images(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    REN();
    int n = 0;
    float ref[2];
    const SArray *x = NULL;
    if (size_of(vm, argv[1], &ref[0], &ref[1]) || arg_int(vm, argv[3], 0, 1 << 28, &n)) return 1;
    if (argv[2].type != T_ARRAY || AS_ARRAY(argv[2])->len < (int64_t)n * 17) return vm_set_error(vm, E_TYPE, "data must be an array of 17 numbers an image");
    if (argc > 4 && argv[4].type == T_ARRAY) { x = AS_ARRAY(argv[4]); if (x->len < (int64_t)n * 3) return vm_set_error(vm, E_TYPE, "extra must hold 3 numbers an image"); }
    const SArray *a = AS_ARRAY(argv[2]);
    for (int k = 0; k < n; k++) {
        float v[17], q[3] = {ref[0], ref[1], 0};
        if (a->h.xt == T_FLOAT && array_packed(a)) for (int i = 0; i < 17; i++) v[i] = (float)((const double *)a->data)[(int64_t)k * 17 + i];
        else for (int i = 0; i < 17; i++) { const SpValue e = array_get(a, (int64_t)k * 17 + i); if (nums(vm, &e, 1, &v[i])) { R->nv = R->ni = 0; return 1; } }
        for (int i = 0; x && i < 3; i++) { const SpValue e = array_get(x, (int64_t)k * 3 + i); if (nums(vm, &e, 1, &q[i])) { R->nv = R->ni = 0; return 1; } }
        if (argc > 5 && sp_truthy(argv[5])) {      /* glyphs: a pixel of their empty border around them */
            v[5] += 1; v[6] += 1; v[9] -= 1; v[10] -= 1; v[11] += 2; v[12] += 2;
        }
        put_quad(R, v, q[0], q[1], q[2], v + 13);
    }
    if (argc > 5 && sp_truthy(argv[5])) {
        for (int i = 0; i < R->nv; i++) for (int k = 0; k < 4; k++) R->col[4 * i + k] = down(R->col[4 * i + k] * R->color[k] * 255.0f + 0.5f) / 255.0f;
        for (int i = 0; i < R->nv; i++) for (int k = 0; k < 2; k++) R->uv[3 * i + k] = down(R->uv[3 * i + k] * 65535.0f) / 65535.0f;      /* LÖVE keeps them in 16 bits */
        return flush(vm, R, 0, argv[1], 1.0f);
    }
    const int nv = R->nv, ni = R->ni;
    R->nv = R->ni = 0;
    if (R->oom) { R->oom = 0; return no_memory(vm); }
    const Attr at[3] = {{"VertexPosition", R->pos, 2, 2, 0, R->pos, (size_t)nv * 2, NULL}, {"VertexColor", R->col, 4, 4, 0, R->col, (size_t)nv * 4, NULL}, {"VertexTexCoord", R->uv, 3, 3, 0, R->uv, (size_t)nv * 3, NULL}};
    return draw(vm, R, 0, nv, at, 3, R->idx, NULL, ni, 1, R->m, R->color, argv[1], 1.0f);
}
static int read_floats(VM *vm, SpValue v, size_t n, float *o, int pad) {      /* from an array or a typed array; pad: what is missing is 0 */
    if (pad) {
        const size_t have = v.type == T_ARRAY ? (size_t)AS_ARRAY(v)->len : typed_is(v) ? (size_t)typed_len(v) : 0;
        if (have < n) { memset(o + have, 0, (n - have) * sizeof *o); n = have; }
    }
    if (v.type == T_ARRAY) {
        const SArray *a = AS_ARRAY(v);
        if ((size_t)a->len < n) return vm_set_error(vm, E_VALUE, "too few vertex numbers: %lld of %zu", (long long)a->len, n);
        for (size_t i = 0; i < n; i++) { const SpValue e = array_get(a, (int64_t)i); if (nums(vm, &e, 1, &o[i])) return 1; }
        return 0;
    }
    if (!typed_is(v) || (size_t)typed_len(v) < n) return vm_set_error(vm, E_VALUE, "too few vertex numbers");
    for (size_t i = 0; i < n; i++) { SpValue e = v_nil(); if (!typed_peek(v, v_int((int64_t)i), &e) || nums(vm, &e, 1, &o[i])) return vm_set_error(vm, E_VALUE, "bad vertex numbers"); }
    return 0;
}
/* verts(src or nil, points?, attributes, vertices, indices or nil, instances, point size): an attribute is
 * [name, numbers, offset, stride, components, per instance?]; the numbers must reach for every vertex (or instance) */
static int rm_verts(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    REN();
    int nv = 0, inst = 1, ni = 0, bad = 0, nat = 0;
    float size = 1.0f;
    if (argv[3].type != T_ARRAY || AS_ARRAY(argv[3])->len > MAX_ATTR) return vm_set_error(vm, E_TYPE, "attributes must be an array of at most %d", MAX_ATTR);
    if (argv[1].type != T_NIL && !canvas_raw(argv[1]) && !tex_peek(argv[1])) return vm_set_error(vm, E_TYPE, "expected a picture, not %s", type_name(argv[1]));
    if (arg_int(vm, argv[4], 0, 1 << 26, &nv) || arg_int(vm, argv[6], 0, 1 << 26, &inst) || nums(vm, &argv[7], 1, &size)) return 1;
    Attr at[MAX_ATTR];
    SpValue src[MAX_ATTR];
    float *buf[MAX_ATTR];
    uint32_t *idx = NULL;
    GBuf *ib = buf_peek(argv[5]);
    const SArray *a = AS_ARRAY(argv[3]);
    for (int i = 0; i < a->len && !bad; i++) {
        const SpValue e = array_get(a, i);
        int off = 0, stride = 0, comps = 0;
        if (e.type != T_ARRAY || AS_ARRAY(e)->len != 6 || array_get(AS_ARRAY(e), 0).type != T_STRING) { bad = vm_set_error(vm, E_TYPE, "bad attribute"); break; }
        const SArray *q = AS_ARRAY(e);
        if (arg_int(vm, array_get(q, 2), 0, 4096, &off) || arg_int(vm, array_get(q, 3), 1, 4096, &stride) || arg_int(vm, array_get(q, 4), 1, 4, &comps)) { bad = 1; break; }
        const int step = sp_truthy(array_get(q, 5)), count = step ? inst : nv;
        int same = -1;
        src[nat] = array_get(q, 1);
        for (int j = 0; j < nat; j++) if (src[j].type == src[nat].type && src[j].as.o == src[nat].as.o && at[j].stride == stride && at[j].step == step) same = j;
        if (off + comps > stride) { bad = vm_set_error(vm, E_VALUE, "bad attribute"); break; }
        buf[nat] = NULL;
        GBuf *gb = buf_peek(src[nat]);
        if (gb && gb->idx) { bad = vm_set_error(vm, E_TYPE, "bad attribute"); break; }
        const size_t all = (size_t)count * (size_t)stride;
        if (gb && gb->n >= all) { at[nat++] = (Attr){AS_STR(array_get(q, 0))->dp, gb->f + off, stride, comps, step, gb->f, gb->n, gb}; continue; }
        if (gb) {      /* too few: the rest is 0 */
            if (!(buf[nat] = calloc(all + 1, sizeof(float)))) { bad = no_memory(vm); break; }
            memcpy(buf[nat], gb->f, gb->n * sizeof(float));
            at[nat] = (Attr){AS_STR(array_get(q, 0))->dp, buf[nat] + off, stride, comps, step, buf[nat], all, NULL};
            src[nat++] = v_nil();
            continue;
        }
        if (same < 0) {
            const size_t n = all;
            buf[nat] = malloc((n + 1) * sizeof(float));
            if (!buf[nat]) { bad = no_memory(vm); break; }
            nat++;
            if (read_floats(vm, src[nat - 1], n, buf[nat - 1], 1)) { bad = 1; break; }
            at[nat - 1] = (Attr){AS_STR(array_get(q, 0))->dp, buf[nat - 1] + off, stride, comps, step, buf[nat - 1], n, NULL};
        } else { at[nat] = (Attr){AS_STR(array_get(q, 0))->dp, NULL, stride, comps, step, NULL, all, NULL}; for (int j = same; j >= 0; j--) if (buf[j] && src[j].as.o == src[nat].as.o && at[j].stride == stride && at[j].step == step) { at[nat].p = buf[j] + off; at[nat].base = buf[j]; } nat++; }
    }
    if (!bad && ib) {
        if (!ib->idx) bad = vm_set_error(vm, E_TYPE, "bad indices");
        else if (ib->n && ib->top >= (uint32_t)nv) bad = vm_set_error(vm, E_INDEX, "bad vertex index");
        ni = (int)ib->n;
    } else if (!bad && argv[5].type == T_ARRAY) {
        const SArray *q = AS_ARRAY(argv[5]);
        ni = (int)q->len;
        idx = malloc(((size_t)ni + 1) * sizeof *idx);
        if (!idx) bad = no_memory(vm);
        for (int i = 0; i < ni && !bad; i++) { const SpValue e = array_get(q, i); if (e.type != T_INT || e.as.i < 0 || e.as.i >= nv) bad = vm_set_error(vm, E_INDEX, "bad vertex index"); else idx[i] = (uint32_t)e.as.i; }
    }
    if (!bad) bad = draw(vm, R, sp_truthy(argv[2]), nv, at, nat, ib ? ib->idx : idx, ib, ni, inst, R->m, R->color, argv[1], size);
    for (int i = 0; i < nat; i++) free(buf[i]);
    free(idx);
    return bad;
}
/* mesh(src or nil, [8 numbers a vertex], indices): as the canvas' */
static int rm_mesh(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    REN();
    if (argv[2].type != T_ARRAY || argv[3].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "mesh needs arrays of vertices and indices");
    const SArray *a = AS_ARRAY(argv[2]), *x = AS_ARRAY(argv[3]);
    const int nv = (int)(a->len / 8), ni = (int)x->len;
    float *f = malloc(((size_t)nv * 8 + 1) * sizeof *f);
    uint32_t *idx = malloc(((size_t)ni + 1) * sizeof *idx);
    int bad = !f || !idx ? no_memory(vm) : read_floats(vm, argv[2], (size_t)nv * 8, f, 0);
    for (int i = 0; i < ni && !bad; i++) { const SpValue e = array_get(x, i); if (e.type != T_INT || e.as.i < 0 || e.as.i >= nv) bad = vm_set_error(vm, E_INDEX, "bad vertex index"); else idx[i] = (uint32_t)e.as.i; }
    if (!bad) { const Attr at[3] = {{"VertexPosition", f, 8, 2, 0, f, (size_t)nv * 8, NULL}, {"VertexTexCoord", f + 2, 8, 2, 0, f, (size_t)nv * 8, NULL}, {"VertexColor", f + 4, 8, 4, 0, f, (size_t)nv * 8, NULL}}; bad = draw(vm, R, 0, nv, at, 3, idx, NULL, ni, 1, R->m, R->color, argv[1], 1.0f); }
    free(f); free(idx);
    return bad;
}
static int rm_width(VM *vm, int argc, SpValue *argv, SpValue *ret) { REN(); *ret = v_int(R->w); return 0; }
static int rm_height(VM *vm, int argc, SpValue *argv, SpValue *ret) { REN(); *ret = v_int(R->h); return 0; }
static int rm_settle(VM *vm, int argc, SpValue *argv, SpValue *ret) { REN(); gpu_settle(); return 0; }
static int rm_draws(VM *vm, int argc, SpValue *argv, SpValue *ret) { REN(); gpu_settle(); *ret = v_int(R->draws); R->draws = 0; return 0; }
static const NativeDesc ren_methods[] = {
    {"target", 6, 6, rm_target}, {"set_color", 5, 5, rm_set_color}, {"set_matrix", 7, 17, rm_set_matrix}, {"set_blend", 2, 2, rm_set_blend}, {"set_line", 4, 4, rm_set_line}, {"set_clip", 5, 5, rm_set_clip},
    {"clear_clip", 1, 1, rm_clear_clip}, {"set_stencil", 4, 4, rm_set_stencil}, {"set_depth", 3, 3, rm_set_depth}, {"set_raster", 5, 5, rm_set_raster}, {"set_shader", 2, 2, rm_set_shader},
    {"clear", 5, 5, rm_clear}, {"clear_rgba", 5, 5, rm_clear_rgba}, {"poly", 4, 4, rm_poly}, {"shape", 9, 10, rm_shape}, {"points", 3, 3, rm_points}, {"image", 15, 18, rm_image}, {"images", 4, 6, rm_images},
    {"verts", 8, 8, rm_verts}, {"mesh", 4, 4, rm_mesh}, {"width", 1, 1, rm_width}, {"height", 1, 1, rm_height}, {"draws", 1, 1, rm_draws}, {"settle", 1, 1, rm_settle}, {NULL, 0, 0, NULL}};
static const NativeClass ren_class = {"renderer", ren_methods, ren_release, ren_trace};
static void ren_forget(const Ren *R) { if (G.R == R) { G.R = NULL; G.nv = G.ni = 0; } if (G.was == R) G.was = NULL; }

/* ---- numbers that are drawn again and again ---- */
static void buf_release(void *self) {
    GBuf *b = self;
    if (b->id && G.on && b->gen == G.gen) G.DeleteBuffers(1, &b->id);
    free(b->f); free(b->idx);
    memset(b, 0, sizeof *b);
}
static const NativeDesc buf_methods[] = {{NULL, 0, 0, NULL}};
static const NativeClass buf_class = {"buffer", buf_methods, buf_release, NULL};
static GBuf *buf_peek(SpValue v) { return v.type == T_NATIVE && AS_NATIVE(v)->cls == &buf_class ? (GBuf *)AS_NATIVE(v)->data : NULL; }
/* buffer([numbers]): the numbers of vertices for verts() */
static int g_buffer(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    const size_t n = argv[0].type == T_ARRAY ? (size_t)AS_ARRAY(argv[0])->len : typed_is(argv[0]) ? (size_t)typed_len(argv[0]) : 0;
    SNativeObj *o = vm_new_native_obj(vm, &buf_class, sizeof(GBuf));
    GBuf *b = o->data;
    *ret = v_obj(T_NATIVE, o);
    if (!(b->f = malloc((n + 1) * sizeof(float)))) return no_memory(vm);
    b->n = n;
    return read_floats(vm, argv[0], n, b->f, 0);
}
/* indices([whole numbers]): the order of the vertices for verts() */
static int g_indices(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "indices takes an array");
    const SArray *a = AS_ARRAY(argv[0]);
    SNativeObj *o = vm_new_native_obj(vm, &buf_class, sizeof(GBuf));
    GBuf *b = o->data;
    *ret = v_obj(T_NATIVE, o);
    if (!(b->idx = malloc(((size_t)a->len + 1) * sizeof(uint32_t)))) return no_memory(vm);
    b->n = (size_t)a->len;
    for (int64_t i = 0; i < a->len; i++) {
        const SpValue e = array_get(a, i);
        if (e.type != T_INT || e.as.i < 0 || e.as.i > INT32_MAX) return vm_set_error(vm, E_INDEX, "bad vertex index");
        b->idx[i] = (uint32_t)e.as.i;
        if (b->idx[i] > b->top) b->top = b->idx[i];
    }
    return 0;
}
