#ifndef SPRINT_TRACE_IR_H
#define SPRINT_TRACE_IR_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef uint32_t SpTIRValue;

typedef enum {
    SP_TIR_T_I64 = 1, SP_TIR_T_F64, SP_TIR_T_BOOL, SP_TIR_T_REF
} SpTIRType;

enum { SP_TIR_RUNTIME_TYPE_MAX = 16U };

typedef enum {
    SP_TIR_PARAM = 1, SP_TIR_CONST_I64, SP_TIR_CONST_F64, SP_TIR_CONST_BOOL, SP_TIR_CONST_REF,
    SP_TIR_PHI, SP_TIR_IADD, SP_TIR_ISUB, SP_TIR_IMUL, SP_TIR_IDIV,
    SP_TIR_IMOD, SP_TIR_INEG, SP_TIR_FADD, SP_TIR_FSUB, SP_TIR_FMUL,
    SP_TIR_FDIV, SP_TIR_FNEG, SP_TIR_ICMP_EQ, SP_TIR_ICMP_NE,
    SP_TIR_ICMP_LT, SP_TIR_ICMP_LE, SP_TIR_ICMP_GT, SP_TIR_ICMP_GE,
    SP_TIR_FCMP_EQ, SP_TIR_FCMP_NE, SP_TIR_FCMP_LT, SP_TIR_FCMP_LE,
    SP_TIR_FCMP_GT, SP_TIR_FCMP_GE, SP_TIR_GUARD_TRUE,
    SP_TIR_ALOAD,   /* dst = a[b]: a is an array reference, b an index; imm = the element tag the trace was recorded with; a failed bound or tag check deoptimises */
    SP_TIR_ASTORE,  /* a[b] = value aux (no result); the backend performs it after the iteration's last deopt point; imm == 1: an append (b is the array's length, the helper grows it); imm == 2: into a packed array that holds the value's type */
    SP_TIR_FLOAD,   /* dst = a.slot: a is an instance reference, aux the slot, imm the field tag the trace was recorded with; a tag mismatch deoptimises */
    SP_TIR_FSTORE,  /* a.slot = value aux (no result), imm = the slot; performed after the iteration's last deopt point, like ASTORE */
    SP_TIR_NEWINST, /* dst = a fresh instance of class imm (a pointer) with its default slots; never merged or reordered */
    SP_TIR_SLOAD,   /* dst = the byte at index b of string a (immutable); an index outside 0 .. len-1 deoptimises */
    SP_TIR_LEAFCALL,/* dst = a call of the leaf predicate imm (a function pointer) with arguments a (and b when aux == 2); a failed call deoptimises; the type is I64 or BOOL */
    SP_TIR_UCELL,   /* dst = the upvalue cell idx (aux) of closure a (a REF to a cell); a is loop-invariant. imm != 0: a is a table, dst = its entry array
                     * (a REF whose "fields" are the entries' keys and values), after a check that entry aux holds the string imm (else deoptimises) */
    SP_TIR_VFIELD,  /* describes a sunk object: a = the virtual PHI standing for the object, b = the PHI carrying its field at byte offset aux (imm = tag); no result */
    SP_TIR_IAND, SP_TIR_IOR, SP_TIR_IXOR,   /* bitwise operations on two I64 values: no failure */
    SP_TIR_ISHL, SP_TIR_ISHR,   /* a << b, a >> b (arithmetic): a count outside 0 .. 63 deoptimises (the interpreter raises or saturates) */
    SP_TIR_FCALL1,  /* dst (F64) = the C function imm (double -> double, libm) applied to a; aux == 1: an operand <= 0 or NaN deoptimises (log) */
    SP_TIR_ALEN,    /* dst (I64) = the length of array a (it can change when the trace appends: no hoisting) */
    SP_TIR_FABS,    /* dst (F64) = |a| */
    SP_TIR_FFLOOR,  /* dst (I64) = floor(a): an operand outside +-2^62 or NaN deoptimises */
    SP_TIR_FSQRT,   /* dst (F64) = sqrt(a); a negative or NaN operand deoptimises */
    SP_TIR_I2F,     /* dst (F64) = the I64 value a converted to double (round to nearest even, like the interpreter) */
    SP_TIR_B2I,     /* dst (I64) = 1 when the BOOL a holds, else 0 */
    SP_TIR_CGUARD,  /* deoptimise unless instance a has class imm (a pointer); aux == 1: unless reference a itself equals imm; no result */
    SP_TIR_LDLOC,   /* dst (I64) = the frame slot of the spilled loop-carried PHI a (register pressure: the PHI lives in its slot); added only by the emitter's retry */
    SP_TIR_STLOC,   /* the frame slot of the spilled PHI a = value b (no result); at the end of the iteration, after every LDLOC */
    SP_TIR_FFCALL,  /* dst (F64 or I64) = the pure scalar C function imm applied to a (and b when aux & 3 == 2); aux bit 2 / 3: argument a / b is a double; bits 8..11: result extension (see TA_FF_*) */
    SP_TIR_LOOP,
    SP_TIR_RETURN
} SpTIROp;

typedef struct {
    SpTIROp op;
    SpTIRType type;
    SpTIRValue dst, a, b;
    uint32_t aux;
    uint64_t imm;
    uint32_t at;     /* the place in the recorded path (+ 1) it was built for; 0: none */
    int32_t d;       /* a table's element, read or written: 2 * (place of the entry - its integer key) + 1 where it is expected; 0: not known */
} SpTIRInst;

/* ASTORE: imm & 3 is the kind (0 boxed, 1 append, 2 packed); the high bits mark checks proven once at the loop entry */
#define TIR_ST_RANGE 0x100U   /* the index is in range (a range loop's bound was checked against the array length) */
#define TIR_ST_BASE 0x400U    /* kind 3: a is a run's address (TIR_TAB_RUN), the key b + d is inside (checked at the entry) */
#define TIR_ST_RUN 0x800U     /* kind 3: the table is a run, its first key is imm >> 16 */
#define TIR_AL_BASE 0x80000000U   /* ALOAD: a is a run's address, the key b + d is inside */
#define TIR_ST_NAME 0x2000U   /* kind 3: the key is a string, its address in imm >> 16, no b: an entry the table does not have yet */
#define TIR_ST_TAG 0x200U     /* the array's note equals the stored type (checked at the entry) */

typedef struct {
    SpTIRInst *inst;
    SpTIRType *value_types;
    size_t count, capacity, type_capacity;
    uint32_t nvalues;
    int body_started, terminated;
    int recheck;     /* the entry's checks (from behind the PHIs) are made again after a table write took the long way (trace_table_runs); 1: also after a run's last entry went, 2: they do not depend on its length */
    uint32_t at;     /* what the next instructions get as theirs */
    int (*shape_has)(uint64_t shape, uint64_t key);   /* is the key in that list of keys (TIR_TAB_SHAPE)? */
} SpTraceIR;

void sp_tir_init(SpTraceIR *ir);
void sp_tir_destroy(SpTraceIR *ir);
int sp_tir_emit_param(SpTraceIR *ir, SpTIRType type, uint32_t index, SpTIRValue *out);
int sp_tir_emit_param_ex(SpTraceIR *ir, SpTIRType type, uint32_t index,
                         uint8_t runtime_type, SpTIRValue *out);
int sp_tir_emit_const_i64(SpTraceIR *ir, int64_t value, SpTIRValue *out);
int sp_tir_emit_const_f64(SpTraceIR *ir, double value, SpTIRValue *out);
int sp_tir_emit_const_ref(SpTraceIR *ir, uint8_t tag, uint64_t payload, SpTIRValue *out);
int sp_tir_emit_const_bool(SpTraceIR *ir, int value, SpTIRValue *out);
int sp_tir_emit_phi(SpTraceIR *ir, SpTIRType type, SpTIRValue entry, SpTIRValue *out);
int sp_tir_set_phi_backedge(SpTraceIR *ir, SpTIRValue phi, SpTIRValue backedge);
int sp_tir_emit_binary(SpTraceIR *ir, SpTIROp op, SpTIRValue a, SpTIRValue b, SpTIRValue *out);
int sp_tir_emit_unary(SpTraceIR *ir, SpTIROp op, SpTIRValue a, SpTIRValue *out);
int sp_tir_emit_runguard(SpTraceIR *ir, SpTIRValue table, int64_t first);
int sp_tir_emit_nometa(SpTraceIR *ir, SpTIRValue table);
int sp_tir_emit_listguard(SpTraceIR *ir, SpTIRValue table);
int sp_tir_emit_neguard(SpTraceIR *ir, SpTIRValue a, SpTIRValue b);
int sp_tir_emit_eqguard(SpTraceIR *ir, SpTIRValue a, SpTIRValue b);
int sp_tir_emit_sget(SpTraceIR *ir, SpTIRType elem_type, uint8_t elem_tag, SpTIRValue table, SpTIRValue key, int absent, SpTIRValue *out);
int sp_tir_emit_alen(SpTraceIR *ir, SpTIRValue array, SpTIRValue *out);
int sp_tir_emit_aappend(SpTraceIR *ir, SpTIRValue array, SpTIRValue len, SpTIRValue value);
int sp_tir_emit_fcall(SpTraceIR *ir, SpTIROp op, uint64_t fn, unsigned aux, SpTIRValue a, SpTIRValue *out);
/* flags of a guard (stored in the instruction's imm): where a failed guard leaves, and which truth value it demands */
enum { SP_TIR_GUARD_DEOPT = 1U,   /* leave through the deopt exit: restore the iteration-start state and re-run the iteration in the interpreter (default: the loop exit) */
       SP_TIR_GUARD_INVERT = 2U,  /* the guard holds when the condition is FALSE (integer comparisons only in the native backend) */
       SP_TIR_GUARD_ENTRY = 4U,   /* the condition is loop-invariant: the native code checks it once, on entry to the trace, before the loop label */
       SP_TIR_GUARD_PRED = 8U,    /* not an exit: the next array store of the iteration is performed only when the condition holds */
       SP_TIR_GUARD_LEAVE = 16U   /* with DEOPT: a `break` before anything the iteration does can be seen: the state at the loop's exit is the one the iteration began with */ };
int sp_tir_emit_guard_true(SpTraceIR *ir, SpTIRValue condition, uint32_t side_exit);
int sp_tir_emit_guard(SpTraceIR *ir, SpTIRValue condition, uint32_t side_exit, unsigned flags);
int sp_tir_emit_aload(SpTraceIR *ir, SpTIRType elem_type, uint8_t elem_tag, SpTIRValue array, SpTIRValue index, SpTIRValue *out);
int sp_tir_emit_astore(SpTraceIR *ir, SpTIRValue array, SpTIRValue index, SpTIRValue value);
int sp_tir_emit_fload(SpTraceIR *ir, SpTIRType type, uint8_t tag, SpTIRValue object, uint32_t slot, SpTIRValue *out);
int sp_tir_emit_fstore(SpTraceIR *ir, SpTIRValue object, uint32_t slot, SpTIRValue value);
/* Raw memory (ffi views): an FLOAD / FSTORE whose imm has TIR_RAW set. The address is an I64 value (not an instance), the low byte of imm is the
 * ffi type code (lib_ffi.c: 1 i8, 2 u8, 3 i16, 4 u16, 5 i32, 6 u32, 7 i64, 8 u64, 9 f32, 10 f64, 11 pointer); the loaded / stored value is I64
 * (integers, pointers) or F64. No checks: the bounds and the view's layout are guarded by ordinary guards before it. */
enum { TIR_TAG_INT = 2, TIR_TAG_FLOAT = 3, TIR_TAG_LAST = 16 };   /* the runtime's T_INT, T_FLOAT and T_UNINIT (jit_trace.c checks that they are) */
#define TIR_NUM 0x80U   /* beside the tag T_FLOAT of an FLOAD / ALOAD: an integer is taken too, as a float (Lua code has one kind of number) */
#define TIR_RAW (UINT64_C(1) << 40)
#define TIR_ENT (UINT64_C(1) << 42)        /* with TIR_RAW: the address is the payload of an entry's value (t[name] = v where the entry has been found) */
#define TIR_VIA_ENTS (UINT64_C(1) << 41)   /* an FSTORE whose object is a table: the place is counted from the table's entries, whose address is read at the store */
int sp_tir_emit_rload(SpTraceIR *ir, SpTIRType type, unsigned tc, SpTIRValue addr, SpTIRValue *out);
int sp_tir_emit_estore(SpTraceIR *ir, SpTIRValue addr, SpTIRValue value);   /* the payload of an entry's value, whose type stays (TIR_ENT) */
int sp_tir_emit_rstore(SpTraceIR *ir, SpTIRValue addr, unsigned tc, SpTIRValue value);
int sp_tir_emit_newinst(SpTraceIR *ir, uint64_t cls, SpTIRValue *out);
int sp_tir_hoist_loads(SpTraceIR *ir);
int sp_tir_hoist_walks(SpTraceIR *ir, int hoist);
int sp_tir_spill_phis(SpTraceIR *ir, const int32_t *phi_local, unsigned want);
int sp_tir_early_guards(SpTraceIR *ir);
int sp_tir_share_ents(SpTraceIR *ir);
int sp_tir_store_tables(SpTraceIR *ir, int all);
const char *sp_tir_spill_debug(void);   /* SPRINT_TRACE_JIT_SPILLDBG */
int sp_tir_spill_values(SpTraceIR *ir, unsigned want, int refs);   /* refs: references and the addresses of table entries too */
int sp_tir_forward_fields(SpTraceIR *ir);
int sp_tir_forward_arrays(SpTraceIR *ir);
int sp_tir_elide_store_checks(SpTraceIR *ir);
/* a store that needs no check, no write barrier and no call: it can stand at the end of the iteration */
int sp_tir_store_plain(const SpTraceIR *ir, const SpTIRInst *in);
int sp_tir_store_fresh(const SpTraceIR *ir, const SpTIRInst *in);
int sp_tir_store_late(const SpTraceIR *ir, const SpTIRInst *in);
int sp_tir_elide_bounds(SpTraceIR *ir);
void sp_tir_low32(SpTraceIR *ir);   /* leaves out cuts to 32 bits (ISHR with aux == 2) whose upper half nothing looks at */
int sp_tir_narrow(SpTraceIR *ir);   /* 32-bit rotates and redundant masks from bit-width analysis (ISHR with aux == 1 is ror32); entry guards for the loop-carried assumptions */
int sp_tir_elide_tags(SpTraceIR *ir);
int sp_tir_emit_sload(SpTraceIR *ir, SpTIRValue string, SpTIRValue index, SpTIRValue *out);
/* SP_TIR_FFCALL's aux: min / max of two values of one type, which is no call but a few instructions */
#define SP_TIR_FF_MIN 0x1000U
#define SP_TIR_FF_MAX 0x2000U
#define SP_TIR_FF_RANGE 0x4000U   /* 1 when lo <= a <= lo + span, else 0; imm = lo (32 bits, signed) << 32 | span */
#define SP_TIR_FF_REF 0x8000U     /* the arguments are objects */
#define SP_TIR_FF_STREQ 0x10000U  /* string equality: pointers, lengths and cached hashes are compared in place, the call decides the rest */
#define SP_TIR_FF_CALL 0x20000U   /* a call of a library function (jit_trace.c, TraceCallOp): imm = its description, each argument an object, an integer or (aux bits 2 / 3) a double; a string (REF; none: it deoptimises) or an integer comes back */
#define SP_TIR_FF_RES 0x40000U    /* (with SP_TIR_FF_CALL) no call: one of the values the call that gave a left behind, imm = where */
#define SP_TIR_FF_INLINE(in) (((in)->aux & (SP_TIR_FF_MIN | SP_TIR_FF_MAX | SP_TIR_FF_RANGE | SP_TIR_FF_RES)) != 0U)
int sp_tir_emit_ffcall(SpTraceIR *ir, SpTIRType type, uint64_t fn, unsigned aux, SpTIRValue a, SpTIRValue b, SpTIRValue *out);
int sp_tir_emit_leafcall(SpTraceIR *ir, SpTIRType type, uint64_t fn, SpTIRValue a, SpTIRValue b, unsigned argc, SpTIRValue *out);
int sp_tir_emit_ucell(SpTraceIR *ir, SpTIRValue fn, uint32_t idx, SpTIRValue *out);
int sp_tir_emit_tlen(SpTraceIR *ir, SpTIRValue table, SpTIRValue *out);   /* UCELL with imm 1 and an I64 result: Lua's #t of a table without a metatable */
/* the other checks on a table (UCELL with these imm values; pointers are aligned, so their low bits tell the kinds apart) */
#define TIR_TAB_META 2U    /* dst = the metatable (deoptimises when there is none) */
#define TIR_TAB_LIST 10U   /* dst = the table that holds the integer keys apart (deoptimises when there is none); once there, always the same one */
#define TIR_TAB_SHAPE 1U   /* imm = TraceShape * | 1: the table has exactly these string keys; dst = its entry array */
#define TIR_TAB_LACKS 4U   /* imm = SString * | 4: the table does not have this key; dst is of no use */
#define TIR_TAB_ENTRY 3U   /* dst = the address of entry b (inside the table: tested before) */
#define TIR_TAB_RUN 6U     /* dst = the address of a run's entries less `aux` (its first key) entries; deoptimises when the table is no such run */
#define TIR_TAB_ADDR 7U    /* dst = the address of the entry with the key b, a = the address TIR_TAB_RUN gave (before the loop) */
#define TIR_TAB_VERSION 5U /* I64: the table's version */
int sp_tir_emit_tentry(SpTraceIR *ir, SpTIRValue table, SpTIRValue at, SpTIRValue *out);
int sp_tir_emit_tcount(SpTraceIR *ir, SpTIRValue table, SpTIRValue *out);   /* ALEN aux 1: how many entries the table has, deleted ones included */
int sp_tir_emit_tcheck(SpTraceIR *ir, SpTIRValue table, uint64_t imm, SpTIRValue *out);
int sp_tir_emit_tents(SpTraceIR *ir, SpTIRValue table, uint32_t entry, uint64_t key, SpTIRValue *out);
int sp_tir_emit_fparam(SpTraceIR *ir, SpTIRType type, SpTIRValue object, uint32_t offset, uint64_t cls, SpTIRValue *out);
int sp_tir_emit_vfield(SpTraceIR *ir, SpTIRValue object_phi, SpTIRValue field_phi, uint32_t offset, uint8_t tag);
int sp_tir_mark_virtual(SpTraceIR *ir, SpTIRValue value, uint64_t cls);
int sp_tir_emit_cguard(SpTraceIR *ir, SpTIRValue object, uint64_t cls);
int sp_tir_emit_rguard(SpTraceIR *ir, SpTIRValue ref, uint64_t ptr);
int sp_tir_emit_pguard(SpTraceIR *ir, SpTIRValue fn, uint64_t proto);   /* deoptimise unless the function value has this prototype */
int sp_tir_emit_loop(SpTraceIR *ir);
int sp_tir_emit_return(SpTraceIR *ir, SpTIRValue value);
int sp_tir_verify(const SpTraceIR *ir, char *message, size_t message_size);
int sp_tir_constant_fold(SpTraceIR *ir, size_t *folded_count);
int sp_tir_optimize(SpTraceIR *ir, size_t *folded_count, size_t *removed_count);
int sp_tir_dump(const SpTraceIR *ir, FILE *out);

#endif
