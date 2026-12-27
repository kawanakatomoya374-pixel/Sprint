/* ---------------------------------------------------------------- AArch64 (first stage: -c only, no optimisation)
 * The one-pass back end writes x86-64.  For -target aarch64 every finished function is rewritten here, instruction by
 * instruction, into AArch64.  Only what the one-pass path emits is known; anything else is an error, never a guess.
 *
 * Registers: rax x9, rcx x3, rdx x2, rbx x19, rsp x28, rbp x29, rsi x1, rdi x0, r8 x4, r9 x5, r10 x10, r11 x11,
 * r12..r15 x20..x23, xmmN vN.  So the first six integer arguments and the floating ones are already where AAPCS64 wants
 * them; the 7th and 8th are loaded from the emulated stack before every call and pushed there again by the prologue.
 * x28 is the x86 stack with its 8-byte slots; sp follows it, rounded down to 16.  x12..x17 are scratch. */
static const int A_R[16] = {9, 3, 2, 19, 28, 29, 1, 0, 4, 5, 10, 11, 20, 21, 22, 23};
static int na_mask(u64 v, int w);                 /* lpcc_irarm64.inc: the bitmask immediate, or -1 */
typedef struct { u8 *p; int n, cap; } ABuf;
static ABuf aout;
static void aw(uint32_t w) {
    if (aout.n + 4 > aout.cap) { aout.cap = aout.cap ? aout.cap * 2 : 1 << 14; aout.p = realloc(aout.p, (size_t)aout.cap); if (!aout.p) abort(); }
    for (int i = 0; i < 4; i++) aout.p[aout.n++] = (u8)(w >> (8 * i));
}
static void a_rrr(uint32_t op, int d, int n, int m) { aw(op | (uint32_t)m << 16 | (uint32_t)n << 5 | (uint32_t)d); }
static void a_mov(int w, int d, int m) { a_rrr(w ? 0xAA0003E0u : 0x2A0003E0u, d, 0, m); }
static void a_imm(int d, i64 v) {
    u64 u = (u64)v;
    if (v < 0 && v >= -65536) { aw(0x92800000u | (uint32_t)((~u & 0xffff) << 5) | (uint32_t)d); return; }
    aw(0xD2800000u | (uint32_t)((u & 0xffff) << 5) | (uint32_t)d);
    for (int h = 1; h < 4; h++) if ((u >> (16 * h)) & 0xffff) aw(0xF2800000u | (uint32_t)h << 21 | (uint32_t)(((u >> (16 * h)) & 0xffff) << 5) | (uint32_t)d);
}
static void a_bfm(uint32_t op, int d, int n, int immr, int imms) { aw(op | (uint32_t)immr << 16 | (uint32_t)imms << 10 | (uint32_t)n << 5 | (uint32_t)d); }
/* The real sp only has to stay at or below x28, x86's rsp, so that nothing writes over what is there (a call may come with sp far
 * below: the callee takes its x28 from it).  It is put SLACK bytes under, and pushes then go without moving it. */
#define SLACK 64
static int a_pushed;                         /* bytes pushed since sp was last put */
static void a_sp(void) { a_pushed = 0; aw(0xD1000000u | SLACK << 10 | 28u << 5 | 16u); aw(0x927CEE10u); aw(0x9100021Fu); }          /* sp = (x28 - SLACK) & ~15 */
static void a_adj(int sub, int d, int n, int imm) { aw((sub ? 0xD1000000u : 0x91000000u) | (uint32_t)imm << 10 | (uint32_t)n << 5 | (uint32_t)d); }
static void a_push(int r) { if ((a_pushed += 8) > SLACK) { a_sp(); a_pushed = 8; } aw(0xF81F8C00u | 28u << 5 | (uint32_t)r); }          /* str r, [x28, #-8]! */
static void a_pop(int r) { if (a_pushed > 0) a_pushed -= 8; aw(0xF8408400u | 28u << 5 | (uint32_t)r); }          /* ldr r, [x28], #8 */
static void a_pair(uint32_t op, int r1, int r2, int n, int off) { aw(op | (uint32_t)((off / 8) & 127) << 15 | (uint32_t)r2 << 10 | (uint32_t)n << 5 | (uint32_t)r1); }
/* ns: stack slots of the parameters; rn: how many of them arrive in x6, x7 */
static int a_call_ns, a_call_rn;
static int a_fp, a_fp_used;                  /* d8-d15 are saved only in a function that writes v8-v15 */
static void a_prologue(int ns, int rn) {
    a_pair(0xA9800000u, 29, 30, 31, -96);                        /* stp x29, x30, [sp, #-96]! */
    aw(0xF9000000u | 2u << 10 | 31u << 5 | 28u);                 /* str x28, [sp, #16] */
    for (int i = 0; a_fp && i < 4; i++) a_pair(0x6D000000u, 8 + 2 * i, 9 + 2 * i, 31, 32 + 16 * i);
    a_adj(0, 29, 31, 0);                                         /* mov x29, sp */
    a_adj(0, 28, 31, 0);
    int k = 8 * ((ns < 2 ? 2 : ns) + 1);
    if (k % 16 != 8) k += 8;
    a_adj(1, 28, 28, k); a_sp();                                 /* [return address] [the slots as x86 has them] */
    aw(0xF900001Fu | 28u << 5);
    if (!ns) return;
    for (int i = 0; i < ns; i++) {
        if (i < rn) aw(0xF9000000u | (uint32_t)(i + 1) << 10 | 28u << 5 | (uint32_t)(6 + i));
        else {
            aw(0xF9400000u | (uint32_t)(12 + i - rn) << 10 | 29u << 5 | 14u);     /* the caller's sp is x29 + 96 */
            aw(0xF9000000u | (uint32_t)(i + 1) << 10 | 28u << 5 | 14u);
        }
    }
}
static int a_fn_ns;
static void a_epilogue(void) {
    a_mov(1, 0, 9); a_mov(1, 1, 2);                             /* rax:rdx is x0:x1 to AAPCS64 */
    int k = 8 * ((a_fn_ns < 2 ? 2 : a_fn_ns) + 1);
    if (k % 16 != 8) k += 8;
    a_adj(0, 16, 28, k); aw(0x9100021Fu);                        /* sp = the save area */
    for (int i = 0; a_fp && i < 4; i++) a_pair(0x6D400000u, 8 + 2 * i, 9 + 2 * i, 31, 32 + 16 * i);
    aw(0xF9400000u | 2u << 10 | 31u << 5 | 28u);
    aw(0xA8C00000u | 12u << 15 | 30u << 10 | 31u << 5 | 29u);    /* ldp x29, x30, [sp], #96 */
    aw(0xD65F03C0u);
}

typedef struct { int mem, reg, base, idx, sc, rip; i64 disp; int lab; Id *sym; i64 off; } XOp;
typedef struct { int at, target; int cond; } ABr;               /* cond: -1 b, -2 adr, else b.cond */
static VEC(ABr) abr;
static VEC(Fix) afix;

static void a_symaddr(int r, Id *sym) {                          /* r = &sym; the object writer relocates the two words */
    Fix f = {aout.n, sym, 11, 0};
    VPUSH(afix, f);
    aw(0x90000000u | (uint32_t)r); aw(0x91000000u | (uint32_t)r << 5 | (uint32_t)r);
}
/* the address of a memory operand, as base register + an offset a load or store of `size` bytes can hold */
static int a_addr(XOp *o, int size, int *off) {
    int b;
    i64 d = o->disp;
    *off = 0;
    if (o->rip == 2) { a_symaddr(16, o->sym); b = 16; d = o->off; }
    else if (o->rip == 1) { ABr r = {aout.n, o->lab, -2}; VPUSH(abr, r); aw(0x10000010u); b = 16; d = 0; }
    else if (o->base < 0) { a_imm(16, 0); b = 16; }
    else b = A_R[o->base];
    if (o->idx >= 0) { aw(0x8B000000u | (uint32_t)A_R[o->idx] << 16 | (uint32_t)o->sc << 10 | (uint32_t)b << 5 | 16u); b = 16; }
    if (d >= 0 && d % size == 0 && d / size < 4096) *off = (int)d;
    else if (d >= -256 && d < 256) *off = (int)d;
    else { a_imm(17, d); a_rrr(0x8B000000u, 16, b, 17); b = 16; }
    return b;
}
/* op: the unsigned-offset form of a load or store */
static void a_ls(uint32_t op, int size, int rt, XOp *o) {
    if (!o->rip && o->base >= 0 && o->idx >= 0 && !o->disp && (!o->sc || 1 << o->sc == size)) {          /* [base, index, lsl #n] */
        aw((op & ~0x01000000u) | 0x00206800u | (o->sc ? 1u << 12 : 0) | (uint32_t)A_R[o->idx] << 16 | (uint32_t)A_R[o->base] << 5 | (uint32_t)rt);
        return;
    }
    int off, b = a_addr(o, size, &off);
    if (off >= 0 && off % size == 0) aw(op | (uint32_t)(off / size) << 10 | (uint32_t)b << 5 | (uint32_t)rt);
    else aw((op & ~0x01000000u) | (uint32_t)(off & 511) << 12 | (uint32_t)b << 5 | (uint32_t)rt);
}
static uint32_t ldop(int bits) { return bits == 8 ? 0x39400000u : bits == 16 ? 0x79400000u : bits == 32 ? 0xB9400000u : 0xF9400000u; }
static uint32_t stop_(int bits) { return bits == 8 ? 0x39000000u : bits == 16 ? 0x79000000u : bits == 32 ? 0xB9000000u : 0xF9000000u; }
/* the register that holds the value of an r/m operand (loaded into tmp when it is in memory) */
static int a_val(XOp *o, int bits, int tmp) {
    if (!o->mem) return A_R[o->reg];
    a_ls(ldop(bits), bits / 8, tmp, o);
    return tmp;
}
static void a_wrote(XOp *o) { if (!o->mem && o->reg == RSP) a_sp(); }
/* what set the flags: x86's CF means "borrow" after cmp and sub (ARM's C is its opposite), "carry" after add (the same), and is 0
 * after and / or / xor / test.  FL_SHIFT: as after test, but x86 has a bit of the value in CF, which is not made here.
 * FL_NONE: a multiply or divide, whose flags are not made here. */
enum { FL_SUB, FL_FLOAT, FL_ADD, FL_LOGIC, FL_NONE, FL_SHIFT };
static int a_float_flags;
/* kind: the /n of the 81 group: add 0, or 1, and 4, sub 5, xor 6, cmp 7 */
static void a_alu(int kind, int bits, int d, int n, int m) {
    uint32_t sf = bits == 64 ? 0x80000000u : 0;
    if (kind == 2 || kind == 3) {                                  /* adc / sbb */
        int was = a_float_flags;
        if (bits < 32) fail(0, "aarch64: unsupported 8/16-bit add with carry");
        if (was == FL_LOGIC) kind = kind == 2 ? 0 : 5;
        else if (kind == 2 && was == FL_ADD) { a_rrr(0x3A000000u | sf, d, n, m); return; }
        else if (kind == 3 && was == FL_SUB) { a_rrr(0x7A000000u | sf, d, n, m); return; }
        else if (was == FL_SUB || was == FL_ADD) {                  /* the carry of the other kind: as a number */
            aw(0x9A9F07E0u | (uint32_t)((was == FL_SUB ? 3 : 2) ^ 1) << 12 | 16u);
            a_rrr((kind == 2 ? 0x0B000000u : 0x4B000000u) | sf, d, n, m);
            a_rrr((kind == 2 ? 0x0B000000u : 0x4B000000u) | sf, d, d, 16);
            a_float_flags = FL_NONE;
            return;
        } else fail(0, "aarch64: unsupported add with carry");
    }
    a_float_flags = kind == 0 ? FL_ADD : kind == 5 || kind == 7 ? FL_SUB : FL_LOGIC;
    if (bits < 32) {                 /* in the top bits, so the flags are those of the narrow operation; the rest of d is kept */
        a_bfm(0x53000000u, 16, n, bits, bits - 1); a_bfm(0x53000000u, 17, m, bits, bits - 1);
        a_alu(kind, 32, 16, 16, 17);
        if (kind != 7) { a_bfm(0x53000000u, 16, 16, 32 - bits, 31); a_bfm(0xB3400000u, d, 16, 0, bits - 1); }
        return;
    }
    if (kind == 0) a_rrr(0x2B000000u | sf, d, n, m);
    else if (kind == 5) a_rrr(0x6B000000u | sf, d, n, m);
    else if (kind == 7) a_rrr(0x6B000000u | sf, 31, n, m);
    else if (kind == 4) a_rrr(0x6A000000u | sf, d, n, m);
    else { a_rrr((kind == 1 ? 0x2A000000u : 0x4A000000u) | sf, d, n, m); a_rrr(0x6A000000u | sf, 31, d, d); }
}
/* r = r <kind> v in one instruction, if v fits one.  A negative v adds what would be subtracted (and the other way round):
 * the flags come out the same, the carry included */
static int a_alu_imm(int kind, int bits, int r, i64 v) {
    uint32_t sf = bits == 64 ? 0x80000000u : 0, rn = (uint32_t)r << 5, rd = (uint32_t)(kind == 7 ? 31 : r);
    if (kind == 0 || kind == 5 || kind == 7) {
        i64 m = v < 0 ? -v : v;
        uint32_t sh = 0;
        if (m >= 4096 && !(m & 4095) && m < 1 << 24) { m >>= 12; sh = 1u << 22; }
        if (m < 0 || m >= 4096) return 0;
        int sb = (kind != 0) ^ (v < 0);
        aw(sf | (sb ? 0x71000000u : 0x31000000u) | sh | (uint32_t)m << 10 | rn | rd);
        a_float_flags = kind == 0 ? FL_ADD : FL_SUB;
        return 1;
    }
    if (kind != 1 && kind != 4 && kind != 6) return 0;
    int mask = na_mask((u64)v, bits);
    if (mask < 0) return 0;
    aw(sf | (kind == 4 ? 0x72000000u : kind == 1 ? 0x32000000u : 0x52000000u) | (uint32_t)mask << 10 | rn | rd);
    if (kind != 4) a_rrr(0x6A000000u | sf, 31, r, r);
    a_float_flags = FL_LOGIC;
    return 1;
}
/* dst = dst <kind> src, where either side may be memory */
static void a_binop(int kind, int bits, XOp *dst, int srcreg) {
    if (!dst->mem) { a_alu(kind, bits, A_R[dst->reg], A_R[dst->reg], srcreg); if (kind != 7) a_wrote(dst); return; }
    if (srcreg == 16 || srcreg == 17) { a_mov(1, 14, srcreg); srcreg = 14; }
    a_ls(ldop(bits), bits / 8, 13, dst);
    a_alu(kind, bits, 13, 13, srcreg);
    if (kind != 7) a_ls(stop_(bits), bits / 8, 13, dst);
}
static int a_cond(int cc) {
    static const int ic[16] = {6, 7, 3, 2, 0, 1, 9, 8, 4, 5, -1, -1, 11, 10, 13, 12};
    static const int fc[16] = {-1, -1, 11, 10, 0, 1, 13, 12, -1, -1, 6, 7, -1, -1, -1, -1};
    int c = a_float_flags == FL_FLOAT ? fc[cc] : ic[cc];
    if (a_float_flags == FL_ADD) c = cc == 2 ? 2 : cc == 3 ? 3 : cc == 6 || cc == 7 ? -1 : c;
    if (a_float_flags == FL_LOGIC) c = cc == 6 ? 0 : cc == 7 ? 1 : cc == 2 || cc == 3 ? cc : c;    /* C = 0: x86's below never (ARM cs), above-or-equal always (cc) */
    if (a_float_flags == FL_SHIFT) c = cc == 6 ? 0 : cc == 7 ? 1 : cc == 2 || cc == 3 ? -1 : c;
    if (a_float_flags == FL_NONE) c = -1;
    if (c < 0) fail(0, "aarch64: unsupported condition %d", cc);
    return c;
}
static void a_cset(int rd, int cond) { aw(0x9A9F07E0u | (uint32_t)(cond ^ 1) << 12 | (uint32_t)rd); }
static void a_call(int target) {                                  /* target < 0: a symbol, patched by the linker */
    if (a_call_rn) {
        aw(0xF9400000u | 28u << 5 | 6u);
        aw(0xF9400000u | 1u << 10 | 28u << 5 | 7u);
    }
    if (a_call_ns > a_call_rn) {                                  /* what does not fit in registers goes where AAPCS64 looks for it */
        int bytes = 8 * (a_call_ns - a_call_rn);
        a_adj(1, 16, 28, (bytes + 15) & ~15);
        a_bfm(0xD3400000u, 14, 16, 4, 63); a_bfm(0xD3400000u, 16, 14, 60, 59);        /* x16 &= ~15 */
        for (int i = a_call_rn; i < a_call_ns; i++) {
            aw(0xF9400000u | (uint32_t)i << 10 | 28u << 5 | 14u);
            aw(0xF9000000u | (uint32_t)(i - a_call_rn) << 10 | 16u << 5 | 14u);
        }
        aw(0x9100021Fu);                                          /* mov sp, x16 */
        a_pushed = SLACK;
    }
    a_call_ns = a_call_rn = 0;
    if (target >= 0) aw(0xD63F0000u | (uint32_t)target << 5);
}

static const u8 *x_code;
static int x_i, x_base;
static int x_byte(void) { return x_code[x_i++]; }
static i64 x_imm(int n) {
    u64 v = 0;
    for (int k = 0; k < n; k++) v |= (u64)x_byte() << (8 * k);
    if (n < 8 && (v >> (8 * n - 1)) & 1) v |= ~(u64)0 << (8 * n);
    return (i64)v;
}
static int x_lab_at(int pos) {                                    /* the label of the rel32 that starts at pos, or -1 */
    for (int i = 0; i < fixl.n; i += 2) if (fixl.a[i] == pos) return fixl.a[i + 1];
    return -1;
}
static Fix *x_fix_at(int pos) {
    for (int i = fn_fixs0; i < fixs.n; i++) if (fixs.a[i].pos == pos) return &fixs.a[i];
    return NULL;
}
/* ModRM (+SIB, displacement); tail = bytes of immediate that follow it */
static int x_modrm(int rex, XOp *o, int tail) {
    int m = x_byte(), mod = m >> 6, reg = ((m >> 3) & 7) | ((rex & 4) << 1), rm = m & 7;
    memset(o, 0, sizeof *o);
    o->idx = -1; o->base = -1;
    if (mod == 3) { o->reg = rm | ((rex & 1) << 3); return reg; }
    o->mem = 1;
    if (rm == 4) {
        int s = x_byte(), ix = ((s >> 3) & 7) | ((rex & 2) << 2), b = s & 7;
        o->sc = s >> 6;
        if (ix != 4) o->idx = ix;
        if (b == 5 && mod == 0) o->disp = x_imm(4);
        else o->base = b | ((rex & 1) << 3);
    } else if (rm == 5 && mod == 0) {
        int pos = x_base + x_i;
        int l = x_lab_at(pos);
        Fix *f = x_fix_at(pos);
        i64 d = x_imm(4);
        if (l >= 0) { o->rip = 1; o->lab = l; }
        else if (f) { o->rip = 2; o->sym = f->lab; o->off = f->kind == 3 ? f->off + tail : 0; }
        else fail(0, "aarch64: a rip-relative operand without a symbol (%d)", (int)d);
        return reg;
    } else o->base = rm | ((rex & 1) << 3);
    if (mod == 1) o->disp = x_imm(1);
    else if (mod == 2) o->disp = x_imm(4);
    return reg;
}

static void a_sse(int pre, int op, int rex) {
    XOp o;
    int w = (rex >> 3) & 1, x = x_modrm(rex, &o, op == 0x70);
    if (x >= 8) a_fp_used = 1;
    uint32_t dbl = pre == 0xF2 ? 0x00400000u : 0;
    if ((op == 0x57 || (op == 0xEF && pre == 0x66)) && !o.mem && o.reg == x) {    /* cleared only to break x86's partial-register */
        const u8 *q = x_code + x_i;                                             /* dependency before cvtsi2ss / sd: scvtf writes it all */
        if (*q == 0xF2 || *q == 0xF3) {
            int r = (q[1] & 0xF0) == 0x40 ? q[1] : 0;
            q += r ? 2 : 1;
            if (q[0] == 0x0F && q[1] == 0x2A && (((q[2] >> 3) & 7) | ((r & 4) << 1)) == x) return;
        }
    }
    int scalar = pre == 0xF2 || pre == 0xF3, sz = pre == 0xF2 ? 8 : pre == 0xF3 ? 4 : 16;
    int src = o.mem ? 16 : o.reg;                                   /* v16 is scratch */
    if (op == 0x10 || op == 0x28 || (op == 0x6F && pre != 0)) {
        if (op == 0x6F) sz = 16;
        if (o.mem) a_ls(sz == 4 ? 0xBD400000u : sz == 8 ? 0xFD400000u : 0x3DC00000u, sz, x, &o);
        else if (op == 0x10 && scalar) aw(0x1E204000u | dbl | (uint32_t)o.reg << 5 | (uint32_t)x);
        else a_rrr(0x4EA01C00u, x, o.reg, o.reg);
    } else if (op == 0x11 || op == 0x29 || (op == 0x7F && pre != 0)) {
        if (op == 0x7F) sz = 16;
        if (o.mem) a_ls(sz == 4 ? 0xBD000000u : sz == 8 ? 0xFD000000u : 0x3D800000u, sz, x, &o);
        else if (op == 0x11 && scalar) aw(0x1E204000u | dbl | (uint32_t)x << 5 | (uint32_t)o.reg);
        else a_rrr(0x4EA01C00u, o.reg, x, x);
    } else if (op == 0x6E && pre == 0x66) {                         /* movd / movq xmm, r/m */
        if (o.mem) a_ls(w ? 0xFD400000u : 0xBD400000u, w ? 8 : 4, x, &o);
        else aw((w ? 0x9E670000u : 0x1E270000u) | (uint32_t)A_R[o.reg] << 5 | (uint32_t)x);
    } else if (op == 0x7E && pre == 0x66) {                         /* movd / movq r/m, xmm */
        if (o.mem) a_ls(w ? 0xFD000000u : 0xBD000000u, w ? 8 : 4, x, &o);
        else aw((w ? 0x9E660000u : 0x1E260000u) | (uint32_t)x << 5 | (uint32_t)A_R[o.reg]);
    } else if (op == 0x7E && pre == 0xF3) {
        if (o.mem) a_ls(0xFD400000u, 8, x, &o);
        else aw(0x1E604000u | (uint32_t)o.reg << 5 | (uint32_t)x);
    } else if (op == 0x70 && pre == 0x66) {                         /* pshufd, through v17 */
        if (o.mem) a_ls(0x3DC00000u, 16, 16, &o);
        int sel = x_byte();
        for (int i = 0; i < 4; i++) aw(0x6E000400u | (uint32_t)(i << 3 | 4) << 16 | (uint32_t)((sel >> (2 * i)) & 3) << 13 | (uint32_t)src << 5 | 17u);
        a_rrr(0x4EA01C00u, x, 17, 17);
    } else if (op == 0xD6 && pre == 0x66) {
        if (o.mem) a_ls(0xFD000000u, 8, x, &o);
        else aw(0x1E604000u | (uint32_t)x << 5 | (uint32_t)o.reg);
    } else if (op == 0x2A && scalar) {                              /* cvtsi2ss / sd */
        int r = a_val(&o, w ? 64 : 32, 12);
        aw(0x1E220000u | (w ? 0x80000000u : 0) | dbl | (uint32_t)r << 5 | (uint32_t)x);
    } else if ((op == 0x2C || op == 0x2D) && scalar) {              /* cvt(t)ss2si / sd2si */
        if (o.mem) a_ls(pre == 0xF2 ? 0xFD400000u : 0xBD400000u, sz, 16, &o);
        aw((op == 0x2C ? 0x1E380000u : 0x1E200000u) | (w ? 0x80000000u : 0) | dbl | (uint32_t)src << 5 | (uint32_t)A_R[x]);
    } else if (op == 0x2E || op == 0x2F) {                          /* (u)comiss / sd */
        if (o.mem) a_ls(pre == 0x66 ? 0xFD400000u : 0xBD400000u, pre == 0x66 ? 8 : 4, 16, &o);
        aw(0x1E202000u | (pre == 0x66 ? 0x00400000u : 0) | (uint32_t)src << 16 | (uint32_t)x << 5);
        a_float_flags = 1;
    } else {
        if (o.mem) a_ls(sz == 4 ? 0xBD400000u : sz == 8 ? 0xFD400000u : 0x3DC00000u, sz, 16, &o);
        if (op == 0x5A && scalar) aw((pre == 0xF2 ? 0x1E624000u : 0x1E22C000u) | (uint32_t)src << 5 | (uint32_t)x);
        else if (op == 0x51 && scalar) aw(0x1E21C000u | dbl | (uint32_t)src << 5 | (uint32_t)x);
        else if ((op == 0x58 || op == 0x59 || op == 0x5C || op == 0x5E || op == 0x5D || op == 0x5F) && scalar) {
            uint32_t k = op == 0x58 ? 0x1E202800u : op == 0x59 ? 0x1E200800u : op == 0x5C ? 0x1E203800u : op == 0x5E ? 0x1E201800u : op == 0x5D ? 0x1E205800u : 0x1E204800u;
            a_rrr(k | dbl, x, x, src);
        } else if ((op == 0x58 || op == 0x59 || op == 0x5C || op == 0x5E) && (pre == 0 || pre == 0x66)) {
            uint32_t k = op == 0x58 ? 0x4E20D400u : op == 0x59 ? 0x6E20DC00u : op == 0x5C ? 0x4EA0D400u : 0x6E20FC00u;
            a_rrr(k | (pre == 0x66 ? 0x00400000u : 0), x, x, src);
        } else if (op == 0x57 || (op == 0xEF && pre == 0x66)) a_rrr(0x6E201C00u, x, x, src);
        else if (op == 0x54) a_rrr(0x4E201C00u, x, x, src);
        else if (op == 0x56) a_rrr(0x4EA01C00u, x, x, src);
        else if (op == 0x14 && pre == 0) a_rrr(0x4E803800u, x, x, src);      /* unpcklps */
        else fail(0, "aarch64: unsupported SSE instruction %02x 0f %02x", pre, op);
    }
}

static void a_insn(void) {
    int pre = 0, rex = 0, op;
    for (;;) {
        op = x_byte();
        if (op == 0x66 || op == 0xF2 || op == 0xF3) pre = op;
        else if ((op & 0xF0) == 0x40) rex = op;
        else break;
    }
    int w = (rex >> 3) & 1, bits = w ? 64 : pre == 0x66 ? 16 : 32;
    XOp o;
    if (op == 0x0F) {
        op = x_byte();
        if (op >= 0x80 && op <= 0x8F) {
            int l = x_lab_at(x_base + x_i);
            x_imm(4);
            if (l < 0) fail(0, "aarch64: a jump without a label");
            ABr r = {aout.n, l, a_cond(op & 15)};
            VPUSH(abr, r);
            aw(0x54000000u);
        } else if (op >= 0x90 && op <= 0x9F) {
            x_modrm(rex, &o, 0);
            int c = a_cond(op & 15);
            a_cset(12, c);
            if (o.mem) a_ls(0x39000000u, 1, 12, &o);
            else a_bfm(0xB3400000u, A_R[o.reg], 12, 0, 7);
        } else if (op >= 0x40 && op <= 0x4F) {
            int reg = x_modrm(rex, &o, 0), c = a_cond(op & 15), v = a_val(&o, bits, 12);
            a_rrr((w ? 0x9A800000u : 0x1A800000u) | (uint32_t)c << 12, A_R[reg], v, A_R[reg]);
        } else if (op == 0xB6 || op == 0xB7 || op == 0xBE || op == 0xBF) {
            int reg = x_modrm(rex, &o, 0), sb = op & 1 ? 16 : 8, sign = op >= 0xBE;
            if (o.mem) {
                uint32_t l = !sign ? ldop(sb) : sb == 8 ? (w ? 0x39800000u : 0x39C00000u) : (w ? 0x79800000u : 0x79C00000u);
                a_ls(l, sb / 8, A_R[reg], &o);
            } else a_bfm(sign ? (w ? 0x93400000u : 0x13000000u) : 0x53000000u, A_R[reg], A_R[o.reg], 0, sb - 1);
        } else if (op == 0xAF) {
            int reg = x_modrm(rex, &o, 0), v = a_val(&o, bits, 12);
            a_rrr(w ? 0x9B007C00u : 0x1B007C00u, A_R[reg], A_R[reg], v);
            a_float_flags = FL_NONE;
        } else if (op >= 0xC8 && op <= 0xCF) {
            int r = A_R[(op & 7) | ((rex & 1) << 3)];
            aw((w ? 0xDAC00C00u : 0x5AC00800u) | (uint32_t)r << 5 | (uint32_t)r);
        } else if (op == 0xBC || op == 0xBD) {
            int reg = x_modrm(rex, &o, 0), v = a_val(&o, bits, 12);
            if (op == 0xBC) { aw((w ? 0xDAC00000u : 0x5AC00000u) | (uint32_t)v << 5 | 12u); aw((w ? 0xDAC01000u : 0x5AC01000u) | 12u << 5 | (uint32_t)A_R[reg]); }
            else { aw((w ? 0xDAC01000u : 0x5AC01000u) | (uint32_t)v << 5 | 12u); a_imm(13, w ? 63 : 31); a_rrr(w ? 0xCB000000u : 0x4B000000u, A_R[reg], 13, 12); }
        } else if (op == 0x1F) {                                   /* a nop: it says where a call's stack arguments go */
            int m = x_byte();
            if (m != 0x80) fail(0, "aarch64: unsupported nop");
            a_call_ns = x_byte(); a_call_rn = x_byte(); x_byte(); x_byte();
        } else a_sse(pre, op, rex);
        return;
    }
    if (op < 0x40 && (op & 7) < 4) {          /* add or and sub xor cmp, both directions */
        static const int kind_of[8] = {0, 1, -1, -1, 4, 5, 6, 7};
        int kind = kind_of[op >> 3], reg = x_modrm(rex, &o, 0);
        if (kind < 0) fail(0, "aarch64: unsupported opcode %02x", op);
        if (!(op & 1)) bits = 8;
        if (!(op & 2)) a_binop(kind, bits, &o, A_R[reg]);
        else {
            int v = a_val(&o, bits, 12);
            a_alu(kind, bits, A_R[reg], A_R[reg], v);
            if (reg == RSP && kind != 7) a_sp();
        }
        return;
    }
    switch (op) {
    case 0x80: case 0x81: case 0x83: {
        int ilen = op != 0x81 ? 1 : bits == 16 ? 2 : 4;
        if (op == 0x80) bits = 8;
        int kind = x_modrm(rex, &o, ilen) & 7;
        i64 v = x_imm(ilen);
        if (!o.mem && bits >= 32 && a_alu_imm(kind, bits, A_R[o.reg], v)) { if (kind != 7) a_wrote(&o); break; }
        a_imm(15, v);
        a_binop(kind, bits, &o, 15);
        break;
    }
    case 0x88: case 0x89: {
        int reg = x_modrm(rex, &o, 0), b = op == 0x88 ? 8 : bits;
        if (o.mem) a_ls(stop_(b), b / 8, A_R[reg], &o);
        else if (b == 8) a_bfm(0xB3400000u, A_R[o.reg], A_R[reg], 0, 7);
        else if (b == 16) a_bfm(0xB3400000u, A_R[o.reg], A_R[reg], 0, 15);
        else { a_mov(w, A_R[o.reg], A_R[reg]); a_wrote(&o); }
        break;
    }
    case 0x8A: case 0x8B: {
        int reg = x_modrm(rex, &o, 0), b = op == 0x8A ? 8 : bits;
        if (b == 8 || b == 16) { int v = a_val(&o, b, 12); a_bfm(0xB3400000u, A_R[reg], v, 0, b - 1); }
        else if (o.mem) a_ls(ldop(b), b / 8, A_R[reg], &o);
        else a_mov(w, A_R[reg], A_R[o.reg]);
        if (reg == RSP) a_sp();
        break;
    }
    case 0x8D: {
        int reg = x_modrm(rex, &o, 0), off, b;
        if (o.rip == 2 && o.idx < 0 && !o.off && w && reg != RSP) { a_symaddr(A_R[reg], o.sym); break; }
        b = a_addr(&o, 1, &off);
        if (off >= 0) a_adj(0, A_R[reg], b, off);
        else a_adj(1, A_R[reg], b, -off);
        if (!w) a_mov(0, A_R[reg], A_R[reg]);
        if (reg == RSP) a_sp();
        break;
    }
    case 0x63: {
        int reg = x_modrm(rex, &o, 0);
        if (o.mem) a_ls(0xB9800000u, 4, A_R[reg], &o);
        else a_bfm(0x93400000u, A_R[reg], A_R[o.reg], 0, 31);
        break;
    }
    case 0xC6: case 0xC7: {
        int ilen = op == 0xC6 ? 1 : bits == 16 ? 2 : 4;
        x_modrm(rex, &o, ilen);
        i64 v = x_imm(ilen);
        int b = op == 0xC6 ? 8 : bits;
        a_imm(15, b == 32 ? (i64)(uint32_t)v : v);
        if (o.mem) a_ls(stop_(b), b / 8, 15, &o);
        else if (b >= 32) { a_mov(w, A_R[o.reg], 15); a_wrote(&o); }
        else a_bfm(0xB3400000u, A_R[o.reg], 15, 0, b - 1);
        break;
    }
    case 0x69: case 0x6B: {
        int ilen = op == 0x6B ? 1 : 4;
        int reg = x_modrm(rex, &o, ilen);
        i64 imm = x_imm(ilen);
        int v = a_val(&o, bits, 12);
        a_imm(15, imm);
        a_rrr(w ? 0x9B007C00u : 0x1B007C00u, A_R[reg], v, 15);
        a_float_flags = FL_NONE;
        break;
    }
    case 0x84: case 0x85: {
        int b = op == 0x84 ? 8 : bits, reg = x_modrm(rex, &o, 0), v = a_val(&o, b, 12), r = A_R[reg];
        if (b < 32) { a_bfm(0x13000000u, 13, v, 0, b - 1); a_bfm(0x13000000u, 14, r, 0, b - 1); v = 13; r = 14; }
        a_rrr(b == 64 ? 0xEA000000u : 0x6A000000u, 31, v, r);
        a_float_flags = FL_LOGIC;
        break;
    }
    case 0xC1: case 0xD1: case 0xD3: {
        int kind = x_modrm(rex, &o, op == 0xC1) & 7, n = op == 0xC1 ? x_byte() : 1;
        if (bits == 16) {
            int v = a_val(&o, 16, 12), d = o.mem ? 12 : v;
            if (kind == 5) a_bfm(0x53000000u, 13, v, 0, 15);
            else if (kind == 7) a_bfm(0x13000000u, 13, v, 0, 15);
            else { a_bfm(0x53000000u, 13, v, 0, 15); if (kind != 4) a_bfm(0xB3400000u, 13, 13, 48, 15); }    /* rotates: the half twice */
            if (op == 0xD3) a_mov(0, 15, 3); else a_imm(15, n);
            if (kind == 0) a_rrr(0x4B0003E0u, 15, 0, 15);
            a_rrr(kind == 4 ? 0x1AC02000u : kind == 5 ? 0x1AC02400u : kind == 7 ? 0x1AC02800u : 0x1AC02C00u, 13, 13, 15);
            a_bfm(0xB3400000u, d, 13, 0, 15);
            if (o.mem) a_ls(stop_(16), 2, 12, &o);
            a_float_flags = 0;
            break;
        }
        int size = bits, v = a_val(&o, bits, 12), d = o.mem ? 12 : v;
        uint32_t sf = w ? 0x80000000u : 0;
        if (op == 0xD3) {
            if (kind == 0) { a_rrr(0x4B0003E0u, 15, 0, 3); a_rrr(0x1AC02C00u | sf, d, v, 15); }
            else a_rrr((kind == 1 ? 0x1AC02C00u : kind == 4 ? 0x1AC02000u : kind == 5 ? 0x1AC02400u : 0x1AC02800u) | sf, d, v, 3);
        } else {
            n &= size - 1;
            if (kind == 4) a_bfm(w ? 0xD3400000u : 0x53000000u, d, v, (size - n) & (size - 1), size - 1 - n);
            else if (kind == 5) a_bfm(w ? 0xD3400000u : 0x53000000u, d, v, n, size - 1);
            else if (kind == 7) a_bfm(w ? 0x93400000u : 0x13000000u, d, v, n, size - 1);
            else aw((w ? 0x93C00000u : 0x13800000u) | (uint32_t)v << 16 | (uint32_t)(kind == 0 ? (size - n) & (size - 1) : n) << 10 | (uint32_t)v << 5 | (uint32_t)d);
        }
        if (o.mem) a_ls(stop_(bits), bits / 8, 12, &o);
        if (kind >= 4) { a_rrr(w ? 0xEA000000u : 0x6A000000u, 31, d, d); a_float_flags = FL_SHIFT; }    /* a shift leaves the zero and sign flags */
        else a_float_flags = FL_NONE;
        break;
    }
    case 0xF6: case 0xF7: {
        int b = op == 0xF6 ? 8 : bits;
        int save = x_i, kind = (x_code[save] >> 3) & 7;
        int ilen = kind <= 1 ? (b == 8 ? 1 : b == 16 ? 2 : 4) : 0;
        x_modrm(rex, &o, ilen);
        int v = a_val(&o, b, 12);
        uint32_t sf = b == 64 ? 0x80000000u : 0;
        if (kind <= 1) {
            a_imm(15, x_imm(ilen));
            if (b < 32) { a_bfm(0x13000000u, 13, v, 0, b - 1); v = 13; }
            a_rrr(0x6A000000u | sf, 31, v, 15);
            a_float_flags = FL_LOGIC;
        } else if (kind == 2 || kind == 3) {
            int d = o.mem ? 12 : v;
            if (kind == 2) a_rrr(0x2A2003E0u | sf, d, 0, v);
            else { a_rrr(0x6B0003E0u | sf, d, 0, v); a_float_flags = 0; }
            if (o.mem) a_ls(stop_(b), b / 8, 12, &o);
        } else {
            if (b < 32) fail(0, "aarch64: unsupported 8/16-bit multiply or divide");
            a_float_flags = FL_NONE;
            a_mov(w, 12, v);
            if (kind >= 6) {
                a_rrr((kind == 6 ? 0x1AC00800u : 0x1AC00C00u) | sf, 13, 9, 12);
                a_rrr((0x1B008000u | sf) | 9u << 10, 2, 13, 12);
                a_mov(w, 9, 13);
            } else if (w) {
                a_rrr(kind == 4 ? 0x9BC07C00u : 0x9B407C00u, 13, 9, 12);
                a_rrr(0x9B007C00u, 9, 9, 12);
                a_mov(1, 2, 13);
            } else {
                a_rrr(kind == 4 ? 0x9BA07C00u : 0x9B207C00u, 13, 9, 12);
                a_bfm(0xD3400000u, 2, 13, 32, 63);
                a_mov(0, 9, 13);
            }
        }
        break;
    }
    case 0x99:
        if (w) a_bfm(0x93400000u, 2, 9, 63, 63);
        else a_bfm(0x13000000u, 2, 9, 31, 31);
        break;
    case 0x98:
        if (w) a_bfm(0x93400000u, 9, 9, 0, 31);
        else a_bfm(0x13000000u, 9, 9, 0, 15);
        break;
    case 0xFE: case 0xFF: {
        int b = op == 0xFE ? 8 : bits, kind = x_modrm(rex, &o, 0) & 7;
        if (kind <= 1) {
            a_imm(15, 1);
            a_binop(kind == 0 ? 0 : 5, b, &o, 15);
        } else if (kind == 2) {
            int v = a_val(&o, 64, 17);
            a_mov(1, 15, v);
            a_call(15);
            a_mov(1, 9, 0); a_mov(1, 2, 1);
        } else if (kind == 4) {
            int v = a_val(&o, 64, 17);
            aw(0xD61F0000u | (uint32_t)v << 5);
        } else if (kind == 6) a_push(a_val(&o, 64, 12));
        else fail(0, "aarch64: unsupported ff /%d", kind);
        break;
    }
    case 0x68: a_imm(12, x_imm(4)); a_push(12); break;
    case 0x6A: a_imm(12, x_imm(1)); a_push(12); break;
    case 0xC3: a_epilogue(); break;
    case 0xC9: a_mov(1, 28, 29); a_pop(29); break;
    case 0x90: break;
    case 0xE8: {
        int pos = x_base + x_i;
        Fix *f = x_fix_at(pos);
        x_imm(4);
        if (!f) fail(0, "aarch64: a call without a symbol");
        a_call(-1);
        Fix n = {aout.n, f->lab, 10, 0};
        VPUSH(afix, n);
        aw(0x94000000u);
        a_mov(1, 9, 0); a_mov(1, 2, 1);
        break;
    }
    case 0xE9: case 0xEB: {
        int l = op == 0xE9 ? x_lab_at(x_base + x_i) : -1;
        x_imm(op == 0xE9 ? 4 : 1);
        if (l < 0) fail(0, "aarch64: a jump without a label");
        ABr r = {aout.n, l, -1};
        VPUSH(abr, r);
        aw(0x14000000u);
        break;
    }
    case 0xAB: {                                                   /* stos, once or rcx times */
        int sz = w ? 8 : pre == 0x66 ? 2 : 4;
        if (pre == 0xF3) aw(0xB4000000u | 4u << 5 | 3u);
        aw((sz == 8 ? 0xF8000400u : sz == 4 ? 0xB8000400u : 0x78000400u) | (uint32_t)sz << 12 | 9u);
        if (pre == 0xF3) { a_adj(1, 3, 3, 1); aw(0x14000000u | (uint32_t)(-3 & 0x3ffffff)); }
        break;
    }
    case 0xA4: case 0xAA: {                                        /* rep movsb / stosb: rcx bytes */
        int copy = op == 0xA4;
        aw(0xB4000000u | (uint32_t)(copy ? 5 : 4) << 5 | 3u);
        if (copy) aw(0x3840142Cu);                                 /* ldrb w12, [x1], #1 */
        aw(copy ? 0x3800140Cu : 0x38001409u);                      /* strb w12 / w9, [x0], #1 */
        a_adj(1, 3, 3, 1);
        aw(0x14000000u | (uint32_t)((copy ? -4 : -3) & 0x3ffffff));
        break;
    }
    default:
        if (op >= 0x50 && op <= 0x57) a_push(A_R[(op & 7) | ((rex & 1) << 3)]);
        else if (op >= 0x58 && op <= 0x5F) a_pop(A_R[(op & 7) | ((rex & 1) << 3)]);
        else if (op >= 0xB8 && op <= 0xBF) {
            int r = (op & 7) | ((rex & 1) << 3);
            i64 v = x_imm(w ? 8 : 4);
            a_imm(A_R[r], w ? v : (i64)(uint32_t)v);
        } else if (op >= 0xD8 && op <= 0xDF) fail(0, "aarch64: long double is not supported yet");
        else fail(0, "aarch64: unsupported x86 opcode %02x (atomics and inline asm are not supported yet)", op);
    }
}

static uint32_t a_get(int at) { uint32_t w = 0; for (int k = 0; k < 4; k++) w |= (uint32_t)aout.p[at + k] << (8 * k); return w; }
/* are the flags set just before `at` read before they are set again?  Unsure counts as yes. */
static int a_flags_read(int at, const int *map, int start) {
    for (int steps = 0; steps < 64 && at < aout.n; steps++, at += 4) {
        uint32_t w = a_get(at);
        if ((w & 0xFF000000u) == 0x54000000u || (w & 0x1FE00000u) == 0x1A800000u || (w & 0x1FE00000u) == 0x1A000000u) return 1;  /* b.cond, csel, adc */
        if ((w & 0x3F000000u) == 0x2B000000u || (w & 0x3F000000u) == 0x31000000u || (w & 0x7F800000u) == 0x6A000000u ||
            (w & 0x7F800000u) == 0x72000000u || (w & 0xFF20FC07u) == 0x1E202000u) return 0;          /* adds subs ands fcmp */
        if ((w & 0xFC000000u) == 0x94000000u || (w & 0xFE000000u) == 0xD6000000u) return 0;           /* a call, return or jump table */
        if ((w & 0x7E000000u) == 0x34000000u || (w & 0x7E000000u) == 0x36000000u) return 1;           /* cbz, tbz */
        if ((w & 0xFC000000u) == 0x14000000u) {
            int i = 0;
            while (i < abr.n && abr.a[i].at != at) i++;
            if (i == abr.n) return 1;
            int x = labpos.a[abr.a[i].target];
            if (x < start || map[x - start] < 0) return 1;
            at = map[x - start] - 4;
        }
    }
    return 1;
}
/* x86 sets the flags in most instructions, so the translation is full of tst nobody reads: takes those out */
static void a_drop_tests(int *map, int len, int start) {
    int *to = malloc(sizeof(int) * (size_t)(aout.n / 4 + 1));
    if (!to) abort();
    int n = 0;
    for (int at = 0; at < aout.n; at += 4) {
        uint32_t w = a_get(at);
        int dead = (w & 0x7F20001Fu) == 0x6A00001Fu && !a_flags_read(at + 4, map, start);
        to[at / 4] = n;
        if (!dead) n += 4;
    }
    to[aout.n / 4] = n;
    for (int at = 0; at < aout.n; at += 4) if (to[at / 4 + 1] != to[at / 4]) memmove(aout.p + to[at / 4], aout.p + at, 4);
    for (int i = 0; i <= len; i++) if (map[i] >= 0) map[i] = to[map[i] / 4];
    for (int i = 0; i < abr.n; i++) abr.a[i].at = to[abr.a[i].at / 4];
    for (int i = 0; i < afix.n; i++) afix.a[i].pos = to[afix.a[i].pos / 4];
    aout.n = n;
    free(to);
}

/* rewrite code[start, clen) */
static void a64_function(int start, int ns, int rn) {
    int len = clen - start;
    int *map = malloc(sizeof(int) * (size_t)(len + 1));
    if (!map) abort();
    for (int i = 0; i <= len; i++) map[i] = -1;
    u8 *is_target = calloc((size_t)len + 1, 1);
    if (!is_target) abort();
    for (int i = 0; i < labpos.n; i++) if (labpos.a[i] >= start && labpos.a[i] - start <= len) is_target[labpos.a[i] - start] = 1;
    a_fp = 0;
again:
    a_fp_used = 0;
    aout.n = 0; abr.n = 0; afix.n = 0; a_float_flags = 0;
    x_code = code + start; x_base = start; x_i = 0;
    a_fn_ns = ns; a_call_ns = a_call_rn = 0; a_pushed = SLACK;          /* (the next push puts sp) */
    a_prologue(ns, rn);
    while (x_i < len) {
        if (is_target[x_i]) a_pushed = SLACK;                     /* how far below sp a jump arrives is not known here */
        map[x_i] = aout.n;
        a_insn();
    }
    if (a_fp_used && !a_fp) { a_fp = 1; goto again; }
    map[len] = aout.n;
    a_drop_tests(map, len, start);
    for (int i = 0; i < abr.n; i++) {
        ABr *r = &abr.a[i];
        int x = labpos.a[r->target];
        if (x < start || x - start > len || map[x - start] < 0) fail(0, "aarch64: a label is used but never defined (goto?)");
        int d = map[x - start] - r->at;
        uint32_t old = 0;
        for (int k = 0; k < 4; k++) old |= (uint32_t)aout.p[r->at + k] << (8 * k);
        if (r->cond == -2) old |= (uint32_t)(d & 3) << 29 | (uint32_t)((d >> 2) & 0x7ffff) << 5;
        else if (r->cond == -1) old |= (uint32_t)(d / 4) & 0x3ffffff;
        else old |= (uint32_t)((d / 4) & 0x7ffff) << 5 | (uint32_t)r->cond;
        if (r->cond != -1 && (d < -(1 << 20) || d >= (1 << 20))) fail(0, "aarch64: a function is too large for its branches");
        for (int k = 0; k < 4; k++) aout.p[r->at + k] = (u8)(old >> (8 * k));
    }
    for (int i = 0; i < gotos.n; i++)
        if (gotos.a[i].tid && gotos.a[i].defpos >= start && gotos.a[i].defpos - start <= len && map[gotos.a[i].defpos - start] >= 0)
            gotos.a[i].tid->loff = start + map[gotos.a[i].defpos - start];
    clen = start;
    for (int i = 0; i < aout.n; i++) B(aout.p[i]);
    fixs.n = fn_fixs0;
    for (int i = 0; i < afix.n; i++) { Fix f = afix.a[i]; f.pos += start; VPUSH(fixs, f); }
    fixl.n = 0;
    free(map); free(is_target);
}
