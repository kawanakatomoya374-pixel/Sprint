/* Compiler: expressions. */
#include "compiler_int.h"

/* expressions                                                       */
/* ---------------------------------------------------------------- */

int binop_code(int tk) {
    switch (tk) {
    case TK_PLUS: case TK_PLUSEQ: return OP_ADD;
    case TK_MINUS: case TK_MINUSEQ: return OP_SUB;
    case TK_STAR: case TK_STAREQ: return OP_MUL;
    case TK_SLASH: case TK_SLASHEQ: return OP_DIV;
    case TK_SLASHSLASH: case TK_SLASHSLASHEQ: return OP_FLOOR_DIV;
    case TK_PERCENT: case TK_PERCENTEQ: return OP_MOD;
    case TK_STARSTAR: case TK_STARSTAREQ: return OP_POW;
    case TK_AMP: case TK_AMPEQ: return OP_BAND;
    case TK_PIPE: case TK_PIPEEQ: return OP_BOR;
    case TK_CARET: case TK_CARETEQ: return OP_BXOR;
    case TK_SHL: case TK_SHLEQ: return OP_SHL;
    case TK_SHR: case TK_SHREQ: return OP_SHR;
    case TK_EQEQ: return OP_EQ;
    case TK_NE: return OP_NE;
    case TK_LT: return OP_LT;
    case TK_LE: return OP_LE;
    case TK_GT: return OP_GT;
    case TK_GE: return OP_GE;
    default: return -1;
    }
}

void emit_int(Comp *c, int64_t v) {
    if (v >= -32768 && v <= 32767) {
        emit_op(c, OP_SMALLINT, 1);
        e16(c, (unsigned)(uint16_t)(int16_t)v);
    } else {
        op_u16(c, OP_CONST, (unsigned)add_const(c, v_int(v)), 1);
    }
}

static void collect_concat(Node *n, Node **out, int *cnt, int cap) {
    if (n->kind == N_BINARY && n->op == TK_DOTDOT) {
        collect_concat(n->a, out, cnt, cap);
        if (*cnt < cap) out[(*cnt)++] = n->b;
    } else if (*cnt < cap) {
        out[(*cnt)++] = n;
    }
}

static int count_concat(const Node *n) {
    if (n->kind == N_BINARY && n->op == TK_DOTDOT) return count_concat(n->a) + 1;
    return 1;
}

void check_member(Comp *c, const Node *obj, const Node *m) {
    /* `m.name` where m is an `import m` binding: verify at compile time (SPEC 5.3) */
    if (obj->kind != N_NAME) return;
    Res r = resolve_name(c, obj);
    if (r.kind != R_MODULE || !r.modname) return;
    const ModDesc *md = lib_find_module(c->vm, r.modname, strlen(r.modname));
    if (md && !lib_module_has(md, m->str, m->slen))
        cerr(c, m, "NameError", E_NAME, "module '%s' has no export '%s'", r.modname, m->str);
}

/* Named arguments whose places are known here: they come in parameter order, and every parameter they skip has a literal default, which is
 * passed as $ncall would pass it. Anything else, including every case $ncall reports as an error, is left to $ncall. */
static int literal_node(const Node *d) {
    if (d && d->kind == N_UNARY && d->op == TK_MINUS) return d->a->kind == N_INT || d->a->kind == N_FLOAT;
    return d && (d->kind == N_INT || d->kind == N_FLOAT || d->kind == N_STRING || d->kind == N_NIL || d->kind == N_TRUE || d->kind == N_FALSE);
}
static int param_is(const Node *prm, const Node *key) {
    return prm->decl->len == key->slen && memcmp(prm->decl->name, key->str, key->slen) == 0;
}
/* the number of arguments of the positional call of fn (whose first `off` parameters the caller does not write), or -1 */
static int named_layout(const Node *fn, int off, const Node *pos, const Node *named) {
    if (fn->c || fn->n < off || pos->n > fn->n - off) return -1;
    int next = pos->n + off, gaps = 0, all_literal = 1;
    for (int i = off; i < fn->n; i++) if (fn->list[i]->a && !literal_node(fn->list[i]->a)) all_literal = 0;
    for (int q = 0; q < named->n; q += 2) {
        int idx = next;
        while (idx < fn->n && !param_is(fn->list[idx], named->list[q])) {
            if (!literal_node(fn->list[idx]->a)) return -1;      /* a skipped parameter without a literal default */
            idx++;
        }
        if (idx >= fn->n) return -1;                             /* unknown, repeated or out of order */
        gaps += idx - next;
        next = idx + 1;
    }
    if (gaps && !all_literal) return -1;
    for (int i = next; i < fn->n; i++) if (!fn->list[i]->a) return -1;   /* a required parameter is missing */
    if (all_literal) next = fn->n;                               /* the defaults at the end are passed, too: the callee is entered past its default prologue */
    return next - off > 250 ? -1 : next - off;
}
static void named_args(Comp *c, const Node *fn, int off, int argc, const Node *pos, const Node *named) {
    for (int i = 0; i < pos->n; i++) expr(c, pos->list[i]);
    for (int i = pos->n, q = 0; i < argc; i++) {
        if (q < named->n && param_is(fn->list[i + off], named->list[q])) { expr(c, named->list[q + 1]); q += 2; }
        else expr(c, fn->list[i + off]->a);
    }
}
/* the `spec` constant of INVOKE_NAMED (see named_match); malloc'ed */
static char *named_spec(const Node *fn, int argc, const Node *pos, const Node *named, size_t *len) {
    size_t cap = (size_t)argc + 1U, o = 0;
    for (int i = 0; i < fn->n; i++) cap += fn->list[i]->decl->len + 18U + (fn->list[i]->a && fn->list[i]->a->kind == N_STRING ? fn->list[i]->a->slen : 0U);
    char *b = xrealloc(NULL, cap);
    for (int i = 0, q = 0; i < argc; i++) {
        if (i < pos->n) b[o++] = 'p';
        else if (q < named->n && param_is(fn->list[i + 1], named->list[q])) { b[o++] = 'n'; q += 2; }
        else b[o++] = 'd';
    }
    b[o++] = 1;
    for (int i = 0; i < fn->n; i++) {
        memcpy(b + o, fn->list[i]->decl->name, fn->list[i]->decl->len);
        o += fn->list[i]->decl->len;
        b[o++] = 2;
    }
    for (int i = 0; i < argc; i++) {
        if (b[i] != 'd') continue;
        const Node *d = fn->list[i + 1]->a;
        const int neg = d->kind == N_UNARY;
        if (neg) d = d->a;
        if (d->kind == N_INT) {
            const int64_t v = neg ? -d->ival : d->ival;
            b[o++] = ND_INT; named_hex(b + o, (uint64_t)v); o += 16;
        } else if (d->kind == N_FLOAT) {
            const double v = neg ? -d->fval : d->fval;
            uint64_t bits;
            memcpy(&bits, &v, sizeof bits);
            b[o++] = ND_FLOAT; named_hex(b + o, bits); o += 16;
        } else if (d->kind == N_STRING) {
            b[o++] = ND_STR; named_hex(b + o, d->slen); o += 16;
            memcpy(b + o, d->str, d->slen); o += d->slen;
        } else b[o++] = d->kind == N_NIL ? ND_NIL : d->kind == N_TRUE ? ND_TRUE : ND_FALSE;
    }
    *len = o;
    return b;
}
/* o.m(a, k = v) where the classes of this module that have a method m agree on its parameters: INVOKE_NAMED, which is an ordinary method call
 * when the receiver's method has those parameters and calls $ncall when it has not */
static int compile_named_method(Comp *c, const Node *n, Node *target, const Node *meth, const Node *pos, const Node *named) {
    if (!c->root) return 0;
    if (target->kind == N_NAME) {
        const Res r = resolve_name(c, target);
        if (r.kind == R_LINK || (r.kind == R_MODULE && (r.user_mod >= 0 || r.modname))) return 0;
    }
    const Node *fn = NULL;
    int argc = 0;
    size_t slen = 0;
    char *spec = NULL;
    for (int i = 0; i < c->root->n; i++) {
        const Node *k = c->root->list[i];
        if (k->kind != S_CLASS) continue;
        for (int j = 0; j < k->n; j++) {
            const Node *m = k->list[j];
            if (m->kind != S_FUNC || m->slen != meth->slen || memcmp(m->str, meth->str, m->slen) != 0) continue;
            const int ac = named_layout(m->a, 1, pos, named);
            size_t l = 0;
            char *sp = ac < 0 ? NULL : named_spec(m->a, ac, pos, named, &l);
            const int differs = !sp || (spec && (l != slen || memcmp(sp, spec, l) != 0));
            if (differs || spec) free(sp);
            if (differs) { free(spec); return 0; }
            if (!spec) { spec = sp; slen = l; fn = m->a; argc = ac; }
        }
    }
    if (!spec) return 0;
    const int sk = str_const(c, spec, slen);
    free(spec);
    expr(c, target);
    named_args(c, fn, 1, argc, pos, named);
    setpos(c, n);
    const int nk = str_const(c, meth->str, meth->slen);
    emit_op(c, OP_INVOKE_NAMED, -argc);
    e16(c, (unsigned)nk);
    e8(c, (unsigned)argc);
    e16(c, (unsigned)sk);
    return 1;
}
static int compile_named_direct(Comp *c, Node *n) {
    if (n->flag || n->n != 4 || n->a->kind != N_NAME || n->a->slen != 6 || memcmp(n->a->str, "$ncall", 6) != 0) return 0;
    Node *target = n->list[0], *meth = n->list[1], *pos = n->list[2], *named = n->list[3];
    if (meth->kind == N_STRING) return compile_named_method(c, n, target, meth, pos, named);
    if (target->kind != N_NAME) return 0;
    Res r = resolve_name(c, target);
    if (r.kind != R_MODULE || r.idx < c->dup_floor || r.idx >= c->nmv) return 0;
    /* a top-level func of this module is a constant */
    const Node *fn = c->mv[r.idx].fndecl;
    const int argc = fn ? named_layout(fn, 0, pos, named) : -1;
    if (argc < 0) return 0;
    expr(c, target);
    named_args(c, fn, 0, argc, pos, named);
    setpos(c, n);
    op_u8(c, OP_CALL, (unsigned)argc, -argc);
    return 1;
}
static void compile_call(Comp *c, Node *n) {
    if (compile_named_direct(c, n)) return;
    Node *callee = n->a;
    int spread = n->flag;
    int fixed = spread ? n->n - 1 : n->n;
    if (n->n > 255 || fixed > 254) cerr(c, n, "ParseError", E_PARSE, "too many arguments (limit 255)");
    if (callee->kind == N_MEMBER && member_user_slot(c, callee->a, callee) < 0) {
        check_member(c, callee->a, callee);
        expr(c, callee->a);
        for (int i = 0; i < fixed; i++) expr(c, n->list[i]);
        if (spread) expr(c, n->list[n->n - 1]);
        setpos(c, n);
        int nameidx = str_const(c, callee->str, callee->slen);
        emit_op(c, spread ? OP_INVOKE_SPREAD : OP_INVOKE, spread ? -(fixed + 1) : -fixed);
        e16(c, (unsigned)nameidx);
        e8(c, (unsigned)fixed);
        return;
    }
    expr(c, callee);
    for (int i = 0; i < fixed; i++) expr(c, n->list[i]);
    if (spread) expr(c, n->list[n->n - 1]);
    setpos(c, n);
    op_u8(c, spread ? OP_CALL_SPREAD : OP_CALL, (unsigned)fixed, spread ? -(fixed + 1) : -fixed);
}

void expr(Comp *c, Node *n) {
    switch (n->kind) {
    case N_NIL: setpos(c, n); op0(c, OP_NIL, 1); break;
    case N_TRUE: setpos(c, n); op0(c, OP_TRUE, 1); break;
    case N_FALSE: setpos(c, n); op0(c, OP_FALSE, 1); break;
    case N_INT: setpos(c, n); emit_int(c, n->ival); break;
    case N_FLOAT: setpos(c, n); op_u16(c, OP_CONST, (unsigned)add_const(c, v_float(n->fval)), 1); break;
    case N_STRING: setpos(c, n); emit_const_str(c, n->str, n->slen); break;
    case N_NAME: {
        const Node *lit = name_literal(c, n);
        if (lit && lit->kind != N_TABLE) {
            Node k = *lit;
            k.line = n->line; k.col = n->col;
            expr(c, &k);
            break;
        }
        setpos(c, n);
        Res nr = resolve_name(c, n);
        if (nr.kind == R_MODULE && nr.user_mod >= 0)
            cerr(c, n, "TypeError", E_TYPE, "module '%s' can only be used as '%s.name' in this build", n->str, n->str);
        emit_load(c, nr);
        break;
    }
    case N_ARRAY:
        for (int i = 0; i < n->n; i++) expr(c, n->list[i]);
        if (n->n > 65535) cerr(c, n, "ParseError", E_PARSE, "array literal too large");
        setpos(c, n);
        op_u16(c, OP_NEW_ARRAY, (unsigned)n->n, 1 - n->n);
        break;
    case N_TABLE: {
        int pairs = n->n / 2;
        if (pairs > 32767) cerr(c, n, "ParseError", E_PARSE, "table literal too large");
        for (int i = 0; i < n->n; i++) expr(c, n->list[i]);
        setpos(c, n);
        op_u16(c, OP_NEW_TABLE, (unsigned)pairs, 1 - n->n);
        break;
    }
    case N_FUNC: {
        int idx = compile_func(c, n, NULL);
        setpos(c, n);
        emit_op(c, OP_CLOSURE, 1);
        e32(c, (uint32_t)idx);
        break;
    }
    case N_UNARY:
        if (n->op == TK_MINUS && n->a->kind == N_INT) { setpos(c, n); emit_int(c, -n->a->ival); break; }
        if (n->op == TK_MINUS && n->a->kind == N_FLOAT) {
            setpos(c, n);
            op_u16(c, OP_CONST, (unsigned)add_const(c, v_float(-n->a->fval)), 1);
            break;
        }
        expr(c, n->a);
        setpos(c, n);
        op0(c, n->op == TK_MINUS ? OP_NEG : n->op == TK_TILDE ? OP_BNOT : OP_NOT, 0);
        break;
    case N_BINARY: {
        if (n->op == TK_DOTDOT) {
            int total = count_concat(n);
            Node **ops = malloc(sizeof(Node *) * (size_t)total);
            if (!ops) exit(14);
            front_push(c->F, front_free_ptr, ops);
            int cnt = 0;
            collect_concat(n, ops, &cnt, total);
            int i = 0;
            int first = 1;
            while (i < cnt) {
                int take = first ? (cnt - i > 255 ? 255 : cnt - i) : (cnt - i > 254 ? 254 : cnt - i);
                for (int k = 0; k < take; k++) expr(c, ops[i + k]);
                i += take;
                int total_ops = take + (first ? 0 : 1);
                setpos(c, n);
                emit_op(c, OP_CONCAT, 1 - total_ops);
                e8(c, (unsigned)total_ops);
                first = 0;
            }
            front_pop(c->F);
            free(ops);
            break;
        }
        expr(c, n->a);
        expr(c, n->b);
        setpos(c, n);
        op0(c, binop_code(n->op), -1);
        break;
    }
    case N_AND:
    case N_OR: {
        expr(c, n->a);
        setpos(c, n);
        uint32_t j = jump_fwd(c, n->kind == N_AND ? OP_JUMP_IF_FALSE_OR_POP : OP_JUMP_IF_TRUE_OR_POP, -1);
        expr(c, n->b);
        patch_here(c, j);
        break;
    }
    case N_SEQ: /* comprehension: statements, then the result expression (SPEC 11.5) */
        begin_scope(c);
        block_stmts(c, n->a);
        expr(c, n->b);
        end_scope(c);
        break;
    case N_WALRUS: {   /* name := e : e is the value; it is also stored in `name` (an existing variable, else a new one in this scope) */
        expr(c, n->b);
        op0(c, OP_DUP, 1);
        setpos(c, n);
        if (name_is_visible(c, n->a)) {
            Res r = resolve_name(c, n->a);
            if (r.is_const || r.kind == R_LINK) cerr(c, n, "ConstError", E_CONST, "cannot assign to constant '%s'", n->a->str);
            emit_store(c, r);
        } else {
            bind_new_var(c, n, n->decl);
        }
        break;
    }
    case N_COALESCE: {
        /* a ?? b : a unless a is nil (b is evaluated only then) */
        expr(c, n->a);
        op0(c, OP_DUP, 1);
        op0(c, OP_NIL, 1);
        op0(c, OP_NE, -1);
        setpos(c, n);
        uint32_t j = jump_fwd(c, OP_JUMP_IF_TRUE, -1);
        op0(c, OP_POP, -1);
        expr(c, n->b);
        patch_here(c, j);
        break;
    }
    case N_COND: {
        expr(c, n->a);
        setpos(c, n);
        uint32_t jf = jump_fwd(c, OP_JUMP_IF_FALSE, -1);
        expr(c, n->b);
        uint32_t je = jump_fwd(c, OP_JUMP, 0);
        c->fs->depth -= 1;
        patch_here(c, jf);
        expr(c, n->c);
        patch_here(c, je);
        break;
    }
    case N_CALL: compile_call(c, n); break;
    case N_SUPER_CALL: compile_super_call(c, n); break;
    case N_SUPER_METHOD: compile_super_method(c, n); break;
    case N_INDEX:
        expr(c, n->a);
        expr(c, n->b);
        setpos(c, n);
        op0(c, OP_GET_INDEX, -1);
        break;
    case N_MEMBER: {
        const Node *en = name_literal(c, n->a);
        if (en && en->kind == N_TABLE) {   /* Color.Red */
            const Node *val = NULL;
            for (int i = 0; i + 1 < en->n; i += 2) if (en->list[i]->slen == n->slen && memcmp(en->list[i]->str, n->str, n->slen) == 0) val = en->list[i + 1];
            if (val) { setpos(c, n); emit_int(c, val->ival); break; }
        }
        int us = member_user_slot(c, n->a, n);
        if (us >= 0) {
            setpos(c, n);
            op_u16(c, OP_LOAD_MODULE, (unsigned)us, 1);
            break;
        }
        check_member(c, n->a, n);
        expr(c, n->a);
        setpos(c, n);
        op_u16(c, OP_GET_MEMBER, (unsigned)str_const(c, n->str, n->slen), 0);
        break;
    }
    default:
        cerr(c, n, "ParseError", E_PARSE, "internal: unexpected expression node %d", n->kind);
    }
}

/* ---------------------------------------------------------------- */
