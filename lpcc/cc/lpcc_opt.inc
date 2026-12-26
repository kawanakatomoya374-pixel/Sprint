/* lpcc_opt.inc -- value numbering, dead code by liveness and scalar replacement of small aggregates (included by lpcc_ir.inc).
 * The IR is not in SSA form: a value number says what a virtual register holds at one point of an extended basic block (a label ends it), and a
 * register is used in place of another only while it still holds that value number. */


static int ox_ops(IrIns *i, int **p) {  /* every operand the instruction reads (the operands of ir_uses and the call arguments) */
    int n = 0;
    switch (i->op) {
    case IR_MOV: case IR_EXT: case IR_UN: case IR_FUN: case IR_FMOV: case IR_I2F: case IR_F2I: case IR_F2F: case IR_FSPLAT: case IR_VSPLATI: case IR_VHSUM: case IR_XBIT: case IR_FHI: case IR_JTAB: p[n++] = &i->a; break;
    case IR_FLOAD: case IR_LOAD: if (i->a >= 0) p[n++] = &i->a; if (i->c >= 0) p[n++] = &i->c; break;
    case IR_FSTORE: case IR_STORE: if (i->a >= 0) p[n++] = &i->a; p[n++] = &i->b; if (i->c >= 0) p[n++] = &i->c; break;
    case IR_FBIN: if (i->sg) { p[n++] = &i->a; if (i->b >= 0) p[n++] = &i->b; if (i->c >= 0) p[n++] = &i->c; break; }      /* fall through */
    case IR_BIN: case IR_SETCC: case IR_VIOP: case IR_FPACK: case IR_CJMP: case IR_COPY: p[n++] = &i->a; p[n++] = &i->b; break;
    case IR_SEL: p[n++] = &i->a; p[n++] = &i->b; p[n++] = &i->c; p[n++] = &i->d; break;
    case IR_RET: if (i->a >= 0) p[n++] = &i->a; if (i->c >= 0) p[n++] = &i->c; break;
    case IR_CALL: for (int k = 0; k < i->nargs; k++) p[n++] = &i->args[k]; break;
    }
    return n;
}
#define OX_MAXOPS 64

/* ---- value numbering ---- */
typedef struct { u8 op, k, w, sg, cc, kc, zx, sx; int a, b, lab, h, h2, next, born, oslot; i64 imm, kv, ooff; Id *sym, *osym; } Vn;
typedef struct { int a, c, lab, sz, dv, fromst; u8 cc, kind, fl; i64 imm; Id *sym; } Vm;
static Vn *vt; static int vt_n, vt_cap;
static int *vt_of, *vt_st, vt_blk, vt_nv;       /* the value number a register holds, valid when vt_st is the current block */
static int *vt_defs, *vt_di;
static int vt_hash[1024], vt_hst[1024];
static Vm vm_a[32]; static int vm_n, vm_x, vt_call;
static IrIns *vo_a; static int vo_n, vo_cap;
static u8 *vt_esc;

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
static int vn_bits(u64 v) { int b = 0; while (b < 64 && v >> b) b++; return b; }
static void vn_setk(Vn *n, i64 v) { n->kc = 1; n->kv = v; n->zx = (u8)(v < 0 ? 64 : vn_bits((u64)v)); n->sx = (u8)(vn_bits((u64)(v < 0 ? ~v : v)) + 1); if (n->sx > 64) n->sx = 64; }
static void vn_grow(void) {             /* the tables follow new registers */
    if (ir_nv < vt_nv) return;
    int nc = ir_nv * 2 + 64;
    vt_of = realloc(vt_of, sizeof(int) * (size_t)nc); vt_st = realloc(vt_st, sizeof(int) * (size_t)nc); vt_defs = realloc(vt_defs, sizeof(int) * (size_t)nc); vt_di = realloc(vt_di, sizeof(int) * (size_t)nc);
    if (!vt_of || !vt_st || !vt_defs || !vt_di) ir_bail();
    for (int v = vt_nv; v < nc; v++) { vt_st[v] = 0; vt_defs[v] = 0; vt_di[v] = -1; }
    vt_nv = nc;
}
/* what is known about the result of an instruction, whatever its operands are */
static void vn_range(Vn *n, const IrIns *x) {
    switch (x->op) {
    case IR_CONST: vn_setk(n, x->imm); break;
    case IR_LOAD: switch (x->k) { case LD_BZ: n->zx = 8; n->sx = 9; break; case LD_WZ: n->zx = 16; n->sx = 17; break; case LD_BS: n->sx = 8; break; case LD_WS: n->sx = 16; break; case LD_SD: n->sx = 32; break; case LD_D: n->zx = 32; n->sx = 33; break; } break;
    case IR_EXT: if (x->sg) n->sx = x->w; else { n->zx = x->w; n->sx = (u8)(x->w + 1); } break;
    case IR_SETCC: n->zx = 1; n->sx = 2; break;
    case IR_UN: if (x->k != UN_BSWAP) { n->zx = 7; n->sx = 8; } else if (x->w == 32) { n->zx = 32; n->sx = 33; } break;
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
static int vn_of(int v) {
    if (v >= vt_nv) vn_grow();
    if (vt_st[v] == vt_blk) return vt_of[v];
    int n = vn_new();
    vt[n].h = v;
    vt_st[v] = vt_blk; vt_of[v] = n;
    vn_facts(n, v);
    return n;
}
static int vn_live(int h, int n) { return h >= 0 && vt_st[h] == vt_blk && vt_of[h] == n; }
static int vn_holder(int n) {
    if (vn_live(vt[n].h, n)) return vt[n].h;
    if (vn_live(vt[n].h2, n)) { vt[n].h = vt[n].h2; return vt[n].h; }
    return -1;
}
static void vn_def(int d, int n) {
    if (d >= vt_nv) vn_grow();
    vt_st[d] = vt_blk; vt_of[d] = n;
    int h = vn_holder(n);
    if (h < 0) vt[n].h = d;
    else if (h != d) { if (vt_defs[d] > 1 && vt_defs[h] == 1 && !vt[n].kc) { vt[n].h2 = h; vt[n].h = d; } else if (!vn_live(vt[n].h2, n)) vt[n].h2 = d; }     /* prefer the variable to the temporary it was copied from */
}
static unsigned vn_h(int op, int k, int a, int b, i64 imm) { u64 x = (u64)op * 31 + (u64)k; x = x * 1000003 ^ (u64)a; x = x * 1000003 ^ (u64)b; x = x * 1000003 ^ (u64)imm; return (unsigned)(x ^ x >> 21) & 1023; }
static int vn_find(const IrIns *x, int a, int b, i64 imm, unsigned h) {
    if (vt_hst[h] != vt_blk) { vt_hst[h] = vt_blk; vt_hash[h] = -1; }
    for (int n = vt_hash[h]; n >= 0; n = vt[n].next) {
        Vn *t = &vt[n];
        if (t->op == x->op && t->k == x->k && t->w == x->w && t->sg == x->sg && t->cc == x->cc && t->a == a && t->b == b && t->imm == imm && t->sym == x->sym) return n;
    }
    return -1;
}
static int vn_add(const IrIns *x, int a, int b, i64 imm, unsigned h) {
    int n = vn_new();
    Vn *t = &vt[n];
    t->op = x->op; t->k = x->k; t->w = x->w; t->sg = x->sg; t->cc = x->cc; t->a = a; t->b = b; t->imm = imm; t->sym = x->sym;
    if (vt_hst[h] != vt_blk) { vt_hst[h] = vt_blk; vt_hash[h] = -1; }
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
    vt_st[d] = vt_blk; vt_of[d] = n; vt[n].h = d;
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
    vm_n = q; vt_call++;
}
/* which slots have an address that leaves the memory operands (needs vt_defs / vt_di) */
static void vn_escapes(void) {
    memset(vt_esc, 0, (size_t)ir_nslots + 1);
    for (int s = 0; s < ir_nslots; s++) if (ir_slots[s].fixed) vt_esc[s] = 0;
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
    *out = w == 32 ? (i64)(int)(u32)r : (i64)r;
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
        if (x->sg ? (vt[n].sx <= x->w || vt[n].zx < x->w) : vt[n].zx <= x->w) { if (vt[n].op == IR_BIN || vt[n].op == 0) ir_zxrel = 1; vn_mkmov(x, src); }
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
    if (a && b && vn_foldbin(k, w, ka, kb, &r)) { vn_mkconst(x, r); return; }
    if (a && !b && (k == B_ADD || k == B_MUL || k == B_AND || k == B_OR || k == B_XOR)) { int q = x->a; x->a = x->b; x->b = q; kb = ka; b = 1; a = 0; }
    if (vn_of(x->a) == vn_of(x->b)) {
        if (k == B_SUB || k == B_XOR) { vn_mkconst(x, 0); return; }
        if (k == B_AND || k == B_OR) { vn_mkmov(x, x->a); return; }
    }
    if (!b) return;
    if (w == 32 && k <= B_XOR) kb = (int)kb;
    if (k == B_SUB && kb != -2147483647LL - 1 && kb != (i64)(1ULL << 63)) { k = x->k = B_ADD; kb = -kb; x->b = vn_kreg(kb); }
    if (kb == 0) {
        if (k == B_ADD || k == B_OR || k == B_XOR || k == B_SHL || k == B_SHR || k == B_SAR || k == B_ROL) { vn_mkmov(x, x->a); return; }
        if (k == B_MUL || k == B_AND) { vn_mkconst(x, 0); return; }
    }
    if (kb == 1 && k == B_MUL) { vn_mkmov(x, x->a); return; }
    if (kb == -1 && k == B_AND) { vn_mkmov(x, x->a); return; }
    if (k == B_MUL && kb > 0 && (kb & (kb - 1)) == 0) { int s = 0; while ((1LL << s) < kb) s++; k = x->k = B_SHL; kb = s; x->b = vn_kreg(s); }
    Vn *e = &vt[vn_of(x->a)];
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
        if (k == e->k && (k == B_ADD || k == B_AND || k == B_OR || k == B_XOR || k == B_MUL) && vn_foldbin(k, w, c1, kb, &r)) { if (w == 64 && !ir_fits(r) && ir_fits(kb)) return; x->a = ha; x->b = vn_kreg(r); vn_simplify(x); return; }
        if (k == e->k && (k == B_SHL || k == B_SHR || k == B_SAR)) {
            i64 s = (c1 & (w - 1)) + (kb & (w - 1));
            if (s < w) { x->a = ha; x->b = vn_kreg(s); return; }
            if (k != B_SAR) { vn_mkconst(x, 0); return; }
        }
    }
}
static int ir_lvn(int first) {
    int nv = ir_nv, changed = 0;
    if (!ir_n) return 0;
    if (!vt_esc) { vt_esc = malloc(IR_MAXSL + 8); if (!vt_esc) ir_bail(); }
    vn_grow();
    for (int v = 0; v < vt_nv; v++) { vt_defs[v] = 0; vt_di[v] = -1; }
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
    vn_escapes();
    vo_n = 0; vt_blk++; vt_n = 0; vm_n = 0; vm_x = 0;
    int dead = 0;
    for (int i = 0; i < ir_n; i++) {
        IrIns y = ir_a[i], *x = &y;
        if (x->op == IR_LABEL) {
            if (x->lab >= ir_lab0 && !lref[x->lab - ir_lab0]) { changed = 1; continue; }       /* nobody jumps here */
            dead = 0; vt_blk++; vt_n = 0; vm_n = 0; vm_x = 0;
            vo_put(x);
            continue;
        }
        if (dead) { free(x->args); changed = 1; continue; }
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
            int fl = x->op == IR_FLOAD, m = ir_volf || x->k == 8 && fl ? -1 : vm_find(&key, fl);
            if (m >= 0) {
                Vm *e = &vm_a[m];
                int h = vn_holder(e->dv);
                IrIns z; memset(&z, 0, sizeof z); z.b = z.c = -1; z.d = x->d; z.a = h;
                int ok = h >= 0 && ir_fl[h] == ir_fl[x->d];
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
            if (!ir_volf && !(fl && x->k == 8)) { key.dv = n; key.fl = (u8)fl; key.kind = x->k; key.fromst = 0; vm_put(&key); }
            break;
        }
        case IR_STORE: case IR_FSTORE: {
            Vm key;
            vm_key(&key, x);
            int fl = x->op == IR_FSTORE, vn = vn_of(x->b);
            if (!ir_volf && !(fl && x->k == 8)) {
                int m = vm_find(&key, fl);
                if (m >= 0 && vm_a[m].dv == vn) { changed = 1; break; }        /* the memory holds it already */
            }
            vm_kill(&key);
            vo_put(x);
            if (!ir_volf && !(fl && x->k == 8)) { key.dv = vn; key.fl = (u8)fl; key.kind = 0; key.fromst = 1; vm_put(&key); }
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
            if (x->c >= 0) { int n = vn_new(); vt_st[x->c] = vt_blk; vt_of[x->c] = n; }         /* only the copy after the call reads it: it never stands for the value */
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
                if (r >= 0 && !step) { changed = 1; vn_mkmov(x, r); if (r != x->d) { vo_put(x); vn_def(x->d, n); } break; }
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
    if (vo_n > ir_cap) { ir_cap = vo_n + 64; ir_a = realloc(ir_a, sizeof(IrIns) * (size_t)ir_cap); if (!ir_a) ir_bail(); }
    memcpy(ir_a, vo_a, sizeof(IrIns) * (size_t)vo_n);
    ir_n = vo_n;
    return changed;
}

/* ---- dead definitions, by liveness over the basic blocks ---- */
static void ir_dce(void) {
    int n = ir_n, nv = ir_nv, nb = 0;
    if (!n) return;
    int nlab = labpos.n - ir_lab0;
    int *bs = malloc(sizeof(int) * (size_t)(n + 2)), *lb = malloc(sizeof(int) * (size_t)(nlab + 1)), *gi = malloc(sizeof(int) * (size_t)nv), *st = calloc((size_t)nv, sizeof(int)), *gl = malloc(sizeof(int) * (size_t)nv);
    if (!bs || !lb || !gi || !st || !gl) ir_bail();
    for (int l = 0; l < nlab; l++) lb[l] = -1;
    for (int i = 0; i < n; i++) {
        int o = ir_a[i].op, po = i ? ir_a[i - 1].op : IR_JMP;
        if (!i || o == IR_LABEL && po != IR_LABEL || po == IR_JMP || po == IR_CJMP || po == IR_JTAB || po == IR_RET) bs[nb++] = i;
        if (o == IR_LABEL && ir_a[i].lab >= ir_lab0) lb[ir_a[i].lab - ir_lab0] = nb - 1;
    }
    bs[nb] = n;
    int ng = 0;
    for (int v = 0; v < nv; v++) gi[v] = -1;
    for (int b = 0; b < nb; b++) for (int i = bs[b]; i < bs[b + 1]; i++) {           /* registers read before the block writes them */
        IrIns *x = &ir_a[i];
        int *p[OX_MAXOPS], k = ox_ops(x, p);
        for (int q = 0; q < k; q++) if (st[*p[q]] != b + 1 && gi[*p[q]] < 0) { gl[ng] = *p[q]; gi[*p[q]] = ng++; }
        if (x->d >= 0 && x->op != IR_SEL) st[x->d] = b + 1;
        if (x->op == IR_CALL && x->c >= 0) st[x->c] = b + 1;
    }
    int W = (ng + 63) >> 6;
    if (!W) W = 1;
    if ((i64)W * nb > 4000000) { free(bs); free(lb); free(gi); free(st); free(gl); return; }
    u64 *in = calloc((size_t)W * (size_t)nb * 3 + (size_t)W, 8), *use = in + (size_t)W * (size_t)nb, *def = use + (size_t)W * (size_t)nb, *cur = def + (size_t)W * (size_t)nb;
    if (!in) ir_bail();
#define BSET(m, v) ((m)[(v) >> 6] |= 1ULL << ((v) & 63))
#define BCLR(m, v) ((m)[(v) >> 6] &= ~(1ULL << ((v) & 63)))
#define BGET(m, v) ((m)[(v) >> 6] >> ((v) & 63) & 1)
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
#define LIVEOUT(b) do { \
        memset(cur, 0, (size_t)W * 8); \
        IrIns *z = &ir_a[bs[(b) + 1] - 1]; \
        if (z->op != IR_JMP && z->op != IR_JTAB && z->op != IR_RET && (b) + 1 < nb) for (int w = 0; w < W; w++) cur[w] |= in[(size_t)W * (size_t)((b) + 1) + (size_t)w]; \
        if ((z->op == IR_JMP || z->op == IR_CJMP || z->op == IR_JTAB) && z->lab >= ir_lab0 && lb[z->lab - ir_lab0] >= 0) { u64 *s = in + (size_t)W * (size_t)lb[z->lab - ir_lab0]; for (int w = 0; w < W; w++) cur[w] |= s[w]; } \
        if (z->op == IR_JTAB) for (int q = 0; q < z->ntab; q++) if (z->args[q] >= ir_lab0 && lb[z->args[q] - ir_lab0] >= 0) { u64 *s = in + (size_t)W * (size_t)lb[z->args[q] - ir_lab0]; for (int w = 0; w < W; w++) cur[w] |= s[w]; } \
    } while (0)
    for (int again = 1; again;) {
        again = 0;
        for (int b = nb - 1; b >= 0; b--) {
            LIVEOUT(b);
            u64 *t = in + (size_t)W * (size_t)b, *u = use + (size_t)W * (size_t)b, *d = def + (size_t)W * (size_t)b;
            for (int w = 0; w < W; w++) { u64 v = u[w] | (cur[w] & ~d[w]); if (v != t[w]) { t[w] = v; again = 1; } }
        }
    }
    /* backwards through every block: a pure instruction whose result nobody reads goes, and what only it read goes with it */
    for (int v = 0; v < nv; v++) st[v] = 0;             /* st[v] == b + 1: v is live here (registers used inside one block only) */
    for (int b = nb - 1; b >= 0; b--) {
        LIVEOUT(b);
        for (int i = bs[b + 1] - 1; i >= bs[b]; i--) {
            IrIns *x = &ir_a[i];
            if (x->d >= 0) {
                int g = gi[x->d], lv = g >= 0 ? (int)BGET(cur, g) : st[x->d] == b + 1;
                if (!lv && (ir_pure(x) || x->op == IR_SEL || x->op == IR_BIN)) { x->op = IR_JMP; x->lab = -1; x->d = -1; x->a = x->b = x->c = -1; continue; }
                if (!lv && x->op == IR_CALL && x->c < 0) x->d = -1;
                else if (x->op != IR_SEL) { if (g >= 0) BCLR(cur, g); else st[x->d] = 0; }
            }
            if (x->op == IR_CALL && x->c >= 0) { if (gi[x->c] >= 0) BCLR(cur, gi[x->c]); else st[x->c] = 0; }
            int *p[OX_MAXOPS], k = ox_ops(x, p);
            for (int q = 0; q < k; q++) { int v = *p[q]; if (gi[v] >= 0) BSET(cur, gi[v]); else st[v] = b + 1; }
        }
    }
    free(in); free(bs); free(lb); free(gi); free(st); free(gl);
    int j = 0;
    for (int i = 0; i < n; i++) { if (ir_a[i].op == IR_JMP && ir_a[i].lab == -1) continue; ir_a[j++] = ir_a[i]; }
    ir_n = j;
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
    for (int i = 0; i < n; i++) { if (ir_a[i].op == IR_JMP && ir_a[i].lab == -1) continue; ir_a[j++] = ir_a[i]; }
    ir_n = j;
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
    if (!ir_nslots || ir_volf) return 0;
    int any = 0;
    for (int s = 0; s < ir_nslots; s++) if (!ir_slots[s].fixed && ir_slots[s].size <= SR_MAX) any = 1;
    if (!any) return 0;
    if (!vt_esc) { vt_esc = malloc(IR_MAXSL + 8); if (!vt_esc) ir_bail(); }
    vn_grow();
    for (int v = 0; v < vt_nv; v++) { vt_defs[v] = 0; vt_di[v] = -1; }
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
            if (m < 0 || o < 0 || o + sz > SR_MAX || sz > 8 || x->k == 8 && f) { s->cand = 0; continue; }
            if (!s->cand) continue;
            s->acc[o] |= (u8)sz; s->direct = 1;
            if (f) s->fk[o] |= (u8)sz;
            if (x->op == IR_STORE || x->op == IR_FSTORE) for (int q = 0; q < sz; q++) s->wr[o + q] = 1;
        } else if (x->op == IR_COPY) {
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
    if (vo_n > ir_cap) { ir_cap = vo_n + 64; ir_a = realloc(ir_a, sizeof(IrIns) * (size_t)ir_cap); if (!ir_a) ir_bail(); }
    memcpy(ir_a, vo_a, sizeof(IrIns) * (size_t)vo_n);
    ir_n = vo_n;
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
        else if (x->lab && (x->op == IR_LOAD || x->op == IR_STORE || x->op == IR_FLOAD || x->op == IR_FSTORE || (x->op == IR_FBIN && x->sg))) used[x->lab - 1] = 1;
    }
    for (int s = 0; s < ir_nslots; s++) if (used[s]) any = 1; else if (!ir_slots[s].fixed) { ir_slots[s].size = 0; ir_slots[s].al = 1; }
    if (!any) ir_nslots = 0;
}
