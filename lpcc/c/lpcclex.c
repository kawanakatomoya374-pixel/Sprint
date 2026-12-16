/* lpcclex.c: the lexer of LPCC (module `lpcclex`), the one part of the compiler written in C because it touches every byte of the source.
 * lex(src) -> array of tokens, the same tables the Sprint lexer made: {k, v, l, bol, sp [, un, lg | f]}.  Tokens that do not start a line and
 * carry no value of their own (identifiers, punctuators) are shared, so a program of 100000 tokens holds a few thousand token tables. */
#include <stdlib.h>
#include <string.h>
#include "lib/lib_int.h"

typedef struct {
    const char *p;
    uint32_t n, h;
    unsigned char kind, sp;
    SpValue tok;
    int used;
} Slot;

typedef struct {
    Slot *s;
    size_t cap, cnt;
} Intern;

static uint32_t hash_bytes(const char *p, size_t n, unsigned kind, unsigned sp) {
    uint32_t h = 2166136261u ^ (kind * 31u + sp);
    for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)p[i]) * 16777619u;
    return h;
}

static Slot *intern_find(Intern *t, const char *p, size_t n, unsigned kind, unsigned sp, uint32_t h) {
    size_t m = t->cap - 1, i = h & m;
    while (t->s[i].used) {
        Slot *e = &t->s[i];
        if (e->h == h && e->n == n && e->kind == kind && e->sp == sp && memcmp(e->p, p, n) == 0) return e;
        i = (i + 1) & m;
    }
    return &t->s[i];
}

static int intern_grow(Intern *t) {
    size_t oc = t->cap, nc = oc ? oc * 2 : 1024;
    Slot *ns = calloc(nc, sizeof(Slot));
    if (!ns) return 1;
    Slot *old = t->s;
    t->s = ns;
    t->cap = nc;
    for (size_t i = 0; i < oc; i++)
        if (old[i].used) *intern_find(t, old[i].p, old[i].n, old[i].kind, old[i].sp, old[i].h) = old[i];
    free(old);
    return 0;
}

static SpValue S(VM *vm, const char *s) { return vstr(vm, s, strlen(s)); }

static void setk(VM *vm, STable *t, const char *k, SpValue v) { table_set_str(vm, t, k, strlen(k), v); }

static SpValue new_tok(VM *vm, const char *kind, SpValue v, int64_t line, int bol, int sp, int extra) {
    STable *t = vm_new_table(vm, extra ? 8 : 6);
    setk(vm, t, "k", S(vm, kind));
    setk(vm, t, "v", v);
    if (line > 0) setk(vm, t, "l", v_int(line));
    setk(vm, t, "bol", v_bool(bol));
    setk(vm, t, "sp", v_bool(sp));
    return v_obj(T_TABLE, t);
}

static int is_idst(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80; }
static int is_dig(unsigned char c) { return c >= '0' && c <= '9'; }
static int is_hex(unsigned char c) { return is_dig(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
static int hexv(unsigned char c) { return is_dig(c) ? c - '0' : (c | 32) - 'a' + 10; }

static const char *const P2[] = {"->", "++", "--", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "##", NULL};

/* one escape sequence; *i is just after the backslash */
static int64_t esc(const unsigned char *s, size_t n, size_t *i) {
    unsigned char c = s[*i];
    switch (c) {
    case 'n': (*i)++; return 10;
    case 't': (*i)++; return 9;
    case 'r': (*i)++; return 13;
    case 'a': (*i)++; return 7;
    case 'b': (*i)++; return 8;
    case 'f': (*i)++; return 12;
    case 'v': (*i)++; return 11;
    case 'e': (*i)++; return 27;
    default: break;
    }
    if (c >= '0' && c <= '7') {
        int v = 0, k = 0;
        while (*i < n && k < 3 && s[*i] >= '0' && s[*i] <= '7') { v = v * 8 + (s[*i] - '0'); (*i)++; k++; }
        return v & 255;
    }
    if (c == 'x') {
        int v = 0;
        (*i)++;
        while (*i < n && is_hex(s[*i])) { v = v * 16 + hexv(s[*i]); (*i)++; }
        return v & 255;
    }
    (*i)++;
    return c;
}

static int lx_lex(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (need_str(vm, argv[0], "source")) return 1;
    SString *ss = AS_STR(argv[0]);
    size_t n = ss->len;
    unsigned char *s = malloc(n + 4);
    if (!s) return vm_set_error(vm, E_MEMORY, "out of memory");
    memcpy(s, ss->dp, n);
    s[n] = s[n + 1] = s[n + 2] = s[n + 3] = 0;
    Intern tab = {0};
    if (intern_grow(&tab)) { free(s); return vm_set_error(vm, E_MEMORY, "out of memory"); }
    SArray *out = vm_new_array(vm, (int64_t)(n / 4 + 16));
    size_t i = 0;
    int64_t line = 1;
    int bol = 1, sp = 0;
    while (i < n) {
        unsigned char c = s[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') { sp = 1; i++; continue; }
        if (c == '\n') { line++; bol = 1; sp = 0; i++; continue; }
        if (is_idst(c)) {
            size_t st = i++;
            while (is_idst(s[i]) || is_dig(s[i])) i++;
            SpValue tk;
            if (bol) {
                tk = new_tok(vm, "id", vstr(vm, (const char *)s + st, i - st), line, 1, sp, 0);
            } else {
                uint32_t h = hash_bytes((const char *)s + st, i - st, 0, (unsigned)sp);
                Slot *e = intern_find(&tab, (const char *)s + st, i - st, 0, (unsigned)sp, h);
                if (e->used) tk = e->tok;
                else {
                    tk = new_tok(vm, "id", vstr(vm, (const char *)s + st, i - st), 0, 0, sp, 0);
                    e->used = 1; e->p = (const char *)s + st; e->n = (uint32_t)(i - st); e->h = h; e->kind = 0; e->sp = (unsigned char)sp; e->tok = tk;
                    if (++tab.cnt * 2 > tab.cap && intern_grow(&tab)) { free(s); free(tab.s); return vm_set_error(vm, E_MEMORY, "out of memory"); }
                }
            }
            array_push(vm, out, tk);
        } else if (is_dig(c) || (c == '.' && is_dig(s[i + 1]))) {
            size_t ns = i;
            uint64_t v = 0;
            int isfloat = 0;
            int hex = (c == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X'));
            if (hex) {
                i += 2;
                while (is_hex(s[i])) { v = v * 16 + (uint64_t)hexv(s[i]); i++; }
            } else if (c == '0') {
                while (is_dig(s[i])) { v = v * 8 + (uint64_t)(s[i] - '0'); i++; }
            } else {
                while (is_dig(s[i])) { v = v * 10 + (uint64_t)(s[i] - '0'); i++; }
            }
            if (!hex && (s[i] == '.' || s[i] == 'e' || s[i] == 'E')) {
                isfloat = 1;
                if (s[i] == '.') i++;
                while (is_dig(s[i])) i++;
                if (s[i] == 'e' || s[i] == 'E') {
                    i++;
                    if (s[i] == '+' || s[i] == '-') i++;
                    while (is_dig(s[i])) i++;
                }
                char buf[128];
                size_t len = i - ns;
                if (len >= sizeof buf) len = sizeof buf - 1;
                memcpy(buf, s + ns, len);
                buf[len] = 0;
                double d = strtod(buf, NULL);
                int f32 = 0;
                if (s[i] == 'f' || s[i] == 'F') { f32 = 1; i++; }
                else if (s[i] == 'l' || s[i] == 'L') i++;
                SpValue tk = new_tok(vm, "flt", v_float(d), line, bol, sp, 1);
                setk(vm, AS_TABLE(tk), "f", v_bool(f32));
                array_push(vm, out, tk);
            }
            if (!isfloat) {
                int un = 0, lg = 0;
                while (s[i] == 'u' || s[i] == 'U' || s[i] == 'l' || s[i] == 'L') { if (s[i] == 'u' || s[i] == 'U') un = 1; else lg = 1; i++; }
                SpValue tk = new_tok(vm, "num", v_int((int64_t)v), line, bol, sp, 1);
                setk(vm, AS_TABLE(tk), "un", v_bool(un));
                setk(vm, AS_TABLE(tk), "lg", v_bool(lg || v > 2147483647u));
                array_push(vm, out, tk);
            }
        } else if (c == '\\' && s[i + 1] == '\n') {
            line++;
            i += 2;
            continue;
        } else if (c == '/' && s[i + 1] == '*') {
            i += 2;
            while (i < n && !(s[i] == '*' && s[i + 1] == '/')) { if (s[i] == '\n') line++; i++; }
            i += 2;
            sp = 1;
            continue;
        } else if (c == '/' && s[i + 1] == '/') {
            while (i < n && s[i] != '\n') i++;
            continue;
        } else if (c == '"') {
            SArray *bytes = vm_new_array(vm, 16);
            i++;
            while (i < n && s[i] != '"') {
                if (s[i] == '\\') { size_t j = i + 1; int64_t e = esc(s, n, &j); array_push(vm, bytes, v_int(e)); i = j; }
                else array_push(vm, bytes, v_int(s[i++]));
            }
            i++;
            array_push(vm, out, new_tok(vm, "str", v_obj(T_ARRAY, bytes), line, bol, sp, 0));
        } else if (c == '\'') {
            i++;
            int64_t v;
            if (s[i] == '\\') { size_t j = i + 1; v = esc(s, n, &j); i = j; }
            else v = s[i++];
            if (i >= n || s[i] != '\'') {
                free(s); free(tab.s);
                return vm_set_error(vm, E_VALUE, "line %lld: unterminated character constant", (long long)line);
            }
            i++;
            SpValue tk = new_tok(vm, "num", v_int(v), line, bol, sp, 1);
            setk(vm, AS_TABLE(tk), "un", v_bool(0));
            setk(vm, AS_TABLE(tk), "lg", v_bool(0));
            array_push(vm, out, tk);
        } else {
            size_t plen = 1;
            unsigned char c1 = s[i + 1], c2 = s[i + 2];
            if ((c == '<' && c1 == '<' && c2 == '=') || (c == '>' && c1 == '>' && c2 == '=') || (c == '.' && c1 == '.' && c2 == '.')) plen = 3;
            else if (c1) {
                for (int k = 0; P2[k]; k++)
                    if ((unsigned char)P2[k][0] == c && (unsigned char)P2[k][1] == c1) { plen = 2; break; }
            }
            SpValue tk;
            if (bol) {
                tk = new_tok(vm, "p", vstr(vm, (const char *)s + i, plen), line, 1, sp, 0);
            } else {
                uint32_t h = hash_bytes((const char *)s + i, plen, 1, (unsigned)sp);
                Slot *e = intern_find(&tab, (const char *)s + i, plen, 1, (unsigned)sp, h);
                if (e->used) tk = e->tok;
                else {
                    tk = new_tok(vm, "p", vstr(vm, (const char *)s + i, plen), 0, 0, sp, 0);
                    e->used = 1; e->p = (const char *)s + i; e->n = (uint32_t)plen; e->h = h; e->kind = 1; e->sp = (unsigned char)sp; e->tok = tk;
                    if (++tab.cnt * 2 > tab.cap && intern_grow(&tab)) { free(s); free(tab.s); return vm_set_error(vm, E_MEMORY, "out of memory"); }
                }
            }
            array_push(vm, out, tk);
            i += plen;
        }
        bol = 0;
        sp = 0;
    }
    array_push(vm, out, new_tok(vm, "eof", S(vm, ""), line, 1, 0, 0));
    free(s);
    free(tab.s);
    *ret = v_obj(T_ARRAY, out);
    return 0;
}

const NativeDesc lib_lpcclex_fns[] = {{"lex", 1, 1, lx_lex}, {NULL, 0, 0, NULL}};
