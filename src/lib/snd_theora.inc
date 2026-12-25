/* Theora video (the Theora I specification), decoded to the bit: part of lib_snd.c, whose Ogg reader it uses. Rows are kept from the bottom up,
 * as in the format; a frame that was never coded is what the one before was */
enum { T_FRAMES = 3 };
typedef struct { int w, h, bw, bh, at; } TPlane;               /* pixels, blocks, number of its first block */
typedef struct {
    int refs;
    int mbw, mbh, fmt, pw, ph, px, py, fnum, fden, nblocks, nsb;
    TPlane p[3];
    int limit[64], ac[64], dc[64];
    uint16_t q[2][3][64][64];                   /* inter or intra, plane, quality, coefficient */
    int16_t huff[80][64][2];                    /* a node's two ways: >= 0 another node, -1 - token a leaf */
    int nnode[80];
    int *order, *sbat;                          /* blocks as they are coded; where each superblock's begin */
    int *mbat;                                  /* macroblocks as they are coded: x | y << 16 */
    uint8_t *own, *pix;                         /* the packets one after the other; three frames of three planes */
    size_t frame_size, plane_at[3];
    struct TPack { size_t at; uint32_t n; uint8_t key; } *pack;
    int npack, shown, cur, last, gold;          /* which of the frames in pix is the newest, and which the last key frame */
    uint8_t *coded, *mode, *qi, *sbflag, *bits;
    int8_t *mv;                                 /* x, y of each block, as read */
    int16_t (*coef)[64];
    uint8_t *ncoef, *tis;
} Theo;
static void theo_drop(Theo *t) {
    if (!t || --t->refs > 0) return;
    free(t->order); free(t->sbat); free(t->mbat); free(t->own); free(t->pix); free(t->pack); free(t->coded); free(t->mode); free(t->qi); free(t->sbflag); free(t->bits); free(t->mv); free(t->coef);
    free(t->ncoef); free(t->tis);
    free(t);
}
static int get(Bits *b, int n) { return n ? (int)bits_get(b, n) : 0; }

static int theo_tree(Theo *t, Bits *b, int h, int depth, int16_t *out) {        /* 0: broken */
    if (depth > 32) return 0;
    if (get(b, 1)) { *out = (int16_t)(-1 - get(b, 5)); return 1; }
    const int k = t->nnode[h];
    if (k >= 64) return 0;
    t->nnode[h]++;
    *out = (int16_t)k;
    return theo_tree(t, b, h, depth + 1, &t->huff[h][k][0]) && theo_tree(t, b, h, depth + 1, &t->huff[h][k][1]);
}
static int theo_setup(Theo *t, const uint8_t *p, size_t n) {
    Bits b = {p, n, 56};
    int k = get(&b, 3);
    for (int i = 0; i < 64; i++) t->limit[i] = get(&b, k);
    k = get(&b, 4) + 1;
    for (int i = 0; i < 64; i++) t->ac[i] = get(&b, k);
    k = get(&b, 4) + 1;
    for (int i = 0; i < 64; i++) t->dc[i] = get(&b, k);
    const int nbm = get(&b, 9) + 1;
    uint8_t (*bm)[64] = malloc((size_t)nbm * 64);
    if (!bm) return 0;
    for (int i = 0; i < nbm; i++) for (int c = 0; c < 64; c++) bm[i][c] = (uint8_t)get(&b, 8);
    int nr[2][3] = {{0}}, size[2][3][64] = {{{0}}}, mat[2][3][65] = {{{0}}}, ok = 1;
    for (int s = 0; s < 6 && ok; s++) {
        const int qt = s / 3, pl = s % 3;
        if (s > 0 && !get(&b, 1)) {
            const int from = qt && get(&b, 1) ? pl : s - 1;
            nr[qt][pl] = nr[from / 3][from % 3];
            memcpy(size[qt][pl], size[from / 3][from % 3], sizeof size[0][0]);
            memcpy(mat[qt][pl], mat[from / 3][from % 3], sizeof mat[0][0]);
            continue;
        }
        int q = 0, r = 0;
        mat[qt][pl][0] = get(&b, ilog((uint32_t)nbm - 1));
        while (q < 63 && r < 63) {
            size[qt][pl][r] = get(&b, ilog((uint32_t)(62 - q))) + 1;
            q += size[qt][pl][r];
            r++;
            mat[qt][pl][r] = get(&b, ilog((uint32_t)nbm - 1));
        }
        for (int i = 0; i <= r; i++) ok &= mat[qt][pl][i] < nbm;
        ok &= q == 63;
        nr[qt][pl] = r;
    }
    for (int s = 0; s < 6 && ok; s++) for (int q = 0; q < 64; q++) {
        const int qt = s / 3, pl = s % 3;
        int r = 0, from = 0;
        while (r < nr[qt][pl] - 1 && from + size[qt][pl][r] < q) from += size[qt][pl][r++];
        const int len = size[qt][pl][r];
        for (int c = 0; c < 64; c++) {
            const int v = (2 * (from + len - q) * bm[mat[qt][pl][r]][c] + 2 * (q - from) * bm[mat[qt][pl][r + 1]][c] + len) / (2 * len);
            const int lo = (c == 0 ? 16 : 8) << qt;
            const int64_t x = (int64_t)(c == 0 ? t->dc[q] : t->ac[q]) * v / 100 * 4;
            t->q[qt][pl][q][c] = (uint16_t)(x > 4096 ? 4096 : x < lo ? lo : x);
        }
    }
    free(bm);
    for (int h = 0; h < 80 && ok; h++) {
        int16_t root = 0;
        ok = theo_tree(t, &b, h, 0, &root);
        if (ok && root < 0) { t->huff[h][0][0] = t->huff[h][0][1] = root; }     /* a tree of one leaf takes no bit; it does not occur */
    }
    return ok && b.pos <= n * 8;
}
static void *cells(size_t n, size_t size) { return calloc(n ? n : 1, size); }
static int theo_shape(Theo *t) {
    static const uint8_t hx[16] = {0, 1, 1, 0, 0, 0, 1, 1, 2, 2, 3, 3, 3, 2, 2, 3}, hy[16] = {0, 0, 1, 1, 2, 3, 3, 2, 2, 3, 3, 2, 1, 1, 0, 0};
    const int half_w = t->fmt == 0 || t->fmt == 2, half_h = t->fmt == 0;
    size_t at = 0;
    t->nblocks = t->nsb = 0;
    for (int i = 0; i < 3; i++) {
        TPlane *p = &t->p[i];
        p->bw = i && half_w ? t->mbw : t->mbw * 2;
        p->bh = i && half_h ? t->mbh : t->mbh * 2;
        p->w = p->bw * 8;
        p->h = p->bh * 8;
        p->at = t->nblocks;
        t->nblocks += p->bw * p->bh;
        t->nsb += (p->bw + 3) / 4 * ((p->bh + 3) / 4);
        t->plane_at[i] = at;
        at += (size_t)p->w * (size_t)p->h;
    }
    t->frame_size = at;
    const size_t nb = (size_t)t->nblocks;
    t->order = cells(nb, sizeof(int));
    t->sbat = cells((size_t)t->nsb + 1, sizeof(int));
    t->mbat = cells((size_t)t->mbw * (size_t)t->mbh, sizeof(int));
    t->pix = cells(at, T_FRAMES);
    t->coded = cells(nb, 1); t->mode = cells(nb, 1); t->qi = cells(nb, 1); t->sbflag = cells((size_t)t->nsb, 1); t->bits = cells(nb + (size_t)t->nsb, 1); t->mv = cells(nb, 2);
    t->coef = cells(nb, sizeof *t->coef);
    t->ncoef = cells(nb, 1); t->tis = cells(nb, 1);
    if (!t->order || !t->sbat || !t->mbat || !t->pix || !t->coded || !t->mode || !t->qi || !t->sbflag || !t->bits || !t->mv || !t->coef || !t->ncoef || !t->tis) return 0;
    int n = 0, sb = 0, m = 0;
    for (int i = 0; i < 3; i++) {
        const TPlane *p = &t->p[i];
        for (int y = 0; y < p->bh; y += 4) for (int x = 0; x < p->bw; x += 4) {
            t->sbat[sb++] = n;
            for (int k = 0; k < 16; k++) if (x + hx[k] < p->bw && y + hy[k] < p->bh) t->order[n++] = p->at + (y + hy[k]) * p->bw + x + hx[k];
        }
    }
    t->sbat[sb] = n;
    static const uint8_t mx[4] = {0, 0, 1, 1}, my[4] = {0, 1, 1, 0};
    for (int y = 0; y < t->mbh; y += 2) for (int x = 0; x < t->mbw; x += 2) for (int k = 0; k < 4; k++) if (x + mx[k] < t->mbw && y + my[k] < t->mbh) t->mbat[m++] = (x + mx[k]) | (y + my[k]) << 16;
    return 1;
}
static Theo *theo_open(const uint8_t *d, size_t n) {
    Ogg o;
    const uint8_t *p;
    size_t k;
    int64_t g;
    int last, ok;
    if (!ogg_begin(&o, d, n, "\x80theora", 7)) return NULL;
    Theo *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->refs = 1;
    t->cur = -1;
    ok = ogg_packet(&o, &p, &k, &g, &last) && k >= 42 && p[7] == 3 && p[8] == 2;
    if (ok) {
        t->mbw = p[10] << 8 | p[11];
        t->mbh = p[12] << 8 | p[13];
        t->pw = p[14] << 16 | p[15] << 8 | p[16];
        t->ph = p[17] << 16 | p[18] << 8 | p[19];
        t->px = p[20];
        t->py = t->mbh * 16 - t->ph - p[21];
        t->fnum = (int)(((uint32_t)p[22] << 24 | (uint32_t)p[23] << 16 | (uint32_t)p[24] << 8 | p[25]) & 0x7fffffff);
        t->fden = (int)(((uint32_t)p[26] << 24 | (uint32_t)p[27] << 16 | (uint32_t)p[28] << 8 | p[29]) & 0x7fffffff);
        t->fmt = p[41] >> 3 & 3;
        ok = t->mbw > 0 && t->mbh > 0 && (int64_t)t->mbw * t->mbh <= 1 << 18 && t->pw > 0 && t->ph > 0 && t->px + t->pw <= t->mbw * 16 && t->py >= 0 && t->fnum > 0 && t->fden > 0 && t->fmt != 1;
    }
    ok = ok && ogg_packet(&o, &p, &k, &g, &last) && k > 7 && p[0] == 0x81 && ogg_packet(&o, &p, &k, &g, &last) && k > 7 && p[0] == 0x82 && theo_setup(t, p, k) && theo_shape(t);
    size_t len = 0, room = 0, cap = 0;
    while (ok && ogg_packet(&o, &p, &k, &g, &last)) {
        if (k > 0 && p[0] & 0x80) continue;
        if ((size_t)t->npack == room) {
            room = room ? room * 2 : 256;
            struct TPack *q = realloc(t->pack, room * sizeof *q);
            if (!q) { ok = 0; break; }
            t->pack = q;
        }
        if (len + k > cap) {
            cap = (len + k) * 2;
            uint8_t *q = realloc(t->own, cap);
            if (!q) { ok = 0; break; }
            t->own = q;
        }
        if (k) memcpy(t->own + len, p, k);
        t->pack[t->npack++] = (struct TPack){len, (uint32_t)k, k > 0 && !(p[0] & 0x40)};
        len += k;
    }
    free(o.join);
    if (!ok || t->npack == 0 || !t->pack[0].key) { theo_drop(t); return NULL; }
    return t;
}

/* runs of equal bits */
static void theo_long(Bits *b, uint8_t *to, int n) {
    static const uint16_t from[7] = {1, 2, 4, 6, 10, 18, 34};
    static const uint8_t more[7] = {0, 1, 1, 2, 3, 4, 12};
    if (n <= 0) return;
    int bit = get(b, 1);
    for (int at = 0; at < n;) {
        int k = 0;
        while (k < 6 && get(b, 1)) k++;
        const int run = from[k] + get(b, more[k]);
        for (int i = 0; i < run && at < n; i++) to[at++] = (uint8_t)bit;
        bit = run == 4129 ? get(b, 1) : !bit;
    }
}
static void theo_short(Bits *b, uint8_t *to, int n) {
    static const uint8_t from[6] = {1, 3, 5, 7, 11, 15}, more[6] = {1, 1, 1, 2, 2, 4};
    if (n <= 0) return;
    int bit = get(b, 1);
    for (int at = 0; at < n; bit = !bit) {
        int k = 0;
        while (k < 5 && get(b, 1)) k++;
        const int run = from[k] + get(b, more[k]);
        for (int i = 0; i < run && at < n; i++) to[at++] = (uint8_t)bit;
    }
}
static void theo_flags(Theo *t, Bits *b) {
    uint8_t *f = t->bits, *part = t->sbflag;
    int n = 0;
    theo_long(b, part, t->nsb);
    for (int i = 0; i < t->nsb; i++) n += !part[i];
    theo_long(b, f, n);
    n = 0;
    for (int i = 0; i < t->nsb; i++) if (!part[i]) part[i] = f[n++] ? 2 : 0;
    n = 0;
    for (int i = 0; i < t->nsb; i++) if (part[i] == 1) n += t->sbat[i + 1] - t->sbat[i];
    theo_short(b, f, n);
    n = 0;
    for (int i = 0; i < t->nsb; i++) for (int k = t->sbat[i]; k < t->sbat[i + 1]; k++) t->coded[t->order[k]] = part[i] == 1 ? f[n++] : part[i] == 2;
}
static int theo_mv(Bits *b, int raw) {
    if (raw) { const int v = get(b, 5); return get(b, 1) ? -v : v; }
    const int k = get(b, 3);
    if (k < 3) return k == 2 ? -1 : k;
    const int v = k < 5 ? k - 1 : k == 5 ? 4 + get(b, 2) : k == 6 ? 8 + get(b, 3) : 16 + get(b, 4);
    return get(b, 1) ? -v : v;
}
static int tenth(int a, int n) { const int h = n / 2; return a < 0 ? -((-a + h) / n) : (a + h) / n; }     /* the mean, halves away from zero */
static void theo_modes(Theo *t, Bits *b) {
    static const uint8_t alpha[6][8] = {{3, 4, 2, 0, 1, 5, 6, 7}, {3, 4, 0, 2, 1, 5, 6, 7}, {3, 2, 4, 0, 1, 5, 6, 7}, {3, 2, 0, 4, 1, 5, 6, 7}, {0, 3, 4, 2, 1, 5, 6, 7}, {0, 5, 3, 4, 2, 1, 6, 7}};
    uint8_t own[8] = {0};
    const int scheme = get(b, 3), nmb = t->mbw * t->mbh, bw = t->p[0].bw;
    if (scheme == 0) for (int i = 0; i < 8; i++) own[get(b, 3)] = (uint8_t)i;
    const uint8_t *al = scheme >= 1 && scheme <= 6 ? alpha[scheme - 1] : own;
    for (int i = 0; i < nmb; i++) {
        const int f = (t->mbat[i] >> 16) * 2 * bw + (t->mbat[i] & 0xffff) * 2;
        int m = 0;
        if (t->coded[f] || t->coded[f + 1] || t->coded[f + bw] || t->coded[f + bw + 1]) {
            if (scheme == 7) m = get(b, 3);
            else { while (m < 7 && get(b, 1)) m++; m = al[m]; }
        }
        t->mode[f] = t->mode[f + 1] = t->mode[f + bw] = t->mode[f + bw + 1] = (uint8_t)m;
    }
    const int raw = get(b, 1), half_w = t->fmt != 3, half_h = t->fmt == 0;
    int l1x = 0, l1y = 0, l2x = 0, l2y = 0;
    for (int i = 0; i < nmb; i++) {
        const int mx = t->mbat[i] & 0xffff, my = t->mbat[i] >> 16, f = my * 2 * bw + mx * 2, m = t->mode[f], at[4] = {f, f + 1, f + bw, f + bw + 1};
        int x[4] = {0}, y[4] = {0};
        if (m == 7) {
            int any = 0, nx = 0, ny = 0;
            for (int k = 0; k < 4; k++) if (t->coded[at[k]]) { x[k] = nx = theo_mv(b, raw); y[k] = ny = theo_mv(b, raw); any = 1; }
            if (any) { l2x = l1x; l2y = l1y; l1x = nx; l1y = ny; }
        } else {
            int vx = 0, vy = 0;
            if (t->coded[at[0]] || t->coded[at[1]] || t->coded[at[2]] || t->coded[at[3]]) {
                if (m == 2) { vx = theo_mv(b, raw); vy = theo_mv(b, raw); l2x = l1x; l2y = l1y; l1x = vx; l1y = vy; }
                else if (m == 6) { vx = theo_mv(b, raw); vy = theo_mv(b, raw); }
                else if (m == 3) { vx = l1x; vy = l1y; }
                else if (m == 4) { vx = l2x; vy = l2y; l2x = l1x; l2y = l1y; l1x = vx; l1y = vy; }
            }
            for (int k = 0; k < 4; k++) { x[k] = vx; y[k] = vy; }
        }
        for (int k = 0; k < 4; k++) { t->mv[at[k] * 2] = (int8_t)x[k]; t->mv[at[k] * 2 + 1] = (int8_t)y[k]; }
        for (int pl = 1; pl < 3; pl++) {
            const TPlane *p = &t->p[pl];
            const int nx = half_w ? 1 : 2, ny = half_h ? 1 : 2;
            for (int v = 0; v < ny; v++) for (int u = 0; u < nx; u++) {
                const int c = p->at + (my * ny + v) * p->bw + mx * nx + u;
                int cx = x[v * 2 + u], cy = y[v * 2 + u];
                if (m == 7 && half_h) { cx = tenth(x[0] + x[1] + x[2] + x[3], 4); cy = tenth(y[0] + y[1] + y[2] + y[3], 4); }
                else if (m == 7 && half_w) { cx = tenth(x[v * 2] + x[v * 2 + 1], 2); cy = tenth(y[v * 2] + y[v * 2 + 1], 2); }
                t->mode[c] = (uint8_t)m;
                t->mv[c * 2] = (int8_t)cx;
                t->mv[c * 2 + 1] = (int8_t)cy;
            }
        }
    }
}
static const uint8_t t_zig[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
static void theo_tokens(Theo *t, Bits *b) {
    int eob = 0, tl = 0, tc = 0;
    const int nluma = t->p[1].at;
    memset(t->tis, 0, (size_t)t->nblocks);
    for (int ti = 0; ti < 64; ti++) {
        if (ti < 2) { tl = get(b, 4); tc = get(b, 4); }
        const int group = ti == 0 ? 0 : ti < 6 ? 1 : ti < 15 ? 2 : ti < 28 ? 3 : 4;
        for (int o = 0; o < t->nblocks; o++) {
            const int i = t->order[o];
            if (!t->coded[i] || t->tis[i] != ti) continue;
            if (eob > 0) { eob--; t->ncoef[i] = (uint8_t)ti; t->tis[i] = 64; continue; }
            const int h = 16 * group + (i < nluma ? tl : tc);
            int node = 0;
            do node = t->huff[h][node][get(b, 1)]; while (node >= 0);
            const int tok = -1 - node;
            int run = 0, v = 0;
            if (tok < 7) {
                eob = tok < 3 ? tok + 1 : tok == 3 ? 4 + get(b, 2) : tok == 4 ? 8 + get(b, 3) : tok == 5 ? 16 + get(b, 4) : get(b, 12);
                if (eob == 0) eob = t->nblocks;
                eob--;
                t->ncoef[i] = (uint8_t)ti;
                t->tis[i] = 64;
                continue;
            }
            if (tok < 9) run = get(b, tok == 7 ? 3 : 6) + 1;
            else if (tok < 13) v = tok == 9 ? 1 : tok == 10 ? -1 : tok == 11 ? 2 : -2;
            else {
                static const uint8_t base[10] = {3, 4, 5, 6, 7, 9, 13, 21, 37, 69}, more[10] = {0, 0, 0, 0, 1, 2, 3, 4, 5, 9};
                const int neg = get(b, 1);
                if (tok < 23) v = base[tok - 13] + get(b, more[tok - 13]);
                else if (tok < 28) { run = tok - 22; v = 1; }
                else if (tok == 28) { run = 6 + get(b, 2); v = 1; }
                else if (tok == 29) { run = 10 + get(b, 3); v = 1; }
                else if (tok == 30) { v = 2 + get(b, 1); run = 1; }
                else { v = 2 + get(b, 1); run = 2 + get(b, 1); }
                if (neg) v = -v;
            }
            t->ncoef[i] = (uint8_t)ti;
            int at = ti + run;
            if (v) { if (at < 64) t->coef[i][t_zig[at]] = (int16_t)v; at++; }
            t->tis[i] = (uint8_t)(at > 64 ? 64 : at);
        }
    }
}
static int kind_of(int mode) { return mode == 1 ? 0 : mode == 5 || mode == 6 ? 2 : 1; }
static void theo_dc(Theo *t) {
    for (int pl = 0; pl < 3; pl++) {
        const TPlane *p = &t->p[pl];
        int last[3] = {0};
        for (int y = 0; y < p->bh; y++) for (int x = 0; x < p->bw; x++) {
            const int i = p->at + y * p->bw + x;
            if (!t->coded[i]) continue;
            const int r = kind_of(t->mode[i]);
#define SAME(ok, j) ((ok) && t->coded[j] && kind_of(t->mode[j]) == r)
            const int m = SAME(x > 0, i - 1) | SAME(x > 0 && y > 0, i - p->bw - 1) << 1 | SAME(y > 0, i - p->bw) << 2 | SAME(y > 0 && x + 1 < p->bw, i - p->bw + 1) << 3;
#undef SAME
            const int l = m & 1 ? t->coef[i - 1][0] : 0, ul = m & 2 ? t->coef[i - p->bw - 1][0] : 0, u = m & 4 ? t->coef[i - p->bw][0] : 0, ur = m & 8 ? t->coef[i - p->bw + 1][0] : 0;
            int v;
            switch (m) {
                case 0: v = last[r]; break;
                case 1: case 3: v = l; break;
                case 2: v = ul; break;
                case 4: case 6: case 12: v = u; break;
                case 5: v = (l + u) / 2; break;
                case 8: v = ur; break;
                case 9: case 11: case 13: v = (75 * l + 53 * ur) / 128; break;
                case 10: v = (ul + ur) / 2; break;
                case 14: v = (3 * (ul + ur) + 10 * u) / 16; break;
                default: v = (29 * (l + u) - 26 * ul) / 32; if (abs(v - u) > 128) v = u; else if (abs(v - l) > 128) v = l; else if (abs(v - ul) > 128) v = ul; break;
            }
            t->coef[i][0] = (int16_t)(t->coef[i][0] + v);
            last[r] = t->coef[i][0];
        }
    }
}
static void theo_idct8(int16_t *y, const int16_t *x) {      /* one row into a column */
#define MUL(c, v) ((c) * (int)(v) >> 16)
    int t0 = MUL(46341, (int16_t)(x[0] + x[4])), t1 = MUL(46341, (int16_t)(x[0] - x[4])), t2 = MUL(25080, x[2]) - MUL(60547, x[6]), t3 = MUL(60547, x[2]) + MUL(25080, x[6]);
    int t4 = MUL(12785, x[1]) - MUL(64277, x[7]), t5 = MUL(54491, x[5]) - MUL(36410, x[3]), t6 = MUL(36410, x[5]) + MUL(54491, x[3]), t7 = MUL(64277, x[1]) + MUL(12785, x[7]), r;
    r = t4 + t5; t5 = MUL(46341, (int16_t)(t4 - t5)); t4 = r;
    r = t7 + t6; t6 = MUL(46341, (int16_t)(t7 - t6)); t7 = r;
#undef MUL
    r = t0 + t3; t3 = t0 - t3; t0 = r;
    r = t1 + t2; t2 = t1 - t2; t1 = r;
    r = t6 + t5; t5 = t6 - t5; t6 = r;
    y[0] = (int16_t)(t0 + t7); y[8] = (int16_t)(t1 + t6); y[16] = (int16_t)(t2 + t5); y[24] = (int16_t)(t3 + t4);
    y[32] = (int16_t)(t3 - t4); y[40] = (int16_t)(t2 - t5); y[48] = (int16_t)(t1 - t6); y[56] = (int16_t)(t0 - t7);
}
static uint8_t byte_of(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
static void theo_block(uint8_t *to, int stride, const uint8_t *a, const uint8_t *b, int as, const int16_t *res) {      /* the prediction, the mean of a and b (or 128), and the rest */
    for (int y = 0; y < 8; y++, to += stride) {
        for (int x = 0; x < 8; x++) to[x] = byte_of((a ? (a[x] + b[x]) >> 1 : 128) + res[y * 8 + x]);
        if (a) { a += as; b += as; }
    }
}
static void theo_ref(uint8_t *out, const uint8_t *pix, const TPlane *p, int x0, int y0) {      /* 8 x 8 pixels, the edge repeated outside */
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
        const int u = x0 + x, v = y0 + y;
        out[y * 8 + x] = pix[(v < 0 ? 0 : v >= p->h ? p->h - 1 : v) * p->w + (u < 0 ? 0 : u >= p->w ? p->w - 1 : u)];
    }
}
static int theo_soft(int r, int l) { return r <= -2 * l || r >= 2 * l ? 0 : r <= -l ? -r - 2 * l : r < l ? r : 2 * l - r; }
static void theo_edge(uint8_t *p, int across, int along, int l) {
    for (int i = 0; i < 8; i++, p += along) {
        const int r = theo_soft((p[-2 * across] - p[across] + 3 * (p[0] - p[-across]) + 4) >> 3, l);
        p[-across] = byte_of(p[-across] + r);
        p[0] = byte_of(p[0] - r);
    }
}
static void theo_frame(Theo *t, int k) {
    const struct TPack *pk = &t->pack[k];
    if (pk->n == 0) return;
    Bits b = {t->own + pk->at, pk->n, 1};
    const int inter = get(&b, 1);
    int qis[3], nq = 1;
    qis[0] = get(&b, 6);
    while (nq < 3 && get(&b, 1)) qis[nq++] = get(&b, 6);
    if (!inter) { (void)get(&b, 3); memset(t->coded, 1, (size_t)t->nblocks); memset(t->mode, 1, (size_t)t->nblocks); }
    else { theo_flags(t, &b); theo_modes(t, &b); }
    memset(t->qi, 0, (size_t)t->nblocks);
    for (int q = 0; q < nq - 1; q++) {
        int n = 0;
        for (int o = 0; o < t->nblocks; o++) if (t->coded[t->order[o]] && t->qi[t->order[o]] == q) n++;
        theo_long(&b, t->bits, n);
        n = 0;
        for (int o = 0; o < t->nblocks; o++) if (t->coded[t->order[o]] && t->qi[t->order[o]] == q) t->qi[t->order[o]] = (uint8_t)(q + t->bits[n++]);
    }
    for (int i = 0; i < t->nblocks; i++) if (t->coded[i]) memset(t->coef[i], 0, sizeof *t->coef);
    theo_tokens(t, &b);
    theo_dc(t);
    int to = 0;
    while (to == t->last || to == t->gold) to++;
    uint8_t *pix = t->pix + (size_t)to * t->frame_size;
    const uint8_t *prev = t->pix + (size_t)t->last * t->frame_size, *gold = t->pix + (size_t)t->gold * t->frame_size;
    if (inter) memcpy(pix, prev, t->frame_size);
    const int limit = t->limit[qis[0]];
    for (int pl = 0; pl < 3; pl++) {
        const TPlane *p = &t->p[pl];
        uint8_t *dst = pix + t->plane_at[pl];
        const int qx = pl && t->fmt != 3 ? 4 : 2, qy = pl && t->fmt == 0 ? 4 : 2;       /* parts of a pixel a vector counts */
        for (int y = 0; y < p->bh; y++) for (int x = 0; x < p->bw; x++) {
            const int i = p->at + y * p->bw + x;
            if (!t->coded[i]) continue;
            const int m = t->mode[i], in = m != 1;
            const uint16_t *q = t->q[in][pl][qis[t->qi[i]]];
            int16_t *c = t->coef[i], w[64], res[64];
            const int dc = (int16_t)(c[0] * t->q[in][pl][qis[0]][0]);
            if (t->ncoef[i] < 2) for (int j = 0; j < 64; j++) res[j] = (int16_t)((dc + 15) >> 5);
            else {
                const int16_t keep = c[0];
                for (int j = 1; j < 64; j++) c[t_zig[j]] = (int16_t)(c[t_zig[j]] * q[t_zig[j]]);
                c[0] = (int16_t)dc;
                for (int j = 0; j < 8; j++) theo_idct8(w + j, c + j * 8);
                for (int j = 0; j < 8; j++) theo_idct8(res + j, w + j * 8);
                for (int j = 0; j < 64; j++) res[j] = (int16_t)((res[j] + 8) >> 4);
                c[0] = keep;
            }
            uint8_t *d = dst + (size_t)(y * 8) * (size_t)p->w + x * 8;
            if (!in) { theo_block(d, p->w, NULL, NULL, 0, res); continue; }
            const uint8_t *from = (kind_of(m) == 2 ? gold : prev) + t->plane_at[pl];
            const int vx = t->mv[i * 2], vy = t->mv[i * 2 + 1], ix = x * 8 + vx / qx, iy = y * 8 + vy / qy;
            const int jx = ix + (vx % qx ? vx < 0 ? -1 : 1 : 0), jy = iy + (vy % qy ? vy < 0 ? -1 : 1 : 0);
            if (ix > 0 && iy > 0 && ix + 9 < p->w && iy + 9 < p->h) theo_block(d, p->w, from + (size_t)iy * (size_t)p->w + ix, from + (size_t)jy * (size_t)p->w + jx, p->w, res);
            else {
                uint8_t e[64], f[64];
                theo_ref(e, from, p, ix, iy);
                theo_ref(f, from, p, jx, jy);
                theo_block(d, p->w, e, f, 8, res);
            }
        }
        if (limit) for (int y = 0; y < p->bh; y++) for (int x = 0; x < p->bw; x++) {
            const int i = p->at + y * p->bw + x;
            if (!t->coded[i]) continue;
            uint8_t *d = dst + (size_t)(y * 8) * (size_t)p->w + x * 8;
            if (x > 0) theo_edge(d, 1, p->w, limit);
            if (y > 0) theo_edge(d, p->w, 1, limit);
            if (x + 1 < p->bw && !t->coded[i + 1]) theo_edge(d + 8, 1, p->w, limit);
            if (y + 1 < p->bh && !t->coded[i + p->bw]) theo_edge(d + 8 * p->w, p->w, 1, limit);
        }
    }
    t->last = to;
    if (!inter) t->gold = to;
}
/* frame k becomes the newest one */
static void theo_go(Theo *t, int k) {
    if (k < 0) k = 0;
    if (k >= t->npack) k = t->npack - 1;
    if (k == t->cur) return;
    int from = k;
    while (from > 0 && !t->pack[from].key && from != t->cur + 1) from--;
    for (; from <= k; from++) theo_frame(t, from);
    t->cur = k;
}
/* the visible part of a plane: its first pixel at the top left; the row below is a stride back */
typedef struct { const uint8_t *top; int w, h; size_t stride; } TView;
static TView theo_view(const Theo *t, int i) {
    const TPlane *p = &t->p[i];
    const int half_w = i && t->fmt != 3, half_h = i && t->fmt == 0, x = half_w ? t->px / 2 : t->px, y = half_h ? t->py / 2 : t->py;
    const TView v = {t->pix + (size_t)t->last * t->frame_size + t->plane_at[i] + (size_t)(p->h - 1 - y) * (size_t)p->w + x, half_w ? t->pw / 2 : t->pw, half_h ? t->ph / 2 : t->ph, (size_t)p->w};
    return v;
}
/* where pixel i of n falls in a row of m: two neighbours and the weight of the second, of 256 */
typedef struct { int a, b, w; } TAt;
static TAt theo_at(int i, int n, int m, int smooth) {
    TAt r = {0, 0, 0};
    if (n == m) { r.a = r.b = i; return r; }
    if (!smooth) { r.a = r.b = (int)(((int64_t)2 * i + 1) * m / (2 * (int64_t)n)); return r; }
    const int64_t f = (((int64_t)2 * i + 1) * m * 256 + n) / (2 * (int64_t)n) - 128;
    r.a = f < 0 ? 0 : (int)(f >> 8);
    r.w = f < 0 ? 0 : (int)(f & 255);
    r.b = r.a + 1 < m ? r.a + 1 : m - 1;
    if (r.a >= m) r.a = m - 1;
    return r;
}
/* the picture as LÖVE's shader for videos makes it: BT.601, the colour planes stretched over the other; pixels are 0xAARRGGBB */
static int theo_paint(const Theo *t, uint32_t *out, int smooth) {
    const TView y = theo_view(t, 0), u = theo_view(t, 1), v = theo_view(t, 2);
    if (u.w < 1 || u.h < 1) { memset(out, 0, (size_t)t->pw * (size_t)t->ph * 4); return 1; }
    TAt *at = malloc((size_t)t->pw * sizeof *at);
    int32_t *row = malloc((size_t)t->pw * 2 * sizeof *row);
    if (!at || !row) { free(at); free(row); return 0; }
    for (int x = 0; x < t->pw; x++) at[x] = theo_at(x, t->pw, u.w, smooth);
    for (int j = 0; j < t->ph; j++) {
        const TAt r = theo_at(j, t->ph, u.h, smooth);
        for (int c = 0; c < 2; c++) {
            const uint8_t *top = c ? v.top : u.top, *a = top - (size_t)r.a * u.stride, *b = top - (size_t)r.b * u.stride;
            int32_t *to = row + (size_t)c * (size_t)t->pw;
            if (t->pw == u.w) for (int x = 0; x < t->pw; x++) to[x] = (a[x] * (256 - r.w) + b[x] * r.w) * 256 - 128 * 65536;
            else for (int x = 0; x < t->pw; x++) {
                const TAt q = at[x];
                to[x] = (a[q.a] * (256 - q.w) + a[q.b] * q.w) * (256 - r.w) + (b[q.a] * (256 - q.w) + b[q.b] * q.w) * r.w - 128 * 65536;
            }
        }
        const uint8_t *l = y.top - (size_t)j * y.stride;
        const int32_t *cb = row, *cr = row + t->pw;
        for (int x = 0; x < t->pw; x++) {       /* 14 bits of fraction */
            const int yy = (l[x] - 16) * 19071 + 8192, p = cb[x] >> 6, q = cr[x] >> 6;
            int rr = (yy + (int)((int64_t)q * 26149 >> 10)) >> 14, gg = (yy - (int)(((int64_t)p * 6406 + (int64_t)q * 13320) >> 10)) >> 14, bb = (yy + (int)((int64_t)p * 33063 >> 10)) >> 14;
            rr = rr < 0 ? 0 : rr > 255 ? 255 : rr;
            gg = gg < 0 ? 0 : gg > 255 ? 255 : gg;
            bb = bb < 0 ? 0 : bb > 255 ? 255 : bb;
            *out++ = 0xff000000u | (uint32_t)rr << 16 | (uint32_t)gg << 8 | (uint32_t)bb;
        }
    }
    free(at);
    free(row);
    return 1;
}
