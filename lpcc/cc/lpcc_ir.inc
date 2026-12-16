/* lpcc_ir.inc -- function-level IR (see lpcc/IR_PLAN.md).
 * S1/S2: the body of a function that fits a small subset (integer/pointer scalars, calls, if/loops) is turned into
 * virtual-register code first and emitted afterwards; every virtual register lives in a frame slot for now (no register
 * allocation yet). Anything outside the subset makes the builder give up before any code is emitted, and the one-pass
 * compiler takes over. Switch: LPCC_IR=1 (off by default until the allocator is in). */

enum { IR_CONST, IR_MOV, IR_BIN, IR_UN, IR_EXT, IR_SETCC, IR_CJMP, IR_JMP, IR_LABEL, IR_LOAD, IR_STORE, IR_ADDRSYM, IR_CALL, IR_RET };
enum { B_ADD, B_SUB, B_MUL, B_AND, B_OR, B_XOR, B_SHL, B_SHR, B_SAR, B_DIV, B_UDIV, B_MOD, B_UMOD };
typedef struct { u8 op, k, w, sg, cc; int d, a, b, lab, nargs, *args; i64 imm; Id *sym; } IrIns;
typedef struct { Id *id; Type *ty; int v; } IrVar;
typedef struct { int kind, v; Type *ty; } IrE;      /* kind: 0 value in v, 1 variable (v is its register), 2 memory at address v, 3 no value */

static int ir_stat_ok, ir_stat_all;
static IrIns *ir_a;
static int ir_n, ir_cap, ir_nv, ir_lret, ir_nlv;
static IrVar ir_lv[512];
static int ir_brk[64], ir_cnt[64], ir_ld;
static Type *ir_ret;
static jmp_buf ir_jb;

/* A cheap token scan: does the function look like it could fit? (the builder still decides) */
static int ir_subset_ok(int t) {
    int depth = 0;
    for (; toks[t].k != T_EOF; t++) {
        const Tok *k = &toks[t];
        if (k->k == T_FLT) return 0;
        if (k->k == T_P && k->u.p == P1('{')) depth++;
        else if (k->k == T_P && k->u.p == P1('}')) { if (--depth == 0) return 1; }
        else if (k->k == T_ID) {
            switch (k->u.id->kw) {
            case KW_FLOAT: case KW_DOUBLE: case KW_GOTO: case KW_SWITCH: case KW_ASM: case KW_STRUCT: case KW_UNION: case KW_STATIC:
            case KW_ATOMIC: case KW_GENERIC: case KW_ALIGNAS: case KW_THREAD_LOCAL: return 0;
            }
        }
    }
    return 0;
}

static void ir_bail(void) { if (getenv("LPCC_IR_STAT")) fprintf(stderr, "ir bail at line %d\n", toks[tp].line); longjmp(ir_jb, 1); }
static IrIns *ir_new(int op) {
    if (ir_n == ir_cap) { ir_cap = ir_cap ? ir_cap * 2 : 256; ir_a = realloc(ir_a, (size_t)ir_cap * sizeof *ir_a); if (!ir_a) ir_bail(); }
    IrIns *i = &ir_a[ir_n++];
    memset(i, 0, sizeof *i);
    i->op = (u8)op; i->d = i->a = i->b = -1;
    return i;
}
static int ir_vr(void) { return ir_nv++; }
static int ir_const(i64 v) { int d = ir_vr(); IrIns *i = ir_new(IR_CONST); i->d = d; i->imm = v; return d; }
static int ir_bin(int k, int a, int b) { int d = ir_vr(); IrIns *i = ir_new(IR_BIN); i->k = (u8)k; i->d = d; i->a = a; i->b = b; return d; }
static void ir_mov(int d, int a) { if (d == a) return; IrIns *i = ir_new(IR_MOV); i->d = d; i->a = a; }
static int ir_ext(int a, int bits, int un) { int d = ir_vr(); IrIns *i = ir_new(IR_EXT); i->d = d; i->a = a; i->w = (u8)bits; i->sg = (u8)!un; return d; }
static void ir_label(int l) { IrIns *i = ir_new(IR_LABEL); i->lab = l; }
static void ir_jmp(int l) { IrIns *i = ir_new(IR_JMP); i->lab = l; }
static void ir_cjmp(int cc, int a, int b, int l) { IrIns *i = ir_new(IR_CJMP); i->cc = (u8)cc; i->a = a; i->b = b; i->lab = l; }

static int ir_scalar(Type *t) { return (t->k == K_PTR) || (t->c == 1 && !t->isb && t->k != K_VOID); }
static Type *ir_ty_ok(Type *t) { if (!ir_scalar(t)) ir_bail(); return t; }
static int ir_isptr(Type *t) { return t->k == K_PTR; }

/* narrow a value to the type: values are always kept as the 64-bit extension of their C type */
static int ir_norm(int v, Type *t) {
    if (t->k == K_PTR || t->sz >= 8) return v;
    return ir_ext(v, t->sz * 8, t->un);
}
static int ir_conv(int v, Type *from, Type *to) {
    if (to->k == K_PTR || to->sz >= 8) return v;
    if (from->k != K_PTR && from->sz < to->sz && from->un == to->un) return v;
    if (from->k != K_PTR && from->sz < to->sz && !from->un) return v;      /* sign-extended already; for an unsigned target the upper half must be cut */
    return ir_ext(v, to->sz * 8, to->un);
}
static int ir_rv(IrE e) {
    if (e.kind == 3) ir_bail();
    if (e.kind == 0 || e.kind == 1) return e.v;
    Type *t = e.ty;
    int d = ir_vr();
    IrIns *i = ir_new(IR_LOAD);
    i->d = d; i->a = e.v;
    i->k = (u8)(t->k == K_PTR || t->sz == 8 ? LD_Q : t->sz == 4 ? (t->un ? LD_D : LD_SD) : t->sz == 2 ? (t->un ? LD_WZ : LD_WS) : (t->un ? LD_BZ : LD_BS));
    return d;
}
static IrE ir_val(int v, Type *t) { IrE e = {0, v, t}; return e; }

static IrE ir_expr(void);
static IrE ir_assign(void);
static IrE ir_unary(void);
static IrE ir_binary(int minprec);

static Type *ir_elem(Type *p) {
    Type *b = p->b;
    if (!b || b->k == K_VOID) return &tCHAR;        /* void *: byte steps */
    if (b->k == K_FUNC || b->k == K_STRUCT || b->k == K_ARR) ir_bail();
    return b;
}
static int ir_scale(int v, int sz) {
    if (sz == 1) return v;
    int s = 0;
    while ((1 << s) < sz) s++;
    if ((1 << s) == sz) return ir_bin(B_SHL, v, ir_const(s));
    return ir_bin(B_MUL, v, ir_const(sz));
}
static IrE ir_addsub(int sub, IrE l, IrE r) {
    int a = ir_rv(l), b = ir_rv(r);
    Type *lt = l.ty, *rt = r.ty;
    if (ir_isptr(lt) && ir_isptr(rt)) {
        if (!sub) ir_bail();
        Type *e = ir_elem(lt);
        int d = ir_bin(B_SUB, a, b);
        if (e->sz > 1) {
            int s = 0;
            while ((1 << s) < e->sz) s++;
            d = (1 << s) == e->sz ? ir_bin(B_SAR, d, ir_const(s)) : ir_bin(B_DIV, d, ir_const(e->sz));
        }
        return ir_val(d, &tLONG);
    }
    if (ir_isptr(lt) || ir_isptr(rt)) {
        if (ir_isptr(rt)) { if (sub) ir_bail(); int t = a; a = b; b = t; Type *tt = lt; lt = rt; rt = tt; }
        Type *e = ir_elem(lt);
        return ir_val(ir_bin(sub ? B_SUB : B_ADD, a, ir_scale(b, e->sz)), lt);
    }
    Type *ct = arith(lt, rt);
    a = ir_conv(a, lt, ct); b = ir_conv(b, rt, ct);
    return ir_val(ir_norm(ir_bin(sub ? B_SUB : B_ADD, a, b), ct), ct);
}
/* l op r for the operators other than + and -, which have pointer forms */
static IrE ir_arith(int p, IrE l, IrE r) {
    if (ir_isptr(l.ty) || ir_isptr(r.ty)) ir_bail();
    int a = ir_rv(l), b = ir_rv(r);
    Type *lt = l.ty, *rt = r.ty;
    if (p == P2('<', '<') || p == P2('>', '>')) {
        Type *ct = promote(lt);
        a = ir_conv(a, lt, ct);
        int d = ir_bin(p == P2('<', '<') ? B_SHL : ct->un ? B_SHR : B_SAR, a, b);
        return ir_val(p == P2('<', '<') ? ir_norm(d, ct) : d, ct);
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
    int d = ir_bin(k, a, b);
    if (k == B_MUL || k == B_DIV || k == B_UDIV || k == B_MOD || k == B_UMOD) d = ir_norm(d, ct);
    return ir_val(d, ct);
}
static IrE ir_compare(int p, IrE l, IrE r) {
    int a = ir_rv(l), b = ir_rv(r);
    int un;
    if (ir_isptr(l.ty) || ir_isptr(r.ty)) un = 1;
    else { Type *ct = arith(l.ty, r.ty); a = ir_conv(a, l.ty, ct); b = ir_conv(b, r.ty, ct); un = ct->un; }
    int cc;
    switch (p) {
    case P2('=', '='): cc = CC_E; break;
    case P2('!', '='): cc = CC_NE; break;
    case P1('<'): cc = un ? CC_B : CC_L; break;
    case P1('>'): cc = un ? CC_A : CC_G; break;
    case P2('<', '='): cc = un ? CC_BE : CC_LE; break;
    default: cc = un ? CC_AE : CC_GE; break;
    }
    int d = ir_vr();
    IrIns *i = ir_new(IR_SETCC);
    i->d = d; i->a = a; i->b = b; i->cc = (u8)cc;
    return ir_val(d, &tINT);
}
static IrE ir_binop(int p, IrE l, IrE r) {
    switch (p) {
    case P1('+'): return ir_addsub(0, l, r);
    case P1('-'): return ir_addsub(1, l, r);
    case P2('=', '='): case P2('!', '='): case P1('<'): case P1('>'): case P2('<', '='): case P2('>', '='): return ir_compare(p, l, r);
    default: return ir_arith(p, l, r);
    }
}

static IrE ir_store(IrE lhs, IrE rhs) {         /* lhs = rhs */
    if (lhs.kind != 1 && lhs.kind != 2) ir_bail();
    int v = ir_conv(ir_rv(rhs), rhs.ty, lhs.ty);
    if (lhs.kind == 1) { ir_mov(lhs.v, v); return ir_val(lhs.v, lhs.ty); }
    IrIns *i = ir_new(IR_STORE);
    i->a = lhs.v; i->b = v; i->w = (u8)(lhs.ty->k == K_PTR ? 8 : lhs.ty->sz);
    return ir_val(v, lhs.ty);
}
static int ir_logic(int andand) {            /* the left operand is parsed; the result goes into a fresh register */
    return 0 * andand;
}

static IrE ir_ident(void) {
    Id *id = toks[tp].u.id;
    for (int i = ir_nlv - 1; i >= 0; i--)
        if (ir_lv[i].id == id) { tp++; IrE e = {1, ir_lv[i].v, ir_lv[i].ty}; return e; }
    Sym *s = id->sym;
    if (!s) ir_bail();
    if (s->kind == SK_CONST) { tp++; return ir_val(ir_const(s->val), &tINT); }
    if (s->kind != SK_GLOBAL) ir_bail();
    Type *t = s->ty;
    tp++;
    int d = ir_vr();
    IrIns *i = ir_new(IR_ADDRSYM);
    i->d = d; i->sym = s->label;
    if (t->k == K_ARR) {
        if (t->b->k == K_ARR || t->b->k == K_STRUCT) ir_bail();
        return ir_val(d, ptr_to(t->b));
    }
    ir_ty_ok(t);
    IrE e = {2, d, t};
    return e;
}

static IrE ir_call(Id *fid) {                /* the name is consumed, the '(' is next */
    Sym *s = fid->sym;
    if (!s || s->kind != SK_FUNC) ir_bail();
    Type *ft = s->ty;
    if (!ft->proto || ft->va || ft->np > 6) ir_bail();
    if (ft->ret->k != K_VOID) ir_ty_ok(ft->ret);
    for (int i = 0; i < ft->np; i++) ir_ty_ok(ft->params[i]);
    expect(P1('('));
    int *args = malloc(sizeof(int) * 8);
    int n = 0;
    if (!is_p(P1(')'))) {
        for (;;) {
            IrE a = ir_assign();
            if (n >= ft->np) { free(args); ir_bail(); }
            args[n] = ir_conv(ir_rv(a), a.ty, ft->params[n]);
            n++;
            if (!accept(P1(','))) break;
        }
    }
    expect(P1(')'));
    if (n != ft->np) { free(args); ir_bail(); }
    IrIns *i = ir_new(IR_CALL);
    i->sym = s->label; i->args = args; i->nargs = n;
    if (ft->ret->k == K_VOID) { IrE e = {3, -1, &tVOID}; return e; }
    i->d = ir_vr();
    return ir_val(i->d, ft->ret);
}

static IrE ir_incdec(IrE lv, int delta, int post) {
    if (lv.kind != 1 && lv.kind != 2) ir_bail();
    Type *t = lv.ty;
    int step = ir_isptr(t) ? ir_elem(t)->sz : 1;
    int old = ir_rv(lv);
    int copy = -1;
    if (post) { copy = ir_vr(); ir_mov(copy, old); }
    int nv = ir_norm(ir_bin(B_ADD, old, ir_const(delta * step)), t);
    if (lv.kind == 1) ir_mov(lv.v, nv);
    else { IrIns *i = ir_new(IR_STORE); i->a = lv.v; i->b = nv; i->w = (u8)(t->k == K_PTR ? 8 : t->sz); }
    return post ? ir_val(copy, t) : ir_val(nv, t);
}

static IrE ir_postfix(IrE e) {
    for (;;) {
        if (is_p(P1('['))) {
            tp++;
            IrE ix = ir_expr();
            expect(P1(']'));
            if (!ir_isptr(e.ty)) ir_bail();
            Type *el = ir_elem(e.ty);
            if (ir_isptr(ix.ty)) ir_bail();
            int b = ir_rv(e), i = ir_conv(ir_rv(ix), ix.ty, &tLONG);
            int addr = ir_bin(B_ADD, b, ir_scale(i, el->sz));
            ir_ty_ok(el);
            IrE m = {2, addr, el};
            e = m;
        } else if (is_p(P2('+', '+'))) { tp++; e = ir_incdec(e, 1, 1); }
        else if (is_p(P2('-', '-'))) { tp++; e = ir_incdec(e, -1, 1); }
        else return e;
    }
}

static IrE ir_primary(void) {
    Tok *t = &toks[tp];
    if (t->k == T_NUM) {
        tp++;
        Type *nty = t->lg ? (t->un ? &tULONG : &tLONG) : (t->un ? &tUINT : &tINT);
        return ir_val(ir_const(nty->sz == 4 ? (nty->un ? (i64)(unsigned)t->u.v : (i64)(int)t->u.v) : t->u.v), nty);
    }
    if (t->k == T_P && t->u.p == P1('(')) {
        tp++;
        IrE e = ir_expr();
        expect(P1(')'));
        return e;
    }
    if (t->k != T_ID || t->u.id->kw) ir_bail();
    if (toks[tp + 1].k == T_P && toks[tp + 1].u.p == P1('(')) {
        for (int i = ir_nlv - 1; i >= 0; i--) if (ir_lv[i].id == t->u.id) ir_bail();
        Id *f = t->u.id;
        tp++;
        return ir_call(f);
    }
    return ir_ident();
}

static IrE ir_unary(void) {
    Tok *t = &toks[tp];
    if (t->k == T_ID && t->u.id->kw == KW_SIZEOF) {
        tp++;
        Type *ty;
        if (is_p(P1('(')) && type_start_at(tp + 1)) { tp++; ty = type_name(); expect(P1(')')); }
        else { int save = ir_n; IrE e = ir_unary(); ty = e.ty; ir_n = save; }
        if (ty->k == K_ARR || ty->k == K_STRUCT || ty->k == K_FUNC || ty->sz <= 0 || ty->vtp) ir_bail();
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
                IrE e = ir_unary();
                if (ty->k == K_VOID) { ir_rv(e); IrE v = {3, -1, &tVOID}; return v; }
                ir_ty_ok(ty);
                if (e.kind == 3 || e.ty->k == K_ARR) ir_bail();
                ir_ty_ok(e.ty);
                return ir_val(ir_conv(ir_rv(e), e.ty, ty), ty);
            }
            break;
        case P1('-'): { tp++; IrE e = ir_unary(); if (ir_isptr(e.ty)) ir_bail(); Type *pt = promote(e.ty); int v = ir_conv(ir_rv(e), e.ty, pt); int z = ir_const(0); return ir_val(ir_norm(ir_bin(B_SUB, z, v), pt), pt); }
        case P1('+'): { tp++; IrE e = ir_unary(); if (ir_isptr(e.ty)) ir_bail(); Type *pt = promote(e.ty); return ir_val(ir_conv(ir_rv(e), e.ty, pt), pt); }
        case P1('~'): { tp++; IrE e = ir_unary(); if (ir_isptr(e.ty)) ir_bail(); Type *pt = promote(e.ty); int v = ir_conv(ir_rv(e), e.ty, pt); int m = ir_const(-1); return ir_val(ir_norm(ir_bin(B_XOR, v, m), pt), pt); }
        case P1('!'): {
            tp++;
            IrE e = ir_unary();
            int v = ir_rv(e), z = ir_const(0), d = ir_vr();
            IrIns *i = ir_new(IR_SETCC);
            i->d = d; i->a = v; i->b = z; i->cc = CC_E;
            return ir_val(d, &tINT);
        }
        case P1('*'): {
            tp++;
            IrE e = ir_unary();
            if (!ir_isptr(e.ty)) ir_bail();
            Type *el = ir_elem(e.ty);
            ir_ty_ok(el);
            IrE m = {2, ir_rv(e), el};
            return m;
        }
        case P1('&'): {
            tp++;
            IrE e = ir_unary();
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
    int lv = ir_rv(l), z = ir_const(0);
    ir_cjmp(andand ? CC_E : CC_NE, lv, z, Lshort);
    IrE rhs = ir_binary(andand ? 3 : 2);
    int rv = ir_rv(rhs), z2 = ir_const(0), d = ir_vr();
    IrIns *i = ir_new(IR_SETCC);
    i->d = d; i->a = rv; i->b = z2; i->cc = CC_NE;
    ir_mov(r, d);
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
static IrE ir_cond_expr(void) {
    IrE c = ir_binary(1);
    if (!is_p(P1('?'))) return c;
    tp++;
    int Lelse = nl(), Lend = nl();
    int cv = ir_rv(c), z = ir_const(0);
    ir_cjmp(CC_E, cv, z, Lelse);
    IrE a = ir_expr();
    int av = ir_rv(a);
    int r = ir_vr();
    Type *rt;
    int mark = ir_n;
    (void)mark;
    expect(P1(':'));
    /* the result type needs both arms: generate the first arm into r after seeing the second arm's type, so go through a temporary */
    int t1 = r;
    ir_mov(t1, av);
    ir_jmp(Lend);
    ir_label(Lelse);
    IrE b = ir_cond_expr();
    if (ir_isptr(a.ty) || ir_isptr(b.ty)) rt = ir_isptr(a.ty) ? a.ty : b.ty;
    else rt = arith(a.ty, b.ty);
    if (a.kind == 3 || b.kind == 3) ir_bail();
    int bv = ir_conv(ir_rv(b), b.ty, rt);
    ir_mov(r, bv);
    ir_label(Lend);
    if (rt != a.ty && !(ir_isptr(rt)) && (a.ty->sz != rt->sz || a.ty->un != rt->un)) ir_bail();      /* the first arm would need a conversion that was already emitted */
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
    if (l.kind != 1 && l.kind != 2) ir_bail();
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
static void ir_cond_jump(int lab, int when) {
    IrE e = ir_expr();
    int v = ir_rv(e);
    if (ir_n > 0 && ir_a[ir_n - 1].op == IR_SETCC && ir_a[ir_n - 1].d == v) {
        IrIns s = ir_a[--ir_n];
        ir_cjmp(when ? s.cc : cc_inv(s.cc), s.a, s.b, lab);
        return;
    }
    int z = ir_const(0);
    ir_cjmp(when ? CC_NE : CC_E, v, z, lab);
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
static void ir_decl(void) {
    int storage;
    Type *base = declspec(&storage);
    if (storage != 0 && storage != KW_REGISTER) ir_bail();
    if (accept(P1(';'))) return;
    for (;;) {
        Decl d = declarator(base);
        if (!d.name) ir_bail();
        ir_ty_ok(d.ty);
        if (ir_nlv >= 500) ir_bail();
        int v = ir_vr();
        ir_lv[ir_nlv].id = d.name; ir_lv[ir_nlv].ty = d.ty; ir_lv[ir_nlv].v = v;
        ir_nlv++;
        if (accept(P1('='))) {
            IrE e = ir_assign();
            if (e.kind == 3) ir_bail();
            ir_mov(v, ir_conv(ir_rv(e), e.ty, d.ty));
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
                else { IrE e = ir_expr(); if (e.kind != 3) ir_rv(e); expect(P1(';')); }
            }
            int Lbody = nl(), Lcont = nl(), Lcond = nl(), Lend = nl();
            int c0 = ir_n, cn = 0, sn = 0;
            IrIns *cs = NULL, *ss = NULL;
            int hascond = !is_p(P1(';'));
            if (hascond) ir_cond_jump(Lbody, 1); else ir_jmp(Lbody);
            cs = ir_cut(c0, &cn);
            expect(P1(';'));
            int s0 = ir_n;
            if (!is_p(P1(')'))) { IrE e = ir_expr(); if (e.kind != 3) ir_rv(e); }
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
        case KW_BREAK: tp++; expect(P1(';')); if (!ir_ld) ir_bail(); ir_jmp(ir_brk[ir_ld - 1]); return;
        case KW_CONTINUE: tp++; expect(P1(';')); if (!ir_ld) ir_bail(); ir_jmp(ir_cnt[ir_ld - 1]); return;
        case KW_RETURN: {
            tp++;
            IrIns *i;
            if (accept(P1(';'))) { if (ir_ret->k != K_VOID) ir_bail(); i = ir_new(IR_RET); return; }
            IrE e = ir_expr();
            expect(P1(';'));
            if (ir_ret->k == K_VOID || e.kind == 3) ir_bail();
            int v = ir_conv(ir_rv(e), e.ty, ir_ret);
            i = ir_new(IR_RET);
            i->a = v;
            return;
        }
        default: break;
        }
    }
    if (type_start_at(tp)) { ir_decl(); return; }
    IrE e = ir_expr();
    if (e.kind != 3) ir_rv(e);
    expect(P1(';'));
}

/* ---- emission: every virtual register has a frame slot ---- */
static int ir_slot(int v) { return -8 * (v + 1); }
static void ir_ldv(int r, int v) { i_ld(r, RBP, ir_slot(v), LD_Q); }
static void ir_stv(int v, int r) { i_st(RBP, ir_slot(v), r, 8); }
static void ir_emit(IrIns *i, int lret) {
    switch (i->op) {
    case IR_CONST: i_mov_ri(RAX, i->imm); ir_stv(i->d, RAX); break;
    case IR_MOV: ir_ldv(RAX, i->a); ir_stv(i->d, RAX); break;
    case IR_BIN:
        ir_ldv(RAX, i->a); ir_ldv(RCX, i->b);
        switch (i->k) {
        case B_ADD: i_alu(A_ADD, RAX, RCX); break;
        case B_SUB: i_alu(A_SUB, RAX, RCX); break;
        case B_AND: i_alu(A_AND, RAX, RCX); break;
        case B_OR: i_alu(A_OR, RAX, RCX); break;
        case B_XOR: i_alu(A_XOR, RAX, RCX); break;
        case B_MUL: i_imul(RAX, RCX); break;
        case B_SHL: i_shift(S_SHL); break;
        case B_SHR: i_shift(S_SHR); break;
        case B_SAR: i_shift(S_SAR); break;
        case B_DIV: case B_MOD: i_cqo(); i_unary(U_IDIV, RCX); if (i->k == B_MOD) i_mov_rr(RAX, RDX); break;
        default: B(0x31); B(0xD2); i_unary(U_DIV, RCX); if (i->k == B_UMOD) i_mov_rr(RAX, RDX); break;
        }
        ir_stv(i->d, RAX);
        break;
    case IR_EXT: ir_ldv(RAX, i->a); i_ext(i->w, !i->sg, RAX); ir_stv(i->d, RAX); break;
    case IR_SETCC: ir_ldv(RAX, i->a); ir_ldv(RCX, i->b); i_alu(A_CMP, RAX, RCX); i_setcc(i->cc); i_movzx_al(); ir_stv(i->d, RAX); break;
    case IR_CJMP: ir_ldv(RAX, i->a); ir_ldv(RCX, i->b); i_alu(A_CMP, RAX, RCX); i_jcc(i->cc, i->lab); break;
    case IR_JMP: i_jmp(i->lab); break;
    case IR_LABEL: lab(i->lab); break;
    case IR_LOAD: ir_ldv(RAX, i->a); i_ld(RAX, RAX, i->imm, i->k); ir_stv(i->d, RAX); break;
    case IR_STORE: ir_ldv(RAX, i->a); ir_ldv(RCX, i->b); i_st(RAX, i->imm, RCX, i->w); break;
    case IR_ADDRSYM: i_mov_sym(RAX, i->sym); ir_stv(i->d, RAX); break;
    case IR_CALL:
        for (int k = 0; k < i->nargs; k++) ir_ldv(ARG_REGS[k], i->args[k]);
        i_call_sym(i->sym);
        if (i->d >= 0) ir_stv(i->d, RAX);
        break;
    case IR_RET: if (i->a >= 0) ir_ldv(RAX, i->a); i_jmp(lret); break;
    }
}

/* Try the IR path for the function whose '{' is the current token. Returns 1 when the function was compiled. */
static int ir_function(Id *name, Type *ft, Id **pnames, int storage) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("LPCC_IR"); on = e && *e == '1'; }
    if (getenv("LPCC_IR_STAT")) fprintf(stderr, "try %s on=%d opt=%d\n", name->s, on, lpcc_opt);
    if (!on || lpcc_san || lpcc_opt < 1 || !is_p(P1('{')) || ft->va || ft->np > 6) return 0;
    if (ft->ret->k != K_VOID && !ir_scalar(ft->ret)) return 0;
    if (!ir_subset_ok(tp)) return 0;
    int save_tp = tp, save_lab = labpos.n, save_fixl = fixl.n;
    ir_n = 0; ir_nv = 0; ir_nlv = 0; ir_ld = 0; ir_ret = ft->ret;
    if (setjmp(ir_jb)) {
        ir_err_jb = NULL;
        tp = save_tp; labpos.n = save_lab; fixl.n = save_fixl;
        for (int i = 0; i < ir_n; i++) free(ir_a[i].args);
        return 0;
    }
    ir_err_jb = &ir_jb;
    for (int i = 0; i < ft->np; i++) {
        ir_ty_ok(ft->params[i]);
        int v = ir_vr();
        if (pnames[i]) { ir_lv[ir_nlv].id = pnames[i]; ir_lv[ir_nlv].ty = ft->params[i]; ir_lv[ir_nlv].v = v; ir_nlv++; }
    }
    for (int i = 0; i < ft->np; i++) {
        Type *pt = ft->params[i];
        if (pt->k != K_PTR && pt->sz < 8) { IrIns *x = ir_new(IR_EXT); x->d = i; x->a = i; x->w = (u8)(pt->sz * 8); x->sg = (u8)!pt->un; }
    }
    tp++;                                   /* the '{' */
    ir_block();
    if (name == ID_main) { IrIns *r = ir_new(IR_RET); r->a = ir_const(0); r = &ir_a[ir_n - 1]; IrIns tmp = ir_a[ir_n - 1], c = ir_a[ir_n - 2]; ir_a[ir_n - 2] = tmp; ir_a[ir_n - 1] = c; (void)r; }
    ir_err_jb = NULL;
    /* ---- emit ---- */
    fn_lab0 = labpos.n; fn_fixs0 = fixs.n;
    int lret = nl();
    sdepth = 0; frame = 8;
    sop_end = -1; ldr_end = -2; set_end = -1; movi_end = -1; zext_end = -1; sld_end = -1; ad_end = -1; last_lab = -1; m_idx = -1;
    Id *flab = lab_f(name);
    def_label(flab, 1, cpos());
    if (storage == KW_STATIC) flab->lstatic = 1;
    i_push(RBP);
    sdepth = 0;
    i_mov_rr(RBP, RSP);
    B(0x48); B(0x81); B(0xEC);
    int patch = clen;
    B4(0);
    for (int i = 0; i < ft->np; i++) ir_stv(i, ARG_REGS[i]);
    for (int i = 0; i < ir_n; i++) ir_emit(&ir_a[i], lret);
    lab(lret);
    i_mov_rr(RSP, RBP);
    i_pop(RBP);
    i_ret();
    put32(code, patch, align_up(ir_nv * 8, 16));
    for (int i = 0; i < ir_n; i++) free(ir_a[i].args);
    end_function();
    if (getenv("LPCC_IR_STAT")) fprintf(stderr, "ir: %s\n", name->s);
    return 1;
}
