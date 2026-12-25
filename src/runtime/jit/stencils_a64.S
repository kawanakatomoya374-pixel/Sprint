// Copy-and-patch stencils for the Sprint region JIT, AArch64 Linux (AAPCS64). Same idea as stencils.S (x86-64): each stencil is a piece
// of machine code that jit.c copies in bytecode order and patches (tools/jitgen.c turns this object into stencils_a64.h):
//
//   H0..H5   32-bit holes (slot byte offsets, structure offsets, immediates)     HQ  64-bit immediate
//   JIT_T    branch target of a branch stencil       JIT_X   the exit stub a failed guard jumps to
//
// Registers while JIT code runs (callee-saved):  x19 = VM *   x20 = frame base (locals at +0, the operand stack above)
//   x21 = constant pool   x22 = vm->slots   x23 = the current Frame.   Scratch: x0..x15, d0..d7.   Slots are 16 bytes: type word at +0, payload at +8.
//
// Immediates that depend on a hole are built with movz/movk (LDI32/LDI64) and memory offsets use the :lo12: relocation, whose scaled
// imm12 field jit.c fills with the whole offset (up to 32760 for 8-byte accesses). Stencils that are not here are left empty: a region that
// needs one is not compiled (the interpreter runs it). Regenerate stencils_a64.h with `make jit-regen-a64`.

#define T_BOOL 1
#define T_INT 2
#define T_FLOAT 3
#define T_STRING 4
#define T_ARRAY 5
#define T_TABLE 6
#define T_FUNCTION 7
#define T_INSTANCE 9
#define T_CELL 15
#include "layout_a64.h"

.macro ST name
    .section .text.\name,"ax",%progbits
    .p2align 2
    .globl \name
    .type \name,%function
\name:
.endm

.macro LDI32 r, hole                    // x\r = the sign-extended 32-bit hole
    movz w\r, #:abs_g0_nc:\hole
    movk w\r, #:abs_g1:\hole
    sxtw x\r, w\r
.endm
.macro LDU32 r, hole                    // w\r = the 32-bit hole (zero-extended)
    movz w\r, #:abs_g0_nc:\hole
    movk w\r, #:abs_g1:\hole
.endm
.macro LDI64 r, hole                    // x\r = the 64-bit hole
    movz x\r, #:abs_g0_nc:\hole
    movk x\r, #:abs_g1_nc:\hole
    movk x\r, #:abs_g2_nc:\hole
    movk x\r, #:abs_g3:\hole
.endm
.macro SETT hole, t                     // the type word of the frame slot at \hole
    movz x9, #\t
    str x9, [x20, :lo12:\hole]
.endm

// The generational write barrier (gc_wb in sp.h): storing a reference (type word between T_STRING and T_CELL) into an OLD object (mark bits & 6 == 2)
// that is not yet remembered tells the collector through vm->jit_wb(vm, object). The call clobbers every caller-saved register: stencils reload.
.macro WB_CALL objreg, tyreg            // objreg / tyreg hold the object and the value's type word; clobbers x10, x11 (and the rest if the barrier runs)
    ldrb w10, [\objreg, #L_OBJ_MARKED]
    and w10, w10, #6
    cmp w10, #2
    b.ne 70f
    sub x11, \tyreg, #T_STRING
    cmp x11, #(T_CELL - T_STRING)
    b.hi 70f
    mov x1, \objreg
    mov x0, x19
    ldr x16, [x19, #L_VM_JITWB]
    blr x16
70:
.endm

// Barrier stencils for code the region emitter writes by hand (the register path): the object is in x0; x0..x3 and d0/d1 are preserved (the
// callee-saved register pool always is); the flags are not.
.macro WBX
    sub sp, sp, #80
    stp x0, x1, [sp]
    stp x2, x3, [sp, #16]
    stp d0, d1, [sp, #32]
    mov x1, x0
    mov x0, x19
    ldr x16, [x19, #L_VM_JITWB]
    blr x16
    ldp d0, d1, [sp, #32]
    ldp x2, x3, [sp, #16]
    ldp x0, x1, [sp]
    add sp, sp, #80
.endm
ST wbk                                  // the value is known to be a reference
    ldrb w16, [x0, #L_OBJ_MARKED]
    and w16, w16, #6
    cmp w16, #2
    b.ne 71f
    WBX
71:

ST wbm                                  // the value's type word is at frame slot H0
    ldrb w16, [x0, #L_OBJ_MARKED]
    and w16, w16, #6
    cmp w16, #2
    b.ne 71f
    ldr x17, [x20, :lo12:H0]
    sub x17, x17, #T_STRING
    cmp x17, #(T_CELL - T_STRING)
    b.hi 71f
    WBX
71:

// ---- frame: entry, exit ---------------------------------------------------------------------------------
ST entry                                // loop region: x0 = VM, x1 = frame base, x2 = constants, x3 = current Frame
    stp x29, x30, [sp, #-160]!
    stp x19, x20, [sp, #16]
    stp x21, x22, [sp, #32]
    stp x23, x24, [sp, #48]
    stp x25, x26, [sp, #64]
    stp x27, x28, [sp, #80]
    stp d8, d9, [sp, #96]
    stp d10, d11, [sp, #112]
    stp d12, d13, [sp, #128]
    stp d14, d15, [sp, #144]
    mov x19, x0
    mov x20, x1
    mov x21, x2
    mov x23, x3
    mov x4, sp
    str x4, [x19, #L_VM_JRSP]
    ldr x22, [x19, #L_VM_SLOTS]

ST exit                                 // H0 = exit id, HQ = the region that owns the exit table
    LDI64 0, HQ
    str x0, [x19, #L_VM_JCUR]
    ldr x1, [x19, #L_VM_JRSP]
    mov sp, x1
    LDU32 0, H0
    ldp d14, d15, [sp, #144]
    ldp d12, d13, [sp, #128]
    ldp d10, d11, [sp, #112]
    ldp d8, d9, [sp, #96]
    ldp x27, x28, [sp, #80]
    ldp x25, x26, [sp, #64]
    ldp x23, x24, [sp, #48]
    ldp x21, x22, [sp, #32]
    ldp x19, x20, [sp, #16]
    ldp x29, x30, [sp], #160
    ret

ST jmp
    b JIT_T

ST tick                                 // back edge: subtract first; a borrow means the budget was already zero
    ldr x0, [x19, :lo12:H0]
    subs x0, x0, #1
    b.lo 1f
    str x0, [x19, :lo12:H0]
    b JIT_T
1:  str xzr, [x19, :lo12:H0]
    b JIT_X

ST tick1                                // one step of budget for an inlined call
    ldr x0, [x19, :lo12:H0]
    subs x0, x0, #1
    b.lo 1f
    str x0, [x19, :lo12:H0]
    b 2f
1:  str xzr, [x19, :lo12:H0]
    b JIT_X
2:

// ---- guards ------------------------------------------------------------------------------------------------
ST gtag                                 // frame slot H0 must have type word H1
    ldr x0, [x20, :lo12:H0]
    LDI32 1, H1
    cmp x0, x1
    b.ne JIT_X

ST gntag                                // slot H0 must NOT have type word H1
    ldr x0, [x20, :lo12:H0]
    LDI32 1, H1
    cmp x0, x1
    b.eq JIT_X

ST gimm                                 // int payload of frame slot H0 must be H1
    ldr x0, [x20, :lo12:H0+8]
    LDI32 1, H1
    cmp x0, x1
    b.ne JIT_X

ST gnonneg                              // int slot H0 must be non-negative
    ldr x0, [x20, :lo12:H0+8]
    tbnz x0, #63, JIT_X

ST gnz                                  // int slot H0 must be non-zero
    ldr x0, [x20, :lo12:H0+8]
    cbz x0, JIT_X

ST gtag_mod                             // module variable at byte offset H0 must have type word H1
    ldr x0, [x22, :lo12:H0]
    LDI32 1, H1
    cmp x0, x1
    b.ne JIT_X

ST gobj_mod                             // module variable at byte offset H0 must be the object HQ
    ldr x0, [x22, :lo12:H0+8]
    LDI64 1, HQ
    cmp x0, x1
    b.ne JIT_X

ST gobj                                 // slot H0 must hold the object HQ, whose type word is H1
    ldr x0, [x20, :lo12:H0]
    LDI32 1, H1
    cmp x0, x1
    b.ne JIT_X
    ldr x0, [x20, :lo12:H0+8]
    LDI64 1, HQ
    cmp x0, x1
    b.ne JIT_X

ST gi53                                 // int slot H0 must be within +-2^53 (exactly representable as a double)
    ldr x0, [x20, :lo12:H0+8]
    asr x0, x0, #53
    add x0, x0, #1
    cmp x0, #1
    b.hi JIT_X

// ---- moves ------------------------------------------------------------------------------------------------
ST mov                                  // slot H0 <- slot H1
    ldr x0, [x20, :lo12:H1]
    ldr x1, [x20, :lo12:H1+8]
    str x0, [x20, :lo12:H0]
    str x1, [x20, :lo12:H0+8]

ST movk                                 // slot H0 <- constant H1
    ldr x0, [x21, :lo12:H1]
    ldr x1, [x21, :lo12:H1+8]
    str x0, [x20, :lo12:H0]
    str x1, [x20, :lo12:H0+8]

ST ldmod                                // slot H0 <- module variable at byte offset H2
    ldr x0, [x22, :lo12:H2]
    ldr x1, [x22, :lo12:H2+8]
    str x0, [x20, :lo12:H0]
    str x1, [x20, :lo12:H0+8]

ST stmod                                // module variable at byte offset H0 <- slot H2
    ldr x0, [x20, :lo12:H2]
    ldr x1, [x20, :lo12:H2+8]
    str x0, [x22, :lo12:H0]
    str x1, [x22, :lo12:H0+8]

// ---- integer arithmetic: dst H0, a H1, b H2.  forms: rr slot/slot, rk slot/const, kr const/slot; _n: the destination already holds an int tag
.macro IARITH_FORM nm, form, ba, bb, tag
    ST i\nm\()_\form
    ldr x0, [\ba, :lo12:H1+8]
    ldr x1, [\bb, :lo12:H2+8]
    IOP_\nm
.if \tag
    SETT H0, T_INT
.endif
    str x0, [x20, :lo12:H0+8]
.endm
.macro IOP_add
    adds x0, x0, x1
    b.vs JIT_X
.endm
.macro IOP_sub
    subs x0, x0, x1
    b.vs JIT_X
.endm
.macro IOP_mul
    mul x2, x0, x1
    smulh x3, x0, x1
    cmp x3, x2, asr #63
    b.ne JIT_X
    mov x0, x2
.endm
.macro IARITH nm
    IARITH_FORM \nm, rr, x20, x20, 1
    IARITH_FORM \nm, rk, x20, x21, 1
    IARITH_FORM \nm, kr, x21, x20, 1
    IARITH_FORM \nm, rr_n, x20, x20, 0
    IARITH_FORM \nm, rk_n, x20, x21, 0
    IARITH_FORM \nm, kr_n, x21, x20, 0
.endm
IARITH add
IARITH sub
IARITH mul

// bitwise operations and shifts (a count outside 0 .. 63 leaves to the interpreter)
.macro IBIT_FORM nm, form, ba, bb
    ST ib\nm\()_\form
    ldr x0, [\ba, :lo12:H1+8]
    ldr x1, [\bb, :lo12:H2+8]
    IBOP_\nm
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]
.endm
.macro IBOP_and
    and x0, x0, x1
.endm
.macro IBOP_or
    orr x0, x0, x1
.endm
.macro IBOP_xor
    eor x0, x0, x1
.endm
.macro IBOP_shl
    cmp x1, #63
    b.hi JIT_X
    lsl x0, x0, x1
.endm
.macro IBOP_sar
    cmp x1, #63
    b.hi JIT_X
    asr x0, x0, x1
.endm
.macro IBIT nm
    IBIT_FORM \nm, rr, x20, x20
    IBIT_FORM \nm, rk, x20, x21
    IBIT_FORM \nm, kr, x21, x20
.endm
IBIT and
IBIT or
IBIT xor
IBIT shl
IBIT sar

ST ineg
    ldr x0, [x20, :lo12:H1+8]
    negs x0, x0
    b.vs JIT_X
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]
ST ibnot
    ldr x0, [x20, :lo12:H1+8]
    mvn x0, x0
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]
ST fneg
    ldr x0, [x20, :lo12:H1+8]
    eor x0, x0, #0x8000000000000000
    SETT H0, T_FLOAT
    str x0, [x20, :lo12:H0+8]

// floor division and modulo of ints: divisor 0 and -1 leave to the interpreter
.macro IDM_LOAD ba, bb
    ldr x0, [\ba, :lo12:H1+8]
    ldr x1, [\bb, :lo12:H2+8]
    cbz x1, JIT_X
    cmn x1, #1
    b.eq JIT_X
    sdiv x2, x0, x1                     // truncating quotient
    msub x3, x2, x1, x0                 // remainder (sign of the dividend)
.endm
.macro IFDIV_TAIL                       // x2 = quotient, x3 = remainder, x1 = divisor
    cbz x3, 1f
    eor x4, x3, x1
    tbz x4, #63, 1f
    sub x2, x2, #1
1:  SETT H0, T_INT
    str x2, [x20, :lo12:H0+8]
.endm
.macro IMOD_TAIL
    cbz x3, 1f
    eor x4, x3, x1
    tbz x4, #63, 1f
    add x3, x3, x1
1:  SETT H0, T_INT
    str x3, [x20, :lo12:H0+8]
.endm
ST ifdiv_rr
    IDM_LOAD x20, x20
    IFDIV_TAIL
ST ifdiv_rk
    IDM_LOAD x20, x21
    IFDIV_TAIL
ST ifdiv_kr
    IDM_LOAD x21, x20
    IFDIV_TAIL
ST imod_rr
    IDM_LOAD x20, x20
    IMOD_TAIL
ST imod_rk
    IDM_LOAD x20, x21
    IMOD_TAIL
ST imod_kr
    IDM_LOAD x21, x20
    IMOD_TAIL

// x % c and x // c for a constant c > 0 that is not a power of two: multiply by the reciprocal (H2 = c, H3 = shift, HQ = magic); negative x divides
ST imod_m
    ldr x8, [x20, :lo12:H1+8]
    LDI32 10, H2
    tbnz x8, #63, 2f
    LDI64 0, HQ
    umulh x9, x8, x0
    sub x11, x8, x9
    lsr x11, x11, #1
    add x11, x11, x9
    LDU32 12, H3
    lsr x11, x11, x12
    msub x8, x11, x10, x8
    b 3f
2:  sdiv x9, x8, x10
    msub x8, x9, x10, x8
    cbz x8, 3f
    add x8, x8, x10
3:  SETT H0, T_INT
    str x8, [x20, :lo12:H0+8]

ST ifdiv_m
    ldr x8, [x20, :lo12:H1+8]
    LDI32 10, H2
    tbnz x8, #63, 2f
    LDI64 0, HQ
    umulh x9, x8, x0
    sub x11, x8, x9
    lsr x11, x11, #1
    add x11, x11, x9
    LDU32 12, H3
    lsr x11, x11, x12
    b 3f
2:  sdiv x11, x8, x10
    msub x9, x11, x10, x8
    cbz x9, 3f
    sub x11, x11, #1
3:  SETT H0, T_INT
    str x11, [x20, :lo12:H0+8]

// x % 2^k (H2 = 2^k - 1), x // 2^k (H2 = k): an arithmetic mask / shift is the floor semantics
ST imod_p2
    ldr x0, [x20, :lo12:H1+8]
    LDI32 1, H2
    and x0, x0, x1
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]
ST ifdiv_p2
    ldr x0, [x20, :lo12:H1+8]
    LDU32 1, H2
    asr x0, x0, x1
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]

// ---- floats: operand types f/i (an int operand is converted), forms rr rk kr ------------------------------------------
.macro LDF d, t, hole, b
.ifc \t,f
    ldr \d, [\b, :lo12:\hole+8]
.else
    ldr x9, [\b, :lo12:\hole+8]
    scvtf \d, x9
.endif
.endm
.macro FARITH nm, insn, ta, fa, ba, tb, fb, bb
    ST f\nm\()_\ta\tb\()_\fa\fb
    LDF d0, \ta, H1, \ba
    LDF d1, \tb, H2, \bb
    \insn d0, d0, d1
    SETT H0, T_FLOAT
    str d0, [x20, :lo12:H0+8]
    ST f\nm\()_\ta\tb\()_\fa\fb\()_n
    LDF d0, \ta, H1, \ba
    LDF d1, \tb, H2, \bb
    \insn d0, d0, d1
    str d0, [x20, :lo12:H0+8]
.endm
.macro FARITH_ALL nm, insn
    FARITH \nm,\insn,f,r,x20,f,r,x20
    FARITH \nm,\insn,f,r,x20,f,k,x21
    FARITH \nm,\insn,f,k,x21,f,r,x20
    FARITH \nm,\insn,f,r,x20,i,r,x20
    FARITH \nm,\insn,f,r,x20,i,k,x21
    FARITH \nm,\insn,f,k,x21,i,r,x20
    FARITH \nm,\insn,i,r,x20,f,r,x20
    FARITH \nm,\insn,i,r,x20,f,k,x21
    FARITH \nm,\insn,i,k,x21,f,r,x20
.endm
FARITH_ALL add, fadd
FARITH_ALL sub, fsub
FARITH_ALL mul, fmul

// division: a zero divisor (or NaN) is left to the interpreter (it raises the error)
.macro FDIV ta, fa, ba, tb, fb, bb
    ST fdiv_\ta\tb\()_\fa\fb
    LDF d0, \ta, H1, \ba
    LDF d1, \tb, H2, \bb
    fcmp d1, #0.0
    b.eq JIT_X
    fdiv d0, d0, d1
    SETT H0, T_FLOAT
    str d0, [x20, :lo12:H0+8]
    ST fdiv_\ta\tb\()_\fa\fb\()_n
    LDF d0, \ta, H1, \ba
    LDF d1, \tb, H2, \bb
    fcmp d1, #0.0
    b.eq JIT_X
    fdiv d0, d0, d1
    str d0, [x20, :lo12:H0+8]
.endm
FDIV f,r,x20,f,r,x20
FDIV f,r,x20,f,k,x21
FDIV f,k,x21,f,r,x20
FDIV f,r,x20,i,r,x20
FDIV f,r,x20,i,k,x21
FDIV f,k,x21,i,r,x20
FDIV i,r,x20,f,r,x20
FDIV i,r,x20,f,k,x21
FDIV i,k,x21,f,r,x20

ST idiv_rr                              // int / int gives a float; a zero divisor is the interpreter's
    ldr x1, [x20, :lo12:H2+8]
    cbz x1, JIT_X
    ldr x0, [x20, :lo12:H1+8]
    scvtf d0, x0
    scvtf d1, x1
    fdiv d0, d0, d1
    SETT H0, T_FLOAT
    str d0, [x20, :lo12:H0+8]

ST i2f                                  // slot H0 <- float(int slot H1)
    ldr x0, [x20, :lo12:H1+8]
    scvtf d0, x0
    SETT H0, T_FLOAT
    str d0, [x20, :lo12:H0+8]

ST fsqrt                                // a negative x is an error left to the interpreter
    ldr d0, [x20, :lo12:H1+8]
    fcmp d0, #0.0
    b.mi JIT_X
    fsqrt d0, d0
    SETT H0, T_FLOAT
    str d0, [x20, :lo12:H0+8]

// ---- conditional branches (taken to JIT_T): ints ----------------------------------------------------------------
.macro IBR nm, cc, ncc
    ST ibr_\nm\()_t_rr
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H2+8]
    cmp x0, x1
    b.\cc JIT_T
    ST ibr_\nm\()_t_rk
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x21, :lo12:H2+8]
    cmp x0, x1
    b.\cc JIT_T
    ST ibr_\nm\()_f_rr
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H2+8]
    cmp x0, x1
    b.\ncc JIT_T
    ST ibr_\nm\()_f_rk
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x21, :lo12:H2+8]
    cmp x0, x1
    b.\ncc JIT_T
.endm
IBR lt, lt, ge
IBR le, le, gt
IBR gt, gt, le
IBR ge, ge, lt
IBR eq, eq, ne
IBR ne, ne, eq

// ---- conditional branches: floats (NaN compares false except !=) ------------------------------------------------
.macro FBRANCH cond, pol, ta, fa, ba, tb, fb, bb, cc
    ST fbr_\cond\()_\pol\()_\ta\tb\()_\fa\fb
    LDF d0, \ta, H1, \ba
    LDF d1, \tb, H2, \bb
    fcmp d0, d1
    b.\cc JIT_T
.endm
.macro FBRANCH_COND cond, cct, ccf
    FBRANCH \cond,t,f,r,x20,f,r,x20,\cct
    FBRANCH \cond,t,f,r,x20,f,k,x21,\cct
    FBRANCH \cond,t,f,r,x20,i,r,x20,\cct
    FBRANCH \cond,t,f,r,x20,i,k,x21,\cct
    FBRANCH \cond,t,i,r,x20,f,r,x20,\cct
    FBRANCH \cond,t,i,r,x20,f,k,x21,\cct
    FBRANCH \cond,f,f,r,x20,f,r,x20,\ccf
    FBRANCH \cond,f,f,r,x20,f,k,x21,\ccf
    FBRANCH \cond,f,f,r,x20,i,r,x20,\ccf
    FBRANCH \cond,f,f,r,x20,i,k,x21,\ccf
    FBRANCH \cond,f,i,r,x20,f,r,x20,\ccf
    FBRANCH \cond,f,i,r,x20,f,k,x21,\ccf
.endm
FBRANCH_COND lt, mi, pl
FBRANCH_COND le, ls, hi
FBRANCH_COND gt, gt, le
FBRANCH_COND ge, ge, lt
FBRANCH_COND eq, eq, ne
FBRANCH_COND ne, ne, eq

// a bool slot H1: branch when it is true (t) / false (f)
ST bbr_t
    ldr w0, [x20, :lo12:H1+8]
    cbnz w0, JIT_T
ST bbr_f
    ldr w0, [x20, :lo12:H1+8]
    cbz w0, JIT_T

// generic truthiness of slot H1: nil and false are false, everything else is true
ST tbr_t                                // jump when true
    ldr x0, [x20, :lo12:H1]
    cbz x0, 1f
    cmp x0, #T_BOOL
    b.ne JIT_T
    ldr w1, [x20, :lo12:H1+8]
    cbnz w1, JIT_T
1:
ST tbr_f                                // jump when false
    ldr x0, [x20, :lo12:H1]
    cbz x0, JIT_T
    cmp x0, #T_BOOL
    b.ne 1f
    ldr w1, [x20, :lo12:H1+8]
    cbz w1, JIT_T
1:

ST nilbr_t                              // the tag is 0 for nil
    ldr x0, [x20, :lo12:H1]
    cbz x0, JIT_T
ST nilbr_f
    ldr x0, [x20, :lo12:H1]
    cbnz x0, JIT_T

// ---- ranges ---------------------------------------------------------------------------------------------------
// for-range step: state slots H1 (current), H1+16 (stop), H1+32 (step), all ints. Done -> JIT_T, else the current value goes to slot H0.
ST range_next
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H1+24]
    ldr x8, [x20, :lo12:H1+40]
    cmp x8, #0
    b.le 2f
    cmp x0, x1
    b.ge JIT_T
    b 3f
2:  cmp x0, x1
    b.le JIT_T
3:  SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]
    adds x0, x0, x8
    csel x0, x1, x0, vs                 // an overflowing advance clamps to stop
    str x0, [x20, :lo12:H1+8]

ST range_up                             // constant step > 0 (H2)
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H1+24]
    cmp x0, x1
    b.ge JIT_T
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]
    LDI32 2, H2
    adds x0, x0, x2
    csel x0, x1, x0, vs
    str x0, [x20, :lo12:H1+8]

ST range_dn                             // constant step < 0 (H2)
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H1+24]
    cmp x0, x1
    b.le JIT_T
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]
    LDI32 2, H2
    adds x0, x0, x2
    csel x0, x1, x0, vs
    str x0, [x20, :lo12:H1+8]

ST range_up1
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H1+24]
    cmp x0, x1
    b.ge JIT_T
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]
    add x0, x0, #1
    str x0, [x20, :lo12:H1+8]

ST range_dn1
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H1+24]
    cmp x0, x1
    b.le JIT_T
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]
    sub x0, x0, #1
    str x0, [x20, :lo12:H1+8]

// ---- arrays: H3 = offsetof(SArray, len), H4 = offsetof(SArray, data) --------------------------------------------
.macro ELEM_LOAD                        // x0 = array, x1 = index (in range): x2 = type word, x3 = payload of the element
    ldrb w2, [x0, #L_OBJ_XT]            // packed array (note T_BOOL / T_INT / T_FLOAT): 8-byte payloads, the note is the type
    ldr x0, [x0, :lo12:H4]
    sub w4, w2, #1
    cmp w4, #2
    b.ls 1f
    add x4, x0, x1, lsl #4
    ldr x2, [x4]
    ldr x3, [x4, #8]
    b 2f
1:  ldr x3, [x0, x1, lsl #3]
2:
.endm
ST getidx_rr                            // slot H0 <- array(H1)[int(H2)]; out of range -> interpreter (raises)
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H2+8]
    ldr x5, [x0, :lo12:H3]
    cmp x1, x5
    b.hs JIT_X
    ELEM_LOAD
    str x2, [x20, :lo12:H0]
    str x3, [x20, :lo12:H0+8]

ST getidx_rk                            // index is the constant H2
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x21, :lo12:H2+8]
    ldr x5, [x0, :lo12:H3]
    cmp x1, x5
    b.hs JIT_X
    ELEM_LOAD
    str x2, [x20, :lo12:H0]
    str x3, [x20, :lo12:H0+8]

// array stores, as in the x86-64 stencils: a packed array (note T_BOOL / T_INT / T_FLOAT) takes only a value of its own type (anything else is the
// interpreter's: it unpacks); a boxed array takes any value, its element-type note drops to "unknown" when the type differs, and the write barrier runs
.macro SETIDX bv                        // array(H0)[int(H1)] <- the value slot at \bv + H2
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x20, :lo12:H1+8]
    ldr x5, [x0, :lo12:H3]
    cmp x1, x5
    b.hs JIT_X
    ldr x6, [\bv, :lo12:H2]             // the value's type word
    ldrb w7, [x0, #L_OBJ_XT]
    sub w8, w7, #1
    cmp w8, #2
    b.ls 3f
    cmp w7, w6                          // a boxed array: the note drops to "unknown" when the value's type differs
    b.eq 1f
    strb wzr, [x0, #L_OBJ_XT]
1:  WB_CALL x0, x6
    ldr x0, [x20, :lo12:H0+8]           // the barrier may have called C: reload
    ldr x1, [x20, :lo12:H1+8]
    ldr x6, [\bv, :lo12:H2]
    ldr x3, [\bv, :lo12:H2+8]
    ldr x0, [x0, :lo12:H4]
    add x4, x0, x1, lsl #4
    str x6, [x4]
    str x3, [x4, #8]
    b 9f
3:  cmp w7, w6                          // a packed array: only a value of its own type fits
    b.ne JIT_X
    ldr x0, [x0, :lo12:H4]
    ldr x3, [\bv, :lo12:H2+8]
    cmp w6, #T_BOOL
    b.ne 5f
    cmp w3, #0
    cset x3, ne
5:  str x3, [x0, x1, lsl #3]
9:
.endm
ST setidx_rr
    SETIDX x20
ST setidx_rk
    SETIDX x21

// a.append(v): no growth here (len < cap), else the interpreter's. H1 = the array slot, H2 = the value (slot / constant), H3 = len offset, H4 = data,
// H5 = cap offset. The result slot H0 is nil.
.macro AAPPEND bv
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x0, :lo12:H3]              // len
    ldr x2, [x0, :lo12:H5]              // cap
    cmp x1, x2
    b.ge JIT_X
    ldr x6, [\bv, :lo12:H2]             // the value's type word
    ldrb w7, [x0, #L_OBJ_XT]
    sub w8, w7, #1
    cmp w8, #2
    b.ls 5f
    cbnz x1, 6f                         // a boxed array: an empty one takes the value's type (a numeric value would switch it to packed storage: the interpreter's job)
    sub w8, w6, #1
    cmp w8, #2
    b.ls JIT_X
    strb w6, [x0, #L_OBJ_XT]
    b 1f
6:  cmp w7, w6
    b.eq 1f
    strb wzr, [x0, #L_OBJ_XT]
1:  WB_CALL x0, x6
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x0, :lo12:H3]
    ldr x6, [\bv, :lo12:H2]
    ldr x3, [\bv, :lo12:H2+8]
    add x2, x1, #1
    str x2, [x0, :lo12:H3]
    ldr x0, [x0, :lo12:H4]
    add x4, x0, x1, lsl #4
    str x6, [x4]
    str x3, [x4, #8]
    b 9f
5:  cbz x1, 7f                          // a packed array: only a numeric value of its own type (the note is set when it is empty)
    cmp w7, w6
    b.ne JIT_X
    b 8f
7:  sub w8, w6, #1
    cmp w8, #2
    b.hi JIT_X
    strb w6, [x0, #L_OBJ_XT]
8:  add x2, x1, #1
    str x2, [x0, :lo12:H3]
    ldr x0, [x0, :lo12:H4]
    ldr x3, [\bv, :lo12:H2+8]
    cmp w6, #T_BOOL
    b.ne 4f
    cmp w3, #0
    cset x3, ne
4:  str x3, [x0, x1, lsl #3]
9:  str xzr, [x20, :lo12:H0]
    str xzr, [x20, :lo12:H0+8]
.endm
ST aappend_r
    AAPPEND x20
ST aappend_k
    AAPPEND x21

ST alen                                 // slot H0 <- len(array(H1))
    ldr x0, [x20, :lo12:H1+8]
    ldr x0, [x0, :lo12:H3]
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]

// for x in array: state slots H1 (the array), H1+16 (next index, an int). Done -> JIT_T, else the element goes to slot H0.
ST arr_next
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H1+24]
    ldr x5, [x0, :lo12:H3]
    cmp x1, x5
    b.ge JIT_T
    add x6, x1, #1
    str x6, [x20, :lo12:H1+24]
    ELEM_LOAD
    str x2, [x20, :lo12:H0]
    str x3, [x20, :lo12:H0+8]

ST arr_next2
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H1+24]
    ldr x5, [x0, :lo12:H3]
    cmp x1, x5
    b.ge JIT_T
    add x6, x1, #1
    str x6, [x20, :lo12:H1+24]
    SETT H0, T_INT
    str x1, [x20, :lo12:H0+8]
    ELEM_LOAD
    str x2, [x20, :lo12:H0+16]
    str x3, [x20, :lo12:H0+24]

// ---- C helpers (the interpreter's own fast paths): each returns 0 when it does not handle the case, and the instruction then runs in the interpreter
ST hget                                 // slot H0 <- HQ(vm, slot H1, slot H2): table / string / array element
    mov x0, x19
    LDI32 1, H1
    add x1, x20, x1
    LDI32 2, H2
    add x2, x20, x2
    LDI32 3, H0
    add x3, x20, x3
    LDI64 16, HQ
    blr x16
    cbz w0, JIT_X

ST hset                                 // HQ(vm, slot H1, slot H2, slot H3) stores; H0 = the stack top published to the collector
    LDI32 4, H0
    add x4, x20, x4
    str x4, [x19, #L_VM_SP]
    mov x0, x19
    LDI32 1, H1
    add x1, x20, x1
    LDI32 2, H2
    add x2, x20, x2
    LDI32 3, H3
    add x3, x20, x3
    LDI64 16, HQ
    blr x16
    cbz w0, JIT_X

// ---- function units: entered from the interpreter by utramp, called by compiled code with bl --------------------------------------------
// The callee gets a Frame (x23 advances, the callee's return steps it back), its own frame base in x20 and constants in x21 (the caller's are
// saved around the call); returns put the result in the callee slot below the base.
ST utramp                               // function unit, entered from the interpreter: same arguments as entry; JIT_T = ufn
    stp x29, x30, [sp, #-160]!
    stp x19, x20, [sp, #16]
    stp x21, x22, [sp, #32]
    stp x23, x24, [sp, #48]
    stp x25, x26, [sp, #64]
    stp x27, x28, [sp, #80]
    stp d8, d9, [sp, #96]
    stp d10, d11, [sp, #112]
    stp d12, d13, [sp, #128]
    stp d14, d15, [sp, #144]
    mov x19, x0
    mov x20, x1
    mov x21, x2
    mov x23, x3
    mov x4, sp
    str x4, [x19, #L_VM_JRSP]
    ldr x22, [x19, #L_VM_SLOTS]
    bl JIT_T
    ldp d14, d15, [sp, #144]
    ldp d12, d13, [sp, #128]
    ldp d10, d11, [sp, #112]
    ldp d8, d9, [sp, #96]
    ldp x27, x28, [sp, #80]
    ldp x25, x26, [sp, #64]             // the unit returned normally: its frame is popped, the result is below the base
    ldp x23, x24, [sp, #48]
    ldp x21, x22, [sp, #32]
    ldp x19, x20, [sp, #16]
    ldp x29, x30, [sp], #160
    movn w0, #0
    ret

ST ufn                                  // function unit body entry, called by utramp and by ucall
    stp x29, x30, [sp, #-16]!

.macro RET_TAIL                         // x0:x1 = the value
    ldr w2, [x23, #L_FR_KIND]
    cbz w2, 1f
    ldr x0, [x23, #L_FR_UEV]
    ldr x1, [x23, #L_FR_UEV+8]
1:  stur x0, [x20, #-16]
    stur x1, [x20, #-8]
    sub x23, x23, #L_FRAME
    ldr w2, [x19, #L_VM_NFRAMES]
    sub w2, w2, #1
    str w2, [x19, #L_VM_NFRAMES]
    ldp x29, x30, [sp], #16
    ret
.endm

ST ret_r                                // return slot H0
    ldr x0, [x20, :lo12:H0]
    ldr x1, [x20, :lo12:H0+8]
    RET_TAIL

ST ret_k                                // return constant H0
    ldr x0, [x21, :lo12:H0]
    ldr x1, [x21, :lo12:H0+8]
    RET_TAIL

ST ret_nil
    mov x0, xzr
    mov x1, xzr
    RET_TAIL

// Calls of a Sprint function. The checks all happen first (a failed one leaves through JIT_X before anything has happened); the effect then
// pushes the Frame the interpreter would push and calls the callee's compiled entry. On entry: x0 = SFunc *, x2 = JitUnit * (or Proto *).
.macro UC_CHECKS argc                   // leaves x8 = the new base
    ldr w4, [x2, #L_JU_NPARAMS]
    LDU32 5, \argc
    cmp w4, w5
    b.ne JIT_X
    ldr x4, [x19, #L_VM_ILEFT]
    cbz x4, JIT_X
    ldr w5, [x19, #L_VM_NFRAMES]
    ldr w6, [x19, #L_VM_JFMAX]
    cmp w5, w6
    b.ge JIT_X
    LDI32 7, H0
    add x7, x20, x7
    add x8, x7, #16
    ldr x9, [x2, #L_JU_NEED]
    add x9, x9, x8
    ldr x10, [x19, #L_VM_STACK_END]
    cmp x9, x10
    b.hi JIT_X
.endm

.macro UC_EFFECT argc, kind, retq, uevt=xzr, uevp=xzr       // frame->uev = uevt:uevp (0:0 by default)
    ldr x4, [x19, #L_VM_ILEFT]
    sub x4, x4, #1
    str x4, [x19, #L_VM_ILEFT]
    ldrsw x9, [x2, #L_JU_NLOCALS]       // locals beyond the arguments start out nil
    LDU32 10, \argc
    cmp x10, x9
    b.ge 2f
1:  add x12, x8, x10, lsl #4
    stp xzr, xzr, [x12]
    add x10, x10, #1
    cmp x10, x9
    b.lt 1b
2:  LDI64 9, \retq
    str x9, [x23, #L_FR_PC]
    add x23, x23, #L_FRAME
    add w5, w5, #1
    str w5, [x19, #L_VM_NFRAMES]
    str x0, [x23, #L_FR_FN]
    str x8, [x23, #L_FR_BASE]
    mov w9, #\kind
    str w9, [x23, #L_FR_KIND]
    ldr w9, [x19, #L_VM_NDR]
    str w9, [x23, #L_FR_DBASE]
    stp \uevt, \uevp, [x23, #L_FR_UEV]
    ldr x9, [x2, #L_JU_CODE]
    str x9, [x23, #L_FR_PC]
    stp x20, x21, [sp, #-16]!
    mov x20, x8
    ldr x21, [x2, #L_JU_KT]
    ldr x9, [x2, #L_JU_ENTRY]
    blr x9
    ldp x20, x21, [sp], #16
.endm

// CALL with H1 arguments; the callee value is slot H0, the arguments follow.
ST ucall
    ldr x0, [x20, :lo12:H0]
    cmp x0, #T_FUNCTION
    b.ne JIT_X
    ldr x0, [x20, :lo12:H0+8]           // SFunc *
    ldr x1, [x0, #L_SFUNC_PROTO]
    cbz x1, JIT_X
    ldr x2, [x1, #L_PROTO_JUNIT]        // JitUnit *
    cbz x2, JIT_X
    UC_CHECKS H1
    UC_EFFECT H1, 0, HQ

// the same after jh_lua_args, which has checked everything and has filled every local of the callee
ST ucall_v
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x0, #L_SFUNC_PROTO]
    ldr x2, [x1, #L_PROTO_JUNIT]
    LDI32 8, H0
    add x8, x20, x8
    add x8, x8, #16
    ldr w5, [x19, #L_VM_NFRAMES]
    UC_EFFECT 0x7fff, 0, HQ

// method call on an instance: slot H0 = receiver, H1 more arguments, the method value is constant H2 (kt)
.macro UINVOKE kind
    ldr x0, [x21, :lo12:H2+8]
    ldr x1, [x0, #L_SFUNC_PROTO]
    cbz x1, JIT_X
    ldr x2, [x1, #L_PROTO_JUNIT]
    cbz x2, JIT_X
    UC_CHECKS H1+1
    LDU32 10, H1                        // shift slots H1 .. 0 up by one
3:  LDI32 11, H0
    add x11, x20, x11
    add x11, x11, x10, lsl #4
    ldp x9, x12, [x11]
    stp x9, x12, [x11, #16]
    subs x10, x10, #1
    b.pl 3b
    ldr x9, [x21, :lo12:H2]
    str x9, [x20, :lo12:H0]
    str x0, [x20, :lo12:H0+8]
    UC_EFFECT H1+1, \kind, HQ
.endm
ST uinvoke
    UINVOKE 0
ST uinvoke_d                            // __setindex: frame kind 5, the interpreter drops the result if it finishes the call
    UINVOKE 5

// calls whose callee proto the compiler knew when it compiled: everything about the callee is an immediate. H0 = callee slot, H1 = arguments,
// H2 = callee locals, H3 = bytes of stack the callee needs, HQ = pc to resume the caller at, HQ2 = the callee's JitUnit (ucall_k) / Proto (ucall_s)
.macro UCK_BODY self
    ldr x4, [x19, #L_VM_ILEFT]
    cbz x4, JIT_X
    ldr w5, [x19, #L_VM_NFRAMES]
    ldr w6, [x19, #L_VM_JFMAX]
    cmp w5, w6
    b.ge JIT_X
    LDI32 7, H0
    add x7, x20, x7
    add x8, x7, #16                     // the new base
    LDI32 9, H3
    add x9, x8, x9
    ldr x10, [x19, #L_VM_STACK_END]
    cmp x9, x10
    b.hi JIT_X
    sub x4, x4, #1
    str x4, [x19, #L_VM_ILEFT]
    LDU32 10, H1                        // locals beyond the arguments start out nil
    LDU32 11, H2
    cmp w10, w11
    b.ge 2f
1:  add x12, x8, x10, lsl #4
    stp xzr, xzr, [x12]
    add w10, w10, #1
    cmp w10, w11
    b.lt 1b
2:  LDI64 9, HQ
    str x9, [x23, #L_FR_PC]
    add x23, x23, #L_FRAME
    add w5, w5, #1
    str w5, [x19, #L_VM_NFRAMES]
    str x0, [x23, #L_FR_FN]
    str x8, [x23, #L_FR_BASE]
    str wzr, [x23, #L_FR_KIND]
    ldr w9, [x19, #L_VM_NDR]
    str w9, [x23, #L_FR_DBASE]
    stp xzr, xzr, [x23, #L_FR_UEV]
.if \self
    ldr x9, [x2, #L_PROTO_CODE]
.else
    ldr x9, [x2, #L_JU_CODE]
.endif
    str x9, [x23, #L_FR_PC]
    stp x20, x21, [sp, #-16]!
    mov x20, x8
.if \self
    bl JIT_T
.else
    ldr x21, [x2, #L_JU_KT]
    ldr x9, [x2, #L_JU_ENTRY]
    blr x9
.endif
    ldp x20, x21, [sp], #16
.endm

ST ucall_k
    ldr x0, [x20, :lo12:H0]
    cmp x0, #T_FUNCTION
    b.ne JIT_X
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x0, #L_SFUNC_PROTO]
    LDI64 2, HQ2
    ldr x3, [x2, #L_JU_PROTO]
    cmp x1, x3
    b.ne JIT_X
    UCK_BODY 0

ST ucall_s
    ldr x0, [x20, :lo12:H0]
    cmp x0, #T_FUNCTION
    b.ne JIT_X
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x0, #L_SFUNC_PROTO]
    LDI64 2, HQ2
    cmp x1, x2
    b.ne JIT_X
    UCK_BODY 1

// a function calling itself with no locals beyond its parameters (fib): no nil fill; the callee returns with x20 at its own base
ST ucall_s0
    ldr x0, [x20, :lo12:H0]
    cmp x0, #T_FUNCTION
    b.ne JIT_X
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x0, #L_SFUNC_PROTO]
    LDI64 2, HQ2
    cmp x1, x2
    b.ne JIT_X
    ldr x4, [x19, #L_VM_ILEFT]
    cbz x4, JIT_X
    ldr w5, [x19, #L_VM_NFRAMES]
    ldr w6, [x19, #L_VM_JFMAX]
    cmp w5, w6
    b.ge JIT_X
    LDI32 7, H0
    add x7, x20, x7
    add x8, x7, #16
    LDI32 9, H3
    add x9, x8, x9
    ldr x10, [x19, #L_VM_STACK_END]
    cmp x9, x10
    b.hi JIT_X
    sub x4, x4, #1
    str x4, [x19, #L_VM_ILEFT]
    LDI64 9, HQ
    str x9, [x23, #L_FR_PC]
    add x23, x23, #L_FRAME
    add w5, w5, #1
    str w5, [x19, #L_VM_NFRAMES]
    str x0, [x23, #L_FR_FN]
    str x8, [x23, #L_FR_BASE]
    str wzr, [x23, #L_FR_KIND]
    ldr w9, [x19, #L_VM_NDR]
    str w9, [x23, #L_FR_DBASE]
    stp xzr, xzr, [x23, #L_FR_UEV]
    ldr x9, [x2, #L_PROTO_CODE]
    str x9, [x23, #L_FR_PC]
    mov x20, x8
    bl JIT_T
    LDI32 7, H0
    sub x20, x20, x7
    sub x20, x20, #16

// ---- instances: class guard, field loads / stores (no write barrier: a reference store into an old instance is left to the interpreter) ------
ST gcls                                 // slot H0 must hold an instance of the class HQ
    ldr x0, [x20, :lo12:H0]
    cmp x0, #T_INSTANCE
    b.ne JIT_X
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x0, #L_INST_CLS]
    LDI64 2, HQ
    cmp x1, x2
    b.ne JIT_X

ST ldfld                                // slot H0 <- field (byte offset H2 into the instance) of the instance in slot H1
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x0, :lo12:H2]
    ldr x2, [x0, :lo12:H2+8]
    str x1, [x20, :lo12:H0]
    str x2, [x20, :lo12:H0+8]

ST ldfld_i                              // as ldfld, the field must be an int
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x0, :lo12:H2]
    cmp x1, #T_INT
    b.ne JIT_X
    ldr x0, [x0, :lo12:H2+8]
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]

ST ldfld_f                              // as ldfld, the field must be a float
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x0, :lo12:H2]
    cmp x1, #T_FLOAT
    b.ne JIT_X
    ldr x0, [x0, :lo12:H2+8]
    SETT H0, T_FLOAT
    str x0, [x20, :lo12:H0+8]

ST stfld                                // field H2 of the instance in slot H0 <- slot H1
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x20, :lo12:H1]
    WB_CALL x0, x1
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x20, :lo12:H1]
    ldr x3, [x20, :lo12:H1+8]
    str x1, [x0, :lo12:H2]
    str x3, [x0, :lo12:H2+8]

ST stfldk                               // field H2 of the instance in slot H0 <- constant H1
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x21, :lo12:H1]
    WB_CALL x0, x1
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x21, :lo12:H1]
    ldr x3, [x21, :lo12:H1+8]
    str x1, [x0, :lo12:H2]
    str x3, [x0, :lo12:H2+8]

// ---- upvalues: the current closure is frame->fn ------------------------------------------------------------------------
ST ldup                                 // slot H0 <- upvalue (byte offset H1 into up[])
    ldr x0, [x23, #L_FR_FN]
    ldr x0, [x0, #L_SFUNC_UP]
    ldr x0, [x0, :lo12:H1]
    ldr x1, [x0, #L_CELL_V]
    ldr x2, [x0, #L_CELL_V+8]
    str x1, [x20, :lo12:H0]
    str x2, [x20, :lo12:H0+8]

ST stup                                 // upvalue (byte offset H1) <- slot H0
    ldr x0, [x23, #L_FR_FN]
    ldr x0, [x0, #L_SFUNC_UP]
    ldr x0, [x0, :lo12:H1]
    ldr x1, [x20, :lo12:H0]
    WB_CALL x0, x1
    ldr x0, [x23, #L_FR_FN]
    ldr x0, [x0, #L_SFUNC_UP]
    ldr x0, [x0, :lo12:H1]
    ldr x1, [x20, :lo12:H0]
    ldr x2, [x20, :lo12:H0+8]
    str x1, [x0, #L_CELL_V]
    str x2, [x0, #L_CELL_V+8]

// ---- polymorphic method call (see pinvoke in stencils.S): slot H0 = receiver, H1 more arguments, constant H2 (kt, an int) = the site's cache
// {cls[4], fn[4]}, HQ = pc to resume the caller at, HQ2 = jh_pic(vm, cache, cls) -> SFunc* or 0
ST pinvoke
    ldr x0, [x20, :lo12:H0]
    cmp x0, #T_INSTANCE
    b.ne JIT_X
    ldr x0, [x20, :lo12:H0+8]
    ldr x0, [x0, #L_INST_CLS]           // the receiver's class
    ldr x3, [x21, :lo12:H2+8]           // the cache
    ldr x4, [x3]
    cmp x0, x4
    b.ne 5f
    ldr x0, [x3, #32]
    b 9f
5:  ldr x4, [x3, #8]
    cmp x0, x4
    b.ne 6f
    ldr x0, [x3, #40]
    b 9f
6:  ldr x4, [x3, #16]
    cmp x0, x4
    b.ne 7f
    ldr x0, [x3, #48]
    b 9f
7:  ldr x4, [x3, #24]
    cmp x0, x4
    b.ne 8f
    ldr x0, [x3, #56]
    b 9f
8:  mov x2, x0                          // miss: resolve and remember
    mov x1, x3
    mov x0, x19
    LDI64 16, HQ2
    blr x16
    cbz x0, JIT_X
9:  ldr x1, [x0, #L_SFUNC_PROTO]
    cbz x1, JIT_X
    ldr x2, [x1, #L_PROTO_JUNIT]
    cbz x2, JIT_X
    UC_CHECKS H1+1
    LDU32 10, H1                        // shift slots H1 .. 0 up by one
3:  LDI32 11, H0
    add x11, x20, x11
    add x11, x11, x10, lsl #4
    ldp x9, x12, [x11]
    stp x9, x12, [x11, #16]
    subs x10, x10, #1
    b.pl 3b
    SETT H0, T_FUNCTION
    str x0, [x20, :lo12:H0+8]
    UC_EFFECT H1+1, 0, HQ

// ---- inlined calls: the guards (the callee's frame is not pushed) ---------------------------------------------------------
ST ginl                                 // slot H0 holds a function whose proto is HQ; budget, frame count and stack room
    ldr x0, [x20, :lo12:H0]
    cmp x0, #T_FUNCTION
    b.ne JIT_X
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x0, #L_SFUNC_PROTO]
    LDI64 2, HQ
    cmp x1, x2
    b.ne JIT_X
    ldr x4, [x19, #L_VM_ILEFT]
    cbz x4, JIT_X
    ldr w5, [x19, #L_VM_NFRAMES]
    ldr w6, [x19, #L_VM_JFMAX]
    cmp w5, w6
    b.ge JIT_X
    LDI32 7, H0
    add x7, x20, x7
    add x8, x7, #16
    LDI32 9, H1
    add x8, x8, x9
    ldr x10, [x19, #L_VM_STACK_END]
    cmp x8, x10
    b.hi JIT_X
    sub x4, x4, #1
    str x4, [x19, #L_VM_ILEFT]

ST ginlr                                // the same checks for a method call (the callee is a constant)
    ldr x4, [x19, #L_VM_ILEFT]
    cbz x4, JIT_X
    ldr w5, [x19, #L_VM_NFRAMES]
    ldr w6, [x19, #L_VM_JFMAX]
    cmp w5, w6
    b.ge JIT_X
    LDI32 7, H0
    add x7, x20, x7
    add x8, x7, #16
    LDI32 9, H1
    add x8, x8, x9
    ldr x10, [x19, #L_VM_STACK_END]
    cmp x8, x10
    b.hi JIT_X
    sub x4, x4, #1
    str x4, [x19, #L_VM_ILEFT]

ST ginln                                // loop region: frame and stack room were checked when the region was entered; only the budget is left
    ldr x0, [x20, :lo12:H0]
    cmp x0, #T_FUNCTION
    b.ne JIT_X
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x0, #L_SFUNC_PROTO]
    LDI64 2, HQ
    cmp x1, x2
    b.ne JIT_X
    ldr x4, [x19, #L_VM_ILEFT]
    cbz x4, JIT_X
    sub x4, x4, #1
    str x4, [x19, #L_VM_ILEFT]

ST ginlrn
    ldr x4, [x19, #L_VM_ILEFT]
    cbz x4, JIT_X
    sub x4, x4, #1
    str x4, [x19, #L_VM_ILEFT]

// upvalue access in an inlined callee: the closure is the function value in slot H2
ST ldupi                                // slot H0 <- upvalue (byte offset H1 into up[]) of the closure in slot H2
    ldr x0, [x20, :lo12:H2+8]
    ldr x0, [x0, #L_SFUNC_UP]
    ldr x0, [x0, :lo12:H1]
    ldr x1, [x0, #L_CELL_V]
    ldr x2, [x0, #L_CELL_V+8]
    str x1, [x20, :lo12:H0]
    str x2, [x20, :lo12:H0+8]

ST stupi                                // upvalue (byte offset H1) of the closure in slot H2 <- slot H0
    ldr x0, [x20, :lo12:H2+8]
    ldr x0, [x0, #L_SFUNC_UP]
    ldr x0, [x0, :lo12:H1]
    ldr x1, [x20, :lo12:H0]
    WB_CALL x0, x1
    ldr x0, [x20, :lo12:H2+8]
    ldr x0, [x0, #L_SFUNC_UP]
    ldr x0, [x0, :lo12:H1]
    ldr x1, [x20, :lo12:H0]
    ldr x2, [x20, :lo12:H0+8]
    str x1, [x0, #L_CELL_V]
    str x2, [x0, #L_CELL_V+8]

ST stupk                                // upvalue (byte offset H1) <- constant H0
    ldr x0, [x23, #L_FR_FN]
    ldr x0, [x0, #L_SFUNC_UP]
    ldr x0, [x0, :lo12:H1]
    ldr x1, [x21, :lo12:H0]
    WB_CALL x0, x1
    ldr x0, [x23, #L_FR_FN]
    ldr x0, [x0, #L_SFUNC_UP]
    ldr x0, [x0, :lo12:H1]
    ldr x1, [x21, :lo12:H0]
    ldr x2, [x21, :lo12:H0+8]
    str x1, [x0, #L_CELL_V]
    str x2, [x0, #L_CELL_V+8]

ST stupki                               // upvalue (byte offset H1) of the closure in slot H2 <- constant H0
    ldr x0, [x20, :lo12:H2+8]
    ldr x0, [x0, #L_SFUNC_UP]
    ldr x0, [x0, :lo12:H1]
    ldr x1, [x21, :lo12:H0]
    WB_CALL x0, x1
    ldr x0, [x20, :lo12:H2+8]
    ldr x0, [x0, #L_SFUNC_UP]
    ldr x0, [x0, :lo12:H1]
    ldr x1, [x21, :lo12:H0]
    ldr x2, [x21, :lo12:H0+8]
    str x1, [x0, #L_CELL_V]
    str x2, [x0, #L_CELL_V+8]

// ---- new instances ---------------------------------------------------------------------------------------------------
// new instance of the class in x2 -> x0. The fast path is jit_new_inst / new_obj / pool_alloc spelled out (no collection due, the size class has a
// free block, the heap limit is not reached, 14 fields at most); otherwise the C helper runs with the stack top \spo (a frame offset) published to
// the GC. Clobbers x1, x3 .. x14 (and the rest if the helper runs).
.macro NEWINST spo
    ldr w3, [x2, #L_CLS_NF]
    cmp w3, #14
    b.hi 88f
    ldr x0, [x19, #L_VM_BYTES]
    ldr x4, [x19, #L_VM_GCNEXT]
    cmp x0, x4
    b.hs 88f
    lsl x4, x3, #4
    add x4, x4, #L_INST_SLOTS
    add x0, x0, x4
    ldr x5, [x19, #L_VM_MAXHEAP]
    cmp x0, x5
    b.hi 88f
    add x6, x3, #2                      // size class (L_INST_SLOTS = 32 = 2 * 16)
    add x7, x19, x6, lsl #3
    ldr x8, [x7, #L_VM_POOLFREE]
    cbz x8, 88f
    ldr x9, [x8]
    str x9, [x7, #L_VM_POOLFREE]
    str x0, [x19, #L_VM_BYTES]
    ldr w0, [x19, #L_VM_NEXTID]
    add w0, w0, #1
    str w0, [x19, #L_VM_NEXTID]
    lsl x0, x0, #32
    movz x9, #9                         // T_INSTANCE
    orr x0, x0, x9
    str x0, [x8]                        // type, marked, id
    ldr x0, [x19, #L_VM_OBJS]
    str x0, [x8, #8]                    // next
    str x8, [x19, #L_VM_OBJS]
    str x2, [x8, #L_INST_CLS]
    str x3, [x8, #L_INST_NSLOTS]        // nslots (the padding word is zeroed with it)
    ldr x9, [x2, #L_CLS_DFLT]
    mov x10, #0
    cbz x9, 86f
85: cmp x3, x10                         // copy the default slot values
    b.ge 87f
    lsl x11, x10, #4
    add x12, x9, x11
    ldp x13, x14, [x12]
    add x12, x8, x11
    stp x13, x14, [x12, #L_INST_SLOTS]
    add x10, x10, #1
    b 85b
86: cmp x3, x10                         // all nil
    b.ge 87f
    lsl x11, x10, #4
    add x12, x8, x11
    stp xzr, xzr, [x12, #L_INST_SLOTS]
    add x10, x10, #1
    b 86b
87: mov x0, x8
    b 89f
88: LDI32 0, \spo                       // slow path: the helper may collect
    add x0, x20, x0
    str x0, [x19, #L_VM_SP]
    mov x1, x2
    mov x0, x19
    ldr x16, [x19, #L_VM_JNEW]
    blr x16
89:
.endm

ST ucls                                 // inlined construction: slot H0 must hold the class HQ
    ldr x0, [x20, :lo12:H0]
    cmp x0, #8                          // T_CLASS
    b.ne JIT_X
    ldr x1, [x20, :lo12:H0+8]
    LDI64 2, HQ
    cmp x1, x2
    b.ne JIT_X

ST unewc                                // a new instance of the class HQ in x0, header only (the compiler stores the default slot values)
    LDI64 2, HQ                         // H1 = number of slots (14 at most), H2 = its size in bytes, H0 = stack top (a frame offset)
    LDU32 3, H1
    ldr x0, [x19, #L_VM_BYTES]
    ldr x4, [x19, #L_VM_GCNEXT]
    cmp x0, x4
    b.hs 8f
    LDU32 5, H2
    add x0, x0, x5
    ldr x6, [x19, #L_VM_MAXHEAP]
    cmp x0, x6
    b.hi 8f
    add x6, x3, #2
    add x7, x19, x6, lsl #3
    ldr x8, [x7, #L_VM_POOLFREE]
    cbz x8, 8f
    ldr x9, [x8]
    str x9, [x7, #L_VM_POOLFREE]
    str x0, [x19, #L_VM_BYTES]
    ldr w0, [x19, #L_VM_NEXTID]
    add w0, w0, #1
    str w0, [x19, #L_VM_NEXTID]
    lsl x0, x0, #32
    movz x9, #9
    orr x0, x0, x9
    str x0, [x8]
    ldr x0, [x19, #L_VM_OBJS]
    str x0, [x8, #8]
    str x8, [x19, #L_VM_OBJS]
    str x2, [x8, #L_INST_CLS]
    str x3, [x8, #L_INST_NSLOTS]
    mov x0, x8
    b 9f
8:  LDI32 0, H0
    add x0, x20, x0
    str x0, [x19, #L_VM_SP]
    mov x1, x2
    mov x0, x19
    ldr x16, [x19, #L_VM_JNEW]
    blr x16
9:

ST unew0                                // class (no init, no arguments) in slot H0 -> new instance; H3 = stack top, HQ = class
    ldr x0, [x20, :lo12:H0]
    cmp x0, #8
    b.ne JIT_X
    ldr x1, [x20, :lo12:H0+8]
    LDI64 2, HQ
    cmp x1, x2
    b.ne JIT_X
    ldr x4, [x19, #L_VM_ILEFT]
    cbz x4, JIT_X
    sub x4, x4, #1
    str x4, [x19, #L_VM_ILEFT]
    ldr x2, [x20, :lo12:H0+8]
    NEWINST H3
    SETT H0, T_INSTANCE
    str x0, [x20, :lo12:H0+8]

// construction through the fast path (class in slot H0 with H1 arguments after it, init method = constant H2, H3 = byte offset of the stack top,
// HQ = the class, HQ2 = pc to resume the caller at): checks everything first, then allocates (the one step that cannot fail), then calls init with
// the new instance as `self`; the frame is a constructor frame (kind 4) that returns the instance.
ST uctor
    ldr x0, [x20, :lo12:H0]
    cmp x0, #8                          // T_CLASS
    b.ne JIT_X
    ldr x1, [x20, :lo12:H0+8]
    LDI64 2, HQ
    cmp x1, x2
    b.ne JIT_X
    ldr x0, [x21, :lo12:H2+8]           // the init method
    ldr x1, [x0, #L_SFUNC_PROTO]
    cbz x1, JIT_X
    ldr x2, [x1, #L_PROTO_JUNIT]
    cbz x2, JIT_X
    UC_CHECKS H1+1
    ldr x2, [x20, :lo12:H0+8]
    NEWINST H3                          // x0 = the new instance (the GC scans the stack up to H3 if the helper runs)
    mov x14, x0
    LDU32 10, H1                        // arguments move up one slot: slots H1 .. 1
4:  cbz x10, 5f
    LDI32 11, H0
    add x11, x20, x11
    add x11, x11, x10, lsl #4
    ldp x9, x12, [x11]
    stp x9, x12, [x11, #16]
    sub x10, x10, #1
    b 4b
5:  SETT H0+16, T_INSTANCE              // self
    str x14, [x20, :lo12:H0+24]
    ldr x9, [x21, :lo12:H2]             // init
    str x9, [x20, :lo12:H0]
    ldr x0, [x21, :lo12:H2+8]
    str x0, [x20, :lo12:H0+8]
    ldr x1, [x0, #L_SFUNC_PROTO]
    ldr x2, [x1, #L_PROTO_JUNIT]
    LDI32 7, H0
    add x7, x20, x7
    add x8, x7, #16
    ldr w5, [x19, #L_VM_NFRAMES]
    movz x13, #9
    UC_EFFECT H1+1, 4, HQ2, x13, x14

// ---- C helpers, continued -----------------------------------------------------------------------------------------------------------------
// A traced inner loop called from the region (see the x86 htrace): HQ(vm, frame base, H0 = the loop header's pc, H1 = operand stack depth, H2 = the pc the
// loop leaves at, cell = HQ2) runs jit_trace_site. 0: no trace ran; 1: it ran and left at the loop's exit (JIT_T); 2: it ran and the frame is set (JIT_X).
ST htrace
    LDI64 9, HQ2
    ldr w10, [x9, #16]                  // BridgeCell.gen: armed, the trace left at its own exit last time
    cbz w10, 1f
    mov x0, x19
    mov x1, x20
    mov x2, x9
    mov w3, #0
    ldr x16, [x9, #24]                  // BridgeCell.fast = jit_trace_bridge: 1 = ran and left at the exit, -1 = not run
    blr x16
    cmp w0, #1
    b.eq JIT_T
    LDI64 9, HQ2
    cmn w0, #1
    b.eq 1f
    str w0, [x9, #20]                   // BridgeCell.pending: jh_trace finishes it
1:  mov x0, x19
    mov x1, x20
    LDU32 2, H0
    LDU32 3, H1
    LDU32 4, H2
    LDI64 5, HQ2
    LDI64 16, HQ
    blr x16
    cmp w0, #1
    b.eq JIT_T
    b.hi JIT_X

ST hnat                                 // slot H0 <- HQ2(vm, the H2 args from slot H1) through the helper HQ: a pure native; H3 = stack top, H4 = expected result tag (0xff: any)
    LDI32 6, H3
    add x6, x20, x6
    str x6, [x19, #L_VM_SP]
    mov x0, x19
    LDI32 1, H1
    add x1, x20, x1
    LDU32 2, H2
    LDI32 3, H0
    add x3, x20, x3
    LDI64 4, HQ2
    LDU32 5, H4
    LDI64 16, HQ
    blr x16
    cbz w0, JIT_X

ST hconcat                              // slot H0 <- HQ(vm, the H2 slots from slot H1): string concatenation / array / table literal; H3 = stack top for the collector
    LDI32 6, H3
    add x6, x20, x6
    str x6, [x19, #L_VM_SP]
    mov x0, x19
    LDI32 1, H1
    add x1, x20, x1
    LDU32 2, H2
    LDI32 3, H0
    add x3, x20, x3
    LDI64 16, HQ
    blr x16
    cbz w0, JIT_X

ST sget                                 // s[i] on a string: slot H0 <- the byte at int slot H2 of string slot H1
    ldr x0, [x20, :lo12:H1]
    cmp x0, #T_STRING
    b.ne JIT_X
    ldr x1, [x20, :lo12:H2]
    cmp x1, #T_INT
    b.ne JIT_X
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H2+8]
    ldr w2, [x0, #L_SSTR_LEN]
    cmp x1, x2
    b.hs JIT_X
    ldr x0, [x0, #L_SSTR_DP]
    ldrb w0, [x0, x1]
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]

ST fcall1                               // slot H0 <- HQ(float slot H1) for a libm function of one double
    ldr d0, [x20, :lo12:H1+8]
    LDI64 16, HQ
    blr x16
    SETT H0, T_FLOAT
    str d0, [x20, :lo12:H0+8]

ST tnext                                // HQ(vm, state slot H1, dest slot H0, H2) -> 1: element delivered, 0: the interpreter's, else: done (JIT_T)
    mov x0, x19
    LDI32 1, H1
    add x1, x20, x1
    LDI32 2, H0
    add x2, x20, x2
    LDU32 3, H2
    LDI64 16, HQ
    blr x16
    cmp w0, #1
    b.eq 1f
    cbz w0, JIT_X
    b JIT_T
1:

// ---- AArch64-only helpers (the x86-64 code writes these bytes itself) --------------------------------------------------------------------
ST a64_stdflt                           // field at byte offset H0 of the new instance in x0 <- the default value (type word H1, payload HQ)
    LDI32 1, H1
    LDI64 2, HQ
    str x1, [x0, :lo12:H0]
    str x2, [x0, :lo12:H0+8]
ST a64_stself                           // slot H0 <- the instance in x0
    SETT H0, T_INSTANCE
    str x0, [x20, :lo12:H0+8]
ST a64_nilt                             // the type word of slot H0 <- 0 (nil)
    str xzr, [x20, :lo12:H0]
.macro IDIV_BODY ba, bb
    ldr x1, [\bb, :lo12:H2+8]
    cbz x1, JIT_X
    ldr x0, [\ba, :lo12:H1+8]
    scvtf d0, x0
    scvtf d1, x1
    fdiv d0, d0, d1
    SETT H0, T_FLOAT
    str d0, [x20, :lo12:H0+8]
.endm
ST a64_idiv_rk                          // int / int gives a float; the divisor is a constant
    IDIV_BODY x20, x21
ST a64_idiv_kr
    IDIV_BODY x21, x20

// ---- direct calls of prepared ffi functions (numeric-only signatures), as on x86-64: a failed guard leaves through JIT_X before the C function runs
ST ff_fn                                // H0 = callee slot, HQ = the PrepFn's NativeDesc
    ldr x0, [x20, :lo12:H0]
    cmp x0, #T_FUNCTION
    b.ne JIT_X
    ldr x0, [x20, :lo12:H0+8]
    ldr x2, [x0, #L_SFUNC_NAT]
    LDI64 1, HQ
    cmp x1, x2
    b.ne JIT_X
.macro FF_IARG k
    ST ff_ia\k
    ldr x9, [x20, :lo12:H0]
    cmp x9, #T_INT
    b.ne JIT_X
    ldr x\k, [x20, :lo12:H0+8]
.endm
FF_IARG 0
FF_IARG 1
FF_IARG 2
FF_IARG 3
FF_IARG 4
FF_IARG 5
.macro FF_FARG k
    ST ff_fa\k
    ldr x9, [x20, :lo12:H0]
    cmp x9, #T_FLOAT
    b.ne 1f
    ldr d\k, [x20, :lo12:H0+8]
    b 2f
1:  cmp x9, #T_INT
    b.ne JIT_X
    ldr x9, [x20, :lo12:H0+8]
    scvtf d\k, x9
2:
.endm
FF_FARG 0
FF_FARG 1
FF_FARG 2
FF_FARG 3
FF_FARG 4
FF_FARG 5
FF_FARG 6
FF_FARG 7
ST ff_call                              // HQ = the C function
    LDI64 16, HQ
    blr x16
ST ff_sqrt
    fsqrt d0, d0
ST ff_sx32
    sxtw x0, w0
ST ff_zx32
    mov w0, w0
ST ff_sx16
    sxth x0, w0
ST ff_zx16
    uxth w0, w0
ST ff_sx8
    sxtb x0, w0
ST ff_zx8
    uxtb w0, w0
ST ff_ri64                              // integer result -> slot H0
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]
ST ff_rf32
    fcvt d0, s0
ST ff_rf64
    SETT H0, T_FLOAT
    str d0, [x20, :lo12:H0+8]
ST ff_rnil
    str xzr, [x20, :lo12:H0]
    str xzr, [x20, :lo12:H0+8]

// ---- scalar helpers ported from stencils.S ---------------------------------------------------------------------
ST f2i                                  // slot H0 <- to_int(float slot H1); NaN and out of range leave for the interpreter (fcvtzs saturates, NaN gives 0)
    ldr d0, [x20, :lo12:H1+8]
    fcmp d0, d0
    b.vs JIT_X
    fcvtzs x0, d0
    movz x1, #0x8000, lsl #48           // INT64_MIN: also what the x86 stencil leaves for (saturated)
    cmp x0, x1
    b.eq JIT_X
    mvn x1, x1                          // INT64_MAX: positive saturation
    cmp x0, x1
    b.eq JIT_X
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]

ST iabs                                 // |INT64_MIN| overflows: left for the interpreter
    ldr x0, [x20, :lo12:H1+8]
    negs x1, x0
    b.vs JIT_X
    cmp x0, #0
    csel x0, x1, x0, mi
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]

ST imax
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H2+8]
    cmp x0, x1
    csel x0, x1, x0, lt
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]

ST imin
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H2+8]
    cmp x0, x1
    csel x0, x1, x0, gt
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]

ST slen                                 // slot H0 <- len(string slot H1); anything else leaves for the interpreter; H3 = offsetof(SString, len)
    ldr x0, [x20, :lo12:H1]
    cmp x0, #T_STRING
    b.ne JIT_X
    ldr x0, [x20, :lo12:H1+8]
    ldr w0, [x0, :lo12:H3]
    SETT H0, T_INT
    str x0, [x20, :lo12:H0+8]

// ---- inline table probes (stencils.S hget_sk / hset_sk / hget_ti / hset_ti): the hot case without a helper call -------------------------------
.macro HELPER_GET                       // slot H0 <- HQ(vm, slot H1, slot H2, slot H0 as the output)
    mov x0, x19
    LDI32 1, H1
    add x1, x20, x1
    LDI32 2, H2
    add x2, x20, x2
    LDI32 3, H0
    add x3, x20, x3
    LDI64 16, HQ
    blr x16
    cbz w0, JIT_X
.endm
.macro HELPER_SET                       // HQ(vm, slot H1, slot H2, slot H3) stores; H0 = the stack top published to the collector
    LDI32 4, H0
    add x4, x20, x4
    str x4, [x19, #L_VM_SP]
    mov x0, x19
    LDI32 1, H1
    add x1, x20, x1
    LDI32 2, H2
    add x2, x20, x2
    LDI32 3, H3
    add x3, x20, x3
    LDI64 16, HQ
    blr x16
    cbz w0, JIT_X
.endm
.macro HASH_INT                         // x3 = the key; leaves x4 = start slot, x5 = mask, x2 = idx, x6 = entries (table in x1)
    movz x4, #0x7c15
    movk x4, #0x7f4a, lsl #16
    movk x4, #0x79b9, lsl #32
    movk x4, #0x9e37, lsl #48
    mul x4, x3, x4
    eor x4, x4, x4, lsr #32
    ldr x5, [x1, #L_TAB_IDXCAP]
    sub x5, x5, #1
    and x4, x4, x5
    ldr x6, [x1, #L_TAB_ENTS]
.endm

ST hget_sk                              // slot H0 <- table(H1)[string(H2)]: the entry H4 (byte offset H3) held the key at compile time; HQ = the helper
    ldr x0, [x20, :lo12:H1]
    cmp x0, #T_TABLE
    b.ne 9f
    ldr x1, [x20, :lo12:H1+8]
    ldr x2, [x1, #L_TAB_NENT]
    LDI32 3, H4
    cmp x2, x3
    b.ls 9f
    ldr x4, [x1, #L_TAB_ENTS]
    LDI32 5, H3
    add x4, x4, x5
    ldr x6, [x4]
    cmp x6, #T_STRING
    b.ne 9f
    ldr x7, [x20, :lo12:H2+8]
    ldr x8, [x4, #8]
    cmp x8, x7
    b.ne 9f
    ldr x9, [x4, #16]
    ldr x10, [x4, #24]
    str x9, [x20, :lo12:H0]
    str x10, [x20, :lo12:H0+8]
    b 3f
9:  HELPER_GET
3:

ST hset_sk                              // table(H1)["name"] = scalar slot H3 where the entry H4 held the key; others go through HQ
    ldr x0, [x20, :lo12:H1]
    cmp x0, #T_TABLE
    b.ne 9f
    ldr x0, [x20, :lo12:H3]
    sub x0, x0, #1
    cmp x0, #2
    b.hi 9f
    ldr x1, [x20, :lo12:H1+8]
    ldr x2, [x1, #L_TAB_NENT]
    LDI32 3, H4
    cmp x2, x3
    b.ls 9f
    lsl x3, x3, #5
    ldr x4, [x1, #L_TAB_ENTS]
    add x4, x4, x3
    ldr x5, [x4]
    cmp x5, #T_STRING
    b.ne 9f
    ldr x6, [x20, :lo12:H2+8]
    ldr x7, [x4, #8]
    cmp x7, x6
    b.ne 9f
    ldr x8, [x20, :lo12:H3]
    ldr x9, [x20, :lo12:H3+8]
    str x8, [x4, #16]
    str x9, [x4, #24]
    b 3f
9:  HELPER_SET
3:

ST hget_ti                              // slot H0 <- table(H1)[int(H2)]: the hash probe of table_find_int inline; a hit or a miss records the lookup in vm->lk_*
    ldr x0, [x20, :lo12:H1]
    cmp x0, #T_TABLE
    b.ne 9f
    ldr x0, [x20, :lo12:H2]
    cmp x0, #T_INT
    b.ne 9f
    ldr x1, [x20, :lo12:H1+8]
    ldr x2, [x1, #L_TAB_IDX]
    cbz x2, 9f
    ldr x3, [x20, :lo12:H2+8]
    HASH_INT
1:  ldrsw x7, [x2, x4, lsl #2]
    cmn x7, #1
    b.eq 4f
    b.lt 2f
    add x8, x6, x7, lsl #5
    ldr x9, [x8]
    cmp x9, #T_INT
    b.ne 2f
    ldr x9, [x8, #8]
    cmp x9, x3
    b.ne 2f
    str x1, [x19, #L_VM_LKT]
    str x7, [x19, #L_VM_LKE]
    str x3, [x19, #L_VM_LKK]
    ldr x10, [x1, #L_TAB_VERSION]
    str x10, [x19, #L_VM_LKVER]
    ldr x9, [x8, #16]
    ldr x10, [x8, #24]
    str x9, [x20, :lo12:H0]
    str x10, [x20, :lo12:H0+8]
    b 3f
2:  add x4, x4, #1
    and x4, x4, x5
    b 1b
4:  str x1, [x19, #L_VM_LKT]
    movn x10, #0
    str x10, [x19, #L_VM_LKE]
    str x3, [x19, #L_VM_LKK]
    ldr x10, [x1, #L_TAB_VERSION]
    str x10, [x19, #L_VM_LKVER]
    str xzr, [x20, :lo12:H0]            // T_NIL
    str xzr, [x20, :lo12:H0+8]
    b 3f
9:  HELPER_GET
3:

ST hset_ti                              // table(H1)[int(H2)] = scalar slot H3: an existing key is overwritten in place; a new key goes through HQ
    ldr x0, [x20, :lo12:H1]
    cmp x0, #T_TABLE
    b.ne 9f
    ldr x0, [x20, :lo12:H2]
    cmp x0, #T_INT
    b.ne 9f
    ldr x0, [x20, :lo12:H3]
    sub x0, x0, #1
    cmp x0, #2
    b.hi 9f
    ldr x1, [x20, :lo12:H1+8]
    ldr x2, [x1, #L_TAB_IDX]
    cbz x2, 9f
    ldr x3, [x20, :lo12:H2+8]
    HASH_INT
1:  ldrsw x7, [x2, x4, lsl #2]
    cmn x7, #1
    b.eq 4f
    b.lt 2f
    add x8, x6, x7, lsl #5
    ldr x9, [x8]
    cmp x9, #T_INT
    b.ne 2f
    ldr x9, [x8, #8]
    cmp x9, x3
    b.ne 2f
    ldr x9, [x20, :lo12:H3]
    ldr x10, [x20, :lo12:H3+8]
    str x9, [x8, #16]
    str x10, [x8, #24]
    b 3f
2:  add x4, x4, #1
    and x4, x4, x5
    b 1b
4:  str x1, [x19, #L_VM_LKT]            // the chain ended: the key is absent; the helper inserts it without searching again
    movn x10, #0
    str x10, [x19, #L_VM_LKE]
    str x3, [x19, #L_VM_LKK]
    ldr x10, [x1, #L_TAB_VERSION]
    str x10, [x19, #L_VM_LKVER]
9:  HELPER_SET
3:

// ---- a comparison used as a value: slot H0 <- bool(slot H1 op slot H2); both operands are of the statically known type
.macro ICMPV nm, cc
    ST a64_icmpv_\nm
    ldr x0, [x20, :lo12:H1+8]
    ldr x1, [x20, :lo12:H2+8]
    cmp x0, x1
    cset x2, \cc
    SETT H0, T_BOOL
    str x2, [x20, :lo12:H0+8]
.endm
ICMPV lt, lt
ICMPV le, le
ICMPV gt, gt
ICMPV ge, ge
ICMPV eq, eq
ICMPV ne, ne
// floats: the conditions mi / ls / gt / ge are false when unordered, and their inverses (pl / hi / le / lt) true, so `not (a < b)` is right for NaN
.macro FCMPV nm, cc
    ST a64_fcmpv_\nm
    ldr d0, [x20, :lo12:H1+8]
    ldr d1, [x20, :lo12:H2+8]
    fcmp d0, d1
    cset x2, \cc
    SETT H0, T_BOOL
    str x2, [x20, :lo12:H0+8]
.endm
FCMPV lt, mi
FCMPV le, ls
FCMPV gt, gt
FCMPV ge, ge
FCMPV nlt, pl
FCMPV nle, hi
FCMPV ngt, le
FCMPV nge, lt

// ---- calls of a prepared leaf function (jit_pure_a64.c): slot H0 = callee, its arguments follow; HQ = the Proto, HQ2 = the native entry, H3 = the result tag
.macro LEAF_HEAD
    ldr x0, [x20, :lo12:H0]
    cmp x0, #T_FUNCTION
    b.ne JIT_X
    ldr x0, [x20, :lo12:H0+8]
    ldr x1, [x0, #L_SFUNC_PROTO]
    LDI64 2, HQ
    cmp x1, x2
    b.ne JIT_X
.endm
.macro LEAF_ARG k, off
    ldr x12, [x20, :lo12:H0+\off]
    cmp x12, #T_INT
    b.ne JIT_X
    ldr x\k, [x20, :lo12:H0+\off+8]
.endm
.macro LEAF_TAIL
    LDI64 16, HQ2
    blr x16
    cbnz x1, JIT_X
    LDI32 9, H3
    str x9, [x20, :lo12:H0]
    str x0, [x20, :lo12:H0+8]
.endm
ST leaf1
    LEAF_HEAD
    LEAF_ARG 0, 16
    LEAF_TAIL
ST leaf2
    LEAF_HEAD
    LEAF_ARG 9, 16
    LEAF_ARG 10, 32
    mov x0, x9
    mov x1, x10
    LEAF_TAIL
ST leaf3
    LEAF_HEAD
    LEAF_ARG 9, 16
    LEAF_ARG 10, 32
    LEAF_ARG 11, 48
    mov x0, x9
    mov x1, x10
    mov x2, x11
    LEAF_TAIL
