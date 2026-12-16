/* lpcc_ir.inc -- function-level IR (see lpcc/IR_PLAN.md). Stage S1: data structures and the subset checker.
 * The IR path is not wired into code generation yet: LPCC_IR_STAT=1 only reports how many functions fit the phase-1 subset. */

enum { IR_CONST, IR_MOV, IR_ADD, IR_SUB, IR_MUL, IR_AND, IR_OR, IR_XOR, IR_SHL, IR_SHR, IR_SAR, IR_DIV, IR_MOD,
       IR_NEG, IR_NOT, IR_SEXT, IR_ZEXT, IR_TRUNC, IR_SETCC, IR_CJMP, IR_JMP, IR_LABEL, IR_LOAD, IR_STORE, IR_LEA,
       IR_ADDR_SLOT, IR_ADDR_SYM, IR_CALL, IR_RET, IR_PARAM };
typedef struct { int base, idx, sc; i64 disp; int slot; Id *sym; } IrMem;     /* base/idx: vreg or -1; slot: frame slot or -1 */
typedef struct {
    u8 op, w, cc, sg;               /* w = 32 or 64, sg = signed */
    int d, a, b, lab, nargs, *args; /* vregs; lab = label number */
    i64 imm;
    IrMem m;
    Id *sym;
} IrIns;
typedef struct { IrIns *a; int n, cap; int nv; } IrFn;

static int ir_stat_ok, ir_stat_all;

/* A function body is accepted when it uses only integer/pointer scalars, arrays, calls, and the usual statements. */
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
