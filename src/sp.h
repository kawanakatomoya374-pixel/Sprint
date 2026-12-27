/* Sprint 2.0 reference implementation - internal header (milestone 1) */
#ifndef SP_H
#define SP_H

#define SPRINT_VERSION "2.73.0 Alpha"   /* `sprint version` and sys.version */
#include <limits.h>
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
/* wall clock as a struct timespec: C11 timespec_get everywhere except bionic, which declares it only from API level 29 */
#if defined(__ANDROID__)
#define SP_WALLCLOCK(ts) clock_gettime(CLOCK_REALTIME, &(ts))
#else
#define SP_WALLCLOCK(ts) timespec_get(&(ts), TIME_UTC)
#endif

#if defined(__GNUC__)
#define SP_NORETURN __attribute__((noreturn))
#define SP_PRINTF(a, b) __attribute__((format(printf, a, b)))
#else
#define SP_NORETURN
#define SP_PRINTF(a, b)
#endif


/* The language requires exact IEEE-754 comparison (SPEC 7.5, 7.6). This is the
 * single place where -Wfloat-equal is silenced; every other site must use it. */
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wfloat-equal"
#endif
static inline int sp_feq(double a, double b) { return a == b; }
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/* ------------------------------------------------------------------ */
/* error codes (SPEC 12.2)                                             */
/* ------------------------------------------------------------------ */
enum {
    E_TYPE = 1, E_NAME = 2, E_INDEX = 3, E_KEY = 4, E_MATCH = 5, E_ARITH = 6,
    E_IMPORT = 7, E_IO = 8, E_CONST = 9, E_ASSERT = 10, E_RUNTIME = 11,
    E_PARSE = 12, E_PERM = 14, E_LEX = 15, E_VALUE = 16, E_OVERRIDE = 17,
    E_LOAD = 18, E_MEMORY = 19, E_TIMEOUT = 20, E_PANIC = 21, E_CLOSE = 22, E_USER = 100
};
const char *err_kind_name(int code);
int err_kind_code(const char *name, size_t len); /* 0 if not a runtime kind */

/* ------------------------------------------------------------------ */
/* diagnostics / front-end context                                     */
/* ------------------------------------------------------------------ */
typedef struct Diag {
    const char *kind;
    int code;
    char msg[256];
    char file[256];
    int line, col;
    size_t offset;
} Diag;

/* Cleanup stack: resources registered here are released if a front-end
 * error unwinds (longjmp) past their owner, so a failed compile leaks nothing. */
typedef struct FrontCl {
    void (*fn)(void *);
    void *p;
} FrontCl;

typedef struct Front {
    Diag diag;
    int has_diag;
    jmp_buf jb;
    const char *file;
    FrontCl *cl;
    int ncl, capcl;
} Front;

void front_push(Front *F, void (*fn)(void *), void *p);
void front_pop(Front *F);
void front_done(Front *F); /* release the cleanup stack itself */
void front_free_ptr(void *p);

SP_NORETURN void front_error(Front *F, const char *kind, int code, int line, int col,
                             size_t off, const char *fmt, ...) SP_PRINTF(7, 8);

/* ------------------------------------------------------------------ */
/* tokens                                                              */
/* ------------------------------------------------------------------ */
#define KEYWORD_LIST(X)                                                              \
    X(AND, "and") X(AS, "as") X(ASSERT, "assert") X(BREAK, "break") X(CASE, "case")  \
    X(CATCH, "catch") X(CLASS, "class") X(CONST, "const") X(CONTINUE, "continue")    \
    X(DEFER, "defer") X(ELIF, "elif") X(ELSE, "else") X(EXPORT, "export")            \
    X(EXTENDS, "extends") X(FALSE, "false") X(FOR, "for") X(FROM, "from")            \
    X(FUNC, "func") X(IF, "if") X(IMPORT, "import") X(IN, "in") X(LET, "let")        \
    X(MATCH, "match") X(NIL, "nil") X(NOT, "not") X(OR, "or")                        \
    X(OVERRIDE, "override") X(PASS, "pass") X(PANIC, "panic") X(RETURN, "return")    \
    X(SUPER, "super") X(THROW, "throw") X(TRUE, "true") X(TRY, "try")                \
    X(WHILE, "while") X(YIELD, "yield")

typedef enum TokKind {
    TK_EOF, TK_NEWLINE, TK_INDENT, TK_DEDENT, TK_IDENT, TK_INT, TK_FLOAT, TK_STRING,
#define X(n, s) TK_KW_##n,
    KEYWORD_LIST(X)
#undef X
    TK_KW_END_,
    TK_PLUS, TK_MINUS, TK_STAR, TK_SLASH, TK_SLASHSLASH, TK_PERCENT, TK_STARSTAR,
    TK_DOTDOT, TK_AMP, TK_PIPE, TK_CARET, TK_TILDE, TK_SHL, TK_SHR,
    TK_EQEQ, TK_NE, TK_LT, TK_LE, TK_GT, TK_GE,
    TK_ASSIGN, TK_PLUSEQ, TK_MINUSEQ, TK_STAREQ, TK_SLASHEQ, TK_SLASHSLASHEQ,
    TK_PERCENTEQ, TK_DOTDOTEQ,
    TK_LPAREN, TK_RPAREN, TK_LBRACK, TK_RBRACK, TK_LBRACE, TK_RBRACE,
    TK_COLON, TK_COMMA, TK_DOT, TK_ELLIPSIS,
    TK_QQ, TK_STARSTAREQ, TK_AMPEQ, TK_PIPEEQ, TK_CARETEQ, TK_SHLEQ, TK_SHREQ, TK_FSTRING, TK_FATARROW, TK_PIPEGT,
    TK_QDOT, TK_QBRACK, TK_QQASSIGN, TK_WALRUS
} TokKind;

typedef struct Token {
    int kind;
    int line, col;
    size_t offset;
    const char *s; /* lexeme start (points into source) */
    size_t len;
    int64_t ival;
    int big; /* INT literal equal to 2^63 (only valid under unary minus) */
    double fval;
    char *sval; /* decoded string value (TK_STRING), NUL-terminated */
    size_t slen;
} Token;

typedef struct TokenList {
    Token *v;
    int n, cap;
} TokenList;

int keyword_kind(const char *s, size_t len); /* TK_KW_* or -1 */
const char *tok_name(int kind);
int utf8_validate(const char *s, size_t n, size_t *bad);
/* Lex a whole (LF-normalized) source buffer. Longjmps through F on error. */
void lex_source(Front *F, const char *src, size_t len, TokenList *out);
void lex_source_at(Front *F, const char *src, size_t len, TokenList *out, int line, int col);
void toklist_free(TokenList *t);

/* ------------------------------------------------------------------ */
/* AST                                                                 */
/* ------------------------------------------------------------------ */
typedef struct Arena Arena;
Arena *arena_new(void);
void *arena_alloc(Arena *a, size_t n);
char *arena_strndup(Arena *a, const char *s, size_t n);
void arena_free(Arena *a);

typedef enum NodeKind {
    N_NIL, N_TRUE, N_FALSE, N_INT, N_FLOAT, N_STRING, N_NAME, N_ARRAY, N_TABLE,
    N_FUNC, N_UNARY, N_BINARY, N_AND, N_OR, N_COND, N_CALL, N_INDEX, N_MEMBER,
    N_SPREAD,
    S_EXPR, S_LET, S_CONST, S_ASSIGN, S_IF, S_WHILE, S_FOR, S_RETURN, S_BREAK,
    S_CONTINUE, S_PASS, S_BLOCK, S_FUNC, S_THROW, S_TRY, S_IMPORT, S_FROM,
    S_ASSERT, S_PANIC, S_MATCH, N_CASE, P_LIT, P_RANGE, P_OR, P_WILD, P_BIND, P_ARRAY, P_TABLE, P_ENTRY, S_DEFER, S_CLASS, N_SUPER_CALL, N_SUPER_METHOD, S_YIELD,
    N_COALESCE, S_MULTI, N_SEQ, N_WALRUS
} NodeKind;

typedef struct Decl {
    const char *name;
    size_t len;
    int captured;
    int is_const;
    struct Node *lit; /* a constant whose uses the compiler may replace: the literal, or the {Member: int} table of an enum that is only read as Name.Member */
} Decl;

typedef struct Node Node;
struct Node {
    int kind, line, col;
    size_t offset;
    int op;
    Node *a, *b, *c;
    Node **list;
    int n;
    char *str;
    size_t slen;
    char *str2; /* alias / secondary name */
    int64_t ival;
    double fval;
    Decl *decl, *decl2;
    int flag; /* N_FUNC: 1 = expression body (lambda); N_CALL: 1 = trailing spread */
    int exported; /* S_LET/S_CONST/S_FUNC/S_CLASS preceded by `export` */
};

Node *parse_program(Front *F, Arena *A, const TokenList *toks);

/* ------------------------------------------------------------------ */
/* values & objects                                                    */
/* ------------------------------------------------------------------ */
typedef enum SpType {
    T_NIL = 0, T_BOOL = 1, T_INT = 2, T_FLOAT = 3, T_STRING = 4, T_ARRAY = 5,
    T_TABLE = 6, T_FUNCTION = 7, T_CLASS = 8, T_INSTANCE = 9, T_MODULE = 10,
    T_ITERATOR = 11, T_COROUTINE = 12, T_ERROR = 13, T_NATIVE = 14,
    T_CELL = 15,  /* internal */
    T_UNINIT = 16 /* internal: uninitialised module slot */
} SpType;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 12
#define SP_NOINIT __attribute__((uninitialized))
#else
#define SP_NOINIT
#endif
typedef struct Obj Obj;
typedef struct SpValue {
    union {
        uint8_t type;
        uint64_t w; /* type in the low byte, rest zero: lets a value be built with two 8-byte stores */
    };
    union {
        int64_t i;
        double f;
        int b;
        Obj *o;
    } as;
} SpValue;

struct Obj {
    uint8_t type;
    uint8_t marked;
    uint8_t xt;    /* arrays: the one type every element is known to have, 0 when unknown (see array_note_push / array_note_store);
                    * strings: 1 when interned, so two such strings are equal only if they are the same object */
    uint8_t icap;  /* arrays: elements stored inside the object block itself (a small array made with its final size), 0 when none */
    uint32_t id;   /* identity number shown in "<function #N>" and mixed into hashes (wraps after 2^32 objects) */
    Obj *next;
};

/* Strings.  Short and ordinary strings keep their bytes inline (dp == idata).  A long string made by concatenation shares a buffer
 * with the strings it grew from: dp points at the first byte of a hidden owner string (len = capacity, hash = bytes used) and
 * idata is absent, so `s = s .. x` appends in place (see concat_fast).  Always read the bytes through dp; dp[len] is NUL only
 * for inline strings -- use str_cstr() where C needs a terminated string. */
typedef struct SString {
    Obj h;
    uint32_t len;
    uint32_t hash;
    char *dp;
    char idata[];
} SString;

/* Elements are stored boxed (16-byte SpValues) unless the element-type note Obj.xt is T_BOOL, T_INT or T_FLOAT: then every element has that
 * type and only its 8-byte payload is stored ("packed", half the memory). The layout therefore follows xt; it changes only through the
 * functions below (array_push / array_put / array_unpack), never by writing xt directly. cap counts elements of the current layout. */
typedef struct SArray {
    Obj h;
    int64_t len, cap;
    void *data;
} SArray;

typedef struct TEntry {
    SpValue key, val; /* key.type == T_NIL means dead entry */
} TEntry;

typedef struct STable {
    Obj h;
    int64_t count; /* live entries */
    int64_t nent;  /* used entries incl. dead */
    int64_t cap;   /* entries capacity */
    TEntry *ents;
    int32_t *idx;
    uint32_t run;   /* a table without an index, of any size, whose entries hold consecutive integer keys, none dead: the first key + 1 when that is 0 .. 100, SP_RUN_FAR for another first key; else 0 */
    uint32_t idxcap; /* power of two or 0; without an index: the places skipped before ents (table.c t_unslide) */
    uint64_t version;
    struct STable *meta; /* the metatable a Lua program gave it (lib_lua.c), NULL otherwise */
    uint32_t names; /* a bit for every string that was ever a key (table_name_bit): a name whose bit is off is not in the table */
    uint32_t iused; /* places of idx that are not -1: an entry's number, or -2 where one was taken out. The index is made anew before they get too many (table.c) */
    struct STable *list; /* a Lua table that has names as well as a list: the entries with integer keys are in this table of their own, all of them, from then on (table.c
                          * t_split); NULL otherwise. Whoever looks for an integer key asks SP_INTS(t), and finds the entry's number in that table's entries */
} STable;

typedef struct SCell {
    Obj h;
    SpValue v;
} SCell;

typedef struct VM VM;
struct SIterator;
/* Internal iterator class (SPEC 20.6). next() returns 0 = item written to out,
 * 1 = end, 2 = error pending. It never runs Sprint code. */
typedef struct IterClass {
    const char *kind;
    int arity; /* 1 or 2 */
    int (*next)(VM *vm, struct SIterator *it, SpValue out[2]);
} IterClass;
typedef struct SIterator {
    Obj h;
    const IterClass *cls;
    int done;
    SpValue held; /* GC-traced value owned by the iterator (nil if none) */
    int64_t a, b, c;
} SIterator;
struct SNativeObj;
typedef int (*NativeFn)(VM *vm, int argc, SpValue *argv, SpValue *ret);
typedef struct NativeDesc {
    const char *name;
    int min_args, max_args; /* max_args < 0: variadic */
    NativeFn fn;
} NativeDesc;

/* Host-resource objects (SPEC 20.7): opaque data block + method table. */
typedef struct NativeClass {
    const char *name;
    const NativeDesc *methods; /* NULL-terminated; argv[0] is the receiver */
    void (*release)(void *self); /* NULL ok; called once on GC/VM destruction; must not touch the VM */
    void (*trace)(VM *vm, struct SNativeObj *self); /* NULL ok; marks held values via gc_mark */
} NativeClass;
typedef struct SNativeObj {
    Obj h;
    const NativeClass *cls;
    size_t size;
    void *data;
} SNativeObj;
#define AS_NATIVE(v) ((SNativeObj *)(v).as.o)

typedef struct Proto Proto;
typedef struct SFunc {
    Obj h;
    Proto *proto; /* NULL for native */
    const NativeDesc *nat;
    int nup;
    SCell **up;
} SFunc;

typedef struct SModule {
    Obj h;
    SString *name;
    STable *exports;
} SModule;

typedef struct SClass {
    Obj h;
    SString *name;
    struct SClass *parent;
    STable *fields;  /* name -> slot index (int), inherited fields first */
    int nfields;
    STable *methods; /* name -> function, inherited methods included */
    SFunc *ctor;     /* compiler-generated constructor (SPEC 10.3) */
    /* runtime-only construction fast path (derived from ctor's bytecode on first call) */
    int fast;        /* 0 = not analysed, 1 = usable, 2 = not applicable */
    SFunc *init;     /* the init method run by the fast path (NULL = none) */
    SpValue *dflt;   /* initial slot values (constant field initialisers); NULL = all nil */
    uint32_t cid;    /* a number unique to the class in this process (the JIT's method caches index by it) */
} SClass;

typedef struct SInstance {
    Obj h;
    SClass *cls;
    int nslots;
    SpValue slots[];
} SInstance;

typedef struct SError {
    Obj h;
    SString *kind;
    int code;
    SString *message;
    SpValue cause, data, suppressed;
    SString *file;
    int line, col;
    SString *trace;           /* NULL: not written yet (error_trace) */
    struct SArray *frames;    /* what it is written from: function, position in its code (-1: none), ...; nil, n: n frames left out */
} SError;

#define V_NIL ((SpValue){T_NIL, {0}, {0}})
static inline SpValue v_nil(void) { SpValue v; v.w = T_NIL; v.as.i = 0; return v; }
static inline SpValue v_bool(int b) { SpValue v; v.w = T_BOOL; v.as.i = b != 0; return v; }
static inline SpValue v_int(int64_t i) { SpValue v; v.w = T_INT; v.as.i = i; return v; }
static inline SpValue v_float(double f) { SpValue v; v.w = T_FLOAT; v.as.i = 0; v.as.f = f; return v; }
static inline SpValue v_obj(int type, void *o) { SpValue v; v.w = (uint8_t)type; v.as.o = (Obj *)o; return v; }
static inline SpValue v_uninit(void) { SpValue v; v.w = T_UNINIT; v.as.i = 0; return v; }

#define IS_NIL(v) ((v).type == T_NIL)
#define IS_INT(v) ((v).type == T_INT)
#define IS_FLOAT(v) ((v).type == T_FLOAT)
#define IS_NUM(v) ((v).type == T_INT || (v).type == T_FLOAT)
#define IS_STR(v) ((v).type == T_STRING)
#define IS_ARRAY(v) ((v).type == T_ARRAY)
#define IS_TABLE(v) ((v).type == T_TABLE)
#define AS_STR(v) ((SString *)(v).as.o)
#define AS_ARRAY(v) ((SArray *)(v).as.o)
#define AS_TABLE(v) ((STable *)(v).as.o)
#define AS_FUNC(v) ((SFunc *)(v).as.o)
#define AS_MODULE(v) ((SModule *)(v).as.o)
#define AS_CLASS(v) ((SClass *)(v).as.o)
#define AS_CO(v) ((SCoroutine *)(v).as.o)
#define AS_INSTANCE(v) ((SInstance *)(v).as.o)
#define AS_ERROR(v) ((SError *)(v).as.o)
#define AS_ITER(v) ((SIterator *)(v).as.o)
#define AS_CELL(v) ((SCell *)(v).as.o)
static inline int sp_truthy(SpValue v) { return !(v.type == T_NIL || (v.type == T_BOOL && !v.as.b)); }
#define TRUTHY(v) sp_truthy(v)

/* ------------------------------------------------------------------ */
/* program / bytecode                                                  */
/* ------------------------------------------------------------------ */
typedef struct LineEnt {
    uint32_t pc;
    int line, col;
} LineEnt;

typedef struct UpDesc {
    uint8_t from_local;
    uint16_t index;
} UpDesc;

struct Proto {
    char *name;
    int nparams, nrequired, has_rest;
    int nlocals, max_stack;
    int nupvals;
    UpDesc *upvals;
    SpValue *consts;
    int nconsts, capconsts;
    int ndefaults;
    /* OP_CALL's fast-path test in one value, kept next to nparams so a call touches one cache line (they fill the padding after ndefaults, so no offset moves):
     * cfast: 0 = not computed yet, 1 = the interpreter's plain call does not apply, 2 + n = exactly n arguments and nothing else (no defaults, no rest);
     * cneed: operand-stack slots a call needs above its first local: nlocals + max_stack + 8 */
    uint16_t cfast, cneed;
    uint32_t *default_pcs; /* ndefaults + 1 entries */
    uint8_t *code;
    uint32_t code_len, code_cap;
    LineEnt *lines;
    int nlines, caplines;
    int is_module;
    int mod; /* index into Program.mods (selects the file name for traces) */
    uint8_t *ocode;        /* pristine copy of code from before quickening (the JIT compiles from it); NULL = code is pristine */
    struct JitProto *jit;  /* compiled loop regions (JIT) */
    int jhot;              /* back-edge countdown until the JIT is consulted (0 = not initialised) */
    struct JitUnit *junit; /* native entry of the whole function (JIT), NULL = not compiled */
    struct JitLeaf *leaf;  /* a non-recursive integer predicate compiled to a leaf function (jit_pure.c), or NULL; leaf_tried: attempted */
    uint8_t leaf_tried;
    struct JitPure *pure;  /* a pure self-recursive integer function compiled to a native function (jit_pure.c), or NULL */
    int jcall;             /* call countdown until the JIT is asked to compile the function (0 = not initialised) */
    int compile_index;     /* stable index in Program.protos while compiling */
    /* TraceJIT: bit set of loop headers (by code offset) that are settled: their root recording was rejected or already
     * produced a trace, so the loop is never recorded again (see proto_trace_blocked). NULL until the first loop settles. */
    uint8_t *trace_settled;
    uint32_t trace_settled_bytes;
    uint8_t *jit_off;      /* bit set of loop headers neither JIT can take (trace rejected, region failed): the back edge skips the JIT hook */
    uint32_t jit_off_bytes;
    uint8_t trace_any;     /* at least one TraceJIT trace was compiled for this function */
    uint8_t defk_state;    /* 0 = not analysed, 1 = every default argument is a literal (defk holds them), 2 = not */
    SpValue *defk;         /* the literal defaults, one per optional parameter (see proto_const_defaults) */
    uint8_t lua;           /* translated from Lua, where an integer and a float of the same value are the same number */
    uint32_t trace_again;  /* 1 + the header of a settled loop that may be recorded once more (see jit.c left_often) */
    uint8_t own;           /* the Lua front end of the image in the executable: most programs run it for a moment only, so it gets hot later */
};

/* fills Proto.cfast / cneed on a function's first call from the interpreter (the fields are derived from nparams, nrequired, has_rest, ndefaults, nlocals and
 * max_stack, which are final by then); returns cfast */
int proto_cfast_init(struct Proto *p);
/* 1 when every default of a function (no rest parameter) is a literal (a small int, a constant, nil, true, false): a call with fewer arguments can then store
 * the literals itself and enter at the end of the default prologue (default_pcs[ndefaults]), so the function runs as if called with all arguments */
int proto_const_defaults(struct Proto *p);
/* INVOKE_NAMED name argc spec: the arguments are already in parameter order, for the parameter list described by the string `spec`:
 *     one character per argument ('p' positional, 'n' named, 'd' a skipped parameter's literal default), the parameter names as
 *     functions keep them ("\x01" name "\x02" ...), and for each 'd' the default (a tag byte 0x10..0x15 and its value).
 * named_match: does the method p (called with the receiver and argc arguments) have exactly these parameters and defaults? */
int named_match(struct Proto *p, const SString *spec, int argc);
void named_hex(char out[16], uint64_t v);
enum { ND_NIL = 0x10, ND_TRUE, ND_FALSE, ND_INT, ND_FLOAT, ND_STR };   /* the tags; INT / FLOAT: the 64 bits in hex, STR: the length in hex and the text (constants must be UTF-8) */

enum { LINK_PRELUDE = 0, LINK_MOD_EXPORT = 1, LINK_MOD_VALUE = 2 };
typedef struct Link {
    int kind;
    char *module;
    char *member;
} Link;

typedef struct ClassInfo {
    char *name;
    int nmethods;
    char **method_names;
    int nfields; /* own fields */
    char **field_names;
    int ctor_proto;
} ClassInfo;

typedef struct ExportEnt {
    char *name;
    int slot; /* global module-variable slot */
} ExportEnt;

typedef struct ModInfo {
    char *name;
    char file[256]; /* path used in traces */
    char rel[256];  /* search-root-relative path stored in images */
    uint8_t sha[32]; /* SHA-256 of the normalised source (computed on demand when lazy_src is set) */
    const struct BundledMod *lazy_bm; /* bundled module: its source is static, so hashing is deferred to image writing (it is unpacked then) */
    int entry_proto;
    ExportEnt *exports;
    int nexports;
} ModInfo;

typedef struct Program {
    ModInfo *mods;
    int nmods, capmods;
    ClassInfo *classes;
    int nclasses, capclasses;
    Proto **protos;
    int nprotos, capprotos;
    Link *links;
    int nlinks, caplinks;
    int nslots;
    char **slot_names;
    void **fcls; /* compiler: exported classes other modules may extend */
    int nfcls, capfcls;
    char file[256];
    const VM *hostvm; /* embedding: source of registered host modules (may be NULL) */
} Program;

/* a prototype's max_stack is its operand depth plus this headroom (the trace JIT spills into it) */
#define SP_STACK_HEADROOM 40

enum Op {
    OP_NOP = 0x00, OP_CONST = 0x01, OP_NIL = 0x02, OP_TRUE = 0x03, OP_FALSE = 0x04,
    OP_SMALLINT = 0x05, OP_POP = 0x06, OP_DUP = 0x07, OP_DUP2 = 0x08,
    OP_LOAD_LOCAL = 0x10, OP_STORE_LOCAL = 0x11, OP_MAKE_CELL = 0x12,
    OP_LOAD_CELL = 0x13, OP_STORE_CELL = 0x14, OP_LOAD_UPVAL = 0x15,
    OP_STORE_UPVAL = 0x16, OP_LOAD_MODULE = 0x17, OP_STORE_MODULE = 0x18,
    OP_LOAD_LINK = 0x19,
    OP_ADD = 0x20, OP_SUB = 0x21, OP_MUL = 0x22, OP_DIV = 0x23, OP_FLOOR_DIV = 0x24,
    OP_MOD = 0x25, OP_POW = 0x26, OP_NEG = 0x27, OP_BAND = 0x28, OP_BOR = 0x29,
    OP_BXOR = 0x2A, OP_BNOT = 0x2B, OP_SHL = 0x2C, OP_SHR = 0x2D, OP_NOT = 0x2E,
    OP_CONCAT = 0x2F,
    OP_EQ = 0x30, OP_NE = 0x31, OP_LT = 0x32, OP_LE = 0x33, OP_GT = 0x34, OP_GE = 0x35,
    OP_JUMP = 0x38, OP_JUMP_IF_FALSE = 0x39, OP_JUMP_IF_TRUE = 0x3A,
    OP_JUMP_IF_FALSE_OR_POP = 0x3B, OP_JUMP_IF_TRUE_OR_POP = 0x3C,
    OP_GET_INDEX = 0x40, OP_SET_INDEX = 0x41, OP_GET_MEMBER = 0x42,
    OP_SET_MEMBER = 0x43, OP_NEW_ARRAY = 0x44, OP_NEW_TABLE = 0x45,
    OP_CLOSURE = 0x46, OP_TEST_ARRAY = 0x48, OP_TEST_HAS = 0x49,
    OP_NEW_INSTANCE = 0x4A, OP_CLASS = 0x4B, OP_SET_SLOT = 0x4C, OP_CTOR_CHECK = 0x4D,
    OP_CALL = 0x50, OP_CALL_SPREAD = 0x51, OP_INVOKE = 0x52, OP_INVOKE_SPREAD = 0x53,
    OP_INVOKE_NAMED = 0x54,    /* INVOKE of o.m(a, k = v) laid out for the parameters a class of the module declares (see named_match) */
    OP_RETURN = 0x56,
    OP_RETURN_NIL = 0x57,
    OP_FOR_PREP = 0x60, OP_FOR_NEXT = 0x61, OP_RANGE_PREP = 0x62, OP_RANGE_NEXT = 0x63,
    OP_THROW = 0x68, OP_TRY_BEGIN = 0x69, OP_TRY_END = 0x6A,
    OP_FINALLY_BEGIN = 0x6B,   /* TRY_BEGIN whose handler also takes a panic or a coroutine close (it rethrows) */
    OP_RETHROW_WITH = 0x6C,    /* the finally block of the error in local n failed: pop that error, note it as suppressed, throw */
    OP_PANIC = 0x70, OP_ASSERT_FAIL = 0x71, OP_MATCH_FAIL = 0x72,
    OP_DEFER_SCOPE = 0x74, OP_RUN_DEFERS = 0x75, OP_DEFER = 0x76, OP_DEFER_INVOKE = 0x77,
    OP_RAISE_ERR = 0x78, OP_YIELD = 0x79,
    /* a `defer f(args)` / `defer o.m(args)` whose call is compiled in place at every way out of the block: what registering it checks. The
     * operands stay; DEFER_MEMBER pushes the function to call, or nil when o.m(args) on the way out calls the same one */
    OP_DEFER_CHECK = 0x7A, OP_DEFER_MEMBER = 0x7B,
    /* Run-time-only fused opcodes (0x80..0xA0). Never present in sources or
     * images; prog_quicken() overwrites only the FIRST byte of a sequence, so
     * lengths, offsets, line tables and the following original instructions
     * stay intact (a jump into the middle of a sequence still works). */
    OP_Q_FIRST = 0x80,
    OP_Q_LLI_ADD = 0x80, OP_Q_LLI_SUB, OP_Q_LLI_MOD, OP_Q_LLI_LT, OP_Q_LLI_LE, OP_Q_LLI_GT,
    OP_Q_LLI_GE, OP_Q_LLI_EQ, OP_Q_LLI_NE,
    OP_Q_LLI_LT_JF, OP_Q_LLI_LE_JF, OP_Q_LLI_GT_JF, OP_Q_LLI_GE_JF, OP_Q_LLI_EQ_JF, OP_Q_LLI_NE_JF,
    OP_Q_LLL_ADD = 0x90, OP_Q_LLL_SUB, OP_Q_LLL_MUL, OP_Q_LLL_LT, OP_Q_LLL_LE, OP_Q_LLL_GT,
    OP_Q_LLL_GE, OP_Q_LLL_EQ, OP_Q_LLL_NE,
    OP_Q_LLL_LT_JF, OP_Q_LLL_LE_JF, OP_Q_LLL_GT_JF, OP_Q_LLL_GE_JF, OP_Q_LLL_EQ_JF, OP_Q_LLL_NE_JF,
    OP_Q_LLI_MUL = 0x8F,
    OP_Q_RANGE_NEXT_ST = 0xA0,
    OP_Q_SI_ADD = 0xA1, OP_Q_SI_SUB, OP_Q_SI_MUL,
    OP_Q_LLI_ADD_ST = 0xA4, OP_Q_LLI_SUB_ST,
    OP_Q_ADD_ST = 0xA6, OP_Q_SUB_ST,
    OP_Q_ADD_STM = 0xA8, OP_Q_SUB_STM,
    OP_Q_JUMP_RN = 0xAA, OP_Q_JUMP_LLL_LT, OP_Q_JUMP_LLI_LT,
    OP_Q_RET_LOCAL = 0xAD, OP_Q_LOCAL_GETM, OP_Q_LL_IDX,
    OP_Q_ACC_I = 0xB0, OP_Q_ACC_L, OP_Q_ACC_IM, OP_Q_ACC_LM, OP_Q_LLL_DIV, OP_Q_SETIDX_LLL, OP_Q_SETIDX_LLB, OP_Q_MUL_ST,
    OP_Q_SI_LT_JF, OP_Q_SI_LE_JF, OP_Q_SI_GT_JF, OP_Q_SI_GE_JF, OP_Q_SI_EQ_JF, OP_Q_SI_NE_JF,
    OP_Q_LLI_FDIV, OP_Q_IL_ADD, OP_Q_IL_MUL, OP_Q_IDX_L, OP_Q_UP_INC, OP_Q_RET_UP,
    OP_Q_ADD_L, OP_Q_SUB_L, OP_Q_MUL_L, OP_Q_DIV_L, OP_Q_MODEQ_JF, OP_Q_MODNE_JF, OP_Q_JUMP_JF,
    /* Quickened built-in string method calls; operands retain (const index, argc). */
    OP_Q_INVOKE_STR_SLICE = 0xCB, OP_Q_INVOKE_STR_FIND, OP_Q_INVOKE_STR_CONTAINS,
    OP_Q_INVOKE_STR_STARTS_WITH, OP_Q_INVOKE_STR_ENDS_WITH, OP_Q_INVOKE_STR_COUNT,
    OP_Q_INVOKE_STR_SPLIT, OP_Q_INVOKE_STR_SPLIT_LINES, OP_Q_INVOKE_STR_TRIM,
    OP_Q_INVOKE_STR_TRIM_START, OP_Q_INVOKE_STR_TRIM_END, OP_Q_INVOKE_STR_UPPER,
    OP_Q_INVOKE_STR_LOWER, OP_Q_INVOKE_STR_REPLACE, OP_Q_INVOKE_STR_REPEAT,
    OP_Q_INVOKE_STR_CHAR_COUNT, OP_Q_INVOKE_STR_CHAR_AT, OP_Q_INVOKE_STR_IS_BOUNDARY,
    OP_Q_INVOKE_STR_CODEPOINTS,
    /* coroutine.resume(co) / coroutine.status(co) written as INVOKE: run without the native-call path once the receiver is known to be the coroutine module */
    OP_Q_INVOKE_CO_RESUME = 0xDE, OP_Q_INVOKE_CO_STATUS,
    /* Operation-specialized accumulator opcodes. The original 14-byte
     * instruction layout is retained; the operation is encoded in the opcode. */
    OP_Q_ACC_I_MOD = 0xE0, OP_Q_ACC_I_MUL, OP_Q_ACC_I_SUB,
    OP_Q_ACC_IM_MOD, OP_Q_ACC_IM_MUL, OP_Q_ACC_IM_SUB,
    OP_Q_LOAD2,  /* LOAD_LOCAL a; LOAD_LOCAL b: pushes both (the second instruction stays in place for jumps into it) */
    /* Several results without a list (Lua): `return [a, b]` looks at what the caller does next. When that is one of MV1 .. MV4 (the call's value goes to a
     * temporary whose first 1 .. 4 elements are taken by L.nth), ONE (L.one) or POP, the values go to VM.mv and a T_UNINIT with their number is returned. */
    OP_Q_RET_MV, OP_Q_ONE, OP_Q_MV1, OP_Q_MV2, OP_Q_MV3, OP_Q_MV4
};
#define OP_Q_INVOKE_STR_FIRST OP_Q_INVOKE_STR_SLICE
#define OP_Q_INVOKE_STR_LAST OP_Q_INVOKE_STR_CODEPOINTS

/* ------------------------------------------------------------------ */
/* VM                                                                  */
/* ------------------------------------------------------------------ */
typedef struct Limits {
    uint64_t max_heap_bytes;
    uint32_t max_call_depth;
    uint32_t max_operand_stack;
    uint32_t max_handlers;
    uint32_t max_trace_frames;
    uint32_t stdout_buffer_bytes;
    uint64_t max_string_bytes;
    uint64_t max_array_length;
    uint64_t max_table_entries;
    uint64_t max_instructions;
    uint32_t max_defer_records;
    uint32_t max_defer_values;
} Limits;

enum { CAP_STDIO_READ = 1, CAP_STDIO_WRITE = 2, CAP_FS_READ = 4, CAP_FS_WRITE = 8,
       CAP_CLOCK = 16, CAP_RANDOM = 32, CAP_FFI = 64, CAP_ASM = 128, CAP_WINDOW = 256 };

enum { FK_NORMAL = 0, FK_DEFER_RUN = 1, FK_DEFER_UNWIND = 2, FK_BOUNDARY = 3, FK_CTOR = 4 /* init run by the construction fast path; uev holds the new instance */,
       FK_DROP = 5 /* __setindex called by `o[k] = v`: the result is dropped */ };

typedef struct Frame {
    SFunc *fn;
    const uint8_t *pc;
    SpValue *base;
    int kind;     /* FK_* */
    int dbase;    /* defer record depth at entry */
    SpValue uev;  /* FK_DEFER_UNWIND: the error being propagated */
} Frame;

typedef struct Handler {
    int frame;
    const uint8_t *pc;
    SpValue *sp;
    int ddepth;   /* defer record depth at TRY_BEGIN */
    int fin;      /* FINALLY_BEGIN: catches the uncatchable errors too */
} Handler;

typedef struct DeferRec {
    int nvals;            /* callee/receiver + arguments in dvals */
    SString *method;      /* non-NULL: builtin method call on dvals[0] */
} DeferRec;

/* One execution context: the main program or a coroutine (SPEC 13.3). */
typedef struct ExecState {
    SpValue *stack, *stack_end, *sp;
    Frame *frames;
    int nframes, max_frames;
    Handler *handlers;
    int nh, hcap;
    DeferRec *drecs;
    int ndr, drcap;
    SpValue *dvals;
    int ndv, dvcap;
} ExecState;

enum { CO_SUSPENDED = 0, CO_RUNNING = 1, CO_NORMAL = 2, CO_DEAD = 3 };

typedef struct SCoroutine {
    Obj h;
    SFunc *fn;
    int status;
    int started;
    int closing;     /* resumed only to unwind its frames (coroutine.close) */
    int resume_for;  /* resumed by a `for` loop: finishing jumps to for_exit */
    uint8_t lua_mode;   /* how a Lua program resumed it: 1 coroutine.resume (the values follow a true, an error becomes false and its value), 2 coroutine.wrap */
    uint8_t ask;        /* its resumer takes the values from VM.mv */
    uint8_t wants;      /* stopped in Lua's coroutine.yield, which gives the values the next resume passes */
    struct SCoroutine *waiting;   /* suspended because this one, which it resumed, handed on vm->lua_pass */
    const uint8_t *for_exit;
    ExecState st;      /* saved while suspended */
    ExecState caller;  /* the resumer's state while this coroutine runs */
    struct SCoroutine *resumer;
    void *block;
    size_t block_size;
    int depth;         /* vm->native_depth when it was resumed */
    int nested;        /* compiled code resumed it: it runs in an interpreter loop of its own, which ends when it stops (vm_co_run) */
    SpValue err;       /* the error it ended with, for its resumer to raise */
    struct JRegion *jr;   /* stopped inside compiled code: the region the interpreter had entered (its code stays while this is set), NULL otherwise */
    SpValue *jdst, *jbase;   /* where the values of the next resume go; the base of the frame the region was entered with */
    int jframe;        /* that frame */
    uint64_t jy[7], jstk[32];   /* rbp, address, r12, r13, r15, unused, length of the native stack between the entry and the call; the stack */
} SCoroutine;

enum { SW_NONE = 0, SW_RESUME = 1, SW_CLOSE = 2, SW_YIELD = 3 };

typedef int RunStatusInt;
typedef enum RunStatus {
    RS_OK = 0, RS_ERROR = 1, RS_PERM = 3, RS_MEMORY = 14, RS_PANIC = 101,
    RS_TIMEOUT = 124, RS_INTERRUPT = 130, RS_EXIT = 256,
    RS_SW_RECORD = 1000, RS_SW_NORMAL = 1001 /* internal to vm.c: continue the frame in the other interpreter variant */
} RunStatus;

/* Direct-mapped (class, member name) -> field slot / method cache. Classes are
 * immutable after creation; the cache is cleared at every GC so a recycled
 * address can never produce a stale hit. */
typedef struct ICEnt {
    const SClass *cls;
    const SString *name;
    int kind; /* 0 empty, 1 field, 2 method */
    int64_t slot;
    SpValue fn;
} ICEnt;
enum { IC_SIZE = 256 };

/* Per-site member cache: keyed by the address of the GET_MEMBER / SET_MEMBER instruction, so a hit needs neither the member name nor its hash.
 * It holds a copy of the global entry's answer for one class; cleared at every GC like the global cache. */
typedef struct SICEnt {
    const uint8_t *site;
    const SClass *cls;
    int64_t kind;   /* 1 field, 2 method */
    int64_t slot;
    SpValue fn;
} SICEnt;
enum { SIC_SIZE = 128 };

/* Direct-mapped (table or module exports, member name) -> entry index cache; cleared at every GC. A hit also
 * needs the entry's key to still be the very string object it was found under, so rebuilds and deletions miss. */
typedef struct MCEnt {
    const STable *t;
    const SString *name;
    const SString *ks;
    int64_t idx;
} MCEnt;
enum { MC_SIZE = 256 };

/* objects up to this many bytes come from the per-VM size-class pools (value.c, gc.c) */
/* Largest object served from the per-VM size-class pools. 0 turns the pools off, so that every object is a malloc block and
 * AddressSanitizer sees use-after-free and overflow of VM objects (make test-san-nopool). */
#ifndef SP_POOL_MAX
#define SP_POOL_MAX 256
#endif
#define SP_POOL_BIG (SP_POOL_MAX != 0 ? 640 : 0)   /* ... and somewhat bigger ones (tables of up to 16 entries, short texts) have classes of their own */
/* Lua's math.random: the generator of LuaJIT (the same seed gives the same numbers). The numbers are made ahead into a ring, so that all a
 * trace has to undo when it leaves an iteration is the position. */
typedef struct LuaRng { uint64_t u[4]; int64_t pos, made; double ring[256];
    int love;               /* the generator of love.math (xorshift64*): u[0] is its state, at[] the states before each 64 numbers of the ring */
    uint64_t at[4];
} LuaRng;
struct VM {
    ICEnt ic[IC_SIZE];
    int hook_rc;                  /* result of the last __get/__set attribute hook */
    int no_quicken; /* --no-quicken: run the plain bytecode (differential testing) */
    int jit_on, jit_thresh, jit_dbg; /* copy-and-patch JIT (src/runtime/jit.c): enabled, hot threshold, trace to stderr */
    int gc_stress;                   /* developer knob (SPRINT_GC_STRESS=1): collect as often as possible */
    void *jit_cur;                   /* JIT: region whose exit stub ran last */
    void *jit_rsp;                   /* JIT: native stack pointer to unwind to when compiled code exits */
    int jit_fmax;                    /* JIT: frame count compiled code must not call deeper than */
    Frame *jit_flim;                 /* JIT: &frames[jit_fmax - 1]: a call from the frame at or above it is refused (NULL: every call) */
    void *(*jit_new)(VM *, SClass *); /* JIT: allocates an instance (may collect garbage) */
    Obj *objs;
    void *pool_free[17]; /* size-class free lists for small objects (16-byte classes) */
    char *pool_cur, *pool_end;
    void **pool_chunks;
    int npool_chunks, cappool_chunks;
    size_t bytes, gc_next;
    uint32_t next_id;
    int gc_runs;
    Limits lim;
    int caps;
    int deterministic;
    char **allow_read, **allow_write; /* canonical permitted directories (fs) */
    int n_allow_read, n_allow_write;

    SpValue *stack, *stack_end, *sp;
    Frame *frames;
    int nframes, max_frames;
    Handler *handlers;
    int nh;
    DeferRec *drecs;
    int ndr;
    SpValue *dvals;
    int ndv;
    int hcap, drcap, dvcap; /* capacities of the current execution context */
    SCoroutine *cur_co;     /* NULL while the main program runs */
    ExecState main_exec;    /* the main program's context (fixed arrays) */
    int native_depth;       /* nested run_loop calls made by natives (sp_call) */
    SpValue bret;           /* result of a returning boundary frame */
    int sw_kind;            /* pending context switch requested by a native */
    SCoroutine *sw_co;

    Program *prog;
    SpValue *slots;
    SpValue *links;
    int slots_have, links_have, mods_run, protos_quick; /* incremental (REPL) execution progress */

    /* direct-mapped cache of builtin method lookups, keyed by (method-name constant, receiver kind) */
    uint32_t h_pop;    /* hash of "pop" (inline fast path for array.pop) */
    uint32_t h_append; /* hash of "append" (inline fast path for array.append) */
    struct MCacheEnt {
        const SString *name;
        const NativeClass *ncls;
        const NativeDesc *d;
        int type;
    } mcache[256];

    /* pending runtime error (set by helpers, materialised at raise) */
    int pend_code;
    char pend_msg[256];
    SpValue pend_obj;
    SpValue uncaught;
    int exit_code;

    char *outbuf;
    size_t outcap, outlen;

    jmp_buf fatal_jb;
#if defined(__aarch64__)
    /* the JIT's structure layout (layout_a64.h) assumes the glibc size of jmp_buf (312 bytes); bionic's is smaller */
    char fatal_jb_pad[sizeof(jmp_buf) < 312 ? 312 - sizeof(jmp_buf) : 0];
#endif
    int fatal_armed;
    int fatal_status;
    RunStatusInt result;
    uint64_t ileft; /* remaining ticks of the current chunk */
    uint64_t trace_hops; /* TraceJIT: deopt-to-variant hops left in the current native run (a loop with no matching path must come back to the host) */
    uint64_t ibank; /* budget not yet handed out (UINT64_MAX = unlimited) */
    char fatal_msg[256];

    SString *type_names[17];
    SString **itab;              /* intern table of short strings (open addressing; NULL = empty, 1 = deleted); weak: the GC drops dead entries */
    size_t icap, icount, itomb;
    uint32_t iq_n, iq_hit, iq_off; /* interning policy: attempts and hits in the current window, and attempts to skip (low hit rate) */
    SString *co_status_names[4]; /* coroutine.status() results, indexed by CO_*: no string is allocated per call */
    SpValue *roots; /* permanent roots (prelude, modules) */
    int nroots, caproots;

    Obj **gray;
    size_t ngray, capgray;

    int prog_argc;
    char **prog_argv;
    const char *file;
    uint64_t rng[4];
    int rng_seeded;
    double vclock;

    /* ---- embedding (SPEC 20); all NULL/0 for the command-line tool ---- */
    size_t (*hwrite)(void *ud, int stream, const char *data, size_t len);
    ptrdiff_t (*hread)(void *ud, char *buf, size_t cap);
    void *hio_ud;
    int (*hloader)(void *ud, const char *name, const char **src, size_t *len, const char **disp);
    void *hloader_ud;
    struct HostMod **hmods;     /* modules registered with sp_register_module (each separately allocated: stable addresses) */
    int nhmods;
    SpValue *nroot_stack;       /* values created by the running native call (GC roots) */
    int nnroot, capnroot, maxnroot;
    struct HostRef *hrefs;      /* sp_ref roots */
    unsigned hflags;            /* SP_NATIVE_* flags of the running host native */
    int in_host;                /* inside a host native function */
    int in_iter;                /* inside a host iterator's next() */
    volatile int interrupted;   /* set asynchronously by sp_interrupt */
    struct HostDiag *hdiag;     /* diagnostics of the last failed compile */
    int nhdiag;
    void *hcfg;                 /* embed.c private configuration */
    int hrun;                   /* an embedded program is running */
    int max_reentry;            /* max nested sp_call depth */
    double deadline_s;          /* wall-clock deadline (0 = none), see max_runtime_ms */
    MCEnt mc[MC_SIZE]; /* last hot-field cache; keep JIT-consumed offsets stable */
    /* GC bookkeeping is appended so offsets consumed by native stencils do not move. */
    size_t gc_mark_limit;       /* optional developer cap; zero means unlimited */
    int gc_gray_overflow;       /* mark-stack fallback scan required */
    /* generational collector (gc.c): sticky mark bits, non-moving. Objects that survive a collection keep their mark (the colour
     * gc_black) and are "old"; objects allocated since are "young" (white). A minor collection marks and sweeps only the young ones,
     * starting from the roots and from the remembered old objects (those a store of a reference was made into: see gc_wb). A major
     * collection flips gc_black, so every old object is unmarked at once, and marks and sweeps everything. */
    uint8_t gc_black;           /* colour of old objects: GC_BLACK_A or GC_BLACK_B */
    int gc_gen;                 /* generational collection enabled (SPRINT_GC_GEN=0 turns every collection into a major one) */
    int gc_verify;              /* SPRINT_GC_VERIFY=1: before each minor collection check that every old->young edge is remembered */
    int gc_force_major;         /* the next collection is a major one */
    Obj *gc_young_end;          /* first old object of the object list: everything before it is young (NULL: all young) */
    Obj **rem_buf;              /* remembered old objects (REM bit set) */
    size_t rem_n, rem_cap;
    size_t gc_major_next;       /* heap size (bytes) at which the next collection is a major one */
    size_t gc_last_live;        /* heap size right after the previous collection */
    int gc_window_pct;          /* allocation window after a collection, in percent of the live data (at least gc_nursery) */
    size_t gc_nursery;          /* bytes of allocation between minor collections */
    unsigned long gc_minors, gc_majors;
    void *jit_wb;               /* machine-code write barrier (jit.c): called with the object in rax, preserves every register */
    int gc_trace;               /* SPRINT_GC_TRACE=1: totals at exit, 2: one line per collection */
    double gc_trace_ms;
    const struct STable *lk_t;  /* the last string-key lookup of the JIT's table helper (a following store to the same key skips the search) */
    int64_t lk_e;
    int64_t lk_k;       /* with lk_e == -1: the integer key that was not found, and the table's version then (lk_ver; UINT64_MAX = not an integer-key lookup) */
    uint64_t lk_ver;
    uint32_t hof_bloom;         /* bit (hash & 31) per redirected array method name (each, map, ...): 0 until the Sprint module _hof is loaded */
    int hof_slot[7];            /* module slots of the __hof_* functions */
    SString *ch1[256];           /* the interned one-byte strings by byte (weak, cleared by intern_sweep): s[i:i+1] and friends skip hashing and the probe */
    SICEnt sic[SIC_SIZE];        /* per-site member cache (interpreter): appended last so offsets consumed by native stencils do not move */
    int64_t ohint;               /* the entry after the last one compiled code found under a float, bool or object key (jit.c other_find) */
    int64_t ihint;               /* entry index of the last integer-key table read (interpreter): SET_INDEX tries it first; the key is re-checked, so any table or a rebuild is safe */
    /* a trace entered from compiled code wants one more path recorded: the interpreter, to which that code returns, starts the recording at once */
    const Proto *side_req_p;
    uint32_t side_req_hdr;
    uint8_t side_req_slot;
    int lua;                      /* Lua chunks run in this VM (lib_lua.c): operations that fail in Sprint try Lua's rules first */
    int in_pure;                  /* a native runs inside compiled code: it must not call back */
    STable *lua_native;          /* class of a host object (its address) -> table of its methods, as Lua code sees them */
    const NativeClass *lua_ncls; /* the class last looked up there, and its table */
    const STable *lua_ntab;
    STable *lua_str;              /* Lua's string library: s:upper() */
    STable *lua_globals;
    struct TraceShape *trace_shapes;   /* key lists compiled traces compare tables with (jit_trace.c) */
    SArray *trace_pins;           /* what those checks take to be alive */
    SString *lua_names[24];       /* "__index" and the other metamethod names */
    SpValue lua_put;              /* what a loaded chunk handed over */
    int64_t lua_nc;               /* where the last next() stopped */
    SpValue sw_val;         /* what a Lua program passes with resume or yield: the only value, or an array of them (sw_n < 0) */
    int sw_n;
    SArray *lua_none;       /* no values at all */
    Obj *lua_pass;          /* the value that stops every coroutine around the one that yields it (a waiting thread of the love module) */
    int lazy_trace;         /* the program lives as long as the VM: the call trace of an error is only written when it is asked for */
    SArray *lua_ch;         /* the 256 one-byte strings, for s:sub(i, i) in traces (made by the first such call) */
    int co_out;             /* the coroutine that has just stopped was resumed by compiled code (vm_co_run) */
    uint32_t trace_k;       /* TraceJIT: the branch a trace is being left at (its link), 0: not at a branch */
    uint64_t trace_lleft;   /* the budget when a trace was last left for another reason: that iteration goes round the chain of variants */
    uint32_t trace_round;   /* ... and those not tried yet (+ 1) */
    uint64_t trace_key;     /* the class, prototype or object found where a trace expected another one */
    uint64_t jy[6];         /* compiled code at a call that may stop its coroutine: rsp, rbp, the address behind the call, r12, r13, r15 */
    struct JRegion *jit_act;   /* the region the interpreter entered last ... */
    SpValue *jit_abase;     /* ... and its frame's base */
    int64_t trace_re;       /* a table write of the running trace took the long way: the checks made at the loop's entry are made again */
    int late_err;           /* a function that compiled code called through a native (jh_luacall) failed: pend_* hold the error; the interpreter makes the call again and gets it */
    SArray *lua_types;      /* the names type() gives, by the number of the type (made by the first call) */
    const struct Proto *lua_wrap;   /* the function coroutine.wrap makes (stdlib/lua.sp co_wrap): its only upvalue is the coroutine */
    void *pool_big[25];     /* the free lists of the blocks of 257 .. SP_POOL_BIG bytes */
    LuaRng lua_rng;
    uint32_t name_at[1024]; /* where the reads and writes of t.name in compiled code found the name last (by the place in the code): a guess, checked each time */
    SpValue lua_nk;         /* the key the last next() gave: it may have been removed from the table since. Only compared, never looked into */
    void **trace_hints;     /* the trace builder's notes about its values (jit_trace.c trace_hint_arrays): nine arrays of trace_hint_cap, null but for the first trace_hint_used */
    size_t trace_hint_cap, trace_hint_used;
    struct TraceCall *trace_calls;   /* the calls of library functions in compiled traces (jit_trace.c trace_text_call), freed with the VM */
    uint32_t num_hist;               /* what tonumber gave lately, a bit each: 1 = a float */
    SpValue mv[4];                   /* the results on their way to the caller (OP_Q_RET_MV), nil behind the last; nothing can collect before they are taken */
    int mv_ask;                      /* the library function called next may give its values in mv (lua_many); it takes this back at once */
    const SModule *mv_mod;           /* the module _lua, once seen by lua_mv_module */
    LuaRng love_rng;                 /* what love.math.random draws from */
};
double lua_rng_at(int64_t rng, int64_t pos);     /* the number at that position (rng: the address of the LuaRng) */
LuaRng *lua_rng_of(VM *vm, const struct NativeDesc *d);   /* the generator behind math.random or love.math.random, NULL: another function (or nothing made yet) */
int lua_random_in(VM *vm, double d, int argc, const SpValue *argv, SpValue *ret);   /* d of [0, 1) as random(), random(n) or random(a, b) gives it */
int love_random(VM *vm, int argc, SpValue *argv, SpValue *ret);
uint64_t love_rng_state(VM *vm, const uint64_t *set);     /* the state of love.math's generator now; set: its new one */


/* memory */
void *vm_mem(VM *vm, void *p, size_t old, size_t nw);
VM *vm_new(const Limits *lim, int caps);
void vm_free(VM *vm);
void vm_leave(VM *vm);   /* the process ends now: files and the like are closed, the memory is left to the system */
void limits_default(Limits *l);

/* objects */
/* the bytes of s as a NUL-terminated C string: a string that shares a buffer (dp != idata) is copied first (the copy is a fresh heap
 * string, valid until the next collection) */
const char *str_z(VM *vm, const SString *s);
SString *vm_new_string(VM *vm, const char *s, size_t len);
SString *vm_alloc_string(VM *vm, size_t len); /* uninitialised data, hash unset */
void string_finish(SString *s);
SArray *vm_new_array(VM *vm, int64_t cap);
SArray *vm_new_floats(VM *vm, const double *v, int n);   /* a short array of floats, in one block */
/* The element-type note of an array (Obj.xt): trace code that reads elements of an array whose note it has checked once need not check
 * each element's tag. Every write of an element into an array that may carry a note goes through one of these (or an equivalent
 * stencil); building an array by raw stores leaves the note at 0 (unknown). */
/* the elements still live in the object's own block (SArray + icap values) rather than in a separately allocated buffer */
static inline int array_inline(const SArray *a) { return a->h.icap != 0U && a->data == (const void *)(a + 1); }
/* a small table made with its final entry count keeps its entries inside the object block (STable + icap entries); a rebuild that grows it moves them out */
static inline int table_inline(const STable *t) { return t->h.icap != 0U && t->ents == (const TEntry *)(const void *)(t + 1); }
#define SP_RUN_FAR UINT32_MAX
#define SP_TABLE_SMALL 8   /* up to this capacity a table's entries are scanned */
#define SP_INTS(t) ((t)->list != NULL ? (t)->list : (t))
static inline int64_t table_count(const STable *t) { return t->count + (t->list != NULL ? t->list->count : 0); }   /* the live entries */
static inline int table_run(const STable *t) { return t->idx == NULL && t->cap > SP_TABLE_SMALL; }   /* consecutive integer keys, no index (table.c) */
#ifndef SP_PACKED_ARRAYS
#define SP_PACKED_ARRAYS 1   /* 1: bool / int / float arrays store 8-byte payloads (see SArray) */
#endif
static inline int array_packed(const SArray *a) { return SP_PACKED_ARRAYS && (unsigned)((unsigned)a->h.xt - 1U) < 3U; }
static inline size_t array_esize(const SArray *a) { return array_packed(a) ? sizeof(int64_t) : sizeof(SpValue); }
static inline SpValue *array_boxed(const SArray *a) { return (SpValue *)a->data; }   /* only while !array_packed(a) */
static inline SpValue array_get(const SArray *a, int64_t i) {
    if (array_packed(a)) { SpValue v; v.w = a->h.xt; v.as.i = ((const int64_t *)a->data)[i]; return v; }
    return ((const SpValue *)a->data)[i];
}
void array_put(VM *vm, SArray *a, int64_t i, SpValue v);      /* 0 <= i < len: stores, changing the layout if the type no longer fits */
static inline void array_set(VM *vm, SArray *a, int64_t i, SpValue v) {
    if (array_packed(a) && a->h.xt == v.type) ((int64_t *)a->data)[i] = a->h.xt == (uint8_t)T_BOOL ? (int64_t)(v.as.b != 0) : v.as.i;
    else array_put(vm, a, i, v);
}
void array_unpack(VM *vm, SArray *a);                         /* boxed layout, xt = 0 */
int array_push(VM *vm, SArray *a, SpValue v);
SArray *array_from(VM *vm, const SpValue *vals, int64_t n);
SArray *array_slice(VM *vm, const SArray *a, int64_t s, int64_t e);   /* a[s..e) with the same layout */   /* a new array holding vals[0..n) */
int co_grow(VM *vm);   /* a Lua program's coroutine needs more room: 1 = its stacks moved (reload every pointer into them), 0 = it cannot have more */
void co_block_free(char *blk, size_t sz);   /* a coroutine's stack block (value.c) */
void co_block_pool_drain(void);             /* free the pooled blocks of this thread (vm_free) */
int array_reserve(VM *vm, SArray *a, int64_t need);
SFunc *vm_new_closure_obj(VM *vm, Proto *p, int nup);
SError *vm_new_error_obj(VM *vm);
STable *vm_new_table(VM *vm, int64_t cap);
SCell *vm_new_cell(VM *vm, SpValue v);
SFunc *vm_new_native(VM *vm, const NativeDesc *d);
/* the loop at header has been settled (its recording was rejected, or it already has a root trace): do not record it
 * again. Inline: it runs at every loop back edge. */
static inline int proto_trace_blocked(const Proto *p, uint32_t header) {
    return (header >> 3) < p->trace_settled_bytes && ((unsigned)(p->trace_settled[header >> 3] >> (header & 7U)) & 1U) != 0U;
}
static inline int proto_jit_off(const Proto *p, uint32_t header) {
    return (header >> 3) < p->jit_off_bytes && ((unsigned)(p->jit_off[header >> 3] >> (header & 7U)) & 1U) != 0U;
}
void proto_jit_off_set(Proto *p, uint32_t header);
void proto_trace_reject(Proto *p, uint32_t header);           /* the loop at header is settled: see proto_trace_blocked */
SModule *vm_new_module(VM *vm, const char *name);
SClass *vm_new_class(VM *vm, SString *name, SClass *parent);
SInstance *vm_new_instance(VM *vm, SClass *cls);
SIterator *vm_new_iterator(VM *vm, const IterClass *cls, SpValue held, int64_t a, int64_t b, int64_t c);
SCoroutine *vm_new_coroutine(VM *vm, SFunc *fn, int64_t stack_slots);
void vm_co_release(VM *vm, SCoroutine *co);
SpValue co_suspend(VM *vm, SpValue v);
int vm_co_run(VM *vm, SpValue *out);
SpValue lua_resumed(VM *vm, SpValue v);
void lua_errval(VM *vm, SpValue e, SpValue *out);   /* lib_lua.c: the value a Lua program sees for an error */
double num_fmod(int lua, double x, double y);
SString *error_trace(VM *vm, SError *e);
void exec_save(const VM *vm, ExecState *st);
void exec_load(VM *vm, const ExecState *st);
void vm_add_root(VM *vm, SpValue v);
SpValue vm_perm_string(VM *vm, const char *s, size_t len);

int table_get(VM *vm, STable *t, SpValue key, SpValue *out, int *found);
SString *vm_concat_short(VM *vm, const SpValue *ops, unsigned n);   /* the same below 1 KB, else NULL */
SString *vm_concat_fast(VM *vm, const SpValue *ops, unsigned n); /* strings and ints only, NULL otherwise */
int table_set(VM *vm, STable *t, SpValue key, SpValue val); /* nil val deletes */
void table_insert_int_absent(VM *vm, STable *t, int64_t key, SpValue val); /* val is not nil and the integer key is known not to be in t */
void table_insert_sstr_absent(VM *vm, STable *t, SString *key, SpValue val); /* the same for a string key */
int table_split_early(VM *vm, STable *t);   /* a small Lua table with names and t[1 .. n] gets its STable.list; 1: done */
int table_put_int(VM *vm, STable *t, int64_t key, SpValue val);   /* t[key] = val, not nil, no __newindex: with one search; 1 */
void table_delete_int(VM *vm, STable *t, int64_t key);
int table_delete_small(STable *t, const SString *key);   /* t[key] = nil */
int table_init_small(STable *t, const SpValue *kv, unsigned n); /* table literal fast path; returns 1 if the general path is needed */
int table_init_distinct(STable *t, const SpValue *kv, unsigned n);
int table_get_str(STable *t, const char *s, size_t len, SpValue *out);
SNativeObj *vm_new_native_obj(VM *vm, const NativeClass *cls, size_t size);
SNativeObj *vm_new_native_obj_nz(VM *vm, const NativeClass *cls, size_t size);
int lib_fs_check(VM *vm, SpValue pv, int write, const char *op, char *out);
int lib_io_fail(VM *vm, int err, const char *op, const char *path);
extern const NativeDesc lib_gfx_fns[];
/* Lua's rules for what fails in Sprint (lib_lua.c); only consulted when vm->lua is set. 0 = done, 1 = error pending */
int lua_arith(VM *vm, int op, SpValue a, SpValue b, SpValue *out);
int lua_pick(VM *vm, int argc, SpValue *argv, SpValue *ret, int which);
int lua_need_num(VM *vm, SpValue v, const char *what, double *out);
int lua_order(VM *vm, int op, SpValue a, SpValue b);   /* 0, 1; 2 = error pending */
int lua_neg(VM *vm, SpValue a, SpValue *out);
int lua_index(VM *vm, SpValue o, SpValue k, SpValue *out);
int lua_number(SpValue v, double *out);   /* a number, or a string that Lua would read as one */
const SpValue *lua_method_peek(VM *vm, SpValue o, const SString *k);
int lua_setindex_error(VM *vm, SpValue o, SpValue k);
SFunc *lua_call_hook(const VM *vm, SpValue o);  /* that handler when it is a Lua function, or NULL */
int lua_callee(VM *vm, SpValue *fv);             /* the __call handler of a table called like a function goes to *fv */
const SFunc *lua_newindex_fn(VM *vm, SpValue *o, SpValue k);   /* the Lua function to call with (*o, k, v) for `o[k] = v`; NULL: the store is done another way */
int lua_newindex(VM *vm, SpValue o, SpValue k, SpValue v);   /* a new key for a table with a metatable; -1 = store it as usual */
int vm_where(const VM *vm, int level, const char **file, int *line);   /* the place the level-th innermost frame is at */
int table_set_raw(VM *vm, STable *t, SpValue key, SpValue val);
int64_t table_find_any(VM *vm, STable *t, SpValue key);      /* entry index or -1 */
int lua_pure_native(const NativeDesc *d);
SpValue lua_wrap_error(VM *vm, SpValue e);
int lua_co_yields(const NativeDesc *d);          /* coroutine.yield */
int lua_co_native(const NativeDesc *d);          /* coroutine.resume and what coroutine.wrap calls: they ask for a switch */
int lua_text_native(const NativeDesc *d);        /* library functions of strings and numbers a trace may call as they are: 1 = its result is a string, 2 = .. , 3 = string.format, 4 = string.find, 5 = tostring, 6 = string.match, 7 = what gmatch gives, 8 = tonumber; 0 = another one */
SArray *lua_chars(VM *vm);
int lua_many(const NativeDesc *d);   /* a library function that heeds VM.mv_ask */
int lua_mv_wanted(const VM *vm, const Frame *f);   /* does the caller of the function in f take its values from VM.mv? */
int lua_mv_module(VM *vm, SpValue m);   /* is m the module _lua, whose nth and one the quickened instructions stand for? */
int lua_calls_back(const NativeDesc *d, int argc, const SpValue *argv);   /* string.gsub with a function (argv NULL: it could be one): compiled code calls it by jh_luacall */
int64_t lua_match_into(VM *vm, const SpValue *argv, int next, SpValue *res, int max);   /* the captures of a match of argv[1] in argv[0] from argv[2] on in res[]: their number, 0 = none, -1 = not all are strings, or an error;
                                  * next: as gmatch goes on, argv[2] = how far it is, res[max] = how far it is then */
int64_t lua_find_pair(VM *vm, int argc, SpValue *argv);   /* string.find of strings: first << 32 | last, 0 = not found, -1 = with captures or an error */
int lua_trace_native(const NativeDesc *d);       /* the ones a trace computes itself: 1 = the first of several results, 2 = #t, 3 = floor, 4 = a key looked up through __index; 0 = another one */
int64_t lua_table_len(STable *t);
const SString *lua_op_name(const VM *vm, int op);
/* coroutine.wrap called from compiled code: the coroutine that goes on next, with these arguments (0: it cannot; vm_co_run runs it) */
int lua_next_kv(VM *vm, int argc, SpValue *argv, SpValue *kv);   /* lib_lua.c: next(t, k), key and value in kv */
int lua_wrap_go(VM *vm, SpValue co, int argc, const SpValue *argv, int ask);
SFunc *lua_op_hook(const VM *vm, int op, SpValue a, SpValue b);
/* pairs(t) and ipairs(t) in a for-in: the loop state is that of a table loop (table, position, version) with one of these as the version, so
 * compiled code sees the table. pairs(t) allows changes on the way, ipairs(t) follows the keys 1, 2, ... */
#define LUA_FOR_PAIRS (-1)
#define LUA_FOR_IPAIRS (-2)
#define LUA_FOR_PAIRS_LIST (-3)   /* pairs of a table that keeps its list apart: the state's position is table_next's, not an entry's number */
#define SP_NEXT_NAMES (INT64_C(1) << 40)   /* table_next, such a table: the positions behind the list begin here */
int lua_for_native(const NativeDesc *nd);         /* 1: the native pairs, 2: ipairs, 0: another one */
int64_t lua_for_state(const SIterator *it);      /* LUA_FOR_PAIRS, LUA_FOR_IPAIRS or 0 (another iterator, or one already used) */
SpValue lua_for_table(const SIterator *it, int64_t state);   /* the table such a loop goes through: ipairs takes the list a table keeps apart */
int lua_ipairs_at(const STable *t, int64_t cur, SpValue *k, SpValue *v);   /* the element cur + 1; 0 = none */
extern int sp_lua_numbers;                       /* floats print as Lua's %.14g */
extern const NativeDesc lib_lua_fns[];
extern const NativeDesc lib_phys_fns[]; /* love.physics (lib_phys.c) */
extern const NativeDesc lib_gl_fns[]; /* the software graphics pipeline (lib_gl.c) */
extern const NativeDesc lib_joy_fns[]; /* game controllers (lib_joy.c) */
extern const NativeDesc lib_snd_fns[]; /* sound (lib_snd.c) */
extern const NativeDesc lib_ttf_fns[]; /* glyphs of TrueType and OpenType fonts (lib_ttf.c) */
extern const NativeDesc lib_love_fns[], lib_ldata_fns[]; /* helpers of the love module (lib_love.c) */
const uint32_t *gfx_canvas_pixels(SpValue v, int *w, int *h); /* host access to a canvas (the OS kernel) */
extern const NativeDesc lib_ffi_fns[];
extern const NativeDesc lib_x11_fns[]; /* native X11 window (lib_x11.c) */
extern const NativeDesc lib_win32_fns[]; /* native Win32 window (lib_win32.c) */
extern const NativeDesc lib_android_fns[]; /* the screen of an Android app (lib_android.c) */
uint32_t sp_hash_bytes(const char *s, size_t n);
uint32_t str_hash_calc(const char *s, size_t n); /* never 0 */
void intern_sweep(VM *vm);                         /* GC: drop dead strings from the intern table */
uint32_t str_hash_slow(SString *s);
/* A long string's hash is computed on first use (0 = not yet), so building big strings costs no hashing. */
static inline uint32_t str_hash_peek(const SString *s) { return s->hash ? s->hash : str_hash_calc(s->dp, s->len); }
#define SP_NAME_BIT(hash) (UINT32_C(1) << ((hash) & 31U))
static inline uint32_t str_hash(SString *s) { return s->hash ? s->hash : str_hash_slow(s); }
size_t sp_fmt_int(char *buf, int64_t v);
/* decimal digit count of u (>= 1): bit length * log10(2), corrected by one compare against a power of ten */
static inline size_t sp_udigits(uint64_t u) {
    static const uint64_t p10[20] = {1ull, 10ull, 100ull, 1000ull, 10000ull, 100000ull, 1000000ull, 10000000ull, 100000000ull,
        1000000000ull, 10000000000ull, 100000000000ull, 1000000000000ull, 10000000000000ull, 100000000000000ull,
        1000000000000000ull, 10000000000000000ull, 100000000000000000ull, 1000000000000000000ull, 10000000000000000000ull};
    size_t t = (size_t)(((64 - __builtin_clzll(u | 1U)) * 1233) >> 12);
    return t + ((u | 1U) >= p10[t]);
}
extern const NativeDesc math_fns[];
extern const int math_fns_count;
int math_fast1(const NativeDesc *d, double x, double *out);
/* ffi views (Arr / Ptr / Struct) read and write numeric elements and fields without running Sprint code (lib_ffi.c); 1 = handled, 0 = not */
int ffi_view_index(VM *vm, SInstance *in, SpValue k, SpValue *out);
int ffi_view_setindex(VM *vm, SInstance *in, SpValue k, SpValue v);
int ffi_view_member(VM *vm, SInstance *in, SString *name, SpValue *out);
int ffi_view_setmember(VM *vm, SInstance *in, SString *name, SpValue v);
/* what the trace compiler needs to inline an access: kind 1 = Arr, 2 = Ptr, 3 = Struct; the byte offsets of the slots it reads (as the field loads
 * of an instance take them), the recorded element type code / size, and for a Struct the table of its plain numeric fields */
typedef struct FfiViewInfo {
    int kind;
    uint32_t base_off, n_off, esize_off, tc_off, fast_off;
    int64_t tc, esize;
    const void *fast;
} FfiViewInfo;
int ffi_view_info(const SInstance *in, FfiViewInfo *out);
int ffi_view_class(const SClass *k);   /* Arr / Struct / Ptr of the ffi module: indexed without calling their hooks */
int ffi_view_field(const FfiViewInfo *fi, const SString *name, int64_t *off, int64_t *tc);
int ffi_jit_safe(const NativeDesc *d); /* prepared numeric-only ffi function: compiled code may call it (lib_ffi.c) */
/* A prepared ffi function that compiled code can call directly (stencils ff_*): at most 6 integer and 8 floating-point
 * arguments, every one of them i64/u64/f64. cls[i] is 'i' or 'd'; ret is one of the FFJ_* kinds. */
enum { FFJ_VOID, FFJ_F64, FFJ_F32, FFJ_I64, FFJ_I32, FFJ_U32, FFJ_I16, FFJ_U16, FFJ_I8, FFJ_U8 };
typedef struct FfiJit {
    void *fn;
    int nargs, ret;
    char cls[14];
} FfiJit;
int ffi_jit_info(const NativeDesc *d, FfiJit *out);
int ffi_jit_info_f(const NativeDesc *d, FfiJit *out, int f32);   /* as ffi_jit_info, float arguments allowed (cls 'f') */
int math_pure_native(const NativeDesc *d);
int gfx_pure_native(const NativeDesc *d);
int love_pure_native(const NativeDesc *d);
int table_get_sstr(const STable *t, const SString *key, SpValue *out);
int64_t table_find_int(const STable *t, int64_t k);   /* entry index of an integer key, or -1 */
int64_t table_find_other(const STable *t, SpValue k, int64_t hint);   /* ... of a key that is neither an integer nor a string */
int64_t table_find_sstr(const STable *t, const SString *key); /* entry index or -1 */
/* the same few names are asked for again and again: where each was last found, tried first */
extern _Thread_local uint32_t table_name_at[1024];
int64_t table_seek_sstr(const STable *t, const SString *key);
static inline int64_t table_find_name(const STable *t, const SString *key) {
    const uint32_t e = table_name_at[((uintptr_t)key >> 4 ^ (uintptr_t)key >> 14) & 1023U];
    return (int64_t)e < t->nent && t->ents[e].key.as.o == &key->h && t->ents[e].key.type == T_STRING ? (int64_t)e : table_seek_sstr(t, key);
}
void table_set_str(VM *vm, STable *t, const char *s, size_t len, SpValue v);
int table_reserve(VM *vm, STable *t, int64_t n);
int table_fill_list(VM *vm, STable *t, int64_t first, const SArray *a); /* t[first + k] = a[k] of a table without entries; 0: not done (a nil, a table in use) */
int64_t table_next(STable *t, int64_t cursor, SpValue *k, SpValue *v);

/* semantics */
int value_eq(SpValue a, SpValue b);
int num_cmp(SpValue a, SpValue b, int *unordered); /* -1/0/1 */
const char *type_name(SpValue v);
void fmt_float(double d, char *buf);
size_t fmt_general(char *out, double a, int prec);   /* a >= 0 as %.*g writes it; 0 = out of its range */
size_t fmt_fixed(char *out, double a, int p, int away);   /* a >= 0 with p decimals as %.*f writes it (a tie: away from zero, or to even); 0 = out of its range */
typedef struct Out {
    char *dst;
    size_t cap, len;
    void (*sink)(void *ud, const char *s, size_t n);
    void *ud;
} Out;
void out_put(Out *o, const char *s, size_t n);
void fmt_value(VM *vm, SpValue v, int depth, int repr, Out *o);
SString *vm_to_string(VM *vm, SpValue v);
void vm_out_write(VM *vm, const char *s, size_t n);
void vm_out_flush(VM *vm);

/* errors */
int vm_set_error(VM *vm, int code, const char *fmt, ...) SP_PRINTF(3, 4);
SP_NORETURN void vm_fatal(VM *vm, int status, const char *fmt, ...) SP_PRINTF(3, 4);
SError *vm_new_error(VM *vm, int code, const char *kind, size_t klen, const char *msg,
                     size_t mlen);
SError *vm_make_error(VM *vm, int code, SString *kind, SString *msg);
const uint8_t *vm_error_ipc(const VM *vm);

/* gc */
enum { GC_WHITE = 0, GC_GRAY = 1, GC_BLACK_A = 2, GC_BLACK_B = 3, GC_REM = 4 };   /* Obj.marked: colour in the low two bits, remembered flag */
void vm_gc(VM *vm);              /* a minor collection, or a major one when the heap has grown enough */
void vm_gc_full(VM *vm);         /* a major collection (gc.collect()) */
void gc_remember(VM *vm, Obj *o); /* slow path of gc_wb */
void *sp_jit_wb_addr(void);       /* the machine-code write barrier stub, or NULL where there is no JIT */
/* Write barrier: call it BEFORE or AFTER storing the reference `v` into the heap object `o` (any time before the next allocation).
 * An old object that gets a reference stored is remembered, so that the next minor collection looks at it again. */
static inline void gc_wb(VM *vm, Obj *o, SpValue v) {
    if ((o->marked & 6U) == 2U && v.type >= T_STRING && v.type <= T_CELL) gc_remember(vm, o);
}
void gc_mark(VM *vm, SpValue v); /* for NativeClass.trace */
#define GC_POINT(vm) do { if ((vm)->bytes >= (vm)->gc_next) vm_gc(vm); } while (0)

/* running */
void vm_hof_init(VM *vm);
RunStatus vm_run_program(VM *vm, Program *prog, int argc, char **argv);
int vm_call(VM *vm, SpValue fn, int argc, const SpValue *argv, SpValue *ret); /* 0 ok, 1 error pending */
typedef struct VmCallPrep { SpValue fn; int ok; } VmCallPrep;
void vm_call_prep(VM *vm, SpValue fnv, int argc, VmCallPrep *cp);
int vm_call_prepped(VM *vm, const VmCallPrep *cp, int argc, const SpValue *argv, SpValue *ret);
RunStatus vm_run_chunk(VM *vm, Program *prog); /* REPL: run the modules added since the last call */
void vm_print_uncaught(VM *vm, int use_json);

/* ------------------------------------------------------------------ */
/* compiler                                                            */
/* ------------------------------------------------------------------ */
Program *program_new(void);
/* Compile one module (dependencies must already be in `prog`); longjmps through F on error. */
typedef struct ReplScope ReplScope; /* REPL: names/classes carried across input chunks */
ReplScope *replscope_new(void);
void replscope_free(ReplScope *r);
int replscope_slot(const ReplScope *r, const char *name);
int replscope_count(const ReplScope *r);
const char *replscope_name(const ReplScope *r, int i); /* NULL for slots that belong to imported modules */
size_t replscope_name_len(const ReplScope *r, int i);
int replscope_is_import(const ReplScope *r, int i);
void replscope_echo(ReplScope *r, int want);
int replscope_echoed(const ReplScope *r);
int replscope_wants_echo(const ReplScope *r);
void replscope_set_echoed(ReplScope *r);
void compile_module_scoped(Front *F, VM *vm, Program *prog, struct Node *root, const char *modname, const char *file,
                           ReplScope *rs);
void compile_module(Front *F, VM *vm, Program *prog, Node *root, const char *modname, const char *file);
void program_free(Program *p);
/* program images (.spc) and verifier */
void sp_sha256(const void *data, size_t len, uint8_t out[32]);
void sp_source_hash(const Program *pg, uint8_t out[32]);
uint8_t *image_encode(const Program *pg, size_t *out_len);
Program *image_decode(VM *vm, const uint8_t *buf, size_t len, char *err, size_t errsz);
Program *image_decode_from(VM *vm, const uint8_t *buf, size_t len, int own, char *err, size_t errsz);
void prog_quicken(Program *pg);

/* no mmap / dlopen / machine-code ffi on these targets (WebAssembly and Windows use the heap and a stubbed ffi) */
#if defined(__wasi__) || defined(_WIN32)
#define SP_NO_MMAP 1
#endif
/* copy-and-patch loop JIT. SP_JIT_X86: the x86-64 Linux backend (region JIT + TraceJIT). SP_JIT_A64: AArch64 Linux, where the pure-function JIT
 * (jit_pure_a64.c) is always built and the region JIT (stencils_a64.S) is built with -DSP_A64_REGION. SP_JIT: the region JIT is available. */
#if defined(__x86_64__) && defined(__linux__) && !defined(SP_NO_JIT)
#define SP_JIT_X86 1
#else
#define SP_JIT_X86 0
#endif
#if defined(__aarch64__) && defined(__linux__) && !defined(SP_NO_JIT) && !defined(SP_OS) && !defined(SP_OS_USER)
#define SP_JIT_A64 1
#else
#define SP_JIT_A64 0
#endif
#if SP_JIT_X86 || (SP_JIT_A64 && defined(SP_A64_REGION))
#define SP_JIT 1
#else
#define SP_JIT 0
#endif
/* the TraceJIT: x86-64, or AArch64 built with -DSP_A64_REGION -DSP_A64_TRACE */
#if SP_JIT_X86 || (SP_JIT_A64 && defined(SP_A64_REGION) && defined(SP_A64_TRACE))
#define SP_JIT_TRACE 1
#else
#define SP_JIT_TRACE 0
#endif
/* A function compiled as a whole: compiled callers call `entry` directly (r12 = base, r13 = kt). The layout is shared
 * with src/runtime/jit/stencils.S through jit/layout.h. */
typedef struct JitUnit {
    void *entry;
    SpValue *kt;
    const uint8_t *code;
    int32_t nparams, nlocals;
    int64_t need;          /* bytes of stack the callee needs above its base */
    int (*tramp)(VM *, SpValue *, const SpValue *, struct Frame *); /* entry from the interpreter */
    void *owner;           /* the JIT region that holds the code */
    Proto *proto;
} JitUnit;
/* Enter compiled code for the loop at HDR; 1 = it ran and left the interpreter state in the VM (top frame pc, vm->sp,
 * vm->ileft), 0 = nothing happened. */
int jit_site(VM *vm, Proto *p, const uint8_t *hdr, SpValue *base, SpValue *sp);
/* Recorded bytecode path used by the TraceJIT; PCs are offsets in the quickened Proto. */
typedef struct TraceStep { const Proto *proto; uint32_t pc; uint8_t op, fresh; SpValue top; } TraceStep;   /* fresh: t.name = v, and t had no such key */   /* top: the operand stack's top before the instruction */
int jit_trace_compile(VM *vm, Proto *p, uint32_t header, const TraceStep *steps, unsigned count,
                      uint32_t stack_depth, int is_side, uint8_t parent_slot, int tops);
/* 0 = not run, 1 = trace ran, 2 = MISS restored and side recording requested. */
uint64_t jit_trace_inner_ticks(const Proto *p, uint32_t header, uint32_t here);
int jit_trace_has(const Proto *p, uint32_t header);
int jit_trace_runs_long(const Proto *p, uint32_t header);   /* it has a trace that takes many turns each time it is entered */
int jit_trace_known(const Proto *p, uint32_t header);
int jit_trace_unrolled(const Proto *p, uint32_t header, uint32_t here);
int jit_trace_revive(const Proto *p, uint32_t header); /* a trace demoted for variant hopping comes back when no region can take the loop */
void jit_region_trace_ready(VM *vm, Proto *p, uint32_t header);
int jit_trace_site(VM *vm, Proto *p, const uint8_t *hdr, SpValue *base, SpValue *sp,
                   uint8_t *side_parent_slot_out);
/* Called from OP_CALL: after the call countdown ran out. Returns the unit to enter, or NULL. */
JitUnit *jit_call_hot(VM *vm, SFunc *fn, SpValue *base);
/* jit_pure.c: pure self-recursive integer functions run without VM frames. jit_pure_enter: 1 = the call was done (*out = result,
 * *left = budget left), 0 = the interpreter performs it. */
typedef struct JitPure JitPure;
struct JitPure *jit_pure_compile(VM *vm, Proto *p);
/* leaf predicates (non-recursive integer functions) that compiled loops call directly */
struct JitLeaf;
struct JitLeaf *jit_leaf_compile(VM *vm, Proto *p);
void *jit_leaf_fn(const struct JitLeaf *jl);
int jit_leaf_is_bool(const struct JitLeaf *jl);
void jit_leaf_free(struct JitLeaf *jl);
int jit_pure_is_bool(const Proto *p);   /* p->pure returns a bool, not an int */
void jit_pure_free(Proto *p);
int jit_pure_enter(VM *vm, Proto *p, const SpValue *args, uint64_t *left, int64_t *out);
/* Run a unit whose frame is already pushed (nf = top frame, base = its base); state as for jit_site. */
int jit_run(VM *vm, JitUnit *u, SpValue *base);   /* JIT_YIELDED: a coroutine stopped in there */
enum { JIT_YIELDED = 0x7ffffffe };
int jit_co_resume(VM *vm, SCoroutine *co, SpValue v);   /* a coroutine that stopped in compiled code goes on there: 1 or JIT_YIELDED */
void jit_co_drop(SCoroutine *co);                       /* it never will */
void jit_free_proto(Proto *p);
void jit_roots(Proto *p, void (*mark)(VM *, SpValue), VM *vm); /* GC: objects compiled code refers to */
void jit_configure(VM *vm);
int verify_program(const Program *pg, char *errbuf, size_t errsz);
Program *load_program(Front *F, VM *vm, const char *path, char *src, size_t len);
void load_chunk(Front *F, VM *vm, Program *prog, ReplScope *rs, Arena **keep, char *src, size_t len, const char *name);
/* one more module for a running program, shown as `path`; not a REPL chunk: it only sees what it imports. Run it with vm_run_new_modules */
void load_extra_module(Front *F, VM *vm, Program *prog, char *src, size_t len, const char *name, const char *path);
/* room for modules added while the program runs (module variables and links must not move then) */
enum { SP_EXTRA_SLOTS = 65000 };
int vm_run_new_modules(VM *vm, Program *prog, int first_mod, int first_proto, int first_link, int first_slot);
Program *load_program_host(Front *F, VM *vm, const char *disp_path, char *src, size_t len);
char *sp_read_file(const char *path, size_t *len);
size_t sp_normalize(char *b, size_t n);
void proto_disasm(const Proto *p, FILE *out);
int op_len(int op);

/* ------------------------------------------------------------------ */
/* stdlib                                                              */
/* ------------------------------------------------------------------ */
extern const NativeDesc lib_json_fns[], lib_random_fns[], lib_fs_fns[], lib_typed_fns[], lib_hash_fns[], lib_sslcore_fns[], lib_lpcc_fns[], lib_vt_fns[], lib_compress_fns[];
/* typed arrays (lib_typed.c): native objects holding unboxed numbers */
/* element kinds of a typed array; the JIT reads the element straight from the payload (layout: TypedHdr, then the elements) */
typedef enum TKind { TK_I8, TK_U8, TK_I16, TK_U16, TK_I32, TK_U32, TK_I64, TK_F32, TK_F64, TK_COUNT } TKind;
#define TYPED_DATA_OFF 16 /* offset of element 0 in SNativeObj.data; the length (int64) is at offset 0 */
extern const NativeClass typed_classes[TK_COUNT];
static inline const NativeClass *typed_class(int kind) { return &typed_classes[kind]; }
static inline int typed_is(SpValue v) {
    return v.type == T_NATIVE && (uintptr_t)AS_NATIVE(v)->cls - (uintptr_t)typed_classes < TK_COUNT * sizeof(NativeClass);
}
int64_t typed_len(SpValue v);
SpValue typed_u8_from(VM *vm, const unsigned char *b, size_t n);
SpValue typed_new(VM *vm, int kind, int64_t n);
void typed_u8_truncate(SpValue v, size_t n);
SpValue typed_u8_new_nz(VM *vm, size_t n);   /* contents not cleared: the caller writes every byte (typed_u8_data gives the buffer) */
unsigned char *typed_u8_data(SpValue v);
int typed_kind(SpValue v);
int typed_peek(SpValue o, SpValue k, SpValue *out);
int typed_poke(SpValue o, SpValue k, SpValue v);
int typed_get(VM *vm, SpValue o, SpValue k, SpValue *out);
int typed_set(VM *vm, SpValue o, SpValue k, SpValue v);
int lib_allow_dir(VM *vm, int write, const char *dir);
void lib_ext_free(VM *vm);

typedef struct ModConst {
    const char *name;
    int kind; /* 0 int, 1 float */
    int64_t i;
    double f;
} ModConst;
typedef struct ModDesc {
    const char *name;
    const NativeDesc *fns;
    const ModConst *consts;
} ModDesc;

/* A module registered by the host (SPEC 20.5); `md.fns` is NULL-name terminated. */
typedef struct HostMod {
    char *name;
    ModDesc md;
    ModConst none;    /* empty const list terminator */
    NativeDesc *fns;  /* n entries + a terminator */
    void *hd;         /* parallel array of the host's SpNativeDesc */
    int n;
} HostMod;
typedef struct HostRef {
    struct HostRef *next, *prev;
    SpValue v;
} HostRef;
int lib_prelude_index(const char *name, size_t len);
const NativeDesc *lib_prelude_desc(int idx);
const ModDesc *lib_find_module(const VM *vm, const char *name, size_t len);

/* Sprint-source modules compiled into the binary (generated from stdlib). */
typedef struct BundledMod { const char *name; const unsigned char *src; size_t clen; size_t len; } BundledMod;   /* src: LZ4 block, clen bytes; len: the source's length */
extern const BundledMod bundled_mods[]; /* terminated by a {0,0,0} entry */
const BundledMod *bundled_find(const char *name, size_t len);
char *bundled_unpack(const BundledMod *b);   /* the module's source, NUL-terminated, malloc'd (NULL: corrupt table) */
int lib_module_has(const ModDesc *m, const char *member, size_t len);
void lib_init(VM *vm);
SpValue lib_prelude_value(VM *vm, int idx);
SpValue lib_module_value(VM *vm, const char *name);
SpValue lib_module_export(VM *vm, const char *module, const char *member, int *found);
int lib_invoke_builtin_method(VM *vm, SpValue recv, const char *name, size_t len, uint32_t hash, int argc,
                              SpValue *argv, SpValue *ret, int *found);
int sp_invoke_method_exists(int type, const char *name, size_t len);
/* the code point at byte *pos of a string; *pos moves past it */
static inline int64_t sp_cp_next(const SString *s, int64_t *pos) {
    const unsigned char *p = (const unsigned char *)s->dp + *pos;
    if (p[0] < 0x80) { *pos += 1; return p[0]; }
    if (p[0] < 0xE0) { *pos += 2; return ((int64_t)(p[0] & 0x1F) << 6) | (p[1] & 0x3F); }
    if (p[0] < 0xF0) { *pos += 3; return ((int64_t)(p[0] & 0x0F) << 12) | ((int64_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F); }
    *pos += 4;
    return ((int64_t)(p[0] & 0x07) << 18) | ((int64_t)(p[1] & 0x3F) << 12) | ((int64_t)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
}
/* may a call of f have n arguments? */
static inline int sp_callable_ok(const SFunc *f, int n) {
    if (f->nat) return n >= f->nat->min_args && (f->nat->max_args < 0 || n <= f->nat->max_args);
    return f->proto && n >= f->proto->nrequired && (f->proto->has_rest || n <= f->proto->nparams);
}
/* same as lib_invoke_builtin_method, but the method name is a constant string and the lookup is cached */
int lib_invoke_builtin_method_s(VM *vm, SpValue recv, const SString *name, int argc, SpValue *argv, SpValue *ret, int *found);
/* Lookup helpers for immutable built-in string methods. */
const NativeDesc *lib_string_method(const SString *name);
const NativeDesc *lib_array_plain_method(const SString *name);   /* array methods that run no Sprint code */
int lib_string_method_id(const SString *name);
SFunc *class_op_hook(const SClass *k, int op);
int lib_named_slow(VM *vm, SString *name, const SString *spec, int argc, SpValue *argv, SpValue *ret);   /* INVOKE_NAMED when named_match says no */
int lib_invoke_string_method_id(VM *vm, SpValue recv, unsigned id, int argc, SpValue *argv, SpValue *ret);

#endif
