/* AArch64 atom layer of the TraceJIT (included by jit_trace.c in place of the x86-64 stencil atoms).
 *
 * The trace lowering in jit_trace.c speaks x86-64: register numbers 0..15, x86 opcodes (add 0x01, sub 0x29, ...), jcc / setcc condition
 * codes, and r10 / r11 / r12 / r13 as scratch / budget / frame / budget-pointer. This layer keeps that vocabulary and translates it:
 *
 *   x86 reg   0  1  2  3  5  6  7  8  9  10  11  12  13  14  15        xmm n  ->  d(n)  (xmm0 / xmm1 scratch)
 *   AArch64   x0 x1 x2 x3 x5 x6 x7 x8 x9 x10 x11 x19 x20 x14 x15       x16 / x17 are private scratch of this layer
 *   r10 = scratch,  r11 = the loop budget counter,  r12 (x19) = the frame (locals at +16 * n),  r13 (x20) = &vm->ileft
 *
 * Flags: a64 `cmp` after a float compare and the overflow of `imul` do not set the x86 flags the lowering tests, so the layer remembers what
 * the last flag-setting instruction was (fl_fp / fl_ovf) and translates the following jcc / setcc accordingly. Atoms not written yet fail
 * the trace (the stubs at the end): the region JIT / interpreter runs the loop instead. */
/* stencil ids the shared lowering names directly: no AArch64 stencil exists yet, every use fails the trace */
enum { ST_tr_fcall1 = -1, ST_tr_div_save = -2, ST_tr_div_restore = -3, ST_tr_idiv_core = -4, ST_tr_imod_core = -5, ST_tr_idiv_magic = -6, ST_tr_imod_magic = -7 };
#define TA64_HAVE_ta_stencil 1   /* not used: atoms are emitted directly */
static int ta64_e(TraceAsm *a, uint32_t w);
static int ta64_movi(TraceAsm *a, unsigned r, uint64_t u);
static int ta64_divcore(TraceAsm *a, int mod);
static int ta_stencil(TraceAsm *a, int sid, const TracePatch *patch) {
    if ((sid == ST_tr_idiv_magic || sid == ST_tr_imod_magic) && patch) {   /* a constant divisor: sdiv is as good as the reciprocal here */
        return ta64_movi(a, 10U, (uint64_t)(int64_t)patch->h[0]) && ta64_divcore(a, sid == ST_tr_imod_magic);
    }
    a->failed = 1;
    return 0;
}
static int ta_plain(TraceAsm *a, int sid) {
    switch (sid) {
    case ST_tr_div_save: return ta64_e(a, 0xA9000BE0u | (2U << 10));                 /* stp x0, x2, [sp] */
    case ST_tr_div_restore: return ta64_e(a, 0xA9400BE0u | (2U << 10));              /* ldp x0, x2, [sp] */
    case ST_tr_idiv_core: return ta64_divcore(a, 0);
    case ST_tr_imod_core: return ta64_divcore(a, 1);
    case ST_tr_fcall1: {   /* d0 = (*x10)(d0): the pool registers and d2..d7 survive */
        static const unsigned sv[12] = {0, 1, 2, 3, 5, 6, 7, 8, 9, 11, 14, 15};
        if (!ta64_e(a, 0xD10243FFu)) return 0;
        for (unsigned i = 0; i < 12U; i += 2U)
            if (!ta64_e(a, 0xA9000000u | (i << 15) | (sv[i + 1] << 10) | (31U << 5) | sv[i])) return 0;
        for (unsigned i = 2; i < 8U; i += 2U)
            if (!ta64_e(a, 0x6D000000u | (((96U + (i - 2U) * 8U) / 8U) << 15) | ((i + 1U) << 10) | (31U << 5) | i)) return 0;
        if (!ta64_e(a, 0xD63F0140u)) return 0;                                  /* blr x10 */
        for (unsigned i = 0; i < 12U; i += 2U)
            if (!ta64_e(a, 0xA9400000u | (i << 15) | (sv[i + 1] << 10) | (31U << 5) | sv[i])) return 0;
        for (unsigned i = 2; i < 8U; i += 2U)
            if (!ta64_e(a, 0x6D400000u | (((96U + (i - 2U) * 8U) / 8U) << 15) | ((i + 1U) << 10) | (31U << 5) | i)) return 0;
        return ta64_e(a, 0x910243FFu);
    }
    default: a->failed = 1; return 0;
    }
}
#define TA64_HAVE_ta_plain 1

static const uint8_t TA64_X[16] = {0, 1, 2, 3, 31, 5, 6, 7, 8, 9, 10, 11, 19, 20, 14, 15};
#define R64(r) ((unsigned)TA64_X[(r) & 15U])
#define TA64_FR 19U   /* r12: the frame */
#define TA64_BP 20U   /* r13: the budget pointer */
#define S0 16U
#define S1 17U
enum { C_EQ = 0, C_NE = 1, C_HS = 2, C_LO = 3, C_MI = 4, C_PL = 5, C_VS = 6, C_VC = 7, C_HI = 8, C_LS = 9, C_GE = 10, C_LT = 11, C_GT = 12, C_LE = 13 };

static int ta64_e(TraceAsm *a, uint32_t w) {
    if (a->failed || a->len + 4U > sizeof a->bytes) { a->failed = 1; return 0; }
    memcpy(a->bytes + a->len, &w, 4U);
    a->len += 4U;
    a->fl_ovf = 0;
    a->fl_fp = 0;
    return 1;
}
static int ta64_movi(TraceAsm *a, unsigned r, uint64_t u) {
    int first = 1;
    for (unsigned h = 0; h < 4U; h++) {
        const uint32_t part = (uint32_t)((u >> (16U * h)) & 0xffffU);
        if (part == 0U && !(h == 3U && first)) continue;
        if (first) { if (!ta64_e(a, 0xD2800000u | (h << 21) | (part << 5) | r)) return 0; first = 0; }
        else if (!ta64_e(a, 0xF2800000u | (h << 21) | (part << 5) | r)) return 0;
    }
    return first ? ta64_e(a, 0xD2800000u | r) : 1;
}
/* memory access: k 0 ldr x, 1 str x, 2 ldrb w, 3 ldr d, 4 str d; base register is an AArch64 number */
static int ta64_mem(TraceAsm *a, int k, unsigned rt, unsigned base, int64_t off) {
    static const uint32_t sc[5] = {0xF9400000u, 0xF9000000u, 0x39400000u, 0xFD400000u, 0xFD000000u};
    static const uint32_t rg[5] = {0xF8606800u, 0xF8206800u, 0x38606800u, 0xFC606800u, 0xFC206800u};
    const int sh = (k == 2) ? 0 : 3;
    if (off >= 0 && (off & ((1 << sh) - 1)) == 0 && (off >> sh) < 4096) return ta64_e(a, sc[k] | ((uint32_t)(off >> sh) << 10) | (base << 5) | rt);
    if (!ta64_movi(a, S1, (uint64_t)off)) return 0;
    return ta64_e(a, rg[k] | (S1 << 16) | (base << 5) | rt);
}
static int ta64_br(TraceAsm *a, unsigned kind, unsigned cond, unsigned label) {   /* kind 1: b, 2: b.cond */
    if (a->nfix >= sizeof a->fix / sizeof a->fix[0] || label >= sizeof a->labels / sizeof a->labels[0]) { a->failed = 1; return 0; }
    a->fix[a->nfix].disp = a->len;
    a->fix[a->nfix].label = label;
    a->fix[a->nfix].addend = 0;
    a->fix[a->nfix].kind = (uint8_t)kind;
    a->nfix++;
    return ta64_e(a, kind == 1U ? 0x14000000u : (0x54000000u | cond));
}
static int ta_jmp(TraceAsm *a, unsigned label) { return ta64_br(a, 1U, 0U, label); }
/* translate an x86 jcc/setcc condition nibble according to the last flag-setting instruction; -1 = not translatable */
static int ta64_cc(const TraceAsm *a, unsigned n) {
    if (n == 0U) return a->fl_ovf ? C_NE : C_VS;
    if (n == 1U) return a->fl_ovf ? C_EQ : C_VC;
    if (a->fl_fp) {
        switch (n) {
        case 2: return C_LT; case 3: return C_GE; case 4: return C_EQ; case 5: return C_NE;
        case 6: return C_LE; case 7: return C_GT; case 10: return C_VS; case 11: return C_VC;
        default: return -1;
        }
    }
    switch (n) {
    case 2: return C_LO; case 3: return C_HS; case 4: return C_EQ; case 5: return C_NE; case 6: return C_LS; case 7: return C_HI;
    case 8: return C_MI; case 9: return C_PL; case 12: return C_LT; case 13: return C_GE; case 14: return C_LE; case 15: return C_GT;
    default: return -1;
    }
}
static int ta_jcc(TraceAsm *a, uint8_t cc, unsigned label) {
    const int c = ta64_cc(a, cc & 15U);
    if (c < 0) { a->failed = 1; return 0; }
    return ta64_br(a, 2U, (unsigned)c, label);
}
static int ta_resolve(TraceAsm *a) {
    if (a->failed) return 0;
    for (size_t i = 0U; i < a->nfix; i++) {
        const unsigned label = a->fix[i].label;
        uint32_t w;
        int64_t rel;
        if (label >= sizeof a->labels / sizeof a->labels[0] || !a->label_set[label]) return 0;
        rel = ((int64_t)a->labels[label] - (int64_t)a->fix[i].disp) / 4;
        memcpy(&w, a->bytes + a->fix[i].disp, 4U);
        if (a->fix[i].kind == 1U) {
            if (rel < -(1 << 25) || rel >= (1 << 25)) return 0;
            w |= (uint32_t)rel & 0x3ffffffU;
        } else {
            if (rel < -(1 << 18) || rel >= (1 << 18)) return 0;
            w |= ((uint32_t)rel & 0x7ffffU) << 5;
        }
        memcpy(a->bytes + a->fix[i].disp, &w, 4U);
    }
    return 1;
}
#define TA64_HAVE_ta_jmp 1
#define TA64_HAVE_ta_jcc 1
#define TA64_HAVE_ta_resolve 1

/* ---- floating point (xmm n = d(n)) ---- */
static int ta_sse_rr(TraceAsm *a, uint8_t prefix, uint8_t op, uint8_t reg, uint8_t rm, int w) {
    const unsigned d = reg & 31U, m = rm & 31U;
    (void)w;
    switch (op) {
    case 0x28: return ta64_e(a, 0x1E604000u | (m << 5) | d);                        /* movapd: fmov d, d */
    case 0x6e: return ta64_e(a, 0x9E670000u | (R64(rm) << 5) | d);                  /* movq xmm, r64: fmov d, x */
    case 0x7e: return ta64_e(a, 0x9E660000u | (d << 5) | R64(rm));                  /* movq r64, xmm: fmov x, d */
    case 0x2e: if (!ta64_e(a, 0x1E602000u | (m << 16) | (d << 5))) return 0; a->fl_fp = 1; return 1;   /* ucomisd: fcmp */
    case 0x58: return ta64_e(a, 0x1E602800u | (m << 16) | (d << 5) | d);            /* fadd */
    case 0x5c: return ta64_e(a, 0x1E603800u | (m << 16) | (d << 5) | d);            /* fsub */
    case 0x59: return ta64_e(a, 0x1E600800u | (m << 16) | (d << 5) | d);            /* fmul */
    case 0x5e: return ta64_e(a, 0x1E601800u | (m << 16) | (d << 5) | d);            /* fdiv */
    case 0x51: return ta64_e(a, 0x1E61C000u | (m << 5) | d);                        /* sqrtsd: fsqrt d, m */
    case 0x57: case 0xef: return ta64_e(a, 0x2E201C00u | (m << 16) | (d << 5) | d); /* xorpd / pxor: eor v.16b */
    case 0x54: return ta64_e(a, 0x0E201C00u | (m << 16) | (d << 5) | d);            /* andpd */
    case 0x2c: if (prefix == 0xf2U) return ta64_e(a, 0x9E780000u | (m << 5) | R64(reg)); break;   /* cvttsd2si: fcvtzs x, d */
    case 0x2a: if (prefix == 0xf2U) return ta64_e(a, 0x9E620000u | (R64(rm) << 5) | d); break;   /* cvtsi2sd: scvtf d, x */
    default: break;
    }
    a->failed = 1;
    return 0;
}
static int ta_sse_loc(TraceAsm *a, uint8_t op, uint8_t x, uint32_t local) {
    return ta64_mem(a, op == 0x10U ? 3 : 4, x & 31U, TA64_FR, (int64_t)local * 16 + 8);
}
static int ta_sse_r10(TraceAsm *a, uint8_t op, uint8_t x) { return ta64_mem(a, op == 0x10U ? 3 : 4, x & 31U, 10U, 8); }
static int ta_sse_base(TraceAsm *a, uint8_t op, uint8_t x, uint8_t base, uint32_t disp) {
    return ta64_mem(a, op == 0x10U ? 3 : 4, x & 31U, R64(base), disp);
}
#define TA64_HAVE_ta_sse_rr 1
#define TA64_HAVE_ta_sse_loc 1
#define TA64_HAVE_ta_sse_r10 1
#define TA64_HAVE_ta_sse_base 1
static int ta_fdiv_zero_guard(TraceAsm *a) {   /* xmm1 == 0.0 (not NaN) leaves for the interpreter */
    return ta64_e(a, 0x1E602008u | (1U << 5)) && ta64_e(a, 0x54000000u | (2U << 5) | C_VS) && ta64_br(a, 2U, C_EQ, TA_DEOPT);
}
#define TA64_HAVE_ta_fdiv_zero_guard 1
static int ta_fcmp_ne_guard(TraceAsm *a, unsigned target) {   /* after fcmp: unordered falls through, equal leaves */
    return ta64_e(a, 0x54000000u | (2U << 5) | C_VS) && ta64_br(a, 2U, C_EQ, target);
}
#define TA64_HAVE_ta_fcmp_ne_guard 1

/* ---- frame slots ---- */
static int ta_local_type_guard(TraceAsm *a, uint32_t local, uint8_t expected_type) {
    return ta64_mem(a, 2, S0, TA64_FR, (int64_t)local * 16) && ta64_e(a, 0x7100001Fu | ((uint32_t)expected_type << 10) | (S0 << 5)) &&
           ta64_br(a, 2U, C_NE, TA_MISS);
}
static int ta_local_load_reg(TraceAsm *a, uint32_t local, uint8_t dst) {
    if (ta_isx(dst)) return ta_sse_loc(a, 0x10U, (uint8_t)(dst - TA_XBASE), local);
    return ta64_mem(a, 0, R64(dst), TA64_FR, (int64_t)local * 16 + 8);
}
static int ta_local_store_reg(TraceAsm *a, uint32_t local, uint8_t src) {
    if (ta_isx(src)) return ta_sse_loc(a, 0x11U, (uint8_t)(src - TA_XBASE), local);
    return ta64_mem(a, 1, R64(src), TA64_FR, (int64_t)local * 16 + 8);
}
#define TA64_HAVE_ta_local_type_guard 1
#define TA64_HAVE_ta_local_load_reg 1
#define TA64_HAVE_ta_local_store_reg 1

/* ---- integer registers ---- */
static int ta_reg_mov(TraceAsm *a, uint8_t dst, uint8_t src) {
    if (dst == src) return 1;
    if (ta_isx(dst) && ta_isx(src)) return ta_sse_rr(a, 0x66U, 0x28U, (uint8_t)(dst - TA_XBASE), (uint8_t)(src - TA_XBASE), 0);
    if (ta_isx(dst)) return ta_sse_rr(a, 0x66U, 0x6eU, (uint8_t)(dst - TA_XBASE), src, 1);
    if (ta_isx(src)) return ta_sse_rr(a, 0x66U, 0x7eU, (uint8_t)(src - TA_XBASE), dst, 1);
    return ta64_e(a, 0xAA0003E0u | (R64(src) << 16) | R64(dst));
}
static int ta_mov32(TraceAsm *a, uint8_t dst, uint8_t src) { return ta64_e(a, 0x2A0003E0u | (R64(src) << 16) | R64(dst)); }
static int ta_movs32(TraceAsm *a, uint8_t dst, uint8_t src) { return ta64_e(a, 0x93407C00u | (R64(src) << 5) | R64(dst)); }   /* sxtw */
static int ta_reg_imm(TraceAsm *a, uint8_t dst, uint64_t value) { return ta64_movi(a, R64(dst), value); }
static int ta64_alu(TraceAsm *a, unsigned op, unsigned d, unsigned n, unsigned m) {   /* op: x86 opcode */
    uint32_t base;
    switch (op) {
    case 0x01: case 0x03: base = 0xAB000000u; break;           /* adds */
    case 0x29: case 0x2b: base = 0xEB000000u; break;           /* subs */
    case 0x39: case 0x3b: base = 0xEB000000u; d = 31U; break;  /* cmp */
    case 0x21: case 0x23: base = 0xEA000000u; break;           /* ands */
    case 0x09: case 0x0b: base = 0xAA000000u; break;           /* orr */
    case 0x31: case 0x33: base = 0xCA000000u; break;           /* eor */
    default: a->failed = 1; return 0;
    }
    return ta64_e(a, base | (m << 16) | (n << 5) | d);
}
static int ta_reg_binop(TraceAsm *a, uint8_t dst, uint8_t src, uint8_t opcode) {
    if (dst >= 16U || src >= 16U) { a->failed = 1; return 0; }
    return ta64_alu(a, opcode, R64(dst), R64(dst), R64(src));
}
/* d = n * m with the x86 overflow semantics: the following jo / jno is translated to ne / eq (fl_ovf) */
static int ta64_mul_ovf(TraceAsm *a, unsigned d, unsigned n, unsigned m) {
    if (!ta64_e(a, 0x9B407C00u | (m << 16) | (n << 5) | S0) ||           /* smulh x16, n, m */
        !ta64_e(a, 0x9B007C00u | (m << 16) | (n << 5) | d) ||            /* mul d, n, m */
        !ta64_e(a, 0xEB800000u | (d << 16) | (63U << 10) | (S0 << 5) | 31U)) return 0;   /* cmp x16, d, asr #63 */
    a->fl_ovf = 1;
    return 1;
}
static int ta_reg_imul(TraceAsm *a, uint8_t dst, uint8_t src) { return ta64_mul_ovf(a, R64(dst), R64(dst), R64(src)); }
static int ta_imul_imm(TraceAsm *a, uint8_t dst, uint8_t src, int32_t imm) {
    return ta64_movi(a, S1, (uint64_t)(int64_t)imm) && ta64_mul_ovf(a, R64(dst), R64(src), S1);
}
static int ta_imul_mem(TraceAsm *a, uint8_t reg, uint32_t slot) {
    return ta64_mem(a, 0, S1, TA64_FR, (int64_t)slot * 16 + 8) && ta64_mul_ovf(a, R64(reg), R64(reg), S1);
}
static int ta_alu_mem(TraceAsm *a, uint8_t reg, uint8_t opcode, uint32_t slot) {
    return ta64_mem(a, 0, S1, TA64_FR, (int64_t)slot * 16 + 8) && ta64_alu(a, opcode, R64(reg), R64(reg), S1);
}
static int ta_reg_neg(TraceAsm *a, uint8_t dst) { return ta64_e(a, 0xEB0003E0u | (R64(dst) << 16) | R64(dst)); }   /* negs */
static int ta_reg_cmp(TraceAsm *a, uint8_t left, uint8_t right) { return ta64_alu(a, 0x39U, 31U, R64(left), R64(right)); }
static int ta_reg_test(TraceAsm *a, uint8_t reg) { return ta64_e(a, 0xEA00001Fu | (R64(reg) << 16) | (R64(reg) << 5)); }
static int ta_reg_setcc(TraceAsm *a, uint8_t dst, uint8_t cc) {
    const int c = ta64_cc(a, cc & 15U);
    if (c < 0) { a->failed = 1; return 0; }
    return ta64_e(a, 0x9A9F07E0u | (((unsigned)c ^ 1U) << 12) | R64(dst));
}
static int ta_cmov10(TraceAsm *a, uint8_t src, uint8_t cc) {   /* csel r10, src, r10, cc */
    const int c = ta64_cc(a, cc & 15U);
    if (c < 0) { a->failed = 1; return 0; }
    return ta64_e(a, 0x9A800000u | (R64(10U) << 16) | ((unsigned)c << 12) | (R64(src) << 5) | R64(10U));
}
static int ta_cmp_mem_imm(TraceAsm *a, uint32_t slot, int32_t imm) {
    return ta64_mem(a, 0, S0, TA64_FR, (int64_t)slot * 16 + 8) && ta64_movi(a, S1, (uint64_t)(int64_t)imm) && ta64_alu(a, 0x39U, 31U, S0, S1);
}
/* reg (ext 0 add, 5 sub, 7 cmp, 4 and, 1 or, 6 xor) imm */
static int ta_alu_imm(TraceAsm *a, uint8_t reg, uint8_t ext, int32_t imm) {
    const unsigned r = R64(reg);
    if (ext == 0U || ext == 5U || ext == 7U) {
        const int64_t av = ext == 5U ? -(int64_t)imm : (int64_t)imm;   /* add av  (cmp imm is r - imm: sub imm) */
        const unsigned d = ext == 7U ? 31U : r;
        int64_t k = ext == 7U ? -(int64_t)imm : av;                    /* the amount added */
        if (k < 0 ? -k < 4096 : k < 4096)
            return ta64_e(a, (k >= 0 ? 0xB1000000u : 0xF1000000u) | ((uint32_t)(k >= 0 ? k : -k) << 10) | (r << 5) | d);
        if (!ta64_movi(a, S1, (uint64_t)(int64_t)imm)) return 0;
        return ta64_alu(a, ext == 0U ? 0x01U : ext == 5U ? 0x29U : 0x39U, r, r, S1);
    }
    if (ext == 3U && imm == 0 && a->fl_fp)   /* sbb r, 0 after a float compare: CF = (below) */
        return ta64_e(a, 0x9A9F07E0u | ((C_LT ^ 1U) << 12) | S0) && ta64_e(a, 0xCB000000u | (S0 << 16) | (r << 5) | r);
    if (!ta64_movi(a, S1, (uint64_t)(int64_t)imm)) return 0;
    return ta64_alu(a, ext == 4U ? 0x21U : ext == 1U ? 0x09U : 0x31U, r, r, S1);
}
static int ta_lea_imm(TraceAsm *a, uint8_t dst, uint8_t ra, int32_t imm) {   /* no flags */
    const int64_t v = imm < 0 ? -(int64_t)imm : imm;
    if (v < 4096) return ta64_e(a, (imm < 0 ? 0xD1000000u : 0x91000000u) | ((uint32_t)v << 10) | (R64(ra) << 5) | R64(dst));
    return ta64_movi(a, S1, (uint64_t)(int64_t)imm) && ta64_e(a, 0x8B000000u | (S1 << 16) | (R64(ra) << 5) | R64(dst));
}
static int ta_shift_imm(TraceAsm *a, uint8_t reg, uint8_t ext, uint8_t count) {
    const unsigned r = R64(reg), s = count & 63U;
    if (s == 0U) return 1;
    if (ext == 4U) return ta64_e(a, 0xD3400000u | (((64U - s) & 63U) << 16) | ((63U - s) << 10) | (r << 5) | r);   /* lsl */
    if (ext == 7U) return ta64_e(a, 0x9340FC00u | (s << 16) | (r << 5) | r);                                          /* asr */
    if (ext == 5U) return ta64_e(a, 0xD340FC00u | (s << 16) | (r << 5) | r);                                          /* lsr */
    a->failed = 1;
    return 0;
}
static int ta_ror32_imm(TraceAsm *a, uint8_t reg, uint8_t count) {
    const unsigned r = R64(reg);
    return ta64_e(a, 0x13800000u | (r << 16) | ((unsigned)(count & 31U) << 10) | (r << 5) | r);   /* ror w, w, #count (zero-extends) */
}
#define TA64_HAVE_ta_reg_mov 1
#define TA64_HAVE_ta_mov32 1
#define TA64_HAVE_ta_reg_imm 1
#define TA64_HAVE_ta_reg_binop 1
#define TA64_HAVE_ta_reg_imul 1
#define TA64_HAVE_ta_imul_imm 1
#define TA64_HAVE_ta_imul_mem 1
#define TA64_HAVE_ta_alu_mem 1
#define TA64_HAVE_ta_reg_neg 1
#define TA64_HAVE_ta_reg_cmp 1
#define TA64_HAVE_ta_reg_test 1
#define TA64_HAVE_ta_reg_setcc 1
#define TA64_HAVE_ta_cmp_mem_imm 1
#define TA64_HAVE_ta_alu_imm 1
#define TA64_HAVE_ta_shift_imm 1
#define TA64_HAVE_ta_ror32_imm 1

/* ---- budget, prologue, exits ---- */
static int ta_load_budget(TraceAsm *a) { return ta64_mem(a, 0, 11U, TA64_BP, 0); }
static int ta_store_budget(TraceAsm *a) { return ta64_mem(a, 1, 11U, TA64_BP, 0); }
static int ta_dec_budget(TraceAsm *a) { return ta64_e(a, 0xF1000400u | (11U << 5) | 11U); }   /* subs x11, x11, #1 */
#define TA64_HAVE_ta_load_budget 1
#define TA64_HAVE_ta_store_budget 1
/* frame: stp x29,x30,[sp,-96]!; stp x19,x20,[sp,16]; mov x19,x0 (frame); mov x20,x1 (&vm->ileft); sub sp,sp,16 */
static int ta_emit_prologue(TraceAsm *a, size_t frame_size) {
    return frame_size == 16U && ta64_e(a, 0xA9BA7BFDu) && ta64_e(a, 0xA90153F3u) && ta64_e(a, 0xAA0003E0u | (0U << 16) | TA64_FR) &&
           ta64_e(a, 0xAA0003E0u | (1U << 16) | TA64_BP) && ta64_e(a, 0xD10043FFu);
}
/* the unwinding half shared by the epilogue and the tail links */
static int ta64_unwind(TraceAsm *a) {
    return ta64_e(a, 0x910043FFu) &&           /* add sp, sp, #16 */
           ta64_e(a, 0xA94153F3u) &&           /* ldp x19, x20, [sp, #16] */
           ta64_e(a, 0xA8C67BFDu);             /* ldp x29, x30, [sp], #96 */
}
static int ta_emit_epilogue(TraceAsm *a, size_t frame_size) {
    return frame_size == 16U && ta_label(a, TA_EPILOGUE) && ta64_unwind(a) && ta64_e(a, 0xD65F03C0u);
}
static int ta_return(TraceAsm *a, uint32_t token) {
    return ta64_movi(a, 0U, token) && ta64_br(a, 1U, 0U, TA_EPILOGUE);
}
static int ta64_touch(TraceAsm *a, TraceRuntimeCells *runtime) {   /* x10 = the cells; the LRU clock ticks and stamps the trace */
    return ta64_movi(a, 10U, (uint64_t)(uintptr_t)runtime) && ta64_mem(a, 0, S1, 10U, 16) && ta64_mem(a, 0, S0, S1, 0) &&
           ta64_e(a, 0x91000400u | (S0 << 5) | S0) && ta64_mem(a, 1, S0, S1, 0) && ta64_mem(a, 1, S0, 10U, 8);
}
static int ta_trace_touch(TraceAsm *a, TraceRuntimeCells *runtime) { return ta64_touch(a, runtime); }
/* tail-jump to the entry in x10 with the trace's arguments */
static int ta64_tail(TraceAsm *a) {
    return ta64_e(a, 0xAA0003E0u | (TA64_FR << 16) | 0U) && ta64_e(a, 0xAA0003E0u | (TA64_BP << 16) | 1U) && ta64_unwind(a) &&
           ta64_e(a, 0xD61F0000u | (10U << 5));
}
static int ta_trace_exit(TraceAsm *a, uint32_t token, TraceRuntimeCells *runtime) {
    if (!ta64_touch(a, runtime) || !ta64_mem(a, 0, 10U, 10U, 0)) return 0;
    if (!ta64_e(a, 0xB4000000u | (7U << 5) | 10U)) return 0;   /* cbz x10, +8 instructions (over ta64_tail) */
    if (!ta64_tail(a)) return 0;
    return ta_return(a, token);
}
static int ta_deopt_link(TraceAsm *a, TraceRuntimeCells *runtime) {
    const int64_t hops = (int64_t)offsetof(VM, trace_hops) - (int64_t)offsetof(VM, ileft);
    /* x10 = runtime->deopt_entry; none, or no hops left: fall through to the ordinary deopt return */
    if (!ta64_movi(a, 10U, (uint64_t)(uintptr_t)runtime) || !ta64_mem(a, 0, 10U, 10U, 24)) return 0;
    const size_t at0 = a->len;
    if (!ta64_e(a, 0xB4000000u | 10U)) return 0;                      /* cbz x10, end */
    if (!ta64_mem(a, 0, S0, TA64_BP, hops)) return 0;
    const size_t at1 = a->len;
    if (!ta64_e(a, 0xB4000000u | S0)) return 0;                       /* cbz x16, end */
    if (!ta64_e(a, 0xD1000400u | (S0 << 5) | S0) || !ta64_mem(a, 1, S0, TA64_BP, hops)) return 0;
    if (!ta64_tail(a)) return 0;
    for (size_t k = 0; k < 2; k++) {
        const size_t at = k ? at1 : at0;
        uint32_t w;
        const uint32_t rel = (uint32_t)((a->len - at) / 4U);
        memcpy(&w, a->bytes + at, 4U);
        w |= (rel & 0x7ffffU) << 5;
        memcpy(a->bytes + at, &w, 4U);
    }
    return 1;
}
#define TA64_HAVE_ta_emit_prologue 1
#define TA64_HAVE_ta_emit_epilogue 1
#define TA64_HAVE_ta_return 1
#define TA64_HAVE_ta_trace_touch 1
#define TA64_HAVE_ta_trace_exit 1
#define TA64_HAVE_ta_deopt_link 1

/* `if cond: a[i] = v` merged into the trace: the store code is jumped over when the predicate register is zero */
static int ta_skip_if_zero(TraceAsm *a, uint8_t pred, size_t *at) {
    if (pred >= 16U || !ta_reg_test(a, pred)) return 0;
    *at = a->len;
    return ta64_e(a, 0x54000000u | C_EQ);
}
static void ta_skip_here(TraceAsm *a, size_t at) {
    uint32_t w;
    const uint32_t rel = (uint32_t)((a->len - at) / 4U);
    memcpy(&w, a->bytes + at, 4U);
    w |= (rel & 0x7ffffU) << 5;
    memcpy(a->bytes + at, &w, 4U);
}

/* ---- integer floor division / modulo: dividend in x0 (rax), divisor in x10; the result goes to x10 ---- */
static int ta64_divcore(TraceAsm *a, int mod) {
    return ta64_e(a, 0x9AC00C00u | (10U << 16) | (0U << 5) | 16U) &&                      /* sdiv x16, x0, x10 */
           ta64_e(a, 0x9B008000u | (10U << 16) | (0U << 10) | (16U << 5) | 17U) &&      /* msub x17, x16, x10, x0: the truncated remainder */
           ta64_e(a, 0xB4000000u | (5U << 5) | 17U) &&                                  /* cbz x17, done */
           ta64_e(a, 0xCA000000u | (10U << 16) | (17U << 5) | 0U) &&                    /* eor x0, x17, x10 */
           ta64_e(a, 0xB6F80000u | (3U << 5)) &&                                        /* tbz x0, #63, done: same sign */
           ta64_e(a, 0xD1000400u | (16U << 5) | 16U) &&                                 /* floor: q -= 1 */
           ta64_e(a, 0x8B000000u | (10U << 16) | (17U << 5) | 17U) &&                   /* r += divisor */
           ta64_e(a, 0xAA0003E0u | ((mod ? 17U : 16U) << 16) | 10U);                    /* mov x10, q / r */
}
static int ta_div_guard(TraceAsm *a) {   /* r10 = divisor: 0 and -1 leave (the interpreter raises / handles INT64_MIN / -1) */
    return ta64_e(a, 0xF100001Fu | (10U << 5)) && ta64_br(a, 2U, C_EQ, TA_DEOPT) &&
           ta64_e(a, 0xB100041Fu | (10U << 5)) && ta64_br(a, 2U, C_EQ, TA_DEOPT);        /* cmp x10, #0 ; cmn x10, #1 */
}
#define TA64_HAVE_ta_div_guard 1

/* ---- arrays: ra = the array object, items are 16-byte (tag + payload) or packed 8-byte ---- */
static int ta_ab_bounds(TraceAsm *a, uint8_t ra, uint8_t rb) {   /* flags of rb - len, unsigned (a negative index fails too) */
    return ta64_mem(a, 0, S0, R64(ra), L_SARRAY_LEN) && ta64_alu(a, 0x39U, 31U, R64(rb), S0);
}
static int ta_ab_addr(TraceAsm *a, uint8_t ra, uint8_t rb) {   /* r10 = &items[rb] */
    return ta64_mem(a, 0, S0, R64(ra), L_SARRAY_ITEMS) && ta64_e(a, 0x8B000000u | (R64(rb) << 16) | (4U << 10) | (S0 << 5) | 10U);   /* rb may be r10 itself */
}
static int ta_ab_tag(TraceAsm *a, uint8_t tag) {   /* flags of (the element tag at r10) - tag */
    return ta64_mem(a, 0, S0, 10U, 0) && ta64_e(a, 0xF100001Fu | ((uint32_t)tag << 10) | (S0 << 5));
}
static int ta_ab_load(TraceAsm *a, uint8_t dst) {
    if (ta_isx(dst)) return ta_sse_r10(a, 0x10U, (uint8_t)(dst - TA_XBASE));
    return ta64_mem(a, 0, R64(dst), 10U, 8);
}
static int ta_pk_access(TraceAsm *a, uint8_t ra, uint8_t rb, uint8_t reg, int store) {   /* packed 8-byte elements */
    if (!ta64_mem(a, 0, S0, R64(ra), L_SARRAY_ITEMS)) return 0;
    if (ta_isx(reg)) return ta64_e(a, (store ? 0xFC207800u : 0xFC607800u) | (R64(rb) << 16) | (S0 << 5) | (unsigned)((reg - TA_XBASE) & 31U));
    return ta64_e(a, (store ? 0xF8207800u : 0xF8607800u) | (R64(rb) << 16) | (S0 << 5) | R64(reg));
}
static int ta_xt_notpacked(TraceAsm *a, uint8_t ra) {   /* a packed array (note 1..3) leaves */
    return ta64_mem(a, 2, 10U, R64(ra), L_OBJ_XT) && ta64_e(a, 0x51000400u | (10U << 5) | 10U) && ta64_e(a, 0x7100081Fu | (10U << 5)) &&
           ta64_br(a, 2U, C_LS, TA_DEOPT);
}
static int ta_xt_is(TraceAsm *a, uint8_t ra, uint8_t tag) {
    return ta64_mem(a, 2, S0, R64(ra), L_OBJ_XT) && ta64_e(a, 0x7100001Fu | ((uint32_t)tag << 10) | (S0 << 5)) && ta64_br(a, 2U, C_NE, TA_DEOPT);
}
static int ta_note_store(TraceAsm *a, uint8_t ra, uint8_t tag) {   /* the element-type note drops to 0 unless a value of type `tag` is stored */
    return ta64_mem(a, 2, S0, R64(ra), L_OBJ_XT) && ta64_e(a, 0x7100001Fu | ((uint32_t)tag << 10) | (S0 << 5)) &&
           ta64_e(a, 0x54000000u | (2U << 5) | C_EQ) && ta64_e(a, 0x3900001Fu | ((uint32_t)L_OBJ_XT << 10) | (R64(ra) << 5));   /* b.eq +2 ; strb wzr, [ra, #xt] */
}
static int ta_ab_store(TraceAsm *a, uint8_t tag, uint8_t src) {
    if (!ta64_movi(a, S0, tag) || !ta64_mem(a, 1, S0, 10U, 0)) return 0;
    if (ta_isx(src)) return ta_sse_r10(a, 0x11U, (uint8_t)(src - TA_XBASE));
    return ta64_mem(a, 1, R64(src), 10U, 8);
}
#define TA64_HAVE_ta_ab_bounds 1
#define TA64_HAVE_ta_ab_addr 1
#define TA64_HAVE_ta_ab_tag 1
#define TA64_HAVE_ta_ab_load 1
#define TA64_HAVE_ta_pk_access 1
#define TA64_HAVE_ta_xt_notpacked 1
#define TA64_HAVE_ta_xt_is 1
#define TA64_HAVE_ta_note_store 1
#define TA64_HAVE_ta_ab_store 1

/* ---- instance fields and plain loads ---- */
static int ta_field_tagcmp(TraceAsm *a, uint8_t ra, uint32_t slot, uint8_t tag) {
    return ta64_mem(a, 0, S0, R64(ra), slot) && ta64_e(a, 0xF100001Fu | ((uint32_t)tag << 10) | (S0 << 5));
}
static int ta_field_load(TraceAsm *a, uint8_t dst, uint8_t ra, uint32_t slot) {
    if (ta_isx(dst)) return ta_sse_base(a, 0x10U, (uint8_t)(dst - TA_XBASE), ra, slot + 8U);
    return ta64_mem(a, 0, R64(dst), R64(ra), slot + 8U);
}
static int ta_field_store(TraceAsm *a, uint8_t src, uint8_t ra, uint32_t slot, uint8_t tag) {
    if (!ta64_movi(a, S0, tag) || !ta64_mem(a, 1, S0, R64(ra), slot)) return 0;
    if (ta_isx(src)) return ta_sse_base(a, 0x11U, (uint8_t)(src - TA_XBASE), ra, slot + 8U);
    return ta64_mem(a, 1, R64(src), R64(ra), slot + 8U);
}
static int ta_mem_load(TraceAsm *a, uint8_t dst, uint8_t ra, uint32_t off) { return ta64_mem(a, 0, R64(dst), R64(ra), off); }
static int ta_class_guard_to_off(TraceAsm *a, uint8_t ra, uint64_t cls, unsigned target, int32_t off) {
    return ta64_movi(a, 10U, cls) && ta64_mem(a, 0, S0, R64(ra), off) && ta64_alu(a, 0x39U, 31U, S0, 10U) && ta64_br(a, 2U, C_NE, target);
}
#define TA64_HAVE_ta_field_tagcmp 1
#define TA64_HAVE_ta_field_load 1
#define TA64_HAVE_ta_field_store 1
#define TA64_HAVE_ta_mem_load 1
#define TA64_HAVE_ta_class_guard_to_off 1
/* ---- GC poll, shifts by cl, string bytes, leaf calls ---- */
static int ta_gc_check(TraceAsm *a) {   /* leave through the budget exit once the heap has outgrown gc_next */
    return ta64_mem(a, 0, 10U, TA64_BP, (int64_t)offsetof(VM, bytes) - (int64_t)offsetof(VM, ileft)) &&
           ta64_mem(a, 0, S0, TA64_BP, (int64_t)offsetof(VM, gc_next) - (int64_t)offsetof(VM, ileft)) &&
           ta64_alu(a, 0x39U, 31U, 10U, S0) && ta_jcc(a, 0x83U, TA_BUDGET);
}
static int ta_r10_shift_cl(TraceAsm *a, uint8_t ext) {   /* r10 <<= cl (ext 4) or >>= cl arithmetic (ext 7); the count is x86 rcx = x1 */
    return ta64_e(a, (ext == 4U ? 0x9AC02000u : 0x9AC02800u) | (1U << 16) | (10U << 5) | 10U);
}
static int ta_sload(TraceAsm *a, uint8_t dst, uint8_t ra, uint8_t rb) {   /* dst = byte rb of the string in ra; outside 0 .. len-1 deoptimises */
    if (L_SSTR_LEN > 16380U || (L_SSTR_LEN & 3U)) { a->failed = 1; return 0; }
    return ta64_e(a, 0xB9400000u | ((uint32_t)(L_SSTR_LEN >> 2) << 10) | (R64(ra) << 5) | 10U) &&   /* ldr w10, [ra, #len] */
           ta_reg_binop(a, rb, 10U, 0x39U) && ta_jcc(a, 0x83U, TA_DEOPT) &&
           ta64_mem(a, 0, 10U, R64(ra), L_SSTR_DP) &&
           ta64_e(a, 0x38606800u | (R64(rb) << 16) | (10U << 5) | R64(dst));                      /* ldrb dst, [x10, rb] */
}
/* dst = fn(ra, rb) for a leaf returning {value, fail}; the pool registers survive the call, flags: NE when the leaf asked for the interpreter */
static int ta_leaf_call(TraceAsm *a, uint8_t dst, uint8_t ra, uint8_t rb, uint64_t fn) {
    static const unsigned sv[12] = {0, 1, 2, 3, 5, 6, 7, 8, 9, 11, 14, 15};
    if (!ta64_e(a, 0xD10183FFu)) return 0;                                   /* sub sp, sp, #96 */
    for (unsigned i = 0; i < 12U; i += 2U)
        if (!ta64_e(a, 0xA9000000u | (i << 15) | (sv[i + 1] << 10) | (31U << 5) | sv[i])) return 0;   /* stp */
    if (!ta64_e(a, 0xAA0003E0u | (R64(ra) << 16) | S0) || !ta64_e(a, 0xAA0003E0u | (R64(rb) << 16) | S1) ||   /* mov x16, ra ; mov x17, rb */
        !ta64_e(a, 0xAA0003E0u | (S0 << 16)) || !ta64_e(a, 0xAA0003E0u | (S1 << 16) | 1U) ||               /* mov x0, x16 ; mov x1, x17 */
        !ta64_movi(a, 10U, fn) || !ta64_e(a, 0xD63F0140u)) return 0;                                      /* blr x10 */
    if (!ta64_e(a, 0xAA0003E0u | (0U << 16) | S0) || !ta64_e(a, 0xAA0003E0u | (1U << 16) | S1)) return 0;    /* x16 = value, x17 = fail */
    for (unsigned i = 0; i < 12U; i += 2U)
        if (!ta64_e(a, 0xA9400000u | (i << 15) | (sv[i + 1] << 10) | (31U << 5) | sv[i])) return 0;   /* ldp */
    return ta64_e(a, 0x910183FFu) && ta64_e(a, 0xAA0003E0u | (S0 << 16) | R64(dst)) &&                         /* add sp, sp, #96 ; mov dst, x16 */
           ta64_e(a, 0xF100001Fu | (S1 << 5)) && ta_jcc(a, 0x85U, TA_DEOPT);                                   /* cmp x17, #0 ; jne deopt */
}
static void *trace_new_inst(VM *vm, SClass *k);
struct TraceShape;
static void *trace_new_table(VM *vm, const struct TraceShape *s);
static int ta_new_inst_raw(TraceAsm *a, uint64_t cls, int table) {   /* r10 = a new instance (flags: EQ when the allocation failed) */
    static const unsigned sv[12] = {0, 1, 2, 3, 5, 6, 7, 8, 9, 11, 14, 15};
    if (!ta64_e(a, 0xD10183FFu)) return 0;                                   /* sub sp, sp, #96 */
    for (unsigned i = 0; i < 12U; i += 2U)
        if (!ta64_e(a, 0xA9000000u | (i << 15) | (sv[i + 1] << 10) | (31U << 5) | sv[i])) return 0;
    if (!ta64_movi(a, S0, table ? (uint64_t)(uintptr_t)&trace_new_table : (uint64_t)(uintptr_t)&trace_new_inst) || !ta64_movi(a, 1U, cls) ||
        !ta64_movi(a, S1, (uint64_t)offsetof(VM, ileft)) || !ta64_e(a, 0xCB000000u | (S1 << 16) | (TA64_BP << 5)) ||   /* sub x0, x20, x17 */
        !ta64_e(a, 0xD63F0000u | (S0 << 5))) return 0;                                                               /* blr x16 */
    if (!ta64_e(a, 0xAA0003E0u | (0U << 16) | S0)) return 0;                                                         /* x16 = result */
    for (unsigned i = 0; i < 12U; i += 2U)
        if (!ta64_e(a, 0xA9400000u | (i << 15) | (sv[i + 1] << 10) | (31U << 5) | sv[i])) return 0;
    return ta64_e(a, 0x910183FFu) && ta64_e(a, 0xAA0003E0u | (S0 << 16) | 10U) && ta64_e(a, 0xEA00001Fu | (10U << 16) | (10U << 5));   /* add sp ; mov x10, x16 ; tst x10, x10 */
}
static int ta_new_inst(TraceAsm *a, uint8_t dst, uint64_t cls, int table) { return ta_new_inst_raw(a, cls, table) && ta_reg_mov(a, dst, 10U); }
#define TA64_HAVE_ta_new_inst 1
#define TA64_HAVE_ta_new_inst_raw 1
static int ta_ccall(TraceAsm *a, uint64_t fn, uint32_t slot, uint32_t tag) {   /* r10 = fn(vm, &frame[slot], tag) */
    static const unsigned sv[12] = {0, 1, 2, 3, 5, 6, 7, 8, 9, 11, 14, 15};
    if (!ta64_e(a, 0xD10243FFu)) return 0;                                   /* sub sp, sp, #144 */
    for (unsigned i = 0; i < 12U; i += 2U)
        if (!ta64_e(a, 0xA9000000u | (i << 15) | (sv[i + 1] << 10) | (31U << 5) | sv[i])) return 0;
    for (unsigned i = 2; i < 8U; i += 2U)                                    /* stp d2..d7 at sp+96.. */
        if (!ta64_e(a, 0x6D000000u | (((96U + (i - 2U) * 8U) / 8U) << 15) | ((i + 1U) << 10) | (31U << 5) | i)) return 0;
    if (!ta64_movi(a, S0, fn) || !ta64_movi(a, S1, (uint64_t)offsetof(VM, ileft)) || !ta64_e(a, 0xCB000000u | (S1 << 16) | (TA64_BP << 5)) ||
        !ta64_movi(a, S1, (uint64_t)slot * 16U) || !ta64_e(a, 0x8B000000u | (S1 << 16) | (TA64_FR << 5) | 1U) ||     /* add x1, frame, slot*16 */
        !ta64_movi(a, 2U, tag) || !ta64_e(a, 0xD63F0000u | (S0 << 5))) return 0;
    if (!ta64_e(a, 0xAA0003E0u | S0)) return 0;                              /* x16 = result */
    for (unsigned i = 0; i < 12U; i += 2U)
        if (!ta64_e(a, 0xA9400000u | (i << 15) | (sv[i + 1] << 10) | (31U << 5) | sv[i])) return 0;
    for (unsigned i = 2; i < 8U; i += 2U)
        if (!ta64_e(a, 0x6D400000u | (((96U + (i - 2U) * 8U) / 8U) << 15) | ((i + 1U) << 10) | (31U << 5) | i)) return 0;
    return ta64_e(a, 0x910243FFu) && ta64_e(a, 0x2A0003E0u | (S0 << 16) | 10U);   /* add sp ; mov w10, w16 */
}
#define TA64_HAVE_ta_ccall 1

/* ---- inline table[int] probes and array appends ---------------------------------------------------------------------------------- */
static void ta64_patch(TraceAsm *a, size_t at, size_t target) {   /* b / b.cond / cbz word at `at` gets its offset to `target` */
    uint32_t w;
    const int32_t d = (int32_t)(((int64_t)target - (int64_t)at) / 4);
    memcpy(&w, a->bytes + at, 4U);
    if ((w & 0xFC000000u) == 0x14000000u) w = (w & 0xFC000000u) | ((uint32_t)d & 0x03FFFFFFu);
    else w = (w & 0xFF00001Fu) | (((uint32_t)d & 0x7FFFFu) << 5);
    memcpy(a->bytes + at, &w, 4U);
}
/* The hash probe of table_find_int on a table (ra) and an integer key (rb). Leaves the chain's verdict in the flags: EQ = a hit whose value is an
 * integer (x13 = the entry), NE = absent / other value type. A table without an index jumps to *slow (patched by the caller). */
static int ta64_tprobe(TraceAsm *a, uint8_t ra, uint8_t rb, size_t *slow, int store, uint8_t val, uint8_t vt) {
    size_t p_absent, p_next, p_t, p_k, p_v, p_ok, loop, next, fail;
    const unsigned t = R64(ra), k = R64(rb);
    if (!ta64_e(a, 0xF9400000u | ((L_TAB_IDX / 8U) << 10) | (t << 5) | S0)) return 0;                      /* ldr x16, [t, #idx] */
    *slow = a->len; if (!ta64_e(a, 0xB4000000u | S0)) return 0;                                              /* cbz x16, slow */
    if (!ta64_e(a, 0xB9400000u | ((L_TAB_IDXCAP / 4U) << 10) | (t << 5) | 4U) || !ta64_e(a, 0xD1000400u | (4U << 5) | 4U) ||
        !ta64_e(a, 0xF9400000u | ((L_TAB_ENTS / 8U) << 10) | (t << 5) | 12U) || !ta64_movi(a, S1, UINT64_C(0x9e3779b97f4a7c15)) ||
        !ta64_e(a, 0x9B007C00u | (k << 16) | (S1 << 5) | S1) || !ta64_e(a, 0xCA400000u | (S1 << 16) | (32U << 10) | (S1 << 5) | S1) ||
        !ta64_e(a, 0x8A000000u | (4U << 16) | (S1 << 5) | S1)) return 0;
    loop = a->len;
    if (!ta64_e(a, 0xB8A07800u | (S1 << 16) | (S0 << 5) | 13U) || !ta64_e(a, 0xB100041Fu | (13U << 5))) return 0;   /* ldrsw x13, [x16, x17, lsl 2] ; cmn x13, #1 */
    p_absent = a->len; if (!ta64_e(a, 0x54000000u | C_EQ)) return 0;
    p_next = a->len; if (!ta64_e(a, 0x54000000u | C_LT)) return 0;
    if (!ta64_e(a, 0x8B000000u | (13U << 16) | (5U << 10) | (12U << 5) | 13U) || !ta64_e(a, 0xF9400000u | (13U << 5) | 10U) ||   /* add x13, x12, x13, lsl 5 ; ldr x10, [x13] */
        !ta64_e(a, 0xF100001Fu | (2U << 10) | (10U << 5))) return 0;                                         /* cmp x10, #T_INT */
    p_t = a->len; if (!ta64_e(a, 0x54000000u | C_NE)) return 0;
    if (!ta64_e(a, 0xF9400000u | (1U << 10) | (13U << 5) | 10U) || !ta64_e(a, 0xEB00001Fu | (k << 16) | (10U << 5))) return 0;   /* ldr x10, [x13, #8] ; cmp x10, key */
    p_k = a->len; if (!ta64_e(a, 0x54000000u | C_NE)) return 0;
    if (!ta64_e(a, 0xF9400000u | (2U << 10) | (13U << 5) | 10U) || !ta64_e(a, 0xF100001Fu | ((unsigned)vt << 10) | (10U << 5))) return 0;   /* ldr x10, [x13, #16] ; cmp x10, #type */
    p_v = a->len; if (!ta64_e(a, 0x54000000u | C_NE)) return 0;
    if (store) { if (!ta64_e(a, 0xF9000000u | (3U << 10) | (13U << 5) | R64(val))) return 0; }                 /* str val, [x13, #24] */
    else if (!ta64_e(a, 0xF9400000u | (3U << 10) | (13U << 5) | R64(val))) return 0;                          /* ldr dst, [x13, #24] */
    if (!ta64_e(a, 0xD2800000u | 10U)) return 0;                                                              /* mov x10, #0 */
    p_ok = a->len; if (!ta64_e(a, 0x14000000u)) return 0;
    next = a->len;
    if (!ta64_e(a, 0x91000400u | (S1 << 5) | S1) || !ta64_e(a, 0x8A000000u | (4U << 16) | (S1 << 5) | S1)) return 0;   /* add x17, x17, #1 ; and x17, x17, x4 */
    { const size_t pb = a->len; if (!ta64_e(a, 0x14000000u)) return 0; ta64_patch(a, pb, loop); }
    fail = a->len;
    if (!ta64_e(a, 0xD2800000u | (1U << 5) | 10U)) return 0;                                                  /* mov x10, #1 */
    ta64_patch(a, p_absent, fail); ta64_patch(a, p_next, next); ta64_patch(a, p_t, next); ta64_patch(a, p_k, next); ta64_patch(a, p_v, fail);
    ta64_patch(a, p_ok, a->len);
    return ta64_e(a, 0xF100001Fu | (10U << 5));                                                               /* cmp x10, #0 */
}
static int ta_tget_i(TraceAsm *a, uint8_t dst, uint8_t ra, uint8_t rb, uint64_t helper, uint8_t vt) {
    size_t slow, over;
    if (!ta64_tprobe(a, ra, rb, &slow, 0, dst, vt) || !ta_jcc(a, 0x85U, TA_DEOPT)) return 0;
    over = a->len; if (!ta64_e(a, 0x14000000u)) return 0;
    ta64_patch(a, slow, a->len);
    if (!ta_leaf_call(a, dst, ra, rb, helper)) return 0;
    ta64_patch(a, over, a->len);
    return 1;
}
/* table[key] = val when the key already holds an integer: written in place and *skip is set to the cbz that jumps over the long way */
static int ta_tset_i(TraceAsm *a, uint8_t ra, uint8_t rb, uint8_t rv, size_t *slow, size_t *skip) {
    if (!ta64_tprobe(a, ra, rb, slow, 1, rv, (uint8_t)T_INT)) return 0;
    *skip = a->len;
    if (!ta64_e(a, 0xB4000000u | 10U)) return 0;                                                              /* cbz x10, done */
    return 1;
}
static int ta_append_inline(TraceAsm *a, uint8_t ra, uint8_t tag, uint8_t src, size_t *over) {   /* room in the array and its note matches: append, then *over jumps past the helper */
    const unsigned t = R64(ra);
    const int pk = (tag >= (uint8_t)T_BOOL && tag <= (uint8_t)T_FLOAT);
    size_t p_full, p_xt;
    if (!ta64_e(a, 0xF9400000u | ((L_SARRAY_LEN / 8U) << 10) | (t << 5) | S0) || !ta64_e(a, 0xF9400000u | ((L_SARRAY_CAP / 8U) << 10) | (t << 5) | S1) ||
        !ta64_e(a, 0xEB00001Fu | (S1 << 16) | (S0 << 5))) return 0;
    p_full = a->len; if (!ta64_e(a, 0x54000000u | C_GE)) return 0;
    if (!ta64_e(a, 0x39400000u | ((uint32_t)L_OBJ_XT << 10) | (t << 5) | 10U) || !ta64_e(a, 0x7100001Fu | ((uint32_t)tag << 10) | (10U << 5))) return 0;
    p_xt = a->len; if (!ta64_e(a, 0x54000000u | C_NE)) return 0;
    if (!ta64_e(a, 0xF9400000u | ((L_SARRAY_ITEMS / 8U) << 10) | (t << 5) | S1)) return 0;
    if (!ta64_e(a, 0x8B000000u | (S0 << 16) | ((pk ? 3U : 4U) << 10) | (S1 << 5) | S1)) return 0;               /* add x17, x17, len, lsl 3|4 */
    if (!pk && (!ta64_movi(a, 10U, tag) || !ta64_e(a, 0xF9000000u | (S1 << 5) | 10U))) return 0;              /* the tag word */
    if (ta_isx(src)) { if (!ta64_e(a, 0xFD000000u | ((pk ? 0U : 1U) << 10) | (S1 << 5) | (unsigned)((src - TA_XBASE) & 31U))) return 0; }
    else if (!ta64_e(a, 0xF9000000u | ((pk ? 0U : 1U) << 10) | (S1 << 5) | R64(src))) return 0;
    if (!ta64_e(a, 0x91000400u | (S0 << 5) | S0) || !ta64_e(a, 0xF9000000u | ((L_SARRAY_LEN / 8U) << 10) | (t << 5) | S0)) return 0;
    *over = a->len; if (!ta64_e(a, 0x14000000u)) return 0;
    ta64_patch(a, p_full, a->len); ta64_patch(a, p_xt, a->len);
    return 1;
}
static void trace_wb_slow(VM *vm, SpValue *argv, unsigned tag) { (void)tag; gc_remember(vm, argv[0].as.o); }
static int ta_wb(TraceAsm *a, uint8_t ra, uint32_t scratch) {   /* the object in ra got a reference: the write barrier (the old, unremembered ones are rare) */
    size_t over;
    if (!ta64_e(a, 0x39400000u | ((uint32_t)L_OBJ_MARKED << 10) | (R64(ra) << 5) | 10U) ||      /* ldrb w10, [ra, #marked] */
        !ta64_e(a, 0x121F0400u | (10U << 5) | 10U) || !ta64_e(a, 0x7100081Fu | (10U << 5))) return 0;   /* and w10, w10, #6; cmp w10, #2 */
    over = a->len; if (!ta64_e(a, 0x54000000u | C_NE)) return 0;
    if (!ta_local_store_reg(a, scratch, ra) || !ta_ccall(a, (uint64_t)(uintptr_t)&trace_wb_slow, scratch, 0U)) return 0;
    ta64_patch(a, over, a->len);
    return 1;
}
#define TA64_HAVE_ta_wb 1
#define TA64_HAVE_ta_tget_i 1
#define TA64_HAVE_ta_tset_i 1
#define TA64_HAVE_ta_append_inline 1
#define TA64_HAVE_ta_gc_check 1
#define TA64_HAVE_ta_r10_shift_cl 1
#define TA64_HAVE_ta_sload 1
#define TA64_HAVE_ta_leaf_call 1
#include "trace_a64_stubs.inc"
