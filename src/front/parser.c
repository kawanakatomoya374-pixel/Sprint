/* Parser: names, function literals, statements, patterns and the program entry point. */
#include "parser_int.h"

static Node *statement(Parser *P);
static Node *block(Parser *P);

static Node *dname(Parser *P, const Token *t, const char *s, size_t n);
static Node *parse_match_x(Parser *P, const char *res, size_t reslen);
static Node *parse_pattern(Parser *P);

/* ---------------------------------------------------------------- */
/* names                                                             */
/* ---------------------------------------------------------------- */
void perr_at(Parser *P, const Token *t, const char *fmt, ...) {
    char msg[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    front_error(P->F, "ParseError", E_PARSE, t->line, t->col, t->offset, "%s", msg);
}

int is_name_tok(int k) { return k == TK_IDENT || (k >= TK_KW_AND && k < TK_KW_END_); }

const Token *expect_name(Parser *P, const char *what) {
    if (!is_name_tok(cur(P)->kind)) perr_at(P, cur(P), "expected %s, found %s", what, tok_name(cur(P)->kind));
    return advance(P);
}


/* ---------------------------------------------------------------- */
/* functions                                                         */
/* ---------------------------------------------------------------- */
Node *parse_func_rest(Parser *P, const Token *ftok, const Token *name, int lambda) {
    const int nopipe = P->lam_nopipe;
    P->lam_nopipe = 0;
    Node *f = mk(P, N_FUNC, ftok);
    if (name) {
        f->str = arena_strndup(P->A, name->s, name->len);
        f->slen = name->len;
    }
    expect(P, TK_LPAREN, "'('");
    NodeVec ps = {0};
    int seen_default = 0;
    while (!at(P, TK_RPAREN)) {
        if (at(P, TK_ELLIPSIS)) {
            advance(P);
            const Token *rt = expect(P, TK_IDENT, "rest parameter name");
            Node *r = mk(P, N_NAME, rt);
            r->str = arena_strndup(P->A, rt->s, rt->len);
            r->slen = rt->len;
            r->decl = mkdecl(P, rt->s, rt->len, 0);
            f->c = r;
            accept(P, TK_COMMA);
            if (!at(P, TK_RPAREN)) perr_at(P, cur(P), "rest parameter must be last");
            break;
        }
        const Token *pt = expect(P, TK_IDENT, "parameter name");
        Node *pn = mk(P, N_NAME, pt);
        pn->str = arena_strndup(P->A, pt->s, pt->len);
        pn->slen = pt->len;
        pn->decl = mkdecl(P, pt->s, pt->len, 0);
        for (int i = 0; i < ps.n; i++)
            if (ps.v[i]->slen == pn->slen && memcmp(ps.v[i]->str, pn->str, pn->slen) == 0)
                perr_at(P, pt, "duplicate parameter '%s'", pn->str);
        if (accept(P, TK_ASSIGN)) {
            pn->a = expression(P);
            seen_default = 1;
        } else if (seen_default) {
            perr_at(P, pt, "parameter without default follows parameter with default");
        }
        nv_push(P, &ps, pn);
        if (!accept(P, TK_COMMA)) break;
    }
    expect(P, TK_RPAREN, "')'");
    if (f->c) {
        for (int i = 0; i < ps.n; i++)
            if (ps.v[i]->slen == f->c->slen && memcmp(ps.v[i]->str, f->c->str, f->c->slen) == 0)
                perr_at(P, cur(P), "duplicate parameter '%s'", f->c->str);
    }
    f->list = ps.v;
    f->n = ps.n;
    if (lambda == 2) {
        expect(P, TK_FATARROW, "'=>' before lambda body");
        f->flag = 1;
        f->a = nopipe ? expr_nopipe(P) : expression(P);
    } else if (lambda) {
        expect(P, TK_COLON, "':' before lambda body");
        f->flag = 1;
        f->a = expression(P);
    } else {
        f->a = block(P);
    }
    return f;
}

/* ---------------------------------------------------------------- */
/* statements                                                        */
/* ---------------------------------------------------------------- */
static Node *block(Parser *P) {
    const Token *t = expect(P, TK_COLON, "':'");
    expect(P, TK_NEWLINE, "newline after ':'");
    expect(P, TK_INDENT, "an indented block");
    enter(P);
    Node *b = mk(P, N_NIL, t);
    b->kind = S_BLOCK;
    NodeVec v = {0};
    while (!at(P, TK_DEDENT) && !at(P, TK_EOF)) nv_push(P, &v, statement(P));
    if (!accept(P, TK_DEDENT)) perr_at(P, cur(P), "unexpected end of file in block");
    leave(P);
    b->list = v.v;
    b->n = v.n;
    return b;
}

Node *make_name(Parser *P, const Token *t) {
    Node *n = mk(P, N_NAME, t);
    n->str = arena_strndup(P->A, t->s, t->len);
    n->slen = t->len;
    return n;
}

static void end_simple(Parser *P) {
    if (P->pending_nl) { P->pending_nl = 0; return; }
    if (at(P, TK_NEWLINE)) { advance(P); return; }
    if (at(P, TK_EOF)) return;
    perr_at(P, cur(P), "expected end of line, found %s", tok_name(cur(P)->kind));
}

static int is_assign_op(int k) {
    return k == TK_ASSIGN || k == TK_PLUSEQ || k == TK_MINUSEQ || k == TK_STAREQ ||
           k == TK_SLASHEQ || k == TK_SLASHSLASHEQ || k == TK_PERCENTEQ || k == TK_DOTDOTEQ ||
           k == TK_STARSTAREQ || k == TK_AMPEQ || k == TK_PIPEEQ || k == TK_CARETEQ || k == TK_SHLEQ || k == TK_SHREQ;
}


/* ---------------------------------------------------------------- */
/* match                                                             */
/* ---------------------------------------------------------------- */
static Node *parse_pattern1(Parser *P) {
    const Token *t = cur(P);
    enter(P);
    Node *n;
    switch (t->kind) {
    case TK_MINUS: {
        advance(P);
        const Token *num = cur(P);
        Node *lit;
        if (num->kind == TK_INT) {
            advance(P);
            lit = mk(P, N_INT, num);
            lit->ival = num->big ? INT64_MIN : -num->ival;
        } else if (num->kind == TK_FLOAT) {
            advance(P);
            lit = mk(P, N_FLOAT, num);
            lit->fval = -num->fval;
        } else {
            perr_at(P, num, "expected a number after '-' in pattern");
        }
        n = mk(P, P_LIT, t);
        n->a = lit;
        break;
    }
    case TK_INT: case TK_FLOAT: case TK_STRING: case TK_KW_TRUE: case TK_KW_FALSE: case TK_KW_NIL:
        n = mk(P, P_LIT, t);
        n->a = primary(P);
        break;
    case TK_IDENT:
        advance(P);
        if (t->len == 1 && t->s[0] == '_') {
            n = mk(P, P_WILD, t);
        } else {
            n = mk(P, P_BIND, t);
            n->decl = mkdecl(P, t->s, t->len, 0);
        }
        break;
    case TK_LBRACK: {
        advance(P);
        n = mk(P, P_ARRAY, t);
        NodeVec v = {0};
        while (!at(P, TK_RBRACK)) {
            nv_push(P, &v, parse_pattern(P));
            if (!accept(P, TK_COMMA)) break;
        }
        expect(P, TK_RBRACK, "']'");
        n->list = v.v;
        n->n = v.n;
        break;
    }
    case TK_LBRACE: {
        advance(P);
        n = mk(P, P_TABLE, t);
        NodeVec v = {0};
        while (!at(P, TK_RBRACE)) {
            const Token *k = cur(P);
            Node *e = mk(P, P_ENTRY, k);
            if (k->kind == TK_STRING) {
                advance(P);
                e->str = arena_strndup(P->A, k->sval, k->slen);
                e->slen = k->slen;
            } else {
                const Token *kt = expect_name(P, "pattern key");
                e->str = arena_strndup(P->A, kt->s, kt->len);
                e->slen = kt->len;
            }
            expect(P, TK_COLON, "':'");
            e->a = parse_pattern(P);
            nv_push(P, &v, e);
            if (!accept(P, TK_COMMA)) break;
        }
        expect(P, TK_RBRACE, "'}'");
        n->list = v.v;
        n->n = v.n;
        break;
    }
    default:
        perr_at(P, t, "expected a pattern, found %s", tok_name(t->kind));
    }
    leave(P);
    return n;
}

/* pattern: literal, `lo..hi` (inclusive range) or `a | b | ...` (alternatives of literals/ranges). */
static Node *parse_pattern(Parser *P) {
    const Token *t = cur(P);
    Node *p = parse_pattern1(P);
    if (p->kind == P_LIT && at(P, TK_DOTDOT)) {
        advance(P);
        Node *hi = parse_pattern1(P);
        if (hi->kind != P_LIT) perr_at(P, t, "the end of a range pattern must be a number or string literal");
        Node *r = mk(P, P_RANGE, t);
        r->a = p->a;
        r->b = hi->a;
        r->c = dname(P, t, "$inrange", 8);
        p = r;
    }
    if (at(P, TK_PIPE)) {
        if (p->kind != P_LIT && p->kind != P_RANGE) perr_at(P, t, "'|' alternatives must be literals or ranges");
        NodeVec v = {0};
        nv_push(P, &v, p);
        while (accept(P, TK_PIPE)) {
            const Token *at_ = cur(P);
            Node *q = parse_pattern1(P);
            if (q->kind == P_LIT && at(P, TK_DOTDOT)) {
                advance(P);
                Node *hi = parse_pattern1(P);
                if (hi->kind != P_LIT) perr_at(P, at_, "the end of a range pattern must be a literal");
                Node *r = mk(P, P_RANGE, at_);
                r->a = q->a;
                r->b = hi->a;
                r->c = dname(P, at_, "$inrange", 8);
                q = r;
            }
            if (q->kind != P_LIT && q->kind != P_RANGE) perr_at(P, at_, "'|' alternatives must be literals or ranges");
            nv_push(P, &v, q);
        }
        Node *o = mk(P, P_OR, t);
        o->list = v.v;
        o->n = v.n;
        p = o;
    }
    return p;
}

static Node *parse_match(Parser *P) { return parse_match_x(P, NULL, 0); }

/* match statement; with `res` it is a match expression whose arms are `case p => e` and
 * assign e to the hidden variable `res` (SPEC 11.4). */
static Node *parse_match_x(Parser *P, const char *res, size_t reslen) {
    const Token *t = advance(P); /* match */
    Node *n = mk(P, S_MATCH, t);
    n->a = expression(P);
    expect(P, TK_COLON, "':'");
    expect(P, TK_NEWLINE, "newline after ':'");
    expect(P, TK_INDENT, "an indented block of 'case' clauses");
    NodeVec v = {0};
    while (at(P, TK_KW_CASE)) {
        const Token *ct = advance(P);
        Node *cs = mk(P, N_CASE, ct);
        cs->a = parse_pattern(P);
        if (accept(P, TK_KW_IF)) cs->b = expression(P);
        if (at(P, TK_FATARROW)) {
            const Token *at_ = advance(P);
            Node *e = expression(P);
            end_simple(P);
            Node *st;
            if (res) {
                Token rt = *ct;
                rt.s = res;
                rt.len = reslen;
                st = mk(P, S_ASSIGN, at_);
                st->op = TK_ASSIGN;
                st->a = make_name(P, &rt);
                st->b = e;
            } else {
                st = mk(P, S_EXPR, at_);
                st->a = e;
            }
            Node *blk = mk(P, S_BLOCK, at_);
            blk->list = arena_alloc(P->A, sizeof *blk->list);
            blk->list[0] = st;
            blk->n = 1;
            cs->c = blk;
        } else {
            if (res) perr_at(P, cur(P), "a match expression needs 'case pattern => expression'");
            cs->c = block(P);
        }
        nv_push(P, &v, cs);
    }
    if (v.n == 0) perr_at(P, cur(P), "expected 'case'");
    if (!accept(P, TK_DEDENT)) perr_at(P, cur(P), "expected 'case' or end of match block");
    n->list = v.v;
    n->n = v.n;
    return n;
}

/* primary: `match x:` with `case p => e` arms, used as a value. */
Node *match_expr(Parser *P) {
    const Token *t = cur(P);
    char nm[24];
    int nl = snprintf(nm, sizeof nm, "$m%d", (*P->ndestr)++);
    Node *m = parse_match_x(P, nm, (size_t)nl);
    P->pending_nl = 1;
    Token ft = *t;
    ft.s = nm;
    ft.len = (size_t)nl;
    Node *let = dlet(P, t, 0, nm, (size_t)nl, mk(P, N_NIL, t));
    Node *seq = mk(P, N_SEQ, t);
    Node *blk = mk(P, S_BLOCK, t);
    blk->list = arena_alloc(P->A, sizeof *blk->list * 2);
    blk->list[0] = let;
    blk->list[1] = m;
    blk->n = 2;
    seq->a = blk;
    seq->b = make_name(P, &ft);
    return seq;
}

static Node *parse_class(Parser *P) {
    const Token *t = advance(P); /* class */
    const Token *nt = expect(P, TK_IDENT, "class name");
    Node *n = mk(P, S_CLASS, nt);
    n->decl = mkdecl(P, nt->s, nt->len, 1);
    n->str = arena_strndup(P->A, nt->s, nt->len);
    n->slen = nt->len;
    if (accept(P, TK_KW_EXTENDS)) {
        const Token *pt = expect(P, TK_IDENT, "parent class name");
        Node *pn = make_name(P, pt);
        if (at(P, TK_DOT)) {
            const Token *dt = advance(P);
            const Token *mt = expect(P, TK_IDENT, "class name");
            Node *m = mk(P, N_MEMBER, dt);
            m->a = pn;
            m->str = arena_strndup(P->A, mt->s, mt->len);
            m->slen = mt->len;
            pn = m;
        }
        n->a = pn;
    }
    (void)t;
    expect(P, TK_COLON, "':'");
    expect(P, TK_NEWLINE, "newline after ':'");
    expect(P, TK_INDENT, "a class body");
    NodeVec v = {0};
    while (!at(P, TK_DEDENT) && !at(P, TK_EOF)) {
        const Token *m = cur(P);
        if (m->kind == TK_KW_PASS) {
            advance(P);
            end_simple(P);
        } else if (m->kind == TK_KW_LET) {
            advance(P);
            const Token *ft = expect(P, TK_IDENT, "field name");
            Node *f = mk(P, S_LET, ft);
            f->decl = mkdecl(P, ft->s, ft->len, 0);
            if (accept(P, TK_ASSIGN)) f->a = expression(P);
            end_simple(P);
            nv_push(P, &v, f);
        } else if (m->kind == TK_KW_FUNC || m->kind == TK_KW_OVERRIDE) {
            int ov = 0;
            if (m->kind == TK_KW_OVERRIDE) {
                ov = 1;
                advance(P);
                if (!at(P, TK_KW_FUNC)) perr_at(P, cur(P), "expected 'func' after 'override'");
            }
            const Token *ft = advance(P); /* func */
            const Token *mn = expect(P, TK_IDENT, "method name");
            Node *fn = parse_func_rest(P, ft, mn, 0);
            Node *s = mk(P, S_FUNC, mn);
            s->a = fn;
            s->str = fn->str;
            s->slen = fn->slen;
            s->op = ov;
            nv_push(P, &v, s);
        } else {
            perr_at(P, m, "only 'let', 'func', 'override func' and 'pass' are allowed in a class body");
        }
    }
    if (!accept(P, TK_DEDENT)) perr_at(P, cur(P), "unexpected end of file in class body");
    n->list = v.v;
    n->n = v.n;
    return n;
}

/* let name = e  after `if` / `while`: returns the hidden temporary's declaration and the binding name */
static Node *let_head(Parser *P, const Token *t, const Token **bind, char *tmp, size_t tmpsz, int *tl) {
    advance(P); /* let */
    *bind = expect(P, TK_IDENT, "variable name");
    expect(P, TK_ASSIGN, "'=' after 'let' name");
    Node *rhs = expression(P);
    *tl = snprintf(tmp, tmpsz, "$l%d", (*P->ndestr)++);
    return dlet(P, t, 1, tmp, (size_t)*tl, rhs);
}

/* `if let x = e:` runs the block with x bound only when e is not nil; elif / else work as usual (SPEC 11.1) */
static Node *parse_if(Parser *P) {
    const Token *t = advance(P); /* if */
    Node *n = mk(P, S_IF, t);
    NodeVec v = {0};
    Node *tmpdecl = NULL;
    char tmp[32];
    if (at(P, TK_KW_LET)) {
        const Token *bind;
        int tl;
        tmpdecl = let_head(P, t, &bind, tmp, sizeof tmp, &tl);
        nv_push(P, &v, bin(P, t, TK_NE, dname(P, t, tmp, (size_t)tl), mk(P, N_NIL, t)));
        Node *body = block(P);
        Node *bl = dlet(P, bind, 0, bind->s, bind->len, dname(P, t, tmp, (size_t)tl));
        nv_push(P, &v, block_with_prefix(P, bl, body));
    } else {
        nv_push(P, &v, expression(P));
        nv_push(P, &v, block(P));
    }
    while (at(P, TK_KW_ELIF)) {
        advance(P);
        nv_push(P, &v, expression(P));
        nv_push(P, &v, block(P));
    }
    if (accept(P, TK_KW_ELSE)) n->c = block(P);
    n->list = v.v;
    n->n = v.n;
    if (tmpdecl) {
        Node *blk = mk(P, S_BLOCK, t);
        blk->list = arena_alloc(P->A, sizeof *blk->list * 2);
        blk->list[0] = tmpdecl;
        blk->list[1] = n;
        blk->n = 2;
        return blk;
    }
    return n;
}

/* After "for x in": is there a filter "if cond :" (no "else" => not a conditional expression)? */
static int for_filter_ahead(Parser *P) {
    int depth = 0, seen_if = 0;
    for (int k = 0;; k++) {
        int kind = peek_at(P, k)->kind;
        if (kind == TK_EOF || kind == TK_NEWLINE) return 0;
        if (kind == TK_LPAREN || kind == TK_LBRACK || kind == TK_LBRACE) depth++;
        else if (kind == TK_RPAREN || kind == TK_RBRACK || kind == TK_RBRACE) depth--;
        else if (depth == 0) {
            if (kind == TK_KW_IF) seen_if = 1;
            else if (kind == TK_KW_ELSE && seen_if) return 0;
            else if (kind == TK_COLON) return seen_if;
        }
    }
}

static Node *parse_loop(Parser *P, const Token *label) {
    const Token *t = cur(P);
    Node *n;
    if (t->kind == TK_KW_WHILE) {
        advance(P);
        n = mk(P, S_WHILE, t);
        if (at(P, TK_KW_LET)) {
            /* while let x = e: body  ==  while true: let $l = e; if $l == nil: break; let x = $l; body */
            const Token *bind;
            char tmp[32];
            int tl;
            Node *tmpdecl = let_head(P, t, &bind, tmp, sizeof tmp, &tl);
            Node *body = block(P);
            Node *brk = mk(P, S_BREAK, t);
            Node *bblk = mk(P, S_BLOCK, t);
            bblk->list = arena_alloc(P->A, sizeof *bblk->list);
            bblk->list[0] = brk;
            bblk->n = 1;
            Node *chk = mk(P, S_IF, t);
            chk->list = arena_alloc(P->A, sizeof *chk->list * 2);
            chk->list[0] = bin(P, t, TK_EQEQ, dname(P, t, tmp, (size_t)tl), mk(P, N_NIL, t));
            chk->list[1] = bblk;
            chk->n = 2;
            Node *pre = mk(P, S_MULTI, t);
            pre->list = arena_alloc(P->A, sizeof *pre->list * 3);
            pre->list[0] = tmpdecl;
            pre->list[1] = chk;
            pre->list[2] = dlet(P, bind, 0, bind->s, bind->len, dname(P, t, tmp, (size_t)tl));
            pre->n = 3;
            n->a = mk(P, N_TRUE, t);
            n->b = block_with_prefix(P, pre, body);
        } else {
            n->a = expression(P);
            n->b = block(P);
        }
    } else {
        advance(P); /* for */
        n = mk(P, S_FOR, t);
        Node *pat = NULL;
        const Token *v1 = cur(P);
        if (at(P, TK_LBRACK) || at(P, TK_LBRACE)) {
            pat = loop_pattern(P, t, &n->decl);
            n->ival = 1;
        } else {
            v1 = expect(P, TK_IDENT, "loop variable");
            n->decl = mkdecl(P, v1->s, v1->len, 0);
            n->ival = 1;
        }
        if (!pat && accept(P, TK_COMMA)) {
            const Token *v2 = expect(P, TK_IDENT, "loop variable");
            if (v2->len == v1->len && memcmp(v2->s, v1->s, v1->len) == 0)
                perr_at(P, v2, "duplicate loop variable '%.*s'", (int)v2->len, v2->s);
            n->decl2 = mkdecl(P, v2->s, v2->len, 0);
            n->ival = 2;
        }
        expect(P, TK_KW_IN, "'in'");
        int filt = for_filter_ahead(P);
        n->a = filt ? pipe_expr(P) : expression(P);
        if (filt) {
            /* for x in xs if c: body  ==  for x in xs: if c: body */
            const Token *it = advance(P);
            Node *cond = or_expr(P);
            Node *body = block(P);
            Node *iff = mk(P, S_IF, it);
            iff->list = arena_alloc(P->A, sizeof *iff->list * 2);
            iff->list[0] = cond;
            iff->list[1] = body;
            iff->n = 2;
            Node *blk = mk(P, S_BLOCK, it);
            blk->list = arena_alloc(P->A, sizeof *blk->list);
            blk->list[0] = iff;
            blk->n = 1;
            n->b = blk;
        } else {
            n->b = block(P);
        }
        if (pat) n->b = block_with_prefix(P, pat, n->b);
    }
    if (at(P, TK_KW_ELSE)) {   /* for / while ... else: the else block runs when the loop ends without `break` */
        advance(P);
        n->c = block(P);
    }
    if (label) {
        n->str = arena_strndup(P->A, label->s, label->len);
        n->slen = label->len;
    }
    return n;
}

static int at_finally(Parser *P) {
    const Token *t = cur(P);
    return t->kind == TK_IDENT && t->len == 7 && memcmp(t->s, "finally", 7) == 0 && peek_at(P, 1)->kind == TK_COLON;
}

/* Can this `finally` block be compiled in place (copied to every way out of the try statement)?  Only when that cannot be told
 * apart from calling it as a function: nothing that returns, yields, defers, declares a name of its own or makes a closure, and
 * no break / continue that leaves the block. */
static int finally_plain(const Node *n, int loops) {
    if (!n) return 1;
    switch (n->kind) {
    case N_FUNC: case N_WALRUS: case S_LET: case S_CONST: case S_RETURN: case S_FUNC: case S_TRY: case S_IMPORT: case S_FROM:
    case S_MATCH: case S_DEFER: case S_CLASS: case S_YIELD:
        return 0;
    case S_BREAK: case S_CONTINUE:
        return loops > 0 && !n->str;
    default: break;
    }
    if (n->kind == S_WHILE || n->kind == S_FOR) loops++;
    if (!finally_plain(n->a, loops) || !finally_plain(n->b, loops) || !finally_plain(n->c, loops)) return 0;
    for (int i = 0; i < n->n; i++)
        if (!finally_plain(n->list[i], loops)) return 0;
    return 1;
}

/* try: ... [catch [e]: ...] [finally: ...]. `finally` is a deferred closure call wrapped around the try
 * statement, so it also runs on return/break/continue and while an error propagates.  A plain block is also kept as such
 * (c of the result), for the compiler to copy in place inside a function. */
static Node *parse_try(Parser *P) {
    const Token *t = advance(P);
    Node *n = mk(P, S_TRY, t);
    n->a = block(P);
    int has_catch = at(P, TK_KW_CATCH);
    if (has_catch) {
        advance(P);
        if (at(P, TK_IDENT)) {
            const Token *e = advance(P);
            n->decl = mkdecl(P, e->s, e->len, 0);
        }
        n->b = block(P);
    }
    if (at_finally(P)) {
        const Token *ft = advance(P);
        Node *f = mk(P, N_FUNC, ft);
        f->a = block(P);
        Node *call = mk(P, N_CALL, ft);
        call->a = f;
        Node *d = mk(P, S_DEFER, ft);
        d->a = call;
        Node *inner = n;
        if (!has_catch) {
            inner = mk(P, S_BLOCK, t);
            inner->list = n->a->list;
            inner->n = n->a->n;
        }
        Node *blk = mk(P, S_BLOCK, t);
        blk->list = arena_alloc(P->A, sizeof *blk->list * 2);
        blk->list[0] = d;
        blk->list[1] = inner;
        blk->n = 2;
        if (!finally_plain(f->a, 0)) return blk;
        Node *t2 = mk(P, S_TRY, t);
        if (has_catch) { t2->a = n->a; t2->b = n->b; t2->decl = n->decl; }
        else t2->a = n->a;
        t2->c = f->a;
        t2->list = arena_alloc(P->A, sizeof *t2->list);
        t2->list[0] = blk;   /* the function form, used at module level */
        return t2;
    }
    if (!has_catch) perr_at(P, cur(P), "expected 'catch' or 'finally' after try block");
    return n;
}

/* expression `try E else D` (the `else D` is optional, default nil): E's value, or D if E raises. */
Node *try_expr(Parser *P) {
    const Token *t = advance(P); /* try */
    char nm[24];
    int nl = snprintf(nm, sizeof nm, "$t%d", (*P->ndestr)++);
    Token rt = *t;
    rt.s = nm;
    rt.len = (size_t)nl;
    Node *e = expression(P);
    Node *d = NULL;
    if (accept(P, TK_KW_ELSE)) d = expression(P);
    Node *tr = mk(P, S_TRY, t);
    for (int i = 0; i < 2; i++) {
        Node *val = i == 0 ? e : (d ? d : mk(P, N_NIL, t));
        Node *st = mk(P, S_ASSIGN, t);
        st->op = TK_ASSIGN;
        st->a = make_name(P, &rt);
        st->b = val;
        Node *blk = mk(P, S_BLOCK, t);
        blk->list = arena_alloc(P->A, sizeof *blk->list);
        blk->list[0] = st;
        blk->n = 1;
        if (i == 0) tr->a = blk;
        else tr->b = blk;
    }
    Node *let = dlet(P, t, 0, nm, (size_t)nl, mk(P, N_NIL, t));
    Node *seq = mk(P, N_SEQ, t);
    Node *blk = mk(P, S_BLOCK, t);
    blk->list = arena_alloc(P->A, sizeof *blk->list * 2);
    blk->list[0] = let;
    blk->list[1] = tr;
    blk->n = 2;
    seq->a = blk;
    seq->b = make_name(P, &rt);
    return seq;
}

/* dotted module path -> arena string; returns the last identifier token */
static const Token *parse_module_path(Parser *P, Node *n) {
    char buf[256];
    size_t bl = 0;
    const Token *last = NULL;
    do {
        last = expect(P, TK_IDENT, "module name");
        size_t need = last->len + (bl ? 1u : 0u);
        if (bl + need >= sizeof buf) perr_at(P, last, "module path too long");
        if (bl) buf[bl++] = '.';
        memcpy(buf + bl, last->s, last->len);
        bl += last->len;
    } while (accept(P, TK_DOT));
    n->str = arena_strndup(P->A, buf, bl);
    n->slen = bl;
    return last;
}

static Node *parse_import(Parser *P) {
    const Token *t = advance(P);
    Node *n = mk(P, S_IMPORT, t);
    const Token *last = parse_module_path(P, n);
    const Token *bind = last;
    if (accept(P, TK_KW_AS)) bind = expect(P, TK_IDENT, "alias name");
    n->decl = mkdecl(P, bind->s, bind->len, 1);
    return n;
}

static Node *parse_from(Parser *P) {
    const Token *t = advance(P);
    Node *n = mk(P, S_FROM, t);
    parse_module_path(P, n);
    expect(P, TK_KW_IMPORT, "'import'");
    NodeVec v = {0};
    do {
        const Token *it = expect(P, TK_IDENT, "imported name");
        Node *in = make_name(P, it);
        const Token *bind = it;
        if (accept(P, TK_KW_AS)) bind = expect(P, TK_IDENT, "alias name");
        in->decl = mkdecl(P, bind->s, bind->len, 1);
        nv_push(P, &v, in);
    } while (accept(P, TK_COMMA));
    n->list = v.v;
    n->n = v.n;
    return n;
}

/* let/const [a, b, ...rest] = e   and   let/const {x, y: z} = e
 * Desugared to a hidden temporary plus ordinary declarations (S_MULTI, same scope). */
static Node *dname(Parser *P, const Token *t, const char *s, size_t n) {
    Node *x = mk(P, N_NAME, t);
    x->str = arena_strndup(P->A, s, n);
    x->slen = n;
    return x;
}

Node *dlet(Parser *P, const Token *t, int is_const, const char *name, size_t len, Node *init) {
    Node *d = mk(P, is_const ? S_CONST : S_LET, t);
    d->str = arena_strndup(P->A, name, len);
    d->slen = len;
    d->decl = mkdecl(P, name, len, is_const);
    d->a = init;
    return d;
}

typedef struct DItem {
    const Token *name; /* bound variable (NULL for a nested pattern) */
    const Token *key;
    const Token *pos; /* for diagnostics / node positions */
    int rest;
    Node *def;                 /* default value: `= expr` */
    struct DItem *sub;         /* nested pattern */
    int nsub, subarr;
} DItem;

static int parse_decl_pattern(Parser *P, DItem *items, int *parr);

/* a binding target: a name, or a nested [..] / {..} pattern */
static void parse_target(Parser *P, DItem *it) {
    if (at(P, TK_LBRACK) || at(P, TK_LBRACE)) {
        DItem tmp[256];
        it->pos = cur(P);
        it->nsub = parse_decl_pattern(P, tmp, &it->subarr);
        it->sub = arena_alloc(P->A, sizeof(DItem) * (size_t)it->nsub);
        memcpy(it->sub, tmp, sizeof(DItem) * (size_t)it->nsub);
    } else {
        it->name = expect(P, TK_IDENT, "variable name");
        it->pos = it->name;
    }
}

/* parses [a, b = 1, [c, d], ...rest] or {x, y: z = 2, w: {q}} (the opening bracket is the current token) */
static int parse_decl_pattern(Parser *P, DItem *items, int *parr) {
    int bare = !at(P, TK_LBRACK) && !at(P, TK_LBRACE);   /* `let a, b = ...` is `let [a, b] = ...` */
    int arr = bare || at(P, TK_LBRACK);
    const Token *open = bare ? cur(P) : advance(P);
    int close = bare ? TK_ASSIGN : arr ? TK_RBRACK : TK_RBRACE;
    int ni = 0;
    enter(P);
    while (!at(P, close)) {
        if (ni == 256) perr_at(P, cur(P), "too many names in destructuring (limit 256)");
        DItem *it = &items[ni];
        memset(it, 0, sizeof *it);
        if (at(P, TK_ELLIPSIS)) {
            advance(P);
            it->rest = 1;
            it->name = expect(P, TK_IDENT, "name after '...'");
            it->pos = it->name;
            ni++;
            accept(P, TK_COMMA);
            if (!at(P, close)) perr_at(P, cur(P), "'...' must be the last element");
            break;
        }
        if (arr) {
            parse_target(P, it);
        } else {
            const Token *k = cur(P);
            if (!is_name_tok(k->kind)) perr_at(P, k, "expected table key, found %s", tok_name(k->kind));
            advance(P);
            it->key = k;
            it->pos = k;
            if (accept(P, TK_COLON)) parse_target(P, it);
            else if (k->kind != TK_IDENT) perr_at(P, k, "keyword '%.*s' needs a binding name ('key: name')", (int)k->len, k->s);
            else it->name = k;
        }
        if (!bare && accept(P, TK_ASSIGN)) it->def = expression(P);
        ni++;
        if (!accept(P, TK_COMMA)) break;
    }
    if (!bare) expect(P, close, arr ? "']'" : "'}'");
    leave(P);
    if (ni == 0) perr_at(P, open, "empty destructuring pattern");
    *parr = arr;
    return ni;
}

static Node *mk_call_n(Parser *P, const Token *t, const char *fn, Node *a1, Node *a2) {
    Node *c = mk(P, N_CALL, t);
    c->a = dname(P, t, fn, strlen(fn));
    c->n = a2 ? 2 : 1;
    c->list = arena_alloc(P->A, sizeof(Node *) * 2);
    c->list[0] = a1;
    c->list[1] = a2;
    return c;
}

/* declarations binding each name of the pattern from the hidden temporary `tmp` */
static void emit_pattern(Parser *P, int is_const, const DItem *items, int ni, int arr, const char *tmp,
                         size_t tl, NodeVec *v) {
    for (int i = 0; i < ni; i++) {
        const Token *nt = items[i].pos;
        Node *init;
        if (!arr && items[i].rest) {
            Node *c = mk(P, N_CALL, nt);
            c->a = dname(P, nt, "$tomit", 6);
            c->n = i + 1;
            c->list = arena_alloc(P->A, sizeof(Node *) * (size_t)(i + 1));
            c->list[0] = dname(P, nt, tmp, tl);
            for (int j = 0; j < i; j++) {
                Node *ks = mk(P, N_STRING, nt);
                ks->str = arena_strndup(P->A, items[j].key->s, items[j].key->len);
                ks->slen = items[j].key->len;
                c->list[j + 1] = ks;
            }
            init = c;
        } else if (arr && items[i].rest) {
            Node *m = mk(P, N_MEMBER, nt);
            m->a = dname(P, nt, tmp, tl);
            m->str = arena_strndup(P->A, "slice", 5);
            m->slen = 5;
            init = mk(P, N_CALL, nt);
            init->a = m;
            Node *idx = mk(P, N_INT, nt);
            idx->ival = i;
            init->list = arena_alloc(P->A, sizeof(Node *));
            init->list[0] = idx;
            init->n = 1;
        } else {
            Node *guard;
            if (arr) {
                init = mk(P, N_INDEX, nt);
                init->a = dname(P, nt, tmp, tl);
                init->b = mk(P, N_INT, nt);
                init->b->ival = i;
                guard = bin(P, nt, TK_LT, mk(P, N_INT, nt), mk_call_n(P, nt, "$len", dname(P, nt, tmp, tl), NULL));
                guard->a->ival = i;
            } else {
                init = mk(P, N_MEMBER, items[i].key);
                init->a = dname(P, nt, tmp, tl);
                init->str = arena_strndup(P->A, items[i].key->s, items[i].key->len);
                init->slen = items[i].key->len;
                Node *ks = mk(P, N_STRING, nt);
                ks->str = init->str;
                ks->slen = init->slen;
                guard = mk_call_n(P, nt, "$has", dname(P, nt, tmp, tl), ks);
            }
            if (items[i].def) {
                Node *c = mk(P, N_COND, nt);
                c->a = guard;
                c->b = init;
                c->c = items[i].def;
                init = c;
            }
        }
        if (items[i].sub) {
            char sub[32];
            int sl = snprintf(sub, sizeof sub, "$d%d", (*P->ndestr)++);
            nv_push(P, v, dlet(P, nt, 1, sub, (size_t)sl, init));
            emit_pattern(P, is_const, items[i].sub, items[i].nsub, items[i].subarr, sub, (size_t)sl, v);
        } else {
            nv_push(P, v, dlet(P, nt, is_const, items[i].name->s, items[i].name->len, init));
        }
    }
}

static Node *parse_destructure(Parser *P) {
    const Token *kw = advance(P);
    int is_const = kw->kind == TK_KW_CONST;
    DItem items[256];
    int arr = 0;
    int ni = parse_decl_pattern(P, items, &arr);
    expect(P, TK_ASSIGN, "'=' after destructuring pattern");
    Node *rhs = expression(P);
    char tmp[32];
    int tl = snprintf(tmp, sizeof tmp, "$d%d", (*P->ndestr)++);
    Node *multi = mk(P, S_MULTI, kw);
    NodeVec v = {0};
    nv_push(P, &v, dlet(P, kw, 1, tmp, (size_t)tl, rhs));
    emit_pattern(P, is_const, items, ni, arr, tmp, (size_t)tl, &v);
    multi->list = v.v;
    multi->n = v.n;
    return multi;
}

/* `for [a, b] in xs:` / `for {x, y} in xs:`: the loop variable is a hidden temporary and the body
 * starts with the destructuring declarations. Returns the declarations as an S_MULTI. */
Node *loop_pattern(Parser *P, const Token *kw, Decl **decl) {
    DItem items[256];
    int arr = 0;
    int ni = parse_decl_pattern(P, items, &arr);
    char tmp[32];
    int tl = snprintf(tmp, sizeof tmp, "$d%d", (*P->ndestr)++);
    *decl = mkdecl(P, tmp, (size_t)tl, 0);
    Node *multi = mk(P, S_MULTI, kw);
    NodeVec v = {0};
    emit_pattern(P, 0, items, ni, arr, tmp, (size_t)tl, &v);
    multi->list = v.v;
    multi->n = v.n;
    return multi;
}

/* a block whose statements are `pre` followed by those of `body` */
Node *block_with_prefix(Parser *P, Node *pre, Node *body) {
    Node *blk = mk(P, S_BLOCK, &P->t[0]);
    blk->line = body->line;
    blk->col = body->col;
    blk->offset = body->offset;
    blk->list = arena_alloc(P->A, sizeof *blk->list * (size_t)(body->n + 1));
    blk->list[0] = pre;
    for (int i = 0; i < body->n; i++) blk->list[i + 1] = body->list[i];
    blk->n = body->n + 1;
    return blk;
}

static int is_target(const Node *e) { return e->kind == N_NAME || e->kind == N_MEMBER || e->kind == N_INDEX; }

/* a, b = b, a   and   a, b = pair  (SPEC 5.2.2): every right-hand side is evaluated first into hidden
 * temporaries, then the targets are assigned left to right. */
static Node *parse_multi_assign(Parser *P, Node *first) {
    Node *tg[16];
    int nt = 0;
    tg[nt++] = first;
    const Token *t0 = cur(P);
    while (accept(P, TK_COMMA)) {
        if (nt == 16) perr_at(P, cur(P), "too many assignment targets (limit 16)");
        tg[nt++] = expression(P);
    }
    for (int i = 0; i < nt; i++)
        if (!is_target(tg[i])) perr_at(P, t0, "invalid assignment target");
    const Token *op = expect(P, TK_ASSIGN, "'=' in multiple assignment");
    Node *rhs[16];
    int nr = 0;
    do {
        if (nr == 16) perr_at(P, cur(P), "too many values in assignment (limit 16)");
        rhs[nr++] = expression(P);
    } while (accept(P, TK_COMMA));
    if (nr != nt && nr != 1) perr_at(P, op, "assignment has %d targets but %d values", nt, nr);
    Node *multi = mk(P, S_MULTI, op);
    NodeVec v = {0};
    char tmp[16][32];
    int tl[16];
    if (nr == nt) {
        for (int i = 0; i < nt; i++) {
            tl[i] = snprintf(tmp[i], sizeof tmp[i], "$d%d", (*P->ndestr)++);
            nv_push(P, &v, dlet(P, op, 1, tmp[i], (size_t)tl[i], rhs[i]));
        }
        for (int i = 0; i < nt; i++) {
            Node *a = mk(P, S_ASSIGN, op);
            a->op = TK_ASSIGN;
            a->a = tg[i];
            a->b = dname(P, op, tmp[i], (size_t)tl[i]);
            nv_push(P, &v, a);
        }
    } else {
        tl[0] = snprintf(tmp[0], sizeof tmp[0], "$d%d", (*P->ndestr)++);
        nv_push(P, &v, dlet(P, op, 1, tmp[0], (size_t)tl[0], rhs[0]));
        for (int i = 0; i < nt; i++) {
            Node *ix = mk(P, N_INDEX, op);
            ix->a = dname(P, op, tmp[0], (size_t)tl[0]);
            ix->b = mk(P, N_INT, op);
            ix->b->ival = i;
            Node *a = mk(P, S_ASSIGN, op);
            a->op = TK_ASSIGN;
            a->a = tg[i];
            a->b = ix;
            nv_push(P, &v, a);
        }
    }
    multi->list = v.v;
    multi->n = v.n;
    return multi;
}

static int pure_target(const Node *e) {
    switch (e->kind) {
    case N_NAME: case N_INT: case N_STRING: return 1;
    case N_MEMBER: return pure_target(e->a);
    case N_INDEX: return pure_target(e->a) && pure_target(e->b);
    default: return 0;
    }
}

static Node *clone_target(Parser *P, const Node *e) {
    Node *c = arena_alloc(P->A, sizeof *c);
    *c = *e;
    if (e->kind == N_MEMBER || e->kind == N_INDEX) c->a = clone_target(P, e->a);
    if (e->kind == N_INDEX) c->b = clone_target(P, e->b);
    return c;
}

/* a ??= v: sugar for `if a == nil: a = v` (SPEC 7.9); the target is evaluated twice, so it may
 * only be a name or a chain of member / constant-index accesses on names. */
static Node *parse_coalesce_assign(Parser *P, Node *target) {
    const Token *op = advance(P);
    if (!is_target(target) || !pure_target(target))
        perr_at(P, op, "'?" "?=' needs a simple target (a name, or a.b / a[k] built from names and constants)");
    Node *val = expression(P);
    Node *cond = bin(P, op, TK_EQEQ, clone_target(P, target), mk(P, N_NIL, op));
    Node *asg = mk(P, S_ASSIGN, op);
    asg->op = TK_ASSIGN;
    asg->a = target;
    asg->b = val;
    Node *blk = mk(P, S_BLOCK, op);
    blk->list = arena_alloc(P->A, sizeof *blk->list);
    blk->list[0] = asg;
    blk->n = 1;
    Node *iff = mk(P, S_IF, op);
    iff->list = arena_alloc(P->A, sizeof *iff->list * 2);
    iff->list[0] = cond;
    iff->list[1] = blk;
    iff->n = 2;
    return iff;
}

static Node *simple_statement(Parser *P) {
    const Token *t = cur(P);
    Node *n;
    switch (t->kind) {
    case TK_KW_PASS:
        advance(P);
        n = mk(P, S_PASS, t);
        break;
    case TK_KW_LET:
    case TK_KW_CONST:
        if (peek_at(P, 1)->kind == TK_LBRACK || peek_at(P, 1)->kind == TK_LBRACE ||
            (peek_at(P, 1)->kind == TK_IDENT && peek_at(P, 2)->kind == TK_COMMA)) {
            n = parse_destructure(P);
            break;
        }
        if (t->kind == TK_KW_CONST) goto parse_const;
        {
        advance(P);
        const Token *nt = expect(P, TK_IDENT, "variable name");
        n = mk(P, S_LET, nt);
        n->str = arena_strndup(P->A, nt->s, nt->len);
        n->slen = nt->len;
        n->decl = mkdecl(P, nt->s, nt->len, 0);
        if (accept(P, TK_ASSIGN)) n->a = expression(P);
        break;
        }
    parse_const: {
        advance(P);
        const Token *nt = expect(P, TK_IDENT, "constant name");
        n = mk(P, S_CONST, nt);
        n->str = arena_strndup(P->A, nt->s, nt->len);
        n->slen = nt->len;
        n->decl = mkdecl(P, nt->s, nt->len, 1);
        expect(P, TK_ASSIGN, "'=' (const requires an initializer)");
        n->a = expression(P);
        break;
    }
    case TK_KW_IMPORT: n = parse_import(P); break;
    case TK_KW_FROM: n = parse_from(P); break;
    case TK_KW_RETURN:
        advance(P);
        n = mk(P, S_RETURN, t);
        if (!at(P, TK_NEWLINE) && !at(P, TK_EOF)) {
            n->a = expression(P);
            if (at(P, TK_COMMA)) {   /* return a, b  returns [a, b] */
                NodeVec rv = {0};
                nv_push(P, &rv, n->a);
                while (accept(P, TK_COMMA)) nv_push(P, &rv, expression(P));
                Node *arr = mk(P, N_ARRAY, t);
                arr->list = rv.v;
                arr->n = rv.n;
                n->a = arr;
            }
        }
        break;
    case TK_KW_BREAK:
    case TK_KW_CONTINUE:
        advance(P);
        n = mk(P, t->kind == TK_KW_BREAK ? S_BREAK : S_CONTINUE, t);
        if (at(P, TK_IDENT)) {
            const Token *l = advance(P);
            n->str = arena_strndup(P->A, l->s, l->len);
            n->slen = l->len;
        }
        break;
    case TK_KW_THROW:
        advance(P);
        n = mk(P, S_THROW, t);
        n->a = expression(P);
        break;
    case TK_KW_PANIC:
        advance(P);
        n = mk(P, S_PANIC, t);
        n->a = expression(P);
        break;
    case TK_KW_ASSERT:
        advance(P);
        n = mk(P, S_ASSERT, t);
        n->a = expression(P);
        if (accept(P, TK_COMMA)) n->b = expression(P);
        break;
    case TK_KW_DEFER: {
        advance(P);
        n = mk(P, S_DEFER, t);
        n->a = postfix(P);
        if (n->a->kind != N_CALL) perr_at(P, t, "'defer' requires a call expression");
        if (n->a->flag) perr_at(P, t, "'defer' does not accept a spread argument");
        break;
    }
    case TK_KW_YIELD:
        advance(P);
        n = mk(P, S_YIELD, t);
        if (!at(P, TK_NEWLINE) && !at(P, TK_EOF)) n->a = expression(P);
        break;
    default: {
        Node *e = expression(P);
        if (at(P, TK_COMMA) || at(P, TK_QQASSIGN)) {
            n = at(P, TK_COMMA) ? parse_multi_assign(P, e) : parse_coalesce_assign(P, e);
        } else if (is_assign_op(cur(P)->kind)) {
            const Token *op = advance(P);
            if (e->kind != N_NAME && e->kind != N_MEMBER && e->kind != N_INDEX)
                perr_at(P, op, "invalid assignment target");
            n = mk(P, S_ASSIGN, op);
            n->op = op->kind;
            n->a = e;
            n->b = expression(P);
        } else {
            n = mk(P, S_EXPR, t);
            n->a = e;
        }
        break;
    }
    }
    end_simple(P);
    return n;
}

/* Is every other use of the enum's name in this file a plain read Name.Member?  (Nothing can then change the table, and the compiler
 * puts the integers in place of the reads.) Any use this scan is not sure about counts as "no". */
static int enum_only_read(const Parser *P, const Token *name) {
    const char *const nm = name->s;
    for (int i = 0; i < P->n; i++) {
        const Token *t = &P->t[i];
        if (t->kind == TK_FSTRING) {
            for (size_t k = 0; k + name->len <= t->len; k++) if (memcmp(t->s + k, nm, name->len) == 0) return 0;
            continue;
        }
        if (t == name || t->kind != TK_IDENT || t->len != name->len || memcmp(t->s, nm, t->len) != 0) continue;
        if (i > 0 && P->t[i - 1].kind == TK_DOT) continue;   /* a member of something else that has the same name */
        if (i + 3 >= P->n || P->t[i + 1].kind != TK_DOT) return 0;
        const int k = P->t[i + 3].kind;
        if (is_assign_op(k) || k == TK_QQASSIGN || k == TK_LPAREN) return 0;
        if (k == TK_COMMA)   /* a, b = ... */
            for (int q = i + 4; q < P->n && P->t[q].kind != TK_NEWLINE && P->t[q].kind != TK_EOF; q++) if (P->t[q].kind == TK_ASSIGN) return 0;
    }
    return 1;
}

/* enum Name:  (contextual keyword)  members one per line, `Name` or `Name = int`; the value is a const table {Member: value} */
static Node *parse_enum_decl(Parser *P) {
    advance(P);   /* enum */
    const Token *nt = advance(P);
    expect(P, TK_COLON, "':'");
    expect(P, TK_NEWLINE, "newline after ':'");
    expect(P, TK_INDENT, "an indented list of enum members");
    Node *tab = mk(P, N_TABLE, nt);
    NodeVec v = {0};
    int64_t next = 0;
    while (!at(P, TK_DEDENT) && !at(P, TK_EOF)) {
        const Token *mt = expect(P, TK_IDENT, "enum member name");
        if (accept(P, TK_ASSIGN)) {
            int neg = accept(P, TK_MINUS) != 0;
            const Token *it = expect(P, TK_INT, "an integer literal");
            if (it->big) perr_at(P, it, "integer literal out of range");
            next = neg ? -it->ival : it->ival;
        }
        Node *key = mk(P, N_STRING, mt);
        key->str = arena_strndup(P->A, mt->s, mt->len);
        key->slen = mt->len;
        Node *val = mk(P, N_INT, mt);
        val->ival = next++;
        nv_push(P, &v, key);
        nv_push(P, &v, val);
        if (!accept(P, TK_NEWLINE) && !at(P, TK_DEDENT)) perr_at(P, cur(P), "expected a newline after the enum member");
    }
    if (!accept(P, TK_DEDENT)) perr_at(P, cur(P), "unexpected end of file in enum");
    tab->list = v.v;
    tab->n = v.n;
    Node *d = dlet(P, nt, 1, nt->s, nt->len, tab);
    if (enum_only_read(P, nt)) d->decl->lit = tab;
    return d;
}

/* `with f = e:` body  ==  let f = e; defer f.close(); body, in a block of its own (SPEC 11.x).
   The close() call is registered as a `defer`, so it runs when the block ends (H6) and nothing else is hidden. */
static Node *parse_with(Parser *P) {
    const Token *t = advance(P); /* with */
    const Token *bind = expect(P, TK_IDENT, "variable name");
    expect(P, TK_ASSIGN, "'=' after the name in 'with'");
    Node *rhs = expression(P);
    Node *body = block(P);
    Node *m = mk(P, N_MEMBER, t);
    m->a = dname(P, t, bind->s, bind->len);
    m->str = arena_strndup(P->A, "close", 5);
    m->slen = 5;
    Node *c = mk(P, N_CALL, t);
    c->a = m;
    c->list = arena_alloc(P->A, sizeof *c->list);
    c->n = 0;
    Node *d = mk(P, S_DEFER, t);
    d->a = c;
    Node *blk = mk(P, S_BLOCK, t);
    blk->list = arena_alloc(P->A, sizeof *blk->list * (size_t)(body->n + 2));
    blk->list[0] = dlet(P, bind, 0, bind->s, bind->len, rhs);
    blk->list[1] = d; /* a direct child of the block, so the compiler opens the defer scope */
    for (int i = 0; i < body->n; i++) blk->list[i + 2] = body->list[i];
    blk->n = body->n + 2;
    return blk;
}

static Node *statement(Parser *P) {
    const Token *t = cur(P);
    enter(P);
    Node *n;
    if (t->kind == TK_IDENT && t->len == 4 && memcmp(t->s, "enum", 4) == 0 && peek_at(P, 1)->kind == TK_IDENT && peek_at(P, 2)->kind == TK_COLON) {
        n = parse_enum_decl(P);
        leave(P);
        return n;
    }
    if (t->kind == TK_IDENT && t->len == 4 && memcmp(t->s, "with", 4) == 0 && peek_at(P, 1)->kind == TK_IDENT && peek_at(P, 2)->kind == TK_ASSIGN) {
        n = parse_with(P);
        leave(P);
        return n;
    }
    switch (t->kind == TK_KW_TRY && peek_at(P, 1)->kind != TK_COLON ? -1 : (int)t->kind) {
    case TK_KW_IF: n = parse_if(P); break;
    case TK_KW_WHILE:
    case TK_KW_FOR: n = parse_loop(P, NULL); break;
    case TK_KW_TRY: n = parse_try(P); break;
    case TK_KW_CLASS: n = parse_class(P); break;
    case TK_KW_MATCH: n = parse_match(P); break;
    case TK_KW_OVERRIDE: perr_at(P, t, "'override' is only valid inside a class");
    case TK_KW_EXPORT: {
        advance(P);
        leave(P);
        Node *e = statement(P);
        if (e->kind != S_LET && e->kind != S_CONST && e->kind != S_FUNC && e->kind != S_CLASS)
            perr_at(P, t, "'export' must be followed by let, const, func or class");
        e->exported = 1;
        return e;
    }
    case TK_KW_FUNC:
        if (peek_at(P, 1)->kind == TK_IDENT) {
            advance(P);
            const Token *nt = advance(P);
            Node *f = parse_func_rest(P, t, nt, 0);
            n = mk(P, S_FUNC, nt);
            n->a = f;
            n->str = f->str;
            n->slen = f->slen;
            n->decl = mkdecl(P, nt->s, nt->len, 1);
            break;
        }
        n = simple_statement(P);
        break;
    case TK_IDENT:
        if (peek_at(P, 1)->kind == TK_COLON &&
            (peek_at(P, 2)->kind == TK_KW_WHILE || peek_at(P, 2)->kind == TK_KW_FOR)) {
            advance(P);
            advance(P);
            n = parse_loop(P, t);
            break;
        }
        n = simple_statement(P);
        break;
    case TK_INDENT: perr_at(P, t, "unexpected indent");
    case TK_NEWLINE: advance(P); leave(P); return statement(P);
    default: n = simple_statement(P); break;
    }
    leave(P);
    return n;
}

Node *parse_program(Front *F, Arena *A, const TokenList *toks) {
    Parser P;
    memset(&P, 0, sizeof P);
    P.F = F;
    P.A = A;
    P.t = toks->v;
    P.n = toks->n;
    int ndestr = 0;
    P.ndestr = &ndestr;
    Node *root = mk(&P, S_BLOCK, &toks->v[0]);
    NodeVec v = {0};
    while (!at(&P, TK_EOF)) {
        if (at(&P, TK_DEDENT)) perr_at(&P, cur(&P), "unexpected dedent");
        nv_push(&P, &v, statement(&P));
    }
    root->list = v.v;
    root->n = v.n;
    return root;
}
