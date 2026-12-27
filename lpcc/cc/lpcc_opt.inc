/* lpcc_opt.inc -- value numbering, dead code by liveness and scalar replacement of small aggregates (included by lpcc_ir.inc).
 * The IR is not in SSA form: a value number says what a virtual register holds at one point of an extended basic block (a label ends it), and a
 * register is used in place of another only while it still holds that value number. */


static int ox_ops(IrIns *i, int **p) {  /* every operand the instruction reads (the operands of ir_uses and the call arguments) */
    unsigned m = ox_mask(i);
    int n = (int)(m & 1) & (i->a >= 0);
    p[0] = &i->a;
    p[n] = &i->b; n += (int)(m >> 1 & 1) & (i->b >= 0);
    if (m & 4) { p[n] = &i->c; n += i->c >= 0; if (m & 8) p[n++] = &i->d; }
    if (m & 16) for (int k = 0; k < i->nargs; k++) p[n++] = &i->args[k];
    return n;
}
#define OX_MAXOPS 64

/* ---- dominators of the basic blocks ---- */
static int *bb_of, *bb_idom, bb_n, bb_capi;     /* the block of every instruction, the immediate dominator of every block (-1: unreachable) */
static int *bb_beg, *bb_ord, bb_nord, *bb_in, *bb_out, *bb_ph, *bb_pn, *bb_pb;      /* first instruction; reverse postorder; interval in the dominator tree; the predecessors: a list from bb_ph through bb_pn */
static void ir_doms(int keep) {
    int n = ir_n, nb = 0, nlab = labpos.n - ir_lab0;
    if (n + 2 > bb_capi) { bb_capi = n * 2 + 64; bb_of = realloc(bb_of, sizeof(int) * (size_t)bb_capi); bb_idom = realloc(bb_idom, sizeof(int) * (size_t)bb_capi); if (!bb_of || !bb_idom) ir_bail(); }
    int *lb = malloc(sizeof(int) * (size_t)(nlab + 1)), *w = malloc(sizeof(int) * (size_t)(n + 2) * 6);
    if (!lb || !w) ir_bail();
    int *end = w, *po = w + (n + 2), *ord = po + (n + 2), *stk = ord + (n + 2), *it = stk + (n + 2), *vis = it + (n + 2);
    for (int l = 0; l < nlab; l++) lb[l] = -1;
    for (int i = 0; i < n; i++) {
        int pr = i ? ir_a[i - 1].op : IR_JMP;
        if (!i || (ir_a[i].op == IR_LABEL && pr != IR_LABEL) || pr == IR_JMP || pr == IR_CJMP || pr == IR_JTAB || pr == IR_RET) nb++;
        bb_of[i] = nb - 1; end[nb - 1] = i;
        if (ir_a[i].op == IR_LABEL && ir_a[i].lab >= ir_lab0) lb[ir_a[i].lab - ir_lab0] = nb - 1;
    }
    bb_n = nb;
#define DM_SUCC(b, k, s) do { IrIns *z = &ir_a[end[b]]; s = -2; \
        if (k == 0) s = z->op != IR_JMP && z->op != IR_JTAB && z->op != IR_RET && b + 1 < nb ? b + 1 : -1; \
        else if (k == 1) s = (z->op == IR_JMP || z->op == IR_CJMP || z->op == IR_JTAB) && z->lab >= ir_lab0 ? lb[z->lab - ir_lab0] : -1; \
        else if (z->op == IR_JTAB && k - 2 < z->ntab) s = z->args[k - 2] >= ir_lab0 ? lb[z->args[k - 2] - ir_lab0] : -1; } while (0)
    int np = 0, sp = 0;
    for (int b = 0; b < nb; b++) { vis[b] = 0; bb_idom[b] = -1; po[b] = -1; }
    stk[sp] = 0; it[sp++] = 0; vis[0] = 1;
    while (sp) {
        int b = stk[sp - 1], k = it[sp - 1]++, s;
        DM_SUCC(b, k, s);
        if (s == -2) { po[b] = np; ord[np++] = b; sp--; continue; }
        if (s >= 0 && !vis[s]) { vis[s] = 1; stk[sp] = s; it[sp++] = 0; }
    }
    bb_idom[0] = 0;
    for (int again = 1; again;) {
        again = 0;
        for (int q = np - 1; q >= 0; q--) {
            int b = ord[q];
            for (int k = 0;; k++) {
                int s, x = b, y;
                DM_SUCC(b, k, s);
                if (s == -2) break;
                if (s <= 0) continue;
                y = bb_idom[s];
                if (y < 0) { bb_idom[s] = b; again = 1; continue; }
                while (x != y) { while (po[x] < po[y]) x = bb_idom[x]; while (po[y] < po[x]) y = bb_idom[y]; }
                if (x != bb_idom[s]) { bb_idom[s] = x; again = 1; }
            }
        }
    }
    if (keep) {
        i64 z = (i64)nb + 2;
        int ne = 0;
        free(bb_beg);
        for (int q = 0; q < np; q++) for (int k = 0;; k++) { int s; DM_SUCC(ord[q], k, s); if (s == -2) break; ne++; }
        bb_beg = malloc(sizeof(int) * (size_t)(z * 5 + ne * 2 + 2));
        if (!bb_beg) ir_bail();
        bb_ord = bb_beg + z; bb_in = bb_ord + z; bb_out = bb_in + z; bb_ph = bb_out + z; bb_pn = bb_ph + z; bb_pb = bb_pn + ne + 1;
        for (int b = 0; b < nb; b++) { bb_beg[b] = b ? end[b - 1] + 1 : 0; bb_ph[b] = -1; bb_in[b] = 0; bb_out[b] = 0; }
        bb_beg[nb] = n; bb_nord = np; ne = 0;
        for (int q = np - 1; q >= 0; q--) {
            int b = ord[q];
            bb_ord[np - 1 - q] = b;
            for (int k = 0;; k++) { int s; DM_SUCC(b, k, s); if (s == -2) break; if (s >= 0) { bb_pb[ne] = b; bb_pn[ne] = bb_ph[s]; bb_ph[s] = ne++; } }
        }
        for (int q = 0; q < np; q++) { int b = ord[q]; bb_out[b]++; if (b) bb_out[bb_idom[b]] += bb_out[b]; }          /* sizes of the subtrees, then places */
        for (int q = np - 1; q >= 0; q--) { int b = ord[q], s = bb_out[b]; if (b) { int d = bb_idom[b]; bb_in[b] = it[d]; it[d] += s; } else bb_in[b] = 0; it[b] = bb_in[b] + 1; }
        for (int q = 0; q < np; q++) { int b = ord[q]; bb_out[b] += bb_in[b]; }
    }
    free(lb); free(w);
}
static int bb_dom(int x, int y) { return bb_in[x] <= bb_in[y] && bb_in[y] < bb_out[x]; }       /* after ir_doms(1), reachable blocks */
static int ir_domd(int a, int b) {              /* instruction a is executed before every execution of b */
    int x = bb_of[a], y = bb_of[b];
    if (x == y) return a < b;
    if (bb_idom[y] < 0 || bb_idom[x] < 0) return 0;
    while (y != x && y != 0) y = bb_idom[y];
    return y == x;
}

/* ---- value numbering ---- */
typedef struct { u8 op, k, w, sg, cc, kc, zx, sx, nsw; int a, b, lab, h, h2, next, born, oslot; i64 imm, kv, ooff; Id *sym, *osym; } Vn;
typedef struct { int a, c, lab, sz, dv, fromst; u8 cc, kind, fl; i64 imm; Id *sym; } Vm;
static Vn *vt; static int vt_n, vt_cap;
static int *vt_of, *vt_st, vt_blk, vt_nv;       /* the value number a register holds, valid when vt_st is the current block */
static int *vt_defs, *vt_di;
static int vt_hash[1024], vt_hst[1024], vt_hblk;
static Vm vm_a[32]; static int vm_n, vm_x, vt_call, vt_ncall;      /* vt_call: which call was the last one */
static IrIns *vo_a; static int vo_n, vo_cap;
static u8 *vt_esc;

static void vo_swap(void) {             /* the instructions written to vo_a are the function now */
    IrIns *t = ir_a; int c = ir_cap;
    ir_a = vo_a; ir_cap = vo_cap; ir_n = vo_n;
    vo_a = t; vo_cap = c;
}
static IrIns *vo_put(const IrIns *x) {
    if (vo_n == vo_cap) { vo_cap = vo_cap ? vo_cap * 2 : 512; vo_a = realloc(vo_a, sizeof(IrIns) * (size_t)vo_cap); if (!vo_a) ir_bail(); }
    vo_a[vo_n] = *x;
    return &vo_a[vo_n++];
}
static int vn_new(void) {
    if (vt_n == vt_cap) { vt_cap = vt_cap ? vt_cap * 2 : 1024; vt = realloc(vt, sizeof(Vn) * (size_t)vt_cap); if (!vt) ir_bail(); }
    Vn *n = &vt[vt_n];
    memset(n, 0, sizeof *n);
    n->a = n->b = n->h = n->h2 = n->next = -1; n->zx = n->sx = 64; n->born = vt_call;
    return vt_n++;
}
static int vn_bits(u64 v) { int b = 0; if (v >> 32) { b = 32; v >>= 32; } if (v >> 16) { b += 16; v >>= 16; } if (v >> 8) { b += 8; v >>= 8; } while (v) { b++; v >>= 1; } return b; }
static void vn_setk(Vn *n, i64 v) { n->kc = 1; n->kv = v; n->zx = (u8)(v < 0 ? 64 : vn_bits((u64)v)); n->sx = (u8)(vn_bits((u64)(v < 0 ? ~v : v)) + 1); if (n->sx > 64) n->sx = 64; }
static int ir_domd(int a, int b);
static int vt_xm;                               /* LPCC_XM: switches for experiments */
static int vt_dom, vt_cur;                      /* dominators are there; the instruction being numbered */
static int vt_gl, vt_b, *vt_db, *vt_gn;           /* numbering over the dominator tree: the block, and for a register with one definition its block and number */
static void vn_grow(void) {             /* the tables follow new registers */
    if (ir_nv < vt_nv) return;
    int nc = ir_nv * 2 + 64;
    vt_db = realloc(vt_db, sizeof(int) * (size_t)nc); vt_gn = realloc(vt_gn, sizeof(int) * (size_t)nc);
    if (!vt_db || !vt_gn) ir_bail();
    for (int v = vt_nv; v < nc; v++) vt_db[v] = -1;
    vt_of = realloc(vt_of, sizeof(int) * (size_t)nc); vt_st = realloc(vt_st, sizeof(int) * (size_t)nc); vt_defs = realloc(vt_defs, sizeof(int) * (size_t)nc); vt_di = realloc(vt_di, sizeof(int) * (size_t)nc);
    if (!vt_of || !vt_st || !vt_defs || !vt_di) ir_bail();
    for (int v = vt_nv; v < nc; v++) { vt_st[v] = 0; vt_defs[v] = 0; vt_di[v] = -1; }
    vt_nv = nc;
}
static void vn_reset(void) {            /* clears what the last function used, not the whole tables */
    int hi = vt_hi > ir_nv ? vt_hi : ir_nv;
    if (hi > vt_nv) hi = vt_nv;
    for (int v = 0; v < hi; v++) { vt_defs[v] = 0; vt_di[v] = -1; vt_db[v] = -1; }
    vt_hi = ir_nv;
}
/* what is known about the result of an instruction, whatever its operands are */
static void vn_range(Vn *n, const IrIns *x) {
    switch (x->op) {
    case IR_CONST: vn_setk(n, x->imm); break;
    case IR_LOAD: switch (x->k) { case LD_BZ: n->zx = 8; n->sx = 9; break; case LD_WZ: n->zx = 16; n->sx = 17; break; case LD_BS: n->sx = 8; break; case LD_WS: n->sx = 16; break; case LD_SD: n->sx = 32; break; case LD_D: n->zx = 32; n->sx = 33; break; } break;
    case IR_EXT: if (x->sg) n->sx = x->w; else { n->zx = x->w; n->sx = (u8)(x->w + 1); } break;
    case IR_SETCC: n->zx = 1; n->sx = 2; break;
    case IR_UN: if (x->k != UN_BSWAP) { n->zx = 7; n->sx = 8; } else if (x->w <= 32) { n->zx = x->w; n->sx = (u8)(x->w + 1); } break;
    case IR_F2I: if (x->w == 32) { n->zx = 32; n->sx = 33; } break;
    case IR_BIN: if (x->w == 32 && x->sg != 2) { n->zx = 32; n->sx = 33; } break;
    }
}
/* an address inside a frame slot or a global, or a constant: facts that hold wherever a register with a single definition is defined */
static int vn_origin(int v, int *slot, Id **sym, i64 *off, int depth) {
    if (v < ir_np || v >= vt_nv || vt_defs[v] != 1 || vt_di[v] < 0 || depth > 6) return 0;
    const IrIns *x = &ir_a[vt_di[v]];
    if (x->d != v) return 0;
    if (x->op == IR_ADDRSLOT) { *slot = (int)x->imm + 1; *off = 0; return 1; }
    if (x->op == IR_ADDRSYM) { *sym = x->sym; *off = 0; return 1; }
    if (x->op == IR_MOV) return vn_origin(x->a, slot, sym, off, depth + 1);
    if (x->op == IR_BIN && x->k == B_ADD && x->w == 64 && x->sg != 2 && x->b >= ir_np && vt_defs[x->b] == 1 && vt_di[x->b] >= 0 && ir_a[vt_di[x->b]].op == IR_CONST) {
        i64 c = ir_a[vt_di[x->b]].imm;
        if (!vn_origin(x->a, slot, sym, off, depth + 1)) return 0;
        *off += c;
        return ir_fits(*off);
    }
    return 0;
}
static void vn_facts(int n, int v) {    /* the register is read before the block writes it */
    if (v < ir_np || vt_defs[v] != 1 || vt_di[v] < 0) return;
    const IrIns *x = &ir_a[vt_di[v]];
    if (x->d != v) return;
    if (x->op == IR_BIN || x->op == IR_ADDRSLOT || x->op == IR_ADDRSYM || x->op == IR_MOV) {
        int sl = 0; Id *sy = 0; i64 off = 0;
        if (!ir_fl[v] && vn_origin(v, &sl, &sy, &off, 0)) { vt[n].oslot = sl; vt[n].osym = sy; vt[n].ooff = off; return; }
        if (x->op != IR_BIN) return;
    }
    vn_range(&vt[n], x);
}
/* registers that always hold 0 .. 2^31 - 1, extended to 64 bits: assumed for every candidate, then taken back until every definition keeps it (signed overflow does not happen) */
static u8 *vt_nn; static int vt_nncap;
static int vn_nn(int v) { return v < vt_nncap && vt_nn[v]; }
static int vn_nnk(int v, i64 *k) { if (v < ir_np || vt_defs[v] != 1 || vt_di[v] < 0 || ir_a[vt_di[v]].op != IR_CONST) return 0; *k = ir_a[vt_di[v]].imm; return 1; }
static int vn_nndef(const IrIns *x) {
    i64 k;
    switch (x->op) {
    case IR_CONST: return x->imm >= 0 && x->imm <= 0x7fffffff;
    case IR_MOV: return vn_nn(x->a);
    case IR_LOAD: return x->k == LD_BZ || x->k == LD_WZ;
    case IR_SETCC: return 1;
    case IR_UN: return x->k != UN_BSWAP || x->w == 16;
    case IR_EXT: return x->w < 32 ? !x->sg : vn_nn(x->a);
    case IR_SEL: return vn_nn(x->c);
    case IR_BIN:
        if (x->sg) return 0;
        if (x->k == B_AND) return vn_nn(x->a) || vn_nn(x->b);
        if (x->k == B_OR || x->k == B_XOR) return vn_nn(x->a) && vn_nn(x->b);
        if (x->w == 32) {
            if (x->k == B_ADD || x->k == B_MUL) return x->ntab == 1 && vn_nn(x->a) && vn_nn(x->b);
            if (x->k == B_SAR) return vn_nn(x->a);
            if (x->k == B_SHR) return vn_nn(x->a) || (vn_nnk(x->b, &k) && k > 0 && k < 32);
            if (x->k == B_DIV || x->k == B_MOD || x->k == B_UDIV || x->k == B_UMOD) return vn_nn(x->a) && vn_nn(x->b);
        } else if (x->w == 64) {
            if (x->k == B_ADD && x->ntab == 1) return vn_nn(x->a) && vn_nn(x->b);          /* widened below */
            if (x->k == B_SAR || x->k == B_SHR) return vn_nn(x->a) || (x->k == B_SHR && vn_nnk(x->b, &k) && k > 32 && k < 64);
            if (x->k == B_UMOD || x->k == B_UDIV) return vn_nn(x->a) && vn_nn(x->b);
        }
        return 0;
    }
    return 0;
}
static void vn_nonneg(void) {
    if (ir_nv > vt_nncap) { vt_nncap = ir_nv * 2; vt_nn = realloc(vt_nn, (size_t)vt_nncap); if (!vt_nn) ir_bail(); }
    memset(vt_nn, 0, (size_t)ir_nv);
    for (int v = ir_np; v < ir_nv; v++) vt_nn[v] = vt_defs[v] > 0 && !ir_fl[v];
    for (int i = 0; i < ir_n; i++) if (ir_a[i].op == IR_CALL && ir_a[i].c >= 0) vt_nn[ir_a[i].c] = 0;
    for (int again = 1; again;) {
        again = 0;
        for (int i = 0; i < ir_n; i++) { const IrIns *x = &ir_a[i]; if (x->d >= 0 && vt_nn[x->d] && !vn_nndef(x)) { vt_nn[x->d] = 0; again = 1; } }
    }
}
/* Numbering over the dominator tree.  A block starts with what its immediate dominator ends with, except for the registers with several
   definitions that are written on some path between the two: those get a new number there (a phi). */
typedef struct { int b, n, next; } Vr;
static Vr *vr_a; static int vr_n, vr_cap, *vr_h, vr_hcap;      /* per register: its number at the end of a block */
static int *vt_mi, vt_micap, vt_mw;                             /* index among the registers with several definitions; words of a set of them */
static u32 *vk_def, *vk_kill; static u8 *vk_st, *vk_mem;        /* per block: written in it; written between the dominator and it (vk_st 0: nothing, 1: the set, 2: everything); memory: 1 store, 2 call */
static int *vk_mark, *vk_stk, vk_gen, vk_work;
static int *vt_tl, vt_tn, vt_tcap;                              /* registers with several definitions numbered in this block */
static void vr_put(int v, int b, int n) {
    if (vr_n == vr_cap) { vr_cap = vr_cap ? vr_cap * 2 : 1024; vr_a = realloc(vr_a, sizeof(Vr) * (size_t)vr_cap); if (!vr_a) ir_bail(); }
    vr_a[vr_n].b = b; vr_a[vr_n].n = n; vr_a[vr_n].next = vr_h[v]; vr_h[v] = vr_n++;
}
static void vt_touch(int v) {
    if (vt_tn == vt_tcap) { vt_tcap = vt_tcap ? vt_tcap * 2 : 256; vt_tl = realloc(vt_tl, sizeof(int) * (size_t)vt_tcap); if (!vt_tl) ir_bail(); }
    vt_tl[vt_tn++] = v;
}
static int vk_has(int b, int v) { int m = vt_mi[v]; return vk_st[b] == 2 || (vk_st[b] == 1 && vk_kill[(size_t)b * (size_t)vt_mw + (size_t)(m >> 5)] >> (m & 31) & 1); }
static int vn_fresh(int v);
static int vn_enter(int v) {            /* the number of a register at the start of the block vt_b */
    int n;
    if (vt_defs[v] == 1) {              /* one definition: the same number wherever that dominates */
        if (v < ir_np) { if (vt_db[v] < 0) { vt_db[v] = 0; vt_gn[v] = vn_fresh(v); } return vt_gn[v]; }
        if (vt_db[v] >= 0 && bb_dom(vt_db[v], vt_b)) return vt_gn[v];
        return vn_fresh(v);
    }
    if (v >= vr_hcap || vt_mi[v] < 0) return vn_fresh(v);
    vt_touch(v);
    int x = vt_b;
    if (!x || vk_has(x, v)) return vn_fresh(v);
    while (x) {
        x = bb_idom[x];
        for (int r = vr_h[v]; r >= 0; r = vr_a[r].next) if (vr_a[r].b == x) return vr_a[r].n;
        if (vk_has(x, v)) break;
    }
    n = vn_fresh(v);
    vr_put(v, x, n);
    return n;
}
static void vk_block(int b) {           /* what is written between the immediate dominator of b and b */
    int d = bb_idom[b], sp = 0;
    vk_st[b] = 0; vk_mem[b] = 0;
    if (!b) { if (bb_ph[b] >= 0) { vk_st[b] = 2; vk_mem[b] = 3; } return; }
    if (bb_pn[bb_ph[b]] < 0 && bb_pb[bb_ph[b]] == d) return;
    if (vk_work > 3000000) { vk_st[b] = 2; vk_mem[b] = 3; return; }
    vk_gen++;
    u32 *k = vk_kill + (size_t)b * (size_t)vt_mw;
    memset(k, 0, sizeof(u32) * (size_t)vt_mw);
    vk_mark[d] = vk_gen; vk_stk[sp++] = b;
    while (sp) {
        int y = vk_stk[--sp];
        for (int e = bb_ph[y]; e >= 0; e = bb_pn[e]) {
            int q = bb_pb[e];
            if (vk_mark[q] == vk_gen) continue;
            vk_mark[q] = vk_gen; vk_stk[sp++] = q;
            const u32 *f = vk_def + (size_t)q * (size_t)vt_mw;
            for (int w = 0; w < vt_mw; w++) k[w] |= f[w];
            vk_mem[b] |= vk_mem[bb_n + q];
            vk_work += vt_mw + 2;
        }
    }
    vk_st[b] = 1;
}
static void vk_init(void) {             /* after ir_doms(1) */
    int nm = 0;
    if (ir_nv > vt_micap) { vt_micap = ir_nv * 2; vt_mi = realloc(vt_mi, sizeof(int) * (size_t)vt_micap); vr_h = realloc(vr_h, sizeof(int) * (size_t)vt_micap); if (!vt_mi || !vr_h) ir_bail(); }
    for (int v = 0; v < ir_nv; v++) { vt_mi[v] = vt_defs[v] > 1 ? nm++ : -1; vr_h[v] = -1; }
    vr_hcap = ir_nv; vr_n = 0; vt_mw = (nm + 31) >> 5; vk_work = 0; vk_gen = 0;
    size_t z = (size_t)bb_n * (size_t)vt_mw + 1;
    free(vk_def); free(vk_st); free(vk_mark);
    vk_def = calloc(z * 2, sizeof(u32)); vk_st = calloc((size_t)bb_n * 3 + 1, 1); vk_mark = calloc((size_t)bb_n * 2 + 2, sizeof(int));
    if (!vk_def || !vk_st || !vk_mark) ir_bail();
    vk_kill = vk_def + z; vk_mem = vk_st + bb_n; vk_stk = vk_mark + bb_n + 1;
    for (int b = 0; b < bb_n; b++) for (int i = bb_beg[b]; i < bb_beg[b + 1]; i++) {
        const IrIns *x = &ir_a[i];
        u32 *f = vk_def + (size_t)b * (size_t)vt_mw;
        if (x->d >= 0 && vt_mi[x->d] >= 0) f[vt_mi[x->d] >> 5] |= 1u << (vt_mi[x->d] & 31);
        if (x->op == IR_CALL) { vk_mem[bb_n + b] |= 2; if (x->c >= 0 && vt_mi[x->c] >= 0) f[vt_mi[x->c] >> 5] |= 1u << (vt_mi[x->c] & 31); }
        if (x->op == IR_STORE || x->op == IR_FSTORE || x->op == IR_COPY || x->op == IR_RMW) vk_mem[bb_n + b] |= 1;
    }
}
static int vn_of1(int v);
static inline int vn_of(int v) { return v < vt_nv && vt_st[v] == vt_blk ? vt_of[v] : vn_of1(v); }
static int vn_of1(int v) {
    if (v >= vt_nv) vn_grow();
    if (vt_st[v] == vt_blk) return vt_of[v];
    if (vt_gl) { int n = vn_enter(v); vt_st[v] = vt_blk; vt_of[v] = n; return n; }
    if (vt_dom && v >= ir_np && vt_defs[v] == 1 && vt_di[v] >= 0 && !ir_fl[v]) {           /* a copy made in a block that dominates this one */
        const IrIns *x = &ir_a[vt_di[v]];
        if (x->op == IR_MOV && x->d == v && vt_defs[x->a] == 1 && (x->a < ir_np || (vt_di[x->a] >= 0 && ir_domd(vt_di[x->a], vt_di[v]))) && ir_domd(vt_di[v], vt_cur)) { int m = vn_of(x->a); vt_st[v] = vt_blk; vt_of[v] = m; return m; }
    }
    int n = vn_fresh(v);
    vt_st[v] = vt_blk; vt_of[v] = n;
    return n;
}
static int vn_fresh(int v) {
    int n = vn_new();
    vt[n].h = v;
    vn_facts(n, v);
    if (vn_nn(v) && vt[n].zx > 31) { vt[n].zx = 31; if (vt[n].sx > 32) vt[n].sx = 32; }
    return n;
}
static inline int vn_live(int h, int n) { return h >= 0 && (vt_gl ? vn_of(h) == n : vt_st[h] == vt_blk && vt_of[h] == n); }
static int vx_ok(int h, int i, int ld);
static int vn_holder(int n) {
    if (vn_live(vt[n].h, n) && (!vt_gl || vx_ok(vt[n].h, vt_cur, 0))) return vt[n].h;
    if (vn_live(vt[n].h2, n) && (!vt_gl || vx_ok(vt[n].h2, vt_cur, 0))) { vt[n].h = vt[n].h2; return vt[n].h; }
    return -1;
}
static void vn_set(int d, int n) {       /* the register d holds n from here */
    if (d >= vt_nv) vn_grow();
    vt_st[d] = vt_blk; vt_of[d] = n;
    if (vt_gl) { if (vt_defs[d] == 1) { vt_db[d] = vt_b; vt_gn[d] = n; } else if (d < vr_hcap && vt_mi[d] >= 0) vt_touch(d); }
}
static void vn_def(int d, int n) {
    vn_set(d, n);
    int h = vn_holder(n);
    if (h < 0) vt[n].h = d;
    else if (h != d) { if (vt_defs[d] > 1 && vt_defs[h] == 1 && !vt[n].kc) { vt[n].h2 = h; vt[n].h = d; } else if (!vn_live(vt[n].h2, n)) vt[n].h2 = d; }     /* prefer the variable to the temporary it was copied from */
}
static unsigned vn_h(int op, int k, int a, int b, i64 imm) { u64 x = (u64)op * 31 + (u64)k; x = x * 1000003 ^ (u64)a; x = x * 1000003 ^ (u64)b; x = x * 1000003 ^ (u64)imm; return (unsigned)(x ^ x >> 21) & 1023; }
static int vn_find(const IrIns *x, int a, int b, i64 imm, unsigned h) {
    if (vt_hst[h] != vt_hblk) { vt_hst[h] = vt_hblk; vt_hash[h] = -1; }
    for (int n = vt_hash[h]; n >= 0; n = vt[n].next) {
        Vn *t = &vt[n];
        if (t->op == x->op && t->k == x->k && t->w == x->w && t->sg == x->sg && t->cc == x->cc && t->a == a && t->b == b && t->imm == imm && t->sym == x->sym) return n;
    }
    return -1;
}
static int vn_add(const IrIns *x, int a, int b, i64 imm, unsigned h) {
    int n = vn_new();
    Vn *t = &vt[n];
    t->nsw = x->op == IR_BIN && x->ntab == 1;
    t->op = x->op; t->k = x->k; t->w = x->w; t->sg = x->sg; t->cc = x->cc; t->a = a; t->b = b; t->imm = imm; t->sym = x->sym;
    if (vt_hst[h] != vt_hblk) { vt_hst[h] = vt_hblk; vt_hash[h] = -1; }
    t->next = vt_hash[h]; vt_hash[h] = n;
    return n;
}
/* a register with one definition that holds the constant */
static int vn_kreg(i64 v) {
    IrIns c; memset(&c, 0, sizeof c); c.op = IR_CONST; c.a = c.b = c.c = -1; c.imm = v;
    unsigned h = vn_h(IR_CONST, 0, -1, -1, v);
    int n = vn_find(&c, -1, -1, v, h);
    if (n >= 0) { int r = vn_live(vt[n].h, n) ? vt[n].h : vn_live(vt[n].h2, n) ? vt[n].h2 : -1; if (r >= 0 && vt_defs[r] == 1) return r; }
    if (n < 0) { n = vn_add(&c, -1, -1, v, h); vn_setk(&vt[n], v); }
    int d = ir_vr();
    vn_grow();
    c.d = d; vt_defs[d] = 1;
    vo_put(&c);
    vn_set(d, n); vt[n].h = d;
    return d;
}
static int vn_isk(int v, i64 *k) { int n = vn_of(v); if (!vt[n].kc) return 0; *k = vt[n].kv; return 1; }
static int vn_usek(int v) { return vt_defs[v] == 1 && vt_di[v] >= 0 && ir_a[vt_di[v]].op == IR_CONST; }
/* the register to read instead of v */
static int vn_rd(int v) {
    int n = vn_of(v);
    if (ir_fl[v]) { int h = vn_holder(n); return h >= 0 && ir_fl[h] ? h : v; }
    if (vt[n].kc) return vn_usek(v) ? v : vn_kreg(vt[n].kv);
    int h = vn_holder(n);
    return h >= 0 && !ir_fl[h] ? h : v;
}
static int vn_low(int v, int bits) {    /* only the low bits matter: look through extensions (and masks) that leave them alone */
    for (int t = 0; t < 4; t++) {
        int n = vn_of(v);
        Vn *e = &vt[n];
        int from = -1;
        if (e->op == IR_EXT && e->w >= bits) from = e->a;
        else if (e->op == IR_BIN && e->k == B_AND && e->b >= 0 && vt[e->b].kc && (bits >= 64 ? vt[e->b].kv == -1 : ((u64)vt[e->b].kv & ((1ULL << bits) - 1)) == (1ULL << bits) - 1)) from = e->a;
        if (from < 0) break;
        int h = vn_holder(from);
        if (h < 0 || ir_fl[h]) break;
        v = h;
    }
    return v;
}
/* base, index, scale and displacement of a memory operand, as deep as registers still hold the parts */
static void vn_addr(IrIns *x, int *pa, int *pc) {
    for (int t = 0; t < 6; t++) {
        if (*pa >= 0) {
            int n = vn_of(*pa);
            Vn *e = &vt[n];
            if (e->oslot && !x->lab && !x->sym && ir_fits(x->imm + e->ooff)) { x->lab = e->oslot; x->imm += e->ooff; *pa = -1; continue; }
            if (e->osym && !x->lab && !x->sym && *pc < 0 && ir_fits(x->imm + e->ooff) && (e->osym->ltype == 2 || e->osym->ltype == 4)) { x->sym = e->osym; x->imm += e->ooff; *pa = -1; continue; }
            if (e->op == IR_BIN && e->k == B_ADD && e->w == 64) {
                int ha = vn_holder(e->a), hb = vn_holder(e->b);
                if (vt[e->b].kc && ha >= 0 && ir_fits(x->imm + vt[e->b].kv)) { x->imm += vt[e->b].kv; *pa = ha; continue; }
                if (*pc < 0 && !x->lab && !x->sym) {
                    int done = 0;
                    for (int s = 0; s < 2 && !done; s++) {
                        Vn *q = &vt[s ? e->a : e->b];
                        int ho = s ? hb : ha, hx;
                        if (ho < 0 || q->op != IR_BIN || q->k != B_SHL || q->w != 64 || !vt[q->b].kc || vt[q->b].kv < 0 || vt[q->b].kv > 3 || (hx = vn_holder(q->a)) < 0) continue;
                        x->cc = (u8)vt[q->b].kv; *pa = ho; *pc = hx; done = 1;
                    }
                    if (done) continue;
                    if (ha >= 0 && hb >= 0) { *pa = ha; *pc = hb; x->cc = 0; continue; }
                }
            }
        }
        if (vt_dom && *pa >= ir_np && !x->lab && !x->sym && vt_defs[*pa] == 1 && vt_di[*pa] >= 0) {      /* base = other + constant, computed in a block that dominates this one */
            const IrIns *d = &ir_a[vt_di[*pa]];
            if (d->op == IR_BIN && d->k == B_ADD && d->w == 64 && d->sg == 0 && d->d == *pa && vt_defs[d->a] == 1 && d->b >= ir_np && vt_defs[d->b] == 1 && vt_di[d->b] >= 0 && ir_a[vt_di[d->b]].op == IR_CONST &&
                ir_fits(x->imm + ir_a[vt_di[d->b]].imm) && ir_domd(vt_di[*pa], vt_cur) && (d->a < ir_np || (vt_di[d->a] >= 0 && ir_domd(vt_di[d->a], vt_di[*pa])))) { x->imm += ir_a[vt_di[d->b]].imm; *pa = d->a; continue; }
        }
        if (*pc >= 0) {
            int n = vn_of(*pc);
            Vn *e = &vt[n];
            if (e->kc && ir_fits(e->kv) && ir_fits(x->imm + (e->kv << x->cc))) { x->imm += e->kv << x->cc; *pc = -1; x->cc = 0; continue; }
            if (e->op == IR_BIN && e->w == 64 && vt[e->b].kc) {
                int ha = vn_holder(e->a);
                i64 k = vt[e->b].kv;
                if (e->k == B_ADD && ha >= 0 && ir_fits(k) && ir_fits(x->imm + (k << x->cc))) { x->imm += k << x->cc; *pc = ha; continue; }
                if (e->k == B_SHL && ha >= 0 && k >= 0 && k + x->cc <= 3) { x->cc = (u8)(x->cc + k); *pc = ha; continue; }
            }
        }
        break;
    }
    if (*pa >= 0) *pa = vn_rd(*pa);
    if (*pc >= 0) *pc = vn_rd(*pc);
}
static int vn_msize(const IrIns *x) {
    if (x->op == IR_LOAD) return x->k == LD_Q ? 8 : x->k == LD_D || x->k == LD_SD ? 4 : x->k == LD_WZ || x->k == LD_WS ? 2 : 1;
    if (x->op == IR_STORE) return x->w;
    if (x->op == IR_FLOAD) return x->k == 8 ? 16 : x->w == 32 ? 4 : 8;
    return x->k == 8 ? 16 : x->w ? x->w : 8;
}
static void vm_key(Vm *m, const IrIns *x) {
    memset(m, 0, sizeof *m);
    m->a = x->a >= 0 ? vn_of(x->a) : -1; m->c = x->c >= 0 ? vn_of(x->c) : -1; m->lab = x->lab; m->sym = x->sym; m->imm = x->imm; m->cc = x->c >= 0 ? x->cc : 0; m->sz = vn_msize(x);
}
static int vm_alias(const Vm *p, const Vm *q) {
    int ps = p->lab, qs = q->lab; Id *py = p->sym, *qy = q->sym; i64 po = p->imm, qo = q->imm;
    if (p->a >= 0) { ps = vt[p->a].oslot; py = vt[p->a].osym; po += vt[p->a].ooff; }
    if (q->a >= 0) { qs = vt[q->a].oslot; qy = vt[q->a].osym; qo += vt[q->a].ooff; }
    if ((ps || py) && (qs || qy)) {
        if (ps != qs || py != qy) return 0;                 /* two different objects */
        if (p->c == q->c && (p->c < 0 || p->cc == q->cc)) return !(po + p->sz <= qo || qo + q->sz <= po);
        return 1;
    }
    if (ps && !vt_esc[ps - 1]) return 0;                    /* a slot whose address goes nowhere */
    if (qs && !vt_esc[qs - 1]) return 0;
    if (ps || py || qs || qy) return 1;
    if (p->a == q->a && p->c == q->c && (p->c < 0 || p->cc == q->cc)) return !(p->imm + p->sz <= q->imm || q->imm + q->sz <= p->imm);
    return 1;
}
static void vm_kill(const Vm *s) { int q = 0; for (int m = 0; m < vm_n; m++) if (!vm_alias(s, &vm_a[m])) vm_a[q++] = vm_a[m]; vm_n = q; }
static void vm_put(const Vm *m) { if (vm_n < 32) vm_a[vm_n++] = *m; else { vm_a[vm_x] = *m; vm_x = (vm_x + 1) & 31; } }
static int vm_find(const Vm *k, int fl) {
    for (int m = 0; m < vm_n; m++) { Vm *e = &vm_a[m]; if (e->fl == fl && e->sz == k->sz && e->a == k->a && e->c == k->c && e->cc == k->cc && e->lab == k->lab && e->sym == k->sym && e->imm == k->imm) return m; }
    return -1;
}
static void vn_call(void) {             /* a call may write everything whose address is known outside; values are not kept in registers across it for the sake of an address or an extension */
    int q = 0;
    for (int m = 0; m < vm_n; m++) { Vm *e = &vm_a[m]; int s = e->lab ? e->lab : e->a >= 0 ? vt[e->a].oslot : 0; if (s && !vt_esc[s - 1]) vm_a[q++] = *e; }
    vm_n = q; vt_call = ++vt_ncall;
}
/* which slots have an address that leaves the memory operands (needs vt_defs / vt_di) */
static void vn_escapes(void) {
    memset(vt_esc, 0, (size_t)ir_nslots + 1);
    if (!ir_nslots) return;
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        int *p[OX_MAXOPS], n = ox_ops(x, p);
        for (int k = 0; k < n; k++) {
            int v = *p[k], sl = 0; Id *sy = 0; i64 off;
            if (ir_fl[v]) continue;
            if (vt_defs[v] == 1 && vt_di[v] >= 0 && v >= ir_np) { int o = ir_a[vt_di[v]].op; if (o != IR_ADDRSLOT && o != IR_BIN && o != IR_MOV) continue; } else continue;
            if (!vn_origin(v, &sl, &sy, &off, 0)) {
                /* slot + variable index: the address is known to stay in the slot only if every part does */
                const IrIns *y = &ir_a[vt_di[v]];
                if (y->op != IR_BIN) continue;
                continue;
            }
            if (!sl) continue;
            int mem = x->op == IR_LOAD || x->op == IR_STORE || x->op == IR_FLOAD || x->op == IR_FSTORE;
            if ((mem && p[k] == &x->a) || x->op == IR_COPY) continue;
            if (x->op == IR_FBIN && x->sg && p[k] == &x->b) continue;
            if ((x->op == IR_BIN && x->k == B_ADD && x->w == 64 || x->op == IR_MOV) && x->d >= ir_np && vt_defs[x->d] == 1) { int s2 = 0; Id *y2 = 0; i64 o2; if (vn_origin(x->d, &s2, &y2, &o2, 0) && s2 == sl) continue; }
            vt_esc[sl - 1] = 1;
        }
    }
}
static int vn_foldbin(int k, int w, i64 a, i64 b, i64 *out) {
    u64 x = (u64)a, y = (u64)b, r;
    if (w == 32) { x = (u32)x; y = (u32)y; } else if (w != 64) return 0;
    int sh = (int)(y & (u64)(w - 1));
    switch (k) {
    case B_ADD: r = x + y; break; case B_SUB: r = x - y; break; case B_MUL: r = x * y; break;
    case B_AND: r = x & y; break; case B_OR: r = x | y; break; case B_XOR: r = x ^ y; break;
    case B_SHL: r = x << sh; break; case B_SHR: r = x >> sh; break;
    case B_SAR: r = w == 32 ? (u64)(i64)((int)(u32)x >> sh) : (u64)((i64)x >> sh); break;
    case B_ROL: r = sh ? x << sh | x >> (w - sh) : x; break;
    default: return 0;
    }
    *out = w == 32 ? (ir_zxrel ? (i64)(u32)r : (i64)(int)(u32)r) : (i64)r;       /* an extension may have been dropped because a 32-bit instruction clears the upper half */
    return 1;
}
static int vn_cctest(int cc, int w, i64 a, i64 b) {
    if (w == 32) { if (cc == CC_B || cc == CC_AE || cc == CC_BE || cc == CC_A) { a = (i64)(u32)a; b = (i64)(u32)b; } else { a = (int)a; b = (int)b; } }
    switch (cc) {
    case CC_E: return a == b; case CC_NE: return a != b;
    case CC_L: return a < b; case CC_GE: return a >= b; case CC_LE: return a <= b; case CC_G: return a > b;
    case CC_B: return (u64)a < (u64)b; case CC_AE: return (u64)a >= (u64)b; case CC_BE: return (u64)a <= (u64)b; case CC_A: return (u64)a > (u64)b;
    }
    return -1;
}
static void vn_mkconst(IrIns *x, i64 v) { int d = x->d; memset(x, 0, sizeof *x); x->op = IR_CONST; x->d = d; x->a = x->b = x->c = -1; x->imm = v; }
static void vn_mkmov(IrIns *x, int a) { int d = x->d; memset(x, 0, sizeof *x); x->op = (u8)(ir_fl[d] ? IR_FMOV : IR_MOV); x->d = d; x->a = a; x->b = x->c = -1; }
/* an operation that changes nothing (x + 0, x * 1, x & x ...) becomes a copy; a 32-bit one also cleared the upper half,
 * which later passes rely on, so unless that half of x is known to be zero the clearing stays */
static void vn_same(IrIns *x, int a) {
    if (x->w != 32 || vt[vn_of(a)].zx <= 32) { vn_mkmov(x, a); return; }
    int d = x->d;
    memset(x, 0, sizeof *x); x->op = IR_EXT; x->d = d; x->a = a; x->b = x->c = -1; x->w = 32;
}
/* simplify an integer operation whose operands are known a little; the instruction may become a copy or a constant */
static void vn_simplify(IrIns *x) {
    i64 ka = 0, kb = 0, r;
    if (x->op == IR_FHI) {                                  /* a half of a pair made here */
        Vn *e = &vt[vn_of(x->a)];
        if (e->op == IR_FPACK) { int h = vn_holder(x->k ? e->a : e->b); if (h >= 0) vn_mkmov(x, h); }
        if (x->op == IR_FHI && x->k) vn_mkmov(x, x->a);          /* a float only ever looks at the low 4 bytes */
        return;
    }
    if (x->op == IR_FPACK) {
        int p = vn_of(x->a), q = vn_of(x->b);
        if (vt[q].op == IR_FHI && vt[q].a == p) vn_mkmov(x, x->a);
        return;
    }
    if (x->op == IR_XBIT) {
        Vn *e = &vt[vn_of(x->a)];
        if (e->op == IR_XBIT && e->w == x->w && e->k != x->k) {
            int h = vn_holder(e->a);
            if (h < 0 || ir_fl[h] == ir_fl[x->a]) return;
            if (!x->k || x->w == 64) vn_mkmov(x, h);
            else { x->op = IR_EXT; x->a = h; x->sg = 0; x->k = 0; vn_simplify(x); }
        } else if (!x->k && e->kc && e->kv == 0) { int d = x->d; memset(x, 0, sizeof *x); x->op = IR_FCONST; x->d = d; x->a = x->b = x->c = -1; }
        return;
    }
    if (x->op == IR_I2F) {
        Vn *e = &vt[vn_of(x->a)];
        if (!e->kc) return;
        i64 v = x->w == 64 ? e->kv : (i64)(int)e->kv, r = 0;
        if (x->k) { float f = (float)v; unsigned u; memcpy(&u, &f, 4); r = (i64)u; } else { double f = (double)v; memcpy(&r, &f, 8); }
        int d = x->d;
        memset(x, 0, sizeof *x); x->op = IR_FCONST; x->d = d; x->a = x->b = x->c = -1; x->imm = r;
        return;
    }
    if (x->op == IR_EXT) {
        int src = vn_low(x->a, x->w);
        {   /* the low half of a pair made here */
            Vn *e = &vt[vn_of(src)];
            if (e->op == IR_BIN && e->k == B_OR && e->w == 64 && vt[e->b].op == IR_BIN && vt[e->b].k == B_SHL && vt[e->b].w == 64 && vt[vt[e->b].b].kc && vt[vt[e->b].b].kv >= x->w) { int h = vn_holder(e->a); if (h >= 0) src = vn_low(h, x->w); }
        }
        x->a = src;
        int n = vn_of(src);
        if (vt[n].kc) { i64 v = vt[n].kv; vn_mkconst(x, x->w == 8 ? (x->sg ? (i64)(signed char)v : (i64)(u8)v) : x->w == 16 ? (x->sg ? (i64)(short)v : (i64)(unsigned short)v) : x->sg ? (i64)(int)v : (i64)(u32)v); return; }
        if (x->sg ? (vt[n].sx <= x->w || vt[n].zx < x->w) : vt[n].zx <= x->w) { if (vt[n].op == IR_BIN || vt[n].op == 0) ir_zxrel = 1; vn_mkmov(x, src); return; }
        if (x->sg && x->w == 32 && !(vt_xm & 1)) {         /* (long)(i + c) is (long)i + c: a signed sum does not overflow */
            Vn *e = &vt[n];
            if (e->op == IR_BIN && e->w == 32 && e->nsw && (e->k == B_ADD || e->k == B_SUB || e->k == B_MUL) && vt[e->a].sx <= 32 && vt[e->b].sx <= 32) {
                int k = e->k, ha = vn_holder(e->a), hb = vt[e->b].kc ? vn_kreg(vt[e->b].kv) : vn_holder(e->b);
                if (ha >= 0 && hb >= 0 && !ir_fl[ha] && !ir_fl[hb]) { x->op = IR_BIN; x->k = (u8)k; x->w = 64; x->sg = 0; x->a = ha; x->b = hb; x->ntab = 1; }
            }
        }
        return;
    }
    if (x->op == IR_SETCC || x->op == IR_CJMP) {
        if (x->w <= 1) return;
        for (int t = 0; t < 2; t++) {
            if (x->w == 32) { x->a = vn_low(x->a, 32); x->b = vn_low(x->b, 32); }
            int a = vn_isk(x->a, &ka), b = vn_isk(x->b, &kb);
            if (a && b) {
                int v = vn_cctest(x->cc, x->w, ka, kb);
                if (v < 0) return;
                if (x->op == IR_SETCC) vn_mkconst(x, v);
                else if (v) { x->op = IR_JMP; x->a = x->b = -1; } else { x->op = IR_JMP; x->lab = -1; x->a = x->b = -1; }
                return;
            }
            if (a && !b) {                                  /* the constant goes to the right */
                static const u8 sw[16] = {0, 0, CC_A, CC_BE, CC_E, CC_NE, CC_AE, CC_B, 0, 0, 0, 0, CC_G, CC_LE, CC_GE, CC_L};
                int q = x->a; x->a = x->b; x->b = q; x->cc = sw[x->cc & 15]; b = 1; kb = ka;
            }
            if (!b) return;
            if (kb == 0 && (x->cc == CC_NE || x->cc == CC_E)) {       /* (a < b) != 0 */
                Vn *e = &vt[vn_of(x->a)];
                if (e->op == IR_SETCC) {
                    int ha = vn_holder(e->a), hb = vn_holder(e->b);
                    if (ha < 0 || hb < 0) return;
                    int cc = x->cc == CC_NE ? e->cc : cc_inv(e->cc);
                    if (x->op == IR_SETCC && e->w <= 1 && x->cc == CC_E) return;
                    x->a = ha; x->b = hb; x->cc = (u8)cc; x->w = e->w;
                    if (x->w <= 1) return;
                    continue;
                }
            }
            return;
        }
        return;
    }
    if (x->op != IR_BIN || (x->w != 32 && x->w != 64) || x->sg == 2) return;
    int k = x->k, w = x->w;
    if (w == 32 && k <= B_SAR) { int a2 = x->a == x->d ? x->a : vn_low(x->a, 32); x->a = a2; if (k < B_SHL) x->b = vn_low(x->b, 32); }
    int a = vn_isk(x->a, &ka), b = vn_isk(x->b, &kb);
    if ((k == B_OR || k == B_XOR || k == B_ADD) && !a && !b) {          /* x << c | x >> (w - c) */
        Vn *l = &vt[vn_of(x->a)], *h = &vt[vn_of(x->b)];
        if (l->op == IR_BIN && l->k == B_SHR) { Vn *q = l; l = h; h = q; }
        if (l->op == IR_BIN && h->op == IR_BIN && l->k == B_SHL && h->k == B_SHR && l->w == w && h->w == w && l->a == h->a && vt[l->b].kc && vt[h->b].kc && vt[l->b].kv > 0 && vt[l->b].kv < w && vt[l->b].kv + vt[h->b].kv == w) {
            int s = vn_holder(l->a);
            if (s >= 0 && !ir_fl[s]) { i64 c = vt[l->b].kv; x->a = s; x->k = B_ROL; x->ntab = 0; x->sg = 0; x->b = vn_kreg(c); return; }
        }
    }
    if (k == B_OR && !a && !b) {                 /* x << n | x >> (w - n) */
        for (int s = 0; s < 2; s++) {
            Vn *l = &vt[vn_of(s ? x->b : x->a)], *h = &vt[vn_of(s ? x->a : x->b)];
            if (l->op != IR_BIN || h->op != IR_BIN || l->k != B_SHL || h->k != B_SHR || l->w != w || h->w != w || l->a != h->a || vt[l->b].kc || vt[h->b].kc) continue;
            int left = 1, n = l->b;
            Vn *q = &vt[h->b];
            if (!(q->op == IR_BIN && q->k == B_SUB && q->w == 32 && vt[q->a].kc && (vt[q->a].kv & (w - 1)) == 0 && q->b == l->b)) {
                q = &vt[l->b]; left = 0; n = h->b;
                if (!(q->op == IR_BIN && q->k == B_SUB && q->w == 32 && vt[q->a].kc && (vt[q->a].kv & (w - 1)) == 0 && q->b == h->b)) continue;
            }
            int hx = vn_holder(l->a), hn = vn_holder(left ? n : l->b);          /* a rotate right by n is one left by w - n */
            if (hx < 0 || hn < 0 || ir_fl[hx] || ir_fl[hn]) continue;
            x->a = hx; x->b = hn; x->k = B_ROL; x->ntab = 0; x->sg = 0;
            return;
        }
    }
    if (a && b && vn_foldbin(k, w, ka, kb, &r)) { vn_mkconst(x, r); return; }
    if (a && !b && (k == B_ADD || k == B_MUL || k == B_AND || k == B_OR || k == B_XOR)) { int q = x->a; x->a = x->b; x->b = q; kb = ka; b = 1; a = 0; }
    if (vn_of(x->a) == vn_of(x->b)) {
        if (k == B_SUB || k == B_XOR) { vn_mkconst(x, 0); return; }
        if (k == B_AND || k == B_OR) { vn_same(x, x->a); return; }
    }
    if (!b) return;
    if (w == 32 && k <= B_XOR) kb = (int)kb;
    if (k == B_SUB && kb != -2147483647LL - 1 && kb != (i64)(1ULL << 63)) { k = x->k = B_ADD; kb = -kb; x->b = vn_kreg(kb); }
    if (kb == 0) {
        if (k == B_ADD || k == B_OR || k == B_XOR || k == B_SHL || k == B_SHR || k == B_SAR || k == B_ROL) { vn_same(x, x->a); return; }
        if (k == B_MUL || k == B_AND) { vn_mkconst(x, 0); return; }
    }
    if (kb == 1 && k == B_MUL) { vn_same(x, x->a); return; }
    if (kb == -1 && k == B_AND) { vn_same(x, x->a); return; }
    if (k == B_MUL && kb > 0 && (kb & (kb - 1)) == 0) { int s = 0; while ((1LL << s) < kb) s++; k = x->k = B_SHL; kb = s; x->b = vn_kreg(s); }
    Vn *e = &vt[vn_of(x->a)];
    if (k == B_SAR && (w == 32 ? e->zx < 32 : e->zx < 64)) {          /* a value that is not negative */
        if (e->zx <= (kb & (w - 1))) { vn_mkconst(x, 0); return; }
        k = x->k = B_SHR;
    }
    if (k == B_SHR && e->zx <= w && e->zx <= (kb & (w - 1))) { vn_mkconst(x, 0); return; }
    if (k == B_AND && kb > 0) {
        if (e->zx <= vn_bits((u64)kb) && (kb & (kb + 1)) == 0) { if (e->op == IR_BIN) ir_zxrel = 1; vn_mkmov(x, x->a); return; }     /* the mask keeps everything */
        if (kb == 255 && w == 32) { x->op = IR_EXT; x->sg = 0; x->w = 8; x->k = 0; x->b = -1; vn_simplify(x); return; }
        if (kb == 65535 && w == 32) { x->op = IR_EXT; x->sg = 0; x->w = 16; x->k = 0; x->b = -1; vn_simplify(x); return; }
    }
    if (k == B_SHR && w == 64 && kb == 32 && e->op == IR_BIN && e->k == B_OR && e->w == 64) {      /* the upper half of a pair made here */
        for (int s = 0; s < 2; s++) {
            Vn *q = &vt[s ? e->a : e->b], *o = &vt[s ? e->b : e->a];
            if (q->op != IR_BIN || q->k != B_SHL || q->w != 64 || !vt[q->b].kc || vt[q->b].kv != 32 || o->zx > 32) continue;
            int h = vn_holder(q->a);
            if (h >= 0) { x->op = IR_EXT; x->sg = 0; x->w = 32; x->k = 0; x->a = h; x->b = -1; vn_simplify(x); return; }
        }
    }
    if (e->op == IR_BIN && e->w == w && e->b >= 0 && vt[e->b].kc && x->a != x->d) {      /* (y op c1) op c2 */
        int ha = vn_holder(e->a);
        i64 c1 = vt[e->b].kv;
        if (ha < 0) return;
        if (k == e->k && (k == B_ADD || k == B_AND || k == B_OR || k == B_XOR || k == B_MUL) && vn_foldbin(k, w, c1, kb, &r)) { if (w == 64 && !ir_fits(r) && ir_fits(kb)) return; if (!(e->nsw && r == c1 + kb)) x->ntab = 0; x->a = ha; x->b = vn_kreg(r); vn_simplify(x); return; }
        if (k == e->k && (k == B_SHL || k == B_SHR || k == B_SAR)) {
            i64 s = (c1 & (w - 1)) + (kb & (w - 1));
            if (s < w) { x->a = ha; x->b = vn_kreg(s); return; }
            if (k != B_SAR) { vn_mkconst(x, 0); return; }
        }
    }
}
typedef struct { int sb, se, m0, mn, cv; } Vb;          /* a finished block: its instructions in vo_a, its known memory in vs_a */
static Vb *vb_a; static int vb_cap; static Vm *vs_a; static int vs_n, vs_cap;
static int *vx_calls, *vx_uses, vx_cap;         /* calls before each instruction, reads of each register: before the pass */
static void vx_init(void) {
    int z = (ir_n > ir_nv ? ir_n : ir_nv) + 2;
    if (z > vx_cap) { vx_cap = z * 2; free(vx_calls); vx_calls = malloc(sizeof(int) * (size_t)vx_cap * 2); if (!vx_calls) ir_bail(); vx_uses = vx_calls + vx_cap; }
    for (int v = 0; v < ir_nv; v++) vx_uses[v] = 0;
    int c = 0;
    for (int i = 0; i < ir_n; i++) {
        vx_calls[i] = c;
        if (ir_a[i].op == IR_CALL) c++;
        int *p[OX_MAXOPS], n = ox_ops(&ir_a[i], p);
        for (int k = 0; k < n; k++) vx_uses[*p[k]]++;
    }
    vx_calls[ir_n] = c;
}
/* Is it worth reading h, computed in another block, in place of the instruction i?  Registers are allocated by ranges of the code: one that
   covers a call needs a saved register or a slot; and a load that the next instruction can take as its memory operand is free. */
static int vx_ok(int h, int i, int ld) {
    if (!vt_gl || h >= vr_hcap || vt_di[h] < 0 || vt_defs[h] != 1) return 1;
    int d = vt_di[h];
    if (bb_of[d] == vt_b) return 1;
    int a = d < i ? d : i, b = d < i ? i : d;
    if (vx_calls[a + 1] != vx_calls[b]) return 0;
    if (ld && i + 1 < ir_n && vx_uses[h] <= 1 && vx_uses[ir_a[i].d] == 1) {
        const IrIns *y = &ir_a[i + 1];
        if ((y->op == IR_CJMP || y->op == IR_SETCC || y->op == IR_BIN) && y->sg == 0 && (y->a == ir_a[i].d || y->b == ir_a[i].d)) return 0;
    }
    return 1;
}
static void vb_enter(int b) {
    vt_b = b; vt_blk++; vt_tn = 0; vm_n = 0; vm_x = 0;
    vk_block(b);
    vt_call = b && !(vk_mem[b] & 2) ? vb_a[bb_idom[b]].cv : ++vt_ncall;
    if (b && !(vk_mem[b] & 1)) {
        const Vb *d = &vb_a[bb_idom[b]];
        for (int m = 0; m < d->mn; m++) vm_a[vm_n++] = vs_a[d->m0 + m];
        if (vk_mem[b] & 2) { int q = 0; for (int m = 0; m < vm_n; m++) { Vm *e = &vm_a[m]; int s = e->lab ? e->lab : e->a >= 0 ? vt[e->a].oslot : 0; if (s && !vt_esc[s - 1]) vm_a[q++] = *e; } vm_n = q; }
    }
    vb_a[b].sb = vo_n;
}
static void vb_leave(void) {
    int b = vt_b;
    vb_a[b].se = vo_n; vb_a[b].cv = vt_call;
    for (int k = 0; k < vt_tn; k++) { int v = vt_tl[k]; if (vr_h[v] < 0 || vr_a[vr_h[v]].b != b) vr_put(v, b, vt_of[v]); }
    if (vs_n + vm_n > vs_cap) { vs_cap = (vs_n + vm_n) * 2 + 256; vs_a = realloc(vs_a, sizeof(Vm) * (size_t)vs_cap); if (!vs_a) ir_bail(); }
    vb_a[b].m0 = vs_n; vb_a[b].mn = vm_n;
    memcpy(vs_a + vs_n, vm_a, sizeof(Vm) * (size_t)vm_n); vs_n += vm_n;
}
static int ir_lvn(int first) {          /* 1: in the shape the generator made; 0: within extended basic blocks; 2: over the dominator tree */
    int global = first == 2;
    if (global) first = 0;
    int nv = ir_nv, changed = 0;
    if (!ir_n) return 0;
    if (!vt_esc) { vt_esc = malloc(IR_MAXSL + 8); if (!vt_esc) ir_bail(); }
    vn_grow();
    vn_reset();
    int nlab = labpos.n - ir_lab0;
    u8 *lref = calloc((size_t)nlab + 1, 1);
    if (!lref) ir_bail();
    for (int v = 0; v < ir_np && v < nv; v++) vt_defs[v]++;
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        if (x->d >= 0) { vt_defs[x->d]++; vt_di[x->d] = i; }
        if (x->op == IR_CALL && x->c >= 0) { vt_defs[x->c] += 2; }
        if ((x->op == IR_JMP || x->op == IR_CJMP || x->op == IR_JTAB) && x->lab >= ir_lab0 && x->lab < labpos.n) lref[x->lab - ir_lab0] = 1;
        if (x->op == IR_JTAB) for (int q = 0; q < x->ntab; q++) if (x->args[q] >= ir_lab0 && x->args[q] < labpos.n) lref[x->args[q] - ir_lab0] = 1;
    }
    vn_nonneg();
    vn_escapes();
    if ((vt_dom = !first)) ir_doms(global);
    vo_n = 0; vt_blk++; vt_hblk++; vt_n = 0; vm_n = 0; vm_x = 0;
    int dead = 0, q0 = 0;
    if (global) {
        vk_init(); vx_init();
        if (bb_n > vb_cap) { vb_cap = bb_n * 2; vb_a = realloc(vb_a, sizeof(Vb) * (size_t)vb_cap); if (!vb_a) ir_bail(); }
        for (int b = 0; b < bb_n; b++) { vb_a[b].sb = vb_a[b].se = 0; vb_a[b].mn = 0; }
        vs_n = 0; vt_gl = 1;
        vb_enter(0);
    }
    for (int i = 0;; i++) {
        if (global && i == bb_beg[vt_b + 1]) {          /* the next block in reverse postorder: its dominator is done */
            vb_leave();
            if (++q0 == bb_nord) break;
            dead = 0;
            vb_enter(bb_ord[q0]);
            i = bb_beg[vt_b];
        }
        if (i >= ir_n) break;
        IrIns y = ir_a[i], *x = &y;
        vt_cur = i;
        if (x->op == IR_LABEL) {
            if (x->lab >= ir_lab0 && !lref[x->lab - ir_lab0]) { changed = 1; continue; }       /* nobody jumps here */
            if (!global) { dead = 0; vt_blk++; vt_hblk++; vt_n = 0; vm_n = 0; vm_x = 0; }
            vo_put(x);
            continue;
        }
        if (dead) { if (x->args) free(x->args); changed = 1; continue; }
        if (x->op == IR_JMP && x->lab < 0) { changed = 1; continue; }
        /* operands */
        int mem = x->op == IR_LOAD || x->op == IR_STORE || x->op == IR_FLOAD || x->op == IR_FSTORE;
        if (mem) {
            if (x->op == IR_STORE) x->b = x->w < 8 ? vn_rd(vn_low(x->b, x->w * 8)) : vn_rd(x->b);
            else if (x->op == IR_FSTORE) x->b = vn_rd(x->b);
            vn_addr(x, &x->a, &x->c);
        } else {
            int *p[OX_MAXOPS], n = ox_ops(x, p);
            for (int k = 0; k < n; k++) {
                if (x->d >= 0 && *p[k] == x->d) continue;           /* i = i + 1 keeps its shape */
                if (x->op == IR_BIN && x->sg == 2) continue;
                *p[k] = vn_rd(*p[k]);
            }
            if (x->op == IR_FBIN && x->sg) vn_addr(x, &x->b, &x->c);
        }
        /* a counter that is never negative is a 64-bit counter: no extension at its uses, and the loop passes know it */
        if (x->op == IR_BIN && x->w == 32 && x->k == B_ADD && x->ntab == 1 && vn_nn(x->d) && vn_nn(ir_a[i].a) && vn_nn(ir_a[i].b)) x->w = 64;
        else if (first && x->op == IR_CJMP && x->w == 32 && vn_nn(ir_a[i].a) && vt_defs[ir_a[i].a] > 1 && (x->cc == CC_L || x->cc == CC_LE || x->cc == CC_G || x->cc == CC_GE || x->cc == CC_E || x->cc == CC_NE)) {
            int b = ir_a[i].b;
            if (vn_nn(b)) x->w = 64;
            else if (vt_defs[b] == 1 && !ir_fl[b]) {
                int d = ir_vr(), n;
                vn_grow();
                IrIns y; memset(&y, 0, sizeof y); y.op = IR_EXT; y.d = d; y.a = x->b; y.b = y.c = -1; y.w = 32; y.sg = 1;
                vt_defs[d] = 1;
                vo_put(&y); n = vn_new(); vn_def(d, n);
                x->b = d; x->w = 64;
            }
        }
        int op0 = x->op;
        vn_simplify(x);
        if (x->op != op0) changed = 1;
        if (x->op != IR_CALL && x->op != IR_JTAB && !mem && x->op != op0 && x->op != IR_JMP) { int *p[OX_MAXOPS], n = ox_ops(x, p); for (int k = 0; k < n; k++) if (*p[k] != x->d) *p[k] = vn_rd(*p[k]); }
        switch (x->op) {
        case IR_JMP: if (x->lab < 0) { changed = 1; break; } vo_put(x); dead = 1; break;
        case IR_JTAB: case IR_RET: vo_put(x); dead = 1; break;
        case IR_CJMP: vo_put(x); break;
        case IR_MOV: case IR_FMOV: {
            if (x->a == x->d) { changed = 1; break; }
            int n = vn_of(x->a);
            if (x->d < vt_nv && vt_st[x->d] == vt_blk && vt_of[x->d] == n) { changed = 1; break; }          /* it holds the value already */
            if (vt[n].kc && !ir_fl[x->d]) { i64 v = vt[n].kv; vn_mkconst(x, v); }
            vo_put(x);
            vn_def(x->d, n);
            break;
        }
        case IR_LOAD: case IR_FLOAD: {
            Vm key;
            vm_key(&key, x);
            int fl = x->op == IR_FLOAD, m = x->vol || x->k == 8 && fl ? -1 : vm_find(&key, fl);
            if (m >= 0) {
                Vm *e = &vm_a[m];
                int h = vn_holder(e->dv);
                IrIns z; memset(&z, 0, sizeof z); z.b = z.c = -1; z.d = x->d; z.a = h;
                int ok = h >= 0 && ir_fl[h] == ir_fl[x->d] && vx_ok(h, i, 1);
                if (vt[e->dv].kc && !fl) { ok = 1; z.a = h = vn_kreg(vt[e->dv].kv); }
                if (ok) {
                    if (fl) z.op = IR_FMOV;
                    else if (!e->fromst && e->kind == x->k) z.op = IR_MOV;
                    else if (x->k == LD_Q) z.op = IR_MOV;
                    else if (!e->fromst) ok = 0;
                    else if (x->k == LD_D && first) z.op = IR_MOV;
                    else { z.op = IR_EXT; z.w = (u8)(key.sz * 8); z.sg = x->k == LD_BS || x->k == LD_WS || x->k == LD_SD; }
                }
                if (ok) {
                    changed = 1;
                    if (z.op == IR_EXT) vn_simplify(&z);
                    int n;
                    if (z.op == IR_MOV || z.op == IR_FMOV) { n = vn_of(z.a); if (vt[n].kc && !fl) { i64 v = vt[n].kv; vn_mkconst(&z, v); } }
                    else if (z.op == IR_CONST) { n = vn_new(); vn_setk(&vt[n], z.imm); }
                    else { int va = vn_of(z.a); unsigned hs = vn_h(z.op, z.k, va, -1, 0); n = vn_find(&z, va, -1, 0, hs); if (n < 0) { n = vn_add(&z, va, -1, 0, hs); vn_range(&vt[n], &z); } }
                    vo_put(&z);
                    vn_def(z.d, n);
                    break;
                }
            }
            int n = vn_new();
            vn_range(&vt[n], x);
            vo_put(x);
            vn_def(x->d, n);
            if (!x->vol && !(fl && x->k == 8)) { key.dv = n; key.fl = (u8)fl; key.kind = x->k; key.fromst = 0; vm_put(&key); }
            break;
        }
        case IR_STORE: case IR_FSTORE: {
            Vm key;
            vm_key(&key, x);
            int fl = x->op == IR_FSTORE, vn = vn_of(x->b);
            if (!x->vol && !(fl && x->k == 8)) {
                int m = vm_find(&key, fl);
                if (m >= 0 && vm_a[m].dv == vn) { changed = 1; break; }        /* the memory holds it already */
            }
            vm_kill(&key);
            vo_put(x);
            if (!x->vol && !(fl && x->k == 8)) { key.dv = vn; key.fl = (u8)fl; key.kind = 0; key.fromst = 1; vm_put(&key); }
            break;
        }
        case IR_COPY: {
            Vm key;
            memset(&key, 0, sizeof key);
            key.a = vn_of(x->a); key.c = -1; key.sz = (int)x->imm;
            vm_kill(&key);
            vo_put(x);
            break;
        }
        case IR_CALL:
            vo_put(x);
            vn_call();
            if (x->d >= 0) { int n = vn_new(); vn_def(x->d, n); }
            if (x->c >= 0) { int n = vn_new(); vn_set(x->c, n); }         /* only the copy after the call reads it: it never stands for the value */
            break;
        case IR_CONST: {
            unsigned h = vn_h(IR_CONST, 0, -1, -1, x->imm);
            int n = vn_find(x, -1, -1, x->imm, h);
            if (n < 0) { n = vn_add(x, -1, -1, x->imm, h); vn_setk(&vt[n], x->imm); }
            vo_put(x);
            vn_def(x->d, n);
            break;
        }
        case IR_ADDRSYM: case IR_ADDRSLOT: case IR_BIN: case IR_UN: case IR_EXT: case IR_SETCC: case IR_I2F: case IR_F2I: case IR_F2F: case IR_FUN: case IR_FCONST: case IR_FBIN: case IR_FPACK: case IR_FHI: case IR_XBIT: {
            if ((x->op == IR_FBIN && (x->sg || x->k >= 8)) || (x->op == IR_BIN && x->sg == 2)) { vo_put(x); int n = vn_new(); vn_def(x->d, n); break; }
            int va = x->a >= 0 ? vn_of(x->a) : -1, vb = x->b >= 0 ? vn_of(x->b) : -1;
            if (vb >= 0 && vb < va && ((x->op == IR_BIN && (x->k == B_ADD || x->k == B_MUL || x->k == B_AND || x->k == B_OR || x->k == B_XOR) && !vt[vb].kc))) { int q = va; va = vb; vb = q; }
            unsigned h = vn_h(x->op, x->k, va, vb, x->imm);
            int n = vn_find(x, va, vb, x->imm, h);
            if (n >= 0 && vt[n].born == vt_call) {
                int r = vn_holder(n), step = 0;
                if (x->op == IR_BIN && x->k == B_ADD && vb >= 0 && vt[vb].kc) {         /* i + 1 right before i = i + 1 */
                    if (x->d == x->a) step = 1;
                    for (int q = i + 1; q < ir_n && q <= i + 2; q++) if ((ir_a[q].op == IR_MOV) && ir_a[q].a == ir_a[i].d && ir_a[q].d == ir_a[i].a) step = 1;
                }
                if (r >= 0 && !step && vx_ok(r, i, 0)) { changed = 1; vn_mkmov(x, r); if (r != x->d) { vo_put(x); vn_def(x->d, n); } break; }
            } else {
                n = vn_add(x, va, vb, x->imm, h);
                Vn *t = &vt[n];
                vn_range(t, x);
                if (x->op == IR_ADDRSLOT) { t->oslot = (int)x->imm + 1; t->ooff = 0; }
                else if (x->op == IR_ADDRSYM) t->osym = x->sym;
                else if (x->op == IR_BIN) {
                    Vn *p = va >= 0 ? &vt[va] : t, *q = vb >= 0 ? &vt[vb] : t;
                    i64 c = q->kv;
                    if (x->k == B_ADD && x->w == 64 && q->kc && (p->oslot || p->osym) && ir_fits(p->ooff + c)) { t->oslot = p->oslot; t->osym = p->osym; t->ooff = p->ooff + c; }
                    int z = 64;
                    switch (x->k) {
                    case B_AND: z = p->zx < q->zx ? p->zx : q->zx; break;
                    case B_OR: case B_XOR: z = p->zx > q->zx ? p->zx : q->zx; break;
                    case B_ADD: z = (p->zx > q->zx ? p->zx : q->zx) + 1; break;
                    case B_MUL: z = p->zx + q->zx; break;
                    case B_SHL: if (q->kc) z = p->zx + (int)(c & 63); break;
                    case B_SHR: if (q->kc) { int s = (int)(c & (x->w - 1)); z = p->zx < x->w ? p->zx - s : x->w - s; if (z < 0) z = 0; } break;
                    case B_SAR: if (q->kc && x->w == 64) { int s = (int)(c & 63); if (p->zx < 64) { z = p->zx - s; if (z < 0) z = 0; } else if (p->sx - s < 64) t->sx = (u8)(p->sx - s < 1 ? 1 : p->sx - s); } break;
                    case B_UMOD: if (q->kc && c > 0) z = vn_bits((u64)c - 1); break;
                    }
                    if (z > 31 && x->d < vt_nncap && vt_nn[x->d]) z = 31;
                    if (z < t->zx && z < 64) { if (x->w == 64 || z < 32) { t->zx = (u8)z; if (z + 1 < t->sx) t->sx = (u8)(z + 1); } }
                }
            }
            vo_put(x);
            vn_def(x->d, n);
            break;
        }
        default:
            vo_put(x);
            if (x->d >= 0) { int n = vn_new(); vn_def(x->d, n); }
        }
    }
    free(lref);
    if (global) {
        int n = 0;
        vt_gl = 0;
        for (int b = 0; b < bb_n; b++) {
            if (bb_idom[b] < 0) for (int i = bb_beg[b]; i < bb_beg[b + 1]; i++) free(ir_a[i].args);           /* unreachable */
        }
        if (vo_n > ir_cap) { ir_cap = vo_n + 64; ir_a = realloc(ir_a, sizeof(IrIns) * (size_t)ir_cap); if (!ir_a) ir_bail(); }
        for (int b = 0; b < bb_n; b++) for (int i = vb_a[b].sb; i < vb_a[b].se; i++) ir_a[n++] = vo_a[i];
        ir_n = n;
        return changed;
    }
    vo_swap();
    return changed;
}

/* ---- dead definitions, by liveness over the basic blocks ---- */
/* The cheap version between the passes: what is read nowhere (but by itself) goes, and what only that read goes with it.  No flow analysis: a dead write to a register read elsewhere stays for ir_dce. */
static void ir_dce0(void) {
    int n = ir_n;
    int *u = calloc((size_t)ir_nv + 1, sizeof(int));
    if (!u) ir_bail();
    u++;                                        /* u[-1] takes the operands that are not there */
    for (int i = 0; i < n; i++) {
        const IrIns *x = &ir_a[i];
        unsigned m = ox_mask(x);
        u[x->a] += (int)(m & 1) & (x->a != x->d);
        u[x->b] += (int)(m >> 1 & 1) & (x->b != x->d);
        u[x->c] += (int)(m >> 2 & 1) & (x->c != x->d);
        if (x->nargs) for (int k = 0; k < x->nargs; k++) u[x->args[k]]++;
    }
    int j = n;
    for (int i = n - 1; i >= 0; i--) {
        IrIns *x = &ir_a[i];
        if (x->op == IR_JMP && x->lab == -1) continue;
        if (x->d >= 0 && !u[x->d]) {
            if (ir_pure(x) || x->op == IR_SEL || x->op == IR_BIN) {
                unsigned m = ox_mask(x);
                u[x->a] -= (int)(m & 1) & (x->a != x->d);
                u[x->b] -= (int)(m >> 1 & 1) & (x->b != x->d);
                u[x->c] -= (int)(m >> 2 & 1) & (x->c != x->d);
                continue;
            }
            if (x->op == IR_CALL && x->c < 0) x->d = -1;
        }
        if (--j != i) ir_a[j] = *x;
    }
    if (j) memmove(ir_a, ir_a + j, sizeof(IrIns) * (size_t)(n - j));
    ir_n = n - j;
    free(u - 1);
}
/* The registers that are left get new numbers, in the same order: the tables of the later passes are half as big. */
static void ir_renum(void) {
    int nv = ir_nv, n = ir_np;
    int *to = calloc((size_t)nv + 1, sizeof(int));
    if (!to) ir_bail();
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        ir_count_uses(x, to);
        if (x->d >= 0) to[x->d]++;
        if (x->op == IR_CALL && x->c >= 0) to[x->c]++;
    }
    for (int v = 0; v < ir_np; v++) to[v] = v;
    for (int v = ir_np; v < nv; v++) if (to[v]) {
        ir_fl[n] = ir_fl[v];
        if (n < ir_kcap) { ir_kk[n] = (u8)ir_iskc(v); if (ir_kk[n]) ir_kvv[n] = ir_kvv[v]; }        /* what the builder knows about them moves along */
        if (n < ir_b01cap) ir_b01[n] = (u8)ir_isb01(v);
        to[v] = n++;
    }
    if (n < ir_kcap) memset(ir_kk + n, 0, (size_t)((nv < ir_kcap ? nv : ir_kcap) - n));
    if (n < ir_b01cap) memset(ir_b01 + n, 0, (size_t)((nv < ir_b01cap ? nv : ir_b01cap) - n));
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        unsigned m = ox_mask(x);
        if (m & 1 && x->a >= 0) x->a = to[x->a];
        if (m & 2 && x->b >= 0) x->b = to[x->b];
        if ((m & 4 || x->op == IR_CALL) && x->c >= 0) x->c = to[x->c];
        if (x->d >= 0) x->d = to[x->d];
        if (x->op == IR_CALL) for (int k = 0; k < x->nargs; k++) x->args[k] = to[x->args[k]];
    }
    if (nv > vt_hi) vt_hi = nv;
    ir_nv = n;
    free(to);
}
/* A register with one definition is live if anything reads it: a count tells.  The flow analysis is only for the registers with several. */
static void ir_dce(void) {
    int n = ir_n, nv = ir_nv, nb = 0, ng = 0;
    if (!n) return;
    int nlab = labpos.n - ir_lab0;
    int *u = calloc((size_t)nv * 2 + 1, sizeof(int)), *gi = u + nv + 1;
    if (!u) ir_bail();
    u++;                                                /* u[-1] takes the operands that are not there */
    for (int v = 0; v < ir_np; v++) gi[v] = 1;
    for (int i = 0; i < n; i++) {
        const IrIns *x = &ir_a[i];
        unsigned m = ox_mask(x);
        u[x->a] += (int)(m & 1) & (x->a != x->d);
        u[x->b] += (int)(m >> 1 & 1) & (x->b != x->d);
        u[x->c] += (int)(m >> 2 & 1) & (x->c != x->d);
        if (x->d >= 0) gi[x->d]++;
        if (m & 16) { for (int k = 0; k < x->nargs; k++) u[x->args[k]]++; if (x->c >= 0) gi[x->c]++; }
    }
    for (int v = 0; v < nv; v++) gi[v] = gi[v] > 1 ? ng++ : -1;
    int W = (ng + 63) >> 6, *bs = NULL, *lb = NULL;
    u64 *in = NULL, *use = NULL, *def = NULL, *cur = NULL;
    if (ng) {
        bs = malloc(sizeof(int) * (size_t)(n + 2)); lb = malloc(sizeof(int) * (size_t)(nlab + 1));
        if (!bs || !lb) ir_bail();
        for (int l = 0; l < nlab; l++) lb[l] = -1;
        for (int i = 0, po = IR_JMP; i < n; i++) {
            int o = ir_a[i].op;
            if ((o == IR_LABEL && po != IR_LABEL) || po == IR_JMP || po == IR_CJMP || po == IR_JTAB || po == IR_RET) bs[nb++] = i;
            if (o == IR_LABEL && ir_a[i].lab >= ir_lab0) lb[ir_a[i].lab - ir_lab0] = nb - 1;
            po = o;
        }
        bs[nb] = n;
        if ((i64)W * nb > 4000000) { free(u - 1); free(bs); free(lb); return; }
        in = calloc((size_t)W * (size_t)nb * 3 + (size_t)W, 8); use = in + (size_t)W * (size_t)nb; def = use + (size_t)W * (size_t)nb; cur = def + (size_t)W * (size_t)nb;
        if (!in) ir_bail();
    } else { bs = malloc(sizeof(int) * 2); if (!bs) ir_bail(); bs[0] = 0; bs[1] = n; nb = 1; }
#define BSET(m, v) ((m)[(v) >> 6] |= 1ULL << ((v) & 63))
#define BCLR(m, v) ((m)[(v) >> 6] &= ~(1ULL << ((v) & 63)))
#define BGET(m, v) ((m)[(v) >> 6] >> ((v) & 63) & 1)
#define DC_USE(v) do { int g_ = gi[v]; if (g_ >= 0) b_[g_ >> 6] |= ~d_[g_ >> 6] & 1ULL << (g_ & 63); } while (0)
    if (ng) for (int b = 0; b < nb; b++) {
        u64 *b_ = use + (size_t)W * (size_t)b, *d_ = def + (size_t)W * (size_t)b;
        for (int i = bs[b]; i < bs[b + 1]; i++) {
            const IrIns *x = &ir_a[i];
            unsigned m = ox_mask(x);
            if (m & 1 && x->a >= 0) DC_USE(x->a);
            if (m & 2 && x->b >= 0) DC_USE(x->b);
            if (m & 4) { if (x->c >= 0) DC_USE(x->c); if (m & 8) DC_USE(x->d); }
            if (m & 16) { for (int k = 0; k < x->nargs; k++) DC_USE(x->args[k]); if (x->c >= 0 && gi[x->c] >= 0) BSET(d_, gi[x->c]); }
            if (x->d >= 0 && gi[x->d] >= 0) BSET(d_, gi[x->d]);
        }
    }
#define LIVEOUT(b) do { \
        memset(cur, 0, (size_t)W * 8); \
        IrIns *z = &ir_a[bs[(b) + 1] - 1]; \
        if (z->op != IR_JMP && z->op != IR_JTAB && z->op != IR_RET && (b) + 1 < nb) for (int w = 0; w < W; w++) cur[w] |= in[(size_t)W * (size_t)((b) + 1) + (size_t)w]; \
        if ((z->op == IR_JMP || z->op == IR_CJMP || z->op == IR_JTAB) && z->lab >= ir_lab0 && lb[z->lab - ir_lab0] >= 0) { u64 *s = in + (size_t)W * (size_t)lb[z->lab - ir_lab0]; for (int w = 0; w < W; w++) cur[w] |= s[w]; } \
        if (z->op == IR_JTAB) for (int q = 0; q < z->ntab; q++) if (z->args[q] >= ir_lab0 && lb[z->args[q] - ir_lab0] >= 0) { u64 *s = in + (size_t)W * (size_t)lb[z->args[q] - ir_lab0]; for (int w = 0; w < W; w++) cur[w] |= s[w]; } \
    } while (0)
    for (int again = ng > 0; again;) {
        again = 0;
        for (int b = nb - 1; b >= 0; b--) {
            LIVEOUT(b);
            u64 *t = in + (size_t)W * (size_t)b, *y = use + (size_t)W * (size_t)b, *d = def + (size_t)W * (size_t)b;
            for (int w = 0; w < W; w++) { u64 v = y[w] | (cur[w] & ~d[w]); if (v != t[w]) { t[w] = v; again = 1; } }
        }
    }
    /* backwards through every block: a pure instruction whose result nobody reads goes, and what only it read goes with it */
#define DC_LIVE(v) do { int g_ = gi[v]; if (g_ >= 0) BSET(cur, g_); } while (0)
    int j = n;
    for (int b = nb - 1; b >= 0; b--) {
        if (ng) LIVEOUT(b);
        for (int i = bs[b + 1] - 1; i >= bs[b]; i--) {
            IrIns *x = &ir_a[i];
            if (x->op == IR_JMP && x->lab == -1) continue;
            unsigned m = ox_mask(x);
            if (x->d >= 0) {
                int g = gi[x->d], lv = g >= 0 ? (int)BGET(cur, g) : u[x->d] > 0;
                if (!lv) {
                    if (ir_pure(x) || x->op == IR_SEL || x->op == IR_BIN) {
                        u[x->a] -= (int)(m & 1) & (x->a != x->d);
                        u[x->b] -= (int)(m >> 1 & 1) & (x->b != x->d);
                        u[x->c] -= (int)(m >> 2 & 1) & (x->c != x->d);
                        continue;
                    }
                    if (x->op == IR_CALL && x->c < 0) x->d = -1;
                }
                if (g >= 0 && x->op != IR_SEL) BCLR(cur, g);
            }
            if (m & 16 && x->c >= 0 && gi[x->c] >= 0) BCLR(cur, gi[x->c]);
            if (ng) {
                if (m & 1 && x->a >= 0) DC_LIVE(x->a);
                if (m & 2 && x->b >= 0) DC_LIVE(x->b);
                if (m & 4) { if (x->c >= 0) DC_LIVE(x->c); if (m & 8) DC_LIVE(x->d); }
                if (m & 16) for (int k = 0; k < x->nargs; k++) DC_LIVE(x->args[k]);
            }
            if (--j != i) ir_a[j] = *x;
        }
    }
    if (j) memmove(ir_a, ir_a + j, sizeof(IrIns) * (size_t)(n - j));
    ir_n = n - j;
    free(u - 1); free(in); free(bs); free(lb);
}

/* `t = a op b; ...; v = t` where nothing between them looks at v: the operation writes v */
static void ir_coalesce(void) {
    int n = ir_n, nv = ir_nv, hit = 0;
    int *uses = calloc((size_t)(nv ? nv : 1), sizeof(int)), *defs = calloc((size_t)(nv ? nv : 1), sizeof(int)), *di = malloc(sizeof(int) * (size_t)(nv ? nv : 1));
    if (!uses || !defs || !di) ir_bail();
    for (int v = 0; v < ir_np && v < nv; v++) defs[v]++;
    for (int i = 0; i < n; i++) { IrIns *x = &ir_a[i]; ir_count_uses(x, uses); if (x->d >= 0) { defs[x->d]++; di[x->d] = i; } if (x->op == IR_CALL && x->c >= 0) defs[x->c] += 2; }
    for (int i = 0; i < n; i++) {
        IrIns *m = &ir_a[i];
        if ((m->op != IR_MOV && m->op != IR_FMOV) || m->d == m->a) continue;
        int v = m->d, t = m->a, D = di[t], ok = 1, seen = 1;
        if (t < ir_np || defs[t] != 1 || D >= i || i - D > 200 || ir_fl[v] != ir_fl[t] || ir_a[D].d != t || (ir_a[D].op == IR_BIN && ir_a[D].sg == 2) || ir_a[D].op == IR_CONST || ir_a[D].op == IR_SEL) continue;
        for (int k = D + 1; k < i && ok; k++) {
            IrIns *x = &ir_a[k];
            if (x->op == IR_LABEL || x->op == IR_JMP || x->op == IR_CJMP || x->op == IR_JTAB || x->op == IR_RET || x->d == v || (x->op == IR_CALL && x->c == v) || ir_reads(x, v)) ok = 0;
            else seen += ir_reads(x, t);
        }
        if (!ok) continue;
        int e = i;
        while (seen < uses[t] && e + 1 < n && e - i < 200) {
            IrIns *x = &ir_a[++e];
            if (x->op == IR_LABEL) break;
            seen += ir_reads(x, t);
            if (x->op == IR_JMP || x->op == IR_JTAB || x->op == IR_RET || x->d == v || (x->op == IR_CALL && x->c == v)) break;
        }
        if (seen < uses[t]) continue;
        ir_a[D].d = v;
        for (int k = D + 1; k <= e; k++) {
            int *p[OX_MAXOPS], q = ox_ops(&ir_a[k], p);
            for (int j = 0; j < q; j++) if (*p[j] == t) *p[j] = v;
        }
        uses[v] += uses[t] - 1; uses[t] = 0; defs[t] = 0; di[v] = D;
        m->op = IR_JMP; m->lab = -1; m->d = m->a = -1;
        hit = 1;
    }
    free(uses); free(defs); free(di);
    if (!hit) return;
    int j = 0;
    for (int i = 0; i < n; i++) { if (ir_a[i].op == IR_JMP && ir_a[i].lab == -1) continue; if (j != i) ir_a[j] = ir_a[i]; j++; }
    ir_n = j;
}

/* ---- a global (or a local in memory) that a loop reads and writes lives in a register for the loop: loaded before it, stored after it ---- */
typedef struct { Id *sym; int lab, w, fl, r, bad, must; i64 off; } Gp;
static int gp_nonneg(int v, const int *defs, const int *di) {       /* v >= 0 as a 64-bit number, by its only definition */
    if (v < ir_np || defs[v] != 1 || di[v] < 0) return 0;
    const IrIns *x = &ir_a[di[v]];
    if (x->op == IR_LOAD) return x->k == LD_BZ || x->k == LD_WZ;
    if (x->op == IR_EXT) return !x->sg && x->w < 32;
    if (x->op == IR_BIN && x->k == B_AND && x->b >= ir_np && defs[x->b] == 1 && di[x->b] >= 0) { const IrIns *k = &ir_a[di[x->b]]; return k->op == IR_CONST && k->imm >= 0 && k->imm < 0x7fffffff; }
    return 0;
}
static int ir_gprom(void) {
    int hit = 0, *lpos = ir_lpos_new(), *defs = 0, *di = 0;
    for (int jx = 1; jx < ir_n; jx++) {
        IrIns *j = &ir_a[jx];
        if (j->op != IR_CJMP && j->op != IR_JMP) continue;
        int L = IR_LP(lpos, j->lab);
        if (L < 0 || L >= jx || jx - L > 400 || j->op == IR_JMP) continue;
        Gp g[8];
        int ng = 0, ok = 1, st = 0, fw = 0;             /* fw: the furthest forward jump target so far */
        for (int i = L; i <= jx && ok; i++) {
            IrIns *x = &ir_a[i];
            if (x->vol) ok = 0;
            switch (x->op) {
            case IR_CONST: case IR_MOV: case IR_UN: case IR_EXT: case IR_SETCC: case IR_LABEL: case IR_LOAD: case IR_ADDRSYM: case IR_ADDRSLOT:
            case IR_FCONST: case IR_FMOV: case IR_FLOAD: case IR_I2F: case IR_F2I: case IR_F2F: break;
            case IR_BIN: case IR_FBIN: if (x->sg) ok = 0; break;
            case IR_STORE: case IR_FSTORE: st++; break;
            case IR_JMP: case IR_CJMP: { int t = IR_LP(lpos, x->lab); if (t < L || t > jx || (t == L && i != jx)) ok = 0; break; }
            default: ok = 0;
            }
        }
        if (!ok || !st) continue;
        int at = L, C = -1;
        if (L > 0 && ir_a[L - 1].op == IR_JMP) {
            C = IR_LP(lpos, ir_a[L - 1].lab);
            if (C <= L || C > jx || jx - C > 7) continue;
            at = L - 1;
            for (int i = C + 1; i < jx && ok; i++) { int o = ir_a[i].op; if (o == IR_LABEL || o == IR_JMP || o == IR_CJMP || o == IR_STORE || o == IR_FSTORE) ok = 0; }
        }
        if (!ok || ir_side_entry(L, at, jx, lpos)) continue;
        if (!defs) {
            defs = malloc(sizeof(int) * (size_t)(ir_nv + 1)); di = malloc(sizeof(int) * (size_t)(ir_nv + 1));
            if (!defs || !di) ir_bail();
            for (int v = 0; v < ir_nv; v++) { defs[v] = v < ir_np; di[v] = -1; }
            for (int i = 0; i < ir_n; i++) { IrIns *x = &ir_a[i]; if (x->d >= 0) { defs[x->d]++; di[x->d] = i; } if (x->op == IR_CALL && x->c >= 0) defs[x->c] += 2; }
        }
        for (int i = L; i <= jx; i++) {                 /* what is stored to at a fixed place */
            IrIns *x = &ir_a[i];
            if (x->op == IR_JMP || x->op == IR_CJMP) { int t = IR_LP(lpos, x->lab); if (t > fw) fw = t; }
            if ((x->op != IR_STORE && x->op != IR_FSTORE) || x->a >= 0 || x->c >= 0 || (!x->sym && !x->lab) || (x->sym && x->lab) || (x->op == IR_FSTORE && x->k == 8)) continue;
            int m = 0, w = vn_msize(x);
            while (m < ng && !(g[m].sym == x->sym && g[m].lab == x->lab && g[m].off == x->imm && g[m].w == w)) m++;
            if (m == ng) { if (ng == 8) continue; ng++; memset(&g[m], 0, sizeof g[m]); g[m].sym = x->sym; g[m].lab = x->lab; g[m].off = x->imm; g[m].w = w; g[m].fl = x->op == IR_FSTORE; }
            if (fw <= i) g[m].must = 1;                 /* done in every round: the store after the loop is no new write */
        }
        for (int i = L; i <= jx && ng; i++) {
            IrIns *x = &ir_a[i];
            if (x->op != IR_LOAD && x->op != IR_STORE && x->op != IR_FLOAD && x->op != IR_FSTORE) continue;
            Id *sy = x->sym;
            int lab = x->lab, idx = x->c >= 0, known = 1, w = vn_msize(x);
            i64 off = x->imm;
            if (x->a >= 0) {
                int v = x->a;
                if (sy || lab) known = 0;
                for (int q = 0; q < 4 && known && !sy && !lab; q++) {
                    if (v < ir_np || defs[v] != 1 || di[v] < 0) { known = 0; break; }
                    IrIns *y = &ir_a[di[v]];
                    if (y->op == IR_ADDRSYM) { sy = y->sym; off += y->imm; }
                    else if (y->op == IR_ADDRSLOT) lab = (int)y->imm + 1;
                    else if (y->op == IR_BIN && y->k == B_ADD && y->w == 64 && !y->sg && y->b >= ir_np && defs[y->b] == 1 && di[y->b] >= 0 && ir_a[di[y->b]].op == IR_CONST) { off += ir_a[di[y->b]].imm; v = y->a; }
                    else known = 0;
                }
                if (!sy && !lab) known = 0;
            }
            for (int m = 0; m < ng; m++) {
                Gp *p = &g[m];
                if (!known) { p->bad = 1; continue; }
                if (p->sym != sy || p->lab != lab) continue;
                if (idx) { if (off < p->off + p->w || !gp_nonneg(x->c, defs, di)) p->bad = 1; continue; }
                if (off == p->off && w == p->w && x->a < 0 && (x->op == IR_FLOAD || x->op == IR_FSTORE) == p->fl && !(p->fl && x->k == 8)) continue;
                if (!(off + w <= p->off || p->off + p->w <= off)) p->bad = 1;
            }
        }
        int n = 0;
        for (int m = 0; m < ng; m++) if (!g[m].bad && g[m].must) g[n++] = g[m];
        if (!n) continue;
        int gl = 0, ngd = 0;
        IrIns gd[8];
        if (C >= 0) {                                   /* the test once more in front: a loop that does not run writes nothing */
            int mp[8], mn[8], nm = 0;
            for (int i = C + 1; i <= jx && ok; i++) {
                IrIns x = ir_a[i];
                int *p[OX_MAXOPS], k = ox_ops(&x, p);
                for (int q = 0; q < k; q++) for (int m = nm - 1; m >= 0; m--) if (*p[q] == mp[m]) { *p[q] = mn[m]; break; }
                if (x.d >= 0) {
                    for (int m = jx + 1; m < ir_n && ok; m++) if (ir_reads(&ir_a[m], x.d)) ok = 0;
                    for (int m = 0; m < at && ok; m++) if (ir_reads(&ir_a[m], x.d)) ok = 0;
                    int f = ir_fl[x.d] ? ir_vrf() : ir_vr();
                    mp[nm] = x.d; mn[nm++] = f; x.d = f;
                }
                gd[ngd++] = x;
            }
            if (!ok) continue;
            gl = nl();
            gd[ngd - 1].cc = (u8)cc_inv(gd[ngd - 1].cc); gd[ngd - 1].lab = gl;
        }
        for (int m = 0; m < n; m++) g[m].r = g[m].fl ? ir_vrf() : ir_vr();
        IrIns *t = malloc(sizeof(IrIns) * (size_t)(ir_n + ngd + 2 * n + 2));
        if (!t) ir_bail();
        int w = 0;
        for (int i = 0; i < ir_n; i++) {
            IrIns x = ir_a[i];
            if (i == at) {
                for (int q = 0; q < ngd; q++) t[w++] = gd[q];
                for (int m = 0; m < n; m++) {
                    IrIns y;
                    memset(&y, 0, sizeof y);
                    y.a = y.b = y.c = -1; y.d = g[m].r; y.sym = g[m].sym; y.lab = g[m].lab; y.imm = g[m].off;
                    if (g[m].fl) { y.op = IR_FLOAD; y.w = g[m].w == 4 ? 32 : 0; }
                    else { y.op = IR_LOAD; y.k = (u8)(g[m].w == 8 ? LD_Q : g[m].w == 4 ? LD_D : g[m].w == 2 ? LD_WZ : LD_BZ); }
                    t[w++] = y;
                }
            }
            if (i >= L && i <= jx && x.a < 0 && x.c < 0 && (x.op == IR_LOAD || x.op == IR_STORE || x.op == IR_FLOAD || x.op == IR_FSTORE))
                for (int m = 0; m < n; m++) if (g[m].sym == x.sym && g[m].lab == x.lab && g[m].off == x.imm) {
                    IrIns y;
                    memset(&y, 0, sizeof y);
                    y.b = y.c = -1;
                    if (x.op == IR_STORE || x.op == IR_FSTORE) { y.d = g[m].r; y.a = x.b; } else { y.d = x.d; y.a = g[m].r; }
                    if (g[m].fl) y.op = IR_FMOV;
                    else if (x.op == IR_STORE ? g[m].w == 8 : (x.k == LD_Q || x.k == LD_D || x.k == LD_WZ || x.k == LD_BZ)) { y.op = IR_MOV; }
                    else { y.op = IR_EXT; y.w = (u8)(g[m].w * 8); y.sg = x.op == IR_LOAD; }
                    x = y;
                    break;
                }
            t[w++] = x;
            if (i == jx) {
                for (int m = 0; m < n; m++) {
                    IrIns y;
                    memset(&y, 0, sizeof y);
                    y.a = y.c = y.d = -1; y.b = g[m].r; y.sym = g[m].sym; y.lab = g[m].lab; y.imm = g[m].off;
                    y.op = g[m].fl ? IR_FSTORE : IR_STORE; y.w = (u8)g[m].w;
                    t[w++] = y;
                }
                if (ngd) { IrIns y; memset(&y, 0, sizeof y); y.a = y.b = y.c = y.d = -1; y.op = IR_LABEL; y.lab = gl; t[w++] = y; }
            }
        }
        if (w > ir_cap) { ir_cap = w + 64; ir_a = realloc(ir_a, sizeof(IrIns) * (size_t)ir_cap); if (!ir_a) ir_bail(); }
        memcpy(ir_a, t, sizeof(IrIns) * (size_t)w);
        jx += w - ir_n;                                 /* go on behind the stores; an outer loop comes later */
        ir_n = w; hit = 1;
        free(t); free(lpos); free(defs); free(di);
        lpos = ir_lpos_new(); defs = di = 0;
    }
    free(lpos); free(defs); free(di);
    return hit;
}
/* ---- a short loop with a known number of rounds becomes straight code ---- */
static int ir_unroll1(void) {
    int n = ir_n, nv = ir_nv, *lpos = ir_lpos_new(), done = 0, *defs = 0, *di = 0, *fu = 0, *lu = 0;
    for (int jx = 1; jx < n && !done; jx++) {
        IrIns *j = &ir_a[jx];
        if (j->op != IR_CJMP || j->w < 32) continue;
        int L = IR_LP(lpos, j->lab);
        if (L < 1 || L >= jx || jx - L > 90 || ir_a[L - 1].op != IR_JMP) continue;
        int C = IR_LP(lpos, ir_a[L - 1].lab);                /* the entry jumps to the test */
        if (C <= L || C >= jx) continue;
        if (!defs) {
            defs = calloc((size_t)nv, sizeof(int)); di = malloc(sizeof(int) * (size_t)nv); fu = malloc(sizeof(int) * (size_t)nv); lu = malloc(sizeof(int) * (size_t)nv);
            if (!defs || !di || !fu || !lu) ir_bail();
            for (int v = 0; v < nv; v++) { di[v] = -1; fu[v] = n; lu[v] = -1; }
            for (int v = 0; v < ir_np; v++) defs[v]++;
            for (int i = 0; i < n; i++) {
                IrIns *x = &ir_a[i];
                int *p[OX_MAXOPS], k = ox_ops(x, p);
                for (int q = 0; q < k; q++) { if (fu[*p[q]] > i) fu[*p[q]] = i; lu[*p[q]] = i; }
                if (x->d >= 0) { defs[x->d]++; di[x->d] = i; }
                if (x->op == IR_CALL && x->c >= 0) { defs[x->c]++; di[x->c] = i; }
            }
        }
        int iv = j->a, lim = j->b, cc = j->cc, w = j->w, ok = 1, st = -1;
        if (iv < ir_np || lim < ir_np || defs[lim] != 1 || di[lim] < 0 || ir_a[di[lim]].op != IR_CONST || defs[iv] < 2) continue;
        i64 N = ir_a[di[lim]].imm, v0 = 0, step = 0;
        /* the counter: one constant step in the loop, outside every branch, and a constant right before the loop */
        for (int i = L + 1; i < jx && ok; i++) {
            IrIns *x = &ir_a[i];
            if (x->op == IR_JTAB || x->op == IR_RET || x->op == IR_CALL) ok = 0;
            if ((x->op == IR_JMP || x->op == IR_CJMP) && IR_LP(lpos, x->lab) >= 0 && IR_LP(lpos, x->lab) <= i) ok = 0;       /* an inner loop */
            if ((x->op == IR_JMP || x->op == IR_CJMP) && IR_LP(lpos, x->lab) > i && st >= 0 && i < st) ok = 0;
            if (x->d == iv) { if (st >= 0) ok = 0; st = i; }
        }
        if (!ok || st < 0) continue;
        {
            IrIns *x = &ir_a[st];
            if (x->op == IR_MOV && x->a >= ir_np && defs[x->a] == 1 && di[x->a] > L && di[x->a] < st) x = &ir_a[di[x->a]];
            if (x->op != IR_BIN || x->k != B_ADD || x->a != iv || x->sg == 2 || x->w != w || x->b < ir_np || defs[x->b] != 1 || di[x->b] < 0 || ir_a[di[x->b]].op != IR_CONST) continue;
            step = ir_a[di[x->b]].imm;
        }
        for (int i = L + 1; i < jx && ok; i++) {              /* no jump may pass over the step */
            IrIns *x = &ir_a[i];
            if ((x->op == IR_JMP || x->op == IR_CJMP) && i < st) { int t = IR_LP(lpos, x->lab); if (t > st && t <= jx) ok = 0; }
        }
        for (int i = 0; i < n && ok; i++) {                   /* nobody else jumps into the loop */
            IrIns *x = &ir_a[i];
            if (i >= L - 1 && i <= jx) continue;
            if (x->op == IR_JMP || x->op == IR_CJMP) { int t = IR_LP(lpos, x->lab); if (t >= L && t <= jx) ok = 0; }
            if (x->op == IR_JTAB) { for (int q = 0; q < x->ntab; q++) { int t = IR_LP(lpos, x->args[q]); if (t >= L && t <= jx) ok = 0; } int t = IR_LP(lpos, x->lab); if (t >= L && t <= jx) ok = 0; }
        }
        for (int i = L + 1; i < jx && ok; i++) if ((ir_a[i].op == IR_JMP || ir_a[i].op == IR_CJMP) && ir_a[i].lab == j->lab) ok = 0;
        if (!ok) continue;
        int f = -1;
        for (int i = L - 2; i >= 0 && f < 0; i--) { int o = ir_a[i].op; if (o == IR_LABEL || o == IR_JMP || o == IR_JTAB || o == IR_RET) break; if (ir_a[i].d == iv) f = i; }
        if (f < 0) continue;
        if (ir_a[f].op == IR_CONST) v0 = ir_a[f].imm;
        else if (ir_a[f].op == IR_MOV && defs[ir_a[f].a] == 1 && ir_a[f].a >= ir_np && di[ir_a[f].a] >= 0 && ir_a[di[ir_a[f].a]].op == IR_CONST) v0 = ir_a[di[ir_a[f].a]].imm;
        else continue;
        int T = 0;
        i64 x = v0;
        while (T <= 16 && vn_cctest(cc, w, x, N) == 1) { x += step; if (w == 32) x = (int)x; T++; }
        int len = jx - L - 1;
        for (int i = L + 1; i < jx; i++) if (ir_a[i].op == IR_LABEL || ir_a[i].op == IR_CONST) len--;
        if (T < 1 || T > 16 || T * len > (lpcc_opt >= 2 ? 200 : 120)) continue;
        /* the copies */
        vo_n = 0;
        for (int i = 0; i < L - 1; i++) vo_put(&ir_a[i]);
        for (int i = C + 1; i < jx; i++) vo_put(&ir_a[i]);
        int nl0 = 0, *lm = malloc(sizeof(int) * (size_t)(ir_lcnt + 1)), *vm = malloc(sizeof(int) * (size_t)nv);
        if (!lm || !vm) ir_bail();
        for (int v = 0; v < nv; v++) vm[v] = -1;
        (void)nl0;
        for (int t = 0; t < T; t++) {
            for (int i = L + 1; i < jx; i++) {
                if (ir_a[i].op == IR_LABEL && ir_a[i].lab >= ir_lb && ir_a[i].lab < ir_lb + ir_lcnt) lm[ir_a[i].lab - ir_lb] = nl();
                int d = ir_a[i].d;
                /* a value that lives inside one round gets a register of its own in every copy */
                if (d >= ir_np && defs[d] == 1 && ir_a[i].op != IR_CONST && fu[d] > i && lu[d] < jx) vm[d] = ir_fl[d] ? ir_vrf() : ir_vr();
            }
            for (int i = L + 1; i < jx; i++) {
                IrIns y = ir_a[i];
                int *p[OX_MAXOPS], k = ox_ops(&y, p);
                for (int q = 0; q < k; q++) if (vm[*p[q]] >= 0) *p[q] = vm[*p[q]];
                if (y.d >= 0 && vm[y.d] >= 0) y.d = vm[y.d];
                if (y.op == IR_LABEL || y.op == IR_JMP || y.op == IR_CJMP) { int q = IR_LP(lpos, y.lab); if (q > L && q < jx) y.lab = lm[y.lab - ir_lb]; }
                vo_put(&y);
            }
        }
        for (int i = jx + 1; i < n; i++) vo_put(&ir_a[i]);
        free(lm); free(vm);
        vo_swap();
        done = 1;
    }
    free(lpos); free(defs); free(di); free(fu); free(lu);
    return done;
}

/* ---- scalar replacement: a frame slot that is only read and written at constant offsets becomes virtual registers ----
 * The pieces ("atoms") of a slot are the smallest accesses made to it. An 8-byte access may cover two 4-byte atoms (the ABI passes two floats or ints in one
 * register); any other overlap keeps the slot in memory. Copies between slots give both the same atoms. */
#define SR_MAX 128
typedef struct { u8 cand, acc[SR_MAX + 8], fk[SR_MAX + 8], at[SR_MAX + 8], fl[SR_MAX + 8], wr[SR_MAX + 8], direct; int v[SR_MAX + 8]; } Sr;
static Sr *sr_a;
static int sr_ref(const IrIns *x, int v, int *slot, i64 *off) {        /* the slot and offset an operand of a memory instruction refers to */
    Id *sy = 0;
    int sl = 0;
    if (v < 0 || ir_fl[v] || !vn_origin(v, &sl, &sy, off, 0) || !sl) return 0;
    *slot = sl - 1;
    (void)x;
    return 1;
}
static int sr_mem(const IrIns *x, int *slot, i64 *off) {
    if (x->lab) { *slot = x->lab - 1; *off = x->imm; return x->a < 0 && x->c < 0 ? 1 : -1; }
    if (x->sym || !sr_ref(x, x->a, slot, off)) return 0;
    *off += x->imm;
    return x->c < 0 ? 1 : -1;
}
static IrIns *sr_op(int op, int d, int a, int b) { IrIns y; memset(&y, 0, sizeof y); y.op = (u8)op; y.d = d; y.a = a; y.b = b; y.c = -1; return vo_put(&y); }
static int sr_const(i64 v) { int d = ir_vr(); sr_op(IR_CONST, d, -1, -1)->imm = v; return d; }
static int sr_tofl(int v, int sz) { if (ir_fl[v]) return v; int d = ir_vrf(); sr_op(IR_XBIT, d, v, -1)->w = (u8)(sz * 8); return d; }
static int sr_toint(int v, int sz) { if (!ir_fl[v]) return v; int d = ir_vr(); IrIns *y = sr_op(IR_XBIT, d, v, -1); y->w = (u8)(sz * 8); y->k = 1; return d; }
static void sr_set(Sr *s, int o, int v) {              /* atom o = the value in v (int or float register) */
    int t = s->v[o];
    if (s->fl[o]) { v = sr_tofl(v, s->at[o]); sr_op(IR_FMOV, t, v, -1); }
    else { v = sr_toint(v, s->at[o]); sr_op(IR_MOV, t, v, -1); }
}
static void sr_load(Sr *s, const IrIns *x, int o, int sz) {
    int fl = x->op == IR_FLOAD, t = s->v[o];
    if (s->at[o] == sz) {
        if (fl) { sr_op(IR_FMOV, x->d, sr_tofl(t, sz), -1); return; }
        if (s->fl[o]) t = sr_toint(t, sz);
        if (sz == 8) { sr_op(IR_MOV, x->d, t, -1); return; }
        IrIns *y = sr_op(IR_EXT, x->d, t, -1);
        y->w = (u8)(sz * 8); y->sg = x->k == LD_BS || x->k == LD_WS || x->k == LD_SD;
        return;
    }
    int u = s->v[o + 4];                                /* two halves */
    if (fl) {
        int lo = sr_tofl(t, 4);
        if (!s->wr[o + 4]) { sr_op(IR_FMOV, x->d, lo, -1); return; }
        int hi = sr_tofl(u, 4);
        sr_op(IR_FPACK, x->d, lo, hi);
        return;
    }
    if (s->fl[o] && s->fl[o + 4] && s->wr[o + 4]) { int p = ir_vrf(); sr_op(IR_FPACK, p, t, u); IrIns *y = sr_op(IR_XBIT, x->d, p, -1); y->w = 64; y->k = 1; return; }
    int lo = sr_toint(t, 4), le = ir_vr();
    IrIns *y = sr_op(IR_EXT, s->wr[o + 4] ? le : x->d, lo, -1);
    y->w = 32;
    if (!s->wr[o + 4]) return;
    int hi = sr_toint(u, 4), hs = ir_vr(), k = sr_const(32);
    y = sr_op(IR_BIN, hs, hi, k); y->k = B_SHL; y->w = 64;
    y = sr_op(IR_BIN, x->d, le, hs); y->k = B_OR; y->w = 64;
}
static void sr_store(Sr *s, const IrIns *x, int o, int sz) {
    int v = x->b;
    if (s->at[o] == sz) { sr_set(s, o, v); return; }
    if (ir_fl[v]) {
        int lo = ir_vrf(), hi = ir_vrf();
        sr_op(IR_FHI, lo, v, -1)->k = 1; sr_op(IR_FHI, hi, v, -1);
        sr_set(s, o, lo); sr_set(s, o + 4, hi);
        return;
    }
    int hi = ir_vr(), k = sr_const(32);
    IrIns *y = sr_op(IR_BIN, hi, v, k); y->k = B_SHR; y->w = 64;
    sr_set(s, o, v); sr_set(s, o + 4, hi);
}
static void sr_atom_mem(Sr *s, int o, int store, int a, int lab, i64 off) {      /* one atom to or from memory */
    int sz = s->at[o], v = s->v[o];
    IrIns *y;
    if (store) { y = sr_op(s->fl[o] ? IR_FSTORE : IR_STORE, -1, a, v); y->w = (u8)sz; }
    else if (s->fl[o]) { y = sr_op(IR_FLOAD, v, a, -1); y->w = sz == 4 ? 32 : 0; }
    else { y = sr_op(IR_LOAD, v, a, -1); y->k = (u8)(sz == 8 ? LD_Q : sz == 4 ? LD_D : sz == 2 ? LD_WZ : LD_BZ); }
    y->lab = lab; y->imm = off;
}
static int ir_sroa(void) {
    if (!ir_nslots) return 0;
    int any = 0;
    for (int s = 0; s < ir_nslots; s++) if (!ir_slots[s].fixed && ir_slots[s].size <= SR_MAX) any = 1;
    if (!any) return 0;
    if (!vt_esc) { vt_esc = malloc(IR_MAXSL + 8); if (!vt_esc) ir_bail(); }
    vn_grow();
    vn_reset();
    for (int v = 0; v < ir_np && v < ir_nv; v++) vt_defs[v]++;
    for (int i = 0; i < ir_n; i++) { IrIns *x = &ir_a[i]; if (x->d >= 0) { vt_defs[x->d]++; vt_di[x->d] = i; } if (x->op == IR_CALL && x->c >= 0) vt_defs[x->c] += 2; }
    vn_escapes();
    if (!sr_a) { sr_a = malloc(sizeof(Sr) * (IR_MAXSL + 8)); if (!sr_a) ir_bail(); }
    int ns = ir_nslots;
    for (int s = 0; s < ns; s++) { sr_a[s].cand = 0; if (!ir_slots[s].fixed && ir_slots[s].size <= SR_MAX && !vt_esc[s]) { memset(&sr_a[s], 0, sizeof(Sr)); sr_a[s].cand = 1; } }
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        int sl; i64 o;
        if (x->op == IR_LOAD || x->op == IR_STORE || x->op == IR_FLOAD || x->op == IR_FSTORE) {
            int m = sr_mem(x, &sl, &o), sz = vn_msize(x), f = x->op == IR_FLOAD || x->op == IR_FSTORE;
            if (m == 0) continue;
            Sr *s = &sr_a[sl];
            if (m < 0 || o < 0 || o + sz > SR_MAX || sz > 8 || x->k == 8 && f || x->vol) { s->cand = 0; continue; }
            if (!s->cand) continue;
            s->acc[o] |= (u8)sz; s->direct = 1;
            if (f) s->fk[o] |= (u8)sz;
            if (x->op == IR_STORE || x->op == IR_FSTORE) for (int q = 0; q < sz; q++) s->wr[o + q] = 1;
        } else if (x->op == IR_COPY) {
            if (x->vol) { if (sr_ref(x, x->a, &sl, &o)) sr_a[sl].cand = 0; if (x->k != 1 && sr_ref(x, x->b, &sl, &o)) sr_a[sl].cand = 0; continue; }
            if (sr_ref(x, x->a, &sl, &o)) { if (o < 0 || o + x->imm > SR_MAX || x->imm > 64) sr_a[sl].cand = 0; else if (sr_a[sl].cand) for (int q = 0; q < x->imm; q++) sr_a[sl].wr[o + q] = 1; }
            if (x->k != 1 && sr_ref(x, x->b, &sl, &o) && (o < 0 || o + x->imm > SR_MAX || x->imm > 64)) sr_a[sl].cand = 0;
        } else if (x->op == IR_FBIN && x->sg && x->lab) sr_a[x->lab - 1].cand = 0;
    }
    /* the copied parts of two slots get the same pieces */
    for (int again = 1, t = 0; again && t < 6; t++) {
        again = 0;
        for (int i = 0; i < ir_n; i++) {
            IrIns *x = &ir_a[i];
            int d, s; i64 od, os;
            if (x->op != IR_COPY || x->k == 1 || !sr_ref(x, x->a, &d, &od) || !sr_ref(x, x->b, &s, &os) || !sr_a[d].cand || !sr_a[s].cand || d == s) continue;
            Sr *p = &sr_a[d], *q = &sr_a[s];
            for (int k = 0; k < x->imm; k++) {
                int u = p->acc[od + k] | q->acc[os + k], f = p->fk[od + k] | q->fk[os + k];
                if (u != p->acc[od + k] || u != q->acc[os + k] || f != p->fk[od + k] || f != q->fk[os + k]) { p->acc[od + k] = q->acc[os + k] = (u8)u; p->fk[od + k] = q->fk[os + k] = (u8)f; again = 1; }
            }
            if (p->direct != q->direct) p->direct = q->direct = 1, again = 1;
        }
    }
    /* pieces */
    for (int sl = 0; sl < ns; sl++) {
        Sr *s = &sr_a[sl];
        if (!s->cand) continue;
        if (!s->direct) { s->cand = 0; continue; }
        int end = ir_slots[sl].size, cnt = 0;
        for (int o = 0; o < SR_MAX; o++) for (int z = 8; z; z >>= 1) if ((s->acc[o] & z) && o + z > end) end = o + z;
        for (int o = 0; o < end && s->cand;) {
            int nx = o + 1, sz = 0;
            while (nx < end && !s->acc[nx]) nx++;
            for (int z = 1; z <= 8 && !sz; z <<= 1) if (s->acc[o] & z) sz = z;
            if (!sz) { sz = 8; while (sz > 1 && (o + sz > nx || o & (sz - 1))) sz >>= 1; }
            else if (o + sz > nx) { if (sz == 8 && nx == o + 4) sz = 4; else { s->cand = 0; break; } }
            s->at[o] = (u8)sz; s->fl[o] = (s->fk[o] & sz) != 0 || (sz == 4 && (s->fk[o] & 8)) || (sz == 4 && o >= 4 && !s->acc[o] && (s->fk[o - 4] & 8));
            o += sz;
            if (++cnt > 16) s->cand = 0;
        }
        for (int o = 0; o < end && s->cand; o++) for (int z = 1; z <= 8; z <<= 1) if (s->acc[o] & z) {
            if (s->at[o] == z || (z == 8 && s->at[o] == 4 && s->at[o + 4] == 4)) continue;
            s->cand = 0;
        }
    }
    /* every copy must cover whole pieces, and the same ones on both sides */
    for (int again = 1; again;) {
        again = 0;
        for (int i = 0; i < ir_n; i++) {
            IrIns *x = &ir_a[i];
            if (x->op != IR_COPY) continue;
            int d = -1, s = -1; i64 od = 0, os = 0;
            if (!sr_ref(x, x->a, &d, &od) || !sr_a[d].cand) d = -1;
            if (x->k == 1 || !sr_ref(x, x->b, &s, &os) || !sr_a[s].cand) s = -1;
            for (int side = 0; side < 2; side++) {
                int w = side ? s : d; i64 o = side ? os : od, e = o + x->imm;
                if (w < 0) continue;
                while (o < e && sr_a[w].at[o]) o += sr_a[w].at[o];
                if (o != e) { sr_a[w].cand = 0; again = 1; }
            }
            if (d >= 0 && s >= 0 && sr_a[d].cand && sr_a[s].cand) for (int k = 0; k < x->imm; k++) if (sr_a[d].at[od + k] != sr_a[s].at[os + k]) { sr_a[d].cand = 0; again = 1; break; }
        }
    }
    any = 0;
    for (int sl = 0; sl < ns; sl++) if (sr_a[sl].cand) { any = 1; Sr *s = &sr_a[sl]; for (int o = 0; o < SR_MAX; o++) if (s->at[o]) s->v[o] = s->fl[o] ? ir_vrf() : ir_vr(); }
    if (!any) return 0;
    vn_grow();
    vo_n = 0;
    for (int i = 0; i < ir_n; i++) {
        IrIns y = ir_a[i], *x = &y;
        int sl; i64 o;
        if (x->op == IR_LOAD || x->op == IR_STORE || x->op == IR_FLOAD || x->op == IR_FSTORE) {
            if (sr_mem(x, &sl, &o) == 1 && sr_a[sl].cand) {
                if (x->op == IR_LOAD || x->op == IR_FLOAD) sr_load(&sr_a[sl], x, (int)o, vn_msize(x)); else sr_store(&sr_a[sl], x, (int)o, vn_msize(x));
                continue;
            }
        } else if (x->op == IR_COPY) {
            int d = -1, s = -1; i64 od = 0, os = 0;
            if (!sr_ref(x, x->a, &d, &od) || !sr_a[d].cand) d = -1;
            if (x->k == 1 || !sr_ref(x, x->b, &s, &os) || !sr_a[s].cand) s = -1;
            if (d >= 0 && x->k == 1) {
                int z = -1, fz = -1;
                for (int k = 0; k < x->imm; k += sr_a[d].at[od + k]) {
                    if (sr_a[d].fl[od + k]) { if (fz < 0) { fz = ir_vrf(); sr_op(IR_FCONST, fz, -1, -1); } sr_op(IR_FMOV, sr_a[d].v[od + k], fz, -1); }
                    else { if (z < 0) z = sr_const(0); sr_op(IR_MOV, sr_a[d].v[od + k], z, -1); }
                }
                continue;
            }
            if (d >= 0 && s >= 0) { if (d != s) for (int k = 0; k < x->imm; k += sr_a[d].at[od + k]) sr_set(&sr_a[d], (int)od + k, sr_a[s].v[os + k]); continue; }
            if (d >= 0) { for (int k = 0; k < x->imm; k += sr_a[d].at[od + k]) sr_atom_mem(&sr_a[d], (int)od + k, 0, x->b, 0, k); continue; }
            if (s >= 0) { for (int k = 0; k < x->imm; k += sr_a[s].at[os + k]) sr_atom_mem(&sr_a[s], (int)os + k, 1, x->a, 0, k); continue; }
        }
        vo_put(x);
    }
    vo_swap();
    return 1;
}
static void ir_slot_trim(void) {        /* slots nobody mentions any more take no frame space */
    int any = 0;
    if (!ir_nslots) return;
    static u8 used[IR_MAXSL + 8];
    memset(used, 0, sizeof used);
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        if (x->op == IR_ADDRSLOT) used[x->imm] = 1;
        else if (x->lab && (x->op == IR_LOAD || x->op == IR_STORE || x->op == IR_FLOAD || x->op == IR_FSTORE || x->op == IR_RMW || ((x->op == IR_FBIN || x->op == IR_BIN) && x->sg == 1))) used[x->lab - 1] = 1;
        else if ((x->op == IR_CJMP || x->op == IR_SETCC) && x->sg == 1 && x->ntab >> 4) used[(x->ntab >> 4) - 1] = 1;
    }
    for (int s = 0; s < ir_nslots; s++) if (used[s]) any = 1; else if (!ir_slots[s].fixed) { ir_slots[s].size = 0; ir_slots[s].al = 1; }
    if (!any) ir_nslots = 0;
}

/* ---- right before register allocation: branches over cheap code become conditional moves, loads and stores become memory operands ----
 * IR_SEL: if (a cc b) d = c (d is read as well).  sg = 1 on BIN: d = a op [b + c<<cc + imm / sym / slot lab].  sg = 1 on CJMP and SETCC: [a + c<<(ntab & 15) + imm / sym / slot
 * ntab >> 4] is compared with b, w = 8 for a byte.  IR_RMW: [the operand of a STORE] op= b. */
static int *lt_use, *lt_def, *lt_di; static int lt_cap;
static void lt_count(void) {
    if (ir_nv > lt_cap) { lt_cap = ir_nv * 2; lt_use = realloc(lt_use, sizeof(int) * (size_t)lt_cap); lt_def = realloc(lt_def, sizeof(int) * (size_t)lt_cap); lt_di = realloc(lt_di, sizeof(int) * (size_t)lt_cap); if (!lt_use || !lt_def || !lt_di) ir_bail(); }
    memset(lt_use, 0, sizeof(int) * (size_t)ir_nv); memset(lt_def, 0, sizeof(int) * (size_t)ir_nv);
    for (int v = 0; v < ir_np && v < ir_nv; v++) lt_def[v]++;
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        ir_count_uses(x, lt_use);
        if (x->d >= 0) { lt_def[x->d]++; lt_di[x->d] = i; }
        if (x->op == IR_CALL && x->c >= 0) lt_def[x->c] += 2;
    }
}
static void lt_del(int i) { ir_a[i].op = IR_JMP; ir_a[i].lab = -1; ir_a[i].d = ir_a[i].a = ir_a[i].b = ir_a[i].c = -1; }
static void lt_pack(void) { int j = 0; for (int i = 0; i < ir_n; i++) { if (ir_a[i].op == IR_JMP && ir_a[i].lab == -1) continue; ir_a[j++] = ir_a[i]; } ir_n = j; }
/* the arm [lo, hi): only cheap instructions without effects; the registers it sets that are read outside it go to res[] */
static int ic_arm(int lo, int hi, int *res, int max, int *cost) {
    int nr = 0;
    for (int i = lo; i < hi; i++) {
        IrIns *x = &ir_a[i];
        if (x->d < 0 || ir_fl[x->d]) return -1;
        if (x->op == IR_MOV || x->op == IR_CONST) {}
        else if (x->op == IR_EXT || x->op == IR_SEL || x->op == IR_ADDRSLOT || x->op == IR_ADDRSYM || (x->op == IR_SETCC && x->w > 1) || (x->op == IR_BIN && x->sg == 0 && (x->k <= B_XOR || x->k == B_SHL || x->k == B_SHR || x->k == B_SAR) && x->k != B_DIV && x->k != B_MUL)) ++*cost;
        else return -1;
        int in = 0, id = 0;
        if (x->d >= ir_np) for (int m = lo; m < hi; m++) { int *p[OX_MAXOPS], k = ox_ops(&ir_a[m], p); for (int q = 0; q < k; q++) if (*p[q] == x->d) in++; if (ir_a[m].d == x->d) id++; }
        if (id == lt_def[x->d] && in == lt_use[x->d]) {                   /* a temporary of the arm, unless the arm reads what an earlier round left in it */
            int first = lo;
            while (ir_a[first].d != x->d) first++;
            if (!ir_reads(&ir_a[first], x->d)) { int e = 0; for (int m = lo; m < first; m++) e += ir_reads(&ir_a[m], x->d); if (!e) continue; }
        }
        int f = 0;
        for (int q = 0; q < nr; q++) if (res[q] == x->d) f = 1;
        if (f) continue;
        if (nr == max) return -1;
        res[nr++] = x->d;
    }
    return nr;
}
static int ic_put(int lo, int hi, int r) {      /* copy the arm with r renamed; the register that holds its result */
    if (hi == lo + 1 && ir_a[lo].op == IR_MOV && ir_a[lo].d == r) return ir_a[lo].a;
    int t = -1, set = 0;
    for (int i = lo; i < hi; i++) {
        IrIns y = ir_a[i];
        int *p[OX_MAXOPS], k = ox_ops(&y, p), rd = 0;
        for (int q = 0; q < k; q++) if (*p[q] == r && p[q] != &y.d) rd = 1; else if (*p[q] == r && y.op == IR_SEL && !set) rd = 1;
        if (t < 0) t = ir_vr();
        if (rd && !set) { sr_op(IR_MOV, t, r, -1); set = 1; }
        if (set) for (int q = 0; q < k; q++) if (*p[q] == r) *p[q] = t;
        if (y.d == r) { y.d = t; set = 1; }
        vo_put(&y);
    }
    return t;
}
static int ic_const(int lo, int hi, int r, i64 *v) {        /* the arm only sets r to a constant */
    int f = 0;
    for (int i = lo; i < hi; i++) {
        IrIns *x = &ir_a[i];
        if (x->op == IR_CONST && x->d == r) { *v = x->imm; f = 1; }
        else if (x->op == IR_MOV && x->d == r && x->a >= ir_np && lt_def[x->a] == 1 && lt_di[x->a] >= 0 && ir_a[lt_di[x->a]].op == IR_CONST) { *v = ir_a[lt_di[x->a]].imm; f = 1; }
        else return 0;
    }
    return f;
}
static void ic_sel(int d, int cc, int a, int b, int w, int v) { if (v == d) return; IrIns *y = sr_op(IR_SEL, d, a, b); y->c = v; y->cc = (u8)cc; y->w = (u8)w; }
static int ir_ifconv(void) {
    int hit = 0, nlab = labpos.n - ir_lab0, *ref = 0;
    ref = calloc((size_t)nlab + 1, sizeof(int));
    if (!ref) ir_bail();
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        if ((x->op == IR_JMP || x->op == IR_CJMP || x->op == IR_JTAB) && x->lab >= ir_lab0) ref[x->lab - ir_lab0]++;
        if (x->op == IR_JTAB) for (int q = 0; q < x->ntab; q++) if (x->args[q] >= ir_lab0) ref[x->args[q] - ir_lab0]++;
    }
    int n0 = 0;
    for (int i = 0; i < ir_n; i++) { if (ir_a[i].op == IR_LABEL && ir_a[i].lab >= ir_lab0 && !ref[ir_a[i].lab - ir_lab0]) continue; ir_a[n0++] = ir_a[i]; }       /* the last round left labels nobody needs */
    ir_n = n0;
    lt_count();
    vo_n = 0;
    for (int i = 0; i < n0; i++) {
        IrIns *j = &ir_a[i];
        if (j->op == IR_CJMP && j->sg != 1 && !(j->w <= 1 && (j->cc == CC_E || j->cc == CC_NE)) && j->a < lt_cap) {
            int k = i + 1, cost = 0, r[2], nr, L = j->lab, inv = cc_inv(j->cc);
            while (k < n0 && k < i + 8 && ir_a[k].op != IR_LABEL && ir_a[k].op != IR_JMP && ir_a[k].op != IR_CJMP) k++;
            if (k < n0 && k > i + 1 && ir_a[k].op == IR_LABEL && ir_a[k].lab == L) {                 /* if (c) { cheap } */
                nr = ic_arm(i + 1, k, r, 2, &cost);
                int clash = 0;
                for (int q = 0; q < nr; q++) if (r[q] == j->a || r[q] == j->b) clash++;
                if (nr == 1 && cost <= 2) {
                    int t = ic_put(i + 1, k, r[0]);
                    ic_sel(r[0], inv, j->a, j->b, j->w, t);
                    i = k - 1; hit = 1;
                    continue;
                }
                if (nr == 2 && cost == 0 && clash < 2 && k == i + 3 && ir_a[i + 1].op == IR_MOV && ir_a[i + 2].op == IR_MOV && ir_a[i + 2].a != ir_a[i + 1].d && ir_a[i + 1].a != ir_a[i + 2].d) {
                    int f = ir_a[i + 1].d == j->a || ir_a[i + 1].d == j->b;
                    for (int q = 0; q < 2; q++) { IrIns *m = &ir_a[i + 1 + (q ^ f)]; ic_sel(m->d, inv, j->a, j->b, j->w, m->a); }
                    i = k - 1; hit = 1;
                    continue;
                }
            } else if (k + 1 < n0 && k > i + 1 && ir_a[k].op == IR_JMP && ir_a[k + 1].op == IR_LABEL && ir_a[k + 1].lab == L && ref[L - ir_lab0] == 1) {     /* c ? cheap : cheap */
                int e = k + 2;
                while (e < n0 && e < k + 10 && ir_a[e].op != IR_LABEL && ir_a[e].op != IR_JMP && ir_a[e].op != IR_CJMP) e++;
                if (e < n0 && e > k + 2 && ir_a[e].op == IR_LABEL && ir_a[e].lab == ir_a[k].lab) {
                    IrIns *l1 = &ir_a[i + 1], *l2 = &ir_a[k + 2];
                    int mv = k == i + 3 && e == k + 4 && l1[1].op == IR_MOV && l2[1].op == IR_MOV && l1[1].a == l1->d && l2[1].a == l2->d && l1[1].d == l2[1].d;      /* the loads go through a register of their own */
                    if (mv && !(l1->d < lt_cap && l2->d < lt_cap && lt_use[l1->d] == (l1->d == l2->d ? 2 : 1) && lt_use[l2->d] == (l1->d == l2->d ? 2 : 1))) mv = 0;
                    if ((mv || (k == i + 2 && e == k + 3 && l1->d == l2->d)) && l1->op == IR_LOAD && l2->op == IR_LOAD && !l1->vol && !l2->vol && l1->a >= 0 && l1->a == l2->a && l1->c < 0 && l2->c < 0 && l1->sym == l2->sym && l1->lab == l2->lab && l1->w == l2->w
                        && l1->k == l2->k && l1->sg == l2->sg && !(vt_xm & 65536)) {      /* c ? p->x : p->y: one load, the condition picks the offset */
                        i64 df = l2->imm - l1->imm;
                        i64 ad = df < 0 ? -df : df;
                        if (ad == 1 || ad == 2 || ad == 4 || ad == 8) {
                            int t = ir_vr(), d = mv ? l1[1].d : l1->d;
                            IrIns y = df > 0 ? *l1 : *l2;
                            IrIns *q = sr_op(IR_SETCC, t, j->a, j->b); q->cc = (u8)(df > 0 ? j->cc : inv); q->w = j->w;
                            y.d = d; y.c = t; y.cc = (u8)(ad == 8 ? 3 : ad >> 1);
                            vo_put(&y);
                            i = e - 1; hit = 1;
                            continue;
                        }
                    }
                    int r2[2], n1 = ic_arm(i + 1, k, r, 1, &cost), n2 = n1 == 1 ? ic_arm(k + 2, e, r2, 1, &cost) : -1;
                    i64 c1, c2;
                    if (n1 == 1 && n2 == 1 && r[0] == r2[0]) {
                        if (ic_const(i + 1, k, r[0], &c1) && ic_const(k + 2, e, r[0], &c2) && ((c1 == 1 && c2 == 0) || (c1 == 0 && c2 == 1))) {
                            IrIns *y = sr_op(IR_SETCC, r[0], j->a, j->b); y->cc = (u8)(c1 ? inv : j->cc); y->w = j->w;
                            i = e - 1; hit = 1;
                            continue;
                        }
                        if (cost <= 3 && r[0] != j->a && r[0] != j->b) {
                            int ta = ic_put(i + 1, k, r[0]), tb = ic_put(k + 2, e, r[0]);
                            if (ta == r[0]) { ic_sel(r[0], j->cc, j->a, j->b, j->w, tb); }
                            else { if (tb != r[0]) sr_op(IR_MOV, r[0], tb, -1); ic_sel(r[0], inv, j->a, j->b, j->w, ta); }
                            i = e - 1; hit = 1;
                            continue;
                        }
                    }
                }
            }
        }
        vo_put(j);
    }
    free(ref);
    if (!hit) return 0;
    vo_swap();
    return 1;
}
static int lt_clear(int from, int to, const IrIns *l, int stores) {     /* the memory operand of l means the same at `to` as at `from` */
    if (to - from > 40 || l->vol) return 0;
    for (int m = from + 1; m < to; m++) {
        IrIns *y = &ir_a[m];
        int o = y->op;
        if (o == IR_LABEL || o == IR_JMP || o == IR_CJMP || o == IR_JTAB || o == IR_CALL || o == IR_RET) return 0;
        if (stores && (o == IR_STORE || o == IR_FSTORE || o == IR_COPY || o == IR_RMW)) return 0;
        if (y->d >= 0 && (y->d == l->a || y->d == l->c)) return 0;
    }
    return 1;
}
static void ir_fuse(void) {
    lt_count();
    int hit = 0;
    static const u8 sw[16] = {0, 0, CC_A, CC_BE, CC_E, CC_NE, CC_AE, CC_B, 0, 0, 0, 0, CC_G, CC_LE, CC_GE, CC_L};
#define LT_ONE(v) ((v) >= ir_np && lt_def[v] == 1 && lt_use[v] == 1)
    for (int i = 0; i < ir_n; i++) {            /* [m] op= x */
        IrIns *s = &ir_a[i];
        if (s->op != IR_STORE || s->w < 4 || !LT_ONE(s->b)) continue;
        int bi = lt_di[s->b];
        IrIns *b = &ir_a[bi];
        if (bi >= i || i - bi > 20 || b->op != IR_BIN || b->sg || b->w != s->w * 8 || !(b->k == B_ADD || b->k == B_SUB || b->k == B_AND || b->k == B_OR || b->k == B_XOR) || b->a == b->b) continue;
        for (int side = 0; side < (b->k == B_SUB ? 1 : 2); side++) {
            int t = side ? b->b : b->a, x = side ? b->a : b->b;
            if (!LT_ONE(t)) continue;
            int li = lt_di[t];
            IrIns *l = &ir_a[li];
            if (li >= bi || l->op != IR_LOAD || vn_msize(l) != s->w || l->a != s->a || l->c != s->c || (l->c >= 0 && l->cc != s->cc) || l->imm != s->imm || l->sym != s->sym || l->lab != s->lab || !lt_clear(li, i, l, 1)) continue;
            int ok = 1;
            for (int m = bi + 1; m < i; m++) if (ir_a[m].d == x) ok = 0;
            if (!ok) continue;
            s->op = IR_RMW; s->k = b->k; s->w = b->w; s->b = x;
            lt_del(li); lt_del(bi); lt_use[t] = 0; hit = 1;
            break;
        }
    }
    for (int i = 0; i < ir_n; i++) {            /* x op [m], [m] cmp x */
        IrIns *x = &ir_a[i];
        if (x->sg) continue;
        if (x->op == IR_BIN && (x->w == 32 || x->w == 64) && (x->k == B_ADD || x->k == B_SUB || x->k == B_AND || x->k == B_OR || x->k == B_XOR || x->k == B_MUL) && x->a != x->b) {
            for (int side = 0; side < (x->k == B_SUB ? 1 : 2); side++) {
                int t = side ? x->a : x->b, o = side ? x->b : x->a;
                if (!LT_ONE(t) || (lt_def[o] == 1 && o >= ir_np && ir_a[lt_di[o]].op == IR_CONST)) continue;
                int li = lt_di[t];
                IrIns *l = &ir_a[li];
                if (li >= i || l->op != IR_LOAD || !(x->w == 64 ? l->k == LD_Q : l->k == LD_D || l->k == LD_SD) || !lt_clear(li, i, l, 1)) continue;
                x->a = o; x->b = l->a; x->c = l->c; x->cc = l->cc; x->imm = l->imm; x->sym = l->sym; x->lab = l->lab; x->sg = 1;
                lt_del(li); hit = 1;
                break;
            }
        } else if ((x->op == IR_CJMP || x->op == IR_SETCC) && x->w >= 32 && x->a != x->b) {
            for (int side = 0; side < 2; side++) {
                int t = side ? x->b : x->a, o = side ? x->a : x->b, w = x->w, cc = side ? sw[x->cc & 15] : x->cc;
                if (!LT_ONE(t)) continue;
                int li = lt_di[t];
                IrIns *l = &ir_a[li];
                if (li >= i || l->op != IR_LOAD || !lt_clear(li, i, l, 1)) continue;
                if (x->w == 64 ? l->k == LD_Q : l->k == LD_D || l->k == LD_SD) {}
                else if (l->k == LD_BZ || l->k == LD_BS) {
                    if (o < ir_np || lt_def[o] != 1 || lt_di[o] < 0 || ir_a[lt_di[o]].op != IR_CONST) continue;
                    i64 v = ir_a[lt_di[o]].imm;
                    if (v < 0 || v > 127) continue;
                    if (l->k == LD_BZ) cc = cc == CC_L ? CC_B : cc == CC_GE ? CC_AE : cc == CC_LE ? CC_BE : cc == CC_G ? CC_A : cc;
                    else if (cc != CC_E && cc != CC_NE && cc != CC_L && cc != CC_GE && cc != CC_LE && cc != CC_G) continue;
                    w = 8;
                } else continue;
                x->a = l->a; x->b = o; x->c = l->c; x->ntab = l->cc | l->lab << 4; x->imm = l->imm; x->sym = l->sym; x->w = (u8)w; x->cc = (u8)cc; x->sg = 1;
                lt_del(li); hit = 1;
                break;
            }
        }
    }
    for (int i = 0; i < ir_n; i++) {            /* (x & y) cmp 0: test x, y */
        IrIns *x = &ir_a[i];
        if ((x->op != IR_CJMP && x->op != IR_SETCC && x->op != IR_SEL) || x->sg || x->w < 32 || !LT_ONE(x->a) || x->a == x->b) continue;
        if (x->b < ir_np || lt_def[x->b] != 1 || lt_di[x->b] < 0 || ir_a[lt_di[x->b]].op != IR_CONST || ir_a[lt_di[x->b]].imm != 0) continue;
        int bi = lt_di[x->a];
        IrIns *b = &ir_a[bi];
        if (bi >= i || b->op != IR_BIN || b->k != B_AND || b->sg || b->w != x->w || i - bi > 20) continue;
        int ok = 1;
        for (int m = bi + 1; m < i && ok; m++) if (ir_a[m].op == IR_LABEL || ir_a[m].op == IR_JMP || ir_a[m].op == IR_CALL || ir_a[m].d == b->a || ir_a[m].d == b->b) ok = 0;
        if (!ok || (x->op == IR_SEL && (x->d == b->a || x->d == b->b))) continue;
        x->a = b->a; x->b = b->b; x->sg = 2;
        lt_del(bi); hit = 1;
    }
    if (hit) lt_pack();
}
static void ir_exits(int mode);
/* a jump to a jump goes to its target; `if (c) goto a; goto b; a:` becomes `if (!c) goto b;` */
static void ir_jj(void) {
    int *lpos = ir_lpos_new(), ch = 0;
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        if ((x->op != IR_JMP && x->op != IR_CJMP) || x->lab < 0) continue;
        for (int t = 0; t < 8; t++) {
            int p = IR_LP(lpos, x->lab);
            while (p >= 0 && p < ir_n && ir_a[p].op == IR_LABEL) p++;
            if (p < 0 || p >= ir_n || p == i || ir_a[p].op != IR_JMP || ir_a[p].lab < 0 || ir_a[p].lab == x->lab) break;
            x->lab = ir_a[p].lab; ch = 1;
        }
        if (x->op == IR_CJMP && x->w >= 32 && i + 2 < ir_n && ir_a[i + 1].op == IR_JMP && ir_a[i + 1].lab >= 0)
            for (int q = i + 2; q < ir_n && ir_a[q].op == IR_LABEL; q++) if (ir_a[q].lab == x->lab) { x->cc = (u8)cc_inv(x->cc); x->lab = ir_a[i + 1].lab; ir_a[i + 1].lab = -1; ch = 1; i--; break; }
    }
    free(lpos);
    if (!ch) return;
    int j = 0;
    for (int i = 0; i < ir_n; i++) if (ir_a[i].op != IR_JMP || ir_a[i].lab >= 0) ir_a[j++] = ir_a[i];
    ir_n = j;
}
/* `t = p; p = p + k; .. [t] ..`  (*p++): [p - k] needs no t */
static void ir_postinc(void) {
    int hit = 0;
    for (int i = 1; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        if (x->op != IR_BIN || x->k != B_ADD || x->w != 64 || x->sg || x->d != x->a || x->b < ir_np || x->b >= lt_cap || lt_def[x->b] != 1 || ir_a[lt_di[x->b]].op != IR_CONST) continue;
        i64 k = ir_a[lt_di[x->b]].imm;
        int p = x->d, t = -1, m = i - 1;
        for (; m >= 0 && m > i - 6; m--) {
            IrIns *y = &ir_a[m];
            if (y->op == IR_LABEL || y->op == IR_JMP || y->op == IR_CJMP || y->op == IR_CALL || y->op == IR_JTAB) break;
            if (y->op == IR_MOV && y->a == p && y->d >= ir_np && y->d < lt_cap && lt_def[y->d] == 1) { t = y->d; break; }
            if (y->d == p) break;
        }
        if (t < 0 || k < -4096 || k > 4096 || ir_reads_in(t, m, i)) continue;
        int left = lt_use[t], e = i;
        while (left > 0 && ++e < ir_n && e < i + 40) {
            IrIns *y = &ir_a[e];
            int r = ir_reads(y, t);
            if (r && !(r == 1 && y->a == t && !y->vol && !y->sym && !y->lab && ir_fits(y->imm - k) && (y->op == IR_LOAD || y->op == IR_FLOAD || y->op == IR_STORE || y->op == IR_FSTORE))) break;
            left -= r;
            if (left && (y->op == IR_LABEL || y->op == IR_JMP || y->op == IR_JTAB || y->op == IR_RET || y->d == p || (y->op == IR_CALL && y->c == p))) break;
        }
        if (left) continue;
        for (int q = i + 1; q <= e; q++) if (ir_a[q].a == t && ir_reads(&ir_a[q], t)) { ir_a[q].a = p; ir_a[q].imm -= k; }
        lt_del(m); hit = 1;
    }
    if (!hit) return;
    int j = 0;
    for (int i = 0; i < ir_n; i++) { if (ir_a[i].op == IR_JMP && ir_a[i].lab == -1) continue; if (j != i) ir_a[j] = ir_a[i]; j++; }
    ir_n = j;
}
static int na_fusing_off;          /* AArch64 from the IR has no memory operands to fuse into */
static void ir_late(void) {
    static int lv = -1;
    if (lv < 0) { const char *e = getenv("LPCC_LATE"); lv = e ? atoi(e) : 15; }
    if (lv & 1) for (int t = 0; t < 4 && ir_ifconv(); t++) {}
    if (!(vt_xm & 524288)) { lt_count(); ir_postinc(); }
    if ((lv & 2) && !na_fusing_off) ir_fuse();
    if (!(vt_xm & 16384)) ir_jj();
    ir_dce();
    ir_exits(lv >> 2);
}

/* ---- calls in tail position, returns and the prologue ---- */
static int tl_ret(int i, const int *lpos) {     /* the return that hands on the result of the call i unchanged, or -1 */
    const IrIns *c = &ir_a[i];
    int cur = c->d, j = i + 1;
    for (int t = 0; t < 12 && j >= 0 && j < ir_n; t++) {
        const IrIns *x = &ir_a[j];
        if (x->op == IR_LABEL) { j++; continue; }
        if (x->op == IR_JMP) { if (x->lab < 0) j++; else j = IR_LP(lpos, x->lab); continue; }
        if ((x->op == IR_MOV || x->op == IR_FMOV) && x->a == cur && cur >= 0 && c->c < 0) { cur = x->d; j++; continue; }
        if (x->op != IR_RET) return -1;
        return x->a < 0 || (x->a == cur && x->c == c->c) ? j : -1;
    }
    return -1;
}
static int tl_ok(void) { for (int i = 0; i < ir_n; i++) if (ir_a[i].op == IR_ADDRSLOT) return 0; return 1; }       /* no callee can hold the address of something in this frame */
/* f(..) in tail position inside f: the parameters get their new values and the body starts again */
/* memcpy, memmove, memset and memcmp of a small constant size: loads and stores in place of the call */
static int mx_ld(int a, int o, int w) { int t = ir_vr(); IrIns *l = sr_op(IR_LOAD, t, a, -1); l->k = (u8)(w == 8 ? LD_Q : w == 4 ? LD_D : w == 2 ? LD_WZ : LD_BZ); l->imm = o; return t; }
static void mx_st(int a, int o, int w, int v) { IrIns *s = sr_op(IR_STORE, -1, a, v); s->w = (u8)w; s->imm = o; }
static int mx_k(i64 v) { int t = ir_vr(); IrIns *c = sr_op(IR_CONST, t, -1, -1); c->imm = v; return t; }
static int mx_op(int op, int k, int w, int a, int b) { int t = ir_vr(); IrIns *x = sr_op(op, t, a, b); x->k = (u8)k; x->w = (u8)w; return t; }
static int mx_cc(int cc, int w, int a, int b) { int t = ir_vr(); IrIns *x = sr_op(IR_SETCC, t, a, b); x->cc = (u8)cc; x->w = (u8)w; return t; }
/* sz (1..16) bytes as at most two pieces of 1, 2, 4 or 8 bytes, which may overlap; 0: takes more */
static int mx_split(int sz, int *o, int *w) {
    int p = sz >= 8 ? 8 : sz >= 4 ? 4 : sz >= 2 ? 2 : 1;
    if (sz > 2 * p) return 0;
    o[0] = 0; w[0] = p;
    if (sz == p) return 1;
    int q = sz - p; q = q > 4 ? 8 : q > 2 ? 4 : q;
    o[1] = sz - q; w[1] = q;
    return 2;
}
static void vo_back(void);
static void ir_memx(void) {
    int hit = 0;
    for (int i = 0; i < ir_n; i++) if (ir_a[i].op == IR_CALL && ir_a[i].sym && ir_a[i].sym->bi >= 40 && !ir_a[i].vol) hit = 1;
    if (!hit) return;
    int nv = ir_nv, *cd = calloc((size_t)nv + 1, sizeof(int)), *z = calloc((size_t)nv + 1, sizeof(int));       /* cd: the constant that defines it, + 1 (-1: other definitions); z: uses that ask something else than "is it 0" */
    if (!cd || !z) ir_bail();
    for (int v = 0; v < ir_np; v++) cd[v] = -1;
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        if (x->d >= 0) cd[x->d] = cd[x->d] || x->op != IR_CONST ? -1 : i + 1;
        if (x->op == IR_CALL && x->c >= 0) cd[x->c] = -1;
    }
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        int *p[OX_MAXOPS], n = 0;
        if ((x->op == IR_SETCC || x->op == IR_CJMP) && x->w == 32 && !x->sg && (x->cc == CC_E || x->cc == CC_NE) && x->a >= 0 && x->b >= 0 && cd[x->b] > 0 && ir_a[cd[x->b] - 1].imm == 0) { z[x->b]++; continue; }
        n = ox_ops(x, p);
        for (int k = 0; k < n; k++) if (*p[k] >= 0) z[*p[k]]++;
    }
    vo_n = 0;
    for (int i = 0; i < ir_n; i++) {
        IrIns y = ir_a[i];
        int b = y.op == IR_CALL && y.sym && !y.vol && !y.sym->lstatic ? y.sym->bi : 0;
        if (b < 40 || y.nargs != 3 || y.imm || y.k || y.c >= 0) { vo_put(&y); continue; }
        int A = y.args[0], B = y.args[1], K = y.args[2], o[2], w[2], ok = A < nv && B < nv && K < nv && cd[K] > 0 && !ir_fl[A] && !ir_fl[B];
        for (int k = 0; k < 3; k++) if (y.args[3 + k] != k << 4) ok = 0;
        i64 sz = ok ? ir_a[cd[K] - 1].imm : 0;
        if (sz < 1 || sz > (b == 43 ? 16 : 128)) { vo_put(&y); continue; }
        int np = sz <= 16 ? mx_split((int)sz, o, w) : 0;
        if (b == 40 || b == 41) {
            if (np && sz < 16) {
                int t[2];
                for (int k = 0; k < np; k++) t[k] = mx_ld(B, o[k], w[k]);
                for (int k = 0; k < np; k++) mx_st(A, o[k], w[k], t[k]);
            } else if (b == 40 || sz == 16) { IrIns *c = sr_op(IR_COPY, -1, A, B); c->imm = sz; }
            else { vo_put(&y); continue; }
        } else if (b == 42) {
            if (cd[B] <= 0) { vo_put(&y); continue; }
            u64 v = (u64)(ir_a[cd[B] - 1].imm & 255) * 0x0101010101010101ULL;
            if (np && sz < 16) for (int k = 0; k < np; k++) { int c = mx_k(w[k] == 8 ? (i64)v : w[k] == 4 ? (i64)(int)(u32)v : (i64)(v & (w[k] == 2 ? 65535 : 255))); mx_st(A, o[k], w[k], c); }
            else if (!v) { IrIns *c = sr_op(IR_COPY, -1, A, A); c->imm = sz; c->k = 1; }
            else if (sz <= 32) {
                int c = mx_k((i64)v), q = 0;
                for (; q + 8 <= sz; q += 8) mx_st(A, q, 8, c);
                if (q < sz) mx_st(A, (int)sz - 8, 8, c);
            } else { vo_put(&y); continue; }
        } else if (y.d >= 0) {
            if (!np) { vo_put(&y); continue; }
            int r;
            if (z[y.d] == 0) {                  /* only "equal or not" */
                if (np == 1) { int a0 = mx_ld(A, 0, w[0]), b0 = mx_ld(B, 0, w[0]); r = mx_cc(CC_NE, w[0] == 8 ? 64 : 32, a0, b0); }
                else {
                    int e[2];
                    for (int k = 0; k < 2; k++) { int a0 = mx_ld(A, o[k], w[k]), b0 = mx_ld(B, o[k], w[k]); e[k] = mx_op(IR_BIN, B_XOR, w[0] == 8 ? 64 : 32, a0, b0); }
                    int u = mx_op(IR_BIN, B_OR, w[0] == 8 ? 64 : 32, e[0], e[1]), c = mx_k(0);
                    r = mx_cc(CC_NE, w[0] == 8 ? 64 : 32, u, c);
                }
            } else if (np == 1) {
                int a0 = mx_ld(A, 0, w[0]), b0 = mx_ld(B, 0, w[0]);
                if (w[0] == 1) r = mx_op(IR_BIN, B_SUB, 32, a0, b0);
                else {
                    int W = w[0] == 8 ? 64 : 32;
                    a0 = mx_op(IR_UN, UN_BSWAP, W, a0, -1); b0 = mx_op(IR_UN, UN_BSWAP, W, b0, -1);
                    int g = mx_cc(CC_A, W, a0, b0), l = mx_cc(CC_B, W, a0, b0);
                    r = mx_op(IR_BIN, B_SUB, 32, g, l);
                }
            } else { vo_put(&y); continue; }
            sr_op(IR_MOV, y.d, r, -1);
            free(y.args);
            continue;
        }
        if (y.d >= 0) sr_op(IR_MOV, y.d, A, -1);
        free(y.args);
    }
    vo_back();
    free(cd); free(z);
}
/* ---- an integer put together from single bytes (p[0] << 24 | p[1] << 16 | ...): one load, and a bswap when the first byte is the highest ---- */
static int *by_di, *by_uc, by_n, by_sh[8], by_ld[8], by_sg[8], by_lim[8];
static u8 *by_dc;
static int by_walk(int v, int sh, int lim) {
    if (v < 0 || ir_fl[v] || by_dc[v] != 1 || by_uc[v] != 1 || by_di[v] < 0) return 0;
    IrIns *x = &ir_a[by_di[v]];
    if (x->op == IR_MOV) return by_walk(x->a, sh, lim);
    if (x->op == IR_EXT && x->w == 8) {
        IrIns *l = x->a >= 0 && by_dc[x->a] == 1 && by_uc[x->a] == 1 && by_di[x->a] >= 0 ? &ir_a[by_di[x->a]] : NULL;
        if (!l || l->op != IR_LOAD || !by_walk(x->a, sh, lim)) return 0;
        by_sg[by_n - 1] = x->sg;
        return 1;
    }
    if (x->op == IR_EXT && !x->sg) return by_walk(x->a, sh, sh + x->w < lim ? sh + x->w : lim);
    if (x->op == IR_LOAD && (x->k == LD_BZ || x->k == LD_BS)) {
        if (by_n >= 8 || sh + 8 > lim || (sh & 7) || x->lab || x->sym) return 0;
        by_sh[by_n] = sh; by_ld[by_n] = by_di[v]; by_sg[by_n] = x->k == LD_BS; by_lim[by_n] = lim; by_n++;
        return 1;
    }
    if (x->op != IR_BIN || x->sg || (x->w != 32 && x->w != 64)) return 0;
    if (x->w == 32 && sh + 32 < lim) lim = sh + 32;
    if (x->k == B_OR || x->k == B_ADD || x->k == B_XOR) return by_walk(x->a, sh, lim) && by_walk(x->b, sh, lim);
    if (x->k == B_SHL && x->b >= 0 && by_dc[x->b] == 1 && by_di[x->b] >= 0 && ir_a[by_di[x->b]].op == IR_CONST) { i64 c = ir_a[by_di[x->b]].imm; return c > 0 && c < x->w && by_walk(x->a, sh + (int)c, lim); }
    return 0;
}
typedef struct { int v[4], k[4], n, lo; i64 off; } By;                  /* an address: registers (k: 0 as it is, 1 / 2 its low half sign / zero extended, + 4 * scale) + a constant; lo: the earliest instruction looked at */
static int by_addr(By *a, int v, int sc) {
    int kind = 0;
    for (int t = 0; t < 12; t++) {
        if (v < 0) return 0;
        IrIns *x = by_dc[v] == 1 && by_di[v] >= 0 ? &ir_a[by_di[v]] : NULL;
        if (x && x->op == IR_MOV && !kind) { if (by_di[v] < a->lo) a->lo = by_di[v]; v = x->a; continue; }
        if (x && x->op == IR_EXT && x->w == 32 && !kind) { if (by_di[v] < a->lo) a->lo = by_di[v]; kind = x->sg ? 1 : 2; v = x->a; continue; }
        if (x && x->op == IR_BIN && x->k == B_ADD && !x->sg && (kind == 0 ? x->w == 64 : kind == 1 && x->w == 32 && x->ntab)) {
            IrIns *c = x->b >= 0 && by_dc[x->b] == 1 && by_di[x->b] >= 0 ? &ir_a[by_di[x->b]] : NULL;
            if (c && c->op == IR_CONST && ir_fits(c->imm)) { if (by_di[v] < a->lo) a->lo = by_di[v]; a->off += (kind ? (int)c->imm : c->imm) * sc; v = x->a; continue; }
            if (!kind && a->n < 3) { if (by_di[v] < a->lo) a->lo = by_di[v]; if (!by_addr(a, x->a, sc)) return 0; v = x->b; continue; }
        }
        break;
    }
    if (a->n >= 4) return 0;
    int k = kind + 4 * sc, q = a->n++;
    while (q > 0 && (a->v[q - 1] > v || (a->v[q - 1] == v && a->k[q - 1] > k))) { a->v[q] = a->v[q - 1]; a->k[q] = a->k[q - 1]; q--; }
    a->v[q] = v; a->k[q] = k;
    return 1;
}
static int *by_src;
/* the register whose bits s .. s + 7 the byte store writes */
static int by_val(int v, int *sh, int *lo) {
    int s = 0;
    for (int t = 0; t < 8; t++) {
        IrIns *x = by_dc[v] == 1 && by_di[v] >= 0 ? &ir_a[by_di[v]] : NULL;
        int c = 0;
        if (!x) break;
        if (x->op == IR_MOV) ;
        else if (x->op == IR_EXT && s + 8 <= x->w) ;
        else if (x->op == IR_BIN && !x->sg && (x->k == B_SHR || x->k == B_SAR) && (x->w == 32 || x->w == 64) && x->b >= 0 && by_dc[x->b] == 1 && by_di[x->b] >= 0 && ir_a[by_di[x->b]].op == IR_CONST) {
            i64 q = ir_a[by_di[x->b]].imm;
            if (q <= 0 || q + s + 8 > x->w) break;
            c = (int)q;
        } else break;
        if (by_di[v] < *lo) *lo = by_di[v];
        v = x->a; s += c;
        if (v < 0 || ir_fl[v]) return -1;
    }
    *sh = s;
    return v;
}
static int by_store(int i, int *act) {          /* byte stores that together write a whole register */
    if (act[i]) return 0;
    int at[8], sh[8], m = 0, lo = i, v = -1;
    By a0, a1;
    i64 of[8];
    for (int j = i; j < ir_n && m < 8; j++) {
        IrIns *x = &ir_a[j];
        if (x->op == IR_CONST || x->op == IR_BIN || x->op == IR_EXT || x->op == IR_MOV) continue;
        if (x->op != IR_STORE || x->w != 1 || x->lab || x->sym || x->a < 0 || act[j]) break;
        By *a = m ? &a1 : &a0;
        int s, l = j, w = by_val(x->b, &s, &l);
        memset(a, 0, sizeof *a); a->lo = l; a->off = x->imm;
        if (w < 0 || (s & 7) || (m && w != v) || !by_addr(a, x->a, 1) || (x->c >= 0 && !by_addr(a, x->c, 1 << x->cc))) break;
        if (m) { int ok = a->n == a0.n; for (int q = 0; q < a->n && ok; q++) if (a->v[q] != a0.v[q] || a->k[q] != a0.k[q]) ok = 0; if (!ok) break; }
        if (a->lo < lo) lo = a->lo;
        v = w; at[m] = j; sh[m] = s >> 3; of[m] = a->off; m++;
    }
    for (int k = m >= 8 ? 8 : m >= 4 ? 4 : 2; k >= 2 && m >= 2; k >>= 1) {
        i64 mn = of[0];
        int seen = 0, le = 1, be = 1, last = at[k - 1], from = -1, ok = 1;
        for (int q = 1; q < k; q++) if (of[q] < mn) mn = of[q];
        for (int q = 0; q < k; q++) {
            i64 o = of[q] - mn;
            if (o >= k) { ok = 0; break; }
            seen |= 1 << o;
            if (sh[q] != o) le = 0;
            if (sh[q] != k - 1 - o) be = 0;
            if (!o) from = at[q];
        }
        if (!ok || seen != (1 << k) - 1 || !(le || be)) continue;
        for (int q = lo; q <= last && ok; q++) {
            int d = ir_a[q].d;
            if (ir_a[q].op == IR_LABEL && (by_dc[v] != 1 || 1)) ok = q < i ? by_dc[v] == 1 : 0;
            if (d < 0) continue;
            if (d == v && by_dc[v] != 1) ok = 0;
            if (q >= i && (d == ir_a[from].a || d == ir_a[from].c)) ok = 0;
            for (int e = 0; e < a0.n; e++) if (d == a0.v[e] && by_dc[d] != 1) ok = 0;
        }
        for (int e = 0; e < a0.n && ok; e++) if (by_dc[a0.v[e]] != 1) for (int q = lo; q < i; q++) if (ir_a[q].op == IR_LABEL) ok = 0;
        if (!ok) continue;
        for (int q = 0; q < k; q++) act[at[q]] = -1;
        act[last] = (from + 1) | (k - 1) << 24 | (le ? 0 : 1 << 28);
        by_src[last] = v;
        return 1;
    }
    return 0;
}
static int ir_bytes(void) {
    int nl_ = 0, ns = 0, nst = 0, nv = ir_nv, n = ir_n, done = 0;
    for (int i = 0; i < n; i++) if (ir_a[i].vol) return 0;
    for (int i = 0; i < n; i++) { nl_ += ir_a[i].op == IR_LOAD && (ir_a[i].k == LD_BZ || ir_a[i].k == LD_BS); ns += ir_a[i].op == IR_BIN && ir_a[i].k == B_SHL; }
    for (int i = 0; i < n; i++) nst += ir_a[i].op == IR_STORE && ir_a[i].w == 1;
    if (nl_ < 2 || !ns) nl_ = 0;
    if (!nl_ && nst < 2) return 0;
    by_di = malloc(sizeof(int) * (size_t)(nv + 1) * 2); by_dc = calloc((size_t)nv + 1, 1);
    int *act = calloc((size_t)n + 1, sizeof(int));          /* for a root: 1 + the load it starts from, n - 1 << 24, | 1 << 28 bswap, | 1 << 29 signed */
    by_src = malloc(sizeof(int) * (size_t)(n + 1));
    if (!by_di || !by_dc || !act || !by_src) ir_bail();
    by_uc = by_di + nv + 1;
    for (int v = 0; v < nv; v++) { by_di[v] = -1; by_uc[v] = 0; }
    for (int v = 0; v < ir_np; v++) by_dc[v] = 2;
    for (int i = 0; i < n; i++) {
        IrIns *x = &ir_a[i];
        int *p[OX_MAXOPS], m = ox_ops(x, p);
        for (int k = 0; k < m; k++) if (*p[k] >= 0) by_uc[*p[k]]++;
        if (x->d >= 0) { by_dc[x->d] = by_dc[x->d] ? 2 : 1; by_di[x->d] = i; }
        if (x->op == IR_CALL && x->c >= 0) by_dc[x->c] = 2;
    }
    if (nst > 1) for (int i = 0; i < n; i++) if (ir_a[i].op == IR_STORE && ir_a[i].w == 1) done += by_store(i, act);
    if (nl_) for (int i = n - 1; i >= 0; i--) {
        IrIns *x = &ir_a[i];
        if (x->op != IR_BIN || x->sg || (x->k != B_OR && x->k != B_ADD && x->k != B_XOR) || (x->w != 32 && x->w != 64) || act[i]) continue;
        by_n = 0;
        if (!by_walk(x->a, 0, x->w) || !by_walk(x->b, 0, x->w) || (by_n != 2 && by_n != 4 && by_n != 8)) continue;
        int m = by_n, at[8], ok = 1, sg = 0, first = i;
        for (int k = 0; k < m; k++) at[k] = -1;
        for (int k = 0; k < m; k++) {
            int b = by_sh[k] >> 3;
            if (b >= m || at[b] >= 0) { ok = 0; break; }
            at[b] = by_ld[k];
            if (by_ld[k] < first) first = by_ld[k];
            if (by_sg[k] && by_sh[k] + 8 < by_lim[k]) { if (m == 2 && b == 1 && x->w == 32) sg = 1; else ok = 0; }
        }
        if (!ok) continue;
        By a0, a1; int be = 0, lo = i;
        for (int b = 0; b < m && ok; b++) {
            IrIns *l = &ir_a[at[b]];
            By *a = b ? &a1 : &a0;
            memset(a, 0, sizeof *a); a->lo = at[b]; a->off = l->imm;
            if (l->a < 0 || !by_addr(a, l->a, 1) || (l->c >= 0 && !by_addr(a, l->c, 1 << l->cc))) { ok = 0; break; }
            if (a->lo < lo) lo = a->lo;
            if (!b) continue;
            if (a->n != a0.n) ok = 0;
            for (int q = 0; q < a->n && ok; q++) if (a->v[q] != a0.v[q] || a->k[q] != a0.k[q]) ok = 0;
            if (b == 1) be = a->off < a0.off;
            if (a->off != (be ? a0.off - b : a0.off + b)) ok = 0;
        }
        if (!ok) continue;
        int from = at[be ? m - 1 : 0];
        for (int q = first; q < i && ok; q++) { int o = ir_a[q].op; if (o == IR_LABEL || o == IR_JTAB || o == IR_STORE || o == IR_FSTORE || o == IR_COPY || o == IR_CALL || o == IR_RMW) ok = 0; }
        for (int q = from; q < i && ok; q++) if (ir_a[q].d >= 0 && (ir_a[q].d == ir_a[from].a || ir_a[q].d == ir_a[from].c)) ok = 0;
        for (int k = 0; k < a0.n && ok; k++) if (by_dc[a0.v[k]] != 1) for (int q = lo; q < i && ok; q++) if (ir_a[q].d == a0.v[k] || ir_a[q].op == IR_LABEL) ok = 0;
        if (!ok) continue;
        act[i] = (from + 1) | (m - 1) << 24 | be << 28 | sg << 29;
        for (int k = 0; k < m; k++) by_uc[ir_a[by_ld[k]].d] = 99;       /* taken */
        done++;
    }
    if (done) {
        vo_n = 0;
        for (int i = 0; i < n; i++) {
            if (!act[i]) { vo_put(&ir_a[i]); continue; }
            if (act[i] < 0) continue;                       /* a byte store that is part of a later one */
            if (ir_a[i].op == IR_STORE) {                   /* the last one of a group: v >> 24, v >> 16, ... */
                IrIns y = ir_a[(act[i] & 0xffffff) - 1];
                int m = (act[i] >> 24 & 7) + 1, v = by_src[i];
                if (act[i] >> 28 & 1) { int t = ir_vr(); IrIns *z = sr_op(IR_UN, t, v, -1); z->k = UN_BSWAP; z->w = (u8)(m * 8); v = t; }
                y.b = v; y.w = (u8)m;
                vo_put(&y);
                continue;
            }
            IrIns y = ir_a[(act[i] & 0xffffff) - 1];
            int m = (act[i] >> 24 & 7) + 1, be = act[i] >> 28 & 1, sg = act[i] >> 29 & 1, d = ir_a[i].d;
            y.k = (u8)(m == 8 ? LD_Q : m == 4 ? LD_D : sg && !be ? LD_WS : LD_WZ);
            int t = be ? ir_vr() : d;
            y.d = t;
            vo_put(&y);
            if (!be) continue;
            int u = sg ? ir_vr() : d;
            IrIns *z = sr_op(IR_UN, u, t, -1); z->k = UN_BSWAP; z->w = (u8)(m * 8);
            if (sg) { z = sr_op(IR_EXT, d, u, -1); z->sg = 1; z->w = 16; }
        }
        vo_back();
    }
    free(by_di); free(by_dc); free(act); free(by_src); by_src = NULL;
    return done;
}
/* ---- a test whose outcome an incoming edge already knows (x = 1 on one path, x = 0 on the other, then `if (x)`): that edge goes straight on ---- */
static int *th_defs, *th_di;
static int th_known(int v, int i, i64 *k) {     /* the value of v before the instruction i, when the straight line that leads there tells */
    for (int hop = 0; hop < 4; hop++) {
        if (v < 0 || ir_fl[v]) return 0;
        if (v >= ir_np && th_defs[v] == 1 && th_di[v] >= 0 && ir_a[th_di[v]].op == IR_CONST) { *k = ir_a[th_di[v]].imm; return 1; }
        int q = i - 1, lim = i - 40, mv = 0;
        for (; q >= 0 && q >= lim && !mv; q--) {
            IrIns *x = &ir_a[q];
            if (x->op == IR_LABEL || x->op == IR_JMP || x->op == IR_JTAB || x->op == IR_RET) return 0;
            if (x->op == IR_CALL && x->c == v) return 0;
            if (x->op == IR_CJMP && !x->sg && x->cc == CC_NE && x->w == 64 && x->a == v && x->b >= ir_np && th_defs[x->b] == 1 && ir_a[th_di[x->b]].op == IR_CONST) { *k = ir_a[th_di[x->b]].imm; return 1; }
            if (x->d != v) continue;
            if (x->op == IR_CONST) { *k = x->imm; return 1; }
            if (x->op != IR_MOV) return 0;
            mv = 1;
        }
        if (!mv) return 0;
        i = q + 1; v = ir_a[i].a;
    }
    return 0;
}
#define TH_MAX 6
static int ir_thread(void) {
    int n = ir_n, nv = ir_nv, nlab = labpos.n - ir_lab0, done = 0, any = 0;
    if (n < 6) return 0;
    for (int i = 1; i < n && !any; i++) any = ir_a[i].op == IR_LABEL;
    if (!any) return 0;
    int *w = malloc(sizeof(int) * (size_t)(nv * 3 + nlab + n * 4 + 8));
    if (!w) ir_bail();
    int *uc = w + nv * 2, *hd = uc + nv, *nx = hd + nlab + 1, *to = nx + n + 1, *cp = to + n + 1, *nw = cp + n + 1;
    th_defs = w; th_di = w + nv;
    for (int v = 0; v < nv; v++) { th_defs[v] = v < ir_np; th_di[v] = -1; uc[v] = 0; }
    for (int l = 0; l <= nlab; l++) hd[l] = -1;
    for (int i = 0; i <= n; i++) { nx[i] = -1; to[i] = -1; cp[i] = -1; nw[i] = -1; }
    for (int i = 0; i < n; i++) {
        IrIns *x = &ir_a[i];
        int *p[OX_MAXOPS], m = ox_ops(x, p);
        for (int k = 0; k < m; k++) if (*p[k] >= 0) uc[*p[k]]++;
        if (x->d >= 0) { th_defs[x->d]++; th_di[x->d] = i; }
        if (x->op == IR_CALL && x->c >= 0) th_defs[x->c] += 2;
        if ((x->op == IR_JMP || x->op == IR_CJMP) && x->lab >= ir_lab0 && x->lab < labpos.n) { nx[i] = hd[x->lab - ir_lab0]; hd[x->lab - ir_lab0] = i; }
        if (x->op == IR_JTAB) for (int q = 0; q < x->ntab; q++) if (x->args[q] >= ir_lab0 && x->args[q] < labpos.n) hd[x->args[q] - ir_lab0] = -2;      /* not a plain jump */
    }
    int *lpos = ir_lpos_new();
    for (int p = 0; p < n; p++) {
        if (ir_a[p].op != IR_LABEL || (p && ir_a[p - 1].op == IR_LABEL)) continue;
        int s = p, e, ok = 0, bad = 0;
        for (; s < n && ir_a[s].op == IR_LABEL; s++) {
            int h = ir_a[s].lab >= ir_lab0 && ir_a[s].lab < labpos.n ? hd[ir_a[s].lab - ir_lab0] : -2;
            if (h == -2) bad = 1;
            for (; h >= 0; h = nx[h]) if (h > p) bad = 1;           /* a loop: its test stays in one place */
        }
        if (bad) continue;
        for (e = s; e < n && e <= s + TH_MAX; e++) {
            IrIns *x = &ir_a[e];
            if (x->op == IR_CJMP) { ok = !x->sg && x->w >= 32 && x->a >= 0 && x->b >= 0; break; }
            if (x->op != IR_CONST && x->op != IR_MOV && x->op != IR_EXT && x->op != IR_SETCC && !(x->op == IR_BIN && x->k <= B_SAR)) break;
            if (x->sg == 2 || (x->op != IR_EXT && x->sg) || (x->op == IR_SETCC && x->w < 32) || x->d < 0) break;
        }
        if (!ok || IR_LP(lpos, ir_a[e].lab) < p) continue;
        int out = 0, multi = 0;
        for (int q = s; q < e; q++) {
            int d = ir_a[q].d, c = 0;
            for (int r = s; r <= e; r++) { int *o[OX_MAXOPS], m = ox_ops(&ir_a[r], o); for (int k = 0; k < m; k++) c += *o[k] == d; }
            if (c != uc[d]) out = 1;
        }
        for (int q = s; q <= e; q++) { int *o[OX_MAXOPS], m = ox_ops(&ir_a[q], o); for (int k = 0; k < m; k++) if (*o[k] >= 0 && th_defs[*o[k]] > 1) multi = 1; }
        if (!multi) continue;
        for (int q = s - 1; q >= p - 1; q--) {
            int h = q >= p ? hd[ir_a[q].lab - ir_lab0] : p > 0 && ir_a[p - 1].op != IR_JMP && ir_a[p - 1].op != IR_JTAB && ir_a[p - 1].op != IR_RET ? p - 1 : -1;
            for (; h >= 0; h = q >= p ? nx[h] : -1) {
                int cj = q >= p && ir_a[h].op == IR_CJMP, at = q >= p ? h : p;
                if (to[at] >= 0 || (cj && out)) continue;
                int kr[TH_MAX + 1], nk = 0, res = -1;
                i64 kv[TH_MAX + 1];
                for (int r = s; r <= e; r++) {
                    IrIns *x = &ir_a[r];
                    i64 a = 0, b = 0, d = 0;
                    int ka = 1, kb = 1;
                    if (x->op != IR_CONST) {
                        for (int z = 0; z < 2; z++) {
                            int v = z ? x->b : x->a, g = -1;
                            if (z && x->op != IR_BIN && x->op != IR_SETCC && x->op != IR_CJMP) break;
                            for (int t = nk - 1; t >= 0 && g < 0; t--) if (kr[t] == v) g = t;
                            i64 u = 0;
                            int kn = 0;
                            if (g >= 0) { u = kv[g]; kn = 1; }
                            else {
                                int own = 0;
                                for (int t = s; t < r; t++) if (ir_a[t].d == v) own = 1;
                                if (!own) kn = th_known(v, at, &u);
                            }
                            if (z) { b = u; kb = kn; } else { a = u; ka = kn; }
                        }
                    }
                    if (x->op == IR_CJMP) { if (ka && kb) res = vn_cctest(x->cc, x->w, a, b); break; }
                    int kn = ka && kb;
                    if (kn) switch (x->op) {
                    case IR_CONST: d = x->imm; break;
                    case IR_MOV: d = a; break;
                    case IR_EXT: d = x->w == 8 ? (x->sg ? (i64)(signed char)a : (i64)(u8)a) : x->w == 16 ? (x->sg ? (i64)(short)a : (i64)(unsigned short)a) : x->sg ? (i64)(int)a : (i64)(u32)a; break;
                    case IR_SETCC: d = vn_cctest(x->cc, x->w, a, b); if (d < 0) kn = 0; break;
                    default: kn = vn_foldbin(x->k, x->w, a, b, &d); if (x->w == 32) d = (i64)(u32)d; break;
                    }
                    if (kn) { kr[nk] = x->d; kv[nk++] = d; }
                    else { int j = 0; for (int t = 0; t < nk; t++) if (kr[t] != x->d) { kr[j] = kr[t]; kv[j++] = kv[t]; } nk = j; }
                }
                if (res < 0) continue;
                int t;
                if (res) t = ir_a[e].lab;
                else if (e + 1 < n && ir_a[e + 1].op == IR_LABEL) t = ir_a[e + 1].lab;
                else { if (nw[e + 1] < 0) nw[e + 1] = nl(); t = nw[e + 1]; }
                to[at] = t; cp[at] = out ? s : -1;
                done++;
            }
        }
    }
    if (done) {
        vo_n = 0;
        for (int i = 0; i < n; i++) {
            if (nw[i] >= 0) { IrIns *l = sr_op(IR_LABEL, -1, -1, -1); l->lab = nw[i]; }
            if (to[i] < 0) { vo_put(&ir_a[i]); continue; }
            IrIns y = ir_a[i];
            if (y.op == IR_CJMP) { y.lab = to[i]; vo_put(&y); continue; }
            if (cp[i] >= 0) for (int q = cp[i]; ir_a[q].op != IR_CJMP; q++) vo_put(&ir_a[q]);
            IrIns *j = sr_op(IR_JMP, -1, -1, -1); j->lab = to[i];
            if (y.op == IR_LABEL) vo_put(&y);
        }
        if (nw[n] >= 0) { IrIns *l = sr_op(IR_LABEL, -1, -1, -1); l->lab = nw[n]; }
        vo_back();
    }
    free(lpos); free(w);
    return done;
}
static void ir_selfloop(Id *self) {
    int hit = 0;
    for (int i = 0; i < ir_n; i++) if (ir_a[i].op == IR_CALL && ir_a[i].sym == self) hit = 1;
    if (!hit || !tl_ok()) return;
    int *lpos = ir_lpos_new(), top = -1;
    vo_n = 0;
    for (int i = 0; i < ir_n; i++) {
        IrIns y = ir_a[i];
        if (y.op == IR_CALL && y.sym == self && y.imm == 0 && y.nargs == ir_npv && tl_ret(i, lpos) >= 0) {
            int ok = 1, t[40], to[40];
            for (int k = 0; k < y.nargs && ok; k++) {
                int cls = y.args[y.nargs + k] & 15, idx = (y.args[y.nargs + k] >> 4) & 255;
                to[k] = -1;
                for (int q = 0; q < ir_npv; q++) if ((ir_pvcls[q] ? 1 : 0) == cls && ir_pvidx[q] == idx) to[k] = ir_pvv[q];
                if (cls > 1 || to[k] < 0 || ir_fl[to[k]] != ir_fl[y.args[k]]) ok = 0;
            }
            if (ok) {
                if (top < 0) top = nl();
                for (int k = 0; k < y.nargs; k++) { t[k] = ir_fl[to[k]] ? ir_vrf() : ir_vr(); sr_op(ir_fl[to[k]] ? IR_FMOV : IR_MOV, t[k], y.args[k], -1); }
                for (int k = 0; k < y.nargs; k++) sr_op(ir_fl[to[k]] ? IR_FMOV : IR_MOV, to[k], t[k], -1);
                IrIns *j = sr_op(IR_JMP, -1, -1, -1); j->lab = top;
                free(y.args);
                continue;
            }
        }
        vo_put(&y);
    }
    free(lpos);
    if (top < 0) return;
    if (vo_n + 1 > ir_cap) { ir_cap = vo_n * 2 + 64; ir_a = realloc(ir_a, sizeof(IrIns) * (size_t)ir_cap); if (!ir_a) ir_bail(); }
    memset(&ir_a[0], 0, sizeof(IrIns)); ir_a[0].op = IR_LABEL; ir_a[0].lab = top; ir_a[0].a = ir_a[0].b = ir_a[0].c = ir_a[0].d = -1;
    memcpy(ir_a + 1, vo_a, sizeof(IrIns) * (size_t)vo_n);
    ir_n = vo_n + 1;
}
static void vo_back(void) {
    vo_swap();
}
static int ir_shp;                      /* the prologue may wait until this instruction (a label): what runs before it leaves early */
static void ir_exits(int mode) {        /* mode: 1 returns, 2 the late prologue */
    int nlab;
    ir_shp = -1;
    if (!(mode & 1)) return;
    int *lpos = ir_lpos_new(), n = ir_n;
    vo_n = 0;
    for (int i = 0; i < n; i++) {               /* a jump to a return is a return, and so is what follows a call whose result is returned */
        IrIns y = ir_a[i];
        if (y.op == IR_CALL) {
            int r = tl_ret(i, lpos), a = r >= 0 && ir_a[r].a >= 0;
            vo_put(&y);
            if (r >= 0) { IrIns *t = sr_op(IR_RET, -1, a ? y.d : -1, -1); if (a) t->c = y.c; while (i + 1 < n && ir_a[i + 1].op != IR_LABEL) i++; }
            continue;
        }
        if (y.op == IR_JMP && y.lab >= 0) {
            int k = IR_LP(lpos, y.lab);
            while (k >= 0 && k < n && ir_a[k].op == IR_LABEL) k++;
            if (k >= 0 && k < n && ir_a[k].op == IR_RET) y = ir_a[k];
        }
        if (y.op == IR_RET && y.a >= 0 && y.c < 0 && vo_n && (vo_a[vo_n - 1].op == IR_MOV || vo_a[vo_n - 1].op == IR_FMOV) && vo_a[vo_n - 1].d == y.a) { y.a = vo_a[vo_n - 1].a; vo_n--; }
        vo_put(&y);
        if (y.op == IR_RET) while (i + 1 < n && ir_a[i + 1].op != IR_LABEL) i++;
    }
    vo_back();
    n = ir_n;
    nlab = labpos.n - ir_lab0;
    int *ref = calloc((size_t)nlab + 1, sizeof(int)), j = 0, dead = 0;
    if (!ref) ir_bail();
#define EX_REF(l) do { if ((l) >= ir_lab0 && (l) < labpos.n) ref[(l) - ir_lab0]++; } while (0)
    for (int i = 0; i < n; i++) {
        IrIns *x = &ir_a[i];
        if (x->op == IR_JMP || x->op == IR_CJMP || x->op == IR_JTAB) EX_REF(x->lab);
        if (x->op == IR_JTAB) for (int q = 0; q < x->ntab; q++) EX_REF(x->args[q]);
    }
    for (int i = 0; i < n; i++) {               /* the shared returns nobody reaches now */
        IrIns *x = &ir_a[i];
        if (x->op == IR_LABEL) { if (x->lab >= ir_lab0 && !ref[x->lab - ir_lab0]) continue; dead = 0; }
        if (dead) { if (x->op == IR_RET) continue; dead = 0; }          /* anything else is left to the passes that know it */
        if (x->op == IR_RET || (x->op == IR_JMP && x->lab >= 0)) dead = 1;
        ir_a[j++] = *x;
    }
    ir_n = n = j;
    free(ref); free(lpos);
    if (!(mode & 2)) return;
    /* the way in: tests of parameters that end in a return, before anything that needs the frame */
    int calls = 0, P = -1, tk = tl_ok();
    for (int i = 0; i < n; i++) if (ir_a[i].op == IR_COPY || (ir_a[i].op == IR_CALL && !(tk && ir_a[i].imm == 0 && i + 1 < n && ir_a[i + 1].op == IR_RET))) calls++;
    if (!calls) return;
    lpos = ir_lpos_new();
    int from = 0, head = -1;              /* head: the label the code starts with, after some constants */
    for (int round = 0; round < 8; round++) {
        int i = from, c = -1;
        for (; i < n && i < from + 24; i++) {
            IrIns *x = &ir_a[i];
            if (x->op == IR_LABEL && (i == from || (!round && head < 0))) { if (!round) head = i; continue; }
            if (x->op == IR_CJMP) { c = i; break; }
            if (!ir_pure(x) || x->lab || x->op == IR_ADDRSLOT || (x->op == IR_BIN && x->sg == 2)) break;
        }
        if (c < 0) break;
        int T = IR_LP(lpos, ir_a[c].lab), f = c + 1, m, tail = 0;
        for (m = f; m < n && m < f + 12; m++) { IrIns *x = &ir_a[m]; if (x->op == IR_RET) { tail = 1; break; } if (!((ir_pure(x) && !x->lab && x->op != IR_ADDRSLOT) || (tk && x->op == IR_CALL && x->imm == 0 && m + 1 < n && ir_a[m + 1].op == IR_RET))) break; }
        if (tail && T == m + 1) { from = P = T; continue; }             /* if (!c) goto T; ...; return; T: */
        if (T <= c || ir_a[c].w <= 1) break;
        int k = T;
        while (k < n && ir_a[k].op == IR_LABEL) k++;
        tail = 0;
        for (m = k; m < n && m < k + 4; m++) { IrIns *x = &ir_a[m]; if (x->op == IR_RET) { tail = 1; break; } if (!ir_pure(x) || x->lab || x->op == IR_ADDRSLOT) break; }
        if (!tail) break;
        int ni = m - k + 1, L = nl();                                   /* if (c) goto T with a short return at T: the return comes here */
        vo_n = 0;
        for (int q = 0; q < n; q++) {
            IrIns y = ir_a[q];
            if (q == c) { y.lab = L; y.cc ^= 1; }
            vo_put(&y);
            if (q == c) { for (int z = 0; z < ni; z++) vo_put(&ir_a[k + z]); IrIns *l = sr_op(IR_LABEL, -1, -1, -1); l->lab = L; }
        }
        vo_back();
        n = ir_n; free(lpos); lpos = ir_lpos_new();
        from = P = c + ni + 1;
    }
    if (P > 0 && head >= 0) {                              /* the entry is the head of a loop: the first test gets a copy of its own */
        int nl0 = labpos.n - ir_lab0, *lm = malloc(sizeof(int) * (size_t)(nl0 + 1));
        if (!lm) ir_bail();
        for (int l = 0; l < nl0; l++) lm[l] = -1;
        for (int i = head + 1; i <= P; i++) if (ir_a[i].op == IR_LABEL) lm[ir_a[i].lab - ir_lab0] = nl();
        vo_n = 0;
        for (int i = 0; i < head; i++) vo_put(&ir_a[i]);
        for (int i = head + 1; i <= P; i++) {
            IrIns y = ir_a[i];
            if (y.args) { size_t z = sizeof(int) * (size_t)(2 * y.nargs + 1); int *ar = malloc(z); if (!ar) ir_bail(); memcpy(ar, y.args, sizeof(int) * (size_t)(2 * y.nargs)); y.args = ar; }
            if ((y.op == IR_LABEL || y.op == IR_CJMP || y.op == IR_JMP) && y.lab >= ir_lab0 && lm[y.lab - ir_lab0] >= 0) y.lab = lm[y.lab - ir_lab0];
            vo_put(&y);
        }
        { IrIns *j = sr_op(IR_JMP, -1, -1, -1); j->lab = ir_a[P].lab; }
        P--;
        for (int i = head; i < n; i++) vo_put(&ir_a[i]);
        vo_back();
        n = ir_n; free(lm); free(lpos); lpos = ir_lpos_new();
    }
    if (P > 0) for (int i = P; i < n && P > 0; i++) {                   /* nothing may come back */
        IrIns *x = &ir_a[i];
        if (x->op == IR_JMP || x->op == IR_CJMP || x->op == IR_JTAB) { int t = IR_LP(lpos, x->lab); if (x->lab >= 0 && t < P && !(t < 0)) P = -1; }
        if (x->op == IR_JTAB && P > 0) for (int q = 0; q < x->ntab; q++) { int t = IR_LP(lpos, x->args[q]); if (t >= 0 && t < P) P = -1; }
        if (x->op == IR_JMP || x->op == IR_CJMP) if (P > 0 && IR_LP(lpos, x->lab) == P) P = -1;
    }
    free(lpos);
    if (P <= 0) return;
    /* a value that both parts use gets a second register for the second one */
    int nv = ir_nv, *in1 = calloc((size_t)nv * 2 + 1, sizeof(int)), *to = in1 + nv, at = P + 1;
    if (!in1) ir_bail();
    for (int v = 0; v < ir_np; v++) in1[v] = -1;
    for (int i = 0; i < P; i++) if (ir_a[i].d >= 0) { int v = ir_a[i].d; in1[v] = in1[v] ? -1 : i + 1; }       /* its only definition, or -1 */
    vo_n = 0;
    for (int i = 0; i < at; i++) vo_put(&ir_a[i]);
    for (int v = 0; v < nv; v++) to[v] = -1;
    for (int i = at; i < n; i++) {
        int *p[OX_MAXOPS + 1], k = ox_ops(&ir_a[i], p);
        if (ir_a[i].d >= 0) p[k++] = &ir_a[i].d;
        for (int q = 0; q < k; q++) {
            int v = *p[q];
            if (v >= nv || !in1[v]) continue;
            if (to[v] < 0) {
                to[v] = ir_fl[v] ? ir_vrf() : ir_vr();
                ir_fl[to[v]] = ir_fl[v];
                IrIns *df = in1[v] > 0 ? &ir_a[in1[v] - 1] : NULL;
                if (df && (df->op == IR_CONST || df->op == IR_FCONST || df->op == IR_ADDRSYM)) { IrIns y = *df; y.d = to[v]; vo_put(&y); }
                else sr_op(ir_fl[v] ? IR_FMOV : IR_MOV, to[v], v, -1);
            }
            *p[q] = to[v];
        }
        if (ir_a[i].op == IR_CALL && ir_a[i].c >= 0 && ir_a[i].c < nv && to[ir_a[i].c] >= 0) ir_a[i].c = to[ir_a[i].c];
    }
    for (int i = at; i < n; i++) vo_put(&ir_a[i]);
    vo_back();
    free(in1);
    ir_shp = P;
}

/* ---- register allocation over exact live ranges ----
 * Points: 2p is the instruction p (counted from 1), 2p + 1 the gap after it.  A register is live from the gap after its definition to the gap
 * before its last use, in every block it is live in; it covers the point 2p only when it lives through the instruction.  Values take registers
 * in the order of their use density; a physical register is a set of points. */
typedef struct { int s, e, next; } Rg;          /* points s .. e, both taken */
static Rg *rg_a; static int rg_n, rg_cap, *rg_h;
static void rg_put(int v, int s, int e) {
    int h = rg_h[v];
    if (h >= 0 && rg_a[h].s <= e + 1) { if (s < rg_a[h].s) rg_a[h].s = s; return; }        /* they come from the end of the function to its start */
    if (rg_n == rg_cap) { rg_cap = rg_cap ? rg_cap * 2 : 1024; rg_a = realloc(rg_a, sizeof(Rg) * (size_t)rg_cap); if (!rg_a) ir_bail(); }
    rg_a[rg_n].s = s; rg_a[rg_n].e = e; rg_a[rg_n].next = h; rg_h[v] = rg_n++;
}
static int rg_live(int v, int pt) { for (int r = rg_h[v]; r >= 0; r = rg_a[r].next) if (rg_a[r].s <= pt && pt <= rg_a[r].e) return 1; return 0; }
static int rg_hit(const u64 *o, int h) {        /* does the set hold a point of the list */
    for (int r = h; r >= 0; r = rg_a[r].next) {
        int a = rg_a[r].s >> 6, b = rg_a[r].e >> 6;
        u64 m = ~0ULL << (rg_a[r].s & 63), k = ~0ULL >> (63 - (rg_a[r].e & 63));
        if (a == b) { if (o[a] & m & k) return 1; continue; }
        if (o[a] & m || o[b] & k) return 1;
        for (int w = a + 1; w < b; w++) if (o[w]) return 1;
    }
    return 0;
}
static void rg_take(u64 *o, int h) {
    for (int r = h; r >= 0; r = rg_a[r].next) {
        int a = rg_a[r].s >> 6, b = rg_a[r].e >> 6;
        u64 m = ~0ULL << (rg_a[r].s & 63), k = ~0ULL >> (63 - (rg_a[r].e & 63));
        if (a == b) { o[a] |= m & k; continue; }
        o[a] |= m; o[b] |= k;
        for (int w = a + 1; w < b; w++) o[w] = ~0ULL;
    }
}
static int rg_build(void) {                     /* the live ranges; 0: too big */
    int n = ir_n, nv = ir_nv, nb = 0, nlab = labpos.n - ir_lab0;
    int *bs = malloc(sizeof(int) * (size_t)(n + 2)), *lb = malloc(sizeof(int) * (size_t)(nlab + 1)), *gi = malloc(sizeof(int) * (size_t)(nv + 1)), *st = calloc((size_t)nv + 1, sizeof(int)), *gl = malloc(sizeof(int) * (size_t)(nv + 1));
    rg_h = realloc(rg_h, sizeof(int) * (size_t)(nv + 1));
    if (!bs || !lb || !gi || !st || !gl || !rg_h) ir_bail();
    for (int l = 0; l < nlab; l++) lb[l] = -1;
    for (int i = 0; i < n; i++) {
        int o = ir_a[i].op, po = i ? ir_a[i - 1].op : IR_JMP;
        if (!i || (o == IR_LABEL && po != IR_LABEL) || po == IR_JMP || po == IR_CJMP || po == IR_JTAB || po == IR_RET) bs[nb++] = i;
        if (o == IR_LABEL && ir_a[i].lab >= ir_lab0) lb[ir_a[i].lab - ir_lab0] = nb - 1;
    }
    bs[nb] = n;
    int ng = 0;
    for (int v = 0; v < nv; v++) { gi[v] = -1; rg_h[v] = -1; }
    rg_n = 0;
    for (int b = 0; b < nb; b++) for (int i = bs[b]; i < bs[b + 1]; i++) {
        IrIns *x = &ir_a[i];
        int *p[OX_MAXOPS], k = ox_ops(x, p);
        for (int q = 0; q < k; q++) if (st[*p[q]] != b + 1 && gi[*p[q]] < 0) { gl[ng] = *p[q]; gi[*p[q]] = ng++; }
        if (x->d >= 0) st[x->d] = b + 1;
        if (x->op == IR_CALL && x->c >= 0) st[x->c] = b + 1;
    }
    int W = (ng + 63) >> 6;
    if (!W) W = 1;
    if ((i64)W * nb > 4000000) { free(bs); free(lb); free(gi); free(st); free(gl); return 0; }
    u64 *in = calloc((size_t)W * (size_t)nb * 3 + (size_t)W, 8), *use = in + (size_t)W * (size_t)nb, *def = use + (size_t)W * (size_t)nb, *cur = def + (size_t)W * (size_t)nb;
    if (!in) ir_bail();
    for (int b = 0; b < nb; b++) {
        u64 *u = use + (size_t)W * (size_t)b, *d = def + (size_t)W * (size_t)b;
        for (int i = bs[b]; i < bs[b + 1]; i++) {
            IrIns *x = &ir_a[i];
            int *p[OX_MAXOPS], k = ox_ops(x, p);
            for (int q = 0; q < k; q++) { int g = gi[*p[q]]; if (g >= 0 && !BGET(d, g)) BSET(u, g); }
            if (x->d >= 0 && gi[x->d] >= 0) BSET(d, gi[x->d]);
            if (x->op == IR_CALL && x->c >= 0 && gi[x->c] >= 0) BSET(d, gi[x->c]);
        }
    }
    for (int again = 1; again;) {
        again = 0;
        for (int b = nb - 1; b >= 0; b--) {
            LIVEOUT(b);
            u64 *t = in + (size_t)W * (size_t)b, *u = use + (size_t)W * (size_t)b, *d = def + (size_t)W * (size_t)b;
            for (int w = 0; w < W; w++) { u64 v = u[w] | (cur[w] & ~d[w]); if (v != t[w]) { t[w] = v; again = 1; } }
        }
    }
    for (int v = 0; v < nv; v++) st[v] = 0;             /* the last point of the open range, 0: not live */
    for (int b = nb - 1; b >= 0; b--) {
        LIVEOUT(b);
        int from = 2 * bs[b] + 1, to = 2 * bs[b + 1] + 1;       /* the gaps before its first and after its last instruction */
        for (int w = 0; w < W; w++) for (u64 m = cur[w]; m; m &= m - 1) { int g = ir_ctz(m); st[gl[w * 64 + g]] = to; }
        for (int i = bs[b + 1] - 1; i >= bs[b]; i--) {
            IrIns *x = &ir_a[i];
            int p = i + 1;
            for (int q = 0; q < 2; q++) {
                int v = q ? (x->op == IR_CALL ? x->c : -1) : x->d;
                if (v < 0) continue;
                rg_put(v, 2 * p + 1, st[v] ? st[v] : 2 * p + 1);
                st[v] = 0;
            }
            int *o[OX_MAXOPS], k = ox_ops(x, o);
            for (int q = 0; q < k; q++) if (!st[*o[q]]) st[*o[q]] = 2 * p - 1;
            if (x->op == IR_SEL) rg_put(x->d, 2 * p, 2 * p);
        }
        u64 *t = in + (size_t)W * (size_t)b;
        for (int w = 0; w < W; w++) for (u64 m = t[w]; m; m &= m - 1) { int g = ir_ctz(m); int v = gl[w * 64 + g]; if (st[v]) { rg_put(v, from, st[v]); st[v] = 0; } }
    }
    for (int v = 0; v < ir_np && v < nv; v++) rg_put(v, 1, 1);          /* the parameters arrive together */
    free(in); free(bs); free(lb); free(gi); free(st); free(gl);
    return 1;
}
/* Values joined by a copy, or by an operation that overwrites its first operand, become one unit when their ranges do not meet: one register, no move. */
static int *ru_p, *ru_h, *ru_x, *ru_nx; static long *ru_w;     /* parent, ranges, crosses a call, next member, weight */
static int ru_find(int v) { while (ru_p[v] != v) { ru_p[v] = ru_p[ru_p[v]]; v = ru_p[v]; } return v; }
static int ru_meet(int a, int b) {
    while (a >= 0 && b >= 0) { if (rg_a[a].e < rg_a[b].s) a = rg_a[a].next; else if (rg_a[b].e < rg_a[a].s) b = rg_a[b].next; else return 1; }
    return 0;
}
static int ru_join(int a, int b) {
    a = ru_find(a); b = ru_find(b);
    if (a == b) return 1;
    if (ru_x[a] != ru_x[b] || ru_meet(ru_h[a], ru_h[b])) return 0;
    int x = ru_h[a], y = ru_h[b], last = -1, head = -1;
    while (x >= 0 || y >= 0) {
        int t;
        if (y < 0 || (x >= 0 && rg_a[x].s < rg_a[y].s)) { t = x; x = rg_a[x].next; } else { t = y; y = rg_a[y].next; }
        int s = rg_a[t].s, e = rg_a[t].e;
        if (last >= 0 && rg_a[last].e + 1 >= s) { if (e > rg_a[last].e) rg_a[last].e = e; continue; }
        if (rg_n == rg_cap) { rg_cap = rg_cap * 2 + 64; rg_a = realloc(rg_a, sizeof(Rg) * (size_t)rg_cap); if (!rg_a) ir_bail(); }
        rg_a[rg_n].s = s; rg_a[rg_n].e = e; rg_a[rg_n].next = -1;
        if (last < 0) head = rg_n; else rg_a[last].next = rg_n;
        last = rg_n++;
    }
    ru_p[b] = a; ru_h[a] = head; ru_w[a] += ru_w[b];
    int t = a; while (ru_nx[t] >= 0) t = ru_nx[t];
    ru_nx[t] = b;
    return 1;
}
static double *ro_k;
static int ro_cmp(const void *a, const void *b) { int x = *(const int *)a, y = *(const int *)b; return ro_k[x] > ro_k[y] ? -1 : ro_k[x] < ro_k[y] ? 1 : x - y; }
#define RG_NH 4
static u64 *ra_occ, *ra_calls; static size_t ra_W; static const int *ra_hr, *ra_depth; static int *ra_hint, ra_norx;
static int ra_soft[16];                 /* the parameter (a unit) that arrives in a register and has no home yet: others keep out of its way while they can */
static int ra_pick(int v, int h, int crosses, long wt, int hv, const int *hs, int nhs, int *sv) {        /* a register for the ranges h */
    int fl = ir_fl[v], pick = -1;
    u64 *o = ra_occ + (fl ? ra_W * 16 : 0);
#define RG_TRY(r) do { int r_ = (r); if (pick < 0 && !rg_hit(o + ra_W * (size_t)r_, h)) pick = r_; } while (0)
    if (fl) {
        if (hv >= 3) RG_TRY(hv);
        for (int k = 0; k < nhs && pick < 0; k++) RG_TRY(hs[k]);
        for (int r = 3; r < 16; r++) RG_TRY(r);
        return pick;
    }
    if (!crosses && hv >= 0 && (hv != RDX || !ra_norx) && hv != RCX) RG_TRY(hv);
    for (int k = 0; k < nhs && pick < 0; k++) if (IR_ISCS(hs[k]) ? crosses || !(ir_shp > 0 && v < ir_np) : !crosses) RG_TRY(hs[k]);      /* a parameter read before the prologue stays out of the registers that saves */
    if (!crosses) for (int k = 0; k < IR_NCL && pick < 0; k++) { int s = ra_soft[IR_CL[k]]; if (s < 0 || ru_p[s] == ru_p[v] || !ru_meet(ru_h[s], h)) RG_TRY(IR_CL[k]); }
    if (!crosses) { for (int k = 0; k < IR_NCL; k++) RG_TRY(IR_CL[k]); if (!ra_norx) RG_TRY(RDX); }
    int nc = ir_nofp ? 6 : 5;
    for (int k = 0; k < nc; k++) if (ir_csused >> IR_CS[k] & 1) RG_TRY(IR_CS[k]);
    if (pick < 0 && wt > 2) for (int k = 0; k < nc; k++) RG_TRY(IR_CS[k]);
    if (pick < 0 && crosses && sv) {                    /* a caller-saved register, stored before each call and loaded after it, when that beats memory */
        long cost = 0;
        for (int r = h; r >= 0; r = rg_a[r].next) for (int p = (rg_a[r].s + 1) >> 1; 2 * p <= rg_a[r].e; p++) if (ir_a[p - 1].op == IR_CALL) { int d = ra_depth[p] > 4 ? 4 : ra_depth[p]; long w = 2; while (d--) w *= 8; cost += w; }
        if (wt > cost) { for (int k = 0; k < IR_NCL; k++) RG_TRY(IR_CL[k]); if (pick >= 0) *sv = 1; }
    }
    return pick;
}
/* The order above (weight per length) fills the callee-saved registers with short values first, and a value that is used all over a big function can end up in memory
 * although it is worth more than everything in its way: such a value takes the register, and what lived there looks for another place. */
static void ra_swap(const int *order, int nu) {
    int cd[48], nc = 0, nr = ir_nofp ? 6 : 5;
    for (int q = 0; q < nu; q++) {                      /* the heaviest values in memory that live across calls */
        int u = order[q], out = 0, k;
        if (ir_fl[u] || !ru_x[u] || ru_w[u] < 8) continue;
        for (int v = u; v >= 0 && !out; v = ru_nx[v]) if (ir_loc[v] >= 0 || (ir_shp > 0 && v < ir_np) || ir_ra[v]) out = 1;
        if (out) continue;
        if (nc < 48) k = nc++; else if (ru_w[cd[47]] < ru_w[u]) k = 47; else continue;
        for (; k > 0 && ru_w[cd[k - 1]] < ru_w[u]; k--) cd[k] = cd[k - 1];
        cd[k] = u;
    }
    if (!nc) return;
    int nv = ir_nv, *at = malloc(sizeof(int) * (size_t)(nv + 1) * 2), *ev = at + nv + 1, n = 0;
    if (!at) ir_bail();
    for (int v = 0; v < nv; v++) if (ru_p[v] >= 0 && !ir_fl[v] && ir_loc[v] >= 0 && IR_ISCS(ir_loc[v])) at[n++] = v;
    for (int q = 0; q < nc; q++) {
        int u = cd[q], best = -1;
        long bw = 0;
        for (int k = 0; k < nr; k++) {
            int r = IR_CS[k];
            long w = 0;
            if (rg_hit(ra_occ + ra_W * (size_t)r, ru_h[u])) for (int i = 0; i < n && w < ru_w[u]; i++) if (ir_loc[at[i]] == r && ru_meet(rg_h[at[i]], ru_h[u])) w += ir_wt[at[i]];
            if (best < 0 || w < bw) { best = r; bw = w; }
        }
        if (bw + (bw >> 2) + 4 >= ru_w[u]) continue;
        int ne = 0;
        for (int i = 0; i < n; i++) if (ir_loc[at[i]] == best && ru_meet(rg_h[at[i]], ru_h[u])) { ev[ne++] = at[i]; ir_loc[at[i]] = -1; ir_sv[at[i]] = 0; }
        u64 *o = ra_occ + ra_W * (size_t)best;
        memset(o, 0, ra_W * 8);
        int j = 0;
        for (int i = 0; i < n; i++) if (ir_loc[at[i]] >= 0) { if (ir_loc[at[i]] == best) rg_take(o, rg_h[at[i]]); at[j++] = at[i]; }
        n = j;
        for (int v = u; v >= 0; v = ru_nx[v]) { ir_loc[v] = best; at[n++] = v; }
        rg_take(o, ru_h[u]);
        ir_csused |= 1 << best;
        for (int i = 1; i < ne; i++) { int v = ev[i], k = i; for (; k > 0 && ir_wt[ev[k - 1]] < ir_wt[v]; k--) ev[k] = ev[k - 1]; ev[k] = v; }
        for (int i = 0; i < ne; i++) {
            int v = ev[i], sv = 0, r = ra_pick(v, rg_h[v], rg_hit(ra_calls, rg_h[v]), ir_wt[v], ra_hr[v], NULL, 0, &sv);
            if (r < 0) continue;
            ir_loc[v] = r; ir_sv[v] = (u8)sv;
            rg_take(ra_occ + ra_W * (size_t)r, rg_h[v]);
            if (IR_ISCS(r)) { ir_csused |= 1 << r; at[n++] = v; }
        }
    }
    free(at);
}
/* cand: the values that want a register, hr: the register a value travels in (or -1); fills ir_loc, ir_sv, ir_csused */
/* A parameter that lives in the frame is still in the register it came in until something writes that register: read it there. */
static int ir_skipn;                    /* instructions the last one emitted took along */
static int hp_v[16], hp_n;
static void hp_init(void) {
    hp_n = 0;
    for (int r = 0; r < 16; r++) hp_v[r] = -1;
    if (vt_xm & 256) return;
    for (int i = 0; i < ir_npv; i++) {
        if (ir_pvcls[i] || ir_pvidx[i] > 5) continue;
        int r = ARG_REGS[ir_pvidx[i]], v = ir_pvv[i], ok = r != RCX && r != RDX && ir_loc[v] < 0 && !ir_imm[v] && !ir_ra[v] && !ir_fl[v];
        for (int k = 0; k < ir_npv && ok; k++) if (!ir_pvcls[k] && ir_loc[ir_pvv[k]] == r) ok = 0;
        if (ok) { hp_v[r] = v; hp_n++; }
    }
}
static void ir_emit(IrIns *i, int lret, int last);
static void hp_emit(int i, int lret, int last) {
    if (!hp_n) { ir_emit(&ir_a[i], lret, last); return; }
    for (int r = 0; r < 16; r++) if (hp_v[r] >= 0) {
        for (int k = i; k < ir_n && k < i + 6; k++) if (ir_a[k].d == hp_v[r] || ir_a[k].c == hp_v[r]) { hp_v[r] = -1; hp_n--; break; }
        if (hp_v[r] >= 0) ir_loc[hp_v[r]] = r;
    }
    ir_emit(&ir_a[i], lret, last);
    int kill = 0;
    for (int k = i; k <= i + ir_skipn && k < ir_n; k++) { int o = ir_a[k].op; if (o == IR_LABEL || o == IR_CALL || o == IR_COPY || o == IR_JTAB) kill = 1; }
    for (int r = 0; r < 16; r++) if (hp_v[r] >= 0) {
        int dead = kill;
        ir_loc[hp_v[r]] = -1;
        for (int k = i; k <= i + ir_skipn && k < ir_n; k++) if (ir_a[k].d >= 0 && !ir_fl[ir_a[k].d] && ir_loc[ir_a[k].d] == r) dead = 1;
        if (dead) { hp_v[r] = -1; hp_n--; }
    }
}
static void rg_alloc(int *cand, int no, const int *hr, const int *depth) {
    int *rx = calloc((size_t)ir_nv + 1, sizeof(int));
    if (!rx) ir_bail();
    if (!(vt_xm & 32)) {                    /* made by the instruction before a return and read by nothing else: straight into rax (every operation can leave its result there) */
        for (int i = 0; i + 1 < ir_n; i++) {
            IrIns *x = &ir_a[i], *r = x + 1;
            while (r->op == IR_CONST && IR_IMM_OK(r->d) && r + 1 < ir_a + ir_n) r++;
            if (x->d >= ir_np && !ir_fl[x->d] && x->op != IR_CALL && x->op != IR_SEL && r->op == IR_RET && r->a == x->d && r->c < 0) rx[x->d]++;
            else if (x->op == IR_CALL && x->d >= ir_np && !ir_fl[x->d] && !(vt_xm & 128) && ir_nu[x->d] == 1 && ir_nd[x->d] == 1 && !r->sg && r->a == x->d &&      /* a result that the next instruction takes stays in rax */
                     (((r->op == IR_CJMP || r->op == IR_SETCC) && r->w >= 32 && IR_IMM_OK(r->b)) || r->op == IR_EXT || (r->op == IR_LOAD && r->c < 0) || (r->op == IR_BIN && r->k <= B_XOR && r->k != B_MUL && IR_IMM_OK(r->b)))) rx[x->d]++;
        }
        if (!(vt_xm & 1024)) {              /* the address of a slot that only calls take: made in the argument register */
            int *ac = calloc((size_t)ir_nv + 1, sizeof(int));
            if (!ac) ir_bail();
            for (int i = 0; i < ir_n; i++) if (ir_a[i].op == IR_CALL) for (int k = 0; k < ir_a[i].nargs; k++) if ((ir_a[i].args[ir_a[i].nargs + k] & 15) == 0) ac[ir_a[i].args[k]]++;
            for (int i = 0; i < ir_n; i++) { int d = ir_a[i].d; if (ir_a[i].op == IR_ADDRSLOT && d >= 0 && ir_nd[d] == 1 && ac[d] == ir_nu[d]) rx[d] = -2; }
            free(ac);
        }
        if (!(vt_xm & 32768)) for (int i = 0; i < ir_n; i++) if (ir_a[i].op == IR_CALL && !ir_a[i].sym) {      /* the target of an indirect call, made shortly before it: in r11 */
            IrIns *x = &ir_a[i];
            int v = -1, q = i - 1;
            for (int k = 0; k < x->nargs; k++) if ((x->args[x->nargs + k] & 15) == 5) v = x->args[k];
            if (v < ir_np || ir_fl[v] || ir_nd[v] != 1 || ir_nu[v] != 1) continue;
            for (; q >= 0 && q > i - 24 && ir_a[q].d != v; q--) if (ir_a[q].op == IR_LABEL || ir_a[q].op == IR_CALL || ir_a[q].op == IR_JTAB) q = -1;
            if (q < 0 || ir_a[q].d != v || (ir_a[q].op != IR_LOAD && ir_a[q].op != IR_MOV && ir_a[q].op != IR_BIN) || ir_a[q].sg) continue;
            rx[v] = -(3 + q);
        }
        int j = 0;
        for (int q = 0; q < no; q++) { int v = cand[q]; if (rx[v] <= -2) continue; if (rx[v] && rx[v] == ir_nd[v] && rx[v] == ir_nu[v]) rx[v] = -1; else cand[j++] = v; }
        no = j;
    }
    int n = ir_n, nv = ir_nv, W = (2 * n + 4 + 63) >> 6, nu = 0;
    size_t z = (size_t)nv + 1;
    int *order = malloc(sizeof(int) * (z * (5 + RG_NH) + 1));
    ra_W = (size_t)W; ra_hr = hr; ra_depth = depth;
    ra_occ = malloc((size_t)W * 8 * 33); ra_calls = ra_occ + ra_W * 32;
    ro_k = malloc((sizeof(double) + sizeof(long)) * z);
    if (!ra_occ || !order || !ro_k) ir_bail();
    ru_p = order + z; ru_h = ru_p + z; ru_x = ru_h + z; ru_nx = ru_x + z; ra_hint = ru_nx + z; ru_w = (long *)(ro_k + z);
    memset(ra_occ, 0, (size_t)W * 8 * 33);
    for (int i = 0; i < n; i++) if (ir_a[i].op == IR_CALL) BSET(ra_calls, 2 * i + 2);
    for (int v = 0; v < nv; v++) { ru_p[v] = -1; ru_h[v] = rg_h[v]; ru_nx[v] = -1; ru_w[v] = ir_wt[v]; ru_x[v] = 0; }
    for (int q = 0; q < no; q++) { int v = cand[q]; if (ir_fl[v] && ir_ra[v]) continue; ru_p[v] = v; ru_x[v] = rg_hit(ra_calls, rg_h[v]); }
    for (int q = 0; q < nv * RG_NH; q++) ra_hint[q] = -1;
    static int jm = -1; if (jm < 0) { const char *e = getenv("LPCC_JOIN"); jm = e ? atoi(e) : 3; }
    int dm = 0;
    for (int i = 1; i <= n && dm < 4; i++) if (depth[i] > dm) dm = depth[i] > 4 ? 4 : depth[i];
    for (int D = dm; D >= 0; D--) for (int t = 0; t < 2; t++) for (int i = 0; i < n; i++) {           /* inner loops first; copies, then the operand a two-address operation overwrites */
        if ((depth[i + 1] > 4 ? 4 : depth[i + 1]) != D) continue;
        IrIns *x = &ir_a[i];
        int a = -1, b = -1;
        if (!t) { if (x->op == IR_MOV || x->op == IR_FMOV) a = x->a; else if (x->op == IR_SEL) a = x->c; }
        else if ((x->op == IR_BIN && x->sg != 2) || x->op == IR_FBIN || x->op == IR_EXT || (x->op == IR_UN && x->k == UN_BSWAP)) {
            a = x->a;
            if (x->op == IR_BIN && !x->sg && (x->k == B_ADD || x->k == B_MUL || x->k == B_AND || x->k == B_OR || x->k == B_XOR)) b = x->b;
        }
        if (x->d < 0 || ru_p[x->d] < 0) continue;
        for (int s = 0; s < 2; s++, a = b) {
            if (a < 0 || a == x->d || ir_fl[a] != ir_fl[x->d] || ru_p[a] < 0) continue;
            if ((jm >> t & 1) && ru_join(a, x->d)) break;
            for (int k = 0; k < RG_NH; k++) if (ra_hint[a * RG_NH + k] < 0) { ra_hint[a * RG_NH + k] = x->d; break; }
            for (int k = 0; k < RG_NH; k++) if (ra_hint[x->d * RG_NH + k] < 0) { ra_hint[x->d * RG_NH + k] = a; break; }
        }
    }
    for (int q = 0; q < ir_nvv; q++) ru_w[ru_find(ir_vvec[q])] += 1L << 50;
    for (int q = 0; q < no; q++) {
        int v = cand[q], len = 0;
        if (ru_p[v] != v) continue;
        order[nu++] = v;
        for (int r = ru_h[v]; r >= 0; r = rg_a[r].next) len += rg_a[r].e - rg_a[r].s + 2;
        ro_k[v] = (double)ru_w[v] / (double)(len + 6);
    }
    qsort(order, (size_t)nu, sizeof(int), ro_cmp);
    int cs0 = ir_csused;
    for (ra_norx = 0; ra_norx < 2; ra_norx++) {
        memset(ra_occ, 0, (size_t)W * 8 * 32);
        for (int i = 0; i < n; i++) {
            IrIns *x = &ir_a[i];
            int p = i + 1;
            int bad = x->op == IR_CALL || x->op == IR_COPY || (x->op == IR_JTAB && !x->k) || (x->op == IR_RET && x->c >= 0) || (x->op == IR_BIN && (x->k == B_DIV || x->k == B_UDIV || x->k == B_MOD || x->k == B_UMOD || x->k == B_MULH || x->k == B_SMULH));
            if (x->op == IR_CALL && !(vt_xm & 2048)) { bad = 0; for (int k = 0; k < x->nargs; k++) if ((x->args[x->nargs + k] & 15) == 4) bad = 1; if (!bad) for (int k = 2 * p; k <= 2 * p + 1; k++) BSET(ra_occ + ra_W * RDX, k); }
            if (bad) for (int k = 2 * p - 1; k <= 2 * p + 1; k++) BSET(ra_occ + ra_W * RDX, k);
            if (x->op == IR_CALL && !x->sym) for (int m = 0; m < x->nargs; m++) if ((x->args[x->nargs + m] & 15) == 5 && rx[x->args[m]] <= -3) for (int k = 2 * (-3 - rx[x->args[m]] + 1); k < 2 * p; k++) BSET(ra_occ + ra_W * 11, k);
            if (x->op == IR_CALL && !x->sym) for (int k = 2 * p - 1; k <= 2 * p + 1; k++) BSET(ra_occ + ra_W * 11, k);
        }
        for (int v = 0; v < nv; v++) { ir_loc[v] = -1; ir_sv[v] = 0; }
        ir_csused = cs0;
        for (int r = 0; r < 16; r++) ra_soft[r] = -1;
        if (!(vt_xm & 16)) for (int v = 0; v < ir_np; v++) if (!ir_fl[v] && hr[v] >= 0 && ru_p[v] >= 0) { int u = ru_find(v); if (!ru_x[u]) ra_soft[hr[v]] = u; }
        for (int q = 0; q < nu; q++) {
            int u = order[q], fl = ir_fl[u], one = ru_nx[u] < 0;
            if (fl && ru_x[u]) continue;
            if (!fl) for (int r = 0; r < 16; r++) if (ra_soft[r] == u) ra_soft[r] = -1;
            for (int whole = 1; whole >= 0; whole--) {          /* the unit, or if that finds nothing its members */
                int hv = -1, hs[16], nh = 0, any = 0;
                for (int v = u; v >= 0; v = ru_nx[v]) {
                    if (!whole) { hv = -1; nh = 0; }
                    if (hv < 0) hv = hr[v];
                    for (int k = 0; k < RG_NH; k++) { int h = ra_hint[v * RG_NH + k]; if (h >= 0 && nh < 16) { int l = ir_loc[h] >= 0 ? ir_loc[h] : -1; if (l >= 0) hs[nh++] = l; } }
                    if (whole) continue;
                    int sv = 0, r = ra_pick(v, rg_h[v], ru_x[u], ir_wt[v], hv, hs, nh, &sv);
                    if (r < 0) continue;
                    ir_loc[v] = r; ir_sv[v] = (u8)sv;
                    rg_take(ra_occ + (fl ? ra_W * 16 : 0) + ra_W * (size_t)r, rg_h[v]);
                    if (!fl && IR_ISCS(r)) ir_csused |= 1 << r;
                }
                if (!whole) break;
                int sv = 0, r = ra_pick(u, ru_h[u], ru_x[u], ru_w[u], hv, hs, nh, one ? &sv : NULL);
                if (r >= 0) {
                    for (int v = u; v >= 0; v = ru_nx[v]) { ir_loc[v] = r; ir_sv[v] = (u8)sv; }
                    rg_take(ra_occ + (fl ? ra_W * 16 : 0) + ra_W * (size_t)r, ru_h[u]);
                    if (!fl && IR_ISCS(r)) ir_csused |= 1 << r;
                    any = 1;
                }
                if (any || one) break;
            }
        }
        if (!(vt_xm & 262144)) ra_swap(order, nu);
        int conflict = 0;           /* a spilled index is loaded into rdx */
        if (!ra_norx) for (int i = 0; i < n && !conflict; i++) {
            IrIns *x = &ir_a[i];
            int p = i + 1;
            if (!((x->op == IR_LOAD || x->op == IR_STORE || x->op == IR_FLOAD || x->op == IR_FSTORE || x->op == IR_RMW || ((x->op == IR_FBIN || x->op == IR_BIN || x->op == IR_CJMP || x->op == IR_SETCC) && x->sg == 1)) && x->c >= 0 && ir_loc[x->c] < 0)) continue;
            for (int k = 2 * p - 1; k <= 2 * p + 1; k++) if (BGET(ra_occ + ra_W * RDX, k)) conflict = 1;
        }
        if (!conflict) break;
    }
    for (int v = 0; v < nv; v++) if (rx[v] == -1) ir_loc[v] = RAX; else if (rx[v] <= -3) ir_loc[v] = 11;
    free(rx); free(ra_occ); free(order); free(ro_k); ro_k = NULL;
}
