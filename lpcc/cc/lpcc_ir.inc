/* lpcc_ir.inc -- function-level IR (see lpcc/IR_PLAN.md).
 * S1/S2: the body of a function that fits a small subset (integer/pointer scalars, calls, if/loops) is turned into
 * virtual-register code first and emitted afterwards; every virtual register lives in a frame slot for now (no register
 * allocation yet). Anything outside the subset makes the builder give up before any code is emitted, and the one-pass
 * compiler takes over. Switch: LPCC_IR=1 (on by default; LPCC_IR=0 turns it off). */

enum { IR_CONST, IR_MOV, IR_BIN, IR_UN, IR_EXT, IR_SETCC, IR_CJMP, IR_JMP, IR_LABEL, IR_LOAD, IR_STORE, IR_ADDRSYM, IR_CALL, IR_RET, IR_ADDRSLOT, IR_COPY, IR_JTAB, IR_FCONST, IR_FMOV, IR_FBIN, IR_FLOAD, IR_FSTORE, IR_I2F, IR_F2I, IR_F2F, IR_FSPLAT, IR_VIOP, IR_VSPLATI, IR_VHSUM, IR_FUN, IR_SEL, IR_FPACK, IR_FHI, IR_XBIT, IR_RMW };
enum { UN_BSF, UN_BSR, UN_BSWAP };       /* IR_UN; IR_FUN: k = 0 sqrt, else the rounding mode of roundsd */
enum { B_ADD, B_SUB, B_MUL, B_AND, B_OR, B_XOR, B_SHL, B_SHR, B_SAR, B_DIV, B_UDIV, B_MOD, B_UMOD, B_MULH, B_ROL, B_SMULH };      /* B_MULH: the high 64 bits of an unsigned 64 x 64 product */
typedef struct { u8 op, k, w, sg, cc, vol; int d, a, b, c, lab, nargs, ntab, *args; i64 imm; Id *sym; } IrIns;   /* args: call operands then their ABI info (nargs + nargs ints), or a jump table (ntab ints); vol: a memory access (or call) of a statement that names something volatile */
typedef struct { Id *id; Type *ty; int v; int slot; Id *lab; } IrVar;
typedef struct { int size, al, off, fixed; } IrSlot;
#define IR_MAXSL 400
static IrSlot ir_slots[IR_MAXSL + 8];
static int ir_nslots;
static Id *ir_atk[256];
static int ir_natk;
typedef struct { int kind, v; Type *ty; int h; } IrE;      /* h: the high half of a 16-byte integer value of kind 0 (v is the low half) */      /* kind: 0 value in v, 1 variable (v is its register), 2 memory at address v, 3 no value */

static int ir_stat_ok, ir_stat_all;
static IrIns *ir_a;
static int ir_zxrel, ir_volf;          /* see lpcc_opt.inc */
static int ir_envb(int id) {          /* debug switches are looked up once: getenv is a linear scan of the environment */
    static const char *const nm[] = {"LPCC_NOCP","LPCC_NOROT","LPCC_NORDX","LPCC_NOSV","LPCC_NORES","LPCC_NOCF","LPCC_NOADC","LPCC_IR_STAT2"};
    static signed char v[8];
    if (!v[id]) v[id] = getenv(nm[id]) ? 2 : 1;
    return v[id] == 2;
}
static int ir_n, ir_cap, ir_nv, ir_lret, ir_nlv;
static int vt_hi;               /* the most registers a function had since vn_reset */
static IrVar ir_lv[512];
static int ir_brk[64], ir_cnt[64], ir_ld;
static Type *ir_ret;
static int ir_hv = -1, ir_rcls[2], ir_rnc;
static int ir_pvv[40], ir_pvcls[40], ir_pvidx[40], ir_npv;
typedef struct { i64 val[256], hi[256]; int lab[256], n, dflt, nrange; } IrSw;
static IrSw ir_sw[8];
static int ir_nsw;
static jmp_buf ir_jb;
static const char *ir_name = "";

/* A cheap token scan: does the function look like it could fit? (the builder still decides) */
static int ir_subset_ok(int t) {
    int depth = 0;
    for (; toks[t].k != T_EOF; t++) {
        const Tok *k = &toks[t];
        if (k->k == T_P && k->u.p == P1('{')) depth++;
        else if (k->k == T_P && k->u.p == P1('}')) { if (--depth == 0) return 1; }
        else if (k->k == T_FLT && k->lg) return 0;      /* a long double constant: the one-pass path */
        else if (k->k == T_ID) {
            if (!k->u.id->kw && (k->u.id->xcls & 2)) { if (getenv("LPCC_IR_STAT")) fprintf(stderr, "ir skip (setjmp-like %s) line %d\n", k->u.id->s, k->line); return 0; }      /* locals must stay in memory */
            if (cx_seen && ((k->u.id->sym && cx_in_type(k->u.id->sym->ty, 0)) || (k->u.id->tag && cx_in_type(k->u.id->tag, 0)))) return 0;     /* complex numbers: the one-pass path */
            switch (k->u.id->kw) {
            case KW_DOUBLE: if (t > 0 && toks[t - 1].k == T_ID && toks[t - 1].u.id->kw == KW_LONG) return 0; break;      /* long double: the one-pass path */
            case KW_COMPLEX: case KW_REAL: case KW_IMAG:
            case KW_ASM:
            case KW_ATOMIC: case KW_GENERIC: case KW_ALIGNAS: case KW_THREAD_LOCAL: if (getenv("LPCC_IR_STAT")) fprintf(stderr, "ir skip (keyword) line %d\n", k->line); return 0;
            }
        }
    }
    return 0;
}

static void ir_bail_at(int src) { if (getenv("LPCC_IR_STAT")) fprintf(stderr, "ir bail %s line %d src %d prev %s tok %s\n", ir_name, toks[tp].line, src, tp > 0 && toks[tp-1].k == T_ID ? toks[tp-1].u.id->s : "-", toks[tp].k == T_ID ? toks[tp].u.id->s : toks[tp].k == T_P ? "<punct>" : toks[tp].k == T_NUM ? "<num>" : "<other>"); longjmp(ir_jb, 1); }
#define ir_bail() ir_bail_at(__LINE__)
static int ir_v0[2], ir_v1[2], ir_vv[2], ir_vlo;      /* the statement looked at last (tokens ir_v0 .. ir_v1), and whether it names something volatile; [1]: the one before it */
static int ir_volt(int t, int k) {
    if (t >= ir_v0[k] && t <= ir_v1[k]) return ir_vv[k];
    int a = t, b = t, v = 0;
    while (a > ir_vlo && !(toks[a - 1].k == T_P && toks[a - 1].u.p == P1(';'))) a--;            /* only a ';' ends it: braces may belong to an initialiser */
    while (toks[b].k != T_EOF && !(toks[b].k == T_P && toks[b].u.p == P1(';'))) b++;
    for (int i = a; i < b && !v; i++) v = toks[i].k == T_ID && (toks[i].u.id->vol || toks[i].u.id->kw == KW_VOLATILE);
    ir_v0[k] = a; ir_v1[k] = b; ir_vv[k] = v;
    return v;
}
static int ir_vol(void) { return ir_volt(tp, 0) || (tp > ir_vlo && toks[tp - 1].k == T_P && toks[tp - 1].u.p == P1(';') && ir_volt(tp - 1, 1)); }
static IrIns *ir_new(int op) {
    if (ir_n == ir_cap) { ir_cap = ir_cap ? ir_cap * 2 : 256; ir_a = realloc(ir_a, (size_t)ir_cap * sizeof *ir_a); if (!ir_a) ir_bail(); }
    IrIns *i = &ir_a[ir_n++];
    memset(i, 0, sizeof *i);
    i->op = (u8)op; i->d = i->a = i->b = i->c = -1;
    if (op == IR_LOAD || op == IR_STORE || op == IR_FLOAD || op == IR_FSTORE || op == IR_COPY || op == IR_CALL) i->vol = (u8)(ir_vlo >= 0 && ir_vol());
    return i;
}
static u8 *ir_fl;
static int ir_flcap;
static int ir_vr(void) {
    if (ir_nv >= ir_flcap) { ir_flcap = ir_flcap ? ir_flcap * 2 : 256; ir_fl = realloc(ir_fl, (size_t)ir_flcap); if (!ir_fl) ir_bail(); }
    ir_fl[ir_nv] = 0;
    return ir_nv++;
}
static int ir_vrf(void) { int v = ir_vr(); ir_fl[v] = 1; return v; }
static int ir_isfl(Type *t) { return t->k == K_DOUBLE || t->k == K_FLOAT; }
static int ir_isf32(Type *t) { return t->k == K_FLOAT; }
/* build-time constants: a vreg made by ir_const (or by folding two of them) is defined once and never reassigned */
static u8 *ir_kk; static i64 *ir_kvv; static int ir_kcap;
static void ir_kset(int v, i64 x) {
    if (v >= ir_kcap) { int nc = ir_kcap ? ir_kcap * 2 : 256; while (nc <= v) nc *= 2; ir_kk = realloc(ir_kk, (size_t)nc); ir_kvv = realloc(ir_kvv, (size_t)nc * sizeof(i64)); if (!ir_kk || !ir_kvv) ir_bail(); memset(ir_kk + ir_kcap, 0, (size_t)(nc - ir_kcap)); ir_kcap = nc; }
    ir_kk[v] = 1; ir_kvv[v] = x;
}
static int ir_iskc(int v) { return v >= 0 && v < ir_kcap && ir_kk[v]; }
static int ir_const(i64 v) { int d = ir_vr(); IrIns *i = ir_new(IR_CONST); i->d = d; i->imm = v; ir_kset(d, v); return d; }
static int ir_ext(int a, int bits, int un);
static int ir_bin(int k, int a, int b, int w);
static int ir_bin0(int k, int a, int b, int w) { int d = ir_vr(); IrIns *i = ir_new(IR_BIN); i->k = (u8)k; i->d = d; i->a = a; i->b = b; i->w = (u8)w; return d; }
static void ir_marks(int d) { if (ir_n > 0 && ir_a[ir_n - 1].d == d && ir_a[ir_n - 1].op == IR_BIN && ir_a[ir_n - 1].w == 32) ir_a[ir_n - 1].ntab = 1; }      /* a signed result: overflow is undefined */
static int ir_bink(int k, int a, i64 c, int w) { int kc = ir_const(c); return ir_bin(k, a, kc, w); }
/* division by a constant: shifts for powers of two, else a multiplication by the reciprocal (Hacker's Delight, chapter 10). -1: not worth it */
static int ir_mdv = -1, ir_mda, ir_mdn, ir_mdw; static i64 ir_mdm;      /* the last x % 2^n: its register, x, the instruction after it, the width and 2^n - 1 */
/* `x % 2^n == c` needs no signed remainder: the low bits decide (with the sign when c > 0).  a: the left side; returns the register to compare with c instead */
static int ir_modtest(int a, i64 c, int w) {
    if (a < 0 || a != ir_mdv || w != ir_mdw || c < 0 || c > ir_mdm || (c && w != 32) || ir_mdn > ir_n) return a;
    for (int i = ir_mdn; i < ir_n; i++) if (ir_a[i].op != IR_CONST) return a;
    return ir_bink(B_AND, ir_mda, c ? (i64)(int)((u32)ir_mdm | 0x80000000u) : ir_mdm, w);
}
static int ir_divk(int k, int a, i64 dv, int w) {
    int sg = k == B_DIV || k == B_MOD, md = k == B_MOD || k == B_UMOD, q;
    u64 d = (u64)dv;
    if (w == 32) { d = sg ? (u64)(i64)(int)dv : (u64)(u32)dv; }
    if (ir_iskc(a)) {
        i64 x = ir_kvv[a];
        if (d == 0) return -1;
        if (!sg) { u64 y = w == 32 ? (u64)(u32)x : (u64)x; y = md ? y % d : y / d; return ir_const(w == 32 ? (i64)(int)(u32)y : (i64)y); }
        if (w == 32) x = (int)x;
        if ((i64)d == -1) return -1;
        return ir_const(md ? x % (i64)d : x / (i64)d);
    }
    int neg = sg && (i64)d < 0;
    u64 ad = neg ? 0 - d : d;
    if (ad == 0) return -1;
    if (ad == 1) { if (md) return ir_const(0); if (!neg) return a; int z = ir_const(0); return ir_bin(B_SUB, z, a, w); }
    if ((ad & (ad - 1)) == 0) {
        int sh = 0;
        while ((1ULL << sh) < ad) sh++;
        if (!sg) return md ? ir_bink(B_AND, a, (i64)(ad - 1), w) : ir_bink(B_SHR, a, sh, w);
        if (sh >= w - 1) return -1;
        int t = sh == 1 ? a : ir_bink(B_SAR, a, w - 1, w);              /* the bias: 2^sh - 1 for a negative dividend */
        t = ir_bink(B_SHR, t, w - sh, w);
        int s = ir_bin(B_ADD, a, t, w);
        if (md) { s = ir_bink(B_AND, s, (i64)(ad - 1), w); int r = ir_bin(B_SUB, s, t, w); ir_mdv = r; ir_mda = a; ir_mdn = ir_n; ir_mdw = w; ir_mdm = (i64)(ad - 1); return r; }
        q = ir_bink(B_SAR, s, sh, w);
        if (neg) { int z = ir_const(0); q = ir_bin(B_SUB, z, q, w); }
        return q;
    }
    if (w == 32) {
        int nb = sg ? 31 : 32, s = 0, pre = 0;
        u64 e = ad, M = 0;
        if (!sg) while (!(e & 1)) { e >>= 1; pre++; }
        int ok = 0;
        for (int tryp = 0; tryp < 2 && !ok; tryp++) {       /* the smallest shift whose reciprocal is exact enough and fits in 32 bits */
            u64 dd = tryp ? e : ad;
            int bits = tryp ? nb - pre : nb;
            if (tryp && !pre) break;
            for (s = 0; s < 32; s++) {
                u64 p = 1ULL << (32 + s);
                M = (p + dd - 1) / dd;
                if (M >> 32) break;
                if (M * dd - p < (1ULL << (32 + s - bits)) + !sg) { ok = 1 + tryp; break; }
            }
        }
        int x = a;
        if (ok) {
            if (ok == 2) x = ir_bink(B_SHR, x, pre, 32);
            x = ir_ext(x, 32, !sg);
            q = ir_bink(B_MUL, x, (i64)M, 64);
            q = ir_bink(sg ? B_SAR : B_SHR, q, 32 + s, 64);
        } else {
            if (sg) return -1;
            x = ir_ext(x, 32, 1);                           /* a 33-bit reciprocal: the high half of a 64 x 64 product with 2^64 / d */
            int kc = ir_const((i64)(0xffffffffffffffffULL / ad + 1));
            q = ir_bin0(B_MULH, x, kc, 64);
        }
        if (sg) { int t = ir_bink(B_SAR, a, 31, 32); q = neg ? ir_bin(B_SUB, t, q, 32) : ir_bin(B_SUB, q, t, 32); }
    } else if (sg) {
        u64 two63 = 1ULL << 63, t = two63 + (neg ? 1 : 0), anc = t - 1 - t % ad, q1 = two63 / anc, r1 = two63 - q1 * anc, q2 = two63 / ad, r2 = two63 - q2 * ad, delta;
        int p = 63;
        do {
            p++;
            q1 = 2 * q1; r1 = 2 * r1; if (r1 >= anc) { q1++; r1 -= anc; }
            q2 = 2 * q2; r2 = 2 * r2; if (r2 >= ad) { q2++; r2 -= ad; }
            delta = ad - r2;
        } while (q1 < delta || (q1 == delta && r1 == 0));
        i64 M = (i64)(q2 + 1);
        int kc = ir_const(M);
        q = ir_bin0(B_SMULH, a, kc, 64);
        if (M < 0) q = ir_bin(B_ADD, q, a, 64);
        q = ir_bink(B_SAR, q, p - 64, 64);
        int sgn = ir_bink(B_SAR, a, 63, 64);
        q = neg ? ir_bin(B_SUB, sgn, q, 64) : ir_bin(B_SUB, q, sgn, 64);
    } else {
        int add = 0, p = 63;
        u64 nc = 0xffffffffffffffffULL - (0 - ad) % ad, two63 = 1ULL << 63, q1 = two63 / nc, r1 = two63 - q1 * nc, q2 = (two63 - 1) / ad, r2 = (two63 - 1) - q2 * ad, delta;
        do {
            p++;
            if (r1 >= nc - r1) { q1 = 2 * q1 + 1; r1 = 2 * r1 - nc; } else { q1 = 2 * q1; r1 = 2 * r1; }
            if (r2 + 1 >= ad - r2) { if (q2 >= two63 - 1) add = 1; q2 = 2 * q2 + 1; r2 = 2 * r2 + 1 - ad; }
            else { if (q2 >= two63) add = 1; q2 = 2 * q2; r2 = 2 * r2 + 1; }
            delta = ad - 1 - r2;
        } while (p < 128 && (q1 < delta || (q1 == delta && r1 == 0)));
        int kc = ir_const((i64)(q2 + 1));
        q = ir_bin0(B_MULH, a, kc, 64);
        if (add) { int t = ir_bin(B_SUB, a, q, 64); t = ir_bink(B_SHR, t, 1, 64); t = ir_bin(B_ADD, t, q, 64); q = ir_bink(B_SHR, t, p - 65, 64); }
        else q = ir_bink(B_SHR, q, p - 64, 64);
    }
    if (!md) return q;
    int m = ir_bink(B_MUL, q, w == 32 ? (i64)(int)(u32)d : (i64)d, w);
    return ir_bin(B_SUB, a, m, w);
}
static int ir_bin(int k, int a, int b, int w) {
    if (ir_iskc(a) && ir_iskc(b) && k != B_DIV && k != B_UDIV && k != B_MOD && k != B_UMOD && (w == 32 || w == 64)) {
        u64 x = (u64)ir_kvv[a], y = (u64)ir_kvv[b], r = 0;
        if (w == 32) { x = (u32)x; y = (u32)y; }
        int sh = (int)(y & (w == 32 ? 31 : 63)), ok = 1;
        switch (k) {
        case B_ADD: r = x + y; break; case B_SUB: r = x - y; break; case B_MUL: r = x * y; break;
        case B_AND: r = x & y; break; case B_OR: r = x | y; break; case B_XOR: r = x ^ y; break;
        case B_SHL: r = x << sh; break; case B_SHR: r = x >> sh; break;
        case B_SAR: r = w == 32 ? (u64)(i64)((int)(u32)x >> sh) : (u64)((i64)x >> sh); break;
        default: ok = 0;
        }
        if (ok) return ir_const(w == 32 ? (i64)(int)(u32)r : (i64)r);
    }
    if (ir_iskc(b) && (w == 32 || w == 64)) {       /* x & -1, x | 0, x ^ 0, x + 0, x - 0, x << 0, x >> 0 are x */
        i64 y = ir_kvv[b];
        if (k == B_AND && w == 64 && y == 0xffffffffLL) return ir_ext(a, 32, 1);   /* a zero-extending move instead of a mask in a register */
        if ((k == B_AND && y == -1) || (y == 0 && (k == B_OR || k == B_XOR || k == B_ADD || k == B_SUB || k == B_SHL || k == B_SHR || k == B_SAR))) return a;
    }
    if (k >= B_DIV && k <= B_UMOD && ir_iskc(b)) { int q = ir_divk(k, a, ir_kvv[b], w); if (q >= 0) return q; }
    return ir_bin0(k, a, b, w);
}
static int ir_tw(Type *t) { return t->k == K_PTR || t->sz == 8 ? 64 : 32; }
static void ir_mov(int d, int a) { if (d == a) return; IrIns *i = ir_new(ir_fl[d] ? IR_FMOV : IR_MOV); i->d = d; i->a = a; }
static u8 *ir_b01; static int ir_b01cap;
static int ir_isb01(int v) { return v >= 0 && v < ir_b01cap && ir_b01[v]; }
static void ir_setb01(int v) {
    if (v >= ir_b01cap) { int nc = ir_b01cap ? ir_b01cap * 2 : 256; while (nc <= v) nc *= 2; ir_b01 = realloc(ir_b01, (size_t)nc); if (!ir_b01) ir_bail(); memset(ir_b01 + ir_b01cap, 0, (size_t)(nc - ir_b01cap)); ir_b01cap = nc; }
    ir_b01[v] = 1;
}
static int ir_ext(int a, int bits, int un) {
    if (bits == 32 && ir_isb01(a)) return a;          /* a comparison result is 0 or 1: extending it changes nothing */
    if (ir_iskc(a) && (bits == 8 || bits == 16 || bits == 32)) {
        i64 v = ir_kvv[a];
        v = bits == 8 ? (un ? (i64)(u8)v : (i64)(signed char)v) : bits == 16 ? (un ? (i64)(unsigned short)v : (i64)(short)v) : (un ? (i64)(u32)v : (i64)(int)v);
        return ir_const(v);
    }
    int d = ir_vr(); IrIns *i = ir_new(IR_EXT); i->d = d; i->a = a; i->w = (u8)bits; i->sg = (u8)!un; return d; }
static void ir_label(int l) { IrIns *i = ir_new(IR_LABEL); i->lab = l; }
static void ir_jmp(int l) { IrIns *i = ir_new(IR_JMP); i->lab = l; }
static void ir_cjmp(int cc, int a, int b, int l, int w) { IrIns *i = ir_new(IR_CJMP); i->cc = (u8)cc; i->a = a; i->b = b; i->lab = l; i->w = (u8)w; }
static int ir_setcc(int cc, int a, int b, int w) { int d = ir_vr(); ir_setb01(d); IrIns *i = ir_new(IR_SETCC); i->d = d; i->a = a; i->b = b; i->cc = (u8)cc; i->w = (u8)w; return d; }

static int ir_scalar(Type *t) { return (t->k == K_PTR && !IS128(t)) || t->k == K_DOUBLE || t->k == K_FLOAT || (t->c == 1 && !t->isb && t->k != K_VOID && t->sz <= 8); }
static Type *ir_ty_ok_at(Type *t, int src) { if (!ir_scalar(t)) { ir_bail_at(src); } return t; }
#define ir_ty_ok(t) ir_ty_ok_at((t), __LINE__)
static int ir_isptr(Type *t) { return t->k == K_PTR; }

/* A value of a 32-bit type has undefined upper bits (32-bit instructions are used); char and short values are kept extended to 64 bits. */
static int ir_norm(int v, Type *t) {
    if (t->k == K_PTR || t->sz >= 4) return v;
    return ir_ext(v, t->sz * 8, t->un);
}
static int ir_fconv_i2f(int v, Type *from, int single) {
    if (from->k == K_PTR || (from->k == K_LONG && from->un)) {      /* 64 bits unsigned: with the top bit set convert (v >> 1) | (v & 1) and double the result (no branch) */
        int s = ir_bin(B_SHR, v, ir_const(63), 64), m = ir_bin(B_SUB, ir_const(0), s, 64);
        int h1 = ir_bin(B_SHR, v, ir_const(1), 64), h2 = ir_bin(B_AND, v, ir_const(1), 64);      /* one statement each: the order of evaluation of arguments differs between compilers, and the compiler must compile itself to a fixed point */
        int h = ir_bin(B_OR, h1, h2, 64), vh = ir_bin(B_XOR, v, h, 64), vm = ir_bin(B_AND, vh, m, 64);
        int x = ir_bin(B_XOR, v, vm, 64);
        int d = ir_vrf(); IrIns *i = ir_new(IR_I2F); i->d = d; i->a = x; i->w = 64; i->k = (u8)single;
        int s1 = ir_bin(B_ADD, s, ir_const(1), 64); int f = ir_vrf(); IrIns *j = ir_new(IR_I2F); j->d = f; j->a = s1; j->w = 64; j->k = (u8)single;
        int r = ir_vrf(); IrIns *b = ir_new(IR_FBIN); b->d = r; b->a = d; b->b = f; b->k = 2; b->w = (u8)(single ? 32 : 0);
        return r;
    }
    if (from->k == K_INT && from->un) v = ir_ext(v, 32, 1);
    int d = ir_vrf();
    IrIns *i = ir_new(IR_I2F);
    i->d = d; i->a = v; i->w = (u8)(from->sz == 8 || (from->k == K_INT && from->un) ? 64 : 32); i->k = (u8)single;
    return d;
}
static int ir_fconv_f2i(int v, Type *to, int single) {
    if (to->k == K_PTR || (to->k == K_LONG && to->un)) ir_bail();
    int d = ir_vr();
    IrIns *i = ir_new(IR_F2I);
    i->d = d; i->a = v; i->k = (u8)single; i->w = (u8)(to->sz == 8 || (to->k == K_INT && to->un) ? 64 : 32);
    if (to->sz < 4) return ir_ext(d, to->sz * 8, to->un);
    return d;
}
static int ir_conv(int v, Type *from, Type *to) {
    if (ir_isfl(to)) {
        if (ir_isfl(from)) {
            if (ir_isf32(from) == ir_isf32(to)) return v;
            int d = ir_vrf(); IrIns *i = ir_new(IR_F2F); i->d = d; i->a = v; i->k = (u8)ir_isf32(from); return d;
        }
        return ir_fconv_i2f(v, from, ir_isf32(to));
    }
    if (ir_isfl(from)) return ir_fconv_f2i(v, to, ir_isf32(from));
    int fs = from->k == K_PTR ? 8 : from->sz, ts = to->k == K_PTR ? 8 : to->sz;
    if (ts >= 8) return fs == 4 ? ir_ext(v, 32, from->un) : v;
    if (ts == 4) return v;
    if (fs < ts && (from->un || !to->un)) return v;
    if (fs == ts && from->un == to->un) return v;
    return ir_ext(v, ts * 8, to->un);
}
static int ir_w128;
static IrE ir_pre[4];
static int ir_npre;
static IrE ir_call_to(Id *flabel, Type *ft, int tgt);
static int ir_rv(IrE e) {
    if (e.kind == 3) ir_bail();
    if (IS128(e.ty) && !ir_w128) ir_bail();          /* a 16-byte value has two registers: only the sites that know ask for the low half */
    if (e.kind == 0 || e.kind == 1) return e.v;
    if (e.kind == 4) {
        Type *bt = e.ty;
        int d = ir_vr();
        IrIns *i = ir_new(IR_LOAD);
        i->d = d; i->a = e.v;
        i->k = (u8)(bt->sz == 8 ? LD_Q : bt->sz == 4 ? LD_D : bt->sz == 2 ? LD_WZ : LD_BZ);
        int c1 = ir_const(64 - bt->bs - bt->bw);
        int x = ir_bin(B_SHL, d, c1, 64);
        int c2 = ir_const(64 - bt->bw);
        return ir_bin(bt->un ? B_SHR : B_SAR, x, c2, 64);
    }
    Type *t = e.ty;
    if (IS128(t)) { int d = ir_vr(); IrIns *i = ir_new(IR_LOAD); i->d = d; i->a = e.v; i->k = LD_Q; return d; }
    if (!ir_scalar(t)) ir_bail();
    if (ir_isfl(t)) { int fd = ir_vrf(); IrIns *fi = ir_new(IR_FLOAD); fi->d = fd; fi->a = e.v; fi->w = (u8)(ir_isf32(t) ? 32 : 0); return fd; }
    int d = ir_vr();
    IrIns *i = ir_new(IR_LOAD);
    i->d = d; i->a = e.v;
    i->k = (u8)(t->k == K_PTR || t->sz == 8 ? LD_Q : t->sz == 4 ? LD_D : t->sz == 2 ? (t->un ? LD_WZ : LD_WS) : (t->un ? LD_BZ : LD_BS));
    return d;
}
static IrE ir_val(int v, Type *t) { IrE e = {0, v, t, 0}; return e; }

static int ir_nodecay;
static IrE ir_binop(int p, IrE l, IrE r);

/* ---- 16-byte integers: a value is a pair of 64-bit registers (low, high); a variable lives in memory, a temporary has IrE.h */
static int ir_ld8(int addr, i64 off) { int d = ir_vr(); IrIns *l = ir_new(IR_LOAD); l->d = d; l->a = addr; l->imm = off; l->k = LD_Q; return d; }
static void ir_st8(int addr, i64 off, int v) { IrIns *s = ir_new(IR_STORE); s->a = addr; s->b = v; s->w = 8; s->imm = off; }
static IrE ir_val128(int lo, int hi, Type *t) { IrE e = {0, lo, t, hi}; return e; }
static int ir_lo(IrE e) { ir_w128 = 1; int v = ir_rv(e); ir_w128 = 0; return v; }
static int ir_cvt(IrE e, Type *to) { return IS128(e.ty) && e.kind != 3 ? ir_conv(ir_lo(e), &tULONG, to) : ir_conv(ir_rv(e), e.ty, to); }      /* a value converted to a type of 8 bytes or less */
static void ir_get128(IrE e, int *lo, int *hi) {
    if (e.kind == 3) ir_bail();
    if (IS128(e.ty)) {
        if (e.kind == 2) { *lo = ir_ld8(e.v, 0); *hi = ir_ld8(e.v, 8); return; }
        if (e.kind != 0) ir_bail();
        *lo = e.v; *hi = e.h; return;
    }
    if (ir_isfl(e.ty) || !ir_scalar(e.ty)) ir_bail();
    int l = ir_conv(ir_rv(e), e.ty, e.ty->un ? &tULONG : &tLONG);
    *lo = l; *hi = e.ty->un ? ir_const(0) : ir_bin(B_SAR, l, ir_const(63), 64);
}
static int ir_mulh(int a, int b) { int d = ir_vr(); IrIns *i = ir_new(IR_BIN); i->k = B_MULH; i->d = d; i->a = a; i->b = b; i->w = 64; return d; }
static int ir_lt128(int al, int ah, int bl, int bh, int un) {      /* a < b */
    int hl = ir_setcc(un ? CC_B : CC_L, ah, bh, 64), he = ir_setcc(CC_E, ah, bh, 64), ll = ir_setcc(CC_B, al, bl, 64);
    return ir_bin(B_OR, hl, ir_bin(B_AND, he, ll, 64), 64);
}
static IrE ir_rtcall(const char *fn, IrE a, IrE b, Type *rt) {        /* a call to a runtime helper on two evaluated operands */
    Id *id = intern_s(fn);
    Sym *s = id->sym;
    if (!s || s->kind != SK_FUNC || ir_npre) ir_bail();
    ir_pre[0] = a; ir_pre[1] = b; ir_npre = 2;
    IrE e = ir_call_to(s->label, s->ty, -1);
    ir_npre = 0;
    e.ty = rt;
    return e;
}
static IrE ir_binop128(int p, IrE l, IrE r) {
    if (ir_isfl(l.ty) || ir_isfl(r.ty) || ir_isptr(l.ty) || ir_isptr(r.ty)) ir_bail();
    if (p == P2('<', '<') || p == P2('>', '>')) {
        if (!IS128(l.ty)) return ir_binop(p, l, ir_val(ir_lo(r), &tULONG));      /* int << __int128: the count is small */
        int al, ah, rl, rh;
        ir_get128(l, &al, &ah);
        ir_get128(r, &rl, &rh);
        if (!ir_iskc(rl)) {                                                     /* a variable count: the helper */
            IrE cnt = ir_val(ir_lo(r), &tINT);
            return ir_rtcall(p == P2('<', '<') ? "__ashlti3" : l.ty->un ? "__lshrti3" : "__ashrti3", l, cnt, l.ty);
        }
        int c = (int)(ir_kvv[rl] & 127), lo, hi;
        if (p == P2('<', '<')) {
            if (c == 0) { lo = al; hi = ah; }
            else if (c < 64) { lo = ir_bin(B_SHL, al, ir_const(c), 64); hi = ir_bin(B_OR, ir_bin(B_SHL, ah, ir_const(c), 64), ir_bin(B_SHR, al, ir_const(64 - c), 64), 64); }
            else { lo = ir_const(0); hi = c == 64 ? al : ir_bin(B_SHL, al, ir_const(c - 64), 64); }
        } else {
            int k = l.ty->un ? B_SHR : B_SAR;
            if (c == 0) { lo = al; hi = ah; }
            else if (c < 64) { lo = ir_bin(B_OR, ir_bin(B_SHR, al, ir_const(c), 64), ir_bin(B_SHL, ah, ir_const(64 - c), 64), 64); hi = ir_bin(k, ah, ir_const(c), 64); }
            else { lo = c == 64 ? ah : ir_bin(k, ah, ir_const(c - 64), 64); hi = l.ty->un ? ir_const(0) : ir_bin(B_SAR, ah, ir_const(63), 64); }
        }
        return ir_val128(lo, hi, l.ty);
    }
    Type *ct = arith(l.ty, r.ty);
    int al, ah, bl, bh;
    ir_get128(l, &al, &ah);
    ir_get128(r, &bl, &bh);
    switch (p) {
    case P1('+'): { int lo = ir_bin(B_ADD, al, bl, 64), c = ir_setcc(CC_B, lo, al, 64); return ir_val128(lo, ir_bin(B_ADD, ir_bin(B_ADD, ah, bh, 64), c, 64), ct); }
    case P1('-'): { int lo = ir_bin(B_SUB, al, bl, 64), c = ir_setcc(CC_B, al, bl, 64); return ir_val128(lo, ir_bin(B_SUB, ir_bin(B_SUB, ah, bh, 64), c, 64), ct); }
    case P1('*'): {
        int lo = ir_bin(B_MUL, al, bl, 64);
        int hi = ir_mulh(al, bl);
        if (!(ir_iskc(bh) && ir_kvv[bh] == 0)) hi = ir_bin(B_ADD, hi, ir_bin(B_MUL, al, bh, 64), 64);       /* a zero-extended operand has no cross term */
        if (!(ir_iskc(ah) && ir_kvv[ah] == 0)) hi = ir_bin(B_ADD, hi, ir_bin(B_MUL, ah, bl, 64), 64);
        return ir_val128(lo, hi, ct);
    }
    case P1('&'): return ir_val128(ir_bin(B_AND, al, bl, 64), ir_bin(B_AND, ah, bh, 64), ct);
    case P1('|'): return ir_val128(ir_bin(B_OR, al, bl, 64), ir_bin(B_OR, ah, bh, 64), ct);
    case P1('^'): return ir_val128(ir_bin(B_XOR, al, bl, 64), ir_bin(B_XOR, ah, bh, 64), ct);
    case P1('/'): return ir_rtcall(ct->un ? "__udivti3" : "__divti3", l, r, ct);
    case P1('%'): return ir_rtcall(ct->un ? "__umodti3" : "__modti3", l, r, ct);
    case P2('=', '='): case P2('!', '='): {
        int x = ir_bin(B_OR, ir_bin(B_XOR, al, bl, 64), ir_bin(B_XOR, ah, bh, 64), 64);
        return ir_val(ir_setcc(p == P2('=', '=') ? CC_E : CC_NE, x, ir_const(0), 64), &tINT);
    }
    case P1('<'): return ir_val(ir_lt128(al, ah, bl, bh, ct->un), &tINT);
    case P1('>'): return ir_val(ir_lt128(bl, bh, al, ah, ct->un), &tINT);
    case P2('<', '='): return ir_val(ir_bin(B_XOR, ir_lt128(bl, bh, al, ah, ct->un), ir_const(1), 64), &tINT);
    case P2('>', '='): return ir_val(ir_bin(B_XOR, ir_lt128(al, ah, bl, bh, ct->un), ir_const(1), 64), &tINT);
    }
    ir_bail();
    return l;
}
static IrE ir_expr(void);
static void ir_discard(IrE e) { if (e.kind == 3 || (e.kind == 2 && IS_AGG(e.ty)) || (e.kind == 0 && IS128(e.ty))) return; ir_rv(e); }
static IrE ir_assign(void);
static IrE ir_unary(void);
static void ir_init_slot(int addr, Type *dt);
static IrE ir_binary(int minprec);

static Type *ir_elem(Type *p) {
    Type *b = p->b;
    if (!b || b->k == K_VOID) return &tCHAR;        /* void *: byte steps */
    if (b->k == K_FUNC || b->sz <= 0) ir_bail();
    return b;
}
static int ir_scale(int v, int sz) {
    if (sz == 1) return v;
    int s = 0;
    while ((1 << s) < sz) s++;
    if ((1 << s) == sz) return ir_bin(B_SHL, v, ir_const(s), 64);
    return ir_bin(B_MUL, v, ir_const(sz), 64);
}
static int ir_divexact(int d, i64 sz) {             /* the quotient of an exact division (a pointer difference): shift, then multiply by the inverse modulo 2^64 */
    int s = 0;
    while (!(sz & 1)) { sz >>= 1; s++; }
    if (s) d = ir_bink(B_SAR, d, s, 64);
    u64 x = (u64)sz;
    for (int k = 0; k < 5; k++) x *= 2 - (u64)sz * x;
    return ir_bink(B_MUL, d, (i64)x, 64);
}
static IrE ir_addsub(int sub, IrE l, IrE r) {
    int a = ir_rv(l), b = ir_rv(r);
    Type *lt = l.ty, *rt = r.ty;
    if (ir_isptr(lt) && ir_isptr(rt)) {
        if (!sub) ir_bail();
        Type *e = ir_elem(lt);
        int d = ir_bin(B_SUB, a, b, 64);
        if (e->sz > 1) {
            int s = 0;
            while ((1 << s) < e->sz) s++;
            d = (1 << s) == e->sz ? ir_bin(B_SAR, d, ir_const(s), 64) : ir_divexact(d, e->sz);
        }
        return ir_val(d, &tLONG);
    }
    if (ir_isptr(lt) || ir_isptr(rt)) {
        if (ir_isptr(rt)) { if (sub) ir_bail(); int t = a; a = b; b = t; Type *tt = lt; lt = rt; rt = tt; }
        Type *e = ir_elem(lt);
        b = ir_conv(b, rt, &tLONG);
        return ir_val(ir_bin(sub ? B_SUB : B_ADD, a, ir_scale(b, e->sz), 64), lt);
    }
    Type *ct = arith(lt, rt);
    a = ir_conv(a, lt, ct); b = ir_conv(b, rt, ct);
    int d = ir_bin(sub ? B_SUB : B_ADD, a, b, ir_tw(ct));
    if (!ct->un) ir_marks(d);
    return ir_val(ir_norm(d, ct), ct);
}
/* l op r for the operators other than + and -, which have pointer forms */
static IrE ir_arith(int p, IrE l, IrE r) {
    if (ir_isptr(l.ty) || ir_isptr(r.ty)) ir_bail();
    int a = ir_rv(l), b = ir_rv(r);
    Type *lt = l.ty, *rt = r.ty;
    if (p == P2('<', '<') || p == P2('>', '>')) {
        Type *ct = promote(lt);
        a = ir_conv(a, lt, ct);
        int d = ir_bin(p == P2('<', '<') ? B_SHL : ct->un ? B_SHR : B_SAR, a, b, ir_tw(ct));
        return ir_val(d, ct);
    }
    Type *ct = arith(lt, rt);
    a = ir_conv(a, lt, ct); b = ir_conv(b, rt, ct);
    int k;
    switch (p) {
    case P1('*'): k = B_MUL; break;
    case P1('/'): k = ct->un ? B_UDIV : B_DIV; break;
    case P1('%'): k = ct->un ? B_UMOD : B_MOD; break;
    case P1('&'): k = B_AND; break;
    case P1('|'): k = B_OR; break;
    case P1('^'): k = B_XOR; break;
    default: ir_bail(); return ir_val(0, &tINT);
    }
    int d = ir_bin(k, a, b, ir_tw(ct));
    if (!ct->un) ir_marks(d);
    return ir_val(d, ct);
}
static IrE ir_compare(int p, IrE l, IrE r) {
    int a = ir_rv(l), b = ir_rv(r);
    int un, w;
    if (ir_isptr(l.ty) || ir_isptr(r.ty)) { un = 1; w = 64; a = ir_conv(a, l.ty, &tLONG); b = ir_conv(b, r.ty, &tLONG); }
    else { Type *ct = arith(l.ty, r.ty); a = ir_conv(a, l.ty, ct); b = ir_conv(b, r.ty, ct); un = ct->un; w = ir_tw(ct); }
    int cc;
    switch (p) {
    case P2('=', '='): cc = CC_E; break;
    case P2('!', '='): cc = CC_NE; break;
    case P1('<'): cc = un ? CC_B : CC_L; break;
    case P1('>'): cc = un ? CC_A : CC_G; break;
    case P2('<', '='): cc = un ? CC_BE : CC_LE; break;
    default: cc = un ? CC_AE : CC_GE; break;
    }
    if ((cc == CC_E || cc == CC_NE) && ir_iskc(b)) a = ir_modtest(a, ir_kvv[b], w);
    return ir_val(ir_setcc(cc, a, b, w), &tINT);
}
static IrE ir_fbinop(int p, IrE l, IrE r) {
    if (ir_isptr(l.ty) || ir_isptr(r.ty)) ir_bail();
    Type *ct = (ir_isfl(l.ty) && !ir_isf32(l.ty)) || (ir_isfl(r.ty) && !ir_isf32(r.ty)) || !ir_isfl(l.ty) || !ir_isfl(r.ty) ? &tDOUBLE : &tFLOAT;
    if (!ir_isfl(l.ty) || !ir_isfl(r.ty)) ct = (ir_isfl(l.ty) ? l.ty : r.ty);
    int cw = ir_isf32(ct) ? 1 : 0;
    int a = ir_conv(ir_rv(l), l.ty, ct), b = ir_conv(ir_rv(r), r.ty, ct);
    int k = -1;
    switch (p) {
    case P1('+'): k = 0; break;
    case P1('-'): k = 1; break;
    case P1('*'): k = 2; break;
    case P1('/'): k = 3; break;
    }
    if (k >= 0) {
        int d = ir_vrf();
        IrIns *i = ir_new(IR_FBIN);
        i->d = d; i->a = a; i->b = b; i->k = (u8)k; i->w = (u8)(cw ? 32 : 0);
        return ir_val(d, ct);
    }
    int cc, x = a, y = b;
    switch (p) {
    case P1('<'): x = b; y = a; cc = CC_A; break;
    case P1('>'): cc = CC_A; break;
    case P2('<', '='): x = b; y = a; cc = CC_AE; break;
    case P2('>', '='): cc = CC_AE; break;
    case P2('=', '='): cc = CC_E; break;
    case P2('!', '='): cc = CC_NE; break;
    default: ir_bail(); return ir_val(0, &tINT);
    }
    return ir_val(ir_setcc(cc, x, y, cw), &tINT);
}
static IrE ir_binop(int p, IrE l, IrE r) {
    if (IS128(l.ty) || IS128(r.ty)) return ir_binop128(p, l, r);
    if (ir_isfl(l.ty) || ir_isfl(r.ty)) return ir_fbinop(p, l, r);
    switch (p) {
    case P1('+'): return ir_addsub(0, l, r);
    case P1('-'): return ir_addsub(1, l, r);
    case P2('=', '='): case P2('!', '='): case P1('<'): case P1('>'): case P2('<', '='): case P2('>', '='): return ir_compare(p, l, r);
    default: return ir_arith(p, l, r);
    }
}

static int ir_bf_store(int addr, Type *bt, int v) {      /* stores the low bw bits of v into the field; returns the stored value */
    i64 mask = bt->bw >= 64 ? -1 : (1LL << bt->bw) - 1;
    int old = ir_vr();
    IrIns *l = ir_new(IR_LOAD);
    l->d = old; l->a = addr;
    l->k = (u8)(bt->sz == 8 ? LD_Q : bt->sz == 4 ? LD_D : bt->sz == 2 ? LD_WZ : LD_BZ);
    int keep = ir_bin(B_AND, old, ir_const(~(mask << bt->bs)), 64);
    int nv = ir_bin(B_AND, v, ir_const(mask), 64);
    if (bt->bs) nv = ir_bin(B_SHL, nv, ir_const(bt->bs), 64);
    int comb = ir_bin(B_OR, keep, nv, 64);
    IrIns *st = ir_new(IR_STORE);
    st->a = addr; st->b = comb; st->w = (u8)bt->sz;
    int r = ir_bin(B_SHL, v, ir_const(64 - bt->bw), 64);
    return ir_bin(bt->un ? B_SHR : B_SAR, r, ir_const(64 - bt->bw), 64);
}
static IrE ir_store(IrE lhs, IrE rhs) {         /* lhs = rhs */
    if (lhs.kind != 3 && IS128(lhs.ty)) {
        if (lhs.kind != 2) ir_bail();
        int lo, hi;
        ir_get128(rhs, &lo, &hi);
        ir_st8(lhs.v, 0, lo); ir_st8(lhs.v, 8, hi);
        return ir_val128(lo, hi, lhs.ty);
    }
    if (rhs.kind != 3 && IS128(rhs.ty)) { if (ir_isfl(lhs.ty)) ir_bail(); rhs = ir_val(ir_lo(rhs), &tULONG); }      /* narrowing: the low half */
    if (lhs.kind == 4) {
        if (!ir_scalar(rhs.ty) || ir_isfl(rhs.ty) || ir_isptr(rhs.ty)) ir_bail();
        int v = ir_conv(ir_rv(rhs), rhs.ty, lhs.ty);
        return ir_val(ir_bf_store(lhs.v, lhs.ty, v), lhs.ty);
    }
    if (lhs.kind == 2 && lhs.ty->k == K_STRUCT) {
        if (rhs.kind != 2 || rhs.ty != lhs.ty || lhs.ty->sz > 65536) ir_bail();
        IrIns *c = ir_new(IR_COPY);
        c->a = lhs.v; c->b = rhs.v; c->imm = lhs.ty->sz;
        return lhs;
    }
    if ((lhs.kind != 1 && lhs.kind != 2) || !ir_scalar(lhs.ty) || !ir_scalar(rhs.ty)) ir_bail();
    int v = ir_conv(ir_rv(rhs), rhs.ty, lhs.ty);
    if (lhs.kind == 1) { ir_mov(lhs.v, v); return ir_val(lhs.v, lhs.ty); }
    IrIns *i = ir_new(ir_isfl(lhs.ty) ? IR_FSTORE : IR_STORE);
    i->a = lhs.v; i->b = v; i->w = (u8)(lhs.ty->k == K_PTR ? 8 : lhs.ty->sz);
    return ir_val(v, lhs.ty);
}
static int ir_logic(int andand) {            /* the left operand is parsed; the result goes into a fresh register */
    return 0 * andand;
}

static void ir_truth(IrE e, int *a, int *z, int *w) {
    if (e.kind != 3 && IS128(e.ty)) { int lo, hi; ir_get128(e, &lo, &hi); *a = ir_bin(B_OR, lo, hi, 64); *z = ir_const(0); *w = 64; return; }
    *a = ir_rv(e);
    if (ir_isfl(e.ty)) { int d = ir_vrf(); IrIns *i = ir_new(IR_FCONST); i->d = d; i->imm = 0; *z = d; *w = ir_isf32(e.ty) ? 1 : 0; }
    else { *w = ir_tw(e.ty); *a = ir_modtest(*a, 0, *w); *z = ir_const(0); }
}
static IrE ir_ident(void) {
    Id *id = toks[tp].u.id;
    Id *slab = 0; Type *sty = 0;
    for (int i = ir_nlv - 1; i >= 0; i--)
        if (ir_lv[i].id == id) {
            if (ir_lv[i].lab) { slab = ir_lv[i].lab; sty = ir_lv[i].ty; break; }
            tp++;
            if (ir_lv[i].slot < 0) { IrE e = {1, ir_lv[i].v, ir_lv[i].ty}; return e; }
            int d = ir_vr();
            IrIns *x = ir_new(IR_ADDRSLOT);
            x->d = d; x->imm = ir_lv[i].slot;
            Type *lt = ir_lv[i].ty;
            if (lt->k == K_ARR && !ir_nodecay) return ir_val(d, ptr_to(lt->b));
            IrE e = {2, d, lt};
            return e;
        }
    Sym *s = id->sym;
    Id *glab;
    Type *t;
    if (slab) { glab = slab; t = sty; }
    else {
        if (!s && (!strcmp(id->s, "__func__") || !strcmp(id->s, "__FUNCTION__") || !strcmp(id->s, "__PRETTY_FUNCTION__"))) {
            tp++;
            int n = (int)strlen(ir_name);
            Id *l = new_str((u8 *)ir_name, n);
            int d = ir_vr();
            IrIns *i = ir_new(IR_ADDRSYM);
            i->d = d; i->sym = l;
            if (ir_nodecay) { IrE ae = {2, d, arr_of(&tCHAR, n + 1), 0}; return ae; }
            return ir_val(d, ptr_to(&tCHAR));
        }
        if (!s) ir_bail();
        if (s->kind == SK_CONST) { tp++; return ir_val(ir_const(s->val), &tINT); }
        if (s->kind == SK_FUNC) { tp++; int d = ir_vr(); IrIns *i = ir_new(IR_ADDRSYM); i->d = d; i->sym = s->label; return ir_val(d, ptr_to(s->ty)); }
        if (s->kind != SK_GLOBAL) { if (getenv("LPCC_IR_STAT")) fprintf(stderr, "ir sym kind %d %s\n", s->kind, id->s); ir_bail(); }
        glab = s->label; t = s->ty;
    }
    tp++;
    int d = ir_vr();
    IrIns *i = ir_new(IR_ADDRSYM);
    i->d = d; i->sym = glab;
    if (t->k == K_ARR && ir_nodecay) { IrE ae = {2, d, t}; return ae; }
    if (t->k == K_ARR) {
        if (t->b->k == K_STRUCT && t->b->sz <= 0) ir_bail();
        return ir_val(d, ptr_to(t->b));
    }
    if (t->k == K_STRUCT && t->sz <= 0 && ir_nodecay) { IrE ie = {2, d, t, 0}; return ie; }      /* &x of an incomplete struct: only its address is used */
    if ((t->k != K_STRUCT || t->sz <= 0) && !IS128(t)) ir_ty_ok(t);
    IrE e = {2, d, t, 0};
    return e;
}

static int ir_newslot(int size, int al) {
    if (ir_nslots >= IR_MAXSL) ir_bail();
    ir_slots[ir_nslots].size = size; ir_slots[ir_nslots].al = al; ir_slots[ir_nslots].fixed = 0;
    return ir_nslots++;
}
static int ir_addrslot(int slot) {
    int d = ir_vr();
    IrIns *x = ir_new(IR_ADDRSLOT);
    x->d = d; x->imm = slot;
    return d;
}
static int ir_piece_load(int addr, int off, int bytes, int sse) {
    if (sse) { int d = ir_vrf(); IrIns *l = ir_new(IR_FLOAD); l->d = d; l->a = addr; l->imm = off; return d; }
    int r = -1, pos = 0;
    static const int szs[3] = {4, 2, 1};
    if (bytes >= 8) { int d = ir_vr(); IrIns *l = ir_new(IR_LOAD); l->d = d; l->a = addr; l->imm = off; l->k = LD_Q; return d; }
    for (int q = 0; q < 3; q++) while (bytes - pos >= szs[q]) {
        int d = ir_vr();
        IrIns *l = ir_new(IR_LOAD);
        l->d = d; l->a = addr; l->imm = off + pos; l->k = (u8)(szs[q] == 4 ? LD_D : szs[q] == 2 ? LD_WZ : LD_BZ);
        if (pos) d = ir_bin(B_SHL, d, ir_const(pos * 8), 64);
        r = r < 0 ? d : ir_bin(B_OR, r, d, 64);
        pos += szs[q];
    }
    return r;
}
static void ir_piece_store(int addr, int off, int bytes, int v, int sse) {
    if (sse) { IrIns *st = ir_new(IR_FSTORE); st->a = addr; st->b = v; st->w = 8; st->imm = off; return; }
    int pos = 0;
    static const int szs[4] = {8, 4, 2, 1};
    for (int q = 0; q < 4; q++) while (bytes - pos >= szs[q]) {
        int val = pos ? ir_bin(B_SHR, v, ir_const(pos * 8), 64) : v;
        IrIns *st = ir_new(IR_STORE);
        st->a = addr; st->b = val; st->w = (u8)szs[q]; st->imm = off + pos;
        pos += szs[q];
    }
}
/* small straight-line functions are kept so that later calls can paste them in */
static int ir_lab0;
typedef struct { Id *label; IrIns *a; int n, nv, np; u8 *fl; Type *ret; int lab0, nlab, nsl, big; IrSlot *sl; } IrInl;      /* big: pasted in loops only */
#define IR_NINLT 4096
static IrInl *ir_inl;
static int ir_ninl;
static void ir_inl_reset(void) { for (int i = 0; i < ir_ninl; i++) { for (int k = 0; k < ir_inl[i].n; k++) if (ir_inl[i].a[k].op == IR_CALL) free(ir_inl[i].a[k].args); free(ir_inl[i].a); free(ir_inl[i].fl); free(ir_inl[i].sl); } ir_ninl = 0; }
static int ir_hlim = 100;
static int ir_ilim(void) { static int v = -1; if (v < 0) { const char *e = getenv("LPCC_ILIM"); v = e ? atoi(e) : 40; } return v; }
static int ir_colim(void) { static int v = -1; if (v < 0) { const char *e = getenv("LPCC_COLIM"); v = e ? atoi(e) : 40; } return v; }
static int ir_onlim(void) { static int v = -1; if (v < 0) { const char *e = getenv("LPCC_ONCE"); v = e ? atoi(e) : 300; } return v; }
static int ir_few(void) { static int v = -1; if (v < 0) { const char *e = getenv("LPCC_FEW"); v = e ? atoi(e) : 4; } return v; }
static int ir_nuse(Id *name) {              /* how often the name is written in the program (the definition counts) */
    static Tok *seen; static int seenn;
    if (toks != seen || ntoks != seenn) {
        seen = toks; seenn = ntoks;
        for (int i = 0; i < ntoks; i++) if (toks[i].k == T_ID) toks[i].u.id->nuse = 0;
        for (int i = 0; i < ntoks; i++) if (toks[i].k == T_ID) toks[i].u.id->nuse++;
    }
    return name->nuse;
}
static int ir_once(Id *name) { return ir_nuse(name) == 2; }
static void ir_inl_save(Id *label, Type *ft, Id *name, Id *stname) {     /* stname: its name when it is static */
    if (ir_ninl >= IR_NINLT || ft->va || ir_nslots > 16) return;
    int lim = lpcc_opt >= 2 ? ir_hlim : ir_ilim();
    if (ir_n > lim) {                       /* longer ones only where few calls can grow the program */
        int u = ir_n <= (stname ? ir_onlim() : 70) ? ir_nuse(name) : 99;
        if (!(u == 2 && stname) && !(u <= ir_few() && ir_n <= 70)) return;
    }
    for (int s = 0, nm = 0; s < ir_nslots; s++) if (ir_slots[s].fixed) { nm++; if (ir_slots[s].size <= 8 || nm > 4) return; }     /* a scalar that travels on the stack */
    int ncall = 0;
    for (int i = 0; i < ir_n; i++) {
        int op = ir_a[i].op;
        if (op == IR_JTAB) return;
        if (op == IR_CALL) { if (++ncall > 2 || ir_a[i].c >= 0) return; }
        if (op != IR_LABEL && op != IR_JMP && op != IR_CJMP && ir_a[i].lab) return;       /* a frame slot reference */
    }
    if (!ir_inl && !(ir_inl = calloc(IR_NINLT, sizeof(IrInl)))) return;
    IrInl *t = &ir_inl[ir_ninl];
    t->a = malloc(sizeof(IrIns) * (size_t)(ir_n ? ir_n : 1)); t->fl = malloc((size_t)(ir_nv ? ir_nv : 1));
    if (!t->a || !t->fl) { free(t->a); free(t->fl); return; }
    memcpy(t->a, ir_a, sizeof(IrIns) * (size_t)ir_n);
    for (int i = 0; i < ir_n; i++) if (t->a[i].op == IR_CALL) {
        int *na = malloc(sizeof(int) * (size_t)(2 * t->a[i].nargs + 1));
        if (!na) { for (int k = 0; k < i; k++) if (t->a[k].op == IR_CALL) free(t->a[k].args); free(t->a); free(t->fl); return; }
        memcpy(na, ir_a[i].args, sizeof(int) * (size_t)(2 * t->a[i].nargs));
        t->a[i].args = na;
    }
    t->big = lpcc_opt < 2 && ir_n > ir_colim() && !(stname && ir_once(stname));
    t->sl = NULL; t->nsl = ir_nslots;
    if (ir_nslots) { t->sl = malloc(sizeof(IrSlot) * (size_t)ir_nslots); if (!t->sl) ir_bail(); memcpy(t->sl, ir_slots, sizeof(IrSlot) * (size_t)ir_nslots); }
    memcpy(t->fl, ir_fl, (size_t)ir_nv);
    t->n = ir_n; t->nv = ir_nv; t->np = ir_npv; t->label = label; t->ret = ft->ret;
    t->lab0 = ir_lab0; t->nlab = labpos.n - ir_lab0;
    label->inl = ++ir_ninl;
}
static IrE ir_call_to(Id *flabel, Type *ft, int tgt);
static IrE ir_call(Id *fid) {                /* the name is consumed, the '(' is next */
    Sym *s = fid->sym;
    if (!s || s->kind != SK_FUNC) ir_bail();
    return ir_call_to(s->label, s->ty, -1);
}
static IrE ir_call_to(Id *flabel, Type *ft, int tgt) {        /* tgt >= 0: an indirect call through that vreg */
    struct { Id *label; } sv = { flabel }, *s = &sv;
    if (!ft->proto) ir_bail();
    int rcls[2], rnc = 0, hid = 0;
    if (IS_AGG(ft->ret)) { rnc = struct_classes(ft->ret, rcls); if (rnc < 0) hid = 1; if (ft->ret->sz <= 0) ir_bail(); }
    else if (ft->ret->k != K_VOID) ir_ty_ok(ft->ret);
    for (int i = 0; i < ft->np; i++) if (!IS_AGG(ft->params[i])) ir_ty_ok(ft->params[i]);
    IrE aE[32];
    int n = 0;
    if (ir_npre) { for (; n < ir_npre; n++) aE[n] = ir_pre[n]; }        /* arguments the builder has already evaluated (a call to a runtime helper) */
    else expect(P1('('));
    if (!ir_npre && !is_p(P1(')'))) {
        for (;;) {
            if (n >= 30 || (n >= ft->np && !ft->va)) ir_bail();
            { int sv_nd = ir_nodecay; ir_nodecay = 0; aE[n] = ir_assign(); ir_nodecay = sv_nd; }
            n++;
            if (!accept(P1(','))) break;
        }
    }
    if (!ir_npre) expect(P1(')'));
    if (n < ft->np) ir_bail();
    Type *tys[32];
    for (int k = 0; k < n; k++) {
        if (k < ft->np) {
            tys[k] = ft->params[k];
            if (IS128(tys[k])) { if (aE[k].kind == 3) ir_bail(); int sl = ir_newslot(16, 16), ad = ir_addrslot(sl); IrE lhs = {2, ad, tys[k], 0}; ir_store(lhs, aE[k]); aE[k] = lhs; }
            if (tys[k]->k == K_STRUCT && (aE[k].kind != 2 || aE[k].ty->k != K_STRUCT || aE[k].ty->sz != tys[k]->sz)) ir_bail();
        } else { if (aE[k].kind == 3 || !ir_scalar(aE[k].ty)) ir_bail(); tys[k] = ir_isf32(aE[k].ty) ? &tDOUBLE : aE[k].ty; }
    }
    Plan plan = abi_plan(tys, n, hid);
    int *args = malloc(sizeof(int) * 48), *ainfo = malloc(sizeof(int) * 48), na = 0;
    if (!args || !ainfo) ir_bail();
    int rslot = -1;
    if (IS_AGG(ft->ret)) rslot = ir_newslot((ft->ret->sz + 7) & ~7, 8);
    if (hid) { args[na] = ir_addrslot(rslot); ainfo[na] = 0; na++; }
    for (int k = 0; k < n; k++) {
        Item *it = &plan.items[k];
        if (IS_AGG(tys[k])) {
            if (it->mem) { args[na] = aE[k].v; ainfo[na] = 4 | (it->soff << 4) | (tys[k]->sz << 12); na++; }
            else {
                int cls[2];
                struct_classes(tys[k], cls);
                for (int c = 0; c < it->nregs; c++) {
                    int bytes = tys[k]->sz - 8 * c;
                    args[na] = ir_piece_load(aE[k].v, 8 * c, bytes > 8 ? 8 : bytes, it->rkind[c]);
                    ainfo[na] = it->rkind[c] | (it->rno[c] << 4); na++;
                }
            }
            continue;
        }
        int v = k < ft->np ? ir_cvt(aE[k], ft->params[k]) : ir_cvt(aE[k], tys[k]);
        args[na] = v;
        ainfo[na] = it->mem ? ((ir_fl[v] ? 3 : 2) | (it->soff << 4)) : (it->rkind[0] | (it->rno[0] << 4));
        na++;
    }
    if (tgt >= 0) { args[na] = tgt; ainfo[na] = 5; na++; }
    int nargs_final = na;
    n = nargs_final;
    int d0 = -1, d1 = -1;
    int nreg = 0;                           /* arguments that travel in registers */
    for (int k = 0; k < n; k++) if ((ainfo[k] & 15) < 2) nreg++; else if ((ainfo[k] & 15) != 4) nreg = -1000;
    for (int q = tgt < 0 && s->label ? s->label->inl - 1 : -1; q >= 0 && q < ir_ninl; q = -1) {
        IrInl *t = &ir_inl[q];
        if (t->label != s->label || ft->va || nreg != t->np) continue;
        if (t->big && !(ir_ld && ir_cnt[ir_ld - 1] >= 0)) continue;
        if (ir_n > 6000 || (t->nsl && ir_nslots + t->nsl > IR_MAXSL / 2)) continue;
        int base = ir_nv, lbase = labpos.n;
        for (int v = 0; v < t->nv; v++) { if (t->fl[v]) ir_vrf(); else ir_vr(); }
        for (int k = 0; k < t->nlab; k++) nl();
        int sbase = ir_nslots;
        for (int k = 0; k < t->nsl; k++) (void)ir_newslot(t->sl[k].size, t->sl[k].al);
        for (int k = 0, r = 0; k < n; k++) {
            if ((ainfo[k] & 15) != 4) { ir_mov(base + r++, args[k]); continue; }
            int off = 16 + 8 * (ainfo[k] >> 4 & 255), m = 0;            /* a struct passed in memory: a copy in a slot of its own */
            while (m < t->nsl && !(t->sl[m].fixed && t->sl[m].off == off)) m++;
            if (m == t->nsl) ir_bail();
            int ad = ir_addrslot(sbase + m);
            IrIns *cp = ir_new(IR_COPY);
            cp->a = ad; cp->b = args[k]; cp->imm = ainfo[k] >> 12;
        }
        free(args); free(ainfo);
        int res = -1, Lend = nl(), used_end = 0;
        int res1 = -1;
        if (IS_AGG(ft->ret)) { if (rnc > 0) res = rcls[0] == 2 ? ir_vrf() : ir_vr(); if (rnc > 1) res1 = rcls[1] == 2 ? ir_vrf() : ir_vr(); }
        else if (ft->ret->k != K_VOID) res = ir_isfl(ft->ret) ? ir_vrf() : ir_vr();
        for (int k = 0; k < t->n; k++) {
            IrIns x = t->a[k];
            if (x.op == IR_RET) {
                if (x.a >= 0 && res >= 0) ir_mov(res, x.a + base);
                if (x.c >= 0 && res1 >= 0) ir_mov(res1, x.c + base);
                if (k != t->n - 1) { ir_jmp(Lend); used_end = 1; }
                continue;
            }
            if (x.d >= 0) x.d += base;
            if (x.a >= 0) x.a += base;
            if (x.b >= 0) x.b += base;
            if (x.c >= 0) x.c += base;
            if (x.op == IR_LABEL || x.op == IR_JMP || x.op == IR_CJMP) x.lab = x.lab - t->lab0 + lbase;
            if (x.op == IR_ADDRSLOT) x.imm += sbase;
            if (x.op == IR_CALL) {
                int *na = malloc(sizeof(int) * (size_t)(2 * x.nargs + 1));
                if (!na) ir_bail();
                memcpy(na, x.args, sizeof(int) * (size_t)(2 * x.nargs));
                for (int q = 0; q < x.nargs; q++) na[q] += base;
                x.args = na;
            }
            IrIns *d = ir_new(0);
            *d = x;
        }
        if (used_end) ir_label(Lend);
        if (IS_AGG(ft->ret)) { d0 = res; d1 = res1; goto agg; }
        if (ft->ret->k == K_VOID || res < 0) { IrE e = {3, -1, &tVOID}; return e; }
        return ir_val(res, ft->ret);
    }
    if (IS_AGG(ft->ret) && rnc > 0) { d0 = rcls[0] == 2 ? ir_vrf() : ir_vr(); if (rnc > 1) d1 = rcls[1] == 2 ? ir_vrf() : ir_vr(); }
    else if (ft->ret->k != K_VOID && !IS_AGG(ft->ret)) d0 = ir_isfl(ft->ret) ? ir_vrf() : ir_vr();
    IrIns *i = ir_new(IR_CALL);
    { int *fa = malloc(sizeof(int) * (size_t)(2 * n + 1)); if (!fa) ir_bail();
      memcpy(fa, args, sizeof(int) * (size_t)n); memcpy(fa + n, ainfo, sizeof(int) * (size_t)n); free(args); free(ainfo); args = fa; }
    i->sym = s->label; i->args = args; i->nargs = n; i->k = (u8)ft->va;
    i->imm = plan.ns; i->d = d0; i->c = d1;
    if (d1 >= 0) { int m = ir_fl[d1] ? ir_vrf() : ir_vr(); ir_mov(m, d1); d1 = m; }      /* the second result is read by this copy only: no pass has to know that a call defines two registers */
    if (ft->ret->k == K_VOID) { IrE e = {3, -1, &tVOID}; return e; }
    if (IS_AGG(ft->ret)) {
    agg:;
        int addr = ir_addrslot(rslot);
        if (rnc > 0) for (int c = 0; c < rnc; c++) { int bytes = ft->ret->sz - 8 * c; ir_piece_store(addr, 8 * c, bytes > 8 ? 8 : bytes, c ? d1 : d0, rcls[c] == 2); }
        IrE e = {2, addr, ft->ret};
        return e;
    }
    return ir_val(d0, ft->ret);
}

static IrE ir_incdec(IrE lv, int delta, int post) {
    if (lv.kind != 1 && lv.kind != 2 && lv.kind != 4) ir_bail();
    Type *t = lv.ty;
    if (IS128(t)) {
        if (lv.kind != 2) ir_bail();
        int al, ah, ol, oh;
        ir_get128(lv, &al, &ah);
        ol = ir_vr(); ir_mov(ol, al);
        oh = ir_vr(); ir_mov(oh, ah);        /* the old value, before the store */
        int one = ir_const(1), lo, hi;
        if (delta > 0) { lo = ir_bin(B_ADD, al, one, 64); hi = ir_bin(B_ADD, ah, ir_setcc(CC_B, lo, al, 64), 64); }
        else { int c = ir_setcc(CC_E, al, ir_const(0), 64); lo = ir_bin(B_SUB, al, one, 64); hi = ir_bin(B_SUB, ah, c, 64); }
        IrE nv = ir_val128(lo, hi, t);
        ir_store(lv, nv);
        return post ? ir_val128(ol, oh, t) : nv;
    }
    if (ir_isfl(t)) {
        int old = ir_rv(lv), copy = -1, sg = ir_isf32(t);
        if (post) { copy = ir_vrf(); ir_mov(copy, old); }
        int one = ir_vrf(); IrIns *c = ir_new(IR_FCONST); c->d = one;
        if (sg) { float fv = 1.0f; unsigned fb; memcpy(&fb, &fv, 4); c->imm = fb; } else { double dv = 1.0; memcpy(&c->imm, &dv, 8); }
        int nv = ir_vrf(); IrIns *b = ir_new(IR_FBIN); b->d = nv; b->a = old; b->b = one; b->k = (u8)(delta > 0 ? 0 : 1); b->w = (u8)(sg ? 32 : 0);
        if (lv.kind == 1) ir_mov(lv.v, nv);
        else { IrIns *st = ir_new(IR_FSTORE); st->a = lv.v; st->b = nv; st->w = (u8)t->sz; }
        return post ? ir_val(copy, t) : ir_val(nv, t);
    }
    int step = ir_isptr(t) ? ir_elem(t)->sz : 1;
    int old = ir_rv(lv);
    int copy = -1;
    if (post) { copy = ir_vr(); ir_mov(copy, old); }
    int nv = ir_bin(B_ADD, old, ir_const(delta * step), ir_tw(t));
    if (!t->un && t->sz >= 4) ir_marks(nv);
    nv = ir_norm(nv, t);
    if (lv.kind == 1) ir_mov(lv.v, nv);
    else if (lv.kind == 4) nv = ir_bf_store(lv.v, t, nv);
    else { IrIns *i = ir_new(IR_STORE); i->a = lv.v; i->b = nv; i->w = (u8)(t->k == K_PTR ? 8 : t->sz); }
    return post ? ir_val(copy, t) : ir_val(nv, t);
}

static IrE ir_postfix(IrE e) {
    for (;;) {
        if (is_p(P1('['))) {
            tp++;
            int sv_nd = ir_nodecay; ir_nodecay = 0;
            IrE ix = ir_expr();
            ir_nodecay = sv_nd;
            expect(P1(']'));
            if (e.kind == 2 && e.ty->k == K_ARR) e = ir_val(e.v, ptr_to(e.ty->b));
            if (!ir_isptr(e.ty)) ir_bail();
            Type *el = ir_elem(e.ty);
            if (ir_isptr(ix.ty)) ir_bail();
            int b = ir_rv(e), i = ir_conv(ir_rv(ix), ix.ty, &tLONG);
            int addr = ir_bin(B_ADD, b, ir_scale(i, el->sz), 64);
            IrE m = {2, addr, el};
            e = m;
            if (el->k == K_ARR && !ir_nodecay) e = ir_val(addr, ptr_to(el->b));
        } else if (is_p(P2('-', '>')) || is_p(P1('.'))) {
            int arrow = is_p(P2('-', '>'));
            tp++;
            if (toks[tp].k != T_ID) ir_bail();
            Id *mn = toks[tp++].u.id;
            Type *st;
            int base;
            if (arrow) { if (!ir_isptr(e.ty) || e.ty->b->k != K_STRUCT) ir_bail(); st = e.ty->b; base = ir_rv(e); }
            else { if (e.kind != 2 || e.ty->k != K_STRUCT) ir_bail(); st = e.ty; base = e.v; }
            int off = 0;
            Member *m = find_member_opt(st, mn, &off);
            if (!m || m->ty->k == K_FUNC || (m->bf && m->ty->bw <= 0)) ir_bail();
            int addr = off ? ir_bin(B_ADD, base, ir_const(off), 64) : base;
            if (m->ty->k == K_ARR) { if (ir_nodecay) { IrE am = {2, addr, m->ty}; e = am; } else e = ir_val(addr, ptr_to(m->ty->b)); }
            else { IrE mm = {m->bf ? 4 : 2, addr, m->ty}; e = mm; }
        } else if (is_p(P1('(')) && ir_isptr(e.ty) && e.ty->b->k == K_FUNC) {
            int tg = ir_rv(e);
            e = ir_call_to(NULL, e.ty->b, tg);
        } else if (is_p(P2('+', '+'))) { tp++; e = ir_incdec(e, 1, 1); }
        else if (is_p(P2('-', '-'))) { tp++; e = ir_incdec(e, -1, 1); }
        else return e;
    }
}

/* functions that are one or two instructions: __builtin_ctz and friends, bswap, sqrt, fabs, floor ... (the argument is parsed here; kind 5: not one of them) */
static IrE ir_builtin(Id *f, int b) {
    static const u8 rm[] = {0, 9, 10, 11, 4};
    if (b >= 20 && f->sym && f->sym->kind == SK_FUNC && f->sym->ty->np != 1) ir_bail();
    int sf = b == 21 || b == 23;                    /* sqrtf, fabsf */
    Type *pt = b == 1 || b == 3 || b == 5 ? &tUINT : b == 2 || b == 4 || b == 6 ? &tULONG : sf ? &tFLOAT : &tDOUBLE;
    expect(P1('('));
    int sv_nd = ir_nodecay; ir_nodecay = 0;
    IrE e = ir_assign();
    ir_nodecay = sv_nd;
    expect(P1(')'));
    if (e.kind == 3 || !ir_scalar(e.ty)) ir_bail();
    int v = ir_cvt(e, pt);
    if (b < 20) {
        int w = pt->sz * 8, d = ir_vr();
        IrIns *i = ir_new(IR_UN);
        i->k = (u8)(b <= 2 ? UN_BSF : b <= 4 ? UN_BSR : UN_BSWAP); i->w = (u8)w; i->d = d; i->a = v;
        if (b == 3 || b == 4) d = ir_bink(B_XOR, d, w - 1, 32);
        return ir_val(d, b >= 5 ? pt : &tINT);
    }
    int d;
    if (b == 22 || b == 23) {
        int m = ir_vrf(); IrIns *c = ir_new(IR_FCONST); c->d = m; c->imm = sf ? 0x7fffffffLL : 0x7fffffffffffffffLL;
        d = ir_vrf(); IrIns *i = ir_new(IR_FBIN); i->k = 5; i->d = d; i->a = v; i->b = m; i->w = (u8)(sf ? 32 : 0);
    } else { d = ir_vrf(); IrIns *i = ir_new(IR_FUN); i->k = b < 24 ? 0 : rm[b - 23]; i->d = d; i->a = v; i->w = (u8)(sf ? 32 : 0); }
    return ir_val(d, pt);
}
static IrE ir_primary(void) {
    Tok *t = &toks[tp];
    if (t->k == T_ID && t->u.id == ID_alloca) ir_bail();
    if (t->k == T_NUM) {
        tp++;
        Type *nty = t->lg ? (t->un ? &tULONG : &tLONG) : (t->un ? &tUINT : &tINT);
        return ir_val(ir_const(nty->sz == 4 ? (nty->un ? (i64)(unsigned)t->u.v : (i64)(int)t->u.v) : t->u.v), nty);
    }
    if (t->k == T_FLT) {
        tp++;
        int d = ir_vrf();
        IrIns *i = ir_new(IR_FCONST);
        if (t->f) { float fv = (float)t->u.d; unsigned fb; memcpy(&fb, &fv, 4); i->imm = fb; }
        else { double dv = t->u.d; memcpy(&i->imm, &dv, 8); }
        i->d = d;
        return ir_val(d, t->f ? &tFLOAT : &tDOUBLE);
    }
    if (t->k == T_STR) {
        int total = 0;
        for (int k = tp; toks[k].k == T_STR; k++) { if (toks[k].lg) ir_bail(); total += TLEN(&toks[k]); }
        u8 *buf = malloc((size_t)total + 8);
        int n = 0;
        while (toks[tp].k == T_STR) { memcpy(buf + n, toks[tp].u.s, (size_t)TLEN(&toks[tp])); n += TLEN(&toks[tp]); tp++; }
        Id *l = new_str(buf, n);
        free(buf);
        int d = ir_vr();
        IrIns *i = ir_new(IR_ADDRSYM);
        i->d = d; i->sym = l;
        if (ir_nodecay) { IrE ae = {2, d, arr_of(&tCHAR, n + 1)}; return ae; }      /* sizeof "abc" is 4, not a pointer's 8 */
        return ir_val(d, ptr_to(&tCHAR));
    }
    if (t->k == T_P && t->u.p == P1('(')) {
        if (toks[tp + 1].k == T_P && toks[tp + 1].u.p == P1('{')) ir_bail();      /* a statement expression: the one-pass path */
        tp++;
        IrE e = ir_expr();
        expect(P1(')'));
        return e;
    }
    if (t->k != T_ID || t->u.id->kw) ir_bail();
    int islocal = 0;
    for (int i = ir_nlv - 1; i >= 0; i--) if (ir_lv[i].id == t->u.id) islocal = 1;
    if (toks[tp + 1].k == T_P && toks[tp + 1].u.p == P1('(') && !islocal && (!t->u.id->sym || t->u.id->sym->kind == SK_FUNC)) {
        Id *f = t->u.id;
        tp++;
        if (f->bi) return ir_builtin(f, f->bi);
        return ir_call(f);
    }
    return ir_ident();
}

static Type *ir_typeof(void) {         /* typeof(expr) while building IR: type only, drop the code */
    int save = ir_n, sv = ir_nodecay; ir_nodecay = 1; IrE e = ir_expr(); ir_nodecay = sv; ir_n = save;
    return e.ty;
}
static IrE ir_unary(void) {
    Tok *t = &toks[tp];
    if (t->k == T_ID && t->u.id->kw == KW_SIZEOF) {
        tp++;
        Type *ty;
        if (is_p(P1('(')) && type_start_at(tp + 1)) { tp++; ty = type_name(); expect(P1(')')); }
        else { int save = ir_n; ir_nodecay = 1; IrE e = ir_unary(); ir_nodecay = 0; ty = e.ty; ir_n = save; }
        if (ty->k == K_FUNC || ty->sz <= 0 || ty->vtp || (ty->k == K_ARR && ty->n < 0)) ir_bail();
        return ir_val(ir_const(ty->sz), &tULONG);
    }
    if (t->k == T_P) {
        int p = t->u.p;
        switch (p) {
        case P1('('):
            if (type_start_at(tp + 1)) {
                tp++;
                Type *ty = type_name();
                expect(P1(')'));
                if (is_p(P1('{')) && (ty->k == K_STRUCT || ty->k == K_ARR)) {          /* a compound literal */
                    if (ty->k == K_ARR && ty->n < 0) { tp++; ty = arr_of(ty->b, init_count(ty)); tp--; }
                    if (ty->sz <= 0 || ty->vtp || ty->sz > 4096 || ty->al > 16) ir_bail();
                    for (Type *z = ty; z->k == K_ARR; z = z->b) if (z->n <= 0 || z->b->vtp) ir_bail();
                    int sl = ir_newslot(ty->sz, ty->al < 1 ? 1 : ty->al), ad = ir_addrslot(sl);
                    ir_init_slot(ad, ty);
                    if (ty->k == K_ARR && !ir_nodecay) return ir_postfix(ir_val(ad, ptr_to(ty->b)));
                    IrE m = {2, ad, ty, 0};
                    return ir_postfix(m);
                }
                IrE e = ir_unary();
                if (ty->k == K_VOID) { ir_rv(e); IrE v = {3, -1, &tVOID}; return v; }
                if (IS128(ty) && e.kind != 3) { int lo, hi; ir_get128(e, &lo, &hi); return ir_val128(lo, hi, ty); }
                if (IS128(e.ty) && e.kind != 3) { if (ir_isfl(ty)) ir_bail(); ir_ty_ok(ty); return ir_val(ir_conv(ir_lo(e), &tULONG, ty), ty); }
                ir_ty_ok(ty);
                if (e.kind == 2 && e.ty->k == K_ARR && ir_nodecay) e = ir_val(e.v, ptr_to(e.ty->b));
                if (e.kind == 3 || e.ty->k == K_ARR) ir_bail();
                ir_ty_ok(e.ty);
                return ir_val(ir_conv(ir_rv(e), e.ty, ty), ty);
            }
            break;
        case P1('-'): { tp++; IrE e = ir_unary(); if (ir_isptr(e.ty)) ir_bail();
            if (e.kind != 3 && IS128(e.ty)) { int al, ah; ir_get128(e, &al, &ah); int z = ir_const(0); int lo = ir_bin(B_SUB, z, al, 64), c = ir_setcc(CC_NE, al, z, 64); return ir_val128(lo, ir_bin(B_SUB, ir_bin(B_SUB, z, ah, 64), c, 64), e.ty); }
            if (ir_isfl(e.ty)) { int v = ir_rv(e), m = ir_vrf(), d = ir_vrf(); IrIns *c = ir_new(IR_FCONST); c->d = m; c->imm = ir_isf32(e.ty) ? (i64)0x80000000LL : (i64)0x8000000000000000ULL; IrIns *b = ir_new(IR_FBIN); b->d = d; b->a = v; b->b = m; b->k = 4; b->w = (u8)(ir_isf32(e.ty) ? 32 : 0); return ir_val(d, e.ty); } Type *pt = promote(e.ty); int v = ir_conv(ir_rv(e), e.ty, pt); int z = ir_const(0); return ir_val(ir_norm(ir_bin(B_SUB, z, v, ir_tw(pt)), pt), pt); }
        case P1('+'): { tp++; IrE e = ir_unary(); if (ir_isptr(e.ty)) ir_bail(); Type *pt = promote(e.ty); return ir_val(ir_conv(ir_rv(e), e.ty, pt), pt); }
        case P1('~'): { tp++; IrE e = ir_unary(); if (ir_isptr(e.ty) || ir_isfl(e.ty)) ir_bail();
            if (e.kind != 3 && IS128(e.ty)) { int al, ah; ir_get128(e, &al, &ah); return ir_val128(ir_bin(B_XOR, al, ir_const(-1), 64), ir_bin(B_XOR, ah, ir_const(-1), 64), e.ty); } Type *pt = promote(e.ty); int v = ir_conv(ir_rv(e), e.ty, pt); int m = ir_const(-1); return ir_val(ir_norm(ir_bin(B_XOR, v, m, ir_tw(pt)), pt), pt); }
        case P1('!'): {
            tp++;
            IrE e = ir_unary();
            int v, z, w;
            ir_truth(e, &v, &z, &w);
            return ir_val(ir_setcc(CC_E, v, z, w), &tINT);
        }
        case P1('*'): {
            tp++;
            IrE e = ir_unary();
            if (e.ty->k == K_ARR && e.kind == 2 && e.ty->b->sz > 0 && e.ty->b->k != K_FUNC) {      /* *array: the first element, from the array's own address */
                Type *el = e.ty->b;
                if (el->k == K_ARR && !ir_nodecay) return ir_val(e.v, ptr_to(el->b));
                IrE m = {2, e.v, el, 0};
                return m;
            }
            if (!ir_isptr(e.ty)) ir_bail();
            if (e.ty->b && e.ty->b->k == K_FUNC) return ir_val(ir_rv(e), e.ty);        /* *fp designates the same function */
            Type *el = ir_elem(e.ty);
            IrE m = {2, ir_rv(e), el};
            if (el->k == K_ARR && !ir_nodecay) return ir_val(m.v, ptr_to(el->b));
            return m;
        }
        case P2('&', '&'): {                /* &&label */
            tp++;
            if (toks[tp].k != T_ID || toks[tp].u.id->kw) ir_bail();
            IrIns *i = ir_new(IR_ADDRSYM);
            i->d = ir_vr(); i->sym = goto_tid(toks[tp].u.id); i->sym->lstatic = 1;
            tp++;
            return ir_val(i->d, ptr_to(&tVOID));
        }
        case P1('&'): {
            tp++;
            int sv_nd = ir_nodecay; ir_nodecay = 1;
            IrE e = ir_unary();
            ir_nodecay = sv_nd;
            if (e.kind == 0 && e.ty->k == K_PTR && e.ty->b && e.ty->b->k == K_FUNC) return e;      /* &f designates the same function as f */
            if (e.kind != 2) ir_bail();
            return ir_val(e.v, ptr_to(e.ty));
        }
        case P2('+', '+'): case P2('-', '-'): { tp++; IrE e = ir_unary(); return ir_incdec(e, p == P2('+', '+') ? 1 : -1, 0); }
        }
    }
    return ir_postfix(ir_primary());
}

static IrE ir_logical(int andand, IrE l) {      /* l && r, l || r (the operator is consumed) */
    int r = ir_vr(), Lend = nl(), Lshort = nl();
    int lv, z, lw;
    ir_truth(l, &lv, &z, &lw);
    ir_cjmp(andand ? CC_E : CC_NE, lv, z, Lshort, lw);
    IrE rhs = ir_binary(andand ? 3 : 2);
    int rv, z2, rw;
    ir_truth(rhs, &rv, &z2, &rw);
    ir_mov(r, ir_setcc(CC_NE, rv, z2, rw));
    ir_jmp(Lend);
    ir_label(Lshort);
    IrIns *c = ir_new(IR_CONST);
    c->d = r; c->imm = andand ? 0 : 1;
    ir_label(Lend);
    return ir_val(r, &tINT);
}

static IrE ir_binary(int minprec) {
    IrE l = ir_unary();
    for (;;) {
        int pr = prec_of(&toks[tp]);
        if (pr == 0 || pr < minprec) return l;
        int p = toks[tp].u.p;
        tp++;
        if (p == P2('&', '&') || p == P2('|', '|')) { l = ir_logical(p == P2('&', '&'), l); continue; }
        IrE r = ir_binary(pr + 1);
        l = ir_binop(p, l, r);
    }
}

static int ir_assign_op(int p) {        /* the binary operator of  op=  or 0 */
    switch (p) {
    case P2('+', '='): return P1('+');
    case P2('-', '='): return P1('-');
    case P2('*', '='): return P1('*');
    case P2('/', '='): return P1('/');
    case P2('%', '='): return P1('%');
    case P2('&', '='): return P1('&');
    case P2('|', '='): return P1('|');
    case P2('^', '='): return P1('^');
    case P3('<', '<', '='): return P2('<', '<');
    case P3('>', '>', '='): return P2('>', '>');
    }
    return 0;
}
static int ir_cj_clean(int from);
static void ir_cj_or(int lab, int when);
static IrE ir_cond_expr(void) {
    if (ir_cj_clean(tp)) {                      /* a && b || c as a value: jumps, then 0 or 1 */
        int r = ir_vr(), Lf = nl(), Lend = nl();
        ir_cj_or(Lf, 0);
        IrIns *one = ir_new(IR_CONST); one->d = r; one->imm = 1;
        ir_jmp(Lend);
        ir_label(Lf);
        IrIns *zero = ir_new(IR_CONST); zero->d = r; zero->imm = 0;
        ir_label(Lend);
        return ir_val(r, &tINT);
    }
    IrE c = ir_binary(1);
    if (!is_p(P1('?'))) return c;
    tp++;
    int Lelse = nl(), Lend = nl();
    int cv, z, cw;
    ir_truth(c, &cv, &z, &cw);
    ir_cjmp(CC_E, cv, z, Lelse, cw);
    IrE a = ir_expr();
    if (a.kind == 3) {                          /* c ? voidcall : voidcall */
        expect(P1(':'));
        ir_jmp(Lend);
        ir_label(Lelse);
        IrE b = ir_cond_expr();
        if (b.kind != 3) ir_bail();
        ir_label(Lend);
        IrE vv = {3, -1, &tVOID};
        return vv;
    }
    if (IS128(a.ty)) {                          /* c ? 16-byte : x: a pair of registers carries the result */
        int al, ah;
        ir_get128(a, &al, &ah);
        int rl = ir_vr(), rh = ir_vr();
        ir_mov(rl, al); ir_mov(rh, ah);
        expect(P1(':'));
        ir_jmp(Lend);
        ir_label(Lelse);
        IrE b = ir_cond_expr();
        if (b.kind == 3 || ir_isfl(b.ty) || ir_isptr(b.ty)) ir_bail();
        int bl, bh;
        ir_get128(b, &bl, &bh);
        ir_mov(rl, bl); ir_mov(rh, bh);
        ir_label(Lend);
        return ir_val128(rl, rh, arith(a.ty, b.ty));
    }
    if (a.kind == 2 && a.ty->k == K_STRUCT) {   /* c ? struct : struct */
        int sl = ir_newslot(a.ty->sz, a.ty->al < 1 ? 1 : a.ty->al);
        if (a.ty->sz <= 0 || a.ty->al > 16 || a.ty->sz > 65536) ir_bail();
        IrE d = {2, ir_addrslot(sl), a.ty, 0};
        ir_store(d, a);
        expect(P1(':'));
        ir_jmp(Lend);
        ir_label(Lelse);
        IrE b = ir_cond_expr();
        if (b.kind != 2 || b.ty != a.ty) ir_bail();
        d.v = ir_addrslot(sl);
        ir_store(d, b);
        ir_label(Lend);
        d.v = ir_addrslot(sl);
        return d;
    }
    int av = ir_rv(a);
    int r = ir_isfl(a.ty) ? ir_vrf() : ir_vr();
    Type *rt;
    int mark = ir_n;
    (void)mark;
    expect(P1(':'));
    /* the result type needs both arms: generate the first arm into r after seeing the second arm's type, so go through a temporary */
    int t1 = r;
    int mi = ir_n;
    ir_mov(t1, av);
    ir_jmp(Lend);
    ir_label(Lelse);
    IrE b = ir_cond_expr();
    if (ir_isptr(a.ty) || ir_isptr(b.ty)) rt = ir_isptr(a.ty) ? a.ty : b.ty;
    else rt = arith(a.ty, b.ty);
    if (a.kind == 3 || b.kind == 3 || ir_isfl(b.ty) != ir_isfl(a.ty) || (ir_isfl(a.ty) && a.ty->k != b.ty->k)) ir_bail();
    if (ir_isfl(a.ty)) rt = a.ty;
    int bv = ir_conv(ir_rv(b), b.ty, rt);
    ir_mov(r, bv);
    ir_label(Lend);
    if (rt != a.ty && !(ir_isptr(rt)) && (a.ty->sz != rt->sz || a.ty->un != rt->un)) {      /* the first arm needs a conversion: insert it before its move into r */
        int n0 = ir_n;
        int cv = ir_conv(av, a.ty, rt);
        int k = ir_n - n0;
        if (k > 0) {
            IrIns *tmp = malloc(sizeof(IrIns) * (size_t)k);
            if (!tmp) ir_bail();
            memcpy(tmp, &ir_a[n0], sizeof(IrIns) * (size_t)k);
            ir_n = n0;
            memmove(&ir_a[mi + k], &ir_a[mi], sizeof(IrIns) * (size_t)(n0 - mi));
            memcpy(&ir_a[mi], tmp, sizeof(IrIns) * (size_t)k);
            free(tmp);
            ir_n = n0 + k;
        }
        ir_a[mi + k].a = cv;
    }
    return ir_val(r, rt);
}
static IrE ir_assign(void) {
    IrE l = ir_cond_expr();
    if (toks[tp].k != T_P) return l;
    int p = toks[tp].u.p;
    if (p == P1('=')) { tp++; IrE r = ir_assign(); return ir_store(l, r); }
    int op = ir_assign_op(p);
    if (!op) return l;
    tp++;
    if (l.kind != 1 && l.kind != 2 && l.kind != 4) ir_bail();
    IrE r = ir_assign();
    IrE cur = l;
    if (l.kind == 2) cur = l;
    IrE res = ir_binop(op, cur, r);
    return ir_store(l, res);
}
static IrE ir_expr(void) {
    IrE e = ir_assign();
    while (accept(P1(','))) { ir_rv(e.kind == 3 ? ir_val(0, &tINT) : e); e = ir_assign(); }
    return e;
}

/* jump to lab when the condition is true (when=1) or false (when=0) */
static void ir_jump_on(IrE e, int lab, int when) {
    if (e.kind != 3 && IS128(e.ty)) { int v, z, w; ir_truth(e, &v, &z, &w); ir_cjmp(when ? CC_NE : CC_E, v, z, lab, w); return; }
    int v = ir_rv(e);
    if (!ir_fl[v] && ir_iskc(v)) { if ((ir_kvv[v] != 0) == (when != 0)) ir_jmp(lab); return; }      /* a constant condition (for(;1;), while(1)) is a plain jump or nothing */
    if (ir_n > 0 && ir_a[ir_n - 1].op == IR_SETCC && ir_a[ir_n - 1].d == v) {
        IrIns s = ir_a[--ir_n];
        ir_cjmp(when ? s.cc : cc_inv(s.cc), s.a, s.b, lab, s.w);
        return;
    }
    int z, w;
    ir_truth(e, &v, &z, &w);
    ir_cjmp(when ? CC_NE : CC_E, v, z, lab, w);
}
/* conditions made of && and || jump straight to their targets; the tokens are looked at ahead to know whether an operand is the last one */
static int ir_cj_look(int from, int want, int *simple) {      /* want: 0 = '||', 1 = '&&' at depth 0 before the end of the expression; *simple (if given) is cleared by anything else that ends the pattern */
    int depth = 0;
    for (int t = from; toks[t].k != T_EOF; t++) {
        Tok *k = &toks[t];
        if (k->k != T_P) continue;
        int p = k->u.p;
        if (p == P1('(') || p == P1('[') || p == P1('{')) depth++;
        else if (p == P1(')') || p == P1(']') || p == P1('}')) { if (--depth < 0) return 0; }
        else if (depth == 0) {
            if (p == P2('|', '|')) { if (want == 0) return 1; if (want == 1) return 0; }
            else if (p == P2('&', '&') && !amp_label(t)) { if (want == 1) return 1; }
            else if (p == P1(';') || p == P1(',') || p == P1('?') || p == P1(':')) return 0;
            else if (is_assign_op(p) && simple) *simple = 0;
        }
    }
    return 0;
}
static int ir_cj_matching(int t) {              /* index of the ')' that closes the '(' at t */
    int depth = 0;
    for (; toks[t].k != T_EOF; t++) {
        if (toks[t].k != T_P) continue;
        int p = toks[t].u.p;
        if (p == P1('(') || p == P1('[') || p == P1('{')) depth++;
        else if (p == P1(')') || p == P1(']') || p == P1('}')) { if (--depth == 0) return t; }
    }
    return -1;
}
static int ir_cj_clean(int from) {           /* the expression is made of && and || with operators of higher precedence, and has at least one of them */
    int depth = 0, has = 0;
    for (int t = from; toks[t].k != T_EOF; t++) {
        Tok *k = &toks[t];
        if (k->k != T_P) continue;
        int p = k->u.p;
        if (p == P1('(') || p == P1('[') || p == P1('{')) depth++;
        else if (p == P1(')') || p == P1(']') || p == P1('}')) { if (--depth < 0) return has; }
        else if (depth == 0) {
            if (p == P2('&', '&') && amp_label(t)) return 0;
            if (p == P2('&', '&') || p == P2('|', '|')) has = 1;
            else if (p == P1(';')) return has;
            else if (p == P1(',') || p == P1('?') || p == P1(':') || is_assign_op(p)) return 0;
        }
    }
    return 0;
}
static void ir_cj_or(int lab, int when);
static void ir_cj_leaf(int lab, int when) {
    while (toks[tp].k == T_P && toks[tp].u.p == P1('!') && toks[tp + 1].k == T_P && toks[tp + 1].u.p == P1('(')) {
        int m = ir_cj_matching(tp + 1);
        if (m < 0) break;
        Tok *nx = &toks[m + 1];
        int p = nx->k == T_P ? nx->u.p : 0;
        if (!(p == P2('&', '&') || p == P2('|', '|') || p == P1(')') || p == P1(';'))) break;
        tp += 2; ir_cj_or(lab, !when); expect(P1(')'));
        return;
    }
    if (toks[tp].k == T_P && toks[tp].u.p == P1('(')) {
        int m = ir_cj_matching(tp);
        if (m > 0) {
            Tok *nx = &toks[m + 1];
            int p = nx->k == T_P ? nx->u.p : 0;
            if ((p == P2('&', '&') || p == P2('|', '|') || p == P1(')') || p == P1(';')) && ir_cj_clean(tp + 1)) {
                tp++; ir_cj_or(lab, when); expect(P1(')'));
                return;
            }
        }
    }
    IrE e = ir_binary(4);
    ir_jump_on(e, lab, when);
}
static void ir_cj_and(int lab, int when) {
    if (!ir_cj_look(tp, 1, NULL)) { ir_cj_leaf(lab, when); return; }
    if (!when) { ir_cj_leaf(lab, 0); while (accept(P2('&', '&'))) ir_cj_leaf(lab, 0); return; }
    int skip = nl();
    ir_cj_leaf(skip, 0);
    while (accept(P2('&', '&'))) { if (ir_cj_look(tp, 1, NULL)) ir_cj_leaf(skip, 0); else ir_cj_leaf(lab, 1); }
    ir_label(skip);
}
static void ir_cj_or(int lab, int when) {
    if (!ir_cj_look(tp, 0, NULL)) { ir_cj_and(lab, when); return; }
    if (when) { ir_cj_and(lab, 1); while (accept(P2('|', '|'))) ir_cj_and(lab, 1); return; }
    int ok = nl();
    ir_cj_and(ok, 1);
    while (accept(P2('|', '|'))) { if (ir_cj_look(tp, 0, NULL)) ir_cj_and(ok, 1); else ir_cj_and(lab, 0); }
    ir_label(ok);
}
static void ir_cond_jump(int lab, int when) {
    if (ir_cj_clean(tp)) { ir_cj_or(lab, when); return; }
    IrE e = ir_expr();
    ir_jump_on(e, lab, when);
}

static IrIns *ir_cut(int from, int *n) {         /* take the instructions from `from` out of the stream */
    *n = ir_n - from;
    IrIns *s = malloc((size_t)(*n ? *n : 1) * sizeof *s);
    if (!s) ir_bail();
    memcpy(s, ir_a + from, (size_t)*n * sizeof *s);
    ir_n = from;
    return s;
}
static void ir_paste(IrIns *s, int n) {
    for (int i = 0; i < n; i++) { IrIns *d = ir_new(0); *d = s[i]; }
    free(s);
}

static void ir_stmt(void);
static void ir_insert(int at, IrIns x);
static struct { Id *id; int l, defd; } ir_gl[1024];
static int ir_ngl;
static int ir_disp, ir_dispv;               /* goto *p: every one jumps to the label ir_disp with the address in ir_dispv; the one indirect jump there knows all the labels whose address is taken */
static int ir_golab(Id *id, int def) {
    int i;
    for (i = 0; i < ir_ngl; i++) if (ir_gl[i].id == id) break;
    if (i == ir_ngl) { if (ir_ngl >= 1024) ir_bail(); ir_gl[i].id = id; ir_gl[i].l = nl(); ir_gl[i].defd = 0; ir_ngl++; }
    if (def) { if (ir_gl[i].defd) ir_bail(); ir_gl[i].defd = 1; }
    return ir_gl[i].l;
}
static void ir_zero(int addr, int size) {
    if (size > 32) { IrIns *c = ir_new(IR_COPY); c->a = c->b = addr; c->imm = size; c->k = 1; return; }      /* a long fill: rep stos (an IR_COPY whose source is its own address) */
    int z = ir_const(0);
    for (int o = 0; o < size; ) {
        int w = size - o >= 8 ? 8 : size - o >= 4 ? 4 : size - o >= 2 ? 2 : 1;
        IrIns *st = ir_new(IR_STORE);
        st->a = addr; st->b = z; st->w = (u8)w; st->imm = o;
        o += w;
    }
}
static void ir_store_at(int addr, i64 off, Type *ft, IrE e) {
    if (e.kind == 3 || !ir_scalar(ft) || !ir_scalar(e.ty)) ir_bail();
    int v = ir_cvt(e, ft);
    IrIns *st = ir_new(ir_isfl(ft) ? IR_FSTORE : IR_STORE);
    st->a = addr; st->b = v; st->w = (u8)(ft->k == K_PTR ? 8 : ft->sz); st->imm = off;
}
/* `{ ... }` for an array or struct at addr + off: scalar elements, and braced sub-aggregates (an array of structs) recursively */
static void ir_init_braces(int addr, i64 off, Type *dt) {
    expect(P1('{'));
    if (dt->k == K_ARR) {
        Type *et = dt->b;
        i64 i = 0;
        while (!is_p(P1('}'))) {
            if (is_p(P1('['))) { tp++; i = const_int(); expect(P1(']')); if (!accept(P1('=')) || i < 0) ir_bail(); }
            if (is_p(P1('.'))) ir_bail();
            if (i >= dt->n) ir_bail();
            if (et->k == K_STRUCT || et->k == K_ARR) { if (!is_p(P1('{'))) ir_bail(); ir_init_braces(addr, off + i * et->sz, et); }
            else { if (!ir_scalar(et) || is_p(P1('{'))) ir_bail(); IrE e = ir_assign(); ir_store_at(addr, off + i * et->sz, et, e); }
            i++;
            if (!accept(P1(','))) break;
        }
    } else if (dt->k == K_STRUCT) {                       /* a union takes its first member */
        int i = 0;
        while (!is_p(P1('}'))) {
            if (is_p(P1('.'))) {
                if (toks[tp + 1].k != T_ID) ir_bail();
                for (i = 0; i < dt->nmem && dt->mem[i].name != toks[tp + 1].u.id; i++) {}
                if (i >= dt->nmem) ir_bail();
                tp += 2;
                if (!accept(P1('='))) ir_bail();
                if (dt->isunion) i -= 1000000;
            }
            if (is_p(P1('['))) ir_bail();
            if (i >= (dt->isunion ? 1 : dt->nmem)) ir_bail();
            Member *m = &dt->mem[i < 0 ? i + 1000000 : i];
            if (i < 0) i = 0;
            if (!m->name) ir_bail();
            if (m->bf) {      /* a named bit-field: a read-modify-write of its storage unit */
                if (m->ty->bw <= 0 || is_p(P1('{'))) ir_bail();
                IrE e = ir_assign();
                if (e.kind == 3 || !ir_scalar(e.ty) || ir_isfl(e.ty) || ir_isptr(e.ty)) ir_bail();
                int v = ir_conv(ir_rv(e), e.ty, m->ty);
                int fa = addr;
                if (off + m->off) { int c = ir_const(off + m->off); fa = ir_bin(B_ADD, addr, c, 64); }
                (void)ir_bf_store(fa, m->ty, v);
                i++;
                if (!accept(P1(','))) break;
                continue;
            }
            if (m->ty->k == K_STRUCT || m->ty->k == K_ARR) { if (!is_p(P1('{'))) ir_bail(); ir_init_braces(addr, off + m->off, m->ty); }
            else { if (!ir_scalar(m->ty) || is_p(P1('{'))) ir_bail(); IrE e = ir_assign(); ir_store_at(addr, off + m->off, m->ty, e); }
            i++;
            if (!accept(P1(','))) break;
        }
    } else ir_bail();
    expect(P1('}'));
}
/* `= { a, b, c }` for arrays and structs of scalars, and `= "text"` for char arrays; the rest is zero */
static void ir_init_slot(int addr, Type *dt) {
    if (dt->sz > 4096) ir_bail();
    if (dt->k == K_ARR && braced_string(dt)) { tp++; ir_init_slot(addr, dt); accept(P1(',')); expect(P1('}')); return; }
    if (toks[tp].k == T_STR) {
        if (dt->k != K_ARR || dt->b->k != K_CHAR || toks[tp].lg) ir_bail();
        int total = 0;
        for (int k = tp; toks[k].k == T_STR; k++) { if (toks[k].lg) ir_bail(); total += TLEN(&toks[k]); }
        u8 *buf = malloc((size_t)total + 1);
        if (!buf) ir_bail();
        int n = 0;
        while (toks[tp].k == T_STR) { memcpy(buf + n, toks[tp].u.s, (size_t)TLEN(&toks[tp])); n += TLEN(&toks[tp]); tp++; }
        if (n + 1 > dt->sz && !(n == dt->sz)) { free(buf); ir_bail(); }
        ir_zero(addr, dt->sz);
        for (int o = 0; o < n; ) {
            int w = n - o >= 8 ? 8 : n - o >= 4 ? 4 : n - o >= 2 ? 2 : 1;
            i64 v = 0;
            for (int q = w - 1; q >= 0; q--) v = (v << 8) | buf[o + q];
            int cv = ir_const(v);
            IrIns *st = ir_new(IR_STORE);
            st->a = addr; st->b = cv; st->w = (u8)w; st->imm = o;
            o += w;
        }
        free(buf);
        return;
    }
    ir_zero(addr, dt->sz);
    ir_init_braces(addr, 0, dt);
}
static void ir_decl(void) {
    int storage;
    int dstart = tp;
    Type *base = declspec(&storage);
    int dal = spec_align;
    if (storage != 0 && storage != KW_REGISTER && storage != KW_STATIC) ir_bail();
    if (accept(P1(';'))) return;
    for (;;) {
        Decl d = declarator(base);
        if (!d.name) ir_bail();
        { int aa = attr_align_of(dstart, tp); if (aa > dal) dal = aa; }
        if (storage == KW_STATIC) {
            Type *dt = d.ty;
            if (dt->k == K_FUNC || dt->vtp || dt->sz <= 0 && !(dt->k == K_ARR && is_p(P1('=')))) ir_bail();
            if (is_p(P1('=')) && dt->k == K_ARR && dt->n < 0) { tp++; dt = arr_of(dt->b, init_count(dt)); tp--; }
            if (ir_nlv >= 500) ir_bail();
            char nm[512];
            int n = snprintf(nm, sizeof nm, "g_%s_%s_%d", ir_name, d.name->s, ++nstr);
            Id *label = intern(nm, n);
            dlabel(label, imax(imax(dt->al, dal), 1));
            label->lstatic = 1;
            ir_lv[ir_nlv].id = d.name; ir_lv[ir_nlv].ty = dt; ir_lv[ir_nlv].v = -1; ir_lv[ir_nlv].slot = -1; ir_lv[ir_nlv].lab = label;
            ir_nlv++;
            if (accept(P1('='))) init_data_top(dt); else dzero(imax(dt->sz, 1));
            if (!accept(P1(','))) break;
            continue;
        }
        if (ir_nlv >= 500) ir_bail();
        int atk = 0;
        for (int q = 0; q < ir_natk; q++) if (ir_atk[q] == d.name) atk = 1;
        int slot = -1, v = -1;
        Type *dt = d.ty;
        if (dt->k == K_ARR || dt->k == K_STRUCT || IS128(dt)) {
            if (dt->k == K_ARR && dt->n < 0 && is_p(P1('='))) { tp++; dt = arr_of(dt->b, init_count(dt)); tp--; }      /* int a[] = {...}: the initializer gives the length */
            if (dt->sz <= 0 || dt->vtp || dt->n < -1 || (dt->k == K_ARR && dt->n <= 0) || dt->sz > 4096) ir_bail();
            for (Type *z = dt; z->k == K_ARR; z = z->b) if (z->n <= 0 || z->b->vtp) ir_bail();
            if (ir_nslots >= IR_MAXSL) ir_bail();
            if (dt->al > 16 || dal > 16) ir_bail();
            slot = ir_nslots++; ir_slots[slot].fixed = 0; ir_slots[slot].size = dt->sz; ir_slots[slot].al = dt->al > 16 ? 16 : dt->al < 1 ? 1 : dt->al;
        } else {
            ir_ty_ok(dt);
            if (atk && dal > 16) ir_bail();
            if (atk) { if (ir_nslots >= IR_MAXSL) ir_bail(); slot = ir_nslots++; ir_slots[slot].fixed = 0; ir_slots[slot].size = dt->sz; ir_slots[slot].al = dt->sz; }
            else v = ir_isfl(dt) ? ir_vrf() : ir_vr();
        }
        ir_lv[ir_nlv].id = d.name; ir_lv[ir_nlv].ty = dt; ir_lv[ir_nlv].v = v; ir_lv[ir_nlv].slot = slot; ir_lv[ir_nlv].lab = 0;
        ir_nlv++;
        if (accept(P1('='))) {
            if ((is_p(P1('{')) || toks[tp].k == T_STR) && slot >= 0 && dt->k != K_PTR) {
                int a = ir_vr();
                IrIns *x = ir_new(IR_ADDRSLOT);
                x->d = a; x->imm = slot;
                ir_init_slot(a, dt);
                if (!accept(P1(','))) break;
                continue;
            }
            if (is_p(P1('{')) || toks[tp].k == T_STR && dt->k != K_PTR) ir_bail();
            if (dt->k == K_ARR) ir_bail();
            IrE e = ir_assign();
            if (e.kind == 3) ir_bail();
            if (slot < 0) ir_mov(v, ir_cvt(e, dt));
            else {
                int a = ir_vr();
                IrIns *x = ir_new(IR_ADDRSLOT);
                x->d = a; x->imm = slot;
                IrE lhs = {2, a, dt};
                ir_store(lhs, e);
            }
        }
        if (!accept(P1(','))) break;
    }
    expect(P1(';'));
}
static void ir_block(void) {            /* after the '{' */
    int mark = ir_nlv;
    while (!is_p(P1('}'))) {
        if (toks[tp].k == T_EOF) ir_bail();
        ir_stmt();
    }
    tp++;
    ir_nlv = mark;
}
static void ir_stmt(void) {
    Tok *t = &toks[tp];
    if (t->k == T_P && t->u.p == P1(';')) { tp++; return; }
    if (t->k == T_P && t->u.p == P1('{')) { tp++; ir_block(); return; }
    if (t->k == T_ID && !t->u.id->kw && toks[tp + 1].k == T_P && toks[tp + 1].u.p == P1(':')) {
        int l = ir_golab(t->u.id, 1);
        tp += 2;
        ir_label(l);
        ir_stmt();
        return;
    }
    if (t->k == T_ID && t->u.id->kw) {
        int kw = t->u.id->kw;
        switch (kw) {
        case KW_IF: {
            tp++;
            expect(P1('('));
            int Lelse = nl();
            ir_cond_jump(Lelse, 0);
            expect(P1(')'));
            ir_stmt();
            if (is_kw(KW_ELSE)) {
                tp++;
                int Lend = nl();
                ir_jmp(Lend);
                ir_label(Lelse);
                ir_stmt();
                ir_label(Lend);
            } else ir_label(Lelse);
            return;
        }
        case KW_WHILE: {
            tp++;
            expect(P1('('));
            int Lbody = nl(), Lcond = nl(), Lend = nl();
            int c0 = ir_n;
            ir_cond_jump(Lbody, 1);
            expect(P1(')'));
            int cn;
            IrIns *cs = ir_cut(c0, &cn);
            ir_jmp(Lcond);
            ir_label(Lbody);
            if (ir_ld >= 60) ir_bail();
            ir_brk[ir_ld] = Lend; ir_cnt[ir_ld] = Lcond; ir_ld++;
            ir_stmt();
            ir_ld--;
            ir_label(Lcond);
            ir_paste(cs, cn);
            ir_label(Lend);
            return;
        }
        case KW_DO: {
            tp++;
            int Lbody = nl(), Lcond = nl(), Lend = nl();
            ir_label(Lbody);
            if (ir_ld >= 60) ir_bail();
            ir_brk[ir_ld] = Lend; ir_cnt[ir_ld] = Lcond; ir_ld++;
            ir_stmt();
            ir_ld--;
            if (!is_kw(KW_WHILE)) ir_bail();
            tp++;
            expect(P1('('));
            ir_label(Lcond);
            ir_cond_jump(Lbody, 1);
            expect(P1(')'));
            expect(P1(';'));
            ir_label(Lend);
            return;
        }
        case KW_FOR: {
            tp++;
            expect(P1('('));
            int mark = ir_nlv;
            if (!accept(P1(';'))) {
                if (type_start_at(tp)) ir_decl();
                else { IrE e = ir_expr(); ir_discard(e); expect(P1(';')); }
            }
            int Lbody = nl(), Lcont = nl(), Lcond = nl(), Lend = nl();
            int c0 = ir_n, cn = 0, sn = 0;
            IrIns *cs = NULL, *ss = NULL;
            int hascond = !is_p(P1(';'));
            if (hascond) ir_cond_jump(Lbody, 1); else ir_jmp(Lbody);
            cs = ir_cut(c0, &cn);
            expect(P1(';'));
            int s0 = ir_n;
            if (!is_p(P1(')'))) { IrE e = ir_expr(); ir_discard(e); }
            ss = ir_cut(s0, &sn);
            expect(P1(')'));
            ir_jmp(Lcond);
            ir_label(Lbody);
            if (ir_ld >= 60) ir_bail();
            ir_brk[ir_ld] = Lend; ir_cnt[ir_ld] = Lcont; ir_ld++;
            ir_stmt();
            ir_ld--;
            ir_label(Lcont);
            ir_paste(ss, sn);
            ir_label(Lcond);
            ir_paste(cs, cn);
            ir_label(Lend);
            ir_nlv = mark;
            return;
        }
        case KW_SWITCH: {
            tp++;
            expect(P1('('));
            IrE e = ir_expr();
            expect(P1(')'));
            if (e.kind == 3 || !ir_scalar(e.ty) || ir_isptr(e.ty) || ir_isfl(e.ty) || ir_nsw >= 8 || ir_ld >= 60) ir_bail();
            Type *pt = promote(e.ty);
            int v = ir_conv(ir_rv(e), e.ty, pt);
            IrSw *sw = &ir_sw[ir_nsw++];
            sw->n = 0; sw->dflt = -1; sw->nrange = 0;
            int Lend = nl(), b0 = ir_n;
            ir_brk[ir_ld] = Lend; ir_cnt[ir_ld] = ir_ld ? ir_cnt[ir_ld - 1] : -1; ir_ld++;
            ir_stmt();
            ir_ld--;
            int bn;
            IrIns *body = ir_cut(b0, &bn);
            int w = ir_tw(pt), n = sw->n;
            i64 mn = 0, mx = 0;
            for (int i = 0; i < n; i++) { if (!i || sw->val[i] < mn) mn = sw->val[i]; if (!i || sw->val[i] > mx) mx = sw->val[i]; }
            int ldef = sw->dflt >= 0 ? sw->dflt : Lend;
            if (!lpcc_arm64 && !sw->nrange && n >= 5 && mx - mn < 4000 && mx - mn + 1 <= 3 * (i64)n + 8 && (w == 64 || (mn >= -2147483647LL && mx <= 2147483647LL))) {
                int span = (int)(mx - mn + 1);
                IrIns *j = ir_new(IR_JTAB);
                j->a = v; j->imm = mn; j->lab = ldef; j->w = (u8)w; j->sg = (u8)!pt->un; j->ntab = span;
                j->args = malloc(sizeof(int) * (size_t)span);
                if (!j->args) ir_bail();
                for (int q = 0; q < span; q++) { j->args[q] = ldef; for (int i = 0; i < n; i++) if (sw->val[i] == mn + q) { j->args[q] = sw->lab[i]; break; } }
            } else {
                for (int i = 0; i < n; i++) {
                    if (sw->hi[i] != sw->val[i]) { int lo = ir_const(sw->val[i]); int t = ir_bin(B_SUB, v, lo, w); int c = ir_const(sw->hi[i] - sw->val[i]); ir_cjmp(CC_BE, t, c, sw->lab[i], w); }
                    else { int c = ir_const(sw->val[i]); ir_cjmp(CC_E, v, c, sw->lab[i], w); }
                }
                ir_jmp(ldef);
            }
            ir_paste(body, bn);
            ir_label(Lend);
            ir_nsw--;
            return;
        }
        case KW_CASE: {
            tp++;
            if (!ir_nsw) ir_bail();
            i64 val = const_int(), hi = val;
            if (is_p(P3('.', '.', '.'))) { tp++; hi = const_int(); if (hi < val) ir_bail(); }
            expect(P1(':'));
            IrSw *sw = &ir_sw[ir_nsw - 1];
            if (sw->n >= 256) ir_bail();
            for (int i = 0; i < sw->n; i++) if (val <= sw->hi[i] && hi >= sw->val[i]) ir_bail();      /* duplicate: the other path reports it */
            int l = nl();
            sw->val[sw->n] = val; sw->hi[sw->n] = hi; if (hi != val) sw->nrange++; sw->lab[sw->n] = l; sw->n++;
            ir_label(l);
            if (!is_p(P1('}'))) ir_stmt();      /* the labelled statement belongs to the label: `if (c) case 1: { }` */
            return;
        }
        case KW_DEFAULT: {
            tp++;
            if (!ir_nsw) ir_bail();
            expect(P1(':'));
            IrSw *sw = &ir_sw[ir_nsw - 1];
            if (sw->dflt >= 0) ir_bail();
            sw->dflt = nl();
            ir_label(sw->dflt);
            if (!is_p(P1('}'))) ir_stmt();      /* the labelled statement belongs to the label: `if (c) case 1: { }` */
            return;
        }
        case KW_GOTO: {
            tp++;
            if (accept(P1('*'))) {
                IrE e = ir_expr();
                expect(P1(';'));
                if (!ir_isptr(e.ty)) ir_bail();
                int v = ir_rv(e);
                if (ir_disp < 0) { ir_disp = nl(); ir_dispv = ir_vr(); }
                ir_mov(ir_dispv, v);
                ir_jmp(ir_disp);
                return;
            }
            if (toks[tp].k != T_ID || toks[tp].u.id->kw) ir_bail();
            int l = ir_golab(toks[tp].u.id, 0);
            tp++; expect(P1(';'));
            ir_jmp(l);
            return;
        }
        case KW_BREAK: tp++; expect(P1(';')); if (!ir_ld) ir_bail(); ir_jmp(ir_brk[ir_ld - 1]); return;
        case KW_CONTINUE: tp++; expect(P1(';')); if (!ir_ld || ir_cnt[ir_ld - 1] < 0) ir_bail(); ir_jmp(ir_cnt[ir_ld - 1]); return;
        case KW_RETURN: {
            tp++;
            IrIns *i;
            if (accept(P1(';'))) { if (ir_ret->k != K_VOID) ir_bail(); i = ir_new(IR_RET); return; }
            IrE e = ir_expr();
            expect(P1(';'));
            if (ir_ret->k == K_VOID || e.kind == 3) ir_bail();
            if (IS_AGG(ir_ret)) {
                if (IS128(ir_ret)) { int sl = ir_newslot(16, 16), ad = ir_addrslot(sl); IrE lhs = {2, ad, ir_ret, 0}; ir_store(lhs, e); e = lhs; }
                if (e.kind != 2 || !IS_AGG(e.ty) || e.ty->sz != ir_ret->sz) ir_bail();
                if (ir_hv >= 0) {
                    IrIns *cp = ir_new(IR_COPY);
                    cp->a = ir_hv; cp->b = e.v; cp->imm = ir_ret->sz;
                    i = ir_new(IR_RET);
                    i->a = ir_hv;
                    return;
                }
                int p0 = ir_piece_load(e.v, 0, ir_ret->sz > 8 ? 8 : ir_ret->sz, ir_rcls[0] == 2), p1 = -1;
                if (ir_rnc > 1) p1 = ir_piece_load(e.v, 8, ir_ret->sz - 8, ir_rcls[1] == 2);
                i = ir_new(IR_RET);
                i->a = p0; i->c = p1;
                return;
            }
            int v = ir_cvt(e, ir_ret);
            i = ir_new(IR_RET);
            i->a = v;
            return;
        }
        default: break;
        }
    }
    if (type_start_at(tp)) { ir_decl(); return; }
    IrE e = ir_expr();
    ir_discard(e);
    expect(P1(';'));
}


/* ---- register allocation: linear scan over live intervals ---- */
static int *ir_s, *ir_e, *ir_loc, *ir_nd, *ir_cap_unused;
static i64 *ir_cv;
static u8 *ir_imm, *ir_need;
static u8 *ir_sv;                 /* a value live across calls kept in a caller-saved register: stored before each call, reloaded after */
static int *ir_svl, ir_nsvl;
static u8 *ir_svs;                /* the slot already holds the register's value (straight-line code since the last store) */
static int *ir_ra;                /* a spilled single-def address of a frame slot: slot+1, rebuilt with lea at each use */
static long *ir_wt;
static char *ir_ab;               /* the block that holds all the per-vreg tables */
static int *ir_nu;                /* how many operands read each vreg (the whole function) */
enum { CC_P = 10 };
static int ir_csused, ir_np, ir_nsl, *ir_sl, ir_rgon;       /* ir_rgon: allocated over exact live ranges (rg_*) */
static int ir_vvec[64], ir_nvv;
static const int IR_CS[6] = {RBX, 12, 13, 14, 15, RBP};
static int getenv_r11(void) { static int v = -1; if (v < 0) v = getenv("LPCC_NOR11") != NULL; return v; }
static int ir_nofp;
static int ir_F, ir_FX, ir_FS;                 /* without a frame pointer: rsp + ir_F is the base of the slots; ir_FS: what `sub rsp` takes after the pushes; ir_FX: added for places above the frame (stack arguments) */
#define IR_SB (ir_nofp ? RSP : RBP)
#define IR_ISCS(r) ((r) == RBX || (r) >= 12 || (r) == RBP)
static i64 ir_so(i64 o) { return ir_nofp ? o + ir_F + (o > 0 ? ir_FX : 0) : o; }
static const int IR_CL[6] = {RSI, RDI, 8, 9, 10, 11};      /* r11 is the target register of an indirect call: not for values that live around one */
#define IR_NCL (getenv_r11() ? 5 : 6)
#define IR_IMM_OK(v) (ir_imm[v] && !ir_need[v])

static int ir_fits(i64 v) { return v >= -2147483647LL && v <= 2147483647LL; }
static void ir_use(int v, int pos) {
    if (v < 0) return;
    if (ir_s[v] > pos) ir_s[v] = pos;
    if (ir_e[v] < pos) ir_e[v] = pos;
}
/* which fields an instruction reads: 1 a, 2 b, 4 c, 8 d; 16: c too when sg == 1 (a memory operand), 32: c too when sg is set.  A field below 0 is not there.
 * (A table and additions instead of a switch: these loops run over every instruction many times, and the jumps were guessed wrong half the time) */
static const u8 ox_m[64] = {
    [IR_MOV] = 1, [IR_EXT] = 1, [IR_UN] = 1, [IR_FUN] = 1, [IR_FMOV] = 1, [IR_I2F] = 1, [IR_F2I] = 1, [IR_F2F] = 1, [IR_FSPLAT] = 1, [IR_VSPLATI] = 1, [IR_VHSUM] = 1, [IR_XBIT] = 1, [IR_FHI] = 1, [IR_JTAB] = 1,
    [IR_LOAD] = 5, [IR_FLOAD] = 5, [IR_RET] = 5, [IR_STORE] = 7, [IR_FSTORE] = 7, [IR_RMW] = 7, [IR_SEL] = 15,
    [IR_BIN] = 3 | 16, [IR_SETCC] = 3 | 16, [IR_VIOP] = 3 | 16, [IR_FPACK] = 3 | 16, [IR_CJMP] = 3 | 16, [IR_COPY] = 3 | 16, [IR_FBIN] = 3 | 32};
#if defined(__GNUC__) && !defined(__TINYC__)
#define ir_ctz(m) __builtin_ctzll(m)
#else
static int ir_ctz(u64 m) { int g = 0; while (!(m & 0xffff)) { m >>= 16; g += 16; } while (!(m & 1)) { m >>= 1; g++; } return g; }
#endif
static u8 ox_t[64 * 4];                 /* by op and sg (0 .. 2): bits 0 .. 2: reads a, b, c; 3: reads d; 4: a call, its arguments */
static void ox_init(void) {
    if (ox_t[IR_MOV * 4]) return;
    for (int o = 0; o < 64; o++) for (int g = 0; g < 4; g++) {
        unsigned m = ox_m[o];
        ox_t[o * 4 + g] = (u8)((m & 15) | (m >> 2 & (unsigned)(g == 1) << 2) | (m >> 3 & (unsigned)(g != 0) << 2) | (o == IR_CALL ? 16 : 0));
    }
}
static inline unsigned ox_mask(const IrIns *i) { return ox_t[i->op * 4 + i->sg]; }
static void ir_uses(IrIns *i, int *u, int *n) {
    unsigned m = ox_mask(i);
    int k = 0;
    u[k] = i->a; k += (int)(m & 1) & (i->a >= 0);
    if (m & 2) { u[k] = i->b; k += i->b >= 0; }
    if (m & 4) { u[k] = i->c; k += i->c >= 0; if (m & 8) u[k++] = i->d; }
    *n = k;
}
/* uses[v]++ for every operand of x (the same operands ir_uses lists), without the intermediate array */
static void ir_count_uses(IrIns *i, int *uses) {
    unsigned m = ox_mask(i);
    uses[i->a & ~(i->a >> 31)] += (int)(m & 1) & (i->a >= 0);           /* without jumps: they would be taken at random; what is not there adds 0 to uses[0] */
    uses[i->b & ~(i->b >> 31)] += (int)(m >> 1 & 1) & (i->b >= 0);
    if (m & 4) { if (i->c >= 0) uses[i->c]++; if (m & 8) uses[i->d]++; }
    if (m & 16) for (int k = 0; k < i->nargs; k++) uses[i->args[k]]++;
}
static int ir_imm_slot(IrIns *i, int which);
static int ir_frameless;
static int ir_imm_slot(IrIns *i, int which) {       /* may operand `which` (0 = a, 1 = b) be an immediate? */
    if (i->op == IR_STORE || i->op == IR_RMW || ((i->op == IR_SETCC || i->op == IR_CJMP) && i->sg == 1)) return which == (i->a >= 0);
    if (i->op == IR_SEL) return i->w > 1 && which == 1;
    if (i->op == IR_BIN && i->sg == 1) return 0;
    if (i->op == IR_BIN && which == 0 && i->k == B_SUB && !i->sg) return !ir_imm[i->b];
    if (i->op == IR_RET) return which == 0 && i->c < 0 && i->a >= 0 && !ir_fl[i->a];
    if (which != 1) return 0;
    if (i->op == IR_SETCC || i->op == IR_CJMP) return i->w > 1;
    if (i->op == IR_BIN) {
        if (i->k <= B_SAR || i->k == B_ROL) return 1;
        if (i->k == B_DIV || i->k == B_UDIV || i->k == B_UMOD) return ir_imm[i->b] && ir_cv[i->b] >= 2 && (ir_cv[i->b] & (ir_cv[i->b] - 1)) == 0;
    }
    return 0;
}
/* IR clean-up before allocation: dead definitions go, and `t = a op b; v = t` becomes `v = a op b` */
#define IR_PUREMASK ((1ULL << IR_FPACK) | (1ULL << IR_FHI) | (1ULL << IR_XBIT) | (1ULL << IR_ADDRSLOT) | (1ULL << IR_FCONST) | (1ULL << IR_FMOV) | (1ULL << IR_FBIN) | (1ULL << IR_FLOAD) | (1ULL << IR_I2F) | (1ULL << IR_F2I) | (1ULL << IR_F2F) | (1ULL << IR_UN) | (1ULL << IR_FUN) | (1ULL << IR_CONST) | (1ULL << IR_MOV) | (1ULL << IR_EXT) | (1ULL << IR_SETCC) | (1ULL << IR_ADDRSYM) | (1ULL << IR_LOAD) | (1ULL << IR_BIN))
static int ir_pure(IrIns *x) { return (IR_PUREMASK >> x->op & 1) && !((x->op == IR_LOAD || x->op == IR_FLOAD) && x->vol) && (x->op != IR_BIN || (x->k != B_DIV && x->k != B_UDIV && x->k != B_MOD && x->k != B_UMOD)); }
/* ---- induction variables: `k*2400`, `sext(k)` and `base + k*8` inside a loop become registers that are bumped once per iteration ---- */
static void ir_insert(int at, IrIns x) {
    IrIns *t = ir_new(IR_JMP);
    (void)t;
    memmove(&ir_a[at + 1], &ir_a[at], sizeof(IrIns) * (size_t)(ir_n - 1 - at));
    ir_a[at] = x;
}
static void ir_subst(int from, int to) {
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        if (x->a == from && x->op != IR_CONST && x->op != IR_LABEL) x->a = to;
        if (x->b == from && x->op != IR_CONST && x->op != IR_LABEL && x->op != IR_CALL) x->b = to;
        if (x->c == from) x->c = to;
        for (int k = 0; k < x->nargs; k++) if (x->args[k] == from) x->args[k] = to;
    }
}
static void ir_subst_rng(int from, int to, int lo, int hi) {
    if (lo < 0) lo = 0;
    if (hi >= ir_n) hi = ir_n - 1;
    for (int i = lo; i <= hi; i++) {
        IrIns *x = &ir_a[i];
        if (x->a == from && x->op != IR_CONST && x->op != IR_LABEL) x->a = to;
        if (x->b == from && x->op != IR_CONST && x->op != IR_LABEL && x->op != IR_CALL) x->b = to;
        if (x->c == from) x->c = to;
        for (int k = 0; k < x->nargs; k++) if (x->args[k] == from) x->args[k] = to;
    }
}
static int ir_lb, ir_lcnt;
static int ir_lab0;
static int *ir_lref, ir_lrefc;           /* how many jumps go to each label, as of the last ir_lpos_fill */
static void ir_lpos_fill(int *lp) {
    int lo = ir_lb, hi = ir_lb + ir_lcnt - 1;
    if (ir_lcnt > ir_lrefc) { ir_lrefc = ir_lcnt * 2 + 64; ir_lref = realloc(ir_lref, sizeof(int) * (size_t)ir_lrefc); if (!ir_lref) ir_bail(); }
    for (int i = 0; i < ir_lcnt; i++) { lp[i] = -1; ir_lref[i] = 0; }
    for (int i = 0; i < ir_n; i++) {
        const IrIns *x = &ir_a[i];
        int o = x->op;
        if (o == IR_LABEL) { if (x->lab >= lo && x->lab <= hi) lp[x->lab - lo] = i; }
        else if (o == IR_JMP || o == IR_CJMP) { if (x->lab >= lo && x->lab <= hi) ir_lref[x->lab - lo]++; }
        else if (o == IR_JTAB) for (int q = 0; q < x->ntab; q++) if (x->args[q] >= lo && x->args[q] <= hi) ir_lref[x->args[q] - lo]++;
    }
}
static int *ir_lpos_new(void) {         /* index of each label of this function in the IR, -1 when it is not there */
    int lo = ir_lab0, hi = labpos.n - 1;
    ir_lb = lo; ir_lcnt = hi - lo + 1;
    if (ir_lcnt < 0) ir_lcnt = 0;
    int *lp = malloc(sizeof(int) * (size_t)(ir_lcnt + 1));
    if (!lp) ir_bail();
    ir_lpos_fill(lp);
    return lp;
}
#define IR_LP(lp, l) ((l) >= ir_lb && (l) < ir_lb + ir_lcnt ? (lp)[(l) - ir_lb] : -1)
static int ir_has_loop(void) {          /* is there a jump back to a label before it? */
    int *lp = ir_lpos_new(), r = 0;
    for (int i = 0; i < ir_n && !r; i++) {
        IrIns *x = &ir_a[i];
        if ((x->op == IR_JMP || x->op == IR_CJMP) && x->lab >= 0) { int l = IR_LP(lp, x->lab); if (l >= 0 && l <= i) r = 1; }
    }
    free(lp);
    return r;
}
static int ir_reads(IrIns *i, int v) {      /* how many operands of the instruction are v (the operands ir_uses lists, and the call arguments) */
    switch (i->op) {
    case IR_MOV: case IR_EXT: case IR_UN: case IR_FUN: case IR_FMOV: case IR_I2F: case IR_F2I: case IR_F2F: case IR_FSPLAT: case IR_VSPLATI: case IR_VHSUM: case IR_FHI: case IR_XBIT: case IR_JTAB: return i->a == v;
    case IR_FLOAD:
    case IR_LOAD: return (i->a == v) + (i->c == v);
    case IR_FSTORE:
    case IR_STORE: return (i->a == v) + (i->b == v) + (i->c == v);
    case IR_FBIN: if (i->sg) return (i->a == v) + (i->b == v) + (i->c == v);
    case IR_BIN: case IR_SETCC: case IR_VIOP: case IR_FPACK: case IR_CJMP: case IR_COPY: return (i->a == v) + (i->b == v);
    case IR_RET: return (i->a == v) + (i->c == v);
    case IR_CALL: { int c = 0; for (int k = 0; k < i->nargs; k++) c += i->args[k] == v; return c; }
    }
    return 0;
}
static int ir_reads_in(int v, int lo, int hi) {         /* how many operands in [lo, hi] are v */
    int c = 0;
    for (int i = lo; i <= hi; i++) c += ir_reads(&ir_a[i], v);
    return c;
}
/* [L, jx] is a loop only if it is entered through its head (by the entry jump of a rotated loop, at L-1, or by falling in): a jump into it from outside
 * (a goto, a switch, a backward `goto err` that makes the code from the label look like a loop) means nothing may be placed before it or assumed once per iteration */
static int ir_side_entry(int L, int at, int jx, const int *lpos) {
    int all = 0;                                 /* the jumps to labels in [L, jx], without those that [at, jx] itself holds (jump tables count as well) */
    for (int m = at; m <= jx; m++) {
        const IrIns *x = &ir_a[m];
        int o = x->op;
        if (o == IR_LABEL) { if (m >= L && x->lab >= ir_lb && x->lab < ir_lb + ir_lcnt) all += ir_lref[x->lab - ir_lb]; }
        else if (o == IR_JMP || o == IR_CJMP) { int t = IR_LP(lpos, x->lab); if (t >= L && t <= jx) all--; }
        else if (o == IR_JTAB) for (int q = 0; q < x->ntab; q++) { int t = IR_LP(lpos, x->args[q]); if (t >= L && t <= jx) all--; }
    }
    return all != 0;                             /* (a jump to the head itself skips the code placed before it) */
}
static int ir_cval(int v, i64 *out);
static int ir_iv_try(void) {
    int nv = ir_nv, n = ir_n;
    int nvc = nv + 200, ntr = 0;                 /* room for the vregs of up to 64 rewrites in one pass */
    int *defs = calloc((size_t)nvc, sizeof(int)), *di = malloc(sizeof(int) * (size_t)nvc);
    if (!defs || !di) ir_bail();
    for (int v = 0; v < nvc; v++) di[v] = -1;
    int *ind = calloc((size_t)nvc, sizeof(int)), *uc = calloc((size_t)nvc, sizeof(int));   /* uc: instructions reading each vreg (counting an instruction once per operand) */
    if (!uc) ir_bail();
    for (int i = 0; i < n; i++) ir_count_uses(&ir_a[i], uc);
    if (!ind) ir_bail();
    int ind_lo = 0, ind_hi = -1;
    for (int i = 0; i < n; i++) if (ir_a[i].d >= 0) { defs[ir_a[i].d]++; di[ir_a[i].d] = i; }
    for (int v = 0; v < ir_np; v++) defs[v]++;   /* a parameter is defined on entry */
    int done = 0, any = 0;
    int *lpos = ir_lpos_new();
    for (int jx = 0; jx < n; jx++) if (ir_a[jx].op == IR_JMP || ir_a[jx].op == IR_CJMP) { any = 1; break; }
    for (int jx = 0; jx < n && ntr < 64 && any; jx++) {
        int brk = 0;
        IrIns *jmp = &ir_a[jx];
        if (jmp->op != IR_JMP && jmp->op != IR_CJMP) continue;
        int L = -1;
        if (IR_LP(lpos, jmp->lab) <= jx) L = IR_LP(lpos, jmp->lab);
        if (L < 0) continue;
        if (ind_hi >= 0) { for (int m = ind_lo; m <= ind_hi; m++) if (ir_a[m].d >= 0) ind[ir_a[m].d] = 0; ind_hi = -1; }
        ind_lo = L; ind_hi = jx;
        int lplab = jmp->lab;
        for (int m = L; m <= jx; m++) if (ir_a[m].d >= 0) ind[ir_a[m].d]++;
        int at = L;
        if (L > 0 && ir_a[L - 1].op == IR_JMP)
            for (int i = L + 1; i <= jx; i++) if (ir_a[i].op == IR_LABEL && ir_a[i].lab == ir_a[L - 1].lab) at = L - 1;
        if (ir_side_entry(L, at, jx, lpos)) continue;
        for (int a = L + 1; a <= jx && !brk; a++) {
            IrIns *r = &ir_a[a];
            if (r->op != IR_BIN || r->k != B_ADD || r->d != r->a || ir_fl[r->d] || r->sg == 2) continue;
            if (defs[r->b] != 1 || di[r->b] < 0 || ir_a[di[r->b]].op != IR_CONST || !ir_fits(ir_a[di[r->b]].imm)) continue;
            int rv = r->d, rw = r->w;
            if (ind[rv] != 1) continue;
            i64 rstep = ir_a[di[r->b]].imm;
            int ge = a;
            while (ge + 1 <= jx && ir_a[ge + 1].op == IR_BIN && ir_a[ge + 1].sg == 2) ge++;
            int ivv[16], nivs = 0;
            i64 ivs[16];
            if (rw == 64) { ivv[nivs] = rv; ivs[nivs++] = rstep; }
            for (int g = a + 1; g <= ge && nivs < 16; g++) {
                IrIns *q = &ir_a[g];
                if (defs[q->b] == 1 && di[q->b] >= 0 && ir_a[di[q->b]].op == IR_CONST) { ivv[nivs] = q->d; ivs[nivs++] = ir_a[di[q->b]].imm; }
            }
            for (int e = L + 1; e <= jx && !brk; e++) {
                if (e >= a && e <= ge) continue;
                IrIns *y = &ir_a[e];
                if (y->d < 0 || defs[y->d] != 1 || ir_fl[y->d]) continue;
                int kind = 0, src = -1, other = -1;
                i64 step = 0, K = 0;
                if (y->op == IR_EXT && y->w == 32 && y->sg && y->a == rv && rw == 32 && r->ntab == 1) { kind = 1; step = rstep; }    /* (long)i follows i only if i += step cannot wrap: a signed one */
                else if (y->op == IR_BIN && y->w == 64 && (y->k == B_MUL || y->k == B_SHL) && defs[y->b] == 1 && di[y->b] >= 0 && ir_a[di[y->b]].op == IR_CONST) {
                    for (int q = 0; q < nivs; q++) if (ivv[q] == y->a) { src = q; }
                    if (src >= 0) {
                        K = ir_a[di[y->b]].imm;
                        if (y->k == B_SHL) { if (K < 0 || K > 20) continue; K = 1LL << K; }
                        if (!ir_fits(K) || !ir_fits(ivs[src] * K)) continue;
                        kind = 2; step = ivs[src] * K;
                    }
                } else if (y->op == IR_BIN && y->k == B_ADD && y->w == 64) {
                    for (int q = 0; q < nivs; q++) {
                        if (ivv[q] == y->a) { src = q; other = y->b; }
                        else if (ivv[q] == y->b) { src = q; other = y->a; }
                    }
                    if (src >= 0) {
                        int inv = 1;
                        if (ind[other]) inv = 0;
                        for (int q = 0; q < nivs; q++) if (ivv[q] == other) inv = 0;
                        if (!inv) continue;
                        if (uc[y->d]) {             /* an index used only by memory operands is left for ir_split_idx */
                            int nm = 0;
                            for (int m = L + 1; m <= jx; m++) { IrIns *z = &ir_a[m]; if ((z->op == IR_LOAD || z->op == IR_STORE || z->op == IR_FLOAD || z->op == IR_FSTORE || (z->op == IR_FBIN && z->sg)) && z->c == y->d) nm++; }
                            if (nm == uc[y->d]) continue;
                            if (uc[y->d] == 1) {            /* or by one shift feeding one address add whose result only memory operations read */
                                int sh = -1;
                                for (int m = L + 1; m <= jx && sh < 0; m++) if (ir_reads(&ir_a[m], y->d)) sh = m;
                                IrIns *z = sh >= 0 ? &ir_a[sh] : NULL;
                                i64 sk;
                                if (z && z->op == IR_BIN && z->k == B_SHL && z->w == 64 && z->a == y->d && ir_cval(z->b, &sk) && sk >= 0 && sk <= 3 && defs[z->d] == 1 && uc[z->d] == 1) {
                                    int ad = -1;
                                    for (int m = L + 1; m <= jx && ad < 0; m++) if (ir_reads(&ir_a[m], z->d)) ad = m;
                                    IrIns *w = ad >= 0 ? &ir_a[ad] : NULL;
                                    if (w && w->op == IR_BIN && w->k == B_ADD && w->w == 64 && defs[w->d] == 1 && w->d != w->a && w->d != w->b && uc[w->d]) {
                                        int nm2 = 0;
                                        for (int m = L + 1; m <= jx; m++) { IrIns *q = &ir_a[m]; if ((q->op == IR_LOAD || q->op == IR_STORE || q->op == IR_FLOAD || q->op == IR_FSTORE) && q->a == w->d && q->c < 0) nm2++; else if (q->op == IR_FBIN && q->sg && q->b == w->d && q->c < 0) nm2++; }
                                        if (nm2 == uc[w->d]) continue;
                                    }
                                }
                            }
                        }
                        kind = 3; step = ivs[src];
                    }
                }
                if (!kind || !ir_fits(step)) continue;
                int ok = 1, rf = 0, rl = -1;
                if (uc[y->d]) {             /* every use must lie inside the window the new induction variable can serve */
                    if (e < a) { rf = e + 1; rl = a - 1; } else { rf = ge + 1; rl = jx; }
                    ok = ir_reads_in(y->d, rf, rl) == uc[y->d];
                }
                if (!ok) continue;
                {                                   /* the same derived value may already have an induction variable */
                    int same = -1;
                    for (int q = 0; q < nivs && same < 0; q++) {
                        if (ivv[q] == rv) continue;
                        for (int m = 0; m < L; m++) {
                            IrIns *in = &ir_a[m];
                            if (in->d != ivv[q] || in->op != y->op || in->k != y->k || in->w != y->w || in->sg != y->sg || in->a != y->a) continue;
                            if (in->b == y->b) { same = ivv[q]; break; }
                            if (in->b >= 0 && y->b >= 0 && defs[y->b] == 1 && di[y->b] >= 0 && ir_a[di[y->b]].op == IR_CONST) {
                                i64 yv = ir_a[di[y->b]].imm;
                                for (int z = 0; z < L; z++) if (ir_a[z].d == in->b && ir_a[z].op == IR_CONST && ir_a[z].imm == yv) { same = ivv[q]; break; }
                                if (same >= 0) break;
                            }
                        }
                    }
                    if (same >= 0) {
                        int old2 = y->d;
                        y->op = IR_JMP; y->lab = -1; y->d = -1;
                        if (rl >= 0) ir_subst_rng(old2, same, rf, rl);
                        defs[old2] = 0; di[old2] = -1;
                        done = 1; ntr++; brk = 1; jx--;
                        break;
                    }
                }
                int at0 = at, ge0 = ge, n0 = ir_n, nv0 = ir_nv, jx0 = jx;
                if (ind_hi >= 0) { for (int m = ind_lo; m <= ind_hi; m++) if (ir_a[m].d >= 0) ind[ir_a[m].d] = 0; ind_hi = -1; }
                int N = ir_vr();
                IrIns init = *y;
                init.d = N;
                IrIns blk[3]; int nb = 0;
                if (kind == 2) { int cvr = ir_vr(); IrIns *c = &blk[nb++]; memset(c, 0, sizeof *c); c->op = IR_CONST; c->d = cvr; c->a = c->b = c->c = -1; c->imm = ir_a[di[y->b]].imm; init.b = cvr; }
                IrIns *sc = &blk[nb++]; memset(sc, 0, sizeof *sc);
                int svr = ir_vr();
                sc->op = IR_CONST; sc->d = svr; sc->a = sc->b = sc->c = -1; sc->imm = step;
                blk[nb++] = init;
                IrIns inc; memset(&inc, 0, sizeof inc);
                inc.op = IR_BIN; inc.k = B_ADD; inc.w = 64; inc.sg = 2; inc.d = N; inc.a = N; inc.b = svr; inc.c = -1; inc.lab = lplab;
                int old = y->d;
                y->op = IR_JMP; y->lab = -1; y->d = -1;
                for (int q = 0; q <= nb; q++) ir_new(IR_JMP);       /* grow by the block and the increment, then move twice */
                memmove(&ir_a[ge0 + 2 + nb], &ir_a[ge0 + 1], sizeof(IrIns) * (size_t)(n0 - (ge0 + 1)));
                memmove(&ir_a[at0 + nb], &ir_a[at0], sizeof(IrIns) * (size_t)(ge0 + 1 - at0));
                ir_a[ge0 + 1 + nb] = inc;
                for (int q = 0; q < nb; q++) ir_a[at0 + q] = blk[q];
                int c1 = ir_n - n0 - 1;
#define IR_MAPP(p) ((p) + ((p) >= at0 ? c1 : 0) + ((p) >= ge0 + 1 ? 1 : 0))
                if (rl >= 0) ir_subst_rng(old, N, IR_MAPP(rf), IR_MAPP(rl));
                n = ir_n;
                for (int v = 0; v < nv0; v++) if (di[v] >= at0) di[v] = IR_MAPP(di[v]);
                for (int q = 0; q < ir_lcnt; q++) if (lpos[q] >= at0) lpos[q] = IR_MAPP(lpos[q]);
                defs[old] = 0; di[old] = -1;
                defs[N] = 2; di[N] = ge0 + 1 + nb;
                for (int q = 0; q < nb; q++) if (blk[q].d >= 0 && blk[q].d != N) { defs[blk[q].d] = 1; di[blk[q].d] = at0 + q; }
#undef IR_MAPP
                jx = (jx0 + (n - n0)) - 1;
                done = 1; ntr++; brk = 1;
            }
        }
    }
    free(defs); free(di); free(lpos); free(ind); free(uc);
    return done;
}
/* `sext(x + j)` where j is a 32-bit counter and x is loop-invariant becomes `sext(x) + sext(j)`: the signed add cannot overflow, and the 64-bit sum then has a counter the induction machinery can follow */
/* (x << c) | (x >> (w - c)), also with ^ or +, is a rotate; the mask in ((x) & 0xffffffff) >> n is looked through */
static int ir_rotate(void) {
    int nv = ir_nv, n0 = ir_n, done = 0;
    {
        int any = 0;
        for (int q = 0; q < n0 && !any; q++) { IrIns *y = &ir_a[q]; if (y->op == IR_BIN && (y->k == B_SHL) && (y->w == 32 || y->w == 64)) any = 1; }
        if (!any) return 0;
    }
    int *defs = calloc((size_t)(nv ? nv : 1), sizeof(int)), *uc = calloc((size_t)(nv ? nv : 1), sizeof(int)), *di = malloc(sizeof(int) * (size_t)(nv ? nv : 1));
    if (!defs || !uc || !di) ir_bail();
    for (int v = 0; v < nv; v++) di[v] = -1;
    for (int i = 0; i < n0; i++) { ir_count_uses(&ir_a[i], uc); if (ir_a[i].d >= 0) { defs[ir_a[i].d]++; di[ir_a[i].d] = i; } }
    for (int v = 0; v < ir_np; v++) defs[v]++;
    for (int q = 0; q < n0; q++) {
        IrIns *y = &ir_a[q];
        if (y->op != IR_BIN || (y->k != B_OR && y->k != B_XOR && y->k != B_ADD) || (y->w != 32 && y->w != 64) || y->a < 0 || y->b < 0 || ir_fl[y->a] || ir_fl[y->b]) continue;
        int a = y->a, b = y->b;
        if (defs[a] != 1 || defs[b] != 1 || uc[a] != 1 || uc[b] != 1 || di[a] < 0 || di[b] < 0 || di[a] >= q || di[b] >= q) continue;
        IrIns *ta = &ir_a[di[a]], *tb = &ir_a[di[b]];
        if (ta->op != IR_BIN || tb->op != IR_BIN || ta->w != y->w || tb->w != y->w) continue;
        if (ta->k == B_SHR && tb->k == B_SHL) { IrIns *t = ta; ta = tb; tb = t; }       /* ta: the left shift */
        if (ta->k != B_SHL || tb->k != B_SHR) continue;
        i64 c1, c2;
        if (!ir_cval(ta->b, &c1) || !ir_cval(tb->b, &c2) || c1 <= 0 || c2 <= 0 || c1 + c2 != y->w) continue;
        int x = ta->a, x2 = tb->a;
        if (x2 != x && y->w == 32 && x2 >= 0 && defs[x2] == 1 && uc[x2] == 1 && di[x2] >= 0) {      /* ((x) & 0xffffffff) >> n */
            IrIns *m = &ir_a[di[x2]];
            i64 mk;
            if (m->op == IR_BIN && m->k == B_AND && m->w == 32 && m->a == x && ir_cval(m->b, &mk) && (u32)mk == 0xffffffffu) x2 = x;
        }
        if (x < 0 || x2 != x || ir_fl[x]) continue;
        int lo = di[a] < di[b] ? di[a] : di[b], ok = 1;
        for (int p = lo + 1; p < q && ok; p++) { IrIns *z = &ir_a[p]; if (z->d == x || z->op == IR_LABEL || z->op == IR_JMP || z->op == IR_CJMP || z->op == IR_JTAB) ok = 0; }
        if (!ok) continue;
        y->k = B_ROL; y->a = x; y->b = ta->b;
        done++;
    }
    free(defs); free(uc); free(di);
    return done;
}
static int ir_split32(void) {
    int nv = ir_nv, n0 = ir_n, done = 0;
    {                                           /* the builder emits the add right before its sign extension: nothing to do without such a pair */
        int any = 0;
        for (int q = 1; q < n0 && !any; q++) {
            IrIns *e = &ir_a[q];
            if (e->op != IR_EXT || e->w != 32 || !e->sg) continue;
            for (int p = q - 1; p >= 0 && p >= q - 4; p--) if (ir_a[p].d == e->a) { any = ir_a[p].op == IR_BIN && ir_a[p].k == B_ADD && ir_a[p].w == 32; break; }
        }
        if (!any) return 0;
    }
    int *defs = calloc((size_t)(nv ? nv : 1), sizeof(int)), *uc = calloc((size_t)(nv ? nv : 1), sizeof(int)), *di = malloc(sizeof(int) * (size_t)(nv ? nv : 1));
    if (!defs || !uc || !di) ir_bail();
    for (int v = 0; v < nv; v++) di[v] = -1;
    for (int i = 0; i < n0; i++) { ir_count_uses(&ir_a[i], uc); if (ir_a[i].d >= 0) { defs[ir_a[i].d]++; di[ir_a[i].d] = i; } }
    for (int v = 0; v < ir_np; v++) defs[v]++;   /* a parameter is defined on entry */
    int *lpos = ir_lpos_new();
    for (int q = n0 - 1; q >= 0; q--) {
        IrIns *y = &ir_a[q];
        if (y->op != IR_EXT || y->w != 32 || !y->sg || y->d < 0 || ir_fl[y->d] || y->a < 0 || defs[y->a] != 1 || uc[y->a] != 1) continue;
        int p = di[y->a];
        IrIns *t = &ir_a[p];
        if (p < 0 || p >= q || t->op != IR_BIN || t->k != B_ADD || t->w != 32 || t->sg == 2 || t->a < 0 || t->b < 0 || ir_fl[t->a] || ir_fl[t->b]) continue;
        int jv = -1, xv = -1;
        for (int s = 0; s < 2 && jv < 0; s++) {
            int c = s ? t->b : t->a, o = s ? t->a : t->b;
            if (defs[c] != 2) continue;
            jv = c; xv = o;
        }
        if (jv < 0) continue;
        int L = -1, J = -1;                     /* the innermost loop around p */
        for (int jx = p; jx < n0; jx++) {
            IrIns *b = &ir_a[jx];
            if ((b->op != IR_JMP && b->op != IR_CJMP) || b->lab < 0) continue;
            int l = IR_LP(lpos, b->lab);
            if (l >= 0 && l < p && (L < 0 || l > L)) { L = l; J = jx; }
        }
        if (L < 0 || J < q) continue;
        if (ir_side_entry(L, L > 0 && ir_a[L - 1].op == IR_JMP ? L - 1 : L, J, lpos)) continue;
        int inc = 0, bad = 0;
        for (int m = L; m <= J && !bad; m++) {
            IrIns *z = &ir_a[m];
            if (z->d == xv) bad = 1;
            if (z->d == jv) {
                if (z->op == IR_BIN && z->k == B_ADD && z->w == 32 && z->a == jv && z->b >= 0 && defs[z->b] == 1 && di[z->b] >= 0 && ir_a[di[z->b]].op == IR_CONST && !inc && (m < p || m > q)) inc = 1;
                else bad = 1;
            }
        }
        if (bad || !inc) continue;
        int e1 = ir_vr(), e2 = ir_vr();
        IrIns a1 = *y; a1.d = e1; a1.a = xv;
        IrIns a2 = *y; a2.d = e2; a2.a = jv;
        IrIns *yy = &ir_a[q];
        int yd = yy->d;
        memset(yy, 0, sizeof *yy);
        yy->op = IR_BIN; yy->k = B_ADD; yy->w = 64; yy->d = yd; yy->a = e1; yy->b = e2; yy->c = -1;
        ir_a[p] = a1;
        ir_insert(p + 1, a2);                   /* shifts everything after p, so only earlier q (already handled) stay valid */
        nv = ir_nv; done = 1;
        break;
    }
    free(defs); free(uc); free(di); free(lpos);
    return done;
}
/* `[base + (j + inv)*s]` in a loop whose counter is j and whose inv is invariant becomes `[(base + inv*s) + j*s]`: every access of the loop then indexes the same counter, which is what the vectoriser needs */
static int ir_cval(int v, i64 *out);
/* what does the memory operation at q address as `base + (jv + inv) * 2^cc`? shape 1: index operand is the sum; shape 2: the address is base + (sum << cc) */
#define IXC(v, o) ((v) >= 0 && defs[v] == 1 && di[v] >= 0 && ir_a[di[v]].op == IR_CONST && (*(o) = ir_a[di[v]].imm, 1))
static int ir_ixsh(int q, int L, int jx, int *defs, int *di, int *r, int **bp) {
    IrIns *x = &ir_a[q];
    if (x->op == IR_LOAD || x->op == IR_STORE || x->op == IR_FLOAD || x->op == IR_FSTORE) *bp = &x->a;
    else if (x->op == IR_FBIN && x->sg) *bp = &x->b;
    else return 0;
    int base = **bp, y, cc, ys = -1;
    if (base < 0) return 0;
    if (x->c >= 0) { y = x->c; cc = x->cc; }
    else {
        if (defs[base] != 1 || di[base] < L || di[base] >= q) return 0;
        IrIns *pa = &ir_a[di[base]];
        if (pa->op != IR_BIN || pa->k != B_ADD || pa->w != 64 || pa->sg == 2 || pa->d == pa->a || pa->d == pa->b) return 0;
        int sv = -1, bv = -1;
        for (int t = 0; t < 2 && sv < 0; t++) {
            int c = t ? pa->b : pa->a, o = t ? pa->a : pa->b;
            if (c < 0 || defs[c] != 1 || di[c] < L || di[c] >= di[base]) continue;
            IrIns *sh = &ir_a[di[c]];
            i64 k;
            if (sh->op == IR_BIN && sh->k == B_SHL && sh->w == 64 && IXC(sh->b, &k) && k >= 0 && k <= 3) { sv = c; bv = o; cc = (int)k; y = sh->a; }
        }
        if (sv < 0 || y < 0 || ir_fl[bv]) return 0;
        base = bv; ys = di[sv];
    }
    if (y < 0 || defs[y] != 1 || ir_fl[y] || di[y] <= L || di[y] >= q) return 0;
    IrIns *t = &ir_a[di[y]];
    if (t->op != IR_BIN || t->k != B_ADD || t->w != 64 || t->sg == 2 || t->d == t->a || t->d == t->b || ys >= 0 && di[y] >= ys) return 0;
    int p = di[y];
    for (int s2 = 0; s2 < 2; s2++) {
        int c = s2 ? t->b : t->a, o = s2 ? t->a : t->b;
        if (c < 0 || o < 0 || defs[c] < 2 || ir_fl[c] || ir_fl[o]) continue;
        int ip = -1, cnt = 0;
        for (int w = L; w <= jx; w++) if (ir_a[w].d == c) { ip = w; cnt++; }
        if (cnt != 1) continue;
        IrIns *in = &ir_a[ip];
        i64 st;
        if (in->op != IR_BIN || in->k != B_ADD || in->w != 64 || in->a != c || !IXC(in->b, &st)) continue;
        if (ip > p && ip < q) continue;
        int bad = 0;
        for (int w = L; w <= jx && !bad; w++) if (ir_a[w].d == o || ir_a[w].d == base) bad = 1;
        if (bad) continue;
        r[0] = base; r[1] = c; r[2] = o; r[3] = cc;
        return 1;
    }
    return 0;
}
#undef IXC
static int ir_split_idx(void) {
    int nv = ir_nv, n0 = ir_n, done = 0;
    {                                           /* an index sum `j + inv` feeds a memory operation (or the shift of an address) a few instructions later; without one there is nothing to split */
        int any = 0;
        for (int p = 0; p < n0 && !any; p++) {
            IrIns *t = &ir_a[p];
            if (t->op != IR_BIN || t->k != B_ADD || t->w != 64 || t->sg == 2 || t->d < 0 || t->d == t->a || t->d == t->b) continue;
            for (int q = p + 1; q < n0 && q <= p + 8 && !any; q++) {
                IrIns *u = &ir_a[q];
                if (u->c == t->d && (u->op == IR_LOAD || u->op == IR_STORE || u->op == IR_FLOAD || u->op == IR_FSTORE || (u->op == IR_FBIN && u->sg))) any = 1;
                else if (u->op == IR_BIN && u->k == B_SHL && u->w == 64 && u->a == t->d) any = 1;
            }
        }
        if (!any) return 0;
    }
    int *defs = calloc((size_t)(nv ? nv : 1), sizeof(int)), *di = malloc(sizeof(int) * (size_t)(nv ? nv : 1));
    if (!defs || !di) ir_bail();
    for (int v = 0; v < nv; v++) di[v] = -1;
    for (int i = 0; i < n0; i++) if (ir_a[i].d >= 0) { defs[ir_a[i].d]++; di[ir_a[i].d] = i; }
    for (int v = 0; v < ir_np; v++) defs[v]++;   /* a parameter is defined on entry */
    int *lpos = ir_lpos_new();
    for (int jx = 0; jx < n0 && !done; jx++) {
        IrIns *bj = &ir_a[jx];
        if ((bj->op != IR_JMP && bj->op != IR_CJMP) || bj->lab < 0) continue;
        int L = IR_LP(lpos, bj->lab);
        if (L < 0 || L > jx) continue;
        if (ir_side_entry(L, L > 0 && ir_a[L - 1].op == IR_JMP ? L - 1 : L, jx, lpos)) continue;
        for (int m = L + 1; m < jx && !done; m++) {
            int r[4], *bp;
            if (!ir_ixsh(m, L, jx, defs, di, r, &bp)) continue;
            int at = L;
            if (L > 0 && ir_a[L - 1].op == IR_JMP)
                for (int i = L + 1; i <= jx; i++) if (ir_a[i].op == IR_LABEL && ir_a[i].lab == ir_a[L - 1].lab) at = L - 1;
            int cc = r[3], nb2 = ir_vr(), sh = ir_vr(), cv = ir_vr();
            IrIns c1; memset(&c1, 0, sizeof c1); c1.op = IR_CONST; c1.d = cv; c1.a = c1.b = c1.c = -1; c1.imm = cc;
            IrIns s1; memset(&s1, 0, sizeof s1); s1.op = IR_BIN; s1.k = B_SHL; s1.w = 64; s1.d = sh; s1.a = r[2]; s1.b = cv; s1.c = -1;
            IrIns a1; memset(&a1, 0, sizeof a1); a1.op = IR_BIN; a1.k = B_ADD; a1.w = 64; a1.d = nb2; a1.a = r[0]; a1.b = sh; a1.c = -1;
            for (int q = m; q < jx; q++) {          /* every access with the same base, counter and offset */
                int r2[4], *zb;
                if (!ir_ixsh(q, L, jx, defs, di, r2, &zb) || r2[0] != r[0] || r2[1] != r[1] || r2[2] != r[2] || r2[3] != cc) continue;
                *zb = nb2; ir_a[q].c = r[1]; ir_a[q].cc = (u8)cc;
            }
            ir_insert(at, c1); ir_insert(at + 1, s1); ir_insert(at + 2, a1);
            done = 1;
        }
    }
    free(defs); free(di); free(lpos);
    return done;
}
/* loop test on a 32-bit counter whose sign-extended copy is already an induction variable: compare the copy instead, so the counter dies */
static void ir_lftr(void) {
    for (int rounds = 0; rounds < 8; rounds++) {
    int nv = ir_nv, n = ir_n, did = 0;
    int *defs = calloc((size_t)(nv ? nv : 1), sizeof(int)), *di = malloc(sizeof(int) * (size_t)(nv ? nv : 1));
    if (!defs || !di) ir_bail();
    for (int v = 0; v < nv; v++) di[v] = -1;
    for (int i = 0; i < n; i++) if (ir_a[i].d >= 0) { defs[ir_a[i].d]++; di[ir_a[i].d] = i; }
    for (int v = 0; v < ir_np; v++) defs[v]++;   /* a parameter is defined on entry */
    int *lpos = ir_lpos_new();
    for (int jx = 0; jx < n && !did; jx++) {
        IrIns *c = &ir_a[jx];
        if (c->op != IR_CJMP || c->w != 32 || !(c->cc == CC_L || c->cc == CC_LE || c->cc == CC_G || c->cc == CC_GE || c->cc == CC_NE)) continue;
        int L = IR_LP(lpos, c->lab);
        if (L < 0 || L > jx) continue;
        if (ir_side_entry(L, L > 0 && ir_a[L - 1].op == IR_JMP ? L - 1 : L, jx, lpos)) continue;
        int rv = c->a, bd = c->b;
        if (ir_fl[rv] || ir_fl[bd]) continue;
        int ai = -1, nd = 0;
        for (int m = L; m <= jx; m++) { if (ir_a[m].d == rv) { nd++; ai = m; } }
        if (nd != 1 || ir_a[ai].op != IR_BIN || ir_a[ai].k != B_ADD || ir_a[ai].w != 32 || ir_a[ai].a != rv || ai > jx) continue;
        int rb = ir_a[ai].b;
        if (defs[rb] != 1 || di[rb] < 0 || ir_a[di[rb]].op != IR_CONST) continue;
        i64 rstep = ir_a[di[rb]].imm;
        int N = -1, ni = -1;
        for (int m = 0; m < L && N < 0; m++) if (ir_a[m].op == IR_EXT && ir_a[m].w == 32 && ir_a[m].sg && ir_a[m].a == rv && ir_a[m].d >= 0 && defs[ir_a[m].d] == 2) N = ir_a[m].d;
        if (N < 0) continue;
        for (int m = L; m <= jx; m++) if (ir_a[m].d == N && ir_a[m].op == IR_BIN && ir_a[m].sg == 2 && ir_a[m].a == N) ni = m;
        if (ni < 0 || ni >= jx) continue;
        { int sb = ir_a[ni].b; if (defs[sb] != 1 || di[sb] < 0 || ir_a[di[sb]].op != IR_CONST || ir_a[di[sb]].imm != rstep) continue; }
        /* the bound must not change in the loop */
        int inv = 1;
        for (int m = L; m <= jx; m++) if (ir_a[m].d == bd) inv = 0;
        if (!inv) continue;
        /* the old counter is used by nothing but its own step (and the extension that started the copy) */
        int other = 0;
        for (int m = 0; m < n && !other; m++) {
            if (m == ai || m == jx) continue;
            IrIns *x = &ir_a[m];
            int u[3], nu;
            ir_uses(x, u, &nu);
            for (int k = 0; k < nu; k++) if (u[k] == rv && !(x->op == IR_EXT && x->d == N)) other = 1;
            for (int k = 0; k < x->nargs; k++) if (x->args[k] == rv) other = 1;
        }
        if (other) continue;
        int at = L;
        if (L > 0 && ir_a[L - 1].op == IR_JMP) for (int i = L + 1; i <= jx; i++) if (ir_a[i].op == IR_LABEL && ir_a[i].lab == ir_a[L - 1].lab) at = L - 1;
        int nb;
        IrIns t; memset(&t, 0, sizeof t); t.a = t.b = t.c = -1; t.lab = 0;
        if (defs[bd] == 1 && di[bd] >= 0 && ir_a[di[bd]].op == IR_CONST) {
            nb = ir_vr(); t.op = IR_CONST; t.d = nb; t.imm = ir_a[di[bd]].imm;
            if (!(t.imm >= -2147483648LL && t.imm <= 2147483647LL)) { continue; }
        } else {
            if (defs[bd] > 1 || (di[bd] >= L && di[bd] <= jx)) continue;
            nb = ir_vr(); t.op = IR_EXT; t.d = nb; t.a = bd; t.w = 32; t.sg = 1;
        }
        ir_insert(at, t);
        jx++;
        c = &ir_a[jx];
        c->a = N; c->b = nb; c->w = 64;
        { int aix = ai + (at <= ai ? 1 : 0); ir_a[aix].op = IR_JMP; ir_a[aix].lab = -1; ir_a[aix].d = -1; }
        did = 1;
    }
    free(defs); free(di); free(lpos);
    if (!did) break;
    }
}
static void ir_ivsr(void) { for (int t = 0; t < 40 && ir_iv_try(); t++) {} }

static void ir_licm(void) {
    int nv = ir_nv;
    int *defs = calloc((size_t)(nv ? nv : 1), sizeof(int)), *ind = calloc((size_t)(nv ? nv : 1), sizeof(int));
    if (!defs || !ind) ir_bail();
    /* loop-invariant code motion for side-effect-free instructions */
    for (int i = 0; i < ir_n; i++) { if (ir_a[i].d >= 0) defs[ir_a[i].d]++; if (ir_a[i].op == IR_CALL && ir_a[i].c >= 0) defs[ir_a[i].c] += 2; }
    for (int v = 0; v < ir_np; v++) defs[v]++;   /* a parameter is defined on entry */
    int *lpos = ir_lpos_new();
    IrIns *hz = NULL; int *hk = NULL;
    for (int jx = 0; jx < ir_n; jx++) {
        IrIns *jmp = &ir_a[jx];
        if (jmp->op != IR_JMP && jmp->op != IR_CJMP) continue;
        int L = -1;
        if (IR_LP(lpos, jmp->lab) <= jx) L = IR_LP(lpos, jmp->lab);
        if (L < 0) continue;
        int at = L;                                     /* where hoisted code goes: before the entry jump of a rotated loop */
        if (L > 0 && ir_a[L - 1].op == IR_JMP) {
            for (int i = L + 1; i <= jx; i++) if (ir_a[i].op == IR_LABEL && ir_a[i].lab == ir_a[L - 1].lab) at = L - 1;
        }
        if (ir_side_entry(L, at, jx, lpos)) continue;
        for (int m = L; m <= jx; m++) if (ir_a[m].d >= 0) ind[ir_a[m].d]++;
        int nh = 0;
        for (int again = 1; again;) {
            again = 0;
            for (int k = L + 1; k <= jx; k++) {
                IrIns *x = &ir_a[k];
                if (x->d < 0 || x->d < ir_np || defs[x->d] != 1) continue;
                if (!(x->op == IR_CONST || x->op == IR_ADDRSLOT || x->op == IR_FCONST || x->op == IR_I2F || x->op == IR_EXT || x->op == IR_UN || x->op == IR_ADDRSYM || (x->op == IR_BIN && x->k != B_DIV && x->k != B_UDIV && x->k != B_MOD && x->k != B_UMOD))) continue;
                int u[3], nu, ok = 1;
                ir_uses(x, u, &nu);
                for (int q = 0; q < nu && ok; q++) if (ind[u[q]]) ok = 0;
                if (!ok) continue;
                { static int cap = -1, big = -1, cap2 = -1; if (cap < 0) { const char *e = getenv("LPCC_NH"); cap = e ? atoi(e) : 24; e = getenv("LPCC_BIG"); big = e ? atoi(e) : 150; e = getenv("LPCC_NH2"); cap2 = e ? atoi(e) : 0; } if (nh >= (jx - L > big ? cap2 : cap)) continue; }
                                /* a big loop that is entered often (an interpreter's dispatch) loses to the setup: hoisted values end up in stack slots */
                if (nh == 0) { hz = realloc(hz, sizeof(IrIns) * (size_t)(jx - at + 2)); hk = realloc(hk, sizeof(int) * (size_t)(jx - at + 2)); if (!hz || !hk) ir_bail(); }
                hz[nh] = *x; hk[nh++] = k;
                ind[x->d] = 0;
                x->d = -1; x->op = IR_JMP; x->lab = -2;         /* marker: moved out */
                again = 1;
            }
        }
        if (nh) {
            int len = jx - at + 1, w = 0;
            IrIns *tmp = malloc(sizeof(IrIns) * (size_t)len);
            if (!tmp) ir_bail();
            for (int q = 0; q < nh; q++) tmp[w++] = hz[q];
            for (int m = at; m <= jx; m++) if (!(ir_a[m].op == IR_JMP && ir_a[m].lab == -2)) tmp[w++] = ir_a[m];
            memcpy(&ir_a[at], tmp, sizeof(IrIns) * (size_t)w);
            free(tmp);
            for (int m = at; m <= jx; m++) if (ir_a[m].op == IR_LABEL && ir_a[m].lab >= ir_lb && ir_a[m].lab < ir_lb + ir_lcnt) lpos[ir_a[m].lab - ir_lb] = m;
        }
        for (int m = L; m <= jx; m++) if (ir_a[m].d >= 0) ind[ir_a[m].d] = 0;
    }
    free(defs); free(ind); free(lpos); free(hz); free(hk);
}
/* loads of the same address within a block, with no store or call between, are done once */
typedef struct { int a, c, cc, lab, k, w, dv, op; i64 imm; Id *sym; } IrAv;
static void ir_cse_loads(int *uses) {
    IrAv av[16];
    int nav = 0, nxt = 0;
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        switch (x->op) {
        case IR_LABEL: case IR_CALL: case IR_COPY: case IR_JTAB: nav = 0; continue;
        case IR_STORE: case IR_FSTORE: {
            int w = x->op == IR_STORE ? x->w : (x->w ? x->w : 8);
            int q = 0;
            for (int m = 0; m < nav; m++) {
                IrAv *e = &av[m];
                int keep = 0;
                int ew = e->op == IR_LOAD ? (e->k == LD_Q ? 8 : (e->k == LD_D || e->k == LD_SD) ? 4 : (e->k == LD_WZ || e->k == LD_WS) ? 2 : 1) : (e->w == 32 ? 4 : 8);
                if (x->c < 0 && e->c < 0) {
                    if (x->sym && e->sym == x->sym && !x->lab && !e->lab && !x->a && 0) keep = 0;
                    if (x->lab && e->lab && x->lab != e->lab) keep = 1;                          /* different frame slots */
                    else if (x->lab && e->lab && x->lab == e->lab && (x->imm + w <= e->imm || e->imm + ew <= x->imm)) keep = 1;
                    else if (x->a >= 0 && e->a == x->a && !x->sym && !e->sym && !x->lab && !e->lab && (x->imm + w <= e->imm || e->imm + ew <= x->imm)) keep = 1;
                    else if (x->sym && e->sym && x->sym != e->sym) keep = 1;
                    else if (x->sym && e->sym == x->sym && (x->imm + w <= e->imm || e->imm + ew <= x->imm)) keep = 1;
                }
                if (keep) av[q++] = av[m];
            }
            nav = q;
            continue;
        }
        default: break;
        }
        if (x->d >= 0) {                                    /* a redefinition kills what depends on it */
            int q = 0;
            for (int m = 0; m < nav; m++) if (av[m].a != x->d && av[m].c != x->d && av[m].dv != x->d) av[q++] = av[m];
            nav = q;
        }
        if ((x->op == IR_LOAD || x->op == IR_FLOAD) && x->d >= 0 && !x->vol) {
            int found = -1;
            for (int m = 0; m < nav; m++) {
                IrAv *e = &av[m];
                if (e->op == x->op && e->a == x->a && e->c == x->c && e->cc == x->cc && e->lab == x->lab && e->sym == x->sym && e->imm == x->imm &&
                    e->k == x->k && e->w == x->w) { found = m; break; }
            }
            if (found >= 0) {
                int dv = av[found].dv;
                uses[dv]++;
                x->op = x->op == IR_LOAD ? IR_MOV : IR_FMOV;
                x->a = dv; x->c = -1; x->lab = 0; x->sym = 0; x->imm = 0; x->k = 0; x->w = 0; x->cc = 0;
                continue;
            }
            if (x->d != x->a && x->d != x->c) {
                IrAv e = { x->a, x->c, x->cc, x->lab, x->k, x->w, x->d, x->op, x->imm, x->sym };
                if (nav < 16) av[nav++] = e; else { av[nxt] = e; nxt = (nxt + 1) & 15; }
            }
        }
    }
}
static void ir_dump(const char *tag) {
    fprintf(stderr, "== %s %s (n=%d)\n", tag, ir_name, ir_n);
    for (int i = 0; i < ir_n; i++) { IrIns *x = &ir_a[i];
        fprintf(stderr, "%3d: op=%d k=%d w=%d sg=%d cc=%d d=%d a=%d b=%d c=%d lab=%d imm=%ld%s\n", i, x->op, x->k, x->w, x->sg, x->cc, x->d, x->a, x->b, x->c, x->lab, (long)x->imm, x->sym ? " sym" : ""); }
}
/* tail duplication: a jump to a tiny block that ends in a jump or a return is replaced by a copy of the block
   (a loop's "pOp++; goto top" block that every case jumps to costs one jump per iteration) */
static void ir_taildup(void) {
    static int off = -1; if (off < 0) off = getenv("LPCC_NOTD") != NULL;
    if (off || ir_n < 16) return;
    int *lpos = ir_lpos_new();
    int add = 0;
    #define TD_MAX 3
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        if (x->op != IR_JMP || x->lab < 0) continue;
        int p = IR_LP(lpos, x->lab);
        if (p < 0 || p == i) continue;
        int k = p, ni = 0, ok = 0;
        while (k < ir_n && ir_a[k].op == IR_LABEL) k++;
        for (; k < ir_n && ni <= TD_MAX; k++) {
            IrIns *y = &ir_a[k];
            if (y->op == IR_JMP) { ok = y->lab >= 0 && y->lab != x->lab && ir_a[i].lab != y->lab; ni++; break; }
            if (y->op == IR_RET) { ok = 1; ni++; break; }
            if (y->op == IR_LABEL || y->op == IR_CJMP || y->op == IR_JTAB || y->op == IR_CALL || y->op == IR_COPY || y->args) break;
            ni++;
        }
        if (ok && ni <= TD_MAX + 1) { x->imm = ni; add += ni - 1; }
        else x->imm = 0;
    }
    if (add) {
        IrIns *na = malloc(sizeof(IrIns) * (size_t)(ir_n + add + 1));
        if (!na) ir_bail();
        int w = 0;
        for (int i = 0; i < ir_n; i++) {
            IrIns *x = &ir_a[i];
            if (x->op == IR_JMP && x->lab >= 0 && x->imm > 0) {
                int p = IR_LP(lpos, x->lab), k = p, ni = (int)x->imm;
                while (ir_a[k].op == IR_LABEL) k++;
                for (int q = 0; q < ni; q++) { na[w] = ir_a[k + q]; if (na[w].op == IR_JMP) na[w].imm = 0; w++; }
                continue;
            }
            na[w++] = *x;
        }
        if (w > ir_cap) { ir_a = realloc(ir_a, sizeof(IrIns) * (size_t)w); if (!ir_a) ir_bail(); ir_cap = w; }
        memcpy(ir_a, na, sizeof(IrIns) * (size_t)w);
        free(na);
        ir_n = w;
    }
    free(lpos);
}
/* copy propagation inside a basic block: after `d = a` (d has no other definition) the reads of d up to the next label or jump read a instead, as long as a is not rewritten meanwhile; the copy goes away */
static int ir_ufields(IrIns *i, int **p) {
    int n = 0;
    switch (i->op) {
    case IR_MOV: case IR_EXT: case IR_UN: case IR_XBIT: case IR_JTAB: p[n++] = &i->a; break;
    case IR_LOAD: if (i->a >= 0) p[n++] = &i->a; if (i->c >= 0) p[n++] = &i->c; break;
    case IR_STORE: if (i->a >= 0) p[n++] = &i->a; p[n++] = &i->b; if (i->c >= 0) p[n++] = &i->c; break;
    case IR_BIN: case IR_SETCC: case IR_CJMP: p[n++] = &i->a; p[n++] = &i->b; break;
    case IR_RET: if (i->a >= 0) p[n++] = &i->a; if (i->c >= 0) p[n++] = &i->c; break;
    default: break;
    }
    if (i->op == IR_CALL) for (int k = 0; k < i->nargs; k++) p[n++] = &i->args[k];
    return n;
}
static void ir_copyprop(void) {
    if (ir_envb(0)) return;
    int nv = ir_nv;
    int *uses = calloc((size_t)(nv ? nv : 1), sizeof(int)), *defs = calloc((size_t)(nv ? nv : 1), sizeof(int));
    if (!uses || !defs) ir_bail();
    for (int i = 0; i < ir_n; i++) { ir_count_uses(&ir_a[i], uses); if (ir_a[i].d >= 0) defs[ir_a[i].d]++; if (ir_a[i].op == IR_CALL && ir_a[i].c >= 0) { uses[ir_a[i].c] += 1000; defs[ir_a[i].c] += 1000; } }
    for (int v = 0; v < ir_np && v < nv; v++) defs[v]++;
    for (int i = 0; i < ir_n; i++) {
        IrIns *m = &ir_a[i];
        if (m->op != IR_MOV || m->d < 0 || m->a < 0 || m->d == m->a || ir_fl[m->d] || ir_fl[m->a]) continue;
        int d = m->d, a = m->a;
        if (d < ir_np || defs[d] != 1 || defs[a] >= 1000 || uses[d] >= 1000 || uses[d] == 0) continue;
        int found = 0, end = i;
        for (int k = i + 1; k < ir_n; k++) {
            IrIns *x = &ir_a[k];
            if (x->op == IR_LABEL || x->op == IR_JMP) break;
            int *f[40], nf = ir_ufields(x, f);
            for (int q = 0; q < nf; q++) if (*f[q] == d) found++;
            end = k;
            if (found == uses[d]) break;   /* every read of d is seen: the rest of a long block need not be scanned */
            if (x->op == IR_CJMP) break;
            if (x->d == a) break;
        }
        if (found != uses[d]) continue;
        for (int k = i + 1; k <= end; k++) { int *f[40], nf = ir_ufields(&ir_a[k], f); for (int q = 0; q < nf; q++) if (*f[q] == d) *f[q] = a; }
        uses[a] += found; uses[d] = 0;
        m->op = IR_JMP; m->lab = -1; m->d = -1; m->a = -1;
    }
    free(uses); free(defs);
    int j = 0;
    for (int i = 0; i < ir_n; i++) { if (ir_a[i].op == IR_JMP && ir_a[i].lab == -1) continue; ir_a[j++] = ir_a[i]; }
    ir_n = j;
}
static Id *ir_self;                     /* the function being compiled */
#include "lpcc_opt.inc"
static void ir_opt(void) {
    static int lv = -1;
    if (lv < 0) { const char *e = getenv("LPCC_LVN"); lv = e ? atoi(e) : 3; e = getenv("LPCC_XM"); vt_xm = e ? atoi(e) : 0; }
    if (!(vt_xm & 4)) ir_selfloop(ir_self);
    if (!ir_envb(1)) ir_rotate();
    if (lv & 1) { ir_lvn(1); ir_dce(); if (!(vt_xm & 1048576)) ir_renum(); if (!(vt_xm & 64)) ir_memx(); if (!(vt_xm & 8192)) for (int t = 0; t < 4 && ir_thread(); t++) { ir_lvn(0); ir_dce0(); } if (!(lv & 8)) for (int t = 0; t < 40 && ir_n < 6000 && ir_unroll1(); t++) { ir_lvn(0); ir_dce0(); ir_coalesce(); } if (!(lv & 4) && ir_sroa()) { ir_lvn(0); ir_dce(); } int hl0 = ir_has_loop(); if (!(vt_xm & 2) && hl0 && ir_n < 500) { ir_lvn(2); ir_dce0(); } if (!(vt_xm & 4096) && ir_bytes()) ir_dce0(); if (!(vt_xm & 131072) && hl0 && ir_gprom()) { ir_lvn(2); ir_dce0(); } ir_coalesce(); }
    int nv = ir_nv;
    int *uses = calloc((size_t)(nv ? nv : 1), sizeof(int)), *defs = calloc((size_t)(nv ? nv : 1), sizeof(int)), hl = 0;
    if (!uses || !defs) ir_bail();
    for (int phase = 0; phase < 2; phase++) {
    if (phase == 1) {
        hl = ir_has_loop();
        if (hl) { ir_licm(); for (int sp = 0; sp < 8 && ir_split32(); sp++) ir_licm(); for (int sp = 0; sp < 8 && ir_split_idx(); sp++) {} ir_ivsr(); ir_lftr(); for (int sp = 0; sp < 8 && ir_split_idx(); sp++) {} }
        nv = ir_nv;
        free(uses); free(defs);
        uses = calloc((size_t)(nv ? nv : 1), sizeof(int)); defs = calloc((size_t)(nv ? nv : 1), sizeof(int));
        if (!uses || !defs) ir_bail();
    }
    for (int pass = 0; pass < (phase == 0 ? 3 : 2); pass++) {       /* a third pass after the loop work found nothing worth its scans */
        memset(uses, 0, sizeof(int) * (size_t)(nv ? nv : 1)); memset(defs, 0, sizeof(int) * (size_t)(nv ? nv : 1));
        int *di = malloc(sizeof(int) * (size_t)(nv ? nv : 1));
        if (!di) ir_bail();
        for (int v = 0; v < nv; v++) di[v] = -1;
        for (int i = 0; i < ir_n; i++) {            /* di[v] is the last definition of v; it means something only where defs[v] == 1 */
            IrIns *x = &ir_a[i];
            ir_count_uses(x, uses);
            if (x->d >= 0) { defs[x->d]++; di[x->d] = i; }
        }
        for (int v = 0; v < ir_np && v < nv; v++) defs[v]++;   /* a parameter is defined on entry */
        for (int i = 0; i < ir_n; i++) {
            IrIns *x = &ir_a[i];
            if ((x->op != IR_LOAD && x->op != IR_STORE && x->op != IR_FLOAD && x->op != IR_FSTORE) || 0) continue;
            int t = x->a;
            if (t < 0) continue;
            if (defs[t] != 1 || uses[t] != 1 || di[t] < 0 || di[t] >= i) continue;
            IrIns *ad = &ir_a[di[t]];
            if (ad->op == IR_ADDRSLOT && !x->lab) {
                x->lab = (int)ad->imm + 1; x->a = -1; ad->d = -1; ad->op = IR_JMP; ad->lab = -1; uses[t] = 0;
                continue;
            }
            if (ad->op == IR_ADDRSYM && !x->lab && x->c < 0 && !x->sym && ad->sym->ltype == 2) {
                x->sym = ad->sym; x->a = -1; ad->d = -1; ad->op = IR_JMP; ad->lab = -1; uses[t] = 0;
                continue;
            }
            if (x->c >= 0 || x->lab) continue;
            if (ad->op != IR_BIN || ad->k != B_ADD || ad->w != 64) continue;
            if (defs[ad->b] == 1 && di[ad->b] >= 0 && ir_a[di[ad->b]].op == IR_CONST && ir_fits(ir_a[di[ad->b]].imm)) {
                int ok2 = 1;
                for (int m = di[t] + 1; m < i && ok2; m++) if (ir_a[m].d == ad->a || ir_a[m].op == IR_LABEL || ir_a[m].op == IR_JMP || ir_a[m].op == IR_CJMP) ok2 = 0;
                if (ok2) { x->imm += ir_a[di[ad->b]].imm; x->a = ad->a; ad->d = -1; ad->op = IR_JMP; ad->lab = -1; uses[t] = 0; continue; }
            }
            int base = ad->a, q = ad->b, sc = 0, kill_shl = -1;
            for (int side = 0; side < 2; side++) {
                int sv = side ? ad->a : ad->b;
                if (defs[sv] == 1 && uses[sv] == 1 && di[sv] >= 0 && di[sv] < di[t]) {
                    IrIns *sh = &ir_a[di[sv]];
                    if (sh->op == IR_BIN && sh->k == B_SHL && sh->w == 64 && defs[sh->b] == 1 && di[sh->b] >= 0 && ir_a[di[sh->b]].op == IR_CONST &&
                        ir_a[di[sh->b]].imm >= 0 && ir_a[di[sh->b]].imm <= 3) {
                        base = side ? ad->b : ad->a; q = sh->a; sc = (int)ir_a[di[sh->b]].imm; kill_shl = di[sv];
                        break;
                    }
                }
            }
            int ok = 1, from = kill_shl >= 0 ? kill_shl : di[t];
            for (int m = from + 1; m < i && ok; m++) {
                int dd = ir_a[m].d;
                if (dd >= 0 && (dd == q || dd == base)) ok = 0;
                if (ir_a[m].op == IR_LABEL || ir_a[m].op == IR_JMP || ir_a[m].op == IR_CJMP) ok = 0;
            }
            if (!ok) continue;
            x->a = base; x->c = q; x->cc = (u8)sc;
            ad->d = -1; ad->op = IR_JMP; ad->lab = -1;           /* dead: dropped below */
            if (kill_shl >= 0) { ir_a[kill_shl].d = -1; ir_a[kill_shl].op = IR_JMP; ir_a[kill_shl].lab = -1; }
            uses[t] = 0;
        }
        for (int i = 0; i < ir_n; i++) {            /* an extension of a constant is a constant */
            IrIns *e = &ir_a[i];
            if (e->op != IR_EXT || e->a < ir_np || defs[e->a] != 1 || di[e->a] < 0 || ir_a[di[e->a]].op != IR_CONST) continue;
            i64 v = ir_a[di[e->a]].imm;
            if (e->w == 8) v = e->sg ? (i64)(signed char)v : (i64)(unsigned char)v;
            else if (e->w == 16) v = e->sg ? (i64)(short)v : (i64)(unsigned short)v;
            else v = e->sg ? (i64)(int)v : (i64)(unsigned)v;
            e->op = IR_CONST; e->imm = v; e->a = -1;
        }
        for (int i = 1; i < ir_n; i++) {            /* a load followed by an extension of its result: one load */
            IrIns *e = &ir_a[i], *l = &ir_a[i - 1];
            if (e->op != IR_EXT || l->op != IR_LOAD || l->d != e->a || uses[l->d] != 1 || defs[l->d] != 1) continue;
            int k = -1, un = !e->sg;
            if (e->w == 8 && (l->k == LD_BS || l->k == LD_BZ)) k = un ? LD_BZ : LD_BS;
            else if (e->w == 16 && (l->k == LD_WS || l->k == LD_WZ)) k = un ? LD_WZ : LD_WS;
            else if (e->w == 32 && (l->k == LD_D || l->k == LD_SD)) k = un ? LD_D : LD_SD;
            if (k < 0) continue;
            l->k = (u8)k; l->d = e->d;
            e->op = IR_JMP; e->lab = -1; e->d = -1;
        }
        if (phase == 1) for (int i = 1; i < ir_n; i++) {      /* a load that feeds one arithmetic instruction becomes its memory operand */
            IrIns *f = &ir_a[i];
            if (f->op != IR_FBIN || f->sg || f->k > 3) continue;
            for (int side = 0; side < 2; side++) {
                int t = side ? f->a : f->b;
                if (side && !(f->k == 0 || f->k == 2)) break;
                if (defs[t] != 1 || uses[t] != 1 || di[t] < 0 || di[t] >= i) continue;
                IrIns *l = &ir_a[di[t]];
                if (l->op != IR_FLOAD || l->vol || (l->w == 32) != (f->w == 32) || (f->a == f->b)) continue;
                int ok = 1;
                for (int m = di[t] + 1; m < i && ok; m++) {
                    int o = ir_a[m].op, dd = ir_a[m].d;
                    if (o == IR_STORE || o == IR_FSTORE || o == IR_CALL || o == IR_COPY || o == IR_LABEL || o == IR_JMP || o == IR_CJMP || o == IR_JTAB) ok = 0;
                    if (dd >= 0 && ((l->a >= 0 && dd == l->a) || (l->c >= 0 && dd == l->c))) ok = 0;
                }
                if (!ok) continue;
                if (side) f->a = f->b;
                f->b = l->a; f->c = l->c; f->cc = l->cc; f->imm = l->imm; f->sym = l->sym; f->lab = l->lab; f->sg = 1;
                l->d = -1; l->op = IR_JMP; l->lab = -1; uses[t] = 0;
                break;
            }
        }
        if (phase == 1 && pass == 0) ir_cse_loads(uses);
        free(di);
        int j = 0, changed = 0;
        int *lpos2 = NULL, *u1 = NULL, *u2 = NULL;
        for (int i = 0; i < ir_n; i++) {
            IrIns *x = &ir_a[i];
            if (x->op == IR_JMP && x->lab == -1) { changed = 1; continue; }
            if (x->op == IR_BIN && x->sg == 2 && x->d == x->a) {
                if (!lpos2) { lpos2 = ir_lpos_new(); u1 = malloc(sizeof(int) * (size_t)(nv ? nv : 1)); u2 = malloc(sizeof(int) * (size_t)(nv ? nv : 1)); if (!u1 || !u2) ir_bail();
                    for (int v = 0; v < nv; v++) u1[v] = u2[v] = -1;
                    for (int m = 0; m < ir_n; m++) {
                        IrIns *y = &ir_a[m]; int uu[3], nn;
                        ir_uses(y, uu, &nn);
                        for (int k = 0; k < nn; k++) { if (u1[uu[k]] != m) { u2[uu[k]] = u1[uu[k]]; u1[uu[k]] = m; } }
                        for (int k = 0; k < y->nargs; k++) { int v = y->args[k]; if (u1[v] != m) { u2[v] = u1[v]; u1[v] = m; } }
                    }
                }
                int l0 = IR_LP(lpos2, x->lab);
                if (l0 < 0) l0 = 0;
                int last = u1[x->d] == i ? u2[x->d] : u1[x->d];
                if (last < l0) { changed = 1; continue; }
            }
            if (x->d >= 0 && ir_pure(x) && uses[x->d] == 0 && x->d >= ir_np) { changed = 1; continue; }
            if ((x->op == IR_MOV || x->op == IR_FMOV) && j > 0) {
                IrIns *pv = &ir_a[j - 1];
                if (pv->d == x->a && pv->d >= ir_np && uses[x->a] == 1 && defs[x->a] == 1 && pv->op != IR_LABEL && (ir_pure(pv) || pv->op == IR_CALL) && pv->op != IR_MOV && pv->op != IR_FMOV) {
                    pv->d = x->d; changed = 1; continue;
                }
            }
            ir_a[j++] = *x;
        }
        ir_n = j;
        free(lpos2); free(u1); free(u2);
        if (!changed) break;
    }
    }
    if (hl) ir_licm();
    free(uses); free(defs);
    ir_copyprop();
    if (lv & 2) { ir_lvn(lv & 16 ? 0 : 2); ir_dce(); ir_coalesce(); }
    ir_taildup();
    int j = 0;                                      /* a jump to the label that follows is no jump */
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        if (x->op == IR_JMP) {
            int k = i + 1, drop = 0;
            while (k < ir_n && ir_a[k].op == IR_LABEL) { if (ir_a[k].lab == x->lab) drop = 1; k++; }
            if (drop) continue;
        }
        ir_a[j++] = *x;
    }
    ir_n = j;
}
/* ---- SSE vectorizer: `for (i = ..; i < n; i++) c[i] = a[i] op b[i]` style loops (no reductions, no calls) run VF elements at a time ----
 * The scalar loop stays and finishes the remainder; overlapping arrays are detected at run time and take the scalar loop. */
static IrIns *ir_snap;                      /* the IR as it was before the first vectorised loop: the way back when a vector register has to be spilled */
static int ir_snapn;
static void ir_snap_save(int n) {
    if (ir_snap) return;
    ir_snap = malloc(sizeof(IrIns) * (size_t)(n ? n : 1));
    if (!ir_snap) ir_bail();
    memcpy(ir_snap, ir_a, sizeof(IrIns) * (size_t)n);
    ir_snapn = n;
}
static int ir_cval(int v, i64 *out) {       /* v has one definition and it is a constant */
    int cnt = 0, at = -1;
    for (int i = 0; i < ir_n; i++) if (ir_a[i].d == v) { cnt++; at = i; }
    if (cnt != 1 || ir_a[at].op != IR_CONST) return 0;
    *out = ir_a[at].imm; return 1;
}
typedef struct { int st, base, c, cc, lab, w; i64 imm; Id *sym; } IrAcc;
static int ir_vec_loop(int jx) {
    IrIns *cj = &ir_a[jx];
    if (jx < 4 || cj->op != IR_CJMP || cj->w != 64 || cj->cc != CC_L || ir_fl[cj->a]) return 0;
    int iv = cj->a, nb = cj->b, Lb = cj->lab, L = -1;
    for (int i = jx - 1; i >= 0; i--) if (ir_a[i].op == IR_LABEL && ir_a[i].lab == Lb) { L = i; break; }
    if (L < 1 || ir_a[jx - 1].op != IR_LABEL) return 0;
    if (ir_a[L - 1].op != IR_JMP || ir_a[L - 1].lab != ir_a[jx - 1].lab || ir_a[L - 1].lab < 0) return 0;
    int inc = jx - 2;
    IrIns *ii = &ir_a[inc];
    i64 one;
    if (ii->op != IR_BIN || ii->k != B_ADD || ii->w != 64 || ii->d != iv || ii->a != iv || !ir_cval(ii->b, &one) || one != 1) return 0;
    int be = inc;
    while (be > L + 1 && ir_a[be - 1].op == IR_LABEL) be--;
    int bs = L + 1;
    if (be <= bs) return 0;
    for (int i = bs; i < be; i++) if (ir_a[i].vol) return 0;
    /* the body: loads, arithmetic, stores (all float or all integer), and `s += t` reductions of integers */
    int nacc = 0, nst = 0, es = 0, im = -1, bin32 = 0, mul32 = 0;             /* im: 1 = integer lanes, 0 = float lanes */
    IrAcc acc[8];
    int nv = ir_nv;
    int *vm = malloc(sizeof(int) * (size_t)(nv ? nv : 1)), *bd = calloc((size_t)(nv ? nv : 1), sizeof(int));
    int *rd = calloc((size_t)(nv ? nv : 1), sizeof(int));     /* reduction accumulators */
    if (!vm || !bd || !rd) ir_bail();
    for (int v = 0; v < nv; v++) vm[v] = -1;
    int ok = 1, nred = 0, reds[4];
    for (int i = bs; i < be && ok; i++) {
        IrIns *x = &ir_a[i];
        int w = 0, mi = 0, mem = 0;
        switch (x->op) {
        case IR_JMP: if (x->lab != -1) ok = 0; continue;
        case IR_FLOAD: w = x->w == 32 ? 4 : 8; mem = 1; break;
        case IR_FSTORE: w = x->w == 4 ? 4 : 8; mem = 1; break;
        case IR_FBIN: if (x->k > 4) ok = 0; w = x->w == 32 ? 4 : 8; mem = x->sg; break;
        case IR_FMOV: break;
        case IR_LOAD: mi = 1; mem = 1; if (x->k == LD_D) w = 4; else if (x->k == LD_Q) w = 8; else if (x->k == LD_BZ || x->k == LD_BS) w = 1; else if (x->k == LD_WZ || x->k == LD_WS) w = 2; else ok = 0; break;
        case IR_STORE: mi = 1; mem = 1; w = x->w; if (w != 1 && w != 2 && w != 4 && w != 8) ok = 0; break;
        case IR_EXT: mi = 1; if (x->w == 8) w = 1; else if (x->w == 16) w = 2; else ok = 0; break;       /* a truncation to the lane width: nothing to do on lanes */
        case IR_BIN:
            mi = 1;
            if (x->sg || x->k == B_SHL || x->k == B_SHR || x->k == B_SAR || x->k > B_XOR) { ok = 0; break; }
            w = x->w == 64 ? 8 : 0;                           /* 32-bit arithmetic on narrower lanes: only the low bits of a result matter, whatever the lane width */
            if (x->w != 32 && x->w != 64) ok = 0;
            if (x->w == 32) { bin32 = 1; if (x->k == B_MUL) mul32 = 1; }
            if (x->k == B_MUL && w == 8) ok = 0;
            break;
        default: ok = 0; continue;
        }
        if (!ok) break;
        if (x->op == IR_FBIN || x->op == IR_FLOAD || x->op == IR_FSTORE || x->op == IR_FMOV) mi = 0;
        if (im >= 0 && im != mi) ok = 0;
        im = mi;
        if (w) { if (es && es != w) ok = 0; es = w; }
        if (x->op == IR_BIN && x->d == x->a && x->k == B_ADD && !bd[x->d]) {       /* s = s + t */
            if (nred >= 4 || ir_fl[x->d] || !bd[x->b] || rd[x->d]) { ok = 0; break; }
            rd[x->d] = 1; reds[nred++] = x->d; continue;
        }
        if (x->d >= 0) { if ((ir_fl[x->d] != 0) == mi || bd[x->d] || rd[x->d]) ok = 0; bd[x->d] = 1; }
        if (mem) {
            int base = x->op == IR_FBIN ? x->b : x->a;
            if (x->c != iv || (1 << x->cc) != (es ? es : 8) || nacc >= 8) { ok = 0; continue; }
            IrAcc *q = &acc[nacc++];
            q->st = x->op == IR_FSTORE || x->op == IR_STORE; q->base = base; q->c = x->c; q->cc = x->cc; q->lab = x->lab; q->imm = x->imm; q->sym = x->sym; q->w = w;
            nst += q->st;
        }
    }
    if (es == 8 && bin32) ok = 0;
    if (es == 1 && mul32) ok = 0;
    if (es < 4 && nred) ok = 0;
    if (!ok || !es || (!nst && !nred)) { free(vm); free(bd); free(rd); return 0; }
    for (int a = 0; a < nacc; a++) if (acc[a].w != es) ok = 0;
    /* values made in the body must not be used outside it (reduction sums may); an accumulator may not be touched elsewhere in the body */
    for (int i = 0; i < ir_n && ok; i++) {
        IrIns *x = &ir_a[i];
        int u[3], nu;
        ir_uses(x, u, &nu);
        int inbody = i >= bs && i < be;
        if (i >= L && i <= jx && !inbody) continue;
        for (int k = 0; k < nu; k++) {
            if (!inbody && bd[u[k]]) ok = 0;
            if (inbody && rd[u[k]] && !(x->op == IR_BIN && x->d == x->a && x->a == u[k])) ok = 0;
        }
        if (!inbody && x->d >= 0 && bd[x->d]) ok = 0;
        if (inbody && x->d >= 0 && rd[x->d] && !(x->op == IR_BIN && x->d == x->a)) ok = 0;
    }
    if (!ok) { free(vm); free(bd); free(rd); return 0; }
    int chk_s[8], chk_t[8], nchk = 0;
    for (int s = 0; s < nacc && ok; s++) {
        if (!acc[s].st) continue;
        for (int t = 0; t < nacc && ok; t++) {
            if (t == s) continue;
            IrAcc *A = &acc[s], *B = &acc[t];
            if (A->base >= 0 && B->base >= 0) {
                if (A->base == B->base) { if (A->imm != B->imm) ok = 0; continue; }
                if (B->st && t < s) continue;
                chk_s[nchk] = s; chk_t[nchk] = t; nchk++;
                if (nchk >= 8) ok = 0;
            } else if (A->base < 0 && B->base < 0) {
                if (A->lab && B->lab) { if (A->lab == B->lab && A->imm != B->imm) ok = 0; }
                else if (A->sym && B->sym) { if (A->sym == B->sym && A->imm != B->imm) ok = 0; }
                else if ((A->lab && B->sym) || (A->sym && B->lab)) {}
                else ok = 0;
            } else ok = 0;
        }
    }
    if (!ok) { free(vm); free(bd); free(rd); return 0; }
    int VF = 16 / es;
    int n0 = ir_n, nvv0 = ir_nvv;
    /* build the vector section at the end of the array, then move it in front of the entry jump */
    int cvf1 = ir_const(VF - 1), cvf = ir_const(VF);
    int Lvc = nl(), Lvx = nl(), Lsc = nl();
    int *splat = malloc(sizeof(int) * (size_t)(nv ? nv : 1));
    if (!splat) ir_bail();
    for (int v = 0; v < nv; v++) splat[v] = -1;
    for (int i = bs; i < be && ok; i++) {                 /* splat the invariant operands first, outside the loop */
        IrIns *x = &ir_a[i];
        int ops[2] = { -1, -1 };
        if (x->op == IR_FBIN) { ops[0] = x->a; if (!x->sg) ops[1] = x->b; }
        else if (x->op == IR_FMOV) ops[0] = x->a;
        else if (x->op == IR_FSTORE || x->op == IR_STORE) ops[0] = x->b;
        else if (x->op == IR_BIN) { ops[0] = x->a; ops[1] = x->b; }
        else if (x->op == IR_EXT) ops[0] = x->a;
        for (int q = 0; q < 2; q++) {
            int o = ops[q];
            if (o < 0 || bd[o] || rd[o] || splat[o] >= 0) continue;
            if ((ir_fl[o] != 0) == im) { ok = 0; break; }
            for (int m = L; m <= jx; m++) if (ir_a[m].d == o) ok = 0;
            if (!ok) break;
            int sv = ir_vrf();
            if (im) { IrIns *sp = ir_new(IR_VSPLATI); sp->d = sv; sp->a = o; sp->w = (u8)(es * 8); }
            else { IrIns *sp = ir_new(IR_FSPLAT); sp->d = sv; sp->a = o; sp->w = es == 4 ? 32 : 0; }
            splat[o] = sv;
            if (ir_nvv < 64) ir_vvec[ir_nvv++] = sv; else ok = 0;
        }
    }
    int vacc[4];
    for (int r = 0; r < nred && ok; r++) {
        vacc[r] = ir_vrf();
        IrIns *z = ir_new(IR_FCONST); z->d = vacc[r]; z->imm = 0;
        if (ir_nvv < 64) ir_vvec[ir_nvv++] = vacc[r]; else ok = 0;
    }
    for (int k = 0; k < nchk && ok; k++) {
        IrAcc *A = &acc[chk_s[k]], *B = &acc[chk_t[k]];
        int t = ir_bin(B_SUB, A->base, B->base, 64);
        i64 dd = A->imm - B->imm - 1;
        if (dd) t = ir_bin(B_ADD, t, ir_const(dd), 64);
        int lim = ir_const(VF * es - 1);
        IrIns *j = ir_new(IR_CJMP); j->w = 64; j->cc = CC_B; j->a = t; j->b = lim; j->lab = Lsc;
    }
    if (ok) {
        IrIns *l1 = ir_new(IR_LABEL); l1->lab = Lvc;
        int t = ir_bin(B_ADD, iv, cvf1, 64);
        IrIns *j = ir_new(IR_CJMP); j->w = 64; j->cc = CC_GE; j->a = t; j->b = nb; j->lab = Lvx;
        for (int i = bs; i < be && ok; i++) {
            IrIns o = ir_a[i];
            int opv[2] = { -1, -1 };
            if (o.op == IR_JMP) continue;
            if (o.op == IR_BIN && o.d == o.a && o.k == B_ADD && rd[o.d]) {          /* reduction: vacc += vector of t */
                int r = 0; while (reds[r] != o.d) r++;
                IrIns *y = ir_new(IR_VIOP); y->d = vacc[r]; y->a = vacc[r]; y->b = vm[o.b]; y->k = B_ADD; y->w = (u8)(es * 8);
                continue;
            }
            if (o.op == IR_FBIN) { opv[0] = o.a; if (!o.sg) opv[1] = o.b; }
            else if (o.op == IR_FMOV) opv[0] = o.a;
            else if (o.op == IR_FSTORE || o.op == IR_STORE) opv[0] = o.b;
            else if (o.op == IR_BIN) { opv[0] = o.a; opv[1] = o.b; }
            else if (o.op == IR_EXT) opv[0] = o.a;
            int mv[2] = { -1, -1 };
            for (int q = 0; q < 2; q++) if (opv[q] >= 0) mv[q] = bd[opv[q]] ? vm[opv[q]] : splat[opv[q]];
            if ((opv[0] >= 0 && mv[0] < 0) || (opv[1] >= 0 && mv[1] < 0)) { ok = 0; break; }
            if (o.d >= 0) { vm[o.d] = ir_vrf(); if (ir_nvv < 64) ir_vvec[ir_nvv++] = vm[o.d]; else ok = 0; }
            IrIns *y;
            if (o.op == IR_FLOAD) { y = ir_new(IR_FLOAD); *y = o; y->d = vm[o.d]; y->k = 8; }
            else if (o.op == IR_LOAD) { y = ir_new(IR_FLOAD); memset(y, 0, sizeof *y); y->op = IR_FLOAD; y->d = vm[o.d]; y->a = o.a; y->b = -1; y->c = o.c; y->cc = o.cc; y->lab = o.lab; y->sym = o.sym; y->imm = o.imm; y->w = es == 4 ? 32 : 0; y->k = 8; }
            else if (o.op == IR_FSTORE) { y = ir_new(IR_FSTORE); *y = o; y->b = mv[0]; y->k = 8; }
            else if (o.op == IR_STORE) { y = ir_new(IR_FSTORE); memset(y, 0, sizeof *y); y->op = IR_FSTORE; y->d = -1; y->a = o.a; y->b = mv[0]; y->c = o.c; y->cc = o.cc; y->lab = o.lab; y->sym = o.sym; y->imm = o.imm; y->w = (u8)es; y->k = 8; }
            else if (o.op == IR_FMOV || o.op == IR_EXT) { y = ir_new(IR_FMOV); y->d = vm[o.d]; y->a = mv[0]; }
            else if (o.op == IR_BIN) { y = ir_new(IR_VIOP); y->d = vm[o.d]; y->a = mv[0]; y->b = mv[1]; y->k = o.k; y->w = (u8)(es * 8); }
            else if (o.sg) {                                      /* memory operand: load it unaligned, then the packed op */
                int tv = ir_vrf();
                if (ir_nvv < 64) ir_vvec[ir_nvv++] = tv; else ok = 0;
                IrIns *ld = ir_new(IR_FLOAD); ld->d = tv; ld->a = o.b; ld->c = o.c; ld->cc = o.cc; ld->lab = o.lab; ld->sym = o.sym; ld->imm = o.imm; ld->w = o.w; ld->k = 8;
                y = ir_new(IR_FBIN); y->d = vm[o.d]; y->a = mv[0]; y->b = tv; y->k = (u8)(o.k | 8); y->w = o.w;
            } else { y = ir_new(IR_FBIN); y->d = vm[o.d]; y->a = mv[0]; y->b = mv[1]; y->k = (u8)(o.k | 8); y->w = o.w; }
        }
        IrIns *ai = ir_new(IR_BIN); ai->k = B_ADD; ai->w = 64; ai->d = iv; ai->a = iv; ai->b = cvf;
        IrIns *jb = ir_new(IR_JMP); jb->lab = Lvc;
        IrIns *l2 = ir_new(IR_LABEL); l2->lab = Lvx;
        for (int r = 0; r < nred; r++) {                        /* fold the lanes into the scalar sum */
            int h = ir_vr();
            IrIns *hs = ir_new(IR_VHSUM); hs->d = h; hs->a = vacc[r]; hs->w = (u8)(es * 8);
            IrIns *ad = ir_new(IR_BIN); ad->k = B_ADD; ad->w = (u8)(es * 8); ad->d = reds[r]; ad->a = reds[r]; ad->b = h;
        }
        IrIns *l3 = ir_new(IR_LABEL); l3->lab = Lsc;
    }
    free(splat); free(vm); free(bd); free(rd);
    if (!ok || ir_nvv > 40) { ir_n = n0; ir_nvv = nvv0; return 0; }
    int cnt = ir_n - n0;
    ir_snap_save(n0);
    IrIns *tmp = malloc(sizeof(IrIns) * (size_t)cnt);
    if (!tmp) ir_bail();
    memcpy(tmp, &ir_a[n0], sizeof(IrIns) * (size_t)cnt);
    memmove(&ir_a[L - 1 + cnt], &ir_a[L - 1], sizeof(IrIns) * (size_t)(n0 - (L - 1)));
    memcpy(&ir_a[L - 1], tmp, sizeof(IrIns) * (size_t)cnt);
    free(tmp);
    return cnt;
}
/* where does a pointer register come from?  1 = a known object (*key tells which), 0 = unknown */
static int ir_origin(int v, void **key, int depth) {
    if (depth > 6 || v < 0) return 0;
    int found = 0;
    void *k0 = NULL;
    for (int i = 0; i < ir_n; i++) {
        IrIns *x = &ir_a[i];
        if (x->d != v) continue;
        void *k = NULL;
        if (x->op == IR_ADDRSYM) k = x->sym;
        else if (x->op == IR_ADDRSLOT) k = (void *)(intptr_t)(x->imm + 1);
        else if (x->op == IR_MOV) { if (!ir_origin(x->a, &k, depth + 1)) return 0; }
        else if (x->op == IR_BIN && (x->k == B_ADD || x->k == B_SUB) && x->w == 64) {
            if (x->a == v) { if (x->k == B_ADD && x->sg == 2) continue; return 0; }
            if (!ir_origin(x->a, &k, depth + 1) && !(x->k == B_ADD && ir_origin(x->b, &k, depth + 1))) return 0;
        } else return 0;
        if (!k || (found && k != k0)) return 0;
        found = 1; k0 = k;
    }
    if (!found) return 0;
    *key = k0; return 1;
}
static int ir_acc_key(IrIns *x, void **key) {       /* the object a memory access touches */
    int base = x->op == IR_FBIN ? x->b : x->a;
    if (base >= 0) return ir_origin(base, key, 0);
    if (x->sym) { *key = x->sym; return 1; }
    if (x->lab) { *key = (void *)(intptr_t)x->lab; return 1; }
    return 0;
}
/* outer-loop vectorization: the loop over j has uniform inner loops and `x[j]`-indexed float loads/stores (matrix product) */
static int ir_vec_nest(int jx) {
    IrIns *cj = &ir_a[jx];
    if (jx < 4 || cj->op != IR_CJMP || cj->w != 64 || cj->cc != CC_L || ir_fl[cj->a]) return 0;
    int iv = cj->a, nb = cj->b, Lb = cj->lab, L = -1;
    for (int i = jx - 1; i >= 0; i--) if (ir_a[i].op == IR_LABEL && ir_a[i].lab == Lb) { L = i; break; }
    if (L < 1 || ir_a[jx - 1].op != IR_LABEL) return 0;
    if (ir_a[L - 1].op != IR_JMP || ir_a[L - 1].lab != ir_a[jx - 1].lab || ir_a[L - 1].lab < 0) return 0;
    int inc = jx - 2;
    IrIns *ii = &ir_a[inc];
    i64 one;
    if (ii->op != IR_BIN || ii->k != B_ADD || ii->w != 64 || ii->d != iv || ii->a != iv || !ir_cval(ii->b, &one) || one != 1) return 0;
    int be = inc;
    while (be > L + 1 && ir_a[be - 1].op == IR_LABEL) be--;
    int bs = L + 1, nv = ir_nv;
    if (be <= bs) return 0;
    for (int i = bs; i < be; i++) if (ir_a[i].vol) return 0;
    int *vary = calloc((size_t)(nv ? nv : 1), sizeof(int)), *seen = calloc((size_t)(nv ? nv : 1), sizeof(int)), *bdef = calloc((size_t)(nv ? nv : 1), sizeof(int));
    int *vm = malloc(sizeof(int) * (size_t)(nv ? nv : 1));
    int *lmap = malloc(sizeof(int) * (size_t)(labpos.n + 1));
    if (!vary || !seen || !bdef || !vm || !lmap) ir_bail();
    for (int v = 0; v < nv; v++) vm[v] = -1;
    for (int l = ir_lab0; l <= labpos.n; l++) lmap[l] = -1;
    int ok = 1, es = 0, nlab = 0, nvarmem = 0, nstore = 0;
    for (int i = bs; i < be && ok; i++) {                    /* shape of the body */
        IrIns *x = &ir_a[i];
        switch (x->op) {
        case IR_CONST: case IR_MOV: case IR_BIN: case IR_EXT: case IR_UN: case IR_LOAD: case IR_ADDRSYM: case IR_ADDRSLOT:
        case IR_FCONST: case IR_FMOV: case IR_FBIN: case IR_FLOAD: case IR_FSTORE: case IR_I2F: case IR_CJMP: case IR_JMP: case IR_LABEL: break;
        default: ok = 0; break;
        }
        if (!ok) break;
        if (x->op == IR_LABEL && x->lab >= 0) { lmap[x->lab] = 0; nlab++; }
        if (x->d >= 0) bdef[x->d] = 1;
        int memi = x->op == IR_FLOAD || x->op == IR_FSTORE || (x->op == IR_FBIN && x->sg);
        if (memi && x->c == iv) {
            int w = (x->op == IR_FSTORE ? x->w == 4 : x->w == 32) ? 4 : 8;
            if (es && es != w) ok = 0;
            es = w;
            if ((1 << x->cc) != w) ok = 0;
            nvarmem++; nstore += x->op == IR_FSTORE;
        }
        if (x->op == IR_STORE || (x->op == IR_FSTORE && x->c != iv)) ok = 0;
    }
    for (int i = bs; i < be && ok; i++) {                    /* jumps stay inside the body; no other use of the induction variable */
        IrIns *x = &ir_a[i];
        if ((x->op == IR_JMP && x->lab >= 0) || x->op == IR_CJMP) if (x->lab < 0 || lmap[x->lab] != 0) ok = 0;
        int u[3], nu;
        ir_uses(x, u, &nu);
        int memi = x->op == IR_FLOAD || x->op == IR_FSTORE || (x->op == IR_FBIN && x->sg);
        for (int k = 0; k < nu; k++) if (u[k] == iv && !(memi && x->c == iv && u[k] == x->c)) ok = 0;
        if (x->d == iv) ok = 0;
    }
    if (ok && (!nvarmem || !nstore || !es)) ok = 0;
    for (int i = 0; i < ir_n && ok; i++) {                   /* nothing outside jumps into the body; varying values stay inside */
        if (i >= bs && i < be) continue;
        IrIns *x = &ir_a[i];
        if ((x->op == IR_JMP || x->op == IR_CJMP) && x->lab >= 0 && x->lab < labpos.n + 1 && lmap[x->lab] == 0 && !(i == L - 1)) ok = 0;
        if (x->op == IR_JTAB) ok = 0;
    }
    /* which float registers hold per-j data? */
    for (int round = 0; ok && round < 40; round++) {
        int ch = 0;
        for (int i = bs; i < be; i++) {
            IrIns *x = &ir_a[i];
            if (x->d < 0 || !ir_fl[x->d] || vary[x->d]) continue;
            int vr = 0;
            if ((x->op == IR_FLOAD || (x->op == IR_FBIN && x->sg)) && x->c == iv) vr = 1;
            if (x->op == IR_FBIN && (vary[x->a] || (!x->sg && vary[x->b]))) vr = 1;
            if (x->op == IR_FMOV && vary[x->a]) vr = 1;
            if (vr) { vary[x->d] = 1; ch = 1; }
        }
        if (!ch) break;
    }
    for (int i = bs; i < be && ok; i++) {                    /* integer side effects of a varying value are not supported; carried state is not either */
        IrIns *x = &ir_a[i];
        int u[3], nu;
        ir_uses(x, u, &nu);
        for (int k = 0; k < nu; k++) {
            if (bdef[u[k]] && !seen[u[k]]) ok = 0;
            if (vary[u[k]] && !(x->op == IR_FBIN || x->op == IR_FMOV || x->op == IR_FSTORE)) ok = 0;
        }
        if (x->d >= 0) seen[x->d] = 1;
    }
    for (int i = 0; i < ir_n && ok; i++) {
        if (i >= L && i <= jx) continue;
        IrIns *x = &ir_a[i];
        int u[3], nu;
        ir_uses(x, u, &nu);
        for (int k = 0; k < nu; k++) if (vary[u[k]]) ok = 0;
        if (x->d >= 0 && vary[x->d]) ok = 0;
    }
    /* the stores may only touch objects that no other access of the body touches */
    for (int s = bs; s < be && ok; s++) {
        if (ir_a[s].op != IR_FSTORE) continue;
        void *ks;
        if (!ir_acc_key(&ir_a[s], &ks)) { ok = 0; break; }
        for (int t = bs; t < be && ok; t++) {
            IrIns *y = &ir_a[t];
            if (t == s || !(y->op == IR_FLOAD || y->op == IR_FSTORE || y->op == IR_LOAD || (y->op == IR_FBIN && y->sg))) continue;
            void *kt;
            if (!ir_acc_key(y, &kt) || kt == ks) ok = 0;
        }
    }
    if (!ok) { free(vary); free(seen); free(bdef); free(vm); free(lmap); return 0; }
    int VF = 16 / es, n0 = ir_n, nvv0 = ir_nvv;
    int cvf1 = ir_const(VF - 1), cvf = ir_const(VF);
    int Lvc = nl(), Lvx = nl();
    for (int i = bs; i < be; i++) if (ir_a[i].op == IR_LABEL && ir_a[i].lab >= 0) lmap[ir_a[i].lab] = nl();
    IrIns *l1 = ir_new(IR_LABEL); l1->lab = Lvc;
    int t0 = ir_bin(B_ADD, iv, cvf1, 64);
    IrIns *jj = ir_new(IR_CJMP); jj->w = 64; jj->cc = CC_GE; jj->a = t0; jj->b = nb; jj->lab = Lvx;
#define NV(v) do { if (ir_nvv < 64) ir_vvec[ir_nvv++] = (v); else ok = 0; } while (0)
    for (int i = bs; i < be && ok; i++) {
        IrIns o = ir_a[i];
        int isv = o.d >= 0 && ir_fl[o.d] && vary[o.d];
        if (o.op == IR_LABEL) { IrIns *y = ir_new(IR_LABEL); y->lab = lmap[o.lab]; continue; }
        if (o.op == IR_JMP) { if (o.lab < 0) continue; IrIns *y = ir_new(IR_JMP); y->lab = lmap[o.lab]; continue; }
        if (o.op == IR_CJMP) { IrIns *y = ir_new(IR_CJMP); *y = o; y->lab = lmap[o.lab]; if (o.w <= 1 && (vary[o.a] || vary[o.b])) ok = 0; continue; }
        int ops[2] = { -1, -1 }, mv[2] = { -1, -1 };
        if (o.op == IR_FBIN) { ops[0] = o.a; if (!o.sg) ops[1] = o.b; }
        else if (o.op == IR_FMOV) ops[0] = o.a;
        else if (o.op == IR_FSTORE) ops[0] = o.b;
        int anyv = 0;
        for (int q = 0; q < 2; q++) if (ops[q] >= 0 && vary[ops[q]]) anyv = 1;
        int memiv = (o.op == IR_FLOAD || (o.op == IR_FBIN && o.sg)) && o.c == iv;
        if (!isv && !anyv && !memiv && o.op != IR_FSTORE) { IrIns *y = ir_new(o.op); *y = o; continue; }       /* uniform: copy */
        /* uniform value that becomes per-j data: compute as a scalar, then splat */
        if (!anyv && !memiv && isv) {
            int t = ir_vrf();
            if (o.op == IR_FCONST && o.imm == 0) { IrIns *y = ir_new(IR_FCONST); y->d = vm[o.d] < 0 ? (vm[o.d] = ir_vrf()) : vm[o.d]; NV(vm[o.d]); y->imm = 0; continue; }
            IrIns *y = ir_new(o.op); *y = o; y->d = t;
            if (vm[o.d] < 0) { vm[o.d] = ir_vrf(); NV(vm[o.d]); }
            IrIns *sp = ir_new(IR_FSPLAT); sp->d = vm[o.d]; sp->a = t; sp->w = es == 4 ? 32 : 0;
            continue;
        }
        for (int q = 0; q < 2; q++) if (ops[q] >= 0) {
            if (vary[ops[q]]) mv[q] = vm[ops[q]];
            else { int sv = ir_vrf(); NV(sv); IrIns *sp = ir_new(IR_FSPLAT); sp->d = sv; sp->a = ops[q]; sp->w = es == 4 ? 32 : 0; mv[q] = sv; }
            if (mv[q] < 0) ok = 0;
        }
        if (!ok) break;
        if (isv && vm[o.d] < 0) { vm[o.d] = ir_vrf(); NV(vm[o.d]); }
        IrIns *y;
        if (o.op == IR_FLOAD) { y = ir_new(IR_FLOAD); *y = o; y->d = vm[o.d]; y->k = 8; }
        else if (o.op == IR_FSTORE) { y = ir_new(IR_FSTORE); *y = o; y->b = mv[0]; y->k = 8; }
        else if (o.op == IR_FMOV) { y = ir_new(IR_FMOV); y->d = vm[o.d]; y->a = mv[0]; }
        else if (o.op == IR_FBIN && o.sg) {
            int tv = ir_vrf(); NV(tv);
            if (o.c == iv) {                                     /* memory operand varies: unaligned load, packed op */
                IrIns *ld = ir_new(IR_FLOAD); ld->d = tv; ld->a = o.b; ld->c = o.c; ld->cc = o.cc; ld->lab = o.lab; ld->sym = o.sym; ld->imm = o.imm; ld->w = o.w; ld->k = 8;
            } else { ok = 0; break; }
            y = ir_new(IR_FBIN); y->d = vm[o.d]; y->a = mv[0]; y->b = tv; y->k = (u8)(o.k | 8); y->w = o.w;
        } else if (o.op == IR_FBIN) { y = ir_new(IR_FBIN); y->d = vm[o.d]; y->a = mv[0]; y->b = mv[1]; y->k = (u8)(o.k | 8); y->w = o.w; }
        else ok = 0;
    }
#undef NV
    if (ok) {
        IrIns *ai = ir_new(IR_BIN); ai->k = B_ADD; ai->w = 64; ai->d = iv; ai->a = iv; ai->b = cvf;
        IrIns *jb = ir_new(IR_JMP); jb->lab = Lvc;
        IrIns *l2 = ir_new(IR_LABEL); l2->lab = Lvx;
    }
    free(vary); free(seen); free(bdef); free(vm); free(lmap);
    if (!ok || ir_nvv > 60) { ir_n = n0; ir_nvv = nvv0; return 0; }
    int cnt = ir_n - n0;
    ir_snap_save(n0);
    IrIns *tmp = malloc(sizeof(IrIns) * (size_t)cnt);
    if (!tmp) ir_bail();
    memcpy(tmp, &ir_a[n0], sizeof(IrIns) * (size_t)cnt);
    memmove(&ir_a[L - 1 + cnt], &ir_a[L - 1], sizeof(IrIns) * (size_t)(n0 - (L - 1)));
    memcpy(&ir_a[L - 1], tmp, sizeof(IrIns) * (size_t)cnt);
    free(tmp);
    return cnt;
}
static void ir_vec(void) {
    static int on = -1;
    ir_nvv = 0;
    if (on < 0) { const char *e = getenv("LPCC_NOVEC"); on = !(e && *e == '1') && !lpcc_novec; }
    if (!on) return;
    for (int jx = 0; jx < ir_n; jx++) if (ir_a[jx].op == IR_CJMP && ir_a[jx].lab >= 0) { int c = ir_vec_loop(jx); if (!c) c = ir_vec_nest(jx); jx += c; }
}
static int ir_rdxgate(void) { static int mx = -2, cn; if (mx == -2) { const char *e = getenv("LPCC_RDXMAX"); mx = e ? atoi(e) : -1; } return mx < 0 || cn++ < mx; }
static void ir_alloc(void) {
    int nv = ir_nv, n = ir_n;
    size_t sz = (size_t)(nv ? nv : 1) * sizeof(int);
    {   /* one zeroed block holds every per-vreg table (8-byte ones first, so each stays aligned) */
        size_t m = (size_t)(nv ? nv : 1);
        char *blk = calloc(m, 2 * sizeof(long) + 6 * sizeof(int) + 4);
        if (!blk) ir_bail();
        ir_ab = blk;
        ir_cv = (i64 *)blk; blk += m * sizeof(i64);
        ir_wt = (long *)blk; blk += m * sizeof(long);
        ir_s = (int *)blk; blk += m * sizeof(int);
        ir_e = (int *)blk; blk += m * sizeof(int);
        ir_loc = (int *)blk; blk += m * sizeof(int);
        ir_nd = (int *)blk; blk += m * sizeof(int);
        ir_ra = (int *)blk; blk += m * sizeof(int);
        ir_nu = (int *)blk; blk += m * sizeof(int);
        ir_imm = (unsigned char *)blk; blk += m;
        ir_need = (unsigned char *)blk; blk += m;
        ir_sv = (unsigned char *)blk; blk += m;
        ir_svs = (unsigned char *)blk;
    }
    ir_nsvl = 0;
    (void)sz;
    if (!ir_nu) ir_bail();
    for (int i = 0; i < n; i++) { ir_count_uses(&ir_a[i], ir_nu); if (ir_a[i].op == IR_CALL && ir_a[i].c >= 0) ir_nu[ir_a[i].c] += 2; }
    int *lpos = ir_lpos_new();
    int *icr = calloc((size_t)n + 2, sizeof(int));          /* indirect calls: prefix count */
    int *cross = calloc((size_t)n + 2, sizeof(int));        /* calls: prefix count */
    int *depth = calloc((size_t)n + 2, sizeof(int));
    long *ccw = calloc((size_t)n + 2, sizeof(long));         /* prefix sum of call weights (a call in a loop costs more) */
    if (!ir_s || !ir_e || !ir_loc || !ir_nd || !ir_cv || !ir_imm || !ir_need || !ir_wt || !lpos || !cross || !depth) ir_bail();
    for (int v = 0; v < nv; v++) { ir_s[v] = 1 << 30; ir_e[v] = -1; ir_loc[v] = -1; }
    int np = 0;
    (void)np;
    int *fdp = malloc(sizeof(int) * (size_t)(nv ? nv : 1));   /* first definition of each vreg */
    if (!fdp) ir_bail();
    for (int v = 0; v < nv; v++) fdp[v] = 1 << 30;
    for (int i = 0; i < n; i++) {
        IrIns *x = &ir_a[i];
        int p = i + 1, u[4], nu;
        ir_uses(x, u, &nu);
        for (int k = 0; k < nu; k++) ir_use(u[k], p);
        for (int k = 0; k < x->nargs; k++) ir_use(x->args[k], p);
        if (x->d >= 0) { ir_use(x->d, p); ir_nd[x->d]++; if (fdp[x->d] > p) fdp[x->d] = p; }
        if (x->op == IR_CALL && x->c >= 0) { ir_use(x->c, p); ir_nd[x->c]++; if (fdp[x->c] > p) fdp[x->c] = p; }
        if (x->op == IR_CONST && x->d >= 0) { ir_cv[x->d] = x->imm; }
        cross[p] = cross[p - 1] + (x->op == IR_CALL);
        icr[p] = icr[p - 1] + (x->op == IR_CALL && !x->sym);
    }
    /* parameters are live from the entry */
    for (int v = 0; v < nv; v++) if (v < ir_np) ir_s[v] = 0, ir_e[v] = ir_e[v] < 1 ? 1 : ir_e[v], ir_nd[v]++;   /* a dead parameter still owns its register while the others arrive */
    /* loops: a backward jump keeps everything that is live at its target alive until the jump */
    int nbk = 0, *bkL = malloc(sizeof(int) * (size_t)(n + 1)), *bkJ = malloc(sizeof(int) * (size_t)(n + 1));
    if (!bkL || !bkJ) ir_bail();
    for (int i = 0; i < n; i++) {                   /* the backward jumps: [L, J) is a loop */
        IrIns *x = &ir_a[i];
        if (x->op != IR_JMP && x->op != IR_CJMP) continue;
        int J = i + 1, L = IR_LP(lpos, x->lab) + 1;
        if (L > 0 && L <= J) { bkL[nbk] = L; bkJ[nbk++] = J; }
    }
    int minL = n + 2, maxL = -1;
    for (int q = 0; q < nbk; q++) { if (bkL[q] < minL) minL = bkL[q]; if (bkJ[q] > maxL) maxL = bkJ[q]; }
    if (nbk) for (int v = 0; v < nv; v++) {
        if (ir_e[v] < minL || ir_s[v] >= maxL) continue;     /* ends before the first loop or starts after the last one: no loop touches it */
        for (int again = 1; again; ) {
            again = 0;
            for (int q = 0; q < nbk; q++) {
                int carried = ir_s[v] < bkL[q] && ir_e[v] >= bkL[q];
                /* read before it is written in the code order (a rotated loop reads a value its condition defines): live around the back edge */
                if (!carried && v >= ir_np && ir_s[v] >= bkL[q] && ir_s[v] < bkJ[q] && fdp[v] > ir_s[v] && fdp[v] < (1 << 30)) { carried = 1; ir_s[v] = bkL[q]; }   /* it is live from the head of the loop to the first read as well */
                if (carried && ir_e[v] < bkJ[q]) { ir_e[v] = bkJ[q]; again = 1; }
            }
        }
    }
    for (int q = 0; q < nbk; q++) for (int p = bkL[q]; p <= bkJ[q]; p++) depth[p]++;
    free(bkL); free(bkJ); free(fdp);
    int *csn = calloc((size_t)nv + 1, sizeof(int)); i64 *csv = malloc(sizeof(i64) * (size_t)(nv + 1));        /* a register that only ever gets one constant */
    if (!csn || !csv) ir_bail();
    for (int i = 0; i < n; i++) {
        IrIns *x = &ir_a[i];
        if (x->op == IR_CONST && ir_fits(x->imm) && x->d >= ir_np) { if (!csn[x->d]) { csn[x->d] = 1; csv[x->d] = x->imm; } else if (csv[x->d] == x->imm) csn[x->d]++; if (csn[x->d] == ir_nd[x->d]) ir_imm[x->d] = 1; }
    }
    free(csn); free(csv);
    for (int i = 0; i < n; i++) {
        IrIns *x = &ir_a[i];
        int p = i + 1, u[4], nu;
        long w = 1L << 3 * (depth[p] > 4 ? 4 : depth[p]);
        ccw[p] = ccw[p - 1] + (x->op == IR_CALL ? w : 0);
        ir_uses(x, u, &nu);
        for (int k = 0; k < nu; k++) {
            ir_wt[u[k]] += w;
            if (!(ir_imm_slot(x, k) )) ir_need[u[k]] = 1;
        }
        for (int k = 0; k < x->nargs; k++) { ir_wt[x->args[k]] += w; int cl = x->args[x->nargs + k] & 15; if ((cl != 0 && cl != 2) || (vt_xm & 512)) ir_need[x->args[k]] = 1; }      /* a constant argument goes straight to its register */
        if (x->d >= 0) ir_wt[x->d] += w;
        if (x->op == IR_CALL && x->c >= 0) ir_wt[x->c] += w;
    }
    for (int i = 0; i < n; i++) {               /* floating constants can be memory operands: they give way to other values, and one with a single use outside a deeper loop needs no register */
        IrIns *x = &ir_a[i];
        if (x->op != IR_FCONST || ir_nd[x->d] != 1) continue;
        ir_cv[x->d] = x->imm;
        int d = depth[i + 1] > 4 ? 4 : depth[i + 1];
        long w = 1;
        while (d--) w *= 8;
        if (x->imm && ir_nu[x->d] == 1 && ir_wt[x->d] <= 2 * w) ir_ra[x->d] = -1;
        ir_wt[x->d] /= 4;
    }
    /* uses that need the value in a register were marked by ir_need above (the operand position decides) */
    /* linear scan */
    int *order = malloc(sizeof(int) * (size_t)(nv ? nv : 1)), no = 0;
    if (!order) ir_bail();
    {   /* counting sort by start (stable: ties keep the vreg order) */
        int *cnt = calloc((size_t)n + 2, sizeof(int)), *tmp = malloc(sizeof(int) * (size_t)(nv ? nv : 1));
        if (!cnt || !tmp) ir_bail();
        for (int v = 0; v < nv; v++) if (ir_e[v] >= 0 && !IR_IMM_OK(v)) { tmp[no++] = v; cnt[ir_s[v] + 1]++; }
        for (int p = 0; p <= n; p++) cnt[p + 1] += cnt[p];
        for (int q = 0; q < no; q++) order[cnt[ir_s[tmp[q]]]++] = tmp[q];
        free(cnt); free(tmp);
    }
    /* register hints: parameters and call arguments like the register they travel in, a copy likes the register of its source */
    int *hr = malloc(sz), *hc = malloc(sz);
    if (!hr || !hc) ir_bail();
    for (int v = 0; v < nv; v++) { hr[v] = -1; hc[v] = -1; }
    for (int q = 0; q < ir_npv; q++) if (ir_pvcls[q] == 0 && ir_pvidx[q] < 6) hr[ir_pvv[q]] = ARG_REGS[ir_pvidx[q]]; else if (ir_pvcls[q]) hr[ir_pvv[q]] = ir_pvidx[q];
    for (int i = 0; i < n; i++) {
        IrIns *x = &ir_a[i];
        if (((x->op == IR_BIN && x->sg != 2 && x->a >= 0) || x->op == IR_FBIN || x->op == IR_EXT || x->op == IR_SEL) && x->d >= 0) { int s = x->op == IR_SEL ? x->c : x->a; if (hc[x->d] < 0 && ir_fl[x->d] == ir_fl[s] && s != x->d) hc[x->d] = s; }
        if ((x->op == IR_MOV || x->op == IR_FMOV) && x->d >= 0 && x->a >= 0) { if (hc[x->d] < 0) hc[x->d] = x->a; if (hc[x->a] < 0) hc[x->a] = x->d; }
        if (x->op == IR_CALL) for (int k = 0; k < x->nargs; k++) { int ai = x->args[x->nargs + k]; if ((ai & 15) == 0 && ((ai >> 4) & 255) < 6 && hr[x->args[k]] < 0) hr[x->args[k]] = ARG_REGS[(ai >> 4) & 255]; else if ((ai & 15) == 1 && hr[x->args[k]] < 0) hr[x->args[k]] = (ai >> 4) & 255; }
    }
    /* short-lived temporaries: with 0..4 registers kept for them alone, the one that leaves the least spilled weight wins (a long-lived value cannot be split, so a round of unrolled code would otherwise spill every temporary) */
    int icsv = ir_csused, bestres = 0, nres_try = 1, *lsv = NULL, *lloc = NULL, icsbest = 0; long bestcost = -1;
    /* rdx is a scratch register of the emitter (division, mul, memcpy, calls, a spilled index); it is given out to values whose life holds none of those (rb counts them) and is checked against the spilled-index loads after the scan */
    int *rb = calloc((size_t)n + 2, sizeof(int)), allow_rdx = !ir_envb(2);
    if (!rb) ir_bail();
    for (int i = 0; i < n; i++) {
        IrIns *x = &ir_a[i];
        int bad = x->op == IR_CALL || x->op == IR_COPY || (x->op == IR_JTAB && !x->k) || (x->op == IR_RET && x->c >= 0) || (x->op == IR_BIN && (x->k == B_DIV || x->k == B_UDIV || x->k == B_MOD || x->k == B_UMOD || x->k == B_MULH || x->k == B_SMULH));
        rb[i + 1] = rb[i] + bad;
    }
    { static int m = -1; if (m < 0) { const char *e = getenv("LPCC_RA"); m = e ? atoi(e) : 1; } ir_rgon = m && rg_build(); }
    if (ir_rgon) rg_alloc(order, no, hr, depth);
    else { for (int pass = 0; pass < 2; pass++) {
    nres_try = 1; bestcost = -1;
    for (int res = 0; res < nres_try; res++) {
    unsigned resmask = 0;
    { int got = 0; for (int k = IR_NCL - 1; k >= 0 && got < res; k--) if (IR_CL[k] != 11) { resmask |= 1u << IR_CL[k]; got++; } }
    for (int v = 0; v < nv; v++) { ir_loc[v] = -1; ir_sv[v] = 0; }
    ir_csused = icsv;
    int act[24], na = 0;
    for (int oi = 0; oi < no; oi++) {
        int v = order[oi];
        for (int k = 0; k < na; ) if (ir_e[act[k]] <= ir_s[v]) act[k] = act[--na]; else k++;
        int crosses = cross[ir_e[v] > n ? n : ir_e[v] - 1 < 0 ? 0 : ir_e[v] - 1] - cross[ir_s[v]] > 0;
        /* a call at a position strictly between start and end: calls at pos p are counted in cross[p] */
        crosses = cross[ir_e[v] - 1] - cross[ir_s[v]] > 0;
        unsigned busy = 0;
        int fl = ir_fl[v];
        int shortv = !fl && !crosses && ir_e[v] - ir_s[v] <= 16;
        int rdxok = allow_rdx && pass == 0 && ir_rdxgate() && !fl && !crosses && ir_s[v] >= 0 && rb[ir_e[v] > n ? n : ir_e[v]] - rb[ir_s[v] > 0 ? ir_s[v] - 1 : 0] == 0;
        if (!shortv) busy |= resmask;
        for (int k = 0; k < na; k++) if (ir_fl[act[k]] == fl) busy |= 1u << ir_loc[act[k]];
        if (!fl && icr[ir_e[v] > n + 1 ? n + 1 : ir_e[v]] - icr[ir_s[v] > 0 ? ir_s[v] - 1 : 0] > 0) busy |= 1u << 11;
        int pick = -1;
        if (fl) {
            if (ir_ra[v]) continue;                                  /* a constant that is better read from memory */
            if (!crosses && hr[v] >= 3 && !(busy >> hr[v] & 1)) pick = hr[v];
            if (!crosses && pick < 0 && hc[v] >= 0 && ir_loc[hc[v]] >= 0 && ir_fl[hc[v]] && !(busy >> ir_loc[hc[v]] & 1)) pick = ir_loc[hc[v]];
            if (!crosses) for (int x = 3; x < 16 && pick < 0; x++) if (!(busy >> x & 1)) pick = x;
            if (pick < 0 && !crosses) {
                int victim = -1;
                for (int k = 0; k < na; k++) if (ir_fl[act[k]] && (victim < 0 || ir_wt[act[k]] < ir_wt[act[victim]])) victim = k;
                if (victim >= 0 && ir_wt[act[victim]] < ir_wt[v]) { pick = ir_loc[act[victim]]; ir_loc[act[victim]] = -1; act[victim] = act[--na]; }
            }
            if (pick >= 0) { ir_loc[v] = pick; act[na++] = v; }
            continue;
        }
        if (!crosses && hr[v] >= 0 && !(busy >> hr[v] & 1)) for (int k = 0; k < IR_NCL; k++) if (IR_CL[k] == hr[v]) pick = hr[v];
        if (pick < 0 && rdxok && hr[v] == RDX && !(busy >> RDX & 1)) pick = RDX;
        if (pick < 0 && hc[v] >= 0 && ir_loc[hc[v]] >= 0 && !ir_fl[hc[v]] && !(busy >> ir_loc[hc[v]] & 1) && ir_loc[hc[v]] != 11) {
            int r = ir_loc[hc[v]];
            if ((crosses ? IR_ISCS(r) : 1) && (r != RDX || rdxok)) pick = r;      /* the hint must not get around rdx's test */
        }
        if (!crosses) for (int k = 0; k < IR_NCL && pick < 0; k++) if (!(busy >> IR_CL[k] & 1)) pick = IR_CL[k];
        if (pick < 0 && rdxok && !(busy >> RDX & 1)) pick = RDX;
        for (int k = 0; k < (ir_nofp ? 6 : 5) && pick < 0; k++) if (!(busy >> IR_CS[k] & 1)) pick = IR_CS[k];
        if (pick < 0) {
            int victim = -1;
            for (int k = 0; k < na; k++) {
                if (ir_fl[act[k]]) continue;
                int r = ir_loc[act[k]];
                int cs = IR_ISCS(r);
                if (crosses && !cs) continue;
                if (r == 11 && (busy >> 11 & 1)) continue;
                if (!shortv && (resmask >> r & 1)) continue;
                if (r == RDX && !rdxok) continue;
                if (victim < 0 || ir_wt[act[k]] < ir_wt[act[victim]]) victim = k;
            }
            if (victim >= 0 && ir_wt[act[victim]] < ir_wt[v]) {
                pick = ir_loc[act[victim]];
                ir_loc[act[victim]] = -1; ir_sv[act[victim]] = 0;
                act[victim] = act[--na];
            }
        }
        if (pick < 0 && crosses && !ir_envb(3)) {          /* no callee-saved register: a caller-saved one, saved around the calls, when that beats living in memory */
            long cost = 2 * (ccw[ir_e[v] - 1] - ccw[ir_s[v]]);
            { static int K = -1; if (K < 0) { const char *e = getenv("LPCC_SVK"); K = e ? atoi(e) : 1; } cost *= K; }
            static int LIM = -1; if (LIM < 0) { const char *e = getenv("LPCC_SVN"); LIM = e ? atoi(e) : 1; }
            int nsa = 0; for (int k = 0; k < na; k++) nsa += ir_sv[act[k]];
            if (ir_wt[v] > cost && nsa < LIM) for (int k = 0; k < IR_NCL && pick < 0; k++) if (!(busy >> IR_CL[k] & 1)) { pick = IR_CL[k]; ir_sv[v] = 1; }
        }
        if (pick >= 0) { ir_loc[v] = pick; act[na++] = v; if (IR_ISCS(pick)) ir_csused |= 1 << pick; }
    }
    {   /* the cost of this try: weight left in memory */
        long cost = 0; int shsp = 0;
        for (int q = 0; q < no; q++) { int v = order[q]; if (ir_loc[v] < 0 && !ir_fl[v]) { cost += ir_wt[v]; if (ir_e[v] - ir_s[v] <= 16) shsp = 1; } }
        if (bestcost < 0 || cost < bestcost) {
            if (!lloc) { lloc = malloc(sz); lsv = malloc(sz); }
            if (!lloc || !lsv) ir_bail();
            memcpy(lloc, ir_loc, sz); for (int v = 0; v < nv; v++) lsv[v] = ir_sv[v]; icsbest = ir_csused; bestcost = cost; bestres = res;
        }
        if (res == 0 && shsp && !ir_envb(4)) nres_try = 5;
    }
    }
    (void)bestres;
    memcpy(ir_loc, lloc, sz); for (int v = 0; v < nv; v++) ir_sv[v] = (unsigned char)lsv[v]; ir_csused = icsbest;
    {   /* a value in rdx must not be live where a spilled index is loaded into rdx */
        int conflict = 0;
        if (pass == 0 && allow_rdx) {
            int *sp = calloc((size_t)n + 2, sizeof(int));
            if (!sp) ir_bail();
            for (int i = 0; i < n; i++) {
                IrIns *x = &ir_a[i];
                int ix = (x->op == IR_LOAD || x->op == IR_STORE || x->op == IR_FLOAD || x->op == IR_FSTORE || x->op == IR_RMW || ((x->op == IR_FBIN || x->op == IR_BIN || x->op == IR_CJMP || x->op == IR_SETCC) && x->sg == 1)) && x->c >= 0 && ir_loc[x->c] < 0;
                sp[i + 1] = sp[i] + ix;
            }
            for (int v = 0; v < nv && !conflict; v++) if (ir_loc[v] == RDX && sp[ir_e[v] > n ? n : ir_e[v]] - sp[ir_s[v] > 0 ? ir_s[v] - 1 : 0] > 0) conflict = 1;
            free(sp);
        }
        if (!conflict) break;
    }
    }
    }
    free(rb);
    free(lloc); free(lsv);
    free(order); free(icr); free(ccw); free(lpos); free(cross); free(depth); free(hr); free(hc);
    ir_sl = malloc(sz);
    if (!ir_sl) ir_bail();
    ir_nsl = 1;
    for (int v = 0; v < nv; v++) if (ir_imm[v] && ir_need[v] && ir_loc[v] < 0) ir_need[v] = 0;     /* a spilled constant is rematerialised at each use instead of stored */
    for (int i = 0; i < n; i++) { IrIns *x = &ir_a[i]; if (x->op == IR_ADDRSLOT && x->d >= 0 && ir_nd[x->d] == 1 && ir_loc[x->d] < 0 && !ir_imm[x->d]) ir_ra[x->d] = (int)x->imm + 1; }
    for (int i = 0; i < n; i++) { IrIns *x = &ir_a[i]; if (x->op == IR_FCONST && x->d >= 0 && ir_nd[x->d] == 1 && ir_loc[x->d] < 0) ir_ra[x->d] = -1; }
    ir_svl = malloc(sz);
    if (!ir_svl) ir_bail();
    for (int v = 0; v < nv; v++) if (ir_sv[v] && ir_loc[v] >= 0) ir_svl[ir_nsvl++] = v; else ir_sv[v] = 0;
    for (int v = 0; v < nv; v++) ir_sl[v] = ((ir_loc[v] < 0 && ir_e[v] >= 0 && !IR_IMM_OK(v) && !ir_ra[v]) || ir_sv[v]) ? -8 * ir_nsl++ : 0;
}
static void ir_free(void) {
    free(ir_sl); ir_sl = NULL;
    free(ir_ab); ir_ab = NULL; free(ir_svl); ir_svl = NULL; ir_nu = NULL;
    ir_s = ir_e = ir_loc = ir_nd = NULL; ir_cv = NULL; ir_imm = ir_need = NULL; ir_ra = NULL; ir_sv = NULL; ir_svs = NULL; ir_wt = NULL;
}

/* ---- emission ---- */

static int ir_slot(int v) { return ir_sl[v]; }
/* a spilled result that was just stored from rax and is read by the very next code: take it from rax, not back through the store (a store-to-load forward costs ~5 cycles on a dependency chain) */
static int ir_fw_v = -1, ir_fw_pos = -1, ir_fw_st = -1;
static int getenv_nodse(void);
/* ir_skipn: see lpcc_opt.inc */
static int ir_zf_pos = -1, ir_zf_v, ir_zf_w;     /* the last operation set the zero flag for this value */
static int ir_cf_pos = -1, ir_cf_d, ir_cf_a, ir_cf_b, ir_cf_w;
static void ir_ldv(int r, int v) {
    if (v == ir_fw_v && clen == ir_fw_pos && !ir_ra[v]) {
        if (ir_nu[v] == 1 && ir_fw_st >= 0 && !getenv_nodse()) { clen = ir_fw_st; ir_fw_v = -1; ir_fw_st = -1; }      /* its only reader takes it from rax: the store is dead */
        if (r != RAX) i_mov_rr(r, RAX);
        return;
    }
    if (ir_ra[v]) i_lea(r, IR_SB, ir_so(ir_slots[ir_ra[v] - 1].off)); else i_ld(r, IR_SB, ir_so(ir_slot(v)), LD_Q); }
static void ir_stv(int v, int r) { i_st(IR_SB, ir_so(ir_slot(v)), r, 8); }
static int ir_src(int v, int scratch) {         /* a register that holds v */
    if (ir_loc[v] >= 0) return ir_loc[v];
    if (ir_imm[v] && !ir_need[v]) { i_mov_ri(scratch, ir_cv[v]); return scratch; }
    ir_ldv(scratch, v);
    return scratch;
}
static void ir_to(int r, int v) {               /* r = v */
    if (ir_loc[v] >= 0) { if (ir_loc[v] != r) i_mov_rr(r, ir_loc[v]); return; }
    if (ir_imm[v] && !ir_need[v]) { i_mov_ri(r, ir_cv[v]); return; }
    ir_ldv(r, v);
}
static int getenv_nodse(void) { static int v = -1; if (v < 0) v = getenv("LPCC_NODSE") != NULL; return v; }
static int getenv_nofw(void) { static int v = -1; if (v < 0) v = getenv("LPCC_NOFW") != NULL; return v; }
static int getenv_nomem(void) { static int v = -1; if (v < 0) v = getenv("LPCC_NOMEM") != NULL; return v; }
static int ir_inmem(int v) { return ir_loc[v] < 0 && !IR_IMM_OK(v) && !ir_ra[v] && !getenv_nomem() && !(v == ir_fw_v && clen == ir_fw_pos && ir_nu[v] == 1 && !getenv_nodse()); }
static void ir_alu(int w, int op, int d, int sr) { rr(w == 64, ALU_OPS[op], sr, d); }
static void ir_alu_ri(int w, int op, int r, i64 imm) {
    rexop(w == 64, 0, r, 0);
    if (imm >= -128 && imm <= 127) { B(0x83); B(0xC0 | (ALU_EXT[op] << 3) | (r & 7)); B((int)(imm & 255)); }
    else { B(0x81); B(0xC0 | (ALU_EXT[op] << 3) | (r & 7)); B4(imm); }
}
static void ir_sh_ri(int w, int kind, int r, int n) { rexop(w == 64, 0, r, 0); B(0xC1); B(0xC0 | (kind << 3) | (r & 7)); B(n); }
static void ir_sh_cl(int w, int kind, int r) { rexop(w == 64, 0, r, 0); B(0xD3); B(0xC0 | (kind << 3) | (r & 7)); }
static void ir_un(int w, int kind, int r) { rexop(w == 64, 0, r, 0); B(0xF7); B(0xC0 | (kind << 3) | (r & 7)); }
static void ir_fx(int pre, int op, int reg, int rm) {
    if (pre) B(pre);
    int rex = (reg >= 8 ? 4 : 0) | (rm >= 8 ? 1 : 0);
    if (rex) B(0x40 | rex);
    B(0x0F); B(op); B(0xC0 | ((reg & 7) << 3) | (rm & 7));
}
/* a floating constant without a register is read from the data section where it is used */
static Id *ir_fcl(i64 v) {
    char nm[40];
    int n = snprintf(nm, sizeof nm, "fc_%llx", (unsigned long long)v);
    Id *l = intern(nm, n);
    if (!l->ltype) { dlabel(l, 8); dput(dlen, v, 8); dext(dlen + 8); l->lstatic = 1; }
    return l;
}
static void ir_fmem(int pre, int op, int x, int v) {        /* op x, [the memory v lives in] */
    if (pre) B(pre);
    if (ir_ra[v]) { m_sym = ir_fcl(ir_cv[v]); rm_mem(0, op, x, RAX, 0); m_sym = 0; }
    else rm_mem(0, op, x, IR_SB, ir_so(ir_slot(v)));
}
static int ir_fsrc(int v, int sc) {
    if (ir_loc[v] >= 0) return ir_loc[v];
    if (ir_ra[v]) { if (ir_cv[v]) ir_fmem(0xF2, 0x0F10, sc, v); else ir_fx(0, 0x57, sc, sc); return sc; }
    B(0xF2); rm_mem(0, 0x0F10, sc, IR_SB, ir_so(ir_slot(v)));
    return sc;
}
static void ir_fto(int x, int v) {
    if (ir_loc[v] >= 0) { if (ir_loc[v] != x) ir_fx(0, 0x28, x, ir_loc[v]); }
    else if (ir_ra[v]) (void)ir_fsrc(v, x);
    else { B(0xF2); rm_mem(0, 0x0F10, x, IR_SB, ir_so(ir_slot(v))); }
}
static int ir_fdst(int v) { return ir_loc[v] >= 0 ? ir_loc[v] : 0; }
static void ir_ffin(int v, int x) { if (ir_loc[v] < 0) { B(0xF2); rm_mem(0, 0x0F11, x, IR_SB, ir_so(ir_slot(v))); } }
static int ir_base(IrIns *i, int scratch, i64 *disp) {
    if (i->sym && i->op != IR_ADDRSYM) return RAX;
    if (i->lab) { *disp += ir_so(ir_slots[i->lab - 1].off); return IR_SB; }
    return ir_src(i->a, scratch);
}
static int ir_dst(int v) { return ir_loc[v] >= 0 ? ir_loc[v] : RAX; }
static void ir_fin(int v, int r) { if (ir_loc[v] < 0 && !ir_ra[v]) { int st = clen; ir_stv(v, r); if (r == RAX && !getenv_nofw()) { ir_fw_v = v; ir_fw_pos = clen; ir_fw_st = st; } } }
static void ir_ext_rr(int bits, int un, int d, int s) {
    if (bits == 8) { B(0x40 | (un ? 0 : 8) | (d >= 8 ? 4 : 0) | (s >= 8 ? 1 : 0)); B(0x0F); B(un ? 0xB6 : 0xBE); B(0xC0 | ((d & 7) << 3) | (s & 7)); }
    else if (bits == 16) rr(!un, un ? 0x0FB7 : 0x0FBF, d, s);
    else if (un) rr(0, 0x89, s, d);
    else rr(1, 0x63, d, s);
}
/* parallel move: dst[i] and src[i] are virtual registers (>= 0) or physical registers (-2 - r) */
static void ir_ploc(int x, int *r, int *off) {
    if (x <= -2) { *r = -2 - x; *off = 0; }
    else if (ir_loc[x] >= 0) { *r = ir_loc[x]; *off = 0; }
    else { *r = -1; *off = ir_slot(x); }
}
static void ir_pmove(int n, const int *dst, const int *src) {
    int dr[8], doff[8], sr[8], soff[8], imv[8], pend[8], np = 0, rav[8];
    for (int i = 0; i < n; i++) {
        ir_ploc(dst[i], &dr[i], &doff[i]); ir_ploc(src[i], &sr[i], &soff[i]);
        imv[i] = src[i] >= 0 && ir_imm[src[i]] && !ir_need[src[i]];
        rav[i] = src[i] >= 0 && ir_loc[src[i]] < 0 ? ir_ra[src[i]] : 0;
        if (!imv[i] && sr[i] >= 0 && sr[i] == dr[i]) continue;      /* already in place */
        if (!imv[i] && !rav[i] && sr[i] < 0 && dr[i] < 0 && soff[i] == doff[i]) continue;
        if (dr[i] < 0) {                                            /* stores read registers only: they go first */
            int r = sr[i];
            if (imv[i]) { i_mov_ri(RAX, ir_cv[src[i]]); r = RAX; }
            else if (r < 0) { if (rav[i]) i_lea(RAX, IR_SB, ir_so(ir_slots[rav[i] - 1].off)); else i_ld(RAX, IR_SB, ir_so(soff[i]), LD_Q); r = RAX; }
            i_st(IR_SB, ir_so(doff[i]), r, 8);
        } else pend[np++] = i;
    }
    while (np) {
        int done = -1;
        for (int k = 0; k < np && done < 0; k++) {
            int i = pend[k], blocked = 0;
            for (int m = 0; m < np; m++) if (m != k && !imv[pend[m]] && sr[pend[m]] == dr[i]) blocked = 1;
            if (!blocked) done = k;
        }
        if (done < 0) {                                             /* a cycle: park one destination's old value in rax */
            int i = pend[0];
            i_mov_rr(RAX, dr[i]);
            for (int m = 0; m < np; m++) if (!imv[pend[m]] && sr[pend[m]] == dr[i]) sr[pend[m]] = RAX;
            done = 0;
        }
        int i = pend[done];
        if (imv[i]) { if (ir_cv[src[i]]) i_mov_ri(dr[i], ir_cv[src[i]]); else rr(0, 0x31, dr[i], dr[i]); }
        else if (sr[i] >= 0) i_mov_rr(dr[i], sr[i]);
        else if (rav[i]) i_lea(dr[i], IR_SB, ir_so(ir_slots[rav[i] - 1].off));
        else i_ld(dr[i], IR_SB, ir_so(soff[i]), LD_Q);
        pend[done] = pend[--np];
    }
}
static void ir_fpmove(int n, int *dst, int *src) {        /* parallel move between xmm registers */
    for (int left = n; left;) {
        int did = 0;
        for (int i = 0; i < n; i++) {
            if (dst[i] < 0) continue;
            int busy = 0;
            if (dst[i] != src[i]) for (int j = 0; j < n; j++) if (j != i && dst[j] >= 0 && src[j] == dst[i]) busy = 1;
            if (busy) continue;
            if (dst[i] != src[i]) ir_fx(0, 0x28, dst[i], src[i]);
            dst[i] = -1; left--; did = 1;
        }
        if (did || !left) continue;
        for (int i = 0; i < n; i++) if (dst[i] >= 0) {               /* a cycle: exchange with three xors */
            int a = dst[i], b = src[i];
            ir_fx(0, 0x57, a, b); ir_fx(0, 0x57, b, a); ir_fx(0, 0x57, a, b);
            for (int j = 0; j < n; j++) if (dst[j] >= 0) { if (src[j] == a) src[j] = b; else if (src[j] == b) src[j] = a; }
            break;
        }
    }
}
static void ir_ecmp(IrIns *i) {                 /* the compare of a CJMP, SETCC or SEL */
    if (i->w <= 1) {
        int xa = ir_fsrc(i->a, 0);
        if (ir_loc[i->b] < 0 && !(ir_ra[i->b] && !ir_cv[i->b])) ir_fmem(i->w == 0 ? 0x66 : 0, 0x0F2E, xa, i->b);
        else {
            int xb = ir_fsrc(i->b, 1);
            if (i->w == 0) B(0x66);
            rr(0, 0x0F2E, xa, xb);
        }
        return;
    }
    if (i->sg == 1) {                           /* cmp [m], x */
        i64 dp = i->imm;
        int b = i->b, ra = RAX, im = ir_imm[b] && ir_fits(ir_cv[b]), rb, slot = i->ntab >> 4;
        if (slot) { dp += ir_so(ir_slots[slot - 1].off); ra = IR_SB; } else if (i->a >= 0) ra = ir_src(i->a, RAX);
        rb = im ? 0 : ir_src(b, RCX);
        if (i->c >= 0) { m_idx = ir_src(i->c, RDX); m_sc = 1 << (i->ntab & 15); }
        m_sym = i->sym;
        if (im) {
            i64 iv = ir_cv[b];
            int s8 = iv >= -128 && iv <= 127;
            m_tail = s8 ? 1 : 4;
            rm_mem(i->w == 64, i->w == 8 ? 0x80 : s8 ? 0x83 : 0x81, 7, ra, dp);
            m_tail = 0;
            if (s8) B((int)(iv & 255)); else B4(iv);
        } else rm_mem(i->w == 64, 0x39, rb, ra, dp);
        m_idx = -1; m_sc = 1; m_sym = 0;
        return;
    }
    if (i->sg == 2) {                           /* test a, b */
        int a = i->a, b = i->b;
        if (ir_imm[a]) { int t = a; a = b; b = t; }
        if (ir_imm[b] && ir_fits(ir_cv[b])) {
            i64 iv = ir_cv[b];
            int ra = ir_src(a, RAX), by = iv >= 0 && iv < 128;
            if (by) { if (ra >= 4) B(0x40 | (ra >= 8 ? 1 : 0)); B(0xF6); B(0xC0 | (ra & 7)); B((int)iv); }
            else { rexop(i->w == 64, 0, ra, 0); B(0xF7); B(0xC0 | (ra & 7)); B4(iv); }
        } else { int ra = ir_src(a, RAX); rr(i->w == 64, 0x85, ir_src(b, RCX), ra); }
        return;
    }
    if (ir_imm[i->b] && ir_cv[i->b] == 0 && clen == ir_zf_pos && i->a == ir_zf_v && i->w == ir_zf_w && ir_loc[i->a] >= 0 && (i->cc == CC_E || i->cc == CC_NE)) return;     /* the flags of the operation that made it */
    if (ir_inmem(i->a) && ir_imm[i->b] && ir_fits(ir_cv[i->b])) {         /* cmp [slot], imm */
        i64 iv = ir_cv[i->b];
        if (iv >= -128 && iv <= 127) { rm_mem(i->w == 64, 0x83, 7, IR_SB, ir_so(ir_slot(i->a))); B((int)(iv & 255)); }
        else { rm_mem(i->w == 64, 0x81, 7, IR_SB, ir_so(ir_slot(i->a))); B4(iv); }
    } else if (ir_inmem(i->a) && !IR_IMM_OK(i->b)) { int rb = ir_src(i->b, RCX); rm_mem(i->w == 64, 0x39, rb, IR_SB, ir_so(ir_slot(i->a))); }
    else {
        int ra = ir_src(i->a, RAX);
        if (ir_imm[i->b] && ir_cv[i->b] == 0) { rr(i->w == 64, 0x85, ra, ra); }
        else if (ir_imm[i->b] && ir_fits(ir_cv[i->b])) ir_alu_ri(i->w, A_CMP, ra, ir_cv[i->b]);
        else if (ir_inmem(i->b)) rm_mem(i->w == 64, 0x3B, ra, IR_SB, ir_so(ir_slot(i->b)));
        else ir_alu(i->w, A_CMP, ra, ir_src(i->b, RCX));
    }
}
static int ir_dispi;                        /* the indirect jump, when it is alone in its block */
static int ir_tlok, ir_nosave, ir_lretu;       /* tail calls may leave the frame; the prologue has not run yet; somebody jumps to the common epilogue */
/* a call followed by a return of its result: 1 the result need not move, 2 a jump will do */
static void ir_movi(int r, i64 v) { if (v) i_mov_ri(r, v); else rr(0, 0x31, r, r); }       /* r = v where no flags are waiting */
static int ir_istail(int k) {
    if (k + 1 >= ir_n || ir_a[k + 1].op != IR_RET) return 0;
    IrIns *c = &ir_a[k], *r = &ir_a[k + 1];
    if (r->a >= 0 && (r->a != c->d || r->c != c->c)) return 0;
    return ir_tlok && c->imm == 0 ? 2 : r->a >= 0;
}
static void ir_epi(void) {
    if (ir_frameless || ir_nosave) return;
    int sv = ir_nsl;
    if (ir_nofp) {
        int sd = sdepth;
        if (ir_FS) i_alu_ri(A_ADD, RSP, ir_FS);
        for (int r = 15; r >= 0; r--) if (ir_csused >> r & 1) i_pop(r);
        sdepth = sd;
    } else {
        for (int r = 0; r < 16; r++) if (ir_csused >> r & 1) i_ld(r, IR_SB, ir_so(-8 * sv++), LD_Q);
         i_mov_rr(RSP, RBP); i_pop(RBP); }
}
static void ir_retn(int lret, int last) {
    if (last) { ir_lretu = 1; return; }                 /* it falls into the common one */
    int nc = 0;
    for (int r = 0; r < 16; r++) nc += ir_csused >> r & 1;
    if (nc > 3 && !ir_nosave && !ir_frameless) { ir_lretu = 1; i_jmp(lret); return; }
    ir_epi();
    i_ret();
}
static void ir_emit(IrIns *i, int lret, int last) {
    if (ir_nsvl) {                                  /* a redefinition makes the saved copy stale; a label is a join point */
        if (i->op == IR_LABEL) { for (int q = 0; q < ir_nsvl; q++) ir_svs[ir_svl[q]] = 0; }
        else { if (i->d >= 0) ir_svs[i->d] = 0; if (i->op == IR_CALL && i->c >= 0) ir_svs[i->c] = 0; }
    }
    switch (i->op) {
    case IR_CONST: {
        if (IR_IMM_OK(i->d)) break;
        int rd = ir_dst(i->d);
        if (ir_loc[i->d] < 0 && !ir_ra[i->d] && ir_fits(i->imm)) { rm_mem(1, 0xC7, 0, IR_SB, ir_so(ir_slot(i->d))); B4(i->imm); break; }      /* straight into its stack slot */
        ir_movi(rd, i->imm); ir_fin(i->d, rd);
        break;
    }
    case IR_MOV: {
        if (ir_loc[i->d] < 0 && ir_loc[i->a] >= 0) { ir_stv(i->d, ir_loc[i->a]); break; }
        int rd = ir_dst(i->d);
        ir_to(rd, i->a); ir_fin(i->d, rd);
        break;
    }
    case IR_SEL: {                                      /* if (a cc b) d = c */
        ir_ecmp(i);
        int rd = ir_dst(i->d);
        if (ir_loc[i->d] < 0) ir_to(RAX, i->d);
        if (ir_inmem(i->c)) rm_mem(1, 0x0F40 + i->cc, rd, IR_SB, ir_so(ir_slot(i->c)));
        else rr(1, 0x0F40 + i->cc, rd, ir_src(i->c, RCX));
        if (ir_loc[i->d] < 0) ir_stv(i->d, RAX);
        break;
    }
    case IR_RMW: {
        i64 dp = i->imm;
        int k = i->k, op = k == B_ADD ? A_ADD : k == B_SUB ? A_SUB : k == B_AND ? A_AND : k == B_OR ? A_OR : A_XOR, b = i->b, w = i->w;
        int ra = ir_base(i, RAX, &dp), im = IR_IMM_OK(b), rb = im ? 0 : ir_src(b, RCX);
        i64 iv = im ? ir_cv[b] : 0;
        if (i->c >= 0) { m_idx = ir_src(i->c, RDX); m_sc = 1 << i->cc; }
        m_sym = i->sym;
        if (im) { int s8 = iv >= -128 && iv <= 127; m_tail = s8 ? 1 : 4; rm_mem(w == 64, s8 ? 0x83 : 0x81, ALU_EXT[op], ra, dp); m_tail = 0; if (s8) B((int)(iv & 255)); else B4(iv); }
        else rm_mem(w == 64, ALU_OPS[op], rb, ra, dp);
        m_idx = -1; m_sc = 1; m_sym = 0;
        break;
    }
    case IR_BIN: {
        int k = i->k, a = i->a, b = i->b, w = i->w;
        if (i->sg == 1) {                               /* a memory operand */
            int op = k == B_ADD ? A_ADD : k == B_SUB ? A_SUB : k == B_AND ? A_AND : k == B_OR ? A_OR : A_XOR;
            i64 dp = i->imm;
            int real = ir_dst(i->d), rd = real, rb = RAX, rc = -1;
            if (i->lab) { dp += ir_so(ir_slots[i->lab - 1].off); rb = IR_SB; } else if (b >= 0) rb = ir_src(b, RCX);
            if (i->c >= 0) rc = ir_src(i->c, RDX);
            if ((b >= 0 && rb == rd && !i->lab) || rc == rd) rd = RAX;
            ir_to(rd, a);
            if (rc >= 0) { m_idx = rc; m_sc = 1 << i->cc; }
            m_sym = i->sym;
            rm_mem(w == 64, k == B_MUL ? 0x0FAF : ALU_OPS[op] + 2, rd, rb, dp);
            m_idx = -1; m_sc = 1; m_sym = 0;
            if (rd != real) i_mov_rr(real, rd);
            ir_fin(i->d, real);
            break;
        }
        int immb = IR_IMM_OK(b) || (ir_imm[b] && k <= B_SAR && k != B_DIV);
        if (a == i->d && ir_loc[a] < 0 && !ir_ra[a] && !(w == 32 && ir_zxrel) && (k == B_ADD || k == B_SUB || k == B_AND || k == B_OR || k == B_XOR) && !getenv_nomem() && (IR_IMM_OK(b) || ir_loc[b] >= 0)) {
            int op = k == B_ADD ? A_ADD : k == B_SUB ? A_SUB : k == B_AND ? A_AND : k == B_OR ? A_OR : A_XOR;      /* x op= y on a spilled x: one read-modify-write instruction */
            if (IR_IMM_OK(b)) {
                i64 iv = ir_cv[b];
                if (iv >= -128 && iv <= 127) { rm_mem(w == 64, 0x83, ALU_EXT[op], IR_SB, ir_so(ir_slot(a))); B((int)(iv & 255)); }
                else { rm_mem(w == 64, 0x81, ALU_EXT[op], IR_SB, ir_so(ir_slot(a))); B4(iv); }
            } else rm_mem(w == 64, ALU_OPS[op], ir_loc[b], IR_SB, ir_so(ir_slot(a)));
            break;
        }
        int real = ir_dst(i->d), rd = real;
        if (k == B_ROL) {                               /* rotate left by a constant (or by cl) */
            if (immb || ir_imm[b]) { ir_to(real, a); ir_sh_ri(w, 0, real, (int)(ir_cv[b] & (w - 1))); }
            else { ir_to(RCX, b); ir_to(real, a); ir_sh_cl(w, 0, real); }
            ir_fin(i->d, real);
            break;
        }
        if (k == B_MULH || k == B_SMULH) {              /* rdx:rax = rax * operand */
            if (ir_loc[a] < 0 && ir_loc[b] >= 0) { int t = a; a = b; b = t; }
            ir_to(RAX, a);
            int rb = ir_src(b, RCX);
            ir_un(64, k == B_MULH ? 4 : 5, rb); i_mov_rr(real, RDX); ir_fin(i->d, real);
            break;
        }
        if (k == B_DIV || k == B_UDIV || k == B_MOD || k == B_UMOD) {
            int sh = -1;
            if (ir_imm[b] && ir_cv[b] > 0 && (ir_cv[b] & (ir_cv[b] - 1)) == 0) { sh = 0; while ((1LL << sh) < ir_cv[b]) sh++; }
            if (sh >= 0 && (k == B_UDIV || k == B_UMOD)) {
                ir_to(real, a);
                if (k == B_UDIV) { if (sh) ir_sh_ri(w, S_SHR, real, sh); else if (w == 32) rr(0, 0x89, real, real); }    /* by 1: a 32-bit result still has a clear upper half */
                else ir_alu_ri(w, A_AND, real, ir_cv[b] - 1);
                ir_fin(i->d, real);
                break;
            }
            if (sh >= 1 && k == B_DIV) {
                ir_to(RAX, a);
                i_mov_rr(RCX, RAX);
                ir_sh_ri(w, S_SAR, RCX, w - 1);
                ir_sh_ri(w, S_SHR, RCX, w - sh);
                ir_alu(w, A_ADD, RAX, RCX);
                ir_sh_ri(w, S_SAR, RAX, sh);
                i_mov_rr(real, RAX);
                ir_fin(i->d, real);
                break;
            }
            int rb = ir_loc[b] >= 0 && ir_loc[b] != RAX && ir_loc[b] != RDX ? ir_loc[b] : RCX, rq = (k == B_MOD || k == B_UMOD) ? RDX : RAX;
            ir_to(RAX, a);
            if (rb == RCX) ir_to(RCX, b);
            if (k == B_DIV || k == B_MOD) { if (w == 64) i_cqo(); else B(0x99); ir_un(w, U_IDIV, rb); }
            else { B(0x31); B(0xD2); ir_un(w, U_DIV, rb); }
            if (real != rq) i_mov_rr(real, rq);
            ir_fin(i->d, real);
            break;
        }
        if (k == B_SHL || k == B_SHR || k == B_SAR) {
            int kind = k == B_SHL ? S_SHL : k == B_SHR ? S_SHR : S_SAR;
            if (immb) { ir_to(real, a); ir_sh_ri(w, kind, real, (int)(ir_cv[b] & (w - 1))); }
            else { ir_to(RCX, b); ir_to(real, a); ir_sh_cl(w, kind, real); }
            ir_fin(i->d, real);
            break;
        }
        if (k == B_MUL && immb && ir_cv[b] >= 2 && (ir_cv[b] & (ir_cv[b] - 1)) == 0) {
            int sh = 0; while ((1LL << sh) < ir_cv[b]) sh++;
            ir_to(real, a); ir_sh_ri(w, S_SHL, real, sh);
            ir_fin(i->d, real);
            break;
        }
        if (k == B_MUL && immb) {
            int ra = ir_src(a, RAX);
            rr(w == 64, 0x69, real, ra); B4(ir_cv[b]);
            ir_fin(i->d, real);
            break;
        }
        if (k == B_ADD && ir_loc[a] >= 0 && ir_loc[a] != rd && (immb ? ir_cv[b] >= -2147483647LL && ir_cv[b] <= 2147483647LL : (ir_loc[b] >= 0 && ir_loc[b] != rd))) {
            if (w == 32) { if (!immb) { m_idx = ir_loc[b]; m_sc = 1; } rm_mem(0, 0x8D, rd, ir_loc[a], immb ? ir_cv[b] : 0); m_idx = -1; m_sc = 1; }
            else if (immb) i_lea(rd, ir_loc[a], ir_cv[b]); else i_lea_sib(rd, ir_loc[a], ir_loc[b], 1);
            if (rd != real) i_mov_rr(real, rd);
            ir_fin(i->d, real);
            break;
        }
        int comm = k != B_SUB;
        if (!immb && ir_loc[b] == rd && ir_loc[a] != rd) {
            if (comm) { int t = a; a = b; b = t; }
            else rd = RAX;
        }
        ir_to(rd, a);
        int op = k == B_ADD ? A_ADD : k == B_SUB ? A_SUB : k == B_AND ? A_AND : k == B_OR ? A_OR : A_XOR;
        if (immb) ir_alu_ri(w, op, rd, ir_cv[b]);
        else {
            if (ir_inmem(b)) {                      /* the operand is in its stack slot: use it as the memory operand */
                if (k == B_MUL) rm_mem(w == 64, 0x0FAF, rd, IR_SB, ir_so(ir_slot(b))); else rm_mem(w == 64, ALU_OPS[op] + 2, rd, IR_SB, ir_so(ir_slot(b)));
            } else {
                int rb = ir_src(b, RCX);
                if (k == B_MUL) rr(w == 64, 0x0FAF, rd, rb); else ir_alu(w, op, rd, rb);
            }
        }
        if (rd != real) i_mov_rr(real, rd);
        ir_fin(i->d, real);
        ir_zf_pos = k != B_MUL && rd == real ? clen : -1; ir_zf_v = i->d; ir_zf_w = w;
        if (k == B_ADD && !ir_envb(5)) { ir_cf_pos = clen; ir_cf_d = i->d; ir_cf_a = i->a; ir_cf_b = i->b; ir_cf_w = w; }     /* the carry flag of this add is still live */
        break;
    }
    case IR_EXT: {
        int ra = ir_src(i->a, RAX), rd = ir_dst(i->d);
        ir_ext_rr(i->w, !i->sg, rd, ra);
        ir_fin(i->d, rd);
        break;
    }
    case IR_SETCC: case IR_CJMP: {
        if (i->w <= 1) {
            int xa = ir_fsrc(i->a, 0);
            if (ir_loc[i->b] < 0 && !(ir_ra[i->b] && !ir_cv[i->b])) ir_fmem(i->w == 0 ? 0x66 : 0, 0x0F2E, xa, i->b);
            else {
            int xb = ir_fsrc(i->b, 1);
            if (i->w == 0) B(0x66);
            rr(0, 0x0F2E, xa, xb);
            }
            if (i->op == IR_CJMP) {
                if (i->cc == CC_E) { int sk = nl(); i_jcc(CC_P, sk); i_jcc(CC_E, i->lab); lab(sk); }
                else if (i->cc == CC_NE) { i_jcc(CC_P, i->lab); i_jcc(CC_NE, i->lab); }
                else i_jcc(i->cc, i->lab);
                break;
            }
            i_setcc(i->cc);
            if (i->cc == CC_E) { B(0x41); B(0x0F); B(0x9B); B(0xC3); B(0x44); B(0x20); B(0xD8); }
            else if (i->cc == CC_NE) { B(0x41); B(0x0F); B(0x9A); B(0xC3); B(0x44); B(0x08); B(0xD8); }
            i_movzx_al();
            int rd0 = ir_dst(i->d);
            if (rd0 != RAX) i_mov_rr(rd0, RAX);
            ir_fin(i->d, rd0);
            break;
        }
        if (i->sg != 1 && i->cc == CC_B && i->w == ir_cf_w && clen == ir_cf_pos && i->a == ir_cf_d && ((i->b == ir_cf_a && ir_cf_a != ir_cf_d) || (i->b == ir_cf_b && ir_cf_b != ir_cf_d))) {   /* (a + b) < a is the carry of the add */
            if (i->op == IR_CJMP) { i_jcc(CC_B, i->lab); break; }
            {   /* the carry is added to something right away: adc $0 */
                int idx = (int)(i - ir_a);
                IrIns *nx = i + 1;
                if (idx + 1 < ir_n && nx->op == IR_BIN && !nx->sg && nx->k == B_ADD && nx->w == i->w && ir_s[i->d] == idx + 1 && ir_e[i->d] == idx + 2 && ir_nd[i->d] == 1 && ((nx->a == i->d) != (nx->b == i->d)) && !ir_envb(6)) {
                    int x = nx->a == i->d ? nx->b : nx->a;
                    int rdd = ir_dst(nx->d);
                    ir_to(rdd, x);
                    rexop(i->w == 64, 0, rdd, 0); B(0x83); B(0xC0 | (2 << 3) | (rdd & 7)); B(0);
                    ir_fin(nx->d, rdd);
                    ir_skipn = 1;
                    break;
                }
            }
            int rd = ir_dst(i->d);
            if (rd != RAX) { B(0x40 | (rd >= 8 ? 1 : 0)); B(0x0F); B(0x90 + CC_B); B(0xC0 | (rd & 7)); ir_ext_rr(8, 1, rd, rd); }
            else { i_setcc(CC_B); i_movzx_al(); }
            ir_fin(i->d, rd);
            break;
        }
        ir_ecmp(i);
        if (i->op == IR_CJMP) { i_jcc(i->cc, i->lab); break; }
        int rd = ir_dst(i->d);
        if (rd != RAX) { B(0x40 | (rd >= 8 ? 1 : 0)); B(0x0F); B(0x90 + i->cc); B(0xC0 | (rd & 7)); ir_ext_rr(8, 1, rd, rd); }
        else { i_setcc(i->cc); i_movzx_al(); }
        ir_fin(i->d, rd);
        break;
    }
    case IR_JTAB: {
        int ra = ir_src(i->a, RAX);
        if (i->k) { if (ra >= 8) B(0x41); B(0xFF); B(0xE0 | (ra & 7)); break; }
        if (i->w == 64) i_mov_rr(RCX, ra);
        else if (i->sg) rr(1, 0x63, RCX, ra);
        else rr(0, 0x89, ra, RCX);
        if (i->imm) i_alu_ri(A_SUB, RCX, i->imm);
        i_alu_ri(A_CMP, RCX, i->ntab - 1);
        i_jcc(CC_A, i->lab);
        int ltab = nl();
        B(0x48); B(0x8D); B(0x15); VPUSH(fixl, cpos()); VPUSH(fixl, ltab); B4(0);
        B(0x48); B(0x63); B(0x0C); B(0x8A);                     /* movsxd rcx,[rdx+rcx*4] */
        B(0x48); B(0x01); B(0xD1);
        B(0xFF); B(0xE1);
        lab(ltab);
        VPUSH(fixl, cpos() | 0x20000000); VPUSH(fixl, 0);       /* the table base for the entries that follow */
        for (int q = 0; q < i->ntab; q++) { VPUSH(fixl, cpos() | 0x40000000); VPUSH(fixl, i->args[q]); B4(0); }
        break;
    }
    case IR_FCONST: {
        if (ir_ra[i->d]) break;
        int rd = ir_fdst(i->d);
        if (i->imm == 0) ir_fx(0, 0x57, rd, rd);
        else { m_sym = ir_fcl(i->imm); B(0xF2); rm_mem(0, 0x0F10, rd, RAX, 0); m_sym = 0; }
        ir_ffin(i->d, rd);
        break;
    }
    case IR_FMOV: {
        if (ir_loc[i->d] < 0 && ir_loc[i->a] >= 0) { ir_ffin(i->d, ir_loc[i->a]); break; }
        int rd = ir_fdst(i->d);
        ir_fto(rd, i->a); ir_ffin(i->d, rd);
        break;
    }
    case IR_VSPLATI: {
        int rd = ir_fdst(i->d), ra = ir_src(i->a, RAX);
        B(0x66); rr(i->w == 64, 0x0F6E, rd, ra);
        if (i->w == 8) ir_fx(0x66, 0x60, rd, rd);                  /* punpcklbw */
        if (i->w <= 16) ir_fx(0x66, 0x61, rd, rd);                 /* punpcklwd */
        ir_fx(0x66, 0x70, rd, rd); B(i->w == 64 ? 0x44 : 0);
        ir_ffin(i->d, rd);
        break;
    }
    case IR_VHSUM: {
        int xa = ir_fsrc(i->a, 0), rd = ir_dst(i->d);
        ir_fx(0, 0x28, 0, xa);
        ir_fx(0x66, 0x70, 1, 0); B(0x0E);
        ir_fx(0x66, i->w == 64 ? 0xD4 : 0xFE, 0, 1);
        if (i->w != 64) { ir_fx(0x66, 0x70, 1, 0); B(1); ir_fx(0x66, 0xFE, 0, 1); }
        B(0x66); rr(i->w == 64, 0x0F7E, 0, rd);
        ir_fin(i->d, rd);
        break;
    }
    case IR_VIOP: {
        int k = i->k, xa = ir_fsrc(i->a, 0), xb = ir_fsrc(i->b, 1), rd = ir_fdst(i->d);
        if (k == B_MUL && i->w == 32) {                      /* 32-bit lanes: two pmuludq and a shuffle (no pmulld in SSE2) */
            ir_fx(0, 0x28, 0, xa); ir_fx(0, 0x28, 1, xb);
            ir_fx(0, 0x28, rd, 0); ir_fx(0x66, 0xF4, rd, 1);
            ir_fx(0x66, 0x73, 2, 0); B(32); ir_fx(0x66, 0x73, 2, 1); B(32);
            ir_fx(0x66, 0xF4, 0, 1);
            ir_fx(0x66, 0x70, rd, rd); B(8); ir_fx(0x66, 0x70, 0, 0); B(8);
            ir_fx(0x66, 0x62, rd, 0);
            ir_ffin(i->d, rd);
            break;
        }
        int op = k == B_ADD ? (i->w == 64 ? 0xD4 : i->w == 32 ? 0xFE : i->w == 16 ? 0xFD : 0xFC) : k == B_SUB ? (i->w == 64 ? 0xFB : i->w == 32 ? 0xFA : i->w == 16 ? 0xF9 : 0xF8) : k == B_MUL ? 0xD5 : k == B_AND ? 0xDB : k == B_OR ? 0xEB : 0xEF;
        int t = rd;
        if (rd == xb && rd != xa) { if (k != B_SUB) { int q = xa; xa = xb; xb = q; } else t = 0; }
        if (t != xa) ir_fx(0, 0x28, t, xa);
        ir_fx(0x66, op, t, xb);
        if (t != rd) ir_fx(0, 0x28, rd, t);
        ir_ffin(i->d, rd);
        break;
    }
    case IR_FSPLAT: {
        int rd = ir_fdst(i->d);
        ir_fto(rd, i->a);
        if (i->w == 32) { ir_fx(0, 0xC6, rd, rd); B(0); } else ir_fx(0x66, 0x14, rd, rd);
        ir_ffin(i->d, rd);
        break;
    }
    case IR_FBIN: {
        int a = i->a, b = i->b, k = i->k, pk = k & 8;
        k &= 7;
        int real = ir_fdst(i->d), rd = real;
        static const int fop[] = {0x58, 0x5C, 0x59, 0x5E, 0x57, 0x54};
        int comm = k == 0 || k == 2 || k >= 4;
        if (!i->sg && ir_loc[b] >= 0 && ir_loc[b] == rd && ir_loc[a] != rd) { if (comm) { int t = a; a = b; b = t; } else rd = 0; }
        if (i->sg) {
            ir_fto(rd, a);
            i64 dp = i->imm; int rb = RAX;
            if (i->lab) { dp += ir_so(ir_slots[i->lab - 1].off); rb = IR_SB; } else if (i->b >= 0) rb = ir_src(i->b, RAX);
            if (i->c >= 0) { m_idx = ir_src(i->c, RDX); m_sc = 1 << i->cc; }
            m_sym = i->sym;
            B(i->w == 32 ? 0xF3 : 0xF2); rm_mem(0, 0x0F00 | fop[k], rd, rb, dp);
            m_idx = -1; m_sc = 1; m_sym = 0;
            if (rd != real) ir_fx(0, 0x28, real, rd);
            ir_ffin(i->d, real);
            break;
        }
        if (!i->sg && !pk && comm && ir_loc[a] < 0 && ir_loc[b] >= 0 && ir_loc[b] != rd) { int t = a; a = b; b = t; }
        ir_fto(rd, a);
        if (!pk && k < 4 && ir_loc[b] < 0 && !(ir_ra[b] && !ir_cv[b])) {
            ir_fmem(i->w == 32 ? 0xF3 : 0xF2, 0x0F00 | fop[k], rd, b);
            if (rd != real) ir_fx(0, 0x28, real, rd);
            ir_ffin(i->d, real);
            break;
        }
        int xb = ir_fsrc(b, 1);
        if (pk) ir_fx(i->w == 32 ? 0 : 0x66, fop[k], rd, xb);
        else ir_fx(i->w == 32 ? (k >= 4 ? 0 : 0xF3) : (k >= 4 ? 0x66 : 0xF2), fop[k], rd, xb);
        if (rd != real) ir_fx(0, 0x28, real, rd);
        ir_ffin(i->d, real);
        break;
    }
    case IR_FLOAD: {
        i64 dp = i->imm;
        int ra = ir_base(i, RAX, &dp), rd = ir_fdst(i->d);
        if (i->c >= 0) { m_idx = ir_src(i->c, RDX); m_sc = 1 << i->cc; }
        m_sym = i->sym;
        if (i->k == 8) { if (i->w != 32) B(0x66); } else B(i->w == 32 ? 0xF3 : 0xF2);
        rm_mem(0, 0x0F10, rd, ra, dp);
        m_idx = -1; m_sc = 1; m_sym = 0;
        ir_ffin(i->d, rd);
        break;
    }
    case IR_FSTORE: {
        i64 dp = i->imm;
        int ra = ir_base(i, RAX, &dp), xb = ir_fsrc(i->b, 0);
        if (i->c >= 0) { m_idx = ir_src(i->c, RDX); m_sc = 1 << i->cc; }
        m_sym = i->sym;
        if (i->k == 8) { if (i->w != 4) B(0x66); } else B(i->w == 4 ? 0xF3 : 0xF2);
        rm_mem(0, 0x0F11, xb, ra, dp);
        m_idx = -1; m_sc = 1; m_sym = 0;
        break;
    }
    case IR_I2F: {
        int ra = ir_src(i->a, RAX), rd = ir_fdst(i->d);
        ir_fx(0, 0x57, rd, rd);
        B(i->k ? 0xF3 : 0xF2); rr(i->w == 64, 0x0F2A, rd, ra);
        ir_ffin(i->d, rd);
        break;
    }
    case IR_UN: {
        int rd = ir_dst(i->d);
        if (i->k == UN_BSWAP && i->w == 16) { ir_to(rd, i->a); B(0x66); rexop(0, 0, rd, 0); B(0xC1); B(0xC0 | (rd & 7)); B(8); }       /* rol r16, 8: the upper half stays zero */
        else if (i->k == UN_BSWAP) { ir_to(rd, i->a); rexop(i->w == 64, 0, rd, 0); B(0x0F); B(0xC8 | (rd & 7)); }
        else rr(i->w == 64, i->k == UN_BSF ? 0x0FBC : 0x0FBD, rd, ir_src(i->a, RAX));
        ir_fin(i->d, rd);
        break;
    }
    case IR_FUN: {
        int xs = ir_fsrc(i->a, 0), rd = ir_fdst(i->d);
        if (i->k == 0) ir_fx(i->w == 32 ? 0xF3 : 0xF2, 0x51, rd, xs);
        else {
            B(0x66); if (rd >= 8 || xs >= 8) B(0x40 | (rd >= 8 ? 4 : 0) | (xs >= 8 ? 1 : 0));
            B(0x0F); B(0x3A); B(0x0B); B(0xC0 | ((rd & 7) << 3) | (xs & 7)); B(i->k);
        }
        ir_ffin(i->d, rd);
        break;
    }
    case IR_FPACK: {                                    /* two floats in one register: unpcklps */
        int rd = ir_fdst(i->d), xa = ir_fsrc(i->a, 0), xb = ir_fsrc(i->b, 1);
        if (rd == xb && rd != xa) { ir_fx(0, 0x28, 1, xb); xb = 1; }
        if (rd != xa) ir_fx(0, 0x28, rd, xa);
        ir_fx(0, 0x14, rd, xb);
        ir_ffin(i->d, rd);
        break;
    }
    case IR_FHI: {                                      /* the upper (k = 0) or lower (k = 1) float of a pair */
        int rd = ir_fdst(i->d);
        if (i->k) { ir_fto(rd, i->a); ir_ffin(i->d, rd); break; }
        ir_fx(0x66, 0x70, rd, ir_fsrc(i->a, 0)); B(0x55);
        ir_ffin(i->d, rd);
        break;
    }
    case IR_XBIT: {                                     /* the same bits in a register of the other kind */
        if (i->k) { int rd = ir_dst(i->d), xa = ir_fsrc(i->a, 0); B(0x66); rr(i->w == 64, 0x0F7E, xa, rd); ir_fin(i->d, rd); }
        else { int ra = ir_src(i->a, RAX), rd = ir_fdst(i->d); B(0x66); rr(i->w == 64, 0x0F6E, rd, ra); ir_ffin(i->d, rd); }
        break;
    }
    case IR_F2F: {
        int xs = ir_fsrc(i->a, 0), rd = ir_fdst(i->d);
        ir_fx(i->k ? 0xF3 : 0xF2, 0x5A, rd, xs);
        ir_ffin(i->d, rd);
        break;
    }
    case IR_F2I: {
        int xs = ir_fsrc(i->a, 0), rd = ir_dst(i->d);
        B(i->k ? 0xF3 : 0xF2); rr(i->w == 64, 0x0F2C, rd, xs);
        ir_fin(i->d, rd);
        break;
    }
    case IR_JMP:
        if (i->lab == ir_disp && ir_dispi >= 0) { ir_emit(&ir_a[ir_dispi], lret, 0); break; }       /* an indirect jump of its own */
        i_jmp(i->lab);
        break;
    case IR_LABEL: lab(i->lab);
        if (ir_disp >= 0) for (int q = 0; q < ir_ngl; q++) if (ir_gl[q].l == i->lab) goto_defined(ir_gl[q].id);
 ir_fw_v = -1; ir_cf_pos = -1; ir_zf_pos = -1; break;
    case IR_LOAD: {
        i64 dp = i->imm;
        int ra = ir_base(i, RAX, &dp), rd = ir_dst(i->d);
        if (i->c >= 0) { m_idx = ir_src(i->c, RDX); m_sc = 1 << i->cc; }
        m_sym = i->sym; i_ld(rd, ra, dp, i->k);
        m_idx = -1; m_sc = 1; m_sym = 0;
        ir_fin(i->d, rd);
        break;
    }
    case IR_STORE: {
        i64 dp = i->imm;
        int ra = ir_base(i, RAX, &dp);
        if (IR_IMM_OK(i->b)) {                          /* mov [m], imm */
            i64 iv = ir_cv[i->b];
            if (i->c >= 0) { m_idx = ir_src(i->c, RDX); m_sc = 1 << i->cc; }
            m_sym = i->sym;
            if (i->w == 2) B(0x66);
            m_tail = i->w == 1 ? 1 : i->w == 2 ? 2 : 4;
            rm_mem(i->w == 8, i->w == 1 ? 0xC6 : 0xC7, 0, ra, dp);
            m_tail = 0;
            if (i->w == 1) B((int)(iv & 255)); else if (i->w == 2) { B((int)(iv & 255)); B((int)(iv >> 8 & 255)); } else B4(iv);
            m_idx = -1; m_sc = 1; m_sym = 0;
            break;
        }
        int rb = ir_src(i->b, RCX);
        if (i->c >= 0) { m_idx = ir_src(i->c, RDX); m_sc = 1 << i->cc; }
        m_sym = i->sym; i_st(ra, dp, rb, i->w);
        m_idx = -1; m_sc = 1; m_sym = 0;
        break;
    }
    case IR_ADDRSLOT: { int rd = ir_dst(i->d); i_lea(rd, IR_SB, ir_so(ir_slots[i->imm].off)); ir_fin(i->d, rd); break; }
    case IR_COPY: {
        int rs = ir_src(i->b, RAX), rdst = ir_src(i->a, RCX);
        i64 sz = i->imm, o = 0;
        if (i->k == 1 && sz <= 256) {
            if (sz >= 16) {
                ir_fx(0, 0x57, 0, 0);
                while (sz - o >= 16) { rm_mem(0, 0x0F11, 0, rdst, o); o += 16; }
                if (sz > o) rm_mem(0, 0x0F11, 0, rdst, sz - 16);
                break;
            }
            i_mov_ri(RDX, 0);
            while (sz - o >= 8) { i_st(rdst, o, RDX, 8); o += 8; }
            if (sz - o >= 4) { i_st(rdst, o, RDX, 4); o += 4; }
            if (sz - o >= 2) { i_st(rdst, o, RDX, 2); o += 2; }
            if (sz - o >= 1) i_st(rdst, o, RDX, 1);
            break;
        }
        if (i->k == 1) {                     /* zero fill: rep stosq with rax = 0 */
            i_push(RDI); i_push(RCX); i_push(RAX);
            i_push(rdst); i_pop(RDI);
            i_mov_ri(RAX, 0); i_mov_ri(RCX, sz >> 3);
            B(0xF3); B(0x48); B(0xAB);                       /* rep stosq */
            if (sz & 4) B(0xAB);                             /* stosd */
            if (sz & 2) { B(0x66); B(0xAB); }                /* stosw */
            if (sz & 1) B(0xAA);                             /* stosb */
            i_pop(RAX); i_pop(RCX); i_pop(RDI);
            break;
        }
        if (sz > 256) {                      /* a long copy: rep movs through rsi / rdi / rcx, which are put back afterwards */
            i_push(RSI); i_push(RDI); i_push(RCX);
            i_push(rs); i_push(rdst); i_pop(RDI); i_pop(RSI);
            i_mov_ri(RCX, sz >> 3);
            B(0xF3); B(0x48); B(0xA5);                       /* rep movsq */
            if (sz & 4) B(0xA5);                             /* movsd */
            if (sz & 2) { B(0x66); B(0xA5); }                /* movsw */
            if (sz & 1) B(0xA4);                             /* movsb */
            i_pop(RCX); i_pop(RDI); i_pop(RSI);
            break;
        }
        while (sz - o >= 16) { rm_mem(0, 0x0F10, 0, rs, o); rm_mem(0, 0x0F11, 0, rdst, o); o += 16; }      /* movups */
        if (o && sz - o > 8) { rm_mem(0, 0x0F10, 0, rs, sz - 16); rm_mem(0, 0x0F11, 0, rdst, sz - 16); break; }
        while (sz - o >= 8) { i_ld(RDX, rs, o, LD_Q); i_st(rdst, o, RDX, 8); o += 8; }
        if (sz - o >= 4) { i_ld(RDX, rs, o, LD_D); i_st(rdst, o, RDX, 4); o += 4; }
        if (sz - o >= 2) { i_ld(RDX, rs, o, LD_WZ); i_st(rdst, o, RDX, 2); o += 2; }
        if (sz - o >= 1) { i_ld(RDX, rs, o, LD_BZ); i_st(rdst, o, RDX, 1); }
        break;
    }
    case IR_ADDRSYM: { int rd = ir_dst(i->d); i_mov_sym(rd, i->sym); ir_fin(i->d, rd); break; }
    case IR_CALL: {
        int words = (int)i->imm, total = words + (words & 1), nsse = 0;
        int cpos_ = (int)(i - ir_a) + 1;
        for (int q = 0; q < ir_nsvl; q++) { int v = ir_svl[q]; if ((ir_rgon ? rg_live(v, 2 * cpos_) : ir_s[v] < cpos_ && cpos_ < ir_e[v]) && !ir_svs[v]) { i_st(IR_SB, ir_so(ir_slot(v)), ir_loc[v], 8); ir_svs[v] = 1; } }
        if (total && !ir_nofp) i_alu_ri(A_SUB, RSP, 8 * total);
        for (int k = 0; k < i->nargs; k++) if ((i->args[i->nargs + k] & 15) == 5) ir_to(R11, i->args[k]);
        for (int k = 0; k < i->nargs; k++) {
            int cls = i->args[i->nargs + k] & 15, idx = (i->args[i->nargs + k] >> 4) & 255, size = i->args[i->nargs + k] >> 12, v = i->args[k];
            if (cls == 2) { int r = ir_src(v, RAX); i_st(RSP, 8 * idx, r, 8); }
            else if (cls == 3) { int x = ir_fsrc(v, 0); B(0xF2); rm_mem(0, 0x0F11, x, RSP, 8 * idx); }
            else if (cls == 4) {
                int rs = ir_src(v, RAX);
                int o = 0;
                while (size - o >= 8) { i_ld(RDX, rs, o, LD_Q); i_st(RSP, 8 * idx + o, RDX, 8); o += 8; }
                if (size - o >= 4) { i_ld(RDX, rs, o, LD_D); i_st(RSP, 8 * idx + o, RDX, 4); o += 4; }
                if (size - o >= 2) { i_ld(RDX, rs, o, LD_WZ); i_st(RSP, 8 * idx + o, RDX, 2); o += 2; }
                if (size - o >= 1) { i_ld(RDX, rs, o, LD_BZ); i_st(RSP, 8 * idx + o, RDX, 1); }
            }
        }
        {
            int fd[8], fs[8], nf = 0;
            for (int k = 0; k < i->nargs; k++) if ((i->args[i->nargs + k] & 15) == 1) { int idx = (i->args[i->nargs + k] >> 4) & 255; if (idx + 1 > nsse) nsse = idx + 1; if (ir_loc[i->args[k]] >= 0) { fd[nf] = idx; fs[nf++] = ir_loc[i->args[k]]; } }
            ir_fpmove(nf, fd, fs);
            for (int k = 0; k < i->nargs; k++) if ((i->args[i->nargs + k] & 15) == 1 && ir_loc[i->args[k]] < 0) ir_fto((i->args[i->nargs + k] >> 4) & 255, i->args[k]);
        }
        int dst[8], src[8], ni = 0;
        for (int k = 0; k < i->nargs; k++) if ((i->args[i->nargs + k] & 15) == 0) { dst[ni] = -2 - ARG_REGS[(i->args[i->nargs + k] >> 4) & 255]; src[ni] = i->args[k]; ni++; }
        ir_pmove(ni, dst, src);
        if (i->k) ir_movi(RAX, nsse);
        int tail = ir_istail((int)(i - ir_a));
        if (tail == 2) {                                /* the frame goes, the callee returns to our caller */
            ir_epi();
            if (i->sym) i_jmp_sym(i->sym); else { B(0x41); B(0xFF); B(0xE3); }
            ir_skipn = 1;
            break;
        }
        if (i->sym) i_call_sym(i->sym); else { B(0x41); B(0xFF); B(0xD3); }      /* call r11 */
        if (total && !ir_nofp) i_alu_ri(A_ADD, RSP, 8 * total);
        int nint = 0, nfl = 0;
        for (int q = 0; q < 2 && !tail; q++) {
            int v = q ? i->c : i->d;
            if (v < 0) continue;
            if (ir_fl[v]) { int x = nfl++; if (ir_loc[v] >= 0) { if (ir_loc[v] != x) ir_fx(0, 0x28, ir_loc[v], x); } else { B(0xF2); rm_mem(0, 0x0F11, x, IR_SB, ir_so(ir_slot(v))); } }
            else { int r = nint++ ? RDX : RAX; if (ir_loc[v] >= 0) { if (ir_loc[v] != r) i_mov_rr(ir_loc[v], r); } else ir_stv(v, r); }
        }
        for (int q = 0; q < ir_nsvl; q++) { int v = ir_svl[q]; if (v != i->d && v != i->c && (ir_rgon ? rg_live(v, 2 * cpos_) : ir_s[v] < cpos_ && cpos_ < ir_e[v])) i_ld(ir_loc[v], IR_SB, ir_so(ir_slot(v)), LD_Q); }
        if (i->d >= 0) ir_svs[i->d] = 0;
        if (i->c >= 0) ir_svs[i->c] = 0;
        if (tail) { ir_retn(lret, i + 2 == ir_a + ir_n); ir_skipn = 1; }          /* the result is in its register already */
        break;
    }
    case IR_RET:
        if (i->a >= 0) {
            int nint = 0, nfl = 0;
            for (int q = 0; q < 2; q++) {
                int v = q ? i->c : i->a;
                if (v < 0) continue;
                if (ir_fl[v]) ir_fto(nfl++, v); else if (ir_imm[v] && !ir_need[v]) ir_movi(nint++ ? RDX : RAX, ir_cv[v]); else ir_to(nint++ ? RDX : RAX, v);
            }
        }
        ir_retn(lret, last);
        break;
    }
}

/* LPCC_IR_TIME=1: where the IR path spends its time (printed at exit) */
static double ir_tm[5], ir_tlast;
static int ir_ton = -1;
static double ir_now(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9; }
static void ir_tprint(void) { fprintf(stderr, "ir time: build %.3f opt %.3f vec %.3f alloc %.3f emit %.3f s\n", ir_tm[0], ir_tm[1], ir_tm[2], ir_tm[3], ir_tm[4]); }
static void ir_tick(int slot) {
    if (ir_ton < 0) { ir_ton = getenv("LPCC_IR_TIME") != NULL; if (ir_ton) atexit(ir_tprint); }
    if (!ir_ton) return;
    double t = ir_now();
    if (slot >= 0) ir_tm[slot] += t - ir_tlast;
    ir_tlast = t;
}
/* Jumps start out with 32-bit distances; the ones whose target is near get the two-byte form.  Taking bytes out only brings things nearer, so
   what fits once fits for good. */
static void ir_shorten(int c0) {
    int n = 0, m = fixl.n / 2, *w = malloc(sizeof(int) * (size_t)(m * 4 + 4)), *at = w, *sh = w + m + 1, *tg = sh + m + 1, *of = tg + m + 1;
    if (!w) return;
    for (int i = 0; i < m; i++) {
        int p = fixl.a[2 * i];
        if (p & 0x60000000) continue;
        if (code[p - 1] != 0xE9 && !(code[p - 2] == 0x0F && (code[p - 1] & 0xF0) == 0x80)) continue;        /* lea */
        if (labpos.a[fixl.a[2 * i + 1]] < 0) { free(w); return; }
        at[n] = p; of[n] = i; sh[n] = 0; n++;
    }
    for (int i = 0; i < n; i++) {           /* how many jumps end before the target */
        int t = labpos.a[fixl.a[2 * of[i] + 1]], a = 0, b = n;
        while (a < b) { int h = (a + b) / 2; if (at[h] + 4 <= t) a = h + 1; else b = h; }
        tg[i] = a;
    }
    int *sum = malloc(sizeof(int) * (size_t)(n + 1)), any = 0;
    if (!sum) { free(w); return; }
    sum[0] = 0;
    for (int again = 1; again;) {
        again = 0;
        for (int i = 0; i < n; i++) sum[i + 1] = sum[i] + (sh[i] ? code[at[i] - 1] == 0xE9 ? 3 : 4 : 0);
        for (int i = 0; i < n; i++) if (!sh[i]) {
            int d = labpos.a[fixl.a[2 * of[i] + 1]] - sum[tg[i]] - (at[i] + 4 - sum[i]);
            if (d >= -124 && d <= 124) { sh[i] = 1; again = any = 1; }
        }
    }
    if (any) {
#define SH_POS(p, r) do { int a_ = 0, b_ = n; while (a_ < b_) { int h_ = (a_ + b_) / 2; if (at[h_] + 4 <= (p)) a_ = h_ + 1; else b_ = h_; } r = (p) - sum[a_]; } while (0)
        for (int l = ir_lab0; l < labpos.n; l++) if (labpos.a[l] >= c0) { int r; SH_POS(labpos.a[l], r); labpos.a[l] = r; }
        for (int q = fn_fixs0; q < fixs.n; q++) { int r; SH_POS(fixs.a[q].pos, r); fixs.a[q].pos = r; }
        for (int i = 0; i < gotos.n; i++) if (gotos.a[i].tid && gotos.a[i].defpos >= 0) { int r; SH_POS(gotos.a[i].defpos, r); gotos.a[i].defpos = r; gotos.a[i].tid->loff = r; }
        for (int q = cfi_fns.n - 1; q >= 0 && cfi_fns.a[q].start > c0; q--) { int r; SH_POS(cfi_fns.a[q].start, r); cfi_fns.a[q].start = r; }
        int to = c0, from = c0, k = 0, j = 0;
        for (int i = 0; i < n; i++) if (sh[i]) {
            int jm = code[at[i] - 1] == 0xE9, s = at[i] - (jm ? 1 : 2), cc = code[at[i] - 1] & 15;
            if (to != from) memmove(code + to, code + from, (size_t)(s - from));
            to += s - from; from = at[i] + 4;
            code[to++] = (u8)(jm ? 0xEB : 0x70 | cc);
            code[to] = (u8)(labpos.a[fixl.a[2 * of[i] + 1]] - (to + 1)); to++;
        }
        memmove(code + to, code + from, (size_t)(clen - from));
        for (int i = 0; i < m; i++) {           /* what is left for end_function */
            if (k < n && of[k] == i) { if (sh[k++]) continue; }
            int p = fixl.a[2 * i], r;
            SH_POS(p & 0x1fffffff, r);
            fixl.a[2 * j] = r | (p & 0x60000000); fixl.a[2 * j + 1] = fixl.a[2 * i + 1]; j++;
        }
        fixl.n = 2 * j;
        clen = to + clen - from;
    }
    free(w); free(sum);
}
/* Try the IR path for the function whose '{' is the current token. Returns 1 when the function was compiled. */
static int na_ok(void), na_alloc(void);               /* lpcc_irarm64.inc: AArch64 straight from the IR */
static void na_function(void), na_free(void);
static int na_done(Id *name, int storage);
static int na_used;
static int ir_function(Id *name, Type *ft, Id **pnames, int storage) {
    na_used = 0;
    static int on = -1;
    if (on < 0) { const char *e = getenv("LPCC_IR"); on = !(e && *e == '0') && !lpcc_noir; }
    if (ir_envb(7)) fprintf(stderr, "ir try %s on=%d san=%d opt=%d brace=%d va=%d np=%d\n", name->s, on, lpcc_san, lpcc_opt, is_p(P1('{')), ft->va, ft->np);
    if (!on || lpcc_san || lpcc_opt < 1 || !is_p(P1('{')) || ft->va || ft->np > 30) return 0;
    if (ft->ret->k != K_VOID && !IS_AGG(ft->ret) && !ir_scalar(ft->ret)) return 0;
    if (cx_seen && (cx_in_type(ft, 0))) return 0;
    if (lpcc_arm64 && abi_plan(ft->params, ft->np, IS_AGG(ft->ret) && ft->ret->sz > 16).ns) return 0;       /* arguments on the stack: the plain path does them */
    if (!ir_subset_ok(tp)) { if (getenv("LPCC_IR_STAT")) fprintf(stderr, "ir skip %s (subset)\n", name->s); return 0; }
    { static int cnt = -1, init; if (!init) { const char *e = getenv("LPCC_IR_MAX"); cnt = e ? atoi(e) : -2; init = 1; } if (cnt >= 0) { if (cnt == 0) return 0; cnt--; } }
    ir_tick(-1);
    ox_init();
    int save_tp = tp, save_lab = labpos.n, save_fixl = fixl.n;
    ir_lab0 = save_lab; ir_zxrel = 0; ir_volf = 0; ir_mdv = -1; ir_vlo = tp; ir_v0[0] = ir_v0[1] = 0; ir_v1[0] = ir_v1[1] = -1;
    ir_name = name->s;
    { int hw = ir_nv + 1; if (ir_b01) memset(ir_b01, 0, (size_t)(hw < ir_b01cap ? hw : ir_b01cap)); if (ir_kk) memset(ir_kk, 0, (size_t)(hw < ir_kcap ? hw : ir_kcap)); } if (ir_nv > vt_hi) vt_hi = ir_nv; ir_n = 0; ir_nv = 0; ir_nlv = 0; ir_ngl = 0; ir_disp = -1; ir_ld = 0; ir_nsw = 0; ir_nodecay = 0; ir_ret = ft->ret; ir_csused = 0;
    if (setjmp(ir_jb)) {
        ir_err_jb = NULL;
        tp = save_tp; labpos.n = save_lab; fixl.n = save_fixl;
        for (int i = 0; i < ir_n; i++) { free(ir_a[i].args); }
        free(ir_snap); ir_snap = NULL;
        ir_free();
        return 0;
    }
    ir_err_jb = &ir_jb;
    {   /* names whose address is taken (after a unary &) live in memory */
        int depth = 0;
        ir_natk = 0; ir_nslots = 0;
        for (int t = tp; toks[t].k != T_EOF; t++) {
            Tok *k = &toks[t];
            if (k->k == T_P && k->u.p == P1('{')) depth++;
            else if (k->k == T_P && k->u.p == P1('}')) { if (--depth == 0) break; }
            else if (k->k == T_P && k->u.p == P1('&') && ir_natk < 256 && ((toks[t + 1].k == T_ID && !toks[t + 1].u.id->kw) ||
                     (toks[t + 1].k == T_P && toks[t + 1].u.p == P1('(') && toks[t + 2].k == T_ID && !toks[t + 2].u.id->kw && toks[t + 3].k == T_P && toks[t + 3].u.p == P1(')')))) {
                int po = toks[t + 1].k == T_P;                 /* &(name) */
                Tok *pv = &toks[t - 1];
                int operand = pv->k == T_NUM || pv->k == T_STR || (pv->k == T_ID && !pv->u.id->kw) || (pv->k == T_P && (pv->u.p == P1(')') || pv->u.p == P1(']')));
                Tok *nx = &toks[t + 2 + 2 * po];
                int sub = nx->k == T_P && (nx->u.p == P1('[') || nx->u.p == P1('.') || nx->u.p == P2('-', '>'));
                if (operand && pv->k == T_P && pv->u.p == P1(')')) {        /* (type)&x is a cast followed by a unary & */
                    int dd = 0, m = t - 1;
                    for (; m >= tp; m--) { if (toks[m].k == T_P && toks[m].u.p == P1(')')) dd++; else if (toks[m].k == T_P && toks[m].u.p == P1('(') && --dd == 0) break; }
                    if (m > tp && type_start_at(m + 1) && !(toks[m - 1].k == T_ID && !toks[m - 1].u.id->kw) && !(toks[m - 1].k == T_P && (toks[m - 1].u.p == P1(')') || toks[m - 1].u.p == P1(']')))) operand = 0;
                }
                if (!operand && !sub) ir_atk[ir_natk++] = toks[t + 1 + po].u.id;
            }
        }
    }
    {
        ir_hv = -1; ir_rnc = 0; ir_npv = 0;
        int hid = 0;
        if (IS_AGG(ft->ret)) { ir_rnc = struct_classes(ft->ret, ir_rcls); if (ir_rnc < 0) { hid = 1; ir_rnc = 0; } }
        Plan plan = abi_plan(ft->params, ft->np, hid);
        if (hid) { ir_hv = ir_vr(); ir_pvv[ir_npv] = ir_hv; ir_pvcls[ir_npv] = 0; ir_pvidx[ir_npv] = 0; ir_npv++; }
        int pv[32][2];                                  /* parameter registers: one or two pseudo registers each */
        for (int i = 0; i < ft->np; i++) {
            Item *it = &plan.items[i];
            Type *pt = ft->params[i];
            if (!IS_AGG(pt)) ir_ty_ok(pt);
            pv[i][0] = pv[i][1] = -1;
            if (it->mem) continue;
            for (int c = 0; c < it->nregs; c++) {
                int v = it->rkind[c] ? ir_vrf() : ir_vr();
                pv[i][c] = v;
                if (ir_npv >= 38) ir_bail();
                ir_pvv[ir_npv] = v; ir_pvcls[ir_npv] = it->rkind[c]; ir_pvidx[ir_npv] = it->rno[c]; ir_npv++;
            }
        }
        ir_np = ir_npv;
        for (int i = 0; i < ft->np; i++) {
            Item *it = &plan.items[i];
            Type *pt = ft->params[i];
            int atk = 0, slot = -1, v = -1;
            for (int q = 0; q < ir_natk; q++) if (pnames[i] && ir_atk[q] == pnames[i]) atk = 1;
            if (IS_AGG(pt)) {
                if (pt->sz <= 0) ir_bail();
                slot = ir_newslot((pt->sz + 7) & ~7, 8);
                if (it->mem) { ir_slots[slot].fixed = 1; ir_slots[slot].off = 16 + 8 * it->soff; }
                else {
                    int addr = ir_addrslot(slot);
                    for (int c = 0; c < it->nregs; c++) { int bytes = pt->sz - 8 * c; ir_piece_store(addr, 8 * c, bytes > 8 ? 8 : bytes, pv[i][c], it->rkind[c]); }
                }
            } else if (it->mem) {
                slot = ir_newslot(8, 8);
                ir_slots[slot].fixed = 1; ir_slots[slot].off = 16 + 8 * it->soff;
                if (!atk) {
                    int addr = ir_addrslot(slot);
                    IrE m = {2, addr, pt};
                    v = ir_rv(m);
                    slot = -1;
                }
            } else {
                v = pv[i][0];
                if (pt->k != K_PTR && pt->sz < 4 && pt->c == 1) { IrIns *x = ir_new(IR_EXT); x->d = v; x->a = v; x->w = (u8)(pt->sz * 8); x->sg = (u8)!pt->un; }
                if (atk) {
                    slot = ir_newslot(pt->sz, pt->sz);
                    int addr = ir_addrslot(slot);
                    IrE lhs = {2, addr, pt};
                    ir_store(lhs, ir_val(v, pt));
                    v = -1;
                }
            }
            if (pnames[i]) { ir_lv[ir_nlv].id = pnames[i]; ir_lv[ir_nlv].ty = pt; ir_lv[ir_nlv].v = v; ir_lv[ir_nlv].slot = slot; ir_lv[ir_nlv].lab = 0; ir_nlv++; }
        }
    }
    tp++;                                   /* the '{' */
    ir_block();
    for (int i = 0; i < ir_ngl; i++) if (!ir_gl[i].defd) ir_bail();
    if (ir_disp >= 0) {                     /* the dispatch block stands at the front, so that its targets lie ahead and the jumps to it look like the loop they are */
        IrIns y; memset(&y, 0, sizeof y); y.d = y.a = y.b = y.c = -1;
        IrIns j = y;
        int n = 0, start = nl();
        j.op = IR_JTAB; j.k = 1; j.w = 64; j.a = ir_dispv; j.args = malloc(sizeof(int) * (size_t)(gotos.n + 1));
        if (!j.args) ir_bail();
        for (int i = 0; i < gotos.n; i++) if (gotos.a[i].tid) for (int q = 0; q < ir_ngl; q++) if (ir_gl[q].id == gotos.a[i].id) j.args[n++] = ir_gl[q].l;
        if (!n) { free(j.args); ir_bail(); }
        j.lab = j.args[0]; j.ntab = n;
        y.op = IR_LABEL; y.lab = start; ir_insert(0, y);
        ir_insert(0, j);
        y.lab = ir_disp; ir_insert(0, y);
        y.op = IR_JMP; y.lab = start; ir_insert(0, y);
    }
    if (name == ID_main) { int c = ir_const(0); IrIns *r = ir_new(IR_RET); r->a = c; }
    for (int t = save_tp; t < tp && !ir_volf; t++) if (toks[t].k == T_ID && (toks[t].u.id->vol || toks[t].u.id->kw == KW_VOLATILE)) ir_volf = 1;
    if (!ir_volf) ir_inl_save(lab_f(name), ft, name, storage == KW_STATIC ? name : NULL);
    if (ft->ret->k == K_VOID && ir_n && ir_a[ir_n - 1].op != IR_RET) ir_new(IR_RET);
    ir_tick(0);
    {   /* a short straight-line body (no labels, jumps or calls) has nothing for the loop and CFG passes to find: the light path skips ir_opt */
        int light = lpcc_opt < 2 && ir_n <= 4;
        for (int i = 0; light && i < ir_n; i++) { int o = ir_a[i].op; if (o == IR_LABEL || o == IR_JMP || o == IR_CJMP || o == IR_CALL) light = 0; }
        ir_self = lab_f(name);
        if (!light) ir_opt();
    }
    ir_tick(1);
    { static int dmp = -1; if (dmp < 0) dmp = getenv("LPCC_IR_DUMP") != NULL; if (dmp) ir_dump("opt"); }
    ir_vec();
    int na = lpcc_arm64 && !IS_AGG(ft->ret) && na_ok();
    na_fusing_off = na;
    ir_late();
    ir_slot_trim();
    if (na) {
        if (!na_ok()) ir_bail();
        if (na_alloc()) return na_done(name, storage);
        ir_bail();
    }
    ir_tick(2);
    { static int nf = -1; if (nf < 0) nf = !getenv("LPCC_FP"); ir_nofp = nf; }
    ir_alloc();
    ir_tick(3);
    {
        int spilled = 0;
        for (int q = 0; q < ir_nvv; q++) if (ir_loc[ir_vvec[q]] < 0) spilled = 1;
        if (spilled) {                      /* a vector register was spilled: go back to the scalar IR and allocate that */
            if (!ir_snap) ir_bail();
            ir_free();
            memcpy(ir_a, ir_snap, sizeof(IrIns) * (size_t)ir_snapn);
            ir_n = ir_snapn; ir_nvv = 0; ir_csused = 0;
            ir_late();
            ir_alloc();
        }
        free(ir_snap); ir_snap = NULL;
    }
    for (int i = 0; lpcc_arm64 && i < ir_n; i++) if (ir_a[i].op == IR_CALL && ir_a[i].imm) ir_bail();
    ir_err_jb = NULL;
    /* ---- emit ---- */
    int ir_c0 = cpos();
    fn_lab0 = labpos.n; fn_fixs0 = fixs.n;
    int lret = nl();
    sdepth = 0; frame = 8;
    sop_end = -1; ldr_end = -2; set_end = -1; movi_end = -1; zext_end = -1; sld_end = -1; ad_end = -1; last_lab = -1; m_idx = -1;
    Id *flab = lab_f(name);
    def_label(flab, 1, cpos());
    if (storage == KW_STATIC) flab->lstatic = 1;
    int frameless = ir_nsl <= 1 && ir_nslots == 0 && ir_csused == 0 && !ft->va;
    ir_dispi = -1;
    if (ir_disp >= 0) for (int i = 0; i + 1 < ir_n; i++) if (ir_a[i].op == IR_LABEL && ir_a[i].lab == ir_disp && ir_a[i + 1].op == IR_JTAB) ir_dispi = i + 1;
    ir_tlok = !lpcc_arm64 && ir_nofp && !getenv_notail() && tl_ok();
    for (int i = 0; i < ir_n && frameless; i++) if ((ir_a[i].op == IR_CALL && ir_istail(i) != 2) || (ir_a[i].op == IR_COPY && ir_a[i].imm > 256)) frameless = 0;
    int shp = ir_shp;
    if (frameless || !ir_nofp) shp = -1;
    if (shp > 0) for (int v = 0; v < ir_npv; v++) { int l = ir_loc[ir_pvv[v]]; if (l < 0 || (!ir_fl[ir_pvv[v]] && IR_ISCS(l))) shp = -1; }
    for (int i = 0; i < shp; i++) {                     /* what comes before the prologue lives in registers it may use freely */
        int *p[OX_MAXOPS + 1], k = ox_ops(&ir_a[i], p);
        if (ir_a[i].d >= 0) p[k++] = &ir_a[i].d;
        for (int q = 0; q < k; q++) { int v = *p[q]; if (IR_IMM_OK(v) || (ir_a[i].op == IR_FCONST) || (ir_loc[v] >= 0 && (ir_fl[v] || !IR_ISCS(ir_loc[v]))) || (ir_loc[v] < 0 && ir_ra[v])) continue; shp = -1; break; }
        if (ir_a[i].op == IR_CALL && ir_istail(i) != 2) shp = -1;
    }
    int patch = 0, sv = ir_nsl;
    int npush = 0;
    for (int r = 0; r < 16; r++) if (ir_csused >> r & 1) npush++;
    if (!ir_nofp) sv += npush;
    int fbytes = 8 * (sv - 1);
    for (int q = 0; q < ir_nslots; q++) { if (ir_slots[q].fixed) continue; fbytes += ir_slots[q].size; fbytes = align_up(fbytes, ir_slots[q].al); ir_slots[q].off = -fbytes; }
    int outb = 0;
    if (ir_nofp) for (int i = 0; i < ir_n; i++) if (ir_a[i].op == IR_CALL) { int w = (int)ir_a[i].imm; w += w & 1; if (8 * w > outb) outb = 8 * w; }
    ir_F = align_up(fbytes + outb, 16);
    ir_FS = ir_F + (npush & 1 ? 0 : 8);
    ir_FX = ir_FS + 8 * npush - ir_F - 8;
    cfi_begin(clen, !frameless && shp < 0);
    for (int late = 0; late < 2; late++) {              /* the prologue, or the instructions that run before it and then the prologue */
    if (shp > 0 && !late) goto params;
    if (shp < 0 && late) break;
    if (shp > 0) cfi_begin(clen, 1);
    if (!frameless) {
        if (ir_nofp) {
            for (int r = 0; r < 16; r++) if (ir_csused >> r & 1) { i_push(r); cfi_save(r, 0); }
            sdepth = 0;
            int p0 = clen;
            if (ir_FS) i_alu_ri(A_SUB, RSP, ir_FS);
            cfi_nofp(ir_FS + 8 * npush + 8); cfi_push(clen - p0);
        }
        else {
        i_push(RBP);
        sdepth = 0;
        i_mov_rr(RBP, RSP);
        B(0x48); B(0x81); B(0xEC);
        patch = clen;
        B4(0);
        }
    }
    sv = ir_nsl;
    if (!ir_nofp) for (int r = 0; r < 16; r++) if (ir_csused >> r & 1) { cfi_save(r, -8 * sv); i_st(IR_SB, ir_so(-8 * sv++), r, 8); }
    if (late) break;
    params: {
        int dst[8], src[8], ni = 0;
        for (int i = 0; i < ir_npv; i++) if (!ir_pvcls[i]) { dst[ni] = ir_pvv[i]; src[ni] = -2 - ARG_REGS[ir_pvidx[i]]; ni++; }
        ir_pmove(ni, dst, src);
        int fd[8], fs[8], nf = 0;
        for (int i = 0; i < ir_npv; i++) if (ir_pvcls[i]) { int v = ir_pvv[i], x = ir_pvidx[i]; if (ir_loc[v] >= 0) { fd[nf] = ir_loc[v]; fs[nf++] = x; } else { B(0xF2); rm_mem(0, 0x0F11, x, IR_SB, ir_so(ir_slot(v))); } }
        ir_fpmove(nf, fd, fs);
    }
    ir_frameless = frameless; ir_skipn = 0; ir_lretu = 0; ir_nosave = shp > 0; hp_init();
    for (int i = 0; i <= shp; i++) { if (ir_skipn) { ir_skipn--; continue; } hp_emit(i, lret, 0); }
    ir_nosave = 0;
    }
    ir_skipn = 0;
    for (int i = shp > 0 ? shp + 1 : 0; i < ir_n; i++) { if (ir_skipn) { ir_skipn--; continue; } hp_emit(i, lret, i == ir_n - 1 && ir_a[i].op == IR_RET); }
    ir_tick(4);
    { IrIns *z = ir_n ? &ir_a[ir_n - 1] : NULL; if (!z || !(z->op == IR_JMP || z->op == IR_RET)) ir_lretu = 1; }       /* the end of a void function */
    lab(lret);
    if (!ir_lretu) {}
    else if (frameless) i_ret();
    else {
    sv = ir_nsl + npush;
    ir_epi();
    i_ret();
    if (!ir_nofp) put32(code, patch, align_up(fbytes > 8 * sv ? fbytes : 8 * sv, 16));
    }
    for (int i = 0; i < ir_n; i++) if (ir_a[i].args) free(ir_a[i].args);
    ir_free();
    if (!lpcc_arm64) {                     /* for AArch64 the jumps stay long and their list stays: the rewrite reads it */
        if (!(vt_xm & 8)) ir_shorten(ir_c0);
        end_function();
    }
    { static int st = -1; if (st < 0) st = getenv("LPCC_IR_STAT") != NULL; if (st) fprintf(stderr, "ir: %s start=%d bytes=%d n=%d\n", name->s, ir_c0, cpos() - ir_c0, ir_n); }
    return 1;
}
