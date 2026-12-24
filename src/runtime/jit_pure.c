/* Pure recursive integer functions (fib, tak, ackermann, is_even / is_odd ...) as native code.
 *
 * A function whose body is straight integer arithmetic, comparisons that feed branches, returns and calls of itself (through a
 * module variable) has no side effects at all.  It is compiled to a real native function -- arguments in registers, the result
 * in rax, no VM frames -- and entered from the interpreter's call path.  Anything unusual during the run (an overflow, the
 * instruction budget, too deep a recursion) abandons the whole native run and the interpreter simply performs the call
 * itself: with no side effects that is always correct.
 *
 * The functions it calls through module variables are compiled with it (up to PURE_GROUP of them); each returns ints or bools.
 * A call whose value is returned at once is a jump.  Such a jump raises r14 by the size of the frame it saves, so the depth limit
 * still sees every call the interpreter would nest.
 *
 * Register plan:  rbx rbp r15 = parameters 0..2 (callee-saved, so they survive the recursive calls)
 *                 r12 = the stack pointer at entry (the failure path resets rsp to it)
 *                 r13 = instruction budget left,  r14 = lowest rsp the recursion may reach
 *                 rax rcx rdx rsi rdi r8 r9 = the operand stack of the bytecode
 */
#include "../sp.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#if !defined(__wasi__) && !defined(_WIN32)
#include <sys/mman.h>
#endif
#include <unistd.h>

#if SP_JIT_X86

enum { R_AX = 0, R_CX = 1, R_DX = 2, R_BX = 3, R_SP = 4, R_BP = 5, R_SI = 6, R_DI = 7, R_8 = 8, R_9 = 9, R_12 = 12, R_13 = 13, R_14 = 14, R_15 = 15 };

#define PURE_GROUP 6
typedef struct JitPure {
    void *mem;
    size_t msize;
    int (*stub)(int64_t, int64_t, int64_t, uint64_t *);   /* 1 = done, 0 = abandoned, 2 = out of budget */
    int nfn;                       /* the functions compiled together; [0] is the one entered */
    Proto *fn[PURE_GROUP];
    int slot[PURE_GROUP];          /* the module variables that must still hold them (-1: [0] is not called by the others) */
    int nparams, is_bool;
    uint32_t fmin;                 /* the smallest native frame of the group, in bytes */
    int fails;           /* runs abandoned: after a few the function is left to the interpreter */
} JitPure;

#define PURE_STACK 7
static const uint8_t SREG[PURE_STACK] = {R_AX, R_CX, R_DX, R_SI, R_DI, R_8, R_9};
static const uint8_t LREG[3] = {R_BX, R_BP, R_15};
static const uint8_t AREG[3] = {R_DI, R_SI, R_DX};
#define PURE_EXTRA ((uint64_t)1 << 26)
#define PURE_MAX_RECURSION_BYTES (512u * 1024u)

typedef struct {
    uint8_t *b;
    size_t n, cap;
    int ok;
} Buf;
static void put(Buf *c, unsigned v) {
    if (c->n >= c->cap) { c->ok = 0; return; }
    c->b[c->n++] = (uint8_t)v;
}
static void put32(Buf *c, int32_t v) {
    for (int i = 0; i < 4; i++) put(c, (unsigned)((uint32_t)v >> (8 * i)) & 0xffU);
}
/* REX.W + opcode + modrm(reg, rm) register-register form */
static void rr(Buf *c, unsigned op, int reg, int rm) {
    put(c, 0x48U | (unsigned)(((reg >> 3) & 1) << 2) | (unsigned)((rm >> 3) & 1));
    put(c, op);
    put(c, 0xc0U | (unsigned)((reg & 7) << 3) | (unsigned)(rm & 7));
}
static void mov_rr(Buf *c, int dst, int src) { if (dst != src) rr(c, 0x89, src, dst); }
static void mov_ri(Buf *c, int dst, int64_t v) {
    if (v >= INT32_MIN && v <= INT32_MAX) {
        put(c, 0x48U | (unsigned)((dst >> 3) & 1)); put(c, 0xc7); put(c, 0xc0U | (unsigned)(dst & 7)); put32(c, (int32_t)v);
    } else {
        put(c, 0x48U | (unsigned)((dst >> 3) & 1)); put(c, 0xb8U | (unsigned)(dst & 7));
        for (int i = 0; i < 8; i++) put(c, (unsigned)((uint64_t)v >> (8 * i)) & 0xffU);
    }
}
static void alu_ri(Buf *c, unsigned ext, int dst, int32_t v) {   /* ext: 0 add, 5 sub, 7 cmp */
    put(c, 0x48U | (unsigned)((dst >> 3) & 1)); put(c, 0x81); put(c, 0xc0U | (ext << 3) | (unsigned)(dst & 7)); put32(c, v);
}
static void push_r(Buf *c, int r) { if (r >= 8) put(c, 0x41); put(c, 0x50U | (unsigned)(r & 7)); }
static void pop_r(Buf *c, int r) { if (r >= 8) put(c, 0x41); put(c, 0x58U | (unsigned)(r & 7)); }
static void push_i(Buf *c, int32_t v) { put(c, 0x68); put32(c, v); }

static void setcc_movzx(Buf *c, unsigned cc, int dst) {   /* dst = (flags satisfy cc) ? 1 : 0 */
    put(c, 0x40U | (unsigned)((dst >> 3) & 1)); put(c, 0x0f); put(c, 0x90U | cc); put(c, 0xc0U | (unsigned)(dst & 7));
    put(c, 0x48U | (unsigned)(((dst >> 3) & 1) << 2) | (unsigned)((dst >> 3) & 1)); put(c, 0x0f); put(c, 0xb6); put(c, 0xc0U | (unsigned)((dst & 7) << 3) | (unsigned)(dst & 7));
}

typedef struct { size_t at; size_t target_pc; int is_fail; } Fix;   /* is_fail: 1 = the failure stub, 2 = the budget stub */
#define MAX_FIX 512

typedef enum { E_IMM, E_LOCAL, E_REG, E_SELF } EKind;
typedef struct { EKind k; int64_t v; int ty; } Ent;   /* ty: 0 int, 1 bool, 2 + g whatever function g of the group returns; E_SELF: v = the function */

static int fits32(int64_t v) { return v >= INT32_MIN && v <= INT32_MAX; }

typedef struct { size_t at; int g, inner; } PCall;
typedef struct {
    Buf c;
    VM *vm;
    int n;
    Proto *fn[PURE_GROUP];
    int slot[PURE_GROUP];
    unsigned calls[PURE_GROUP];      /* bit mask of the functions each one calls */
    int up[PURE_GROUP], ty[PURE_GROUP];   /* return types: a union-find forest, and the type of each root (-1 = not known yet) */
    size_t body_at[PURE_GROUP], inner_at[PURE_GROUP];
    PCall call[MAX_FIX];
    int ncall;
    size_t fail_at, budget_at;
    int tails, tail_seen;                 /* some call is a jump: calls save r14 */
} PGroup;
static int pg_root(const PGroup *G, int g) { while (G->up[g] != g) g = G->up[g]; return g; }
/* the value types a and b (see Ent.ty) are the same: 0 when they cannot be */
static int pg_same(PGroup *G, int a, int b) {
    if (a < 2 && b < 2) return a == b;
    if (a < 2) { int t = a; a = b; b = t; }
    a = pg_root(G, a - 2);
    if (b >= 2) {
        b = pg_root(G, b - 2);
        if (a == b) return 1;
        if (G->ty[a] >= 0 && G->ty[b] >= 0 && G->ty[a] != G->ty[b]) return 0;
        if (G->ty[b] < 0) G->ty[b] = G->ty[a];
        G->up[a] = b;
        return 1;
    }
    if (G->ty[a] >= 0) return G->ty[a] == b;
    G->ty[a] = b;
    return 1;
}
static int pure_shape(const Proto *p) {
    return p->nparams >= 1 && p->nparams <= 3 && p->nlocals == p->nparams && !p->has_rest && p->ndefaults == 0 && p->nrequired == p->nparams &&
           p->code_len > 0 && p->code_len <= 4096;
}

/* one function of the group, appended to G->c */
static int pure_body(PGroup *G, int self) {
    VM *vm = G->vm;
    const Proto *p = G->fn[self];
    const uint8_t *code = p->ocode ? p->ocode : p->code;
    uint32_t n = p->code_len;
    const int np = p->nparams;
    Ent st[PURE_STACK + 1];
    int depth = 0;
    Fix fix[MAX_FIX];
    int nfix = 0;
    uint32_t *lab = NULL;   /* code offset of each bytecode pc */
    uint8_t *istart = NULL, *target = NULL;
    size_t reachable = 1;
#define c (G->c)

    lab = (uint32_t *)calloc((size_t)n + 1U, sizeof *lab);
    istart = (uint8_t *)calloc((size_t)n + 1U, 1U);
    target = (uint8_t *)calloc((size_t)n + 1U, 1U);
    if (!lab || !istart || !target) goto fail;

    /* pass 1: instruction starts and jump targets; reject anything the translation does not know */
    for (uint32_t pc = 0; pc < n;) {
        int op = code[pc], len = op_len(op);
        if (len <= 0 || pc + (uint32_t)len > n) goto fail;
        istart[pc] = 1;
        switch (op) {
        case OP_JUMP: case OP_JUMP_IF_FALSE: case OP_JUMP_IF_TRUE: {
            int32_t off = (int32_t)((uint32_t)code[pc + 1] | ((uint32_t)code[pc + 2] << 8) | ((uint32_t)code[pc + 3] << 16) | ((uint32_t)code[pc + 4] << 24));
            int64_t t = (int64_t)pc + 5 + off;
            if (off <= 0 || t >= (int64_t)n) goto fail;
            target[t] = 1;
            break;
        }
        case OP_LOAD_LOCAL: case OP_SMALLINT: case OP_CONST: case OP_LOAD_MODULE: case OP_CALL: case OP_NOP: case OP_POP:
        case OP_ADD: case OP_SUB: case OP_MUL: case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE:
        case OP_RETURN: case OP_RETURN_NIL: case OP_TRUE: case OP_FALSE: case OP_NOT:
            break;
        default: goto fail;
        }
        pc += (uint32_t)len;
    }

    /* body */
    G->body_at[self] = c.n;
    for (int i = 0; i < np; i++) push_r(&c, LREG[i]);
    G->inner_at[self] = c.n;
    for (int i = 0; i < np; i++) mov_rr(&c, LREG[i], AREG[i]);

#define FAILJ2(cc, KIND) do { put(&c, 0x0f); put(&c, cc); if (nfix >= MAX_FIX) goto fail; fix[nfix].at = c.n; fix[nfix].is_fail = (KIND); fix[nfix].target_pc = 0; nfix++; put32(&c, 0); } while (0)
#define FAILJ(cc) FAILJ2(cc, 1)
#define EPILOGUE() do { for (int i_ = np - 1; i_ >= 0; i_--) pop_r(&c, LREG[i_]); put(&c, 0xc3); } while (0)
#define MAT(i) do { Ent *e_ = &st[i]; if (e_->k == E_IMM) mov_ri(&c, SREG[i], e_->v); else if (e_->k == E_LOCAL) mov_rr(&c, SREG[i], LREG[e_->v]); else if (e_->k == E_SELF) goto fail; e_->k = E_REG; } while (0)
#define INTS(a, b) do { if (!pg_same(G, (a).ty, 0) || !pg_same(G, (b).ty, 0)) goto fail; } while (0)
    memset(st, 0, sizeof st);

    for (uint32_t pc = 0; pc < n;) {
        int op = code[pc], len = op_len(op);
        lab[pc] = (uint32_t)c.n;
        if (target[pc]) { if (depth != 0) goto fail; reachable = 1; }
        if (!reachable) { pc += (uint32_t)len; continue; }
        switch (op) {
        case OP_NOP: break;
        case OP_LOAD_LOCAL: {
            unsigned k = (unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8);
            if (k >= (unsigned)np || depth >= PURE_STACK) goto fail;
            st[depth].k = E_LOCAL; st[depth].v = (int64_t)k; st[depth].ty = 0; depth++;
            break;
        }
        case OP_SMALLINT: {
            int16_t v = (int16_t)((unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8));
            if (depth >= PURE_STACK) goto fail;
            st[depth].k = E_IMM; st[depth].v = v; st[depth].ty = 0; depth++;
            break;
        }
        case OP_TRUE: case OP_FALSE:
            if (depth >= PURE_STACK) goto fail;
            st[depth].k = E_IMM; st[depth].v = op == OP_TRUE; st[depth].ty = 1; depth++;
            break;
        case OP_NOT:
            if (depth == 0 || st[depth - 1].k == E_SELF || !pg_same(G, st[depth - 1].ty, 1)) goto fail;
            MAT(depth - 1);
            alu_ri(&c, 6U, SREG[depth - 1], 1);   /* xor r, 1 */
            st[depth - 1].ty = 1;
            break;
        case OP_CONST: {
            unsigned k = (unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8);
            if (k >= (unsigned)p->nconsts || p->consts[k].type != T_INT || !fits32(p->consts[k].as.i) || depth >= PURE_STACK) goto fail;
            st[depth].k = E_IMM; st[depth].v = p->consts[k].as.i; st[depth].ty = 0; depth++;
            break;
        }
        case OP_LOAD_MODULE: {
            unsigned k = (unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8);
            int g = 0;
            Proto *q;
            if (depth >= PURE_STACK || k >= (unsigned)(vm->prog ? vm->prog->nslots : 0) || vm->slots[k].type != T_FUNCTION) goto fail;
            q = AS_FUNC(vm->slots[k])->proto;
            if (q == NULL || !pure_shape(q)) goto fail;
            while (g < G->n && G->fn[g] != q) g++;
            if (g == G->n) {
                if (g == PURE_GROUP) goto fail;
                G->fn[g] = q; G->slot[g] = -1; G->up[g] = g; G->ty[g] = -1; G->calls[g] = 0U; G->n++;
            }
            if (G->slot[g] >= 0 && G->slot[g] != (int)k) goto fail;
            G->slot[g] = (int)k;
            G->calls[self] |= 1U << g;
            st[depth].k = E_SELF; st[depth].v = g; st[depth].ty = 0; depth++;
            break;
        }
        case OP_POP:
            if (depth == 0) goto fail;
            depth--;
            break;
        case OP_ADD: case OP_SUB: case OP_MUL: {
            Ent b;
            int da;
            if (depth < 2) goto fail;
            b = st[--depth]; da = depth - 1;
            if (st[da].k == E_SELF || b.k == E_SELF) goto fail;
            INTS(st[da], b);
            st[da].ty = 0;
            MAT(da);
            if (b.k == E_IMM && fits32(b.v)) {
                if (op == OP_MUL) { put(&c, 0x48U | (unsigned)(((SREG[da] >> 3) & 1) << 2) | (unsigned)((SREG[da] >> 3) & 1)); put(&c, 0x69); put(&c, 0xc0U | (unsigned)((SREG[da] & 7) << 3) | (unsigned)(SREG[da] & 7)); put32(&c, (int32_t)b.v); }
                else alu_ri(&c, op == OP_ADD ? 0U : 5U, SREG[da], (int32_t)b.v);
            } else {
                int rb;
                if (b.k == E_LOCAL) rb = LREG[b.v];
                else { if (b.k == E_IMM) mov_ri(&c, SREG[da + 1], b.v); rb = SREG[da + 1]; }
                if (op == OP_MUL) { put(&c, 0x48U | (unsigned)(((SREG[da] >> 3) & 1) << 2) | (unsigned)((rb >> 3) & 1)); put(&c, 0x0f); put(&c, 0xaf); put(&c, 0xc0U | (unsigned)((SREG[da] & 7) << 3) | (unsigned)(rb & 7)); }
                else rr(&c, op == OP_ADD ? 0x01U : 0x29U, rb, SREG[da]);
            }
            FAILJ(0x80);   /* jo */
            st[da].k = E_REG;
            break;
        }
        case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE: {
            uint32_t npc = pc + (uint32_t)len;
            int nop_;
            int32_t off;
            int64_t t;
            Ent b, a;
            unsigned cc;
            if (npc >= n || depth < 2) goto fail;
            if ((code[npc] != OP_JUMP_IF_FALSE && code[npc] != OP_JUMP_IF_TRUE) || target[npc]) {   /* the value itself */
                const int da = depth - 2;
                int rb;
                b = st[depth - 1]; a = st[da];
                if (a.k == E_SELF || b.k == E_SELF) goto fail;
                INTS(a, b);
                MAT(da);
                if (b.k == E_IMM) alu_ri(&c, 7U, SREG[da], (int32_t)b.v);
                else {
                    rb = b.k == E_LOCAL ? LREG[b.v] : SREG[da + 1];
                    rr(&c, 0x39, rb, SREG[da]);
                }
                setcc_movzx(&c, op == OP_LT ? 0xcU : op == OP_LE ? 0xeU : op == OP_GT ? 0xfU : op == OP_GE ? 0xdU : op == OP_EQ ? 0x4U : 0x5U, SREG[da]);
                st[da].k = E_REG; st[da].ty = 1; depth--;
                break;
            }
            nop_ = code[npc];
            off = (int32_t)((uint32_t)code[npc + 1] | ((uint32_t)code[npc + 2] << 8) | ((uint32_t)code[npc + 3] << 16) | ((uint32_t)code[npc + 4] << 24));
            t = (int64_t)npc + 5 + off;
            b = st[--depth]; a = st[--depth];
            if (depth != 0 || a.k == E_SELF || b.k == E_SELF) goto fail;
            INTS(a, b);
            {   /* a is compared in a register: its own local register, or the bottom operand register */
                int ra;
                if (a.k == E_LOCAL) ra = LREG[a.v];
                else { st[0] = a; MAT(0); ra = SREG[0]; }
                if (b.k == E_IMM && fits32(b.v)) alu_ri(&c, 7U, ra, (int32_t)b.v);
                else {
                    int rb;
                    if (b.k == E_LOCAL) rb = LREG[b.v];
                    else { if (b.k == E_IMM) mov_ri(&c, SREG[1], b.v); rb = SREG[1]; }
                    rr(&c, 0x39, rb, ra);
                }
            }
            /* the jump is taken when the condition is false (JUMP_IF_FALSE) or true (JUMP_IF_TRUE) */
            switch (op) {
            case OP_LT: cc = nop_ == OP_JUMP_IF_FALSE ? 0x8dU : 0x8cU; break;   /* jge / jl */
            case OP_LE: cc = nop_ == OP_JUMP_IF_FALSE ? 0x8fU : 0x8eU; break;   /* jg / jle */
            case OP_GT: cc = nop_ == OP_JUMP_IF_FALSE ? 0x8eU : 0x8fU; break;   /* jle / jg */
            case OP_GE: cc = nop_ == OP_JUMP_IF_FALSE ? 0x8cU : 0x8dU; break;   /* jl / jge */
            case OP_EQ: cc = nop_ == OP_JUMP_IF_FALSE ? 0x85U : 0x84U; break;   /* jne / je */
            default:    cc = nop_ == OP_JUMP_IF_FALSE ? 0x84U : 0x85U; break;   /* NE: je / jne */
            }
            put(&c, 0x0f); put(&c, cc);
            if (nfix >= MAX_FIX) goto fail;
            fix[nfix].at = c.n; fix[nfix].is_fail = 0; fix[nfix].target_pc = (size_t)t; nfix++;
            put32(&c, 0);
            lab[npc] = (uint32_t)c.n;
            pc = npc + 5;
            continue;
        }
        case OP_JUMP: {
            int32_t off = (int32_t)((uint32_t)code[pc + 1] | ((uint32_t)code[pc + 2] << 8) | ((uint32_t)code[pc + 3] << 16) | ((uint32_t)code[pc + 4] << 24));
            if (depth != 0 || nfix >= MAX_FIX) goto fail;
            put(&c, 0xe9);
            fix[nfix].at = c.n; fix[nfix].is_fail = 0; fix[nfix].target_pc = (size_t)((int64_t)pc + 5 + off); nfix++;
            put32(&c, 0);
            reachable = 0;
            break;
        }
        case OP_JUMP_IF_FALSE: case OP_JUMP_IF_TRUE: {   /* on a bool that is not a comparison: the result of a call */
            int32_t off = (int32_t)((uint32_t)code[pc + 1] | ((uint32_t)code[pc + 2] << 8) | ((uint32_t)code[pc + 3] << 16) | ((uint32_t)code[pc + 4] << 24));
            if (depth != 1 || st[0].k == E_SELF || !pg_same(G, st[0].ty, 1) || nfix >= MAX_FIX) goto fail;
            MAT(0);
            depth = 0;
            rr(&c, 0x85, SREG[0], SREG[0]);
            put(&c, 0x0f); put(&c, op == OP_JUMP_IF_TRUE ? 0x85U : 0x84U);
            fix[nfix].at = c.n; fix[nfix].is_fail = 0; fix[nfix].target_pc = (size_t)((int64_t)pc + 5 + off); nfix++;
            put32(&c, 0);
            break;
        }
        case OP_RETURN: {
            Ent r;
            if (depth != 1) goto fail;
            r = st[--depth];
            if (r.k == E_SELF || !pg_same(G, r.ty, 2 + self)) goto fail;
            if (r.k == E_IMM) mov_ri(&c, R_AX, r.v);
            else if (r.k == E_LOCAL) mov_rr(&c, R_AX, LREG[r.v]);
            else mov_rr(&c, R_AX, SREG[0]);
            EPILOGUE();
            reachable = 0;
            break;
        }
        case OP_RETURN_NIL: goto fail;   /* a nil result is not an integer */
        case OP_CALL: {
            int nargs = code[pc + 1], m, g, tail;
            if (depth < nargs + 1) goto fail;
            m = depth - nargs - 1;
            if (st[m].k != E_SELF) goto fail;
            g = (int)st[m].v;
            if (nargs != G->fn[g]->nparams || G->ncall >= MAX_FIX) goto fail;
            for (int i = m + 1; i < depth; i++) if (st[i].k == E_SELF || !pg_same(G, st[i].ty, 0)) goto fail;
            tail = m == 0 && pc + 2U < n && code[pc + 2U] == OP_RETURN && !target[pc + 2U];
            for (int i = 0; i < m; i++) if (st[i].k == E_REG) push_r(&c, SREG[i]);   /* a pending callee marker (E_SELF) of an enclosing call has no register to save */
            if (!tail && G->tails) push_r(&c, R_14);   /* the callee's jumps change it */
            if (nargs == 1) {
                Ent a = st[m + 1];
                if (a.k == E_IMM) mov_ri(&c, R_DI, a.v);
                else if (a.k == E_LOCAL) mov_rr(&c, R_DI, LREG[a.v]);
                else mov_rr(&c, R_DI, SREG[m + 1]);
            } else if (nargs <= 3) {
                /* a parallel move into rdi/rsi/rdx: a move goes out once no other pending move still reads its destination; a cycle
                 * (two arguments swapped) falls back to push / pop */
                int src[3], isimm[3], done[3] = {0, 0, 0}, left = nargs, progress = 1, ok_imm = 1;
                int64_t iv[3] = {0, 0, 0};
                for (int i = 0; i < nargs; i++) {
                    Ent a = st[m + 1 + i];
                    isimm[i] = a.k == E_IMM; iv[i] = a.v;
                    src[i] = a.k == E_IMM ? -1 : a.k == E_LOCAL ? LREG[a.v] : SREG[m + 1 + i];
                    if (a.k == E_IMM && !fits32(a.v)) ok_imm = 0;
                }
                if (!ok_imm) goto fail;
                while (left > 0 && progress) {
                    progress = 0;
                    for (int i = 0; i < nargs; i++) {
                        int blocked = 0;
                        if (done[i]) continue;
                        for (int j = 0; j < nargs; j++) if (!done[j] && j != i && src[j] == AREG[i]) blocked = 1;
                        if (blocked) continue;
                        if (isimm[i]) mov_ri(&c, AREG[i], iv[i]); else mov_rr(&c, AREG[i], src[i]);
                        done[i] = 1; left--; progress = 1;
                    }
                }
                if (left > 0) {   /* a cycle: the rest through the stack (the moves already made only wrote destinations nobody reads) */
                    for (int i = 0; i < nargs; i++) if (!done[i]) { if (isimm[i]) push_i(&c, (int32_t)iv[i]); else push_r(&c, src[i]); }
                    for (int i = nargs - 1; i >= 0; i--) if (!done[i]) pop_r(&c, AREG[i]);
                }
            } else {
                for (int i = 0; i < nargs; i++) {
                    Ent a = st[m + 1 + i];
                    if (a.k == E_IMM) push_i(&c, (int32_t)a.v);
                    else if (a.k == E_LOCAL) push_r(&c, LREG[a.v]);
                    else push_r(&c, SREG[m + 1 + i]);
                    if (a.k == E_IMM && !fits32(a.v)) goto fail;
                }
                for (int i = nargs - 1; i >= 0; i--) pop_r(&c, AREG[i]);
            }
            /* one tick per call, and a floor under the recursion depth */
            put(&c, 0x49); put(&c, 0x83); put(&c, 0xed); put(&c, 0x01);   /* sub r13, 1 */
            FAILJ2(0x82, 2);                                                /* jb: budget */
            if (tail) {   /* the callee returns to our caller */
                const int same = G->fn[g]->nparams == np;   /* it saves the same registers: they are still saved */
                if (!pg_same(G, 2 + g, 2 + self)) goto fail;
                put(&c, 0x49); put(&c, 0x83); put(&c, 0xc6); put(&c, (unsigned)(8 * (nargs + 2)));   /* add r14, the frame it would have */
                G->tail_seen = 1;
                put(&c, 0x4c); put(&c, 0x39); put(&c, 0xf4);                /* cmp rsp, r14 */
                FAILJ(0x82);
                if (!same) for (int i = np - 1; i >= 0; i--) pop_r(&c, LREG[i]);
                put(&c, 0xe9);
                G->call[G->ncall].at = c.n; G->call[G->ncall].g = g; G->call[G->ncall].inner = same; G->ncall++;
                put32(&c, 0);
                depth = 0;
                reachable = 0;
                break;
            }
            put(&c, 0x4c); put(&c, 0x39); put(&c, 0xf4);                    /* cmp rsp, r14 */
            FAILJ(0x82);
            put(&c, 0xe8);
            G->call[G->ncall].at = c.n; G->call[G->ncall].g = g; G->call[G->ncall].inner = 0; G->ncall++;
            put32(&c, 0);
            if (G->tails) pop_r(&c, R_14);
            depth = m;
            if (SREG[m] != R_AX) mov_rr(&c, SREG[m], R_AX);
            for (int i = m - 1; i >= 0; i--) if (st[i].k == E_REG) pop_r(&c, SREG[i]);
            st[m].k = E_REG; st[m].v = 0; st[m].ty = 2 + g; depth = m + 1;
            break;
        }
        default: goto fail;
        }
        pc += (uint32_t)len;
    }
    if (!c.ok || (reachable && n > 0)) goto fail;
    for (int i = 0; i < nfix; i++) {
        int64_t tgt;
        int32_t rel;
        if (fix[i].is_fail == 2) tgt = (int64_t)G->budget_at;
        else if (fix[i].is_fail) tgt = (int64_t)G->fail_at;
        else {
            if (fix[i].target_pc >= n || !istart[fix[i].target_pc]) goto fail;
            tgt = (int64_t)lab[fix[i].target_pc];
        }
        rel = (int32_t)(tgt - (int64_t)(fix[i].at + 4));
        memcpy(c.b + fix[i].at, &rel, 4);
    }
    free(lab); free(istart); free(target);
    return 1;
fail:
    free(lab); free(istart); free(target);
    return 0;
#undef c
#undef INTS
}

JitPure *jit_pure_compile(VM *vm, Proto *p) {
    PGroup *G;
    JitPure *jp = NULL;
    uint8_t *mem = NULL;
    size_t msize, page, call_at, jout_at, fail_at_stub, fail_budget_at;
    unsigned reach = 0U, seen;
    Buf c;

    if (!pure_shape(p)) return NULL;
    G = (PGroup *)calloc(1, sizeof *G);
    if (!G) return NULL;
    c.cap = 32768; c.n = 0; c.ok = 1;
    c.b = (uint8_t *)malloc(c.cap);
    if (!c.b) { free(G); return NULL; }
    G->vm = vm;
    G->n = 1; G->fn[0] = p; G->slot[0] = -1; G->ty[0] = -1;

    /* stub: callable from C as int stub(a0, a1, a2, state*) with state = {budget, result}; returns 1 on success, 0 when the run is abandoned */
    push_r(&c, R_BX); push_r(&c, R_BP); push_r(&c, R_12); push_r(&c, R_13); push_r(&c, R_14); push_r(&c, R_15);
    push_r(&c, R_CX);                                   /* the state pointer */
    mov_rr(&c, R_12, R_SP);
    put(&c, 0x4c); put(&c, 0x8b); put(&c, 0x29);        /* mov r13, [rcx] */
    mov_rr(&c, R_14, R_SP);                             /* r14 = rsp - state.limit: the lowest rsp the recursion may reach */
    put(&c, 0x4c); put(&c, 0x2b); put(&c, 0x71); put(&c, 0x10);   /* sub r14, [rcx+16] */
    put(&c, 0xe8); call_at = c.n; put32(&c, 0);  /* call body */
    pop_r(&c, R_CX);
    put(&c, 0x48); put(&c, 0x89); put(&c, 0x41); put(&c, 0x08);   /* mov [rcx+8], rax */
    put(&c, 0x4c); put(&c, 0x89); put(&c, 0x29);        /* mov [rcx], r13 */
    put(&c, 0xb8); put32(&c, 1);                        /* mov eax, 1 */
    put(&c, 0xeb); jout_at = c.n; put(&c, 0);    /* jmp out */
    fail_budget_at = c.n;                               /* the budget ran out: unwind to the entry rsp, result 2 */
    mov_rr(&c, R_SP, R_12);
    pop_r(&c, R_CX);
    put(&c, 0xb8); put32(&c, 2);                        /* mov eax, 2 */
    put(&c, 0xeb); put(&c, 6);                          /* jmp out (skips the next block: mov rsp,r12 / pop rcx / xor eax,eax = 6 bytes) */
    fail_at_stub = c.n;                                 /* any other failure: unwind, result 0 */
    mov_rr(&c, R_SP, R_12);
    pop_r(&c, R_CX);
    put(&c, 0x31); put(&c, 0xc0);                       /* xor eax, eax */
    c.b[jout_at] = (uint8_t)(c.n - (jout_at + 1));
    pop_r(&c, R_15); pop_r(&c, R_14); pop_r(&c, R_13); pop_r(&c, R_12); pop_r(&c, R_BP); pop_r(&c, R_BX);
    put(&c, 0xc3);
    G->c = c;
    G->fail_at = fail_at_stub;
    G->budget_at = fail_budget_at;
    for (int pass = 0; pass < 2; pass++) {
        G->c.n = c.n; G->ncall = 0;
        for (int g = 0; g < G->n; g++) if (!pure_body(G, g)) goto fail;   /* a body adds the functions it calls to the group */
        if (G->tail_seen == G->tails) break;
        G->tails = 1;
    }
    c = G->c;
    if (!c.ok) goto fail;
    do {   /* only for a function that can reach itself: the others are better off inlined */
        seen = reach;
        reach |= G->calls[0];
        for (int g = 0; g < G->n; g++) if (reach >> g & 1U) reach |= G->calls[g];
    } while (reach != seen);
    if (!(reach & 1U) || G->ty[pg_root(G, 0)] < 0) goto fail;
    { int32_t rel = (int32_t)(G->body_at[0] - (call_at + 4)); memcpy(c.b + call_at, &rel, 4); }
    for (int i = 0; i < G->ncall; i++) {
        const PCall *k = &G->call[i];
        const int32_t rel = (int32_t)((int64_t)(k->inner ? G->inner_at[k->g] : G->body_at[k->g]) - (int64_t)(k->at + 4));
        memcpy(c.b + k->at, &rel, 4);
    }
    page = (size_t)sysconf(_SC_PAGESIZE);
    msize = ((c.n + page - 1) / page) * page;
    mem = (uint8_t *)mmap(NULL, msize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) { mem = NULL; goto fail; }
    memcpy(mem, c.b, c.n);
    if (mprotect(mem, msize, PROT_READ | PROT_EXEC) != 0) { (void)munmap(mem, msize); goto fail; }
    jp = (JitPure *)calloc(1, sizeof *jp);
    if (!jp) { (void)munmap(mem, msize); goto fail; }
    jp->mem = mem; jp->msize = msize;
    memcpy(&jp->stub, &mem, sizeof mem);
    jp->nfn = G->n;
    jp->fmin = 64U;
    for (int g = 0; g < G->n; g++) {
        const uint32_t fsz = 8U * ((uint32_t)G->fn[g]->nparams + 1U + (uint32_t)G->tails);
        jp->fn[g] = G->fn[g]; jp->slot[g] = G->slot[g];
        if (fsz < jp->fmin) jp->fmin = fsz;
    }
    jp->nparams = p->nparams;
    jp->is_bool = G->ty[pg_root(G, 0)];
    free(c.b);
    free(G);
    return jp;
fail:
    free(G->c.b ? G->c.b : c.b);
    free(G);
    return NULL;
}


/* ---- leaf predicates: non-recursive integer functions called from compiled loops (is_digit, is_alpha ...) -------------------
 * int/bool f(int a, int b, int c) made of arithmetic, comparisons and `and` / `or`.  C ABI: arguments in rdi rsi rdx, the result
 * in rax, rdx = 0 when it is valid and 1 when the call must be redone by the interpreter (an overflow).  Only caller-saved
 * registers are used, so the compiled loop can call it between its own instructions. */
typedef struct JitLeaf {
    void *mem;
    size_t msize;
    void *fn;
    int nparams;
    int is_bool;
} JitLeaf;

static const uint8_t LSREG[6] = {R_AX, R_CX, R_8, R_9, 10, 11};

static struct JitLeaf *leaf_compile_expr(VM *vm, Proto *p) {
    const uint8_t *code = p->ocode ? p->ocode : p->code;
    const uint32_t n = p->code_len;
    const int np = p->nparams;
    typedef struct { EKind k; int64_t v; int isbool; } LEnt;
    LEnt st[6];
    int depth = 0, ret_kind = -1;
    Fix fix[MAX_FIX];
    int nfix = 0;
    uint32_t *lab = NULL;
    uint8_t *istart = NULL, *target = NULL;
    int8_t *tdepth = NULL;
    Buf c;
    struct JitLeaf *jl = NULL;
    size_t reachable = 1, fail_at = 0, page, msize;
    uint8_t *mem = NULL;
    (void)vm;
    if (np < 1 || np > 3 || p->nlocals != np || p->has_rest || p->ndefaults != 0 || p->nrequired != np || n == 0 || n > 1024) return NULL;
    lab = (uint32_t *)calloc((size_t)n + 1U, sizeof *lab);
    istart = (uint8_t *)calloc((size_t)n + 1U, 1U);
    target = (uint8_t *)calloc((size_t)n + 1U, 1U);
    tdepth = (int8_t *)calloc((size_t)n + 1U, 1U);
    c.cap = 8192; c.n = 0; c.ok = 1;
    c.b = (uint8_t *)malloc(c.cap);
    if (!lab || !istart || !target || !tdepth || !c.b) goto fail;
    for (uint32_t pc = 0; pc < n;) {
        int op = code[pc], len = op_len(op);
        if (len <= 0 || pc + (uint32_t)len > n) goto fail;
        istart[pc] = 1;
        switch (op) {
        case OP_JUMP: case OP_JUMP_IF_FALSE: case OP_JUMP_IF_TRUE: case OP_JUMP_IF_FALSE_OR_POP: case OP_JUMP_IF_TRUE_OR_POP: {
            int32_t off = (int32_t)((uint32_t)code[pc + 1] | ((uint32_t)code[pc + 2] << 8) | ((uint32_t)code[pc + 3] << 16) | ((uint32_t)code[pc + 4] << 24));
            int64_t t = (int64_t)pc + 5 + off;
            if (off <= 0 || t >= (int64_t)n) goto fail;
            target[t] = 1;
            break;
        }
        case OP_LOAD_LOCAL: case OP_SMALLINT: case OP_CONST: case OP_NOP: case OP_POP:
        case OP_ADD: case OP_SUB: case OP_MUL: case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE:
        case OP_RETURN: case OP_RETURN_NIL:
            break;
        default: goto fail;
        }
        pc += (uint32_t)len;
    }
    fail_at = 0;   /* the "redo" exit is emitted after the code; fixups below */
#define LMAT(i) do { LEnt *e_ = &st[i]; if (e_->k == E_IMM) mov_ri(&c, LSREG[i], e_->v); else if (e_->k == E_LOCAL) mov_rr(&c, LSREG[i], AREG[e_->v]); e_->k = E_REG; } while (0)
    for (uint32_t pc = 0; pc < n;) {
        int op = code[pc], len = op_len(op);
        lab[pc] = (uint32_t)c.n;
        if (target[pc]) {
            if (reachable) { if (depth != tdepth[pc]) goto fail; }
            else { depth = tdepth[pc]; if (depth > 0) { st[depth - 1].k = E_REG; st[depth - 1].isbool = 1; st[depth - 1].v = 0; } }
            reachable = 1;
        }
        if (!reachable) { pc += (uint32_t)len; continue; }
        switch (op) {
        case OP_NOP: break;
        case OP_LOAD_LOCAL: {
            unsigned k = (unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8);
            if (k >= (unsigned)np || depth >= 6) goto fail;
            st[depth].k = E_LOCAL; st[depth].v = (int64_t)k; st[depth].isbool = 0; depth++;
            break;
        }
        case OP_SMALLINT: {
            if (depth >= 6) goto fail;
            st[depth].k = E_IMM; st[depth].v = (int16_t)((unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8)); st[depth].isbool = 0; depth++;
            break;
        }
        case OP_CONST: {
            unsigned k = (unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8);
            if (k >= (unsigned)p->nconsts || p->consts[k].type != T_INT || !fits32(p->consts[k].as.i) || depth >= 6) goto fail;
            st[depth].k = E_IMM; st[depth].v = p->consts[k].as.i; st[depth].isbool = 0; depth++;
            break;
        }
        case OP_POP: if (depth == 0) goto fail; depth--; break;
        case OP_ADD: case OP_SUB: case OP_MUL: {
            LEnt b;
            int da;
            if (depth < 2) goto fail;
            b = st[--depth]; da = depth - 1;
            if (st[da].isbool || b.isbool) goto fail;
            LMAT(da);
            if (b.k == E_IMM && fits32(b.v)) {
                if (op == OP_MUL) { put(&c, 0x48U | (unsigned)(((LSREG[da] >> 3) & 1) << 2) | (unsigned)((LSREG[da] >> 3) & 1)); put(&c, 0x69); put(&c, 0xc0U | (unsigned)((LSREG[da] & 7) << 3) | (unsigned)(LSREG[da] & 7)); put32(&c, (int32_t)b.v); }
                else alu_ri(&c, op == OP_ADD ? 0U : 5U, LSREG[da], (int32_t)b.v);
            } else {
                int rb;
                if (b.k == E_LOCAL) rb = AREG[b.v];
                else { if (b.k == E_IMM) mov_ri(&c, LSREG[da + 1], b.v); rb = LSREG[da + 1]; }
                if (op == OP_MUL) { put(&c, 0x48U | (unsigned)(((LSREG[da] >> 3) & 1) << 2) | (unsigned)((rb >> 3) & 1)); put(&c, 0x0f); put(&c, 0xaf); put(&c, 0xc0U | (unsigned)((LSREG[da] & 7) << 3) | (unsigned)(rb & 7)); }
                else rr(&c, op == OP_ADD ? 0x01U : 0x29U, rb, LSREG[da]);
            }
            put(&c, 0x0f); put(&c, 0x80);      /* jo redo */
            if (nfix >= MAX_FIX) goto fail;
            fix[nfix].at = c.n; fix[nfix].is_fail = 1; fix[nfix].target_pc = 0; nfix++; put32(&c, 0);
            st[da].k = E_REG; st[da].isbool = 0;
            break;
        }
        case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE: {
            LEnt b, a;
            int da, ra;
            unsigned cc;
            if (depth < 2) goto fail;
            b = st[--depth]; da = depth - 1; a = st[da];
            if (a.isbool || b.isbool) goto fail;
            if (a.k == E_LOCAL) ra = AREG[a.v]; else { LMAT(da); ra = LSREG[da]; }
            if (b.k == E_IMM && fits32(b.v)) alu_ri(&c, 7U, ra, (int32_t)b.v);
            else {
                int rb;
                if (b.k == E_LOCAL) rb = AREG[b.v];
                else { if (b.k == E_IMM) mov_ri(&c, LSREG[da + 1], b.v); rb = LSREG[da + 1]; }
                rr(&c, 0x39, rb, ra);
            }
            switch (op) {
            case OP_LT: cc = 0xcU; break; case OP_LE: cc = 0xeU; break; case OP_GT: cc = 0xfU; break;
            case OP_GE: cc = 0xdU; break; case OP_EQ: cc = 0x4U; break; default: cc = 0x5U; break;
            }
            setcc_movzx(&c, cc, LSREG[da]);
            st[da].k = E_REG; st[da].isbool = 1;
            break;
        }
        case OP_JUMP_IF_FALSE_OR_POP: case OP_JUMP_IF_TRUE_OR_POP: {
            int32_t off = (int32_t)((uint32_t)code[pc + 1] | ((uint32_t)code[pc + 2] << 8) | ((uint32_t)code[pc + 3] << 16) | ((uint32_t)code[pc + 4] << 24));
            int64_t t = (int64_t)pc + 5 + off;
            int d = depth - 1;
            if (depth < 1 || !st[d].isbool || st[d].k != E_REG) goto fail;
            rr(&c, 0x85, LSREG[d], LSREG[d]);                       /* test r, r */
            put(&c, 0x0f); put(&c, op == OP_JUMP_IF_FALSE_OR_POP ? 0x84U : 0x85U);   /* jz / jnz: the value stays, the jump is taken */
            if (nfix >= MAX_FIX) goto fail;
            fix[nfix].at = c.n; fix[nfix].is_fail = 0; fix[nfix].target_pc = (size_t)t; nfix++; put32(&c, 0);
            if (tdepth[t] != 0 && tdepth[t] != depth) goto fail;
            tdepth[t] = (int8_t)depth;
            depth--;                                                   /* continuing pops it */
            break;
        }
        case OP_RETURN: {
            LEnt r;
            int kind;
            if (depth != 1) goto fail;
            r = st[--depth];
            kind = r.isbool ? 1 : 0;
            if (ret_kind >= 0 && ret_kind != kind) goto fail;
            ret_kind = kind;
            if (r.k == E_IMM) mov_ri(&c, R_AX, r.v);
            else if (r.k == E_LOCAL) mov_rr(&c, R_AX, AREG[r.v]);
            else mov_rr(&c, R_AX, LSREG[0]);
            put(&c, 0x31); put(&c, 0xd2); put(&c, 0xc3);              /* xor edx, edx ; ret */
            reachable = 0;
            break;
        }
        case OP_RETURN_NIL: goto fail;
        default: goto fail;
        }
        pc += (uint32_t)len;
    }
    if (!c.ok || ret_kind < 0) goto fail;
    fail_at = c.n;                                                    /* redo: mov edx, 1 ; ret */
    put(&c, 0xba); put32(&c, 1); put(&c, 0xc3);
    for (int i = 0; i < nfix; i++) {
        int64_t tgt;
        int32_t rel;
        if (fix[i].is_fail) tgt = (int64_t)fail_at;
        else {
            if (fix[i].target_pc >= n || !istart[fix[i].target_pc]) goto fail;
            tgt = (int64_t)lab[fix[i].target_pc];
        }
        rel = (int32_t)(tgt - (int64_t)(fix[i].at + 4));
        memcpy(c.b + fix[i].at, &rel, 4);
    }
    page = (size_t)sysconf(_SC_PAGESIZE);
    msize = ((c.n + page - 1) / page) * page;
    mem = (uint8_t *)mmap(NULL, msize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) { mem = NULL; goto fail; }
    memcpy(mem, c.b, c.n);
    if (mprotect(mem, msize, PROT_READ | PROT_EXEC) != 0) { (void)munmap(mem, msize); goto fail; }
    jl = (struct JitLeaf *)calloc(1, sizeof *jl);
    if (!jl) { (void)munmap(mem, msize); goto fail; }
    jl->mem = mem; jl->msize = msize; jl->fn = mem; jl->nparams = np; jl->is_bool = ret_kind;
    free(lab); free(istart); free(target); free(tdepth); free(c.b);
    return jl;
fail:
    free(lab); free(istart); free(target); free(tdepth); free(c.b);
    return NULL;
}

/* ---- leaf functions with loops and local variables ---------------------------------------------------------------------------
 * `while`-style integer helpers (popcount, gcd, isqrt, collatz steps ...): up to 9 locals in registers, STORE_LOCAL, bit operations,
 * `%` and `//`, conditional jumps and backward jumps.  A backward branch spends one unit of a budget (LEAF_LOOP_BUDGET); a run that
 * exhausts it, overflows, divides by zero ... returns "redo" and the interpreter repeats the call (the function has no side effects).
 *   locals:  rdi rsi r8 | rbx rbp r12 r13 r14 r15      operand stack: r10 r11 rcx rax rdx      r9 = budget */
int jit_magic_of(int64_t d, uint64_t *m);   /* jit.c */
#define LEAF_LOOP_BUDGET (1 << 20)
static const uint8_t LLREG[9] = {R_DI, R_SI, R_8, R_BX, R_BP, R_12, R_13, R_14, R_15};
static const uint8_t LSTK[5] = {10, 11, R_CX, R_AX, R_DX};
#define LF_REDO ((size_t)-1)
#define LF_EPI ((size_t)-2)

static void lf_jcc(Buf *c, unsigned cc) { put(c, 0x0f); put(c, 0x80U | cc); }
static void lf_grp3(Buf *c, unsigned ext, int rm) {   /* F7 /ext r64: not 2, neg 3, idiv 7 */
    put(c, 0x48U | (unsigned)((rm >> 3) & 1)); put(c, 0xf7); put(c, 0xc0U | (ext << 3) | (unsigned)(rm & 7));
}
static void lf_shift(Buf *c, unsigned ext, int rm, unsigned n) {   /* shl 4, shr 5, sar 7 by an immediate */
    put(c, 0x48U | (unsigned)((rm >> 3) & 1)); put(c, 0xc1); put(c, 0xc0U | (ext << 3) | (unsigned)(rm & 7)); put(c, n);
}

static struct JitLeaf *leaf_compile_loop(Proto *p) {
    const uint8_t *code = p->ocode ? p->ocode : p->code;
    const uint32_t n = p->code_len;
    const int np = p->nparams, nl = p->nlocals;
    typedef struct { int k; int64_t v; int isbool; unsigned cc; } LE;   /* k: 0 immediate, 1 local v, 2 value in its stack register, 3 flags (cc: true when taken) */
    LE st[5];
    int depth = 0, ret_kind = -1, reachable = 1, has_back = 0;
    Fix fix[MAX_FIX];
    int nfix = 0;
    uint32_t *lab = NULL;
    uint8_t *istart = NULL, *target = NULL;
    Buf c;
    struct JitLeaf *jl = NULL;
    uint8_t *mem = NULL;
    size_t epi_at, redo_at, page, msize;
    if (np < 1 || np > 3 || nl < np || nl > 9 || p->has_rest || p->ndefaults != 0 || p->nrequired != np || n == 0 || n > 1024) return NULL;
    lab = (uint32_t *)calloc((size_t)n + 1U, sizeof *lab);
    istart = (uint8_t *)calloc((size_t)n + 1U, 1U);
    target = (uint8_t *)calloc((size_t)n + 1U, 1U);
    c.cap = 8192; c.n = 0; c.ok = 1;
    c.b = (uint8_t *)malloc(c.cap);
    if (!lab || !istart || !target || !c.b) goto fail;
    for (uint32_t pc = 0; pc < n;) {   /* pass 1: instruction starts and jump targets */
        int op = code[pc], len = op_len(op);
        if (len <= 0 || pc + (uint32_t)len > n) goto fail;
        istart[pc] = 1;
        if (op == OP_JUMP || op == OP_JUMP_IF_FALSE || op == OP_JUMP_IF_TRUE) {
            int32_t off = (int32_t)((uint32_t)code[pc + 1] | ((uint32_t)code[pc + 2] << 8) | ((uint32_t)code[pc + 3] << 16) | ((uint32_t)code[pc + 4] << 24));
            int64_t t = (int64_t)pc + 5 + off;
            if (t < 0 || t >= (int64_t)n) goto fail;
            target[t] = 1;
            if (off < 0) has_back = 1;
        } else if (op == OP_JUMP_IF_FALSE_OR_POP || op == OP_JUMP_IF_TRUE_OR_POP) goto fail;
        pc += (uint32_t)len;
    }
    if (!has_back) goto fail;   /* loop-free functions are the expression compiler's */
    for (int i = 3; i < nl; i++) push_r(&c, LLREG[i]);
    if (np == 3) mov_rr(&c, LLREG[2], R_DX);
    for (int i = np; i < nl; i++) mov_ri(&c, LLREG[i], 0);
    mov_ri(&c, 9, LEAF_LOOP_BUDGET);
#define LF_FIX(T) do { if (nfix >= MAX_FIX) goto fail; fix[nfix].at = c.n; fix[nfix].is_fail = 0; fix[nfix].target_pc = (T); nfix++; put32(&c, 0); } while (0)
#define LF_MAT(i) do { LE *e_ = &st[i]; if (e_->k == 0) mov_ri(&c, LSTK[i], e_->v); else if (e_->k == 1) mov_rr(&c, LSTK[i], LLREG[e_->v]); e_->k = 2; } while (0)
#define LF_BACKTICK() do { alu_ri(&c, 5U, 9, 1); lf_jcc(&c, 0x2); LF_FIX(LF_REDO); } while (0)   /* budget: sub r9, 1 ; jb redo */
    for (uint32_t pc = 0; pc < n;) {
        int op = code[pc], len = op_len(op);
        lab[pc] = (uint32_t)c.n;
        if (target[pc]) {
            if (reachable && depth != 0) goto fail;
            depth = 0; reachable = 1;
        }
        if (!reachable) { pc += (uint32_t)len; continue; }
        switch (op) {
        case OP_NOP: break;
        case OP_LOAD_LOCAL: {
            unsigned k = (unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8);
            if (k >= (unsigned)nl || depth >= 5) goto fail;
            st[depth].k = 1; st[depth].v = (int64_t)k; st[depth].isbool = 0; depth++;
            break;
        }
        case OP_SMALLINT: case OP_CONST: {
            int64_t v;
            if (depth >= 5) goto fail;
            if (op == OP_SMALLINT) v = (int16_t)((unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8));
            else {
                unsigned k = (unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8);
                if (k >= (unsigned)p->nconsts || p->consts[k].type != T_INT) goto fail;
                v = p->consts[k].as.i;
            }
            st[depth].k = 0; st[depth].v = v; st[depth].isbool = 0; depth++;
            break;
        }
        case OP_POP: if (depth == 0 || st[depth - 1].k == 3) goto fail; depth--; break;
        case OP_STORE_LOCAL: {
            unsigned k = (unsigned)code[pc + 1] | ((unsigned)code[pc + 2] << 8);
            LE v;
            if (k >= (unsigned)nl || depth < 1) goto fail;
            v = st[--depth];
            if (v.isbool) goto fail;
            for (int i = 0; i < depth; i++) if (st[i].k == 1 && st[i].v == (int64_t)k) LF_MAT(i);   /* pending reads see the old value */
            if (v.k == 0) mov_ri(&c, LLREG[k], v.v);
            else if (v.k == 1) mov_rr(&c, LLREG[k], LLREG[v.v]);
            else mov_rr(&c, LLREG[k], LSTK[depth]);
            break;
        }
        case OP_ADD: case OP_SUB: case OP_MUL: case OP_BAND: case OP_BOR: case OP_BXOR: {
            LE b;
            int da;
            if (depth < 2) goto fail;
            b = st[--depth]; da = depth - 1;
            if (st[da].isbool || b.isbool) goto fail;
            LF_MAT(da);
            if (b.k == 0 && fits32(b.v) && op != OP_MUL) {
                alu_ri(&c, op == OP_ADD ? 0U : op == OP_SUB ? 5U : op == OP_BAND ? 4U : op == OP_BOR ? 1U : 6U, LSTK[da], (int32_t)b.v);
            } else if (b.k == 0 && op == OP_MUL && fits32(b.v)) {
                put(&c, 0x48U | (unsigned)(((LSTK[da] >> 3) & 1) << 2) | (unsigned)((LSTK[da] >> 3) & 1)); put(&c, 0x69);
                put(&c, 0xc0U | (unsigned)((LSTK[da] & 7) << 3) | (unsigned)(LSTK[da] & 7)); put32(&c, (int32_t)b.v);
            } else {
                int rb;
                if (b.k == 1) rb = LLREG[b.v];
                else { if (b.k == 0) mov_ri(&c, LSTK[da + 1], b.v); rb = LSTK[da + 1]; }
                if (op == OP_MUL) { put(&c, 0x48U | (unsigned)(((LSTK[da] >> 3) & 1) << 2) | (unsigned)((rb >> 3) & 1)); put(&c, 0x0f); put(&c, 0xaf); put(&c, 0xc0U | (unsigned)((LSTK[da] & 7) << 3) | (unsigned)(rb & 7)); }
                else rr(&c, op == OP_ADD ? 0x01U : op == OP_SUB ? 0x29U : op == OP_BAND ? 0x21U : op == OP_BOR ? 0x09U : 0x31U, rb, LSTK[da]);
            }
            if (op == OP_ADD || op == OP_SUB || op == OP_MUL) { lf_jcc(&c, 0x0); LF_FIX(LF_REDO); }   /* jo */
            st[da].k = 2; st[da].isbool = 0;
            break;
        }
        case OP_NEG: case OP_BNOT: {
            if (depth < 1 || st[depth - 1].isbool) goto fail;
            LF_MAT(depth - 1);
            lf_grp3(&c, op == OP_NEG ? 3U : 2U, LSTK[depth - 1]);
            if (op == OP_NEG) { lf_jcc(&c, 0x0); LF_FIX(LF_REDO); }
            break;
        }
        case OP_SHL: case OP_SHR: {
            LE b;
            int da;
            if (depth < 2) goto fail;
            b = st[--depth]; da = depth - 1;
            if (st[da].isbool || b.k != 0 || b.v < 0 || b.v > 63) goto fail;   /* only a constant count */
            LF_MAT(da);
            lf_shift(&c, op == OP_SHL ? 4U : 7U, LSTK[da], (unsigned)b.v);
            st[da].k = 2; st[da].isbool = 0;
            break;
        }
        case OP_MOD: case OP_FLOOR_DIV: {   /* floored; a zero or -1 divisor is left to the interpreter */
            LE b;
            int da, rd, rq;
            size_t j1, j2;
            if (depth >= 2 && st[depth - 1].k == 0 && st[depth - 1].v > 0 && (st[depth - 1].v & (st[depth - 1].v - 1)) == 0 && !st[depth - 2].isbool) {
                /* a power of two: floored `%` is a mask and `//` an arithmetic shift, whatever the sign of the dividend */
                const int64_t kk = st[depth - 1].v;
                unsigned sh = 0U;
                int d2;
                depth--; d2 = depth - 1;
                while (((int64_t)1 << sh) < kk) sh++;
                LF_MAT(d2);
                if (op == OP_MOD) {
                    if (fits32(kk - 1)) alu_ri(&c, 4U, LSTK[d2], (int32_t)(kk - 1));
                    else { mov_ri(&c, R_AX, kk - 1); rr(&c, 0x21, R_AX, LSTK[d2]); }
                } else if (sh > 0U) lf_shift(&c, 7U, LSTK[d2], sh);
                st[d2].k = 2; st[d2].isbool = 0;
                break;
            }
            if (depth < 2 || depth > 3) goto fail;   /* dividend in r10 / r11, divisor in r11 / rcx */
            if (st[depth - 1].k == 0 && st[depth - 1].v >= 3 && st[depth - 1].v <= 0x7fffffffLL && !st[depth - 2].isbool) {
                /* a constant divisor: non-negative dividends take the reciprocal multiplication of the region JIT (imod_m / ifdiv_m), negative ones idiv */
                const int64_t kk = st[depth - 1].v;
                uint64_t mg;
                const int sh = jit_magic_of(kk, &mg);
                size_t js_at, jmp_at;
                int d2, X, rdv;
                depth--; d2 = depth - 1; X = LSTK[d2]; rdv = LSTK[d2 + 1];
                LF_MAT(d2);
                rr(&c, 0x85, X, X); lf_jcc(&c, 0x8); js_at = c.n; put32(&c, 0);   /* test x, x ; js slow */
                mov_ri(&c, R_AX, (int64_t)mg); lf_grp3(&c, 4U, X);                  /* mul x: rdx = high half */
                mov_rr(&c, R_AX, X); rr(&c, 0x29, R_DX, R_AX); lf_shift(&c, 5U, R_AX, 1U); rr(&c, 0x01, R_DX, R_AX);
                if (sh > 0) lf_shift(&c, 5U, R_AX, (unsigned)sh);                   /* rax = x // k */
                if (op == OP_FLOOR_DIV) mov_rr(&c, X, R_AX);
                else { put(&c, 0x48); put(&c, 0x69); put(&c, 0xc0); put32(&c, (int32_t)kk); rr(&c, 0x29, R_AX, X); }   /* x -= q * k */
                put(&c, 0xe9); jmp_at = c.n; put32(&c, 0);
                { int32_t rel = (int32_t)(c.n - (js_at + 4)); memcpy(c.b + js_at, &rel, 4); }
                mov_ri(&c, rdv, kk); mov_rr(&c, R_AX, X); put(&c, 0x48); put(&c, 0x99); lf_grp3(&c, 7U, rdv);   /* negative: idiv, then floor */
                rr(&c, 0x85, R_DX, R_DX);
                if (op == OP_MOD) {
                    put(&c, 0x74); put(&c, 3); rr(&c, 0x01, rdv, R_DX); mov_rr(&c, X, R_DX);
                } else {
                    put(&c, 0x74); put(&c, 7); alu_ri(&c, 5U, R_AX, 1); mov_rr(&c, X, R_AX);
                }
                { int32_t rel = (int32_t)(c.n - (jmp_at + 4)); memcpy(c.b + jmp_at, &rel, 4); }
                st[d2].k = 2; st[d2].isbool = 0;
                break;
            }
            b = st[--depth]; da = depth - 1;
            if (st[da].isbool || b.isbool) goto fail;
            rd = LSTK[da + 1]; rq = LSTK[da];
            if (b.k == 0) mov_ri(&c, rd, b.v); else if (b.k == 1) mov_rr(&c, rd, LLREG[b.v]);
            if (st[da].k == 0) mov_ri(&c, R_AX, st[da].v); else if (st[da].k == 1) mov_rr(&c, R_AX, LLREG[st[da].v]); else mov_rr(&c, R_AX, rq);
            rr(&c, 0x85, rd, rd); lf_jcc(&c, 0x4); LF_FIX(LF_REDO);            /* test rd, rd ; jz redo */
            alu_ri(&c, 7U, rd, -1); lf_jcc(&c, 0x4); LF_FIX(LF_REDO);          /* cmp rd, -1 ; je redo */
            put(&c, 0x48); put(&c, 0x99);                                       /* cqo */
            lf_grp3(&c, 7U, rd);                                                /* idiv rd: rax = quotient, rdx = remainder */
            rr(&c, 0x85, R_DX, R_DX); put(&c, 0x74); j1 = c.n; put(&c, 0);      /* test rdx, rdx ; jz done */
            if (op == OP_MOD) { mov_rr(&c, R_AX, R_DX); rr(&c, 0x31, rd, R_AX); }   /* rax = remainder ^ divisor: negative when the signs differ */
            else { rr(&c, 0x31, rd, R_DX); }
            put(&c, 0x79); j2 = c.n; put(&c, 0);                                /* jns done */
            if (op == OP_MOD) rr(&c, 0x01, rd, R_DX); else alu_ri(&c, 5U, R_AX, 1);   /* add rdx, rd  /  sub rax, 1 */
            c.b[j1] = (uint8_t)(c.n - (j1 + 1)); c.b[j2] = (uint8_t)(c.n - (j2 + 1));
            mov_rr(&c, rq, op == OP_MOD ? R_DX : R_AX);
            st[da].k = 2; st[da].isbool = 0;
            break;
        }
        case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE: {
            LE b, a;
            int da, ra, fuse;
            unsigned cc;
            if (depth < 2) goto fail;
            b = st[--depth]; da = depth - 1; a = st[da];
            if (a.isbool || b.isbool) goto fail;
            if (a.k == 1) ra = LLREG[a.v]; else { LF_MAT(da); ra = LSTK[da]; }
            if (b.k == 0 && fits32(b.v)) alu_ri(&c, 7U, ra, (int32_t)b.v);
            else {
                int rb;
                if (b.k == 1) rb = LLREG[b.v];
                else { if (b.k == 0) mov_ri(&c, LSTK[da + 1], b.v); rb = LSTK[da + 1]; }
                rr(&c, 0x39, rb, ra);
            }
            switch (op) {
            case OP_LT: cc = 0xcU; break; case OP_LE: cc = 0xeU; break; case OP_GT: cc = 0xfU; break;
            case OP_GE: cc = 0xdU; break; case OP_EQ: cc = 0x4U; break; default: cc = 0x5U; break;
            }
            fuse = pc + (uint32_t)len < n && (code[pc + (uint32_t)len] == OP_JUMP_IF_FALSE || code[pc + (uint32_t)len] == OP_JUMP_IF_TRUE) && !target[pc + (uint32_t)len];
            if (fuse) { st[da].k = 3; st[da].cc = cc; }
            else { setcc_movzx(&c, cc, LSTK[da]); st[da].k = 2; }
            st[da].isbool = 1;
            break;
        }
        case OP_JUMP_IF_FALSE: case OP_JUMP_IF_TRUE: {
            int32_t off = (int32_t)((uint32_t)code[pc + 1] | ((uint32_t)code[pc + 2] << 8) | ((uint32_t)code[pc + 3] << 16) | ((uint32_t)code[pc + 4] << 24));
            const uint32_t t = (uint32_t)((int64_t)pc + 5 + off);
            LE v;
            unsigned cc;   /* jump when the condition has this flag state */
            if (depth != 1 || !st[0].isbool) goto fail;
            v = st[--depth];
            if (v.k == 3) cc = op == OP_JUMP_IF_TRUE ? v.cc : (v.cc ^ 1U);
            else { rr(&c, 0x85, LSTK[0], LSTK[0]); cc = op == OP_JUMP_IF_TRUE ? 0x5U : 0x4U; }   /* test r, r: nonzero = true */
            if (off > 0) { lf_jcc(&c, cc); LF_FIX(t); }
            else {   /* a backward branch: spend one unit of the budget when taken */
                put(&c, 0x70U | (cc ^ 1U)); put(&c, 7 + 6 + 5);                        /* jncc over the three instructions below */
                LF_BACKTICK();
                put(&c, 0xe9); { int32_t rel = (int32_t)((int64_t)lab[t] - (int64_t)(c.n + 4)); put32(&c, rel); }
            }
            break;
        }
        case OP_JUMP: {
            int32_t off = (int32_t)((uint32_t)code[pc + 1] | ((uint32_t)code[pc + 2] << 8) | ((uint32_t)code[pc + 3] << 16) | ((uint32_t)code[pc + 4] << 24));
            const uint32_t t = (uint32_t)((int64_t)pc + 5 + off);
            if (depth != 0) goto fail;
            if (off > 0) { put(&c, 0xe9); LF_FIX(t); }
            else {
                if (t >= pc) goto fail;
                LF_BACKTICK();
                put(&c, 0xe9); { int32_t rel = (int32_t)((int64_t)lab[t] - (int64_t)(c.n + 4)); put32(&c, rel); }
            }
            reachable = 0;
            break;
        }
        case OP_RETURN: {
            LE r;
            int kind;
            if (depth != 1) goto fail;
            r = st[--depth];
            if (r.k == 3) goto fail;
            kind = r.isbool ? 1 : 0;
            if (ret_kind >= 0 && ret_kind != kind) goto fail;
            ret_kind = kind;
            if (r.k == 0) mov_ri(&c, R_AX, r.v); else if (r.k == 1) mov_rr(&c, R_AX, LLREG[r.v]); else mov_rr(&c, R_AX, LSTK[0]);
            put(&c, 0x31); put(&c, 0xd2);                                       /* xor edx, edx */
            put(&c, 0xe9); LF_FIX(LF_EPI);
            reachable = 0;
            break;
        }
        default: goto fail;
        }
        pc += (uint32_t)len;
    }
    if (!c.ok || ret_kind < 0) goto fail;
    redo_at = c.n;
    put(&c, 0xba); put32(&c, 1);                                                /* mov edx, 1 */
    epi_at = c.n;
    for (int i = nl - 1; i >= 3; i--) pop_r(&c, LLREG[i]);
    put(&c, 0xc3);
    if (!c.ok) goto fail;
    for (int i = 0; i < nfix; i++) {
        int64_t tgt;
        int32_t rel;
        if (fix[i].target_pc == LF_REDO) tgt = (int64_t)redo_at;
        else if (fix[i].target_pc == LF_EPI) tgt = (int64_t)epi_at;
        else {
            if (fix[i].target_pc >= n || !istart[fix[i].target_pc]) goto fail;
            tgt = (int64_t)lab[fix[i].target_pc];
        }
        rel = (int32_t)(tgt - (int64_t)(fix[i].at + 4));
        memcpy(c.b + fix[i].at, &rel, 4);
    }
    page = (size_t)sysconf(_SC_PAGESIZE);
    msize = ((c.n + page - 1) / page) * page;
    mem = (uint8_t *)mmap(NULL, msize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) { mem = NULL; goto fail; }
    memcpy(mem, c.b, c.n);
    if (mprotect(mem, msize, PROT_READ | PROT_EXEC) != 0) { (void)munmap(mem, msize); goto fail; }
    jl = (struct JitLeaf *)calloc(1, sizeof *jl);
    if (!jl) { (void)munmap(mem, msize); goto fail; }
    jl->mem = mem; jl->msize = msize; jl->fn = mem; jl->nparams = np; jl->is_bool = ret_kind;
    free(lab); free(istart); free(target); free(c.b);
    return jl;
#undef LF_FIX
#undef LF_MAT
#undef LF_BACKTICK
fail:
    free(lab); free(istart); free(target); free(c.b);
    return NULL;
}

struct JitLeaf *jit_leaf_compile(VM *vm, Proto *p) {
    struct JitLeaf *jl = leaf_compile_expr(vm, p);
    return jl != NULL ? jl : leaf_compile_loop(p);
}

void *jit_leaf_fn(const struct JitLeaf *jl) { return jl->fn; }
int jit_leaf_is_bool(const struct JitLeaf *jl) { return jl->is_bool; }
void jit_leaf_free(struct JitLeaf *jl) {
    if (!jl) return;
    if (jl->mem) (void)munmap(jl->mem, jl->msize);
    free(jl);
}

int jit_pure_is_bool(const Proto *p) { return p->pure->is_bool; }
void jit_pure_free(Proto *p) {
    JitPure *jp = p->pure;
    if (!jp) return;
    if (jp->mem) (void)munmap(jp->mem, jp->msize);
    free(jp);
    p->pure = NULL;
}

/* Run the call natively: args are the already-evaluated arguments (n == nparams).  1 = done (*out is the result, *left the budget
 * remaining); 0 = nothing happened, the interpreter does the call. */
int jit_pure_enter(VM *vm, Proto *p, const SpValue *args, uint64_t *left, int64_t *out) {
    JitPure *jp = p->pure;
    struct { uint64_t budget; int64_t result; uint64_t limit; } state;
    int64_t a[3] = {0, 0, 0};
    int r;
    if (jp->fails >= 8) return 0;
    for (int i = 0; i < jp->nparams; i++) {
        if (args[i].type != T_INT) return 0;
        a[i] = args[i].as.i;
    }
    for (int g = 0; g < jp->nfn; g++) {
        const int k = jp->slot[g];
        if (k >= 0 && (k >= (vm->prog ? vm->prog->nslots : 0) || vm->slots[k].type != T_FUNCTION || AS_FUNC(vm->slots[k])->proto != jp->fn[g])) return 0;
    }
    /* The interpreter's budget comes in chunks; a native run takes up to PURE_EXTRA more ticks (about a third of a second) from the
     * instruction bank, so deadlines and interrupts are still noticed, and a longer run is abandoned for the interpreter. */
    {
        uint64_t take = PURE_EXTRA, total, rem, used;
        if (vm->ibank != UINT64_MAX && vm->ibank < take) take = vm->ibank;
        total = *left > UINT64_MAX - take ? UINT64_MAX : *left + take;
        state.budget = total;
        state.result = 0;
        {   /* the interpreter allows max_frames nested calls: never let the native recursion go deeper (it would then succeed where the
             * interpreter reports the limit); a frame is at least 8 * (parameters + 1) bytes */
            int64_t room = (int64_t)vm->max_frames - (int64_t)vm->nframes - 2;
            if (room < 1) return 0;
            state.limit = (uint64_t)room * jp->fmin;
            if (state.limit > PURE_MAX_RECURSION_BYTES) state.limit = PURE_MAX_RECURSION_BYTES;
        }
        r = jp->stub(a[0], a[1], a[2], &state.budget);
        if (r != 1) {
            if (r == 0) jp->fails++;
            return 0;
        }
        rem = state.budget;
        used = total - rem;
        if (used <= *left) *left -= used;
        else {
            uint64_t over = used - *left;
            *left = 0;
            if (vm->ibank != UINT64_MAX) vm->ibank -= over < vm->ibank ? over : vm->ibank;
        }
        *out = state.result;
    }
    return 1;
}

#elif !SP_JIT_A64

JitPure *jit_pure_compile(VM *vm, Proto *p) { (void)vm; (void)p; return NULL; }
struct JitLeaf *jit_leaf_compile(VM *vm, Proto *p) { (void)vm; (void)p; return NULL; }
void *jit_leaf_fn(const struct JitLeaf *jl) { (void)jl; return NULL; }
int jit_leaf_is_bool(const struct JitLeaf *jl) { (void)jl; return 0; }
void jit_leaf_free(struct JitLeaf *jl) { (void)jl; }
int jit_pure_is_bool(const Proto *p) { (void)p; return 0; }
void jit_pure_free(Proto *p) { (void)p; }
int jit_pure_enter(VM *vm, Proto *p, const SpValue *args, uint64_t *left, int64_t *out) { (void)vm; (void)p; (void)args; (void)left; (void)out; return 0; }

#endif
