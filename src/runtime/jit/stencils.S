# Copy-and-patch stencils for the Sprint JIT (x86-64, System V). Each stencil is a piece of machine code that
# jit.c copies into a region in the order of the bytecode and then patches:
#
#   H0..H5   32-bit holes: slot byte offsets, immediates, structure offsets (displacements and immediates)
#   HQ       64-bit immediate hole
#   JIT_T    rel32 hole: the jump target of a branch stencil
#   JIT_X    rel32 hole: the exit stub a failed guard jumps to
#
# A stencil falls through into whatever stencil follows it, so there is no jump between straight-line stencils.
#
# Registers while JIT code runs (all callee-saved, so calls into C keep them):
#   rbx = VM *      r12 = frame base (locals at +0, the operand stack right above them)      r13 = constant pool
#   r14 = vm->slots
# Scratch: rax rcx rdx r8-r11 xmm0-xmm3.  Slots are 16 bytes: type word at +0, payload at +8.
#
# Regenerate src/runtime/jit/stencils.h with `make jit-regen` after editing this file.

#define T_BOOL 1
#define T_INT 2
#define T_FLOAT 3
#define T_ARRAY 5
#define T_STRING 4
#define T_TABLE 6
#define T_CELL 15

.macro ST name
    .section .text.\name,"ax",@progbits
    .globl \name
    .type \name,@function
\name:
.endm

# ---- frame: entry, exit -----------------------------------------------------------------------------
# Compiled code never returns to C by `ret` from inside a nested call: every exit restores the stack pointer saved by
# the entry stencil (vm->jit_rsp), which also unwinds any native calls compiled code made on the way.
#include "layout.h"

#define T_FUNCTION 7
#define T_INSTANCE 9

# vm->lk_*: the last table lookup (lk_note_str in jit.c). Table in rdi, string key in rdx, entry index (-1: absent) in rax; clobbers rax
.macro LK_NOTE_S
    mov %rdi,L_VM_LKT(%rbx)
    mov %rax,L_VM_LKE(%rbx)
    mov %rdx,L_VM_LKK(%rbx)
    mov L_TAB_VERSION(%rdi),%rax
    not %rax
    mov %rax,L_VM_LKVER(%rbx)
.endm

# ---- generational write barrier ---------------------------------------------------------------------------------------------------
# Storing a reference into an OLD object that is not yet remembered must tell the collector (gc_wb in sp.h). The check is inline (obj marked
# & 6 == 2, value type between T_STRING and T_CELL); the rare slow path calls vm->jit_wb (rbx = VM), which keeps every register.
.macro WB_RAX_RCX                       # object in rax, value type word in rcx; clobbers edx
    movzbl L_OBJ_MARKED(%rax),%edx
    and $6,%edx
    cmp $2,%edx
    jne 70f
    movzbl %cl,%edx
    sub $T_STRING,%edx
    cmp $(T_CELL - T_STRING),%edx
    ja 70f
    call *L_VM_JITWB(%rbx)
70:
.endm
.macro WB_RAX_DL                        # object in rax, value type in dl; clobbers esi
    movzbl L_OBJ_MARKED(%rax),%esi
    and $6,%esi
    cmp $2,%esi
    jne 70f
    movzbl %dl,%esi
    sub $T_STRING,%esi
    cmp $(T_CELL - T_STRING),%esi
    ja 70f
    call *L_VM_JITWB(%rbx)
70:
.endm


# a value (not nil) into the entry at r8 of the table in rdi: H3 = its slot
.macro TAB_PUT
    mov H3(%r12),%rcx
    mov H3+8(%r12),%rdx
    mov %rcx,16(%r8)
    mov %rdx,24(%r8)
    cmp $T_FLOAT,%rcx
    jbe 72f
    mov %rdi,%rax
    WB_RAX_RCX
72:
.endm
# the entry of the string in rdx in the table in rdi, if that has no index and all strings on the way are interned: 5b with it in r8; else 9f
.macro TAB_SMALL_FIND
    cmpb $1,L_OBJ_XT(%rdx)
    jne 9f
    cmpq $L_TAB_SMALL,L_TAB_CAP(%rdi)
    ja 9f
    mov L_TAB_ENTS(%rdi),%r8
    mov L_TAB_NENT(%rdi),%rcx
    shl $5,%rcx
    add %r8,%rcx
    jmp 82f
81: cmpq $T_STRING,(%r8)
    jne 84f
    mov 8(%r8),%rax
    cmp %rdx,%rax
    je 5b
    cmpb $1,L_OBJ_XT(%rax)
    jne 9f
84: add $32,%r8
82: cmp %rcx,%r8
    jne 81b
    jmp 9f
.endm
# Barrier stencils for code the region emitter writes by hand: the object is in rax; every register but the flags is preserved.
ST wbk                          # the value is known to be a reference
    push %rcx
    movzbl L_OBJ_MARKED(%rax),%ecx
    and $6,%ecx
    cmp $2,%ecx
    jne 71f
    call *L_VM_JITWB(%rbx)
71: pop %rcx

ST wbm                          # the value's type word is at frame slot H0
    push %rcx
    movzbl L_OBJ_MARKED(%rax),%ecx
    and $6,%ecx
    cmp $2,%ecx
    jne 71f
    movzbl H0(%r12),%ecx
    sub $T_STRING,%ecx
    cmp $(T_CELL - T_STRING),%ecx
    ja 71f
    call *L_VM_JITWB(%rbx)
71: pop %rcx

ST entry                        # loop region: rdi = VM, rsi = frame base, rdx = constants, rcx = current Frame
    endbr64
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    push %rbp                   # six pushes + 8: the stack is 16-byte aligned for the libm calls below
    sub $8,%rsp
    mov %rdi,%rbx
    mov %rsi,%r12
    mov %rdx,%r13
    mov %rcx,%r15
    mov %rsp,L_VM_JRSP(%rbx)
    mov L_VM_SLOTS(%rbx),%r14

ST exit                         # H0 = exit id, HQ = the region that owns the exit table
    movabs $HQ,%rax
    mov %rax,L_VM_JCUR(%rbx)
    mov L_VM_JRSP(%rbx),%rsp
    add $8,%rsp
    pop %rbp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    mov $H0,%eax
    ret

ST utramp                       # function unit, entered from the interpreter: same arguments as entry; JIT_T = ufn
    endbr64
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    push %rbp
    sub $8,%rsp
    mov %rdi,%rbx
    mov %rsi,%r12
    mov %rdx,%r13
    mov %rcx,%r15
    mov %rsp,L_VM_JRSP(%rbx)
    mov L_VM_SLOTS(%rbx),%r14
    call JIT_T
    add $8,%rsp
    pop %rbp
    pop %r15                    # the unit returned normally: its frame is popped, the result is below the base
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    mov $-1,%eax
    ret

ST ufn                          # function unit body entry, called by utramp and by ucall
    endbr64
    sub $8,%rsp                 # call pushed 8 bytes: realign for libm

ST ufn_p                        # same, for a unit that keeps a local in rbp: the callee saves the caller's rbp
    endbr64
    push %rbp

# Returns: the result replaces the callee slot below the base. A frame the construction fast path pushed (kind != 0)
# returns its new instance (frame->uev) instead of the value.
.macro RET_TAIL                 # rax:rcx = the value
    cmpl $0,L_FR_KIND(%r15)
    je 1f
    mov L_FR_UEV(%r15),%rax
    mov L_FR_UEV+8(%r15),%rcx
1:  mov %rax,-16(%r12)
    mov %rcx,-8(%r12)
    sub $L_FRAME,%r15
    decl L_VM_NFRAMES(%rbx)
    add $8,%rsp
    ret
.endm

.macro RET_TAIL_P
    cmpl $0,L_FR_KIND(%r15)
    je 1f
    mov L_FR_UEV(%r15),%rax
    mov L_FR_UEV+8(%r15),%rcx
1:  mov %rax,-16(%r12)
    mov %rcx,-8(%r12)
    sub $L_FRAME,%r15
    decl L_VM_NFRAMES(%rbx)
    pop %rbp
    ret
.endm

ST ret_r_p
    mov H0(%r12),%rax
    mov H0+8(%r12),%rcx
    RET_TAIL_P

ST ret_k_p
    mov H0(%r13),%rax
    mov H0+8(%r13),%rcx
    RET_TAIL_P

ST ret_nil_p
    xor %eax,%eax
    xor %ecx,%ecx
    RET_TAIL_P

# rbp mirrors the payload of one local (memory stays authoritative, so exits need no spill)
ST ldrax_p
    mov %rbp,%rax
ST strax_p
    mov %rax,%rbp
ST ldp                          # H0 = slot offset
    mov H0+8(%r12),%rbp

ST ret_r                        # return slot H0
    mov H0(%r12),%rax
    mov H0+8(%r12),%rcx
    RET_TAIL

ST ret_k                        # return constant H0
    mov H0(%r13),%rax
    mov H0+8(%r13),%rcx
    RET_TAIL

ST ret_nil
    xor %eax,%eax
    xor %ecx,%ecx
    RET_TAIL

# Calls of a Sprint function. The checks all happen first (a failed one leaves through JIT_X before anything has
# happened); the effect then pushes the Frame the interpreter would push and calls the callee's compiled entry.
# On entry: rax = SFunc *, rdx = JitUnit *.
.macro UC_CHECKS argc
    cmpl $\argc,L_JU_NPARAMS(%rdx)
    jne JIT_X
    cmpq $0,L_VM_ILEFT(%rbx)
    je JIT_X
    cmp L_VM_JFLIM(%rbx),%r15               # the current frame is at the limit (jit_flim = &frames[jit_fmax - 1])
    jae JIT_X
    lea H0+16(%r12),%r8                     # new base
    mov L_JU_NEED(%rdx),%r9
    add %r8,%r9
    cmp L_VM_STACK_END(%rbx),%r9
    ja JIT_X
.endm

.macro UC_EFFECT argc, kind, uevt, uevp, retq   # retq (HQ or HQ2) = pc to resume the caller at (frame->pc); frame->uev = uevt:uevp
    decq L_VM_ILEFT(%rbx)
    movslq L_JU_NLOCALS(%rdx),%r9           # locals beyond the arguments start out nil
    mov $\argc,%r10d
1:  cmp %r9,%r10
    jge 2f
    mov %r10,%r11
    shl $4,%r11
    movq $0,(%r8,%r11)
    movq $0,8(%r8,%r11)
    inc %r10
    jmp 1b
2:  movabs $\retq,%r9
    mov %r9,L_FR_PC(%r15)
    add $L_FRAME,%r15
    incl L_VM_NFRAMES(%rbx)
    mov %rax,L_FR_FN(%r15)
    mov %r8,L_FR_BASE(%r15)
    movl $\kind,L_FR_KIND(%r15)
    mov L_VM_NDR(%rbx),%r9d
    mov %r9d,L_FR_DBASE(%r15)
    movq \uevt,L_FR_UEV(%r15)
    movq \uevp,L_FR_UEV+8(%r15)
    mov L_JU_CODE(%rdx),%r9
    mov %r9,L_FR_PC(%r15)
    push %r12
    push %r13
    mov %r8,%r12
    mov L_JU_KT(%rdx),%r13
    call *L_JU_ENTRY(%rdx)
    pop %r13
    pop %r12
.endm

# Calls whose callee proto the compiler knew when it compiled (the guard compares frame->fn->proto): everything about the
# callee is an immediate. H0 = callee slot, H1 = arguments, H2 = callee locals, H3 = bytes of stack the callee needs, HQ =
# pc to resume the caller at, HQ2 = the callee's JitUnit (ucall_k) or Proto (ucall_s, a function calling itself).
.macro UCK_BODY self, nf=-1
    cmpq $0,L_VM_ILEFT(%rbx)
    je JIT_X
    cmp L_VM_JFLIM(%rbx),%r15
    jae JIT_X
    lea H0+16(%r12),%r8                     # new base
    lea H3(%r8),%r9
    cmp L_VM_STACK_END(%rbx),%r9
    ja JIT_X
    decq L_VM_ILEFT(%rbx)
    .if \nf < 0
    mov $H1,%r10d                           # locals beyond the arguments start out nil
    cmp $H2,%r10d
    jge 2f
1:  mov %r10,%r11
    shl $4,%r11
    movq $0,(%r8,%r11)
    movq $0,8(%r8,%r11)
    inc %r10d
    cmp $H2,%r10d
    jl 1b
2:
    .else                                   # nf locals beyond the arguments (H4 = their byte offset): straight-line stores
    pxor %xmm0,%xmm0
    .set fi, 0
    .rept \nf
    movups %xmm0,H4+fi*16(%r8)
    .set fi, fi+1
    .endr
    .endif
    movabs $HQ,%r9
    mov %r9,L_FR_PC(%r15)
    add $L_FRAME,%r15
    incl L_VM_NFRAMES(%rbx)
    mov %rax,L_FR_FN(%r15)
    mov %r8,L_FR_BASE(%r15)
    movl $0,L_FR_KIND(%r15)
    mov L_VM_NDR(%rbx),%r9d
    mov %r9d,L_FR_DBASE(%r15)
                                            # frame->uev is not written: it is only read for kind != 0
.if \self
    mov L_PROTO_CODE(%rdx),%r9
.else
    mov L_JU_CODE(%rdx),%r9
.endif
    mov %r9,L_FR_PC(%r15)
    push %r12
    push %r13
    mov %r8,%r12
.if \self
    call JIT_T
.else
    mov L_JU_KT(%rdx),%r13
    call *L_JU_ENTRY(%rdx)
.endif
    pop %r13
    pop %r12
.endm

ST ucall_k
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp L_JU_PROTO(%rdx),%rcx
    jne JIT_X
    UCK_BODY 0

ST ucall_s
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp %rdx,%rcx
    jne JIT_X
    UCK_BODY 1

ST ucall_s_f1
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp %rdx,%rcx
    jne JIT_X
    UCK_BODY 1, 1

ST ucall_k_f1
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp L_JU_PROTO(%rdx),%rcx
    jne JIT_X
    UCK_BODY 0, 1

ST ucall_s_f2
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp %rdx,%rcx
    jne JIT_X
    UCK_BODY 1, 2

ST ucall_k_f2
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp L_JU_PROTO(%rdx),%rcx
    jne JIT_X
    UCK_BODY 0, 2

ST ucall_s_f3
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp %rdx,%rcx
    jne JIT_X
    UCK_BODY 1, 3

ST ucall_k_f3
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp L_JU_PROTO(%rdx),%rcx
    jne JIT_X
    UCK_BODY 0, 3

ST ucall_s_f4
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp %rdx,%rcx
    jne JIT_X
    UCK_BODY 1, 4

ST ucall_k_f4
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp L_JU_PROTO(%rdx),%rcx
    jne JIT_X
    UCK_BODY 0, 4

ST ucall_s_f5
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp %rdx,%rcx
    jne JIT_X
    UCK_BODY 1, 5

ST ucall_k_f5
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp L_JU_PROTO(%rdx),%rcx
    jne JIT_X
    UCK_BODY 0, 5

ST ucall_s_f6
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp %rdx,%rcx
    jne JIT_X
    UCK_BODY 1, 6

ST ucall_k_f6
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp L_JU_PROTO(%rdx),%rcx
    jne JIT_X
    UCK_BODY 0, 6

ST ucall_s_f7
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp %rdx,%rcx
    jne JIT_X
    UCK_BODY 1, 7

ST ucall_k_f7
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp L_JU_PROTO(%rdx),%rcx
    jne JIT_X
    UCK_BODY 0, 7

ST ucall_s_f8
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp %rdx,%rcx
    jne JIT_X
    UCK_BODY 1, 8

ST ucall_k_f8
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp L_JU_PROTO(%rdx),%rcx
    jne JIT_X
    UCK_BODY 0, 8

# a function calling itself with no locals beyond its parameters (fib): no nil fill, and no register juggling -- the callee
# runs with the same constant table, and returns with r12 at its own base, from which the caller's base is recomputed
ST ucall_s0
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    movabs $HQ2,%rdx
    cmp %rdx,%rcx
    jne JIT_X
    cmpq $0,L_VM_ILEFT(%rbx)
    je JIT_X
    cmp L_VM_JFLIM(%rbx),%r15
    jae JIT_X
    lea H0+16(%r12),%r8
    lea H3(%r8),%r9
    cmp L_VM_STACK_END(%rbx),%r9
    ja JIT_X
    decq L_VM_ILEFT(%rbx)
    movabs $HQ,%r9
    mov %r9,L_FR_PC(%r15)
    add $L_FRAME,%r15
    incl L_VM_NFRAMES(%rbx)
    mov %rax,L_FR_FN(%r15)
    mov %r8,L_FR_BASE(%r15)
    movl $0,L_FR_KIND(%r15)
    mov L_VM_NDR(%rbx),%r9d
    mov %r9d,L_FR_DBASE(%r15)
    mov L_PROTO_CODE(%rdx),%r9
    mov %r9,L_FR_PC(%r15)
    mov %r8,%r12
    call JIT_T
    sub $(H0+16),%r12

# a call of a leaf predicate (jit_pure.c): callee slot H0, 1..3 integer arguments in the slots after it, HQ = the callee's Proto,
# HQ2 = the leaf function (arguments in rdi rsi rdx, result in rax, rdx != 0 asks for the interpreter), H3 = tag of the result.
# Every failed guard leaves through JIT_X before anything has been done.
.macro LEAF_HEAD
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    movabs $HQ,%rcx
    cmp L_SFUNC_PROTO(%rax),%rcx
    jne JIT_X
.endm
.macro LEAF_TAIL
    movabs $HQ2,%rax
    call *%rax
    test %edx,%edx
    jnz JIT_X
    movq $H3,H0(%r12)
    mov %rax,H0+8(%r12)
.endm
ST leaf1
    LEAF_HEAD
    cmpq $T_INT,H0+16(%r12)
    jne JIT_X
    mov H0+24(%r12),%rdi
    LEAF_TAIL

ST leaf2
    LEAF_HEAD
    cmpq $T_INT,H0+16(%r12)
    jne JIT_X
    cmpq $T_INT,H0+32(%r12)
    jne JIT_X
    mov H0+24(%r12),%rdi
    mov H0+40(%r12),%rsi
    LEAF_TAIL

ST leaf3
    LEAF_HEAD
    cmpq $T_INT,H0+16(%r12)
    jne JIT_X
    cmpq $T_INT,H0+32(%r12)
    jne JIT_X
    cmpq $T_INT,H0+48(%r12)
    jne JIT_X
    mov H0+24(%r12),%rdi
    mov H0+40(%r12),%rsi
    mov H0+56(%r12),%rdx
    LEAF_TAIL

# CALL with H1 arguments; the callee value is slot H0, the arguments follow.
ST ucall
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax                     # SFunc *
    mov L_SFUNC_PROTO(%rax),%rcx
    test %rcx,%rcx
    jz JIT_X
    mov L_PROTO_JUNIT(%rcx),%rdx            # JitUnit *
    test %rdx,%rdx
    jz JIT_X
    UC_CHECKS H1
    UC_EFFECT H1, 0, $0, $0, HQ

# the same after jh_lua_args, which has checked everything and has filled every local of the callee; H1: the frame's kind
ST ucall_v
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    mov L_PROTO_JUNIT(%rcx),%rdx
    lea H0+16(%r12),%r8
    UC_EFFECT 0x7fffffff, H1, $0, $0, HQ

# the call of ucall where the callee is a compiled function with as many parameters as there are arguments; eax = 2: done, 0: nothing has happened (jh_lua_args)
ST ucall_t
    cmpq $T_FUNCTION,H0(%r12)
    jne 9f
    mov H0+8(%r12),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    test %rcx,%rcx
    jz 9f
    mov L_PROTO_JUNIT(%rcx),%rdx
    test %rdx,%rdx
    jz 9f
    movzwl L_PROTO_CFAST(%rcx),%ecx         # exactly as many, no defaults, no rest
    sub $2,%ecx
    cmp $H1,%ecx
    jne 9f
    cmpq $0,L_VM_ILEFT(%rbx)
    je 9f
    cmp L_VM_JFLIM(%rbx),%r15
    jae 9f
    lea H0+16(%r12),%r8
    mov L_JU_NEED(%rdx),%r9
    add %r8,%r9
    cmp L_VM_STACK_END(%rbx),%r9
    ja 9f
    UC_EFFECT H1, 0, $0, $0, HQ
    mov $2,%eax
    jmp 8f
9:  xor %eax,%eax
8:

# does the caller take the values of `return a, b` one by one (OP_Q_RET_MV)?  eax = 2: yes, 0: it wants a list
ST mvchk
    mov %r15,%rdx
1:  cmpl $0,L_FR_KIND(%rdx)
    jne 9f
    cmp L_VM_FRAMES(%rbx),%rdx
    jbe 9f
    sub $L_FRAME,%rdx
    mov L_FR_PC(%rdx),%rcx
    movzbl (%rcx),%ecx
    cmp $L_OP_RETURN,%ecx                   # it hands on what this function gives
    je 1b
    cmp $L_OP_POP,%ecx
    je 8f
    sub $L_OP_Q_ONE,%ecx
    cmp $(L_OP_Q_MV4 - L_OP_Q_ONE),%ecx
    ja 9f
8:  mov $2,%eax
    jmp 7f
9:  xor %eax,%eax
7:

# method call on an instance: slot H0 = receiver, H1 more arguments, the method value is constant H2 (kt). Moves the
# receiver and arguments up one slot and puts the method below them, exactly like the interpreter does.
.macro UINVOKE kind
    mov H2+8(%r13),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    test %rcx,%rcx
    jz JIT_X
    mov L_PROTO_JUNIT(%rcx),%rdx
    test %rdx,%rdx
    jz JIT_X
    UC_CHECKS H1+1
    mov $H1,%r10d                           # shift slots H1 .. 0 up by one
3:  mov %r10,%r11
    shl $4,%r11
    mov H0(%r12,%r11),%r9
    mov %r9,H0+16(%r12,%r11)
    mov H0+8(%r12,%r11),%r9
    mov %r9,H0+24(%r12,%r11)
    dec %r10
    jns 3b
    mov H2(%r13),%r9
    mov %r9,H0(%r12)
    mov %rax,H0+8(%r12)
    UC_EFFECT H1+1, \kind, $0, $0, HQ
.endm
ST uinvoke
    UINVOKE 0
ST uinvoke_d                    # __setindex: frame kind 5, the interpreter drops the result if it finishes the call
    UINVOKE 5

# polymorphic method call on an instance: slot H0 = receiver, H1 more arguments, constant H2 (kt, an int) = the site's cache
# {cls[4], fn[4]}, HQ = pc to resume the caller at, HQ2 = jh_pic(vm, cache, cls) -> SFunc* or 0 (resolves and remembers the
# receiver class's method). The receiver's class picks the method (four classes without leaving the code); a receiver that is
# not an instance, a class the helper cannot resolve, or a method without compiled code leaves through JIT_X before anything has
# been done, and the interpreter repeats the call. Otherwise the same as uinvoke.
ST pinvoke
    cmpq $T_INSTANCE,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    mov L_INST_CLS(%rax),%rax               # the receiver's class
    mov H2+8(%r13),%rdx                     # the cache
    mov L_CLS_ID(%rax),%ecx                 # direct-mapped by the class number: slot (id & 63), classes at 64, methods at 576
    and $63,%ecx
    cmp 64(%rdx,%rcx,8),%rax
    jne 8f
    mov 576(%rdx,%rcx,8),%rax
    jmp 9f
8:  mov %rbx,%rdi                           # miss: resolve and remember
    mov %rdx,%rsi
    mov %rax,%rdx
    movabs $HQ2,%rax
    call *%rax
    test %rax,%rax
    jz JIT_X
9:  mov L_SFUNC_PROTO(%rax),%rcx
    test %rcx,%rcx
    jz JIT_X
    mov L_PROTO_JUNIT(%rcx),%rdx
    test %rdx,%rdx
    jz JIT_X
    UC_CHECKS H1+1
    mov $H1,%r10d                           # shift slots H1 .. 0 up by one
3:  mov %r10,%r11
    shl $4,%r11
    mov H0(%r12,%r11),%r9
    mov %r9,H0+16(%r12,%r11)
    mov H0+8(%r12,%r11),%r9
    mov %r9,H0+24(%r12,%r11)
    dec %r10
    jns 3b
    movq $T_FUNCTION,H0(%r12)
    mov %rax,H0+8(%r12)
    UC_EFFECT H1+1, 0, $0, $0, HQ

# new instance of class %rsi -> %rax. The fast path is jit_new_inst / new_obj / pool_alloc spelled out (no collection due, the
# size class has a free block, the heap limit is not reached, 14 fields at most); otherwise the C helper runs with the
# stack top \spo (a frame offset) published to the GC. Clobbers rcx rdx rdi r8 r9 r10.
.macro NEWINST spo
    mov L_CLS_NF(%rsi),%ecx
    cmp $14,%ecx
    ja 8f
    mov L_VM_BYTES(%rbx),%rax
    cmp L_VM_GCNEXT(%rbx),%rax
    jae 8f
    mov %rcx,%rdx
    shl $4,%rdx
    add $L_INST_SLOTS,%rdx
    add %rdx,%rax
    cmp L_VM_MAXHEAP(%rbx),%rax
    ja 8f
    lea 2(%rcx),%r10                        # size class (L_INST_SLOTS = 32 = 2 * 16)
    mov L_VM_POOLFREE(%rbx,%r10,8),%r8
    test %r8,%r8
    jz 8f
    mov (%r8),%r9
    mov %r9,L_VM_POOLFREE(%rbx,%r10,8)
    mov %rax,L_VM_BYTES(%rbx)
    mov L_VM_NEXTID(%rbx),%eax
    inc %eax
    mov %eax,L_VM_NEXTID(%rbx)
    shl $32,%rax
    or $9,%rax                              # T_INSTANCE
    mov %rax,(%r8)                          # type, marked, id
    mov L_VM_OBJS(%rbx),%rax
    mov %rax,8(%r8)                         # next
    mov %r8,L_VM_OBJS(%rbx)
    mov %rsi,L_INST_CLS(%r8)
    mov %rcx,L_INST_NSLOTS(%r8)             # nslots (the padding word is zeroed with it)
    mov L_CLS_DFLT(%rsi),%r9
    xor %r10d,%r10d
    test %r9,%r9
    jz 6f
5:  cmp %rcx,%r10                           # copy the default slot values
    jge 7f
    mov %r10,%rdx
    shl $4,%rdx
    mov (%r9,%rdx),%rax
    mov %rax,L_INST_SLOTS(%r8,%rdx)
    mov 8(%r9,%rdx),%rax
    mov %rax,L_INST_SLOTS+8(%r8,%rdx)
    inc %r10
    jmp 5b
6:  cmp %rcx,%r10                           # all nil
    jge 7f
    mov %r10,%rdx
    shl $4,%rdx
    movq $0,L_INST_SLOTS(%r8,%rdx)
    movq $0,L_INST_SLOTS+8(%r8,%rdx)
    inc %r10
    jmp 6b
7:  mov %r8,%rax
    jmp 9f
8:  lea \spo(%r12),%rax                     # slow path: the helper may collect
    mov %rax,L_VM_SP(%rbx)
    mov %rbx,%rdi
    call *L_VM_JNEW(%rbx)
9:
.endm

# construction through the fast path (class in slot H0 with H1 arguments after it, init method = constant H2, H3 = byte
# offset of the stack top, HQ = the class, HQ2 = pc to resume the caller at): checks everything first, then allocates (the one step that cannot fail),
# then calls init with the new instance as `self`; the frame is a constructor frame (kind 4) that returns the instance.
ST uctor
    cmpq $8,H0(%r12)            # T_CLASS
    jne JIT_X
    movabs $HQ,%rcx
    cmp %rcx,H0+8(%r12)
    jne JIT_X
    mov H2+8(%r13),%rax
    mov L_SFUNC_PROTO(%rax),%rcx
    test %rcx,%rcx
    jz JIT_X
    mov L_PROTO_JUNIT(%rcx),%rdx
    test %rdx,%rdx
    jz JIT_X
    UC_CHECKS H1+1
    mov H0+8(%r12),%rsi
    NEWINST H3                  # rax = new instance (the GC scans the stack up to H3 if the helper runs)
    mov %rax,%rdi
    mov $H1,%r10d               # arguments move up one slot: slots H1 .. 1
4:  test %r10,%r10
    jz 5f
    mov %r10,%r11
    shl $4,%r11
    mov H0(%r12,%r11),%r9
    mov %r9,H0+16(%r12,%r11)
    mov H0+8(%r12,%r11),%r9
    mov %r9,H0+24(%r12,%r11)
    dec %r10
    jmp 4b
5:  movq $9,H0+16(%r12)         # self
    mov %rdi,H0+24(%r12)
    mov H2(%r13),%r9            # init
    mov %r9,H0(%r12)
    mov H2+8(%r13),%rax
    mov %rax,H0+8(%r12)
    mov L_SFUNC_PROTO(%rax),%rcx
    mov L_PROTO_JUNIT(%rcx),%rdx
    lea H0+16(%r12),%r8
    mov L_VM_NFRAMES(%rbx),%ecx
    UC_EFFECT H1+1, 4, $9, %rdi, HQ2

ST unew0                        # class (no init, no arguments) in slot H0 -> new instance; H3 = stack top, HQ = class
    cmpq $8,H0(%r12)
    jne JIT_X
    movabs $HQ,%rcx
    cmp %rcx,H0+8(%r12)
    jne JIT_X
    cmpq $0,L_VM_ILEFT(%rbx)
    je JIT_X
    decq L_VM_ILEFT(%rbx)
    mov H0+8(%r12),%rsi
    NEWINST H3
    movq $9,H0(%r12)
    mov %rax,H0+8(%r12)

# inlined construction: slot H0 must hold the class HQ
ST ucls
    cmpq $8,H0(%r12)
    jne JIT_X
    movabs $HQ,%rcx
    cmp %rcx,H0+8(%r12)
    jne JIT_X

# inlined construction: a new instance of the class HQ in %rax, header only (the compiler stores the default slot values);
# H1 = number of slots (14 at most), H2 = its size in bytes, H0 = stack top (a frame offset) published to the GC when the helper runs
ST unewc
    movabs $HQ,%rsi
    mov $H1,%ecx
    mov L_VM_BYTES(%rbx),%rax
    cmp L_VM_GCNEXT(%rbx),%rax
    jae 8f
    add $H2,%rax
    cmp L_VM_MAXHEAP(%rbx),%rax
    ja 8f
    lea 2(%rcx),%r10
    mov L_VM_POOLFREE(%rbx,%r10,8),%r8
    test %r8,%r8
    jz 8f
    mov (%r8),%r9
    mov %r9,L_VM_POOLFREE(%rbx,%r10,8)
    mov %rax,L_VM_BYTES(%rbx)
    mov L_VM_NEXTID(%rbx),%eax
    inc %eax
    mov %eax,L_VM_NEXTID(%rbx)
    shl $32,%rax
    or $9,%rax
    mov %rax,(%r8)
    mov L_VM_OBJS(%rbx),%rax
    mov %rax,8(%r8)
    mov %r8,L_VM_OBJS(%rbx)
    mov %rsi,L_INST_CLS(%r8)
    mov %rcx,L_INST_NSLOTS(%r8)
    mov %r8,%rax
    jmp 9f
8:  lea H0(%r12),%rax
    mov %rax,L_VM_SP(%rbx)
    mov %rbx,%rdi
    call *L_VM_JNEW(%rbx)
9:

# ---- instances ----------------------------------------------------------------------------------------------
ST gcls                         # slot H0 must hold an instance of the class HQ
    cmpq $9,H0(%r12)            # T_INSTANCE
    jne JIT_X
    mov H0+8(%r12),%rax
    movabs $HQ,%rcx
    cmp %rcx,L_INST_CLS(%rax)
    jne JIT_X

ST ldfld                        # slot H0 <- field (byte offset H2 into the instance) of the instance in slot H1
    mov H1+8(%r12),%rax
    mov H2(%rax),%rcx
    mov H2+8(%rax),%rdx
    mov %rcx,H0(%r12)
    mov %rdx,H0+8(%r12)

ST ldfld_i                      # as ldfld, the field must be an int: rax <- its payload
    mov H1+8(%r12),%rax
    cmpq $2,H2(%rax)
    jne JIT_X
    mov H2+8(%rax),%rax
    movq $2,H0(%r12)
    mov %rax,H0+8(%r12)

ST ldfld_f                      # as ldfld, the field must be a float: xmm0 <- its payload
    mov H1+8(%r12),%rax
    cmpq $3,H2(%rax)
    jne JIT_X
    movsd H2+8(%rax),%xmm0
    movq $3,H0(%r12)
    movsd %xmm0,H0+8(%r12)

ST stfld                        # field H2 of the instance in slot H0 <- slot H1
    mov H0+8(%r12),%rax
    mov H1(%r12),%rcx
    WB_RAX_RCX
    mov H1+8(%r12),%rdx
    mov %rcx,H2(%rax)
    mov %rdx,H2+8(%rax)

ST stfldk                       # field H2 of the instance in slot H0 <- constant H1
    mov H0+8(%r12),%rax
    mov H1(%r13),%rcx
    WB_RAX_RCX
    mov H1+8(%r13),%rdx
    mov %rcx,H2(%rax)
    mov %rdx,H2+8(%rax)

# ---- upvalues: the current closure is frame->fn ---------------------------------------------------------
ST ldup                         # slot H0 <- upvalue (byte offset H1 into up[])
    mov L_FR_FN(%r15),%rax
    mov L_SFUNC_UP(%rax),%rax
    mov H1(%rax),%rax
    mov L_CELL_V(%rax),%rcx
    mov L_CELL_V+8(%rax),%rdx
    mov %rcx,H0(%r12)
    mov %rdx,H0+8(%r12)

ST stup                         # upvalue (byte offset H1) <- slot H0
    mov L_FR_FN(%r15),%rax
    mov L_SFUNC_UP(%rax),%rax
    mov H1(%rax),%rax
    mov H0(%r12),%rcx
    WB_RAX_RCX
    mov H0+8(%r12),%rdx
    mov %rcx,L_CELL_V(%rax)
    mov %rdx,L_CELL_V+8(%rax)

ST stupk                        # upvalue (byte offset H1) <- constant H0
    mov L_FR_FN(%r15),%rax
    mov L_SFUNC_UP(%rax),%rax
    mov H1(%rax),%rax
    mov H0(%r13),%rcx
    WB_RAX_RCX
    mov H0+8(%r13),%rdx
    mov %rcx,L_CELL_V(%rax)
    mov %rdx,L_CELL_V+8(%rax)


# ---- inlined calls ------------------------------------------------------------------------------------------
# guard for a callee the compiler inlines: slot H0 holds a function whose proto is HQ, the budget / frame count / stack
# have room for the frame the interpreter would push (H1 = bytes the callee needs). Nothing has happened if one fails.
ST ginl
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    movabs $HQ,%rcx
    cmp L_SFUNC_PROTO(%rax),%rcx
    jne JIT_X
    cmpq $0,L_VM_ILEFT(%rbx)
    je JIT_X
    mov L_VM_NFRAMES(%rbx),%ecx
    cmp L_VM_JFMAX(%rbx),%ecx
    jge JIT_X
    lea H0+16(%r12),%r8
    add $H1,%r8
    cmp L_VM_STACK_END(%rbx),%r8
    ja JIT_X
    decq L_VM_ILEFT(%rbx)


# resources for an inlined method call (the callee is a constant, nothing to compare): same checks as ginl, slot H0 is
# where the method value will go
ST ginlr
    cmpq $0,L_VM_ILEFT(%rbx)
    je JIT_X
    mov L_VM_NFRAMES(%rbx),%ecx
    cmp L_VM_JFMAX(%rbx),%ecx
    jge JIT_X
    lea H0+16(%r12),%r8
    add $H1,%r8
    cmp L_VM_STACK_END(%rbx),%r8
    ja JIT_X
    decq L_VM_ILEFT(%rbx)

# the same two checks for a loop region: the frame and stack room an inlined call needs is checked once when the region
# is entered (jit_site, from JRegion.inl_extent), so only the instruction budget is left per call
ST ginln                        # slot H0 holds the function with prototype HQ
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    movabs $HQ,%rcx
    cmp L_SFUNC_PROTO(%rax),%rcx
    jne JIT_X
    cmpq $0,L_VM_ILEFT(%rbx)
    je JIT_X
    decq L_VM_ILEFT(%rbx)

ST ginlrn
    cmpq $0,L_VM_ILEFT(%rbx)
    je JIT_X
    decq L_VM_ILEFT(%rbx)

# upvalue access in an inlined callee: the closure is the function value in slot H2
ST ldupi                        # slot H0 <- upvalue (byte offset H1 into up[]) of the closure in slot H2
    mov H2+8(%r12),%rax
    mov L_SFUNC_UP(%rax),%rax
    mov H1(%rax),%rax
    mov L_CELL_V(%rax),%rcx
    mov L_CELL_V+8(%rax),%rdx
    mov %rcx,H0(%r12)
    mov %rdx,H0+8(%r12)

ST stupi                        # upvalue (byte offset H1) of the closure in slot H2 <- slot H0
    mov H2+8(%r12),%rax
    mov L_SFUNC_UP(%rax),%rax
    mov H1(%rax),%rax
    mov H0(%r12),%rcx
    WB_RAX_RCX
    mov H0+8(%r12),%rdx
    mov %rcx,L_CELL_V(%rax)
    mov %rdx,L_CELL_V+8(%rax)

ST stupki                       # upvalue (byte offset H1) of the closure in slot H2 <- constant H0
    mov H2+8(%r12),%rax
    mov L_SFUNC_UP(%rax),%rax
    mov H1(%rax),%rax
    mov H0(%r13),%rcx
    WB_RAX_RCX
    mov H0+8(%r13),%rdx
    mov %rcx,L_CELL_V(%rax)
    mov %rdx,L_CELL_V+8(%rax)

ST jmp
    jmp JIT_T

ST tick                         # back edge: subtract first; carry means the budget was already zero
    subq $1,H0(%rbx)
    jnc JIT_T
    movq $0,H0(%rbx)            # keep the interpreter-visible exhausted value at zero
    jmp JIT_X

# ---- guards ----------------------------------------------------------------------------------------------
ST gtag                         # frame slot H0 must have type word H1
    cmpq $H1,H0(%r12)
    jne JIT_X

ST gcls_mod                     # module variable at byte offset H0 must hold an instance of the class HQ
    cmpq $9,H0(%r14)            # T_INSTANCE
    jne JIT_X
    mov H0+8(%r14),%rax
    movabs $HQ,%rcx
    cmp %rcx,L_INST_CLS(%rax)
    jne JIT_X

ST gimm                         # int payload of frame slot H0 must be H1 (a region entry guard: the step of a range loop)
    cmpq $H1,H0+8(%r12)
    jne JIT_X

ST gtag_mod                     # module variable at byte offset H0 must have type word H1
    cmpq $H1,H0(%r14)
    jne JIT_X

ST gnonneg                      # int slot H0 must be non-negative
    cmpq $0,H0+8(%r12)
    js JIT_X

ST gnz                          # int slot H0 must be non-zero
    cmpq $0,H0+8(%r12)
    je JIT_X

# ---- moves -----------------------------------------------------------------------------------------------
ST mov                          # slot H0 <- slot H1
    mov H1(%r12),%rax
    mov H1+8(%r12),%rcx
    mov %rax,H0(%r12)
    mov %rcx,H0+8(%r12)

ST movk                         # slot H0 <- constant H1
    mov H1(%r13),%rax
    mov H1+8(%r13),%rcx
    mov %rax,H0(%r12)
    mov %rcx,H0+8(%r12)

ST ldmod                        # slot H0 <- module variable at byte offset H2
    mov H2(%r14),%rcx
    mov H2+8(%r14),%rdx
    mov %rcx,H0(%r12)
    mov %rdx,H0+8(%r12)

ST stmod                        # module variable at byte offset H0 <- slot H2
    mov H2(%r12),%rcx
    mov H2+8(%r12),%rdx
    mov %rcx,H0(%r14)
    mov %rdx,H0+8(%r14)

# ---- integer arithmetic: dst H0, a H1, b H2.  forms: rr slot/slot, rk slot/const, kr const/slot -----------
.macro IARITH nm, insn
    ST i\nm\()_rr
    mov H1+8(%r12),%rax
    \insn H2+8(%r12),%rax
    jo JIT_X
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    ST i\nm\()_rk
    mov H1+8(%r12),%rax
    \insn H2+8(%r13),%rax
    jo JIT_X
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    ST i\nm\()_kr
    mov H1+8(%r13),%rax
    \insn H2+8(%r12),%rax
    jo JIT_X
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    # variants for a destination already known to hold an int tag: no tag store
    ST i\nm\()_rr_n
    mov H1+8(%r12),%rax
    \insn H2+8(%r12),%rax
    jo JIT_X
    mov %rax,H0+8(%r12)
    ST i\nm\()_rk_n
    mov H1+8(%r12),%rax
    \insn H2+8(%r13),%rax
    jo JIT_X
    mov %rax,H0+8(%r12)
    ST i\nm\()_kr_n
    mov H1+8(%r13),%rax
    \insn H2+8(%r12),%rax
    jo JIT_X
    mov %rax,H0+8(%r12)
.endm
IARITH add, add
IARITH sub, sub
IARITH mul, imul

# bitwise operations on ints (no overflow possible) and shifts: a count outside 0 .. 63 leaves to the interpreter (error / saturation)
.macro IBIT nm, insn
    ST ib\nm\()_rr
    mov H1+8(%r12),%rax
    \insn H2+8(%r12),%rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    ST ib\nm\()_rk
    mov H1+8(%r12),%rax
    \insn H2+8(%r13),%rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    ST ib\nm\()_kr
    mov H1+8(%r13),%rax
    \insn H2+8(%r12),%rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
.endm
IBIT and, and
IBIT or, or
IBIT xor, xor

.macro ISHIFT nm, insn
    ST ib\nm\()_rr
    mov H1+8(%r12),%rax
    mov H2+8(%r12),%rcx
    cmp $63,%rcx
    ja JIT_X
    \insn %cl,%rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    ST ib\nm\()_rk
    mov H1+8(%r12),%rax
    mov H2+8(%r13),%rcx
    cmp $63,%rcx
    ja JIT_X
    \insn %cl,%rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    ST ib\nm\()_kr
    mov H1+8(%r13),%rax
    mov H2+8(%r12),%rcx
    cmp $63,%rcx
    ja JIT_X
    \insn %cl,%rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
.endm
ISHIFT shl, shl
ISHIFT sar, sar

# floor division and modulo: divisor 0 and -1 leave to the interpreter (error / overflow cases)
.macro IDIVMOD nm, ld_a, ra, ld_b, rb, fa, fb
    ST i\nm\()_\fa\fb
    mov H1+8(\ra),%rax
    mov H2+8(\rb),%rcx
    test %rcx,%rcx
    jz JIT_X
    cmp $-1,%rcx
    je JIT_X
    cqo
    idiv %rcx
.endm
.macro IFDIV_TAIL
    test %rdx,%rdx
    jz 1f
    xor %rcx,%rdx
    jns 1f
    dec %rax
1:  movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
.endm
.macro IMOD_TAIL
    test %rdx,%rdx
    jz 1f
    mov %rdx,%r8
    xor %rcx,%r8
    jns 1f
    add %rcx,%rdx
1:  movq $T_INT,H0(%r12)
    mov %rdx,H0+8(%r12)
.endm
IDIVMOD fdiv, 0, %r12, 0, %r12, r, r
IFDIV_TAIL
IDIVMOD fdiv, 0, %r12, 0, %r13, r, k
IFDIV_TAIL
IDIVMOD fdiv, 0, %r13, 0, %r12, k, r
IFDIV_TAIL
IDIVMOD mod, 0, %r12, 0, %r12, r, r
IMOD_TAIL
IDIVMOD mod, 0, %r12, 0, %r13, r, k
IMOD_TAIL
IDIVMOD mod, 0, %r13, 0, %r12, k, r
IMOD_TAIL

# x % c and x // c for a constant divisor c > 0 that is not a power of two: multiply by the reciprocal (Hacker's
# Delight, unsigned round-up method). H1 = x slot, H2 = c, H3 = shift, HQ = magic. Negative x takes an idiv path.
# x % c where the compiler has proved x >= 0 and x is held in the pinned rbp register.
# H2 = c, H3 = shift, HQ = unsigned reciprocal. No sign test, fallback divide, or frame-slot load.
ST imod_m_np
    mov %rbp,%r8
    movabs $HQ,%rax
    mul %r8
    mov %r8,%rax
    sub %rdx,%rax
    shr $1,%rax
    add %rdx,%rax
    .byte 0x48, 0xc1, 0xe8, HB3
    imul $H2,%rax,%rax
    sub %rax,%r8
    movq $T_INT,H0(%r12)
    mov %r8,H0+8(%r12)

ST imod_m
    mov H1+8(%r12),%rax
    mov %rax,%r8
    test %r8,%r8
    js 2f
    movabs $HQ,%rax
    mul %r8
    mov %r8,%rax
    sub %rdx,%rax
    shr $1,%rax
    add %rdx,%rax
    .byte 0x48, 0xc1, 0xe8, HB3
    imul $H2,%rax,%rax
    sub %rax,%r8
    jmp 3f
2:  mov %r8,%rax
    mov $H2,%ecx
    cqo
    idiv %rcx
    mov %rdx,%r8
    test %rdx,%rdx
    jz 3f
    add %rcx,%r8
3:  movq $T_INT,H0(%r12)
    mov %r8,H0+8(%r12)

ST ifdiv_m
    mov H1+8(%r12),%rax
    mov %rax,%r8
    test %r8,%r8
    js 2f
    movabs $HQ,%rax
    mul %r8
    mov %r8,%rax
    sub %rdx,%rax
    shr $1,%rax
    add %rdx,%rax
    .byte 0x48, 0xc1, 0xe8, HB3
    jmp 3f
2:  mov %r8,%rax
    mov $H2,%ecx
    cqo
    idiv %rcx
    test %rdx,%rdx
    jz 3f
    dec %rax
3:  movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)

# x % 2^k (H2 = 2^k - 1, an immediate), x // 2^k (H2 = k): an arithmetic mask / shift is the floor semantics
ST imod_p2
    mov H1+8(%r12),%rax
    and $H2,%rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
ST ifdiv_p2
    mov H1+8(%r12),%rax
    mov $H2,%ecx
    sar %cl,%rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)

# a / b on ints gives a float; b == 0 is an error left to the interpreter
ST idiv_rr
    cmpq $0,H2+8(%r12)
    je JIT_X
    xorps %xmm0,%xmm0
    cvtsi2sdq H1+8(%r12),%xmm0
    xorps %xmm1,%xmm1
    cvtsi2sdq H2+8(%r12),%xmm1
    divsd %xmm1,%xmm0
    movq $T_FLOAT,H0(%r12)
    movsd %xmm0,H0+8(%r12)

# ---- float arithmetic: operand types f/i (an int operand is converted), forms rr rk kr ----------------------
.macro LDF x, t, hole, r
.ifc \t,f
    movsd \hole+8(\r),\x
.else
    xorps \x,\x
    cvtsi2sdq \hole+8(\r),\x
.endif
.endm
.macro FARITH nm, insn, ta, fa, ra, tb, fb, rb
    ST f\nm\()_\ta\tb\()_\fa\fb
    LDF %xmm0, \ta, H1, \ra
    LDF %xmm1, \tb, H2, \rb
    \insn %xmm1,%xmm0
    movq $T_FLOAT,H0(%r12)
    movsd %xmm0,H0+8(%r12)
    ST f\nm\()_\ta\tb\()_\fa\fb\()_n          # destination already holds a float tag
    LDF %xmm0, \ta, H1, \ra
    LDF %xmm1, \tb, H2, \rb
    \insn %xmm1,%xmm0
    movsd %xmm0,H0+8(%r12)
.endm
.macro FARITH_ALL nm, insn
    .irp tt,ff,fi,if
    .ifc \tt,ff
    FARITH \nm,\insn,f,r,%r12,f,r,%r12
    FARITH \nm,\insn,f,r,%r12,f,k,%r13
    FARITH \nm,\insn,f,k,%r13,f,r,%r12
    .endif
    .ifc \tt,fi
    FARITH \nm,\insn,f,r,%r12,i,r,%r12
    FARITH \nm,\insn,f,r,%r12,i,k,%r13
    FARITH \nm,\insn,f,k,%r13,i,r,%r12
    .endif
    .ifc \tt,if
    FARITH \nm,\insn,i,r,%r12,f,r,%r12
    FARITH \nm,\insn,i,r,%r12,f,k,%r13
    FARITH \nm,\insn,i,k,%r13,f,r,%r12
    .endif
    .endr
.endm
FARITH_ALL add, addsd
FARITH_ALL sub, subsd
FARITH_ALL mul, mulsd

# division: a zero divisor is left to the interpreter (it raises the error)
.macro FDIV ta, fa, ra, tb, fb, rb
    ST fdiv_\ta\tb\()_\fa\fb
    LDF %xmm0, \ta, H1, \ra
    LDF %xmm1, \tb, H2, \rb
    xorpd %xmm2,%xmm2
    ucomisd %xmm2,%xmm1
    je JIT_X
    divsd %xmm1,%xmm0
    movq $T_FLOAT,H0(%r12)
    movsd %xmm0,H0+8(%r12)
    ST fdiv_\ta\tb\()_\fa\fb\()_n
    LDF %xmm0, \ta, H1, \ra
    LDF %xmm1, \tb, H2, \rb
    xorpd %xmm2,%xmm2
    ucomisd %xmm2,%xmm1
    je JIT_X
    divsd %xmm1,%xmm0
    movsd %xmm0,H0+8(%r12)
.endm
FDIV f,r,%r12,f,r,%r12
FDIV f,r,%r12,f,k,%r13
FDIV f,k,%r13,f,r,%r12
FDIV f,r,%r12,i,r,%r12
FDIV f,r,%r12,i,k,%r13
FDIV f,k,%r13,i,r,%r12
FDIV i,r,%r12,f,r,%r12
FDIV i,r,%r12,f,k,%r13
FDIV i,k,%r13,f,r,%r12

# negation
ST ineg
    mov H1+8(%r12),%rax
    neg %rax
    jo JIT_X
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
ST ibnot
    mov H1+8(%r12),%rax
    not %rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
ST fneg
    mov H1+8(%r12),%rax
    btc $63,%rax
    movq $T_FLOAT,H0(%r12)
    mov %rax,H0+8(%r12)

# math.sqrt(x) for a float x (a negative x is an error left to the interpreter)
ST fsqrt
    movsd H1+8(%r12),%xmm0
    xorpd %xmm1,%xmm1
    ucomisd %xmm1,%xmm0
    jb JIT_X
    sqrtsd %xmm0,%xmm0
    movq $T_FLOAT,H0(%r12)
    movsd %xmm0,H0+8(%r12)

# math.abs / min / max of ints (the argument types are known to be int): inline, no helper call.
# abs(INT64_MIN) is an error left to the interpreter.
ST iabs
    mov H1+8(%r12),%rax
    mov %rax,%rcx
    neg %rcx
    jo JIT_X
    test %rax,%rax
    cmovs %rcx,%rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)

ST imin
    mov H1+8(%r12),%rax
    mov H2+8(%r12),%rcx
    cmp %rcx,%rax
    cmovg %rcx,%rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)

ST imax
    mov H1+8(%r12),%rax
    mov H2+8(%r12),%rcx
    cmp %rcx,%rax
    cmovl %rcx,%rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)

ST i2f                          # slot H0 <- float(int slot H1)
    xorps %xmm0,%xmm0
    cvtsi2sdq H1+8(%r12),%xmm0
    movq $T_FLOAT,H0(%r12)
    movsd %xmm0,H0+8(%r12)

# int slot H0 must be within +-2^53 (exactly representable as a double, so a float comparison is exact)
ST gi53
    mov H0+8(%r12),%rax
    sar $53,%rax
    inc %rax
    cmp $1,%rax
    ja JIT_X

# ---- conditional branches (taken to JIT_T): ints ------------------------------------------------------------
.macro IBR nm, cc, ncc
    ST ibr_\nm\()_t_rr
    mov H1+8(%r12),%rax
    cmp H2+8(%r12),%rax
    j\cc JIT_T
    ST ibr_\nm\()_t_rk
    mov H1+8(%r12),%rax
    cmp H2+8(%r13),%rax
    j\cc JIT_T
    ST ibr_\nm\()_f_rr
    mov H1+8(%r12),%rax
    cmp H2+8(%r12),%rax
    j\ncc JIT_T
    ST ibr_\nm\()_f_rk
    mov H1+8(%r12),%rax
    cmp H2+8(%r13),%rax
    j\ncc JIT_T
.endm
IBR lt, l, ge
IBR le, le, g
IBR gt, g, le
IBR ge, ge, l
IBR eq, e, ne
IBR ne, ne, e

# ---- conditional branches: floats (NaN compares false except !=) ------------------------------------------
.macro FBRANCH cond, pol, ta, fa, ra, tb, fb, rb
    ST fbr_\cond\()_\pol\()_\ta\tb\()_\fa\fb
.ifc \cond,lt
    LDF %xmm0, \tb, H2, \rb
    LDF %xmm1, \ta, H1, \ra
.else
.ifc \cond,le
    LDF %xmm0, \tb, H2, \rb
    LDF %xmm1, \ta, H1, \ra
.else
    LDF %xmm0, \ta, H1, \ra
    LDF %xmm1, \tb, H2, \rb
.endif
.endif
    ucomisd %xmm1,%xmm0
.ifc \pol,t
.ifc \cond,lt
    ja JIT_T
.endif
.ifc \cond,le
    jae JIT_T
.endif
.ifc \cond,gt
    ja JIT_T
.endif
.ifc \cond,ge
    jae JIT_T
.endif
.ifc \cond,eq
    jp 1f
    je JIT_T
1:
.endif
.ifc \cond,ne
    jne JIT_T
    jp JIT_T
.endif
.else
.ifc \cond,lt
    jbe JIT_T
.endif
.ifc \cond,le
    jb JIT_T
.endif
.ifc \cond,gt
    jbe JIT_T
.endif
.ifc \cond,ge
    jb JIT_T
.endif
.ifc \cond,eq
    jne JIT_T
    jp JIT_T
.endif
.ifc \cond,ne
    jp 1f
    je JIT_T
1:
.endif
.endif
.endm
.macro FBRANCH_COND cond
    .irp pol,t,f
    FBRANCH \cond,\pol,f,r,%r12,f,r,%r12
    FBRANCH \cond,\pol,f,r,%r12,f,k,%r13
    FBRANCH \cond,\pol,f,r,%r12,i,r,%r12
    FBRANCH \cond,\pol,f,r,%r12,i,k,%r13
    FBRANCH \cond,\pol,i,r,%r12,f,r,%r12
    FBRANCH \cond,\pol,i,r,%r12,f,k,%r13
    .endr
.endm
FBRANCH_COND lt
FBRANCH_COND le
FBRANCH_COND gt
FBRANCH_COND ge
FBRANCH_COND eq
FBRANCH_COND ne

# a bool slot H1: branch when it is true (t) / false (f)
ST bbr_t
    cmpl $0,H1+8(%r12)
    jne JIT_T
ST bbr_f
    cmpl $0,H1+8(%r12)
    je JIT_T

# ---- ranges ---------------------------------------------------------------------------------------------
# for-range step: state slots H1 (current), H1+16 (stop), H1+32 (step), all ints. Done -> JIT_T, else the current
# value goes to slot H0 and the state advances.
ST range_next
    mov H1+8(%r12),%rax
    mov H1+24(%r12),%rcx
    mov H1+40(%r12),%r8
    test %r8,%r8
    jle 2f
    cmp %rcx,%rax
    jge JIT_T
    jmp 3f
2:  cmp %rcx,%rax
    jle JIT_T
3:  movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    add %r8,%rax
    jno 4f
    mov %rcx,%rax
4:  mov %rax,H1+8(%r12)

# for-range step with a constant step known at compile time (H2 = the step as a 32-bit immediate): no sign test, no
# reload of the step. Same state layout and overflow rule as range_next (an overflowing advance clamps to stop).
ST range_up                     # step > 0
    mov H1+8(%r12),%rax
    mov H1+24(%r12),%rcx
    cmp %rcx,%rax
    jge JIT_T
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    add $H2,%rax
    jno 4f
    mov %rcx,%rax
4:  mov %rax,H1+8(%r12)

ST range_dn                     # step < 0
    mov H1+8(%r12),%rax
    mov H1+24(%r12),%rcx
    cmp %rcx,%rax
    jle JIT_T
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    add $H2,%rax
    jno 4f
    mov %rcx,%rax
4:  mov %rax,H1+8(%r12)

# Unit steps cannot overflow: current < stop implies current < INT64_MAX (and vice versa for -1).
# The _p forms update the rbp mirror of the yielded loop variable directly and rely on its entry type guard.
ST range_up1
    mov H1+8(%r12),%rax
    mov H1+24(%r12),%rcx
    cmp %rcx,%rax
    jge JIT_T
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    inc %rax
    mov %rax,H1+8(%r12)

ST range_dn1
    mov H1+8(%r12),%rax
    mov H1+24(%r12),%rcx
    cmp %rcx,%rax
    jle JIT_T
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    dec %rax
    mov %rax,H1+8(%r12)

ST range_up1_p
    mov H1+8(%r12),%rax
    mov H1+24(%r12),%rcx
    cmp %rcx,%rax
    jge JIT_T
    mov %rax,H0+8(%r12)
    mov %rax,%rbp
    inc %rax
    mov %rax,H1+8(%r12)

ST range_dn1_p
    mov H1+8(%r12),%rax
    mov H1+24(%r12),%rcx
    cmp %rcx,%rax
    jle JIT_T
    mov %rax,H0+8(%r12)
    mov %rax,%rbp
    dec %rax
    mov %rax,H1+8(%r12)

# ---- arrays: H3 = offsetof(SArray, len), H4 = offsetof(SArray, items) --------------------------------------
ST getidx_rr                    # slot H0 <- array(H1)[int(H2)]; out of range -> interpreter (raises)
    mov H1+8(%r12),%rax
    mov H2+8(%r12),%rcx
    cmp H3(%rax),%rcx
    jae JIT_X
    movzbl L_OBJ_XT(%rax),%edx              # packed array (note T_BOOL / T_INT / T_FLOAT): 8-byte payloads, the note is the type
    lea -1(%rdx),%esi
    mov H4(%rax),%rax
    cmp $2,%esi
    jbe 1f
    shl $4,%rcx
    mov (%rax,%rcx),%rdx
    mov 8(%rax,%rcx),%rsi
    jmp 2f
1:  mov (%rax,%rcx,8),%rsi
2:  mov %rdx,H0(%r12)
    mov %rsi,H0+8(%r12)

ST getidx_rk                    # index is the constant H2
    mov H1+8(%r12),%rax
    mov H2+8(%r13),%rcx
    cmp H3(%rax),%rcx
    jae JIT_X
    movzbl L_OBJ_XT(%rax),%edx              # packed array (note T_BOOL / T_INT / T_FLOAT): 8-byte payloads, the note is the type
    lea -1(%rdx),%esi
    mov H4(%rax),%rax
    cmp $2,%esi
    jbe 1f
    shl $4,%rcx
    mov (%rax,%rcx),%rdx
    mov 8(%rax,%rcx),%rsi
    jmp 2f
1:  mov (%rax,%rcx,8),%rsi
2:  mov %rdx,H0(%r12)
    mov %rsi,H0+8(%r12)

ST setidx_rr                    # array(H0)[int(H1)] <- slot H2
    mov H0+8(%r12),%rax
    mov H1+8(%r12),%rcx
    cmp H3(%rax),%rcx
    jae JIT_X
    movzbl H2(%r12),%edx
    movzbl L_OBJ_XT(%rax),%r8d
    lea -1(%r8),%esi
    cmp $2,%esi
    jbe 3f
    cmp %dl,%r8b                            # a boxed array: its element-type note drops to "unknown" if this value differs
    je 1f
    movb $0,L_OBJ_XT(%rax)
1:  WB_RAX_DL
    mov H4(%rax),%rax
    shl $4,%rcx
    mov H2(%r12),%rdx
    mov H2+8(%r12),%rsi
    mov %rdx,(%rax,%rcx)
    mov %rsi,8(%rax,%rcx)
    jmp 9f
3:  cmp %dl,%r8b                            # a packed array: only a value of its own type fits, anything else is the interpreter's (it unpacks)
    jne JIT_X
    mov H4(%rax),%rax
    mov H2+8(%r12),%rsi
    cmp $T_BOOL,%dl
    jne 4f
    xor %esi,%esi
    cmpl $0,H2+8(%r12)
    setne %sil
4:  mov %rsi,(%rax,%rcx,8)
9:

ST setidx_rk                    # value is the constant H2
    mov H0+8(%r12),%rax
    mov H1+8(%r12),%rcx
    cmp H3(%rax),%rcx
    jae JIT_X
    movzbl H2(%r13),%edx
    movzbl L_OBJ_XT(%rax),%r8d
    lea -1(%r8),%esi
    cmp $2,%esi
    jbe 3f
    cmp %dl,%r8b                            # a boxed array: its element-type note drops to "unknown" if this value differs
    je 1f
    movb $0,L_OBJ_XT(%rax)
1:  WB_RAX_DL
    mov H4(%rax),%rax
    shl $4,%rcx
    mov H2(%r13),%rdx
    mov H2+8(%r13),%rsi
    mov %rdx,(%rax,%rcx)
    mov %rsi,8(%rax,%rcx)
    jmp 9f
3:  cmp %dl,%r8b                            # a packed array: only a value of its own type fits, anything else is the interpreter's (it unpacks)
    jne JIT_X
    mov H4(%rax),%rax
    mov H2+8(%r13),%rsi
    cmp $T_BOOL,%dl
    jne 4f
    xor %esi,%esi
    cmpl $0,H2+8(%r13)
    setne %sil
4:  mov %rsi,(%rax,%rcx,8)
9:

ST alen                         # slot H0 <- len(array(H1))
    mov H1+8(%r12),%rax
    mov H3(%rax),%rax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)

ST slen                         # slot H0 <- len(string slot H1); anything else leaves for the interpreter; H3 = offsetof(SString, len)
    cmpq $T_STRING,H1(%r12)
    jne JIT_X
    mov H1+8(%r12),%rax
    mov H3(%rax),%eax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)

ST f2i                          # slot H0 <- to_int(float slot H1); NaN, infinity and out of range (cvttsd2si gives INT_MIN) leave for the interpreter
    cvttsd2si H1+8(%r12),%rax
    mov %rax,%rdx
    neg %rdx
    jo JIT_X
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)

ST fkey                         # slot H0 <- slot H1 as the key of a table: a float that is a whole number as an integer, anything else as it is
    mov H1(%r12),%rcx
    movsd H1+8(%r12),%xmm0
    movq %xmm0,%rdx
    cmp $T_FLOAT,%rcx
    jne 1f
    cvttsd2si %xmm0,%rax
    cvtsi2sd %rax,%xmm1
    ucomisd %xmm0,%xmm1
    jne 1f
    jp 1f
    mov %rax,%rdx
    mov $T_INT,%ecx
1:  mov %rcx,H0(%r12)
    mov %rdx,H0+8(%r12)

# one step of budget for an inlined call (the interpreter ticks once per call)
ST tick1                        # H0 = offsetof(VM, ileft)
    subq $1,H0(%rbx)
    jnc 1f
    movq $0,H0(%rbx)
    jmp JIT_X
1:

# slot H0 must NOT have type word H1 (e.g. an uninitialised module variable)
ST gntag
    cmpq $H1,H0(%r12)
    je JIT_X

# module variable at byte offset H0 must be an object whose pointer is HQ
ST gobj_mod
    movabs $HQ,%rcx
    cmp %rcx,H0+8(%r14)
    jne JIT_X

# slot H0 must hold the object HQ, whose type word is H1
ST gobj
    cmpq $H1,H0(%r12)
    jne JIT_X
    movabs $HQ,%rcx
    cmp %rcx,H0+8(%r12)
    jne JIT_X

# generic truthiness of slot H1: nil and false are false, everything else is true
ST tbr_t                        # jump when true
    mov H1(%r12),%rax
    test %rax,%rax
    jz 1f
    cmp $T_BOOL,%rax
    jne JIT_T
    cmpl $0,H1+8(%r12)
    jne JIT_T
1:
ST tbr_f                        # jump when false
    mov H1(%r12),%rax
    test %rax,%rax
    jz JIT_T
    cmp $T_BOOL,%rax
    jne 1f
    cmpl $0,H1+8(%r12)
    je JIT_T
1:

# nil test of slot H1 (the tag is 0 for nil): branch when it is nil (t) / not nil (f)
ST nilbr_t
    cmpq $0,H1(%r12)
    je JIT_T
ST nilbr_f
    cmpq $0,H1(%r12)
    jne JIT_T

# ---- arrays, continued --------------------------------------------------------------------------------------
# for x in array: state slots H1 (the array), H1+16 (next index, an int). Done -> JIT_T, else the element goes to slot
# H0 (and, for the two-variable form arr_next2, the index to H0 and the element to H0+16).
ST arr_next
    mov H1+8(%r12),%rax
    mov H1+24(%r12),%rcx
    cmp H3(%rax),%rcx
    jge JIT_T
    lea 1(%rcx),%rdx
    mov %rdx,H1+24(%r12)
    movzbl L_OBJ_XT(%rax),%edx
    lea -1(%rdx),%esi
    mov H4(%rax),%rax
    cmp $2,%esi
    jbe 1f
    shl $4,%rcx
    mov (%rax,%rcx),%rdx
    mov 8(%rax,%rcx),%rsi
    jmp 2f
1:  mov (%rax,%rcx,8),%rsi
2:  mov %rdx,H0(%r12)
    mov %rsi,H0+8(%r12)

ST arr_next2
    mov H1+8(%r12),%rax
    mov H1+24(%r12),%rcx
    cmp H3(%rax),%rcx
    jge JIT_T
    lea 1(%rcx),%rdx
    mov %rdx,H1+24(%r12)
    movq $T_INT,H0(%r12)
    mov %rcx,H0+8(%r12)
    movzbl L_OBJ_XT(%rax),%edx
    lea -1(%rdx),%esi
    mov H4(%rax),%rax
    cmp $2,%esi
    jbe 1f
    shl $4,%rcx
    mov (%rax,%rcx),%rdx
    mov 8(%rax,%rcx),%rsi
    jmp 2f
1:  mov (%rax,%rcx,8),%rsi
2:  mov %rdx,H0+16(%r12)
    mov %rsi,H0+24(%r12)

ST aappend_r                    # value in slot H2
    mov H1+8(%r12),%rax
    mov H3(%rax),%rcx
    cmp H5(%rax),%rcx
    jge 20f
    movzbl H2(%r12),%edx
    movzbl L_OBJ_XT(%rax),%esi
    lea -1(%rsi),%r8d
    cmp $2,%r8d
    jbe 5f
    test %rcx,%rcx                          # a boxed array: an empty one takes the value's type (a numeric value would switch it to packed storage: the interpreter's job)
    jnz 6f
    lea -1(%rdx),%r8d
    cmp $2,%r8d
    jbe 20f
    mov %dl,L_OBJ_XT(%rax)
    jmp 1f
6:  cmp %dl,%sil
    je 1f
    movb $0,L_OBJ_XT(%rax)
1:  WB_RAX_DL
    lea 1(%rcx),%rdx
    mov %rdx,H3(%rax)
    mov H4(%rax),%rax
    shl $4,%rcx
    mov H2(%r12),%rdx
    mov H2+8(%r12),%rsi
    mov %rdx,(%rax,%rcx)
    mov %rsi,8(%rax,%rcx)
    jmp 9f
5:  test %rcx,%rcx                          # a packed array: only a numeric value of its own type (the note is set when it is empty)
    jz 7f
    cmp %dl,%sil
    jne 20f
    jmp 8f
7:  lea -1(%rdx),%r8d
    cmp $2,%r8d
    ja 20f
    mov %dl,L_OBJ_XT(%rax)
8:  lea 1(%rcx),%r9
    mov %r9,H3(%rax)
    mov H4(%rax),%rax
    mov H2+8(%r12),%rsi
    cmp $T_BOOL,%dl
    jne 4f
    xor %esi,%esi
    cmpl $0,H2+8(%r12)
    setne %sil
4:  mov %rsi,(%rax,%rcx,8)
    jmp 9f
20: mov %rbx,%rdi                           # no room, or an empty or packed array that has to change its layout: HQ(vm, slot H1, the value)
    lea H1(%r12),%rsi
    lea H2(%r12),%rdx
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X
9:  movq $0,H0(%r12)
    movq $0,H0+8(%r12)

ST aappend_k                    # value is the constant H2
    mov H1+8(%r12),%rax
    mov H3(%rax),%rcx
    cmp H5(%rax),%rcx
    jge 20f
    movzbl H2(%r13),%edx
    movzbl L_OBJ_XT(%rax),%esi
    lea -1(%rsi),%r8d
    cmp $2,%r8d
    jbe 5f
    test %rcx,%rcx                          # a boxed array: an empty one takes the value's type (a numeric value would switch it to packed storage: the interpreter's job)
    jnz 6f
    lea -1(%rdx),%r8d
    cmp $2,%r8d
    jbe 20f
    mov %dl,L_OBJ_XT(%rax)
    jmp 1f
6:  cmp %dl,%sil
    je 1f
    movb $0,L_OBJ_XT(%rax)
1:  WB_RAX_DL
    lea 1(%rcx),%rdx
    mov %rdx,H3(%rax)
    mov H4(%rax),%rax
    shl $4,%rcx
    mov H2(%r13),%rdx
    mov H2+8(%r13),%rsi
    mov %rdx,(%rax,%rcx)
    mov %rsi,8(%rax,%rcx)
    jmp 9f
5:  test %rcx,%rcx                          # a packed array: only a numeric value of its own type (the note is set when it is empty)
    jz 7f
    cmp %dl,%sil
    jne 20f
    jmp 8f
7:  lea -1(%rdx),%r8d
    cmp $2,%r8d
    ja 20f
    mov %dl,L_OBJ_XT(%rax)
8:  lea 1(%rcx),%r9
    mov %r9,H3(%rax)
    mov H4(%rax),%rax
    mov H2+8(%r13),%rsi
    cmp $T_BOOL,%dl
    jne 4f
    xor %esi,%esi
    cmpl $0,H2+8(%r13)
    setne %sil
4:  mov %rsi,(%rax,%rcx,8)
    jmp 9f
20: mov %rbx,%rdi                           # no room, or an empty or packed array that has to change its layout: HQ(vm, slot H1, the value)
    lea H1(%r12),%rsi
    lea H2(%r13),%rdx
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X
9:  movq $0,H0(%r12)
    movq $0,H0+8(%r12)

ST fcall1
    movsd H1+8(%r12),%xmm0
    movabs $HQ,%rax
    call *%rax
    movq $T_FLOAT,H0(%r12)
    movsd %xmm0,H0+8(%r12)

# ---- generic containers and strings: C helpers (the interpreter's own fast paths) ---------------------------------------
# Each returns 0 when it does not handle the case (nothing has been changed): the instruction then runs in the interpreter.
ST hget                         # slot H0 <- HQ(vm, slot H1, slot H2): table / string / array element
    mov %rbx,%rdi
    lea H1(%r12),%rsi
    lea H2(%r12),%rdx
    lea H0(%r12),%rcx
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X

# the pattern tests of `match`: slot H0 <- is slot H1 an array of H2 elements (H3 = offset of the length)
ST tarr
    xor %eax,%eax
    cmpq $T_ARRAY,H1(%r12)
    jne 1f
    mov H1+8(%r12),%rcx
    cmpq $H2,H3(%rcx)
    sete %al
1:  movq $T_BOOL,H0(%r12)
    mov %rax,H0+8(%r12)

# ... slot H0 <- has slot H1 the key / field named by constant H2; a table without an index is searched here, HQ = the helper for the rest
ST thas
    mov H1(%r12),%rcx
    cmp $T_TABLE,%rcx
    je 1f
    xor %eax,%eax
    cmp $T_INSTANCE,%rcx
    jne 6f
    jmp 9f
1:  mov H1+8(%r12),%rdi
    mov H2+8(%r13),%rdx
    cmpb $1,L_OBJ_XT(%rdx)
    jne 9f
    cmpq $L_TAB_SMALL,L_TAB_CAP(%rdi)
    ja 9f
    mov L_TAB_ENTS(%rdi),%rcx
    mov L_TAB_NENT(%rdi),%r8
    shl $5,%r8
    add %rcx,%r8
    jmp 3f
2:  cmpq $T_STRING,(%rcx)
    jne 4f
    mov 8(%rcx),%rax
    cmp %rdx,%rax
    je 5f
    cmpb $1,L_OBJ_XT(%rax)
    jne 9f
4:  add $32,%rcx
3:  cmp %r8,%rcx
    jne 2b
    xor %eax,%eax
    jmp 6f
5:  mov $1,%eax
6:  movq $T_BOOL,H0(%r12)
    mov %rax,H0+8(%r12)
    jmp 8f
9:  mov %rbx,%rdi
    lea H1(%r12),%rsi
    lea H2(%r13),%rdx
    lea H0(%r12),%rcx
    movabs $HQ,%rax
    call *%rax
8:

# table["name"] where the container was seen to be a table and the key a string: the entry that held the key when the code was compiled
# (H4 = its index, H3 = its byte offset) is checked to still hold this very string object; any other case goes through the helper.
ST hget_sk                      # slot H0 <- table(H1)[string(H2)]; HQ = the helper
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    mov H1+8(%r12),%rdi
    cmpq $H4,L_TAB_NENT(%rdi)
    jbe 6f
    mov L_TAB_ENTS(%rdi),%rcx
    cmpq $T_STRING,H3(%rcx)
    jne 6f
    mov H2+8(%r12),%rdx
    cmp %rdx,H3+8(%rcx)
    jne 6f
    mov H3+16(%rcx),%rax
    mov H3+24(%rcx),%rdx
    mov %rax,H0(%r12)
    mov %rdx,H0+8(%r12)
    jmp 3f
6:                                  # not there: a table without an index is searched here
    cmpq $T_STRING,H2(%r12)
    jne 9f
    mov H2+8(%r12),%rdx
    cmpb $1,L_OBJ_XT(%rdx)          # an interned key: another interned string is another key
    jne 9f
    cmpq $L_TAB_SMALL,L_TAB_CAP(%rdi)   # a bigger one has an index, or no string key at all
    ja 9f
    mov L_TAB_ENTS(%rdi),%rcx
    mov L_TAB_NENT(%rdi),%r8
    shl $5,%r8
    add %rcx,%r8
    jmp 2f
1:  cmpq $T_STRING,(%rcx)
    jne 4f
    mov 8(%rcx),%rax
    cmp %rdx,%rax
    je 5f
    cmpb $1,L_OBJ_XT(%rax)
    jne 9f
4:  add $32,%rcx
2:  cmp %r8,%rcx
    jne 1b
    movq $0,H0(%r12)                # absent: nil
    movq $0,H0+8(%r12)
    jmp 3f
5:  mov %rcx,%rax                   # noted for a store to the same key (hset_ts, jh_setidx)
    sub L_TAB_ENTS(%rdi),%rax
    shr $5,%rax
    LK_NOTE_S
    mov 16(%rcx),%rax
    mov 24(%rcx),%rdx
    mov %rax,H0(%r12)
    mov %rdx,H0+8(%r12)
    jmp 3f
9:  mov %rbx,%rdi
    lea H1(%r12),%rsi
    lea H2(%r12),%rdx
    lea H0(%r12),%rcx
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X
3:

# table[string] where the container was seen to be a table, or a member of a value of unknown kind: a table without an index (at most 8
# entries) is searched here when the key and every string key it passes are interned (Obj.xt = 1), so that comparing pointers decides; a
# table with an index is probed when the key's hash is known.
ST hget_ts                      # slot H0 <- table(H1)[string(H2)]; HQ = the helper
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    mov H1+8(%r12),%rdi
    cmpq $T_STRING,H2(%r12)
    jne 9f
    mov H2+8(%r12),%rdx
    mov L_TAB_IDX(%rdi),%rsi
    test %rsi,%rsi
    jnz 6f
    cmpb $1,L_OBJ_XT(%rdx)          # an interned key: another interned string is another key
    jne 9f
    cmpq $L_TAB_SMALL,L_TAB_CAP(%rdi)
    ja 9f
    mov L_TAB_ENTS(%rdi),%rcx
    mov L_TAB_NENT(%rdi),%r8
    shl $5,%r8
    add %rcx,%r8
    jmp 2f
1:  cmpq $T_STRING,(%rcx)
    jne 4f
    mov 8(%rcx),%rax
    cmp %rdx,%rax
    je 5f
    cmpb $1,L_OBJ_XT(%rax)
    jne 9f
4:  add $32,%rcx
2:  cmp %r8,%rcx
    jne 1b
    movq $0,H0(%r12)                # absent: nil
    movq $0,H0+8(%r12)
    jmp 3f
5:  mov %rcx,%rax                   # noted for a store to the same key (hset_ts, jh_setidx)
    sub L_TAB_ENTS(%rdi),%rax
    shr $5,%rax
    LK_NOTE_S
12: mov 16(%rcx),%rax
    mov 24(%rcx),%rdx
    mov %rax,H0(%r12)
    mov %rdx,H0+8(%r12)
    jmp 3f
6:  cmp %rdi,L_VM_LKT(%rbx)         # with an index: what `k in t` has just found out, else the probe of t_find_sstr
    jne 7f
    cmp %rdx,L_VM_LKK(%rbx)
    jne 7f
    mov L_TAB_VERSION(%rdi),%rax
    not %rax
    cmp %rax,L_VM_LKVER(%rbx)
    jne 7f
    mov L_VM_LKE(%rbx),%rcx
    test %rcx,%rcx
    js 11f
    shl $5,%rcx
    add L_TAB_ENTS(%rdi),%rcx
    jmp 12b
7:  mov L_SSTR_HASH(%rdx),%r11d
    test %r11d,%r11d
    jz 9f
    mov %r11,%rax                   # mix64
    shr $30,%rax
    xor %r11,%rax
    movabs $0xbf58476d1ce4e5b9,%rcx
    imul %rcx,%rax
    mov %rax,%rcx
    shr $27,%rcx
    xor %rcx,%rax
    movabs $0x94d049bb133111eb,%rcx
    imul %rcx,%rax
    mov %rax,%rcx
    shr $31,%rcx
    xor %rcx,%rax
    movl L_TAB_IDXCAP(%rdi),%r9d
    dec %r9
    mov L_TAB_ENTS(%rdi),%r10
8:  and %r9,%rax
    movslq (%rsi,%rax,4),%rcx
    inc %rax
    test %rcx,%rcx
    js 10f
    shl $5,%rcx
    add %r10,%rcx
    cmpq $T_STRING,(%rcx)
    jne 8b
    mov 8(%rcx),%r8
    cmp %rdx,%r8
    je 5b
    cmp %r11d,L_SSTR_HASH(%r8)      # another string: a different hash settles it, the same one (or none yet) is for the helper
    je 9f
    cmpl $0,L_SSTR_HASH(%r8)
    jne 8b
    jmp 9f
10: cmp $-1,%rcx
    jne 8b                          # a deleted entry
    mov $-1,%rax                    # absent: noted for the insertion
    LK_NOTE_S
11: movq $0,H0(%r12)
    movq $0,H0+8(%r12)
    jmp 3f
9:  mov %rbx,%rdi
    lea H1(%r12),%rsi
    lea H2(%r12),%rdx
    lea H0(%r12),%rcx
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X
3:

# `t[i] ?? miss` where t was seen to hold consecutive integer keys (STable.run): a value that is there goes straight to H0 and the code
# on to JIT_T; everything else to the code behind this stencil. hset_tr: `t[i] = number or bool` of an entry that exists, the same way.
ST hget_tr                      # slot H0 <- table(H1)[int(H2)], then JIT_T
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    cmpq $T_INT,H2(%r12)
    jne 9f
    mov H1+8(%r12),%rdi
    mov H2+8(%r12),%rdx
1:  movl L_TAB_RUN(%rdi),%ecx       # first key + 1; 0: no run, UINT32_MAX: a far one
    test %ecx,%ecx
    jle 7f
    inc %rdx
    sub %rcx,%rdx
8:  cmp L_TAB_NENT(%rdi),%rdx
    jae 9f
    shl $5,%rdx
    add L_TAB_ENTS(%rdi),%rdx
    mov 16(%rdx),%rax
    mov 24(%rdx),%rcx
    test %rax,%rax
    jz 9f
    mov %rax,H0(%r12)
    mov %rcx,H0+8(%r12)
    jmp JIT_T
7:  je 6f
    mov L_TAB_ENTS(%rdi),%rcx
    sub 8(%rcx),%rdx
    jmp 8b
6:  mov L_TAB_LIST(%rdi),%rdi       # the list a table with names keeps apart
    test %rdi,%rdi
    jnz 1b
9:

ST hget_kr                      # slot H0 <- table(H1)[H2 - 1], then JIT_T
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    mov H1+8(%r12),%rdi
1:  movl L_TAB_RUN(%rdi),%ecx
    test %ecx,%ecx
    jle 6f
    mov $H2,%edx
    sub %rcx,%rdx
    cmp L_TAB_NENT(%rdi),%rdx
    jae 9f
    shl $5,%rdx
    add L_TAB_ENTS(%rdi),%rdx
    mov 16(%rdx),%rax
    mov 24(%rdx),%rcx
    test %rax,%rax
    jz 9f
    mov %rax,H0(%r12)
    mov %rcx,H0+8(%r12)
    jmp JIT_T
6:  mov L_TAB_LIST(%rdi),%rdi
    test %rdi,%rdi
    jnz 1b
9:

ST hset_tr                      # table(H1)[int(H2)] <- slot H3, then JIT_T
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    cmpq $T_INT,H2(%r12)
    jne 9f
    mov H1+8(%r12),%rdi
    mov H2+8(%r12),%r8
1:  movl L_TAB_RUN(%rdi),%ecx
    test %ecx,%ecx
    jle 7f
    inc %r8
    sub %rcx,%r8
8:  cmp L_TAB_NENT(%rdi),%r8
    jae 4f
    cmpq $0,H3(%r12)
    je 6f
    shl $5,%r8
    add L_TAB_ENTS(%rdi),%r8
    TAB_PUT
    jmp JIT_T
6:  lea 1(%r8),%rax                 # nil: the last one goes (unless it is the only one)
    cmp L_TAB_NENT(%rdi),%rax
    jne 5f
    test %r8,%r8
    jz 9f
    mov %r8,L_TAB_NENT(%rdi)
    decq L_TAB_COUNT(%rdi)
    incq L_TAB_VERSION(%rdi)
    shl $5,%r8
    add L_TAB_ENTS(%rdi),%r8
    xor %eax,%eax
    mov %rax,(%r8)
    mov %rax,8(%r8)
    mov %rax,16(%r8)
    mov %rax,24(%r8)
    jmp JIT_T
7:  je 3f
    mov L_TAB_ENTS(%rdi),%rcx
    sub 8(%rcx),%r8
    jmp 8b
3:  mov L_TAB_LIST(%rdi),%rcx       # the list a table with names keeps apart; one with a metatable may have a use for a new key
    test %rcx,%rcx
    jz 9f
    cmpq $0,L_TAB_META(%rdi)
    jne 2f
    mov %rcx,%rdi
    jmp 1b
2:  movl L_TAB_RUN(%rcx),%eax
    test %eax,%eax
    jle 9f
    lea 1(%r8),%rdx
    sub %rax,%rdx
    cmp L_TAB_NENT(%rcx),%rdx
    jae 9f
    mov %rcx,%rdi
    mov %rdx,%r8
    jmp 8b
5:  test %r8,%r8                    # or the first of several (t_drop_first)
    jnz 9f
    cmpb $0,L_OBJ_XT(%rdi)
    jne 9f
    cmpq $(L_TAB_SMALL + 1),L_TAB_CAP(%rdi)
    jbe 9f
    addq $32,L_TAB_ENTS(%rdi)
    decq L_TAB_CAP(%rdi)
    incl L_TAB_IDXCAP(%rdi)
    decq L_TAB_NENT(%rdi)
    decq L_TAB_COUNT(%rdi)
    incq L_TAB_VERSION(%rdi)
    movl L_TAB_RUN(%rdi),%ecx
    mov $-1,%eax
    lea 1(%rcx),%edx
    cmp $101,%ecx                   # above 100, SP_RUN_FAR too
    cmovae %eax,%edx
    mov %edx,L_TAB_RUN(%rdi)
    jmp JIT_T
4:  jne 9f                          # the key behind the last one: appended where there is room
    cmpq $0,H3(%r12)
    je 9f
    cmp L_TAB_CAP(%rdi),%r8
    jae 9f
    cmpq $0,L_TAB_META(%rdi)
    jne 9f
    mov H2+8(%r12),%rdx
    shl $5,%r8
    add L_TAB_ENTS(%rdi),%r8
    movq $T_INT,(%r8)
    mov %rdx,8(%r8)
    incq L_TAB_NENT(%rdi)
    incq L_TAB_COUNT(%rdi)
    incq L_TAB_VERSION(%rdi)
    TAB_PUT
    jmp JIT_T
9:

# the same two for a constant name (HQ = the key, H4 = its entry when the code was made, H2 = that entry's offset)
ST hget_sj                      # slot H0 <- table(H1).name, then JIT_T
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    mov H1+8(%r12),%rdi
    cmpq $H4,L_TAB_NENT(%rdi)
    jbe 9f
    mov L_TAB_ENTS(%rdi),%rcx
    movabs $HQ,%rdx
    cmp %rdx,H2+8(%rcx)
    jne 9f
    cmpq $T_STRING,H2(%rcx)
    jne 9f
    mov H2+16(%rcx),%rax
    mov H2+24(%rcx),%rdx
    test %rax,%rax
    jz 9f
    mov %rax,H0(%r12)
    mov %rdx,H0+8(%r12)
    jmp JIT_T
9:

ST hset_sj                      # table(H1).name <- slot H3, then JIT_T
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    cmpq $0,H3(%r12)
    je 9f
    mov H1+8(%r12),%rdi
    cmpq $H4,L_TAB_NENT(%rdi)
    jbe 9f
    mov L_TAB_ENTS(%rdi),%r8
    movabs $HQ,%rdx
    add $H2,%r8
    cmp %rdx,8(%r8)
    jne 9f
    cmpq $T_STRING,(%r8)
    jne 9f
    TAB_PUT
    jmp JIT_T
9:

# s:name() of a string: HQ2 = the string library, HQ = the name, H4 = its entry there when the code was made, H2 = that entry's offset
ST hget_ss                      # slot H0 <- library.name if slot H1 is a string, then JIT_T
    cmpq $T_STRING,H1(%r12)
    jne 9f
    movabs $HQ2,%rdi
    cmpq $H4,L_TAB_NENT(%rdi)
    jbe 9f
    mov L_TAB_ENTS(%rdi),%rcx
    movabs $HQ,%rdx
    cmp %rdx,H2+8(%rcx)
    jne 9f
    cmpq $T_STRING,H2(%rcx)
    jne 9f
    mov H2+16(%rcx),%rax
    mov H2+24(%rcx),%rdx
    test %rax,%rax
    jz 9f
    mov %rax,H0(%r12)
    mov %rdx,H0+8(%r12)
    jmp JIT_T
9:

# the same with a guess that is learned as it goes: H4 = the offset in the VM of the entry's number (name_at)
ST hget_sc                      # slot H0 <- table(H1).name, then JIT_T
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    mov H1+8(%r12),%rdi
    mov H4(%rbx),%ecx
    movabs $HQ,%rdx
    cmp %rcx,L_TAB_NENT(%rdi)
    jbe 9f
    shl $5,%rcx
    add L_TAB_ENTS(%rdi),%rcx
    cmp %rdx,8(%rcx)
    jne 9f
    cmpq $T_STRING,(%rcx)
    jne 9f
    mov 16(%rcx),%rax
    mov 24(%rcx),%rdx
    test %rax,%rax
    jz 9f
    mov %rax,H0(%r12)
    mov %rdx,H0+8(%r12)
    jmp JIT_T
9:

ST hset_sc                      # table(H1).name <- slot H3, then JIT_T
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    cmpq $0,H3(%r12)
    je 9f
    mov H1+8(%r12),%rdi
    mov H4(%rbx),%r8d
    movabs $HQ,%rdx
    cmp %r8,L_TAB_NENT(%rdi)
    jbe 9f
    shl $5,%r8
    add L_TAB_ENTS(%rdi),%r8
    cmp %rdx,8(%r8)
    jne 9f
    cmpq $T_STRING,(%r8)
    jne 9f
    TAB_PUT
    jmp JIT_T
9:

ST hlearn                       # the guess at H4 is where the general code found the name
    mov L_VM_LKE(%rbx),%rax
    mov %eax,H4(%rbx)

ST hnth                         # slot H0 <- result number H2 of slot H1 (an array of results, or the only one), then JIT_T; H3 = 8 * H2, H4 = 16 * H2
    mov H1(%r12),%rax
    mov H1+8(%r12),%rcx
    cmp $T_ARRAY,%rax
    jne 5f
    cmpq $H2,L_SARRAY_LEN(%rcx)
    jle 6f
    movzbl L_OBJ_XT(%rcx),%eax
    mov L_SARRAY_ITEMS(%rcx),%rdx
    lea -1(%rax),%esi
    cmp $(T_FLOAT - 1),%esi
    ja 4f
    mov H3(%rdx),%rcx               # numbers or bools, packed
    jmp 3f
4:  mov H4(%rdx),%rax
    mov H4+8(%rdx),%rcx
    jmp 3f
5:  mov $H2,%edx
    test %edx,%edx
    je 3f
6:  xor %eax,%eax
    xor %ecx,%ecx
3:  mov %rax,H0(%r12)
    mov %rcx,H0+8(%r12)
    jmp JIT_T

ST htypq                        # slot H0 <- is the type of slot H1 one of the set H2 (a bit per type)? H3: 1 = the other way round
    mov H1(%r12),%ecx
    mov $H2,%edx
    xor %eax,%eax
    bt %ecx,%edx
    setc %al
    xor $H3,%eax
    movq $T_BOOL,H0(%r12)
    mov %rax,H0+8(%r12)

ST htypn                        # slot H0 <- the value of the list at HQ that has the number of the type of slot H1
    mov H1(%r12),%ecx
    movabs $HQ,%rdx
    shl $4,%rcx
    movups (%rdx,%rcx),%xmm0
    movups %xmm0,H0(%r12)

ST kstr_t                       # to JIT_T when slot H1 is the interned string HQ
    cmpq $T_STRING,H1(%r12)
    jne 9f
    mov H1+8(%r12),%rax
    movabs $HQ,%rcx
    cmp %rcx,%rax
    je JIT_T
    cmpb $1,L_OBJ_XT(%rax)
    je 9f                          # two interned ones
    mov L_SSTR_LEN(%rax),%edx
    cmp L_SSTR_LEN(%rcx),%edx
    jne 9f
    mov L_SSTR_DP(%rax),%rsi
    mov L_SSTR_DP(%rcx),%rdi
1:  sub $1,%rdx
    js JIT_T
    movzbl (%rsi,%rdx),%eax
    cmp (%rdi,%rdx),%al
    je 1b
9:

ST kstr_f                       # ... when it is not
    cmpq $T_STRING,H1(%r12)
    jne JIT_T
    mov H1+8(%r12),%rax
    movabs $HQ,%rcx
    cmp %rcx,%rax
    je 9f
    cmpb $1,L_OBJ_XT(%rax)
    je JIT_T                          # two interned ones
    mov L_SSTR_LEN(%rax),%edx
    cmp L_SSTR_LEN(%rcx),%edx
    jne JIT_T
    mov L_SSTR_DP(%rax),%rsi
    mov L_SSTR_DP(%rcx),%rdi
1:  sub $1,%rdx
    js 9f
    movzbl (%rsi,%rdx),%eax
    cmp (%rdi,%rdx),%al
    je 1b
    jmp JIT_T
9:

ST kstr_v                       # slot H0 <- is slot H1 the interned string HQ (H2: 1 = the other way round)
    cmpq $T_STRING,H1(%r12)
    jne 9f
    mov H1+8(%r12),%rax
    movabs $HQ,%rcx
    cmp %rcx,%rax
    je 8f
    cmpb $1,L_OBJ_XT(%rax)
    je 9f                          # two interned ones
    mov L_SSTR_LEN(%rax),%edx
    cmp L_SSTR_LEN(%rcx),%edx
    jne 9f
    mov L_SSTR_DP(%rax),%rsi
    mov L_SSTR_DP(%rcx),%rdi
1:  sub $1,%rdx
    js 8f
    movzbl (%rsi,%rdx),%eax
    cmp (%rdi,%rdx),%al
    je 1b
9:  mov $H2,%eax
    jmp 7f
8:  mov $H2,%eax
    xor $1,%eax
7:  movq $T_BOOL,H0(%r12)
    mov %rax,H0+8(%r12)

ST hone                         # slot H0 <- slot H1 unless that is an array (several results of a call), then JIT_T
    mov H1(%r12),%rax
    cmp $T_ARRAY,%rax
    je 9f
    mov H1+8(%r12),%rcx
    mov %rax,H0(%r12)
    mov %rcx,H0+8(%r12)
    jmp JIT_T
9:

ST hlen0                        # slot H0 <- length of the list H1 (a table without holes, or an empty one) or of a string, then JIT_T
    cmpq $T_TABLE,H1(%r12)
    jne 8f
    mov H1+8(%r12),%rdi
    mov L_TAB_NENT(%rdi),%rax
    test %rax,%rax
    je 2f
    cmpl $2,L_TAB_RUN(%rdi)
    je 1f
2:  mov L_TAB_LIST(%rdi),%rdi       # no list, but it may be kept apart
    test %rdi,%rdi
    jz 3f
    mov L_TAB_NENT(%rdi),%rax
    test %rax,%rax
    jz 1f
    cmpl $2,L_TAB_RUN(%rdi)
    jne 9f
    jmp 1f
3:  test %rax,%rax
    jnz 9f
1:  movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
    jmp JIT_T
8:  cmpq $T_STRING,H1(%r12)
    jne 9f
    mov H1+8(%r12),%rdi
    movl L_SSTR_LEN(%rdi),%eax
    jmp 1b
9:

ST hmeta_sc                     # slot H0 <- the field HQ2 where the __index (HQ) of the metatable of table(H1) leads, then JIT_T; H2, H3: the name cells
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    mov H1+8(%r12),%rdi
    mov L_TAB_META(%rdi),%rdi
    test %rdi,%rdi
    jz 9f
    mov H2(%rbx),%ecx
    movabs $HQ,%rdx
    cmp %rcx,L_TAB_NENT(%rdi)
    jbe 9f
    shl $5,%rcx
    add L_TAB_ENTS(%rdi),%rcx
    cmp %rdx,8(%rcx)
    jne 9f
    cmpq $T_TABLE,16(%rcx)
    jne 9f
    mov 24(%rcx),%rdi
    mov H3(%rbx),%ecx
    movabs $HQ2,%rdx
    cmp %rcx,L_TAB_NENT(%rdi)
    jbe 9f
    shl $5,%rcx
    add L_TAB_ENTS(%rdi),%rcx
    cmp %rdx,8(%rcx)
    jne 9f
    cmpq $T_STRING,(%rcx)
    jne 9f
    mov 16(%rcx),%rax
    mov 24(%rcx),%rdx
    test %rax,%rax
    jz 9f
    mov %rax,H0(%r12)
    mov %rdx,H0+8(%r12)
    jmp JIT_T
9:

ST hmeta_sl                     # the same for a table that is seen not to have the name itself (H4: its bit in STable.names)
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    mov H1+8(%r12),%rdi
    testl $H4,L_TAB_NAMES(%rdi)
    jnz 9f
    mov L_TAB_META(%rdi),%rdi
    test %rdi,%rdi
    jz 9f
    mov H2(%rbx),%ecx
    movabs $HQ,%rdx
    cmp %rcx,L_TAB_NENT(%rdi)
    jbe 9f
    shl $5,%rcx
    add L_TAB_ENTS(%rdi),%rcx
    cmp %rdx,8(%rcx)
    jne 9f
    cmpq $T_TABLE,16(%rcx)
    jne 9f
    mov 24(%rcx),%rdi
    mov H3(%rbx),%ecx
    movabs $HQ2,%rdx
    cmp %rcx,L_TAB_NENT(%rdi)
    jbe 9f
    shl $5,%rcx
    add L_TAB_ENTS(%rdi),%rcx
    cmp %rdx,8(%rcx)
    jne 9f
    cmpq $T_STRING,(%rcx)
    jne 9f
    mov 16(%rcx),%rax
    mov 24(%rcx),%rdx
    test %rax,%rax
    jz 9f
    mov %rax,H0(%r12)
    mov %rdx,H0+8(%r12)
    jmp JIT_T
9:

ST hmiss0                       # slot H0 <- nil where table(H1) (which lacks the key) has no metatable, then JIT_T
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    mov H1+8(%r12),%rdi
    cmpq $0,L_TAB_META(%rdi)
    jne 9f
    movq $0,H0(%r12)
    movq $0,H0+8(%r12)
    jmp JIT_T
9:

# table[int] where the container was seen to be a table: the hash probe of table_find_int inline (the same hash, mask and linear
# probe); a hit also records the lookup in vm->lk_* like jh_getidx does. A miss, a tombstone-only chain, a key that is not an int,
# a table without an index, or any other container goes through the helper.
ST hget_ti                      # slot H0 <- table(H1)[int(H2)]; HQ = the helper
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    cmpq $T_INT,H2(%r12)
    jne 9f
    mov H1+8(%r12),%rdi
    mov L_TAB_LIST(%rdi),%rcx       # the list a table with names keeps apart
    test %rcx,%rcx
    cmovnz %rcx,%rdi
    mov L_TAB_IDX(%rdi),%rsi
    mov H2+8(%r12),%rdx
    test %rsi,%rsi
    jnz 7f
    mov L_TAB_NENT(%rdi),%r9        # no index: consecutive keys (table_run), or a small table where the same guess is tried
    test %r9,%r9
    jz 4f
    mov L_TAB_ENTS(%rdi),%rcx
    mov %rdx,%r8
    sub 8(%rcx),%r8
    cmp %r9,%r8
    jae 6f
    mov %r8,%rax
    shl $5,%rax
    add %rax,%rcx
    cmpq $T_INT,(%rcx)
    jne 6f
    cmp %rdx,8(%rcx)
    je 5f
6:  cmpq $L_TAB_SMALL,L_TAB_CAP(%rdi)
    ja 4f
    mov L_TAB_ENTS(%rdi),%rcx       # a handful of entries: one after the other
    shl $5,%r9
    add %rcx,%r9
61: cmp %rdx,8(%rcx)
    jne 62f
    cmpq $T_INT,(%rcx)
    je 5f
62: add $32,%rcx
    cmp %r9,%rcx
    jb 61b
    jmp 4f
7:
    movabs $0x9e3779b97f4a7c15,%rax
    imul %rdx,%rax
    mov %rax,%rcx
    shr $32,%rcx
    xor %rcx,%rax
    movl L_TAB_IDXCAP(%rdi),%r9d
    dec %r9
    and %r9,%rax
    mov L_TAB_ENTS(%rdi),%r10
1:  movslq (%rsi,%rax,4),%r8
    cmp $-1,%r8
    je 4f
    jl 2f
    mov %r8,%rcx
    shl $5,%rcx
    add %r10,%rcx
    cmpq $T_INT,(%rcx)
    jne 2f
    cmp %rdx,8(%rcx)
    jne 2f
5:  mov 16(%rcx),%rax
    mov 24(%rcx),%rdx
    mov %rax,H0(%r12)
    mov %rdx,H0+8(%r12)
    jmp 3f
2:  inc %rax
    and %r9,%rax
    jmp 1b
4:  mov %rdi,L_VM_LKT(%rbx)
    movq $-1,L_VM_LKE(%rbx)
    mov %rdx,L_VM_LKK(%rbx)
    mov L_TAB_VERSION(%rdi),%rax
    mov %rax,L_VM_LKVER(%rbx)
    movq $0,H0(%r12)   # T_NIL
    movq $0,H0+8(%r12)
    jmp 3f
9:  mov %rbx,%rdi
    lea H1(%r12),%rsi
    lea H2(%r12),%rdx
    lea H0(%r12),%rcx
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X
3:

# table[int] = scalar where the container was seen to be a table: an existing key is overwritten in place (a nil/bool/int/float value
# needs no write barrier and nil would delete); a new key, any other type or a table without an index goes through the helper.
ST hfmod                        # slot H0 <- slot H1 % slot H2 as a float; whole numbers of 32 bits here, the rest by HQ
    cmpq $T_FLOAT,H1(%r12)
    jne 9f
    cmpq $0,H1+8(%r12)              # -0.0 has its own result
    js 9f
    movsd H1+8(%r12),%xmm0
    cvttsd2si %xmm0,%rax
    cvtsi2sd %rax,%xmm1
    ucomisd %xmm0,%xmm1
    jne 9f
    jp 9f
    mov H2+8(%r12),%rcx
    cmpq $T_INT,H2(%r12)
    je 1f
    cmpq $T_FLOAT,H2(%r12)
    jne 9f
    movsd H2+8(%r12),%xmm0
    cvttsd2si %xmm0,%rcx
    cvtsi2sd %rcx,%xmm1
    ucomisd %xmm0,%xmm1
    jne 9f
    jp 9f
1:  mov %rax,%rdx
    or %rcx,%rdx
    shr $32,%rdx
    jnz 9f
    lea -1(%rcx),%edx
    test %ecx,%edx                  # a power of two (or zero): a mask
    jz 2f
    xor %edx,%edx
    div %ecx
    jmp 4f
2:  test %ecx,%ecx
    jz 9f
    and %eax,%edx
4:  cvtsi2sd %rdx,%xmm0
    movq $T_FLOAT,H0(%r12)
    movsd %xmm0,H0+8(%r12)
    jmp 3f
9:  mov %rbx,%rdi
    lea H1(%r12),%rsi
    lea H2(%r12),%rdx
    lea H0(%r12),%rcx
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X
3:

# table[int] = scalar where the container was seen to be a table: an existing key is overwritten in place (a nil/bool/int/float value
# needs no write barrier and nil would delete); a new key, any other type or a table without an index goes through the helper.
ST hset_ti                      # HQ(vm, slot H1, slot H2, slot H3) stores; H0 = the stack top published to the collector
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    cmpq $T_INT,H2(%r12)
    jne 9f
    cmpq $0,H3(%r12)
    je 9f
    mov H1+8(%r12),%rdi
    mov L_TAB_LIST(%rdi),%rcx       # (see hget_ti)
    test %rcx,%rcx
    jz 11f
    cmpq $0,L_TAB_META(%rdi)        # (a new key may be one for __newindex)
    jne 12f
    mov %rcx,%rdi
    jmp 11f
12: mov %rcx,%rdi
    mov H2+8(%r12),%rdx
    cmpl $0,L_TAB_RUN(%rdi)
    je 9f
    mov L_TAB_ENTS(%rdi),%r8
    mov %rdx,%rcx
    sub 8(%r8),%rcx
    cmp L_TAB_NENT(%rdi),%rcx
    jae 9f
    shl $5,%rcx
    add %rcx,%r8
    jmp 5f
11:
    mov L_TAB_IDX(%rdi),%rsi
    mov H2+8(%r12),%rdx
    test %rsi,%rsi
    jnz 7f
    mov L_TAB_NENT(%rdi),%r9        # no index: see hget_ti
    test %r9,%r9
    jz 9f
    mov L_TAB_ENTS(%rdi),%r8
    mov %rdx,%rcx
    sub 8(%r8),%rcx
    cmp %r9,%rcx
    ja 9f
    je 6f
    shl $5,%rcx
    add %rcx,%r8
    cmpq $T_INT,(%r8)
    jne 9f
    cmp %rdx,8(%r8)
    je 5f
    jmp 9f
6:  mov L_TAB_CAP(%rdi),%rax        # the key after the last one of a run with room: appended
    cmp %rax,%r9
    jae 9f
    cmpl $0,L_TAB_RUN(%rdi)
    je 9f
    cmpq $0,L_TAB_META(%rdi)
    jne 9f
    shl $5,%rcx
    add %rcx,%r8
    movq $T_INT,(%r8)
    mov %rdx,8(%r8)
    incq L_TAB_NENT(%rdi)
    incq L_TAB_COUNT(%rdi)
    incq L_TAB_VERSION(%rdi)
    jmp 5f
7:
    movabs $0x9e3779b97f4a7c15,%rax
    imul %rdx,%rax
    mov %rax,%rcx
    shr $32,%rcx
    xor %rcx,%rax
    movl L_TAB_IDXCAP(%rdi),%r9d
    dec %r9
    and %r9,%rax
    mov L_TAB_ENTS(%rdi),%r10
1:  movslq (%rsi,%rax,4),%r8
    cmp $-1,%r8
    je 4f
    jl 2f
    shl $5,%r8
    add %r10,%r8
    cmpq $T_INT,(%r8)
    jne 2f
    cmp %rdx,8(%r8)
    jne 2f
5:
    TAB_PUT
    jmp 3f
2:  inc %rax
    and %r9,%rax
    jmp 1b
4:  mov %rdi,L_VM_LKT(%rbx)   # the chain ended: the key is absent; the helper inserts it without searching again
    movq $-1,L_VM_LKE(%rbx)
    mov %rdx,L_VM_LKK(%rbx)
    mov L_TAB_VERSION(%rdi),%rax
    mov %rax,L_VM_LKVER(%rbx)
9:  lea H0(%r12),%rax
    mov %rax,L_VM_SP(%rbx)
    mov %rbx,%rdi
    lea H1(%r12),%rsi
    lea H2(%r12),%rdx
    lea H3(%r12),%rcx
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X
3:

# table["name"] = scalar where the container was seen to be a table: the entry that held the key at compile time (H4 = its index) is
# checked to still hold this very string; a scalar needs no write barrier. Anything else goes through the helper.
ST hset_sk                      # HQ(vm, slot H1, slot H2, slot H3) stores; H0 = the stack top published to the collector
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    cmpq $0,H3(%r12)
    je 9f
    mov H1+8(%r12),%rdi
    mov H2+8(%r12),%rdx
    cmpq $H4,L_TAB_NENT(%rdi)
    jbe 6f
    mov $H4,%r8d
    shl $5,%r8
    add L_TAB_ENTS(%rdi),%r8
    cmpq $T_STRING,(%r8)
    jne 6f
    cmp %rdx,8(%r8)
    jne 6f
5:  TAB_PUT
    jmp 3f
6:  TAB_SMALL_FIND
9:  lea H0(%r12),%rax
    mov %rax,L_VM_SP(%rbx)
    mov %rbx,%rdi
    lea H1(%r12),%rsi
    lea H2(%r12),%rdx
    lea H3(%r12),%rcx
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X
3:

# table[string] = scalar right after a lookup of the same key (t[k] = t[k] + 1): the entry noted in vm->lk_* is checked to hold this very
# string and written in place; a scalar needs no write barrier. Anything else goes through the helper.
ST hset_ts                      # HQ(vm, slot H1, slot H2, slot H3) stores; H0 = the stack top published to the collector
    cmpq $T_TABLE,H1(%r12)
    jne 9f
    cmpq $T_STRING,H2(%r12)
    jne 9f
    cmpq $0,H3(%r12)
    je 9f
    mov H1+8(%r12),%rdi
    mov H2+8(%r12),%rdx
    cmp %rdi,L_VM_LKT(%rbx)
    jne 6f
    cmp %rdx,L_VM_LKK(%rbx)
    jne 6f
    mov L_TAB_VERSION(%rdi),%rax
    not %rax
    cmp %rax,L_VM_LKVER(%rbx)
    jne 9f
    mov L_VM_LKE(%rbx),%r8
    test %r8,%r8
    js 9f
    shl $5,%r8
    add L_TAB_ENTS(%rdi),%r8
5:  TAB_PUT
    jmp 3f
6:  TAB_SMALL_FIND
9:  lea H0(%r12),%rax
    mov %rax,L_VM_SP(%rbx)
    mov %rbx,%rdi
    lea H1(%r12),%rsi
    lea H2(%r12),%rdx
    lea H3(%r12),%rcx
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X
3:

ST hset                         # HQ(vm, slot H1, slot H2, slot H3) stores; H0 = the stack top published to the collector
    lea H0(%r12),%rax
    mov %rax,L_VM_SP(%rbx)
    mov %rbx,%rdi
    lea H1(%r12),%rsi
    lea H2(%r12),%rdx
    lea H3(%r12),%rcx
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X

# s[i] on a string: slot H0 <- the byte at int slot H2 of string slot H1. Any other type, or an index outside 0 .. len-1, leaves
# for the interpreter (which reports the error). One unsigned compare covers a negative index.
ST sget
    cmpq $T_STRING,H1(%r12)
    jne JIT_X
    cmpq $T_INT,H2(%r12)
    jne JIT_X
    mov H1+8(%r12),%rax
    mov H2+8(%r12),%rcx
    mov L_SSTR_LEN(%rax),%edx
    cmp %rdx,%rcx
    jae JIT_X
    mov L_SSTR_DP(%rax),%rax
    movzbl (%rax,%rcx),%eax
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)

ST hconcat                      # slot H0 <- HQ(vm, the H2 slots from slot H1): string concatenation; H3 = stack top for the collector
    lea H3(%r12),%rax
    mov %rax,L_VM_SP(%rbx)
    mov %rbx,%rdi
    lea H1(%r12),%rsi
    mov $H2,%edx
    lea H0(%r12),%rcx
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X

# A traced inner loop called from the region: HQ(vm, frame base, H0 = the loop header's pc, H1 = operand stack depth, H2 = the pc the loop leaves at)
# runs jit_trace_site. 0: no trace ran (fall into the loop's own code); 1: the trace ran and left at the loop's exit (JIT_T, the label after
# the loop); 2: it ran and the frame is already set for the interpreter (JIT_X, the exit whose pc is the "frame is set" mark)
ST htrace
    movabs $HQ2,%r9
    cmpl $0,16(%r9)                         # BridgeCell.gen: armed, the trace left at its own exit last time
    je 1f
    mov %rbx,%rdi
    mov %r12,%rsi
    mov %r9,%rdx
    xor %ecx,%ecx
    call *24(%r9)                           # BridgeCell.fast = jit_trace_bridge: 1 = ran and left at the exit, -1 = not run
    cmp $1,%eax
    je JIT_T
    movabs $HQ2,%r9
    cmp $-1,%eax
    je 1f
    mov %eax,20(%r9)                        # BridgeCell.pending: jh_trace finishes it
1:  mov %rbx,%rdi
    mov %r12,%rsi
    mov $H0,%edx
    mov $H1,%ecx
    mov $H2,%r8d
    movabs $HQ2,%r9
    movabs $HQ,%rax
    call *%rax
    cmp $1,%eax
    je JIT_T
    ja JIT_X

ST hnat                         # slot H0 <- HQ2(vm, the H2 args from slot H1) through the helper HQ: a pure native; H3 = stack top for the collector, H4 = expected result tag (0xff: any)
    lea H3(%r12),%rax
    mov %rax,L_VM_SP(%rbx)
    mov %rbx,%rdi
    lea H1(%r12),%rsi
    mov $H2,%edx
    lea H0(%r12),%rcx
    movabs $HQ2,%r8
    mov $H4,%r9d
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X

ST hcoy                         # as hnat, for a function that may stop the running coroutine: then (2) this code is left as it stands, and entered again behind the call
    lea H3(%r12),%rax
    mov %rax,L_VM_SP(%rbx)
    mov %rsp,L_VM_JY(%rbx)
    mov %rbp,L_VM_JY+8(%rbx)
    lea 1f(%rip),%rax
    mov %rax,L_VM_JY+16(%rbx)
    mov %r12,L_VM_JY+24(%rbx)
    mov %r13,L_VM_JY+32(%rbx)
    mov %r15,L_VM_JY+40(%rbx)
    mov %rbx,%rdi
    lea H1(%r12),%rsi
    mov $H2,%edx
    lea H0(%r12),%rcx
    movabs $HQ2,%r8
    mov $H4,%r9d
    movabs $HQ,%rax
    call *%rax
1:  test %eax,%eax
    jz JIT_X
    cmp $1,%eax
    je 2f
    mov L_VM_JRSP(%rbx),%rsp
    add $8,%rsp
    pop %rbp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    mov $0x7ffffffe,%eax        # (JIT_YIELDED)
    ret
2:

ST hleq                         # Lua's ==: slot H0 <- slot H1 == slot H1+16 where that is a look at the two slots, else as hnat
    mov H1(%r12),%rcx
    mov H1+8(%r12),%rdx
    mov H1+16+8(%r12),%rsi
    xor %eax,%eax
    cmp H1+16(%r12),%rcx
    jne 1f                          # another type
    cmp $T_FLOAT,%rcx
    je 5f
    cmp %rsi,%rdx
    je 2f                           # the same object, integer or bool; nil has the payload 0 or whatever it had
    test %rcx,%rcx
    je 2f
    cmp $T_INT,%rcx
    je 4f
    cmp $T_BOOL,%rcx
    je 9f
    cmp $T_STRING,%rcx
    jne 6f
    mov L_SSTR_LEN(%rdx),%ecx       # strings: another length, two interned ones, another last byte
    cmp L_SSTR_LEN(%rsi),%ecx
    jne 4f
    movzbl L_OBJ_XT(%rdx),%edi
    and L_OBJ_XT(%rsi),%dil
    test $1,%dil
    jnz 4f
    test %ecx,%ecx
    jz 2f
    mov L_SSTR_DP(%rdx),%rdi
    movzbl -1(%rdi,%rcx),%edi
    mov L_SSTR_DP(%rsi),%r8
    cmp -1(%r8,%rcx),%dil
    jne 4f
    jmp 9f
6:  cmp $T_TABLE,%rcx               # tables: without a metatable each is only itself
    jne 9f
    cmpq $0,L_TAB_META(%rdx)
    je 4f
    cmpq $0,L_TAB_META(%rsi)
    je 4f
    jmp 9f
1:  cmp $T_FLOAT,%rcx               # an integer beside a float may be equal
    je 9f
    cmpq $T_FLOAT,H1+16(%r12)
    jne 4f
    jmp 9f
5:  movq %rdx,%xmm0
    ucomisd H1+16+8(%r12),%xmm0
    jne 4f
    jp 4f
2:  mov $1,%eax
4:  movq $T_BOOL,H0(%r12)
    mov %rax,H0+8(%r12)
    jmp 3f
9:
    lea H3(%r12),%rax
    mov %rax,L_VM_SP(%rbx)
    mov %rbx,%rdi
    lea H1(%r12),%rsi
    mov $H2,%edx
    lea H0(%r12),%rcx
    movabs $HQ2,%r8
    mov $H4,%r9d
    movabs $HQ,%rax
    call *%rax
    test %eax,%eax
    jz JIT_X
3:

# ---- direct calls of prepared ffi functions (numeric-only signatures; see ffi_jit_info in lib_ffi.c) ------------------
# The compiled call flushes the callee and its arguments to their slots, then: ff_fn checks that the callee is the prepared
# function the code was compiled for (compared by its descriptor, which is never freed), ff_iaK / ff_faK check the type of
# an argument slot and load it into the K-th C argument register, ff_call calls the C function, ff_sx*/ff_zx* extend a
# narrow integer result and ff_r* store the result into slot H0. Every failed guard leaves through JIT_X *before* the C
# function runs, so the interpreter simply repeats the call. Nothing here allocates or touches VM state.
ST ff_fn                        # H0 = callee slot, HQ = the PrepFn's NativeDesc
    cmpq $T_FUNCTION,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%rax
    movabs $HQ,%rcx
    cmp %rcx,L_SFUNC_NAT(%rax)
    jne JIT_X

.macro FF_IARG k, reg
    ST ff_ia\k                  # int slot H0 -> C integer argument \k
    cmpq $T_INT,H0(%r12)
    jne JIT_X
    mov H0+8(%r12),%\reg
.endm
FF_IARG 0, rdi
FF_IARG 1, rsi
FF_IARG 2, rdx
FF_IARG 3, rcx
FF_IARG 4, r8
FF_IARG 5, r9

.macro FF_FARG k
    ST ff_fa\k                  # float (or int, converted) slot H0 -> C floating-point argument \k
    cmpq $T_FLOAT,H0(%r12)
    jne 1f
    movsd H0+8(%r12),%xmm\k
    jmp 2f
1:
    cmpq $T_INT,H0(%r12)
    jne JIT_X
    cvtsi2sdq H0+8(%r12),%xmm\k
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

ST ff_call                      # HQ = the C function
    movabs $HQ,%rax
    call *%rax

ST ff_sqrt                      # libm sqrt(double): the instruction itself (the result for a negative argument is the same NaN)
    sqrtsd %xmm0,%xmm0

ST ff_sx32
    movslq %eax,%rax
ST ff_zx32
    mov %eax,%eax
ST ff_sx16
    movswq %ax,%rax
ST ff_zx16
    movzwl %ax,%eax
ST ff_sx8
    movsbq %al,%rax
ST ff_zx8
    movzbl %al,%eax
ST ff_ri64                      # integer result -> slot H0 (the extension stencils above fall through into this one)
    movq $T_INT,H0(%r12)
    mov %rax,H0+8(%r12)
ST ff_rf32
    cvtss2sd %xmm0,%xmm0
ST ff_rf64
    movq $T_FLOAT,H0(%r12)
    movsd %xmm0,H0+8(%r12)
ST ff_rnil
    movq $0,H0(%r12)
    movq $0,H0+8(%r12)

# for k, v in table / for k in table: H1 = the loop state (table, cursor, version), H0 = where the key (and, with H2 == 2, the value)
# goes. HQ = helper(vm, state, dst, n): 0 = leave for the interpreter (it raises the errors), 1 = next entry, 2 = done -> JIT_T.
ST tnext
    mov %rbx,%rdi
    lea H1(%r12),%rsi
    lea H0(%r12),%rdx
    mov $H2,%ecx
    movabs $HQ,%rax
    call *%rax
    cmp $1,%eax
    je 1f
    test %eax,%eax
    jz JIT_X
    jmp JIT_T
1:

# the same for a loop of a Lua program (key and value; the state's third value is its mark: -2 = ipairs, else pairs) with the next live entry in place
ST tnext_lua
    cmpb $T_TABLE,H1(%r12)
    jne 10f
    mov H1+8(%r12),%rax
    mov H1+24(%r12),%rcx
    mov %rcx,%rdx
    shl $5,%rdx
    lea 1(%rcx),%rsi
    cmpq $-1,H1+40(%r12)
    jne 5f
    cmp L_TAB_NENT(%rax),%rcx               # pairs: the next entry, unless it was removed
    jge JIT_T
    add L_TAB_ENTS(%rax),%rdx
    mov (%rdx),%rdi
    test %dil,%dil
    jz 10f
    mov 8(%rdx),%rax
    jmp 6f
5:  cmpq $-2,H1+40(%r12)                    # ipairs: entry i, when its key is i + 1
    jne 10f
    cmp L_TAB_NENT(%rax),%rcx
    jge 10f
    add L_TAB_ENTS(%rax),%rdx
    cmp 8(%rdx),%rsi
    jne 10f
    cmpb $T_INT,(%rdx)
    jne 10f
    mov $T_INT,%edi
    mov %rsi,%rax
6:  mov %rsi,H1+24(%r12)
    mov %rdi,H0(%r12)
    mov %rax,H0+8(%r12)
    mov 16(%rdx),%rdi
    mov 24(%rdx),%rax
    mov %rdi,H0+16(%r12)
    mov %rax,H0+24(%r12)
    jmp 1f
10: mov %rbx,%rdi
    lea H1(%r12),%rsi
    lea H0(%r12),%rdx
    mov $H2,%ecx
    movabs $HQ,%rax
    call *%rax
    cmp $1,%eax
    je 1f
    test %eax,%eax
    jz JIT_X
    jmp JIT_T
1:

# ---- TraceJIT Copy-and-Patch atoms ---------------------------------------------------------------
# TraceIR uses the same stencil table as the regular JIT. HB0..HB5 are byte-sized patch holes,
# H0..H5 are 32-bit holes, HQ is a 64-bit hole, and JIT_T is a trace-local rel32 label.
# The trace backend supplies the ABI prologue/epilogue once and patches the per-op atoms below.

ST tr_prologue
    endbr64
    push %rbp
    mov %rsp,%rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    sub $16,%rsp
    mov %rdi,%r12
    mov %rsi,%r13

ST tr_epilogue
    add $16,%rsp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret

ST tr_local_guard
    cmpb $HB0,H0(%r12)
    jne JIT_T

ST tr_local_load
    .byte HB0, 0x8b, HB1, 0x24
    .long H0

ST tr_local_store
    .byte HB0, 0x89, HB1, 0x24
    .long H0

ST tr_reg_mov
    .byte HB0, 0x89, HB1

ST tr_reg_imm
    .byte HB0, HB1
    .quad HQ

ST tr_reg_binop
    .byte HB0, HB1, HB2

ST tr_reg_imul
    .byte HB0, 0x0f, 0xaf, HB1

ST tr_reg_neg
    .byte HB0, 0xf7, HB1

ST tr_reg_cmp
    .byte HB0, 0x39, HB1

ST tr_reg_setcc
    .byte HB0, 0x0f, HB1, HB2
    .byte HB3, 0x0f, 0xb6, HB4

ST tr_reg_test
    .byte HB0, 0x85, HB1

ST tr_gpr_to_xmm
    .byte 0x66, HB0, 0x0f, 0x6e, HB1

ST tr_xmm_to_gpr
    .byte 0x66, HB0, 0x0f, 0x7e, HB1

# SSE2 instructions on xmm registers kept by the trace (jit_trace.c ta_sse_*): HB0 = mandatory prefix (66 / f2), HB1 = REX, HB2 = opcode,
# HB3 = modrm. rr: register to register; loc: [r12 + H0] (a frame slot, mod 10 rm 100 + SIB 24); r10: [r10 + 8] (an array element's
# payload); base: [reg + H0] (an instance field, mod 10)
ST tr_sse_rr
    .byte HB0, HB1, 0x0f, HB2, HB3

ST tr_sse_loc
    .byte HB0, HB1, 0x0f, HB2, HB3, 0x24
    .long H0

ST tr_sse_r10
    .byte HB0, HB1, 0x0f, HB2, HB3, 0x08

ST tr_sse_base
    .byte HB0, HB1, 0x0f, HB2, HB3
    .long H0

# call a C function of one double (xmm0) whose address is in r10; the result comes back in xmm0. Everything the C code may clobber is saved:
# the caller-saved general registers of the pool, the budget counter r11 and xmm2 .. xmm15 (rsp is 8 mod 16 on entry, 16-byte aligned at the call)
ST tr_fcall1
    push %rax
    push %rcx
    push %rdx
    push %rsi
    push %rdi
    push %r8
    push %r9
    push %r11
    sub $232,%rsp
    movups %xmm2,8(%rsp)
    movups %xmm3,24(%rsp)
    movups %xmm4,40(%rsp)
    movups %xmm5,56(%rsp)
    movups %xmm6,72(%rsp)
    movups %xmm7,88(%rsp)
    movups %xmm8,104(%rsp)
    movups %xmm9,120(%rsp)
    movups %xmm10,136(%rsp)
    movups %xmm11,152(%rsp)
    movups %xmm12,168(%rsp)
    movups %xmm13,184(%rsp)
    movups %xmm14,200(%rsp)
    movups %xmm15,216(%rsp)
    call *%r10
    movups 8(%rsp),%xmm2
    movups 24(%rsp),%xmm3
    movups 40(%rsp),%xmm4
    movups 56(%rsp),%xmm5
    movups 72(%rsp),%xmm6
    movups 88(%rsp),%xmm7
    movups 104(%rsp),%xmm8
    movups 120(%rsp),%xmm9
    movups 136(%rsp),%xmm10
    movups 152(%rsp),%xmm11
    movups 168(%rsp),%xmm12
    movups 184(%rsp),%xmm13
    movups 200(%rsp),%xmm14
    movups 216(%rsp),%xmm15
    add $232,%rsp
    pop %r11
    pop %r9
    pop %r8
    pop %rdi
    pop %rsi
    pop %rdx
    pop %rcx
    pop %rax

# call a C helper `unsigned f(VM *, SpValue *args, unsigned tag)` (address in r10): rdi = the VM (from the budget cell: H2 = -offsetof(VM, ileft)), rsi = the frame
# scratch slot at byte offset H0 from r12, edx = H1. The result (eax) is left in r10d. All caller-saved registers of the pool, the budget r11 and xmm2..15 are saved.
ST tr_ccall
    push %rax
    push %rcx
    push %rdx
    push %rsi
    push %rdi
    push %r8
    push %r9
    push %r11
    sub $232,%rsp
    movups %xmm2,8(%rsp)
    movups %xmm3,24(%rsp)
    movups %xmm4,40(%rsp)
    movups %xmm5,56(%rsp)
    movups %xmm6,72(%rsp)
    movups %xmm7,88(%rsp)
    movups %xmm8,104(%rsp)
    movups %xmm9,120(%rsp)
    movups %xmm10,136(%rsp)
    movups %xmm11,152(%rsp)
    movups %xmm12,168(%rsp)
    movups %xmm13,184(%rsp)
    movups %xmm14,200(%rsp)
    movups %xmm15,216(%rsp)
    .byte 0x49, 0x8d, 0xbd
    .long H2
    .byte 0x49, 0x8d, 0xb4, 0x24
    .long H0
    mov $H1,%edx
    call *%r10
    mov %eax,%r10d
    movups 8(%rsp),%xmm2
    movups 24(%rsp),%xmm3
    movups 40(%rsp),%xmm4
    movups 56(%rsp),%xmm5
    movups 72(%rsp),%xmm6
    movups 88(%rsp),%xmm7
    movups 104(%rsp),%xmm8
    movups 120(%rsp),%xmm9
    movups 136(%rsp),%xmm10
    movups 152(%rsp),%xmm11
    movups 168(%rsp),%xmm12
    movups 184(%rsp),%xmm13
    movups 200(%rsp),%xmm14
    movups 216(%rsp),%xmm15
    add $232,%rsp
    pop %r11
    pop %r9
    pop %r8
    pop %rdi
    pop %rsi
    pop %rdx
    pop %rcx
    pop %rax

# ---- packed arrays in traces (see SArray): 8-byte payloads, the element type is the array's note
ST tr_pk_addr                   # r10 = &items[rb] (8-byte elements)
    .byte HB0, 0x89, HB1        # mov r10, rb
    .byte 0x49, 0xc1, 0xe2, 0x03
    .byte HB2, 0x03, HB3        # add r10, [ra + items]
    .long L_SARRAY_ITEMS

ST tr_pk_load                   # dst = [r10]: HB0 = REX.W+B(+R dst), HB1 = modrm (mod 00, reg dst, rm r10)
    .byte HB0, 0x8b, HB1

ST tr_pk_store                  # [r10] = src: HB0 = REX.W+B(+R src), HB1 = modrm (mod 00, reg src, rm r10)
    .byte HB0, 0x89, HB1

ST tr_sse_r10_0                 # movsd xmm, [r10] / movsd [r10], xmm: HB0 = f2, HB1 = REX, HB2 = opcode, HB3 = modrm (mod 00)
    .byte HB0, HB1, 0x0f, HB2, HB3

ST tr_pk_ldp                    # r10 = [ra + items]: HB0 = REX.W+B(ra), HB1 = modrm (mod 10, reg r10, rm ra)
    .byte HB0, 0x8b, HB1
    .long L_SARRAY_ITEMS

ST tr_setlen                    # mov rb, [ra + len] (array.pop: the length drops): HB0 = REX.W+R+B, HB1 = modrm (mod 10, reg rb, rm ra)
    .byte HB0, 0x89, HB1
    .long L_SARRAY_LEN

ST tr_sse_r10x8                 # movsd xmm, [r10 + rb*8] / movsd [r10 + rb*8], xmm: HB0 = f2, HB1 = REX, HB2 = opcode, HB3 = modrm (mod 00, rm 100), HB4 = SIB
    .byte HB0, HB1, 0x0f, HB2, HB3, HB4

ST tr_pk_x8                     # mov reg, [r10 + rb*8] (8b) / mov [r10 + rb*8], reg (89): HB0 = REX, HB1 = opcode, HB2 = modrm, HB3 = SIB
    .byte HB0, HB1, HB2, HB3

ST tr_xt_notpacked              # leave (JIT_T) when the array in ra is packed (its note is 1..3): HB0 = REX (+R r10, +B ra), HB1 = modrm (mod 01, reg r10, rm ra)
    .byte HB0, 0x0f, 0xb6, HB1, L_OBJ_XT
    dec %r10d
    cmp $2,%r10d
    jbe JIT_T

# arr.append from a trace when the array is packed and holds this type: r10 = the array, payload in the frame scratch slot at byte offset H0, H1 = the tag
ST tr_append_fast_pk
    push %rax
    push %rcx
    mov L_SARRAY_LEN(%r10),%rcx
    cmp L_SARRAY_CAP(%r10),%rcx
    jge 9f
    cmpb $HB0,L_OBJ_XT(%r10)
    jne 9f
    mov L_SARRAY_ITEMS(%r10),%rax
    lea (%rax,%rcx,8),%rax
    mov H0+8(%r12),%rcx
    mov %rcx,(%rax)
    incq L_SARRAY_LEN(%r10)
    pop %rcx
    pop %rax
    mov $1,%r10d
    jmp 8f
9:  pop %rcx
    pop %rax
    xor %r10d,%r10d
8:

# arr.append from a trace, the common case: room in the array. r10 = the array, the payload is in the frame scratch slot at byte offset H0 (r12-relative),
# H1 = the element type tag. r10d = 1 when the element was appended; 0 when the array is full (the caller then runs the helper). rax and rcx are saved.
ST tr_append_fast
    push %rax
    push %rcx
    mov L_SARRAY_LEN(%r10),%rcx
    cmp L_SARRAY_CAP(%r10),%rcx
    jge 9f
    cmpb $HB0,L_OBJ_XT(%r10)            # only an array already noted as holding this type (the note then stays)
    jne 9f
    mov L_SARRAY_ITEMS(%r10),%rax
    shl $4,%rcx
    add %rcx,%rax
    movq $H1,(%rax)
    mov H0+8(%r12),%rcx
    mov %rcx,8(%rax)
    incq L_SARRAY_LEN(%r10)
    pop %rcx
    pop %rax
    mov $1,%r10d
    jmp 8f
9:  pop %rcx
    pop %rax
    xor %r10d,%r10d
8:

# r10 = an object that a reference was stored into: the write barrier. H0 = -offsetof(VM, ileft). Every register but r10 and the flags is kept.
ST tr_wb
    push %rax
    movzbl L_OBJ_MARKED(%r10),%eax
    and $6,%eax
    cmp $2,%eax
    jne 71f
    push %rbx
    mov %r10,%rax
    lea H0(%r13),%rbx
    call *L_VM_JITWB(%rbx)
    pop %rbx
71: pop %rax

ST tr_f64_binop
    .byte 0xf2, 0x0f, HB0, 0xc1

ST tr_f64_cmp
    .byte 0x66, 0x0f, 0x2e, 0xc1

ST tr_jcc
    .byte 0x0f, HB0
    .long JIT_T - . - 4

ST tr_jmp
    jmp JIT_T

ST tr_return
    mov $H0,%eax
    jmp JIT_T

# Update per-trace LRU timestamp. HQ points at TraceRuntimeCells.
ST tr_touch
    movabs $HQ,%r10
    mov 16(%r10),%r11
    incq (%r11)                         # the clock and the timestamp belong to one VM, which runs on one thread: no atomic operation (lock / xchg cost ~20 cycles each)
    mov (%r11),%r11
    mov %r11,8(%r10)

# Trace exit with an optional native tail link.  The link target has the same
# TraceEntry ABI; unwind this trace frame before entering it so linked traces
# do not grow the C/native stack.  A null link returns the ordinary exit PC.
ST tr_exit
    movabs $HQ,%r10
    mov 16(%r10),%r11
    incq (%r11)                         # the clock and the timestamp belong to one VM, which runs on one thread: no atomic operation (lock / xchg cost ~20 cycles each)
    mov (%r11),%r11
    mov %r11,8(%r10)
    mov (%r10),%r10
    test %r10,%r10
    jz 1f
    mov %r12,%rdi
    mov %r13,%rsi
    add $16,%rsp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    jmp *%r10
1:
    mov $H0,%eax
    jmp JIT_T

ST tr_dec_r11
    dec %r11

ST tr_fdiv_guard
    pxor %xmm0,%xmm0
    ucomisd %xmm0,%xmm1
    jp 1f
    je JIT_T
1:

ST tr_fcmp_ne_guard
    jp 1f
    je JIT_T
1:


# ---- TraceJIT integer floor division / modulo (IDIV / IMOD) -----------------------------------------------------
# Sequence emitted by jit_trace.c: mov r10,<divisor>; tr_div_guard; [tr_div_save]; mov rax,<dividend>; tr_idiv_core | tr_imod_core;
# [tr_div_restore]; mov <dst>,r10. rax and rdx are allocatable registers of the trace; a trace that divides allocates them last,
# and only when some value really lives there is the save / restore pair emitted (ta_uses_rax_rdx).
ST tr_sar_imm                   # HB0 = REX.W(+B), HB1 = modrm (/7 + register), HB2 = shift count: sar reg, imm8
    .byte HB0, 0xc1, HB1, HB2

# integer ALU op with a 32-bit immediate (add /0, sub /5, cmp /7): HB0 = REX.W(+B), HB1 = modrm, H0 = the immediate
# lea reg, [reg + disp32]: HB0 = REX.W(+R,+B), HB1 = modrm (mod 10)
ST tr_lea_disp
    .byte HB0, 0x8d, HB1
    .long H0

ST tr_alu_imm
    .byte HB0, 0x81, HB1
    .long H0

# imul reg, reg, imm32: HB0 = REX.W(+R,+B), HB1 = modrm
ST tr_imul_imm
    .byte HB0, 0x69, HB1
    .long H0

# reg op= [r12 + H0] (the local slot of a loop-invariant value): HB0 = REX.W+B(+R), HB1 = opcode, HB2 = modrm (mod 10, rm 100)
ST tr_alu_mem
    .byte HB0, HB1, HB2, 0x24
    .long H0

ST tr_imul_mem
    .byte HB0, 0x0f, 0xaf, HB2, 0x24
    .long H0

# ---- array element access in traces (ALOAD / ASTORE). ra = array object, rb = index. The sequence is: bounds, address, tag, access.
ST tr_ab_bounds                 # cmp rb, [ra + len]: HB0 = REX.W(+R rb)(+B ra), HB1 = modrm (mod 10, reg rb, rm ra); unsigned, so a negative index fails too
    .byte HB0, 0x3b, HB1
    .long L_SARRAY_LEN

ST tr_ab_addr                   # r10 = &items[rb]
    .byte HB0, 0x89, HB1        # mov r10, rb
    .byte 0x49, 0xc1, 0xe2, 0x04
    .byte HB2, 0x03, HB3        # add r10, [ra + items]
    .long L_SARRAY_ITEMS

ST tr_ab_tag                    # cmpq $HB0, (%r10): the element tag
    .byte 0x49, 0x83, 0x3a, HB0

ST tr_ab_load                   # dst = payload: HB0 = REX.W+B(+R dst), HB1 = modrm (mod 01, reg dst, rm r10)
    .byte HB0, 0x8b, HB1, 0x08

# element-type note (Obj.xt) of the array in ra: dropped to 0 unless the value being stored has type HB2. HB0 = REX(+B), HB1 = modrm of
# cmp /7 (mod 01, rm ra), HB3 = modrm of mov /0 (mod 01, rm ra)
ST tr_note_store
    .byte HB0, 0x80, HB1, L_OBJ_XT, HB2
    .byte 0x74, 5
    .byte HB0, 0xc6, HB3, L_OBJ_XT, 0

# entry guard: the element-type note of the array in ra must be HB2 (HB0 = REX(+B), HB1 = modrm of cmp /7, mod 01, rm ra)
ST tr_xt_guard
    .byte HB0, 0x80, HB1, L_OBJ_XT, HB2

ST tr_ab_store_tag              # movq $H0, (%r10)
    .byte 0x49, 0xc7, 0x02
    .long H0

ST tr_ab_store_val              # payload = src
    .byte HB0, 0x89, HB1, 0x08

# cmpq $H1, [r12 + H0]: the slot of a loop-invariant integer against an immediate (the entry guard of a range step)
ST tr_cmp_mem_imm
    .byte 0x49, 0x81, 0xbc, 0x24
    .long H0
    .long H1

# ---- instance field access in traces: ra = the instance object, H0 = byte offset of the slot (L_SINST_SLOTS + 16 * slot)
ST tr_obj_tagcmp                # cmpq $HB2, [ra + H0]
    .byte HB0, 0x83, HB1
    .long H0
    .byte HB2

ST tr_mem_load                  # dst = [ra + H0]: HB0 = REX.W(+R dst)(+B ra), HB1 = modrm (mod 10, reg dst, rm ra)
    .byte HB0, 0x8b, HB1
    .long H0

ST tr_mem_store_tag             # movq $H1, [ra + H0]
    .byte HB0, 0xc7, HB1
    .long H0
    .long H1

ST tr_mem_store_val             # [ra + H0] = src
    .byte HB0, 0x89, HB1
    .long H0

ST tr_cmp_mem_reg               # cmp [ra + H0], reg (the class pointer, held in r10)
    .byte HB0, 0x39, HB1
    .long H0

# ---- allocation inside a trace: call the C helper whose address the caller put in r10 (rdi = VM, rsi = class); the result comes back in r10
# (caller-saved registers of the register pool and the budget counter r11 are preserved; rsp is 16-byte aligned at the call)
ST tr_new_inst
    push %rax
    push %rcx
    push %rdx
    push %rsi
    push %rdi
    push %r8
    push %r9
    push %r11
    sub $8,%rsp
    .byte 0x49, 0x8d, 0xbd      # lea H0(%r13), %rdi: the VM, from the budget cell
    .long H0
    movabs $HQ,%rsi
    call *%r10
    mov %rax,(%rsp)
    mov 8(%rsp),%r11
    mov 16(%rsp),%r9
    mov 24(%rsp),%r8
    mov 32(%rsp),%rdi
    mov 40(%rsp),%rsi
    mov 48(%rsp),%rdx
    mov 56(%rsp),%rcx
    mov 64(%rsp),%rax
    mov (%rsp),%r10
    add $72,%rsp
    test %r10,%r10

# is a collection due?  (back edge of a trace that allocates) -- sets CF when vm->bytes < vm->gc_next
ST tr_gc_check
    .byte 0x4d, 0x8b, 0x95      # mov H0(%r13), %r10
    .long H0
    .byte 0x4d, 0x3b, 0x95      # cmp H1(%r13), %r10
    .long H1

# ---- string byte loads and leaf-predicate calls in traces
ST tr_sstr_len                  # r10d = length of the string in ra: HB0 = REX(.R r10 + B), HB1 = modrm (mod 10, reg r10, rm ra)
    .byte HB0, 0x8b, HB1
    .long L_SSTR_LEN

ST tr_sstr_dp                   # r10 = the string's data pointer: HB0 = REX.W + R(r10) + B, HB1 = modrm (mod 10, reg r10, rm ra)
    .byte HB0, 0x8b, HB1
    .long L_SSTR_DP

ST tr_sload                     # dst = byte at [r10 + rb] (zero-extended): HB0 = REX (.R dst .X rb .B r10), HB1 = modrm (mod 00, reg dst, rm 100), HB2 = SIB (index rb, base r10)
    .byte HB0, 0x0f, 0xb6, HB1, HB2

ST tr_push                      # push a register: HB0 = 0x40 | REX.B, HB1 = 0x50 | reg
    .byte HB0, HB1

# call the leaf function in r10 with the two arguments the caller pushed (a below b); the result lands in dst (HB0 = REX.W|R, HB1 =
# modrm of `mov dst, (%rsp)`), flags: non-zero when the leaf asked for the interpreter. Pool registers and the budget are preserved.
ST tr_leaf_call
    push %rax
    push %rcx
    push %rdx
    push %rsi
    push %rdi
    push %r8
    push %r9
    push %r11
    sub $8,%rsp
    mov 80(%rsp),%rdi
    mov 72(%rsp),%rsi
    call *%r10
    mov %rax,(%rsp)
    mov %rdx,%r10
    mov 8(%rsp),%r11
    mov 16(%rsp),%r9
    mov 24(%rsp),%r8
    mov 32(%rsp),%rdi
    mov 40(%rsp),%rsi
    mov 48(%rsp),%rdx
    mov 56(%rsp),%rcx
    mov 64(%rsp),%rax
    test %r10,%r10              # before dst is written: it may be r10
    .byte HB0, 0x8b, HB1, 0x24  # mov dst, (%rsp)
    lea 88(%rsp),%rsp

# table[int] read inside a trace, the probe inline (the caller pushed the table, then the key; r10 = the helper used for a table without an
# index). The payload of an integer value lands in dst (HB0/HB1 as in tr_leaf_call); flags: non-zero when the key is absent or its value is not an
# integer (the trace deoptimises). Pool registers are preserved.
ST tr_tget_i                    # HB2 = the type the value must have
    push %rax
    push %rcx
    push %rdx
    push %rsi
    push %rdi
    push %r8
    push %r9
    push %r11
    sub $8,%rsp
    mov 80(%rsp),%rdi
    mov L_TAB_LIST(%rdi),%rcx
    test %rcx,%rcx
    cmovnz %rcx,%rdi
    mov 72(%rsp),%rdx
    mov L_TAB_IDX(%rdi),%rsi
    test %rsi,%rsi
    jnz 5f
    mov L_TAB_NENT(%rdi),%r9        # no index: see hget_ti
    test %r9,%r9
    jz 6f
    mov L_TAB_ENTS(%rdi),%rcx
    mov %rdx,%r8
    sub 8(%rcx),%r8
    cmp %r9,%r8
    jae 6f
    shl $5,%r8
    add %r8,%rcx
    cmpq $T_INT,(%rcx)
    jne 6f
    cmp %rdx,8(%rcx)
    jne 6f
    jmp 4f
5:
    movabs $0x9e3779b97f4a7c15,%rax
    imul %rdx,%rax
    mov %rax,%rcx
    shr $32,%rcx
    xor %rcx,%rax
    movl L_TAB_IDXCAP(%rdi),%r9d
    dec %r9
    and %r9,%rax
    mov L_TAB_ENTS(%rdi),%r11
1:  movslq (%rsi,%rax,4),%r8
    cmp $-1,%r8
    je 8f
    jl 2f
    mov %r8,%rcx
    shl $5,%rcx
    add %r11,%rcx
    cmpq $T_INT,(%rcx)
    jne 2f
    cmp %rdx,8(%rcx)
    jne 2f
4:  .byte 0x48, 0x83, 0x79, 0x10, HB2   # cmpq $type, 16(%rcx)
    jne 8f
    mov 24(%rcx),%rax
    xor %r10d,%r10d
    jmp 7f
2:  inc %rax
    and %r9,%rax
    jmp 1b
6:  mov %r10,%rax
    mov %rdx,%rsi
    call *%rax
    mov %rdx,%r10
    jmp 7f
8:  xor %eax,%eax
    mov $1,%r10d
7:  mov %rax,(%rsp)
    mov 8(%rsp),%r11
    mov 16(%rsp),%r9
    mov 24(%rsp),%r8
    mov 32(%rsp),%rdi
    mov 40(%rsp),%rsi
    mov 48(%rsp),%rdx
    mov 56(%rsp),%rcx
    mov 64(%rsp),%rax
    .byte HB0, 0x8b, HB1, 0x24  # mov dst, (%rsp)
    add $88,%rsp
    test %r10,%r10

ST tr_tget_x                    # the same for a float: the value goes to xmm0
    push %rax
    push %rcx
    push %rdx
    push %rsi
    push %rdi
    push %r8
    push %r9
    push %r11
    sub $8,%rsp
    mov 80(%rsp),%rdi
    mov L_TAB_LIST(%rdi),%rcx
    test %rcx,%rcx
    cmovnz %rcx,%rdi
    mov 72(%rsp),%rdx
    mov L_TAB_IDX(%rdi),%rsi
    test %rsi,%rsi
    jnz 5f
    mov L_TAB_NENT(%rdi),%r9        # no index: see hget_ti
    test %r9,%r9
    jz 6f
    mov L_TAB_ENTS(%rdi),%rcx
    mov %rdx,%r8
    sub 8(%rcx),%r8
    cmp %r9,%r8
    jae 6f
    shl $5,%r8
    add %r8,%rcx
    cmpq $T_INT,(%rcx)
    jne 6f
    cmp %rdx,8(%rcx)
    jne 6f
    jmp 4f
5:
    movabs $0x9e3779b97f4a7c15,%rax
    imul %rdx,%rax
    mov %rax,%rcx
    shr $32,%rcx
    xor %rcx,%rax
    movl L_TAB_IDXCAP(%rdi),%r9d
    dec %r9
    and %r9,%rax
    mov L_TAB_ENTS(%rdi),%r11
1:  movslq (%rsi,%rax,4),%r8
    cmp $-1,%r8
    je 8f
    jl 2f
    mov %r8,%rcx
    shl $5,%rcx
    add %r11,%rcx
    cmpq $T_INT,(%rcx)
    jne 2f
    cmp %rdx,8(%rcx)
    jne 2f
4:  .byte 0x48, 0x83, 0x79, 0x10, HB2   # cmpq $type, 16(%rcx)
    jne 8f
    mov 24(%rcx),%rax
    xor %r10d,%r10d
    jmp 7f
2:  inc %rax
    and %r9,%rax
    jmp 1b
6:  mov %r10,%rax
    mov %rdx,%rsi
    call *%rax
    mov %rdx,%r10
    jmp 7f
8:  xor %eax,%eax
    mov $1,%r10d
7:  mov %rax,(%rsp)
    mov 8(%rsp),%r11
    mov 16(%rsp),%r9
    mov 24(%rsp),%r8
    mov 32(%rsp),%rdi
    mov 40(%rsp),%rsi
    mov 48(%rsp),%rdx
    mov 56(%rsp),%rcx
    mov 64(%rsp),%rax
    movsd (%rsp),%xmm0
    add $88,%rsp
    test %r10,%r10

# table[int] = int inside a trace (the caller pushed the table, the key and the value): an existing integer entry is overwritten in place;
# r10 = 0 when that was done, 1 when the caller has to go the long way (absent key, other value type, no index). Pool registers are preserved.
ST tr_tset_i
    push %rax
    push %rcx
    push %rdx
    push %rsi
    push %rdi
    push %r8
    push %r9
    push %r11
    mov 80(%rsp),%rdi
    mov L_TAB_LIST(%rdi),%rcx
    test %rcx,%rcx
    cmovnz %rcx,%rdi
    mov 72(%rsp),%rdx
    mov $1,%r10d
    mov L_TAB_IDX(%rdi),%rsi
    test %rsi,%rsi
    jnz 5f
    mov L_TAB_NENT(%rdi),%r9        # no index: see hget_ti
    test %r9,%r9
    jz 8f
    mov L_TAB_ENTS(%rdi),%rcx
    mov %rdx,%r8
    sub 8(%rcx),%r8
    cmp %r9,%r8
    jae 8f
    shl $5,%r8
    add %r8,%rcx
    cmpq $T_INT,(%rcx)
    jne 8f
    cmp %rdx,8(%rcx)
    jne 8f
    jmp 4f
5:
    movabs $0x9e3779b97f4a7c15,%rax
    imul %rdx,%rax
    mov %rax,%rcx
    shr $32,%rcx
    xor %rcx,%rax
    movl L_TAB_IDXCAP(%rdi),%r9d
    dec %r9
    and %r9,%rax
    mov L_TAB_ENTS(%rdi),%r11
1:  movslq (%rsi,%rax,4),%r8
    cmp $-1,%r8
    je 8f
    jl 2f
    mov %r8,%rcx
    shl $5,%rcx
    add %r11,%rcx
    cmpq $T_INT,(%rcx)
    jne 2f
    cmp %rdx,8(%rcx)
    jne 2f
4:  cmpq $T_INT,16(%rcx)
    jne 8f
    mov 64(%rsp),%rax
    mov %rax,24(%rcx)
    xor %r10d,%r10d
    jmp 8f
2:  inc %rax
    and %r9,%rax
    jmp 1b
8:  pop %r11
    pop %r9
    pop %r8
    pop %rdi
    pop %rsi
    pop %rdx
    pop %rcx
    pop %rax
    add $24,%rsp

# a deopt continues in the loop's next path variant when there is one (HQ = the trace's runtime cells; deopt_entry at +24): the frame
# already holds the iteration-start state and the budget is stored, exactly as for the host
ST tr_deopt_link                # H0 = offset of VM.trace_hops from the budget cell (r13): each hop costs one; H1 .. H3: trace_k, trace_lleft, trace_round; H4: length of tr_prologue, H5: trace_key
    movabs $HQ,%r10
    mov (%r13),%rcx
    mov H1(%r13),%eax
    test %eax,%eax
    jz 2f
    movl $0,H1(%r13)
    cmp %rcx,H2(%r13)
    je 3f
    cmp $24,%eax                # (TRACE_LINKS)
    ja 7f
    mov 32(%r10,%rax,8),%rdx    # a branch of the path went the other way: on in the variant that follows it there
    test %rdx,%rdx
    jz 5f
    mov %rdx,%r10
    jmp 4f
2:  cmp %rcx,H2(%r13)
    je 3f
5:  mov %rcx,H2(%r13)           # something else did not hold: from now on this iteration goes round the chain, once
    mov 32(%r10),%eax
    mov %eax,H3(%r13)
    jmp 6f
7:  mov H5(%r13),%rdx           # another class, function, ... than expected: on in the variant for that one, if there is one
    sub $25,%eax
    imul $96,%eax,%eax          # (sizeof (TraceKeyed))
    lea 232(%r10,%rax),%rax     # (offsetof (TraceRuntimeCells, keyed))
    lea 96(%rax),%rsi
8:  cmp %rdx,(%rax)
    je 9f
    add $16,%rax
    cmp %rsi,%rax
    jne 8b
    jmp 5b
9:  mov 8(%rax),%rdx
    test %rdx,%rdx
    jz 5b
    mov %rdx,%r10
    jmp 4f
3:  decl H3(%r13)
    jz 1f
6:  mov 24(%r10),%r10
    test %r10,%r10
    jz 1f
4:  cmpq $0,H0(%r13)
    je 1f
    decq H0(%r13)
    add $H4,%r10                # the frame, r12 and r13 stay as they are
    jmp *%r10
1:

ST tr_div_guard                 # r10 = divisor; 0 and -1 leave through JIT_T (deopt): the interpreter raises the error / handles INT64_MIN / -1
    inc %r10
    cmp $1,%r10
    jbe JIT_T
    dec %r10

ST tr_div_save
    push %rax
    push %rdx

ST tr_div_restore
    pop %rdx
    pop %rax

ST tr_idiv_core                 # rax = dividend, r10 = divisor -> r10 = floor(dividend / divisor)
    mov %rax,%rdx
    or %r10,%rdx
    shr $32,%rdx
    jnz 2f
    xor %edx,%edx               # both operands are non-negative and fit 32 bits: the cheap unsigned divide, floor == truncation
    div %r10d
    mov %eax,%r10d
    jmp 3f
2:
    cqo
    idiv %r10
    test %rdx,%rdx
    jz 1f
    xor %r10,%rdx               # remainder and divisor of opposite signs: C truncates towards zero, floor needs one less
    jns 1f
    dec %rax
1:
    mov %rax,%r10
3:

ST tr_imod_core                 # rax = dividend, r10 = divisor -> r10 = dividend - floor(dividend / divisor) * divisor
    mov %rax,%rdx
    or %r10,%rdx
    shr $32,%rdx
    jnz 2f
    xor %edx,%edx
    div %r10d
    mov %edx,%r10d
    jmp 3f
2:
    cqo
    idiv %r10
    test %rdx,%rdx
    jz 1f
    mov %rdx,%rax
    xor %r10,%rax
    jns 1f
    add %r10,%rdx
1:
    mov %rdx,%r10
3:

# division by a constant d (2 <= d < 2^31, not a power of two) through its reciprocal, like imod_m / ifdiv_m of the region JIT:
# rax = x, HQ = magic, HB0 = shift, H0 = d. A negative x takes the idiv path. Result in r10; clobbers rax, rdx, r10.
ST tr_idiv_magic
    test %rax,%rax
    js 2f
    mov %rax,%r10
    movabs $HQ,%rdx
    mul %rdx
    mov %r10,%rax
    sub %rdx,%rax
    shr $1,%rax
    add %rdx,%rax
    .byte 0x48, 0xc1, 0xe8, HB0     # shr $shift,%rax
    mov %rax,%r10
    jmp 3f
2:
    mov $H0,%r10d
    cqo
    idiv %r10
    test %rdx,%rdx
    jz 1f
    xor %r10,%rdx
    jns 1f
    dec %rax
1:
    mov %rax,%r10
3:

ST tr_imod_magic
    test %rax,%rax
    js 2f
    mov %rax,%r10
    movabs $HQ,%rdx
    mul %rdx
    mov %r10,%rax
    sub %rdx,%rax
    shr $1,%rax
    add %rdx,%rax
    .byte 0x48, 0xc1, 0xe8, HB0
    imul $H0,%rax,%rax
    sub %rax,%r10
    jmp 3f
2:
    mov $H0,%r10d
    cqo
    idiv %r10
    test %rdx,%rdx
    jz 1f
    mov %rdx,%rax
    xor %r10,%rax
    jns 1f
    add %r10,%rdx
1:
    mov %rdx,%r10
3:

ST tr_load_budget
    mov 0(%r13),%r11

ST tr_store_budget
    mov %r11,0(%r13)

.section .note.GNU-stack,"",@progbits
