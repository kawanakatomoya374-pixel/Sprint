/* AArch64 raw-code layer for the region JIT's register temporaries. jit.c's register-aware handlers were written against x86-64 and emit
 * their machine code through a few primitives (x_mem, x_rr, x_jx, ...) that take an x86 opcode. This file provides the same primitives for
 * AArch64: each form the handlers use is translated to the equivalent instruction(s). Register numbers are the x86 ones the handlers use:
 *
 *   rax rcx rdx -> x0 x1 x2 (scratch)     the allocatable pool rsi rdi r8..r11 -> x24..x29 (callee-saved: stencils never touch them)
 *   r12 r13 r14 r15 -> x20 x21 x22 x23 (frame base, constants, vm->slots, current Frame)
 *   xmm0 -> d0   xmm1..7 -> d8..d14 (callee-saved)   xmm15 -> d30      scratch inside a translated sequence: x16 x17 d31
 *
 * Flags: the x86 condition codes the handlers branch on are mapped to AArch64 conditions according to the instruction that set them
 * (c->afl: 'I' integer add/sub/cmp, 'M' imul with overflow check, 'F' fcmp). An x86 instruction with an immediate is split into the opcode
 * part (x_mem / x_rr, which only records it) and the immediate part (x_imm32 / xput of 1 or 4 bytes), as the handlers already call them. */
enum { AK_NONE, AK_MOVI_M, AK_CMPQ_M, AK_CMPB_M, AK_MOVB_M, AK_ALU_R, AK_SHL_R, AK_IMUL_R, AK_ALU32_R };
enum { MK_LDX, MK_STX, MK_LDW, MK_STW, MK_LDB, MK_STB, MK_LDH, MK_STH, MK_LDSW, MK_LDSH, MK_LDSB, MK_LDD, MK_STD, MK_LDS, MK_STS };
static const struct { uint32_t sc, un; int sh; } MKT[] = {
    {0xf9400000u, 0xf8400000u, 3}, {0xf9000000u, 0xf8000000u, 3}, {0xb9400000u, 0xb8400000u, 2}, {0xb9000000u, 0xb8000000u, 2},
    {0x39400000u, 0x38400000u, 0}, {0x39000000u, 0x38000000u, 0}, {0x79400000u, 0x78400000u, 1}, {0x79000000u, 0x78000000u, 1},
    {0xb9800000u, 0xb8800000u, 2}, {0x79800000u, 0x78800000u, 1}, {0x39800000u, 0x38800000u, 0},
    {0xfd400000u, 0xfc400000u, 3}, {0xfd000000u, 0xfc000000u, 3}, {0xbd400000u, 0xbc400000u, 2}, {0xbd000000u, 0xbc000000u, 2}};

static int a_bad(JC *c, const char *why) { if (!c->why) c->why = why; return 0; }
static int a_w(JC *c, uint32_t w) {
    if (!cb_room(c, 4)) { if (!c->why) c->why = "out of memory"; return 0; }
    memcpy(c->cb + c->cn, &w, 4);
    c->cn += 4;
    if (g_jit_stats) { c->nraw++; c->raw_bytes += 4; }
    c->rax_off = -1; c->xmm_off = -1; c->skip1 = 0; c->skipx = 0;
    return 1;
}
static int a_gp(JC *c, int r) {
    switch (r) {
    case 0: case 1: case 2: return r;
    case 5: return 3;
    case 6: case 7: case 8: case 9: case 10: case 11: return 24 + (r - 6);
    case 12: return 20;
    case 13: return 21;
    case 14: return 22;
    case 15: return 23;
    default: (void)a_bad(c, "unmapped register (AArch64)"); return -1;
    }
}
static int a_fp(JC *c, int n) {
    if (n == 0) return 0;
    if (n >= 1 && n <= 7) return 7 + n;
    if (n == 15) return 30;
    (void)a_bad(c, "unmapped xmm register (AArch64)");
    return -1;
}
static int a_movi_r(JC *c, int d, int64_t v) {
    uint64_t u = (uint64_t)v;
    if (v < 0 && (~u) <= 0xffffu) return a_w(c, 0x92800000u | (uint32_t)((~u) & 0xffffu) << 5 | (uint32_t)d);
    int first = 1;
    for (int i = 0; i < 4; i++) {
        uint32_t ch = (uint32_t)((u >> (16 * i)) & 0xffffu);
        if (ch == 0 && !(first && i == 3)) continue;
        if (!a_w(c, (first ? 0xd2800000u : 0xf2800000u) | ((uint32_t)i << 21) | (ch << 5) | (uint32_t)d)) return 0;
        first = 0;
    }
    if (first) return a_w(c, 0xd2800000u | (uint32_t)d);
    return 1;
}
static int a_mem(JC *c, int mk, int t, int base, int32_t disp) {
    const uint32_t sc = MKT[mk].sc, un = MKT[mk].un;
    const int sh = MKT[mk].sh;
    if (disp >= 0 && (disp & ((1 << sh) - 1)) == 0 && (disp >> sh) < 4096)
        return a_w(c, sc | ((uint32_t)(disp >> sh) << 10) | ((uint32_t)base << 5) | (uint32_t)t);
    if (disp >= -256 && disp < 256) return a_w(c, un | (((uint32_t)disp & 0x1ffu) << 12) | ((uint32_t)base << 5) | (uint32_t)t);
    if (!a_movi_r(c, 17, disp) || !a_w(c, 0x8b000000u | (17u << 16) | ((uint32_t)base << 5) | 17u)) return 0;
    return a_w(c, sc | (17u << 5) | (uint32_t)t);
}
/* x86 condition code -> AArch64 condition under the current flag state; -1: not representable */
static int a_cond(JC *c, int cc) {
    if (c->afl == 'F') {
        switch (cc) { case 2: return 11; case 3: return 10; case 6: return 13; case 7: return 12; case 0xa: return 6; case 0xb: return 7; default: return -1; }
    }
    if (c->afl == 'M') { if (cc == 0) return 1; if (cc == 1) return 0; }
    switch (cc) {
    case 0: return 6; case 1: return 7; case 2: return 3; case 3: return 2; case 4: return 0; case 5: return 1; case 6: return 9; case 7: return 8;
    case 8: return 4; case 9: return 5; case 0xc: return 11; case 0xd: return 10; case 0xe: return 13; case 0xf: return 12;
    default: return -1;
    }
}
/* b.cond to the target of a fixup (kind 1: exit stub `target`, otherwise the branch target chosen by set_target) */
static int a_bcc(JC *c, int cond, int kind, int target) {
    uint32_t at = (uint32_t)c->cn;
    if (!a_w(c, 0x54000000u | (uint32_t)cond)) return 0;
    if (!addfix(c, at, kind, target, 0)) { c->why = "too many branches"; return 0; }
    c->fx[c->nfx - 1].rk = REL_A64_COND19;
    return 1;
}
static int a_jcc(JC *c, int cc, int kind, int target) {
    if (kind == 1 && target < 0) return a_bad(c, "internal: guard without exit");
    if (c->afl == 'F' && cc == 4) return a_bcc(c, 0, kind, target) && a_bcc(c, 6, kind, target);     /* je: equal or unordered */
    int cond = a_cond(c, cc);
    if (cond < 0) return a_bad(c, "condition not representable (AArch64)");
    return a_bcc(c, cond, kind, target);
}
static int x_jx(JC *c, int cc, int xe) { return a_jcc(c, cc, 1, xe); }
static int x_jt(JC *c, int cc) { return a_jcc(c, cc, c->tk, c->tt); }
static int x_setcc_movzx(JC *c, int cc, int rr) {
    int cond = a_cond(c, cc), d = a_gp(c, rr);
    if (cond < 0 || d < 0) return a_bad(c, "condition not representable (AArch64)");
    return a_w(c, 0x1a9f07e0u | ((uint32_t)(cond ^ 1) << 12) | (uint32_t)d);
}
static int a_addsub(JC *c, int sub, int s, int w, int d, int n, int m) {   /* d = n +/- m (shifted register, no shift) */
    uint32_t base = (w ? 0x8b000000u : 0x0b000000u) | (sub ? 0x40000000u : 0u) | (s ? 0x20000000u : 0u);
    return a_w(c, base | ((uint32_t)m << 16) | ((uint32_t)n << 5) | (uint32_t)d);
}
static int a_addsub_i(JC *c, int sub, int s, int w, int d, int n, uint32_t imm12) {
    uint32_t base = (w ? 0x91000000u : 0x11000000u) | (sub ? 0x40000000u : 0u) | (s ? 0x20000000u : 0u);
    return a_w(c, base | (imm12 << 10) | ((uint32_t)n << 5) | (uint32_t)d);
}
/* d = n +/- imm with the flags set (any 32-bit immediate; sub: 1 sub, 2 cmp (result discarded)) */
static int a_alu_imm(JC *c, int sub, int cmp, int w, int d, int n, int64_t imm) {
    if (cmp) d = 31;
    if (imm < 0 && imm > -4096) { imm = -imm; sub = !sub; }
    if (imm >= 0 && imm < 4096) return a_addsub_i(c, sub, 1, w, d, n, (uint32_t)imm);
    if (!a_movi_r(c, 17, imm)) return 0;
    return a_addsub(c, sub, 1, w, d, n, 17);
}
static int a_imul(JC *c, int d, int n, int m) {   /* d = n * m (64-bit); flags: NE when the product does not fit */
    if (!a_w(c, 0x9b407c00u | ((uint32_t)m << 16) | ((uint32_t)n << 5) | 17u)) return 0;            /* smulh x17, n, m */
    if (!a_w(c, 0x9b007c00u | ((uint32_t)m << 16) | ((uint32_t)n << 5) | 16u)) return 0;            /* mul x16, n, m (m may be x16) */
    if (!a_w(c, 0xeb800000u | (63u << 10) | (16u << 16) | (17u << 5) | 31u)) return 0;               /* cmp x17, x16, asr #63 */
    c->afl = 'M';
    return a_w(c, 0xaa0003e0u | (16u << 16) | (uint32_t)d);                                          /* mov d, x16 */
}
static int a_fop(JC *c, int op2, int d, int m) {                  /* d = d op m (scalar double) */
    uint32_t base;
    switch (op2) {
    case 0x58: base = 0x1e602800u; break;
    case 0x59: base = 0x1e600800u; break;
    case 0x5c: base = 0x1e603800u; break;
    case 0x5e: base = 0x1e601800u; break;
    default: return a_bad(c, "sse op not translated (AArch64)");
    }
    return a_w(c, base | ((uint32_t)m << 16) | ((uint32_t)d << 5) | (uint32_t)d);
}
/* the second half of an x86 instruction that carries an immediate */
static int a_pending(JC *c, int64_t imm) {
    const int k = c->apk;
    c->apk = AK_NONE;
    switch (k) {
    case AK_MOVI_M: return a_movi_r(c, 16, imm) && a_mem(c, MK_STX, 16, c->apb, c->apd);
    case AK_CMPQ_M: if (!a_mem(c, MK_LDX, 16, c->apb, c->apd) || !a_alu_imm(c, 1, 1, 1, 0, 16, imm)) return 0; c->afl = 'I'; return 1;
    case AK_CMPB_M: if (!a_mem(c, MK_LDB, 16, c->apb, c->apd) || !a_alu_imm(c, 1, 1, 0, 0, 16, imm)) return 0; c->afl = 'I'; return 1;
    case AK_MOVB_M: return a_movi_r(c, 16, imm) && a_mem(c, MK_STB, 16, c->apb, c->apd);
    case AK_ALU_R: case AK_ALU32_R: {
        const int w = k == AK_ALU_R;
        const int rd = c->apr;
        if (c->ape == 0 || c->ape == 5 || c->ape == 7) {     /* add / sub / cmp */
            if (!a_alu_imm(c, c->ape != 0, c->ape == 7, w, rd, rd, imm)) return 0;
            c->afl = 'I';
            return 1;
        }
        return a_bad(c, "alu immediate not translated (AArch64)");
    }
    case AK_SHL_R: {
        const int s = (int)(imm & 63), d = c->apr;
        return a_w(c, 0xd3400000u | ((uint32_t)((64 - s) & 63) << 16) | ((uint32_t)(63 - s) << 10) | ((uint32_t)d << 5) | (uint32_t)d);
    }
    case AK_IMUL_R: return a_movi_r(c, 16, imm) && a_imul(c, c->apr, c->apb, 16) ;
    default: return a_bad(c, "internal: immediate without instruction (AArch64)");
    }
}
static int xput(JC *c, const uint8_t *b, size_t n) {
    if (c->apk != AK_NONE && (n == 1 || n == 4)) {
        int64_t v;
        if (n == 1) v = c->apk == AK_ALU32_R ? (int64_t)(int8_t)b[0] : (int64_t)b[0];
        else { int32_t t; memcpy(&t, b, 4); v = t; }
        return a_pending(c, v);
    }
    return a_bad(c, "raw x86 emit (AArch64)");
}
static int x_imm32(JC *c, int32_t v) {
    if (c->apk == AK_NONE) return a_bad(c, "internal: immediate without instruction (AArch64)");
    return a_pending(c, v);
}
static int x_movi(JC *c, int r, int64_t v) { int d = a_gp(c, r); return d >= 0 && a_movi_r(c, d, v); }

static int x_mem(JC *c, int pfx, int w, int op1, int op2, int reg, int base, int32_t disp) {
    const int B = a_gp(c, base);
    if (B < 0) return 0;
    c->apk = AK_NONE;
    if (pfx == 0 && op2 < 0) {
        switch (op1) {
        case 0x8b: { int t = a_gp(c, reg); return t >= 0 && a_mem(c, w ? MK_LDX : MK_LDW, t, B, disp); }
        case 0x89: { int t = a_gp(c, reg); return t >= 0 && a_mem(c, w ? MK_STX : MK_STW, t, B, disp); }
        case 0x88: { int t = a_gp(c, reg); return t >= 0 && a_mem(c, MK_STB, t, B, disp); }
        case 0x63: { int t = a_gp(c, reg); return t >= 0 && a_mem(c, MK_LDSW, t, B, disp); }
        case 0xc7: c->apk = AK_MOVI_M; c->apb = B; c->apd = disp; return 1;
        case 0x81: if (reg != 7) break; c->apk = AK_CMPQ_M; c->apb = B; c->apd = disp; return 1;
        case 0x80: if (reg != 7) break; c->apk = AK_CMPB_M; c->apb = B; c->apd = disp; return 1;
        case 0xc6: c->apk = AK_MOVB_M; c->apb = B; c->apd = disp; return 1;
        case 0x3b: { int t = a_gp(c, reg); if (t < 0 || !a_mem(c, MK_LDX, 16, B, disp) || !a_addsub(c, 1, 1, 1, 31, t, 16)) return 0; c->afl = 'I'; return 1; }
        case 0x03: case 0x2b: { int t = a_gp(c, reg); if (t < 0 || !a_mem(c, MK_LDX, 16, B, disp) || !a_addsub(c, op1 == 0x2b, 1, 1, t, t, 16)) return 0; c->afl = 'I'; return 1; }
        case 0x38: { int t = a_gp(c, reg); if (t < 0 || !a_mem(c, MK_LDB, 16, B, disp) || !a_addsub(c, 1, 1, 0, 31, 16, t)) return 0; c->afl = 'I'; return 1; }
        default: break;
        }
    } else if (pfx == 0 && op1 == 0x0f) {
        int t = a_gp(c, reg);
        if (t < 0) return 0;
        switch (op2) {
        case 0xb6: return a_mem(c, MK_LDB, t, B, disp);
        case 0xb7: return a_mem(c, MK_LDH, t, B, disp);
        case 0xbe: return a_mem(c, MK_LDSB, t, B, disp);
        case 0xbf: return a_mem(c, MK_LDSH, t, B, disp);
        case 0xaf: return a_mem(c, MK_LDX, 16, B, disp) && a_imul(c, t, t, 16);
        default: break;
        }
    } else if (pfx == 0x66 && op1 == 0x89 && op2 < 0) {
        int t = a_gp(c, reg);
        return t >= 0 && a_mem(c, MK_STH, t, B, disp);
    } else if (pfx == 0x66 && op1 == 0x0f && op2 == 0x2e) {
        int x = a_fp(c, reg);
        if (x < 0 || !a_mem(c, MK_LDD, 31, B, disp) || !a_w(c, 0x1e602000u | (31u << 16) | ((uint32_t)x << 5))) return 0;
        c->afl = 'F';
        return 1;
    } else if (pfx == 0xf2 && op1 == 0x0f) {
        int x = a_fp(c, reg);
        if (x < 0) return 0;
        if (op2 == 0x10) return a_mem(c, MK_LDD, x, B, disp);
        if (op2 == 0x11) return a_mem(c, MK_STD, x, B, disp);
        if (op2 == 0x2a) {                                        /* cvtsi2sd xmm, [m] (w = 1) */
            return a_mem(c, MK_LDX, 16, B, disp) && a_w(c, 0x9e620000u | (16u << 5) | (uint32_t)x);
        }
        return a_mem(c, MK_LDD, 31, B, disp) && (op2 == 0x51 ? a_w(c, 0x1e61c000u | (31u << 5) | (uint32_t)x) : a_fop(c, op2, x, 31));
    } else if (pfx == 0xf3 && op1 == 0x0f) {
        int x = a_fp(c, reg);
        if (x < 0) return 0;
        if (op2 == 0x11) return a_mem(c, MK_STS, x, B, disp);
        if (op2 == 0x5a) return a_mem(c, MK_LDS, 31, B, disp) && a_w(c, 0x1e22c000u | (31u << 5) | (uint32_t)x);   /* cvtss2sd */
    }
    return a_bad(c, "memory form not translated (AArch64)");
}
static int x_rr(JC *c, int pfx, int w, int op1, int op2, int reg, int rm) {
    c->apk = AK_NONE;
    if (pfx == 0 && op2 < 0) {
        switch (op1) {
        case 0x8b: { int d = a_gp(c, reg), s = a_gp(c, rm); return d >= 0 && s >= 0 && a_w(c, 0xaa0003e0u | ((uint32_t)s << 16) | (uint32_t)d); }
        case 0x3b: { int a = a_gp(c, reg), b = a_gp(c, rm); if (a < 0 || b < 0 || !a_addsub(c, 1, 1, 1, 31, a, b)) return 0; c->afl = 'I'; return 1; }
        case 0x03: case 0x2b: {
            int a = a_gp(c, reg), b = a_gp(c, rm);
            if (a < 0 || b < 0 || !a_addsub(c, op1 == 0x2b, 1, 1, a, a, b)) return 0;
            c->afl = 'I';
            return 1;
        }
        case 0xc1: if (reg != 4) break; c->apk = AK_SHL_R; c->apr = a_gp(c, rm); return c->apr >= 0;
        case 0x81: c->apk = AK_ALU_R; c->ape = reg; c->apr = a_gp(c, rm); return c->apr >= 0;
        case 0x83: c->apk = AK_ALU32_R; c->ape = reg; c->apr = a_gp(c, rm); return c->apr >= 0;
        case 0xc7: c->apk = AK_NONE; return 0;
        case 0x69: c->apk = AK_IMUL_R; c->apr = a_gp(c, reg); c->apb = a_gp(c, rm); return c->apr >= 0 && c->apb >= 0;
        default: break;
        }
    } else if (pfx == 0 && op1 == 0x0f) {
        if (op2 == 0xaf) { int a = a_gp(c, reg), b = a_gp(c, rm); return a >= 0 && b >= 0 && a_imul(c, a, a, b); }
        if (op2 == 0xb6) { int a = a_gp(c, reg), b = a_gp(c, rm); return a >= 0 && b >= 0 && a_w(c, 0x53001c00u | ((uint32_t)b << 5) | (uint32_t)a); }
        if (op2 == 0x28) { int a = a_fp(c, reg), b = a_fp(c, rm); return a >= 0 && b >= 0 && a_w(c, 0x1e604000u | ((uint32_t)b << 5) | (uint32_t)a); }
    } else if (pfx == 0x66 && op1 == 0x0f) {
        int a = a_fp(c, reg), b = a_fp(c, rm);
        if (a < 0 || b < 0) return 0;
        if (op2 == 0x57) return a_w(c, 0x9e670000u | (31u << 5) | (uint32_t)a);                 /* xorpd x, x: zero */
        if (op2 == 0x2e) { if (!a_w(c, 0x1e602000u | ((uint32_t)b << 16) | ((uint32_t)a << 5))) return 0; c->afl = 'F'; return 1; }
    } else if (pfx == 0xf2 && op1 == 0x0f) {
        int a = a_fp(c, reg);
        if (a < 0) return 0;
        if (op2 == 0x2a) { int s = a_gp(c, rm); return s >= 0 && a_w(c, 0x9e620000u | ((uint32_t)s << 5) | (uint32_t)a); }   /* cvtsi2sd (w = 1) */
        int b = a_fp(c, rm);
        if (b < 0) return 0;
        if (op2 == 0x10) return a_w(c, 0x1e604000u | ((uint32_t)b << 5) | (uint32_t)a);       /* movsd xmm, xmm */
        if (op2 == 0x51) return a_w(c, 0x1e61c000u | ((uint32_t)b << 5) | (uint32_t)a);       /* sqrtsd */
        if (op2 == 0x5a) return a_w(c, 0x1e624000u | ((uint32_t)b << 5) | (uint32_t)a);       /* cvtsd2ss: the single in the low lane of d(a) */
        return a_fop(c, op2, a, b);
    }
    return a_bad(c, "register form not translated (AArch64)");
}
/* the element-type note of an array (Obj.xt) before a store: drop it to 0 unless the stored value has the noted type (the constant `tag`, or
 * the type byte of the slot at [base + off] when tag < 0) */
static int x_note_store(JC *c, int rp, int tag, int base, int32_t off) {
    const int xo = (int)offsetof(Obj, xt), R = a_gp(c, rp), B = tag < 0 ? a_gp(c, base) : 0;
    if (R < 0 || B < 0) return 0;
    if (tag >= 0) {
        if (!a_mem(c, MK_LDB, 16, R, xo) || !a_alu_imm(c, 1, 1, 0, 0, 16, tag)) return 0;
    } else {
        if (!a_mem(c, MK_LDB, 16, B, off) || !a_mem(c, MK_LDB, 17, R, xo) || !a_addsub(c, 1, 1, 0, 31, 17, 16)) return 0;
    }
    return a_w(c, 0x54000040u) && a_mem(c, MK_STB, 31, R, xo);       /* b.eq over the store; strb wzr, [rp, xt] */
}
static int x_xt_cmp(JC *c, int rp, int tag) {
    const int R = a_gp(c, rp);
    if (R < 0 || !a_mem(c, MK_LDB, 16, R, (int)offsetof(Obj, xt)) || !a_alu_imm(c, 1, 1, 0, 0, 16, tag)) return 0;
    c->afl = 'I';
    return 1;
}
static int x_xt_not_packed(JC *c, int rp, int xe) {
    const int R = a_gp(c, rp);
    if (R < 0 || !a_mem(c, MK_LDB, 16, R, (int)offsetof(Obj, xt)) || !a_addsub_i(c, 1, 0, 0, 16, 16, 1) || !a_alu_imm(c, 1, 1, 0, 0, 16, 2)) return 0;
    c->afl = 'I';
    return x_jx(c, 6, xe);
}
/* [rax + rcx*8]: load (store = 0) or store the register `reg` (a GPR, or an xmm register when isx) */
static int x_idx8(JC *c, int store, int isx, int reg) {
    int t = isx ? a_fp(c, reg) : a_gp(c, reg);
    if (t < 0) return 0;
    uint32_t op = isx ? (store ? 0xfc207800u : 0xfc607800u) : (store ? 0xf8207800u : 0xf8607800u);
    return a_w(c, op | (1u << 16) | (0u << 5) | (uint32_t)t);
}
