/* ---------------------------------------------------------------- AArch64 straight from the IR (integer functions)
 * A function whose IR has only integer work is not written as x86-64 first: it gets its own register allocation (graph
 * colouring over x0-x15 and x19-x28) and AArch64 code.  Anything else (floating point, memory operands of the x86 fusing,
 * computed goto, very large frames) goes the old way: x86-64, then the rewrite of lpcc_arm64.inc.
 * Scratch: x8, x16, x17.  x18 is Android's.  Calls follow AAPCS64 (the IR has at most six integer arguments here). */

enum { NX8 = 8, NX16 = 16, NX17 = 17, NXZR = 31 };
#define NV_MAX 12000
static int *na_loc, *na_slot, *na_kon, *na_lab, na_nlab0, na_frame, na_saveoff;
static i64 *na_val;
static unsigned na_saved;

/* v encoded as a logical immediate of the given width: N:immr:imms in bits 22..10, or -1 */
static int na_mask(u64 v, int w) {
    if (w == 32) { v &= 0xffffffffu; v |= v << 32; }
    if (v == 0 || v == ~(u64)0) return -1;
    int e = 64;
    while (e > 2) { int h = e / 2; u64 m = ((u64)1 << h) - 1; if ((v & m) != ((v >> h) & m)) break; e = h; }
    u64 m = e == 64 ? ~(u64)0 : ((u64)1 << e) - 1, x = v & m;
    int ones = 0;
    for (int i = 0; i < e; i++) ones += (int)(x >> i & 1);
    u64 base = ((u64)1 << ones) - 1;
    for (int r = 0; r < e; r++) {
        u64 y = r ? ((x >> r) | (x << (e - r))) & m : x;
        if (y == base) return (e == 64) << 12 | ((e - r) % e) << 6 | ((~(e * 2 - 1) & 0x3f) | (ones - 1));
    }
    return -1;
}
static int na_addimm(i64 v) { return v >= 0 && (v < 4096 || (!(v & 4095) && v < (4096 << 12))); }
static i64 na_wval(int v, int w) { return w == 32 ? (i64)(int32_t)na_val[v] : na_val[v]; }
static int na_pow2(i64 v) { int s = 0; if (v <= 0 || (v & (v - 1))) return -1; while (((i64)1 << s) < v) s++; return s; }

static int na_ok(void) {
    static int off = -1;
    if (off < 0) { const char *e = getenv("LPCC_A64IR"); off = e && *e == '0'; }
    if (off || ir_disp >= 0 || ir_nv > NV_MAX) return 0;
    for (int v = 0; v < ir_nv; v++) if (ir_fl[v]) return 0;
    for (int q = 0; q < ir_nslots; q++) if (ir_slots[q].fixed || ir_slots[q].al > 16) return 0;
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        switch (x->op) {
        case IR_CONST: case IR_MOV: case IR_UN: case IR_EXT: case IR_JMP: case IR_LABEL: case IR_LOAD: case IR_STORE:
        case IR_ADDRSYM: case IR_RET: case IR_ADDRSLOT: break;
        case IR_BIN: if (x->sg == 1) return 0; break;
        case IR_SETCC: case IR_CJMP: case IR_SEL:
            if (x->w <= 1 || x->sg == 1) return 0;
            break;
        case IR_COPY: if (x->imm > 512) return 0; break;
        case IR_CALL:
            if (x->imm) return 0;
            for (int k = 0; k < x->nargs; k++) { int c = x->args[x->nargs + k] & 15; if (c != 0 && c != 5) return 0; }
            break;
        default: return 0;
        }
    }
    return 1;
}

/* may the constant operand v of x (which: 0 = a, 1 = b) go into the instruction itself? */
static int na_immok(IrIns *x, int which, int v) {
    i64 k = na_val[v];
    switch (x->op) {
    case IR_MOV: case IR_RET: case IR_CALL: return 1;
    case IR_STORE: return which == 1 && k == 0;
    case IR_SETCC: case IR_CJMP: case IR_SEL:
        if (which != 1) return 0;
        k = na_wval(v, x->w);
        return x->sg == 2 ? na_mask((u64)k, x->w) >= 0 : na_addimm(k) || na_addimm(-k);
    case IR_BIN:
        if (which != 1) return 0;
        k = na_wval(v, x->w);
        switch (x->k) {
        case B_ADD: case B_SUB: return na_addimm(k) || na_addimm(-k);
        case B_AND: case B_OR: case B_XOR: return na_mask((u64)k, x->w) >= 0;
        case B_SHL: case B_SHR: case B_SAR: case B_ROL: return 1;
        case B_MUL: case B_UDIV: return na_pow2(k) >= 0;
        case B_DIV: return na_pow2(k) >= 1;
        case B_UMOD: return na_pow2(k) >= 1 && na_mask((u64)k - 1, x->w) >= 0;
        default: return 0;
        }
    default: return 0;
    }
}

/* ---- allocation ---- */
#define BS_GET(s, v) ((s)[(v) >> 6] >> ((v) & 63) & 1)
#define BS_SET(s, v) ((s)[(v) >> 6] |= (u64)1 << ((v) & 63))
#define BS_CLR(s, v) ((s)[(v) >> 6] &= ~((u64)1 << ((v) & 63)))
static int na_uses(IrIns *x, int *u) {
    int n = 0, t[4], nt;
    ir_uses(x, t, &nt);
    for (int k = 0; k < nt; k++) u[n++] = t[k];
    for (int k = 0; k < x->nargs; k++) u[n++] = x->args[k];
    return n;
}
static const long *na_wp;
static int na_cmpw(const void *a, const void *b) { int x = *(const int *)a, y = *(const int *)b; return na_wp[x] != na_wp[y] ? (na_wp[x] < na_wp[y] ? 1 : -1) : x - y; }

static int na_alloc(void) {
    int nv = ir_nv ? ir_nv : 1, n = ir_n, nw = (nv + 63) / 64;
    na_loc = malloc(sizeof(int) * (size_t)nv); na_slot = malloc(sizeof(int) * (size_t)nv); na_kon = calloc((size_t)nv, sizeof(int));
    na_val = calloc((size_t)nv, sizeof(i64));
    int *nd = calloc((size_t)nv, sizeof(int)), *hint = malloc(sizeof(int) * (size_t)nv), *hreg = malloc(sizeof(int) * (size_t)nv), *order = malloc(sizeof(int) * (size_t)nv);
    long *wt = calloc((size_t)nv, sizeof(long));
    u8 *need = calloc((size_t)nv, 1), *cross = calloc((size_t)nv, 1), *seen = calloc((size_t)nv, 1);
    /* blocks */
    int *bs = malloc(sizeof(int) * (size_t)(n + 2)), *blk = malloc(sizeof(int) * (size_t)(n + 1)), nb = 0, maxlab = 0, *depth = calloc((size_t)n + 2, sizeof(int));
    u64 *adj = calloc((size_t)nv * (size_t)nw, 8), *live = calloc((size_t)nw, 8);
    if (!na_loc || !na_slot || !na_kon || !na_val || !nd || !hint || !hreg || !order || !wt || !need || !cross || !seen || !bs || !blk || !depth || !adj || !live) ir_bail();
    for (int i = 0; i < n; i++) if (ir_a[i].op == IR_LABEL && ir_a[i].lab >= maxlab) maxlab = ir_a[i].lab + 1;
    int *lat = malloc(sizeof(int) * (size_t)(maxlab + 1));
    if (!lat) ir_bail();
    for (int l = 0; l < maxlab; l++) lat[l] = -1;
    for (int i = 0; i < n; i++) if (ir_a[i].op == IR_LABEL) lat[ir_a[i].lab] = i;
#define NA_TARGET(x) ((x)->lab >= 0 && (x)->lab < maxlab ? lat[(x)->lab] : -1)
    for (int i = 0; i < n; i++) {
        int o = i ? ir_a[i - 1].op : -1;
        if (!i || ir_a[i].op == IR_LABEL || o == IR_CJMP || o == IR_RET || (o == IR_JMP && ir_a[i - 1].lab >= 0)) bs[nb++] = i;
        blk[i] = nb - 1;
    }
    bs[nb] = n;
    for (int i = 0; i < n; i++) if (ir_a[i].op == IR_JMP || ir_a[i].op == IR_CJMP) {
        int t = NA_TARGET(&ir_a[i]);
        if (t >= 0 && t <= i) { depth[t]++; depth[i + 1]--; }
    }
    for (int i = 1; i < n; i++) depth[i] += depth[i - 1];
    /* definitions, constants, weights */
    for (int v = 0; v < nv; v++) { hint[v] = -1; hreg[v] = -1; na_loc[v] = -1; na_slot[v] = -1; }
    for (int i = 0; i < ir_np; i++) { nd[ir_pvv[i]]++; hreg[ir_pvv[i]] = ir_pvidx[i]; }
    for (int i = 0; i < n; i++) {
        IrIns *x = &ir_a[i];
        if (x->d >= 0) { nd[x->d]++; if (x->op == IR_CONST) { na_kon[x->d] = 1; na_val[x->d] = x->imm; } }
        if (x->op == IR_CALL && x->c >= 0) nd[x->c]++;
    }
    for (int v = 0; v < nv; v++) if (nd[v] != 1) na_kon[v] = 0;
    int u[80];
    for (int i = 0; i < n; i++) {
        IrIns *x = &ir_a[i];
        if (x->nargs > 64) ir_bail();
        long w = 1;
        for (int d = 0; d < depth[i] && d < 5; d++) w *= 10;
        int m = na_uses(x, u);
        for (int k = 0; k < m; k++) {
            int v = u[k];
            seen[v] = 1; wt[v] += w;
            if (na_kon[v]) {
                int which = v == x->a && v != x->b ? 0 : 1;
                if (x->op == IR_SEL && (v == x->c || v == x->d)) need[v] = 1;
                else if ((x->op == IR_LOAD || x->op == IR_STORE) && (v == x->c || v == x->a)) need[v] = 1;
                else if (x->a == x->b && v == x->a) need[v] = 1;
                else if (!na_immok(x, which, v)) need[v] = 1;
            }
        }
        if (x->d >= 0) { seen[x->d] = 1; wt[x->d] += w; }
        if (x->op == IR_MOV && x->d >= 0 && x->a >= 0) { hint[x->d] = x->a; hint[x->a] = x->d; }
        if (x->op == IR_CALL) {
            for (int k = 0; k < x->nargs; k++) if ((x->args[x->nargs + k] & 15) == 0 && hreg[x->args[k]] < 0) hreg[x->args[k]] = (x->args[x->nargs + k] >> 4) & 255;
            if (x->d >= 0 && hreg[x->d] < 0) hreg[x->d] = 0;
        }
    }
    /* liveness */
    u64 *in = calloc((size_t)nb * (size_t)nw + 1, 8), *out = calloc((size_t)nb * (size_t)nw + 1, 8);
    if (!in || !out) ir_bail();
    for (int changed = 1, round = 0; changed; round++) {
        if (round > 200) ir_bail();
        changed = 0;
        for (int b = nb - 1; b >= 0; b--) {
            int last = bs[b + 1] - 1;
            IrIns *z = &ir_a[last];
            memset(live, 0, (size_t)nw * 8);
            int jumps = z->op == IR_JMP && z->lab >= 0;
            if ((z->op == IR_JMP || z->op == IR_CJMP) && z->lab >= 0) {
                int t = NA_TARGET(z);
                if (t < 0) ir_bail();
                for (int k = 0; k < nw; k++) live[k] |= in[(size_t)blk[t] * nw + k];
            }
            if (z->op != IR_RET && !jumps && b + 1 < nb) for (int k = 0; k < nw; k++) live[k] |= in[(size_t)(b + 1) * nw + k];
            memcpy(out + (size_t)b * nw, live, (size_t)nw * 8);
            for (int i = last; i >= bs[b]; i--) {
                IrIns *x = &ir_a[i];
                if (x->d >= 0) BS_CLR(live, x->d);
                if (x->op == IR_CALL && x->c >= 0) BS_CLR(live, x->c);
                int m = na_uses(x, u);
                for (int k = 0; k < m; k++) BS_SET(live, u[k]);
            }
            if (memcmp(in + (size_t)b * nw, live, (size_t)nw * 8)) { memcpy(in + (size_t)b * nw, live, (size_t)nw * 8); changed = 1; }
        }
    }
    /* interference */
#define NA_EDGE(p, q) do { if ((p) != (q)) { BS_SET(adj + (size_t)(p) * nw, q); BS_SET(adj + (size_t)(q) * nw, p); } } while (0)
    for (int b = 0; b < nb; b++) {
        memcpy(live, out + (size_t)b * nw, (size_t)nw * 8);
        for (int i = bs[b + 1] - 1; i >= bs[b]; i--) {
            IrIns *x = &ir_a[i];
            int d1 = x->d, d2 = x->op == IR_CALL ? x->c : -1;
            if (x->op == IR_CALL) for (int k = 0; k < nw; k++) for (u64 m = live[k]; m; m &= m - 1) { int v = k * 64 + ir_ctz(m); if (v != d1 && v != d2) cross[v] = 1; }
            for (int t = 0; t < 2; t++) {
                int d = t ? d2 : d1;
                if (d < 0) continue;
                for (int k = 0; k < nw; k++) for (u64 m = live[k]; m; m &= m - 1) { int v = k * 64 + ir_ctz(m); if (!(x->op == IR_MOV && v == x->a)) NA_EDGE(d, v); }
            }
            if (d1 >= 0 && d2 >= 0) NA_EDGE(d1, d2);
            if (d1 >= 0) BS_CLR(live, d1);
            if (d2 >= 0) BS_CLR(live, d2);
            int m = na_uses(x, u);
            for (int k = 0; k < m; k++) BS_SET(live, u[k]);
        }
    }
    for (int i = 0; i < ir_np; i++) {          /* the parameters arrive all at once */
        for (int j = 0; j < ir_np; j++) NA_EDGE(ir_pvv[i], ir_pvv[j]);
        if (nb) for (int k = 0; k < nw; k++) for (u64 m = in[k]; m; m &= m - 1) { int v = k * 64 + ir_ctz(m); NA_EDGE(ir_pvv[i], v); }
        seen[ir_pvv[i]] = 1;
    }
    /* colouring, heaviest first */
    static const int caller[] = {9, 10, 11, 12, 13, 14, 15, 7, 6, 5, 4, 3, 2, 1, 0};
    int no = 0, nspill = 0;
    for (int v = 0; v < nv; v++) if (seen[v] && !(na_kon[v] && !need[v])) order[no++] = v;
    na_wp = wt;
    qsort(order, (size_t)no, sizeof(int), na_cmpw);
    na_saved = 0;
    for (int q = 0; q < no; q++) {
        int v = order[q];
        unsigned busy = 0;
        for (int k = 0; k < nw; k++) for (u64 m = adj[(size_t)v * nw + k]; m; m &= m - 1) { int o = k * 64 + ir_ctz(m); if (na_loc[o] >= 0) busy |= 1u << na_loc[o]; }
        int pick = -1, h = hint[v];
#define NA_FREE(r) (!(busy >> (r) & 1) && (!cross[v] || (r) >= 19))
        if (h >= 0 && na_loc[h] >= 0 && NA_FREE(na_loc[h])) pick = na_loc[h];
        if (pick < 0 && hreg[v] >= 0 && NA_FREE(hreg[v])) pick = hreg[v];
        for (int k = 0; k < 15 && pick < 0 && !cross[v]; k++) if (NA_FREE(caller[k])) pick = caller[k];
        for (int r = 19; r <= 28 && pick < 0; r++) if (NA_FREE(r)) pick = r;
        if (pick >= 0) { na_loc[v] = pick; if (pick >= 19) na_saved |= 1u << pick; }
        else if (!na_kon[v]) na_slot[v] = nspill++;
    }
    /* frame: [spills] [slots] [saved registers] */
    i64 f = 8 * (i64)nspill;
    for (int q = 0; q < ir_nslots; q++) { if (ir_slots[q].al > 1) f = (f + ir_slots[q].al - 1) / ir_slots[q].al * ir_slots[q].al; ir_slots[q].off = (int)f; f += ir_slots[q].size; }
    f = (f + 7) & ~(i64)7;
    na_saveoff = (int)f;
    for (int r = 19; r <= 28; r++) if (na_saved >> r & 1) f += 8;
    f = (f + 15) & ~(i64)15;
    na_frame = (int)f;
    free(nd); free(hint); free(hreg); free(order); free(wt); free(need); free(cross); free(seen); free(bs); free(blk); free(depth); free(adj); free(live); free(in); free(out); free(lat);
    return f <= 30000;
}

/* ---- emission ---- */
static uint32_t na_sf(int w) { return w == 64 ? 0x80000000u : 0; }
static void na_spill(int store, int reg, int v) { aw((store ? 0xF9000000u : 0xF9400000u) | (uint32_t)na_slot[v] << 10 | 31u << 5 | (uint32_t)reg); }
/* the register that holds v; `sc` receives it when it is not in one */
static int na_src(int v, int sc) {
    if (na_loc[v] >= 0) return na_loc[v];
    if (na_kon[v]) { a_imm(sc, na_val[v]); return sc; }
    if (na_slot[v] >= 0) na_spill(0, sc, v);
    return sc;
}
static void na_to(int r, int v) {
    if (na_loc[v] >= 0) { if (na_loc[v] != r) a_mov(1, r, na_loc[v]); }
    else if (na_kon[v]) a_imm(r, na_val[v]);
    else if (na_slot[v] >= 0) na_spill(0, r, v);
}
static int na_dst(int v) { return na_loc[v] >= 0 ? na_loc[v] : NX16; }
static void na_fin(int v, int r) { if (na_loc[v] < 0 && na_slot[v] >= 0) na_spill(1, r, v); }
static int na_konimm(int v) { return na_kon[v] && na_loc[v] < 0; }
/* moves into registers that happen at the same time: dst[i] <- virtual register src[i] */
static void na_pmove(int n, const int *dst, const int *src) {
    int sr[16], done[16] = {0};
    for (int i = 0; i < n; i++) sr[i] = na_loc[src[i]];
    for (int left = n; left > 0;) {
        int moved = 0;
        for (int i = 0; i < n; i++) {
            if (done[i]) continue;
            if (sr[i] < 0) continue;                                   /* memory and constants go last */
            int blocked = 0;
            for (int j = 0; j < n; j++) if (j != i && !done[j] && sr[j] == dst[i]) blocked = 1;
            if (blocked) continue;
            if (sr[i] != dst[i]) a_mov(1, dst[i], sr[i]);
            done[i] = 1; left--; moved = 1;
        }
        if (moved) continue;
        int i = 0;
        while (i < n && (done[i] || sr[i] < 0)) i++;
        if (i == n) break;
        a_mov(1, NX17, dst[i]);                                           /* a cycle: free dst[i] by keeping its value in x17 */
        for (int j = 0; j < n; j++) if (!done[j] && sr[j] == dst[i]) sr[j] = NX17;
    }
    for (int i = 0; i < n; i++) if (!done[i]) na_to(dst[i], src[i]);
}
/* flags for x86 condition cc, from a compare (sg = 0) or a test (sg = 2); 14 = always, -2 = never */
static int na_cond(int cc, int sg) {
    static const int ic[16] = {6, 7, 3, 2, 0, 1, 9, 8, 4, 5, -1, -1, 11, 10, 13, 12};
    if (sg == 2) { if (cc == CC_B) return -2; if (cc == CC_AE) return 14; if (cc == CC_BE) return 0; if (cc == CC_A) return 1; }
    if (ic[cc] < 0) ir_bail();
    return ic[cc];
}
static void na_cmp(IrIns *i) {
    int w = i->w, a = i->a, b = i->b;
    if (i->sg == 2 && na_konimm(a)) { int t = a; a = b; b = t; }
    int ra = na_src(a, NX16);
    if (na_konimm(b)) {
        i64 k = na_wval(b, w);
        if (i->sg == 2) {
            int m = na_mask((u64)k, w);
            if (m >= 0) { aw(0x7200001Fu | na_sf(w) | (uint32_t)m << 10 | (uint32_t)ra << 5); return; }
        } else if (na_addimm(k) || na_addimm(-k)) {
            uint32_t op = 0x7100001Fu;                                  /* cmp; cmn for a negative constant */
            if (!na_addimm(k)) { op = 0x3100001Fu; k = -k; }
            if (k >= 4096) { op |= 1u << 22; k >>= 12; }
            aw(op | na_sf(w) | (uint32_t)k << 10 | (uint32_t)ra << 5);
            return;
        }
    }
    int rb = na_src(b, NX17);
    a_rrr((i->sg == 2 ? 0x6A000000u : 0x6B000000u) | na_sf(w), NXZR, ra, rb);
}
static void na_branch(int cond, int lab) { ABr r = {aout.n, lab, cond}; VPUSH(abr, r); aw(cond == -1 ? 0x14000000u : 0x54000000u); }

/* ldr / str of `size` bytes at [base + off]; base 31 = sp */
static void na_mem(uint32_t op, int size, int rt, int base, i64 off) {
    if (off >= 0 && off % size == 0 && off / size < 4096) aw(op | (uint32_t)(off / size) << 10 | (uint32_t)base << 5 | (uint32_t)rt);
    else if (off >= -256 && off < 256) aw((op & ~0x01000000u) | (uint32_t)(off & 511) << 12 | (uint32_t)base << 5 | (uint32_t)rt);
    else {
        a_imm(NX8, off);
        if (base == 31) { a_adj(0, NX16, 31, 0); base = NX16; }
        aw((op & ~0x01000000u) | 0x00206800u | (uint32_t)NX8 << 16 | (uint32_t)base << 5 | (uint32_t)rt);
    }
}
static void na_access(IrIns *i, uint32_t op, int size, int rt_is_value) {
    i64 off = i->imm;
    int base;
    if (i->sym) { a_symaddr(16, i->sym); base = NX16; }
    else if (i->lab) { off += ir_slots[i->lab - 1].off; base = 31; }
    else base = na_src(i->a, NX16);
    if (i->c >= 0) {
        int sc = i->cc, lg = size == 8 ? 3 : size == 4 ? 2 : size == 2 ? 1 : 0, idx = na_src(i->c, NX17);
        if (base == 31) { a_adj(0, NX16, 31, 0); base = NX16; }
        if (!off && (sc == 0 || sc == lg)) {                        /* [base, index, lsl #n] */
            int rt = rt_is_value ? na_src(i->b, NX8) : na_dst(i->d);
            aw((op & ~0x01000000u) | 0x00206800u | (uint32_t)(sc && lg) << 12 | (uint32_t)idx << 16 | (uint32_t)base << 5 | (uint32_t)rt);
            if (!rt_is_value) na_fin(i->d, rt);
            return;
        }
        a_rrr(0x8B000000u | (uint32_t)sc << 10, NX16, base, idx);
        base = NX16;
    }
    int rt = rt_is_value ? (na_konimm(i->b) && !na_val[i->b] ? NXZR : na_src(i->b, NX17)) : na_dst(i->d);
    na_mem(op, size, rt, base, off);
    if (!rt_is_value) na_fin(i->d, rt);
}
static void na_epilogue(int frame) {
    if (!frame) { aw(0xD65F03C0u); return; }
    int off = na_saveoff;
    for (int r = 19; r <= 28; r++) if (na_saved >> r & 1) { na_mem(0xF9400000u, 8, r, 31, off); off += 8; }
    aw(0x910003BFu);                                                   /* mov sp, x29 */
    aw(0xA8C17BFDu);                                                   /* ldp x29, x30, [sp], #16 */
    aw(0xD65F03C0u);
}
static void na_bin(IrIns *i) {
    int k = i->k, w = i->w, a = i->a, b = i->b, d = na_dst(i->d);
    uint32_t sf = na_sf(w);
    if ((k == B_ADD || k == B_MUL || k == B_AND || k == B_OR || k == B_XOR) && na_konimm(a) && !na_konimm(b)) { int t = a; a = b; b = t; }
    int ra = na_src(a, NX16);
    if (na_konimm(b)) {
        i64 v = na_wval(b, w);
        int sh = na_pow2(v);
        if ((k == B_ADD || k == B_SUB) && (na_addimm(v) || na_addimm(-v))) {
            int sub = k == B_SUB;
            if (!na_addimm(v)) { sub = !sub; v = -v; }
            uint32_t op = (sub ? 0x51000000u : 0x11000000u) | sf;
            if (v >= 4096) { op |= 1u << 22; v >>= 12; }
            aw(op | (uint32_t)v << 10 | (uint32_t)ra << 5 | (uint32_t)d); na_fin(i->d, d); return;
        }
        if (k == B_AND || k == B_OR || k == B_XOR) {
            int m = na_mask((u64)v, w);
            if (m >= 0) { aw((k == B_AND ? 0x12000000u : k == B_OR ? 0x32000000u : 0x52000000u) | sf | (uint32_t)m << 10 | (uint32_t)ra << 5 | (uint32_t)d); na_fin(i->d, d); return; }
        }
        uint32_t ubfm = w == 64 ? 0xD3400000u : 0x53000000u, sbfm = w == 64 ? 0x93400000u : 0x13000000u;
        int s = (int)(v & (w - 1));
        if (k == B_SHL || (k == B_MUL && sh >= 0)) { if (k == B_MUL) s = sh & (w - 1); a_bfm(ubfm, d, ra, (w - s) & (w - 1), w - 1 - s); na_fin(i->d, d); return; }
        if (k == B_SHR || (k == B_UDIV && sh >= 0)) { if (k == B_UDIV) s = sh; a_bfm(ubfm, d, ra, s, w - 1); na_fin(i->d, d); return; }
        if (k == B_SAR) { a_bfm(sbfm, d, ra, s, w - 1); na_fin(i->d, d); return; }
        if (k == B_ROL) { s = (w - s) & (w - 1); aw((w == 64 ? 0x93C00000u : 0x13800000u) | (uint32_t)ra << 16 | (uint32_t)s << 10 | (uint32_t)ra << 5 | (uint32_t)d); na_fin(i->d, d); return; }
        if (k == B_DIV && sh >= 1) {
            a_bfm(sbfm, NX17, ra, w - 1, w - 1);
            aw(0x0B400000u | sf | (uint32_t)NX17 << 16 | (uint32_t)(w - sh) << 10 | (uint32_t)ra << 5 | NX17);      /* add x17, a, x17, lsr #(w - sh) */
            a_bfm(sbfm, d, NX17, sh, w - 1); na_fin(i->d, d); return;
        }
        if (k == B_UMOD && sh >= 1) { int m = na_mask((u64)v - 1, w); if (m >= 0) { aw(0x12000000u | sf | (uint32_t)m << 10 | (uint32_t)ra << 5 | (uint32_t)d); na_fin(i->d, d); return; } }
    }
    int rb = na_src(b, NX17);
    switch (k) {
    case B_ADD: a_rrr(0x0B000000u | sf, d, ra, rb); break;
    case B_SUB: a_rrr(0x4B000000u | sf, d, ra, rb); break;
    case B_AND: a_rrr(0x0A000000u | sf, d, ra, rb); break;
    case B_OR: a_rrr(0x2A000000u | sf, d, ra, rb); break;
    case B_XOR: a_rrr(0x4A000000u | sf, d, ra, rb); break;
    case B_MUL: a_rrr(0x1B007C00u | sf, d, ra, rb); break;
    case B_SHL: a_rrr(0x1AC02000u | sf, d, ra, rb); break;
    case B_SHR: a_rrr(0x1AC02400u | sf, d, ra, rb); break;
    case B_SAR: a_rrr(0x1AC02800u | sf, d, ra, rb); break;
    case B_ROL: a_rrr(0x4B000000u, NX8, NXZR, rb); a_rrr(0x1AC02C00u | sf, d, ra, NX8); break;       /* rotate right by -n */
    case B_UDIV: a_rrr(0x1AC00800u | sf, d, ra, rb); break;
    case B_DIV: a_rrr(0x1AC00C00u | sf, d, ra, rb); break;
    case B_UMOD: case B_MOD:
        a_rrr((k == B_MOD ? 0x1AC00C00u : 0x1AC00800u) | sf, NX8, ra, rb);
        aw(0x1B008000u | sf | (uint32_t)rb << 16 | (uint32_t)ra << 10 | (uint32_t)NX8 << 5 | (uint32_t)d);                    /* msub */
        break;
    case B_MULH: a_rrr(0x9BC07C00u, d, ra, rb); break;
    case B_SMULH: a_rrr(0x9B407C00u, d, ra, rb); break;
    default: ir_bail();
    }
    na_fin(i->d, d);
}

static void na_function(void) {
    int n = ir_n, frame = na_frame > 0 || na_saved != 0;
    for (int i = 0; i < n && !frame; i++) if (ir_a[i].op == IR_CALL) frame = 1;
    aout.n = 0; abr.n = 0; afix.n = 0;
    int maxlab = 0;
    for (int i = 0; i < n; i++) if (ir_a[i].op == IR_LABEL && ir_a[i].lab >= maxlab) maxlab = ir_a[i].lab + 1;
    int *at = malloc(sizeof(int) * (size_t)(maxlab + 1));
    if (!at) abort();
    for (int l = 0; l < maxlab; l++) at[l] = -1;
    if (frame) {
        aw(0xA9BF7BFDu);                                               /* stp x29, x30, [sp, #-16]! */
        aw(0x910003FDu);                                               /* mov x29, sp */
        if (na_frame >> 12) aw(0xD14003FFu | (uint32_t)(na_frame >> 12) << 10);
        if (na_frame & 4095) aw(0xD10003FFu | (uint32_t)(na_frame & 4095) << 10);
        int off = na_saveoff;
        for (int r = 19; r <= 28; r++) if (na_saved >> r & 1) { na_mem(0xF9000000u, 8, r, 31, off); off += 8; }
    }
    {   /* the parameters: those that live in memory first, then the moves between registers */
        int dr[16], sr[16], m = 0;
        for (int i = 0; i < ir_np; i++) { int v = ir_pvv[i]; if (na_loc[v] < 0 && na_slot[v] >= 0) na_spill(1, ir_pvidx[i], v); else if (na_loc[v] >= 0 && na_loc[v] != ir_pvidx[i]) { dr[m] = na_loc[v]; sr[m++] = ir_pvidx[i]; } }
        for (int left = m; left > 0;) {
            int moved = 0;
            for (int i = 0; i < m; i++) {
                if (dr[i] < 0) continue;
                int blocked = 0;
                for (int j = 0; j < m; j++) if (j != i && dr[j] >= 0 && sr[j] == dr[i]) blocked = 1;
                if (blocked) continue;
                a_mov(1, dr[i], sr[i]); dr[i] = -1; left--; moved = 1;
            }
            if (!moved) {
                int i = 0;
                while (dr[i] < 0) i++;
                a_mov(1, NX17, dr[i]);
                for (int j = 0; j < m; j++) if (dr[j] >= 0 && sr[j] == dr[i]) sr[j] = NX17;
            }
        }
    }
    for (int q = 0; q < n; q++) {
        IrIns *i = &ir_a[q];
        if (i->d >= 0 && na_loc[i->d] < 0 && na_slot[i->d] < 0 && i->op != IR_CALL) continue;        /* a constant that is encoded where it is used, or a value nobody reads */
        switch (i->op) {
        case IR_CONST: { int d = na_dst(i->d); a_imm(d, i->imm); na_fin(i->d, d); break; }
        case IR_MOV: { int d = na_dst(i->d); na_to(d, i->a); na_fin(i->d, d); break; }
        case IR_BIN: na_bin(i); break;
        case IR_UN: {
            int d = na_dst(i->d), a = na_src(i->a, NX16), w = i->w;
            if (i->k == UN_BSWAP) a_rrr(w == 16 ? 0x5AC00400u : w == 64 ? 0xDAC00C00u : 0x5AC00800u, d, a, 0);
            else if (i->k == UN_BSF) { a_rrr(0x5AC00000u | na_sf(w), NX17, a, 0); a_rrr(0x5AC01000u | na_sf(w), d, NX17, 0); }
            else { a_rrr(0x5AC01000u | na_sf(w), NX17, a, 0); aw(0x52000000u | (uint32_t)(w == 64 ? 0x1005 : 0x004) << 10 | (uint32_t)NX17 << 5 | (uint32_t)d | na_sf(w)); }      /* eor with 63 / 31 */
            na_fin(i->d, d);
            break;
        }
        case IR_EXT: {
            int d = na_dst(i->d), a = na_src(i->a, NX16);
            if (i->sg) a_bfm(0x93400000u, d, a, 0, i->w - 1);
            else if (i->w == 32) a_mov(0, d, a);
            else a_bfm(0x53000000u, d, a, 0, i->w - 1);
            na_fin(i->d, d);
            break;
        }
        case IR_SETCC: {
            int c = na_cond(i->cc, i->sg);
            int d = na_dst(i->d);
            if (c == -2 || c == 14) a_imm(d, c == 14);
            else { na_cmp(i); aw(0x9A9F07E0u | (uint32_t)(c ^ 1) << 12 | (uint32_t)d); }
            na_fin(i->d, d);
            break;
        }
        case IR_CJMP: {
            int c = na_cond(i->cc, i->sg);
            if (c == -2) break;
            if (c == 14) { na_branch(-1, i->lab); break; }
            if (i->sg != 2 && (c == 0 || c == 1) && na_konimm(i->b) && !na_wval(i->b, i->w)) {        /* cbz / cbnz */
                int ra = na_src(i->a, NX16);
                ABr r = {aout.n, i->lab, ra}; VPUSH(abr, r);
                aw((c == 0 ? 0x34000000u : 0x35000000u) | na_sf(i->w));
                break;
            }
            na_cmp(i);
            na_branch(c, i->lab);
            break;
        }
        case IR_SEL: {
            int c = na_cond(i->cc, i->sg);
            if (c == -2) break;
            if (c != 14) na_cmp(i);
            int src = na_src(i->c, NX17), d = na_dst(i->d);
            if (na_loc[i->d] < 0) na_to(d, i->d);
            if (c == 14) a_mov(1, d, src);
            else a_rrr(0x9A800000u | (uint32_t)c << 12, d, src, d);
            na_fin(i->d, d);
            break;
        }
        case IR_JMP: if (i->lab >= 0) na_branch(-1, i->lab); break;
        case IR_LABEL: at[i->lab] = aout.n; break;
        case IR_LOAD: {
            static const uint32_t op[] = {0xF9400000u, 0xB9400000u, 0xB9800000u, 0x39400000u, 0x39800000u, 0x79400000u, 0x79800000u};
            static const int sz[] = {8, 4, 4, 1, 1, 2, 2};
            na_access(i, op[i->k], sz[i->k], 0);
            break;
        }
        case IR_STORE: na_access(i, stop_(8 * i->w), i->w, 1); break;
        case IR_ADDRSLOT: {
            int d = na_dst(i->d), off = ir_slots[i->imm].off;
            if (off >> 12) { a_imm(NX8, off); aw(0x8B2063E0u | (uint32_t)NX8 << 16 | (uint32_t)d); }       /* add d, sp, x8 */
            else a_adj(0, d, 31, off);
            na_fin(i->d, d);
            break;
        }
        case IR_ADDRSYM: { a_symaddr(16, i->sym); int d = na_dst(i->d); if (d != NX16) a_mov(1, d, NX16); na_fin(i->d, d); break; }
        case IR_COPY: {
            i64 sz = i->imm, o = 0;
            na_to(NX17, i->a);
            if (i->k != 1) na_to(NX16, i->b);
            while (o < sz) {
                int s = sz - o >= 8 ? 8 : sz - o >= 4 ? 4 : sz - o >= 2 ? 2 : 1, r = i->k == 1 ? NXZR : NX8;
                if (i->k != 1) na_mem(ldop(8 * s), s, NX8, NX16, o);
                na_mem(stop_(8 * s), s, r, NX17, o);
                o += s;
            }
            break;
        }
        case IR_CALL: {
            int dr[16], sv[16], m = 0, target = -1;
            for (int k = 0; k < i->nargs; k++) {
                if ((i->args[i->nargs + k] & 15) == 5) target = i->args[k];
                else { dr[m] = (i->args[i->nargs + k] >> 4) & 255; sv[m++] = i->args[k]; }
            }
            if (target >= 0 && !i->sym) na_to(NX16, target);
            na_pmove(m, dr, sv);
            if (i->sym) { Fix f = {aout.n, i->sym, 10, 0}; VPUSH(afix, f); aw(0x94000000u); }
            else aw(0xD63F0000u | (uint32_t)NX16 << 5);
            {
                int v0 = i->d, v1 = i->c;
                int r0 = v0 >= 0 ? na_loc[v0] : -1, r1 = v1 >= 0 ? na_loc[v1] : -1;
                if (v0 >= 0 && r0 < 0 && na_slot[v0] >= 0) na_spill(1, 0, v0);
                if (v1 >= 0 && r1 < 0 && na_slot[v1] >= 0) na_spill(1, 1, v1);
                if (r0 == 1 && r1 >= 0) { a_mov(1, NX17, 1); if (r0 >= 0) a_mov(1, r0, 0); a_mov(1, r1, NX17); }
                else { if (r0 >= 0 && r0 != 0) a_mov(1, r0, 0); if (r1 >= 0 && r1 != 1) a_mov(1, r1, 1); }
            }
            break;
        }
        case IR_RET: {
            if (i->a >= 0) {
                int dr[2] = {0, 1}, sv[2] = {i->a, i->c};
                na_pmove(i->c >= 0 ? 2 : 1, dr, sv);
            }
            na_epilogue(frame);
            break;
        }
        default: ir_bail();
        }
    }
    { IrIns *z = n ? &ir_a[n - 1] : NULL; if (!z || !((z->op == IR_JMP && z->lab >= 0) || z->op == IR_RET)) na_epilogue(frame); }
    for (int q = 0; q < abr.n; q++) {
        ABr *r = &abr.a[q];
        if (r->target < 0 || r->target >= maxlab || at[r->target] < 0) ir_bail();
        int d = (at[r->target] - r->at) / 4;
        uint32_t old = 0;
        for (int k = 0; k < 4; k++) old |= (uint32_t)aout.p[r->at + k] << (8 * k);
        if ((old >> 26) == 5) old |= (uint32_t)d & 0x3ffffff;                        /* b */
        else {
            if (d < -(1 << 18) || d >= (1 << 18)) ir_bail();
            old |= ((uint32_t)d & 0x7ffff) << 5 | (uint32_t)r->cond;                /* b.cond: the condition; cbz: the register */
        }
        for (int k = 0; k < 4; k++) aout.p[r->at + k] = (u8)(old >> (8 * k));
    }
    free(at);
}
static void na_free(void) {
    free(na_loc); free(na_slot); free(na_kon); free(na_val);
    na_loc = na_slot = na_kon = NULL; na_val = NULL;
}
