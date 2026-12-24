/* MPEG audio layer III: the same decoder as stdlib/sprintmp3.sp (a port of minimp3, CC0, by lieff), in C. Part of snd_dec.inc.
 * What an encoder's tag says about silence added at both ends is taken off, as mpg123 (LÖVE's decoder) does. */
#include "snd_mp3tab.inc"

typedef struct { const uint8_t *sfb; int part23, big, comp, gain, type, mixed, nlong, nshort, tab[3], region[3], sub[3], pre, scale, count1, scfsi; } Gr;
struct Mp3 {
    float overlap[2][288], qmf[15 * 64], gr[2 * 576], syn[33 * 64], scf[48], pow43[8208];
    uint8_t reserv[520], main[4096];
    uint8_t ist[2][48];
    int nreserv;
    size_t *frame;                      /* where each frame with sound begins */
    int nframe, at, skip;               /* skip: samples of silence at the beginning, left out until the first seek (LÖVE's mpg123 does so too) */
    int64_t end;
    int free_size;
};
static int m3_valid(const uint8_t *h) { return h[0] == 0xff && ((h[1] & 0xf0) == 0xf0 || (h[1] & 0xfe) == 0xe2) && (h[1] >> 1 & 3) != 0 && h[2] >> 4 != 15 && (h[2] >> 2 & 3) != 3; }
static int m3_same(const uint8_t *a, const uint8_t *b) { return m3_valid(b) && ((a[1] ^ b[1]) & 0xfe) == 0 && ((a[2] ^ b[2]) & 0x0c) == 0 && ((a[2] & 0xf0) == 0) == ((b[2] & 0xf0) == 0); }
static int m3_mpeg1(const uint8_t *h) { return h[1] >> 3 & 1; }
static int m3_mono(const uint8_t *h) { return (h[3] & 0xc0) == 0xc0; }
static int m3_hz(const uint8_t *h) { static const int hz[4] = {44100, 48000, 32000, 0}; return hz[h[2] >> 2 & 3] >> !m3_mpeg1(h) >> !(h[1] & 0x10); }
static int m3_len(const uint8_t *h) { return (h[1] & 14) == 2 ? 576 : 1152; }
static int m3_bytes(const uint8_t *h, int free_size) {
    const int kbps = 2 * m3_half[(m3_mpeg1(h) * 3 + (h[1] >> 1 & 3) - 1) * 15 + (h[2] >> 4)];
    return (kbps ? m3_len(h) * kbps * 125 / m3_hz(h) : free_size) + (h[2] >> 1 & 1);
}
static uint32_t m3_peek(const uint8_t *b, int pos, int n) {
    const uint8_t *p = b + (pos >> 3);
    const uint32_t v = ((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]) << (pos & 7);
    return n ? v >> (32 - n) : 0;
}
static int m3_side(Bits *s, Gr *g, const uint8_t *h) {
    int scfsi = 0, sum = 0, count = m3_mono(h) ? 1 : 2, back;
    int sr = (h[2] >> 2 & 3) + ((h[1] >> 3 & 1) + (h[1] >> 4 & 1)) * 3;
    if (sr) sr--;
    const int one = m3_mpeg1(h);
    if (one) {
        count *= 2;
        back = (int)bits_get(s, 9);
        scfsi = (int)bits_get(s, 7 + count);
    } else back = (int)(bits_get(s, 8 + count) >> count);
    for (; count > 0; count--, g++) {
        if (m3_mono(h)) scfsi <<= 4;
        g->part23 = (int)bits_get(s, 12);
        sum += g->part23;
        g->big = (int)bits_get(s, 9);
        if (g->big > 288) return -1;
        g->gain = (int)bits_get(s, 8);
        g->comp = (int)bits_get(s, one ? 4 : 9);
        g->sfb = m3_long[sr];
        g->nlong = 22;
        g->nshort = 0;
        uint32_t t;
        if (bits_get(s, 1)) {
            g->type = (int)bits_get(s, 2);
            if (!g->type) return -1;
            g->mixed = (int)bits_get(s, 1);
            g->region[0] = 7;
            g->region[1] = 255;
            if (g->type == 2) {
                scfsi &= 0x0f0f;
                if (!g->mixed) { g->region[0] = 8; g->sfb = m3_short[sr]; g->nlong = 0; g->nshort = 39; }
                else { g->sfb = m3_mixed[sr]; g->nlong = one ? 8 : 6; g->nshort = 30; }
            }
            t = bits_get(s, 10) << 5;
            for (int i = 0; i < 3; i++) g->sub[i] = (int)bits_get(s, 3);
        } else {
            g->type = g->mixed = 0;
            t = bits_get(s, 15);
            g->region[0] = (int)bits_get(s, 4);
            g->region[1] = (int)bits_get(s, 3);
            g->region[2] = 255;
        }
        g->tab[0] = (int)(t >> 10);
        g->tab[1] = (int)(t >> 5 & 31);
        g->tab[2] = (int)(t & 31);
        g->pre = one ? (int)bits_get(s, 1) : g->comp >= 500;
        g->scale = (int)bits_get(s, 1);
        g->count1 = (int)bits_get(s, 1);
        g->scfsi = scfsi >> 12 & 15;
        scfsi <<= 4;
    }
    return (size_t)sum + s->pos > s->n * 8 + (size_t)back * 8 ? -1 : back;
}
static float m3_quarter(double y, int q) { return (float)ldexp(y * (q & 3 ? (q & 3) == 1 ? 0.84089641525371454303 : (q & 3) == 2 ? 0.70710678118654752440 : 0.59460355750136053336 : 1.0), -(q >> 2)); }
static void m3_scale(Mp3 *m, Bits *s, const Gr *g, const uint8_t *h, int ch) {
    const uint8_t *row = m3_parts[(g->nshort != 0) + (g->nlong == 0)];
    int size[4], iscf[48] = {0}, scfsi = g->scfsi;
    const int shift = g->scale + 1;
    if (m3_mpeg1(h)) { const int p = m3_scfc[g->comp]; size[0] = size[1] = p >> 2; size[2] = size[3] = p & 3; }
    else {
        const int ist = (h[3] & 0x10) != 0 && ch;
        int sfc = g->comp >> ist, k = ist * 12;
        while (sfc >= 0) {
            int prod = 1;
            for (int i = 3; i >= 0; i--) { size[i] = sfc / prod % m3_mod[k + i]; prod *= m3_mod[k + i]; }
            sfc -= prod;
            k += 4;
        }
        row += k;
        scfsi = -16;
    }
    uint8_t *ist = m->ist[ch];
    int pos = 0;
    for (int i = 0; i < 4 && row[i]; i++, scfsi *= 2) {
        const int n = row[i];
        if (scfsi & 8) for (int k = 0; k < n; k++) iscf[pos + k] = ist[pos + k];
        else {
            const int top = scfsi < 0 && size[i] ? (1 << size[i]) - 1 : -1;
            for (int k = 0; k < n; k++) { const int v = (int)bits_get(s, size[i]); ist[pos + k] = (uint8_t)(v == top ? 255 : v); iscf[pos + k] = v; }
        }
        pos += n;
    }
    if (g->nshort) for (int i = 0; i < g->nshort; i++) iscf[g->nlong + i] += g->sub[i % 3] << (3 - shift);
    else if (g->pre) for (int i = 0; i < 10; i++) iscf[11 + i] += m3_preamp[i];
    const int e = g->gain - 214 - ((h[3] & 0xe0) == 0x60 ? 2 : 0);
    for (int i = 0; i < g->nlong + g->nshort; i++) m->scf[i] = m3_quarter(2048.0, 44 - e + (iscf[i] << shift));
}
static void m3_huffman(const Mp3 *m, Bits *s, const Gr *g, float *o, int limit) {
    const uint8_t *b = s->b, *sfb = g->sfb;
    const float *scf = m->scf, *const end = o + 576;
    const int stop = (int)s->n * 8;
    int pos = (int)s->pos, big = g->big, ireg = 0, np = 0;
    float one = 0;
    while (big > 0) {
        const int t = g->tab[ireg], lin = m3_linbits[t];
        int cnt = g->region[ireg++];
        const int16_t *cb = m3_tabs + m3_index[t];
        do {
            np = *sfb++ / 2;
            one = *scf++;
            for (int pairs = big < np ? big : np; pairs > 0 && pos < stop; pairs--) {
                int w = 5, leaf = cb[m3_peek(b, pos, w)];
                while (leaf < 0) { pos += w; w = leaf & 7; leaf = cb[(int)m3_peek(b, pos, w) - (leaf >> 3)]; }
                pos += leaf >> 8;
                for (int j = 0; j < 2; j++, leaf >>= 4) {
                    int v = leaf & 15;
                    if (lin && v == 15) { v += (int)m3_peek(b, pos, lin); pos += lin; }
                    if (v) { const float f = m->pow43[v] * one; *o++ = m3_peek(b, pos, 1) ? -f : f; pos++; }
                    else *o++ = 0;
                }
            }
            big -= np;
        } while (big > 0 && np && --cnt >= 0);
        if (!np || pos >= stop) break;
    }
    const uint8_t *cb = g->count1 ? m3_tab33 : m3_tab32;
    for (np = 1 - big;; o += 4) {
        int leaf = pos < stop ? cb[m3_peek(b, pos, 4)] : 0;
        if (pos >= stop) break;
        if (!(leaf & 8)) leaf = cb[(leaf >> 3) + (int)m3_peek(b, pos + 4, leaf & 3)];
        pos += leaf & 7;
        if (pos > limit || o + 4 > end) break;
        for (int i = 0; i < 4; i++) {
            if (!(i & 1) && !--np) { np = *sfb++ / 2; if (!np) goto done; one = *scf++; }
            if (leaf & (128 >> i)) { o[i] = m3_peek(b, pos, 1) ? -one : one; pos++; }
        }
    }
done:
    s->pos = (size_t)limit;
}
static void m3_midside(float *l, int n) { for (int i = 0; i < n; i++) { const float a = l[i], b = l[i + 576]; l[i] = a + b; l[i + 576] = a - b; } }
static void m3_intensity(Mp3 *m, const Gr *g, const uint8_t *h) {
    int top[3] = {-1, -1, -1};
    const int n = g->nlong + g->nshort, blocks = g->nshort ? 3 : 1, one = m3_mpeg1(h), ms = (h[3] & 0x20) != 0;
    uint8_t *ist = m->ist[1];
    const float *r = m->gr + 576;
    for (int i = 0; i < n; i++) {
        for (int k = 0; k < g->sfb[i]; k += 2) if (fpclassify(r[k]) != FP_ZERO || fpclassify(r[k + 1]) != FP_ZERO) { top[i % 3] = i; break; }
        r += g->sfb[i];
    }
    if (g->nlong) top[0] = top[1] = top[2] = top[0] > top[1] ? (top[0] > top[2] ? top[0] : top[2]) : (top[1] > top[2] ? top[1] : top[2]);
    for (int i = 0; i < blocks; i++) { const int it = n - blocks + i, prev = it - blocks; ist[it] = top[i] >= prev ? (uint8_t)(one ? 3 : 0) : ist[prev]; }
    float *l = m->gr;
    for (int i = 0; g->sfb[i]; l += g->sfb[i], i++) {
        const int p = ist[i];
        if (i > top[i % 3] && p < (one ? 7 : 64)) {
            float kl = 1, kr = 1;
            if (one) { kl = m3_pan[2 * p]; kr = m3_pan[2 * p + 1]; }
            else { kr = m3_quarter(1.0, (p + 1) >> 1 << (g[1].comp & 1)); if (p & 1) { kl = kr; kr = 1; } }
            if (ms) { kl *= 1.41421356f; kr *= 1.41421356f; }
            for (int k = 0; k < g->sfb[i]; k++) { l[k + 576] = l[k] * kr; l[k] *= kl; }
        } else if (ms) m3_midside(l, g->sfb[i]);
    }
}
static void m3_dct9(float *y) {
    float s0 = y[0], s2 = y[2], s4 = y[4], s6 = y[6], s8 = y[8], t0 = s0 + s6 * 0.5f, t2, t4;
    s0 -= s6;
    t4 = (s4 + s2) * 0.93969262f;
    t2 = (s8 + s2) * 0.76604444f;
    s6 = (s4 - s8) * 0.17364818f;
    s4 += s8 - s2;
    s2 = s0 - s4 * 0.5f;
    y[4] = s4 + s0;
    s8 = t0 - t2 + s6;
    s0 = t0 - t4 + t2;
    s4 = t0 + t4 - s6;
    float s1 = y[1], s3 = y[3], s5 = y[5], s7 = y[7];
    s3 *= 0.86602540f;
    t0 = (s5 + s1) * 0.98480775f;
    t4 = (s5 - s7) * 0.34202014f;
    t2 = (s1 + s7) * 0.64278761f;
    s1 = (s1 - s5 - s7) * 0.86602540f;
    s5 = t0 - s3 - t2;
    s7 = t4 - s3 - t0;
    s3 = t4 + s3 - t2;
    y[0] = s4 - s7; y[1] = s2 + s1; y[2] = s0 - s3; y[3] = s8 + s5; y[5] = s8 - s5; y[6] = s0 + s3; y[7] = s2 - s1; y[8] = s4 + s7;
}
static void m3_imdct36(float *g, float *ov, const float *w, int n) {
    for (; n > 0; n--, g += 18, ov += 9) {
        float co[9], si[9];
        co[0] = -g[0];
        si[0] = g[17];
        for (int i = 0; i < 4; i++) {
            si[8 - 2 * i] = g[4 * i + 1] - g[4 * i + 2];
            co[1 + 2 * i] = g[4 * i + 1] + g[4 * i + 2];
            si[7 - 2 * i] = g[4 * i + 4] - g[4 * i + 3];
            co[2 + 2 * i] = -(g[4 * i + 3] + g[4 * i + 4]);
        }
        m3_dct9(co);
        m3_dct9(si);
        si[1] = -si[1]; si[3] = -si[3]; si[5] = -si[5]; si[7] = -si[7];
        for (int i = 0; i < 9; i++) {
            const float o = ov[i], sum = co[i] * m3_twid9[9 + i] + si[i] * m3_twid9[i];
            ov[i] = co[i] * m3_twid9[i] - si[i] * m3_twid9[9 + i];
            g[i] = o * w[i] - sum * w[9 + i];
            g[17 - i] = o * w[9 + i] + sum * w[i];
        }
    }
}
static void m3_idct3(float a, float b, float c, float *d) { const float m = b * 0.86602540f, e = a - c * 0.5f; d[1] = a + c; d[0] = e + m; d[2] = e - m; }
static void m3_imdct12(const float *x, float *d, float *ov) {
    float co[3], si[3];
    m3_idct3(-x[0], x[6] + x[3], x[12] + x[9], co);
    m3_idct3(x[15], x[12] - x[9], x[6] - x[3], si);
    si[1] = -si[1];
    for (int i = 0; i < 3; i++) {
        const float o = ov[i], sum = co[i] * m3_twid3[3 + i] + si[i] * m3_twid3[i];
        ov[i] = co[i] * m3_twid3[i] - si[i] * m3_twid3[3 + i];
        d[i] = o * m3_twid3[2 - i] - sum * m3_twid3[5 - i];
        d[5 - i] = o * m3_twid3[5 - i] + sum * m3_twid3[2 - i];
    }
}
static void m3_dct2(float *buf) {
    float t[32];
    for (int k = 0; k < 18; k++) {
        float *y = buf + k;
        for (int i = 0; i < 8; i++) {
            const float x0 = y[i * 18], x1 = y[(15 - i) * 18], x2 = y[(16 + i) * 18], x3 = y[(31 - i) * 18];
            const float t0 = x0 + x3, t1 = x1 + x2, t2 = (x1 - x2) * m3_sec[3 * i], t3 = (x0 - x3) * m3_sec[3 * i + 1];
            t[i] = t0 + t1;
            t[8 + i] = (t0 - t1) * m3_sec[3 * i + 2];
            t[16 + i] = t3 + t2;
            t[24 + i] = (t3 - t2) * m3_sec[3 * i + 2];
        }
        for (float *x = t; x < t + 32; x += 8) {
            float x0 = x[0], x1 = x[1], x2 = x[2], x3 = x[3], x4 = x[4], x5 = x[5], x6 = x[6], x7 = x[7], xt = x0 - x7;
            x0 += x7; x7 = x1 - x6; x1 += x6; x6 = x2 - x5; x2 += x5; x5 = x3 - x4; x3 += x4; x4 = x0 - x3; x0 += x3; x3 = x1 - x2; x1 += x2;
            x[0] = x0 + x1;
            x[4] = (x0 - x1) * 0.70710677f;
            x5 += x6;
            x6 = (x6 + x7) * 0.70710677f;
            x7 += xt;
            x3 = (x3 + x4) * 0.70710677f;
            x5 -= x7 * 0.198912367f;
            x7 += x5 * 0.382683432f;
            x5 -= x7 * 0.198912367f;
            x0 = xt - x6;
            xt += x6;
            x[1] = (xt + x7) * 0.50979561f;
            x[2] = (x4 + x3) * 0.54119611f;
            x[3] = (x0 - x5) * 0.60134488f;
            x[5] = (x0 + x5) * 0.89997619f;
            x[6] = (x4 - x3) * 1.30656302f;
            x[7] = (xt - x7) * 2.56291556f;
        }
        for (int i = 0; i < 7; i++) {
            y[4 * i * 18] = t[i];
            y[(4 * i + 1) * 18] = t[16 + i] + t[24 + i] + t[25 + i];
            y[(4 * i + 2) * 18] = t[8 + i] + t[9 + i];
            y[(4 * i + 3) * 18] = t[17 + i] + t[24 + i] + t[25 + i];
        }
        y[28 * 18] = t[7]; y[29 * 18] = t[23] + t[31]; y[30 * 18] = t[15]; y[31 * 18] = t[31];
    }
}
static int16_t m3_pcm(float v) { return (int16_t)(v >= 32767.0f ? 32767 : v <= -32768.0f ? -32768 : (int)lrintf(v)); }
static void m3_pair(int16_t *p, int nch, const float *z) {
    float a = (z[14 * 64] - z[0]) * 29;
    a += (z[64] + z[13 * 64]) * 213;
    a += (z[12 * 64] - z[2 * 64]) * 459;
    a += (z[3 * 64] + z[11 * 64]) * 2037;
    a += (z[10 * 64] - z[4 * 64]) * 5153;
    a += (z[5 * 64] + z[9 * 64]) * 6574;
    a += (z[8 * 64] - z[6 * 64]) * 37489;
    a += z[7 * 64] * 75038;
    p[0] = m3_pcm(a);
    z += 2;
    a = z[14 * 64] * 104 + z[12 * 64] * 1567 + z[10 * 64] * 9727 + z[8 * 64] * 64019 + z[6 * 64] * -9975 + z[4 * 64] * -45 + z[2 * 64] * 146 + z[0] * -5;
    p[16 * nch] = m3_pcm(a);
}
static void m3_synth(const float *xl, int16_t *dl, int nch, float *lin) {
    const float *xr = xl + 576 * (nch - 1);
    int16_t *dr = dl + (nch - 1);
    float *z = lin + 15 * 64;
    z[60] = xl[18 * 16]; z[61] = xr[18 * 16]; z[62] = xl[0]; z[63] = xr[0];
    z[124] = xl[1 + 18 * 16]; z[125] = xr[1 + 18 * 16]; z[126] = xl[1]; z[127] = xr[1];
    m3_pair(dr, nch, lin + 61);
    m3_pair(dr + 32 * nch, nch, lin + 64 + 61);
    m3_pair(dl, nch, lin + 60);
    m3_pair(dl + 32 * nch, nch, lin + 64 + 60);
    const float *w = m3_win;
    for (int i = 14; i >= 0; i--) {
        float a[4] = {0}, b[4] = {0};
        z[4 * i] = xl[18 * (31 - i)]; z[4 * i + 1] = xr[18 * (31 - i)]; z[4 * i + 2] = xl[1 + 18 * (31 - i)]; z[4 * i + 3] = xr[1 + 18 * (31 - i)];
        z[4 * (i + 16)] = xl[1 + 18 * (1 + i)]; z[4 * (i + 16) + 1] = xr[1 + 18 * (1 + i)]; z[4 * (i - 16) + 2] = xl[18 * (1 + i)]; z[4 * (i - 16) + 3] = xr[18 * (1 + i)];
        for (int k = 0; k < 8; k++) {
            const float *vz = z + 4 * i - k * 64, *vy = z + 4 * i - (15 - k) * 64, w0 = *w++, w1 = *w++, s = k & 1 ? -1.0f : 1.0f;
            for (int j = 0; j < 4; j++) { b[j] += vz[j] * w1 + vy[j] * w0; a[j] += (vz[j] * w0 - vy[j] * w1) * s; }
        }
        dr[(15 - i) * nch] = m3_pcm(a[1]); dr[(17 + i) * nch] = m3_pcm(b[1]); dl[(15 - i) * nch] = m3_pcm(a[0]); dl[(17 + i) * nch] = m3_pcm(b[0]);
        dr[(47 - i) * nch] = m3_pcm(a[3]); dr[(49 + i) * nch] = m3_pcm(b[3]); dl[(47 - i) * nch] = m3_pcm(a[2]); dl[(49 + i) * nch] = m3_pcm(b[2]);
    }
}
static void m3_granule(Mp3 *m, Bits *s, const Gr *g, const uint8_t *h, int nch, int16_t *pcm) {
    memset(m->gr, 0, sizeof m->gr);
    for (int c = 0; c < nch; c++) {
        const int limit = (int)s->pos + g[c].part23;
        m3_scale(m, s, &g[c], h, c);
        m3_huffman(m, s, &g[c], m->gr + 576 * c, limit);
    }
    if (nch == 2 && h[3] & 0x10 && (h[3] & 0xc0) == 0x40) m3_intensity(m, g, h);
    else if (nch == 2 && (h[3] & 0xe0) == 0x60) m3_midside(m->gr, 576);
    for (int c = 0; c < nch; c++, g++) {
        float *b = m->gr + 576 * c, *ov = m->overlap[c];
        const int two = (h[2] >> 2 & 3) + ((h[1] >> 3 & 1) + (h[1] >> 4 & 1)) * 3 == 2, nlong = (g->mixed ? 2 : 0) << two;
        int aa = 31;
        if (g->nshort) {
            aa = nlong - 1;
            float t[576], *d = t, *src = b + nlong * 18;
            const uint8_t *f = g->sfb + g->nlong;
            for (int n; (n = *f) != 0 && d + 3 * n <= t + 576; f += 3, src += 2 * n) for (int i = 0; i < n; i++, src++) { *d++ = src[0]; *d++ = src[n]; *d++ = src[2 * n]; }
            memcpy(b + nlong * 18, t, (size_t)(d - t) * sizeof *t);
        }
        for (float *q = b; aa > 0; aa--, q += 18) for (int i = 0; i < 8; i++) {
            const float u = q[18 + i], d = q[17 - i];
            q[18 + i] = u * m3_aa[i] - d * m3_aa[8 + i];
            q[17 - i] = u * m3_aa[8 + i] + d * m3_aa[i];
        }
        m3_imdct36(b, ov, m3_window, nlong);
        if (g->type != 2) m3_imdct36(b + 18 * nlong, ov + 9 * nlong, m3_window + (g->type == 3 ? 18 : 0), 32 - nlong);
        else for (int i = nlong; i < 32; i++) {
            float t[18], *q = b + 18 * i, *o = ov + 9 * i;
            memcpy(t, q, sizeof t);
            memcpy(q, o, 6 * sizeof *q);
            m3_imdct12(t, q + 6, o + 6);
            m3_imdct12(t + 1, q + 12, o + 6);
            m3_imdct12(t + 2, o, o + 6);
        }
        for (int i = 1; i < 32; i += 2) for (int k = 1; k < 18; k += 2) b[18 * i + k] = -b[18 * i + k];
        m3_dct2(b);
    }
    memcpy(m->syn, m->qmf, sizeof m->qmf);
    for (int i = 0; i < 18; i += 2) m3_synth(m->gr + i, pcm + 32 * nch * i, nch, m->syn + i * 64);
    memcpy(m->qmf, m->syn + 18 * 64, sizeof m->qmf);
}
static int mp3_frame(Dec *d, size_t at, int16_t *pcm) {
    Mp3 *m = d->m;
    const uint8_t *h = d->d + at;
    const int size = m3_bytes(h, m->free_size), len = m3_len(h), nch = m3_mono(h) ? 1 : 2;
    memset(pcm, 0, (size_t)(len * d->ch) * sizeof *pcm);
    if ((size_t)size > d->n - at || size > 3000) return len;
    Gr g[4] = {{0}};
    Bits s = {h + 4, (size_t)(size - 4), h[1] & 1 ? 0 : 16};
    const int back = m3_side(&s, g, h);
    if (back < 0 || s.pos > s.n * 8) { m->nreserv = 0; return len; }
    const int own = (int)(s.n - (s.pos >> 3)), have = m->nreserv < back ? m->nreserv : back;
    memcpy(m->main, m->reserv + (m->nreserv - have), (size_t)have);
    memcpy(m->main + have, s.b + (s.pos >> 3), (size_t)own);
    memset(m->main + have + own, 0, 16);
    Bits r = {m->main, (size_t)(have + own), 0};
    int16_t two[1152 * 2];
    if (m->nreserv >= back) {
        memset(m->ist, 0, sizeof m->ist);
        for (int i = 0; i < len / 576; i++) m3_granule(m, &r, g + i * nch, h, nch, nch == d->ch ? pcm + i * 576 * nch : two + i * 576 * nch);
        if (nch != d->ch) for (int i = 0; i < len; i++) {
            if (nch == 1) pcm[2 * i] = pcm[2 * i + 1] = two[i];
            else pcm[i] = (int16_t)((two[2 * i] + two[2 * i + 1]) / 2);
        }
    } else r.pos = 0;
    int pos = m->nreserv >= back ? (int)((r.pos + 7) >> 3) : 0, left = have + own - pos;
    if (left > 511) { pos += left - 511; left = 511; }
    if (left > 0) memcpy(m->reserv, m->main + pos, (size_t)left);
    m->nreserv = left > 0 ? left : 0;
    return len;
}
static void mp3_free(Mp3 *m) { if (m) free(m->frame); free(m); }
static int mp3_open(Dec *d) {
    const uint8_t *b = d->d;
    size_t at = 0;
    if (d->n > 10 && memcmp(b, "ID3", 3) == 0) at = 10 + ((size_t)(b[6] & 127) << 21 | (size_t)(b[7] & 127) << 14 | (size_t)(b[8] & 127) << 7 | (size_t)(b[9] & 127)) + (b[5] & 0x10 ? 10u : 0u);
    Mp3 *m = d->m = calloc(1, sizeof *m);
    if (!m) return 0;
    int cap = 0, tail = 0, gap = 0;
    const uint8_t *first = NULL;
    while (at + 4 <= d->n) {
        const uint8_t *h = b + at;
        int ok = m3_valid(h) && (h[1] >> 1 & 3) == 1 && (!first || m3_same(first, h));
        if (ok && !(h[2] & 0xf0) && !m->free_size) {               /* a bit rate of its own: as long as it is to the next header */
            for (size_t k = 24; k < 2304 && at + k + 4 <= d->n && !m->free_size; k++) if (m3_same(h, h + k)) m->free_size = (int)k - (h[2] >> 1 & 1);
        }
        const size_t size = ok ? (size_t)m3_bytes(h, m->free_size) : 0;
        if (ok && !first) {                                        /* the first one counts when others follow it */
            size_t k = at;
            for (int i = 0; i < 3 && ok && k + 4 <= d->n; i++) { ok = m3_same(h, b + k) && size > 4; k += ok ? (size_t)m3_bytes(b + k, m->free_size) : 0; }
        }
        if (!ok || size < 24) { at++; continue; }
        if (at + size > d->n) break;
        if (!first) {
            first = h;
            d->rate = m3_hz(h);
            d->ch = m3_mono(h) ? 1 : 2;
            const size_t x = 4 + (m3_mpeg1(h) ? (m3_mono(h) ? 17u : 32u) : (m3_mono(h) ? 9u : 17u)) + (h[1] & 1 ? 0u : 2u);
            if (x + 8 <= size && (memcmp(h + x, "Xing", 4) == 0 || memcmp(h + x, "Info", 4) == 0)) {      /* a tag, not sound */
                const uint32_t f = h[x + 7];
                const size_t e = x + 8 + (f & 1 ? 4u : 0u) + (f & 2 ? 4u : 0u) + (f & 4 ? 100u : 0u) + (f & 8 ? 4u : 0u);
                if (e + 24 <= size && h[e] >= 32) {
                    const int start = h[e + 21] << 4 | h[e + 22] >> 4, end = (h[e + 22] & 15) << 8 | h[e + 23];
                    m->skip = start + 529;
                    tail = end > 529 ? end - 529 : 0;
                    gap = 1;
                }
                at += size;
                continue;
            }
            if (size > 4 + 32 + 4 && memcmp(h + 36, "VBRI", 4) == 0) { at += size; continue; }
        }
        if (m->nframe == cap) {
            cap = cap ? cap * 2 : 256;
            size_t *f = realloc(m->frame, (size_t)cap * sizeof *f);
            if (!f) return 0;
            m->frame = f;
        }
        m->frame[m->nframe++] = at;
        at += size;
    }
    if (!first || m->nframe == 0) return 0;
    if (!gap) m->skip = 0;
    d->bits = 16;
    d->total = (int64_t)m->nframe * m3_len(first) - m->skip - tail;
    if (d->total < 0) d->total = 0;
    m->end = m->skip + d->total;
    d->drop = m->skip;
    for (int i = 0; i < 8208; i++) m->pow43[i] = (float)pow((double)i, 4.0 / 3.0);
    return pend_room(d, 1152);
}
static int mp3_next(Dec *d) {
    Mp3 *m = d->m;
    if (m->at >= m->nframe) return 0;
    const int len = mp3_frame(d, m->frame[m->at], d->pend);
    m->at++;
    d->pend_at = 0;
    d->pend_n = len;
    const int64_t over = (int64_t)m->at * len - m->end;
    if (over > 0) d->pend_n = over >= len ? 0 : len - (int)over;
    return d->pend_n > 0;
}
static void mp3_seek(Dec *d, int64_t to) {
    Mp3 *m = d->m;
    const int len = m3_len(d->d + m->frame[0]);
    const int64_t p = to;
    int64_t f = p / len - 10;               /* the bit reservoir reaches back at most that far */
    if (f < 0) f = 0;
    if (f > m->nframe) f = m->nframe;
    memset(m->overlap, 0, sizeof m->overlap);
    memset(m->qmf, 0, sizeof m->qmf);
    m->nreserv = 0;
    m->at = (int)f;
    d->drop = p - f * len;
}
