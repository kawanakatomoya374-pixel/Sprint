/* A compiler for the OpenGL shading language (the parts of 1.20 and 3.30 that LÖVE programs use), included by lib_gl.c.
 *
 * Source text -> tokens (preprocessor) -> syntax trees -> register code. Every register holds LANES values of 32 bits, one for each of the
 * pixels (or vertices) worked on together, so one instruction does the work of many pixels and its dispatch hardly counts. Vectors and
 * matrices are taken apart into their components. Functions are expanded where they are called (the language has no recursion). Pixels that
 * take another branch, have left a loop or were discarded are kept apart by masks: the register RX has all bits set in the lanes that are
 * running. What depends on uniforms only is computed once a draw, in a separate piece of code (`pre`). */

enum { LANES = 64, MAX_REGS = 12000, MAX_OPS = 60000 };

typedef enum Opc {
    O_MOV, O_MOVM, O_FADD, O_FSUB, O_FMUL, O_FDIV, O_FMAD, O_FNEG, O_FMIN, O_FMAX, O_FABS, O_FSQRT, O_FRSQ, O_FFLOOR, O_FCEIL, O_FTRUNC, O_FROUND,
    O_FFRACT, O_FSIN, O_FCOS, O_FTAN, O_FASIN, O_FACOS, O_FATAN, O_FATAN2, O_FPOW, O_FEXP, O_FLOG, O_FEXP2, O_FLOG2, O_FSINH, O_FCOSH, O_FTANH,
    O_FASINH, O_FACOSH, O_FATANH, O_FMOD, O_FSIGN, O_FLT, O_FLE, O_FEQ, O_FNE, O_FISNAN, O_FISINF,
    O_IADD, O_ISUB, O_IMUL, O_IDIV, O_IMOD, O_UDIV, O_UMOD, O_INEG, O_IAND, O_IOR, O_IXOR, O_INOT, O_ISHL, O_ISHR, O_USHR, O_IMIN, O_IMAX, O_UMIN, O_UMAX,
    O_IABS, O_ISIGN, O_ILT, O_ILE, O_IEQ, O_INE, O_ULT, O_ULE, O_ANDN, O_SEL, O_F2I, O_F2U, O_I2F, O_U2F, O_M2F, O_M2I, O_DDX, O_DDY,
    O_PURE_END, O_GATHER, O_SCATTER, O_TEX, O_TEXSIZE, O_JMP, O_JNONE, O_END
} Opc;
typedef struct Ins { uint16_t op, d, a, b, c, x; int32_t imm; } Ins;      /* x: a further register or flags */
enum { TX_LOD = 1, TX_BIAS = 2, TX_FETCH = 4, TX_GRAD = 8, TX_SHADOW = 16, TX_DIM = 8 /* shift of the kind of texture */ };

typedef union Cell { float f; int32_t i; uint32_t u; } Cell;

typedef enum { TB_VOID, TB_FLOAT, TB_INT, TB_UINT, TB_BOOL, TB_SAMPLER, TB_STRUCT, TB_ARRAY } TBase;
typedef struct Ty Ty;
typedef struct Field { const char *name; Ty *t; int off; } Field;
struct Ty {
    TBase b;
    int rows, cols;     /* a vector has one column, a matrix two and more */
    int size;           /* components */
    int n;              /* array: elements (0: not known yet); struct: fields */
    Ty *el;
    Field *f;
    const char *name;
    int dim, shadow;    /* sampler: 0 = 2D, 1 = 2D array, 2 = cube, 3 = 3D */
};

enum { GK_END, GK_ID, GK_INT, GK_UINT, GK_FLOAT, GK_PUNCT };
typedef struct Tok { int k, line, bol, noexp, op; const char *s; int n; double f; uint32_t u; } Tok;
typedef struct Mac { const char *name; int fn, np, nb, off; const char **par; Tok *body; struct Mac *next; } Mac;
typedef struct Src { Tok *t; int i, n; Mac *m; struct Src *up; } Src;

typedef enum {
    GN_NUM, GN_BOOL, GN_ID, GN_UN, GN_BIN, GN_ASSIGN, GN_COND, GN_COMMA, GN_CALL, GN_CTOR, GN_FIELD, GN_INDEX, GN_POST, GN_INIT,
    GN_DECL, GN_EXPR, GN_IF, GN_FOR, GN_WHILE, GN_DO, GN_RETURN, GN_BREAK, GN_CONT, GN_DISCARD, GN_BLOCK, GN_SWITCH, GN_CASE, GN_EMPTY
} NKind;
typedef struct GNode GNode;
struct GNode { NKind k; int op, line, isconst, cost; struct GNode *a, *b, *c, *d, *next; const char *name; Ty *t; Tok v; };

enum { Q_NONE, Q_CONST, Q_UNIFORM, Q_ATTR, Q_VARYING, Q_IN, Q_OUT, Q_INOUT, Q_FRAGOUT };
typedef struct Fn { const char *name; Ty *ret; int np; struct { const char *name; Ty *t; int q, written; } p[24]; GNode *body; int busy, line; struct Fn *next; } Fn;
typedef struct Var { const char *name; Ty *t; int q, base, bound; struct Val *val; struct Var *up; } Var;

/* the places of components: c[] for scalars, vectors and matrices; base for structs and arrays. dyn: a register holding an offset to add, 0..dmax */
typedef struct Val { Ty *t; uint16_t c[16]; int base, dyn, dmax, lv; } Val;

/* what a program knows of its variables from outside */
typedef struct Uni { const char *name; TBase b; int rows, cols, count, reg, dim, shadow, slot, used; } Uni;
typedef struct GLink { const char *name; int reg, size, flat; } GLink;      /* a vertex attribute or a varying */

typedef struct Chunk { struct Chunk *next; size_t n, cap; } Chunk;
typedef struct Code { Ins *o; int n, cap; } Code;
typedef struct Cx {
    Chunk *mem;
    jmp_buf bail;
    char err[512];
    int line, pixel, custom;
    /* preprocessor */
    const char *p, *end;
    int at_bol, pline, skip;
    struct { int live, taken, was; } cond[64];
    int nc;
    Mac *macs;
    Src *src;
    Tok back;
    int has_back;
    /* syntax */
    Tok *t;
    int nt, i;
    const char **names;
    int nnames, capnames;
    Ty *structs[128];
    int nstructs;
    Fn *fns, *cur;
    GNode *globals, **gtail;
    const char *written[512];      /* names assigned to in the function being read */
    int nwritten;
    /* code */
    Code pre, main;
    Cell cval[MAX_REGS];
    uint8_t kind[MAX_REGS];         /* of a permanent register: 1 = constant, 2 = does not change during a draw */
    int nperm, ntemp, maxtemp;
    Var *vars;
    int full, rx, disc, discs, depth;
    struct { int brk, cnt, uses_brk, uses_cnt, sw; } loop[32];
    int nloop;
    struct { int ret, used; Val val; } fr[64];
    int nfr;
    int labels;
    Uni uni[256];
    int nuni, nslots;
    GLink in[64], out[64];
    int nin, nout;
    int fragout[8], nfragout, uses_deriv, writes_depth, is_flat;
    int pos, psize, fragcoord, facing, vid, iid, pointcoord, fragdepth;
    long budget;
} Cx;

/* ---- memory, names, errors ---- */
static void *mem(Cx *x, size_t n) {
    n = (n + 15) & ~(size_t)15;
    if (!x->mem || x->mem->n + n > x->mem->cap) {
        const size_t cap = n > 65000 ? n + 64 : 65536;
        Chunk *c = calloc(1, sizeof *c + 16 + cap);
        if (!c) { (void)snprintf(x->err, sizeof x->err, "out of memory"); longjmp(x->bail, 1); }
        c->next = x->mem; c->cap = cap;
        x->mem = c;
    }
    char *base = (char *)x->mem + ((sizeof *x->mem + 15) & ~(size_t)15);
    void *p = base + x->mem->n;
    x->mem->n += n;
    return p;
}
static void cx_free(Cx *x) {
    while (x->mem) { Chunk *c = x->mem->next; free(x->mem); x->mem = c; }
    free(x->pre.o); free(x->main.o);
    x->pre.o = x->main.o = NULL;
}
__attribute__((noreturn, format(printf, 2, 3))) static void bad(Cx *x, const char *fmt, ...) {
    va_list ap;
    char m[400];
    va_start(ap, fmt);
    (void)vsnprintf(m, sizeof m, fmt, ap);
    va_end(ap);
    (void)snprintf(x->err, sizeof x->err, "Line %d: ERROR: %s", x->line, m);
    longjmp(x->bail, 1);
}
static const char *intern(Cx *x, const char *s, int n) {
    for (int i = 0; i < x->nnames; i++) if (strncmp(x->names[i], s, (size_t)n) == 0 && x->names[i][n] == 0) return x->names[i];
    if (x->nnames == x->capnames) {
        const int c = x->capnames ? x->capnames * 2 : 256;
        const char **q = mem(x, (size_t)c * sizeof *q);
        if (x->nnames) memcpy(q, x->names, (size_t)x->nnames * sizeof *q);
        x->names = q; x->capnames = c;
    }
    char *q = mem(x, (size_t)n + 1);
    memcpy(q, s, (size_t)n);
    return x->names[x->nnames++] = q;
}

/* ---- tokens and the preprocessor ---- */
#define OP1(a) (a)
#define OP2(a, b) ((a) | (b) << 8)
#define OP3(a, b, c) ((a) | (b) << 8 | (c) << 16)
static int idch(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (c >= '0' && c <= '9'); }
static void skip_space(Cx *x, int nl) {
    for (;;) {
        if (x->p >= x->end) return;
        const int c = *x->p;
        if (c == '\\' && x->p + 1 < x->end && x->p[1] == '\n') { x->p += 2; x->pline++; continue; }
        if (c == '\\' && x->p + 2 < x->end && x->p[1] == '\r' && x->p[2] == '\n') { x->p += 3; x->pline++; continue; }
        if (c == '\n') { if (!nl) return; x->p++; x->pline++; x->at_bol = 1; continue; }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') { x->p++; continue; }
        if (c == '/' && x->p + 1 < x->end && x->p[1] == '/') { while (x->p < x->end && *x->p != '\n') x->p++; continue; }
        if (c == '/' && x->p + 1 < x->end && x->p[1] == '*') {
            x->p += 2;
            while (x->p + 1 < x->end && !(x->p[0] == '*' && x->p[1] == '/')) { if (*x->p == '\n') x->pline++; x->p++; }
            x->p = x->p + 2 <= x->end ? x->p + 2 : x->end;
            continue;
        }
        return;
    }
}
static Tok scan(Cx *x) {      /* the next token of the text; skip_space was done */
    Tok t = {0};
    t.line = x->line = x->pline;
    t.bol = x->at_bol;
    x->at_bol = 0;
    if (x->p >= x->end) return t;
    const char *s = x->p;
    const int c = (unsigned char)*s, c1 = s + 1 < x->end ? (unsigned char)s[1] : 0, c2 = s + 2 < x->end ? (unsigned char)s[2] : 0;
    if (idch(c) && !(c >= '0' && c <= '9')) {
        while (x->p < x->end && idch((unsigned char)*x->p)) x->p++;
        t.k = GK_ID; t.s = intern(x, s, (int)(x->p - s)); t.n = (int)(x->p - s);
        return t;
    }
    if ((c >= '0' && c <= '9') || (c == '.' && c1 >= '0' && c1 <= '9')) {
        char b[64];
        int n = 0, fl = 0;
        if (c == '0' && (c1 == 'x' || c1 == 'X')) {
            x->p += 2;
            while (x->p < x->end && (idch((unsigned char)*x->p)) && *x->p != 'u' && *x->p != 'U') { if (n < 60) b[n++] = *x->p; x->p++; }
            b[n] = 0;
            t.k = GK_INT; t.u = (uint32_t)strtoull(b, NULL, 16);
        } else {
            while (x->p < x->end) {
                const int d = (unsigned char)*x->p;
                if (d == '.' || d == 'e' || d == 'E') fl = 1;
                else if ((d == '+' || d == '-') && n && (b[n - 1] == 'e' || b[n - 1] == 'E')) { }
                else if (!(d >= '0' && d <= '9')) break;
                if (n < 60) b[n++] = (char)d;
                x->p++;
            }
            b[n] = 0;
            t.f = strtod(b, NULL);
            t.k = fl ? GK_FLOAT : GK_INT;
            t.u = fl ? 0 : (uint32_t)strtoull(b, NULL, b[0] == '0' && n > 1 ? 8 : 10);
        }
        if (x->p < x->end && (*x->p == 'f' || *x->p == 'F')) { x->p++; if (t.k == GK_INT) { t.k = GK_FLOAT; t.f = t.u; } }
        else if (x->p + 1 < x->end && (*x->p == 'l' || *x->p == 'L') && (x->p[1] == 'f' || x->p[1] == 'F')) { x->p += 2; t.k = GK_FLOAT; }
        else if (x->p < x->end && (*x->p == 'u' || *x->p == 'U')) { x->p++; t.k = GK_UINT; }
        if (t.k != GK_FLOAT) t.f = t.u;
        t.s = s; t.n = (int)(x->p - s);
        return t;
    }
    static const char three[][4] = {"<<=", ">>="};
    static const char two[][3] = {"++", "--", "<=", ">=", "==", "!=", "&&", "||", "^^", "<<", ">>", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "##"};
    t.k = GK_PUNCT; t.s = s;
    for (int i = 0; i < 2; i++) if (c == three[i][0] && c1 == three[i][1] && c2 == '=') { x->p += 3; t.n = 3; t.op = OP3(c, c1, c2); return t; }
    for (size_t i = 0; i < sizeof two / sizeof *two; i++) if (c == two[i][0] && c1 == two[i][1]) { x->p += 2; t.n = 2; t.op = OP2(c, c1); return t; }
    if (c > 126 || c < 33 || strchr("@$`'\"", c)) bad(x, "unexpected character");
    x->p++; t.n = 1; t.op = c;
    return t;
}
static Mac *mac_find(Cx *x, const char *name) {
    for (Mac *m = x->macs; m; m = m->next) if (m->name == name) return m;
    return NULL;
}
static void mac_undef(Cx *x, const char *name) {
    for (Mac **m = &x->macs; *m; m = &(*m)->next) if ((*m)->name == name) { *m = (*m)->next; return; }
}
typedef struct Toks { Tok *t; int n, cap; } Toks;
static void toks_add(Cx *x, Toks *l, Tok t) {
    if (l->n == l->cap) {
        const int c = l->cap ? l->cap * 2 : 16;
        Tok *q = mem(x, (size_t)c * sizeof *q);
        if (l->n) memcpy(q, l->t, (size_t)l->n * sizeof *q);
        l->t = q; l->cap = c;
    }
    l->t[l->n++] = t;
}
static Toks rest_of_line(Cx *x) {
    Toks l = {0};
    for (;;) {
        skip_space(x, 0);
        if (x->p >= x->end || *x->p == '\n') return l;
        toks_add(x, &l, scan(x));
    }
}
static Tok pull(Cx *x);
static Toks expand(Cx *x, Tok *t, int n) {      /* the tokens with their macros replaced */
    Toks out = {0};
    Src *was = x->src, *s = mem(x, sizeof *s);
    const Tok back = x->back;
    const int had = x->has_back;
    Tok *q = mem(x, ((size_t)n + 1) * sizeof *q);
    if (n) memcpy(q, t, (size_t)n * sizeof *q);
    q[n].k = -1;      /* the end of this list */
    s->t = q; s->n = n + 1; s->up = NULL;
    x->src = s; x->has_back = 0;
    for (;;) { const Tok k = pull(x); if (k.k == -1) break; toks_add(x, &out, k); }
    x->src = was; x->back = back; x->has_back = had;
    return out;
}
static int64_t if_expr(Cx *x, Tok *t, int n, int *i, int level) {
    int64_t v = 0;
    if (*i >= n) bad(x, "bad preprocessor expression");
    Tok k = t[(*i)++];
    if (k.k == GK_INT || k.k == GK_UINT) v = k.u;
    else if (k.k == GK_ID) v = 0;
    else if (k.op == '(') { v = if_expr(x, t, n, i, 0); if (*i >= n || t[*i].op != ')') bad(x, "bad preprocessor expression"); (*i)++; }
    else if (k.op == '!') v = !if_expr(x, t, n, i, 11);
    else if (k.op == '-') v = -if_expr(x, t, n, i, 11);
    else if (k.op == '+') v = if_expr(x, t, n, i, 11);
    else if (k.op == '~') v = ~if_expr(x, t, n, i, 11);
    else bad(x, "bad preprocessor expression");
    while (*i < n && t[*i].k == GK_PUNCT && t[*i].op != ')') {
        const int o = t[*i].op;
        const int p = o == OP2('|', '|') ? 1 : o == OP2('&', '&') ? 2 : o == '|' ? 3 : o == '^' ? 4 : o == '&' ? 5 : o == OP2('=', '=') || o == OP2('!', '=') ? 6
            : o == '<' || o == '>' || o == OP2('<', '=') || o == OP2('>', '=') ? 7 : o == OP2('<', '<') || o == OP2('>', '>') ? 8 : o == '+' || o == '-' ? 9 : o == '*' || o == '/' || o == '%' ? 10 : 0;
        if (!p) bad(x, "bad preprocessor expression");
        if (p <= level) break;
        (*i)++;
        const int64_t r = if_expr(x, t, n, i, p);
        switch (o) {
            case OP2('|', '|'): v = v || r; break; case OP2('&', '&'): v = v && r; break; case '|': v |= r; break; case '^': v ^= r; break; case '&': v &= r; break;
            case OP2('=', '='): v = v == r; break; case OP2('!', '='): v = v != r; break; case '<': v = v < r; break; case '>': v = v > r; break;
            case OP2('<', '='): v = v <= r; break; case OP2('>', '='): v = v >= r; break;
            case OP2('<', '<'): v = (int64_t)((uint64_t)v << (r & 63)); break; case OP2('>', '>'): v >>= r & 63; break;
            case '+': v += r; break; case '-': v -= r; break; case '*': v *= r; break;
            default: if (r == 0) bad(x, "division by zero in #if"); v = o == '/' ? v / r : v % r;
        }
    }
    return v;
}
static int if_value(Cx *x, Toks l) {
    Toks q = {0};
    for (int i = 0; i < l.n; i++) {
        if (l.t[i].k == GK_ID && strcmp(l.t[i].s, "defined") == 0) {
            const int par = i + 1 < l.n && l.t[i + 1].op == '(';
            const int at = i + 1 + par;
            if (at >= l.n || l.t[at].k != GK_ID) bad(x, "bad use of defined");
            Tok v = {0};
            v.k = GK_INT; v.u = mac_find(x, l.t[at].s) != NULL;
            toks_add(x, &q, v);
            i = at + par;
        } else toks_add(x, &q, l.t[i]);
    }
    const Toks e = expand(x, q.t, q.n);
    int i = 0;
    const int v = if_expr(x, e.t, e.n, &i, 0) != 0;
    if (i != e.n) bad(x, "bad preprocessor expression");
    return v;
}
static void define(Cx *x, Toks l, int fn) {
    if (l.n < 1 || l.t[0].k != GK_ID) bad(x, "bad #define");
    Mac *m = mem(x, sizeof *m);
    int i = 1;
    m->name = l.t[0].s; m->fn = fn;
    if (fn) {
        m->par = mem(x, 64 * sizeof *m->par);
        for (i = 2; i < l.n && l.t[i].op != ')'; i++) {
            if (l.t[i].op == ',') continue;
            if (l.t[i].k != GK_ID || m->np >= 64) bad(x, "bad macro parameter");
            m->par[m->np++] = l.t[i].s;
        }
        i++;
    }
    m->body = l.t + i;
    m->nb = l.n > i ? l.n - i : 0;
    mac_undef(x, m->name);
    m->next = x->macs; x->macs = m;
}
static int is_word(const Tok *t, const char *w) { return t->k == GK_ID && strcmp(t->s, w) == 0; }
static void directive(Cx *x) {
    skip_space(x, 0);
    if (x->p >= x->end || *x->p == '\n') return;
    const Tok d = scan(x);
    const char *at = x->p;
    if (is_word(&d, "define") && !x->skip) {
        skip_space(x, 0);
        while (x->p < x->end && idch((unsigned char)*x->p)) x->p++;
        const int fn = x->p < x->end && *x->p == '(';
        x->p = at;
        define(x, rest_of_line(x), fn);
        return;
    }
    if (is_word(&d, "ifdef") || is_word(&d, "ifndef") || is_word(&d, "if")) {
        int v = 0;
        if (x->nc >= 64) bad(x, "#if nested too deeply");
        if (!x->skip) {
            const Toks l = rest_of_line(x);
            if (d.n == 2) v = if_value(x, l);
            else { if (l.n < 1) bad(x, "#ifdef without a name"); v = (mac_find(x, l.t[0].s) != NULL) == (d.n == 5); }
        }
        x->cond[x->nc].was = x->skip; x->cond[x->nc].taken = v;
        x->nc++;
        x->skip = x->skip || !v;
    } else if (is_word(&d, "elif") || is_word(&d, "else")) {
        if (!x->nc) bad(x, "#%s without #if", d.s);
        const int was = x->cond[x->nc - 1].was;
        int v = 0;
        if (!was && !x->cond[x->nc - 1].taken) { x->skip = 0; v = d.s[2] == 's' ? 1 : if_value(x, rest_of_line(x)); }
        if (v) x->cond[x->nc - 1].taken = 1;
        x->skip = was || !v;
    } else if (is_word(&d, "endif")) {
        if (!x->nc) bad(x, "#endif without #if");
        x->skip = x->cond[--x->nc].was;
    } else if (x->skip) { }
    else if (is_word(&d, "undef")) { const Toks l = rest_of_line(x); if (l.n) mac_undef(x, l.t[0].s); }
    else if (is_word(&d, "line")) { const Toks l = expand(x, rest_of_line(x).t, 0); (void)l; }
    else if (is_word(&d, "error")) {
        const char *e = x->p;
        while (e < x->end && *e != '\n') e++;
        bad(x, "#error%.*s", (int)(e - x->p) & 255, x->p);
    } else if (!is_word(&d, "pragma") && !is_word(&d, "extension") && !is_word(&d, "version")) bad(x, "'#' : invalid directive: %.60s", d.k == GK_ID ? d.s : "");
    while (x->p < x->end && *x->p != '\n') {
        if (x->p[0] == '\\' && x->p + 1 < x->end && x->p[1] == '\n') { x->p++; x->pline++; }
        x->p++;
    }
}
static Tok raw(Cx *x) {      /* the next token before macros */
    if (x->has_back) { x->has_back = 0; return x->back; }
    while (x->src) {
        Src *s = x->src;
        if (s->i < s->n) return s->t[s->i++];
        if (s->m) s->m->off--;
        x->src = s->up;
    }
    for (;;) {
        skip_space(x, 1);
        if (x->p < x->end && *x->p == '#' && x->at_bol) { x->p++; x->at_bol = 0; x->line = x->pline; directive(x); continue; }
        if (x->p < x->end && x->skip) { while (x->p < x->end && *x->p != '\n') { if (x->p + 1 < x->end && x->p[0] == '/' && x->p[1] == '*') { skip_space(x, 0); continue; } x->p++; } continue; }
        return scan(x);
    }
}
static Tok pull(Cx *x) {
    for (;;) {
        Tok t = raw(x);
        if (t.k != GK_ID || t.noexp) return t;
        Mac *m = mac_find(x, t.s);
        if (!m) return t;
        if (m->off) { t.noexp = 1; return t; }
        Toks args[64];
        int na = 0;
        if (m->fn) {
            const Tok p = raw(x);
            if (p.op != '(' || p.k != GK_PUNCT) { x->back = p; x->has_back = 1; return t; }
            int deep = 0;
            memset(args, 0, sizeof args);
            for (;;) {
                const Tok a = raw(x);
                if (a.k == GK_END || a.k == -1) { x->line = t.line; bad(x, "unterminated argument list of macro %s", m->name); }
                if (a.k == GK_PUNCT && (a.op == '(' || a.op == '[')) deep++;
                if (a.k == GK_PUNCT && (a.op == ')' || a.op == ']') && deep-- == 0) break;
                if (a.k == GK_PUNCT && a.op == ',' && deep == 0) { if (++na >= 64) bad(x, "too many macro arguments"); continue; }
                toks_add(x, &args[na], a);
            }
            na++;
            if (m->np == 0 && na == 1 && args[0].n == 0) na = 0;
            if (na != m->np) { x->line = t.line; bad(x, "macro %s takes %d arguments, not %d", m->name, m->np, na); }
        }
        Toks out = {0};
        for (int i = 0; i < m->nb; i++) {
            const Tok *b = &m->body[i];
            int k = -1;
            const int paste = i + 1 < m->nb && m->body[i + 1].op == OP2('#', '#');
            for (int j = 0; j < m->np && b->k == GK_ID; j++) if (m->par[j] == b->s) k = j;
            if (paste && i + 2 < m->nb) {      /* a ## b */
                char w[256] = "";
                size_t n = 0;
                for (;;) {
                    k = -1;
                    b = &m->body[i];
                    for (int j = 0; j < m->np && b->k == GK_ID; j++) if (m->par[j] == b->s) k = j;
                    const Tok *q = k >= 0 ? args[k].t : b;
                    for (int j = 0; j < (k >= 0 ? args[k].n : 1); j++) if (n + (size_t)q[j].n < sizeof w) { memcpy(w + n, q[j].s, (size_t)q[j].n); n += (size_t)q[j].n; }
                    if (i + 2 < m->nb && m->body[i + 1].op == OP2('#', '#')) i += 2; else break;
                }
                const char *p = x->p, *e = x->end;
                const int l = x->pline, bol = x->at_bol;
                x->p = w; x->end = w + n;
                while (x->p < x->end) toks_add(x, &out, scan(x));
                x->p = p; x->end = e; x->pline = l; x->at_bol = bol;
                continue;
            }
            if (k < 0) { toks_add(x, &out, *b); continue; }
            const Toks e = expand(x, args[k].t, args[k].n);
            for (int j = 0; j < e.n; j++) toks_add(x, &out, e.t[j]);
        }
        for (int i = 0; i < out.n; i++) out.t[i].line = t.line;
        Src *s = mem(x, sizeof *s);
        if (x->has_back) bad(x, "unexpected token");
        s->t = out.t; s->n = out.n; s->m = m; s->up = x->src;
        m->off++;
        x->src = s;
        if (--x->budget < 0) bad(x, "macros too long");
    }
}
static void read_text(Cx *x, Toks *l, const char *s, size_t n, int line) {
    x->p = s; x->end = s + n; x->pline = line; x->at_bol = 1; x->nc = 0; x->skip = 0; x->src = NULL; x->has_back = 0;
    for (;;) { const Tok t = pull(x); if (t.k == GK_END) break; toks_add(x, l, t); }
    if (x->nc) bad(x, "missing #endif");
}

/* ---- types ---- */
static Ty *ty_new(Cx *x, TBase b, int rows, int cols) {
    Ty *t = mem(x, sizeof *t);
    t->b = b; t->rows = rows; t->cols = cols; t->size = rows * cols;
    return t;
}
static Ty *ty_num(Cx *x, TBase b, int rows, int cols) { return ty_new(x, b, rows, cols); }
static Ty *ty_array(Cx *x, Ty *el, int n) {
    Ty *t = ty_new(x, TB_ARRAY, 1, 1);
    t->el = el; t->n = n; t->size = n * el->size;
    if (t->size > MAX_REGS / 2) bad(x, "array too large");
    return t;
}
static int same_ty(const Ty *a, const Ty *b) {
    if (a->b != b->b) return 0;
    if (a->b == TB_ARRAY) return a->n == b->n && same_ty(a->el, b->el);
    if (a->b == TB_STRUCT) return a->f == b->f;
    if (a->b == TB_SAMPLER) return a->dim == b->dim && a->shadow == b->shadow;
    return a->rows == b->rows && a->cols == b->cols;
}
static int is_num(const Ty *t) { return t->b == TB_FLOAT || t->b == TB_INT || t->b == TB_UINT; }
static int is_agg(const Ty *t) { return t->b == TB_STRUCT || t->b == TB_ARRAY; }
static const char *ty_name(Cx *x, const Ty *t) {
    char b[80];
    static const char *const pre[] = {"void", "", "i", "u", "b"};
    static const char *const one[] = {"void", "float", "int", "uint", "bool"};
    static const char *const sam[] = {"sampler2D", "sampler2DArray", "samplerCube", "sampler3D"};
    int n;
    if (t->b == TB_ARRAY) n = snprintf(b, sizeof b, "%.60s[%d]", ty_name(x, t->el), t->n);
    else if (t->b == TB_STRUCT) n = snprintf(b, sizeof b, "%.70s", t->name ? t->name : "struct");
    else if (t->b == TB_SAMPLER) n = snprintf(b, sizeof b, "%s", sam[t->dim]);
    else if (t->cols > 1) n = t->cols == t->rows ? snprintf(b, sizeof b, "mat%d", t->cols) : snprintf(b, sizeof b, "mat%dx%d", t->cols, t->rows);
    else if (t->rows > 1) n = snprintf(b, sizeof b, "%svec%d", pre[t->b], t->rows);
    else n = snprintf(b, sizeof b, "%s", one[t->b]);
    return intern(x, b, n);
}
static Ty *ty_named(Cx *x, const char *s) {
    static const struct { const char *n; TBase b; int r, c; } simple[] = {{"void", TB_VOID, 0, 1}, {"float", TB_FLOAT, 1, 1}, {"int", TB_INT, 1, 1}, {"uint", TB_UINT, 1, 1}, {"bool", TB_BOOL, 1, 1}, {"double", TB_FLOAT, 1, 1}};
    for (size_t i = 0; i < sizeof simple / sizeof *simple; i++) if (strcmp(s, simple[i].n) == 0) return ty_num(x, simple[i].b, simple[i].r, simple[i].c);
    const char *q = s;
    TBase b = TB_FLOAT;
    if (*q == 'i') { b = TB_INT; q++; } else if (*q == 'u') { b = TB_UINT; q++; } else if (*q == 'b') { b = TB_BOOL; q++; } else if (*q == 'd') q++;
    if (strncmp(q, "vec", 3) == 0 && q[3] >= '2' && q[3] <= '4' && !q[4]) return ty_num(x, b, q[3] - '0', 1);
    if (strncmp(s, "mat", 3) == 0 && s[3] >= '2' && s[3] <= '4') {
        if (!s[4]) return ty_num(x, TB_FLOAT, s[3] - '0', s[3] - '0');
        if (s[4] == 'x' && s[5] >= '2' && s[5] <= '4' && !s[6]) return ty_num(x, TB_FLOAT, s[5] - '0', s[3] - '0');
    }
    if (strncmp(q == s ? s : q, "sampler", 7) == 0) {
        const char *k = q + 7;
        const int dim = strncmp(k, "2DArray", 7) == 0 ? 1 : strncmp(k, "2D", 2) == 0 ? 0 : strncmp(k, "Cube", 4) == 0 ? 2 : strncmp(k, "3D", 2) == 0 ? 3 : -1;
        if (dim < 0) return NULL;
        Ty *t = ty_new(x, TB_SAMPLER, 1, 1);
        t->dim = dim; t->shadow = strstr(k, "Shadow") != NULL;
        return t;
    }
    for (int i = x->nstructs - 1; i >= 0; i--) if (x->structs[i]->name == s) return x->structs[i];
    return NULL;
}

/* ---- syntax ---- */
static Tok *cur(Cx *x) { x->line = x->t[x->i].line; return &x->t[x->i]; }
static int is_op(Cx *x, int op) { const Tok *t = &x->t[x->i]; return t->k == GK_PUNCT && t->op == op; }
static int eat(Cx *x, int op) { if (is_op(x, op)) { x->i++; return 1; } return 0; }
static const char *tok_text(Cx *x, const Tok *t) { return t->k == GK_END ? "end of file" : intern(x, t->s, t->n); }
__attribute__((noreturn)) static void unexpected(Cx *x) { const Tok *t = cur(x); bad(x, "'%.40s' : syntax error", tok_text(x, t)); }
static void need(Cx *x, int op) { if (!eat(x, op)) unexpected(x); }
static int eat_word(Cx *x, const char *w) { if (is_word(&x->t[x->i], w)) { x->i++; return 1; } return 0; }
static GNode *node(Cx *x, NKind k, GNode *a, GNode *b) {
    GNode *n = mem(x, sizeof *n);
    n->k = k; n->a = a; n->b = b; n->line = x->t[x->i > 0 && x->t[x->i].k == GK_END ? x->i - 1 : x->i].line;
    n->cost = 1 + (a ? a->cost : 0) + (b ? b->cost : 0);
    return n;
}
static GNode *expr(Cx *x);
static GNode *assign(Cx *x);
static void note_write(Cx *x, const GNode *n) {      /* the variable at the root of an lvalue */
    while (n && (n->k == GN_FIELD || n->k == GN_INDEX)) n = n->a;
    if (n && n->k == GN_ID) {
        for (int i = 0; i < x->nwritten; i++) if (x->written[i] == n->name) return;
        if (x->nwritten < 512) x->written[x->nwritten++] = n->name;
        else bad(x, "function too long");
    }
}
static int const_int(Cx *x, GNode *n);
static Ty *array_suffix(Cx *x, Ty *t) {      /* [n] or [] after a type or a name */
    int n[8], k = 0;
    while (is_op(x, '[')) {
        x->i++;
        if (k >= 8) bad(x, "too many array dimensions");
        if (eat(x, ']')) n[k++] = 0;
        else { n[k++] = const_int(x, expr(x)); need(x, ']'); if (n[k - 1] <= 0) bad(x, "array size must be a positive integer"); }
    }
    while (k > 0) t = ty_array(x, t, n[--k]);
    return t;
}
static GNode *call_args(Cx *x, GNode *n) {
    GNode **tail = &n->a;
    if (eat(x, ')')) return n;
    if (is_word(cur(x), "void") && x->t[x->i + 1].op == ')') { x->i += 2; return n; }
    do { *tail = assign(x); n->cost += (*tail)->cost; tail = &(*tail)->next; n->op++; } while (eat(x, ','));
    need(x, ')');
    return n;
}
static GNode *primary(Cx *x) {
    Tok *t = cur(x);
    GNode *n;
    if (eat(x, '(')) { n = expr(x); need(x, ')'); return n; }
    if (t->k == GK_INT || t->k == GK_UINT || t->k == GK_FLOAT) { n = node(x, GN_NUM, NULL, NULL); n->v = *t; x->i++; return n; }
    if (t->k != GK_ID) unexpected(x);
    if (is_word(t, "true") || is_word(t, "false")) { n = node(x, GN_BOOL, NULL, NULL); n->op = t->s[0] == 't'; x->i++; return n; }
    Ty *ty = ty_named(x, t->s);
    if (ty) {
        x->i++;
        n = node(x, GN_CTOR, NULL, NULL);
        n->t = array_suffix(x, ty);
        need(x, '(');
        return call_args(x, n);
    }
    x->i++;
    if (is_op(x, '(')) {
        n = node(x, GN_CALL, NULL, NULL);
        n->name = t->s;
        x->i++;
        (void)call_args(x, n);
        for (const Fn *f = x->fns; f; f = f->next) if (f->name == n->name) {
            int i = 0;
            for (const GNode *a = n->a; a && i < f->np; a = a->next, i++) if (f->p[i].q != Q_IN) note_write(x, a);
        }
        if (strcmp(n->name, "modf") == 0 || strcmp(n->name, "frexp") == 0) note_write(x, n->a ? n->a->next : NULL);
        n->cost += 8;
        return n;
    }
    n = node(x, GN_ID, NULL, NULL);
    n->name = t->s;
    return n;
}
static GNode *postfix(Cx *x) {
    GNode *n = primary(x);
    for (;;) {
        (void)cur(x);
        if (eat(x, '[')) { GNode *i = expr(x); need(x, ']'); n = node(x, GN_INDEX, n, i); }
        else if (eat(x, '.')) {
            Tok *t = cur(x);
            if (t->k != GK_ID) unexpected(x);
            x->i++;
            if (strcmp(t->s, "length") == 0 && is_op(x, '(')) { x->i++; need(x, ')'); n = node(x, GN_FIELD, n, NULL); n->op = 1; continue; }
            n = node(x, GN_FIELD, n, NULL);
            n->name = t->s;
        } else if (is_op(x, OP2('+', '+')) || is_op(x, OP2('-', '-'))) { note_write(x, n); n = node(x, GN_POST, n, NULL); n->op = x->t[x->i++].op & 255; }
        else return n;
    }
}
static GNode *unary(Cx *x) {
    const Tok *t = cur(x);
    if (t->k == GK_PUNCT) {
        if (t->op == '+' || t->op == '-' || t->op == '!' || t->op == '~') { x->i++; GNode *n = node(x, GN_UN, unary(x), NULL); n->op = t->op; n->line = t->line; return n; }
        if (t->op == OP2('+', '+') || t->op == OP2('-', '-')) {
            x->i++;
            GNode *a = unary(x), *one = node(x, GN_NUM, NULL, NULL);
            note_write(x, a);
            one->v.k = GK_INT; one->v.u = 1; one->v.f = 1;
            GNode *n = node(x, GN_ASSIGN, a, one);
            n->op = t->op & 255; n->isconst = 1;      /* (the 1 takes the type of the variable) */
            return n;
        }
    }
    return postfix(x);
}
static int prec(int o) {
    switch (o) {
        case '*': case '/': case '%': return 10;
        case '+': case '-': return 9;
        case OP2('<', '<'): case OP2('>', '>'): return 8;
        case '<': case '>': case OP2('<', '='): case OP2('>', '='): return 7;
        case OP2('=', '='): case OP2('!', '='): return 6;
        case '&': return 5; case '^': return 4; case '|': return 3;
        case OP2('&', '&'): return 2; case OP2('^', '^'): return 1;
        case OP2('|', '|'): return 0;
        default: return -1;
    }
}
static GNode *binary(Cx *x, int level) {
    GNode *a = unary(x);
    for (;;) {
        const Tok *t = cur(x);
        const int p = t->k == GK_PUNCT ? prec(t->op) : -1;
        if (p < level) return a;
        x->i++;
        GNode *b = binary(x, p + 1);
        a = node(x, GN_BIN, a, b);
        a->op = t->op; a->line = t->line;
    }
}
static GNode *assign(Cx *x) {
    if (is_op(x, '{')) {      /* an initializer list */
        GNode *n = node(x, GN_INIT, NULL, NULL), **tail = &n->a;
        x->i++;
        while (!eat(x, '}')) { *tail = assign(x); tail = &(*tail)->next; n->op++; if (!eat(x, ',')) { need(x, '}'); break; } }
        return n;
    }
    GNode *a = binary(x, 0);
    const Tok *t = cur(x);
    if (eat(x, '?')) {
        GNode *b = expr(x);
        need(x, ':');
        GNode *c = assign(x);
        a = node(x, GN_COND, a, b);
        a->c = c; a->cost += c->cost; a->line = t->line;
        return a;
    }
    static const int ops[] = {'=', OP2('+', '='), OP2('-', '='), OP2('*', '='), OP2('/', '='), OP2('%', '='), OP2('&', '='), OP2('|', '='), OP2('^', '='), OP3('<', '<', '='), OP3('>', '>', '=')};
    for (size_t i = 0; i < sizeof ops / sizeof *ops && t->k == GK_PUNCT; i++) if (t->op == ops[i]) {
        x->i++;
        note_write(x, a);
        GNode *b = assign(x);
        a = node(x, GN_ASSIGN, a, b);
        a->op = i == 0 ? 0 : i >= 9 ? t->op & 0xffff : t->op & 255;
        a->line = t->line;
        return a;
    }
    return a;
}
static GNode *expr(Cx *x) {
    GNode *a = assign(x);
    while (eat(x, ',')) { GNode *b = assign(x); a = node(x, GN_COMMA, a, b); }
    return a;
}
static int qualifiers(Cx *x) {      /* what stands before a type; the last storage qualifier counts */
    int q = Q_NONE;
    static const char *const skip[] = {"highp", "mediump", "lowp", "flat", "smooth", "noperspective", "centroid", "invariant", "precise", "coherent", "readonly"};
    for (;;) {
        const Tok *t = cur(x);
        int hit = 0;
        if (t->k != GK_ID) return q;
        for (size_t i = 0; i < sizeof skip / sizeof *skip; i++) if (strcmp(t->s, skip[i]) == 0) hit = 1;
        if (hit) { if (strcmp(t->s, "flat") == 0) x->is_flat = 1; x->i++; continue; }
        if (strcmp(t->s, "layout") == 0) { x->i++; need(x, '('); while (!eat(x, ')')) { if (cur(x)->k == GK_END) unexpected(x); x->i++; } continue; }
        if (strcmp(t->s, "const") == 0) q = Q_CONST;
        else if (strcmp(t->s, "uniform") == 0) q = Q_UNIFORM;
        else if (strcmp(t->s, "attribute") == 0) q = Q_ATTR;
        else if (strcmp(t->s, "varying") == 0) q = Q_VARYING;
        else if (strcmp(t->s, "in") == 0) q = q == Q_CONST ? Q_CONST : Q_IN;
        else if (strcmp(t->s, "out") == 0) q = Q_OUT;
        else if (strcmp(t->s, "inout") == 0) q = Q_INOUT;
        else return q;
        x->i++;
    }
}
static Ty *struct_decl(Cx *x) {      /* after the word struct */
    Ty *s = ty_new(x, TB_STRUCT, 1, 1);
    if (cur(x)->k == GK_ID) s->name = x->t[x->i++].s;
    need(x, '{');
    s->f = mem(x, 64 * sizeof *s->f);
    s->size = 0;
    while (!eat(x, '}')) {
        (void)qualifiers(x);
        const Tok *t = cur(x);
        Ty *ty = t->k == GK_ID ? ty_named(x, t->s) : NULL;
        if (!ty) unexpected(x);
        x->i++;
        ty = array_suffix(x, ty);
        do {
            const Tok *m = cur(x);
            if (m->k != GK_ID || s->n >= 64) unexpected(x);
            x->i++;
            Ty *mt = array_suffix(x, ty);
            s->f[s->n].name = m->s; s->f[s->n].t = mt; s->f[s->n].off = s->size;
            s->n++;
            s->size += mt->size;
        } while (eat(x, ','));
        need(x, ';');
    }
    if (x->nstructs >= 128) bad(x, "too many structs");
    x->structs[x->nstructs++] = s;
    return s;
}
static Ty *type_here(Cx *x) {      /* a type name or a struct at this place, or NULL */
    const Tok *t = cur(x);
    if (t->k != GK_ID) return NULL;
    if (strcmp(t->s, "struct") == 0) { x->i++; return struct_decl(x); }
    Ty *ty = ty_named(x, t->s);
    if (!ty || is_op(x, 0)) return NULL;
    if (x->t[x->i + 1].k == GK_PUNCT && x->t[x->i + 1].op == '(') return NULL;      /* a constructor */
    if (x->t[x->i + 1].k == GK_PUNCT && x->t[x->i + 1].op == '[') {      /* T[n] name, or T[n](...) */
        int j = x->i + 1, d = 0;
        do { if (x->t[j].op == '[') d++; else if (x->t[j].op == ']') d--; j++; } while ((d || x->t[j].op == '[') && x->t[j].k != GK_END);
        if (x->t[j].k != GK_ID) return NULL;
    }
    x->i++;
    return array_suffix(x, ty);
}
static GNode *declarators(Cx *x, Ty *base, int q) {      /* name [n] = value, ...; */
    GNode *first = NULL, **tail = &first;
    if (eat(x, ';')) return node(x, GN_EMPTY, NULL, NULL);
    do {
        const Tok *t = cur(x);
        if (t->k != GK_ID) unexpected(x);
        GNode *n = node(x, GN_DECL, NULL, NULL);
        x->i++;
        n->name = t->s; n->op = q;
        n->t = array_suffix(x, base);
        if (eat(x, '=')) { n->a = assign(x); n->cost += n->a->cost; }
        if (n->t->b == TB_ARRAY && n->t->n == 0 && n->a) {      /* sized by its value */
            const int k = n->a->k == GN_CTOR && n->a->t->b == TB_ARRAY && n->a->t->n ? n->a->t->n : n->a->op;
            n->t = ty_array(x, n->t->el, k);
        }
        *tail = n;
        tail = &n->next;
    } while (eat(x, ','));
    need(x, ';');
    if (!first->next) return first;
    GNode *b = node(x, GN_BLOCK, first, NULL);      /* (op 1: opens no scope) */
    b->op = 1;
    for (const GNode *n = first; n; n = n->next) b->cost += n->cost;
    return b;
}
static GNode *statement(Cx *x);
static GNode *block(Cx *x) {      /* after { */
    GNode *b = node(x, GN_BLOCK, NULL, NULL), **tail = &b->a;
    const int ns = x->nstructs;
    while (!eat(x, '}')) {
        if (cur(x)->k == GK_END) unexpected(x);
        *tail = statement(x);
        b->cost += (*tail)->cost;
        tail = &(*tail)->next;
    }
    x->nstructs = ns;
    return b;
}
static GNode *simple(Cx *x) {      /* a declaration or an expression, with its semicolon */
    const int at = x->i, q = qualifiers(x);
    Ty *t = type_here(x);
    if (t) return declarators(x, t, q);
    if (x->i != at) unexpected(x);
    GNode *n = node(x, GN_EXPR, NULL, NULL);
    n->a = expr(x);
    n->cost += n->a->cost;
    need(x, ';');
    return n;
}
static GNode *statement(Cx *x) {
    const Tok *t = cur(x);
    GNode *n;
    if (eat(x, '{')) return block(x);
    if (eat(x, ';')) return node(x, GN_EMPTY, NULL, NULL);
    if (t->k == GK_ID) {
        if (eat_word(x, "if")) {
            n = node(x, GN_IF, NULL, NULL);
            need(x, '('); n->a = expr(x); need(x, ')');
            n->b = statement(x);
            if (eat_word(x, "else")) n->c = statement(x);
            n->cost += n->a->cost + n->b->cost + (n->c ? n->c->cost : 0);
            return n;
        }
        if (eat_word(x, "for")) {
            n = node(x, GN_FOR, NULL, NULL);
            need(x, '(');
            n->a = eat(x, ';') ? NULL : simple(x);
            n->b = is_op(x, ';') ? NULL : expr(x);
            need(x, ';');
            n->c = is_op(x, ')') ? NULL : expr(x);
            need(x, ')');
            const int w = x->nwritten;
            n->d = statement(x);
            n->isconst = w;      /* names written in the body are those from here on (and any before) */
            n->cost += n->d->cost + 4;
            return n;
        }
        if (eat_word(x, "while")) { n = node(x, GN_WHILE, NULL, NULL); need(x, '('); n->a = expr(x); need(x, ')'); n->b = statement(x); n->cost += n->a->cost + n->b->cost; return n; }
        if (eat_word(x, "do")) {
            n = node(x, GN_DO, NULL, NULL);
            n->b = statement(x);
            if (!eat_word(x, "while")) unexpected(x);
            need(x, '('); n->a = expr(x); need(x, ')'); need(x, ';');
            n->cost += n->a->cost + n->b->cost;
            return n;
        }
        if (eat_word(x, "return")) { n = node(x, GN_RETURN, NULL, NULL); if (!is_op(x, ';')) { n->a = expr(x); n->cost += n->a->cost; } need(x, ';'); return n; }
        if (eat_word(x, "break")) { need(x, ';'); return node(x, GN_BREAK, NULL, NULL); }
        if (eat_word(x, "continue")) { need(x, ';'); return node(x, GN_CONT, NULL, NULL); }
        if (eat_word(x, "discard")) { need(x, ';'); return node(x, GN_DISCARD, NULL, NULL); }
        if (eat_word(x, "switch")) { n = node(x, GN_SWITCH, NULL, NULL); need(x, '('); n->a = expr(x); need(x, ')'); need(x, '{'); n->b = block(x); n->cost += n->b->cost; return n; }
        if (eat_word(x, "case")) { n = node(x, GN_CASE, expr(x), NULL); need(x, ':'); return n; }
        if (is_word(t, "default") && x->t[x->i + 1].op == ':') { x->i += 2; return node(x, GN_CASE, NULL, NULL); }
        if (eat_word(x, "precision")) { while (!eat(x, ';')) { if (cur(x)->k == GK_END) unexpected(x); x->i++; } return node(x, GN_EMPTY, NULL, NULL); }
    }
    return simple(x);
}
static void unit(Cx *x) {
    while (cur(x)->k != GK_END) {
        if (eat(x, ';')) continue;
        if (eat_word(x, "precision")) { while (!eat(x, ';')) { if (cur(x)->k == GK_END) unexpected(x); x->i++; } continue; }
        x->is_flat = 0;
        const int q = qualifiers(x), flat = x->is_flat;
        Ty *t = type_here(x);
        if (!t) {
            const Tok *k = cur(x);
            if (q != Q_NONE && eat(x, ';')) continue;
            if (k->k == GK_ID && q == Q_NONE && x->t[x->i + 1].k == GK_ID) bad(x, "'%.40s' : undeclared identifier", k->s);
            unexpected(x);
        }
        const Tok *name = cur(x);
        if (name->k == GK_ID && x->t[x->i + 1].k == GK_PUNCT && x->t[x->i + 1].op == '(') {
            Fn *f = mem(x, sizeof *f);
            f->name = name->s; f->ret = t; f->line = name->line;
            x->i += 2;
            if (!eat(x, ')')) {
                if (is_word(cur(x), "void") && x->t[x->i + 1].op == ')') x->i += 2;
                else {
                    do {
                        if (f->np >= 24) bad(x, "too many parameters");
                        const int pq = qualifiers(x);
                        const Tok *k = cur(x);
                        Ty *pt = k->k == GK_ID ? ty_named(x, k->s) : NULL;
                        if (!pt) { if (k->k == GK_ID) bad(x, "'%.40s' : undeclared identifier", k->s); unexpected(x); }
                        x->i++;
                        pt = array_suffix(x, pt);
                        if (cur(x)->k == GK_ID) { f->p[f->np].name = x->t[x->i++].s; pt = array_suffix(x, pt); }
                        f->p[f->np].t = pt; f->p[f->np].q = pq == Q_OUT || pq == Q_INOUT ? pq : Q_IN;
                        f->np++;
                    } while (eat(x, ','));
                    need(x, ')');
                }
            }
            Fn *old = NULL;      /* declared before */
            for (Fn *g = x->fns; g && !old; g = g->next) if (g->name == f->name && g->np == f->np) {
                int same = 1;
                for (int i = 0; i < f->np; i++) same = same && same_ty(g->p[i].t, f->p[i].t);
                if (same) old = g;
            }
            if (!old) { f->next = x->fns; x->fns = f; old = f; }
            if (eat(x, ';')) continue;
            if (!is_op(x, '{')) unexpected(x);
            if (old->body) { x->line = name->line; bad(x, "'%s' : function already has a body", f->name); }
            x->i++;
            for (int i = 0; i < f->np; i++) old->p[i].name = f->p[i].name;
            old->line = f->line;
            x->nwritten = 0;
            old->body = block(x);
            for (int i = 0; i < f->np; i++) for (int j = 0; j < x->nwritten; j++) if (x->written[j] == f->p[i].name) old->p[i].written = 1;
            continue;
        }
        GNode *d = declarators(x, t, q == Q_IN ? (x->pixel ? Q_VARYING : Q_ATTR) : q == Q_OUT ? (x->pixel ? Q_FRAGOUT : Q_VARYING) : q);
        for (GNode *k = d->k == GN_BLOCK ? d->a : d; k; k = k->next) k->isconst = flat;
        *x->gtail = d;
        x->gtail = &d->next;
    }
}

/* ---- running one instruction ---- (defined in lib_gl.c; also folds constants here) */
static void run_pure(const Ins *o, Cell (*r)[LANES]);

/* ---- registers and instructions ---- */
static int perm(Cx *x, int n, int kind) {
    const int r = x->nperm;
    if (r + n > MAX_REGS) bad(x, "shader too large");
    x->nperm += n;
    for (int i = 0; i < n; i++) x->kind[r + i] = (uint8_t)kind;
    return r;
}
enum { TEMP = 0x8000 };
static int temp(Cx *x, int n) {
    const int r = x->ntemp;
    x->ntemp += n;
    if (x->ntemp > MAX_REGS) bad(x, "shader too large");
    if (x->ntemp > x->maxtemp) x->maxtemp = x->ntemp;
    return r | TEMP;
}
static int kind(const Cx *x, int r) { return r & TEMP ? 0 : x->kind[r]; }
static int is_const(const Cx *x, int r) { return kind(x, r) == 1; }
static int konst(Cx *x, Cell v) {
    for (int i = x->nperm - 1; i >= 0; i--) if (x->kind[i] == 1 && x->cval[i].u == v.u) return i;
    const int r = perm(x, 1, 1);
    x->cval[r] = v;
    return r;
}
static int kf(Cx *x, double f) { Cell c; c.f = (float)f; return konst(x, c); }
static int ki(Cx *x, int64_t i) { Cell c; c.i = (int32_t)i; return konst(x, c); }
static int km(Cx *x, int on) { return ki(x, on ? -1 : 0); }
static int is_f(const Cx *x, int r, double f) { return is_const(x, r) && x->cval[r].f == (float)f; }
static Ins *put_op(Cx *x, Code *c, Ins o) {
    if (c->n == c->cap) {
        const int cap = c->cap ? c->cap * 2 : 256;
        Ins *q = realloc(c->o, (size_t)cap * sizeof *q);
        if (!q || c->n > MAX_OPS) { if (q) c->o = q; bad(x, "shader too large"); }
        c->o = q; c->cap = cap;
    }
    c->o[c->n] = o;
    return &c->o[c->n++];
}
static Ins *emit(Cx *x, int op, int d, int a, int b, int c) {
    return put_op(x, &x->main, (Ins){(uint16_t)op, (uint16_t)d, (uint16_t)a, (uint16_t)b, (uint16_t)c, 0, 0});
}
static int op_args(int op) {
    switch (op) {
        case O_FMAD: case O_SEL: return 3;
        case O_MOV: case O_FNEG: case O_FABS: case O_FSQRT: case O_FRSQ: case O_FFLOOR: case O_FCEIL: case O_FTRUNC: case O_FROUND: case O_FFRACT: case O_FSIN: case O_FCOS:
        case O_FTAN: case O_FASIN: case O_FACOS: case O_FATAN: case O_FEXP: case O_FLOG: case O_FEXP2: case O_FLOG2: case O_FSINH: case O_FCOSH: case O_FTANH: case O_FASINH:
        case O_FACOSH: case O_FATANH: case O_FSIGN: case O_FISNAN: case O_FISINF: case O_INEG: case O_INOT: case O_IABS: case O_ISIGN: case O_F2I: case O_F2U: case O_I2F:
        case O_U2F: case O_M2F: case O_M2I: case O_DDX: case O_DDY: return 1;
        default: return 2;
    }
}
/* the result of a pure operation: a constant, a value computed once a draw, or a new temporary */
static int op3(Cx *x, int op, int a, int b, int c) {
    const int n = op_args(op);
    if (n < 3) c = a;
    if (n < 2) b = a;
    const int ka = kind(x, a), kb = kind(x, b), kc = kind(x, c);
    if (op == O_DDX || op == O_DDY) { x->uses_deriv = 1; if (ka) return kf(x, 0); }
    if (op == O_FMAD) {
        if (is_f(x, a, 0) || is_f(x, b, 0)) return c;
        if (is_f(x, a, 1)) return op3(x, O_FADD, b, c, 0);
        if (is_f(x, b, 1)) return op3(x, O_FADD, a, c, 0);
        if (is_f(x, c, 0)) return op3(x, O_FMUL, a, b, 0);
    } else if (op == O_FMUL) {
        if (is_f(x, a, 1)) return b;
        if (is_f(x, b, 1)) return a;
        if (is_f(x, a, 0) || is_f(x, b, 0)) return kf(x, 0);
    } else if (op == O_FADD) {
        if (is_f(x, a, 0)) return b;
        if (is_f(x, b, 0)) return a;
    } else if ((op == O_FSUB && is_f(x, b, 0)) || (op == O_FDIV && is_f(x, b, 1))) return a;
    else if (op == O_FPOW && is_const(x, b)) {
        const float e = x->cval[b].f;
        if (e == 1.0f) return a;
        if (e == 2.0f) return op3(x, O_FMUL, a, a, 0);
        if (e == 0.5f) return op3(x, O_FSQRT, a, 0, 0);
    } else if (op == O_SEL && ka == 1) return x->cval[a].i ? b : c;
    if (ka == 1 && kb == 1 && kc == 1) {
        Cell r[4][LANES];
        const Ins o = {(uint16_t)op, 3, 0, 1, 2, 0, 0};
        memset(r, 0, sizeof r);
        for (int i = 0; i < 4; i++) { r[0][i] = x->cval[a]; r[1][i] = x->cval[b]; r[2][i] = x->cval[c]; }
        run_pure(&o, r);
        return konst(x, r[3][0]);
    }
    if (ka && kb && kc) {
        for (int i = x->pre.n - 1; i >= 0 && i > x->pre.n - 64; i--) {
            const Ins *o = &x->pre.o[i];
            if (o->op == op && o->a == a && o->b == b && o->c == c) return o->d;
        }
        const int d = perm(x, 1, 2);
        (void)put_op(x, &x->pre, (Ins){(uint16_t)op, (uint16_t)d, (uint16_t)a, (uint16_t)b, (uint16_t)c, 0, 0});
        return d;
    }
    const int d = temp(x, 1);
    (void)emit(x, op, d, a, b, c);
    return d;
}
#define op2(x, op, a, b) op3(x, op, a, b, 0)
#define op1(x, op, a) op3(x, op, a, 0, 0)

/* a value into a register, in the running lanes */
static void store_reg(Cx *x, int d, int s) {
    if (d == s) return;
    if (x->full) {
        Code *c = &x->main;      /* the operation that made the temporary writes to its destination instead */
        if ((s & TEMP) && c->n > x->labels) {
            Ins *o = &c->o[c->n - 1];
            if (o->d == s && o->op < O_PURE_END && o->op != O_MOVM && s != d && (s & ~TEMP) == x->ntemp - 1) { o->d = (uint16_t)d; return; }
        }
        (void)emit(x, O_MOV, d, s, s, s);
    } else (void)emit(x, O_MOVM, d, s, x->rx, s);
}
static int here(Cx *x) { x->labels = x->main.n; return x->main.n; }      /* a place that is jumped to */

/* ---- values ---- */
static Val val_new(Ty *t) { Val v; memset(&v, 0, sizeof v); v.t = t; v.dyn = -1; return v; }
static Val val_at(Ty *t, int base) {
    Val v = val_new(t);
    v.base = base;
    if (!is_agg(t)) for (int i = 0; i < t->size; i++) v.c[i] = (uint16_t)(base + i);
    return v;
}
static Val scalar(Cx *x, TBase b, int r) { Val v = val_new(ty_num(x, b, 1, 1)); v.c[0] = (uint16_t)r; return v; }
static int gather(Cx *x, int reg, int dyn, int dmax) {
    const int d = temp(x, 1);
    emit(x, O_GATHER, d, reg, dyn, 0)->imm = dmax;
    return d;
}
static Val load(Cx *x, Val v) {      /* a value whose places are known */
    if (v.dyn < 0) return v;
    Val r = val_new(v.t);
    if (is_agg(v.t)) {
        r.base = temp(x, v.t->size);
        for (int i = 0; i < v.t->size; i++) emit(x, O_GATHER, r.base + i, v.base + i, v.dyn, 0)->imm = v.dmax;
        return r;
    }
    for (int i = 0; i < v.t->size; i++) r.c[i] = (uint16_t)gather(x, v.c[i], v.dyn, v.dmax);
    return r;
}
static int comp(const Val *v, int i) { return is_agg(v->t) ? v->base + i : v->c[i]; }
static void store(Cx *x, const Val *d, Val s) {
    s = load(x, s);
    const int n = d->t->size;
    if (d->dyn >= 0) {
        for (int i = 0; i < n; i++) { Ins *o = emit(x, O_SCATTER, comp(d, i), comp(&s, i), d->dyn, x->rx); o->imm = d->dmax; }
        return;
    }
    if (n > 1) {      /* v.xy = v.yx: read everything before writing */
        int clash = 0;
        for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) clash = clash || comp(d, i) == comp(&s, j);
        if (clash) {
            const int t = temp(x, n);
            for (int i = 0; i < n; i++) (void)emit(x, O_MOV, t + i, comp(&s, i), 0, 0);
            for (int i = 0; i < n; i++) (void)emit(x, x->full ? O_MOV : O_MOVM, comp(d, i), t + i, x->rx, 0);
            return;
        }
    }
    for (int i = n - 1; i >= 0; i--) store_reg(x, comp(d, i), comp(&s, i));
}
static int conv_reg(Cx *x, int r, TBase from, TBase to) {
    if (from == to) return r;
    switch (to) {
        case TB_FLOAT: return op1(x, from == TB_INT ? O_I2F : from == TB_UINT ? O_U2F : O_M2F, r);
        case TB_INT: return from == TB_FLOAT ? op1(x, O_F2I, r) : from == TB_UINT ? r : op1(x, O_M2I, r);
        case TB_UINT: return from == TB_FLOAT ? op1(x, O_F2U, r) : from == TB_INT ? r : op1(x, O_M2I, r);
        default: return from == TB_FLOAT ? op2(x, O_FNE, r, kf(x, 0)) : op2(x, O_INE, r, ki(x, 0));
    }
}
static Val conv(Cx *x, Val v, TBase to) {
    v = load(x, v);
    if (v.t->b == to || is_agg(v.t) || v.t->b == TB_SAMPLER) return v;
    Val r = val_new(ty_num(x, to, v.t->rows, v.t->cols));
    for (int i = 0; i < v.t->size; i++) r.c[i] = (uint16_t)conv_reg(x, v.c[i], v.t->b, to);
    return r;
}
static int implicit(TBase from, TBase to) { return from == to || (to == TB_FLOAT && (from == TB_INT || from == TB_UINT)) || (to == TB_UINT && from == TB_INT); }
static Val coerce(Cx *x, Val v, Ty *t, const char *what) {      /* to the type of a variable, parameter or result */
    if (same_ty(v.t, t)) return v;
    if (!is_agg(t) && !is_agg(v.t) && is_num(t) && is_num(v.t) && v.t->rows == t->rows && v.t->cols == t->cols && implicit(v.t->b, t->b)) return conv(x, v, t->b);
    bad(x, "'%s' : cannot convert from '%s' to '%s'", what, ty_name(x, v.t), ty_name(x, t));
}

static Val ex(Cx *x, GNode *n);
static Var *find(Cx *x, const char *name) {
    for (Var *v = x->vars; v; v = v->up) if (v->name == name) return v;
    return NULL;
}
static Var *declare(Cx *x, const char *name, Ty *t, int q, int base) {
    Var *v = mem(x, sizeof *v);
    v->name = name; v->t = t; v->q = q; v->base = base; v->up = x->vars;
    x->vars = v;
    return v;
}
static int const_int(Cx *x, GNode *n) {
    const Val v = load(x, ex(x, n));
    if ((v.t->b != TB_INT && v.t->b != TB_UINT) || v.t->size != 1 || !is_const(x, v.c[0])) bad(x, "constant integer expression required");
    return x->cval[v.c[0]].i;
}
static int impure(const GNode *n) {      /* may it do more than give a value? (calls are taken as if they did) */
    if (!n) return 0;
    if (n->k == GN_ASSIGN || n->k == GN_POST || n->k == GN_CALL) return 1;
    for (const GNode *a = n->a; a; a = a->next) { if (impure(a)) return 1; if (n->k != GN_CTOR && n->k != GN_INIT) break; }
    return impure(n->b) || impure(n->c);
}

/* arithmetic on whole values */
static Val zip(Cx *x, int op, const Val *a, const Val *b, Ty *t) {
    Val r = val_new(t);
    const int sa = a->t->size == 1, sb = b->t->size == 1;
    for (int i = 0; i < t->size; i++) r.c[i] = (uint16_t)op2(x, op, a->c[sa ? 0 : i], b->c[sb ? 0 : i]);
    return r;
}
static Val map1(Cx *x, int op, const Val *a) {
    Val r = val_new(a->t);
    for (int i = 0; i < a->t->size; i++) r.c[i] = (uint16_t)op1(x, op, a->c[i]);
    return r;
}
static int dot_regs(Cx *x, const uint16_t *a, int sa, const uint16_t *b, int sb, int n) {
    int r = op2(x, O_FMUL, a[0], b[0]);
    for (int i = 1; i < n; i++) r = op3(x, O_FMAD, a[i * sa], b[i * sb], r);
    return r;
}
static Val matmul(Cx *x, const Val *a, const Val *b) {
    const int ar = a->t->rows, ac = a->t->cols, br = b->t->rows, bc = b->t->cols;
    if (ac == 1) {      /* row vector * matrix */
        if (ar != br) return val_new(NULL);
        Val r = val_new(ty_num(x, TB_FLOAT, bc, 1));
        for (int c = 0; c < bc; c++) r.c[c] = (uint16_t)dot_regs(x, a->c, 1, b->c + c * br, 1, br);
        return r;
    }
    if (ac != br) return val_new(NULL);
    Val r = val_new(ty_num(x, TB_FLOAT, ar, bc));
    for (int c = 0; c < bc; c++) for (int i = 0; i < ar; i++) r.c[c * ar + i] = (uint16_t)dot_regs(x, a->c + i, ar, b->c + c * br, 1, ac);
    return r;
}
static int all_eq(Cx *x, const Val *a, const Val *b, const Ty *t, int off) {      /* a mask */
    int m = km(x, 1);
    if (t->b == TB_STRUCT) { for (int i = 0; i < t->n; i++) m = op2(x, O_IAND, m, all_eq(x, a, b, t->f[i].t, off + t->f[i].off)); return m; }
    if (t->b == TB_ARRAY) { for (int i = 0; i < t->n; i++) m = op2(x, O_IAND, m, all_eq(x, a, b, t->el, off + i * t->el->size)); return m; }
    for (int i = 0; i < t->size; i++) { const int e = op2(x, t->b == TB_FLOAT ? O_FEQ : O_IEQ, comp(a, off + i), comp(b, off + i)); m = i || off ? op2(x, O_IAND, m, e) : e; }
    return m;
}
static Val arith(Cx *x, int op, Val a, Val b) {
    a = load(x, a); b = load(x, b);
    const char sym[4] = {(char)(op & 255), (char)(op >> 8 & 255), 0, 0};
    if (op == OP2('=', '=') || op == OP2('!', '=')) {
        if (is_num(a.t) && is_num(b.t) && a.t->b != b.t->b) { const TBase to = a.t->b == TB_FLOAT || b.t->b == TB_FLOAT ? TB_FLOAT : TB_UINT; a = conv(x, a, to); b = conv(x, b, to); }
        if (!same_ty(a.t, b.t)) goto mismatch;
        int m = all_eq(x, &a, &b, a.t, 0);
        if (op != OP2('=', '=')) m = op1(x, O_INOT, m);
        return scalar(x, TB_BOOL, m);
    }
    if (op == OP2('&', '&') || op == OP2('|', '|') || op == OP2('^', '^')) {
        if (a.t->b != TB_BOOL || b.t->b != TB_BOOL || a.t->size != 1 || b.t->size != 1) goto mismatch;
        return scalar(x, TB_BOOL, op2(x, op == OP2('&', '&') ? O_IAND : op == OP2('|', '|') ? O_IOR : O_IXOR, a.c[0], b.c[0]));
    }
    if (!is_num(a.t) || !is_num(b.t)) goto mismatch;
    const int shift = op == OP2('<', '<') || op == OP2('>', '>');
    if (!shift && a.t->b != b.t->b) { const TBase to = a.t->b == TB_FLOAT || b.t->b == TB_FLOAT ? TB_FLOAT : TB_UINT; a = conv(x, a, to); b = conv(x, b, to); }
    const TBase k = a.t->b;
    if (op == '<' || op == '>' || op == OP2('<', '=') || op == OP2('>', '=')) {
        if (a.t->size != 1 || b.t->size != 1) goto mismatch;
        const int swap = (op & 255) == '>', le = op >> 8;
        const int o = k == TB_FLOAT ? (le ? O_FLE : O_FLT) : k == TB_INT ? (le ? O_ILE : O_ILT) : (le ? O_ULE : O_ULT);
        return scalar(x, TB_BOOL, swap ? op2(x, o, b.c[0], a.c[0]) : op2(x, o, a.c[0], b.c[0]));
    }
    if (op == '*' && (a.t->cols > 1 || b.t->cols > 1) && a.t->size > 1 && b.t->size > 1) {
        const Val r = matmul(x, &a, &b);
        if (!r.t) goto mismatch;
        return r;
    }
    if (a.t->size > 1 && b.t->size > 1 && (a.t->rows != b.t->rows || a.t->cols != b.t->cols)) goto mismatch;
    int o = -1;
    if (k == TB_FLOAT) o = op == '+' ? O_FADD : op == '-' ? O_FSUB : op == '*' ? O_FMUL : op == '/' ? O_FDIV : -1;
    else switch (op) {
        case '+': o = O_IADD; break; case '-': o = O_ISUB; break; case '*': o = O_IMUL; break;
        case '/': o = k == TB_INT ? O_IDIV : O_UDIV; break; case '%': o = k == TB_INT ? O_IMOD : O_UMOD; break;
        case '&': o = O_IAND; break; case '|': o = O_IOR; break; case '^': o = O_IXOR; break;
        case OP2('<', '<'): o = O_ISHL; break; case OP2('>', '>'): o = k == TB_INT ? O_ISHR : O_USHR; break; default: break;
    }
    if (o < 0) goto mismatch;
    Ty *t = a.t->size >= b.t->size ? a.t : b.t;
    /* a product that was just made and is added at once: one instruction */
    if (o == O_FADD) for (int side = 0; side < 2; side++) {
        const Val *p = side ? &b : &a, *q = side ? &a : &b;
        const int n = p->t->size;
        if (n != t->size || x->main.n - x->labels < n) continue;
        int ok = 1;
        for (int i = 0; i < n && ok; i++) {
            const Ins *m = &x->main.o[x->main.n - n + i];
            ok = m->op == O_FMUL && m->d == p->c[i] && (m->d & TEMP);
            for (int j = 0; j < q->t->size && ok; j++) ok = q->c[j] != p->c[i];
        }
        if (!ok) continue;
        for (int i = 0; i < n; i++) { Ins *m = &x->main.o[x->main.n - n + i]; m->op = O_FMAD; m->c = q->c[q->t->size == 1 ? 0 : i]; }
        return *p;
    }
    return zip(x, o, &a, &b, t);
mismatch:
    bad(x, "'%s' : wrong operand types: no operation '%s' exists that takes a left-hand operand of type '%s' and a right operand of type '%s'", sym, sym, ty_name(x, a.t), ty_name(x, b.t));
}

/* ---- control flow ---- */
static int new_mask(Cx *x) { return temp(x, 1); }
static void mask_off(Cx *x, int r) { if (r) (void)emit(x, O_ANDN, x->rx, x->rx, r, 0); }      /* rx &= ~r */
/* rx = the lanes of `saved` that have not left since */
static void rejoin(Cx *x, int saved) {
    (void)emit(x, O_MOV, x->rx, saved, 0, 0);
    if (x->nloop && x->loop[x->nloop - 1].uses_brk) mask_off(x, x->loop[x->nloop - 1].brk);
    if (x->nloop && x->loop[x->nloop - 1].uses_cnt) mask_off(x, x->loop[x->nloop - 1].cnt);
    if (x->nfr && x->fr[x->nfr - 1].used) mask_off(x, x->fr[x->nfr - 1].ret);
    if (x->discs) mask_off(x, x->disc);
}
static int leavers(const Cx *x) {      /* changes when some lanes left for good */
    return x->discs * 1000000 + (x->nfr ? x->fr[x->nfr - 1].used * 10000 : 0) + (x->nloop ? x->loop[x->nloop - 1].uses_brk * 100 + x->loop[x->nloop - 1].uses_cnt : 0);
}
static void stmt(Cx *x, GNode *n);
static void branch(Cx *x, int c, GNode *a, GNode *b, void (*fa)(Cx *, GNode *, void *), void *arg) {
    /* if (c) a; else b;  through fa(node, arg) */
    const int was = x->full, l0 = leavers(x), saved = new_mask(x), cond = new_mask(x);
    (void)emit(x, O_MOV, saved, x->rx, 0, 0);
    (void)emit(x, O_MOV, cond, c, 0, 0);
    (void)emit(x, O_IAND, x->rx, saved, cond, 0);
    x->full = 0;
    int j = x->main.n;
    (void)emit(x, O_JNONE, 0, x->rx, 0, 0);
    fa(x, a, arg);
    x->main.o[j].imm = here(x);
    if (b) {
        (void)emit(x, O_ANDN, x->rx, saved, cond, 0);
        j = x->main.n;
        (void)emit(x, O_JNONE, 0, x->rx, 0, 0);
        fa(x, b, arg);
        x->main.o[j].imm = here(x);
    }
    if (leavers(x) != l0) { rejoin(x, saved); x->full = 0; }
    else {
        (void)emit(x, O_MOV, x->rx, saved, 0, 0);
        if (!was) rejoin(x, saved);
        x->full = was;
    }
}
static void st_fn(Cx *x, GNode *n, void *arg) { (void)arg; const int t = x->ntemp; Var *v = x->vars; stmt(x, n); x->vars = v; x->ntemp = t; }
static void ex_into(Cx *x, GNode *n, void *arg) { Val *d = arg; const int t = x->ntemp; Val v = coerce(x, ex(x, n), d->t, "?:"); store(x, d, v); x->ntemp = t; }

static int written_in(const GNode *n, const char *name) {      /* is the variable assigned to, or passed on, in this tree? */
    for (; n; n = n->next) {
        if (n->k == GN_ASSIGN || n->k == GN_POST || n->k == GN_CALL) {
            for (const GNode *a = n->a; a; a = a->next) {
                const GNode *r = a;
                while (r && (r->k == GN_FIELD || r->k == GN_INDEX)) r = r->a;
                if (r && r->k == GN_ID && r->name == name) return 1;
                if (n->k != GN_CALL) break;
            }
        }
        if (n->k == GN_DECL && n->name == name) return 1;
        if (written_in(n->a, name) || written_in(n->b, name) || written_in(n->c, name) || written_in(n->d, name)) return 1;
    }
    return 0;
}
static int leaves(const GNode *n, int in_loop) {      /* break or continue of this loop, or a return */
    for (; n; n = n->next) {
        if (n->k == GN_RETURN || n->k == GN_DISCARD || ((n->k == GN_BREAK || n->k == GN_CONT) && !in_loop)) return 1;
        const int l = in_loop || n->k == GN_FOR || n->k == GN_WHILE || n->k == GN_DO;
        if (n->k >= GN_DECL && (leaves(n->a, l) || leaves(n->b, l) || leaves(n->c, l) || leaves(n->d, l))) return 1;
    }
    return 0;
}
/* for (int i = A; i < B; i += C) with constants, few and short rounds: the body again and again, i a constant in each */
static int unroll(Cx *x, GNode *n) {
    const GNode *d = n->a, *c = n->b, *s = n->c;
    if (!d || d->k != GN_DECL || !d->a || !c || c->k != GN_BIN || c->a->k != GN_ID || c->a->name != d->name || !s || d->t->size != 1 || !is_num(d->t)) return 0;
    if ((s->k != GN_ASSIGN && s->k != GN_POST) || s->a->k != GN_ID || s->a->name != d->name) return 0;
    if (written_in(n->d, d->name) || impure(c->b) || impure(d->a) || (s->k == GN_ASSIGN && impure(s->b))) return 0;
    if (c->op != '<' && c->op != '>' && c->op != OP2('<', '=') && c->op != OP2('>', '=') && c->op != OP2('!', '=')) return 0;
    if (leaves(n->d, 0)) return 0;
    const int isf = d->t->b == TB_FLOAT, t0 = x->ntemp, m0 = x->main.n;
    const Val a = conv(x, ex(x, d->a), d->t->b), e = conv(x, ex(x, c->b), d->t->b);
    int step = 0;
    if (s->k == GN_ASSIGN) { const Val k = conv(x, ex(x, s->b), d->t->b); step = k.c[0]; if ((s->op != '+' && s->op != '-') || k.t->size != 1) step = -1; }
    if (x->main.n != m0 || !is_const(x, a.c[0]) || !is_const(x, e.c[0]) || (s->k == GN_ASSIGN && (step < 0 || !is_const(x, step)))) { x->ntemp = t0; x->main.n = m0; return 0; }
    const double from = isf ? x->cval[a.c[0]].f : x->cval[a.c[0]].i, to = isf ? x->cval[e.c[0]].f : x->cval[e.c[0]].i;
    double by = s->k == GN_POST ? 1.0 : isf ? x->cval[step].f : x->cval[step].i;
    if (s->op == '-') by = -by;
    int rounds = 0;
    for (float f = (float)from; rounds <= 256; rounds++) {
        const double v = isf ? f : from + rounds * by;
        const int go = c->op == '<' ? v < to : c->op == '>' ? v > to : c->op == OP2('<', '=') ? v <= to : c->op == OP2('>', '=') ? v >= to : v != to;
        if (!go) break;
        f += (float)by;
    }
    if (rounds > 256 || (long)rounds * n->d->cost > 6000) return 0;
    float f = (float)from;
    for (int i = 0; i < rounds; i++) {
        Var *was = x->vars, *v = declare(x, d->name, d->t, Q_CONST, 0);
        v->base = isf ? kf(x, f) : ki(x, (int64_t)(from + i * by));
        f += (float)by;
        st_fn(x, n->d, NULL);
        x->vars = was;
    }
    return 1;
}
static void loop(Cx *x, GNode *cond, int first, GNode *step, GNode *body) {
    if (x->nloop >= 32) bad(x, "loops nested too deeply");
    const int was = x->full, saved = new_mask(x), l0 = leavers(x), t0 = x->ntemp;
    x->loop[x->nloop].brk = new_mask(x); x->loop[x->nloop].cnt = new_mask(x); x->loop[x->nloop].uses_brk = 1; x->loop[x->nloop].uses_cnt = 1; x->loop[x->nloop].sw = 0;
    const int brk = x->loop[x->nloop].brk, cnt = x->loop[x->nloop].cnt;
    (void)t0;
    x->nloop++;
    (void)emit(x, O_MOV, saved, x->rx, 0, 0);
    (void)emit(x, O_MOV, brk, km(x, 0), 0, 0);
    (void)emit(x, O_MOV, cnt, km(x, 0), 0, 0);
    x->full = 0;
    const int top = here(x);
    int out = -1;
    if (cond && first) {
        const int t = x->ntemp;
        const Val c = load(x, ex(x, cond));
        if (c.t->b != TB_BOOL || c.t->size != 1) bad(x, "boolean expression expected");
        const int stay = new_mask(x);
        (void)emit(x, O_IAND, stay, x->rx, c.c[0], 0);
        (void)emit(x, O_ANDN, x->rx, x->rx, c.c[0], 0);
        (void)emit(x, O_IOR, brk, brk, x->rx, 0);
        (void)emit(x, O_MOV, x->rx, stay, 0, 0);
        x->ntemp = t;
        out = x->main.n;
        (void)emit(x, O_JNONE, 0, x->rx, 0, 0);
    }
    st_fn(x, body, NULL);
    (void)emit(x, O_MOV, cnt, km(x, 0), 0, 0);
    x->loop[x->nloop - 1].uses_cnt = 0;
    rejoin(x, saved);      /* those that said `continue` are back */
    x->loop[x->nloop - 1].uses_cnt = 1;
    if (step) { const int t = x->ntemp; (void)ex(x, step); x->ntemp = t; }
    if (cond && !first) {
        const int t = x->ntemp;
        const Val c = load(x, ex(x, cond));
        if (c.t->b != TB_BOOL || c.t->size != 1) bad(x, "boolean expression expected");
        (void)emit(x, O_IAND, x->rx, x->rx, c.c[0], 0);
        (void)emit(x, O_ANDN, brk, saved, x->rx, 0);
        x->ntemp = t;
    }
    const int j = x->main.n;
    (void)emit(x, O_JNONE, 0, x->rx, 0, 0);
    emit(x, O_JMP, 0, 0, 0, 0)->imm = top;
    const int end = here(x);
    x->main.o[j].imm = end;
    if (out >= 0) x->main.o[out].imm = end;
    x->nloop--;
    if (leavers(x) != l0) { rejoin(x, saved); x->full = 0; }
    else if (was) { (void)emit(x, O_MOV, x->rx, saved, 0, 0); x->full = 1; }
    else rejoin(x, saved);
}
static void leave(Cx *x, int into) {      /* the running lanes go to the mask `into` */
    (void)emit(x, O_IOR, into, into, x->rx, 0);
    (void)emit(x, O_MOV, x->rx, km(x, 0), 0, 0);
    x->full = 0;
}
static void do_switch(Cx *x, GNode *n) {
    const Val v = load(x, ex(x, n->a));
    if ((v.t->b != TB_INT && v.t->b != TB_UINT) || v.t->size != 1) bad(x, "switch needs an integer");
    if (x->nloop >= 32) bad(x, "loops nested too deeply");
    const int was = x->full, l0 = leavers(x), saved = new_mask(x), sel = new_mask(x), none = new_mask(x), act = new_mask(x);
    (void)emit(x, O_MOV, saved, x->rx, 0, 0);
    (void)emit(x, O_MOV, sel, v.c[0], 0, 0);
    (void)emit(x, O_MOV, none, km(x, 1), 0, 0);
    (void)emit(x, O_MOV, act, km(x, 0), 0, 0);
    for (GNode *s = n->b->a; s; s = s->next) if (s->k == GN_CASE && s->a) { const int t = x->ntemp, e = op2(x, O_IEQ, sel, ki(x, const_int(x, s->a))); (void)emit(x, O_ANDN, none, none, e, 0); x->ntemp = t; }
    /* `break` leaves the switch; `continue` belongs to the loop around it, whose mask is shared */
    x->loop[x->nloop].brk = new_mask(x);
    x->loop[x->nloop].uses_brk = 1; x->loop[x->nloop].sw = 1;
    x->loop[x->nloop].cnt = x->nloop ? x->loop[x->nloop - 1].cnt : 0; x->loop[x->nloop].uses_cnt = x->nloop ? x->loop[x->nloop - 1].uses_cnt : 0;
    (void)emit(x, O_MOV, x->loop[x->nloop].brk, km(x, 0), 0, 0);
    x->nloop++;
    x->full = 0;
    (void)emit(x, O_MOV, x->rx, km(x, 0), 0, 0);
    Var *vars = x->vars;
    for (GNode *s = n->b->a; s; s = s->next) {
        if (s->k != GN_CASE) { stmt(x, s); continue; }
        const int t = x->ntemp, e = s->a ? op2(x, O_IEQ, sel, ki(x, const_int(x, s->a))) : none;
        (void)emit(x, O_IOR, act, act, e, 0);
        (void)emit(x, O_IAND, act, act, saved, 0);
        rejoin(x, act);
        x->ntemp = t;
    }
    x->vars = vars;
    x->nloop--;
    if (leavers(x) != l0 || !was) { rejoin(x, saved); x->full = 0; }
    else { (void)emit(x, O_MOV, x->rx, saved, 0, 0); x->full = 1; }
}
static void decl(Cx *x, GNode *n) {
    x->line = n->line;
    if (n->t->b == TB_VOID) bad(x, "'%s' : illegal use of type 'void'", n->name);
    if (n->t->b == TB_ARRAY && n->t->n == 0) bad(x, "'%s' : array size required", n->name);
    if (n->op == Q_CONST) {
        if (!n->a) bad(x, "'%s' : const variables must be initialized", n->name);
        const int m0 = x->main.n;
        const int t0 = x->ntemp;
        Val v = load(x, n->a->k == GN_INIT ? (n->a->t = n->t, ex(x, n->a)) : coerce(x, ex(x, n->a), n->t, "="));
        int fixed = 1;
        for (int i = 0; i < n->t->size; i++) fixed = fixed && kind(x, comp(&v, i)) != 0;
        if (fixed && !is_agg(n->t)) { x->main.n = m0; x->ntemp = t0; Var *w = declare(x, n->name, n->t, Q_CONST, 0); w->val = mem(x, sizeof v); *w->val = v; w->bound = 1; return; }
        if (fixed) {      /* an array of constants: side by side */
            const int b = perm(x, n->t->size, 2);
            for (int i = 0; i < n->t->size; i++) { const int s = comp(&v, i); if (is_const(x, s)) { x->kind[b + i] = 1; x->cval[b + i] = x->cval[s]; } else (void)put_op(x, &x->pre, (Ins){O_MOV, (uint16_t)(b + i), (uint16_t)s, 0, 0, 0, 0}); }
            x->main.n = m0; x->ntemp = t0;
            (void)declare(x, n->name, n->t, Q_CONST, b);
            return;
        }
        x->ntemp = t0 > x->ntemp ? t0 : x->ntemp;
        const int base = temp(x, n->t->size);
        const Val d = val_at(n->t, base);
        store(x, &d, v);
        (void)declare(x, n->name, n->t, Q_CONST, base);
        return;
    }
    const int base = temp(x, n->t->size), t0 = x->ntemp;
    if (n->a) {
        const Val d = val_at(n->t, base);
        if (n->a->k == GN_INIT) n->a->t = n->t;
        const Val v = coerce(x, ex(x, n->a), n->t, "=");
        const int f = x->full;      /* a new variable: the other lanes have no use for it */
        const int same = n->t->size > 0;
        x->full = f || same;
        store(x, &d, v);
        x->full = f;
    } else for (int i = 0; i < n->t->size; i++) (void)emit(x, O_MOV, base + i, ki(x, 0), 0, 0);
    x->ntemp = t0;
    (void)declare(x, n->name, n->t, Q_NONE, base);
}
static void stmt(Cx *x, GNode *n) {
    x->line = n->line;
    if (--x->budget < 0) bad(x, "shader too large");
    const int t0 = x->ntemp;
    switch (n->k) {
        case GN_DECL: decl(x, n); return;
        case GN_EXPR: (void)ex(x, n->a); break;
        case GN_EMPTY: break;
        case GN_BLOCK: {
            Var *v = x->vars;
            for (GNode *s = n->a; s; s = s->next) stmt(x, s);
            if (n->op == 1) return;
            x->vars = v;
            break;
        }
        case GN_IF: {
            const Val c = load(x, ex(x, n->a));
            if (c.t->b != TB_BOOL || c.t->size != 1) bad(x, "boolean expression expected");
            if (is_const(x, c.c[0])) { GNode *s = x->cval[c.c[0]].i ? n->b : n->c; if (s) st_fn(x, s, NULL); break; }
            branch(x, c.c[0], n->b, n->c, st_fn, NULL);
            break;
        }
        case GN_FOR: {
            Var *v = x->vars;
            if (!unroll(x, n)) {
                if (n->a) stmt(x, n->a);
                loop(x, n->b, 1, n->c, n->d);
            }
            x->vars = v;
            break;
        }
        case GN_WHILE: loop(x, n->a, 1, NULL, n->b); break;
        case GN_DO: loop(x, n->a, 0, NULL, n->b); break;
        case GN_SWITCH: do_switch(x, n); break;
        case GN_CASE: bad(x, "case outside of a switch");
        case GN_BREAK:
            if (!x->nloop) bad(x, "break statement only allowed in switch and loops");
            leave(x, x->loop[x->nloop - 1].brk);
            break;
        case GN_CONT: {
            int k = x->nloop - 1;
            while (k >= 0 && x->loop[k].sw) k--;
            if (k < 0) bad(x, "continue statement only allowed in loops");
            leave(x, x->loop[k].cnt);
            break;
        }
        case GN_DISCARD:
            if (!x->pixel) bad(x, "'discard' : not supported in this stage");
            if (!x->discs) x->discs = 1; else x->discs++;
            leave(x, x->disc);
            break;
        case GN_RETURN: {
            const int k = x->nfr - 1;
            Ty *t = x->fr[k].val.t;
            if ((t->b == TB_VOID) != (n->a == NULL)) bad(x, n->a ? "void function cannot return a value" : "non-void function must return a value");
            if (n->a) store(x, &x->fr[k].val, coerce(x, ex(x, n->a), t, "return"));
            if (n->op == 1) break;      /* the end of the function: nothing is left to skip */
            x->fr[k].used++;
            leave(x, x->fr[k].ret);
            break;
        }
        default: bad(x, "not a statement");
    }
    x->ntemp = t0;
}

/* ---- calls ---- */
static Val run_fn(Cx *x, Fn *f, Val *a, int na) {
    if (!f->body) bad(x, "'%s' : function is declared but has no body", f->name);
    if (f->busy) bad(x, "'%s' : recursive functions are not allowed", f->name);
    if (x->nfr >= 64) bad(x, "calls nested too deeply");
    const int line = x->line, was = x->full, nloop = x->nloop;
    const int res = f->ret->b == TB_VOID ? 0 : temp(x, f->ret->size);
    const int t0 = x->ntemp;
    const int ret = new_mask(x), saved = new_mask(x);
    Var *vars = x->vars;
    int base[24];
    for (int i = 0; i < na; i++) {
        Ty *t = f->p[i].t;
        Val v = a[i];
        base[i] = -1;
        if (f->p[i].q == Q_IN) {
            v = load(x, v);
            int alone = !f->p[i].written && !v.lv;      /* a value nobody changes needs no copy */
            if (!f->p[i].written && v.lv == 2) {
                alone = 1;
                for (int j = 0; j < na; j++) if (f->p[j].q != Q_IN) alone = 0;
            }
            if (is_agg(t) && v.lv) alone = 0;
            if (t->b == TB_SAMPLER) alone = 1;
            if (alone) { a[i] = v; continue; }
        }
        base[i] = temp(x, t->size);
        const Val d = val_at(t, base[i]);
        if (f->p[i].q != Q_OUT) { x->full = 1; store(x, &d, v); x->full = was; }
    }
    /* the variables of the caller are out of sight: only globals and parameters */
    Var *g = x->vars;
    while (g && g->q == Q_NONE && g->bound != 2) g = g->up;
    x->vars = g;
    for (Var *v = vars; v; v = v->up) if (v->bound == 2) { x->vars = v; break; }
    for (int i = 0; i < na; i++) {
        if (!f->p[i].name) continue;
        Var *v = declare(x, f->p[i].name, f->p[i].t, f->p[i].q == Q_IN && !f->p[i].written && base[i] < 0 ? Q_CONST : Q_IN, base[i]);
        if (base[i] < 0) { v->val = mem(x, sizeof(Val)); *v->val = a[i]; v->val->lv = 0; v->bound = 1; }
    }
    const int k = x->nfr++;
    x->fr[k].ret = ret; x->fr[k].used = 0;
    x->fr[k].val = f->ret->b == TB_VOID ? val_new(f->ret) : val_at(f->ret, res);
    x->nloop = 0;
    if (nloop) { /* the loops around the call stay as they are: inside, only this function's own count */ }
    f->busy = 1;
    int many = leaves(f->body, 1);
    GNode *last = f->body->a;
    while (last && last->next) last = last->next;
    if (last && last->k == GN_RETURN) last->op = 1;
    if (many) { (void)emit(x, O_MOV, ret, km(x, 0), 0, 0); (void)emit(x, O_MOV, saved, x->rx, 0, 0); }
    const int d0 = x->discs;
    for (GNode *s = f->body->a; s; s = s->next) stmt(x, s);
    f->busy = 0;
    const int left = x->fr[k].used || x->discs != d0;
    x->nfr--;
    x->nloop = nloop;
    if (left) {
        x->full = 0;
        rejoin(x, saved);
        if (was && x->discs == d0) x->full = 1;
    } else x->full = was;
    x->line = line;
    for (int i = 0; i < na; i++) if (f->p[i].q != Q_IN) {
        Val v = val_at(f->p[i].t, base[i]);
        store(x, &a[i], same_ty(v.t, a[i].t) ? v : conv(x, v, a[i].t->b));
    }
    x->vars = vars;
    x->ntemp = t0;
    return f->ret->b == TB_VOID ? val_new(f->ret) : val_at(f->ret, res);
}

static Val vec_like(Cx *x, const Val *v, int n) {      /* a scalar stands for a vector of equal components */
    Val r = *v;
    r.t = ty_num(x, v->t->b, n, 1);
    if (v->t->size == 1) for (int i = 0; i < n; i++) r.c[i] = v->c[0];
    return r;
}
static int line_up(Cx *x, const int *r, int n) {      /* the registers one after the other */
    int ok = 1;
    for (int i = 1; i < n; i++) ok = ok && r[i] == r[0] + i;
    if (ok) return r[0];
    const int b = temp(x, n);
    for (int i = 0; i < n; i++) (void)emit(x, O_MOV, b + i, r[i], 0, 0);
    return b;
}
static Val texture_call(Cx *x, const char *name, Val *a, int na) {
    const int dim = a[0].t->dim, shadow = a[0].t->shadow;
    static const int want[] = {2, 3, 3, 3};
    int flags = 0, k = want[dim], c[8], nc = 0, extra = -1, grad = -1;
    if (strstr(name, "Size")) {
        const int lod = na > 1 ? conv(x, a[1], TB_INT).c[0] : ki(x, 0), d = temp(x, 4);
        Ins *o = emit(x, O_TEXSIZE, d, a[0].c[0], lod, 0);
        o->imm = dim << TX_DIM;
        return val_at(ty_num(x, TB_INT, dim == 0 || dim == 2 ? 2 : 3, 1), d);
    }
    const int fetch = strcmp(name, "texelFetch") == 0 || strcmp(name, "texelFetchOffset") == 0, proj = strstr(name, "Proj") != NULL, lod = strstr(name, "Lod") != NULL;
    if (na < 2) bad(x, "'%s' : no matching overloaded function found", name);
    Val p = conv(x, a[1], fetch ? TB_INT : TB_FLOAT);
    const int need_c = k + shadow;
    if (proj ? p.t->size < k + 1 : p.t->size < k) bad(x, "'%s' : no matching overloaded function found", name);
    for (int i = 0; i < k; i++) c[nc++] = p.c[i];
    if (proj) for (int i = 0; i < k; i++) c[i] = op2(x, O_FDIV, c[i], p.c[p.t->size - 1]);
    if (shadow) c[nc++] = p.t->size > k ? p.c[k] : kf(x, 0);
    (void)need_c;
    int next = 2;
    if (fetch) { flags = TX_FETCH; extra = na > 2 ? conv(x, a[2], TB_INT).c[0] : ki(x, 0); next = 3; }
    else if (lod) { if (na < 3) bad(x, "'%s' : no matching overloaded function found", name); flags = TX_LOD; extra = conv(x, a[2], TB_FLOAT).c[0]; next = 3; }
    else if (strstr(name, "Grad")) {
        if (na < 4) bad(x, "'%s' : no matching overloaded function found", name);
        const Val dx = conv(x, a[2], TB_FLOAT), dy = conv(x, a[3], TB_FLOAT);
        int g[8], ng = 0;
        for (int i = 0; i < 2; i++) g[ng++] = dx.c[i < dx.t->size ? i : 0];
        for (int i = 0; i < 2; i++) g[ng++] = dy.c[i < dy.t->size ? i : 0];
        grad = line_up(x, g, 4);
        flags = TX_GRAD; next = 4;
    }
    if (strstr(name, "Offset")) {
        if (na <= next) bad(x, "'%s' : no matching overloaded function found", name);
        const Val o = conv(x, a[next++], TB_INT);
        if (fetch) for (int i = 0; i < o.t->size && i < k; i++) c[i] = op2(x, O_IADD, c[i], o.c[i]);
        else {
            const int d = temp(x, 4);
            emit(x, O_TEXSIZE, d, a[0].c[0], ki(x, 0), 0)->imm = dim << TX_DIM;
            for (int i = 0; i < o.t->size && i < k; i++) c[i] = op2(x, O_FADD, c[i], op2(x, O_FDIV, op1(x, O_I2F, o.c[i]), op1(x, O_I2F, d + i)));
        }
    }
    if (!flags && na > next) { flags = TX_BIAS; extra = conv(x, a[next], TB_FLOAT).c[0]; }
    const int at = line_up(x, c, nc), d = temp(x, 4);
    Ins *o = emit(x, O_TEX, d, at, a[0].c[0], flags & TX_GRAD ? grad : extra >= 0 ? extra : at);
    o->imm = flags | dim << TX_DIM | (shadow ? TX_SHADOW : 0);
    if (shadow && strncmp(name, "shadow", 6) != 0) return scalar(x, TB_FLOAT, d);
    if (shadow) for (int i = 1; i < 4; i++) emit(x, O_MOV, d + i, d, 0, 0);      /* shadow2D(...) and its like have four */
    return val_at(ty_num(x, TB_FLOAT, 4, 1), d);
}
static int det_regs(Cx *x, const uint16_t *m, int n) {
    if (n == 1) return m[0];
    if (n == 2) return op2(x, O_FSUB, op2(x, O_FMUL, m[0], m[3]), op2(x, O_FMUL, m[2], m[1]));
    int r = -1;
    for (int c = 0; c < n; c++) {
        uint16_t s[9];
        int k = 0;
        for (int i = 0; i < n; i++) if (i != c) for (int j = 1; j < n; j++) s[k++] = m[i * n + j];
        const int t = op2(x, O_FMUL, m[c * n], det_regs(x, s, n - 1));
        r = r < 0 ? t : op2(x, c & 1 ? O_FSUB : O_FADD, r, t);
    }
    return r;
}
static Val builtin(Cx *x, const char *name, GNode *n, Val *a, int na, int *known) {
    static const struct { const char *n; int op; } one[] = {{"sin", O_FSIN}, {"cos", O_FCOS}, {"tan", O_FTAN}, {"asin", O_FASIN}, {"acos", O_FACOS}, {"exp", O_FEXP}, {"log", O_FLOG},
        {"exp2", O_FEXP2}, {"log2", O_FLOG2}, {"sqrt", O_FSQRT}, {"inversesqrt", O_FRSQ}, {"floor", O_FFLOOR}, {"ceil", O_FCEIL}, {"trunc", O_FTRUNC}, {"round", O_FROUND}, {"roundEven", O_FROUND},
        {"fract", O_FFRACT}, {"sinh", O_FSINH}, {"cosh", O_FCOSH}, {"tanh", O_FTANH}, {"asinh", O_FASINH}, {"acosh", O_FACOSH}, {"atanh", O_FATANH}, {"dFdx", O_DDX}, {"dFdy", O_DDY}};
#define IS(s) (strcmp(name, s) == 0)
#define ARGS(k) do { if (na != (k)) goto none; } while (0)
    *known = 1;
    if (na && a[0].t->b == TB_SAMPLER) {
        if (IS("Texel") || strncmp(name, "texture", 7) == 0 || strncmp(name, "texel", 5) == 0 || strncmp(name, "love_texture", 12) == 0 || strncmp(name, "shadow", 6) == 0) return texture_call(x, name, a, na);
    }
    for (int i = 0; i < na; i++) a[i].lv = a[i].lv ? 1 : 0;
    for (size_t i = 0; i < sizeof one / sizeof *one; i++) if (IS(one[i].n)) {
        ARGS(1);
        if (!is_num(a[0].t)) goto none;
        const Val v = conv(x, a[0], TB_FLOAT);
        return map1(x, one[i].op, &v);
    }
    if (IS("texture2D") || IS("Texel") || IS("texture")) goto none;
    if (IS("fwidth")) { ARGS(1); Val v = conv(x, a[0], TB_FLOAT), p = map1(x, O_DDX, &v), q = map1(x, O_DDY, &v); p = map1(x, O_FABS, &p); q = map1(x, O_FABS, &q); return zip(x, O_FADD, &p, &q, p.t); }
    if (IS("radians") || IS("degrees")) { ARGS(1); const Val v = conv(x, a[0], TB_FLOAT), k = scalar(x, TB_FLOAT, kf(x, name[0] == 'r' ? 0.017453292519943295 : 57.29577951308232)); return zip(x, O_FMUL, &v, &k, v.t); }
    if (IS("abs") || IS("sign")) {
        ARGS(1);
        if (!is_num(a[0].t)) goto none;
        const Val v = load(x, a[0]);
        return map1(x, v.t->b == TB_FLOAT ? (name[0] == 'a' ? O_FABS : O_FSIGN) : name[0] == 'a' ? O_IABS : O_ISIGN, &v);
    }
    if (IS("atan")) {
        if (na == 1) { const Val v = conv(x, a[0], TB_FLOAT); return map1(x, O_FATAN, &v); }
        ARGS(2);
        const Val p = conv(x, a[0], TB_FLOAT), q = conv(x, a[1], TB_FLOAT);
        return zip(x, O_FATAN2, &p, &q, p.t);
    }
    if (IS("pow")) { ARGS(2); const Val p = conv(x, a[0], TB_FLOAT), q = conv(x, a[1], TB_FLOAT); if (p.t->size != q.t->size) goto none; return zip(x, O_FPOW, &p, &q, p.t); }
    if (IS("mod")) { ARGS(2); const Val p = conv(x, a[0], TB_FLOAT), q = conv(x, a[1], TB_FLOAT); if (p.t->size != q.t->size && q.t->size != 1) goto none; return zip(x, O_FMOD, &p, &q, p.t); }
    if (IS("min") || IS("max") || IS("clamp")) {
        ARGS(name[0] == 'c' ? 3 : 2);
        TBase k = a[0].t->b;
        for (int i = 0; i < na; i++) { if (!is_num(a[i].t)) goto none; if (a[i].t->b == TB_FLOAT) k = TB_FLOAT; else if (a[i].t->b == TB_UINT && k == TB_INT) k = TB_UINT; }
        for (int i = 0; i < na; i++) a[i] = conv(x, a[i], k);
        const int lo = k == TB_FLOAT ? O_FMIN : k == TB_INT ? O_IMIN : O_UMIN, hi = k == TB_FLOAT ? O_FMAX : k == TB_INT ? O_IMAX : O_UMAX;
        for (int i = 1; i < na; i++) if (a[i].t->size != a[0].t->size && a[i].t->size != 1) goto none;
        if (na == 2) return zip(x, name[1] == 'i' ? lo : hi, &a[0], &a[1], a[0].t);
        const Val t = zip(x, hi, &a[0], &a[1], a[0].t);
        return zip(x, lo, &t, &a[2], a[0].t);
    }
    if (IS("mix") || IS("lerp")) {
        ARGS(3);
        if (a[2].t->b == TB_BOOL) {
            const Val p = load(x, a[0]), q = load(x, a[1]), m = load(x, a[2]);
            Val r = val_new(p.t);
            if (!same_ty(p.t, q.t) || m.t->size != p.t->size) goto none;
            for (int i = 0; i < p.t->size; i++) r.c[i] = (uint16_t)op3(x, O_SEL, m.c[i], q.c[i], p.c[i]);
            return r;
        }
        const Val p = conv(x, a[0], TB_FLOAT), q = conv(x, a[1], TB_FLOAT), t = conv(x, a[2], TB_FLOAT);
        if (p.t->size != q.t->size || (t.t->size != 1 && t.t->size != p.t->size)) goto none;
        Val r = val_new(p.t);
        for (int i = 0; i < p.t->size; i++) r.c[i] = (uint16_t)op3(x, O_FMAD, op2(x, O_FSUB, q.c[i], p.c[i]), t.c[t.t->size == 1 ? 0 : i], p.c[i]);
        return r;
    }
    if (IS("step")) {
        ARGS(2);
        const Val e = conv(x, a[0], TB_FLOAT), v = conv(x, a[1], TB_FLOAT);
        Val r = val_new(v.t);
        if (e.t->size != 1 && e.t->size != v.t->size) goto none;
        for (int i = 0; i < v.t->size; i++) r.c[i] = (uint16_t)op3(x, O_SEL, op2(x, O_FLT, v.c[i], e.c[e.t->size == 1 ? 0 : i]), kf(x, 0), kf(x, 1));
        return r;
    }
    if (IS("smoothstep")) {
        ARGS(3);
        const Val p = conv(x, a[0], TB_FLOAT), q = conv(x, a[1], TB_FLOAT), v = conv(x, a[2], TB_FLOAT);
        Val r = val_new(v.t);
        if ((p.t->size != 1 && p.t->size != v.t->size) || p.t->size != q.t->size) goto none;
        for (int i = 0; i < v.t->size; i++) {
            const int l = p.c[p.t->size == 1 ? 0 : i], h = q.c[q.t->size == 1 ? 0 : i];
            int t = op2(x, O_FDIV, op2(x, O_FSUB, v.c[i], l), op2(x, O_FSUB, h, l));
            t = op2(x, O_FMIN, op2(x, O_FMAX, t, kf(x, 0)), kf(x, 1));
            r.c[i] = (uint16_t)op2(x, O_FMUL, op2(x, O_FMUL, t, t), op3(x, O_FMAD, t, kf(x, -2), kf(x, 3)));
        }
        return r;
    }
    if (IS("length") || IS("distance") || IS("dot") || IS("normalize")) {
        ARGS(name[0] == 'l' || name[0] == 'n' ? 1 : 2);
        if (!is_num(a[0].t) || a[0].t->cols > 1) goto none;
        Val p = conv(x, a[0], TB_FLOAT);
        if (na == 2) { const Val q = conv(x, a[1], TB_FLOAT); if (q.t->size != p.t->size) goto none; if (IS("dot")) return scalar(x, TB_FLOAT, dot_regs(x, p.c, 1, q.c, 1, p.t->size)); p = zip(x, O_FSUB, &p, &q, p.t); }
        const int d = dot_regs(x, p.c, 1, p.c, 1, p.t->size);
        if (IS("normalize")) { const Val k = scalar(x, TB_FLOAT, op1(x, O_FRSQ, d)); return zip(x, O_FMUL, &p, &k, p.t); }
        return scalar(x, TB_FLOAT, p.t->size == 1 ? op1(x, O_FABS, p.c[0]) : op1(x, O_FSQRT, d));
    }
    if (IS("cross")) {
        ARGS(2);
        const Val p = conv(x, a[0], TB_FLOAT), q = conv(x, a[1], TB_FLOAT);
        if (p.t->size != 3 || q.t->size != 3) goto none;
        Val r = val_new(p.t);
        for (int i = 0; i < 3; i++) { const int j = (i + 1) % 3, k = (i + 2) % 3; r.c[i] = (uint16_t)op2(x, O_FSUB, op2(x, O_FMUL, p.c[j], q.c[k]), op2(x, O_FMUL, q.c[j], p.c[k])); }
        return r;
    }
    if (IS("reflect") || IS("faceforward") || IS("refract")) {
        ARGS(IS("reflect") ? 2 : 3);
        const Val i = conv(x, a[0], TB_FLOAT), m = conv(x, a[1], TB_FLOAT);
        const int sz = i.t->size;
        if (sz != m.t->size) goto none;
        Val r = val_new(i.t);
        if (IS("reflect")) {
            const int k = op2(x, O_FMUL, kf(x, -2), dot_regs(x, m.c, 1, i.c, 1, sz));
            for (int j = 0; j < sz; j++) r.c[j] = (uint16_t)op3(x, O_FMAD, k, m.c[j], i.c[j]);
            return r;
        }
        const Val e = conv(x, a[2], TB_FLOAT);
        if (IS("faceforward")) {
            const int neg = op2(x, O_FLT, dot_regs(x, e.c, 1, m.c, 1, sz), kf(x, 0));
            for (int j = 0; j < sz; j++) r.c[j] = (uint16_t)op3(x, O_SEL, neg, i.c[j], op1(x, O_FNEG, i.c[j]));
            return r;
        }
        const int d = dot_regs(x, m.c, 1, i.c, 1, sz), eta = e.c[0];
        const int k = op2(x, O_FSUB, kf(x, 1), op2(x, O_FMUL, op2(x, O_FMUL, eta, eta), op2(x, O_FSUB, kf(x, 1), op2(x, O_FMUL, d, d))));
        const int f = op2(x, O_FADD, op2(x, O_FMUL, eta, d), op1(x, O_FSQRT, op2(x, O_FMAX, k, kf(x, 0)))), out = op2(x, O_FLT, k, kf(x, 0));
        for (int j = 0; j < sz; j++) r.c[j] = (uint16_t)op3(x, O_SEL, out, kf(x, 0), op2(x, O_FSUB, op2(x, O_FMUL, eta, i.c[j]), op2(x, O_FMUL, f, m.c[j])));
        return r;
    }
    if (IS("any") || IS("all")) {
        ARGS(1);
        const Val v = load(x, a[0]);
        if (v.t->b != TB_BOOL) goto none;
        int r = v.c[0];
        for (int i = 1; i < v.t->size; i++) r = op2(x, name[1] == 'n' ? O_IOR : O_IAND, r, v.c[i]);
        return scalar(x, TB_BOOL, r);
    }
    if (IS("not")) { ARGS(1); const Val v = load(x, a[0]); if (v.t->b != TB_BOOL) goto none; return map1(x, O_INOT, &v); }
    if (IS("isnan") || IS("isinf")) { ARGS(1); const Val v = conv(x, a[0], TB_FLOAT); Val r = map1(x, name[2] == 'n' ? O_FISNAN : O_FISINF, &v); r.t = ty_num(x, TB_BOOL, v.t->rows, 1); return r; }
    if (IS("lessThan") || IS("lessThanEqual") || IS("greaterThan") || IS("greaterThanEqual") || IS("equal") || IS("notEqual")) {
        ARGS(2);
        Val p = load(x, a[0]), q = load(x, a[1]);
        if (p.t->size != q.t->size) goto none;
        if (p.t->b != q.t->b) { p = conv(x, p, TB_FLOAT); q = conv(x, q, TB_FLOAT); }
        const int f = p.t->b == TB_FLOAT, u = p.t->b == TB_UINT;
        if (name[0] == 'e' || name[0] == 'n') { Val r = zip(x, f ? O_FEQ : O_IEQ, &p, &q, ty_num(x, TB_BOOL, p.t->rows, 1)); return name[0] == 'n' ? map1(x, O_INOT, &r) : r; }
        const int o = strstr(name, "Equal") ? (f ? O_FLE : u ? O_ULE : O_ILE) : f ? O_FLT : u ? O_ULT : O_ILT;
        return name[0] == 'l' ? zip(x, o, &p, &q, ty_num(x, TB_BOOL, p.t->rows, 1)) : zip(x, o, &q, &p, ty_num(x, TB_BOOL, p.t->rows, 1));
    }
    if (IS("matrixCompMult")) { ARGS(2); const Val p = load(x, a[0]), q = load(x, a[1]); if (!same_ty(p.t, q.t)) goto none; return zip(x, O_FMUL, &p, &q, p.t); }
    if (IS("outerProduct")) {
        ARGS(2);
        const Val p = conv(x, a[0], TB_FLOAT), q = conv(x, a[1], TB_FLOAT);
        Val r = val_new(ty_num(x, TB_FLOAT, p.t->size, q.t->size));
        for (int c = 0; c < q.t->size; c++) for (int i = 0; i < p.t->size; i++) r.c[c * p.t->size + i] = (uint16_t)op2(x, O_FMUL, p.c[i], q.c[c]);
        return r;
    }
    if (IS("transpose")) {
        ARGS(1);
        const Val p = load(x, a[0]);
        Val r = val_new(ty_num(x, TB_FLOAT, p.t->cols, p.t->rows));
        for (int c = 0; c < p.t->cols; c++) for (int i = 0; i < p.t->rows; i++) r.c[i * p.t->cols + c] = p.c[c * p.t->rows + i];
        return r;
    }
    if (IS("determinant") || IS("inverse")) {
        ARGS(1);
        const Val p = load(x, a[0]);
        const int k = p.t->rows;
        if (k != p.t->cols || k < 2) goto none;
        const int d = det_regs(x, p.c, k);
        if (name[0] == 'd') return scalar(x, TB_FLOAT, d);
        const int inv = op2(x, O_FDIV, kf(x, 1), d);
        Val r = val_new(p.t);
        for (int c = 0; c < k; c++) for (int i = 0; i < k; i++) {      /* the cofactor of row c, column i */
            uint16_t s[9];
            int m = 0;
            for (int cc = 0; cc < k; cc++) if (cc != i) for (int rr = 0; rr < k; rr++) if (rr != c) s[m++] = p.c[cc * k + rr];
            const int e = op2(x, O_FMUL, det_regs(x, s, k - 1), inv);
            r.c[c * k + i] = (uint16_t)((c + i) & 1 ? op1(x, O_FNEG, e) : e);
        }
        return r;
    }
    if (IS("modf")) {
        ARGS(2);
        const Val v = conv(x, a[0], TB_FLOAT), t = map1(x, O_FTRUNC, &v), r = zip(x, O_FSUB, &v, &t, v.t);
        store(x, &a[1], t);
        return r;
    }
    if (IS("floatBitsToInt") || IS("floatBitsToUint") || IS("intBitsToFloat") || IS("uintBitsToFloat")) {
        ARGS(1);
        Val v = load(x, a[0]);
        v.t = ty_num(x, name[0] == 'f' ? (name[11] == 'I' ? TB_INT : TB_UINT) : TB_FLOAT, v.t->rows, 1);
        v.lv = 0;
        return v;
    }
    if (IS("noise1") || IS("noise2") || IS("noise3") || IS("noise4")) return vec_like(x, &(Val){ty_num(x, TB_FLOAT, 1, 1), {(uint16_t)kf(x, 0)}, 0, -1, 0, 0}, name[5] - '0');
    *known = 0;
    return val_new(NULL);
none:
    (void)n;
    bad(x, "'%s' : no matching overloaded function found", name);
#undef IS
#undef ARGS
}
static Val call(Cx *x, GNode *n) {
    Val a[24];
    int na = 0;
    for (GNode *q = n->a; q; q = q->next) { if (na >= 24) bad(x, "too many arguments"); a[na++] = ex(x, q); }
    x->line = n->line;
    Fn *best = NULL;
    int score = 1 << 20;
    for (Fn *f = x->fns; f; f = f->next) {
        if (f->name != n->name) continue;
        if (f->np != na) continue;
        int s = 0;
        for (int i = 0; i < na && s >= 0; i++) {
            const Ty *t = f->p[i].t, *v = a[i].t;
            if (same_ty(t, v)) continue;
            const Ty *from = f->p[i].q == Q_OUT ? t : v, *to = f->p[i].q == Q_OUT ? v : t;
            if (!is_num(t) || !is_num(v) || t->rows != v->rows || t->cols != v->cols || !implicit(from->b, to->b)) s = -1;
            else s += 1 + (to->b == TB_FLOAT);
        }
        if (s >= 0 && s < score) { score = s; best = f; }
    }
    if (best) {
        for (int i = 0; i < na; i++) {
            if (best->p[i].q == Q_IN) { if (!same_ty(best->p[i].t, a[i].t)) a[i] = conv(x, a[i], best->p[i].t->b); }
            else if (!a[i].lv) bad(x, "'%s' : cannot pass a value to an out parameter", n->name);
            else if (best->p[i].q == Q_INOUT && !same_ty(best->p[i].t, a[i].t)) bad(x, "'%s' : no matching overloaded function found", n->name);
        }
        return run_fn(x, best, a, na);
    }
    int known;
    for (int i = 0; i < na; i++) if (a[i].t->b == TB_VOID) bad(x, "'%s' : void value used", n->name);
    const Val r = builtin(x, n->name, n, a, na, &known);
    if (!known) bad(x, "'%s' : no matching overloaded function found", n->name);
    return r;
}
static Val construct(Cx *x, GNode *n) {
    Ty *t = n->t;
    if (t->b == TB_ARRAY || t->b == TB_STRUCT) {
        if (t->b == TB_ARRAY && t->n == 0) t = ty_array(x, t->el, n->op);
        Val r = val_new(t);
        const int want = t->n;
        if (n->op != want) bad(x, "'constructor' : %s", n->op < want ? "not enough data provided for construction" : "too many arguments");
        Val *v = mem(x, (size_t)(want + 1) * sizeof *v);
        int i = 0, fixed = 1;
        for (GNode *q = n->a; q; q = q->next, i++) {
            Ty *e = t->b == TB_ARRAY ? t->el : t->f[i].t;
            if (q->k == GN_INIT) q->t = e;
            v[i] = load(x, coerce(x, ex(x, q), e, "constructor"));
            for (int k = 0; k < e->size; k++) fixed = fixed && is_const(x, comp(&v[i], k));
        }
        r.base = fixed ? perm(x, t->size, 1) : temp(x, t->size);
        for (int at = i = 0; i < want; i++) {
            const int sz = v[i].t->size;
            for (int k = 0; k < sz; k++, at++) {
                if (fixed) x->cval[r.base + at] = x->cval[comp(&v[i], k)];
                else (void)emit(x, O_MOV, r.base + at, comp(&v[i], k), 0, 0);
            }
        }
        return r;
    }
    if (t->b == TB_VOID || t->b == TB_SAMPLER || !n->a) bad(x, "'constructor' : not enough data provided for construction");
    Val r = val_new(t), first = load(x, ex(x, n->a));
    if (is_agg(first.t) || first.t->b == TB_SAMPLER || first.t->b == TB_VOID) bad(x, "'constructor' : cannot convert parameter 1 from '%s' to '%s'", ty_name(x, first.t), ty_name(x, t));
    if (!n->a->next) {
        const Val v = conv(x, first, t->b);
        if (v.t->size == 1) {      /* everywhere, or on the diagonal */
            for (int i = 0; i < t->size; i++) r.c[i] = (uint16_t)(t->cols > 1 && i / t->rows != i % t->rows ? kf(x, 0) : v.c[0]);
            return r;
        }
        if (t->cols > 1 && v.t->cols > 1) {      /* the corner of another matrix */
            for (int c = 0; c < t->cols; c++) for (int i = 0; i < t->rows; i++)
                r.c[c * t->rows + i] = (uint16_t)(c < v.t->cols && i < v.t->rows ? v.c[c * v.t->rows + i] : kf(x, c == i));
            return r;
        }
        if (v.t->size < t->size) bad(x, "'constructor' : not enough data provided for construction");
        for (int i = 0; i < t->size; i++) r.c[i] = v.c[i];
        return r;
    }
    int at = 0;
    for (GNode *q = n->a; q; q = q->next) {
        const Val v = conv(x, q == n->a ? first : ex(x, q), t->b);
        if (is_agg(v.t)) bad(x, "'constructor' : cannot convert to '%s'", ty_name(x, t));
        if (at >= t->size) bad(x, "'constructor' : too many arguments");
        for (int i = 0; i < v.t->size && at < t->size; i++) r.c[at++] = v.c[i];
    }
    if (at < t->size) bad(x, "'constructor' : not enough data provided for construction");
    return r;
}
static Val field(Cx *x, GNode *n) {
    Val v = ex(x, n->a);
    x->line = n->line;
    if (n->op == 1) return scalar(x, TB_INT, ki(x, v.t->b == TB_ARRAY ? v.t->n : v.t->cols > 1 ? v.t->cols : v.t->rows));
    if (v.t->b == TB_STRUCT) {
        for (int i = 0; i < v.t->n; i++) if (v.t->f[i].name == n->name) {
            Val r = val_at(v.t->f[i].t, v.base + v.t->f[i].off);
            r.dyn = v.dyn; r.dmax = v.dmax; r.lv = v.lv;
            return r;
        }
        bad(x, "'%s' : no such field in structure '%s'", n->name, ty_name(x, v.t));
    }
    if (v.t->b == TB_ARRAY || v.t->b == TB_SAMPLER || v.t->b == TB_VOID || v.t->cols > 1) bad(x, "'%s' : vector swizzle selection expected on a '%s'", n->name, ty_name(x, v.t));
    static const char *const sets[] = {"xyzw", "rgba", "stpq"};
    const size_t len = strlen(n->name);
    for (int s = 0; s < 3 && len <= 4; s++) {
        Val r = v;
        size_t i = 0;
        int twice = 0;
        for (; i < len; i++) {
            const char *p = strchr(sets[s], n->name[i]);
            if (!p) break;
            const int k = (int)(p - sets[s]);
            if (k >= v.t->rows) bad(x, "'%s' : vector swizzle selection out of range", n->name);
            r.c[i] = v.c[k];
            for (size_t j = 0; j < i; j++) twice = twice || r.c[j] == r.c[i];
        }
        if (i < len) continue;
        r.t = ty_num(x, v.t->b, (int)len, 1);
        if (twice) r.lv = 0;
        return r;
    }
    bad(x, "'%s' : illegal vector field selection", n->name);
}
static Val index_of(Cx *x, GNode *n) {
    Val v = ex(x, n->a);
    const Val i = load(x, ex(x, n->b));
    x->line = n->line;
    if ((i.t->b != TB_INT && i.t->b != TB_UINT) || i.t->size != 1) bad(x, "'[]' : integer expression required");
    Ty *t = v.t->b == TB_ARRAY ? v.t->el : v.t->cols > 1 ? ty_num(x, TB_FLOAT, v.t->rows, 1) : v.t->rows > 1 && !is_agg(v.t) && v.t->b != TB_SAMPLER ? ty_num(x, v.t->b, 1, 1) : NULL;
    if (!t) bad(x, "'[' : left of '[' is not of type array, matrix, or vector");
    const int count = v.t->b == TB_ARRAY ? v.t->n : v.t->cols > 1 ? v.t->cols : v.t->rows, sz = t->size;
    if (is_const(x, i.c[0])) {
        const int k = x->cval[i.c[0]].i;
        if (k < 0 || k >= count) bad(x, "'[' : array index out of range '%d'", k);
        Val r;
        if (v.t->b == TB_ARRAY) r = val_at(t, v.base + k * sz);
        else { r = val_new(t); for (int j = 0; j < sz; j++) r.c[j] = v.c[k * sz + j]; }
        r.dyn = v.dyn; r.dmax = v.dmax; r.lv = v.lv;
        return r;
    }
    if (v.t->b != TB_ARRAY) {      /* a vector or a matrix: its components side by side */
        int ok = 1;
        for (int j = 1; j < v.t->size; j++) ok = ok && v.c[j] == v.c[0] + j;
        if (!ok || v.dyn >= 0) {
            v = load(x, v);
            const int b = temp(x, v.t->size);
            for (int j = 0; j < v.t->size; j++) (void)emit(x, O_MOV, b + j, v.c[j], 0, 0);
            for (int j = 0; j < v.t->size; j++) v.c[j] = (uint16_t)(b + j);
            v.lv = 0;
        }
    }
    int off = op2(x, O_IMUL, op2(x, O_IMAX, op2(x, O_IMIN, i.c[0], ki(x, count - 1)), ki(x, 0)), ki(x, sz));
    if (v.dyn >= 0) off = op2(x, O_IADD, off, v.dyn);
    Val r;
    if (v.t->b == TB_ARRAY) r = val_at(t, v.base);
    else { r = val_new(t); for (int j = 0; j < sz; j++) r.c[j] = v.c[j]; }
    r.lv = v.lv;
    r.dyn = off; r.dmax = (count - 1) * sz + (v.dyn >= 0 ? v.dmax : 0);
    return r;
}
static int prefixed(const char *s, const char *p) { const size_t n = strlen(p); return strncmp(s, p, n) == 0 && (s[n] == '.' || s[n] == '[' || s[n] == 0); }
static void mark_uniform(Cx *x, const char *name) { for (int i = 0; i < x->nuni; i++) if (prefixed(x->uni[i].name, name)) x->uni[i].used = 1; }
static Val ex(Cx *x, GNode *n) {
    if (--x->budget < 0) bad(x, "shader too large");
    x->line = n->line;
    switch (n->k) {
        case GN_NUM: return n->v.k == GK_FLOAT ? scalar(x, TB_FLOAT, kf(x, n->v.f)) : scalar(x, n->v.k == GK_UINT ? TB_UINT : TB_INT, ki(x, (int32_t)n->v.u));
        case GN_BOOL: return scalar(x, TB_BOOL, km(x, n->op));
        case GN_ID: {
            const Var *v = find(x, n->name);
            if (!v) bad(x, "'%s' : undeclared identifier", n->name);
            if (v->q == Q_UNIFORM) mark_uniform(x, v->name);
            if (x->pixel && v->base == x->fragdepth && strcmp(v->name, "gl_FragDepth") == 0) x->writes_depth = 1;
            if (v->bound == 1) return *v->val;
            Val r = val_at(v->t, v->base);
            if (v->q != Q_CONST && v->q != Q_UNIFORM && v->q != Q_ATTR && !(v->q == Q_VARYING && x->pixel)) r.lv = x->nfr && v->bound != 2 && v->base >= 0 && (v->base & TEMP) ? 2 : 1;
            return r;
        }
        case GN_UN: {
            const Val v = load(x, ex(x, n->a));
            if (n->op == '!') { if (v.t->b != TB_BOOL || v.t->size != 1) bad(x, "'!' : wrong operand type"); return map1(x, O_INOT, &v); }
            if (!is_num(v.t)) bad(x, "'%c' : wrong operand type", n->op);
            if (n->op == '+') { Val r = v; r.lv = 0; return r; }
            if (n->op == '~') { if (v.t->b == TB_FLOAT) bad(x, "'~' : wrong operand type"); return map1(x, O_INOT, &v); }
            return map1(x, v.t->b == TB_FLOAT ? O_FNEG : O_INEG, &v);
        }
        case GN_BIN: {
            Val a = load(x, ex(x, n->a));
            const int lazy = (n->op == OP2('&', '&') || n->op == OP2('|', '|')) && impure(n->b) && n->b->cost > 12;
            if (lazy && a.t->b == TB_BOOL && a.t->size == 1) {      /* the right side only where it matters */
                const int r = temp(x, 1);
                Val d = val_at(a.t, r);
                (void)emit(x, O_MOV, r, a.c[0], 0, 0);
                const int c = n->op == OP2('&', '&') ? r : op1(x, O_INOT, r);
                branch(x, c, n->b, NULL, ex_into, &d);
                x->line = n->line;
                return d;
            }
            if (a.lv) {      /* (the right side may change it) */
                if (impure(n->b)) { Val c = a; for (int i = 0; i < a.t->size && !is_agg(a.t); i++) { c.c[i] = (uint16_t)temp(x, 1); (void)emit(x, O_MOV, c.c[i], a.c[i], 0, 0); } a = c; }
            }
            const Val b = load(x, ex(x, n->b));
            x->line = n->line;
            return arith(x, n->op, a, b);
        }
        case GN_COMMA: (void)ex(x, n->a); return ex(x, n->b);
        case GN_COND: {
            const Val c = load(x, ex(x, n->a));
            if (c.t->b != TB_BOOL || c.t->size != 1) bad(x, "boolean expression expected");
            if (is_const(x, c.c[0])) return ex(x, x->cval[c.c[0]].i ? n->b : n->c);
            if (!((impure(n->b) && n->b->cost > 12) || (impure(n->c) && n->c->cost > 12))) {
                Val a = load(x, ex(x, n->b)), b = load(x, ex(x, n->c));
                x->line = n->line;
                if (is_num(a.t) && is_num(b.t) && a.t->b != b.t->b) { a = conv(x, a, TB_FLOAT); b = conv(x, b, TB_FLOAT); }
                if (!same_ty(a.t, b.t)) bad(x, "'?:' : mismatching types '%s' and '%s'", ty_name(x, a.t), ty_name(x, b.t));
                Val r = val_new(a.t);
                if (is_agg(a.t)) { r.base = temp(x, a.t->size); for (int i = 0; i < a.t->size; i++) (void)emit(x, O_SEL, r.base + i, c.c[0], a.base + i, b.base + i); }
                else for (int i = 0; i < a.t->size; i++) r.c[i] = (uint16_t)op3(x, O_SEL, c.c[0], a.c[i], b.c[i]);
                return r;
            }
            /* only one side runs: its type must be known first, so it is compiled once for that and thrown away */
            const int m = x->main.n, p = x->pre.n, t = x->ntemp, l = x->labels, ds = x->discs;
            const Val first = ex(x, n->b);
            Ty *ty = first.t;
            Ty *tz = NULL;
            x->main.n = m;
            tz = ex(x, n->c).t;
            x->main.n = m; x->ntemp = t; x->labels = l; x->discs = ds;
            (void)p;
            if (ty->b != tz->b && is_num(ty) && is_num(tz)) ty = ty_num(x, TB_FLOAT, ty->rows, ty->cols);
            Val d = val_at(ty, temp(x, ty->size));
            branch(x, c.c[0], n->b, n->c, ex_into, &d);
            return d;
        }
        case GN_ASSIGN: {
            const Val d = ex(x, n->a);
            if (!d.lv) { x->line = n->line; bad(x, "'assign' : l-value required (can't modify a const, a uniform or a value)"); }
            Val v;
            if (n->b->k == GN_INIT) n->b->t = d.t;
            v = ex(x, n->b);
            x->line = n->line;
            if (n->op) { if (n->isconst && d.t->b == TB_FLOAT) v = conv(x, v, TB_FLOAT); v = arith(x, n->op, d, v); }
            store(x, &d, coerce(x, v, d.t, "assign"));
            Val r = d;
            r.lv = 1;
            return r;
        }
        case GN_POST: {
            const Val d = ex(x, n->a);
            if (!d.lv || !is_num(d.t)) bad(x, "'++' : l-value required");
            const Val old = load(x, d);
            Val keep = val_new(d.t), one = scalar(x, d.t->b, d.t->b == TB_FLOAT ? kf(x, 1) : ki(x, 1));
            for (int i = 0; i < d.t->size; i++) { keep.c[i] = (uint16_t)temp(x, 1); (void)emit(x, O_MOV, keep.c[i], old.c[i], 0, 0); }
            store(x, &d, arith(x, n->op, keep, one));
            return keep;
        }
        case GN_CALL: return call(x, n);
        case GN_CTOR: return construct(x, n);
        case GN_INIT: if (!n->t) bad(x, "initializer list without a type"); return construct(x, n);
        case GN_FIELD: return field(x, n);
        case GN_INDEX: return index_of(x, n);
        default: bad(x, "not an expression");
    }
}

/* ---- a whole program ---- */
static const char gl_version[] = "#define __VERSION__ 330\n#define GL_core_profile 1\nconst int gl_MaxDrawBuffers = 8;\n";
/* (what follows is also put in front of a program that a graphics card runs, see gpu.inc) */
static const char gl_macros[] =
    "#define LOVE_GLSL1_ON_GLSL3 1\n#define LOVE_HIGHP_OR_MEDIUMP highp\n#define LOVE_EXT_TEXTURE_ARRAY_ENABLED 1\n"
    "#define number float\n#define Image sampler2D\n#define ArrayImage sampler2DArray\n#define CubeImage samplerCube\n#define VolumeImage sampler3D\n"
    "#define DepthImage sampler2DShadow\n#define DepthArrayImage sampler2DArrayShadow\n#define DepthCubeImage samplerCubeShadow\n#define extern uniform\n"
    "#define TransformMatrix ViewSpaceFromLocal\n#define ProjectionMatrix ClipSpaceFromView\n#define TransformProjectionMatrix ClipSpaceFromLocal\n#define NormalMatrix ViewNormalFromLocal\n"
    "#define gammaToLinear gammaToLinearFast\n#define linearToGamma linearToGammaFast\n#define gammaCorrectColor\n#define unGammaCorrectColor\n#define gammaCorrectColorPrecise\n"
    "#define unGammaCorrectColorPrecise\n#define gammaCorrectColorFast\n#define unGammaCorrectColorFast\n#define texture2DLod textureLod\n#define texture2DProj textureProj\n";
static const char gl_vertex_head[] = "#define VERTEX VERTEX\n#define love_Position gl_Position\n#define love_VertexID gl_VertexID\n#define love_InstanceID gl_InstanceID\n";
static const char gl_pixel_head[] = "#define PIXEL PIXEL\n#define love_MaxCanvases gl_MaxDrawBuffers\n#define love_PixelColor love_Canvases[0]\n#define gl_FragColor love_Canvases[0]\n#define gl_FragData love_Canvases\n"
    "#define love_PixelCoord (vec2(gl_FragCoord.x, (gl_FragCoord.y * love_ScreenSize.z) + love_ScreenSize.w))\n";
static const char gl_common[] =
    "uniform mat4 ViewSpaceFromLocal; uniform mat4 ClipSpaceFromView; uniform mat4 ClipSpaceFromLocal; uniform mat3 ViewNormalFromLocal; uniform vec4 love_ScreenSize;\n"
    "float gammaToLinearPrecise(float c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }\n"
    "vec3 gammaToLinearPrecise(vec3 c) { return vec3(gammaToLinearPrecise(c.r), gammaToLinearPrecise(c.g), gammaToLinearPrecise(c.b)); }\n"
    "vec4 gammaToLinearPrecise(vec4 c) { return vec4(gammaToLinearPrecise(c.rgb), c.a); }\n"
    "float linearToGammaPrecise(float c) { return c < 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055; }\n"
    "vec3 linearToGammaPrecise(vec3 c) { return vec3(linearToGammaPrecise(c.r), linearToGammaPrecise(c.g), linearToGammaPrecise(c.b)); }\n"
    "vec4 linearToGammaPrecise(vec4 c) { return vec4(linearToGammaPrecise(c.rgb), c.a); }\n"
    "float gammaToLinearFast(float c) { return c * (c * (c * 0.305306011 + 0.682171111) + 0.012522878); }\n"
    "vec3 gammaToLinearFast(vec3 c) { return c * (c * (c * 0.305306011 + 0.682171111) + 0.012522878); }\n"
    "vec4 gammaToLinearFast(vec4 c) { return vec4(gammaToLinearFast(c.rgb), c.a); }\n"
    "float linearToGammaFast(float c) { return max(1.055 * pow(max(c, 0.0), 0.41666666) - 0.055, 0.0); }\n"
    "vec3 linearToGammaFast(vec3 c) { return max(1.055 * pow(max(c, vec3(0.0)), vec3(0.41666666)) - 0.055, vec3(0.0)); }\n"
    "vec4 linearToGammaFast(vec4 c) { return vec4(linearToGammaFast(c.rgb), c.a); }\n";
static const char gl_vertex_main[] =
    "attribute vec4 VertexPosition; attribute vec4 VertexTexCoord; attribute vec4 VertexColor; attribute vec4 ConstantColor; varying vec4 VaryingTexCoord; varying vec4 VaryingColor;\n"
    "vec4 position(mat4 m, vec4 p);\n"
    "void main() { VaryingTexCoord = VertexTexCoord; VaryingColor = VertexColor * ConstantColor; gl_Position = position(ClipSpaceFromLocal, VertexPosition); }\n";
static const char gl_pixel_video[] =
    "uniform sampler2D love_VideoYChannel; uniform sampler2D love_VideoCbChannel; uniform sampler2D love_VideoCrChannel;\n"
    "vec4 VideoTexel(vec2 t) { vec3 y = vec3(Texel(love_VideoYChannel, t).r, Texel(love_VideoCbChannel, t).r, Texel(love_VideoCrChannel, t).r) + vec3(-0.0627451017, -0.501960814, -0.501960814);\n"
    "return vec4(dot(y, vec3(1.164, 0.0, 1.596)), dot(y, vec3(1.164, -0.391, -0.813)), dot(y, vec3(1.164, 2.018, 0.0)), 1.0); }\n"
    "varying vec4 VaryingTexCoord; varying vec4 VaryingColor;\n";
static const char gl_pixel_main[] = "uniform sampler2D MainTex; vec4 effect(vec4 c, Image t, vec2 uv, vec2 xy);\nvoid main() { love_PixelColor = effect(VaryingColor, MainTex, VaryingTexCoord.st, love_PixelCoord); }\n";
static const char gl_pixel_custom[] = "void effect();\nvoid main() { effect(); }\n";

static int add_uniform(Cx *x, const char *name, Ty *t) {      /* gives its first register */
    Ty *e = t->b == TB_ARRAY ? t->el : t;
    if (t->b == TB_STRUCT || is_agg(e)) {      /* every member is a uniform of its own: a.b, a[1].c */
        const int base = x->nperm;
        const int n = t->n;
        for (int i = 0; i < n; i++) {
            char b[200];
            const int k = t->b == TB_ARRAY ? snprintf(b, sizeof b, "%.90s[%d]", name, i) : snprintf(b, sizeof b, "%.90s.%.90s", name, t->f[i].name);
            (void)add_uniform(x, intern(x, b, k), t->b == TB_ARRAY ? t->el : t->f[i].t);
        }
        return base;
    }
    if (x->nuni >= 256) bad(x, "too many uniforms");
    Uni *u = &x->uni[x->nuni++];
    u->name = name; u->b = e->b; u->rows = e->rows; u->cols = e->cols; u->count = t->b == TB_ARRAY ? t->n : 1; u->dim = e->dim; u->shadow = e->shadow;
    u->reg = perm(x, t->size, 2);
    if (e->b == TB_SAMPLER) {      /* the value of a sampler is the number of its slot */
        u->slot = x->nslots;
        x->nslots += u->count;
        if (x->nslots > 64) bad(x, "too many samplers");
        for (int i = 0; i < u->count; i++) { x->kind[u->reg + i] = 1; x->cval[u->reg + i].i = u->slot + i; }
    }
    return u->reg;
}
/* compile: 0 = done. Results are in x (see lib_gl.c, which copies them) */
static int compile(Cx *x, const char *src, size_t n, int pixel) {
    Toks l = {0};
    x->pixel = pixel;
    x->gtail = &x->globals;
    x->budget = 400000;
    if (setjmp(x->bail)) return 1;
    read_text(x, &l, gl_version, sizeof gl_version - 1, 0);
    read_text(x, &l, gl_macros, sizeof gl_macros - 1, 0);
    if (pixel) read_text(x, &l, gl_pixel_head, sizeof gl_pixel_head - 1, 0); else read_text(x, &l, gl_vertex_head, sizeof gl_vertex_head - 1, 0);
    read_text(x, &l, gl_common, sizeof gl_common - 1, 0);
    int custom = 0;
    {   /* void effect() ? */
        char *t = mem(x, n + 1);
        memcpy(t, src, n);
        const char *p = t;
        while ((p = strstr(p, "effect")) != NULL) {
            const char *q = p;
            while (q > t && (q[-1] == ' ' || q[-1] == '\t' || q[-1] == '\n' || q[-1] == '\r')) q--;
            if (q >= t + 4 && q < p && strncmp(q - 4, "void", 4) == 0) custom = 1;
            p += 6;
        }
    }
    x->custom = custom;
    if (pixel) {
        read_text(x, &l, gl_pixel_video, sizeof gl_pixel_video - 1, 0);
        if (custom) read_text(x, &l, gl_pixel_custom, sizeof gl_pixel_custom - 1, 0); else read_text(x, &l, gl_pixel_main, sizeof gl_pixel_main - 1, 0);
    } else read_text(x, &l, gl_vertex_main, sizeof gl_vertex_main - 1, 0);
    read_text(x, &l, src, n, 1);
    Tok end = {0};
    end.line = x->pline;
    toks_add(x, &l, end);
    x->t = l.t; x->nt = l.n; x->i = 0;
    x->full = 1;
    x->rx = perm(x, 1, 0); x->disc = perm(x, 1, 0);
    /* constant expressions are wanted while reading (array sizes): constants are declared as soon as they are read */
    unit(x);
    x->line = 1;
    /* the language's own variables */
    Ty *v4 = ty_num(x, TB_FLOAT, 4, 1);
#define GLOBAL(nm, ty, q) (declare(x, intern(x, nm, (int)sizeof(nm) - 1), ty, q, perm(x, (ty)->size, 0)))
    if (pixel) {
        Ty *a = ty_array(x, v4, 8);
        Var *v = GLOBAL("love_Canvases", a, Q_FRAGOUT);
        for (int i = 0; i < 8; i++) x->fragout[i] = v->base + 4 * i;
        x->nfragout = 8;
        x->fragcoord = GLOBAL("gl_FragCoord", v4, Q_VARYING)->base;
        x->facing = GLOBAL("gl_FrontFacing", ty_num(x, TB_BOOL, 1, 1), Q_VARYING)->base;
        x->pointcoord = GLOBAL("gl_PointCoord", ty_num(x, TB_FLOAT, 2, 1), Q_VARYING)->base;
        x->fragdepth = GLOBAL("gl_FragDepth", ty_num(x, TB_FLOAT, 1, 1), Q_FRAGOUT)->base;
    } else {
        x->pos = GLOBAL("gl_Position", v4, Q_FRAGOUT)->base;
        x->psize = GLOBAL("gl_PointSize", ty_num(x, TB_FLOAT, 1, 1), Q_FRAGOUT)->base;
        x->vid = GLOBAL("gl_VertexID", ty_num(x, TB_INT, 1, 1), Q_ATTR)->base;
        x->iid = GLOBAL("gl_InstanceID", ty_num(x, TB_INT, 1, 1), Q_ATTR)->base;
    }
    GNode *init[256];
    int ni = 0;
    for (GNode *g = x->globals; g; g = g->next) for (GNode *d = g->k == GN_BLOCK ? g->a : g; d; d = g->k == GN_BLOCK ? d->next : NULL) {
        if (d->k != GN_DECL) continue;
        x->line = d->line;
        if (d->op == Q_CONST) { decl(x, d); continue; }
        if (d->t->b == TB_VOID || (d->t->b == TB_ARRAY && d->t->n == 0)) bad(x, "'%s' : bad type", d->name);
        const Var *was = find(x, d->name);
        if (was && was->q == d->op && same_ty(was->t, d->t)) continue;      /* declared again, as MainTex or VaryingColor may be */
        if (was) bad(x, "'%s' : redefinition", d->name);
        int base;
        if (d->op == Q_UNIFORM) base = add_uniform(x, d->name, d->t);
        else base = perm(x, d->t->size, 0);
        if (d->op == Q_ATTR || d->op == Q_VARYING) {
            GLink *k = (d->op == Q_VARYING) != pixel ? (d->op == Q_ATTR ? &x->in[x->nin] : &x->out[x->nout]) : &x->in[x->nin];
            int *cnt = (d->op == Q_VARYING) && !pixel ? &x->nout : &x->nin;
            if (*cnt >= 64) bad(x, "too many attributes or varyings");
            k->name = d->name; k->reg = base; k->size = d->t->size; k->flat = d->isconst || (!is_agg(d->t) && d->t->b != TB_FLOAT);
            (*cnt)++;
        }
        Var *v = declare(x, d->name, d->t, d->op, base);
        if (d->op == Q_FRAGOUT && pixel && d->t->size <= 4) v->base = x->fragout[0];
        if (d->a) { if (ni >= 256) bad(x, "too many globals"); init[ni++] = d; }
    }
    {   /* the last global: what functions see (bound 2 marks the border) */
        Var *b = declare(x, "", v4, Q_NONE, 0);
        b->bound = 2;
    }
    for (int i = 0; i < ni; i++) {
        GNode *d = init[i];
        const Var *v = find(x, d->name);
        x->line = d->line;
        if (d->a->k == GN_INIT) d->a->t = d->t;
        const Val w = coerce(x, ex(x, d->a), d->t, "=");
        if (d->op == Q_UNIFORM) {      /* the value it has until another is sent */
            for (int k = 0; k < d->t->size && k < 16; k++) if (is_const(x, comp(&w, k))) x->cval[v->base + k] = x->cval[comp(&w, k)];
            continue;
        }
        const Val to = val_at(d->t, v->base);
        store(x, &to, w);
        x->ntemp = 0;
    }
    const char *mn = intern(x, "main", 4);
    Fn *f = x->fns;
    while (f && f->name != mn) f = f->next;
    for (const Fn *g = x->fns; g; g = g->next) if (!g->body && (strcmp(g->name, "effect") == 0 || strcmp(g->name, "position") == 0)) { x->line = 1; bad(x, "'%s' : function is not defined", g->name); }
    (void)run_fn(x, f, NULL, 0);
    (void)emit(x, O_END, 0, 0, 0, 0);
    (void)put_op(x, &x->pre, (Ins){O_END, 0, 0, 0, 0, 0, 0});
    /* temporaries come after the permanent registers */
    if (x->nperm + x->maxtemp > MAX_REGS) bad(x, "shader too large");
    for (int i = 0; i < x->main.n; i++) {
        Ins *o = &x->main.o[i];
        if (o->d & TEMP) o->d = (uint16_t)((o->d & ~TEMP) + x->nperm);
        if (o->a & TEMP) o->a = (uint16_t)((o->a & ~TEMP) + x->nperm);
        if (o->b & TEMP) o->b = (uint16_t)((o->b & ~TEMP) + x->nperm);
        if (o->c & TEMP) o->c = (uint16_t)((o->c & ~TEMP) + x->nperm);
    }
    return 0;
#undef GLOBAL
}
