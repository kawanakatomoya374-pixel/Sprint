/* Block-compressed pictures: S3TC (DXT), RGTC and BPTC (BC4 to BC7), ETC1/ETC2/EAC and ASTC (two-dimensional, low dynamic range). Each decoder makes
 * one block of 16 (or 8) bytes into floats, four per pixel, row after row. Included by lib_gl.c. */
typedef struct Bits { const uint8_t *b; int at, end; } Bits;      /* lowest bit first; past the end there are zeros */
static uint32_t take(Bits *s, int n) {
    uint32_t v = 0;
    for (int i = 0; i < n; i++, s->at++) if (s->at < s->end) v |= (uint32_t)(s->b[s->at >> 3] >> (s->at & 7) & 1) << i;
    return v;
}
static uint32_t bits_at(const uint8_t *b, int at, int n) { Bits s = {b, at, 128}; return take(&s, n); }
static int clamp255(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static void px8(float *o, int r, int g, int b, int a) { o[0] = (float)r / 255.0f; o[1] = (float)g / 255.0f; o[2] = (float)b / 255.0f; o[3] = (float)a / 255.0f; }

/* ---- DXT1, DXT3, DXT5, BC4, BC5 ---- */
static void rgb565(uint32_t v, int *c) {
    const int r = (int)(v >> 11 & 31), g = (int)(v >> 5 & 63), b = (int)(v & 31);
    c[0] = r << 3 | r >> 2; c[1] = g << 2 | g >> 4; c[2] = b << 3 | b >> 2;
}
static void dxt_colors(const uint8_t *b, float *o, int dxt1) {
    int c[4][4];
    const uint32_t c0 = (uint32_t)get_le(b, 2), c1 = (uint32_t)get_le(b + 2, 2), idx = (uint32_t)get_le(b + 4, 4);
    rgb565(c0, c[0]); rgb565(c1, c[1]);
    c[0][3] = c[1][3] = c[2][3] = c[3][3] = 255;
    if (c0 > c1 || !dxt1) for (int i = 0; i < 3; i++) { c[2][i] = (2 * c[0][i] + c[1][i]) / 3; c[3][i] = (c[0][i] + 2 * c[1][i]) / 3; }
    else { for (int i = 0; i < 3; i++) { c[2][i] = (c[0][i] + c[1][i]) / 2; c[3][i] = 0; } c[3][3] = 0; }
    for (int i = 0; i < 16; i++) { const int *p = c[idx >> (2 * i) & 3]; px8(o + 4 * i, p[0], p[1], p[2], p[3]); }
}
/* one channel of 8 bytes: v[16] */
static void rgtc_channel(const uint8_t *b, int is_signed, int *v) {
    const int a0 = is_signed ? (int8_t)b[0] : b[0], a1 = is_signed ? (int8_t)b[1] : b[1];
    int t[8] = {a0, a1};
    if (a0 > a1) for (int i = 1; i < 7; i++) t[i + 1] = (a0 * (7 - i) + a1 * i) / 7;
    else { for (int i = 1; i < 5; i++) t[i + 1] = (a0 * (5 - i) + a1 * i) / 5; t[6] = is_signed ? -127 : 0; t[7] = is_signed ? 127 : 255; }
    const uint64_t idx = get_le(b + 2, 6);
    for (int i = 0; i < 16; i++) v[i] = t[idx >> (3 * i) & 7];
}
static void bc_block(int f, const uint8_t *b, float *o) {      /* f: BL_DXT1 .. BL_BC5S */
    int v[16];
    if (f <= BL_DXT5) dxt_colors(f == BL_DXT1 ? b : b + 8, o, f == BL_DXT1);
    if (f == BL_DXT1) return;
    if (f == BL_DXT3) { const uint64_t a = get_le(b, 8); for (int i = 0; i < 16; i++) o[4 * i + 3] = (float)(a >> (4 * i) & 15) / 15.0f; return; }
    const int sg = f == BL_BC4S || f == BL_BC5S;
    rgtc_channel(b, sg, v);
    for (int i = 0; i < 16; i++) {
        const float x = sg ? (float)(v[i] < -127 ? -127 : v[i]) / 127.0f : (float)v[i] / 255.0f;
        if (f == BL_DXT5) o[4 * i + 3] = x;
        else { o[4 * i] = x; o[4 * i + 1] = o[4 * i + 2] = 0.0f; o[4 * i + 3] = 1.0f; }
    }
    if (f < BL_BC5) return;
    rgtc_channel(b + 8, sg, v);
    for (int i = 0; i < 16; i++) o[4 * i + 1] = sg ? (float)(v[i] < -127 ? -127 : v[i]) / 127.0f : (float)v[i] / 255.0f;
}

/* ---- BC6H and BC7 ---- */
static const uint8_t bptc_anchor2[64] = {15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2, 15, 15, 6, 8,
    2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6, 6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15};
static const uint8_t bptc_anchor3[2][64] = {{3, 3, 15, 15, 8, 3, 15, 15, 8, 8, 6, 6, 6, 5, 3, 3, 3, 3, 8, 15, 3, 3, 6, 10, 5, 8, 8, 6, 8, 5, 15, 15, 8, 15, 3, 5, 6, 10,
    8, 15, 15, 3, 15, 5, 15, 15, 15, 15, 3, 15, 5, 5, 5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3, 3},
    {15, 8, 8, 3, 15, 15, 3, 8, 15, 15, 15, 15, 15, 15, 15, 8, 15, 8, 15, 3, 15, 8, 15, 8, 3, 15, 6, 10, 15, 15, 10, 8, 15, 3, 15, 10, 10, 8, 9, 10, 6, 15, 8, 15, 3, 6,
    6, 8, 15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8}};
static const uint16_t bptc_part2[64] = {0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000,
    0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c, 0xaaaa, 0xf0f0, 0x5a5a, 0x33cc,
    0x3c3c, 0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660, 0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6, 0x639c,
    0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22};
static const uint32_t bptc_part3[64] = {0xaa685050, 0x6a5a5040, 0x5a5a4200, 0x5450a0a8, 0xa5a50000, 0xa0a05050, 0x5555a0a0, 0x5a5a5050, 0xaa550000, 0xaa555500,
    0xaaaa5500, 0x90909090, 0x94949494, 0xa4a4a4a4, 0xa9a59450, 0x2a0a4250, 0xa5945040, 0x0a425054, 0xa5a5a500, 0x55a0a0a0, 0xa8a85454, 0x6a6a4040, 0xa4a45000,
    0x1a1a0500, 0x0050a4a4, 0xaaa59090, 0x14696914, 0x69691400, 0xa08585a0, 0xaa821414, 0x50a4a450, 0x6a5a0200, 0xa9a58000, 0x5090a0a8, 0xa8a09050, 0x24242424,
    0x00aa5500, 0x24924924, 0x24499224, 0x50a50a50, 0x500aa550, 0xaaaa4444, 0x66660000, 0xa5a0a5a0, 0x50a050a0, 0x69286928, 0x44aaaa44, 0x66666600, 0xaa444444,
    0x54a854a8, 0x95809580, 0x96969600, 0xa85454a8, 0x80959580, 0xaa141414, 0x96960000, 0xaaaa1414, 0xa05050a0, 0xa0a5a5a0, 0x96000000, 0x40804080, 0xa9a8a9a8,
    0xaaaaaa44, 0x2a4a5254};
/* BC6H: the fields of each mode in the order of the bits: channel, end point << 2, first bit << 4, bits << 8, 0x1000 = highest bit first */
static const uint8_t bc6_code[14] = {0, 1, 2, 6, 10, 14, 18, 22, 26, 30, 3, 7, 11, 15};
static const uint16_t bc6_fields[14][26] = {
    {0x149, 0x14a, 0x14e, 0xa00, 0xa01, 0xa02, 0x504, 0x14d, 0x409, 0x505, 0x10e, 0x40d, 0x506, 0x11e, 0x40a, 0x508, 0x12e, 0x50c, 0x13e},
    {0x159, 0x14d, 0x15d, 0x700, 0x10e, 0x11e, 0x14a, 0x701, 0x15a, 0x12e, 0x149, 0x702, 0x13e, 0x15e, 0x14e, 0x604, 0x409, 0x605, 0x40d, 0x606, 0x40a, 0x608, 0x60c},
    {0xa00, 0xa01, 0xa02, 0x504, 0x1a0, 0x409, 0x405, 0x1a1, 0x10e, 0x40d, 0x406, 0x1a2, 0x11e, 0x40a, 0x508, 0x12e, 0x50c, 0x13e},
    {0xa00, 0xa01, 0xa02, 0x404, 0x1a0, 0x14d, 0x409, 0x505, 0x1a1, 0x40d, 0x406, 0x1a2, 0x11e, 0x40a, 0x408, 0x10e, 0x12e, 0x40c, 0x149, 0x13e},
    {0xa00, 0xa01, 0xa02, 0x404, 0x1a0, 0x14a, 0x409, 0x405, 0x1a1, 0x10e, 0x40d, 0x506, 0x1a2, 0x40a, 0x408, 0x11e, 0x12e, 0x40c, 0x14e, 0x13e},
    {0x900, 0x14a, 0x901, 0x149, 0x902, 0x14e, 0x504, 0x14d, 0x409, 0x505, 0x10e, 0x40d, 0x506, 0x11e, 0x40a, 0x508, 0x12e, 0x50c, 0x13e},
    {0x800, 0x14d, 0x14a, 0x801, 0x12e, 0x149, 0x802, 0x13e, 0x14e, 0x604, 0x409, 0x505, 0x10e, 0x40d, 0x506, 0x11e, 0x40a, 0x608, 0x60c},
    {0x800, 0x10e, 0x14a, 0x801, 0x159, 0x149, 0x802, 0x15d, 0x14e, 0x504, 0x14d, 0x409, 0x605, 0x40d, 0x506, 0x11e, 0x40a, 0x508, 0x12e, 0x50c, 0x13e},
    {0x800, 0x11e, 0x14a, 0x801, 0x15a, 0x149, 0x802, 0x15e, 0x14e, 0x504, 0x14d, 0x409, 0x505, 0x10e, 0x40d, 0x606, 0x40a, 0x508, 0x12e, 0x50c, 0x13e},
    {0x600, 0x14d, 0x10e, 0x11e, 0x14a, 0x601, 0x159, 0x15a, 0x12e, 0x149, 0x602, 0x15d, 0x13e, 0x15e, 0x14e, 0x604, 0x409, 0x605, 0x40d, 0x606, 0x40a, 0x608, 0x60c},
    {0xa00, 0xa01, 0xa02, 0xa04, 0xa05, 0xa06},
    {0xa00, 0xa01, 0xa02, 0x904, 0x1a0, 0x905, 0x1a1, 0x906, 0x1a2},
    {0xa00, 0xa01, 0xa02, 0x804, 0x12a0, 0x805, 0x12a1, 0x806, 0x12a2},
    {0xa00, 0xa01, 0xa02, 0x404, 0x16a0, 0x405, 0x16a1, 0x406, 0x16a2}};
static const uint8_t bptc_weights[3][16] = {{0, 21, 43, 64}, {0, 9, 18, 27, 37, 46, 55, 64}, {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64}};
/* subsets, partition bits, rotation bits, index selection, colour bits, alpha bits, a p-bit per end point, a p-bit per subset, index bits, second index bits */
static const uint8_t bc7_modes[8][10] = {{3, 4, 0, 0, 4, 0, 1, 0, 3, 0}, {2, 6, 0, 0, 6, 0, 0, 1, 3, 0}, {3, 6, 0, 0, 5, 0, 0, 0, 2, 0}, {2, 6, 0, 0, 7, 0, 1, 0, 2, 0},
    {1, 0, 2, 1, 5, 6, 0, 0, 2, 3}, {1, 0, 2, 0, 7, 8, 0, 0, 2, 2}, {1, 0, 0, 0, 7, 7, 1, 0, 4, 0}, {2, 6, 0, 0, 5, 5, 1, 0, 2, 0}};
static int bptc_subset(int ns, uint32_t part, int i) { return ns == 2 ? bptc_part2[part] >> i & 1 : ns == 3 ? (int)(bptc_part3[part] >> (2 * i) & 3) : 0; }
static int bptc_anchor(int ns, uint32_t part, int i) {
    return i == 0 || (ns == 2 && i == bptc_anchor2[part]) || (ns == 3 && (i == bptc_anchor3[0][part] || i == bptc_anchor3[1][part]));
}
static void bc7_block(const uint8_t *b, float *o) {
    Bits s = {b, 0, 128};
    int mode = 0, e[6][4];
    while (mode < 8 && !take(&s, 1)) mode++;
    if (mode == 8) { memset(o, 0, 64 * sizeof *o); return; }
    const uint8_t *m = bc7_modes[mode];
    const int ns = m[0], ends = 2 * ns;
    const uint32_t part = take(&s, m[1]), rot = take(&s, m[2]), sel = take(&s, m[3]);
    for (int c = 0; c < 4; c++) for (int i = 0; i < ends; i++) e[i][c] = (int)take(&s, c < 3 ? m[4] : m[5]);
    uint32_t p[6] = {0};
    const int extra = m[6] || m[7];
    if (m[6]) for (int i = 0; i < ends; i++) p[i] = take(&s, 1);
    if (m[7]) for (int i = 0; i < ns; i++) p[2 * i] = p[2 * i + 1] = take(&s, 1);
    for (int i = 0; i < ends; i++) for (int c = 0; c < 4; c++) {
        int n = c < 3 ? m[4] : m[5];
        if (!n) { e[i][c] = 255; continue; }
        if (extra) { e[i][c] = e[i][c] << 1 | (int)p[i]; n++; }
        e[i][c] <<= 8 - n;
        e[i][c] |= e[i][c] >> n;
    }
    int w[2][16];
    for (int i = 0; i < 16; i++) w[0][i] = w[1][i] = bptc_weights[m[8] - 2][take(&s, m[8] - bptc_anchor(ns, part, i))];
    if (m[9]) for (int i = 0; i < 16; i++) w[1][i] = bptc_weights[m[9] - 2][take(&s, m[9] - (i == 0))];
    for (int i = 0; i < 16; i++) {
        const int k = 2 * bptc_subset(ns, part, i), wc = w[sel][i], wa = w[1 - sel][i];
        int v[4];
        for (int c = 0; c < 4; c++) { const int x = c < 3 ? wc : wa; v[c] = (e[k][c] * (64 - x) + e[k + 1][c] * x + 32) >> 6; }
        if (rot) { const int x = v[3]; v[3] = v[rot - 1]; v[rot - 1] = x; }
        px8(o + 4 * i, v[0], v[1], v[2], v[3]);
    }
}
static const uint8_t bc6_bits[14][4] = {{10, 5, 5, 5}, {7, 6, 6, 6}, {11, 5, 4, 4}, {11, 4, 5, 4}, {11, 4, 4, 5}, {9, 5, 5, 5}, {8, 6, 5, 5}, {8, 5, 6, 5}, {8, 5, 5, 6}, {6, 6, 6, 6},
    {10, 10, 10, 10}, {11, 9, 9, 9}, {12, 8, 8, 8}, {16, 4, 4, 4}};
static int sign_of(int v, int bits) { return v >> (bits - 1) & 1 ? v - (1 << bits) : v; }
static int bc6_widen(int v, int bits, int sg) {
    if (!sg) return bits >= 15 ? v : v == 0 ? 0 : v == (1 << bits) - 1 ? 0xffff : ((v << 16) + 0x8000) >> bits;
    if (bits >= 16) return v;
    const int a = v < 0 ? -v : v, u = a == 0 ? 0 : a >= (1 << (bits - 1)) - 1 ? 0x7fff : ((a << 15) + 0x4000) >> (bits - 1);
    return v < 0 ? -u : u;
}
static void bc6_block(const uint8_t *b, int sg, float *o) {
    Bits s = {b, 0, 128};
    uint32_t code = take(&s, 2);
    int mode = 0, e[4][3] = {{0}};
    if (code > 1) code |= take(&s, 3) << 2;
    while (mode < 14 && bc6_code[mode] != code) mode++;
    if (mode == 14) { for (int i = 0; i < 16; i++) { o[4 * i] = o[4 * i + 1] = o[4 * i + 2] = 0.0f; o[4 * i + 3] = 1.0f; } return; }
    for (const uint16_t *f = bc6_fields[mode]; f < bc6_fields[mode] + 26 && *f; f++) {
        const int n = *f >> 8 & 15;
        uint32_t v = take(&s, n);
        if (*f & 0x1000) { uint32_t r = 0; for (int i = 0; i < n; i++) r |= (v >> i & 1) << (n - 1 - i); v = r; }
        e[*f >> 2 & 3][*f & 3] |= (int)(v << (*f >> 4 & 15));
    }
    const int ns = mode < 10 ? 2 : 1, wide = bc6_bits[mode][0], ib = ns == 2 ? 3 : 4;
    const uint32_t part = ns == 2 ? take(&s, 5) : 0;
    for (int i = 0; i < 2 * ns; i++) for (int c = 0; c < 3; c++) {
        const int delta = mode != 9 && mode != 10, n = i ? bc6_bits[mode][1 + c] : wide;
        if (sg || (i && delta)) e[i][c] = sign_of(e[i][c], n);
        if (i && delta) { e[i][c] = (e[i][c] + e[0][c]) & ((1 << wide) - 1); if (sg) e[i][c] = sign_of(e[i][c], wide); }
    }
    for (int i = 0; i < 2 * ns; i++) for (int c = 0; c < 3; c++) e[i][c] = bc6_widen(e[i][c], wide, sg);
    for (int i = 0; i < 16; i++) {
        const int k = 2 * bptc_subset(ns, part, i), w = bptc_weights[ib - 2][take(&s, ib - bptc_anchor(ns, part, i))];
        for (int c = 0; c < 3; c++) {
            const int v = (e[k][c] * (64 - w) + e[k + 1][c] * w + 32) >> 6;
            o[4 * i + c] = half_float(!sg ? (uint32_t)(v * 31) >> 6 : v < 0 ? (uint32_t)(-v * 31) >> 5 | 0x8000u : (uint32_t)(v * 31) >> 5);
        }
        o[4 * i + 3] = 1.0f;
    }
}

/* ---- ETC1, ETC2, EAC ---- */
static const uint8_t etc_steps[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}}, etc_far[8] = {3, 6, 11, 16, 23, 32, 41, 64};
static const int8_t eac_steps[16][8] = {{-3, -6, -9, -15, 2, 5, 8, 14}, {-3, -7, -10, -13, 2, 6, 9, 12}, {-2, -5, -8, -13, 1, 4, 7, 12}, {-2, -4, -6, -13, 1, 3, 5, 12}, {-3, -6, -8, -12, 2, 5, 7, 11},
    {-3, -7, -9, -11, 2, 6, 8, 10}, {-4, -7, -8, -11, 3, 6, 7, 10}, {-3, -5, -8, -11, 2, 4, 7, 10}, {-2, -6, -8, -10, 1, 5, 7, 9}, {-2, -5, -8, -10, 1, 4, 7, 9}, {-2, -4, -8, -10, 1, 3, 7, 9},
    {-2, -5, -7, -10, 1, 4, 6, 9}, {-3, -4, -7, -10, 2, 3, 6, 9}, {-1, -2, -3, -10, 0, 1, 2, 9}, {-4, -6, -8, -9, 3, 5, 7, 8}, {-3, -5, -7, -9, 2, 4, 6, 8}};
static int wider(uint64_t v, int bits) { return (int)(v << (8 - bits) | v >> (2 * bits - 8)); }
static void etc_block(const uint8_t *b, int punch, float *o) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v = v << 8 | b[i];
#define E(hi, n) (v >> ((hi) - (n) + 1) & ((1u << (n)) - 1))
    const int diff = punch || E(33, 1), clear = punch && !E(33, 1);
    int c[2][3], base[2][3], over = -1;
    for (int k = 0; k < 3; k++) {
        const int at = 63 - 8 * k;
        if (!diff) { base[0][k] = (int)E(at, 4) * 17; base[1][k] = (int)E(at - 4, 4) * 17; continue; }
        const int x = (int)E(at, 5), y = x + sign_of((int)E(at - 5, 3), 3);
        if ((y < 0 || y > 31) && over < 0) over = k;
        if (over < 0) { base[0][k] = wider((uint64_t)x, 5); base[1][k] = wider((uint64_t)y, 5); }
    }
    if (over == 2) {
        const int p[3][3] = {{wider(E(62, 6), 6), wider(E(56, 1) << 6 | E(54, 6), 7), wider(E(48, 1) << 5 | E(44, 2) << 3 | E(41, 3), 6)},
            {wider(E(38, 5) << 1 | E(32, 1), 6), wider(E(31, 7), 7), wider(E(24, 6), 6)}, {wider(E(18, 6), 6), wider(E(12, 7), 7), wider(E(5, 6), 6)}};
        for (int i = 0; i < 16; i++) {
            for (int k = 0; k < 3; k++) c[0][k] = clamp255(((i & 3) * (p[1][k] - p[0][k]) + (i >> 2) * (p[2][k] - p[0][k]) + 4 * p[0][k] + 2) >> 2);
            px8(o + 4 * i, c[0][0], c[0][1], c[0][2], 255);
        }
        return;
    }
    int paint[4][3];
    if (over == 0) {
        const uint64_t f[6] = {E(60, 2) << 2 | E(57, 2), E(55, 4), E(51, 4), E(47, 4), E(43, 4), E(39, 4)};
        const int d = etc_far[E(35, 2) << 1 | E(32, 1)];
        for (int k = 0; k < 3; k++) {
            const int y = (int)f[3 + k] * 17;
            paint[0][k] = (int)f[k] * 17; paint[1][k] = clamp255(y + d); paint[2][k] = y; paint[3][k] = clamp255(y - d);
        }
    } else if (over == 1) {
        const uint64_t f[6] = {E(62, 4), E(58, 3) << 1 | E(52, 1), E(51, 1) << 3 | E(49, 3), E(46, 4), E(42, 4), E(38, 4)};
        const int d = etc_far[E(34, 1) << 2 | E(32, 1) << 1 | ((f[0] << 8 | f[1] << 4 | f[2]) >= (f[3] << 8 | f[4] << 4 | f[5]))];
        for (int k = 0; k < 3; k++) {
            const int x = (int)f[k] * 17, y = (int)f[3 + k] * 17;
            paint[0][k] = clamp255(x + d); paint[1][k] = clamp255(x - d); paint[2][k] = clamp255(y + d); paint[3][k] = clamp255(y - d);
        }
    }
    for (int i = 0; i < 16; i++) {
        const int x = i & 3, y = i >> 2, n = x * 4 + y, idx = (int)(v >> (16 + n) & 1) << 1 | (int)(v >> n & 1);
        float *q = o + 4 * i;
        if (clear && idx == 2) { q[0] = q[1] = q[2] = q[3] = 0.0f; continue; }
        if (over >= 0) { px8(q, paint[idx][0], paint[idx][1], paint[idx][2], 255); continue; }
        const int half = E(32, 1) ? y >> 1 : x >> 1, step = clear && !(idx & 1) ? 0 : etc_steps[half ? E(36, 3) : E(39, 3)][idx & 1], *p = base[half];
        const int d = idx & 2 ? -step : step;
        px8(q, clamp255(p[0] + d), clamp255(p[1] + d), clamp255(p[2] + d), 255);
    }
#undef E
}
static void eac_channel(const uint8_t *b, int how, float *o) {      /* how: 0 alpha of 8 bits, 1 unsigned and 2 signed of 11 */
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v = v << 8 | b[i];
    const int mul = b[1] >> 4, base = how == 2 ? ((int8_t)b[0] == -128 ? -127 : (int8_t)b[0]) : b[0];
    for (int i = 0; i < 16; i++) {
        const int n = (i & 3) * 4 + (i >> 2), step = eac_steps[b[1] & 15][v >> (45 - 3 * n) & 7];
        int x;
        if (how == 0) { o[4 * i] = (float)clamp255(base + step * mul) / 255.0f; continue; }
        x = base * 8 + (how == 1 ? 4 : 0) + (mul ? step * mul * 8 : step);
        if (how == 1) { x = x < 0 ? 0 : x > 2047 ? 2047 : x; o[4 * i] = (float)(x << 5 | x >> 6) / 65535.0f; }
        else {
            x = x < -1023 ? -1023 : x > 1023 ? 1023 : x;
            const int a = x < 0 ? -x : x, w = a << 5 | a >> 5;
            o[4 * i] = (float)(x < 0 ? -w : w) / 32767.0f;
        }
    }
}

/* ---- ASTC ---- */
typedef struct Ise { uint8_t levels, bits, kind; } Ise;      /* kind: 0 bits only, 3 with a trit, 5 with a quint */
static const Ise ise_kinds[21] = {{2, 1, 0}, {3, 0, 3}, {4, 2, 0}, {5, 0, 5}, {6, 1, 3}, {8, 3, 0}, {10, 1, 5}, {12, 2, 3}, {16, 4, 0}, {20, 2, 5}, {24, 3, 3}, {32, 5, 0}, {40, 3, 5}, {48, 4, 3}, {64, 6, 0},
    {80, 4, 5}, {96, 5, 3}, {128, 7, 0}, {160, 5, 5}, {192, 6, 3}, {0, 8, 0}};
static int ise_size(const Ise *k, int n) { return n * k->bits + (k->kind == 3 ? (8 * n + 4) / 5 : k->kind == 5 ? (7 * n + 2) / 3 : 0); }
/* n values: the plain bits and the trit or quint of each */
static void ise_read(const uint8_t *b, int at, const Ise *k, int n, uint8_t *low, uint8_t *digit) {
    static const uint8_t tb[5] = {2, 2, 1, 2, 1}, qb[3] = {3, 2, 2};
    Bits s = {b, at, at + ise_size(k, n)};
    const int group = k->kind == 3 ? 5 : k->kind == 5 ? 3 : 1;
    for (int i = 0; i < n; i += group) {
        uint32_t t = 0, m[5] = {0}, d[5] = {0};
        for (int j = 0, sh = 0; j < group; j++) {
            m[j] = take(&s, k->bits);
            if (k->kind) { const int w = k->kind == 3 ? tb[j] : qb[j]; t |= take(&s, w) << sh; sh += w; }
        }
#define B(x) (t >> (x) & 1)
        if (k->kind == 3) {
            uint32_t c;
            if ((t >> 2 & 7) == 7) { c = (t >> 5 & 7) << 2 | (t & 3); d[4] = d[3] = 2; }
            else { c = t & 31; if ((t >> 5 & 3) == 3) { d[4] = 2; d[3] = B(7); } else { d[4] = B(7); d[3] = t >> 5 & 3; } }
            if ((c & 3) == 3) { d[2] = 2; d[1] = c >> 4 & 1; d[0] = (c >> 3 & 1) << 1 | ((c >> 2 & 1) & ~(c >> 3 & 1)); }
            else if ((c >> 2 & 3) == 3) { d[2] = d[1] = 2; d[0] = c & 3; }
            else { d[2] = c >> 4 & 1; d[1] = c >> 2 & 3; d[0] = (c >> 1 & 1) << 1 | ((c & 1) & ~(c >> 1 & 1)); }
        } else if (k->kind == 5) {
            if ((t >> 1 & 3) == 3 && (t >> 5 & 3) == 0) { d[2] = B(0) << 2 | (B(4) & ~B(0) & 1) << 1 | (B(3) & ~B(0) & 1); d[1] = d[0] = 4; }
            else {
                uint32_t c;
                if ((t >> 1 & 3) == 3) { d[2] = 4; c = (t >> 3 & 3) << 3 | (~(t >> 5) & 3) << 1 | B(0); } else { d[2] = t >> 5 & 3; c = t & 31; }
                if ((c & 7) == 5) { d[1] = 4; d[0] = c >> 3 & 3; } else { d[1] = c >> 3 & 3; d[0] = c & 7; }
            }
        }
#undef B
        for (int j = 0; j < group && i + j < n; j++) { low[i + j] = (uint8_t)m[j]; digit[i + j] = (uint8_t)d[j]; }
    }
}
static int bit_fill(uint32_t v, int bits, int to) {      /* the bits again and again until there are `to` */
    uint32_t r = 0;
    for (int at = to - bits; at > -bits; at -= bits) r |= at >= 0 ? v << at : v >> -at;
    return (int)r;
}
static int astc_color(const Ise *k, int m, int d) {
    static const uint8_t c3[7] = {0, 204, 93, 44, 22, 11, 5}, c5[6] = {0, 113, 54, 26, 13, 6};
    if (!k->kind) return bit_fill((uint32_t)m, k->bits, 8);
    const int a = m & 1 ? 511 : 0, x = m >> 1;      /* x: the bits above the lowest */
    int b = 0;
    if (k->kind == 3) switch (k->bits) {
        case 2: b = x * 0x116; break;
        case 3: b = x << 7 | x << 2 | x; break;
        case 4: b = x << 6 | x; break;
        case 5: b = x << 5 | x >> 2; break;
        case 6: b = x << 4 | x >> 4; break;
        default: break;
    } else switch (k->bits) {
        case 2: b = x * 0x10c; break;
        case 3: b = x << 7 | x << 1 | x >> 1; break;
        case 4: b = x << 6 | x >> 1; break;
        case 5: b = x << 5 | x >> 3; break;
        default: break;
    }
    const int t = (d * (k->kind == 3 ? c3 : c5)[k->bits] + b) ^ a;
    return (a & 0x80) | t >> 2;
}
static int astc_weight(const Ise *k, int m, int d) {
    static const uint8_t c3[4] = {0, 50, 23, 11}, c5[3] = {0, 28, 13}, t3[3] = {0, 32, 63}, t5[5] = {0, 16, 32, 47, 63};
    int t;
    if (!k->kind) t = bit_fill((uint32_t)m, k->bits, 6);
    else if (!k->bits) t = k->kind == 3 ? t3[d] : t5[d];
    else {
        const int a = m & 1 ? 127 : 0, x = m >> 1, b = k->bits == 1 ? 0 : k->kind == 3 ? (k->bits == 2 ? x * 0x45 : x << 5 | x) : x * 0x42;
        t = (d * (k->kind == 3 ? c3 : c5)[k->bits] + b) ^ a;
        t = (a & 0x20) | t >> 2;
    }
    return t > 32 ? t + 1 : t;
}
static uint32_t astc_hash(uint32_t p) {
    p ^= p >> 15; p -= p << 17; p += p << 7; p += p << 4; p ^= p >> 5; p += p << 16; p ^= p >> 7; p ^= p >> 3; p ^= p << 6; p ^= p >> 17;
    return p;
}
static int astc_part(uint32_t seed, int x, int y, int parts, int small) {
    static const uint8_t at[11] = {0, 4, 8, 12, 16, 20, 24, 28, 18, 22, 26};
    int s[12];
    if (small) { x <<= 1; y <<= 1; }
    seed += (uint32_t)(parts - 1) * 1024;
    const uint32_t r = astc_hash(seed);
    for (int i = 0; i < 11; i++) s[i] = (int)(r >> at[i] & 15);
    s[11] = (int)((r >> 30 | r << 2) & 15);
    const int a = seed & 2 ? 4 : 5, b = parts == 3 ? 6 : 5, h1 = seed & 1 ? a : b, h2 = seed & 1 ? b : a, h3 = seed & 16 ? h1 : h2;
    for (int i = 0; i < 12; i++) s[i] = s[i] * s[i] >> (i >= 8 ? h3 : i & 1 ? h2 : h1);
    int v[4], best = 0;
    for (int i = 0; i < 4; i++) v[i] = i < parts || i < 2 ? (int)((uint32_t)(s[2 * i] * x + s[2 * i + 1] * y) + (r >> (14 - 4 * i))) & 63 : 0;
    for (int i = 1; i < 4; i++) if (v[i] > v[best]) best = i;
    return best;
}
static void astc_transfer(int *a, int *b) { *b = *b >> 1 | (*a & 0x80); *a = *a >> 1 & 0x3f; if (*a & 0x20) *a -= 0x40; }
static void astc_set(int *e, int r, int g, int b, int a, int blue) {
    e[0] = clamp255(blue ? (r + b) >> 1 : r); e[1] = clamp255(blue ? (g + b) >> 1 : g); e[2] = clamp255(b); e[3] = clamp255(a);
}
/* the two end points of a colour mode from its values; 0 for the modes of high dynamic range */
static int astc_ends(int mode, int *v, int *p, int *q) {
    const int alpha = mode >= 12;
    switch (mode) {
        case 0: astc_set(p, v[0], v[0], v[0], 255, 0); astc_set(q, v[1], v[1], v[1], 255, 0); return 1;
        case 1: { const int l = v[0] >> 2 | (v[1] & 0xc0), h = l + (v[1] & 0x3f); astc_set(p, l, l, l, 255, 0); astc_set(q, h, h, h, 255, 0); return 1; }
        case 4: astc_set(p, v[0], v[0], v[0], v[2], 0); astc_set(q, v[1], v[1], v[1], v[3], 0); return 1;
        case 5: astc_transfer(&v[1], &v[0]); astc_transfer(&v[3], &v[2]); astc_set(p, v[0], v[0], v[0], v[2], 0); astc_set(q, v[0] + v[1], v[0] + v[1], v[0] + v[1], v[2] + v[3], 0); return 1;
        case 6: case 10: astc_set(p, v[0] * v[3] >> 8, v[1] * v[3] >> 8, v[2] * v[3] >> 8, mode == 6 ? 255 : v[4], 0); astc_set(q, v[0], v[1], v[2], mode == 6 ? 255 : v[5], 0); return 1;
        case 8: case 12: {
            const int a = alpha ? v[6] : 255, b = alpha ? v[7] : 255;
            if (v[1] + v[3] + v[5] >= v[0] + v[2] + v[4]) { astc_set(p, v[0], v[2], v[4], a, 0); astc_set(q, v[1], v[3], v[5], b, 0); }
            else { astc_set(p, v[1], v[3], v[5], b, 1); astc_set(q, v[0], v[2], v[4], a, 1); }
            return 1;
        }
        case 9: case 13: {
            for (int i = 0; i < (alpha ? 8 : 6); i += 2) astc_transfer(&v[i + 1], &v[i]);
            const int a = alpha ? v[6] : 255, b = alpha ? v[6] + v[7] : 255, back = v[1] + v[3] + v[5] < 0;
            astc_set(back ? q : p, v[0], v[2], v[4], a, back); astc_set(back ? p : q, v[0] + v[1], v[2] + v[3], v[4] + v[5], b, back);
            return 1;
        }
        default: return 0;
    }
}
static int astc_grid(uint32_t m, int *w, int *h, int *dual, int *range) {
    const int a = (int)(m >> 5 & 3), b = (int)(m >> 7 & 3);
    int r, high = (int)(m >> 9 & 1);
    *dual = (int)(m >> 10 & 1);
    if (m & 3) {
        r = (int)((m >> 4 & 1) | (m & 3) << 1);
        switch (m >> 2 & 3) {
            case 0: *w = b + 4; *h = a + 2; break;
            case 1: *w = b + 8; *h = a + 2; break;
            case 2: *w = a + 2; *h = b + 8; break;
            default: if (b & 2) { *w = (b & 1) + 2; *h = a + 2; } else { *w = a + 2; *h = (b & 1) + 6; }
        }
    } else {
        r = (int)((m >> 4 & 1) | (m >> 2 & 3) << 1);
        if (r < 2) return 0;
        switch (b) {
            case 0: *w = 12; *h = a + 2; break;
            case 1: *w = a + 2; *h = 12; break;
            case 2: *w = a + 6; *h = (int)(m >> 9 & 3) + 6; *dual = high = 0; break;
            default: if (a > 1) return 0; *w = a ? 10 : 6; *h = a ? 6 : 10;
        }
    }
    *range = r - 2 + 6 * high;
    return 1;
}
static int astc_try(const uint8_t *b, int bw, int bh, float *o) {      /* 0: not a block that can be read */
    const uint32_t mode = bits_at(b, 0, 11);
    int gw = 0, gh = 0, dual = 0, range = 0;
    if ((mode & 0x1ff) == 0x1fc) {      /* one colour */
        const uint32_t s0 = bits_at(b, 12, 13), s1 = bits_at(b, 25, 13), t0 = bits_at(b, 38, 13), t1 = bits_at(b, 51, 13);
        if (mode & 0x200 || (!(s0 == 8191 && s1 == 8191 && t0 == 8191 && t1 == 8191) && (s0 >= s1 || t0 >= t1))) return 0;
        for (int i = 0; i < bw * bh; i++) px8(o + 4 * i, b[9], b[11], b[13], b[15]);
        return 1;
    }
    if (!astc_grid(mode, &gw, &gh, &dual, &range) || gw > bw || gh > bh) return 0;
    const int parts = (int)bits_at(b, 11, 2) + 1, planes = dual + 1, nw = gw * gh * planes, wbits = nw <= 64 ? ise_size(&ise_kinds[range], nw) : 0;
    if ((dual && parts == 4) || nw > 64 || wbits < 24 || wbits > 96) return 0;
    int at = 17, extra = 0, cem[4], nv = 0;
    uint32_t seed = 0;
    if (parts == 1) cem[0] = (int)bits_at(b, 13, 4);
    else {
        uint32_t c = bits_at(b, 23, 6);
        seed = bits_at(b, 13, 10);
        at = 29;
        if ((c & 3) == 0) for (int i = 0; i < parts; i++) cem[i] = (int)(c >> 2);
        else {
            extra = 3 * parts - 4;
            c |= bits_at(b, 128 - wbits - extra, extra) << 6;
            for (int i = 0; i < parts; i++) cem[i] = (int)(((c & 3) - 1 + (c >> (2 + i) & 1)) << 2 | (c >> (2 + parts + 2 * i) & 3));
        }
    }
    for (int i = 0; i < parts; i++) nv += 2 * ((cem[i] >> 2) + 1);
    const int room = 128 - wbits - extra - 2 * dual - at;
    int q = 20;
    if (nv > 18) return 0;
    while (q >= 4 && ise_size(&ise_kinds[q], nv) > room) q--;
    if (q < 4) return 0;
    const int plane_channel = dual ? (int)bits_at(b, 128 - wbits - extra - 2, 2) : -1;
    uint8_t low[64], digit[64], back[16];
    int v[20], fine[4], ends[4][2][4], w[64 + 32] = {0};
    ise_read(b, at, &ise_kinds[q], nv, low, digit);
    for (int i = 0; i < nv; i++) v[i] = astc_color(&ise_kinds[q], low[i], digit[i]);
    for (int i = 0, k = 0; i < parts; k += 2 * ((cem[i] >> 2) + 1), i++) fine[i] = astc_ends(cem[i], v + k, ends[i][0], ends[i][1]);
    for (int i = 0; i < 16; i++) { uint32_t x = b[15 - i], r = 0; for (int k = 0; k < 8; k++) r |= (x >> k & 1) << (7 - k); back[i] = (uint8_t)r; }
    ise_read(back, 0, &ise_kinds[range], nw, low, digit);
    for (int i = 0; i < nw; i++) w[i] = astc_weight(&ise_kinds[range], low[i], digit[i]);
    const int ds = (1024 + bw / 2) / (bw - 1), dt = (1024 + bh / 2) / (bh - 1);
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) {
        const int gs = (ds * x * (gw - 1) + 32) >> 6, gt = (dt * y * (gh - 1) + 32) >> 6, fs = gs & 15, ft = gt & 15, w11 = (fs * ft + 8) >> 4, k = (gs >> 4) + (gt >> 4) * gw;
        const int part = parts > 1 ? astc_part(seed, x, y, parts, bw * bh < 31) : 0;
        int weight[2] = {0, 0}, c[4];
        if (!fine[part]) { px8(o + 4 * (y * bw + x), 255, 0, 255, 255); continue; }
        for (int p = 0; p < planes; p++) {
            const int *g = w + k * planes + p;
            weight[p] = (g[0] * (16 - fs - ft + w11) + g[planes] * (fs - w11) + g[gw * planes] * (ft - w11) + g[(gw + 1) * planes] * w11 + 8) >> 4;
        }
        for (int i = 0; i < 4; i++) {
            const int z = weight[i == plane_channel];
            c[i] = ((ends[part][0][i] * 257) * (64 - z) + (ends[part][1][i] * 257) * z + 32) >> 6 >> 8;
        }
        px8(o + 4 * (y * bw + x), c[0], c[1], c[2], c[3]);
    }
    return 1;
}
static void astc_block(const uint8_t *b, int bw, int bh, float *o) { if (!astc_try(b, bw, bh, o)) for (int i = 0; i < bw * bh; i++) px8(o + 4 * i, 255, 0, 255, 255); }
